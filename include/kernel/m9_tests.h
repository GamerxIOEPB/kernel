#ifndef KERNEL_M9_TESTS_H
#define KERNEL_M9_TESTS_H

void m9_test_pci_bridge(void);
void m9_test_pci_resources(void);
void m9_test_pci_intx_route(void);
void m9_test_irq_intx(void);
void m9_test_irq_stress(void);
void m9_test_dma_stress(void);

#endif /* KERNEL_M9_TESTS_H */
