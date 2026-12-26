#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/container.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m16_tests.h>
#include <kernel/module.h>
#include <kernel/ns.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>

#define M16_USER_MODULE_INDEX 13u
#define M16_USER_WAIT_SECONDS 90u
#define M16_KERNEL_FILE "/m16-kernel-file"

static struct vfs_cred m16_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static uint32_t m16_ns_id(enum ns_type type)
{
    switch (type) {
    case NS_TYPE_USER:
        return ns_current_user()->common.id;
    case NS_TYPE_UTS:
        return ns_current_uts()->common.id;
    case NS_TYPE_PID:
        return ns_current_pid()->common.id;
    case NS_TYPE_MNT:
        return ns_current_mnt()->common.id;
    case NS_TYPE_NET:
        return ns_current_net()->common.id;
    case NS_TYPE_IPC:
        return ns_current_ipc()->common.id;
    default:
        return 0;
    }
}

void m16_test_init(void)
{
    struct uapi_container_limits limits;
    const struct container_stats *stats = container_get_stats();
    uint32_t id = 0;
    char long_name[UAPI_CONTAINER_NAME_MAX + 1u];

    KTEST_ASSERT(container_ready());
    KTEST_ASSERT(stats->created == 0u);
    KTEST_ASSERT(stats->destroyed == 0u);
    KTEST_ASSERT(stats->enters == 0u);
    KTEST_ASSERT(UAPI_SYSCALL_M15_MAX == UAPI_SYS_TRACEREAD);
    KTEST_ASSERT(UAPI_SYSCALL_M16_MAX == UAPI_SYS_CAPGET);
    KTEST_ASSERT(UAPI_CONTAINER_NAME_MAX == 32u);
    KTEST_ASSERT(UAPI_CONTAINER_NS_COUNT == NS_TYPE_COUNT);
    KTEST_ASSERT(UAPI_CONTAINER_SECCOMP_WORDS == 2u);
    KTEST_ASSERT(UAPI_CONTAINER_STATE_CREATED == 1u);
    KTEST_ASSERT(UAPI_CONTAINER_STATE_ACTIVE == 2u);
    KTEST_ASSERT(UAPI_CONTAINER_EXIT_CPU == 137);
    KTEST_ASSERT(UAPI_EDQUOT == 122);
    KTEST_ASSERT((UAPI_CAP_CONTAINER_DEFAULT & ~UAPI_CAP_ALL) == 0u);
    KTEST_ASSERT((UAPI_CAP_CONTAINER_DEFAULT &
                  (UAPI_CAP_SYS_MODULE | UAPI_CAP_SYS_RAWIO |
                   UAPI_CAP_SYS_PTRACE | UAPI_CAP_SYS_BOOT |
                   UAPI_CAP_SYS_TRACE)) == 0u);
    KTEST_ASSERT((UAPI_CAP_CONTAINER_DEFAULT & UAPI_CAP_SYS_ADMIN) != 0u);
    KTEST_ASSERT(container_capable(UAPI_CAP_SYS_MODULE));
    KTEST_ASSERT(container_capable_for(NULL, UAPI_CAP_SYS_TRACE));
    KTEST_ASSERT(container_capget(NULL) == -UAPI_EINVAL);
    KTEST_ASSERT(container_seccomp_install(NULL, 0, 0) == -UAPI_EPERM);
    KTEST_ASSERT(container_info(0, NULL) == -UAPI_EINVAL);
    KTEST_ASSERT(container_set_limits(0, NULL) == -UAPI_EINVAL);

    memset(&limits, 0, sizeof(limits));
    limits.flags = 1u;
    KTEST_ASSERT(container_create("bad", &limits, 0, &id) == -UAPI_EINVAL);
    memset(&limits, 0, sizeof(limits));
    limits.pid_max = CONTAINER_MAX_PIDS + 1u;
    KTEST_ASSERT(container_create("bad", &limits, 0, &id) == -UAPI_EINVAL);
    memset(long_name, 'x', sizeof(long_name) - 1u);
    long_name[sizeof(long_name) - 1u] = '\0';
    KTEST_ASSERT(container_create(long_name, NULL, 0, &id) == -UAPI_EINVAL);
    KTEST_ASSERT(container_create(NULL, NULL,
                                  UAPI_CAP_ALL | (1ull << 40), &id) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(container_create(NULL, NULL, 0, NULL) == -UAPI_EINVAL);

    pr_info("m16: container core ready caps=0x%llx default=0x%llx",
            (unsigned long long)UAPI_CAP_ALL,
            (unsigned long long)UAPI_CAP_CONTAINER_DEFAULT);
}

void m16_test_create(void)
{
    struct uapi_container_limits limits;
    struct uapi_container_info info;
    struct container *container;
    uint32_t id = 0;
    uint32_t again = 0;
    uint64_t initial_ns[NS_TYPE_COUNT];

    for (uint32_t i = 0; i < NS_TYPE_COUNT; i++) {
        initial_ns[i] = m16_ns_id((enum ns_type)i);
    }
    memset(&limits, 0, sizeof(limits));
    limits.cpu_ns = 5000000ull;
    limits.memory_pages = 64u;
    limits.io_bytes = 4096u;
    limits.pid_max = 4u;

    KTEST_ASSERT(container_create("m16-kernel", &limits,
                                  UAPI_CAP_CONTAINER_DEFAULT, &id) == 0);
    KTEST_ASSERT(id != 0u);
    KTEST_ASSERT(container_info(id, &info) == 0);
    KTEST_ASSERT(info.id == id);
    KTEST_ASSERT(info.state == UAPI_CONTAINER_STATE_CREATED);
    KTEST_ASSERT(info.owner_pid == 0u);
    KTEST_ASSERT(info.pids == 0u);
    KTEST_ASSERT(info.caps == UAPI_CAP_CONTAINER_DEFAULT);
    KTEST_ASSERT(info.limits.cpu_ns == limits.cpu_ns);
    KTEST_ASSERT(info.limits.memory_pages == limits.memory_pages);
    KTEST_ASSERT(info.limits.io_bytes == limits.io_bytes);
    KTEST_ASSERT(info.limits.pid_max == limits.pid_max);
    KTEST_ASSERT(strcmp(info.name, "m16-kernel") == 0);
    for (uint32_t i = 0; i < NS_TYPE_COUNT; i++) {
        KTEST_ASSERT(info.ns_ids[i] != 0u);
        KTEST_ASSERT(info.ns_ids[i] != initial_ns[i]);
        for (uint32_t j = 0; j < i; j++) {
            KTEST_ASSERT(info.ns_ids[i] != info.ns_ids[j]);
        }
    }

    container = container_get(id);
    KTEST_ASSERT(container != NULL);
    KTEST_ASSERT(container_id(container) == id);
    KTEST_ASSERT(nsproxy_user(container->nsproxy) != ns_current_user());
    KTEST_ASSERT(nsproxy_mnt(container->nsproxy) != ns_current_mnt());
    container_put(container);

    KTEST_ASSERT(container_info(id + 1000u, &info) == -UAPI_ESRCH);
    KTEST_ASSERT(container_destroy(id) == 0);
    KTEST_ASSERT(container_get(id) == NULL);
    KTEST_ASSERT(container_info(id, &info) == -UAPI_ESRCH);
    KTEST_ASSERT(container_destroy(id) == -UAPI_ESRCH);

    KTEST_ASSERT(container_create("m16-reuse", NULL, 0, &again) == 0);
    KTEST_ASSERT(container_info(again, &info) == 0);
    KTEST_ASSERT(info.caps == 0u);
    KTEST_ASSERT(info.limits.cpu_ns == 0u);
    KTEST_ASSERT(container_destroy(again) == 0);

    pr_info("m16: lifecycle create/info/destroy objects created=%llu destroyed=%llu",
            (unsigned long long)container_get_stats()->created,
            (unsigned long long)container_get_stats()->destroyed);
}

void m16_test_isolation(void)
{
    struct uapi_container_limits limits;
    struct uapi_container_info info;
    struct uapi_stat status;
    struct container *container;
    struct mnt_namespace *mnt;
    struct vfs_file *file = NULL;
    uint32_t id = 0;
    uint32_t mounts_before = vfs_mount_count();
    static const char contents[] = "container-private\n";

    memset(&limits, 0, sizeof(limits));
    KTEST_ASSERT(container_create("m16-iso", &limits, 0, &id) == 0);
    KTEST_ASSERT(vfs_mount_count() == mounts_before + 1u);
    container = container_get(id);
    KTEST_ASSERT(container != NULL);
    mnt = nsproxy_mnt(container->nsproxy);
    KTEST_ASSERT(mnt != NULL);
    KTEST_ASSERT(mnt != ns_current_mnt());

    KTEST_ASSERT(vfs_stat_in_ns("/etc/motd", &status, m16_root_cred(), mnt) ==
                 -UAPI_ENOENT);
    KTEST_ASSERT(vfs_stat_in_ns("/bin/hello", &status, m16_root_cred(), mnt) ==
                 -UAPI_ENOENT);
    KTEST_ASSERT(vfs_open_in_ns("/../../etc/motd", UAPI_O_RDONLY, 0,
                                m16_root_cred(), mnt, &file) ==
                 -UAPI_ENOENT);
    KTEST_ASSERT(file == NULL);
    KTEST_ASSERT(vfs_stat("/etc/motd", &status, m16_root_cred()) == 0);

    KTEST_ASSERT(vfs_open_in_ns(M16_KERNEL_FILE,
                                UAPI_O_CREAT | UAPI_O_RDWR | UAPI_O_TRUNC,
                                0644u, m16_root_cred(), mnt, &file) == 0);
    KTEST_ASSERT(vfs_write(file, 0, contents, sizeof(contents) - 1u) ==
                 (long)(sizeof(contents) - 1u));
    KTEST_ASSERT(vfs_fsync(file) == 0);
    vfs_file_put(file);
    file = NULL;
    KTEST_ASSERT(vfs_stat_in_ns(M16_KERNEL_FILE, &status, m16_root_cred(),
                                mnt) == 0);
    KTEST_ASSERT(status.size == sizeof(contents) - 1u);
    KTEST_ASSERT(vfs_stat(M16_KERNEL_FILE, &status, m16_root_cred()) ==
                 -UAPI_ENOENT);

    KTEST_ASSERT(container_info(id, &info) == 0);
    KTEST_ASSERT(info.ns_ids[NS_TYPE_MNT] == mnt->common.id);
    container_put(container);
    KTEST_ASSERT(container_destroy(id) == 0);
    KTEST_ASSERT(vfs_mount_count() == mounts_before);
    KTEST_ASSERT(vfs_stat("/etc/motd", &status, m16_root_cred()) == 0);

    pr_info("m16: private root hides host paths and clamps parent traversal");
}

void m16_test_limits(void)
{
    struct uapi_container_limits limits;
    struct uapi_container_limits unlimited;
    struct uapi_container_info info;
    struct container *container;
    uint32_t id = 0;

    memset(&limits, 0, sizeof(limits));
    limits.cpu_ns = 1000u;
    limits.memory_pages = 10u;
    limits.io_bytes = 100u;
    limits.pid_max = 2u;
    KTEST_ASSERT(container_create("m16-limits", &limits,
                                  UAPI_CAP_CONTAINER_DEFAULT, &id) == 0);
    container = container_get(id);
    KTEST_ASSERT(container != NULL);

    KTEST_ASSERT(container_account_cpu(container, 400u));
    KTEST_ASSERT(container_account_cpu(container, 400u));
    KTEST_ASSERT(!container_account_cpu(container, 300u));
    KTEST_ASSERT(!container_cpu_tick(NULL, 1000u));

    KTEST_ASSERT(container_account_memory(container, 5u));
    KTEST_ASSERT(container_account_memory(container, 5u));
    KTEST_ASSERT(!container_account_memory(container, 1u));
    container_release_memory(container, 4u);

    KTEST_ASSERT(container_account_io(container, 60u));
    KTEST_ASSERT(container_account_io(container, 40u));
    KTEST_ASSERT(!container_account_io(container, 1u));

    KTEST_ASSERT(container_account_pid(container));
    KTEST_ASSERT(container_account_pid(container));
    KTEST_ASSERT(!container_account_pid(container));
    container_release_pid(container);
    container_release_pid(container);

    KTEST_ASSERT(container_info(id, &info) == 0);
    KTEST_ASSERT(info.cpu_ns_used == 1100u);
    KTEST_ASSERT(info.memory_pages_used == 6u);
    KTEST_ASSERT(info.io_bytes_used == 100u);
    KTEST_ASSERT(info.pids == 0u);
    KTEST_ASSERT(info.cpu_limit_hits == 1u);
    KTEST_ASSERT(info.memory_limit_hits == 1u);
    KTEST_ASSERT(info.io_limit_hits == 1u);
    KTEST_ASSERT(info.pid_limit_hits == 1u);

    memset(&unlimited, 0, sizeof(unlimited));
    KTEST_ASSERT(container_set_limits(id, &unlimited) == 0);
    KTEST_ASSERT(container_account_cpu(container, 1000000000ull));
    KTEST_ASSERT(container_account_memory(container, 100u));
    KTEST_ASSERT(container_account_io(container, 1000u));

    container_put(container);
    KTEST_ASSERT(container_destroy(id) == 0);
    pr_info("m16: cpu/memory/io/pid quotas enforced with per-limit hit counters");
}

void m16_test_caps(void)
{
    struct uapi_container_info info;
    uint32_t id = 0;

    KTEST_ASSERT(container_capable(UAPI_CAP_ALL));
    KTEST_ASSERT(container_capable(UAPI_CAP_SYS_ADMIN));
    KTEST_ASSERT(container_capable_for(NULL, UAPI_CAP_SYS_BOOT));
    KTEST_ASSERT(container_capget(NULL) == -UAPI_EINVAL);

    KTEST_ASSERT(container_create("m16-caps-default", NULL,
                                  UAPI_CAP_CONTAINER_DEFAULT, &id) == 0);
    KTEST_ASSERT(container_info(id, &info) == 0);
    KTEST_ASSERT(info.caps == UAPI_CAP_CONTAINER_DEFAULT);
    KTEST_ASSERT(container_destroy(id) == 0);

    KTEST_ASSERT(container_create("m16-caps-none", NULL, 0, &id) == 0);
    KTEST_ASSERT(container_info(id, &info) == 0);
    KTEST_ASSERT(info.caps == 0u);
    KTEST_ASSERT(container_destroy(id) == 0);

    KTEST_ASSERT(container_create("m16-caps-all", NULL, UAPI_CAP_ALL,
                                  &id) == 0);
    KTEST_ASSERT(container_info(id, &info) == 0);
    KTEST_ASSERT(info.caps == UAPI_CAP_ALL);
    KTEST_ASSERT(container_destroy(id) == 0);

    pr_info("m16: capability bitmap stored per container and subset-checked at create");
}

void m16_test_seccomp(void)
{
    static struct user_process fake;
    uint32_t getuid = UAPI_SYS_GETUID;
    uint32_t capget = UAPI_SYS_CAPGET;
    uint64_t low = UINT64_MAX;
    uint64_t high = UINT64_MAX;
    uint64_t before = container_get_stats()->seccomp_denials;

    memset(&fake, 0, sizeof(fake));
    for (uint32_t i = 0; i < UAPI_CONTAINER_SECCOMP_WORDS; i++) {
        fake.seccomp_allow[i] = UINT64_MAX;
    }
    if (getuid < 32u) {
        low &= ~(1ull << getuid);
    } else {
        high &= ~(1ull << (getuid - 32u));
    }
    KTEST_ASSERT(container_seccomp_install(&fake, low, high) == 0);
    KTEST_ASSERT(!container_syscall_allowed(&fake, UAPI_SYS_GETUID));
    KTEST_ASSERT(container_syscall_allowed(&fake, UAPI_SYS_GETPID));
    KTEST_ASSERT(container_get_stats()->seccomp_denials == before + 1u);

    KTEST_ASSERT(container_seccomp_install(&fake, UINT64_MAX, UINT64_MAX) ==
                 -UAPI_EPERM);
    KTEST_ASSERT(container_seccomp_install(NULL, UINT64_MAX, UINT64_MAX) ==
                 -UAPI_EPERM);

    if (capget < 32u) {
        low &= ~(1ull << capget);
    } else {
        high &= ~(1ull << (capget - 32u));
    }
    KTEST_ASSERT(container_seccomp_install(&fake, low, high) == 0);
    KTEST_ASSERT(!container_syscall_allowed(&fake, UAPI_SYS_CAPGET));
    KTEST_ASSERT(container_syscall_allowed(&fake, UAPI_SYS_SECCOMP));
    KTEST_ASSERT(container_syscall_allowed(&fake, UAPI_SYS_GETPID));

    pr_info("m16: monotonic seccomp mask denies getuid/capget and rejects widening");
}

void m16_test_syscall_table(void)
{
    struct syscall_stats before = *syscall_get_stats();

    KTEST_ASSERT(UAPI_SYSCALL_M13_MAX == UAPI_SYS_MSGCTL);
    KTEST_ASSERT(UAPI_SYSCALL_M14_MAX == UAPI_SYS_SCHEDGET);
    KTEST_ASSERT(UAPI_SYSCALL_M15_MAX == UAPI_SYS_TRACEREAD);
    KTEST_ASSERT(UAPI_SYSCALL_M16_MAX == UAPI_SYS_CAPGET);
    KTEST_ASSERT(UAPI_SYSCALL_MAX >= UAPI_SYS_CAPGET);
    KTEST_ASSERT(UAPI_SYSCALL_MAX > UAPI_SYSCALL_M15_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_CONTAINER_CREATE),
                        "container_create") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_CONTAINER_ENTER),
                        "container_enter") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_CONTAINER_INFO),
                        "container_info") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_CONTAINER_LIMITS),
                        "container_limits") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_CONTAINER_DESTROY),
                        "container_destroy") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SECCOMP), "seccomp") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_CAPGET), "capget") == 0);
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(syscall_name(UAPI_SYSCALL_MAX + 1u) == NULL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYSCALL_MAX + 1u, 0, 0, 0, 0, 0, 0) ==
                 -UAPI_ENOSYS);
    KTEST_ASSERT(syscall_get_stats()->calls == before.calls + 1u);
    KTEST_ASSERT(syscall_get_stats()->unknown == before.unknown + 1u);

    pr_info("m16: syscall ABI extended to %u calls",
            (unsigned int)UAPI_SYSCALL_MAX);
}

void m16_test_user_program(void)
{
    const struct kernel_module *module = module_get(M16_USER_MODULE_INDEX);
    struct syscall_stats before = *syscall_get_stats();
    struct container_stats containers_before = *container_get_stats();
    struct container_stats containers_after;
    struct syscall_stats after;
    static struct user_process process;
    const char *error = NULL;
    int pid;
    int exit_status;

    KTEST_ASSERT(container_ready());
    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);
    KTEST_ASSERT(module_find("/boot/m16test.elf") == module);

    KTEST_ASSERT(user_process_load_module_index(&process,
                                                M16_USER_MODULE_INDEX,
                                                "/m16test", &error));
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(user_process_start(&process));
    if (!user_process_wait(&process, M16_USER_WAIT_SECONDS)) {
        pr_error("m16: ring-3 container workload timed out");
        /*
         * Only tear down a completed group. Unmapping a still-live address
         * space would free state out from under its scheduler slot and leak
         * breakage into later tests.
         */
        if (process.completed) {
            user_process_destroy(&process);
        }
        KTEST_ASSERT(false);
    }

    after = *syscall_get_stats();
    containers_after = *container_get_stats();
    pid = process.pid;
    exit_status = process.exit_status;
    user_process_destroy(&process);

    KTEST_ASSERT(exit_status == UAPI_CONTAINER_EXIT_CPU);
    KTEST_ASSERT(after.container_creates >= before.container_creates + 3u);
    KTEST_ASSERT(after.container_enters >= before.container_enters + 1u);
    KTEST_ASSERT(after.container_infos > before.container_infos);
    KTEST_ASSERT(after.container_limits > before.container_limits);
    KTEST_ASSERT(after.container_destroys >= before.container_destroys + 2u);
    KTEST_ASSERT(after.seccomps >= before.seccomps + 2u);
    KTEST_ASSERT(after.capgets > before.capgets);

    KTEST_ASSERT(containers_after.created >= containers_before.created + 3u);
    KTEST_ASSERT(containers_after.destroyed >=
                 containers_before.destroyed + 3u);
    KTEST_ASSERT(containers_after.enters >= containers_before.enters + 1u);
    KTEST_ASSERT(containers_after.creates_denied >
                 containers_before.creates_denied);
    KTEST_ASSERT(containers_after.cap_denials >
                 containers_before.cap_denials);
    KTEST_ASSERT(containers_after.cpu_limit_hits >
                 containers_before.cpu_limit_hits);
    KTEST_ASSERT(containers_after.memory_limit_hits >
                 containers_before.memory_limit_hits);
    KTEST_ASSERT(containers_after.io_limit_hits >
                 containers_before.io_limit_hits);
    KTEST_ASSERT(containers_after.pid_limit_hits >
                 containers_before.pid_limit_hits);
    KTEST_ASSERT(containers_after.seccomp_denials >
                 containers_before.seccomp_denials);
    KTEST_ASSERT(container_get_stats()->created ==
                 container_get_stats()->destroyed);

    pr_info("m16: ring-3 container workload pid=%d exit=%d creates=%llu destroys=%llu enters=%llu seccomp=%llu",
            pid, exit_status,
            (unsigned long long)containers_after.created,
            (unsigned long long)containers_after.destroyed,
            (unsigned long long)containers_after.enters,
            (unsigned long long)containers_after.seccomp_denials);
}
