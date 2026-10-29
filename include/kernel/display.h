#ifndef KERNEL_DISPLAY_H
#define KERNEL_DISPLAY_H

#include <stdbool.h>
#include <stdint.h>

#include <kernel/pci.h>

#define DISPLAY_MAX_DEVICES 4u

struct display_device {
    bool used;
    const char *name;
    struct pci_device *pci;
    uint64_t framebuffer_physical;
    uint64_t width;
    uint64_t height;
    uint64_t pitch;
    uint16_t bpp;
};

bool display_init(void);
uint32_t display_count(void);
struct display_device *display_get(uint32_t index);
void display_report(void);

#endif /* KERNEL_DISPLAY_H */
