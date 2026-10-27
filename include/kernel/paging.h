#ifndef KERNEL_PAGING_H
#define KERNEL_PAGING_H

#include <stdbool.h>
#include <stdint.h>

#define PAGE_PRESENT  (1ull << 0)
#define PAGE_WRITE    (1ull << 1)
#define PAGE_USER     (1ull << 2)
#define PAGE_PWT      (1ull << 3)
#define PAGE_PCD      (1ull << 4)
#define PAGE_ACCESSED (1ull << 5)
#define PAGE_DIRTY    (1ull << 6)
#define PAGE_HUGE     (1ull << 7)
#define PAGE_GLOBAL   (1ull << 8)
#define PAGE_NX       (1ull << 63)

struct paging_query {
    bool present;
    bool writable;
    bool user;
    bool executable;
    bool huge;
    uint64_t physical;
};

void paging_init(void);
void paging_report(void);

uint64_t paging_pml4_physical(void);
void *paging_phys_to_virt(uint64_t physical);
uint64_t paging_virt_to_phys(uint64_t virtual_address);

bool paging_map_page(uint64_t virtual_address, uint64_t physical_address,
                     uint64_t flags);
bool paging_map_range(uint64_t virtual_address, uint64_t physical_address,
                      uint64_t length, uint64_t flags);
bool paging_unmap_page(uint64_t virtual_address);
bool paging_protect_page(uint64_t virtual_address, uint64_t flags);
bool paging_query(uint64_t virtual_address, struct paging_query *result);
void paging_flush_tlb(void);

#endif /* KERNEL_PAGING_H */
