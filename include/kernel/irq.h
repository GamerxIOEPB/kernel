#ifndef KERNEL_IRQ_H
#define KERNEL_IRQ_H

#include <stdbool.h>
#include <stdint.h>

#define IRQ_VECTOR_MIN 32u
#define IRQ_VECTOR_MAX 254u
#define IRQ_VECTOR_COUNT 256u

#define IRQ_ALLOC_FIRST 0x50u
#define IRQ_ALLOC_LAST  0xDFu

struct exception_frame;

typedef void (*irq_handler_t)(uint64_t vector, struct exception_frame *frame);

struct irq_stats {
    uint64_t dispatched;
    uint64_t handled;
    uint64_t unhandled;
    uint64_t eoi;
    uint64_t spurious;
};

void irq_init(void);
bool irq_register(uint8_t vector, irq_handler_t handler);
bool irq_unregister(uint8_t vector, irq_handler_t handler);
irq_handler_t irq_handler(uint8_t vector);
int irq_alloc_vector(void);
bool irq_free_vector(uint8_t vector);
bool irq_vector_is_allocated(uint8_t vector);
bool irq_route_gsi(uint32_t gsi, uint8_t vector,
                   uint32_t destination_apic_id, bool level_triggered,
                   bool active_low);
bool irq_unroute_gsi(uint32_t gsi);
bool irq_gsi_is_routed(uint32_t gsi);
uint8_t irq_gsi_vector(uint32_t gsi);
void irq_dispatch(struct exception_frame *frame);
const struct irq_stats *irq_get_stats(void);
void irq_report(void);

#endif /* KERNEL_IRQ_H */
