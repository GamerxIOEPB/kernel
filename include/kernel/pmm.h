#ifndef KERNEL_PMM_H
#define KERNEL_PMM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * M2 supports physical addresses below 4 GiB. That is enough for the QEMU
 * test target and keeps the allocator bitmap a fixed, auditable size. Physical
 * memory above the limit is reported but never handed out.
 */
#define PMM_MAX_PHYSICAL (4ull * 1024ull * 1024ull * 1024ull)

struct pmm_range {
    uint64_t base;
    uint64_t length;
};

struct pmm_stats {
    uint64_t total_frames;
    uint64_t usable_frames;
    uint64_t free_frames;
    uint64_t allocated_frames;
    uint64_t reserved_frames;
    uint64_t deferred_frames;
    uint64_t reclaimed_frames;
    uint64_t first_reclaimed_frame;
    uint64_t max_physical;
};

void pmm_init(void);
void pmm_report(void);

uint64_t pmm_alloc_frame(void);
uint64_t pmm_alloc_frames(size_t count);
void pmm_free_frame(uint64_t address);
void pmm_free_frames(uint64_t address, size_t count);

void pmm_reserve_range(uint64_t base, uint64_t length);
size_t pmm_reclaim_bootloader(void);

const struct pmm_stats *pmm_get_stats(void);
uint64_t pmm_max_physical(void);
bool pmm_frame_is_free(uint64_t address);

#endif /* KERNEL_PMM_H */
