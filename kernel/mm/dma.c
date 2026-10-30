#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/dma.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/paging.h>
#include <kernel/pmm.h>
#include <kernel/string.h>

static struct dma_region regions[DMA_MAX_REGIONS];

void dma_init(void)
{
    memset(regions, 0, sizeof(regions));
}

void *dma_alloc_coherent(size_t size, uint64_t *physical_address)
{
    size_t pages;
    uint64_t physical;
    void *virtual_address;

    if (size == 0 || size > DMA_MAX_ALLOCATION || physical_address == NULL) {
        return NULL;
    }
    pages = (size + KERNEL_PAGE_SIZE - 1u) / KERNEL_PAGE_SIZE;
    if (pages == 0 || pages > SIZE_MAX / KERNEL_PAGE_SIZE) {
        return NULL;
    }

    for (uint32_t i = 0; i < DMA_MAX_REGIONS; i++) {
        if (regions[i].used) {
            continue;
        }
        physical = pmm_alloc_frames(pages);
        if (physical == 0) {
            return NULL;
        }
        virtual_address = paging_phys_to_virt(physical);
        memset(virtual_address, 0, pages * KERNEL_PAGE_SIZE);

        regions[i].used = true;
        regions[i].virtual_address = virtual_address;
        regions[i].physical_address = physical;
        regions[i].size = size;
        *physical_address = physical;
        return virtual_address;
    }
    return NULL;
}

bool dma_free_coherent(void *virtual_address, size_t size)
{
    size_t pages;

    if (virtual_address == NULL || size == 0) {
        return false;
    }
    for (uint32_t i = 0; i < DMA_MAX_REGIONS; i++) {
        if (!regions[i].used ||
            regions[i].virtual_address != virtual_address) {
            continue;
        }
        if (regions[i].size != size) {
            return false;
        }
        pages = (size + KERNEL_PAGE_SIZE - 1u) / KERNEL_PAGE_SIZE;
        pmm_free_frames(regions[i].physical_address, pages);
        memset(&regions[i], 0, sizeof(regions[i]));
        return true;
    }
    return false;
}

bool dma_region_info(const void *virtual_address, uint64_t *physical_address,
                     size_t *size)
{
    if (virtual_address == NULL) {
        return false;
    }
    for (uint32_t i = 0; i < DMA_MAX_REGIONS; i++) {
        if (!regions[i].used ||
            regions[i].virtual_address != virtual_address) {
            continue;
        }
        if (physical_address != NULL) {
            *physical_address = regions[i].physical_address;
        }
        if (size != NULL) {
            *size = regions[i].size;
        }
        return true;
    }
    return false;
}

uint32_t dma_region_count(void)
{
    uint32_t count = 0;

    for (uint32_t i = 0; i < DMA_MAX_REGIONS; i++) {
        if (regions[i].used) {
            count++;
        }
    }
    return count;
}

void dma_report(void)
{
    pr_info("dma: coherent regions=%u", (unsigned int)dma_region_count());
}
