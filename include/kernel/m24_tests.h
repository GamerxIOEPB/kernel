#ifndef KERNEL_M24_TESTS_H
#define KERNEL_M24_TESTS_H

#include <kernel/compiler.h>

void m24_test_stack_percpu(void);
void m24_test_stack_task(void);
void m24_test_stack_module(void);
void m24_test_syscall_table(void);
void m24_test_user_program(void);

KERNEL_NORETURN void m24_module_canary_panic_probe(void);

#endif /* KERNEL_M24_TESTS_H */
