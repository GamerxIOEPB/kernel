#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/acpi.h>
#include <kernel/compiler.h>
#include <kernel/io.h>
#include <kernel/log.h>
#include <kernel/paging.h>
#include <kernel/pci.h>
#include <kernel/string.h>

#define PCI_CONFIG_ADDRESS_PORT 0xCF8u
#define PCI_CONFIG_DATA_PORT    0xCFCu
#define PCI_ECAM_LIMIT          0x100000000ull
#define PCI_MMIO_PAGE_MASK      0xFFFull

struct acpi_mcfg_entry {
    uint64_t base_address;
    uint16_t segment_group;
    uint8_t start_bus;
    uint8_t end_bus;
    uint32_t reserved;
} KERNEL_PACKED;

_Static_assert(sizeof(struct acpi_mcfg_entry) == 16,
               "MCFG entry layout is wrong");

static struct pci_device devices[PCI_MAX_DEVICES];
static const struct pci_driver *drivers[PCI_MAX_DRIVERS];
static uint32_t device_count;
static uint32_t driver_count;
static bool pci_initialized;
static bool ecam_available;
static uint64_t ecam_base;
static uint8_t ecam_start_bus;
static uint8_t ecam_end_bus;
static uint64_t mmio_window_next = PCI_MMIO_WINDOW_BASE;

static void memory_barrier(void)
{
    __asm__ volatile("mfence" : : : "memory");
}

static bool pci_address_in_ecam(uint8_t bus)
{
    return ecam_available && bus >= ecam_start_bus && bus <= ecam_end_bus;
}

static uint32_t pci_legacy_address(const struct pci_address *address,
                                   uint16_t offset)
{
    return 0x80000000u | ((uint32_t)address->bus << 16) |
           ((uint32_t)address->slot << 11) |
           ((uint32_t)address->function << 8) | (offset & 0xFCu);
}

static uint64_t pci_ecam_address(const struct pci_address *address,
                                 uint16_t offset)
{
    return ecam_base + ((uint64_t)address->bus << 20) +
           ((uint64_t)address->slot << 15) +
           ((uint64_t)address->function << 12) + offset;
}

static uint32_t pci_read32_raw(const struct pci_address *address,
                               uint16_t offset, bool use_ecam)
{
    if (address == NULL || offset >= PCI_CONFIG_SPACE_SIZE) {
        return 0xFFFFFFFFu;
    }
    if (use_ecam && pci_address_in_ecam(address->bus)) {
        volatile uint32_t *reg =
            (volatile uint32_t *)paging_phys_to_virt(
                pci_ecam_address(address, offset));
        return *reg;
    }

    outl(PCI_CONFIG_ADDRESS_PORT, pci_legacy_address(address, offset));
    return inl(PCI_CONFIG_DATA_PORT + (offset & 0x3u));
}

static void pci_write32_raw(const struct pci_address *address, uint16_t offset,
                            uint32_t value, bool use_ecam)
{
    if (address == NULL || offset >= PCI_CONFIG_SPACE_SIZE) {
        return;
    }
    if (use_ecam && pci_address_in_ecam(address->bus)) {
        volatile uint32_t *reg =
            (volatile uint32_t *)paging_phys_to_virt(
                pci_ecam_address(address, offset));
        *reg = value;
        memory_barrier();
        return;
    }

    outl(PCI_CONFIG_ADDRESS_PORT, pci_legacy_address(address, offset));
    outl(PCI_CONFIG_DATA_PORT + (offset & 0x3u), value);
}

static uint8_t pci_read8_raw(const struct pci_address *address,
                             uint16_t offset, bool use_ecam)
{
    uint32_t value = pci_read32_raw(address, offset & ~0x3u, use_ecam);
    return (uint8_t)(value >> ((offset & 0x3u) * 8u));
}

static uint16_t pci_read16_raw(const struct pci_address *address,
                               uint16_t offset, bool use_ecam)
{
    uint32_t value = pci_read32_raw(address, offset & ~0x3u, use_ecam);
    return (uint16_t)(value >> ((offset & 0x2u) * 8u));
}

static void pci_write8_raw(const struct pci_address *address, uint16_t offset,
                           uint8_t value, bool use_ecam)
{
    uint32_t old = pci_read32_raw(address, offset & ~0x3u, use_ecam);
    uint32_t shift = (offset & 0x3u) * 8u;
    uint32_t updated = (old & ~(0xFFu << shift)) | ((uint32_t)value << shift);

    pci_write32_raw(address, offset & ~0x3u, updated, use_ecam);
}

static void pci_write16_raw(const struct pci_address *address, uint16_t offset,
                            uint16_t value, bool use_ecam)
{
    uint32_t old = pci_read32_raw(address, offset & ~0x3u, use_ecam);
    uint32_t shift = (offset & 0x2u) * 8u;
    uint32_t updated = (old & ~(0xFFFFu << shift)) | ((uint32_t)value << shift);

    pci_write32_raw(address, offset & ~0x3u, updated, use_ecam);
}

uint8_t pci_config_read8(const struct pci_device *device, uint16_t offset)
{
    if (device == NULL) {
        return 0xFFu;
    }
    return pci_read8_raw(&device->address, offset, device->ecam);
}

uint16_t pci_config_read16(const struct pci_device *device, uint16_t offset)
{
    if (device == NULL) {
        return 0xFFFFu;
    }
    return pci_read16_raw(&device->address, offset, device->ecam);
}

uint32_t pci_config_read32(const struct pci_device *device, uint16_t offset)
{
    if (device == NULL) {
        return 0xFFFFFFFFu;
    }
    return pci_read32_raw(&device->address, offset, device->ecam);
}

uint32_t pci_config_read32_legacy(const struct pci_device *device,
                                  uint16_t offset)
{
    if (device == NULL) {
        return 0xFFFFFFFFu;
    }
    return pci_read32_raw(&device->address, offset, false);
}

bool pci_config_write8(struct pci_device *device, uint16_t offset,
                       uint8_t value)
{
    if (device == NULL || offset >= PCI_CONFIG_SPACE_SIZE) {
        return false;
    }
    pci_write8_raw(&device->address, offset, value, device->ecam);
    return true;
}

bool pci_config_write16(struct pci_device *device, uint16_t offset,
                        uint16_t value)
{
    if (device == NULL || offset >= PCI_CONFIG_SPACE_SIZE) {
        return false;
    }
    pci_write16_raw(&device->address, offset, value, device->ecam);
    return true;
}

bool pci_config_write32(struct pci_device *device, uint16_t offset,
                        uint32_t value)
{
    if (device == NULL || offset >= PCI_CONFIG_SPACE_SIZE) {
        return false;
    }
    pci_write32_raw(&device->address, offset, value, device->ecam);
    return true;
}

static void pci_parse_msi(struct pci_device *device, uint8_t capability)
{
    uint16_t control = pci_config_read16(device, (uint16_t)(capability + 2u));

    device->msi.present = true;
    device->msi.capability = capability;
    device->msi.is_64bit = (control & 0x0080u) != 0;
    device->msi.per_vector_mask = (control & 0x0100u) != 0;
}

static void pci_parse_msix(struct pci_device *device, uint8_t capability)
{
    uint16_t control = pci_config_read16(device, (uint16_t)(capability + 2u));
    uint32_t table = pci_config_read32(device, (uint16_t)(capability + 4u));
    uint32_t pba = pci_config_read32(device, (uint16_t)(capability + 8u));

    device->msix.present = true;
    device->msix.capability = capability;
    device->msix.table_size = (uint16_t)((control & 0x07FFu) + 1u);
    device->msix.table_bar = (uint8_t)(table & 0x7u);
    device->msix.table_offset = table & ~0x7u;
    device->msix.pba_bar = (uint8_t)(pba & 0x7u);
    device->msix.pba_offset = pba & ~0x7u;
}

static void pci_parse_capabilities(struct pci_device *device)
{
    uint16_t status = pci_config_read16(device, 0x06u);
    uint8_t pointer;
    uint8_t seen[64];

    device->status = status;
    if ((status & PCI_STATUS_CAPABILITIES) == 0) {
        return;
    }

    pointer = (uint8_t)(pci_config_read8(device, 0x34u) & ~0x3u);
    for (uint32_t i = 0; i < ARRAY_SIZE(seen); i++) {
        uint8_t id;
        uint8_t next;

        if (pointer < 0x40u) {
            break;
        }
        for (uint32_t j = 0; j < i; j++) {
            if (seen[j] == pointer) {
                return;
            }
        }
        seen[i] = pointer;

        id = pci_config_read8(device, pointer);
        next = (uint8_t)(pci_config_read8(device, (uint16_t)(pointer + 1u)) &
                         ~0x3u);
        if (id == PCI_CAP_ID_MSI) {
            pci_parse_msi(device, pointer);
        } else if (id == PCI_CAP_ID_MSIX) {
            pci_parse_msix(device, pointer);
        }
        if (next == pointer) {
            break;
        }
        pointer = next;
    }
}

static void pci_probe_bars(struct pci_device *device)
{
    uint8_t header_type = device->header_type & PCI_HEADER_TYPE_MASK;

    if (header_type != 0u && header_type != 1u) {
        return;
    }

    for (uint8_t index = 0; index < PCI_MAX_BARS; index++) {
        uint16_t offset = (uint16_t)(0x10u + index * 4u);
        uint32_t original = pci_config_read32(device, offset);
        uint32_t mask;
        struct pci_bar *bar = &device->bars[index];

        pci_config_write32(device, offset, 0xFFFFFFFFu);
        mask = pci_config_read32(device, offset);
        pci_config_write32(device, offset, original);

        if (mask == 0 || mask == 0xFFFFFFFFu) {
            continue;
        }

        if ((original & PCI_BAR_TYPE_IO) != 0) {
            uint32_t io_mask = mask & ~0x3u;
            uint64_t size = (uint64_t)(uint32_t)(~io_mask) + 1u;

            if (size == 0 || size > 0x10000u) {
                continue;
            }
            bar->present = true;
            bar->is_io = true;
            bar->address = original & ~0x3u;
            bar->size = size;
            continue;
        }

        uint32_t memory_type = original & PCI_BAR_MEMORY_TYPE_MASK;
        bool is_64bit = memory_type == PCI_BAR_MEMORY_TYPE_64;
        uint64_t address = original & ~0xFu;
        uint32_t low_mask = mask & ~0xFu;
        uint64_t size = (uint64_t)(uint32_t)(~low_mask) + 1u;

        if (is_64bit) {
            uint16_t high_offset = (uint16_t)(offset + 4u);
            uint32_t high_original = pci_config_read32(device, high_offset);
            uint32_t high_mask;

            if (index + 1u >= PCI_MAX_BARS) {
                continue;
            }
            pci_config_write32(device, high_offset, 0xFFFFFFFFu);
            high_mask = pci_config_read32(device, high_offset);
            pci_config_write32(device, high_offset, high_original);

            address |= (uint64_t)high_original << 32;
            /*
             * QEMU models a 64-bit BAR that lives below 4 GiB with a
             * hard-wired zero upper half. In that case the size is entirely
             * described by the low mask; complementing the zero-extended
             * 64-bit value would produce a bogus size above 4 GiB.
             */
            if (high_mask != 0) {
                uint64_t mask64 = (uint64_t)low_mask |
                                  ((uint64_t)high_mask << 32);
                size = (~mask64) + 1u;
            }
        }

        if (size == 0 || size > (1ull << 32)) {
            continue;
        }

        bar->present = true;
        bar->is_io = false;
        bar->is_64bit = is_64bit;
        bar->prefetchable = (original & 0x8u) != 0;
        bar->address = address;
        bar->size = size;

        if (is_64bit) {
            index++;
        }
    }
}

static bool pci_add_device(uint8_t bus, uint8_t slot, uint8_t function)
{
    struct pci_device device;
    struct pci_address address = {
        .bus = bus,
        .slot = slot,
        .function = function,
    };
    uint32_t identity;
    uint16_t vendor;

    if (device_count == PCI_MAX_DEVICES) {
        return false;
    }

    identity = pci_read32_raw(&address, 0x00u, ecam_available);
    vendor = (uint16_t)(identity & 0xFFFFu);
    if (vendor == PCI_VENDOR_INVALID) {
        return true;
    }

    memset(&device, 0, sizeof(device));
    device.used = true;
    device.address = address;
    device.ecam = ecam_available;
    device.vendor_id = vendor;
    device.device_id = (uint16_t)(identity >> 16);
    device.revision = pci_read8_raw(&address, 0x08u, ecam_available);
    device.programming_interface =
        pci_read8_raw(&address, 0x09u, ecam_available);
    device.subclass = pci_read8_raw(&address, 0x0Au, ecam_available);
    device.class_code = pci_read8_raw(&address, 0x0Bu, ecam_available);
    device.header_type = pci_read8_raw(&address, 0x0Eu, ecam_available);
    device.irq_line = pci_read8_raw(&address, 0x3Cu, ecam_available);
    device.irq_pin = pci_read8_raw(&address, 0x3Du, ecam_available);
    device.command = pci_read16_raw(&address, 0x04u, ecam_available);
    device.status = pci_read16_raw(&address, 0x06u, ecam_available);
    device.subsystem_vendor_id =
        pci_read16_raw(&address, 0x2Cu, ecam_available);
    device.subsystem_device_id =
        pci_read16_raw(&address, 0x2Eu, ecam_available);

    devices[device_count] = device;
    pci_probe_bars(&devices[device_count]);
    pci_parse_capabilities(&devices[device_count]);
    device_count++;
    return true;
}

static void pci_scan_bus(uint8_t bus)
{
    for (uint8_t slot = 0; slot < 32u; slot++) {
        struct pci_address address = {
            .bus = bus,
            .slot = slot,
            .function = 0,
        };
        uint16_t vendor =
            (uint16_t)(pci_read32_raw(&address, 0x00u, ecam_available) &
                       0xFFFFu);
        uint8_t header_type;

        if (vendor == PCI_VENDOR_INVALID) {
            continue;
        }
        if (!pci_add_device(bus, slot, 0)) {
            return;
        }

        header_type = pci_read8_raw(&address, 0x0Eu, ecam_available);
        if ((header_type & PCI_HEADER_TYPE_MULTIFUNCTION) == 0) {
            continue;
        }
        for (uint8_t function = 1; function < 8u; function++) {
            struct pci_address function_address = {
                .bus = bus,
                .slot = slot,
                .function = function,
            };
            uint16_t function_vendor =
                (uint16_t)(pci_read32_raw(&function_address, 0x00u,
                                          ecam_available) &
                           0xFFFFu);

            if (function_vendor == PCI_VENDOR_INVALID) {
                continue;
            }
            if (!pci_add_device(bus, slot, function)) {
                return;
            }
        }
    }
}

static void pci_parse_mcfg(void)
{
    const struct acpi_table_ref *reference = acpi_find_table("MCFG");
    const uint8_t *table;
    uint32_t length;
    size_t offset = 44u;

    ecam_available = false;
    if (reference == NULL || reference->header == NULL) {
        return;
    }

    table = (const uint8_t *)reference->header;
    length = reference->header->length;
    while (offset + sizeof(struct acpi_mcfg_entry) <= length) {
        struct acpi_mcfg_entry entry;

        memcpy(&entry, table + offset, sizeof(entry));
        if (entry.segment_group == 0u &&
            entry.start_bus <= entry.end_bus) {
            uint64_t size =
                ((uint64_t)entry.end_bus - entry.start_bus + 1u) << 20;

            if (entry.base_address != 0 &&
                entry.base_address < PCI_ECAM_LIMIT &&
                size <= PCI_ECAM_LIMIT - entry.base_address) {
                ecam_base = entry.base_address;
                ecam_start_bus = entry.start_bus;
                ecam_end_bus = entry.end_bus;
                ecam_available = true;
            }
            return;
        }
        offset += sizeof(struct acpi_mcfg_entry);
    }
}

void pci_init(void)
{
    if (pci_initialized) {
        return;
    }
    pci_initialized = true;
    memset(devices, 0, sizeof(devices));
    device_count = 0;
    mmio_window_next = PCI_MMIO_WINDOW_BASE;

    pci_parse_mcfg();
    for (uint32_t bus = 0; bus < 256u; bus++) {
        pci_scan_bus((uint8_t)bus);
    }
}

bool pci_ecam_available(void)
{
    return ecam_available;
}

uint32_t pci_count(void)
{
    return device_count;
}

struct pci_device *pci_get(uint32_t index)
{
    if (index >= device_count) {
        return NULL;
    }
    return &devices[index];
}

struct pci_device *pci_find(uint16_t vendor_id, uint16_t device_id)
{
    for (uint32_t i = 0; i < device_count; i++) {
        if (devices[i].vendor_id == vendor_id &&
            devices[i].device_id == device_id) {
            return &devices[i];
        }
    }
    return NULL;
}

struct pci_device *pci_find_class(uint8_t class_code, uint8_t subclass)
{
    for (uint32_t i = 0; i < device_count; i++) {
        if (devices[i].class_code == class_code &&
            devices[i].subclass == subclass) {
            return &devices[i];
        }
    }
    return NULL;
}

bool pci_enable_device(struct pci_device *device)
{
    uint16_t command;

    if (device == NULL) {
        return false;
    }
    command = pci_config_read16(device, 0x04u);
    command |= PCI_COMMAND_IO | PCI_COMMAND_MEMORY | PCI_COMMAND_BUS_MASTER;
    pci_config_write16(device, 0x04u, command);
    device->command = command;
    return true;
}

bool pci_map_bar(struct pci_device *device, uint8_t bar,
                 volatile void **mapped, uint64_t *size)
{
    struct pci_bar *entry;
    uint64_t physical;
    uint64_t page_offset;
    uint64_t map_size;
    uint64_t virtual_address;
    uint64_t flags;

    if (device == NULL || bar >= PCI_MAX_BARS || mapped == NULL ||
        size == NULL) {
        return false;
    }
    entry = &device->bars[bar];
    if (!entry->present || entry->is_io || entry->address == 0 ||
        entry->size == 0) {
        return false;
    }
    if (entry->mapped != NULL) {
        *mapped = entry->mapped;
        *size = entry->mapped_size;
        return true;
    }

    physical = entry->address & ~PCI_MMIO_PAGE_MASK;
    page_offset = entry->address & PCI_MMIO_PAGE_MASK;
    map_size = (entry->size + page_offset + 0xFFFu) & ~PCI_MMIO_PAGE_MASK;
    if (mmio_window_next > PCI_MMIO_WINDOW_BASE + PCI_MMIO_WINDOW_SIZE ||
        map_size > PCI_MMIO_WINDOW_BASE + PCI_MMIO_WINDOW_SIZE -
                       mmio_window_next) {
        return false;
    }

    virtual_address = mmio_window_next;
    mmio_window_next += map_size;
    flags = PAGE_WRITE | PAGE_NX | PAGE_PCD | PAGE_PWT | PAGE_GLOBAL;
    if (!paging_map_range(virtual_address, physical, map_size, flags)) {
        return false;
    }

    entry->mapped =
        (volatile uint8_t *)(uintptr_t)(virtual_address + page_offset);
    entry->mapped_size = map_size - page_offset;
    *mapped = entry->mapped;
    *size = entry->mapped_size;
    return true;
}

bool pci_msix_enable(struct pci_device *device, uint8_t vector,
                     uint32_t destination_apic_id)
{
    volatile uint8_t *table;
    volatile uint32_t *entry;
    uint64_t table_size;
    uint16_t control;
    uint16_t command;

    if (device == NULL || !device->msix.present ||
        device->msix.table_bar >= PCI_MAX_BARS) {
        return false;
    }
    if (!pci_map_bar(device, device->msix.table_bar,
                     (volatile void **)&table, &table_size)) {
        return false;
    }
    if (device->msix.table_offset > table_size ||
        (uint64_t)device->msix.table_size * 16u >
            table_size - device->msix.table_offset) {
        return false;
    }

    for (uint32_t i = 0; i < device->msix.table_size; i++) {
        entry = (volatile uint32_t *)(table + device->msix.table_offset +
                                      i * 16u);
        entry[0] = 0xFEE00000u | ((destination_apic_id & 0xFFu) << 12);
        entry[1] = 0;
        entry[2] = vector;
        entry[3] = 0;
    }
    memory_barrier();

    control = pci_config_read16(device,
                                (uint16_t)(device->msix.capability + 2u));
    control = (uint16_t)((control & 0x07FFu) | 0x8000u);
    pci_config_write16(device,
                       (uint16_t)(device->msix.capability + 2u), control);

    command = pci_config_read16(device, 0x04u);
    command |= PCI_COMMAND_INTX_DISABLE;
    pci_config_write16(device, 0x04u, command);
    device->command = command;
    device->msix_enabled = true;
    device->msi_enabled = false;
    return true;
}

bool pci_msi_enable(struct pci_device *device, uint8_t vector,
                    uint32_t destination_apic_id)
{
    uint16_t control;
    uint16_t command;
    uint16_t offset;
    uint32_t address = 0xFEE00000u | ((destination_apic_id & 0xFFu) << 12);

    if (device == NULL || !device->msi.present) {
        return false;
    }
    offset = (uint16_t)(device->msi.capability + 2u);
    control = pci_config_read16(device, offset);
    control |= 0x0001u;
    pci_config_write16(device, offset, control);

    pci_config_write32(device, (uint16_t)(device->msi.capability + 4u),
                       address);
    if (device->msi.is_64bit) {
        pci_config_write32(device, (uint16_t)(device->msi.capability + 8u),
                           0);
        pci_config_write32(device, (uint16_t)(device->msi.capability + 12u),
                           vector);
        if (device->msi.per_vector_mask) {
            pci_config_write32(device,
                               (uint16_t)(device->msi.capability + 16u), 0);
        }
    } else {
        pci_config_write32(device, (uint16_t)(device->msi.capability + 8u),
                           vector);
        if (device->msi.per_vector_mask) {
            pci_config_write32(device,
                               (uint16_t)(device->msi.capability + 12u), 0);
        }
    }

    command = pci_config_read16(device, 0x04u);
    command |= PCI_COMMAND_INTX_DISABLE;
    pci_config_write16(device, 0x04u, command);
    device->command = command;
    device->msi_enabled = true;
    device->msix_enabled = false;
    return true;
}

void pci_msi_disable(struct pci_device *device)
{
    uint16_t control;
    uint16_t command;

    if (device == NULL) {
        return;
    }

    if (device->msix_enabled) {
        volatile uint8_t *table;
        uint64_t table_size;

        if (pci_map_bar(device, device->msix.table_bar,
                        (volatile void **)&table, &table_size) &&
            device->msix.table_offset <= table_size &&
            (uint64_t)device->msix.table_size * 16u <=
                table_size - device->msix.table_offset) {
            for (uint32_t i = 0; i < device->msix.table_size; i++) {
                volatile uint32_t *entry =
                    (volatile uint32_t *)(table + device->msix.table_offset +
                                          i * 16u);
                entry[3] = 1;
            }
            memory_barrier();
        }
        control = pci_config_read16(
            device, (uint16_t)(device->msix.capability + 2u));
        control &= (uint16_t)~0x8000u;
        pci_config_write16(device,
                           (uint16_t)(device->msix.capability + 2u), control);
    }

    if (device->msi_enabled) {
        control = pci_config_read16(
            device, (uint16_t)(device->msi.capability + 2u));
        control &= (uint16_t)~0x0001u;
        pci_config_write16(device,
                           (uint16_t)(device->msi.capability + 2u), control);
    }

    command = pci_config_read16(device, 0x04u);
    command &= (uint16_t)~PCI_COMMAND_INTX_DISABLE;
    pci_config_write16(device, 0x04u, command);
    device->command = command;
    device->msix_enabled = false;
    device->msi_enabled = false;
}

bool pci_msi_enabled(const struct pci_device *device)
{
    return device != NULL && (device->msix_enabled || device->msi_enabled);
}

bool pci_register_driver(const struct pci_driver *driver)
{
    if (driver == NULL || driver->name == NULL || driver->match == NULL ||
        driver->probe == NULL || driver_count == PCI_MAX_DRIVERS) {
        return false;
    }
    for (uint32_t i = 0; i < driver_count; i++) {
        if (drivers[i] == driver) {
            return false;
        }
    }
    drivers[driver_count++] = driver;
    return true;
}

bool pci_unregister_driver(const struct pci_driver *driver)
{
    if (driver == NULL) {
        return false;
    }
    for (uint32_t i = 0; i < device_count; i++) {
        if (devices[i].driver == driver) {
            return false;
        }
    }
    for (uint32_t i = 0; i < driver_count; i++) {
        if (drivers[i] != driver) {
            continue;
        }
        for (uint32_t j = i + 1u; j < driver_count; j++) {
            drivers[j - 1u] = drivers[j];
        }
        driver_count--;
        return true;
    }
    return false;
}

uint32_t pci_driver_count(void)
{
    return driver_count;
}

bool pci_bind_device(struct pci_device *device)
{
    if (device == NULL || !device->used || device->driver != NULL) {
        return false;
    }
    for (uint32_t i = 0; i < driver_count; i++) {
        const struct pci_driver *driver = drivers[i];

        if (!driver->match(device)) {
            continue;
        }
        if (driver->probe(device)) {
            device->driver = driver;
            return true;
        }
    }
    return false;
}

bool pci_unbind_device(struct pci_device *device)
{
    const struct pci_driver *driver;

    if (device == NULL || device->driver == NULL) {
        return false;
    }
    driver = device->driver;
    if (driver->remove != NULL) {
        driver->remove(device);
    }
    device->driver = NULL;
    device->driver_data = NULL;
    return true;
}

uint32_t pci_bind_all(void)
{
    uint32_t bound = 0;

    for (uint32_t i = 0; i < device_count; i++) {
        if (devices[i].driver == NULL && pci_bind_device(&devices[i])) {
            bound++;
        }
    }
    return bound;
}

const char *pci_driver_name(const struct pci_device *device)
{
    if (device == NULL || device->driver == NULL) {
        return NULL;
    }
    return device->driver->name;
}

void pci_report(void)
{
    pr_info("pci: devices=%u ecam=%u drivers=%u",
            (unsigned int)device_count, ecam_available ? 1u : 0u,
            (unsigned int)driver_count);
    for (uint32_t i = 0; i < device_count; i++) {
        const struct pci_device *device = &devices[i];
        const char *driver = pci_driver_name(device);

        pr_info("pci: [%u] %02x:%02x.%u vendor=0x%04x device=0x%04x class=0x%02x:%02x driver=%s",
                i, device->address.bus, device->address.slot,
                device->address.function, device->vendor_id,
                device->device_id, device->class_code, device->subclass,
                driver != NULL ? driver : "none");
    }
}
