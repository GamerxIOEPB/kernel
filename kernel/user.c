#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/atomic.h>
#include <kernel/boot.h>
#include <kernel/cet.h>
#include <kernel/compiler.h>
#include <kernel/container.h>
#include <kernel/cpu.h>
#include <kernel/elf.h>
#include <kernel/exceptions.h>
#include <kernel/io.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/module.h>
#include <kernel/net_socket.h>
#include <kernel/paging.h>
#include <kernel/panic.h>
#include <kernel/percpu.h>
#include <kernel/pmm.h>
#include <kernel/sched.h>
#include <kernel/signal.h>
#include <kernel/spinlock.h>
#include <kernel/stack_protector.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/trace.h>
#include <kernel/user.h>
#include <kernel/vfs.h>
#include <kernel/vm.h>

#define USER_INIT_PID 1
#define USER_IRQ_FLAG (1ull << 9)

_Static_assert(offsetof(struct percpu, syscall_stack_top) == 8,
               "syscall_stack_top must stay at gs:8");
_Static_assert(offsetof(struct percpu, syscall_user_rsp) == 16,
               "syscall_user_rsp must stay at gs:16");

extern void usermode_enter(uint64_t entry, uint64_t stack_pointer)
    KERNEL_NORETURN;
extern void usermode_resume(const struct syscall_frame *frame)
    KERNEL_NORETURN;

static struct user_stats statistics;
static struct user_cpu_stats user_cpu_statistics[KERNEL_MAX_CPUS];
static struct user_process init_process;
static struct user_process process_pool[VM_MAX_PROCESSES];
static bool user_initialized;
static bool init_started;
static int next_pid = USER_INIT_PID;
static struct spinlock user_thread_lock = SPINLOCK_INITIALIZER;
static uint32_t user_cpu_cursor;

static uint64_t user_tsc_frequency(void)
{
    uint64_t frequency = boot_tsc_frequency();

    if (frequency == 0) {
        const struct cpu_info *info = cpu_get_info();

        if (info != NULL) {
            frequency = info->tsc_frequency;
        }
    }
    if (frequency == 0) {
        frequency = 1000000000ull;
    }
    return frequency;
}

static uint64_t user_deadline(uint32_t seconds)
{
    return cpu_read_tsc() + user_tsc_frequency() * seconds;
}

static bool user_interrupts_enabled(void)
{
    return (cpu_read_rflags() & USER_IRQ_FLAG) != 0;
}

static void user_restore_interrupts(bool enabled)
{
    if (enabled) {
        interrupts_enable();
    } else {
        interrupts_disable();
    }
}

static int user_alloc_pid(void)
{
    return next_pid++;
}

/*
 * Record the process's PID in its active PID namespace and in every ancestor
 * PID namespace. The global PID stays stable across namespaces and is used as
 * the ancestor-visible PID, which keeps waitpid()/getppid() coherent without a
 * full per-namespace PID table.
 */
static void user_pid_map_assign(struct user_process *process,
                                struct pid_namespace *active,
                                uint32_t global_pid)
{
    struct ns_common *ancestor;
    uint32_t active_pid;

    if (process == NULL) {
        return;
    }
    process->pid_map_count = 0;
    if (active == NULL) {
        active = pid_ns_initial();
    }
    if (active == pid_ns_initial()) {
        active_pid = global_pid;
    } else {
        active_pid = pid_ns_alloc(active);
        if (active_pid == 0) {
            active_pid = global_pid;
        }
    }
    process->pid_map[0].ns = active;
    process->pid_map[0].pid = active_pid;
    process->pid_map_count = 1;

    ancestor = active->common.parent;
    while (ancestor != NULL && ancestor->type == NS_TYPE_PID &&
           process->pid_map_count < NS_MAX_PID_DEPTH) {
        process->pid_map[process->pid_map_count].ns =
            (struct pid_namespace *)ancestor;
        process->pid_map[process->pid_map_count].pid = global_pid;
        process->pid_map_count++;
        ancestor = ancestor->parent;
    }
}

uint32_t user_pid_in_ns(const struct user_process *process,
                        struct pid_namespace *ns)
{
    if (process == NULL || ns == NULL) {
        return 0;
    }
    for (uint32_t i = 0; i < process->pid_map_count; i++) {
        if (process->pid_map[i].ns == ns) {
            return process->pid_map[i].pid;
        }
    }
    if (ns == pid_ns_initial() && process->pid > 0) {
        return (uint32_t)process->pid;
    }
    return 0;
}

void user_pid_map_reassign(struct user_process *process,
                           struct pid_namespace *ns)
{
    if (process == NULL || ns == NULL) {
        return;
    }
    user_pid_map_assign(process, ns, (uint32_t)process->pid);
}

long user_getppid_current(void)
{
    struct user_process *process = user_current_process();

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (process->parent_pid <= 0) {
        return 0;
    }
    for (uint32_t i = 0; i < VM_MAX_PROCESSES; i++) {
        struct user_process *parent = &process_pool[i];

        if (parent->used && parent->pid == process->parent_pid) {
            return (long)user_pid_in_ns(parent, ns_current_pid());
        }
    }
    return 0;
}

static void user_process_release_rootfs(struct user_process *process)
{
    if (process == NULL || process->fs_root == NULL) {
        return;
    }
    vfs_dentry_put(process->fs_root);
    process->fs_root = NULL;
}

static void user_process_release_namespaces(struct user_process *process)
{
    if (process == NULL) {
        return;
    }
    if (process->nsproxy != NULL) {
        nsproxy_put(process->nsproxy);
        process->nsproxy = NULL;
    }
    if (process->pending_pid_ns != NULL) {
        ns_put(&process->pending_pid_ns->common);
        process->pending_pid_ns = NULL;
    }
    process->pid_map_count = 0;
    process->uid = 0;
    process->gid = 0;
    process->ssbd_policy = UAPI_SPEC_SSBD_AUTO;
}

static struct user_process *user_process_alloc(void)
{
    for (uint32_t i = 0; i < VM_MAX_PROCESSES; i++) {
        if (!process_pool[i].used) {
            memset(&process_pool[i], 0, sizeof(process_pool[i]));
            process_pool[i].used = true;
            process_pool[i].thread_id = -1;
            return &process_pool[i];
        }
    }
    return NULL;
}

static bool user_process_is_pooled(const struct user_process *process)
{
    return process >= &process_pool[0] &&
           process < &process_pool[VM_MAX_PROCESSES];
}

static void user_process_free(struct user_process *process)
{
    if (process == NULL || !user_process_is_pooled(process)) {
        return;
    }
    memset(process, 0, sizeof(*process));
}

/*
 * Allocate the private user root and reserve a PCID for it when the CPU
 * supports the PCID/INVPCID pair. user_cr3 is the value the entry/return
 * assembly installs; root remains the table address used by paging and VM
 * helpers.
 */
static bool user_process_address_space_create(struct user_process *process)
{
    process->root = paging_create_address_space();
    if (process->root == 0) {
        return false;
    }

    process->pcid = paging_pcid_alloc();
    if (paging_pcid_supported() && process->pcid == 0) {
        paging_destroy_address_space(process->root);
        process->root = 0;
        return false;
    }
    process->user_cr3 = paging_user_cr3(process->root, process->pcid);
    return true;
}

static void user_process_address_space_destroy(struct user_process *process)
{
    if (process->pcid != 0) {
        paging_pcid_release(process->pcid);
    }
    if (process->root != 0) {
        paging_destroy_address_space(process->root);
    }
    process->root = 0;
    process->user_cr3 = 0;
    process->pcid = 0;
}

bool user_init(void)
{
    if (user_initialized) {
        return true;
    }
    if (!syscall_init()) {
        pr_error("user: syscall initialization failed");
        return false;
    }

    /*
     * The policy is uniform for every ring-3 process: SHSTK enabled and WRSS
     * disabled. Each AP repeats this in ap_main() because U_CET is a
     * per-logical-processor MSR.
     */
    cpu_enable_user_shstk();

    user_initialized = true;
    syscall_report();
    pr_info("user: ring-3 support ready (user base=0x%llx stack_top=0x%llx)",
            (unsigned long long)USER_IMAGE_BASE,
            (unsigned long long)USER_STACK_TOP);
    return true;
}

const struct user_stats *user_get_stats(void)
{
    return &statistics;
}

struct user_process *user_current_process(void)
{
    return (struct user_process *)sched_current_process();
}

struct user_thread *user_current_thread(void)
{
    return (struct user_thread *)sched_current_user_thread();
}

struct user_thread *user_thread_leader(struct user_process *process)
{
    if (process == NULL || !process->threads[0].used) {
        return NULL;
    }
    return &process->threads[0];
}

bool user_group_single_threaded(const struct user_process *process)
{
    return process != NULL &&
           atomic_load_acquire(&process->live_threads) <= 1u;
}

/*
 * True when every scheduler slot owned by the group has retired. A finished
 * slot can still be current during its final schedule() window; destroying
 * the group then would reuse its stack guard and address space too early.
 */
static bool user_process_retired(struct user_process *process)
{
    for (uint32_t i = 0; i < USER_MAX_THREADS; i++) {
        struct user_thread *thread = &process->threads[i];

        if (!thread->used || thread->sched_id < 0) {
            continue;
        }
        if (!sched_thread_unused(thread->sched_id) &&
            !sched_thread_finished(thread->sched_id)) {
            return false;
        }
    }
    return true;
}

static uint32_t user_pick_cpu(void)
{
    uint32_t count = percpu_cpu_count();
    uint32_t fallback = percpu_index();

    if (count > KERNEL_MAX_CPUS) {
        count = KERNEL_MAX_CPUS;
    }
    for (uint32_t attempt = 0; attempt < count; attempt++) {
        uint32_t cpu = atomic_fetch_add(&user_cpu_cursor, 1u) % count;

        if (percpu_cpu_is_online(cpu)) {
            return cpu;
        }
    }
    return fallback;
}

static struct user_thread *user_thread_alloc(struct user_process *process)
{
    struct user_thread *result = NULL;
    uint64_t flags;

    if (process == NULL) {
        return NULL;
    }
    flags = spinlock_lock_irqsave(&user_thread_lock);
    if (atomic_load_acquire(&process->live_threads) < USER_MAX_THREADS) {
        for (uint32_t i = 1; i < USER_MAX_THREADS; i++) {
            struct user_thread *candidate = &process->threads[i];
            bool retired = candidate->sched_id < 0 ||
                           sched_thread_unused(candidate->sched_id);
            bool reusable = !candidate->used ||
                            (candidate->exited && candidate->released &&
                             retired);

            if (reusable) {
                memset(candidate, 0, sizeof(*candidate));
                candidate->used = true;
                candidate->process = process;
                candidate->index = i;
                candidate->sched_id = -1;
                result = candidate;
                break;
            }
        }
    }
    spinlock_unlock_irqrestore(&user_thread_lock, flags);
    return result;
}

static void user_thread_publish(struct user_process *process,
                                struct user_thread *thread)
{
    uint32_t live = atomic_add(&process->live_threads, 1u);

    statistics.threads++;
    if (live > process->thread_high_water) {
        process->thread_high_water = live;
    }
    if (live > statistics.thread_high_water) {
        statistics.thread_high_water = live;
    }
    (void)thread;
}

static void user_cpu_note(uint32_t field)
{
    uint32_t cpu = percpu_index();
    struct user_cpu_stats *stats;

    if (cpu >= KERNEL_MAX_CPUS) {
        return;
    }
    stats = &user_cpu_statistics[cpu];
    if (field == 0u) {
        atomic_fetch_add(&stats->thread_starts, 1u);
    } else if (field == 1u) {
        atomic_fetch_add(&stats->thread_exits, 1u);
    } else if (field == 2u) {
        atomic_fetch_add(&stats->clone_starts, 1u);
    } else {
        atomic_fetch_add(&stats->fork_starts, 1u);
    }
}

const struct user_cpu_stats *user_get_cpu_stats(void)
{
    return user_cpu_statistics;
}

/*
 * M49 futex waiter table. A waiter is published before the value is
 * rechecked, and a waker only sets the wake flag while holding the same
 * lock. That ordering makes a wake that races with the wait publication
 * either visible as a changed word or as a wake flag; there is no window in
 * which both are missed.
 */
#define FUTEX_MAX_WAITERS 64u
#define FUTEX_NS_PER_SECOND 1000000000ull

struct futex_waiter {
    struct user_process *process;
    struct user_thread *thread;
    uint64_t address;
    volatile bool active;
    volatile bool wake;
};

static struct futex_waiter futex_waiters[FUTEX_MAX_WAITERS];
static struct spinlock futex_lock = SPINLOCK_INITIALIZER;
static struct futex_stats futex_statistics;

const struct futex_stats *futex_get_stats(void)
{
    return &futex_statistics;
}

static uint64_t futex_deadline(uint64_t timeout_ns)
{
    uint64_t frequency = user_tsc_frequency();
    uint64_t seconds;
    uint64_t remainder;
    uint64_t delta;

    if (frequency == 0) {
        frequency = 1000000000ull;
    }
    if (timeout_ns > 86400ull * FUTEX_NS_PER_SECOND) {
        timeout_ns = 86400ull * FUTEX_NS_PER_SECOND;
    }
    seconds = timeout_ns / FUTEX_NS_PER_SECOND;
    remainder = timeout_ns % FUTEX_NS_PER_SECOND;
    delta = seconds * frequency +
            (remainder * frequency) / FUTEX_NS_PER_SECOND;
    if (delta == 0) {
        delta = 1;
    }
    return cpu_read_tsc() + delta;
}

static void futex_waiter_unpublish(struct futex_waiter *waiter)
{
    uint64_t flags = spinlock_lock_irqsave(&futex_lock);

    if (waiter->active) {
        waiter->active = false;
        if (futex_statistics.active_waiters > 0) {
            futex_statistics.active_waiters--;
        }
    }
    spinlock_unlock_irqrestore(&futex_lock, flags);
}

static uint32_t futex_wake_locked(struct user_process *process,
                                  uint64_t address, uint32_t count)
{
    uint32_t woken = 0;

    for (uint32_t i = 0; i < FUTEX_MAX_WAITERS && woken < count; i++) {
        struct futex_waiter *waiter = &futex_waiters[i];

        if (waiter->active && !waiter->wake &&
            waiter->process == process && waiter->address == address) {
            waiter->wake = true;
            woken++;
        }
    }
    futex_statistics.wakeups += woken;
    return woken;
}

void user_futex_wake_address(struct user_process *process, uint64_t address)
{
    uint64_t flags;

    if (process == NULL || address == 0) {
        return;
    }
    flags = spinlock_lock_irqsave(&futex_lock);
    (void)futex_wake_locked(process, address, FUTEX_MAX_WAITERS);
    spinlock_unlock_irqrestore(&futex_lock, flags);
}

void user_futex_thread_exit(struct user_process *process,
                            struct user_thread *thread)
{
    uint32_t zero = 0;
    uint64_t flags;

    if (process == NULL || thread == NULL) {
        return;
    }
    if (thread->clear_tid != 0) {
        /*
         * Publish the join word before waking. A joiner that observes zero
         * may skip the futex entirely; one that is already asleep is woken
         * after the store is visible.
         */
        (void)vm_copy_to_process(process, thread->clear_tid, &zero,
                                 sizeof(zero));
        user_futex_wake_address(process, thread->clear_tid);
        thread->clear_tid = 0;
    }

    flags = spinlock_lock_irqsave(&futex_lock);
    for (uint32_t i = 0; i < FUTEX_MAX_WAITERS; i++) {
        struct futex_waiter *waiter = &futex_waiters[i];

        if (waiter->active && waiter->thread == thread) {
            waiter->active = false;
            if (futex_statistics.active_waiters > 0) {
                futex_statistics.active_waiters--;
            }
        }
    }
    spinlock_unlock_irqrestore(&futex_lock, flags);
}

static void user_futex_process_destroy(struct user_process *process)
{
    uint64_t flags;

    if (process == NULL) {
        return;
    }
    flags = spinlock_lock_irqsave(&futex_lock);
    for (uint32_t i = 0; i < FUTEX_MAX_WAITERS; i++) {
        struct futex_waiter *waiter = &futex_waiters[i];

        if (waiter->active && waiter->process == process) {
            waiter->active = false;
            if (futex_statistics.active_waiters > 0) {
                futex_statistics.active_waiters--;
            }
        }
    }
    spinlock_unlock_irqrestore(&futex_lock, flags);
}

long user_futex_current(uint64_t address, uint32_t operation, uint32_t value,
                        uint64_t timeout_ns)
{
    struct user_process *process = user_current_process();
    struct user_thread *thread = user_current_thread();
    uint32_t word;
    uint64_t flags;

    if (process == NULL || thread == NULL) {
        return -UAPI_EPERM;
    }
    if ((address & 3ull) != 0 || address == 0 ||
        address > USER_ADDRESS_LIMIT - sizeof(word)) {
        futex_statistics.rejected++;
        return -UAPI_EINVAL;
    }

    if (operation == UAPI_FUTEX_WAKE) {
        uint32_t woken;

        futex_statistics.wakes++;
        flags = spinlock_lock_irqsave(&futex_lock);
        woken = futex_wake_locked(process, address, value);
        spinlock_unlock_irqrestore(&futex_lock, flags);
        return (long)woken;
    }
    if (operation != UAPI_FUTEX_WAIT) {
        futex_statistics.rejected++;
        return -UAPI_EINVAL;
    }

    futex_statistics.waits++;
    if (!copy_from_user(&word, (const void *)(uintptr_t)address,
                        sizeof(word))) {
        return -UAPI_EFAULT;
    }
    if (word != value) {
        futex_statistics.value_mismatches++;
        return -UAPI_EAGAIN;
    }

    struct futex_waiter *waiter = NULL;

    flags = spinlock_lock_irqsave(&futex_lock);
    for (uint32_t i = 0; i < FUTEX_MAX_WAITERS; i++) {
        if (!futex_waiters[i].active) {
            waiter = &futex_waiters[i];
            waiter->process = process;
            waiter->thread = thread;
            waiter->address = address;
            waiter->wake = false;
            waiter->active = true;
            futex_statistics.active_waiters++;
            if (futex_statistics.active_waiters >
                futex_statistics.waiter_high_water) {
                futex_statistics.waiter_high_water =
                    futex_statistics.active_waiters;
            }
            break;
        }
    }
    spinlock_unlock_irqrestore(&futex_lock, flags);
    if (waiter == NULL) {
        futex_statistics.rejected++;
        return -UAPI_EAGAIN;
    }

    /*
     * Recheck after publication. A waker that changed the word before our
     * waiter existed is observed here; one that changes it afterwards finds
     * the waiter and sets the wake flag.
     */
    if (!copy_from_user(&word, (const void *)(uintptr_t)address,
                        sizeof(word))) {
        futex_waiter_unpublish(waiter);
        return -UAPI_EFAULT;
    }
    if (word != value) {
        futex_waiter_unpublish(waiter);
        futex_statistics.value_mismatches++;
        return -UAPI_EAGAIN;
    }

    uint64_t deadline = timeout_ns != 0 ? futex_deadline(timeout_ns) : 0;

    for (;;) {
        bool woken;

        flags = spinlock_lock_irqsave(&futex_lock);
        woken = waiter->wake;
        if (woken) {
            waiter->active = false;
            if (futex_statistics.active_waiters > 0) {
                futex_statistics.active_waiters--;
            }
        }
        spinlock_unlock_irqrestore(&futex_lock, flags);
        if (woken) {
            futex_statistics.wakeups++;
            return 0;
        }
        if (deadline != 0 && cpu_read_tsc() >= deadline) {
            futex_waiter_unpublish(waiter);
            futex_statistics.timeouts++;
            return -UAPI_ETIMEDOUT;
        }
        uint64_t deliverable =
            (atomic_load_acquire(&process->signal_pending) |
             atomic_load_acquire(&thread->signal_pending)) &
            ~thread->signal_blocked & UAPI_SIGNAL_SUPPORTED_MASK;
        if (deliverable != 0) {
            futex_waiter_unpublish(waiter);
            futex_statistics.interrupts++;
            return -UAPI_EINTR;
        }
        /*
         * A polling waiter must hand its vCPU to idle when it would otherwise
         * re-pick itself. Under single-threaded TCG this lets the waker run on
         * another vCPU instead of waiting for the next host time slice.
         */
        sched_yield_idle();
    }
}

long user_set_tid_address(int *tid_address)
{
    struct user_process *process = user_current_process();
    struct user_thread *thread = user_current_thread();

    if (process == NULL || thread == NULL) {
        return -UAPI_EPERM;
    }
    if (tid_address != NULL &&
        !user_range_valid((uint64_t)(uintptr_t)tid_address,
                          sizeof(*tid_address), true)) {
        return -UAPI_EFAULT;
    }
    thread->clear_tid = (uint64_t)(uintptr_t)tid_address;
    return thread->tid;
}

struct user_process *user_process_find_pid(int pid)
{
    struct user_process *current;
    uint32_t visible;

    if (pid <= 0) {
        return NULL;
    }
    /*
     * The self-test harness loads a process outside the pool. A process must
     * always be able to find itself, so check the running process first.
     */
    current = user_current_process();
    if (current != NULL && current->used && current->started) {
        visible = user_pid_in_ns(current, ns_current_pid());
        if (visible == 0) {
            visible = (uint32_t)current->pid;
        }
        if (visible == (uint32_t)pid) {
            return current;
        }
    }
    for (uint32_t i = 0; i < VM_MAX_PROCESSES; i++) {
        struct user_process *candidate = &process_pool[i];

        if (!candidate->used || !candidate->started) {
            continue;
        }
        if (user_pid_in_ns(candidate, ns_current_pid()) ==
            (uint32_t)pid) {
            return candidate;
        }
    }
    return NULL;
}

int user_fd_alloc(struct user_process *process, struct vm_file *file)
{
    if (process == NULL || file == NULL) {
        return -UAPI_EINVAL;
    }
    for (int fd = 3; fd < (int)USER_MAX_FDS; fd++) {
        if (!process->fds[fd].used) {
            process->fds[fd].used = true;
            process->fds[fd].file = file;
            process->fds[fd].vfs_file = NULL;
            process->fds[fd].socket = NULL;
            process->fds[fd].offset = 0;
            process->fds[fd].flags = 0;
            return fd;
        }
    }
    return -UAPI_EMFILE;
}

int user_fd_alloc_vfs(struct user_process *process, struct vfs_file *file)
{
    if (process == NULL || file == NULL) {
        return -UAPI_EINVAL;
    }
    for (int fd = 3; fd < (int)USER_MAX_FDS; fd++) {
        if (!process->fds[fd].used) {
            process->fds[fd].used = true;
            process->fds[fd].file = NULL;
            process->fds[fd].vfs_file = file;
            process->fds[fd].socket = NULL;
            process->fds[fd].offset = 0;
            process->fds[fd].flags = 0;
            return fd;
        }
    }
    return -UAPI_EMFILE;
}

int user_fd_alloc_socket(struct user_process *process,
                         struct net_socket *socket)
{
    if (process == NULL || socket == NULL) {
        return -UAPI_EINVAL;
    }
    for (int fd = 3; fd < (int)USER_MAX_FDS; fd++) {
        if (!process->fds[fd].used) {
            process->fds[fd].used = true;
            process->fds[fd].file = NULL;
            process->fds[fd].vfs_file = NULL;
            process->fds[fd].socket = socket;
            process->fds[fd].offset = 0;
            process->fds[fd].flags = 0;
            return fd;
        }
    }
    return -UAPI_EMFILE;
}

struct user_fd *user_fd_get(struct user_process *process, int fd)
{
    if (process == NULL || fd < 3 || fd >= (int)USER_MAX_FDS ||
        !process->fds[fd].used) {
        return NULL;
    }
    return &process->fds[fd];
}

void user_fd_close(struct user_process *process, int fd)
{
    struct user_fd *entry = user_fd_get(process, fd);

    if (entry == NULL) {
        return;
    }
    if (entry->vfs_file != NULL) {
        vfs_file_put(entry->vfs_file);
    } else if (entry->file != NULL) {
        vm_file_unref(entry->file);
    } else if (entry->socket != NULL) {
        (void)net_socket_close(entry->socket);
    }
    memset(entry, 0, sizeof(*entry));
}

static void user_close_all_fds(struct user_process *process)
{
    if (process == NULL) {
        return;
    }
    for (int fd = 3; fd < (int)USER_MAX_FDS; fd++) {
        user_fd_close(process, fd);
    }
}

static bool user_image_segment_prot(const struct elf_segment *segment,
                                    uint64_t *prot)
{
    uint64_t value = UAPI_PROT_READ;

    if (segment->writable) {
        value |= UAPI_PROT_WRITE;
    }
    if (segment->executable) {
        value |= UAPI_PROT_EXEC;
    }
    *prot = value;
    return true;
}

static bool user_load_segment(struct user_process *process,
                              const struct elf_segment *segment,
                              const uint8_t *image)
{
    uint64_t page_start = mm_align_down(segment->virtual_address,
                                       KERNEL_PAGE_SIZE);
    uint64_t page_end = mm_align_up(segment->virtual_address +
                                    segment->memory_size, KERNEL_PAGE_SIZE);
    uint64_t segment_file_end = segment->virtual_address +
                                segment->file_size;
    uint64_t prot;

    (void)user_image_segment_prot(segment, &prot);
    if (!vm_area_add(process, page_start, page_end, prot,
                     UAPI_MAP_PRIVATE, VM_AREA_IMAGE, NULL, 0)) {
        return false;
    }

    for (uint64_t page = page_start; page < page_end;
         page += KERNEL_PAGE_SIZE) {
        uint64_t page_offset = 0;
        uint64_t copy_start;
        struct paging_query query;

        if (!vm_ensure_page(process, page, segment->writable)) {
            return false;
        }
        if (!paging_query_root(process->root, page, &query) ||
            !query.present) {
            return false;
        }

        if (page < segment->virtual_address) {
            page_offset = segment->virtual_address - page;
        }
        copy_start = page + page_offset;
        if (copy_start < segment_file_end) {
            uint64_t length = segment_file_end - copy_start;
            uint64_t source_offset =
                segment->offset + (copy_start - segment->virtual_address);

            if (length > KERNEL_PAGE_SIZE - page_offset) {
                length = KERNEL_PAGE_SIZE - page_offset;
            }
            memcpy((uint8_t *)paging_phys_to_virt(query.physical) +
                       page_offset,
                   image + source_offset, (size_t)length);
        }
    }
    return true;
}

static bool user_build_stack_vectors(struct user_process *process,
                                     const char *const *argv, size_t argc,
                                     size_t max_args,
                                     const char *const *envp, size_t envc,
                                     size_t max_env, size_t max_string)
{
    uint64_t stack_bottom = USER_STACK_TOP - USER_STACK_SIZE;
    uint64_t stack_pointer = USER_STACK_TOP;
    uint64_t argv_addresses[UAPI_EXEC_MAX_ARGS];
    uint64_t envp_addresses[UAPI_EXEC_MAX_ENV];
    uint64_t string_bytes = 0;
    uint64_t vector_bytes;
    uint64_t argument_count = (uint64_t)argc;
    uint64_t null_word = 0;
    uint64_t cursor;
    size_t i;

    if (argc > max_args || argc > UAPI_EXEC_MAX_ARGS ||
        envc > max_env || envc > UAPI_EXEC_MAX_ENV ||
        (argc != 0u && argv == NULL) || (envc != 0u && envp == NULL)) {
        return false;
    }

    for (i = 0; i < argc; i++) {
        size_t length;

        if (argv[i] == NULL) {
            return false;
        }
        length = strnlen(argv[i], max_string);
        if (length >= max_string) {
            return false;
        }
        string_bytes += (uint64_t)length + 1u;
    }
    for (i = 0; i < envc; i++) {
        size_t length;

        if (envp[i] == NULL) {
            return false;
        }
        length = strnlen(envp[i], max_string);
        if (length >= max_string) {
            return false;
        }
        string_bytes += (uint64_t)length + 1u;
    }

    vector_bytes = ((uint64_t)argc + (uint64_t)envc + 3u) * 8u;
    if (string_bytes + vector_bytes + 16u > USER_STACK_SIZE) {
        return false;
    }

    if (!vm_area_add(process, stack_bottom, USER_STACK_TOP,
                     UAPI_PROT_READ | UAPI_PROT_WRITE, UAPI_MAP_PRIVATE,
                     VM_AREA_STACK, NULL, 0)) {
        return false;
    }

    /*
     * Copy strings from the top of the stack downward, then place the vector
     * words below them. The final RSP is 16-byte aligned so the user _start
     * stub can call C code with the SysV stack discipline.
     */
    for (i = 0; i < argc; i++) {
        size_t length = strlen(argv[i]);

        stack_pointer -= (uint64_t)length + 1u;
        if (!vm_copy_to_process(process, stack_pointer, argv[i],
                                length + 1u)) {
            return false;
        }
        argv_addresses[i] = stack_pointer;
    }
    for (i = 0; i < envc; i++) {
        size_t length = strlen(envp[i]);

        stack_pointer -= (uint64_t)length + 1u;
        if (!vm_copy_to_process(process, stack_pointer, envp[i],
                                length + 1u)) {
            return false;
        }
        envp_addresses[i] = stack_pointer;
    }

    cursor = (stack_pointer - vector_bytes) & ~0xFull;
    if (cursor < stack_bottom) {
        return false;
    }
    if (!vm_copy_to_process(process, cursor, &argument_count,
                            sizeof(argument_count))) {
        return false;
    }
    cursor += 8u;
    for (i = 0; i < argc; i++) {
        if (!vm_copy_to_process(process, cursor, &argv_addresses[i],
                                sizeof(argv_addresses[i]))) {
            return false;
        }
        cursor += 8u;
    }
    if (!vm_copy_to_process(process, cursor, &null_word, sizeof(null_word))) {
        return false;
    }
    cursor += 8u;
    for (i = 0; i < envc; i++) {
        if (!vm_copy_to_process(process, cursor, &envp_addresses[i],
                                sizeof(envp_addresses[i]))) {
            return false;
        }
        cursor += 8u;
    }
    if (!vm_copy_to_process(process, cursor, &null_word, sizeof(null_word))) {
        return false;
    }

    process->initial_rsp = (stack_pointer - vector_bytes) & ~0xFull;
    process->stack_bottom = stack_bottom;
    return true;
}

/*
 * User images reference __stack_chk_guard at this fixed address. Seed one
 * read-only page per process before ring 3 starts. Fork inherits the value
 * through the copied page and child->canary; only a fresh load reseeds it.
 */
static bool user_build_stack_guard(struct user_process *process)
{
    uint64_t address = UAPI_USER_STACK_GUARD_ADDRESS;
    uint64_t canary;

    if (!vm_area_add(process, address, address + KERNEL_PAGE_SIZE,
                     UAPI_PROT_READ | UAPI_PROT_WRITE, UAPI_MAP_PRIVATE,
                     VM_AREA_ANON, NULL, 0)) {
        return false;
    }
    if (!vm_ensure_page(process, address, true)) {
        return false;
    }

    canary = stack_protector_next_canary();
    if (!vm_copy_to_process(process, address, &canary, sizeof(canary))) {
        return false;
    }
    process->canary = canary;
    return vm_protect(process, address, KERNEL_PAGE_SIZE, UAPI_PROT_READ);
}

/*
 * The restorer is the return target installed below every signal handler.
 * It passes the frame pointer in rdi and invokes sigreturn; a rejected frame
 * exits the process instead of looping on the faulting instruction.
 */
static const uint8_t user_signal_restorer_code[] = {
    0xB8, 0x52, 0x00, 0x00, 0x00, /* mov $82, %eax        */
    0x48, 0x89, 0xE7,             /* mov %rsp, %rdi      */
    0x0F, 0x05,                   /* syscall             */
    0x48, 0x85, 0xC0,             /* test %rax, %rax     */
    0x79, 0x0C,                   /* jns 1f              */
    0xB8, 0x02, 0x00, 0x00, 0x00, /* mov $2, %eax        */
    0xBF, 0x7F, 0x00, 0x00, 0x00, /* mov $127, %edi      */
    0x0F, 0x05,                   /* syscall             */
    0x0F, 0x0B                    /* ud2                 */
};

static bool user_build_signal_restorer(struct user_process *process)
{
    uint64_t address = UAPI_USER_SIGNAL_RESTORER;
    uint64_t size = UAPI_USER_SIGNAL_RESTORER_SIZE;

    if (!vm_area_add(process, address, address + size,
                     UAPI_PROT_READ | UAPI_PROT_WRITE, UAPI_MAP_PRIVATE,
                     VM_AREA_SIGNAL_RESTORER, NULL, 0)) {
        return false;
    }
    if (!vm_ensure_page(process, address, true)) {
        return false;
    }
    if (!vm_copy_to_process(process, address, user_signal_restorer_code,
                            sizeof(user_signal_restorer_code))) {
        return false;
    }
    return vm_protect(process, address, size,
                      UAPI_PROT_READ | UAPI_PROT_EXEC);
}

static bool user_build_shadow_stack(struct user_process *process)
{
    const struct cpu_controls *controls = cpu_get_controls();

    process->shadow_stack_base = 0;
    process->shadow_stack_top = 0;

    if (!controls->user_shstk_enabled) {
        return true;
    }
    if (!vm_shadow_stack_create(process, UAPI_USER_SHADOW_STACK_BASE,
                                UAPI_USER_SHADOW_STACK_SIZE)) {
        return false;
    }

    process->shadow_stack_base = UAPI_USER_SHADOW_STACK_BASE;
    process->shadow_stack_top = UAPI_USER_SHADOW_STACK_TOP;
    {
        struct user_thread *leader = user_thread_leader(process);

        if (leader != NULL) {
            leader->shadow_stack_base = process->shadow_stack_base;
            leader->shadow_stack_top = process->shadow_stack_top;
        }
    }
    return true;
}

static bool user_load_elf_into(struct user_process *process, const void *elf,
                               size_t size, const char *const *argv,
                               size_t argc, size_t max_args,
                               const char *const *envp, size_t envc,
                               size_t max_env, size_t max_string,
                               const char **error, bool *invalid_image)
{
    struct elf_image image;
    uint64_t guard_start = UAPI_USER_STACK_GUARD_ADDRESS;
    uint64_t guard_end = guard_start + KERNEL_PAGE_SIZE;
    uint64_t restorer_start = UAPI_USER_SIGNAL_RESTORER;
    uint64_t restorer_end = restorer_start + UAPI_USER_SIGNAL_RESTORER_SIZE;

    if (invalid_image != NULL) {
        *invalid_image = false;
    }
    if (!elf_validate(elf, size, &image, error)) {
        if (invalid_image != NULL) {
            *invalid_image = true;
        }
        return false;
    }

    if (image.entry < USER_IMAGE_BASE ||
        image.entry >= USER_STACK_TOP - USER_STACK_SIZE) {
        if (error != NULL) {
            *error = "entry point is outside the user image window";
        }
        if (invalid_image != NULL) {
            *invalid_image = true;
        }
        return false;
    }
    if ((image.entry >= guard_start && image.entry < guard_end) ||
        (image.entry >= restorer_start && image.entry < restorer_end)) {
        if (error != NULL) {
            *error = "entry point overlaps a fixed user page";
        }
        if (invalid_image != NULL) {
            *invalid_image = true;
        }
        return false;
    }

    for (uint32_t i = 0; i < image.segment_count; i++) {
        const struct elf_segment *segment = &image.segments[i];
        uint64_t end = segment->virtual_address + segment->memory_size;

        if (segment->virtual_address < USER_IMAGE_BASE ||
            end > USER_STACK_TOP - USER_STACK_SIZE) {
            if (error != NULL) {
                *error = "segment is outside the user image window";
            }
            if (invalid_image != NULL) {
                *invalid_image = true;
            }
            return false;
        }
        if ((segment->virtual_address < guard_end && end > guard_start) ||
            (segment->virtual_address < restorer_end && end > restorer_start)) {
            if (error != NULL) {
                *error = "segment overlaps a fixed user page";
            }
            if (invalid_image != NULL) {
                *invalid_image = true;
            }
            return false;
        }
        if (!user_load_segment(process, segment, elf)) {
            if (error != NULL) {
                *error = "failed to map an ELF segment";
            }
            return false;
        }
    }

    if (!user_build_stack_vectors(process, argv, argc, max_args, envp, envc,
                                  max_env, max_string)) {
        if (error != NULL) {
            *error = "failed to build the user stack";
        }
        return false;
    }
    if (!user_build_stack_guard(process)) {
        if (error != NULL) {
            *error = "failed to seed the user stack guard";
        }
        return false;
    }
    if (!user_build_signal_restorer(process)) {
        if (error != NULL) {
            *error = "failed to create the signal restorer";
        }
        return false;
    }
    if (!user_build_shadow_stack(process)) {
        if (error != NULL) {
            *error = "failed to create the user shadow stack";
        }
        return false;
    }

    process->entry = image.entry;
    process->loaded = true;
    return true;
}

bool user_process_load(struct user_process *process, const void *elf,
                       size_t size, const char *argument0, const char **error)
{
    const char *argv[1];

    if (error != NULL) {
        *error = NULL;
    }
    if (process == NULL || elf == NULL) {
        if (error != NULL) {
            *error = "invalid user process or ELF image";
        }
        return false;
    }

    memset(process, 0, sizeof(*process));
    process->thread_id = -1;
    process->used = true;
    process->capabilities = UAPI_CAP_ALL;
    user_signal_process_init(process);
    for (uint32_t i = 0; i < UAPI_CONTAINER_SECCOMP_WORDS; i++) {
        process->seccomp_allow[i] = UINT64_MAX;
    }
    process->nsproxy = nsproxy_get(ns_current_proxy());
    if (process->nsproxy == NULL) {
        process->used = false;
        if (error != NULL) {
            *error = "namespace initialization is not available";
        }
        return false;
    }
    if (!user_process_address_space_create(process)) {
        user_process_release_namespaces(process);
        if (error != NULL) {
            *error = "failed to create a process address space";
        }
        return false;
    }
    if (!vm_register_process(process)) {
        if (error != NULL) {
            *error = "process table is full";
        }
        user_process_address_space_destroy(process);
        user_process_release_namespaces(process);
        return false;
    }

    /*
     * Mark the process loaded before populating image pages: vm_ensure_page()
     * resolves through the normal fault path, which refuses to service a
     * process that is not yet loaded.
     */
    process->loaded = true;

    argv[0] = argument0 != NULL ? argument0 : "";
    if (!user_load_elf_into(process, elf, size, argv, 1u, 1u, NULL, 0u, 0u,
                            USER_ARG_MAX, error, NULL)) {
        user_process_destroy(process);
        return false;
    }

    statistics.loaded++;
    return true;
}

bool user_process_load_module_index(struct user_process *process,
                                    uint32_t module_index,
                                    const char *argument0,
                                    const char **error)
{
    const struct kernel_module *module = module_get(module_index);
    const char *argument;

    if (module == NULL) {
        if (error != NULL) {
            *error = "no boot module is available";
        }
        return false;
    }

    if (argument0 != NULL) {
        argument = argument0;
    } else {
        argument = module->path[0] != '\0' ? module->path : "/init";
    }
    return user_process_load(process, module->data, module->size, argument,
                             error);
}

bool user_process_load_module(struct user_process *process, const char **error)
{
    return user_process_load_module_index(process, 0, NULL, error);
}

static void user_prepare_ring3(struct user_process *process)
{
    struct percpu *cpu = percpu_current();
    struct user_thread *thread = user_current_thread();
    uint64_t stack_top = sched_current_stack_top();

    if (stack_top == 0) {
        stack_top = cpu->kernel_stack_top;
    }

    /*
     * The hardware interrupt path uses TSS.rsp0 and the syscall path reads
     * %gs:syscall_stack_top. Both name the current scheduler thread's kernel
     * stack, which is abandoned by the ring-3 entry frame. Publish the
     * process root for the iretq path; the kernel root stays active while
     * any C code runs.
     */
    cpu->syscall_stack_top = stack_top;
    cpu->syscall_user_rsp = 0;
    cpu->tss.rsp0 = stack_top;
    cpu->user_cr3 = process->user_cr3 != 0 ? process->user_cr3
                                           : process->root;
    cpu->user_fs_base = thread != NULL ? thread->fs_base : 0;
    /*
     * A first ring-3 entry bypasses the scheduler switch that normally
     * publishes IA32_PL3_SSP. Install the thread's own shadow-stack top so a
     * CET-enabled clone starts at its private window.
     */
    if (cpu_get_controls()->user_shstk_enabled) {
        uint64_t ssp = thread != NULL ? thread->shadow_stack_top
                                      : process->shadow_stack_top;

        if (ssp != 0) {
            cpu_write_msr(MSR_IA32_PL3_SSP, ssp);
        }
    }
}

static KERNEL_NORETURN void user_enter(struct user_process *process)
{
    user_prepare_ring3(process);
    statistics.entered++;
    user_cpu_note(0u);

    pr_info("user: entering pid=%d tid=%d entry=0x%llx rsp=0x%llx",
            process->pid, process->tid, (unsigned long long)process->entry,
            (unsigned long long)process->initial_rsp);

    usermode_enter(process->entry, process->initial_rsp);
}

static void user_thread_entry(void *argument)
{
    struct user_process *process = argument;

    if (process == NULL || !process->loaded) {
        kpanic("user: thread entered without a loaded process");
    }
    user_enter(process);
}

static void user_fork_thread_entry(void *argument)
{
    struct user_process *process = argument;
    struct user_thread *thread;

    if (process == NULL || !process->loaded) {
        kpanic("user: fork thread entered without a loaded process");
    }
    thread = user_thread_leader(process);
    if (thread == NULL) {
        kpanic("user: fork thread entered without a leader thread");
    }
    /*
     * fork() publishes the scheduler slot before the leader metadata,
     * live-thread count, and scheduling parameters are complete. On a remote
     * CPU the child can be picked immediately, so it waits here until the
     * creator releases it.
     */
    while (!atomic_load_acquire(&thread->ready)) {
        sched_yield();
    }
    user_prepare_ring3(process);
    statistics.entered++;
    user_cpu_note(3u);
    pr_info("user: resuming pid=%d tid=%d entry=0x%llx rsp=0x%llx",
            process->pid, process->tid, (unsigned long long)process->entry,
            (unsigned long long)process->initial_rsp);
    usermode_resume(&process->fork_frame);
}

static void user_clone_thread_entry(void *argument)
{
    struct user_thread *thread = argument;
    struct user_process *process;

    if (thread == NULL || thread->process == NULL) {
        kpanic("user: clone thread entered without a thread record");
    }
    process = thread->process;
    if (!process->loaded) {
        kpanic("user: clone thread entered without a loaded process");
    }
    /*
     * clone() publishes the scheduler slot before the startup frame and
     * kernel-side thread metadata are complete. On a remote CPU the new
     * thread can be picked immediately, so it waits here until the creator
     * releases it.
     */
    while (!atomic_load_acquire(&thread->ready)) {
        sched_yield();
    }
    user_prepare_ring3(process);
    statistics.entered++;
    user_cpu_note(2u);
    pr_info("user: clone start pid=%d tid=%d rsp=0x%llx fs=0x%llx",
            process->pid, thread->tid,
            (unsigned long long)thread->startup_frame.rsp,
            (unsigned long long)thread->fs_base);
    usermode_resume(&thread->startup_frame);
}

bool user_process_start(struct user_process *process)
{
    struct user_thread *leader;
    int thread_id;
    uint32_t cpu;

    if (process == NULL || !process->loaded || process->started ||
        process->root == 0) {
        return false;
    }

    if (process->pid == 0) {
        process->pid = user_alloc_pid();
    }
    if (process->pid_map_count == 0) {
        user_pid_map_assign(process, nsproxy_pid(process->nsproxy),
                            (uint32_t)process->pid);
    }
    leader = user_thread_leader(process);
    if (leader == NULL) {
        return false;
    }
    leader->shadow_stack_base = process->shadow_stack_base;
    leader->shadow_stack_top = process->shadow_stack_top;

    cpu = user_pick_cpu();
    process->started = true;
    thread_id = sched_create_user("user-proc", user_thread_entry, process, cpu,
                                  process, leader,
                                  process->user_cr3 != 0 ? process->user_cr3
                                                         : process->root,
                                  process->shadow_stack_top, 0, false);
    if (thread_id < 0) {
        process->started = false;
        pr_error("user: no scheduler slot for pid=%d", process->pid);
        return false;
    }

    leader->sched_id = thread_id;
    leader->tid = thread_id + 1;
    process->thread_id = thread_id;
    process->tid = leader->tid;
    user_thread_publish(process, leader);
    statistics.started++;
    trace_record(UAPI_TRACE_CAT_USER, UAPI_TRACE_USER_START,
                 (uint64_t)(int64_t)process->pid,
                 (uint64_t)(int64_t)thread_id);
    pr_info("user: pid=%d scheduled as tid=%d on cpu[%u]",
            process->pid, leader->tid, cpu);
    return true;
}

bool user_process_wait(struct user_process *process, uint32_t timeout_seconds)
{
    bool interrupts_were_enabled;
    uint64_t deadline;
    bool completed = false;

    if (process == NULL || !process->started) {
        return false;
    }

    interrupts_were_enabled = user_interrupts_enabled();
    deadline = user_deadline(timeout_seconds);
    interrupts_enable();

    for (;;) {
        if (atomic_load_acquire(&process->completed) &&
            user_process_retired(process)) {
            completed = true;
            break;
        }
        if (cpu_read_tsc() >= deadline) {
            break;
        }
        /*
         * Do not spin and do not halt with work queued. TCG can run with a
         * single host thread, so a busy kernel wait on the BSP starves a
         * user thread scheduled on another CPU. Yielding through the
         * scheduler hands this CPU to a queued init thread immediately, and
         * parks on the idle thread only when nothing else is runnable.
         * A plain halt() here depends on the next LAPIC timer interrupt to
         * wake the CPU; when both vCPUs are halted with a populated run
         * queue, that wakeup can be lost and the boot thread never observes
         * the completed init process.
         */
        sched_yield_idle();
    }

    user_restore_interrupts(interrupts_were_enabled);
    return completed;
}

void user_process_destroy(struct user_process *process)
{
    if (process == NULL) {
        return;
    }

    user_futex_process_destroy(process);
    for (uint32_t i = 0; i < USER_MAX_THREADS; i++) {
        if (process->threads[i].used && process->threads[i].sched_id >= 0) {
            sched_release_thread(process->threads[i].sched_id);
            process->threads[i].sched_id = -1;
        }
        process->threads[i].used = false;
        process->threads[i].exited = true;
        process->threads[i].released = true;
        process->threads[i].ready = false;
    }
    process->live_threads = 0;
    if (process->root != 0) {
        vm_process_destroy(process);
        vm_unregister_process(process);
        user_process_address_space_destroy(process);
    }
    user_close_all_fds(process);
    user_process_release_namespaces(process);
    user_process_release_rootfs(process);
    container_process_exit(process);

    process->vma_count = 0;
    process->page_count = 0;
    process->loaded = false;
    process->started = false;
    process->thread_id = -1;
    process->tid = 0;
    process->pid = 0;
    process->parent_pid = 0;
    process->exit_status = 0;
    process->exit_signal = 0;
    process->used = false;
    memset(&process->fork_frame, 0, sizeof(process->fork_frame));
}

long user_fork_current(struct syscall_frame *frame)
{
    struct user_process *parent = user_current_process();
    struct user_process *child;
    struct user_thread *parent_thread = user_current_thread();
    struct user_thread *leader;
    uint64_t child_ssp = 0;
    uint64_t child_fs_base = parent_thread != NULL ? parent_thread->fs_base : 0;
    int thread_id;

    if (frame == NULL) {
        return -UAPI_EINVAL;
    }
    if (parent == NULL) {
        return -UAPI_EPERM;
    }
    if (!user_group_single_threaded(parent)) {
        statistics.fork_eagain++;
        return -UAPI_EAGAIN;
    }

    child = user_process_alloc();
    if (child == NULL) {
        return -UAPI_EAGAIN;
    }
    child->parent_pid = parent->pid;
    child->uid = parent->uid;
    child->gid = parent->gid;
    child->ssbd_policy = parent->ssbd_policy;
    child->nsproxy = nsproxy_clone(parent->nsproxy, parent->pending_pid_ns);
    if (child->nsproxy == NULL) {
        user_process_free(child);
        return -UAPI_ENOMEM;
    }
    if (!user_process_address_space_create(child)) {
        user_process_release_namespaces(child);
        user_process_free(child);
        return -UAPI_ENOMEM;
    }
    if (!vm_register_process(child)) {
        user_process_address_space_destroy(child);
        user_process_release_namespaces(child);
        user_process_free(child);
        return -UAPI_EAGAIN;
    }

    child->capabilities = parent->capabilities;
    child->seccomp_active = parent->seccomp_active;
    for (uint32_t i = 0; i < UAPI_CONTAINER_SECCOMP_WORDS; i++) {
        child->seccomp_allow[i] = parent->seccomp_allow[i];
    }
    if (parent->container != NULL &&
        !container_attach(child, parent->container)) {
        user_process_destroy(child);
        user_process_free(child);
        return -UAPI_EAGAIN;
    }

    /*
     * A chroot is per-process state. The child stays in the same mount
     * namespace, so it inherits the pinned anchor and releases its own
     * reference when it exits.
     */
    if (parent->fs_root != NULL) {
        vfs_dentry_ref(parent->fs_root);
        child->fs_root = parent->fs_root;
    }

    for (int fd = 3; fd < (int)USER_MAX_FDS; fd++) {
        if (parent->fds[fd].used) {
            if (parent->fds[fd].vfs_file != NULL) {
                vfs_file_ref(parent->fds[fd].vfs_file);
            } else if (parent->fds[fd].file != NULL) {
                vm_file_ref(parent->fds[fd].file);
            } else if (parent->fds[fd].socket != NULL) {
                net_socket_ref(parent->fds[fd].socket);
            }
            child->fds[fd] = parent->fds[fd];
        }
    }

    if (!vm_clone(parent, child)) {
        user_process_destroy(child);
        user_process_free(child);
        return -UAPI_ENOMEM;
    }

    child->loaded = true;
    child->entry = parent->entry;
    child->initial_rsp = parent->initial_rsp;
    child->stack_bottom = parent->stack_bottom;
    child->canary = parent->canary;
    child->shadow_stack_base = parent->shadow_stack_base;
    child->shadow_stack_top = parent->shadow_stack_top;
    user_signal_process_fork(child, parent);
    leader = user_thread_leader(child);
    if (leader != NULL) {
        leader->shadow_stack_base = child->shadow_stack_base;
        leader->shadow_stack_top = child->shadow_stack_top;
        leader->fs_base = child_fs_base;
        leader->ready = false;
    }
    if (child->shadow_stack_top != 0) {
        /*
         * vm_clone() deep-copied the shadow-stack pages. The syscall entry
         * already saved the parent's live SSP in IA32_PL3_SSP; resume the
         * child at the same frame depth in its private copy.
         */
        child_ssp = cpu_read_msr(MSR_IA32_PL3_SSP);
        cet_record_shadow_stack_fork();
    }
    child->fork_frame = *frame;
    child->fork_frame.rax = 0;
    child->pid = user_alloc_pid();
    user_pid_map_assign(child, nsproxy_pid(child->nsproxy),
                        (uint32_t)child->pid);
    child->started = true;

    thread_id = sched_create_user("user-fork", user_fork_thread_entry, child,
                                  user_pick_cpu(), child,
                                  user_thread_leader(child),
                                  child->user_cr3 != 0 ? child->user_cr3
                                                       : child->root,
                                  child_ssp, child_fs_base, false);
    if (thread_id < 0) {
        child->started = false;
        user_process_destroy(child);
        user_process_free(child);
        return -UAPI_EAGAIN;
    }

    if (leader != NULL) {
        leader->sched_id = thread_id;
        leader->tid = thread_id + 1;
    }
    child->thread_id = thread_id;
    child->tid = thread_id + 1;
    user_thread_publish(child, leader);

    /*
     * Scheduling parameters are inherited across fork. The child is queued on
     * the same CPU, so the syscall path applies this before the child can run.
     */
    {
        struct sched_thread_info parent_info;

        if (sched_get_thread_info(sched_current_thread_id(), &parent_info)) {
            (void)sched_set_thread_parameters(thread_id, parent_info.nice,
                                              parent_info.slice_ns);
        }
    }
    if (leader != NULL) {
        atomic_store_release(&leader->ready, true);
    }

    statistics.started++;
    statistics.forks++;
    trace_record(UAPI_TRACE_CAT_USER, UAPI_TRACE_USER_START,
                 (uint64_t)(int64_t)child->pid,
                 (uint64_t)(int64_t)thread_id);
    pr_info("user: fork parent=%d child=%d tid=%d", parent->pid, child->pid,
            child->tid);
    {
        uint32_t visible = user_pid_in_ns(child,
                                           nsproxy_pid(parent->nsproxy));

        return visible != 0 ? (long)visible : (long)child->pid;
    }
}

static bool user_clone_shadow_stack(struct user_thread *thread)
{
    const struct cpu_controls *controls = cpu_get_controls();
    uint64_t base;

    thread->shadow_stack_base = 0;
    thread->shadow_stack_top = 0;
    if (!controls->user_shstk_enabled) {
        return true;
    }
    if (thread->index >= UAPI_USER_THREAD_SHADOW_STACK_MAX) {
        return false;
    }
    base = UAPI_USER_THREAD_SHADOW_STACK(thread->index);
    if (!vm_shadow_stack_create(thread->process, base,
                                UAPI_USER_SHADOW_STACK_SIZE)) {
        return false;
    }
    thread->shadow_stack_base = base;
    thread->shadow_stack_top = base + UAPI_USER_SHADOW_STACK_SIZE;
    return true;
}

long user_clone_current(struct syscall_frame *frame, uint64_t flags,
                        uint64_t child_stack, uint64_t child_tid,
                        uint64_t tls)
{
    struct user_process *process = user_current_process();
    struct user_thread *parent_thread = user_current_thread();
    struct user_thread *thread;
    int sched_id;

    statistics.clone_calls++;
    if (frame == NULL || process == NULL || !process->loaded ||
        process->root == 0 || parent_thread == NULL) {
        return -UAPI_EPERM;
    }
    if ((flags & UAPI_CLONE_THREAD_REQUIRED) != UAPI_CLONE_THREAD_REQUIRED ||
        (flags & ~UAPI_CLONE_THREAD_SUPPORTED) != 0) {
        statistics.clone_eagain++;
        return -UAPI_EINVAL;
    }
    if (child_stack == 0 || (child_stack & 0xFull) != 0) {
        statistics.clone_eagain++;
        return -UAPI_EINVAL;
    }
    if (!user_range_valid(child_stack - sizeof(uint64_t), sizeof(uint64_t),
                          true)) {
        statistics.clone_eagain++;
        return -UAPI_EFAULT;
    }
    if ((flags & UAPI_CLONE_CHILD_CLEARTID) != 0 &&
        (child_tid == 0 ||
         !user_range_valid(child_tid, sizeof(uint32_t), true))) {
        statistics.clone_eagain++;
        return -UAPI_EFAULT;
    }
    if ((flags & UAPI_CLONE_SETTLS) != 0 &&
        tls >= USER_ADDRESS_LIMIT) {
        statistics.clone_eagain++;
        return -UAPI_EINVAL;
    }

    thread = user_thread_alloc(process);
    if (thread == NULL) {
        statistics.clone_eagain++;
        return -UAPI_EAGAIN;
    }
    thread->leader = false;
    thread->fs_base = (flags & UAPI_CLONE_SETTLS) != 0
                          ? tls
                          : parent_thread->fs_base;
    thread->clear_tid = (flags & UAPI_CLONE_CHILD_CLEARTID) != 0
                            ? child_tid
                            : 0;
    thread->signal_blocked = parent_thread->signal_blocked;
    thread->signal_pending = 0;
    thread->signal_cookie = stack_protector_next_canary();
    if (thread->signal_cookie == 0) {
        thread->signal_cookie = 0x4d34395448524541ull;
    }
    thread->signal_stopped = false;
    thread->ready = false;
    thread->startup_frame = *frame;
    thread->startup_frame.rax = 0;
    thread->startup_frame.rsp = child_stack;

    if (!user_clone_shadow_stack(thread)) {
        thread->exited = true;
        thread->released = true;
        statistics.clone_eagain++;
        return -UAPI_EAGAIN;
    }

    sched_id = sched_create_user(
        "user-thread", user_clone_thread_entry, thread, user_pick_cpu(),
        process, thread,
        process->user_cr3 != 0 ? process->user_cr3 : process->root,
        thread->shadow_stack_top, thread->fs_base, true);
    if (sched_id < 0) {
        if (thread->shadow_stack_top != 0) {
            (void)vm_shadow_stack_destroy(process,
                                          thread->shadow_stack_base,
                                          UAPI_USER_SHADOW_STACK_SIZE);
        }
        thread->exited = true;
        thread->released = true;
        statistics.clone_eagain++;
        return -UAPI_EAGAIN;
    }
    thread->sched_id = sched_id;
    thread->tid = sched_id + 1;
    user_thread_publish(process, thread);
    atomic_store_release(&thread->ready, true);

    trace_record(UAPI_TRACE_CAT_USER, UAPI_TRACE_USER_START,
                 (uint64_t)(int64_t)process->pid,
                 (uint64_t)(int64_t)thread->tid);
    pr_info("user: clone pid=%d tid=%d parent_tid=%d rsp=0x%llx fs=0x%llx",
            process->pid, thread->tid, parent_thread->tid,
            (unsigned long long)child_stack,
            (unsigned long long)thread->fs_base);
    return thread->tid;
}

struct user_exec_snapshot {
    uint64_t root;
    uint64_t user_cr3;
    uint16_t pcid;
    uint32_t vma_count;
    uint32_t page_count;
    bool loaded;
    uint64_t entry;
    uint64_t initial_rsp;
    uint64_t stack_bottom;
    uint64_t canary;
    uint64_t shadow_stack_base;
    uint64_t shadow_stack_top;
    struct vm_area vmas[VM_MAX_AREAS];
};

static void user_exec_snapshot_save(struct user_exec_snapshot *snapshot,
                                    const struct user_process *process)
{
    snapshot->root = process->root;
    snapshot->user_cr3 = process->user_cr3;
    snapshot->pcid = process->pcid;
    snapshot->vma_count = process->vma_count;
    snapshot->page_count = process->page_count;
    snapshot->loaded = process->loaded;
    snapshot->entry = process->entry;
    snapshot->initial_rsp = process->initial_rsp;
    snapshot->stack_bottom = process->stack_bottom;
    snapshot->canary = process->canary;
    snapshot->shadow_stack_base = process->shadow_stack_base;
    snapshot->shadow_stack_top = process->shadow_stack_top;
    memcpy(snapshot->vmas, process->vmas, sizeof(snapshot->vmas));
}

static void user_exec_snapshot_restore(const struct user_exec_snapshot *snapshot,
                                       struct user_process *process)
{
    process->root = snapshot->root;
    process->user_cr3 = snapshot->user_cr3;
    process->pcid = snapshot->pcid;
    process->vma_count = snapshot->vma_count;
    process->page_count = snapshot->page_count;
    process->loaded = snapshot->loaded;
    process->entry = snapshot->entry;
    process->initial_rsp = snapshot->initial_rsp;
    process->stack_bottom = snapshot->stack_bottom;
    process->canary = snapshot->canary;
    process->shadow_stack_base = snapshot->shadow_stack_base;
    process->shadow_stack_top = snapshot->shadow_stack_top;
    memcpy(process->vmas, snapshot->vmas, sizeof(process->vmas));
}

static void user_exec_clear_frame(struct syscall_frame *frame, uint64_t entry,
                                  uint64_t stack_pointer)
{
    memset(frame, 0, sizeof(*frame));
    frame->cs = 0x23u;      /* GDT user code selector, RPL 3 */
    frame->ss = 0x1Bu;      /* GDT user data selector, RPL 3 */
    frame->rflags = 0x202u; /* IF=1 plus the architectural reserved bit */
    frame->rip = entry;
    frame->rsp = stack_pointer;
}

long user_exec_current(struct syscall_frame *frame, const void *elf,
                       size_t size, const char *const *argv, size_t argc,
                       const char *const *envp, size_t envc)
{
    struct user_process *process = user_current_process();
    struct user_exec_snapshot old;
    struct user_exec_snapshot staged;
    const char *error = NULL;
    bool invalid_image = false;
    bool interrupts_were_enabled;
    long status = 0;

    if (frame == NULL || elf == NULL || size == 0) {
        return -UAPI_EINVAL;
    }
    if (process == NULL || !process->loaded || process->root == 0 ||
        process->thread_id < 0) {
        return -UAPI_EPERM;
    }
    if (!user_group_single_threaded(process)) {
        statistics.exec_eagain++;
        return -UAPI_EAGAIN;
    }
    if (argc > UAPI_EXEC_MAX_ARGS || envc > UAPI_EXEC_MAX_ENV ||
        (argc != 0u && argv == NULL) || (envc != 0u && envp == NULL)) {
        return -UAPI_E2BIG;
    }

    interrupts_were_enabled = user_interrupts_enabled();
    interrupts_disable();

    user_exec_snapshot_save(&old, process);

    /*
     * Stage a complete replacement address space in the live process slot.
     * The identity, namespaces, root, descriptors, and accounting stay put;
     * only the VM fields are reset while the new image is built. No failure
     * below publishes any of the staged state.
     */
    process->root = 0;
    process->user_cr3 = 0;
    process->pcid = 0;
    process->vma_count = 0;
    process->page_count = 0;
    process->entry = 0;
    process->initial_rsp = 0;
    process->stack_bottom = 0;
    process->canary = 0;
    process->shadow_stack_base = 0;
    process->shadow_stack_top = 0;
    process->loaded = true;

    if (!user_process_address_space_create(process)) {
        status = -UAPI_ENOMEM;
        goto fail_restore;
    }
    if (!user_load_elf_into(process, elf, size, argv, argc,
                            UAPI_EXEC_MAX_ARGS, envp, envc,
                            UAPI_EXEC_MAX_ENV, UAPI_EXEC_MAX_STRING, &error,
                            &invalid_image)) {
        pr_warn("exec: image load failed: %s",
                error != NULL ? error : "unknown error");
        status = invalid_image ? -UAPI_ENOEXEC : -UAPI_ENOMEM;
        goto fail_destroy_staged;
    }

    user_exec_snapshot_save(&staged, process);

    /*
     * Publish the new root to the scheduler before any old resource is
     * released. The running thread is the only user of this process, so a
     * successful update here is the commit point.
     */
    {
        struct user_thread *thread = user_current_thread();
        int sched_id = thread != NULL ? thread->sched_id
                                      : process->thread_id;

        if (!sched_update_user_thread(sched_id, staged.user_cr3,
                                      staged.shadow_stack_top, 0)) {
            status = -UAPI_EINVAL;
            goto fail_destroy_staged;
        }
        if (thread != NULL) {
            thread->fs_base = 0;
            thread->shadow_stack_base = staged.shadow_stack_base;
            thread->shadow_stack_top = staged.shadow_stack_top;
        }
    }

    /*
     * Close-on-exec descriptors are released only after the new image has
     * been fully built. A failed exec therefore leaves the descriptor table
     * exactly as it was.
     */
    for (int fd = 3; fd < (int)USER_MAX_FDS; fd++) {
        if (process->fds[fd].used &&
            (process->fds[fd].flags & UAPI_O_CLOEXEC) != 0) {
            user_fd_close(process, fd);
        }
    }

    /*
     * Tear down the old address space with the saved VM state installed, then
     * publish the staged state. vm_process_destroy() releases the old pages
     * and file references and returns their container charge.
     */
    user_exec_snapshot_restore(&old, process);
    vm_process_destroy(process);
    user_process_address_space_destroy(process);
    user_exec_snapshot_restore(&staged, process);

    /*
     * The syscall return path restores CR3 from the per-CPU slot. Publish the
     * new root and shadow-stack top with interrupts still disabled so no
     * interrupt or scheduling path can observe a half-committed process.
     */
    percpu_current()->user_cr3 = staged.user_cr3 != 0
                                     ? staged.user_cr3
                                     : staged.root;
    percpu_current()->user_fs_base = 0;
    if (cpu_get_controls()->user_shstk_enabled) {
        cpu_write_msr(MSR_IA32_PL3_SSP, staged.shadow_stack_top);
    }

    /*
     * A successful exec resets caught dispositions to default, keeps
     * ignored dispositions, preserves the blocked mask, and clears pending
     * deliveries and the active signal frame. A failed exec has already
     * returned without touching this state.
     */
    user_signal_process_exec(process);
    user_exec_clear_frame(frame, staged.entry, staged.initial_rsp);
    statistics.execs++;
    user_restore_interrupts(interrupts_were_enabled);
    return 0;

fail_destroy_staged:
    vm_process_destroy(process);
    user_process_address_space_destroy(process);
fail_restore:
    user_exec_snapshot_restore(&old, process);
    user_restore_interrupts(interrupts_were_enabled);
    return status;
}

long user_waitpid_current(int pid, int *status, int options)
{
    struct user_process *parent = user_current_process();

    if (parent == NULL) {
        return -UAPI_EPERM;
    }
    if (options != 0 || (pid != -1 && pid <= 0)) {
        return -UAPI_EINVAL;
    }
    if (status != NULL &&
        !user_range_valid((uint64_t)(uintptr_t)status, sizeof(*status),
                          true)) {
        return -UAPI_EFAULT;
    }

    for (;;) {
        struct user_process *child = NULL;

        for (uint32_t i = 0; i < VM_MAX_PROCESSES; i++) {
            struct user_process *candidate = &process_pool[i];

            if (!candidate->used || !candidate->started ||
                candidate->parent_pid != parent->pid) {
                continue;
            }
            if (pid != -1 &&
                user_pid_in_ns(candidate, ns_current_pid()) !=
                    (uint32_t)pid) {
                continue;
            }
            child = candidate;
            break;
        }
        if (child == NULL) {
            return -UAPI_ECHILD;
        }

        if (atomic_load_acquire(&child->completed) &&
            user_process_retired(child)) {
            uint32_t visible = user_pid_in_ns(child, ns_current_pid());
            int child_pid = visible != 0 ? (int)visible : child->pid;
            int exit_status = child->exit_status;

            if (child->exit_signal != 0) {
                exit_status = (int)(UAPI_WAIT_STATUS_SIGNAL_BIT |
                                    ((uint32_t)child->exit_signal & 0x7fu));
            }
            if (status != NULL &&
                !copy_to_user(status, &exit_status, sizeof(exit_status))) {
                return -UAPI_EFAULT;
            }
            statistics.waits++;
            statistics.reaps++;
            user_process_destroy(child);
            user_process_free(child);
            return child_pid;
        }
        /*
         * The child may be running on another CPU. Park this CPU on idle
         * when it has nothing else to run so single-threaded TCG can make
         * progress on the child's vCPU instead of spinning here.
         */
        sched_yield_idle();
    }
}

/*
 * Exit one schedulable thread. The thread group only becomes complete when
 * the last thread leaves; until then the shared address space, descriptors,
 * and namespaces remain alive for the survivors. The leader's exit status is
 * preserved for waitpid() even when non-leaders exit first. A non-leader
 * record is marked released immediately after its last use so a later clone
 * can reuse the bounded slot once the scheduler has retired it.
 */
static void user_thread_finish(struct user_thread *thread, int status,
                               int signal)
{
    struct user_process *process = thread->process;
    bool last;

    thread->exited = true;
    if (thread->leader) {
        process->exit_status = status;
        process->exit_signal = signal;
        process->failed = signal != 0 || status != 0;
    }
    user_futex_thread_exit(process, thread);
    last = atomic_fetch_sub(&process->live_threads, 1u) <= 1u;
    statistics.thread_exits++;
    user_cpu_note(1u);
    if (last) {
        atomic_store_release(&process->completed, true);
        statistics.exited++;
    }
    thread->released = !thread->leader;
}

void user_exit_current(int status)
{
    struct user_process *process = user_current_process();
    struct user_thread *thread = user_current_thread();

    if (process == NULL) {
        kpanic("user: exit syscall without an active process");
    }
    if (thread == NULL) {
        thread = user_thread_leader(process);
    }
    if (thread == NULL) {
        kpanic("user: exit without a thread record");
    }

    trace_record(UAPI_TRACE_CAT_USER, UAPI_TRACE_USER_EXIT,
                 (uint64_t)(int64_t)process->pid,
                 (uint64_t)(int64_t)status);
    pr_info("user: pid=%d tid=%d exited status=%d", process->pid,
            thread->tid, status);
    user_thread_finish(thread, status, 0);
    sched_exit();
}

void user_exit_from_signal(int signal)
{
    struct user_process *process = user_current_process();
    struct user_thread *thread = user_current_thread();

    if (process == NULL) {
        kpanic("user: signal exit without an active process");
    }
    if (thread == NULL) {
        thread = user_thread_leader(process);
    }
    if (thread == NULL) {
        kpanic("user: signal exit without a thread record");
    }
    pr_info("user: pid=%d tid=%d killed by signal %d", process->pid,
            thread->tid, signal);
    user_thread_finish(thread, 128 + signal, signal);
    sched_exit();
}

void user_terminate_from_exception(const struct exception_frame *frame)
{
    struct user_process *process = user_current_process();

    if (frame == NULL) {
        kpanic("user: exception termination without a frame");
    }
    if (process == NULL) {
        kpanic("user: CPL3 exception without an active process vector=%llu rip=0x%llx",
               (unsigned long long)frame->vector,
               (unsigned long long)frame->rip);
    }

    struct user_thread *thread = user_current_thread();
    int signal = user_signal_from_exception(frame->vector);

    if (thread == NULL) {
        thread = user_thread_leader(process);
    }
    if (thread == NULL) {
        kpanic("user: exception termination without a thread record");
    }
    statistics.faults++;
    trace_record(UAPI_TRACE_CAT_USER, UAPI_TRACE_USER_FAULT, frame->vector,
                 frame->rip);

    pr_error("user: pid=%d tid=%d terminated vector=%llu (%s) error=0x%llx rip=0x%llx cr2=0x%llx",
             process->pid, thread->tid,
             (unsigned long long)frame->vector,
             exception_name(frame->vector),
             (unsigned long long)frame->error_code,
             (unsigned long long)frame->rip,
             (unsigned long long)cpu_read_cr2());
    user_thread_finish(thread, 128 + (int)frame->vector, signal);
    sched_exit();
}

bool user_start_init(void)
{
    const char *error = NULL;

    if (init_started) {
        return false;
    }
    if (!user_init()) {
        return false;
    }
    if (!user_process_load_module(&init_process, &error)) {
        pr_error("user: cannot load the init module: %s",
                 error != NULL ? error : "unknown error");
        return false;
    }
    if (!user_process_start(&init_process)) {
        user_process_destroy(&init_process);
        return false;
    }

    init_started = true;
    return true;
}

bool user_wait_init(uint32_t timeout_seconds, int *status)
{
    if (!init_started || !user_process_wait(&init_process, timeout_seconds)) {
        return false;
    }
    if (status != NULL) {
        *status = init_process.exit_status;
    }
    return true;
}

void user_destroy_init(void)
{
    if (!init_started || !init_process.completed) {
        return;
    }
    user_process_destroy(&init_process);
    init_started = false;
}

bool user_range_valid(uint64_t address, size_t length, bool write)
{
    struct user_process *process = user_current_process();

    if (length == 0) {
        return true;
    }
    if (process == NULL ||
        !vm_process_range_valid(process, address, length, write)) {
        statistics.rejected_user_ranges++;
        return false;
    }
    return true;
}

bool copy_from_user(void *destination, const void *source, size_t length)
{
    struct user_process *process = user_current_process();

    if (length == 0) {
        return true;
    }
    if (process == NULL ||
        !user_range_valid((uint64_t)(uintptr_t)source, length, false)) {
        return false;
    }
    return vm_copy_from_process(process, destination,
                                (uint64_t)(uintptr_t)source, length);
}

bool copy_to_user(void *destination, const void *source, size_t length)
{
    struct user_process *process = user_current_process();

    if (length == 0) {
        return true;
    }
    if (process == NULL ||
        !user_range_valid((uint64_t)(uintptr_t)destination, length, true)) {
        return false;
    }
    return vm_copy_to_process(process, (uint64_t)(uintptr_t)destination,
                              source, length);
}
