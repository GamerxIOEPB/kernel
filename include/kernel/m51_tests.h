#ifndef KERNEL_M51_TESTS_H
#define KERNEL_M51_TESTS_H

void m51_test_irq_affinity_set(void);
void m51_test_irq_affinity_delivery(void);
void m51_test_irq_msi_affinity(void);
void m51_test_acpi_bridge_prt(void);
void m51_test_acpi_prt_fallback(void);
void m51_test_syscall_table(void);

#endif /* KERNEL_M51_TESTS_H */
