#include <kernel/boot.h>
#include <kernel/build_info.h>
#include <kernel/config.h>
#include <kernel/cpu.h>
#include <kernel/io.h>
#include <kernel/log.h>
#include <kernel/main.h>
#include <kernel/panic.h>
#include <kernel/serial.h>
#include <kernel/tests.h>

void kmain(void)
{
    serial_init();

    pr_info("kernel: M0 build %s (%s)", kernel_build_id(), kernel_build_date());
    pr_info("kernel: entered on the bootstrap processor");

    /*
     * This must be checked before trusting any other response. Limine writes
     * a zero into the third base-revision word only when it supports the
     * revision the kernel requested.
     */
    if (!boot_protocol_supported()) {
        kpanic("Limine does not support the requested base revision (requested %llu)",
               (unsigned long long)boot_requested_base_revision());
    }

    cpu_detect();
    cpu_report();
    boot_report();

#if CONFIG_SELFTEST
    pr_info("selftest: starting M0 tests");
    m0_selftests_run();
#else
    pr_info("kernel: M0 boot complete; no work is queued, idling");
    cpu_idle();
#endif
}
