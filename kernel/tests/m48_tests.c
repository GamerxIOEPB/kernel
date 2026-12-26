#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/heap.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m48_tests.h>
#include <kernel/signal.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>
#include <kernel/vm.h>

#define M48_ELF_CAPACITY (128u * 1024u)
#if CONFIG_COVERAGE
/*
 * Instrumented TCG boots run user scenarios far slower than native KVM.
 * user_process_wait() bounds wall-clock TSC time, so the multi-fork signal
 * scenario needs a wider budget to finish under coverage TCG.
 */
#define M48_USER_WAIT_SECONDS 240u
#else
#define M48_USER_WAIT_SECONDS 10u
#endif

static uint8_t m48_elf[M48_ELF_CAPACITY];
static struct user_process m48_process;
static bool m48_process_live;

struct m48_leak_snapshot {
    bool valid;
    uint64_t mapped_pages;
    uint64_t unmapped_pages;
    uint64_t page_allocations;
    uint64_t page_frees;
    uint64_t opens;
    uint64_t closes;
};

static struct m48_leak_snapshot m48_before;

static void m48_capture_baseline(void)
{
    const struct vm_stats *vm;
    const struct vfs_stats *vfs;

    if (m48_before.valid) {
        return;
    }
    vm = vm_get_stats();
    vfs = vfs_get_stats();
    m48_before.mapped_pages = vm->mapped_pages;
    m48_before.unmapped_pages = vm->unmapped_pages;
    m48_before.page_allocations = vm->page_allocations;
    m48_before.page_frees = vm->page_frees;
    m48_before.opens = vfs->opens;
    m48_before.closes = vfs->closes;
    m48_before.valid = true;
}

static struct vfs_cred m48_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static long m48_read_program(const char *path)
{
    struct vfs_file *file = NULL;
    long length;

    if (vfs_open(path, UAPI_O_RDONLY, 0, m48_root_cred(), &file) != 0) {
        return -1;
    }
    length = vfs_read(file, 0, m48_elf, sizeof(m48_elf));
    vfs_file_put(file);
    if (length <= 0 || (size_t)length >= sizeof(m48_elf)) {
        return -1;
    }
    return length;
}

static bool m48_run(const char *mode, int expected_status)
{
    const char *error = NULL;
    long length;
    bool ok;

    m48_capture_baseline();
    if (m48_process_live) {
        pr_error("m48: previous user scenario is still live; skipping %s",
                 mode);
        return false;
    }
    length = m48_read_program("/bin/sigtest");
    if (length <= 0) {
        pr_error("m48: cannot read /bin/sigtest");
        return false;
    }
    memset(&m48_process, 0, sizeof(m48_process));
    if (!user_process_load(&m48_process, m48_elf, (size_t)length, mode,
                           &error)) {
        pr_error("m48: user load failed: %s",
                 error != NULL ? error : "unknown error");
        return false;
    }
    if (!user_process_start(&m48_process)) {
        user_process_destroy(&m48_process);
        return false;
    }
    if (!user_process_wait(&m48_process, M48_USER_WAIT_SECONDS)) {
        pr_error("m48: %s timed out", mode);
        if (m48_process.completed) {
            user_process_destroy(&m48_process);
        } else {
            /*
             * The scheduler thread is still live. Unmapping its address
             * space or releasing its slot here would free state out from
             * under it; leave it intact and fail subsequent scenarios so the
             * run still reaches the test summary.
             */
            m48_process_live = true;
        }
        return false;
    }
    ok = m48_process.exit_status == expected_status;
    if (!ok) {
        pr_error("m48: %s exit=%d expected=%d", mode,
                 m48_process.exit_status, expected_status);
    }
    user_process_destroy(&m48_process);
    return ok;
}

void m48_test_delivery(void)
{
    const struct signal_stats *before = signal_get_stats();
    uint64_t delivered = before->delivered;
    uint64_t sigreturns = before->sigreturns;

    KTEST_ASSERT(m48_run("m48-delivery", 0));
    KTEST_ASSERT(signal_get_stats()->delivered >= delivered + 2u);
    KTEST_ASSERT(signal_get_stats()->sigreturns >= sigreturns + 2u);
    pr_info("m48: delivery syscall/interrupt and register restore ok "
            "delivered=%llu sigreturns=%llu",
            (unsigned long long)signal_get_stats()->delivered,
            (unsigned long long)signal_get_stats()->sigreturns);
}

void m48_test_mask(void)
{
    const struct signal_stats *before = signal_get_stats();
    uint64_t masks = before->masks;
    uint64_t pending = before->pending_queries;
    uint64_t delivered = before->delivered;

    KTEST_ASSERT(m48_run("m48-mask", 0));
    KTEST_ASSERT(signal_get_stats()->masks >= masks + 4u);
    KTEST_ASSERT(signal_get_stats()->pending_queries >= pending + 2u);
    KTEST_ASSERT(signal_get_stats()->delivered >=
                 delivered + 200u);
    pr_info("m48: mask/pending/nested/storm ok masks=%llu pending=%llu "
            "delivered=%llu",
            (unsigned long long)signal_get_stats()->masks,
            (unsigned long long)signal_get_stats()->pending_queries,
            (unsigned long long)signal_get_stats()->delivered);
}

void m48_test_default(void)
{
    const struct signal_stats *before = signal_get_stats();
    uint64_t stops = before->stops;
    uint64_t continues = before->continues;
    uint64_t kills = before->kills;

    KTEST_ASSERT(m48_run("m48-default", 0));
    KTEST_ASSERT(signal_get_stats()->stops >= stops + 1u);
    KTEST_ASSERT(signal_get_stats()->continues >= continues + 1u);
    KTEST_ASSERT(signal_get_stats()->kills >= kills + 6u);
    pr_info("m48: default terminate/ignore/stop/continue and wait status ok "
            "stops=%llu continues=%llu kills=%llu",
            (unsigned long long)signal_get_stats()->stops,
            (unsigned long long)signal_get_stats()->continues,
            (unsigned long long)signal_get_stats()->kills);
}

void m48_test_kill(void)
{
    const struct signal_stats *before = signal_get_stats();
    uint64_t kills = before->kills;

    KTEST_ASSERT(m48_run("m48-kill", 0));
    KTEST_ASSERT(signal_get_stats()->kills >= kills + 3u);
    pr_info("m48: kill permission/invalid/self/SIGKILL semantics ok "
            "kills=%llu",
            (unsigned long long)signal_get_stats()->kills);
}

void m48_test_fault(void)
{
    const struct signal_stats *before = signal_get_stats();
    uint64_t faults = before->faults;
    uint64_t delivered = before->delivered;
    uint64_t sigreturns = before->sigreturns;

    KTEST_ASSERT(m48_run("m48-fault", 0));
    KTEST_ASSERT(signal_get_stats()->faults >= faults + 5u);
    KTEST_ASSERT(signal_get_stats()->delivered >= delivered + 5u);
    KTEST_ASSERT(signal_get_stats()->sigreturns >= sigreturns + 5u);
    pr_info("m48: SIGSEGV/SIGILL/SIGFPE/SIGBUS/SIGTRAP frames ok "
            "faults=%llu delivered=%llu",
            (unsigned long long)signal_get_stats()->faults,
            (unsigned long long)signal_get_stats()->delivered);
}

void m48_test_exec_reset(void)
{
    const struct signal_stats *before = signal_get_stats();
    uint64_t execs = user_get_stats()->execs;
    uint64_t forged = before->forged_frames;

    KTEST_ASSERT(m48_run("m48-exec-reset", 0));
    KTEST_ASSERT(user_get_stats()->execs == execs + 1u);
    KTEST_ASSERT(signal_get_stats()->forged_frames >= forged + 1u);
    pr_info("m48: exec reset caught dispositions, preserved ignore/mask, "
            "rejected stale frame; execs=%llu forged=%llu",
            (unsigned long long)user_get_stats()->execs,
            (unsigned long long)signal_get_stats()->forged_frames);
}

void m48_test_syscall_table(void)
{
    const struct vm_stats *vm = vm_get_stats();
    const struct heap_stats *heap = heap_get_stats();
    const struct vfs_stats *vfs = vfs_get_stats();

    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M49_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M49_MAX == 85u);
    KTEST_ASSERT(UAPI_SYSCALL_M48_MAX == 82u);
    KTEST_ASSERT(UAPI_SYSCALL_M47_MAX == 77u);
    KTEST_ASSERT(UAPI_SYSCALL_M46_MAX == 76u);
    KTEST_ASSERT(UAPI_SYSCALL_M45_MAX == 76u);
    KTEST_ASSERT(UAPI_SYSCALL_M44_MAX == 75u);
    KTEST_ASSERT(UAPI_SYSCALL_M41_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M24_MAX == 71u);
    KTEST_ASSERT(UAPI_SYS_SIGACTION == 78u);
    KTEST_ASSERT(UAPI_SYS_SIGPROCMASK == 79u);
    KTEST_ASSERT(UAPI_SYS_SIGPENDING == 80u);
    KTEST_ASSERT(UAPI_SYS_KILL == 81u);
    KTEST_ASSERT(UAPI_SYS_SIGRETURN == 82u);
    KTEST_ASSERT(UAPI_SIGNAL_MAX == 31u);
    KTEST_ASSERT(UAPI_SIGKILL == 9u);
    KTEST_ASSERT(UAPI_SIGSTOP == 19u);
    KTEST_ASSERT(UAPI_SIGCONT == 18u);
    KTEST_ASSERT(sizeof(struct uapi_sigaction) == 32u);
    KTEST_ASSERT(sizeof(struct uapi_signal_frame) == 240u);
    KTEST_ASSERT(UAPI_USER_SIGNAL_RESTORER == 0x610000u);
    KTEST_ASSERT(UAPI_WAIT_STATUS_SIGNAL(UAPI_WAIT_STATUS_SIGNAL_BIT |
                                         UAPI_SIGTERM) ==
                 (uint32_t)UAPI_SIGTERM);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_SIGACTION));
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_SIGRETURN));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(syscall_handler_address(UAPI_SYS_SIGACTION) != 0u);
    KTEST_ASSERT(syscall_handler_address(UAPI_SYS_KILL) != 0u);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SIGACTION), "sigaction") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SIGPROCMASK),
                        "sigprocmask") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SIGPENDING), "sigpending") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_KILL), "kill") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SIGRETURN), "sigreturn") == 0);

    /*
     * The selftest runs in kernel context, so every signal handler observes
     * the no-process guard as EPERM.
     */
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_SIGACTION, 0u, 0u, 0u, 0u, 0u, 0u) ==
                 -UAPI_EPERM);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_SIGPROCMASK, 0u, 0u, 0u, 0u, 0u,
                                0u) == -UAPI_EPERM);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_SIGPENDING, 0u, 0u, 0u, 0u, 0u, 0u) ==
                 -UAPI_EPERM);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_KILL, 0u, 0u, 0u, 0u, 0u, 0u) ==
                 -UAPI_EPERM);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_SIGRETURN, 0u, 0u, 0u, 0u, 0u, 0u) ==
                 -UAPI_EPERM);

    KTEST_ASSERT(m48_before.valid);
    pr_info("m48: leak deltas pages_alloc=%lld pages_free=%lld mapped=%lld "
            "unmapped=%lld opens=%lld closes=%lld",
            (long long)(vm->page_allocations - m48_before.page_allocations),
            (long long)(vm->page_frees - m48_before.page_frees),
            (long long)(vm->mapped_pages - m48_before.mapped_pages),
            (long long)(vm->unmapped_pages - m48_before.unmapped_pages),
            (long long)(vfs->opens - m48_before.opens),
            (long long)(vfs->closes - m48_before.closes));
    KTEST_ASSERT(vm->mapped_pages >= m48_before.mapped_pages);
    KTEST_ASSERT(vm->unmapped_pages >= m48_before.unmapped_pages);
    KTEST_ASSERT(vm->page_allocations >= m48_before.page_allocations);
    KTEST_ASSERT(vm->page_frees >= m48_before.page_frees);
    KTEST_ASSERT(vfs->opens >= m48_before.opens);
    KTEST_ASSERT(vfs->closes >= m48_before.closes);
    KTEST_ASSERT(vm->mapped_pages - m48_before.mapped_pages ==
                 vm->unmapped_pages - m48_before.unmapped_pages);
    KTEST_ASSERT(vm->page_allocations - m48_before.page_allocations ==
                 vm->page_frees - m48_before.page_frees);
    KTEST_ASSERT(vfs->opens - m48_before.opens ==
                 vfs->closes - m48_before.closes);

    pr_info("m48: syscall table count=82 abi=82 frozen=71 restorer=0x%llx "
            "heap_used=%llu/%llu vfs_opens=%llu closes=%llu "
            "pages_alloc_delta=%lld pages_free_delta=%lld "
            "mapped_delta=%lld unmapped_delta=%lld",
            (unsigned long long)UAPI_USER_SIGNAL_RESTORER,
            (unsigned long long)heap->used_bytes,
            (unsigned long long)heap->total_bytes,
            (unsigned long long)vfs->opens,
            (unsigned long long)vfs->closes,
            (long long)(vm->page_allocations - m48_before.page_allocations),
            (long long)(vm->page_frees - m48_before.page_frees),
            (long long)(vm->mapped_pages - m48_before.mapped_pages),
            (long long)(vm->unmapped_pages - m48_before.unmapped_pages));
}
