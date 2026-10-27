#ifndef KERNEL_PANIC_H
#define KERNEL_PANIC_H

#include <stdbool.h>

#include <kernel/compiler.h>

struct exception_frame;

KERNEL_NORETURN void kpanic(const char *format, ...) KERNEL_PRINTF(1, 2);
KERNEL_NORETURN void kpanic_exception(const struct exception_frame *frame,
                                      const char *reason);
bool panic_in_progress(void);

#define KASSERT(condition)                                                   \
    do {                                                                     \
        if (!(condition)) {                                                  \
            kpanic("assertion failed: %s (%s:%d)", #condition, __FILE__,     \
                   __LINE__);                                                \
        }                                                                    \
    } while (0)

#endif /* KERNEL_PANIC_H */
