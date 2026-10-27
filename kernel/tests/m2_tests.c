#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/exceptions.h>
#include <kernel/heap.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m2_tests.h>
#include <kernel/mm.h>
#include <kernel/paging.h>
#include <kernel/pmm.h>
#include <kernel/slab.h>
#include <kernel/string.h>

#define M2_UNMAPPED_ADDRESS 0xffffffffc0000000ull
#define M2_SCRATCH_ADDRESS  0xffffb00000000000ull
#define M2_PHYSICAL_MASK    0x000FFFFFFFFFF000ull

extern char __kernel_start[];
extern char __kernel_end[];
extern char __text_start[];
extern char __rodata_start[];
extern char __data_start[];
extern char __bss_start[];
extern char kernel_stack_guard[];
extern char kernel_stack_bottom[];

static bool m2_pointer_in_kernel(const void *pointer)
{
    uintptr_t address = (uintptr_t)pointer;

    return address >= (uintptr_t)__kernel_start &&
           address < (uintptr_t)__kernel_end;
}

static bool m2_pmm_stats_equal(const struct pmm_stats *left,
                               const struct pmm_stats *right)
{
    return left->total_frames == right->total_frames &&
           left->usable_frames == right->usable_frames &&
           left->free_frames == right->free_frames &&
           left->allocated_frames == right->allocated_frames &&
           left->reserved_frames == right->reserved_frames &&
           left->deferred_frames == right->deferred_frames &&
           left->reclaimed_frames == right->reclaimed_frames &&
           left->first_reclaimed_frame == right->first_reclaimed_frame &&
           left->max_physical == right->max_physical;
}

static void m2_pattern_fill(void *pointer, size_t size, uint8_t seed)
{
    uint8_t *bytes = pointer;

    for (size_t i = 0; i < size; i++) {
        bytes[i] = (uint8_t)(seed + (uint8_t)(i * 13u));
    }
}

static bool m2_pattern_check(const void *pointer, size_t size, uint8_t seed)
{
    const uint8_t *bytes = pointer;

    for (size_t i = 0; i < size; i++) {
        if (bytes[i] != (uint8_t)(seed + (uint8_t)(i * 13u))) {
            return false;
        }
    }
    return true;
}

static bool m2_probe_write_fault(uint64_t address, uint64_t value,
                                 struct exception_record *record,
                                 struct page_fault_error *decoded)
{
    exception_probe_arm(EXC_PAGE_FAULT, record);
    exc_probe_write((volatile void *)(uintptr_t)address, value);
    exception_probe_disarm();

    if (!record->valid || record->vector != EXC_PAGE_FAULT ||
        record->cr2 != address) {
        return false;
    }
    return page_fault_decode(record->error_code, decoded);
}

static bool m2_probe_execute_fault(uint64_t address,
                                   struct exception_record *record,
                                   struct page_fault_error *decoded)
{
    exception_probe_arm(EXC_PAGE_FAULT, record);
    exc_probe_execute((void *)(uintptr_t)address);
    exception_probe_disarm();

    if (!record->valid || record->vector != EXC_PAGE_FAULT ||
        record->cr2 != address) {
        return false;
    }
    return page_fault_decode(record->error_code, decoded);
}

void m2_test_boot_snapshot(void)
{
    const struct limine_memmap_response *memmap = boot_memmap();
    const struct limine_rsdp_response *rsdp = boot_rsdp();
    const struct limine_framebuffer *framebuffer = boot_framebuffer();

    KTEST_ASSERT(memmap != NULL);
    KTEST_ASSERT(memmap->entry_count > 0);
    KTEST_ASSERT(memmap->entry_count <= 512);
    KTEST_ASSERT(m2_pointer_in_kernel(memmap));
    KTEST_ASSERT(m2_pointer_in_kernel(memmap->entries));
    KTEST_ASSERT(strcmp(boot_cmdline(), "m2") == 0);
    KTEST_ASSERT(m2_pointer_in_kernel(boot_cmdline()));
    KTEST_ASSERT(m2_pointer_in_kernel(boot_loader_name()));
    KTEST_ASSERT(m2_pointer_in_kernel(boot_loader_version()));
    KTEST_ASSERT(strlen(boot_loader_name()) > 0);
    KTEST_ASSERT(strlen(boot_loader_version()) > 0);

    for (uint64_t i = 0; i < memmap->entry_count; i++) {
        KTEST_ASSERT(memmap->entries[i] != NULL);
        KTEST_ASSERT(m2_pointer_in_kernel(memmap->entries[i]));
    }

    KTEST_ASSERT(rsdp != NULL);
    KTEST_ASSERT(rsdp->address != NULL);
    KTEST_ASSERT(m2_pointer_in_kernel(rsdp));

    KTEST_ASSERT(framebuffer != NULL);
    KTEST_ASSERT(framebuffer->address != NULL);
    KTEST_ASSERT(m2_pointer_in_kernel(framebuffer));
}

void m2_test_pmm_stats(void)
{
    const struct pmm_stats *stats = pmm_get_stats();
    uint64_t accounted;

    KTEST_ASSERT(stats->total_frames > 0);
    KTEST_ASSERT(stats->max_physical > 0);
    KTEST_ASSERT(stats->max_physical <= PMM_MAX_PHYSICAL);
    KTEST_ASSERT(stats->total_frames ==
                 mm_align_up(stats->max_physical, KERNEL_PAGE_SIZE) /
                     KERNEL_PAGE_SIZE);
    KTEST_ASSERT(stats->free_frames > 0);
    KTEST_ASSERT(stats->allocated_frames > 0);
    KTEST_ASSERT(stats->reserved_frames > 0);
    KTEST_ASSERT(stats->deferred_frames == 0);
    KTEST_ASSERT(stats->usable_frames >= stats->allocated_frames);
    KTEST_ASSERT(!pmm_frame_is_free(0));

    accounted = stats->free_frames + stats->allocated_frames +
                stats->reserved_frames;
    KTEST_ASSERT(accounted == stats->total_frames);
    KTEST_ASSERT(pmm_max_physical() == stats->max_physical);
}

void m2_test_pmm_alloc(void)
{
    struct pmm_stats before = *pmm_get_stats();
    uint64_t frame = pmm_alloc_frame();
    volatile uint64_t *view;

    KTEST_ASSERT(frame != 0);
    KTEST_ASSERT((frame & (KERNEL_PAGE_SIZE - 1u)) == 0);
    KTEST_ASSERT(frame < pmm_max_physical());
    KTEST_ASSERT(!pmm_frame_is_free(frame));

    view = (volatile uint64_t *)(uintptr_t)(boot_hhdm_offset() + frame);
    KTEST_ASSERT(view[0] == 0);
    KTEST_ASSERT(view[511] == 0);
    view[0] = 0x4D32504D4DULL;
    view[511] = 0x4652414D45ULL;
    KTEST_ASSERT(view[0] == 0x4D32504D4DULL);
    KTEST_ASSERT(view[511] == 0x4652414D45ULL);

    struct pmm_stats allocated = *pmm_get_stats();
    KTEST_ASSERT(allocated.free_frames == before.free_frames - 1);
    KTEST_ASSERT(allocated.allocated_frames == before.allocated_frames + 1);

    pmm_free_frame(frame);
    KTEST_ASSERT(pmm_frame_is_free(frame));
    KTEST_ASSERT(m2_pmm_stats_equal(&before, pmm_get_stats()));
}

void m2_test_pmm_contiguous(void)
{
    struct pmm_stats before = *pmm_get_stats();
    uint64_t base = pmm_alloc_frames(8);

    KTEST_ASSERT(base != 0);
    KTEST_ASSERT((base & (KERNEL_PAGE_SIZE - 1u)) == 0);
    KTEST_ASSERT(base + 8u * KERNEL_PAGE_SIZE <= pmm_max_physical());

    for (uint64_t page = 0; page < 8; page++) {
        volatile uint64_t *view = (volatile uint64_t *)(uintptr_t)(
            boot_hhdm_offset() + base + page * KERNEL_PAGE_SIZE);

        KTEST_ASSERT(view[0] == 0);
        view[0] = base + page * KERNEL_PAGE_SIZE;
    }

    for (uint64_t page = 0; page < 8; page++) {
        volatile uint64_t *view = (volatile uint64_t *)(uintptr_t)(
            boot_hhdm_offset() + base + page * KERNEL_PAGE_SIZE);

        KTEST_ASSERT(view[0] == base + page * KERNEL_PAGE_SIZE);
    }

    struct pmm_stats allocated = *pmm_get_stats();
    KTEST_ASSERT(allocated.free_frames == before.free_frames - 8);
    KTEST_ASSERT(allocated.allocated_frames == before.allocated_frames + 8);

    pmm_free_frames(base, 8);
    KTEST_ASSERT(m2_pmm_stats_equal(&before, pmm_get_stats()));
}

void m2_test_pmm_stress(void)
{
#define M2_PMM_STRESS_FRAMES 256u
    uint64_t frames[M2_PMM_STRESS_FRAMES];
    struct pmm_stats before = *pmm_get_stats();

    for (size_t i = 0; i < M2_PMM_STRESS_FRAMES; i++) {
        frames[i] = pmm_alloc_frame();
        KTEST_ASSERT(frames[i] != 0);
        KTEST_ASSERT(!pmm_frame_is_free(frames[i]));

        for (size_t j = 0; j < i; j++) {
            KTEST_ASSERT(frames[i] != frames[j]);
        }

        volatile uint64_t *view =
            (volatile uint64_t *)(uintptr_t)(boot_hhdm_offset() + frames[i]);
        view[7] = 0x5354524553530000ULL + i;
    }

    struct pmm_stats allocated = *pmm_get_stats();
    KTEST_ASSERT(allocated.free_frames ==
                 before.free_frames - M2_PMM_STRESS_FRAMES);
    KTEST_ASSERT(allocated.allocated_frames ==
                 before.allocated_frames + M2_PMM_STRESS_FRAMES);

    for (size_t i = 0; i < M2_PMM_STRESS_FRAMES; i++) {
        pmm_free_frame(frames[i]);
        KTEST_ASSERT(pmm_frame_is_free(frames[i]));
    }

    KTEST_ASSERT(m2_pmm_stats_equal(&before, pmm_get_stats()));
#undef M2_PMM_STRESS_FRAMES
}

void m2_test_pmm_exhaustion(void)
{
    struct pmm_stats before = *pmm_get_stats();
    struct pmm_stats saved = before;

    KTEST_ASSERT(pmm_alloc_frames(0) == 0);
    KTEST_ASSERT(m2_pmm_stats_equal(&before, pmm_get_stats()));

    KTEST_ASSERT(pmm_alloc_frames((size_t)saved.free_frames + 1u) == 0);
    KTEST_ASSERT(m2_pmm_stats_equal(&before, pmm_get_stats()));

    KTEST_ASSERT(pmm_alloc_frames(
                     (size_t)(PMM_MAX_PHYSICAL / KERNEL_PAGE_SIZE) + 1u) == 0);
    KTEST_ASSERT(m2_pmm_stats_equal(&before, pmm_get_stats()));
}

void m2_test_pmm_reclaim(void)
{
    const struct pmm_stats *stats = pmm_get_stats();
    uint64_t kernel_start = mm_align_down(boot_kernel_physical_base(),
                                          KERNEL_PAGE_SIZE);
    uint64_t kernel_end = mm_align_up(
        kernel_start + (uint64_t)(__kernel_end - __kernel_start),
        KERNEL_PAGE_SIZE);
    uint64_t first = stats->first_reclaimed_frame;

    KTEST_ASSERT(stats->deferred_frames == 0);
    KTEST_ASSERT(stats->reclaimed_frames > 0);
    KTEST_ASSERT(first != 0);
    KTEST_ASSERT((first & (KERNEL_PAGE_SIZE - 1u)) == 0);
    KTEST_ASSERT(first < stats->max_physical);
    KTEST_ASSERT(pmm_frame_is_free(first));
    KTEST_ASSERT(!(first >= kernel_start && first < kernel_end));

    /*
     * The snapshot must still be usable after the bootloader ranges have been
     * released. These accessors return kernel copies, not live Limine data.
     */
    const struct limine_memmap_response *memmap = boot_memmap();
    const struct limine_framebuffer *framebuffer = boot_framebuffer();

    KTEST_ASSERT(memmap != NULL);
    KTEST_ASSERT(memmap->entry_count > 0);
    KTEST_ASSERT(memmap->entries != NULL);
    KTEST_ASSERT(framebuffer != NULL);
    KTEST_ASSERT(framebuffer->address != NULL);
    KTEST_ASSERT(strcmp(boot_cmdline(), "m2") == 0);

    /*
     * A reclaimed frame must be reachable through the direct map. This writes
     * through the HHDM into memory that the bootloader used earlier; if the
     * CR3 switch or reclamation were wrong, this would fault or alias boot
     * data instead of behaving as ordinary free physical memory.
     */
    volatile uint64_t *reclaimed =
        (volatile uint64_t *)(uintptr_t)(boot_hhdm_offset() + first);
    reclaimed[0] = 0x4D325245434C4149ULL;
    KTEST_ASSERT(reclaimed[0] == 0x4D325245434C4149ULL);
    reclaimed[0] = 0;
    KTEST_ASSERT(reclaimed[0] == 0);
}

void m2_test_paging_layout(void)
{
    struct paging_query query;
    uint64_t cr3 = cpu_read_cr3();
    uint64_t hhdm = boot_hhdm_offset();
    uint64_t text = (uint64_t)(uintptr_t)__text_start;
    uint64_t text_offset = text - (uint64_t)(uintptr_t)__kernel_start;

    KTEST_ASSERT((cr3 & 0xFFFu) == 0);
    KTEST_ASSERT((cr3 & M2_PHYSICAL_MASK) == paging_pml4_physical());
    KTEST_ASSERT(paging_pml4_physical() != 0);
    KTEST_ASSERT(paging_virt_to_phys((uint64_t)(uintptr_t)__kernel_start) ==
                 boot_kernel_physical_base());
    KTEST_ASSERT(paging_virt_to_phys(text) ==
                 boot_kernel_physical_base() + text_offset);

    KTEST_ASSERT(paging_query(hhdm + 0x200000u, &query));
    KTEST_ASSERT(query.present);
    KTEST_ASSERT(query.writable);
    KTEST_ASSERT(!query.executable);
    KTEST_ASSERT(!query.user);
    KTEST_ASSERT(query.huge);
    KTEST_ASSERT(query.physical == 0x200000u);

    KTEST_ASSERT(!paging_query(M2_UNMAPPED_ADDRESS, &query));
}

void m2_test_paging_wx(void)
{
    struct paging_query text;
    struct paging_query rodata;
    struct paging_query data;
    struct paging_query bss;

    KTEST_ASSERT(paging_query((uint64_t)(uintptr_t)__text_start, &text));
    KTEST_ASSERT(paging_query((uint64_t)(uintptr_t)__rodata_start, &rodata));
    KTEST_ASSERT(paging_query((uint64_t)(uintptr_t)__data_start, &data));
    KTEST_ASSERT(paging_query((uint64_t)(uintptr_t)__bss_start, &bss));

    KTEST_ASSERT(text.present && rodata.present && data.present && bss.present);
    KTEST_ASSERT(!text.user && !rodata.user && !data.user && !bss.user);
    KTEST_ASSERT(!text.writable && text.executable && !text.huge);
    KTEST_ASSERT(!rodata.writable && !rodata.executable && !rodata.huge);
    KTEST_ASSERT(data.writable && !data.executable);
    KTEST_ASSERT(bss.writable && !bss.executable);

    KTEST_ASSERT(!(text.writable && text.executable));
    KTEST_ASSERT(!(rodata.writable && rodata.executable));
    KTEST_ASSERT(!(data.writable && data.executable));
    KTEST_ASSERT(!(bss.writable && bss.executable));
}

void m2_test_paging_map(void)
{
    struct pmm_stats before = *pmm_get_stats();
    uint64_t frame = pmm_alloc_frame();
    struct paging_query query;

    KTEST_ASSERT(frame != 0);
    KTEST_ASSERT(!paging_query(M2_SCRATCH_ADDRESS, &query));
    KTEST_ASSERT(paging_map_page(M2_SCRATCH_ADDRESS, frame,
                                 PAGE_WRITE | PAGE_NX));
    KTEST_ASSERT(paging_query(M2_SCRATCH_ADDRESS, &query));
    KTEST_ASSERT(query.present);
    KTEST_ASSERT(query.writable);
    KTEST_ASSERT(!query.executable);
    KTEST_ASSERT(!query.user);
    KTEST_ASSERT(!query.huge);
    KTEST_ASSERT(query.physical == frame);

    volatile uint64_t *scratch =
        (volatile uint64_t *)(uintptr_t)M2_SCRATCH_ADDRESS;
    scratch[0] = 0x4D3250414745ULL;
    KTEST_ASSERT(scratch[0] == 0x4D3250414745ULL);

    KTEST_ASSERT(paging_protect_page(M2_SCRATCH_ADDRESS, PAGE_NX));
    KTEST_ASSERT(paging_query(M2_SCRATCH_ADDRESS, &query));
    KTEST_ASSERT(!query.writable);
    KTEST_ASSERT(!query.executable);
    KTEST_ASSERT(query.physical == frame);

    KTEST_ASSERT(paging_unmap_page(M2_SCRATCH_ADDRESS));
    KTEST_ASSERT(!paging_query(M2_SCRATCH_ADDRESS, &query));
    pmm_free_frame(frame);

    struct pmm_stats after_tables = *pmm_get_stats();
    KTEST_ASSERT(after_tables.free_frames == before.free_frames - 3);
    KTEST_ASSERT(after_tables.allocated_frames ==
                 before.allocated_frames + 3);

    uint64_t range = pmm_alloc_frames(4);
    KTEST_ASSERT(range != 0);
    KTEST_ASSERT(paging_map_range(M2_SCRATCH_ADDRESS + 0x2000u, range,
                                  4u * KERNEL_PAGE_SIZE,
                                  PAGE_WRITE | PAGE_NX));
    for (uint64_t page = 0; page < 4; page++) {
        uint64_t address = M2_SCRATCH_ADDRESS + 0x2000u +
                           page * KERNEL_PAGE_SIZE;

        KTEST_ASSERT(paging_query(address, &query));
        KTEST_ASSERT(query.physical == range + page * KERNEL_PAGE_SIZE);
        KTEST_ASSERT(!query.executable);
        ((volatile uint64_t *)(uintptr_t)address)[0] =
            0x52414E4745000000ULL + page;
    }

    for (uint64_t page = 0; page < 4; page++) {
        KTEST_ASSERT(paging_unmap_page(M2_SCRATCH_ADDRESS + 0x2000u +
                                       page * KERNEL_PAGE_SIZE));
    }
    pmm_free_frames(range, 4);
    KTEST_ASSERT(m2_pmm_stats_equal(&after_tables, pmm_get_stats()));
}

void m2_test_paging_readonly(void)
{
    uint64_t address = (uint64_t)(uintptr_t)__rodata_start;
    volatile uint64_t *view = (volatile uint64_t *)(uintptr_t)address;
    uint64_t original = *view;
    struct exception_record record;
    struct page_fault_error decoded;

    KTEST_ASSERT(m2_probe_write_fault(address, original, &record, &decoded));
    KTEST_ASSERT(record.valid);
    KTEST_ASSERT(record.vector == EXC_PAGE_FAULT);
    KTEST_ASSERT(decoded.present);
    KTEST_ASSERT(decoded.write);
    KTEST_ASSERT(!decoded.user);
    KTEST_ASSERT(!decoded.instruction);
    KTEST_ASSERT(*view == original);
}

void m2_test_paging_nx(void)
{
    uint64_t address = (uint64_t)(uintptr_t)__data_start;
    struct exception_record record;
    struct page_fault_error decoded;

    KTEST_ASSERT(m2_probe_execute_fault(address, &record, &decoded));
    KTEST_ASSERT(record.valid);
    KTEST_ASSERT(record.vector == EXC_PAGE_FAULT);
    KTEST_ASSERT(decoded.present);
    KTEST_ASSERT(!decoded.write);
    KTEST_ASSERT(!decoded.user);
    KTEST_ASSERT(decoded.instruction);
}

void m2_test_paging_guards(void)
{
    uint64_t stack_guard = (uint64_t)(uintptr_t)kernel_stack_guard;
    uint64_t low_guard = heap_guard_low();
    uint64_t high_guard = heap_guard_high();
    struct paging_query query;
    struct exception_record record;
    struct page_fault_error decoded;

    KTEST_ASSERT((stack_guard & (KERNEL_PAGE_SIZE - 1u)) == 0);
    KTEST_ASSERT(stack_guard + KERNEL_PAGE_SIZE ==
                 (uint64_t)(uintptr_t)kernel_stack_bottom);
    KTEST_ASSERT(!paging_query(stack_guard, &query));
    KTEST_ASSERT(!paging_query(low_guard, &query));
    KTEST_ASSERT(!paging_query(high_guard, &query));

    KTEST_ASSERT(m2_probe_write_fault(stack_guard, 1, &record, &decoded));
    KTEST_ASSERT(record.valid);
    KTEST_ASSERT(!decoded.present);
    KTEST_ASSERT(decoded.write);
    KTEST_ASSERT(!decoded.instruction);

    KTEST_ASSERT(m2_probe_write_fault(low_guard, 1, &record, &decoded));
    KTEST_ASSERT(record.valid);
    KTEST_ASSERT(!decoded.present);
    KTEST_ASSERT(decoded.write);

    KTEST_ASSERT(m2_probe_write_fault(high_guard, 1, &record, &decoded));
    KTEST_ASSERT(record.valid);
    KTEST_ASSERT(!decoded.present);
    KTEST_ASSERT(decoded.write);
}

void m2_test_heap_basic(void)
{
    struct heap_stats before = *heap_get_stats();
    void *first = heap_alloc(64);
    void *second = heap_alloc(256);
    void *third = heap_zalloc(1024);

    KTEST_ASSERT(before.total_bytes == HEAP_SIZE);
    KTEST_ASSERT(before.allocated_bytes == 0);
    KTEST_ASSERT(heap_validate());

    KTEST_ASSERT(first != NULL);
    KTEST_ASSERT(second != NULL);
    KTEST_ASSERT(third != NULL);
    KTEST_ASSERT(((uintptr_t)first % 16u) == 0);
    KTEST_ASSERT(((uintptr_t)second % 16u) == 0);
    KTEST_ASSERT(((uintptr_t)third % 16u) == 0);

    memset(first, 0xA5, 64);
    memset(second, 0x5A, 256);
    for (size_t i = 0; i < 1024; i++) {
        KTEST_ASSERT(((uint8_t *)third)[i] == 0);
    }

    KTEST_ASSERT(heap_validate());
    struct heap_stats allocated = *heap_get_stats();
    KTEST_ASSERT(allocated.allocated_bytes == 64u + 256u + 1024u);
    KTEST_ASSERT(allocated.allocations >= 3);
    KTEST_ASSERT(allocated.peak_allocated_bytes >= allocated.allocated_bytes);

    heap_free(first);
    heap_free(second);
    heap_free(third);
    KTEST_ASSERT(heap_validate());

    struct heap_stats after = *heap_get_stats();
    KTEST_ASSERT(after.allocated_bytes == 0);
    KTEST_ASSERT(after.free_bytes == HEAP_SIZE);
    KTEST_ASSERT(after.free_blocks == 1);
}

void m2_test_heap_aligned(void)
{
    static const struct {
        size_t size;
        size_t alignment;
    } requests[] = {
        {1u, 16u},
        {7u, 64u},
        {300u, 256u},
        {33u, 4096u},
    };
    void *blocks[4];

    KTEST_ASSERT(heap_validate());
    for (size_t i = 0; i < 4; i++) {
        blocks[i] = heap_alloc_aligned(requests[i].size,
                                       requests[i].alignment);
        KTEST_ASSERT(blocks[i] != NULL);
        KTEST_ASSERT(((uintptr_t)blocks[i] % requests[i].alignment) == 0);
        m2_pattern_fill(blocks[i], requests[i].size, (uint8_t)i);
    }
    KTEST_ASSERT(heap_validate());
    for (size_t i = 0; i < 4; i++) {
        KTEST_ASSERT(m2_pattern_check(blocks[i], requests[i].size,
                                      (uint8_t)i));
        heap_free(blocks[i]);
    }
    KTEST_ASSERT(heap_validate());

    uint64_t failures = heap_get_stats()->failures;
    KTEST_ASSERT(heap_alloc_aligned(16, 24) == NULL);
    KTEST_ASSERT(heap_alloc(0) == NULL);
    KTEST_ASSERT(heap_alloc(SIZE_MAX) == NULL);
    KTEST_ASSERT(heap_get_stats()->failures == failures + 3);
    KTEST_ASSERT(strlen(heap_last_error()) > 0);
    KTEST_ASSERT(heap_get_stats()->allocated_bytes == 0);
    KTEST_ASSERT(heap_get_stats()->free_bytes == HEAP_SIZE);
}

void m2_test_heap_stress(void)
{
#define M2_HEAP_STRESS_BLOCKS 128u
    void *blocks[M2_HEAP_STRESS_BLOCKS];
    size_t sizes[M2_HEAP_STRESS_BLOCKS];
    uint64_t failures = heap_get_stats()->failures;

    for (size_t i = 0; i < M2_HEAP_STRESS_BLOCKS; i++) {
        sizes[i] = 1u + (i * 37u) % 512u;
        blocks[i] = heap_alloc(sizes[i]);
        KTEST_ASSERT(blocks[i] != NULL);
        m2_pattern_fill(blocks[i], sizes[i], (uint8_t)(i * 7u));
    }
    KTEST_ASSERT(heap_validate());

    for (size_t i = 0; i < M2_HEAP_STRESS_BLOCKS; i++) {
        KTEST_ASSERT(m2_pattern_check(blocks[i], sizes[i],
                                      (uint8_t)(i * 7u)));
    }

    for (size_t i = 0; i < M2_HEAP_STRESS_BLOCKS; i += 2) {
        heap_free(blocks[i]);
    }
    KTEST_ASSERT(heap_validate());

    for (size_t i = 1; i < M2_HEAP_STRESS_BLOCKS; i += 2) {
        heap_free(blocks[i]);
    }
    KTEST_ASSERT(heap_validate());

    struct heap_stats stats = *heap_get_stats();
    KTEST_ASSERT(stats.failures == failures);
    KTEST_ASSERT(stats.allocated_bytes == 0);
    KTEST_ASSERT(stats.free_bytes == HEAP_SIZE);
    KTEST_ASSERT(stats.free_blocks == 1);
#undef M2_HEAP_STRESS_BLOCKS
}

void m2_test_heap_exhaustion(void)
{
#define M2_HEAP_EXHAUST_BLOCKS 256u
    void *blocks[M2_HEAP_EXHAUST_BLOCKS];
    size_t count = 0;
    uint64_t failures = heap_get_stats()->failures;

    while (count < M2_HEAP_EXHAUST_BLOCKS) {
        void *block = heap_alloc(64u * 1024u);

        if (block == NULL) {
            break;
        }
        memset(block, (int)(count & 0xFFu), 64u * 1024u);
        blocks[count] = block;
        count++;
    }

    KTEST_ASSERT(count > 0);
    KTEST_ASSERT(count < M2_HEAP_EXHAUST_BLOCKS);
    KTEST_ASSERT(heap_get_stats()->failures == failures + 1);
    KTEST_ASSERT(strncmp(heap_last_error(), "heap exhausted", 14) == 0);

    for (size_t i = 0; i < count; i++) {
        heap_free(blocks[i]);
    }
    KTEST_ASSERT(heap_validate());

    struct heap_stats stats = *heap_get_stats();
    KTEST_ASSERT(stats.allocated_bytes == 0);
    KTEST_ASSERT(stats.free_bytes == HEAP_SIZE);

    void *small = heap_alloc(32);
    KTEST_ASSERT(small != NULL);
    heap_free(small);
    KTEST_ASSERT(heap_validate());
#undef M2_HEAP_EXHAUST_BLOCKS
}

void m2_test_slab_basic(void)
{
    struct heap_stats heap_before = *heap_get_stats();
    struct kmem_cache *cache = kmem_cache_create("m2.basic", 48, 16);

    KTEST_ASSERT(cache != NULL);
    KTEST_ASSERT(kmem_cache_validate(cache));
    const struct kmem_cache_stats *initial = kmem_cache_get_stats(cache);
    KTEST_ASSERT(initial->object_size == 48);
    KTEST_ASSERT(initial->object_alignment == 16);
    KTEST_ASSERT(initial->in_use == 0);

    void *first = kmem_cache_alloc(cache);
    void *second = kmem_cache_zalloc(cache);
    void *third = kmem_cache_alloc(cache);

    KTEST_ASSERT(first != NULL);
    KTEST_ASSERT(second != NULL);
    KTEST_ASSERT(third != NULL);
    KTEST_ASSERT(first != second && second != third && first != third);
    KTEST_ASSERT(((uintptr_t)first % 16u) == 0);
    KTEST_ASSERT(((uintptr_t)second % 16u) == 0);
    KTEST_ASSERT(((uintptr_t)third % 16u) == 0);

    for (size_t i = 0; i < 48; i++) {
        KTEST_ASSERT(((uint8_t *)second)[i] == 0);
    }
    m2_pattern_fill(first, 48, 0x11);
    m2_pattern_fill(third, 48, 0x22);
    KTEST_ASSERT(m2_pattern_check(first, 48, 0x11));
    KTEST_ASSERT(m2_pattern_check(third, 48, 0x22));
    KTEST_ASSERT(kmem_cache_validate(cache));

    const struct kmem_cache_stats *used = kmem_cache_get_stats(cache);
    KTEST_ASSERT(used->in_use == 3);
    KTEST_ASSERT(used->allocations == 3);
    KTEST_ASSERT(used->slab_count >= 1);
    KTEST_ASSERT(used->capacity >= 3);

    kmem_cache_free(cache, first);
    kmem_cache_free(cache, second);
    kmem_cache_free(cache, third);
    KTEST_ASSERT(kmem_cache_validate(cache));
    KTEST_ASSERT(kmem_cache_get_stats(cache)->in_use == 0);
    KTEST_ASSERT(kmem_cache_get_stats(cache)->frees == 3);

    kmem_cache_destroy(cache);
    KTEST_ASSERT(heap_validate());
    KTEST_ASSERT(heap_get_stats()->allocated_bytes ==
                 heap_before.allocated_bytes);
    KTEST_ASSERT(heap_get_stats()->free_bytes == heap_before.free_bytes);

    KTEST_ASSERT(kmem_cache_create(NULL, 32, 8) == NULL);
    KTEST_ASSERT(kmem_cache_create("", 32, 8) == NULL);
    KTEST_ASSERT(kmem_cache_create("m2.bad", 1, 8) == NULL);
    KTEST_ASSERT(kmem_cache_create("m2.bad", 4096, 8) == NULL);
    KTEST_ASSERT(kmem_cache_create("m2.bad", 32, 24) == NULL);
    KTEST_ASSERT(kmem_cache_create("m2.bad", 32, 4096) == NULL);
}

void m2_test_slab_grow(void)
{
#define M2_SLAB_OBJECTS 80u
    struct kmem_cache *cache = kmem_cache_create("m2.grow", 128, 64);
    void *objects[M2_SLAB_OBJECTS];

    KTEST_ASSERT(cache != NULL);
    KTEST_ASSERT(kmem_cache_validate(cache));

    for (size_t i = 0; i < M2_SLAB_OBJECTS; i++) {
        objects[i] = kmem_cache_alloc(cache);
        KTEST_ASSERT(objects[i] != NULL);
        KTEST_ASSERT(((uintptr_t)objects[i] % 64u) == 0);
        m2_pattern_fill(objects[i], 128, (uint8_t)i);
    }
    KTEST_ASSERT(kmem_cache_validate(cache));

    const struct kmem_cache_stats *grown = kmem_cache_get_stats(cache);
    KTEST_ASSERT(grown->in_use == M2_SLAB_OBJECTS);
    KTEST_ASSERT(grown->peak_in_use == M2_SLAB_OBJECTS);
    KTEST_ASSERT(grown->capacity >= M2_SLAB_OBJECTS);
    KTEST_ASSERT(grown->slab_count >= 3);

    for (size_t i = 0; i < M2_SLAB_OBJECTS; i++) {
        KTEST_ASSERT(m2_pattern_check(objects[i], 128, (uint8_t)i));
        kmem_cache_free(cache, objects[i]);
    }
    KTEST_ASSERT(kmem_cache_validate(cache));
    KTEST_ASSERT(kmem_cache_get_stats(cache)->in_use == 0);

    for (size_t i = 0; i < 10; i++) {
        objects[i] = kmem_cache_alloc(cache);
        KTEST_ASSERT(objects[i] != NULL);
    }
    KTEST_ASSERT(kmem_cache_validate(cache));
    KTEST_ASSERT(kmem_cache_get_stats(cache)->in_use == 10);
    for (size_t i = 0; i < 10; i++) {
        kmem_cache_free(cache, objects[i]);
    }
    KTEST_ASSERT(kmem_cache_validate(cache));

    kmem_cache_destroy(cache);
    KTEST_ASSERT(heap_validate());
    KTEST_ASSERT(heap_get_stats()->allocated_bytes == 0);
    KTEST_ASSERT(heap_get_stats()->free_bytes == HEAP_SIZE);
#undef M2_SLAB_OBJECTS
}
