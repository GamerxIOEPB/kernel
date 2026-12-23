#include <kernel/config.h>
#include <kernel/coverage.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m0_tests.h>
#include <kernel/m1_tests.h>
#include <kernel/m2_tests.h>
#include <kernel/m3_tests.h>
#include <kernel/m4_tests.h>
#include <kernel/m5_tests.h>
#include <kernel/m6_tests.h>
#include <kernel/m7_tests.h>
#include <kernel/m8_tests.h>
#include <kernel/m9_tests.h>
#include <kernel/m10_tests.h>
#include <kernel/m11_tests.h>
#include <kernel/m12_tests.h>
#include <kernel/m13_tests.h>
#include <kernel/m14_tests.h>
#include <kernel/m15_tests.h>
#include <kernel/m16_tests.h>
#include <kernel/m17_tests.h>
#include <kernel/m18_tests.h>
#include <kernel/m19_tests.h>
#include <kernel/m20_tests.h>
#include <kernel/m21_tests.h>
#include <kernel/m22_tests.h>
#include <kernel/m23_tests.h>
#include <kernel/m24_tests.h>
#include <kernel/m25_tests.h>
#include <kernel/m26_tests.h>
#include <kernel/m27_tests.h>
#include <kernel/m28_tests.h>
#include <kernel/m29_tests.h>
#include <kernel/m30_tests.h>
#include <kernel/m31_tests.h>
#include <kernel/m32_tests.h>
#include <kernel/m33_tests.h>
#include <kernel/m34_tests.h>
#include <kernel/m35_tests.h>
#include <kernel/m36_tests.h>
#include <kernel/m37_tests.h>
#include <kernel/m38_tests.h>
#include <kernel/m39_tests.h>
#include <kernel/m40_tests.h>
#include <kernel/m41_tests.h>
#include <kernel/m42_tests.h>
#include <kernel/m43_tests.h>
#include <kernel/m44_tests.h>
#include <kernel/m45_tests.h>
#include <kernel/m46_tests.h>
#include <kernel/m47_tests.h>
#include <kernel/m48_tests.h>
#include <kernel/m49_tests.h>
#include <kernel/m50_tests.h>
#include <kernel/m51_tests.h>
#include <kernel/m52_tests.h>
#include <kernel/m53_tests.h>
#include <kernel/m54_tests.h>
#include <kernel/cet.h>
#include <kernel/cfi.h>
#include <kernel/fuzz.h>
#include <kernel/module_keyring.h>
#include <kernel/paging.h>
#include <kernel/perf.h>
#include <kernel/stack_protector.h>
#include <kernel/trace.h>
#include <kernel/tests.h>

void kernel_selftests_run(void)
{
    perf_selftest_start();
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

    pr_info("selftest: starting M2 memory-management tests");
    ktest_run("boot.snapshot", m2_test_boot_snapshot);
    ktest_run("pmm.stats", m2_test_pmm_stats);
    ktest_run("pmm.alloc", m2_test_pmm_alloc);
    ktest_run("pmm.contiguous", m2_test_pmm_contiguous);
    ktest_run("pmm.stress", m2_test_pmm_stress);
    ktest_run("pmm.exhaustion", m2_test_pmm_exhaustion);
    ktest_run("pmm.reclaim", m2_test_pmm_reclaim);
    ktest_run("paging.layout", m2_test_paging_layout);
    ktest_run("paging.wx", m2_test_paging_wx);
    ktest_run("paging.map", m2_test_paging_map);
    ktest_run("paging.readonly", m2_test_paging_readonly);
    ktest_run("paging.nx", m2_test_paging_nx);
    ktest_run("paging.guards", m2_test_paging_guards);
    ktest_run("heap.basic", m2_test_heap_basic);
    ktest_run("heap.aligned", m2_test_heap_aligned);
    ktest_run("heap.stress", m2_test_heap_stress);
    ktest_run("heap.exhaustion", m2_test_heap_exhaustion);
    ktest_run("slab.basic", m2_test_slab_basic);
    ktest_run("slab.grow", m2_test_slab_grow);

    pr_info("selftest: starting M3 ACPI/APIC/timer tests");
    ktest_run("acpi.rsdp", m3_test_acpi_rsdp);
    ktest_run("acpi.tables", m3_test_acpi_tables);
    ktest_run("acpi.madt", m3_test_acpi_madt);
    ktest_run("apic.local", m3_test_apic_local);
    ktest_run("apic.ioapic", m3_test_apic_ioapic);
    ktest_run("apic.hpet", m3_test_apic_hpet);
    ktest_run("irq.registry", m3_test_irq_registry);
    ktest_run("timer.calibration", m3_test_timer_calibration);
    ktest_run("timer.interrupts", m3_test_timer_interrupts);
    ktest_run("timer.monotonic", m3_test_timer_monotonic);

    pr_info("selftest: starting M4 SMP/scheduler tests");
    ktest_run("smp.online", m4_test_smp_online);
    ktest_run("smp.ping", m4_test_smp_ping);
    ktest_run("smp.call", m4_test_smp_call);
    ktest_run("smp.tlb", m4_test_smp_tlb);
    ktest_run("sched.init", m4_test_sched_init);
    ktest_run("sched.thread", m4_test_sched_thread);
    ktest_run("sched.cross_cpu", m4_test_sched_cross_cpu);
    ktest_run("sched.preempt", m4_test_sched_preempt);
    ktest_run("sched.spinlock", m4_test_sched_spinlock);
    ktest_run("sched.ticks", m4_test_sched_ticks);

    pr_info("selftest: starting M5 ELF/ring-3/syscall tests");
    ktest_run("elf.validate", m5_test_elf_validate);
    ktest_run("elf.load", m5_test_elf_load);
    ktest_run("syscall.copy", m5_test_syscall_copy);
    ktest_run("syscall.table", m5_test_syscall_table);
    ktest_run("user.init", m5_test_user_init);

    pr_info("selftest: starting M6 VM/paging/fork/swap tests");
    ktest_run("vm.address_space", m6_test_address_space);
    ktest_run("vm.vma", m6_test_vma_api);
    ktest_run("vm.demand", m6_test_demand_paging);
    ktest_run("vm.file_mapping", m6_test_file_mapping);
    ktest_run("vm.cow_fork", m6_test_cow_fork);
    ktest_run("vm.reclaim_swap", m6_test_reclaim_swap);
    ktest_run("vm.pressure", m6_test_pressure_reclaim);
    ktest_run("swap.device", m6_test_swap_device);
    ktest_run("syscall.m6_table", m6_test_syscall_table);
    ktest_run("user.m6_program", m6_test_user_program);

    pr_info("selftest: starting M7 VFS/filesystem tests");
    ktest_run("block.device", m7_test_block_device);
    ktest_run("vfs.root", m7_test_vfs_root);
    ktest_run("vfs.path", m7_test_path_resolution);
    ktest_run("vfs.file_io", m7_test_file_io);
    ktest_run("vfs.rename_unlink", m7_test_rename_unlink);
    ktest_run("vfs.permissions", m7_test_permissions);
    ktest_run("vfs.mount", m7_test_mount_unmount);
    ktest_run("vfs.page_cache", m7_test_page_cache);
    ktest_run("kfs.format", m7_test_kfs_format);
    ktest_run("kfs.persistence", m7_test_kfs_persistence);
    ktest_run("kfs.recovery", m7_test_kfs_recovery);
    ktest_run("kfs.fsck", m7_test_kfs_fsck);
    ktest_run("syscall.m7_table", m7_test_syscall_table);
    ktest_run("user.m7_program", m7_test_user_program);

    pr_info("selftest: starting M8 PCI/driver/virtio tests");
    ktest_run("pci.enum", m8_test_pci_enum);
    ktest_run("pci.ecam", m8_test_pci_ecam);
    ktest_run("pci.bars", m8_test_pci_bars);
    ktest_run("irq.vectors", m8_test_irq_vectors);
    ktest_run("dma.alloc", m8_test_dma);
    ktest_run("driver.core", m8_test_driver_core);
    ktest_run("pci.msix", m8_test_msix);
    ktest_run("virtio.blk", m8_test_virtio_blk);
    ktest_run("virtio.blk_recover", m8_test_virtio_blk_recover);
    ktest_run("virtio.input", m8_test_virtio_input);
    ktest_run("virtio.net", m8_test_virtio_net);
    ktest_run("display.vga", m8_test_display);

    pr_info("selftest: starting M9 PCI bridge/resource/INTx tests");
    ktest_run("pci.bridge", m9_test_pci_bridge);
    ktest_run("pci.resources", m9_test_pci_resources);
    ktest_run("pci.intx_route", m9_test_pci_intx_route);
    ktest_run("irq.intx", m9_test_irq_intx);
    ktest_run("irq.stress", m9_test_irq_stress);
    ktest_run("dma.stress", m9_test_dma_stress);

    pr_info("selftest: starting M10 IOMMU/hotplug/AER tests");
    ktest_run("iommu.dmar", m10_test_iommu_dmar);
    ktest_run("iommu.dma", m10_test_iommu_dma);
    ktest_run("iommu.fault", m10_test_iommu_fault);
    ktest_run("iommu.ir", m10_test_iommu_ir);
    ktest_run("pci.hotplug", m10_test_pci_hotplug);
    ktest_run("pci.hotplug_add", m10_test_pci_hotplug_add);
    ktest_run("pci.aer", m10_test_pci_aer);
    ktest_run("pci.aer_recover", m10_test_pci_aer_recover);

    pr_info("selftest: starting M11 networking tests");
    ktest_run("net.pbuf", m11_test_pbuf);
    ktest_run("net.checksum", m11_test_checksum);
    ktest_run("net.stack", m11_test_stack_init);
    ktest_run("net.loopback", m11_test_loopback);
    ktest_run("net.ipv6", m11_test_ipv6);
    ktest_run("net.fuzz", m11_test_arp_fuzz);
    ktest_run("net.dhcp", m11_test_dhcp);
    ktest_run("net.routing", m11_test_routing);
    ktest_run("net.live_sockets", m11_test_live_sockets);
    ktest_run("net.dns", m11_test_dns);
    ktest_run("net.hostfwd", m11_test_hostfwd);
    ktest_run("net.stress", m11_test_stress);
    ktest_run("syscall.m11_table", m11_test_syscall_table);
    ktest_run("user.m11_program", m11_test_user_program);

    pr_info("selftest: starting M12 loadable-module tests");
    ktest_run("module.parse", m12_test_parse);
    ktest_run("module.load", m12_test_load);
    ktest_run("module.reloc", m12_test_reloc);
    ktest_run("module.wx", m12_test_wx);
    ktest_run("module.unload", m12_test_unload);
    ktest_run("module.symbol", m12_test_symbol);
    ktest_run("module.fault", m12_test_fault);
    ktest_run("module.limit", m12_test_limit);
    ktest_run("module.init_fail", m12_test_init_fail);

    pr_info("selftest: starting M13 namespace/IPC tests");
    ktest_run("ns.init", m13_test_init);
    ktest_run("ns.uts", m13_test_uts);
    ktest_run("ns.user", m13_test_user);
    ktest_run("ns.pid", m13_test_pid);
    ktest_run("ns.mount", m13_test_mount);
    ktest_run("ns.net", m13_test_net);
    ktest_run("ipc.queues", m13_test_ipc);
    ktest_run("syscall.m13_table", m13_test_syscall_table);
    ktest_run("user.m13_program", m13_test_user_program);

    pr_info("selftest: starting M14 EEVDF scheduler tests");
    ktest_run("sched.eevdf_policy", m14_test_policy);
    ktest_run("sched.eevdf_order", m14_test_order);
    ktest_run("sched.eevdf_attrs", m14_test_attrs);
    ktest_run("sched.eevdf_fair", m14_test_fair);
    ktest_run("sched.eevdf_weighted", m14_test_weighted);
    ktest_run("sched.eevdf_latency", m14_test_latency);
    ktest_run("syscall.m14_table", m14_test_syscall_table);
    ktest_run("user.m14_program", m14_test_user_program);

    pr_info("selftest: starting M15 tracing tests");
    ktest_run("trace.core", m15_test_core);
    ktest_run("trace.ring", m15_test_ring);
    ktest_run("trace.control", m15_test_control);
    ktest_run("trace.sched", m15_test_sched);
    ktest_run("trace.irq", m15_test_irq);
    ktest_run("trace.syscall", m15_test_syscall);
    ktest_run("trace.kmod", m15_test_kmod);
    ktest_run("trace.overhead", m15_test_overhead);
    ktest_run("syscall.m15_table", m15_test_syscall_table);
    ktest_run("user.m15_program", m15_test_user_program);

    pr_info("selftest: starting M16 container tests");
    ktest_run("container.init", m16_test_init);
    ktest_run("container.create", m16_test_create);
    ktest_run("container.isolation", m16_test_isolation);
    ktest_run("container.limits", m16_test_limits);
    ktest_run("container.caps", m16_test_caps);
    ktest_run("container.seccomp", m16_test_seccomp);
    ktest_run("syscall.m16_table", m16_test_syscall_table);
    ktest_run("user.m16_program", m16_test_user_program);

    pr_info("selftest: starting M17 filesystem-view tests");
    ktest_run("syscall.m17_table", m17_test_syscall_table);
    ktest_run("container.rootfs", m17_test_container_rootfs);
    ktest_run("container.rootfs_reject", m17_test_container_rootfs_reject);
    ktest_run("vfs.chroot", m17_test_vfs_chroot);
    ktest_run("vfs.chroot_ops", m17_test_vfs_chroot_ops);
    ktest_run("user.m17_program", m17_test_user_program);

    pr_info("selftest: starting M18 virtualization tests");
    ktest_run("vmx.detect", m18_test_vmx_detect);
    ktest_run("vmx.enable", m18_test_vmx_enable);
    ktest_run("vmx.guest_hlt", m18_test_vmx_guest_hlt);
    ktest_run("vmx.guest_ept", m18_test_vmx_guest_ept);
    ktest_run("vmx.guest_vmcall", m18_test_vmx_guest_vmcall);
    ktest_run("vmx.guest_errors", m18_test_vmx_guest_errors);
    ktest_run("vmx.guest_reclaim", m18_test_vmx_guest_reclaim);

    pr_info("selftest: starting M19 live-patching and hardening tests");
    ktest_run("livepatch.register", m19_test_livepatch_register);
    ktest_run("livepatch.activate", m19_test_livepatch_activate);
    ktest_run("livepatch.quiesce", m19_test_livepatch_quiesce);
    ktest_run("livepatch.safety", m19_test_livepatch_safety);
    ktest_run("audit.ring", m19_test_audit_ring);
    ktest_run("lockdown.transitions", m19_test_lockdown_transitions);
    ktest_run("lockdown.module_gate", m19_test_lockdown_module_gate);
    ktest_run("lockdown.livepatch_gate", m19_test_lockdown_livepatch_gate);
    ktest_run("hardening.image_policy", m19_test_hardening_image_policy);

    pr_info("selftest: starting M20 user-visible audit/lockdown tests");
    ktest_run("audit.snapshot", m20_test_audit_snapshot);
    ktest_run("audit.read", m20_test_audit_read);
    ktest_run("lockdown.api", m20_test_lockdown_api);
    ktest_run("syscall.m20_table", m20_test_syscall_table);
    ktest_run("user.m20_program", m20_test_user_program);

    pr_info("selftest: starting M21 boot-lockdown and audit-persistence tests");
    ktest_run("lockdown.boot_policy", m21_test_lockdown_boot_policy);
    ktest_run("audit.persist", m21_test_audit_persist);
    ktest_run("syscall.m21_table", m21_test_syscall_table);
    ktest_run("user.m21_program", m21_test_user_program);

    pr_info("selftest: starting M22 audit-rotation and streaming tests");
    ktest_run("audit.rotation", m22_test_audit_rotation);
    ktest_run("audit.stream", m22_test_audit_stream);
    ktest_run("syscall.m22_table", m22_test_syscall_table);
    ktest_run("user.m22_program", m22_test_user_program);

    pr_info("selftest: starting M23 compiler stack-canary tests");
    ktest_run("stack.canary", m23_test_stack_canary);
    ktest_run("stack.instrumentation", m23_test_stack_instrumentation);

    pr_info("selftest: starting M24 per-CPU/per-task/user stack-canary tests");
    ktest_run("stack.percpu", m24_test_stack_percpu);
    ktest_run("stack.task", m24_test_stack_task);
    ktest_run("stack.module", m24_test_stack_module);
    ktest_run("syscall.m24_table", m24_test_syscall_table);
    ktest_run("user.m24_program", m24_test_user_program);

    pr_info("selftest: starting M25 module-signature tests");
    ktest_run("crypto.sha256", m25_test_sha256);
    ktest_run("crypto.rsa", m25_test_rsa);
    ktest_run("module.signature", m25_test_module_signature);
    ktest_run("module.enforce", m25_test_module_enforce);
    ktest_run("syscall.m25_table", m25_test_syscall_table);

    pr_info("selftest: starting M26 KASLR tests");
    ktest_run("kaslr.base", m26_test_kernel_base);
    ktest_run("kaslr.relocation", m26_test_relocations);
    ktest_run("kaslr.symbols", m26_test_symbols);
    ktest_run("kaslr.module_region", m26_test_module_region);
    ktest_run("kaslr.hhdm", m26_test_hhdm);
    ktest_run("syscall.m26_table", m26_test_syscall_table);

    pr_info("selftest: starting M27 kernel page-table isolation tests");
    ktest_run("kpti.layout", m27_test_entry_layout);
    ktest_run("kpti.user_root", m27_test_user_root);
    ktest_run("kpti.isolation", m27_test_isolation);
    ktest_run("kpti.transitions", m27_test_transitions);
    ktest_run("kpti.hhdm", m27_test_hhdm_non_global);
    ktest_run("syscall.m27_table", m27_test_syscall_table);

    pr_info("selftest: starting M28 PCID tests");
    ktest_run("pcid.feature", m28_test_feature);
    ktest_run("pcid.alloc", m28_test_alloc);
    ktest_run("pcid.cr3", m28_test_cr3);
    ktest_run("pcid.transitions", m28_test_transitions);
    ktest_run("pcid.invalidate", m28_test_invalidate);
    ktest_run("syscall.m28_table", m28_test_syscall_table);

    pr_info("selftest: starting M29 CET/shadow-stack tests");
    ktest_run("cet.cpuid", m29_test_cet_cpuid);
    ktest_run("cet.controls", m29_test_cet_controls);
    ktest_run("cet.decode", m29_test_cet_decode);
    ktest_run("shadow_stack.map", m29_test_shadow_stack_map);
    ktest_run("shadow_stack.fork_copy", m29_test_shadow_stack_fork_copy);
    ktest_run("cet.user_vector21", m29_test_user_vector21);
    ktest_run("shadow_stack.user", m29_test_shadow_stack_user);
    ktest_run("cet.ibt", m29_test_ibt);
    ktest_run("syscall.m29_table", m29_test_syscall_table);

    pr_info("selftest: starting M30 canary-rotation tests");
    ktest_run("canary.rotate", m30_test_canary_rotate);
    ktest_run("canary.user_syscalls", m30_test_canary_user_syscalls);
    ktest_run("canary.user_irq", m30_test_canary_user_irq);
    ktest_run("canary.thread_lifecycle", m30_test_canary_thread_lifecycle);
    ktest_run("syscall.m30_table", m30_test_syscall_table);

    pr_info("selftest: starting M31 module-key lifecycle tests");
    ktest_run("module_key.provision", m31_test_key_provision);
    ktest_run("module_key.multi", m31_test_key_multi);
    ktest_run("module_key.tamper", m31_test_key_tamper);
    ktest_run("module_key.rotation", m31_test_key_rotation);
    ktest_run("module_key.revoke", m31_test_key_revoke);
    ktest_run("syscall.m31_table", m31_test_syscall_table);

    pr_info("selftest: starting M32 speculation tests");
    ktest_run("spec.detection", m32_test_detection);
    ktest_run("spec.retpoline", m32_test_retpoline);
    ktest_run("spec.controls", m32_test_controls);
    ktest_run("spec.ibpb", m32_test_ibpb);
    ktest_run("spec.buffer_clear", m32_test_buffer_clear);
    ktest_run("syscall.m32_table", m32_test_syscall_table);

    pr_info("selftest: starting M33 control-flow-integrity tests");
    ktest_run("cfi.targets", m33_test_targets);
    ktest_run("cfi.syscalls", m33_test_syscall_targets);
    ktest_run("cfi.livepatch", m33_test_livepatch);
    ktest_run("cfi.module", m33_test_module);
    ktest_run("syscall.m33_table", m33_test_syscall_table);

    pr_info("selftest: starting M34 secure-boot tests");
    ktest_run("secureboot.parse", m34_test_parse);
    ktest_run("secureboot.evaluate", m34_test_evaluate);
    ktest_run("secureboot.state", m34_test_state);
    ktest_run("secureboot.audit", m34_test_audit);
    ktest_run("secureboot.lockdown", m34_test_lockdown);
    ktest_run("syscall.m34_table", m34_test_syscall_table);

    pr_info("selftest: starting M35 measured-boot tests");
    ktest_run("tpm.acpi", m35_test_acpi);
    ktest_run("tpm.startup", m35_test_startup);
    ktest_run("tpm.pcr", m35_test_pcr);
    ktest_run("tpm.measure", m35_test_measure);
    ktest_run("tpm.extend", m35_test_extend);
    ktest_run("tpm.policy", m35_test_policy);
    ktest_run("syscall.m35_table", m35_test_syscall_table);

    pr_info("selftest: starting M36 key persistence tests");
    ktest_run("keyring.certificate", m36_test_certificate);
    ktest_run("keyring.chain", m36_test_chain);
    ktest_run("keyring.expiry", m36_test_expiry);
    ktest_run("keyring.persist", m36_test_persist);
    ktest_run("keyring.store", m36_test_store);
    ktest_run("syscall.m36_table", m36_test_syscall_table);

    pr_info("selftest: starting M37 instrumentation tests");
    ktest_run("coverage.leaf_canaries", m37_test_leaf_canaries);
    ktest_run("coverage.growth", m37_test_growth);
    ktest_run("coverage.key_subsystem", m37_test_key_subsystem);
    ktest_run("coverage.recursion", m37_test_recursion);
    ktest_run("coverage.per_cpu", m37_test_per_cpu);
    ktest_run("coverage.module", m37_test_module);
    ktest_run("syscall.m37_table", m37_test_syscall_table);

    pr_info("selftest: starting M38 side-channel regression tests");
    ktest_run("sidechannel.map_isolation", m38_test_map_isolation);
    ktest_run("sidechannel.transitions", m38_test_transitions);
    ktest_run("sidechannel.retpoline", m38_test_retpoline);
    ktest_run("nospec.mask", m38_test_nospec_mask);
    ktest_run("nospec.dispatch", m38_test_nospec_dispatch);
    ktest_run("sidechannel.user_probe", m38_test_user_probe);
    ktest_run("sidechannel.cache_timing", m38_test_cache_timing);

    pr_info("selftest: starting M39 microcode tests");
    ktest_run("microcode.discovery", m39_test_discovery);
    ktest_run("microcode.policy", m39_test_policy);
    ktest_run("microcode.minimum", m39_test_minimum);
    ktest_run("microcode.report", m39_test_report);
    ktest_run("syscall.m39_table", m39_test_syscall_table);

    pr_info("selftest: starting M40 RSB/BHI tests");
    ktest_run("spec.rsb_shape", m40_test_rsb_shape);
    ktest_run("spec.rsb_accounting", m40_test_rsb_accounting);
    ktest_run("spec.bhi_decode", m40_test_bhi_decode);
    ktest_run("spec.bhi_controls", m40_test_bhi_controls);
    ktest_run("syscall.m40_table", m40_test_syscall_table);

    pr_info("selftest: starting M41 exploit-regression probes");
    ktest_run("exploit.harness", m41_test_harness);
    ktest_run("exploit.spectre_v1", m41_test_spectre_v1);
    ktest_run("exploit.spectre_v2", m41_test_spectre_v2);
    ktest_run("exploit.contract", m41_test_contract);

    pr_info("selftest: starting M42 speculation status/control tests");
    ktest_run("spec.info", m42_test_info);
    ktest_run("spec.control", m42_test_control);
    ktest_run("spec.switch", m42_test_switch);
    ktest_run("spec.report", m42_test_report);
    ktest_run("syscall.m42_table", m42_test_syscall_table);

    pr_info("selftest: starting M43 TPM-sealed key-store tests");
    ktest_run("keyseal.roundtrip", m43_test_roundtrip);
    ktest_run("keyseal.policy", m43_test_policy);
    ktest_run("keyseal.tamper", m43_test_tamper);
    ktest_run("keyseal.pcr_mismatch", m43_test_pcr_mismatch);
    ktest_run("keyseal.require", m43_test_require);
    ktest_run("syscall.m43_table", m43_test_syscall_table);

    pr_info("selftest: starting M44 remote-attestation tests");
    ktest_run("attest.quote_shape", m44_test_quote_shape);
    ktest_run("attest.pcr_binding", m44_test_pcr_binding);
    ktest_run("attest.nonce", m44_test_nonce);
    ktest_run("attest.log_replay", m44_test_log_replay);
    ktest_run("attest.denial", m44_test_denial);
    ktest_run("syscall.m44_table", m44_test_syscall_table);

    ktest_run("revocation.import", m45_test_import);
    ktest_run("revocation.replay", m45_test_replay);
    ktest_run("revocation.signature", m45_test_signature);
    ktest_run("revocation.persist", m45_test_persist);
    ktest_run("syscall.m45_table", m45_test_syscall_table);

    pr_info("selftest: starting M46 production Secure Boot tests");
    ktest_run("secureboot.prod_anchor", m46_test_prod_anchor);
    ktest_run("secureboot.test_reject", m46_test_test_reject);
    ktest_run("secureboot.rotation", m46_test_rotation);
    ktest_run("secureboot.key_policy", m46_test_key_policy);
    ktest_run("syscall.m46_table", m46_test_syscall_table);

    pr_info("selftest: starting M47 exec tests");
    ktest_run("exec.basic", m47_test_basic);
    ktest_run("exec.argv_env", m47_test_argv_env);
    ktest_run("exec.fd_cloexec", m47_test_fd_cloexec);
    ktest_run("exec.failure_atomic", m47_test_failure_atomic);
    ktest_run("exec.permissions", m47_test_permissions);
    ktest_run("syscall.m47_table", m47_test_syscall_table);

    pr_info("selftest: starting M48 signal tests");
    ktest_run("signal.delivery", m48_test_delivery);
    ktest_run("signal.mask", m48_test_mask);
    ktest_run("signal.default", m48_test_default);
    ktest_run("signal.kill", m48_test_kill);
    ktest_run("signal.fault", m48_test_fault);
    ktest_run("signal.exec_reset", m48_test_exec_reset);
    ktest_run("syscall.m48_table", m48_test_syscall_table);

    pr_info("selftest: starting M49 thread tests");
    ktest_run("thread.clone", m49_test_thread_clone);
    ktest_run("thread.shared_vm", m49_test_thread_shared_vm);
    ktest_run("thread.futex", m49_test_thread_futex);
    ktest_run("thread.exit", m49_test_thread_exit);
    ktest_run("smp.user_run", m49_test_smp_user_run);
    ktest_run("smp.tlb", m49_test_smp_tlb);
    ktest_run("syscall.m49_table", m49_test_syscall_table);

    pr_info("selftest: starting M50 mount tests");
    ktest_run("mount.bind_dir", m50_test_bind_dir);
    ktest_run("mount.bind_file", m50_test_bind_file);
    ktest_run("mount.bind_ns", m50_test_bind_ns);
    ktest_run("mount.overlay_read", m50_test_overlay_read);
    ktest_run("mount.overlay_copyup", m50_test_overlay_copyup);
    ktest_run("mount.overlay_whiteout", m50_test_overlay_whiteout);
    ktest_run("syscall.m50_table", m50_test_syscall_table);

    pr_info("selftest: starting M51 interrupt-affinity/PRT tests");
    ktest_run("irq.affinity_set", m51_test_irq_affinity_set);
    ktest_run("irq.affinity_delivery", m51_test_irq_affinity_delivery);
    ktest_run("irq.msi_affinity", m51_test_irq_msi_affinity);
    ktest_run("acpi.bridge_prt", m51_test_acpi_bridge_prt);
    ktest_run("acpi.prt_fallback", m51_test_acpi_prt_fallback);
    ktest_run("syscall.m51_table", m51_test_syscall_table);

    pr_info("selftest: starting M52 coverage tests");
    ktest_run("coverage.collect", m52_test_collect);
    ktest_run("coverage.edge_unique", m52_test_edge_unique);
    ktest_run("coverage.dump", m52_test_dump);
    ktest_run("coverage.module", m52_test_module);
    ktest_run("coverage.normalize", m52_test_normalize);
    ktest_run("syscall.m52_table", m52_test_syscall_table);

    pr_info("selftest: starting M53 fuzzing tests");
    ktest_run("fuzz.corpus_replay", m53_test_corpus_replay);
    ktest_run("fuzz.coverage_feedback", m53_test_coverage_feedback);
    ktest_run("fuzz.syscall_bounds", m53_test_syscall_bounds);
    ktest_run("fuzz.parser_seed", m53_test_parser_seed);
    ktest_run("fuzz.timeout", m53_test_timeout);
    ktest_run("fuzz.crash_triage", m53_test_crash_triage);
    ktest_run("syscall.m53_table", m53_test_syscall_table);

    pr_info("selftest: starting M54 performance-budget/CI tests");
    ktest_run("perf.getpid", m54_test_perf_getpid);
    ktest_run("perf.fork", m54_test_perf_fork);
    ktest_run("perf.vfs", m54_test_perf_vfs);
    ktest_run("perf.futex", m54_test_perf_futex);
    ktest_run("perf.report", m54_test_perf_report);
    ktest_run("ci.contract", m54_test_ci_contract);
    ktest_run("syscall.m54_table", m54_test_syscall_table);

    paging_report_kpti();
    paging_report_pcid();
    cet_report();
    cfi_report();
    stack_protector_rotation_report();
    module_keyring_report();

    trace_report();
    coverage_report();
    perf_selftest_finish();
    perf_report();

#if CONFIG_PANIC_TEST
    if (ktest_failed_count() == 0) {
#if CONFIG_CANARY_TEST == 2
        m24_module_canary_panic_probe();
#elif CONFIG_CANARY_TEST
        m23_canary_panic_probe();
#else
        m1_panic_injection();
#endif
    } else {
        pr_warn("panic injection skipped because a self-test failed");
    }
#endif

    ktest_print_summary();
#if CONFIG_FUZZ
    if (ktest_failed_count() == 0 && fuzz_boot_requested()) {
        fuzz_boot_user();
    }
#endif
    ktest_exit();
}
