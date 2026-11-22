#ifndef KERNEL_M43_TESTS_H
#define KERNEL_M43_TESTS_H

void m43_test_roundtrip(void);
void m43_test_policy(void);
void m43_test_tamper(void);
void m43_test_pcr_mismatch(void);
void m43_test_require(void);
void m43_test_syscall_table(void);

#endif /* KERNEL_M43_TESTS_H */
