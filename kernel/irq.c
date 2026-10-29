#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/atomic.h>
#include <kernel/apic.h>
#include <kernel/exceptions.h>
#include <kernel/irq.h>
#include <kernel/log.h>
#include <kernel/panic.h>
#include <kernel/string.h>

static irq_handler_t handlers[IRQ_VECTOR_COUNT];
static bool allocated[IRQ_VECTOR_COUNT];
static struct irq_stats statistics;

void irq_init(void)
{
    memset(handlers, 0, sizeof(handlers));
    memset(allocated, 0, sizeof(allocated));
    memset(&statistics, 0, sizeof(statistics));
}

int irq_alloc_vector(void)
{
    for (uint32_t vector = IRQ_ALLOC_FIRST; vector <= IRQ_ALLOC_LAST;
         vector++) {
        if (allocated[vector] || handlers[vector] != NULL) {
            continue;
        }
        allocated[vector] = true;
        return (int)vector;
    }
    return -1;
}

bool irq_free_vector(uint8_t vector)
{
    if (vector < IRQ_ALLOC_FIRST || vector > IRQ_ALLOC_LAST ||
        !allocated[vector]) {
        return false;
    }
    allocated[vector] = false;
    return true;
}

bool irq_vector_is_allocated(uint8_t vector)
{
    return allocated[vector];
}

bool irq_register(uint8_t vector, irq_handler_t handler)
{
    if (handler == NULL || vector < IRQ_VECTOR_MIN ||
        vector > IRQ_VECTOR_MAX) {
        return false;
    }

    irq_handler_t expected = NULL;
    if (!atomic_compare_exchange(&handlers[vector], &expected, handler)) {
        return false;
    }
    atomic_thread_fence_release();
    return true;
}

bool irq_unregister(uint8_t vector, irq_handler_t handler)
{
    if (handler == NULL || vector < IRQ_VECTOR_MIN ||
        vector > IRQ_VECTOR_MAX) {
        return false;
    }

    irq_handler_t expected = handler;
    if (!atomic_compare_exchange(&handlers[vector], &expected, NULL)) {
        return false;
    }
    atomic_thread_fence_release();
    return true;
}

irq_handler_t irq_handler(uint8_t vector)
{
    if (vector < IRQ_VECTOR_MIN || vector > IRQ_VECTOR_MAX) {
        return NULL;
    }
    return atomic_load_acquire(&handlers[vector]);
}

const struct irq_stats *irq_get_stats(void)
{
    return &statistics;
}

void irq_dispatch(struct exception_frame *frame)
{
    uint64_t vector;

    if (frame == NULL) {
        kpanic("IRQ dispatch received a NULL frame");
    }

    vector = frame->vector;
    if (vector < IRQ_VECTOR_MIN || vector >= IRQ_VECTOR_COUNT) {
        kpanic("IRQ dispatch received non-external vector %llu",
               (unsigned long long)vector);
    }

    if (vector == APIC_SPURIOUS_VECTOR) {
        atomic_fetch_add(&statistics.spurious, 1u);
        return;
    }

    atomic_fetch_add(&statistics.dispatched, 1u);

    /*
     * EOI before the handler is deliberate: the timer and reschedule handlers
     * may context-switch. Leaving the vector in service on the old thread's
     * stack would suppress further interrupts until that thread ran again.
     */
    apic_send_eoi();
    atomic_fetch_add(&statistics.eoi, 1u);

    irq_handler_t handler = irq_handler((uint8_t)vector);
    if (handler != NULL) {
        atomic_fetch_add(&statistics.handled, 1u);
        handler(vector, frame);
    } else {
        atomic_fetch_add(&statistics.unhandled, 1u);
    }
}

void irq_report(void)
{
    const struct irq_stats *stats = &statistics;

    pr_info("irq: dispatched=%llu handled=%llu unhandled=%llu eoi=%llu spurious=%llu",
            (unsigned long long)stats->dispatched,
            (unsigned long long)stats->handled,
            (unsigned long long)stats->unhandled,
            (unsigned long long)stats->eoi,
            (unsigned long long)stats->spurious);
}
