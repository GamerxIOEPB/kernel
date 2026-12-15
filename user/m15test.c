#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <app.h>
#include <userlib.h>

#define M15_FORK_STATUS 7
#define M15_RECORD_COUNT 64u
/* The pre-read must span every per-CPU ring, not just CPU0's ring. */
#define M15_READ_COUNT UAPI_TRACE_MAX_READ

/* Keep a writable .bss segment so the user linker emits its RW PT_LOAD. */
static volatile uint32_t m15_data_anchor;

static size_t m15_strlen(const char *text)
{
    size_t length = 0;

    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static long m15_write_string(const char *text)
{
    return user_write(UAPI_STDOUT_FILENO, text, m15_strlen(text));
}

static bool m15_has_event(const struct uapi_trace_record *records,
                          uint32_t count, uint32_t category, uint32_t event,
                          bool match_arg0, uint64_t arg0)
{
    for (uint32_t index = 0; index < count; index++) {
        if (records[index].category != category ||
            records[index].event != event) {
            continue;
        }
        if (match_arg0 && records[index].arg0 != arg0) {
            continue;
        }
        return true;
    }
    return false;
}

static bool m15_valid_records(const struct uapi_trace_record *records,
                              uint32_t count)
{
    for (uint32_t index = 0; index < count; index++) {
        if (records[index].sequence == 0 ||
            records[index].tsc == 0 ||
            records[index].cpu >= UAPI_TRACE_MAX_CPUS ||
            records[index].category >= UAPI_TRACE_CAT_COUNT ||
            records[index].event == 0) {
            return false;
        }
    }
    return true;
}

static int m15_test_controls(long pid, struct uapi_trace_record *records)
{
    struct uapi_trace_stats stats;
    uint64_t events;
    uint64_t clears;
    long count;

    /*
     * The kernel enabled tracing and then started this process, so its START
     * record is still near the head of this CPU's overwrite ring.
     */
    count = user_traceread(records, M15_READ_COUNT);
    if (count <= 0 || count > (long)M15_READ_COUNT) {
        return 1;
    }
    if (!m15_valid_records(records, (uint32_t)count)) {
        return 2;
    }
    if (!m15_has_event(records, (uint32_t)count, UAPI_TRACE_CAT_USER,
                       UAPI_TRACE_USER_START, false, 0)) {
#if CONFIG_COVERAGE
        /*
         * The kernel emits USER_START on the CPU that launches this process
         * before the thread is scheduled elsewhere. Trace-pc stretches that
         * interval and the 64-entry ring on the launching CPU can overwrite
         * the record before this first read. The persistent category counter
         * still proves the event fired; the syscall check below proves this
         * process's ring is live.
         */
        struct uapi_trace_stats coverage_stats;

        if (user_tracectl(UAPI_TRACE_CMD_STATS, &coverage_stats) != 0 ||
            coverage_stats.category_counts[UAPI_TRACE_CAT_USER] == 0) {
            return 3;
        }
#else
        return 3;
#endif
    }

    if (user_tracectl(UAPI_TRACE_CMD_DISABLE, NULL) != 0) {
        return 4;
    }
    if (user_tracectl(UAPI_TRACE_CMD_STATS, &stats) != 0) {
        return 5;
    }
    if (!stats.initialized || stats.enabled ||
        stats.ring_capacity != UAPI_TRACE_RING_CAPACITY ||
        stats.cpu_count == 0 ||
        stats.cpu_count > UAPI_TRACE_MAX_CPUS) {
        return 6;
    }

    events = stats.events;
    if (user_getpid() != pid) {
        return 7;
    }
    if (user_tracectl(UAPI_TRACE_CMD_STATS, &stats) != 0) {
        return 8;
    }
    if (stats.events != events) {
        return 9;
    }

    if (user_tracectl(UAPI_TRACE_CMD_ENABLE, NULL) != 0) {
        return 10;
    }
    if (user_getpid() != pid) {
        return 11;
    }
    if (user_tracectl(UAPI_TRACE_CMD_STATS, &stats) != 0) {
        return 12;
    }
    if (!stats.enabled || stats.events <= events ||
        stats.category_counts[UAPI_TRACE_CAT_SYSCALL] == 0) {
        return 13;
    }

    count = user_traceread(records, M15_READ_COUNT);
    if (count <= 0 || count > (long)M15_READ_COUNT) {
        return 14;
    }
    if (!m15_valid_records(records, (uint32_t)count)) {
        return 15;
    }
    if (!m15_has_event(records, (uint32_t)count,
                       UAPI_TRACE_CAT_SYSCALL,
                       UAPI_TRACE_SYSCALL_CALL, true, UAPI_SYS_GETPID)) {
        return 16;
    }

    if (user_tracectl(99u, NULL) != -UAPI_EINVAL) {
        return 17;
    }
    if (user_tracectl(UAPI_TRACE_CMD_STATS, NULL) != -UAPI_EFAULT) {
        return 18;
    }
    if (user_traceread(records, 0) != 0) {
        return 19;
    }
    if (user_traceread((struct uapi_trace_record *)0x1, 4) != -UAPI_EFAULT) {
        return 20;
    }

    for (uint32_t index = 0; index < 100u; index++) {
        if (user_getpid() != pid) {
            return 21;
        }
    }
    if (user_tracectl(UAPI_TRACE_CMD_STATS, &stats) != 0) {
        return 22;
    }
    if (stats.overwritten == 0) {
        return 23;
    }
    count = user_traceread(records, M15_RECORD_COUNT);
    if (count != (long)M15_RECORD_COUNT) {
        return 24;
    }
    if (!m15_valid_records(records, (uint32_t)count)) {
        return 25;
    }

    if (user_tracectl(UAPI_TRACE_CMD_DISABLE, NULL) != 0) {
        return 26;
    }
    if (user_tracectl(UAPI_TRACE_CMD_STATS, &stats) != 0) {
        return 27;
    }
    events = stats.events;
    if (user_getpid() != pid) {
        return 28;
    }
    if (user_tracectl(UAPI_TRACE_CMD_STATS, &stats) != 0) {
        return 29;
    }
    if (stats.events != events) {
        return 30;
    }

    clears = stats.clears;
    if (user_tracectl(UAPI_TRACE_CMD_CLEAR, NULL) != 0) {
        return 31;
    }
    if (user_tracectl(UAPI_TRACE_CMD_STATS, &stats) != 0) {
        return 32;
    }
    if (stats.events != 0 || stats.overwritten != 0 ||
        stats.clears != clears + 1u) {
        return 33;
    }
    for (uint32_t cpu = 0; cpu < UAPI_TRACE_MAX_CPUS; cpu++) {
        if (stats.cpu_ring_count[cpu] != 0) {
            return 34;
        }
    }

    if (user_tracectl(UAPI_TRACE_CMD_ENABLE, NULL) != 0) {
        return 35;
    }
    long child = user_fork();

    if (child == 0) {
        user_exit(M15_FORK_STATUS);
    }
    if (child < 0) {
        return 36;
    }
    {
        int status = 0;

        if (user_waitpid(child, &status, 0) != child ||
            status != M15_FORK_STATUS) {
            return 37;
        }
    }

    /*
     * The child's start and exit events occurred after the mid-run clear.
     * They may already be overwritten in this CPU's ring by scheduler
     * activity, so verify the persistent category counters and then confirm
     * that at least one syscall record is still retained.
     */
    if (user_tracectl(UAPI_TRACE_CMD_STATS, &stats) != 0) {
        return 38;
    }
    if (stats.category_counts[UAPI_TRACE_CAT_USER] < 2u ||
        stats.category_counts[UAPI_TRACE_CAT_SYSCALL] < 2u) {
        return 39;
    }
    count = user_traceread(records, M15_READ_COUNT);
    if (count <= 0 || count > (long)M15_READ_COUNT) {
        return 40;
    }
    if (!m15_has_event(records, (uint32_t)count, UAPI_TRACE_CAT_SYSCALL,
                       UAPI_TRACE_SYSCALL_CALL, false, 0)) {
        return 41;
    }

    /*
     * Tracing stays enabled so the kernel observes this process's exit event.
     * The forked child contributes inherited-tracing start and exit records.
     */
    return 0;
}

int user_main(long argc, char **argv)
{
    struct uapi_trace_record records[M15_READ_COUNT];
    long pid = user_getpid();
    int result;

    (void)argc;
    (void)argv;

    if (pid <= 0) {
        return 90;
    }
    result = m15_test_controls(pid, records);
    if (result != 0) {
        return result;
    }
    if (m15_write_string("m15test: ring 3 tracing checks passed\n") < 0) {
        return 100;
    }
    return 0;
}
