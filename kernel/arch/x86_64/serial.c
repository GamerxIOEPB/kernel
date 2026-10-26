#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/io.h>
#include <kernel/serial.h>
#include <kernel/string.h>

#define SERIAL_LSR_OFFSET 5u
#define SERIAL_LSR_TX_READY (1u << 5)
#define SERIAL_POLL_LIMIT 1000000u

static bool serial_present;

static void serial_wait_for_transmit(void)
{
    for (uint32_t spins = 0; spins < SERIAL_POLL_LIMIT; spins++) {
        if ((inb(SERIAL_COM1_PORT + SERIAL_LSR_OFFSET) & SERIAL_LSR_TX_READY) != 0) {
            return;
        }
    }
}

void serial_init(void)
{
    outb(SERIAL_COM1_PORT + 1, 0x00); /* Disable UART interrupts. */
    outb(SERIAL_COM1_PORT + 3, 0x80); /* Enable divisor latch access. */
    outb(SERIAL_COM1_PORT + 0, 0x01); /* 115200 baud: divisor = 1. */
    outb(SERIAL_COM1_PORT + 1, 0x00);
    outb(SERIAL_COM1_PORT + 3, 0x03); /* 8 data bits, no parity, one stop bit. */
    outb(SERIAL_COM1_PORT + 2, 0xC7); /* Enable and clear FIFOs. */
    outb(SERIAL_COM1_PORT + 4, 0x0B); /* DTR, RTS, OUT2. */

    serial_present = true;
}

void serial_putc(char c)
{
    if (!serial_present) {
        return;
    }

    if (c == '\n') {
        serial_wait_for_transmit();
        outb(SERIAL_COM1_PORT, '\r');
    }

    serial_wait_for_transmit();
    outb(SERIAL_COM1_PORT, (uint8_t)c);
}

void serial_write_len(const char *text, size_t length)
{
    for (size_t i = 0; i < length; i++) {
        serial_putc(text[i]);
    }
}

void serial_write(const char *text)
{
    serial_write_len(text, strlen(text));
}
