#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/acpi.h>
#include <kernel/atomic.h>
#include <kernel/apic.h>
#include <kernel/boot.h>
#include <kernel/exceptions.h>
#include <kernel/irq.h>
#include <kernel/log.h>
#include <kernel/panic.h>
#include <kernel/pci.h>
#include <kernel/percpu.h>
#include <kernel/string.h>
#include <kernel/trace.h>

struct irq_gsi_route {
    bool routed;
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

struct irq_msi_binding {
    bool used;
    struct pci_device *device;
    bool msix;
    uint32_t cpu_mask;
    uint32_t destination_apic_id;
    uint64_t deliveries;
};

static irq_handler_t handlers[IRQ_VECTOR_COUNT];
static bool allocated[IRQ_VECTOR_COUNT];
static struct irq_gsi_route gsi_routes[IRQ_MAX_GSI];
static struct irq_msi_binding msi_bindings[IRQ_VECTOR_COUNT];
static uint16_t vector_gsi[IRQ_VECTOR_COUNT];
static uint64_t vector_deliveries[IRQ_VECTOR_COUNT];
static uint64_t vector_cpu_deliveries[KERNEL_MAX_CPUS][IRQ_VECTOR_COUNT];
static struct irq_stats statistics;

void irq_init(void)
{
    memset(handlers, 0, sizeof(handlers));
    memset(allocated, 0, sizeof(allocated));
    memset(gsi_routes, 0, sizeof(gsi_routes));
    memset(msi_bindings, 0, sizeof(msi_bindings));
    memset(vector_gsi, 0xFF, sizeof(vector_gsi));
    memset(vector_deliveries, 0, sizeof(vector_deliveries));
    memset(vector_cpu_deliveries, 0, sizeof(vector_cpu_deliveries));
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

static bool irq_mask_select(uint32_t cpu_mask, uint32_t *destination,
                            uint32_t *lowest)
{
    uint32_t selected = 0;
    bool found = false;

    if (cpu_mask == 0 || destination == NULL || lowest == NULL ||
        (cpu_mask & ~((1u << KERNEL_MAX_CPUS) - 1u)) != 0u) {
        return false;
    }
    for (uint32_t cpu = 0; cpu < KERNEL_MAX_CPUS; cpu++) {
        if ((cpu_mask & (1u << cpu)) == 0u) {
            continue;
        }
        if (!percpu_cpu_is_online(cpu)) {
            return false;
        }
        if (!found) {
            selected = cpu;
            found = true;
        }
    }
    if (!found) {
        return false;
    }
    *lowest = selected;
    *destination = percpu_get(selected)->lapic_id;
    return true;
}

static uint32_t irq_mask_for_destination(uint32_t destination)
{
    for (uint32_t cpu = 0; cpu < KERNEL_MAX_CPUS; cpu++) {
        struct percpu *state = percpu_get(cpu);

        if (state != NULL && state->lapic_id == destination) {
            return 1u << cpu;
        }
    }
    return 0;
}

static bool irq_route_gsi_raw(uint32_t gsi, uint8_t vector,
                              uint32_t destination_apic_id, uint32_t cpu_mask,
                              bool level_triggered, bool active_low,
                              enum irq_route_source source, uint8_t bus,
                              uint8_t slot, uint8_t function, uint8_t pin)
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
    if (gsi_routes[gsi].routed) {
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

    gsi_routes[gsi].routed = true;
    gsi_routes[gsi].vector = vector;
    gsi_routes[gsi].cpu_mask = cpu_mask;
    gsi_routes[gsi].destination_apic_id = destination_apic_id;
    gsi_routes[gsi].level_triggered = level_triggered;
    gsi_routes[gsi].active_low = active_low;
    gsi_routes[gsi].source = source;
    gsi_routes[gsi].bus = bus;
    gsi_routes[gsi].slot = slot;
    gsi_routes[gsi].function = function;
    gsi_routes[gsi].pin = pin;
    gsi_routes[gsi].deliveries = 0;
    if (vector_gsi[vector] == 0xFFFFu) {
        vector_gsi[vector] = (uint16_t)gsi;
    }
    return true;
}

bool irq_route_gsi(uint32_t gsi, uint8_t vector,
                   uint32_t destination_apic_id, bool level_triggered,
                   bool active_low)
{
    return irq_route_gsi_raw(gsi, vector, destination_apic_id,
                             irq_mask_for_destination(destination_apic_id),
                             level_triggered, active_low,
                             IRQ_ROUTE_SOURCE_UNKNOWN, 0, 0, 0, 0);
}

bool irq_route_gsi_info(uint32_t gsi, uint8_t vector, uint32_t cpu_mask,
                        bool level_triggered, bool active_low,
                        enum irq_route_source source, uint8_t bus,
                        uint8_t slot, uint8_t function, uint8_t pin)
{
    uint32_t destination;
    uint32_t lowest;

    if (!irq_mask_select(cpu_mask, &destination, &lowest)) {
        return false;
    }
    (void)lowest;
    return irq_route_gsi_raw(gsi, vector, destination, cpu_mask,
                             level_triggered, active_low, source, bus, slot,
                             function, pin);
}

bool irq_unroute_gsi(uint32_t gsi)
{
    uint8_t index;

    if (gsi >= IRQ_MAX_GSI || !irq_gsi_index(gsi, &index) ||
        !gsi_routes[gsi].routed) {
        return false;
    }
    apic_ioapic_write((uint8_t)(0x10u + index * 2u), APIC_LVT_MASKED);
    if (vector_gsi[gsi_routes[gsi].vector] == (uint16_t)gsi) {
        vector_gsi[gsi_routes[gsi].vector] = 0xFFFFu;
    }
    memset(&gsi_routes[gsi], 0, sizeof(gsi_routes[gsi]));
    return true;
}

bool irq_gsi_is_routed(uint32_t gsi)
{
    return gsi < IRQ_MAX_GSI && gsi_routes[gsi].routed;
}

uint8_t irq_gsi_vector(uint32_t gsi)
{
    if (gsi >= IRQ_MAX_GSI || !gsi_routes[gsi].routed) {
        return 0;
    }
    return gsi_routes[gsi].vector;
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

bool irq_set_affinity(uint32_t gsi, uint32_t cpu_mask)
{
    struct irq_gsi_route *route;
    uint8_t index;
    uint8_t low_register;
    uint8_t high_register;
    uint32_t destination;
    uint32_t lowest;
    uint32_t low;
    uint32_t high;

    if (gsi >= IRQ_MAX_GSI || !irq_gsi_index(gsi, &index)) {
        return false;
    }
    route = &gsi_routes[gsi];
    if (!route->routed ||
        !irq_mask_select(cpu_mask, &destination, &lowest)) {
        return false;
    }
    (void)lowest;

    low_register = (uint8_t)(0x10u + index * 2u);
    high_register = (uint8_t)(0x11u + index * 2u);
    low = apic_ioapic_read(low_register);
    apic_ioapic_write(low_register, low | APIC_LVT_MASKED);
    high = apic_ioapic_read(high_register) & 0x00FFFFFFu;
    high |= (destination & 0xFFu) << 24;
    apic_ioapic_write(high_register, high);
    apic_ioapic_write(low_register, low);

    if ((apic_ioapic_read(high_register) & 0xFF000000u) !=
        ((destination & 0xFFu) << 24)) {
        return false;
    }
    route->cpu_mask = cpu_mask;
    route->destination_apic_id = destination;
    return true;
}

bool irq_get_affinity(uint32_t gsi, uint32_t *cpu_mask)
{
    if (gsi >= IRQ_MAX_GSI || cpu_mask == NULL ||
        !gsi_routes[gsi].routed) {
        return false;
    }
    *cpu_mask = gsi_routes[gsi].cpu_mask;
    return true;
}

bool irq_get_route_info(uint32_t gsi, struct irq_route_info *info)
{
    const struct irq_gsi_route *route;

    if (gsi >= IRQ_MAX_GSI || info == NULL || !gsi_routes[gsi].routed) {
        return false;
    }
    route = &gsi_routes[gsi];
    memset(info, 0, sizeof(*info));
    info->routed = true;
    info->msi = false;
    info->gsi = gsi;
    info->vector = route->vector;
    info->cpu_mask = route->cpu_mask;
    info->destination_apic_id = route->destination_apic_id;
    info->level_triggered = route->level_triggered;
    info->active_low = route->active_low;
    info->source = route->source;
    info->bus = route->bus;
    info->slot = route->slot;
    info->function = route->function;
    info->pin = route->pin;
    info->deliveries = atomic_load_relaxed(&route->deliveries);
    return true;
}

bool irq_bind_msi(uint8_t vector, struct pci_device *device, bool msix,
                  uint32_t destination_apic_id)
{
    if (vector < IRQ_VECTOR_MIN || device == NULL) {
        return false;
    }
    msi_bindings[vector].used = true;
    msi_bindings[vector].device = device;
    msi_bindings[vector].msix = msix;
    msi_bindings[vector].cpu_mask =
        irq_mask_for_destination(destination_apic_id);
    msi_bindings[vector].destination_apic_id = destination_apic_id;
    msi_bindings[vector].deliveries = 0;
    return true;
}

void irq_unbind_msi(uint8_t vector)
{
    memset(&msi_bindings[vector], 0, sizeof(msi_bindings[vector]));
}

bool irq_set_msi_affinity(uint8_t vector, uint32_t cpu_mask)
{
    struct irq_msi_binding *binding;
    uint32_t destination;
    uint32_t lowest;

    if (!irq_mask_select(cpu_mask, &destination, &lowest)) {
        return false;
    }
    (void)lowest;
    binding = &msi_bindings[vector];
    if (!binding->used || binding->device == NULL) {
        return false;
    }
    if (!pci_msi_set_destination(binding->device, destination,
                                 binding->msix)) {
        return false;
    }
    binding->cpu_mask = cpu_mask;
    binding->destination_apic_id = destination;
    return true;
}

bool irq_get_msi_affinity(uint8_t vector, uint32_t *cpu_mask)
{
    if (cpu_mask == NULL || !msi_bindings[vector].used) {
        return false;
    }
    *cpu_mask = msi_bindings[vector].cpu_mask;
    return true;
}

bool irq_get_msi_route_info(uint8_t vector, struct irq_route_info *info)
{
    const struct irq_msi_binding *binding;

    if (info == NULL || !msi_bindings[vector].used) {
        return false;
    }
    binding = &msi_bindings[vector];
    memset(info, 0, sizeof(*info));
    info->routed = true;
    info->msi = true;
    info->gsi = UINT32_MAX;
    info->vector = vector;
    info->cpu_mask = binding->cpu_mask;
    info->destination_apic_id = binding->destination_apic_id;
    info->source = IRQ_ROUTE_SOURCE_MSI;
    info->deliveries = atomic_load_relaxed(&binding->deliveries);
    return true;
}

uint64_t irq_vector_deliveries(uint8_t vector)
{
    return atomic_load_relaxed(&vector_deliveries[vector]);
}

uint64_t irq_vector_cpu_deliveries(uint8_t vector, uint32_t cpu_index)
{
    if (cpu_index >= KERNEL_MAX_CPUS) {
        return 0;
    }
    return atomic_load_relaxed(&vector_cpu_deliveries[cpu_index][vector]);
}

uint64_t irq_gsi_deliveries(uint32_t gsi)
{
    if (gsi >= IRQ_MAX_GSI) {
        return 0;
    }
    return atomic_load_relaxed(&gsi_routes[gsi].deliveries);
}

const struct irq_stats *irq_get_stats(void)
{
    return &statistics;
}

void irq_dispatch(struct exception_frame *frame)
{
    uint64_t vector;
    uint32_t cpu;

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
    cpu = percpu_index();
    if (cpu < KERNEL_MAX_CPUS) {
        atomic_fetch_add(&vector_cpu_deliveries[cpu][vector], 1u);
    }
    atomic_fetch_add(&vector_deliveries[vector], 1u);
    if (vector_gsi[vector] != 0xFFFFu &&
        vector_gsi[vector] < IRQ_MAX_GSI) {
        atomic_fetch_add(&gsi_routes[vector_gsi[vector]].deliveries, 1u);
    }
    if (msi_bindings[vector].used) {
        atomic_fetch_add(&msi_bindings[vector].deliveries, 1u);
    }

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

static const char *irq_source_name(enum irq_route_source source)
{
    switch (source) {
    case IRQ_ROUTE_SOURCE_BRIDGE:
        return "bridge";
    case IRQ_ROUTE_SOURCE_ROOT:
        return "root";
    case IRQ_ROUTE_SOURCE_SWIZZLE:
        return "swizzle";
    case IRQ_ROUTE_SOURCE_MSI:
        return "msi";
    case IRQ_ROUTE_SOURCE_UNKNOWN:
    default:
        return "unknown";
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

void irq_report_routes(void)
{
    for (uint32_t gsi = 0; gsi < IRQ_MAX_GSI; gsi++) {
        const struct irq_gsi_route *route = &gsi_routes[gsi];
        uint32_t cpu = 0;
        uint32_t mask;

        if (!route->routed) {
            continue;
        }
        mask = route->cpu_mask;
        while (cpu < KERNEL_MAX_CPUS && (mask & (1u << cpu)) == 0u) {
            cpu++;
        }
        if (cpu >= KERNEL_MAX_CPUS) {
            cpu = 0;
        }
        pr_info("irq: route source=%s gsi=%u vector=%u cpu=%u apic=%u pin=%c bus=%u slot=%u deliveries=%llu",
                irq_source_name(route->source), (unsigned int)gsi,
                (unsigned int)route->vector, (unsigned int)cpu,
                (unsigned int)route->destination_apic_id,
                route->pin < 4u ? (char)('A' + route->pin) : '?',
                (unsigned int)route->bus,
                (unsigned int)route->slot,
                (unsigned long long)atomic_load_relaxed(&route->deliveries));
    }

    for (uint32_t vector = 0; vector < IRQ_VECTOR_COUNT; vector++) {
        const struct irq_msi_binding *binding = &msi_bindings[vector];
        uint32_t cpu = 0;
        uint32_t mask;

        if (!binding->used) {
            continue;
        }
        mask = binding->cpu_mask;
        while (cpu < KERNEL_MAX_CPUS && (mask & (1u << cpu)) == 0u) {
            cpu++;
        }
        if (cpu >= KERNEL_MAX_CPUS) {
            cpu = 0;
        }
        pr_info("irq: msi source=msi%s vector=%u cpu=%u apic=%u deliveries=%llu",
                binding->msix ? "-x" : "", (unsigned int)vector,
                (unsigned int)cpu,
                (unsigned int)binding->destination_apic_id,
                (unsigned long long)atomic_load_relaxed(&binding->deliveries));
    }
}
