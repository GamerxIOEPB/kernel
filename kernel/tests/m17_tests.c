#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/container.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m17_tests.h>
#include <kernel/module.h>
#include <kernel/ns.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>

#define M17_USER_MODULE_INDEX 14u
#define M17_USER_WAIT_SECONDS 90u
#define M17_CPIO_CAPACITY 4096u
#define M17_ROOT_HOST "/m17-root"
#define M17_OPS_HOST "/m17-ops"

static uint8_t m17_cpio[M17_CPIO_CAPACITY];

static struct vfs_cred m17_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static void m17_cpio_hex(uint8_t *destination, uint32_t value)
{
    static const char digits[] = "0123456789abcdef";

    for (int index = 7; index >= 0; index--) {
        destination[index] = (uint8_t)digits[value & 0xfu];
        value >>= 4;
    }
}

static size_t m17_cpio_entry(size_t offset, const char *name, uint32_t mode,
                             const void *data, uint32_t size)
{
    size_t name_size = strlen(name) + 1u;
    size_t name_offset = offset + 110u;
    size_t data_offset = (name_offset + name_size + 3u) & ~(size_t)3u;
    size_t next_offset = (data_offset + size + 3u) & ~(size_t)3u;
    uint8_t *header;

    if (name_size == 0 || next_offset <= offset ||
        next_offset > sizeof(m17_cpio)) {
        return 0;
    }
    header = m17_cpio + offset;
    memset(header, 0, 110u);
    memcpy(header, "070701", 6);
    m17_cpio_hex(header + 6, 1u);
    m17_cpio_hex(header + 14, mode);
    m17_cpio_hex(header + 22, 0u);
    m17_cpio_hex(header + 30, 0u);
    m17_cpio_hex(header + 38, 1u);
    m17_cpio_hex(header + 46, 0u);
    m17_cpio_hex(header + 54, size);
    m17_cpio_hex(header + 62, 0u);
    m17_cpio_hex(header + 70, 0u);
    m17_cpio_hex(header + 78, 0u);
    m17_cpio_hex(header + 86, 0u);
    m17_cpio_hex(header + 94, (uint32_t)name_size);
    m17_cpio_hex(header + 102, 0u);
    memcpy(m17_cpio + name_offset, name, name_size);
    if (size != 0) {
        memcpy(m17_cpio + data_offset, data, size);
    }
    return next_offset;
}

static size_t m17_cpio_finish(size_t offset)
{
    return m17_cpio_entry(offset, "TRAILER!!!", 0u, NULL, 0u);
}

static size_t m17_build_rootfs_image(void)
{
    static const char hello[] = "hello-from-rootfs\n";
    static const char nested[] = "nested\n";
    static const char outside[] = "host-outside\n";
    size_t offset = 0;

    offset = m17_cpio_entry(offset, "sandbox", UAPI_S_IFDIR | 0755u, NULL, 0);
    if (offset == 0) {
        return 0;
    }
    offset = m17_cpio_entry(offset, "sandbox/hello.txt",
                            UAPI_S_IFREG | 0644u, hello,
                            (uint32_t)(sizeof(hello) - 1u));
    if (offset == 0) {
        return 0;
    }
    offset = m17_cpio_entry(offset, "sandbox/sub", UAPI_S_IFDIR | 0755u,
                            NULL, 0);
    if (offset == 0) {
        return 0;
    }
    offset = m17_cpio_entry(offset, "sandbox/sub/nested.txt",
                            UAPI_S_IFREG | 0644u, nested,
                            (uint32_t)(sizeof(nested) - 1u));
    if (offset == 0) {
        return 0;
    }
    offset = m17_cpio_entry(offset, "outside.txt", UAPI_S_IFREG | 0644u,
                            outside, (uint32_t)(sizeof(outside) - 1u));
    if (offset == 0) {
        return 0;
    }
    return m17_cpio_finish(offset);
}

void m17_test_syscall_table(void)
{
    struct syscall_stats before = *syscall_get_stats();

    KTEST_ASSERT(UAPI_SYSCALL_M16_MAX == UAPI_SYS_CAPGET);
    KTEST_ASSERT(UAPI_SYSCALL_M17_MAX == UAPI_SYS_CONTAINER_ROOTFS);
    KTEST_ASSERT(UAPI_SYSCALL_MAX >= UAPI_SYS_CONTAINER_ROOTFS);
    KTEST_ASSERT(UAPI_SYSCALL_MAX > UAPI_SYSCALL_M16_MAX);
    KTEST_ASSERT(UAPI_CONTAINER_ROOTFS_MAX == 64u * 1024u);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_CHROOT), "chroot") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_CONTAINER_ROOTFS),
                        "container_rootfs") == 0);
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(syscall_name(UAPI_SYSCALL_MAX + 1u) == NULL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYSCALL_MAX + 1u, 0, 0, 0, 0, 0, 0) ==
                 -UAPI_ENOSYS);
    KTEST_ASSERT(syscall_get_stats()->calls == before.calls + 1u);
    KTEST_ASSERT(syscall_get_stats()->unknown == before.unknown + 1u);

    pr_info("m17: syscall ABI extended to %u calls",
            (unsigned int)UAPI_SYSCALL_MAX);
}

void m17_test_container_rootfs(void)
{
    struct container *container;
    struct mnt_namespace *ns;
    struct vfs_file *file = NULL;
    struct container_stats before = *container_get_stats();
    struct container_stats after;
    struct vfs_cred cred = m17_root_cred();
    char buffer[32];
    uint32_t id = 0;
    size_t image_size;
    long length;

    image_size = m17_build_rootfs_image();
    KTEST_ASSERT(image_size != 0);

    KTEST_ASSERT(container_create("m17-rootfs", NULL,
                                  UAPI_CAP_CONTAINER_DEFAULT, &id) == 0);
    container = container_get(id);
    KTEST_ASSERT(container != NULL);
    ns = nsproxy_mnt(container->nsproxy);
    KTEST_ASSERT(ns != NULL);

    KTEST_ASSERT(vfs_open_in_ns("/sandbox/hello.txt", UAPI_O_RDONLY, 0,
                                cred, ns, &file) == -UAPI_ENOENT);
    KTEST_ASSERT(container_rootfs(id, m17_cpio, image_size) == 0);
    KTEST_ASSERT(vfs_open_in_ns("/sandbox/hello.txt", UAPI_O_RDONLY, 0,
                                cred, ns, &file) == 0);
    length = vfs_read(file, 0, buffer, sizeof(buffer));
    KTEST_ASSERT(length == 18);
    KTEST_ASSERT(memcmp(buffer, "hello-from-rootfs\n", 18) == 0);
    vfs_file_put(file);
    file = NULL;

    KTEST_ASSERT(vfs_open_in_ns("/outside.txt", UAPI_O_RDONLY, 0, cred, ns,
                                &file) == 0);
    vfs_file_put(file);
    file = NULL;

    /* A second seed is rejected; the first tree stays authoritative. */
    KTEST_ASSERT(container_rootfs(id, m17_cpio, image_size) == -UAPI_EEXIST);
    after = *container_get_stats();
    KTEST_ASSERT(after.rootfs == before.rootfs + 1u);
    KTEST_ASSERT(after.rootfs_denials == before.rootfs_denials + 1u);

    container_put(container);
    KTEST_ASSERT(container_destroy(id) == 0);
}

void m17_test_container_rootfs_reject(void)
{
    static const char payload[] = "data";
    struct container_stats before = *container_get_stats();
    uint32_t id = 0;
    size_t size;

    KTEST_ASSERT(container_create("m17-reject", NULL,
                                  UAPI_CAP_CONTAINER_DEFAULT, &id) == 0);

    KTEST_ASSERT(container_rootfs(id, NULL, 128u) == -UAPI_EINVAL);
    KTEST_ASSERT(container_rootfs(id, m17_cpio, 0u) == -UAPI_EINVAL);
    KTEST_ASSERT(container_rootfs(id, m17_cpio,
                                  UAPI_CONTAINER_ROOTFS_MAX + 1u) ==
                 -UAPI_E2BIG);
    KTEST_ASSERT(container_rootfs(id + 1000u, m17_cpio, 128u) ==
                 -UAPI_ESRCH);

    /* An archive without TRAILER!!! is incomplete. */
    size = m17_cpio_entry(0, "sandbox", UAPI_S_IFDIR | 0755u, NULL, 0);
    KTEST_ASSERT(size != 0);
    KTEST_ASSERT(container_rootfs(id, m17_cpio, size) == -UAPI_EINVAL);

    /* A malformed magic is rejected before any entry is created. */
    size = m17_cpio_entry(0, "sandbox", UAPI_S_IFDIR | 0755u, NULL, 0);
    KTEST_ASSERT(size != 0);
    memcpy(m17_cpio, "BADMAG", 6);
    size = m17_cpio_finish(size);
    KTEST_ASSERT(size != 0);
    KTEST_ASSERT(container_rootfs(id, m17_cpio, size) == -UAPI_EINVAL);

    /* Dot-dot components may never appear in a container image. */
    size = m17_cpio_entry(0, "sandbox", UAPI_S_IFDIR | 0755u, NULL, 0);
    KTEST_ASSERT(size != 0);
    size = m17_cpio_entry(size, "../escape", UAPI_S_IFREG | 0644u, payload,
                          (uint32_t)(sizeof(payload) - 1u));
    KTEST_ASSERT(size != 0);
    size = m17_cpio_finish(size);
    KTEST_ASSERT(size != 0);
    KTEST_ASSERT(container_rootfs(id, m17_cpio, size) == -UAPI_EINVAL);

    /* Symlinks and device nodes are outside the supported subset. */
    size = m17_cpio_entry(0, "link", UAPI_S_IFLNK | 0777u, payload,
                          (uint32_t)(sizeof(payload) - 1u));
    KTEST_ASSERT(size != 0);
    size = m17_cpio_finish(size);
    KTEST_ASSERT(size != 0);
    KTEST_ASSERT(container_rootfs(id, m17_cpio, size) == -UAPI_EINVAL);

    /* Failures do not consume the one-shot seed; a valid image still works. */
    size = m17_build_rootfs_image();
    KTEST_ASSERT(size != 0);
    KTEST_ASSERT(container_rootfs(id, m17_cpio, size) == 0);
    KTEST_ASSERT(container_get_stats()->rootfs == before.rootfs + 1u);
    KTEST_ASSERT(container_get_stats()->rootfs_denials ==
                 before.rootfs_denials + 4u);
    KTEST_ASSERT(container_destroy(id) == 0);
}

void m17_test_vfs_chroot(void)
{
    struct vfs_root base = {NULL, NULL};
    struct vfs_root root;
    struct vfs_dentry *anchor = NULL;
    struct vfs_dentry *bad_anchor = NULL;
    struct vfs_file *file = NULL;
    struct uapi_stat status;
    struct vfs_cred cred = m17_root_cred();
    char buffer[16];

    KTEST_ASSERT(vfs_mkdir(M17_ROOT_HOST, 0755u, cred) == 0 ||
                 vfs_mkdir(M17_ROOT_HOST, 0755u, cred) == -UAPI_EEXIST);
    KTEST_ASSERT(vfs_open("/m17-root/hello.txt",
                          UAPI_O_CREAT | UAPI_O_RDWR | UAPI_O_TRUNC, 0644u,
                          cred, &file) == 0);
    KTEST_ASSERT(vfs_write(file, 0, "inside", 6) == 6);
    vfs_file_put(file);
    file = NULL;

    KTEST_ASSERT(vfs_chroot_at(M17_ROOT_HOST, cred, &base, &anchor) == 0);
    KTEST_ASSERT(anchor != NULL);
    root.ns = NULL;
    root.dentry = anchor;

    KTEST_ASSERT(vfs_open_at("/hello.txt", UAPI_O_RDONLY, 0, cred, &root,
                             &file) == 0);
    KTEST_ASSERT(vfs_read(file, 0, buffer, sizeof(buffer)) == 6);
    KTEST_ASSERT(memcmp(buffer, "inside", 6) == 0);
    vfs_file_put(file);
    file = NULL;

    KTEST_ASSERT(vfs_stat_at("/..", &status, cred, &root) == 0);
    KTEST_ASSERT((status.mode & UAPI_S_IFMT) == UAPI_S_IFDIR);
    KTEST_ASSERT(vfs_open_at("/../hello.txt", UAPI_O_RDONLY, 0, cred, &root,
                             &file) == 0);
    vfs_file_put(file);
    file = NULL;
    KTEST_ASSERT(vfs_open_at("/../etc/motd", UAPI_O_RDONLY, 0, cred, &root,
                             &file) == -UAPI_ENOENT);
    KTEST_ASSERT(vfs_open_at("/etc/motd", UAPI_O_RDONLY, 0, cred, &root,
                             &file) == -UAPI_ENOENT);

    KTEST_ASSERT(vfs_chroot_at("/hello.txt", cred, &root, &bad_anchor) ==
                 -UAPI_ENOTDIR);
    KTEST_ASSERT(bad_anchor == NULL);
    KTEST_ASSERT(vfs_chroot_at("relative", cred, &root, &bad_anchor) ==
                 -UAPI_EINVAL);

    vfs_dentry_put(anchor);
}

void m17_test_vfs_chroot_ops(void)
{
    struct vfs_root base = {NULL, NULL};
    struct vfs_root root;
    struct vfs_dentry *anchor = NULL;
    struct vfs_file *file = NULL;
    struct uapi_stat status;
    struct vfs_cred cred = m17_root_cred();
    char buffer[8];

    KTEST_ASSERT(vfs_mkdir(M17_OPS_HOST, 0755u, cred) == 0 ||
                 vfs_mkdir(M17_OPS_HOST, 0755u, cred) == -UAPI_EEXIST);
    KTEST_ASSERT(vfs_mount_tmpfs(M17_OPS_HOST));
    KTEST_ASSERT(vfs_chroot_at(M17_OPS_HOST, cred, &base, &anchor) == 0);
    root.ns = NULL;
    root.dentry = anchor;

    KTEST_ASSERT(vfs_mkdir_at("/data", 0755u, cred, &root) == 0);
    KTEST_ASSERT(vfs_open_at("/data/file", UAPI_O_CREAT | UAPI_O_RDWR,
                             0644u, cred, &root, &file) == 0);
    KTEST_ASSERT(vfs_write(file, 0, "rooted", 6) == 6);
    vfs_file_put(file);
    file = NULL;

    KTEST_ASSERT(vfs_stat_at("/data/file", &status, cred, &root) == 0);
    KTEST_ASSERT(status.size == 6);
    KTEST_ASSERT((status.mode & UAPI_S_IFMT) == UAPI_S_IFREG);
    KTEST_ASSERT(vfs_chmod_at("/data/file", 0600u, cred, &root) == 0);
    KTEST_ASSERT(vfs_stat_at("/data/file", &status, cred, &root) == 0);
    KTEST_ASSERT((status.mode & 07777u) == 0600u);

    KTEST_ASSERT(vfs_rename_at("/data/file", "/data/renamed", cred,
                               &root) == 0);
    KTEST_ASSERT(vfs_open_at("/data/file", UAPI_O_RDONLY, 0, cred, &root,
                             &file) == -UAPI_ENOENT);
    KTEST_ASSERT(vfs_truncate_at("/data/renamed", 3u, cred, &root) == 0);
    KTEST_ASSERT(vfs_open_at("/data/renamed", UAPI_O_RDONLY, 0, cred, &root,
                             &file) == 0);
    KTEST_ASSERT(vfs_read(file, 0, buffer, sizeof(buffer)) == 3);
    KTEST_ASSERT(memcmp(buffer, "roo", 3) == 0);
    vfs_file_put(file);
    file = NULL;

    /*
     * The anchor is the tmpfs mount root. A mount root has no parent inside
     * this namespace, so ".." must clamp to the anchor instead of following
     * the mountpoint back into the host tree.
     */
    KTEST_ASSERT(vfs_open_at("/clamp.txt", UAPI_O_CREAT | UAPI_O_RDWR,
                             0644u, cred, &root, &file) == 0);
    vfs_file_put(file);
    file = NULL;
    KTEST_ASSERT(vfs_open_at("/../clamp.txt", UAPI_O_RDONLY, 0, cred, &root,
                             &file) == 0);
    vfs_file_put(file);
    file = NULL;

    KTEST_ASSERT(vfs_mkdir_at("/mnt", 0755u, cred, &root) == 0);
    KTEST_ASSERT(vfs_mount_tmpfs_at("/mnt", &root));
    KTEST_ASSERT(vfs_open_at("/mnt/inner", UAPI_O_CREAT | UAPI_O_RDWR,
                             0644u, cred, &root, &file) == 0);
    vfs_file_put(file);
    file = NULL;
    KTEST_ASSERT(vfs_umount_at("/mnt", false, &root));
    KTEST_ASSERT(vfs_open_at("/mnt/inner", UAPI_O_RDONLY, 0, cred, &root,
                             &file) == -UAPI_ENOENT);

    KTEST_ASSERT(vfs_rmdir_at("/mnt", cred, &root) == 0);
    KTEST_ASSERT(vfs_unlink_at("/data/renamed", cred, &root) == 0);
    KTEST_ASSERT(vfs_unlink_at("/clamp.txt", cred, &root) == 0);
    KTEST_ASSERT(vfs_rmdir_at("/data", cred, &root) == 0);

    vfs_dentry_put(anchor);
    KTEST_ASSERT(vfs_umount(M17_OPS_HOST, false));
}

void m17_test_user_program(void)
{
    const struct kernel_module *module = module_get(M17_USER_MODULE_INDEX);
    struct syscall_stats before = *syscall_get_stats();
    struct syscall_stats after;
    struct container_stats containers_before = *container_get_stats();
    struct container_stats containers_after;
    static struct user_process process;
    const char *error = NULL;
    int pid;
    int exit_status;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);
    KTEST_ASSERT(module_find("/boot/m17test.elf") == module);

    KTEST_ASSERT(containers_before.created ==
                 containers_before.destroyed);
    KTEST_ASSERT(user_process_load_module_index(&process,
                                                M17_USER_MODULE_INDEX,
                                                "/m17test", &error));
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(user_process_start(&process));
    KTEST_ASSERT(user_process_wait(&process, M17_USER_WAIT_SECONDS));
    KTEST_ASSERT(process.exit_status == 0);

    after = *syscall_get_stats();
    KTEST_ASSERT(after.chroots >= before.chroots + 4u);
    KTEST_ASSERT(after.container_rootfs >= before.container_rootfs + 6u);

    containers_after = *container_get_stats();
    KTEST_ASSERT(containers_after.created >= containers_before.created + 2u);
    KTEST_ASSERT(containers_after.destroyed >=
                 containers_before.destroyed + 2u);
    KTEST_ASSERT(containers_after.rootfs >= containers_before.rootfs + 1u);
    KTEST_ASSERT(containers_after.rootfs_denials >
                 containers_before.rootfs_denials);

    pid = process.pid;
    exit_status = process.exit_status;
    user_process_destroy(&process);
    KTEST_ASSERT(container_get_stats()->created ==
                 container_get_stats()->destroyed);

    pr_info("m17: ring-3 filesystem-view workload pid=%d exit=%d chroots=%llu rootfs=%llu denials=%llu",
            pid, exit_status,
            (unsigned long long)after.chroots,
            (unsigned long long)containers_after.rootfs,
            (unsigned long long)containers_after.rootfs_denials);
}
