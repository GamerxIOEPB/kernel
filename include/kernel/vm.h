#ifndef KERNEL_VM_H
#define KERNEL_VM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#define VM_MAX_AREAS 64u
#define VM_MAX_FILES 16u
#define VM_MAX_PROCESSES 16u
#define VM_FILE_MAX_PAGES 128u
#define VM_MAX_MANAGED_PAGES 8192u
#define VM_MMAP_BASE 0x0000001000000000ull
#define VM_MMAP_LIMIT 0x0000007000000000ull

#define VM_PAGE_ANON  0x0001u
#define VM_PAGE_FILE  0x0002u
#define VM_PAGE_DIRTY 0x0004u

enum vm_area_type {
    VM_AREA_ANON = 0,
    VM_AREA_FILE,
    VM_AREA_IMAGE,
    VM_AREA_STACK,
    /*
     * CET user shadow stack. Pages are mapped with the architectural
     * Write=0,Dirty=1 signature and are never COW-shared: fork deep-copies
     * them so parent and child cannot corrupt each other's return history.
     */
    VM_AREA_SHADOW_STACK,
    /* Fixed read/execute user page holding the M48 sigreturn trampoline. */
    VM_AREA_SIGNAL_RESTORER,
};

struct vm_cache_page {
    uint64_t physical;
    bool valid;
    bool dirty;
};

struct vm_file {
    bool used;
    bool writable;
    bool owns_data;
    char name[24];
    uint8_t *data;
    uint64_t size;
    uint64_t capacity;
    uint32_t refcount;
    struct vm_cache_page pages[VM_FILE_MAX_PAGES];
};

struct vm_area {
    uint64_t start;
    uint64_t end;
    uint64_t prot;
    uint64_t flags;
    uint64_t file_offset;
    enum vm_area_type type;
    struct vm_file *file;
};

struct vm_stats {
    uint64_t mapped_pages;
    uint64_t unmapped_pages;
    uint64_t faults;
    uint64_t demand_faults;
    uint64_t cow_faults;
    uint64_t file_faults;
    uint64_t swap_ins;
    uint64_t swap_outs;
    uint64_t reclaims;
    uint64_t writebacks;
    uint64_t cache_hits;
    uint64_t cache_misses;
    uint64_t page_allocations;
    uint64_t page_frees;
    uint64_t forks;
    uint64_t mmaps;
    uint64_t munmaps;
    uint64_t mprotects;
    uint64_t rejected_faults;
    uint64_t pressure_reclaims;
    uint64_t vma_splits;
    uint64_t vma_merges;
    uint64_t shadow_stack_maps;
    uint64_t shadow_stack_pages;
};

struct user_process;

void vm_init(void);
void vm_report(void);
const struct vm_stats *vm_get_stats(void);

bool vm_register_process(struct user_process *process);
void vm_unregister_process(struct user_process *process);

bool vm_map(struct user_process *process, uint64_t *address, uint64_t length,
            uint64_t prot, uint64_t flags, struct vm_file *file,
            uint64_t file_offset);
bool vm_unmap(struct user_process *process, uint64_t address,
              uint64_t length);
bool vm_protect(struct user_process *process, uint64_t address,
                uint64_t length, uint64_t prot);
bool vm_area_add(struct user_process *process, uint64_t start, uint64_t end,
                 uint64_t prot, uint64_t flags, enum vm_area_type type,
                 struct vm_file *file, uint64_t file_offset);
bool vm_shadow_stack_create(struct user_process *process, uint64_t base,
                            uint64_t size);
bool vm_shadow_stack_destroy(struct user_process *process, uint64_t base,
                             uint64_t size);
/*
 * Push one return address onto the user shadow stack through the HHDM. User
 * PTEs are intentionally read-only, so signal delivery cannot use the normal
 * user-copy helper.
 */
bool vm_shadow_stack_push(struct user_process *process, uint64_t stack_pointer,
                          uint64_t value);
struct vm_area *vm_area_find(struct user_process *process, uint64_t address);
bool vm_clone(struct user_process *parent, struct user_process *child);
bool vm_handle_fault(struct user_process *process, uint64_t address,
                     bool write, bool instruction);
bool vm_ensure_page(struct user_process *process, uint64_t address,
                    bool write);
bool vm_process_range_valid(struct user_process *process, uint64_t address,
                            size_t length, bool write);
bool vm_copy_from_process(struct user_process *process, void *destination,
                          uint64_t source, size_t length);
bool vm_copy_to_process(struct user_process *process, uint64_t destination,
                        const void *source, size_t length);
void vm_process_destroy(struct user_process *process);

uint32_t vm_process_page_count(const struct user_process *process);
uint32_t vm_process_vma_count(const struct user_process *process);

struct vm_file *vm_file_create(const char *name, uint64_t capacity,
                               bool writable);
struct vm_file *vm_file_create_static(const char *name, void *data,
                                      uint64_t size, bool writable);
void vm_file_ref(struct vm_file *file);
void vm_file_unref(struct vm_file *file);
long vm_file_read(struct vm_file *file, uint64_t offset, void *buffer,
                  size_t length);
long vm_file_write(struct vm_file *file, uint64_t offset,
                   const void *buffer, size_t length);
bool vm_file_writeback(struct vm_file *file);
bool vm_file_resize(struct vm_file *file, uint64_t capacity);
bool vm_file_truncate(struct vm_file *file, uint64_t size);
uint64_t vm_file_size(const struct vm_file *file);
uint64_t vm_file_capacity(const struct vm_file *file);

uint64_t vm_page_alloc(uint32_t flags);
void vm_page_get(uint64_t physical);
void vm_page_put(uint64_t physical);
void vm_page_mark_mapped(uint64_t physical);
void vm_page_mark_unmapped(uint64_t physical);
uint32_t vm_page_refcount(uint64_t physical);
uint32_t vm_page_mapcount(uint64_t physical);

uint32_t vm_reclaim_pages(uint32_t target);
void vm_set_low_watermark(uint64_t free_frames);
uint64_t vm_low_watermark(void);
uint64_t vm_swap_page_count(void);
uint64_t vm_swap_used_pages(void);
bool vm_swap_roundtrip_test(void);

#endif /* KERNEL_VM_H */
