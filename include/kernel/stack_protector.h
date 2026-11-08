#ifndef KERNEL_STACK_PROTECTOR_H
#define KERNEL_STACK_PROTECTOR_H

#include <stdbool.h>
#include <stdint.h>

#include <kernel/compiler.h>

/*
 * Compiler-generated stack canaries use one 64-bit global guard. The guard is
 * installed once on the bootstrap processor before any instrumented kernel
 * function can return, and it is never changed afterwards.
 */
extern uintptr_t __stack_chk_guard;

void stack_protector_init(void);
void stack_protector_report(void);
bool stack_protector_ready(void);
uint64_t stack_protector_guard(void);
const char *stack_protector_source(void);
bool stack_protector_check(uint64_t value);
uint64_t stack_protector_fail_count(void);

KERNEL_NORETURN void stack_protector_fail(void);
KERNEL_NORETURN void __stack_chk_fail(void);

#endif /* KERNEL_STACK_PROTECTOR_H */
