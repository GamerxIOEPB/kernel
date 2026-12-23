#ifndef KERNEL_M54_TESTS_H
#define KERNEL_M54_TESTS_H

void m54_test_perf_getpid(void);
void m54_test_perf_fork(void);
void m54_test_perf_vfs(void);
void m54_test_perf_futex(void);
void m54_test_perf_report(void);
void m54_test_ci_contract(void);
void m54_test_syscall_table(void);

#endif /* KERNEL_M54_TESTS_H */
