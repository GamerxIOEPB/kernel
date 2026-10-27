#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <limine.h>

#include <kernel/boot.h>
#include <kernel/compiler.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/panic.h>
#include <kernel/pmm.h>
#include <kernel/string.h>

#define PMM_MAX_FRAMES (PMM_MAX_PHYSICAL / KERNEL_PAGE_SIZE)
#define PMM_BITMAP_BYTES (PMM_MAX_FRAMES / 8u)
#define PMM_DEFERRED_MAX 64u
#define PMM_FRAME_INDEX(address) ((address) / KERNEL_PAGE_SIZE)

extern char __kernel_start[];
extern char __kernel_end[];

static uint8_t used_bitmap[PMM_BITMAP_BYTES];
static uint8_t allocated_bitmap[PMM_BITMAP_BYTES];
static struct pmm_range deferred_ranges[PMM_DEFERRED_MAX];
static size_t deferred_count;
static struct pmm_stats stats;
static uint64_t hhdm_offset;
static uint64_t next_frame_hint;
static uint64_t kernel_physical_start;
static uint64_t kernel_physical_end;

static bool frame_is_used(uint64_t frame)
{
    return (used_bitmap[frame / 8u] & (uint8_t)(1u << (frame % 8u))) != 0;
}

static bool frame_is_allocated(uint64_t frame)
{
    return (allocated_bitmap[frame / 8u] & (uint8_t)(1u << (frame % 8u))) != 0;
}

static void frame_set_used(uint64_t frame)
{
    used_bitmap[frame / 8u] |= (uint8_t)(1u << (frame % 8u));
}

static void frame_clear_used(uint64_t frame)
{
    used_bitmap[frame / 8u] &= (uint8_t)~(1u << (frame % 8u));
}

static void frame_set_allocated(uint64_t frame)
{
    allocated_bitmap[frame / 8u] |= (uint8_t)(1u << (frame % 8u));
}

static void frame_clear_allocated(uint64_t frame)
{
    allocated_bitmap[frame / 8u] &= (uint8_t)~(1u << (frame % 8u));
}

static void *frame_virtual(uint64_t physical)
{
    return (void *)(uintptr_t)(hhdm_offset + physical);
}

static void pmm_fail(const char *reason, uint64_t first, uint64_t second)
{
    kpanic("PMM %s: first=0x%llx second=0x%llx", reason,
           (unsigned long long)first, (unsigned long long)second);
}

static bool frame_is_kernel(uint64_t frame)
{
    uint64_t address = frame * KERNEL_PAGE_SIZE;

    return address >= kernel_physical_start && address < kernel_physical_end;
}

static uint64_t clamp_range_end(uint64_t base, uint64_t length,
                                uint64_t *clamped_base)
{
    uint64_t end;

    if (base > UINT64_MAX - length) {
        pmm_fail("memory-map range overflows", base, length);
    }

    end = base + length;
    if (*clamped_base > PMM_MAX_PHYSICAL) {
        *clamped_base = PMM_MAX_PHYSICAL;
    }
    if (end > PMM_MAX_PHYSICAL) {
        end = PMM_MAX_PHYSICAL;
    }

    return end;
}

void pmm_reserve_range(uint64_t base, uint64_t length)
{
    uint64_t start;
    uint64_t end;

    if (length == 0) {
        return;
    }

    if (base > UINT64_MAX - length) {
        pmm_fail("reservation overflows", base, length);
    }

    start = mm_align_down(base, KERNEL_PAGE_SIZE);
    end = mm_align_up(base + length, KERNEL_PAGE_SIZE);
    if (end < start || end > stats.total_frames * KERNEL_PAGE_SIZE) {
        pmm_fail("reservation is outside managed memory", base, length);
    }

    for (uint64_t frame = PMM_FRAME_INDEX(start);
         frame < PMM_FRAME_INDEX(end); frame++) {
        if (frame_is_allocated(frame)) {
            pmm_fail("reservation overlaps a live allocation",
                     frame * KERNEL_PAGE_SIZE, length);
        }
        if (!frame_is_used(frame)) {
            frame_set_used(frame);
            if (stats.free_frames == 0) {
                pmm_fail("free-frame accounting underflow", frame, 0);
            }
            stats.free_frames--;
        }
    }
}

void pmm_init(void)
{
    const struct limine_memmap_response *memmap = boot_memmap();
    uint64_t max_physical = 0;

    if (memmap == NULL || memmap->entry_count == 0 || memmap->entries == NULL) {
        kpanic("PMM requires a non-empty Limine memory map");
    }

    hhdm_offset = boot_hhdm_offset();
    if (hhdm_offset == 0 || (hhdm_offset & (KERNEL_PAGE_SIZE - 1u)) != 0) {
        kpanic("PMM requires an aligned HHDM offset");
    }

    memset(&stats, 0, sizeof(stats));
    memset(&deferred_ranges, 0, sizeof(deferred_ranges));
    memset(used_bitmap, 0xFF, sizeof(used_bitmap));
    memset(allocated_bitmap, 0, sizeof(allocated_bitmap));
    deferred_count = 0;
    next_frame_hint = 0;
    kernel_physical_start = 0;
    kernel_physical_end = 0;

    for (uint64_t i = 0; i < memmap->entry_count; i++) {
        const struct limine_memmap_entry *entry = memmap->entries[i];
        uint64_t end;

        if (entry == NULL) {
            pmm_fail("NULL memory-map entry", i, 0);
        }
        if (entry->base > UINT64_MAX - entry->length) {
            pmm_fail("memory-map entry overflows", entry->base, entry->length);
        }

        end = entry->base + entry->length;
        if (end > max_physical) {
            max_physical = end;
        }
    }

    if (max_physical == 0) {
        kpanic("PMM found no physical memory");
    }
    if (max_physical > PMM_MAX_PHYSICAL) {
        pr_warn("pmm: physical memory above 4 GiB is outside the M2 allocator");
        max_physical = PMM_MAX_PHYSICAL;
    }

    stats.max_physical = max_physical;
    stats.total_frames = mm_align_up(max_physical, KERNEL_PAGE_SIZE) /
                         KERNEL_PAGE_SIZE;

    for (uint64_t i = 0; i < memmap->entry_count; i++) {
        const struct limine_memmap_entry *entry = memmap->entries[i];
        uint64_t start = entry->base;
        uint64_t end = clamp_range_end(entry->base, entry->length, &start);
        uint64_t aligned_start;
        uint64_t aligned_end;

        if (entry->type != LIMINE_MEMMAP_USABLE &&
            entry->type != LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE) {
            continue;
        }

        aligned_start = mm_align_up(start, KERNEL_PAGE_SIZE);
        aligned_end = mm_align_down(end, KERNEL_PAGE_SIZE);
        if (aligned_end <= aligned_start) {
            continue;
        }

        if (entry->type == LIMINE_MEMMAP_USABLE) {
            for (uint64_t frame = PMM_FRAME_INDEX(aligned_start);
                 frame < PMM_FRAME_INDEX(aligned_end); frame++) {
                if (!frame_is_used(frame)) {
                    pmm_fail("overlapping usable memory ranges",
                             frame * KERNEL_PAGE_SIZE, entry->length);
                }
                frame_clear_used(frame);
                stats.free_frames++;
                stats.usable_frames++;
            }
        } else {
            if (deferred_count == PMM_DEFERRED_MAX) {
                kpanic("PMM has more than %u bootloader-reclaimable ranges",
                       PMM_DEFERRED_MAX);
            }
            deferred_ranges[deferred_count].base = aligned_start;
            deferred_ranges[deferred_count].length = aligned_end - aligned_start;
            deferred_count++;
            stats.deferred_frames +=
                (aligned_end - aligned_start) / KERNEL_PAGE_SIZE;
            stats.usable_frames +=
                (aligned_end - aligned_start) / KERNEL_PAGE_SIZE;
        }
    }

    if (stats.free_frames == 0) {
        kpanic("PMM found no allocatable frames");
    }

    /*
     * Physical address zero is reserved even when firmware reports it usable:
     * the allocator uses zero as its failure value, and a valid null mapping is
     * never wanted in a kernel.
     */
    pmm_reserve_range(0, KERNEL_PAGE_SIZE);

    /*
     * Reserve every non-usable map entry explicitly. The bitmap starts fully
     * used, so this is normally a no-op, but it keeps ACPI, framebuffer, bad
     * memory, and executable/module ranges reserved if the map scan changes.
     */
    for (uint64_t i = 0; i < memmap->entry_count; i++) {
        const struct limine_memmap_entry *entry = memmap->entries[i];
        uint64_t start = entry->base;
        uint64_t end;

        if (entry->type == LIMINE_MEMMAP_USABLE ||
            entry->type == LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE) {
            continue;
        }

        end = clamp_range_end(entry->base, entry->length, &start);
        if (start >= end || start >= stats.total_frames * KERNEL_PAGE_SIZE) {
            continue;
        }
        pmm_reserve_range(start, end - start);
    }

    kernel_physical_start = mm_align_down(boot_kernel_physical_base(),
                                          KERNEL_PAGE_SIZE);
    kernel_physical_end = mm_align_up(kernel_physical_start +
                                      (uint64_t)(__kernel_end - __kernel_start),
                                      KERNEL_PAGE_SIZE);
    pmm_reserve_range(kernel_physical_start,
                      kernel_physical_end - kernel_physical_start);
}

uint64_t pmm_alloc_frames(size_t count)
{
    if (count == 0 || count > PMM_MAX_FRAMES || count > stats.free_frames) {
        pr_warn("pmm: allocation of %llu frames rejected (free=%llu)",
                (unsigned long long)count,
                (unsigned long long)stats.free_frames);
        return 0;
    }

    for (uint64_t start = 0; start + count <= stats.total_frames; start++) {
        bool available = true;

        for (size_t offset = 0; offset < count; offset++) {
            if (frame_is_used(start + offset)) {
                available = false;
                break;
            }
        }
        if (!available) {
            continue;
        }

        for (size_t offset = 0; offset < count; offset++) {
            frame_set_used(start + offset);
            frame_set_allocated(start + offset);
        }
        stats.free_frames -= count;
        stats.allocated_frames += count;
        next_frame_hint = start + count;

        uint64_t base = start * KERNEL_PAGE_SIZE;
        memset(frame_virtual(base), 0, count * KERNEL_PAGE_SIZE);
        return base;
    }

    next_frame_hint = 0;
    pr_warn("pmm: no contiguous run of %llu frames (free=%llu)",
            (unsigned long long)count, (unsigned long long)stats.free_frames);
    return 0;
}

uint64_t pmm_alloc_frame(void)
{
    return pmm_alloc_frames(1);
}

void pmm_free_frames(uint64_t address, size_t count)
{
    if (count == 0) {
        return;
    }
    if (count > UINT64_MAX / KERNEL_PAGE_SIZE ||
        address > UINT64_MAX - count * KERNEL_PAGE_SIZE ||
        (address & (KERNEL_PAGE_SIZE - 1u)) != 0) {
        pmm_fail("invalid frame free", address, count);
    }

    uint64_t first = PMM_FRAME_INDEX(address);
    if (first + count > stats.total_frames) {
        pmm_fail("frame free outside managed memory", address, count);
    }

    for (size_t offset = 0; offset < count; offset++) {
        uint64_t frame = first + offset;

        if (!frame_is_used(frame) || !frame_is_allocated(frame)) {
            pmm_fail("double free or non-allocated frame",
                     frame * KERNEL_PAGE_SIZE, count);
        }
    }

    for (size_t offset = 0; offset < count; offset++) {
        uint64_t frame = first + offset;

        frame_clear_used(frame);
        frame_clear_allocated(frame);
        stats.allocated_frames--;
        stats.free_frames++;
    }

    if (first < next_frame_hint) {
        next_frame_hint = first;
    }
}

void pmm_free_frame(uint64_t address)
{
    pmm_free_frames(address, 1);
}

size_t pmm_reclaim_bootloader(void)
{
    size_t reclaimed = 0;

    for (size_t i = 0; i < deferred_count; i++) {
        uint64_t base = deferred_ranges[i].base;
        uint64_t end = base + deferred_ranges[i].length;

        for (uint64_t frame = PMM_FRAME_INDEX(base);
             frame < PMM_FRAME_INDEX(end); frame++) {
            if (!frame_is_used(frame) || frame_is_allocated(frame)) {
                pmm_fail("bootloader-reclaimable frame changed state",
                         frame * KERNEL_PAGE_SIZE, 0);
            }
            if (stats.deferred_frames == 0) {
                pmm_fail("deferred-frame accounting underflow", frame, 0);
            }
            stats.deferred_frames--;

            if (frame_is_kernel(frame)) {
                continue;
            }

            frame_clear_used(frame);
            stats.free_frames++;
            if (stats.first_reclaimed_frame == 0) {
                stats.first_reclaimed_frame = frame * KERNEL_PAGE_SIZE;
            }
            reclaimed++;
        }
    }

    if (stats.deferred_frames != 0) {
        pmm_fail("deferred-frame accounting did not drain",
                 stats.deferred_frames, 0);
    }

    stats.reclaimed_frames += reclaimed;
    deferred_count = 0;
    if (next_frame_hint >= stats.total_frames) {
        next_frame_hint = 0;
    }
    return reclaimed;
}

const struct pmm_stats *pmm_get_stats(void)
{
    uint64_t accounted = stats.free_frames + stats.allocated_frames +
                         stats.deferred_frames;

    stats.reserved_frames = stats.total_frames > accounted
                                ? stats.total_frames - accounted
                                : 0;
    return &stats;
}

uint64_t pmm_max_physical(void)
{
    return stats.max_physical;
}

bool pmm_frame_is_free(uint64_t address)
{
    if ((address & (KERNEL_PAGE_SIZE - 1u)) != 0 ||
        address >= stats.total_frames * KERNEL_PAGE_SIZE) {
        return false;
    }

    uint64_t frame = PMM_FRAME_INDEX(address);
    return !frame_is_used(frame) && !frame_is_allocated(frame);
}

void pmm_report(void)
{
    const struct pmm_stats *snapshot = pmm_get_stats();

    pr_info("pmm: total=%llu frames free=%llu allocated=%llu reserved=%llu deferred=%llu",
            (unsigned long long)snapshot->total_frames,
            (unsigned long long)snapshot->free_frames,
            (unsigned long long)snapshot->allocated_frames,
            (unsigned long long)snapshot->reserved_frames,
            (unsigned long long)snapshot->deferred_frames);
    pr_info("pmm: usable=%llu frames max_physical=%llu MiB reclaimed=%llu frames first=0x%llx",
            (unsigned long long)snapshot->usable_frames,
            (unsigned long long)(snapshot->max_physical / (1024u * 1024u)),
            (unsigned long long)snapshot->reclaimed_frames,
            (unsigned long long)snapshot->first_reclaimed_frame);
}
