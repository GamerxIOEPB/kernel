#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <fonts/font8x8_basic.h>

#include <kernel/boot.h>
#include <kernel/fb.h>
#include <kernel/string.h>

static struct fb_info console;
static bool console_ready;
static bool console_output;

static uint32_t channel_to_mask(uint8_t value, uint8_t size, uint8_t shift)
{
    uint32_t widened = value;

    if (size == 0) {
        return 0;
    }
    if (size < 8) {
        widened >>= (8u - size);
    } else if (size > 8) {
        widened <<= (size - 8u);
    }

    uint32_t mask = (1u << size) - 1u;
    return (widened & mask) << shift;
}

static uint32_t fb_pack_rgb(uint32_t rgb)
{
    uint8_t red = (uint8_t)(rgb >> 16);
    uint8_t green = (uint8_t)(rgb >> 8);
    uint8_t blue = (uint8_t)rgb;

    return channel_to_mask(red, console.red_mask_size, console.red_mask_shift) |
           channel_to_mask(green, console.green_mask_size, console.green_mask_shift) |
           channel_to_mask(blue, console.blue_mask_size, console.blue_mask_shift);
}

static uint8_t mask_to_channel(uint32_t raw, uint8_t size, uint8_t shift)
{
    if (size == 0) {
        return 0;
    }

    uint32_t value = (raw >> shift) & ((1u << size) - 1u);
    if (size < 8) {
        value <<= (8u - size);
    } else if (size > 8) {
        value >>= (size - 8u);
    }

    return (uint8_t)value;
}

static uint32_t fb_unpack_rgb(uint32_t raw)
{
    return ((uint32_t)mask_to_channel(raw, console.red_mask_size, console.red_mask_shift) << 16) |
           ((uint32_t)mask_to_channel(raw, console.green_mask_size, console.green_mask_shift) << 8) |
           (uint32_t)mask_to_channel(raw, console.blue_mask_size, console.blue_mask_shift);
}

static volatile uint8_t *fb_pixel_address(uint64_t x, uint64_t y)
{
    uint64_t bytes_per_pixel = console.bpp / 8u;
    return console.address + y * console.pitch + x * bytes_per_pixel;
}

static uint32_t fb_read_raw(uint64_t x, uint64_t y)
{
    volatile uint8_t *pixel = fb_pixel_address(x, y);

    switch (console.bpp / 8u) {
    case 2:
        return (uint32_t)pixel[0] | ((uint32_t)pixel[1] << 8);
    case 3:
        return (uint32_t)pixel[0] | ((uint32_t)pixel[1] << 8) |
               ((uint32_t)pixel[2] << 16);
    case 4:
        return (uint32_t)pixel[0] | ((uint32_t)pixel[1] << 8) |
               ((uint32_t)pixel[2] << 16) | ((uint32_t)pixel[3] << 24);
    default:
        return 0;
    }
}

static void fb_write_raw(uint64_t x, uint64_t y, uint32_t value)
{
    volatile uint8_t *pixel = fb_pixel_address(x, y);

    switch (console.bpp / 8u) {
    case 2:
        pixel[0] = (uint8_t)value;
        pixel[1] = (uint8_t)(value >> 8);
        break;
    case 3:
        pixel[0] = (uint8_t)value;
        pixel[1] = (uint8_t)(value >> 8);
        pixel[2] = (uint8_t)(value >> 16);
        break;
    case 4:
        pixel[0] = (uint8_t)value;
        pixel[1] = (uint8_t)(value >> 8);
        pixel[2] = (uint8_t)(value >> 16);
        pixel[3] = (uint8_t)(value >> 24);
        break;
    default:
        break;
    }
}

bool fb_console_ready(void)
{
    return console_ready;
}

void fb_console_suspend(void)
{
    console_output = false;
}

void fb_console_resume(void)
{
    console_output = console_ready;
}

const struct fb_info *fb_get_info(void)
{
    return console_ready ? &console : NULL;
}

void fb_put_pixel(uint64_t x, uint64_t y, uint32_t rgb)
{
    if (!console_ready || x >= console.width || y >= console.height) {
        return;
    }

    fb_write_raw(x, y, fb_pack_rgb(rgb));
}

uint32_t fb_read_pixel(uint64_t x, uint64_t y)
{
    if (!console_ready || x >= console.width || y >= console.height) {
        return 0;
    }

    return fb_unpack_rgb(fb_read_raw(x, y));
}

void fb_fill_rect(uint64_t x, uint64_t y, uint64_t width, uint64_t height,
                  uint32_t rgb)
{
    if (!console_ready || x >= console.width || y >= console.height) {
        return;
    }

    if (width > console.width - x) {
        width = console.width - x;
    }
    if (height > console.height - y) {
        height = console.height - y;
    }

    uint32_t packed = fb_pack_rgb(rgb);
    for (uint64_t row = 0; row < height; row++) {
        for (uint64_t column = 0; column < width; column++) {
            fb_write_raw(x + column, y + row, packed);
        }
    }
}

void fb_draw_glyph(uint64_t x, uint64_t y, unsigned char character,
                   uint32_t foreground, uint32_t background,
                   unsigned int scale)
{
    if (!console_ready || scale == 0) {
        return;
    }

    if (character < 32 || character > 126) {
        character = '?';
    }

    uint64_t cell_width = (uint64_t)FB_FONT_WIDTH * scale;
    uint64_t cell_height = (uint64_t)FB_FONT_HEIGHT * scale;

    fb_fill_rect(x, y, cell_width, cell_height, background);

    const char *glyph = font8x8_basic[(unsigned int)character];
    for (unsigned int row = 0; row < FB_FONT_HEIGHT; row++) {
        uint8_t bits = (uint8_t)glyph[row];
        for (unsigned int column = 0; column < FB_FONT_WIDTH; column++) {
            if ((bits & (1u << column)) == 0) {
                continue;
            }
            fb_fill_rect(x + (uint64_t)column * scale,
                         y + (uint64_t)row * scale,
                         scale, scale, foreground);
        }
    }
}

static uint64_t console_cell_width(void)
{
    return (uint64_t)FB_FONT_WIDTH * console.scale;
}

static uint64_t console_cell_height(void)
{
    return (uint64_t)FB_FONT_HEIGHT * console.scale;
}

static void fb_console_scroll_one_line(void)
{
    uint64_t line_height = console_cell_height();

    if (line_height >= console.height) {
        fb_fill_rect(0, 0, console.width, console.height, FB_COLOR_BLACK);
        return;
    }

    uint64_t move_bytes = console.pitch * (console.height - line_height);
    memmove((void *)console.address,
            (const void *)(console.address + console.pitch * line_height),
            move_bytes);
    fb_fill_rect(0, console.height - line_height, console.width, line_height,
                 FB_COLOR_BLACK);
}

void fb_console_clear(void)
{
    if (!console_ready) {
        return;
    }

    fb_fill_rect(0, 0, console.width, console.height, FB_COLOR_BLACK);
    console.cursor_column = 0;
    console.cursor_row = 0;
}

void fb_console_putc(char character)
{
    if (!console_ready || !console_output) {
        return;
    }

    if (character == '\n') {
        console.cursor_column = 0;
        console.cursor_row++;
    } else if (character == '\r') {
        console.cursor_column = 0;
    } else if (character == '\b') {
        if (console.cursor_column > 0) {
            console.cursor_column--;
        }
    } else if (character == '\t') {
        for (unsigned int i = 0; i < 4; i++) {
            fb_console_putc(' ');
        }
        return;
    } else {
        uint64_t x = console.cursor_column * console_cell_width();
        uint64_t y = console.cursor_row * console_cell_height();

        fb_draw_glyph(x, y, (unsigned char)character, FB_COLOR_WHITE,
                      FB_COLOR_BLACK, console.scale);
        console.cursor_column++;
        if (console.cursor_column >= console.columns) {
            console.cursor_column = 0;
            console.cursor_row++;
        }
    }

    if (console.cursor_row >= console.rows) {
        fb_console_scroll_one_line();
        console.cursor_row = console.rows - 1;
    }
}

void fb_console_write(const char *text, size_t length)
{
    if (!console_ready || !console_output || text == NULL) {
        return;
    }

    for (size_t i = 0; i < length; i++) {
        fb_console_putc(text[i]);
    }
}

void fb_console_get_cursor(uint64_t *column, uint64_t *row)
{
    if (column != NULL) {
        *column = console.cursor_column;
    }
    if (row != NULL) {
        *row = console.cursor_row;
    }
}

bool fb_console_init(void)
{
    const struct limine_framebuffer *framebuffer = boot_framebuffer();

    console_ready = false;
    memset(&console, 0, sizeof(console));

    if (framebuffer == NULL || framebuffer->address == NULL) {
        return false;
    }
    if (framebuffer->width == 0 || framebuffer->height == 0 ||
        framebuffer->pitch == 0) {
        return false;
    }
    if (framebuffer->memory_model != LIMINE_FRAMEBUFFER_RGB) {
        return false;
    }
    if (framebuffer->bpp != 16 && framebuffer->bpp != 24 &&
        framebuffer->bpp != 32) {
        return false;
    }

    uint64_t bytes_per_pixel = framebuffer->bpp / 8u;
    if (framebuffer->pitch < framebuffer->width * bytes_per_pixel) {
        return false;
    }
    if (framebuffer->red_mask_size == 0 || framebuffer->red_mask_size > 16 ||
        framebuffer->green_mask_size == 0 || framebuffer->green_mask_size > 16 ||
        framebuffer->blue_mask_size == 0 || framebuffer->blue_mask_size > 16) {
        return false;
    }

    console.address = framebuffer->address;
    console.width = framebuffer->width;
    console.height = framebuffer->height;
    console.pitch = framebuffer->pitch;
    console.bpp = framebuffer->bpp;
    console.memory_model = framebuffer->memory_model;
    console.red_mask_size = framebuffer->red_mask_size;
    console.red_mask_shift = framebuffer->red_mask_shift;
    console.green_mask_size = framebuffer->green_mask_size;
    console.green_mask_shift = framebuffer->green_mask_shift;
    console.blue_mask_size = framebuffer->blue_mask_size;
    console.blue_mask_shift = framebuffer->blue_mask_shift;
    console.scale = (console.width >= 800 && console.height >= 600) ? 2u : 1u;

    console.columns = console.width / console_cell_width();
    console.rows = console.height / console_cell_height();
    if (console.columns == 0 || console.rows == 0) {
        memset(&console, 0, sizeof(console));
        return false;
    }

    console.cursor_column = 0;
    console.cursor_row = 0;
    console_ready = true;
    console_output = true;
    fb_console_clear();
    return true;
}
