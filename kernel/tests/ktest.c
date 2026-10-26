#include <stdbool.h>

#include <kernel/compiler.h>
#include <kernel/config.h>
#include <kernel/io.h>
#include <kernel/ktest.h>
#include <kernel/m0_tests.h>
#include <kernel/printf.h>
#include <kernel/qemu.h>
#include <kernel/tests.h>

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

KERNEL_NORETURN void ktest_summary_and_exit(void)
{
    kprintf("[TEST] summary: %d passed, %d failed\n", passed_tests, failed_tests);
    kprintf("[TEST] exit: %s\n", failed_tests == 0 ? "PASS" : "FAIL");

    qemu_debug_exit(failed_tests == 0 ? QEMU_EXIT_PASS : QEMU_EXIT_FAIL);
}

void m0_selftests_run(void)
{
    ktest_run("boot.protocol", m0_test_boot_protocol);
    ktest_run("boot.loader", m0_test_loader_info);
    ktest_run("boot.cmdline", m0_test_cmdline);
    ktest_run("boot.firmware", m0_test_firmware);
    ktest_run("boot.hhdm", m0_test_hhdm);
    ktest_run("boot.kernel_address", m0_test_kernel_address);
    ktest_run("boot.paging_mode", m0_test_paging_mode);
    ktest_run("boot.memmap", m0_test_memmap);
    ktest_run("boot.rsdp", m0_test_rsdp);
    ktest_run("cpu.identify", m0_test_cpu);
    ktest_run("cpu.paging_state", m0_test_paging_state);
    ktest_run("lib.string", m0_test_string);
    ktest_run("lib.printf", m0_test_printf);

    ktest_summary_and_exit();
}
