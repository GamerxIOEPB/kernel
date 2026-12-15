#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/atomic.h>
#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/eevdf.h>
#include <kernel/io.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m14_tests.h>
#include <kernel/module.h>
#include <kernel/percpu.h>
#include <kernel/sched.h>
#include <kernel/smp.h>
#include <kernel/string.h>
#include <kernel/user.h>

#define M14_IRQ_FLAG 0x200ull
#define M14_WAIT_SECONDS 4u
#define M14_RUN_MS 700u
#if CONFIG_COVERAGE
/*
 * Trace-pc instrumentation stretches each scheduler tick, so accumulate more
 * weighted slices to keep the weight-ratio assertion stable.
 */
#define M14_WEIGHTED_RUN_MS 2100u
#else
#define M14_WEIGHTED_RUN_MS M14_RUN_MS
#endif
#define M14_USER_WAIT_SECONDS 30u

struct m14_worker {
    volatile uint64_t count;
    volatile bool stop;
};

static struct m14_worker m14_worker_a;
static struct m14_worker m14_worker_b;

static uint64_t m14_tsc_frequency(void)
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

static uint64_t m14_deadline_ms(uint32_t milliseconds)
{
    uint64_t frequency = m14_tsc_frequency();

    if (frequency == 0) {
        frequency = 1000000000ull;
    }
    return cpu_read_tsc() + frequency * milliseconds / 1000u;
}

static bool m14_interrupts_were_enabled(void)
{
    return (cpu_read_rflags() & M14_IRQ_FLAG) != 0;
}

static void m14_restore_interrupts(bool enabled)
{
    if (enabled) {
        interrupts_enable();
    } else {
        interrupts_disable();
    }
}

static bool m14_wait_thread(int id, uint32_t seconds)
{
    bool enabled = m14_interrupts_were_enabled();
    uint64_t deadline = m14_deadline_ms(seconds * 1000u);
    bool finished = false;

    interrupts_enable();
    while (!sched_thread_finished(id)) {
        if (cpu_read_tsc() >= deadline) {
            break;
        }
        cpu_relax();
    }
    finished = sched_thread_finished(id);
    m14_restore_interrupts(enabled);
    return finished;
}

static bool m14_wait_started(int id, uint32_t seconds)
{
    bool enabled = m14_interrupts_were_enabled();
    uint64_t deadline = m14_deadline_ms(seconds * 1000u);
    bool started = false;

    interrupts_enable();
    while (!sched_thread_started(id)) {
        if (cpu_read_tsc() >= deadline) {
            break;
        }
        cpu_relax();
    }
    started = sched_thread_started(id);
    m14_restore_interrupts(enabled);
    return started;
}

static void m14_run_window(uint32_t milliseconds)
{
    bool enabled = m14_interrupts_were_enabled();
    uint64_t deadline = m14_deadline_ms(milliseconds);

    interrupts_enable();
    while (cpu_read_tsc() < deadline) {
        cpu_relax();
    }
    m14_restore_interrupts(enabled);
}

static uint32_t m14_worker_cpu(void)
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

static void m14_spin_worker(void *argument)
{
    struct m14_worker *worker = argument;

    while (!atomic_load_acquire(&worker->stop)) {
        worker->count++;
        cpu_relax();
    }
}

static int m14_start_worker(const char *name, struct m14_worker *worker,
                            uint32_t cpu, int nice, uint64_t slice_ns)
{
    int id;

    worker->count = 0;
    atomic_store_release(&worker->stop, false);
    id = sched_create(name, m14_spin_worker, worker, cpu);
    if (id < 0) {
        return -1;
    }
    if (!sched_set_thread_parameters(id, nice, slice_ns)) {
        atomic_store_release(&worker->stop, true);
        (void)m14_wait_thread(id, M14_WAIT_SECONDS);
        return -1;
    }
    return id;
}

static void m14_stop_worker(struct m14_worker *worker)
{
    atomic_store_release(&worker->stop, true);
}

static uint64_t m14_absdiff(uint64_t left, uint64_t right)
{
    return left >= right ? left - right : right - left;
}

void m14_test_policy(void)
{
    struct eevdf_entity entity;
    struct eevdf_entity other;

    KTEST_ASSERT(!eevdf_nice_valid(UAPI_SCHED_NICE_MIN - 1));
    KTEST_ASSERT(eevdf_nice_valid(UAPI_SCHED_NICE_MIN));
    KTEST_ASSERT(eevdf_nice_valid(UAPI_SCHED_NICE_MAX));
    KTEST_ASSERT(!eevdf_nice_valid(UAPI_SCHED_NICE_MAX + 1));

    KTEST_ASSERT(eevdf_weight_from_nice(-20) == 88761u);
    KTEST_ASSERT(eevdf_weight_from_nice(-5) == 3121u);
    KTEST_ASSERT(eevdf_weight_from_nice(-1) == 1277u);
    KTEST_ASSERT(eevdf_weight_from_nice(0) == EEVDF_WEIGHT_NICE0);
    KTEST_ASSERT(eevdf_weight_from_nice(1) == 820u);
    KTEST_ASSERT(eevdf_weight_from_nice(5) == 335u);
    KTEST_ASSERT(eevdf_weight_from_nice(19) == 15u);
    KTEST_ASSERT(eevdf_weight_from_nice(-100) == 88761u);
    KTEST_ASSERT(eevdf_weight_from_nice(100) == 15u);

    KTEST_ASSERT(eevdf_scaled_delta(10000000ull, 1024u) == 10000000ull);
    KTEST_ASSERT(eevdf_scaled_delta(10000000ull, 2048u) == 5000000ull);
    KTEST_ASSERT(eevdf_scaled_delta(10000000ull, 512u) == 20000000ull);
    KTEST_ASSERT(eevdf_scaled_delta(10000000ull, 0u) == 0);
    KTEST_ASSERT(eevdf_scaled_delta(20000000ull, 335u) ==
                 eevdf_scaled_delta(10000000ull, 335u) * 2u);

    eevdf_entity_init(&entity, 0, EEVDF_DEFAULT_SLICE_NS);
    KTEST_ASSERT(entity.vruntime == 0);
    KTEST_ASSERT(entity.deadline == 0);
    KTEST_ASSERT(entity.nice == 0);
    KTEST_ASSERT(entity.weight == EEVDF_WEIGHT_NICE0);
    KTEST_ASSERT(entity.slice_ns == EEVDF_DEFAULT_SLICE_NS);
    KTEST_ASSERT(!entity.queued);

    eevdf_entity_init(&other, 99, 0);
    KTEST_ASSERT(other.nice == UAPI_SCHED_NICE_MAX);
    KTEST_ASSERT(other.weight == 15u);
    KTEST_ASSERT(other.slice_ns == EEVDF_MIN_SLICE_NS);

    eevdf_entity_init(&other, -99, UINT64_MAX);
    KTEST_ASSERT(other.nice == UAPI_SCHED_NICE_MIN);
    KTEST_ASSERT(other.weight == 88761u);
    KTEST_ASSERT(other.slice_ns == EEVDF_MAX_SLICE_NS);

    eevdf_entity_init(&entity, 0, EEVDF_DEFAULT_SLICE_NS);
    KTEST_ASSERT(eevdf_set_parameters(&entity, 5, 10000000ull));
    KTEST_ASSERT(entity.nice == 5);
    KTEST_ASSERT(entity.weight == 335u);
    KTEST_ASSERT(entity.slice_ns == 10000000ull);
    KTEST_ASSERT(entity.deadline == eevdf_scaled_delta(10000000ull, 335u));
    KTEST_ASSERT(!eevdf_set_parameters(&entity, UAPI_SCHED_NICE_MAX + 1, 10000000ull));
    KTEST_ASSERT(!eevdf_set_parameters(&entity, UAPI_SCHED_NICE_MIN - 1, 10000000ull));
    KTEST_ASSERT(!eevdf_set_parameters(&entity, 0, EEVDF_MIN_SLICE_NS - 1u));
    KTEST_ASSERT(!eevdf_set_parameters(&entity, 0, EEVDF_MAX_SLICE_NS + 1u));
    KTEST_ASSERT(entity.nice == 5);
    KTEST_ASSERT(entity.weight == 335u);
    KTEST_ASSERT(entity.slice_ns == 10000000ull);
    KTEST_ASSERT(eevdf_set_parameters(&entity, UAPI_SCHED_NICE_MIN,
                                      EEVDF_MIN_SLICE_NS));
    KTEST_ASSERT(eevdf_set_parameters(&entity, UAPI_SCHED_NICE_MAX,
                                      EEVDF_MAX_SLICE_NS));

    eevdf_entity_init(&entity, 0, EEVDF_DEFAULT_SLICE_NS);
    eevdf_account(&entity, 10000000ull);
    KTEST_ASSERT(entity.vruntime == 10000000ull);
    eevdf_account(&entity, 10000000ull);
    KTEST_ASSERT(entity.vruntime == 20000000ull);

    eevdf_entity_init(&other, 0, EEVDF_DEFAULT_SLICE_NS);
    other.weight = 2048u;
    eevdf_account(&other, 10000000ull);
    KTEST_ASSERT(other.vruntime == 5000000ull);

    eevdf_entity_init(&other, 0, EEVDF_DEFAULT_SLICE_NS);
    other.weight = 512u;
    eevdf_account(&other, 10000000ull);
    KTEST_ASSERT(other.vruntime == 20000000ull);
    eevdf_rearm(&other);
    KTEST_ASSERT(other.deadline ==
                 other.vruntime + eevdf_scaled_delta(other.slice_ns,
                                                     other.weight));

    pr_info("m14: EEVDF weights, slice scaling, deadlines, and accounting verified");
}

void m14_test_order(void)
{
    struct eevdf_rq rq;
    struct eevdf_entity a;
    struct eevdf_entity b;
    struct eevdf_entity c;
    struct eevdf_entity d;
    struct eevdf_entity running;

    eevdf_rq_init(&rq);
    KTEST_ASSERT(rq.count == 0);
    KTEST_ASSERT(rq.min_vruntime == 0);
    KTEST_ASSERT(eevdf_pick(&rq) == NULL);
    KTEST_ASSERT(!eevdf_dequeue(&rq, &a));

    eevdf_entity_init(&a, 0, EEVDF_DEFAULT_SLICE_NS);
    eevdf_entity_init(&b, 0, EEVDF_DEFAULT_SLICE_NS);
    KTEST_ASSERT(eevdf_enqueue(&rq, &a));
    KTEST_ASSERT(a.queued);
    KTEST_ASSERT(rq.count == 1);
    KTEST_ASSERT(a.deadline == EEVDF_DEFAULT_SLICE_NS);
    KTEST_ASSERT(!eevdf_enqueue(&rq, &a));
    KTEST_ASSERT(rq.count == 1);

    KTEST_ASSERT(eevdf_enqueue(&rq, &b));
    KTEST_ASSERT(rq.count == 2);
    KTEST_ASSERT(eevdf_pick(&rq) == &a);
    KTEST_ASSERT(eevdf_dequeue(&rq, &a));
    KTEST_ASSERT(!a.queued);
    KTEST_ASSERT(rq.count == 1);
    KTEST_ASSERT(!eevdf_dequeue(&rq, &a));
    KTEST_ASSERT(eevdf_pick(&rq) == &b);
    KTEST_ASSERT(eevdf_dequeue(&rq, &b));
    KTEST_ASSERT(eevdf_pick(&rq) == NULL);

    /*
     * A waking entity is clamped to the run queue's virtual time. It cannot
     * bank CPU time it did not consume while sleeping.
     */
    rq.min_vruntime = 50000000ull;
    eevdf_entity_init(&a, 0, EEVDF_DEFAULT_SLICE_NS);
    a.vruntime = 10000000ull;
    KTEST_ASSERT(eevdf_enqueue(&rq, &a));
    KTEST_ASSERT(a.vruntime == 50000000ull);
    KTEST_ASSERT(a.deadline == 70000000ull);
    KTEST_ASSERT(eevdf_entity_eligible(&rq, &a));

    eevdf_entity_init(&b, 0, EEVDF_DEFAULT_SLICE_NS);
    b.vruntime = 100000000ull;
    KTEST_ASSERT(eevdf_enqueue(&rq, &b));
    KTEST_ASSERT(b.vruntime == 100000000ull);
    KTEST_ASSERT(!eevdf_entity_eligible(&rq, &b));
    KTEST_ASSERT(eevdf_pick(&rq) == &a);

    eevdf_account(&a, 30000000ull);
    KTEST_ASSERT(a.vruntime == 80000000ull);
    eevdf_update_min_vruntime(&rq, &a);
    KTEST_ASSERT(rq.min_vruntime == 80000000ull);
    KTEST_ASSERT(eevdf_entity_eligible(&rq, &a));
    KTEST_ASSERT(eevdf_pick(&rq) == &a);

    eevdf_account(&a, 30000000ull);
    KTEST_ASSERT(a.vruntime == 110000000ull);
    eevdf_update_min_vruntime(&rq, &a);
    KTEST_ASSERT(rq.min_vruntime == 100000000ull);
    KTEST_ASSERT(!eevdf_entity_eligible(&rq, &a));
    KTEST_ASSERT(eevdf_entity_eligible(&rq, &b));
    KTEST_ASSERT(eevdf_pick(&rq) == &b);

    /*
     * min_vruntime is monotonic even after the lowest-runtime entity leaves.
     */
    KTEST_ASSERT(eevdf_dequeue(&rq, &a));
    eevdf_update_min_vruntime(&rq, NULL);
    KTEST_ASSERT(rq.min_vruntime == 100000000ull);
    KTEST_ASSERT(eevdf_dequeue(&rq, &b));
    KTEST_ASSERT(rq.count == 0);

    /*
     * Weighted deadlines: a nice-5 entity has a later virtual deadline than a
     * nice-0 entity with the same requested slice.
     */
    eevdf_rq_init(&rq);
    rq.min_vruntime = 100000000ull;
    eevdf_entity_init(&c, 0, EEVDF_DEFAULT_SLICE_NS);
    eevdf_entity_init(&d, 5, EEVDF_DEFAULT_SLICE_NS);
    KTEST_ASSERT(eevdf_enqueue(&rq, &c));
    KTEST_ASSERT(eevdf_enqueue(&rq, &d));
    KTEST_ASSERT(c.deadline == 120000000ull);
    KTEST_ASSERT(d.deadline ==
                 100000000ull + eevdf_scaled_delta(EEVDF_DEFAULT_SLICE_NS,
                                                   335u));
    KTEST_ASSERT(eevdf_pick(&rq) == &c);
    KTEST_ASSERT(eevdf_set_parameters(&c, 0, 10000000ull));
    KTEST_ASSERT(c.deadline == 110000000ull);
    KTEST_ASSERT(eevdf_pick(&rq) == &c);

    /*
     * Dequeueing from the middle keeps the remaining order intact.
     */
    eevdf_entity_init(&b, 0, EEVDF_DEFAULT_SLICE_NS);
    b.vruntime = 100000000ull;
    KTEST_ASSERT(eevdf_enqueue(&rq, &b));
    KTEST_ASSERT(eevdf_dequeue(&rq, &d));
    KTEST_ASSERT(rq.count == 2);
    KTEST_ASSERT(rq.tasks[0] == &c);
    KTEST_ASSERT(rq.tasks[1] == &b);
    KTEST_ASSERT(eevdf_pick(&rq) == &c);

    /*
     * Wakeup preemption: the running entity keeps the CPU while its deadline
     * is earlier, yields when a runnable entity has an earlier deadline, and
     * always yields when it is no longer eligible.
     */
    eevdf_rq_init(&rq);
    rq.min_vruntime = 50000000ull;
    eevdf_entity_init(&a, 0, EEVDF_DEFAULT_SLICE_NS);
    eevdf_entity_init(&b, 0, EEVDF_DEFAULT_SLICE_NS);
    a.vruntime = 50000000ull;
    b.vruntime = 50000000ull;
    KTEST_ASSERT(eevdf_enqueue(&rq, &a));
    KTEST_ASSERT(eevdf_enqueue(&rq, &b));

    eevdf_entity_init(&running, 0, EEVDF_DEFAULT_SLICE_NS);
    running.vruntime = 50000000ull;
    eevdf_rearm(&running);
    KTEST_ASSERT(running.deadline == 70000000ull);
    KTEST_ASSERT(!eevdf_preempts(&rq, &running));
    running.deadline = 100000000ull;
    KTEST_ASSERT(eevdf_preempts(&rq, &running));
    running.deadline = 60000000ull;
    KTEST_ASSERT(!eevdf_preempts(&rq, &running));
    running.vruntime = 200000000ull;
    KTEST_ASSERT(eevdf_preempts(&rq, &running));

    pr_info("m14: eligibility, wakeup clamp, weighted order, and preemption verified");
}

void m14_test_attrs(void)
{
    struct sched_thread_info info;
    struct sched_thread_info after;
    struct sched_stats before = *sched_get_stats();
    int self = sched_current_thread_id();
    uint32_t cpu = percpu_index();
    uint64_t min_before;
    uint64_t min_after;
    uint64_t expected_delta;

    KTEST_ASSERT(self >= 0);
    KTEST_ASSERT(!sched_get_thread_info(-1, &info));
    KTEST_ASSERT(!sched_get_thread_info((int)SCHED_MAX_THREADS, &info));
    KTEST_ASSERT(!sched_get_thread_info(self, NULL));
    KTEST_ASSERT(sched_get_thread_info(self, &info));

    KTEST_ASSERT(info.id == self);
    KTEST_ASSERT(info.state == THREAD_RUNNING);
    KTEST_ASSERT(strcmp(sched_thread_state_name(info.state), "running") == 0);
    KTEST_ASSERT(info.running);
    KTEST_ASSERT(!info.queued);
    KTEST_ASSERT(info.cpu == cpu);
    KTEST_ASSERT(info.nice == 0);
    KTEST_ASSERT(info.weight == EEVDF_WEIGHT_NICE0);
    KTEST_ASSERT(info.slice_ns == EEVDF_DEFAULT_SLICE_NS);
    KTEST_ASSERT(info.slice_ticks >= 1u);
    KTEST_ASSERT(info.slice_left >= 1u);
    KTEST_ASSERT(info.ticks > 0);
    KTEST_ASSERT(info.name[0] != '\0');
    KTEST_ASSERT(info.deadline_ns >= info.vruntime_ns);
    KTEST_ASSERT(info.deadline_ns - info.vruntime_ns <=
                 eevdf_scaled_delta(EEVDF_DEFAULT_SLICE_NS,
                                    EEVDF_WEIGHT_NICE0));

    KTEST_ASSERT(strcmp(sched_thread_state_name(THREAD_UNUSED), "unused") == 0);
    KTEST_ASSERT(strcmp(sched_thread_state_name(THREAD_READY), "ready") == 0);
    KTEST_ASSERT(strcmp(sched_thread_state_name(THREAD_BLOCKED), "blocked") == 0);
    KTEST_ASSERT(strcmp(sched_thread_state_name(THREAD_FINISHED), "finished") == 0);
    KTEST_ASSERT(strcmp(sched_thread_state_name(99u), "unknown") == 0);

    KTEST_ASSERT(sched_set_thread_parameters(self, 5, 10000000ull));
    KTEST_ASSERT(sched_get_thread_info(self, &info));
    KTEST_ASSERT(info.nice == 5);
    KTEST_ASSERT(info.weight == 335u);
    KTEST_ASSERT(info.slice_ns == 10000000ull);
    KTEST_ASSERT(info.slice_ticks == 1u);
    expected_delta = eevdf_scaled_delta(10000000ull, 335u);
    KTEST_ASSERT(info.deadline_ns >= info.vruntime_ns);
    KTEST_ASSERT(info.deadline_ns - info.vruntime_ns <= expected_delta);

    KTEST_ASSERT(!sched_set_thread_parameters(self, UAPI_SCHED_NICE_MAX + 1,
                                              10000000ull));
    KTEST_ASSERT(!sched_set_thread_parameters(self, UAPI_SCHED_NICE_MIN - 1,
                                              10000000ull));
    KTEST_ASSERT(!sched_set_thread_parameters(self, 0,
                                              EEVDF_MIN_SLICE_NS - 1u));
    KTEST_ASSERT(!sched_set_thread_parameters(self, 0,
                                              EEVDF_MAX_SLICE_NS + 1u));
    KTEST_ASSERT(!sched_set_thread_parameters(-1, 0,
                                              EEVDF_DEFAULT_SLICE_NS));
    KTEST_ASSERT(!sched_set_thread_parameters((int)SCHED_MAX_THREADS, 0,
                                              EEVDF_DEFAULT_SLICE_NS));
    KTEST_ASSERT(sched_get_thread_info(self, &after));
    KTEST_ASSERT(after.nice == 5);
    KTEST_ASSERT(after.weight == 335u);
    KTEST_ASSERT(after.slice_ns == 10000000ull);

    KTEST_ASSERT(sched_set_thread_parameters(self, 0, EEVDF_DEFAULT_SLICE_NS));
    KTEST_ASSERT(sched_get_thread_info(self, &info));
    KTEST_ASSERT(info.nice == 0);
    KTEST_ASSERT(info.weight == EEVDF_WEIGHT_NICE0);
    KTEST_ASSERT(info.slice_ns == EEVDF_DEFAULT_SLICE_NS);
    KTEST_ASSERT(info.slice_ticks == 2u);

    min_before = sched_cpu_min_vruntime(cpu);
    m14_run_window(50u);
    min_after = sched_cpu_min_vruntime(cpu);
    KTEST_ASSERT(min_after >= min_before);
    KTEST_ASSERT(sched_cpu_runqueue_count(cpu) <= SCHED_MAX_THREADS);
    KTEST_ASSERT(sched_get_stats()->slice_expirations >
                 before.slice_expirations);
    KTEST_ASSERT(sched_get_stats()->switches >= before.switches);

    pr_info("m14: scheduler attributes nice=%d weight=%u slice=%llu ns ticks=%llu min_vruntime=%llu",
            info.nice, (unsigned int)info.weight,
            (unsigned long long)info.slice_ns,
            (unsigned long long)info.ticks,
            (unsigned long long)min_after);
}

void m14_test_fair(void)
{
    struct sched_thread_info info_a;
    struct sched_thread_info info_b;
    struct sched_stats before = *sched_get_stats();
    uint32_t cpu = m14_worker_cpu();
    uint64_t high;
    uint64_t low;
    int id_a;
    int id_b;

    id_a = m14_start_worker("eevdf-fair-a", &m14_worker_a, cpu, 0,
                            EEVDF_DEFAULT_SLICE_NS);
    id_b = m14_start_worker("eevdf-fair-b", &m14_worker_b, cpu, 0,
                            EEVDF_DEFAULT_SLICE_NS);
    if (id_a < 0 || id_b < 0) {
        m14_stop_worker(&m14_worker_a);
        m14_stop_worker(&m14_worker_b);
        KTEST_ASSERT(id_a >= 0);
        KTEST_ASSERT(id_b >= 0);
    }

    KTEST_ASSERT(m14_wait_started(id_a, M14_WAIT_SECONDS));
    KTEST_ASSERT(m14_wait_started(id_b, M14_WAIT_SECONDS));
    m14_run_window(M14_RUN_MS);
    m14_stop_worker(&m14_worker_a);
    m14_stop_worker(&m14_worker_b);
    KTEST_ASSERT(m14_wait_thread(id_a, M14_WAIT_SECONDS));
    KTEST_ASSERT(m14_wait_thread(id_b, M14_WAIT_SECONDS));

    KTEST_ASSERT(sched_get_thread_info(id_a, &info_a));
    KTEST_ASSERT(sched_get_thread_info(id_b, &info_b));
    KTEST_ASSERT(info_a.state == THREAD_FINISHED);
    KTEST_ASSERT(info_b.state == THREAD_FINISHED);
    KTEST_ASSERT(info_a.ticks > 0);
    KTEST_ASSERT(info_b.ticks > 0);
    KTEST_ASSERT(m14_worker_a.count > 0);
    KTEST_ASSERT(m14_worker_b.count > 0);

    high = m14_worker_a.count > m14_worker_b.count ?
           m14_worker_a.count : m14_worker_b.count;
    low = m14_worker_a.count > m14_worker_b.count ?
          m14_worker_b.count : m14_worker_a.count;
    KTEST_ASSERT(high <= low * 4u);
    KTEST_ASSERT(m14_absdiff(info_a.vruntime_ns, info_b.vruntime_ns) <=
                 200000000ull);
    KTEST_ASSERT(sched_get_stats()->switches > before.switches);
    KTEST_ASSERT(sched_get_stats()->slice_expirations >
                 before.slice_expirations);

    pr_info("m14: fair pair counts=%llu/%llu ticks=%llu/%llu vruntime=%llu/%llu",
            (unsigned long long)m14_worker_a.count,
            (unsigned long long)m14_worker_b.count,
            (unsigned long long)info_a.ticks,
            (unsigned long long)info_b.ticks,
            (unsigned long long)info_a.vruntime_ns,
            (unsigned long long)info_b.vruntime_ns);
}

void m14_test_weighted(void)
{
    struct sched_thread_info high_info;
    struct sched_thread_info low_info;
    struct sched_stats before = *sched_get_stats();
    uint32_t cpu = m14_worker_cpu();
    uint64_t high_count;
    uint64_t low_count;
    int high_id;
    int low_id;

    high_id = m14_start_worker("eevdf-high", &m14_worker_a, cpu, -5,
                               EEVDF_DEFAULT_SLICE_NS);
    low_id = m14_start_worker("eevdf-low", &m14_worker_b, cpu, 5,
                              EEVDF_DEFAULT_SLICE_NS);
    if (high_id < 0 || low_id < 0) {
        m14_stop_worker(&m14_worker_a);
        m14_stop_worker(&m14_worker_b);
        KTEST_ASSERT(high_id >= 0);
        KTEST_ASSERT(low_id >= 0);
    }

    KTEST_ASSERT(m14_wait_started(high_id, M14_WAIT_SECONDS));
    KTEST_ASSERT(m14_wait_started(low_id, M14_WAIT_SECONDS));
    m14_run_window(M14_WEIGHTED_RUN_MS);
    m14_stop_worker(&m14_worker_a);
    m14_stop_worker(&m14_worker_b);
    KTEST_ASSERT(m14_wait_thread(high_id, M14_WAIT_SECONDS));
    KTEST_ASSERT(m14_wait_thread(low_id, M14_WAIT_SECONDS));

    KTEST_ASSERT(sched_get_thread_info(high_id, &high_info));
    KTEST_ASSERT(sched_get_thread_info(low_id, &low_info));
    KTEST_ASSERT(high_info.nice == -5);
    KTEST_ASSERT(low_info.nice == 5);
    KTEST_ASSERT(high_info.weight == eevdf_weight_from_nice(-5));
    KTEST_ASSERT(low_info.weight == eevdf_weight_from_nice(5));
    KTEST_ASSERT(high_info.ticks > 0);
    KTEST_ASSERT(low_info.ticks > 0);
    KTEST_ASSERT(m14_worker_a.count > 0);
    KTEST_ASSERT(m14_worker_b.count > 0);

    high_count = m14_worker_a.count;
    low_count = m14_worker_b.count;
    KTEST_ASSERT(high_count > low_count * 2u);
    KTEST_ASSERT(high_info.ticks > low_info.ticks * 2u);
    KTEST_ASSERT(m14_absdiff(high_info.vruntime_ns, low_info.vruntime_ns) <=
                 200000000ull);
    KTEST_ASSERT(sched_get_stats()->slice_expirations >
                 before.slice_expirations);

    pr_info("m14: weighted nice=-5/%u totals=%llu/%llu ticks=%llu/%llu vruntime=%llu/%llu",
            (unsigned int)high_info.weight,
            (unsigned long long)high_count,
            (unsigned long long)low_count,
            (unsigned long long)high_info.ticks,
            (unsigned long long)low_info.ticks,
            (unsigned long long)high_info.vruntime_ns,
            (unsigned long long)low_info.vruntime_ns);
}

void m14_test_latency(void)
{
    struct sched_thread_info short_info;
    struct sched_thread_info long_info;
    struct sched_stats before = *sched_get_stats();
    uint32_t cpu = m14_worker_cpu();
    int short_id;
    int long_id;

    short_id = m14_start_worker("eevdf-short", &m14_worker_a, cpu, 0,
                                10000000ull);
    long_id = m14_start_worker("eevdf-long", &m14_worker_b, cpu, 0,
                               50000000ull);
    if (short_id < 0 || long_id < 0) {
        m14_stop_worker(&m14_worker_a);
        m14_stop_worker(&m14_worker_b);
        KTEST_ASSERT(short_id >= 0);
        KTEST_ASSERT(long_id >= 0);
    }

    KTEST_ASSERT(m14_wait_started(short_id, M14_WAIT_SECONDS));
    KTEST_ASSERT(m14_wait_started(long_id, M14_WAIT_SECONDS));
    m14_run_window(M14_RUN_MS);
    m14_stop_worker(&m14_worker_a);
    m14_stop_worker(&m14_worker_b);
    KTEST_ASSERT(m14_wait_thread(short_id, M14_WAIT_SECONDS));
    KTEST_ASSERT(m14_wait_thread(long_id, M14_WAIT_SECONDS));

    KTEST_ASSERT(sched_get_thread_info(short_id, &short_info));
    KTEST_ASSERT(sched_get_thread_info(long_id, &long_info));
    KTEST_ASSERT(short_info.slice_ticks == 1u);
    KTEST_ASSERT(long_info.slice_ticks == 5u);
    KTEST_ASSERT(short_info.slice_ns == 10000000ull);
    KTEST_ASSERT(long_info.slice_ns == 50000000ull);
    KTEST_ASSERT(short_info.ticks > 0);
    KTEST_ASSERT(long_info.ticks > 0);
    KTEST_ASSERT(m14_worker_a.count > 0);
    KTEST_ASSERT(m14_worker_b.count > 0);
    KTEST_ASSERT(short_info.switches > 0);
    KTEST_ASSERT(long_info.switches > 0);
    /*
     * Equal weight entities receive equal CPU time, so switch counts need not
     * differ. Slice length shows up directly as the rate of slice deadlines:
     * the 10 ms entity expires about five times as often as the 50 ms entity.
     */
    KTEST_ASSERT(short_info.slice_expirations > 0);
    KTEST_ASSERT(long_info.slice_expirations > 0);
    KTEST_ASSERT(short_info.slice_expirations >
                 long_info.slice_expirations * 2u);
    KTEST_ASSERT(short_info.deadline_ns >= short_info.vruntime_ns);
    KTEST_ASSERT(long_info.deadline_ns >= long_info.vruntime_ns);
    KTEST_ASSERT(short_info.deadline_ns - short_info.vruntime_ns <=
                 eevdf_scaled_delta(10000000ull, EEVDF_WEIGHT_NICE0));
    KTEST_ASSERT(long_info.deadline_ns - long_info.vruntime_ns <=
                 eevdf_scaled_delta(50000000ull, EEVDF_WEIGHT_NICE0));
    KTEST_ASSERT(sched_get_stats()->switches > before.switches);

    pr_info("m14: latency slices expirations short=%llu long=%llu switches=%llu/%llu ticks=%llu/%llu",
            (unsigned long long)short_info.slice_expirations,
            (unsigned long long)long_info.slice_expirations,
            (unsigned long long)short_info.switches,
            (unsigned long long)long_info.switches,
            (unsigned long long)short_info.ticks,
            (unsigned long long)long_info.ticks);
}

void m14_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_M13_MAX == UAPI_SYS_MSGCTL);
    KTEST_ASSERT(UAPI_SYSCALL_M14_MAX == UAPI_SYS_SCHEDGET);
    KTEST_ASSERT(UAPI_SYSCALL_MAX >= UAPI_SYSCALL_M14_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_MAX > UAPI_SYSCALL_M13_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SCHEDSET), "schedset") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SCHEDGET), "schedget") == 0);
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_SCHEDSET));
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_SCHEDGET));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(syscall_name(UAPI_SYSCALL_MAX + 1u) == NULL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYSCALL_MAX + 1u, 0, 0, 0, 0, 0, 0) ==
                 -UAPI_ENOSYS);
    KTEST_ASSERT(UAPI_SCHED_SLICE_DEFAULT_NS == EEVDF_DEFAULT_SLICE_NS);
    KTEST_ASSERT(UAPI_SCHED_SLICE_MIN_NS == EEVDF_MIN_SLICE_NS);
    KTEST_ASSERT(UAPI_SCHED_SLICE_MAX_NS == EEVDF_MAX_SLICE_NS);
    pr_info("m14: syscall ABI extended to %u calls",
            (unsigned int)syscall_count());
}

void m14_test_user_program(void)
{
    const struct kernel_module *module = module_get(11);
    struct syscall_stats before = *syscall_get_stats();
    const struct syscall_stats *stats;
    static struct user_process process;
    const char *error = NULL;
    int pid;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);
    KTEST_ASSERT(module_find("/boot/m14test.elf") == module);
    KTEST_ASSERT(user_process_load_module_index(&process, 11, "/m14test",
                                                &error));
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(user_process_start(&process));
    KTEST_ASSERT(user_process_wait(&process, M14_USER_WAIT_SECONDS));
    KTEST_ASSERT(process.exit_status == 0);

    stats = syscall_get_stats();
    KTEST_ASSERT(stats->schedsets > before.schedsets);
    KTEST_ASSERT(stats->schedgets > before.schedgets);

    pid = process.pid;
    user_process_destroy(&process);
    pr_info("m14: ring-3 scheduler program pid=%d schedsets=%llu schedgets=%llu",
            pid,
            (unsigned long long)stats->schedsets,
            (unsigned long long)stats->schedgets);
}
