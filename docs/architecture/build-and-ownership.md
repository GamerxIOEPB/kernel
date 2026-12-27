# Build and ownership

Covers the compilation model, source map, coverage and fuzzing instrumentation, performance measurement, and subsystem ownership boundaries. See the [architecture overview](README.md).

## Compilation model

The build uses GCC in freestanding mode with:

- `-fPIE -mcmodel=small`, so the kernel can be linked at address 0 and
  relocated into the top 2 GiB;
- `-mno-red-zone`, because exception and future interrupt paths use the same
  stack;
- `-mno-sse -mno-mmx -mno-80387`, so the kernel does not depend on FPU state
  that Limine does not define;
- `-fstack-protector-all -mstack-protector-guard=tls
  -mstack-protector-guard-reg=fs`, which instruments every kernel and module
  function against the TLS guard at `%fs:0x28`;
- `-finstrument-functions`, which emits the `__cyg_profile_func_enter/exit`
  hooks for the function-entry coverage engine, and `-fno-partial-inlining`,
  which keeps the instrumented prologue attached to its source function;
- `-fno-asynchronous-unwind-tables -fno-unwind-tables`, no unwinder tables;
- `-fno-optimize-sibling-calls`, so test call frames remain visible to the
  frame-pointer unwinder;
- `-fcf-protection=branch`, ENDBR64 at every valid indirect-branch target;
- `-ffreestanding`, no hosted C library assumptions.

The linker uses `-nostdlib -static -pie -z noexecstack
-z max-page-size=0x1000 --build-id=none` and the kernel linker script. No
`libgcc` or host `libc` is linked. `nm -u` on each final ELF is empty, and
`readelf -r` reports only the relative relocations consumed by Limine.

## Source map

| Path | Responsibility |
| --- | --- |
| `kernel/arch/x86_64/entry.asm` | Stack switch and C entry |
| `kernel/arch/x86_64/ap_entry.asm` | Limine AP trampoline entry and kernel stack/CR3 switch |
| `kernel/arch/x86_64/context.asm` | Scheduler context switch and new-thread trampoline |
| `kernel/arch/x86_64/usermode.asm` | Ring-3 entry, syscall gate, and `iretq` return |
| `kernel/arch/x86_64/kmod.asm` | Guarded module-call save/resume stub |
| `kernel/arch/x86_64/stack_chk.asm` | Assembly `__stack_chk_fail` tail jump to the C failure path |
| `kernel/arch/x86_64/segments.asm` | GDT load, IDT stubs, conditional `swapgs`, test fault helpers |
| `kernel/arch/x86_64/serial.c` | COM1 polling driver |
| `kernel/arch/x86_64/cpu.c` | CPUID, MSR/CR controls, CET detection and enablement, CPU report |
| `kernel/arch/x86_64/gdt.c` | Per-CPU GDT, TSS, IST stacks |
| `kernel/arch/x86_64/idt.c` | 256-entry IDT and IST wiring plus test-only DPL-3 gate install/restore hooks |
| `kernel/arch/x86_64/exceptions.c` | Dispatch, probes, page-fault decode, user #CP termination, shadow-stack fault accounting, IRQ-exit hook |
| `kernel/arch/x86_64/cet.c` | #CP cause decode and CET/shadow-stack accounting and reporting |
| `kernel/arch/x86_64/pic.c` | 8259 remap and mask |
| `kernel/arch/x86_64/apic.c` | MMIO window, LAPIC, I/O APIC, HPET, IPI send |
| `kernel/arch/x86_64/timer.c` | LAPIC timer calibration, per-CPU 100 Hz tick, monotonic clock |
| `kernel/arch/x86_64/paging.c` | Kernel and per-process PML4s, HHDM/image maps, root walk/map/protect/unmap, TLB shootdown |
| `kernel/arch/x86_64/vmx.c` | Intel VMX/EPT detection, VMXON/VMXOFF, VMCS/EPT setup, guest launch, frame reclamation |
| `kernel/arch/x86_64/vmx_guest.asm` | VMX launch trampoline and three tiny 64-bit guest images |
| `kernel/arch/x86_64/qemu_exit.c` | `isa-debug-exit` protocol |
| `kernel/mm/pmm.c` | Physical frame allocator, reservations, reclamation |
| `kernel/mm/heap.c` | Fixed 8 MiB first-fit heap |
| `kernel/mm/slab.c` | Page-backed slab caches |
| `kernel/mm/vm.c` | VMAs, mmap/munmap/mprotect, faults, page cache, COW clone, reclaim, CET shadow-stack VMA create/fork-copy/guards |
| `kernel/mm/swap.c` | ATA swap slots, header, bitmap, RAM fallback |
| `kernel/mm/dma.c` | Coherent DMA region allocator and physical lookup |
| `kernel/block.c` | Named block-device registry over ATA master/slave, RAM devices, and virtio-blk |
| `kernel/vfs.c` | VFS objects, path/mount resolution, anchored roots and `..` clamping, permissions, files, initramfs/rootfs cpio unpack, reference binds with recursive and read-only views, bind-cycle rejection, overlay mount validation, and object/reference accounting |
| `kernel/fs/tmpfs.c` | tmpfs root/mount implementation |
| `kernel/fs/kfs.c` | KFS format, inodes/directories, journal, replay, fsck |
| `kernel/pci.c` | PCI enumeration, ECAM/legacy config access, BARs, PCIe slot hotplug, AER, MSI/MSI-X, driver binding, bridge/root/swizzle route resolution with source tracking, and MSI/MSI-X destination updates |
| `kernel/iommu.c` | VT-d DMAR/DRHD parse, root/context tables, identity and restricted domains, QI, IR, faults |
| `kernel/driver.c` | Driver initialization order and bound-device reporting |
| `kernel/display.c` | PCI class-`0x03` display driver over the Limine framebuffer |
| `kernel/drivers/virtio_pci.c` | Legacy and modern virtio PCI transports, virtqueues, MSI setup |
| `kernel/drivers/virtio_blk.c` | Virtio block driver and `vda`/`vdb` block devices |
| `kernel/drivers/virtio_net.c` | Virtio-net raw frame TX/RX |
| `kernel/drivers/virtio_input.c` | Modern virtio-input keyboard driver |
| `kernel/drivers/ata.c` | ATA PIO primary-master/slave block I/O |
| `kernel/boot.c` | Limine requests, boot/MP snapshot, accessors, report |
| `kernel/acpi.c` | RSDP/RSDT/XSDT/FADT/MADT/HPET discovery |
| `kernel/acpi_pci.c` | Root and per-bridge DSDT/SSDT `_PRT`/`PRTA` parsing, `_BBN`/root-HID bridge association, `_CRS`/`_UID` GSI-link resolution, route dump, and test-only AML fixture load/restore |
| `kernel/irq.c` | External IRQ registry, dispatch, stats, LAPIC EOI, legacy-GSI and MSI/MSI-X affinity with per-CPU delivery counters, and route reporting |
| `kernel/percpu.c` | Per-CPU state, `%gs` base, stack bounds and guards |
| `kernel/smp.c` | MP startup, IPIs, cross-CPU calls, TLB shootdown |
| `kernel/sched.c` | Per-CPU EEVDF run queues, threads, context switch, user SSP save/restore, preemption, inspection |
| `kernel/eevdf.c` | EEVDF policy: nice weights, vruntime, eligibility, deadlines, pick |
| `kernel/trace.c` | Per-CPU overwrite rings, tracepoints, stats, control/read API |
| `kernel/audit.c` | Fixed 32-record overwrite audit ring, sequence/wrap accounting, validated reads, persistent log with bounded rotation/retention, boot-id discovery, sync, and streaming reads |
| `kernel/lockdown.c` | Monotonic lockdown levels, boot-parameter parsing/application, module and live-patch enforcement gates, stats |
| `kernel/livepatch.c` | Five-byte entry live-patch registry, validated apply/rollback, AP quiescence, stats |
| `kernel/module.c` | Limine module snapshot into a static 2 MiB arena |
| `kernel/module_loader.c` | ET_REL parse/layout/relocations, masked export table, slots, W^X, lifecycle, fault recovery, mandatory signature enforcement, selftest-only verified/unchecked entries, and lock-free module ownership lookup |
| `kernel/module_signature.c` | 320-byte trailer parsing, keyring-mediated key acquisition, and RSA-2048 PKCS#1 v1.5 + SHA-256 verification |
| `kernel/module_keyring.c` | Eight-slot RSA-2048 signing keyring: fingerprint-validated provisioning, certificate-chain import, validity windows and terminal expiry, checksummed persistent store with tombstones, atomic rotation, permanent revocation, verification accounting, audit, and report |
| `kernel/crypto/sha256.c` | One-shot and streaming SHA-256 |
| `kernel/crypto/rsa.c` | Public-only 2048-bit RSA and strict PKCS#1 v1.5 verification |
| `kernel/ns.c` | Namespace registry/proxies, initial namespaces, unshare, user UID/GID mapping, stats |
| `kernel/ipc.c` | Namespace-scoped SysV-style message queues, control commands, stats |
| `kernel/elf.c` | ELF64 validation and segment description |
| `kernel/user.c` | Processes and M49 thread groups, address spaces, ELF loading, atomic exec staging/rollback/commit, bounded argv/env stacks, fork/waitpid with signal status encoding, descriptors including `O_CLOEXEC`, checked copies, signal lifecycle/fork/exec reset, shadow-stack lifecycle and SSP capture, per-process SSBD policy inheritance/teardown, and clone/futex/set_tid_address with per-thread FS/SSP restore and clear-tid join |
| `kernel/signal.c` | Bounded signal engine: per-process dispositions/masks/pending bits, sanitized uncatchable `SIGKILL`/`SIGSTOP`, validated user frame build and `sigreturn` restore, syscall/interrupt-return async delivery, CPL3 fault delivery, default terminate/ignore/stop/continue actions, frame cookies, and statistics |
| `kernel/syscall.c` | Syscall table (85 calls), handlers including `spec_info`/`spec_control`, `attest_quote`/`attest_log`, `revocation_apply`, `execve`, the five M48 signal calls, clone/futex/set_tid_address, and the M50 bind/recursive/read-only/overlay `mount` dispatch, bounded exec-vector copies, async signal delivery hook, speculative-index masks, `nospec_masks` reporting, MSR setup, and statistics |
| `kernel/debug/console.c` | Serial-first, spinlock-serialized console multiplexer |
| `kernel/debug/log.c` | Log-level prefixing |
| `kernel/debug/panic.c` | Panic report and halt/exit |
| `kernel/debug/symbols.c` | Symbol table validation and lookup |
| `kernel/debug/unwind.c` | Frame-pointer capture and trace printing |
| `kernel/drivers/fb_console.c` | Framebuffer text console and pixel helpers |
| `kernel/lib/string.c` | Freestanding memory/string routines |
| `kernel/lib/printf.c` | Formatter |
| `kernel/tests/ktest.c` | Test registration, reporting, exit |
| `kernel/tests/selftests.c` | M0–M54 test order and panic injection hook |
| `kernel/tests/m0_tests.c` | Thirteen M0 boot/library tests |
| `kernel/tests/m1_tests.c` | Fifteen M1 CPU/exception/diagnostic tests |
| `kernel/tests/m2_tests.c` | Nineteen PMM/paging/heap/slab tests |
| `kernel/tests/m3_tests.c` | Ten ACPI/APIC/IRQ/timer tests |
| `kernel/tests/m4_tests.c` | Ten SMP/IPI/scheduler tests |
| `kernel/tests/m5_tests.c` | Five ELF/syscall/ring-3 tests |
| `kernel/tests/m6_tests.c` | Ten VM/VMA/fault/page-cache/COW/reclaim/swap/ring-3 tests |
| `kernel/tests/m7_tests.c` | Fourteen block/VFS/tmpfs/KFS/syscall/ring-3 tests |
| `kernel/tests/m8_tests.c` | Twelve PCI/ECAM/BAR/IRQ/DMA/driver/MSI-X/virtio/display tests |
| `kernel/tests/m9_tests.c` | Six bridge/resource/INTx/IRQ-stress/DMA-stress tests |
| `kernel/tests/m10_tests.c` | Eight DMAR/DMA/fault/IR/hotplug/AER tests |
| `kernel/tests/m11_tests.c` | Fourteen packet-buffer/checksum/stack/loopback/IPv6/fuzz/DHCP/routing/live/DNS/host-forwarded/stress/syscall/ring-3 tests |
| `kernel/tests/m12_tests.c` | Nine module parse/load/relocation/W^X/unload/symbol/fault/limit/init-failure tests |
| `kernel/tests/m13_tests.c` | Nine namespace registry/UTS/user/PID/mount/network/IPC/syscall/ring-3 tests |
| `kernel/tests/m14_tests.c` | Eight EEVDF policy/order/attribute/fairness/weighted/latency/syscall/ring-3 tests |
| `kernel/tests/m15_tests.c` | Ten tracing core/ring/control/scheduler/IRQ/syscall/module/overhead/syscall/ring-3 tests |
| `kernel/tests/m16_tests.c` | Eight container core/lifecycle/isolation/limit/capability/seccomp/ABI/ring-3 tests |
| `kernel/tests/m17_tests.c` | Six chroot/rootfs/rooted-operation/ABI/ring-3 tests |
| `kernel/tests/m18_tests.c` | Seven VMX detection/lifecycle/HLT/EPT/VMCALL/error/reclamation tests |
| `kernel/tests/m19_tests.c` | Nine live-patch/audit/lockdown/gate/hardening tests |
| `kernel/tests/m20_tests.c` | Five user-visible audit snapshot/read, lockdown API, syscall-table/seccomp, and ring-3 tests |
| `kernel/tests/m21_tests.c` | Four boot-lockdown policy, persistent-audit, sync syscall-table/seccomp, and ring-3 tests |
| `kernel/tests/m22_tests.c` | Four audit rotation/retention, streaming-reader, stream syscall-table/seccomp, and ring-3 tests |
| `kernel/tests/m23_tests.c` | Two global stack-canary guard/instrumentation tests plus the kernel-canary-only overflow probe |
| `kernel/tests/m24_tests.c` | Five TLS per-CPU/per-task/module/ABI/userland tests plus the module-canary panic probe |
| `kernel/tests/m25_tests.c` | Five SHA-256, RSA, trailer, loader-enforcement, and ABI tests |
| `kernel/tests/m26_tests.c` | Six KASLR base, relocation, symbol-bias, module-arena, HHDM, and ABI tests |
| `kernel/tests/m27_tests.c` | Six KPTI entry-layout, user-root, isolation, transition, HHDM, and ABI tests |
| `kernel/tests/m28_tests.c` | Six PCID feature-gating, allocator, tagged-CR3, transition, invalidation/fallback, and ABI tests |
| `kernel/tests/m29_tests.c` | Nine CET CPUID/control/decode, shadow-stack map/fork-copy, software vector-21, ring-3 workload, IBT, and ABI tests |
| `kernel/tests/m30_tests.c` | Five rotation roundtrip, ring-3 syscall, user-origin IRQ, thread seed/retire/reseed, and ABI tests |
| `kernel/tests/m31_tests.c` | Six keyring boot/key-2 provisioning, multi-key verification, tamper denial, atomic rotation, permanent revocation, and ABI tests plus the keyring report/audit diagnostics |
| `kernel/tests/m32_tests.c` | Six CPUID/MSR detection and policy, retpoline thunk/call-site, control-writability, IBPB, buffer-clear/VM-entry-flush, and ABI tests plus the speculation diagnostics |
| `kernel/tests/m33_tests.c` | Five typed-target, syscall-target, live-patch, module, and ABI tests plus the CFI diagnostics |
| `kernel/tests/m34_tests.c` | Six Secure Boot parse, policy-matrix, state, audit, lockdown, and ABI tests |
| `kernel/tests/m35_tests.c` | Seven ACPI/CRB, startup, PCR replay, measurement, extend, policy, and ABI tests |
| `kernel/tests/m36_tests.c` | Six certificate, chain, expiry, persistence, store-validation, and ABI tests plus the keyring report |
| `kernel/tests/m37_tests.c` | Seven leaf-canary, coverage-growth, key-subsystem, recursion, per-CPU, module-coverage, and ABI tests plus the final coverage report |
| `kernel/tests/m38_tests.c` | Seven map-isolation, transition, retpoline, exhaustive nospec-mask, dispatch/export, privileged-read probe, and cache-timing calibration tests plus the M38 markers |
| `kernel/tests/m39_tests.c` | Five microcode discovery, policy-parsing, model-floor/override, read-only-report, and ABI tests plus the M39 markers |
| `kernel/tests/m40_tests.c` | Five RSB-shape, RSB-accounting, BHI-decode, BHI-control, and ABI tests plus the M40 markers |
| `kernel/tests/m41_tests.c` | Four probe-harness, Spectre-v1, Spectre-v2, and contract/ABI tests plus the M41 markers; loads, waits for, and validates `/bin/specprobe` |
| `kernel/tests/m42_tests.c` | Five info, control, switch, report, and ABI-transition tests plus the M42 markers; runs `/bin/specprobe` mode 5 and validates its record |
| `kernel/tests/m43_tests.c` | Six AES-GCM/roundtrip, policy, tamper, PCR-mismatch, require, and ABI tests plus the M43 markers |
| `kernel/tests/m44_tests.c` | Six quote-shape, PCR-binding, nonce, log-replay, denial, and ABI tests plus the M44 markers; runs `/bin/attestprobe` and validates its KFS bundle on a ready TPM |
| `kernel/tests/m45_tests.c` | Five import, replay, signature, persistence, and ABI tests plus the M45 markers; runs `/bin/revocationctl` and `/bin/m45module` from a mounted KFS image |
| `kernel/tests/m46_tests.c` | Five production-anchor, test-chain-rejection, rotation, key-policy, and ABI tests plus the M46 markers |
| `kernel/tests/m47_tests.c` | Six basic, argv/env, close-on-exec, atomic-failure, permission/immutable-image, and ABI/leak-accounting tests; loads `/bin/exectest` and validates its scenarios |
| `kernel/tests/m48_tests.c` | Seven delivery, mask/pending/storm, default-action/wait-status, kill-permission/`SIGKILL`, fault-signal, exec-reset/forged-frame, and ABI/leak-accounting tests; loads `/bin/sigtest` in six modes and validates signal statistics |
| `kernel/tests/m49_tests.c` | Seven clone, shared-VM, futex, exit/EAGAIN, multi-CPU-run, TLB-stress, and ABI/leak-accounting tests; loads `/bin/threadtest` in seven modes and validates thread, futex, and per-CPU statistics |
| `kernel/tests/m50_tests.c` | Seven bind-directory/file/namespace, overlay read/copy-up/whiteout, and ABI/leak-accounting tests; loads `/bin/mounttest` in six scenarios, checks mount-table exhaustion and rejection paths, and requires exact-zero mount/superblock/inode/dentry/file deltas |
| `kernel/tests/m51_tests.c` | Six legacy affinity-set, real INTx delivery, MSI/MSI-X affinity, bridge-`_PRT`, fallback, and ABI tests; builds test-only AML fixtures, validates live route restoration, and checks per-CPU delivery counters; M52 adds the separate coverage tests below |
| `kernel/tests/m52_tests.c` | Six collection, edge-coalescing, dump-validation, module-range, normalization, and ABI tests; runs only the collector assertions in COVERAGE builds and checks the inactive contract otherwise |
| `kernel/tests/m53_tests.c` | Seven deterministic-replay, coverage-feedback, syscall-bound, parser-seed, watchdog, triage-minimization, and ABI tests; loads `/bin/fuzz` for the probe in FUZZ builds and checks the inactive view otherwise |
| `kernel/tests/m54_tests.c` | Seven calibrated-TSC performance-probe, user-probe parsing, VFS/tmpfs/TCP/block leak, deterministic report/budget, CI-contract, and ABI tests |
| `include/kernel/acpi_pci.h` | Bus-keyed route structures, bridge/root/swizzle source enum, lookup/dump API, and test-only fixture hooks |
| `include/kernel/irq.h` | GSI/MSI route and affinity structures, mask/destination/delivery APIs, and route report hook |
| `kernel/aes_gcm.c` | AES-256-GCM key expansion, GHASH, AAD encryption/decryption, and constant-time tag comparison |
| `kernel/keyseal.c` | Key-store envelope create/open, boot-policy parsing, TPM seal/unseal orchestration, persistence, audit, and statistics |
| `kernel/attest.c` | Nonce-bound quote-header/payload assembly, PCR selection and digest, TPM/test backend dispatch, serialized generation, log chunking, audit, and statistics |
| `kernel/revocation.c` | `KREVB001` bundle parse/validation, RSA-2048/SHA-256 signature verification, atomic keyring apply, boot seed/apply, status/report, audit, and statistics |
| `kernel/secureboot.c` | UEFI Secure Boot state/audit probe, bounded `db` read and X.509 fingerprint match, observed-anchor classification, production policy, report, and denial reason |
| `include/kernel/secureboot.h` | Secure Boot state/policy/anchor enums, probe/apply/report/anchor APIs, statistics, and the compiled anchor-header contract |
| `include/kernel/aes_gcm.h` | AES-256-GCM context, nonce/tag sizes, and encrypt/decrypt API |
| `include/kernel/keyseal.h` | Envelope layout, policy/state constants, boot application, persistence, and report API |
| `include/kernel/attest.h` | Quote/log limits, backend enum, PCR selection helpers, TPM hook API, test hooks, and report structures |
| `include/kernel/revocation.h` | Bundle layout/limits, revocation-key fingerprint, boot/apply/status API, and report structures |
| `kernel/fs/overlay.c` | Bounded overlay parser, upper-first lookup/readdir, file and parent copy-up, `.wh.`/`.wh..wh..opq` whiteouts, create/mkdir/unlink/rmdir/rename/truncate/setattr/sync, and superblock lifecycle |
| `include/kernel/overlay.h` | Overlay option/layer structures, the four-lower limit, parser, and mount API |
| `kernel/microcode.c` | Intel IA32_BIOS_SIGN_ID discovery, vendor/CPU gating, family/model/stepping floor table, `off`/`warn`/`require` policy, per-CPU observation/agreement, self-test revision override, audit, and report |
| `include/kernel/microcode.h` | Microcode policy/status/info API, MSR 0x8b, table evaluation, and the self-test revision hook |
| `kernel/speculation.c` | CPUID/IA32_ARCH_CAPABILITIES detection, conservative vulnerability policy, per-CPU IA32_SPEC_CTRL/IA32_TSX_CTRL programming, IBPB, VERW exit hooks, L1TF VM-entry flush, RSB fill/accounting, BHI decode/control, the versioned status snapshot, per-process SSBD control/policy helpers, scheduler apply/restore, counters, and report |
| `kernel/arch/x86_64/retpoline.asm` | Fifteen register-specific retpoline thunks for the `-mindirect-branch=thunk-extern` kernel build |
| `kernel/arch/x86_64/rsb.asm` | Bounded 32-call return-stack-buffer fill sequence used on context switch, ring-3 exit, and VM entry |
| `kernel/stack_protector.c` | TLS guard generation, per-CPU/BSP/thread FS binding, ring-3 rotation with reason counters, thread seed/retire, check API, failure attribution, and fail-closed failure path |
| `kernel/instrumentation.c` | Generated `.kfncov` table parse, PIE-bias translation, exact address hash, per-CPU coverage/counters/cache, recursion guard, module text-range registry, prologue probe, and report; M52 adds the separate trace-pc collector below |
| `kernel/coverage.c` | M52 trace-pc collector: range-normalized PCs and `(previous, current)` edges, per-CPU four-way bounded tables, global unique-edge bitmap, module text-range registration, merged sorted dump records, FNV checksum, and loss counters |
| `kernel/fuzz.c` | M53 corpus parser, coverage-view allocation/publication, parser probes, deterministic mutation, edge-set checksum, watchdog, triage minimization/formatting, boot diversion, and driver launch |
| `include/kernel/fuzz.h` | M53 view/corpus/driver constants, corpus/feedback/edgeset/watchdog/triage structures, and kernel API |
| `kernel/perf.c` | M54 calibrated-TSC probe store, phase hooks, cell naming, statistics, synthetic budget comparison, and deterministic `[PERF]`/`perf:` report formatting |
| `include/kernel/perf.h` | M54 probe IDs, sample/budget structures, calibrated-TSC conversion, cell/probe API, and report formatting contract |
| `include/kernel/ci_contract.h` | M54 generated CI contract macros matching `docs/ci-contract.json` |
| `include/kernel/coverage.h` | M52 dump version/magic, table capacities, normalized key encoding, instrumentation attributes, collector/dump API, and test hooks |
| `kernel/arch/x86_64/instrumentation.asm` | ENDBR64 `__cyg_profile_func_enter/exit` stubs that jump to the non-instrumented callback bodies |
| `kernel/tests/m19_livepatch_targets.asm` | Self-test-only five-byte NOP-sled patch targets; excluded from release builds |
| `kernel/tests/m29_cet_targets.asm` | Self-test-only ENDBR-valid/invalid indirect targets and the no-error vector-21 test stub; excluded from release builds |
| `kernel/container.c` | Container pool, namespace composition, private tmpfs root, rootfs seeding, accounting, capabilities, seccomp |
| `kernel/net/` | Packet buffers, checksums, Ethernet/ARP, IPv4/IPv6, ICMP/ICMPv6, UDP, TCP, sockets, DHCP, DNS, and the device/route core |
| `kernel/drivers/e1000.c` | Polled Intel 82540EM e1000 network driver |
| `kernel/main.c` | Boot orchestration, first-statement stack-guard initialization and later BSP rebind, IOMMU placement, namespace/IPC initialization, container initialization, tracing initialization, virtualization initialization, audit/lockdown/live-patch initialization, boot lockdown application, microcode initialization/policy/verification/report, persistent audit sync/rotation/streaming, loadable-module and keyring initialization, keyseal policy application and release boot integration, revocation boot apply/reporting, attestation initialization/reporting, speculation initialization and reporting, CET user-shadow-stack enablement, rotation report, instrumentation initialization, and M39/M40/M41/M42/M43/M44/M45/M46/M47/M48/M49/M50/M51 ordering |
| `kernel/linker.lds` | Base-0 PIE layout, page-aligned `.entry.text`, `PT_DYNAMIC`, `.dynamic` before `.data`, `.got` inputs in `.data`, `__ksymtab` and fixed-size `.kfncov` reservations |
| `tools/gen-symbols.py` | Two-pass link-time runtime symbol table generator |
| `tools/gen-functions.py` | Sorted `.kfncov` function-address table generator for the second link |
| `tools/check-instrumentation.py` | Host audit gate for ENDBR64 and TLS-canary prologues over kernel/module C objects, including the pre-bootstrap M52 callback |
| `tools/coverage-report.py` | M52 dump parser/checksum verifier, ELF trace-pc block and direct-branch reconstruction, `addr2line` symbolization, per-subsystem line/branch report, JSON baseline writer, and tolerance gate |
| `tools/fuzz-run.py` | M53 host campaign runner: corpus packaging, boot/replay/campaign/hang-probe commands, `KEEP` merge, wall-clock budget, crash/timeout triage, restart, and JSON report |
| `tools/make-fuzz-corpus.py` | M53 deterministic seed and hang corpus generator/validator with the shared FNV checksum and bounded container layout |
| `tools/perf-budget.py` | M54 performance-report validator and cell-baseline gate with TCG/KVM tolerances, fail-closed missing baseline/cell handling, synthetic checks, and JSON/report output |
| `tools/ci-contract.py` | M54 CI contract validator, generated-header checker, and workflow consistency self-test |
| `tools/ci-local.sh` | M54 local parity runner for required checks, TCG matrix, coverage, fuzz smoke, evidence hashes, and nightly KVM |
| `tools/check-docs.py` | M54 active-documentation local-link and code-fence checker |
| `tools/check-evidence-hashes.py` | M54 frozen Stage 1 evidence SHA-256 manifest verifier |
| `docs/ci-contract.json` | M54 authoritative CI jobs, required checks, artifacts, fuzz limits, performance settings, and local parity contract |
| `docs/perf-baseline.json` | M54 versioned cell-specific boot/self-test and microbenchmark budget baseline |
| `.github/workflows/ci.yml` | M54 hosted required jobs, self-hosted/nightly KVM job, artifact uploads, and recorded hosted `/dev/kvm` skip |
| `uapi/fuzz.h` | M53 shared read-only view and versioned corpus/entry/syscall-op layout; no syscall and no stable ABI change |
| `.github/workflows/nightly-fuzz.yml` | M54 scheduled/manual nightly fuzz-smoke workflow with bounded `FUZZ=1` campaign and corpus artifact upload |
| `tools/instrumentation-exceptions.txt` | Documented canary exceptions for bootstrap guard machinery, the M30 rotation test, and the pre-bootstrap M52 sanitizer callback |
| `tools/make-initramfs.sh` | Reproducible newc cpio initramfs builder |
| `tools/make-iso.sh` | Installs the kernel and sixteen modules into the hybrid ISO |
| `tools/sign-module.py` | Deterministic RSA-2048/SHA-256 module signer, verifier, and stripper |
| `tools/make-key-certs.py` | Per-build RSA key/certificate fixture generator and canonical certificate-chain header writer |
| `include/kernel/module_certificate.h` | Canonical 608-byte certificate body/signature layout, chain-depth, store, and state constants |
| `include/kernel/nospec.h` | Always-inline branchless `cmpq`/`sbbq` speculative-index mask helpers for syscall dispatch and module export lookup |
| `tools/make-signature-gate.sh` | Builds unsigned or tampered release-like ISOs by replacing only `/boot/m12sample.elf` |
| `certs/m25-test-key.json` | Committed test-only RSA key for reproducible module fixtures; not a production trust anchor |
| `certs/m31-test-key.json` | Committed test-only RSA key-2 rotation/revocation fixture; not a production trust anchor |
| `tools/check-kaslr.py` | Static ET_DYN/PT_DYNAMIC/RELATIVE/DF_1_PIE gate |
| `tools/check-kaslr-logs.py` | Multi-log distinct-base and plus-or-minus module-arena gate |
| `tools/verify-quote.py` | Dependency-free M44 attestation bundle parser and ECDSA/nonce/PCR/log-replay verifier |
| `tools/make-revocation-fixtures.py` | Per-build M45 revocation/module/alternate RSA keys and signed `KREVB001` bundle fixture generator with an OpenSSL fallback |
| `tools/make-prod-key-hierarchy.sh` | Throwaway M46 offline root/intermediate/release/old hierarchy generator and chain verifier under an ignored directory |
| `tools/make-secureboot-anchor.py` | M46 compiled anchor-header generator that accepts one public certificate, records its SHA-256 and subject, and rejects test-labelled production subjects |
| `tools/sign-boot-chain.sh` | M46 hierarchy/key-match check, PE signing, KMODSIG1 module signing, signed chain manifest, and PK/KEK/db enrollment-payload generator with rotation support |
| `tools/make-exec-fixtures.py` | M47 initramfs-only exec fixture generator: copies one user ELF into the good images, sets the `execnoexec` mode, emits a non-ELF and a W\|X `PT_LOAD` image, and seeds the chroot target |
| `tools/m11-peer.py` | Host TCP/UDP echo and DNS peer for the M11 live tests |
| `tools/test-qemu.sh` | QEMU boot harness, swap/KFS/virtio-blk disks, bridge/e1000/ivshmem/IOMMU/root-port/e1000e topology, M11 peer/host-forwarded ports, M12–M54 module paths, KASLR ELF/log gates, instrumentation/coverage markers, KPTI entry/transition, PCID, CET, rotation, keyring/certificate/store, speculation, M38 side-channel/nospec/probe/timing markers, M39 microcode markers and require/require-ok/denial gates, M40 RSB/BHI markers, M41 probe markers, M42 status/control markers, M43 keyseal seal/unseal/fallback/require/tamper/PCR markers, M44 attestation swtpm/bundle/verifier markers, M45 revocation seed/unseal/no-bundle markers and variant-ISO selection, M46 production-anchor/test-rejection/rotation/old-key markers and variant-ISO selection, M47 exec/leak markers and initramfs fixture checks, M48 signal/ABI/leak markers and `/bin/sigtest` checks, M49 thread/futex/SMP/TLB markers and `/bin/threadtest` checks, M50 bind/overlay/ref/leak markers and `/bin/mounttest` checks, M51 affinity/`_PRT`/MSI markers and the historical 383-test/release gates; M52 coverage markers and the 389-test coverage gate; M53 fuzz markers and the 396-test fuzz gate; M54 perf/CI markers and the 403-test gate, `QEMU_CPU` override, VMX capability checks, audit/lockdown/livepatch/TLS-canary/signature release markers, persistent-audit, rotation/streaming, canary, module-canary, boot-lockdown, key-lifecycle, key-store, keyseal, attestation, revocation, secureboot-anchor, speculation-policy, and unsigned/tampered signature gates, input/hotplug/AER monitor injection, result-marker validation |
| `include/` | Kernel headers and freestanding C headers |
| `uapi/syscall.h` | Shared non-Linux syscall ABI for kernel and userland; 85 calls with `spec_info`/`spec_control`, `attest_quote`/`attest_log`, `revocation_apply`, `execve`, the five signal calls, and clone/futex/set_tid_address, frozen M24–M41 bounds at 71, pinned M42/M43 bounds at 73, the M44 bound at 75, the M45/M46 bound at 76, the M47 bound at 77, the M48 bound at 82, and the M49/M50/M51/M52/M53/M54 bound at 85; M50 adds only `MS_RDONLY`/`MS_BIND`/`MS_REC` semantics for `mount`/`umount`, and M51, M52, M53, and M54 add no syscall |
| `uapi/trace.h` | Shared tracing record/category/statistics/control ABI |
| `uapi/spec.h` | Shared M42 192-byte speculation snapshot, SSBD policy, feature, vulnerability, and control ABI for `spec_info`/`spec_control` |
| `uapi/specprobe.h` | Shared M41/M42 probe mode/verdict/reason/result-record ABI; no syscall |
| `uapi/attest.h` | Shared M44 attestation quote header, flag/magic/size limits, log chunk, and kernel-measurement header ABI |
| `uapi/revocation.h` | Shared M45 72-byte revocation status, bundle/entry limits, format version, and syscall argument contract |
| `uapi/kmod.h` | Shared loadable-module ABI and metadata |
| `modules/` | Five separate ET_REL modules, the key-2-signed M31 initramfs fixture, the leaf-signed M36 initramfs fixture, the M45 revocation fixture, plus shared metadata/API headers |
| `user/Makefile` | Separate freestanding userland build |
| `user/entry.asm` | User `_start`, argc/argv handoff |
| `user/exectest.c` | M47 ring-3 `execve` scenarios for success, argv/env bounds, close-on-exec, atomic failure, chroot/permission, and immutable-image truncation |
| `user/sigtest.c` | M48 ring-3 signal scenarios for delivery/register restore, mask/pending/nesting/storm, default actions and wait status, kill permissions and `SIGKILL`, five synchronous faults, and exec-reset/forged frames |
| `user/threadtest.c` | M49 ring-3 clone/TLS/clear-tid, shared-VM, futex ping-pong/timeout/mismatch/cleanup, exit and leader-exit with `EAGAIN`, multi-CPU worker, and TLB-stress scenarios |
| `user/mounttest.c` | M50 ring-3 bind directory/file/namespace, read-only and recursive bind, mount-table exhaustion, overlay read/order/rejection, copy-up with parent creation, and file/opaque whiteout scenarios |
| `user/start.c` | Calls `user_main`, exits through the ABI, and provides the userland `__stack_chk_fail` status-`0x5a` exit |
| `user/init.c` | Ring-3 init checks, writable marker, syscall stress |
| `user/m6test.c` | Ring-3 mmap/demand/file/COW/fork checks |
| `user/m7test.c` | Ring-3 VFS/file/directory/mount/mmap checks |
| `user/m11test.c` | Ring-3 socket/bind/connect/listen/accept/send/recv checks |
| `user/m13test.c` | Ring-3 namespace unshare/UID-GID/UTS/IPC/PID-fork checks |
| `user/m14test.c` | Ring-3 `schedset`/`schedget`, invalid-argument, tick, and fork-inheritance checks |
| `user/m15test.c` | Ring-3 trace controls, bounded reads, overwrite, and fork/exit records |
| `user/m16test.c` | Ring-3 container lifecycle, private root, capability, seccomp, limit, and workload checks |
| `user/m17test.c` | Ring-3 rootfs seeding, chroot resolution, rooted operations, fork inheritance, and denial checks |
| `user/m20test.c` | Ring-3 audit snapshot/read, lockdown get/set/downgrade/invalid, new-user-namespace privilege checks, the M21 `audit_sync` denial probe, the M22 `audit_stream` pointer/index/privilege probes, and the M24 canary-overflow child |
| `user/m29test.c` | Ring-3 CET/shadow-stack workload: canary-protected recursion, fork and data-marker checks, return-mismatch fallback probe, and the `int $21` software vector-21 exit branch; packed as initramfs `/bin/m29test` |
| `user/m30test.c` | Ring-3 rotation workload: eight fixed `getpid` calls for exact syscall-boundary accounting, and an argv[0]-selected IRQ-spin mode that crosses the user boundary without syscalls; packed as initramfs `/bin/m30test` |
| `user/m38test.c` | Ring-3 privileged-read probe: reads `0xffffffff80000000`, which must terminate with vector 14 and status 142; packed as initramfs `/bin/m38test` |
| `user/specprobe.c` | Ring-3 Spectre-v1/v2, contract, and M42 status/control probe with a userspace-only secret/victim/side-channel window, packed 128-byte result record, and TCG no-speculation gate; packed as initramfs `/bin/specprobe` |
| `user/attestprobe.c` | Ring-3 M44 nonce-quote and event-log probe that validates the headers and writes `/m44/attest.bundle`, `/m44/quote.bin`, and `/m44/attest-report.txt`; packed as initramfs `/bin/attestprobe` |
| `user/revocationctl.c` | Ring-3 M45 `apply <path>` / `status` tool over syscall 76 with a packed status line; packed as initramfs `/bin/revocationctl` |
| `user/include/attest_probe.h` | Shared M44 112-byte `M44B` probe-bundle header and record limits |
| `user/initramfs/` | Staged `/etc/motd`, `/bin/hello`, and `/mnt` |
| `user/include/userlib.h` | Inline user-side syscall wrappers |
| `user/user.lds` | User image at `0x400000` with RX/RW segments and the fixed read-only canary page at `0x600000` |
| `third_party/limine/limine.h` | Pinned 0BSD Limine protocol header |
| `third_party/fonts/font8x8_basic.h` | Pinned public-domain 8×8 font |

## Coverage instrumentation ownership

`kernel/coverage.c` owns the runtime collector and `include/kernel/coverage.h`
is its contract. The collector is deliberately outside the M37 function-entry
instrumentation and trace-pc instrumentation: its entry points carry
`no_instrument_function` and `no_sanitize_coverage`, and the callback uses no
stack canary so it can run before the bootstrap `%fs` guard exists. The host
audit lists the callback as a documented canary exception.

Coverage keys are `(range_id << 56) | (offset + 1)`. Range 0 is the kernel
image and its offset is measured from `__kernel_start`; module ranges are
registered by `module_loader.c` with the loaded text start and end and removed
on unload. A dump is only a transport format: it records the runtime base and
the range table so the host tool can rebase kernel and module PCs without
assuming a KASLR slide.

The collector is lossy by construction. Each CPU owns bounded four-way tables;
a full set evicts one way in round-robin order and increments `lost_pcs` or
`lost_edges`. The global unique-edge bitmap is hashed and therefore is a
unique-bit estimate, not a collision-free set. The dump records both loss
counters and the checksum protects the serialized records from truncation.

## Coverage-guided fuzzing ownership

`kernel/fuzz.c` owns the kernel-side corpus parser, coverage view allocation,
parser probes, deterministic mutation, edge-set checksum, watchdog, and triage
minimizer; `include/kernel/fuzz.h` is its contract. `user/fuzz.c` is the
initramfs-only driver and `uapi/fuzz.h` is the shared view/corpus layout. The
host owns campaign orchestration, corpus persistence, timeouts, and reports in
`tools/fuzz-run.py`; `tools/make-fuzz-corpus.py` owns the deterministic seed
and hang corpora.

The view is one physical page mapped at `UAPI_FUZZ_VIEW_BASE` (`0x700000`) and
mapped read-only into the driver's address space. It carries a magic,
version, active flag, generation counter, unique-edge estimate, bitmap length,
result ring head/count, ABI, a 2,048-byte bitmap, and 64 `(from, to, sequence)`
records. `fuzz_coverage_note_edge()` is called after the M52 collector inserts
a first-seen global edge; it publishes the record with release stores and
increments the generation. The view is instrumentation: it has no syscall
number, no module path, and no write mapping.

The corpus is a little-endian container with a 56-byte header and 8-byte entry
headers. It is bounded to 256 KiB, 256 entries, 512 bytes per input, 100,000
mutation inputs, and 32 mutation rounds. The header carries a seed, flags,
limits,
total size, and a 32-bit FNV-1a checksum over the container with the checksum
field itself skipped. The kernel and user parser compute the same 64-bit FNV
and compare the low 32 bits. Entry kinds are syscall, path, network, ELF,
cpio, KFS, boundary, and hang; flags distinguish raw Ethernet frames from
sockaddr payloads and mark ELF seeds that are safe to execute.

The driver replays seed entries, then performs `max_inputs` deterministic
mutations from the recorded seed. A mutation is retained only when the view
generation advances; retained records carry a kind, flags, and hex data.
Parser seeds for ELF, cpio, KFS, and raw network frames are replayed in the
kernel through the same validators used by the loader, VFS, KFS, and network
paths. Syscall, path, sockaddr, boundary, and safe ELF entries execute in the
driver. Pointer-marked syscall arguments are replaced with bounded scratch
addresses, so mutations exercise pointer validation without gaining arbitrary
kernel access. The driver clears accept/reject/exec flags on `KEEP`, so the
next boot does not turn a mutated input into a parser replay assertion.

The kernel watchdog arms a TSC deadline and is checked between inputs; a
timed-out driver wait prints a timeout triage record and exits. The host
runner is the outer bound: it re-packages the retained corpus into the
initramfs for each boot, kills QEMU at the campaign or per-boot deadline,
records the hanging input, and starts a clean boot from the saved corpus.
Triage minimization is deterministic greedy byte deletion while the `CRSH`
marker and trailing `0x5a` remain, so a minimized record is reproducible and
bounded by `size^2` probes. None of this state is user-writable or exported
through the syscall table.

## Performance budgets and CI ownership

`kernel/perf.c` owns the in-kernel probe store, calibrated-TSC conversion,
cell naming, phase hooks, statistics, synthetic budget comparison, and serial
report formatting; `include/kernel/perf.h` is its contract. The TSC frequency
comes from the Limine boot source when available, then the recorded CPU
frequency, then a documented 1 GHz fallback; the chosen source is included in
every report. Cell identity combines the boot firmware name (`bios`, `uefi`,
`sbi`, or `unknown`) with the CPUID hypervisor name (`kvm`, `tcg`, `native`, or
`other`), so budgets are keyed by firmware and accelerator rather than by one
global number.

`user/perfprobe.c` is the initramfs-only round-trip helper. It measures
`getpid`, `fork`+`waitpid`, and futex wake samples in user space, writes a
bounded binary sample record to `/perfprobe.out`, and exits; the kernel test
validates the record, converts TSC deltas to nanoseconds, records the samples,
and unlinks the file. The VFS, tmpfs, loopback TCP, and virtio-blk probes run
directly in the kernel with reference and descriptor leak checks around them.
Boot-to-idle and self-test phase probes are single-sample records reported
separately from the microbenchmarks.

`tools/perf-budget.py` owns report parsing, schema and sample-count validation,
statistics ordering, aggregate consistency, baseline lookup, and budget
enforcement. `docs/perf-baseline.json` is the versioned cell baseline with
separate phase and microbenchmark budgets and documented TCG/KVM tolerances.
The tool fails closed on a missing baseline or cell and exits 2 on a measured
over-budget result; synthetic self-tests cover both directions.

`docs/ci-contract.json` is the authoritative CI contract and
`include/kernel/ci_contract.h` is generated from it by
`tools/ci-contract.py`. The workflows own hosted job orchestration and artifact
upload: `ci.yml` carries the required push/PR checks plus the self-hosted
nightly KVM job, while `nightly-fuzz.yml` runs the scheduled/manual fuzz smoke
campaign. `tools/ci-local.sh` and `make ci` reproduce the required checks
locally and expose `nightly-fuzz`/`nightly-kvm` modes. `tools/check-docs.py`
validates active documentation links and code fences, and
`tools/check-evidence-hashes.py` verifies frozen Stage 1 evidence manifests.
The performance and CI state is host-side evidence and instrumentation; it has
no syscall, write mapping, module path, or stable-ABI role.

## Ownership boundary after M54

The kernel owns:

- its loaded image at Limine's randomized runtime base, the applied relative
  relocations, the BSP's 64 KiB main stack, and every per-CPU boot, idle,
  and IST stack with its guard page;
- the complete kernel PML4 and every process's minimal user PML4, including
  each root's private kernel-half upper tables, supervisor entry page, IDT,
  per-CPU metadata/IST pages, and scheduler stack mappings;
- the PCID feature state, the 4,096-bit identifier bitmap with PCID 0 reserved
  for the kernel root, each process's identifier and tagged `user_cr3`, and
  the allocation/release/invalidation statistics;
- the CET feature state and CR4/`IA32_S_CET`/`IA32_U_CET` setup on every CPU,
  each process's 16 KiB shadow-stack VMA and pages, each thread's saved SSP,
  and the #CP/shadow-stack accounting counters;
- the live per-CPU GDT/TSS sets and the shared IDT;
- the CPU control bits it explicitly enables on every CPU;
- the per-CPU and per-thread stack-guard values, each CPU's active FS base,
  the legacy global guard, the ring-3 rotation counters and reasons, the
  thread seed/retire state, and each process's user canary page at `0x600000`;
- the generated `.kfncov` table, the PIE-bias-translated address hash, every
  per-CPU coverage bitmap and entry/exit counter, the global unique bitmap,
  the direct-mapped cache, and the module text-range/coverage registry, with
  the separate M52 trace-pc collector below; user processes have no mapping
  of, or handle to, any of this state;
- the M52 trace-pc collector's per-CPU bounded PC/edge tables, last-PC state,
  eviction and recursion counters, the hashed global unique-edge bitmap, the
  dump staging/index buffers, and the registered kernel/module range table;
  the collector observes only in-kernel and loaded-module text and has no
  user-space or on-disk profile interface;
- the M53 fuzz coverage page (view metadata, generation, unique-edge estimate,
  hit bitmap, and first-seen edge ring), corpus/parser scratch buffers, the
  driver process, watchdog/triage state, and the read-only view mapping; the
  page is mapped only into `/bin/fuzz`, has no syscall or write mapping, and
  is instrumentation rather than stable ABI state;
- the M54 calibrated-TSC probe samples, phase timestamps, cell identity, and
  generated CI-contract macros; the probe store is reported over serial and
  has no syscall, write mapping, or stable-ABI role, and CI artifacts and
  performance baselines remain host-side;
- the speculation feature/capability snapshot, the derived vulnerability and
  control policy, each CPU's applied `IA32_SPEC_CTRL`/`IA32_TSX_CTRL` state,
  the buffer-clear and VM-entry flush decisions, the retpoline thunk text, and
  the IBPB/VERW/flush/control counters; the M42 status snapshot and ABI
  version, each process's `ssbd_policy` and its fork/teardown rules, the
  scheduler apply/release/restore decisions and skip accounting, and the
  policy/denial audit records; the M41 probe result-record validation,
  PID-freshness rule, and bounded userspace-target policy, while the probe's
  secret, victim window, and side-channel array remain in the process's own
  userspace address space;
- the M43 key-store envelope format, AES-256-GCM data key and nonce, TPM
  storage/data-key blobs and PCR-policy digest, the selected
  `off`/`auto`/`require` and PCR policy state, the envelope generation and
  authenticated header, and the seal/open/fallback/denial counters; the
  plaintext M36 store remains available under `off` and as the reported
  `auto` fallback, never as a sealed claim;
- the M44 attestation-key handle, public area, and fingerprint, the cached
  PCR-selection and quote scratch state, the quote serialization lock, the TPM
  and synthetic test quote generators, the log-chunking cursors, the
  quote/log/denial counters, and the audit records; the AK is not a
  module-signing key, and the synthetic backend is compiled only into
  self-test kernels and is not reachable from syscall 74;
- the M45 revocation public key and fingerprint, the bundle parse/validation
  and signature scratch buffers, the applied serial and per-slot tombstones,
  the boot seed/apply state, the status/report counters, the revocation
  syscall privilege gate, and the type-52/53 audit records; the persisted
  serial and tombstones live in the M36 key store and its authenticated
  trailer, and the `revocation=seed` copy runs only in the variant ISO;
- the M46 compiled production-anchor subject, kind, and certificate SHA-256
  fingerprint, the bounded UEFI `db` read buffer and parsed X.509 entry count,
  the observed-anchor classification, the `secureboot=production` policy
  decision and denial reason, and the anchor/kind audit flags; the release
  private keys, enrollment payloads, and chain manifests remain host-side
  operator material and are never mapped or reachable from the kernel;
- the VMX capability snapshot, the VMXON frame and CR4.VMXE state, each run's
  16-entry frame tracker with its VMCS/EPT/guest frames, the VMX exit
  statistics, and the CR0/CR4 restoration rules, including leaving VMX enabled
  only when the caller already owned it;
- the PIC remap/mask state, each CPU's LAPIC, one I/O APIC with its
  redirection entries, and the initialized HPET;
- the fixed LAPIC/I/O APIC/HPET MMIO window, the VT-d register window, and the
  page tables backing them;
- the IRQ registry, dispatch counters, LAPIC EOI path, and four IPI vectors;
- the calibrated 100 Hz LAPIC timer on every CPU and the BSP-driven monotonic
  10 ms clock;
- the MP CPU snapshot, per-CPU state via `%gs:0`, AP startup handoff, TLB
  shootdown, and cross-CPU call slots;
- the scheduler's 32-thread table, per-CPU EEVDF run queues and entities,
  idle and boot contexts, static worker stacks, per-thread process/CR3 state,
  nice/slice/deadline state, and scheduling statistics;
- the static 2 MiB module arena and its kernel-owned copies of the Limine
  modules: the ten user-module ELFs (`/boot/init.elf`, `/boot/m6test.elf`,
  `/boot/m7test.elf`, `/boot/m11test.elf`, `/boot/m13test.elf`,
  `/boot/m14test.elf`, `/boot/m15test.elf`, `/boot/m16test.elf`,
  `/boot/m17test.elf`, `/boot/m20test.elf`), the five `/boot/m12*.elf` module
  images, and `/boot/initramfs.cpio` containing `/bin/m29test`, `/bin/m30test`,
  `/bin/m38test`, `/bin/specprobe`, `/bin/attestprobe`, `/bin/revocationctl`,
  the key-2-signed `/bin/m31module`, the leaf-signed `/bin/m36module`,
  `/bin/m45module`, `/etc/revocations.bundle`, and the exec/signal/thread/
  mount/perf initramfs fixtures;
- the loadable-module region at its boot-time plus-or-minus 512 MiB anchor,
  its eight slots and
  guard pages, the loader/export tables, per-module refcounts and statistics,
  the guarded-call recovery state, and every mapped module page;
- the eight-slot module-signing keyring, including every slot's id, state,
  modulus, fingerprint, issuer link, chain depth, and validity window, the
  trusted/revoked/expired gauges, the certificate/store counters, the
  provision/rotation/revocation/verification counters, and the
  key-lifecycle/expiry/store audit records;
- the 16-entry process table, per-process PML4s and user page-table
  hierarchies, VMA arrays, descriptor tables, COW/fork state, and
  `waitpid` lifecycle;
- the ELF loader, eagerly loaded image pages, demand-paged stack, checked
  user-copy helpers, per-CPU syscall MSRs, and the 85-call table;
- the tracing facility: per-CPU 64-record rings, the global sequence counter,
  the trace lock and enable state, category/per-CPU statistics, and the
  tracepoint call sites;
- the audit ring and every record it retains, the persistent audit log and its
  rotation/retention chain, boot-id and sync/stream state, the live-patch
  registry and its
  site bytes/installed state, the lockdown level and transition/denial
  counters, the user-visible audit/lockdown syscall privilege checks, and the
  text-alias write and AP-quiescence path used by patching;
- the namespace registry, 16 `nsproxy` objects, six permanent initial
  namespaces, per-process namespace membership, user UID/GID mappings, UTS
  names, PID counters/maps and pending namespaces, mount namespace records,
  network namespace tags/loopbacks, and IPC namespace queue ownership;
- the container pool, per-container namespace/private-root/capability state,
  limit accounting and hit counters, seccomp masks, rootfs seed state, and the
  container syscalls;
- the per-process chroot anchor, its dentry references, the rooted `_at`
  resolution path, and the depth-clamped `..` handling;
- the VFS pools, dentry cache, mount tree, path resolver, permission checks,
  and regular-file page caches;
- the tmpfs root and mounts, initramfs parser, block-device registry, and the
  persistent KFS with its journal, replay, and fsck;
- the VM page cache, managed-page descriptors, clock reclaim, reverse lookup,
  and swap slots;
- the ATA PIO driver, both ATA disks, the RAM block devices, the virtio-blk
  `vda`/`vdb` devices, and the selected swap backend;
- the static PCI device registry, hierarchical bridge scan, configuration-space
  access (ECAM or CF8/CFC), BAR sizing, the 256 MiB resource pool (128 MiB
  non-prefetchable plus 128 MiB prefetchable), the 128 MiB PCI MMIO mapping
  window, and its uncached/NX mappings;
- the ACPI `_PRT` route table, GSI-link resolution, bridge swizzling, and the
  I/O APIC redirection entries programmed by `irq_route_gsi()`;
- the PCIe slot capability/control/status state, hotplug reporting and rescan
  path, AER capability/severity state, and AER recovery path;
- the VT-d root/context tables, identity and restricted domains, second-level
  page tables, queued-invalidation ring, interrupt-remap table, IRTE bitmap,
  and the 4 KiB IOMMU register window;
- the PCI driver table, bind/unbind state, MSI/MSI-X capabilities and table
  programming, IRTE-aware MSI address programming, and the IRQ vector bitmap;
- the coherent DMA region table and every virtqueue, descriptor ring, and
  device buffer allocated through it;
- the virtio-blk, virtio-net, virtio-input, and framebuffer display drivers
  and the class-`0x03` display registry;
- the physical frame allocator over Limine's memory map, including the
  kernel image, frame 0, ACPI, framebuffer, and non-usable reservations;
- the 8 MiB heap and its slab caches;
- COM1 output, the locked framebuffer text console, panic reporting, the
  unwinder, and the generated symbol table.

Limine's boot data no longer owns anything the kernel needs: the values are
copied into `.bss` before `bootloader-reclaimable` frames are released, the
module bytes are copied into the static arena, and the live MP records are
detached only after every AP has switched to kernel CR3, stacks, GDT/TSS, and
per-CPU state. ACPI tables, the LAPIC, the I/O APIC, and the HPET are accessed
through the HHDM or the fixed MMIO windows; the bootloader stack is abandoned
and its reclaimable pages are returned to the PMM.

The kernel runs in ring 0 on the complete kernel PML4 and supports multiple
CPL3 processes and thread groups on any online CPU, each with its own minimal user PML4 and VMAs. The legacy PIC remains fully masked. Device
interrupts arrive through MSI/MSI-X messages to the LAPIC, remapped through
VT-d IRTEs when IR is available, and, for explicitly routed legacy INTx lines,
through I/O APIC redirection entries programmed by `irq_route_gsi()`; the M9
e1000 test uses GSI 21. M51 adds
per-bridge `_PRT` routing with bridge/root/swizzle source tracking and bounded
legacy-GSI/MSI/MSI-X affinity. ACPI PCI hotplug `_PRT` reparse, dynamic
resource rebalancing, GSI sharing/refcounting, automatic IRQ balancing or
isolation, streaming DMA/scatter-gather, `pivot_root`, mount propagation, and
complete container isolation remain later work. Stage 13 has now closed the
execution, mount, IRQ, coverage, fuzzing, and performance/CI portions in
M47–M54. M43 landed the sealed key store, M44 added nonce-bound remote
attestation, M45 added signed revocation distribution, M46 added production
Secure Boot key handling, M47 added atomic `execve`, M48 added the bounded
signal engine, M49 added thread groups, futexes, and multi-CPU user execution,
M50 added reference bind mounts and bounded overlays, and M51 added interrupt
affinity and per-bridge `_PRT`. The
M19–M54 security
controls are
likewise scoped: hardware-verified
CET execution on this host, CFI beyond ENDBR, targeted remote PCID shootdowns,
per-process kernel-half randomization,
per-thread userland canaries or a
user TLS ABI, stack-clash protection, a live enhanced-IBRS/no-RSBA RSB-skip
path, a successful live `BHI_DIS_S` write, hardware RSB-depth or predictor
measurement, microcode loading or blob verification, an exhaustive Intel model table or
vulnerability-specific patch guarantee, AMD-specific alternatives, per-thread STIBP, heterogeneous per-CPU
speculation detection, speculation performance measurement, an
attack-resistance proof, a general mitigation switch, persistent speculation
policy, a hardware key root, an online revocation distribution service, TPM
provisioning or anti-rollback sealed storage, a remote attestation service or
vendor AK chain, or a
user-visible provisioning/rotation ABI, signed
boot policy, KASLR entropy guarantees, physical/userland/stack randomization,
time-based or configurable audit rotation, compressed/remote audit sinks,
integrity chaining or signatures, secure deletion, partial-rotation repair,
syscall-wide auditing, wider seccomp masks,
patch modules,
per-task live-patch consistency, `stop_machine` semantics, unwinder metadata
updates, automatic rollback on a later fault, and a general exploit-regression
suite beyond the bounded M41 userspace probes are not implemented. The VFS,
tmpfs,
initramfs, block layer, KFS, PCI core, bridge/resource allocator, ACPI `_PRT`
router, PCIe hotplug/AER path, VT-d tables, driver core, virtio/display
drivers, namespace registry, IPC queue table, module region, export table,
loader state, VMX/EPT state, audit ring, live-patch registry, and lockdown
policy are owned by the kernel, but their limits are those listed above.
The heap, PMM, slab, and DMA allocators are not concurrency-safe, and no
interrupt handler allocates; the VM, VFS, namespace, IPC, and module-loader
paths have their own IRQ-safe locks. The EEVDF scheduler has no load
balancing, migration, CPU affinity mask, real-time/deadline class, or sleep
queues, and a maximum of 32 pinned threads. The static CPU limit is eight (four
tested). Stage 6 is complete as of M10; Stage 7 is complete as of M11; M12
completes the loadable-module milestone, M13 the namespace/SysV-queue
milestone, M14 the EEVDF scheduler milestone, M15 the tracing milestone, M16
the container-core milestone, and M17 the filesystem-view milestone; Stage 8 is
complete for the recorded scope, and Stage 9 is complete for the recorded
container and filesystem-view scope. M18 completes Stage 10 for the recorded
Intel VT-x/EPT scope. M19 begins Stage 11 with live patching, audit, lockdown,
and hardening self-tests for the recorded scope, M20 adds the user-visible
audit/lockdown ABI and fail-closed seccomp boundary, M21 adds the boot-time
lockdown parameter and persistent audit storage, M22 adds bounded
rotation/retention and streaming retrieval, M23 adds the global compiler
stack-canary scope, M24 adds the TLS per-CPU/per-task/userland/module
canary scope, M25 adds mandatory RSA-2048/SHA-256 module signatures, M26
adds kernel-image KASLR through a relocated PIE, M27 adds KPTI with
minimal per-process user roots, M28 adds dual-feature-gated PCID tagging, M29
adds supervisor CET-IBT and per-process user CET shadow stacks with a tested
no-CET fallback, M30 adds ring-3 TLS guard rotation with thread
seed/retire lifecycle, M31 adds the module-signing keyring with
provisioning, atomic rotation, and permanent per-boot revocation, M32 adds
retpoline indirect branches with CPUID/MSR-gated IBRS/IBPB/STIBP/SSBD, TSX
disable, VERW buffer clearing, and L1TF VM-entry flushes, M33 adds typed
forward-edge CFI, M34 adds UEFI Secure Boot discovery with a fail-closed
policy and test-signed chain, M35 adds TPM 2.0 CRB measured boot, M36 adds
certificate-chain verification, validity windows, and a persistent key store,
M37 adds exhaustive function-entry instrumentation with a host audit gate,
M38 adds the consolidated side-channel regression suite, M39 begins Stage 12
with Intel microcode revision discovery, a recorded model-floor table, and the
`off`/`warn`/`require` fail-closed policy, M40 adds bounded RSB filling and a
conservative BHI policy, M41 adds the initramfs-only userspace Spectre-v1/v2
exploit-regression harness with its explicit TCG `no-speculation` contract,
M42 adds the ABI 73 status/control surface with per-process SSBD
policy, scheduler apply/restore, and probe mode 5, M43 adds the
TPM-sealed key store with AES-256-GCM, PCR 7/10 policy, and fail-closed
`keyseal=require`, M44 adds the ABI 75 nonce-bound attestation quote and
event-log ABI with a host verifier, M45 adds the ABI 76 signed revocation
bundle, boot apply, persistent tombstones, and syscall, M46 adds
production Secure Boot anchor verification, a production-only policy, and
rotation/enrollment tooling, and M47 adds the ABI 77 atomic `execve` path with
bounded vectors and immutable image pages, M48 adds the ABI 82 bounded signal
engine with per-process dispositions/masks/pending bits, validated frames, a
restorer trampoline, default actions, and wait-status encoding, M49 adds
the ABI 85 thread group with per-thread state, clone/futex/set_tid_address,
clear-tid join, and multi-CPU user execution, M50 adds bind mounts with
recursive and read-only views plus bounded overlays with copy-up and
whiteouts, and M51 adds per-bridge `_PRT` routing, bridge/root/swizzle source
tracking, and bounded legacy-GSI/MSI/MSI-X affinity while keeping the ABI at
85; Stage 11 is
**COMPLETE** for
its recorded scope and Stage 12 is **COMPLETE** for its recorded scope, and
Stage 13 is **COMPLETE** for the recorded scope with M43, M44, M45, M46, M47, M48, M49, M50, M51, M52, M53, and M54 complete.
Modules
execute in ring 0 and
the guarded fault path is recovery, not isolation.

## Stage 13 ownership

Stage 13 is **COMPLETE** for the recorded scope. M43 adds the sealed key-store envelope and
AES-GCM data key plus the TPM PCR policy and unseal state; M44 adds the
attestation key, quote serialization, and log retrieval; M45 adds the
revocation bundle/serial/tombstone state and offline revocation-key anchor;
M46 adds the compiled production-anchor fingerprint, the bounded `db` parse
state, the observed-anchor classification, and the production policy decision;
M47 adds the staged exec address space, bounded vector buffers, the
close-on-exec descriptor rule, and the immutable private image pages; M48 adds
the per-process dispositions, masks, pending bits, active-frame pointer and
cookie, and the fixed restorer page, and the signal frame/`sigreturn`
validation path; M49 adds the shared thread group and per-thread records, the
futex waiter table, clear-tid join words, and per-thread FS/SSP restore; M50
adds the bind view over a source superblock/dentry tree, the read-only mount
view, the overlay layer stack and upper/work binding, copy-up state, whiteout
names, and opaque-directory state; M51 adds the bus-keyed `_PRT` table, bridge
association and route-source state, per-GSI affinity masks/destinations, the
MSI/MSI-X vector binding table, and per-CPU delivery counters; M52 adds the
per-CPU trace-pc PC/edge tables, global unique-edge bitmap, dump staging
buffers, and module text-range registry; M53 adds the read-only fuzz coverage
view, first-seen edge ring, bounded corpus/parser buffers, driver process, and
watchdog/triage state in FUZZ builds only; M54 adds the calibrated-TSC probe
records, phase timing, cell identity, and generated CI-contract macros. All
Stage 13 additions are complete for the recorded scope:

| Workstream | Milestones | New state the kernel owns or would own |
| --- | --- | --- |
| A — Key management and attestation | M43–M46 | **M43 complete:** the sealed key-store envelope and AES-GCM data key, TPM PCR policy and unseal state. **M44 complete:** the endorsement-hierarchy attestation key and public area, quote serialization/scratch state, and TCG2/kernel log chunk cursors. **M45 complete:** the revoking serial and per-slot tombstones in the authenticated store trailer, the compiled-in offline revocation-key fingerprint, bundle parse/apply scratch state, and the boot/syscall apply paths. **M46 complete:** the compiled production-anchor subject/fingerprint, bounded UEFI `db` read/parse state, observed-anchor classification, and the production policy/denial decision |
| B — General-purpose kernel | M47–M51 | **M47 complete:** the staged exec address space, bounded argv/env vectors, close-on-exec descriptor rule, and immutable private image pages. **M48 complete:** per-process dispositions, blocked masks, pending bits, frame cookie/active frame, and the fixed restorer page. **M49 complete:** the shared thread group and per-thread records, the futex waiter table, clear-tid join words, and per-thread FS/SSP restore. **M50 complete:** bind views over referenced superblocks/dentry trees, read-only mount state, the bounded overlay layer stack and upper/work binding, copy-up state, whiteout names, and opaque-directory state. **M51 complete:** the bus-keyed bridge/root `_PRT` table, bridge association and route-source state, per-GSI affinity masks/destinations, MSI/MSI-X bindings, and per-CPU delivery counters |
| C — Assurance and automation | M52–M54 | **M52 complete:** coverage instrumentation tables, normalized PC/edge records, the global unique-edge estimate, dump staging/checksum state, and registered module text ranges. **M53 complete:** the read-only fuzz coverage view, first-seen edge ring, bounded corpus/parser buffers, driver process, and watchdog/triage state in FUZZ builds only. **M54 complete:** calibrated-TSC probe records, cell identity, phase timing, and generated CI-contract macros; performance baselines and CI artifacts remain host-side |

The detailed scope, test ranges, gates, evidence, and non-claims are in
the [Stage 13 plan](../plans/stage13.md). A planned row does not change the
current ownership or isolation claims.
