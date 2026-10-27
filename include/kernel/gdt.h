#ifndef KERNEL_GDT_H
#define KERNEL_GDT_H

#include <stddef.h>
#include <stdint.h>

#include <kernel/compiler.h>

#define GDT_ENTRY_COUNT 7u

#define GDT_KERNEL_CODE_SELECTOR 0x08u
#define GDT_KERNEL_DATA_SELECTOR 0x10u
#define GDT_USER_DATA_SELECTOR   0x18u
#define GDT_USER_CODE_SELECTOR   0x20u
#define GDT_TSS_SELECTOR         0x28u

#define IST_DOUBLE_FAULT 1u
#define IST_NMI          2u
#define IST_MACHINE_CHECK 3u

struct gdt_entry {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t base_middle;
    uint8_t access;
    uint8_t granularity;
    uint8_t base_high;
} KERNEL_PACKED;

struct gdt_pointer {
    uint16_t limit;
    uint64_t base;
} KERNEL_PACKED;

struct tss {
    uint32_t reserved0;
    uint64_t rsp0;
    uint64_t rsp1;
    uint64_t rsp2;
    uint64_t reserved1;
    uint64_t ist1;
    uint64_t ist2;
    uint64_t ist3;
    uint64_t ist4;
    uint64_t ist5;
    uint64_t ist6;
    uint64_t ist7;
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iomap_base;
} KERNEL_PACKED;

void gdt_init(void);
void gdt_init_ap(uint32_t index);
void gdt_load(const struct gdt_pointer *pointer, uint16_t tss_selector);
void gdt_read_pointer(struct gdt_pointer *pointer);
uint16_t gdt_read_task_register(void);
const struct gdt_entry *gdt_get_entries(void);
const struct tss *gdt_get_tss(void);

#endif /* KERNEL_GDT_H */
