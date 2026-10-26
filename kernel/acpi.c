#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/acpi.h>
#include <kernel/string.h>

uint8_t acpi_checksum(const void *data, size_t length)
{
    const uint8_t *bytes = data;
    uint8_t sum = 0;

    for (size_t i = 0; i < length; i++) {
        sum = (uint8_t)(sum + bytes[i]);
    }

    return sum;
}

bool acpi_rsdp_validate(const struct acpi_rsdp *rsdp)
{
    if (rsdp == NULL) {
        return false;
    }

    if (memcmp(rsdp->signature, ACPI_RSDP_SIGNATURE, 8) != 0) {
        return false;
    }

    if (acpi_checksum(rsdp, ACPI_RSDP_MIN_LENGTH) != 0) {
        return false;
    }

    if (rsdp->revision >= 2) {
        if (rsdp->length < ACPI_RSDP_V2_LENGTH || rsdp->length > ACPI_RSDP_MAX_LENGTH) {
            return false;
        }

        if (acpi_checksum(rsdp, rsdp->length) != 0) {
            return false;
        }
    }

    return true;
}
