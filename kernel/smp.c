#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/atomic.h>
#include <kernel/apic.h>
#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/idt.h>
#include <kernel/io.h>
#include <kernel/irq.h>
#include <kernel/log.h>
#include <kernel/microcode.h>
#include <kernel/panic.h>
#include <kernel/paging.h>
#include <kernel/percpu.h>
#include <kernel/sched.h>
#include <kernel/smp.h>
#include <kernel/spinlock.h>
#include <kernel/stack_protector.h>
#include <kernel/syscall.h>
#include <kernel/timer.h>

#define SMP_AP_BOOT_TIMEOUT_SECONDS 5u
#define SMP_TLB_TIMEOUT_SECONDS 5u
#define SMP_CALL_TIMEOUT_SECONDS 5u
#define SMP_RFLAGS_INTERRUPT 0x200ull

struct smp_call_slot {
    smp_call_function_t function;
    void *argument;
    volatile bool pending;
    volatile bool done;
};

void ap_entry(struct limine_mp_info *record);
void ap_main(struct ap_bootstrap *bootstrap);

static struct ap_bootstrap ap_bootstrap[KERNEL_MAX_CPUS];
static struct smp_call_slot call_slots[KERNEL_MAX_CPUS];
/*
 * One monotonically increasing acknowledgement counter per CPU. A shootdown
 * snapshots every peer counter, broadcasts the IPI, and waits for each peer
 * to advance past its snapshot.
 *
 * Per-CPU counters let independent shootdowns overlap safely; one flush
 * satisfies every request that was published before it. The wait re-enables
 * interrupts when the caller entered with them disabled (page faults arrive
 * through an interrupt gate), because two CPUs that fault at the same time
 * would otherwise wait for each other with interrupts masked and deadlock
 * until the timeout. Interrupts are restored before returning.
 */
static volatile uint64_t tlb_acknowledgements[KERNEL_MAX_CPUS];
static bool smp_initialized;

volatile bool smp_scheduler_ready;

static uint64_t smp_timeout_deadline(uint32_t seconds)
{
    uint64_t frequency = boot_tsc_frequency();
    uint64_t now = cpu_read_tsc();

    if (frequency == 0) {
        const struct cpu_info *cpu = cpu_get_info();
        if (cpu != NULL) {
            frequency = cpu->tsc_frequency;
        }
    }
    if (frequency == 0) {
        frequency = 1000000000ull;
    }
    return now + frequency * seconds;
}

static bool smp_time_expired(uint64_t deadline)
{
    return cpu_read_tsc() >= deadline;
}

static void smp_tlb_ipi_handler(uint64_t vector, struct exception_frame *frame)
{
    uint32_t cpu = percpu_index();

    (void)vector;
    (void)frame;

    paging_flush_tlb();
    if (cpu < KERNEL_MAX_CPUS) {
        atomic_fetch_add(&tlb_acknowledgements[cpu], 1u);
    }
}

static void smp_reschedule_ipi_handler(uint64_t vector,
                                       struct exception_frame *frame)
{
    (void)vector;
    (void)frame;

    sched_ipi_reschedule();
}

static void smp_ping_ipi_handler(uint64_t vector, struct exception_frame *frame)
{
    (void)vector;
    (void)frame;

    struct percpu *cpu = percpu_current();
    atomic_fetch_add(&cpu->ipi_count, 1u);
}

static void smp_call_ipi_handler(uint64_t vector, struct exception_frame *frame)
{
    (void)vector;
    (void)frame;

    struct percpu *cpu = percpu_current();
    struct smp_call_slot *slot = &call_slots[cpu->index];

    if (!atomic_load_acquire(&slot->pending)) {
        return;
    }

    smp_call_function_t function = slot->function;
    void *argument = slot->argument;

    function(argument);
    atomic_store_release(&slot->done, true);
    atomic_store_release(&slot->pending, false);
}

static bool smp_register_ipis(void)
{
    if (!irq_register(SMP_IPI_RESCHEDULE, smp_reschedule_ipi_handler) ||
        !irq_register(SMP_IPI_TLB, smp_tlb_ipi_handler) ||
        !irq_register(SMP_IPI_CALL, smp_call_ipi_handler) ||
        !irq_register(SMP_IPI_PING, smp_ping_ipi_handler)) {
        pr_error("smp: failed to register one or more IPI vectors");
        return false;
    }
    return true;
}

bool smp_init(void)
{
    const struct boot_mp_info *mp = boot_mp();
    const struct apic_info *apic = apic_get_info();
    uint32_t bsp_index;

    if (smp_initialized) {
        return true;
    }
    if (mp == NULL || !mp->available) {
        pr_error("smp: bootloader did not provide an MP response");
        return false;
    }
    if (mp->cpu_count == 0 || mp->cpu_count > KERNEL_MAX_CPUS) {
        pr_error("smp: invalid MP CPU count %u", (unsigned int)mp->cpu_count);
        return false;
    }
    bsp_index = mp->bsp_index;
    if (bsp_index >= mp->cpu_count) {
        pr_error("smp: BSP index %u is outside the CPU set", bsp_index);
        return false;
    }
    if (mp->cpus[bsp_index].lapic_id != apic->lapic_id) {
        pr_error("smp: BSP LAPIC mismatch: MP=%u APIC=%u",
                 (unsigned int)mp->cpus[bsp_index].lapic_id,
                 (unsigned int)apic->lapic_id);
        return false;
    }
    if (percpu_cpu_count() != mp->cpu_count ||
        percpu_bsp()->index != bsp_index) {
        pr_error("smp: per-CPU layout does not match the MP response");
        return false;
    }

    if (!smp_register_ipis()) {
        return false;
    }

    for (uint32_t i = 0; i < mp->cpu_count; i++) {
        if (i == bsp_index) {
            continue;
        }

        struct percpu *cpu = percpu_get(i);
        if (cpu == NULL) {
            pr_error("smp: no per-CPU state for index %u", i);
            return false;
        }

        ap_bootstrap[i].stack_top = cpu->kernel_stack_top;
        ap_bootstrap[i].cr3 = paging_pml4_physical();
        ap_bootstrap[i].cpu_index = i;
        ap_bootstrap[i].lapic_id = mp->cpus[i].lapic_id;
        ap_bootstrap[i].fs_base = stack_protector_cpu_base(i);
        ap_bootstrap[i].gs_base = (uint64_t)(uintptr_t)cpu;

        if (!boot_mp_release_cpu(i, ap_entry,
                                 (uint64_t)(uintptr_t)&ap_bootstrap[i])) {
            pr_error("smp: failed to release AP %u", i);
            return false;
        }
        pr_info("smp: released cpu[%u] lapic=%u stack=0x%llx cr3=0x%llx fs=0x%llx",
                i, (unsigned int)mp->cpus[i].lapic_id,
                (unsigned long long)ap_bootstrap[i].stack_top,
                (unsigned long long)ap_bootstrap[i].cr3,
                (unsigned long long)ap_bootstrap[i].fs_base);
    }

    uint64_t deadline = smp_timeout_deadline(SMP_AP_BOOT_TIMEOUT_SECONDS);
    while (percpu_online_count() < mp->cpu_count) {
        if (smp_time_expired(deadline)) {
            break;
        }
        cpu_relax();
    }

    if (percpu_online_count() != mp->cpu_count) {
        pr_error("smp: only %u of %u CPUs came online",
                 (unsigned int)percpu_online_count(),
                 (unsigned int)mp->cpu_count);
        return false;
    }

    /*
     * Every AP is now executing on a kernel-owned stack with the kernel page
     * tables. The live MP records can be detached before bootloader memory is
     * reclaimed.
     */
    boot_mp_detach();
    smp_initialized = true;

    pr_info("smp: all %u CPUs online; MP records detached",
            (unsigned int)percpu_online_count());
    return true;
}

void smp_report(void)
{
    percpu_report();
}

uint32_t smp_cpu_count(void)
{
    return percpu_cpu_count();
}

uint32_t smp_online_count(void)
{
    return percpu_online_count();
}

uint32_t smp_current_cpu(void)
{
    return percpu_index();
}

bool smp_cpu_is_online(uint32_t cpu_index)
{
    return percpu_cpu_is_online(cpu_index);
}

uint32_t smp_cpu_lapic_id(uint32_t cpu_index)
{
    struct percpu *cpu = percpu_get(cpu_index);

    return cpu != NULL ? cpu->lapic_id : UINT32_MAX;
}

void smp_tlb_shootdown(void)
{
    uint64_t snapshots[KERNEL_MAX_CPUS];
    uint32_t self;
    uint32_t expected = 0;

    if (!smp_initialized) {
        return;
    }
    if (percpu_online_count() <= 1) {
        return;
    }

    self = percpu_index();
    for (uint32_t cpu = 0; cpu < KERNEL_MAX_CPUS; cpu++) {
        snapshots[cpu] = 0;
        if (cpu == self || !percpu_cpu_is_online(cpu)) {
            continue;
        }
        snapshots[cpu] = atomic_load_acquire(&tlb_acknowledgements[cpu]);
        expected++;
    }
    if (expected == 0) {
        return;
    }
    if (!apic_send_ipi_all_but_self(SMP_IPI_TLB)) {
        kpanic("smp: failed to broadcast a TLB shootdown IPI");
    }

    /*
     * A page fault enters through an interrupt gate with IF=0. If two CPUs
     * fault concurrently, both would wait here for the other's acknowledgement
     * and neither could take the incoming IPI. Enable interrupts for the wait
     * unless an interrupt handler is already active; a nested external
     * interrupt would be treated as a failure by the exception dispatcher.
     */
    bool enable_wait = (cpu_read_rflags() & SMP_RFLAGS_INTERRUPT) == 0;
    struct percpu *current = percpu_current();

    if (enable_wait && (current == NULL || current->exception_depth == 0)) {
        interrupts_enable();
    } else {
        enable_wait = false;
    }

    uint64_t deadline = smp_timeout_deadline(SMP_TLB_TIMEOUT_SECONDS);
    for (;;) {
        uint32_t acknowledged = 0;

        for (uint32_t cpu = 0; cpu < KERNEL_MAX_CPUS; cpu++) {
            if (cpu == self || !percpu_cpu_is_online(cpu)) {
                continue;
            }
            if (atomic_load_acquire(&tlb_acknowledgements[cpu]) >
                snapshots[cpu]) {
                acknowledged++;
            }
        }
        if (acknowledged >= expected) {
            break;
        }
        if (smp_time_expired(deadline)) {
            kpanic("smp: TLB shootdown timed out (%u/%u acks)",
                   (unsigned int)acknowledged, (unsigned int)expected);
        }
        cpu_relax();
    }
    if (enable_wait) {
        interrupts_disable();
    }
}

uint64_t smp_cpu_ipi_count(uint32_t cpu_index)
{
    struct percpu *cpu = percpu_get(cpu_index);

    if (cpu == NULL) {
        return 0;
    }
    return atomic_load_acquire(&cpu->ipi_count);
}

bool smp_ping_cpu(uint32_t cpu_index, uint64_t *deliveries)
{
    struct percpu *cpu = percpu_get(cpu_index);

    if (cpu == NULL || !percpu_cpu_is_online(cpu_index)) {
        return false;
    }
    if (cpu_index == percpu_index()) {
        atomic_fetch_add(&cpu->ipi_count, 1u);
        if (deliveries != NULL) {
            *deliveries = atomic_load_acquire(&cpu->ipi_count);
        }
        return true;
    }

    uint64_t before = atomic_load_acquire(&cpu->ipi_count);
    if (!apic_send_ipi(cpu->lapic_id, SMP_IPI_PING)) {
        return false;
    }

    uint64_t deadline = smp_timeout_deadline(2);
    while (atomic_load_acquire(&cpu->ipi_count) == before) {
        if (smp_time_expired(deadline)) {
            return false;
        }
        cpu_relax();
    }

    if (deliveries != NULL) {
        *deliveries = atomic_load_acquire(&cpu->ipi_count);
    }
    return true;
}

bool smp_call_async(uint32_t cpu_index, smp_call_function_t function,
                    void *argument)
{
    struct percpu *cpu = percpu_get(cpu_index);
    struct smp_call_slot *slot;

    if (function == NULL || cpu == NULL ||
        !percpu_cpu_is_online(cpu_index)) {
        return false;
    }
    if (cpu_index == percpu_index()) {
        function(argument);
        return true;
    }

    slot = &call_slots[cpu_index];
    bool expected = false;
    if (!atomic_compare_exchange(&slot->pending, &expected, true)) {
        return false;
    }

    slot->function = function;
    slot->argument = argument;
    atomic_store_release(&slot->done, false);
    atomic_thread_fence_release();
    if (!apic_send_ipi(cpu->lapic_id, SMP_IPI_CALL)) {
        atomic_store_release(&slot->pending, false);
        return false;
    }
    return true;
}

bool smp_call_wait(uint32_t cpu_index)
{
    struct smp_call_slot *slot;

    if (cpu_index >= KERNEL_MAX_CPUS) {
        return false;
    }
    if (cpu_index == percpu_index()) {
        return true;
    }

    slot = &call_slots[cpu_index];
    uint64_t deadline = smp_timeout_deadline(SMP_CALL_TIMEOUT_SECONDS);
    while (!atomic_load_acquire(&slot->done)) {
        if (smp_time_expired(deadline)) {
            pr_error("smp: call on cpu[%u] timed out",
                     (unsigned int)cpu_index);
            return false;
        }
        cpu_relax();
    }
    return true;
}

bool smp_call_on_cpu(uint32_t cpu_index, smp_call_function_t function,
                     void *argument)
{
    if (cpu_index == percpu_index()) {
        if (function == NULL) {
            return false;
        }
        function(argument);
        return true;
    }
    return smp_call_async(cpu_index, function, argument) &&
           smp_call_wait(cpu_index);
}

void ap_main(struct ap_bootstrap *bootstrap)
{
    uint32_t index = bootstrap->cpu_index;
    struct percpu *cpu = percpu_get(index);

    if (cpu == NULL || cpu->lapic_id != bootstrap->lapic_id) {
        kpanic("smp: AP bootstrap data is inconsistent");
    }

    percpu_init_ap(index, bootstrap->lapic_id);
    gdt_init_ap(index);
    /*
     * gdt_load installs a data selector; restoring the per-CPU GS base MSR is
     * not enough, because the selector load also clears the FS base that the
     * AP entry programmed for the stack guard.
     */
    cpu_write_msr(MSR_IA32_GS_BASE, (uint64_t)(uintptr_t)cpu);
    cpu_write_msr(MSR_IA32_FS_BASE, bootstrap->fs_base);
    cpu->kernel_fs_base = bootstrap->fs_base;
    cpu->user_fs_base = 0;
    idt_load();
    cpu_apply_controls();
    if (!syscall_init_cpu()) {
        kpanic("smp: SYSCALL MSR initialization failed on cpu[%u]", index);
    }
    microcode_observe_cpu(index);
    cpu_enable_user_shstk();
    paging_enable_pcid_local();

    if (!apic_init_ap(bootstrap->lapic_id)) {
        kpanic("smp: LAPIC initialization failed on cpu[%u]", index);
    }

    percpu_mark_online(index);
    pr_info("smp: cpu[%u] online lapic=%u cr3=0x%llx gs=0x%llx",
            index, (unsigned int)apic_local_id(),
            (unsigned long long)cpu_read_cr3(),
            (unsigned long long)(uintptr_t)cpu);

    for (;;) {
        if (atomic_load_acquire(&smp_scheduler_ready)) {
            break;
        }
        interrupts_enable();
        halt();
        interrupts_disable();
    }

    sched_ap_enter(index);

    for (;;) {
        interrupts_disable();
        halt();
    }
}
