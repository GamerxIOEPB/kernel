#ifndef KERNEL_VIRTIO_BLK_H
#define KERNEL_VIRTIO_BLK_H

#include <stdbool.h>
#include <stdint.h>

#include <kernel/block.h>

bool virtio_blk_init(void);
uint32_t virtio_blk_count(void);
uint64_t virtio_blk_irq_count(void);

#endif /* KERNEL_VIRTIO_BLK_H */
