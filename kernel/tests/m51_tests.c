#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/acpi.h>
#include <kernel/acpi_pci.h>
#include <kernel/apic.h>
#include <kernel/boot.h>
#include <kernel/io.h>
#include <kernel/iommu.h>
#include <kernel/irq.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m51_tests.h>
#include <kernel/pci.h>
#include <kernel/percpu.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/timer.h>

#define M51_E1000_VENDOR 0x8086u
#define M51_E1000_DEVICE 0x10D3u
#define M51_E1000_DEVICE_LEGACY 0x100Eu

#define M51_E1000_CTRL  0x0000u
#define M51_E1000_ICR   0x00C0u
#define M51_E1000_ICS   0x00C8u
#define M51_E1000_IMS   0x00D0u
#define M51_E1000_CTRL_RST 0x04000000u

#define M51_AML_CAPACITY 2048u
#define M51_AML_EISA_PNP0A03 0x030AD041u

struct m51_aml {
    uint8_t data[M51_AML_CAPACITY];
    uint32_t length;
};

static volatile uint32_t *m51_e1000_mmio;
static volatile uint32_t m51_irq_count;

static struct pci_device *m51_find_e1000(void)
{
    struct pci_device *fallback = NULL;

    for (uint32_t i = 0; i < pci_count(); i++) {
        struct pci_device *device = pci_get(i);

        if (device == NULL || device->vendor_id != M51_E1000_VENDOR) {
            continue;
        }
        if (device->device_id != M51_E1000_DEVICE &&
            device->device_id != M51_E1000_DEVICE_LEGACY) {
            continue;
        }
        if (device->parent_bridge != NULL) {
            return device;
        }
        fallback = device;
    }
    return fallback;
}

static struct pci_device *m51_find_e1000e(void)
{
    for (uint32_t i = 0; i < pci_count(); i++) {
        struct pci_device *device = pci_get(i);

        if (device != NULL && device->vendor_id == M51_E1000_VENDOR &&
            device->device_id == M51_E1000_DEVICE && device->pcie.present) {
            return device;
        }
    }
    return NULL;
}

static volatile uint32_t *m51_map_mmio(struct pci_device *device,
                                       uint64_t *size)
{
    for (uint8_t index = 0; index < PCI_MAX_BARS; index++) {
        const struct pci_bar *bar = &device->bars[index];
        volatile void *mapped = NULL;

        if (!bar->present || bar->is_io) {
            continue;
        }
        if (pci_map_bar(device, index, &mapped, size)) {
            return mapped;
        }
    }
    return NULL;
}

static uint32_t m51_read(volatile uint32_t *mmio, uint32_t offset)
{
    return mmio[offset / sizeof(uint32_t)];
}

static void m51_write(volatile uint32_t *mmio, uint32_t offset, uint32_t value)
{
    mmio[offset / sizeof(uint32_t)] = value;
    __asm__ volatile("mfence" : : : "memory");
}

static void m51_e1000_reset(volatile uint32_t *mmio)
{
    uint64_t deadline;

    m51_write(mmio, M51_E1000_CTRL, M51_E1000_CTRL_RST);
    deadline = timer_ticks() + 20u;
    while ((m51_read(mmio, M51_E1000_CTRL) & M51_E1000_CTRL_RST) != 0 &&
           timer_ticks() < deadline) {
        cpu_relax();
    }
    m51_write(mmio, M51_E1000_IMS, 0);
    (void)m51_read(mmio, M51_E1000_ICR);
}

static void m51_irq_handler(uint64_t vector, struct exception_frame *frame)
{
    (void)vector;
    (void)frame;

    if (m51_e1000_mmio != NULL) {
        (void)m51_read(m51_e1000_mmio, M51_E1000_ICR);
    }
    m51_irq_count++;
}

static uint32_t m51_cpu_at(uint32_t ordinal)
{
    uint32_t seen = 0;

    for (uint32_t cpu = 0; cpu < KERNEL_MAX_CPUS; cpu++) {
        if (!percpu_cpu_is_online(cpu)) {
            continue;
        }
        if (seen == ordinal) {
            return cpu;
        }
        seen++;
    }
    return UINT32_MAX;
}

static uint32_t m51_lapic_id(uint32_t cpu)
{
    const struct percpu *state = percpu_get(cpu);

    return state != NULL ? state->lapic_id : UINT32_MAX;
}

static bool m51_ioapic_destination(uint32_t gsi, uint32_t *destination)
{
    const struct acpi_info *acpi = acpi_get_info();
    uint32_t base;
    uint8_t index;

    if (acpi == NULL || acpi->ioapic_count == 0 || destination == NULL) {
        return false;
    }
    base = acpi->ioapics[0].gsi_base;
    if (gsi < base || gsi - base > 0xFFu) {
        return false;
    }
    index = (uint8_t)(gsi - base);
    *destination =
        (apic_ioapic_read((uint8_t)(0x11u + index * 2u)) >> 24) & 0xFFu;
    return true;
}

static enum irq_route_source m51_irq_source(enum acpi_pci_route_source source)
{
    switch (source) {
    case ACPI_PCI_ROUTE_BRIDGE:
        return IRQ_ROUTE_SOURCE_BRIDGE;
    case ACPI_PCI_ROUTE_ROOT:
        return IRQ_ROUTE_SOURCE_ROOT;
    case ACPI_PCI_ROUTE_SWIZZLE:
        return IRQ_ROUTE_SOURCE_SWIZZLE;
    case ACPI_PCI_ROUTE_NONE:
    default:
        return IRQ_ROUTE_SOURCE_UNKNOWN;
    }
}

static bool m51_route_live(struct pci_device *device,
                           struct pci_legacy_route *route)
{
    return device != NULL && pci_legacy_route_info(device, route);
}

static void m51_aml_u8(struct m51_aml *builder, uint8_t value)
{
    if (builder->length < sizeof(builder->data)) {
        builder->data[builder->length++] = value;
    }
}

static void m51_aml_bytes(struct m51_aml *builder, const void *data,
                          uint32_t length)
{
    const uint8_t *bytes = data;

    for (uint32_t i = 0; i < length; i++) {
        m51_aml_u8(builder, bytes[i]);
    }
}

static void m51_aml_name(struct m51_aml *builder, const char *name)
{
    m51_aml_bytes(builder, name, 4u);
}

static uint32_t m51_aml_open(struct m51_aml *builder, uint8_t op)
{
    uint32_t position = builder->length;

    m51_aml_u8(builder, op);
    m51_aml_u8(builder, 0x40u);
    m51_aml_u8(builder, 0x00u);
    return position;
}

static void m51_aml_close(struct m51_aml *builder, uint32_t position)
{
    uint32_t length;

    if (builder->length < position + 3u) {
        return;
    }
    length = builder->length - position - 3u + 2u;
    builder->data[position + 1u] =
        (uint8_t)(0x40u | (length & 0x0Fu));
    builder->data[position + 2u] = (uint8_t)(length >> 4);
}

static uint32_t m51_aml_device_open(struct m51_aml *builder)
{
    uint32_t position = builder->length;

    m51_aml_u8(builder, 0x5Bu);
    m51_aml_u8(builder, 0x82u);
    m51_aml_u8(builder, 0x40u);
    m51_aml_u8(builder, 0x00u);
    return position;
}

static void m51_aml_device_close(struct m51_aml *builder, uint32_t position)
{
    uint32_t length;

    if (builder->length < position + 4u) {
        return;
    }
    length = builder->length - position - 4u + 2u;
    builder->data[position + 2u] =
        (uint8_t)(0x40u | (length & 0x0Fu));
    builder->data[position + 3u] = (uint8_t)(length >> 4);
}

static void m51_aml_dword(struct m51_aml *builder, uint32_t value)
{
    m51_aml_u8(builder, 0x0Cu);
    m51_aml_u8(builder, (uint8_t)value);
    m51_aml_u8(builder, (uint8_t)(value >> 8));
    m51_aml_u8(builder, (uint8_t)(value >> 16));
    m51_aml_u8(builder, (uint8_t)(value >> 24));
}

static void m51_aml_integer(struct m51_aml *builder, uint32_t value)
{
    if (value == 0u) {
        m51_aml_u8(builder, 0x00u);
    } else if (value <= 0xFFu) {
        m51_aml_u8(builder, 0x0Au);
        m51_aml_u8(builder, (uint8_t)value);
    } else {
        m51_aml_dword(builder, value);
    }
}

static void m51_aml_named_integer(struct m51_aml *builder, const char *name,
                                  uint32_t value)
{
    m51_aml_u8(builder, 0x08u);
    m51_aml_name(builder, name);
    m51_aml_integer(builder, value);
}

static void m51_aml_named_eisa(struct m51_aml *builder, const char *name,
                               uint32_t value)
{
    m51_aml_u8(builder, 0x08u);
    m51_aml_name(builder, name);
    m51_aml_dword(builder, value);
}

static void m51_aml_named_buffer(struct m51_aml *builder, const char *name,
                                 const uint8_t *payload, uint8_t length)
{
    uint32_t package;

    m51_aml_u8(builder, 0x08u);
    m51_aml_name(builder, name);
    package = m51_aml_open(builder, 0x11u);
    m51_aml_integer(builder, (uint32_t)length);
    m51_aml_bytes(builder, payload, length);
    m51_aml_close(builder, package);
}

static void m51_aml_route(struct m51_aml *builder, uint8_t slot, uint8_t pin,
                          const char *source, uint32_t source_index)
{
    uint32_t package = m51_aml_open(builder, 0x12u);

    m51_aml_u8(builder, 4u);
    m51_aml_dword(builder, ((uint32_t)slot << 16) | 0xFFFFu);
    m51_aml_integer(builder, pin);
    if (source != NULL) {
        m51_aml_name(builder, source);
    } else {
        m51_aml_integer(builder, 0u);
    }
    m51_aml_integer(builder, source_index);
    m51_aml_close(builder, package);
}

static uint32_t m51_aml_prt_open(struct m51_aml *builder)
{
    m51_aml_u8(builder, 0x08u);
    m51_aml_name(builder, "_PRT");
    return m51_aml_open(builder, 0x12u);
}

static void m51_build_bridge_fixture(struct m51_aml *builder)
{
    static const uint8_t crs[] = {
        0x89u, 0x06u, 0x00u, 0x04u, 0x01u, 0x21u, 0x00u, 0x00u, 0x00u
    };
    uint32_t bridge;
    uint32_t link;
    uint32_t prt;
    uint8_t pin;

    memset(builder, 0, sizeof(*builder));
    bridge = m51_aml_device_open(builder);
    m51_aml_name(builder, "PBRG");
    m51_aml_named_integer(builder, "_BBN", 1u);

    link = m51_aml_device_open(builder);
    m51_aml_name(builder, "LNK1");
    m51_aml_named_buffer(builder, "_CRS", crs, (uint8_t)sizeof(crs));
    m51_aml_device_close(builder, link);

    prt = m51_aml_prt_open(builder);
    m51_aml_u8(builder, 4u);
    for (pin = 0; pin < 4u; pin++) {
        m51_aml_route(builder, 1u, pin, "LNK1", 0u);
    }
    m51_aml_close(builder, prt);
    m51_aml_device_close(builder, bridge);
}

static void m51_build_root_fixture(struct m51_aml *builder)
{
    uint32_t root;
    uint32_t link;
    uint32_t prt;
    uint8_t pin;

    memset(builder, 0, sizeof(*builder));
    root = m51_aml_device_open(builder);
    m51_aml_name(builder, "PCI0");
    m51_aml_named_eisa(builder, "_HID", M51_AML_EISA_PNP0A03);
    prt = m51_aml_prt_open(builder);
    m51_aml_u8(builder, 4u);
    for (pin = 0; pin < 4u; pin++) {
        m51_aml_route(builder, 4u, pin, "LNK2", 0u);
    }
    m51_aml_close(builder, prt);
    m51_aml_device_close(builder, root);

    link = m51_aml_device_open(builder);
    m51_aml_name(builder, "LNK2");
    m51_aml_named_integer(builder, "_UID", 21u);
    m51_aml_device_close(builder, link);
}

static void m51_build_swizzle_fixture(struct m51_aml *builder)
{
    uint32_t root;
    uint32_t prt;

    memset(builder, 0, sizeof(*builder));
    root = m51_aml_device_open(builder);
    m51_aml_name(builder, "PCI0");
    m51_aml_named_eisa(builder, "_HID", M51_AML_EISA_PNP0A03);
    prt = m51_aml_prt_open(builder);
    m51_aml_u8(builder, 1u);
    m51_aml_route(builder, 9u, 0u, NULL, 42u);
    m51_aml_close(builder, prt);
    m51_aml_device_close(builder, root);
}

void m51_test_irq_affinity_set(void)
{
    struct pci_device *e1000 = m51_find_e1000();
    struct pci_legacy_route live;
    struct irq_route_info info;
    uint32_t cpu0 = m51_cpu_at(0u);
    uint32_t cpu1 = m51_cpu_at(1u);
    uint32_t offline = UINT32_MAX;
    uint32_t mask = 0;
    uint32_t destination = 0;
    uint32_t expected;
    uint32_t invalid[4];
    int vector;

    KTEST_ASSERT(e1000 != NULL);
    KTEST_ASSERT(cpu0 < KERNEL_MAX_CPUS);
    KTEST_ASSERT(cpu1 < KERNEL_MAX_CPUS);
    KTEST_ASSERT(cpu0 != cpu1);
    for (uint32_t cpu = 0; cpu < KERNEL_MAX_CPUS; cpu++) {
        if (!percpu_cpu_is_online(cpu)) {
            offline = cpu;
            break;
        }
    }
    KTEST_ASSERT(offline < KERNEL_MAX_CPUS);
    KTEST_ASSERT(m51_route_live(e1000, &live));

    vector = irq_alloc_vector();
    KTEST_ASSERT(vector >= (int)IRQ_ALLOC_FIRST);
    KTEST_ASSERT(vector <= (int)IRQ_ALLOC_LAST);
    KTEST_ASSERT(irq_register((uint8_t)vector, m51_irq_handler));
    expected = (1u << cpu0) | (1u << cpu1);
    KTEST_ASSERT(irq_route_gsi_info(
        live.gsi, (uint8_t)vector, expected, live.level_triggered,
        live.active_low, m51_irq_source(live.source), live.bus, live.slot,
        live.function, live.pin));
    KTEST_ASSERT(irq_gsi_is_routed(live.gsi));
    KTEST_ASSERT(irq_get_affinity(live.gsi, &mask));
    KTEST_ASSERT(mask == expected);
    KTEST_ASSERT(irq_get_route_info(live.gsi, &info));
    KTEST_ASSERT(info.source == m51_irq_source(live.source));
    KTEST_ASSERT(info.destination_apic_id == m51_lapic_id(cpu0));
    KTEST_ASSERT(m51_ioapic_destination(live.gsi, &destination));
    KTEST_ASSERT(destination == m51_lapic_id(cpu0));

    KTEST_ASSERT(irq_set_affinity(live.gsi, 1u << cpu1));
    KTEST_ASSERT(irq_get_affinity(live.gsi, &mask));
    KTEST_ASSERT(mask == (1u << cpu1));
    KTEST_ASSERT(m51_ioapic_destination(live.gsi, &destination));
    KTEST_ASSERT(destination == m51_lapic_id(cpu1));

    invalid[0] = 0u;
    invalid[1] = 0xFFFFFFFFu;
    invalid[2] = 1u << offline;
    invalid[3] = (1u << cpu1) | (1u << offline);
    for (uint32_t i = 0; i < 4u; i++) {
        KTEST_ASSERT(!irq_set_affinity(live.gsi, invalid[i]));
        KTEST_ASSERT(irq_get_affinity(live.gsi, &mask));
        KTEST_ASSERT(mask == (1u << cpu1));
        KTEST_ASSERT(m51_ioapic_destination(live.gsi, &destination));
        KTEST_ASSERT(destination == m51_lapic_id(cpu1));
    }

    KTEST_ASSERT(irq_set_affinity(live.gsi, expected));
    KTEST_ASSERT(irq_get_affinity(live.gsi, &mask));
    KTEST_ASSERT(mask == expected);
    KTEST_ASSERT(m51_ioapic_destination(live.gsi, &destination));
    KTEST_ASSERT(destination == m51_lapic_id(cpu0));
    irq_report_routes();
    pr_info("m51: affinity set gsi=%u vector=%u source=%u mask=0x%x cpu=%u apic=%u",
            (unsigned int)live.gsi, (unsigned int)vector,
            (unsigned int)m51_irq_source(live.source), (unsigned int)mask,
            (unsigned int)cpu0, (unsigned int)destination);

    KTEST_ASSERT(irq_unroute_gsi(live.gsi));
    KTEST_ASSERT(!irq_get_affinity(live.gsi, &mask));
    KTEST_ASSERT(!irq_set_affinity(live.gsi, 1u << cpu0));
    KTEST_ASSERT(irq_unregister((uint8_t)vector, m51_irq_handler));
    KTEST_ASSERT(irq_free_vector((uint8_t)vector));
}

void m51_test_irq_affinity_delivery(void)
{
    struct pci_device *e1000 = m51_find_e1000();
    struct pci_legacy_route live;
    struct irq_route_info info;
    volatile void *mapped = NULL;
    uint64_t mapped_size = 0;
    uint64_t deadline;
    uint32_t cpu0 = m51_cpu_at(0u);
    uint32_t cpu1 = m51_cpu_at(1u);
    uint32_t old_cpu_delta;
    uint32_t new_cpu_delta;
    uint64_t old_cpu_before;
    uint64_t new_cpu_before;
    uint64_t gsi_before;
    int vector;
    uint16_t command;

    KTEST_ASSERT(e1000 != NULL);
    KTEST_ASSERT(cpu0 < KERNEL_MAX_CPUS);
    KTEST_ASSERT(cpu1 < KERNEL_MAX_CPUS);
    KTEST_ASSERT(m51_route_live(e1000, &live));
    KTEST_ASSERT(m51_map_mmio(e1000, &mapped_size) != NULL);
    {
        int mmio_bar = -1;

        for (uint8_t index = 0; index < PCI_MAX_BARS; index++) {
            if (e1000->bars[index].present && !e1000->bars[index].is_io) {
                mmio_bar = (int)index;
                break;
            }
        }
        KTEST_ASSERT(mmio_bar >= 0);
        KTEST_ASSERT(pci_map_bar(e1000, (uint8_t)mmio_bar, &mapped,
                                 &mapped_size));
    }
    KTEST_ASSERT(mapped != NULL);
    m51_e1000_mmio = mapped;
    m51_irq_count = 0;

    vector = irq_alloc_vector();
    KTEST_ASSERT(vector >= (int)IRQ_ALLOC_FIRST);
    KTEST_ASSERT(vector <= (int)IRQ_ALLOC_LAST);
    KTEST_ASSERT(irq_register((uint8_t)vector, m51_irq_handler));
    KTEST_ASSERT(irq_route_gsi_info(
        live.gsi, (uint8_t)vector, 1u << cpu0, live.level_triggered,
        live.active_low, m51_irq_source(live.source), live.bus, live.slot,
        live.function, live.pin));

    command = pci_config_read16(e1000, 0x04u);
    command |= PCI_COMMAND_IO | PCI_COMMAND_MEMORY;
    command &= (uint16_t)~PCI_COMMAND_INTX_DISABLE;
    pci_config_write16(e1000, 0x04u, command);
    m51_write(m51_e1000_mmio, M51_E1000_IMS, 1u);
    m51_write(m51_e1000_mmio, M51_E1000_ICS, 1u);

    interrupts_enable();
    deadline = timer_ticks() + 200u;
    while (m51_irq_count == 0u && timer_ticks() < deadline) {
        cpu_relax();
    }
    interrupts_disable();
    KTEST_ASSERT(m51_irq_count > 0u);
    KTEST_ASSERT(irq_get_route_info(live.gsi, &info));
    KTEST_ASSERT(info.deliveries > 0u);
    KTEST_ASSERT(irq_vector_cpu_deliveries((uint8_t)vector, cpu0) > 0u);

    old_cpu_before = irq_vector_cpu_deliveries((uint8_t)vector, cpu0);
    new_cpu_before = irq_vector_cpu_deliveries((uint8_t)vector, cpu1);
    gsi_before = irq_gsi_deliveries(live.gsi);
    KTEST_ASSERT(irq_set_affinity(live.gsi, 1u << cpu1));
    m51_write(m51_e1000_mmio, M51_E1000_IMS, 1u);
    m51_write(m51_e1000_mmio, M51_E1000_ICS, 1u);

    interrupts_enable();
    deadline = timer_ticks() + 200u;
    while (irq_vector_cpu_deliveries((uint8_t)vector, cpu1) == new_cpu_before &&
           timer_ticks() < deadline) {
        cpu_relax();
    }
    interrupts_disable();

    old_cpu_delta = (uint32_t)(irq_vector_cpu_deliveries((uint8_t)vector,
                                                         cpu0) -
                               old_cpu_before);
    new_cpu_delta = (uint32_t)(irq_vector_cpu_deliveries((uint8_t)vector,
                                                         cpu1) -
                               new_cpu_before);
    KTEST_ASSERT(new_cpu_delta > 0u);
    KTEST_ASSERT(old_cpu_delta <= 1u);
    KTEST_ASSERT(irq_gsi_deliveries(live.gsi) > gsi_before);
    irq_report_routes();
    pr_info("m51: affinity delivery gsi=%u vector=%u old_cpu=%u old_delta=%u new_cpu=%u new_delta=%u count=%u",
            (unsigned int)live.gsi, (unsigned int)vector,
            (unsigned int)cpu0, (unsigned int)old_cpu_delta,
            (unsigned int)cpu1, (unsigned int)new_cpu_delta,
            (unsigned int)m51_irq_count);

    m51_write(m51_e1000_mmio, M51_E1000_IMS, 0u);
    (void)m51_read(m51_e1000_mmio, M51_E1000_ICR);
    m51_e1000_mmio = NULL;

    KTEST_ASSERT(irq_unroute_gsi(live.gsi));
    KTEST_ASSERT(irq_unregister((uint8_t)vector, m51_irq_handler));
    KTEST_ASSERT(irq_free_vector((uint8_t)vector));
}

void m51_test_irq_msi_affinity(void)
{
    struct pci_device *device = m51_find_e1000e();
    struct irq_route_info info;
    volatile uint32_t *mmio;
    uint64_t mmio_size = 0;
    uint64_t deadline;
    uint32_t cpu_old;
    uint32_t cpu_new = m51_cpu_at(1u);
    uint32_t cpu_msix = m51_cpu_at(2u);
    uint32_t mask = 0;
    uint32_t address;
    uint64_t old_before;
    uint64_t new_before;
    uint32_t old_delta;
    uint32_t new_delta;
    int vector;
    int handle;
    int msix_vector;
    int msix_handle;

    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(device->msi.present);
    KTEST_ASSERT(cpu_new < KERNEL_MAX_CPUS);
    KTEST_ASSERT(cpu_msix < KERNEL_MAX_CPUS);
    cpu_old = percpu_find_by_lapic_id(apic_local_id());
    KTEST_ASSERT(cpu_old < KERNEL_MAX_CPUS);
    KTEST_ASSERT(cpu_old != cpu_new);
    if (device->msi_enabled || device->msix_enabled) {
        pci_msi_disable(device);
    }
    KTEST_ASSERT(!device->msi_enabled);
    KTEST_ASSERT(!device->msix_enabled);
    mmio = m51_map_mmio(device, &mmio_size);
    KTEST_ASSERT(mmio != NULL);
    KTEST_ASSERT(pci_enable_device(device));
    m51_e1000_reset(mmio);
    m51_e1000_mmio = mmio;
    m51_irq_count = 0;

    vector = irq_alloc_vector();
    KTEST_ASSERT(vector >= (int)IRQ_ALLOC_FIRST);
    KTEST_ASSERT(vector <= (int)IRQ_ALLOC_LAST);
    KTEST_ASSERT(irq_register((uint8_t)vector, m51_irq_handler));
    KTEST_ASSERT(pci_msi_enable(device, (uint8_t)vector, apic_local_id()));
    KTEST_ASSERT(device->msi_enabled);
    KTEST_ASSERT(device->irq_vector == (uint8_t)vector);
    KTEST_ASSERT(irq_get_msi_affinity((uint8_t)vector, &mask));
    KTEST_ASSERT(mask == (1u << cpu_old));

    KTEST_ASSERT(irq_set_msi_affinity((uint8_t)vector, 1u << cpu_new));
    KTEST_ASSERT(irq_get_msi_affinity((uint8_t)vector, &mask));
    KTEST_ASSERT(mask == (1u << cpu_new));
    KTEST_ASSERT(irq_get_msi_route_info((uint8_t)vector, &info));
    KTEST_ASSERT(info.msi);
    KTEST_ASSERT(info.destination_apic_id == m51_lapic_id(cpu_new));
    if (iommu_ir_enabled()) {
        KTEST_ASSERT(device->irte_handle >= 0);
    } else {
        address = pci_config_read32(
            device, (uint16_t)(device->msi.capability + 4u));
        KTEST_ASSERT(((address >> 12) & 0xFFu) == m51_lapic_id(cpu_new));
    }

    old_before = irq_vector_cpu_deliveries((uint8_t)vector, cpu_old);
    new_before = irq_vector_cpu_deliveries((uint8_t)vector, cpu_new);
    m51_write(mmio, M51_E1000_IMS, 1u);
    m51_write(mmio, M51_E1000_ICS, 1u);
    interrupts_enable();
    deadline = timer_ticks() + 500u;
    while (m51_irq_count == 0u && timer_ticks() < deadline) {
        cpu_relax();
    }
    interrupts_disable();
    KTEST_ASSERT(m51_irq_count > 0u);
    old_delta = (uint32_t)(irq_vector_cpu_deliveries((uint8_t)vector,
                                                     cpu_old) - old_before);
    new_delta = (uint32_t)(irq_vector_cpu_deliveries((uint8_t)vector,
                                                     cpu_new) - new_before);
    KTEST_ASSERT(new_delta > 0u);
    KTEST_ASSERT(old_delta <= 1u);
    KTEST_ASSERT(irq_get_msi_route_info((uint8_t)vector, &info));
    KTEST_ASSERT(info.deliveries > 0u);
    handle = device->irte_handle;
    irq_report_routes();
    pr_info("m51: msi affinity vector=%u cpu_old=%u old_delta=%u cpu_new=%u new_delta=%u irte=%d iommu_ir=%u count=%u",
            (unsigned int)vector, (unsigned int)cpu_old,
            (unsigned int)old_delta, (unsigned int)cpu_new,
            (unsigned int)new_delta, handle,
            iommu_ir_enabled() ? 1u : 0u, (unsigned int)m51_irq_count);

    m51_write(mmio, M51_E1000_IMS, 0u);
    (void)m51_read(mmio, M51_E1000_ICR);
    pci_msi_disable(device);
    KTEST_ASSERT(!device->msi_enabled);
    KTEST_ASSERT(!irq_get_msi_affinity((uint8_t)vector, &mask));
    KTEST_ASSERT(irq_unregister((uint8_t)vector, m51_irq_handler));
    KTEST_ASSERT(irq_free_vector((uint8_t)vector));

    if (device->msix.present) {
        msix_vector = irq_alloc_vector();
        KTEST_ASSERT(msix_vector >= (int)IRQ_ALLOC_FIRST);
        KTEST_ASSERT(msix_vector <= (int)IRQ_ALLOC_LAST);
        KTEST_ASSERT(irq_register((uint8_t)msix_vector, m51_irq_handler));
        KTEST_ASSERT(pci_msix_enable(device, (uint8_t)msix_vector,
                                     apic_local_id()));
        KTEST_ASSERT(device->msix_enabled);
        KTEST_ASSERT(!device->msi_enabled);
        KTEST_ASSERT(irq_set_msi_affinity((uint8_t)msix_vector,
                                          1u << cpu_msix));
        KTEST_ASSERT(irq_get_msi_affinity((uint8_t)msix_vector, &mask));
        KTEST_ASSERT(mask == (1u << cpu_msix));
        KTEST_ASSERT(irq_get_msi_route_info((uint8_t)msix_vector, &info));
        KTEST_ASSERT(info.destination_apic_id == m51_lapic_id(cpu_msix));
        if (!iommu_ir_enabled()) {
            volatile uint8_t *table = NULL;
            uint64_t table_size = 0;
            volatile uint32_t *entry;

            KTEST_ASSERT(pci_map_bar(device, device->msix.table_bar,
                                     (volatile void **)&table,
                                     &table_size));
            KTEST_ASSERT(table != NULL);
            KTEST_ASSERT(device->msix.table_offset < table_size);
            entry = (volatile uint32_t *)(table +
                                          device->msix.table_offset);
            KTEST_ASSERT(((entry[0] >> 12) & 0xFFu) ==
                         m51_lapic_id(cpu_msix));
        }
        msix_handle = device->irte_handle;
        pr_info("m51: msix affinity vector=%u cpu=%u apic=%u entries=%u irte=%d",
                (unsigned int)msix_vector, (unsigned int)cpu_msix,
                (unsigned int)m51_lapic_id(cpu_msix),
                (unsigned int)device->msix.table_size, msix_handle);
        pci_msi_disable(device);
        KTEST_ASSERT(!device->msix_enabled);
        KTEST_ASSERT(!irq_get_msi_affinity((uint8_t)msix_vector, &mask));
        KTEST_ASSERT(irq_unregister((uint8_t)msix_vector, m51_irq_handler));
        KTEST_ASSERT(irq_free_vector((uint8_t)msix_vector));
    } else {
        pr_info("m51: msix unavailable device=%02x:%02x.%u",
                device->address.bus, device->address.slot,
                device->address.function);
    }

    m51_e1000_mmio = NULL;
}

void m51_test_acpi_bridge_prt(void)
{
    struct m51_aml builder;
    struct pci_device *e1000 = m51_find_e1000();
    struct acpi_pci_route_info info;
    struct pci_legacy_route route;
    uint8_t pin;

    KTEST_ASSERT(e1000 != NULL);
    KTEST_ASSERT(e1000->parent_bridge != NULL);
    KTEST_ASSERT(e1000->irq_pin >= 1u && e1000->irq_pin <= 4u);
    pin = (uint8_t)(e1000->irq_pin - 1u);
    pr_info("m51: live prt entries=%u bridge=%u root=%u device=%02x:%02x.%u pin=%c",
            (unsigned int)acpi_pci_route_count(),
            (unsigned int)acpi_pci_bridge_route_count(),
            (unsigned int)(acpi_pci_route_count() -
                           acpi_pci_bridge_route_count()),
            e1000->address.bus, e1000->address.slot,
            e1000->address.function, (char)('A' + pin));
    acpi_pci_report_routes();

    m51_build_bridge_fixture(&builder);
    KTEST_ASSERT(builder.length < sizeof(builder.data));
    KTEST_ASSERT(acpi_pci_load_test_aml(builder.data, builder.length));
    KTEST_ASSERT(acpi_pci_bridge_route_count() == 4u);
    KTEST_ASSERT(acpi_pci_route_count() == 4u);
    KTEST_ASSERT(acpi_pci_route_lookup_bus(1u, 1u, 0u, pin, &info));
    KTEST_ASSERT(info.gsi == 33u);
    KTEST_ASSERT(info.active_low);
    KTEST_ASSERT(info.level_triggered);
    KTEST_ASSERT(info.source == ACPI_PCI_ROUTE_BRIDGE);
    KTEST_ASSERT(memcmp(info.source_name, "LNK1", 4u) == 0);
    KTEST_ASSERT(memcmp(info.bridge, "PBRG", 4u) == 0);

    KTEST_ASSERT(pci_legacy_route_info(e1000, &route));
    KTEST_ASSERT(route.source == ACPI_PCI_ROUTE_BRIDGE);
    KTEST_ASSERT(route.bus == e1000->address.bus);
    KTEST_ASSERT(route.slot == e1000->address.slot);
    KTEST_ASSERT(route.function == e1000->address.function);
    KTEST_ASSERT(route.pin == pin);
    KTEST_ASSERT(route.gsi == 33u);
    KTEST_ASSERT(route.active_low);
    KTEST_ASSERT(route.level_triggered);
    pr_info("m51: bridge prt device=%02x:%02x.%u pin=%c gsi=%u link=LNK1 bridge=PBRG source=bridge",
            e1000->address.bus, e1000->address.slot,
            e1000->address.function, (char)('A' + pin),
            (unsigned int)route.gsi);
    acpi_pci_report_routes();
    acpi_pci_restore_live();
    KTEST_ASSERT(acpi_pci_route_count() >= 32u);
    pr_info("m51: live prt restored entries=%u bridge=%u",
            (unsigned int)acpi_pci_route_count(),
            (unsigned int)acpi_pci_bridge_route_count());
}

void m51_test_acpi_prt_fallback(void)
{
    struct m51_aml builder;
    struct pci_device *e1000 = m51_find_e1000();
    struct acpi_pci_route_info info;
    struct pci_legacy_route route;
    uint8_t pin;
    uint8_t parent_pin;

    KTEST_ASSERT(e1000 != NULL);
    KTEST_ASSERT(e1000->parent_bridge != NULL);
    KTEST_ASSERT(e1000->irq_pin >= 1u && e1000->irq_pin <= 4u);
    pin = (uint8_t)(e1000->irq_pin - 1u);
    parent_pin = (uint8_t)((pin + e1000->address.slot) % 4u);

    m51_build_root_fixture(&builder);
    KTEST_ASSERT(acpi_pci_load_test_aml(builder.data, builder.length));
    KTEST_ASSERT(acpi_pci_bridge_route_count() == 0u);
    KTEST_ASSERT(acpi_pci_route_count() == 4u);
    KTEST_ASSERT(acpi_pci_route_lookup_root(
        e1000->parent_bridge->address.slot, 0u, parent_pin, &info));
    KTEST_ASSERT(info.gsi == 21u);
    KTEST_ASSERT(info.source == ACPI_PCI_ROUTE_ROOT);
    KTEST_ASSERT(memcmp(info.source_name, "LNK2", 4u) == 0);
    KTEST_ASSERT(pci_legacy_route_info(e1000, &route));
    KTEST_ASSERT(route.source == ACPI_PCI_ROUTE_ROOT);
    KTEST_ASSERT(route.gsi == 21u);
    KTEST_ASSERT(route.bus == 0u);
    KTEST_ASSERT(route.slot == e1000->parent_bridge->address.slot);
    KTEST_ASSERT(route.pin == parent_pin);
    pr_info("m51: prt fallback root device=%02x:%02x.%u pin=%c bridge_pin=%c gsi=%u source=root",
            e1000->address.bus, e1000->address.slot,
            e1000->address.function, (char)('A' + pin),
            (char)('A' + parent_pin), (unsigned int)route.gsi);

    m51_build_swizzle_fixture(&builder);
    KTEST_ASSERT(acpi_pci_load_test_aml(builder.data, builder.length));
    KTEST_ASSERT(acpi_pci_route_count() == 1u);
    KTEST_ASSERT(!acpi_pci_route_lookup_root(
        e1000->parent_bridge->address.slot, 0u, parent_pin, &info));
    KTEST_ASSERT(pci_legacy_route_info(e1000, &route));
    KTEST_ASSERT(route.source == ACPI_PCI_ROUTE_SWIZZLE);
    KTEST_ASSERT(route.bus == 0u);
    KTEST_ASSERT(route.slot == e1000->parent_bridge->address.slot);
    KTEST_ASSERT(route.pin == parent_pin);
    KTEST_ASSERT(route.gsi == acpi_pci_swizzle_gsi(route.pin, route.slot,
                                                   e1000->irq_line));
    KTEST_ASSERT(!route.active_low);
    KTEST_ASSERT(route.level_triggered);
    pr_info("m51: prt fallback swizzle device=%02x:%02x.%u pin=%c gsi=%u irq_line=0x%x source=swizzle",
            e1000->address.bus, e1000->address.slot,
            e1000->address.function, (char)('A' + pin),
            (unsigned int)route.gsi, (unsigned int)e1000->irq_line);
    acpi_pci_report_routes();
    acpi_pci_restore_live();
    KTEST_ASSERT(acpi_pci_route_count() >= 32u);
    KTEST_ASSERT(pci_legacy_route_info(e1000, &route));
    KTEST_ASSERT(route.gsi == 21u);
    KTEST_ASSERT(route.source == ACPI_PCI_ROUTE_ROOT ||
                 route.source == ACPI_PCI_ROUTE_BRIDGE);
    pr_info("m51: live fallback restored entries=%u bridge=%u source=%u gsi=%u",
            (unsigned int)acpi_pci_route_count(),
            (unsigned int)acpi_pci_bridge_route_count(),
            (unsigned int)route.source, (unsigned int)route.gsi);
}

void m51_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M51_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M51_MAX == 85u);
    KTEST_ASSERT(UAPI_SYSCALL_M50_MAX == 85u);
    KTEST_ASSERT(UAPI_SYSCALL_M49_MAX == 85u);
    KTEST_ASSERT(UAPI_SYSCALL_M48_MAX == 82u);
    KTEST_ASSERT(UAPI_SYSCALL_M47_MAX == 77u);
    KTEST_ASSERT(UAPI_SYSCALL_M46_MAX == 76u);
    KTEST_ASSERT(UAPI_SYSCALL_M45_MAX == 76u);
    KTEST_ASSERT(UAPI_SYSCALL_M44_MAX == 75u);
    KTEST_ASSERT(UAPI_SYSCALL_M41_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M24_MAX == 71u);
    KTEST_ASSERT(UAPI_SYS_MOUNT == 27u);
    KTEST_ASSERT(UAPI_SYS_UMOUNT == 28u);
    KTEST_ASSERT(UAPI_SYS_SET_TID_ADDRESS == 85u);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_count() == 85u);
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_SET_TID_ADDRESS));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(syscall_handler_address(UAPI_SYS_SET_TID_ADDRESS) != 0u);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SET_TID_ADDRESS),
                        "set_tid_address") == 0);
    pr_info("m51: syscall table count=%u abi=%u affinity_no_syscall=1",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX);
}
