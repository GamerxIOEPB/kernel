#ifndef KERNEL_SWAP_H
#define KERNEL_SWAP_H

#include <stdbool.h>
#include <stdint.h>

struct swap_stats {
    uint64_t slots;
    uint64_t used_slots;
    uint64_t high_water;
    uint64_t outs;
    uint64_t ins;
    uint64_t reads;
    uint64_t writes;
    uint64_t failures;
    bool device;
};

bool swap_init(void);
bool swap_available(void);
void swap_report(void);

int swap_alloc_slot(void);
void swap_free_slot(int slot);
bool swap_write_page(int slot, uint64_t physical);
bool swap_read_page(int slot, uint64_t physical);
uint64_t swap_slot_count(void);
uint64_t swap_used_slots(void);
bool swap_self_test(void);
const struct swap_stats *swap_get_stats(void);

#endif /* KERNEL_SWAP_H */
