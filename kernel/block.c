#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/ata.h>
#include <kernel/block.h>
#include <kernel/log.h>
#include <kernel/string.h>

#define BLOCK_TEST_SECTORS 64u
#define BLOCK_TEST_BYTES (BLOCK_TEST_SECTORS * BLOCK_SECTOR_SIZE)
#define BLOCK_FS_SECTORS 2048u
#define BLOCK_FS_BYTES (BLOCK_FS_SECTORS * BLOCK_SECTOR_SIZE)

static struct block_device devices[BLOCK_DEVICE_MAX];
static uint8_t test_ram[BLOCK_TEST_BYTES] __attribute__((aligned(4096)));
static uint8_t test_ram_fs[BLOCK_FS_BYTES] __attribute__((aligned(4096)));
static bool block_initialized;

static bool block_ata_master_read(struct block_device *device, uint64_t lba,
                                  uint32_t count, void *buffer)
{
    (void)device;
    return ata_read_sectors(lba, count, buffer);
}

static bool block_ata_master_write(struct block_device *device, uint64_t lba,
                                   uint32_t count, const void *buffer)
{
    (void)device;
    return ata_write_sectors(lba, count, buffer);
}

static bool block_ata_slave_read(struct block_device *device, uint64_t lba,
                                 uint32_t count, void *buffer)
{
    (void)device;
    return ata_slave_read_sectors(lba, count, buffer);
}

static bool block_ata_slave_write(struct block_device *device, uint64_t lba,
                                  uint32_t count, const void *buffer)
{
    (void)device;
    return ata_slave_write_sectors(lba, count, buffer);
}

static const struct block_device_ops ata_master_ops = {
    .read = block_ata_master_read,
    .write = block_ata_master_write,
};

static const struct block_device_ops ata_slave_ops = {
    .read = block_ata_slave_read,
    .write = block_ata_slave_write,
};

static bool block_ram_read(struct block_device *device, uint64_t lba,
                           uint32_t count, void *buffer)
{
    (void)device;
    if (lba + count > BLOCK_TEST_SECTORS) {
        return false;
    }
    memcpy(buffer, &test_ram[lba * BLOCK_SECTOR_SIZE],
           (size_t)count * BLOCK_SECTOR_SIZE);
    return true;
}

static bool block_ram_write(struct block_device *device, uint64_t lba,
                            uint32_t count, const void *buffer)
{
    (void)device;
    if (lba + count > BLOCK_TEST_SECTORS) {
        return false;
    }
    memcpy(&test_ram[lba * BLOCK_SECTOR_SIZE], buffer,
           (size_t)count * BLOCK_SECTOR_SIZE);
    return true;
}

static const struct block_device_ops ram_ops = {
    .read = block_ram_read,
    .write = block_ram_write,
};

static bool block_ram_fs_read(struct block_device *device, uint64_t lba,
                              uint32_t count, void *buffer)
{
    (void)device;
    if (lba + count > BLOCK_FS_SECTORS) {
        return false;
    }
    memcpy(buffer, &test_ram_fs[lba * BLOCK_SECTOR_SIZE],
           (size_t)count * BLOCK_SECTOR_SIZE);
    return true;
}

static bool block_ram_fs_write(struct block_device *device, uint64_t lba,
                               uint32_t count, const void *buffer)
{
    (void)device;
    if (lba + count > BLOCK_FS_SECTORS) {
        return false;
    }
    memcpy(&test_ram_fs[lba * BLOCK_SECTOR_SIZE], buffer,
           (size_t)count * BLOCK_SECTOR_SIZE);
    return true;
}

static const struct block_device_ops ram_fs_ops = {
    .read = block_ram_fs_read,
    .write = block_ram_fs_write,
};

static struct block_device *block_alloc(const char *name, uint64_t sectors,
                                        const struct block_device_ops *ops,
                                        void *private_data, bool readonly)
{
    for (uint32_t i = 0; i < BLOCK_DEVICE_MAX; i++) {
        struct block_device *device = &devices[i];

        if (device->used) {
            continue;
        }
        memset(device, 0, sizeof(*device));
        device->used = true;
        strlcpy(device->name, name, sizeof(device->name));
        device->sectors = sectors;
        device->sector_size = BLOCK_SECTOR_SIZE;
        device->readonly = readonly;
        device->ops = ops;
        device->private_data = private_data;
        return device;
    }
    return NULL;
}

struct block_device *block_register(const char *name, uint64_t sectors,
                                    const struct block_device_ops *ops,
                                    void *private_data, bool readonly)
{
    if (!block_initialized) {
        block_init();
    }
    if (name == NULL || ops == NULL || sectors == 0) {
        return NULL;
    }
    return block_alloc(name, sectors, ops, private_data, readonly);
}

void block_unregister(struct block_device *device)
{
    if (device == NULL || device < &devices[0] ||
        device >= &devices[BLOCK_DEVICE_MAX] || !device->used) {
        return;
    }
    memset(device, 0, sizeof(*device));
}

void block_init(void)
{
    if (block_initialized) {
        return;
    }
    block_initialized = true;
    memset(devices, 0, sizeof(devices));
    memset(test_ram, 0, sizeof(test_ram));
    memset(test_ram_fs, 0, sizeof(test_ram_fs));

    (void)ata_init();

    if (ata_present()) {
        (void)block_alloc("ata0", ata_sector_count(), &ata_master_ops, NULL,
                          false);
    }
    if (ata_slave_present()) {
        (void)block_alloc("ata1", ata_slave_sector_count(), &ata_slave_ops,
                          NULL, false);
    }
    (void)block_alloc("ram0", BLOCK_TEST_SECTORS, &ram_ops, NULL, false);
    (void)block_alloc("ram1", BLOCK_FS_SECTORS, &ram_fs_ops, NULL, false);
}

uint32_t block_count(void)
{
    uint32_t count = 0;

    for (uint32_t i = 0; i < BLOCK_DEVICE_MAX; i++) {
        if (devices[i].used) {
            count++;
        }
    }
    return count;
}

struct block_device *block_get(uint32_t index)
{
    uint32_t seen = 0;

    for (uint32_t i = 0; i < BLOCK_DEVICE_MAX; i++) {
        if (!devices[i].used) {
            continue;
        }
        if (seen == index) {
            return &devices[i];
        }
        seen++;
    }
    return NULL;
}

struct block_device *block_find(const char *name)
{
    if (name == NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < BLOCK_DEVICE_MAX; i++) {
        if (devices[i].used && strcmp(devices[i].name, name) == 0) {
            return &devices[i];
        }
    }
    return NULL;
}

bool block_read(struct block_device *device, uint64_t lba, uint32_t count,
                void *buffer)
{
    if (device == NULL || !device->used || device->ops == NULL ||
        device->ops->read == NULL || count == 0 || buffer == NULL ||
        lba + count > device->sectors) {
        return false;
    }
    return device->ops->read(device, lba, count, buffer);
}

bool block_write(struct block_device *device, uint64_t lba, uint32_t count,
                 const void *buffer)
{
    if (device == NULL || !device->used || device->readonly ||
        device->ops == NULL || device->ops->write == NULL || count == 0 ||
        buffer == NULL || lba + count > device->sectors) {
        return false;
    }
    return device->ops->write(device, lba, count, buffer);
}

void block_report(void)
{
    pr_info("block: devices=%u", (unsigned int)block_count());
    for (uint32_t i = 0; i < block_count(); i++) {
        struct block_device *device = block_get(i);

        pr_info("block: [%u] name=\"%s\" sectors=%llu sector_size=%u readonly=%u",
                i, device->name, (unsigned long long)device->sectors,
                (unsigned int)device->sector_size,
                device->readonly ? 1u : 0u);
    }
}
