#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/heap.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/paging.h>
#include <kernel/panic.h>
#include <kernel/pmm.h>
#include <kernel/printf.h>
#include <kernel/string.h>

#define HEAP_BLOCK_MAGIC 0x48424C4Bu
#define HEAP_BLOCK_FREE  0x00000001u
#define HEAP_DEFAULT_ALIGNMENT 16u
#define HEAP_MAX_ALIGNMENT 4096u
#define HEAP_MIN_BLOCK 80u

struct heap_block {
    uint32_t magic;
    uint32_t flags;
    uint64_t size;
    uint64_t requested;
    uint64_t user_offset;
    struct heap_block *next;
    struct heap_block *prev;
    struct heap_block *free_next;
    struct heap_block *free_prev;
} KERNEL_ALIGNED(16);

_Static_assert(sizeof(struct heap_block) == 64,
               "heap block header must be cache-line friendly and 16-byte aligned");
_Static_assert((HEAP_MIN_BLOCK % 16u) == 0,
               "minimum heap block must preserve alignment");

static struct heap_block *heap_first;
static struct heap_block *free_first;
static uint64_t heap_start;
static uint64_t heap_end;
static uint64_t low_guard;
static uint64_t high_guard;
static uint64_t live_bytes;
static bool initialized;
static struct heap_stats stats;
static char last_error[160];

static bool heap_failure(const char *reason)
{
    stats.failures++;
    ksnprintf(last_error, sizeof(last_error), "%s", reason);
    pr_warn("heap: %s", reason);
    return false;
}

static bool heap_failure_size(const char *reason, size_t size)
{
    stats.failures++;
    ksnprintf(last_error, sizeof(last_error), "%s (%llu bytes)", reason,
              (unsigned long long)size);
    pr_warn("heap: %s (%llu bytes)", reason, (unsigned long long)size);
    return false;
}

static void free_list_insert(struct heap_block *block)
{
    struct heap_block *current = free_first;
    struct heap_block *previous = NULL;

    while (current != NULL && current < block) {
        previous = current;
        current = current->free_next;
    }

    block->free_prev = previous;
    block->free_next = current;
    if (previous != NULL) {
        previous->free_next = block;
    } else {
        free_first = block;
    }
    if (current != NULL) {
        current->free_prev = block;
    }
}

static void free_list_remove(struct heap_block *block)
{
    if (block->free_prev != NULL) {
        block->free_prev->free_next = block->free_next;
    } else {
        free_first = block->free_next;
    }
    if (block->free_next != NULL) {
        block->free_next->free_prev = block->free_prev;
    }
    block->free_next = NULL;
    block->free_prev = NULL;
}

static void heap_recount(void)
{
    uint64_t free_bytes = 0;
    uint64_t used_bytes = 0;
    uint64_t allocated_bytes = 0;
    uint64_t free_blocks = 0;
    uint64_t allocated_blocks = 0;

    for (struct heap_block *block = heap_first; block != NULL;
         block = block->next) {
        if ((block->flags & HEAP_BLOCK_FREE) != 0) {
            free_bytes += block->size;
            free_blocks++;
        } else {
            used_bytes += block->size;
            allocated_bytes += block->requested;
            allocated_blocks++;
        }
    }

    stats.total_bytes = HEAP_SIZE;
    stats.mapped_bytes = HEAP_SIZE;
    stats.free_bytes = free_bytes;
    stats.used_bytes = used_bytes;
    stats.allocated_bytes = allocated_bytes;
    stats.free_blocks = free_blocks;
    stats.allocated_blocks = allocated_blocks;
    if (stats.peak_allocated_bytes < allocated_bytes) {
        stats.peak_allocated_bytes = allocated_bytes;
    }
}

static struct heap_block *heap_find_block(void *pointer)
{
    uintptr_t address = (uintptr_t)pointer;

    for (struct heap_block *block = heap_first; block != NULL;
         block = block->next) {
        uintptr_t payload = (uintptr_t)(block + 1);
        uintptr_t end = (uintptr_t)block + block->size;

        if (address >= payload && address < end) {
            if (address != payload + block->user_offset) {
                return NULL;
            }
            return block;
        }
    }

    return NULL;
}

static void heap_coalesce(struct heap_block *block)
{
    if (block->next != NULL && (block->next->flags & HEAP_BLOCK_FREE) != 0) {
        struct heap_block *next = block->next;

        free_list_remove(next);
        block->size += next->size;
        block->next = next->next;
        if (block->next != NULL) {
            block->next->prev = block;
        }
    }

    if (block->prev != NULL && (block->prev->flags & HEAP_BLOCK_FREE) != 0) {
        struct heap_block *previous = block->prev;

        free_list_remove(previous);
        previous->size += block->size;
        previous->next = block->next;
        if (previous->next != NULL) {
            previous->next->prev = previous;
        }
        block = previous;
    }

    free_list_insert(block);
}

void heap_init(void)
{
    if ((HEAP_SIZE % KERNEL_PAGE_SIZE) != 0 ||
        (HEAP_VIRTUAL_BASE % KERNEL_PAGE_SIZE) != 0) {
        kpanic("heap: virtual region is not page aligned");
    }

    heap_start = HEAP_VIRTUAL_BASE + KERNEL_PAGE_SIZE;
    heap_end = heap_start + HEAP_SIZE;
    low_guard = HEAP_VIRTUAL_BASE;
    high_guard = heap_end;
    live_bytes = 0;
    free_first = NULL;
    initialized = false;
    memset(&stats, 0, sizeof(stats));
    last_error[0] = '\0';

    for (uint64_t offset = 0; offset < HEAP_SIZE; offset += KERNEL_PAGE_SIZE) {
        uint64_t physical = pmm_alloc_frame();
        if (physical == 0) {
            kpanic("heap: out of physical frames while mapping heap");
        }
        if (!paging_map_page(heap_start + offset, physical,
                             PAGE_WRITE | PAGE_NX)) {
            kpanic("heap: failed to map heap page 0x%llx",
                   (unsigned long long)(heap_start + offset));
        }
    }
    paging_flush_tlb();

    heap_first = (struct heap_block *)(uintptr_t)heap_start;
    heap_first->magic = HEAP_BLOCK_MAGIC;
    heap_first->flags = HEAP_BLOCK_FREE;
    heap_first->size = HEAP_SIZE;
    heap_first->requested = 0;
    heap_first->user_offset = 0;
    heap_first->next = NULL;
    heap_first->prev = NULL;
    heap_first->free_next = NULL;
    heap_first->free_prev = NULL;
    free_first = heap_first;
    initialized = true;
}

void *heap_alloc_aligned(size_t size, size_t alignment)
{
    if (!initialized) {
        heap_failure("allocator is not initialized");
        return NULL;
    }
    if (size == 0) {
        heap_failure("zero-sized allocation");
        return NULL;
    }
    if (alignment < HEAP_DEFAULT_ALIGNMENT) {
        alignment = HEAP_DEFAULT_ALIGNMENT;
    }
    if (!mm_is_power_of_two(alignment)) {
        heap_failure("alignment is not a power of two");
        return NULL;
    }
    if (alignment > HEAP_MAX_ALIGNMENT) {
        heap_failure_size("alignment exceeds the heap limit", alignment);
        return NULL;
    }
    if (size > HEAP_SIZE ||
        size > HEAP_SIZE - sizeof(struct heap_block) - (alignment - 1u)) {
        heap_failure_size("allocation size overflows the heap", size);
        return NULL;
    }

    uint64_t needed = mm_align_up(sizeof(struct heap_block) + size +
                                      alignment - 1u,
                                  16u);
    if (needed > HEAP_SIZE) {
        heap_failure_size("aligned allocation is too large", size);
        return NULL;
    }

    struct heap_block *block = free_first;
    while (block != NULL && block->size < needed) {
        block = block->free_next;
    }
    if (block == NULL) {
        heap_failure_size("heap exhausted", size);
        return NULL;
    }

    free_list_remove(block);

    uint64_t old_size = block->size;
    if (old_size - needed >= HEAP_MIN_BLOCK) {
        struct heap_block *remainder =
            (struct heap_block *)((uintptr_t)block + needed);

        block->size = needed;
        remainder->magic = HEAP_BLOCK_MAGIC;
        remainder->flags = HEAP_BLOCK_FREE;
        remainder->size = old_size - needed;
        remainder->requested = 0;
        remainder->user_offset = 0;
        remainder->next = block->next;
        remainder->prev = block;
        remainder->free_next = NULL;
        remainder->free_prev = NULL;
        if (remainder->next != NULL) {
            remainder->next->prev = remainder;
        }
        block->next = remainder;
        free_list_insert(remainder);
    }

    uintptr_t payload = (uintptr_t)(block + 1);
    uintptr_t user = mm_align_up(payload, alignment);
    uint64_t offset = user - payload;

    if (offset + size > block->size - sizeof(struct heap_block)) {
        heap_failure("internal alignment accounting error");
        /* Put the block back before returning; no allocation is handed out. */
        block->flags = HEAP_BLOCK_FREE;
        block->requested = 0;
        block->user_offset = 0;
        free_list_insert(block);
        return NULL;
    }

    block->flags = 0;
    block->requested = size;
    block->user_offset = offset;
    stats.allocations++;
    live_bytes += size;
    if (live_bytes > stats.peak_allocated_bytes) {
        stats.peak_allocated_bytes = live_bytes;
    }

    return (void *)user;
}

void *heap_alloc(size_t size)
{
    return heap_alloc_aligned(size, HEAP_DEFAULT_ALIGNMENT);
}

void *heap_zalloc(size_t size)
{
    void *pointer = heap_alloc(size);

    if (pointer != NULL) {
        memset(pointer, 0, size);
    }
    return pointer;
}

void heap_free(void *pointer)
{
    if (pointer == NULL) {
        return;
    }
    if (!initialized) {
        kpanic("heap: free before initialization");
    }

    struct heap_block *block = heap_find_block(pointer);
    if (block == NULL) {
        kpanic("heap: invalid free of %p", pointer);
    }
    if (block->magic != HEAP_BLOCK_MAGIC) {
        kpanic("heap: corrupted block header for %p", pointer);
    }
    if ((block->flags & HEAP_BLOCK_FREE) != 0) {
        kpanic("heap: double free of %p", pointer);
    }

    if (live_bytes < block->requested) {
        kpanic("heap: live-byte accounting underflow");
    }
    live_bytes -= block->requested;
    block->flags = HEAP_BLOCK_FREE;
    block->requested = 0;
    block->user_offset = 0;
    stats.frees++;
    heap_coalesce(block);
}

static bool heap_set_error(const char *message)
{
    ksnprintf(last_error, sizeof(last_error), "%s", message);
    return false;
}

bool heap_validate(void)
{
    if (!initialized) {
        return heap_set_error("heap is not initialized");
    }

    uint64_t block_count = 0;
    uint64_t free_count = 0;
    uint64_t free_bytes = 0;
    uint64_t used_bytes = 0;
    uint64_t allocated_bytes = 0;
    struct heap_block *previous = NULL;

    for (struct heap_block *block = heap_first; block != NULL;
         block = block->next) {
        uintptr_t address = (uintptr_t)block;

        if (block->magic != HEAP_BLOCK_MAGIC) {
            return heap_set_error("invalid block magic");
        }
        if (address < heap_start || address >= heap_end) {
            return heap_set_error("block lies outside the heap");
        }
        if (block->size < HEAP_MIN_BLOCK || (block->size % 16u) != 0 ||
            block->size > heap_end - address) {
            return heap_set_error("invalid block size");
        }
        if (block->prev != previous) {
            return heap_set_error("broken physical block links");
        }
        if ((block->flags & ~HEAP_BLOCK_FREE) != 0) {
            return heap_set_error("invalid block flags");
        }

        if ((block->flags & HEAP_BLOCK_FREE) != 0) {
            if (block->requested != 0 || block->user_offset != 0) {
                return heap_set_error("free block retains allocation metadata");
            }
            free_bytes += block->size;
            free_count++;
        } else {
            if (block->requested == 0 ||
                block->requested > block->size - sizeof(struct heap_block) ||
                block->user_offset >
                    block->size - sizeof(struct heap_block) -
                        block->requested) {
                return heap_set_error("invalid live allocation metadata");
            }
            used_bytes += block->size;
            allocated_bytes += block->requested;
        }

        previous = block;
        block_count++;
    }

    if (previous == NULL || (uintptr_t)previous + previous->size != heap_end) {
        return heap_set_error("heap does not terminate at its guard");
    }

    uint64_t free_list_count = 0;
    struct heap_block *free_previous = NULL;
    for (struct heap_block *block = free_first; block != NULL;
         block = block->free_next) {
        if (block->magic != HEAP_BLOCK_MAGIC ||
            (block->flags & HEAP_BLOCK_FREE) == 0) {
            return heap_set_error("free list contains a non-free block");
        }
        if (block->free_prev != free_previous) {
            return heap_set_error("broken free-list links");
        }
        free_previous = block;
        free_list_count++;
    }

    if (free_list_count != free_count) {
        return heap_set_error("free-list count does not match block count");
    }

    for (struct heap_block *block = heap_first; block != NULL;
         block = block->next) {
        if ((block->flags & HEAP_BLOCK_FREE) == 0) {
            continue;
        }
        bool found = false;
        for (struct heap_block *entry = free_first; entry != NULL;
             entry = entry->free_next) {
            if (entry == block) {
                found = true;
                break;
            }
        }
        if (!found) {
            return heap_set_error("free block is missing from the free list");
        }
    }

    if (live_bytes != allocated_bytes) {
        return heap_set_error("live-byte accounting does not match blocks");
    }

    stats.free_bytes = free_bytes;
    stats.used_bytes = used_bytes;
    stats.allocated_bytes = allocated_bytes;
    stats.free_blocks = free_count;
    stats.allocated_blocks = block_count - free_count;
    if (stats.peak_allocated_bytes < allocated_bytes) {
        stats.peak_allocated_bytes = allocated_bytes;
    }
    last_error[0] = '\0';
    return true;
}

const char *heap_last_error(void)
{
    return last_error;
}

const struct heap_stats *heap_get_stats(void)
{
    if (initialized) {
        heap_recount();
    }
    return &stats;
}

uint64_t heap_guard_low(void)
{
    return low_guard;
}

uint64_t heap_guard_high(void)
{
    return high_guard;
}

uint64_t heap_start_address(void)
{
    return heap_start;
}

uint64_t heap_end_address(void)
{
    return heap_end;
}

void heap_report(void)
{
    const struct heap_stats *snapshot = heap_get_stats();

    pr_info("heap: %llu KiB free=%llu KiB used=%llu KiB allocated=%llu KiB blocks=%llu/%llu",
            (unsigned long long)(snapshot->total_bytes / 1024u),
            (unsigned long long)(snapshot->free_bytes / 1024u),
            (unsigned long long)(snapshot->used_bytes / 1024u),
            (unsigned long long)(snapshot->allocated_bytes / 1024u),
            (unsigned long long)snapshot->allocated_blocks,
            (unsigned long long)snapshot->free_blocks);
    pr_info("heap: peak=%llu bytes allocations=%llu frees=%llu failures=%llu",
            (unsigned long long)snapshot->peak_allocated_bytes,
            (unsigned long long)snapshot->allocations,
            (unsigned long long)snapshot->frees,
            (unsigned long long)snapshot->failures);
}
