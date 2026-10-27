#ifndef KERNEL_CONSOLE_H
#define KERNEL_CONSOLE_H

#include <stddef.h>

/*
 * Console output is serial first and framebuffer second. The framebuffer
 * sink is optional and is ignored until fb_console_init() succeeds.
 */
void console_write(const char *text, size_t length);
void console_write_string(const char *text);

#endif /* KERNEL_CONSOLE_H */
