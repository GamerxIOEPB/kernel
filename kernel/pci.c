#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/acpi.h>
#include <kernel/acpi_pci.h>
#include <kernel/boot.h>
#include <kernel/compiler.h>
#include <kernel/cpu.h>
#include <kernel/io.h>
#include <kernel/iommu.h>
#include <kernel/irq.h>
#include <kernel/log.h>
#include <kernel/paging.h>
#include <kernel/pci.h>
#include <kernel/string.h>

#define PCI_CONFIG_ADDRESS_PORT 0xCF8u
#define PCI_CONFIG_DATA_PORT    0xCFCu
#define PCI_ECAM_LIMIT          0x100000000ull
#define PCI_MMIO_PAGE_MASK      0xFFFull
#define PCI_EXT_CAP_START       0x100u
#define PCI_EXT_CAP_LIMIT       0x1000u

#define PCI_EXP_DEVCTL          0x08u
#define PCI_EXP_DEVCTL_CERE     0x0001u
#define PCI_EXP_DEVCTL_NFERE    0x0002u
#define PCI_EXP_DEVCTL_FERE     0x0004u
#define PCI_EXP_DEVCTL_URRE     0x0008u

#define PCI_ERR_UNCOR_STATUS    0x04u
#define PCI_ERR_UNCOR_MASK      0x08u
#define PCI_ERR_UNCOR_SEVERITY  0x0Cu
#define PCI_ERR_COR_STATUS      0x10u
#define PCI_ERR_COR_MASK        0x14u
#define PCI_ERR_ROOT_COMMAND    0x2Cu
#define PCI_ERR_ROOT_STATUS     0x30u
#define PCI_ERR_ROOT_COR_RCV    0x00000001u
#define PCI_ERR_ROOT_NONFATAL_RCV 0x00000002u
#define PCI_ERR_ROOT_FATAL_RCV  0x00000004u

#define PCI_BRIDGE_CONTROL      0x3Eu
#define PCI_BRIDGE_CTRL_RESET   0x0040u

#define PCI_MAX_EXTENDED_CAPS   32u

#define PCI_BRIDGE_IO_ALIGN  0x1000ull
#define PCI_BRIDGE_MEM_ALIGN 0x100000ull
#define PCI_BRIDGE_IO_DISABLED 0x0000F000u
#define PCI_BRIDGE_MEM_DISABLED 0xFFF00000u
#define PCI_BRIDGE_PREF_DISABLED 0xFFFFFFFFFFF00000ull

struct pci_resource_pool {
    uint64_t base;
    uint64_t end;
    uint64_t next;
};

struct pci_resource_requirements {
    uint64_t io;
    uint64_t mem;
    uint64_t pref;
};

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
static bool bus_seen[PCI_MAX_BUSES];

/*
 * When a freshly hot-added device is placed inside an existing bridge
 * window, the root-device conflict check is not sufficient: sibling BARs
 * already consume parts of that window. These two pointers scope the
 * additional conflict check to the allocation being performed.
 */
static const struct pci_device *pci_alloc_owner;
static const struct pci_device *pci_alloc_bridge;

static void memory_barrier(void)
{
    __asm__ volatile("mfence" : : : "memory");
}

static uint64_t pci_align_up(uint64_t value, uint64_t alignment)
{
    if (alignment == 0) {
        return value;
    }
    return (value + alignment - 1u) & ~(alignment - 1u);
}

static uint64_t pci_align_down(uint64_t value, uint64_t alignment)
{
    if (alignment == 0) {
        return value;
    }
    return value & ~(alignment - 1u);
}

static bool pci_ranges_overlap(uint64_t first, uint64_t first_size,
                               uint64_t second, uint64_t second_size)
{
    if (first_size == 0 || second_size == 0) {
        return false;
    }
    return first < second + second_size && second < first + first_size;
}

static bool pci_root_range_conflicts(uint64_t base, uint64_t size)
{
    for (uint32_t i = 0; i < device_count; i++) {
        const struct pci_device *device = &devices[i];

        if (!device->used) {
            continue;
        }
        if (device->parent_bridge != NULL) {
            continue;
        }
        for (uint8_t bar = 0; bar < PCI_MAX_BARS; bar++) {
            const struct pci_bar *entry = &device->bars[bar];

            if (entry->present && entry->address != 0 &&
                entry->size != 0 &&
                pci_ranges_overlap(base, size, entry->address,
                                   entry->size)) {
                return true;
            }
        }
    }
    return false;
}

static bool pci_sibling_range_conflicts(uint64_t base, uint64_t size)
{
    if (pci_alloc_owner == NULL || pci_alloc_bridge == NULL) {
        return false;
    }
    for (uint32_t i = 0; i < device_count; i++) {
        const struct pci_device *device = &devices[i];

        if (!device->used || device == pci_alloc_owner ||
            device->parent_bridge != pci_alloc_bridge) {
            continue;
        }
        for (uint8_t bar = 0; bar < PCI_MAX_BARS; bar++) {
            const struct pci_bar *entry = &device->bars[bar];

            if (entry->present && entry->address != 0 &&
                entry->size != 0 &&
                pci_ranges_overlap(base, size, entry->address,
                                   entry->size)) {
                return true;
            }
        }
    }
    return false;
}

static bool pci_pool_alloc(struct pci_resource_pool *pool, uint64_t size,
                           uint64_t alignment, uint64_t *address)
{
    uint64_t candidate;

    if (pool == NULL || address == NULL || size == 0 || alignment == 0) {
        return false;
    }
    candidate = pci_align_up(pool->next, alignment);
    if (candidate < pool->next) {
        return false;
    }

    while (candidate <= pool->end && size <= pool->end - candidate) {
        if (!pci_root_range_conflicts(candidate, size) &&
            !pci_sibling_range_conflicts(candidate, size)) {
            pool->next = candidate + size;
            *address = candidate;
            return true;
        }
        if (alignment > pool->end - candidate) {
            break;
        }
        candidate += alignment;
    }
    return false;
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

static void pci_parse_pcie(struct pci_device *device, uint8_t capability)
{
    uint16_t flags = pci_config_read16(device, (uint16_t)(capability + 2u));

    device->pcie.present = true;
    device->pcie.capability = capability;
    device->pcie.device_type = (uint8_t)((flags >> 4) & 0xFu);
    device->pcie.slot_implemented = (flags & 0x0100u) != 0;
    if (device->pcie.slot_implemented) {
        device->pcie.slot_capability =
            pci_config_read16(device, (uint16_t)(capability + 0x14u));
        device->pcie.slot_control =
            pci_config_read16(device, (uint16_t)(capability + 0x18u));
        device->pcie.slot_status =
            pci_config_read16(device, (uint16_t)(capability + 0x1Au));
    }
}

static void pci_parse_extended_capabilities(struct pci_device *device)
{
    uint16_t offset;

    if (!device->ecam || !device->pcie.present) {
        return;
    }
    offset = PCI_EXT_CAP_START;
    for (uint32_t i = 0; i < PCI_MAX_EXTENDED_CAPS; i++) {
        uint32_t header;
        uint16_t id;
        uint16_t next;

        if (offset < PCI_EXT_CAP_START || offset >= PCI_EXT_CAP_LIMIT) {
            break;
        }
        header = pci_config_read32(device, offset);
        id = (uint16_t)(header & 0xFFFFu);
        if (id == 0u || id == 0xFFFFu) {
            break;
        }
        if (id == PCI_EXT_CAP_ID_AER && !device->aer.present) {
            device->aer.present = true;
            device->aer.capability = offset;
            device->aer.uncorrectable_severity =
                pci_config_read32(device,
                                  (uint16_t)(offset +
                                             PCI_ERR_UNCOR_SEVERITY));
        }
        next = (uint16_t)((header >> 20) & 0xFFCu);
        if (next == 0u || next == offset) {
            break;
        }
        offset = next;
    }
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
        } else if (id == PCI_CAP_ID_PCIE) {
            pci_parse_pcie(device, pointer);
        }
        if (next == pointer) {
            break;
        }
        pointer = next;
    }
    pci_parse_extended_capabilities(device);
}

static void pci_probe_bars(struct pci_device *device)
{
    uint8_t header_type = device->header_type & PCI_HEADER_TYPE_MASK;
    uint8_t bar_count;

    if (header_type != 0u && header_type != 1u) {
        return;
    }

    /*
     * A type-1 header has two BARs; the remaining words at 0x18-0x24 are
     * bus numbers and bridge windows. Probing those as BARs would clobber
     * the secondary bus number and the windows during sizing.
     */
    bar_count = header_type == 1u ? 2u : (uint8_t)PCI_MAX_BARS;
    for (uint8_t index = 0; index < bar_count; index++) {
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

static void pci_parse_bridge(struct pci_device *device)
{
    uint8_t io_base_low;
    uint8_t io_limit_low;
    uint16_t io_base_high;
    uint16_t io_limit_high;
    uint16_t mem_base_register;
    uint16_t mem_limit_register;
    uint16_t pref_base_low;
    uint16_t pref_limit_low;
    uint32_t pref_base_high;
    uint32_t pref_limit_high;

    if ((device->header_type & PCI_HEADER_TYPE_MASK) != 1u) {
        return;
    }

    device->bridge.present = true;
    device->bridge.primary_bus = pci_config_read8(device, 0x18u);
    device->bridge.secondary_bus = pci_config_read8(device, 0x19u);
    device->bridge.subordinate_bus = pci_config_read8(device, 0x1Au);

    io_base_low = pci_config_read8(device, 0x1Cu);
    io_limit_low = pci_config_read8(device, 0x1Du);
    io_base_high = pci_config_read16(device, 0x30u);
    io_limit_high = pci_config_read16(device, 0x32u);
    device->bridge.io_base =
        ((uint32_t)(io_base_low & 0xF0u) << 8) |
        ((uint32_t)io_base_high << 16);
    device->bridge.io_limit =
        ((uint32_t)(io_limit_low & 0xF0u) << 8) |
        ((uint32_t)io_limit_high << 16) | 0xFFFu;

    mem_base_register = pci_config_read16(device, 0x20u);
    mem_limit_register = pci_config_read16(device, 0x22u);
    device->bridge.mem_base =
        (uint32_t)(mem_base_register & 0xFFF0u) << 16;
    device->bridge.mem_limit =
        ((uint32_t)(mem_limit_register & 0xFFF0u) << 16) | 0xFFFFFu;

    pref_base_low = pci_config_read16(device, 0x24u);
    pref_limit_low = pci_config_read16(device, 0x26u);
    pref_base_high = pci_config_read32(device, 0x28u);
    pref_limit_high = pci_config_read32(device, 0x2Cu);
    device->bridge.pref_base =
        ((uint64_t)(pref_base_low & 0xFFF0u) << 16) |
        ((uint64_t)pref_base_high << 32);
    device->bridge.pref_limit =
        ((uint64_t)(pref_limit_low & 0xFFF0u) << 16) |
        ((uint64_t)pref_limit_high << 32) | 0xFFFFFull;
}

static struct pci_device *pci_add_device(uint8_t bus, uint8_t slot,
                                         uint8_t function,
                                         struct pci_device *parent_bridge)
{
    struct pci_device device;
    struct pci_device *entry = NULL;
    struct pci_address address = {
        .bus = bus,
        .slot = slot,
        .function = function,
    };
    uint32_t identity;
    uint16_t vendor;

    identity = pci_read32_raw(&address, 0x00u, ecam_available);
    vendor = (uint16_t)(identity & 0xFFFFu);
    if (vendor == PCI_VENDOR_INVALID) {
        return NULL;
    }

    for (uint32_t i = 0; i < device_count; i++) {
        if (devices[i].address.bus == bus &&
            devices[i].address.slot == slot &&
            devices[i].address.function == function) {
            entry = &devices[i];
            break;
        }
    }
    if (entry == NULL) {
        if (device_count == PCI_MAX_DEVICES) {
            return NULL;
        }
        entry = &devices[device_count++];
    }

    memset(&device, 0, sizeof(device));
    device.used = true;
    device.address = address;
    device.ecam = ecam_available;
    device.parent_bridge = parent_bridge;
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
    device.irte_handle = -1;

    *entry = device;
    pci_probe_bars(entry);
    pci_parse_bridge(entry);
    pci_parse_capabilities(entry);
    if (iommu_enabled()) {
        struct iommu_domain *identity_domain = iommu_identity_domain();

        if (identity_domain != NULL) {
            entry->iommu_domain = identity_domain;
            identity_domain->attached++;
        }
    }
    return entry;
}

static bool pci_bridge_secondary_valid(const struct pci_device *bridge)
{
    return bridge != NULL && bridge->bridge.present &&
           bridge->bridge.secondary_bus != 0 &&
           bridge->bridge.secondary_bus != bridge->address.bus &&
           bridge->bridge.subordinate_bus >= bridge->bridge.secondary_bus;
}

static void pci_scan_bus(uint8_t bus, struct pci_device *parent_bridge,
                         bool recurse)
{
    if (bus_seen[bus]) {
        return;
    }
    bus_seen[bus] = true;

    for (uint8_t slot = 0; slot < 32u; slot++) {
        struct pci_address address = {
            .bus = bus,
            .slot = slot,
            .function = 0,
        };
        uint16_t vendor =
            (uint16_t)(pci_read32_raw(&address, 0x00u, ecam_available) &
                       0xFFFFu);
        struct pci_device *device;
        uint8_t header_type;

        if (vendor == PCI_VENDOR_INVALID) {
            continue;
        }
        device = pci_add_device(bus, slot, 0, parent_bridge);
        if (device == NULL) {
            if (device_count == PCI_MAX_DEVICES) {
                return;
            }
            continue;
        }

        /*
         * Walk the bridge's secondary bus before continuing with the next
         * slot so that the flat device table reflects the real hierarchy.
         * A bridge with an unprogrammed secondary bus is left for the flat
         * fallback pass in pci_init().
         */
        if (recurse && pci_bridge_secondary_valid(device)) {
            pci_scan_bus(device->bridge.secondary_bus, device, true);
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
            struct pci_device *function_device;

            if (function_vendor == PCI_VENDOR_INVALID) {
                continue;
            }
            function_device =
                pci_add_device(bus, slot, function, parent_bridge);
            if (function_device == NULL) {
                if (device_count == PCI_MAX_DEVICES) {
                    return;
                }
                continue;
            }
            if (recurse && pci_bridge_secondary_valid(function_device)) {
                pci_scan_bus(function_device->bridge.secondary_bus,
                             function_device, true);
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

static uint64_t pci_next_power_of_two(uint64_t value)
{
    uint64_t result = 1;

    if (value <= 1u) {
        return 1u;
    }
    while (result < value && result < (1ull << 63)) {
        result <<= 1;
    }
    return result;
}

static uint64_t pci_bar_allocation_size(const struct pci_bar *bar)
{
    if (bar == NULL || !bar->present || bar->size == 0) {
        return 0;
    }
    return pci_next_power_of_two(bar->size);
}

static void pci_accumulate_bar(struct pci_resource_requirements *requirements,
                               const struct pci_bar *bar)
{
    uint64_t size;

    if (requirements == NULL || bar == NULL) {
        return;
    }
    size = pci_bar_allocation_size(bar);
    if (size == 0) {
        return;
    }
    if (bar->is_io) {
        requirements->io += pci_align_up(size, 4u);
    } else if (bar->prefetchable) {
        requirements->pref += pci_align_up(size, 4u);
    } else {
        requirements->mem += pci_align_up(size, 4u);
    }
}

static void pci_compute_requirements(const struct pci_device *bridge,
                                     struct pci_resource_requirements *requirements)
{
    if (bridge == NULL || requirements == NULL ||
        !bridge->bridge.present) {
        return;
    }
    memset(requirements, 0, sizeof(*requirements));

    for (uint32_t i = 0; i < device_count; i++) {
        const struct pci_device *device = &devices[i];

        if (!device->used) {
            continue;
        }
        if (device->parent_bridge != bridge) {
            continue;
        }
        for (uint8_t bar = 0; bar < PCI_MAX_BARS; bar++) {
            pci_accumulate_bar(requirements, &device->bars[bar]);
        }
        if (device->bridge.present) {
            struct pci_resource_requirements child;

            pci_compute_requirements(device, &child);
            requirements->io +=
                pci_align_up(child.io, PCI_BRIDGE_IO_ALIGN);
            requirements->mem +=
                pci_align_up(child.mem, PCI_BRIDGE_MEM_ALIGN);
            requirements->pref +=
                pci_align_up(child.pref, PCI_BRIDGE_MEM_ALIGN);
        }
    }

    requirements->io =
        pci_align_up(requirements->io, PCI_BRIDGE_IO_ALIGN);
    requirements->mem =
        pci_align_up(requirements->mem, PCI_BRIDGE_MEM_ALIGN);
    requirements->pref =
        pci_align_up(requirements->pref, PCI_BRIDGE_MEM_ALIGN);
}

static bool pci_bar_within_window(uint64_t address, uint64_t size,
                                  uint64_t base, uint64_t limit)
{
    if (size == 0 || base > limit || address < base || address > limit) {
        return false;
    }
    return size <= limit - address + 1u;
}

static bool pci_window_contains(uint64_t parent_base, uint64_t parent_limit,
                                uint64_t child_base, uint64_t child_limit)
{
    return parent_base <= child_base && child_limit <= parent_limit;
}

static bool pci_bridge_subtree_valid(const struct pci_device *bridge)
{
    if (bridge == NULL || !bridge->bridge.present) {
        return false;
    }

    for (uint32_t i = 0; i < device_count; i++) {
        const struct pci_device *device = &devices[i];

        if (!device->used) {
            continue;
        }
        if (device->parent_bridge != bridge) {
            continue;
        }
        for (uint8_t bar = 0; bar < PCI_MAX_BARS; bar++) {
            const struct pci_bar *entry = &device->bars[bar];

            if (!entry->present || entry->size == 0) {
                continue;
            }
            if (entry->address == 0) {
                return false;
            }
            if (entry->is_io) {
                if (!pci_bar_within_window(entry->address, entry->size,
                                           bridge->bridge.io_base,
                                           bridge->bridge.io_limit)) {
                    return false;
                }
            } else if (entry->prefetchable) {
                if (!pci_bar_within_window(entry->address, entry->size,
                                           bridge->bridge.pref_base,
                                           bridge->bridge.pref_limit)) {
                    return false;
                }
            } else if (!pci_bar_within_window(entry->address, entry->size,
                                              bridge->bridge.mem_base,
                                              bridge->bridge.mem_limit)) {
                return false;
            }
        }

        if (device->bridge.present) {
            struct pci_resource_requirements child;

            pci_compute_requirements(device, &child);
            if (child.io > 0 &&
                !pci_window_contains(bridge->bridge.io_base,
                                     bridge->bridge.io_limit,
                                     device->bridge.io_base,
                                     device->bridge.io_limit)) {
                return false;
            }
            if (child.mem > 0 &&
                !pci_window_contains(bridge->bridge.mem_base,
                                     bridge->bridge.mem_limit,
                                     device->bridge.mem_base,
                                     device->bridge.mem_limit)) {
                return false;
            }
            if (child.pref > 0 &&
                !pci_window_contains(bridge->bridge.pref_base,
                                     bridge->bridge.pref_limit,
                                     device->bridge.pref_base,
                                     device->bridge.pref_limit)) {
                return false;
            }
            if (!pci_bridge_subtree_valid(device)) {
                return false;
            }
        }
    }
    return true;
}

static void pci_program_bridge_window(struct pci_device *bridge,
                                      uint64_t io_base, uint64_t io_size,
                                      uint64_t mem_base, uint64_t mem_size,
                                      uint64_t pref_base, uint64_t pref_size)
{
    uint64_t io_limit = io_size > 0 ? io_base + io_size - 1u : 0;
    uint64_t mem_limit = mem_size > 0 ? mem_base + mem_size - 1u : 0;
    uint64_t pref_limit = pref_size > 0 ? pref_base + pref_size - 1u : 0;
    uint32_t io_base_register;
    uint32_t io_limit_register;
    uint16_t mem_base_register;
    uint16_t mem_limit_register;
    uint16_t pref_base_low;
    uint16_t pref_limit_low;
    uint32_t pref_base_high;
    uint32_t pref_limit_high;
    uint16_t command;

    if (bridge == NULL || !bridge->bridge.present) {
        return;
    }

    if (io_size > 0) {
        io_base_register =
            (uint32_t)((io_base >> 8) & 0xF0u) |
            ((uint32_t)((io_base >> 16) & 0xFFFFu) << 16);
        io_limit_register =
            (uint32_t)((io_limit >> 8) & 0xF0u) |
            ((uint32_t)((io_limit >> 16) & 0xFFFFu) << 16);
    } else {
        io_base_register = PCI_BRIDGE_IO_DISABLED;
        io_limit_register = 0;
    }
    pci_config_write8(bridge, 0x1Cu, (uint8_t)(io_base_register & 0xFFu));
    pci_config_write8(bridge, 0x1Du, (uint8_t)(io_limit_register & 0xFFu));
    pci_config_write16(bridge, 0x30u,
                       (uint16_t)((io_base_register >> 16) & 0xFFFFu));
    pci_config_write16(bridge, 0x32u,
                       (uint16_t)((io_limit_register >> 16) & 0xFFFFu));

    if (mem_size > 0) {
        mem_base_register = (uint16_t)((mem_base >> 16) & 0xFFF0u);
        mem_limit_register = (uint16_t)((mem_limit >> 16) & 0xFFF0u);
    } else {
        mem_base_register = (uint16_t)(PCI_BRIDGE_MEM_DISABLED >> 16);
        mem_limit_register = 0;
    }
    pci_config_write16(bridge, 0x20u, mem_base_register);
    pci_config_write16(bridge, 0x22u, mem_limit_register);

    if (pref_size > 0) {
        pref_base_low = (uint16_t)((pref_base >> 16) & 0xFFF0u);
        pref_limit_low = (uint16_t)((pref_limit >> 16) & 0xFFF0u);
        pref_base_high = (uint32_t)(pref_base >> 32);
        pref_limit_high = (uint32_t)(pref_limit >> 32);
    } else {
        pref_base_low =
            (uint16_t)((PCI_BRIDGE_PREF_DISABLED >> 16) & 0xFFF0u);
        pref_limit_low = 0;
        pref_base_high = (uint32_t)(PCI_BRIDGE_PREF_DISABLED >> 32);
        pref_limit_high = 0;
    }
    pci_config_write16(bridge, 0x24u, pref_base_low);
    pci_config_write16(bridge, 0x26u, pref_limit_low);
    pci_config_write32(bridge, 0x28u, pref_base_high);
    pci_config_write32(bridge, 0x2Cu, pref_limit_high);

    command = pci_config_read16(bridge, 0x04u);
    command |= PCI_COMMAND_IO | PCI_COMMAND_MEMORY | PCI_COMMAND_BUS_MASTER;
    command &= (uint16_t)~PCI_COMMAND_INTX_DISABLE;
    pci_config_write16(bridge, 0x04u, command);
    bridge->command = command;

    bridge->bridge.io_base = io_size > 0 ? (uint32_t)io_base : 0;
    bridge->bridge.io_limit = io_size > 0 ? (uint32_t)io_limit : 0;
    bridge->bridge.mem_base = mem_size > 0 ? (uint32_t)mem_base : 0;
    bridge->bridge.mem_limit = mem_size > 0 ? (uint32_t)mem_limit : 0;
    bridge->bridge.pref_base = pref_size > 0 ? pref_base : 0;
    bridge->bridge.pref_limit = pref_size > 0 ? pref_limit : 0;
}

static bool pci_write_bar(struct pci_device *device, uint8_t index,
                          uint64_t address)
{
    struct pci_bar *bar;
    uint16_t offset;
    uint32_t value;
    uint32_t readback;

    if (device == NULL || index >= PCI_MAX_BARS) {
        return false;
    }
    bar = &device->bars[index];
    if (!bar->present) {
        return false;
    }
    offset = (uint16_t)(0x10u + index * 4u);

    if (bar->is_io) {
        value = (uint32_t)address | 0x1u;
        pci_config_write32(device, offset, value);
        readback = pci_config_read32(device, offset);
        if ((readback & ~0x3u) != (uint32_t)address) {
            return false;
        }
    } else {
        if (bar->is_64bit && index + 1u >= PCI_MAX_BARS) {
            return false;
        }
        value = (uint32_t)address;
        if (bar->is_64bit) {
            value |= 0x4u;
        }
        if (bar->prefetchable) {
            value |= 0x8u;
        }
        if (bar->is_64bit) {
            pci_config_write32(device, (uint16_t)(offset + 4u),
                               (uint32_t)(address >> 32));
        }
        pci_config_write32(device, offset, value);
        readback = pci_config_read32(device, offset);
        if ((readback & ~0xFu) != (uint32_t)address) {
            return false;
        }
        if (bar->is_64bit) {
            readback =
                pci_config_read32(device, (uint16_t)(offset + 4u));
            if (readback != (uint32_t)(address >> 32)) {
                return false;
            }
        }
    }

    bar->address = address;
    bar->mapped = NULL;
    bar->mapped_size = 0;
    return true;
}

static bool pci_assign_device_bars(struct pci_device *device,
                                   struct pci_resource_pool *io,
                                   struct pci_resource_pool *mem,
                                   struct pci_resource_pool *pref)
{
    uint16_t original_command;
    uint16_t command;

    if (device == NULL || device->driver != NULL) {
        return false;
    }
    original_command = pci_config_read16(device, 0x04u);
    command = original_command &
              (uint16_t)~(PCI_COMMAND_IO | PCI_COMMAND_MEMORY);
    pci_config_write16(device, 0x04u, command);

    for (uint8_t index = 0; index < PCI_MAX_BARS; index++) {
        struct pci_bar *bar = &device->bars[index];
        struct pci_resource_pool *pool;
        uint64_t size;
        uint64_t address;

        if (!bar->present) {
            continue;
        }
        size = pci_bar_allocation_size(bar);
        if (size == 0) {
            return false;
        }
        if (bar->is_io) {
            pool = io;
        } else if (bar->prefetchable) {
            pool = pref;
        } else {
            pool = mem;
        }
        if (!pci_pool_alloc(pool, size, size, &address) ||
            !pci_write_bar(device, index, address)) {
            pci_config_write16(device, 0x04u, original_command);
            return false;
        }
    }

    command = original_command | PCI_COMMAND_IO | PCI_COMMAND_MEMORY;
    pci_config_write16(device, 0x04u, command);
    device->command = command;
    return true;
}

static bool pci_assign_missing_device_bars(struct pci_device *device,
                                           struct pci_resource_pool *io,
                                           struct pci_resource_pool *mem,
                                           struct pci_resource_pool *pref)
{
    bool assigned = false;
    uint16_t command;

    if (device == NULL || device->driver != NULL) {
        return true;
    }

    for (uint8_t index = 0; index < PCI_MAX_BARS; index++) {
        struct pci_bar *bar = &device->bars[index];
        struct pci_resource_pool *pool;
        uint64_t size;
        uint64_t address;

        if (!bar->present || bar->address != 0) {
            continue;
        }
        size = pci_bar_allocation_size(bar);
        if (size == 0) {
            return false;
        }
        if (bar->is_io) {
            pool = io;
        } else if (bar->prefetchable) {
            pool = pref;
        } else {
            pool = mem;
        }
        if (!pci_pool_alloc(pool, size, size, &address) ||
            !pci_write_bar(device, index, address)) {
            return false;
        }
        assigned = true;
    }

    if (assigned) {
        command = pci_config_read16(device, 0x04u);
        command |= PCI_COMMAND_IO | PCI_COMMAND_MEMORY;
        pci_config_write16(device, 0x04u, command);
        device->command = command;
    }
    return true;
}

static bool pci_reassign_subtree(struct pci_device *bridge,
                                 struct pci_resource_pool *parent_io,
                                 struct pci_resource_pool *parent_mem,
                                 struct pci_resource_pool *parent_pref)
{
    struct pci_resource_requirements requirements;
    struct pci_resource_pool child_io;
    struct pci_resource_pool child_mem;
    struct pci_resource_pool child_pref;
    uint64_t io_base = 0;
    uint64_t mem_base = 0;
    uint64_t pref_base = 0;

    if (bridge == NULL || !bridge->bridge.present) {
        return false;
    }
    pci_compute_requirements(bridge, &requirements);

    if (requirements.io > 0 &&
        !pci_pool_alloc(parent_io, requirements.io, PCI_BRIDGE_IO_ALIGN,
                        &io_base)) {
        return false;
    }
    if (requirements.mem > 0 &&
        !pci_pool_alloc(parent_mem, requirements.mem, PCI_BRIDGE_MEM_ALIGN,
                        &mem_base)) {
        return false;
    }
    if (requirements.pref > 0 &&
        !pci_pool_alloc(parent_pref, requirements.pref,
                        PCI_BRIDGE_MEM_ALIGN, &pref_base)) {
        return false;
    }

    pci_program_bridge_window(bridge, io_base, requirements.io, mem_base,
                              requirements.mem, pref_base,
                              requirements.pref);

    child_io = (struct pci_resource_pool){
        .base = io_base,
        .end = io_base + requirements.io,
        .next = io_base,
    };
    child_mem = (struct pci_resource_pool){
        .base = mem_base,
        .end = mem_base + requirements.mem,
        .next = mem_base,
    };
    child_pref = (struct pci_resource_pool){
        .base = pref_base,
        .end = pref_base + requirements.pref,
        .next = pref_base,
    };

    for (uint32_t i = 0; i < device_count; i++) {
        struct pci_device *device = &devices[i];

        if (!device->used || device->parent_bridge != bridge) {
            continue;
        }
        if (device->bridge.present) {
            if (!pci_assign_device_bars(device, &child_io, &child_mem,
                                        &child_pref) ||
                !pci_reassign_subtree(device, &child_io, &child_mem,
                                      &child_pref)) {
                return false;
            }
        } else if (!pci_assign_device_bars(device, &child_io, &child_mem,
                                           &child_pref)) {
            return false;
        }
    }
    return true;
}

static bool pci_device_in_subtree(const struct pci_device *device,
                                  const struct pci_device *bridge)
{
    const struct pci_device *parent;

    if (device == NULL || bridge == NULL) {
        return false;
    }
    parent = device->parent_bridge;
    while (parent != NULL) {
        if (parent == bridge) {
            return true;
        }
        parent = parent->parent_bridge;
    }
    return false;
}

bool pci_program_bridge_windows(void)
{
    bool success = true;

    for (uint32_t i = 0; i < device_count; i++) {
        struct pci_device *bridge = &devices[i];
        uint64_t io_base = 0;
        uint64_t io_limit = 0;
        uint64_t mem_base = 0;
        uint64_t mem_limit = 0;
        uint64_t pref_base = 0;
        uint64_t pref_limit = 0;
        bool has_io = false;
        bool has_mem = false;
        bool has_pref = false;
        uint64_t io_size;
        uint64_t mem_size;
        uint64_t pref_size;

        if (!bridge->used || !bridge->bridge.present) {
            continue;
        }

        for (uint32_t j = 0; j < device_count; j++) {
            const struct pci_device *device = &devices[j];

            if (!device->used ||
                !pci_device_in_subtree(device, bridge)) {
                continue;
            }
            for (uint8_t bar = 0; bar < PCI_MAX_BARS; bar++) {
                const struct pci_bar *entry = &device->bars[bar];
                uint64_t end;

                if (!entry->present || entry->size == 0) {
                    continue;
                }
                if (entry->address == 0) {
                    success = false;
                    continue;
                }
                end = entry->address + entry->size - 1u;
                if (entry->is_io) {
                    if (!has_io || entry->address < io_base) {
                        io_base = entry->address;
                    }
                    if (!has_io || end > io_limit) {
                        io_limit = end;
                    }
                    has_io = true;
                } else if (entry->prefetchable) {
                    if (!has_pref || entry->address < pref_base) {
                        pref_base = entry->address;
                    }
                    if (!has_pref || end > pref_limit) {
                        pref_limit = end;
                    }
                    has_pref = true;
                } else {
                    if (!has_mem || entry->address < mem_base) {
                        mem_base = entry->address;
                    }
                    if (!has_mem || end > mem_limit) {
                        mem_limit = end;
                    }
                    has_mem = true;
                }
            }
        }

        io_size = 0;
        if (has_io) {
            io_base = pci_align_down(io_base, PCI_BRIDGE_IO_ALIGN);
            io_limit = pci_align_up(io_limit + 1u, PCI_BRIDGE_IO_ALIGN) - 1u;
            io_size = io_limit - io_base + 1u;
        }
        mem_size = 0;
        if (has_mem) {
            mem_base = pci_align_down(mem_base, PCI_BRIDGE_MEM_ALIGN);
            mem_limit =
                pci_align_up(mem_limit + 1u, PCI_BRIDGE_MEM_ALIGN) - 1u;
            mem_size = mem_limit - mem_base + 1u;
        }
        pref_size = 0;
        if (has_pref) {
            pref_base = pci_align_down(pref_base, PCI_BRIDGE_MEM_ALIGN);
            pref_limit =
                pci_align_up(pref_limit + 1u, PCI_BRIDGE_MEM_ALIGN) - 1u;
            pref_size = pref_limit - pref_base + 1u;
        }

        pci_program_bridge_window(bridge, io_base, io_size, mem_base,
                                  mem_size, pref_base, pref_size);
    }
    return success;
}

bool pci_assign_resources(void)
{
    struct pci_resource_pool io = {
        .base = PCI_RESOURCE_IO_BASE,
        .end = PCI_RESOURCE_IO_BASE + PCI_RESOURCE_IO_SIZE,
        .next = PCI_RESOURCE_IO_BASE,
    };
    struct pci_resource_pool mem = {
        .base = PCI_RESOURCE_MMIO_BASE,
        .end = PCI_RESOURCE_MMIO_BASE + PCI_RESOURCE_MMIO_SIZE / 2u,
        .next = PCI_RESOURCE_MMIO_BASE,
    };
    struct pci_resource_pool pref = {
        .base = PCI_RESOURCE_MMIO_BASE + PCI_RESOURCE_MMIO_SIZE / 2u,
        .end = PCI_RESOURCE_MMIO_BASE + PCI_RESOURCE_MMIO_SIZE,
        .next = PCI_RESOURCE_MMIO_BASE + PCI_RESOURCE_MMIO_SIZE / 2u,
    };
    bool success = true;

    /*
     * Preserve firmware assignments for root-bus devices, but fill in any
     * BAR the firmware left unprogrammed. Bound drivers must never see their
     * BAR move underneath them.
     */
    for (uint32_t i = 0; i < device_count; i++) {
        struct pci_device *device = &devices[i];

        if (!device->used) {
            continue;
        }
        if (device->parent_bridge == NULL &&
            !pci_assign_missing_device_bars(device, &io, &mem, &pref)) {
            success = false;
        }
    }

    /*
     * A bridge whose windows do not cover its children (or whose children
     * still have unassigned BARs) is rebuilt from the root pools. This is
     * also the path that repairs firmware that left a bridge unconfigured.
     */
    for (uint32_t i = 0; i < device_count; i++) {
        struct pci_device *bridge = &devices[i];

        if (!bridge->used) {
            continue;
        }
        if (bridge->parent_bridge != NULL || !bridge->bridge.present) {
            continue;
        }
        if (!pci_bridge_subtree_valid(bridge) &&
            !pci_reassign_subtree(bridge, &io, &mem, &pref)) {
            success = false;
        }
    }

    if (!pci_program_bridge_windows()) {
        success = false;
    }
    return success;
}

uint32_t pci_bridge_count(void)
{
    uint32_t count = 0;

    for (uint32_t i = 0; i < device_count; i++) {
        if (devices[i].used && devices[i].bridge.present) {
            count++;
        }
    }
    return count;
}

uint32_t pci_bus_count(void)
{
    bool seen[PCI_MAX_BUSES] = {false};
    uint32_t count = 0;

    for (uint32_t i = 0; i < device_count; i++) {
        uint8_t bus = devices[i].address.bus;

        if (!devices[i].used) {
            continue;
        }
        if (!seen[bus]) {
            seen[bus] = true;
            count++;
        }
    }
    return count;
}

struct pci_device *pci_bridge_for_device(const struct pci_device *device)
{
    return device != NULL ? device->parent_bridge : NULL;
}

bool pci_legacy_route_info(const struct pci_device *device,
                           struct pci_legacy_route *route)
{
    const struct pci_device *current;
    uint8_t pin;

    if (device == NULL || route == NULL || device->irq_pin == 0 ||
        device->irq_pin > 4u) {
        return false;
    }

    memset(route, 0, sizeof(*route));
    pin = (uint8_t)(device->irq_pin - 1u);
    current = device;
    for (;;) {
        const struct pci_device *parent = current->parent_bridge;
        uint8_t bus = parent != NULL ? parent->bridge.secondary_bus : 0u;
        struct acpi_pci_route_info info;

        if (acpi_pci_route_lookup_bus(bus, current->address.slot,
                                      current->address.function, pin,
                                      &info)) {
            route->gsi = info.gsi;
            route->active_low = info.active_low;
            route->level_triggered = info.level_triggered;
            route->source = info.source;
            route->bus = bus;
            route->slot = current->address.slot;
            route->function = current->address.function;
            route->pin = pin;
            return true;
        }
        if (parent == NULL) {
            break;
        }
        pin = (uint8_t)((pin + current->address.slot) % 4u);
        current = parent;
    }

    route->gsi = acpi_pci_swizzle_gsi(pin, current->address.slot,
                                      device->irq_line);
    route->active_low = false;
    route->level_triggered = true;
    route->source = ACPI_PCI_ROUTE_SWIZZLE;
    route->bus = 0;
    route->slot = current->address.slot;
    route->function = current->address.function;
    route->pin = pin;
    return true;
}

bool pci_legacy_route(const struct pci_device *device, uint32_t *gsi,
                      bool *active_low, bool *level_triggered)
{
    struct pci_legacy_route route;

    if (gsi == NULL || active_low == NULL || level_triggered == NULL ||
        !pci_legacy_route_info(device, &route)) {
        return false;
    }
    *gsi = route.gsi;
    *active_low = route.active_low;
    *level_triggered = route.level_triggered;
    return true;
}

void pci_resource_report(void)
{
    pr_info("pci: resources mmio=[0x%llx-0x%llx] io=[0x%x-0x%x] buses=%u bridges=%u",
            (unsigned long long)PCI_RESOURCE_MMIO_BASE,
            (unsigned long long)(PCI_RESOURCE_MMIO_BASE +
                                 PCI_RESOURCE_MMIO_SIZE - 1u),
            (unsigned int)PCI_RESOURCE_IO_BASE,
            (unsigned int)(PCI_RESOURCE_IO_BASE + PCI_RESOURCE_IO_SIZE - 1u),
            (unsigned int)pci_bus_count(),
            (unsigned int)pci_bridge_count());

    for (uint32_t i = 0; i < device_count; i++) {
        const struct pci_device *bridge = &devices[i];

        if (!bridge->used || !bridge->bridge.present) {
            continue;
        }
        pr_info("pci: bridge [%u] %02x:%02x.%u secondary=%u subordinate=%u io=[0x%x-0x%x] mem=[0x%x-0x%x] pref=[0x%llx-0x%llx]",
                i, bridge->address.bus, bridge->address.slot,
                bridge->address.function, bridge->bridge.secondary_bus,
                bridge->bridge.subordinate_bus, bridge->bridge.io_base,
                bridge->bridge.io_limit, bridge->bridge.mem_base,
                bridge->bridge.mem_limit,
                (unsigned long long)bridge->bridge.pref_base,
                (unsigned long long)bridge->bridge.pref_limit);
    }
}

static uint16_t pci_slot_control_offset(const struct pci_device *device)
{
    return (uint16_t)(device->pcie.capability + 0x18u);
}

static uint16_t pci_slot_status_offset(const struct pci_device *device)
{
    return (uint16_t)(device->pcie.capability + 0x1Au);
}

static void pci_delay_ms(uint32_t milliseconds)
{
    uint64_t frequency = boot_tsc_frequency();
    uint64_t cycles = (frequency / 1000u) * milliseconds;
    uint64_t start = cpu_read_tsc();

    if (frequency == 0) {
        for (uint32_t i = 0; i < milliseconds * 100000u; i++) {
            cpu_relax();
        }
        return;
    }
    while (cpu_read_tsc() - start < cycles) {
        cpu_relax();
    }
}

static bool pci_slot_wait_command_complete(struct pci_device *device)
{
    uint16_t status_offset = pci_slot_status_offset(device);

    for (uint32_t attempt = 0; attempt < 100000u; attempt++) {
        uint16_t status = pci_config_read16(device, status_offset);

        if ((status & PCIE_SLOT_STATUS_CC) != 0) {
            pci_config_write16(device, status_offset,
                               PCIE_SLOT_STATUS_CC);
            return true;
        }
        cpu_relax();
    }
    return false;
}

static bool pci_slot_set_power(struct pci_device *device, bool on)
{
    uint16_t control_offset = pci_slot_control_offset(device);
    uint16_t control = pci_config_read16(device, control_offset);

    control &= (uint16_t)~(PCIE_SLOT_CONTROL_PIC |
                           PCIE_SLOT_CONTROL_PCC);
    if (on) {
        control |= PCIE_SLOT_CONTROL_PIC_ON;
    } else {
        control |= PCIE_SLOT_CONTROL_PIC_OFF |
                   PCIE_SLOT_CONTROL_PCC;
    }
    pci_config_write16(device, control_offset, control);
    device->pcie.slot_control = control;
    return pci_slot_wait_command_complete(device);
}

static struct pci_device *pci_lookup_address(uint8_t bus, uint8_t slot,
                                             uint8_t function)
{
    for (uint32_t i = 0; i < device_count; i++) {
        if (devices[i].used && devices[i].address.bus == bus &&
            devices[i].address.slot == slot &&
            devices[i].address.function == function) {
            return &devices[i];
        }
    }
    return NULL;
}

static void pci_remove_device(struct pci_device *device)
{
    if (device == NULL || !device->used) {
        return;
    }
    if (device->driver != NULL) {
        (void)pci_unbind_device(device);
    }
    if (pci_msi_enabled(device)) {
        pci_msi_disable(device);
    }
    if (device->iommu_domain != NULL) {
        if (device->iommu_domain == iommu_identity_domain()) {
            if (device->iommu_domain->attached > 0) {
                device->iommu_domain->attached--;
            }
        } else {
            (void)iommu_detach(device);
        }
    }
    device->used = false;
    device->driver = NULL;
    device->driver_data = NULL;
    device->iommu_domain = NULL;
    device->irte_handle = -1;
}

static void pci_remove_bus_devices_depth(uint8_t bus, uint32_t depth)
{
    if (depth > 8u) {
        return;
    }
    for (uint32_t i = 0; i < device_count; i++) {
        struct pci_device *device = &devices[i];

        if (!device->used || device->address.bus != bus ||
            !device->bridge.present ||
            device->bridge.secondary_bus == 0 ||
            device->bridge.secondary_bus == bus) {
            continue;
        }
        pci_remove_bus_devices_depth(device->bridge.secondary_bus,
                                     depth + 1u);
    }
    for (uint32_t i = 0; i < device_count; i++) {
        if (devices[i].used && devices[i].address.bus == bus) {
            pci_remove_device(&devices[i]);
        }
    }
}

static void pci_remove_bus_devices(uint8_t bus)
{
    pci_remove_bus_devices_depth(bus, 0);
}

static bool pci_assign_device_in_bridge_window(struct pci_device *device)
{
    struct pci_device *bridge = device->parent_bridge;
    struct pci_resource_pool io;
    struct pci_resource_pool mem;
    struct pci_resource_pool pref;
    bool assigned;

    if (bridge == NULL || !bridge->bridge.present) {
        return false;
    }
    io = (struct pci_resource_pool){
        .base = bridge->bridge.io_base,
        .end = (uint64_t)bridge->bridge.io_limit + 1u,
        .next = bridge->bridge.io_base,
    };
    mem = (struct pci_resource_pool){
        .base = bridge->bridge.mem_base,
        .end = (uint64_t)bridge->bridge.mem_limit + 1u,
        .next = bridge->bridge.mem_base,
    };
    pref = (struct pci_resource_pool){
        .base = bridge->bridge.pref_base,
        .end = bridge->bridge.pref_limit + 1u,
        .next = bridge->bridge.pref_base,
    };

    pci_alloc_owner = device;
    pci_alloc_bridge = bridge;
    assigned = pci_assign_device_bars(device, &io, &mem, &pref);
    pci_alloc_owner = NULL;
    pci_alloc_bridge = NULL;
    return assigned;
}

static bool pci_scan_bus_devices(uint8_t bus, struct pci_device *parent,
                                 uint32_t depth)
{
    bool added = false;

    if (depth > 8u) {
        return false;
    }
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
        uint8_t functions = 1u;

        if (vendor == PCI_VENDOR_INVALID) {
            continue;
        }
        header_type = pci_read8_raw(&address, 0x0Eu, ecam_available);
        if ((header_type & PCI_HEADER_TYPE_MULTIFUNCTION) != 0) {
            functions = 8u;
        }
        for (uint8_t function = 0; function < functions; function++) {
            struct pci_address function_address = {
                .bus = bus,
                .slot = slot,
                .function = function,
            };
            struct pci_device *device;

            if (function != 0 &&
                (uint16_t)(pci_read32_raw(&function_address, 0x00u,
                                          ecam_available) &
                           0xFFFFu) == PCI_VENDOR_INVALID) {
                continue;
            }
            device = pci_lookup_address(bus, slot, function);
            if (device == NULL) {
                device = pci_add_device(bus, slot, function, parent);
                if (device != NULL) {
                    added = true;
                }
            }
            if (device == NULL) {
                continue;
            }
            if (device->bridge.present &&
                device->bridge.secondary_bus != 0 &&
                device->bridge.secondary_bus != bus &&
                pci_scan_bus_devices(device->bridge.secondary_bus, device,
                                     depth + 1u)) {
                added = true;
            }
        }
    }
    return added;
}

bool pci_rescan_bus(uint8_t bus)
{
    struct pci_device *parent = NULL;
    bool added;

    for (uint32_t i = 0; i < device_count; i++) {
        if (devices[i].used && devices[i].bridge.present &&
            devices[i].bridge.secondary_bus == bus) {
            parent = &devices[i];
            break;
        }
    }

    /*
     * Drop devices that no longer respond before walking the bus. This is
     * what makes a rescan after a secondary-bus reset idempotent.
     */
    for (uint32_t i = 0; i < device_count; i++) {
        struct pci_device *device = &devices[i];

        if (!device->used || device->address.bus != bus) {
            continue;
        }
        if ((uint16_t)(pci_read32_raw(&device->address, 0x00u,
                                      ecam_available) &
                       0xFFFFu) == PCI_VENDOR_INVALID) {
            pci_remove_device(device);
        }
    }

    added = pci_scan_bus_devices(bus, parent, 0);
    for (uint32_t i = 0; i < device_count; i++) {
        struct pci_device *device = &devices[i];

        if (!device->used || device->address.bus != bus ||
            device->driver != NULL || device->parent_bridge == NULL) {
            continue;
        }
        for (uint8_t bar = 0; bar < PCI_MAX_BARS; bar++) {
            if (device->bars[bar].present &&
                device->bars[bar].address == 0) {
                (void)pci_assign_device_in_bridge_window(device);
                break;
            }
        }
    }
    if (added) {
        /*
         * A hot-added device may need a larger bridge window than the one
         * configured at boot. Re-run the full allocator so the root port
         * window grows to cover its new child instead of trying to squeeze
         * the BAR into a zero-sized window.
         */
        (void)pci_assign_resources();
        (void)pci_bind_all();
    }
    return added;
}

bool pci_hotplug_supported(const struct pci_device *device)
{
    return device != NULL && device->used && device->pcie.present &&
           device->pcie.slot_implemented &&
           (device->pcie.slot_capability & PCIE_SLOT_CAP_HPC) != 0;
}

static void pci_hotplug_init(void)
{
    for (uint32_t i = 0; i < device_count; i++) {
        struct pci_device *device = &devices[i];
        uint16_t control_offset;
        uint16_t control;
        uint16_t status_offset;
        uint16_t status;

        if (!pci_hotplug_supported(device)) {
            continue;
        }
        control_offset = pci_slot_control_offset(device);
        control = pci_config_read16(device, control_offset);
        control |= PCIE_SLOT_CONTROL_ABPE |
                   PCIE_SLOT_CONTROL_PDCE |
                   PCIE_SLOT_CONTROL_CCIE |
                   PCIE_SLOT_CONTROL_HPIE;
        pci_config_write16(device, control_offset, control);
        device->pcie.slot_control = control;

        status_offset = pci_slot_status_offset(device);
        status = pci_config_read16(device, status_offset);
        pci_config_write16(device, status_offset,
                           status & (PCIE_SLOT_STATUS_ABP |
                                     PCIE_SLOT_STATUS_PDC |
                                     PCIE_SLOT_STATUS_CC));
        device->pcie.slot_status = status;
        pr_info("m10: hotplug port %02x:%02x.%u secondary=%u slot_cap=0x%x control=0x%x status=0x%x",
                device->address.bus, device->address.slot,
                device->address.function, device->bridge.secondary_bus,
                (unsigned int)device->pcie.slot_capability,
                (unsigned int)control, (unsigned int)status);
    }
}

uint32_t pci_hotplug_poll(void)
{
    uint32_t events = PCI_HOTPLUG_EVENT_NONE;

    for (uint32_t i = 0; i < device_count; i++) {
        struct pci_device *port = &devices[i];
        uint16_t status_offset;
        uint16_t status;

        if (!pci_hotplug_supported(port)) {
            continue;
        }
        status_offset = pci_slot_status_offset(port);
        status = pci_config_read16(port, status_offset);
        port->pcie.slot_status = status;

        if ((status & PCIE_SLOT_STATUS_PDC) != 0) {
            pci_config_write16(port, status_offset,
                               PCIE_SLOT_STATUS_PDC |
                                   PCIE_SLOT_STATUS_ABP);
            if ((status & PCIE_SLOT_STATUS_PDS) != 0) {
                (void)pci_slot_set_power(port, true);
                if (port->bridge.secondary_bus != 0) {
                    (void)pci_rescan_bus(port->bridge.secondary_bus);
                }
                events |= PCI_HOTPLUG_EVENT_ADDED;
                pr_info("m10: hotplug port %02x:%02x.%u add event",
                        port->address.bus, port->address.slot,
                        port->address.function);
            } else {
                if (port->bridge.secondary_bus != 0) {
                    pci_remove_bus_devices(port->bridge.secondary_bus);
                }
                events |= PCI_HOTPLUG_EVENT_REMOVED;
                pr_info("m10: hotplug port %02x:%02x.%u remove event",
                        port->address.bus, port->address.slot,
                        port->address.function);
            }
            continue;
        }

        if ((status & PCIE_SLOT_STATUS_ABP) != 0) {
            pci_config_write16(port, status_offset,
                               PCIE_SLOT_STATUS_ABP);
            (void)pci_slot_set_power(port, false);
            pci_delay_ms(2u);
            status = pci_config_read16(port, status_offset);
            pci_config_write16(port, status_offset,
                               status & (PCIE_SLOT_STATUS_ABP |
                                         PCIE_SLOT_STATUS_PDC |
                                         PCIE_SLOT_STATUS_CC));
            if (port->bridge.secondary_bus != 0) {
                pci_remove_bus_devices(port->bridge.secondary_bus);
            }
            events |= PCI_HOTPLUG_EVENT_REMOVED;
            pr_info("m10: hotplug port %02x:%02x.%u removal request completed",
                    port->address.bus, port->address.slot,
                    port->address.function);
        }
    }
    return events;
}

static void pci_aer_init_device(struct pci_device *device)
{
    uint16_t device_control;
    uint32_t root_command;

    if (!device->aer.present || !device->pcie.present) {
        return;
    }
    device_control =
        pci_config_read16(device, (uint16_t)(device->pcie.capability +
                                             PCI_EXP_DEVCTL));
    device_control |= PCI_EXP_DEVCTL_CERE |
                      PCI_EXP_DEVCTL_NFERE |
                      PCI_EXP_DEVCTL_FERE |
                      PCI_EXP_DEVCTL_URRE;
    pci_config_write16(device,
                       (uint16_t)(device->pcie.capability +
                                  PCI_EXP_DEVCTL),
                       device_control);
    if (device->pcie.device_type == PCIE_TYPE_ROOT_PORT ||
        device->pcie.device_type == PCIE_TYPE_DOWNSTREAM_PORT) {
        root_command =
            pci_config_read32(device,
                              (uint16_t)(device->aer.capability +
                                         PCI_ERR_ROOT_COMMAND));
        root_command |= PCI_ERR_ROOT_COR_EN |
                        PCI_ERR_ROOT_NONFATAL_EN |
                        PCI_ERR_ROOT_FATAL_EN;
        pci_config_write32(device,
                           (uint16_t)(device->aer.capability +
                                      PCI_ERR_ROOT_COMMAND),
                           root_command);
    }
    pci_aer_clear(device);
    pr_info("m10: aer device %02x:%02x.%u cap=0x%x severity=0x%x",
            device->address.bus, device->address.slot,
            device->address.function, (unsigned int)device->aer.capability,
            (unsigned int)device->aer.uncorrectable_severity);
}

static void pci_aer_init(void)
{
    for (uint32_t i = 0; i < device_count; i++) {
        if (devices[i].used) {
            pci_aer_init_device(&devices[i]);
        }
    }
}

bool pci_aer_supported(const struct pci_device *device)
{
    return device != NULL && device->used && device->aer.present;
}

bool pci_aer_status(const struct pci_device *device,
                    uint32_t *correctable, uint32_t *uncorrectable)
{
    if (device == NULL || !device->aer.present) {
        return false;
    }
    if (correctable != NULL) {
        *correctable =
            pci_config_read32(device,
                              (uint16_t)(device->aer.capability +
                                         PCI_ERR_COR_STATUS));
    }
    if (uncorrectable != NULL) {
        *uncorrectable =
            pci_config_read32(device,
                              (uint16_t)(device->aer.capability +
                                         PCI_ERR_UNCOR_STATUS));
    }
    return true;
}

void pci_aer_clear(struct pci_device *device)
{
    uint32_t correctable;
    uint32_t uncorrectable;
    uint16_t device_status;

    if (device == NULL || !device->aer.present) {
        return;
    }
    if (pci_aer_status(device, &correctable, &uncorrectable)) {
        if (correctable != 0) {
            pci_config_write32(device,
                               (uint16_t)(device->aer.capability +
                                          PCI_ERR_COR_STATUS),
                               correctable);
        }
        if (uncorrectable != 0) {
            pci_config_write32(device,
                               (uint16_t)(device->aer.capability +
                                          PCI_ERR_UNCOR_STATUS),
                               uncorrectable);
        }
    }
    if (device->pcie.present) {
        device_status =
            pci_config_read16(device,
                              (uint16_t)(device->pcie.capability + 0x0Au));
        device_status &= (uint16_t)(PCI_EXP_DEVSTA_CED |
                                    PCI_EXP_DEVSTA_NFED |
                                    PCI_EXP_DEVSTA_FED |
                                    PCI_EXP_DEVSTA_URD);
        if (device_status != 0) {
            pci_config_write16(device,
                               (uint16_t)(device->pcie.capability + 0x0Au),
                               device_status);
        }
    }
    {
        uint32_t root_status =
            pci_config_read32(device,
                              (uint16_t)(device->aer.capability +
                                         PCI_ERR_ROOT_STATUS));
        root_status &= PCI_ERR_ROOT_REPORT_MASK;
        if (root_status != 0) {
            pci_config_write32(device,
                               (uint16_t)(device->aer.capability +
                                          PCI_ERR_ROOT_STATUS),
                               root_status);
        }
    }
}

uint32_t pci_aer_poll(void)
{
    uint32_t events = 0;

    for (uint32_t i = 0; i < device_count; i++) {
        uint32_t correctable = 0;
        uint32_t uncorrectable = 0;

        if (!devices[i].used || !devices[i].aer.present) {
            continue;
        }
        if (pci_aer_status(&devices[i], &correctable, &uncorrectable)) {
            if (correctable != 0) {
                events |= PCI_AER_EVENT_CORRECTABLE;
            }
            if (uncorrectable != 0) {
                events |= PCI_AER_EVENT_UNCORRECTABLE;
            }
        }
    }
    return events;
}

bool pci_aer_recover(struct pci_device *device)
{
    uint32_t correctable = 0;
    uint32_t uncorrectable = 0;
    bool had_uncorrectable;

    if (device == NULL || !device->aer.present ||
        !pci_aer_status(device, &correctable, &uncorrectable)) {
        return false;
    }
    had_uncorrectable = uncorrectable != 0;
    pr_info("m10: aer recover %02x:%02x.%u cor=0x%x uncor=0x%x",
            device->address.bus, device->address.slot,
            device->address.function, (unsigned int)correctable,
            (unsigned int)uncorrectable);
    pci_aer_clear(device);

    if (had_uncorrectable && device->bridge.present) {
        uint16_t bridge_control =
            pci_config_read16(device, PCI_BRIDGE_CONTROL);
        uint8_t secondary = device->bridge.secondary_bus;

        pci_config_write16(device, PCI_BRIDGE_CONTROL,
                           (uint16_t)(bridge_control |
                                      PCI_BRIDGE_CTRL_RESET));
        pci_delay_ms(20u);
        pci_config_write16(device, PCI_BRIDGE_CONTROL,
                           (uint16_t)(bridge_control &
                                      ~PCI_BRIDGE_CTRL_RESET));
        pci_delay_ms(20u);

        if (secondary != 0) {
            pci_remove_bus_devices(secondary);
            (void)pci_rescan_bus(secondary);
        }
    }
    pci_aer_clear(device);
    if (!pci_aer_status(device, &correctable, &uncorrectable)) {
        return false;
    }
    return correctable == 0 && uncorrectable == 0;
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
    memset(bus_seen, 0, sizeof(bus_seen));

    pci_parse_mcfg();
    pci_scan_bus(0, NULL, true);

    /*
     * Some firmware leaves a bridge's secondary bus unprogrammed. A flat
     * fallback over the buses the hierarchy did not reach preserves the M8
     * enumeration behavior without duplicating devices on visited buses.
     */
    for (uint32_t bus = 0; bus < PCI_MAX_BUSES; bus++) {
        if (!bus_seen[bus]) {
            pci_scan_bus((uint8_t)bus, NULL, false);
        }
    }

    (void)acpi_pci_routing_init();
    if (!pci_assign_resources()) {
        pr_warn("pci: resource assignment incomplete");
    }
    pci_hotplug_init();
    pci_aer_init();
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
    if (index >= device_count || !devices[index].used) {
        return NULL;
    }
    return &devices[index];
}

struct pci_device *pci_find(uint16_t vendor_id, uint16_t device_id)
{
    for (uint32_t i = 0; i < device_count; i++) {
        if (devices[i].used &&
            devices[i].vendor_id == vendor_id &&
            devices[i].device_id == device_id) {
            return &devices[i];
        }
    }
    return NULL;
}

struct pci_device *pci_find_class(uint8_t class_code, uint8_t subclass)
{
    for (uint32_t i = 0; i < device_count; i++) {
        if (devices[i].used &&
            devices[i].class_code == class_code &&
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
    uint32_t message_address;
    uint32_t message_data;
    int handle = -1;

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

    if (iommu_ir_enabled()) {
        handle = iommu_ir_alloc(vector, destination_apic_id);
        if (handle < 0) {
            return false;
        }
        message_address = 0xFEE00000u | ((uint32_t)handle << 5) | (1u << 4);
        message_data = 0;
    } else {
        message_address =
            0xFEE00000u | ((destination_apic_id & 0xFFu) << 12);
        message_data = vector;
    }

    if (device->irte_handle >= 0 && device->irte_handle != handle) {
        (void)iommu_ir_free(device->irte_handle);
        device->irte_handle = -1;
    }

    for (uint32_t i = 0; i < device->msix.table_size; i++) {
        entry = (volatile uint32_t *)(table + device->msix.table_offset +
                                      i * 16u);
        entry[0] = message_address;
        entry[1] = 0;
        entry[2] = message_data;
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
    device->irq_vector = vector;
    device->irte_handle = handle;
    (void)irq_bind_msi(vector, device, true, destination_apic_id);
    return true;
}

bool pci_msi_enable(struct pci_device *device, uint8_t vector,
                    uint32_t destination_apic_id)
{
    uint16_t control;
    uint16_t command;
    uint16_t offset;
    uint32_t message_address;
    uint32_t message_data;
    int handle = -1;

    if (device == NULL || !device->msi.present) {
        return false;
    }

    if (iommu_ir_enabled()) {
        handle = iommu_ir_alloc(vector, destination_apic_id);
        if (handle < 0) {
            return false;
        }
        message_address = 0xFEE00000u | ((uint32_t)handle << 5) | (1u << 4);
        message_data = 0;
    } else {
        message_address =
            0xFEE00000u | ((destination_apic_id & 0xFFu) << 12);
        message_data = vector;
    }

    if (device->irte_handle >= 0 && device->irte_handle != handle) {
        (void)iommu_ir_free(device->irte_handle);
        device->irte_handle = -1;
    }

    pci_config_write32(device, (uint16_t)(device->msi.capability + 4u),
                       message_address);
    if (device->msi.is_64bit) {
        pci_config_write32(device, (uint16_t)(device->msi.capability + 8u),
                           0);
        pci_config_write32(device, (uint16_t)(device->msi.capability + 12u),
                           message_data);
        if (device->msi.per_vector_mask) {
            pci_config_write32(device,
                               (uint16_t)(device->msi.capability + 16u), 0);
        }
    } else {
        pci_config_write32(device, (uint16_t)(device->msi.capability + 8u),
                           message_data);
        if (device->msi.per_vector_mask) {
            pci_config_write32(device,
                               (uint16_t)(device->msi.capability + 12u), 0);
        }
    }

    offset = (uint16_t)(device->msi.capability + 2u);
    control = pci_config_read16(device, offset);
    control |= 0x0001u;
    pci_config_write16(device, offset, control);

    command = pci_config_read16(device, 0x04u);
    command |= PCI_COMMAND_INTX_DISABLE;
    pci_config_write16(device, 0x04u, command);
    device->command = command;
    device->msi_enabled = true;
    device->msix_enabled = false;
    device->irq_vector = vector;
    device->irte_handle = handle;
    (void)irq_bind_msi(vector, device, false, destination_apic_id);
    return true;
}

bool pci_msi_set_destination(struct pci_device *device,
                             uint32_t destination_apic_id, bool msix)
{
    uint32_t message_address;

    if (device == NULL || destination_apic_id > 0xFFu ||
        (!device->msi_enabled && !device->msix_enabled)) {
        return false;
    }
    if (device->irte_handle >= 0) {
        return iommu_ir_program(device->irte_handle, device->irq_vector,
                                destination_apic_id);
    }
    if (msix) {
        volatile uint8_t *table;
        uint64_t table_size;

        if (!device->msix.present || device->msix.table_bar >= PCI_MAX_BARS ||
            !pci_map_bar(device, device->msix.table_bar,
                         (volatile void **)&table, &table_size)) {
            return false;
        }
        if (device->msix.table_offset > table_size ||
            (uint64_t)device->msix.table_size * 16u >
                table_size - device->msix.table_offset) {
            return false;
        }
        message_address = 0xFEE00000u |
                          ((destination_apic_id & 0xFFu) << 12);
        for (uint32_t i = 0; i < device->msix.table_size; i++) {
            volatile uint32_t *entry =
                (volatile uint32_t *)(table + device->msix.table_offset +
                                      i * 16u);

            entry[0] = message_address;
            entry[1] = 0;
        }
        memory_barrier();
        return true;
    }
    if (!device->msi.present) {
        return false;
    }
    message_address = 0xFEE00000u | ((destination_apic_id & 0xFFu) << 12);
    pci_config_write32(device, (uint16_t)(device->msi.capability + 4u),
                       message_address);
    if (device->msi.is_64bit) {
        pci_config_write32(device, (uint16_t)(device->msi.capability + 8u), 0);
    }
    return true;
}

void pci_msi_disable(struct pci_device *device)
{
    uint16_t control;
    uint16_t command;

    if (device == NULL) {
        return;
    }

    if (device->irq_vector != 0u) {
        irq_unbind_msi(device->irq_vector);
        device->irq_vector = 0;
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
    if (device->irte_handle >= 0) {
        (void)iommu_ir_free(device->irte_handle);
        device->irte_handle = -1;
    }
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
        if (devices[i].used && devices[i].driver == driver) {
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
        if (devices[i].used && devices[i].driver == NULL &&
            pci_bind_device(&devices[i])) {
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
    uint32_t used = 0;

    for (uint32_t i = 0; i < device_count; i++) {
        if (devices[i].used) {
            used++;
        }
    }
    pr_info("pci: devices=%u used=%u ecam=%u drivers=%u buses=%u bridges=%u",
            (unsigned int)device_count, (unsigned int)used,
            ecam_available ? 1u : 0u, (unsigned int)driver_count,
            (unsigned int)pci_bus_count(), (unsigned int)pci_bridge_count());
    for (uint32_t i = 0; i < device_count; i++) {
        const struct pci_device *device = &devices[i];
        const char *driver = pci_driver_name(device);

        if (!device->used) {
            continue;
        }
        pr_info("pci: [%u] %02x:%02x.%u vendor=0x%04x device=0x%04x class=0x%02x:%02x driver=%s",
                i, device->address.bus, device->address.slot,
                device->address.function, device->vendor_id,
                device->device_id, device->class_code, device->subclass,
                driver != NULL ? driver : "none");
    }
    pci_resource_report();
}
