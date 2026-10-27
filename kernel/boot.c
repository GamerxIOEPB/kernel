#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <limine.h>

#include <kernel/acpi.h>
#include <kernel/boot.h>
#include <kernel/compiler.h>
#include <kernel/log.h>
#include <kernel/panic.h>
#include <kernel/string.h>

#define KERNEL_REQUESTED_BASE_REVISION 6u

extern char __kernel_start[];
extern char __kernel_end[];

static volatile uint64_t limine_base_revision[] KERNEL_SECTION(".limine_requests") KERNEL_USED =
    LIMINE_BASE_REVISION(KERNEL_REQUESTED_BASE_REVISION);

static volatile uint64_t limine_requests_start[] KERNEL_SECTION(".limine_requests_start") KERNEL_USED =
    LIMINE_REQUESTS_START_MARKER;

static volatile uint64_t limine_requests_end[] KERNEL_SECTION(".limine_requests_end") KERNEL_USED =
    LIMINE_REQUESTS_END_MARKER;

static volatile struct limine_bootloader_info_request bootloader_info_request
    KERNEL_SECTION(".limine_requests") = {
        .id = LIMINE_BOOTLOADER_INFO_REQUEST_ID,
        .revision = 0,
};

static volatile struct limine_firmware_type_request firmware_type_request
    KERNEL_SECTION(".limine_requests") = {
        .id = LIMINE_FIRMWARE_TYPE_REQUEST_ID,
        .revision = 0,
};

static volatile struct limine_executable_cmdline_request cmdline_request
    KERNEL_SECTION(".limine_requests") = {
        .id = LIMINE_EXECUTABLE_CMDLINE_REQUEST_ID,
        .revision = 0,
};

static volatile struct limine_hhdm_request hhdm_request
    KERNEL_SECTION(".limine_requests") = {
        .id = LIMINE_HHDM_REQUEST_ID,
        .revision = 0,
};

static volatile struct limine_paging_mode_request paging_mode_request
    KERNEL_SECTION(".limine_requests") = {
        .id = LIMINE_PAGING_MODE_REQUEST_ID,
        .revision = 0,
        .mode = LIMINE_PAGING_MODE_X86_64_4LVL,
        .max_mode = LIMINE_PAGING_MODE_X86_64_4LVL,
        .min_mode = LIMINE_PAGING_MODE_X86_64_4LVL,
};

static volatile struct limine_memmap_request memmap_request
    KERNEL_SECTION(".limine_requests") = {
        .id = LIMINE_MEMMAP_REQUEST_ID,
        .revision = 0,
};

static volatile struct limine_executable_address_request executable_address_request
    KERNEL_SECTION(".limine_requests") = {
        .id = LIMINE_EXECUTABLE_ADDRESS_REQUEST_ID,
        .revision = 0,
};

static volatile struct limine_rsdp_request rsdp_request
    KERNEL_SECTION(".limine_requests") = {
        .id = LIMINE_RSDP_REQUEST_ID,
        .revision = 0,
};

static volatile struct limine_framebuffer_request framebuffer_request
    KERNEL_SECTION(".limine_requests") = {
        .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
        .revision = 0,
};

static volatile struct limine_tsc_frequency_request tsc_frequency_request
    KERNEL_SECTION(".limine_requests") = {
        .id = LIMINE_TSC_FREQUENCY_REQUEST_ID,
        .revision = 0,
};

bool boot_protocol_supported(void)
{
    return LIMINE_BASE_REVISION_SUPPORTED(limine_base_revision);
}

uint64_t boot_requested_base_revision(void)
{
    return KERNEL_REQUESTED_BASE_REVISION;
}

uint64_t boot_loaded_base_revision(void)
{
    if (!LIMINE_LOADED_BASE_REVISION_VALID(limine_base_revision)) {
        return 0;
    }

    return LIMINE_LOADED_BASE_REVISION(limine_base_revision);
}

const char *boot_loader_name(void)
{
    const struct limine_bootloader_info_response *response = bootloader_info_request.response;
    if (response == NULL || response->name == NULL) {
        return "";
    }

    return response->name;
}

const char *boot_loader_version(void)
{
    const struct limine_bootloader_info_response *response = bootloader_info_request.response;
    if (response == NULL || response->version == NULL) {
        return "";
    }

    return response->version;
}

uint64_t boot_firmware_type(void)
{
    const struct limine_firmware_type_response *response = firmware_type_request.response;
    if (response == NULL) {
        return UINT64_MAX;
    }

    return response->firmware_type;
}

const char *boot_firmware_name(void)
{
    switch (boot_firmware_type()) {
    case LIMINE_FIRMWARE_TYPE_X86BIOS:
        return "BIOS";
    case LIMINE_FIRMWARE_TYPE_EFI32:
        return "UEFI32";
    case LIMINE_FIRMWARE_TYPE_EFI64:
        return "UEFI64";
    case LIMINE_FIRMWARE_TYPE_SBI:
        return "SBI";
    default:
        return "unknown";
    }
}

const char *boot_cmdline(void)
{
    const struct limine_executable_cmdline_response *response = cmdline_request.response;
    if (response == NULL || response->cmdline == NULL) {
        return "";
    }

    return response->cmdline;
}

uint64_t boot_hhdm_offset(void)
{
    const struct limine_hhdm_response *response = hhdm_request.response;
    if (response == NULL) {
        return 0;
    }

    return response->offset;
}

uint64_t boot_kernel_physical_base(void)
{
    const struct limine_executable_address_response *response = executable_address_request.response;
    if (response == NULL) {
        return 0;
    }

    return response->physical_base;
}

uint64_t boot_kernel_virtual_base(void)
{
    const struct limine_executable_address_response *response = executable_address_request.response;
    if (response == NULL) {
        return 0;
    }

    return response->virtual_base;
}

uint64_t boot_tsc_frequency(void)
{
    const struct limine_tsc_frequency_response *response = tsc_frequency_request.response;
    if (response == NULL) {
        return 0;
    }

    return response->frequency;
}

bool boot_paging_mode_available(void)
{
    return paging_mode_request.response != NULL;
}

uint64_t boot_paging_mode(void)
{
    const struct limine_paging_mode_response *response = paging_mode_request.response;
    if (response == NULL) {
        return UINT64_MAX;
    }

    return response->mode;
}

const struct limine_memmap_response *boot_memmap(void)
{
    return memmap_request.response;
}

const struct limine_rsdp_response *boot_rsdp(void)
{
    return rsdp_request.response;
}

const struct limine_framebuffer *boot_framebuffer(void)
{
    const struct limine_framebuffer_response *response = framebuffer_request.response;

    if (response == NULL || response->framebuffer_count == 0 ||
        response->framebuffers == NULL) {
        return NULL;
    }

    return response->framebuffers[0];
}

static const char *memmap_type_name(uint64_t type)
{
    switch (type) {
    case LIMINE_MEMMAP_USABLE:
        return "usable";
    case LIMINE_MEMMAP_RESERVED:
        return "reserved";
    case LIMINE_MEMMAP_ACPI_RECLAIMABLE:
        return "acpi-reclaimable";
    case LIMINE_MEMMAP_ACPI_NVS:
        return "acpi-nvs";
    case LIMINE_MEMMAP_BAD_MEMORY:
        return "bad-memory";
    case LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE:
        return "bootloader-reclaimable";
    case LIMINE_MEMMAP_EXECUTABLE_AND_MODULES:
        return "executable-and-modules";
    case LIMINE_MEMMAP_FRAMEBUFFER:
        return "framebuffer";
    case LIMINE_MEMMAP_RESERVED_MAPPED:
        return "reserved-mapped";
    default:
        return "unknown";
    }
}

static void boot_report_rsdp(void)
{
    const struct limine_rsdp_response *response = boot_rsdp();
    if (response == NULL || response->address == NULL) {
        pr_warn("acpi: RSDP unavailable");
        return;
    }

    const struct acpi_rsdp *rsdp = response->address;
    char oem_id[7];

    memcpy(oem_id, rsdp->oem_id, 6);
    oem_id[6] = '\0';

    if (!acpi_rsdp_validate(rsdp)) {
        pr_warn("acpi: RSDP at %p failed signature/checksum validation", (void *)rsdp);
        return;
    }

    pr_info("acpi: RSDP at %p revision=%u oem=\"%s\"", (void *)rsdp,
            (unsigned int)rsdp->revision, oem_id);

    if (rsdp->revision >= 2) {
        pr_info("acpi: XSDT physical=0x%llx table_length=%u",
                (unsigned long long)rsdp->xsdt_address,
                (unsigned int)rsdp->length);
    } else {
        pr_info("acpi: RSDT physical=0x%x", (unsigned int)rsdp->rsdt_address);
    }
}

static void boot_report_memmap(void)
{
    const struct limine_memmap_response *response = boot_memmap();
    if (response == NULL) {
        kpanic("Limine did not provide a physical memory map");
    }

    if (response->entry_count == 0 || response->entries == NULL) {
        kpanic("Limine physical memory map is empty");
    }

    uint64_t usable_bytes = 0;
    uint64_t covered_bytes = 0;
    uint64_t overflow_entries = 0;

    for (uint64_t i = 0; i < response->entry_count; i++) {
        const struct limine_memmap_entry *entry = response->entries[i];
        if (entry == NULL) {
            kpanic("Limine memory map entry %llu is NULL", (unsigned long long)i);
        }

        if (entry->base > UINT64_MAX - entry->length) {
            overflow_entries++;
        } else {
            if (UINT64_MAX - covered_bytes < entry->length) {
                covered_bytes = UINT64_MAX;
            } else {
                covered_bytes += entry->length;
            }

            if (entry->type == LIMINE_MEMMAP_USABLE) {
                if (UINT64_MAX - usable_bytes < entry->length) {
                    usable_bytes = UINT64_MAX;
                } else {
                    usable_bytes += entry->length;
                }
            }
        }

        pr_info("memmap[%llu]: type=%s base=0x%llx length=0x%llx",
                (unsigned long long)i, memmap_type_name(entry->type),
                (unsigned long long)entry->base,
                (unsigned long long)entry->length);
    }

    pr_info("memmap: entries=%llu usable=%llu MiB covered=%llu MiB overflow_entries=%llu",
            (unsigned long long)response->entry_count,
            (unsigned long long)(usable_bytes / (1024u * 1024u)),
            (unsigned long long)(covered_bytes / (1024u * 1024u)),
            (unsigned long long)overflow_entries);

    if (overflow_entries != 0) {
        pr_warn("memmap: %llu entries have overflowing base+length ranges",
                (unsigned long long)overflow_entries);
    }
}

void boot_report(void)
{
    if (!boot_protocol_supported()) {
        kpanic("Limine base revision %u is unsupported (requested revision 6)",
               KERNEL_REQUESTED_BASE_REVISION);
    }

    const char *loader_name = boot_loader_name();
    const char *loader_version = boot_loader_version();
    pr_info("boot: loader=\"%s\" version=\"%s\"",
            loader_name[0] != '\0' ? loader_name : "unknown",
            loader_version[0] != '\0' ? loader_version : "unknown");
    pr_info("boot: firmware=%s requested_base_revision=%llu loaded_base_revision=%llu",
            boot_firmware_name(), (unsigned long long)boot_requested_base_revision(),
            (unsigned long long)boot_loaded_base_revision());

    const char *command_line = boot_cmdline();
    pr_info("boot: cmdline=\"%s\"", command_line[0] != '\0' ? command_line : "(none)");

    uint64_t hhdm_offset = boot_hhdm_offset();
    if (hhdm_offset == 0) {
        kpanic("Limine did not provide a higher-half direct map");
    }
    pr_info("boot: HHDM offset=0x%llx", (unsigned long long)hhdm_offset);

    const struct limine_executable_address_response *address_response =
        executable_address_request.response;
    if (address_response == NULL) {
        kpanic("Limine did not provide the kernel executable address");
    }

    uint64_t kernel_size = (uint64_t)(__kernel_end - __kernel_start);
    pr_info("boot: kernel physical=0x%llx virtual=0x%llx size=%llu bytes",
            (unsigned long long)address_response->physical_base,
            (unsigned long long)address_response->virtual_base,
            (unsigned long long)kernel_size);

    if (!boot_paging_mode_available()) {
        kpanic("Limine did not report the active paging mode");
    }

    uint64_t paging_mode = boot_paging_mode();
    if (paging_mode != LIMINE_PAGING_MODE_X86_64_4LVL) {
        kpanic("unsupported paging mode %llu; this kernel requires 4-level paging",
               (unsigned long long)paging_mode);
    }
    pr_info("boot: paging_mode=4-level");

    uint64_t tsc_frequency = boot_tsc_frequency();
    if (tsc_frequency != 0) {
        pr_info("boot: tsc_frequency=%llu Hz (%llu MHz)",
                (unsigned long long)tsc_frequency,
                (unsigned long long)((tsc_frequency + 500000u) / 1000000u));
    } else {
        pr_warn("boot: Limine did not report a TSC frequency");
    }

    boot_report_rsdp();
    boot_report_memmap();
}
