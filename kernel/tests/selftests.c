#include <kernel/config.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m0_tests.h>
#include <kernel/m1_tests.h>
#include <kernel/tests.h>

void kernel_selftests_run(void)
{
    pr_info("selftest: starting M0 boot/library tests");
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

    pr_info("selftest: starting M1 CPU/exception/diagnostic tests");
    ktest_run("cpu.cpuid", m1_test_cpuid);
    ktest_run("cpu.msr", m1_test_msr);
    ktest_run("cpu.controls", m1_test_cpu_controls);
    ktest_run("arch.gdt", m1_test_gdt);
    ktest_run("arch.idt", m1_test_idt);
    ktest_run("arch.pic", m1_test_pic);
    ktest_run("exc.breakpoint", m1_test_breakpoint);
    ktest_run("exc.invalid_opcode", m1_test_invalid_opcode);
    ktest_run("exc.general_protection", m1_test_general_protection);
    ktest_run("exc.page_fault", m1_test_page_fault);
    ktest_run("exc.page_fault_decode", m1_test_page_fault_decode);
    ktest_run("debug.symbols", m1_test_symbols);
    ktest_run("debug.unwind", m1_test_unwind);
    ktest_run("fb.pixels", m1_test_fb_pixels);
    ktest_run("fb.console", m1_test_fb_console);

#if CONFIG_PANIC_TEST
    if (ktest_failed_count() == 0) {
        m1_panic_injection();
    } else {
        pr_warn("panic injection skipped because a self-test failed");
    }
#endif

    ktest_summary_and_exit();
}
