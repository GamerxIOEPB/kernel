#ifndef KERNEL_QEMU_H
#define KERNEL_QEMU_H

#include <stdint.h>

/*
 * QEMU's isa-debug-exit device reports the guest-provided value as
 * exit_status = (value << 1) | 1. The test runner maps 0x10 -> 33 (pass)
 * and 0x11 -> 35 (failure).
 */
#define QEMU_DEBUG_EXIT_PORT 0x501u
#define QEMU_EXIT_PASS 0x10u
#define QEMU_EXIT_FAIL 0x11u

void qemu_debug_exit(uint8_t status) __attribute__((noreturn));

#endif /* KERNEL_QEMU_H */
