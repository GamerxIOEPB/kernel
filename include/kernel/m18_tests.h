#ifndef KERNEL_M18_TESTS_H
#define KERNEL_M18_TESTS_H

void m18_test_vmx_detect(void);
void m18_test_vmx_enable(void);
void m18_test_vmx_guest_hlt(void);
void m18_test_vmx_guest_ept(void);
void m18_test_vmx_guest_vmcall(void);
void m18_test_vmx_guest_errors(void);
void m18_test_vmx_guest_reclaim(void);

#endif /* KERNEL_M18_TESTS_H */
