#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <limine.h>

#include <kernel/acpi.h>
#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/ktest.h>
#include <kernel/m0_tests.h>
#include <kernel/printf.h>
#include <kernel/string.h>

extern char __kernel_start[];

void m0_test_boot_protocol(void)
{
    KTEST_ASSERT(boot_protocol_supported());
    KTEST_ASSERT(boot_requested_base_revision() == 6u);
    KTEST_ASSERT(boot_loaded_base_revision() == 6u);
}

void m0_test_loader_info(void)
{
    const char *name = boot_loader_name();
    const char *version = boot_loader_version();

    KTEST_ASSERT(name != NULL);
    KTEST_ASSERT(version != NULL);
    KTEST_ASSERT(strlen(name) > 0);
    KTEST_ASSERT(strlen(version) > 0);
}

void m0_test_cmdline(void)
{
    const char *cmdline = boot_cmdline();

    KTEST_ASSERT(cmdline != NULL);
    KTEST_ASSERT(strcmp(cmdline, "m3") == 0);
}

void m0_test_firmware(void)
{
    uint64_t firmware = boot_firmware_type();

    KTEST_ASSERT(firmware == LIMINE_FIRMWARE_TYPE_X86BIOS ||
                 firmware == LIMINE_FIRMWARE_TYPE_EFI64);
}

void m0_test_hhdm(void)
{
    uint64_t offset = boot_hhdm_offset();

    KTEST_ASSERT(offset != 0);
    KTEST_ASSERT((offset & 0xFFFu) == 0);
    KTEST_ASSERT(offset > 0xFFFF000000000000ull);
}

void m0_test_kernel_address(void)
{
    uint64_t physical = boot_kernel_physical_base();
    uint64_t virtual = boot_kernel_virtual_base();

    KTEST_ASSERT(physical != 0);
    KTEST_ASSERT(virtual != 0);
    KTEST_ASSERT(virtual == (uint64_t)(uintptr_t)__kernel_start);
    KTEST_ASSERT((physical & 0xFFFu) == 0);
    KTEST_ASSERT((virtual & 0xFFFu) == 0);
}

void m0_test_paging_mode(void)
{
    KTEST_ASSERT(boot_paging_mode_available());
    KTEST_ASSERT(boot_paging_mode() == LIMINE_PAGING_MODE_X86_64_4LVL);
}

void m0_test_memmap(void)
{
    const struct limine_memmap_response *response = boot_memmap();
    KTEST_ASSERT(response != NULL);
    KTEST_ASSERT(response->entry_count > 0);
    KTEST_ASSERT(response->entries != NULL);

    uint64_t usable_bytes = 0;
    bool saw_usable = false;

    for (uint64_t i = 0; i < response->entry_count; i++) {
        const struct limine_memmap_entry *entry = response->entries[i];

        KTEST_ASSERT(entry != NULL);
        KTEST_ASSERT(entry->base <= UINT64_MAX - entry->length);

        if (entry->type == LIMINE_MEMMAP_USABLE) {
            saw_usable = true;
            if (UINT64_MAX - usable_bytes >= entry->length) {
                usable_bytes += entry->length;
            }
        }
    }

    KTEST_ASSERT(saw_usable);
    KTEST_ASSERT(usable_bytes > 0);
}

void m0_test_rsdp(void)
{
    const struct limine_rsdp_response *response = boot_rsdp();

    KTEST_ASSERT(response != NULL);
    KTEST_ASSERT(response->address != NULL);
    KTEST_ASSERT(acpi_rsdp_validate((const struct acpi_rsdp *)response->address));
}

void m0_test_cpu(void)
{
    const struct cpu_info *info = cpu_get_info();

    KTEST_ASSERT(info != NULL);
    KTEST_ASSERT(info->max_basic_leaf >= 1);
    KTEST_ASSERT(strlen(info->vendor) > 0);
    KTEST_ASSERT(info->family != 0);
}

void m0_test_paging_state(void)
{
    uint64_t cr0 = cpu_read_cr0();
    uint64_t cr3 = cpu_read_cr3();
    uint64_t cr4 = cpu_read_cr4();
    uint64_t efer = cpu_read_efer();

    KTEST_ASSERT((cr0 & (1ull << 0)) != 0);  /* Protection enable. */
    KTEST_ASSERT((cr0 & (1ull << 31)) != 0); /* Paging enable. */
    KTEST_ASSERT((cr3 & 0xFFFu) == 0);
    KTEST_ASSERT((cr4 & (1ull << 5)) != 0);  /* Physical address extension. */
    KTEST_ASSERT((efer & EFER_LME) != 0);    /* Long mode enable. */
    KTEST_ASSERT((efer & EFER_LMA) != 0);    /* Long mode active. */
}

void m0_test_string(void)
{
    char buffer[16];
    char overlap[9] = "abcdef";

    memset(buffer, 'x', sizeof(buffer));
    memcpy(buffer, "abc", 4);
    KTEST_ASSERT(strcmp(buffer, "abc") == 0);

    memmove(overlap + 1, overlap, 6);
    KTEST_ASSERT(strcmp(overlap, "aabcdef") == 0);

    KTEST_ASSERT(memcmp("abc", "abc", 3) == 0);
    KTEST_ASSERT(memcmp("abc", "abd", 3) < 0);
    KTEST_ASSERT(strlen("kernel") == 6);
    KTEST_ASSERT(strnlen("kernel", 3) == 3);
    KTEST_ASSERT(strncmp("kernel", "ker", 3) == 0);
}

void m0_test_printf(void)
{
    char buffer[128];
    char truncated[5];

    int written = ksnprintf(buffer, sizeof(buffer), "%s %u %llx %d %#x",
                            "value", 42u, 0xDEADBEEFCAFEBABEull, -7, 42u);

    KTEST_ASSERT(written > 0);
    KTEST_ASSERT(strcmp(buffer, "value 42 deadbeefcafebabe -7 0x2a") == 0);

    KTEST_ASSERT(ksnprintf(buffer, sizeof(buffer), "%+d", 42) == 3);
    KTEST_ASSERT(strcmp(buffer, "+42") == 0);

    KTEST_ASSERT(ksnprintf(buffer, sizeof(buffer), "%05d", -42) == 5);
    KTEST_ASSERT(strcmp(buffer, "-0042") == 0);

    KTEST_ASSERT(ksnprintf(buffer, sizeof(buffer), "%-4s", "ab") == 4);
    KTEST_ASSERT(strcmp(buffer, "ab  ") == 0);

    KTEST_ASSERT(ksnprintf(buffer, sizeof(buffer), "%#o", 8u) == 3);
    KTEST_ASSERT(strcmp(buffer, "010") == 0);

    KTEST_ASSERT(ksnprintf(buffer, sizeof(buffer), "%p", (void *)0x1234) == 18);
    KTEST_ASSERT(strcmp(buffer, "0x0000000000001234") == 0);

    int required = ksnprintf(truncated, sizeof(truncated), "abcdef");
    KTEST_ASSERT(required == 6);
    KTEST_ASSERT(strcmp(truncated, "abcd") == 0);

    KTEST_ASSERT(ksnprintf(buffer, sizeof(buffer), "%%") == 1);
    KTEST_ASSERT(strcmp(buffer, "%") == 0);
}
