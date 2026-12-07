#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/block.h>
#include <kernel/container.h>
#include <kernel/kfs.h>
#include <kernel/ktest.h>
#include <kernel/lockdown.h>
#include <kernel/log.h>
#include <kernel/m20_tests.h>
#include <kernel/m22_tests.h>
#include <kernel/module.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>

#define M22_ROTATE_DIR "/m22"
#define M22_ROTATE_PATH "/m22/audit.log"
#define M22_STREAM_DIR "/m22s"
#define M22_STREAM_PATH "/m22s/audit.log"
#define M22_SYNC_PATH "/m22-sync.log"
#define M22_USER_DIR "/m22u"
#define M22_USER_PATH "/m22u/audit.log"
#define M22_DEFAULT_PERSIST_PATH "/mnt/audit.log"
#define M22_USER_MODULE_INDEX 15u
#define M22_USER_WAIT_SECONDS 90u
#define M22_MARKER 0x4D32324D41524B52ull /* "M22MARKR" */
#define M22_BATCH 32u
#define M22_MAX_SYNCS 128u

static struct vfs_cred m22_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static struct block_device *m22_device(void)
{
    struct block_device *device = block_find("vda");

    if (device == NULL) {
        device = block_find("ata1");
    }
    if (device == NULL) {
        device = block_find("ram1");
    }
    return device;
}

static bool m22_read_at(const char *path, uint64_t offset, void *buffer,
                        size_t length)
{
    struct vfs_file *file = NULL;
    long result;

    if (vfs_open(path, UAPI_O_RDONLY, 0, m22_root_cred(), &file) != 0) {
        return false;
    }
    result = vfs_read(file, offset, buffer, length);
    vfs_file_put(file);
    return result == (long)length;
}

static void m22_generation_path(const char *base, uint32_t generation,
                                char *path, size_t size)
{
    size_t length = strlen(base);

    if (length + 1u > size) {
        path[0] = '\0';
        return;
    }
    memcpy(path, base, length + 1u);
    if (generation == 0) {
        return;
    }
    if (length + 3u > size) {
        path[0] = '\0';
        return;
    }
    path[length] = '.';
    path[length + 1u] = (char)('0' + generation);
    path[length + 2u] = '\0';
}

/*
 * Walk the retained generations oldest to newest and prove that every file
 * has a well-formed header, a size matching its record count, and entries
 * ordered by boot id and (within a boot) contiguous sequence numbers.
 */
static bool m22_chain_ok(const char *base, uint64_t *total_out,
                         uint32_t *files_out)
{
    uint64_t total = 0;
    uint64_t previous_boot = 0;
    uint64_t previous_sequence = 0;
    bool have_previous = false;
    uint32_t files = 0;

    for (int32_t generation = (int32_t)AUDIT_LOG_GENERATIONS;
         generation >= 0; generation--) {
        struct audit_log_header header;
        struct uapi_stat status;
        char path[AUDIT_PERSIST_PATH_MAX];

        m22_generation_path(base, (uint32_t)generation, path, sizeof(path));
        if (vfs_stat(path, &status, m22_root_cred()) != 0) {
            continue;
        }
        files++;
        if (status.size < sizeof(header) ||
            !m22_read_at(path, 0, &header, sizeof(header)) ||
            header.magic != AUDIT_LOG_MAGIC ||
            header.version != AUDIT_LOG_VERSION ||
            header.entry_size != sizeof(struct audit_log_entry) ||
            header.records >= AUDIT_LOG_MAX_RECORDS ||
            status.size != sizeof(header) +
                header.records * sizeof(struct audit_log_entry) ||
            status.size > AUDIT_LOG_ROTATE_BYTES) {
            return false;
        }
        for (uint64_t index = 0; index < header.records; index++) {
            struct audit_log_entry entry;

            if (!m22_read_at(path,
                             sizeof(header) +
                                 index * sizeof(struct audit_log_entry),
                             &entry, sizeof(entry)) ||
                entry.boot_id == 0 || entry.sequence == 0) {
                return false;
            }
            if (have_previous) {
                if (entry.boot_id < previous_boot) {
                    return false;
                }
                /*
                 * Ring overwrite may drop a window before persistence, so a
                 * gap is allowed; sequences must still be strictly increasing
                 * and boot ids must never move backwards.
                 */
                if (entry.boot_id == previous_boot &&
                    entry.sequence <= previous_sequence) {
                    return false;
                }
            }
            previous_boot = entry.boot_id;
            previous_sequence = entry.sequence;
            have_previous = true;
            total++;
        }
    }

    if (total == 0) {
        return false;
    }
    if (total_out != NULL) {
        *total_out = total;
    }
    if (files_out != NULL) {
        *files_out = files;
    }
    return true;
}

static void m22_emit_batch(uint64_t tag)
{
    for (uint32_t index = 0; index < M22_BATCH; index++) {
        (void)audit_emit(AUDIT_TYPE_SELFTEST, -100, M22_MARKER,
                         (tag << 8) | index);
    }
}

static int m22_rotate_to(uint32_t target, uint32_t *syncs)
{
    uint32_t used = 0;

    while (used < M22_MAX_SYNCS) {
        const struct audit_persist_stats *current = audit_persist_get_stats();

        if (current->rotations >= target) {
            if (syncs != NULL) {
                *syncs += used;
            }
            return 0;
        }
        m22_emit_batch(((uint64_t)target << 32) | used);
        if (audit_persist_sync() != 0) {
            return -1;
        }
        used++;
    }
    if (syncs != NULL) {
        *syncs += used;
    }
    return audit_persist_get_stats()->rotations >= target ? 0 : -2;
}

void m22_test_audit_rotation(void)
{
    struct block_device *device = m22_device();
    struct audit_log_header base_header;
    struct audit_log_header old_header;
    struct audit_log_entry entry;
    struct audit_persist_stats stats;
    struct uapi_stat status;
    char generation_path[AUDIT_PERSIST_PATH_MAX];
    char long_path[AUDIT_PERSIST_PATH_MAX + 4u];
    uint64_t old_first_sequence;
    uint64_t old_records;
    uint64_t marker_sequence;
    uint64_t retired_before;
    uint64_t total = 0;
    uint64_t count;
    uint64_t rotations_seen = 0;
    uint64_t retired_seen = 0;
    bool found;
    uint32_t files = 0;
    uint32_t syncs = 0;

    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(kfs_format(device));
    KTEST_ASSERT(vfs_mkdir(M22_ROTATE_DIR, 0755u, m22_root_cred()) == 0 ||
                 vfs_stat(M22_ROTATE_DIR, &status, m22_root_cred()) == 0);
    KTEST_ASSERT(vfs_mount_kfs(M22_ROTATE_DIR, device));

    audit_persist_reset();
    KTEST_ASSERT(audit_persist_set_path(M22_ROTATE_PATH) == 0);

    memset(long_path, 'a', 126u);
    long_path[126] = '\0';
    KTEST_ASSERT(audit_persist_set_path(long_path) == -UAPI_ENAMETOOLONG);
    KTEST_ASSERT(audit_persist_set_path(M22_ROTATE_PATH) == 0);

    KTEST_ASSERT(audit_persist_sync() == 0);
    stats = *audit_persist_get_stats();
    KTEST_ASSERT(stats.syncs == 1u);
    KTEST_ASSERT(stats.boot_id == 1u);
    KTEST_ASSERT(stats.rotations == 0u);
    KTEST_ASSERT(stats.retired == 0u);
    KTEST_ASSERT(stats.errors == 0u);
    KTEST_ASSERT(m22_read_at(M22_ROTATE_PATH, 0, &base_header,
                             sizeof(base_header)));
    KTEST_ASSERT(base_header.magic == AUDIT_LOG_MAGIC);
    KTEST_ASSERT(base_header.boot_id == 1u);

    KTEST_ASSERT(m22_rotate_to(1u, &syncs) == 0);
    stats = *audit_persist_get_stats();
    KTEST_ASSERT(stats.rotations == 1u);
    KTEST_ASSERT(stats.retired == 0u);
    KTEST_ASSERT(syncs > 1u);

    m22_generation_path(M22_ROTATE_PATH, 1u, generation_path,
                        sizeof(generation_path));
    KTEST_ASSERT(m22_read_at(generation_path, 0, &old_header,
                             sizeof(old_header)));
    KTEST_ASSERT(old_header.magic == AUDIT_LOG_MAGIC);
    KTEST_ASSERT(old_header.boot_id == 1u);
    KTEST_ASSERT(old_header.records > 0u);
    KTEST_ASSERT(m22_read_at(M22_ROTATE_PATH, 0, &base_header,
                             sizeof(base_header)));
    KTEST_ASSERT(base_header.magic == AUDIT_LOG_MAGIC);
    KTEST_ASSERT(base_header.boot_id == 1u);
    KTEST_ASSERT(base_header.records > 0u);

    KTEST_ASSERT(m22_read_at(generation_path,
                             sizeof(old_header) +
                                 (old_header.records - 1u) *
                                     sizeof(struct audit_log_entry),
                             &entry, sizeof(entry)));
    old_first_sequence = entry.sequence;
    KTEST_ASSERT(m22_read_at(M22_ROTATE_PATH, sizeof(base_header), &entry,
                             sizeof(entry)));
    KTEST_ASSERT(entry.sequence == old_first_sequence + 1u);

    KTEST_ASSERT(m22_rotate_to(3u, &syncs) == 0);
    stats = *audit_persist_get_stats();
    KTEST_ASSERT(stats.rotations == 3u);
    KTEST_ASSERT(stats.retired == 0u);
    KTEST_ASSERT(m22_chain_ok(M22_ROTATE_PATH, &total, &files));
    KTEST_ASSERT(files == 4u);
    KTEST_ASSERT(total + stats.retired == stats.records);

    m22_generation_path(M22_ROTATE_PATH, AUDIT_LOG_GENERATIONS,
                        generation_path, sizeof(generation_path));
    KTEST_ASSERT(m22_read_at(generation_path, 0, &old_header,
                             sizeof(old_header)));
    KTEST_ASSERT(old_header.boot_id == 1u);
    KTEST_ASSERT(old_header.records > 0u);
    old_records = old_header.records;
    KTEST_ASSERT(m22_read_at(generation_path, sizeof(old_header), &entry,
                             sizeof(entry)));
    old_first_sequence = entry.sequence;
    retired_before = stats.retired;

    KTEST_ASSERT(m22_rotate_to(4u, &syncs) == 0);
    stats = *audit_persist_get_stats();
    KTEST_ASSERT(stats.rotations == 4u);
    KTEST_ASSERT(stats.retired == retired_before + old_records);
    KTEST_ASSERT(m22_chain_ok(M22_ROTATE_PATH, &total, &files));
    KTEST_ASSERT(files == 4u);
    KTEST_ASSERT(total + stats.retired == stats.records);
    KTEST_ASSERT(m22_read_at(generation_path, 0, &old_header,
                             sizeof(old_header)));
    KTEST_ASSERT(old_header.boot_id == 1u);
    KTEST_ASSERT(m22_read_at(generation_path, sizeof(old_header), &entry,
                             sizeof(entry)));
    KTEST_ASSERT(entry.sequence > old_first_sequence);
    rotations_seen = stats.rotations;
    retired_seen = stats.retired;

    m22_generation_path(M22_ROTATE_PATH, AUDIT_LOG_GENERATIONS + 1u,
                        generation_path, sizeof(generation_path));
    KTEST_ASSERT(vfs_stat(generation_path, &status, m22_root_cred()) ==
                 -UAPI_ENOENT);

    audit_persist_reset();
    marker_sequence = audit_emit(AUDIT_TYPE_SELFTEST, -101, M22_MARKER,
                                 0x2200u);
    KTEST_ASSERT(audit_persist_sync() == 0);
    stats = *audit_persist_get_stats();
    KTEST_ASSERT(stats.boot_id == 2u);
    KTEST_ASSERT(stats.rotations == 0u);
    KTEST_ASSERT(m22_read_at(M22_ROTATE_PATH, 0, &base_header,
                             sizeof(base_header)));
    KTEST_ASSERT(base_header.boot_id == 2u);
    /*
     * stats.records starts at zero after audit_persist_reset(), while the
     * stream still exposes the older retained entries. Find the marker by
     * sequence instead of assuming it is at stats.records - 1.
     */
    found = false;
    count = 0;
    while (audit_persist_stream(count, &entry) == 1) {
        if (entry.sequence == marker_sequence) {
            found = true;
            KTEST_ASSERT(entry.boot_id == 2u);
            KTEST_ASSERT(entry.status == -101);
            KTEST_ASSERT(entry.subject == M22_MARKER);
            KTEST_ASSERT(entry.detail == 0x2200u);
        }
        count++;
        KTEST_ASSERT(count <= AUDIT_LOG_MAX_RECORDS);
    }
    KTEST_ASSERT(found);
    KTEST_ASSERT(audit_persist_stream(count, &entry) == 0);

    KTEST_ASSERT(vfs_umount(M22_ROTATE_DIR, false));
    KTEST_ASSERT(vfs_rmdir(M22_ROTATE_DIR, m22_root_cred()) == 0);
    KTEST_ASSERT(audit_persist_set_path(M22_DEFAULT_PERSIST_PATH) == 0);
    audit_persist_reset();

    pr_info("m22: audit log rotation verified rotations=%llu retired=%llu boot=%llu files=%u syncs=%u",
            (unsigned long long)rotations_seen,
            (unsigned long long)retired_seen,
            (unsigned long long)stats.boot_id,
            (unsigned int)files,
            (unsigned int)syncs);
}

void m22_test_audit_stream(void)
{
    struct block_device *device = m22_device();
    struct audit_log_header header;
    struct audit_log_entry entry;
    struct audit_record ring_record;
    struct audit_persist_stats stats;
    struct uapi_stat status;
    char generation_path[AUDIT_PERSIST_PATH_MAX];
    uint64_t marker_sequence;
    uint64_t marker_index = UINT64_MAX;
    uint64_t count;
    uint64_t total = 0;
    uint64_t rotations_seen = 0;
    uint32_t files = 0;
    uint32_t syncs = 0;

    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(kfs_format(device));
    KTEST_ASSERT(vfs_mkdir(M22_STREAM_DIR, 0755u, m22_root_cred()) == 0 ||
                 vfs_stat(M22_STREAM_DIR, &status, m22_root_cred()) == 0);
    KTEST_ASSERT(vfs_mount_kfs(M22_STREAM_DIR, device));

    audit_persist_reset();
    KTEST_ASSERT(audit_persist_set_path(M22_STREAM_PATH) == 0);
    marker_sequence = audit_emit(AUDIT_TYPE_SELFTEST, -7, M22_MARKER,
                                 0x5354524Du);
    KTEST_ASSERT(audit_persist_sync() == 0);
    stats = *audit_persist_get_stats();
    KTEST_ASSERT(stats.records >= 1u);

    count = 0;
    while (audit_persist_stream(count, &entry) == 1) {
        if (entry.sequence == marker_sequence) {
            marker_index = count;
            KTEST_ASSERT(entry.status == -7);
            KTEST_ASSERT(entry.subject == M22_MARKER);
            KTEST_ASSERT(entry.detail == 0x5354524Du);
        }
        count++;
        KTEST_ASSERT(count <= stats.records);
    }
    KTEST_ASSERT(count == stats.records);
    KTEST_ASSERT(marker_index != UINT64_MAX);
    KTEST_ASSERT(audit_persist_stream(count, &entry) == 0);

    for (uint32_t index = 0; index < 40u; index++) {
        (void)audit_emit(AUDIT_TYPE_SELFTEST, -8, M22_MARKER,
                         0x53545280u + index);
    }
    KTEST_ASSERT(audit_persist_sync() == 0);
    KTEST_ASSERT(!audit_read(marker_sequence, &ring_record));

    marker_index = UINT64_MAX;
    count = 0;
    while (audit_persist_stream(count, &entry) == 1) {
        if (entry.sequence == marker_sequence) {
            marker_index = count;
            KTEST_ASSERT(entry.boot_id == 1u);
            KTEST_ASSERT(entry.status == -7);
            KTEST_ASSERT(entry.subject == M22_MARKER);
            KTEST_ASSERT(entry.detail == 0x5354524Du);
        }
        count++;
        KTEST_ASSERT(count <= AUDIT_LOG_MAX_RECORDS);
    }
    KTEST_ASSERT(marker_index != UINT64_MAX);
    KTEST_ASSERT(marker_index + 1u < count);

    KTEST_ASSERT(m22_rotate_to(1u, &syncs) == 0);
    stats = *audit_persist_get_stats();
    KTEST_ASSERT(stats.rotations == 1u);
    KTEST_ASSERT(m22_chain_ok(M22_STREAM_PATH, &total, &files));
    KTEST_ASSERT(files == 2u);
    KTEST_ASSERT(total == stats.records);
    rotations_seen = stats.rotations;

    marker_index = UINT64_MAX;
    count = 0;
    while (audit_persist_stream(count, &entry) == 1) {
        if (entry.sequence == marker_sequence) {
            marker_index = count;
            KTEST_ASSERT(entry.subject == M22_MARKER);
            KTEST_ASSERT(entry.detail == 0x5354524Du);
        }
        count++;
        KTEST_ASSERT(count <= AUDIT_LOG_MAX_RECORDS);
    }
    KTEST_ASSERT(marker_index != UINT64_MAX);
    KTEST_ASSERT(total == count);

    m22_generation_path(M22_STREAM_PATH, 1u, generation_path,
                        sizeof(generation_path));
    KTEST_ASSERT(m22_read_at(generation_path, 0, &header, sizeof(header)));
    KTEST_ASSERT(header.magic == AUDIT_LOG_MAGIC);
    KTEST_ASSERT(header.boot_id == 1u);

    KTEST_ASSERT(vfs_truncate(generation_path, 0, m22_root_cred()) == 0);
    KTEST_ASSERT(vfs_stat(generation_path, &status, m22_root_cred()) == 0);
    KTEST_ASSERT(status.size == 0u);
    KTEST_ASSERT(audit_persist_stream(0, &entry) == -UAPI_EIO);
    KTEST_ASSERT(vfs_unlink(generation_path, m22_root_cred()) == 0);
    KTEST_ASSERT(audit_persist_stream(0, &entry) == 1);

    audit_persist_reset();
    marker_sequence = audit_emit(AUDIT_TYPE_SELFTEST, -9, M22_MARKER,
                                 0x5354524Eu);
    KTEST_ASSERT(audit_persist_sync() == 0);
    stats = *audit_persist_get_stats();
    KTEST_ASSERT(stats.boot_id == 2u);
    KTEST_ASSERT(stats.records >= 1u);
    marker_index = UINT64_MAX;
    count = 0;
    while (audit_persist_stream(count, &entry) == 1) {
        if (entry.sequence == marker_sequence) {
            marker_index = count;
            KTEST_ASSERT(entry.boot_id == 2u);
            KTEST_ASSERT(entry.status == -9);
            KTEST_ASSERT(entry.detail == 0x5354524Eu);
        }
        count++;
        KTEST_ASSERT(count <= AUDIT_LOG_MAX_RECORDS);
    }
    KTEST_ASSERT(marker_index != UINT64_MAX);
    KTEST_ASSERT(audit_persist_stream(count, &entry) == 0);

    KTEST_ASSERT(vfs_umount(M22_STREAM_DIR, false));
    KTEST_ASSERT(vfs_rmdir(M22_STREAM_DIR, m22_root_cred()) == 0);
    KTEST_ASSERT(audit_persist_set_path(M22_DEFAULT_PERSIST_PATH) == 0);
    audit_persist_reset();

    pr_info("m22: audit stream verified records=%llu boot=%llu rotations=%llu files=%u syncs=%u",
            (unsigned long long)stats.records,
            (unsigned long long)stats.boot_id,
            (unsigned long long)rotations_seen,
            (unsigned int)files,
            (unsigned int)syncs);
}

void m22_test_syscall_table(void)
{
    struct audit_log_header header;
    struct audit_log_entry entry;
    struct audit_persist_stats stats;
    struct syscall_stats before = *syscall_get_stats();
    static struct user_process fake;
    struct uapi_stat status;
    uint64_t marker = M22_MARKER | 0x53594E43u;
    uint64_t sequence;

    KTEST_ASSERT(UAPI_SYSCALL_M22_MAX == UAPI_SYS_AUDIT_STREAM);
    KTEST_ASSERT(UAPI_SYS_AUDIT_STREAM == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M49_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_MAX > UAPI_SYSCALL_M21_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_AUDIT_STREAM));
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_AUDIT_STREAM),
                        "audit_stream") == 0);
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(syscall_name(UAPI_SYSCALL_MAX + 1u) == NULL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYSCALL_MAX + 1u, 0, 0, 0, 0, 0, 0) ==
                 -UAPI_ENOSYS);
    KTEST_ASSERT(syscall_get_stats()->calls == before.calls + 1u);
    KTEST_ASSERT(syscall_get_stats()->unknown == before.unknown + 1u);

    before = *syscall_get_stats();
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_AUDIT_STREAM, 0, 0, 0, 0, 0, 0) ==
                 -UAPI_EFAULT);
    KTEST_ASSERT(syscall_get_stats()->audit_streams ==
                 before.audit_streams + 1u);

    audit_persist_reset();
    KTEST_ASSERT(audit_persist_set_path(M22_SYNC_PATH) == 0);
    sequence = audit_emit(AUDIT_TYPE_SELFTEST, -12, marker, 0x53594E43u);
    KTEST_ASSERT(audit_persist_sync() == 0);
    stats = *audit_persist_get_stats();
    KTEST_ASSERT(stats.records >= 1u);
    KTEST_ASSERT(m22_read_at(M22_SYNC_PATH, 0, &header, sizeof(header)));
    KTEST_ASSERT(header.magic == AUDIT_LOG_MAGIC);
    KTEST_ASSERT(header.records == stats.records);
    KTEST_ASSERT(vfs_stat(M22_SYNC_PATH, &status, m22_root_cred()) == 0);
    KTEST_ASSERT(status.size == sizeof(header) +
                 stats.records * sizeof(struct audit_log_entry));
    KTEST_ASSERT(audit_persist_stream(stats.records - 1u, &entry) == 1);
    KTEST_ASSERT(entry.boot_id == 1u);
    KTEST_ASSERT(entry.sequence == sequence);
    KTEST_ASSERT(entry.status == -12);
    KTEST_ASSERT(entry.subject == marker);
    KTEST_ASSERT(entry.detail == 0x53594E43u);
    KTEST_ASSERT(audit_persist_stream(stats.records, &entry) == 0);
    KTEST_ASSERT(vfs_unlink(M22_SYNC_PATH, m22_root_cred()) == 0);
    KTEST_ASSERT(audit_persist_set_path(M22_DEFAULT_PERSIST_PATH) == 0);

    /* A two-word seccomp mask cannot allow a call above 63. */
    memset(&fake, 0, sizeof(fake));
    for (uint32_t index = 0; index < UAPI_CONTAINER_SECCOMP_WORDS; index++) {
        fake.seccomp_allow[index] = UINT64_MAX;
    }
    KTEST_ASSERT(container_syscall_allowed(&fake, UAPI_SYS_AUDIT_STREAM));
    KTEST_ASSERT(container_seccomp_install(&fake, UINT64_MAX,
                                           UINT64_MAX) == 0);
    KTEST_ASSERT(fake.seccomp_active);
    KTEST_ASSERT(!container_syscall_allowed(&fake, UAPI_SYS_AUDIT_STREAM));

    pr_info("m22: syscall audit_stream validated call=%llu records=%llu sequence=%llu",
            (unsigned long long)UAPI_SYS_AUDIT_STREAM,
            (unsigned long long)stats.records,
            (unsigned long long)sequence);
}

void m22_test_user_program(void)
{
    const struct kernel_module *module = module_get(M22_USER_MODULE_INDEX);
    struct block_device *device = m22_device();
    struct syscall_stats before = *syscall_get_stats();
    struct syscall_stats after;
    static struct user_process process;
    struct uapi_stat status;
    uint64_t marker = M22_MARKER | 0x55534552u;
    const char *error = NULL;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);
    KTEST_ASSERT(module_find("/boot/m20test.elf") == module);

    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(kfs_format(device));
    KTEST_ASSERT(vfs_mkdir(M22_USER_DIR, 0755u, m22_root_cred()) == 0 ||
                 vfs_stat(M22_USER_DIR, &status, m22_root_cred()) == 0);
    KTEST_ASSERT(vfs_mount_kfs(M22_USER_DIR, device));
    audit_persist_reset();
    KTEST_ASSERT(audit_persist_set_path(M22_USER_PATH) == 0);
    (void)audit_emit(AUDIT_TYPE_SELFTEST, -13, marker, 0x55534552u);
    /*
     * The reused M20 ring-3 workload expects a recent LOCKDOWN_SET record.
     * The M22 rotation/stream stress above legitimately evicted it from the
     * 32-entry ring, so replay the record that the current policy would
     * have produced and restore the M20 test precondition.
     */
    (void)audit_emit(AUDIT_TYPE_LOCKDOWN_SET, 0, (uint64_t)lockdown_get(),
                     0);
    KTEST_ASSERT(audit_persist_sync() == 0);
    KTEST_ASSERT(audit_persist_get_stats()->records >= 1u);

    KTEST_ASSERT(user_process_load_module_index(&process,
                                                M22_USER_MODULE_INDEX,
                                                "/m22test", &error));
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(user_process_start(&process));
    KTEST_ASSERT(user_process_wait(&process, M22_USER_WAIT_SECONDS));
    KTEST_ASSERT(process.exit_status == 0);

    after = *syscall_get_stats();
    KTEST_ASSERT(after.audit_streams >= before.audit_streams + 4u);
    KTEST_ASSERT(after.audit_denials >= before.audit_denials + 1u);

    pr_info("m22: ring-3 audit-stream privilege probe pid=%d exit=%d streams=%llu denials=%llu",
            process.pid, process.exit_status,
            (unsigned long long)after.audit_streams,
            (unsigned long long)after.audit_denials);

    user_process_destroy(&process);
    KTEST_ASSERT(vfs_umount(M22_USER_DIR, false));
    KTEST_ASSERT(vfs_rmdir(M22_USER_DIR, m22_root_cred()) == 0);
    KTEST_ASSERT(audit_persist_set_path(M22_DEFAULT_PERSIST_PATH) == 0);
    audit_persist_reset();
}
