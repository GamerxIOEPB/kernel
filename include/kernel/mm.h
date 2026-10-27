#ifndef KERNEL_MM_H
#define KERNEL_MM_H

#include <stdbool.h>
#include <stdint.h>

/*
 * The kernel uses 4 KiB pages throughout. Physical memory management and the
 * kernel-owned page tables share these alignment helpers; every call site must
 * preserve the power-of-two requirement at the call site.
 */
#define KERNEL_PAGE_SIZE 4096ull
#define KERNEL_PAGE_MASK (~(KERNEL_PAGE_SIZE - 1ull))
#define KERNEL_TWO_MIB   0x200000ull

static inline uint64_t mm_align_down(uint64_t value, uint64_t alignment)
{
    return value & ~(alignment - 1ull);
}

static inline uint64_t mm_align_up(uint64_t value, uint64_t alignment)
{
    return (value + alignment - 1ull) & ~(alignment - 1ull);
}

static inline bool mm_is_power_of_two(uint64_t value)
{
    return value != 0 && (value & (value - 1ull)) == 0;
}

#endif /* KERNEL_MM_H */
