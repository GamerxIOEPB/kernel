#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/atomic.h>
#include <kernel/cpu.h>
#include <kernel/exceptions.h>
#include <kernel/io.h>
#include <kernel/log.h>
#include <kernel/panic.h>
#include <kernel/sched.h>
#include <kernel/signal.h>
#include <kernel/stack_protector.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vm.h>

#define SIGNAL_USER_CODE_SELECTOR 0x23u
#define SIGNAL_USER_DATA_SELECTOR 0x1Bu
#define SIGNAL_RED_ZONE 128ull
#define SIGNAL_FRAME_ALIGNMENT 16ull

enum signal_default_action {
    SIGNAL_DEFAULT_TERMINATE = 0,
    SIGNAL_DEFAULT_IGNORE,
    SIGNAL_DEFAULT_STOP,
    SIGNAL_DEFAULT_CONTINUE,
};

static struct signal_stats statistics;

const struct signal_stats *signal_get_stats(void)
{
    return &statistics;
}

static bool signal_supported(int signal)
{
    return signal > 0 && signal <= (int)UAPI_SIGNAL_MAX &&
           (UAPI_SIGNAL_SUPPORTED_MASK &
            UAPI_SIGNAL_BIT((unsigned int)signal)) != 0;
}

static uint64_t signal_sanitize_mask(uint64_t mask)
{
    return mask & UAPI_SIGNAL_SUPPORTED_MASK &
           ~USER_SIGNAL_KILL_MASK;
}

static enum signal_default_action signal_default_action(int signal)
{
    switch (signal) {
    case UAPI_SIGSTOP:
        return SIGNAL_DEFAULT_STOP;
    case UAPI_SIGCONT:
        return SIGNAL_DEFAULT_CONTINUE;
    case UAPI_SIGCHLD:
        return SIGNAL_DEFAULT_IGNORE;
    default:
        return SIGNAL_DEFAULT_TERMINATE;
    }
}

int user_signal_from_exception(uint64_t vector)
{
    switch (vector) {
    case EXC_DEBUG:
    case EXC_BREAKPOINT:
        return UAPI_SIGTRAP;
    case EXC_INVALID_OPCODE:
        return UAPI_SIGILL;
    case EXC_DIVIDE_ERROR:
        return UAPI_SIGFPE;
    case EXC_GENERAL_PROTECTION:
    case EXC_ALIGNMENT_CHECK:
        /*
         * This kernel's user contract reports protection/alignment faults
         * that are not page faults as SIGBUS. Page faults remain SIGSEGV.
         */
        return UAPI_SIGBUS;
    case EXC_PAGE_FAULT:
        return UAPI_SIGSEGV;
    default:
        return 0;
    }
}

static bool signal_interrupts_enabled(void)
{
    return (cpu_read_rflags() & 0x200ull) != 0;
}

static void signal_restore_interrupts(bool enabled)
{
    if (enabled) {
        interrupts_enable();
    } else {
        interrupts_disable();
    }
}

static int signal_next(uint64_t pending)
{
    uint64_t deliverable = pending & UAPI_SIGNAL_SUPPORTED_MASK;

    if ((deliverable & UAPI_SIGNAL_BIT(UAPI_SIGKILL)) != 0) {
        return UAPI_SIGKILL;
    }
    if ((deliverable & UAPI_SIGNAL_BIT(UAPI_SIGSTOP)) != 0) {
        return UAPI_SIGSTOP;
    }
    for (int signal = 1; signal <= (int)UAPI_SIGNAL_MAX; signal++) {
        if ((deliverable & UAPI_SIGNAL_BIT((unsigned int)signal)) != 0) {
            return signal;
        }
    }
    return 0;
}

static void signal_consume(struct user_process *process, int signal)
{
    if (process == NULL || signal <= 0) {
        return;
    }
    atomic_fetch_and(&process->signal_pending,
                     ~UAPI_SIGNAL_BIT((unsigned int)signal));
}

/*
 * Block the current process until SIGCONT or SIGKILL arrives. The process
 * keeps its scheduler slot and yields, so the wait is visible to timers and
 * to kill() from another process or CPU.
 */
static void signal_stop_wait(struct user_process *process)
{
    bool interrupts_were_enabled = signal_interrupts_enabled();

    atomic_store_release(&process->signal_stopped, true);
    statistics.stops++;
    pr_info("signal: pid=%d stopped", process->pid);

    interrupts_enable();
    while (atomic_load_acquire(&process->signal_stopped)) {
        uint64_t pending = atomic_load_acquire(&process->signal_pending);

        if ((pending & UAPI_SIGNAL_BIT(UAPI_SIGKILL)) != 0) {
            signal_restore_interrupts(interrupts_were_enabled);
            user_exit_from_signal(UAPI_SIGKILL);
        }
        sched_yield();
    }
    signal_restore_interrupts(interrupts_were_enabled);

    statistics.continues++;
    pr_info("signal: pid=%d continued", process->pid);
}

static bool signal_user_handler_valid(uint64_t handler)
{
    return handler != UAPI_SIG_DFL && handler != UAPI_SIG_IGN &&
           handler < USER_ADDRESS_LIMIT;
}

static bool signal_frame_header_valid(struct user_process *process,
                                      const struct uapi_signal_frame *frame)
{
    if (process == NULL || frame == NULL ||
        frame->magic != UAPI_SIGNAL_FRAME_MAGIC ||
        frame->cookie != process->signal_cookie ||
        frame->previous >= USER_ADDRESS_LIMIT ||
        (frame->previous & 7ull) != 0) {
        return false;
    }
    if (frame->previous != 0) {
        struct uapi_signal_frame previous;

        if (!vm_copy_from_process(process, &previous, frame->previous,
                                  sizeof(previous)) ||
            previous.magic != UAPI_SIGNAL_FRAME_MAGIC ||
            previous.cookie != process->signal_cookie) {
            return false;
        }
    }
    return true;
}

/*
 * Build and publish one user signal frame. The caller has already chosen the
 * signal and verified that a handler is installed. On success the saved frame
 * is redirected to the handler and the process mask/SSP are updated.
 */
static bool signal_prepare_frame(struct user_process *process, int signal,
                                 struct syscall_frame *frame)
{
    const struct cpu_controls *controls = cpu_get_controls();
    struct uapi_signal_frame saved;
    uint64_t handler = process->signal_handlers[signal];
    uint64_t handler_mask = signal_sanitize_mask(
        process->signal_action_mask[signal]);
    uint64_t old_rsp = frame->rsp;
    uint64_t frame_address;
    uint64_t restorer_address;
    uint64_t restorer = UAPI_USER_SIGNAL_RESTORER;
    uint64_t saved_ssp = 0;
    uint64_t new_ssp = 0;
    bool shstk = controls->user_shstk_enabled;

    if (!signal_user_handler_valid(handler)) {
        return false;
    }
    if (process->stack_bottom == 0 ||
        old_rsp <= process->stack_bottom + SIGNAL_RED_ZONE ||
        old_rsp > USER_STACK_TOP) {
        return false;
    }

    /*
     * The interrupted code owns the 128-byte red zone below RSP. Put the
     * complete frame and the restorer return slot below it, and leave a full
     * red zone below the handler's entry RSP as well.
     */
    if (old_rsp < process->stack_bottom + SIGNAL_RED_ZONE +
                       sizeof(saved) + SIGNAL_FRAME_ALIGNMENT + 8ull) {
        return false;
    }
    frame_address = (old_rsp - SIGNAL_RED_ZONE - sizeof(saved)) &
                    ~(SIGNAL_FRAME_ALIGNMENT - 1ull);
    if (frame_address <
        process->stack_bottom + SIGNAL_RED_ZONE + 8ull) {
        return false;
    }
    restorer_address = frame_address - 8ull;

    memset(&saved, 0, sizeof(saved));
    saved.magic = UAPI_SIGNAL_FRAME_MAGIC;
    saved.cookie = process->signal_cookie;
    saved.previous = process->signal_active_frame;
    saved.signal = (uint64_t)signal;
    saved.saved_mask = process->signal_blocked;
    saved.r15 = frame->r15;
    saved.r14 = frame->r14;
    saved.r13 = frame->r13;
    saved.r12 = frame->r12;
    saved.r11 = frame->r11;
    saved.r10 = frame->r10;
    saved.r9 = frame->r9;
    saved.r8 = frame->r8;
    saved.rbp = frame->rbp;
    saved.rdi = frame->rdi;
    saved.rsi = frame->rsi;
    saved.rdx = frame->rdx;
    saved.rcx = frame->rcx;
    saved.rbx = frame->rbx;
    saved.rax = frame->rax;
    saved.rip = frame->rip;
    saved.cs = frame->cs;
    saved.rflags = frame->rflags;
    saved.rsp = frame->rsp;
    saved.ss = frame->ss;

    if (shstk) {
        uint64_t current_ssp = cpu_read_msr(MSR_IA32_PL3_SSP);

        if (process->shadow_stack_base == 0 ||
            current_ssp < process->shadow_stack_base ||
            current_ssp > process->shadow_stack_top ||
            (current_ssp & 7ull) != 0 ||
            current_ssp > process->shadow_stack_top - sizeof(uint64_t)) {
            return false;
        }
        /*
         * The handler's ret must match a shadow-stack entry. Push the
         * restorer address above the interrupted SSP; sigreturn restores the
         * saved value after the ret has consumed it.
         */
        if (!vm_shadow_stack_push(process, current_ssp, restorer)) {
            return false;
        }
        saved_ssp = current_ssp;
        new_ssp = current_ssp + sizeof(uint64_t);
    }
    saved.saved_ssp = saved_ssp;

    if (!vm_copy_to_process(process, restorer_address, &restorer,
                            sizeof(restorer)) ||
        !vm_copy_to_process(process, frame_address, &saved, sizeof(saved))) {
        return false;
    }

    process->signal_active_frame = frame_address;
    process->signal_blocked = signal_sanitize_mask(
        process->signal_blocked | handler_mask |
        UAPI_SIGNAL_BIT((unsigned int)signal));
    if (shstk) {
        cpu_write_msr(MSR_IA32_PL3_SSP, new_ssp);
    }

    /*
     * Enter the handler with a normal SysV frame: [rsp] is the restorer
     * return address and rsp is 8 mod 16. rdi carries the signal number.
     */
    frame->rip = handler;
    frame->rsp = restorer_address;
    frame->rdi = (uint64_t)signal;

    signal_consume(process, signal);
    statistics.delivered++;
    return true;
}

static bool signal_deliver_default(struct user_process *process, int signal)
{
    enum signal_default_action action = signal_default_action(signal);

    signal_consume(process, signal);
    switch (action) {
    case SIGNAL_DEFAULT_TERMINATE:
        user_exit_from_signal(signal);
        return false;
    case SIGNAL_DEFAULT_IGNORE:
        return false;
    case SIGNAL_DEFAULT_STOP:
        signal_stop_wait(process);
        return false;
    case SIGNAL_DEFAULT_CONTINUE:
        atomic_store_release(&process->signal_stopped, false);
        signal_consume(process, UAPI_SIGSTOP);
        return false;
    }
    return false;
}

bool user_signal_deliver_async(struct syscall_frame *frame)
{
    struct user_process *process = user_current_process();

    if (frame == NULL || process == NULL) {
        return false;
    }

    for (;;) {
        uint64_t pending = atomic_load_acquire(&process->signal_pending);
        uint64_t deliverable;
        int signal;
        uint64_t handler;

        if (atomic_load_acquire(&process->signal_stopped)) {
            signal_stop_wait(process);
            continue;
        }
        deliverable = pending & ~process->signal_blocked &
                      UAPI_SIGNAL_SUPPORTED_MASK;
        signal = signal_next(deliverable);
        if (signal == 0) {
            return false;
        }
        if (signal == UAPI_SIGKILL) {
            signal_consume(process, UAPI_SIGKILL);
            user_exit_from_signal(UAPI_SIGKILL);
        }
        if (signal == UAPI_SIGSTOP) {
            signal_deliver_default(process, UAPI_SIGSTOP);
            continue;
        }
        handler = process->signal_handlers[signal];
        if (handler == UAPI_SIG_IGN) {
            signal_consume(process, signal);
            continue;
        }
        if (handler == UAPI_SIG_DFL) {
            signal_deliver_default(process, signal);
            continue;
        }
        if (!signal_prepare_frame(process, signal, frame)) {
            pr_error("signal: pid=%d cannot build a frame for signal %d",
                     process->pid, signal);
            signal_consume(process, signal);
            user_exit_from_signal(UAPI_SIGSEGV);
        }
        return true;
    }
}

bool user_signal_deliver_fault(struct exception_frame *frame, int signal)
{
    struct user_process *process = user_current_process();
    uint64_t bit;

    if (frame == NULL || process == NULL || !signal_supported(signal)) {
        return false;
    }
    bit = UAPI_SIGNAL_BIT((unsigned int)signal);
    if ((process->signal_blocked & bit) != 0 ||
        !signal_user_handler_valid(process->signal_handlers[signal])) {
        return false;
    }
    statistics.faults++;
    return signal_prepare_frame(process, signal, (struct syscall_frame *)frame);
}

void user_signal_process_init(struct user_process *process)
{
    if (process == NULL) {
        return;
    }
    memset(process->signal_handlers, 0, sizeof(process->signal_handlers));
    memset(process->signal_action_mask, 0,
           sizeof(process->signal_action_mask));
    process->signal_blocked = 0;
    process->signal_pending = 0;
    process->signal_active_frame = 0;
    process->signal_stopped = false;
    process->exit_signal = 0;
    process->signal_cookie = stack_protector_next_canary();
    if (process->signal_cookie == 0) {
        process->signal_cookie = 0x4d34385349474652ull;
    }
}

void user_signal_process_fork(struct user_process *child,
                              const struct user_process *parent)
{
    if (child == NULL || parent == NULL) {
        return;
    }
    memcpy(child->signal_handlers, parent->signal_handlers,
           sizeof(child->signal_handlers));
    memcpy(child->signal_action_mask, parent->signal_action_mask,
           sizeof(child->signal_action_mask));
    child->signal_blocked = parent->signal_blocked &
                            UAPI_SIGNAL_SUPPORTED_MASK &
                            ~USER_SIGNAL_KILL_MASK;
    child->signal_pending = 0;
    child->signal_active_frame = 0;
    child->signal_stopped = false;
    child->exit_signal = 0;
    child->signal_cookie = stack_protector_next_canary();
    if (child->signal_cookie == 0) {
        child->signal_cookie = 0x4d34385349474652ull;
    }
}

void user_signal_process_exec(struct user_process *process)
{
    if (process == NULL) {
        return;
    }
    for (int signal = 1; signal <= (int)UAPI_SIGNAL_MAX; signal++) {
        if (process->signal_handlers[signal] != UAPI_SIG_IGN) {
            process->signal_handlers[signal] = UAPI_SIG_DFL;
        }
        process->signal_action_mask[signal] = 0;
    }
    process->signal_pending = 0;
    process->signal_active_frame = 0;
    process->signal_stopped = false;
    process->exit_signal = 0;
    process->signal_blocked = signal_sanitize_mask(process->signal_blocked);
    process->signal_cookie = stack_protector_next_canary();
    if (process->signal_cookie == 0) {
        process->signal_cookie = 0x4d34385349474652ull;
    }
}

long user_signal_action(int signal, const struct uapi_sigaction *action,
                        struct uapi_sigaction *old_action)
{
    struct user_process *process = user_current_process();
    struct uapi_sigaction value;
    struct uapi_sigaction previous;
    uint64_t handler;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (!signal_supported(signal) || signal == UAPI_SIGKILL ||
        signal == UAPI_SIGSTOP) {
        return -UAPI_EINVAL;
    }
    if (old_action != NULL &&
        !user_range_valid((uint64_t)(uintptr_t)old_action,
                          sizeof(*old_action), true)) {
        return -UAPI_EFAULT;
    }
    if (action != NULL &&
        !copy_from_user(&value, action, sizeof(value))) {
        return -UAPI_EFAULT;
    }
    if (action != NULL) {
        if (value.flags != 0 || value.reserved != 0) {
            return -UAPI_EINVAL;
        }
        handler = value.handler;
        if (handler != UAPI_SIG_DFL && handler != UAPI_SIG_IGN &&
            (handler < USER_IMAGE_BASE || handler >= USER_ADDRESS_LIMIT)) {
            return -UAPI_EINVAL;
        }
        process->signal_handlers[signal] = handler;
        process->signal_action_mask[signal] =
            signal_sanitize_mask(value.mask);
        statistics.actions++;
    }

    previous.handler = process->signal_handlers[signal];
    previous.mask = process->signal_action_mask[signal];
    previous.flags = 0;
    previous.reserved = 0;
    if (old_action != NULL &&
        !copy_to_user(old_action, &previous, sizeof(previous))) {
        return -UAPI_EFAULT;
    }
    return 0;
}

long user_signal_mask(int how, const uint64_t *set, uint64_t *old_set)
{
    struct user_process *process = user_current_process();
    uint64_t value = 0;
    uint64_t previous;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (how != UAPI_SIG_BLOCK && how != UAPI_SIG_UNBLOCK &&
        how != UAPI_SIG_SETMASK) {
        return -UAPI_EINVAL;
    }
    if (old_set != NULL &&
        !user_range_valid((uint64_t)(uintptr_t)old_set, sizeof(*old_set),
                          true)) {
        return -UAPI_EFAULT;
    }
    if (set != NULL && !copy_from_user(&value, set, sizeof(value))) {
        return -UAPI_EFAULT;
    }
    previous = process->signal_blocked;
    if (set != NULL) {
        value = signal_sanitize_mask(value);
        if (how == UAPI_SIG_BLOCK) {
            process->signal_blocked |= value;
        } else if (how == UAPI_SIG_UNBLOCK) {
            process->signal_blocked &= ~value;
        } else {
            process->signal_blocked = value;
        }
        process->signal_blocked =
            signal_sanitize_mask(process->signal_blocked);
    }
    if (old_set != NULL && !copy_to_user(old_set, &previous,
                                         sizeof(previous))) {
        return -UAPI_EFAULT;
    }
    statistics.masks++;
    return 0;
}

long user_signal_pending(uint64_t *set)
{
    struct user_process *process = user_current_process();
    uint64_t pending;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (set == NULL ||
        !user_range_valid((uint64_t)(uintptr_t)set, sizeof(*set), true)) {
        return -UAPI_EFAULT;
    }
    pending = atomic_load_acquire(&process->signal_pending) &
              process->signal_blocked & UAPI_SIGNAL_SUPPORTED_MASK;
    if (!copy_to_user(set, &pending, sizeof(pending))) {
        return -UAPI_EFAULT;
    }
    statistics.pending_queries++;
    return 0;
}

long user_signal_kill(int pid, int signal)
{
    struct user_process *sender = user_current_process();
    struct user_process *target = NULL;
    uint64_t bit;

    if (sender == NULL) {
        return -UAPI_EPERM;
    }
    if (pid <= 0) {
        return -UAPI_EINVAL;
    }
    if (signal != 0 && !signal_supported(signal)) {
        return -UAPI_EINVAL;
    }

    target = user_process_find_pid(pid);
    if (target == NULL) {
        return -UAPI_ESRCH;
    }
    if (sender->uid != 0 && sender->uid != target->uid) {
        return -UAPI_EPERM;
    }
    if (signal == 0) {
        return 0;
    }

    bit = UAPI_SIGNAL_BIT((unsigned int)signal);
    statistics.kills++;
    atomic_fetch_or(&target->signal_pending, bit);

    if (signal == UAPI_SIGKILL) {
        atomic_store_release(&target->signal_stopped, false);
    } else if (signal == UAPI_SIGCONT) {
        /*
         * continue(2) semantics for a stopped target: discard a queued
         * stop and clear the wait. SIGCONT itself remains pending so a
         * handler (if installed) still runs.
         */
        atomic_fetch_and(&target->signal_pending,
                         ~UAPI_SIGNAL_BIT(UAPI_SIGSTOP));
        atomic_store_release(&target->signal_stopped, false);
    }
    return 0;
}

long user_signal_return(uint64_t frame_address)
{
    struct user_process *process = user_current_process();
    struct syscall_frame *active = syscall_active_frame();
    struct uapi_signal_frame saved;
    uint64_t previous;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (frame_address == 0 || (frame_address & 7ull) != 0 ||
        frame_address >= USER_ADDRESS_LIMIT ||
        frame_address != process->signal_active_frame) {
        statistics.forged_frames++;
        return -UAPI_EINVAL;
    }
    if (!copy_from_user(&saved, (const void *)(uintptr_t)frame_address,
                        sizeof(saved)) ||
        !signal_frame_header_valid(process, &saved)) {
        statistics.rejected_frames++;
        return -UAPI_EINVAL;
    }
    if (saved.cs != SIGNAL_USER_CODE_SELECTOR ||
        saved.ss != SIGNAL_USER_DATA_SELECTOR ||
        saved.rip >= USER_ADDRESS_LIMIT ||
        saved.rsp >= USER_ADDRESS_LIMIT ||
        (saved.rflags & 0x2ull) == 0 ||
        (saved.rflags & (0x3000ull | 0x4000ull | 0x20000ull)) != 0) {
        statistics.rejected_frames++;
        return -UAPI_EINVAL;
    }
    if (cpu_get_controls()->user_shstk_enabled) {
        if (process->shadow_stack_base == 0 ||
            saved.saved_ssp < process->shadow_stack_base ||
            saved.saved_ssp > process->shadow_stack_top ||
            (saved.saved_ssp & 7ull) != 0) {
            statistics.rejected_frames++;
            return -UAPI_EINVAL;
        }
    } else if (saved.saved_ssp != 0) {
        statistics.rejected_frames++;
        return -UAPI_EINVAL;
    }
    if (active == NULL) {
        return -UAPI_EINVAL;
    }

    previous = saved.previous;
    active->r15 = saved.r15;
    active->r14 = saved.r14;
    active->r13 = saved.r13;
    active->r12 = saved.r12;
    active->r11 = saved.r11;
    active->r10 = saved.r10;
    active->r9 = saved.r9;
    active->r8 = saved.r8;
    active->rbp = saved.rbp;
    active->rdi = saved.rdi;
    active->rsi = saved.rsi;
    active->rdx = saved.rdx;
    active->rcx = saved.rcx;
    active->rbx = saved.rbx;
    active->rax = saved.rax;
    active->rip = saved.rip;
    active->cs = saved.cs;
    active->rflags = saved.rflags;
    active->rsp = saved.rsp;
    active->ss = saved.ss;

    process->signal_active_frame = previous;
    process->signal_blocked = signal_sanitize_mask(saved.saved_mask);
    if (cpu_get_controls()->user_shstk_enabled) {
        cpu_write_msr(MSR_IA32_PL3_SSP, saved.saved_ssp);
    }
    statistics.sigreturns++;
    return 0;
}
