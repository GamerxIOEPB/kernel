#ifndef KERNEL_SERIAL_H
#define KERNEL_SERIAL_H

#include <stddef.h>
#include <stdint.h>

#define SERIAL_COM1_PORT 0x3F8u

void serial_init(void);
void serial_write(const char *text);
void serial_write_len(const char *text, size_t length);
void serial_putc(char c);

#endif /* KERNEL_SERIAL_H */
