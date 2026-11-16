#ifndef KERNEL_BOOT_H
#define KERNEL_BOOT_H

#include <stdbool.h>
#include <stdint.h>

#include <limine.h>

#ifndef KERNEL_MAX_CPUS
#define KERNEL_MAX_CPUS 8u
#endif

struct boot_mp_cpu {
    uint32_t processor_id;
    uint32_t lapic_id;
};

struct boot_mp_info {
    bool available;
    bool x2apic;
    uint32_t bsp_lapic_id;
    uint32_t bsp_index;
    uint32_t cpu_count;
    struct boot_mp_cpu cpus[KERNEL_MAX_CPUS];
};

/*
 * Copy every bootloader-owned value the kernel needs into kernel memory.
 * Call once, after the base-revision check and before the PMM or paging setup.
 * Later boot_* accessors resolve to these copies, not live Limine responses.
 */
void boot_snapshot(void);

bool boot_protocol_supported(void);
uint64_t boot_requested_base_revision(void);
uint64_t boot_loaded_base_revision(void);

const char *boot_loader_name(void);
const char *boot_loader_version(void);
uint64_t boot_firmware_type(void);
const char *boot_firmware_name(void);
const char *boot_cmdline(void);

uint64_t boot_hhdm_offset(void);
uint64_t boot_kernel_physical_base(void);
uint64_t boot_kernel_virtual_base(void);

/*
 * UEFI firmware system table captured before bootloader reclamation. The
 * address is the firmware's physical/identity pointer, valid only while the
 * firmware page tables are still installed. secureboot_probe() consumes it
 * before paging_init() builds kernel-owned page tables.
 */
bool boot_efi_system_table_available(void);
uint64_t boot_efi_system_table_address(void);
uint64_t boot_tsc_frequency(void);
uint64_t boot_paging_mode(void);
bool boot_paging_mode_available(void);

const struct limine_memmap_response *boot_memmap(void);
const struct limine_rsdp_response *boot_rsdp(void);
const struct limine_framebuffer *boot_framebuffer(void);

/*
 * Limine's TPM event-log response. The log contents live in
 * bootloader-reclaimable memory, so tpm_probe()/tpm_apply_boot() copy the raw
 * bytes into kernel-owned storage before pmm_reclaim_bootloader(). A BIOS boot
 * (or a UEFI boot without a TPM) leaves this unavailable.
 */
bool boot_tpm_event_log_available(void);
uint64_t boot_tpm_event_log_format(void);
uint64_t boot_tpm_event_log_size(void);
uint64_t boot_tpm_event_log_address(void);

/*
 * MP records live in bootloader-reclaimable memory. The snapshot above is
 * kernel-owned, but the live records must remain untouched until every AP has
 * been released and has switched to its kernel stack. boot_mp_detach() must
 * then run before pmm_reclaim_bootloader().
 */
bool boot_mp_available(void);
const struct boot_mp_info *boot_mp(void);
bool boot_mp_live_records_attached(void);
bool boot_mp_release_cpu(uint32_t index, limine_goto_address entry,
                         uint64_t extra_argument);
void boot_mp_detach(void);

void boot_report(void);

#endif /* KERNEL_BOOT_H */
