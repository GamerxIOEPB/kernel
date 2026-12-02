#ifndef KERNEL_SIGNAL_H
#define KERNEL_SIGNAL_H

#include <stdbool.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/compiler.h>

struct exception_frame;
struct syscall_frame;
struct user_process;

/*
 * M48 bounded signal contract. Supported signals are the values named in
 * uapi/syscall.h; unsupported numbers are rejected by sigaction() and kill().
 * SIGKILL and SIGSTOP cannot be caught or blocked.
 */
#define USER_SIGNAL_KILL_MASK \
    (UAPI_SIGNAL_BIT(UAPI_SIGKILL) | UAPI_SIGNAL_BIT(UAPI_SIGSTOP))

struct signal_stats {
    uint64_t actions;
    uint64_t masks;
    uint64_t pending_queries;
    uint64_t kills;
    uint64_t delivered;
    uint64_t faults;
    uint64_t sigreturns;
    uint64_t rejected_frames;
    uint64_t stops;
    uint64_t continues;
    uint64_t forged_frames;
};

const struct signal_stats *signal_get_stats(void);

/*
 * Seed per-process signal state. Called after a fresh image is loaded and
 * after a successful exec. fork inherits dispositions and masks but clears
 * pending deliveries and the active-frame pointer.
 */
void user_signal_process_init(struct user_process *process);
void user_signal_process_fork(struct user_process *child,
                              const struct user_process *parent);
void user_signal_process_exec(struct user_process *process);

/*
 * Delivery hooks. A true return means the saved frame was rewritten to enter
 * a user handler. Async delivery is called at syscall and interrupt return to
 * ring 3; fault delivery is called from the CPL3 exception path.
 */
bool user_signal_deliver_async(struct syscall_frame *frame);
bool user_signal_deliver_fault(struct exception_frame *frame, int signal);

/* Syscall implementations. */
long user_signal_action(int signal, const struct uapi_sigaction *action,
                        struct uapi_sigaction *old_action);
long user_signal_mask(int how, const uint64_t *set, uint64_t *old_set);
long user_signal_pending(uint64_t *set);
long user_signal_kill(int pid, int signal);
long user_signal_return(uint64_t frame_address);

/* Map a CPU exception vector to the synchronous signal this kernel reports. */
int user_signal_from_exception(uint64_t vector);

#endif /* KERNEL_SIGNAL_H */
