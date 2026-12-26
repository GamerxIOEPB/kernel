#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <app.h>
#include <userlib.h>

#define M16_NS_COUNT UAPI_CONTAINER_NS_COUNT
#define M16_FILE_SIZE 4096u
#define M16_MEMORY_TOUCH_PAGES 512u
#define M16_MEMORY_SLACK_PAGES 128u
#define M16_MESSAGE_WAIT 2000000u
/*
 * Leave several timer-tick periods between arming the quota and destroying
 * the named container. Under slow instrumented TCG the two syscalls can span
 * more than one 10 ms tick; a 1 ms grace let the quota terminate the task
 * before container_destroy ran.
 */
#define M16_CPU_QUOTA_GRACE_NS 250000000ull
#define M16_IPC_KEY_MEMORY 0x4D313601
#define M16_IPC_KEY_PID 0x4D313602
#define M16_HOST_PATH_MOTD "/etc/motd"
#define M16_HOST_PATH_HELLO "/bin/hello"
#define M16_ESCAPE_PATH "/m16-escape"
#define M16_ESCAPE_FILE "/m16-root-file"
#define M16_MOUNT_PATH "/m16mnt"
#define M16_MOUNT_FILE M16_MOUNT_PATH "/file"

/* Keep a writable data segment so the user linker emits its RW PT_LOAD. */
static volatile uint32_t m16_data_anchor;
static uint8_t m16_file_buffer[M16_FILE_SIZE];

static size_t m16_strlen(const char *text)
{
    size_t length = 0;

    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static bool m16_streq(const char *first, const char *second)
{
    size_t index = 0;

    while (first[index] != '\0' && second[index] != '\0') {
        if (first[index] != second[index]) {
            return false;
        }
        index++;
    }
    return first[index] == second[index];
}

static void m16_print(const char *text)
{
    (void)user_write(1, text, m16_strlen(text));
}

static long m16_write_file(const char *path, const void *data, size_t length)
{
    long fd = user_open(path, UAPI_O_CREAT | UAPI_O_RDWR | UAPI_O_TRUNC,
                        0644);
    long written;

    if (fd < 0) {
        return fd;
    }
    written = user_write(fd, data, length);
    if (user_close(fd) != 0) {
        return -1;
    }
    return written == (long)length ? 0 : -1;
}

static int m16_wait_message(int qid, int64_t type)
{
    struct uapi_msgbuf message;

    for (uint32_t i = 0; i < M16_MESSAGE_WAIT; i++) {
        long result = user_msgrcv(qid, &message, sizeof(message.mtext),
                                  type, 0);

        if (result >= 0) {
            return 0;
        }
        if (result != -UAPI_ENOMSG) {
            return 1;
        }
        user_yield();
    }
    return 1;
}

static int m16_send_message(int qid, int64_t type, const char *text)
{
    struct uapi_msgbuf message;
    size_t length = m16_strlen(text) + 1u;

    message.mtype = type;
    for (size_t i = 0; i < sizeof(message.mtext); i++) {
        message.mtext[i] = '\0';
    }
    for (size_t i = 0; i < length; i++) {
        message.mtext[i] = text[i];
    }
    return user_msgsnd(qid, &message, length, 0) == 0 ? 0 : 1;
}

static int m16_io_limit_test(uint32_t id)
{
    struct uapi_container_info info;
    struct uapi_container_limits limits;
    uint64_t baseline;
    long fd;
    long result;

    if (user_container_info(id, &info) != 0) {
        return 1;
    }
    baseline = info.io_bytes_used;
    limits = info.limits;
    limits.io_bytes = baseline + M16_FILE_SIZE;
    if (user_container_limits(id, &limits) != 0) {
        return 2;
    }
    for (uint32_t i = 0; i < sizeof(m16_file_buffer); i++) {
        m16_file_buffer[i] = (uint8_t)('a' + (i % 26u));
    }
    fd = user_open("/m16-io", UAPI_O_CREAT | UAPI_O_RDWR | UAPI_O_TRUNC,
                   0644);
    if (fd < 0) {
        return 3;
    }
    result = user_write(fd, m16_file_buffer, sizeof(m16_file_buffer));
    if (result != (long)sizeof(m16_file_buffer)) {
        (void)user_close(fd);
        return 4;
    }
    result = user_write(fd, "x", 1);
    if (result != -UAPI_EDQUOT) {
        (void)user_close(fd);
        return 5;
    }
    if (user_close(fd) != 0) {
        return 6;
    }
    if (user_container_info(id, &info) != 0 ||
        info.io_limit_hits == 0 ||
        info.io_bytes_used != baseline + M16_FILE_SIZE) {
        return 7;
    }
    limits = info.limits;
    limits.io_bytes = 0;
    return user_container_limits(id, &limits) == 0 ? 0 : 8;
}

static int m16_memory_limit_test(uint32_t id)
{
    struct uapi_container_info info;
    struct uapi_container_limits limits;
    int qid;
    long child;
    int status = 0;

    qid = user_msgget(M16_IPC_KEY_MEMORY, UAPI_IPC_CREAT | 0600);
    if (qid < 0) {
        return 1;
    }
    child = user_fork();
    if (child == 0) {
        void *pages;
        size_t length = M16_MEMORY_TOUCH_PAGES * UAPI_CONTAINER_PAGE_SIZE;

        if (m16_send_message(qid, 1, "ready") != 0) {
            user_exit(210);
        }
        if (m16_wait_message(qid, 2) != 0) {
            user_exit(211);
        }
        pages = user_mmap(NULL, length, UAPI_PROT_READ | UAPI_PROT_WRITE,
                          UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS, -1, 0);
        if (pages == UAPI_MAP_FAILED) {
            user_exit(212);
        }
        for (size_t offset = 0; offset < length;
             offset += UAPI_CONTAINER_PAGE_SIZE) {
            ((volatile uint8_t *)pages)[offset] = 1u;
        }
        user_exit(213);
    }
    if (child < 0) {
        (void)user_msgctl(qid, UAPI_IPC_RMID, NULL);
        return 2;
    }
    if (m16_wait_message(qid, 1) != 0) {
        (void)user_msgctl(qid, UAPI_IPC_RMID, NULL);
        return 3;
    }
    if (user_container_info(id, &info) != 0) {
        return 4;
    }
    limits = info.limits;
    limits.memory_pages = info.memory_pages_used + M16_MEMORY_SLACK_PAGES;
    if (user_container_limits(id, &limits) != 0) {
        return 5;
    }
    if (m16_send_message(qid, 2, "go") != 0) {
        return 6;
    }
    if (user_waitpid(child, &status, 0) != child) {
        return 7;
    }
    if (!UAPI_WAIT_STATUS_IS_SIGNALED(status) ||
        UAPI_WAIT_STATUS_SIGNAL(status) != (uint32_t)UAPI_SIGSEGV) {
        return 8;
    }
    if (user_container_info(id, &info) != 0 ||
        info.memory_limit_hits == 0) {
        return 9;
    }
    limits = info.limits;
    limits.memory_pages = 0;
    if (user_container_limits(id, &limits) != 0) {
        return 10;
    }
    return user_msgctl(qid, UAPI_IPC_RMID, NULL) == 0 ? 0 : 11;
}

static int m16_pid_limit_test(uint32_t id)
{
    struct uapi_container_info info;
    struct uapi_container_limits limits;
    int qid;
    long first;
    long second;
    long third;
    int status = 0;

    qid = user_msgget(M16_IPC_KEY_PID, UAPI_IPC_CREAT | 0600);
    if (qid < 0) {
        return 1;
    }
    if (user_container_info(id, &info) != 0) {
        return 2;
    }
    limits = info.limits;
    limits.pid_max = 3u;
    if (user_container_limits(id, &limits) != 0) {
        return 3;
    }
    first = user_fork();
    if (first == 0) {
        /*
         * The container PID namespace allocated 1 to the entering process and
         * 2 to the memory-limit child, so the first PID-test child must be 3.
         * A duplicate allocation in container_attach() would skip this value.
         */
        if (user_getpid() != 3) {
            user_exit(222);
        }
        if (m16_wait_message(qid, 3) != 0) {
            user_exit(220);
        }
        user_exit(0);
    }
    if (first < 0) {
        return 4;
    }
    second = user_fork();
    if (second == 0) {
        if (user_getpid() != 4) {
            user_exit(223);
        }
        if (m16_wait_message(qid, 3) != 0) {
            user_exit(221);
        }
        user_exit(0);
    }
    if (second < 0) {
        return 5;
    }
    third = user_fork();
    if (third != -UAPI_EAGAIN) {
        return 6;
    }
    if (m16_send_message(qid, 3, "go") != 0 ||
        m16_send_message(qid, 3, "go") != 0) {
        return 7;
    }
    if (user_waitpid(first, &status, 0) != first || status != 0) {
        return 8;
    }
    if (user_waitpid(second, &status, 0) != second || status != 0) {
        return 9;
    }
    if (user_container_info(id, &info) != 0 ||
        info.pid_limit_hits == 0 || info.pids != 1u) {
        return 10;
    }
    limits = info.limits;
    limits.pid_max = 0;
    if (user_container_limits(id, &limits) != 0) {
        return 11;
    }
    return user_msgctl(qid, UAPI_IPC_RMID, NULL) == 0 ? 0 : 12;
}

static int m16_isolation_test(void)
{
    long result;

    result = user_open(M16_HOST_PATH_MOTD, UAPI_O_RDONLY, 0);
    if (result != -UAPI_ENOENT) {
        return 1;
    }
    result = user_open(M16_HOST_PATH_HELLO, UAPI_O_RDONLY, 0);
    if (result != -UAPI_ENOENT) {
        return 2;
    }
    if (m16_write_file(M16_ESCAPE_FILE, "m16", 3) != 0) {
        return 3;
    }
    result = user_open("/../../etc/motd", UAPI_O_RDONLY, 0);
    if (result != -UAPI_ENOENT) {
        return 4;
    }
    result = user_open("/../etc/motd", UAPI_O_RDONLY, 0);
    if (result != -UAPI_ENOENT) {
        return 5;
    }
    if (user_mkdir(M16_MOUNT_PATH, 0755) != 0) {
        return 6;
    }
    if (user_mount("tmpfs", M16_MOUNT_PATH, "tmpfs", 0) != 0) {
        return 7;
    }
    if (m16_write_file(M16_MOUNT_FILE, "container", 9) != 0) {
        return 8;
    }
    if (user_umount(M16_MOUNT_PATH, 0) != 0) {
        return 9;
    }
    return 0;
}

static int m16_capability_test(uint32_t id)
{
    struct uapi_container_info info;
    uint64_t caps = 0;
    uint32_t nested = 0;
    static const char hostname[] = "m16container";

    if (user_capget(&caps) != 0 || caps != UAPI_CAP_CONTAINER_DEFAULT) {
        return 1;
    }
    if ((caps & (UAPI_CAP_SYS_MODULE | UAPI_CAP_SYS_RAWIO |
                 UAPI_CAP_SYS_PTRACE | UAPI_CAP_SYS_BOOT |
                 UAPI_CAP_SYS_TRACE)) != 0) {
        return 2;
    }
    if ((caps & UAPI_CAP_SYS_ADMIN) == 0) {
        return 3;
    }
    if (user_tracectl(UAPI_TRACE_CMD_ENABLE, NULL) != -UAPI_EPERM) {
        return 4;
    }
    if (user_mount("vda", M16_MOUNT_PATH, "kfs", 0) != -UAPI_EPERM) {
        return 5;
    }
    if (user_container_create("m16-full", NULL, UAPI_CAP_ALL, &nested) !=
        -UAPI_EPERM) {
        return 6;
    }
    if (user_container_create("m16-nested", NULL,
                              UAPI_CAP_CONTAINER_DEFAULT, &nested) != 0) {
        return 7;
    }
    if (user_container_destroy(nested) != 0) {
        return 8;
    }
    if (user_sethostname(hostname, m16_strlen(hostname)) != 0) {
        return 9;
    }
    if (user_container_info(id, &info) != 0 || info.caps != caps) {
        return 10;
    }
    return 0;
}

static int m16_seccomp_test(uint32_t id)
{
    struct uapi_container_info info;
    uint64_t low = UINT64_MAX;
    uint64_t high = UINT64_MAX;
    uint32_t number = UAPI_SYS_GETUID;

    if (number < 32u) {
        low &= ~(1ull << number);
    } else {
        high &= ~(1ull << (number - 32u));
    }
    if (user_seccomp(low, high) != 0) {
        return 1;
    }
    if (user_getuid() != -UAPI_EPERM) {
        return 2;
    }
    if (user_getpid() != 1) {
        return 3;
    }
    if (user_seccomp(UINT64_MAX, UINT64_MAX) != -UAPI_EPERM) {
        return 4;
    }
    if (user_container_info(id, &info) != 0 ||
        info.seccomp_denials == 0) {
        return 5;
    }
    return 0;
}

int user_main(long argc, char **argv)
{
    struct uapi_container_info info;
    struct uapi_container_limits limits;
    uint64_t host_ns[M16_NS_COUNT];
    uint32_t temp_id = 0;
    uint32_t main_id = 0;
    long host_pid;
    int result;

    (void)argc;
    (void)argv;
    m16_print("m16test: start\n");

    host_pid = user_getpid();
    if (host_pid <= 0) {
        return 1;
    }
    for (uint32_t i = 0; i < M16_NS_COUNT; i++) {
        long value = user_nsgetid((long)i);

        if (value <= 0) {
            return 2;
        }
        host_ns[i] = (uint64_t)value;
    }

    if (user_container_create("m16-temp", NULL,
                              UAPI_CAP_CONTAINER_DEFAULT, &temp_id) != 0) {
        return 10;
    }
    if (user_container_info(temp_id, &info) != 0) {
        return 11;
    }
    if (info.id != temp_id || info.state != UAPI_CONTAINER_STATE_CREATED ||
        info.pids != 0 || info.caps != UAPI_CAP_CONTAINER_DEFAULT ||
        !m16_streq(info.name, "m16-temp")) {
        return 12;
    }
    if (user_container_destroy(temp_id) != 0) {
        return 13;
    }
    if (user_container_info(temp_id, &info) != -UAPI_ESRCH) {
        return 14;
    }
    if (user_container_destroy(temp_id) != -UAPI_ESRCH) {
        return 15;
    }

    if (user_container_create("m16-main", NULL,
                              UAPI_CAP_CONTAINER_DEFAULT, &main_id) != 0) {
        return 20;
    }
    if (user_container_info(main_id, &info) != 0 ||
        info.owner_pid != (uint32_t)host_pid ||
        info.state != UAPI_CONTAINER_STATE_CREATED) {
        return 21;
    }
    if (user_container_enter(main_id) != 0) {
        return 22;
    }
    if (user_getuid() != 0 || user_getgid() != 0 || user_getpid() != 1) {
        return 23;
    }
    if (user_container_info(main_id, &info) != 0 ||
        info.state != UAPI_CONTAINER_STATE_ACTIVE || info.pids != 1) {
        return 24;
    }
    for (uint32_t i = 0; i < M16_NS_COUNT; i++) {
        long value = user_nsgetid((long)i);

        if (value <= 0 || (uint64_t)value == host_ns[i] ||
            info.ns_ids[i] != (uint64_t)value) {
            return 25 + (int)i;
        }
    }

    result = m16_isolation_test();
    if (result != 0) {
        return 40 + result;
    }
    result = m16_capability_test(main_id);
    if (result != 0) {
        return 50 + result;
    }
    result = m16_io_limit_test(main_id);
    if (result != 0) {
        return 60 + result;
    }
    result = m16_memory_limit_test(main_id);
    if (result != 0) {
        return 70 + result;
    }
    result = m16_pid_limit_test(main_id);
    if (result != 0) {
        return 80 + result;
    }
    result = m16_seccomp_test(main_id);
    if (result != 0) {
        return 90 + result;
    }

    /*
     * All charged pages so far belonged to the memory-limit child or to
     * forked children and were released when they exited. Fault one private
     * page in this process so the final accounting check observes a live
     * container charge.
     */
    {
        void *anchor = user_mmap(NULL, UAPI_CONTAINER_PAGE_SIZE,
                                 UAPI_PROT_READ | UAPI_PROT_WRITE,
                                 UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS, -1,
                                 0);

        if (anchor == UAPI_MAP_FAILED) {
            return 99;
        }
        *(volatile uint8_t *)anchor = 0x5Au;
    }
    if (user_container_info(main_id, &info) != 0) {
        return 100;
    }
    if (info.cpu_ns_used == 0 || info.memory_pages_used == 0 ||
        info.io_limit_hits == 0 || info.memory_limit_hits == 0 ||
        info.pid_limit_hits == 0 || info.seccomp_denials == 0) {
        return 101;
    }

    /*
     * Arm the CPU quota just above the time already consumed, then destroy
     * the named container. The process keeps its attached reference, so the
     * quota still applies until the timer tick terminates this task with
     * UAPI_CONTAINER_EXIT_CPU.
     */
    limits = info.limits;
    limits.cpu_ns = info.cpu_ns_used + M16_CPU_QUOTA_GRACE_NS;
    if (user_container_limits(main_id, &limits) != 0) {
        return 102;
    }
    if (user_container_destroy(main_id) != 0) {
        return 103;
    }
    m16_print("m16test: cpu quota armed\n");
    for (;;) {
        m16_data_anchor++;
    }
}
