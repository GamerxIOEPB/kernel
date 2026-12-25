#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/fuzz.h>
#include <uapi/syscall.h>

#include <kernel/boot.h>
#include <kernel/compiler.h>
#include <kernel/config.h>
#include <kernel/coverage.h>
#include <kernel/cpu.h>
#include <kernel/elf.h>
#include <kernel/fuzz.h>
#include <kernel/io.h>
#include <kernel/kfs.h>
#include <kernel/log.h>
#include <kernel/net.h>
#include <kernel/ns.h>
#include <kernel/paging.h>
#include <kernel/panic.h>
#include <kernel/pmm.h>
#include <kernel/printf.h>
#include <kernel/qemu.h>
#include <kernel/string.h>
#include <kernel/user.h>
#include <kernel/vfs.h>

#define FUZZ_FNV_OFFSET 0xcbf29ce484222325ull
#define FUZZ_FNV_PRIME 0x100000001b3ull
#define FUZZ_MUTATION_OPS 5u
#define FUZZ_DRIVER_MAX (128u * 1024u)

#if CONFIG_FUZZ
static struct uapi_fuzz_view *coverage_view;
static uint64_t coverage_view_physical;
static bool coverage_view_ready;
static uint8_t driver_image[FUZZ_DRIVER_MAX];
static uint8_t boot_corpus[UAPI_FUZZ_CORPUS_MAX_BYTES];
static struct user_process driver_process;
#endif

static const char *corpus_error = "corpus is not initialized";

static uint64_t fuzz_checksum_bytes(uint64_t checksum, const void *data,
                                    size_t size)
{
    const uint8_t *bytes = data;

    for (size_t i = 0; i < size; i++) {
        checksum ^= bytes[i];
        checksum *= FUZZ_FNV_PRIME;
    }
    return checksum;
}

static uint64_t fuzz_checksum(const void *data, size_t size)
{
    return fuzz_checksum_bytes(FUZZ_FNV_OFFSET, data, size);
}

static bool fuzz_corpus_fail(const char *message)
{
    corpus_error = message;
    return false;
}

bool fuzz_corpus_parse(const void *data, size_t size,
                       struct fuzz_corpus_view *corpus)
{
    const struct uapi_fuzz_corpus_header *header;
    uint64_t checksum;
    size_t offset;

    if (corpus == NULL || data == NULL) {
        return fuzz_corpus_fail("missing corpus data");
    }
    memset(corpus, 0, sizeof(*corpus));
    if (size < sizeof(*header) || size > UAPI_FUZZ_CORPUS_MAX_BYTES) {
        return fuzz_corpus_fail("corpus size is outside the bound");
    }
    header = data;
    if (header->magic != UAPI_FUZZ_CORPUS_MAGIC) {
        return fuzz_corpus_fail("corpus magic is invalid");
    }
    if (header->version != UAPI_FUZZ_CORPUS_VERSION ||
        header->header_size != UAPI_FUZZ_CORPUS_HEADER_SIZE) {
        return fuzz_corpus_fail("corpus version is unsupported");
    }
    if (header->total_size != size) {
        return fuzz_corpus_fail("corpus length does not match the header");
    }
    if (header->entry_count == 0u ||
        header->entry_count > UAPI_FUZZ_CORPUS_MAX_ENTRIES) {
        return fuzz_corpus_fail("corpus entry count is outside the bound");
    }
    if (header->max_input_size == 0u ||
        header->max_input_size > UAPI_FUZZ_MAX_INPUT ||
        header->max_mutations == 0u || header->max_mutations > 32u ||
        header->max_inputs == 0u || header->max_inputs > 100000u) {
        return fuzz_corpus_fail("corpus limits are outside the bound");
    }

    checksum = FUZZ_FNV_OFFSET;
    checksum = fuzz_checksum_bytes(
        checksum, data, offsetof(struct uapi_fuzz_corpus_header, checksum));
    checksum = fuzz_checksum_bytes(
        checksum,
        (const uint8_t *)data +
            offsetof(struct uapi_fuzz_corpus_header, checksum) +
            sizeof(header->checksum),
        size - offsetof(struct uapi_fuzz_corpus_header, checksum) -
            sizeof(header->checksum));
    if ((uint32_t)checksum != header->checksum) {
        return fuzz_corpus_fail("corpus checksum does not match");
    }

    offset = header->header_size;
    for (uint32_t i = 0; i < header->entry_count; i++) {
        const struct uapi_fuzz_corpus_entry *entry;

        if (offset > size || size - offset < sizeof(*entry)) {
            return fuzz_corpus_fail("corpus entry table is truncated");
        }
        entry = (const struct uapi_fuzz_corpus_entry *)((const uint8_t *)data +
                                                        offset);
        if (entry->length > header->max_input_size ||
            entry->length > size - offset - sizeof(*entry)) {
            return fuzz_corpus_fail("corpus entry length is outside the bound");
        }
        if (entry->kind > UAPI_FUZZ_ENTRY_HANG) {
            return fuzz_corpus_fail("corpus entry kind is unsupported");
        }
        offset += sizeof(*entry) + entry->length;
    }
    if (offset != size) {
        return fuzz_corpus_fail("corpus has trailing bytes");
    }

    corpus->data = data;
    corpus->size = size;
    corpus->ready = true;
    corpus->entry_count = header->entry_count;
    corpus->flags = header->flags;
    corpus->seed = header->seed;
    corpus->max_inputs = header->max_inputs;
    corpus->max_mutations = header->max_mutations;
    corpus->max_input_size = header->max_input_size;
    corpus->checksum = header->checksum;
    corpus_error = NULL;
    return true;
}

bool fuzz_corpus_entry(const struct fuzz_corpus_view *corpus, uint32_t index,
                       struct fuzz_corpus_entry_view *entry)
{
    size_t offset;

    if (corpus == NULL || !corpus->ready || entry == NULL ||
        index >= corpus->entry_count) {
        return false;
    }
    offset = UAPI_FUZZ_CORPUS_HEADER_SIZE;
    for (uint32_t i = 0; i < corpus->entry_count; i++) {
        const struct uapi_fuzz_corpus_entry *raw;

        if (offset > corpus->size ||
            corpus->size - offset < sizeof(struct uapi_fuzz_corpus_entry)) {
            return false;
        }
        raw = (const struct uapi_fuzz_corpus_entry *)(corpus->data + offset);
        if (offset + sizeof(*raw) > corpus->size ||
            raw->length > corpus->size - offset - sizeof(*raw)) {
            return false;
        }
        if (i == index) {
            entry->kind = raw->kind;
            entry->flags = raw->flags;
            entry->data = corpus->data + offset + sizeof(*raw);
            entry->length = raw->length;
            return true;
        }
        offset += sizeof(*raw) + raw->length;
    }
    return false;
}

const char *fuzz_corpus_error(void)
{
    return corpus_error != NULL ? corpus_error : "corpus is invalid";
}

uint64_t fuzz_rng_next(uint64_t *state)
{
    uint64_t value = *state;

    value ^= value >> 12;
    value ^= value << 25;
    value ^= value >> 27;
    *state = value;
    return value * 2685821657736338717ull;
}

size_t fuzz_mutate(uint64_t *state, const struct fuzz_corpus_view *corpus,
                   uint32_t parent, uint8_t *output, size_t capacity)
{
    struct fuzz_corpus_entry_view entry;
    size_t length;
    size_t limit;
    uint32_t rounds;

    if (state == NULL || corpus == NULL || output == NULL || capacity == 0u ||
        !fuzz_corpus_entry(corpus, parent, &entry)) {
        return 0;
    }
    limit = capacity < corpus->max_input_size ? capacity
                                              : corpus->max_input_size;
    length = entry.length < limit ? entry.length : limit;
    if (length != 0u) {
        memcpy(output, entry.data, length);
    }

    rounds = 1u + (uint32_t)(fuzz_rng_next(state) % corpus->max_mutations);
    for (uint32_t round = 0; round < rounds; round++) {
        uint32_t operation = (uint32_t)(fuzz_rng_next(state) % FUZZ_MUTATION_OPS);

        switch (operation) {
        case 0:
            if (length != 0u) {
                size_t position = (size_t)(fuzz_rng_next(state) % length);
                uint32_t bit = (uint32_t)(fuzz_rng_next(state) % 8u);

                output[position] ^= (uint8_t)(1u << bit);
            }
            break;
        case 1:
            if (length != 0u) {
                size_t position = (size_t)(fuzz_rng_next(state) % length);

                output[position] = (uint8_t)fuzz_rng_next(state);
            }
            break;
        case 2:
            if (length < limit) {
                size_t position =
                    (size_t)(fuzz_rng_next(state) % (length + 1u));

                memmove(output + position + 1u, output + position,
                        length - position);
                output[position] = (uint8_t)fuzz_rng_next(state);
                length++;
            }
            break;
        case 3:
            if (length > 1u) {
                size_t position = (size_t)(fuzz_rng_next(state) % length);

                memmove(output + position, output + position + 1u,
                        length - position - 1u);
                length--;
            }
            break;
        default:
            if (length < limit) {
                struct fuzz_corpus_entry_view other;
                uint32_t other_index =
                    (uint32_t)(fuzz_rng_next(state) % corpus->entry_count);

                if (fuzz_corpus_entry(corpus, other_index, &other) &&
                    other.length != 0u) {
                    size_t room = limit - length;
                    size_t maximum = other.length < room ? other.length : room;
                    size_t slice =
                        1u + (size_t)(fuzz_rng_next(state) % maximum);
                    size_t source = (size_t)(fuzz_rng_next(state) %
                                             (other.length - slice + 1u));
                    size_t destination =
                        (size_t)(fuzz_rng_next(state) % (length + 1u));

                    memmove(output + destination + slice,
                            output + destination, length - destination);
                    memcpy(output + destination, other.data + source, slice);
                    length += slice;
                }
            }
            break;
        }
    }
    return length;
}

bool fuzz_edgeset_add(struct fuzz_edgeset *set, uint64_t from, uint64_t to)
{
    uint64_t mixed;
    uint32_t bit;
    uint64_t mask;

    if (set == NULL) {
        return false;
    }
    mixed = from ^ (to << 1);
    mixed ^= mixed >> 33;
    mixed *= 0xff51afd7ed558ccdull;
    mixed ^= mixed >> 33;
    bit = (uint32_t)mixed & (FUZZ_EDGESET_BITS - 1u);
    mask = 1ull << (bit & 63u);
    if ((set->words[bit >> 6] & mask) != 0u) {
        return false;
    }
    set->words[bit >> 6] |= mask;
    set->count++;
    return true;
}

uint64_t fuzz_edgeset_checksum(const struct fuzz_edgeset *set)
{
    uint64_t checksum = FUZZ_FNV_OFFSET;

    if (set == NULL) {
        return 0u;
    }
    checksum = fuzz_checksum_bytes(checksum, set->words, sizeof(set->words));
    checksum = fuzz_checksum_bytes(checksum, &set->count, sizeof(set->count));
    return checksum;
}

bool fuzz_watchdog_arm(struct fuzz_watchdog *watchdog, uint32_t timeout_ms)
{
    uint64_t frequency;

    if (watchdog == NULL || timeout_ms == 0u) {
        return false;
    }
    frequency = boot_tsc_frequency();
    if (frequency == 0u) {
        return false;
    }
    memset(watchdog, 0, sizeof(*watchdog));
    watchdog->timeout_ms = timeout_ms;
    watchdog->start_tsc = cpu_read_tsc();
    watchdog->deadline_tsc =
        watchdog->start_tsc + (frequency / 1000u) * timeout_ms;
    if (watchdog->deadline_tsc <= watchdog->start_tsc) {
        watchdog->deadline_tsc = watchdog->start_tsc + 1u;
    }
    watchdog->armed = true;
    return true;
}

bool fuzz_watchdog_check(struct fuzz_watchdog *watchdog)
{
    if (watchdog == NULL || !watchdog->armed) {
        return false;
    }
    watchdog->checks++;
    if (cpu_read_tsc() >= watchdog->deadline_tsc) {
        watchdog->expired = true;
        watchdog->armed = false;
        return true;
    }
    return false;
}

const char *fuzz_crash_kind_name(uint32_t kind)
{
    switch (kind) {
    case FUZZ_CRASH_PANIC:
        return "panic";
    case FUZZ_CRASH_FAULT:
        return "fault";
    case FUZZ_CRASH_TIMEOUT:
        return "timeout";
    case FUZZ_CRASH_SYNTHETIC:
        return "synthetic";
    default:
        return "unknown";
    }
}

static bool fuzz_triage_trigger(const uint8_t *data, size_t size)
{
    if (data == NULL || size < 5u || data[size - 1u] != 0x5au) {
        return false;
    }
    for (size_t i = 0; i + 4u < size; i++) {
        if (data[i] == 'C' && data[i + 1u] == 'R' &&
            data[i + 2u] == 'S' && data[i + 3u] == 'H') {
            return true;
        }
    }
    return false;
}

bool fuzz_triage_minimize(const uint8_t *input, size_t size, uint32_t kind,
                          struct fuzz_triage_result *result,
                          uint8_t *minimized, size_t capacity)
{
    uint8_t work[UAPI_FUZZ_MAX_INPUT];
    size_t length;
    bool changed;

    if (input == NULL || result == NULL || minimized == NULL ||
        size == 0u || size > sizeof(work) || capacity < size) {
        return false;
    }
    memcpy(work, input, size);
    length = size;
    if (!fuzz_triage_trigger(work, length)) {
        return false;
    }

    /*
     * Greedy byte-removal delta debugging. The predicate is monotone over
     * the subsequence "CRSH ... 0x5a", so every accepted removal shrinks the
     * input and the loop terminates after at most size^2 probes.
     */
    do {
        changed = false;
        for (size_t i = 0; i < length; i++) {
            uint8_t saved = work[i];

            memmove(work + i, work + i + 1u, length - i - 1u);
            if (fuzz_triage_trigger(work, length - 1u)) {
                length--;
                changed = true;
                break;
            }
            memmove(work + i + 1u, work + i, length - i - 1u);
            work[i] = saved;
        }
    } while (changed);

    memset(result, 0, sizeof(*result));
    result->kind = kind;
    result->original_size = (uint32_t)size;
    result->minimized_size = (uint32_t)length;
    result->checksum = fuzz_checksum(work, length);
    memcpy(minimized, work, length);
    return true;
}

bool fuzz_triage_format(const struct fuzz_triage_result *result,
                        const uint8_t *minimized, size_t size, char *line,
                        size_t capacity)
{
    int offset;

    if (result == NULL || minimized == NULL || line == NULL ||
        size != result->minimized_size || capacity == 0u) {
        return false;
    }
    offset = ksnprintf(
        line, capacity,
        "[FUZZ] TRIAGE kind=%s original=%u minimized=%u checksum=%016llx data=",
        fuzz_crash_kind_name(result->kind), result->original_size,
        result->minimized_size, (unsigned long long)result->checksum);
    if (offset < 0 || (size_t)offset >= capacity) {
        return false;
    }
    for (size_t i = 0; i < size; i++) {
        int written = ksnprintf(line + offset, capacity - (size_t)offset,
                                "%02x", minimized[i]);

        if (written < 0 || (size_t)(offset + written) >= capacity) {
            return false;
        }
        offset += written;
    }
    return true;
}

bool fuzz_parser_probe(uint16_t kind, const uint8_t *data, size_t size,
                       bool *accepted)
{
    struct elf_image image;
    const char *error = NULL;
    struct uapi_stat status;
    char path[VFS_MAX_PATH];
    size_t length;

    if (data == NULL || accepted == NULL) {
        return false;
    }
    *accepted = false;

    switch (kind) {
    case UAPI_FUZZ_ENTRY_ELF:
        *accepted = elf_validate(data, size, &image, &error);
        return true;
    case UAPI_FUZZ_ENTRY_CPIO:
        *accepted = vfs_cpio_validate(data, size);
        return true;
    case UAPI_FUZZ_ENTRY_KFS:
        *accepted = kfs_validate_superblock(data, size);
        return true;
    case UAPI_FUZZ_ENTRY_PATH:
        length = size < sizeof(path) - 1u ? size : sizeof(path) - 1u;
        memcpy(path, data, length);
        path[length] = '\0';
        *accepted = vfs_stat(path, &status, (struct vfs_cred){0u, 0u}) == 0;
        return true;
    case UAPI_FUZZ_ENTRY_NET: {
        struct net_device *loopback =
            net_find_device_in_ns(ns_current_net(), "lo");
        struct net_stats before;
        struct net_stats after;

        if (loopback == NULL) {
            if (!net_init()) {
                return false;
            }
            loopback = net_find_device_in_ns(ns_current_net(), "lo");
            if (loopback == NULL) {
                return false;
            }
        }
        before = *net_get_stats();
        net_input(loopback, data, size);
        after = *net_get_stats();
        *accepted = after.ipv4_rx > before.ipv4_rx;
        return true;
    }
    default:
        return false;
    }
}

#if CONFIG_FUZZ
bool fuzz_init(void)
{
    if (coverage_view_ready) {
        return true;
    }
    coverage_view_physical = pmm_alloc_frame();
    if (coverage_view_physical == 0u) {
        return false;
    }
    coverage_view = paging_phys_to_virt(coverage_view_physical);
    memset(coverage_view, 0, UAPI_FUZZ_VIEW_SIZE);
    coverage_view->magic = UAPI_FUZZ_VIEW_MAGIC;
    coverage_view->version = UAPI_FUZZ_VIEW_VERSION;
    coverage_view->active = 1u;
    coverage_view->generation = 0u;
    coverage_view->unique_edges = coverage_unique_edge_count();
    coverage_view->bitmap_bits = UAPI_FUZZ_BITMAP_BITS;
    coverage_view->result_head = 0u;
    coverage_view->result_records = UAPI_FUZZ_RESULT_RECORDS;
    coverage_view->abi = UAPI_FUZZ_ABI;
    __atomic_store_n(&coverage_view_ready, true, __ATOMIC_RELEASE);
    pr_info("fuzz: coverage view base=0x%llx size=%u version=%u bitmap_bits=%u",
            (unsigned long long)UAPI_FUZZ_VIEW_BASE,
            (unsigned int)UAPI_FUZZ_VIEW_SIZE,
            (unsigned int)UAPI_FUZZ_VIEW_VERSION,
            (unsigned int)UAPI_FUZZ_BITMAP_BITS);
    return true;
}

COVERAGE_API void fuzz_coverage_note_edge(uint64_t from, uint64_t to,
                                          uint32_t mixed)
{
    uint64_t generation;
    uint32_t bit;
    struct uapi_fuzz_edge *edge;

    if (!__atomic_load_n(&coverage_view_ready, __ATOMIC_RELAXED)) {
        return;
    }
    generation =
        __atomic_add_fetch(&coverage_view->generation, 1u, __ATOMIC_RELAXED);
    __atomic_add_fetch(&coverage_view->unique_edges, 1u, __ATOMIC_RELAXED);
    bit = mixed & (UAPI_FUZZ_BITMAP_BITS - 1u);
    __atomic_fetch_or(&coverage_view->bitmap[bit >> 3],
                      (uint8_t)(1u << (bit & 7u)), __ATOMIC_RELAXED);
    edge = &coverage_view->results[(generation - 1u) % UAPI_FUZZ_RESULT_RECORDS];
    edge->from = from;
    edge->to = to;
    __atomic_store_n(&edge->sequence, generation, __ATOMIC_RELEASE);
    __atomic_store_n(&coverage_view->result_head, generation, __ATOMIC_RELEASE);
}

bool fuzz_view_active(void)
{
    return __atomic_load_n(&coverage_view_ready, __ATOMIC_RELAXED);
}

bool fuzz_map_view(struct user_process *process)
{
    struct paging_query query;

    if (!fuzz_view_active() || process == NULL || process->root == 0u) {
        return false;
    }
    if (paging_query_root(process->root, UAPI_FUZZ_VIEW_BASE, &query) &&
        query.present) {
        return query.user && !query.writable;
    }
    return paging_map_page_root(process->root, UAPI_FUZZ_VIEW_BASE,
                                coverage_view_physical, PAGE_USER | PAGE_NX);
}

bool fuzz_feedback_snapshot(struct fuzz_feedback *feedback)
{
    if (!fuzz_view_active() || feedback == NULL) {
        return false;
    }
    memset(feedback, 0, sizeof(*feedback));
    feedback->active = true;
    feedback->generation =
        __atomic_load_n(&coverage_view->generation, __ATOMIC_ACQUIRE);
    feedback->unique_edges =
        __atomic_load_n(&coverage_view->unique_edges, __ATOMIC_ACQUIRE);
    feedback->bitmap_checksum =
        fuzz_checksum(coverage_view->bitmap, UAPI_FUZZ_BITMAP_BYTES);
    return true;
}
#else
bool fuzz_init(void)
{
    return true;
}

COVERAGE_API void fuzz_coverage_note_edge(uint64_t from, uint64_t to,
                                          uint32_t mixed)
{
    (void)from;
    (void)to;
    (void)mixed;
}

bool fuzz_view_active(void)
{
    return false;
}

bool fuzz_map_view(struct user_process *process)
{
    (void)process;
    return false;
}

bool fuzz_feedback_snapshot(struct fuzz_feedback *feedback)
{
    if (feedback != NULL) {
        memset(feedback, 0, sizeof(*feedback));
    }
    return false;
}
#endif

bool fuzz_feedback_retain(const struct fuzz_feedback *before,
                          const struct fuzz_feedback *after)
{
    if (before == NULL || after == NULL) {
        return false;
    }
    return after->generation > before->generation;
}

bool fuzz_boot_requested(void)
{
    const char *cmdline = boot_cmdline();

    /*
     * A FUZZ=1 image exists only to run the coverage-guided campaign, so the
     * self-test build diverts as soon as tests pass. Non-FUZZ builds never
     * divert unless a "fuzz=1" token is supplied explicitly, which makes the
     * resulting panic diagnosable rather than silent.
     */
    if (CONFIG_FUZZ) {
        return true;
    }
    if (cmdline == NULL) {
        return false;
    }
    for (const char *cursor = cmdline; *cursor != '\0';) {
        const char *start;

        while (*cursor == ' ' || *cursor == '\t') {
            cursor++;
        }
        start = cursor;
        while (*cursor != '\0' && *cursor != ' ' && *cursor != '\t') {
            cursor++;
        }
        if ((size_t)(cursor - start) == 6u &&
            memcmp(start, "fuzz=1", 6u) == 0) {
            return true;
        }
    }
    return false;
}

#if CONFIG_FUZZ
static long fuzz_read_file(const char *path, void *buffer, size_t capacity)
{
    struct vfs_cred cred = {0u, 0u};
    struct vfs_file *file = NULL;
    long length;

    if (capacity == 0u ||
        vfs_open(path, UAPI_O_RDONLY, 0u, cred, &file) != 0) {
        return -1;
    }
    length = vfs_read(file, 0u, buffer, capacity);
    vfs_file_put(file);
    return length;
}

static uint32_t fuzz_replay_parser_corpus(const uint8_t *data, size_t size)
{
    struct fuzz_corpus_view corpus;
    uint32_t mismatches = 0;

    if (!fuzz_corpus_parse(data, size, &corpus)) {
        pr_warn("fuzz: corpus rejected: %s", fuzz_corpus_error());
        return 1u;
    }
    for (uint32_t i = 0; i < corpus.entry_count; i++) {
        struct fuzz_corpus_entry_view entry;
        bool accepted = false;
        bool expected = false;

        if (!fuzz_corpus_entry(&corpus, i, &entry)) {
            pr_warn("fuzz: corpus entry %u is unreadable", (unsigned int)i);
            mismatches++;
            continue;
        }
        if (entry.kind == UAPI_FUZZ_ENTRY_NET &&
            (entry.flags & UAPI_FUZZ_ENTRY_NET_FRAME) == 0u) {
            /* Sockaddr seeds are executed by the ring-3 driver. */
            continue;
        }
        if (entry.kind != UAPI_FUZZ_ENTRY_ELF &&
            entry.kind != UAPI_FUZZ_ENTRY_CPIO &&
            entry.kind != UAPI_FUZZ_ENTRY_KFS &&
            entry.kind != UAPI_FUZZ_ENTRY_NET &&
            entry.kind != UAPI_FUZZ_ENTRY_PATH) {
            continue;
        }
        if (!fuzz_parser_probe(entry.kind, entry.data, entry.length,
                               &accepted)) {
            pr_warn("fuzz: parser probe kind=%u unavailable",
                    (unsigned int)entry.kind);
            mismatches++;
            continue;
        }
        if ((entry.flags & UAPI_FUZZ_ENTRY_EXPECT_ACCEPT) != 0u) {
            expected = true;
        } else if ((entry.flags & UAPI_FUZZ_ENTRY_EXPECT_REJECT) != 0u) {
            expected = false;
        } else {
            continue;
        }
        pr_info("[FUZZ] PARSER index=%u kind=%u accepted=%u expected=%u length=%u",
                (unsigned int)i, (unsigned int)entry.kind,
                (unsigned int)accepted, (unsigned int)expected,
                (unsigned int)entry.length);
        if (accepted != expected) {
            mismatches++;
        }
    }
    pr_info("[FUZZ] PARSER SUMMARY entries=%u mismatches=%u",
            (unsigned int)corpus.entry_count, (unsigned int)mismatches);
    return mismatches;
}

KERNEL_NORETURN void fuzz_boot_user(void)
{
    const char *error = NULL;
    struct fuzz_corpus_view corpus;
    long length;
    int status = -1;
    uint32_t mismatches;

    pr_info("fuzz: boot divert requested, corpus=%s driver=%s",
            FUZZ_CORPUS_PATH, FUZZ_DRIVER_PATH);
    interrupts_enable();
    if (!user_init()) {
        kpanic("fuzz: user initialization failed");
    }
    if (!vfs_boot_init()) {
        kpanic("fuzz: VFS initialization failed");
    }

    length = fuzz_read_file(FUZZ_CORPUS_PATH, boot_corpus,
                            sizeof(boot_corpus));
    if (length <= 0) {
        kpanic("fuzz: cannot read %s", FUZZ_CORPUS_PATH);
    }
    if (!fuzz_corpus_parse(boot_corpus, (size_t)length, &corpus)) {
        kpanic("fuzz: corpus rejected: %s", fuzz_corpus_error());
    }
    mismatches = fuzz_replay_parser_corpus(boot_corpus, (size_t)length);

    length = fuzz_read_file(FUZZ_DRIVER_PATH, driver_image,
                            sizeof(driver_image) - 1u);
    if (length <= 0) {
        kpanic("fuzz: cannot read %s", FUZZ_DRIVER_PATH);
    }
    if (!user_process_load(&driver_process, driver_image, (size_t)length,
                           FUZZ_DRIVER_PATH, &error)) {
        kpanic("fuzz: driver load failed: %s",
               error != NULL ? error : "unknown error");
    }
    if (!fuzz_map_view(&driver_process)) {
        kpanic("fuzz: cannot map the coverage view");
    }
    if (!user_process_start(&driver_process)) {
        kpanic("fuzz: driver start failed");
    }
    if (!user_process_wait(&driver_process, FUZZ_DRIVER_WAIT_SECONDS)) {
        struct fuzz_triage_result triage = {
            .kind = FUZZ_CRASH_TIMEOUT,
            .original_size = 0u,
            .minimized_size = 0u,
            .checksum = 0u,
        };
        char line[FUZZ_TRIAGE_LINE_MAX];

        if (fuzz_triage_format(&triage, (const uint8_t *)"", 0u, line,
                               sizeof(line))) {
            pr_info("%s", line);
        }
        user_process_destroy(&driver_process);
        coverage_dump();
        pr_info("[FUZZ] BOOT exit status=%d reason=timeout abi=%u",
                124, (unsigned int)UAPI_FUZZ_ABI);
        qemu_debug_exit(QEMU_EXIT_FAIL);
    }
    status = driver_process.exit_status;
    user_process_destroy(&driver_process);
    coverage_dump();
    if (mismatches != 0u) {
        pr_warn("[FUZZ] BOOT parser mismatches=%u", (unsigned int)mismatches);
    }
    pr_info("[FUZZ] BOOT exit status=%d parser_mismatches=%u abi=%u view=%u",
            status, (unsigned int)mismatches, (unsigned int)UAPI_FUZZ_ABI,
            (unsigned int)fuzz_view_active());
    qemu_debug_exit(status == 0 && mismatches == 0u ? QEMU_EXIT_PASS
                                                    : QEMU_EXIT_FAIL);
}
#else
KERNEL_NORETURN void fuzz_boot_user(void)
{
    kpanic("fuzz: boot divert requested in a non-FUZZ build");
}
#endif
