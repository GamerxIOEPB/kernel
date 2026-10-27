#include <stddef.h>

#include <kernel/console.h>
#include <kernel/fb.h>
#include <kernel/panic.h>
#include <kernel/serial.h>
#include <kernel/spinlock.h>

/*
 * Console output is a single shared sink. Each log call writes one complete
 * line, so serializing at this boundary keeps SMP diagnostics from interleaving
 * characters. Panic output bypasses the lock: a panicking CPU must be able to
 * report even if another CPU died while holding it.
 */
static struct spinlock console_lock = SPINLOCK_INITIALIZER;

void console_write(const char *text, size_t length)
{
    if (panic_in_progress()) {
        serial_write_len(text, length);
        if (fb_console_ready()) {
            fb_console_write(text, length);
        }
        return;
    }

    uint64_t flags = spinlock_lock_irqsave(&console_lock);

    serial_write_len(text, length);

    if (fb_console_ready()) {
        fb_console_write(text, length);
    }

    spinlock_unlock_irqrestore(&console_lock, flags);
}

void console_write_string(const char *text)
{
    size_t length = 0;

    if (text == NULL) {
        return;
    }
    while (text[length] != '\0') {
        length++;
    }

    console_write(text, length);
}
