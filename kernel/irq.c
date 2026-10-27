#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/apic.h>
#include <kernel/exceptions.h>
#include <kernel/irq.h>
#include <kernel/log.h>
#include <kernel/panic.h>
#include <kernel/string.h>

static irq_handler_t handlers[IRQ_VECTOR_COUNT];
static struct irq_stats statistics;

void irq_init(void)
{
    memset(handlers, 0, sizeof(handlers));
    memset(&statistics, 0, sizeof(statistics));
}

bool irq_register(uint8_t vector, irq_handler_t handler)
{
    if (handler == NULL || vector < IRQ_VECTOR_MIN ||
        vector > IRQ_VECTOR_MAX) {
        return false;
    }
    if (handlers[vector] != NULL) {
        return false;
    }

    handlers[vector] = handler;
    return true;
}

bool irq_unregister(uint8_t vector, irq_handler_t handler)
{
    if (handler == NULL || vector < IRQ_VECTOR_MIN ||
        vector > IRQ_VECTOR_MAX) {
        return false;
    }
    if (handlers[vector] != handler) {
        return false;
    }

    handlers[vector] = NULL;
    return true;
}

irq_handler_t irq_handler(uint8_t vector)
{
    if (vector < IRQ_VECTOR_MIN || vector > IRQ_VECTOR_MAX) {
        return NULL;
    }
    return handlers[vector];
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
        statistics.spurious++;
        return;
    }

    statistics.dispatched++;
    if (handlers[vector] != NULL) {
        statistics.handled++;
        handlers[vector](vector, frame);
    } else {
        statistics.unhandled++;
    }

    apic_send_eoi();
    statistics.eoi++;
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
