#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/acpi.h>
#include <kernel/atomic.h>
#include <kernel/apic.h>
#include <kernel/exceptions.h>
#include <kernel/irq.h>
#include <kernel/log.h>
#include <kernel/panic.h>
#include <kernel/string.h>
#include <kernel/trace.h>

#define IRQ_MAX_GSI 256u

static irq_handler_t handlers[IRQ_VECTOR_COUNT];
static bool allocated[IRQ_VECTOR_COUNT];
static bool gsi_routed[IRQ_MAX_GSI];
static uint8_t gsi_vectors[IRQ_MAX_GSI];
static struct irq_stats statistics;

void irq_init(void)
{
    memset(handlers, 0, sizeof(handlers));
    memset(allocated, 0, sizeof(allocated));
    memset(gsi_routed, 0, sizeof(gsi_routed));
    memset(gsi_vectors, 0, sizeof(gsi_vectors));
    memset(&statistics, 0, sizeof(statistics));
}

static bool irq_gsi_index(uint32_t gsi, uint8_t *index)
{
    const struct acpi_info *acpi = acpi_get_info();
    const struct apic_info *apic = apic_get_info();
    uint32_t base;

    if (index == NULL || acpi == NULL || apic == NULL ||
        !apic->initialized || acpi->ioapic_count == 0) {
        return false;
    }
    base = acpi->ioapics[0].gsi_base;
    if (gsi < base || gsi - base > apic->ioapic_max_redirection) {
        return false;
    }
    *index = (uint8_t)(gsi - base);
    return true;
}

bool irq_route_gsi(uint32_t gsi, uint8_t vector,
                   uint32_t destination_apic_id, bool level_triggered,
                   bool active_low)
{
    uint8_t index;
    uint8_t low_register;
    uint8_t high_register;
    uint32_t low;
    uint32_t high;

    if (gsi >= IRQ_MAX_GSI || vector < IRQ_VECTOR_MIN ||
        vector > IRQ_VECTOR_MAX || destination_apic_id > 0xFFu ||
        !irq_gsi_index(gsi, &index)) {
        return false;
    }
    if (gsi_routed[gsi]) {
        return false;
    }

    low_register = (uint8_t)(0x10u + index * 2u);
    high_register = (uint8_t)(0x11u + index * 2u);
    low = apic_ioapic_read(low_register);
    if ((low & APIC_LVT_MASKED) == 0) {
        return false;
    }

    high = apic_ioapic_read(high_register);
    high = (high & 0x00FFFFFFu) |
           ((destination_apic_id & 0xFFu) << 24);
    low = (uint32_t)vector;
    if (active_low) {
        low |= 1u << 13;
    }
    if (level_triggered) {
        low |= 1u << 15;
    }

    apic_ioapic_write(high_register, high);
    apic_ioapic_write(low_register, low);

    if ((apic_ioapic_read(low_register) & 0x0001FFFFu) !=
        (low & 0x0001FFFFu)) {
        apic_ioapic_write(low_register, APIC_LVT_MASKED);
        return false;
    }

    gsi_routed[gsi] = true;
    gsi_vectors[gsi] = vector;
    return true;
}

bool irq_unroute_gsi(uint32_t gsi)
{
    uint8_t index;

    if (gsi >= IRQ_MAX_GSI || !irq_gsi_index(gsi, &index) ||
        !gsi_routed[gsi]) {
        return false;
    }
    apic_ioapic_write((uint8_t)(0x10u + index * 2u), APIC_LVT_MASKED);
    gsi_routed[gsi] = false;
    gsi_vectors[gsi] = 0;
    return true;
}

bool irq_gsi_is_routed(uint32_t gsi)
{
    return gsi < IRQ_MAX_GSI && gsi_routed[gsi];
}

uint8_t irq_gsi_vector(uint32_t gsi)
{
    if (gsi >= IRQ_MAX_GSI || !gsi_routed[gsi]) {
        return 0;
    }
    return gsi_vectors[gsi];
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
    trace_irq_event((uint8_t)vector);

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
