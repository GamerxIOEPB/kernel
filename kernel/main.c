#include <kernel/boot.h>
#include <kernel/build_info.h>
#include <kernel/config.h>
#include <kernel/cpu.h>
#include <kernel/fb.h>
#include <kernel/gdt.h>
#include <kernel/heap.h>
#include <kernel/idt.h>
#include <kernel/io.h>
#include <kernel/log.h>
#include <kernel/main.h>
#include <kernel/panic.h>
#include <kernel/paging.h>
#include <kernel/pic.h>
#include <kernel/pmm.h>
#include <kernel/serial.h>
#include <kernel/symbols.h>
#include <kernel/tests.h>

void kmain(void)
{
    serial_init();

    pr_info("kernel: M2 build %s (%s)", kernel_build_id(), kernel_build_date());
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

    /*
     * Copy all bootloader-owned data before any allocator or page table work.
     * The copies live in .bss and remain valid after bootloader reclamation.
     */
    boot_snapshot();

    if (!symbols_init()) {
        kpanic("kernel symbol table validation failed");
    }
    pr_info("symbols: %llu runtime symbols", (unsigned long long)symbols_count());

    cpu_detect();
    cpu_apply_controls();
    cpu_report();

    gdt_init();
    pr_info("arch: GDT loaded selectors kernel=0x%x/0x%x user=0x%x/0x%x tss=0x%x",
            GDT_KERNEL_CODE_SELECTOR, GDT_KERNEL_DATA_SELECTOR,
            GDT_USER_CODE_SELECTOR, GDT_USER_DATA_SELECTOR, GDT_TSS_SELECTOR);

    idt_init();
    pr_info("arch: IDT loaded entries=%u IST: double-fault=%u NMI=%u machine-check=%u",
            IDT_ENTRY_COUNT, IST_DOUBLE_FAULT, IST_NMI, IST_MACHINE_CHECK);

    pic_init();
    pr_info("arch: 8259 PIC remapped to 0x%x/0x%x; all IRQs masked",
            PIC_IRQ_BASE_MASTER, PIC_IRQ_BASE_SLAVE);

    pmm_init();
    pmm_report();

    /*
     * Build and install kernel-owned page tables. QEMU's framebuffer may have
     * been mapped by Limine with attributes we do not inherit, so paging_init
     * rebuilds the direct map before the console is used.
     */
    paging_init();
    paging_report();

    heap_init();
    heap_report();

    if (fb_console_init()) {
        const struct fb_info *fb = fb_get_info();
        pr_info("fb: %llux%llu pitch=%llu bpp=%u scale=%u console=%llux%llu",
                (unsigned long long)fb->width, (unsigned long long)fb->height,
                (unsigned long long)fb->pitch, fb->bpp, fb->scale,
                (unsigned long long)fb->columns, (unsigned long long)fb->rows);
    } else {
        pr_warn("fb: no usable RGB framebuffer; serial console only");
    }

    boot_report();

    /*
     * All Limine responses and strings have been copied, the new page tables
     * are active, and the framebuffer/RSDP addresses are outside reclaimable
     * ranges. It is now safe to return bootloader memory to the PMM.
     */
    size_t reclaimed = pmm_reclaim_bootloader();
    pr_info("pmm: released %llu bootloader-reclaimable frames",
            (unsigned long long)reclaimed);
    pmm_report();

#if CONFIG_SELFTEST
    pr_info("selftest: starting self-tests");
    kernel_selftests_run();
#else
    pr_info("kernel: M2 boot complete; no work is queued, idling");
    cpu_idle();
#endif
}
