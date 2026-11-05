#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/apic.h>
#include <kernel/atomic.h>
#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/log.h>
#include <kernel/percpu.h>
#include <kernel/spinlock.h>
#include <kernel/string.h>
#include <kernel/trace.h>

/*
 * Every CPU owns a fixed overwrite ring. Writers are serialized by one global
 * spinlock: records are tiny and tracing is disabled by default, and a single
 * lock keeps the global sequence and counters coherent without a second layer
 * of atomics. All public operations disable interrupts while the lock is held
 * so a timer interrupt cannot re-enter the facility on the same CPU.
 */
#define TRACE_TIMER_SAMPLE 16u

struct trace_cpu_ring {
    struct uapi_trace_record records[UAPI_TRACE_RING_CAPACITY];
    uint32_t next;
    uint32_t count;
    uint32_t overwritten;
    uint32_t timer_samples;
};

static struct trace_cpu_ring trace_rings[UAPI_TRACE_MAX_CPUS];
static struct spinlock trace_lock = SPINLOCK_INITIALIZER;
static uint64_t trace_sequence;
static uint64_t trace_events;
static uint64_t trace_overwritten;
static uint64_t trace_reads;
static uint64_t trace_clears;
static uint64_t trace_category_counts[UAPI_TRACE_CAT_COUNT];
static uint64_t trace_cpu_events[UAPI_TRACE_MAX_CPUS];
static volatile uint32_t trace_enabled;
static volatile uint32_t trace_initialized;

static uint64_t trace_tsc_frequency(void)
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

static uint32_t trace_cpu_limit(void)
{
    uint32_t count = percpu_online_count();

    if (count > UAPI_TRACE_MAX_CPUS) {
        count = UAPI_TRACE_MAX_CPUS;
    }
    return count;
}

static void trace_commit_locked(uint32_t cpu, uint32_t category,
                                uint32_t event, uint64_t arg0, uint64_t arg1)
{
    struct trace_cpu_ring *ring;
    struct uapi_trace_record *record;
    uint32_t slot;

    if (cpu >= UAPI_TRACE_MAX_CPUS ||
        category >= UAPI_TRACE_CAT_COUNT) {
        return;
    }

    ring = &trace_rings[cpu];
    if (ring->count == UAPI_TRACE_RING_CAPACITY) {
        ring->overwritten++;
        trace_overwritten++;
    } else {
        ring->count++;
    }

    slot = ring->next;
    record = &ring->records[slot];
    memset(record, 0, sizeof(*record));
    record->sequence = ++trace_sequence;
    record->tsc = cpu_read_tsc();
    record->arg0 = arg0;
    record->arg1 = arg1;
    record->cpu = cpu;
    record->category = (uint16_t)category;
    record->event = (uint16_t)event;

    ring->next = (slot + 1u) % UAPI_TRACE_RING_CAPACITY;
    trace_events++;
    trace_category_counts[category]++;
    trace_cpu_events[cpu]++;
}

bool trace_init(void)
{
    uint64_t flags;

    if (atomic_load_acquire(&trace_initialized)) {
        return true;
    }

    flags = spinlock_lock_irqsave(&trace_lock);
    if (!atomic_load_relaxed(&trace_initialized)) {
        memset(trace_rings, 0, sizeof(trace_rings));
        trace_sequence = 0;
        trace_events = 0;
        trace_overwritten = 0;
        trace_reads = 0;
        trace_clears = 0;
        memset(trace_category_counts, 0, sizeof(trace_category_counts));
        memset(trace_cpu_events, 0, sizeof(trace_cpu_events));
        atomic_store_release(&trace_enabled, 0u);
        atomic_store_release(&trace_initialized, 1u);

        /*
         * The boot-ready marker is the one record written while tracing is
         * disabled. It makes the ring self-describing without turning on
         * tracing for the rest of the boot path.
         */
        trace_commit_locked(percpu_index(), UAPI_TRACE_CAT_BOOT,
                            UAPI_TRACE_BOOT_READY, boot_tsc_frequency(),
                            UAPI_TRACE_RING_CAPACITY);
    }
    spinlock_unlock_irqrestore(&trace_lock, flags);
    return true;
}

void trace_set_enabled(bool enabled)
{
    uint64_t flags;

    if (!atomic_load_acquire(&trace_initialized)) {
        return;
    }
    flags = spinlock_lock_irqsave(&trace_lock);
    atomic_store_release(&trace_enabled, enabled ? 1u : 0u);
    spinlock_unlock_irqrestore(&trace_lock, flags);
}

bool trace_is_enabled(void)
{
    return atomic_load_acquire(&trace_initialized) &&
           atomic_load_acquire(&trace_enabled);
}

bool trace_is_initialized(void)
{
    return atomic_load_acquire(&trace_initialized);
}

void trace_clear(void)
{
    uint64_t flags;

    if (!atomic_load_acquire(&trace_initialized)) {
        return;
    }

    flags = spinlock_lock_irqsave(&trace_lock);
    memset(trace_rings, 0, sizeof(trace_rings));
    trace_sequence = 0;
    trace_events = 0;
    trace_overwritten = 0;
    trace_reads = 0;
    memset(trace_category_counts, 0, sizeof(trace_category_counts));
    memset(trace_cpu_events, 0, sizeof(trace_cpu_events));
    trace_clears++;
    spinlock_unlock_irqrestore(&trace_lock, flags);
}

void trace_record(uint32_t category, uint32_t event, uint64_t arg0,
                  uint64_t arg1)
{
    uint64_t flags;

    if (!atomic_load_acquire(&trace_initialized) ||
        !atomic_load_acquire(&trace_enabled)) {
        return;
    }

    flags = spinlock_lock_irqsave(&trace_lock);
    if (atomic_load_relaxed(&trace_enabled)) {
        trace_commit_locked(percpu_index(), category, event, arg0, arg1);
    }
    spinlock_unlock_irqrestore(&trace_lock, flags);
}

void trace_irq_event(uint8_t vector)
{
    uint64_t flags;
    uint32_t cpu;

    if (!atomic_load_acquire(&trace_initialized) ||
        !atomic_load_acquire(&trace_enabled)) {
        return;
    }

    flags = spinlock_lock_irqsave(&trace_lock);
    if (atomic_load_relaxed(&trace_enabled)) {
        cpu = percpu_index();
        if (cpu < UAPI_TRACE_MAX_CPUS) {
            if (vector == APIC_TIMER_VECTOR) {
                trace_rings[cpu].timer_samples++;
                if ((trace_rings[cpu].timer_samples % TRACE_TIMER_SAMPLE) ==
                    0) {
                    trace_commit_locked(cpu, UAPI_TRACE_CAT_IRQ,
                                        UAPI_TRACE_IRQ_TIMER, vector, 0);
                }
            } else {
                trace_commit_locked(cpu, UAPI_TRACE_CAT_IRQ,
                                    UAPI_TRACE_IRQ_EXTERNAL, vector, 0);
            }
        }
    }
    spinlock_unlock_irqrestore(&trace_lock, flags);
}

uint32_t trace_snapshot(struct uapi_trace_record *records, uint32_t capacity)
{
    uint64_t flags;
    uint32_t copied = 0;
    uint32_t cpus;

    if (records == NULL || capacity == 0 ||
        !atomic_load_acquire(&trace_initialized)) {
        return 0;
    }
    if (capacity > UAPI_TRACE_MAX_READ) {
        capacity = UAPI_TRACE_MAX_READ;
    }

    flags = spinlock_lock_irqsave(&trace_lock);
    cpus = trace_cpu_limit();
    for (uint32_t cpu = 0; cpu < cpus && copied < capacity; cpu++) {
        const struct trace_cpu_ring *ring = &trace_rings[cpu];
        uint32_t start;

        if (ring->count == 0) {
            continue;
        }
        start = (ring->next + UAPI_TRACE_RING_CAPACITY - ring->count) %
                UAPI_TRACE_RING_CAPACITY;
        for (uint32_t index = 0;
             index < ring->count && copied < capacity; index++) {
            records[copied++] =
                ring->records[(start + index) % UAPI_TRACE_RING_CAPACITY];
        }
    }
    trace_reads += copied;
    spinlock_unlock_irqrestore(&trace_lock, flags);
    return copied;
}

bool trace_get_stats(struct uapi_trace_stats *stats)
{
    uint64_t flags;
    uint32_t cpus;

    if (stats == NULL || !atomic_load_acquire(&trace_initialized)) {
        return false;
    }

    memset(stats, 0, sizeof(*stats));
    flags = spinlock_lock_irqsave(&trace_lock);
    cpus = trace_cpu_limit();
    stats->events = trace_events;
    stats->overwritten = trace_overwritten;
    stats->reads = trace_reads;
    stats->clears = trace_clears;
    stats->tsc_frequency = trace_tsc_frequency();
    stats->enabled = atomic_load_relaxed(&trace_enabled) ? 1u : 0u;
    stats->initialized = 1u;
    stats->cpu_count = cpus;
    stats->ring_capacity = UAPI_TRACE_RING_CAPACITY;
    for (uint32_t category = 0; category < UAPI_TRACE_CAT_COUNT; category++) {
        stats->category_counts[category] = trace_category_counts[category];
    }
    for (uint32_t cpu = 0; cpu < UAPI_TRACE_MAX_CPUS; cpu++) {
        stats->cpu_events[cpu] = trace_cpu_events[cpu];
        stats->cpu_ring_count[cpu] = trace_rings[cpu].count;
    }
    spinlock_unlock_irqrestore(&trace_lock, flags);
    return true;
}

const char *trace_category_name(uint32_t category)
{
    switch (category) {
    case UAPI_TRACE_CAT_BOOT:
        return "boot";
    case UAPI_TRACE_CAT_SCHED:
        return "sched";
    case UAPI_TRACE_CAT_IRQ:
        return "irq";
    case UAPI_TRACE_CAT_SYSCALL:
        return "syscall";
    case UAPI_TRACE_CAT_KMOD:
        return "kmod";
    case UAPI_TRACE_CAT_USER:
        return "user";
    default:
        return "unknown";
    }
}

const char *trace_event_name(uint32_t category, uint32_t event)
{
    switch (category) {
    case UAPI_TRACE_CAT_BOOT:
        switch (event) {
        case UAPI_TRACE_BOOT_READY:
            return "ready";
        default:
            return "unknown";
        }
    case UAPI_TRACE_CAT_SCHED:
        switch (event) {
        case UAPI_TRACE_SCHED_SWITCH:
            return "switch";
        case UAPI_TRACE_SCHED_SLICE:
            return "slice";
        case UAPI_TRACE_SCHED_PREEMPT:
            return "preempt";
        case UAPI_TRACE_SCHED_YIELD:
            return "yield";
        default:
            return "unknown";
        }
    case UAPI_TRACE_CAT_IRQ:
        switch (event) {
        case UAPI_TRACE_IRQ_EXTERNAL:
            return "external";
        case UAPI_TRACE_IRQ_TIMER:
            return "timer";
        default:
            return "unknown";
        }
    case UAPI_TRACE_CAT_SYSCALL:
        switch (event) {
        case UAPI_TRACE_SYSCALL_CALL:
            return "call";
        case UAPI_TRACE_SYSCALL_UNKNOWN:
            return "unknown";
        default:
            return "unknown";
        }
    case UAPI_TRACE_CAT_KMOD:
        switch (event) {
        case UAPI_TRACE_KMOD_LOAD:
            return "load";
        case UAPI_TRACE_KMOD_UNLOAD:
            return "unload";
        default:
            return "unknown";
        }
    case UAPI_TRACE_CAT_USER:
        switch (event) {
        case UAPI_TRACE_USER_START:
            return "start";
        case UAPI_TRACE_USER_EXIT:
            return "exit";
        case UAPI_TRACE_USER_FAULT:
            return "fault";
        default:
            return "unknown";
        }
    default:
        return "unknown";
    }
}

void trace_print_records(const struct uapi_trace_record *records,
                         uint32_t count)
{
    if (records == NULL) {
        return;
    }

    for (uint32_t index = 0; index < count; index++) {
        const struct uapi_trace_record *record = &records[index];

        pr_info("trace: seq=%llu cpu=%u category=%s event=%s arg0=0x%llx arg1=0x%llx tsc=%llu",
                (unsigned long long)record->sequence,
                (unsigned int)record->cpu,
                trace_category_name(record->category),
                trace_event_name(record->category, record->event),
                (unsigned long long)record->arg0,
                (unsigned long long)record->arg1,
                (unsigned long long)record->tsc);
    }
}

void trace_report(void)
{
    struct uapi_trace_stats stats;

    if (!trace_get_stats(&stats)) {
        pr_warn("trace: facility is not initialized");
        return;
    }
    pr_info("trace: events=%llu overwritten=%llu reads=%llu clears=%llu enabled=%u cpus=%u capacity=%u tsc_frequency=%llu",
            (unsigned long long)stats.events,
            (unsigned long long)stats.overwritten,
            (unsigned long long)stats.reads,
            (unsigned long long)stats.clears,
            (unsigned int)stats.enabled,
            (unsigned int)stats.cpu_count,
            (unsigned int)stats.ring_capacity,
            (unsigned long long)stats.tsc_frequency);
    pr_info("trace: categories boot=%llu sched=%llu irq=%llu syscall=%llu kmod=%llu user=%llu",
            (unsigned long long)stats.category_counts[UAPI_TRACE_CAT_BOOT],
            (unsigned long long)stats.category_counts[UAPI_TRACE_CAT_SCHED],
            (unsigned long long)stats.category_counts[UAPI_TRACE_CAT_IRQ],
            (unsigned long long)stats.category_counts[UAPI_TRACE_CAT_SYSCALL],
            (unsigned long long)stats.category_counts[UAPI_TRACE_CAT_KMOD],
            (unsigned long long)stats.category_counts[UAPI_TRACE_CAT_USER]);
}
