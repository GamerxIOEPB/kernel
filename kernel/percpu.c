#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/atomic.h>
#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/log.h>
#include <kernel/panic.h>
#include <kernel/paging.h>
#include <kernel/percpu.h>

extern char kernel_stack_top[];

_Static_assert(offsetof(struct percpu, syscall_stack_top) == 8,
               "syscall_stack_top must stay at gs:8");
_Static_assert(offsetof(struct percpu, syscall_user_rsp) == 16,
               "syscall_user_rsp must stay at gs:16");
_Static_assert(offsetof(struct percpu, kernel_cr3) == 24,
               "kernel_cr3 must stay at gs:24");
_Static_assert(offsetof(struct percpu, user_cr3) == 32,
               "user_cr3 must stay at gs:32");
_Static_assert(offsetof(struct percpu, kpti_user_entries) == 40,
               "kpti_user_entries must stay at gs:40");
_Static_assert(offsetof(struct percpu, kpti_user_returns) == 48,
               "kpti_user_returns must stay at gs:48");
_Static_assert(offsetof(struct percpu, kernel_fs_base) == 56,
               "kernel_fs_base must stay at gs:56");
_Static_assert(offsetof(struct percpu, user_fs_base) == 64,
               "user_fs_base must stay at gs:64");
_Static_assert(offsetof(struct percpu, pcid_enabled) == 72,
               "pcid_enabled must stay at gs:72");

static struct percpu percpu_cpus[KERNEL_MAX_CPUS];
static uint32_t detected_cpu_count;
static uint32_t online_cpu_count;

struct percpu *percpu_get(uint32_t index)
{
    if (index >= KERNEL_MAX_CPUS) {
        return NULL;
    }
    return &percpu_cpus[index];
}

struct percpu *percpu_bsp(void)
{
    const struct boot_mp_info *mp = boot_mp();

    if (mp != NULL && mp->available && mp->bsp_index < KERNEL_MAX_CPUS) {
        return &percpu_cpus[mp->bsp_index];
    }
    return &percpu_cpus[0];
}

struct percpu *percpu_current(void)
{
    struct percpu *self;

    __asm__ volatile("movq %%gs:0, %0" : "=r"(self));
    return self;
}

struct percpu *percpu_current_or_bsp(void)
{
    uint64_t base = cpu_read_msr(MSR_IA32_GS_BASE);
    uintptr_t start = (uintptr_t)&percpu_cpus[0];
    uintptr_t end = (uintptr_t)&percpu_cpus[KERNEL_MAX_CPUS];

    if (base >= start && base < end) {
        return (struct percpu *)(uintptr_t)base;
    }
    return percpu_bsp();
}

uint32_t percpu_index(void)
{
    return percpu_current()->index;
}

uint32_t percpu_cpu_count(void)
{
    return detected_cpu_count;
}

uint32_t percpu_online_count(void)
{
    return atomic_load_acquire(&online_cpu_count);
}

bool percpu_cpu_is_online(uint32_t index)
{
    if (index >= KERNEL_MAX_CPUS) {
        return false;
    }
    return atomic_load_acquire(&percpu_cpus[index].online);
}

void percpu_mark_online(uint32_t index)
{
    if (index >= detected_cpu_count) {
        kpanic("percpu: CPU index %u is outside the detected set", index);
    }

    struct percpu *cpu = &percpu_cpus[index];
    if (!atomic_exchange_acquire(&cpu->online, true)) {
        atomic_add(&online_cpu_count, 1u);
    }
}

uint32_t percpu_find_by_lapic_id(uint32_t lapic_id)
{
    for (uint32_t i = 0; i < detected_cpu_count; i++) {
        if (percpu_cpus[i].lapic_id == lapic_id) {
            return i;
        }
    }
    return UINT32_MAX;
}

void percpu_init(void)
{
    const struct boot_mp_info *mp = boot_mp();

    if (mp != NULL && mp->available && mp->cpu_count != 0) {
        detected_cpu_count = mp->cpu_count;
    } else {
        detected_cpu_count = 1;
    }
    if (detected_cpu_count > KERNEL_MAX_CPUS) {
        kpanic("percpu: detected %u CPUs; limit is %u", detected_cpu_count,
               KERNEL_MAX_CPUS);
    }

    online_cpu_count = 0;

    for (uint32_t i = 0; i < KERNEL_MAX_CPUS; i++) {
        struct percpu *cpu = &percpu_cpus[i];

        cpu->self = cpu;
        cpu->index = i;
        cpu->lapic_id = UINT32_MAX;
        cpu->is_bsp = false;
        cpu->online = false;
        cpu->timer_started = false;
        cpu->kernel_stack_top =
            (uint64_t)(uintptr_t)(cpu->boot_stack + PERCPU_BOOT_STACK_SIZE);
        cpu->exception_depth = 0;
        cpu->timer_ticks = 0;
        cpu->ipi_count = 0;
        cpu->kernel_cr3 = 0;
        cpu->user_cr3 = 0;
        cpu->kpti_user_entries = 0;
        cpu->kpti_user_returns = 0;
        cpu->kernel_fs_base = 0;
        cpu->user_fs_base = 0;
        cpu->pcid_enabled = false;
    }

    struct percpu *bsp = percpu_bsp();
    bsp->is_bsp = true;
    bsp->lapic_id = mp != NULL && mp->available ? mp->bsp_lapic_id : 0;
    bsp->kernel_stack_top = (uint64_t)(uintptr_t)kernel_stack_top;

    if (mp != NULL && mp->available) {
        for (uint32_t i = 0; i < detected_cpu_count; i++) {
            if (i != mp->bsp_index) {
                percpu_cpus[i].lapic_id = mp->cpus[i].lapic_id;
            }
        }
    }

    cpu_write_msr(MSR_IA32_GS_BASE, (uint64_t)(uintptr_t)bsp);
    atomic_thread_fence_full();

    bsp->online = true;
    atomic_store_release(&online_cpu_count, 1u);
}

void percpu_init_ap(uint32_t index, uint32_t lapic_id)
{
    if (index >= detected_cpu_count) {
        kpanic("percpu: AP index %u is outside the detected set", index);
    }

    struct percpu *cpu = &percpu_cpus[index];
    cpu->self = cpu;
    cpu->index = index;
    cpu->lapic_id = lapic_id;
    cpu->is_bsp = false;
    cpu->online = false;
    cpu->exception_depth = 0;
    cpu->timer_ticks = 0;
    cpu->ipi_count = 0;
    cpu->kernel_stack_top =
        (uint64_t)(uintptr_t)(cpu->boot_stack + PERCPU_BOOT_STACK_SIZE);
    cpu->kernel_cr3 = paging_pml4_physical();
    cpu->user_cr3 = 0;
    cpu->kpti_user_entries = 0;
    cpu->kpti_user_returns = 0;
    cpu->kernel_fs_base = cpu_read_msr(MSR_IA32_FS_BASE);
    cpu->user_fs_base = 0;
    cpu->pcid_enabled = false;

    cpu_write_msr(MSR_IA32_GS_BASE, (uint64_t)(uintptr_t)cpu);
    atomic_thread_fence_full();
}

static void *percpu_stack_address(struct percpu *cpu, unsigned int stack,
                                  bool guard)
{
    switch (stack) {
    case PERCPU_STACK_BOOT:
        return guard ? (void *)cpu->boot_stack_guard : (void *)cpu->boot_stack;
    case PERCPU_STACK_IDLE:
        return guard ? (void *)cpu->idle_stack_guard : (void *)cpu->idle_stack;
    case PERCPU_STACK_DOUBLE_FAULT:
        return guard ? (void *)cpu->double_fault_stack_guard
                     : (void *)cpu->double_fault_stack;
    case PERCPU_STACK_NMI:
        return guard ? (void *)cpu->nmi_stack_guard : (void *)cpu->nmi_stack;
    case PERCPU_STACK_MACHINE_CHECK:
        return guard ? (void *)cpu->machine_check_stack_guard
                     : (void *)cpu->machine_check_stack;
    default:
        return NULL;
    }
}

void percpu_unmap_guards(void)
{
    for (uint32_t i = 0; i < KERNEL_MAX_CPUS; i++) {
        struct percpu *cpu = &percpu_cpus[i];

        for (unsigned int stack = 0; stack < PERCPU_STACK_COUNT; stack++) {
            uint64_t guard =
                (uint64_t)(uintptr_t)percpu_stack_address(cpu, stack, true);

            if (!paging_unmap_page(guard)) {
                kpanic("percpu: failed to unmap CPU %u stack %u guard 0x%llx",
                       i, stack, (unsigned long long)guard);
            }
        }
    }
}

uint64_t percpu_stack_guard(uint32_t index, unsigned int stack)
{
    if (index >= KERNEL_MAX_CPUS) {
        return 0;
    }
    return (uint64_t)(uintptr_t)percpu_stack_address(&percpu_cpus[index],
                                                     stack, true);
}

uint64_t percpu_stack_bottom(uint32_t index, unsigned int stack)
{
    if (index >= KERNEL_MAX_CPUS) {
        return 0;
    }
    return (uint64_t)(uintptr_t)percpu_stack_address(&percpu_cpus[index],
                                                     stack, false);
}

void percpu_report(void)
{
    struct percpu *bsp = percpu_bsp();

    pr_info("smp: detected=%u online=%u bsp_index=%u bsp_lapic=%u max_cpus=%u",
            (unsigned int)detected_cpu_count,
            (unsigned int)percpu_online_count(),
            (unsigned int)bsp->index,
            (unsigned int)bsp->lapic_id,
            KERNEL_MAX_CPUS);

    for (uint32_t i = 0; i < detected_cpu_count; i++) {
        struct percpu *cpu = &percpu_cpus[i];

        pr_info("smp: cpu[%u] lapic=%u online=%u bsp=%u stack_top=0x%llx",
                (unsigned int)i, (unsigned int)cpu->lapic_id,
                cpu->online ? 1u : 0u, cpu->is_bsp ? 1u : 0u,
                (unsigned long long)cpu->kernel_stack_top);
    }
}
