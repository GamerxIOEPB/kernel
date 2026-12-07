#ifndef KERNEL_M49_TESTS_H
#define KERNEL_M49_TESTS_H

void m49_test_thread_clone(void);
void m49_test_thread_shared_vm(void);
void m49_test_thread_futex(void);
void m49_test_thread_exit(void);
void m49_test_smp_user_run(void);
void m49_test_smp_tlb(void);
void m49_test_syscall_table(void);

#endif /* KERNEL_M49_TESTS_H */
