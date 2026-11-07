#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/audit.h>
#include <kernel/log.h>
#include <kernel/spinlock.h>
#include <kernel/string.h>
#include <kernel/timer.h>

static struct audit_record records[AUDIT_RING_CAPACITY];
static struct spinlock audit_lock = SPINLOCK_INITIALIZER;
static struct audit_stats stats;
static bool initialized;

void audit_init(void)
{
    uint64_t flags;

    if (initialized) {
        return;
    }

    flags = spinlock_lock_irqsave(&audit_lock);
    memset(records, 0, sizeof(records));
    stats.capacity = AUDIT_RING_CAPACITY;
    stats.reserved = 0;
    stats.emitted = 0;
    stats.overwrites = 0;
    initialized = true;
    spinlock_unlock_irqrestore(&audit_lock, flags);

    /* The boot marker also proves that the ring was initialized explicitly. */
    (void)audit_emit(AUDIT_TYPE_BOOT, 0, AUDIT_RING_CAPACITY, 0);
}

uint64_t audit_emit(uint32_t type, int32_t status, uint64_t subject,
                    uint64_t detail)
{
    struct audit_record *record;
    uint64_t sequence;
    uint64_t flags;

    if (!initialized) {
        audit_init();
    }

    flags = spinlock_lock_irqsave(&audit_lock);
    sequence = stats.emitted + 1u;
    record = &records[(sequence - 1u) % AUDIT_RING_CAPACITY];
    if (sequence > AUDIT_RING_CAPACITY) {
        stats.overwrites++;
    }
    stats.emitted = sequence;

    record->sequence = sequence;
    record->timestamp = timer_ticks();
    record->type = type;
    record->status = status;
    record->subject = subject;
    record->detail = detail;

    spinlock_unlock_irqrestore(&audit_lock, flags);
    return sequence;
}

uint64_t audit_sequence(void)
{
    return atomic_load_acquire(&stats.emitted);
}

uint32_t audit_capacity(void)
{
    return AUDIT_RING_CAPACITY;
}

bool audit_read(uint64_t sequence, struct audit_record *record)
{
    const struct audit_record *source;
    uint64_t latest;
    uint64_t flags;

    if (record == NULL || sequence == 0) {
        return false;
    }

    flags = spinlock_lock_irqsave(&audit_lock);
    latest = stats.emitted;
    if (sequence > latest || latest - sequence >= AUDIT_RING_CAPACITY) {
        spinlock_unlock_irqrestore(&audit_lock, flags);
        return false;
    }
    source = &records[(sequence - 1u) % AUDIT_RING_CAPACITY];
    if (source->sequence != sequence) {
        spinlock_unlock_irqrestore(&audit_lock, flags);
        return false;
    }
    *record = *source;
    spinlock_unlock_irqrestore(&audit_lock, flags);
    return true;
}

void audit_get_info(struct audit_info *info)
{
    uint64_t flags;
    uint64_t latest;

    if (info == NULL) {
        return;
    }

    flags = spinlock_lock_irqsave(&audit_lock);
    latest = stats.emitted;
    info->capacity = AUDIT_RING_CAPACITY;
    info->latest = latest;
    info->oldest = latest == 0 ? 0 :
                   (latest > AUDIT_RING_CAPACITY ?
                    latest - AUDIT_RING_CAPACITY + 1u : 1u);
    info->overwrites = stats.overwrites;
    spinlock_unlock_irqrestore(&audit_lock, flags);
}

const struct audit_stats *audit_get_stats(void)
{
    return &stats;
}

void audit_report(void)
{
    const struct audit_stats *current = audit_get_stats();

    pr_info("audit: capacity=%u sequence=%llu overwrites=%llu",
            (unsigned int)current->capacity,
            (unsigned long long)current->emitted,
            (unsigned long long)current->overwrites);
}
