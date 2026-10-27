#include <stddef.h>
#include <stdint.h>

#include <kernel/compiler.h>
#include <kernel/cpu.h>
#include <kernel/gdt.h>
#include <kernel/panic.h>
#include <kernel/string.h>

#define IST_STACK_SIZE (16u * 1024u)

_Static_assert(sizeof(struct gdt_entry) == 8,
               "GDT descriptors must be exactly eight bytes");
_Static_assert(sizeof(struct tss) == 104,
               "64-bit TSS layout must be 104 bytes");
_Static_assert(GDT_ENTRY_COUNT == 7,
               "GDT layout constants and entry count must agree");

extern char kernel_stack_top[];

static struct gdt_entry gdt_entries[GDT_ENTRY_COUNT];
static struct gdt_pointer gdt_pointer;
static struct tss kernel_tss;

static uint8_t double_fault_stack[IST_STACK_SIZE] KERNEL_ALIGNED(16);
static uint8_t nmi_stack[IST_STACK_SIZE] KERNEL_ALIGNED(16);
static uint8_t machine_check_stack[IST_STACK_SIZE] KERNEL_ALIGNED(16);

static void gdt_set_entry(unsigned int index, uint32_t base, uint32_t limit,
                          uint8_t access, uint8_t granularity)
{
    struct gdt_entry *entry = &gdt_entries[index];

    entry->limit_low = (uint16_t)(limit & 0xFFFFu);
    entry->base_low = (uint16_t)(base & 0xFFFFu);
    entry->base_middle = (uint8_t)((base >> 16) & 0xFFu);
    entry->access = access;
    entry->granularity = (uint8_t)(((limit >> 16) & 0x0Fu) | (granularity & 0xF0u));
    entry->base_high = (uint8_t)((base >> 24) & 0xFFu);
}

static void gdt_set_tss_entry(unsigned int index, uint64_t base, uint32_t limit)
{
    /*
     * A 64-bit TSS descriptor occupies two 8-byte GDT slots. Using an
     * explicitly encoded pair avoids relying on compiler layout for the
     * non-contiguous high base bits.
     */
    uint64_t low = 0;
    uint64_t high = 0;

    low |= (uint64_t)(limit & 0xFFFFu);
    low |= (uint64_t)(base & 0xFFFFu) << 16;
    low |= (uint64_t)((base >> 16) & 0xFFu) << 32;
    low |= (uint64_t)0x89u << 40;             /* Present, 64-bit available TSS. */
    low |= (uint64_t)((limit >> 16) & 0x0Fu) << 48;
    low |= (uint64_t)((base >> 24) & 0xFFu) << 56;
    high = base >> 32;

    memcpy(&gdt_entries[index], &low, sizeof(low));
    memcpy(&gdt_entries[index + 1], &high, sizeof(high));
}

static void tss_init(void)
{
    memset(&kernel_tss, 0, sizeof(kernel_tss));

    kernel_tss.rsp0 = (uint64_t)(uintptr_t)kernel_stack_top;
    kernel_tss.ist1 = (uint64_t)(uintptr_t)(double_fault_stack + IST_STACK_SIZE);
    kernel_tss.ist2 = (uint64_t)(uintptr_t)(nmi_stack + IST_STACK_SIZE);
    kernel_tss.ist3 = (uint64_t)(uintptr_t)(machine_check_stack + IST_STACK_SIZE);
    kernel_tss.iomap_base = (uint16_t)sizeof(kernel_tss);
}

void gdt_load(const struct gdt_pointer *pointer, uint16_t tss_selector);

void gdt_init(void)
{
    memset(gdt_entries, 0, sizeof(gdt_entries));

    gdt_set_entry(0, 0, 0, 0, 0); /* Null descriptor. */
    gdt_set_entry(1, 0, 0xFFFFFu, 0x9Au, 0xAFu); /* Kernel code, DPL 0, long. */
    gdt_set_entry(2, 0, 0xFFFFFu, 0x92u, 0xCFu); /* Kernel data, DPL 0. */
    gdt_set_entry(3, 0, 0xFFFFFu, 0xF2u, 0xCFu); /* User data, DPL 3. */
    gdt_set_entry(4, 0, 0xFFFFFu, 0xFAu, 0xAFu); /* User code, DPL 3, long. */

    tss_init();
    gdt_set_tss_entry(5, (uint64_t)(uintptr_t)&kernel_tss,
                      (uint32_t)(sizeof(kernel_tss) - 1u));

    gdt_pointer.limit = (uint16_t)(sizeof(gdt_entries) - 1u);
    gdt_pointer.base = (uint64_t)(uintptr_t)gdt_entries;

    gdt_load(&gdt_pointer, GDT_TSS_SELECTOR);

    KASSERT(cpu_read_cs() == GDT_KERNEL_CODE_SELECTOR);
    KASSERT(cpu_read_ss() == GDT_KERNEL_DATA_SELECTOR);
    KASSERT(gdt_read_task_register() == GDT_TSS_SELECTOR);
}

void gdt_read_pointer(struct gdt_pointer *pointer)
{
    __asm__ volatile("sgdt %0" : "=m"(*pointer));
}

uint16_t gdt_read_task_register(void)
{
    uint16_t selector;
    __asm__ volatile("str %0" : "=r"(selector));
    return selector;
}

const struct gdt_entry *gdt_get_entries(void)
{
    return gdt_entries;
}

const struct tss *gdt_get_tss(void)
{
    return &kernel_tss;
}
