#ifndef KERNEL_M47_TESTS_H
#define KERNEL_M47_TESTS_H

void m47_test_basic(void);
void m47_test_argv_env(void);
void m47_test_fd_cloexec(void);
void m47_test_failure_atomic(void);
void m47_test_permissions(void);
void m47_test_syscall_table(void);

#endif /* KERNEL_M47_TESTS_H */
