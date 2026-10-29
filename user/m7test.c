#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <app.h>
#include <userlib.h>

#define M7_PAGE_SIZE 4096u
#define M7_FILE_TEXT "hello m7 user\n"
#define M7_FILE_TEXT_LENGTH 14u

static uint8_t m7_page[M7_PAGE_SIZE];
static uint8_t m7_readback[64];
static struct uapi_dirent m7_dirents[8];

static size_t string_length(const char *text)
{
    size_t length = 0;

    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static long write_string(const char *text)
{
    return user_write(UAPI_STDOUT_FILENO, text, string_length(text));
}

static bool write_full(int fd, const void *data, size_t length)
{
    const uint8_t *bytes = data;
    size_t done = 0;

    while (done < length) {
        long result = user_write(fd, bytes + done, length - done);

        if (result <= 0) {
            return false;
        }
        done += (size_t)result;
    }
    return true;
}

static bool read_full(int fd, void *data, size_t length)
{
    uint8_t *bytes = data;
    size_t done = 0;

    while (done < length) {
        long result = user_read(fd, bytes + done, length - done);

        if (result <= 0) {
            return false;
        }
        done += (size_t)result;
    }
    return true;
}

static bool directory_contains(const char *path, const char *name)
{
    int fd = (int)user_open(path, UAPI_O_RDONLY | UAPI_O_DIRECTORY, 0);
    bool found = false;

    if (fd < 0) {
        return false;
    }
    for (;;) {
        long result = user_getdents(fd, m7_dirents, sizeof(m7_dirents));

        if (result < 0) {
            break;
        }
        if (result == 0) {
            found = false;
            break;
        }
        size_t count = (size_t)result / sizeof(struct uapi_dirent);

        for (size_t i = 0; i < count; i++) {
            if (m7_dirents[i].name_len == string_length(name) &&
                string_length(m7_dirents[i].name) ==
                    m7_dirents[i].name_len &&
                string_length(name) == m7_dirents[i].name_len) {
                bool equal = true;

                for (uint32_t j = 0; j < m7_dirents[i].name_len; j++) {
                    if (m7_dirents[i].name[j] != name[j]) {
                        equal = false;
                        break;
                    }
                }
                if (equal) {
                    found = true;
                    break;
                }
            }
        }
        if (found) {
            break;
        }
    }
    (void)user_close(fd);
    return found;
}

static int test_file_io(void)
{
    struct uapi_stat status;
    int fd = (int)user_open("/user-dir/file",
                            UAPI_O_CREAT | UAPI_O_RDWR | UAPI_O_TRUNC,
                            0644);
    if (fd < 0) {
        return 20;
    }
    if (!write_full(fd, M7_FILE_TEXT, M7_FILE_TEXT_LENGTH)) {
        return 21;
    }
    if (user_lseek(fd, 0, UAPI_SEEK_SET) != 0) {
        return 22;
    }
    if (!read_full(fd, m7_readback, M7_FILE_TEXT_LENGTH) ||
        m7_readback[0] != 'h' || m7_readback[13] != '\n') {
        return 23;
    }
    if (user_ftruncate(fd, 4) != 0) {
        return 24;
    }
    if (user_fstat(fd, &status) != 0 || status.size != 4) {
        return 25;
    }
    if (user_lseek(fd, 0, UAPI_SEEK_SET) != 0 ||
        !read_full(fd, m7_readback, 4) ||
        m7_readback[0] != 'h' || m7_readback[3] != 'l') {
        return 26;
    }
    if (user_lseek(fd, 0, UAPI_SEEK_SET) != 0 ||
        !write_full(fd, M7_FILE_TEXT, M7_FILE_TEXT_LENGTH)) {
        return 27;
    }
    if (user_fsync(fd) != 0) {
        return 28;
    }
    if (user_close(fd) != 0) {
        return 29;
    }
    if (user_stat("/user-dir/file", &status) != 0 ||
        status.size != M7_FILE_TEXT_LENGTH) {
        return 30;
    }
    if (user_truncate("/user-dir/file", 0) != 0 ||
        user_stat("/user-dir/file", &status) != 0 || status.size != 0) {
        return 31;
    }
    fd = (int)user_open("/user-dir/file", UAPI_O_RDWR, 0);
    if (fd < 0 || !write_full(fd, M7_FILE_TEXT, M7_FILE_TEXT_LENGTH) ||
        user_close(fd) != 0) {
        return 32;
    }
    if (!directory_contains("/user-dir", "file")) {
        return 33;
    }
    return 0;
}

static int test_rename_permissions(void)
{
    struct uapi_stat status;

    if (user_rename("/user-dir/file", "/user-dir/renamed") != 0) {
        return 40;
    }
    if (user_stat("/user-dir/file", &status) != -UAPI_ENOENT) {
        return 41;
    }
    if (user_stat("/user-dir/renamed", &status) != 0 ||
        status.size != M7_FILE_TEXT_LENGTH) {
        return 42;
    }
    if (user_chmod("/user-dir/renamed", 0600) != 0 ||
        user_stat("/user-dir/renamed", &status) != 0 ||
        (status.mode & 0777) != 0600) {
        return 43;
    }
    if (user_rename("/user-dir/missing", "/user-dir/other") !=
        -UAPI_ENOENT) {
        return 44;
    }
    return 0;
}

static int test_mmap(void)
{
    int fd = (int)user_open("/user-dir/renamed", UAPI_O_RDWR, 0);
    uint8_t *mapping;
    uint8_t byte;

    if (fd < 0) {
        return 50;
    }
    for (size_t i = 0; i < sizeof(m7_page); i++) {
        m7_page[i] = (uint8_t)(i * 7u + 3u);
    }
    if (user_lseek(fd, 0, UAPI_SEEK_SET) != 0 ||
        !write_full(fd, m7_page, sizeof(m7_page)) || user_fsync(fd) != 0) {
        return 51;
    }
    mapping = user_mmap(NULL, M7_PAGE_SIZE, UAPI_PROT_READ | UAPI_PROT_WRITE,
                        UAPI_MAP_SHARED, fd, 0);
    if (mapping == UAPI_MAP_FAILED) {
        return 52;
    }
    if (mapping[0] != m7_page[0] ||
        mapping[M7_PAGE_SIZE - 1u] != m7_page[M7_PAGE_SIZE - 1u]) {
        return 53;
    }
    mapping[0] = 0x77;
    mapping[M7_PAGE_SIZE - 1u] = 0x88;
    if (user_munmap(mapping, M7_PAGE_SIZE) != 0) {
        return 54;
    }
    if (user_fsync(fd) != 0 || user_lseek(fd, 0, UAPI_SEEK_SET) != 0 ||
        !read_full(fd, &byte, 1) || byte != 0x77) {
        return 55;
    }
    if (user_lseek(fd, M7_PAGE_SIZE - 1u, UAPI_SEEK_SET) !=
            M7_PAGE_SIZE - 1 ||
        !read_full(fd, &byte, 1) || byte != 0x88) {
        return 56;
    }
    if (user_close(fd) != 0) {
        return 57;
    }
    return 0;
}

static int test_mount(void)
{
    struct uapi_stat status;
    int fd;

    if (user_mkdir("/user-mnt", 0755) != 0) {
        return 60;
    }
    if (user_mount("tmpfs", "/user-mnt", "tmpfs", 0) != 0) {
        return 61;
    }
    fd = (int)user_open("/user-mnt/file",
                        UAPI_O_CREAT | UAPI_O_RDWR | UAPI_O_TRUNC, 0644);
    if (fd < 0 || !write_full(fd, "mounted", 7) || user_close(fd) != 0) {
        return 62;
    }
    if (user_stat("/user-mnt/file", &status) != 0 || status.size != 7) {
        return 63;
    }
    if (user_umount("/user-mnt", 0) != 0) {
        return 64;
    }
    if (user_stat("/user-mnt/file", &status) != -UAPI_ENOENT) {
        return 65;
    }
    if (user_umount("/user-mnt", 0) != -UAPI_EBUSY) {
        return 66;
    }
    return 0;
}

int user_main(long argc, char **argv)
{
    (void)argc;
    (void)argv;

    if (write_string("m7test: starting ring-3 VFS checks\n") < 0) {
        return 10;
    }
    if (user_mkdir("/user-dir", 0755) != 0) {
        return 11;
    }
    int result = test_file_io();

    if (result == 0) {
        result = test_rename_permissions();
    }
    if (result == 0) {
        result = test_mmap();
    }
    if (result == 0) {
        result = test_mount();
    }
    if (result == 0) {
        if (user_unlink("/user-dir/renamed") != 0) {
            result = 70;
        } else if (user_rmdir("/user-dir") != 0) {
            result = 71;
        } else if (user_rmdir("/user-mnt") != 0) {
            result = 72;
        }
    }
    if (result == 0) {
        if (user_open("/missing", UAPI_O_RDONLY, 0) != -UAPI_ENOENT) {
            result = 73;
        } else if (user_rmdir("/missing") != -UAPI_ENOENT) {
            result = 74;
        }
    }
    if (result != 0) {
        return result;
    }
    if (write_string("m7test: ring 3 VFS checks passed\n") < 0) {
        return 75;
    }
    return 0;
}
