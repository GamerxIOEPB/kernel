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

#define ACPI_TABLE_HEADER_LENGTH 36u
#define ACPI_MAX_TABLES 32u
#define ACPI_MAX_TABLE_LENGTH (1024u * 1024u)
#define ACPI_MAX_LAPICS 8u
#define ACPI_MAX_IOAPICS 4u
#define ACPI_MAX_ISOS 16u
#define ACPI_MAX_NMIS 4u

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

struct acpi_table_header {
    char signature[4];
    uint32_t length;
    uint8_t revision;
    uint8_t checksum;
    char oem_id[6];
    char oem_table_id[8];
    uint32_t oem_revision;
    uint32_t creator_id;
    uint32_t creator_revision;
} KERNEL_PACKED;

struct acpi_table_ref {
    char signature[5];
    uint64_t physical;
    const struct acpi_table_header *header;
};

struct acpi_madt_lapic {
    uint8_t acpi_processor_id;
    uint8_t apic_id;
    uint32_t flags;
};

struct acpi_madt_ioapic {
    uint8_t id;
    uint32_t address;
    uint32_t gsi_base;
};

struct acpi_madt_iso {
    uint8_t bus;
    uint8_t source;
    uint32_t gsi;
    uint16_t flags;
};

struct acpi_madt_nmi {
    uint8_t processor_id;
    uint8_t lint;
    uint16_t flags;
};

struct acpi_info {
    bool initialized;
    const struct acpi_rsdp *rsdp;
    uint64_t rsdp_physical;
    bool uses_xsdt;
    uint64_t root_physical;
    const struct acpi_table_header *root_header;
    uint32_t table_count;
    uint32_t invalid_tables;
    struct acpi_table_ref tables[ACPI_MAX_TABLES];

    bool fadt_present;
    bool madt_present;
    bool hpet_present;
    struct acpi_table_ref fadt;
    struct acpi_table_ref madt;
    struct acpi_table_ref hpet;

    uint32_t fadt_revision;
    uint32_t fadt_flags;
    uint16_t pm_timer_port;
    uint8_t pm_timer_length;
    bool pm_timer_32bit;

    uint32_t local_apic_address;
    uint32_t madt_flags;
    uint32_t lapic_count;
    uint32_t enabled_lapic_count;
    uint32_t ioapic_count;
    uint32_t iso_count;
    uint32_t nmi_count;
    uint32_t x2apic_count;
    struct acpi_madt_lapic lapics[ACPI_MAX_LAPICS];
    struct acpi_madt_ioapic ioapics[ACPI_MAX_IOAPICS];
    struct acpi_madt_iso isos[ACPI_MAX_ISOS];
    struct acpi_madt_nmi nmis[ACPI_MAX_NMIS];

    uint32_t hpet_event_timer_block_id;
    uint64_t hpet_address;
    uint32_t hpet_number;
    uint16_t hpet_min_tick;
    uint8_t hpet_page_protection;
};

uint8_t acpi_checksum(const void *data, size_t length);
bool acpi_rsdp_validate(const struct acpi_rsdp *rsdp);

bool acpi_init(void);
void acpi_report(void);
const struct acpi_info *acpi_get_info(void);
const struct acpi_table_ref *acpi_find_table(const char *signature);

#endif /* KERNEL_ACPI_H */
