#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/ata.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/paging.h>
#include <kernel/pmm.h>
#include <kernel/spinlock.h>
#include <kernel/string.h>
#include <kernel/swap.h>

#define SWAP_MAGIC "M6SWAP01"
#define SWAP_HEADER_SECTORS 8u
#define SWAP_SECTORS_PER_PAGE 8u
#define SWAP_MAX_SLOTS 65536u
#define SWAP_RAM_SLOTS 256u
#define SWAP_BITMAP_BYTES (SWAP_MAX_SLOTS / 8u)

struct swap_header {
    char magic[8];
    uint32_t version;
    uint32_t page_size;
    uint32_t slots;
    uint32_t reserved;
};

static struct swap_stats statistics;
static struct spinlock swap_lock = SPINLOCK_INITIALIZER;
static uint8_t swap_bitmap[SWAP_BITMAP_BYTES];
static uint8_t swap_ram[SWAP_RAM_SLOTS][KERNEL_PAGE_SIZE]
    KERNEL_ALIGNED(4096);
static uint32_t swap_slots;
static bool swap_initialized;
static bool swap_uses_ata;

static bool swap_bit_test(uint32_t slot)
{
    return (swap_bitmap[slot / 8u] & (uint8_t)(1u << (slot % 8u))) != 0;
}

static void swap_bit_set(uint32_t slot)
{
    swap_bitmap[slot / 8u] |= (uint8_t)(1u << (slot % 8u));
}

static void swap_bit_clear(uint32_t slot)
{
    swap_bitmap[slot / 8u] &= (uint8_t)~(1u << (slot % 8u));
}

static bool swap_format_ata(void)
{
    struct swap_header header;
    uint8_t sector[512];

    memset(&header, 0, sizeof(header));
    memcpy(header.magic, SWAP_MAGIC, sizeof(header.magic));
    header.version = 1;
    header.page_size = (uint32_t)KERNEL_PAGE_SIZE;
    header.slots = swap_slots;

    memset(sector, 0, sizeof(sector));
    memcpy(sector, &header, sizeof(header));
    if (!ata_write_sectors(0, 1, sector)) {
        return false;
    }
    return true;
}

bool swap_init(void)
{
    if (swap_initialized) {
        return swap_slots != 0;
    }
    swap_initialized = true;
    memset(&statistics, 0, sizeof(statistics));
    memset(swap_bitmap, 0, sizeof(swap_bitmap));
    memset(swap_ram, 0, sizeof(swap_ram));

    if (ata_init()) {
        uint64_t sectors = ata_sector_count();

        if (sectors > SWAP_HEADER_SECTORS) {
            uint64_t available = (sectors - SWAP_HEADER_SECTORS) /
                                 SWAP_SECTORS_PER_PAGE;

            if (available > SWAP_MAX_SLOTS) {
                available = SWAP_MAX_SLOTS;
            }
            swap_slots = (uint32_t)available;
            swap_uses_ata = true;
            if (!swap_format_ata()) {
                pr_warn("swap: ATA format failed; falling back to RAM swap");
                swap_uses_ata = false;
                swap_slots = 0;
            }
        }
    }

    if (swap_slots == 0) {
        swap_uses_ata = false;
        swap_slots = SWAP_RAM_SLOTS;
    }

    statistics.slots = swap_slots;
    statistics.device = swap_uses_ata;
    pr_info("swap: device=%s slots=%u page_size=%llu",
            swap_uses_ata ? "ata" : "ram",
            (unsigned int)swap_slots,
            (unsigned long long)KERNEL_PAGE_SIZE);
    return swap_slots != 0;
}

bool swap_available(void)
{
    return swap_slots != 0;
}

int swap_alloc_slot(void)
{
    uint64_t flags;
    int result = -1;

    flags = spinlock_lock_irqsave(&swap_lock);
    for (uint32_t slot = 0; slot < swap_slots; slot++) {
        if (!swap_bit_test(slot)) {
            swap_bit_set(slot);
            statistics.used_slots++;
            if (statistics.used_slots > statistics.high_water) {
                statistics.high_water = statistics.used_slots;
            }
            result = (int)slot;
            break;
        }
    }
    spinlock_unlock_irqrestore(&swap_lock, flags);
    return result;
}

void swap_free_slot(int slot)
{
    uint64_t flags;

    if (slot < 0 || (uint32_t)slot >= swap_slots) {
        return;
    }

    flags = spinlock_lock_irqsave(&swap_lock);
    if (swap_bit_test((uint32_t)slot)) {
        swap_bit_clear((uint32_t)slot);
        if (statistics.used_slots != 0) {
            statistics.used_slots--;
        }
    }
    spinlock_unlock_irqrestore(&swap_lock, flags);
}

bool swap_write_page(int slot, uint64_t physical)
{
    if (slot < 0 || (uint32_t)slot >= swap_slots || physical == 0) {
        return false;
    }

    void *data = paging_phys_to_virt(physical);
    bool ok;

    if (swap_uses_ata) {
        uint64_t lba = SWAP_HEADER_SECTORS +
                       (uint64_t)slot * SWAP_SECTORS_PER_PAGE;

        ok = ata_write_sectors(lba, SWAP_SECTORS_PER_PAGE, data);
    } else {
        memcpy(swap_ram[slot], data, KERNEL_PAGE_SIZE);
        ok = true;
    }

    if (ok) {
        statistics.outs++;
        statistics.writes += SWAP_SECTORS_PER_PAGE;
    } else {
        statistics.failures++;
    }
    return ok;
}

bool swap_read_page(int slot, uint64_t physical)
{
    if (slot < 0 || (uint32_t)slot >= swap_slots || physical == 0) {
        return false;
    }

    void *data = paging_phys_to_virt(physical);
    bool ok;

    if (swap_uses_ata) {
        uint64_t lba = SWAP_HEADER_SECTORS +
                       (uint64_t)slot * SWAP_SECTORS_PER_PAGE;

        ok = ata_read_sectors(lba, SWAP_SECTORS_PER_PAGE, data);
    } else {
        memcpy(data, swap_ram[slot], KERNEL_PAGE_SIZE);
        ok = true;
    }

    if (ok) {
        statistics.ins++;
        statistics.reads += SWAP_SECTORS_PER_PAGE;
    } else {
        statistics.failures++;
    }
    return ok;
}

uint64_t swap_slot_count(void)
{
    return swap_slots;
}

uint64_t swap_used_slots(void)
{
    return statistics.used_slots;
}

const struct swap_stats *swap_get_stats(void)
{
    return &statistics;
}

bool swap_self_test(void)
{
    uint64_t first = pmm_alloc_frame();
    uint64_t second = pmm_alloc_frame();
    int slot;
    bool ok = true;

    if (first == 0 || second == 0) {
        if (first != 0) {
            pmm_free_frame(first);
        }
        if (second != 0) {
            pmm_free_frame(second);
        }
        return false;
    }

    slot = swap_alloc_slot();
    if (slot < 0) {
        pmm_free_frame(first);
        pmm_free_frame(second);
        return false;
    }

    uint8_t *source = paging_phys_to_virt(first);
    for (uint32_t i = 0; i < KERNEL_PAGE_SIZE; i++) {
        source[i] = (uint8_t)(i * 37u + 11u);
    }
    memset(paging_phys_to_virt(second), 0, KERNEL_PAGE_SIZE);

    ok = swap_write_page(slot, first) && swap_read_page(slot, second) &&
         memcmp(paging_phys_to_virt(first), paging_phys_to_virt(second),
                KERNEL_PAGE_SIZE) == 0;

    swap_free_slot(slot);
    pmm_free_frame(first);
    pmm_free_frame(second);
    return ok;
}

void swap_report(void)
{
    pr_info("swap: slots=%llu used=%llu high=%llu outs=%llu ins=%llu reads=%llu writes=%llu failures=%llu",
            (unsigned long long)statistics.slots,
            (unsigned long long)statistics.used_slots,
            (unsigned long long)statistics.high_water,
            (unsigned long long)statistics.outs,
            (unsigned long long)statistics.ins,
            (unsigned long long)statistics.reads,
            (unsigned long long)statistics.writes,
            (unsigned long long)statistics.failures);
}
