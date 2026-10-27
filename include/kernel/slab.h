#ifndef KERNEL_SLAB_H
#define KERNEL_SLAB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct kmem_cache;

struct kmem_cache_stats {
    size_t object_size;
    size_t object_alignment;
    size_t slab_count;
    size_t capacity;
    size_t in_use;
    size_t peak_in_use;
    size_t allocations;
    size_t frees;
};

struct kmem_cache *kmem_cache_create(const char *name, size_t object_size,
                                     size_t alignment);
void *kmem_cache_alloc(struct kmem_cache *cache);
void *kmem_cache_zalloc(struct kmem_cache *cache);
void kmem_cache_free(struct kmem_cache *cache, void *object);
void kmem_cache_destroy(struct kmem_cache *cache);

bool kmem_cache_validate(struct kmem_cache *cache);
const struct kmem_cache_stats *kmem_cache_get_stats(struct kmem_cache *cache);

#endif /* KERNEL_SLAB_H */
