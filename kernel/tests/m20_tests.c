#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/container.h>
#include <kernel/ktest.h>
#include <kernel/lockdown.h>
#include <kernel/log.h>
#include <kernel/m20_tests.h>
#include <kernel/module.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>

#define M20_USER_MODULE_INDEX 15u
#define M20_USER_WAIT_SECONDS 90u
#define M20_AUDIT_MARKER 0x4D32304155444954ull

static struct audit_record m20_find_audit(uint32_t type, uint64_t subject,
                                          int32_t status)
{
    struct audit_info info;
    struct audit_record record;

    audit_get_info(&info);
    for (uint64_t sequence = info.latest;
         sequence >= info.oldest && sequence != 0; sequence--) {
        if (audit_read(sequence, &record) && record.type == type &&
            record.subject == subject && record.status == status) {
            return record;
        }
    }
    record.sequence = 0;
    return record;
}

void m20_test_audit_snapshot(void)
{
    struct audit_info before;
    struct audit_info after;
    uint64_t expected_oldest;
    uint64_t expected_overwrites;

    KTEST_ASSERT(UAPI_AUDIT_RING_CAPACITY == AUDIT_RING_CAPACITY);
    KTEST_ASSERT(audit_capacity() == UAPI_AUDIT_RING_CAPACITY);

    audit_get_info(NULL);
    audit_get_info(&before);
    KTEST_ASSERT(before.capacity == AUDIT_RING_CAPACITY);
    KTEST_ASSERT(before.latest == audit_sequence());
    KTEST_ASSERT(before.overwrites == audit_get_stats()->overwrites);
    expected_oldest = before.latest == 0 ? 0 :
                      (before.latest > before.capacity ?
                       before.latest - before.capacity + 1u : 1u);
    KTEST_ASSERT(before.oldest == expected_oldest);

    expected_overwrites = before.overwrites +
                          (before.latest >= before.capacity ? 1u : 0u);
    KTEST_ASSERT(audit_emit(AUDIT_TYPE_SELFTEST, 0, M20_AUDIT_MARKER,
                            0x534E4150ull) == before.latest + 1u);

    audit_get_info(&after);
    KTEST_ASSERT(after.latest == before.latest + 1u);
    KTEST_ASSERT(after.overwrites == expected_overwrites);
    expected_oldest = after.latest > after.capacity ?
                      after.latest - after.capacity + 1u : 1u;
    KTEST_ASSERT(after.oldest == expected_oldest);
    KTEST_ASSERT(after.latest - after.oldest + 1u <= after.capacity);
}

void m20_test_audit_read(void)
{
    struct audit_info info;
    struct audit_record record;
    uint64_t sequence;
    uint64_t checked = 0;

    KTEST_ASSERT(!audit_read(0, &record));
    KTEST_ASSERT(!audit_read(audit_sequence() + 1u, &record));
    KTEST_ASSERT(!audit_read(audit_sequence(), NULL));

    sequence = audit_emit(AUDIT_TYPE_SELFTEST, -7, M20_AUDIT_MARKER,
                          0x52454144ull);
    KTEST_ASSERT(audit_read(sequence, &record));
    KTEST_ASSERT(record.sequence == sequence);
    KTEST_ASSERT(record.type == AUDIT_TYPE_SELFTEST);
    KTEST_ASSERT(record.status == -7);
    KTEST_ASSERT(record.subject == M20_AUDIT_MARKER);
    KTEST_ASSERT(record.detail == 0x52454144ull);

    audit_get_info(&info);
    KTEST_ASSERT(info.oldest != 0);
    if (info.oldest > 1u) {
        KTEST_ASSERT(!audit_read(info.oldest - 1u, &record));
    }
    for (uint64_t current = info.oldest; current <= info.latest; current++) {
        KTEST_ASSERT(audit_read(current, &record));
        KTEST_ASSERT(record.sequence == current);
        checked++;
    }
    KTEST_ASSERT(checked == info.latest - info.oldest + 1u);
    KTEST_ASSERT(checked <= UAPI_AUDIT_RING_CAPACITY);
}

void m20_test_lockdown_api(void)
{
    struct syscall_stats before = *syscall_get_stats();
    struct audit_record record;
    enum lockdown_level level = lockdown_get();
    uint64_t denials = lockdown_denials();
    uint64_t transitions = lockdown_transitions();
    uint64_t sequence = audit_sequence();
    long status;

    KTEST_ASSERT(level <= LOCKDOWN_LEVEL_MAX);

    status = syscall_invoke(UAPI_SYS_LOCKDOWN_GET, 0, 0, 0, 0, 0, 0);
    KTEST_ASSERT(status == (long)level);
    KTEST_ASSERT(syscall_get_stats()->lockdown_gets ==
                 before.lockdown_gets + 1u);

    status = syscall_invoke(UAPI_SYS_LOCKDOWN_SET, (uint64_t)level,
                            0, 0, 0, 0, 0);
    KTEST_ASSERT(status == 0);
    KTEST_ASSERT(lockdown_get() == level);
    KTEST_ASSERT(lockdown_transitions() == transitions);
    KTEST_ASSERT(syscall_get_stats()->lockdown_sets ==
                 before.lockdown_sets + 1u);

    if (level > LOCKDOWN_NONE) {
        status = syscall_invoke(UAPI_SYS_LOCKDOWN_SET,
                                (uint64_t)(level - 1), 0, 0, 0, 0, 0);
        KTEST_ASSERT(status == -UAPI_EPERM);
        KTEST_ASSERT(lockdown_get() == level);
        KTEST_ASSERT(lockdown_denials() == denials + 1u);
        record = m20_find_audit(AUDIT_TYPE_LOCKDOWN_DENIED,
                                (uint64_t)(level - 1), -UAPI_EPERM);
        KTEST_ASSERT(record.sequence >= sequence);
        KTEST_ASSERT(record.detail == (uint64_t)level);
    }

    KTEST_ASSERT(syscall_invoke(UAPI_SYS_LOCKDOWN_SET,
                                UAPI_LOCKDOWN_MAX + 1u, 0, 0, 0, 0, 0) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_LOCKDOWN_SET, UINT64_MAX,
                                0, 0, 0, 0, 0) == -UAPI_EINVAL);
    KTEST_ASSERT(lockdown_get() == level);
    KTEST_ASSERT(syscall_get_stats()->lockdown_sets ==
                 before.lockdown_sets + (level > LOCKDOWN_NONE ? 4u : 3u));

    /*
     * There is no user process in kernel context, so the copy helpers reject
     * the otherwise-valid kernel addresses. This exercises the copy guard
     * without dereferencing a user pointer from the kernel.
     */
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_AUDIT_INFO,
                                (uint64_t)(uintptr_t)&record, 0, 0, 0, 0,
                                0) == -UAPI_EFAULT);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_AUDIT_INFO, 0, 0, 0, 0, 0, 0) ==
                 -UAPI_EFAULT);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_AUDIT_READ, audit_sequence(),
                                (uint64_t)(uintptr_t)&record, 0, 0, 0,
                                0) == -UAPI_EFAULT);
    KTEST_ASSERT(syscall_get_stats()->audit_infos ==
                 before.audit_infos + 2u);
    KTEST_ASSERT(syscall_get_stats()->audit_reads ==
                 before.audit_reads + 1u);
    KTEST_ASSERT(syscall_get_stats()->audit_denials ==
                 before.audit_denials);
}

void m20_test_syscall_table(void)
{
    static struct user_process fake;
    struct syscall_stats before = *syscall_get_stats();

    KTEST_ASSERT(UAPI_SYSCALL_M20_MAX == UAPI_SYS_LOCKDOWN_SET);
    KTEST_ASSERT(UAPI_SYSCALL_MAX >= UAPI_SYSCALL_M20_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_MAX > UAPI_SYSCALL_M17_MAX);
    KTEST_ASSERT(UAPI_SYS_AUDIT_INFO == 66u);
    KTEST_ASSERT(UAPI_SYS_AUDIT_READ == 67u);
    KTEST_ASSERT(UAPI_SYS_LOCKDOWN_GET == 68u);
    KTEST_ASSERT(UAPI_SYS_LOCKDOWN_SET == 69u);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);

    for (uint64_t number = UAPI_SYS_AUDIT_INFO;
         number <= UAPI_SYSCALL_M20_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0);
    }
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_AUDIT_INFO),
                        "audit_info") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_AUDIT_READ),
                        "audit_read") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_LOCKDOWN_GET),
                        "lockdown_get") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_LOCKDOWN_SET),
                        "lockdown_set") == 0);
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(syscall_name(UAPI_SYSCALL_MAX + 1u) == NULL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYSCALL_MAX + 1u, 0, 0, 0, 0, 0, 0) ==
                 -UAPI_ENOSYS);
    KTEST_ASSERT(syscall_get_stats()->calls == before.calls + 1u);
    KTEST_ASSERT(syscall_get_stats()->unknown == before.unknown + 1u);

    /*
     * A seccomp filter is two 64-bit words and therefore covers numbers
     * 0-63. With a filter active, M20's higher-numbered calls fail closed.
     */
    memset(&fake, 0, sizeof(fake));
    for (uint32_t i = 0; i < UAPI_CONTAINER_SECCOMP_WORDS; i++) {
        fake.seccomp_allow[i] = UINT64_MAX;
    }
    KTEST_ASSERT(container_syscall_allowed(&fake, UAPI_SYS_AUDIT_INFO));
    KTEST_ASSERT(container_seccomp_install(&fake, UINT64_MAX,
                                           UINT64_MAX) == 0);
    KTEST_ASSERT(fake.seccomp_active);
    KTEST_ASSERT(!container_syscall_allowed(&fake, UAPI_SYS_AUDIT_INFO));
    KTEST_ASSERT(!container_syscall_allowed(&fake, UAPI_SYS_LOCKDOWN_GET));
}

void m20_test_user_program(void)
{
    const struct kernel_module *module = module_get(M20_USER_MODULE_INDEX);
    struct syscall_stats before = *syscall_get_stats();
    struct syscall_stats after;
    static struct user_process process;
    const char *error = NULL;
    int pid;
    int exit_status;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);
    KTEST_ASSERT(module_find("/boot/m20test.elf") == module);

    KTEST_ASSERT(user_process_load_module_index(&process,
                                                M20_USER_MODULE_INDEX,
                                                "/m20test", &error));
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(user_process_start(&process));
    KTEST_ASSERT(user_process_wait(&process, M20_USER_WAIT_SECONDS));
    KTEST_ASSERT(process.exit_status == 0);

    after = *syscall_get_stats();
    KTEST_ASSERT(after.audit_infos >= before.audit_infos + 2u);
    KTEST_ASSERT(after.audit_reads >= before.audit_reads + 4u);
    KTEST_ASSERT(after.audit_denials >= before.audit_denials + 1u);
    KTEST_ASSERT(after.lockdown_gets >= before.lockdown_gets + 2u);
    KTEST_ASSERT(after.lockdown_sets >= before.lockdown_sets + 2u);
    KTEST_ASSERT(after.lockdown_denials >= before.lockdown_denials + 1u);

    pid = process.pid;
    exit_status = process.exit_status;
    user_process_destroy(&process);

    pr_info("m20: ring-3 audit/lockdown workload pid=%d exit=%d infos=%llu reads=%llu denials=%llu",
            pid, exit_status,
            (unsigned long long)after.audit_infos,
            (unsigned long long)after.audit_reads,
            (unsigned long long)after.lockdown_denials);
}
