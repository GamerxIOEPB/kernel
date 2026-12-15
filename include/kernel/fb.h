#ifndef KERNEL_FB_H
#define KERNEL_FB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FB_FONT_WIDTH  8u
#define FB_FONT_HEIGHT 8u

#define FB_COLOR_BLACK 0x00000000u
#define FB_COLOR_WHITE 0x00FFFFFFu
#define FB_COLOR_GREEN 0x0000FF00u

struct fb_info {
    volatile uint8_t *address;
    uint64_t width;
    uint64_t height;
    uint64_t pitch;
    uint16_t bpp;
    uint8_t memory_model;
    uint8_t red_mask_size;
    uint8_t red_mask_shift;
    uint8_t green_mask_size;
    uint8_t green_mask_shift;
    uint8_t blue_mask_size;
    uint8_t blue_mask_shift;
    unsigned int scale;
    uint64_t columns;
    uint64_t rows;
    uint64_t cursor_column;
    uint64_t cursor_row;
};

bool fb_console_init(void);
bool fb_console_ready(void);
const struct fb_info *fb_get_info(void);

/*
 * Serial-only scopes temporarily suppress framebuffer mirroring. The coverage
 * dump is megabytes of transport text; repainting and scrolling the console
 * for every line dominates the dump time and serves no diagnostic purpose.
 */
void fb_console_suspend(void);
void fb_console_resume(void);

void fb_console_write(const char *text, size_t length);
void fb_console_putc(char character);
void fb_console_clear(void);
void fb_console_get_cursor(uint64_t *column, uint64_t *row);

void fb_put_pixel(uint64_t x, uint64_t y, uint32_t rgb);
uint32_t fb_read_pixel(uint64_t x, uint64_t y);
void fb_fill_rect(uint64_t x, uint64_t y, uint64_t width, uint64_t height,
                  uint32_t rgb);
void fb_draw_glyph(uint64_t x, uint64_t y, unsigned char character,
                   uint32_t foreground, uint32_t background,
                   unsigned int scale);

#endif /* KERNEL_FB_H */
