#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/fuzz.h>
#include <uapi/syscall.h>

#include <kernel/compiler.h>
#include <kernel/config.h>
#include <kernel/elf.h>
#include <kernel/fuzz.h>
#include <kernel/kfs.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m53_tests.h>
#include <kernel/module.h>
#include <kernel/net.h>
#include <kernel/net_proto.h>
#include <kernel/ns.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>

#define M53_FNV_OFFSET 0xcbf29ce484222325ull
#define M53_FNV_PRIME 0x100000001b3ull
#define M53_CORPUS_BUFFER 4096u
#define M53_CORPUS_SEED 0x4d353346555a5a31ull
#define M53_KFS_SUPERBLOCK_SIZE 136u
#define M53_KFS_CHECKSUM_OFFSET 68u
#define M53_KFS_GENERATION_OFFSET 56u
#define M53_KFS_FLAGS_OFFSET 64u
#define M53_DRIVER_MAX (128u * 1024u)
#if CONFIG_COVERAGE
/*
 * Instrumented TCG boots run the FUZZ bounds probe slower than native KVM.
 * user_process_wait() bounds wall-clock TSC time, so give the probe a wider
 * budget to finish under coverage TCG.
 */
#define M53_DRIVER_WAIT_SECONDS 240u
#else
#define M53_DRIVER_WAIT_SECONDS 30u
#endif

static uint64_t m53_fn_bytes(uint64_t checksum, const void *data, size_t size)
{
    const uint8_t *bytes = data;

    for (size_t i = 0; i < size; i++) {
        checksum ^= bytes[i];
        checksum *= M53_FNV_PRIME;
    }
    return checksum;
}

static uint32_t m53_cfnv(const void *data, size_t size)
{
    const uint8_t *bytes = data;
    uint32_t hash = 2166136261u;

    for (size_t i = 0; i < size; i++) {
        hash ^= bytes[i];
        hash *= 16777619u;
    }
    return hash;
}

static void m53_store32(uint8_t *destination, uint32_t value)
{
    destination[0] = (uint8_t)value;
    destination[1] = (uint8_t)(value >> 8);
    destination[2] = (uint8_t)(value >> 16);
    destination[3] = (uint8_t)(value >> 24);
}

static void m53_store64(uint8_t *destination, uint64_t value)
{
    for (uint32_t i = 0; i < 8u; i++) {
        destination[i] = (uint8_t)(value >> (i * 8u));
    }
}

static bool m53_contains(const char *text, const char *needle)
{
    size_t needle_length = strlen(needle);

    if (needle_length == 0u) {
        return true;
    }
    for (size_t i = 0; text[i] != '\0'; i++) {
        if (strncmp(text + i, needle, needle_length) == 0) {
            return true;
        }
        if (text[i + 1] == '\0') {
            break;
        }
    }
    return false;
}

static void m53_reseal_corpus(uint8_t *buffer, size_t size)
{
    struct uapi_fuzz_corpus_header *header =
        (struct uapi_fuzz_corpus_header *)buffer;
    uint64_t checksum = M53_FNV_OFFSET;

    header->checksum = 0u;
    checksum = m53_fn_bytes(
        checksum, buffer, offsetof(struct uapi_fuzz_corpus_header, checksum));
    checksum = m53_fn_bytes(
        checksum,
        buffer + offsetof(struct uapi_fuzz_corpus_header, checksum) +
            sizeof(header->checksum),
        size - offsetof(struct uapi_fuzz_corpus_header, checksum) -
            sizeof(header->checksum));
    header->checksum = (uint32_t)checksum;
}

static size_t m53_build_corpus(uint8_t *buffer, size_t capacity,
                               const char *path)
{
    struct uapi_fuzz_corpus_header *header =
        (struct uapi_fuzz_corpus_header *)buffer;
    struct uapi_fuzz_corpus_entry *entry;
    uint8_t syscall_payload[24];
    size_t path_length = strlen(path) + 1u;
    size_t offset;
    size_t total;

    if (buffer == NULL || path == NULL) {
        return 0u;
    }
    total = UAPI_FUZZ_CORPUS_HEADER_SIZE +
            (UAPI_FUZZ_CORPUS_ENTRY_SIZE + sizeof(syscall_payload)) +
            (UAPI_FUZZ_CORPUS_ENTRY_SIZE + path_length);
    if (total > capacity) {
        return 0u;
    }
    memset(buffer, 0, total);
    for (uint32_t i = 0; i < sizeof(syscall_payload); i++) {
        syscall_payload[i] = (uint8_t)(0x30u + i);
    }

    header->magic = UAPI_FUZZ_CORPUS_MAGIC;
    header->version = UAPI_FUZZ_CORPUS_VERSION;
    header->header_size = UAPI_FUZZ_CORPUS_HEADER_SIZE;
    header->entry_count = 2u;
    header->flags = UAPI_FUZZ_CORPUS_FLAG_TRACE_ALL;
    header->seed = M53_CORPUS_SEED;
    header->max_inputs = 64u;
    header->max_mutations = 4u;
    header->max_input_size = UAPI_FUZZ_MAX_INPUT;
    header->total_size = (uint32_t)total;

    offset = UAPI_FUZZ_CORPUS_HEADER_SIZE;
    entry = (struct uapi_fuzz_corpus_entry *)(buffer + offset);
    entry->kind = UAPI_FUZZ_ENTRY_SYSCALL;
    entry->flags = UAPI_FUZZ_ENTRY_EXPECT_ACCEPT;
    entry->length = sizeof(syscall_payload);
    offset += UAPI_FUZZ_CORPUS_ENTRY_SIZE;
    memcpy(buffer + offset, syscall_payload, sizeof(syscall_payload));
    offset += sizeof(syscall_payload);

    entry = (struct uapi_fuzz_corpus_entry *)(buffer + offset);
    entry->kind = UAPI_FUZZ_ENTRY_PATH;
    entry->flags = UAPI_FUZZ_ENTRY_EXPECT_ACCEPT;
    entry->length = (uint32_t)path_length;
    offset += UAPI_FUZZ_CORPUS_ENTRY_SIZE;
    memcpy(buffer + offset, path, path_length);

    m53_reseal_corpus(buffer, total);
    return total;
}

static uint64_t m53_replay_corpus(const struct fuzz_corpus_view *corpus,
                                  struct fuzz_edgeset *set)
{
    memset(set, 0, sizeof(*set));
    for (uint32_t i = 0; i < corpus->entry_count; i++) {
        struct fuzz_corpus_entry_view entry;

        if (!fuzz_corpus_entry(corpus, i, &entry)) {
            return 0u;
        }
        for (uint32_t j = 0; j < entry.length; j++) {
            fuzz_edgeset_add(set, 0x100000u + i * 0x1000u + j, entry.data[j]);
        }
        fuzz_edgeset_add(set, 0x900000u + i, entry.length);
    }
    return fuzz_edgeset_checksum(set);
}

static bool m53_add_input_edges(struct fuzz_edgeset *set, const uint8_t *data,
                                size_t size)
{
    bool added = false;

    for (size_t i = 0; i < size; i++) {
        added |= fuzz_edgeset_add(set, 0x200000u + i, data[i]);
    }
    return added;
}

static void m53_build_kfs_superblock(uint8_t superblock[M53_KFS_SUPERBLOCK_SIZE])
{
    memset(superblock, 0, M53_KFS_SUPERBLOCK_SIZE);
    memcpy(superblock, "KFS1M7", 6u);
    m53_store32(superblock + 8u, 1u);      /* version */
    m53_store32(superblock + 12u, 4096u);  /* block_size */
    m53_store32(superblock + 16u, 256u);   /* total_blocks */
    m53_store32(superblock + 20u, 44u);    /* data_start */
    m53_store32(superblock + 24u, 256u);   /* inode_count */
    m53_store32(superblock + 28u, 4u);     /* inode_table_block */
    m53_store32(superblock + 32u, 2u);     /* block_bitmap_block */
    m53_store32(superblock + 36u, 3u);     /* inode_bitmap_block */
    m53_store32(superblock + 40u, 12u);    /* journal_start */
    m53_store32(superblock + 44u, 32u);    /* journal_blocks */
    m53_store32(superblock + 48u, 1u);     /* root_inode */
    m53_store64(superblock + M53_KFS_GENERATION_OFFSET, 1u);
    m53_store32(superblock + M53_KFS_FLAGS_OFFSET, 0u);
    m53_store32(superblock + M53_KFS_CHECKSUM_OFFSET, 0u);
    m53_store32(superblock + M53_KFS_CHECKSUM_OFFSET,
                m53_cfnv(superblock, M53_KFS_SUPERBLOCK_SIZE));
}

static uint16_t m53_ipv4_checksum(const void *data, size_t size)
{
    const uint8_t *bytes = data;
    uint32_t sum = 0u;

    for (size_t i = 0; i + 1u < size; i += 2u) {
        sum += (uint32_t)bytes[i] << 8;
        sum += bytes[i + 1u];
    }
    while ((sum >> 16) != 0u) {
        sum = (sum & 0xFFFFu) + (sum >> 16);
    }
    return (uint16_t)~sum;
}

static size_t m53_build_ipv4_frame(uint8_t *frame, size_t capacity,
                                   struct net_device *device, bool valid)
{
    struct net_eth_header *ethernet = (struct net_eth_header *)frame;
    struct net_ipv4_header *ipv4;
    uint16_t checksum;

    if (device == NULL || capacity < NET_ETH_HEADER + NET_IPV4_MIN_HEADER) {
        return 0u;
    }
    memset(frame, 0, NET_ETH_HEADER + NET_IPV4_MIN_HEADER);
    memcpy(ethernet->destination, device->mac, 6u);
    memcpy(ethernet->source, device->mac, 6u);
    ethernet->ethertype = net_htons(NET_ETHERTYPE_IPV4);
    ipv4 = (struct net_ipv4_header *)(frame + NET_ETH_HEADER);
    ipv4->version_ihl = 0x45u;
    ipv4->total_length = net_htons(NET_IPV4_MIN_HEADER);
    ipv4->ttl = 64u;
    ipv4->protocol = 253u; /* Experimental: accepted by IPv4, dropped by L4. */
    ipv4->source = net_htonl(NET_IPV4_LOOPBACK);
    ipv4->destination = net_htonl(NET_IPV4_LOOPBACK);
    checksum = m53_ipv4_checksum(ipv4, NET_IPV4_MIN_HEADER);
    if (!valid) {
        checksum ^= 0xFFFFu;
    }
    ipv4->checksum = net_htons(checksum);
    return NET_ETH_HEADER + NET_IPV4_MIN_HEADER;
}

#if CONFIG_FUZZ
static long m53_read_file(const char *path, void *buffer, size_t capacity)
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
#endif

void m53_test_corpus_replay(void)
{
    uint8_t buffer[M53_CORPUS_BUFFER];
    uint8_t corrupt[M53_CORPUS_BUFFER];
    struct fuzz_corpus_view corpus;
    struct fuzz_corpus_entry_view entry;
    struct fuzz_edgeset first;
    struct fuzz_edgeset second;
    uint8_t output_a[UAPI_FUZZ_MAX_INPUT];
    uint8_t output_b[UAPI_FUZZ_MAX_INPUT];
    size_t size;
    size_t length_a;
    size_t length_b;
    uint64_t state_a;
    uint64_t state_b;
    uint64_t checksum_a;
    uint64_t checksum_b;

    size = m53_build_corpus(buffer, sizeof(buffer), "/etc/motd");
    KTEST_ASSERT(size != 0u);
    KTEST_ASSERT(fuzz_corpus_parse(buffer, size, &corpus));
    KTEST_ASSERT(corpus.ready);
    KTEST_ASSERT(corpus.entry_count == 2u);
    KTEST_ASSERT(corpus.seed == M53_CORPUS_SEED);
    KTEST_ASSERT(fuzz_corpus_entry(&corpus, 0u, &entry));
    KTEST_ASSERT(entry.kind == UAPI_FUZZ_ENTRY_SYSCALL);
    KTEST_ASSERT(entry.length == 24u);
    KTEST_ASSERT(fuzz_corpus_entry(&corpus, 1u, &entry));
    KTEST_ASSERT(entry.kind == UAPI_FUZZ_ENTRY_PATH);
    KTEST_ASSERT(!fuzz_corpus_entry(&corpus, 2u, &entry));

    checksum_a = m53_replay_corpus(&corpus, &first);
    checksum_b = m53_replay_corpus(&corpus, &second);
    KTEST_ASSERT(checksum_a != 0u);
    KTEST_ASSERT(checksum_a == checksum_b);
    KTEST_ASSERT(first.count != 0u);
    KTEST_ASSERT(first.count == second.count);

    state_a = corpus.seed;
    state_b = corpus.seed;
    length_a = fuzz_mutate(&state_a, &corpus, 1u, output_a, sizeof(output_a));
    length_b = fuzz_mutate(&state_b, &corpus, 1u, output_b, sizeof(output_b));
    KTEST_ASSERT(length_a != 0u);
    KTEST_ASSERT(length_a == length_b);
    KTEST_ASSERT(state_a == state_b);
    KTEST_ASSERT(memcmp(output_a, output_b, length_a) == 0);

    memcpy(corrupt, buffer, size);
    corrupt[0] ^= 0x01u;
    KTEST_ASSERT(!fuzz_corpus_parse(corrupt, size, &corpus));

    memcpy(corrupt, buffer, size);
    corrupt[size - 1u] ^= 0x01u;
    KTEST_ASSERT(!fuzz_corpus_parse(corrupt, size, &corpus));

    memcpy(corrupt, buffer, size);
    corrupt[size] = 0x00u;
    KTEST_ASSERT(!fuzz_corpus_parse(corrupt, size + 1u, &corpus));

    memcpy(corrupt, buffer, size);
    ((struct uapi_fuzz_corpus_header *)corrupt)->entry_count = 0u;
    m53_reseal_corpus(corrupt, size);
    KTEST_ASSERT(!fuzz_corpus_parse(corrupt, size, &corpus));

    pr_info("m53: corpus replay entries=%u edges=%u checksum=%016llx mutation=%u seed=%016llx",
            (unsigned int)corpus.entry_count, (unsigned int)first.count,
            (unsigned long long)checksum_a, (unsigned int)length_a,
            (unsigned long long)M53_CORPUS_SEED);
}

void m53_test_coverage_feedback(void)
{
    struct fuzz_edgeset set;
    uint8_t input[] = "m53-fuzz";
    bool retained;
    bool duplicate;

    memset(&set, 0, sizeof(set));
    retained = m53_add_input_edges(&set, input, sizeof(input) - 1u);
    duplicate = m53_add_input_edges(&set, input, sizeof(input) - 1u);
    KTEST_ASSERT(retained);
    KTEST_ASSERT(!duplicate);
    KTEST_ASSERT(set.count == sizeof(input) - 1u);

#if CONFIG_FUZZ
    {
        struct fuzz_feedback before;
        struct fuzz_feedback after;

        memset(&before, 0, sizeof(before));
        memset(&after, 0, sizeof(after));
        KTEST_ASSERT(fuzz_feedback_snapshot(&before));
        KTEST_ASSERT(before.active);
        fuzz_coverage_note_edge(0x53u, 0x54u, 0x0000a5a5u);
        KTEST_ASSERT(fuzz_feedback_snapshot(&after));
        KTEST_ASSERT(after.active);
        KTEST_ASSERT(after.generation > before.generation);
        KTEST_ASSERT(after.unique_edges > before.unique_edges);
        KTEST_ASSERT(fuzz_feedback_retain(&before, &after));
        KTEST_ASSERT(!fuzz_feedback_retain(&after, &after));
    }
#else
    {
        struct fuzz_feedback feedback;

        memset(&feedback, 0, sizeof(feedback));
        KTEST_ASSERT(!fuzz_view_active());
        KTEST_ASSERT(!fuzz_feedback_snapshot(&feedback));
        KTEST_ASSERT(!fuzz_feedback_retain(&feedback, &feedback));
    }
#endif

    pr_info("m53: coverage feedback edges=%u retained=%u duplicate=%u view=%u",
            (unsigned int)set.count, (unsigned int)retained,
            (unsigned int)!duplicate, (unsigned int)fuzz_view_active());
}

void m53_test_syscall_bounds(void)
{
    const struct syscall_stats *before = syscall_get_stats();
    uint64_t calls_before = before->calls;
    uint64_t unknown_before = before->unknown;
    const struct syscall_stats *after;
#if CONFIG_FUZZ
    static struct user_process probe;
    static uint8_t image[M53_DRIVER_MAX];
    const char *error = NULL;
    long length;
#endif

    KTEST_ASSERT(syscall_invoke(0u, 0u, 0u, 0u, 0u, 0u, 0u) ==
                 -UAPI_ENOSYS);
    KTEST_ASSERT(syscall_invoke(UAPI_SYSCALL_MAX + 1u, 0u, 0u, 0u, 0u, 0u,
                                0u) == -UAPI_ENOSYS);
    KTEST_ASSERT(syscall_invoke(UINT64_MAX, 0u, 0u, 0u, 0u, 0u, 0u) ==
                 -UAPI_ENOSYS);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_OPEN, 0xdead0000ull,
                                UAPI_O_RDONLY, 0u, 0u, 0u, 0u) < 0);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_WRITE, UAPI_STDOUT_FILENO,
                                0xdead0000ull, 8u, 0u, 0u, 0u) < 0);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_MMAP, 0u, UINT64_MAX, 0u,
                                UAPI_MAP_ANONYMOUS | UAPI_MAP_PRIVATE, 0u,
                                0u) < 0);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_SOCKET, UINT64_MAX, UINT64_MAX,
                                UINT64_MAX, 0u, 0u, 0u) < 0);
    KTEST_ASSERT(!user_range_valid(0xdead0000ull, 8u, false));
    KTEST_ASSERT(user_range_valid(0u, 0u, false));

    after = syscall_get_stats();
    KTEST_ASSERT(after->calls >= calls_before + 7u);
    KTEST_ASSERT(after->unknown >= unknown_before + 3u);

#if CONFIG_FUZZ
    length = m53_read_file(FUZZ_DRIVER_PATH, image, sizeof(image) - 1u);
    KTEST_ASSERT(length > 0);
    KTEST_ASSERT(user_process_load(&probe, image, (size_t)length, "bounds",
                                   &error));
    KTEST_ASSERT(fuzz_map_view(&probe));
    KTEST_ASSERT(user_process_start(&probe));
    KTEST_ASSERT(user_process_wait(&probe, M53_DRIVER_WAIT_SECONDS));
    KTEST_ASSERT(probe.exit_status == 0);
    user_process_destroy(&probe);
#endif

    pr_info("m53: syscall bounds errors=7 calls=%llu unknown=%llu",
            (unsigned long long)(after->calls - calls_before),
            (unsigned long long)(after->unknown - unknown_before));
}

void m53_test_parser_seed(void)
{
    const struct kernel_module *elf_module = module_get(1u);
    const struct kernel_module *cpio_module = module_get(3u);
    struct net_device *loopback;
    uint8_t elf_copy[64];
    uint8_t cpio_copy[110];
    uint8_t kfs[M53_KFS_SUPERBLOCK_SIZE];
    uint8_t frame[NET_ETH_HEADER + NET_IPV4_MIN_HEADER];
    bool accepted = false;
    size_t frame_length;

    KTEST_ASSERT(elf_module != NULL && elf_module->data != NULL);
    KTEST_ASSERT(fuzz_parser_probe(UAPI_FUZZ_ENTRY_ELF, elf_module->data,
                                   elf_module->size, &accepted));
    KTEST_ASSERT(accepted);
    memcpy(elf_copy, elf_module->data, sizeof(elf_copy));
    elf_copy[0] = 0u;
    KTEST_ASSERT(fuzz_parser_probe(UAPI_FUZZ_ENTRY_ELF, elf_copy,
                                   sizeof(elf_copy), &accepted));
    KTEST_ASSERT(!accepted);

    KTEST_ASSERT(cpio_module != NULL && cpio_module->data != NULL);
    KTEST_ASSERT(fuzz_parser_probe(UAPI_FUZZ_ENTRY_CPIO, cpio_module->data,
                                   cpio_module->size, &accepted));
    KTEST_ASSERT(accepted);
    memset(cpio_copy, 0, sizeof(cpio_copy));
    KTEST_ASSERT(fuzz_parser_probe(UAPI_FUZZ_ENTRY_CPIO, cpio_copy,
                                   sizeof(cpio_copy), &accepted));
    KTEST_ASSERT(!accepted);

    m53_build_kfs_superblock(kfs);
    KTEST_ASSERT(fuzz_parser_probe(UAPI_FUZZ_ENTRY_KFS, kfs, sizeof(kfs),
                                   &accepted));
    KTEST_ASSERT(accepted);
    kfs[M53_KFS_CHECKSUM_OFFSET] ^= 0x01u;
    KTEST_ASSERT(fuzz_parser_probe(UAPI_FUZZ_ENTRY_KFS, kfs, sizeof(kfs),
                                   &accepted));
    KTEST_ASSERT(!accepted);

    loopback = net_find_device_in_ns(ns_current_net(), "lo");
    if (loopback == NULL) {
        KTEST_ASSERT(net_init());
        loopback = net_find_device_in_ns(ns_current_net(), "lo");
    }
    KTEST_ASSERT(loopback != NULL);
    frame_length = m53_build_ipv4_frame(frame, sizeof(frame), loopback, true);
    KTEST_ASSERT(frame_length != 0u);
    KTEST_ASSERT(fuzz_parser_probe(UAPI_FUZZ_ENTRY_NET, frame, frame_length,
                                   &accepted));
    KTEST_ASSERT(accepted);
    frame_length = m53_build_ipv4_frame(frame, sizeof(frame), loopback, false);
    KTEST_ASSERT(frame_length != 0u);
    KTEST_ASSERT(fuzz_parser_probe(UAPI_FUZZ_ENTRY_NET, frame, frame_length,
                                   &accepted));
    KTEST_ASSERT(!accepted);

    KTEST_ASSERT(fuzz_parser_probe(UAPI_FUZZ_ENTRY_PATH,
                                   (const uint8_t *)"/etc/motd", 9u,
                                   &accepted));
    KTEST_ASSERT(accepted);
    KTEST_ASSERT(fuzz_parser_probe(UAPI_FUZZ_ENTRY_PATH,
                                   (const uint8_t *)"/m53/missing", 12u,
                                   &accepted));
    KTEST_ASSERT(!accepted);
    KTEST_ASSERT(!fuzz_parser_probe(UAPI_FUZZ_ENTRY_BOUNDARY,
                                    (const uint8_t *)"x", 1u, &accepted));

    pr_info("m53: parser seed elf=1 cpio=1 kfs=1 net=1 path=1 rejects=5");
}

void m53_test_timeout(void)
{
    struct fuzz_watchdog watchdog;
    struct fuzz_watchdog long_watchdog;
    struct fuzz_triage_result result;
    uint8_t empty = 0u;
    char line[FUZZ_TRIAGE_LINE_MAX];
    uint64_t spins = 0u;

    memset(&watchdog, 0, sizeof(watchdog));
    KTEST_ASSERT(!fuzz_watchdog_arm(&watchdog, 0u));
    KTEST_ASSERT(fuzz_watchdog_arm(&watchdog, 2u));
    while (!fuzz_watchdog_check(&watchdog)) {
        spins++;
        if (spins > 100000000ull) {
            break;
        }
    }
    KTEST_ASSERT(watchdog.expired);
    KTEST_ASSERT(!watchdog.armed);
    KTEST_ASSERT(watchdog.checks != 0u);
    KTEST_ASSERT(spins != 0u);

    memset(&long_watchdog, 0, sizeof(long_watchdog));
    KTEST_ASSERT(fuzz_watchdog_arm(&long_watchdog, 60000u));
    KTEST_ASSERT(!fuzz_watchdog_check(&long_watchdog));
    KTEST_ASSERT(!long_watchdog.expired);

    memset(&result, 0, sizeof(result));
    result.kind = FUZZ_CRASH_TIMEOUT;
    KTEST_ASSERT(fuzz_triage_format(&result, &empty, 0u, line, sizeof(line)));
    KTEST_ASSERT(m53_contains(line, "kind=timeout"));

    pr_info("m53: watchdog timeout_ms=%u checks=%u spins=%llu expired=%u",
            (unsigned int)watchdog.timeout_ms, (unsigned int)watchdog.checks,
            (unsigned long long)spins, (unsigned int)watchdog.expired);
}

void m53_test_crash_triage(void)
{
    uint8_t input[256];
    uint8_t minimized_a[256];
    uint8_t minimized_b[256];
    uint8_t no_trigger[32];
    struct fuzz_triage_result first;
    struct fuzz_triage_result second;
    char line[FUZZ_TRIAGE_LINE_MAX];
    size_t size = 0u;

    input[size++] = 0x11u;
    memcpy(input + size, "CRSH", 4u);
    size += 4u;
    memset(input + size, 0x41u, 192u);
    size += 192u;
    input[size++] = 0x5au;

    memset(&first, 0, sizeof(first));
    memset(&second, 0, sizeof(second));
    KTEST_ASSERT(fuzz_triage_minimize(input, size, FUZZ_CRASH_FAULT, &first,
                                      minimized_a, sizeof(minimized_a)));
    KTEST_ASSERT(fuzz_triage_minimize(input, size, FUZZ_CRASH_FAULT, &second,
                                      minimized_b, sizeof(minimized_b)));
    KTEST_ASSERT(first.original_size == size);
    KTEST_ASSERT(first.minimized_size <= size);
    KTEST_ASSERT(first.minimized_size >= 5u);
    KTEST_ASSERT(minimized_a[first.minimized_size - 1u] == 0x5au);
    KTEST_ASSERT(memcmp(minimized_a, minimized_b, first.minimized_size) == 0);
    KTEST_ASSERT(first.checksum == second.checksum);
    KTEST_ASSERT(fuzz_triage_format(&first, minimized_a, first.minimized_size,
                                    line, sizeof(line)));
    KTEST_ASSERT(m53_contains(line, "[FUZZ] TRIAGE kind=fault "));
    KTEST_ASSERT(m53_contains(line, "data="));

    memset(no_trigger, 0x42u, sizeof(no_trigger));
    KTEST_ASSERT(!fuzz_triage_minimize(no_trigger, sizeof(no_trigger),
                                       FUZZ_CRASH_SYNTHETIC, &first,
                                       minimized_a, sizeof(minimized_a)));
    KTEST_ASSERT(!fuzz_triage_minimize(NULL, size, FUZZ_CRASH_PANIC, &first,
                                       minimized_a, sizeof(minimized_a)));

    pr_info("m53: crash triage kind=%s original=%u minimized=%u checksum=%016llx line=%u",
            fuzz_crash_kind_name(first.kind), (unsigned int)first.original_size,
            (unsigned int)first.minimized_size,
            (unsigned long long)first.checksum, (unsigned int)strlen(line));
}

void m53_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX == 85u);
    KTEST_ASSERT(UAPI_SYSCALL_M53_MAX == UAPI_SYSCALL_M52_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M53_MAX == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(UAPI_FUZZ_ABI == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_is_valid(UAPI_SYSCALL_MAX));
    KTEST_ASSERT(!syscall_is_valid(0u));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(fuzz_boot_requested() == (CONFIG_FUZZ != 0));
#if CONFIG_FUZZ
    KTEST_ASSERT(fuzz_view_active());
#else
    KTEST_ASSERT(!fuzz_view_active());
#endif

    pr_info("m53: syscall table count=%u abi=%u fuzz_build=%u view=%u",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX,
            (unsigned int)CONFIG_FUZZ, (unsigned int)fuzz_view_active());
}
