#ifndef KERNEL_BOOT_H
#define KERNEL_BOOT_H

#include <stdbool.h>
#include <stdint.h>

#include <limine.h>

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
uint64_t boot_tsc_frequency(void);
uint64_t boot_paging_mode(void);
bool boot_paging_mode_available(void);

const struct limine_memmap_response *boot_memmap(void);
const struct limine_rsdp_response *boot_rsdp(void);
const struct limine_framebuffer *boot_framebuffer(void);

void boot_report(void);

#endif /* KERNEL_BOOT_H */
