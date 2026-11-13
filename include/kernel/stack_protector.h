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
 *
 * M30 rotates the TLS guard at ring-3 boundaries, where no instrumented
 * kernel frame is live. Rotation must never happen while an instrumented
 * frame that saved the previous value can still execute its epilogue.
 */
#define STACK_GUARD_FS_OFFSET 0x28u

/*
 * Keep these values in sync with kernel/arch/x86_64/usermode.asm and
 * kernel/arch/x86_64/segments.asm. They are assembly immediates, not part of
 * a generated ABI.
 */
enum stack_rotation_reason {
    STACK_ROTATE_SYSCALL_ENTRY = 1,
    STACK_ROTATE_SYSCALL_EXIT = 2,
    STACK_ROTATE_IRQ_ENTRY = 3,
    STACK_ROTATE_IRQ_EXIT = 4,
    STACK_ROTATE_INITIAL_ENTRY = 5,
    STACK_ROTATE_TEST = 6,
    STACK_ROTATE_REASON_COUNT = 7
};

struct stack_rotation_stats {
    uint64_t total;
    uint64_t seeds;
    uint64_t retires;
    uint64_t reasons[STACK_ROTATE_REASON_COUNT];
};

extern uintptr_t __stack_chk_guard;

void stack_protector_init(void);
void stack_protector_rebind_bsp(void);
void stack_protector_report(void);
void stack_protector_topology_report(void);
void stack_protector_rotation_report(void);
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
void stack_protector_retire_guard(uint64_t *guard_address);
void stack_protector_rotation_snapshot(struct stack_rotation_stats *stats);

/*
 * Install a fresh guard in %fs:0x28. The caller must be at a ring-3 boundary
 * with no live instrumented kernel frame, and the function itself must carry
 * no compiler canary. Returns the new value.
 */
KERNEL_NOINLINE KERNEL_NO_STACK_PROTECTOR
uint64_t stack_protector_rotate_current(uint32_t reason);

/*
 * Low-level guard store used by the safe-point test to restore the previous
 * value before returning to an instrumented frame. Production code rotates
 * through stack_protector_rotate_current() instead.
 */
KERNEL_NOINLINE KERNEL_NO_STACK_PROTECTOR
void stack_protector_set_current_guard(uint64_t value);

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
