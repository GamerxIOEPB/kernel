#ifndef KERNEL_PRINTF_H
#define KERNEL_PRINTF_H

#include <stdarg.h>
#include <stddef.h>

#include <kernel/compiler.h>

int kvsnprintf(char *buffer, size_t size, const char *format, va_list arguments);
int ksnprintf(char *buffer, size_t size, const char *format, ...)
    KERNEL_PRINTF(3, 4);
int kprintf(const char *format, ...) KERNEL_PRINTF(1, 2);

#endif /* KERNEL_PRINTF_H */
