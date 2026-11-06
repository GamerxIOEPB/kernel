#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <app.h>
#include <userlib.h>

#define M17_ROOTFS_CAPACITY 4096u
#define M17_IO_BUFFER 64u

static uint8_t m17_image[M17_ROOTFS_CAPACITY];
static char m17_buffer[M17_IO_BUFFER];
static int m17_failures;

static size_t m17_strlen(const char *text)
{
    size_t length = 0;

    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static bool m17_equal(const void *first, const void *second, size_t length)
{
    const uint8_t *left = first;
    const uint8_t *right = second;

    for (size_t index = 0; index < length; index++) {
        if (left[index] != right[index]) {
            return false;
        }
    }
    return true;
}

static void m17_print(const char *text)
{
    (void)user_write(1, text, m17_strlen(text));
}

static void m17_check(bool condition, const char *name)
{
    if (!condition) {
        m17_print("m17: FAIL ");
        m17_print(name);
        m17_print("\n");
        m17_failures++;
    }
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
    static const char magic[] = "070701";
    size_t name_size = m17_strlen(name) + 1u;
    size_t name_offset = offset + 110u;
    size_t data_offset = (name_offset + name_size + 3u) & ~(size_t)3u;
    size_t next_offset = (data_offset + size + 3u) & ~(size_t)3u;
    uint8_t *header;

    if (next_offset <= offset || next_offset > sizeof(m17_image)) {
        return 0;
    }
    header = m17_image + offset;
    for (size_t index = 0; index < 110u; index++) {
        header[index] = 0;
    }
    for (size_t index = 0; index < 6u; index++) {
        header[index] = (uint8_t)magic[index];
    }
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
    for (size_t index = 0; index < name_size; index++) {
        m17_image[name_offset + index] = (uint8_t)name[index];
    }
    if (size != 0) {
        const uint8_t *bytes = data;

        for (uint32_t index = 0; index < size; index++) {
            m17_image[data_offset + index] = bytes[index];
        }
    }
    return next_offset;
}

static size_t m17_build_image(void)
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
    return m17_cpio_entry(offset, "TRAILER!!!", 0u, NULL, 0u);
}

static long m17_read_all(const char *path, const char *expected,
                         size_t expected_length)
{
    long fd = user_open(path, UAPI_O_RDONLY, 0);
    long length;

    if (fd < 0) {
        return fd;
    }
    length = user_read(fd, m17_buffer, sizeof(m17_buffer));
    (void)user_close(fd);
    if (length != (long)expected_length) {
        m17_check(false, path);
        return -1;
    }
    if (!m17_equal(m17_buffer, expected, expected_length)) {
        m17_check(false, path);
        return -1;
    }
    return 0;
}

static int m17_no_cap_child(uint32_t id)
{
    long child = user_fork();
    long reaped;
    int status = -1;

    if (child == 0) {
        uint64_t caps = 0;

        if (user_container_enter(id) != 0) {
            user_exit(1);
        }
        if (user_capget(&caps) != 0 ||
            (caps & UAPI_CAP_SYS_CHROOT) != 0) {
            user_exit(2);
        }
        if (user_chroot("/") != -UAPI_EPERM) {
            user_exit(3);
        }
        user_exit(0);
    }
    if (child < 0) {
        return -1;
    }
    reaped = user_waitpid(child, &status, 0);
    return reaped == child && status == 0 ? 0 : -1;
}

static int m17_inherit_child(void)
{
    long child = user_fork();
    long reaped;
    int status = -1;

    if (child == 0) {
        int result = 0;

        if (m17_read_all("/nested.txt", "nested\n", 7u) != 0) {
            result = 1;
        }
        if (user_chroot("/../..") != 0) {
            result = 2;
        }
        if (m17_read_all("/nested.txt", "nested\n", 7u) != 0) {
            result = 3;
        }
        user_exit(result);
    }
    if (child < 0) {
        return -1;
    }
    reaped = user_waitpid(child, &status, 0);
    return reaped == child && status == 0 ? 0 : -1;
}

static int m17_run(void)
{
    static const char hello[] = "hello-from-rootfs\n";
    static const char nested[] = "nested\n";
    static const char outside[] = "host-outside\n";
    struct uapi_stat status;
    uint32_t restricted = 0;
    uint32_t id = 0;
    size_t image_size;
    long fd;

    m17_print("m17: starting filesystem-view workload\n");
    image_size = m17_build_image();
    m17_check(image_size != 0, "build cpio image");

    m17_check(user_container_create("m17-restricted", NULL,
                                    UAPI_CAP_CONTAINER_DEFAULT &
                                        ~UAPI_CAP_SYS_CHROOT,
                                    &restricted) == 0,
              "create restricted container");
    m17_check(user_container_rootfs(restricted, NULL, 16u) == -UAPI_EFAULT,
              "rootfs rejects NULL image");
    m17_check(user_container_rootfs(restricted, m17_image, 0u) ==
                  -UAPI_EINVAL,
              "rootfs rejects zero size");
    m17_check(user_container_rootfs(restricted, m17_image,
                                    UAPI_CONTAINER_ROOTFS_MAX + 1u) ==
                  -UAPI_E2BIG,
              "rootfs rejects oversized image");
    m17_check(user_container_rootfs(restricted + 999u, m17_image,
                                    image_size) == -UAPI_ESRCH,
              "rootfs rejects unknown id");

    m17_check(user_chroot(NULL) == -UAPI_EFAULT, "chroot rejects NULL path");
    m17_check(user_chroot("relative") == -UAPI_EINVAL,
              "chroot rejects relative path");
    m17_check(user_chroot("/missing-m17") == -UAPI_ENOENT,
              "chroot rejects missing path");
    m17_check(user_chroot("/etc/motd") == -UAPI_ENOTDIR,
              "chroot rejects regular file");

    m17_check(m17_no_cap_child(restricted) == 0,
              "chroot requires CAP_SYS_CHROOT");
    m17_check(user_container_destroy(restricted) == 0,
              "destroy restricted container");

    m17_check(user_container_create("m17-main", NULL,
                                    UAPI_CAP_CONTAINER_DEFAULT, &id) == 0,
              "create main container");
    m17_check(user_container_rootfs(id, m17_image, image_size) == 0,
              "seed container rootfs");
    m17_check(user_container_rootfs(id, m17_image, image_size) ==
                  -UAPI_EEXIST,
              "rootfs is one-shot");
    m17_check(user_container_enter(id) == 0, "enter container");

    /* The private root contains the seed tree and nothing from the host. */
    m17_check(m17_read_all("/outside.txt", outside,
                           sizeof(outside) - 1u) == 0,
              "seeded root file");
    m17_check(m17_read_all("/sandbox/hello.txt", hello,
                           sizeof(hello) - 1u) == 0,
              "seeded nested file");
    m17_check(user_open("/etc/motd", UAPI_O_RDONLY, 0) == -UAPI_ENOENT,
              "host /etc is absent");
    m17_check(user_open("/bin/hello", UAPI_O_RDONLY, 0) == -UAPI_ENOENT,
              "host /bin is absent");
    m17_print("m17: private rootfs verified\n");

    /* Root replacement: only /sandbox and its children remain visible. */
    m17_check(user_chroot("/sandbox") == 0, "chroot to /sandbox");
    m17_check(m17_read_all("/hello.txt", hello, sizeof(hello) - 1u) == 0,
              "chrooted file visible");
    m17_check(m17_read_all("/sub/nested.txt", nested,
                           sizeof(nested) - 1u) == 0,
              "chrooted subtree visible");
    m17_check(m17_read_all("/../hello.txt", hello,
                           sizeof(hello) - 1u) == 0,
              "dot-dot clamps at root");
    m17_check(user_open("/outside.txt", UAPI_O_RDONLY, 0) == -UAPI_ENOENT,
              "outside file hidden");
    m17_check(user_open("/../outside.txt", UAPI_O_RDONLY, 0) ==
                  -UAPI_ENOENT,
              "dot-dot cannot escape");

    m17_check(user_mkdir("/newdir", 0755) == 0, "mkdir inside chroot");
    m17_check(user_stat("/newdir", &status) == 0 &&
                  (status.mode & UAPI_S_IFMT) == UAPI_S_IFDIR,
              "stat inside chroot");
    m17_check(user_rmdir("/newdir") == 0, "rmdir inside chroot");

    fd = user_open("/work.txt", UAPI_O_CREAT | UAPI_O_RDWR | UAPI_O_TRUNC,
                   0644);
    m17_check(fd >= 0, "create file inside chroot");
    if (fd >= 0) {
        m17_check(user_write(fd, "working", 7u) == 7, "write file");
        m17_check(user_close(fd) == 0, "close file");
    }
    m17_check(user_chmod("/work.txt", 0600) == 0, "chmod inside chroot");
    m17_check(user_stat("/work.txt", &status) == 0 &&
                  (status.mode & 07777u) == 0600u,
              "chmod visible through stat");
    m17_check(user_rename("/work.txt", "/renamed.txt") == 0,
              "rename inside chroot");
    m17_check(user_open("/work.txt", UAPI_O_RDONLY, 0) == -UAPI_ENOENT,
              "rename removed old name");
    m17_check(user_truncate("/renamed.txt", 3) == 0,
              "truncate inside chroot");
    m17_check(user_stat("/renamed.txt", &status) == 0 && status.size == 3u,
              "truncate visible through stat");
    m17_check(user_unlink("/renamed.txt") == 0, "unlink inside chroot");
    m17_check(user_stat("/renamed.txt", &status) == -UAPI_ENOENT,
              "unlink removed name");

    m17_check(user_mkdir("/mnt", 0755) == 0, "mkdir mountpoint in chroot");
    m17_check(user_mount("tmpfs", "/mnt", "tmpfs", 0) == 0,
              "mount tmpfs inside chroot");
    fd = user_open("/mnt/inner", UAPI_O_CREAT | UAPI_O_RDWR, 0644);
    m17_check(fd >= 0, "create file on chroot mount");
    if (fd >= 0) {
        m17_check(user_write(fd, "inner", 5u) == 5, "write mounted file");
        m17_check(user_close(fd) == 0, "close mounted file");
    }
    m17_check(user_umount("/mnt", 0) == 0, "umount inside chroot");
    m17_check(user_open("/mnt/inner", UAPI_O_RDONLY, 0) == -UAPI_ENOENT,
              "umount removes mounted file");
    m17_check(user_rmdir("/mnt") == 0, "rmdir mountpoint in chroot");
    m17_print("m17: rooted path operations verified\n");

    /* Moving the root down one level changes visibility again. */
    m17_check(user_chroot("/sub") == 0, "chroot to /sandbox/sub");
    m17_check(m17_read_all("/nested.txt", nested,
                           sizeof(nested) - 1u) == 0,
              "second chroot file visible");
    m17_check(user_open("/hello.txt", UAPI_O_RDONLY, 0) == -UAPI_ENOENT,
              "second chroot hides parent");
    m17_check(user_chroot("/..") == 0, "dot-dot clamps below parent");
    m17_check(m17_read_all("/nested.txt", nested,
                           sizeof(nested) - 1u) == 0,
              "clamped root still current");
    m17_check(user_open("/hello.txt", UAPI_O_RDONLY, 0) == -UAPI_ENOENT,
              "clamped root still hides parent");

    m17_check(m17_inherit_child() == 0, "fork inherits chroot");
    m17_print("m17: chroot inheritance verified\n");

    m17_check(user_container_destroy(id) == 0, "destroy main container");
    return m17_failures == 0 ? 0 : 1;
}

int user_main(long argc, char **argv)
{
    int result;

    (void)argc;
    (void)argv;
    result = m17_run();
    if (result == 0) {
        m17_print("m17: PASS\n");
    } else {
        m17_print("m17: FAIL\n");
    }
    return result;
}
