#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/block.h>
#include <kernel/display.h>
#include <kernel/dma.h>
#include <kernel/driver.h>
#include <kernel/fb.h>
#include <kernel/io.h>
#include <kernel/iommu.h>
#include <kernel/irq.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m8_tests.h>
#include <kernel/paging.h>
#include <kernel/pci.h>
#include <kernel/string.h>
#include <kernel/timer.h>
#include <kernel/virtio_blk.h>
#include <kernel/virtio_input.h>
#include <kernel/virtio_net.h>

static struct pci_device *m8_find_virtio(uint16_t legacy, uint16_t modern)
{
    struct pci_device *device = pci_find(0x1AF4u, legacy);

    if (device == NULL) {
        device = pci_find(0x1AF4u, modern);
    }
    return device;
}

static struct pci_device *m8_find_display(void)
{
    for (uint32_t i = 0; i < pci_count(); i++) {
        struct pci_device *device = pci_get(i);

        if (device != NULL && device->class_code == 0x03u) {
            return device;
        }
    }
    return NULL;
}

static void m8_fill_pattern(uint8_t *buffer, size_t length, uint8_t seed)
{
    for (size_t i = 0; i < length; i++) {
        buffer[i] = (uint8_t)(seed + i * 37u);
    }
}

void m8_test_pci_enum(void)
{
    struct pci_device *blk;
    struct pci_device *net;
    struct pci_device *input;
    struct pci_device *display;

    pci_init();
    KTEST_ASSERT(pci_count() >= 5);

    blk = m8_find_virtio(0x1001u, 0x1042u);
    net = m8_find_virtio(0x1000u, 0x1041u);
    input = m8_find_virtio(0x1012u, 0x1052u);
    display = m8_find_display();
    KTEST_ASSERT(blk != NULL);
    KTEST_ASSERT(net != NULL);
    KTEST_ASSERT(input != NULL);
    KTEST_ASSERT(display != NULL);
    KTEST_ASSERT(blk->vendor_id == 0x1AF4u);
    KTEST_ASSERT(net->vendor_id == 0x1AF4u);
    KTEST_ASSERT(input->vendor_id == 0x1AF4u);

    pr_info("m8: pci devices=%u ecam=%u blk=%04x:%04x net=%04x:%04x input=%04x:%04x",
            (unsigned int)pci_count(), pci_ecam_available() ? 1u : 0u,
            blk->vendor_id, blk->device_id, net->vendor_id, net->device_id,
            input->vendor_id, input->device_id);
}

void m8_test_pci_ecam(void)
{
    struct pci_device *device;

    pci_init();
    KTEST_ASSERT(pci_ecam_available());
    device = pci_get(0);
    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(pci_config_read32(device, 0x00u) ==
                 pci_config_read32_legacy(device, 0x00u));
    KTEST_ASSERT(pci_config_read32(device, 0x08u) ==
                 pci_config_read32_legacy(device, 0x08u));
    KTEST_ASSERT(pci_config_read32(device, 0x10u) ==
                 pci_config_read32_legacy(device, 0x10u));
    KTEST_ASSERT(pci_config_read16(device, 0x00u) != 0xFFFFu);
}

void m8_test_pci_bars(void)
{
    struct pci_device *blk;
    struct pci_device *display;
    const struct fb_info *fb;
    volatile void *mapped = NULL;
    uint64_t mapped_size = 0;
    uint64_t framebuffer_physical;
    uint64_t framebuffer_size;
    bool found_bar = false;

    pci_init();
    blk = m8_find_virtio(0x1001u, 0x1042u);
    KTEST_ASSERT(blk != NULL);
    KTEST_ASSERT(blk->bars[0].present);
    KTEST_ASSERT(blk->bars[0].is_io);
    KTEST_ASSERT(blk->bars[0].address != 0);
    KTEST_ASSERT(blk->bars[0].size >= 0x14u);
    KTEST_ASSERT(blk->bars[4].present);
    KTEST_ASSERT(!blk->bars[4].is_io);
    KTEST_ASSERT(blk->bars[4].size >= 0x1000u);
    KTEST_ASSERT(pci_map_bar(blk, 4, &mapped, &mapped_size));
    KTEST_ASSERT(mapped != NULL);
    KTEST_ASSERT(mapped_size >= blk->bars[4].size);

    display = m8_find_display();
    fb = fb_get_info();
    KTEST_ASSERT(display != NULL);
    KTEST_ASSERT(fb != NULL);
    KTEST_ASSERT(fb->address != NULL);
    framebuffer_physical = paging_virt_to_phys((uint64_t)fb->address);
    framebuffer_size = fb->pitch * fb->height;
    for (uint8_t i = 0; i < PCI_MAX_BARS; i++) {
        const struct pci_bar *bar = &display->bars[i];

        if (bar->present && !bar->is_io && bar->address != 0 &&
            framebuffer_physical >= bar->address &&
            framebuffer_size <= bar->size &&
            framebuffer_physical - bar->address <=
                bar->size - framebuffer_size) {
            found_bar = true;
            KTEST_ASSERT(pci_map_bar(display, i, &mapped, &mapped_size));
            break;
        }
    }
    KTEST_ASSERT(found_bar);
    pr_info("m8: bars blk_io=%llu blk_mmio=%llu fb=0x%llx",
            (unsigned long long)blk->bars[0].size,
            (unsigned long long)blk->bars[4].size,
            (unsigned long long)framebuffer_physical);
}

void m8_test_irq_vectors(void)
{
    int vectors[8];

    for (uint32_t i = 0; i < ARRAY_SIZE(vectors); i++) {
        vectors[i] = irq_alloc_vector();
        KTEST_ASSERT(vectors[i] >= (int)IRQ_ALLOC_FIRST);
        KTEST_ASSERT(vectors[i] <= (int)IRQ_ALLOC_LAST);
        KTEST_ASSERT(irq_vector_is_allocated((uint8_t)vectors[i]));
        for (uint32_t j = 0; j < i; j++) {
            KTEST_ASSERT(vectors[i] != vectors[j]);
        }
    }
    for (uint32_t i = 0; i < ARRAY_SIZE(vectors); i++) {
        KTEST_ASSERT(irq_free_vector((uint8_t)vectors[i]));
        KTEST_ASSERT(!irq_vector_is_allocated((uint8_t)vectors[i]));
        KTEST_ASSERT(!irq_free_vector((uint8_t)vectors[i]));
    }
    KTEST_ASSERT(!irq_free_vector(0));
}

void m8_test_dma(void)
{
    void *first;
    void *second;
    uint64_t first_physical = 0;
    uint64_t second_physical = 0;
    uint64_t reported_physical = 0;
    size_t reported_size = 0;
    uint8_t *bytes;
    uint8_t *blocks[8];
    uint64_t block_physical[8];

    dma_init();
    KTEST_ASSERT(dma_region_count() == 0);
    first = dma_alloc_coherent(4096, &first_physical);
    KTEST_ASSERT(first != NULL);
    KTEST_ASSERT(first_physical != 0);
    KTEST_ASSERT((first_physical & 0xFFFu) == 0);
    bytes = first;
    for (size_t i = 0; i < 4096; i++) {
        KTEST_ASSERT(bytes[i] == 0);
    }
    bytes[0] = 0x5A;
    bytes[4095] = 0xA5;
    KTEST_ASSERT(dma_region_info(first, &reported_physical, &reported_size));
    KTEST_ASSERT(reported_physical == first_physical);
    KTEST_ASSERT(reported_size == 4096);

    second = dma_alloc_coherent(8192, &second_physical);
    KTEST_ASSERT(second != NULL);
    KTEST_ASSERT(second_physical != 0);
    KTEST_ASSERT(second != first);
    KTEST_ASSERT(second_physical != first_physical);
    KTEST_ASSERT(dma_region_count() == 2);
    KTEST_ASSERT(dma_free_coherent(first, 4096));
    KTEST_ASSERT(dma_free_coherent(second, 8192));
    KTEST_ASSERT(dma_region_count() == 0);

    for (uint32_t i = 0; i < ARRAY_SIZE(blocks); i++) {
        blocks[i] = dma_alloc_coherent(4096, &block_physical[i]);
        KTEST_ASSERT(blocks[i] != NULL);
        KTEST_ASSERT(block_physical[i] != 0);
        m8_fill_pattern(blocks[i], 4096, (uint8_t)i);
    }
    KTEST_ASSERT(dma_region_count() == ARRAY_SIZE(blocks));
    for (uint32_t i = 0; i < ARRAY_SIZE(blocks); i++) {
        KTEST_ASSERT(dma_free_coherent(blocks[i], 4096));
    }
    KTEST_ASSERT(dma_region_count() == 0);
    pr_info("m8: dma regions=%u", (unsigned int)dma_region_count());
}

void m8_test_driver_core(void)
{
    struct pci_device *blk;

    KTEST_ASSERT(driver_init());
    KTEST_ASSERT(pci_driver_count() >= 4);
    KTEST_ASSERT(driver_bound_count() >= 4);
    blk = m8_find_virtio(0x1001u, 0x1042u);
    KTEST_ASSERT(blk != NULL);
    KTEST_ASSERT(blk->driver != NULL);
    KTEST_ASSERT(strcmp(pci_driver_name(blk), "virtio-blk") == 0);
    KTEST_ASSERT(block_find("vda") != NULL);

    KTEST_ASSERT(pci_unbind_device(blk));
    KTEST_ASSERT(blk->driver == NULL);
    KTEST_ASSERT(block_find("vda") == NULL);
    KTEST_ASSERT(pci_bind_device(blk));
    KTEST_ASSERT(strcmp(pci_driver_name(blk), "virtio-blk") == 0);
    KTEST_ASSERT(block_find("vda") != NULL);
    KTEST_ASSERT(driver_bound_count() >= 4);
    pr_info("m8: drivers registered=%u bound=%u",
            (unsigned int)pci_driver_count(),
            (unsigned int)driver_bound_count());
}

void m8_test_msix(void)
{
    struct pci_device *blk;
    volatile void *mapped = NULL;
    uint64_t mapped_size = 0;
    volatile uint32_t *table;

    blk = m8_find_virtio(0x1001u, 0x1042u);
    KTEST_ASSERT(blk != NULL);
    KTEST_ASSERT(blk->msix.present);
    KTEST_ASSERT(blk->msix.table_size >= 1);
    KTEST_ASSERT(blk->msix.table_bar < PCI_MAX_BARS);
    KTEST_ASSERT(pci_msi_enabled(blk));
    KTEST_ASSERT(blk->msix_enabled);
    KTEST_ASSERT(pci_map_bar(blk, blk->msix.table_bar, &mapped,
                             &mapped_size));
    KTEST_ASSERT(mapped != NULL);
    KTEST_ASSERT(blk->msix.table_offset <= mapped_size);
    KTEST_ASSERT((uint64_t)blk->msix.table_size * 16u <=
                 mapped_size - blk->msix.table_offset);
    table = (volatile uint32_t *)((volatile uint8_t *)mapped +
                                  blk->msix.table_offset);
    if (iommu_ir_enabled()) {
        /* Interrupt remapping encodes the IRTE handle in the address. */
        KTEST_ASSERT(blk->irte_handle >= 0);
        KTEST_ASSERT(table[0] == (0xFEE00000u |
                                  ((uint32_t)blk->irte_handle << 5) |
                                  (1u << 4)));
        KTEST_ASSERT(table[2] == 0);
    } else {
        KTEST_ASSERT(table[2] != 0);
    }
    KTEST_ASSERT((table[3] & 1u) == 0);
    pr_info("m8: msix entries=%u bar=%u vector=%u ir=%u",
            blk->msix.table_size, blk->msix.table_bar, table[2],
            iommu_ir_enabled() ? 1u : 0u);
}

void m8_test_virtio_blk(void)
{
    struct block_device *device = block_find("vda");
    uint8_t original[BLOCK_SECTOR_SIZE];
    uint8_t pattern[BLOCK_SECTOR_SIZE];
    uint8_t readback[BLOCK_SECTOR_SIZE];
    uint64_t irq_before;
    uint64_t deadline;
    bool wrote;
    bool read;

    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(device->sectors > 0);
    KTEST_ASSERT(block_read(device, 0, 1, original));
    m8_fill_pattern(pattern, sizeof(pattern), 0x31);
    memset(readback, 0, sizeof(readback));

    irq_before = virtio_blk_irq_count();
    interrupts_enable();
    wrote = block_write(device, 0, 1, pattern);
    read = block_read(device, 0, 1, readback);
    deadline = timer_ticks() + 50u;
    while (virtio_blk_irq_count() == irq_before &&
           timer_ticks() < deadline) {
        cpu_relax();
    }
    interrupts_disable();

    KTEST_ASSERT(wrote);
    KTEST_ASSERT(read);
    KTEST_ASSERT(memcmp(pattern, readback, sizeof(pattern)) == 0);
    KTEST_ASSERT(virtio_blk_irq_count() > irq_before);
    KTEST_ASSERT(block_write(device, 0, 1, original));
    pr_info("m8: virtio-blk sectors=%llu irq=%llu",
            (unsigned long long)device->sectors,
            (unsigned long long)virtio_blk_irq_count());
}

void m8_test_virtio_blk_recover(void)
{
    struct pci_device *blk = m8_find_virtio(0x1001u, 0x1042u);
    struct block_device *device;
    uint8_t original[BLOCK_SECTOR_SIZE];
    uint8_t pattern[BLOCK_SECTOR_SIZE];
    uint8_t readback[BLOCK_SECTOR_SIZE];
    uint64_t irq_before;
    uint64_t deadline;

    KTEST_ASSERT(blk != NULL);
    device = block_find("vda");
    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(block_read(device, 0, 1, original));
    m8_fill_pattern(pattern, sizeof(pattern), 0x77);
    KTEST_ASSERT(block_write(device, 0, 1, pattern));

    KTEST_ASSERT(pci_unbind_device(blk));
    KTEST_ASSERT(block_find("vda") == NULL);
    KTEST_ASSERT(pci_bind_device(blk));
    device = block_find("vda");
    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(block_read(device, 0, 1, readback));
    KTEST_ASSERT(memcmp(pattern, readback, sizeof(pattern)) == 0);

    irq_before = virtio_blk_irq_count();
    interrupts_enable();
    KTEST_ASSERT(block_read(device, 0, 1, readback));
    deadline = timer_ticks() + 50u;
    while (virtio_blk_irq_count() == irq_before &&
           timer_ticks() < deadline) {
        cpu_relax();
    }
    interrupts_disable();
    KTEST_ASSERT(virtio_blk_irq_count() > irq_before);
    KTEST_ASSERT(block_write(device, 0, 1, original));
    pr_info("m8: virtio-blk rebind preserved data and irq=%llu",
            (unsigned long long)virtio_blk_irq_count());
}

void m8_test_virtio_input(void)
{
    struct virtio_input_event event;
    uint64_t irq_before;
    uint64_t deadline;
    bool got_key = false;

    KTEST_ASSERT(virtio_input_count() >= 1);
    KTEST_ASSERT(virtio_input_key_a_supported(0));
    irq_before = virtio_input_irq_count();
    pr_info("m8: input waiting");

    interrupts_enable();
    deadline = timer_ticks() + 500u;
    while (timer_ticks() < deadline && !got_key) {
        while (virtio_input_poll(0, &event)) {
            if (event.type == VIRTIO_INPUT_EV_KEY &&
                event.code == VIRTIO_INPUT_KEY_A && event.value == 1u) {
                got_key = true;
                break;
            }
        }
        if (!got_key) {
            cpu_relax();
        }
    }
    deadline = timer_ticks() + 50u;
    while (virtio_input_irq_count() == irq_before &&
           timer_ticks() < deadline) {
        cpu_relax();
    }
    interrupts_disable();

    KTEST_ASSERT(got_key);
    KTEST_ASSERT(virtio_input_irq_count() > irq_before);
    pr_info("m8: virtio-input key_a=%u irq=%llu",
            got_key ? 1u : 0u,
            (unsigned long long)virtio_input_irq_count());
}

void m8_test_virtio_net(void)
{
    const uint8_t *mac = virtio_net_mac(0);
    uint8_t frame[64];
    uint8_t reply[128];
    uint64_t irq_before;
    uint64_t deadline;
    long length = -1;
    bool sent = false;
    bool got_reply = false;
    uint32_t ignored = 0;

    KTEST_ASSERT(virtio_net_count() >= 1);
    KTEST_ASSERT(mac != NULL);
    memset(frame, 0, sizeof(frame));
    memset(frame, 0xFF, 6);
    memcpy(frame + 6, mac, 6);
    frame[12] = 0x08;
    frame[13] = 0x06;
    frame[14] = 0x00;
    frame[15] = 0x01;
    frame[16] = 0x08;
    frame[17] = 0x00;
    frame[18] = 0x06;
    frame[19] = 0x04;
    frame[20] = 0x00;
    frame[21] = 0x01;
    memcpy(frame + 22, mac, 6);
    frame[28] = 10;
    frame[29] = 0;
    frame[30] = 2;
    frame[31] = 15;
    frame[38] = 10;
    frame[39] = 0;
    frame[40] = 2;
    frame[41] = 2;

    irq_before = virtio_net_irq_count();
    interrupts_enable();
    for (uint32_t attempt = 0; attempt < 3u && !got_reply; attempt++) {
        if (!virtio_net_send(0, frame, 42)) {
            continue;
        }
        sent = true;
        deadline = timer_ticks() + 100u;
        while (timer_ticks() < deadline && !got_reply) {
            memset(reply, 0, sizeof(reply));
            length = virtio_net_receive(0, reply, sizeof(reply), 1000u);
            if (length < 0) {
                cpu_relax();
                continue;
            }
            if (length >= 42 && reply[12] == 0x08 &&
                reply[13] == 0x06 && reply[20] == 0x00 &&
                reply[21] == 0x02 && reply[28] == 10 && reply[29] == 0 &&
                reply[30] == 2 && reply[31] == 2) {
                got_reply = true;
                break;
            }
            ignored++;
            if (ignored <= 4u) {
                pr_info("m8: virtio-net ignored frame length=%ld head=%02x:%02x:%02x:%02x:%02x:%02x:%02x:%02x:%02x:%02x:%02x:%02x:%02x:%02x",
                        length, reply[0], reply[1], reply[2], reply[3],
                        reply[4], reply[5], reply[6], reply[7], reply[8],
                        reply[9], reply[10], reply[11], reply[12],
                        reply[13]);
            }
        }
    }
    deadline = timer_ticks() + 50u;
    while (virtio_net_irq_count() == irq_before &&
           timer_ticks() < deadline) {
        cpu_relax();
    }
    interrupts_disable();

    KTEST_ASSERT(sent);
    KTEST_ASSERT(got_reply);
    KTEST_ASSERT(length >= 42);
    KTEST_ASSERT(reply[12] == 0x08 && reply[13] == 0x06);
    KTEST_ASSERT(reply[20] == 0x00 && reply[21] == 0x02);
    KTEST_ASSERT(reply[28] == 10 && reply[29] == 0 &&
                 reply[30] == 2 && reply[31] == 2);
    KTEST_ASSERT(virtio_net_irq_count() > irq_before);
    pr_info("m8: virtio-net mac=%02x:%02x:%02x:%02x:%02x:%02x arp_reply=%ld irq=%llu",
            mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], length,
            (unsigned long long)virtio_net_irq_count());
}

void m8_test_display(void)
{
    struct display_device *display = display_get(0);
    const struct fb_info *fb = fb_get_info();
    uint64_t framebuffer_physical;

    KTEST_ASSERT(display_count() >= 1);
    KTEST_ASSERT(display != NULL);
    KTEST_ASSERT(fb != NULL);
    KTEST_ASSERT(display->pci != NULL);
    KTEST_ASSERT(display->pci->driver != NULL);
    KTEST_ASSERT(strcmp(pci_driver_name(display->pci), "framebuffer") == 0);
    framebuffer_physical = paging_virt_to_phys((uint64_t)fb->address);
    KTEST_ASSERT(display->framebuffer_physical == framebuffer_physical);
    KTEST_ASSERT(display->width == fb->width);
    KTEST_ASSERT(display->height == fb->height);
    KTEST_ASSERT(display->pitch == fb->pitch);
    KTEST_ASSERT(display->bpp == fb->bpp);
    pr_info("m8: display %llux%llu bpp=%u phys=0x%llx",
            (unsigned long long)display->width,
            (unsigned long long)display->height, display->bpp,
            (unsigned long long)display->framebuffer_physical);
}
