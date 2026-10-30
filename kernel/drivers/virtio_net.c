#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/dma.h>
#include <kernel/exceptions.h>
#include <kernel/io.h>
#include <kernel/irq.h>
#include <kernel/log.h>
#include <kernel/pci.h>
#include <kernel/string.h>
#include <kernel/virtio.h>
#include <kernel/virtio_net.h>

#define VIRTIO_NET_MAX_DEVICES 2u
#define VIRTIO_NET_BUFFER_SIZE 2048u
#define VIRTIO_NET_HDR_SIZE 10u
#define VIRTIO_NET_F_MAC (1u << 5)

struct virtio_net_device {
    bool used;
    struct virtio_device vdev;
    struct virtio_queue receive_queue;
    struct virtio_queue transmit_queue;
    uint8_t mac[6];
    void *receive_buffer;
    uint64_t receive_physical;
    void *transmit_buffer;
    uint64_t transmit_physical;
    uint16_t receive_descriptor;
    uint64_t irq_count;
};

static struct virtio_net_device devices[VIRTIO_NET_MAX_DEVICES];
static bool initialized;

static void memory_barrier(void)
{
    __asm__ volatile("mfence" : : : "memory");
}

static void virtio_net_irq(uint64_t vector, struct exception_frame *frame)
{
    (void)frame;

    for (uint32_t i = 0; i < VIRTIO_NET_MAX_DEVICES; i++) {
        struct virtio_net_device *device = &devices[i];

        if (!device->used || device->vdev.irq_vector != vector) {
            continue;
        }
        (void)virtio_legacy_read_isr(&device->vdev);
        device->irq_count++;
    }
}

static bool virtio_net_match(const struct pci_device *pci)
{
    if (pci == NULL || pci->vendor_id != 0x1AF4u) {
        return false;
    }
    return pci->device_id == 0x1000u || pci->device_id == 0x1041u;
}

static void virtio_net_release(struct virtio_net_device *device)
{
    uint8_t vector;

    if (device == NULL) {
        return;
    }
    virtio_legacy_reset(&device->vdev);
    vector = device->vdev.irq_vector;
    if (vector != 0) {
        (void)irq_unregister(vector, virtio_net_irq);
    }
    virtio_legacy_disable_msi(&device->vdev);
    virtio_legacy_teardown_queue(&device->receive_queue);
    virtio_legacy_teardown_queue(&device->transmit_queue);
    if (device->receive_buffer != NULL) {
        (void)dma_free_coherent(device->receive_buffer, VIRTIO_NET_BUFFER_SIZE);
        device->receive_buffer = NULL;
    }
    if (device->transmit_buffer != NULL) {
        (void)dma_free_coherent(device->transmit_buffer, VIRTIO_NET_BUFFER_SIZE);
        device->transmit_buffer = NULL;
    }
    memset(device, 0, sizeof(*device));
}

static bool virtio_net_post_receive(struct virtio_net_device *device)
{
    uint16_t descriptor = virtio_queue_alloc_desc(&device->receive_queue);

    if (descriptor == 0xFFFFu) {
        return false;
    }
    device->receive_queue.descriptors[descriptor].address =
        device->receive_physical;
    device->receive_queue.descriptors[descriptor].length =
        VIRTIO_NET_BUFFER_SIZE;
    device->receive_queue.descriptors[descriptor].flags = VIRTQ_DESC_F_WRITE;
    device->receive_queue.descriptors[descriptor].next = 0xFFFFu;
    device->receive_descriptor = descriptor;
    return virtio_queue_submit(&device->vdev, &device->receive_queue,
                               descriptor);
}

static bool virtio_net_probe(struct pci_device *pci)
{
    struct virtio_net_device *device = NULL;
    uint32_t index;

    for (index = 0; index < VIRTIO_NET_MAX_DEVICES; index++) {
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

    if (!virtio_legacy_init(&device->vdev, pci, VIRTIO_NET_F_MAC)) {
        goto fail;
    }
    for (uint32_t i = 0; i < sizeof(device->mac); i++) {
        device->mac[i] = virtio_legacy_read8(&device->vdev, (uint16_t)i);
    }
    if ((device->vdev.features & VIRTIO_NET_F_MAC) == 0) {
        goto fail;
    }
    if (!virtio_legacy_setup_queue(&device->vdev, &device->receive_queue,
                                   0) ||
        !virtio_legacy_setup_queue(&device->vdev, &device->transmit_queue,
                                   1)) {
        goto fail;
    }
    device->receive_buffer = dma_alloc_coherent(VIRTIO_NET_BUFFER_SIZE,
                                                &device->receive_physical);
    device->transmit_buffer = dma_alloc_coherent(VIRTIO_NET_BUFFER_SIZE,
                                                 &device->transmit_physical);
    if (device->receive_buffer == NULL || device->transmit_buffer == NULL) {
        goto fail;
    }
    if (!virtio_net_post_receive(device)) {
        goto fail;
    }
    if (!virtio_legacy_enable_msi(&device->vdev, virtio_net_irq)) {
        goto fail;
    }
    virtio_legacy_ready(&device->vdev);
    pci->driver_data = device;
    pr_info("virtio-net: net%u mac=%02x:%02x:%02x:%02x:%02x:%02x io=0x%x irq=%u",
            (unsigned int)index, device->mac[0], device->mac[1],
            device->mac[2], device->mac[3], device->mac[4], device->mac[5],
            device->vdev.io_base, device->vdev.irq_vector);
    return true;

fail:
    virtio_net_release(device);
    return false;
}

static void virtio_net_remove(struct pci_device *pci)
{
    struct virtio_net_device *device;

    if (pci == NULL) {
        return;
    }
    device = pci->driver_data;
    if (device != NULL) {
        virtio_net_release(device);
    }
    pci->driver_data = NULL;
}

static const struct pci_driver virtio_net_driver = {
    .name = "virtio-net",
    .match = virtio_net_match,
    .probe = virtio_net_probe,
    .remove = virtio_net_remove,
};

bool virtio_net_init(void)
{
    if (initialized) {
        return true;
    }
    initialized = pci_register_driver(&virtio_net_driver);
    return initialized;
}

uint32_t virtio_net_count(void)
{
    uint32_t count = 0;

    for (uint32_t i = 0; i < VIRTIO_NET_MAX_DEVICES; i++) {
        if (devices[i].used) {
            count++;
        }
    }
    return count;
}

uint64_t virtio_net_irq_count(void)
{
    uint64_t count = 0;

    for (uint32_t i = 0; i < VIRTIO_NET_MAX_DEVICES; i++) {
        if (devices[i].used) {
            count += devices[i].irq_count;
        }
    }
    return count;
}

const uint8_t *virtio_net_mac(uint32_t index)
{
    if (index >= VIRTIO_NET_MAX_DEVICES || !devices[index].used) {
        return NULL;
    }
    return devices[index].mac;
}

bool virtio_net_send(uint32_t index, const void *frame, size_t length)
{
    struct virtio_net_device *device;
    uint16_t descriptor;
    uint32_t used_id = 0;
    uint32_t used_length = 0;
    bool completed = false;

    if (index >= VIRTIO_NET_MAX_DEVICES || !devices[index].used ||
        frame == NULL || length < 14u ||
        length > VIRTIO_NET_BUFFER_SIZE - VIRTIO_NET_HDR_SIZE) {
        return false;
    }
    device = &devices[index];
    memset(device->transmit_buffer, 0, VIRTIO_NET_HDR_SIZE);
    memcpy((uint8_t *)device->transmit_buffer + VIRTIO_NET_HDR_SIZE, frame,
           length);
    descriptor = virtio_queue_alloc_desc(&device->transmit_queue);
    if (descriptor == 0xFFFFu) {
        return false;
    }
    device->transmit_queue.descriptors[descriptor].address =
        device->transmit_physical;
    device->transmit_queue.descriptors[descriptor].length =
        (uint32_t)(length + VIRTIO_NET_HDR_SIZE);
    device->transmit_queue.descriptors[descriptor].flags = 0;
    device->transmit_queue.descriptors[descriptor].next = 0xFFFFu;
    if (!virtio_queue_submit(&device->vdev, &device->transmit_queue,
                             descriptor)) {
        virtio_queue_free_chain(&device->transmit_queue, descriptor);
        return false;
    }

    for (uint32_t i = 0; i < 20000000u; i++) {
        if (virtio_queue_pop_used(&device->transmit_queue, &used_id,
                                  &used_length)) {
            completed = true;
            break;
        }
        cpu_relax();
    }
    (void)used_id;
    (void)used_length;
    virtio_queue_free_chain(&device->transmit_queue, descriptor);
    return completed;
}

long virtio_net_receive(uint32_t index, void *buffer, size_t capacity,
                        uint32_t timeout_loops)
{
    struct virtio_net_device *device;
    uint32_t used_id = 0;
    uint32_t used_length = 0;
    size_t copied;

    if (index >= VIRTIO_NET_MAX_DEVICES || !devices[index].used ||
        buffer == NULL || capacity == 0) {
        return -1;
    }
    device = &devices[index];

    for (uint32_t i = 0; i < timeout_loops; i++) {
        if (!virtio_queue_pop_used(&device->receive_queue, &used_id,
                                   &used_length)) {
            cpu_relax();
            continue;
        }
        memory_barrier();
        if (used_length <= VIRTIO_NET_HDR_SIZE) {
            (void)virtio_queue_repost(&device->vdev, &device->receive_queue,
                                      (uint16_t)used_id);
            continue;
        }
        used_length -= VIRTIO_NET_HDR_SIZE;
        copied = used_length < capacity ? used_length : capacity;
        memcpy(buffer,
               (uint8_t *)device->receive_buffer + VIRTIO_NET_HDR_SIZE,
               copied);
        (void)virtio_queue_repost(&device->vdev, &device->receive_queue,
                                  (uint16_t)used_id);
        return (long)copied;
    }
    return -1;
}
