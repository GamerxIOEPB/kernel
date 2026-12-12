#ifndef KERNEL_PCI_H
#define KERNEL_PCI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/acpi_pci.h>

#define PCI_MAX_DEVICES 64u
#define PCI_MAX_DRIVERS 16u
#define PCI_MAX_BARS 6u
#define PCI_MAX_BUSES 256u
#define PCI_CONFIG_SPACE_SIZE 4096u
#define PCI_VENDOR_INVALID 0xFFFFu

#define PCI_RESOURCE_MMIO_BASE 0x00000000C0000000ull
#define PCI_RESOURCE_MMIO_SIZE 0x10000000ull
#define PCI_RESOURCE_IO_BASE   0x00001000u
#define PCI_RESOURCE_IO_SIZE   0x0000E000u

#define PCI_COMMAND_IO          0x0001u
#define PCI_COMMAND_MEMORY      0x0002u
#define PCI_COMMAND_BUS_MASTER  0x0004u
#define PCI_COMMAND_INTX_DISABLE 0x0400u

#define PCI_STATUS_CAPABILITIES 0x0010u

#define PCI_CAP_ID_MSI  0x05u
#define PCI_CAP_ID_MSIX 0x11u
#define PCI_CAP_ID_VENDOR 0x09u
#define PCI_CAP_ID_PCIE 0x10u

#define PCI_EXT_CAP_ID_AER 0x0001u

#define PCIE_TYPE_ROOT_PORT       4u
#define PCIE_TYPE_DOWNSTREAM_PORT 6u

#define PCIE_SLOT_STATUS_ABP  0x0001u
#define PCIE_SLOT_STATUS_PDC  0x0008u
#define PCIE_SLOT_STATUS_CC   0x0010u
#define PCIE_SLOT_STATUS_PDS  0x0040u

#define PCIE_SLOT_CAP_HPC     0x0040u

#define PCIE_SLOT_CONTROL_ABPE 0x0001u
#define PCIE_SLOT_CONTROL_PDCE 0x0008u
#define PCIE_SLOT_CONTROL_CCIE 0x0010u
#define PCIE_SLOT_CONTROL_HPIE 0x0020u
#define PCIE_SLOT_CONTROL_PIC  0x0300u
#define PCIE_SLOT_CONTROL_PIC_ON  0x0100u
#define PCIE_SLOT_CONTROL_PIC_OFF 0x0300u
#define PCIE_SLOT_CONTROL_PCC  0x0400u

#define PCI_EXP_DEVSTA_CED    0x0001u
#define PCI_EXP_DEVSTA_NFED   0x0002u
#define PCI_EXP_DEVSTA_FED    0x0004u
#define PCI_EXP_DEVSTA_URD    0x0008u

#define PCI_ERR_ROOT_COR_EN       0x00000001u
#define PCI_ERR_ROOT_NONFATAL_EN  0x00000002u
#define PCI_ERR_ROOT_FATAL_EN     0x00000004u
#define PCI_ERR_ROOT_MULTI_COR_RCV 0x00000002u
#define PCI_ERR_ROOT_UNCOR_RCV    0x00000004u
#define PCI_ERR_ROOT_MULTI_UNCOR_RCV 0x00000008u
#define PCI_ERR_ROOT_FIRST_FATAL  0x00000010u
#define PCI_ERR_ROOT_REPORT_MASK  0x0000007Fu

#define PCI_HOTPLUG_EVENT_NONE    0u
#define PCI_HOTPLUG_EVENT_ADDED   (1u << 0)
#define PCI_HOTPLUG_EVENT_REMOVED (1u << 1)

#define PCI_AER_EVENT_CORRECTABLE   (1u << 0)
#define PCI_AER_EVENT_UNCORRECTABLE (1u << 1)

#define PCI_HEADER_TYPE_MULTIFUNCTION 0x80u
#define PCI_HEADER_TYPE_MASK          0x7Fu

#define PCI_BAR_TYPE_IO     0x1u
#define PCI_BAR_TYPE_MEMORY 0x0u
#define PCI_BAR_MEMORY_TYPE_MASK 0x6u
#define PCI_BAR_MEMORY_TYPE_64   0x4u

#define PCI_MMIO_WINDOW_BASE 0xffffd00000000000ull
#define PCI_MMIO_WINDOW_SIZE 0x08000000ull

struct pci_address {
    uint8_t bus;
    uint8_t slot;
    uint8_t function;
};

struct pci_bar {
    bool present;
    bool is_io;
    bool is_64bit;
    bool prefetchable;
    uint64_t address;
    uint64_t size;
    volatile uint8_t *mapped;
    uint64_t mapped_size;
};

struct pci_bridge_info {
    bool present;
    uint8_t primary_bus;
    uint8_t secondary_bus;
    uint8_t subordinate_bus;
    uint32_t io_base;
    uint32_t io_limit;
    uint32_t mem_base;
    uint32_t mem_limit;
    uint64_t pref_base;
    uint64_t pref_limit;
};

struct pci_msi_info {
    bool present;
    uint8_t capability;
    bool is_64bit;
    bool per_vector_mask;
};

struct pci_msix_info {
    bool present;
    uint8_t capability;
    uint16_t table_size;
    uint8_t table_bar;
    uint32_t table_offset;
    uint8_t pba_bar;
    uint32_t pba_offset;
};

struct pci_pcie_info {
    bool present;
    uint8_t capability;
    uint8_t device_type;
    bool slot_implemented;
    uint16_t slot_capability;
    uint16_t slot_control;
    uint16_t slot_status;
};

struct pci_aer_info {
    bool present;
    uint16_t capability;
    uint32_t uncorrectable_severity;
};

struct iommu_domain;

struct pci_driver;

struct pci_device {
    bool used;
    struct pci_address address;
    uint16_t vendor_id;
    uint16_t device_id;
    uint16_t subsystem_vendor_id;
    uint16_t subsystem_device_id;
    uint8_t revision;
    uint8_t programming_interface;
    uint8_t subclass;
    uint8_t class_code;
    uint8_t header_type;
    uint8_t irq_line;
    uint8_t irq_pin;
    uint16_t command;
    uint16_t status;
    struct pci_bar bars[PCI_MAX_BARS];
    struct pci_bridge_info bridge;
    struct pci_device *parent_bridge;
    struct pci_msi_info msi;
    struct pci_msix_info msix;
    struct pci_pcie_info pcie;
    struct pci_aer_info aer;
    bool ecam;
    bool msix_enabled;
    bool msi_enabled;
    uint8_t irq_vector;
    int irte_handle;
    struct iommu_domain *iommu_domain;
    const struct pci_driver *driver;
    void *driver_data;
};

struct pci_driver {
    const char *name;
    bool (*match)(const struct pci_device *device);
    bool (*probe)(struct pci_device *device);
    void (*remove)(struct pci_device *device);
};

void pci_init(void);
void pci_report(void);

bool pci_ecam_available(void);
uint32_t pci_count(void);
uint32_t pci_bridge_count(void);
uint32_t pci_bus_count(void);
struct pci_device *pci_get(uint32_t index);
struct pci_device *pci_find(uint16_t vendor_id, uint16_t device_id);
struct pci_device *pci_find_class(uint8_t class_code, uint8_t subclass);
struct pci_device *pci_bridge_for_device(const struct pci_device *device);

struct pci_legacy_route {
    uint32_t gsi;
    bool active_low;
    bool level_triggered;
    enum acpi_pci_route_source source;
    uint8_t bus;
    uint8_t slot;
    uint8_t function;
    uint8_t pin;
};

bool pci_legacy_route(const struct pci_device *device, uint32_t *gsi,
                      bool *active_low, bool *level_triggered);
bool pci_legacy_route_info(const struct pci_device *device,
                           struct pci_legacy_route *route);
bool pci_assign_resources(void);
bool pci_program_bridge_windows(void);
void pci_resource_report(void);

uint8_t pci_config_read8(const struct pci_device *device, uint16_t offset);
uint16_t pci_config_read16(const struct pci_device *device, uint16_t offset);
uint32_t pci_config_read32(const struct pci_device *device, uint16_t offset);
uint32_t pci_config_read32_legacy(const struct pci_device *device,
                                  uint16_t offset);
bool pci_config_write8(struct pci_device *device, uint16_t offset,
                       uint8_t value);
bool pci_config_write16(struct pci_device *device, uint16_t offset,
                        uint16_t value);
bool pci_config_write32(struct pci_device *device, uint16_t offset,
                        uint32_t value);

bool pci_enable_device(struct pci_device *device);
bool pci_map_bar(struct pci_device *device, uint8_t bar,
                 volatile void **mapped, uint64_t *size);

bool pci_msi_enable(struct pci_device *device, uint8_t vector,
                    uint32_t destination_apic_id);
bool pci_msix_enable(struct pci_device *device, uint8_t vector,
                     uint32_t destination_apic_id);
bool pci_msi_set_destination(struct pci_device *device,
                             uint32_t destination_apic_id, bool msix);
void pci_msi_disable(struct pci_device *device);
bool pci_msi_enabled(const struct pci_device *device);

bool pci_register_driver(const struct pci_driver *driver);
bool pci_unregister_driver(const struct pci_driver *driver);
uint32_t pci_driver_count(void);
bool pci_bind_device(struct pci_device *device);
bool pci_unbind_device(struct pci_device *device);
uint32_t pci_bind_all(void);
const char *pci_driver_name(const struct pci_device *device);

bool pci_hotplug_supported(const struct pci_device *device);
uint32_t pci_hotplug_poll(void);
bool pci_rescan_bus(uint8_t bus);

bool pci_aer_supported(const struct pci_device *device);
bool pci_aer_status(const struct pci_device *device,
                    uint32_t *correctable, uint32_t *uncorrectable);
void pci_aer_clear(struct pci_device *device);
uint32_t pci_aer_poll(void);
bool pci_aer_recover(struct pci_device *device);

#endif /* KERNEL_PCI_H */
