#ifndef KERNEL_KTEST_H
#define KERNEL_KTEST_H

#include <stdbool.h>

#include <kernel/compiler.h>

typedef void (*ktest_function_t)(void);

void ktest_run(const char *name, ktest_function_t function);
void ktest_fail(const char *expression, const char *file, int line);
int ktest_failed_count(void);
void ktest_print_summary(void);
KERNEL_NORETURN void ktest_exit(void);
KERNEL_NORETURN void ktest_summary_and_exit(void);

#define KTEST_ASSERT(condition)                                              \
    do {                                                                     \
        if (!(condition)) {                                                  \
            ktest_fail(#condition, __FILE__, __LINE__);                      \
            return;                                                          \
        }                                                                    \
    } while (0)

#endif /* KERNEL_KTEST_H */
