#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/heap.h>
#include <kernel/mm.h>
#include <kernel/panic.h>
#include <kernel/slab.h>
#include <kernel/string.h>

#define SLAB_PAGE_SIZE KERNEL_PAGE_SIZE
#define SLAB_MAX_OBJECT_SIZE 2048u
#define SLAB_NAME_SIZE 32u

struct slab_page {
    struct slab_page *next;
    struct kmem_cache *cache;
    uint32_t capacity;
};

struct kmem_cache {
    char name[SLAB_NAME_SIZE];
    size_t object_size;
    size_t object_alignment;
    size_t object_stride;
    void *free_objects;
    struct slab_page *slabs;
    struct kmem_cache_stats stats;
};

_Static_assert(sizeof(struct slab_page) <= 64,
               "slab header must leave room for objects");

static uint64_t slab_object_offset(const struct kmem_cache *cache)
{
    return mm_align_up(sizeof(struct slab_page), cache->object_alignment);
}

static bool slab_contains(const struct kmem_cache *cache, const void *object)
{
    uintptr_t address = (uintptr_t)object;

    for (const struct slab_page *slab = cache->slabs; slab != NULL;
         slab = slab->next) {
        uintptr_t base = (uintptr_t)slab;
        uintptr_t first = base + slab_object_offset(cache);
        uintptr_t end = first + (uintptr_t)slab->capacity *
                                   cache->object_stride;

        if (address >= first && address < end &&
            ((address - first) % cache->object_stride) == 0) {
            return true;
        }
    }

    return false;
}

static bool slab_add_page(struct kmem_cache *cache)
{
    void *page = heap_alloc_aligned(SLAB_PAGE_SIZE, SLAB_PAGE_SIZE);
    if (page == NULL) {
        return false;
    }

    memset(page, 0, SLAB_PAGE_SIZE);

    struct slab_page *slab = page;
    uint64_t offset = slab_object_offset(cache);
    uint64_t capacity = (SLAB_PAGE_SIZE - offset) / cache->object_stride;

    if (capacity == 0) {
        heap_free(page);
        return false;
    }

    slab->cache = cache;
    slab->capacity = (uint32_t)capacity;
    slab->next = cache->slabs;
    cache->slabs = slab;

    uint8_t *objects = (uint8_t *)page + offset;
    for (uint64_t index = 0; index < capacity; index++) {
        void *object = objects + index * cache->object_stride;
        *(void **)object = cache->free_objects;
        cache->free_objects = object;
    }

    cache->stats.slab_count++;
    cache->stats.capacity += capacity;
    return true;
}

struct kmem_cache *kmem_cache_create(const char *name, size_t object_size,
                                     size_t alignment)
{
    if (name == NULL || name[0] == '\0') {
        return NULL;
    }
    if (object_size < sizeof(void *) || object_size > SLAB_MAX_OBJECT_SIZE) {
        return NULL;
    }
    if (!mm_is_power_of_two(alignment)) {
        return NULL;
    }
    if (alignment < sizeof(void *)) {
        alignment = sizeof(void *);
    }
    if (alignment > SLAB_PAGE_SIZE) {
        return NULL;
    }

    size_t stride = mm_align_up(object_size, alignment);
    size_t object_offset = (size_t)mm_align_up(sizeof(struct slab_page),
                                                alignment);
    if (object_offset + stride > SLAB_PAGE_SIZE) {
        return NULL;
    }

    struct kmem_cache *cache = heap_zalloc(sizeof(*cache));
    if (cache == NULL) {
        return NULL;
    }

    strlcpy(cache->name, name, sizeof(cache->name));
    cache->object_size = object_size;
    cache->object_alignment = alignment;
    cache->object_stride = stride;
    cache->stats.object_size = object_size;
    cache->stats.object_alignment = alignment;
    return cache;
}

void *kmem_cache_alloc(struct kmem_cache *cache)
{
    if (cache == NULL) {
        return NULL;
    }
    if (cache->free_objects == NULL && !slab_add_page(cache)) {
        return NULL;
    }

    void *object = cache->free_objects;
    cache->free_objects = *(void **)object;
    cache->stats.in_use++;
    cache->stats.allocations++;
    if (cache->stats.in_use > cache->stats.peak_in_use) {
        cache->stats.peak_in_use = cache->stats.in_use;
    }
    return object;
}

void *kmem_cache_zalloc(struct kmem_cache *cache)
{
    void *object = kmem_cache_alloc(cache);

    if (object != NULL) {
        memset(object, 0, cache->object_size);
    }
    return object;
}

void kmem_cache_free(struct kmem_cache *cache, void *object)
{
    if (cache == NULL || object == NULL) {
        return;
    }
    if (!slab_contains(cache, object)) {
        kpanic("slab: invalid object free for cache %s", cache->name);
    }
    if (cache->stats.in_use == 0) {
        kpanic("slab: in-use accounting underflow for cache %s", cache->name);
    }

    *(void **)object = cache->free_objects;
    cache->free_objects = object;
    cache->stats.in_use--;
    cache->stats.frees++;
}

void kmem_cache_destroy(struct kmem_cache *cache)
{
    if (cache == NULL) {
        return;
    }

    struct slab_page *slab = cache->slabs;
    while (slab != NULL) {
        struct slab_page *next = slab->next;

        heap_free(slab);
        slab = next;
    }

    heap_free(cache);
}

bool kmem_cache_validate(struct kmem_cache *cache)
{
    if (cache == NULL) {
        return false;
    }
    if (cache->object_size < sizeof(void *) ||
        cache->object_size > SLAB_MAX_OBJECT_SIZE ||
        cache->object_stride < cache->object_size ||
        (cache->object_stride % cache->object_alignment) != 0) {
        return false;
    }

    size_t slab_count = 0;
    size_t capacity = 0;

    for (struct slab_page *slab = cache->slabs; slab != NULL;
         slab = slab->next) {
        if (slab->cache != cache || slab->capacity == 0) {
            return false;
        }
        slab_count++;
        capacity += slab->capacity;
    }

    if (slab_count != cache->stats.slab_count ||
        capacity != cache->stats.capacity ||
        cache->stats.in_use > capacity) {
        return false;
    }

    size_t free_objects = 0;
    void *object = cache->free_objects;
    while (object != NULL) {
        if (!slab_contains(cache, object)) {
            return false;
        }
        free_objects++;
        if (free_objects > capacity) {
            return false;
        }
        object = *(void **)object;
    }

    return free_objects + cache->stats.in_use == capacity;
}

const struct kmem_cache_stats *kmem_cache_get_stats(struct kmem_cache *cache)
{
    return cache != NULL ? &cache->stats : NULL;
}
