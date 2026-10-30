#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/dma.h>
#include <kernel/exceptions.h>
#include <kernel/irq.h>
#include <kernel/log.h>
#include <kernel/pci.h>
#include <kernel/string.h>
#include <kernel/virtio.h>
#include <kernel/virtio_input.h>

#define VIRTIO_INPUT_MAX_DEVICES 2u
#define VIRTIO_INPUT_EVENT_BUFFERS 4u
#define VIRTIO_INPUT_EVENT_SIZE 8u
#define VIRTIO_INPUT_DMA_SIZE 64u
#define VIRTIO_INPUT_CONFIG_SELECT 0u
#define VIRTIO_INPUT_CONFIG_SUBSEL 1u
#define VIRTIO_INPUT_CONFIG_SIZE 2u
#define VIRTIO_INPUT_CONFIG_DATA 8u

struct virtio_input_device {
    bool used;
    struct virtio_device vdev;
    struct virtio_queue queue;
    void *event_buffer;
    uint64_t event_physical;
    uint16_t descriptors[VIRTIO_INPUT_EVENT_BUFFERS];
    uint8_t descriptor_slot[VIRTIO_MAX_QUEUE_SIZE];
    bool key_a_supported;
    uint64_t irq_count;
};

static struct virtio_input_device devices[VIRTIO_INPUT_MAX_DEVICES];
static bool initialized;

static void virtio_input_irq(uint64_t vector, struct exception_frame *frame)
{
    (void)frame;

    for (uint32_t i = 0; i < VIRTIO_INPUT_MAX_DEVICES; i++) {
        struct virtio_input_device *device = &devices[i];

        if (!device->used || device->vdev.irq_vector != vector) {
            continue;
        }
        (void)virtio_legacy_read_isr(&device->vdev);
        device->irq_count++;
    }
}

static bool virtio_input_match(const struct pci_device *pci)
{
    if (pci == NULL || pci->vendor_id != 0x1AF4u) {
        return false;
    }
    return pci->device_id == 0x1012u || pci->device_id == 0x1052u;
}

static bool virtio_input_post(struct virtio_input_device *device,
                              uint16_t descriptor, uint8_t slot)
{
    device->queue.descriptors[descriptor].address =
        device->event_physical + (uint64_t)slot * VIRTIO_INPUT_EVENT_SIZE;
    device->queue.descriptors[descriptor].length = VIRTIO_INPUT_EVENT_SIZE;
    device->queue.descriptors[descriptor].flags = VIRTQ_DESC_F_WRITE;
    device->queue.descriptors[descriptor].next = 0xFFFFu;
    device->descriptor_slot[descriptor] = slot;
    device->descriptors[slot] = descriptor;
    return virtio_queue_submit(&device->vdev, &device->queue, descriptor);
}

static bool virtio_input_query(struct virtio_input_device *device,
                               uint8_t select, uint8_t subsel,
                               uint8_t *buffer, size_t capacity)
{
    uint8_t size;

    virtio_legacy_write8(&device->vdev, VIRTIO_INPUT_CONFIG_SELECT, select);
    virtio_legacy_write8(&device->vdev, VIRTIO_INPUT_CONFIG_SUBSEL, subsel);
    size = virtio_legacy_read8(&device->vdev, VIRTIO_INPUT_CONFIG_SIZE);
    if (size == 0) {
        return false;
    }
    if (size > capacity) {
        size = (uint8_t)capacity;
    }
    for (uint8_t i = 0; i < size; i++) {
        buffer[i] = virtio_legacy_read8(
            &device->vdev, (uint16_t)(VIRTIO_INPUT_CONFIG_DATA + i));
    }
    return true;
}

static bool virtio_input_bit(const uint8_t *bits, size_t length,
                             uint16_t bit)
{
    size_t index = bit / 8u;

    if (index >= length) {
        return false;
    }
    return (bits[index] & (1u << (bit % 8u))) != 0;
}

static void virtio_input_release(struct virtio_input_device *device)
{
    uint8_t vector;

    if (device == NULL) {
        return;
    }
    virtio_legacy_reset(&device->vdev);
    vector = device->vdev.irq_vector;
    if (vector != 0) {
        (void)irq_unregister(vector, virtio_input_irq);
    }
    virtio_legacy_disable_msi(&device->vdev);
    virtio_legacy_teardown_queue(&device->queue);
    if (device->event_buffer != NULL) {
        (void)dma_free_coherent(device->event_buffer, VIRTIO_INPUT_DMA_SIZE);
        device->event_buffer = NULL;
    }
    memset(device, 0, sizeof(*device));
}

static bool virtio_input_probe(struct pci_device *pci)
{
    struct virtio_input_device *device = NULL;
    uint8_t key_bits[16];
    uint32_t index;
    const char *stage = "init";

    for (index = 0; index < VIRTIO_INPUT_MAX_DEVICES; index++) {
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
    memset(device->descriptor_slot, 0xFF,
           sizeof(device->descriptor_slot));

    if (!virtio_legacy_init(&device->vdev, pci, 0)) {
        goto fail;
    }
    stage = "queue";
    if (!virtio_legacy_setup_queue(&device->vdev, &device->queue, 0)) {
        goto fail;
    }
    stage = "dma";
    device->event_buffer =
        dma_alloc_coherent(VIRTIO_INPUT_DMA_SIZE, &device->event_physical);
    if (device->event_buffer == NULL) {
        goto fail;
    }
    stage = "post";
    for (uint8_t slot = 0; slot < VIRTIO_INPUT_EVENT_BUFFERS; slot++) {
        uint16_t descriptor = virtio_queue_alloc_desc(&device->queue);

        if (descriptor == 0xFFFFu ||
            !virtio_input_post(device, descriptor, slot)) {
            goto fail;
        }
    }
    stage = "msi";
    if (!virtio_legacy_enable_msi(&device->vdev, virtio_input_irq)) {
        goto fail;
    }
    stage = "ready";
    virtio_legacy_ready(&device->vdev);

    if (virtio_input_query(device, VIRTIO_INPUT_CFG_EV_BITS,
                           VIRTIO_INPUT_EV_KEY, key_bits, sizeof(key_bits))) {
        device->key_a_supported =
            virtio_input_bit(key_bits, sizeof(key_bits), VIRTIO_INPUT_KEY_A);
    }

    pci->driver_data = device;
    pr_info("virtio-input: input%u io=0x%x modern=%u irq=%u key_a=%u",
            (unsigned int)index, device->vdev.io_base,
            device->vdev.modern ? 1u : 0u, device->vdev.irq_vector,
            device->key_a_supported ? 1u : 0u);
    return true;

fail:
    pr_warn("virtio-input: probe failed at %s (modern=%u)", stage,
            device->vdev.modern ? 1u : 0u);
    virtio_input_release(device);
    return false;
}

static void virtio_input_remove(struct pci_device *pci)
{
    struct virtio_input_device *device;

    if (pci == NULL) {
        return;
    }
    device = pci->driver_data;
    if (device != NULL) {
        virtio_input_release(device);
    }
    pci->driver_data = NULL;
}

static const struct pci_driver virtio_input_driver = {
    .name = "virtio-input",
    .match = virtio_input_match,
    .probe = virtio_input_probe,
    .remove = virtio_input_remove,
};

bool virtio_input_init(void)
{
    if (initialized) {
        return true;
    }
    initialized = pci_register_driver(&virtio_input_driver);
    return initialized;
}

uint32_t virtio_input_count(void)
{
    uint32_t count = 0;

    for (uint32_t i = 0; i < VIRTIO_INPUT_MAX_DEVICES; i++) {
        if (devices[i].used) {
            count++;
        }
    }
    return count;
}

uint64_t virtio_input_irq_count(void)
{
    uint64_t count = 0;

    for (uint32_t i = 0; i < VIRTIO_INPUT_MAX_DEVICES; i++) {
        if (devices[i].used) {
            count += devices[i].irq_count;
        }
    }
    return count;
}

bool virtio_input_key_a_supported(uint32_t index)
{
    if (index >= VIRTIO_INPUT_MAX_DEVICES || !devices[index].used) {
        return false;
    }
    return devices[index].key_a_supported;
}

bool virtio_input_poll(uint32_t index, struct virtio_input_event *event)
{
    struct virtio_input_device *device;
    uint32_t used_id = 0;
    uint32_t used_length = 0;
    uint8_t slot;

    if (index >= VIRTIO_INPUT_MAX_DEVICES || !devices[index].used ||
        event == NULL) {
        return false;
    }
    device = &devices[index];
    if (!virtio_queue_pop_used(&device->queue, &used_id, &used_length)) {
        return false;
    }
    if (used_id >= VIRTIO_MAX_QUEUE_SIZE ||
        device->descriptor_slot[used_id] >= VIRTIO_INPUT_EVENT_BUFFERS) {
        return false;
    }
    slot = device->descriptor_slot[used_id];
    memcpy(event, (uint8_t *)device->event_buffer +
                       (uint64_t)slot * VIRTIO_INPUT_EVENT_SIZE,
           sizeof(*event));
    (void)virtio_queue_repost(&device->vdev, &device->queue,
                              (uint16_t)used_id);
    return true;
}
