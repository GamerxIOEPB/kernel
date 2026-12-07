#ifndef KERNEL_PERCPU_H
#define KERNEL_PERCPU_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/compiler.h>
#include <kernel/gdt.h>

#define PERCPU_GUARD_SIZE 4096u
#define PERCPU_BOOT_STACK_SIZE (32u * 1024u)
#define PERCPU_IDLE_STACK_SIZE (32u * 1024u)
#define PERCPU_IST_STACK_SIZE (16u * 1024u)

/*
 * Stack kinds are part of the scheduler contract: idle threads run on the
 * per-CPU idle stack, while adopted boot contexts report the stack they were
 * already using.
 */
enum percpu_stack_kind {
    PERCPU_STACK_BOOT = 0,
    PERCPU_STACK_IDLE,
    PERCPU_STACK_DOUBLE_FAULT,
    PERCPU_STACK_NMI,
    PERCPU_STACK_MACHINE_CHECK,
    PERCPU_STACK_COUNT,
};

/*
 * One instance per possible CPU. The first member is the self pointer read
 * through %gs:0 by percpu_current(). Stack guards are separate pages directly
 * below each stack and are unmapped by paging_init().
 */
struct percpu {
    struct percpu *self;

    /*
     * Syscall entry reads these two fields through %gs before it has a C
     * stack. They must stay at fixed offsets: 8 is the top of the kernel
     * stack to use for the syscall frame, and 16 receives the interrupted
     * user RSP. See kernel/arch/x86_64/usermode.asm.
     */
    uint64_t syscall_stack_top;
    uint64_t syscall_user_rsp;

    /*
     * KPTI transition state read directly by the ring-3 entry/return stubs
     * through %gs. kernel_cr3 is the full kernel PML4 installed while any
     * kernel C code runs; user_cr3 is the minimal process PML4 to restore
     * immediately before iretq. The counters are written by assembly with
     * locked increments so they can be summed without stopping other CPUs.
     */
    uint64_t kernel_cr3;
    uint64_t user_cr3;
    volatile uint64_t kpti_user_entries;
    volatile uint64_t kpti_user_returns;

    /*
     * MSR_IA32_FS_BASE is shared by the kernel stack guard (%fs:0x28) and
     * user TLS. Entry assembly saves the interrupted user base here and
     * installs kernel_fs_base; return assembly restores user_fs_base only
     * immediately before iretq. Offsets are fixed for assembly.
     */
    uint64_t kernel_fs_base;
    uint64_t user_fs_base;
    bool pcid_enabled;

    uint32_t index;
    uint32_t lapic_id;
    uint32_t apic_version;
    bool is_bsp;
    bool online;
    bool timer_started;
    uint64_t kernel_stack_top;
    uint64_t exception_depth;
    uint64_t timer_ticks;
    uint64_t ipi_count;

    /*
     * Boot and idle contexts on this CPU read their compiler canary through
     * %fs:0x28. stack_protector.c seats one distinct value per possible CPU;
     * AP entry assembly binds this address before entering C.
     */
    uint64_t stack_guard;

    struct gdt_entry gdt_entries[GDT_ENTRY_COUNT];
    struct gdt_pointer gdt_pointer;
    struct tss tss;

    uint8_t boot_stack_guard[PERCPU_GUARD_SIZE] KERNEL_ALIGNED(4096);
    uint8_t boot_stack[PERCPU_BOOT_STACK_SIZE] KERNEL_ALIGNED(16);
    uint8_t idle_stack_guard[PERCPU_GUARD_SIZE] KERNEL_ALIGNED(4096);
    uint8_t idle_stack[PERCPU_IDLE_STACK_SIZE] KERNEL_ALIGNED(16);
    uint8_t double_fault_stack_guard[PERCPU_GUARD_SIZE] KERNEL_ALIGNED(4096);
    uint8_t double_fault_stack[PERCPU_IST_STACK_SIZE] KERNEL_ALIGNED(16);
    uint8_t nmi_stack_guard[PERCPU_GUARD_SIZE] KERNEL_ALIGNED(4096);
    uint8_t nmi_stack[PERCPU_IST_STACK_SIZE] KERNEL_ALIGNED(16);
    uint8_t machine_check_stack_guard[PERCPU_GUARD_SIZE] KERNEL_ALIGNED(4096);
    uint8_t machine_check_stack[PERCPU_IST_STACK_SIZE] KERNEL_ALIGNED(16);
} KERNEL_ALIGNED(4096);

void percpu_init(void);
void percpu_init_ap(uint32_t index, uint32_t lapic_id);
void percpu_unmap_guards(void);
void percpu_report(void);

struct percpu *percpu_current(void);
struct percpu *percpu_current_or_bsp(void);
struct percpu *percpu_get(uint32_t index);
struct percpu *percpu_bsp(void);

uint32_t percpu_index(void);
uint32_t percpu_cpu_count(void);
uint32_t percpu_online_count(void);
bool percpu_cpu_is_online(uint32_t index);
void percpu_mark_online(uint32_t index);
uint32_t percpu_find_by_lapic_id(uint32_t lapic_id);

uint64_t percpu_stack_guard(uint32_t index, unsigned int stack);
uint64_t percpu_stack_bottom(uint32_t index, unsigned int stack);

#endif /* KERNEL_PERCPU_H */
