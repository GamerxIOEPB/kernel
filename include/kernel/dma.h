#ifndef KERNEL_DMA_H
#define KERNEL_DMA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DMA_MAX_REGIONS 32u
#define DMA_MAX_ALLOCATION (1024u * 1024u)

struct dma_region {
    bool used;
    void *virtual_address;
    uint64_t physical_address;
    size_t size;
};

void dma_init(void);
void *dma_alloc_coherent(size_t size, uint64_t *physical_address);
void dma_free_coherent(void *virtual_address, size_t size);
bool dma_region_info(const void *virtual_address, uint64_t *physical_address,
                     size_t *size);
uint32_t dma_region_count(void);
void dma_report(void);

#endif /* KERNEL_DMA_H */
