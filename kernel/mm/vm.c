#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/cet.h>
#include <kernel/compiler.h>
#include <kernel/container.h>
#include <kernel/heap.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/paging.h>
#include <kernel/pmm.h>
#include <kernel/spinlock.h>
#include <kernel/string.h>
#include <kernel/swap.h>
#include <kernel/user.h>
#include <kernel/vm.h>

#define VM_LOOKUP_NONE 0xFFFFu
#define VM_RECLAIM_RETRIES 4u
#define VM_RECLAIM_BATCH 8u

struct vm_page_desc {
    uint64_t physical;
    struct vm_file *file;
    uint64_t file_page;
    uint64_t last_used;
    uint32_t refcount;
    uint32_t mapcount;
    uint16_t flags;
    uint16_t next_free;
    bool referenced;
};

static struct vm_page_desc page_descriptors[VM_MAX_MANAGED_PAGES];
static uint16_t page_lookup[PMM_MAX_PHYSICAL / KERNEL_PAGE_SIZE];
static struct vm_file files[VM_MAX_FILES];
static struct user_process *processes[VM_MAX_PROCESSES];
static struct vm_stats statistics;
static struct spinlock vm_lock = SPINLOCK_INITIALIZER;
static uint32_t free_descriptor_head = VM_LOOKUP_NONE;
static uint32_t clock_hand;
static uint64_t clock_counter;
static uint64_t low_watermark = 32;
static bool vm_initialized;

static struct vm_page_desc *vm_lookup_locked(uint64_t physical)
{
    uint64_t frame = physical / KERNEL_PAGE_SIZE;
    uint16_t index;

    if (frame >= ARRAY_SIZE(page_lookup)) {
        return NULL;
    }
    index = page_lookup[frame];
    if (index == VM_LOOKUP_NONE || index >= VM_MAX_MANAGED_PAGES) {
        return NULL;
    }
    return &page_descriptors[index];
}

static uint64_t vm_page_alloc_locked(uint32_t flags)
{
    uint32_t index = free_descriptor_head;
    struct vm_page_desc *descriptor;
    uint64_t physical;

    if (index == VM_LOOKUP_NONE || index >= VM_MAX_MANAGED_PAGES) {
        return 0;
    }
    physical = pmm_alloc_frame();
    if (physical == 0) {
        return 0;
    }

    descriptor = &page_descriptors[index];
    free_descriptor_head = descriptor->next_free;
    memset(descriptor, 0, sizeof(*descriptor));
    descriptor->physical = physical;
    descriptor->refcount = 1;
    descriptor->flags = (uint16_t)flags;
    descriptor->last_used = clock_counter++;
    descriptor->referenced = true;
    page_lookup[physical / KERNEL_PAGE_SIZE] = (uint16_t)index;
    memset(paging_phys_to_virt(physical), 0, KERNEL_PAGE_SIZE);
    statistics.page_allocations++;
    return physical;
}

static void vm_page_get_locked(uint64_t physical)
{
    struct vm_page_desc *descriptor = vm_lookup_locked(physical);

    if (descriptor == NULL) {
        return;
    }
    descriptor->refcount++;
    descriptor->referenced = true;
    descriptor->last_used = clock_counter++;
}

static void vm_file_writeback_page_locked(struct vm_file *file,
                                          uint64_t index);
static void vm_file_ref_locked(struct vm_file *file);
static void vm_file_unref_locked(struct vm_file *file);

static bool vm_page_dirty_in_mappings_locked(uint64_t physical)
{
    bool dirty = false;

    for (uint32_t p = 0; p < VM_MAX_PROCESSES; p++) {
        struct user_process *process = processes[p];

        if (process == NULL || process->root == 0) {
            continue;
        }
        for (uint32_t v = 0; v < process->vma_count; v++) {
            struct vm_area *area = &process->vmas[v];

            for (uint64_t page = area->start; page < area->end;
                 page += KERNEL_PAGE_SIZE) {
                uint64_t entry;

                if (!paging_query_entry_root(process->root, page, &entry) ||
                    (entry & PAGE_PRESENT) == 0 ||
                    (entry & PAGE_ADDRESS_MASK) != physical) {
                    continue;
                }
                if ((entry & PAGE_DIRTY) != 0) {
                    (void)paging_set_entry_root(process->root, page,
                                                entry & ~PAGE_DIRTY);
                    dirty = true;
                }
            }
        }
    }
    return dirty;
}

static void vm_page_put_locked(uint64_t physical)
{
    struct vm_page_desc *descriptor = vm_lookup_locked(physical);
    uint64_t frame;

    if (descriptor == NULL || descriptor->refcount == 0) {
        return;
    }
    descriptor->refcount--;
    if (descriptor->refcount != 0) {
        return;
    }

    if ((descriptor->flags & VM_PAGE_FILE) != 0 &&
        descriptor->file != NULL) {
        if ((descriptor->flags & VM_PAGE_DIRTY) != 0 ||
            vm_page_dirty_in_mappings_locked(physical)) {
            vm_file_writeback_page_locked(descriptor->file,
                                          descriptor->file_page);
        }
    }

    frame = descriptor->physical / KERNEL_PAGE_SIZE;
    if (frame < ARRAY_SIZE(page_lookup)) {
        page_lookup[frame] = VM_LOOKUP_NONE;
    }
    descriptor->next_free = (uint16_t)free_descriptor_head;
    free_descriptor_head = (uint32_t)(descriptor - page_descriptors);
    descriptor->physical = 0;
    descriptor->refcount = 0;
    descriptor->mapcount = 0;
    descriptor->flags = 0;
    descriptor->file = NULL;
    descriptor->file_page = 0;
    statistics.page_frees++;
    pmm_free_frame(physical);
}

static void vm_page_mark_mapped_locked(uint64_t physical)
{
    struct vm_page_desc *descriptor = vm_lookup_locked(physical);

    if (descriptor != NULL) {
        descriptor->mapcount++;
    }
}

static void vm_page_mark_unmapped_locked(uint64_t physical)
{
    struct vm_page_desc *descriptor = vm_lookup_locked(physical);

    if (descriptor != NULL && descriptor->mapcount != 0) {
        descriptor->mapcount--;
    }
}

static bool vm_range_valid(uint64_t address, size_t length)
{
    if (length == 0) {
        return true;
    }
    if (address >= USER_ADDRESS_LIMIT ||
        (uint64_t)length > USER_ADDRESS_LIMIT - address) {
        return false;
    }
    return true;
}

static uint64_t vm_pte_flags(const struct vm_area *area)
{
    uint64_t flags = PAGE_USER;
    bool shared = (area->flags & UAPI_MAP_SHARED) != 0;

    if ((area->prot & UAPI_PROT_EXEC) == 0) {
        flags |= PAGE_NX;
    }

    if (area->type == VM_AREA_FILE && !shared) {
        /*
         * A private file mapping starts as a read-only view of the page
         * cache. The first write faults, copies the page, and clears COW.
         */
        if ((area->prot & UAPI_PROT_WRITE) != 0) {
            flags |= PAGE_COW;
        }
    } else if ((area->prot & UAPI_PROT_WRITE) != 0) {
        flags |= PAGE_WRITE;
    }
    return flags;
}

static bool vm_area_can_merge(const struct vm_area *left,
                              const struct vm_area *right)
{
    if (left->end != right->start || left->prot != right->prot ||
        left->flags != right->flags || left->type != right->type ||
        left->file != right->file) {
        return false;
    }
    if (left->type == VM_AREA_FILE) {
        return left->file_offset + (left->end - left->start) ==
               right->file_offset;
    }
    return true;
}

static void vm_area_remove_index(struct user_process *process, uint32_t index)
{
    struct vm_file *file = process->vmas[index].file;

    for (uint32_t i = index; i + 1u < process->vma_count; i++) {
        process->vmas[i] = process->vmas[i + 1u];
    }
    process->vma_count--;
    if (process->vma_count < VM_MAX_AREAS) {
        memset(&process->vmas[process->vma_count], 0,
               sizeof(process->vmas[process->vma_count]));
    }
    /*
     * Every VMA owns exactly one reference to its backing file, so dropping
     * the area must drop that reference even when the caller is munmap()
     * rather than process teardown.
     */
    if (file != NULL) {
        vm_file_unref_locked(file);
    }
}

struct vm_area *vm_area_find(struct user_process *process, uint64_t address)
{
    if (process == NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < process->vma_count; i++) {
        if (address >= process->vmas[i].start &&
            address < process->vmas[i].end) {
            return &process->vmas[i];
        }
    }
    return NULL;
}

bool vm_area_add(struct user_process *process, uint64_t start, uint64_t end,
                 uint64_t prot, uint64_t flags, enum vm_area_type type,
                 struct vm_file *file, uint64_t file_offset)
{
    uint32_t index;

    if (process == NULL || start >= end ||
        (start & (KERNEL_PAGE_SIZE - 1u)) != 0 ||
        (end & (KERNEL_PAGE_SIZE - 1u)) != 0 ||
        end > USER_ADDRESS_LIMIT || process->vma_count >= VM_MAX_AREAS) {
        return false;
    }

    for (uint32_t i = 0; i < process->vma_count; i++) {
        struct vm_area *area = &process->vmas[i];

        if (start < area->end && end > area->start) {
            return false;
        }
        if (start < area->start) {
            index = i;
            goto insert;
        }
    }
    index = process->vma_count;

insert:
    for (uint32_t i = process->vma_count; i > index; i--) {
        process->vmas[i] = process->vmas[i - 1u];
    }
    process->vmas[index].start = start;
    process->vmas[index].end = end;
    process->vmas[index].prot = prot;
    process->vmas[index].flags = flags;
    process->vmas[index].file_offset = file_offset;
    process->vmas[index].type = type;
    process->vmas[index].file = file;
    process->vma_count++;

    /*
     * The reference is owned by the VMA from here on. The merge paths below
     * remove an area through vm_area_remove_index(), which releases that
     * area's reference, so a net merge adds and removes one reference.
     */
    if (file != NULL) {
        vm_file_ref_locked(file);
    }

    if (index > 0 && vm_area_can_merge(&process->vmas[index - 1u],
                                       &process->vmas[index])) {
        process->vmas[index - 1u].end = process->vmas[index].end;
        vm_area_remove_index(process, index);
        index--;
        statistics.vma_merges++;
    }
    if (index + 1u < process->vma_count &&
        vm_area_can_merge(&process->vmas[index],
                          &process->vmas[index + 1u])) {
        process->vmas[index].end = process->vmas[index + 1u].end;
        vm_area_remove_index(process, index + 1u);
        statistics.vma_merges++;
    }
    return true;
}

static bool vm_area_split_at(struct user_process *process, uint64_t address)
{
    struct vm_area *area;

    if (process == NULL) {
        return false;
    }
    for (uint32_t i = 0; i < process->vma_count; i++) {
        area = &process->vmas[i];
        if (address > area->start && address < area->end) {
            struct vm_area right = *area;

            if (process->vma_count >= VM_MAX_AREAS) {
                return false;
            }
            right.start = address;
            right.file_offset += address - area->start;
            area->end = address;

            for (uint32_t j = process->vma_count; j > i + 1u; j--) {
                process->vmas[j] = process->vmas[j - 1u];
            }
            process->vmas[i + 1u] = right;
            process->vma_count++;
            if (right.file != NULL) {
                vm_file_ref_locked(right.file);
            }
            statistics.vma_splits++;
            return true;
        }
    }
    return true;
}

static bool vm_area_remove_range(struct user_process *process, uint64_t start,
                                 uint64_t end)
{
    uint32_t i = 0;

    while (i < process->vma_count) {
        struct vm_area *area = &process->vmas[i];
        uint64_t old_start = area->start;
        uint64_t old_end = area->end;

        if (end <= old_start || start >= old_end) {
            i++;
            continue;
        }

        if (start <= old_start && end >= old_end) {
            vm_area_remove_index(process, i);
            continue;
        }

        if (start > old_start && end < old_end) {
            struct vm_area right = *area;

            if (process->vma_count >= VM_MAX_AREAS) {
                return false;
            }
            right.start = end;
            right.file_offset += end - old_start;
            area->end = start;

            for (uint32_t j = process->vma_count; j > i + 1u; j--) {
                process->vmas[j] = process->vmas[j - 1u];
            }
            process->vmas[i + 1u] = right;
            process->vma_count++;
            if (right.file != NULL) {
                vm_file_ref_locked(right.file);
            }
            statistics.vma_splits++;
            i += 2u;
            continue;
        }

        if (start <= old_start) {
            area->start = end;
            if (area->type == VM_AREA_FILE) {
                area->file_offset += end - old_start;
            }
        } else {
            area->end = start;
        }
        i++;
    }
    return true;
}

static bool vm_range_covered(const struct user_process *process,
                             uint64_t start, uint64_t end)
{
    uint64_t covered = 0;

    for (uint32_t i = 0; i < process->vma_count; i++) {
        const struct vm_area *area = &process->vmas[i];
        uint64_t overlap_start = area->start > start ? area->start : start;
        uint64_t overlap_end = area->end < end ? area->end : end;

        if (overlap_start < overlap_end) {
            covered += overlap_end - overlap_start;
        }
    }
    return covered == end - start;
}

static bool vm_find_gap(const struct user_process *process, uint64_t length,
                        uint64_t *address)
{
    uint64_t start = VM_MMAP_BASE;

    for (uint32_t i = 0; i < process->vma_count; i++) {
        const struct vm_area *area = &process->vmas[i];

        if (area->end <= start) {
            continue;
        }
        if (area->start > start && area->start - start >= length) {
            break;
        }
        start = area->end;
    }

    if (start > VM_MMAP_LIMIT || length > VM_MMAP_LIMIT - start) {
        return false;
    }
    *address = start;
    return true;
}

static bool vm_range_has_shadow_stack(struct user_process *process,
                                      uint64_t start, uint64_t end)
{
    if (process == NULL) {
        return false;
    }
    for (uint32_t i = 0; i < process->vma_count; i++) {
        const struct vm_area *area = &process->vmas[i];

        if (area->type == VM_AREA_SHADOW_STACK &&
            area->end > start && area->start < end) {
            return true;
        }
    }
    return false;
}

static bool vm_unmap_pages_locked(struct user_process *process,
                                  uint64_t start, uint64_t end)
{
    bool changed = false;

    for (uint64_t address = start; address < end;
         address += KERNEL_PAGE_SIZE) {
        uint64_t entry;

        if (!paging_query_entry_root(process->root, address, &entry)) {
            continue;
        }
        if ((entry & PAGE_PRESENT) != 0) {
            uint64_t physical = entry & PAGE_ADDRESS_MASK;

            vm_page_mark_unmapped_locked(physical);
            vm_page_put_locked(physical);
            (void)paging_set_entry_root(process->root, address, 0);
            if (process->page_count != 0) {
                process->page_count--;
                container_memory_uncharge(process, 1u);
            }
            statistics.unmapped_pages++;
            changed = true;
        } else if ((entry & PAGE_SWAP) != 0) {
            uint64_t slot = (entry & PAGE_ADDRESS_MASK) >> PAGE_SWAP_SHIFT;

            swap_free_slot((int)slot);
            (void)paging_set_entry_root(process->root, address, 0);
            changed = true;
        }
    }
    return changed;
}

static void vm_file_writeback_locked(struct vm_file *file)
{
    if (file == NULL) {
        return;
    }
    for (uint32_t i = 0; i < VM_FILE_MAX_PAGES; i++) {
        vm_file_writeback_page_locked(file, i);
    }
}

static bool vm_unmap_locked(struct user_process *process, uint64_t start,
                            uint64_t end)
{
    bool changed;

    for (uint32_t i = 0; i < process->vma_count; i++) {
        struct vm_area *area = &process->vmas[i];

        if (area->end > start && area->start < end &&
            area->type == VM_AREA_FILE &&
            (area->flags & UAPI_MAP_SHARED) != 0 && area->file != NULL) {
            vm_file_writeback_locked(area->file);
        }
    }

    changed = vm_unmap_pages_locked(process, start, end);
    (void)vm_area_remove_range(process, start, end);
    return changed;
}

bool vm_map(struct user_process *process, uint64_t *address, uint64_t length,
            uint64_t prot, uint64_t flags, struct vm_file *file,
            uint64_t file_offset)
{
    uint64_t start;
    uint64_t end;
    enum vm_area_type type;
    bool fixed = (flags & UAPI_MAP_FIXED) != 0;
    bool shared = (flags & UAPI_MAP_SHARED) != 0;
    bool private = (flags & UAPI_MAP_PRIVATE) != 0;
    bool anonymous = (flags & UAPI_MAP_ANONYMOUS) != 0;
    uint64_t lock_flags;
    bool added;

    if (process == NULL || process->root == 0 || length == 0 ||
        (prot & ~(uint64_t)(UAPI_PROT_READ | UAPI_PROT_WRITE |
                            UAPI_PROT_EXEC)) != 0 ||
        ((prot & UAPI_PROT_WRITE) != 0 &&
         (prot & UAPI_PROT_EXEC) != 0) ||
        (length & (KERNEL_PAGE_SIZE - 1u)) != 0 ||
        (file_offset & (KERNEL_PAGE_SIZE - 1u)) != 0 ||
        shared == private ||
        (flags & ~(uint64_t)(UAPI_MAP_SHARED | UAPI_MAP_PRIVATE |
                             UAPI_MAP_FIXED | UAPI_MAP_ANONYMOUS)) != 0) {
        return false;
    }
    if (anonymous) {
        if (file != NULL) {
            return false;
        }
    } else {
        if (file == NULL || file_offset > file->capacity ||
            length > file->capacity - file_offset) {
            return false;
        }
        if (shared && (prot & UAPI_PROT_WRITE) != 0 && !file->writable) {
            return false;
        }
    }
    if (length > USER_ADDRESS_LIMIT) {
        return false;
    }

    lock_flags = spinlock_lock_irqsave(&vm_lock);
    if (fixed) {
        if (address == NULL || (*address & (KERNEL_PAGE_SIZE - 1u)) != 0 ||
            *address < VM_MMAP_BASE || *address >= VM_MMAP_LIMIT ||
            length > VM_MMAP_LIMIT - *address) {
            spinlock_unlock_irqrestore(&vm_lock, lock_flags);
            return false;
        }
        start = *address;
        (void)vm_unmap_locked(process, start, start + length);
    } else {
        if (!vm_find_gap(process, length, &start)) {
            spinlock_unlock_irqrestore(&vm_lock, lock_flags);
            return false;
        }
    }
    end = start + length;
    type = file != NULL ? VM_AREA_FILE : VM_AREA_ANON;

    added = vm_area_add(process, start, end, prot, flags, type, file,
                        file_offset);
    if (added) {
        statistics.mmaps++;
    }
    spinlock_unlock_irqrestore(&vm_lock, lock_flags);

    if (added) {
        paging_flush_root(process->root);
    }
    if (address != NULL) {
        *address = start;
    }
    return added;
}

bool vm_shadow_stack_create(struct user_process *process, uint64_t base,
                            uint64_t size)
{
    uint64_t lock_flags;
    uint64_t end;
    uint64_t pages_mapped = 0;
    bool mapped = false;

    if (process == NULL || process->root == 0 || size == 0 ||
        (base & (KERNEL_PAGE_SIZE - 1ull)) != 0 ||
        (size & (KERNEL_PAGE_SIZE - 1ull)) != 0 ||
        base >= USER_ADDRESS_LIMIT || size > USER_ADDRESS_LIMIT - base) {
        return false;
    }
    end = base + size;

    lock_flags = spinlock_lock_irqsave(&vm_lock);
    if (!vm_area_add(process, base, end, UAPI_PROT_READ, UAPI_MAP_PRIVATE,
                     VM_AREA_SHADOW_STACK, NULL, 0)) {
        spinlock_unlock_irqrestore(&vm_lock, lock_flags);
        return false;
    }

    for (uint64_t page = base; page < end; page += KERNEL_PAGE_SIZE) {
        uint64_t physical = vm_page_alloc_locked(VM_PAGE_ANON);

        if (physical == 0) {
            goto fail;
        }

        /*
         * Intel CET user shadow stack encoding: Write=0 and Dirty=1. The NX
         * bit keeps the region non-executable. User stores still fault
         * because PAGE_WRITE is clear; only the processor's shadow-stack
         * accesses may update the page.
         */
        if (!paging_set_entry_root(process->root, page,
                                   physical | PAGE_USER | PAGE_PRESENT |
                                       PAGE_DIRTY | PAGE_NX)) {
            vm_page_put_locked(physical);
            goto fail;
        }
        if (!container_memory_charge(process, 1u)) {
            (void)paging_set_entry_root(process->root, page, 0);
            vm_page_put_locked(physical);
            goto fail;
        }
        vm_page_mark_mapped_locked(physical);
        process->page_count++;
        statistics.mapped_pages++;
        statistics.shadow_stack_pages++;
        pages_mapped++;
    }

    statistics.shadow_stack_maps++;
    cet_record_shadow_stack_map((end - base) / KERNEL_PAGE_SIZE);
    mapped = true;

fail:
    if (!mapped) {
        /*
         * A partial create is not a published shadow stack: its pages are
         * freed below, so keep the cumulative page count consistent with the
         * successful-map count.
         */
        statistics.shadow_stack_pages -= pages_mapped;
        (void)vm_unmap_pages_locked(process, base, end);
        (void)vm_area_remove_range(process, base, end);
    }
    spinlock_unlock_irqrestore(&vm_lock, lock_flags);

    paging_flush_root(process->root);
    return mapped;
}

/*
 * Roll back a thread shadow stack whose scheduler slot could not be created.
 * vm_unmap() deliberately refuses VM_AREA_SHADOW_STACK so user code cannot
 * unmap its own CET stack; this internal helper is the only teardown path
 * before the whole process address space is destroyed.
 */
bool vm_shadow_stack_destroy(struct user_process *process, uint64_t base,
                             uint64_t size)
{
    uint64_t lock_flags;
    bool changed;

    if (process == NULL || process->root == 0 || size == 0 ||
        (base & (KERNEL_PAGE_SIZE - 1ull)) != 0 ||
        (size & (KERNEL_PAGE_SIZE - 1ull)) != 0 ||
        base >= USER_ADDRESS_LIMIT || size > USER_ADDRESS_LIMIT - base) {
        return false;
    }

    lock_flags = spinlock_lock_irqsave(&vm_lock);
    changed = vm_unmap_pages_locked(process, base, base + size);
    (void)vm_area_remove_range(process, base, base + size);
    spinlock_unlock_irqrestore(&vm_lock, lock_flags);

    if (changed) {
        paging_flush_root(process->root);
    }
    return true;
}

bool vm_shadow_stack_push(struct user_process *process, uint64_t stack_pointer,
                          uint64_t value)
{
    struct vm_area *area;
    struct paging_query query;

    if (process == NULL || process->root == 0 ||
        (stack_pointer & 7ull) != 0) {
        return false;
    }
    area = vm_area_find(process, stack_pointer);
    if (area == NULL || area->type != VM_AREA_SHADOW_STACK ||
        stack_pointer > area->end - sizeof(value)) {
        return false;
    }
    /*
     * A shadow-stack token is eight bytes. Refuse a token that would cross a
     * page boundary; the architectural SSP update must be one contiguous
     * write and the caller validates the new SSP separately.
     */
    if ((stack_pointer & (KERNEL_PAGE_SIZE - 1ull)) >
        KERNEL_PAGE_SIZE - sizeof(value)) {
        return false;
    }
    if (!paging_query_root(process->root, stack_pointer, &query) ||
        !query.present || !query.user) {
        return false;
    }
    memcpy(paging_phys_to_virt(query.physical), &value, sizeof(value));
    return true;
}

bool vm_unmap(struct user_process *process, uint64_t address, uint64_t length)
{
    uint64_t start;
    uint64_t end;
    uint64_t lock_flags;
    bool changed;

    if (process == NULL || length == 0 || address >= USER_ADDRESS_LIMIT ||
        length > USER_ADDRESS_LIMIT - address) {
        return false;
    }
    start = mm_align_down(address, KERNEL_PAGE_SIZE);
    end = mm_align_up(address + length, KERNEL_PAGE_SIZE);
    if (end < start || end > USER_ADDRESS_LIMIT) {
        return false;
    }

    lock_flags = spinlock_lock_irqsave(&vm_lock);
    if (vm_range_has_shadow_stack(process, start, end)) {
        spinlock_unlock_irqrestore(&vm_lock, lock_flags);
        return false;
    }
    changed = vm_unmap_locked(process, start, end);
    statistics.munmaps++;
    spinlock_unlock_irqrestore(&vm_lock, lock_flags);

    if (changed) {
        paging_flush_root(process->root);
    }
    return true;
}

bool vm_protect(struct user_process *process, uint64_t address,
                uint64_t length, uint64_t prot)
{
    uint64_t start;
    uint64_t end;
    uint64_t lock_flags;
    bool changed = false;

    if (process == NULL || process->root == 0 || length == 0 ||
        (prot & ~(uint64_t)(UAPI_PROT_READ | UAPI_PROT_WRITE |
                            UAPI_PROT_EXEC)) != 0 ||
        ((prot & UAPI_PROT_WRITE) != 0 &&
         (prot & UAPI_PROT_EXEC) != 0) ||
        address >= USER_ADDRESS_LIMIT ||
        length > USER_ADDRESS_LIMIT - address) {
        return false;
    }
    start = mm_align_down(address, KERNEL_PAGE_SIZE);
    end = mm_align_up(address + length, KERNEL_PAGE_SIZE);
    if (end < start || end > USER_ADDRESS_LIMIT) {
        return false;
    }

    lock_flags = spinlock_lock_irqsave(&vm_lock);
    if (vm_range_has_shadow_stack(process, start, end) ||
        !vm_range_covered(process, start, end) ||
        !vm_area_split_at(process, start) ||
        !vm_area_split_at(process, end)) {
        spinlock_unlock_irqrestore(&vm_lock, lock_flags);
        return false;
    }

    for (uint32_t i = 0; i < process->vma_count; i++) {
        struct vm_area *area = &process->vmas[i];

        if (area->start >= start && area->end <= end) {
            area->prot = prot;
        }
    }

    for (uint64_t page = start; page < end; page += KERNEL_PAGE_SIZE) {
        uint64_t entry;

        if (!paging_query_entry_root(process->root, page, &entry) ||
            (entry & PAGE_PRESENT) == 0) {
            continue;
        }

        uint64_t physical = entry & PAGE_ADDRESS_MASK;
        uint64_t flags = PAGE_USER | PAGE_PRESENT;

        if ((prot & UAPI_PROT_EXEC) == 0) {
            flags |= PAGE_NX;
        }
        if ((entry & PAGE_COW) != 0) {
            flags |= PAGE_COW;
        } else if ((prot & UAPI_PROT_WRITE) != 0) {
            flags |= PAGE_WRITE;
        }
        (void)paging_set_entry_root(process->root, page,
                                    physical | flags);
        changed = true;
    }
    statistics.mprotects++;
    spinlock_unlock_irqrestore(&vm_lock, lock_flags);

    if (changed) {
        paging_flush_root(process->root);
    }
    return true;
}

static void vm_prepare_memory(void)
{
    const struct pmm_stats *pmm = pmm_get_stats();

    if (pmm->free_frames <= low_watermark) {
        if (vm_reclaim_pages(VM_RECLAIM_BATCH) != 0) {
            statistics.pressure_reclaims++;
        }
    }
}

static bool vm_fault_locked(struct user_process *process, uint64_t address,
                            bool write, bool instruction, uint32_t *retry);

static bool vm_handle_fault_internal(struct user_process *process,
                                     uint64_t address, bool write,
                                     bool instruction)
{
    uint32_t retry = 0;
    uint32_t attempts = 0;
    bool result;

    for (;;) {
        uint64_t lock_flags = spinlock_lock_irqsave(&vm_lock);

        retry = 0;
        result = vm_fault_locked(process, address, write, instruction,
                                 &retry);
        spinlock_unlock_irqrestore(&vm_lock, lock_flags);
        if (result) {
            paging_flush_root(process->root);
            return true;
        }
        if (retry == 0) {
            return false;
        }
        if (++attempts > VM_RECLAIM_RETRIES) {
            return false;
        }
        (void)vm_reclaim_pages(VM_RECLAIM_BATCH);
    }
}

bool vm_handle_fault(struct user_process *process, uint64_t address,
                     bool write, bool instruction)
{
    if (process == NULL || !process->loaded ||
        address >= USER_ADDRESS_LIMIT) {
        statistics.rejected_faults++;
        return false;
    }
    vm_prepare_memory();
    statistics.faults++;
    if (vm_handle_fault_internal(process, address, write, instruction)) {
        return true;
    }
    statistics.rejected_faults++;
    return false;
}

static bool vm_fault_locked(struct user_process *process, uint64_t address,
                            bool write, bool instruction, uint32_t *retry)
{
    struct vm_area *area = vm_area_find(process, address);
    uint64_t entry = 0;
    bool have_entry;

    *retry = 0;
    if (area == NULL) {
        return false;
    }
    if (write && (area->prot & UAPI_PROT_WRITE) == 0) {
        return false;
    }
    if (instruction && (area->prot & UAPI_PROT_EXEC) == 0) {
        return false;
    }

    have_entry = paging_query_entry_root(process->root, address, &entry);
    if (have_entry && (entry & PAGE_PRESENT) != 0) {
        if (write && (entry & PAGE_WRITE) == 0) {
            if ((entry & PAGE_COW) == 0) {
                return false;
            }
            uint64_t old_physical = entry & PAGE_ADDRESS_MASK;
            uint64_t new_physical = vm_page_alloc_locked(VM_PAGE_ANON);

            if (new_physical == 0) {
                *retry = 1;
                return false;
            }
            memcpy(paging_phys_to_virt(new_physical),
                   paging_phys_to_virt(old_physical), KERNEL_PAGE_SIZE);

            uint64_t flags = PAGE_USER | PAGE_PRESENT | PAGE_WRITE;
            if ((area->prot & UAPI_PROT_EXEC) == 0) {
                flags |= PAGE_NX;
            }
            if (!paging_set_entry_root(process->root, address,
                                       new_physical | flags)) {
                vm_page_put_locked(new_physical);
                return false;
            }
            vm_page_mark_mapped_locked(new_physical);
            vm_page_mark_unmapped_locked(old_physical);
            vm_page_put_locked(old_physical);
            statistics.cow_faults++;
            return true;
        }
        if (instruction && (entry & PAGE_NX) != 0) {
            return false;
        }
        struct vm_page_desc *descriptor =
            vm_lookup_locked(entry & PAGE_ADDRESS_MASK);

        if (descriptor != NULL) {
            descriptor->referenced = true;
            descriptor->last_used = clock_counter++;
        }
        return true;
    }

    uint64_t new_entry;
    uint64_t physical = 0;

    if (have_entry && (entry & PAGE_SWAP) != 0) {
        uint64_t slot = (entry & PAGE_ADDRESS_MASK) >> PAGE_SWAP_SHIFT;

        physical = vm_page_alloc_locked(VM_PAGE_ANON);
        if (physical == 0) {
            *retry = 1;
            return false;
        }
        if (!swap_read_page((int)slot, physical)) {
            vm_page_put_locked(physical);
            return false;
        }
        swap_free_slot((int)slot);
        new_entry = physical | vm_pte_flags(area) | PAGE_PRESENT;
        statistics.swap_ins++;
    } else if (area->type == VM_AREA_FILE) {
        if (area->file == NULL) {
            return false;
        }
        uint64_t page_index =
            (area->file_offset + (address - area->start)) / KERNEL_PAGE_SIZE;
        uint64_t file_physical;
        struct vm_cache_page *cache;

        if (page_index >= VM_FILE_MAX_PAGES) {
            return false;
        }
        cache = &area->file->pages[page_index];

        if (cache->valid) {
            file_physical = cache->physical;
            statistics.cache_hits++;
        } else {
            file_physical = vm_page_alloc_locked(VM_PAGE_FILE);
            if (file_physical == 0) {
                *retry = 1;
                return false;
            }
            struct vm_page_desc *descriptor =
                vm_lookup_locked(file_physical);

            if (descriptor != NULL) {
                descriptor->file = area->file;
                descriptor->file_page = page_index;
            }
            uint64_t offset = page_index * KERNEL_PAGE_SIZE;
            uint64_t copy = 0;

            if (offset < area->file->size) {
                copy = area->file->size - offset;
                if (copy > KERNEL_PAGE_SIZE) {
                    copy = KERNEL_PAGE_SIZE;
                }
                memcpy(paging_phys_to_virt(file_physical),
                       area->file->data + offset, (size_t)copy);
            }
            memset((uint8_t *)paging_phys_to_virt(file_physical) + copy, 0,
                   (size_t)(KERNEL_PAGE_SIZE - copy));
            cache->physical = file_physical;
            cache->valid = true;
            cache->dirty = false;
            statistics.cache_misses++;
        }

        vm_page_get_locked(file_physical);
        if ((area->flags & UAPI_MAP_SHARED) != 0 &&
            (area->prot & UAPI_PROT_WRITE) != 0) {
            cache->dirty = true;
            struct vm_page_desc *descriptor =
                vm_lookup_locked(file_physical);

            if (descriptor != NULL) {
                descriptor->flags |= VM_PAGE_DIRTY;
            }
        }
        new_entry = file_physical | vm_pte_flags(area) | PAGE_PRESENT;
        statistics.file_faults++;
    } else {
        physical = vm_page_alloc_locked(VM_PAGE_ANON);
        if (physical == 0) {
            *retry = 1;
            return false;
        }
        new_entry = physical | vm_pte_flags(area) | PAGE_PRESENT;
        statistics.demand_faults++;
    }

    if (!paging_set_entry_root(process->root, address, new_entry)) {
        vm_page_put_locked(new_entry & PAGE_ADDRESS_MASK);
        return false;
    }
    if (!container_memory_charge(process, 1u)) {
        (void)paging_set_entry_root(process->root, address, 0);
        vm_page_put_locked(new_entry & PAGE_ADDRESS_MASK);
        return false;
    }
    vm_page_mark_mapped_locked(new_entry & PAGE_ADDRESS_MASK);
    process->page_count++;
    statistics.mapped_pages++;
    return true;
}

bool vm_ensure_page(struct user_process *process, uint64_t address,
                    bool write)
{
    uint64_t entry;
    struct paging_query query;

    if (process == NULL || address >= USER_ADDRESS_LIMIT) {
        return false;
    }
    if (!paging_query_entry_root(process->root, address, &entry) ||
        (entry & PAGE_PRESENT) == 0) {
        return vm_handle_fault(process, address, write, false);
    }
    if (write && (entry & PAGE_WRITE) == 0) {
        if ((entry & PAGE_COW) != 0) {
            return vm_handle_fault(process, address, true, false);
        }
        return false;
    }
    if (paging_query_root(process->root, address, &query) && query.present) {
        return true;
    }
    return false;
}

bool vm_process_range_valid(struct user_process *process, uint64_t address,
                            size_t length, bool write)
{
    uint64_t first;
    uint64_t last;

    if (length == 0) {
        return true;
    }
    if (process == NULL || !vm_range_valid(address, length)) {
        return false;
    }

    first = mm_align_down(address, KERNEL_PAGE_SIZE);
    last = mm_align_down(address + (uint64_t)length - 1u, KERNEL_PAGE_SIZE);

    for (uint64_t page = first;; page += KERNEL_PAGE_SIZE) {
        struct vm_area *area = vm_area_find(process, page);
        struct paging_query query;

        if (area == NULL) {
            return false;
        }
        if (write) {
            if ((area->prot & UAPI_PROT_WRITE) == 0) {
                return false;
            }
        } else if ((area->prot & (UAPI_PROT_READ | UAPI_PROT_WRITE)) == 0) {
            return false;
        }
        if (!vm_ensure_page(process, page, write) ||
            !paging_query_root(process->root, page, &query) ||
            !query.present || !query.user ||
            (write && !query.writable)) {
            return false;
        }
        if (page == last) {
            break;
        }
    }
    return true;
}

bool vm_copy_from_process(struct user_process *process, void *destination,
                          uint64_t source, size_t length)
{
    uint8_t *output = destination;

    if (length == 0) {
        return true;
    }
    if (process == NULL || !vm_range_valid(source, length)) {
        return false;
    }
    while (length > 0) {
        uint64_t page = mm_align_down(source, KERNEL_PAGE_SIZE);
        uint64_t offset = source - page;
        size_t chunk = (size_t)(KERNEL_PAGE_SIZE - offset);
        struct paging_query query;

        if (chunk > length) {
            chunk = length;
        }
        if (!vm_ensure_page(process, source, false) ||
            !paging_query_root(process->root, source, &query) ||
            !query.present || !query.user) {
            return false;
        }
        memcpy(output, paging_phys_to_virt(query.physical), chunk);
        output += chunk;
        source += chunk;
        length -= chunk;
    }
    return true;
}

bool vm_copy_to_process(struct user_process *process, uint64_t destination,
                        const void *source, size_t length)
{
    const uint8_t *input = source;

    if (length == 0) {
        return true;
    }
    if (process == NULL || !vm_range_valid(destination, length)) {
        return false;
    }
    while (length > 0) {
        uint64_t page = mm_align_down(destination, KERNEL_PAGE_SIZE);
        uint64_t offset = destination - page;
        size_t chunk = (size_t)(KERNEL_PAGE_SIZE - offset);
        struct paging_query query;

        if (chunk > length) {
            chunk = length;
        }
        if (!vm_ensure_page(process, destination, true) ||
            !paging_query_root(process->root, destination, &query) ||
            !query.present || !query.user || !query.writable) {
            return false;
        }
        memcpy(paging_phys_to_virt(query.physical), input, chunk);
        input += chunk;
        destination += chunk;
        length -= chunk;
    }
    return true;
}

static void vm_file_writeback_page_locked(struct vm_file *file,
                                          uint64_t index)
{
    struct vm_cache_page *cache;
    struct vm_page_desc *descriptor;
    bool dirty;

    if (file == NULL || !file->used || index >= VM_FILE_MAX_PAGES) {
        return;
    }
    cache = &file->pages[index];
    if (!cache->valid) {
        return;
    }

    descriptor = vm_lookup_locked(cache->physical);
    dirty = cache->dirty ||
            (descriptor != NULL &&
             (descriptor->flags & VM_PAGE_DIRTY) != 0) ||
            vm_page_dirty_in_mappings_locked(cache->physical);
    if (!dirty) {
        return;
    }

    uint64_t offset = index * KERNEL_PAGE_SIZE;
    uint64_t copy = 0;

    if (offset < file->capacity) {
        copy = file->capacity - offset;
        if (copy > KERNEL_PAGE_SIZE) {
            copy = KERNEL_PAGE_SIZE;
        }
        memcpy(file->data + offset, paging_phys_to_virt(cache->physical),
               (size_t)copy);
    }
    cache->dirty = false;
    if (descriptor != NULL) {
        descriptor->flags &= (uint16_t)~VM_PAGE_DIRTY;
    }
    statistics.writebacks++;
}

static void vm_file_ref_locked(struct vm_file *file)
{
    if (file != NULL) {
        file->refcount++;
    }
}

static void vm_file_unref_locked(struct vm_file *file)
{
    if (file == NULL || file->refcount == 0) {
        return;
    }
    file->refcount--;
    if (file->refcount != 0) {
        return;
    }

    for (uint32_t i = 0; i < VM_FILE_MAX_PAGES; i++) {
        if (file->pages[i].valid) {
            vm_page_put_locked(file->pages[i].physical);
            file->pages[i].valid = false;
            file->pages[i].physical = 0;
            file->pages[i].dirty = false;
        }
    }
    if (file->owns_data && file->data != NULL) {
        heap_free(file->data);
    }
    memset(file, 0, sizeof(*file));
}

struct vm_file *vm_file_create(const char *name, uint64_t capacity,
                               bool writable)
{
    struct vm_file *file = NULL;
    uint64_t flags;
    uint8_t *data;
    uint64_t maximum = VM_FILE_MAX_PAGES * KERNEL_PAGE_SIZE;

    if (capacity == 0) {
        capacity = KERNEL_PAGE_SIZE;
    }
    if (capacity > maximum) {
        return NULL;
    }
    capacity = mm_align_up(capacity, KERNEL_PAGE_SIZE);
    if (capacity > maximum) {
        return NULL;
    }
    data = heap_zalloc((size_t)capacity);
    if (data == NULL) {
        return NULL;
    }

    flags = spinlock_lock_irqsave(&vm_lock);
    for (uint32_t i = 0; i < VM_MAX_FILES; i++) {
        if (!files[i].used) {
            file = &files[i];
            memset(file, 0, sizeof(*file));
            file->used = true;
            file->writable = writable;
            file->owns_data = true;
            file->data = data;
            file->size = 0;
            file->capacity = capacity;
            file->refcount = 1;
            if (name != NULL) {
                strlcpy(file->name, name, sizeof(file->name));
            }
            break;
        }
    }
    spinlock_unlock_irqrestore(&vm_lock, flags);

    if (file == NULL) {
        heap_free(data);
    }
    return file;
}

struct vm_file *vm_file_create_static(const char *name, void *data,
                                      uint64_t size, bool writable)
{
    struct vm_file *file = NULL;
    uint64_t flags;

    if (data == NULL || size == 0) {
        return NULL;
    }

    flags = spinlock_lock_irqsave(&vm_lock);
    for (uint32_t i = 0; i < VM_MAX_FILES; i++) {
        if (!files[i].used) {
            file = &files[i];
            memset(file, 0, sizeof(*file));
            file->used = true;
            file->writable = writable;
            file->owns_data = false;
            file->data = data;
            file->size = size;
            file->capacity = size;
            file->refcount = 1;
            if (name != NULL) {
                strlcpy(file->name, name, sizeof(file->name));
            }
            break;
        }
    }
    spinlock_unlock_irqrestore(&vm_lock, flags);
    return file;
}

void vm_file_ref(struct vm_file *file)
{
    uint64_t flags;

    if (file == NULL) {
        return;
    }
    flags = spinlock_lock_irqsave(&vm_lock);
    vm_file_ref_locked(file);
    spinlock_unlock_irqrestore(&vm_lock, flags);
}

void vm_file_unref(struct vm_file *file)
{
    uint64_t flags;

    if (file == NULL) {
        return;
    }
    flags = spinlock_lock_irqsave(&vm_lock);
    vm_file_unref_locked(file);
    spinlock_unlock_irqrestore(&vm_lock, flags);
}

static long vm_file_read_locked(struct vm_file *file, uint64_t offset,
                                void *buffer, size_t length)
{
    uint8_t *output = buffer;

    if (file == NULL || !file->used || offset >= file->size) {
        return 0;
    }
    if (length > file->size - offset) {
        length = (size_t)(file->size - offset);
    }

    size_t done = 0;
    while (done < length) {
        uint64_t position = offset + done;
        uint64_t index = position / KERNEL_PAGE_SIZE;
        uint64_t page_offset = position % KERNEL_PAGE_SIZE;
        size_t chunk = (size_t)(KERNEL_PAGE_SIZE - page_offset);
        struct vm_cache_page *cache;

        if (chunk > length - done) {
            chunk = length - done;
        }
        if (index >= VM_FILE_MAX_PAGES) {
            break;
        }
        cache = &file->pages[index];
        if (!cache->valid) {
            uint64_t physical = vm_page_alloc_locked(VM_PAGE_FILE);

            if (physical == 0) {
                break;
            }
            struct vm_page_desc *descriptor = vm_lookup_locked(physical);

            if (descriptor != NULL) {
                descriptor->file = file;
                descriptor->file_page = index;
            }
            uint64_t page_base = index * KERNEL_PAGE_SIZE;
            uint64_t copy = 0;

            if (page_base < file->size) {
                copy = file->size - page_base;
                if (copy > KERNEL_PAGE_SIZE) {
                    copy = KERNEL_PAGE_SIZE;
                }
                memcpy(paging_phys_to_virt(physical),
                       file->data + page_base, (size_t)copy);
            }
            memset((uint8_t *)paging_phys_to_virt(physical) + copy, 0,
                   (size_t)(KERNEL_PAGE_SIZE - copy));
            cache->physical = physical;
            cache->valid = true;
            cache->dirty = false;
            statistics.cache_misses++;
        } else {
            statistics.cache_hits++;
        }
        memcpy(output + done,
               (uint8_t *)paging_phys_to_virt(cache->physical) + page_offset,
               chunk);
        done += chunk;
    }
    return (long)done;
}

static long vm_file_write_locked(struct vm_file *file, uint64_t offset,
                                 const void *buffer, size_t length)
{
    const uint8_t *input = buffer;

    if (file == NULL || !file->used || !file->writable) {
        return -UAPI_EPERM;
    }
    if (offset > file->capacity || length > file->capacity - offset) {
        return -UAPI_EINVAL;
    }

    size_t done = 0;
    while (done < length) {
        uint64_t position = offset + done;
        uint64_t index = position / KERNEL_PAGE_SIZE;
        uint64_t page_offset = position % KERNEL_PAGE_SIZE;
        size_t chunk = (size_t)(KERNEL_PAGE_SIZE - page_offset);
        struct vm_cache_page *cache;

        if (chunk > length - done) {
            chunk = length - done;
        }
        if (index >= VM_FILE_MAX_PAGES) {
            break;
        }
        cache = &file->pages[index];
        if (!cache->valid) {
            uint64_t physical = vm_page_alloc_locked(VM_PAGE_FILE);

            if (physical == 0) {
                break;
            }
            struct vm_page_desc *descriptor = vm_lookup_locked(physical);

            if (descriptor != NULL) {
                descriptor->file = file;
                descriptor->file_page = index;
            }
            uint64_t page_base = index * KERNEL_PAGE_SIZE;
            uint64_t copy = 0;

            if (page_base < file->size) {
                copy = file->size - page_base;
                if (copy > KERNEL_PAGE_SIZE) {
                    copy = KERNEL_PAGE_SIZE;
                }
                memcpy(paging_phys_to_virt(physical),
                       file->data + page_base, (size_t)copy);
            }
            memset((uint8_t *)paging_phys_to_virt(physical) + copy, 0,
                   (size_t)(KERNEL_PAGE_SIZE - copy));
            cache->physical = physical;
            cache->valid = true;
            cache->dirty = false;
            statistics.cache_misses++;
        } else {
            statistics.cache_hits++;
        }
        memcpy((uint8_t *)paging_phys_to_virt(cache->physical) + page_offset,
               input + done, chunk);
        cache->dirty = true;
        struct vm_page_desc *descriptor = vm_lookup_locked(cache->physical);

        if (descriptor != NULL) {
            descriptor->flags |= VM_PAGE_DIRTY;
        }
        done += chunk;
    }

    if (offset + done > file->size) {
        file->size = offset + done;
    }
    return (long)done;
}

long vm_file_read(struct vm_file *file, uint64_t offset, void *buffer,
                  size_t length)
{
    uint64_t flags;
    long result;

    if (file == NULL) {
        return -UAPI_EINVAL;
    }
    flags = spinlock_lock_irqsave(&vm_lock);
    result = vm_file_read_locked(file, offset, buffer, length);
    spinlock_unlock_irqrestore(&vm_lock, flags);
    return result;
}

long vm_file_write(struct vm_file *file, uint64_t offset,
                   const void *buffer, size_t length)
{
    uint64_t flags;
    long result;

    if (file == NULL) {
        return -UAPI_EINVAL;
    }
    flags = spinlock_lock_irqsave(&vm_lock);
    result = vm_file_write_locked(file, offset, buffer, length);
    spinlock_unlock_irqrestore(&vm_lock, flags);
    return result;
}

bool vm_file_writeback(struct vm_file *file)
{
    uint64_t flags;

    if (file == NULL) {
        return false;
    }
    flags = spinlock_lock_irqsave(&vm_lock);
    vm_file_writeback_locked(file);
    spinlock_unlock_irqrestore(&vm_lock, flags);
    return true;
}

static bool vm_file_resize_locked(struct vm_file *file, uint64_t capacity)
{
    uint64_t maximum = VM_FILE_MAX_PAGES * KERNEL_PAGE_SIZE;
    uint8_t *data;

    if (file == NULL || !file->used) {
        return false;
    }
    if (capacity == 0) {
        capacity = KERNEL_PAGE_SIZE;
    }
    if (capacity > maximum) {
        return false;
    }
    capacity = mm_align_up(capacity, KERNEL_PAGE_SIZE);
    if (capacity > maximum) {
        return false;
    }
    if (capacity <= file->capacity) {
        return true;
    }
    data = heap_zalloc((size_t)capacity);
    if (data == NULL) {
        return false;
    }
    if (file->data != NULL && file->size > 0) {
        memcpy(data, file->data, (size_t)file->size);
    }
    if (file->owns_data && file->data != NULL) {
        heap_free(file->data);
    }
    file->data = data;
    file->capacity = capacity;
    file->owns_data = true;
    return true;
}

static bool vm_file_truncate_locked(struct vm_file *file, uint64_t size)
{
    uint64_t old_size;
    uint64_t begin;
    uint64_t end;

    if (file == NULL || !file->used) {
        return false;
    }
    if (size > file->capacity && !vm_file_resize_locked(file, size)) {
        return false;
    }
    old_size = file->size;
    if (size == old_size) {
        return true;
    }
    begin = size < old_size ? size : old_size;
    end = size < old_size ? old_size : size;
    if (end > file->capacity) {
        end = file->capacity;
    }
    if (file->data != NULL && end > begin) {
        memset(file->data + begin, 0, (size_t)(end - begin));
    }
    for (uint32_t i = 0; i < VM_FILE_MAX_PAGES; i++) {
        uint64_t page_base = (uint64_t)i * KERNEL_PAGE_SIZE;
        uint64_t page_end = page_base + KERNEL_PAGE_SIZE;
        uint64_t zero_begin;
        uint64_t zero_end;

        if (!file->pages[i].valid) {
            continue;
        }
        zero_begin = begin > page_base ? begin : page_base;
        zero_end = end < page_end ? end : page_end;
        if (zero_end > zero_begin) {
            memset((uint8_t *)paging_phys_to_virt(file->pages[i].physical) +
                       (zero_begin - page_base),
                   0, (size_t)(zero_end - zero_begin));
            file->pages[i].dirty = true;
            struct vm_page_desc *descriptor =
                vm_lookup_locked(file->pages[i].physical);

            if (descriptor != NULL) {
                descriptor->flags |= VM_PAGE_DIRTY;
            }
        }
    }
    file->size = size;
    return true;
}

bool vm_file_resize(struct vm_file *file, uint64_t capacity)
{
    uint64_t flags;
    bool result;

    if (file == NULL) {
        return false;
    }
    flags = spinlock_lock_irqsave(&vm_lock);
    result = vm_file_resize_locked(file, capacity);
    spinlock_unlock_irqrestore(&vm_lock, flags);
    return result;
}

bool vm_file_truncate(struct vm_file *file, uint64_t size)
{
    uint64_t flags;
    bool result;

    if (file == NULL) {
        return false;
    }
    flags = spinlock_lock_irqsave(&vm_lock);
    result = vm_file_truncate_locked(file, size);
    spinlock_unlock_irqrestore(&vm_lock, flags);
    return result;
}

uint64_t vm_file_size(const struct vm_file *file)
{
    return file != NULL ? file->size : 0;
}

uint64_t vm_file_capacity(const struct vm_file *file)
{
    return file != NULL ? file->capacity : 0;
}

static bool vm_find_owner_locked(uint64_t physical,
                                 struct user_process **owner,
                                 uint64_t *address)
{
    for (uint32_t p = 0; p < VM_MAX_PROCESSES; p++) {
        struct user_process *process = processes[p];

        if (process == NULL || process->root == 0) {
            continue;
        }
        for (uint32_t v = 0; v < process->vma_count; v++) {
            struct vm_area *area = &process->vmas[v];

            for (uint64_t page = area->start; page < area->end;
                 page += KERNEL_PAGE_SIZE) {
                uint64_t entry;

                if (!paging_query_entry_root(process->root, page, &entry) ||
                    (entry & PAGE_PRESENT) == 0) {
                    continue;
                }
                if ((entry & PAGE_ADDRESS_MASK) == physical) {
                    *owner = process;
                    *address = page;
                    return true;
                }
            }
        }
    }
    return false;
}

uint32_t vm_reclaim_pages(uint32_t target)
{
    uint32_t reclaimed = 0;
    uint64_t roots[VM_MAX_PROCESSES + 1u];
    uint32_t root_count = 0;
    uint64_t flags;

    if (target == 0) {
        return 0;
    }

    flags = spinlock_lock_irqsave(&vm_lock);
    for (uint32_t scan = 0; scan < VM_MAX_MANAGED_PAGES * 2u &&
                            reclaimed < target; scan++) {
        struct vm_page_desc *descriptor;

        if (clock_hand >= VM_MAX_MANAGED_PAGES) {
            clock_hand = 0;
        }
        descriptor = &page_descriptors[clock_hand];
        clock_hand++;
        if (descriptor->refcount == 0) {
            continue;
        }
        if (descriptor->referenced) {
            descriptor->referenced = false;
            continue;
        }

        if ((descriptor->flags & VM_PAGE_FILE) != 0 &&
            descriptor->file != NULL) {
            struct vm_file *file = descriptor->file;
            uint64_t index = descriptor->file_page;

            if (descriptor->mapcount == 0) {
                if (index < VM_FILE_MAX_PAGES) {
                    if (file->pages[index].dirty) {
                        vm_file_writeback_page_locked(file, index);
                    }
                    file->pages[index].valid = false;
                    file->pages[index].physical = 0;
                }
                vm_page_put_locked(descriptor->physical);
                reclaimed++;
                statistics.reclaims++;
                continue;
            }

            if (index < VM_FILE_MAX_PAGES && file->pages[index].dirty) {
                vm_file_writeback_page_locked(file, index);
            }
            struct user_process *owner = NULL;
            uint64_t address = 0;

            if (vm_find_owner_locked(descriptor->physical, &owner,
                                     &address)) {
                (void)paging_set_entry_root(owner->root, address, 0);
                vm_page_mark_unmapped_locked(descriptor->physical);
                vm_page_put_locked(descriptor->physical);
                if (owner->page_count != 0) {
                    owner->page_count--;
                    container_memory_uncharge(owner, 1u);
                }
                statistics.unmapped_pages++;
                if (root_count < ARRAY_SIZE(roots)) {
                    roots[root_count++] = owner->root;
                }
                reclaimed++;
                statistics.reclaims++;
            }
            continue;
        }

        if ((descriptor->flags & VM_PAGE_ANON) == 0 ||
            descriptor->mapcount != 1 || descriptor->refcount != 1 ||
            !swap_available()) {
            continue;
        }

        struct user_process *owner = NULL;
        uint64_t address = 0;

        if (!vm_find_owner_locked(descriptor->physical, &owner, &address)) {
            continue;
        }
        int slot = swap_alloc_slot();

        if (slot < 0) {
            continue;
        }
        if (!swap_write_page(slot, descriptor->physical)) {
            swap_free_slot(slot);
            continue;
        }

        uint64_t swap_entry = PAGE_SWAP |
                              ((uint64_t)slot << PAGE_SWAP_SHIFT);
        (void)paging_set_entry_root(owner->root, address, swap_entry);
        vm_page_mark_unmapped_locked(descriptor->physical);
        vm_page_put_locked(descriptor->physical);
        if (owner->page_count != 0) {
            owner->page_count--;
            container_memory_uncharge(owner, 1u);
        }
        statistics.unmapped_pages++;
        if (root_count < ARRAY_SIZE(roots)) {
            roots[root_count++] = owner->root;
        }
        reclaimed++;
        statistics.reclaims++;
        statistics.swap_outs++;
    }
    spinlock_unlock_irqrestore(&vm_lock, flags);

    for (uint32_t i = 0; i < root_count; i++) {
        paging_flush_root(roots[i]);
    }
    return reclaimed;
}

void vm_set_low_watermark(uint64_t free_frames)
{
    low_watermark = free_frames;
}

uint64_t vm_low_watermark(void)
{
    return low_watermark;
}

uint64_t vm_swap_page_count(void)
{
    return swap_slot_count();
}

uint64_t vm_swap_used_pages(void)
{
    return swap_used_slots();
}

bool vm_swap_roundtrip_test(void)
{
    return swap_self_test();
}

bool vm_clone(struct user_process *parent, struct user_process *child)
{
    if (parent == NULL || child == NULL || parent->root == 0 ||
        child->root == 0) {
        return false;
    }

    /*
     * Bring swapped pages back before cloning. A swap slot is owned by one
     * PTE; sharing it between parent and child would require slot reference
     * counts. Faulting it in first keeps the clone path simple.
     */
    for (uint32_t v = 0; v < parent->vma_count; v++) {
        struct vm_area *area = &parent->vmas[v];

        for (uint64_t page = area->start; page < area->end;
             page += KERNEL_PAGE_SIZE) {
            uint64_t entry;

            if (paging_query_entry_root(parent->root, page, &entry) &&
                (entry & PAGE_PRESENT) == 0 && (entry & PAGE_SWAP) != 0) {
                if (!vm_handle_fault(parent, page, false, false)) {
                    return false;
                }
            }
        }
    }

    uint64_t flags = spinlock_lock_irqsave(&vm_lock);
    uint64_t parent_root = parent->root;

    child->vma_count = parent->vma_count;
    for (uint32_t i = 0; i < parent->vma_count; i++) {
        child->vmas[i] = parent->vmas[i];
        if (child->vmas[i].file != NULL) {
            vm_file_ref_locked(child->vmas[i].file);
        }
    }
    child->page_count = 0;

    for (uint32_t v = 0; v < parent->vma_count; v++) {
        struct vm_area *area = &parent->vmas[v];
        bool shared = (area->flags & UAPI_MAP_SHARED) != 0;

        for (uint64_t page = area->start; page < area->end;
             page += KERNEL_PAGE_SIZE) {
            uint64_t entry;

            if (!paging_query_entry_root(parent_root, page, &entry) ||
                (entry & PAGE_PRESENT) == 0) {
                continue;
            }

            uint64_t physical = entry & PAGE_ADDRESS_MASK;
            uint64_t pte_flags =
                entry & (PAGE_USER | PAGE_WRITE | PAGE_NX | PAGE_COW |
                         PAGE_ACCESSED | PAGE_DIRTY);

            if (area->type == VM_AREA_SHADOW_STACK) {
                /*
                 * Shadow stacks cannot be COW-shared: both sides would push
                 * different return addresses into the same physical page and
                 * the next ret would fail spuriously. Give the child a
                 * private deep copy with the same Write=0,Dirty=1 encoding.
                 */
                uint64_t copy = vm_page_alloc_locked(VM_PAGE_ANON);

                if (copy == 0) {
                    spinlock_unlock_irqrestore(&vm_lock, flags);
                    vm_process_destroy(child);
                    return false;
                }
                memcpy(paging_phys_to_virt(copy),
                       paging_phys_to_virt(physical), KERNEL_PAGE_SIZE);
                if (!container_memory_charge(child, 1u)) {
                    vm_page_put_locked(copy);
                    spinlock_unlock_irqrestore(&vm_lock, flags);
                    vm_process_destroy(child);
                    return false;
                }
                if (!paging_map_page_root_noflush(child->root, page, copy,
                                                  PAGE_USER | PAGE_PRESENT |
                                                      PAGE_DIRTY | PAGE_NX)) {
                    container_memory_uncharge(child, 1u);
                    vm_page_put_locked(copy);
                    spinlock_unlock_irqrestore(&vm_lock, flags);
                    vm_process_destroy(child);
                    return false;
                }
                vm_page_mark_mapped_locked(copy);
                child->page_count++;
                statistics.mapped_pages++;
                statistics.shadow_stack_pages++;
                continue;
            }

            if (!shared) {
                /*
                 * Every private page becomes copy-on-write, including pages
                 * that are currently read-only. A later mprotect(PROT_WRITE)
                 * must not turn a shared frame into a writable alias.
                 */
                pte_flags = (pte_flags & ~PAGE_WRITE) | PAGE_COW;
                (void)paging_set_entry_root(parent_root, page,
                                            physical | pte_flags |
                                                PAGE_PRESENT);
            }

            if (!container_memory_charge(child, 1u)) {
                spinlock_unlock_irqrestore(&vm_lock, flags);
                vm_process_destroy(child);
                return false;
            }
            if (!paging_map_page_root_noflush(child->root, page, physical,
                                              pte_flags)) {
                container_memory_uncharge(child, 1u);
                spinlock_unlock_irqrestore(&vm_lock, flags);
                vm_process_destroy(child);
                return false;
            }
            vm_page_get_locked(physical);
            vm_page_mark_mapped_locked(physical);
            child->page_count++;
            statistics.mapped_pages++;
        }
    }
    statistics.forks++;
    spinlock_unlock_irqrestore(&vm_lock, flags);
    paging_flush_root(parent_root);
    return true;
}

void vm_process_destroy(struct user_process *process)
{
    bool changed = false;
    uint64_t flags;

    if (process == NULL) {
        return;
    }

    flags = spinlock_lock_irqsave(&vm_lock);
    for (uint32_t i = 0; i < process->vma_count; i++) {
        struct vm_area *area = &process->vmas[i];

        if (area->type == VM_AREA_FILE &&
            (area->flags & UAPI_MAP_SHARED) != 0 && area->file != NULL) {
            vm_file_writeback_locked(area->file);
        }
        if (vm_unmap_pages_locked(process, area->start, area->end)) {
            changed = true;
        }
        if (area->file != NULL) {
            vm_file_unref_locked(area->file);
        }
    }
    process->vma_count = 0;
    process->page_count = 0;
    memset(process->vmas, 0, sizeof(process->vmas));
    spinlock_unlock_irqrestore(&vm_lock, flags);

    if (changed) {
        paging_flush_root(process->root);
    }
}

bool vm_register_process(struct user_process *process)
{
    uint64_t flags;

    if (process == NULL) {
        return false;
    }
    flags = spinlock_lock_irqsave(&vm_lock);
    for (uint32_t i = 0; i < VM_MAX_PROCESSES; i++) {
        if (processes[i] == process) {
            spinlock_unlock_irqrestore(&vm_lock, flags);
            return true;
        }
        if (processes[i] == NULL) {
            processes[i] = process;
            spinlock_unlock_irqrestore(&vm_lock, flags);
            return true;
        }
    }
    spinlock_unlock_irqrestore(&vm_lock, flags);
    return false;
}

void vm_unregister_process(struct user_process *process)
{
    uint64_t flags;

    if (process == NULL) {
        return;
    }
    flags = spinlock_lock_irqsave(&vm_lock);
    for (uint32_t i = 0; i < VM_MAX_PROCESSES; i++) {
        if (processes[i] == process) {
            processes[i] = NULL;
            break;
        }
    }
    spinlock_unlock_irqrestore(&vm_lock, flags);
}

uint32_t vm_process_page_count(const struct user_process *process)
{
    return process != NULL ? process->page_count : 0;
}

uint32_t vm_process_vma_count(const struct user_process *process)
{
    return process != NULL ? process->vma_count : 0;
}

uint64_t vm_page_alloc(uint32_t flags)
{
    uint64_t physical;
    uint64_t lock_flags;

    vm_prepare_memory();
    lock_flags = spinlock_lock_irqsave(&vm_lock);
    physical = vm_page_alloc_locked(flags);
    spinlock_unlock_irqrestore(&vm_lock, lock_flags);

    if (physical == 0) {
        (void)vm_reclaim_pages(VM_RECLAIM_BATCH);
        lock_flags = spinlock_lock_irqsave(&vm_lock);
        physical = vm_page_alloc_locked(flags);
        spinlock_unlock_irqrestore(&vm_lock, lock_flags);
    }
    return physical;
}

void vm_page_get(uint64_t physical)
{
    uint64_t flags = spinlock_lock_irqsave(&vm_lock);

    vm_page_get_locked(physical);
    spinlock_unlock_irqrestore(&vm_lock, flags);
}

void vm_page_put(uint64_t physical)
{
    uint64_t flags = spinlock_lock_irqsave(&vm_lock);

    vm_page_put_locked(physical);
    spinlock_unlock_irqrestore(&vm_lock, flags);
}

void vm_page_mark_mapped(uint64_t physical)
{
    uint64_t flags = spinlock_lock_irqsave(&vm_lock);

    vm_page_mark_mapped_locked(physical);
    spinlock_unlock_irqrestore(&vm_lock, flags);
}

void vm_page_mark_unmapped(uint64_t physical)
{
    uint64_t flags = spinlock_lock_irqsave(&vm_lock);

    vm_page_mark_unmapped_locked(physical);
    spinlock_unlock_irqrestore(&vm_lock, flags);
}

uint32_t vm_page_refcount(uint64_t physical)
{
    uint64_t flags = spinlock_lock_irqsave(&vm_lock);
    struct vm_page_desc *descriptor = vm_lookup_locked(physical);
    uint32_t result = descriptor != NULL ? descriptor->refcount : 0;

    spinlock_unlock_irqrestore(&vm_lock, flags);
    return result;
}

uint32_t vm_page_mapcount(uint64_t physical)
{
    uint64_t flags = spinlock_lock_irqsave(&vm_lock);
    struct vm_page_desc *descriptor = vm_lookup_locked(physical);
    uint32_t result = descriptor != NULL ? descriptor->mapcount : 0;

    spinlock_unlock_irqrestore(&vm_lock, flags);
    return result;
}

void vm_init(void)
{
    if (vm_initialized) {
        return;
    }

    memset(page_descriptors, 0, sizeof(page_descriptors));
    memset(page_lookup, 0xFF, sizeof(page_lookup));
    memset(files, 0, sizeof(files));
    memset(processes, 0, sizeof(processes));
    memset(&statistics, 0, sizeof(statistics));

    for (uint32_t i = 0; i < VM_MAX_MANAGED_PAGES; i++) {
        page_descriptors[i].next_free =
            i + 1u < VM_MAX_MANAGED_PAGES ? (uint16_t)(i + 1u) :
                                           VM_LOOKUP_NONE;
    }
    free_descriptor_head = 0;
    clock_hand = 0;
    clock_counter = 1;
    low_watermark = 32;
    vm_initialized = true;
}

const struct vm_stats *vm_get_stats(void)
{
    return &statistics;
}

void vm_report(void)
{
    pr_info("vm: vmas=%u managed_pages=%u stats mmap=%llu munmap=%llu mprotect=%llu faults=%llu demand=%llu cow=%llu file=%llu",
            VM_MAX_AREAS, VM_MAX_MANAGED_PAGES,
            (unsigned long long)statistics.mmaps,
            (unsigned long long)statistics.munmaps,
            (unsigned long long)statistics.mprotects,
            (unsigned long long)statistics.faults,
            (unsigned long long)statistics.demand_faults,
            (unsigned long long)statistics.cow_faults,
            (unsigned long long)statistics.file_faults);
    pr_info("vm: reclaim=%llu pressure=%llu swap_out=%llu swap_in=%llu writeback=%llu cache_hit=%llu cache_miss=%llu forks=%llu",
            (unsigned long long)statistics.reclaims,
            (unsigned long long)statistics.pressure_reclaims,
            (unsigned long long)statistics.swap_outs,
            (unsigned long long)statistics.swap_ins,
            (unsigned long long)statistics.writebacks,
            (unsigned long long)statistics.cache_hits,
            (unsigned long long)statistics.cache_misses,
            (unsigned long long)statistics.forks);
    pr_info("vm: shadow_stack_maps=%llu shadow_stack_pages=%llu",
            (unsigned long long)statistics.shadow_stack_maps,
            (unsigned long long)statistics.shadow_stack_pages);
}
