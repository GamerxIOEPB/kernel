#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <app.h>
#include <userlib.h>

#define M14_FORK_STATUS 7
#define M14_FORK_NICE 7
#define M14_FORK_SLICE_NS 30000000ull

/* Keep a writable .bss segment so the user linker emits its RW PT_LOAD. */
static volatile uint32_t m14_data_anchor;

static size_t m14_strlen(const char *text)
{
    size_t length = 0;

    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static long m14_write_string(const char *text)
{
    return user_write(UAPI_STDOUT_FILENO, text, m14_strlen(text));
}

static bool m14_valid_info(const struct uapi_sched_info *info, long pid,
                           long tid, int nice, uint64_t slice_ns)
{
    if (info->pid != pid || info->tid != tid) {
        return false;
    }
    if (info->nice != nice || info->slice_ns != slice_ns) {
        return false;
    }
    if (info->weight == 0 || info->cpu >= 64u) {
        return false;
    }
    if (info->state > 4u || info->running != 1u || info->queued != 0u) {
        return false;
    }
    if ((info->reserved | 0u) != 0u) {
        return false;
    }
    if (info->deadline_ns < info->vruntime_ns) {
        return false;
    }
    return true;
}

static int m14_test_initial(void)
{
    struct uapi_sched_info info;
    long pid = user_getpid();
    long tid = user_gettid();

    m14_data_anchor++;
    if (pid <= 0 || tid <= 0) {
        return 10;
    }
    if (user_schedget(&info) != 0) {
        return 11;
    }
    if (!m14_valid_info(&info, pid, tid, 0, UAPI_SCHED_SLICE_DEFAULT_NS)) {
        return 12;
    }
    /*
     * A very short-lived process may finish before its first timer tick, so
     * tick accounting is checked by the in-kernel EEVDF tests instead.
     */
    if (info.weight != 1024u) {
        return 13;
    }
    return 0;
}

static int m14_test_invalid(void)
{
    struct uapi_sched_info info;

    if (user_schedset(UAPI_SCHED_NICE_MAX + 1, UAPI_SCHED_SLICE_DEFAULT_NS) !=
        -UAPI_EINVAL) {
        return 20;
    }
    if (user_schedset(UAPI_SCHED_NICE_MIN - 1, UAPI_SCHED_SLICE_DEFAULT_NS) !=
        -UAPI_EINVAL) {
        return 21;
    }
    if (user_schedset(0, UAPI_SCHED_SLICE_MIN_NS - 1u) != -UAPI_EINVAL) {
        return 22;
    }
    if (user_schedset(0, UAPI_SCHED_SLICE_MAX_NS + 1u) != -UAPI_EINVAL) {
        return 23;
    }
    if (user_schedset(0, 0) != -UAPI_EINVAL) {
        return 24;
    }
    if (user_schedget(NULL) != -UAPI_EFAULT) {
        return 25;
    }
    if (user_schedget((struct uapi_sched_info *)(uintptr_t)1) !=
        -UAPI_EFAULT) {
        return 26;
    }
    /*
     * Failed updates must leave the caller's parameters untouched.
     */
    if (user_schedget(&info) != 0) {
        return 27;
    }
    if (!m14_valid_info(&info, user_getpid(), user_gettid(), 0,
                        UAPI_SCHED_SLICE_DEFAULT_NS)) {
        return 28;
    }
    return 0;
}

static int m14_test_set_get(void)
{
    struct uapi_sched_info info;
    struct uapi_sched_info after;
    long pid = user_getpid();
    long tid = user_gettid();
    uint64_t ticks;

    if (user_schedset(5, 10000000ull) != 0) {
        return 30;
    }
    if (user_schedget(&info) != 0) {
        return 31;
    }
    if (!m14_valid_info(&info, pid, tid, 5, 10000000ull)) {
        return 32;
    }
    if (info.weight != 335u) {
        return 33;
    }
    if (info.deadline_ns - info.vruntime_ns >
        5u * info.slice_ns) {
        return 34;
    }

    if (user_schedset(-5, 50000000ull) != 0) {
        return 35;
    }
    if (user_schedget(&info) != 0) {
        return 36;
    }
    if (!m14_valid_info(&info, pid, tid, -5, 50000000ull)) {
        return 37;
    }
    if (info.weight != 3121u) {
        return 38;
    }

    /*
     * Ticks only move forward, even while a process is voluntarily yielding.
     */
    ticks = info.ticks;
    for (uint32_t i = 0; i < 3u; i++) {
        if (user_yield() != 0) {
            return 39;
        }
    }
    if (user_schedget(&after) != 0) {
        return 40;
    }
    if (after.ticks < ticks || after.nice != -5) {
        return 41;
    }

    if (user_schedset(0, UAPI_SCHED_SLICE_DEFAULT_NS) != 0) {
        return 42;
    }
    if (user_schedget(&info) != 0) {
        return 43;
    }
    if (!m14_valid_info(&info, pid, tid, 0, UAPI_SCHED_SLICE_DEFAULT_NS)) {
        return 44;
    }
    if (info.weight != 1024u) {
        return 45;
    }
    return 0;
}

static int m14_test_fork_inherit(void)
{
    struct uapi_sched_info info;
    struct uapi_sched_info child_info;
    long parent_pid = user_getpid();
    long parent_tid = user_gettid();
    long child;
    long waited;
    int status = -1;
    int result = 0;

    if (user_schedset(M14_FORK_NICE, M14_FORK_SLICE_NS) != 0) {
        return 50;
    }
    child = user_fork();
    if (child < 0) {
        return 51;
    }
    if (child == 0) {
        if (user_schedget(&child_info) != 0) {
            user_exit(52);
        }
        if (child_info.pid != user_getpid() ||
            child_info.tid != user_gettid()) {
            user_exit(53);
        }
        if (child_info.pid == parent_pid || child_info.pid <= 0) {
            user_exit(54);
        }
        if (child_info.nice != M14_FORK_NICE ||
            child_info.slice_ns != M14_FORK_SLICE_NS ||
            child_info.weight == 0) {
            user_exit(55);
        }
        user_exit(M14_FORK_STATUS);
    }

    waited = user_waitpid(child, &status, 0);
    if (waited != child || status != M14_FORK_STATUS) {
        result = 56;
    }
    if (result == 0) {
        if (user_schedget(&info) != 0) {
            result = 57;
        } else if (info.pid != parent_pid || info.tid != parent_tid ||
                   info.nice != M14_FORK_NICE ||
                   info.slice_ns != M14_FORK_SLICE_NS) {
            result = 58;
        }
    }
    if (user_schedset(0, UAPI_SCHED_SLICE_DEFAULT_NS) != 0 && result == 0) {
        result = 59;
    }
    return result;
}

int user_main(long argc, char **argv)
{
    int result;

    (void)argc;
    (void)argv;

    result = m14_test_initial();
    if (result == 0) {
        result = m14_test_invalid();
    }
    if (result == 0) {
        result = m14_test_set_get();
    }
    if (result == 0) {
        result = m14_test_fork_inherit();
    }
    if (result != 0) {
        return result;
    }
    if (m14_write_string("m14test: ring 3 EEVDF scheduler checks passed\n") <
        0) {
        return 100;
    }
    return 0;
}
