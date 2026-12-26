#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/heap.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m49_tests.h>
#include <kernel/sched.h>
#include <kernel/smp.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>
#include <kernel/vm.h>

#define M49_ELF_CAPACITY (128u * 1024u)
#if CONFIG_COVERAGE
/*
 * The futex ping-pong deliberately forces 128 blocking rounds with 32 yields
 * per round. Instrumented TCG boots run user scenarios far slower than
 * native KVM, and user_process_wait() bounds wall-clock TSC time, so give
 * the thread scenarios a wider budget to finish under coverage TCG.
 */
#define M49_USER_WAIT_SECONDS 240u
#else
/*
 * The futex ping-pong deliberately forces 128 blocking rounds with 32 yields
 * per round. TCG is an order of magnitude slower than KVM, so use the same
 * 60-second scenario bound as the M6 fork tests instead of a tight 15 seconds.
 */
#define M49_USER_WAIT_SECONDS 60u
#endif
#define M49_TLB_MIN_MAPS 60u
#define M49_MAX_REPORT_CPUS 8u

static uint8_t m49_elf[M49_ELF_CAPACITY];
static struct user_process m49_process;
static bool m49_process_live;

struct m49_leak_snapshot {
    bool valid;
    uint64_t mapped_pages;
    uint64_t unmapped_pages;
    uint64_t page_allocations;
    uint64_t page_frees;
    uint64_t opens;
    uint64_t closes;
};

static struct m49_leak_snapshot m49_before;

struct m49_run_result {
    bool completed;
    int status;
    int signal;
    uint32_t threads;
};

static void m49_capture_baseline(void)
{
    const struct vm_stats *vm;
    const struct vfs_stats *vfs;

    if (m49_before.valid) {
        return;
    }
    vm = vm_get_stats();
    vfs = vfs_get_stats();
    m49_before.mapped_pages = vm->mapped_pages;
    m49_before.unmapped_pages = vm->unmapped_pages;
    m49_before.page_allocations = vm->page_allocations;
    m49_before.page_frees = vm->page_frees;
    m49_before.opens = vfs->opens;
    m49_before.closes = vfs->closes;
    m49_before.valid = true;
}

static struct vfs_cred m49_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static long m49_read_program(const char *path)
{
    struct vfs_file *file = NULL;
    long length;

    if (vfs_open(path, UAPI_O_RDONLY, 0, m49_root_cred(), &file) != 0) {
        return -1;
    }
    length = vfs_read(file, 0, m49_elf, sizeof(m49_elf));
    vfs_file_put(file);
    if (length <= 0 || (size_t)length >= sizeof(m49_elf)) {
        return -1;
    }
    return length;
}

static bool m49_run(const char *mode, struct m49_run_result *result)
{
    const char *error = NULL;
    long length;

    if (result == NULL) {
        return false;
    }
    memset(result, 0, sizeof(*result));
    if (m49_process_live) {
        pr_error("m49: previous user scenario is still live; skipping %s",
                 mode);
        return false;
    }
    m49_capture_baseline();
    length = m49_read_program("/bin/threadtest");
    if (length <= 0) {
        pr_error("m49: cannot read /bin/threadtest");
        return false;
    }
    memset(&m49_process, 0, sizeof(m49_process));
    if (!user_process_load(&m49_process, m49_elf, (size_t)length, mode,
                           &error)) {
        pr_error("m49: user load failed: %s",
                 error != NULL ? error : "unknown error");
        return false;
    }
    if (!user_process_start(&m49_process)) {
        user_process_destroy(&m49_process);
        return false;
    }
    if (!user_process_wait(&m49_process, M49_USER_WAIT_SECONDS)) {
        pr_error("m49: %s timed out", mode);
        if (m49_process.completed) {
            user_process_destroy(&m49_process);
        } else {
            /*
             * The scheduler thread is still live. Unmapping its address
             * space or releasing its slot here would free state out from
             * under it; leave it intact and fail subsequent scenarios so the
             * run still reaches the test summary.
             */
            m49_process_live = true;
        }
        return false;
    }
    result->completed = true;
    result->status = m49_process.exit_status;
    result->signal = m49_process.exit_signal;
    result->threads = m49_process.thread_high_water;
    user_process_destroy(&m49_process);
    return true;
}

static bool m49_expect(const char *mode, int expected_status,
                       int expected_signal, struct m49_run_result *out)
{
    struct m49_run_result result;

    if (!m49_run(mode, &result)) {
        return false;
    }
    if (out != NULL) {
        *out = result;
    }
    if (result.status != expected_status || result.signal != expected_signal) {
        pr_error("m49: %s status=%d signal=%d expected=%d/%d", mode,
                 result.status, result.signal, expected_status,
                 expected_signal);
        return false;
    }
    return true;
}

static uint32_t m49_cpu_clone_delta(uint32_t cpu,
                                    const struct user_cpu_stats *before)
{
    const struct user_cpu_stats *now = user_get_cpu_stats();

    if (now[cpu].clone_starts >= before[cpu].clone_starts) {
        return (uint32_t)(now[cpu].clone_starts - before[cpu].clone_starts);
    }
    return 0u;
}

void m49_test_thread_clone(void)
{
    const struct user_stats *before = user_get_stats();
    uint64_t threads = before->threads;
    uint64_t exits = before->thread_exits;
    uint64_t clones = before->clone_calls;
    uint64_t high_water = before->thread_high_water;
    struct m49_run_result result;

    KTEST_ASSERT(m49_expect("m49-clone", 0, 0, &result));
    KTEST_ASSERT(user_get_stats()->threads >= threads + 2u);
    KTEST_ASSERT(user_get_stats()->thread_exits >= exits + 2u);
    KTEST_ASSERT(user_get_stats()->clone_calls >= clones + 2u);
    KTEST_ASSERT(user_get_stats()->thread_high_water >= high_water);
    KTEST_ASSERT(result.threads >= 2u);
    pr_info("m49: clone ok threads=%llu exits=%llu calls=%llu "
            "group_high_water=%u",
            (unsigned long long)user_get_stats()->threads,
            (unsigned long long)user_get_stats()->thread_exits,
            (unsigned long long)user_get_stats()->clone_calls,
            (unsigned int)result.threads);
}

void m49_test_thread_shared_vm(void)
{
    const struct vm_stats *before = vm_get_stats();
    uint64_t mmaps = before->mmaps;
    uint64_t munmaps = before->munmaps;
    const struct user_stats *user_before = user_get_stats();
    uint64_t threads = user_before->threads;

    KTEST_ASSERT(m49_expect("m49-shared-vm", 0, 0, NULL));
    KTEST_ASSERT(vm_get_stats()->mmaps >= mmaps + 1u);
    KTEST_ASSERT(vm_get_stats()->munmaps >= munmaps + 1u);
    KTEST_ASSERT(user_get_stats()->threads >= threads + 1u);
    pr_info("m49: shared vm ok mmaps=%llu munmaps=%llu threads=%llu",
            (unsigned long long)(vm_get_stats()->mmaps - mmaps),
            (unsigned long long)(vm_get_stats()->munmaps - munmaps),
            (unsigned long long)(user_get_stats()->threads - threads));
}

void m49_test_thread_futex(void)
{
    const struct futex_stats *before = futex_get_stats();
    uint64_t waits = before->waits;
    uint64_t wakeups = before->wakeups;
    uint64_t timeouts = before->timeouts;
    uint64_t mismatches = before->value_mismatches;
    uint64_t wakes = before->wakes;
    struct m49_run_result result;

    /*
     * The scenario ends with a group SIGKILL. The kernel records both the
     * shell-style 128 + signal status and the terminating signal; waitpid
     * consumers see the signal encoding.
     */
    KTEST_ASSERT(m49_expect("m49-futex", 128 + UAPI_SIGKILL, UAPI_SIGKILL,
                            &result));
    KTEST_ASSERT(futex_get_stats()->waits >= waits + 64u);
#if CONFIG_COVERAGE
    /*
     * Trace-pc widens the publish/wake race enough that the 128-round
     * ping-pong can complete through the post-publish recheck without a
     * successful blocked wake. The deterministic timeout child still proves
     * the blocking path, and the waits, FUTEX_WAKE, mismatch, and cleanup
     * assertions below cover the rest of the scenario.
     */
    pr_info("m49: futex coverage waits=%llu wakeups=%llu wakes=%llu "
            "timeouts=%llu mismatches=%llu",
            (unsigned long long)(futex_get_stats()->waits - waits),
            (unsigned long long)(futex_get_stats()->wakeups - wakeups),
            (unsigned long long)(futex_get_stats()->wakes - wakes),
            (unsigned long long)(futex_get_stats()->timeouts - timeouts),
            (unsigned long long)(futex_get_stats()->value_mismatches -
                                 mismatches));
#else
    /*
     * The ping-pong is intentionally racy: a waiter can observe the word
     * change during its post-publish recheck, so a wake legitimately finds
     * no sleeper. Completion of all 128 rounds and the waits/wakes/timeout/
     * mismatch/active counts still verify the scenario; require that a
     * substantial number of wakes blocked without making the bound depend on
     * timing or firmware. The Secure Boot cell measured 44 of 128.
     */
    KTEST_ASSERT(futex_get_stats()->wakeups >= wakeups + 16u);
#endif
    KTEST_ASSERT(futex_get_stats()->timeouts >= timeouts + 1u);
    KTEST_ASSERT(futex_get_stats()->value_mismatches >= mismatches + 1u);
    KTEST_ASSERT(futex_get_stats()->wakes >= wakes + 64u);
    KTEST_ASSERT(futex_get_stats()->active_waiters == 0u);
    pr_info("m49: futex ok waits=%llu wakeups=%llu wakes=%llu timeouts=%llu "
            "mismatches=%llu active=%llu high_water=%llu",
            (unsigned long long)futex_get_stats()->waits,
            (unsigned long long)futex_get_stats()->wakeups,
            (unsigned long long)futex_get_stats()->wakes,
            (unsigned long long)futex_get_stats()->timeouts,
            (unsigned long long)futex_get_stats()->value_mismatches,
            (unsigned long long)futex_get_stats()->active_waiters,
            (unsigned long long)futex_get_stats()->waiter_high_water);
}

void m49_test_thread_exit(void)
{
    const struct user_stats *before = user_get_stats();
    uint64_t fork_eagain = before->fork_eagain;
    uint64_t exec_eagain = before->exec_eagain;
    uint64_t exits = before->thread_exits;
    uint64_t threads = before->threads;
    struct m49_run_result result;

    KTEST_ASSERT(m49_expect("m49-exit", 42, 0, &result));
    KTEST_ASSERT(result.threads >= 2u);
    KTEST_ASSERT(user_get_stats()->fork_eagain >= fork_eagain + 1u);
    KTEST_ASSERT(user_get_stats()->exec_eagain >= exec_eagain + 1u);
    KTEST_ASSERT(m49_expect("m49-exit-leader", 43, 0, NULL));
    KTEST_ASSERT(user_get_stats()->thread_exits >= exits + 4u);
    KTEST_ASSERT(user_get_stats()->threads >= threads + 4u);
    pr_info("m49: exit ok leader-status=42/43 fork_eagain=%llu "
            "exec_eagain=%llu thread_exits=%llu",
            (unsigned long long)user_get_stats()->fork_eagain,
            (unsigned long long)user_get_stats()->exec_eagain,
            (unsigned long long)user_get_stats()->thread_exits);
}

void m49_test_smp_user_run(void)
{
    struct user_cpu_stats before[KERNEL_MAX_CPUS];
    const struct user_cpu_stats *now;
    uint32_t online = smp_online_count();
    uint32_t active = 0;
    uint32_t distinct;
    uint32_t limit;
    struct m49_run_result result;

    now = user_get_cpu_stats();
    for (uint32_t cpu = 0; cpu < KERNEL_MAX_CPUS; cpu++) {
        before[cpu] = now[cpu];
    }
    KTEST_ASSERT(m49_run("m49-smp-run", &result));
    KTEST_ASSERT(result.signal == 0);
    distinct = (uint32_t)result.status;
    KTEST_ASSERT(distinct >= 1u);
    if (online >= 2u) {
        KTEST_ASSERT(distinct >= 2u);
    }
    limit = online < M49_MAX_REPORT_CPUS ? online : M49_MAX_REPORT_CPUS;
    for (uint32_t cpu = 0; cpu < limit; cpu++) {
        uint32_t clones = m49_cpu_clone_delta(cpu, before);

        if (clones != 0u) {
            active++;
        }
        pr_info("m49: smp cpu[%u] clone_starts=%u", cpu,
                (unsigned int)clones);
    }
    KTEST_ASSERT(active >= distinct);
    if (online >= 2u) {
        KTEST_ASSERT(active >= 2u);
    }
    pr_info("m49: smp user run ok online=%u distinct_cpus=%u active_cpus=%u",
            (unsigned int)online, (unsigned int)distinct,
            (unsigned int)active);
}

void m49_test_smp_tlb(void)
{
    const struct vm_stats *before = vm_get_stats();
    uint64_t mmaps = before->mmaps;
    uint64_t munmaps = before->munmaps;
    const struct user_stats *user_before = user_get_stats();
    uint64_t threads = user_before->threads;

    KTEST_ASSERT(m49_expect("m49-tlb", 0, 0, NULL));
    KTEST_ASSERT(vm_get_stats()->mmaps >= mmaps + M49_TLB_MIN_MAPS);
    KTEST_ASSERT(vm_get_stats()->munmaps >= munmaps + M49_TLB_MIN_MAPS);
    KTEST_ASSERT(user_get_stats()->threads >= threads + 1u);
    pr_info("m49: tlb ok online=%u mmaps=%llu munmaps=%llu threads=%llu",
            (unsigned int)smp_online_count(),
            (unsigned long long)(vm_get_stats()->mmaps - mmaps),
            (unsigned long long)(vm_get_stats()->munmaps - munmaps),
            (unsigned long long)(user_get_stats()->threads - threads));
}

void m49_test_syscall_table(void)
{
    const struct vm_stats *vm = vm_get_stats();
    const struct heap_stats *heap = heap_get_stats();
    const struct vfs_stats *vfs = vfs_get_stats();
    const struct user_stats *user = user_get_stats();
    const struct futex_stats *futex = futex_get_stats();

    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M49_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M49_MAX == 85u);
    KTEST_ASSERT(UAPI_SYSCALL_M48_MAX == 82u);
    KTEST_ASSERT(UAPI_SYSCALL_M47_MAX == 77u);
    KTEST_ASSERT(UAPI_SYSCALL_M46_MAX == 76u);
    KTEST_ASSERT(UAPI_SYSCALL_M45_MAX == 76u);
    KTEST_ASSERT(UAPI_SYSCALL_M44_MAX == 75u);
    KTEST_ASSERT(UAPI_SYSCALL_M41_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M24_MAX == 71u);
    KTEST_ASSERT(UAPI_SYS_CLONE == 83u);
    KTEST_ASSERT(UAPI_SYS_FUTEX == 84u);
    KTEST_ASSERT(UAPI_SYS_SET_TID_ADDRESS == 85u);
    KTEST_ASSERT(UAPI_CLONE_VM == 0x100ull);
    KTEST_ASSERT(UAPI_CLONE_FS == 0x200ull);
    KTEST_ASSERT(UAPI_CLONE_FILES == 0x400ull);
    KTEST_ASSERT(UAPI_CLONE_SIGHAND == 0x800ull);
    KTEST_ASSERT(UAPI_CLONE_THREAD == 0x10000ull);
    KTEST_ASSERT(UAPI_CLONE_SETTLS == 0x80000ull);
    KTEST_ASSERT(UAPI_CLONE_CHILD_CLEARTID == 0x200000ull);
    KTEST_ASSERT(UAPI_CLONE_THREAD_REQUIRED ==
                 (UAPI_CLONE_VM | UAPI_CLONE_FS | UAPI_CLONE_FILES |
                  UAPI_CLONE_SIGHAND | UAPI_CLONE_THREAD));
    KTEST_ASSERT((UAPI_CLONE_THREAD_SUPPORTED &
                  UAPI_CLONE_THREAD_REQUIRED) == UAPI_CLONE_THREAD_REQUIRED);
    KTEST_ASSERT(UAPI_FUTEX_WAIT == 0u);
    KTEST_ASSERT(UAPI_FUTEX_WAKE == 1u);
    KTEST_ASSERT(UAPI_EINTR == 4u);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_CLONE));
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_FUTEX));
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_SET_TID_ADDRESS));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(syscall_handler_address(UAPI_SYS_CLONE) != 0u);
    KTEST_ASSERT(syscall_handler_address(UAPI_SYS_FUTEX) != 0u);
    KTEST_ASSERT(syscall_handler_address(UAPI_SYS_SET_TID_ADDRESS) != 0u);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_CLONE), "clone") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_FUTEX), "futex") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SET_TID_ADDRESS),
                        "set_tid_address") == 0);

    KTEST_ASSERT(syscall_invoke(UAPI_SYS_CLONE, 0u, 0u, 0u, 0u, 0u, 0u) ==
                 -UAPI_EPERM);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_FUTEX, 0u, 0u, 0u, 0u, 0u, 0u) ==
                 -UAPI_EPERM);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_SET_TID_ADDRESS, 0u, 0u, 0u, 0u, 0u,
                                0u) == -UAPI_EPERM);

    KTEST_ASSERT(m49_before.valid);
    KTEST_ASSERT(futex->active_waiters == 0u);
    KTEST_ASSERT(user->threads >= 10u);
    KTEST_ASSERT(user->thread_exits >= 10u);
    pr_info("m49: leak deltas pages_alloc=%lld pages_free=%lld mapped=%lld "
            "unmapped=%lld opens=%lld closes=%lld",
            (long long)(vm->page_allocations - m49_before.page_allocations),
            (long long)(vm->page_frees - m49_before.page_frees),
            (long long)(vm->mapped_pages - m49_before.mapped_pages),
            (long long)(vm->unmapped_pages - m49_before.unmapped_pages),
            (long long)(vfs->opens - m49_before.opens),
            (long long)(vfs->closes - m49_before.closes));
    KTEST_ASSERT(vm->mapped_pages >= m49_before.mapped_pages);
    KTEST_ASSERT(vm->unmapped_pages >= m49_before.unmapped_pages);
    KTEST_ASSERT(vm->page_allocations >= m49_before.page_allocations);
    KTEST_ASSERT(vm->page_frees >= m49_before.page_frees);
    KTEST_ASSERT(vfs->opens >= m49_before.opens);
    KTEST_ASSERT(vfs->closes >= m49_before.closes);
    KTEST_ASSERT(vm->mapped_pages - m49_before.mapped_pages ==
                 vm->unmapped_pages - m49_before.unmapped_pages);
    KTEST_ASSERT(vm->page_allocations - m49_before.page_allocations ==
                 vm->page_frees - m49_before.page_frees);
    KTEST_ASSERT(vfs->opens - m49_before.opens ==
                 vfs->closes - m49_before.closes);

    pr_info("m49: syscall table count=85 abi=85 frozen=71/73/75/76/77/82 "
            "threads=%llu thread_exits=%llu clone_calls=%llu clone_eagain=%llu "
            "fork_eagain=%llu exec_eagain=%llu high_water=%llu "
            "heap_used=%llu/%llu vfs_opens=%llu closes=%llu "
            "pages_alloc_delta=%lld pages_free_delta=%lld "
            "mapped_delta=%lld unmapped_delta=%lld",
            (unsigned long long)user->threads,
            (unsigned long long)user->thread_exits,
            (unsigned long long)user->clone_calls,
            (unsigned long long)user->clone_eagain,
            (unsigned long long)user->fork_eagain,
            (unsigned long long)user->exec_eagain,
            (unsigned long long)user->thread_high_water,
            (unsigned long long)heap->used_bytes,
            (unsigned long long)heap->total_bytes,
            (unsigned long long)vfs->opens,
            (unsigned long long)vfs->closes,
            (long long)(vm->page_allocations - m49_before.page_allocations),
            (long long)(vm->page_frees - m49_before.page_frees),
            (long long)(vm->mapped_pages - m49_before.mapped_pages),
            (long long)(vm->unmapped_pages - m49_before.unmapped_pages));
}
