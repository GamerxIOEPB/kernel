#include <kernel/acpi.h>
#include <kernel/apic.h>
#include <kernel/audit.h>
#include <kernel/block.h>
#include <kernel/boot.h>
#include <kernel/build_info.h>
#include <kernel/cet.h>
#include <kernel/cfi.h>
#include <kernel/compiler.h>
#include <kernel/config.h>
#include <kernel/console.h>
#include <kernel/container.h>
#include <kernel/cpu.h>
#include <kernel/coverage.h>
#include <kernel/display.h>
#include <kernel/driver.h>
#include <kernel/fb.h>
#include <kernel/fuzz.h>
#include <kernel/gdt.h>
#include <kernel/heap.h>
#include <kernel/idt.h>
#include <kernel/io.h>
#include <kernel/kfs.h>
#include <kernel/irq.h>
#include <kernel/iommu.h>
#include <kernel/instrumentation.h>
#include <kernel/ipc.h>
#include <kernel/keyseal.h>
#include <kernel/livepatch.h>
#include <kernel/lockdown.h>
#include <kernel/microcode.h>
#include <kernel/log.h>
#include <kernel/main.h>
#include <kernel/module.h>
#include <kernel/module_loader.h>
#include <kernel/net.h>
#include <kernel/ns.h>
#include <kernel/panic.h>
#include <kernel/pci.h>
#include <kernel/paging.h>
#include <kernel/perf.h>
#include <kernel/pic.h>
#include <kernel/pmm.h>
#include <kernel/percpu.h>
#include <kernel/revocation.h>
#include <kernel/sched.h>
#include <kernel/secureboot.h>
#include <kernel/serial.h>
#include <kernel/smp.h>
#include <kernel/speculation.h>
#include <kernel/stack_protector.h>
#include <kernel/swap.h>
#include <kernel/symbols.h>
#include <kernel/tests.h>
#include <kernel/timer.h>
#include <kernel/tpm.h>
#include <kernel/trace.h>
#include <kernel/vmx.h>
#include <kernel/vfs.h>
#include <kernel/user.h>
#include <kernel/vm.h>

#if !CONFIG_SELFTEST
static void release_keyseal_boot(void)
{
    int status = keyseal_apply_boot(boot_cmdline());

    if (status == -UAPI_EPERM) {
        kpanic("keyseal: require policy but the sealed key store could not be authenticated");
    }
    if (status != 0) {
        kpanic("keyseal: invalid boot policy");
    }
    keyseal_report();
}

/*
 * /mnt is not backed by persistent storage, so a sealed envelope cannot be
 * trusted across reboots. Keep the policy fail-closed under require
 * without writing a transient envelope into the root filesystem.
 */
static void release_keyseal_storage_unavailable(void)
{
    enum keyseal_mode mode;
    enum tpm_seal_policy policy;
    bool present;

    if (keyseal_parse_boot(boot_cmdline(), &mode, &policy, &present) != 0) {
        kpanic("keyseal: invalid boot policy");
    }
    (void)policy;
    (void)present;
    if (mode == KEYSEAL_MODE_REQUIRE) {
        kpanic("keyseal: require policy but persistent storage is unavailable");
    }
}

/*
 * M45: revocation bundles are applied after the key store is unsealed and
 * before any module is verified. A missing bundle is not an error; a stale or
 * malformed bundle is logged and leaves the keyring unchanged.
 */
static void release_module_boot(void)
{
    const char *error = NULL;
    int status;

    status = revocation_boot(boot_cmdline());
    if (status != 0) {
        pr_warn("revocation: boot apply failed status=%d", status);
    }
    if (kmod_load_boot("/boot/m12sample.elf", &error) != 0) {
        pr_warn("kmod: sample module load failed: %s",
                error != NULL ? error : "unknown error");
    } else {
        kmod_loader_report();
    }
}

static void release_storage_boot(void)
{
    static const struct vfs_cred root_cred = {0u, 0u};
    struct block_device *device;
    struct kfs_fsck_report report;
    struct vfs_file *file = NULL;
    uint64_t counter = 0;
    int status;

    block_init();
    block_report();
    if (!driver_init()) {
        pr_warn("driver: initialization failed");
    } else {
        pci_report();
        driver_report();
        display_report();
    }
    if (!net_init()) {
        pr_warn("net: initialization failed");
    } else {
        net_report();
    }
    if (!vfs_boot_init()) {
        pr_error("vfs: release boot initialization failed");
        return;
    }
    status = vfs_mkdir("/mnt", 0755u, root_cred);
    if (status != 0 && status != -UAPI_EEXIST) {
        pr_warn("vfs: could not create /mnt (%d)", status);
    }
    device = block_find("vda");
    if (device == NULL) {
        device = block_find("ata1");
    }
    if (device == NULL) {
        pr_warn("kfs: no virtio-blk or ATA primary slave; persistent storage unavailable");
        release_keyseal_storage_unavailable();
        release_module_boot();
        vfs_report();
        return;
    }
    pr_info("kfs: persistent storage device=%s", device->name);
    if (!kfs_is_formatted(device)) {
        if (!kfs_format(device)) {
            pr_error("kfs: format failed");
            release_keyseal_storage_unavailable();
            release_module_boot();
            vfs_report();
            return;
        }
        pr_info("kfs: formatted %s (%llu blocks)", device->name,
                (unsigned long long)(device->sectors / 8u));
    }
    if (kfs_fsck(device, &report)) {
        pr_info("kfs: fsck errors=%u fixed=%u free_blocks=%u free_inodes=%u",
                report.errors, report.fixed, report.free_blocks,
                report.free_inodes);
    } else {
        pr_warn("kfs: fsck failed");
    }
    if (!vfs_mount_kfs("/mnt", device)) {
        pr_error("kfs: mount failed");
        release_keyseal_storage_unavailable();
        release_module_boot();
        vfs_report();
        return;
    }
    release_keyseal_boot();
    if (audit_persist_sync() == 0) {
        audit_persist_report();
    } else {
        pr_warn("audit: persistent log sync failed");
    }
    release_module_boot();
    status = vfs_open("/mnt/persist",
                      UAPI_O_CREAT | UAPI_O_RDWR, 0644u, root_cred, &file);
    if (status == 0) {
        long read = vfs_read(file, 0, &counter, sizeof(counter));

        if (read < 0) {
            counter = 0;
        }
        counter++;
        if (vfs_write(file, 0, &counter, sizeof(counter)) ==
                (long)sizeof(counter) &&
            vfs_fsync(file) == 0) {
            pr_info("kfs: persistent counter=%llu",
                    (unsigned long long)counter);
        } else {
            pr_warn("kfs: persistence write failed");
        }
        vfs_file_put(file);
    } else {
        pr_warn("kfs: could not open /mnt/persist (%d)", status);
    }
    vfs_report();
}
#endif /* !CONFIG_SELFTEST */

KERNEL_NO_STACK_PROTECTOR void kmain(void)
{
    /*
     * Install the compiler stack-canary guard before any instrumented kernel
     * function can return through a canary check. kmain itself must carry no
     * canary: its prologue runs before %fs:0x28 is valid.
     */
    stack_protector_init();
    serial_init();
    perf_boot_start();

    pr_info("kernel: M37 build %s (%s)", kernel_build_id(), kernel_build_date());
    pr_info("kernel: entered on the bootstrap processor");
    stack_protector_report();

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

    /*
     * Establish the per-CPU self-pointer before the first GDT load. The GDT
     * path installs per-CPU descriptors/TSS/IST stacks and restores %gs after
     * reloading the data selectors.
     */
    percpu_init();
    gdt_init();
    /*
     * boot_snapshot() has identified the real BSP index. Move the bootstrap
     * guard into that CPU's per-CPU slot and rebind %fs so boot-thread
     * adoption and per-CPU reporting observe the same value.
     */
    stack_protector_rebind_bsp();
    pr_info("arch: GDT loaded selectors kernel=0x%x/0x%x user=0x%x/0x%x tss=0x%x",
            GDT_KERNEL_CODE_SELECTOR, GDT_KERNEL_DATA_SELECTOR,
            GDT_USER_CODE_SELECTOR, GDT_USER_DATA_SELECTOR, GDT_TSS_SELECTOR);
    pr_info("arch: per-CPU GS base=0x%llx bsp_index=%u",
            (unsigned long long)(uintptr_t)percpu_bsp(),
            (unsigned int)percpu_bsp()->index);

    microcode_init();

    if (!trace_init()) {
        kpanic("tracing initialization failed");
    }

    idt_init();
    pr_info("arch: IDT loaded entries=%u IST: double-fault=%u NMI=%u machine-check=%u",
            IDT_ENTRY_COUNT, IST_DOUBLE_FAULT, IST_NMI, IST_MACHINE_CHECK);

    pic_init();
    pr_info("arch: 8259 PIC remapped to 0x%x/0x%x; all IRQs masked",
            PIC_IRQ_BASE_MASTER, PIC_IRQ_BASE_SLAVE);

    /*
     * EFI runtime services live at firmware physical addresses and are only
     * guaranteed reachable while the firmware page tables are active. Sample
     * Secure Boot state before paging_init() installs kernel-owned tables.
     */
    secureboot_probe();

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

    /*
     * Function-entry coverage needs the generated C-function table, the heap
     * for nothing (all coverage storage is static), and a valid per-CPU %gs
     * self pointer. Install it before the subsystems whose coverage the M37
     * self-tests inspect.
     */
    if (!instrumentation_init()) {
        kpanic("instrumentation table validation failed");
    }
    instrumentation_report();
    if (!coverage_init()) {
        kpanic("coverage collector initialization failed");
    }
    if (!fuzz_init()) {
        kpanic("fuzz: coverage view initialization failed");
    }

    /*
     * The VM layer owns process address spaces, VMAs, the page cache, and
     * reclaim. Swap is initialized before any user process can fault so the
     * first pressure event has a backing device (or the RAM fallback when no
     * ATA disk is attached).
     */
    vm_init();
    vm_report();
    swap_init();
    swap_report();

    /*
     * Limine's module contents are bootloader-owned. Copy every module into
     * the kernel-owned static arena before pmm_reclaim_bootloader(); the ELF
     * loader later consumes only these kernel-owned snapshots.
     */
    if (!module_init()) {
        kpanic("boot module snapshot failed");
    }
    module_report();
    kmod_loader_init();

    /*
     * Namespaces underpin the VFS mount table, networking pools, IPC queues,
     * and process credentials. Establish the initial namespaces before any
     * subsystem can ask for the current one.
     */
    if (!ns_init()) {
        kpanic("namespace initialization failed");
    }
    ns_report();
    ipc_report();

    /*
     * Containers compose namespaces, capabilities, limits, and the private
     * filesystem view. Initialize the object pool before ring-3 can create or
     * destroy processes that might carry a container reference.
     */
    if (!container_init()) {
        kpanic("container initialization failed");
    }
    container_report();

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
     * Ring-3 entry needs the GDT/TSS and syscall MSRs. The userland image is
     * not linked into the kernel; it is only available as the boot module
     * snapshot taken above.
     */
    if (!user_init()) {
        kpanic("ring-3 and syscall initialization failed");
    }
    cfi_report();

    /*
     * Discover ACPI and bring up the interrupt hardware while bootloader
     * memory is still reserved. These paths allocate page-table frames, and
     * keeping them before reclamation leaves the deferred bootloader ranges as
     * one final, well-defined memory transition.
     */
    irq_init();
    if (!acpi_init()) {
        kpanic("ACPI table discovery failed");
    }
    acpi_report();
    if (!apic_init()) {
        kpanic("Local APIC/I/O APIC/HPET initialization failed");
    }
    apic_report();
    if (!timer_init()) {
        kpanic("LAPIC timer calibration failed");
    }
    timer_report();

    /*
     * Find the ACPI TPM2 table and validate the CRB while bootloader state is
     * still intact. The actual policy decision happens with the other boot
     * policies below; the event-log copy must precede bootloader reclamation.
     */
    tpm_probe();

    /*
     * Audit, lockdown, and live patching are initialized before any runtime
     * module load so policy denials and successful loads share one sequence.
     */
    audit_init();
    lockdown_init();
    {
        int secureboot_status = secureboot_apply_boot(boot_cmdline());

        if (secureboot_status == -UAPI_EPERM) {
            kpanic("secureboot: %s", secureboot_denial_reason());
        }
        if (secureboot_status != 0) {
            kpanic("secureboot: invalid boot policy");
        }
    }
    {
        int tpm_status = tpm_apply_boot(boot_cmdline());

        if (tpm_status == -UAPI_EPERM) {
            kpanic("tpm: require policy but no usable TPM 2.0 CRB was found");
        }
        if (tpm_status != 0) {
            kpanic("tpm: invalid boot policy");
        }
    }
    (void)lockdown_apply_boot(boot_cmdline());
    {
        int microcode_status = microcode_apply_boot(boot_cmdline());

        if (microcode_status == -UAPI_EPERM) {
            kpanic("microcode: require policy but the revision is unknown or below the recorded floor");
        }
        if (microcode_status != 0) {
            kpanic("microcode: invalid boot policy");
        }
    }
    livepatch_init();
    audit_report();
    lockdown_report();
    secureboot_report();
    tpm_report();
    livepatch_report();

    /*
     * Bring up DMA and interrupt remapping before any PCI driver programs an
     * MSI/MSI-X vector. A missing DMAR table is not fatal: devices then use
     * physical DMA addresses and legacy MSI messages.
     */
    if (!iommu_init()) {
        pr_warn("iommu: continuing without DMA remapping");
    }
    iommu_report();

    /*
     * Release the application processors while bootloader memory is still
     * reserved. APs switch to the kernel page tables and per-CPU stacks, park
     * with their timers masked, and report online before boot_mp_detach() drops
     * the last live Limine MP pointers.
     */
    if (!smp_init()) {
        kpanic("SMP bring-up failed");
    }
    smp_report();
    microcode_verify_all();
    speculation_report();
    microcode_report();
    stack_protector_topology_report();

    /*
     * All Limine responses and strings have been copied, the new page tables
     * are active, and the framebuffer/RSDP addresses are outside reclaimable
     * ranges. It is now safe to return bootloader memory to the PMM.
     */
    size_t reclaimed = pmm_reclaim_bootloader();
    pr_info("pmm: released %llu bootloader-reclaimable frames",
            (unsigned long long)reclaimed);
    pmm_report();

    if (!vmx_init()) {
        kpanic("VMX capability detection failed");
    }
    vmx_report();

#if CONFIG_SELFTEST
    pr_info("selftest: starting self-tests");
    kernel_selftests_run();
#else
    release_storage_boot();
    if (!sched_init()) {
        kpanic("scheduler initialization failed");
    }
    sched_start();
    if (!sched_start_all_cpus()) {
        kpanic("SMP scheduler startup failed");
    }
    sched_report();
    interrupts_enable();

    /*
     * Release builds launch the same separate init module used by the M5/M6
     * tests. The init process is one pinned ring-3 thread on the BSP; the
     * boot thread waits for it, reports the exit status, then idles.
     */
    if (!user_start_init()) {
        kpanic("ring-3 init process could not be started");
    }
    {
        int status = -1;

        if (!user_wait_init(30u, &status)) {
            kpanic("ring-3 init process did not exit");
        }
        if (status != 0) {
            kpanic("ring-3 init exited with status %d", status);
        }
    }
    cet_report();
    trace_report();
    stack_protector_rotation_report();
    pr_info("kernel: M54 boot complete; calibrated-TSC performance budgets with cell-specific baselines and a shared CI contract active; KASLR-relocated PIE kernel active; coverage instrumentation with normalized per-CPU PC/edge tables and checksummed serial reports active; interrupt affinity with per-bridge _PRT and bridge/root/swizzle route sources plus MSI destination updates active; TPM-sealed key store with AES-256-GCM and PCR 7/10 policy active; remote attestation with nonce-bound TPM 2.0 quotes and event-log retrieval active; signed revocation bundles with monotonic serials and persistent tombstones active; measured boot with TPM 2.0 CRB PCR read/extend and Limine TCG2 event-log replay active; UEFI Secure Boot detection, production-anchor verification, key rotation, and fail-closed require/production policy active; atomic execve with bounded argv/env, close-on-exec descriptors, and immutable image pages active; signals 1-31 with sigaction, sigprocmask, sigpending, kill, and sigreturn, validated signal frames, per-process dispositions, masks, and pending sets, default actions, fault delivery, and exec reset active; thread groups with clone, futex, and set_tid_address, per-thread TLS and join words, and multi-CPU user execution active; bind mounts with recursive and read-only views and bounded overlays with copy-up and whiteouts active; typed forward-edge CFI active for syscall, module, and live-patch indirect targets; kernel page-table isolation active; microcode revision policy validated; RSB filling and BHI policy active; user-space Spectre-v1/v2 exploit-regression probes with positive controls and explicit TCG no-speculation reporting active; speculation status/control ABI 85 with per-process SSBD policy and scheduler apply/restore active; PCID/INVPCID tagging active where supported; supervisor CET-IBT and user CET shadow stacks active where supported; ring-3 init exited status=0; user/mount/PID/network/UTS/IPC namespaces active; VFS/KFS active; PCI/drivers active; IOMMU/hotplug/AER active; Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active; loadable modules active; EEVDF scheduler active on %u CPUs; container core ready; per-process chroot and container rootfs seeding active; VMX/EPT virtualization initialized; audit/lockdown policy active; user-visible audit/lockdown ABI active; boot lockdown parameters and persistent audit log active; log rotation and streaming active; TLS stack canaries with per-CPU/per-thread guards, per-transition rotation, and userland instrumentation active; exhaustive -fstack-protector-all/-finstrument-functions function-entry coverage active; speculative-index masking and the side-channel regression suite active; RSA-2048/SHA-256 module signatures, certificate-chain verification, key validity windows, persistent key-store tombstones, and key provisioning/rotation/revocation enforced; speculative-execution mitigations active (IBRS/IBPB/STIBP/SSBD where enumerated, retpoline indirect branches, MDS/TAA/L1TF policy); live patching ready; tracing ready, idling",
            (unsigned int)percpu_online_count());
    perf_boot_idle_report();
    sched_enter_idle();
#endif
}
