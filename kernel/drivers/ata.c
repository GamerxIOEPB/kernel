#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/ata.h>
#include <kernel/io.h>
#include <kernel/log.h>
#include <kernel/spinlock.h>

#define ATA_PRIMARY_DATA       0x1F0u
#define ATA_PRIMARY_ERROR      0x1F1u
#define ATA_PRIMARY_FEATURES   0x1F1u
#define ATA_PRIMARY_SECTOR     0x1F2u
#define ATA_PRIMARY_LBA0       0x1F3u
#define ATA_PRIMARY_LBA1       0x1F4u
#define ATA_PRIMARY_LBA2       0x1F5u
#define ATA_PRIMARY_DRIVE      0x1F6u
#define ATA_PRIMARY_STATUS     0x1F7u
#define ATA_PRIMARY_COMMAND    0x1F7u
#define ATA_PRIMARY_CONTROL    0x3F6u

#define ATA_STATUS_ERR  0x01u
#define ATA_STATUS_DRQ  0x08u
#define ATA_STATUS_DF   0x20u
#define ATA_STATUS_DRDY 0x40u
#define ATA_STATUS_BSY  0x80u

#define ATA_CMD_READ_SECTORS  0x20u
#define ATA_CMD_WRITE_SECTORS 0x30u
#define ATA_CMD_IDENTIFY      0xECu
#define ATA_TIMEOUT_LOOPS     2000000u

static struct spinlock ata_lock = SPINLOCK_INITIALIZER;
static bool ata_initialized;
static bool ata_device_present;
static uint64_t ata_sectors;

static void ata_delay_400ns(void)
{
    (void)inb(ATA_PRIMARY_STATUS);
    (void)inb(ATA_PRIMARY_STATUS);
    (void)inb(ATA_PRIMARY_STATUS);
    (void)inb(ATA_PRIMARY_STATUS);
}

static bool ata_wait_not_busy(void)
{
    for (uint32_t i = 0; i < ATA_TIMEOUT_LOOPS; i++) {
        uint8_t status = inb(ATA_PRIMARY_STATUS);

        if ((status & ATA_STATUS_BSY) == 0) {
            return true;
        }
        cpu_relax();
    }
    return false;
}

static bool ata_wait_drq(void)
{
    for (uint32_t i = 0; i < ATA_TIMEOUT_LOOPS; i++) {
        uint8_t status = inb(ATA_PRIMARY_STATUS);

        if ((status & ATA_STATUS_BSY) == 0) {
            if ((status & (ATA_STATUS_ERR | ATA_STATUS_DF)) != 0) {
                return false;
            }
            if ((status & ATA_STATUS_DRQ) != 0) {
                return true;
            }
        }
        cpu_relax();
    }
    return false;
}

static void ata_insw(uint16_t port, void *buffer, uint32_t words)
{
    uint16_t *destination = buffer;

    __asm__ volatile("rep insw"
                     : "+D"(destination), "+c"(words)
                     : "d"(port)
                     : "memory");
}

static void ata_outsw(uint16_t port, const void *buffer, uint32_t words)
{
    const uint16_t *source = buffer;

    __asm__ volatile("rep outsw"
                     : "+S"(source), "+c"(words)
                     : "d"(port));
}

static void ata_select(uint64_t lba, uint32_t count)
{
    outb(ATA_PRIMARY_DRIVE,
         (uint8_t)(0xE0u | ((lba >> 24) & 0x0Fu)));
    ata_delay_400ns();
    outb(ATA_PRIMARY_SECTOR, (uint8_t)(count & 0xFFu));
    outb(ATA_PRIMARY_LBA0, (uint8_t)(lba & 0xFFu));
    outb(ATA_PRIMARY_LBA1, (uint8_t)((lba >> 8) & 0xFFu));
    outb(ATA_PRIMARY_LBA2, (uint8_t)((lba >> 16) & 0xFFu));
}

static bool ata_identify(void)
{
    uint16_t identify[256];

    outb(ATA_PRIMARY_CONTROL, 0x00);
    outb(ATA_PRIMARY_DRIVE, 0xA0u);
    ata_delay_400ns();
    outb(ATA_PRIMARY_SECTOR, 0);
    outb(ATA_PRIMARY_LBA0, 0);
    outb(ATA_PRIMARY_LBA1, 0);
    outb(ATA_PRIMARY_LBA2, 0);
    outb(ATA_PRIMARY_COMMAND, ATA_CMD_IDENTIFY);
    ata_delay_400ns();

    uint8_t status = inb(ATA_PRIMARY_STATUS);
    if (status == 0) {
        return false;
    }
    if (!ata_wait_not_busy()) {
        return false;
    }
    if (inb(ATA_PRIMARY_LBA1) != 0 || inb(ATA_PRIMARY_LBA2) != 0) {
        return false;
    }
    if (!ata_wait_drq()) {
        return false;
    }

    ata_insw(ATA_PRIMARY_DATA, identify, 256);
    uint32_t capabilities = identify[49];
    if ((capabilities & (1u << 9)) == 0) {
        return false;
    }

    uint32_t sectors = ((uint32_t)identify[61] << 16) | identify[60];
    if (sectors == 0) {
        return false;
    }
    ata_sectors = sectors;
    return true;
}

bool ata_init(void)
{
    if (ata_initialized) {
        return ata_device_present;
    }
    ata_initialized = true;

    uint64_t flags = spinlock_lock_irqsave(&ata_lock);
    ata_device_present = ata_identify();
    spinlock_unlock_irqrestore(&ata_lock, flags);

    if (ata_device_present) {
        pr_info("ata: primary master sectors=%llu (%llu MiB)",
                (unsigned long long)ata_sectors,
                (unsigned long long)(ata_sectors / 2048u));
    } else {
        pr_warn("ata: no primary master disk detected");
    }
    return ata_device_present;
}

bool ata_present(void)
{
    return ata_device_present;
}

uint64_t ata_sector_count(void)
{
    return ata_sectors;
}

bool ata_read_sectors(uint64_t lba, uint32_t count, void *buffer)
{
    uint8_t *destination = buffer;
    bool ok = true;

    if (!ata_device_present || count == 0 || buffer == NULL ||
        lba + count > ata_sectors) {
        return false;
    }

    uint64_t flags = spinlock_lock_irqsave(&ata_lock);
    while (count > 0 && ok) {
        uint32_t chunk = count > 255u ? 255u : count;

        if (!ata_wait_not_busy()) {
            ok = false;
            break;
        }
        ata_select(lba, chunk);
        outb(ATA_PRIMARY_COMMAND, ATA_CMD_READ_SECTORS);

        for (uint32_t sector = 0; sector < chunk; sector++) {
            if (!ata_wait_drq()) {
                ok = false;
                break;
            }
            ata_insw(ATA_PRIMARY_DATA, destination, 256);
            destination += 512;
        }
        lba += chunk;
        count -= chunk;
    }
    spinlock_unlock_irqrestore(&ata_lock, flags);
    return ok;
}

bool ata_write_sectors(uint64_t lba, uint32_t count, const void *buffer)
{
    const uint8_t *source = buffer;
    bool ok = true;

    if (!ata_device_present || count == 0 || buffer == NULL ||
        lba + count > ata_sectors) {
        return false;
    }

    uint64_t flags = spinlock_lock_irqsave(&ata_lock);
    while (count > 0 && ok) {
        uint32_t chunk = count > 255u ? 255u : count;

        if (!ata_wait_not_busy()) {
            ok = false;
            break;
        }
        ata_select(lba, chunk);
        outb(ATA_PRIMARY_COMMAND, ATA_CMD_WRITE_SECTORS);

        for (uint32_t sector = 0; sector < chunk; sector++) {
            if (!ata_wait_drq()) {
                ok = false;
                break;
            }
            ata_outsw(ATA_PRIMARY_DATA, source, 256);
            source += 512;
            if (!ata_wait_not_busy()) {
                ok = false;
                break;
            }
        }
        lba += chunk;
        count -= chunk;
    }
    spinlock_unlock_irqrestore(&ata_lock, flags);
    return ok;
}

void ata_report(void)
{
    pr_info("ata: present=%u sectors=%llu", ata_device_present ? 1u : 0u,
            (unsigned long long)ata_sectors);
}
