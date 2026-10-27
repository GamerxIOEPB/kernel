#ifndef KERNEL_M1_TESTS_H
#define KERNEL_M1_TESTS_H

#include <kernel/compiler.h>

/*
 * Milestone M1 CPU, exception, diagnostics, and framebuffer self-tests.
 * Each function reports through KTEST_ASSERT and is run by ktest_run().
 */

void m1_test_cpuid(void);
void m1_test_msr(void);
void m1_test_cpu_controls(void);
void m1_test_gdt(void);
void m1_test_idt(void);
void m1_test_pic(void);
void m1_test_breakpoint(void);
void m1_test_invalid_opcode(void);
void m1_test_general_protection(void);
void m1_test_page_fault(void);
void m1_test_page_fault_decode(void);
void m1_test_symbols(void);
void m1_test_unwind(void);
void m1_test_fb_pixels(void);
void m1_test_fb_console(void);

KERNEL_NORETURN void m1_panic_injection(void);

#endif /* KERNEL_M1_TESTS_H */
