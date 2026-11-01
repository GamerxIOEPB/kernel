#ifndef KERNEL_M10_TESTS_H
#define KERNEL_M10_TESTS_H

void m10_test_iommu_dmar(void);
void m10_test_iommu_dma(void);
void m10_test_iommu_fault(void);
void m10_test_iommu_ir(void);
void m10_test_pci_hotplug(void);
void m10_test_pci_hotplug_add(void);
void m10_test_pci_aer(void);
void m10_test_pci_aer_recover(void);

#endif /* KERNEL_M10_TESTS_H */
