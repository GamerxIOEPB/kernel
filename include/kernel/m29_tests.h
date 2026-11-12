#ifndef KERNEL_M29_TESTS_H
#define KERNEL_M29_TESTS_H

void m29_test_cet_cpuid(void);
void m29_test_cet_controls(void);
void m29_test_cet_decode(void);
void m29_test_shadow_stack_map(void);
void m29_test_shadow_stack_fork_copy(void);
void m29_test_user_vector21(void);
void m29_test_shadow_stack_user(void);
void m29_test_ibt(void);
void m29_test_syscall_table(void);

#endif /* KERNEL_M29_TESTS_H */
