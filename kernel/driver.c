#include <stdbool.h>
#include <stdint.h>

#include <kernel/block.h>
#include <kernel/display.h>
#include <kernel/dma.h>
#include <kernel/driver.h>
#include <kernel/log.h>
#include <kernel/pci.h>
#include <kernel/virtio_blk.h>
#include <kernel/virtio_input.h>
#include <kernel/virtio_net.h>

static bool initialized;

bool driver_init(void)
{
    uint32_t bound;

    if (initialized) {
        return true;
    }

    pci_init();
    dma_init();
    block_init();
    if (!virtio_blk_init() || !virtio_net_init() || !virtio_input_init() ||
        !display_init()) {
        return false;
    }
    bound = pci_bind_all();
    initialized = true;
    pr_info("driver: registered=%u bound=%u",
            (unsigned int)pci_driver_count(), (unsigned int)bound);
    return true;
}

uint32_t driver_bound_count(void)
{
    uint32_t count = 0;

    for (uint32_t i = 0; i < pci_count(); i++) {
        const struct pci_device *device = pci_get(i);

        if (device != NULL && device->driver != NULL) {
            count++;
        }
    }
    return count;
}

void driver_report(void)
{
    pr_info("driver: registered=%u bound=%u",
            (unsigned int)pci_driver_count(),
            (unsigned int)driver_bound_count());
}
