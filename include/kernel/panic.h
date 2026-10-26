#ifndef KERNEL_PANIC_H
#define KERNEL_PANIC_H

#include <kernel/compiler.h>

KERNEL_NORETURN void kpanic(const char *format, ...) KERNEL_PRINTF(1, 2);

#define KASSERT(condition)                                                   \
    do {                                                                     \
        if (!(condition)) {                                                  \
            kpanic("assertion failed: %s (%s:%d)", #condition, __FILE__,     \
                   __LINE__);                                                \
        }                                                                    \
    } while (0)

#endif /* KERNEL_PANIC_H */
