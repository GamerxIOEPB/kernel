#include <stdbool.h>

#include <kernel/compiler.h>
#include <kernel/ktest.h>
#include <kernel/printf.h>
#include <kernel/qemu.h>

static int passed_tests;
static int failed_tests;
static const char *current_test;
static bool current_test_failed;

void ktest_fail(const char *expression, const char *file, int line)
{
    current_test_failed = true;
    kprintf("[TEST] %s ... FAIL\n", current_test != NULL ? current_test : "unknown");
    kprintf("       assertion failed: %s (%s:%d)\n", expression, file, line);
}

void ktest_run(const char *name, ktest_function_t function)
{
    current_test = name;
    current_test_failed = false;

    function();

    if (current_test_failed) {
        failed_tests++;
    } else {
        passed_tests++;
        kprintf("[TEST] %s ... PASS\n", name);
    }

    current_test = NULL;
}

int ktest_failed_count(void)
{
    return failed_tests;
}

void ktest_print_summary(void)
{
    kprintf("[TEST] summary: %d passed, %d failed\n", passed_tests, failed_tests);
    kprintf("[TEST] exit: %s\n", failed_tests == 0 ? "PASS" : "FAIL");
}

KERNEL_NORETURN void ktest_exit(void)
{
    qemu_debug_exit(failed_tests == 0 ? QEMU_EXIT_PASS : QEMU_EXIT_FAIL);
}

KERNEL_NORETURN void ktest_summary_and_exit(void)
{
    ktest_print_summary();
    ktest_exit();
}
