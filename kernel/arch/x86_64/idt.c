#include <stddef.h>
#include <stdint.h>

#include <kernel/exceptions.h>
#include <kernel/gdt.h>
#include <kernel/idt.h>
#include <kernel/panic.h>
#include <kernel/string.h>

#define IDT_INTERRUPT_GATE 0x8Eu
#define IDT_DPL3_GATE      0xEEu

_Static_assert(sizeof(struct idt_entry) == 16,
               "IDT descriptors must be exactly sixteen bytes");
_Static_assert(IDT_ENTRY_COUNT == 256,
               "Long-mode IDT must contain 256 vectors");

extern const uintptr_t isr_stub_table[IDT_ENTRY_COUNT];

static struct idt_entry idt_entries[IDT_ENTRY_COUNT] KERNEL_ALIGNED(4096);
static struct idt_pointer idt_pointer;

static void idt_set_entry(unsigned int vector, uint64_t handler,
                          uint16_t selector, uint8_t ist, uint8_t attributes)
{
    struct idt_entry *entry = &idt_entries[vector];

    entry->offset_low = (uint16_t)(handler & 0xFFFFu);
    entry->selector = selector;
    entry->ist = ist & 0x7u;
    entry->type_attributes = attributes;
    entry->offset_middle = (uint16_t)((handler >> 16) & 0xFFFFu);
    entry->offset_high = (uint32_t)(handler >> 32);
    entry->reserved = 0;
}

static uint8_t idt_ist_for_vector(unsigned int vector)
{
    switch (vector) {
    case EXC_DOUBLE_FAULT:
        return IST_DOUBLE_FAULT;
    case EXC_NMI:
        return IST_NMI;
    case EXC_MACHINE_CHECK:
        return IST_MACHINE_CHECK;
    default:
        return 0;
    }
}

void idt_init(void)
{
    memset(idt_entries, 0, sizeof(idt_entries));

    for (unsigned int vector = 0; vector < IDT_ENTRY_COUNT; vector++) {
        uint8_t attributes = IDT_INTERRUPT_GATE;
        if (vector == EXC_BREAKPOINT || vector == EXC_OVERFLOW) {
            attributes = IDT_DPL3_GATE;
        }

        idt_set_entry(vector, (uint64_t)isr_stub_table[vector],
                      GDT_KERNEL_CODE_SELECTOR, idt_ist_for_vector(vector),
                      attributes);
    }

    idt_pointer.limit = (uint16_t)(sizeof(idt_entries) - 1u);
    idt_pointer.base = (uint64_t)(uintptr_t)idt_entries;

    idt_load();
}

void idt_load(void)
{
    __asm__ volatile("lidt %0" : : "m"(idt_pointer) : "memory");
}

void idt_read_pointer(struct idt_pointer *pointer)
{
    __asm__ volatile("sidt %0" : "=m"(*pointer));
}

const struct idt_entry *idt_get_entry(unsigned int vector)
{
    if (vector >= IDT_ENTRY_COUNT) {
        return NULL;
    }

    return &idt_entries[vector];
}

void idt_install_user_vector(unsigned int vector, uint64_t handler)
{
    if (vector >= IDT_ENTRY_COUNT || handler == 0) {
        return;
    }
    idt_set_entry(vector, handler, GDT_KERNEL_CODE_SELECTOR,
                  idt_ist_for_vector(vector), IDT_DPL3_GATE);
}

void idt_restore_vector(unsigned int vector)
{
    uint8_t attributes = IDT_INTERRUPT_GATE;

    if (vector >= IDT_ENTRY_COUNT) {
        return;
    }
    if (vector == EXC_BREAKPOINT || vector == EXC_OVERFLOW) {
        attributes = IDT_DPL3_GATE;
    }
    idt_set_entry(vector, (uint64_t)isr_stub_table[vector],
                  GDT_KERNEL_CODE_SELECTOR, idt_ist_for_vector(vector),
                  attributes);
}

uint64_t idt_table_address(void)
{
    return (uint64_t)(uintptr_t)idt_entries;
}

uint64_t idt_table_size(void)
{
    return sizeof(idt_entries);
}
