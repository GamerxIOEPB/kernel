#ifndef KERNEL_M30_TESTS_H
#define KERNEL_M30_TESTS_H

void m30_test_canary_rotate(void);
void m30_test_canary_user_syscalls(void);
void m30_test_canary_user_irq(void);
void m30_test_canary_thread_lifecycle(void);
void m30_test_syscall_table(void);

#endif /* KERNEL_M30_TESTS_H */
