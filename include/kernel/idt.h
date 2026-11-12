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

/*
 * Test-only hooks. idt_install_user_vector() exposes one vector to CPL3 using
 * a caller-supplied stub; idt_restore_vector() reinstates the normal kernel
 * gate. Both are used by the M29 software vector-21 probe so the real
 * user-exception termination path can run without CET hardware.
 */
void idt_install_user_vector(unsigned int vector, uint64_t handler);
void idt_restore_vector(unsigned int vector);

/*
 * The IDT lives in a page-aligned table inside the kernel image. KPTI maps
 * the same physical page into every user address space so an interrupt can
 * be delivered while the process PML4 is active.
 */
uint64_t idt_table_address(void);
uint64_t idt_table_size(void);

#endif /* KERNEL_IDT_H */
