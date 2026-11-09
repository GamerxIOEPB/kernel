#ifndef KERNEL_STACK_PROTECTOR_H
#define KERNEL_STACK_PROTECTOR_H

#include <stdbool.h>
#include <stdint.h>

#include <kernel/compiler.h>

/*
 * Compiler-generated stack canaries read and verify one 64-bit guard through
 * %fs:0x28. Each CPU has a boot guard in its struct percpu, and each scheduler
 * thread has its own guard. The scheduler binds MSR_IA32_FS_BASE so that the
 * active guard is the one belonging to the running thread.
 *
 * The legacy __stack_chk_guard symbol remains defined and is initialized to
 * the bootstrap guard so modules built against the older global-guard ABI
 * still resolve and run. New kernel and module objects use the TLS guard.
 */
#define STACK_GUARD_FS_OFFSET 0x28u

extern uintptr_t __stack_chk_guard;

void stack_protector_init(void);
void stack_protector_rebind_bsp(void);
void stack_protector_report(void);
void stack_protector_topology_report(void);
bool stack_protector_ready(void);

/* The active guard, read from %fs:0x28. */
uint64_t stack_protector_guard(void);
uint64_t stack_protector_current_guard(void);
const char *stack_protector_source(void);
bool stack_protector_check(uint64_t value);
uint64_t stack_protector_fail_count(void);

/* Per-CPU boot guards and per-thread canary generation. */
uint64_t stack_protector_cpu_guard(uint32_t cpu);
uint64_t stack_protector_cpu_base(uint32_t cpu);
uint64_t stack_protector_next_canary(void);

/*
 * Bind %fs so that %fs:STACK_GUARD_FS_OFFSET names guard_address. These
 * functions deliberately carry no compiler canary: changing the base before
 * the final context switch must not make the caller's own epilogue check
 * against the next thread's guard.
 */
KERNEL_NOINLINE KERNEL_NO_STACK_PROTECTOR
void stack_protector_bind_guard(uint64_t *guard_address);

KERNEL_NORETURN void stack_protector_fail(void);
KERNEL_NORETURN void __stack_chk_fail(void);

#endif /* KERNEL_STACK_PROTECTOR_H */
