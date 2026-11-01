#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/apic.h>
#include <kernel/boot.h>
#include <kernel/compiler.h>
#include <kernel/cpu.h>
#include <kernel/dma.h>
#include <kernel/iommu.h>
#include <kernel/io.h>
#include <kernel/irq.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m10_tests.h>
#include <kernel/pci.h>
#include <kernel/string.h>

#define M10_E1000_VENDOR 0x8086u
#define M10_E1000_DEVICE 0x100Eu
#define M10_E1000E_DEVICE 0x10D3u

#define M10_E1000_CTRL  0x0000u
#define M10_E1000_ICR   0x00C0u
#define M10_E1000_ICS   0x00C8u
#define M10_E1000_IMS   0x00D0u
#define M10_E1000_TCTL  0x0400u
#define M10_E1000_TDBAL 0x3800u
#define M10_E1000_TDBAH 0x3804u
#define M10_E1000_TDLEN 0x3808u
#define M10_E1000_TDH   0x3810u
#define M10_E1000_TDT   0x3818u

#define M10_E1000_CTRL_RST 0x04000000u
#define M10_E1000_TCTL_EN  0x00000002u
#define M10_E1000_TCTL_PSP 0x00000008u
#define M10_E1000_TCTL_CT  0x00000010u
#define M10_E1000_TXD_CMD_EOP  0x01u
#define M10_E1000_TXD_CMD_IFCS 0x02u
#define M10_E1000_TXD_CMD_RS   0x08u
#define M10_E1000_TXD_STAT_DD  0x01u

#define M10_DMA_IOVA_DESC 0x20000000ull
#define M10_DMA_IOVA_BUF  0x20001000ull
#define M10_FAULT_IOVA    0x30000000ull
#define M10_DMA_LENGTH    64u

struct m10_tx_descriptor {
    uint64_t buffer;
    uint16_t length;
    uint8_t checksum_offset;
    uint8_t command;
    uint8_t status;
    uint8_t checksum_start;
    uint16_t special;
} KERNEL_PACKED;

static volatile uint32_t m10_ir_count;
static volatile uint32_t *m10_ir_mmio;

static uint64_t m10_tsc_hz(void)
{
    uint64_t frequency = boot_tsc_frequency();

    return frequency != 0 ? frequency : 1000000000ull;
}

static uint64_t m10_deadline_ms(uint32_t milliseconds)
{
    return cpu_read_tsc() + (m10_tsc_hz() / 1000u) * milliseconds;
}

static bool m10_before(uint64_t deadline)
{
    return cpu_read_tsc() < deadline;
}

static void m10_delay_ms(uint32_t milliseconds)
{
    uint64_t deadline = m10_deadline_ms(milliseconds);

    while (m10_before(deadline)) {
        cpu_relax();
    }
}

static uint32_t m10_read(volatile uint32_t *mmio, uint32_t offset)
{
    return mmio[offset / sizeof(uint32_t)];
}

static void m10_write(volatile uint32_t *mmio, uint32_t offset, uint32_t value)
{
    mmio[offset / sizeof(uint32_t)] = value;
    __asm__ volatile("mfence" : : : "memory");
}

static struct pci_device *m10_find_e1000e(void)
{
    for (uint32_t i = 0; i < pci_count(); i++) {
        struct pci_device *device = pci_get(i);

        if (device != NULL && device->vendor_id == M10_E1000_VENDOR &&
            device->device_id == M10_E1000E_DEVICE) {
            return device;
        }
    }
    return NULL;
}

static struct pci_device *m10_find_hotplug_port(void)
{
    for (uint32_t i = 0; i < pci_count(); i++) {
        struct pci_device *device = pci_get(i);

        if (device != NULL && pci_hotplug_supported(device) &&
            device->bridge.present &&
            device->bridge.secondary_bus != 0) {
            return device;
        }
    }
    return NULL;
}

static struct pci_device *m10_find_hot_child(struct pci_device *port)
{
    for (uint32_t i = 0; i < pci_count(); i++) {
        struct pci_device *device = pci_get(i);

        if (device != NULL && device->parent_bridge == port &&
            device->vendor_id == M10_E1000_VENDOR &&
            device->device_id == M10_E1000_DEVICE) {
            return device;
        }
    }
    return NULL;
}

static uint32_t m10_hot_child_count(struct pci_device *port)
{
    uint32_t count = 0;

    for (uint32_t i = 0; i < pci_count(); i++) {
        struct pci_device *device = pci_get(i);

        if (device != NULL && device->parent_bridge == port) {
            count++;
        }
    }
    return count;
}

static uint16_t m10_slot_status(const struct pci_device *port)
{
    return pci_config_read16(
        port, (uint16_t)(port->pcie.capability + 0x1Au));
}

static volatile uint32_t *m10_map_mmio(struct pci_device *device,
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

static void m10_e1000_reset(volatile uint32_t *mmio)
{
    uint64_t deadline;

    m10_write(mmio, M10_E1000_CTRL, M10_E1000_CTRL_RST);
    deadline = m10_deadline_ms(200);
    while ((m10_read(mmio, M10_E1000_CTRL) & M10_E1000_CTRL_RST) != 0 &&
           m10_before(deadline)) {
        cpu_relax();
    }
    m10_write(mmio, M10_E1000_IMS, 0);
    (void)m10_read(mmio, M10_E1000_ICR);
}

static void m10_fill_tx_descriptor(volatile struct m10_tx_descriptor *descriptor,
                                   uint64_t buffer, uint16_t length)
{
    descriptor->buffer = buffer;
    descriptor->length = length;
    descriptor->checksum_offset = 0;
    descriptor->command = M10_E1000_TXD_CMD_EOP |
                          M10_E1000_TXD_CMD_IFCS |
                          M10_E1000_TXD_CMD_RS;
    descriptor->status = 0;
    descriptor->checksum_start = 0;
    descriptor->special = 0;
    __asm__ volatile("mfence" : : : "memory");
}

static void m10_aer_clear_all(void)
{
    for (uint32_t i = 0; i < pci_count(); i++) {
        struct pci_device *device = pci_get(i);

        if (device != NULL && pci_aer_supported(device)) {
            pci_aer_clear(device);
        }
    }
}

static void m10_ir_handler(uint64_t vector, struct exception_frame *frame)
{
    (void)vector;
    (void)frame;

    if (m10_ir_mmio != NULL) {
        (void)m10_read(m10_ir_mmio, M10_E1000_ICR);
    }
    m10_ir_count++;
}

void m10_test_iommu_dmar(void)
{
    KTEST_ASSERT(iommu_available());
    KTEST_ASSERT(iommu_enabled());
    KTEST_ASSERT(iommu_dmar_base() != 0);
    KTEST_ASSERT((iommu_dmar_base() & 0xFFFu) == 0);
    KTEST_ASSERT(iommu_dmar_version() != 0);
    KTEST_ASSERT(iommu_drhd_count() >= 1);
    KTEST_ASSERT((iommu_extended_capabilities() & (1ull << 1)) != 0);
    KTEST_ASSERT((iommu_extended_capabilities() & (1ull << 3)) != 0);
    KTEST_ASSERT(iommu_ir_enabled());
    KTEST_ASSERT(iommu_identity_domain() != NULL);
    KTEST_ASSERT(iommu_identity_domain()->used);
    KTEST_ASSERT(iommu_identity_domain()->id == IOMMU_IDENTITY_DOMAIN);
    KTEST_ASSERT(iommu_identity_domain()->pml4_physical != 0);

    pr_info("m10: iommu dmar base=0x%llx version=0x%x drhd=%u cap=0x%llx ecap=0x%llx ir=%u",
            (unsigned long long)iommu_dmar_base(),
            (unsigned int)iommu_dmar_version(),
            (unsigned int)iommu_drhd_count(),
            (unsigned long long)iommu_capabilities(),
            (unsigned long long)iommu_extended_capabilities(),
            iommu_ir_enabled() ? 1u : 0u);
}

void m10_test_iommu_dma(void)
{
    struct pci_device *device = m10_find_e1000e();
    struct iommu_domain *domain;
    volatile uint32_t *mmio;
    uint64_t mmio_size = 0;
    void *descriptor_memory;
    void *buffer_memory;
    uint64_t descriptor_physical = 0;
    uint64_t buffer_physical = 0;
    volatile struct m10_tx_descriptor *descriptor;
    uint64_t deadline;
    uint32_t head;
    uint16_t domain_id;
    bool completed = false;

    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(iommu_enabled());
    KTEST_ASSERT(device->iommu_domain == iommu_identity_domain());
    mmio = m10_map_mmio(device, &mmio_size);
    KTEST_ASSERT(mmio != NULL);
    KTEST_ASSERT(mmio_size >= 0x4000u);
    KTEST_ASSERT(pci_enable_device(device));

    descriptor_memory = dma_alloc_coherent(4096, &descriptor_physical);
    buffer_memory = dma_alloc_coherent(4096, &buffer_physical);
    KTEST_ASSERT(descriptor_memory != NULL);
    KTEST_ASSERT(buffer_memory != NULL);
    KTEST_ASSERT(descriptor_physical != 0);
    KTEST_ASSERT(buffer_physical != 0);
    KTEST_ASSERT(descriptor_physical != M10_DMA_IOVA_DESC);
    memset(buffer_memory, 0x5A, M10_DMA_LENGTH);

    m10_e1000_reset(mmio);
    KTEST_ASSERT(pci_enable_device(device));

    domain = iommu_domain_create();
    KTEST_ASSERT(domain != NULL);
    KTEST_ASSERT(domain->used);
    KTEST_ASSERT(domain->id != IOMMU_IDENTITY_DOMAIN);
    domain_id = domain->id;
    KTEST_ASSERT(iommu_domain_map(domain, M10_DMA_IOVA_DESC,
                                  descriptor_physical, 4096, true));
    KTEST_ASSERT(iommu_domain_map(domain, M10_DMA_IOVA_BUF,
                                  buffer_physical, 4096, true));
    KTEST_ASSERT(domain->mapped_pages == 2);
    KTEST_ASSERT(iommu_attach(device, domain));
    KTEST_ASSERT(device->iommu_domain == domain);

    descriptor = descriptor_memory;
    m10_fill_tx_descriptor(descriptor, M10_DMA_IOVA_BUF, M10_DMA_LENGTH);
    m10_write(mmio, M10_E1000_TCTL, 0);
    m10_write(mmio, M10_E1000_TDBAL, (uint32_t)M10_DMA_IOVA_DESC);
    m10_write(mmio, M10_E1000_TDBAH, (uint32_t)(M10_DMA_IOVA_DESC >> 32));
    m10_write(mmio, M10_E1000_TDLEN, 4096);
    m10_write(mmio, M10_E1000_TDH, 0);
    m10_write(mmio, M10_E1000_TDT, 0);
    m10_write(mmio, M10_E1000_TCTL, M10_E1000_TCTL_EN |
                                   M10_E1000_TCTL_PSP |
                                   M10_E1000_TCTL_CT);
    m10_write(mmio, M10_E1000_TDT, 1);

    deadline = m10_deadline_ms(500);
    while (m10_before(deadline)) {
        if ((descriptor->status & M10_E1000_TXD_STAT_DD) != 0) {
            completed = true;
            break;
        }
        cpu_relax();
    }
    head = m10_read(mmio, M10_E1000_TDH);

    KTEST_ASSERT(completed);
    KTEST_ASSERT(head == 1u);
    KTEST_ASSERT(!iommu_fault_pending());

    m10_write(mmio, M10_E1000_TCTL, 0);
    m10_e1000_reset(mmio);
    KTEST_ASSERT(iommu_detach(device));
    KTEST_ASSERT(device->iommu_domain == iommu_identity_domain());
    iommu_domain_destroy(domain);
    KTEST_ASSERT(dma_free_coherent(descriptor_memory, 4096));
    KTEST_ASSERT(dma_free_coherent(buffer_memory, 4096));

    pr_info("m10: iommu dma domain=%u iova=0x%llx physical=0x%llx head=%u faults=%u",
            (unsigned int)domain_id, (unsigned long long)M10_DMA_IOVA_DESC,
            (unsigned long long)descriptor_physical, (unsigned int)head,
            (unsigned int)iommu_fault_count());
}

void m10_test_iommu_fault(void)
{
    struct pci_device *device = m10_find_e1000e();
    struct iommu_domain *domain;
    volatile uint32_t *mmio;
    uint64_t mmio_size = 0;
    uint64_t deadline;
    uint32_t baseline;
    bool faulted = false;

    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(iommu_enabled());
    mmio = m10_map_mmio(device, &mmio_size);
    KTEST_ASSERT(mmio != NULL);
    KTEST_ASSERT(pci_enable_device(device));
    m10_e1000_reset(mmio);
    KTEST_ASSERT(pci_enable_device(device));
    iommu_clear_faults();
    baseline = iommu_fault_count();

    domain = iommu_domain_create();
    KTEST_ASSERT(domain != NULL);
    KTEST_ASSERT(domain->mapped_pages == 0);
    KTEST_ASSERT(iommu_attach(device, domain));
    KTEST_ASSERT(device->iommu_domain == domain);

    m10_write(mmio, M10_E1000_TCTL, 0);
    m10_write(mmio, M10_E1000_TDBAL, (uint32_t)M10_FAULT_IOVA);
    m10_write(mmio, M10_E1000_TDBAH, (uint32_t)(M10_FAULT_IOVA >> 32));
    m10_write(mmio, M10_E1000_TDLEN, 4096);
    m10_write(mmio, M10_E1000_TDH, 0);
    m10_write(mmio, M10_E1000_TDT, 0);
    m10_write(mmio, M10_E1000_TCTL, M10_E1000_TCTL_EN |
                                   M10_E1000_TCTL_PSP |
                                   M10_E1000_TCTL_CT);
    m10_write(mmio, M10_E1000_TDT, 1);

    deadline = m10_deadline_ms(1000);
    while (m10_before(deadline)) {
        if (iommu_poll_fault()) {
            faulted = true;
            break;
        }
        cpu_relax();
    }

    KTEST_ASSERT(faulted);
    KTEST_ASSERT(iommu_fault_count() == baseline + 1u);
    KTEST_ASSERT(!iommu_fault_pending());

    m10_write(mmio, M10_E1000_TCTL, 0);
    m10_e1000_reset(mmio);
    KTEST_ASSERT(iommu_detach(device));
    KTEST_ASSERT(device->iommu_domain == iommu_identity_domain());
    iommu_domain_destroy(domain);

    pr_info("m10: iommu fault iova=0x%llx count=%u baseline=%u",
            (unsigned long long)M10_FAULT_IOVA,
            (unsigned int)iommu_fault_count(), (unsigned int)baseline);
}

void m10_test_iommu_ir(void)
{
    struct pci_device *device = m10_find_e1000e();
    volatile uint32_t *mmio;
    uint64_t mmio_size = 0;
    uint32_t baseline;
    uint32_t address;
    uint32_t high;
    uint32_t data;
    uint64_t deadline;
    int vector;
    int handle;
    bool delivered;

    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(device->pcie.present);
    KTEST_ASSERT(device->msi.present);
    KTEST_ASSERT(device->msi.is_64bit);
    KTEST_ASSERT(iommu_ir_enabled());
    KTEST_ASSERT(!device->msi_enabled);
    mmio = m10_map_mmio(device, &mmio_size);
    KTEST_ASSERT(mmio != NULL);
    KTEST_ASSERT(pci_enable_device(device));
    m10_e1000_reset(mmio);

    baseline = iommu_ir_count();
    vector = irq_alloc_vector();
    KTEST_ASSERT(vector >= (int)IRQ_ALLOC_FIRST);
    KTEST_ASSERT(vector <= (int)IRQ_ALLOC_LAST);
    KTEST_ASSERT(irq_register((uint8_t)vector, m10_ir_handler));
    KTEST_ASSERT(pci_msi_enable(device, (uint8_t)vector, apic_local_id()));
    KTEST_ASSERT(device->msi_enabled);
    KTEST_ASSERT(device->irte_handle >= 0);
    handle = device->irte_handle;
    KTEST_ASSERT(iommu_ir_count() == baseline + 1u);

    address = pci_config_read32(
        device, (uint16_t)(device->msi.capability + 4u));
    high = pci_config_read32(
        device, (uint16_t)(device->msi.capability + 8u));
    data = pci_config_read32(
        device, (uint16_t)(device->msi.capability + 12u));
    KTEST_ASSERT(address == (0xFEE00000u |
                             ((uint32_t)device->irte_handle << 5) |
                             (1u << 4)));
    KTEST_ASSERT(high == 0);
    KTEST_ASSERT(data == 0);

    m10_ir_mmio = mmio;
    m10_ir_count = 0;
    (void)m10_read(mmio, M10_E1000_ICR);
    m10_write(mmio, M10_E1000_IMS, 1);
    interrupts_enable();
    m10_write(mmio, M10_E1000_ICS, 1);
    deadline = m10_deadline_ms(500);
    while (m10_ir_count == 0 && m10_before(deadline)) {
        cpu_relax();
    }
    interrupts_disable();
    delivered = m10_ir_count > 0;
    m10_write(mmio, M10_E1000_IMS, 0);
    (void)m10_read(mmio, M10_E1000_ICR);
    m10_ir_mmio = NULL;

    KTEST_ASSERT(delivered);
    pci_msi_disable(device);
    KTEST_ASSERT(!device->msi_enabled);
    KTEST_ASSERT(device->irte_handle == -1);
    KTEST_ASSERT(iommu_ir_count() == baseline);
    KTEST_ASSERT(irq_unregister((uint8_t)vector, m10_ir_handler));
    KTEST_ASSERT(irq_free_vector((uint8_t)vector));

    pr_info("m10: iommu ir vector=%u handle=%d count=%u address=0x%x",
            (unsigned int)vector, handle, (unsigned int)m10_ir_count,
            (unsigned int)address);
}

void m10_test_pci_hotplug(void)
{
    struct pci_device *port = m10_find_hotplug_port();
    struct pci_device *child;
    uint32_t events = PCI_HOTPLUG_EVENT_NONE;
    uint64_t deadline;

    KTEST_ASSERT(port != NULL);
    KTEST_ASSERT(port->bridge.present);
    KTEST_ASSERT(port->bridge.secondary_bus != 0);
    KTEST_ASSERT((port->pcie.slot_capability & PCIE_SLOT_CAP_HPC) != 0);
    child = m10_find_hot_child(port);
    KTEST_ASSERT(child != NULL);
    KTEST_ASSERT(child->vendor_id == M10_E1000_VENDOR);
    KTEST_ASSERT(child->device_id == M10_E1000_DEVICE);
    KTEST_ASSERT(m10_hot_child_count(port) == 1u);
    KTEST_ASSERT((m10_slot_status(port) & PCIE_SLOT_STATUS_PDS) != 0);

    (void)pci_hotplug_poll();
    pr_info("m10: hotplug remove request port=%02x:%02x.%u bus=%u child=%02x:%02x.%u",
            port->address.bus, port->address.slot, port->address.function,
            port->bridge.secondary_bus, child->address.bus,
            child->address.slot, child->address.function);

    deadline = m10_deadline_ms(5000);
    while (m10_before(deadline)) {
        events = pci_hotplug_poll();
        if ((events & PCI_HOTPLUG_EVENT_REMOVED) != 0) {
            break;
        }
        cpu_relax();
    }

    KTEST_ASSERT((events & PCI_HOTPLUG_EVENT_REMOVED) != 0);
    KTEST_ASSERT(m10_hot_child_count(port) == 0u);
    KTEST_ASSERT(m10_find_hot_child(port) == NULL);
    KTEST_ASSERT((m10_slot_status(port) & PCIE_SLOT_STATUS_PDS) == 0);

    pr_info("m10: hotplug removed port=%02x:%02x.%u bus=%u devices=%u",
            port->address.bus, port->address.slot, port->address.function,
            port->bridge.secondary_bus, (unsigned int)pci_count());
}

void m10_test_pci_hotplug_add(void)
{
    struct pci_device *port = m10_find_hotplug_port();
    struct pci_device *child;
    uint32_t events = PCI_HOTPLUG_EVENT_NONE;
    uint64_t deadline;

    KTEST_ASSERT(port != NULL);
    KTEST_ASSERT(m10_hot_child_count(port) == 0u);

    (void)pci_hotplug_poll();
    pr_info("m10: hotplug add waiting port=%02x:%02x.%u bus=%u",
            port->address.bus, port->address.slot, port->address.function,
            port->bridge.secondary_bus);

    deadline = m10_deadline_ms(5000);
    while (m10_before(deadline)) {
        events = pci_hotplug_poll();
        if ((events & PCI_HOTPLUG_EVENT_ADDED) != 0) {
            break;
        }
        cpu_relax();
    }

    KTEST_ASSERT((events & PCI_HOTPLUG_EVENT_ADDED) != 0);
    KTEST_ASSERT(m10_hot_child_count(port) == 1u);
    child = m10_find_hot_child(port);
    KTEST_ASSERT(child != NULL);
    KTEST_ASSERT(child->vendor_id == M10_E1000_VENDOR);
    KTEST_ASSERT(child->device_id == M10_E1000_DEVICE);
    KTEST_ASSERT(pci_config_read32(child, 0x00u) ==
                 (((uint32_t)M10_E1000_DEVICE << 16) | M10_E1000_VENDOR));
    KTEST_ASSERT(child->bars[0].present);
    KTEST_ASSERT(!child->bars[0].is_io);
    KTEST_ASSERT(child->bars[0].address != 0);
    KTEST_ASSERT((m10_slot_status(port) & PCIE_SLOT_STATUS_PDS) != 0);

    pr_info("m10: hotplug added port=%02x:%02x.%u child=%02x:%02x.%u bar0=0x%llx devices=%u",
            port->address.bus, port->address.slot, port->address.function,
            child->address.bus, child->address.slot,
            child->address.function,
            (unsigned long long)child->bars[0].address,
            (unsigned int)pci_count());
}

void m10_test_pci_aer(void)
{
    struct pci_device *port = m10_find_hotplug_port();
    uint32_t correctable = 0;
    uint32_t uncorrectable = 0;
    uint64_t deadline;
    bool correctable_seen = false;
    bool uncorrectable_seen = false;

    KTEST_ASSERT(port != NULL);
    KTEST_ASSERT(port->pcie.present);
    KTEST_ASSERT(pci_aer_supported(port));
    KTEST_ASSERT(port->aer.capability != 0);
    m10_aer_clear_all();
    KTEST_ASSERT(pci_aer_status(port, &correctable, &uncorrectable));
    KTEST_ASSERT(correctable == 0);
    KTEST_ASSERT(uncorrectable == 0);

    pr_info("m10: aer correctable request port=%02x:%02x.%u cap=0x%x",
            port->address.bus, port->address.slot, port->address.function,
            (unsigned int)port->aer.capability);
    deadline = m10_deadline_ms(3000);
    while (m10_before(deadline)) {
        (void)pci_aer_status(port, &correctable, &uncorrectable);
        if ((correctable & 0x1u) != 0) {
            correctable_seen = true;
            break;
        }
        cpu_relax();
    }
    KTEST_ASSERT(correctable_seen);
    KTEST_ASSERT((pci_aer_poll() & PCI_AER_EVENT_CORRECTABLE) != 0);
    pci_aer_clear(port);
    KTEST_ASSERT(pci_aer_status(port, &correctable, &uncorrectable));
    KTEST_ASSERT(correctable == 0);

    pr_info("m10: aer uncorrectable request port=%02x:%02x.%u severity=0x%x",
            port->address.bus, port->address.slot, port->address.function,
            (unsigned int)port->aer.uncorrectable_severity);
    deadline = m10_deadline_ms(3000);
    while (m10_before(deadline)) {
        (void)pci_aer_status(port, &correctable, &uncorrectable);
        if ((uncorrectable & 0x10000u) != 0) {
            uncorrectable_seen = true;
            break;
        }
        cpu_relax();
    }
    KTEST_ASSERT(uncorrectable_seen);
    KTEST_ASSERT((port->aer.uncorrectable_severity & 0x10000u) == 0);
    KTEST_ASSERT((pci_aer_poll() & PCI_AER_EVENT_UNCORRECTABLE) != 0);

    pr_info("m10: aer status cor=0x%x uncor=0x%x severity=0x%x",
            (unsigned int)correctable, (unsigned int)uncorrectable,
            (unsigned int)port->aer.uncorrectable_severity);
}

void m10_test_pci_aer_recover(void)
{
    struct pci_device *port = m10_find_hotplug_port();
    struct pci_device *child;
    uint32_t correctable = 0;
    uint32_t uncorrectable = 0;
    uint32_t children;
    uint64_t deadline;
    bool injected = false;

    KTEST_ASSERT(port != NULL);
    KTEST_ASSERT(pci_aer_supported(port));
    child = m10_find_hot_child(port);
    KTEST_ASSERT(child != NULL);
    children = m10_hot_child_count(port);

    (void)pci_aer_status(port, &correctable, &uncorrectable);
    if (uncorrectable == 0) {
        pr_info("m10: aer uncorrectable request port=%02x:%02x.%u",
                port->address.bus, port->address.slot,
                port->address.function);
        deadline = m10_deadline_ms(3000);
        while (m10_before(deadline)) {
            (void)pci_aer_status(port, &correctable, &uncorrectable);
            if ((uncorrectable & 0x10000u) != 0) {
                injected = true;
                break;
            }
            cpu_relax();
        }
        KTEST_ASSERT(injected);
    }

    KTEST_ASSERT(uncorrectable != 0);
    KTEST_ASSERT(pci_aer_recover(port));
    KTEST_ASSERT(pci_aer_status(port, &correctable, &uncorrectable));
    KTEST_ASSERT(correctable == 0);
    KTEST_ASSERT(uncorrectable == 0);
    KTEST_ASSERT((pci_aer_poll() & PCI_AER_EVENT_UNCORRECTABLE) == 0);
    KTEST_ASSERT(m10_hot_child_count(port) == children);
    child = m10_find_hot_child(port);
    KTEST_ASSERT(child != NULL);
    KTEST_ASSERT(pci_config_read32(child, 0x00u) ==
                 (((uint32_t)M10_E1000_DEVICE << 16) | M10_E1000_VENDOR));
    KTEST_ASSERT(child->bars[0].present);
    KTEST_ASSERT(child->bars[0].address != 0);

    m10_delay_ms(2);
    pr_info("m10: aer recovered port=%02x:%02x.%u child=%02x:%02x.%u bar0=0x%llx devices=%u",
            port->address.bus, port->address.slot, port->address.function,
            child->address.bus, child->address.slot,
            child->address.function,
            (unsigned long long)child->bars[0].address,
            (unsigned int)pci_count());
}
