#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/display.h>
#include <kernel/fb.h>
#include <kernel/log.h>
#include <kernel/paging.h>
#include <kernel/pci.h>
#include <kernel/string.h>

static struct display_device displays[DISPLAY_MAX_DEVICES];
static bool initialized;

static bool display_match(const struct pci_device *pci)
{
    return pci != NULL && pci->class_code == 0x03u;
}

static struct display_device *display_alloc(void)
{
    for (uint32_t i = 0; i < DISPLAY_MAX_DEVICES; i++) {
        if (!displays[i].used) {
            return &displays[i];
        }
    }
    return NULL;
}

static bool display_probe(struct pci_device *pci)
{
    const struct fb_info *fb = fb_get_info();
    struct display_device *display;
    uint64_t framebuffer_physical;
    uint64_t framebuffer_size;
    volatile void *mapped;
    uint64_t mapped_size;
    uint8_t bar_index = PCI_MAX_BARS;

    if (fb == NULL || fb->address == NULL || fb->width == 0 ||
        fb->height == 0 || fb->pitch == 0) {
        return false;
    }
    framebuffer_physical = paging_virt_to_phys((uint64_t)fb->address);
    if (framebuffer_physical == 0) {
        return false;
    }
    framebuffer_size = fb->pitch * fb->height;

    for (uint8_t i = 0; i < PCI_MAX_BARS; i++) {
        const struct pci_bar *bar = &pci->bars[i];

        if (!bar->present || bar->is_io || bar->address == 0 ||
            bar->size == 0 || framebuffer_physical < bar->address) {
            continue;
        }
        if (framebuffer_size <= bar->size &&
            framebuffer_physical - bar->address <=
                bar->size - framebuffer_size) {
            bar_index = i;
            break;
        }
    }
    if (bar_index == PCI_MAX_BARS) {
        return false;
    }
    if (!pci_map_bar(pci, bar_index, &mapped, &mapped_size)) {
        return false;
    }
    (void)mapped;
    (void)mapped_size;

    display = display_alloc();
    if (display == NULL) {
        return false;
    }
    memset(display, 0, sizeof(*display));
    display->used = true;
    display->name = "vga0";
    display->pci = pci;
    display->framebuffer_physical = framebuffer_physical;
    display->width = fb->width;
    display->height = fb->height;
    display->pitch = fb->pitch;
    display->bpp = fb->bpp;
    pci->driver_data = display;

    pr_info("display: %s %llux%llu pitch=%llu bpp=%u bar=%u phys=0x%llx",
            display->name, (unsigned long long)display->width,
            (unsigned long long)display->height,
            (unsigned long long)display->pitch, display->bpp, bar_index,
            (unsigned long long)display->framebuffer_physical);
    return true;
}

static void display_remove(struct pci_device *pci)
{
    struct display_device *display;

    if (pci == NULL) {
        return;
    }
    display = pci->driver_data;
    if (display != NULL) {
        memset(display, 0, sizeof(*display));
    }
    pci->driver_data = NULL;
}

static const struct pci_driver display_driver = {
    .name = "framebuffer",
    .match = display_match,
    .probe = display_probe,
    .remove = display_remove,
};

bool display_init(void)
{
    if (initialized) {
        return true;
    }
    initialized = pci_register_driver(&display_driver);
    return initialized;
}

uint32_t display_count(void)
{
    uint32_t count = 0;

    for (uint32_t i = 0; i < DISPLAY_MAX_DEVICES; i++) {
        if (displays[i].used) {
            count++;
        }
    }
    return count;
}

struct display_device *display_get(uint32_t index)
{
    uint32_t seen = 0;

    for (uint32_t i = 0; i < DISPLAY_MAX_DEVICES; i++) {
        if (!displays[i].used) {
            continue;
        }
        if (seen == index) {
            return &displays[i];
        }
        seen++;
    }
    return NULL;
}

void display_report(void)
{
    pr_info("display: devices=%u", (unsigned int)display_count());
    for (uint32_t i = 0; i < display_count(); i++) {
        const struct display_device *display = display_get(i);

        pr_info("display: [%u] %s %llux%llu bpp=%u", i, display->name,
                (unsigned long long)display->width,
                (unsigned long long)display->height, display->bpp);
    }
}
