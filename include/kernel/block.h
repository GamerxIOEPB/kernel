#ifndef KERNEL_BLOCK_H
#define KERNEL_BLOCK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BLOCK_DEVICE_MAX 8u
#define BLOCK_SECTOR_SIZE 512u
#define BLOCK_NAME_MAX 16u

struct block_device;

struct block_device_ops {
    bool (*read)(struct block_device *device, uint64_t lba, uint32_t count,
                 void *buffer);
    bool (*write)(struct block_device *device, uint64_t lba, uint32_t count,
                  const void *buffer);
};

struct block_device {
    bool used;
    char name[BLOCK_NAME_MAX];
    uint64_t sectors;
    uint32_t sector_size;
    bool readonly;
    const struct block_device_ops *ops;
    void *private_data;
};

void block_init(void);
void block_report(void);

struct block_device *block_register(const char *name, uint64_t sectors,
                                    const struct block_device_ops *ops,
                                    void *private_data, bool readonly);
void block_unregister(struct block_device *device);

uint32_t block_count(void);
struct block_device *block_get(uint32_t index);
struct block_device *block_find(const char *name);

bool block_read(struct block_device *device, uint64_t lba, uint32_t count,
                void *buffer);
bool block_write(struct block_device *device, uint64_t lba, uint32_t count,
                 const void *buffer);

#endif /* KERNEL_BLOCK_H */
