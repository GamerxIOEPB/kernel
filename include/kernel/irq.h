#ifndef KERNEL_IRQ_H
#define KERNEL_IRQ_H

#include <stdbool.h>
#include <stdint.h>

#define IRQ_VECTOR_MIN 32u
#define IRQ_VECTOR_MAX 254u
#define IRQ_VECTOR_COUNT 256u
#define IRQ_MAX_GSI 256u

#define IRQ_ALLOC_FIRST 0x50u
#define IRQ_ALLOC_LAST  0xDFu

struct exception_frame;
struct pci_device;

typedef void (*irq_handler_t)(uint64_t vector, struct exception_frame *frame);

struct irq_stats {
    uint64_t dispatched;
    uint64_t handled;
    uint64_t unhandled;
    uint64_t eoi;
    uint64_t spurious;
};

enum irq_route_source {
    IRQ_ROUTE_SOURCE_UNKNOWN = 0,
    IRQ_ROUTE_SOURCE_BRIDGE,
    IRQ_ROUTE_SOURCE_ROOT,
    IRQ_ROUTE_SOURCE_SWIZZLE,
    IRQ_ROUTE_SOURCE_MSI,
};

struct irq_route_info {
    bool routed;
    bool msi;
    uint32_t gsi;
    uint8_t vector;
    uint32_t cpu_mask;
    uint32_t destination_apic_id;
    bool level_triggered;
    bool active_low;
    enum irq_route_source source;
    uint8_t bus;
    uint8_t slot;
    uint8_t function;
    uint8_t pin;
    uint64_t deliveries;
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
bool irq_route_gsi_info(uint32_t gsi, uint8_t vector, uint32_t cpu_mask,
                        bool level_triggered, bool active_low,
                        enum irq_route_source source, uint8_t bus,
                        uint8_t slot, uint8_t function, uint8_t pin);
bool irq_unroute_gsi(uint32_t gsi);
bool irq_gsi_is_routed(uint32_t gsi);
uint8_t irq_gsi_vector(uint32_t gsi);
bool irq_set_affinity(uint32_t gsi, uint32_t cpu_mask);
bool irq_get_affinity(uint32_t gsi, uint32_t *cpu_mask);
bool irq_get_route_info(uint32_t gsi, struct irq_route_info *info);
bool irq_bind_msi(uint8_t vector, struct pci_device *device, bool msix,
                  uint32_t destination_apic_id);
void irq_unbind_msi(uint8_t vector);
bool irq_set_msi_affinity(uint8_t vector, uint32_t cpu_mask);
bool irq_get_msi_affinity(uint8_t vector, uint32_t *cpu_mask);
bool irq_get_msi_route_info(uint8_t vector, struct irq_route_info *info);
uint64_t irq_vector_deliveries(uint8_t vector);
uint64_t irq_vector_cpu_deliveries(uint8_t vector, uint32_t cpu_index);
uint64_t irq_gsi_deliveries(uint32_t gsi);
void irq_dispatch(struct exception_frame *frame);
const struct irq_stats *irq_get_stats(void);
void irq_report(void);
void irq_report_routes(void);

#endif /* KERNEL_IRQ_H */
