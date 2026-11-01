#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/compiler.h>
#include <kernel/cpu.h>
#include <kernel/dma.h>
#include <kernel/e1000.h>
#include <kernel/io.h>
#include <kernel/log.h>
#include <kernel/net.h>
#include <kernel/pci.h>
#include <kernel/string.h>

#define E1000_VENDOR 0x8086u
#define E1000_DEVICE_82540 0x100Eu
#define E1000_MAX_DEVICES 4u
#define E1000_RING_COUNT 16u
#define E1000_BUFFER_SIZE 2048u
#define E1000_RING_BYTES 4096u

#define E1000_CTRL  0x0000u
#define E1000_STATUS 0x0008u
#define E1000_ICR   0x00C0u
#define E1000_IMS   0x00D0u
#define E1000_IMC   0x00D8u
#define E1000_RCTL  0x0100u
#define E1000_TCTL  0x0400u
#define E1000_TIPG  0x0410u
#define E1000_RDBAL 0x2800u
#define E1000_RDBAH 0x2804u
#define E1000_RDLEN 0x2808u
#define E1000_RDH   0x2810u
#define E1000_RDT   0x2818u
#define E1000_TDBAL 0x3800u
#define E1000_TDBAH 0x3804u
#define E1000_TDLEN 0x3808u
#define E1000_TDH   0x3810u
#define E1000_TDT   0x3818u
#define E1000_RAL0  0x5400u
#define E1000_RAH0  0x5404u

#define E1000_CTRL_RST 0x04000000u
#define E1000_RCTL_EN 0x00000002u
#define E1000_RCTL_SBP 0x00000004u
#define E1000_RCTL_UPE 0x00000008u
#define E1000_RCTL_MPE 0x00000010u
#define E1000_RCTL_BAM 0x00008000u
#define E1000_RCTL_SECRC 0x04000000u
#define E1000_TCTL_EN 0x00000002u
#define E1000_TCTL_PSP 0x00000008u
#define E1000_TCTL_CT 0x00000010u
#define E1000_TXD_CMD_EOP 0x01u
#define E1000_TXD_CMD_IFCS 0x02u
#define E1000_TXD_CMD_RS 0x08u
#define E1000_TXD_STAT_DD 0x01u
#define E1000_RXD_STAT_DD 0x01u
#define E1000_RXD_STAT_EOP 0x02u

struct e1000_rx_descriptor {
    uint64_t buffer;
    uint16_t length;
    uint16_t checksum;
    uint8_t status;
    uint8_t errors;
    uint16_t special;
} KERNEL_PACKED;

struct e1000_tx_descriptor {
    uint64_t buffer;
    uint16_t length;
    uint8_t checksum_offset;
    uint8_t command;
    uint8_t status;
    uint8_t checksum_start;
    uint16_t special;
} KERNEL_PACKED;

struct e1000_device {
    bool used;
    struct pci_device *pci;
    struct net_device *net;
    volatile uint32_t *mmio;
    uint64_t mmio_size;
    uint8_t mac[6];

    struct e1000_rx_descriptor *rx_ring;
    uint64_t rx_ring_physical;
    void *rx_buffers;
    uint64_t rx_buffers_physical;
    uint32_t rx_current;

    struct e1000_tx_descriptor *tx_ring;
    uint64_t tx_ring_physical;
    void *tx_buffers;
    uint64_t tx_buffers_physical;
    uint32_t tx_tail;
    uint64_t tx_errors;
};

static struct e1000_device devices[E1000_MAX_DEVICES];
static bool initialized;

static uint32_t e1000_read(struct e1000_device *device, uint32_t offset)
{
    return device->mmio[offset / sizeof(uint32_t)];
}

static void e1000_write(struct e1000_device *device, uint32_t offset,
                        uint32_t value)
{
    device->mmio[offset / sizeof(uint32_t)] = value;
    __asm__ volatile("mfence" : : : "memory");
}

static bool e1000_wait_clear(struct e1000_device *device, uint32_t offset,
                             uint32_t mask, uint32_t timeout_ms)
{
    uint32_t deadline = net_now_ms() + timeout_ms;

    while ((e1000_read(device, offset) & mask) != 0) {
        if ((int32_t)(net_now_ms() - deadline) >= 0) {
            return false;
        }
        cpu_relax();
    }
    return true;
}

static void e1000_reset(struct e1000_device *device)
{
    e1000_write(device, E1000_IMC, 0xFFFFFFFFu);
    e1000_write(device, E1000_CTRL, E1000_CTRL_RST);
    (void)e1000_wait_clear(device, E1000_CTRL, E1000_CTRL_RST, 200u);
    (void)e1000_read(device, E1000_ICR);
}

static void e1000_read_mac(struct e1000_device *device)
{
    uint32_t low = e1000_read(device, E1000_RAL0);
    uint32_t high = e1000_read(device, E1000_RAH0);
    bool valid = (low != 0 || (high & 0xFFFFu) != 0) &&
                 (low & 1u) == 0;

    if (!valid) {
        uint32_t seed = (uint32_t)device->pci->address.bus << 16 |
                        (uint32_t)device->pci->address.slot << 8 |
                        device->pci->address.function;
        low = 0x02000000u | (seed & 0x00FFFFFFu);
        high = 0;
    }
    device->mac[0] = (uint8_t)(low & 0xFFu);
    device->mac[1] = (uint8_t)((low >> 8) & 0xFFu);
    device->mac[2] = (uint8_t)((low >> 16) & 0xFFu);
    device->mac[3] = (uint8_t)((low >> 24) & 0xFFu);
    device->mac[4] = (uint8_t)(high & 0xFFu);
    device->mac[5] = (uint8_t)((high >> 8) & 0xFFu);
}

static bool e1000_setup_rings(struct e1000_device *device)
{
    device->rx_ring = dma_alloc_coherent(E1000_RING_BYTES,
                                         &device->rx_ring_physical);
    device->tx_ring = dma_alloc_coherent(E1000_RING_BYTES,
                                         &device->tx_ring_physical);
    device->rx_buffers = dma_alloc_coherent(
        E1000_RING_COUNT * E1000_BUFFER_SIZE, &device->rx_buffers_physical);
    device->tx_buffers = dma_alloc_coherent(
        E1000_RING_COUNT * E1000_BUFFER_SIZE, &device->tx_buffers_physical);
    if (device->rx_ring == NULL || device->tx_ring == NULL ||
        device->rx_buffers == NULL || device->tx_buffers == NULL) {
        return false;
    }
    memset(device->rx_ring, 0, E1000_RING_BYTES);
    memset(device->tx_ring, 0, E1000_RING_BYTES);
    for (uint32_t i = 0; i < E1000_RING_COUNT; i++) {
        device->rx_ring[i].buffer =
            device->rx_buffers_physical + i * E1000_BUFFER_SIZE;
        device->tx_ring[i].buffer =
            device->tx_buffers_physical + i * E1000_BUFFER_SIZE;
    }
    return true;
}

static void e1000_program_rings(struct e1000_device *device)
{
    e1000_write(device, E1000_RCTL, 0);
    e1000_write(device, E1000_TCTL, 0);
    e1000_write(device, E1000_RDBAL, (uint32_t)device->rx_ring_physical);
    e1000_write(device, E1000_RDBAH,
                (uint32_t)(device->rx_ring_physical >> 32));
    e1000_write(device, E1000_RDLEN, E1000_RING_BYTES);
    e1000_write(device, E1000_RDH, 0);
    e1000_write(device, E1000_RDT, E1000_RING_COUNT - 1u);
    e1000_write(device, E1000_TDBAL, (uint32_t)device->tx_ring_physical);
    e1000_write(device, E1000_TDBAH,
                (uint32_t)(device->tx_ring_physical >> 32));
    e1000_write(device, E1000_TDLEN, E1000_RING_BYTES);
    e1000_write(device, E1000_TDH, 0);
    e1000_write(device, E1000_TDT, 0);
    e1000_write(device, E1000_TIPG, 0x0060200Au);
    e1000_write(device, E1000_RCTL,
                E1000_RCTL_EN | E1000_RCTL_SBP | E1000_RCTL_UPE |
                    E1000_RCTL_MPE | E1000_RCTL_BAM | E1000_RCTL_SECRC);
    e1000_write(device, E1000_TCTL,
                E1000_TCTL_EN | E1000_TCTL_PSP | E1000_TCTL_CT);
    device->rx_current = 0;
    device->tx_tail = 0;
}

static bool e1000_send_frame(void *context, const void *frame, size_t length)
{
    struct e1000_device *device = context;
    struct e1000_tx_descriptor *descriptor;
    uint32_t index;
    uint32_t next;
    uint32_t deadline;

    if (device == NULL || !device->used || frame == NULL ||
        length < NET_ETH_HEADER || length > E1000_BUFFER_SIZE) {
        return false;
    }
    index = device->tx_tail;
    descriptor = &device->tx_ring[index];
    memcpy((uint8_t *)device->tx_buffers + index * E1000_BUFFER_SIZE, frame,
           length);
    descriptor->buffer =
        device->tx_buffers_physical + index * E1000_BUFFER_SIZE;
    descriptor->length = (uint16_t)length;
    descriptor->checksum_offset = 0;
    descriptor->command = E1000_TXD_CMD_EOP | E1000_TXD_CMD_IFCS |
                          E1000_TXD_CMD_RS;
    descriptor->status = 0;
    descriptor->checksum_start = 0;
    descriptor->special = 0;
    __asm__ volatile("mfence" : : : "memory");
    next = (index + 1u) % E1000_RING_COUNT;
    e1000_write(device, E1000_TDT, next);
    deadline = net_now_ms() + 100u;
    while ((descriptor->status & E1000_TXD_STAT_DD) == 0) {
        if ((int32_t)(net_now_ms() - deadline) >= 0) {
            device->tx_errors++;
            return false;
        }
        cpu_relax();
    }
    descriptor->status = 0;
    device->tx_tail = next;
    return true;
}

static void e1000_poll_frames(void *context)
{
    struct e1000_device *device = context;

    if (device == NULL || !device->used) {
        return;
    }
    for (;;) {
        struct e1000_rx_descriptor *descriptor =
            &device->rx_ring[device->rx_current];
        uint16_t length;

        if ((descriptor->status & E1000_RXD_STAT_DD) == 0) {
            break;
        }
        length = descriptor->length;
        if ((descriptor->status & E1000_RXD_STAT_EOP) != 0 &&
            length >= NET_ETH_HEADER && length <= E1000_BUFFER_SIZE) {
            net_input(device->net,
                      (const uint8_t *)device->rx_buffers +
                          device->rx_current * E1000_BUFFER_SIZE,
                      length);
        } else {
            device->net->rx_dropped++;
        }
        descriptor->status = 0;
        descriptor->length = 0;
        __asm__ volatile("mfence" : : : "memory");
        e1000_write(device, E1000_RDT, device->rx_current);
        device->rx_current = (device->rx_current + 1u) % E1000_RING_COUNT;
    }
}

static bool e1000_match(const struct pci_device *pci)
{
    return pci != NULL && pci->vendor_id == E1000_VENDOR &&
           pci->device_id == E1000_DEVICE_82540;
}

static void e1000_release(struct e1000_device *device)
{
    if (device == NULL) {
        return;
    }
    if (device->used && device->mmio != NULL) {
        e1000_write(device, E1000_RCTL, 0);
        e1000_write(device, E1000_TCTL, 0);
        e1000_write(device, E1000_IMC, 0xFFFFFFFFu);
    }
    if (device->net != NULL) {
        net_unregister_device(device->net);
        device->net = NULL;
    }
    if (device->rx_ring != NULL) {
        (void)dma_free_coherent(device->rx_ring, E1000_RING_BYTES);
    }
    if (device->tx_ring != NULL) {
        (void)dma_free_coherent(device->tx_ring, E1000_RING_BYTES);
    }
    if (device->rx_buffers != NULL) {
        (void)dma_free_coherent(device->rx_buffers,
                                E1000_RING_COUNT * E1000_BUFFER_SIZE);
    }
    if (device->tx_buffers != NULL) {
        (void)dma_free_coherent(device->tx_buffers,
                                E1000_RING_COUNT * E1000_BUFFER_SIZE);
    }
    memset(device, 0, sizeof(*device));
}

static bool e1000_probe(struct pci_device *pci)
{
    struct e1000_device *device = NULL;
    volatile void *mapped = NULL;
    uint64_t mapped_size = 0;
    uint8_t bar = 0;
    bool mapped_ok = false;

    if (pci == NULL) {
        return false;
    }
    for (uint32_t i = 0; i < E1000_MAX_DEVICES; i++) {
        if (!devices[i].used) {
            device = &devices[i];
            break;
        }
    }
    if (device == NULL) {
        return false;
    }
    memset(device, 0, sizeof(*device));
    device->used = true;
    device->pci = pci;

    for (uint8_t i = 0; i < PCI_MAX_BARS; i++) {
        if (pci->bars[i].present && !pci->bars[i].is_io) {
            bar = i;
            mapped_ok = pci_map_bar(pci, bar, &mapped, &mapped_size);
            break;
        }
    }
    if (!mapped_ok || mapped == NULL || mapped_size < 0x6000u) {
        goto fail;
    }
    device->mmio = mapped;
    device->mmio_size = mapped_size;
    if (!pci_enable_device(pci)) {
        goto fail;
    }
    e1000_reset(device);
    e1000_read_mac(device);
    if (!e1000_setup_rings(device)) {
        goto fail;
    }
    e1000_program_rings(device);
    device->net = net_register_device(NULL, "e1000", device->mac, NET_MTU,
                                      NET_DEVICE_FLAG_BROADCAST, device,
                                      e1000_send_frame, e1000_poll_frames);
    if (device->net == NULL) {
        goto fail;
    }
    pci->driver_data = device;
    pr_info("e1000: %s mac=%02x:%02x:%02x:%02x:%02x:%02x mmio=0x%llx rx=%u tx=%u",
            device->net->name, device->mac[0], device->mac[1],
            device->mac[2], device->mac[3], device->mac[4], device->mac[5],
            (unsigned long long)pci->bars[bar].address,
            E1000_RING_COUNT, E1000_RING_COUNT);
    return true;

fail:
    e1000_release(device);
    return false;
}

static void e1000_remove(struct pci_device *pci)
{
    struct e1000_device *device;

    if (pci == NULL) {
        return;
    }
    device = pci->driver_data;
    if (device != NULL) {
        e1000_release(device);
    }
    pci->driver_data = NULL;
}

static const struct pci_driver e1000_driver = {
    .name = "e1000",
    .match = e1000_match,
    .probe = e1000_probe,
    .remove = e1000_remove,
};

bool e1000_init(void)
{
    if (initialized) {
        return true;
    }
    initialized = pci_register_driver(&e1000_driver);
    return initialized;
}

uint32_t e1000_device_count(void)
{
    uint32_t count = 0;

    for (uint32_t i = 0; i < E1000_MAX_DEVICES; i++) {
        if (devices[i].used) {
            count++;
        }
    }
    return count;
}

uint32_t e1000_irq_count(void)
{
    return 0;
}
