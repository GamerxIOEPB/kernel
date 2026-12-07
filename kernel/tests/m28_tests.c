#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m28_tests.h>
#include <kernel/mm.h>
#include <kernel/module.h>
#include <kernel/paging.h>
#include <kernel/percpu.h>
#include <kernel/pmm.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>

#define M28_PAGE_TABLE_ENTRIES 512u
#define M28_PML4_INDEX(virtual_address) \
    (((virtual_address) >> 39) & (M28_PAGE_TABLE_ENTRIES - 1u))
#define M28_PDPT_INDEX(virtual_address) \
    (((virtual_address) >> 30) & (M28_PAGE_TABLE_ENTRIES - 1u))
#define M28_PD_INDEX(virtual_address) \
    (((virtual_address) >> 21) & (M28_PAGE_TABLE_ENTRIES - 1u))
#define M28_PT_INDEX(virtual_address) \
    (((virtual_address) >> 12) & (M28_PAGE_TABLE_ENTRIES - 1u))
#define M28_USER_MODULE_INDEX 1u
#define M28_WAIT_SECONDS 30u

/*
 * Test-only unused kernel-half slot for the TLB invalidation probe. The
 * address is canonical and outside the kernel image and HHDM windows; the
 * test verifies the PML4 slot is empty before and after use.
 */
#define M28_TLB_SCRATCH 0xffffc90000000000ull
#define M28_TLB_VALUE_A 0x1111222233334444ull
#define M28_TLB_VALUE_B 0x5555666677778888ull

struct m28_walk {
    uint64_t entries[4];
    bool huge;
};

/*
 * Walk the four paging levels for one address, keeping every raw entry so the
 * invalidation probe can locate and later release the tables it allocated.
 */
static bool m28_walk_root(uint64_t root_physical, uint64_t virtual_address,
                          struct m28_walk *walk)
{
    uint64_t *table;
    uint64_t indexes[4];

    if (root_physical == 0 || walk == NULL) {
        return false;
    }

    memset(walk, 0, sizeof(*walk));
    indexes[0] = M28_PML4_INDEX(virtual_address);
    indexes[1] = M28_PDPT_INDEX(virtual_address);
    indexes[2] = M28_PD_INDEX(virtual_address);
    indexes[3] = M28_PT_INDEX(virtual_address);
    table = paging_phys_to_virt(root_physical);

    for (uint32_t level = 0; level < 4; level++) {
        uint64_t entry = table[indexes[level]];

        walk->entries[level] = entry;
        if ((entry & PAGE_PRESENT) == 0) {
            return false;
        }
        if ((entry & PAGE_HUGE) != 0) {
            walk->huge = true;
            return level == 2;
        }
        if (level < 3) {
            table = paging_phys_to_virt(entry & PAGE_ADDRESS_MASK);
        }
    }
    return true;
}

void m28_test_feature(void)
{
    const struct cpu_info *info = cpu_get_info();
    struct pcid_stats stats;
    uint64_t kernel_root = paging_pml4_physical();
    bool expected = info->has_pcid && info->has_invpcid;
    bool cr4_pcide = (cpu_read_cr4() & CR4_PCIDE) != 0;
    uint32_t online = 0;

    KTEST_ASSERT(paging_pcid_supported() == expected);
    KTEST_ASSERT(paging_pcid_enabled() == expected);
    KTEST_ASSERT(cr4_pcide == expected);

    paging_get_pcid_stats(&stats);
    KTEST_ASSERT(stats.supported == expected);
    KTEST_ASSERT(stats.enabled == expected);

    /* Ring 0 always runs on PCID 0 and the untagged kernel root. */
    KTEST_ASSERT(paging_cr3_pcid(cpu_read_cr3()) == PAGING_PCID_KERNEL);
    KTEST_ASSERT(paging_cr3_root(cpu_read_cr3()) == kernel_root);

    for (uint32_t index = 0; index < KERNEL_MAX_CPUS; index++) {
        struct percpu *cpu = percpu_get(index);

        KTEST_ASSERT(cpu != NULL);
        if (!percpu_cpu_is_online(index)) {
            continue;
        }
        KTEST_ASSERT(cpu->pcid_enabled == expected);
        KTEST_ASSERT(cpu->kernel_cr3 == kernel_root);
        online++;
    }
    KTEST_ASSERT(online != 0);

    pr_info("m28: PCID feature gating pcid=%s invpcid=%s supported=%s enabled=%s cr4_pcide=%s kernel_pcid=%u cpus=%u",
            info->has_pcid ? "yes" : "no",
            info->has_invpcid ? "yes" : "no",
            expected ? "yes" : "no", expected ? "yes" : "no",
            cr4_pcide ? "yes" : "no", PAGING_PCID_KERNEL,
            (unsigned int)online);
}

void m28_test_alloc(void)
{
    struct pcid_stats before;
    struct pcid_stats after;
    bool supported = paging_pcid_supported();
    uint16_t first;
    uint16_t second;
    uint16_t reallocated;

    paging_get_pcid_stats(&before);
    first = paging_pcid_alloc();
    if (!supported) {
        KTEST_ASSERT(first == 0);
        paging_pcid_release(0);
        paging_pcid_release(4096);
        paging_get_pcid_stats(&after);
        KTEST_ASSERT(after.allocations == before.allocations);
        KTEST_ASSERT(after.releases == before.releases);
        KTEST_ASSERT(after.invalidations == before.invalidations);
        KTEST_ASSERT(after.active == before.active);
        pr_info("m28: PCID allocation fallback supported=no alloc=0 active=%llu",
                (unsigned long long)after.active);
        return;
    }

    KTEST_ASSERT(first != 0);
    KTEST_ASSERT(first < 4096);
    paging_get_pcid_stats(&after);
    KTEST_ASSERT(after.allocations == before.allocations + 1u);
    KTEST_ASSERT(after.active == before.active + 1u);

    second = paging_pcid_alloc();
    KTEST_ASSERT(second != 0);
    KTEST_ASSERT(second != first);
    paging_get_pcid_stats(&after);
    KTEST_ASSERT(after.allocations == before.allocations + 2u);
    KTEST_ASSERT(after.active == before.active + 2u);

    paging_pcid_release(first);
    paging_get_pcid_stats(&after);
    KTEST_ASSERT(after.releases == before.releases + 1u);
    KTEST_ASSERT(after.invalidations == before.invalidations + 1u);
    KTEST_ASSERT(after.active == before.active + 1u);

    /* A second release must not invalidate or decrement the active count. */
    paging_pcid_release(first);
    paging_get_pcid_stats(&after);
    KTEST_ASSERT(after.releases == before.releases + 1u);
    KTEST_ASSERT(after.invalidations == before.invalidations + 1u);
    KTEST_ASSERT(after.active == before.active + 1u);

    /* The released identifier is the lowest free entry and is reusable. */
    reallocated = paging_pcid_alloc();
    KTEST_ASSERT(reallocated == first);
    paging_pcid_release(second);
    paging_pcid_release(reallocated);

    paging_get_pcid_stats(&after);
    KTEST_ASSERT(after.active == before.active);
    KTEST_ASSERT(after.releases == before.releases + 3u);
    KTEST_ASSERT(after.allocations == before.allocations + 3u);

    pr_info("m28: PCID allocation first=%u second=%u realloc=%u active=%llu allocations=%llu releases=%llu invalidations=%llu",
            (unsigned int)first, (unsigned int)second,
            (unsigned int)reallocated,
            (unsigned long long)after.active,
            (unsigned long long)(after.allocations - before.allocations),
            (unsigned long long)(after.releases - before.releases),
            (unsigned long long)(after.invalidations - before.invalidations));
}

void m28_test_cr3(void)
{
    const struct kernel_module *module = module_get(M28_USER_MODULE_INDEX);
    const char *error = NULL;
    static struct user_process process;
    struct pcid_stats before;
    struct pcid_stats loaded;
    struct pcid_stats destroyed;
    bool supported = paging_pcid_supported();
    uint64_t synthesized;
    uint64_t synthetic_root = 0x0000000123456000ull;

    synthesized = paging_user_cr3(synthetic_root, 0x123);
    KTEST_ASSERT(paging_cr3_root(synthesized) == synthetic_root);
    KTEST_ASSERT(paging_cr3_pcid(synthesized) == 0x123);
    KTEST_ASSERT((synthesized & PAGING_PCID_MASK) == 0x123);
    KTEST_ASSERT(paging_user_cr3(synthetic_root, PAGING_PCID_KERNEL) ==
                 synthetic_root);
    KTEST_ASSERT(paging_cr3_pcid(paging_user_cr3(synthetic_root, 0xFFF)) ==
                 0xFFF);

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);

    paging_get_pcid_stats(&before);
    KTEST_ASSERT(user_process_load_module_index(&process, M28_USER_MODULE_INDEX,
                                                "/m6test", &error));
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(process.loaded);
    KTEST_ASSERT(process.root != 0);
    KTEST_ASSERT((process.root & PAGING_PCID_MASK) == 0);
    KTEST_ASSERT(process.root != paging_pml4_physical());
    KTEST_ASSERT(process.user_cr3 ==
                 paging_user_cr3(process.root, process.pcid));

    paging_get_pcid_stats(&loaded);
    if (supported) {
        KTEST_ASSERT(process.pcid != 0);
        KTEST_ASSERT(process.pcid < 4096);
        KTEST_ASSERT(process.user_cr3 == (process.root | process.pcid));
        KTEST_ASSERT(process.user_cr3 != process.root);
        KTEST_ASSERT(loaded.allocations == before.allocations + 1u);
        KTEST_ASSERT(loaded.active == before.active + 1u);
    } else {
        KTEST_ASSERT(process.pcid == 0);
        KTEST_ASSERT(process.user_cr3 == process.root);
        KTEST_ASSERT(loaded.allocations == before.allocations);
        KTEST_ASSERT(loaded.active == before.active);
    }

    user_process_destroy(&process);
    paging_get_pcid_stats(&destroyed);
    if (supported) {
        KTEST_ASSERT(destroyed.releases == before.releases + 1u);
        KTEST_ASSERT(destroyed.invalidations == before.invalidations + 1u);
    } else {
        KTEST_ASSERT(destroyed.releases == before.releases);
        KTEST_ASSERT(destroyed.invalidations == before.invalidations);
    }
    KTEST_ASSERT(destroyed.active == before.active);

    pr_info("m28: PCID CR3 root=0x%llx pcid=%u user_cr3=0x%llx supported=%s tagged=%s",
            (unsigned long long)synthetic_root, 0x123u,
            (unsigned long long)synthesized, supported ? "yes" : "no",
            supported ? "yes" : "no");
}

void m28_test_transitions(void)
{
    const struct kernel_module *module = module_get(M28_USER_MODULE_INDEX);
    const char *error = NULL;
    static struct user_process process;
    struct pcid_stats before;
    struct pcid_stats running;
    struct pcid_stats destroyed;
    struct kpti_stats kpti_before;
    struct kpti_stats kpti_after;
    bool supported = paging_pcid_supported();
    uint16_t process_pcid;
    uint64_t process_cr3;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);

    paging_get_pcid_stats(&before);
    paging_get_kpti_stats(&kpti_before);
    KTEST_ASSERT(user_process_load_module_index(&process, M28_USER_MODULE_INDEX,
                                                "/m6test", &error));
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(process.loaded);
    if (supported) {
        KTEST_ASSERT(process.pcid != 0);
        KTEST_ASSERT(process.user_cr3 == (process.root | process.pcid));
    } else {
        KTEST_ASSERT(process.pcid == 0);
        KTEST_ASSERT(process.user_cr3 == process.root);
    }
    process_pcid = process.pcid;
    process_cr3 = process.user_cr3;

    KTEST_ASSERT(user_process_start(&process));
    KTEST_ASSERT(user_process_wait(&process, M28_WAIT_SECONDS));
    KTEST_ASSERT(process.exit_status == 0);

    paging_get_pcid_stats(&running);
    paging_get_kpti_stats(&kpti_after);
    /*
     * m6test forks twice, so the parent plus two children allocate PCIDs;
     * the children are reaped before the parent exits. The parent must still
     * hold its identifier after the workload completes. Without PCID the
     * allocator is a no-op and the counters must not move.
     */
    if (supported) {
        KTEST_ASSERT(running.allocations >= before.allocations + 1u);
        KTEST_ASSERT(running.active >= before.active + 1u);
    } else {
        KTEST_ASSERT(running.allocations == before.allocations);
        KTEST_ASSERT(running.active == before.active);
    }
    KTEST_ASSERT(kpti_after.user_entries > kpti_before.user_entries);
    KTEST_ASSERT(kpti_after.user_returns > kpti_before.user_returns);
    KTEST_ASSERT(kpti_after.user_entries - kpti_before.user_entries >= 2u);

    user_process_destroy(&process);
    paging_get_pcid_stats(&destroyed);
    if (supported) {
        KTEST_ASSERT(destroyed.releases > before.releases);
        KTEST_ASSERT(destroyed.invalidations > before.invalidations);
    } else {
        KTEST_ASSERT(destroyed.releases == before.releases);
        KTEST_ASSERT(destroyed.invalidations == before.invalidations);
    }
    KTEST_ASSERT(destroyed.active == before.active);

    pr_info("m28: PCID transitions pcid=%u user_cr3=0x%llx entries=%llu returns=%llu allocations=%llu releases=%llu invalidations=%llu",
            (unsigned int)process_pcid,
            (unsigned long long)process_cr3,
            (unsigned long long)(kpti_after.user_entries -
                                 kpti_before.user_entries),
            (unsigned long long)(kpti_after.user_returns -
                                 kpti_before.user_returns),
            (unsigned long long)(running.allocations - before.allocations),
            (unsigned long long)(destroyed.releases - before.releases),
            (unsigned long long)(destroyed.invalidations -
                                 before.invalidations));
}

void m28_test_invalidate(void)
{
    struct pcid_stats before;
    struct pcid_stats after;
    struct paging_query query;
    struct m28_walk walk;
    bool supported = paging_pcid_supported();
    uint16_t pcid;
    uint16_t reallocated;
    uint64_t root = 0;
    uint64_t leaf_frame = 0;
    uint64_t kernel_root = paging_pml4_physical();
    uint64_t *pml4 = paging_phys_to_virt(kernel_root);
    uint64_t pml4_index = M28_PML4_INDEX(M28_TLB_SCRATCH);
    uint64_t frame_a;
    uint64_t frame_b;
    uint64_t *pt;
    uint64_t *pd;
    uint64_t *pdpt;
    volatile uint64_t *window;

    paging_get_pcid_stats(&before);
    pcid = paging_pcid_alloc();
    if (!supported) {
        KTEST_ASSERT(pcid == 0);
        paging_invalidate_pcid(0);
        paging_pcid_release(0);
        paging_get_pcid_stats(&after);
        KTEST_ASSERT(after.allocations == before.allocations);
        KTEST_ASSERT(after.releases == before.releases);
        KTEST_ASSERT(after.invalidations == before.invalidations);
    } else {
        KTEST_ASSERT(pcid != 0);

        /*
         * A process root carries the PCID in CR3, not in its page tables.
         * Allocate one, map a user leaf, and verify the tagged publication
         * helper preserves the table address.
         */
        root = paging_create_address_space();
        KTEST_ASSERT(root != 0);
        leaf_frame = pmm_alloc_frame();
        KTEST_ASSERT(leaf_frame != 0);
        memset(paging_phys_to_virt(leaf_frame), 0x5a, KERNEL_PAGE_SIZE);
        KTEST_ASSERT(paging_map_page_root_noflush(root, USER_IMAGE_BASE,
                                                  leaf_frame,
                                                  PAGE_USER | PAGE_WRITE |
                                                      PAGE_NX));
        KTEST_ASSERT(paging_query_root(root, USER_IMAGE_BASE, &query));
        KTEST_ASSERT(query.present && query.user && query.physical == leaf_frame);
        KTEST_ASSERT(paging_cr3_root(paging_user_cr3(root, pcid)) == root);
        KTEST_ASSERT(paging_cr3_pcid(paging_user_cr3(root, pcid)) == pcid);

        /*
         * Invalidating while the PCID is still reserved must flush the
         * context without releasing the bitmap entry.
         */
        paging_invalidate_pcid(pcid);
        paging_get_pcid_stats(&after);
        KTEST_ASSERT(after.invalidations == before.invalidations + 1u);
        KTEST_ASSERT(after.releases == before.releases);
        KTEST_ASSERT(after.active == before.active + 1u);

        paging_pcid_release(pcid);
        paging_get_pcid_stats(&after);
        KTEST_ASSERT(after.invalidations == before.invalidations + 2u);
        KTEST_ASSERT(after.releases == before.releases + 1u);
        KTEST_ASSERT(after.active == before.active);

        /* Release invalidates before the identifier can be reused. */
        reallocated = paging_pcid_alloc();
        KTEST_ASSERT(reallocated == pcid);
        paging_pcid_release(reallocated);

        paging_destroy_address_space(root);
        pmm_free_frame(leaf_frame);
    }

    /*
     * Behavioral flush probe. A supervisor mapping in the live kernel root is
     * changed without flushing, so the first read must still hit the old
     * translation. paging_flush_tlb() must discard it, and the single-context
     * incantation must discard a second stale translation when PCID is active.
     */
    KTEST_ASSERT((pml4[pml4_index] & PAGE_PRESENT) == 0);
    KTEST_ASSERT(!paging_query(M28_TLB_SCRATCH, &query) || !query.present);

    frame_a = pmm_alloc_frame();
    frame_b = pmm_alloc_frame();
    KTEST_ASSERT(frame_a != 0);
    KTEST_ASSERT(frame_b != 0);
    *(volatile uint64_t *)paging_phys_to_virt(frame_a) = M28_TLB_VALUE_A;
    *(volatile uint64_t *)paging_phys_to_virt(frame_b) = M28_TLB_VALUE_B;

    KTEST_ASSERT(paging_map_page(M28_TLB_SCRATCH, frame_a,
                                 PAGE_WRITE | PAGE_NX));
    KTEST_ASSERT(m28_walk_root(kernel_root, M28_TLB_SCRATCH, &walk));
    KTEST_ASSERT(!walk.huge);
    KTEST_ASSERT((walk.entries[0] & PAGE_ADDRESS_MASK) != 0);
    KTEST_ASSERT((walk.entries[1] & PAGE_ADDRESS_MASK) != 0);
    KTEST_ASSERT((walk.entries[2] & PAGE_ADDRESS_MASK) != 0);

    pdpt = paging_phys_to_virt(walk.entries[0] & PAGE_ADDRESS_MASK);
    pd = paging_phys_to_virt(walk.entries[1] & PAGE_ADDRESS_MASK);
    pt = paging_phys_to_virt(walk.entries[2] & PAGE_ADDRESS_MASK);
    window = (volatile uint64_t *)(uintptr_t)M28_TLB_SCRATCH;

    KTEST_ASSERT(*window == M28_TLB_VALUE_A);
    __atomic_store_n(&pt[M28_PT_INDEX(M28_TLB_SCRATCH)],
                     (frame_b & PAGE_ADDRESS_MASK) | PAGE_PRESENT |
                         PAGE_WRITE | PAGE_NX,
                     __ATOMIC_RELEASE);
    __sync_synchronize();
    KTEST_ASSERT(*window == M28_TLB_VALUE_A);

    paging_flush_tlb();
    KTEST_ASSERT(*window == M28_TLB_VALUE_B);

    __atomic_store_n(&pt[M28_PT_INDEX(M28_TLB_SCRATCH)],
                     (frame_a & PAGE_ADDRESS_MASK) | PAGE_PRESENT |
                         PAGE_WRITE | PAGE_NX,
                     __ATOMIC_RELEASE);
    __sync_synchronize();
    KTEST_ASSERT(*window == M28_TLB_VALUE_B);

    if (paging_pcid_enabled()) {
        paging_invalidate_pcid(PAGING_PCID_KERNEL);
    } else {
        paging_flush_tlb();
    }
    KTEST_ASSERT(*window == M28_TLB_VALUE_A);

    KTEST_ASSERT(paging_unmap_page(M28_TLB_SCRATCH));
    pd[M28_PD_INDEX(M28_TLB_SCRATCH)] = 0;
    pdpt[M28_PDPT_INDEX(M28_TLB_SCRATCH)] = 0;
    pml4[pml4_index] = 0;
    pmm_free_frame(walk.entries[2] & PAGE_ADDRESS_MASK);
    pmm_free_frame(walk.entries[1] & PAGE_ADDRESS_MASK);
    pmm_free_frame(walk.entries[0] & PAGE_ADDRESS_MASK);
    pmm_free_frame(frame_a);
    pmm_free_frame(frame_b);
    paging_flush_tlb();
    KTEST_ASSERT(!paging_query(M28_TLB_SCRATCH, &query) || !query.present);

    paging_get_pcid_stats(&after);
    pr_info("m28: PCID invalidation supported=%s single_context=%s stale_flush=yes active=%llu invalidations=%llu",
            supported ? "yes" : "no",
            paging_pcid_enabled() ? "yes" : "fallback",
            (unsigned long long)after.active,
            (unsigned long long)(after.invalidations - before.invalidations));
}

void m28_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M49_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M28_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M27_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M26_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M25_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);

    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0);
    }
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_AUDIT_STREAM),
                        "audit_stream") == 0);

    pr_info("m28: syscall table unchanged count=%u abi=%u pcid=%u",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX,
            paging_pcid_enabled() ? 1u : 0u);
}
