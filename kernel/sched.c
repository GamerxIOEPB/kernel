#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/apic.h>
#include <kernel/atomic.h>
#include <kernel/boot.h>
#include <kernel/compiler.h>
#include <kernel/container.h>
#include <kernel/cpu.h>
#include <kernel/eevdf.h>
#include <kernel/io.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/paging.h>
#include <kernel/panic.h>
#include <kernel/percpu.h>
#include <kernel/printf.h>
#include <kernel/sched.h>
#include <kernel/smp.h>
#include <kernel/speculation.h>
#include <kernel/spinlock.h>
#include <kernel/stack_protector.h>
#include <kernel/string.h>
#include <kernel/timer.h>
#include <kernel/trace.h>
#include <kernel/user.h>

#define SCHED_IRQ_FLAG (1ull << 9)
#define SCHED_START_TIMEOUT_SECONDS 5u

struct thread {
    int id;
    volatile uint32_t state;
    volatile bool started;
    bool is_idle;
    bool is_boot;
    uint32_t cpu;
    char name[SCHED_NAME_SIZE];
    void (*entry)(void *);
    void *argument;
    void *process;
    uint64_t cr3;
    uint64_t user_ssp;
    uint64_t rsp;
    uint64_t stack_guard;
    uint64_t canary;
    uint64_t stack_bottom;
    uint64_t stack_top;
    struct eevdf_entity ee;
    uint32_t slice_ticks;
    uint32_t slice_left;
    uint64_t ticks;
    uint64_t switches;
    uint64_t slice_expirations;
};

struct sched_cpu_state {
    struct sched_cpu_info info;
    int current;
    int idle;
    struct eevdf_rq rq;
    volatile bool need_resched;
    bool slice_expired;
};

struct sched_stack {
    uint8_t guard[KERNEL_PAGE_SIZE] KERNEL_ALIGNED(4096);
    uint8_t data[SCHED_STACK_SIZE] KERNEL_ALIGNED(16);
} KERNEL_ALIGNED(4096);

extern char kernel_stack_bottom[];
extern char kernel_stack_top[];

void context_switch(uint64_t *old_rsp, uint64_t new_rsp);
void thread_entry_trampoline(void);
void sched_thread_bootstrap(struct thread *thread);

static void sched_schedule(bool preempted);


static struct thread threads[SCHED_MAX_THREADS];
static struct sched_stack thread_stacks[SCHED_MAX_THREADS];
static struct sched_cpu_state cpu_states[KERNEL_MAX_CPUS];

uint64_t sched_stack_guard(uint32_t index)
{
    if (index >= SCHED_MAX_THREADS) {
        return 0;
    }
    return (uint64_t)(uintptr_t)thread_stacks[index].guard;
}

uint64_t sched_stack_bottom(uint32_t index)
{
    if (index >= SCHED_MAX_THREADS) {
        return 0;
    }
    return (uint64_t)(uintptr_t)thread_stacks[index].data;
}

uint64_t sched_stack_top(uint32_t index)
{
    if (index >= SCHED_MAX_THREADS) {
        return 0;
    }
    return (uint64_t)(uintptr_t)(thread_stacks[index].data +
                                 SCHED_STACK_SIZE);
}
static struct sched_stats statistics;
static struct spinlock sched_lock = SPINLOCK_INITIALIZER;
static bool sched_initialized;
static uint32_t sched_cpus;

static void sched_idle_entry(void *argument)
{
    (void)argument;

    for (;;) {
        interrupts_enable();
        halt();
        interrupts_disable();
    }
}

static uint64_t sched_build_initial_context(uint64_t stack_top,
                                             struct thread *thread)
{
    uint64_t *stack = (uint64_t *)(uintptr_t)(stack_top & ~0xFull);

    /*
     * Mirror the frame pushed by context_switch(), lowest address first:
     * RFLAGS, R15, R14, R13, R12, RBX, RBP, return address.
     */
    *--stack = (uint64_t)(uintptr_t)thread_entry_trampoline;
    *--stack = 0; /* rbp */
    *--stack = 0; /* rbx */
    *--stack = (uint64_t)(uintptr_t)thread; /* r12: trampoline argument */
    *--stack = 0; /* r13 */
    *--stack = 0; /* r14 */
    *--stack = 0; /* r15 */
    *--stack = SCHED_IRQ_FLAG; /* IF=1: the new thread runs preemptible */

    return (uint64_t)(uintptr_t)stack;
}

static int sched_alloc_thread_locked(void)
{
    for (uint32_t i = 0; i < SCHED_MAX_THREADS; i++) {
        if (atomic_load_relaxed(&threads[i].state) == THREAD_UNUSED) {
            return (int)i;
        }
    }
    return -1;
}

static uint32_t sched_thread_state(const struct thread *thread)
{
    return atomic_load_acquire(&thread->state);
}

static bool sched_rq_enqueue(struct sched_cpu_state *cpu_state,
                             struct thread *thread)
{
    if (!eevdf_enqueue(&cpu_state->rq, &thread->ee)) {
        return false;
    }
    cpu_state->info.ready_count = cpu_state->rq.count;
    return true;
}

static bool sched_rq_dequeue(struct sched_cpu_state *cpu_state,
                             struct thread *thread)
{
    if (!eevdf_dequeue(&cpu_state->rq, &thread->ee)) {
        return false;
    }
    cpu_state->info.ready_count = cpu_state->rq.count;
    return true;
}

static uint32_t sched_slice_ticks(uint64_t slice_ns)
{
    uint64_t ticks = slice_ns / TIMER_PERIOD_NS;

    if (ticks == 0) {
        ticks = 1;
    }
    if (ticks > UINT32_MAX) {
        ticks = UINT32_MAX;
    }
    return (uint32_t)ticks;
}

static void sched_setup_thread(struct thread *thread, uint32_t id,
                               const char *name, uint32_t cpu, bool is_idle,
                               bool is_boot, uint64_t stack_bottom,
                               uint64_t stack_top, uint64_t stack_guard)
{
    thread->id = (int)id;
    thread->state = THREAD_BLOCKED;
    thread->started = false;
    thread->is_idle = is_idle;
    thread->is_boot = is_boot;
    thread->cpu = cpu;
    strlcpy(thread->name, name, sizeof(thread->name));
    thread->entry = is_idle ? sched_idle_entry : NULL;
    thread->argument = NULL;
    thread->process = NULL;
    thread->cr3 = 0;
    thread->user_ssp = 0;
    thread->stack_bottom = stack_bottom;
    thread->stack_top = stack_top;
    thread->stack_guard = stack_guard;

    /*
     * A boot thread is adopted in place and its live frames were compiled
     * against the CPU's boot guard, so it must keep that exact value. Idle and
     * ordinary threads start on a fresh stack and receive their own canary.
     */
    thread->canary = is_boot ? stack_protector_cpu_guard(cpu)
                             : stack_protector_next_canary();

    eevdf_entity_init(&thread->ee, 0, EEVDF_DEFAULT_SLICE_NS);
    thread->slice_ticks = sched_slice_ticks(EEVDF_DEFAULT_SLICE_NS);
    thread->slice_left = thread->slice_ticks;
    thread->ticks = 0;
    thread->switches = 0;
    thread->slice_expirations = 0;

    /*
     * A boot thread is adopted in place: it already has a live call stack and
     * will publish its real RSP on its first context switch. Building a
     * synthetic frame below stack_top would overwrite the stack it is
     * currently executing on.
     */
    if (is_boot) {
        thread->rsp = 0;
    } else {
        thread->rsp = sched_build_initial_context(stack_top, thread);
    }
}

bool sched_init(void)
{
    if (sched_initialized) {
        return true;
    }

    sched_cpus = percpu_cpu_count();
    if (sched_cpus == 0 || sched_cpus > KERNEL_MAX_CPUS) {
        pr_error("sched: invalid detected CPU count %u",
                 (unsigned int)sched_cpus);
        return false;
    }

    memset(threads, 0, sizeof(threads));
    memset(cpu_states, 0, sizeof(cpu_states));
    memset(&statistics, 0, sizeof(statistics));

    for (uint32_t cpu = 0; cpu < KERNEL_MAX_CPUS; cpu++) {
        cpu_states[cpu].current = -1;
        cpu_states[cpu].idle = -1;
        cpu_states[cpu].info.current_id = -1;
        cpu_states[cpu].need_resched = false;
        cpu_states[cpu].slice_expired = false;
        eevdf_rq_init(&cpu_states[cpu].rq);
    }

    for (uint32_t cpu = 0; cpu < sched_cpus; cpu++) {
        int id = sched_alloc_thread_locked();
        struct thread *thread;
        uint64_t bottom;
        uint64_t top;
        char name[SCHED_NAME_SIZE];

        if (id < 0) {
            pr_error("sched: thread table is too small for idle threads");
            return false;
        }

        thread = &threads[id];
        bottom = percpu_stack_bottom(cpu, PERCPU_STACK_IDLE);
        top = percpu_stack_bottom(cpu, PERCPU_STACK_IDLE) +
              PERCPU_IDLE_STACK_SIZE;
        if (bottom == 0 || top == 0) {
            pr_error("sched: CPU %u has no idle stack", cpu);
            return false;
        }

        ksnprintf(name, sizeof(name), "cpu%u-idle", cpu);
        sched_setup_thread(thread, (uint32_t)id, name, cpu, true, false,
                           bottom, top,
                           percpu_stack_guard(cpu, PERCPU_STACK_IDLE));
        cpu_states[cpu].idle = id;
    }

    /*
     * Static thread stacks are part of the kernel image. Removing their guard
     * pages turns stack overflow into a deterministic page fault.
     */
    for (uint32_t i = 0; i < SCHED_MAX_THREADS; i++) {
        uint64_t guard = (uint64_t)(uintptr_t)thread_stacks[i].guard;

        if (!paging_unmap_page(guard)) {
            kpanic("sched: failed to unmap static stack guard 0x%llx",
                   (unsigned long long)guard);
        }
    }

    sched_initialized = true;
    pr_info("sched: EEVDF initialized idle threads=%u threads=%u slice=%llu ns nice0_weight=%u",
            (unsigned int)sched_cpus, SCHED_MAX_THREADS,
            (unsigned long long)EEVDF_DEFAULT_SLICE_NS,
            (unsigned int)EEVDF_WEIGHT_NICE0);
    return true;
}

void sched_start(void)
{
    struct sched_cpu_state *cpu_state;
    struct thread *thread;
    uint32_t cpu = percpu_index();
    int id;
    uint64_t flags;
    char name[SCHED_NAME_SIZE];

    if (!sched_initialized) {
        kpanic("sched: sched_start before sched_init");
    }
    if (cpu >= sched_cpus) {
        kpanic("sched: BSP index %u is outside the CPU set",
               (unsigned int)cpu);
    }

    flags = spinlock_lock_irqsave(&sched_lock);
    cpu_state = &cpu_states[cpu];
    if (cpu_state->current >= 0) {
        spinlock_unlock_irqrestore(&sched_lock, flags);
        return;
    }

    id = sched_alloc_thread_locked();
    if (id < 0) {
        spinlock_unlock_irqrestore(&sched_lock, flags);
        kpanic("sched: no slot for the BSP boot thread");
    }

    thread = &threads[id];
    ksnprintf(name, sizeof(name), "cpu%u-boot", cpu);
    sched_setup_thread(thread, (uint32_t)id, name, cpu, false, true,
                       (uint64_t)(uintptr_t)kernel_stack_bottom,
                       (uint64_t)(uintptr_t)kernel_stack_top,
                       0);
    thread->rsp = 0;
    thread->state = THREAD_RUNNING;
    thread->started = true;
    eevdf_rearm(&thread->ee);
    thread->slice_left = thread->slice_ticks;

    cpu_state->current = id;
    cpu_state->info.current_id = id;
    strlcpy(cpu_state->info.current_name, thread->name,
            sizeof(cpu_state->info.current_name));
    cpu_state->info.enabled = true;

    spinlock_unlock_irqrestore(&sched_lock, flags);

    pr_info("sched: cpu[%u] adopted boot context id=%d name=%s", cpu, id,
            thread->name);
}

static uint64_t sched_timeout_deadline(uint32_t seconds)
{
    uint64_t frequency = boot_tsc_frequency();

    if (frequency == 0) {
        const struct cpu_info *cpu = cpu_get_info();

        if (cpu != NULL) {
            frequency = cpu->tsc_frequency;
        }
    }
    if (frequency == 0) {
        frequency = 1000000000ull;
    }
    return cpu_read_tsc() + frequency * seconds;
}

bool sched_start_all_cpus(void)
{
    uint32_t bsp = percpu_bsp()->index;
    uint32_t online = percpu_online_count();
    uint64_t deadline;

    if (!sched_initialized) {
        pr_error("sched: start_all_cpus before sched_init");
        return false;
    }

    sched_start();
    if (!timer_start()) {
        pr_error("sched: BSP timer could not be started");
        return false;
    }

    /*
     * Publishing the flag releases every AP from the boot park loop. The IPI
     * is required because a halted CPU does not observe a memory store.
     */
    atomic_store_release(&smp_scheduler_ready, true);

    for (uint32_t cpu = 0; cpu < sched_cpus; cpu++) {
        if (cpu == bsp || !percpu_cpu_is_online(cpu)) {
            continue;
        }
        if (atomic_load_acquire(&cpu_states[cpu].info.enabled)) {
            continue;
        }
        if (!apic_send_ipi(percpu_get(cpu)->lapic_id, SMP_IPI_RESCHEDULE)) {
            pr_error("sched: failed to wake cpu[%u]", cpu);
            return false;
        }
    }

    deadline = sched_timeout_deadline(SCHED_START_TIMEOUT_SECONDS);
    for (;;) {
        uint32_t enabled = 0;

        for (uint32_t cpu = 0; cpu < sched_cpus; cpu++) {
            if (percpu_cpu_is_online(cpu) &&
                atomic_load_acquire(&cpu_states[cpu].info.enabled)) {
                enabled++;
            }
        }

        if (enabled == online) {
            break;
        }
        if (cpu_read_tsc() >= deadline) {
            pr_error("sched: only %u of %u online CPUs entered the scheduler",
                     (unsigned int)enabled, (unsigned int)online);
            return false;
        }
        cpu_relax();
    }

    pr_info("sched: scheduler active on %u CPUs", (unsigned int)online);
    return true;
}

void sched_ap_enter(uint32_t cpu_index)
{
    struct sched_cpu_state *cpu_state;
    struct thread *thread;
    struct percpu *cpu;
    int id;
    uint64_t flags;
    char name[SCHED_NAME_SIZE];

    if (!sched_initialized || cpu_index >= sched_cpus) {
        kpanic("sched: invalid AP scheduler entry for cpu[%u]", cpu_index);
    }

    cpu = percpu_get(cpu_index);
    if (cpu == NULL) {
        kpanic("sched: no per-CPU state for cpu[%u]", cpu_index);
    }

    flags = spinlock_lock_irqsave(&sched_lock);
    cpu_state = &cpu_states[cpu_index];
    if (cpu_state->current >= 0) {
        spinlock_unlock_irqrestore(&sched_lock, flags);
        return;
    }

    id = sched_alloc_thread_locked();
    if (id < 0) {
        spinlock_unlock_irqrestore(&sched_lock, flags);
        kpanic("sched: no slot for the cpu[%u] boot thread", cpu_index);
    }

    thread = &threads[id];
    ksnprintf(name, sizeof(name), "cpu%u-boot", cpu_index);
    sched_setup_thread(thread, (uint32_t)id, name, cpu_index, false, true,
                       percpu_stack_bottom(cpu_index, PERCPU_STACK_BOOT),
                       percpu_stack_bottom(cpu_index, PERCPU_STACK_BOOT) +
                           PERCPU_BOOT_STACK_SIZE,
                       percpu_stack_guard(cpu_index, PERCPU_STACK_BOOT));
    thread->rsp = 0;
    thread->state = THREAD_RUNNING;
    thread->started = true;
    eevdf_rearm(&thread->ee);
    thread->slice_left = thread->slice_ticks;

    cpu_state->current = id;
    cpu_state->info.current_id = id;
    strlcpy(cpu_state->info.current_name, thread->name,
            sizeof(cpu_state->info.current_name));

    spinlock_unlock_irqrestore(&sched_lock, flags);

    if (!timer_start_ap(cpu_index)) {
        kpanic("sched: failed to start the timer on cpu[%u]", cpu_index);
    }

    /*
     * The AP boot context has done its job. Park it forever, publish scheduler
     * readiness, and switch to the idle thread (or to a thread that was
     * queued for this CPU before the scheduler came online).
     */
    flags = spinlock_lock_irqsave(&sched_lock);
    thread->state = THREAD_BLOCKED;
    cpu_state->info.enabled = true;
    spinlock_unlock(&sched_lock);
    (void)flags;

    pr_info("sched: cpu[%u] boot context id=%d parked; entering scheduler",
            cpu_index, id);

    sched_schedule(false);

    for (;;) {
        interrupts_disable();
        halt();
    }
}

static void sched_schedule(bool preempted)
{
    uint32_t cpu = percpu_index();
    struct sched_cpu_state *cpu_state;
    struct thread *old = NULL;
    struct thread *next;
    struct eevdf_entity *next_entity;
    uint64_t flags;
    int old_id;
    int next_id = -1;
    bool slice_expired;

    if (!sched_initialized || cpu >= sched_cpus) {
        return;
    }

    cpu_state = &cpu_states[cpu];
    flags = spinlock_lock_irqsave(&sched_lock);

    /*
     * Every scheduling decision consumes the pending preemption request.
     * Interrupt-context requests are recorded by sched_tick() and
     * sched_ipi_reschedule() and are only serviced from sched_irq_exit(), so
     * the exception nesting depth is back to zero before any stack switch.
     */
    slice_expired = cpu_state->slice_expired;
    cpu_state->need_resched = false;
    cpu_state->slice_expired = false;

    old_id = cpu_state->current;
    if (old_id >= 0) {
        old = &threads[old_id];
    }

    /*
     * A wakeup or reschedule IPI does not force a context switch. The running
     * entity keeps the CPU while it is still eligible and its deadline is
     * earlier than the best runnable entity's deadline. An expired slice
     * always opens a new decision.
     */
    if (old != NULL && sched_thread_state(old) == THREAD_RUNNING &&
        !old->is_idle && preempted && !slice_expired &&
        !eevdf_preempts(&cpu_state->rq, &old->ee)) {
        spinlock_unlock_irqrestore(&sched_lock, flags);
        return;
    }

    /*
     * Put a still-runnable current entity back on the run queue. enqueue()
     * recomputes its deadline from the virtual runtime it consumed.
     */
    if (old != NULL && sched_thread_state(old) == THREAD_RUNNING &&
        !old->is_idle) {
        atomic_store_release(&old->state, THREAD_READY);
        if (!sched_rq_enqueue(cpu_state, old)) {
            spinlock_unlock_irqrestore(&sched_lock, flags);
            kpanic("sched: run queue overflow on cpu[%u]", cpu);
        }
    }

    next_entity = eevdf_pick(&cpu_state->rq);
    if (next_entity != NULL) {
        next = container_of(next_entity, struct thread, ee);
        next_id = next->id;
    } else {
        next_id = cpu_state->idle;
    }

    if (next_id < 0) {
        spinlock_unlock_irqrestore(&sched_lock, flags);
        return;
    }

    next = &threads[next_id];
    if (old == NULL) {
        /*
         * This path is only reachable if a CPU entered the scheduler without
         * adopting its boot context. Refuse to switch rather than dereference
         * a null stack pointer.
         */
        spinlock_unlock_irqrestore(&sched_lock, flags);
        kpanic("sched: cpu[%u] has no current thread", cpu);
    }

    if (next_id == old_id) {
        /*
         * The current thread won the pick again, or idle had nothing to do.
         * Remove the temporary queue entry and keep running.
         */
        if (next->ee.queued) {
            (void)sched_rq_dequeue(cpu_state, next);
        }
        atomic_store_release(&next->state, THREAD_RUNNING);
        next->slice_left = next->slice_ticks;
        spinlock_unlock_irqrestore(&sched_lock, flags);
        return;
    }

    if (old->is_idle) {
        atomic_store_release(&old->state, THREAD_BLOCKED);
    }
    if (next->ee.queued) {
        (void)sched_rq_dequeue(cpu_state, next);
    }
    atomic_store_release(&next->state, THREAD_RUNNING);
    next->slice_left = next->slice_ticks;
    next->switches++;

    cpu_state->current = next_id;
    cpu_state->info.current_id = next_id;
    strlcpy(cpu_state->info.current_name, next->name,
            sizeof(cpu_state->info.current_name));
    cpu_state->info.switches++;
    statistics.switches++;
    if (preempted) {
        statistics.preemptions++;
        cpu_state->info.preemptions++;
        if (!slice_expired) {
            statistics.deadline_preemptions++;
        }
    }
    if (next->is_idle) {
        statistics.idle_entries++;
    }

    trace_record(UAPI_TRACE_CAT_SCHED, UAPI_TRACE_SCHED_SWITCH,
                 (uint64_t)(int64_t)old_id, (uint64_t)(int64_t)next_id);
    if (preempted) {
        trace_record(UAPI_TRACE_CAT_SCHED, UAPI_TRACE_SCHED_PREEMPT,
                     (uint64_t)(int64_t)old_id, (uint64_t)(int64_t)next_id);
    }

    spinlock_unlock(&sched_lock);

    /*
     * Every thread runs on a kernel stack mapped by the kernel image. Install
     * the next thread's privilege-transition stack and publish the process
     * root it must return through. KPTI keeps every ring-0 path on the full
     * kernel PML4; the entry/return stubs are the only code that activates a
     * process root, immediately before iretq. Interrupts are still disabled,
     * so no ring-3 entry can observe a stale TSS.rsp0 or user_cr3.
     */
    struct percpu *current_cpu = percpu_current();
    uint64_t kernel_cr3 = paging_pml4_physical();

    current_cpu->tss.rsp0 = next->stack_top;
    current_cpu->syscall_stack_top = next->stack_top;
    current_cpu->user_cr3 = next->cr3;

    /*
     * Save the outgoing user's architectural PL3 SSP and install the next
     * thread's. The processor stores the live SSP in IA32_PL3_SSP on every
     * CPL3 -> CPL0 transition (syscall, interrupt, exception), so the value
     * read here belongs to the thread being switched out. The MSR only
     * exists when user SHSTK is active; touching it on a non-CET CPU would
     * raise #GP. Kernel threads receive zero so no stale user SSP survives.
     */
    if (cpu_get_controls()->user_shstk_enabled) {
        if (old != NULL && old->process != NULL) {
            old->user_ssp = cpu_read_msr(MSR_IA32_PL3_SSP);
        }
        cpu_write_msr(MSR_IA32_PL3_SSP,
                      next->process != NULL ? next->user_ssp : 0);
    }

    if (cpu_read_cr3() != kernel_cr3) {
        cpu_write_cr3(kernel_cr3);
    }

    /*
     * M32: a switch to a different user process is an address-space boundary,
     * so discharge the branch predictor with IBPB before the next context can
     * run. Kernel-only threads keep the current predictor state.
     */
    speculation_context_switch(old != NULL ? old->process : NULL,
                               next->process);

    /*
     * Interrupts stay disabled through the switch. They are restored from the
     * resuming thread's own saved RFLAGS when its sched_schedule() frame
     * returns, so this thread's flag state cannot leak into another thread.
     *
     * The guard must be rebound after every instrumented operation in this
     * function and immediately before context_switch(). The stub that writes
     * MSR_IA32_FS_BASE carries no canary, and the only following call is the
     * assembly switch routine.
     */
    stack_protector_bind_guard(&next->canary);
    context_switch(&old->rsp, next->rsp);

    if ((flags & SCHED_IRQ_FLAG) != 0) {
        interrupts_enable();
    } else {
        interrupts_disable();
    }
}

static int sched_create_internal(const char *name, void (*entry)(void *),
                                 void *argument, uint32_t cpu_index,
                                 void *process, uint64_t cr3,
                                 uint64_t user_ssp)
{
    struct sched_cpu_state *cpu_state;
    struct thread *thread;
    int id;
    uint64_t flags;

    if (!sched_initialized) {
        return -1;
    }
    if (name == NULL || entry == NULL || cpu_index >= sched_cpus) {
        return -1;
    }
    if (!percpu_cpu_is_online(cpu_index)) {
        return -1;
    }

    flags = spinlock_lock_irqsave(&sched_lock);
    id = sched_alloc_thread_locked();
    if (id < 0) {
        spinlock_unlock_irqrestore(&sched_lock, flags);
        return -1;
    }

    thread = &threads[id];
    sched_setup_thread(thread, (uint32_t)id, name, cpu_index, false, false,
                       (uint64_t)(uintptr_t)thread_stacks[id].data,
                       (uint64_t)(uintptr_t)(thread_stacks[id].data +
                                             SCHED_STACK_SIZE),
                       (uint64_t)(uintptr_t)thread_stacks[id].guard);
    thread->entry = entry;
    thread->argument = argument;
    thread->process = process;
    thread->cr3 = cr3;
    thread->user_ssp = user_ssp;
    thread->state = THREAD_READY;

    cpu_state = &cpu_states[cpu_index];
    if (!sched_rq_enqueue(cpu_state, thread)) {
        stack_protector_retire_guard(&thread->canary);
        thread->state = THREAD_UNUSED;
        spinlock_unlock_irqrestore(&sched_lock, flags);
        return -1;
    }
    statistics.created++;

    bool wake = atomic_load_acquire(&cpu_state->info.enabled) &&
                cpu_index != percpu_index();
    uint32_t lapic_id = percpu_get(cpu_index)->lapic_id;

    spinlock_unlock_irqrestore(&sched_lock, flags);

    if (wake &&
        !apic_send_ipi(lapic_id, SMP_IPI_RESCHEDULE)) {
        pr_error("sched: failed to notify cpu[%u] of thread %d", cpu_index,
                 id);
    }

    return id;
}

int sched_create(const char *name, void (*entry)(void *), void *argument,
                 uint32_t cpu_index)
{
    return sched_create_internal(name, entry, argument, cpu_index, NULL, 0,
                                 0);
}

int sched_create_user(const char *name, void (*entry)(void *), void *argument,
                      uint32_t cpu_index, void *process, uint64_t cr3,
                      uint64_t user_ssp)
{
    if (process == NULL || cr3 == 0) {
        return -1;
    }
    return sched_create_internal(name, entry, argument, cpu_index, process,
                                 cr3, user_ssp);
}

bool sched_update_user_thread(int id, uint64_t cr3, uint64_t user_ssp)
{
    uint64_t flags;
    bool updated = false;

    if (id < 0 || id >= (int)SCHED_MAX_THREADS || cr3 == 0 ||
        !sched_initialized) {
        return false;
    }
    flags = spinlock_lock_irqsave(&sched_lock);
    if (sched_thread_state(&threads[id]) != THREAD_UNUSED &&
        sched_thread_state(&threads[id]) != THREAD_FINISHED) {
        threads[id].cr3 = cr3;
        threads[id].user_ssp = user_ssp;
        updated = true;
    }
    spinlock_unlock_irqrestore(&sched_lock, flags);
    return updated;
}

void sched_release_thread(int id)
{
    uint64_t flags;

    if (id < 0 || id >= (int)SCHED_MAX_THREADS || !sched_initialized) {
        return;
    }

    flags = spinlock_lock_irqsave(&sched_lock);
    if (id != cpu_states[percpu_index()].current &&
        sched_thread_state(&threads[id]) == THREAD_FINISHED) {
        /*
         * A finished thread never resumes. Rotate its guard before the slot
         * can be reused so a stale value does not outlive the thread; the
         * scheduler lock keeps a new allocation from racing the write.
         */
        stack_protector_retire_guard(&threads[id].canary);
        atomic_store_release(&threads[id].state, THREAD_UNUSED);
        threads[id].process = NULL;
        threads[id].cr3 = 0;
    }
    spinlock_unlock_irqrestore(&sched_lock, flags);
}

bool sched_thread_finished(int id)
{
    if (id < 0 || id >= (int)SCHED_MAX_THREADS) {
        return false;
    }
    if (sched_thread_state(&threads[id]) == THREAD_UNUSED) {
        return false;
    }
    return sched_thread_state(&threads[id]) == THREAD_FINISHED;
}

bool sched_thread_started(int id)
{
    if (id < 0 || id >= (int)SCHED_MAX_THREADS) {
        return false;
    }
    if (sched_thread_state(&threads[id]) == THREAD_UNUSED) {
        return false;
    }
    return atomic_load_acquire(&threads[id].started);
}

void sched_yield(void)
{
    uint64_t flags;
    int id;

    flags = spinlock_lock_irqsave(&sched_lock);
    statistics.yields++;
    spinlock_unlock_irqrestore(&sched_lock, flags);

    id = sched_current_thread_id();
    trace_record(UAPI_TRACE_CAT_SCHED, UAPI_TRACE_SCHED_YIELD,
                 (uint64_t)(int64_t)id, 0);
    sched_schedule(false);
}

void sched_exit(void)
{
    uint32_t cpu = percpu_index();
    struct sched_cpu_state *cpu_state = &cpu_states[cpu];
    struct thread *thread;
    int id;
    uint64_t flags;

    flags = spinlock_lock_irqsave(&sched_lock);
    id = cpu_state->current;
    if (id < 0) {
        spinlock_unlock_irqrestore(&sched_lock, flags);
        kpanic("sched: exit without a current thread on cpu[%u]", cpu);
    }

    thread = &threads[id];
    atomic_store_release(&thread->state, THREAD_FINISHED);
    statistics.finished++;
    spinlock_unlock(&sched_lock);

    sched_schedule(false);

    /* A finished thread must never resume. */
    for (;;) {
        interrupts_disable();
        halt();
    }
}

void sched_enter_idle(void)
{
    uint32_t cpu = percpu_index();
    struct sched_cpu_state *cpu_state;
    struct thread *thread;
    int id;
    uint64_t flags;

    if (!sched_initialized || cpu >= sched_cpus) {
        cpu_idle();
    }

    cpu_state = &cpu_states[cpu];
    flags = spinlock_lock_irqsave(&sched_lock);
    id = cpu_state->current;
    if (id >= 0) {
        thread = &threads[id];
        if (!thread->is_idle) {
            atomic_store_release(&thread->state, THREAD_BLOCKED);
        }
    }
    spinlock_unlock(&sched_lock);
    (void)flags;

    sched_schedule(false);

    for (;;) {
        interrupts_enable();
        halt();
        interrupts_disable();
    }
}

void sched_tick(void)
{
    uint32_t cpu = percpu_index();
    struct sched_cpu_state *cpu_state;
    struct thread *thread;
    uint64_t flags;

    if (!sched_initialized || cpu >= sched_cpus) {
        return;
    }

    cpu_state = &cpu_states[cpu];
    flags = spinlock_lock_irqsave(&sched_lock);

    cpu_state->info.ticks++;

    if (!atomic_load_acquire(&cpu_state->info.enabled) ||
        cpu_state->current < 0) {
        spinlock_unlock_irqrestore(&sched_lock, flags);
        return;
    }

    thread = &threads[cpu_state->current];
    thread->ticks++;

    /*
     * Idle is not part of the EEVDF run queue: its virtual runtime would
     * otherwise consume budget that no real entity earned.
     */
    if (thread->is_idle) {
        spinlock_unlock_irqrestore(&sched_lock, flags);
        return;
    }

    /*
     * Container CPU time is charged on the same 10 ms tick that drives
     * EEVDF. A quota breach requests a reschedule; sched_irq_exit() notices
     * the per-process flag and terminates the task with the container exit
     * status.
     */
    if (thread->process != NULL &&
        container_cpu_tick((struct user_process *)thread->process,
                           TIMER_PERIOD_NS)) {
        cpu_state->need_resched = true;
    }

    eevdf_account(&thread->ee, TIMER_PERIOD_NS);
    eevdf_update_min_vruntime(&cpu_state->rq, &thread->ee);

    if (thread->slice_left > 0) {
        thread->slice_left--;
    }
    if (thread->slice_left == 0) {
        thread->slice_left = thread->slice_ticks;
        thread->slice_expirations++;
        eevdf_rearm(&thread->ee);
        statistics.slice_expirations++;
        trace_record(UAPI_TRACE_CAT_SCHED, UAPI_TRACE_SCHED_SLICE,
                     (uint64_t)(int64_t)thread->id, thread->slice_ticks);
        if (cpu_state->rq.count > 0) {
            cpu_state->need_resched = true;
            cpu_state->slice_expired = true;
        }
    }

    spinlock_unlock_irqrestore(&sched_lock, flags);
}

void sched_ipi_reschedule(void)
{
    uint32_t cpu = percpu_index();
    struct sched_cpu_state *cpu_state;
    uint64_t flags;

    if (!sched_initialized || cpu >= sched_cpus) {
        return;
    }

    cpu_state = &cpu_states[cpu];
    flags = spinlock_lock_irqsave(&sched_lock);
    if (atomic_load_acquire(&cpu_state->info.enabled)) {
        cpu_state->need_resched = true;
    }
    spinlock_unlock_irqrestore(&sched_lock, flags);
}

void sched_irq_exit(void)
{
    uint32_t cpu = percpu_index();
    struct user_process *process;

    if (!sched_initialized || cpu >= sched_cpus) {
        return;
    }

    /*
     * A container CPU-quota breach is recorded by sched_tick(). Terminate the
     * offending task before the normal preemption path; user_exit_current()
     * switches away permanently and never returns.
     */
    process = sched_current_process();
    if (process != NULL && process->container_exit) {
        process->container_exit = false;
        user_exit_current(UAPI_CONTAINER_EXIT_CPU);
        return;
    }
    if (!atomic_load_acquire(&cpu_states[cpu].need_resched)) {
        return;
    }

    /*
     * The interrupt frame is part of the preempted thread's kernel stack. A
     * switch here is safe because exception_dispatch() has already decremented
     * the per-CPU nesting depth; the resumed thread returns from this call and
     * completes its iretq normally.
     */
    sched_schedule(true);
}

void sched_thread_bootstrap(struct thread *thread)
{
    if (thread == NULL) {
        kpanic("sched: bootstrap received a NULL thread");
    }

    atomic_store_release(&thread->started, true);
    thread->entry(thread->argument);
    sched_exit();
}

const struct sched_stats *sched_get_stats(void)
{
    return &statistics;
}

const struct sched_cpu_info *sched_get_cpu_info(uint32_t cpu_index)
{
    if (cpu_index >= sched_cpus) {
        return NULL;
    }
    return &cpu_states[cpu_index].info;
}

int sched_current_thread_id(void)
{
    uint32_t cpu = percpu_index();

    if (!sched_initialized || cpu >= sched_cpus) {
        return -1;
    }
    return atomic_load_acquire(&cpu_states[cpu].current);
}

void *sched_current_process(void)
{
    uint32_t cpu = percpu_index();
    uint64_t flags;
    void *process = NULL;
    int id;

    if (!sched_initialized || cpu >= sched_cpus) {
        return NULL;
    }

    flags = spinlock_lock_irqsave(&sched_lock);
    id = cpu_states[cpu].current;
    if (id >= 0) {
        process = threads[id].process;
    }
    spinlock_unlock_irqrestore(&sched_lock, flags);
    return process;
}

/*
 * The top of the current thread's kernel stack. User-mode entry uses this as
 * the privilege-transition stack: interrupts from CPL3 load TSS.rsp0 and the
 * syscall entry stub loads %gs:syscall_stack_top. Both must name the same
 * per-thread stack so a signal/syscall frame cannot land on another thread.
 */
uint64_t sched_current_stack_top(void)
{
    uint32_t cpu = percpu_index();
    uint64_t flags;
    uint64_t top = 0;
    int id;

    if (!sched_initialized || cpu >= sched_cpus) {
        return 0;
    }

    flags = spinlock_lock_irqsave(&sched_lock);
    id = cpu_states[cpu].current;
    if (id >= 0) {
        top = threads[id].stack_top;
    }
    spinlock_unlock_irqrestore(&sched_lock, flags);
    return top;
}

bool sched_thread_canary(int id, uint64_t *canary)
{
    uint64_t flags;

    if (!sched_initialized || canary == NULL || id < 0 ||
        id >= (int)SCHED_MAX_THREADS) {
        return false;
    }

    flags = spinlock_lock_irqsave(&sched_lock);
    if (sched_thread_state(&threads[id]) == THREAD_UNUSED) {
        spinlock_unlock_irqrestore(&sched_lock, flags);
        return false;
    }
    *canary = threads[id].canary;
    spinlock_unlock_irqrestore(&sched_lock, flags);
    return true;
}

uint64_t sched_current_canary(void)
{
    int id = sched_current_thread_id();
    uint64_t canary = 0;

    if (!sched_thread_canary(id, &canary)) {
        return 0;
    }
    return canary;
}

bool sched_get_thread_info(int id, struct sched_thread_info *info)
{
    struct thread *thread;
    uint64_t flags;

    if (!sched_initialized || info == NULL || id < 0 ||
        id >= (int)SCHED_MAX_THREADS) {
        return false;
    }

    flags = spinlock_lock_irqsave(&sched_lock);
    thread = &threads[id];
    if (sched_thread_state(thread) == THREAD_UNUSED) {
        spinlock_unlock_irqrestore(&sched_lock, flags);
        return false;
    }

    info->id = thread->id;
    info->state = sched_thread_state(thread);
    info->is_idle = thread->is_idle;
    info->queued = thread->ee.queued;
    info->running = cpu_states[thread->cpu].current == id;
    info->cpu = thread->cpu;
    info->nice = thread->ee.nice;
    info->weight = thread->ee.weight;
    info->slice_ticks = thread->slice_ticks;
    info->slice_left = thread->slice_left;
    info->slice_ns = thread->ee.slice_ns;
    info->vruntime_ns = thread->ee.vruntime;
    info->deadline_ns = thread->ee.deadline;
    info->ticks = thread->ticks;
    info->switches = thread->switches;
    info->slice_expirations = thread->slice_expirations;
    strlcpy(info->name, thread->name, sizeof(info->name));

    spinlock_unlock_irqrestore(&sched_lock, flags);
    return true;
}

bool sched_set_thread_parameters(int id, int nice, uint64_t slice_ns)
{
    struct thread *thread;
    uint64_t flags;

    if (!sched_initialized || id < 0 || id >= (int)SCHED_MAX_THREADS) {
        return false;
    }

    flags = spinlock_lock_irqsave(&sched_lock);
    thread = &threads[id];
    if (sched_thread_state(thread) == THREAD_UNUSED || thread->is_idle ||
        !eevdf_set_parameters(&thread->ee, nice, slice_ns)) {
        spinlock_unlock_irqrestore(&sched_lock, flags);
        return false;
    }

    thread->slice_ticks = sched_slice_ticks(slice_ns);
    thread->slice_left = thread->slice_ticks;
    spinlock_unlock_irqrestore(&sched_lock, flags);
    return true;
}

const char *sched_thread_state_name(uint32_t state)
{
    switch (state) {
    case THREAD_UNUSED:
        return "unused";
    case THREAD_READY:
        return "ready";
    case THREAD_RUNNING:
        return "running";
    case THREAD_BLOCKED:
        return "blocked";
    case THREAD_FINISHED:
        return "finished";
    default:
        return "unknown";
    }
}

uint64_t sched_cpu_min_vruntime(uint32_t cpu_index)
{
    uint64_t flags;
    uint64_t value;

    if (!sched_initialized || cpu_index >= sched_cpus) {
        return 0;
    }
    flags = spinlock_lock_irqsave(&sched_lock);
    value = cpu_states[cpu_index].rq.min_vruntime;
    spinlock_unlock_irqrestore(&sched_lock, flags);
    return value;
}

uint32_t sched_cpu_runqueue_count(uint32_t cpu_index)
{
    uint64_t flags;
    uint32_t value;

    if (!sched_initialized || cpu_index >= sched_cpus) {
        return 0;
    }
    flags = spinlock_lock_irqsave(&sched_lock);
    value = cpu_states[cpu_index].rq.count;
    spinlock_unlock_irqrestore(&sched_lock, flags);
    return value;
}

void sched_report(void)
{
    const struct sched_stats *stats = &statistics;

    pr_info("sched: created=%llu finished=%llu switches=%llu preemptions=%llu yields=%llu idle=%llu slices=%llu deadline_preemptions=%llu",
            (unsigned long long)stats->created,
            (unsigned long long)stats->finished,
            (unsigned long long)stats->switches,
            (unsigned long long)stats->preemptions,
            (unsigned long long)stats->yields,
            (unsigned long long)stats->idle_entries,
            (unsigned long long)stats->slice_expirations,
            (unsigned long long)stats->deadline_preemptions);

    for (uint32_t cpu = 0; cpu < sched_cpus; cpu++) {
        const struct sched_cpu_info *info = &cpu_states[cpu].info;

        pr_info("sched: cpu[%u] enabled=%u current=%d name=%s ready=%u switches=%llu preemptions=%llu ticks=%llu",
                cpu, info->enabled ? 1u : 0u, info->current_id,
                info->current_name, (unsigned int)info->ready_count,
                (unsigned long long)info->switches,
                (unsigned long long)info->preemptions,
                (unsigned long long)info->ticks);
        pr_info("sched: cpu[%u] eevdf min_vruntime=%llu runnable=%u",
                cpu,
                (unsigned long long)cpu_states[cpu].rq.min_vruntime,
                (unsigned int)cpu_states[cpu].rq.count);
    }
}
