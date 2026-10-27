#include <stddef.h>

#include <kernel/console.h>
#include <kernel/fb.h>
#include <kernel/serial.h>

void console_write(const char *text, size_t length)
{
    serial_write_len(text, length);

    if (fb_console_ready()) {
        fb_console_write(text, length);
    }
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
