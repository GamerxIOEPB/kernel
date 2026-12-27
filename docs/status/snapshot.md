# Status snapshot

Current roadmap, configuration snapshot, and frozen M54 artifact records. See
the [status overview](README.md), [milestone notes](milestone-notes.md),
[limitations](limitations.md), and [provenance](provenance.md).

## Roadmap

The table is the primary progress view. A stage is complete only when every
listed milestone has executable tests and linked evidence. Stage 13 is
complete for the recorded scope: M43, M44, M45, M46, M47, M48, M49, M50, M51,
M52, M53, and M54 are delivered.

| Stage | Theme | Milestones | Tests at stage end | State |
| --- | --- | --- | ---: | --- |
| 1 | Boot, CPU, and memory foundation | M0–M2 | 47 | **COMPLETE** |
| 2 | SMP, interrupts, and scheduler | M3–M4 | 67 | **COMPLETE** |
| 3 | Ring 3, syscalls, ELF, and init | M5 | 72 | **COMPLETE** |
| 4 | VMAs, COW fork, reclaim, and swap | M6 | 82 | **COMPLETE** |
| 5 | VFS, tmpfs/initramfs, and KFS | M7 | 96 | **COMPLETE** |
| 6 | PCI, drivers, virtio, IOMMU, and AER | M8–M10 | 122 | **COMPLETE** |
| 7 | Networking and sockets | M11 | 136 | **COMPLETE** |
| 8 | Modules, namespaces, EEVDF, and tracing | M12–M15 | 172 | **COMPLETE** |
| 9 | Containers and filesystem views | M16–M17 | 186 | **COMPLETE** |
| 10 | Intel VT-x/EPT virtualization | M18 | 193 | **COMPLETE** |
| 11 | Hardening, CFI, KASLR/KPTI, TPM, and keys | M19–M38 | 309 | **COMPLETE** |
| 12 | Security verification and speculation ABI | M39–M42 | 328 | **COMPLETE** |
| 13 | Attestation, general-purpose kernel, and assurance | M43–M54 | 403 | **COMPLETE** |

Stage 13 planned 75 tests; M43–M54 deliver all 75, so the suite stands at
403. Its workstream and
milestone detail is in the [Stage 13 plan](#stage-13-plan); historical detail
is in the milestone sections below, and current limits are in
[limitations](limitations.md#partial--limited).

## Current snapshot

The table records the current configuration and frozen M54 artifacts. Earlier artifact rows and hashes are preserved in [provenance](provenance.md#historical-built-artifact-records).

| Item | Value |
| --- | --- |
| Planned next | None; Stage 13 is complete for the recorded scope |
| Architecture | x86-64, 4-level paging; branchless speculative-index masks for syscall and module-export lookups; static ET_DYN/PIE kernel linked at 0 and relocated by Limine with KASLR; UEFI Secure Boot discovery through Limine's EFI system table with a compiled production-anchor fingerprint checked against firmware `db` and a fail-closed require/production policy; Intel microcode revision policy with recorded model floors; typed forward-edge CFI registry for syscall, module, and live-patch indirect targets; one full kernel PML4 plus per-process minimal user PML4s with private upper-level tables; PCID/INVPCID tagging where supported; supervisor CET-IBT and user CET shadow stacks where supported; per-transition TLS canary rotation at ring-3 boundaries; an eight-slot RSA-2048 module-signing keyring with provisioning, rotation, and permanent revocation; retpoline indirect branches with CPUID/MSR-gated speculation controls, RSB filling, and assessed BHI policy; 4 CPUs tested, 8-CPU static limit; xAPIC with one I/O APIC; Intel VMX/EPT with three 64-bit guests under QEMU KVM |
| Bootloader | Limine 12.12.0, Limine boot protocol base revision 6, Limine MP request with x2APIC disabled, Limine module request in `limine.conf` order: `init.elf`, `m6test.elf`, `m7test.elf`, `initramfs.cpio`, `m11test.elf`, the five M12 module ELFs, `m13test.elf`, `m14test.elf`, `m15test.elf`, `m16test.elf`, `m17test.elf`, and `m20test.elf`; `cmdline: m4`, `kaslr: yes`, sixteen module paths |
| KASLR | Kernel image is ET_DYN/PIE with `PT_DYNAMIC`, 5,331 self-test or 4,102 release `R_X86_64_RELATIVE` entries, `DF_1_PIE`, and no `PT_INTERP`; Limine chooses a page-aligned base in the topmost 2 GiB and applies the relocations; runtime symbols rebase through `__kernel_start`; the module arena is plus or minus 512 MiB from the image |
| Firmware | x86 BIOS and UEFI64 |
| CPU mode | Long mode, ring 0 and ring 3; ring 0 runs on the full kernel PML4, each process has a minimal user PML4, and the entry/return stubs switch CR3 at the ring boundary |
| KPTI | `.entry.text` is page-aligned and contains every ISR stub, `isr_common`, `syscall_entry`, `usermode_enter`, and `usermode_resume`; each user root maps that page, the page-aligned IDT, one metadata page per CPU (GDT/TSS/transition fields), the three IST stacks per CPU, and all 32 scheduler stacks as supervisor-only; ordinary kernel text/rodata/data/BSS, heap, and HHDM are absent; ISR entry saves the interrupted CR3 and switches to `kernel_cr3`, return restores it before `iretq`; syscall entry switches to `kernel_cr3` and return restores `user_cr3`; HHDM mappings are non-global so CR3 writes flush them |
| PCID | Enabled only when both CPUID PCID and INVPCID are present; CR4.PCIDE is set on the BSP and every AP; PCID 0 is reserved for the kernel root and ring 0 never runs under another identifier; each process stores an untagged table root and publishes `user_cr3 = root | pcid`, with identifiers allocated from bitmap entries 1–4095; teardown issues INVPCID type 1 for the context, shoots down peers, and only then clears the bitmap bit; full flushes use INVPCID type 2 (all contexts including globals) when active and the CR4.PGE toggle otherwise; CPUs without both features keep the M27 untagged fallback |
| Microcode | Intel IA32_BIOS_SIGN_ID (MSR `0x8b`) read after zeroing the MSR and executing `CPUID.1`; bits 63:32 are the revision. Vendor-gated discovery records family/model/stepping and per-CPU revision agreement. Recorded floors cover 0x4E/0x5E, 0x8E, 0x9E, and 0xA6 steppings with conservative fallbacks. `microcode=off|warn|require` defaults to `warn`; `require` panics on an unreadable/unknown signature, a missing or disagreeing AP, or a below-floor revision. Audit types 44/45 record state and denial; the `microcode_test_revision=<hex>` boot token is parsed only by self-test builds. No microcode is loaded or verified |
| Speculation (M42) | Retpoline indirect branches with CPUID/MSR-gated IBRS/IBPB/STIBP/SSBD, TSX disable, VERW buffer clearing, and L1D flush before VM entry; a bounded 32-call `__rsb_fill` sequence on every context switch, ring-3 exit, and VM entry, skipped only under enhanced IBRS without RSBA, with per-reason fill/skip counters; `ARCH_CAP_BHI_NO` and `CPUID.7.2:EDX.BHI_CTRL` decode; `SPEC_CTRL.BHI_DIS_S` attempted only where enumerated, requiring readback and restoring the prior value on failure; unsupported and not-affected hosts are reported honestly and no live cell claims a successful BHI_DIS_S write; an initramfs-only `/bin/specprobe` with control, Spectre-v1 masked/unmasked, best-effort v2, bounded contract, and ring-3 spec status/control modes, a packed 128-byte checksummed record, PID freshness validation, and a TCG `no-speculation` gate; ABI 73 `spec_info`/`spec_control` with a fixed 192-byte snapshot, per-process SSBD AUTO/ON/OFF policy, root-only and lockdown-gated OFF, fork inheritance, scheduler apply/restore, and policy audit records 46/47 |
| CET | `-fcf-protection=branch` kernel image; supervisor IBT enabled with CR4.CET and `IA32_S_CET = ENDBR_EN` only when CPUID reports CET-IBT, with kernel shadow stacks deliberately disabled; user shadow stacks enabled with `IA32_U_CET = CET_SHSTK_EN` only when CPUID reports CET-SS; every process gets a private 16 KiB region at `0x7000000000`, mapped Write=0/Dirty=1/NX, initial SSP at the top; fork deep-copies pages and resumes at the captured PL3 SSP; scheduler saves/restores per-thread SSP; user #CP exits 149 and is accounted; CPUs without CET keep the unmodified path |
| Userland | Separate `user/` build producing `init.elf`, `m6test.elf`, `m7test.elf`, `m11test.elf`, `m13test.elf`, `m14test.elf`, `m15test.elf`, `m16test.elf`, `m17test.elf`, `m20test.elf`, `m29test.elf`, `m30test.elf`, `m38test.elf`, `specprobe.elf`, `attestprobe.elf`, `revocationctl.elf`, `exectest.elf`, `sigtest.elf`, `threadtest.elf`, `mounttest.elf`, and `perfprobe.elf`, and the initramfs-only `fuzz.elf` driver plus a reproducible newc `initramfs.cpio`; none is linked into the kernel; installed as `/boot/init.elf`, `/boot/m6test.elf`, `/boot/m7test.elf`, `/boot/m11test.elf`, `/boot/m13test.elf`, `/boot/m14test.elf`, `/boot/m15test.elf`, `/boot/m16test.elf`, `/boot/m17test.elf`, `/boot/m20test.elf`, and `/boot/initramfs.cpio`; `m29test.elf`, `m30test.elf`, `m38test.elf`, `specprobe.elf`, `attestprobe.elf`, `revocationctl.elf`, `exectest.elf`, `sigtest.elf`, `threadtest.elf`, `mounttest.elf`, and `perfprobe.elf` are packed into the initramfs as `/bin/m29test`, `/bin/m30test`, `/bin/m38test`, `/bin/specprobe`, `/bin/attestprobe`, `/bin/revocationctl`, `/bin/exectest`, `/bin/sigtest`, `/bin/threadtest`, `/bin/mounttest`, `/bin/perfprobe`, and the fuzz-only `/bin/fuzz` with `/etc/fuzz/corpus`; the key-2-signed `m31sample.elf` fixture is `/bin/m31module` and the leaf-signed `m36sample.elf` fixture is `/bin/m36module`; all are snapshotted from the Limine module response except the initramfs-only probes, tools, and exec/signal test images |
| Syscalls | Custom ABI (`rax` number, `rdi/rsi/rdx/r10/r8/r9`, negative `UAPI_E*`); 85 calls: M5 `write`–`gettid`, M6 `mmap`–`close`, M7 `open`–`umount`, M11 `socket`–`recv`, M13 `unshare`–`msgctl`, M14 `schedset`–`schedget`, M15 `tracectl`–`traceread`, M16 `container_create`–`capget`, M17 `chroot`–`container_rootfs`, M20 `audit_info`–`lockdown_set`, M21 `audit_sync`, M22 `audit_stream`, M42 `spec_info`/`spec_control`, M44 `attest_quote`/`attest_log`, M45 `revocation_apply`, M47 `execve`, M48 `sigaction`/`sigprocmask`/`sigpending`/`kill`/`sigreturn`, and M49 `clone`/`futex`/`set_tid_address`; M46 adds no call. M24–M41 historical bounds stay frozen at 71, the M42/M43 bounds at 73, the M44 bound at 75, the M45/M46 bounds at 76, the M47 bound at 77, the M48 bound at 82, and the M49/M50/M51/M52/M53/M54 bound at 85; M50 adds only the `MS_RDONLY`/`MS_BIND`/`MS_REC` mount semantics, and M51, M52, M53, and M54 add no syscall |
| ELF loader | ELF64 `ET_EXEC`, x86-64, at most 8 PT_LOAD segments, W^X validation; image pages loaded eagerly into anonymous VMAs; 16 KiB demand-paged stack |
| ACPI | RSDP/RSDT/XSDT/FADT/MADT/HPET validated through the HHDM; tables below 4 GiB |
| MMIO | Fixed three-page window at `0xffffe00000000000` for LAPIC, I/O APIC, and HPET, mapped PCD/PWT/NX/global; 128 MiB PCI BAR window at `0xffffd00000000000`, mapped PCD/PWT/NX/global; 4 KiB VT-d register window at `0xffffc80000000000` |
| SMP | Limine MP startup; per-CPU state via `%gs:0`; per-CPU GDT/TSS/IST/boot/idle stacks; 4/4 APs online |
| IPIs | Reschedule `0xE0`, TLB `0xE1`, call `0xE2`, ping `0xE3`; ICR serialized by a spinlock |
| Synchronization | Interrupt-safe spinlocks, atomics, TLB shootdown on page map/unmap/protect; VM lock and IRQ-safe VFS lock |
| Scheduler | Per-CPU EEVDF run queues with weighted nice values, 1–100 ms slices, virtual deadlines, eligibility and wakeup clamping, deadline preemption, IRQ-exit preemption, pinned idle/boot/worker threads, and process/thread-bound ring-3 slots with per-thread CR3, FS base, SSP, and any-online-CPU placement |
| Virtualization | Intel VT-x/EPT with a 4 KiB VMXON/VMCS region, four-level EPT over eight guest pages, unrestricted 64-bit guests with identity guest paging, VM exits for HLT/EPT violation/VMCALL, and a 16-region per-run frame tracker; KVM-only, with a clean unsupported path under TCG |
| Live patching | Four registered sites; a five-byte architectural NOP sled at a function entry is replaced by a relative `JMP` through the HHDM text alias, with AP quiescence, `cpuid` serialization, original-byte validation, and atomic apply/rollback |
| Audit | 32-record overwrite ring with monotonic sequence numbers, TSC timestamps, event type/status/subject/detail fields, and wrap accounting; user-visible snapshot/read syscalls gated by the initial user namespace plus `CAP_SYS_ADMIN`; privilege-denial records; append-only KFS audit log at `/mnt/audit.log` with a 40-byte `KAUDIT10` header, 48-byte entries, per-boot ids, and privileged `audit_sync` flush; 16 KiB rotation threshold with three retained `.1`–`.3` generations, a retirement counter, boot-id discovery across all retained files, and a privileged `audit_stream` reader over the retained chain |
| Lockdown | Monotonic `NONE`/`INTEGRITY`/`CONFIDENTIALITY` policy; module loading denied at `INTEGRITY`, live-patch apply denied at `CONFIDENTIALITY`; downgrades return `-EPERM`; public level query and initial-namespace `CAP_SYS_ADMIN` setter; boot-time `lockdown=none\|integrity\|confidentiality` (or `0\|1\|2`) command-line parameter applied before module loading |
| Coverage (M52) | Separate `COVERAGE=1` build compiles kernel and module C with `-fsanitize-coverage=trace-pc -g`; a recursion-safe collector normalizes PCs to `(range_id << 56) | (offset + 1)`, keeps bounded four-way per-CPU PC/edge tables of 65,536 entries each with round-robin eviction, and updates a 262,144-bit hashed global unique-edge bitmap only for newly inserted edges; kernel and loaded-module ranges are registered against the live PIE base; a versioned checksummed serial dump carries the build id, base, ranges, sorted PCs and edges, bounded chunks, and loss counters; `tools/coverage-report.py` verifies the dump and symbolizes it with `addr2line`/`objdump` into per-subsystem line/branch reports and a JSON baseline gate; ordinary self-test and release builds keep the collector inactive with 4-entry tables |
| Fuzzing (M53) | Separate `FUZZ=1` build forces self-test and coverage, links the M52 collector, and packages initramfs-only `/bin/fuzz` plus `/etc/fuzz/corpus`; the kernel publishes one 4 KiB read-only user view at `0x700000` with a generation counter, unique-edge estimate, 16,384-bit bitmap, and 64-record first-seen edge ring; a bounded 56-byte-header corpus (256 KiB, 256 entries, 512-byte inputs, 100,000 mutation inputs, 16 syscall ops, 32 rounds) is replayed and deterministically mutated; ELF/cpio/KFS/network parser seeds use the same kernel validators; `[FUZZ] KEEP` serial records retain generation-advancing inputs; the TSC watchdog and host wall-clock timeout bound a hang; triage minimizes `CRSH` inputs by byte deletion; `tools/fuzz-run.py` repackages the corpus per boot, merges KEEPs, classifies crashes/timeouts, restarts, and records JSON; ABI 85, no syscall or Limine module |
| Performance/CI (M54) | Calibrated-TSC bounded probes with median/p95/count/cell/source in deterministic `[PERF]` JSON and `perf:` aggregate lines; boot-to-idle and self-test phases separate from getpid/fork/futex/VFS/tmpfs/TCP/virtio-blk microbenchmarks; initramfs-only `/bin/perfprobe`; versioned `docs/perf-baseline.json` with cell-specific TCG 0.5/KVM 0.25 tolerances, fail-closed missing-baseline/cell handling, and exit 2 over-budget gate; `docs/ci-contract.json`, generated `include/kernel/ci_contract.h`, contract/evidence/documentation checkers, `tools/ci-local.sh`, `make ci`, hosted required CI jobs and self-hosted/nightly KVM job when `/dev/kvm` is available; ABI 85, no syscall or Limine module |
| Stack protection | Kernel and module objects build with `-fstack-protector-all -mstack-protector-guard=tls -mstack-protector-guard-reg=fs` and read the guard through `%fs:0x28`; user images build with `-fstack-protector-strong`; each possible CPU has a 64-bit boot guard in `struct percpu`, each scheduler thread has a canary, and the scheduler rebinds `MSR_IA32_FS_BASE` immediately before `context_switch()`; AP entry installs its CPU's FS base and `gdt_load` preserves the base across selector reloads; the BSP guard is rebindable after `boot_snapshot()`; M30 replaces the TLS guard at syscall entry/exit, user-origin IRQ entry/exit, initial ring-3 entry, and fork resume with interrupts disabled and no live instrumented frame, seeds new threads, and retires finished-thread guards under the scheduler lock; a mismatch tail-jumps through `__stack_chk_fail` to a fail-closed panic with the real caller, failure count, and a lock-free `module=` owner when the address belongs to a loaded module; user images use a per-process global-symbol guard at fixed read-only user VA `0x600000`, inherited by fork and reseeded only on a fresh load; the legacy global `__stack_chk_guard` and the nine unconditional kernel exports plus the `CONFIG_COVERAGE` hook remain fixed for older module objects |
| Speculation | Retpoline is the unconditional baseline: kernel C code builds with `-mindirect-branch=thunk-extern -mindirect-branch-register` and fifteen register thunks in `kernel/arch/x86_64/retpoline.asm`; modules build with `-mindirect-branch=thunk-inline`. CPUID leaf 7 and IA32_ARCH_CAPABILITIES gate IBRS/IBPB, STIBP, SSBD, MD_CLEAR, L1D_FLUSH, and TSX_CTRL. `speculation_apply_controls()` programs IA32_SPEC_CTRL and, when TAA applies, IA32_TSX_CTRL on every CPU; the policy treats an unproven CPU as vulnerable. The scheduler issues IBPB on a switch to a different process. The syscall-exit, initial-entry, resume, and ring-3 IRQ-return paths execute VERW immediately before CPL3 when the MDS/TAA policy requires it, otherwise they account a skipped clear. VM entry flushes L1D when L1TF-vulnerable and L1D_FLUSH is enumerated. Five `spec:` report lines expose features, capabilities, policy, controls, and counters; unsupported hosts keep retpoline and the documented fallback |
| Virtual memory | 64 VMAs/process, 16 processes, 16 cached files, 128 cache pages/file, 8,192 managed page descriptors; mmap window `0x1000000000`–`0x7000000000` |
| Swap | ATA PIO primary-master device; 16 MiB harness image, 8-sector header, 4,095 4 KiB slots; 256-page static RAM fallback |
| VFS | Static pools of 256 inodes, 512 dentries, 64 open files, 8 superblocks, and 32 mounts; absolute-path resolution, permissions, dentry cache, mount tree, per-process rooted resolution with a clamped `..`, growable page-cache-backed regular files, reference binds with recursive and read-only views, bind-cycle rejection, bind-only unmount, and object/reference accounting |
| Filesystems | tmpfs root plus additional tmpfs mounts from a shared eight-instance pool (256 nodes each); per-process chroot anchors; container rootfs seeding from a 64 KiB newc cpio subset; initramfs newc cpio unpacked from module 3; KFS persistent filesystem with 4 KiB blocks, 256 inodes, bitmaps, dual superblocks, a 32-block redo journal, replay, and fsck; bounded overlay type with up to four lowers, one upper/work pair on a single tmpfs/KFS superblock, upper-first reads, copy-up of files and parents, `.wh.` whiteouts, and `.wh..wh..opq` opaque directories |
| Block devices | ATA primary master `ata0` (swap) and primary slave `ata1` (KFS fallback), virtio-blk `vda`/`vdb`, plus RAM test devices `ram0` (64 sectors) and `ram1` (2,048 sectors) |
| PCI | 64-device static registry; hierarchical type-1 bridge scan with flat fallback; legacy CF8/CFC and ACPI MCFG ECAM; BAR sizing/mapping; bridge window decode; class and vendor/device lookup; PCIe capability walk, native slot hotplug, AER status/recovery, and rescan |
| PCI resources | Static allocator over I/O `[0x1000-0xEFFF]`, non-prefetchable MMIO `[0xC0000000-0xC7FFFFFF]`, and prefetchable MMIO `[0xC8000000-0xCFFFFFFF]`; preserves firmware assignments, fills unassigned root BARs, and rebuilds invalid bridge subtrees; 64-bit prefetchable BAR support; hotplug add re-runs assignment and binding |
| PCI routing | Root and per-bridge DSDT/SSDT `_PRT`/`PRTA` parser keyed by bus/slot/function/pin with a 256-route bound; bridge packages associated through `_BBN`, the root PCI HID, or bus 0; `_CRS`/`_UID` GSI-link resolution; bridge-before-root-before-swizzle selection with a recorded `bridge`/`root`/`swizzle` source; standard bridge swizzling; live Q35 exposes 128 root and zero bridge routes, with the bridge path covered by an AML fixture |
| Driver core | 16-entry static driver table with match/probe/remove; bind/unbind; four drivers registered during `driver_init()` (`virtio-blk`, `virtio-net`, `virtio-input`, `framebuffer`), plus the M11 e1000 driver registered by `net_init()` and bound through `pci_bind_all()` |
| Networking | Poll-driven stack: 64×2 KiB packet pool with 160-byte headroom; Ethernet with one 802.1Q tag; ARP cache (16); IPv4 and IPv6; ICMP/ICMPv6 echo; UDP and TCP; IPv4/IPv6 sockets (32 total, 4 queued datagrams, 8 KiB TCP receive window); DHCP client; A/AAAA DNS client; 48-route longest-prefix table; virtio-net and polled e1000 |
| Network devices | Loopback `lo`; virtio-net `eth0` (MAC 52:54:00:12:34:56); e1000 `eth1` at 01:01.0 (MAC 52:54:00:12:34:57) and `eth2` at 02:00.0 (MAC 52:54:00:12:34:58); the 00:08.0 e1000e remains an M10 IOMMU/AER endpoint and is not bound |
| Interrupts | LAPIC enabled; per-CPU 100 Hz LAPIC timer; all IPI vectors; MSI/MSI-X vectors `0x50`–`0xDF`; I/O APIC GSI routing for legacy INTx with level/active-low programming; bounded legacy-GSI and MSI/MSI-X CPU affinity that records the mask and programs the lowest online CPU; per-vector total and per-CPU delivery counters; VT-d interrupt remapping with a 256-entry IRT; legacy PIC masked |
| IOMMU | Intel VT-d DMAR/DRHD parse; 256-bus root table, per-bus 4 KiB context tables, identity domain 1 over 0–4 GiB, eight restricted 4 KiB domains, 256-entry queued-invalidation ring, polled faults; DMA and MSI/MSI-X are IOVA/IRTE-aware |
| DMA | 32-region coherent allocator, physically contiguous frames, 1 MiB per allocation, exact-size free validation; IOMMU-attached restricted domains; no streaming DMA or scatter-gather |
| Display | PCI class `0x03` driver bound to the Limine framebuffer; 1280×800×32 in the recorded matrix |
| Clock | Monotonic 10 ms BSP tick counter for the global clock; per-CPU timer ticks used as scheduler statistics; calibrated TSC used by M54 performance probes |
| Physical memory | 4 GiB allocator window, 4 KiB frames, 128 KiB used + 128 KiB allocated bitmaps |
| Page tables | One full kernel PML4 plus per-process minimal user PML4s; user roots contain the user half and a supervisor-only entry set with private upper-level tables; HHDM `0..4 GiB` as 2 MiB RW/NX non-global pages; W^X kernel image; fixed APIC/HPET and PCI BAR MMIO windows; U/S propagated through user page-table levels |
| Heap and slab | 8 MiB first-fit heap at `0xffffc00000000000`; page-backed slab caches |
| Module storage | Static 2 MiB kernel arena, snapshot capacity up to 16 Limine modules; sixteen modules copied before bootloader reclamation (the frozen M54 self-test copy holds 1,330,736 of 2,097,152 bytes); the loader uses eight 4 MiB slots; not heap-backed |
| Loadable modules | ET_REL loader with x86-64 relocations, `.kmod_info` metadata, nine unconditional versioned kernel exports plus `__sanitizer_cov_trace_pc` under `CONFIG_COVERAGE`, load/unload/refcount lifecycle, eight 4 MiB slots anchored plus or minus 512 MiB from the randomized kernel image, per-section W^X, slot guard pages, ring-0 fault recovery during guarded module calls, mandatory RSA-2048 PKCS#1 v1.5 + SHA-256 verification of a 320-byte trailer before parsing, mapping, relocation, or execution, and an eight-slot RSA-2048 keyring with certificate-chain import, half-open validity windows, terminal expiry, a checksummed persistent store with tombstones, fingerprint-validated provisioning, atomic rotation, permanent revocation, and denial of unknown, revoked, expired, duplicate, or reused key material |
| Key store (M43) | TPM 2.0 CRB sealing of the M36 key-store image with a random 256-bit data key, AES-256-GCM ciphertext/tag, a 12-byte TPM nonce, and an 80-byte authenticated envelope header; default PCR 7/10 policy with a narrower PCR 7 recovery policy; `keyseal=off\|auto\|require` defaults to `auto`, `require` fails closed on a missing TPM, policy mismatch, authentication failure, or missing persistent storage, and `auto` reports a plaintext fallback as `unsealed`; audit types 48/49; KFS paths `/mnt/keys.sealed` and `/mnt/keys.store` |
| Remote attestation (M44) | Endorsement-hierarchy restricted ECDSA P-256/SHA-256 AK via TPM2_CreatePrimary; `attest_quote` (74) returns a 176-byte versioned header, AK public area and SHA-256 fingerprint, selected PCR values, raw `TPMS_ATTEST`, and raw `TPMT_SIGNATURE`; `attest_log` (75) pages the TCG2 and kernel measurement logs in 4,096-byte chunks with a total-length query; nonce 1–64 bytes, PCR selection 1–8 of 0–23, generation serialized by a spinlock; audit types 50/51; test backend compiled only under `CONFIG_SELFTEST` and unreachable from syscall 74 |
| Revocation (M45) | Offline RSA-2048/SHA-256 revocation key compiled in separately from the M25 anchor; bounded `KREVB001` bundle (80-byte header, 40-byte key-id/fingerprint entries, 256-byte signature, 32-entry cap, 2,048-byte UAPI cap); monotonic serial and atomic apply; `/mnt/revocations.bundle` boot apply before module loading and `revocation=seed` variant ISO; 56-byte `MKREV001` key-store trailer with serial, tombstones, and SHA-256; `revocation_apply` (76) is root-in-initial-namespace, path 0 queries status; audit types 52/53; `/bin/revocationctl`; no online CRL/OCSP, TLS distribution, transparency log, or wall-clock expiry |
| Self-test build | `m54-dev`, `2026-12-21T12:33:42Z`; `SELFTEST=1` |
| Self-test kernel | `build/m54-final-selftest/kernel.elf`, 20,998,312 bytes |
| Self-test ISO | `build/m54-final-selftest/kernel.iso`, 26,712,064 bytes |
| Initramfs | `build/m54-final-selftest/initramfs.cpio`, 876,032 bytes; retains the M45/M47/M48/M49/M50 entries and adds `/bin/perfprobe` |
| Coverage build | `m54-dev`, `2026-12-22T15:29:35Z`; `COVERAGE=1`, `SELFTEST=1` |
| Coverage kernel | `build/m54-final-coverage/kernel.elf`, 53,844,712 bytes |
| Coverage ISO | `build/m54-final-coverage/kernel.iso`, 59,607,040 bytes |
| Coverage initramfs | `build/m54-final-coverage/initramfs.cpio`, 894,976 bytes |
| Release build | `m54-dev`, `2026-12-21T12:33:48Z` |
| Release kernel | `build/m54-final-release/kernel.elf`, 15,733,272 bytes |
| Release ISO | `build/m54-final-release/kernel.iso`, 21,446,656 bytes |
| Release initramfs | `build/m54-final-release/initramfs.cpio`, 876,032 bytes |
| Fuzz build | `m54-dev`, `2026-12-23T16:17:46Z`; `FUZZ=1`, `SELFTEST=1`, `COVERAGE=1` |
| Fuzz kernel | `build/m54-final-fuzz/kernel.elf`, 54,408,312 bytes |
| Fuzz ISO | `build/m54-final-fuzz/kernel.iso`, 60,233,728 bytes |
| Fuzz initramfs | `build/m54-final-fuzz/initramfs.cpio`, 957,952 bytes; retains the M45/M47/M48/M49/M50 entries and adds `/bin/perfprobe` plus the M53 `/bin/fuzz` and `/etc/fuzz/corpus` entries |
| Fuzz corpus | `build/m54-final-fuzz/fuzz-corpus.bin`, 2,517 bytes, 19 entries, checksum `60e7692068cd6aae`; campaign result is separate under `m54-fuzz-corpus.bin` |
| Performance baseline | `docs/perf-baseline.json`, build `m54-dev`, schema 1, KVM tolerance 0.25 / TCG tolerance 0.5; frozen copy `m54-perf-baseline.json` |
| CI contract | `docs/ci-contract.json` / `include/kernel/ci_contract.h`, schema 1, 7 jobs, 4 required checks, timeout 3600 s |
| In-kernel tests | 403 (13 M0 + 15 M1 + 19 M2 + 10 M3 + 10 M4 + 5 M5 + 10 M6 + 14 M7 + 12 M8 + 6 M9 + 8 M10 + 14 M11 + 9 M12 + 9 M13 + 8 M14 + 10 M15 + 8 M16 + 6 M17 + 7 M18 + 9 M19 + 5 M20 + 4 M21 + 4 M22 + 2 M23 + 5 M24 + 5 M25 + 6 M26 + 6 M27 + 6 M28 + 9 M29 + 5 M30 + 6 M31 + 6 M32 + 5 M33 + 6 M34 + 7 M35 + 6 M36 + 7 M37 + 7 M38 + 5 M39 + 5 M40 + 4 M41 + 5 M42 + 6 M43 + 6 M44 + 5 M45 + 5 M46 + 6 M47 + 7 M48 + 7 M49 + 7 M50 + 6 M51 + 6 M52 + 7 M53 + 7 M54) |
| Runtime symbols | 9,270 nm symbols in the self-test build; 7,010 in the release build |

The current M54 self-test build hashes are:

```text
ELF       4798a6723c4dcfa3aff71d3bc8c5b88ed484739fda9368ebfeb3743074c475e1
ISO       799837267a822d52a5f48f8cba2623ec950dd5d59d998381a484d94b909e6b7b
CPIO      5a092e4a6309833c0b7837043fb8cca514a69d2bff02c1a1dc4c9166ae6d1798
PERFPROBE 9a5706cc3d1ff5dfaad129c21c3ca70fa8487921bf25fb3ca1f9b71ee681db27
```

The coverage build hashes are:

```text
ELF   f14081b37cc2740151aa93e8d338b968673fc10262f3df26e6598e038a438063
ISO   e853310fd0723dc9712e572e67d71be842fa60a05a70a0dab9ce8567beac8713
CPIO  ae2181ec7f4f9eabf4505c24f6fb639d155cd6cdcaf6519d97458a942c1ddfa1
```

The release build hashes are:

```text
ELF   78a6fc8c38ea5c0c8c1f58507ebd349585ff8d145ec1f8450097b1ca09d9a0e6
ISO   891dba57919541b47ccf5294ed2f6bdfb900c431b01d83172175a177655376a7
CPIO  fd47aa36000d847d5b2dcbe90e28908e09c39f9a5a596091df301d0e1a600e8e
```

The fuzz build hashes are:

```text
ELF       8518894fc6668f6986de336825b18c59d6c49c6e5c757fc5f7ebb208574ae5c5
ISO       4cee23106b8a6fe15435c11cc5e22b625e6c1dcd463af6284a05c8a4b2728dde
CPIO      5d06e73ba01be870c408941cd9726006c70088ce8a27381167f5b062c465a336
CORPUS    c88c5c49f20f00b0f87f3ef78825603159d06b4f59ff3ca55c23d55fc50276d8
DRIVER    e891ff717df53d68946cab868eeff513fe6ce6c9273b6504641421a3dcf49d0d
```

## Stage 13 plan

Stage 13 is **COMPLETE** for the recorded scope across M43–M54. M43, M44,
M45, M46, M47, M48, M49, M50, M51, M52, M53, and M54 are complete with
executable evidence.
[Stage 13 plan](../plans/stage13.md) is the authoritative plan with
scope, tests, gates, evidence, dependencies, and non-claims.

| Workstream | Milestones | Scope | Tests |
| --- | --- | --- | ---: |
| A — Key management and attestation | M43–M46 | TPM-sealed key store; remote attestation; revocation distribution; production Secure Boot keys | 22 |
| B — General-purpose kernel | M47–M51 | `exec` (**M47 complete**); signals (**M48 complete**); thread groups and multi-CPU user execution (**M49 complete**); bind mounts and bounded overlays (**M50 complete**); interrupt affinity and per-bridge `_PRT` (**M51 complete**) | 33 |
| C — Assurance and automation | M52–M54 | Branch/line coverage (**M52 complete**); coverage-guided fuzzing (**M53 complete**); performance budgets and CI (**M54 complete**) | 20 |
| **Total** | **M43–M54** | | **75** |

| Milestone | Workstream | Scope | Tests |
| --- | --- | --- | --- |
| M43 | A | TPM-sealed key store with PCR policy — **COMPLETE** | 329–334 |
| M44 | A | Nonce-bound TPM quote and event-log retrieval — **COMPLETE** | 335–340 |
| M45 | A | Signed revocation bundle, serial, and persistence — **COMPLETE** | 341–345 |
| M46 | A | Production Secure Boot key hierarchy and rotation — **COMPLETE** | 346–350 |
| M47 | B | Atomic ELF64 `execve` — **COMPLETE** | 351–356 |
| M48 | B | Signals, masks, pending sets, and `sigreturn` — **COMPLETE** | 357–363 |
| M49 | B | Thread groups, futexes, and multi-CPU user execution — **COMPLETE** | 364–370 |
| M50 | B | Bind mounts and bounded overlays — **COMPLETE** | 371–377 |
| M51 | B | Interrupt affinity and per-bridge `_PRT` — **COMPLETE** | 378–383 |
| M52 | C | Symbolized branch/line coverage — **COMPLETE** | 384–389 |
| M53 | C | Coverage-guided fuzzing and triage — **COMPLETE** | 390–396 |
| M54 | C | Performance budgets and CI enforcement — **COMPLETE** | 397–403 |

The Stage 13 exit gates are the full 403-test suite across the ordinary matrix
and the dedicated TPM, Secure Boot, coverage, fuzz, and performance cells named
in the plan, plus unchanged M0–M42 evidence and, from now on, unchanged M43,
M44, M45, M46, M47, M48, M49, M50, M51, M52, M53, and M54 evidence. M43, M44,
M45, M46, M47, M48, M49, M50, M51, M52, M53, and M54 are complete for the
recorded scope.
