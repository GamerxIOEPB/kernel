#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <app.h>
#include <userlib.h>

#define M6_PAGE_SIZE 4096u
#define M6_COW_MAGIC 0x1122334455667788ull
#define M6_FORK_FILL 0xA5u
#define M6_CHILD_FILL 0x5Au
#define M6_COW_AREA_SIZE 8192u

static volatile uint64_t cow_marker = M6_COW_MAGIC;
static volatile uint8_t cow_area[M6_COW_AREA_SIZE];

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

static void fill_bytes(uint8_t *buffer, size_t length, uint8_t value)
{
    for (size_t i = 0; i < length; i++) {
        buffer[i] = value;
    }
}

static int test_mmap(void)
{
    const size_t length = 3u * M6_PAGE_SIZE;
    uint8_t *region = user_mmap(NULL, length, UAPI_PROT_READ | UAPI_PROT_WRITE,
                                UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS, -1, 0);

    if (region == UAPI_MAP_FAILED) {
        return 20;
    }
    if (((uintptr_t)region & (M6_PAGE_SIZE - 1u)) != 0) {
        return 21;
    }

    for (size_t page = 0; page < 3; page++) {
        region[page * M6_PAGE_SIZE] = (uint8_t)(0x30u + page);
        region[(page + 1u) * M6_PAGE_SIZE - 1u] =
            (uint8_t)(0x40u + page);
    }
    for (size_t page = 0; page < 3; page++) {
        if (region[page * M6_PAGE_SIZE] != (uint8_t)(0x30u + page) ||
            region[(page + 1u) * M6_PAGE_SIZE - 1u] !=
                (uint8_t)(0x40u + page)) {
            return 22;
        }
    }

    if (user_mprotect(region, M6_PAGE_SIZE, UAPI_PROT_READ) != 0) {
        return 23;
    }
    if (user_mprotect(region, M6_PAGE_SIZE,
                      UAPI_PROT_READ | UAPI_PROT_WRITE) != 0) {
        return 24;
    }
    if (user_munmap(region + M6_PAGE_SIZE, M6_PAGE_SIZE) != 0) {
        return 25;
    }
    if (user_munmap(region, M6_PAGE_SIZE) != 0) {
        return 26;
    }
    if (user_munmap(region + 2u * M6_PAGE_SIZE, M6_PAGE_SIZE) != 0) {
        return 27;
    }

    if (user_mmap(NULL, M6_PAGE_SIZE,
                  UAPI_PROT_WRITE | UAPI_PROT_EXEC,
                  UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS, -1, 0) !=
        UAPI_MAP_FAILED) {
        return 28;
    }
    return 0;
}

static int test_demand(void)
{
    const size_t pages = 32;
    uint8_t *region = user_mmap(NULL, pages * M6_PAGE_SIZE,
                                UAPI_PROT_READ | UAPI_PROT_WRITE,
                                UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS, -1, 0);

    if (region == UAPI_MAP_FAILED) {
        return 30;
    }
    for (size_t page = 0; page < pages; page++) {
        region[page * M6_PAGE_SIZE] = (uint8_t)page;
        region[page * M6_PAGE_SIZE + M6_PAGE_SIZE - 1u] =
            (uint8_t)(0xFFu - page);
    }
    for (size_t page = 0; page < pages; page++) {
        if (region[page * M6_PAGE_SIZE] != (uint8_t)page ||
            region[page * M6_PAGE_SIZE + M6_PAGE_SIZE - 1u] !=
                (uint8_t)(0xFFu - page)) {
            return 31;
        }
    }
    if (user_munmap(region, pages * M6_PAGE_SIZE) != 0) {
        return 32;
    }
    return 0;
}

static int test_file_mapping(void)
{
    uint8_t buffer[512];
    uint8_t readback[64];
    int fd = (int)user_memfd_create("m6file", 2u * M6_PAGE_SIZE);

    if (fd < 0) {
        return 40;
    }
    fill_bytes(buffer, sizeof(buffer), 0x11);
    if (user_write(fd, buffer, sizeof(buffer)) != (long)sizeof(buffer)) {
        return 41;
    }
    if (user_lseek(fd, 0, UAPI_SEEK_SET) != 0) {
        return 42;
    }
    if (user_read(fd, readback, sizeof(readback)) !=
        (long)sizeof(readback)) {
        return 43;
    }
    for (size_t i = 0; i < sizeof(readback); i++) {
        if (readback[i] != 0x11) {
            return 44;
        }
    }

    if (user_lseek(fd, 0, UAPI_SEEK_SET) != 0) {
        return 45;
    }
    uint8_t *shared = user_mmap(NULL, M6_PAGE_SIZE,
                                UAPI_PROT_READ | UAPI_PROT_WRITE,
                                UAPI_MAP_SHARED, fd, 0);

    if (shared == UAPI_MAP_FAILED) {
        return 46;
    }
    if (shared[0] != 0x11 || shared[M6_PAGE_SIZE - 1u] != 0) {
        return 47;
    }
    shared[0] = 0x22;
    if (user_munmap(shared, M6_PAGE_SIZE) != 0) {
        return 48;
    }
    if (user_lseek(fd, 0, UAPI_SEEK_SET) != 0) {
        return 49;
    }
    if (user_read(fd, readback, 1) != 1 || readback[0] != 0x22) {
        return 50;
    }

    if (user_lseek(fd, 0, UAPI_SEEK_SET) != 0) {
        return 51;
    }
    uint8_t *private = user_mmap(NULL, M6_PAGE_SIZE,
                                 UAPI_PROT_READ | UAPI_PROT_WRITE,
                                 UAPI_MAP_PRIVATE, fd, 0);

    if (private == UAPI_MAP_FAILED) {
        return 52;
    }
    if (private[0] != 0x22) {
        return 53;
    }
    private[0] = 0x33;
    if (user_munmap(private, M6_PAGE_SIZE) != 0) {
        return 54;
    }
    if (user_lseek(fd, 0, UAPI_SEEK_SET) != 0) {
        return 55;
    }
    if (user_read(fd, readback, 1) != 1 || readback[0] != 0x22) {
        return 56;
    }
    if (user_close(fd) != 0) {
        return 57;
    }
    return 0;
}

static int test_fork_cow(void)
{
    long parent_pid = user_getpid();
    int status = -1;
    long pid;

    cow_marker = M6_COW_MAGIC;
    for (size_t i = 0; i < M6_COW_AREA_SIZE; i++) {
        cow_area[i] = M6_FORK_FILL;
    }

    pid = user_fork();
    if (pid < 0) {
        return 60;
    }
    if (pid == 0) {
        (void)write_string("m6test: child enter\n");
        if (user_getpid() == parent_pid) {
            user_exit(61);
        }
        (void)write_string("m6test: child pid ok\n");
        if (cow_marker != M6_COW_MAGIC) {
            user_exit(62);
        }
        cow_marker = 0xDEADBEEFCAFEF00Dull;
        if (cow_marker != 0xDEADBEEFCAFEF00Dull) {
            user_exit(63);
        }
        (void)write_string("m6test: child marker ok\n");
        for (size_t i = 0; i < M6_COW_AREA_SIZE; i++) {
            if (cow_area[i] != M6_FORK_FILL) {
                user_exit(64);
            }
        }
        (void)write_string("m6test: child read ok\n");
        for (size_t i = 0; i < M6_COW_AREA_SIZE; i++) {
            cow_area[i] = M6_CHILD_FILL;
        }
        (void)write_string("m6test: child write ok\n");
        for (size_t i = 0; i < M6_COW_AREA_SIZE; i++) {
            if (cow_area[i] != M6_CHILD_FILL) {
                user_exit(65);
            }
        }
        (void)write_string("m6test: child exit\n");
        user_exit(0);
    }

    (void)write_string("m6test: parent wait\n");
    if (user_waitpid(pid, &status, 0) != pid) {
        return 66;
    }
    (void)write_string("m6test: parent wait done\n");
    if (status != 0) {
        return 67;
    }
    if (cow_marker != M6_COW_MAGIC) {
        return 68;
    }
    for (size_t i = 0; i < M6_COW_AREA_SIZE; i++) {
        if (cow_area[i] != M6_FORK_FILL) {
            return 69;
        }
    }
    if (user_waitpid(pid, &status, 0) != -UAPI_ECHILD) {
        return 70;
    }
    return 0;
}

static int test_fork_shared_file(void)
{
    uint8_t buffer[512];
    uint8_t byte = 0;
    int status = -1;
    int fd = (int)user_memfd_create("m6shared", M6_PAGE_SIZE);
    long pid;

    if (fd < 0) {
        return 80;
    }
    fill_bytes(buffer, sizeof(buffer), 0x11);
    if (user_write(fd, buffer, sizeof(buffer)) != (long)sizeof(buffer)) {
        return 81;
    }
    if (user_lseek(fd, 0, UAPI_SEEK_SET) != 0) {
        return 82;
    }
    uint8_t *shared = user_mmap(NULL, M6_PAGE_SIZE,
                                UAPI_PROT_READ | UAPI_PROT_WRITE,
                                UAPI_MAP_SHARED, fd, 0);

    if (shared == UAPI_MAP_FAILED) {
        return 83;
    }
    if (shared[0] != 0x11) {
        return 84;
    }

    pid = user_fork();
    if (pid < 0) {
        return 85;
    }
    if (pid == 0) {
        if (shared[0] != 0x11) {
            user_exit(86);
        }
        shared[0] = 0x22;
        user_exit(0);
    }

    if (user_waitpid(pid, &status, 0) != pid) {
        return 87;
    }
    if (status != 0) {
        return 88;
    }
    if (shared[0] != 0x22) {
        return 89;
    }
    if (user_munmap(shared, M6_PAGE_SIZE) != 0) {
        return 90;
    }
    if (user_lseek(fd, 0, UAPI_SEEK_SET) != 0) {
        return 91;
    }
    if (user_read(fd, &byte, 1) != 1 || byte != 0x22) {
        return 92;
    }
    if (user_close(fd) != 0) {
        return 93;
    }
    return 0;
}

int user_main(long argc, char **argv)
{
    int status;

    if (argc != 1 || argv == NULL || argv[0] == NULL) {
        return 1;
    }
    if (user_getpid() <= 1) {
        return 2;
    }
    if (write_string("m6test: ring 3 VM checks starting\n") < 0) {
        return 3;
    }

    status = test_mmap();
    if (status != 0) {
        return status;
    }
    status = test_demand();
    if (status != 0) {
        return status;
    }
    status = test_file_mapping();
    if (status != 0) {
        return status;
    }
    status = test_fork_cow();
    if (status != 0) {
        return status;
    }
    status = test_fork_shared_file();
    if (status != 0) {
        return status;
    }

    if (write_string("m6test: all ring 3 VM checks passed\n") < 0) {
        return 4;
    }
    return 0;
}
