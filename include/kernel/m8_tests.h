#ifndef KERNEL_M8_TESTS_H
#define KERNEL_M8_TESTS_H

void m8_test_pci_enum(void);
void m8_test_pci_ecam(void);
void m8_test_pci_bars(void);
void m8_test_irq_vectors(void);
void m8_test_dma(void);
void m8_test_driver_core(void);
void m8_test_msix(void);
void m8_test_virtio_blk(void);
void m8_test_virtio_blk_recover(void);
void m8_test_virtio_input(void);
void m8_test_virtio_net(void);
void m8_test_display(void);

#endif /* KERNEL_M8_TESTS_H */
