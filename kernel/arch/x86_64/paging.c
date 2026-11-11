#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/atomic.h>
#include <kernel/boot.h>
#include <kernel/compiler.h>
#include <kernel/cpu.h>
#include <kernel/idt.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/paging.h>
#include <kernel/panic.h>
#include <kernel/percpu.h>
#include <kernel/pmm.h>
#include <kernel/sched.h>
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
extern char __entry_text_start[];
extern char __entry_text_end[];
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

static uint64_t kpti_roots_created;
static uint64_t kpti_roots_destroyed;
static uint64_t kpti_supervisor_pages;
static uint64_t kpti_user_pages;

#define PCID_COUNT 4096u
#define INVPCID_INDIVIDUAL 0u
#define INVPCID_SINGLE_CONTEXT 1u
#define INVPCID_ALL_CONTEXT 2u

struct invpcid_descriptor {
    uint64_t pcid;
    uint64_t address;
} __attribute__((aligned(16)));

static bool pcid_supported;
static uint8_t pcid_used[PCID_COUNT];
static uint32_t pcid_active;
static uint64_t pcid_allocations;
static uint64_t pcid_releases;
static uint64_t pcid_invalidations;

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
    return paging_cr3_root(cpu_read_cr3());
}

static void paging_invpcid(uint64_t type, uint16_t pcid, uint64_t address)
{
    struct invpcid_descriptor descriptor = {
        .pcid = (uint64_t)pcid,
        .address = address,
    };

    __asm__ volatile("invpcid %0, %1"
                     :
                     : "m"(descriptor), "r"(type)
                     : "memory");
}

void paging_flush_tlb(void)
{
    uint64_t root;

    if (!paging_active) {
        return;
    }

    /*
     * With PCID enabled a CR3 reload only switches context and preserves
     * every tagged translation. INVPCID type 2 flushes all contexts,
     * including global translations, which is the same guarantee as the
     * CR4.PGE toggle used on the no-PCID fallback.
     */
    if (percpu_current()->pcid_enabled) {
        paging_invpcid(INVPCID_ALL_CONTEXT, 0, 0);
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

bool paging_pcid_supported(void)
{
    return pcid_supported;
}

bool paging_pcid_enabled(void)
{
    return percpu_current()->pcid_enabled;
}

void paging_enable_pcid_local(void)
{
    struct percpu *cpu = percpu_current();

    if (!pcid_supported) {
        cpu->pcid_enabled = false;
        return;
    }

    /*
     * CR4.PCIDE may only be set while CR3[11:0] is zero. The kernel root is
     * page-aligned and this runs before any process context is published.
     */
    uint64_t cr3 = cpu_read_cr3();
    if ((cr3 & PAGING_PCID_MASK) != 0) {
        cpu_write_cr3(paging_cr3_root(cr3));
    }
    uint64_t cr4 = cpu_read_cr4();
    if ((cr4 & CR4_PCIDE) == 0) {
        cpu_write_cr4(cr4 | CR4_PCIDE);
    }

    cpu->pcid_enabled = (cpu_read_cr4() & CR4_PCIDE) != 0;
    if (!cpu->pcid_enabled) {
        kpanic("paging: failed to enable CR4.PCIDE");
    }
}

uint16_t paging_pcid_alloc(void)
{
    uint16_t allocated = 0;
    uint64_t lock_flags;

    if (!pcid_supported) {
        return 0;
    }

    lock_flags = spinlock_lock_irqsave(&paging_lock);
    for (uint32_t index = 1; index < PCID_COUNT; index++) {
        if (pcid_used[index] == 0) {
            pcid_used[index] = 1;
            pcid_active++;
            pcid_allocations++;
            allocated = (uint16_t)index;
            break;
        }
    }
    spinlock_unlock_irqrestore(&paging_lock, lock_flags);
    return allocated;
}

void paging_invalidate_pcid(uint16_t pcid)
{
    if (!pcid_supported || !percpu_current()->pcid_enabled ||
        pcid >= PCID_COUNT) {
        return;
    }

    /*
     * PCID 0 is the kernel context. It is normally invalidated through
     * paging_flush_tlb(), but the single-context form is also valid and is
     * used by the M28 behavioral test to prove the INVPCID path.
     */
    paging_invpcid(INVPCID_SINGLE_CONTEXT, pcid, 0);
    atomic_add(&pcid_invalidations, 1u);

    /*
     * Existing shootdowns flush all contexts on the other CPUs. A targeted
     * per-PCID shootdown would be cheaper, but process teardown is rare and
     * the all-context flush keeps the invalidation protocol identical to the
     * no-PCID fallback.
     */
    smp_tlb_shootdown();
}

void paging_pcid_release(uint16_t pcid)
{
    uint64_t lock_flags;
    bool used;

    if (!pcid_supported || pcid == 0 || pcid >= PCID_COUNT) {
        return;
    }

    lock_flags = spinlock_lock_irqsave(&paging_lock);
    used = pcid_used[pcid] != 0;
    spinlock_unlock_irqrestore(&paging_lock, lock_flags);
    if (!used) {
        return;
    }

    /*
     * Keep the bitmap bit set until every CPU has invalidated the context, so
     * the PCID cannot be handed to a new process while stale translations
     * remain reachable.
     */
    paging_invalidate_pcid(pcid);

    lock_flags = spinlock_lock_irqsave(&paging_lock);
    if (pcid_used[pcid] != 0) {
        pcid_used[pcid] = 0;
        if (pcid_active > 0) {
            pcid_active--;
        }
        pcid_releases++;
    }
    spinlock_unlock_irqrestore(&paging_lock, lock_flags);
}

void paging_get_pcid_stats(struct pcid_stats *stats)
{
    if (stats == NULL) {
        return;
    }

    memset(stats, 0, sizeof(*stats));
    stats->supported = pcid_supported;
    stats->enabled = paging_pcid_enabled();
    stats->active = pcid_active;
    stats->allocations = pcid_allocations;
    stats->releases = pcid_releases;
    stats->invalidations = pcid_invalidations;
}

static bool paging_map_page_in(uint64_t root_physical,
                               uint64_t virtual_address,
                               uint64_t physical_address, uint64_t flags);
static void paging_free_address_space(uint64_t root_physical);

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

/*
 * KPTI user roots contain only the user half plus a handful of supervisor
 * entry-time mappings. These are the pages that must remain addressable from
 * the moment a ring-3 process is active until entry assembly has switched to
 * the kernel PML4: the entry stubs themselves, the IDT, the per-CPU metadata
 * (GDT/TSS/transition fields), IST stacks, and every scheduler thread stack.
 */
static bool paging_kpti_map_kernel_range(uint64_t root_physical,
                                         uint64_t virtual_start,
                                         uint64_t length, uint64_t flags)
{
    uint64_t first;
    uint64_t last;

    if (length == 0) {
        return true;
    }
    if (virtual_start > UINT64_MAX - length) {
        return false;
    }

    first = mm_align_down(virtual_start, KERNEL_PAGE_SIZE);
    last = mm_align_up(virtual_start + length, KERNEL_PAGE_SIZE);
    for (uint64_t address = first; address < last;
         address += KERNEL_PAGE_SIZE) {
        uint64_t physical = paging_virt_to_phys(address);

        if (physical == 0 ||
            !paging_map_page_root_noflush(root_physical, address, physical,
                                          flags)) {
            return false;
        }
        atomic_add(&kpti_supervisor_pages, 1u);
    }
    return true;
}

static bool paging_kpti_build_user_root(uint64_t root_physical)
{
    static const unsigned int ist_stacks[] = {
        PERCPU_STACK_DOUBLE_FAULT,
        PERCPU_STACK_NMI,
        PERCPU_STACK_MACHINE_CHECK,
    };

    uint64_t start = (uint64_t)(uintptr_t)__entry_text_start;
    uint64_t end = (uint64_t)(uintptr_t)__entry_text_end;

    /* Entry text and the IDT are executed/read before any CR3 switch. */
    if (end < start ||
        !paging_kpti_map_kernel_range(root_physical, start, end - start, 0)) {
        return false;
    }
    if (!paging_kpti_map_kernel_range(root_physical, idt_table_address(),
                                      idt_table_size(), PAGE_NX)) {
        return false;
    }

    for (uint32_t index = 0; index < KERNEL_MAX_CPUS; index++) {
        struct percpu *cpu = percpu_get(index);

        if (cpu == NULL ||
            !paging_kpti_map_kernel_range(root_physical,
                                          (uint64_t)(uintptr_t)cpu,
                                          KERNEL_PAGE_SIZE,
                                          PAGE_WRITE | PAGE_NX)) {
            return false;
        }
        for (uint32_t stack = 0;
             stack < sizeof(ist_stacks) / sizeof(ist_stacks[0]); stack++) {
            uint64_t bottom =
                percpu_stack_bottom(index, ist_stacks[stack]);

            if (bottom == 0 ||
                !paging_kpti_map_kernel_range(root_physical, bottom,
                                              PERCPU_IST_STACK_SIZE,
                                              PAGE_WRITE | PAGE_NX)) {
                return false;
            }
        }
    }

    for (uint32_t index = 0; index < SCHED_MAX_THREADS; index++) {
        uint64_t bottom = sched_stack_bottom(index);
        uint64_t top = sched_stack_top(index);

        if (bottom == 0 || top <= bottom ||
            !paging_kpti_map_kernel_range(root_physical, bottom,
                                          top - bottom,
                                          PAGE_WRITE | PAGE_NX)) {
            return false;
        }
    }
    return true;
}

uint64_t paging_create_address_space(void)
{
    uint64_t root = pmm_alloc_frame();

    if (root == 0) {
        return 0;
    }

    memset(paging_phys_to_virt(root), 0, KERNEL_PAGE_SIZE);
    if (!paging_kpti_build_user_root(root)) {
        paging_free_address_space(root);
        return 0;
    }
    atomic_add(&kpti_roots_created, 1u);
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

static void paging_free_root_tables(uint64_t root_physical)
{
    uint64_t *root = paging_phys_to_virt(root_physical);

    /*
     * Both halves are private to this root. The user half holds only page
     * tables above user leaf frames owned by the VM layer; the upper half
     * holds only the KPTI entry mappings and their private tables. Leaf pages
     * are never freed here.
     */
    for (uint32_t index = 0; index < PAGE_TABLE_ENTRIES; index++) {
        uint64_t entry = root[index];

        if ((entry & PAGE_PRESENT) == 0) {
            continue;
        }
        if ((entry & PAGE_HUGE) != 0) {
            kpanic("paging: huge entry in a user address space");
        }
        paging_free_table(entry & ENTRY_ADDRESS, 2u);
        root[index] = 0;
    }
}

static void paging_free_address_space(uint64_t root_physical)
{
    paging_free_root_tables(root_physical);
    pmm_free_frame(root_physical);
}

void paging_destroy_address_space(uint64_t root_physical)
{
    uint64_t lock_flags;

    if (root_physical == 0 || root_physical == pml4_physical) {
        return;
    }

    lock_flags = spinlock_lock_irqsave(&paging_lock);
    paging_free_root_tables(root_physical);
    spinlock_unlock_irqrestore(&paging_lock, lock_flags);
    pmm_free_frame(root_physical);
    atomic_add(&kpti_roots_destroyed, 1u);
}

void paging_activate_address_space(uint64_t root_physical)
{
    if (root_physical == 0) {
        root_physical = pml4_physical;
    }
    /*
     * This entry point installs a root without a user PCID. It is used during
     * boot and by tests; ring-3 entry/return publishes root | PCID through
     * the per-CPU user_cr3 slot instead.
     */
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
    if ((flags & PAGE_USER) != 0) {
        atomic_add(&kpti_user_pages, 1u);
    }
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
    if (paging_current_root() == root_physical) {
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
    const struct cpu_info *cpu_info = cpu_get_info();

    /*
     * PCID tagging is only safe with INVPCID: process teardown must invalidate
     * one context without discarding unrelated kernel translations. CPUs
     * without the pair keep the M27 no-PCID behavior.
     */
    pcid_supported = cpu_info->has_pcid && cpu_info->has_invpcid;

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

    /*
     * KPTI writes CR3 on every user entry and return. Global translations
     * survive a CR3 write, so the direct map must not use PAGE_GLOBAL;
     * otherwise a user root without these mappings could retain stale kernel
     * translations in the TLB.
     */
    uint64_t hhdm_flags = PAGE_WRITE | PAGE_NX;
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
    for (uint32_t index = 0; index < KERNEL_MAX_CPUS; index++) {
        struct percpu *cpu = percpu_get(index);

        cpu->kernel_cr3 = pml4_physical;
        cpu->user_cr3 = 0;
        cpu->kpti_user_entries = 0;
        cpu->kpti_user_returns = 0;
    }
    paging_activate_address_space(pml4_physical);
    paging_flush_tlb();
    paging_enable_pcid_local();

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
    pr_info("kpti: kernel CR3=0x%llx entry_text=[0x%llx,0x%llx) idt=0x%llx",
            (unsigned long long)pml4_physical,
            (unsigned long long)(uintptr_t)__entry_text_start,
            (unsigned long long)(uintptr_t)__entry_text_end,
            (unsigned long long)idt_table_address());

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

    /* Boot-time view; the final self-test report carries the end counters. */
    paging_report_pcid();
}

void paging_get_kpti_stats(struct kpti_stats *stats)
{
    if (stats == NULL) {
        return;
    }

    memset(stats, 0, sizeof(*stats));
    stats->roots_created = kpti_roots_created;
    stats->roots_destroyed = kpti_roots_destroyed;
    stats->supervisor_pages = kpti_supervisor_pages;
    stats->user_pages = kpti_user_pages;
    for (uint32_t index = 0; index < KERNEL_MAX_CPUS; index++) {
        struct percpu *cpu = percpu_get(index);

        if (cpu == NULL) {
            continue;
        }
        stats->user_entries +=
            atomic_load_relaxed(&cpu->kpti_user_entries);
        stats->user_returns +=
            atomic_load_relaxed(&cpu->kpti_user_returns);
    }
}

void paging_report_kpti(void)
{
    struct kpti_stats stats;

    paging_get_kpti_stats(&stats);
    pr_info("kpti: roots created=%llu destroyed=%llu supervisor_pages=%llu user_pages=%llu user_entries=%llu user_returns=%llu",
            (unsigned long long)stats.roots_created,
            (unsigned long long)stats.roots_destroyed,
            (unsigned long long)stats.supervisor_pages,
            (unsigned long long)stats.user_pages,
            (unsigned long long)stats.user_entries,
            (unsigned long long)stats.user_returns);
}

void paging_report_pcid(void)
{
    struct pcid_stats stats;

    paging_get_pcid_stats(&stats);
    pr_info("pcid: supported=%s enabled=%s kernel_pcid=%u active=%llu allocations=%llu releases=%llu invalidations=%llu",
            stats.supported ? "yes" : "no",
            stats.enabled ? "yes" : "no",
            PAGING_PCID_KERNEL,
            (unsigned long long)stats.active,
            (unsigned long long)stats.allocations,
            (unsigned long long)stats.releases,
            (unsigned long long)stats.invalidations);
}
