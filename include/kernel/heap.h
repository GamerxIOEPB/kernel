#ifndef KERNEL_HEAP_H
#define KERNEL_HEAP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HEAP_VIRTUAL_BASE 0xffffc00000000000ull
#define HEAP_SIZE         (8ull * 1024ull * 1024ull)

struct heap_stats {
    uint64_t total_bytes;
    uint64_t mapped_bytes;
    uint64_t free_bytes;
    uint64_t allocated_bytes;
    uint64_t used_bytes;
    uint64_t peak_allocated_bytes;
    uint64_t allocated_blocks;
    uint64_t free_blocks;
    uint64_t allocations;
    uint64_t frees;
    uint64_t failures;
};

void heap_init(void);
void heap_report(void);

void *heap_alloc(size_t size);
void *heap_alloc_aligned(size_t size, size_t alignment);
void *heap_zalloc(size_t size);
void heap_free(void *pointer);

bool heap_validate(void);
const char *heap_last_error(void);
const struct heap_stats *heap_get_stats(void);

uint64_t heap_guard_low(void);
uint64_t heap_guard_high(void);
uint64_t heap_start_address(void);
uint64_t heap_end_address(void);

#endif /* KERNEL_HEAP_H */
