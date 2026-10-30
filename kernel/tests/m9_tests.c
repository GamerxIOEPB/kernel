#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/acpi_pci.h>
#include <kernel/apic.h>
#include <kernel/dma.h>
#include <kernel/io.h>
#include <kernel/irq.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m9_tests.h>
#include <kernel/pci.h>
#include <kernel/string.h>
#include <kernel/timer.h>

#define M9_E1000_VENDOR 0x8086u
#define M9_E1000_DEVICE 0x10D3u
#define M9_E1000_DEVICE_LEGACY 0x100Eu
#define M9_E1000_ICR 0x00C0u
#define M9_E1000_ICS 0x00C8u
#define M9_E1000_IMS 0x00D0u
#define M9_IVSHMEM_VENDOR 0x1AF4u
#define M9_IVSHMEM_DEVICE 0x1110u
#define M9_INTX_EXPECTED_GSI 21u
#define M9_PREF_BASE (PCI_RESOURCE_MMIO_BASE + PCI_RESOURCE_MMIO_SIZE / 2u)

static volatile uint32_t *m9_e1000_mmio;
static volatile uint32_t m9_intx_count;

static bool m9_ranges_overlap(uint64_t first, uint64_t first_size,
                              uint64_t second, uint64_t second_size)
{
    if (first_size == 0 || second_size == 0) {
        return false;
    }
    return first < second + second_size && second < first + first_size;
}

static void m9_fill_pattern(uint8_t *buffer, size_t length, uint8_t seed)
{
    for (size_t i = 0; i < length; i++) {
        buffer[i] = (uint8_t)(seed + i * 37u);
    }
}

static bool m9_bar_within(const struct pci_bar *bar, uint64_t base,
                          uint64_t limit)
{
    if (bar == NULL || !bar->present || bar->size == 0 ||
        bar->address == 0 || base > limit || bar->address < base ||
        bar->address > limit) {
        return false;
    }
    return bar->size <= limit - bar->address + 1u;
}

static int m9_find_bar(const struct pci_device *device, bool io)
{
    if (device == NULL) {
        return -1;
    }
    for (uint8_t index = 0; index < PCI_MAX_BARS; index++) {
        const struct pci_bar *bar = &device->bars[index];

        if (bar->present && bar->is_io == io) {
            return (int)index;
        }
    }
    return -1;
}

static int m9_find_prefetch_bar(const struct pci_device *device)
{
    if (device == NULL) {
        return -1;
    }
    for (uint8_t index = 0; index < PCI_MAX_BARS; index++) {
        const struct pci_bar *bar = &device->bars[index];

        if (bar->present && !bar->is_io && bar->prefetchable) {
            return (int)index;
        }
    }
    return -1;
}

static struct pci_device *m9_find_ivshmem(void)
{
    for (uint32_t i = 0; i < pci_count(); i++) {
        struct pci_device *device = pci_get(i);

        if (device != NULL && device->vendor_id == M9_IVSHMEM_VENDOR &&
            device->device_id == M9_IVSHMEM_DEVICE) {
            return device;
        }
    }
    return NULL;
}

static struct pci_device *m9_find_e1000(void)
{
    struct pci_device *fallback = NULL;

    for (uint32_t i = 0; i < pci_count(); i++) {
        struct pci_device *device = pci_get(i);

        if (device == NULL || device->vendor_id != M9_E1000_VENDOR) {
            continue;
        }
        if (device->device_id != M9_E1000_DEVICE &&
            device->device_id != M9_E1000_DEVICE_LEGACY) {
            continue;
        }
        if (device->parent_bridge != NULL) {
            return device;
        }
        fallback = device;
    }
    return fallback;
}

static void m9_intx_handler(uint64_t vector, struct exception_frame *frame)
{
    (void)vector;
    (void)frame;

    if (m9_e1000_mmio != NULL) {
        (void)m9_e1000_mmio[M9_E1000_ICR / 4u];
    }
    m9_intx_count++;
}

static void m9_stress_handler(uint64_t vector, struct exception_frame *frame)
{
    (void)vector;
    (void)frame;
}

static void m9_stress_handler_alt(uint64_t vector,
                                  struct exception_frame *frame)
{
    (void)vector;
    (void)frame;
}

void m9_test_pci_bridge(void)
{
    struct pci_device *e1000;
    struct pci_device *ivshmem;
    struct pci_device *bridge;
    int mmio_bar;
    int io_bar;
    int pref_bar;

    pci_init();
    KTEST_ASSERT(pci_bridge_count() >= 1);
    KTEST_ASSERT(pci_bus_count() >= 2);

    e1000 = m9_find_e1000();
    KTEST_ASSERT(e1000 != NULL);
    bridge = pci_bridge_for_device(e1000);
    KTEST_ASSERT(bridge != NULL);
    KTEST_ASSERT(bridge->bridge.present);
    KTEST_ASSERT((bridge->header_type & PCI_HEADER_TYPE_MASK) == 1u);
    KTEST_ASSERT(bridge->address.bus == 0);
    KTEST_ASSERT(bridge->bridge.secondary_bus == e1000->address.bus);
    KTEST_ASSERT(bridge->bridge.subordinate_bus >=
                 bridge->bridge.secondary_bus);
    KTEST_ASSERT(e1000->address.slot == 1u);
    KTEST_ASSERT(e1000->address.function == 0u);
    KTEST_ASSERT(e1000->ecam);
    KTEST_ASSERT(pci_config_read32(e1000, 0x00u) ==
                 pci_config_read32_legacy(e1000, 0x00u));
    KTEST_ASSERT(pci_config_read32(e1000, 0x10u) ==
                 pci_config_read32_legacy(e1000, 0x10u));

    mmio_bar = m9_find_bar(e1000, false);
    io_bar = m9_find_bar(e1000, true);
    KTEST_ASSERT(mmio_bar >= 0);
    KTEST_ASSERT(io_bar >= 0);
    KTEST_ASSERT(e1000->bars[mmio_bar].present);
    KTEST_ASSERT(e1000->bars[mmio_bar].address != 0);
    KTEST_ASSERT(e1000->bars[io_bar].present);
    KTEST_ASSERT(e1000->bars[io_bar].is_io);
    KTEST_ASSERT(m9_bar_within(&e1000->bars[mmio_bar],
                               bridge->bridge.mem_base,
                               bridge->bridge.mem_limit));
    KTEST_ASSERT(m9_bar_within(&e1000->bars[io_bar],
                               bridge->bridge.io_base,
                               bridge->bridge.io_limit));

    ivshmem = m9_find_ivshmem();
    KTEST_ASSERT(ivshmem != NULL);
    KTEST_ASSERT(pci_bridge_for_device(ivshmem) == bridge);
    KTEST_ASSERT(ivshmem->address.slot == 2u);
    pref_bar = m9_find_prefetch_bar(ivshmem);
    KTEST_ASSERT(pref_bar >= 0);
    KTEST_ASSERT(ivshmem->bars[pref_bar].is_64bit);
    KTEST_ASSERT(m9_bar_within(&ivshmem->bars[pref_bar],
                               bridge->bridge.pref_base,
                               bridge->bridge.pref_limit));

    pr_info("m9: bridge %02x:%02x.%u secondary=%u bus_count=%u bridge_count=%u child=%02x:%02x.%u pref_child=%02x:%02x.%u",
            bridge->address.bus, bridge->address.slot,
            bridge->address.function, bridge->bridge.secondary_bus,
            (unsigned int)pci_bus_count(),
            (unsigned int)pci_bridge_count(), e1000->address.bus,
            e1000->address.slot, e1000->address.function,
            ivshmem->address.bus, ivshmem->address.slot,
            ivshmem->address.function);
}

void m9_test_pci_resources(void)
{
    struct pci_device *e1000 = m9_find_e1000();
    struct pci_device *ivshmem = m9_find_ivshmem();
    struct pci_device *bridge;
    volatile void *mapped = NULL;
    uint64_t mapped_size = 0;
    uint16_t command;
    uint32_t control;
    uint32_t readback_low;
    uint32_t readback_high;
    int mmio_bar;
    int io_bar;
    int pref_bar;

    KTEST_ASSERT(e1000 != NULL);
    KTEST_ASSERT(ivshmem != NULL);
    bridge = pci_bridge_for_device(e1000);
    KTEST_ASSERT(bridge != NULL);
    KTEST_ASSERT(pci_bridge_for_device(ivshmem) == bridge);
    mmio_bar = m9_find_bar(e1000, false);
    io_bar = m9_find_bar(e1000, true);
    pref_bar = m9_find_prefetch_bar(ivshmem);
    KTEST_ASSERT(mmio_bar >= 0);
    KTEST_ASSERT(io_bar >= 0);
    KTEST_ASSERT(pref_bar >= 0);

    command = pci_config_read16(e1000, 0x04u);
    pci_config_write16(e1000, 0x04u,
                       (uint16_t)(command & ~(PCI_COMMAND_IO |
                                              PCI_COMMAND_MEMORY)));
    for (uint8_t index = 0; index < PCI_MAX_BARS; index++) {
        struct pci_bar *bar = &e1000->bars[index];

        if (!bar->present) {
            continue;
        }
        pci_config_write32(e1000, (uint16_t)(0x10u + index * 4u), 0);
        if (bar->is_64bit && index + 1u < PCI_MAX_BARS) {
            pci_config_write32(e1000, (uint16_t)(0x14u + index * 4u), 0);
        }
        bar->address = 0;
        bar->mapped = NULL;
        bar->mapped_size = 0;
    }

    /*
     * Clear every bridge window and its decode enable. The allocator must
     * rebuild both the windows and the child BARs from scratch.
     */
    pci_config_write16(bridge, 0x1Cu, 0);
    pci_config_write16(bridge, 0x20u, 0);
    pci_config_write16(bridge, 0x22u, 0);
    pci_config_write16(bridge, 0x24u, 0);
    pci_config_write16(bridge, 0x26u, 0);
    pci_config_write32(bridge, 0x28u, 0);
    pci_config_write32(bridge, 0x2Cu, 0);
    pci_config_write16(bridge, 0x30u, 0);
    pci_config_write16(bridge, 0x32u, 0);
    bridge->bridge.io_base = 0;
    bridge->bridge.io_limit = 0;
    bridge->bridge.mem_base = 0;
    bridge->bridge.mem_limit = 0;
    bridge->bridge.pref_base = 0;
    bridge->bridge.pref_limit = 0;
    command = pci_config_read16(bridge, 0x04u);
    pci_config_write16(bridge, 0x04u,
                       (uint16_t)(command & ~(PCI_COMMAND_IO |
                                              PCI_COMMAND_MEMORY)));

    KTEST_ASSERT(pci_assign_resources());
    KTEST_ASSERT(bridge->bridge.mem_base <= bridge->bridge.mem_limit);
    KTEST_ASSERT(bridge->bridge.io_base <= bridge->bridge.io_limit);
    KTEST_ASSERT(bridge->bridge.pref_base <= bridge->bridge.pref_limit);
    KTEST_ASSERT(bridge->bridge.pref_base >= M9_PREF_BASE);
    KTEST_ASSERT(m9_bar_within(&ivshmem->bars[pref_bar],
                               bridge->bridge.pref_base,
                               bridge->bridge.pref_limit));
    KTEST_ASSERT(ivshmem->bars[pref_bar].address >= M9_PREF_BASE);
    KTEST_ASSERT((ivshmem->bars[pref_bar].address &
                  (ivshmem->bars[pref_bar].size - 1u)) == 0);
    readback_low = pci_config_read32(
        ivshmem, (uint16_t)(0x10u + pref_bar * 4u));
    readback_high = pci_config_read32(
        ivshmem, (uint16_t)(0x14u + pref_bar * 4u));
    KTEST_ASSERT((readback_low & ~0xFu) ==
                 (uint32_t)ivshmem->bars[pref_bar].address);
    KTEST_ASSERT(readback_high ==
                 (uint32_t)(ivshmem->bars[pref_bar].address >> 32));
    for (uint8_t index = 0; index < PCI_MAX_BARS; index++) {
        const struct pci_bar *bar = &e1000->bars[index];

        if (bar->present && bar->address != 0) {
            KTEST_ASSERT(!m9_ranges_overlap(
                ivshmem->bars[pref_bar].address,
                ivshmem->bars[pref_bar].size, bar->address, bar->size));
        }
    }

    for (uint8_t index = 0; index < PCI_MAX_BARS; index++) {
        const struct pci_bar *bar = &e1000->bars[index];
        uint32_t readback;

        if (!bar->present) {
            continue;
        }
        KTEST_ASSERT(bar->address != 0);
        KTEST_ASSERT((bar->address & (bar->size - 1u)) == 0);
        if (bar->is_io) {
            KTEST_ASSERT(m9_bar_within(bar, bridge->bridge.io_base,
                                       bridge->bridge.io_limit));
            readback =
                pci_config_read32(e1000, (uint16_t)(0x10u + index * 4u));
            KTEST_ASSERT((readback & ~0x3u) == (uint32_t)bar->address);
        } else if (bar->prefetchable) {
            KTEST_ASSERT(m9_bar_within(bar, bridge->bridge.pref_base,
                                       bridge->bridge.pref_limit));
            readback =
                pci_config_read32(e1000, (uint16_t)(0x10u + index * 4u));
            KTEST_ASSERT((readback & ~0xFu) == (uint32_t)bar->address);
        } else {
            KTEST_ASSERT(m9_bar_within(bar, bridge->bridge.mem_base,
                                       bridge->bridge.mem_limit));
            readback =
                pci_config_read32(e1000, (uint16_t)(0x10u + index * 4u));
            KTEST_ASSERT((readback & ~0xFu) == (uint32_t)bar->address);
        }
        for (uint8_t other = 0; other < index; other++) {
            const struct pci_bar *previous = &e1000->bars[other];

            if (!previous->present) {
                continue;
            }
            KTEST_ASSERT(!m9_ranges_overlap(bar->address, bar->size,
                                            previous->address,
                                            previous->size));
        }
    }

    KTEST_ASSERT(pci_map_bar(e1000, (uint8_t)mmio_bar, &mapped,
                             &mapped_size));
    KTEST_ASSERT(mapped != NULL);
    KTEST_ASSERT(mapped_size >= e1000->bars[mmio_bar].size);
    control = *(volatile uint32_t *)mapped;
    KTEST_ASSERT(control != 0xFFFFFFFFu);

    KTEST_ASSERT(pci_program_bridge_windows());
    KTEST_ASSERT(m9_bar_within(&e1000->bars[mmio_bar],
                               bridge->bridge.mem_base,
                               bridge->bridge.mem_limit));
    KTEST_ASSERT(m9_bar_within(&e1000->bars[io_bar],
                               bridge->bridge.io_base,
                               bridge->bridge.io_limit));
    KTEST_ASSERT(m9_bar_within(&ivshmem->bars[pref_bar],
                               bridge->bridge.pref_base,
                               bridge->bridge.pref_limit));

    pr_info("m9: resources mmio_bar=%d mmio=0x%llx io_bar=%d io=0x%llx pref=0x%llx mem=[0x%x-0x%x] io=[0x%x-0x%x] pref_win=[0x%llx-0x%llx]",
            mmio_bar, (unsigned long long)e1000->bars[mmio_bar].address,
            io_bar, (unsigned long long)e1000->bars[io_bar].address,
            (unsigned long long)ivshmem->bars[pref_bar].address,
            bridge->bridge.mem_base, bridge->bridge.mem_limit,
            bridge->bridge.io_base, bridge->bridge.io_limit,
            (unsigned long long)bridge->bridge.pref_base,
            (unsigned long long)bridge->bridge.pref_limit);
}

void m9_test_pci_intx_route(void)
{
    struct pci_device *e1000 = m9_find_e1000();
    struct pci_device *bridge;
    uint32_t gsi = 0;
    uint32_t direct_gsi = 0;
    bool active_low = false;
    bool level_triggered = false;
    bool direct_low = false;
    bool direct_level = false;
    uint8_t pin;

    KTEST_ASSERT(e1000 != NULL);
    bridge = pci_bridge_for_device(e1000);
    KTEST_ASSERT(bridge != NULL);
    KTEST_ASSERT(e1000->irq_pin >= 1u && e1000->irq_pin <= 4u);
    KTEST_ASSERT(acpi_pci_route_count() >= 32u);

    pin = (uint8_t)(e1000->irq_pin - 1u);
    pin = (uint8_t)((pin + e1000->address.slot) % 4u);
    KTEST_ASSERT(acpi_pci_route_lookup(bridge->address.slot, pin,
                                       &direct_gsi, &direct_low,
                                       &direct_level));
    KTEST_ASSERT(pci_legacy_route(e1000, &gsi, &active_low,
                                  &level_triggered));
    KTEST_ASSERT(gsi == direct_gsi);
    KTEST_ASSERT(active_low == direct_low);
    KTEST_ASSERT(level_triggered == direct_level);
    KTEST_ASSERT(gsi == M9_INTX_EXPECTED_GSI);
    KTEST_ASSERT(!active_low);
    KTEST_ASSERT(level_triggered);

    pr_info("m9: intx route pin=%c slot=%u gsi=%u level=%u active_low=%u entries=%u",
            (char)('A' + pin), bridge->address.slot, gsi,
            level_triggered ? 1u : 0u, active_low ? 1u : 0u,
            (unsigned int)acpi_pci_route_count());
}

void m9_test_irq_intx(void)
{
    struct pci_device *e1000 = m9_find_e1000();
    volatile void *mapped = NULL;
    uint64_t mapped_size = 0;
    uint32_t gsi = 0;
    bool active_low = false;
    bool level_triggered = false;
    int vector;
    uint16_t command;
    uint64_t deadline;
    bool delivered;
    bool routed = false;

    KTEST_ASSERT(e1000 != NULL);
    KTEST_ASSERT(pci_legacy_route(e1000, &gsi, &active_low,
                                  &level_triggered));
    {
        int mmio_bar = m9_find_bar(e1000, false);

        KTEST_ASSERT(mmio_bar >= 0);
        KTEST_ASSERT(pci_map_bar(e1000, (uint8_t)mmio_bar, &mapped,
                                 &mapped_size));
        KTEST_ASSERT(mapped_size >= e1000->bars[mmio_bar].size);
    }
    KTEST_ASSERT(mapped != NULL);

    m9_e1000_mmio = mapped;
    m9_intx_count = 0;
    vector = irq_alloc_vector();
    KTEST_ASSERT(vector >= (int)IRQ_ALLOC_FIRST);
    KTEST_ASSERT(vector <= (int)IRQ_ALLOC_LAST);
    KTEST_ASSERT(irq_register((uint8_t)vector, m9_intx_handler));
    KTEST_ASSERT(irq_route_gsi(gsi, (uint8_t)vector, apic_local_id(),
                               level_triggered, active_low));
    routed = true;
    KTEST_ASSERT(irq_gsi_is_routed(gsi));
    KTEST_ASSERT(irq_gsi_vector(gsi) == (uint8_t)vector);

    command = pci_config_read16(e1000, 0x04u);
    command |= PCI_COMMAND_IO | PCI_COMMAND_MEMORY;
    command &= (uint16_t)~PCI_COMMAND_INTX_DISABLE;
    pci_config_write16(e1000, 0x04u, command);

    m9_e1000_mmio[M9_E1000_IMS / 4u] = 0x1u;
    m9_e1000_mmio[M9_E1000_ICS / 4u] = 0x1u;

    interrupts_enable();
    deadline = timer_ticks() + 100u;
    while (m9_intx_count == 0 && timer_ticks() < deadline) {
        cpu_relax();
    }
    interrupts_disable();
    delivered = m9_intx_count > 0;

    m9_e1000_mmio[M9_E1000_IMS / 4u] = 0;
    (void)m9_e1000_mmio[M9_E1000_ICR / 4u];
    if (routed) {
        KTEST_ASSERT(irq_unroute_gsi(gsi));
        KTEST_ASSERT(!irq_gsi_is_routed(gsi));
    }
    KTEST_ASSERT(irq_unregister((uint8_t)vector, m9_intx_handler));
    KTEST_ASSERT(irq_free_vector((uint8_t)vector));
    m9_e1000_mmio = NULL;

    KTEST_ASSERT(delivered);
    pr_info("m9: intx gsi=%u vector=%u count=%u",
            gsi, (unsigned int)vector, (unsigned int)m9_intx_count);
}

void m9_test_irq_stress(void)
{
    bool baseline[IRQ_VECTOR_COUNT] = {false};
    int vectors[IRQ_VECTOR_COUNT];
    uint32_t baseline_count = 0;

    for (uint32_t vector = IRQ_ALLOC_FIRST; vector <= IRQ_ALLOC_LAST;
         vector++) {
        baseline[vector] = irq_vector_is_allocated((uint8_t)vector);
        if (baseline[vector]) {
            baseline_count++;
        }
    }
    KTEST_ASSERT(irq_vector_is_allocated(0x50u));
    KTEST_ASSERT(irq_vector_is_allocated(0x51u));
    KTEST_ASSERT(irq_vector_is_allocated(0x52u));

    for (uint32_t round = 0; round < 4u; round++) {
        uint32_t allocated_count = 0;
        uint32_t allocated_total = 0;

        for (;;) {
            int vector = irq_alloc_vector();

            if (vector < 0) {
                break;
            }
            KTEST_ASSERT(vector >= (int)IRQ_ALLOC_FIRST);
            KTEST_ASSERT(vector <= (int)IRQ_ALLOC_LAST);
            for (uint32_t i = 0; i < allocated_count; i++) {
                KTEST_ASSERT(vectors[i] != vector);
            }
            KTEST_ASSERT(allocated_count < IRQ_VECTOR_COUNT);
            vectors[allocated_count++] = vector;
        }

        for (uint32_t vector = IRQ_ALLOC_FIRST; vector <= IRQ_ALLOC_LAST;
             vector++) {
            if (irq_vector_is_allocated((uint8_t)vector)) {
                allocated_total++;
            }
        }
        KTEST_ASSERT(allocated_total ==
                     IRQ_ALLOC_LAST - IRQ_ALLOC_FIRST + 1u);
        KTEST_ASSERT(irq_alloc_vector() < 0);

        for (uint32_t i = 0; i < allocated_count; i++) {
            KTEST_ASSERT(irq_free_vector((uint8_t)vectors[i]));
            KTEST_ASSERT(!irq_vector_is_allocated((uint8_t)vectors[i]));
        }
        for (uint32_t vector = IRQ_ALLOC_FIRST; vector <= IRQ_ALLOC_LAST;
             vector++) {
            KTEST_ASSERT(irq_vector_is_allocated((uint8_t)vector) ==
                         baseline[vector]);
        }
    }

    {
        int vector = irq_alloc_vector();
        int other;

        KTEST_ASSERT(vector >= (int)IRQ_ALLOC_FIRST);
        KTEST_ASSERT(irq_register((uint8_t)vector, m9_stress_handler));
        KTEST_ASSERT(!irq_register((uint8_t)vector, m9_stress_handler));
        KTEST_ASSERT(!irq_register((uint8_t)vector, m9_stress_handler_alt));
        other = irq_alloc_vector();
        KTEST_ASSERT(other >= 0);
        KTEST_ASSERT(other != vector);
        KTEST_ASSERT(irq_free_vector((uint8_t)other));
        KTEST_ASSERT(irq_unregister((uint8_t)vector, m9_stress_handler));
        KTEST_ASSERT(!irq_unregister((uint8_t)vector, m9_stress_handler));
        KTEST_ASSERT(irq_free_vector((uint8_t)vector));
    }

    pr_info("m9: irq stress baseline=%u rounds=4",
            (unsigned int)baseline_count);
}

void m9_test_dma_stress(void)
{
    uint8_t *blocks[24];
    uint64_t physical[24];
    size_t sizes[24];
    uint32_t baseline = dma_region_count();
    uint64_t large_physical = 0;
    void *large;

    KTEST_ASSERT(baseline <= DMA_MAX_REGIONS);
    KTEST_ASSERT(DMA_MAX_REGIONS - baseline >= 24u);

    for (uint32_t i = 0; i < 24u; i++) {
        sizes[i] = 4096u + (size_t)i * 4096u;
        blocks[i] = dma_alloc_coherent(sizes[i], &physical[i]);
        KTEST_ASSERT(blocks[i] != NULL);
        KTEST_ASSERT(physical[i] != 0);
        KTEST_ASSERT((physical[i] & 0xFFFu) == 0);
        for (uint32_t j = 0; j < i; j++) {
            KTEST_ASSERT(!m9_ranges_overlap(physical[i], sizes[i],
                                            physical[j], sizes[j]));
        }
        m9_fill_pattern(blocks[i], sizes[i], (uint8_t)i);
    }
    KTEST_ASSERT(dma_region_count() == baseline + 24u);

    for (uint32_t i = 0; i < 24u; i++) {
        for (size_t offset = 0; offset < sizes[i]; offset += 512u) {
            KTEST_ASSERT(blocks[i][offset] ==
                         (uint8_t)((uint8_t)i + offset * 37u));
        }
        KTEST_ASSERT(!dma_free_coherent(blocks[i], sizes[i] + 1u));
        KTEST_ASSERT(dma_region_count() == baseline + 24u);
    }
    for (uint32_t i = 0; i < 24u; i++) {
        KTEST_ASSERT(dma_free_coherent(blocks[i], sizes[i]));
    }
    KTEST_ASSERT(dma_region_count() == baseline);

    large = dma_alloc_coherent(512u * 1024u, &large_physical);
    KTEST_ASSERT(large != NULL);
    KTEST_ASSERT(large_physical != 0);
    KTEST_ASSERT((large_physical & 0xFFFu) == 0);
    KTEST_ASSERT(dma_region_count() == baseline + 1u);
    KTEST_ASSERT(dma_free_coherent(large, 512u * 1024u));
    KTEST_ASSERT(dma_region_count() == baseline);

    KTEST_ASSERT(dma_alloc_coherent(0, &large_physical) == NULL);
    KTEST_ASSERT(dma_alloc_coherent(4096u, NULL) == NULL);
    KTEST_ASSERT(!dma_free_coherent(NULL, 4096u));
    KTEST_ASSERT(!dma_free_coherent(blocks[0], 4096u));

    pr_info("m9: dma stress baseline=%u blocks=24 large=%llu",
            (unsigned int)baseline, (unsigned long long)large_physical);
}
