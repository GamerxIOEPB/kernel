#ifndef KERNEL_ACPI_H
#define KERNEL_ACPI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/compiler.h>

#define ACPI_RSDP_SIGNATURE "RSD PTR "
#define ACPI_RSDP_MIN_LENGTH 20u
#define ACPI_RSDP_V2_LENGTH 36u
#define ACPI_RSDP_MAX_LENGTH 4096u

struct acpi_rsdp {
    char signature[8];
    uint8_t checksum;
    char oem_id[6];
    uint8_t revision;
    uint32_t rsdt_address;
    uint32_t length;
    uint64_t xsdt_address;
    uint8_t extended_checksum;
    uint8_t reserved[3];
} KERNEL_PACKED;

uint8_t acpi_checksum(const void *data, size_t length);
bool acpi_rsdp_validate(const struct acpi_rsdp *rsdp);

#endif /* KERNEL_ACPI_H */
