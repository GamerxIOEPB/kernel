#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <app.h>
#include <uapi/fuzz.h>
#include <uapi/syscall.h>
#include <userlib.h>

/*
 * M53 initramfs-only fuzz driver.
 *
 * The driver reads the versioned corpus packaged at /etc/fuzz/corpus, replays
 * the recorded seeds, mutates them deterministically, and retains an input
 * whenever the read-only kernel coverage view advanced a generation. Retained
 * inputs are emitted over the serial protocol so tools/fuzz-run.py can append
 * them to the next boot's corpus. The view is mapped by the kernel only for
 * this image; there is no syscall and the stable ABI remains 85.
 */

#define FZ_VIEW ((volatile const struct uapi_fuzz_view *)UAPI_FUZZ_VIEW_BASE)
#define FZ_CORPUS_PATH "/etc/fuzz/corpus"
#define FZ_ELF_PATH "/m53-fuzz-elf"
#define FZ_CORPUS_MAX_BYTES (256u * 1024u)
#define FZ_LINE_MAX 1280u
#define FZ_MAX_KEEP 64u
#define FZ_MAX_BOUNDARY 32u
#define FZ_HEADER_SIZE UAPI_FUZZ_CORPUS_HEADER_SIZE
#define FZ_ENTRY_SIZE UAPI_FUZZ_CORPUS_ENTRY_SIZE
#define FZ_SYSCALL_OP_SIZE UAPI_FUZZ_SYSCALL_OP_SIZE
#define FZ_FNV_OFFSET 0xcbf29ce484222325ull
#define FZ_FNV_PRIME 0x100000001b3ull

struct fz_corpus {
    const uint8_t *data;
    size_t size;
    uint32_t entry_count;
    uint32_t flags;
    uint32_t max_inputs;
    uint32_t max_mutations;
    uint32_t max_input_size;
    uint64_t seed;
};

struct fz_entry {
    uint16_t kind;
    uint16_t flags;
    const uint8_t *data;
    uint32_t length;
};

static uint8_t fz_corpus_buffer[FZ_CORPUS_MAX_BYTES];
static uint8_t fz_scratch[UAPI_FUZZ_MAX_INPUT];
static uint8_t fz_mutated[UAPI_FUZZ_MAX_INPUT];
static uint8_t fz_path[UAPI_FUZZ_MAX_INPUT + 1u];
static uint8_t fz_network[sizeof(struct uapi_sockaddr)];
static char fz_line[FZ_LINE_MAX];
static size_t fz_line_length;

static size_t fz_strlen(const char *text)
{
    size_t length = 0;

    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static bool fz_streq(const char *left, const char *right)
{
    if (left == NULL || right == NULL) {
        return false;
    }
    while (*left != '\0' && *left == *right) {
        left++;
        right++;
    }
    return *left == *right;
}

static void fz_memcpy(void *destination, const void *source, size_t size)
{
    uint8_t *out = destination;
    const uint8_t *in = source;
    size_t index;

    for (index = 0; index < size; index++) {
        out[index] = in[index];
    }
}

static void fz_memmove(void *destination, const void *source, size_t size)
{
    uint8_t *out = destination;
    const uint8_t *in = source;

    if (out < in) {
        for (size_t index = 0; index < size; index++) {
            out[index] = in[index];
        }
    } else if (out > in) {
        for (size_t index = size; index > 0; index--) {
            out[index - 1u] = in[index - 1u];
        }
    }
}

static void fz_memset(void *destination, uint8_t value, size_t size)
{
    uint8_t *out = destination;

    for (size_t index = 0; index < size; index++) {
        out[index] = value;
    }
}

static long fz_write_all(const void *buffer, size_t size)
{
    const uint8_t *bytes = buffer;
    size_t done = 0;

    while (done < size) {
        long written = user_write(UAPI_STDOUT_FILENO, bytes + done, size - done);

        if (written <= 0) {
            return written;
        }
        done += (size_t)written;
    }
    return (long)done;
}

static void fz_line_reset(void)
{
    fz_line_length = 0u;
}

static bool fz_line_append(const void *data, size_t size)
{
    if (size > sizeof(fz_line) - fz_line_length) {
        return false;
    }
    fz_memcpy(fz_line + fz_line_length, data, size);
    fz_line_length += size;
    return true;
}

static bool fz_line_text(const char *text)
{
    return fz_line_append(text, fz_strlen(text));
}

static bool fz_line_u32(uint32_t value)
{
    char digits[10];
    size_t count = 0u;

    if (value == 0u) {
        return fz_line_append("0", 1u);
    }
    while (value != 0u && count < sizeof(digits)) {
        digits[count++] = (char)('0' + (value % 10u));
        value /= 10u;
    }
    while (count > 0u) {
        count--;
        if (!fz_line_append(&digits[count], 1u)) {
            return false;
        }
    }
    return true;
}

static bool fz_line_hex64(uint64_t value)
{
    static const char digits[] = "0123456789abcdef";
    char text[16];

    for (size_t index = 0; index < sizeof(text); index++) {
        uint32_t shift = (uint32_t)((sizeof(text) - 1u - index) * 4u);

        text[index] = digits[(value >> shift) & 0xFu];
    }
    return fz_line_append(text, sizeof(text));
}

static bool fz_line_hex(const uint8_t *data, size_t size)
{
    static const char digits[] = "0123456789abcdef";

    for (size_t index = 0; index < size; index++) {
        char pair[2];

        pair[0] = digits[data[index] >> 4];
        pair[1] = digits[data[index] & 0xFu];
        if (!fz_line_append(pair, sizeof(pair))) {
            return false;
        }
    }
    return true;
}

static void fz_line_flush(void)
{
    if (fz_line_length != 0u) {
        (void)fz_write_all(fz_line, fz_line_length);
    }
    fz_line_reset();
}

static uint16_t fz_read16(const uint8_t *data)
{
    return (uint16_t)((uint16_t)data[0] | ((uint16_t)data[1] << 8));
}

static uint32_t fz_read32(const uint8_t *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static uint64_t fz_read64(const uint8_t *data)
{
    return (uint64_t)fz_read32(data) |
           ((uint64_t)fz_read32(data + 4u) << 32);
}

static bool fz_corpus_parse(const uint8_t *data, size_t size,
                            struct fz_corpus *corpus)
{
    uint64_t checksum;
    size_t offset;

    if (data == NULL || corpus == NULL || size < FZ_HEADER_SIZE ||
        size > FZ_CORPUS_MAX_BYTES) {
        return false;
    }
    if (fz_read32(data) != UAPI_FUZZ_CORPUS_MAGIC ||
        fz_read16(data + 4u) != UAPI_FUZZ_CORPUS_VERSION ||
        fz_read16(data + 6u) != FZ_HEADER_SIZE) {
        return false;
    }
    corpus->entry_count = fz_read32(data + 8u);
    corpus->flags = fz_read32(data + 12u);
    corpus->seed = fz_read64(data + 16u);
    corpus->max_inputs = fz_read32(data + 24u);
    corpus->max_mutations = fz_read32(data + 28u);
    corpus->max_input_size = fz_read32(data + 32u);
    if (corpus->entry_count == 0u ||
        corpus->entry_count > UAPI_FUZZ_CORPUS_MAX_ENTRIES ||
        corpus->max_inputs == 0u || corpus->max_inputs > 100000u ||
        corpus->max_mutations == 0u || corpus->max_mutations > 32u ||
        corpus->max_input_size == 0u ||
        corpus->max_input_size > UAPI_FUZZ_MAX_INPUT ||
        fz_read32(data + 40u) != size) {
        return false;
    }
    checksum = FZ_FNV_OFFSET;
    for (size_t index = 0; index < size; index++) {
        if (index >= 44u && index < 48u) {
            continue;
        }
        checksum ^= data[index];
        checksum *= FZ_FNV_PRIME;
    }
    if ((uint32_t)checksum != fz_read32(data + 44u)) {
        return false;
    }

    offset = FZ_HEADER_SIZE;
    for (uint32_t index = 0; index < corpus->entry_count; index++) {
        uint32_t length;

        if (offset > size || size - offset < FZ_ENTRY_SIZE) {
            return false;
        }
        length = fz_read32(data + offset + 4u);
        if (length > corpus->max_input_size ||
            length > size - offset - FZ_ENTRY_SIZE) {
            return false;
        }
        offset += FZ_ENTRY_SIZE + length;
    }
    if (offset != size) {
        return false;
    }
    corpus->data = data;
    corpus->size = size;
    return true;
}

static bool fz_corpus_entry(const struct fz_corpus *corpus, uint32_t index,
                            struct fz_entry *entry)
{
    size_t offset = FZ_HEADER_SIZE;

    if (corpus == NULL || entry == NULL || index >= corpus->entry_count) {
        return false;
    }
    for (uint32_t current = 0; current < corpus->entry_count; current++) {
        uint32_t length;

        if (offset > corpus->size ||
            corpus->size - offset < FZ_ENTRY_SIZE) {
            return false;
        }
        length = fz_read32(corpus->data + offset + 4u);
        if (length > corpus->size - offset - FZ_ENTRY_SIZE) {
            return false;
        }
        if (current == index) {
            entry->kind = fz_read16(corpus->data + offset);
            entry->flags = fz_read16(corpus->data + offset + 2u);
            entry->length = length;
            entry->data = corpus->data + offset + FZ_ENTRY_SIZE;
            return true;
        }
        offset += FZ_ENTRY_SIZE + length;
    }
    return false;
}

static uint64_t fz_rng_next(uint64_t *state)
{
    uint64_t value = *state;

    value ^= value >> 12;
    value ^= value << 25;
    value ^= value >> 27;
    *state = value;
    return value * 2685821657736338717ull;
}

static size_t fz_mutate(uint64_t *state, const struct fz_corpus *corpus,
                        const struct fz_entry *parent, uint8_t *output,
                        size_t capacity)
{
    size_t limit = capacity < corpus->max_input_size ? capacity
                                                     : corpus->max_input_size;
    size_t length = parent->length < limit ? parent->length : limit;
    uint32_t rounds;

    if (length != 0u) {
        fz_memcpy(output, parent->data, length);
    }
    rounds = 1u + (uint32_t)(fz_rng_next(state) % corpus->max_mutations);
    for (uint32_t round = 0; round < rounds; round++) {
        uint32_t operation = (uint32_t)(fz_rng_next(state) % 5u);

        switch (operation) {
        case 0u:
            if (length != 0u) {
                size_t position =
                    (size_t)(fz_rng_next(state) % (uint32_t)length);
                uint32_t bit = (uint32_t)(fz_rng_next(state) % 8u);

                output[position] ^= (uint8_t)(1u << bit);
            }
            break;
        case 1u:
            if (length != 0u) {
                size_t position =
                    (size_t)(fz_rng_next(state) % (uint32_t)length);

                output[position] = (uint8_t)fz_rng_next(state);
            }
            break;
        case 2u:
            if (length < limit) {
                size_t position =
                    (size_t)(fz_rng_next(state) % (uint32_t)(length + 1u));

                fz_memmove(output + position + 1u, output + position,
                           length - position);
                output[position] = (uint8_t)fz_rng_next(state);
                length++;
            }
            break;
        case 3u:
            if (length > 1u) {
                size_t position =
                    (size_t)(fz_rng_next(state) % (uint32_t)length);

                fz_memmove(output + position, output + position + 1u,
                           length - position - 1u);
                length--;
            }
            break;
        default:
            if (length < limit) {
                uint32_t other_index =
                    (uint32_t)(fz_rng_next(state) % corpus->entry_count);
                struct fz_entry other;

                if (fz_corpus_entry(corpus, other_index, &other) &&
                    other.length != 0u) {
                    size_t room = limit - length;
                    size_t maximum = other.length < room ? other.length : room;
                    size_t slice =
                        1u + (size_t)(fz_rng_next(state) % (uint32_t)maximum);
                    size_t source =
                        (size_t)(fz_rng_next(state) %
                                 (uint32_t)(other.length - slice + 1u));
                    size_t destination =
                        (size_t)(fz_rng_next(state) % (uint32_t)(length + 1u));

                    fz_memmove(output + destination + slice,
                               output + destination, length - destination);
                    fz_memcpy(output + destination, other.data + source,
                              slice);
                    length += slice;
                }
            }
            break;
        }
    }
    return length;
}

static bool fz_syscall_allowed(uint16_t number)
{
    switch (number) {
    case UAPI_SYS_EXIT:
    case UAPI_SYS_MUNMAP:
    case UAPI_SYS_MPROTECT:
    case UAPI_SYS_FORK:
    case UAPI_SYS_WAITPID:
    case UAPI_SYS_MKDIR:
    case UAPI_SYS_RMDIR:
    case UAPI_SYS_UNLINK:
    case UAPI_SYS_RENAME:
    case UAPI_SYS_TRUNCATE:
    case UAPI_SYS_FTRUNCATE:
    case UAPI_SYS_CHMOD:
    case UAPI_SYS_MOUNT:
    case UAPI_SYS_UMOUNT:
    case UAPI_SYS_UNSHARE:
    case UAPI_SYS_SETUID:
    case UAPI_SYS_SETGID:
    case UAPI_SYS_CONTAINER_CREATE:
    case UAPI_SYS_CONTAINER_ENTER:
    case UAPI_SYS_CONTAINER_DESTROY:
    case UAPI_SYS_SECCOMP:
    case UAPI_SYS_CHROOT:
    case UAPI_SYS_CONTAINER_ROOTFS:
    case UAPI_SYS_EXECVE:
    case UAPI_SYS_SIGACTION:
    case UAPI_SYS_SIGRETURN:
    case UAPI_SYS_KILL:
    case UAPI_SYS_CLONE:
    case UAPI_SYS_FUTEX:
    case UAPI_SYS_SET_TID_ADDRESS:
        return false;
    default:
        return number >= 1u && number <= UAPI_SYSCALL_MAX;
    }
}

static void fz_execute_syscalls(const uint8_t *data, size_t size)
{
    size_t offset = 0u;

    while (offset + FZ_SYSCALL_OP_SIZE <= size) {
        const uint8_t *op = data + offset;
        uint16_t number = fz_read16(op);
        uint32_t argc = fz_read32(op + 4u);
        uint64_t args[6];

        offset += FZ_SYSCALL_OP_SIZE;
        for (size_t index = 0; index < 6u; index++) {
            args[index] = fz_read64(op + 8u + index * 8u);
        }
        if (argc > 6u || !fz_syscall_allowed(number)) {
            continue;
        }
        for (size_t index = 0; index < 6u; index++) {
            if ((args[index] & UAPI_FUZZ_ARG_POINTER) != 0u) {
                uint64_t position =
                    args[index] & (uint64_t)(UAPI_FUZZ_MAX_INPUT - 1u);

                args[index] = (uint64_t)(uintptr_t)(fz_scratch + position);
            }
        }
        /*
         * A fixed mapping could replace the driver's own text or globals.
         * The address is ignored when MAP_FIXED is clear, so the mutation
         * still exercises the mmap argument checks without self-destruction.
         */
        if (number == UAPI_SYS_MMAP) {
            args[3] &= ~(uint64_t)UAPI_MAP_FIXED;
        }
        (void)user_syscall6(number, (long)args[0], (long)args[1],
                            (long)args[2], (long)args[3], (long)args[4],
                            (long)args[5]);
    }
}

static void fz_execute_path(const uint8_t *data, size_t size)
{
    struct uapi_stat status;
    size_t length = size < sizeof(fz_path) - 1u ? size : sizeof(fz_path) - 1u;
    long fd;

    fz_memcpy(fz_path, data, length);
    fz_path[length] = '\0';
    (void)user_stat((const char *)fz_path, &status);
    fd = user_open((const char *)fz_path, UAPI_O_RDONLY, 0);
    if (fd >= 0) {
        (void)user_close((int)fd);
    }
}

static void fz_execute_network(const uint8_t *data, size_t size)
{
    size_t length = size < sizeof(fz_network) ? size : sizeof(fz_network);
    uint16_t family;
    int fd;

    fz_memset(fz_network, 0, sizeof(fz_network));
    fz_memcpy(fz_network, data, length);
    family = fz_read16(fz_network);
    if (family != UAPI_AF_INET && family != UAPI_AF_INET6) {
        return;
    }
    fd = user_socket((int)family, UAPI_SOCK_DGRAM, 0);
    if (fd < 0) {
        return;
    }
    if (user_connect(fd, (const struct uapi_sockaddr *)fz_network,
                     (uint32_t)length) == 0) {
        (void)user_send(fd, "m53", 3u, 0);
    }
    (void)user_close(fd);
}

static void fz_execute_boundary(const uint8_t *data, size_t size)
{
    size_t values = size / 8u;

    if (values > FZ_MAX_BOUNDARY) {
        values = FZ_MAX_BOUNDARY;
    }
    for (size_t index = 0; index < values; index++) {
        uint64_t value = fz_read64(data + index * 8u);
        uint64_t length = value & 0x3fffull;
        void *mapping;

        (void)user_syscall6(UAPI_SYS_READ, -1, (long)(uintptr_t)fz_scratch,
                            (long)value, 0, 0, 0);
        (void)user_write(UAPI_STDOUT_FILENO, NULL, 0u);
        mapping = user_mmap(NULL, (size_t)length,
                            UAPI_PROT_READ | UAPI_PROT_WRITE,
                            UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS, -1, 0);
        if (mapping != UAPI_MAP_FAILED) {
            (void)user_munmap(mapping, (size_t)length);
        }
        (void)user_syscall6(UAPI_SYS_MMAP, 0,
                            (long)0xffffffffffffffffull, UAPI_PROT_READ,
                            UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS, -1, 0);
    }
}

static void fz_execute_elf(const struct fz_entry *entry)
{
    const char *const child_argv[] = {FZ_ELF_PATH, NULL};
    int status = 0;
    long fd;
    long pid;

    if (entry == NULL || entry->length == 0u ||
        (entry->flags & UAPI_FUZZ_ENTRY_EXEC_SAFE) == 0u) {
        return;
    }
    fd = user_open(FZ_ELF_PATH,
                   UAPI_O_CREAT | UAPI_O_TRUNC | UAPI_O_WRONLY, 0755);
    if (fd < 0) {
        return;
    }
    if (user_write((int)fd, entry->data, entry->length) !=
        (long)entry->length) {
        (void)user_close((int)fd);
        return;
    }
    (void)user_close((int)fd);

    pid = user_fork();
    if (pid == 0) {
        (void)user_execve(FZ_ELF_PATH, child_argv, NULL);
        user_exit(127);
    }
    if (pid > 0) {
        (void)user_waitpid(pid, &status, 0);
    }
}

static void fz_execute_entry(const struct fz_corpus *corpus,
                             const struct fz_entry *entry, bool seed)
{
    fz_memset(fz_scratch, 0, sizeof(fz_scratch));
    switch (entry->kind) {
    case UAPI_FUZZ_ENTRY_SYSCALL:
        fz_execute_syscalls(entry->data, entry->length);
        break;
    case UAPI_FUZZ_ENTRY_PATH:
        fz_execute_path(entry->data, entry->length);
        break;
    case UAPI_FUZZ_ENTRY_NET:
        if ((entry->flags & UAPI_FUZZ_ENTRY_NET_FRAME) == 0u) {
            fz_execute_network(entry->data, entry->length);
        }
        break;
    case UAPI_FUZZ_ENTRY_ELF:
        if (seed) {
            fz_execute_elf(entry);
        }
        break;
    case UAPI_FUZZ_ENTRY_BOUNDARY:
        fz_execute_boundary(entry->data, entry->length);
        break;
    case UAPI_FUZZ_ENTRY_HANG:
        if ((corpus->flags & UAPI_FUZZ_CORPUS_FLAG_WATCHDOG_PROBE) != 0u) {
            fz_line_reset();
            (void)fz_line_text("[FUZZ] HANG begin\n");
            fz_line_flush();
            for (;;) {
                __asm__ volatile("pause");
            }
        }
        break;
    default:
        break;
    }
}

static uint64_t fz_generation(void)
{
    return __atomic_load_n(&FZ_VIEW->generation, __ATOMIC_ACQUIRE);
}

static void fz_emit_keep(const struct fz_entry *entry, size_t length)
{
    uint16_t flags = (uint16_t)(entry->flags &
                                ~(UAPI_FUZZ_ENTRY_EXPECT_ACCEPT |
                                  UAPI_FUZZ_ENTRY_EXPECT_REJECT |
                                  UAPI_FUZZ_ENTRY_EXEC_SAFE));

    fz_line_reset();
    (void)fz_line_text("[FUZZ] KEEP kind=");
    (void)fz_line_u32(entry->kind);
    (void)fz_line_text(" flags=");
    (void)fz_line_u32(flags);
    (void)fz_line_text(" data=");
    (void)fz_line_hex(entry->data, length);
    (void)fz_line_text("\n");
    fz_line_flush();
}

static long fz_read_file(const char *path, uint8_t *buffer, size_t capacity)
{
    long fd = user_open(path, UAPI_O_RDONLY, 0);
    size_t total = 0u;

    if (fd < 0) {
        return fd;
    }
    while (total < capacity) {
        long result = user_read((int)fd, buffer + total, capacity - total);

        if (result < 0) {
            (void)user_close((int)fd);
            return result;
        }
        if (result == 0) {
            break;
        }
        total += (size_t)result;
    }
    (void)user_close((int)fd);
    return (long)total;
}

static bool fz_view_ready(void)
{
    return FZ_VIEW->magic == UAPI_FUZZ_VIEW_MAGIC &&
           FZ_VIEW->version == UAPI_FUZZ_VIEW_VERSION &&
           FZ_VIEW->active == 1u &&
           FZ_VIEW->abi == UAPI_FUZZ_ABI;
}

static int fz_campaign(const struct fz_corpus *corpus)
{
    uint64_t state = corpus->seed;
    uint32_t executed = 0u;
    uint32_t retained = 0u;
    uint64_t generation = fz_generation();

    if ((corpus->flags & UAPI_FUZZ_CORPUS_FLAG_SKIP_SEED_REPLAY) == 0u) {
        for (uint32_t index = 0; index < corpus->entry_count; index++) {
            struct fz_entry entry;

            if (!fz_corpus_entry(corpus, index, &entry)) {
                return 11;
            }
            generation = fz_generation();
            fz_execute_entry(corpus, &entry, true);
            executed++;
            if (fz_generation() < generation) {
                return 12;
            }
        }
    }

    for (uint32_t index = 0; index < corpus->max_inputs; index++) {
        uint32_t parent =
            (uint32_t)(fz_rng_next(&state) % corpus->entry_count);
        struct fz_entry entry;
        struct fz_entry mutated;
        uint64_t before;
        uint64_t after;

        if (!fz_corpus_entry(corpus, parent, &entry)) {
            return 13;
        }
        mutated.kind = entry.kind;
        mutated.flags = entry.flags;
        mutated.data = fz_mutated;
        mutated.length =
            (uint32_t)fz_mutate(&state, corpus, &entry, fz_mutated,
                                sizeof(fz_mutated));
        before = fz_generation();
        fz_execute_entry(corpus, &mutated, false);
        after = fz_generation();
        executed++;
        if (after > before) {
            if (retained < FZ_MAX_KEEP) {
                fz_emit_keep(&mutated, mutated.length);
            }
            retained++;
        }
    }

    fz_line_reset();
    (void)fz_line_text("[FUZZ] DRIVER inputs=");
    (void)fz_line_u32(executed);
    (void)fz_line_text(" retained=");
    (void)fz_line_u32(retained);
    (void)fz_line_text(" seed=");
    (void)fz_line_hex64(corpus->seed);
    (void)fz_line_text(" generation=");
    (void)fz_line_hex64(fz_generation());
    (void)fz_line_text("\n");
    fz_line_flush();
    return 0;
}

int user_main(long argc, char **argv)
{
    struct fz_corpus corpus;
    long length;
    int status;

    if (!fz_view_ready()) {
        fz_line_reset();
        (void)fz_line_text("[FUZZ] DRIVER error=view\n");
        fz_line_flush();
        return 20;
    }

    /*
     * fuzz.syscall_bounds runs the same image with argv[0]="bounds" to prove
     * the view is mapped into a process started by a kernel test. It must not
     * launch a campaign in the middle of the self-test suite.
     */
    if (argc > 0 && fz_streq(argv[0], "bounds")) {
        fz_line_reset();
        (void)fz_line_text("[FUZZ] BOUNDS view=1 abi=");
        (void)fz_line_u32(UAPI_FUZZ_ABI);
        (void)fz_line_text("\n");
        fz_line_flush();
        return 0;
    }

    length = fz_read_file(FZ_CORPUS_PATH, fz_corpus_buffer,
                          sizeof(fz_corpus_buffer));
    if (length <= 0 ||
        !fz_corpus_parse(fz_corpus_buffer, (size_t)length, &corpus)) {
        fz_line_reset();
        (void)fz_line_text("[FUZZ] DRIVER error=corpus\n");
        fz_line_flush();
        return 21;
    }

    status = fz_campaign(&corpus);
    fz_line_reset();
    (void)fz_line_text("[FUZZ] DRIVER exit status=");
    (void)fz_line_u32((uint32_t)status);
    (void)fz_line_text("\n");
    fz_line_flush();
    return status;
}
