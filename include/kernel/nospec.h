#ifndef KERNEL_NOSPEC_H
#define KERNEL_NOSPEC_H

#include <stdint.h>

/*
 * M38 speculation-safe index helpers.
 *
 * nospec_mask() returns ~0 when index < limit and 0 otherwise without a
 * conditional branch. Callers AND the index with the mask before using it as
 * an array subscript. The compare/sbb sequence is the x86 array_index_mask_
 * nospec idiom: CF is set by the unsigned comparison and sbb turns it into
 * an all-ones or all-zero register.
 */
static inline __attribute__((always_inline))
uint64_t nospec_mask(uint64_t index, uint64_t limit)
{
    uint64_t mask;

    __asm__ volatile("cmpq %2, %1\n\t"
                     "sbbq %0, %0"
                     : "=r"(mask)
                     : "r"(index), "r"(limit)
                     : "cc", "memory");
    return mask;
}

static inline __attribute__((always_inline))
uint64_t nospec_index(uint64_t index, uint64_t limit)
{
    return index & nospec_mask(index, limit);
}

#endif /* KERNEL_NOSPEC_H */
