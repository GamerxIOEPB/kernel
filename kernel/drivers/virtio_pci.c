#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/apic.h>
#include <kernel/compiler.h>
#include <kernel/dma.h>
#include <kernel/io.h>
#include <kernel/irq.h>
#include <kernel/log.h>
#include <kernel/pci.h>
#include <kernel/string.h>
#include <kernel/virtio.h>

#define VIRTIO_LEGACY_DEVICE_FEATURES 0x00u
#define VIRTIO_LEGACY_GUEST_FEATURES  0x04u
#define VIRTIO_LEGACY_QUEUE_ADDRESS   0x08u
#define VIRTIO_LEGACY_QUEUE_SIZE      0x0Cu
#define VIRTIO_LEGACY_QUEUE_SELECT    0x0Eu
#define VIRTIO_LEGACY_QUEUE_NOTIFY    0x10u
#define VIRTIO_LEGACY_STATUS          0x12u
#define VIRTIO_LEGACY_ISR             0x13u
#define VIRTIO_LEGACY_CONFIG          0x14u
#define VIRTIO_LEGACY_CONFIG_MSIX     0x18u
#define VIRTIO_LEGACY_MSI_CONFIG      0x14u
#define VIRTIO_LEGACY_MSI_QUEUE       0x16u

#define VIRTIO_PCI_CAP_VENDOR 0x09u
#define VIRTIO_PCI_CAP_COMMON 1u
#define VIRTIO_PCI_CAP_NOTIFY 2u
#define VIRTIO_PCI_CAP_ISR    3u
#define VIRTIO_PCI_CAP_DEVICE 4u

#define VIRTIO_PCI_COMMON_DFSELECT  0x00u
#define VIRTIO_PCI_COMMON_DF        0x04u
#define VIRTIO_PCI_COMMON_GFSELECT  0x08u
#define VIRTIO_PCI_COMMON_GF        0x0Cu
#define VIRTIO_PCI_COMMON_MSIX      0x10u
#define VIRTIO_PCI_COMMON_NUMQ      0x12u
#define VIRTIO_PCI_COMMON_STATUS    0x14u
#define VIRTIO_PCI_COMMON_CFGGEN    0x15u
#define VIRTIO_PCI_COMMON_Q_SELECT  0x16u
#define VIRTIO_PCI_COMMON_Q_SIZE    0x18u
#define VIRTIO_PCI_COMMON_Q_MSIX    0x1Au
#define VIRTIO_PCI_COMMON_Q_ENABLE  0x1Cu
#define VIRTIO_PCI_COMMON_Q_NOFF    0x1Eu
#define VIRTIO_PCI_COMMON_Q_DESC    0x20u
#define VIRTIO_PCI_COMMON_Q_DRIVER  0x28u
#define VIRTIO_PCI_COMMON_Q_DEVICE  0x30u

#define VIRTIO_QUEUE_DESC_OFFSET 0u
#define VIRTIO_QUEUE_AVAIL_OFFSET 4096u
#define VIRTIO_QUEUE_USED_OFFSET 8192u

static void memory_barrier(void)
{
    __asm__ volatile("mfence" : : : "memory");
}

static bool virtio_find_io_bar(struct pci_device *pci, uint16_t *io_base)
{
    if (pci == NULL || io_base == NULL) {
        return false;
    }
    for (uint8_t i = 0; i < PCI_MAX_BARS; i++) {
        const struct pci_bar *bar = &pci->bars[i];

        if (bar->present && bar->is_io && bar->size >= VIRTIO_LEGACY_CONFIG &&
            bar->address <= 0xFFFFu) {
            *io_base = (uint16_t)bar->address;
            return true;
        }
    }
    return false;
}

static uint8_t virtio_common_read8(const struct virtio_device *device,
                                   uint16_t offset)
{
    if (device->common == NULL || offset >= device->common_length) {
        return 0;
    }
    return device->common[offset];
}

static uint16_t virtio_common_read16(const struct virtio_device *device,
                                     uint16_t offset)
{
    if (device->common == NULL || (uint32_t)offset + 2u > device->common_length) {
        return 0;
    }
    return *(volatile uint16_t *)(device->common + offset);
}

static uint32_t virtio_common_read32(const struct virtio_device *device,
                                     uint16_t offset)
{
    if (device->common == NULL || (uint32_t)offset + 4u > device->common_length) {
        return 0;
    }
    return *(volatile uint32_t *)(device->common + offset);
}

static void virtio_common_write8(struct virtio_device *device, uint16_t offset,
                                 uint8_t value)
{
    if (device->common == NULL || offset >= device->common_length) {
        return;
    }
    device->common[offset] = value;
}

static void virtio_common_write16(struct virtio_device *device, uint16_t offset,
                                  uint16_t value)
{
    if (device->common == NULL ||
        (uint32_t)offset + 2u > device->common_length) {
        return;
    }
    *(volatile uint16_t *)(device->common + offset) = value;
}

static void virtio_common_write32(struct virtio_device *device, uint16_t offset,
                                  uint32_t value)
{
    if (device->common == NULL ||
        (uint32_t)offset + 4u > device->common_length) {
        return;
    }
    *(volatile uint32_t *)(device->common + offset) = value;
}

static void virtio_common_write64(struct virtio_device *device, uint16_t offset,
                                  uint64_t value)
{
    if (device->common == NULL ||
        (uint32_t)offset + 8u > device->common_length) {
        return;
    }
    *(volatile uint64_t *)(device->common + offset) = value;
}

static uint8_t virtio_status_read(const struct virtio_device *device)
{
    if (device->modern) {
        return virtio_common_read8(device, VIRTIO_PCI_COMMON_STATUS);
    }
    return inb((uint16_t)(device->io_base + VIRTIO_LEGACY_STATUS));
}

static void virtio_status_write(struct virtio_device *device, uint8_t status)
{
    if (device->modern) {
        virtio_common_write8(device, VIRTIO_PCI_COMMON_STATUS, status);
        memory_barrier();
        return;
    }
    outb((uint16_t)(device->io_base + VIRTIO_LEGACY_STATUS), status);
}

static bool virtio_modern_parse(struct virtio_device *device,
                                struct pci_device *pci)
{
    uint16_t status;
    uint8_t pointer;
    uint8_t seen[64];

    status = pci_config_read16(pci, 0x06u);
    if ((status & PCI_STATUS_CAPABILITIES) == 0) {
        return false;
    }

    pointer = (uint8_t)(pci_config_read8(pci, 0x34u) & ~0x3u);
    for (uint32_t i = 0; i < ARRAY_SIZE(seen); i++) {
        uint8_t id;
        uint8_t next;
        uint8_t cap_length;
        uint8_t cfg_type;
        uint8_t bar;
        uint32_t offset;
        uint32_t length;
        volatile void *mapped = NULL;
        uint64_t mapped_size = 0;

        if (pointer < 0x40u) {
            break;
        }
        for (uint32_t j = 0; j < i; j++) {
            if (seen[j] == pointer) {
                return false;
            }
        }
        seen[i] = pointer;

        id = pci_config_read8(pci, pointer);
        next = (uint8_t)(pci_config_read8(pci, (uint16_t)(pointer + 1u)) &
                         ~0x3u);
        cap_length = pci_config_read8(pci, (uint16_t)(pointer + 2u));
        if (id == VIRTIO_PCI_CAP_VENDOR && cap_length >= 16u) {
            cfg_type = pci_config_read8(pci, (uint16_t)(pointer + 3u));
            bar = pci_config_read8(pci, (uint16_t)(pointer + 4u));
            offset = pci_config_read32(pci, (uint16_t)(pointer + 8u));
            length = pci_config_read32(pci, (uint16_t)(pointer + 12u));

            if (bar < PCI_MAX_BARS && length != 0 &&
                pci_map_bar(pci, bar, &mapped, &mapped_size) &&
                (uint64_t)offset + length <= mapped_size) {
                volatile uint8_t *base =
                    (volatile uint8_t *)mapped + offset;

                switch (cfg_type) {
                case VIRTIO_PCI_CAP_COMMON:
                    device->common = base;
                    device->common_length = length;
                    break;
                case VIRTIO_PCI_CAP_NOTIFY:
                    device->notify = base;
                    device->notify_length = length;
                    if (cap_length >= 20u) {
                        device->notify_multiplier = pci_config_read32(
                            pci, (uint16_t)(pointer + 16u));
                    }
                    break;
                case VIRTIO_PCI_CAP_ISR:
                    device->isr = base;
                    device->isr_length = length;
                    break;
                case VIRTIO_PCI_CAP_DEVICE:
                    device->config = base;
                    device->config_length = length;
                    break;
                default:
                    break;
                }
            }
        }

        if (next == 0 || next == pointer) {
            break;
        }
        pointer = next;
    }

    if (device->notify_multiplier == 0) {
        device->notify_multiplier = 1;
    }
    return device->common != NULL && device->notify != NULL &&
           device->isr != NULL && device->config != NULL;
}

void virtio_legacy_reset(struct virtio_device *device)
{
    if (device == NULL) {
        return;
    }
    virtio_status_write(device, 0);
    for (uint32_t i = 0; i < 1000000u; i++) {
        if (virtio_status_read(device) == 0) {
            break;
        }
        cpu_relax();
    }
    device->ready = false;
    device->features = 0;
}

static bool virtio_modern_init(struct virtio_device *device,
                               struct pci_device *pci, uint32_t feature_mask)
{
    uint32_t offered_low;
    uint32_t offered_high;
    uint8_t status;

    if (!virtio_modern_parse(device, pci)) {
        return false;
    }
    device->modern = true;
    virtio_legacy_reset(device);

    virtio_status_write(device, VIRTIO_STATUS_ACKNOWLEDGE);
    virtio_status_write(device,
                        VIRTIO_STATUS_ACKNOWLEDGE | VIRTIO_STATUS_DRIVER);

    virtio_common_write32(device, VIRTIO_PCI_COMMON_DFSELECT, 0);
    offered_low = virtio_common_read32(device, VIRTIO_PCI_COMMON_DF);
    virtio_common_write32(device, VIRTIO_PCI_COMMON_DFSELECT, 1);
    offered_high = virtio_common_read32(device, VIRTIO_PCI_COMMON_DF);

    if ((offered_high & (1u << (VIRTIO_F_VERSION_1 - 32u))) == 0) {
        virtio_legacy_fail(device);
        return false;
    }

    device->features = offered_low & feature_mask;
    virtio_common_write32(device, VIRTIO_PCI_COMMON_GFSELECT, 0);
    virtio_common_write32(device, VIRTIO_PCI_COMMON_GF, device->features);
    virtio_common_write32(device, VIRTIO_PCI_COMMON_GFSELECT, 1);
    virtio_common_write32(device, VIRTIO_PCI_COMMON_GF,
                          1u << (VIRTIO_F_VERSION_1 - 32u));
    virtio_common_write16(device, VIRTIO_PCI_COMMON_MSIX,
                          VIRTIO_MSI_NO_VECTOR);

    status = (uint8_t)(VIRTIO_STATUS_ACKNOWLEDGE | VIRTIO_STATUS_DRIVER |
                       VIRTIO_STATUS_FEATURES_OK);
    virtio_status_write(device, status);
    if ((virtio_status_read(device) & VIRTIO_STATUS_FEATURES_OK) == 0) {
        virtio_legacy_fail(device);
        return false;
    }
    return true;
}

bool virtio_legacy_init(struct virtio_device *device, struct pci_device *pci,
                        uint32_t feature_mask)
{
    uint16_t io_base;
    uint32_t offered;
    uint8_t status;

    if (device == NULL || pci == NULL) {
        return false;
    }

    memset(device, 0, sizeof(*device));
    device->pci = pci;
    if (!pci_enable_device(pci)) {
        return false;
    }

    if (!virtio_find_io_bar(pci, &io_base)) {
        return virtio_modern_init(device, pci, feature_mask);
    }

    device->io_base = io_base;
    virtio_legacy_reset(device);
    outb((uint16_t)(io_base + VIRTIO_LEGACY_STATUS),
         VIRTIO_STATUS_ACKNOWLEDGE);
    outb((uint16_t)(io_base + VIRTIO_LEGACY_STATUS),
         VIRTIO_STATUS_ACKNOWLEDGE | VIRTIO_STATUS_DRIVER);

    offered = inl((uint16_t)(io_base + VIRTIO_LEGACY_DEVICE_FEATURES));
    device->features = offered & feature_mask;
    outl((uint16_t)(io_base + VIRTIO_LEGACY_GUEST_FEATURES),
         device->features);

    status = (uint8_t)(VIRTIO_STATUS_ACKNOWLEDGE | VIRTIO_STATUS_DRIVER |
                       VIRTIO_STATUS_FEATURES_OK);
    outb((uint16_t)(io_base + VIRTIO_LEGACY_STATUS), status);
    if ((inb((uint16_t)(io_base + VIRTIO_LEGACY_STATUS)) &
         VIRTIO_STATUS_FEATURES_OK) == 0) {
        virtio_legacy_fail(device);
        return false;
    }
    return true;
}

bool virtio_legacy_setup_queue(struct virtio_device *device,
                               struct virtio_queue *queue, uint16_t index)
{
    uint16_t size;
    uint64_t physical;
    uint8_t *memory;

    if (device == NULL || queue == NULL || index >= VIRTIO_MAX_QUEUES) {
        return false;
    }
    memset(queue, 0, sizeof(*queue));

    if (device->modern) {
        virtio_common_write16(device, VIRTIO_PCI_COMMON_Q_SELECT, index);
        size = virtio_common_read16(device, VIRTIO_PCI_COMMON_Q_SIZE);
    } else {
        outw((uint16_t)(device->io_base + VIRTIO_LEGACY_QUEUE_SELECT), index);
        size = inw((uint16_t)(device->io_base + VIRTIO_LEGACY_QUEUE_SIZE));
    }
    if (size == 0 || size > VIRTIO_MAX_QUEUE_SIZE) {
        return false;
    }

    memory = dma_alloc_coherent(VIRTIO_QUEUE_MEMORY_SIZE, &physical);
    if (memory == NULL) {
        return false;
    }

    queue->active = true;
    queue->index = index;
    queue->size = size;
    queue->last_used = 0;
    queue->free_head = 0;
    queue->free_count = size;
    queue->memory = memory;
    queue->memory_physical = physical;
    queue->descriptors =
        (struct virtio_desc *)(memory + VIRTIO_QUEUE_DESC_OFFSET);
    queue->available =
        (struct virtio_avail *)(memory + VIRTIO_QUEUE_AVAIL_OFFSET);
    queue->used =
        (struct virtio_used *)(memory + VIRTIO_QUEUE_USED_OFFSET);

    for (uint16_t i = 0; i < size; i++) {
        queue->descriptors[i].next =
            (uint16_t)(i + 1u < size ? i + 1u : 0xFFFFu);
        queue->descriptors[i].flags = 0;
        queue->descriptors[i].length = 0;
        queue->descriptors[i].address = 0;
    }
    queue->available->flags = 0;
    queue->available->index = 0;
    queue->used->flags = 0;
    queue->used->index = 0;

    if (device->modern) {
        virtio_common_write16(device, VIRTIO_PCI_COMMON_Q_SIZE, size);
        virtio_common_write64(device, VIRTIO_PCI_COMMON_Q_DESC,
                              physical + VIRTIO_QUEUE_DESC_OFFSET);
        virtio_common_write64(device, VIRTIO_PCI_COMMON_Q_DRIVER,
                              physical + VIRTIO_QUEUE_AVAIL_OFFSET);
        virtio_common_write64(device, VIRTIO_PCI_COMMON_Q_DEVICE,
                              physical + VIRTIO_QUEUE_USED_OFFSET);
        virtio_common_write16(device, VIRTIO_PCI_COMMON_Q_MSIX, 0);
        virtio_common_write16(device, VIRTIO_PCI_COMMON_Q_ENABLE, 1);
        queue->notify_offset =
            virtio_common_read16(device, VIRTIO_PCI_COMMON_Q_NOFF);
        memory_barrier();
    } else {
        outl((uint16_t)(device->io_base + VIRTIO_LEGACY_QUEUE_ADDRESS),
             (uint32_t)(physical >> 12));
        memory_barrier();
    }
    device->queue_refs[index] = queue;
    return true;
}

void virtio_legacy_teardown_queue(struct virtio_queue *queue)
{
    if (queue == NULL || !queue->active) {
        return;
    }
    (void)dma_free_coherent(queue->memory, VIRTIO_QUEUE_MEMORY_SIZE);
    memset(queue, 0, sizeof(*queue));
}

void virtio_legacy_ready(struct virtio_device *device)
{
    uint8_t status;

    if (device == NULL) {
        return;
    }
    status = (uint8_t)(VIRTIO_STATUS_ACKNOWLEDGE | VIRTIO_STATUS_DRIVER |
                       VIRTIO_STATUS_FEATURES_OK | VIRTIO_STATUS_DRIVER_OK);
    virtio_status_write(device, status);
    device->ready = true;
}

void virtio_legacy_fail(struct virtio_device *device)
{
    if (device == NULL) {
        return;
    }
    virtio_status_write(device, VIRTIO_STATUS_FAILED);
}

uint8_t virtio_legacy_status(const struct virtio_device *device)
{
    if (device == NULL) {
        return 0;
    }
    return virtio_status_read(device);
}

uint8_t virtio_legacy_read_isr(struct virtio_device *device)
{
    if (device == NULL) {
        return 0;
    }
    if (device->modern) {
        if (device->isr == NULL || device->isr_length == 0) {
            return 0;
        }
        return device->isr[0];
    }
    return inb((uint16_t)(device->io_base + VIRTIO_LEGACY_ISR));
}

void virtio_legacy_notify(struct virtio_device *device,
                          struct virtio_queue *queue)
{
    if (device == NULL || queue == NULL) {
        return;
    }
    if (device->modern) {
        uint64_t offset =
            (uint64_t)queue->notify_offset * device->notify_multiplier;

        if (device->notify == NULL || offset + 2u > device->notify_length) {
            return;
        }
        *(volatile uint16_t *)(device->notify + offset) = queue->index;
        memory_barrier();
        return;
    }
    outw((uint16_t)(device->io_base + VIRTIO_LEGACY_QUEUE_NOTIFY),
         queue->index);
}

static uint16_t virtio_legacy_config_base(const struct virtio_device *device)
{
    return device->msix ? VIRTIO_LEGACY_CONFIG_MSIX : VIRTIO_LEGACY_CONFIG;
}

static uint8_t virtio_config_read8(const struct virtio_device *device,
                                   uint16_t offset)
{
    if (device->modern) {
        if (device->config == NULL || offset >= device->config_length) {
            return 0;
        }
        return device->config[offset];
    }
    return inb((uint16_t)(device->io_base +
                          virtio_legacy_config_base(device) + offset));
}

static uint16_t virtio_config_read16(const struct virtio_device *device,
                                     uint16_t offset)
{
    if (device->modern) {
        return (uint16_t)(virtio_config_read8(device, offset) |
                          ((uint16_t)virtio_config_read8(
                               device, (uint16_t)(offset + 1u))
                           << 8));
    }
    return inw((uint16_t)(device->io_base +
                          virtio_legacy_config_base(device) + offset));
}

static uint32_t virtio_config_read32(const struct virtio_device *device,
                                     uint16_t offset)
{
    if (device->modern) {
        uint32_t value = 0;

        for (uint32_t i = 0; i < 4u; i++) {
            value |= (uint32_t)virtio_config_read8(
                         device, (uint16_t)(offset + i))
                     << (i * 8u);
        }
        return value;
    }
    return inl((uint16_t)(device->io_base +
                          virtio_legacy_config_base(device) + offset));
}

static void virtio_config_write8(struct virtio_device *device, uint16_t offset,
                                 uint8_t value)
{
    if (device->modern) {
        if (device->config == NULL || offset >= device->config_length) {
            return;
        }
        device->config[offset] = value;
        memory_barrier();
        return;
    }
    outb((uint16_t)(device->io_base + virtio_legacy_config_base(device) +
                    offset), value);
}

static void virtio_config_write16(struct virtio_device *device,
                                  uint16_t offset, uint16_t value)
{
    if (device->modern) {
        virtio_config_write8(device, offset, (uint8_t)(value & 0xFFu));
        virtio_config_write8(device, (uint16_t)(offset + 1u),
                             (uint8_t)(value >> 8));
        return;
    }
    outw((uint16_t)(device->io_base + virtio_legacy_config_base(device) +
                    offset), value);
}

static void virtio_config_write32(struct virtio_device *device,
                                  uint16_t offset, uint32_t value)
{
    if (device->modern) {
        for (uint32_t i = 0; i < 4u; i++) {
            virtio_config_write8(device, (uint16_t)(offset + i),
                                 (uint8_t)(value >> (i * 8u)));
        }
        return;
    }
    outl((uint16_t)(device->io_base + virtio_legacy_config_base(device) +
                    offset), value);
}

uint8_t virtio_legacy_read8(const struct virtio_device *device, uint16_t offset)
{
    if (device == NULL) {
        return 0;
    }
    return virtio_config_read8(device, offset);
}

uint16_t virtio_legacy_read16(const struct virtio_device *device,
                              uint16_t offset)
{
    if (device == NULL) {
        return 0;
    }
    return virtio_config_read16(device, offset);
}

uint32_t virtio_legacy_read32(const struct virtio_device *device,
                              uint16_t offset)
{
    if (device == NULL) {
        return 0;
    }
    return virtio_config_read32(device, offset);
}

uint64_t virtio_legacy_read64(const struct virtio_device *device,
                              uint16_t offset)
{
    uint64_t low;
    uint64_t high;

    if (device == NULL) {
        return 0;
    }
    low = virtio_config_read32(device, offset);
    high = virtio_config_read32(device, (uint16_t)(offset + 4u));
    return low | (high << 32);
}

void virtio_legacy_write8(struct virtio_device *device, uint16_t offset,
                          uint8_t value)
{
    if (device == NULL) {
        return;
    }
    virtio_config_write8(device, offset, value);
}

void virtio_legacy_write16(struct virtio_device *device, uint16_t offset,
                           uint16_t value)
{
    if (device == NULL) {
        return;
    }
    virtio_config_write16(device, offset, value);
}

void virtio_legacy_write32(struct virtio_device *device, uint16_t offset,
                           uint32_t value)
{
    if (device == NULL) {
        return;
    }
    virtio_config_write32(device, offset, value);
}

bool virtio_legacy_enable_msi(struct virtio_device *device,
                              irq_handler_t handler)
{
    int vector;

    if (device == NULL || device->pci == NULL || handler == NULL) {
        return false;
    }
    vector = irq_alloc_vector();
    if (vector < 0) {
        return false;
    }
    if (!irq_register((uint8_t)vector, handler)) {
        (void)irq_free_vector((uint8_t)vector);
        return false;
    }

    if (device->pci->msix.present &&
        pci_msix_enable(device->pci, (uint8_t)vector, apic_local_id())) {
        device->irq_vector = (uint8_t)vector;
        device->msix = true;
        if (device->modern) {
            virtio_common_write16(device, VIRTIO_PCI_COMMON_MSIX,
                                  VIRTIO_MSI_NO_VECTOR);
        } else {
            outw((uint16_t)(device->io_base + VIRTIO_LEGACY_MSI_CONFIG),
                 VIRTIO_MSI_NO_VECTOR);
            for (uint32_t i = 0; i < VIRTIO_MAX_QUEUES; i++) {
                struct virtio_queue *queue = device->queue_refs[i];

                if (queue == NULL || !queue->active) {
                    continue;
                }
                outw((uint16_t)(device->io_base +
                                VIRTIO_LEGACY_QUEUE_SELECT),
                     queue->index);
                outw((uint16_t)(device->io_base + VIRTIO_LEGACY_MSI_QUEUE),
                     0);
            }
        }
        return true;
    }
    if (device->pci->msi.present &&
        pci_msi_enable(device->pci, (uint8_t)vector, apic_local_id())) {
        device->irq_vector = (uint8_t)vector;
        device->msix = false;
        return true;
    }

    (void)irq_unregister((uint8_t)vector, handler);
    (void)irq_free_vector((uint8_t)vector);
    return false;
}

void virtio_legacy_disable_msi(struct virtio_device *device)
{
    if (device == NULL) {
        return;
    }
    pci_msi_disable(device->pci);
    if (device->irq_vector != 0) {
        (void)irq_free_vector(device->irq_vector);
        device->irq_vector = 0;
    }
    device->msix = false;
}

uint16_t virtio_queue_alloc_desc(struct virtio_queue *queue)
{
    uint16_t head;

    if (queue == NULL || !queue->active || queue->free_count == 0) {
        return 0xFFFFu;
    }
    head = queue->free_head;
    queue->free_head = queue->descriptors[head].next;
    queue->free_count--;
    queue->descriptors[head].next = 0xFFFFu;
    queue->descriptors[head].flags = 0;
    queue->descriptors[head].length = 0;
    queue->descriptors[head].address = 0;
    return head;
}

void virtio_queue_free_chain(struct virtio_queue *queue, uint16_t head)
{
    uint16_t current = head;

    if (queue == NULL || !queue->active) {
        return;
    }
    while (current != 0xFFFFu) {
        uint16_t next = queue->descriptors[current].next;

        queue->descriptors[current].next = queue->free_head;
        queue->free_head = current;
        queue->free_count++;
        current = next;
    }
}

bool virtio_queue_submit(struct virtio_device *device,
                         struct virtio_queue *queue, uint16_t head)
{
    if (device == NULL || queue == NULL || !queue->active ||
        head >= queue->size) {
        return false;
    }
    queue->available->ring[queue->available->index % queue->size] = head;
    memory_barrier();
    queue->available->index++;
    memory_barrier();
    virtio_legacy_notify(device, queue);
    return true;
}

bool virtio_queue_repost(struct virtio_device *device,
                         struct virtio_queue *queue, uint16_t head)
{
    return virtio_queue_submit(device, queue, head);
}

bool virtio_queue_pop_used(struct virtio_queue *queue, uint32_t *id,
                           uint32_t *length)
{
    struct virtio_used_element element;

    if (queue == NULL || !queue->active || id == NULL || length == NULL ||
        queue->last_used == queue->used->index) {
        return false;
    }
    element = queue->used->ring[queue->last_used % queue->size];
    queue->last_used++;
    *id = element.id;
    *length = element.length;
    return true;
}
