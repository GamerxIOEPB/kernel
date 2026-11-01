#ifndef KERNEL_IOMMU_H
#define KERNEL_IOMMU_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct pci_device;

#define IOMMU_MAX_DOMAINS 8u
#define IOMMU_MAX_IRTE 256u
#define IOMMU_IDENTITY_DOMAIN 1u
#define IOMMU_MMIO_WINDOW_BASE 0xffffc80000000000ull
#define IOMMU_MMIO_WINDOW_SIZE 0x1000ull

struct iommu_domain {
    bool used;
    uint16_t id;
    uint32_t attached;
    uint32_t mapped_pages;
    uint64_t pml4_physical;
};

/*
 * The IOMMU is optional. When no DMAR table is present, iommu_init() returns
 * false and the rest of the kernel continues with physical DMA addresses.
 */
bool iommu_init(void);
void iommu_report(void);
bool iommu_available(void);
bool iommu_enabled(void);
bool iommu_ir_enabled(void);

uint64_t iommu_dmar_base(void);
uint32_t iommu_dmar_version(void);
uint64_t iommu_capabilities(void);
uint64_t iommu_extended_capabilities(void);
uint32_t iommu_drhd_count(void);

uint32_t iommu_fault_count(void);
bool iommu_fault_pending(void);
bool iommu_poll_fault(void);
void iommu_clear_faults(void);

struct iommu_domain *iommu_identity_domain(void);
struct iommu_domain *iommu_domain_create(void);
void iommu_domain_destroy(struct iommu_domain *domain);
bool iommu_domain_map(struct iommu_domain *domain, uint64_t iova,
                      uint64_t physical, size_t size, bool writable);
bool iommu_attach(struct pci_device *device, struct iommu_domain *domain);
bool iommu_detach(struct pci_device *device);

int iommu_ir_alloc(uint8_t vector, uint32_t destination_apic_id);
bool iommu_ir_free(int handle);
bool iommu_ir_program(int handle, uint8_t vector,
                      uint32_t destination_apic_id);
uint32_t iommu_ir_count(void);

#endif /* KERNEL_IOMMU_H */
