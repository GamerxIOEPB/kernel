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

/*
 * Software PTE bits. PAGE_COW is only meaningful in a present leaf: the page
 * is shared read-only and the next write must copy it. PAGE_SWAP marks a
 * non-present leaf whose address field holds a swap slot number.
 */
#define PAGE_COW        (1ull << 9)
#define PAGE_SWAP       (1ull << 9)
#define PAGE_SWAP_SHIFT 12
#define PAGE_ADDRESS_MASK 0x000FFFFFFFFFF000ull

#define PAGE_NX       (1ull << 63)

/*
 * CR3[11:0] is the PCID when CR4.PCIDE is enabled. Kernel execution always
 * uses PCID 0; a process root is published as root | process PCID.
 */
#define PAGING_PCID_MASK 0xFFFull
#define PAGING_PCID_KERNEL 0u

struct paging_query {
    bool present;
    bool writable;
    bool user;
    bool executable;
    bool huge;
    bool cow;
    bool swap;
    uint64_t physical;
    uint64_t swap_slot;
};

void paging_init(void);
void paging_report(void);

uint64_t paging_pml4_physical(void);
uint64_t paging_current_root(void);
void *paging_phys_to_virt(uint64_t physical);
uint64_t paging_virt_to_phys(uint64_t virtual_address);

/*
 * Kernel-root wrappers retained for the M2 paging tests and early boot code.
 * Process code must use the *_root variants with the process PML4.
 */
bool paging_map_page(uint64_t virtual_address, uint64_t physical_address,
                     uint64_t flags);
bool paging_map_range(uint64_t virtual_address, uint64_t physical_address,
                      uint64_t length, uint64_t flags);
bool paging_unmap_page(uint64_t virtual_address);
bool paging_protect_page(uint64_t virtual_address, uint64_t flags);
bool paging_query(uint64_t virtual_address, struct paging_query *result);
void paging_flush_tlb(void);

/* Per-address-space operations. */
uint64_t paging_create_address_space(void);
void paging_destroy_address_space(uint64_t root_physical);
void paging_activate_address_space(uint64_t root_physical);

/*
 * KPTI accounting. supervisor_pages counts the minimal entry-time mappings
 * (entry text, IDT, per-CPU metadata/IST stacks, and scheduler stacks) placed
 * privately in every user root. user_pages counts leaves mapped with
 * PAGE_USER. The entry/return counters are summed from all per-CPU slots and
 * are incremented by the transition assembly.
 */
struct kpti_stats {
    uint64_t roots_created;
    uint64_t roots_destroyed;
    uint64_t supervisor_pages;
    uint64_t user_pages;
    uint64_t user_entries;
    uint64_t user_returns;
};

void paging_get_kpti_stats(struct kpti_stats *stats);
void paging_report_kpti(void);

/*
 * PCID/ASID support for KPTI. PCIDs are enabled only when the CPU reports both
 * PCID and INVPCID; INVPCID is required to invalidate a single context when a
 * process exits. The no-PCID path keeps the M27 behavior and is tested on
 * CPUs that do not expose this feature pair.
 */
struct pcid_stats {
    bool supported;
    bool enabled;
    uint64_t active;
    uint64_t allocations;
    uint64_t releases;
    uint64_t invalidations;
};

bool paging_pcid_supported(void);
bool paging_pcid_enabled(void);
void paging_enable_pcid_local(void);
uint16_t paging_pcid_alloc(void);
void paging_pcid_release(uint16_t pcid);
void paging_invalidate_pcid(uint16_t pcid);
void paging_get_pcid_stats(struct pcid_stats *stats);
void paging_report_pcid(void);

static inline uint64_t paging_user_cr3(uint64_t root, uint16_t pcid)
{
    return (root & PAGE_ADDRESS_MASK) | ((uint64_t)pcid & PAGING_PCID_MASK);
}

static inline uint64_t paging_cr3_root(uint64_t cr3)
{
    return cr3 & PAGE_ADDRESS_MASK;
}

static inline uint16_t paging_cr3_pcid(uint64_t cr3)
{
    return (uint16_t)(cr3 & PAGING_PCID_MASK);
}

bool paging_map_page_root(uint64_t root_physical, uint64_t virtual_address,
                          uint64_t physical_address, uint64_t flags);
bool paging_map_page_root_noflush(uint64_t root_physical,
                                  uint64_t virtual_address,
                                  uint64_t physical_address, uint64_t flags);
bool paging_unmap_page_root(uint64_t root_physical,
                            uint64_t virtual_address);
bool paging_protect_page_root(uint64_t root_physical,
                              uint64_t virtual_address, uint64_t flags);
bool paging_query_root(uint64_t root_physical, uint64_t virtual_address,
                       struct paging_query *result);
bool paging_query_entry_root(uint64_t root_physical,
                             uint64_t virtual_address, uint64_t *entry);

/*
 * Raw leaf update used by the VM layer for swap entries and batched COW
 * changes. It does not flush the TLB; call paging_flush_root() after a batch.
 */
bool paging_set_entry_root(uint64_t root_physical, uint64_t virtual_address,
                           uint64_t entry);
void paging_flush_root(uint64_t root_physical);

#endif /* KERNEL_PAGING_H */
