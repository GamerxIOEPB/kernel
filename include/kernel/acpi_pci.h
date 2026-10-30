#ifndef KERNEL_ACPI_PCI_H
#define KERNEL_ACPI_PCI_H

#include <stdbool.h>
#include <stdint.h>

#define ACPI_PCI_MAX_ROUTES 128u

struct acpi_pci_route {
    uint32_t address;
    uint8_t pin;
    uint32_t gsi;
    bool active_low;
    bool level_triggered;
    char source[5];
};

bool acpi_pci_routing_init(void);
uint32_t acpi_pci_route_count(void);
bool acpi_pci_route_lookup(uint8_t slot, uint8_t pin, uint32_t *gsi,
                           bool *active_low, bool *level_triggered);

#endif /* KERNEL_ACPI_PCI_H */
