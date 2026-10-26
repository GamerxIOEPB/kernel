#ifndef KERNEL_M0_TESTS_H
#define KERNEL_M0_TESTS_H

/*
 * Milestone M0 boot and library self-tests. Each function reports failures
 * through the ktest assertion helpers; callers run them through ktest_run().
 */

void m0_test_boot_protocol(void);
void m0_test_loader_info(void);
void m0_test_cmdline(void);
void m0_test_firmware(void);
void m0_test_hhdm(void);
void m0_test_kernel_address(void);
void m0_test_paging_mode(void);
void m0_test_memmap(void);
void m0_test_rsdp(void);
void m0_test_cpu(void);
void m0_test_paging_state(void);
void m0_test_string(void);
void m0_test_printf(void);

#endif /* KERNEL_M0_TESTS_H */
