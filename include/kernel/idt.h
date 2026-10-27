#ifndef KERNEL_IDT_H
#define KERNEL_IDT_H

#include <stdint.h>

#include <kernel/compiler.h>

#define IDT_ENTRY_COUNT 256u

struct idt_entry {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t ist;
    uint8_t type_attributes;
    uint16_t offset_middle;
    uint32_t offset_high;
    uint32_t reserved;
} KERNEL_PACKED;

struct idt_pointer {
    uint16_t limit;
    uint64_t base;
} KERNEL_PACKED;

void idt_init(void);
void idt_load(void);
void idt_read_pointer(struct idt_pointer *pointer);
const struct idt_entry *idt_get_entry(unsigned int vector);

#endif /* KERNEL_IDT_H */
