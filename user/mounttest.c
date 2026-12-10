#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <app.h>
#include <userlib.h>

/*
 * M50 mount probe.
 *
 * The kernel runs this image as /bin/mounttest with argv[0] naming the
 * scenario. Every scenario mounts a fresh tmpfs at /m50-run so its files,
 * dentries, and inodes disappear when the tmpfs is unmounted. A scenario
 * returns zero only when every check passed.
 */

#define M50_NAME_MAX UAPI_NAME_MAX
#define M50_MAX_LIST 24
#define M50_IO_BUFFER 128
#define M50_DIRENT_BATCH 8
#define M50_MAX_BINDS 40

static char m50_buffer[M50_IO_BUFFER];
static char m50_options[512];
static char m50_names[M50_MAX_LIST][M50_NAME_MAX];
static struct uapi_dirent m50_dents[M50_DIRENT_BATCH];
static int m50_failures;

static size_t m50_strlen(const char *text)
{
    size_t length = 0;

    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static bool m50_streq(const char *left, const char *right)
{
    if (left == NULL || right == NULL) {
        return false;
    }
    while (*left != '\0' && *left == *right) {
        left++;
        right++;
    }
    return *left == *right;
}

static void m50_print(const char *text)
{
    (void)user_write(1, text, m50_strlen(text));
}

static void m50_print_uint(unsigned value)
{
    char digits[16];
    unsigned count = 0;

    if (value == 0u) {
        m50_print("0");
        return;
    }
    while (value != 0u && count < sizeof(digits)) {
        digits[count++] = (char)('0' + (value % 10u));
        value /= 10u;
    }
    while (count > 0u) {
        count--;
        (void)user_write(1, &digits[count], 1u);
    }
}

static void m50_print_long(long value)
{
    if (value < 0) {
        m50_print("-");
        m50_print_uint((unsigned)(-value));
    } else {
        m50_print_uint((unsigned)value);
    }
}

static void m50_check(bool condition, const char *name)
{
    if (!condition) {
        m50_print("m50: FAIL ");
        m50_print(name);
        m50_print("\n");
        m50_failures++;
    }
}

static void m50_copy(char *destination, size_t size, const char *source)
{
    size_t length = m50_strlen(source);

    if (size == 0u) {
        return;
    }
    if (length >= size) {
        length = size - 1u;
    }
    for (size_t i = 0; i < length; i++) {
        destination[i] = source[i];
    }
    destination[length] = '\0';
}

static void m50_append(char *destination, size_t size, const char *source)
{
    size_t used = m50_strlen(destination);

    if (used >= size) {
        return;
    }
    m50_copy(destination + used, size - used, source);
}

static bool m50_mkdir(const char *path)
{
    long status = user_mkdir(path, 0755);

    return status == 0 || status == -UAPI_EEXIST;
}

static bool m50_create_file(const char *path, const char *content)
{
    long fd = user_open(path, UAPI_O_CREAT | UAPI_O_TRUNC | UAPI_O_WRONLY,
                        0644);
    size_t length = m50_strlen(content);
    long written;

    if (fd < 0) {
        return false;
    }
    written = length == 0u ? 0 : user_write((int)fd, content, length);
    (void)user_close((int)fd);
    return written == (long)length;
}

static bool m50_update_file(const char *path, const char *content)
{
    return m50_create_file(path, content);
}

static long m50_read_file(const char *path, char *buffer, size_t size)
{
    long fd;
    long total = 0;

    if (buffer == NULL || size == 0u) {
        return -UAPI_EINVAL;
    }
    fd = user_open(path, UAPI_O_RDONLY, 0);
    if (fd < 0) {
        return fd;
    }
    while ((size_t)total + 1u < size) {
        long result = user_read((int)fd, buffer + total,
                                size - (size_t)total - 1u);

        if (result < 0) {
            (void)user_close((int)fd);
            return result;
        }
        if (result == 0) {
            break;
        }
        total += result;
    }
    buffer[total] = '\0';
    (void)user_close((int)fd);
    return total;
}

static bool m50_expect_content(const char *path, const char *expected,
                               const char *name)
{
    long length = m50_read_file(path, m50_buffer, sizeof(m50_buffer));

    m50_check(length >= 0 && m50_streq(m50_buffer, expected), name);
    return length >= 0 && m50_streq(m50_buffer, expected);
}

static bool m50_path_exists(const char *path)
{
    struct uapi_stat status;

    return user_stat(path, &status) == 0;
}

static void m50_umount_quiet(const char *path)
{
    (void)user_umount(path, 0);
}

static int m50_mount_tmpfs_at(const char *path)
{
    if (!m50_mkdir(path)) {
        return -1;
    }
    return user_mount("tmpfs", path, "tmpfs", 0) == 0 ? 0 : -1;
}

static int m50_start_tmpfs(void)
{
    m50_umount_quiet("/m50-run");
    if (!m50_mkdir("/m50-run")) {
        m50_check(false, "mkdir /m50-run");
        return -1;
    }
    if (user_mount("tmpfs", "/m50-run", "tmpfs", 0) != 0) {
        m50_check(false, "mount tmpfs /m50-run");
        return -1;
    }
    return 0;
}

static void m50_stop_tmpfs(void)
{
    m50_check(user_umount("/m50-run", 0) == 0, "umount tmpfs /m50-run");
}

static int m50_list_dir(const char *path)
{
    long fd;
    int count = 0;

    fd = user_open(path, UAPI_O_RDONLY | UAPI_O_DIRECTORY, 0);
    if (fd < 0) {
        return (int)fd;
    }
    for (;;) {
        long result = user_getdents((int)fd, m50_dents, sizeof(m50_dents));

        if (result < 0) {
            (void)user_close((int)fd);
            return (int)result;
        }
        if (result == 0) {
            break;
        }
        long entries = result / (long)sizeof(struct uapi_dirent);

        for (long i = 0; i < entries; i++) {
            const char *name = m50_dents[i].name;

            if (m50_streq(name, ".") || m50_streq(name, "..")) {
                continue;
            }
            if (count >= M50_MAX_LIST) {
                (void)user_close((int)fd);
                return -1;
            }
            m50_copy(m50_names[count], M50_NAME_MAX, name);
            count++;
        }
    }
    (void)user_close((int)fd);
    return count;
}

static bool m50_list_has(int count, const char *name)
{
    for (int i = 0; i < count; i++) {
        if (m50_streq(m50_names[i], name)) {
            return true;
        }
    }
    return false;
}

static void m50_index_path(char *path, size_t size, const char *base,
                           unsigned index)
{
    char digits[8];
    unsigned count = 0;

    m50_copy(path, size, base);
    if (index == 0u) {
        digits[count++] = '0';
    } else {
        while (index != 0u && count < sizeof(digits)) {
            digits[count++] = (char)('0' + (index % 10u));
            index /= 10u;
        }
    }
    while (count > 0u) {
        char text[2];

        count--;
        text[0] = digits[count];
        text[1] = '\0';
        m50_append(path, size, text);
    }
}

static int m50_test_bind_dir(void)
{
    struct uapi_stat source_status;
    struct uapi_stat target_status;
    long fd;
    unsigned mounted = 0u;
    long last_error = 0;
    char target[64];

    if (m50_start_tmpfs() != 0) {
        return 1;
    }
    m50_check(m50_mkdir("/m50-run/src"), "bind dir mkdir src");
    m50_check(m50_mkdir("/m50-run/dst"), "bind dir mkdir dst");
    m50_check(m50_create_file("/m50-run/src/file", "alpha"),
              "bind dir create source");

    m50_check(user_mount("/m50-run/src", "/m50-run/dst", NULL,
                         UAPI_MS_BIND) == 0,
              "bind dir mount");
    m50_check(m50_expect_content("/m50-run/dst/file", "alpha",
                                 "bind dir read source"),
              "bind dir read");
    m50_check(user_stat("/m50-run/src", &source_status) == 0 &&
                  user_stat("/m50-run/dst", &target_status) == 0 &&
                  source_status.ino == target_status.ino,
              "bind dir inode identity");

    m50_check(m50_update_file("/m50-run/src/file", "beta"),
              "bind dir update source");
    m50_check(m50_expect_content("/m50-run/dst/file", "beta",
                                 "bind dir reflects change"),
              "bind dir reflects");

    fd = user_open("/m50-run/dst/file", UAPI_O_RDONLY, 0);
    m50_check(fd >= 0, "bind dir open before unmount");
    m50_check(user_umount("/m50-run/dst", 0) == 0,
              "bind dir unmount with open file");
    if (fd >= 0) {
        long result = user_read((int)fd, m50_buffer, sizeof(m50_buffer));

        m50_check(result == 4 &&
                      m50_buffer[0] == 'b' && m50_buffer[1] == 'e' &&
                      m50_buffer[2] == 't' && m50_buffer[3] == 'a',
                  "bind dir open file survives unbind");
        (void)user_close((int)fd);
    }
    m50_check(user_open("/m50-run/dst/file", UAPI_O_RDONLY, 0) ==
                  -UAPI_ENOENT,
              "bind dir target restored");
    m50_check(m50_expect_content("/m50-run/src/file", "beta",
                                 "bind dir source intact"),
              "bind dir source intact");

    m50_check(user_mount("/m50-run/src", "/m50-run/dst", NULL,
                         UAPI_MS_BIND | UAPI_MS_RDONLY) == 0,
              "bind dir read-only mount");
    m50_check(user_open("/m50-run/dst/file", UAPI_O_WRONLY, 0) ==
                  -UAPI_EROFS,
              "bind dir read-only open");
    m50_check(user_unlink("/m50-run/dst/file") == -UAPI_EROFS,
              "bind dir read-only unlink");
    m50_check(user_mkdir("/m50-run/dst/new", 0755) == -UAPI_EROFS,
              "bind dir read-only mkdir");
    m50_check(user_umount("/m50-run/dst", 0) == 0,
              "bind dir read-only unmount");

    m50_check(m50_mkdir("/m50-run/rsrc"), "recursive bind mkdir source");
    m50_check(m50_mkdir("/m50-run/rsrc/nested"),
              "recursive bind mkdir nested");
    m50_check(m50_mkdir("/m50-run/rdst"), "recursive bind mkdir target");
    m50_check(m50_create_file("/m50-run/rsrc/top", "top"),
              "recursive bind create top");
    m50_check(m50_mount_tmpfs_at("/m50-run/rsrc/nested") == 0,
              "recursive bind mount nested tmpfs");
    m50_check(m50_create_file("/m50-run/rsrc/nested/mark", "mark"),
              "recursive bind create nested mark");
    m50_check(user_mount("/m50-run/rsrc", "/m50-run/rdst", NULL,
                         UAPI_MS_BIND | UAPI_MS_REC) == 0,
              "recursive bind mount");
    m50_check(m50_expect_content("/m50-run/rdst/top", "top",
                                 "recursive bind top"),
              "recursive bind top copy");
    m50_check(m50_expect_content("/m50-run/rdst/nested/mark", "mark",
                                 "recursive bind nested"),
              "recursive bind nested copy");
    m50_check(user_umount("/m50-run/rdst", 0) == 0,
              "recursive bind unmount view");
    m50_check(user_umount("/m50-run/rsrc/nested", 0) == 0,
              "recursive bind unmount source nested");

    m50_check(m50_mkdir("/m50-run/lim"), "exhaustion mkdir root");
    for (unsigned i = 0; i < M50_MAX_BINDS; i++) {
        m50_index_path(target, sizeof(target), "/m50-run/lim/t", i);
        if (!m50_mkdir(target)) {
            last_error = -UAPI_ENOSPC;
            break;
        }
        last_error = user_mount("/m50-run/src", target, NULL, UAPI_MS_BIND);
        if (last_error != 0) {
            break;
        }
        mounted++;
    }
    m50_check(mounted >= 8u && last_error == -UAPI_ENOSPC,
              "32-mount exhaustion");
    for (unsigned i = mounted; i > 0u; i--) {
        m50_index_path(target, sizeof(target), "/m50-run/lim/t", i - 1u);
        (void)user_umount(target, 0);
    }
    m50_stop_tmpfs();

    if (m50_failures == 0) {
        m50_print("m50: bind-dir ok recursive=1 readonly=1 exhaustion=");
        m50_print_uint(mounted);
        m50_print("\n");
    }
    return m50_failures == 0 ? 0 : 1;
}

static int m50_test_bind_file(void)
{
    struct uapi_stat source_status;
    struct uapi_stat target_status;
    long fd;
    char data[8];

    if (m50_start_tmpfs() != 0) {
        return 1;
    }
    m50_check(m50_create_file("/m50-run/src", "alpha"),
              "bind file create source");
    m50_check(m50_create_file("/m50-run/dst", "target"),
              "bind file create target");
    m50_check(m50_create_file("/m50-run/ro", "readonly"),
              "bind file create readonly target");

    m50_check(user_mount("/m50-run/src", "/m50-run/dst", NULL,
                         UAPI_MS_BIND) == 0,
              "bind file mount");
    m50_check(user_stat("/m50-run/src", &source_status) == 0 &&
                  user_stat("/m50-run/dst", &target_status) == 0 &&
                  source_status.ino == target_status.ino &&
                  source_status.size == target_status.size,
              "bind file inode identity");
    m50_check(m50_expect_content("/m50-run/dst", "alpha",
                                 "bind file read source"),
              "bind file read");

    fd = user_open("/m50-run/dst", UAPI_O_RDONLY, 0);
    m50_check(fd >= 0, "bind file open before unmount");
    m50_check(user_umount("/m50-run/dst", 0) == 0,
              "bind file unmount with open file");
    if (fd >= 0) {
        long result = user_read((int)fd, data, sizeof(data));

        m50_check(result == 5 && m50_streq(data, "alpha"),
                  "bind file open file survives unbind");
        (void)user_close((int)fd);
    }
    m50_check(m50_expect_content("/m50-run/dst", "target",
                                 "bind file target restored"),
              "bind file target restored");

    m50_check(user_mount("/m50-run/src", "/m50-run/dst", NULL,
                         UAPI_MS_BIND) == 0,
              "bind file remount");
    m50_check(m50_update_file("/m50-run/dst", "omega"),
              "bind file write through target");
    m50_check(m50_expect_content("/m50-run/src", "omega",
                                 "bind file write reaches source"),
              "bind file identity write");
    m50_check(user_umount("/m50-run/dst", 0) == 0,
              "bind file unmount");

    m50_check(user_mount("/m50-run/src", "/m50-run/ro", NULL,
                         UAPI_MS_BIND | UAPI_MS_RDONLY) == 0,
              "bind file read-only mount");
    m50_check(m50_expect_content("/m50-run/ro", "omega",
                                 "bind file read-only read"),
              "bind file read-only read");
    m50_check(user_open("/m50-run/ro", UAPI_O_WRONLY, 0) == -UAPI_EROFS,
              "bind file read-only open");
    m50_check(user_truncate("/m50-run/ro", 0) == -UAPI_EROFS,
              "bind file read-only truncate");
    m50_check(user_chmod("/m50-run/ro", 0600) == -UAPI_EROFS,
              "bind file read-only chmod");
    m50_check(user_umount("/m50-run/ro", 0) == 0,
              "bind file read-only unmount");
    m50_stop_tmpfs();

    if (m50_failures == 0) {
        m50_print("m50: bind-file ok identity=1 readonly=1 "
                  "unbind=open-safe\n");
    }
    return m50_failures == 0 ? 0 : 1;
}

static void m50_send(int queue, long type, const char *text)
{
    struct uapi_msgbuf message;
    size_t length = m50_strlen(text);

    for (size_t i = 0; i < sizeof(message); i++) {
        ((uint8_t *)&message)[i] = 0;
    }
    message.mtype = type;
    for (size_t i = 0; i < length; i++) {
        message.mtext[i] = text[i];
    }
    (void)user_msgsnd(queue, &message, length, 0);
}

static void m50_receive(int queue, long type)
{
    struct uapi_msgbuf message;

    for (size_t i = 0; i < sizeof(message); i++) {
        ((uint8_t *)&message)[i] = 0;
    }
    (void)user_msgrcv(queue, &message, sizeof(message.mtext), type, 0);
}

static void m50_child_bind_ns(int queue)
{
    if (user_unshare(UAPI_CLONE_NEWNS) != 0) {
        m50_check(false, "bind ns child unshare");
    } else {
        m50_check(m50_expect_content("/m50-run/dst/file", "ns-data",
                                     "bind ns child inherited"),
                  "bind ns child inherited");
        m50_check(user_umount("/m50-run/dst", 0) == 0,
                  "bind ns child unmount inherited");
        m50_check(user_open("/m50-run/dst/file", UAPI_O_RDONLY, 0) ==
                      -UAPI_ENOENT,
                  "bind ns child unmount visible");
        m50_check(user_mount("/m50-run/src", "/m50-run/dst", NULL,
                             UAPI_MS_BIND) == 0,
                  "bind ns child mount");
        m50_check(m50_expect_content("/m50-run/dst/file", "ns-data",
                                     "bind ns child read"),
                  "bind ns child read");
        m50_send(queue, 1, "bound");
        m50_receive(queue, 2);
        m50_check(m50_expect_content("/m50-run/dst/file", "ns-data",
                                     "bind ns child source refs"),
                  "bind ns child source refs");
        /*
         * Leave the child's remount for namespace teardown. It is private
         * to this namespace, and exiting with it mounted keeps the global
         * mount/umount syscall counters balanced.
         */
    }
    user_exit(m50_failures == 0 ? 0 : 1);
}

static int m50_test_bind_ns(void)
{
    int queue;
    long child;
    int status = -1;

    if (m50_start_tmpfs() != 0) {
        return 1;
    }
    m50_check(m50_mkdir("/m50-run/src"), "bind ns mkdir source");
    m50_check(m50_mkdir("/m50-run/dst"), "bind ns mkdir target");
    m50_check(m50_create_file("/m50-run/src/file", "ns-data"),
              "bind ns create source");

    queue = (int)user_msgget(UAPI_IPC_PRIVATE, UAPI_IPC_CREAT | 0600);
    m50_check(queue >= 0, "bind ns queue");
    m50_check(user_mount("/m50-run/src", "/m50-run/dst", NULL,
                         UAPI_MS_BIND) == 0,
              "bind ns parent mount");
    child = user_fork();
    if (child == 0) {
        m50_child_bind_ns(queue);
    }
    m50_check(child > 0, "bind ns fork");
    if (child > 0) {
        m50_receive(queue, 1);
        m50_check(m50_expect_content("/m50-run/dst/file", "ns-data",
                                     "bind ns parent still sees bind"),
                  "bind ns parent isolation");
        m50_check(user_umount("/m50-run/dst", 0) == 0,
                  "bind ns parent unmount");
        m50_send(queue, 2, "done");
        m50_check(user_waitpid(child, &status, 0) == child,
                  "bind ns wait");
        m50_check(status == 0, "bind ns child status");
    }
    if (queue >= 0) {
        (void)user_msgctl(queue, UAPI_IPC_RMID, NULL);
    }
    if (child > 0) {
        m50_check(user_open("/m50-run/dst/file", UAPI_O_RDONLY, 0) ==
                      -UAPI_ENOENT,
                  "bind ns namespace isolation");
        m50_check(user_mount("/m50-run/src", "/m50-run/dst", NULL,
                             UAPI_MS_BIND) == 0,
                  "bind ns source refs after child");
        m50_check(m50_expect_content("/m50-run/dst/file", "ns-data",
                                     "bind ns source read after child"),
                  "bind ns source refs read");
        m50_check(user_umount("/m50-run/dst", 0) == 0,
                  "bind ns cleanup");
    }
    m50_stop_tmpfs();

    if (m50_failures == 0) {
        m50_print("m50: bind-ns ok inherited=1 isolated=1 source-refs=1\n");
    }
    return m50_failures == 0 ? 0 : 1;
}

static void m50_overlay_options(const char *lower, const char *upper,
                                const char *work)
{
    m50_copy(m50_options, sizeof(m50_options), "lowerdir=");
    m50_append(m50_options, sizeof(m50_options), lower);
    m50_append(m50_options, sizeof(m50_options), ",upperdir=");
    m50_append(m50_options, sizeof(m50_options), upper);
    m50_append(m50_options, sizeof(m50_options), ",workdir=");
    m50_append(m50_options, sizeof(m50_options), work);
}

static int m50_mount_overlay(const char *lower, const char *target)
{
    m50_overlay_options(lower, "/m50-run/up", "/m50-run/work");
    return user_mount_opts("overlay", target, "overlay", 0, m50_options) == 0
               ? 0
               : -1;
}

static int m50_test_overlay_read(void)
{
    int count;

    if (m50_start_tmpfs() != 0) {
        return 1;
    }
    m50_check(m50_mkdir("/m50-run/low1"), "overlay read mkdir low1");
    m50_check(m50_mkdir("/m50-run/low2"), "overlay read mkdir low2");
    m50_check(m50_mkdir("/m50-run/up"), "overlay read mkdir upper");
    m50_check(m50_mkdir("/m50-run/work"), "overlay read mkdir work");
    m50_check(m50_mkdir("/m50-run/mnt"), "overlay read mkdir target");
    m50_check(m50_create_file("/m50-run/low1/common", "lower1-common"),
              "overlay read low1 common");
    m50_check(m50_create_file("/m50-run/low1/only1", "one"),
              "overlay read low1 only");
    m50_check(m50_create_file("/m50-run/low1/shadow", "l1"),
              "overlay read low1 shadow");
    m50_check(m50_create_file("/m50-run/low2/common", "lower2-common"),
              "overlay read low2 common");
    m50_check(m50_create_file("/m50-run/low2/only2", "two"),
              "overlay read low2 only");
    m50_check(m50_create_file("/m50-run/low2/shadow", "l2"),
              "overlay read low2 shadow");
    m50_check(m50_create_file("/m50-run/up/common", "upper-common"),
              "overlay read upper common");
    m50_check(m50_create_file("/m50-run/up/upper", "u"),
              "overlay read upper only");

    m50_check(m50_mount_overlay("/m50-run/low1:/m50-run/low2",
                                "/m50-run/mnt") == 0,
              "overlay read mount");
    m50_check(m50_expect_content("/m50-run/mnt/common", "upper-common",
                                 "overlay read upper shadows"),
              "overlay read upper");
    m50_check(m50_expect_content("/m50-run/mnt/only1", "one",
                                 "overlay read first lower"),
              "overlay read low1");
    m50_check(m50_expect_content("/m50-run/mnt/only2", "two",
                                 "overlay read second lower"),
              "overlay read low2");
    m50_check(m50_expect_content("/m50-run/mnt/shadow", "l1",
                                 "overlay read layer order"),
              "overlay read order");
    m50_check(m50_expect_content("/m50-run/mnt/upper", "u",
                                 "overlay read upper-only"),
              "overlay read upper only");
    m50_check(m50_expect_content("/m50-run/low1/common", "lower1-common",
                                 "overlay read lower intact"),
              "overlay read lower intact");

    count = m50_list_dir("/m50-run/mnt");
    m50_check(count == 5 && m50_list_has(count, "common") &&
                  m50_list_has(count, "only1") &&
                  m50_list_has(count, "only2") &&
                  m50_list_has(count, "shadow") &&
                  m50_list_has(count, "upper"),
              "overlay read merged directory");

    m50_check(m50_mkdir("/m50-run/mnt/sub"), "overlay read mkdir merged sub");
    m50_check(user_mount("/m50-run/mnt", "/m50-run/mnt/sub", NULL,
                         UAPI_MS_BIND) == -UAPI_EINVAL,
              "overlay read bind cycle rejected");
    m50_check(user_mount_opts("overlay", "/m50-run/bad", "overlay", 0,
                              "lowerdir=/m50-run/mnt,upperdir=/m50-run/up,"
                              "workdir=/m50-run/work") == -UAPI_EINVAL,
              "overlay read self layer rejected");
    m50_check(user_mount_opts("overlay", "/m50-run/bad", "overlay", 0,
                              "lowerdir=/m50-run/low1:/m50-run/low1:"
                              "/m50-run/low1:/m50-run/low1:/m50-run/low1,"
                              "upperdir=/m50-run/up,"
                              "workdir=/m50-run/work") == -UAPI_EINVAL,
              "overlay read five layers rejected");
    m50_check(user_mount_opts("overlay", "/m50-run/bad", "overlay", 0,
                              "lowerdir=/m50-run/low1,"
                              "upperdir=/m50-run/up,workdir=/m50-run/up") ==
                  -UAPI_EINVAL,
              "overlay read same upper/work rejected");
    if (m50_mount_tmpfs_at("/m50-run/work2") == 0) {
        m50_check(user_mount_opts("overlay", "/m50-run/bad", "overlay", 0,
                                  "lowerdir=/m50-run/low1,"
                                  "upperdir=/m50-run/up,"
                                  "workdir=/m50-run/work2") == -UAPI_EINVAL,
                  "overlay read split superblock rejected");
        m50_check(user_umount("/m50-run/work2", 0) == 0,
                  "overlay read unmount work2");
    } else {
        m50_check(false, "overlay read mount work2");
    }

    m50_check(user_umount("/m50-run/mnt", 0) == 0,
              "overlay read unmount");
    m50_stop_tmpfs();

    if (m50_failures == 0) {
        m50_print("m50: overlay-read ok lowers=2 merged=5 shadows=1 "
                  "order=1\n");
        m50_print("m50: overlay-invalid ok layer-limit=1 superblock=1 "
                  "cycle=1\n");
    }
    return m50_failures == 0 ? 0 : 1;
}

static int m50_test_overlay_copyup(void)
{
    long fd;
    long written;

    if (m50_start_tmpfs() != 0) {
        return 1;
    }
    m50_check(m50_mkdir("/m50-run/low"), "overlay copyup mkdir low");
    m50_check(m50_mkdir("/m50-run/low/sub"), "overlay copyup mkdir low sub");
    m50_check(m50_mkdir("/m50-run/up"), "overlay copyup mkdir upper");
    m50_check(m50_mkdir("/m50-run/work"), "overlay copyup mkdir work");
    m50_check(m50_mkdir("/m50-run/mnt"), "overlay copyup mkdir target");
    m50_check(m50_create_file("/m50-run/low/sub/file", "lower-data"),
              "overlay copyup create lower");

    m50_check(m50_mount_overlay("/m50-run/low", "/m50-run/mnt") == 0,
              "overlay copyup mount");
    fd = user_open("/m50-run/mnt/sub/file",
                   UAPI_O_RDWR | UAPI_O_TRUNC, 0644);
    if (fd < 0) {
        m50_print("m50: copyup open status=");
        m50_print_long(fd);
        m50_print("\n");
    }
    m50_check(fd >= 0, "overlay copyup open writable");
    if (fd >= 0) {
        written = user_write((int)fd, "upper-data", 10);
        m50_check(written == 10, "overlay copyup write");
        m50_check(user_fsync((int)fd) == 0, "overlay copyup sync");
        (void)user_close((int)fd);
    }
    m50_check(m50_expect_content("/m50-run/mnt/sub/file", "upper-data",
                                 "overlay copyup merged read"),
              "overlay copyup read");
    m50_check(m50_expect_content("/m50-run/up/sub/file", "upper-data",
                                 "overlay copyup upper file"),
              "overlay copyup upper");
    m50_check(m50_path_exists("/m50-run/up/sub"),
              "overlay copyup upper parent");
    m50_check(m50_expect_content("/m50-run/low/sub/file", "lower-data",
                                 "overlay copyup lower unchanged"),
              "overlay copyup lower");

    fd = user_open("/m50-run/mnt/sub/new",
                   UAPI_O_CREAT | UAPI_O_WRONLY, 0644);
    m50_check(fd >= 0, "overlay copyup create new");
    if (fd >= 0) {
        written = user_write((int)fd, "new", 3);
        m50_check(written == 3, "overlay copyup write new");
        (void)user_close((int)fd);
    }
    m50_check(m50_expect_content("/m50-run/up/sub/new", "new",
                                 "overlay copyup new upper"),
              "overlay copyup new upper");
    m50_check(user_open("/m50-run/low/sub/new", UAPI_O_RDONLY, 0) ==
                  -UAPI_ENOENT,
              "overlay copyup new lower absent");

    m50_check(user_umount("/m50-run/mnt", 0) == 0,
              "overlay copyup unmount");
    m50_stop_tmpfs();

    if (m50_failures == 0) {
        m50_print("m50: overlay-copyup ok file=1 parents=1 lower=stable\n");
    }
    return m50_failures == 0 ? 0 : 1;
}

static int m50_test_overlay_whiteout(void)
{
    int count;

    if (m50_start_tmpfs() != 0) {
        return 1;
    }
    m50_check(m50_mkdir("/m50-run/low"), "overlay whiteout mkdir low");
    m50_check(m50_mkdir("/m50-run/low/sub"), "overlay whiteout mkdir low sub");
    m50_check(m50_mkdir("/m50-run/up"), "overlay whiteout mkdir upper");
    m50_check(m50_mkdir("/m50-run/up/sub"), "overlay whiteout mkdir up sub");
    m50_check(m50_mkdir("/m50-run/work"), "overlay whiteout mkdir work");
    m50_check(m50_mkdir("/m50-run/mnt"), "overlay whiteout mkdir target");
    m50_check(m50_create_file("/m50-run/low/keep", "keep"),
              "overlay whiteout create keep");
    m50_check(m50_create_file("/m50-run/low/hide", "hide"),
              "overlay whiteout create hide");
    m50_check(m50_create_file("/m50-run/low/sub/a", "a"),
              "overlay whiteout create a");
    m50_check(m50_create_file("/m50-run/low/sub/b", "b"),
              "overlay whiteout create b");
    m50_check(m50_create_file("/m50-run/up/visible", "u"),
              "overlay whiteout create upper");
    m50_check(m50_create_file("/m50-run/up/sub/.wh..wh..opq", ""),
              "overlay whiteout create opaque");
    m50_check(m50_create_file("/m50-run/up/sub/upper-child", "uc"),
              "overlay whiteout create upper child");

    m50_check(m50_mount_overlay("/m50-run/low", "/m50-run/mnt") == 0,
              "overlay whiteout mount");
    m50_check(m50_expect_content("/m50-run/mnt/keep", "keep",
                                 "overlay whiteout keep"),
              "overlay whiteout keep");
    m50_check(m50_expect_content("/m50-run/mnt/hide", "hide",
                                 "overlay whiteout visible before"),
              "overlay whiteout visible");
    m50_check(m50_expect_content("/m50-run/mnt/sub/upper-child", "uc",
                                 "overlay whiteout upper child"),
              "overlay whiteout upper child");
    m50_check(user_open("/m50-run/mnt/sub/a", UAPI_O_RDONLY, 0) ==
                  -UAPI_ENOENT &&
                  user_open("/m50-run/mnt/sub/b", UAPI_O_RDONLY, 0) ==
                      -UAPI_ENOENT,
              "overlay whiteout opaque hides lowers");

    m50_check(user_unlink("/m50-run/mnt/hide") == 0,
              "overlay whiteout unlink");
    m50_check(user_open("/m50-run/mnt/hide", UAPI_O_RDONLY, 0) ==
                  -UAPI_ENOENT,
              "overlay whiteout hidden");
    m50_check(m50_path_exists("/m50-run/up/.wh.hide"),
              "overlay whiteout marker");
    m50_check(m50_expect_content("/m50-run/low/hide", "hide",
                                 "overlay whiteout lower intact"),
              "overlay whiteout lower intact");
    m50_check(m50_expect_content("/m50-run/up/visible", "u",
                                 "overlay whiteout upper intact"),
              "overlay whiteout upper intact");

    count = m50_list_dir("/m50-run/mnt");
    m50_check(count == 3 && m50_list_has(count, "keep") &&
                  m50_list_has(count, "sub") &&
                  m50_list_has(count, "visible"),
              "overlay whiteout merged listing");
    count = m50_list_dir("/m50-run/mnt/sub");
    m50_check(count == 1 && m50_list_has(count, "upper-child"),
              "overlay whiteout opaque listing");

    m50_check(user_umount("/m50-run/mnt", 0) == 0,
              "overlay whiteout unmount");
    m50_stop_tmpfs();

    if (m50_failures == 0) {
        m50_print("m50: overlay-whiteout ok file=1 opaque=1 upper=stable\n");
    }
    return m50_failures == 0 ? 0 : 1;
}

int user_main(long argc, char **argv)
{
    const char *mode;

    if (argc == 0 || argv == NULL || argv[0] == NULL) {
        return 1;
    }
    mode = argv[0];
    if (m50_streq(mode, "m50-bind-dir")) {
        return m50_test_bind_dir();
    }
    if (m50_streq(mode, "m50-bind-file")) {
        return m50_test_bind_file();
    }
    if (m50_streq(mode, "m50-bind-ns")) {
        return m50_test_bind_ns();
    }
    if (m50_streq(mode, "m50-overlay-read")) {
        return m50_test_overlay_read();
    }
    if (m50_streq(mode, "m50-overlay-copyup")) {
        return m50_test_overlay_copyup();
    }
    if (m50_streq(mode, "m50-overlay-whiteout")) {
        return m50_test_overlay_whiteout();
    }
    return 2;
}
