#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/acpi.h>
#include <kernel/boot.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/paging.h>
#include <kernel/string.h>

#define ACPI_PHYSICAL_LIMIT 0x100000000ull
#define ACPI_CRITICAL_TABLE_COUNT 1u

_Static_assert(sizeof(struct acpi_rsdp) == ACPI_RSDP_V2_LENGTH,
               "ACPI RSDP v2 layout is wrong");
_Static_assert(sizeof(struct acpi_table_header) == ACPI_TABLE_HEADER_LENGTH,
               "ACPI SDT header must be exactly 36 bytes");

static struct acpi_info detected_acpi;

static uint8_t read_u8(const void *base, size_t offset)
{
    return ((const uint8_t *)base)[offset];
}

static uint16_t read_u16(const void *base, size_t offset)
{
    uint16_t value;

    memcpy(&value, (const uint8_t *)base + offset, sizeof(value));
    return value;
}

static uint32_t read_u32(const void *base, size_t offset)
{
    uint32_t value;

    memcpy(&value, (const uint8_t *)base + offset, sizeof(value));
    return value;
}

static uint64_t read_u64(const void *base, size_t offset)
{
    uint64_t value;

    memcpy(&value, (const uint8_t *)base + offset, sizeof(value));
    return value;
}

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
        if (rsdp->length < ACPI_RSDP_V2_LENGTH ||
            rsdp->length > ACPI_RSDP_MAX_LENGTH) {
            return false;
        }

        if (acpi_checksum(rsdp, rsdp->length) != 0) {
            return false;
        }
    }

    return true;
}

static bool acpi_table_lookup(uint64_t physical, struct acpi_table_ref *reference)
{
    const struct acpi_table_header *header;
    uint32_t length;

    if (reference == NULL || physical == 0 ||
        physical >= ACPI_PHYSICAL_LIMIT) {
        return false;
    }
    if (ACPI_TABLE_HEADER_LENGTH > ACPI_PHYSICAL_LIMIT - physical) {
        return false;
    }

    header = paging_phys_to_virt(physical);
    if (header == NULL) {
        return false;
    }

    length = read_u32(header, offsetof(struct acpi_table_header, length));
    if (length < ACPI_TABLE_HEADER_LENGTH ||
        length > ACPI_MAX_TABLE_LENGTH ||
        length > ACPI_PHYSICAL_LIMIT - physical) {
        return false;
    }
    if (acpi_checksum(header, length) != 0) {
        return false;
    }

    memset(reference, 0, sizeof(*reference));
    memcpy(reference->signature, header, 4);
    reference->signature[4] = '\0';
    reference->physical = physical;
    reference->header = header;
    return true;
}

static bool acpi_add_table(struct acpi_info *info, uint64_t physical)
{
    struct acpi_table_ref reference;

    if (!acpi_table_lookup(physical, &reference)) {
        info->invalid_tables++;
        pr_warn("acpi: table at physical 0x%llx failed validation",
                (unsigned long long)physical);
        return true;
    }

    if (info->table_count == ACPI_MAX_TABLES) {
        return false;
    }

    info->tables[info->table_count++] = reference;
    return true;
}

static bool acpi_load_root(struct acpi_info *info, uint64_t physical, bool xsdt)
{
    struct acpi_table_ref root;
    const char *expected = xsdt ? "XSDT" : "RSDT";
    uint32_t length;
    size_t entry_size;
    size_t entries;

    if (!acpi_table_lookup(physical, &root)) {
        pr_error("acpi: %s at physical 0x%llx failed validation", expected,
                 (unsigned long long)physical);
        return false;
    }
    if (memcmp(root.signature, expected, 4) != 0) {
        pr_error("acpi: expected %s at physical 0x%llx, found \"%s\"", expected,
                 (unsigned long long)physical, root.signature);
        return false;
    }

    length = read_u32(root.header, offsetof(struct acpi_table_header, length));
    entry_size = xsdt ? sizeof(uint64_t) : sizeof(uint32_t);
    if ((length - ACPI_TABLE_HEADER_LENGTH) % entry_size != 0) {
        pr_error("acpi: %s length %u is not entry aligned", expected,
                 (unsigned int)length);
        return false;
    }

    entries = (length - ACPI_TABLE_HEADER_LENGTH) / entry_size;
    if (entries > ACPI_MAX_TABLES) {
        pr_error("acpi: %s has %llu entries; limit is %u", expected,
                 (unsigned long long)entries, ACPI_MAX_TABLES);
        return false;
    }

    for (size_t i = 0; i < entries; i++) {
        uint64_t entry = xsdt
                             ? read_u64(root.header,
                                        ACPI_TABLE_HEADER_LENGTH + i * entry_size)
                             : read_u32(root.header,
                                        ACPI_TABLE_HEADER_LENGTH + i * entry_size);

        if (entry == 0) {
            continue;
        }
        if (!acpi_add_table(info, entry)) {
            return false;
        }
    }

    info->uses_xsdt = xsdt;
    info->root_physical = physical;
    info->root_header = root.header;
    return true;
}

static uint32_t acpi_count_signature(const struct acpi_info *info,
                                     const char *signature)
{
    uint32_t count = 0;

    for (uint32_t i = 0; i < info->table_count; i++) {
        if (memcmp(info->tables[i].signature, signature, 4) == 0) {
            count++;
        }
    }
    return count;
}

const struct acpi_table_ref *acpi_find_table(const char *signature)
{
    if (signature == NULL) {
        return NULL;
    }

    for (uint32_t i = 0; i < detected_acpi.table_count; i++) {
        if (memcmp(detected_acpi.tables[i].signature, signature, 4) == 0) {
            return &detected_acpi.tables[i];
        }
    }
    return NULL;
}

const struct acpi_info *acpi_get_info(void)
{
    return &detected_acpi;
}

static bool acpi_parse_fadt(struct acpi_info *info)
{
    const struct acpi_table_header *fadt = info->fadt.header;
    uint32_t length = fadt->length;
    uint32_t port;

    if (length < 0x50) {
        pr_error("acpi: FADT is too short for the PM timer (%u bytes)",
                 (unsigned int)length);
        return false;
    }

    info->fadt_revision = fadt->revision;
    info->fadt_flags = length >= 0x74
                           ? read_u32(fadt, 0x70)
                           : 0;
    info->pm_timer_port = (uint16_t)read_u32(fadt, 0x4C);
    info->pm_timer_length = read_u8(fadt, 0x5A);
    if (info->pm_timer_length == 0) {
        /* Some firmware leaves the length zero; the port is still 32-bit. */
        info->pm_timer_length = 4;
    }
    info->pm_timer_32bit = (info->fadt_flags & (1u << 8)) != 0;

    port = info->pm_timer_port;
    if (port == 0 && length >= 0xDC) {
        uint8_t address_space = read_u8(fadt, 0xD0);
        uint64_t address = read_u64(fadt, 0xD4);

        if (address_space == 1 && address <= 0xFFFFu) {
            port = (uint32_t)address;
            info->pm_timer_port = (uint16_t)port;
        }
    }

    if (info->pm_timer_port == 0 ||
        info->pm_timer_port > 0xFFFFu - 3u) {
        pr_error("acpi: FADT has no usable PM timer port");
        return false;
    }

    return true;
}

static bool acpi_parse_madt(struct acpi_info *info)
{
    const struct acpi_table_header *madt = info->madt.header;
    const uint8_t *body = (const uint8_t *)madt;
    uint32_t length = madt->length;
    uint32_t offset = 44;
    uint32_t override_count = 0;

    if (length < 44) {
        pr_error("acpi: MADT is too short (%u bytes)", (unsigned int)length);
        return false;
    }

    info->local_apic_address = read_u32(madt, 36);
    info->madt_flags = read_u32(madt, 40);

    while (offset < length) {
        uint8_t type;
        uint8_t entry_length;

        if (length - offset < 2) {
            pr_error("acpi: MADT has a truncated entry header");
            return false;
        }

        type = body[offset];
        entry_length = body[offset + 1];
        if (entry_length < 2 || entry_length > length - offset) {
            pr_error("acpi: MADT entry type %u has invalid length %u",
                     (unsigned int)type, (unsigned int)entry_length);
            return false;
        }

        switch (type) {
        case 0: { /* Processor Local APIC */
            struct acpi_madt_lapic *lapic;

            if (entry_length < 8) {
                pr_error("acpi: MADT LAPIC entry is too short");
                return false;
            }
            if (info->lapic_count == ACPI_MAX_LAPICS) {
                pr_error("acpi: MADT has more than %u LAPIC entries",
                         ACPI_MAX_LAPICS);
                return false;
            }
            lapic = &info->lapics[info->lapic_count++];
            lapic->acpi_processor_id = body[offset + 2];
            lapic->apic_id = body[offset + 3];
            lapic->flags = read_u32(body, offset + 4);
            if ((lapic->flags & 1u) != 0) {
                info->enabled_lapic_count++;
            }
            break;
        }
        case 1: { /* I/O APIC */
            struct acpi_madt_ioapic *ioapic;
            uint32_t address;

            if (entry_length < 12) {
                pr_error("acpi: MADT I/O APIC entry is too short");
                return false;
            }
            if (info->ioapic_count == ACPI_MAX_IOAPICS) {
                pr_error("acpi: MADT has more than %u I/O APIC entries",
                         ACPI_MAX_IOAPICS);
                return false;
            }
            address = read_u32(body, offset + 4);
            if (address == 0 || (address & (KERNEL_PAGE_SIZE - 1u)) != 0) {
                pr_error("acpi: MADT I/O APIC address 0x%x is invalid",
                         (unsigned int)address);
                return false;
            }
            ioapic = &info->ioapics[info->ioapic_count++];
            ioapic->id = body[offset + 2];
            ioapic->address = address;
            ioapic->gsi_base = read_u32(body, offset + 8);
            break;
        }
        case 2: { /* Interrupt Source Override */
            struct acpi_madt_iso *iso;

            if (entry_length < 10) {
                pr_error("acpi: MADT interrupt override entry is too short");
                return false;
            }
            if (info->iso_count == ACPI_MAX_ISOS) {
                pr_error("acpi: MADT has more than %u interrupt overrides",
                         ACPI_MAX_ISOS);
                return false;
            }
            iso = &info->isos[info->iso_count++];
            iso->bus = body[offset + 2];
            iso->source = body[offset + 3];
            iso->gsi = read_u32(body, offset + 4);
            iso->flags = read_u16(body, offset + 8);
            break;
        }
        case 4: { /* NMI Source */
            struct acpi_madt_nmi *nmi;

            if (entry_length < 6) {
                pr_error("acpi: MADT NMI entry is too short");
                return false;
            }
            if (info->nmi_count == ACPI_MAX_NMIS) {
                pr_error("acpi: MADT has more than %u NMI entries",
                         ACPI_MAX_NMIS);
                return false;
            }
            nmi = &info->nmis[info->nmi_count++];
            nmi->processor_id = body[offset + 2];
            nmi->flags = read_u16(body, offset + 3);
            nmi->lint = body[offset + 5];
            break;
        }
        case 5: { /* Local APIC Address Override */
            uint64_t address;

            if (entry_length < 12) {
                pr_error("acpi: MADT LAPIC override entry is too short");
                return false;
            }
            address = read_u64(body, offset + 4);
            if (address == 0 || address > UINT32_MAX ||
                (address & (KERNEL_PAGE_SIZE - 1u)) != 0) {
                pr_error("acpi: MADT LAPIC override address 0x%llx is invalid",
                         (unsigned long long)address);
                return false;
            }
            info->local_apic_address = (uint32_t)address;
            override_count++;
            break;
        }
        case 9: { /* Processor x2APIC */
            if (entry_length < 16) {
                pr_error("acpi: MADT x2APIC entry is too short");
                return false;
            }
            info->x2apic_count++;
            break;
        }
        default:
            break;
        }

        offset += entry_length;
    }

    if (override_count > 1) {
        pr_error("acpi: MADT has %u LAPIC address overrides", override_count);
        return false;
    }
    if (info->lapic_count == 0) {
        pr_error("acpi: MADT has no processor Local APIC entries");
        return false;
    }
    if (info->local_apic_address == 0 ||
        (info->local_apic_address & (KERNEL_PAGE_SIZE - 1u)) != 0) {
        pr_error("acpi: MADT Local APIC address 0x%x is invalid",
                 (unsigned int)info->local_apic_address);
        return false;
    }

    return true;
}

static bool acpi_parse_hpet(struct acpi_info *info)
{
    const struct acpi_table_header *hpet = info->hpet.header;
    uint32_t length = hpet->length;
    uint8_t address_space;
    uint64_t address;

    if (length < 56) {
        pr_error("acpi: HPET table is too short (%u bytes)",
                 (unsigned int)length);
        return false;
    }

    address_space = read_u8(hpet, 40);
    address = read_u64(hpet, 44);
    if (address_space != 0) {
        pr_error("acpi: HPET address space %u is not system memory",
                 (unsigned int)address_space);
        return false;
    }
    if (address == 0 || (address & (KERNEL_PAGE_SIZE - 1u)) != 0 ||
        address >= ACPI_PHYSICAL_LIMIT) {
        pr_error("acpi: HPET address 0x%llx is invalid",
                 (unsigned long long)address);
        return false;
    }

    info->hpet_event_timer_block_id = read_u32(hpet, 36);
    info->hpet_address = address;
    info->hpet_number = read_u8(hpet, 52);
    info->hpet_min_tick = read_u16(hpet, 53);
    info->hpet_page_protection = read_u8(hpet, 55);
    return true;
}

static uint64_t acpi_rsdp_physical(const struct acpi_rsdp *rsdp)
{
    uintptr_t virtual_address = (uintptr_t)rsdp;
    uint64_t physical = paging_virt_to_phys(virtual_address);
    uint64_t hhdm = boot_hhdm_offset();

    if (physical != 0) {
        return physical;
    }
    if (hhdm != 0 && virtual_address >= hhdm &&
        virtual_address - hhdm < ACPI_PHYSICAL_LIMIT) {
        return (uint64_t)(virtual_address - hhdm);
    }
    return 0;
}

bool acpi_init(void)
{
    const struct limine_rsdp_response *response = boot_rsdp();
    struct acpi_info *info = &detected_acpi;
    uint32_t fadt_count;
    uint32_t madt_count;
    uint32_t hpet_count;

    memset(info, 0, sizeof(*info));

    if (response == NULL || response->address == NULL) {
        pr_error("acpi: bootloader did not provide an RSDP");
        return false;
    }
    if (!acpi_rsdp_validate(response->address)) {
        pr_error("acpi: RSDP failed signature or checksum validation");
        return false;
    }

    info->rsdp = response->address;
    info->rsdp_physical = acpi_rsdp_physical(info->rsdp);
    if (info->rsdp_physical == 0 ||
        info->rsdp_physical >= ACPI_PHYSICAL_LIMIT) {
        pr_error("acpi: RSDP physical address is outside the mapped window");
        return false;
    }

    if (info->rsdp->revision >= 2 && info->rsdp->xsdt_address != 0) {
        if (!acpi_load_root(info, info->rsdp->xsdt_address, true)) {
            return false;
        }
    } else {
        if (info->rsdp->rsdt_address == 0 ||
            !acpi_load_root(info, info->rsdp->rsdt_address, false)) {
            pr_error("acpi: no usable RSDT or XSDT");
            return false;
        }
    }

    fadt_count = acpi_count_signature(info, "FACP");
    madt_count = acpi_count_signature(info, "APIC");
    hpet_count = acpi_count_signature(info, "HPET");

    if (fadt_count != ACPI_CRITICAL_TABLE_COUNT) {
        pr_error("acpi: expected one FADT, found %u", fadt_count);
        return false;
    }
    if (madt_count != ACPI_CRITICAL_TABLE_COUNT) {
        pr_error("acpi: expected one MADT, found %u", madt_count);
        return false;
    }
    if (hpet_count > 1) {
        pr_error("acpi: expected at most one HPET, found %u", hpet_count);
        return false;
    }

    info->fadt = *acpi_find_table("FACP");
    info->madt = *acpi_find_table("APIC");
    info->fadt_present = true;
    info->madt_present = true;
    if (hpet_count == 1) {
        info->hpet = *acpi_find_table("HPET");
        info->hpet_present = true;
    }

    if (!acpi_parse_fadt(info) || !acpi_parse_madt(info) ||
        (info->hpet_present && !acpi_parse_hpet(info))) {
        return false;
    }

    info->initialized = true;
    return true;
}

void acpi_report(void)
{
    const struct acpi_info *info = &detected_acpi;

    if (!info->initialized) {
        pr_warn("acpi: discovery is not initialized");
        return;
    }

    pr_info("acpi: root=%s rev=%u tables=%u invalid=%u root=0x%llx",
            info->uses_xsdt ? "XSDT" : "RSDT",
            (unsigned int)info->root_header->revision,
            (unsigned int)info->table_count,
            (unsigned int)info->invalid_tables,
            (unsigned long long)info->root_physical);
    pr_info("acpi: FADT rev=%u flags=0x%x pm_timer=0x%x width=%u %u-bit",
            (unsigned int)info->fadt_revision,
            (unsigned int)info->fadt_flags,
            (unsigned int)info->pm_timer_port,
            (unsigned int)info->pm_timer_length,
            info->pm_timer_32bit ? 32u : 24u);
    pr_info("acpi: MADT lapic=0x%x flags=0x%x lapics=%u/%u ioapics=%u isos=%u nmis=%u x2apics=%u",
            (unsigned int)info->local_apic_address,
            (unsigned int)info->madt_flags,
            (unsigned int)info->enabled_lapic_count,
            (unsigned int)info->lapic_count,
            (unsigned int)info->ioapic_count,
            (unsigned int)info->iso_count,
            (unsigned int)info->nmi_count,
            (unsigned int)info->x2apic_count);

    for (uint32_t i = 0; i < info->lapic_count; i++) {
        pr_info("acpi: LAPIC[%u] acpi_id=%u apic_id=%u flags=0x%x",
                (unsigned int)i, (unsigned int)info->lapics[i].acpi_processor_id,
                (unsigned int)info->lapics[i].apic_id,
                (unsigned int)info->lapics[i].flags);
    }
    for (uint32_t i = 0; i < info->ioapic_count; i++) {
        pr_info("acpi: IOAPIC[%u] id=%u address=0x%x gsi_base=%u",
                (unsigned int)i, (unsigned int)info->ioapics[i].id,
                (unsigned int)info->ioapics[i].address,
                (unsigned int)info->ioapics[i].gsi_base);
    }
    for (uint32_t i = 0; i < info->iso_count; i++) {
        pr_info("acpi: ISO[%u] bus=%u source=%u gsi=%u flags=0x%x",
                (unsigned int)i, (unsigned int)info->isos[i].bus,
                (unsigned int)info->isos[i].source,
                (unsigned int)info->isos[i].gsi,
                (unsigned int)info->isos[i].flags);
    }

    if (info->hpet_present) {
        pr_info("acpi: HPET id=0x%x address=0x%llx min_tick=%u page_protection=%u",
                (unsigned int)info->hpet_event_timer_block_id,
                (unsigned long long)info->hpet_address,
                (unsigned int)info->hpet_min_tick,
                (unsigned int)info->hpet_page_protection);
    } else {
        pr_warn("acpi: no HPET table");
    }
}
