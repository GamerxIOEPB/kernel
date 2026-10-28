#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/boot.h>
#include <kernel/compiler.h>
#include <kernel/cpu.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/paging.h>
#include <kernel/panic.h>
#include <kernel/percpu.h>
#include <kernel/pmm.h>
#include <kernel/smp.h>
#include <kernel/spinlock.h>
#include <kernel/string.h>

#define PAGE_TABLE_ENTRIES 512u
#define PML4_INDEX(virtual_address) \
    (((virtual_address) >> 39) & (PAGE_TABLE_ENTRIES - 1u))
#define PDPT_INDEX(virtual_address) \
    (((virtual_address) >> 30) & (PAGE_TABLE_ENTRIES - 1u))
#define PD_INDEX(virtual_address) \
    (((virtual_address) >> 21) & (PAGE_TABLE_ENTRIES - 1u))
#define PT_INDEX(virtual_address) \
    (((virtual_address) >> 12) & (PAGE_TABLE_ENTRIES - 1u))
#define ENTRY_ADDRESS PAGE_ADDRESS_MASK
#define HHDM_MAP_LIMIT 0x100000000ull
#define HHDM_PHYSICAL_LIMIT 0x0001000000000000ull
#define KERNEL_PML4_FIRST_INDEX 256u

extern char __kernel_start[];
extern char __kernel_end[];
extern char __text_start[];
extern char __text_end[];
extern char __rodata_start[];
extern char __rodata_end[];
extern char __data_start[];
extern char __data_end[];
extern char __bss_start[];
extern char __bss_end[];
extern char kernel_stack_guard[];

static uint64_t hhdm_offset;
static uint64_t pml4_physical;
static uint64_t kernel_physical_base;
static uint64_t kernel_virtual_base;
static bool paging_active;
static struct spinlock paging_lock = SPINLOCK_INITIALIZER;

static uint64_t *pml4_virtual(void)
{
    return (uint64_t *)paging_phys_to_virt(pml4_physical);
}

void *paging_phys_to_virt(uint64_t physical)
{
    return (void *)(uintptr_t)(hhdm_offset + physical);
}

uint64_t paging_current_root(void)
{
    return cpu_read_cr3();
}

void paging_flush_tlb(void)
{
    uint64_t root;

    if (!paging_active) {
        return;
    }

    root = cpu_read_cr3();
    /*
     * A plain CR3 reload preserves global translations. Toggle CR4.PGE and
     * reload so the new kernel mappings, including permission changes on
     * pages Limine also mapped, cannot survive in the TLB.
     */
    uint64_t cr4 = cpu_read_cr4();
    if ((cr4 & CR4_PGE) != 0) {
        cpu_write_cr4(cr4 & ~CR4_PGE);
        cpu_write_cr3(root);
        cpu_write_cr4(cr4);
    } else {
        cpu_write_cr3(root);
    }
}

static bool paging_map_page_in(uint64_t root_physical,
                               uint64_t virtual_address,
                               uint64_t physical_address, uint64_t flags);

static uint64_t *paging_table_pointer(uint64_t entry)
{
    return (uint64_t *)paging_phys_to_virt(entry & ENTRY_ADDRESS);
}

/*
 * U/S is checked at every level, not just at the leaf. A mapping created for
 * user mode therefore propagates PAGE_USER through newly allocated
 * intermediates and upgrades an existing shared intermediate when necessary.
 * Supervisor mappings keep the original supervisor-only intermediates.
 */
static uint64_t *paging_next_table(uint64_t *table, uint64_t index,
                                   bool create, uint64_t flags)
{
    uint64_t entry = table[index];

    if ((entry & PAGE_PRESENT) != 0) {
        if ((entry & PAGE_HUGE) != 0) {
            kpanic("paging: huge entry at an intermediate table level");
        }
        if ((flags & PAGE_USER) != 0 && (entry & PAGE_USER) == 0) {
            table[index] = entry | PAGE_USER;
        }
        return paging_table_pointer(entry);
    }

    if (!create) {
        return NULL;
    }

    uint64_t physical = pmm_alloc_frame();
    if (physical == 0) {
        return NULL;
    }
    table[index] = physical | PAGE_PRESENT | PAGE_WRITE |
                   (flags & PAGE_USER);
    return paging_table_pointer(table[index]);
}

static uint64_t *paging_leaf_entry_root(uint64_t root_physical,
                                        uint64_t virtual_address,
                                        bool create, uint64_t flags)
{
    uint64_t *root = paging_phys_to_virt(root_physical);
    uint64_t *pdpt =
        paging_next_table(root, PML4_INDEX(virtual_address), create, flags);
    if (pdpt == NULL) {
        return NULL;
    }

    uint64_t *pd = paging_next_table(pdpt, PDPT_INDEX(virtual_address), create,
                                     flags);
    if (pd == NULL) {
        return NULL;
    }

    uint64_t *pt = paging_next_table(pd, PD_INDEX(virtual_address), create,
                                     flags);
    if (pt == NULL) {
        return NULL;
    }

    return &pt[PT_INDEX(virtual_address)];
}

static bool paging_map_huge_2m(uint64_t virtual_address, uint64_t physical,
                               uint64_t flags)
{
    if ((physical & (KERNEL_TWO_MIB - 1u)) != 0 ||
        (virtual_address & (KERNEL_TWO_MIB - 1u)) != 0) {
        return false;
    }

    uint64_t *root = pml4_virtual();
    uint64_t *pdpt =
        paging_next_table(root, PML4_INDEX(virtual_address), true, flags);
    if (pdpt == NULL) {
        return false;
    }

    uint64_t *pd = paging_next_table(pdpt, PDPT_INDEX(virtual_address), true,
                                     flags);
    if (pd == NULL) {
        return false;
    }

    uint64_t index = PD_INDEX(virtual_address);
    if ((pd[index] & PAGE_PRESENT) != 0) {
        kpanic("paging: duplicate huge mapping for 0x%llx",
               (unsigned long long)virtual_address);
    }

    pd[index] = (physical & ~(KERNEL_TWO_MIB - 1u)) | flags | PAGE_PRESENT |
                PAGE_HUGE;
    return true;
}

uint64_t paging_create_address_space(void)
{
    uint64_t root = pmm_alloc_frame();

    if (root == 0) {
        return 0;
    }

    uint64_t *destination = paging_phys_to_virt(root);
    uint64_t *source = pml4_virtual();

    memset(destination, 0, KERNEL_PAGE_SIZE);
    /*
     * The kernel half is shared by every address space. User mappings live in
     * PML4 entries 0..255, so copying the upper half shares the kernel image,
     * HHDM, MMIO window, and all per-CPU structures without duplicating them.
     */
    for (uint32_t index = KERNEL_PML4_FIRST_INDEX;
         index < PAGE_TABLE_ENTRIES; index++) {
        destination[index] = source[index];
    }
    return root;
}

static void paging_free_table(uint64_t table_physical, uint32_t level)
{
    uint64_t *table = paging_phys_to_virt(table_physical);

    for (uint32_t index = 0; index < PAGE_TABLE_ENTRIES; index++) {
        uint64_t entry = table[index];

        if ((entry & PAGE_PRESENT) == 0) {
            continue;
        }
        if (level > 0 && (entry & PAGE_HUGE) == 0) {
            paging_free_table(entry & ENTRY_ADDRESS, level - 1u);
        }
    }
    pmm_free_frame(table_physical);
}

void paging_destroy_address_space(uint64_t root_physical)
{
    uint64_t *root;
    uint64_t lock_flags;

    if (root_physical == 0 || root_physical == pml4_physical) {
        return;
    }

    lock_flags = spinlock_lock_irqsave(&paging_lock);
    root = paging_phys_to_virt(root_physical);
    for (uint32_t index = 0; index < KERNEL_PML4_FIRST_INDEX; index++) {
        uint64_t entry = root[index];

        if ((entry & PAGE_PRESENT) == 0) {
            continue;
        }
        if ((entry & PAGE_HUGE) != 0) {
            kpanic("paging: huge user PML4 entry");
        }
        paging_free_table(entry & ENTRY_ADDRESS, 2u);
        root[index] = 0;
    }
    spinlock_unlock_irqrestore(&paging_lock, lock_flags);
    pmm_free_frame(root_physical);
}

void paging_activate_address_space(uint64_t root_physical)
{
    if (root_physical == 0) {
        root_physical = pml4_physical;
    }
    if (cpu_read_cr3() != root_physical) {
        cpu_write_cr3(root_physical);
    }
}

bool paging_map_page_root_noflush(uint64_t root_physical,
                                  uint64_t virtual_address,
                                  uint64_t physical_address, uint64_t flags)
{
    if (root_physical == 0) {
        return false;
    }
    if ((virtual_address & (KERNEL_PAGE_SIZE - 1u)) != 0 ||
        (physical_address & (KERNEL_PAGE_SIZE - 1u)) != 0) {
        return false;
    }

    uint64_t lock_flags = spinlock_lock_irqsave(&paging_lock);
    uint64_t *entry = paging_leaf_entry_root(root_physical, virtual_address,
                                             true, flags);
    if (entry == NULL) {
        spinlock_unlock_irqrestore(&paging_lock, lock_flags);
        return false;
    }
    if ((*entry & PAGE_PRESENT) != 0) {
        spinlock_unlock_irqrestore(&paging_lock, lock_flags);
        kpanic("paging: page 0x%llx is already mapped",
               (unsigned long long)virtual_address);
    }

    *entry = (physical_address & ENTRY_ADDRESS) | flags | PAGE_PRESENT;
    spinlock_unlock_irqrestore(&paging_lock, lock_flags);
    return true;
}

bool paging_map_page_root(uint64_t root_physical, uint64_t virtual_address,
                          uint64_t physical_address, uint64_t flags)
{
    if (!paging_map_page_root_noflush(root_physical, virtual_address,
                                      physical_address, flags)) {
        return false;
    }
    paging_flush_root(root_physical);
    return true;
}

bool paging_map_page(uint64_t virtual_address, uint64_t physical_address,
                     uint64_t flags)
{
    return paging_map_page_root(pml4_physical, virtual_address,
                                physical_address, flags);
}

/* Internal mapping helper used while the kernel-owned tables are being built. */
static bool paging_map_page_in(uint64_t root_physical,
                               uint64_t virtual_address,
                               uint64_t physical_address, uint64_t flags)
{
    if ((virtual_address & (KERNEL_PAGE_SIZE - 1u)) != 0 ||
        (physical_address & (KERNEL_PAGE_SIZE - 1u)) != 0) {
        return false;
    }

    uint64_t *entry = paging_leaf_entry_root(root_physical, virtual_address,
                                             true, flags);
    if (entry == NULL) {
        return false;
    }
    if ((*entry & PAGE_PRESENT) != 0) {
        kpanic("paging: page 0x%llx is already mapped",
               (unsigned long long)virtual_address);
    }

    *entry = (physical_address & ENTRY_ADDRESS) | flags | PAGE_PRESENT;
    return true;
}

bool paging_map_range(uint64_t virtual_address, uint64_t physical_address,
                      uint64_t length, uint64_t flags)
{
    uint64_t mapped = 0;
    uint64_t pages;

    if (length == 0 || (length & (KERNEL_PAGE_SIZE - 1u)) != 0 ||
        (virtual_address & (KERNEL_PAGE_SIZE - 1u)) != 0 ||
        (physical_address & (KERNEL_PAGE_SIZE - 1u)) != 0) {
        return false;
    }
    if (virtual_address > UINT64_MAX - length ||
        physical_address > UINT64_MAX - length) {
        return false;
    }

    pages = length / KERNEL_PAGE_SIZE;
    for (uint64_t page = 0; page < pages; page++) {
        uint64_t offset = page * KERNEL_PAGE_SIZE;

        if (!paging_map_page(virtual_address + offset,
                             physical_address + offset, flags)) {
            for (uint64_t undo = 0; undo < mapped; undo++) {
                (void)paging_unmap_page(virtual_address +
                                        undo * KERNEL_PAGE_SIZE);
            }
            return false;
        }
        mapped++;
    }
    return true;
}

bool paging_unmap_page_root(uint64_t root_physical,
                            uint64_t virtual_address)
{
    if (root_physical == 0) {
        return false;
    }

    uint64_t lock_flags = spinlock_lock_irqsave(&paging_lock);
    uint64_t *entry = paging_leaf_entry_root(root_physical, virtual_address,
                                             false, 0);
    if (entry == NULL || (*entry & (PAGE_PRESENT | PAGE_SWAP)) == 0) {
        spinlock_unlock_irqrestore(&paging_lock, lock_flags);
        return false;
    }

    *entry = 0;
    spinlock_unlock_irqrestore(&paging_lock, lock_flags);
    paging_flush_root(root_physical);
    return true;
}

bool paging_unmap_page(uint64_t virtual_address)
{
    return paging_unmap_page_root(pml4_physical, virtual_address);
}

bool paging_protect_page_root(uint64_t root_physical,
                              uint64_t virtual_address, uint64_t flags)
{
    if (root_physical == 0) {
        return false;
    }

    uint64_t lock_flags = spinlock_lock_irqsave(&paging_lock);
    uint64_t *entry = paging_leaf_entry_root(root_physical, virtual_address,
                                             false, 0);
    if (entry == NULL || (*entry & PAGE_PRESENT) == 0) {
        spinlock_unlock_irqrestore(&paging_lock, lock_flags);
        return false;
    }

    uint64_t physical = *entry & ENTRY_ADDRESS;
    *entry = physical | flags | PAGE_PRESENT;
    spinlock_unlock_irqrestore(&paging_lock, lock_flags);
    paging_flush_root(root_physical);
    return true;
}

bool paging_protect_page(uint64_t virtual_address, uint64_t flags)
{
    return paging_protect_page_root(pml4_physical, virtual_address, flags);
}

bool paging_query_entry_root(uint64_t root_physical,
                             uint64_t virtual_address, uint64_t *entry_out)
{
    uint64_t *root;
    uint64_t entry;
    uint64_t *table;

    if (root_physical == 0 || entry_out == NULL) {
        return false;
    }

    root = paging_phys_to_virt(root_physical);
    entry = root[PML4_INDEX(virtual_address)];
    if ((entry & PAGE_PRESENT) == 0) {
        return false;
    }
    table = paging_table_pointer(entry);

    entry = table[PDPT_INDEX(virtual_address)];
    if ((entry & PAGE_PRESENT) == 0 || (entry & PAGE_HUGE) != 0) {
        return false;
    }
    table = paging_table_pointer(entry);

    entry = table[PD_INDEX(virtual_address)];
    if ((entry & PAGE_PRESENT) == 0 || (entry & PAGE_HUGE) != 0) {
        return false;
    }
    table = paging_table_pointer(entry);

    *entry_out = table[PT_INDEX(virtual_address)];
    return true;
}

bool paging_set_entry_root(uint64_t root_physical, uint64_t virtual_address,
                           uint64_t entry)
{
    uint64_t lock_flags;
    uint64_t *leaf;

    if (root_physical == 0) {
        return false;
    }

    lock_flags = spinlock_lock_irqsave(&paging_lock);
    leaf = paging_leaf_entry_root(root_physical, virtual_address, true,
                                  PAGE_USER | PAGE_WRITE);
    if (leaf == NULL) {
        spinlock_unlock_irqrestore(&paging_lock, lock_flags);
        return false;
    }
    *leaf = entry;
    spinlock_unlock_irqrestore(&paging_lock, lock_flags);
    return true;
}

void paging_flush_root(uint64_t root_physical)
{
    if (root_physical == 0) {
        return;
    }
    if (cpu_read_cr3() == root_physical) {
        /*
         * Callers use this path after batching changes; a full local flush is
         * the only safe option because the API does not track which
         * addresses changed.
         */
        paging_flush_tlb();
    }
    smp_tlb_shootdown();
}

bool paging_query_root(uint64_t root_physical, uint64_t virtual_address,
                       struct paging_query *result)
{
    uint64_t entry;
    uint64_t *root;
    uint64_t *table;

    if (result == NULL || root_physical == 0) {
        return false;
    }

    memset(result, 0, sizeof(*result));

    root = paging_phys_to_virt(root_physical);
    entry = root[PML4_INDEX(virtual_address)];
    if ((entry & PAGE_PRESENT) == 0) {
        return false;
    }
    table = paging_table_pointer(entry);

    entry = table[PDPT_INDEX(virtual_address)];
    if ((entry & PAGE_PRESENT) == 0) {
        return false;
    }
    if ((entry & PAGE_HUGE) != 0) {
        result->present = true;
        result->writable = (entry & PAGE_WRITE) != 0;
        result->user = (entry & PAGE_USER) != 0;
        result->executable = (entry & PAGE_NX) == 0;
        result->huge = true;
        result->physical = (entry & ENTRY_ADDRESS) +
                           (virtual_address & 0x3FFFFFFFu);
        return true;
    }
    table = paging_table_pointer(entry);

    entry = table[PD_INDEX(virtual_address)];
    if ((entry & PAGE_PRESENT) == 0) {
        return false;
    }
    if ((entry & PAGE_HUGE) != 0) {
        result->present = true;
        result->writable = (entry & PAGE_WRITE) != 0;
        result->user = (entry & PAGE_USER) != 0;
        result->executable = (entry & PAGE_NX) == 0;
        result->huge = true;
        result->physical = (entry & ENTRY_ADDRESS) +
                           (virtual_address & (KERNEL_TWO_MIB - 1u));
        return true;
    }
    table = paging_table_pointer(entry);

    entry = table[PT_INDEX(virtual_address)];
    if ((entry & PAGE_PRESENT) == 0) {
        if ((entry & PAGE_SWAP) != 0) {
            result->swap = true;
            result->swap_slot =
                (entry & PAGE_ADDRESS_MASK) >> PAGE_SWAP_SHIFT;
        }
        return false;
    }

    result->present = true;
    result->writable = (entry & PAGE_WRITE) != 0;
    result->user = (entry & PAGE_USER) != 0;
    result->executable = (entry & PAGE_NX) == 0;
    result->cow = (entry & PAGE_COW) != 0;
    result->huge = false;
    result->physical = (entry & ENTRY_ADDRESS) +
                       (virtual_address & (KERNEL_PAGE_SIZE - 1u));
    return true;
}

bool paging_query(uint64_t virtual_address, struct paging_query *result)
{
    return paging_query_root(pml4_physical, virtual_address, result);
}

uint64_t paging_virt_to_phys(uint64_t virtual_address)
{
    struct paging_query query;

    if (!paging_query(virtual_address, &query)) {
        return 0;
    }
    return query.physical;
}

uint64_t paging_pml4_physical(void)
{
    return pml4_physical;
}

static uint64_t kernel_page_flags(uint64_t virtual_address)
{
    uint64_t text_start = (uint64_t)(uintptr_t)__text_start;
    uint64_t text_end = (uint64_t)(uintptr_t)__text_end;
    uint64_t rodata_start = (uint64_t)(uintptr_t)__rodata_start;
    uint64_t rodata_end = (uint64_t)(uintptr_t)__rodata_end;

    if (virtual_address >= text_start && virtual_address < text_end) {
        return 0; /* Read/execute, NX clear. */
    }
    if (virtual_address >= rodata_start && virtual_address < rodata_end) {
        return PAGE_NX; /* Read-only, non-executable. */
    }
    return PAGE_WRITE | PAGE_NX;
}

void paging_init(void)
{
    hhdm_offset = boot_hhdm_offset();
    if (hhdm_offset == 0 || (hhdm_offset & (KERNEL_TWO_MIB - 1u)) != 0) {
        kpanic("paging: HHDM offset is not 2 MiB aligned");
    }

    kernel_physical_base = boot_kernel_physical_base();
    kernel_virtual_base = boot_kernel_virtual_base();
    if (kernel_virtual_base != (uint64_t)(uintptr_t)__kernel_start ||
        (kernel_physical_base & (KERNEL_PAGE_SIZE - 1u)) != 0 ||
        (kernel_virtual_base & (KERNEL_PAGE_SIZE - 1u)) != 0) {
        kpanic("paging: unexpected kernel physical/virtual base");
    }

    pml4_physical = pmm_alloc_frame();
    if (pml4_physical == 0) {
        kpanic("paging: unable to allocate PML4");
    }
    paging_active = false;

    /*
     * Limine framebuffer addresses live in the HHDM. Derive the physical range
     * so its mapping can be uncached and so a framebuffer above the normal
     * 4 GiB direct-map limit is still reachable.
     */
    uint64_t framebuffer_physical = 0;
    uint64_t framebuffer_end = 0;
    bool framebuffer_mapped = false;
    const struct limine_framebuffer *framebuffer = boot_framebuffer();

    if (framebuffer != NULL && framebuffer->address != NULL &&
        framebuffer->height != 0 && framebuffer->pitch != 0 &&
        (uint64_t)(uintptr_t)framebuffer->address >= hhdm_offset) {
        uint64_t length;

        if (framebuffer->height > UINT64_MAX / framebuffer->pitch) {
            kpanic("paging: framebuffer size overflows");
        }
        length = framebuffer->height * framebuffer->pitch;
        framebuffer_physical = (uint64_t)(uintptr_t)framebuffer->address -
                               hhdm_offset;
        if (framebuffer_physical > UINT64_MAX - length ||
            framebuffer_physical + length > HHDM_PHYSICAL_LIMIT) {
            kpanic("paging: framebuffer lies outside the supported HHDM range");
        }
        framebuffer_end = framebuffer_physical + length;
        framebuffer_mapped = true;
    }

    uint64_t hhdm_flags = PAGE_WRITE | PAGE_NX | PAGE_GLOBAL;
    for (uint64_t physical = 0; physical < HHDM_MAP_LIMIT;
         physical += KERNEL_TWO_MIB) {
        uint64_t flags = hhdm_flags;

        if (framebuffer_mapped && physical < framebuffer_end &&
            physical + KERNEL_TWO_MIB > framebuffer_physical) {
            flags |= PAGE_PCD;
        }
        if (!paging_map_huge_2m(hhdm_offset + physical, physical, flags)) {
            kpanic("paging: failed to map HHDM at 0x%llx",
                   (unsigned long long)(hhdm_offset + physical));
        }
    }

    /* Map framebuffer chunks beyond the normal 4 GiB direct-map window. */
    if (framebuffer_mapped) {
        uint64_t first = mm_align_down(framebuffer_physical, KERNEL_TWO_MIB);
        uint64_t last = mm_align_up(framebuffer_end, KERNEL_TWO_MIB);

        if (first < HHDM_MAP_LIMIT) {
            first = HHDM_MAP_LIMIT;
        }
        for (uint64_t physical = first; physical < last;
             physical += KERNEL_TWO_MIB) {
            if (!paging_map_huge_2m(hhdm_offset + physical, physical,
                                    hhdm_flags | PAGE_PCD)) {
                kpanic("paging: failed to map framebuffer at 0x%llx",
                       (unsigned long long)(hhdm_offset + physical));
            }
        }
    }

    uint64_t image_start =
        mm_align_down((uint64_t)(uintptr_t)__kernel_start, KERNEL_PAGE_SIZE);
    uint64_t image_end =
        mm_align_up((uint64_t)(uintptr_t)__kernel_end, KERNEL_PAGE_SIZE);

    for (uint64_t virtual_address = image_start;
         virtual_address < image_end; virtual_address += KERNEL_PAGE_SIZE) {
        uint64_t physical =
            kernel_physical_base + (virtual_address - kernel_virtual_base);

        if (!paging_map_page_in(pml4_physical, virtual_address, physical,
                                kernel_page_flags(virtual_address))) {
            kpanic("paging: failed to map kernel page 0x%llx",
                   (unsigned long long)virtual_address);
        }
    }

    uint64_t guard = (uint64_t)(uintptr_t)kernel_stack_guard;
    if (guard < image_start || guard >= image_end ||
        (guard & (KERNEL_PAGE_SIZE - 1u)) != 0) {
        kpanic("paging: kernel stack guard is not page aligned in the image");
    }
    if (!paging_unmap_page(guard)) {
        kpanic("paging: failed to unmap kernel stack guard");
    }
    percpu_unmap_guards();

    paging_active = true;
    paging_activate_address_space(pml4_physical);
    paging_flush_tlb();

    if (paging_virt_to_phys((uint64_t)(uintptr_t)__kernel_start) !=
        kernel_physical_base) {
        kpanic("paging: kernel image translation is wrong after CR3 switch");
    }
}

void paging_report(void)
{
    struct paging_query query;

    pr_info("paging: PML4=0x%llx kernel physical=0x%llx virtual=0x%llx",
            (unsigned long long)pml4_physical,
            (unsigned long long)kernel_physical_base,
            (unsigned long long)kernel_virtual_base);

    if (paging_query((uint64_t)(uintptr_t)__text_start, &query)) {
        pr_info("paging: text=0x%llx->0x%llx flags=%s%s%s",
                (unsigned long long)(uintptr_t)__text_start,
                (unsigned long long)query.physical,
                query.writable ? "W" : "R",
                query.executable ? "X" : "-",
                query.user ? "U" : "S");
    }

    if (paging_query((uint64_t)(uintptr_t)__rodata_start, &query)) {
        pr_info("paging: rodata=0x%llx->0x%llx flags=%s%s%s",
                (unsigned long long)(uintptr_t)__rodata_start,
                (unsigned long long)query.physical,
                query.writable ? "W" : "R",
                query.executable ? "X" : "-",
                query.user ? "U" : "S");
    }

    if (paging_query((uint64_t)(uintptr_t)__data_start, &query)) {
        pr_info("paging: data=0x%llx->0x%llx flags=%s%s%s",
                (unsigned long long)(uintptr_t)__data_start,
                (unsigned long long)query.physical,
                query.writable ? "W" : "R",
                query.executable ? "X" : "-",
                query.user ? "U" : "S");
    }
}
