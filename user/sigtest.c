#include <app.h>
#include <userlib.h>

/*
 * M48 signal probe.
 *
 * The kernel runs this image as /bin/sigtest with argv[0] naming the
 * scenario. Each scenario returns zero when its contract holds; any other
 * value is asserted by the M48 kernel test. The same binary is the exec
 * target, so the exec-reset checks run in a fresh image without a second
 * build target.
 */

#define M48_STORM_ITERATIONS 200u
#define M48_STOP_YIELDS 500u

#define M48_MAGIC_R8  0x8888888888888808ull
#define M48_MAGIC_R9  0x9999999999999909ull
#define M48_MAGIC_R10 0xaaaaaaaaaaaaaa10ull
#define M48_MAGIC_R12 0xcccccccccccccc12ull
#define M48_MAGIC_R13 0xdddddddddddddd13ull
#define M48_MAGIC_R14 0xeeeeeeeeeeeeee14ull
#define M48_MAGIC_R15 0xffffffffffffff15ull
#define M48_MAGIC_RBX 0xbbbbbbbbbbbbbb0bull
#define M48_MAGIC_RBP 0x99999999999999b0ull

static volatile uint64_t m48_handler_hits;
static volatile uint64_t m48_last_signo;
static volatile uint64_t m48_last_frame;
static volatile uint64_t m48_frame_magic_ok;
static volatile int m48_nested_kill_result;
static volatile uint64_t m48_nested_mask_ok;
static volatile uint64_t m48_nested_pending_ok;
static volatile uint64_t m48_fault_resume;
static volatile uint64_t m48_fault_hits;
static volatile uint64_t m48_stale_result;
static volatile int m48_nested_enabled;
static char m48_handler_stack;

static volatile uint64_t m48_handler_rsp;
__attribute__((used)) static volatile uint64_t m48_probe_mask;
__attribute__((used)) static volatile uint64_t m48_probe_regs[10];

static int m48_streq(const char *left, const char *right)
{
    if (left == NULL || right == NULL) {
        return 0;
    }
    while (*left != '\0' && *left == *right) {
        left++;
        right++;
    }
    return *left == *right;
}

static long m48_install(int signal, uint64_t handler, uint64_t mask)
{
    struct uapi_sigaction action;

    action.handler = handler;
    action.mask = mask;
    action.flags = 0;
    action.reserved = 0;
    return user_sigaction(signal, &action, NULL);
}

static long m48_query_mask(uint64_t *mask)
{
    return user_sigprocmask(UAPI_SIG_SETMASK, NULL, mask);
}

static void m48_signal_body(int signo);

/*
 * The trampoline enters with the restorer address at [rsp]. Save the exact
 * entry stack pointer, then jump to the C body. The body returns directly to
 * the restorer, which invokes sigreturn with the frame address.
 */
__attribute__((naked, no_stack_protector, used)) static void
m48_signal_entry(void)
{
    __asm__ volatile("mov %rsp, m48_handler_rsp(%rip)\n\t"
                     "jmp m48_signal_body\n\t");
}

__attribute__((used, noinline)) void m48_signal_body(int signo)
{
    struct uapi_signal_frame *frame =
        (struct uapi_signal_frame *)(uintptr_t)(m48_handler_rsp + 8u);

    m48_handler_hits++;
    m48_last_signo = (uint64_t)signo;
    m48_last_frame = (uint64_t)(uintptr_t)frame;
    m48_frame_magic_ok =
        frame->magic == UAPI_SIGNAL_FRAME_MAGIC &&
        frame->signal == (uint64_t)signo ? 1u : 0u;

    if (signo == UAPI_SIGUSR1 && m48_nested_enabled) {
        uint64_t mask = 0;
        uint64_t pending = 0;

        m48_nested_mask_ok = 0;
        m48_nested_pending_ok = 0;
        if (m48_query_mask(&mask) == 0 &&
            (mask & UAPI_SIGNAL_BIT(UAPI_SIGUSR2)) != 0) {
            m48_nested_mask_ok = 1;
        }
        m48_nested_kill_result =
            (int)user_kill((long)user_getpid(), UAPI_SIGUSR2);
        /*
         * Only the nested-mask scenario installs a SIGUSR2 handler. In other
         * scenarios this is a harmless self-signal with default action.
         */
        if (user_sigpending(&pending) == 0 &&
            (pending & UAPI_SIGNAL_BIT(UAPI_SIGUSR2)) != 0) {
            m48_nested_pending_ok = 1;
        }
    }

    if (m48_fault_resume != 0) {
        m48_fault_hits++;
        frame->rip = m48_fault_resume;
        frame->rax = 0;
    }
    (void)m48_handler_stack;
}

static void m48_register_probe(void);

/*
 * Load distinct values into every register the syscall ABI preserves, then
 * unblock SIGUSR1. The kernel delivers the pending signal at syscall return,
 * the C handler runs, sigreturn restores this frame, and the stores below
 * record what actually came back.
 */
__attribute__((naked, no_stack_protector, used)) static void
m48_register_probe(void)
{
    __asm__ volatile(
        "push %rbx\n\t"
        "push %rbp\n\t"
        "push %r12\n\t"
        "push %r13\n\t"
        "push %r14\n\t"
        "push %r15\n\t"
        "movabs $0x8888888888888808, %r8\n\t"
        "movabs $0x9999999999999909, %r9\n\t"
        "movabs $0xaaaaaaaaaaaaaa10, %r10\n\t"
        "movabs $0xcccccccccccccc12, %r12\n\t"
        "movabs $0xdddddddddddddd13, %r13\n\t"
        "movabs $0xeeeeeeeeeeeeee14, %r14\n\t"
        "movabs $0xffffffffffffff15, %r15\n\t"
        "movabs $0xbbbbbbbbbbbbbb0b, %rbx\n\t"
        "movabs $0x99999999999999b0, %rbp\n\t"
        "mov $1, %edi\n\t"
        "lea m48_probe_mask(%rip), %rsi\n\t"
        "xor %edx, %edx\n\t"
        "mov $79, %eax\n\t"
        "syscall\n\t"
        "mov %rax, m48_probe_regs+72(%rip)\n\t"
        "mov %r8, m48_probe_regs+0(%rip)\n\t"
        "mov %r9, m48_probe_regs+8(%rip)\n\t"
        "mov %r10, m48_probe_regs+16(%rip)\n\t"
        "mov %r12, m48_probe_regs+24(%rip)\n\t"
        "mov %r13, m48_probe_regs+32(%rip)\n\t"
        "mov %r14, m48_probe_regs+40(%rip)\n\t"
        "mov %r15, m48_probe_regs+48(%rip)\n\t"
        "mov %rbx, m48_probe_regs+56(%rip)\n\t"
        "mov %rbp, m48_probe_regs+64(%rip)\n\t"
        "pop %r15\n\t"
        "pop %r14\n\t"
        "pop %r13\n\t"
        "pop %r12\n\t"
        "pop %rbp\n\t"
        "pop %rbx\n\t"
        "ret\n\t");
}

static int m48_probe_regs_ok(void)
{
    return m48_probe_regs[0] == M48_MAGIC_R8 &&
           m48_probe_regs[1] == M48_MAGIC_R9 &&
           m48_probe_regs[2] == M48_MAGIC_R10 &&
           m48_probe_regs[3] == M48_MAGIC_R12 &&
           m48_probe_regs[4] == M48_MAGIC_R13 &&
           m48_probe_regs[5] == M48_MAGIC_R14 &&
           m48_probe_regs[6] == M48_MAGIC_R15 &&
           m48_probe_regs[7] == M48_MAGIC_RBX &&
           m48_probe_regs[8] == M48_MAGIC_RBP &&
           m48_probe_regs[9] == 0u;
}

static int m48_delivery(void)
{
    const long self = user_getpid();
    const uint64_t bit = UAPI_SIGNAL_BIT(UAPI_SIGUSR1);
    uint64_t mask = 0;
    volatile uint64_t *shared;
    long pid;
    int status = -1;
    int fd;

    if (m48_install(UAPI_SIGUSR1, (uint64_t)(uintptr_t)m48_signal_entry,
                    0) != 0) {
        return 1;
    }
    if (user_sigprocmask(UAPI_SIG_BLOCK, &bit, NULL) != 0) {
        return 2;
    }
    if (user_kill(self, UAPI_SIGUSR1) != 0) {
        return 3;
    }
    if (m48_handler_hits != 0) {
        return 4;
    }
    m48_probe_mask = bit;
    m48_register_probe();
    if (m48_handler_hits != 1 || !m48_frame_magic_ok ||
        !m48_probe_regs_ok()) {
        return 5;
    }
    if (m48_query_mask(&mask) != 0 || (mask & bit) != 0) {
        return 6;
    }

    /*
     * Interrupt-return delivery: the child spins in user code while the
     * parent signals it, so delivery happens on a timer-interrupt return
     * rather than at syscall return. The handler is inherited from the
     * parent, and shared memory publishes when the child is ready.
     */
    fd = (int)user_memfd_create("m48sig", 4096);
    if (fd < 0) {
        return 7;
    }
    shared = user_mmap(NULL, 4096, UAPI_PROT_READ | UAPI_PROT_WRITE,
                       UAPI_MAP_SHARED, fd, 0);
    if (shared == UAPI_MAP_FAILED) {
        user_close(fd);
        return 8;
    }
    shared[0] = 0;
    m48_handler_hits = 0;
    pid = user_fork();
    if (pid < 0) {
        user_munmap((void *)shared, 4096);
        user_close(fd);
        return 9;
    }
    if (pid == 0) {
        shared[0] = 1;
        for (volatile uint64_t spin = 0;
             spin < 100000000u && m48_handler_hits == 0; spin++) {
        }
        user_exit(m48_handler_hits != 0 ? 0 : 3);
    }
    for (unsigned int i = 0; i < 100000u && shared[0] == 0; i++) {
        user_yield();
    }
    if (shared[0] == 0) {
        return 10;
    }
    if (user_kill(pid, UAPI_SIGUSR1) != 0) {
        return 11;
    }
    if (user_waitpid(pid, &status, 0) != pid || status != 0) {
        return 12;
    }
    if (m48_handler_hits != 0) {
        return 13;
    }
    user_munmap((void *)shared, 4096);
    user_close(fd);
    return 0;
}

static int m48_mask(void)
{
    const long self = user_getpid();
    const uint64_t usr1 = UAPI_SIGNAL_BIT(UAPI_SIGUSR1);
    const uint64_t usr2 = UAPI_SIGNAL_BIT(UAPI_SIGUSR2);
    uint64_t mask = 0;
    uint64_t pending = 0;

    if (m48_install(UAPI_SIGUSR1, (uint64_t)(uintptr_t)m48_signal_entry,
                    usr2) != 0 ||
        m48_install(UAPI_SIGUSR2, (uint64_t)(uintptr_t)m48_signal_entry,
                    0) != 0) {
        return 1;
    }
    m48_nested_enabled = 1;
    if (user_sigprocmask(UAPI_SIG_BLOCK, &usr1, NULL) != 0) {
        return 2;
    }
    if (user_kill(self, UAPI_SIGUSR1) != 0 ||
        user_kill(self, UAPI_SIGUSR1) != 0) {
        return 3;
    }
    if (user_sigpending(&pending) != 0 || (pending & usr1) == 0 ||
        m48_handler_hits != 0) {
        return 4;
    }
    m48_handler_hits = 0;
    if (user_sigprocmask(UAPI_SIG_UNBLOCK, &usr1, NULL) != 0) {
        return 5;
    }
    /*
     * The unblock queues SIGUSR1; the handler self-raises SIGUSR2 into its
     * per-handler mask so the pending query observes it. Delivery of the
     * nested SIGUSR2 can happen at a later timer-interrupt return, so require
     * at least one handler invocation here and let the yield below prove the
     * nested delivery completed. Exactly one is not required: an interrupt
     * may already have delivered SIGUSR2 before this check.
     */
    if (m48_handler_hits < 1 || m48_nested_mask_ok != 1 ||
        m48_nested_kill_result != 0 || m48_nested_pending_ok != 1) {
        return 6;
    }
    if (user_yield() != 0 || m48_handler_hits < 2) {
        return 7;
    }
    if (user_sigpending(&pending) != 0 || (pending & usr2) != 0) {
        return 8;
    }
    if (m48_query_mask(&mask) != 0 || (mask & (usr1 | usr2)) != 0) {
        return 9;
    }

    /*
     * Storm: every self-kill delivers at syscall return. Coalescing is
     * allowed, but each kill must be observed by the time the next syscall
     * returns, so the count must not stall. Nested delivery is disabled so
     * the count is exactly one handler invocation per kill.
     */
    m48_nested_enabled = 0;
    m48_handler_hits = 0;
    for (unsigned int i = 0; i < M48_STORM_ITERATIONS; i++) {
        if (user_kill(self, UAPI_SIGUSR1) != 0) {
            return 10;
        }
    }
    if (m48_handler_hits != M48_STORM_ITERATIONS) {
        return 11;
    }
    return 0;
}

static int m48_default(void)
{
    long pid;
    long resumer;
    int status = -1;

    if (m48_install(UAPI_SIGUSR1, UAPI_SIG_IGN, 0) != 0) {
        return 1;
    }
    if (user_kill(user_getpid(), UAPI_SIGUSR1) != 0 ||
        user_kill(user_getpid(), UAPI_SIGCHLD) != 0 ||
        user_kill(user_getpid(), UAPI_SIGCONT) != 0) {
        return 2;
    }

    /* A signalled child is distinguishable from exit(128 + signal). */
    pid = user_fork();
    if (pid < 0) {
        return 3;
    }
    if (pid == 0) {
        user_kill(user_getpid(), UAPI_SIGTERM);
        user_exit(0);
    }
    if (user_waitpid(pid, &status, 0) != pid ||
        !UAPI_WAIT_STATUS_IS_SIGNALED(status) ||
        UAPI_WAIT_STATUS_SIGNAL(status) != (uint32_t)UAPI_SIGTERM) {
        return 4;
    }

    pid = user_fork();
    if (pid < 0) {
        return 5;
    }
    if (pid == 0) {
        user_exit(128 + UAPI_SIGTERM);
    }
    if (user_waitpid(pid, &status, 0) != pid ||
        UAPI_WAIT_STATUS_IS_SIGNALED(status) ||
        status != 128 + UAPI_SIGTERM) {
        return 6;
    }

    /*
     * SIGSTOP stops the child inside its kill syscall and SIGCONT resumes it.
     * M49 can place the two processes on different CPUs, so a finite burst of
     * continues can finish before the child reaches the stop. A helper process
     * keeps resuming the child until the parent reaps it.
     */
    pid = user_fork();
    if (pid < 0) {
        return 7;
    }
    if (pid == 0) {
        if (user_kill(user_getpid(), UAPI_SIGSTOP) != 0) {
            user_exit(1);
        }
        user_exit(0);
    }
    resumer = user_fork();
    if (resumer < 0) {
        return 8;
    }
    if (resumer == 0) {
        for (;;) {
            if (user_kill(pid, UAPI_SIGCONT) == -UAPI_ESRCH) {
                user_exit(0);
            }
            user_yield();
        }
    }
    if (user_waitpid(pid, &status, 0) != pid || status != 0) {
        (void)user_kill(resumer, UAPI_SIGKILL);
        (void)user_waitpid(resumer, &status, 0);
        return 9;
    }
    if (user_kill(resumer, UAPI_SIGKILL) != 0 ||
        user_waitpid(resumer, &status, 0) != resumer) {
        return 10;
    }
    return 0;
}

static int m48_kill(void)
{
    const long self = user_getpid();
    const uint64_t kill_bit = UAPI_SIGNAL_BIT(UAPI_SIGKILL);
    uint64_t mask = 0;
    struct uapi_sigaction action;
    volatile uint64_t *shared;
    long root_pid;
    long same_pid;
    long pid;
    int status = -1;
    int fd;

    if (m48_install(UAPI_SIGUSR1, (uint64_t)(uintptr_t)m48_signal_entry,
                    0) != 0) {
        return 1;
    }
    if (user_kill(self, 0) != 0 || user_kill(self, UAPI_SIGUSR1) != 0 ||
        m48_handler_hits != 1) {
        return 2;
    }
    if (user_kill(9999, 0) != -UAPI_ESRCH ||
        user_kill(0, UAPI_SIGTERM) != -UAPI_EINVAL ||
        user_kill(-1, UAPI_SIGTERM) != -UAPI_EINVAL ||
        user_kill(self, 32) != -UAPI_EINVAL) {
        return 3;
    }

    action.handler = UAPI_SIG_DFL;
    action.mask = 0;
    action.flags = 0;
    action.reserved = 0;
    if (user_sigaction(UAPI_SIGKILL, &action, NULL) != -UAPI_EINVAL ||
        user_sigaction(UAPI_SIGSTOP, &action, NULL) != -UAPI_EINVAL) {
        return 4;
    }
    if (user_sigprocmask(UAPI_SIG_BLOCK, &kill_bit, NULL) != 0 ||
        m48_query_mask(&mask) != 0 || (mask & kill_bit) != 0) {
        return 5;
    }

    /* An uncatchable SIGKILL still terminates a child. */
    pid = user_fork();
    if (pid < 0) {
        return 6;
    }
    if (pid == 0) {
        uint64_t bit = UAPI_SIGNAL_BIT(UAPI_SIGKILL);

        if (user_sigprocmask(UAPI_SIG_BLOCK, &bit, NULL) != 0) {
            user_exit(1);
        }
        user_kill(user_getpid(), UAPI_SIGKILL);
        user_exit(2);
    }
    if (user_waitpid(pid, &status, 0) != pid ||
        !UAPI_WAIT_STATUS_IS_SIGNALED(status) ||
        UAPI_WAIT_STATUS_SIGNAL(status) != (uint32_t)UAPI_SIGKILL) {
        return 7;
    }

    fd = (int)user_memfd_create("m48kill", 4096);
    if (fd < 0) {
        return 8;
    }
    shared = user_mmap(NULL, 4096, UAPI_PROT_READ | UAPI_PROT_WRITE,
                       UAPI_MAP_SHARED, fd, 0);
    if (shared == UAPI_MAP_FAILED) {
        return 9;
    }
    shared[0] = 0;
    shared[1] = 0;

    /* A root-owned child remains while the parent drops to uid 1234. */
    root_pid = user_fork();
    if (root_pid < 0) {
        return 10;
    }
    if (root_pid == 0) {
        while (shared[0] == 0) {
            user_yield();
        }
        user_exit(0);
    }
    if (user_setuid(1234u) != 0 || user_getuid() != 1234) {
        return 11;
    }
    if (user_kill(root_pid, UAPI_SIGTERM) != -UAPI_EPERM) {
        return 12;
    }
    shared[0] = 1;
    if (user_waitpid(root_pid, &status, 0) != root_pid || status != 0) {
        return 13;
    }

    /* Same-uid signalling is permitted. */
    same_pid = user_fork();
    if (same_pid < 0) {
        return 14;
    }
    if (same_pid == 0) {
        while (shared[1] == 0) {
            user_yield();
        }
        user_exit(0);
    }
    if (user_kill(same_pid, UAPI_SIGTERM) != 0) {
        return 15;
    }
    if (user_waitpid(same_pid, &status, 0) != same_pid ||
        !UAPI_WAIT_STATUS_IS_SIGNALED(status) ||
        UAPI_WAIT_STATUS_SIGNAL(status) != (uint32_t)UAPI_SIGTERM) {
        return 16;
    }
    /* The reaped pid is gone. */
    if (user_kill(same_pid, 0) != -UAPI_ESRCH) {
        return 17;
    }
    return 0;
}

static int m48_trigger_fault(int which) __attribute__((noinline));
static int m48_trigger_fault(int which)
{
    m48_fault_hits = 0;
    m48_fault_resume = (uint64_t)(uintptr_t)&&rescued;

    if (which == UAPI_SIGSEGV) {
        *(volatile uint64_t *)0x1000ull = 0xdeadbeefull;
    } else if (which == UAPI_SIGILL) {
        __asm__ volatile("ud2");
    } else if (which == UAPI_SIGFPE) {
        __asm__ volatile("xor %%edx, %%edx\n\t"
                         "mov $1, %%eax\n\t"
                         "xor %%ecx, %%ecx\n\t"
                         "div %%ecx"
                         :
                         :
                         : "rax", "rcx", "rdx");
    } else if (which == UAPI_SIGBUS) {
        uint64_t address = 0x8000000000000000ull;

        __asm__ volatile("mov (%0), %%rax" : : "r"(address) : "rax");
    } else if (which == UAPI_SIGTRAP) {
        __asm__ volatile("int3");
    }
    m48_fault_resume = 0;
    /*
     * GCC must treat the rescue label as a real jump target. Without this
     * empty asm goto, the optimizer merges the label with the function entry
     * and the handler resumes at the faulting instruction again.
     */
    __asm__ volatile goto("" : : : : rescued);
    return 1;

rescued:
    m48_fault_resume = 0;
    if (m48_fault_hits != 1 || m48_last_signo != (uint64_t)which) {
        return 2;
    }
    return 0;
}

static int m48_fault(void)
{
    static const int signals[] = {
        UAPI_SIGSEGV, UAPI_SIGILL, UAPI_SIGFPE, UAPI_SIGBUS, UAPI_SIGTRAP,
    };
    long pid;
    int status = -1;

    if (m48_install(UAPI_SIGSEGV, (uint64_t)(uintptr_t)m48_signal_entry,
                    0) != 0 ||
        m48_install(UAPI_SIGILL, (uint64_t)(uintptr_t)m48_signal_entry,
                    0) != 0 ||
        m48_install(UAPI_SIGFPE, (uint64_t)(uintptr_t)m48_signal_entry,
                    0) != 0 ||
        m48_install(UAPI_SIGBUS, (uint64_t)(uintptr_t)m48_signal_entry,
                    0) != 0 ||
        m48_install(UAPI_SIGTRAP, (uint64_t)(uintptr_t)m48_signal_entry,
                    0) != 0) {
        return 1;
    }
    for (unsigned int i = 0; i < sizeof(signals) / sizeof(signals[0]); i++) {
        int result = m48_trigger_fault(signals[i]);

        if (result != 0) {
            return 2 + (int)i * 2 + (result == 2 ? 1 : 0);
        }
    }

    /* Default fault action terminates and reports the signal. */
    pid = user_fork();
    if (pid < 0) {
        return 30;
    }
    if (pid == 0) {
        if (m48_install(UAPI_SIGSEGV, UAPI_SIG_DFL, 0) != 0) {
            user_exit(1);
        }
        *(volatile uint64_t *)0x1000ull = 1;
        user_exit(0);
    }
    if (user_waitpid(pid, &status, 0) != pid ||
        !UAPI_WAIT_STATUS_IS_SIGNALED(status) ||
        UAPI_WAIT_STATUS_SIGNAL(status) != (uint32_t)UAPI_SIGSEGV) {
        return 31;
    }
    return 0;
}

static int m48_exec_target(void)
{
    struct uapi_sigaction action;
    uint64_t mask = 0;
    uint64_t block = UAPI_SIGNAL_BIT(UAPI_SIGUSR2);
    long self = user_getpid();
    long forged = -1;

    if (user_sigaction(UAPI_SIGUSR1, NULL, &action) != 0 ||
        action.handler != UAPI_SIG_DFL || action.mask != 0 ||
        action.flags != 0 || action.reserved != 0) {
        return 1;
    }
    if (user_sigaction(UAPI_SIGUSR2, NULL, &action) != 0 ||
        action.handler != UAPI_SIG_IGN) {
        return 2;
    }
    if (m48_query_mask(&mask) != 0 || (mask & block) == 0) {
        return 3;
    }

    /*
     * The exec cleared the active frame. A pre-exec frame pointer, a forged
     * stack frame, and an unaligned pointer are all rejected.
     */
    if (m48_last_frame != 0) {
        forged = user_sigreturn((void *)(uintptr_t)m48_last_frame);
        if (forged != -UAPI_EINVAL) {
            return 4;
        }
    }
    if (user_sigreturn((void *)(uintptr_t)&mask) != -UAPI_EINVAL ||
        user_sigreturn(NULL) != -UAPI_EINVAL) {
        return 5;
    }

    /* Caught dispositions were reset, but delivery still works. */
    m48_handler_hits = 0;
    if (m48_install(UAPI_SIGUSR1, (uint64_t)(uintptr_t)m48_signal_entry,
                    0) != 0 ||
        user_kill(self, UAPI_SIGUSR1) != 0 || m48_handler_hits != 1 ||
        !m48_frame_magic_ok) {
        return 6;
    }
    return 0;
}

static int m48_exec_reset(void)
{
    const char *argv[] = {"m48-exec-target", NULL};
    const char *envp[] = {NULL};
    const long self = user_getpid();
    const uint64_t usr2 = UAPI_SIGNAL_BIT(UAPI_SIGUSR2);
    long result;

    if (m48_install(UAPI_SIGUSR1, (uint64_t)(uintptr_t)m48_signal_entry,
                    0) != 0 ||
        m48_install(UAPI_SIGUSR2, UAPI_SIG_IGN, 0) != 0) {
        return 1;
    }
    m48_handler_hits = 0;
    if (user_kill(self, UAPI_SIGUSR1) != 0 || m48_handler_hits != 1 ||
        m48_last_frame == 0 || !m48_frame_magic_ok) {
        return 2;
    }
    m48_stale_result = (uint64_t)user_sigreturn((void *)(uintptr_t)
                                                    m48_last_frame);
    if ((long)m48_stale_result != -UAPI_EINVAL) {
        return 3;
    }
    if (user_sigprocmask(UAPI_SIG_BLOCK, &usr2, NULL) != 0) {
        return 4;
    }
    result = user_execve("/bin/sigtest", argv, envp);
    return result == 0 ? 0 : 5;
}

int user_main(long argc, char **argv)
{
    if (argc == 0) {
        return 0;
    }
    if (m48_streq(argv[0], "m48-exec-target")) {
        return m48_exec_target();
    }
    if (m48_streq(argv[0], "m48-delivery")) {
        return m48_delivery();
    }
    if (m48_streq(argv[0], "m48-mask")) {
        return m48_mask();
    }
    if (m48_streq(argv[0], "m48-default")) {
        return m48_default();
    }
    if (m48_streq(argv[0], "m48-kill")) {
        return m48_kill();
    }
    if (m48_streq(argv[0], "m48-fault")) {
        return m48_fault();
    }
    if (m48_streq(argv[0], "m48-exec-reset")) {
        return m48_exec_reset();
    }
    return 200;
}
