#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>
#include <uapi/trace.h>

#include <kernel/apic.h>
#include <kernel/atomic.h>
#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/io.h>
#include <kernel/irq.h>
#include <kernel/ktest.h>
#include <kernel/lockdown.h>
#include <kernel/log.h>
#include <kernel/m15_tests.h>
#include <kernel/module.h>
#include <kernel/module_loader.h>
#include <kernel/percpu.h>
#include <kernel/sched.h>
#include <kernel/smp.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/trace.h>
#include <kernel/user.h>

#define M15_IRQ_FLAG 0x200ull
#define M15_IRQ_VECTOR 0xEFu
#define M15_WAIT_SECONDS 4u
#define M15_RUN_MS 300u
#define M15_USER_WAIT_SECONDS 30u
#define M15_OVERHEAD_EVENTS 20000u
#define M15_USER_MODULE_INDEX 12u

struct m15_worker {
    volatile uint64_t count;
    volatile bool stop;
};

static struct m15_worker m15_worker_a;
static struct m15_worker m15_worker_b;
static struct uapi_trace_record m15_records[UAPI_TRACE_MAX_READ];
static uint32_t m15_record_count;
static volatile uint64_t m15_irq_hits;

static uint64_t m15_tsc_frequency(void)
{
    uint64_t frequency = boot_tsc_frequency();

    if (frequency == 0) {
        const struct cpu_info *cpu = cpu_get_info();

        if (cpu != NULL) {
            frequency = cpu->tsc_frequency;
        }
    }
    return frequency;
}

static uint64_t m15_deadline_ms(uint32_t milliseconds)
{
    uint64_t frequency = m15_tsc_frequency();

    if (frequency == 0) {
        frequency = 1000000000ull;
    }
    return cpu_read_tsc() + frequency * milliseconds / 1000u;
}

static bool m15_interrupts_were_enabled(void)
{
    return (cpu_read_rflags() & M15_IRQ_FLAG) != 0;
}

static void m15_restore_interrupts(bool enabled)
{
    if (enabled) {
        interrupts_enable();
    } else {
        interrupts_disable();
    }
}

static void m15_wait_deadline(uint64_t deadline)
{
    bool enabled = m15_interrupts_were_enabled();

    interrupts_enable();
    while (cpu_read_tsc() < deadline) {
        cpu_relax();
    }
    m15_restore_interrupts(enabled);
}

static bool m15_wait_thread(int id, uint32_t seconds)
{
    bool enabled = m15_interrupts_were_enabled();
    uint64_t deadline = m15_deadline_ms(seconds * 1000u);
    bool finished = false;

    interrupts_enable();
    while (!sched_thread_finished(id)) {
        if (cpu_read_tsc() >= deadline) {
            break;
        }
        cpu_relax();
    }
    finished = sched_thread_finished(id);
    m15_restore_interrupts(enabled);
    return finished;
}

static bool m15_wait_started(int id, uint32_t seconds)
{
    bool enabled = m15_interrupts_were_enabled();
    uint64_t deadline = m15_deadline_ms(seconds * 1000u);
    bool started = false;

    interrupts_enable();
    while (!sched_thread_started(id)) {
        if (cpu_read_tsc() >= deadline) {
            break;
        }
        cpu_relax();
    }
    started = sched_thread_started(id);
    m15_restore_interrupts(enabled);
    return started;
}

static void m15_run_window(uint32_t milliseconds)
{
    bool enabled = m15_interrupts_were_enabled();
    uint64_t deadline = m15_deadline_ms(milliseconds);

    interrupts_enable();
    while (cpu_read_tsc() < deadline) {
        cpu_relax();
    }
    m15_restore_interrupts(enabled);
}

static uint32_t m15_worker_cpu(void)
{
    uint32_t bsp = percpu_bsp()->index;
    uint32_t cpus = smp_cpu_count();

    for (uint32_t cpu = 0; cpu < cpus; cpu++) {
        if (cpu != bsp && percpu_cpu_is_online(cpu)) {
            return cpu;
        }
    }
    return bsp;
}

static void m15_spin_worker(void *argument)
{
    struct m15_worker *worker = argument;

    while (!atomic_load_acquire(&worker->stop)) {
        worker->count++;
        cpu_relax();
    }
}

static int m15_start_worker(const char *name, struct m15_worker *worker,
                            uint32_t cpu)
{
    int id;

    worker->count = 0;
    atomic_store_release(&worker->stop, false);
    id = sched_create(name, m15_spin_worker, worker, cpu);
    if (id < 0) {
        return -1;
    }
    if (!sched_set_thread_parameters(id, 0, UAPI_SCHED_SLICE_DEFAULT_NS)) {
        atomic_store_release(&worker->stop, true);
        (void)m15_wait_thread(id, M15_WAIT_SECONDS);
        return -1;
    }
    return id;
}

static uint32_t m15_snapshot(void)
{
    m15_record_count =
        trace_snapshot(m15_records, UAPI_TRACE_MAX_READ);
    return m15_record_count;
}

static const struct uapi_trace_record *m15_find(uint32_t category,
                                                uint32_t event,
                                                bool match_arg0,
                                                uint64_t arg0)
{
    for (uint32_t index = 0; index < m15_record_count; index++) {
        const struct uapi_trace_record *record = &m15_records[index];

        if (record->category != category || record->event != event) {
            continue;
        }
        if (match_arg0 && record->arg0 != arg0) {
            continue;
        }
        return record;
    }
    return NULL;
}

static uint32_t m15_count(uint32_t category, uint32_t event)
{
    uint32_t count = 0;

    for (uint32_t index = 0; index < m15_record_count; index++) {
        if (m15_records[index].category == category &&
            m15_records[index].event == event) {
            count++;
        }
    }
    return count;
}

static void m15_irq_handler(uint64_t vector, struct exception_frame *frame)
{
    (void)vector;
    (void)frame;
    atomic_fetch_add(&m15_irq_hits, 1u);
}

void m15_test_core(void)
{
    struct uapi_trace_stats stats;
    const struct uapi_trace_record *ready;
    bool found_ready = false;

    KTEST_ASSERT(trace_is_initialized());
    KTEST_ASSERT(trace_get_stats(&stats));
    KTEST_ASSERT(!trace_get_stats(NULL));
    KTEST_ASSERT(stats.initialized == 1u);
    KTEST_ASSERT(stats.enabled == 0u);
    KTEST_ASSERT(!trace_is_enabled());
    KTEST_ASSERT(stats.ring_capacity == UAPI_TRACE_RING_CAPACITY);
    KTEST_ASSERT(stats.cpu_count == percpu_online_count());
    KTEST_ASSERT(stats.cpu_count >= 1u);
    KTEST_ASSERT(stats.cpu_count <= UAPI_TRACE_MAX_CPUS);
    KTEST_ASSERT(stats.tsc_frequency != 0);
    KTEST_ASSERT(stats.events >= 1u);
    KTEST_ASSERT(stats.category_counts[UAPI_TRACE_CAT_BOOT] >= 1u);
    KTEST_ASSERT(stats.cpu_ring_count[percpu_bsp()->index] >= 1u);

    KTEST_ASSERT(strcmp(trace_category_name(UAPI_TRACE_CAT_BOOT), "boot") ==
                 0);
    KTEST_ASSERT(strcmp(trace_category_name(UAPI_TRACE_CAT_SCHED), "sched") ==
                 0);
    KTEST_ASSERT(strcmp(trace_category_name(UAPI_TRACE_CAT_IRQ), "irq") == 0);
    KTEST_ASSERT(strcmp(trace_category_name(UAPI_TRACE_CAT_SYSCALL),
                        "syscall") == 0);
    KTEST_ASSERT(strcmp(trace_category_name(UAPI_TRACE_CAT_KMOD), "kmod") ==
                 0);
    KTEST_ASSERT(strcmp(trace_category_name(UAPI_TRACE_CAT_USER), "user") ==
                 0);
    KTEST_ASSERT(strcmp(trace_category_name(UAPI_TRACE_CAT_COUNT),
                        "unknown") == 0);

    KTEST_ASSERT(strcmp(trace_event_name(UAPI_TRACE_CAT_BOOT,
                                         UAPI_TRACE_BOOT_READY),
                        "ready") == 0);
    KTEST_ASSERT(strcmp(trace_event_name(UAPI_TRACE_CAT_SCHED,
                                         UAPI_TRACE_SCHED_SWITCH),
                        "switch") == 0);
    KTEST_ASSERT(strcmp(trace_event_name(UAPI_TRACE_CAT_SCHED,
                                         UAPI_TRACE_SCHED_SLICE),
                        "slice") == 0);
    KTEST_ASSERT(strcmp(trace_event_name(UAPI_TRACE_CAT_SCHED,
                                         UAPI_TRACE_SCHED_PREEMPT),
                        "preempt") == 0);
    KTEST_ASSERT(strcmp(trace_event_name(UAPI_TRACE_CAT_SCHED,
                                         UAPI_TRACE_SCHED_YIELD),
                        "yield") == 0);
    KTEST_ASSERT(strcmp(trace_event_name(UAPI_TRACE_CAT_IRQ,
                                         UAPI_TRACE_IRQ_EXTERNAL),
                        "external") == 0);
    KTEST_ASSERT(strcmp(trace_event_name(UAPI_TRACE_CAT_IRQ,
                                         UAPI_TRACE_IRQ_TIMER),
                        "timer") == 0);
    KTEST_ASSERT(strcmp(trace_event_name(UAPI_TRACE_CAT_SYSCALL,
                                         UAPI_TRACE_SYSCALL_CALL),
                        "call") == 0);
    KTEST_ASSERT(strcmp(trace_event_name(UAPI_TRACE_CAT_SYSCALL,
                                         UAPI_TRACE_SYSCALL_UNKNOWN),
                        "unknown") == 0);
    KTEST_ASSERT(strcmp(trace_event_name(UAPI_TRACE_CAT_KMOD,
                                         UAPI_TRACE_KMOD_LOAD),
                        "load") == 0);
    KTEST_ASSERT(strcmp(trace_event_name(UAPI_TRACE_CAT_KMOD,
                                         UAPI_TRACE_KMOD_UNLOAD),
                        "unload") == 0);
    KTEST_ASSERT(strcmp(trace_event_name(UAPI_TRACE_CAT_USER,
                                         UAPI_TRACE_USER_START),
                        "start") == 0);
    KTEST_ASSERT(strcmp(trace_event_name(UAPI_TRACE_CAT_USER,
                                         UAPI_TRACE_USER_EXIT),
                        "exit") == 0);
    KTEST_ASSERT(strcmp(trace_event_name(UAPI_TRACE_CAT_USER,
                                         UAPI_TRACE_USER_FAULT),
                        "fault") == 0);
    KTEST_ASSERT(strcmp(trace_event_name(99u, 1u), "unknown") == 0);
    KTEST_ASSERT(strcmp(trace_event_name(UAPI_TRACE_CAT_SCHED, 99u),
                        "unknown") == 0);
    KTEST_ASSERT(trace_snapshot(NULL, 8u) == 0u);

    KTEST_ASSERT(m15_snapshot() >= 1u);
    ready = m15_find(UAPI_TRACE_CAT_BOOT, UAPI_TRACE_BOOT_READY, false, 0);
    found_ready = ready != NULL;
    KTEST_ASSERT(found_ready);
    KTEST_ASSERT(ready->arg1 == UAPI_TRACE_RING_CAPACITY);
    KTEST_ASSERT(ready->cpu < UAPI_TRACE_MAX_CPUS);
    KTEST_ASSERT(ready->tsc != 0);

    pr_info("m15: tracing initialized capacity=%u cpus=%u boot_ready=1 tsc_frequency=%llu",
            (unsigned int)stats.ring_capacity,
            (unsigned int)stats.cpu_count,
            (unsigned long long)stats.tsc_frequency);
}

void m15_test_ring(void)
{
    struct uapi_trace_stats stats;
    const struct uapi_trace_record *first = NULL;
    const struct uapi_trace_record *last = NULL;
    uint32_t retained = 0;
    uint64_t previous_sequence = 0;
    bool sequence_ok = true;
    bool enabled = m15_interrupts_were_enabled();
    uint32_t bsp = percpu_bsp()->index;

    trace_set_enabled(false);
    trace_clear();
    KTEST_ASSERT(trace_get_stats(&stats));
    KTEST_ASSERT(stats.events == 0u);
    KTEST_ASSERT(stats.overwritten == 0u);
    KTEST_ASSERT(stats.cpu_ring_count[bsp] == 0u);

    interrupts_disable();
    trace_set_enabled(true);
    for (uint32_t index = 0; index < 80u; index++) {
        trace_record(UAPI_TRACE_CAT_BOOT, UAPI_TRACE_BOOT_READY, index,
                     0x4d31350000000000ull | index);
    }
    trace_set_enabled(false);
    m15_restore_interrupts(enabled);

    KTEST_ASSERT(trace_get_stats(&stats));
    KTEST_ASSERT(stats.category_counts[UAPI_TRACE_CAT_BOOT] == 80u);
    KTEST_ASSERT(stats.events >= 80u);
    KTEST_ASSERT(stats.overwritten >= 16u);
    KTEST_ASSERT(stats.cpu_ring_count[bsp] == UAPI_TRACE_RING_CAPACITY);

    KTEST_ASSERT(m15_snapshot() >= UAPI_TRACE_RING_CAPACITY);
    for (uint32_t index = 0; index < m15_record_count; index++) {
        const struct uapi_trace_record *record = &m15_records[index];

        if (record->category != UAPI_TRACE_CAT_BOOT ||
            record->event != UAPI_TRACE_BOOT_READY) {
            continue;
        }
        if (first == NULL) {
            first = record;
        }
        last = record;
        if (retained != 0 && record->sequence <= previous_sequence) {
            sequence_ok = false;
        }
        previous_sequence = record->sequence;
        retained++;
    }
    KTEST_ASSERT(retained == UAPI_TRACE_RING_CAPACITY);
    KTEST_ASSERT(first != NULL);
    KTEST_ASSERT(last != NULL);
    KTEST_ASSERT(first->arg0 == 16u);
    KTEST_ASSERT(last->arg0 == 79u);
    KTEST_ASSERT(first->arg1 == (0x4d31350000000000ull | 16u));
    KTEST_ASSERT(last->arg1 == (0x4d31350000000000ull | 79u));
    KTEST_ASSERT(sequence_ok);

    pr_info("m15: overwrite ring retained=%u overwritten=%llu first=%llu last=%llu",
            (unsigned int)retained,
            (unsigned long long)stats.overwritten,
            (unsigned long long)first->arg0,
            (unsigned long long)last->arg0);
}

void m15_test_control(void)
{
    struct uapi_trace_stats stats;
    uint64_t clears;
    bool enabled = m15_interrupts_were_enabled();

    trace_set_enabled(false);
    trace_clear();
    KTEST_ASSERT(trace_get_stats(&stats));
    KTEST_ASSERT(stats.clears >= 1u);
    clears = stats.clears;

    trace_record(UAPI_TRACE_CAT_BOOT, UAPI_TRACE_BOOT_READY, 1u, 2u);
    KTEST_ASSERT(trace_get_stats(&stats));
    KTEST_ASSERT(stats.events == 0u);
    KTEST_ASSERT(!trace_is_enabled());

    interrupts_disable();
    trace_set_enabled(true);
    KTEST_ASSERT(trace_is_enabled());
    trace_record(UAPI_TRACE_CAT_BOOT, UAPI_TRACE_BOOT_READY, 0xaau, 0xbbu);
    KTEST_ASSERT(trace_get_stats(&stats));
    KTEST_ASSERT(stats.enabled == 1u);
    KTEST_ASSERT(stats.category_counts[UAPI_TRACE_CAT_BOOT] == 1u);
    KTEST_ASSERT(trace_snapshot(m15_records, 1u) == 1u);
    KTEST_ASSERT(m15_records[0].category == UAPI_TRACE_CAT_BOOT);
    KTEST_ASSERT(m15_records[0].arg0 == 0xaau);
    m15_restore_interrupts(enabled);

    trace_set_enabled(false);
    KTEST_ASSERT(!trace_is_enabled());
    KTEST_ASSERT(trace_get_stats(&stats));
    KTEST_ASSERT(stats.enabled == 0u);

    trace_clear();
    KTEST_ASSERT(trace_get_stats(&stats));
    KTEST_ASSERT(stats.events == 0u);
    KTEST_ASSERT(stats.overwritten == 0u);
    KTEST_ASSERT(stats.reads == 0u);
    KTEST_ASSERT(stats.clears == clears + 1u);
    KTEST_ASSERT(stats.category_counts[UAPI_TRACE_CAT_BOOT] == 0u);
    KTEST_ASSERT(stats.cpu_ring_count[percpu_bsp()->index] == 0u);

    interrupts_disable();
    trace_set_enabled(true);
    for (uint32_t index = 0; index < 5u; index++) {
        trace_record(UAPI_TRACE_CAT_BOOT, UAPI_TRACE_BOOT_READY, index, 0);
    }
    KTEST_ASSERT(trace_snapshot(m15_records, 3u) == 3u);
    KTEST_ASSERT(m15_records[0].arg0 == 0u);
    KTEST_ASSERT(m15_records[1].arg0 == 1u);
    KTEST_ASSERT(m15_records[2].arg0 == 2u);
    trace_set_enabled(false);
    m15_restore_interrupts(enabled);

    pr_info("m15: enable/disable/clear/read controls and bounded snapshots verified");
}

void m15_test_sched(void)
{
    struct uapi_trace_stats stats;
    uint32_t cpu = m15_worker_cpu();
    int first_id;
    int second_id;

    trace_set_enabled(false);
    trace_clear();
    trace_set_enabled(true);

    first_id = m15_start_worker("m15-sched-a", &m15_worker_a, cpu);
    second_id = m15_start_worker("m15-sched-b", &m15_worker_b, cpu);
    if (first_id < 0 || second_id < 0) {
        atomic_store_release(&m15_worker_a.stop, true);
        atomic_store_release(&m15_worker_b.stop, true);
        trace_set_enabled(false);
        KTEST_ASSERT(first_id >= 0);
        KTEST_ASSERT(second_id >= 0);
    }

    KTEST_ASSERT(m15_wait_started(first_id, M15_WAIT_SECONDS));
    KTEST_ASSERT(m15_wait_started(second_id, M15_WAIT_SECONDS));
    m15_run_window(M15_RUN_MS);
    atomic_store_release(&m15_worker_a.stop, true);
    atomic_store_release(&m15_worker_b.stop, true);
    KTEST_ASSERT(m15_wait_thread(first_id, M15_WAIT_SECONDS));
    KTEST_ASSERT(m15_wait_thread(second_id, M15_WAIT_SECONDS));

    sched_yield();
    trace_set_enabled(false);

    KTEST_ASSERT(trace_get_stats(&stats));
    KTEST_ASSERT(stats.category_counts[UAPI_TRACE_CAT_SCHED] >= 4u);
    KTEST_ASSERT(m15_snapshot() >= 4u);
    KTEST_ASSERT(m15_count(UAPI_TRACE_CAT_SCHED,
                           UAPI_TRACE_SCHED_SWITCH) >= 1u);
    KTEST_ASSERT(m15_count(UAPI_TRACE_CAT_SCHED,
                           UAPI_TRACE_SCHED_SLICE) >= 1u);
    KTEST_ASSERT(m15_count(UAPI_TRACE_CAT_SCHED,
                           UAPI_TRACE_SCHED_PREEMPT) >= 1u);
    KTEST_ASSERT(m15_count(UAPI_TRACE_CAT_SCHED,
                           UAPI_TRACE_SCHED_YIELD) >= 1u);

    pr_info("m15: scheduler tracepoints switches=%u slices=%u preempts=%u yields=%u",
            (unsigned int)m15_count(UAPI_TRACE_CAT_SCHED,
                                    UAPI_TRACE_SCHED_SWITCH),
            (unsigned int)m15_count(UAPI_TRACE_CAT_SCHED,
                                    UAPI_TRACE_SCHED_SLICE),
            (unsigned int)m15_count(UAPI_TRACE_CAT_SCHED,
                                    UAPI_TRACE_SCHED_PREEMPT),
            (unsigned int)m15_count(UAPI_TRACE_CAT_SCHED,
                                    UAPI_TRACE_SCHED_YIELD));
}

void m15_test_irq(void)
{
    struct uapi_trace_stats stats;
    uint64_t deadline;
    bool enabled = m15_interrupts_were_enabled();

    trace_set_enabled(false);
    trace_clear();
    m15_irq_hits = 0;

    interrupts_disable();
    KTEST_ASSERT(irq_register(M15_IRQ_VECTOR, m15_irq_handler));
    trace_set_enabled(true);
    interrupts_enable();
    KTEST_ASSERT(apic_send_ipi(apic_local_id(), M15_IRQ_VECTOR));

    deadline = m15_deadline_ms(2000u);
    while (atomic_load_acquire(&m15_irq_hits) == 0 &&
           cpu_read_tsc() < deadline) {
        cpu_relax();
    }
    m15_wait_deadline(m15_deadline_ms(450u));

    interrupts_disable();
    trace_set_enabled(false);
    KTEST_ASSERT(irq_unregister(M15_IRQ_VECTOR, m15_irq_handler));
    m15_restore_interrupts(enabled);

    KTEST_ASSERT(atomic_load_acquire(&m15_irq_hits) >= 1u);
    KTEST_ASSERT(trace_get_stats(&stats));
    KTEST_ASSERT(stats.category_counts[UAPI_TRACE_CAT_IRQ] >= 2u);
    KTEST_ASSERT(m15_snapshot() >= 2u);
    KTEST_ASSERT(m15_find(UAPI_TRACE_CAT_IRQ,
                          UAPI_TRACE_IRQ_EXTERNAL, true,
                          M15_IRQ_VECTOR) != NULL);
    KTEST_ASSERT(m15_find(UAPI_TRACE_CAT_IRQ, UAPI_TRACE_IRQ_TIMER,
                          false, 0) != NULL);

    pr_info("m15: IRQ tracepoints external_vector=0x%x timer_samples=%u hits=%llu",
            (unsigned int)M15_IRQ_VECTOR,
            (unsigned int)m15_count(UAPI_TRACE_CAT_IRQ,
                                    UAPI_TRACE_IRQ_TIMER),
            (unsigned long long)atomic_load_acquire(&m15_irq_hits));
}

void m15_test_syscall(void)
{
    struct syscall_stats before = *syscall_get_stats();
    struct uapi_trace_stats stats;
    bool enabled = m15_interrupts_were_enabled();
    long status;

    trace_set_enabled(false);
    trace_clear();
    trace_set_enabled(true);

    interrupts_disable();
    (void)syscall_invoke(UAPI_SYS_GETPID, 0, 0, 0, 0, 0, 0);
    status = syscall_invoke(UAPI_SYSCALL_MAX + 1u, 0, 0, 0, 0, 0, 0);
    m15_restore_interrupts(enabled);

    trace_set_enabled(false);
    KTEST_ASSERT(status == -UAPI_ENOSYS);
    KTEST_ASSERT(syscall_get_stats()->calls == before.calls + 2u);
    KTEST_ASSERT(syscall_get_stats()->unknown == before.unknown + 1u);
    KTEST_ASSERT(trace_get_stats(&stats));
    KTEST_ASSERT(stats.category_counts[UAPI_TRACE_CAT_SYSCALL] >= 2u);
    KTEST_ASSERT(m15_snapshot() >= 2u);
    KTEST_ASSERT(m15_find(UAPI_TRACE_CAT_SYSCALL,
                          UAPI_TRACE_SYSCALL_CALL, true,
                          UAPI_SYS_GETPID) != NULL);
    KTEST_ASSERT(m15_find(UAPI_TRACE_CAT_SYSCALL,
                          UAPI_TRACE_SYSCALL_UNKNOWN, true,
                          UAPI_SYSCALL_MAX + 1u) != NULL);

    pr_info("m15: syscall tracepoints calls=%u unknown=%u",
            (unsigned int)m15_count(UAPI_TRACE_CAT_SYSCALL,
                                    UAPI_TRACE_SYSCALL_CALL),
            (unsigned int)m15_count(UAPI_TRACE_CAT_SYSCALL,
                                    UAPI_TRACE_SYSCALL_UNKNOWN));
}

void m15_test_kmod(void)
{
    struct uapi_trace_stats stats;
    const char *error = NULL;
    long status;

    trace_set_enabled(false);
    trace_clear();
    KTEST_ASSERT(kmod_loaded_count() == 0u);

    trace_set_enabled(true);
    if (lockdown_module_load_permitted()) {
        status = kmod_load_boot("/boot/m12sample.elf", &error);
    } else {
        status = kmod_load_boot_selftest("/boot/m12sample.elf", &error);
    }
    KTEST_ASSERT(status == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(kmod_is_loaded("m12sample"));
    KTEST_ASSERT(kmod_unload("m12sample") == 0);
    trace_set_enabled(false);

    KTEST_ASSERT(kmod_loaded_count() == 0u);
    KTEST_ASSERT(trace_get_stats(&stats));
    KTEST_ASSERT(stats.category_counts[UAPI_TRACE_CAT_KMOD] >= 2u);
    KTEST_ASSERT(m15_snapshot() >= 2u);
    KTEST_ASSERT(m15_find(UAPI_TRACE_CAT_KMOD, UAPI_TRACE_KMOD_LOAD,
                          false, 0) != NULL);
    KTEST_ASSERT(m15_find(UAPI_TRACE_CAT_KMOD, UAPI_TRACE_KMOD_UNLOAD,
                          false, 0) != NULL);

    pr_info("m15: module tracepoints load/unload verified");
}

void m15_test_overhead(void)
{
    struct uapi_trace_stats stats;
    uint64_t frequency = m15_tsc_frequency();
    uint64_t start;
    uint64_t end;
    uint64_t elapsed_ns;
    uint64_t ns_per_event;
    bool enabled = m15_interrupts_were_enabled();
    uint32_t bsp = percpu_bsp()->index;

    KTEST_ASSERT(frequency != 0);
    trace_set_enabled(false);
    trace_clear();

    interrupts_disable();
    start = cpu_read_tsc();
    for (uint32_t index = 0; index < M15_OVERHEAD_EVENTS; index++) {
        trace_record(UAPI_TRACE_CAT_BOOT, UAPI_TRACE_BOOT_READY, index, 0);
    }
    end = cpu_read_tsc();
    KTEST_ASSERT(end >= start);

    trace_set_enabled(true);
    start = cpu_read_tsc();
    for (uint32_t index = 0; index < M15_OVERHEAD_EVENTS; index++) {
        trace_record(UAPI_TRACE_CAT_BOOT, UAPI_TRACE_BOOT_READY, index, 0);
    }
    end = cpu_read_tsc();
    trace_set_enabled(false);
    m15_restore_interrupts(enabled);

    KTEST_ASSERT(end >= start);
    elapsed_ns = (end - start) * 1000000000ull / frequency;
    ns_per_event = elapsed_ns / M15_OVERHEAD_EVENTS;

    KTEST_ASSERT(trace_get_stats(&stats));
    KTEST_ASSERT(stats.category_counts[UAPI_TRACE_CAT_BOOT] ==
                 M15_OVERHEAD_EVENTS);
    KTEST_ASSERT(stats.events >= M15_OVERHEAD_EVENTS);
    KTEST_ASSERT(stats.overwritten >=
                 M15_OVERHEAD_EVENTS - UAPI_TRACE_RING_CAPACITY);
    KTEST_ASSERT(stats.cpu_ring_count[bsp] == UAPI_TRACE_RING_CAPACITY);
#if CONFIG_COVERAGE
    /*
     * Trace-pc plus fuzz edge accounting is not timing-neutral under
     * single-threaded TCG; keep a bounded ceiling that still catches a
     * pathological per-event cost.
     */
    KTEST_ASSERT(ns_per_event < 2000000ull);
#else
    KTEST_ASSERT(ns_per_event < 100000ull);
#endif

    /*
     * trace_snapshot() merges every per-CPU ring. A scheduler or IRQ
     * tracepoint on another CPU can fire between trace_clear() and this read,
     * so the merged count may exceed the BSP ring capacity. CPU 0 is copied
     * first, which keeps the first and last retained BSP entries below valid
     * and still proves where the ring wrapped.
     */
    KTEST_ASSERT(m15_snapshot() >= UAPI_TRACE_RING_CAPACITY);
    KTEST_ASSERT(m15_records[0].arg0 ==
                 M15_OVERHEAD_EVENTS - UAPI_TRACE_RING_CAPACITY);
    KTEST_ASSERT(m15_records[UAPI_TRACE_RING_CAPACITY - 1u].arg0 ==
                 M15_OVERHEAD_EVENTS - 1u);

    pr_info("m15: trace overhead events=%u elapsed_ns=%llu ns_per_event=%llu ring=%u",
            (unsigned int)M15_OVERHEAD_EVENTS,
            (unsigned long long)elapsed_ns,
            (unsigned long long)ns_per_event,
            (unsigned int)stats.cpu_ring_count[bsp]);
}

void m15_test_syscall_table(void)
{
    struct syscall_stats before = *syscall_get_stats();
    long status;

    trace_set_enabled(false);
    KTEST_ASSERT(UAPI_SYSCALL_M13_MAX == UAPI_SYS_MSGCTL);
    KTEST_ASSERT(UAPI_SYSCALL_M14_MAX == UAPI_SYS_SCHEDGET);
    KTEST_ASSERT(UAPI_SYSCALL_M15_MAX == UAPI_SYS_TRACEREAD);
    KTEST_ASSERT(UAPI_SYSCALL_MAX >= UAPI_SYSCALL_M15_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_MAX > UAPI_SYSCALL_M14_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_TRACECTL), "tracectl") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_TRACEREAD), "traceread") == 0);
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(syscall_name(UAPI_SYSCALL_MAX + 1u) == NULL);

    status = syscall_invoke(UAPI_SYSCALL_MAX + 1u, 0, 0, 0, 0, 0, 0);
    KTEST_ASSERT(status == -UAPI_ENOSYS);
    KTEST_ASSERT(syscall_get_stats()->calls == before.calls + 1u);
    KTEST_ASSERT(syscall_get_stats()->unknown == before.unknown + 1u);

    pr_info("m15: syscall ABI extended to %u calls",
            (unsigned int)UAPI_SYSCALL_MAX);
}

void m15_test_user_program(void)
{
    const struct kernel_module *module = module_get(M15_USER_MODULE_INDEX);
    struct syscall_stats before = *syscall_get_stats();
    struct syscall_stats after;
    struct uapi_trace_stats stats;
    static struct user_process process;
    const char *error = NULL;
    int pid;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);
    KTEST_ASSERT(module_find("/boot/m15test.elf") == module);

    trace_set_enabled(false);
    trace_clear();
    trace_set_enabled(true);

    KTEST_ASSERT(user_process_load_module_index(&process,
                                                M15_USER_MODULE_INDEX,
                                                "/m15test", &error));
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(user_process_start(&process));
    KTEST_ASSERT(user_process_wait(&process, M15_USER_WAIT_SECONDS));
    KTEST_ASSERT(process.exit_status == 0);

    trace_set_enabled(false);
    after = *syscall_get_stats();
    KTEST_ASSERT(after.tracectls > before.tracectls);
    KTEST_ASSERT(after.tracereads > before.tracereads);
    KTEST_ASSERT(trace_get_stats(&stats));
    KTEST_ASSERT(stats.events > 0u);
    KTEST_ASSERT(stats.category_counts[UAPI_TRACE_CAT_USER] >= 3u);
    KTEST_ASSERT(stats.category_counts[UAPI_TRACE_CAT_SYSCALL] >= 2u);
    KTEST_ASSERT(m15_snapshot() >= 2u);

    pid = process.pid;
    user_process_destroy(&process);
    pr_info("m15: ring-3 tracing program pid=%d tracectls=%llu tracereads=%llu user_events=%llu",
            pid,
            (unsigned long long)after.tracectls,
            (unsigned long long)after.tracereads,
            (unsigned long long)stats.category_counts[UAPI_TRACE_CAT_USER]);
}
