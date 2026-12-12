#ifndef KERNEL_ACPI_PCI_H
#define KERNEL_ACPI_PCI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ACPI_PCI_MAX_ROUTES 256u

enum acpi_pci_route_source {
    ACPI_PCI_ROUTE_NONE = 0,
    ACPI_PCI_ROUTE_BRIDGE,
    ACPI_PCI_ROUTE_ROOT,
    ACPI_PCI_ROUTE_SWIZZLE,
};

struct acpi_pci_route {
    uint32_t address;
    uint8_t bus;
    uint8_t pin;
    uint32_t gsi;
    bool active_low;
    bool level_triggered;
    enum acpi_pci_route_source source;
    char source_name[5];
    char bridge[5];
};

struct acpi_pci_route_info {
    uint32_t gsi;
    bool active_low;
    bool level_triggered;
    enum acpi_pci_route_source source;
    uint8_t bus;
    uint8_t slot;
    uint8_t function;
    uint8_t pin;
    char source_name[5];
    char bridge[5];
};

bool acpi_pci_routing_init(void);
uint32_t acpi_pci_route_count(void);
uint32_t acpi_pci_bridge_route_count(void);
void acpi_pci_report_routes(void);
bool acpi_pci_route_lookup(uint8_t slot, uint8_t pin, uint32_t *gsi,
                           bool *active_low, bool *level_triggered);
bool acpi_pci_route_lookup_bus(uint8_t bus, uint8_t slot, uint8_t function,
                               uint8_t pin,
                               struct acpi_pci_route_info *info);
bool acpi_pci_route_lookup_root(uint8_t slot, uint8_t function, uint8_t pin,
                                struct acpi_pci_route_info *info);
uint32_t acpi_pci_swizzle_gsi(uint8_t pin, uint8_t slot, uint8_t irq_line);
bool acpi_pci_load_test_aml(const uint8_t *data, uint32_t length);
void acpi_pci_restore_live(void);

#endif /* KERNEL_ACPI_PCI_H */
