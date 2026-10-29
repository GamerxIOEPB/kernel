#ifndef KERNEL_VIRTIO_H
#define KERNEL_VIRTIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/irq.h>
#include <kernel/pci.h>

#define VIRTIO_MAX_QUEUES 4u
#define VIRTIO_MAX_QUEUE_SIZE 256u
#define VIRTIO_QUEUE_MEMORY_SIZE 16384u

#define VIRTIO_STATUS_ACKNOWLEDGE 0x01u
#define VIRTIO_STATUS_DRIVER      0x02u
#define VIRTIO_STATUS_DRIVER_OK   0x04u
#define VIRTIO_STATUS_FEATURES_OK 0x08u
#define VIRTIO_STATUS_FAILED      0x80u

#define VIRTIO_MSI_NO_VECTOR 0xFFFFu
#define VIRTIO_F_VERSION_1   32u

#define VIRTQ_DESC_F_NEXT  0x1u
#define VIRTQ_DESC_F_WRITE 0x2u

struct virtio_desc {
    uint64_t address;
    uint32_t length;
    uint16_t flags;
    uint16_t next;
} __attribute__((packed));

struct virtio_avail {
    uint16_t flags;
    uint16_t index;
    uint16_t ring[VIRTIO_MAX_QUEUE_SIZE];
    uint16_t used_event;
} __attribute__((packed));

struct virtio_used_element {
    uint32_t id;
    uint32_t length;
} __attribute__((packed));

struct virtio_used {
    uint16_t flags;
    uint16_t index;
    struct virtio_used_element ring[VIRTIO_MAX_QUEUE_SIZE];
    uint16_t avail_event;
} __attribute__((packed));

struct virtio_queue {
    bool active;
    uint16_t index;
    uint16_t size;
    uint16_t last_used;
    uint16_t free_head;
    uint16_t free_count;
    uint16_t notify_offset;
    void *memory;
    uint64_t memory_physical;
    struct virtio_desc *descriptors;
    struct virtio_avail *available;
    struct virtio_used *used;
};

struct virtio_device {
    struct pci_device *pci;
    uint16_t io_base;
    uint32_t features;
    uint8_t irq_vector;
    bool msix;
    bool ready;
    bool modern;
    volatile uint8_t *common;
    uint32_t common_length;
    volatile uint8_t *notify;
    uint32_t notify_length;
    uint32_t notify_multiplier;
    volatile uint8_t *isr;
    uint32_t isr_length;
    volatile uint8_t *config;
    uint32_t config_length;
    struct virtio_queue *queue_refs[VIRTIO_MAX_QUEUES];
};

bool virtio_legacy_init(struct virtio_device *device, struct pci_device *pci,
                        uint32_t feature_mask);
bool virtio_legacy_setup_queue(struct virtio_device *device,
                               struct virtio_queue *queue, uint16_t index);
void virtio_legacy_teardown_queue(struct virtio_queue *queue);
void virtio_legacy_ready(struct virtio_device *device);
void virtio_legacy_reset(struct virtio_device *device);
void virtio_legacy_fail(struct virtio_device *device);
uint8_t virtio_legacy_status(const struct virtio_device *device);
uint8_t virtio_legacy_read_isr(struct virtio_device *device);
void virtio_legacy_notify(struct virtio_device *device,
                          struct virtio_queue *queue);
uint8_t virtio_legacy_read8(const struct virtio_device *device, uint16_t offset);
uint16_t virtio_legacy_read16(const struct virtio_device *device,
                              uint16_t offset);
uint32_t virtio_legacy_read32(const struct virtio_device *device,
                              uint16_t offset);
uint64_t virtio_legacy_read64(const struct virtio_device *device,
                              uint16_t offset);
void virtio_legacy_write8(struct virtio_device *device, uint16_t offset,
                          uint8_t value);
void virtio_legacy_write16(struct virtio_device *device, uint16_t offset,
                           uint16_t value);
void virtio_legacy_write32(struct virtio_device *device, uint16_t offset,
                           uint32_t value);

bool virtio_legacy_enable_msi(struct virtio_device *device,
                              irq_handler_t handler);
void virtio_legacy_disable_msi(struct virtio_device *device);

uint16_t virtio_queue_alloc_desc(struct virtio_queue *queue);
void virtio_queue_free_chain(struct virtio_queue *queue, uint16_t head);
bool virtio_queue_submit(struct virtio_device *device,
                         struct virtio_queue *queue, uint16_t head);
bool virtio_queue_pop_used(struct virtio_queue *queue, uint32_t *id,
                           uint32_t *length);
bool virtio_queue_repost(struct virtio_device *device,
                         struct virtio_queue *queue, uint16_t head);

#endif /* KERNEL_VIRTIO_H */
