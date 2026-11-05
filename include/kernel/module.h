#ifndef KERNEL_MODULE_H
#define KERNEL_MODULE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KERNEL_MODULE_MAX 16u
#define KERNEL_MODULE_PATH_MAX 128u
#define KERNEL_MODULE_MAX_SIZE (16u * 1024u * 1024u)
#define KERNEL_MODULE_ARENA_SIZE (2u * 1024u * 1024u)

/*
 * Bootloader modules are opaque byte blobs. They are copied into kernel-owned
 * memory before pmm_reclaim_bootloader(), because Limine owns the original
 * pages and may place them in reclaimable memory.
 *
 * The copies live in a static arena rather than the heap. Module snapshotting
 * happens before the frozen M2 heap/slab tests, which assert the allocator's
 * exact accounting; keeping module storage out of that allocator preserves
 * those tests while still guaranteeing the data outlives the bootloader.
 */
struct kernel_module {
    char path[KERNEL_MODULE_PATH_MAX];
    uint8_t *data;
    size_t size;
};

bool module_init(void);
void module_report(void);
uint32_t module_count(void);
const struct kernel_module *module_get(uint32_t index);
const struct kernel_module *module_find(const char *path);

#endif /* KERNEL_MODULE_H */
