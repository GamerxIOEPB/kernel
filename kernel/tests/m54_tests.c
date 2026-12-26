#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/fuzz.h>
#include <uapi/syscall.h>

#include <kernel/block.h>
#include <kernel/boot.h>
#include <kernel/ci_contract.h>
#include <kernel/config.h>
#include <kernel/cpu.h>
#include <kernel/fuzz.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m54_tests.h>
#include <kernel/net.h>
#include <kernel/net_socket.h>
#include <kernel/perf.h>
#include <kernel/printf.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>
#include <kernel/vm.h>

#define M54_ELF_CAPACITY (256u * 1024u)
#if CONFIG_COVERAGE
/*
 * Instrumented TCG boots run the perf probe scenarios far slower than native
 * KVM. user_process_wait() bounds wall-clock TSC time, so give the fork and
 * futex samples a wider budget to finish under coverage TCG.
 */
#define M54_USER_WAIT_SECONDS 240u
#else
#define M54_USER_WAIT_SECONDS 60u
#endif
#define M54_PROBE_PATH "/perfprobe.out"
#define M54_TMPFS_PATH "/m54-perf.tmp"
#define M54_FILE_MAGIC 0x4d353450u
#define M54_FILE_VERSION 1u
#define M54_FILE_MAX_SAMPLES 32u
#define M54_GETPID_SAMPLES 32u
#define M54_FORK_SAMPLES 8u
#define M54_FUTEX_SAMPLES 16u
#define M54_VFS_SAMPLES 16u
#define M54_TMPFS_SAMPLES 16u
#define M54_TCP_SAMPLES 8u
#define M54_BLOCK_SAMPLES 8u
#define M54_TCP_PORT 39540u
#if CONFIG_COVERAGE
/*
 * Instrumented TCG fork+waitpid samples can exceed several seconds; keep the
 * sanity bound well above the observed latency while still rejecting runaway
 * samples. The scenario itself is bounded by M54_USER_WAIT_SECONDS.
 */
#define M54_SAMPLE_BOUND_NS (20ull * 1000000000ull)
#else
#define M54_SAMPLE_BOUND_NS (5ull * 1000000000ull)
#endif
#define M54_TMPFS_DATA_SIZE 512u

struct m54_probe_header {
    uint32_t magic;
    uint16_t version;
    uint16_t mode;
    uint32_t count;
    uint32_t reserved;
};

struct m54_probe_sample {
    uint64_t start;
    uint64_t end;
};

struct m54_run_result {
    bool completed;
    int status;
    int signal;
};

struct m54_baseline {
    bool valid;
    struct vfs_ref_stats refs;
    uint64_t mapped_pages;
    uint64_t unmapped_pages;
    uint64_t page_allocations;
    uint64_t page_frees;
    uint64_t opens;
    uint64_t closes;
    uint32_t sockets;
};

static uint8_t m54_elf[M54_ELF_CAPACITY];
static uint8_t m54_file_buffer[sizeof(struct m54_probe_header) +
                              M54_FILE_MAX_SAMPLES *
                                  sizeof(struct m54_probe_sample)];
static struct user_process m54_process;
static bool m54_process_live;
static struct m54_baseline m54_before;

static struct vfs_cred m54_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static bool m54_contains(const char *text, const char *needle)
{
    size_t length = strlen(needle);

    if (length == 0u) {
        return true;
    }
    for (size_t i = 0; text[i] != '\0'; i++) {
        if (strncmp(text + i, needle, length) == 0) {
            return true;
        }
        if (text[i + 1u] == '\0') {
            break;
        }
    }
    return false;
}

static size_t m54_find(const char *text, const char *needle)
{
    size_t length = strlen(needle);

    for (size_t i = 0; text[i] != '\0'; i++) {
        if (strncmp(text + i, needle, length) == 0) {
            return i;
        }
        if (text[i + 1u] == '\0') {
            break;
        }
    }
    return SIZE_MAX;
}

static int m54_unlink_if_present(const char *path)
{
    int status = vfs_unlink(path, m54_root_cred());

    if (status == 0 || status == -UAPI_ENOENT) {
        return 0;
    }
    return status;
}

static void m54_capture_baseline(void)
{
    const struct vm_stats *vm;
    const struct vfs_stats *vfs;

    if (m54_before.valid) {
        return;
    }
    (void)m54_unlink_if_present(M54_PROBE_PATH);
    (void)m54_unlink_if_present(M54_TMPFS_PATH);
    vfs_get_ref_stats(&m54_before.refs);
    vm = vm_get_stats();
    vfs = vfs_get_stats();
    m54_before.mapped_pages = vm->mapped_pages;
    m54_before.unmapped_pages = vm->unmapped_pages;
    m54_before.page_allocations = vm->page_allocations;
    m54_before.page_frees = vm->page_frees;
    m54_before.opens = vfs->opens;
    m54_before.closes = vfs->closes;
    m54_before.sockets = net_socket_count();
    m54_before.valid = true;
}

static long m54_read_file(const char *path, void *buffer, size_t capacity)
{
    struct vfs_file *file = NULL;
    long length;

    if (vfs_open(path, UAPI_O_RDONLY, 0, m54_root_cred(), &file) != 0) {
        return -1;
    }
    length = vfs_read(file, 0, buffer, capacity);
    vfs_file_put(file);
    return length;
}

static long m54_read_program(void)
{
    long length = m54_read_file("/bin/perfprobe", m54_elf, sizeof(m54_elf));

    if (length <= 0 || (size_t)length >= sizeof(m54_elf)) {
        return -1;
    }
    return length;
}

static bool m54_run_user(const char *mode, struct m54_run_result *result)
{
    const char *error = NULL;
    long length;

    if (result == NULL) {
        return false;
    }
    memset(result, 0, sizeof(*result));
    if (m54_process_live) {
        pr_error("m54: previous user scenario is still live; skipping %s",
                 mode);
        return false;
    }
    length = m54_read_program();
    if (length <= 0) {
        pr_error("m54: cannot read /bin/perfprobe");
        return false;
    }
    memset(&m54_process, 0, sizeof(m54_process));
    if (!user_process_load(&m54_process, m54_elf, (size_t)length, mode,
                           &error)) {
        pr_error("m54: user load failed: %s",
                 error != NULL ? error : "unknown error");
        return false;
    }
    if (!user_process_start(&m54_process)) {
        user_process_destroy(&m54_process);
        return false;
    }
    if (!user_process_wait(&m54_process, M54_USER_WAIT_SECONDS)) {
        pr_error("m54: %s timed out", mode);
        if (m54_process.completed) {
            user_process_destroy(&m54_process);
        } else {
            /*
             * The scheduler thread is still live. Unmapping its address
             * space or releasing its slot here would free state out from
             * under it; leave it intact and fail subsequent scenarios so the
             * run still reaches the test summary.
             */
            m54_process_live = true;
        }
        return false;
    }
    result->completed = true;
    result->status = m54_process.exit_status;
    result->signal = m54_process.exit_signal;
    user_process_destroy(&m54_process);
    return true;
}

static bool m54_parse_probe_file(uint16_t expected_mode,
                                 uint32_t expected_count,
                                 enum perf_probe_id id, uint32_t *recorded)
{
    struct m54_probe_header header;
    struct m54_probe_sample samples[M54_FILE_MAX_SAMPLES];
    size_t expected_size;
    long length;
    uint64_t previous_start = 0u;
    uint64_t previous_end = 0u;
    uint32_t count = 0u;
    int unlink_status;

    if (recorded == NULL || expected_count > M54_FILE_MAX_SAMPLES) {
        return false;
    }
    *recorded = 0u;
    memset(m54_file_buffer, 0, sizeof(m54_file_buffer));
    length = m54_read_file(M54_PROBE_PATH, m54_file_buffer,
                           sizeof(m54_file_buffer));
    unlink_status = m54_unlink_if_present(M54_PROBE_PATH);
    if (length < (long)sizeof(header) || unlink_status != 0) {
        return false;
    }
    memcpy(&header, m54_file_buffer, sizeof(header));
    if (header.magic != M54_FILE_MAGIC ||
        header.version != M54_FILE_VERSION ||
        header.mode != expected_mode || header.count != expected_count ||
        header.reserved != 0u) {
        return false;
    }
    expected_size = sizeof(header) +
                    (size_t)expected_count * sizeof(struct m54_probe_sample);
    if ((size_t)length != expected_size) {
        return false;
    }
    memcpy(samples, m54_file_buffer + sizeof(header),
           (size_t)expected_count * sizeof(struct m54_probe_sample));
    for (uint32_t i = 0u; i < expected_count; i++) {
        uint64_t cycles;
        uint64_t elapsed_ns;

        if (samples[i].end < samples[i].start) {
            return false;
        }
        if (i != 0u &&
            (samples[i].start < previous_start ||
             samples[i].end < previous_end)) {
            return false;
        }
        cycles = samples[i].end - samples[i].start;
        elapsed_ns = perf_tsc_to_ns(cycles);
        if (elapsed_ns > M54_SAMPLE_BOUND_NS) {
            return false;
        }
        if (!perf_probe_record(id, elapsed_ns)) {
            return false;
        }
        previous_start = samples[i].start;
        previous_end = samples[i].end;
        count++;
    }
    *recorded = count;
    return count == expected_count;
}

static bool m54_measure_user(const char *mode, uint16_t file_mode,
                             uint32_t count, enum perf_probe_id id,
                             struct m54_run_result *result, uint32_t *recorded)
{
    m54_capture_baseline();
    if (m54_unlink_if_present(M54_PROBE_PATH) != 0) {
        return false;
    }
    if (!m54_run_user(mode, result)) {
        return false;
    }
    if (result->status != 0 || result->signal != 0) {
        return false;
    }
    return m54_parse_probe_file(file_mode, count, id, recorded);
}

static bool m54_probe_vfs(uint32_t *vfs_recorded, uint32_t *tmpfs_recorded)
{
    struct vfs_ref_stats refs_before;
    struct vfs_ref_stats refs_after;
    const struct vfs_stats *vfs = vfs_get_stats();
    uint64_t opens_before = vfs->opens;
    uint64_t closes_before = vfs->closes;
    uint64_t reads_before = vfs->reads;
    uint64_t writes_before = vfs->writes;
    uint64_t stats_before = vfs->stats;
    uint32_t sockets_before = net_socket_count();
    uint8_t pattern[M54_TMPFS_DATA_SIZE];
    uint8_t readback[M54_TMPFS_DATA_SIZE];
    bool ok = true;

    if (vfs_recorded == NULL || tmpfs_recorded == NULL) {
        return false;
    }
    *vfs_recorded = 0u;
    *tmpfs_recorded = 0u;
    for (uint32_t i = 0u; i < sizeof(pattern); i++) {
        pattern[i] = (uint8_t)(i ^ 0x5au);
    }
    vfs_get_ref_stats(&refs_before);

    for (uint32_t sample = 0u; sample < M54_VFS_SAMPLES; sample++) {
        struct uapi_stat status_buffer;
        struct vfs_file *file = NULL;
        uint8_t buffer[256];
        uint64_t start;
        uint64_t end;
        long length;

        start = cpu_read_tsc();
        if (vfs_stat("/bin/hello", &status_buffer, m54_root_cred()) != 0) {
            ok = false;
            break;
        }
        if (vfs_open("/bin/hello", UAPI_O_RDONLY, 0, m54_root_cred(),
                     &file) != 0) {
            ok = false;
            break;
        }
        length = vfs_read(file, 0, buffer, sizeof(buffer));
        vfs_file_put(file);
        end = cpu_read_tsc();
        if (length <= 0 || end < start) {
            ok = false;
            break;
        }
        if (perf_tsc_to_ns(end - start) > M54_SAMPLE_BOUND_NS ||
            !perf_probe_record(PERF_PROBE_VFS,
                               perf_tsc_to_ns(end - start))) {
            ok = false;
            break;
        }
        (*vfs_recorded)++;
    }

    for (uint32_t sample = 0u; ok && sample < M54_TMPFS_SAMPLES; sample++) {
        struct vfs_file *file = NULL;
        uint64_t start;
        uint64_t end;
        long written;
        long read;

        pattern[0] = (uint8_t)sample;
        start = cpu_read_tsc();
        if (vfs_open(M54_TMPFS_PATH,
                     UAPI_O_CREAT | UAPI_O_WRONLY | UAPI_O_TRUNC, 0644u,
                     m54_root_cred(), &file) != 0) {
            ok = false;
            break;
        }
        written = vfs_write(file, 0, pattern, sizeof(pattern));
        vfs_file_put(file);
        if (written != (long)sizeof(pattern)) {
            ok = false;
            break;
        }
        file = NULL;
        if (vfs_open(M54_TMPFS_PATH, UAPI_O_RDONLY, 0, m54_root_cred(),
                     &file) != 0) {
            ok = false;
            break;
        }
        memset(readback, 0, sizeof(readback));
        read = vfs_read(file, 0, readback, sizeof(readback));
        vfs_file_put(file);
        end = cpu_read_tsc();
        if (read != (long)sizeof(readback) ||
            memcmp(pattern, readback, sizeof(pattern)) != 0 ||
            end < start) {
            ok = false;
            break;
        }
        if (perf_tsc_to_ns(end - start) > M54_SAMPLE_BOUND_NS ||
            !perf_probe_record(PERF_PROBE_TMPFS,
                               perf_tsc_to_ns(end - start))) {
            ok = false;
            break;
        }
        (*tmpfs_recorded)++;
    }

    if (m54_unlink_if_present(M54_TMPFS_PATH) != 0) {
        ok = false;
    }
    vfs_get_ref_stats(&refs_after);
    if (refs_after.files_used != refs_before.files_used ||
        refs_after.file_refs != refs_before.file_refs ||
        refs_after.inodes_used != refs_before.inodes_used ||
        refs_after.inode_refs != refs_before.inode_refs ||
        refs_after.dentries_used != refs_before.dentries_used ||
        refs_after.dentry_refs != refs_before.dentry_refs ||
        refs_after.mounts_used != refs_before.mounts_used ||
        refs_after.superblocks_used != refs_before.superblocks_used ||
        refs_after.superblock_refs != refs_before.superblock_refs) {
        ok = false;
    }
    if (vfs->opens - opens_before != vfs->closes - closes_before ||
        vfs->reads - reads_before < M54_TMPFS_SAMPLES ||
        vfs->writes - writes_before < M54_TMPFS_SAMPLES ||
        vfs->stats - stats_before < M54_VFS_SAMPLES ||
        net_socket_count() != sockets_before) {
        ok = false;
    }
    return ok && *vfs_recorded == M54_VFS_SAMPLES &&
           *tmpfs_recorded == M54_TMPFS_SAMPLES;
}

static void m54_sockaddr4(struct net_addr *address, uint32_t ipv4,
                          uint16_t port)
{
    memset(address, 0, sizeof(*address));
    address->family = NET_AF_INET;
    address->ipv4 = ipv4;
    address->port = port;
}

static void m54_close_socket(struct net_socket **socket)
{
    if (socket != NULL && *socket != NULL) {
        (void)net_socket_close(*socket);
        *socket = NULL;
    }
}

static bool m54_probe_tcp(uint32_t *recorded)
{
    struct net_socket *listener = NULL;
    struct net_socket *client = NULL;
    struct net_socket *accepted = NULL;
    struct net_addr address;
    uint32_t sockets_before = net_socket_count();
    uint8_t buffer[16];
    bool ok = true;

    if (recorded == NULL) {
        return false;
    }
    *recorded = 0u;
    if (net_find_device("lo") == NULL && !net_init()) {
        return false;
    }
    listener = net_socket_alloc(NET_AF_INET, NET_SOCK_STREAM, NET_IPPROTO_TCP);
    client = net_socket_alloc(NET_AF_INET, NET_SOCK_STREAM, NET_IPPROTO_TCP);
    if (listener == NULL || client == NULL) {
        ok = false;
    }
    if (ok) {
        m54_sockaddr4(&address, NET_IPV4_LOOPBACK, M54_TCP_PORT);
        if (net_socket_bind(listener, &address) != 0 ||
            net_socket_listen(listener, 2u) != 0 ||
            net_socket_connect(client, &address) != 0) {
            ok = false;
        }
    }
    if (ok) {
        accepted = net_socket_accept(listener, 1000u);
        if (accepted == NULL) {
            ok = false;
        }
    }
    for (uint32_t sample = 0u; ok && sample < M54_TCP_SAMPLES; sample++) {
        uint64_t start;
        uint64_t end;

        start = cpu_read_tsc();
        if (net_socket_send(client, "ping", 4u, 0, 1000u) != 4) {
            ok = false;
            break;
        }
        memset(buffer, 0, sizeof(buffer));
        if (net_socket_recv(accepted, buffer, sizeof(buffer), 0, 1000u) !=
                4 ||
            memcmp(buffer, "ping", 4u) != 0) {
            ok = false;
            break;
        }
        if (net_socket_send(accepted, "pong", 4u, 0, 1000u) != 4) {
            ok = false;
            break;
        }
        memset(buffer, 0, sizeof(buffer));
        if (net_socket_recv(client, buffer, sizeof(buffer), 0, 1000u) != 4 ||
            memcmp(buffer, "pong", 4u) != 0) {
            ok = false;
            break;
        }
        end = cpu_read_tsc();
        if (end < start ||
            perf_tsc_to_ns(end - start) > M54_SAMPLE_BOUND_NS ||
            !perf_probe_record(PERF_PROBE_TCP,
                               perf_tsc_to_ns(end - start))) {
            ok = false;
            break;
        }
        (*recorded)++;
    }
    m54_close_socket(&accepted);
    m54_close_socket(&client);
    m54_close_socket(&listener);
    if (net_socket_count() != sockets_before) {
        ok = false;
    }
    return ok && *recorded == M54_TCP_SAMPLES;
}

static bool m54_probe_block(uint32_t *recorded)
{
    struct block_device *device = block_find("vda");
    uint8_t buffer[BLOCK_SECTOR_SIZE];
    bool ok = true;

    if (recorded == NULL) {
        return false;
    }
    *recorded = 0u;
    if (device == NULL || device->sectors == 0u) {
        return false;
    }
    for (uint32_t sample = 0u; ok && sample < M54_BLOCK_SAMPLES; sample++) {
        uint64_t start;
        uint64_t end;

        memset(buffer, 0, sizeof(buffer));
        start = cpu_read_tsc();
        if (!block_read(device, 0u, 1u, buffer)) {
            ok = false;
            break;
        }
        end = cpu_read_tsc();
        if (end < start ||
            perf_tsc_to_ns(end - start) > M54_SAMPLE_BOUND_NS ||
            !perf_probe_record(PERF_PROBE_BLOCK,
                               perf_tsc_to_ns(end - start))) {
            ok = false;
            break;
        }
        (*recorded)++;
    }
    return ok && *recorded == M54_BLOCK_SAMPLES;
}

static bool m54_probe_stats_valid(enum perf_probe_id id)
{
    struct perf_stats stats;

    if (!perf_probe_stats(id, &stats)) {
        return false;
    }
    return stats.samples != 0u && stats.samples <= PERF_MAX_SAMPLES &&
           stats.min_ns <= stats.median_ns &&
           stats.median_ns <= stats.p95_ns &&
           stats.p95_ns <= stats.max_ns &&
           stats.max_ns <= M54_SAMPLE_BOUND_NS;
}

void m54_test_perf_getpid(void)
{
    const struct user_stats *before = user_get_stats();
    uint64_t loaded = before->loaded;
    uint64_t started = before->started;
    uint64_t exited = before->exited;
    struct m54_run_result result;
    struct perf_stats stats;
    char line[PERF_LINE_MAX];
    char cell[PERF_CELL_MAX];
    uint32_t recorded = 0u;

    KTEST_ASSERT(m54_measure_user("perf-getpid", 1u, M54_GETPID_SAMPLES,
                                  PERF_PROBE_GETPID, &result, &recorded));
    KTEST_ASSERT(result.completed && result.status == 0 &&
                 result.signal == 0);
    KTEST_ASSERT(recorded == M54_GETPID_SAMPLES);
    KTEST_ASSERT(perf_probe_stats(PERF_PROBE_GETPID, &stats));
    KTEST_ASSERT(stats.samples == M54_GETPID_SAMPLES);
    KTEST_ASSERT(m54_probe_stats_valid(PERF_PROBE_GETPID));
    KTEST_ASSERT(perf_report_line(PERF_PROBE_GETPID, line, sizeof(line)));
    KTEST_ASSERT(strlen(line) < 1024u);
    KTEST_ASSERT(m54_contains(line, "\"cell\":\""));
    perf_cell_name(cell, sizeof(cell));
    KTEST_ASSERT(m54_contains(line, cell));
    KTEST_ASSERT(m54_contains(line, "\"probe\":\"getpid\""));
    KTEST_ASSERT(user_get_stats()->loaded >= loaded + 1u);
    KTEST_ASSERT(user_get_stats()->started >= started + 1u);
    KTEST_ASSERT(user_get_stats()->exited >= exited + 1u);
    pr_info("m54: getpid samples=%u median_ns=%llu p95_ns=%llu "
            "max_ns=%llu cell=%s",
            (unsigned int)stats.samples,
            (unsigned long long)stats.median_ns,
            (unsigned long long)stats.p95_ns,
            (unsigned long long)stats.max_ns, cell);
}

void m54_test_perf_fork(void)
{
    const struct user_stats *before = user_get_stats();
    uint64_t forks = before->forks;
    uint64_t waits = before->waits;
    uint64_t reaps = before->reaps;
    uint64_t exited = before->exited;
    struct m54_run_result result;
    struct perf_stats stats;
    uint32_t recorded = 0u;

    KTEST_ASSERT(m54_measure_user("perf-fork", 2u, M54_FORK_SAMPLES,
                                  PERF_PROBE_FORK, &result, &recorded));
    KTEST_ASSERT(result.completed && result.status == 0 &&
                 result.signal == 0);
    KTEST_ASSERT(recorded == M54_FORK_SAMPLES);
    KTEST_ASSERT(perf_probe_stats(PERF_PROBE_FORK, &stats));
    KTEST_ASSERT(stats.samples == M54_FORK_SAMPLES);
    KTEST_ASSERT(m54_probe_stats_valid(PERF_PROBE_FORK));
    KTEST_ASSERT(user_get_stats()->forks - forks == M54_FORK_SAMPLES);
    KTEST_ASSERT(user_get_stats()->waits - waits == M54_FORK_SAMPLES);
    KTEST_ASSERT(user_get_stats()->reaps - reaps == M54_FORK_SAMPLES);
    KTEST_ASSERT(user_get_stats()->exited >= exited + M54_FORK_SAMPLES + 1u);
    pr_info("m54: fork samples=%u median_ns=%llu p95_ns=%llu "
            "forks=%llu waits=%llu reaps=%llu",
            (unsigned int)stats.samples,
            (unsigned long long)stats.median_ns,
            (unsigned long long)stats.p95_ns,
            (unsigned long long)(user_get_stats()->forks - forks),
            (unsigned long long)(user_get_stats()->waits - waits),
            (unsigned long long)(user_get_stats()->reaps - reaps));
}

void m54_test_perf_vfs(void)
{
    uint32_t vfs_recorded = 0u;
    uint32_t tmpfs_recorded = 0u;
    struct perf_stats vfs_stats;
    struct perf_stats tmpfs_stats;

    KTEST_ASSERT(m54_probe_vfs(&vfs_recorded, &tmpfs_recorded));
    KTEST_ASSERT(vfs_recorded == M54_VFS_SAMPLES);
    KTEST_ASSERT(tmpfs_recorded == M54_TMPFS_SAMPLES);
    KTEST_ASSERT(perf_probe_stats(PERF_PROBE_VFS, &vfs_stats));
    KTEST_ASSERT(perf_probe_stats(PERF_PROBE_TMPFS, &tmpfs_stats));
    KTEST_ASSERT(m54_probe_stats_valid(PERF_PROBE_VFS));
    KTEST_ASSERT(m54_probe_stats_valid(PERF_PROBE_TMPFS));
    KTEST_ASSERT(vfs_stats.samples == M54_VFS_SAMPLES);
    KTEST_ASSERT(tmpfs_stats.samples == M54_TMPFS_SAMPLES);
    pr_info("m54: vfs samples=%u median_ns=%llu p95_ns=%llu "
            "tmpfs samples=%u median_ns=%llu p95_ns=%llu",
            (unsigned int)vfs_stats.samples,
            (unsigned long long)vfs_stats.median_ns,
            (unsigned long long)vfs_stats.p95_ns,
            (unsigned int)tmpfs_stats.samples,
            (unsigned long long)tmpfs_stats.median_ns,
            (unsigned long long)tmpfs_stats.p95_ns);
}

void m54_test_perf_futex(void)
{
    const struct futex_stats *before = futex_get_stats();
    uint64_t wakes = before->wakes;
    uint64_t waits = before->waits;
    uint64_t rejected = before->rejected;
    struct m54_run_result result;
    struct perf_stats stats;
    uint32_t recorded = 0u;

    KTEST_ASSERT(m54_measure_user("perf-futex", 3u, M54_FUTEX_SAMPLES,
                                  PERF_PROBE_FUTEX, &result, &recorded));
    KTEST_ASSERT(result.completed && result.status == 0 &&
                 result.signal == 0);
    KTEST_ASSERT(recorded == M54_FUTEX_SAMPLES);
    KTEST_ASSERT(perf_probe_stats(PERF_PROBE_FUTEX, &stats));
    KTEST_ASSERT(stats.samples == M54_FUTEX_SAMPLES);
    KTEST_ASSERT(m54_probe_stats_valid(PERF_PROBE_FUTEX));
    KTEST_ASSERT(futex_get_stats()->wakes >= wakes + 2u * M54_FUTEX_SAMPLES);
    KTEST_ASSERT(futex_get_stats()->waits >= waits);
    KTEST_ASSERT(futex_get_stats()->rejected == rejected);
    KTEST_ASSERT(futex_get_stats()->active_waiters == 0u);
    pr_info("m54: futex samples=%u median_ns=%llu p95_ns=%llu "
            "waits=%llu wakes=%llu active=%llu",
            (unsigned int)stats.samples,
            (unsigned long long)stats.median_ns,
            (unsigned long long)stats.p95_ns,
            (unsigned long long)(futex_get_stats()->waits - waits),
            (unsigned long long)(futex_get_stats()->wakes - wakes),
            (unsigned long long)futex_get_stats()->active_waiters);
}

void m54_test_perf_report(void)
{
    static const enum perf_probe_id probes[] = {
        PERF_PROBE_GETPID, PERF_PROBE_FORK, PERF_PROBE_FUTEX,
        PERF_PROBE_VFS,    PERF_PROBE_TMPFS, PERF_PROBE_TCP,
        PERF_PROBE_BLOCK,
    };
    struct perf_stats under = {
        .samples = 10u,
        .min_ns = 100u,
        .max_ns = 500u,
        .median_ns = 200u,
        .p95_ns = 400u,
    };
    struct perf_stats over_median = under;
    struct perf_stats over_p95 = under;
    struct perf_stats empty;
    struct perf_budget budget = {.median_ns = 1000u, .p95_ns = 2000u};
    struct perf_budget missing = {0u, 0u};
    struct perf_stats tcp_stats;
    struct perf_stats block_stats;
    char line[PERF_LINE_MAX];
    char line_again[PERF_LINE_MAX];
    char aggregate[PERF_LINE_MAX];
    char aggregate_again[PERF_LINE_MAX];
    char cell[PERF_CELL_MAX];
    char expected_cell[PERF_CELL_MAX];
    const char *firmware = boot_firmware_name();
    const char *firmware_part;
    uint32_t tcp_recorded = 0u;
    uint32_t block_recorded = 0u;

    KTEST_ASSERT(m54_probe_tcp(&tcp_recorded));
    KTEST_ASSERT(m54_probe_block(&block_recorded));
    KTEST_ASSERT(tcp_recorded == M54_TCP_SAMPLES);
    KTEST_ASSERT(block_recorded == M54_BLOCK_SAMPLES);
    KTEST_ASSERT(perf_probe_available_count() == 7u);

    for (uint32_t i = 0u; i < sizeof(probes) / sizeof(probes[0]); i++) {
        static const char *const key_order[] = {
            "\"cell\":", "\"max_ns\":", "\"median_ns\":", "\"min_ns\":",
            "\"p95_ns\":", "\"probe\":", "\"samples\":", "\"schema\":",
            "\"source\":", "\"unit\":",
        };
        size_t previous = 0u;

        KTEST_ASSERT(perf_probe_available(probes[i]));
        KTEST_ASSERT(m54_probe_stats_valid(probes[i]));
        KTEST_ASSERT(perf_report_line(probes[i], line, sizeof(line)));
        KTEST_ASSERT(perf_report_line(probes[i], line_again,
                                      sizeof(line_again)));
        KTEST_ASSERT(strcmp(line, line_again) == 0);
        KTEST_ASSERT(strlen(line) < 1024u);
        KTEST_ASSERT(m54_contains(line, "\"schema\":1"));
        KTEST_ASSERT(m54_contains(line, "\"unit\":\"ns\""));
        KTEST_ASSERT(m54_contains(line, perf_tsc_source()));
        for (uint32_t key = 0u;
             key < sizeof(key_order) / sizeof(key_order[0]); key++) {
            size_t position = m54_find(line, key_order[key]);

            KTEST_ASSERT(position != SIZE_MAX);
            if (key != 0u) {
                KTEST_ASSERT(position > previous);
            }
            previous = position;
        }
    }

    KTEST_ASSERT(perf_aggregate_line(aggregate, sizeof(aggregate)));
    KTEST_ASSERT(perf_aggregate_line(aggregate_again, sizeof(aggregate_again)));
    KTEST_ASSERT(strcmp(aggregate, aggregate_again) == 0);
    KTEST_ASSERT(strlen(aggregate) < 1024u);
    perf_cell_name(cell, sizeof(cell));
    if (strcmp(firmware, "BIOS") == 0) {
        firmware_part = "bios";
    } else if (strcmp(firmware, "UEFI32") == 0 ||
               strcmp(firmware, "UEFI64") == 0) {
        firmware_part = "uefi";
    } else if (strcmp(firmware, "SBI") == 0) {
        firmware_part = "sbi";
    } else {
        firmware_part = "unknown";
    }
    (void)ksnprintf(expected_cell, sizeof(expected_cell), "%s-%s",
                    firmware_part, cpu_hypervisor_name());
    KTEST_ASSERT(strcmp(cell, expected_cell) == 0);
    KTEST_ASSERT(m54_contains(cell, "-"));
    KTEST_ASSERT(m54_contains(aggregate, "perf: schema=1"));
    KTEST_ASSERT(m54_contains(aggregate, cell));
    KTEST_ASSERT(m54_contains(aggregate, "probes=7"));
    KTEST_ASSERT(m54_contains(aggregate, "boot_to_idle_ns=0"));
    KTEST_ASSERT(m54_contains(aggregate, "selftest_ns=0"));
    KTEST_ASSERT(perf_tsc_frequency() != 0u);
    KTEST_ASSERT(strcmp(perf_tsc_source(), "limine") == 0 ||
                 strcmp(perf_tsc_source(), "cpu") == 0 ||
                 strcmp(perf_tsc_source(), "default") == 0);
    KTEST_ASSERT(perf_tsc_to_ns(0u) == 0u);
    KTEST_ASSERT(perf_tsc_to_ns(perf_tsc_frequency()) == 1000000000ull);

    KTEST_ASSERT(perf_budget_check(&under, &budget));
    over_median.median_ns = budget.median_ns + 1u;
    KTEST_ASSERT(!perf_budget_check(&over_median, &budget));
    over_p95.p95_ns = budget.p95_ns + 1u;
    KTEST_ASSERT(!perf_budget_check(&over_p95, &budget));
    memset(&empty, 0, sizeof(empty));
    KTEST_ASSERT(!perf_budget_check(&empty, &budget));
    KTEST_ASSERT(!perf_budget_check(&under, &missing));
    KTEST_ASSERT(!perf_budget_check(NULL, &budget));
    KTEST_ASSERT(!perf_budget_check(&under, NULL));
    KTEST_ASSERT(!perf_probe_record(PERF_PROBE_COUNT, 1u));
    KTEST_ASSERT(!perf_probe_available(PERF_PROBE_COUNT));
    KTEST_ASSERT(strcmp(perf_probe_name(PERF_PROBE_COUNT), "invalid") == 0);
    KTEST_ASSERT(!perf_probe_stats(PERF_PROBE_COUNT, &tcp_stats));
    KTEST_ASSERT(!perf_report_line(PERF_PROBE_COUNT, line, sizeof(line)));
    KTEST_ASSERT(!perf_report_line(PERF_PROBE_GETPID, NULL, sizeof(line)));
    KTEST_ASSERT(!perf_aggregate_line(NULL, sizeof(aggregate)));
    KTEST_ASSERT(perf_probe_stats(PERF_PROBE_TCP, &tcp_stats));
    KTEST_ASSERT(perf_probe_stats(PERF_PROBE_BLOCK, &block_stats));
    pr_info("m54: report probes=%u tcp_median_ns=%llu block_median_ns=%llu "
            "cell=%s source=%s freq_hz=%llu aggregate=%s",
            (unsigned int)perf_probe_available_count(),
            (unsigned long long)tcp_stats.median_ns,
            (unsigned long long)block_stats.median_ns,
            cell, perf_tsc_source(),
            (unsigned long long)perf_tsc_frequency(), aggregate);
}

void m54_test_ci_contract(void)
{
    static const char *const jobs[] = CI_CONTRACT_JOB_NAMES;
    static const char *const artifacts[] = CI_CONTRACT_ARTIFACT_NAMES;
    static const char *const expected_required[] = {
        "build", "docs", "tcg-matrix", "coverage",
    };
    uint32_t required_count = 0u;

    KTEST_ASSERT(CI_CONTRACT_SCHEMA == 1u);
    KTEST_ASSERT(strcmp(CI_CONTRACT_MILESTONE, "M54") == 0);
    KTEST_ASSERT(CI_CONTRACT_TIMEOUT_SECONDS == 3600u);
    KTEST_ASSERT(CI_CONTRACT_JOB_COUNT == 7u);
    KTEST_ASSERT(CI_CONTRACT_REQUIRED_COUNT == 4u);
    KTEST_ASSERT(CI_CONTRACT_ARTIFACT_COUNT == 4u);
    KTEST_ASSERT(CI_CONTRACT_FUZZ_SMOKE_OPS == 200u);
    KTEST_ASSERT(CI_CONTRACT_FUZZ_SMOKE_SEED == 1u);
    KTEST_ASSERT(CI_CONTRACT_FUZZ_SMOKE_BOOTS == 1u);
    KTEST_ASSERT(CI_CONTRACT_FULL_FUZZ_BUDGET_SECONDS == 900u);
    KTEST_ASSERT(CI_CONTRACT_FULL_FUZZ_BOOTS == 2u);
    KTEST_ASSERT(CI_CONTRACT_PERF_TOLERANCE == 0.25);
    KTEST_ASSERT(CI_CONTRACT_JOB_COUNT ==
                 (uint32_t)(sizeof(jobs) / sizeof(jobs[0])));
    KTEST_ASSERT(CI_CONTRACT_ARTIFACT_COUNT ==
                 (uint32_t)(sizeof(artifacts) / sizeof(artifacts[0])));
    KTEST_ASSERT(CI_CONTRACT_REQUIRED_CHECKS == 0x0fu);
    KTEST_ASSERT(strcmp(CI_CONTRACT_JOB_BUILD, "build") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_JOB_DOCS, "docs") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_JOB_TCG_MATRIX, "tcg-matrix") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_JOB_COVERAGE, "coverage") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_JOB_FUZZ_SMOKE, "fuzz-smoke") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_JOB_EVIDENCE_HASHES,
                        "evidence-hashes") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_JOB_NIGHTLY_KVM, "nightly-kvm") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_ARTIFACT_LOGS, "ci-logs") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_ARTIFACT_COVERAGE, "ci-coverage") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_ARTIFACT_FUZZ_CORPUS,
                        "ci-fuzz-corpus") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_ARTIFACT_PERF, "ci-perf") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_LOCAL_SCRIPT, "tools/ci-local.sh") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_LOCAL_TARGET, "ci") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_LOCAL_REQUIRED_MODE, "required") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_LOCAL_NIGHTLY_FUZZ_MODE,
                        "nightly-fuzz") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_LOCAL_NIGHTLY_MODE,
                        "nightly-kvm") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_PERF_TOOL, "tools/perf-budget.py") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_PERF_BASELINE,
                        "docs/perf-baseline.json") == 0);
    KTEST_ASSERT(strcmp(CI_CONTRACT_HOSTED_KVM,
                        "skipped_when_/dev/kvm_is_unavailable") == 0);

    for (uint32_t i = 0u; i < CI_CONTRACT_JOB_COUNT; i++) {
        bool required = (CI_CONTRACT_REQUIRED_CHECKS & (1u << i)) != 0u;

        KTEST_ASSERT(jobs[i] != NULL && jobs[i][0] != '\0');
        for (uint32_t j = i + 1u; j < CI_CONTRACT_JOB_COUNT; j++) {
            KTEST_ASSERT(strcmp(jobs[i], jobs[j]) != 0);
        }
        if (required) {
            KTEST_ASSERT(required_count <
                         (uint32_t)(sizeof(expected_required) /
                                    sizeof(expected_required[0])));
            KTEST_ASSERT(strcmp(jobs[i],
                                expected_required[required_count]) == 0);
            required_count++;
        }
    }
    KTEST_ASSERT(required_count == CI_CONTRACT_REQUIRED_COUNT);
    for (uint32_t i = 0u; i < CI_CONTRACT_ARTIFACT_COUNT; i++) {
        KTEST_ASSERT(artifacts[i] != NULL && artifacts[i][0] != '\0');
        for (uint32_t j = i + 1u; j < CI_CONTRACT_ARTIFACT_COUNT; j++) {
            KTEST_ASSERT(strcmp(artifacts[i], artifacts[j]) != 0);
        }
    }
    pr_info("m54: ci contract schema=%u jobs=%u required=%u artifacts=%u "
            "timeout=%u smoke_ops=%u smoke_seed=%u",
            (unsigned int)CI_CONTRACT_SCHEMA,
            (unsigned int)CI_CONTRACT_JOB_COUNT,
            (unsigned int)CI_CONTRACT_REQUIRED_COUNT,
            (unsigned int)CI_CONTRACT_ARTIFACT_COUNT,
            (unsigned int)CI_CONTRACT_TIMEOUT_SECONDS,
            (unsigned int)CI_CONTRACT_FUZZ_SMOKE_OPS,
            (unsigned int)CI_CONTRACT_FUZZ_SMOKE_SEED);
}

void m54_test_syscall_table(void)
{
    struct vfs_ref_stats refs;
    const struct vfs_stats *vfs = vfs_get_stats();
    const struct vm_stats *vm = vm_get_stats();
    struct uapi_stat status_buffer;
    int64_t inode_delta;
    int64_t dentry_delta;

    KTEST_ASSERT(UAPI_SYSCALL_MAX == 85u);
    KTEST_ASSERT(UAPI_SYSCALL_M54_MAX == UAPI_SYSCALL_M53_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M54_MAX == UAPI_SYSCALL_M52_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M54_MAX == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M53_MAX == 85u);
    KTEST_ASSERT(UAPI_SYSCALL_M52_MAX == 85u);
    KTEST_ASSERT(UAPI_SYSCALL_M51_MAX == 85u);
    KTEST_ASSERT(UAPI_SYSCALL_M50_MAX == 85u);
    KTEST_ASSERT(UAPI_SYSCALL_M49_MAX == 85u);
    KTEST_ASSERT(UAPI_SYSCALL_M48_MAX == 82u);
    KTEST_ASSERT(UAPI_FUZZ_ABI == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(UAPI_SYS_MOUNT == 27u);
    KTEST_ASSERT(UAPI_SYS_UMOUNT == 28u);
    KTEST_ASSERT(UAPI_SYS_CLONE == 83u);
    KTEST_ASSERT(UAPI_SYS_FUTEX == 84u);
    KTEST_ASSERT(UAPI_SYS_SET_TID_ADDRESS == 85u);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_is_valid(UAPI_SYSCALL_MAX));
    KTEST_ASSERT(!syscall_is_valid(0u));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(syscall_handler_address(UAPI_SYS_GETPID) != 0u);
    KTEST_ASSERT(syscall_handler_address(UAPI_SYS_CLONE) != 0u);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_GETPID), "getpid") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_CLONE), "clone") == 0);
    KTEST_ASSERT(syscall_invoke(UAPI_SYSCALL_MAX + 1u, 0u, 0u, 0u, 0u, 0u,
                                0u) == -UAPI_ENOSYS);
    KTEST_ASSERT(syscall_invoke(0u, 0u, 0u, 0u, 0u, 0u, 0u) ==
                 -UAPI_ENOSYS);
    KTEST_ASSERT(fuzz_boot_requested() == (CONFIG_FUZZ != 0));
#if CONFIG_FUZZ
    KTEST_ASSERT(fuzz_view_active());
#else
    KTEST_ASSERT(!fuzz_view_active());
#endif

    KTEST_ASSERT(m54_before.valid);
    vfs_get_ref_stats(&refs);
    inode_delta = (int64_t)refs.inodes_used -
                  (int64_t)m54_before.refs.inodes_used;
    dentry_delta = (int64_t)refs.dentries_used -
                   (int64_t)m54_before.refs.dentries_used;
    KTEST_ASSERT(refs.mounts_used == m54_before.refs.mounts_used);
    KTEST_ASSERT(refs.superblocks_used == m54_before.refs.superblocks_used);
    KTEST_ASSERT(refs.files_used == m54_before.refs.files_used);
    KTEST_ASSERT(refs.file_refs == m54_before.refs.file_refs);
    KTEST_ASSERT(refs.superblock_refs == m54_before.refs.superblock_refs);
    KTEST_ASSERT(refs.inode_refs == m54_before.refs.inode_refs);
    KTEST_ASSERT(refs.dentry_refs == m54_before.refs.dentry_refs);
    KTEST_ASSERT(inode_delta == 0);
    KTEST_ASSERT(dentry_delta == 0);
    KTEST_ASSERT(vfs->opens - m54_before.opens ==
                 vfs->closes - m54_before.closes);
    KTEST_ASSERT(vm->mapped_pages >= m54_before.mapped_pages);
    KTEST_ASSERT(vm->unmapped_pages >= m54_before.unmapped_pages);
    KTEST_ASSERT(vm->page_allocations >= m54_before.page_allocations);
    KTEST_ASSERT(vm->page_frees >= m54_before.page_frees);
    KTEST_ASSERT(net_socket_count() == m54_before.sockets);
    KTEST_ASSERT(vfs_stat(M54_PROBE_PATH, &status_buffer,
                          m54_root_cred()) == -UAPI_ENOENT);
    KTEST_ASSERT(vfs_stat(M54_TMPFS_PATH, &status_buffer,
                          m54_root_cred()) == -UAPI_ENOENT);
    pr_info("m54: syscall table count=%u abi=%u refs inodes=%lld dentries=%lld "
            "files=%u opens_delta=%llu closes_delta=%llu sockets=%u",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX,
            (long long)inode_delta, (long long)dentry_delta,
            (unsigned int)refs.files_used,
            (unsigned long long)(vfs->opens - m54_before.opens),
            (unsigned long long)(vfs->closes - m54_before.closes),
            (unsigned int)net_socket_count());
}
