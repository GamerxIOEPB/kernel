#ifndef KERNEL_SPINLOCK_H
#define KERNEL_SPINLOCK_H

#include <stdbool.h>
#include <stdint.h>

#include <kernel/atomic.h>
#include <kernel/cpu.h>
#include <kernel/io.h>

/*
 * A minimal ticket-less spinlock. Contenders poll the lock with a relaxed load
 * and PAUSE before retrying the acquire exchange. Interrupt-disabling variants
 * are used by code that is also reachable from interrupt context.
 */
struct spinlock {
    volatile uint32_t value;
};

#define SPINLOCK_INITIALIZER {0}

static inline void spinlock_init(struct spinlock *lock)
{
    lock->value = 0;
}

static inline bool spinlock_trylock(struct spinlock *lock)
{
    return atomic_exchange_acquire(&lock->value, 1u) == 0;
}

static inline void spinlock_lock(struct spinlock *lock)
{
    while (!spinlock_trylock(lock)) {
        while (atomic_load_relaxed(&lock->value) != 0) {
            cpu_relax();
        }
    }
}

static inline void spinlock_unlock(struct spinlock *lock)
{
    atomic_store_release(&lock->value, 0);
}

static inline uint64_t spinlock_lock_irqsave(struct spinlock *lock)
{
    uint64_t flags = cpu_read_rflags();

    interrupts_disable();
    spinlock_lock(lock);
    return flags;
}

static inline void spinlock_unlock_irqrestore(struct spinlock *lock,
                                              uint64_t flags)
{
    spinlock_unlock(lock);
    if ((flags & (1ull << 9)) != 0) {
        interrupts_enable();
    } else {
        interrupts_disable();
    }
}

#endif /* KERNEL_SPINLOCK_H */
