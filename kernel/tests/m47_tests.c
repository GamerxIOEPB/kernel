#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/heap.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m47_tests.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>
#include <kernel/vm.h>

#define M47_ELF_CAPACITY (128u * 1024u)
#if CONFIG_COVERAGE
/* Instrumented TCG boots run user scenarios far slower than native KVM. */
#define M47_USER_WAIT_SECONDS 60u
#else
#define M47_USER_WAIT_SECONDS 5u
#endif

static uint8_t m47_elf[M47_ELF_CAPACITY];
static struct user_process m47_process;
static bool m47_process_live;

struct m47_leak_snapshot {
    bool valid;
    uint64_t mapped_pages;
    uint64_t unmapped_pages;
    uint64_t page_allocations;
    uint64_t page_frees;
    uint64_t opens;
    uint64_t closes;
};

static struct m47_leak_snapshot m47_before;

/*
 * Capture the VM and descriptor accounting once, before the first M47
 * scenario. The final table test compares against this baseline, so a leaked
 * address space, page, or file reference is visible as a nonzero delta rather
 * than only as a global counter that other tests could mask.
 */
static void m47_capture_baseline(void)
{
    const struct vm_stats *vm;
    const struct vfs_stats *vfs;

    if (m47_before.valid) {
        return;
    }
    vm = vm_get_stats();
    vfs = vfs_get_stats();
    m47_before.mapped_pages = vm->mapped_pages;
    m47_before.unmapped_pages = vm->unmapped_pages;
    m47_before.page_allocations = vm->page_allocations;
    m47_before.page_frees = vm->page_frees;
    m47_before.opens = vfs->opens;
    m47_before.closes = vfs->closes;
    m47_before.valid = true;
}

static struct vfs_cred m47_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static long m47_read_program(const char *path)
{
    struct vfs_file *file = NULL;
    long length;

    if (vfs_open(path, UAPI_O_RDONLY, 0, m47_root_cred(), &file) != 0) {
        return -1;
    }
    length = vfs_read(file, 0, m47_elf, sizeof(m47_elf));
    vfs_file_put(file);
    if (length <= 0 || (size_t)length >= sizeof(m47_elf)) {
        return -1;
    }
    return length;
}

static bool m47_run(const char *mode, int expected_status)
{
    const char *error = NULL;
    long length;
    bool ok;

    m47_capture_baseline();
    if (m47_process_live) {
        pr_error("m47: previous user scenario is still live; skipping %s",
                 mode);
        return false;
    }
    length = m47_read_program("/bin/exectest");
    if (length <= 0) {
        pr_error("m47: cannot read /bin/exectest");
        return false;
    }
    memset(&m47_process, 0, sizeof(m47_process));
    if (!user_process_load(&m47_process, m47_elf, (size_t)length, mode,
                           &error)) {
        pr_error("m47: user load failed: %s",
                 error != NULL ? error : "unknown error");
        return false;
    }
    if (!user_process_start(&m47_process)) {
        user_process_destroy(&m47_process);
        return false;
    }
    if (!user_process_wait(&m47_process, M47_USER_WAIT_SECONDS)) {
        pr_error("m47: %s timed out", mode);
        if (m47_process.completed) {
            user_process_destroy(&m47_process);
        } else {
            /*
             * The scheduler thread is still live. Unmapping its address
             * space or releasing its slot here would free state out from
             * under it; leave it intact and fail subsequent scenarios so the
             * run still reaches the test summary.
             */
            m47_process_live = true;
        }
        return false;
    }
    ok = m47_process.exit_status == expected_status;
    if (!ok) {
        pr_error("m47: %s exit=%d expected=%d", mode,
                 m47_process.exit_status, expected_status);
    }
    user_process_destroy(&m47_process);
    return ok;
}

void m47_test_basic(void)
{
    uint64_t before = user_get_stats()->execs;

    KTEST_ASSERT(m47_run("m47-basic", 0));
    KTEST_ASSERT(user_get_stats()->execs == before + 1u);
    pr_info("m47: basic pid-preserving exec ok execs=%llu",
            (unsigned long long)user_get_stats()->execs);
}

void m47_test_argv_env(void)
{
    KTEST_ASSERT(m47_run("m47-argv", 0));
    KTEST_ASSERT(m47_run("m47-argv-big", 0));
    KTEST_ASSERT(m47_run("m47-argv-empty", 0));
    pr_info("m47: argv/env max=%u/%u string=%u empty-and-over-limit ok",
            (unsigned int)UAPI_EXEC_MAX_ARGS,
            (unsigned int)UAPI_EXEC_MAX_ENV,
            (unsigned int)UAPI_EXEC_MAX_STRING);
}

void m47_test_fd_cloexec(void)
{
    KTEST_ASSERT(m47_run("m47-fd", 0));
    KTEST_ASSERT(m47_run("m47-fd-fail", 0));
    pr_info("m47: descriptor keep/close-on-exec and failed-exec retention ok");
}

void m47_test_failure_atomic(void)
{
    KTEST_ASSERT(m47_run("m47-fail", 0));
    pr_info("m47: missing/malformed/W^X/bad-pointer failures atomic");
}

void m47_test_permissions(void)
{
    struct uapi_stat status;

    KTEST_ASSERT(m47_run("m47-perm", 0));
    KTEST_ASSERT(m47_run("m47-immutable", 0));
    KTEST_ASSERT(vfs_stat("/bin/execmutable", &status, m47_root_cred()) == 0);
    KTEST_ASSERT(status.size == 0u);
    pr_info("m47: execute/root/namespace checks and immutable image ok");
}

void m47_test_syscall_table(void)
{
    const struct vm_stats *vm = vm_get_stats();
    const struct heap_stats *heap = heap_get_stats();
    const struct user_stats *user = user_get_stats();
    const struct vfs_stats *vfs = vfs_get_stats();

    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M49_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M47_MAX == 77u);
    KTEST_ASSERT(UAPI_SYSCALL_M46_MAX == 76u);
    KTEST_ASSERT(UAPI_SYSCALL_M45_MAX == 76u);
    KTEST_ASSERT(UAPI_SYSCALL_M44_MAX == 75u);
    KTEST_ASSERT(UAPI_SYSCALL_M41_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M24_MAX == 71u);
    KTEST_ASSERT(UAPI_SYS_EXECVE == 77u);
    KTEST_ASSERT(UAPI_O_CLOEXEC == 0x80000u);
    KTEST_ASSERT(UAPI_EXEC_MAX_ARGS == 16u);
    KTEST_ASSERT(UAPI_EXEC_MAX_ENV == 16u);
    KTEST_ASSERT(UAPI_EXEC_MAX_STRING == 128u);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_EXECVE));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(syscall_handler_address(UAPI_SYS_EXECVE) != 0u);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_EXECVE), "execve") == 0);

    /*
     * The selftest runs in kernel context, so the handler's first guard is
     * observably EPERM. This exercises dispatch/CFI without a user frame.
     */
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_EXECVE, 0u, 0u, 0u, 0u, 0u, 0u) ==
                 -UAPI_EPERM);

    KTEST_ASSERT(m47_before.valid);
    KTEST_ASSERT(vm->mapped_pages >= m47_before.mapped_pages);
    KTEST_ASSERT(vm->unmapped_pages >= m47_before.unmapped_pages);
    KTEST_ASSERT(vm->page_allocations >= m47_before.page_allocations);
    KTEST_ASSERT(vm->page_frees >= m47_before.page_frees);
    KTEST_ASSERT(vfs->opens >= m47_before.opens);
    KTEST_ASSERT(vfs->closes >= m47_before.closes);
    /*
     * Exec builds and tears down one address space per success or failure.
     * Over the whole M47 section every mapping must be undone, every managed
     * page must be freed, and every file opened by the test or the exec path
     * must be closed. Comparing deltas rather than absolute totals keeps the
     * check independent of earlier milestones while still exposing a leak.
     */
    KTEST_ASSERT(vm->mapped_pages - m47_before.mapped_pages ==
                 vm->unmapped_pages - m47_before.unmapped_pages);
    KTEST_ASSERT(vm->page_allocations - m47_before.page_allocations ==
                 vm->page_frees - m47_before.page_frees);
    KTEST_ASSERT(vfs->opens - m47_before.opens ==
                 vfs->closes - m47_before.closes);

    pr_info("m47: leak check pages_before=%llu/%llu pages_after=%llu/%llu "
            "alloc_before=%llu free_before=%llu alloc_after=%llu "
            "free_after=%llu opens_before=%llu closes_before=%llu "
            "opens_after=%llu closes_after=%llu",
            (unsigned long long)m47_before.mapped_pages,
            (unsigned long long)m47_before.unmapped_pages,
            (unsigned long long)vm->mapped_pages,
            (unsigned long long)vm->unmapped_pages,
            (unsigned long long)m47_before.page_allocations,
            (unsigned long long)m47_before.page_frees,
            (unsigned long long)vm->page_allocations,
            (unsigned long long)vm->page_frees,
            (unsigned long long)m47_before.opens,
            (unsigned long long)m47_before.closes,
            (unsigned long long)vfs->opens,
            (unsigned long long)vfs->closes);
    pr_info("m47: syscall table count=77 abi=77 frozen=71 "
            "user_execs=%llu pages=%llu/%llu heap_used=%llu/%llu "
            "vfs_opens=%llu closes=%llu",
            (unsigned long long)user->execs,
            (unsigned long long)vm->mapped_pages,
            (unsigned long long)vm->unmapped_pages,
            (unsigned long long)heap->used_bytes,
            (unsigned long long)heap->total_bytes,
            (unsigned long long)vfs->opens,
            (unsigned long long)vfs->closes);
}
