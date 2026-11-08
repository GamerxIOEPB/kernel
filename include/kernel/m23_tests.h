#ifndef KERNEL_M23_TESTS_H
#define KERNEL_M23_TESTS_H

#include <kernel/compiler.h>

void m23_test_stack_canary(void);
void m23_test_stack_instrumentation(void);
KERNEL_NORETURN void m23_canary_panic_probe(void);

#endif /* KERNEL_M23_TESTS_H */
