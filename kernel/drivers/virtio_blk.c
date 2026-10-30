#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/block.h>
#include <kernel/dma.h>
#include <kernel/exceptions.h>
#include <kernel/io.h>
#include <kernel/irq.h>
#include <kernel/log.h>
#include <kernel/pci.h>
#include <kernel/string.h>
#include <kernel/virtio.h>
#include <kernel/virtio_blk.h>

#define VIRTIO_BLK_MAX_DEVICES 2u
#define VIRTIO_BLK_HEADER_SIZE 16u
#define VIRTIO_BLK_MAX_SECTORS 64u
#define VIRTIO_BLK_DATA_SIZE (VIRTIO_BLK_MAX_SECTORS * BLOCK_SECTOR_SIZE)
#define VIRTIO_BLK_DMA_SIZE 36864u
#define VIRTIO_BLK_F_BLK_SIZE (1u << 6)
#define VIRTIO_BLK_T_IN 0u
#define VIRTIO_BLK_T_OUT 1u
#define VIRTIO_BLK_WAIT_LOOPS 50000000u

struct virtio_blk_header {
    uint32_t type;
    uint32_t reserved;
    uint64_t sector;
} __attribute__((packed));

struct virtio_blk_device {
    bool used;
    struct virtio_device vdev;
    struct virtio_queue queue;
    struct block_device *block;
    uint64_t capacity;
    uint32_t block_size;
    void *dma;
    uint64_t dma_physical;
    uint64_t irq_count;
};

static struct virtio_blk_device devices[VIRTIO_BLK_MAX_DEVICES];
static bool initialized;

static void virtio_blk_irq(uint64_t vector, struct exception_frame *frame)
{
    (void)frame;

    for (uint32_t i = 0; i < VIRTIO_BLK_MAX_DEVICES; i++) {
        struct virtio_blk_device *device = &devices[i];

        if (!device->used || device->vdev.irq_vector != vector) {
            continue;
        }
        (void)virtio_legacy_read_isr(&device->vdev);
        device->irq_count++;
    }
}

static bool virtio_blk_io(struct virtio_blk_device *device, uint64_t lba,
                          uint32_t count, void *buffer, bool write)
{
    struct virtio_blk_header *header;
    uint8_t *data;
    uint8_t *status;
    uint16_t first;
    uint16_t second;
    uint16_t third;
    uint32_t used_id = 0;
    uint32_t used_length = 0;
    bool completed = false;

    if (device == NULL || buffer == NULL || count == 0 ||
        count > VIRTIO_BLK_MAX_SECTORS || lba > device->capacity ||
        count > device->capacity - lba) {
        return false;
    }

    header = (struct virtio_blk_header *)device->dma;
    data = (uint8_t *)device->dma + VIRTIO_BLK_HEADER_SIZE;
    status = data + VIRTIO_BLK_DATA_SIZE;
    header->type = write ? VIRTIO_BLK_T_OUT : VIRTIO_BLK_T_IN;
    header->reserved = 0;
    header->sector = lba;
    *status = 0xFFu;
    if (write) {
        memcpy(data, buffer, (size_t)count * BLOCK_SECTOR_SIZE);
    }

    first = virtio_queue_alloc_desc(&device->queue);
    second = virtio_queue_alloc_desc(&device->queue);
    third = virtio_queue_alloc_desc(&device->queue);
    if (first == 0xFFFFu || second == 0xFFFFu || third == 0xFFFFu) {
        if (first != 0xFFFFu) {
            virtio_queue_free_chain(&device->queue, first);
        }
        if (second != 0xFFFFu) {
            virtio_queue_free_chain(&device->queue, second);
        }
        if (third != 0xFFFFu) {
            virtio_queue_free_chain(&device->queue, third);
        }
        return false;
    }

    device->queue.descriptors[first].address = device->dma_physical;
    device->queue.descriptors[first].length = VIRTIO_BLK_HEADER_SIZE;
    device->queue.descriptors[first].flags = VIRTQ_DESC_F_NEXT;
    device->queue.descriptors[first].next = second;

    device->queue.descriptors[second].address =
        device->dma_physical + VIRTIO_BLK_HEADER_SIZE;
    device->queue.descriptors[second].length =
        count * BLOCK_SECTOR_SIZE;
    device->queue.descriptors[second].flags =
        VIRTQ_DESC_F_NEXT | (write ? 0u : VIRTQ_DESC_F_WRITE);
    device->queue.descriptors[second].next = third;

    device->queue.descriptors[third].address =
        device->dma_physical + VIRTIO_BLK_HEADER_SIZE + VIRTIO_BLK_DATA_SIZE;
    device->queue.descriptors[third].length = 1;
    device->queue.descriptors[third].flags = VIRTQ_DESC_F_WRITE;
    device->queue.descriptors[third].next = 0xFFFFu;

    if (!virtio_queue_submit(&device->vdev, &device->queue, first)) {
        virtio_queue_free_chain(&device->queue, first);
        return false;
    }

    for (uint32_t i = 0; i < VIRTIO_BLK_WAIT_LOOPS; i++) {
        if (virtio_queue_pop_used(&device->queue, &used_id,
                                  &used_length)) {
            completed = true;
            break;
        }
        cpu_relax();
    }
    (void)used_id;
    (void)used_length;
    virtio_queue_free_chain(&device->queue, first);
    if (!completed || *status != 0) {
        return false;
    }
    if (!write) {
        memcpy(buffer, data, (size_t)count * BLOCK_SECTOR_SIZE);
    }
    return true;
}

static bool virtio_blk_read(struct block_device *block, uint64_t lba,
                            uint32_t count, void *buffer)
{
    struct virtio_blk_device *device = block->private_data;

    return virtio_blk_io(device, lba, count, buffer, false);
}

static bool virtio_blk_write(struct block_device *block, uint64_t lba,
                             uint32_t count, const void *buffer)
{
    struct virtio_blk_device *device = block->private_data;

    return virtio_blk_io(device, lba, count, (void *)buffer, true);
}

static const struct block_device_ops virtio_blk_ops = {
    .read = virtio_blk_read,
    .write = virtio_blk_write,
};

static bool virtio_blk_match(const struct pci_device *pci)
{
    if (pci == NULL || pci->vendor_id != 0x1AF4u) {
        return false;
    }
    return pci->device_id == 0x1001u || pci->device_id == 0x1042u;
}

static void virtio_blk_release(struct virtio_blk_device *device)
{
    uint8_t vector;

    if (device == NULL) {
        return;
    }
    if (device->block != NULL) {
        block_unregister(device->block);
        device->block = NULL;
    }
    virtio_legacy_reset(&device->vdev);
    vector = device->vdev.irq_vector;
    if (vector != 0) {
        (void)irq_unregister(vector, virtio_blk_irq);
    }
    virtio_legacy_disable_msi(&device->vdev);
    virtio_legacy_teardown_queue(&device->queue);
    if (device->dma != NULL) {
        (void)dma_free_coherent(device->dma, VIRTIO_BLK_DMA_SIZE);
        device->dma = NULL;
    }
    memset(device, 0, sizeof(*device));
}

static bool virtio_blk_probe(struct pci_device *pci)
{
    struct virtio_blk_device *device = NULL;
    const char *name;
    uint32_t index;

    for (index = 0; index < VIRTIO_BLK_MAX_DEVICES; index++) {
        if (!devices[index].used) {
            device = &devices[index];
            break;
        }
    }
    if (device == NULL) {
        return false;
    }
    memset(device, 0, sizeof(*device));
    device->used = true;

    if (!virtio_legacy_init(&device->vdev, pci, VIRTIO_BLK_F_BLK_SIZE)) {
        goto fail;
    }
    device->capacity = virtio_legacy_read64(&device->vdev, 0);
    device->block_size = BLOCK_SECTOR_SIZE;
    if ((device->vdev.features & VIRTIO_BLK_F_BLK_SIZE) != 0) {
        uint32_t block_size = virtio_legacy_read32(&device->vdev, 20);

        if (block_size != 0) {
            device->block_size = block_size;
        }
    }
    if (device->capacity == 0) {
        goto fail;
    }
    if (!virtio_legacy_setup_queue(&device->vdev, &device->queue, 0)) {
        goto fail;
    }
    device->dma = dma_alloc_coherent(VIRTIO_BLK_DMA_SIZE,
                                     &device->dma_physical);
    if (device->dma == NULL) {
        goto fail;
    }
    if (!virtio_legacy_enable_msi(&device->vdev, virtio_blk_irq)) {
        goto fail;
    }
    virtio_legacy_ready(&device->vdev);

    name = index == 0 ? "vda" : "vdb";
    device->block = block_register(name, device->capacity, &virtio_blk_ops,
                                   device, false);
    if (device->block == NULL) {
        goto fail;
    }
    pci->driver_data = device;
    pr_info("virtio-blk: %s io=0x%x capacity=%llu block_size=%u irq=%u",
            name, device->vdev.io_base,
            (unsigned long long)device->capacity, device->block_size,
            device->vdev.irq_vector);
    return true;

fail:
    virtio_blk_release(device);
    return false;
}

static void virtio_blk_remove(struct pci_device *pci)
{
    struct virtio_blk_device *device;

    if (pci == NULL) {
        return;
    }
    device = pci->driver_data;
    if (device != NULL) {
        virtio_blk_release(device);
    }
    pci->driver_data = NULL;
}

static const struct pci_driver virtio_blk_driver = {
    .name = "virtio-blk",
    .match = virtio_blk_match,
    .probe = virtio_blk_probe,
    .remove = virtio_blk_remove,
};

bool virtio_blk_init(void)
{
    if (initialized) {
        return true;
    }
    initialized = pci_register_driver(&virtio_blk_driver);
    return initialized;
}

uint32_t virtio_blk_count(void)
{
    uint32_t count = 0;

    for (uint32_t i = 0; i < VIRTIO_BLK_MAX_DEVICES; i++) {
        if (devices[i].used) {
            count++;
        }
    }
    return count;
}

uint64_t virtio_blk_irq_count(void)
{
    uint64_t count = 0;

    for (uint32_t i = 0; i < VIRTIO_BLK_MAX_DEVICES; i++) {
        if (devices[i].used) {
            count += devices[i].irq_count;
        }
    }
    return count;
}
