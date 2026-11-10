#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/cpu.h>
#include <kernel/exceptions.h>
#include <kernel/fb.h>
#include <kernel/gdt.h>
#include <kernel/idt.h>
#include <kernel/ktest.h>
#include <kernel/m1_tests.h>
#include <kernel/panic.h>
#include <kernel/pic.h>
#include <kernel/printf.h>
#include <kernel/symbols.h>
#include <kernel/string.h>
#include <kernel/unwind.h>

#define M1_UNMAPPED_ADDRESS 0xffffffff7ffff000ull

extern char __kernel_start[];
extern char __kernel_end[];
extern char kernel_stack_bottom[];
extern char kernel_stack_top[];
extern char _start[];
extern void kmain(void);

void m1_test_cpuid(void)
{
    struct cpuid_result leaf0 = cpu_cpuid(0, 0);
    char vendor[13];

    memcpy(&vendor[0], &leaf0.ebx, 4);
    memcpy(&vendor[4], &leaf0.edx, 4);
    memcpy(&vendor[8], &leaf0.ecx, 4);
    vendor[12] = '\0';

    KTEST_ASSERT(leaf0.eax >= 1);
    KTEST_ASSERT(strlen(vendor) == 12);
    KTEST_ASSERT(strcmp(vendor, cpu_get_info()->vendor) == 0);
    KTEST_ASSERT(cpu_cpuid(1, 0).eax != 0);
}

void m1_test_msr(void)
{
    uint64_t original = cpu_read_msr(MSR_IA32_LSTAR);
    uint64_t probe = 0x0000000000001000ull;

    cpu_write_msr(MSR_IA32_LSTAR, probe);
    KTEST_ASSERT(cpu_read_msr(MSR_IA32_LSTAR) == probe);

    cpu_write_msr(MSR_IA32_LSTAR, original);
    KTEST_ASSERT(cpu_read_msr(MSR_IA32_LSTAR) == original);
}

void m1_test_cpu_controls(void)
{
    const struct cpu_info *info = cpu_get_info();
    const struct cpu_controls *controls = cpu_get_controls();

    KTEST_ASSERT((cpu_read_cr0() & CR0_WP) != 0);
    KTEST_ASSERT(controls->wp_enabled);

    if (info->has_nx) {
        KTEST_ASSERT((cpu_read_efer() & EFER_NXE) != 0);
        KTEST_ASSERT(controls->nx_enabled);
    }
    if (info->has_pge) {
        KTEST_ASSERT((cpu_read_cr4() & CR4_PGE) != 0);
        KTEST_ASSERT(controls->pge_enabled);
    }
    if (info->has_smep) {
        KTEST_ASSERT((cpu_read_cr4() & CR4_SMEP) != 0);
        KTEST_ASSERT(controls->smep_enabled);
    }
    if (info->has_smap) {
        KTEST_ASSERT((cpu_read_cr4() & CR4_SMAP) != 0);
        KTEST_ASSERT(controls->smap_enabled);
    }
}

void m1_test_gdt(void)
{
    struct gdt_pointer pointer;
    const struct gdt_entry *entries = gdt_get_entries();
    const struct tss *tss = gdt_get_tss();

    gdt_read_pointer(&pointer);

    KTEST_ASSERT(pointer.limit == (GDT_ENTRY_COUNT * 8u) - 1u);
    KTEST_ASSERT(pointer.base == (uint64_t)(uintptr_t)entries);
    KTEST_ASSERT(entries[0].access == 0);
    /*
     * Loading a segment descriptor sets its accessed bit, and LTR sets the
     * TSS busy bit. Verify the configuration bits while masking the bits the
     * CPU owns after the descriptors are installed.
     */
    KTEST_ASSERT((entries[1].access & 0xFEu) == 0x9A);
    KTEST_ASSERT((entries[1].granularity & 0x20u) != 0); /* Long mode. */
    KTEST_ASSERT((entries[2].access & 0xFEu) == 0x92);
    KTEST_ASSERT(entries[3].access == 0xF2);
    KTEST_ASSERT(entries[4].access == 0xFA);
    KTEST_ASSERT((entries[4].granularity & 0x20u) != 0);
    KTEST_ASSERT((entries[5].access & 0xFDu) == 0x89); /* TSS, busy allowed. */
    KTEST_ASSERT(entries[6].access == 0); /* TSS descriptor high half. */

    KTEST_ASSERT(cpu_read_cs() == GDT_KERNEL_CODE_SELECTOR);
    KTEST_ASSERT(cpu_read_ss() == GDT_KERNEL_DATA_SELECTOR);
    KTEST_ASSERT(cpu_read_ds() == GDT_KERNEL_DATA_SELECTOR);
    KTEST_ASSERT(cpu_read_es() == GDT_KERNEL_DATA_SELECTOR);
    KTEST_ASSERT(gdt_read_task_register() == GDT_TSS_SELECTOR);

    KTEST_ASSERT(tss->iomap_base == sizeof(struct tss));
    KTEST_ASSERT(tss->rsp0 != 0);
    KTEST_ASSERT((tss->rsp0 & 0xFu) == 0);
    KTEST_ASSERT(tss->ist1 != 0 && (tss->ist1 & 0xFu) == 0);
    KTEST_ASSERT(tss->ist2 != 0 && (tss->ist2 & 0xFu) == 0);
    KTEST_ASSERT(tss->ist3 != 0 && (tss->ist3 & 0xFu) == 0);
    KTEST_ASSERT(tss->ist1 != tss->ist2);
    KTEST_ASSERT(tss->ist2 != tss->ist3);
    KTEST_ASSERT(tss->ist1 >= (uint64_t)(uintptr_t)__kernel_start);
    KTEST_ASSERT(tss->ist1 < (uint64_t)(uintptr_t)__kernel_end);
}

void m1_test_idt(void)
{
    struct idt_pointer pointer;
    uint64_t kernel_start = (uint64_t)(uintptr_t)__kernel_start;
    uint64_t kernel_end = (uint64_t)(uintptr_t)__kernel_end;

    idt_read_pointer(&pointer);

    KTEST_ASSERT(pointer.limit == (IDT_ENTRY_COUNT * sizeof(struct idt_entry)) - 1u);
    KTEST_ASSERT(pointer.base == (uint64_t)(uintptr_t)idt_get_entry(0));

    for (unsigned int vector = 0; vector < IDT_ENTRY_COUNT; vector++) {
        const struct idt_entry *entry = idt_get_entry(vector);
        uint64_t handler;

        KTEST_ASSERT(entry != NULL);
        KTEST_ASSERT((entry->type_attributes & 0x80u) != 0);
        KTEST_ASSERT((entry->type_attributes & 0x0Fu) == 0x0Eu);
        KTEST_ASSERT(entry->selector == GDT_KERNEL_CODE_SELECTOR);
        KTEST_ASSERT(entry->reserved == 0);

        handler = (uint64_t)entry->offset_low |
                  ((uint64_t)entry->offset_middle << 16) |
                  ((uint64_t)entry->offset_high << 32);
        KTEST_ASSERT(handler >= kernel_start);
        KTEST_ASSERT(handler < kernel_end);

        if (vector == EXC_DOUBLE_FAULT) {
            KTEST_ASSERT(entry->ist == IST_DOUBLE_FAULT);
        } else if (vector == EXC_NMI) {
            KTEST_ASSERT(entry->ist == IST_NMI);
        } else if (vector == EXC_MACHINE_CHECK) {
            KTEST_ASSERT(entry->ist == IST_MACHINE_CHECK);
        } else {
            KTEST_ASSERT(entry->ist == 0);
        }
    }

    KTEST_ASSERT(idt_get_entry(EXC_BREAKPOINT)->type_attributes == 0xEE);
}

void m1_test_pic(void)
{
    KTEST_ASSERT(pic_read_masks() == 0xFFFFu);
}

void m1_test_breakpoint(void)
{
    struct exception_record record;

    exception_probe_arm(EXC_BREAKPOINT, &record);
    exc_probe_breakpoint();
    exception_probe_disarm();

    KTEST_ASSERT(record.valid);
    KTEST_ASSERT(record.vector == EXC_BREAKPOINT);
    KTEST_ASSERT(record.error_code == 0);
    KTEST_ASSERT(record.rip != 0);
    KTEST_ASSERT(record.cs == GDT_KERNEL_CODE_SELECTOR);
    KTEST_ASSERT(record.rsp >= (uint64_t)(uintptr_t)kernel_stack_bottom);
    KTEST_ASSERT(record.rsp < (uint64_t)(uintptr_t)kernel_stack_top);
    KTEST_ASSERT(record.ss == GDT_KERNEL_DATA_SELECTOR);
    KTEST_ASSERT(record.cr3 != 0);
}

void m1_test_invalid_opcode(void)
{
    struct exception_record record;

    exception_probe_arm(EXC_INVALID_OPCODE, &record);
    exc_probe_ud2();
    exception_probe_disarm();

    KTEST_ASSERT(record.valid);
    KTEST_ASSERT(record.vector == EXC_INVALID_OPCODE);
    KTEST_ASSERT(record.error_code == 0);
    KTEST_ASSERT(record.rip != 0);
    KTEST_ASSERT(record.cs == GDT_KERNEL_CODE_SELECTOR);
}

void m1_test_general_protection(void)
{
    struct exception_record record;

    exception_probe_arm(EXC_GENERAL_PROTECTION, &record);
    exc_probe_general_protection();
    exception_probe_disarm();

    KTEST_ASSERT(record.valid);
    KTEST_ASSERT(record.vector == EXC_GENERAL_PROTECTION);
    KTEST_ASSERT(record.error_code == GDT_TSS_SELECTOR);
    KTEST_ASSERT(record.rip != 0);
    KTEST_ASSERT(cpu_read_ds() == GDT_KERNEL_DATA_SELECTOR);
}

void m1_test_page_fault(void)
{
    struct exception_record record;
    struct page_fault_error decoded;
    volatile const uint64_t *fault_address =
        (volatile const uint64_t *)(uintptr_t)M1_UNMAPPED_ADDRESS;
    uint64_t value;

    exception_probe_arm(EXC_PAGE_FAULT, &record);
    value = exc_probe_read(fault_address);
    exception_probe_disarm();

    KTEST_ASSERT(record.valid);
    KTEST_ASSERT(record.vector == EXC_PAGE_FAULT);
    KTEST_ASSERT(record.cr2 == M1_UNMAPPED_ADDRESS);
    KTEST_ASSERT(record.rip != 0);
    KTEST_ASSERT(page_fault_decode(record.error_code, &decoded));
    KTEST_ASSERT(!decoded.present);
    KTEST_ASSERT(!decoded.write);
    KTEST_ASSERT(!decoded.user);
    KTEST_ASSERT(!decoded.instruction);
    (void)value;
}

void m1_test_page_fault_decode(void)
{
    struct page_fault_error decoded;
    char description[256];

    KTEST_ASSERT(page_fault_decode(0x00, &decoded));
    KTEST_ASSERT(!decoded.present && !decoded.write && !decoded.user);
    KTEST_ASSERT(page_fault_decode(0x02, &decoded));
    KTEST_ASSERT(!decoded.present && decoded.write);
    KTEST_ASSERT(page_fault_decode(0x04, &decoded));
    KTEST_ASSERT(decoded.user);
    KTEST_ASSERT(page_fault_decode(0x08, &decoded));
    KTEST_ASSERT(decoded.reserved);
    KTEST_ASSERT(page_fault_decode(0x10, &decoded));
    KTEST_ASSERT(decoded.instruction);
    KTEST_ASSERT(page_fault_decode(0x20, &decoded));
    KTEST_ASSERT(decoded.protection_key);
    KTEST_ASSERT(page_fault_decode(0x40, &decoded));
    KTEST_ASSERT(decoded.shadow_stack);
    KTEST_ASSERT(page_fault_decode(0x80, &decoded));
    KTEST_ASSERT(decoded.sgx);

    page_fault_format(0x12, description, sizeof(description));
    KTEST_ASSERT(strlen(description) > 0);
    KTEST_ASSERT(exception_has_error_code(EXC_DOUBLE_FAULT));
    KTEST_ASSERT(exception_has_error_code(EXC_GENERAL_PROTECTION));
    KTEST_ASSERT(exception_has_error_code(EXC_PAGE_FAULT));
    KTEST_ASSERT(!exception_has_error_code(EXC_BREAKPOINT));
    KTEST_ASSERT(!exception_has_error_code(EXC_INVALID_OPCODE));
}

void m1_test_symbols(void)
{
    const char *name = NULL;
    uint64_t offset = 0;
    uint64_t symbol_address = 0;
    char description[128];

    KTEST_ASSERT(symbols_count() >= 20);
    KTEST_ASSERT(symbols_lookup((uint64_t)(uintptr_t)&kmain, &name, &offset,
                                &symbol_address));
    KTEST_ASSERT(name != NULL);
    KTEST_ASSERT(strcmp(name, "kmain") == 0);
    KTEST_ASSERT(offset == 0);
    KTEST_ASSERT(symbol_address == (uint64_t)(uintptr_t)&kmain);

    KTEST_ASSERT(symbols_lookup((uint64_t)(uintptr_t)_start, &name, &offset,
                                NULL));
    KTEST_ASSERT(name != NULL);
    KTEST_ASSERT(strcmp(name, "_start") == 0);

    KTEST_ASSERT(symbols_format((uint64_t)(uintptr_t)&kmain, description,
                                sizeof(description)) > 0);
    KTEST_ASSERT(strcmp(description, "kmain") == 0);
}

static KERNEL_NOINLINE size_t unwind_capture_leaf(struct stack_frame *frames,
                                                   size_t capacity)
{
    uint64_t frame_pointer;

    __asm__ volatile("mov %%rbp, %0" : "=r"(frame_pointer));
    return unwind_capture(frame_pointer, 0, frames, capacity);
}

static KERNEL_NOINLINE size_t unwind_middle(struct stack_frame *frames,
                                            size_t capacity)
{
    size_t count = unwind_capture_leaf(frames, capacity);

    __asm__ volatile("" : "+r"(count) : : "memory");
    return count;
}

static KERNEL_NOINLINE size_t unwind_outer(struct stack_frame *frames,
                                           size_t capacity)
{
    size_t count = unwind_middle(frames, capacity);

    __asm__ volatile("" : "+r"(count) : : "memory");
    return count;
}

void m1_test_unwind(void)
{
    struct stack_frame frames[16];
    size_t count = unwind_outer(frames, ARRAY_SIZE(frames));
    bool saw_middle = false;
    bool saw_outer = false;
    bool saw_test = false;

    KTEST_ASSERT(count >= 4);

    for (size_t i = 0; i < count; i++) {
        KTEST_ASSERT(frames[i].address != 0);
        KTEST_ASSERT(frames[i].symbol != NULL);
        if (strncmp(frames[i].symbol, "unwind_middle", 13) == 0) {
            saw_middle = true;
        }
        if (strncmp(frames[i].symbol, "unwind_outer", 12) == 0) {
            saw_outer = true;
        }
        if (strncmp(frames[i].symbol, "m1_test_unwind", 14) == 0) {
            saw_test = true;
        }
    }

    KTEST_ASSERT(saw_middle);
    KTEST_ASSERT(saw_outer);
    KTEST_ASSERT(saw_test);
}

void m1_test_fb_pixels(void)
{
    const struct fb_info *info = fb_get_info();
    uint64_t x;
    uint64_t y;
    uint32_t pixel;

    KTEST_ASSERT(info != NULL);
    KTEST_ASSERT(info->width > 32 && info->height > 32);
    KTEST_ASSERT(info->scale >= 1);

    x = info->width / 2;
    y = info->height / 2;
    fb_fill_rect(x, y, 16, 16, FB_COLOR_GREEN);
    pixel = fb_read_pixel(x + 8, y + 8);

    KTEST_ASSERT((pixel & 0x00FF00u) != 0);
    KTEST_ASSERT((pixel & 0xFF00FFu) == 0);
}

void m1_test_fb_console(void)
{
    const struct fb_info *info = fb_get_info();
    uint64_t column;
    uint64_t row;
    uint64_t cell_width;
    uint64_t cell_height;
    uint64_t x;
    uint64_t y;
    uint64_t foreground = 0;
    uint64_t background = 0;

    KTEST_ASSERT(info != NULL);

    fb_console_write("\n", 1);
    fb_console_get_cursor(&column, &row);
    KTEST_ASSERT(column == 0);

    fb_console_write("W", 1);
    cell_width = (uint64_t)FB_FONT_WIDTH * info->scale;
    cell_height = (uint64_t)FB_FONT_HEIGHT * info->scale;
    x = column * cell_width;
    y = row * cell_height;

    for (uint64_t py = 0; py < cell_height; py++) {
        for (uint64_t px = 0; px < cell_width; px++) {
            uint32_t pixel = fb_read_pixel(x + px, y + py);
            if (pixel == 0) {
                background++;
            } else {
                foreground++;
            }
        }
    }

    KTEST_ASSERT(foreground > 0);
    KTEST_ASSERT(background > 0);
    KTEST_ASSERT(foreground + background == cell_width * cell_height);
}

static KERNEL_NOINLINE void panic_fault_leaf(void)
{
    volatile const uint64_t *address =
        (volatile const uint64_t *)(uintptr_t)M1_UNMAPPED_ADDRESS;
    (void)*address;
}

static KERNEL_NOINLINE void panic_fault_middle(void)
{
    panic_fault_leaf();
    __asm__ volatile("" : : : "memory");
}

KERNEL_NORETURN void m1_panic_injection(void)
{
    kprintf("[TEST] panic.injection ... ARMED (deliberate page fault)\n");
    panic_fault_middle();
    kpanic("panic injection returned unexpectedly");
}
