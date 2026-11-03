#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <app.h>
#include <userlib.h>

#define M13_NAME_MAX 65u
#define M13_NS_COUNT 6u
#define M13_FORK_STATUS 7

/* Keep a writable .bss segment so the user linker emits its RW PT_LOAD. */
static volatile uint32_t m13_data_anchor;

static size_t m13_strlen(const char *text)
{
    size_t length = 0;

    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static bool m13_streq(const char *first, const char *second)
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

static bool m13_memeq(const void *first, const void *second, size_t length)
{
    const uint8_t *a = first;
    const uint8_t *b = second;

    for (size_t i = 0; i < length; i++) {
        if (a[i] != b[i]) {
            return false;
        }
    }
    return true;
}

static void m13_zero(void *buffer, size_t length)
{
    uint8_t *bytes = buffer;

    for (size_t i = 0; i < length; i++) {
        bytes[i] = 0;
    }
}

static long m13_write_string(const char *text)
{
    return user_write(UAPI_STDOUT_FILENO, text, m13_strlen(text));
}

static long m13_nsgetid(uint32_t type)
{
    return user_nsgetid((long)type);
}

static bool m13_ids_unique(const long ids[M13_NS_COUNT])
{
    for (uint32_t i = 0; i < M13_NS_COUNT; i++) {
        if (ids[i] <= 0) {
            return false;
        }
        for (uint32_t j = i + 1u; j < M13_NS_COUNT; j++) {
            if (ids[i] == ids[j]) {
                return false;
            }
        }
    }
    return true;
}

static bool m13_only_changed(const long before[M13_NS_COUNT],
                             const long after[M13_NS_COUNT], uint32_t index)
{
    for (uint32_t i = 0; i < M13_NS_COUNT; i++) {
        if (i == index) {
            if (after[i] == before[i]) {
                return false;
            }
        } else if (after[i] != before[i]) {
            return false;
        }
    }
    return true;
}

static int m13_test_initial_state(void)
{
    long ids[M13_NS_COUNT];
    long pid;
    long uid;
    long gid;
    char name[M13_NAME_MAX];
    long result;

    for (uint32_t i = 0; i < M13_NS_COUNT; i++) {
        ids[i] = m13_nsgetid(i);
    }
    if (!m13_ids_unique(ids)) {
        return 10;
    }
    pid = user_getpid();
    if (pid <= 0) {
        return 11;
    }
    uid = user_getuid();
    gid = user_getgid();
    if (uid != 0 || gid != 0) {
        return 12;
    }
    if (user_getppid() < 0) {
        return 13;
    }
    result = user_gethostname(name, sizeof(name));
    if (result != 0 || name[0] == '\0') {
        return 14;
    }
    result = user_getdomainname(name, sizeof(name));
    if (result != 0 || name[0] == '\0') {
        return 15;
    }
    return 0;
}

static int m13_test_ipc_initial(void)
{
    struct uapi_msgbuf message;
    struct uapi_msgbuf received;
    struct uapi_msqid_ds description;
    int queue;
    long result;

    queue = user_msgget(UAPI_IPC_PRIVATE, UAPI_IPC_CREAT | 0600);
    if (queue < 0) {
        return 20;
    }
    m13_zero(&message, sizeof(message));
    message.mtype = 1;
    message.mtext[0] = 'm';
    message.mtext[1] = '1';
    message.mtext[2] = '3';
    if (user_msgsnd(queue, &message, 3u, 0) != 0) {
        return 21;
    }
    m13_zero(&description, sizeof(description));
    if (user_msgctl(queue, UAPI_IPC_STAT, &description) != 0) {
        return 22;
    }
    if (description.msg_qnum != 1u || description.msg_qbytes == 0u) {
        return 23;
    }
    m13_zero(&received, sizeof(received));
    result = user_msgrcv(queue, &received, sizeof(received.mtext), 0, 0);
    if (result != 3 || received.mtype != 1 ||
        !m13_memeq(received.mtext, "m13", 3u)) {
        return 24;
    }
    if (user_msgrcv(queue, &received, sizeof(received.mtext), 0,
                    UAPI_IPC_NOWAIT) != -UAPI_ENOMSG) {
        return 25;
    }
    message.mtype = 0;
    if (user_msgsnd(queue, &message, 1u, 0) != -UAPI_EINVAL) {
        return 26;
    }
    message.mtype = 1;
    if (user_msgsnd(queue, &message, UAPI_MSGMAX + 1u, 0) != -UAPI_E2BIG) {
        return 27;
    }
    if (user_msgctl(queue, UAPI_IPC_RMID, NULL) != 0) {
        return 28;
    }
    return 0;
}

static int m13_test_unshare_user(void)
{
    long before[M13_NS_COUNT];
    long after[M13_NS_COUNT];

    for (uint32_t i = 0; i < M13_NS_COUNT; i++) {
        before[i] = m13_nsgetid(i);
    }
    if (user_unshare(UAPI_CLONE_NEWUSER) != 0) {
        return 40;
    }
    for (uint32_t i = 0; i < M13_NS_COUNT; i++) {
        after[i] = m13_nsgetid(i);
    }
    if (!m13_only_changed(before, after, UAPI_NS_USER)) {
        return 41;
    }
    if (user_getuid() != 0 || user_getgid() != 0) {
        return 42;
    }
    if (user_setuid(0) != 0 || user_setgid(0) != 0) {
        return 43;
    }
    if (user_setuid(1) != -UAPI_EINVAL) {
        return 44;
    }
    if (user_setgid(1) != -UAPI_EINVAL) {
        return 45;
    }
    return 0;
}

static int m13_test_unshare_uts(void)
{
    long before[M13_NS_COUNT];
    long after[M13_NS_COUNT];
    char name[M13_NAME_MAX];

    for (uint32_t i = 0; i < M13_NS_COUNT; i++) {
        before[i] = m13_nsgetid(i);
    }
    if (user_unshare(UAPI_CLONE_NEWUTS) != 0) {
        return 50;
    }
    for (uint32_t i = 0; i < M13_NS_COUNT; i++) {
        after[i] = m13_nsgetid(i);
    }
    if (!m13_only_changed(before, after, UAPI_NS_UTS)) {
        return 51;
    }
    if (user_sethostname("m13host", 7u) != 0) {
        return 52;
    }
    m13_zero(name, sizeof(name));
    if (user_gethostname(name, sizeof(name)) != 0 ||
        !m13_streq(name, "m13host")) {
        return 53;
    }
    if (user_setdomainname("m13.domain", 10u) != 0) {
        return 54;
    }
    m13_zero(name, sizeof(name));
    if (user_getdomainname(name, sizeof(name)) != 0 ||
        !m13_streq(name, "m13.domain")) {
        return 55;
    }
    if (user_sethostname("bad/name", 8u) != -UAPI_EINVAL) {
        return 56;
    }
    return 0;
}

static int m13_test_unshare_ipc(int stale_queue, long stale_ns)
{
    struct uapi_msgbuf message;
    struct uapi_msgbuf received;
    long before[M13_NS_COUNT];
    long after[M13_NS_COUNT];
    int queue;
    long result;

    for (uint32_t i = 0; i < M13_NS_COUNT; i++) {
        before[i] = m13_nsgetid(i);
    }
    if (user_unshare(UAPI_CLONE_NEWIPC) != 0) {
        return 60;
    }
    for (uint32_t i = 0; i < M13_NS_COUNT; i++) {
        after[i] = m13_nsgetid(i);
    }
    if (!m13_only_changed(before, after, UAPI_NS_IPC)) {
        return 61;
    }
    if (m13_nsgetid(UAPI_NS_IPC) == stale_ns) {
        return 62;
    }
    if (user_msgctl(stale_queue, UAPI_IPC_RMID, NULL) != -UAPI_EINVAL) {
        return 63;
    }
    m13_zero(&message, sizeof(message));
    message.mtype = 3;
    message.mtext[0] = 'i';
    message.mtext[1] = 'p';
    message.mtext[2] = 'c';
    if (user_msgsnd(stale_queue, &message, 3u, 0) != -UAPI_EINVAL) {
        return 64;
    }

    queue = user_msgget(UAPI_IPC_PRIVATE, UAPI_IPC_CREAT | 0600);
    if (queue < 0) {
        return 65;
    }
    if (user_msgsnd(queue, &message, 3u, 0) != 0) {
        return 66;
    }
    m13_zero(&received, sizeof(received));
    result = user_msgrcv(queue, &received, sizeof(received.mtext), 3, 0);
    if (result != 3 || received.mtype != 3 ||
        !m13_memeq(received.mtext, "ipc", 3u)) {
        return 67;
    }
    if (user_msgctl(queue, UAPI_IPC_RMID, NULL) != 0) {
        return 68;
    }
    if (user_msgctl(queue, UAPI_IPC_STAT, &received) != -UAPI_EINVAL) {
        return 69;
    }
    return 0;
}

static int m13_test_unshare_net(void)
{
    long before[M13_NS_COUNT];
    long after[M13_NS_COUNT];

    for (uint32_t i = 0; i < M13_NS_COUNT; i++) {
        before[i] = m13_nsgetid(i);
    }
    if (user_unshare(UAPI_CLONE_NEWNET) != 0) {
        return 70;
    }
    for (uint32_t i = 0; i < M13_NS_COUNT; i++) {
        after[i] = m13_nsgetid(i);
    }
    if (!m13_only_changed(before, after, UAPI_NS_NET)) {
        return 71;
    }
    return 0;
}

static int m13_test_unshare_mount(void)
{
    long before[M13_NS_COUNT];
    long after[M13_NS_COUNT];

    for (uint32_t i = 0; i < M13_NS_COUNT; i++) {
        before[i] = m13_nsgetid(i);
    }
    if (user_unshare(UAPI_CLONE_NEWNS) != 0) {
        return 80;
    }
    for (uint32_t i = 0; i < M13_NS_COUNT; i++) {
        after[i] = m13_nsgetid(i);
    }
    if (!m13_only_changed(before, after, UAPI_NS_MNT)) {
        return 81;
    }
    return 0;
}

static int m13_test_pid_and_fork(void)
{
    long before[M13_NS_COUNT];
    long after[M13_NS_COUNT];
    long pid_before;
    long child;
    long waited;
    int status = -1;

    pid_before = user_getpid();
    for (uint32_t i = 0; i < M13_NS_COUNT; i++) {
        before[i] = m13_nsgetid(i);
    }
    if (user_unshare(UAPI_CLONE_NEWPID) != 0) {
        return 90;
    }
    for (uint32_t i = 0; i < M13_NS_COUNT; i++) {
        after[i] = m13_nsgetid(i);
    }
    /*
     * unshare(CLONE_NEWPID) only affects future children; the caller keeps
     * its identity in the old PID namespace until it forks.
     */
    for (uint32_t i = 0; i < M13_NS_COUNT; i++) {
        if (after[i] != before[i]) {
            return 91;
        }
    }
    if (user_getpid() != pid_before) {
        return 92;
    }

    child = user_fork();
    if (child < 0) {
        return 93;
    }
    if (child == 0) {
        if (user_getpid() != 1) {
            user_exit(94);
        }
        if (user_getppid() != 0) {
            user_exit(95);
        }
        if (m13_nsgetid(UAPI_NS_PID) == after[UAPI_NS_PID]) {
            user_exit(96);
        }
        user_exit(M13_FORK_STATUS);
    }
    waited = user_waitpid(child, &status, 0);
    if (waited != child) {
        return 97;
    }
    if (status != M13_FORK_STATUS) {
        return 98;
    }
    if (user_getpid() != pid_before) {
        return 99;
    }
    return 0;
}

int user_main(long argc, char **argv)
{
    long ids_before[M13_NS_COUNT];
    int stale_queue;
    int result;

    (void)argc;
    (void)argv;

    for (uint32_t i = 0; i < M13_NS_COUNT; i++) {
        ids_before[i] = m13_nsgetid(i);
    }
    stale_queue = user_msgget(UAPI_IPC_PRIVATE, UAPI_IPC_CREAT | 0600);
    if (stale_queue < 0) {
        return 1;
    }

    result = m13_test_initial_state();
    if (result == 0) {
        result = m13_test_ipc_initial();
    }
    if (result == 0) {
        if (user_unshare(0) != -UAPI_EINVAL ||
            user_unshare(1ull << 1) != -UAPI_EINVAL) {
            result = 30;
        }
    }
    if (result == 0) {
        result = m13_test_unshare_user();
    }
    if (result == 0) {
        result = m13_test_unshare_uts();
    }
    if (result == 0) {
        result = m13_test_unshare_ipc(stale_queue, ids_before[UAPI_NS_IPC]);
    }
    if (result == 0) {
        result = m13_test_unshare_net();
    }
    if (result == 0) {
        result = m13_test_unshare_mount();
    }
    if (result == 0) {
        result = m13_test_pid_and_fork();
    }
    if (result != 0) {
        return result;
    }
    if (m13_write_string("m13test: ring 3 namespace and IPC checks passed\n") <
        0) {
        return 100;
    }
    return 0;
}
