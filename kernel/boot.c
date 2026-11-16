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
#define BOOT_STRING_CAPACITY 256u
#define BOOT_MEMMAP_CAPACITY 512u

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

static volatile struct limine_mp_request mp_request
    KERNEL_SECTION(".limine_requests") = {
        .id = LIMINE_MP_REQUEST_ID,
        .revision = 0,
        .flags = 0, /* M4 requires xAPIC; do not enable x2APIC. */
};

static volatile struct limine_efi_system_table_request efi_system_table_request
    KERNEL_SECTION(".limine_requests") = {
        .id = LIMINE_EFI_SYSTEM_TABLE_REQUEST_ID,
        .revision = 0,
};

static volatile struct limine_tpm_event_log_request tpm_event_log_request
    KERNEL_SECTION(".limine_requests") = {
        .id = LIMINE_TPM_EVENT_LOG_REQUEST_ID,
        .revision = 0,
};

/*
 * Bootloader responses point into bootloader-reclaimable memory. This snapshot
 * is in .bss and is the only boot data the rest of the kernel may dereference
 * after pmm_reclaim_bootloader().
 */
static char loader_name_copy[BOOT_STRING_CAPACITY];
static char loader_version_copy[BOOT_STRING_CAPACITY];
static char cmdline_copy[BOOT_STRING_CAPACITY];
static bool firmware_valid;
static uint64_t firmware_type;
static uint64_t hhdm_offset;
static uint64_t kernel_physical_base;
static uint64_t kernel_virtual_base;
static uint64_t tsc_frequency;
static bool paging_mode_available;
static uint64_t paging_mode;
static struct limine_memmap_response memmap_copy;
static struct limine_memmap_entry *memmap_entry_pointers[BOOT_MEMMAP_CAPACITY];
static struct limine_memmap_entry memmap_entries[BOOT_MEMMAP_CAPACITY];
static struct limine_rsdp_response rsdp_copy;
static bool rsdp_valid;
static struct limine_framebuffer framebuffer_copy;
static bool framebuffer_valid;
static bool efi_system_table_valid;
static uint64_t efi_system_table_address;
static bool tpm_event_log_valid;
static uint64_t tpm_event_log_format;
static uint64_t tpm_event_log_size;
static uint64_t tpm_event_log_address;
static bool snapshot_ready;

static struct boot_mp_info mp_copy;
static struct limine_mp_info *mp_live_records[KERNEL_MAX_CPUS];
static bool mp_live_attached;

static void boot_copy_string(char *destination, const char *source)
{
    if (source == NULL) {
        destination[0] = '\0';
        return;
    }

    (void)strlcpy(destination, source, BOOT_STRING_CAPACITY);
}

void boot_snapshot(void)
{
    if (snapshot_ready) {
        return;
    }

    const struct limine_bootloader_info_response *loader =
        bootloader_info_request.response;
    boot_copy_string(loader_name_copy, loader != NULL ? loader->name : NULL);
    boot_copy_string(loader_version_copy,
                     loader != NULL ? loader->version : NULL);

    const struct limine_firmware_type_response *firmware =
        firmware_type_request.response;
    firmware_valid = firmware != NULL;
    firmware_type = firmware != NULL ? firmware->firmware_type : UINT64_MAX;

    const struct limine_executable_cmdline_response *command_line =
        cmdline_request.response;
    boot_copy_string(cmdline_copy,
                     command_line != NULL ? command_line->cmdline : NULL);

    const struct limine_hhdm_response *hhdm = hhdm_request.response;
    hhdm_offset = hhdm != NULL ? hhdm->offset : 0;

    const struct limine_executable_address_response *address =
        executable_address_request.response;
    kernel_physical_base = address != NULL ? address->physical_base : 0;
    kernel_virtual_base = address != NULL ? address->virtual_base : 0;

    const struct limine_tsc_frequency_response *tsc =
        tsc_frequency_request.response;
    tsc_frequency = tsc != NULL ? tsc->frequency : 0;

    const struct limine_efi_system_table_response *efi_system_table =
        efi_system_table_request.response;
    efi_system_table_valid = efi_system_table != NULL &&
                             efi_system_table->address != NULL;
    efi_system_table_address = efi_system_table_valid ?
        (uint64_t)(uintptr_t)efi_system_table->address : 0u;

    const struct limine_tpm_event_log_response *tpm_event_log =
        tpm_event_log_request.response;
    tpm_event_log_valid = tpm_event_log != NULL &&
                          tpm_event_log->address != NULL &&
                          tpm_event_log->size != 0;
    tpm_event_log_format = tpm_event_log_valid ?
        tpm_event_log->format : 0u;
    tpm_event_log_size = tpm_event_log_valid ? tpm_event_log->size : 0u;
    tpm_event_log_address = tpm_event_log_valid ?
        (uint64_t)(uintptr_t)tpm_event_log->address : 0u;

    const struct limine_paging_mode_response *mode =
        paging_mode_request.response;
    paging_mode_available = mode != NULL;
    paging_mode = mode != NULL ? mode->mode : UINT64_MAX;

    const struct limine_memmap_response *memmap = memmap_request.response;
    memmap_copy.revision = 0;
    memmap_copy.entry_count = 0;
    memmap_copy.entries = memmap_entry_pointers;
    if (memmap != NULL) {
        if (memmap->entry_count > BOOT_MEMMAP_CAPACITY) {
            kpanic("boot: memory map has %llu entries; snapshot limit is %u",
                   (unsigned long long)memmap->entry_count,
                   BOOT_MEMMAP_CAPACITY);
        }
        if (memmap->entry_count != 0 && memmap->entries == NULL) {
            kpanic("boot: memory map response has no entry array");
        }

        for (uint64_t i = 0; i < memmap->entry_count; i++) {
            if (memmap->entries[i] == NULL) {
                kpanic("boot: memory map entry %llu is NULL",
                       (unsigned long long)i);
            }
            memmap_entries[i] = *memmap->entries[i];
            memmap_entry_pointers[i] = &memmap_entries[i];
        }

        memmap_copy.revision = memmap->revision;
        memmap_copy.entry_count = memmap->entry_count;
    }

    const struct limine_rsdp_response *rsdp = rsdp_request.response;
    rsdp_valid = rsdp != NULL;
    if (rsdp != NULL) {
        rsdp_copy = *rsdp;
    }

    const struct limine_framebuffer_response *framebuffer =
        framebuffer_request.response;
    framebuffer_valid = framebuffer != NULL &&
                        framebuffer->framebuffer_count != 0 &&
                        framebuffer->framebuffers != NULL &&
                        framebuffer->framebuffers[0] != NULL;
    if (framebuffer_valid) {
        framebuffer_copy = *framebuffer->framebuffers[0];
        /* EDID and video-mode arrays are bootloader-owned and unused. */
        framebuffer_copy.edid_size = 0;
        framebuffer_copy.edid = NULL;
        framebuffer_copy.mode_count = 0;
        framebuffer_copy.modes = NULL;
    }

    memset(&mp_copy, 0, sizeof(mp_copy));
    memset(mp_live_records, 0, sizeof(mp_live_records));
    mp_live_attached = false;

    const struct limine_mp_response *mp = mp_request.response;
    if (mp != NULL) {
        if (mp->cpu_count == 0) {
            kpanic("boot: MP response reports zero CPUs");
        }
        if (mp->cpu_count > KERNEL_MAX_CPUS) {
            kpanic("boot: MP response has %llu CPUs; KERNEL_MAX_CPUS is %u",
                   (unsigned long long)mp->cpu_count, KERNEL_MAX_CPUS);
        }
        if (mp->cpus == NULL) {
            kpanic("boot: MP response has no CPU record array");
        }

        mp_copy.available = true;
        mp_copy.x2apic = (mp->flags & LIMINE_MP_RESPONSE_X86_64_X2APIC) != 0;
        mp_copy.bsp_lapic_id = mp->bsp_lapic_id;
        mp_copy.cpu_count = (uint32_t)mp->cpu_count;
        mp_copy.bsp_index = UINT32_MAX;

        for (uint32_t i = 0; i < mp_copy.cpu_count; i++) {
            const struct limine_mp_info *record = mp->cpus[i];

            if (record == NULL) {
                kpanic("boot: MP record %u is NULL", i);
            }
            if (record->lapic_id > 0xFFu) {
                kpanic("boot: MP record %u has x2APIC ID %u; xAPIC IDs are 8-bit",
                       i, record->lapic_id);
            }

            mp_copy.cpus[i].processor_id = record->processor_id;
            mp_copy.cpus[i].lapic_id = record->lapic_id;
            mp_live_records[i] = mp->cpus[i];

            if (record->lapic_id == mp->bsp_lapic_id) {
                if (mp_copy.bsp_index != UINT32_MAX) {
                    kpanic("boot: MP response lists the BSP LAPIC ID %u twice",
                           (unsigned int)mp->bsp_lapic_id);
                }
                mp_copy.bsp_index = i;
            }
        }

        if (mp_copy.bsp_index == UINT32_MAX) {
            kpanic("boot: MP response does not contain BSP LAPIC ID %u",
                   (unsigned int)mp->bsp_lapic_id);
        }
        if (mp_copy.x2apic) {
            kpanic("boot: bootloader enabled x2APIC; M4 requires xAPIC MMIO");
        }

        mp_live_attached = true;
    }

    snapshot_ready = true;

    /*
     * From here on, live Limine responses are forbidden. This makes any missed
     * snapshot copy fail deterministically instead of becoming a use-after-free
     * once the bootloader ranges are reclaimed. The MP response is the one
     * deliberate exception: its records must stay live until boot_mp_detach().
     */
    bootloader_info_request.response = NULL;
    firmware_type_request.response = NULL;
    cmdline_request.response = NULL;
    hhdm_request.response = NULL;
    paging_mode_request.response = NULL;
    memmap_request.response = NULL;
    executable_address_request.response = NULL;
    rsdp_request.response = NULL;
    framebuffer_request.response = NULL;
    tsc_frequency_request.response = NULL;
    efi_system_table_request.response = NULL;
}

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
    return loader_name_copy;
}

const char *boot_loader_version(void)
{
    return loader_version_copy;
}

uint64_t boot_firmware_type(void)
{
    return firmware_valid ? firmware_type : UINT64_MAX;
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
    return cmdline_copy;
}

uint64_t boot_hhdm_offset(void)
{
    return hhdm_offset;
}

bool boot_efi_system_table_available(void)
{
    return efi_system_table_valid;
}

uint64_t boot_efi_system_table_address(void)
{
    return efi_system_table_valid ? efi_system_table_address : 0u;
}

uint64_t boot_kernel_physical_base(void)
{
    return kernel_physical_base;
}

uint64_t boot_kernel_virtual_base(void)
{
    return kernel_virtual_base;
}

uint64_t boot_tsc_frequency(void)
{
    return tsc_frequency;
}

bool boot_paging_mode_available(void)
{
    return paging_mode_available;
}

uint64_t boot_paging_mode(void)
{
    return paging_mode_available ? paging_mode : UINT64_MAX;
}

const struct limine_memmap_response *boot_memmap(void)
{
    return &memmap_copy;
}

const struct limine_rsdp_response *boot_rsdp(void)
{
    return rsdp_valid ? &rsdp_copy : NULL;
}

const struct limine_framebuffer *boot_framebuffer(void)
{
    return framebuffer_valid ? &framebuffer_copy : NULL;
}

bool boot_tpm_event_log_available(void)
{
    return tpm_event_log_valid;
}

uint64_t boot_tpm_event_log_format(void)
{
    return tpm_event_log_format;
}

uint64_t boot_tpm_event_log_size(void)
{
    return tpm_event_log_size;
}

uint64_t boot_tpm_event_log_address(void)
{
    return tpm_event_log_address;
}

bool boot_mp_available(void)
{
    return mp_copy.available;
}

const struct boot_mp_info *boot_mp(void)
{
    return &mp_copy;
}

bool boot_mp_live_records_attached(void)
{
    return mp_live_attached;
}

bool boot_mp_release_cpu(uint32_t index, limine_goto_address entry,
                         uint64_t extra_argument)
{
    if (!mp_live_attached || !mp_copy.available || entry == NULL ||
        index >= mp_copy.cpu_count || index == mp_copy.bsp_index) {
        return false;
    }

    struct limine_mp_info *record = mp_live_records[index];
    if (record == NULL) {
        return false;
    }

    /*
     * Publish the argument first, then release the parked CPU with an atomic
     * store. The boot protocol guarantees the parked CPU observes both.
     */
    record->extra_argument = extra_argument;
    __atomic_store_n(&record->goto_address, entry, __ATOMIC_RELEASE);
    return true;
}

void boot_mp_detach(void)
{
    if (!mp_live_attached) {
        return;
    }

    /*
     * Every AP is running on a kernel-owned stack by now. Drop the only live
     * bootloader pointers retained past boot_snapshot() so reclamation cannot
     * leave a stale reference behind.
     */
    mp_request.response = NULL;
    memset(mp_live_records, 0, sizeof(mp_live_records));
    mp_live_attached = false;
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

    uint64_t hhdm = boot_hhdm_offset();
    if (hhdm == 0) {
        kpanic("Limine did not provide a higher-half direct map");
    }
    pr_info("boot: HHDM offset=0x%llx", (unsigned long long)hhdm);

    uint64_t kernel_virtual = boot_kernel_virtual_base();
    uint64_t kernel_physical = boot_kernel_physical_base();
    if (kernel_virtual == 0 || kernel_physical == 0) {
        kpanic("Limine did not provide the kernel executable address");
    }

    uint64_t kernel_size = (uint64_t)(__kernel_end - __kernel_start);
    pr_info("boot: kernel physical=0x%llx virtual=0x%llx size=%llu bytes",
            (unsigned long long)kernel_physical,
            (unsigned long long)kernel_virtual,
            (unsigned long long)kernel_size);
    pr_info("boot: relocatable PIE link_base=0x0 runtime_base=0x%llx",
            (unsigned long long)(uint64_t)(uintptr_t)__kernel_start);

    if (!boot_paging_mode_available()) {
        kpanic("Limine did not report the active paging mode");
    }

    uint64_t mode = boot_paging_mode();
    if (mode != LIMINE_PAGING_MODE_X86_64_4LVL) {
        kpanic("unsupported paging mode %llu; this kernel requires 4-level paging",
               (unsigned long long)mode);
    }
    pr_info("boot: paging_mode=4-level");

    uint64_t tsc_hz = boot_tsc_frequency();
    if (tsc_hz != 0) {
        pr_info("boot: tsc_frequency=%llu Hz (%llu MHz)",
                (unsigned long long)tsc_hz,
                (unsigned long long)((tsc_hz + 500000u) / 1000000u));
    } else {
        pr_warn("boot: Limine did not report a TSC frequency");
    }

    pr_info("boot: snapshot=%s memmap_entries=%llu cmdline=\"%s\"",
            snapshot_ready ? "ready" : "missing",
            (unsigned long long)memmap_copy.entry_count,
            cmdline_copy[0] != '\0' ? cmdline_copy : "(none)");
    if (mp_copy.available) {
        pr_info("boot: MP cpus=%u bsp_lapic=%u bsp_index=%u x2apic=%u records=%s",
                (unsigned int)mp_copy.cpu_count,
                (unsigned int)mp_copy.bsp_lapic_id,
                (unsigned int)mp_copy.bsp_index,
                mp_copy.x2apic ? 1u : 0u,
                mp_live_attached ? "live" : "detached");
    } else {
        pr_warn("boot: no MP response; SMP startup unavailable");
    }
    boot_report_rsdp();
    boot_report_memmap();
}
