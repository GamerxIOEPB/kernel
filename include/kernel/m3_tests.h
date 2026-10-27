#ifndef KERNEL_M3_TESTS_H
#define KERNEL_M3_TESTS_H

void m3_test_acpi_rsdp(void);
void m3_test_acpi_tables(void);
void m3_test_acpi_madt(void);
void m3_test_apic_local(void);
void m3_test_apic_ioapic(void);
void m3_test_apic_hpet(void);
void m3_test_irq_registry(void);
void m3_test_timer_calibration(void);
void m3_test_timer_interrupts(void);
void m3_test_timer_monotonic(void);

#endif /* KERNEL_M3_TESTS_H */
