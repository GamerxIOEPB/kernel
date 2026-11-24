#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/boot.h>
#include <kernel/idt.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m26_tests.h>
#include <kernel/mm.h>
#include <kernel/module.h>
#include <kernel/module_loader.h>
#include <kernel/paging.h>
#include <kernel/string.h>
#include <kernel/symbols.h>
#include <kernel/syscall.h>

#define M26_TOP_OF_KERNEL_SPACE 0xffffffff80000000ull
#define M26_KMOD_SLOT_SIZE (4ull * 1024ull * 1024ull)
#define M26_KMOD_REGION_OFFSET (512ull * 1024ull * 1024ull)
#define M26_KMOD_REGION_SIZE (KMOD_MAX_MODULES * M26_KMOD_SLOT_SIZE)
#define M26_MODULE_PATH "/boot/m12sample.elf"

extern char __kernel_start[];
extern char __kernel_end[];
extern char __text_start[];
extern char __text_end[];
extern char __rodata_start[];
extern char __rodata_end[];
extern const uintptr_t isr_stub_table[IDT_ENTRY_COUNT];
extern void kmain(void);
extern char _start[];

static uint64_t m26_module_region_expected(uint64_t kernel)
{
    uint64_t above = kernel + M26_KMOD_REGION_OFFSET;

    if (above > kernel && above + M26_KMOD_REGION_SIZE > above) {
        return above;
    }
    return kernel - M26_KMOD_REGION_OFFSET;
}

void m26_test_kernel_base(void)
{
    uint64_t base = (uint64_t)(uintptr_t)__kernel_start;
    uint64_t end = (uint64_t)(uintptr_t)__kernel_end;
    uint64_t physical = boot_kernel_physical_base();
    uint64_t size = end - base;
    uintptr_t start = (uintptr_t)_start;

    KTEST_ASSERT(base != 0);
    KTEST_ASSERT(base == boot_kernel_virtual_base());
    KTEST_ASSERT(base >= M26_TOP_OF_KERNEL_SPACE);
    KTEST_ASSERT((base & (KERNEL_PAGE_SIZE - 1ull)) == 0);
    KTEST_ASSERT(end > base);
    KTEST_ASSERT(size >= KERNEL_PAGE_SIZE);
    KTEST_ASSERT(start >= base && start < end);
    KTEST_ASSERT((uintptr_t)__text_start >= (uintptr_t)__kernel_start);
    KTEST_ASSERT((uintptr_t)__text_start < (uintptr_t)__text_end);
    KTEST_ASSERT(physical != 0);
    KTEST_ASSERT((physical & (KERNEL_PAGE_SIZE - 1ull)) == 0);

    pr_info("m26: kernel ASLR base verified virtual=0x%llx physical=0x%llx size=%llu entry_off=0x%llx",
            (unsigned long long)base, (unsigned long long)physical,
            (unsigned long long)size, (unsigned long long)(start - base));
}

void m26_test_relocations(void)
{
    uint64_t text_start = (uint64_t)(uintptr_t)__text_start;
    uint64_t text_end = (uint64_t)(uintptr_t)__text_end;
    uint64_t table = (uint64_t)(uintptr_t)isr_stub_table;
    uint32_t relocated = 0;

    KTEST_ASSERT(table >= (uint64_t)(uintptr_t)__rodata_start);
    KTEST_ASSERT(table < (uint64_t)(uintptr_t)__rodata_end);

    for (uint32_t vector = 0; vector < IDT_ENTRY_COUNT; vector++) {
        uint64_t handler = isr_stub_table[vector];
        const struct idt_entry *entry = idt_get_entry(vector);
        uint64_t installed;

        KTEST_ASSERT(entry != NULL);
        KTEST_ASSERT(handler >= text_start && handler < text_end);
        KTEST_ASSERT(handler >= M26_TOP_OF_KERNEL_SPACE);

        installed = (uint64_t)entry->offset_low |
                    ((uint64_t)entry->offset_middle << 16) |
                    ((uint64_t)entry->offset_high << 32);
        KTEST_ASSERT(installed == handler);
        relocated++;
    }

    KTEST_ASSERT(relocated == IDT_ENTRY_COUNT);
    pr_info("m26: RELATIVE relocations applied entries=%u first=0x%llx last=0x%llx",
            (unsigned int)relocated,
            (unsigned long long)isr_stub_table[0],
            (unsigned long long)isr_stub_table[IDT_ENTRY_COUNT - 1u]);
}

void m26_test_symbols(void)
{
    const char *name = NULL;
    uint64_t offset = 0;
    uint64_t address = 0;
    uint64_t base = (uint64_t)(uintptr_t)__kernel_start;
    uint64_t kmain_address = (uint64_t)(uintptr_t)&kmain;

    KTEST_ASSERT(symbols_count() >= 1000);

    KTEST_ASSERT(symbols_lookup(kmain_address, &name, &offset, &address));
    KTEST_ASSERT(name != NULL);
    KTEST_ASSERT(strcmp(name, "kmain") == 0);
    KTEST_ASSERT(offset == 0);
    KTEST_ASSERT(address == kmain_address);

    KTEST_ASSERT(symbols_lookup(kmain_address + 3u, &name, &offset, &address));
    KTEST_ASSERT(name != NULL);
    KTEST_ASSERT(strcmp(name, "kmain") == 0);
    KTEST_ASSERT(offset == 3u);
    KTEST_ASSERT(address == kmain_address);

    KTEST_ASSERT(symbols_lookup(base, &name, &offset, &address));
    KTEST_ASSERT(name != NULL);
    KTEST_ASSERT(offset == 0);
    KTEST_ASSERT(address == base);

    KTEST_ASSERT(symbols_lookup((uint64_t)(uintptr_t)_start, &name, &offset,
                                &address));
    KTEST_ASSERT(name != NULL);
    KTEST_ASSERT(strcmp(name, "_start") == 0);
    KTEST_ASSERT(address == (uint64_t)(uintptr_t)_start);

    pr_info("m26: symbol table rebased symbols=%llu base=0x%llx kmain=0x%llx",
            (unsigned long long)symbols_count(),
            (unsigned long long)base,
            (unsigned long long)kmain_address);
}

void m26_test_module_region(void)
{
    const struct kernel_module *module = module_find(M26_MODULE_PATH);
    const struct kmod_loaded_info *info;
    const char *error = NULL;
    uint64_t kernel = boot_kernel_virtual_base();
    uint64_t image_end = (uint64_t)(uintptr_t)__kernel_end;
    uint64_t region;
    uint64_t span;
    uint64_t delta;
    struct paging_query query;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(kmod_loaded_count() == 0);
    KTEST_ASSERT(kmod_load_boot_selftest(M26_MODULE_PATH, &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(kmod_loaded_count() == 1);

    info = kmod_get_info(0);
    KTEST_ASSERT(info != NULL);
    KTEST_ASSERT(info->base > KERNEL_PAGE_SIZE);
    KTEST_ASSERT((info->base & (KERNEL_PAGE_SIZE - 1ull)) == 0);
    KTEST_ASSERT(info->page_count > 0);
    KTEST_ASSERT(info->page_count <= KMOD_MAX_PAGES);

    region = info->base - KERNEL_PAGE_SIZE;
    KTEST_ASSERT(region == m26_module_region_expected(kernel));
    KTEST_ASSERT(info->base == region + KERNEL_PAGE_SIZE);

    span = info->page_count * KERNEL_PAGE_SIZE;
    KTEST_ASSERT(span > 0);
    KTEST_ASSERT(span <= M26_KMOD_SLOT_SIZE);
    KTEST_ASSERT(info->base + span > info->base);
    KTEST_ASSERT(info->base + span <= region + M26_KMOD_SLOT_SIZE);

    delta = info->base > kernel ? info->base - kernel : kernel - info->base;
    KTEST_ASSERT(delta < 0x80000000ull);
    KTEST_ASSERT(info->base >= image_end || info->base + span <= kernel);

    KTEST_ASSERT(info->text_start >= info->base);
    KTEST_ASSERT(info->text_end > info->text_start);
    KTEST_ASSERT(info->text_end <= info->base + span);
    KTEST_ASSERT(paging_query(info->text_start, &query));
    KTEST_ASSERT(query.present && query.executable && !query.writable &&
                 !query.user && !query.huge);

    KTEST_ASSERT(info->data_start != 0);
    KTEST_ASSERT(info->data_end > info->data_start);
    KTEST_ASSERT(info->data_end <= info->base + span);
    KTEST_ASSERT(paging_query(info->data_start, &query));
    KTEST_ASSERT(query.present && query.writable && !query.executable &&
                 !query.user && !query.huge);

    KTEST_ASSERT(kmod_unload("m12sample") == 0);
    KTEST_ASSERT(kmod_loaded_count() == 0);

    pr_info("m26: module arena region=0x%llx base=0x%llx kernel=0x%llx delta=0x%llx pages=%llu",
            (unsigned long long)region, (unsigned long long)info->base,
            (unsigned long long)kernel, (unsigned long long)delta,
            (unsigned long long)info->page_count);
}

void m26_test_hhdm(void)
{
    uint64_t hhdm = boot_hhdm_offset();
    uint64_t kernel = boot_kernel_virtual_base();
    uint64_t physical = boot_kernel_physical_base();
    uint64_t image_size = (uint64_t)(__kernel_end - __kernel_start);
    bool mirrored = false;
    struct paging_query query;

    KTEST_ASSERT(hhdm != 0);
    KTEST_ASSERT((hhdm & (KERNEL_TWO_MIB - 1ull)) == 0);
    KTEST_ASSERT(hhdm < kernel);
    KTEST_ASSERT(kernel - hhdm >= 0x100000000ull);

    KTEST_ASSERT(physical + image_size > physical);
    if (physical + image_size <= 0x100000000ull) {
        const void *image = (const void *)(uintptr_t)__kernel_start;
        const void *direct = (const void *)(uintptr_t)(hhdm + physical);

        KTEST_ASSERT(paging_query(hhdm + physical, &query));
        KTEST_ASSERT(query.present && query.writable && !query.executable &&
                     !query.user);
        KTEST_ASSERT(memcmp(image, direct, 64u) == 0);
        mirrored = true;
    }

    pr_info("m26: HHDM fixed offset=0x%llx kernel_physical=0x%llx mirror=%u",
            (unsigned long long)hhdm, (unsigned long long)physical,
            mirrored ? 1u : 0u);
}

void m26_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M44_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M26_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M25_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);

    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0);
    }
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_AUDIT_STREAM),
                        "audit_stream") == 0);

    pr_info("m26: syscall table unchanged count=%u abi=%u kaslr=1",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX);
}
