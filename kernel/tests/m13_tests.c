#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/ipc.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m13_tests.h>
#include <kernel/module.h>
#include <kernel/net.h>
#include <kernel/ns.h>
#include <kernel/string.h>
#include <kernel/user.h>
#include <kernel/vfs.h>

#define M13_MNT_PRIVATE "/m13mnt"
#define M13_MNT_SHARED "/m13shared"
#define M13_MNT_FILE M13_MNT_SHARED "/file"
#define M13_IPC_KEY 0x4D313301
#define M13_IPC_PRIVATE_A 0x4D313302
#define M13_USER_WAIT_SECONDS 30u

static struct vfs_cred m13_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static bool m13_write_path(const char *path, const void *data, size_t length)
{
    struct vfs_file *file = NULL;
    long written;

    if (vfs_open(path, UAPI_O_CREAT | UAPI_O_RDWR | UAPI_O_TRUNC, 0644u,
                 m13_root_cred(), &file) != 0) {
        return false;
    }
    written = length == 0 ? 0 : vfs_write(file, 0, data, length);
    if (written != (long)length) {
        vfs_file_put(file);
        return false;
    }
    if (vfs_fsync(file) != 0) {
        vfs_file_put(file);
        return false;
    }
    vfs_file_put(file);
    return true;
}

static long m13_read_path(const char *path, void *buffer, size_t length)
{
    struct vfs_file *file = NULL;
    long result;

    if (vfs_open(path, UAPI_O_RDONLY, 0, m13_root_cred(), &file) != 0) {
        return -UAPI_ENOENT;
    }
    result = vfs_read(file, 0, buffer, length);
    vfs_file_put(file);
    return result;
}

void m13_test_init(void)
{
    const struct ns_stats *stats = ns_get_stats();

    KTEST_ASSERT(ns_ready());
    KTEST_ASSERT(nsproxy_initial() != NULL);
    KTEST_ASSERT(ns_current_proxy() == nsproxy_initial());
    KTEST_ASSERT(ns_current_user() == user_ns_initial());
    KTEST_ASSERT(ns_current_uts() == uts_ns_initial());
    KTEST_ASSERT(ns_current_pid() == pid_ns_initial());
    KTEST_ASSERT(ns_current_mnt() == mnt_ns_initial());
    KTEST_ASSERT(ns_current_net() == net_ns_initial());
    KTEST_ASSERT(ns_current_ipc() == ipc_ns_initial());

    KTEST_ASSERT(user_ns_initial()->common.id != 0);
    KTEST_ASSERT(uts_ns_initial()->common.id != 0);
    KTEST_ASSERT(pid_ns_initial()->common.id != 0);
    KTEST_ASSERT(mnt_ns_initial()->common.id != 0);
    KTEST_ASSERT(net_ns_initial()->common.id != 0);
    KTEST_ASSERT(ipc_ns_initial()->common.id != 0);

    KTEST_ASSERT(user_ns_initial()->common.id != uts_ns_initial()->common.id);
    KTEST_ASSERT(uts_ns_initial()->common.id != pid_ns_initial()->common.id);
    KTEST_ASSERT(pid_ns_initial()->common.id != mnt_ns_initial()->common.id);
    KTEST_ASSERT(mnt_ns_initial()->common.id != net_ns_initial()->common.id);
    KTEST_ASSERT(net_ns_initial()->common.id != ipc_ns_initial()->common.id);

    KTEST_ASSERT(ns_find(user_ns_initial()->common.id) ==
                 &user_ns_initial()->common);
    KTEST_ASSERT(ns_find(uts_ns_initial()->common.id) ==
                 &uts_ns_initial()->common);
    KTEST_ASSERT(ns_find(pid_ns_initial()->common.id) ==
                 &pid_ns_initial()->common);
    KTEST_ASSERT(ns_find(mnt_ns_initial()->common.id) ==
                 &mnt_ns_initial()->common);
    KTEST_ASSERT(ns_find(net_ns_initial()->common.id) ==
                 &net_ns_initial()->common);
    KTEST_ASSERT(ns_find(ipc_ns_initial()->common.id) ==
                 &ipc_ns_initial()->common);
    KTEST_ASSERT(ns_find(0) == NULL);

    KTEST_ASSERT(strcmp(ns_type_name(NS_TYPE_USER), "user") == 0);
    KTEST_ASSERT(strcmp(ns_type_name(NS_TYPE_UTS), "uts") == 0);
    KTEST_ASSERT(strcmp(ns_type_name(NS_TYPE_PID), "pid") == 0);
    KTEST_ASSERT(strcmp(ns_type_name(NS_TYPE_MNT), "mnt") == 0);
    KTEST_ASSERT(strcmp(ns_type_name(NS_TYPE_NET), "net") == 0);
    KTEST_ASSERT(strcmp(ns_type_name(NS_TYPE_IPC), "ipc") == 0);
    KTEST_ASSERT(strcmp(ns_type_name(NS_TYPE_COUNT), "unknown") == 0);

    KTEST_ASSERT(stats->created >= NS_TYPE_COUNT);
    KTEST_ASSERT(strcmp(uts_ns_initial()->hostname, "kernel") == 0);
    KTEST_ASSERT(strcmp(uts_ns_initial()->domainname, "localdomain") == 0);
    pr_info("m13: initial namespaces user=%u uts=%u pid=%u mnt=%u net=%u ipc=%u",
            (unsigned int)user_ns_initial()->common.id,
            (unsigned int)uts_ns_initial()->common.id,
            (unsigned int)pid_ns_initial()->common.id,
            (unsigned int)mnt_ns_initial()->common.id,
            (unsigned int)net_ns_initial()->common.id,
            (unsigned int)ipc_ns_initial()->common.id);
}

void m13_test_uts(void)
{
    struct uts_namespace *ns;
    const struct ns_stats *stats = ns_get_stats();
    uint64_t created = stats->created;
    uint64_t destroyed = stats->destroyed;
    char saved_hostname[NS_NAME_MAX];

    strlcpy(saved_hostname, uts_ns_initial()->hostname,
            sizeof(saved_hostname));

    ns = uts_ns_create(uts_ns_initial(), user_ns_initial());
    KTEST_ASSERT(ns != NULL);
    KTEST_ASSERT(ns->common.used);
    KTEST_ASSERT(ns->common.type == NS_TYPE_UTS);
    KTEST_ASSERT(ns->common.parent == &uts_ns_initial()->common);
    KTEST_ASSERT(ns->common.owner == &user_ns_initial()->common);
    KTEST_ASSERT(ns->common.id != uts_ns_initial()->common.id);
    KTEST_ASSERT(stats->created == created + 1);
    KTEST_ASSERT(strcmp(ns->hostname, saved_hostname) == 0);
    KTEST_ASSERT(strcmp(ns->domainname, "localdomain") == 0);
    KTEST_ASSERT(ns_owner_is_current_user(&ns->common));

    KTEST_ASSERT(uts_ns_set_hostname(ns, "m13-uts", 7u));
    KTEST_ASSERT(strcmp(ns->hostname, "m13-uts") == 0);
    KTEST_ASSERT(strcmp(uts_ns_initial()->hostname, saved_hostname) == 0);
    KTEST_ASSERT(uts_ns_set_domainname(ns, "m13.domain", 10u));
    KTEST_ASSERT(strcmp(ns->domainname, "m13.domain") == 0);
    KTEST_ASSERT(strcmp(uts_ns_initial()->domainname, "localdomain") == 0);

    KTEST_ASSERT(!uts_ns_set_hostname(ns, "bad/name", 8u));
    KTEST_ASSERT(!uts_ns_set_hostname(ns, "bad\0name", 8u));
    KTEST_ASSERT(strcmp(ns->hostname, "m13-uts") == 0);
    KTEST_ASSERT(!uts_ns_set_hostname(ns, "too-long",
                                      NS_NAME_MAX));

    ns_get(&ns->common);
    KTEST_ASSERT(ns->common.refcount == 2u);
    ns_put(&ns->common);
    KTEST_ASSERT(ns->common.used);
    ns_put(&ns->common);
    KTEST_ASSERT(!ns->common.used);
    KTEST_ASSERT(stats->destroyed == destroyed + 1);
    pr_info("m13: uts namespace clone/isolation/refcount verified");
}

void m13_test_user(void)
{
    struct user_namespace *parent;
    struct user_namespace *nested;
    uint32_t mapped = 0;
    const struct ns_stats *stats = ns_get_stats();
    uint64_t created = stats->created;
    uint64_t destroyed = stats->destroyed;

    KTEST_ASSERT(user_ns_map_uid(user_ns_initial(), 1234u, &mapped));
    KTEST_ASSERT(mapped == 1234u);
    KTEST_ASSERT(user_ns_map_gid(user_ns_initial(), 4321u, &mapped));
    KTEST_ASSERT(mapped == 4321u);
    KTEST_ASSERT(user_ns_to_initial_uid(user_ns_initial(), 77u, &mapped));
    KTEST_ASSERT(mapped == 77u);

    parent = user_ns_create(user_ns_initial(), 1000u, 2000u, NULL);
    KTEST_ASSERT(parent != NULL);
    KTEST_ASSERT(parent->uid_offset == 1000u);
    KTEST_ASSERT(parent->gid_offset == 2000u);
    KTEST_ASSERT(parent->uid_count == 1u);
    KTEST_ASSERT(parent->gid_count == 1u);
    KTEST_ASSERT(parent->common.parent == &user_ns_initial()->common);
    KTEST_ASSERT(ns_owner_is_current_user(&user_ns_initial()->common));
    KTEST_ASSERT(!ns_owner_is_current_user(&parent->common));

    KTEST_ASSERT(user_ns_map_uid(parent, 0u, &mapped));
    KTEST_ASSERT(mapped == 1000u);
    KTEST_ASSERT(!user_ns_map_uid(parent, 1u, &mapped));
    KTEST_ASSERT(user_ns_map_gid(parent, 0u, &mapped));
    KTEST_ASSERT(mapped == 2000u);
    KTEST_ASSERT(!user_ns_map_gid(parent, 1u, &mapped));
    KTEST_ASSERT(user_ns_to_initial_uid(parent, 0u, &mapped));
    KTEST_ASSERT(mapped == 1000u);
    KTEST_ASSERT(user_ns_to_initial_gid(parent, 0u, &mapped));
    KTEST_ASSERT(mapped == 2000u);

    nested = user_ns_create(parent, 0u, 0u, NULL);
    KTEST_ASSERT(nested != NULL);
    KTEST_ASSERT(nested->common.parent == &parent->common);
    KTEST_ASSERT(user_ns_map_uid(nested, 0u, &mapped));
    KTEST_ASSERT(mapped == 0u);
    KTEST_ASSERT(user_ns_to_initial_uid(nested, 0u, &mapped));
    KTEST_ASSERT(mapped == 1000u);
    KTEST_ASSERT(user_ns_to_initial_gid(nested, 0u, &mapped));
    KTEST_ASSERT(mapped == 2000u);
    KTEST_ASSERT(!user_ns_to_initial_uid(nested, 1u, &mapped));
    KTEST_ASSERT(stats->created == created + 2u);

    ns_put(&nested->common);
    KTEST_ASSERT(stats->destroyed == destroyed + 1u);
    ns_put(&parent->common);
    KTEST_ASSERT(stats->destroyed == destroyed + 2u);
    pr_info("m13: user namespace uid/gid mapping and nesting verified");
}

void m13_test_pid(void)
{
    struct pid_namespace *first;
    struct pid_namespace *second;
    struct pid_namespace *third;
    const struct ns_stats *stats = ns_get_stats();
    uint64_t created = stats->created;

    first = pid_ns_create(pid_ns_initial(), user_ns_initial());
    KTEST_ASSERT(first != NULL);
    KTEST_ASSERT(first->next_pid == 1u);
    KTEST_ASSERT(pid_ns_alloc(first) == 1u);
    KTEST_ASSERT(pid_ns_alloc(first) == 2u);

    second = pid_ns_create(first, user_ns_initial());
    KTEST_ASSERT(second != NULL);
    KTEST_ASSERT(second->common.parent == &first->common);
    KTEST_ASSERT(pid_ns_alloc(second) == 1u);

    third = pid_ns_create(second, user_ns_initial());
    KTEST_ASSERT(third != NULL);
    KTEST_ASSERT(third->common.parent == &second->common);
    KTEST_ASSERT(stats->created == created + 3u);

    /* The initial namespace plus three descendants exhausts the depth. */
    KTEST_ASSERT(pid_ns_create(third, user_ns_initial()) == NULL);
    KTEST_ASSERT(stats->created == created + 3u);
    KTEST_ASSERT(pid_ns_alloc(NULL) == 0u);

    ns_put(&third->common);
    ns_put(&second->common);
    ns_put(&first->common);
    pr_info("m13: pid namespace depth limit and pid allocation verified");
}

void m13_test_mount(void)
{
    struct mnt_namespace *ns;
    struct uapi_stat status;
    uint32_t base = vfs_mount_count();
    uint32_t shared_mounts;
    int result;
    char buffer[16];

    result = vfs_mkdir(M13_MNT_PRIVATE, 0755u, m13_root_cred());
    KTEST_ASSERT(result == 0 || result == -UAPI_EEXIST);
    result = vfs_mkdir(M13_MNT_SHARED, 0755u, m13_root_cred());
    KTEST_ASSERT(result == 0 || result == -UAPI_EEXIST);

    KTEST_ASSERT(vfs_mount_tmpfs(M13_MNT_SHARED));
    KTEST_ASSERT(vfs_mount_count() == base + 1u);
    KTEST_ASSERT(m13_write_path(M13_MNT_FILE, "shared", 6u));

    ns = mnt_ns_create(mnt_ns_initial(), user_ns_initial());
    KTEST_ASSERT(ns != NULL);
    KTEST_ASSERT(vfs_mount_ns_clone(ns, mnt_ns_initial()));
    shared_mounts = vfs_mount_count();
    KTEST_ASSERT(shared_mounts == base + 3u);

    KTEST_ASSERT(vfs_stat_in_ns(M13_MNT_FILE, &status, m13_root_cred(), ns) ==
                 0);
    KTEST_ASSERT(status.size == 6u);
    KTEST_ASSERT(m13_read_path(M13_MNT_FILE, buffer, sizeof(buffer)) == 6);
    KTEST_ASSERT(memcmp(buffer, "shared", 6u) == 0);
    memset(buffer, 0, sizeof(buffer));

    KTEST_ASSERT(vfs_umount_in_ns(M13_MNT_SHARED, false, ns));
    KTEST_ASSERT(vfs_stat_in_ns(M13_MNT_FILE, &status, m13_root_cred(), ns) ==
                 -UAPI_ENOENT);
    KTEST_ASSERT(m13_read_path(M13_MNT_FILE, buffer, sizeof(buffer)) == 6);
    KTEST_ASSERT(memcmp(buffer, "shared", 6u) == 0);

    KTEST_ASSERT(vfs_mount_tmpfs_in_ns(M13_MNT_PRIVATE, ns));
    KTEST_ASSERT(vfs_stat_in_ns(M13_MNT_PRIVATE, &status, m13_root_cred(),
                                ns) == 0);
    KTEST_ASSERT(!vfs_umount(M13_MNT_PRIVATE, false));
    KTEST_ASSERT(vfs_umount_in_ns(M13_MNT_PRIVATE, false, ns));
    KTEST_ASSERT(!vfs_umount_in_ns(M13_MNT_PRIVATE, false, ns));

    ns_put(&ns->common);
    KTEST_ASSERT(vfs_mount_count() == base + 1u);
    KTEST_ASSERT(vfs_umount(M13_MNT_SHARED, false));
    KTEST_ASSERT(vfs_mount_count() == base);
    KTEST_ASSERT(vfs_rmdir(M13_MNT_SHARED, m13_root_cred()) == 0);
    KTEST_ASSERT(vfs_rmdir(M13_MNT_PRIVATE, m13_root_cred()) == 0);
    pr_info("m13: mount namespace clone, shared superblock, and isolation verified");
}

void m13_test_net(void)
{
    struct net_namespace *ns;
    struct net_device *loopback;
    struct net_device *route_device = NULL;
    uint32_t next_hop = 0;
    uint32_t initial_count = net_device_count_in_ns(net_ns_initial());

    ns = net_ns_create(net_ns_initial(), user_ns_initial());
    KTEST_ASSERT(ns != NULL);
    KTEST_ASSERT(ns->common.parent == &net_ns_initial()->common);
    KTEST_ASSERT(net_device_count_in_ns(ns) == 1u);
    KTEST_ASSERT(net_device_count_in_ns(net_ns_initial()) == initial_count);

    loopback = net_find_device_in_ns(ns, "lo");
    KTEST_ASSERT(loopback != NULL);
    KTEST_ASSERT(loopback->ns == ns);
    KTEST_ASSERT(net_device_is_up(loopback));
    KTEST_ASSERT(net_iface_is_local4(loopback, 0x7F000001u));
    KTEST_ASSERT(net_default_device_in_ns(ns) == loopback);
    KTEST_ASSERT(net_route_lookup4_in_ns(ns, 0x7F000001u, &route_device,
                                         &next_hop));
    KTEST_ASSERT(route_device == loopback);
    KTEST_ASSERT(next_hop == 0x7F000001u);
    KTEST_ASSERT(net_find_device_in_ns(net_ns_initial(), "lo") != loopback);

    ns_put(&ns->common);
    KTEST_ASSERT(net_device_count_in_ns(net_ns_initial()) == initial_count);
    pr_info("m13: per-network-namespace loopback and route isolation verified");
}

void m13_test_ipc(void)
{
    struct ipc_namespace *ns;
    const struct ipc_stats *stats = ipc_get_stats();
    uint64_t creates = stats->creates;
    uint64_t removes = stats->removes;
    long queue;
    long private_a;
    long private_b;

    queue = ipc_msgget(M13_IPC_KEY, UAPI_IPC_CREAT | 0600);
    KTEST_ASSERT(queue > 0);
    KTEST_ASSERT(ipc_msgget(M13_IPC_KEY,
                            UAPI_IPC_CREAT | UAPI_IPC_EXCL | 0600) ==
                 -UAPI_EEXIST);
    KTEST_ASSERT(ipc_msgget(M13_IPC_KEY, 0) == queue);
    KTEST_ASSERT(ipc_msgget(M13_IPC_KEY + 1, 0) == -UAPI_ENOENT);
    KTEST_ASSERT(stats->creates == creates + 1u);

    private_a = ipc_msgget(UAPI_IPC_PRIVATE, 0600);
    private_b = ipc_msgget(UAPI_IPC_PRIVATE, 0600);
    KTEST_ASSERT(private_a > 0);
    KTEST_ASSERT(private_b > 0);
    KTEST_ASSERT(private_a != private_b);
    KTEST_ASSERT(ipc_msgctl((int)queue, UAPI_IPC_STAT, NULL) ==
                 -UAPI_EFAULT);
    KTEST_ASSERT(ipc_msgctl(0x7FFFFFFF, UAPI_IPC_RMID, NULL) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(ipc_msgctl((int)queue, 123u, NULL) == -UAPI_EINVAL);

    ns = ipc_ns_create(ipc_ns_initial(), user_ns_initial());
    KTEST_ASSERT(ns != NULL);
    ns_put(&ns->common);
    KTEST_ASSERT(ipc_msgget(M13_IPC_KEY, 0) == queue);

    KTEST_ASSERT(ipc_msgctl((int)queue, UAPI_IPC_RMID, NULL) == 0);
    KTEST_ASSERT(ipc_msgctl((int)private_a, UAPI_IPC_RMID, NULL) == 0);
    KTEST_ASSERT(ipc_msgctl((int)private_b, UAPI_IPC_RMID, NULL) == 0);
    KTEST_ASSERT(ipc_msgctl((int)queue, UAPI_IPC_RMID, NULL) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(stats->removes == removes + 3u);
    pr_info("m13: IPC queue keys, control commands, and ns release verified");
}

void m13_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_M11_MAX == UAPI_SYS_RECV);
    KTEST_ASSERT(UAPI_SYSCALL_M12_MAX == UAPI_SYS_RECV);
    KTEST_ASSERT(UAPI_SYSCALL_M13_MAX == UAPI_SYS_MSGCTL);
    KTEST_ASSERT(UAPI_SYSCALL_MAX >= UAPI_SYSCALL_M13_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_MAX > UAPI_SYSCALL_M11_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_UNSHARE), "unshare") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SETHOSTNAME), "sethostname") ==
                 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_GETHOSTNAME), "gethostname") ==
                 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SETDOMAINNAME),
                        "setdomainname") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_GETDOMAINNAME),
                        "getdomainname") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_GETUID), "getuid") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_GETGID), "getgid") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SETUID), "setuid") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SETGID), "setgid") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_GETPPID), "getppid") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_NSGETID), "nsgetid") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_MSGGET), "msgget") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_MSGSND), "msgsnd") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_MSGRCV), "msgrcv") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_MSGCTL), "msgctl") == 0);
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(syscall_name(UAPI_SYSCALL_MAX + 1u) == NULL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYSCALL_MAX + 1u, 0, 0, 0, 0, 0, 0) ==
                 -UAPI_ENOSYS);
    pr_info("m13: syscall ABI extended to %u calls", (unsigned int)syscall_count());
}

void m13_test_user_program(void)
{
    const struct kernel_module *module = module_get(10);
    struct syscall_stats before = *syscall_get_stats();
    struct ns_stats namespaces_before = *ns_get_stats();
    const struct syscall_stats *stats;
    static struct user_process process;
    const char *error = NULL;
    int pid;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);
    KTEST_ASSERT(module_find("/boot/m13test.elf") == module);
    KTEST_ASSERT(user_process_load_module_index(&process, 10, "/m13test",
                                                &error));
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(user_process_start(&process));
    KTEST_ASSERT(user_process_wait(&process, M13_USER_WAIT_SECONDS));
    KTEST_ASSERT(process.exit_status == 0);

    stats = syscall_get_stats();
    KTEST_ASSERT(stats->unshares > before.unshares);
    KTEST_ASSERT(stats->sethostname > before.sethostname);
    KTEST_ASSERT(stats->gethostname > before.gethostname);
    KTEST_ASSERT(stats->setdomainname > before.setdomainname);
    KTEST_ASSERT(stats->getdomainname > before.getdomainname);
    KTEST_ASSERT(stats->getuid > before.getuid);
    KTEST_ASSERT(stats->getgid > before.getgid);
    KTEST_ASSERT(stats->setuid > before.setuid);
    KTEST_ASSERT(stats->setgid > before.setgid);
    KTEST_ASSERT(stats->getppid > before.getppid);
    KTEST_ASSERT(stats->nsgetid > before.nsgetid);
    KTEST_ASSERT(stats->msgget > before.msgget);
    KTEST_ASSERT(stats->msgsnd > before.msgsnd);
    KTEST_ASSERT(stats->msgrcv > before.msgrcv);
    KTEST_ASSERT(stats->msgctl > before.msgctl);
    KTEST_ASSERT(ns_get_stats()->unshares > namespaces_before.unshares);
    KTEST_ASSERT(ns_get_stats()->hostname_sets >
                 namespaces_before.hostname_sets);
    KTEST_ASSERT(ns_get_stats()->domainname_sets >
                 namespaces_before.domainname_sets);

    pid = process.pid;
    user_process_destroy(&process);
    pr_info("m13: ring-3 namespace/IPC program pid=%d unshares=%llu", pid,
            (unsigned long long)ns_get_stats()->unshares);
}
