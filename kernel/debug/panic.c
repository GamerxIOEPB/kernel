#include <stdarg.h>
#include <stddef.h>

#include <kernel/build_info.h>
#include <kernel/config.h>
#include <kernel/io.h>
#include <kernel/panic.h>
#include <kernel/printf.h>
#include <kernel/qemu.h>
#include <kernel/serial.h>

KERNEL_NORETURN void kpanic(const char *format, ...)
{
    char message[768];
    va_list arguments;

    interrupts_disable();
    serial_init();

    va_start(arguments, format);
    kvsnprintf(message, sizeof(message), format, arguments);
    va_end(arguments);

    serial_write("\n*** KERNEL PANIC ***\n");
    serial_write("build: ");
    serial_write(kernel_build_id());
    serial_write(" (");
    serial_write(kernel_build_date());
    serial_write(")\n");
    serial_write("reason: ");
    serial_write(message);
    serial_write("\n*** SYSTEM HALTED ***\n");

#if CONFIG_SELFTEST
    qemu_debug_exit(QEMU_EXIT_FAIL);
#endif

    for (;;) {
        halt();
    }
}
