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
#include <kernel/m21_tests.h>
#include <kernel/module.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>

#define M21_PERSIST_DIR "/m21"
#define M21_PERSIST_PATH "/m21/audit.log"
#define M21_SYNC_PATH "/m21-sync.log"
#define M21_DEFAULT_PERSIST_PATH "/mnt/audit.log"
#define M21_USER_MODULE_INDEX 15u
#define M21_USER_WAIT_SECONDS 90u
#define M21_AUDIT_MARKER 0x4D32315045525354ull

static struct vfs_cred m21_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static bool m21_find_audit_since(uint64_t first, uint32_t type,
                                 uint64_t subject, int32_t status,
                                 struct audit_record *result)
{
    uint64_t latest = audit_sequence();

    for (uint64_t sequence = latest; sequence >= first && sequence != 0;
         sequence--) {
        struct audit_record record;

        if (audit_read(sequence, &record) && record.type == type &&
            record.subject == subject && record.status == status) {
            *result = record;
            return true;
        }
        if (sequence == first) {
            break;
        }
    }
    return false;
}

static bool m21_read_at(const char *path, uint64_t offset, void *buffer,
                        size_t length)
{
    struct vfs_file *file = NULL;
    long result;

    if (vfs_open(path, UAPI_O_RDONLY, 0, m21_root_cred(), &file) != 0) {
        return false;
    }
    result = vfs_read(file, offset, buffer, length);
    vfs_file_put(file);
    return result == (long)length;
}

void m21_test_lockdown_boot_policy(void)
{
    static const char *const names[] = {
        "none",
        "integrity",
        "confidentiality",
    };
    enum lockdown_level level;
    enum lockdown_level current = lockdown_get();
    enum lockdown_level idempotent_level;
    const char *idempotent_token;
    const char *downgrade_token;
    struct audit_record record;
    uint64_t denials = lockdown_denials();
    uint64_t transitions = lockdown_transitions();
    uint64_t sequence;
    bool present;

    KTEST_ASSERT(lockdown_parse_boot(NULL, &level, &present) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(lockdown_parse_boot("m4", NULL, &present) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(lockdown_parse_boot("m4", &level, NULL) ==
                 -UAPI_EINVAL);

    KTEST_ASSERT(lockdown_parse_boot("m4", &level, &present) == 0);
    KTEST_ASSERT(level == LOCKDOWN_NONE);
    KTEST_ASSERT(!present);

    KTEST_ASSERT(lockdown_parse_boot("m4 lockdown=integrity", &level,
                                     &present) == 0);
    KTEST_ASSERT(level == LOCKDOWN_INTEGRITY);
    KTEST_ASSERT(present);

    KTEST_ASSERT(lockdown_parse_boot("  lockdown=confidentiality\n",
                                     &level, &present) == 0);
    KTEST_ASSERT(level == LOCKDOWN_CONFIDENTIALITY);
    KTEST_ASSERT(present);

    KTEST_ASSERT(lockdown_parse_boot("lockdown=none", &level, &present) ==
                 0);
    KTEST_ASSERT(level == LOCKDOWN_NONE);
    KTEST_ASSERT(present);

    KTEST_ASSERT(lockdown_parse_boot("lockdown=2", &level, &present) == 0);
    KTEST_ASSERT(level == LOCKDOWN_CONFIDENTIALITY);
    KTEST_ASSERT(present);

    KTEST_ASSERT(lockdown_parse_boot("lockdown=integrity "
                                     "lockdown=confidentiality",
                                     &level, &present) == 0);
    KTEST_ASSERT(level == LOCKDOWN_CONFIDENTIALITY);
    KTEST_ASSERT(present);

    KTEST_ASSERT(lockdown_parse_boot("lockdown=confidentiality "
                                     "lockdown=integrity",
                                     &level, &present) == 0);
    KTEST_ASSERT(level == LOCKDOWN_CONFIDENTIALITY);
    KTEST_ASSERT(present);

    KTEST_ASSERT(lockdown_parse_boot("xlockdown=integrity", &level,
                                     &present) == 0);
    KTEST_ASSERT(level == LOCKDOWN_NONE);
    KTEST_ASSERT(!present);

    KTEST_ASSERT(lockdown_parse_boot("lockdown", &level, &present) == 0);
    KTEST_ASSERT(level == LOCKDOWN_NONE);
    KTEST_ASSERT(!present);

    KTEST_ASSERT(lockdown_parse_boot("lockdown=bogus", &level, &present) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(lockdown_parse_boot("lockdown=", &level, &present) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(lockdown_parse_boot("lockdown=3", &level, &present) ==
                 -UAPI_EINVAL);

    KTEST_ASSERT(lockdown_get() == current);
    KTEST_ASSERT(lockdown_transitions() == transitions);
    KTEST_ASSERT(lockdown_denials() == denials);

    idempotent_level = current;
    idempotent_token = idempotent_level == LOCKDOWN_NONE ?
                       "lockdown=none" :
                       (idempotent_level == LOCKDOWN_INTEGRITY ?
                        "lockdown=integrity" : "lockdown=confidentiality");
    sequence = audit_sequence();
    KTEST_ASSERT(lockdown_apply_boot(idempotent_token) == 0);
    KTEST_ASSERT(lockdown_get() == idempotent_level);
    KTEST_ASSERT(lockdown_transitions() == transitions);
    KTEST_ASSERT(m21_find_audit_since(sequence, AUDIT_TYPE_LOCKDOWN_BOOT,
                                      (uint64_t)idempotent_level, 0,
                                      &record));
    KTEST_ASSERT(record.detail == (uint64_t)idempotent_level);
    KTEST_ASSERT(record.sequence >= sequence);

    sequence = audit_sequence();
    KTEST_ASSERT(lockdown_apply_boot("lockdown=bogus") == -UAPI_EINVAL);
    KTEST_ASSERT(lockdown_get() == current);
    KTEST_ASSERT(audit_sequence() == sequence);

    if (current > LOCKDOWN_NONE) {
        downgrade_token = current == LOCKDOWN_CONFIDENTIALITY ?
                          "lockdown=integrity" : "lockdown=none";
        denials = lockdown_denials();
        sequence = audit_sequence();
        KTEST_ASSERT(lockdown_apply_boot(downgrade_token) == -UAPI_EPERM);
        KTEST_ASSERT(lockdown_get() == current);
        KTEST_ASSERT(lockdown_denials() == denials + 1u);
        KTEST_ASSERT(m21_find_audit_since(sequence,
                                          AUDIT_TYPE_LOCKDOWN_DENIED,
                                          (uint64_t)(current - 1),
                                          -UAPI_EPERM, &record));
    }

    pr_info("m21: boot lockdown policy parser verified level=%s boot=%s transitions=%llu denials=%llu",
            names[(uint32_t)current <= LOCKDOWN_LEVEL_MAX ?
                  (uint32_t)current : 0u],
            current == LOCKDOWN_NONE ?
                "default" :
                names[(uint32_t)current <= LOCKDOWN_LEVEL_MAX ?
                      (uint32_t)current : 0u],
            (unsigned long long)lockdown_transitions(),
            (unsigned long long)lockdown_denials());
}

void m21_test_audit_persist(void)
{
    struct block_device *device;
    struct audit_log_header header;
    struct audit_log_entry entry;
    struct audit_record record;
    struct audit_info info;
    struct audit_persist_stats stats;
    uint64_t expected_records;
    uint64_t marker_sequence;
    uint64_t records;
    uint64_t errors;
    uint64_t last_sequence;
    struct uapi_stat status;

    device = block_find("vda");
    if (device == NULL) {
        device = block_find("ata1");
    }
    if (device == NULL) {
        device = block_find("ram1");
    }
    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(kfs_format(device));

    KTEST_ASSERT(vfs_mkdir(M21_PERSIST_DIR, 0755u, m21_root_cred()) == 0 ||
                 vfs_stat(M21_PERSIST_DIR, &status, m21_root_cred()) == 0);
    KTEST_ASSERT(vfs_mount_kfs(M21_PERSIST_DIR, device));

    audit_persist_reset();
    KTEST_ASSERT(audit_persist_set_path(M21_PERSIST_PATH) == 0);
    KTEST_ASSERT(audit_persist_set_path(NULL) == -UAPI_EINVAL);
    KTEST_ASSERT(audit_persist_set_path("") == -UAPI_EINVAL);

    audit_get_info(&info);
    KTEST_ASSERT(info.latest >= info.oldest);
    expected_records = info.latest - info.oldest + 1u;

    KTEST_ASSERT(audit_persist_sync() == 0);
    stats = *audit_persist_get_stats();
    KTEST_ASSERT(stats.syncs == 1u);
    KTEST_ASSERT(stats.records == expected_records);
    KTEST_ASSERT(stats.dropped == info.oldest - 1u);
    KTEST_ASSERT(stats.boot_id == 1u);
    KTEST_ASSERT(stats.errors == 0u);
    KTEST_ASSERT(stats.last_sequence == info.latest);

    KTEST_ASSERT(m21_read_at(M21_PERSIST_PATH, 0, &header, sizeof(header)));
    KTEST_ASSERT(header.magic == AUDIT_LOG_MAGIC);
    KTEST_ASSERT(header.version == AUDIT_LOG_VERSION);
    KTEST_ASSERT(header.entry_size == sizeof(struct audit_log_entry));
    KTEST_ASSERT(header.boot_id == 1u);
    KTEST_ASSERT(header.records == expected_records);
    KTEST_ASSERT(vfs_stat(M21_PERSIST_PATH, &status, m21_root_cred()) == 0);
    KTEST_ASSERT(status.size == sizeof(header) +
                 expected_records * sizeof(struct audit_log_entry));

    KTEST_ASSERT(audit_read(info.latest, &record));
    KTEST_ASSERT(m21_read_at(M21_PERSIST_PATH,
                             sizeof(header) +
                             (header.records - 1u) *
                                 sizeof(struct audit_log_entry),
                             &entry, sizeof(entry)));
    KTEST_ASSERT(entry.boot_id == 1u);
    KTEST_ASSERT(entry.sequence == record.sequence);
    KTEST_ASSERT(entry.timestamp == record.timestamp);
    KTEST_ASSERT(entry.type == record.type);
    KTEST_ASSERT(entry.status == record.status);
    KTEST_ASSERT(entry.subject == record.subject);
    KTEST_ASSERT(entry.detail == record.detail);

    records = stats.records;
    KTEST_ASSERT(audit_persist_sync() == 0);
    stats = *audit_persist_get_stats();
    KTEST_ASSERT(stats.syncs == 2u);
    KTEST_ASSERT(stats.records == records);
    KTEST_ASSERT(vfs_stat(M21_PERSIST_PATH, &status, m21_root_cred()) == 0);
    KTEST_ASSERT(status.size == sizeof(header) +
                 records * sizeof(struct audit_log_entry));

    marker_sequence = audit_emit(AUDIT_TYPE_SELFTEST, -9, M21_AUDIT_MARKER,
                                 0x3231u);
    KTEST_ASSERT(audit_persist_sync() == 0);
    stats = *audit_persist_get_stats();
    KTEST_ASSERT(stats.records == records + 1u);
    KTEST_ASSERT(m21_read_at(M21_PERSIST_PATH, 0, &header, sizeof(header)));
    KTEST_ASSERT(header.records == records + 1u);
    KTEST_ASSERT(m21_read_at(M21_PERSIST_PATH,
                             sizeof(header) +
                             (header.records - 1u) *
                                 sizeof(struct audit_log_entry),
                             &entry, sizeof(entry)));
    KTEST_ASSERT(entry.boot_id == 1u);
    KTEST_ASSERT(entry.sequence == marker_sequence);
    KTEST_ASSERT(entry.type == AUDIT_TYPE_SELFTEST);
    KTEST_ASSERT(entry.status == -9);
    KTEST_ASSERT(entry.subject == M21_AUDIT_MARKER);
    KTEST_ASSERT(entry.detail == 0x3231u);

    records = stats.records;
    errors = stats.errors;
    last_sequence = stats.last_sequence;
    marker_sequence = audit_emit(AUDIT_TYPE_SELFTEST, -10, M21_AUDIT_MARKER,
                                 0x3232u);
    KTEST_ASSERT(audit_persist_set_path("/m21/missing/audit.log") == 0);
    KTEST_ASSERT(audit_persist_sync() == -UAPI_ENOENT);
    stats = *audit_persist_get_stats();
    KTEST_ASSERT(stats.errors == errors + 1u);
    KTEST_ASSERT(stats.last_sequence == last_sequence);
    KTEST_ASSERT(stats.records == records);

    KTEST_ASSERT(audit_persist_set_path(M21_PERSIST_PATH) == 0);
    KTEST_ASSERT(audit_persist_sync() == 0);
    stats = *audit_persist_get_stats();
    KTEST_ASSERT(stats.records == records + 1u);
    KTEST_ASSERT(m21_read_at(M21_PERSIST_PATH,
                             sizeof(header) +
                             (stats.records - 1u) *
                                 sizeof(struct audit_log_entry),
                             &entry, sizeof(entry)));
    KTEST_ASSERT(entry.sequence == marker_sequence);
    KTEST_ASSERT(entry.status == -10);

    KTEST_ASSERT(vfs_umount(M21_PERSIST_DIR, false));
    KTEST_ASSERT(vfs_mount_kfs(M21_PERSIST_DIR, device));
    KTEST_ASSERT(m21_read_at(M21_PERSIST_PATH, 0, &header, sizeof(header)));
    KTEST_ASSERT(header.magic == AUDIT_LOG_MAGIC);
    KTEST_ASSERT(header.records == stats.records);
    KTEST_ASSERT(m21_read_at(M21_PERSIST_PATH,
                             sizeof(header) +
                             (header.records - 1u) *
                                 sizeof(struct audit_log_entry),
                             &entry, sizeof(entry)));
    KTEST_ASSERT(entry.boot_id == 1u);
    KTEST_ASSERT(entry.sequence == marker_sequence);
    KTEST_ASSERT(vfs_umount(M21_PERSIST_DIR, false));
    KTEST_ASSERT(vfs_rmdir(M21_PERSIST_DIR, m21_root_cred()) == 0);
    KTEST_ASSERT(audit_persist_set_path(M21_DEFAULT_PERSIST_PATH) == 0);

    pr_info("m21: persistent audit log boot=%llu records=%llu syncs=%llu errors=%llu dropped=%llu last=%llu",
            (unsigned long long)stats.boot_id,
            (unsigned long long)stats.records,
            (unsigned long long)stats.syncs,
            (unsigned long long)stats.errors,
            (unsigned long long)stats.dropped,
            (unsigned long long)stats.last_sequence);
}

void m21_test_syscall_table(void)
{
    struct audit_log_header header;
    struct audit_persist_stats stats;
    struct syscall_stats before = *syscall_get_stats();
    static struct user_process fake;
    struct uapi_stat status;
    uint64_t marker = M21_AUDIT_MARKER | 0x53594E43u;
    uint64_t sequence;
    long result;

    KTEST_ASSERT(UAPI_SYSCALL_M21_MAX == UAPI_SYS_AUDIT_SYNC);
    KTEST_ASSERT(UAPI_SYS_AUDIT_SYNC == 70u);
    KTEST_ASSERT(UAPI_SYSCALL_MAX >= UAPI_SYS_AUDIT_SYNC);
    KTEST_ASSERT(UAPI_SYSCALL_MAX > UAPI_SYSCALL_M20_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_AUDIT_SYNC));
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_AUDIT_SYNC),
                        "audit_sync") == 0);
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(syscall_name(UAPI_SYSCALL_MAX + 1u) == NULL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYSCALL_MAX + 1u, 0, 0, 0, 0, 0, 0) ==
                 -UAPI_ENOSYS);
    KTEST_ASSERT(syscall_get_stats()->calls == before.calls + 1u);
    KTEST_ASSERT(syscall_get_stats()->unknown == before.unknown + 1u);

    audit_persist_reset();
    KTEST_ASSERT(audit_persist_set_path(M21_SYNC_PATH) == 0);
    sequence = audit_emit(AUDIT_TYPE_SELFTEST, -11, marker, 0x53594E43u);
    before = *syscall_get_stats();
    result = syscall_invoke(UAPI_SYS_AUDIT_SYNC, 0, 0, 0, 0, 0, 0);
    KTEST_ASSERT(result == 0);
    KTEST_ASSERT(syscall_get_stats()->audit_syncs ==
                 before.audit_syncs + 1u);
    stats = *audit_persist_get_stats();
    KTEST_ASSERT(stats.syncs == 1u);
    KTEST_ASSERT(m21_read_at(M21_SYNC_PATH, 0, &header, sizeof(header)));
    KTEST_ASSERT(header.magic == AUDIT_LOG_MAGIC);
    KTEST_ASSERT(header.records == stats.records);
    KTEST_ASSERT(vfs_stat(M21_SYNC_PATH, &status, m21_root_cred()) == 0);
    KTEST_ASSERT(status.size == sizeof(header) +
                 stats.records * sizeof(struct audit_log_entry));
    KTEST_ASSERT(vfs_unlink(M21_SYNC_PATH, m21_root_cred()) == 0);
    KTEST_ASSERT(audit_persist_set_path(M21_DEFAULT_PERSIST_PATH) == 0);

    /* A two-word seccomp mask cannot allow a call above 63. */
    memset(&fake, 0, sizeof(fake));
    for (uint32_t i = 0; i < UAPI_CONTAINER_SECCOMP_WORDS; i++) {
        fake.seccomp_allow[i] = UINT64_MAX;
    }
    KTEST_ASSERT(container_syscall_allowed(&fake, UAPI_SYS_AUDIT_SYNC));
    KTEST_ASSERT(container_seccomp_install(&fake, UINT64_MAX,
                                           UINT64_MAX) == 0);
    KTEST_ASSERT(fake.seccomp_active);
    KTEST_ASSERT(!container_syscall_allowed(&fake, UAPI_SYS_AUDIT_SYNC));

    pr_info("m21: syscall audit_sync validated call=%llu records=%llu sequence=%llu",
            (unsigned long long)UAPI_SYS_AUDIT_SYNC,
            (unsigned long long)stats.records,
            (unsigned long long)sequence);
}

void m21_test_user_program(void)
{
    const struct kernel_module *module = module_get(M21_USER_MODULE_INDEX);
    struct syscall_stats before = *syscall_get_stats();
    struct syscall_stats after;
    static struct user_process process;
    const char *error = NULL;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);
    KTEST_ASSERT(module_find("/boot/m20test.elf") == module);

    KTEST_ASSERT(user_process_load_module_index(&process,
                                                M21_USER_MODULE_INDEX,
                                                "/m21test", &error));
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(user_process_start(&process));
    KTEST_ASSERT(user_process_wait(&process, M21_USER_WAIT_SECONDS));
    KTEST_ASSERT(process.exit_status == 0);

    after = *syscall_get_stats();
    KTEST_ASSERT(after.audit_syncs >= before.audit_syncs + 1u);
    KTEST_ASSERT(after.audit_denials >= before.audit_denials + 1u);

    pr_info("m21: ring-3 audit-sync privilege probe pid=%d exit=%d syncs=%llu denials=%llu",
            process.pid, process.exit_status,
            (unsigned long long)after.audit_syncs,
            (unsigned long long)after.audit_denials);

    user_process_destroy(&process);
}
