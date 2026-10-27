#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/apic.h>
#include <kernel/atomic.h>
#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/io.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m4_tests.h>
#include <kernel/mm.h>
#include <kernel/paging.h>
#include <kernel/percpu.h>
#include <kernel/pmm.h>
#include <kernel/sched.h>
#include <kernel/smp.h>
#include <kernel/spinlock.h>
#include <kernel/string.h>
#include <kernel/timer.h>

#define M4_IRQ_FLAG 0x200ull
#define M4_WAIT_SECONDS 3u
#define M4_TLB_ADDRESS 0xffffa00000000000ull
#define M4_TLB_MAGIC_A 0x4D34544C42410001ull
#define M4_TLB_MAGIC_B 0x4D34544C42420002ull
#define M4_THREAD_STEPS 10000u
#define M4_STRESS_ITERATIONS 2000u

static volatile uint32_t m4_call_counts[KERNEL_MAX_CPUS];
static volatile uint32_t m4_call_indexes[KERNEL_MAX_CPUS];
static struct percpu *m4_call_selves[KERNEL_MAX_CPUS];
static volatile uint64_t m4_tlb_values[KERNEL_MAX_CPUS];

static volatile uint32_t m4_thread_counter;
static volatile uint32_t m4_thread_cpu = UINT32_MAX;
static uint32_t m4_thread_steps = 5000;

static volatile uint32_t m4_cross_counters[KERNEL_MAX_CPUS];
static volatile uint32_t m4_cross_cpus[KERNEL_MAX_CPUS];
static uint32_t m4_cross_arguments[KERNEL_MAX_CPUS];

static volatile uint64_t m4_preempt_counts[2];
static volatile bool m4_preempt_stop;

static struct spinlock m4_stress_lock = SPINLOCK_INITIALIZER;
static volatile uint64_t m4_stress_total;
static volatile uint32_t m4_stress_iterations[KERNEL_MAX_CPUS];

static uint64_t m4_tsc_frequency(void)
{
    uint64_t frequency = boot_tsc_frequency();

    if (frequency == 0) {
        frequency = cpu_get_info()->tsc_frequency;
    }
    return frequency;
}

static uint64_t m4_deadline(uint32_t seconds)
{
    uint64_t frequency = m4_tsc_frequency();

    if (frequency == 0) {
        frequency = 1000000000ull;
    }
    return cpu_read_tsc() + frequency * seconds;
}

static bool m4_interrupts_were_enabled(void)
{
    return (cpu_read_rflags() & M4_IRQ_FLAG) != 0;
}

static void m4_restore_interrupts(bool enabled)
{
    if (enabled) {
        interrupts_enable();
    } else {
        interrupts_disable();
    }
}

static bool m4_wait_thread(int id, uint32_t seconds)
{
    bool enabled = m4_interrupts_were_enabled();
    uint64_t deadline = m4_deadline(seconds);
    bool finished = false;

    interrupts_enable();
    while (!sched_thread_finished(id)) {
        if (cpu_read_tsc() >= deadline) {
            break;
        }
        cpu_relax();
    }
    finished = sched_thread_finished(id);
    m4_restore_interrupts(enabled);
    return finished;
}

static void m4_record_cpu(void *argument)
{
    struct percpu *cpu = percpu_current();
    uint32_t index = cpu->index;

    (void)argument;

    m4_call_counts[index]++;
    m4_call_indexes[index] = index;
    m4_call_selves[index] = cpu;
}

static uint64_t m4_timer_ticks(uint32_t cpu)
{
    return __atomic_load_n(&percpu_get(cpu)->timer_ticks, __ATOMIC_ACQUIRE);
}

static void m4_tlb_read(void *argument)
{
    uint32_t cpu = percpu_index();

    (void)argument;
    m4_tlb_values[cpu] =
        *(volatile uint64_t *)(uintptr_t)M4_TLB_ADDRESS;
}

static void m4_simple_thread(void *argument)
{
    uint32_t steps = *(const uint32_t *)argument;

    m4_thread_cpu = percpu_index();
    for (uint32_t i = 0; i < steps; i++) {
        m4_thread_counter++;
        cpu_relax();
    }
}

static void m4_cross_thread(void *argument)
{
    uint32_t cpu = *(const uint32_t *)argument;

    m4_cross_cpus[cpu] = percpu_index();
    for (uint32_t i = 0; i < M4_THREAD_STEPS; i++) {
        m4_cross_counters[cpu]++;
        cpu_relax();
    }
}

static void m4_preempt_thread(void *argument)
{
    volatile uint64_t *counter = argument;

    while (!atomic_load_acquire(&m4_preempt_stop)) {
        (*counter)++;
        cpu_relax();
    }
}

static void m4_stress_thread(void *argument)
{
    uint32_t cpu = percpu_index();

    (void)argument;

    for (uint32_t i = 0; i < M4_STRESS_ITERATIONS; i++) {
        uint64_t flags = spinlock_lock_irqsave(&m4_stress_lock);

        m4_stress_total++;
        spinlock_unlock_irqrestore(&m4_stress_lock, flags);
    }

    m4_stress_iterations[cpu]++;
}

void m4_test_smp_online(void)
{
    const struct boot_mp_info *mp = boot_mp();
    uint32_t bsp = percpu_bsp()->index;

    KTEST_ASSERT(mp != NULL);
    KTEST_ASSERT(mp->available);
    KTEST_ASSERT(!mp->x2apic);
    KTEST_ASSERT(mp->cpu_count >= 1);
    KTEST_ASSERT(mp->cpu_count <= KERNEL_MAX_CPUS);
    KTEST_ASSERT(mp->bsp_index < mp->cpu_count);
    KTEST_ASSERT(smp_cpu_count() == mp->cpu_count);
    KTEST_ASSERT(smp_online_count() == mp->cpu_count);
    KTEST_ASSERT(percpu_current()->index == bsp);
    KTEST_ASSERT(percpu_bsp() == percpu_current());

    for (uint32_t cpu = 0; cpu < mp->cpu_count; cpu++) {
        struct percpu *state = percpu_get(cpu);

        KTEST_ASSERT(state != NULL);
        KTEST_ASSERT(state->index == cpu);
        KTEST_ASSERT(state->self == state);
        KTEST_ASSERT(state->lapic_id == mp->cpus[cpu].lapic_id);
        KTEST_ASSERT(smp_cpu_is_online(cpu));
        KTEST_ASSERT(smp_cpu_lapic_id(cpu) == mp->cpus[cpu].lapic_id);
    }

    /*
     * The BSP timer is already live from the M3 timer tests. AP timers must
     * still be masked until the M4 scheduler is explicitly started.
     */
    KTEST_ASSERT(timer_cpu_started(bsp));
    for (uint32_t cpu = 0; cpu < mp->cpu_count; cpu++) {
        if (cpu != bsp) {
            KTEST_ASSERT(!timer_cpu_started(cpu));
        }
    }

    for (uint32_t cpu = 0; cpu < mp->cpu_count; cpu++) {
        m4_call_counts[cpu] = 0;
        m4_call_indexes[cpu] = UINT32_MAX;
        m4_call_selves[cpu] = NULL;
        KTEST_ASSERT(smp_call_on_cpu(cpu, m4_record_cpu, NULL));
        KTEST_ASSERT(m4_call_counts[cpu] == 1);
        KTEST_ASSERT(m4_call_indexes[cpu] == cpu);
        KTEST_ASSERT(m4_call_selves[cpu] == percpu_get(cpu));
    }

    KTEST_ASSERT(!smp_call_on_cpu(mp->cpu_count, m4_record_cpu, NULL));
    KTEST_ASSERT(!smp_call_on_cpu(mp->cpu_count + 1u, m4_record_cpu, NULL));
}

void m4_test_smp_ping(void)
{
    uint32_t cpus = smp_cpu_count();

    for (uint32_t cpu = 0; cpu < cpus; cpu++) {
        uint64_t before = smp_cpu_ipi_count(cpu);
        uint64_t deliveries = 0;

        KTEST_ASSERT(smp_ping_cpu(cpu, &deliveries));
        KTEST_ASSERT(deliveries == before + 1u);
        KTEST_ASSERT(smp_cpu_ipi_count(cpu) == before + 1u);
    }
}

void m4_test_smp_call(void)
{
    uint32_t cpus = smp_cpu_count();
    uint32_t ap = UINT32_MAX;

    for (uint32_t cpu = 0; cpu < cpus; cpu++) {
        m4_call_counts[cpu] = 0;
        m4_call_indexes[cpu] = UINT32_MAX;
    }

    for (uint32_t cpu = 0; cpu < cpus; cpu++) {
        KTEST_ASSERT(smp_call_on_cpu(cpu, m4_record_cpu, NULL));
        KTEST_ASSERT(m4_call_counts[cpu] == 1);
        if (cpu != percpu_index()) {
            ap = cpu;
        }
    }

    KTEST_ASSERT(ap != UINT32_MAX);
    KTEST_ASSERT(smp_call_async(ap, m4_record_cpu, NULL));
    KTEST_ASSERT(smp_call_wait(ap));
    KTEST_ASSERT(m4_call_counts[ap] == 2);
}

void m4_test_smp_tlb(void)
{
    uint64_t first = pmm_alloc_frame();
    uint64_t second = pmm_alloc_frame();
    struct paging_query query;
    uint32_t cpus = smp_cpu_count();

    KTEST_ASSERT(first != 0);
    KTEST_ASSERT(second != 0);
    KTEST_ASSERT(!paging_query(M4_TLB_ADDRESS, &query));

    KTEST_ASSERT(paging_map_page(M4_TLB_ADDRESS, first,
                                 PAGE_WRITE | PAGE_NX));
    *(volatile uint64_t *)(uintptr_t)M4_TLB_ADDRESS = M4_TLB_MAGIC_A;

    for (uint32_t cpu = 0; cpu < cpus; cpu++) {
        m4_tlb_values[cpu] = 0;
        KTEST_ASSERT(smp_call_on_cpu(cpu, m4_tlb_read, NULL));
        KTEST_ASSERT(m4_tlb_values[cpu] == M4_TLB_MAGIC_A);
    }

    /*
     * Unmap triggers an all-but-self TLB shootdown. Remapping the same virtual
     * address to a different frame is only safe for the APs if their stale
     * translations were actually invalidated.
     */
    KTEST_ASSERT(paging_unmap_page(M4_TLB_ADDRESS));
    KTEST_ASSERT(paging_map_page(M4_TLB_ADDRESS, second,
                                 PAGE_WRITE | PAGE_NX));
    *(volatile uint64_t *)(uintptr_t)M4_TLB_ADDRESS = M4_TLB_MAGIC_B;

    for (uint32_t cpu = 0; cpu < cpus; cpu++) {
        m4_tlb_values[cpu] = 0;
        KTEST_ASSERT(smp_call_on_cpu(cpu, m4_tlb_read, NULL));
        KTEST_ASSERT(m4_tlb_values[cpu] == M4_TLB_MAGIC_B);
    }

    KTEST_ASSERT(paging_unmap_page(M4_TLB_ADDRESS));
    KTEST_ASSERT(!paging_query(M4_TLB_ADDRESS, &query));
    pmm_free_frame(first);
    pmm_free_frame(second);
}

void m4_test_sched_init(void)
{
    struct sched_stats before = *sched_get_stats();
    uint32_t cpus = smp_cpu_count();

    KTEST_ASSERT(sched_init());
    sched_start();
    KTEST_ASSERT(sched_start_all_cpus());

    KTEST_ASSERT(sched_current_thread_id() >= 0);
    KTEST_ASSERT(sched_get_stats()->switches >= before.switches);

    for (uint32_t cpu = 0; cpu < cpus; cpu++) {
        const struct sched_cpu_info *info = sched_get_cpu_info(cpu);

        KTEST_ASSERT(info != NULL);
        KTEST_ASSERT(info->enabled);
        KTEST_ASSERT(info->current_id >= 0);
        KTEST_ASSERT(strlen(info->current_name) > 0);
        KTEST_ASSERT(timer_cpu_started(cpu));
    }

    sched_report();
}

void m4_test_sched_thread(void)
{
    int id;

    m4_thread_counter = 0;
    m4_thread_cpu = UINT32_MAX;
    m4_thread_steps = 5000;

    id = sched_create("bsp-worker", m4_simple_thread, &m4_thread_steps,
                      percpu_bsp()->index);
    KTEST_ASSERT(id >= 0);
    KTEST_ASSERT(m4_wait_thread(id, M4_WAIT_SECONDS));
    KTEST_ASSERT(sched_thread_started(id));
    KTEST_ASSERT(sched_thread_finished(id));
    KTEST_ASSERT(m4_thread_counter == m4_thread_steps);
    KTEST_ASSERT(m4_thread_cpu == percpu_bsp()->index);
}

void m4_test_sched_cross_cpu(void)
{
    int ids[KERNEL_MAX_CPUS];
    uint32_t cpus = smp_cpu_count();
    uint32_t bsp = percpu_bsp()->index;

    for (uint32_t cpu = 0; cpu < cpus; cpu++) {
        m4_cross_counters[cpu] = 0;
        m4_cross_cpus[cpu] = UINT32_MAX;
        m4_cross_arguments[cpu] = cpu;
        ids[cpu] = -1;
    }

    for (uint32_t cpu = 0; cpu < cpus; cpu++) {
        if (cpu == bsp) {
            continue;
        }
        ids[cpu] = sched_create("ap-worker", m4_cross_thread,
                                &m4_cross_arguments[cpu], cpu);
        KTEST_ASSERT(ids[cpu] >= 0);
    }

    for (uint32_t cpu = 0; cpu < cpus; cpu++) {
        if (cpu == bsp) {
            continue;
        }
        KTEST_ASSERT(m4_wait_thread(ids[cpu], M4_WAIT_SECONDS));
        KTEST_ASSERT(sched_thread_started(ids[cpu]));
        KTEST_ASSERT(sched_thread_finished(ids[cpu]));
        KTEST_ASSERT(m4_cross_cpus[cpu] == cpu);
        KTEST_ASSERT(m4_cross_counters[cpu] == M4_THREAD_STEPS);
    }
}

void m4_test_sched_preempt(void)
{
    struct sched_stats before = *sched_get_stats();
    bool interrupts_enabled = m4_interrupts_were_enabled();
    uint64_t deadline = m4_deadline(M4_WAIT_SECONDS);
    int first;
    int second;

    m4_preempt_stop = false;
    m4_preempt_counts[0] = 0;
    m4_preempt_counts[1] = 0;

    first = sched_create("preempt-a", m4_preempt_thread,
                         (void *)(uintptr_t)&m4_preempt_counts[0],
                         percpu_bsp()->index);
    second = sched_create("preempt-b", m4_preempt_thread,
                          (void *)(uintptr_t)&m4_preempt_counts[1],
                          percpu_bsp()->index);
    KTEST_ASSERT(first >= 0);
    KTEST_ASSERT(second >= 0);

    interrupts_enable();
    while (m4_preempt_counts[0] == 0 || m4_preempt_counts[1] == 0 ||
           sched_get_stats()->preemptions == before.preemptions) {
        if (cpu_read_tsc() >= deadline) {
            break;
        }
        cpu_relax();
    }
    m4_restore_interrupts(interrupts_enabled);

    KTEST_ASSERT(m4_preempt_counts[0] > 0);
    KTEST_ASSERT(m4_preempt_counts[1] > 0);
    KTEST_ASSERT(sched_get_stats()->preemptions > before.preemptions);
    KTEST_ASSERT(sched_get_stats()->switches > before.switches);

    atomic_store_release(&m4_preempt_stop, true);
    KTEST_ASSERT(m4_wait_thread(first, M4_WAIT_SECONDS));
    KTEST_ASSERT(m4_wait_thread(second, M4_WAIT_SECONDS));
}

void m4_test_sched_spinlock(void)
{
    int ids[KERNEL_MAX_CPUS];
    uint32_t cpus = smp_cpu_count();

    m4_stress_total = 0;
    for (uint32_t cpu = 0; cpu < cpus; cpu++) {
        m4_stress_iterations[cpu] = 0;
        ids[cpu] = -1;
    }

    for (uint32_t cpu = 0; cpu < cpus; cpu++) {
        ids[cpu] = sched_create("stress-worker", m4_stress_thread, NULL,
                                cpu);
        KTEST_ASSERT(ids[cpu] >= 0);
    }

    for (uint32_t cpu = 0; cpu < cpus; cpu++) {
        KTEST_ASSERT(m4_wait_thread(ids[cpu], M4_WAIT_SECONDS));
        KTEST_ASSERT(sched_thread_finished(ids[cpu]));
        KTEST_ASSERT(m4_stress_iterations[cpu] == 1);
    }

    KTEST_ASSERT(m4_stress_total ==
                 (uint64_t)cpus * M4_STRESS_ITERATIONS);
}

void m4_test_sched_ticks(void)
{
    uint64_t timer_before[KERNEL_MAX_CPUS];
    uint64_t sched_before[KERNEL_MAX_CPUS];
    uint32_t cpus = smp_cpu_count();
    bool interrupts_enabled = m4_interrupts_were_enabled();
    uint64_t deadline = m4_deadline(M4_WAIT_SECONDS);

    for (uint32_t cpu = 0; cpu < cpus; cpu++) {
        const struct sched_cpu_info *info = sched_get_cpu_info(cpu);

        KTEST_ASSERT(info != NULL);
        timer_before[cpu] = m4_timer_ticks(cpu);
        sched_before[cpu] =
            __atomic_load_n(&info->ticks, __ATOMIC_ACQUIRE);
    }

    interrupts_enable();
    for (;;) {
        bool advanced = true;

        for (uint32_t cpu = 0; cpu < cpus; cpu++) {
            const struct sched_cpu_info *info = sched_get_cpu_info(cpu);
            uint64_t timer_now = m4_timer_ticks(cpu);
            uint64_t sched_now =
                __atomic_load_n(&info->ticks, __ATOMIC_ACQUIRE);

            if (timer_now < timer_before[cpu] + 2u ||
                sched_now < sched_before[cpu] + 2u) {
                advanced = false;
            }
        }
        if (advanced) {
            break;
        }
        if (cpu_read_tsc() >= deadline) {
            break;
        }
        cpu_relax();
    }
    m4_restore_interrupts(interrupts_enabled);

    for (uint32_t cpu = 0; cpu < cpus; cpu++) {
        const struct sched_cpu_info *info = sched_get_cpu_info(cpu);

        KTEST_ASSERT(m4_timer_ticks(cpu) >= timer_before[cpu] + 2u);
        KTEST_ASSERT(__atomic_load_n(&info->ticks, __ATOMIC_ACQUIRE) >=
                     sched_before[cpu] + 2u);
    }
}
