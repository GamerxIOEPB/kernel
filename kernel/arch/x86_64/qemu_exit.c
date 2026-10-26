#include <kernel/compiler.h>
#include <kernel/io.h>
#include <kernel/qemu.h>

KERNEL_NORETURN void qemu_debug_exit(uint8_t status)
{
    outb(QEMU_DEBUG_EXIT_PORT, status);

    for (;;) {
        __asm__ volatile("cli; hlt");
    }
}
