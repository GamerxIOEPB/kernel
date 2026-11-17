#include <stddef.h>
#include <stdint.h>

#include <kernel/compiler.h>
#include <kernel/cpu.h>
#include <kernel/gdt.h>
#include <kernel/panic.h>
#include <kernel/percpu.h>
#include <kernel/string.h>

_Static_assert(sizeof(struct gdt_entry) == 8,
               "GDT descriptors must be exactly eight bytes");
_Static_assert(sizeof(struct tss) == 104,
               "64-bit TSS layout must be 104 bytes");
_Static_assert(GDT_ENTRY_COUNT == 7,
               "GDT layout constants and entry count must agree");

void gdt_load(const struct gdt_pointer *pointer, uint16_t tss_selector);

static void gdt_set_entry(struct gdt_entry *entries, unsigned int index,
                          uint32_t base, uint32_t limit, uint8_t access,
                          uint8_t granularity)
{
    struct gdt_entry *entry = &entries[index];

    entry->limit_low = (uint16_t)(limit & 0xFFFFu);
    entry->base_low = (uint16_t)(base & 0xFFFFu);
    entry->base_middle = (uint8_t)((base >> 16) & 0xFFu);
    entry->access = access;
    entry->granularity = (uint8_t)(((limit >> 16) & 0x0Fu) | (granularity & 0xF0u));
    entry->base_high = (uint8_t)((base >> 24) & 0xFFu);
}

static void gdt_set_tss_entry(struct gdt_entry *entries, unsigned int index,
                              uint64_t base, uint32_t limit)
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

    memcpy(&entries[index], &low, sizeof(low));
    memcpy(&entries[index + 1], &high, sizeof(high));
}

static void tss_init(struct percpu *cpu)
{
    memset(&cpu->tss, 0, sizeof(cpu->tss));

    cpu->tss.rsp0 = cpu->kernel_stack_top;
    cpu->tss.ist1 = (uint64_t)(uintptr_t)(cpu->double_fault_stack +
                                          PERCPU_IST_STACK_SIZE);
    cpu->tss.ist2 = (uint64_t)(uintptr_t)(cpu->nmi_stack +
                                          PERCPU_IST_STACK_SIZE);
    cpu->tss.ist3 = (uint64_t)(uintptr_t)(cpu->machine_check_stack +
                                          PERCPU_IST_STACK_SIZE);
    cpu->tss.iomap_base = (uint16_t)sizeof(cpu->tss);
}

static void gdt_build(struct percpu *cpu)
{
    struct gdt_entry *entries = cpu->gdt_entries;

    memset(entries, 0, sizeof(cpu->gdt_entries));

    gdt_set_entry(entries, 0, 0, 0, 0, 0); /* Null descriptor. */
    gdt_set_entry(entries, 1, 0, 0xFFFFFu, 0x9Au, 0xAFu); /* Kernel code. */
    gdt_set_entry(entries, 2, 0, 0xFFFFFu, 0x92u, 0xCFu); /* Kernel data. */
    gdt_set_entry(entries, 3, 0, 0xFFFFFu, 0xF2u, 0xCFu); /* User data. */
    gdt_set_entry(entries, 4, 0, 0xFFFFFu, 0xFAu, 0xAFu); /* User code. */

    tss_init(cpu);
    gdt_set_tss_entry(entries, 5, (uint64_t)(uintptr_t)&cpu->tss,
                      (uint32_t)(sizeof(cpu->tss) - 1u));

    cpu->gdt_pointer.limit = (uint16_t)(sizeof(cpu->gdt_entries) - 1u);
    cpu->gdt_pointer.base = (uint64_t)(uintptr_t)entries;
}

static void gdt_install(struct percpu *cpu)
{
    gdt_build(cpu);
    gdt_load(&cpu->gdt_pointer, GDT_TSS_SELECTOR);

    /*
     * Loading a data selector clears the GS base established by WRMSR. The
     * per-CPU self-pointer is the one invariant every C path depends on, and
     * function-entry instrumentation reads it from %gs:0 on the very next
     * call, so restore it with inline asm before any instrumented helper runs.
     */
    {
        uint64_t base = (uint64_t)(uintptr_t)cpu;

        __asm__ volatile("wrmsr"
                         :
                         : "c"(MSR_IA32_GS_BASE), "a"((uint32_t)base),
                           "d"((uint32_t)(base >> 32))
                         : "memory");
    }

    KASSERT(cpu_read_cs() == GDT_KERNEL_CODE_SELECTOR);
    KASSERT(cpu_read_ss() == GDT_KERNEL_DATA_SELECTOR);
    KASSERT(gdt_read_task_register() == GDT_TSS_SELECTOR);
}

void gdt_init(void)
{
    gdt_install(percpu_current());
}

void gdt_init_ap(uint32_t index)
{
    struct percpu *cpu = percpu_get(index);

    if (cpu == NULL) {
        kpanic("gdt: invalid AP index %u", index);
    }
    gdt_install(cpu);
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
    return percpu_current()->gdt_entries;
}

const struct tss *gdt_get_tss(void)
{
    return &percpu_current()->tss;
}
