# Gate verification

Historical milestone gate procedures and evidence checks for M1 through M38.
M39–M54 test counts, recorded cell matrices, and evidence are in the
[verification matrix](../status/verification-matrix.md) and the
[Stage 13 plan](../plans/stage13.md). For the current test suite and commands,
start at the [testing overview](README.md).

## M1 gate verification (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Real `int3` handler | **PASS** | `exc.breakpoint` |
| Real `#UD` handler | **PASS** | `exc.invalid_opcode` |
| Real `#GP` handler | **PASS** | `exc.general_protection`, error code `0x28` |
| Real `#PF` handler and decode | **PASS** | `exc.page_fault`, `exc.page_fault_decode` |
| Structured diagnostics | **PASS** | `[EXC]` probe reports and fatal panic report |
| Deliberate page-fault panic report | **PASS** | [`m1-panic-bios-tcg.log`](../evidence/stage1/m1-panic-bios-tcg.log), QEMU exit 35 |
| Framebuffer output verified | **PASS** | `fb.pixels`, `fb.console`, plus the M1 screenshot |

The M1 evidence is historical and is not rewritten by the M2 or M3 runs.

## M2 gate verification (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Allocator invariants under stress | **PASS** | `pmm.stats`, `pmm.alloc`, `pmm.contiguous`, `pmm.stress`, `pmm.exhaustion`; exact statistic deltas and restoration |
| Heap/slab invariants under stress | **PASS** | `heap.basic`, `heap.aligned`, `heap.stress`, `heap.exhaustion`, `slab.basic`, `slab.grow`; validation after each phase |
| Page-table permission tests | **PASS** | `paging.layout`, `paging.wx`, `paging.map`, `paging.readonly`, `paging.nx` |
| Provable guard-page fault | **PASS** | `paging.guards`; real writes to the stack and heap guards produce not-present `#PF` records |
| Bootloader-memory reclamation without use-after-free | **PASS** | `pmm.reclaim`; snapshot accessors re-read after reclamation and the first reclaimed frame is written/read through the HHDM |
| Real page-fault evidence | **PASS** | probe records for read-only (`error=0x3`), NX (`error=0x11`), and guard/unmapped (`error=0x2`) faults |
| Release build reaches idle | **PASS** | [`m2-release-idle.log`](../evidence/stage1/m2-release-idle.log), idle marker, expected timeout 124 |

The test order is deliberate. `pmm_reclaim_bootloader()` runs before
`kernel_selftests_run()`, so every M2 test executes after the bootloader ranges
are released. `pmm.reclaim` then re-reads the snapshot accessors and touches
the first reclaimed frame through the direct map, which would fail if a stale
Limine pointer or a use-after-free remained.

## M3 gate verification (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| ACPI discovery and checksum validation | **PASS** | `acpi.rsdp`, `acpi.tables`, `acpi.madt`; validated RSDP, RSDT/XSDT, FADT, MADT, and HPET tables |
| xAPIC setup | **PASS** | `apic.local`; LAPIC ID agrees with CPUID and MMIO readback, SVR is enabled, TPR/ESR are clear, all LVT entries are masked |
| I/O APIC setup and masking | **PASS** | `apic.ioapic`; exactly one controller, ID/version readback, all 24 redirections read back masked |
| HPET initialization | **PASS** | `apic.hpet`; capabilities validated, main counter enabled and observed advancing |
| IRQ registry, dispatch, and EOI | **PASS** | `irq.registry`; invalid/duplicate registration rejected, handler invoked, dispatch/handled/EOI counters advance together |
| Timer calibration | **PASS** | `timer.calibration`; ACPI-PM reference measured, LAPIC frequency derived, period matches 100 Hz, LVT remains masked before start |
| Real timer interrupt delivery | **PASS** | `timer.interrupts`; at least 10 ticks with matching dispatch/EOI counts, elapsed time within 2× of the expected 100 ms, ISR bit clear |
| Monotonic clock | **PASS** | `timer.monotonic`; tick count and `clock_monotonic_ns()` advance together under live timer interrupts |
| Single interrupt source | **PASS** | `arch.pic`, `apic.ioapic`; PIC masks read `0xFFFF`, every I/O APIC redirection is masked, no device IRQ is unmasked |
| Release build reaches idle with timer running | **PASS** | [`m3-release-idle.log`](../evidence/stage1/m3-release-idle.log); `M3 boot complete; APIC timer clock running, idling`, expected timeout 124 |

M3 initialization was ordered deliberately. `irq_init`, ACPI discovery,
APIC/HPET setup, and timer calibration run before `pmm_reclaim_bootloader()`.
Those paths allocate three page-table frames and three MMIO leaf mappings, so
reclamation sees the post-setup allocator state. M3's recorded `pmm.reclaim`
contract held with the first reclaimed frame at `0x1000` under BIOS and
`0x87000` under UEFI, and all 57 M3 tests ran after bootloader memory had been
released. M4 starts the APs before reclamation as well; the MP trampoline adds
reclaimable low memory under UEFI, so the M4 first reclaimed frame is `0x1000`
in every configuration. See the M4 gate above.

## M4 gate verification (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Limine MP response and all APs online | **PASS** | `smp.online`; `smp: detected=4 online=4 bsp_index=0 bsp_lapic=0 max_cpus=8`, x2APIC off, MP records detached after startup |
| Per-CPU state and `%gs` self pointer | **PASS** | `smp.online`; every `percpu` self pointer matches its index, LAPIC IDs agree, and each CPU reports its timer/state |
| IPI ping delivery | **PASS** | `smp.ping`; each target's IPI count advances by exactly one |
| Synchronous and asynchronous cross-CPU calls | **PASS** | `smp.call`; functions run on every target with that CPU's `percpu`; `smp_call_wait()` observes completion |
| TLB shootdown on remote CPUs | **PASS** | `smp.tlb`; remote reads observe the remapped page contents after map/unmap, proving the shootdown completed |
| Scheduler startup on every CPU | **PASS** | `sched.init`; every CPU has an enabled current thread; BSP adopts its boot context; APs park theirs and enter the scheduler |
| Pinned thread execution and completion | **PASS** | `sched.thread`, `sched.cross_cpu`; BSP and AP workers run on the requested CPU and reach the expected counts |
| Preemption at IRQ exit | **PASS** | `sched.preempt`; two CPU-bound threads both run and the kernel records additional preemptions/switches under quantum 2 |
| SMP spinlock stress | **PASS** | `sched.spinlock`; four CPUs perform 2,000 locked increments each with no lost updates (final count 8,000) |
| Per-CPU timer and scheduler ticks | **PASS** | `sched.ticks`; every CPU's timer and scheduler tick counts advance by at least two |
| Release build reaches SMP idle | **PASS** | [`m4-release-idle.log`](../evidence/stage1/m4-release-idle.log); `M4 boot complete; SMP scheduler active on 4 CPUs, idling`, expected timeout 124 |
| Deliberate panic after all tests | **PASS** | [`m4-panic-bios-tcg.log`](../evidence/stage1/m4-panic-bios-tcg.log); all 67 tests pass, real `#PF`, resolved trace, exit 35 |

All four positive M4 logs report `-smp 4`, `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`, and 67 passing tests. AP startup and
scheduler initialization run before `pmm_reclaim_bootloader()`.
`boot_mp_detach()` drops the live Limine records before reclamation, and no AP
allocates a PMM frame. Limine's MP trampoline adds reclaimable low memory under
UEFI, so the first reclaimed frame is `0x1000` in every M4 configuration; the
M2 `pmm.reclaim` contract still passes.

## M5 gate verification (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Separate userland build | **PASS** | `user/` is built by its own Makefile; `kernel.elf` contains no user object and no `user_main`/`user_start_c`/`init_data_marker` symbol |
| Module snapshot before reclamation | **PASS** | All four logs show `module: copied=1 ... path="/boot/init.elf" size=20008` and `arena=20016/2097152 bytes` before `pmm: released ...` |
| ELF64 validation and malformed rejection | **PASS** | `elf.validate`; the real module has entry `0x400000` and two PT_LOAD segments; bad magic, `ET_REL`, zero phnum, and W+X are rejected |
| ELF loading, W^X/NX, stack, and teardown | **PASS** | `elf.load`; entry is user/RX, data is RW/NX, stack is RW/NX, argv is readable, and every tracked page/frame is released |
| Checked copies and EFAULT | **PASS** | `syscall.copy`; round-trip succeeds; unmapped, kernel, overflow, and read-only destinations are rejected without faulting |
| Syscall table and error convention | **PASS** | `syscall.table`; five valid numbers, names match, invalid numbers return `-ENOSYS`, invalid names are NULL |
| Ring-3 init and syscall stress | **PASS** | `user.init`; all four logs show `init: hello from ring 3`, the rejected pointer, the passed checks, `exited status=0`, and `getpid=1001 yield=10 write=4 exit=1` |
| Full matrix | **PASS** | 72/72 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m5-panic-bios-tcg.log`](../evidence/stage1/m5-panic-bios-tcg.log); all 72 pass, real `#PF`, resolved trace, exit 35 |
| Release build runs ring-3 init | **PASS** | [`m5-release-idle.log`](../evidence/stage1/m5-release-idle.log); init exits 0, then the M5 idle banner; timeout 124 is expected |
| CPL3 fault terminates only the process | **PASS** | supplementary [`m5-user-fault-sanity.log`](../evidence/stage1/m5-user-fault-sanity.log); intentional user `#PF` at `0xdead00`, no nested panic, 71/72 with only the expected `user.init` failure |

All four positive M5 logs report `-smp 4`, `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`, the module snapshot, the three `init:`
lines, `user: pid=1 tid=19 exited status=0`, and 72 passing tests. The M5 tests
run after `pmm_reclaim_bootloader()`, so the module snapshot must have copied
the init ELF into the static arena before reclamation. The init thread is pinned
to the BSP; the other CPUs remain in the scheduler but do not execute user code.

The supplementary fault run is **not** part of the 72-test gate. It builds a
throwaway init outside the tree with an intentional read of `0xdead00`, installs
it around the frozen self-test kernel, and expects `user.init` to be the only
failure (71 passed, 1 failed, exit 35). Its purpose is to exercise the CPL3
fault path and the `exception_depth` ordering that the positive gate cannot
exercise.

## M6 gate verification (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Separate userland build | **PASS** | `user/` builds `init.elf` and `m6test.elf`; `kernel.elf` contains no user object or user symbol |
| Two-module snapshot before reclamation | **PASS** | All four logs show `module: copied=2`, `/boot/init.elf` (20,016 bytes), `/boot/m6test.elf` (40,216 bytes), and `arena=60240/2097152 bytes` before `pmm: released ...` |
| Per-process address spaces and CR3 switching | **PASS** | `vm.address_space`; same virtual address maps to different frames in two processes; scheduler threads carry process/CR3 and the context switch loads CR3 on a change |
| VMA lifecycle and permissions | **PASS** | `vm.vma`; `mmap`/`mprotect`/`munmap` split, merge, validate, and place mappings in the mmap window |
| Demand paging | **PASS** | `vm.demand`; absent PTE, fault, present user/writable/NX PTE, round-trip, and protection toggle |
| File-backed page cache and private COW | **PASS** | `vm.file_mapping`; shared cache read/writeback, private read-only/COW start, private write isolation |
| COW fork and waitpid | **PASS** | `vm.cow_fork`; shared frames with `PAGE_COW`, parent/child write isolation; `user.m6_program` performs two forks and two waits |
| Reclaim and swap round-trip | **PASS** | `vm.reclaim_swap`; swap-out, `PAGE_SWAP` slot, swap-in, value preservation, slot release |
| Pressure reclaim | **PASS** | `vm.pressure`; forced low watermark triggers pressure reclaim and preserves data |
| ATA swap device | **PASS** | `swap.device`; `swap: device=ata slots=4095`, `ata_present()`, and `vm_swap_roundtrip_test()` |
| M6 syscall table | **PASS** | `syscall.m6_table`; 14 valid calls, frozen M5 prefix shorter, names match, invalid numbers return `-ENOSYS` |
| Ring-3 M6 program | **PASS** | `user.m6_program`; all four logs show `m6test: all ring 3 VM checks passed`, `user: pid=2 ... exited status=0`, and `m6: ring-3 program pid=2 forks=2 mmaps=6 memfds=2` |
| Full matrix | **PASS** | 82/82 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m6-panic-bios-tcg.log`](../evidence/stage1/m6-panic-bios-tcg.log); all 82 pass, real `#PF`, resolved trace, exit 35 |
| Release build runs ring-3 init | **PASS** | [`m6-release-idle.log`](../evidence/stage1/m6-release-idle.log); init exits 0, then the M6 idle banner; timeout 124 is expected |

All four positive M6 logs report `-smp 4`, `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`, `module: copied=2`,
`swap: device=ata slots=4095`, the three `init:` lines,
`user: pid=1 ... exited status=0`, the `m6test` lines,
`user: pid=2 ... exited status=0`, and 82 passing tests. The M6 tests run after
`pmm_reclaim_bootloader()`, so both module images must have been copied into
the static arena before reclamation. User processes remain pinned to the BSP;
the other CPUs run kernel threads and the scheduler.

## M7 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| Separate userland and initramfs | **PASS** | `user/` builds three ELFs; `tools/make-initramfs.sh` builds the archive; `kernel.elf` contains no user object or `m7test` symbol |
| Four-module snapshot before reclamation | **PASS** | All four logs show `module: copied=4`, `/boot/init.elf` (20,016 bytes), `/boot/m6test.elf` (40,216 bytes), `/boot/m7test.elf` (40,080 bytes), `/boot/initramfs.cpio` (1,024 bytes), and `arena=101344/2097152 bytes` before `pmm: released ...` |
| Block-device layer | **PASS** | `block.device`; four devices, `ram1` round-trip, range rejection, and `ata1` read |
| VFS root and initramfs | **PASS** | `vfs.root`; tmpfs root, unpacked archive, `/etc/motd`, directory/regular types, and `-ENOENT` |
| Path resolution | **PASS** | `vfs.path`; `.`/`..`/repeated `/`, `-ENOTDIR`, `-EINVAL`, and `-EEXIST` |
| File I/O and directory iteration | **PASS** | `vfs.file_io`; create/write/read/seek, `fsync`, truncate, zero fill, `getdents`, and `stat` |
| Rename and unlink | **PASS** | `vfs.rename_unlink`; rename, unlink, `-ENOTEMPTY`, `-EISDIR`, and `-ENOENT` |
| Permissions | **PASS** | `vfs.permissions`; uid-1000 denial, root-only `chmod`, and post-chmod read/write split |
| Mount and unmount | **PASS** | `vfs.mount`; hide/restore, fresh remount, nested-mount independence, and absent-mount failure |
| Page cache and mmap | **PASS** | `vfs.page_cache`; shared mapping of a regular file, write-through, unmap, `fsync`, and readback |
| KFS format and fsck | **PASS** | `kfs.format`; `KFS1M7`, 4 KiB blocks, clean fsck, free space/inodes, and mount |
| Secondary superblock fallback | **PASS** | [`m7-superblock-fallback.log`](../evidence/stage1/m7-superblock-fallback.log); primary copy zeroed, mount via copy 1, clean fsck, and counter 3 |
| KFS persistence | **PASS** | `kfs.persistence`; unmount/fsck/remount preserves the file |
| KFS crash recovery | **PASS** | `kfs.recovery`; post-commit crash, journal replay, committed entry, and new data persistence |
| KFS fsck repair | **PASS** | `kfs.fsck`; injected bitmap error detected/fixed, second fsck clean, file intact |
| M7 syscall table | **PASS** | `syscall.m7_table`; 28 valid calls, frozen M6 prefix shorter, names match, invalid numbers return `-ENOSYS` |
| Ring-3 M7 program | **PASS** | `user.m7_program`; all four logs show `m7test: ring 3 VFS checks passed`, `user: pid=5 ... exited status=0`, and `m7: ring-3 program pid=5 opens=6 mounts=1 getdents=1` |
| Full matrix | **PASS** | 96/96 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m7-panic-bios-tcg.log`](../evidence/stage1/m7-panic-bios-tcg.log); all 96 pass, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m7-release-boot1.log`](../evidence/stage1/m7-release-boot1.log) and [`m7-release-boot2.log`](../evidence/stage1/m7-release-boot2.log); same KFS image reports `persistent counter=1` then `=2`, clean fsck, expected timeout 124 |
| Framebuffer output | **PASS** | [`m7-framebuffer.png`](../evidence/stage1/m7-framebuffer.png); 1280×800 release capture with the M7 banner and `persistent counter=1` |

All four positive M7 logs report `-smp 4`, `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`, `module: copied=4`,
`syscall: ABI=1..28 count=28`, `block: devices=4`, `swap: device=ata slots=4095`,
the three `init:` lines, `user: pid=1 ... exited status=0`, the `m6test` lines,
`user: pid=2 ... exited status=0`, the `m7test` lines,
`user: pid=5 ... exited status=0`, `m7: ring-3 program pid=5 opens=6 mounts=1
getdents=1`, and 96 passing tests. The M7 tests run after
`pmm_reclaim_bootloader()`, so all four module images must have been copied into
the static arena before reclamation. The in-kernel KFS tests use `ram1`; the
release path uses the harness `ata1` image.

## M8 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| PCI enumeration | **PASS** | `pci.enum`; nine QEMU devices, including virtio-blk/net/input and the class-`0x03` display, in all four logs |
| MCFG ECAM | **PASS** | `pci.ecam`; ECAM and legacy CF8/CFC reads agree at three offsets; `m8: pci ... ecam=1` |
| BAR discovery and sizing | **PASS** | `pci.bars`; virtio-blk I/O BAR 128 bytes, MMIO BAR 16 KiB, both mapped; a display BAR contains the Limine framebuffer |
| IRQ vector allocator | **PASS** | `irq.vectors`; eight unique vectors from `0x50`–`0xDF`, release, double-free rejection, vector-0 rejection |
| Coherent DMA | **PASS** | `dma.alloc`; zero-filled page-aligned allocations, physical lookup, eight concurrent regions, complete release |
| Driver core and clean rebind | **PASS** | `driver.core`; four drivers bound, `vda` follows virtio-blk unbind/rebind; `virtio.blk_recover` preserves data across rebind |
| MSI/MSI-X | **PASS** | `pci.msix`; five-entry MSI-X table mapped, enabled, programmed with vector 80, entry unmasked |
| Block I/O | **PASS** | `virtio.blk`; sector read/write round-trip on `vda` with a completion interrupt and restore |
| Input events | **PASS** | `virtio.input`; QEMU `sendkey a` delivers `EV_KEY`/30/1 and advances the interrupt count |
| Network I/O | **PASS** | `virtio.net`; ARP request sent, 64-byte ARP reply received and validated, interrupt observed |
| Display driver | **PASS** | `display.vga`; class-`0x03` device bound as `framebuffer`, geometry and address match Limine |
| Full matrix | **PASS** | 108/108 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m8-panic-bios-tcg.log`](../evidence/stage1/m8-panic-bios-tcg.log); all 108 pass, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m8-release-boot1.log`](../evidence/stage1/m8-release-boot1.log) and [`m8-release-boot2.log`](../evidence/stage1/m8-release-boot2.log); same virtio-blk image reports `storage device=vda` and `persistent counter=1` then `=2` |
| Framebuffer output | **PASS** | [`m8-framebuffer.png`](../evidence/stage1/m8-framebuffer.png); 1280×800 release capture with the PCI/driver report, M8 banner, and `persistent counter=1` |

All four positive M8 logs report `-smp 4`, `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`, `module: copied=4`,
`syscall: ABI=1..28 count=28`, `block: devices=4`, `swap: device=ata slots=4095`,
`m8: pci devices=9 ecam=1`, `driver: registered=4 bound=4`,
`display: devices=1`, the three `init:` lines, `user: pid=1 ... exited
status=0`, the `m6test`/`m7test` lines, and 108 passing tests. The M8 tests run
after `pmm_reclaim_bootloader()`. The harness provides the virtio-blk, modern
virtio-keyboard, and virtio-net devices and injects the key through the QEMU
monitor; the in-kernel block tests use `vda`, while the M7 KFS tests continue to
use `ram1` and the release path uses `vda` with an `ata1` fallback.

## M9 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| Recursive bridge enumeration | **PASS** | `pci.bridge`; bridge `00:04.0`, e1000 `01:01.0`, ivshmem `01:02.0`, `bus_count=2`, `bridge_count=1` in all four logs |
| BAR/resource assignment and relocation | **PASS** | `pci.resources`; cleared child BARs and bridge windows are rebuilt, aligned, non-overlapping, inside their windows, and read back from config space |
| Bridge window programming | **PASS** | `pci.resources`; non-prefetchable `[0xc0000000-0xc00fffff]`, I/O `[0x1000-0x1fff]`, prefetchable `[0xc8000000-0xc80fffff]`; `pci_program_bridge_windows()` tightens windows to descendant BARs |
| 64-bit prefetchable allocation | **PASS** | `pci.resources`; ivshmem 64-bit BAR is allocated above `0xc8000000`, naturally aligned, read back through both BAR dwords, and kept inside the prefetchable window |
| ACPI `_PRT` parsing | **PASS** | `pci.intx_route`; 128 root `_PRT` entries, bridge slot-4 pin-B lookup, GSIF `_CRS`/`_UID` resolution to GSI 21, level/active-high |
| Legacy INTx through the I/O APIC | **PASS** | `irq.intx`; vector 83, I/O APIC redirection for GSI 21, two real e1000 interrupts, clean unroute/free |
| IRQ allocator stress | **PASS** | `irq.stress`; four full exhaust/free rounds, baseline preservation, duplicate-registration and double-free rejection |
| DMA allocator stress | **PASS** | `dma.stress`; 24 concurrent regions, exact-size accounting, wrong-size free rejection, 512 KiB allocation, full release |
| Full matrix | **PASS** | 114/114 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m9-panic-bios-tcg.log`](../evidence/stage1/m9-panic-bios-tcg.log); all 114 pass, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m9-release-boot1.log`](../evidence/stage1/m9-release-boot1.log) and [`m9-release-boot2.log`](../evidence/stage1/m9-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean |
| Framebuffer output | **PASS** | [`m9-framebuffer.png`](../evidence/stage1/m9-framebuffer.png); 1280×800 release capture with the M9 banner, bridge windows, and prefetchable range |

All four positive M9 logs report `-smp 4`, `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`, `module: copied=4`,
`syscall: ABI=1..28 count=28`, `block: devices=4`, `swap: device=ata slots=4095`,
`m8: pci devices=12 ecam=1`, `m9: bridge ... bus_count=2 bridge_count=1`,
`m9: resources ...`, `m9: intx ... gsi=21`, `driver: registered=4 bound=4`,
`display: devices=1`, the three `init:` lines, `user: pid=1 ... exited
status=0`, the `m6test`/`m7test` lines, and 114 passing tests. The M9 tests run
after the M8 tests. The e1000 is behind the QEMU bridge; the test allocates a
vector, programs the I/O APIC, and observes real INTx delivery before restoring
the route.

## M10 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| DMAR/DRHD discovery | **PASS** | `iommu.dmar`; DMAR base `0xfed90000`, version `0x10`, one DRHD, ECAP queued invalidation + interrupt remapping, identity domain 1 with a page table |
| DMA remapping | **PASS** | `iommu.dma`; restricted domain 2 maps descriptor IOVA `0x20000000` to physical `0x33000`; the `e1000e` transmit ring completes with `TDH=1` and no IOMMU fault |
| IOMMU fault reporting | **PASS** | `iommu.fault`; an unmapped `0x30000000` access from requester `00:08.0` produces exactly one recorded fault above the cleared baseline |
| Interrupt remapping | **PASS** | `iommu.ir`; vector 83, IRTE handle 3, MSI address `0xfee00070`, a real interrupt delivered through the remapped vector, clean disable and baseline restoration |
| Native hotplug removal | **PASS** | `pci.hotplug`; QEMU removes the `e1000` behind root port `00:07.0` on bus 2, the kernel reports `PCI_HOTPLUG_EVENT_REMOVED`, the child disappears, and slot presence detect clears |
| Native hotplug addition | **PASS** | `pci.hotplug_add`; QEMU adds the same `e1000`, the kernel reports `PCI_HOTPLUG_EVENT_ADDED`, and child `02:00.0` returns with BAR0 `0xfe600000` |
| AER detection | **PASS** | `pci.aer`; injected correctable error sets bit 0, injected uncorrectable error sets `0x10000`, both are parsed and reported, and the severity mask excludes the uncorrectable bit |
| AER recovery | **PASS** | `pci.aer_recover`; both status words clear, no uncorrectable event remains, the secondary-bus reset and rescan complete, and the child returns with a valid BAR |
| Full matrix | **PASS** | 122/122 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m10-panic-bios-tcg.log`](../evidence/stage1/m10-panic-bios-tcg.log); all 122 pass, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m10-release-boot1.log`](../evidence/stage1/m10-release-boot1.log) and [`m10-release-boot2.log`](../evidence/stage1/m10-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean |
| Framebuffer output | **PASS** | [`m10-framebuffer.png`](../evidence/stage1/m10-framebuffer.png); 1280×800 release capture with the M10 banner and `IOMMU/hotplug/AER active` |

All four positive M10 logs report `-smp 4`, `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`, `module: copied=4`,
`syscall: ABI=1..28 count=28`, `block: devices=4`, `swap: device=ata slots=4095`,
`m8: pci devices=15 ecam=1 blk=1af4:1001 net=1af4:1000 input=1af4:1052`,
`iommu: DMA translation=1 identity_domain=1 ir=1 irtes=0 faults=0`,
`m10: hotplug port 00:07.0 secondary=2 slot_cap=0x7b control=0x3f9 status=0x50`,
`m10: aer device 00:07.0 cap=0x100 severity=0x462030`,
`m10: aer device 00:08.0 cap=0x100 severity=0x462030`,
`driver: registered=4 bound=4`,
`display: vga0 1280x800 pitch=5120 bpp=32 bar=0 phys=0xfd000000`, the three
`init:` lines, `user: pid=1 ... exited status=0`, the `m6test`/`m7test` lines,
and 122 passing tests. The M10 section then prints the DMAR, restricted-DMA,
fault, remapped-interrupt, hotplug, and AER results listed in the test table.
QEMU's own `vtd_iommu_translate` and fault-compression messages during
`iommu.fault` are expected: the test deliberately touches an unmapped IOVA.

## M11 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| Packet buffers and checksums | **PASS** | `net.pbuf` and `net.checksum`; the 64-buffer pool exhausts and recovers, reference counting and push/pull work, and IPv4/pseudo-header checksums validate and detect corruption |
| Ethernet/ARP/IPv4/IPv6/ICMP/UDP/TCP | **PASS** | `net.stack`, `net.loopback`, and `net.ipv6`; four interfaces and two routes register, and IPv4 ICMP/UDP/TCP plus IPv6 ICMPv6/UDP/TCP loopback round-trips complete |
| Defensive parsing and fuzzing | **PASS** | `net.fuzz`; eight malformed frames and 256 deterministic random frames are rejected, counters advance, and no buffer or socket leaks |
| DHCP client | **PASS** | `net.dhcp`; DISCOVER/OFFER/REQUEST/ACK installs `10.0.2.15/24`, gateway `10.0.2.2`, DNS `10.0.2.3`, and a gateway ping succeeds |
| Routing and ARP | **PASS** | `net.routing`; longest-prefix IPv4 selection, IPv6 loopback selection, ARP population/flush/resolve all verified |
| Live e1000 UDP/TCP | **PASS** | `net.live_sockets`; UDP and TCP round-trips through the e1000 to host ports 39002/39001 |
| DNS client | **PASS** | `net.dns`; A/AAAA queries to host port 39003 return `192.0.2.45` and `2001:db8::45` |
| Host-forwarded server paths | **PASS** | `net.hostfwd`; guest TCP 39004 and UDP 39005 accept and echo host probes |
| Socket stress | **PASS** | `net.stress`; all 24 sockets exhaust, 32 UDP datagrams round-trip, and a 4 KiB TCP stream plus 2 KiB reply complete |
| Syscall ABI 29–37 | **PASS** | `syscall.m11_table`; 37 calls, frozen M7 boundary, nine expected names, `-ENOSYS` for 38 |
| Ring-3 socket program | **PASS** | `user.m11_program`; `m11test.elf` runs as pid 6, exercises all nine calls, exits 0, and leaves no socket |
| Full matrix | **PASS** | 136/136 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m11-panic-bios-tcg.log`](../evidence/stage1/m11-panic-bios-tcg.log); all 136 pass, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m11-release-boot1.log`](../evidence/stage1/m11-release-boot1.log) and [`m11-release-boot2.log`](../evidence/stage1/m11-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean |
| Framebuffer output | **PASS** | [`m11-framebuffer.png`](../evidence/stage1/m11-framebuffer.png); 1280×800 release capture with the e1000/net stack report and `Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active` |

All four positive M11 logs report `-smp 4`, `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`, `module: copied=5`,
`syscall: ABI=1..37 count=37`, `block: devices=4`, `swap: device=ata slots=4095`,
`m8: pci devices=15 ecam=1 blk=1af4:1001 net=1af4:1000 input=1af4:1052`,
`iommu: DMA translation=1 identity_domain=1 ir=1 irtes=0 faults=0`,
`m10: hotplug port 00:07.0 secondary=2 slot_cap=0x7b control=0x3f9 status=0x50`,
`m10: aer device 00:07.0 cap=0x100 severity=0x462030`,
`m10: aer device 00:08.0 cap=0x100 severity=0x462030`,
`driver: registered=4 bound=4`,
`display: vga0 1280x800 pitch=5120 bpp=32 bar=0 phys=0xfd000000`,
`e1000: eth1 ...`, `e1000: eth2 ...`,
`net: stack ready interfaces=4 routes=2 default=eth0`, the three `init:`
lines, `user: pid=1 ... exited status=0`, the `m6test`/`m7test` lines,
`user: pid=6 ... exited status=0`, and 136 passing tests. The M11 section then
prints the pbuf, checksum, stack, loopback/IPv6, fuzz, DHCP, routing, live
echo, DNS, host-forwarded, stress, syscall, and ring-3 results listed in the
test table. DHCP RTT varies by configuration (549 us BIOS/TCG, 676 us
UEFI/TCG, 78 us BIOS/KVM, 57 us UEFI/KVM); the test asserts the lease and
exchange counts, not a fixed RTT.

## M12 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| ET_REL parsing, metadata, and validation | **PASS** | `module.parse`; ELF64 `ET_REL`/`EM_X86_64`, 0x7c-byte `.kmod_info`, and rejection of bad magic, truncation, ABI 2, and export version 2 with `-EINVAL` |
| Load, metadata, exports, and unload | **PASS** | `module.load`; stable name/version/page count, metadata address, disjoint text/data, exported calls, `-ENOENT` for an unexported symbol, clean unload |
| x86-64 relocations | **PASS** | `module.reloc`; 64/32/16/8-bit absolute and PC-relative relocations resolve a function, globals, a string pointer, and a heap round-trip |
| Undefined import, name validation, duplicate name | **PASS** | `module.symbol`; missing import `-ENOENT`, invalid name `-EINVAL`, duplicate name `-EEXIST` with the original retained |
| W^X and guard pages | **PASS** | `module.wx`; RX text, RW/NX data, R/NX metadata, unmapped slot guard page and post-span page |
| Refcounted unload and teardown | **PASS** | `module.unload`; live reference `-EBUSY`, every page unmapped after unload, second unload `-ENOENT`, second put `-EINVAL` |
| Guarded fault recovery | **PASS** | `module.fault`; `m12fault` write produces exactly one fault, returns `-EFAULT`, records `last_fault_cr2=0xffffffffdead0000`, and leaves no module |
| Eight-slot limit | **PASS** | `module.limit`; eight copies load, ninth returns `-ENOSPC`, all eight unload, active count returns to zero |
| Non-faulting init failure | **PASS** | `module.init_fail`; `m12fail` returns `-EINVAL`, increments `init_failures` exactly once, leaves no module loaded |
| Full matrix | **PASS** | 145/145 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m12-panic-bios-tcg.log`](../evidence/stage1/m12-panic-bios-tcg.log); 145 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m12-release-boot1.log`](../evidence/stage1/m12-release-boot1.log) and [`m12-release-boot2.log`](../evidence/stage1/m12-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded |
| Framebuffer output | **PASS** | [`m12-framebuffer.png`](../evidence/stage1/m12-framebuffer.png); 1280×800 release capture with the module load/loader report and `loadable modules active` |

All four positive M12 logs report `-smp 4`, `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`,
`module: copied=10 capacity=12 arena=156144/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=5 slots=8`,
`syscall: ABI=1..37 count=37`, `block: devices=4`,
`swap: device=ata slots=4095`,
`m8: pci devices=15 ecam=1 blk=1af4:1001 net=1af4:1000 input=1af4:1052`,
`iommu: DMA translation=1 identity_domain=1 ir=1 irtes=0 faults=0`,
`m10: hotplug port 00:07.0 secondary=2 slot_cap=0x7b control=0x3f9 status=0x50`,
`m10: aer device 00:07.0 cap=0x100 severity=0x462030`,
`m10: aer device 00:08.0 cap=0x100 severity=0x462030`,
`driver: registered=4 bound=4`,
`display: vga0 1280x800 pitch=5120 bpp=32 bar=0 phys=0xfd000000`,
`e1000: eth1 ...`, `e1000: eth2 ...`,
`net: stack ready interfaces=4 routes=2 default=eth0`, the three `init:`
lines, `user: pid=1 ... exited status=0`, the `m6test`/`m7test` lines,
`user: pid=6 ... exited status=0`, and 145 passing tests. Each log also loads
`m12sample` eight times with `pages=6 relocations=23 exports=7`, prints
`kmod: m12 sample init` and `kmod: m12 sample exit`, loads the eight
`m12copy0`–`m12copy7` slot-limit copies, and exercises the guarded `m12fault`
recovery. The M12 section then prints the module parse, load, relocation, W^X,
unload, symbol, fault, limit, and init-failure results listed in the test
table.

## M13 gate verification (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Namespace registry and initial namespaces | **PASS** | `ns.init`; six distinct initial namespaces with IDs 1–6, registry lookup, type names, `kernel`/`localdomain`, and creation statistics |
| UTS isolation and validation | **PASS** | `ns.uts`; clone parent/owner/refcount, copied name, isolated hostname/domain changes, empty/`/`/NUL/overlong rejection, and exact destroy accounting |
| User namespace mapping and nesting | **PASS** | `ns.user`; initial identity mapping, inside 0→parent 1000/2000, unmapped inside 1 rejection, nested composition, and release |
| PID allocation and depth | **PASS** | `ns.pid`; counters start at 1, independent child allocation, fourth level rejected, NULL namespace returns 0 |
| Mount namespace isolation | **PASS** | `ns.mount`; clone shares a refcounted superblock and `shared` contents, namespace-local unmount affects only the clone, clone-only mount is invisible initially, and teardown restores the mount count |
| Network namespace isolation | **PASS** | `ns.net`; one private up loopback at `127.0.0.1`, its own default device and route to itself, and unchanged initial namespace devices |
| IPC namespace and SysV queues | **PASS** | `ipc.queues`; key reuse, `IPC_EXCL`, `IPC_PRIVATE`, `STAT`/`RMID`, invalid id/command errors, and exact create/remove counters |
| Syscall ABI 38–52 | **PASS** | `syscall.m13_table`; 52 contiguous calls, frozen M11/M12 boundaries, all fifteen names, and `-ENOSYS` for call 53 |
| Ring-3 namespace/IPC program | **PASS** | `user.m13_program`; `m13test.elf` runs as pid 8, unshares all six types, maps uid/gid, isolates UTS and IPC, forks a PID-namespace child, exits 0, and advances all fifteen counters |
| Full matrix | **PASS** | 154/154 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m13-panic-bios-tcg.log`](../evidence/stage1/m13-panic-bios-tcg.log); 154 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m13-release-boot1.log`](../evidence/stage1/m13-release-boot1.log) and [`m13-release-boot2.log`](../evidence/stage1/m13-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded |
| Framebuffer output | **PASS** | [`m13-framebuffer.png`](../evidence/stage1/m13-framebuffer.png); 1280×800 release capture shows the namespace/IPC lines and `user/mount/PID/network/UTS/IPC namespaces active` |

All four positive M13 logs report `-smp 4`, `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`,
`module: copied=11 capacity=12 arena=207072/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=5 slots=8`,
`ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0`,
`ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel`,
`ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0`,
`syscall: ABI=1..52 count=52`, `block: devices=4`,
`swap: device=ata slots=4095`,
`m8: pci devices=15 ecam=1 blk=1af4:1001 net=1af4:1000 input=1af4:1052`,
`iommu: DMA translation=1 identity_domain=1 ir=1 irtes=0 faults=0`,
`m10: hotplug port 00:07.0 secondary=2 slot_cap=0x7b control=0x3f9 status=0x50`,
`m10: aer device 00:07.0 cap=0x100 severity=0x462030`,
`m10: aer device 00:08.0 cap=0x100 severity=0x462030`,
`driver: registered=4 bound=4`,
`display: vga0 1280x800 pitch=5120 bpp=32 bar=0 phys=0xfd000000`,
`e1000: eth1 ...`, `e1000: eth2 ...`,
`net: stack ready interfaces=4 routes=2 default=eth0`, the three `init:`
lines, `user: pid=1 ... exited status=0`, the `m6test`/`m7test`/`m11test`
lines, `user: pid=6 ... exited status=0`, `user: pid=8 ... exited status=0`,
and 154 passing tests. The M13 section prints
`m13: initial namespaces user=1 uts=2 pid=3 mnt=4 net=5 ipc=6`, the UTS/user/
PID/mount/network/IPC verification lines, `m13: syscall ABI extended to 52
calls`, `m13test: ring 3 namespace and IPC checks passed`, and
`m13: ring-3 namespace/IPC program pid=8 unshares=6`. Each log also loads
`m12sample` eight times with `pages=6 relocations=23 exports=7`, prints
`kmod: m12 sample init` and `kmod: m12 sample exit`, loads the eight
`m12copy0`–`m12copy7` slot-limit copies, and exercises the guarded `m12fault`
recovery. The ring-3 program checks the six initial IDs, performs a
private-queue message round trip, rejects `unshare(0)` and an unknown flag bit,
unshares each namespace type in turn, maps uid/gid 0, sets a private UTS
name/domain, proves cross-IPC-namespace queue rejection, unshares the PID
namespace, forks a child that observes PID 1 and PPID 0, waits for status 7,
and exits 0.

## M14 gate verification (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| EEVDF policy, weights, and deadlines | **PASS** | `sched.eevdf_policy`; the 40-entry Linux nice table, weighted virtual deltas, deadline computation, slice clamping, invalid-parameter rejection, and wrap accounting are exact |
| Eligibility, wakeup clamp, and ordering | **PASS** | `sched.eevdf_order`; empty-queue behavior, enqueue/dequeue/duplicate/mid-queue removal, wakeup clamping, monotonic `min_vruntime`, eligibility, weighted deadlines, and deadline-based preemption |
| Scheduler inspection and self-tuning | **PASS** | `sched.eevdf_attrs`; thread-info fields and state names, self-only nice/slice changes, invalid IDs/parameters, 1-tick and 2-tick slice rounding, `min_vruntime` progress, queue bounds, and global counters |
| Equal-weight fairness | **PASS** | `sched.eevdf_fair`; two CPU-bound nice-0 workers both make progress with count ratio ≤4 and vruntimes within 200 ms; recorded worst ratio 1.12 |
| Weighted CPU share | **PASS** | `sched.eevdf_weighted`; nice −5/+5 workers use weights 3,121/335, and the high-weight worker gets more than twice the counts and ticks; recorded minimum ratio 7.96 |
| Slice-length latency | **PASS** | `sched.eevdf_latency`; 10 ms and 50 ms slices keep equal-weight CPU shares comparable while short-slice expirations are more than twice as frequent; recorded 35–36 versus 7 |
| Syscall ABI 53–54 | **PASS** | `syscall.m14_table`; 54 contiguous calls, frozen M13 `msgctl` prefix, 54–55 boundary behavior, and public slice constants |
| Ring-3 scheduler program | **PASS** | `user.m14_program`; `m14test.elf` runs as pid 10, exercises `schedset`/`schedget`, invalid values/pointers, tick monotonicity, and fork inheritance, exits 0, and advances both counters |
| Full matrix | **PASS** | 162/162 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m14-panic-bios-tcg.log`](../evidence/stage1/m14-panic-bios-tcg.log); 162 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m14-release-boot1.log`](../evidence/stage1/m14-release-boot1.log) and [`m14-release-boot2.log`](../evidence/stage1/m14-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded |
| Framebuffer output | **PASS** | [`m14-framebuffer.png`](../evidence/stage1/m14-framebuffer.png); 1280×800 release capture shows the EEVDF startup and `EEVDF scheduler active on 4 CPUs` idle banner |

All four positive M14 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=12 capacity=12 arena=236704/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=5 slots=8`,
`sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns
nice0_weight=1024`,
`ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0`,
`ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel`,
`ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0`,
`syscall: ABI=1..54 count=54`, `block: devices=4`,
`swap: device=ata slots=4095`,
`m8: pci devices=15 ecam=1 blk=1af4:1001 net=1af4:1000 input=1af4:1052`,
`iommu: DMA translation=1 identity_domain=1 ir=1 irtes=0 faults=0`,
`m10: hotplug port 00:07.0 secondary=2 slot_cap=0x7b control=0x3f9 status=0x50`,
`m10: aer device 00:07.0 cap=0x100 severity=0x462030`,
`m10: aer device 00:08.0 cap=0x100 severity=0x462030`,
`driver: registered=4 bound=4`,
`display: vga0 1280x800 pitch=5120 bpp=32 bar=0 phys=0xfd000000`,
`e1000: eth1 ...`, `e1000: eth2 ...`,
`net: stack ready interfaces=4 routes=2 default=eth0`, the three `init:`
lines, `user: pid=1 ... exited status=0`, the `m6test`/`m7test`/`m11test`/
`m13test` lines, `user: pid=10 ... exited status=0`, and 162 passing tests.
The M14 section prints
`m14: EEVDF weights, slice scaling, deadlines, and accounting verified`,
`m14: eligibility, wakeup clamp, weighted order, and preemption verified`,
`m14: scheduler attributes nice=0 weight=1024 slice=20000000 ns ...`,
`m14: fair pair counts=520480/523387 ticks=36/35 ...`,
`m14: weighted nice=-5/3121 totals=924234/116366 ticks=63/8 ...`,
`m14: latency slices expirations short=35 long=7 ...`,
`m14: syscall ABI extended to 54 calls`,
`m14test: ring 3 EEVDF scheduler checks passed`, and
`m14: ring-3 scheduler program pid=10 schedsets=10 schedgets=10`.

## M15 gate verification (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Trace core, names, and boot marker | **PASS** | `trace.core`; initialized/disabled state, stats getters with NULL rejection, capacity 64, CPU count, TSC frequency, all category/event names, unknown-name handling, NULL snapshot, and retained BOOT_READY marker |
| Overwrite ring and global sequence | **PASS** | `trace.ring`; 80 injected records retain exactly 64, at least 16 are overwritten, retained `arg0` spans 16–79, sequences increase strictly, and the CPU ring count equals capacity |
| Enable/disable/clear/stats and bounded reads | **PASS** | `trace.control`; disabled recording is a no-op, state and stats agree, clear resets events/overwrites/reads/counters and advances clears, and snapshots copy only the requested prefix |
| Scheduler tracepoints | **PASS** | `trace.sched`; two nice-0 AP workers produce switch, slice, preempt, and yield records |
| IRQ tracepoints | **PASS** | `trace.irq`; vector `0xEF` via self-IPI and sampled LAPIC-timer records both appear |
| Syscall tracepoints | **PASS** | `trace.syscall`; `CALL(3)` and `UNKNOWN(57)` records appear and the global call/unknown counters advance by exactly 2/1 |
| Module tracepoints | **PASS** | `trace.kmod`; loading and unloading `/boot/m12sample.elf` produces KMOD LOAD and UNLOAD records |
| Bounded overhead | **PASS** | `trace.overhead`; 20,000 disabled and 20,000 enabled records retain the expected window and cost below 100,000 ns/event (317–320 ns TCG, 39–40 ns KVM) |
| Syscall ABI 55–56 | **PASS** | `syscall.m15_table`; frozen M13/M14 maximums 52/54, live maximum 56, contiguous table, both names, call 57 `-ENOSYS`, and exact counter increments |
| Ring-3 tracing program | **PASS** | `user.m15_program`; `m15test.elf` runs as pid 12, exercises controls/reads/overwrite/fork tracing, exits 0, and advances the tracectl/traceread and category counters |
| Full matrix | **PASS** | 172/172 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m15-panic-bios-tcg.log`](../evidence/stage1/m15-panic-bios-tcg.log); 172 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m15-release-boot1.log`](../evidence/stage1/m15-release-boot1.log) and [`m15-release-boot2.log`](../evidence/stage1/m15-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, tracing default-off |
| Framebuffer output | **PASS** | [`m15-framebuffer.png`](../evidence/stage1/m15-framebuffer.png); 1280×800 release capture shows the trace report and `tracing ready, idling` banner |

All four positive M15 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=13 capacity=16 arena=266752/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=5 slots=8`,
`sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns
nice0_weight=1024`,
`ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0`,
`ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel`,
`ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0`,
`syscall: ABI=1..56 count=56`, `block: devices=4`,
`swap: device=ata slots=4095`,
`m8: pci devices=15 ecam=1 blk=1af4:1001 net=1af4:1000 input=1af4:1052`,
`iommu: DMA translation=1 identity_domain=1 ir=1 irtes=0 faults=0`,
`m10: hotplug port 00:07.0 secondary=2 slot_cap=0x7b control=0x3f9 status=0x50`,
`m10: aer device 00:07.0 cap=0x100 severity=0x462030`,
`m10: aer device 00:08.0 cap=0x100 severity=0x462030`,
`driver: registered=4 bound=4`,
`display: vga0 1280x800 pitch=5120 bpp=32 bar=0 phys=0xfd000000`,
`e1000: eth1 ...`, `e1000: eth2 ...`,
`net: stack ready interfaces=4 routes=2 default=eth0`, the three `init:`
lines, `user: pid=1 ... exited status=0`, the `m6test`/`m7test`/`m11test`/
`m13test`/`m14test`/`m15test` lines, `user: pid=12 ... exited status=0`, and
172 passing tests. The M15 section prints
`m15: tracing initialized capacity=64 cpus=4 boot_ready=1`,
`m15: overwrite ring retained=64 overwritten=16 first=16 last=79`,
`m15: enable/disable/clear/read controls and bounded snapshots verified`,
`m15: scheduler tracepoints ...`,
`m15: IRQ tracepoints external_vector=0xef ...`,
`m15: syscall tracepoints ...`,
`m15: module tracepoints load/unload verified`,
`m15: trace overhead events=20000 ... ns_per_event=...`,
`m15: syscall ABI extended to 56 calls`,
`m15: ring-3 tracing program pid=12 ...`,
the final `trace: events=...`/`trace: categories ...` report, and the ten
results listed under [M15 test cases](test-cases.md#m15-test-cases). The recorded overhead
is 317/320 ns/event under TCG and 39/40 ns/event under KVM; all four runs
retain 64 records and overwrite 16 in the ring test.

## M16 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| Container core, defaults, and validation | **PASS** | `container.init`; eight ready objects, zero counters, frozen M13/M14/M15 maxima, live maximum 63, constants, default bitmap composition/exclusions, kernel-context capability checks, NULL getter rejection, and invalid create parameters |
| Lifecycle API | **PASS** | `container.create`; exact name/owner/limits/state, six distinct namespaces different from the initial set, proxy identity, missing/double-destroy `-ESRCH`, and slot reuse with zero capabilities and unlimited limits |
| Private filesystem and namespace isolation | **PASS** | `container.isolation`; host paths absent, parent traversal clamped, private file visible only inside, host view unchanged, and mount count restored |
| CPU/memory/I/O/PID limits | **PASS** | `container.limits`; quota boundaries, tick rejection, memory page release, exact used amounts and per-limit hit counters, and zero limits meaning unlimited |
| Capability bitmap | **PASS** | `container.caps`; kernel context holds every capability, `capget` rejects NULL, default/none/all round-trips, and destroy succeeds |
| Monotonic seccomp filtering | **PASS** | `container.seccomp`; `getuid` denial and counters, widening/NULL rejection, and a second narrowing step denying `capget` while `getpid` and `seccomp` stay allowed |
| Syscall ABI 57–63 | **PASS** | `syscall.m16_table`; frozen M13/M14/M15 maximums, live maximum 63, contiguous table, all seven names, call 64 `-ENOSYS`, and exact counter increments |
| Ring-3 container workload | **PASS** | `user.m16_program`; `m16test.elf` runs as pid 14, exercises lifecycle/isolation/limits/capabilities/seccomp, exits 137 by CPU quota, advances the counters, and leaves no container behind |
| Full matrix | **PASS** | 180/180 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m16-panic-bios-tcg.log`](../evidence/stage1/m16-panic-bios-tcg.log); 180 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m16-release-boot1.log`](../evidence/stage1/m16-release-boot1.log) and [`m16-release-boot2.log`](../evidence/stage1/m16-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, empty container pool |
| Framebuffer output | **PASS** | [`m16-framebuffer.png`](../evidence/stage1/m16-framebuffer.png); 1280×800 release capture shows the module/KFS/scheduler output, trace report, and `container core ready; tracing ready, idling` banner |

All four positive M16 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=14 capacity=16 arena=326832/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=5 slots=8`,
`container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0`,
`sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns
nice0_weight=1024`,
`ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0`,
`ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel`,
`ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0`,
`syscall: ABI=1..63 count=63`, `block: devices=4`,
`swap: device=ata slots=4095`,
`m8: pci devices=15 ecam=1 blk=1af4:1001 net=1af4:1000 input=1af4:1052`,
`iommu: DMA translation=1 identity_domain=1 ir=1 irtes=0 faults=0`,
`m10: hotplug port 00:07.0 secondary=2 slot_cap=0x7b control=0x3f9 status=0x50`,
`m10: aer device 00:07.0 cap=0x100 severity=0x462030`,
`m10: aer device 00:08.0 cap=0x100 severity=0x462030`,
`driver: registered=4 bound=4`,
`display: vga0 1280x800 pitch=5120 bpp=32 bar=0 phys=0xfd000000`,
`e1000: eth1 ...`, `e1000: eth2 ...`,
`net: stack ready interfaces=4 routes=2 default=eth0`, the three `init:`
lines, `user: pid=1 ... exited status=0`, the `m6test`/`m7test`/`m11test`/
`m13test`/`m14test`/`m15test` lines, `user: pid=12 ... exited status=0`,
`user: pid=14 ... exited status=137`, and 180 passing tests. The M16 section
prints `m16: container core ready caps=0x63ef30eb default=0x1a430eb`,
`m16: lifecycle create/info/destroy objects created=2 destroyed=2`,
`m16: private root hides host paths and clamps parent traversal`,
`m16: cpu/memory/io/pid quotas enforced with per-limit hit counters`,
`m16: capability bitmap stored per container and subset-checked at create`,
`m16: monotonic seccomp mask denies getuid/capget and rejects widening`,
`m16: syscall ABI extended to 63 calls`,
`m16: ring-3 container workload pid=14 exit=137 creates=10 destroys=10
enters=1 seccomp=3`, and the eight results listed under
[M16 test cases](test-cases.md#m16-test-cases). All four configurations report the same
`180 passed, 0 failed` summary and `[TEST] exit: PASS`.

## M17 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| Rooted path resolution | **PASS** | `vfs.chroot`; rooted open/read, `..` clamped at the anchor, `stat("/..")` as a directory, host paths invisible through the anchor, `-ENOTDIR` for a file, and `-EINVAL` for a relative path |
| Rooted operations across mounts | **PASS** | `vfs.chroot_ops`; rooted mkdir/create/write/stat/chmod/rename/truncate/unlink/rmdir plus tmpfs mount/write/umount inside the anchor, `..` clamped at a mounted anchor, and the host view restored |
| Container rootfs seeding | **PASS** | `container.rootfs`; valid newc image creates nested directories and files, exact payload read, second seed `-EEXIST`, success/denial counters, and clean destroy |
| Rootfs rejection paths | **PASS** | `container.rootfs_reject`; NULL/zero/oversized image, unknown id, missing trailer, bad magic, `..` component, and symlink entry each return the exact error without consuming the one-shot seed |
| Syscall ABI 64–65 | **PASS** | `syscall.m17_table`; frozen M16 maximum `capget`, M17 maximum `container_rootfs` (65), live maximum at least 65 (69 in M20), contiguous table, both names, 64 KiB limit, the first call above `UAPI_SYSCALL_MAX` `-ENOSYS`, and exact counter increments |
| Ring-3 filesystem-view workload | **PASS** | `user.m17_program`; `m17test.elf` runs as pid 18 and exits 0, advances chroot/rootfs/container counters, records denials, and leaves no container behind |
| Full matrix | **PASS** | 186/186 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m17-panic-bios-tcg.log`](../evidence/stage1/m17-panic-bios-tcg.log); 186 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m17-release-boot1.log`](../evidence/stage1/m17-release-boot1.log) and [`m17-release-boot2.log`](../evidence/stage1/m17-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, empty container pool with `rootfs=0/0` |
| Framebuffer output | **PASS** | [`m17-framebuffer.png`](../evidence/stage1/m17-framebuffer.png); 1280×800 release capture shows the module/KFS/scheduler output and `per-process chroot and container rootfs seeding active; tracing ready, idling` banner |

All four positive M17 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=15 capacity=16 arena=392352/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=5 slots=8`,
`container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0
rootfs=0/0`,
`sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns
nice0_weight=1024`,
`ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0`,
`ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel`,
`ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0`,
`syscall: ABI=1..65 count=65`, `block: devices=4`,
`swap: device=ata slots=4095`,
`m8: pci devices=15 ecam=1 blk=1af4:1001 net=1af4:1000 input=1af4:1052`,
`iommu: DMA translation=1 identity_domain=1 ir=1 irtes=0 faults=0`,
`m10: hotplug port 00:07.0 secondary=2 slot_cap=0x7b control=0x3f9 status=0x50`,
`m10: aer device 00:07.0 cap=0x100 severity=0x462030`,
`m10: aer device 00:08.0 cap=0x100 severity=0x462030`,
`driver: registered=4 bound=4`,
`display: vga0 1280x800 pitch=5120 bpp=32 bar=0 phys=0xfd000000`,
`e1000: eth1 ...`, `e1000: eth2 ...`,
`net: stack ready interfaces=4 routes=2 default=eth0`, the three `init:`
lines, `user: pid=1 ... exited status=0`, the `m6test`/`m7test`/`m11test`/
`m13test`/`m14test`/`m15test`/`m16test` lines,
`user: pid=18 ... exited status=0`, and 186 passing tests. The M17 section
prints `m17: syscall ABI extended to 65 calls`,
`m17: private rootfs verified`, `m17: rooted path operations verified`,
`m17: chroot inheritance verified`,
`m17: ring-3 filesystem-view workload pid=18 exit=0 chroots=9 rootfs=3
denials=6`, and the six results listed under
[M17 test cases](test-cases.md#m17-test-cases). All four configurations report the same
`186 passed, 0 failed` summary and `[TEST] exit: PASS`.

## M18 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| VT-x/EPT detection | **PASS** | `vmx.detect`; CPUID VMX bit, locked FEATURE_CONTROL, VMXON-outside-SMX, nonzero VMCS revision, 4-level EPT and write-back capabilities, unrestricted guest, HLT exiting, `vmx_available()` consistency with the full supported predicate (including EFER load controls), and disabled default state; the fixed-mask values are recorded in the capability line and applied by enable/guest entry; TCG reports unsupported and leaves VMX disabled |
| VMX enable/disable lifecycle | **PASS** | `vmx.enable`; `-ENODEV` with CR4 unchanged on unsupported hardware; on KVM, CR4.VMXE set, VMXON succeeds with a 4 KiB region, enable is idempotent, VMXON/VMXOFF counters advance, VMXOFF releases the region, and CR4 is restored |
| 64-bit HLT guest | **PASS** | `vmx.guest_hlt`; VMLAUNCH enters a long-mode guest, HLT exits with reason 12, no instruction error, marker `0x4d31384d`, version 1, and launch/exit/HLT counters advance on KVM; TCG returns `-ENODEV` |
| EPT isolation | **PASS** | `vmx.guest_ept`; guest linear `0x100000` maps to GPA `0x100000`, the EPT leaves it unmapped, the exit reports reason 48, qualification bit 0 set, bit 2 clear, GPA `0x100000`, marker version 2, and the EPT counter advances |
| VMCALL guest | **PASS** | `vmx.guest_vmcall`; the guest executes VMCALL, exits with reason 18, no instruction error, marker version 3, and the VMCALL counter advances |
| Error paths | **PASS** | `vmx.guest_errors`; unknown guest kind and NULL result return `-EINVAL`, leave `completed` false, and do not enable VMX; unsupported hardware returns `-ENODEV` |
| Host resource reclamation | **PASS** | `vmx.guest_reclaim`; PMM free and allocated frame counts are unchanged across a successful guest run, all tracked VMCS/EPT/guest frames are released, and VMX is disabled afterward |
| Full matrix | **PASS** | 193/193 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build; TCG exercises the unsupported path and both KVM runs execute all three guests |
| Deliberate panic after all tests | **PASS** | [`m18-panic-bios-tcg.log`](../evidence/stage1/m18-panic-bios-tcg.log); 193 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m18-release-boot1.log`](../evidence/stage1/m18-release-boot1.log) and [`m18-release-boot2.log`](../evidence/stage1/m18-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, empty container pool |
| Framebuffer output | **PASS** | [`m18-framebuffer.png`](../evidence/stage1/m18-framebuffer.png); 1280×800 release capture shows the capability line and `VMX/EPT virtualization initialized; tracing ready, idling` banner |

All four positive M18 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=15 capacity=16 arena=392352/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=5 slots=8`,
`container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0
rootfs=0/0`,
`sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns
nice0_weight=1024`,
`ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0`,
`ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel`,
`ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0`,
`syscall: ABI=1..65 count=65`, `block: devices=4`,
`swap: device=ata slots=4095`,
`m8: pci devices=15 ecam=1 blk=1af4:1001 net=1af4:1000 input=1af4:1052`,
`iommu: DMA translation=1 identity_domain=1 ir=1 irtes=0 faults=0`,
`m10: hotplug port 00:07.0 secondary=2 slot_cap=0x7b control=0x3f9 status=0x50`,
`m10: aer device 00:07.0 cap=0x100 severity=0x462030`,
`m10: aer device 00:08.0 cap=0x100 severity=0x462030`,
`driver: registered=4 bound=4`,
`display: vga0 1280x800 pitch=5120 bpp=32 bar=0 phys=0xfd000000`,
`e1000: eth1 ...`, `e1000: eth2 ...`,
`net: stack ready interfaces=4 routes=2 default=eth0`, the three `init:`
lines, `user: pid=1 ... exited status=0`, the `m6test`/`m7test`/`m11test`/
`m13test`/`m14test`/`m15test`/`m16test`/`m17test` lines,
`user: pid=18 ... exited status=0`, the capability line, and 193 passing tests.
Both KVM logs report `vmx: supported revision=0x11e57ed0 ept=1 unrestricted=1
hlt=1 efer=1/1 vmcs=4096` and `vmx: cr0 fixed=0x80000021/0xffffffff cr4
fixed=0x2000/0x372fff`; both TCG logs report `vmx: unsupported cpuid=0 locked=0
vmxon=0 ept=0/4=0/wb=0 unrestricted=0 hlt=0 efer=0/0`. The M18 section adds the
seven results listed under [M18 test cases](test-cases.md#m18-test-cases). All four
configurations report the same `193 passed, 0 failed` summary and
`[TEST] exit: PASS`.

## M19 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| Live-patch registration and safety validation | **PASS** | `livepatch.register`; NULL/empty names, non-text target/replacement, duplicate targets, out-of-range ids, and NULL info are rejected; two sites register with the captured five-byte NOP sled and duplicate registration returns `-EEXIST` |
| Atomic apply, rollback, and instruction redirect | **PASS** | `livepatch.activate`; `target_a(41)` changes 42 → 141 after apply, the replacement counter advances, the installed byte is `E9`, the text mapping stays RX, a second apply is `-EBUSY`, rollback restores the sled and the original result, and both audit records appear |
| AP quiescence across patch writes | **PASS** | `livepatch.quiesce`; one apply plus one rollback produce exactly two quiesce calls and `2*(online-1)` quiesced CPUs on four CPUs, or zero peers when only the BSP is online |
| Patch-site corruption rejection | **PASS** | `livepatch.safety`; a corrupted original sled makes apply return `-EIO` with no site applied, and a corrupted installed JMP makes rollback return `-EIO` while leaving the site applied until the byte is restored |
| Audit ring ordering and overwrite accounting | **PASS** | `audit.ring`; capacity+8 records produce monotonic sequences, exact overwrite counters, rejection of overwritten and future sequences, retention of the newest 32 records, exact marker payloads, and NULL/zero read rejection |
| Monotonic lockdown transitions | **PASS** | `lockdown.transitions`; NONE → INTEGRITY closes the module gate while the patch gate stays open, a same-level set is a silent no-op, downgrade is `-EPERM` with a denial record, and an out-of-range level is `-EINVAL` |
| Module-load denial at INTEGRITY | **PASS** | `lockdown.module_gate`; `kmod_load_boot` and `kmod_load` return `-EPERM` with the exact diagnostic, do not change load/active statistics, and emit `MODULE_DENIED` records |
| Live-patch denial at CONFIDENTIALITY | **PASS** | `lockdown.livepatch_gate`; apply returns `-EPERM`, emits one `LIVEPATCH_DENIED` record, leaves the site unapplied, keeps module loading denied, and rejects downgrades/out-of-range levels without changing the level |
| Image W^X/NX, guard pages, and CR0/SMEP/SMAP | **PASS** | `hardening.image_policy`; every image page has the expected permissions, all 38 known guard pages are unmapped, CR0.WP and NX/SMEP/SMAP are enabled, a text write raises a present/write/supervisor page fault, and a rodata execute raises a present/instruction fault |
| Full matrix | **PASS** | 202/202 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m19-panic-bios-tcg.log`](../evidence/stage1/m19-panic-bios-tcg.log); 202 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m19-release-boot1.log`](../evidence/stage1/m19-release-boot1.log) and [`m19-release-boot2.log`](../evidence/stage1/m19-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, lockdown `NONE`, zero patch sites |
| Framebuffer output | **PASS** | [`m19-framebuffer.png`](../evidence/stage1/m19-framebuffer.png); 1280×800 release capture shows the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `audit/lockdown policy active; live patching ready; tracing ready, idling` |

All four positive M19 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=15 capacity=16 arena=392352/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=5 slots=8`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0`,
`livepatch: sites=0 applied=0 capacity=4
text=0xffffffff80001000-0xffffffff8007af5a`,
`container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0
rootfs=0/0`, `syscall: ABI=1..65 count=65`,
`sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns
nice0_weight=1024`, `ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0`,
`ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel`,
`ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0`,
`block: devices=4`, `swap: device=ata slots=4095`, the M8–M11 device and
network lines listed in the retained sections, `driver: registered=4 bound=4`,
`display: vga0 1280x800 pitch=5120 bpp=32 bar=0 phys=0xfd000000`,
`net: stack ready interfaces=4 routes=2 default=eth0`, the `init:` and
`user: pid=1 ... exited status=0` lines, the `m6test`–`m17test` ring-3 lines,
`user: pid=18 ... exited status=0`, the M19 startup lines above, and the nine
results listed under [M19 test cases](test-cases.md#m19-test-cases). All four
configurations report the same `202 passed, 0 failed` summary and
`[TEST] exit: PASS`. The UEFI logs prefix the banner with ANSI positioning
escapes from Limine/OVMF, but the build marker and summary are present.

## M20 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| Audit snapshot ABI | **PASS** | `audit.snapshot`; capacity is 32 in both the UAPI and kernel constants, the snapshot's capacity/latest/overwrites/oldest agree with the ring, the oldest window is recomputed after emission, and the retained window never exceeds the capacity |
| Audit record reads | **PASS** | `audit.read`; sequence 0, a future sequence, and NULL output are rejected; an emitted marker record returns every field exactly; overwritten sequences are rejected after a wrap; every retained sequence reads back in order with the exact window length |
| Lockdown API, privilege gate, and audit | **PASS** | `lockdown.api`; get matches the kernel level, an equal set succeeds without a transition, a downgrade returns `-EPERM` with a `LOCKDOWN_DENIED` record, invalid levels return `-EINVAL`, kernel-address info/read copies return `-EFAULT`, and the counters move exactly |
| M20 syscall table and seccomp boundary | **PASS** | `syscall.m20_table`; numbers 66–69 and both maxima are pinned, the table has 69 contiguous calls with the exact names, call 70 is invalid and `-ENOSYS`, and an all-ones two-word filter now denies calls 66 and 68 |
| Ring-3 audit/lockdown workload | **PASS** | `user.m20_program`; module 15 `/boot/m20test.elf` runs as pid 21 and exits 0, exercises snapshot/read/get/set/downgrade/invalid-level and a new-user-namespace privilege probe, and advances the audit/lockdown counters (`infos=8 reads=46 denials=1`) |
| Full matrix | **PASS** | 207/207 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m20-panic-bios-tcg.log`](../evidence/stage1/m20-panic-bios-tcg.log); 207 PASS lines, no FAIL, real `#PF` at `cr2=0xffffffffc0000000`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m20-release-boot1.log`](../evidence/stage1/m20-release-boot1.log) and [`m20-release-boot2.log`](../evidence/stage1/m20-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, lockdown `NONE`, zero patch sites |
| Framebuffer output | **PASS** | [`m20-framebuffer.png`](../evidence/stage1/m20-framebuffer.png); 1280×800 release capture shows the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `user-visible audit/lockdown ABI active; live patching ready; tracing ready, idling` |

All four positive M20 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=16 capacity=16 arena=423584/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=5 slots=8`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0`,
`livepatch: sites=0 applied=0 capacity=4
text=0xffffffff80001000-0xffffffff8007c88a`,
`container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0
rootfs=0/0`, `syscall: ABI=1..69 count=69`,
`sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns
nice0_weight=1024`, `ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0`,
`ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel`,
`ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0`,
`block: devices=4`, `swap: device=ata slots=4095`, the M8–M11 device and
network lines listed in the retained sections, `driver: registered=4 bound=4`,
`display: vga0 1280x800 pitch=5120 bpp=32 bar=0 phys=0xfd000000`,
`net: stack ready interfaces=4 routes=2 default=eth0`, the `init:` and
`user: pid=1 ... exited status=0` lines, the `m6test`–`m17test` ring-3 lines,
`user: pid=18 ... exited status=0`, the M19 startup lines above, the M20
startup lines, and the fourteen results listed under
[M19 test cases](test-cases.md#m19-test-cases) and [M20 test cases](test-cases.md#m20-test-cases). All
four configurations report the same `207 passed, 0 failed` summary and
`[TEST] exit: PASS`. The UEFI logs prefix the banner with ANSI positioning
escapes from Limine/OVMF, but the build marker and summary are present.

## M21 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| Boot lockdown parsing and application | **PASS** | `lockdown.boot_policy`; NULL arguments are rejected; `m4`, integrity/confidentiality/none, and numeric forms parse; unknown/empty/bare/hostile tokens return `-EINVAL` without side effects; multiple tokens take the maximum; application emits `LOCKDOWN_BOOT`; a downgrade is denied with `LOCKDOWN_DENIED` |
| Persistent audit log | **PASS** | `audit.persist`; the first sync appends exactly the retained window with exact dropped/sync/boot/error/last counters; the header, record count, and `40 + records*48` size are exact; the final on-disk entry equals the newest ring record; a second sync is idempotent; a broken path returns `-ENOENT` and advances errors without losing the retry point; the pending marker is appended once; KFS remount re-reads the header and final entry |
| M21 syscall table, sync, and seccomp | **PASS** | `syscall.m21_table`; calls 70 and both M21 maxima are pinned; the table is contiguous and `audit_sync` resolves exactly; call 71 is invalid/nameless/`-ENOSYS`; kernel-context sync writes the header and record count; an all-ones two-word filter denies `AUDIT_SYNC` |
| Ring-3 audit-sync privilege probe | **PASS** | `user.m21_program`; module 15 `/boot/m20test.elf` resolves to `/m21test`, runs as pid 23, exits 0; the new-user-namespace child requires `-EPERM`; audit sync/denial counters advance (`syncs=3 denials=6`) |
| Full matrix | **PASS** | 211/211 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m21-panic-bios-tcg.log`](../evidence/stage1/m21-panic-bios-tcg.log); 211 PASS lines, no FAIL, real `#PF` at `cr2=0xffffffffc0000000`, resolved trace, exit 35 |
| Persistent release boot and audit file | **PASS** | [`m21-release-boot1.log`](../evidence/stage1/m21-release-boot1.log) and [`m21-release-boot2.log`](../evidence/stage1/m21-release-boot2.log); same virtio-blk image reports counter 1/2 and audit boot 1/2, fsck clean, sample module loaded, lockdown `NONE`, zero patch sites; [`m21-audit-image.txt`](../evidence/stage1/m21-audit-image.txt) parses the 328-byte log with six entries across both boot ids |
| Boot lockdown gate | **PASS** | [`m21-lockdown.log`](../evidence/stage1/m21-lockdown.log); generated `cmdline: m4 lockdown=integrity`, `lockdown: level=integrity transitions=1 denials=0 boot=integrity`, module-load denial, no `kmod: loaded "m12sample"`, five persisted records; [`m21-limine-lockdown.conf`](../evidence/stage1/m21-limine-lockdown.conf) and the 280-byte image dump in [`m21-audit-image.txt`](../evidence/stage1/m21-audit-image.txt) |
| Framebuffer output | **PASS** | [`m21-framebuffer.png`](../evidence/stage1/m21-framebuffer.png); 1280×800 release capture shows the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `boot lockdown parameters and persistent audit log active; live patching ready; tracing ready, idling` |

All four positive M21 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=16 capacity=16 arena=423888/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=5 slots=8`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`livepatch: sites=0 applied=0 capacity=4
text=0xffffffff80001000-0xffffffff8007f62a`,
`container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0
rootfs=0/0`, `syscall: ABI=1..70 count=70`,
`sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns
nice0_weight=1024`, `ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0`,
`ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel`,
`ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0`,
`block: devices=4`, `swap: device=ata slots=4095`, the M8–M11 device and
network lines listed in the retained sections, `driver: registered=4 bound=4`,
`display: vga0 1280x800 pitch=5120 bpp=32 bar=0 phys=0xfd000000`,
`net: stack ready interfaces=4 routes=2 default=eth0`, the `init:` and
`user: pid=1 ... exited status=0` lines, the `m6test`–`m17test` ring-3 lines,
`user: pid=18 ... exited status=0`, the M19/M20 startup lines above, the M21
diagnostics, and the four results listed under
[M21 test cases](test-cases.md#m21-test-cases). All four configurations report the same
`211 passed, 0 failed` summary and `[TEST] exit: PASS`. The UEFI logs prefix
the banner with ANSI positioning escapes from Limine/OVMF, but the build marker
and summary are present.

The M20 gate remains recorded at 207/207; its evidence is unchanged.

## M22 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| Audit-log rotation and retention | **PASS** | `audit.rotation`; the 16,384-byte threshold rotates before the append, `.1`–`.3` retain the prior files, the active file continues the sequence chain with the same boot id, four rotations retire the captured `.3` records exactly once, no `.4` is created, and `retained + retired == records`; an overlong path returns `-ENAMETOOLONG` |
| Streaming reader over retained files | **PASS** | `audit.stream`; the zero-based index walks `.3`→`.2`→`.1`→active oldest-first, returns 1/0 at the retained end, finds a record evicted from the 32-entry ring, survives a rotation, returns `-EIO` on a truncated generation, and resumes after the bad file is removed |
| M22 syscall table, stream copy, and seccomp | **PASS** | `syscall.m22_table`; call 71 and both M22 maxima are pinned, call 72 is invalid/nameless/`-ENOSYS`, `audit_stream` resolves exactly, a NULL output is `-EFAULT` with the counter advanced, the streamed on-disk entry matches its fields, and an all-ones two-word filter denies `AUDIT_STREAM` |
| Ring-3 audit-stream privilege probe | **PASS** | `user.m22_program`; module 15 `/boot/m20test.elf` resolves to `/m22test`, runs as pid 25, exits 0; the new-user-namespace child requires `-EPERM`; audit-stream and denial counters advance (`streams=13 denials=12`) |
| Full matrix | **PASS** | 215/215 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m22-panic-bios-tcg.log`](../evidence/stage1/m22-panic-bios-tcg.log); 215 PASS lines, no FAIL, real `#PF` at `cr2=0xffffffffc0000000`, resolved trace, exit 35 |
| Persistent release boot and audit file | **PASS** | [`m22-release-boot1.log`](../evidence/stage1/m22-release-boot1.log) and [`m22-release-boot2.log`](../evidence/stage1/m22-release-boot2.log); same virtio-blk image reports counter 1/2 and audit boot 1/2, fsck clean, sample module loaded, lockdown `NONE`, zero patch sites, `rotations=0 retired=0`; [`m22-audit-image.txt`](../evidence/stage1/m22-audit-image.txt) parses the 328-byte log with six entries across both boot ids |
| Boot lockdown gate | **PASS** | [`m22-lockdown.log`](../evidence/stage1/m22-lockdown.log); generated `cmdline: m4 lockdown=integrity`, `lockdown: level=integrity transitions=1 denials=0 boot=integrity`, module-load denial, no `kmod: loaded "m12sample"`, five persisted records; the generated config is [`m22-limine-lockdown.conf`](../evidence/stage1/m22-limine-lockdown.conf) (1,157 bytes) and the 280-byte image dump is in [`m22-audit-image.txt`](../evidence/stage1/m22-audit-image.txt) |
| Framebuffer output | **PASS** | [`m22-framebuffer.png`](../evidence/stage1/m22-framebuffer.png); 1280×800 release capture shows the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `boot lockdown parameters and persistent audit log active; log rotation and streaming active; live patching ready; tracing ready, idling` |

All four positive M22 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=16 capacity=16 arena=426736/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=5 slots=8`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`livepatch: sites=0 applied=0 capacity=4
text=0xffffffff80001000-0xffffffff80082bca`,
`container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0
rootfs=0/0`, `syscall: ABI=1..71 count=71`,
`sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns
nice0_weight=1024`, `ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0`,
`ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel`,
`ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0`,
`block: devices=4`, `swap: device=ata slots=4095`, the M8–M11 device and
network lines listed in the retained sections, `driver: registered=4 bound=4`,
`display: vga0 1280x800 pitch=5120 bpp=32 bar=0 phys=0xfd000000`,
`net: stack ready interfaces=4 routes=2 default=eth0`, the `init:` and
`user: pid=1 ... exited status=0` lines, the `m6test`–`m17test` ring-3 lines,
`user: pid=18 ... exited status=0`, the M19–M21 startup lines above, the M22
diagnostics, and the four results listed under
[M22 test cases](test-cases.md#m22-test-cases). All four configurations report the same
`215 passed, 0 failed` summary and `[TEST] exit: PASS`. The UEFI logs prefix
the banner with ANSI positioning escapes from Limine/OVMF, but the build marker
and summary are present.

The M21 gate remains recorded at 211/211; its evidence is unchanged.

## M23 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| Global stack-canary installation | **PASS** | `stack.canary`; the guard is ready, nonzero, low-byte zero, and equal to `__stack_chk_guard`; the check accepts the live value and rejects `value ^ 1`; the source is exactly `rdrand` or `tsc`; a second init is a no-op; the safe 32-byte probe returns `0xb4` with the guard and failure count unchanged (`source=rdrand probe=ok`) |
| Compiler instrumentation of a canary-protected function | **PASS** | `stack.instrumentation`; the probe and `__stack_chk_fail` addresses are nonzero and distinct, and a direct `call rel32` to `__stack_chk_fail` is found in the probe's machine code; the probe result, guard, and failure count remain consistent (`probe=0xffffffff8006f620 fail=0xffffffff8003d8d0`) |
| Fail-closed corruption path | **PASS** | [`m23-canary-bios-tcg.log`](../evidence/stage1/m23-canary-bios-tcg.log); the deliberate 40-byte overflow into a 32-byte array trips the compiler check, prints `detail: stack canary corrupted (return=0xffffffff8003d8d9 failures=1)`, resolves `stack_protector_fail` → `__stack_chk_fail` → `m23_canary_overflow_probe.constprop.0`, and exits 35 after all 217 tests pass |
| Module canary symbol resolution | **PASS** | `kmod: loader ABI=1 export_version=1 exports=7 slots=8` in every matrix log and in release/lockdown; `__stack_chk_guard` and `__stack_chk_fail` are exported at version 1; the five sampled module ELFs are unchanged and contain no canary relocation, so this establishes resolvability, not a module overflow |
| Full matrix | **PASS** | 217/217 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate page-fault panic after all tests | **PASS** | [`m23-panic-bios-tcg.log`](../evidence/stage1/m23-panic-bios-tcg.log); 217 PASS lines, no FAIL, real `#PF` at `cr2=0xffffffffc0000000`, resolved trace, exit 35 |
| Persistent release boot and audit file | **PASS** | [`m23-release-boot1.log`](../evidence/stage1/m23-release-boot1.log) and [`m23-release-boot2.log`](../evidence/stage1/m23-release-boot2.log); same virtio-blk image reports counter 1/2 and audit boot 1/2, fsck clean, sample module loaded, lockdown `NONE`, zero patch sites, `stack: canary armed source=rdrand low-byte=zero failures=0`; [`m23-audit-image.txt`](../evidence/stage1/m23-audit-image.txt) parses the 328-byte log with six entries across both boot ids |
| Boot lockdown gate | **PASS** | [`m23-lockdown.log`](../evidence/stage1/m23-lockdown.log); generated `cmdline: m4 lockdown=integrity`, `lockdown: level=integrity transitions=1 denials=0 boot=integrity`, module-load denial, no `kmod: loaded "m12sample"`, five persisted records, stack canary armed; [`m23-limine-lockdown.conf`](../evidence/stage1/m23-limine-lockdown.conf) (1,143 bytes) and the 280-byte image dump in [`m23-audit-image.txt`](../evidence/stage1/m23-audit-image.txt) |
| Framebuffer output | **PASS** | [`m23-framebuffer.png`](../evidence/stage1/m23-framebuffer.png); 1280×800 release capture shows the stack-canary startup line, the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `log rotation and streaming active; compiler stack canaries active; live patching ready; tracing ready, idling` |

All four positive M23 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=16 capacity=16 arena=426736/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`livepatch: sites=0 applied=0 capacity=4
text=0xffffffff80001000-0xffffffff8008753a`,
`container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0
rootfs=0/0`, `syscall: ABI=1..71 count=71`,
`sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns
nice0_weight=1024`, `ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0`,
`ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel`,
`ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0`,
`block: devices=4`, `swap: device=ata slots=4095`, the M8–M11 device and
network lines listed in the retained sections, `driver: registered=4 bound=4`,
`display: vga0 1280x800 pitch=5120 bpp=32 bar=0 phys=0xfd000000`,
`net: stack ready interfaces=4 routes=2 default=eth0`, the `init:` and
`user: pid=1 ... exited status=0` lines, the `m6test`–`m17test` ring-3 lines,
`user: pid=18 ... exited status=0`, the M19–M22 startup lines above, the M23
diagnostics, and the two results listed under
[M23 test cases](test-cases.md#m23-test-cases). All four configurations report the same
`217 passed, 0 failed` summary and `[TEST] exit: PASS`. The UEFI logs prefix
the banner with ANSI positioning escapes from Limine/OVMF, but the build marker
and summary are present.

The M22 gate remains recorded at 215/215; its evidence is unchanged.

## M24 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| TLS guard compilation and binding | **PASS** | `stack.percpu`; kernel and module objects use `-mstack-protector-guard=tls -mstack-protector-guard-reg=fs`; the startup lines report `stack: canary armed source=rdrand low-byte=zero failures=0` and `stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`; every present CPU guard is nonzero and low-byte zero |
| Per-CPU guard and FS base | **PASS** | `stack.percpu`; each CPU's guard is present, its FS base is `&state->stack_guard - 0x28`, and it is online; a cross-CPU callback reads `MSR_IA32_FS_BASE` and `%fs:0x28`, requires agreement, and publishes a release-store sample; the BSP guard equals `__stack_chk_guard` and the current guard equals `sched_current_canary()` (`cpus=4 bsp=0 legacy-guard=matches`) |
| Per-task distinct canaries and scheduler binding | **PASS** | `stack.task`; two pinned workers each require `%fs:0x28`, the scheduler canary, and their FS base to agree; the guards are nonzero, low-byte zero, and distinct (`distinct=1 bound=1 active=0x51be4ac25f1d3000`) |
| Module instrumentation and ownership | **PASS** | `stack.module`; module text contains `mov %fs:0x28` and `sub %fs:0x28`; `kmod_stack_probe()` returns the expected two-round value; `kmod_stack_guard()` equals the current guard; `kmod_name_for_address(text_start)` and `(text_end)` both resolve to `m12sample`; the next page has no owner (`module=m12sample match=1 fs-instrumented=1`) |
| Module canary corruption path | **PASS** | [`m24-canary-module-bios-tcg.log`](../evidence/stage1/m24-canary-module-bios-tcg.log); the deliberate `kmod_canary_overflow()` trips the module epilogue, prints `detail: stack canary corrupted (return=0xffffffffa0001252 module=m12sample failures=1)`, and exits 35 after all 222 tests pass |
| Kernel canary corruption path | **PASS** | [`m24-canary-bios-tcg.log`](../evidence/stage1/m24-canary-bios-tcg.log); the deliberate 40-byte overflow into a 32-byte array trips the TLS check, prints `detail: stack canary corrupted (return=0xffffffff80070284 failures=1)`, and the assembly tail jump resolves the real instrumented caller; exits 35 after all 222 tests pass |
| ABI and userland canary | **PASS** | `syscall.m24_table` and `user.m24_program`; the ABI is pinned at 71 calls; the user guard VA is `0x600000`, the guard VMA is read-only, the page contains the process canary, and the deliberate overflow child exits `0x5a`; the program runs as pid 30 and exits 0 (`forks=2 exits=3`) |
| Full matrix | **PASS** | 222/222 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate page-fault panic after all tests | **PASS** | [`m24-panic-bios-tcg.log`](../evidence/stage1/m24-panic-bios-tcg.log); 222 PASS lines, no FAIL, real `#PF` at `cr2=0xffffffffc0000000`, resolved trace, exit 35 |
| Persistent release boot and audit file | **PASS** | [`m24-release-boot1.log`](../evidence/stage1/m24-release-boot1.log) and [`m24-release-boot2.log`](../evidence/stage1/m24-release-boot2.log); same virtio-blk image reports counter 1/2 and audit boot 1/2, fsck clean, sample module loaded with 25 relocations and ten exports, lockdown `NONE`, zero patch sites, both TLS stack lines; [`m24-audit-image.txt`](../evidence/stage1/m24-audit-image.txt) parses the 328-byte log with six entries across both boot ids |
| Boot lockdown gate | **PASS** | [`m24-lockdown.log`](../evidence/stage1/m24-lockdown.log); generated `cmdline: m4 lockdown=integrity`, `lockdown: level=integrity transitions=1 denials=0 boot=integrity`, module-load denial, no `kmod: loaded "m12sample"`, five persisted records, both TLS stack lines; [`m24-limine-lockdown.conf`](../evidence/stage1/m24-limine-lockdown.conf) (1,143 bytes) and the 280-byte image dump in [`m24-audit-image.txt`](../evidence/stage1/m24-audit-image.txt) |
| Framebuffer output | **PASS** | [`m24-framebuffer.png`](../evidence/stage1/m24-framebuffer.png); 1280×800 release capture shows the TLS guard startup line, the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `TLS stack canaries with per-CPU/per-thread guards and userland instrumentation active; live patching ready; tracing ready, idling` |

All four positive M24 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=16 capacity=16 arena=444464/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`,
`livepatch: sites=0 applied=0 capacity=4
text=0xffffffff80001000-0xffffffff8008977a`,
`container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0
rootfs=0/0`, `syscall: ABI=1..71 count=71`,
`sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns
nice0_weight=1024`, `ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0`,
`ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel`,
`ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0`,
`block: devices=4`, `swap: device=ata slots=4095`, the M8–M11 device and
network lines listed in the retained sections, `driver: registered=4 bound=4`,
`display: vga0 1280x800 pitch=5120 bpp=32 bar=0 phys=0xfd000000`,
`net: stack ready interfaces=4 routes=2 default=eth0`, the `init:` and
`user: pid=1 ... exited status=0` lines, the `m6test`–`m17test` ring-3 lines,
`user: pid=18 ... exited status=0`, the M19–M23 startup lines above, the M24
diagnostics, and the five results listed under
[M24 test cases](test-cases.md#m24-test-cases). All four configurations report the same
`222 passed, 0 failed` summary and `[TEST] exit: PASS`. The UEFI logs prefix
the banner with ANSI positioning escapes from Limine/OVMF, but the build marker
and summary are present.

Expected M24 diagnostics:

```text
[INFO] kernel: M24 build m24-dev (2026-11-09T07:37:13Z)
[INFO] stack: canary armed source=rdrand low-byte=zero failures=0
[INFO] symbols: 2212 runtime symbols
[INFO] module: copied=16 capacity=16 arena=444464/2097152 bytes
[INFO] kmod: loader ABI=1 export_version=1 exports=7 slots=8
[INFO] syscall: ABI=1..71 count=71 entry=0xffffffff80089570
[INFO] stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=25 exports=10
[INFO] selftest: starting M24 per-CPU/per-task/user stack-canary tests
[TEST] stack.percpu ... PASS
[INFO] m24: per-CPU stack guards verified cpus=4 bsp=0 legacy-guard=matches
[TEST] stack.task ... PASS
[INFO] m24: per-task stack canaries verified distinct=1 bound=1 active=0x51be4ac25f1d3000
[TEST] stack.module ... PASS
[INFO] m24: module stack guard verified module=m12sample match=1 fs-instrumented=1
[TEST] syscall.m24_table ... PASS
[INFO] m24: syscall table unchanged count=71 abi=71
[TEST] user.m24_program ... PASS
[INFO] m24: ring-3 stack canary probe pid=30 exit=0 guard=seeded forks=2 exits=3
[TEST] summary: 222 passed, 0 failed
```

Each normal log contains 223 `[TEST] ... PASS` lines (222 tests plus
`[TEST] exit: PASS`) and no FAIL lines.

The M23 gate remains recorded at 217/217; its evidence is unchanged.

## M25 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| SHA-256 implementation | **PASS** | `crypto.sha256`; empty, `"abc"`, 56-byte NIST long message, one million `a` bytes, and three one-byte streaming updates all match their standard digests (`empty=1 abc=1 long=1 million-a=1 streaming=1`) |
| RSA-2048 PKCS#1 v1.5 verification | **PASS** | `crypto.rsa`; the embedded 256-byte modulus hashes to `f79e1d4f…aa81f5`, key id 1 is pinned, a fixed known-answer signature verifies, and a mutated digest, mutated signature byte, all-zero signature, and modulus-as-signature are all rejected (`key=1`) |
| Trailer format and all boot modules | **PASS** | `module.signature`; the 320-byte trailer is present at the end of `m12sample` and absent when removed; all five M12 modules verify with key id 1 and a recomputed payload digest; trailer digest/signature/version/algorithm/key-id/reserved/size/magic mutations and truncation produce the expected denial (`modules=5 key=1 trailer=320`) |
| Mandatory normal-loader enforcement | **PASS** | `module.enforce`; valid images load through the signature-enforcing self-test entries, while unsigned, payload-tampered, malformed-header, and bad-signature images are denied with the exact diagnostics, the loaded count is unchanged, `signatures_verified` rises by 2, `signature_failures` rises by 4, and matching `AUDIT_TYPE_MODULE_SIGNATURE` records exist (`verified=15 rejected=4`) |
| Unsigned release gate | **PASS** | [`m25-gate-unsigned.log`](../evidence/stage1/m25-gate-unsigned.log); an otherwise unchanged release ISO with `/boot/m12sample.elf` stripped reports `sample module load failed: module is not signed`, has no `kmod: loaded`, and reaches the normal idle banner |
| Tampered release gate | **PASS** | [`m25-gate-tampered.log`](../evidence/stage1/m25-gate-tampered.log); an otherwise unchanged release ISO with one `.kmod_info` description byte changed reports `sample module load failed: module signature digest mismatch`, has no `kmod: loaded`, and reaches the normal idle banner |
| Release verified load | **PASS** | [`m25-release-boot1.log`](../evidence/stage1/m25-release-boot1.log) and [`m25-release-boot2.log`](../evidence/stage1/m25-release-boot2.log); both boots report `kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1` and `signatures_verified=1 signature_failures=0` while loading `m12sample` |
| Lockdown ordering | **PASS** | [`m25-lockdown.log`](../evidence/stage1/m25-lockdown.log); at generated `cmdline: m4 lockdown=integrity`, `lockdown: level=integrity ... boot=integrity` applies and the denial is `lockdown denies module loading` before signature verification, with no module load and five persisted records |
| Full matrix | **PASS** | 227/227 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m25-panic-bios-tcg.log`](../evidence/stage1/m25-panic-bios-tcg.log), [`m25-canary-bios-tcg.log`](../evidence/stage1/m25-canary-bios-tcg.log), and [`m25-canary-module-bios-tcg.log`](../evidence/stage1/m25-canary-module-bios-tcg.log); each runs 227 PASS lines with no FAIL and exits 35 through its expected panic path |
| Framebuffer output | **PASS** | [`m25-framebuffer.png`](../evidence/stage1/m25-framebuffer.png); 1280×800 release capture shows the signature policy line, `kmod: loaded "m12sample"`, `signatures_verified=1`, the KFS/audit startup, and `RSA-2048/SHA-256 module signatures enforced; live patching ready; tracing ready, idling` |

All four positive M25 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=16 capacity=16 arena=446064/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8`,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`,
`syscall: ABI=1..71 count=71`, the retained EEVDF/namespace/IPC/container/VMX/
audit/livepatch/device/network startup lines, the ring-3 init and
`m6test`–`m20test` lines, and the five results listed under
[M25 test cases](test-cases.md#m25-test-cases). All four configurations report the same
`227 passed, 0 failed` summary and `[TEST] exit: PASS`.

Expected M25 diagnostics:

```text
[INFO] kernel: M25 build m25-dev (2026-11-09T17:00:28Z)
[INFO] stack: canary armed source=rdrand low-byte=zero failures=0
[INFO] symbols: 2248 runtime symbols
[INFO] module: copied=16 capacity=16 arena=446064/2097152 bytes
[INFO] kmod: loader ABI=1 export_version=1 exports=7 slots=8
[INFO] kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1
[INFO] syscall: ABI=1..71 count=71 entry=0xffffffff8008c520
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=25 exports=10
[INFO] selftest: starting M25 module-signature tests
[TEST] crypto.sha256 ... PASS
[INFO] m25: SHA-256 vectors verified empty=1 abc=1 long=1 million-a=1 streaming=1
[TEST] crypto.rsa ... PASS
[INFO] m25: RSA-2048 PKCS#1 v1.5 SHA-256 known-answer verified key=1
[TEST] module.signature ... PASS
[INFO] m25: signature trailer verified modules=5 key=1 trailer=320
[TEST] module.enforce ... PASS
[INFO] m25: signature enforcement verified unsigned=denied tampered=denied malformed=denied verified=15 rejected=4
[TEST] syscall.m25_table ... PASS
[INFO] m25: syscall table unchanged count=71 abi=71 signatures=mandatory
[TEST] summary: 227 passed, 0 failed
```

Each normal log contains 228 `[TEST] ... PASS` lines (227 tests plus
`[TEST] exit: PASS`) and no FAIL lines. The copied-module arena grew from
444,464 to 446,064 bytes, exactly the five appended 320-byte trailers.

The M24 gate remains recorded at 222/222; its evidence is unchanged.

## M26 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| Static ET_DYN/PIE contract | **PASS** | `tools/check-kaslr.py build/m26-selftest/kernel.elf`; ET_DYN, EM_X86_64, entry `0x8dc70`, linked image `[0x0,0xadc010)`, `PT_DYNAMIC` at offset `0xca000`/vaddr `0xc9000`, 2,781 `R_X86_64_RELATIVE` entries, `DF_1_PIE=yes`, no `PT_INTERP` |
| Distinct randomized bases | **PASS** | `tools/check-kaslr-logs.py` over the four committed logs; `logs=4 distinct_virtual_bases=4`, link base 0, page-aligned top-2-GiB bases, and the exact module-arena formula in every log |
| Runtime base and relocation | **PASS** | `kaslr.base`, `kaslr.relocation`; the published runtime base equals `__kernel_start`, the 256 relocated ISR handlers lie in kernel text at or above the base, and every installed IDT offset equals its handler |
| Symbol rebasing | **PASS** | `kaslr.symbols`; 2,249 runtime symbols, exact `kmain` and `kmain + 3` lookups, and runtime addresses for `__kernel_start` and `_start` |
| Module arena | **PASS** | `kaslr.module_region`; the 512 MiB anchor is exact, the loaded span fits one 4 MiB slot, the distance to the kernel is below 2 GiB, module text is RX and data is RW/NX, and unload succeeds |
| Direct map | **PASS** | `kaslr.hhdm`; the per-boot HHDM offset is nonzero, 2 MiB aligned, below the image by at least 4 GiB, and mirrors the first 64 bytes of the kernel image |
| ABI unchanged | **PASS** | `syscall.m26_table`; `UAPI_SYSCALL_MAX == 71`, `UAPI_SYSCALL_M26_MAX == UAPI_SYSCALL_MAX`, and all 71 names resolve |
| Full matrix | **PASS** | 233/233 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m26-panic-bios-tcg.log`](../evidence/stage1/m26-panic-bios-tcg.log), [`m26-canary-bios-tcg.log`](../evidence/stage1/m26-canary-bios-tcg.log), and [`m26-canary-module-bios-tcg.log`](../evidence/stage1/m26-canary-module-bios-tcg.log); each runs 233 PASS lines with no FAIL and exits 35 through its expected panic path |
| Release persistence | **PASS** | [`m26-release-boot1.log`](../evidence/stage1/m26-release-boot1.log) and [`m26-release-boot2.log`](../evidence/stage1/m26-release-boot2.log); counters 1 and 2, audit boots 1 and 2, verified module loads, and different runtime bases `0xffffffffb3d86000` and `0xffffffff864d7000` |
| Lockdown ordering | **PASS** | [`m26-lockdown.log`](../evidence/stage1/m26-lockdown.log); at generated `cmdline: m4 lockdown=integrity`, the level applies and the denial is `lockdown denies module loading`, with no module load and five persisted records |
| Framebuffer output | **PASS** | [`m26-framebuffer.png`](../evidence/stage1/m26-framebuffer.png); 1280×800 release capture shows the M26 relocated-PIE banner, the signature policy line, the verified module load, KFS counter 1, and the idle banner |

All four positive M26 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=16 capacity=16 arena=446096/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0x...`,
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`,
`syscall: ABI=1..71 count=71`, the retained EEVDF/namespace/IPC/container/VMX/
audit/livepatch/device/network startup lines, the ring-3 init and
`m6test`–`m20test` lines, and the six results listed under
[M26 test cases](test-cases.md#m26-test-cases). All four configurations report the same
`233 passed, 0 failed` summary and `[TEST] exit: PASS`.

Expected M26 diagnostics:

```text
[INFO] kernel: M26 build m26-dev (2026-11-10T15:00:49Z)
[INFO] stack: canary armed source=rdrand low-byte=zero failures=0
[INFO] symbols: 2249 runtime symbols
[INFO] module: copied=16 capacity=16 arena=446096/2097152 bytes
[INFO] kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0xffffffffcef82000
[INFO] kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1
[INFO] boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffaef82000
[INFO] syscall: ABI=1..71 count=71 entry=0xffffffffaf010800
[INFO] kmod: loaded "m12sample" version=1.0 source=/boot/m12sample.elf pages=6 relocations=25 exports=10
[INFO] selftest: starting M26 KASLR tests
[TEST] kaslr.base ... PASS
[INFO] m26: kernel ASLR base verified virtual=0xffffffffaef82000 physical=0x1e6f2000 size=11386896 entry_off=0x8dc70
[TEST] kaslr.relocation ... PASS
[INFO] m26: RELATIVE relocations applied entries=256 first=0xffffffffaf00fd2e last=0xffffffffaf010764
[TEST] kaslr.symbols ... PASS
[INFO] m26: symbol table rebased symbols=2249 base=0xffffffffaef82000 kmain=0xffffffffaefa3a40
[TEST] kaslr.module_region ... PASS
[INFO] m26: module arena region=0xffffffffcef82000 base=0xffffffffcef83000 kernel=0xffffffffaef82000 delta=0x20001000 pages=6
[TEST] kaslr.hhdm ... PASS
[INFO] m26: HHDM fixed offset=0xffff9dba40000000 kernel_physical=0x1e6f2000 mirror=1
[TEST] syscall.m26_table ... PASS
[INFO] m26: syscall table unchanged count=71 abi=71 kaslr=1
[TEST] summary: 233 passed, 0 failed
```

Each normal log contains 234 `[TEST] ... PASS` lines (233 tests plus
`[TEST] exit: PASS`) and no FAIL lines. The four runtime bases are
`0xffffffffaef82000`, `0xffffffffdf6a5000`, `0xffffffff9f50f000`, and
`0xffffffffd3306000`; the UEFI/TCG slide is high enough that adding 512 MiB
plus the 32 MiB arena wraps, so its arena is 512 MiB below the image at
`0xffffffffbf6a5000`. The copied-module arena grew from 446,064 to 446,096
bytes because `m12sample` is 32 bytes larger under `-fPIE`; the module count
and capacity remain sixteen.

The peer migration logs for the four configurations are retained as
`m26-peer-*.log`. UEFI logs contain ANSI terminal-positioning escapes before
some early lines; anchored text grep can miss the build marker unless `grep -a`
is used or the escapes are stripped.

The M25 gate remains recorded at 227/227; its evidence is unchanged.

## M27 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| Static KASLR contract still holds | **PASS** | `tools/check-kaslr.py` on `build/m27-selftest/kernel.elf` and `build/m27-release/kernel.elf`; ET_DYN, EM_X86_64, `PT_DYNAMIC`, `DF_1_PIE`, no `PT_INTERP`, 2,804 self-test and 2,414 release `R_X86_64_RELATIVE` entries |
| Distinct randomized bases still hold | **PASS** | `tools/check-kaslr-logs.py` over the four M27 logs; `logs=4 distinct_virtual_bases=4`, and the four runtime bases are `0xffffffffd705f000`, `0xffffffff84823000`, `0xffffffffcb64a000`, and `0xffffffffc1e97000` |
| Entry-page and IDT layout | **PASS** | `kpti.layout`; `.entry.text` is one page at `__text_start`, the IDT is one page, all 256 handlers and the three ring-3 entry/return routines lie in the entry page, and all online CPUs run the kernel root |
| Minimal user root | **PASS** | `kpti.user_root`; a fresh root differs from the kernel root, receives 234 supervisor entry pages and zero user leaves at creation, has private kernel-half upper tables, accepts a user leaf, and is freed with the destroyed counter advancing |
| Supervisor isolation | **PASS** | `kpti.isolation`; kernel text/rodata/data/BSS and both HHDM probes are absent from the user root; entry text and IDT are PRESENT but U/S clear at all four levels; the kernel root retains the full direct map |
| CR3 transitions | **PASS** | `kpti.transitions`; a reused ring-3 `m6test` process exits 0 and advances both entry and return counters, which remain equal; the final `kpti:` report shows 52 created/destroyed roots and equal entry/return counts in all four logs |
| Non-global HHDM | **PASS** | `kpti.hhdm`; three HHDM 2 MiB leaves are RW/NX with GLOBAL clear and absent from a fresh user root |
| ABI unchanged | **PASS** | `syscall.m27_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M27_MAX`, `UAPI_SYSCALL_M26_MAX`, and `UAPI_SYSCALL_M25_MAX` are all 71, and all 71 names resolve |
| Full matrix | **PASS** | 239/239 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m27-panic-bios-tcg.log`](../evidence/stage1/m27-panic-bios-tcg.log), [`m27-canary-bios-tcg.log`](../evidence/stage1/m27-canary-bios-tcg.log), and [`m27-canary-module-bios-tcg.log`](../evidence/stage1/m27-canary-module-bios-tcg.log); each runs 239 PASS lines with no FAIL and exits 35 through its expected panic path |
| Release persistence | **PASS** | [`m27-release-boot1.log`](../evidence/stage1/m27-release-boot1.log) and [`m27-release-boot2.log`](../evidence/stage1/m27-release-boot2.log); KPTI active, counters 1 and 2, audit boots 1 and 2, verified module loads, and different runtime bases `0xfffffffff4550000` and `0xffffffffacdd3000` |
| Lockdown ordering | **PASS** | [`m27-lockdown.log`](../evidence/stage1/m27-lockdown.log); at generated `cmdline: m4 lockdown=integrity`, the level applies and the denial is `lockdown denies module loading`, with no module load and five persisted records |
| Framebuffer output | **PASS** | [`m27-framebuffer.png`](../evidence/stage1/m27-framebuffer.png); 1280×800 release capture shows the KPTI boot line, the relocated-PIE banner, the signature policy line, the verified module load, KFS counter 1, and the KPTI idle banner |

All four positive M27 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=16 capacity=16 arena=446096/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0x...`,
`kpti: kernel CR3=0x7f000 entry_text=[0x...,0x...) idt=0x...`,
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`,
`syscall: ABI=1..71 count=71`, the retained EEVDF/namespace/IPC/container/VMX/
audit/livepatch/device/network startup lines, the ring-3 init and
`m6test`–`m20test` lines, and the six results listed under
[M27 test cases](test-cases.md#m27-test-cases). All four configurations report the same
`239 passed, 0 failed` summary and `[TEST] exit: PASS`.

Expected M27 diagnostics:

```text
[INFO] kernel: M27 build m27-dev (2026-11-11T11:24:35Z)
[INFO] symbols: 2272 runtime symbols
[INFO] kpti: kernel CR3=0x7f000 entry_text=[0xffffffffd7060000,0xffffffffd7061000) idt=0xffffffffd712f000
[INFO] module: copied=16 capacity=16 arena=446096/2097152 bytes
[INFO] kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0xfffffffff705f000
[INFO] kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1
[INFO] boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffd705f000
[INFO] syscall: ABI=1..71 count=71 entry=0xffffffffd7060ae0
[INFO] selftest: starting M27 kernel page-table isolation tests
[TEST] kpti.layout ... PASS
[INFO] m27: KPTI entry layout entry_text=0xffffffffd7060000-0xffffffffd7061000 pages=1 idt=0xffffffffd712f000 handlers=256 kernel_cr3=0x7f000
[TEST] kpti.user_root ... PASS
[INFO] m27: user root=0x57000 supervisor_pages=234 user_pages=0 private_tables=1
[TEST] kpti.isolation ... PASS
[INFO] m27: user/kernel isolation kernel_text=absent rodata=absent data=absent hhdm=absent us=supervisor
[TEST] kpti.transitions ... PASS
[INFO] m27: user transitions entries=90 returns=90 roots_created=3 roots_destroyed=3
[TEST] kpti.hhdm ... PASS
[INFO] m27: HHDM mappings non-global entries=3 offset=0xffff8f1580000000 user_root_absent=1
[TEST] syscall.m27_table ... PASS
[INFO] m27: syscall table unchanged count=71 abi=71 kpti=1
[INFO] kpti: roots created=52 destroyed=52 supervisor_pages=12168 user_pages=130 user_entries=2258 user_returns=2258
[TEST] summary: 239 passed, 0 failed
```

Each normal log contains 240 `[TEST] ... PASS` lines (239 tests plus
`[TEST] exit: PASS`) and no FAIL lines. The four entry/return totals are
2,258 (BIOS/TCG), 2,252 (BIOS/KVM), 2,260 (UEFI/TCG), and 2,253 (UEFI/KVM);
entries equal returns in every log. The per-CPU kernel CR3 is `0x7f000` in
BIOS boots and `0x2000` in UEFI boots, and `paging_pml4_physical()` publishes
that value to every online CPU. The peer migration logs for the four
configurations are retained as `m27-peer-*.log`.

The M26 gate remains recorded at 233/233; its evidence is unchanged.

## M28 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| Dual-feature gating | **PASS** | `pcid.feature`; support/enablement equal `has_pcid && has_invpcid`, CR4.PCIDE matches, every online CPU agrees, ring 0 runs on PCID 0 and the untagged kernel root, and at least one CPU is online. KVM reports `pcid=yes invpcid=yes supported=yes enabled=yes cr4_pcide=yes`; TCG reports all four `no` |
| Allocator lifecycle | **PASS** | `pcid.alloc`; two distinct identifiers below 4096, exact allocation/active/release/invalidation accounting, idempotent second release, lowest-freed reuse, and a no-counter fallback when unsupported. KVM `first=1 second=2 realloc=1 allocations=3 releases=3 invalidations=3` |
| Tagged-CR3 construction | **PASS** | `pcid.cr3`; bits 63:12 preserved, bits 11:0 carry the tag, PCID 0 is untagged, a loaded process keeps an untagged root and publishes `root | pcid`, and destruction releases/invalidate exactly once |
| Real ring-3 transitions | **PASS** | `pcid.transitions`; `m6test` exits 0, KPTI entries/returns advance and stay equal, KVM runs under `pcid=1 user_cr3=0x...001`, and TCG runs under `pcid=0` with zero allocator movement |
| Invalidation and fallback | **PASS** | `pcid.invalidate`; INVPCID type 1 discards a stale context translation, release invalidates before reuse, a full flush discards a stale translation, and the PGE fallback covers the unsupported path; the temporary hierarchy is freed and the scratch slot is empty |
| ABI unchanged | **PASS** | `syscall.m28_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M28_MAX`, and the M27/M26/M25 maxima are all 71, `syscall_count()` is 71, and all names resolve |
| Final accounting | **PASS** | final `pcid:` line; KVM `active=0 allocations=47 releases=47 invalidations=49`, TCG all zero, with balanced KPTI roots (`57/57` KVM, `56/56` TCG) |
| Full matrix | **PASS** | 245/245 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m28-panic-bios-tcg.log`](../evidence/stage1/m28-panic-bios-tcg.log), [`m28-canary-bios-tcg.log`](../evidence/stage1/m28-canary-bios-tcg.log), and [`m28-canary-module-bios-tcg.log`](../evidence/stage1/m28-canary-module-bios-tcg.log); each runs 245 PASS lines with no FAIL and exits 35 through its expected panic path |
| Release persistence | **PASS** | [`m28-release-boot1.log`](../evidence/stage1/m28-release-boot1.log) and [`m28-release-boot2.log`](../evidence/stage1/m28-release-boot2.log); the boot-time `pcid:` line is present, counters are 1 and 2, audit boots are 1 and 2, the signed module loads with `signatures_verified=1`, and the runtime bases differ (`0xffffffffbc97b000`, `0xffffffff9dd7d000`) |
| Lockdown ordering | **PASS** | [`m28-lockdown.log`](../evidence/stage1/m28-lockdown.log); at generated `cmdline: m4 lockdown=integrity`, the level applies and the denial is `lockdown denies module loading`, with no module load and five persisted records |
| Framebuffer output | **PASS** | [`m28-framebuffer.png`](../evidence/stage1/m28-framebuffer.png); 1280×800 release capture shows the M28 idle banner with `PCID/INVPCID tagging active where supported` |

All four positive M28 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=16 capacity=16 arena=446096/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0x...`,
`kpti: kernel CR3=0x7f000 entry_text=[0x...,0x...) idt=0x...`,
`pcid: supported=... enabled=... kernel_pcid=0 ...`,
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`,
`syscall: ABI=1..71 count=71`, the retained EEVDF/namespace/IPC/container/
VMX/audit/livepatch/device/network startup lines, the ring-3 init and workload
lines, the six M28 `[TEST]` results with their diagnostics, and
`[TEST] summary: 245 passed, 0 failed`. The four runtime bases are distinct:
`0xffffffffc3dd5000` (BIOS/TCG), `0xffffffff93d4f000` (UEFI/TCG),
`0xffffffffd8024000` (BIOS/KVM), and `0xffffffffce51c000` (UEFI/KVM).
`tools/check-kaslr.py` passes for the self-test ELF with 2,825 RELATIVE
entries and the release ELF with 2,429; `tools/check-kaslr-logs.py` reports
four distinct bases.

## M29 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| CET feature gating | **PASS** | `cet.cpuid` and `cet.controls`; CET-SS and CET-IBT are independent CPUID bits, CR4.CET and the per-feature control flags follow them, `IA32_S_CET` is IBT-only with kernel shadow stacks disabled, and `IA32_U_CET` is SHSTK-only with WRSS clear. This host reports no CET, and the tests require every control and MSR to stay untouched on the fallback |
| #CP decode and accounting | **PASS** | `cet.decode`; all six cause strings resolve, ENCL does not mask near-ret, and synthetic causes advance maps, pages, forks, shadow-stack faults, user #CP, ret, iret, ENDBR, and other counters exactly. Final accounting is `maps=3 pages=11 forks=1 ss_faults=1 user_cp=6 ret=1 iret=1 endbr=1 other=3` in all four logs |
| Shadow-stack mapping | **PASS** | `shadow_stack.map`; the fixed 16 KiB region is mapped under a first-class shadow-stack VMA with present user Write=0/Dirty=1/NX/no-COW PTEs, the VM and CET map/page counters advance together, `mprotect`, `unmap`, and fixed replacement are rejected, and the synthetic path runs on every host. Observed `base=0x7000000000 pages=4` |
| Fork deep-copy | **PASS** | `shadow_stack.fork_copy`; `vm_clone()` allocates four new frames, retains no COW bit in parent or child, preserves unique per-page contents and Dirty/NX, and keeps the child region protected. Observed `parent_cow=0 child_cow=0 contents=equal` |
| Real user-exception path | **PASS** | `cet.user_vector21`; a ring-3 `int $21` reaches the real C #CP handler through the test stub, terminates the process with status 149, sets the failed flag, and advances `user_cp`/`other` by one. Observed `status=149 user_cp_delta=1` |
| Ring-3 workload and fallback | **PASS** | `shadow_stack.user`; `/bin/m29test` runs its canary-protected recursion, forks, checks the data marker, probes the return mismatch, and exits 42 on this CET-less host while the process is marked failed and the fork count advances. On CET hardware the same workload expects the status-149 #CP exit |
| IBT targets | **PASS** | `cet.ibt`; both valid targets begin with ENDBR64, direct and indirect calls return the expected values, and the non-ENDBR target is either rejected with a #CP ENDBR cause or executed unmarked when IBT is unavailable. Observed `IBT unavailable; indirect target executed unmarked` |
| ABI unchanged | **PASS** | `syscall.m29_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M29_MAX`, and `UAPI_SYSCALL_M28_MAX` are all 71, `syscall_count()` is 71, all names resolve, and the shadow-stack top is `0x7000004000` |
| Full matrix | **PASS** | 254/254 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m29-panic-bios-tcg.log`](../evidence/stage1/m29-panic-bios-tcg.log), [`m29-canary-bios-tcg.log`](../evidence/stage1/m29-canary-bios-tcg.log), and [`m29-canary-module-bios-tcg.log`](../evidence/stage1/m29-canary-module-bios-tcg.log); each runs 254 PASS lines with no FAIL and exits 35 through its expected panic path |
| Release persistence | **PASS** | [`m29-release-boot1.log`](../evidence/stage1/m29-release-boot1.log) and [`m29-release-boot2.log`](../evidence/stage1/m29-release-boot2.log); the boot-time `cet: ss=no ibt=no ...` line is present, counters are 1 and 2, audit boots are 1 and 2, the signed module loads, and the runtime bases differ (`0xffffffffcf527000`, `0xfffffffff8bc4000`) |
| Lockdown ordering | **PASS** | [`m29-lockdown.log`](../evidence/stage1/m29-lockdown.log); at generated `cmdline: m4 lockdown=integrity`, the level applies and the denial is `lockdown denies module loading`, with no module load and five persisted records |
| Framebuffer output | **PASS** | [`m29-framebuffer.png`](../evidence/stage1/m29-framebuffer.png); 1280×800 release capture shows the M29 idle banner with `supervisor CET-IBT and user CET shadow stacks active where supported` |
| Hardware-CET limitation | **RECORDED** | QEMU 11.1.3 TCG rejects `cet-ss` (`CPUID.7.0:ECX[7]`) and `cet-ibt` (`CPUID.7.0:EDX[20]`); the KVM host i5-7200U reports neither bit. No log claims a hardware #CP, shadow-stack push, or IBT violation; the fallback, synthetic primitives, and software vector-21 path are the executed evidence |

All four positive M29 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=16 capacity=16 arena=467232/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0x...`,
`kpti: kernel CR3=0x7f000 entry_text=[0x...,0x...) idt=0x...`,
`pcid: supported=... enabled=... kernel_pcid=0 ...`,
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`,
`syscall: ABI=1..71 count=71`, and the boot-time/after-test CET lines
`cet: ss=no ibt=no cr4_cet=no kernel_ibt=no user_shstk=no` and
`cet: maps=3 pages=11 forks=1 ss_faults=1 user_cp=6 ret=1 iret=1 endbr=1
other=3`, the retained EEVDF/namespace/IPC/container/VMX/audit/livepatch/
device/network startup lines, the ring-3 init and workload lines, the nine
M29 `[TEST]` results with their diagnostics, and
`[TEST] summary: 254 passed, 0 failed`. The four runtime bases are distinct:
`0xffffffffa5469000` (BIOS/TCG), `0xffffffffb9d39000` (UEFI/TCG),
`0xfffffffff844b000` (BIOS/KVM), and `0xffffffffb795d000` (UEFI/KVM).
The final KPTI root counts are `63/63` on TCG and `64/64` on KVM.
`tools/check-kaslr.py` passes for the self-test ELF with 2,859 RELATIVE
entries and the release ELF with 2,444; `tools/check-kaslr-logs.py` reports
four distinct bases.

## M30 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| Safe rotation/restore | **PASS** | `canary.rotate`; the no-canary roundtrip rotates `%fs:0x28`, verifies the new value in both the TLS slot and scheduler slot, passes a canary-instrumented probe that only succeeds with the new guard, restores the old value in both slots, and advances only the TEST reason counter. Observed `changed=1 bound=1 restored=1 low-byte=0` |
| Real ring-3 syscall rotation | **PASS** | `canary.user_syscalls`; `/bin/m30test` makes eight `getpid` calls and exits 0; the window requires exactly nine SYSCALL_ENTRY rotations, eight SYSCALL_EXIT rotations, one INITIAL_ENTRY rotation, an unchanged failure count, and a valid scheduler canary afterward. Observed `entries=9 exits=8 initial=1 status=0` |
| Real ring-3 IRQ rotation | **PASS** | `canary.user_irq`; `/bin/m30test-irq` spins without syscalls and exits 0; the window requires at least two user-origin IRQ entries, exact entry/exit equality, and an unchanged failure count. Observed 27/27 (BIOS/TCG), 41/41 (UEFI/TCG), 10/10 (BIOS/KVM), 10/10 (UEFI/KVM) |
| Thread seed/retire/reseed | **PASS** | `canary.thread_lifecycle`; the first worker receives exactly one fresh guard, agrees with the scheduler slot, and completes the roundtrip; release retires exactly once and removes the lookup; the second worker receives a distinct guard, completes the roundtrip, and is retired. Observed `seeds=2 retires=2 distinct=1` |
| ABI unchanged | **PASS** | `syscall.m30_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M30_MAX`, and `UAPI_SYSCALL_M29_MAX` are all 71, `syscall_count()` is 71, every name 1–71 resolves, `audit_stream` is exact, and there are seven rotation reasons |
| Whole-run rotation accounting | **PASS** | final `stack: canary rotations=` line; 4,789 (BIOS/TCG), 4,819 (UEFI/TCG), 4,741 (BIOS/KVM), and 4,739 (UEFI/KVM), each with `seeds=92 retires=47 initial=43 test=3 failures=0`. Global syscall entry/exit totals differ only through non-returning exits and user exceptions |
| Full matrix | **PASS** | 259/259 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m30-panic-bios-tcg.log`](../evidence/stage1/m30-panic-bios-tcg.log), [`m30-canary-bios-tcg.log`](../evidence/stage1/m30-canary-bios-tcg.log), and [`m30-canary-module-bios-tcg.log`](../evidence/stage1/m30-canary-module-bios-tcg.log); each runs 259 PASS lines with no FAIL, reports the final rotation counters, and exits 35 through its expected panic path |
| Release persistence | **PASS** | [`m30-release-boot1.log`](../evidence/stage1/m30-release-boot1.log) and [`m30-release-boot2.log`](../evidence/stage1/m30-release-boot2.log); they report 2,034 and 2,036 rotations respectively with `failures=0`, counters are 1 and 2, audit boots are 1 and 2, the signed module loads, and the runtime bases differ (`0xffffffff9f2e3000`, `0xffffffff97db5000`) |
| Lockdown ordering | **PASS** | [`m30-lockdown.log`](../evidence/stage1/m30-lockdown.log); at generated `cmdline: m4 lockdown=integrity`, the level applies, the denial is `lockdown denies module loading`, no module loads, five records persist, and the release rotation report still shows `failures=0` |
| Framebuffer output | **PASS** | [`m30-framebuffer.png`](../evidence/stage1/m30-framebuffer.png); 1280×800 release capture shows the M30 idle banner with `TLS stack canaries with per-CPU/per-thread guards, per-transition rotation, and userland instrumentation active` |
| Userland rotation | **NOT CLAIMED** | The M24 user guard at `0x600000` remains one non-rotating value per process; fork inherits it, and only a fresh load reseeds it. There is no user TLS ABI and no per-thread user canary |

All four positive M30 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=16 capacity=16 arena=486208/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0x...`,
`kpti: kernel CR3=0x7f000 entry_text=[0x...,0x...) idt=0x...`,
`pcid: supported=... enabled=... kernel_pcid=0 ...`,
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`,
`syscall: ABI=1..71 count=71`, the boot-time/after-test CET lines, the
retained EEVDF/namespace/IPC/container/VMX/audit/livepatch/device/network
startup lines, the ring-3 init and workload lines, the five M30 `[TEST]`
results with their diagnostics, and `[TEST] summary: 259 passed, 0 failed`.
The four runtime bases are distinct: `0xffffffffce059000` (BIOS/TCG),
`0xffffffffcb6da000` (UEFI/TCG), `0xffffffffbe948000` (BIOS/KVM), and
`0xffffffffd8405000` (UEFI/KVM).
`tools/check-kaslr.py` passes for the self-test ELF with 2,887 RELATIVE
entries and the release ELF with 2,456; `tools/check-kaslr-logs.py` reports
four distinct bases.

## M31 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| Boot-anchor keyring | **PASS** | `module_key.provision`; initialization leaves capacity 8 with exactly one trusted key, id 1, the boot fingerprint, and a copyable 256-byte modulus; key id 2 is not provisioned; observed `trusted=2 revoked=0 duplicates=2 invalid=3` after the accepted key-2 provisioning in the same test |
| Fingerprint-validated provisioning | **PASS** | `module_key.provision`; key 2 is added with a SHA-256 fingerprint recomputed by the kernel, while duplicate id 1, duplicate key-2 fingerprint under id 3, a corrupted fingerprint, a zero modulus, and id 0 are all rejected with stable error strings; exactly one PROVISION audit and matching DENIED records are required |
| Multi-key verification | **PASS** | `module_key.multi`; the key-2-signed `/bin/m31module` and the key-1-signed `/boot/m12sample.elf` both verify, load, export their markers, and unload under two trusted keys; a trailer rewritten to unknown id 3 fails `EINVAL` with `module signing key is not provisioned`; observed `key1=1 key2=2 unknown=denied verified=27` |
| Tamper denial | **PASS** | `module_key.tamper`; a flipped payload byte fails the digest check and a flipped signature byte fails RSA, both through direct verification and the verified loader, with the loaded count unchanged; observed `payload=1 signature=1` |
| Atomic rotation | **PASS** | `module_key.rotation`; rotating 1 to 2 leaves one trusted key and one revoked key, denies the old key with `EACCES` for both verification and loading, keeps the key-2 module usable, and rejects rotation from a revoked key, to itself, to a revoked key, or to an unknown id; exactly one ROTATE audit with subject 2; observed `current=1 next=2 trusted=1 revoked=1 old=denied` |
| Permanent revocation | **PASS** | `module_key.revoke`; revoking key 2 leaves no trusted keys, a second revoke fails `EACCES` with `module signing key is already revoked`, verification and loading of the key-2 module are denied, and the id and fingerprint cannot be re-provisioned; observed `trusted=0 revoked=2 reuse=denied` |
| Unchanged syscall ABI | **PASS** | `syscall.m31_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M31_MAX`, and all older maxima are 71, `syscall_count()` is 71, every number 1–71 is valid and named, keyring capacity is 8, modulus size is 256, fingerprint size is 32, and the compiled-in signature key id is 1; observed `count=71 abi=71 keyring=8` |
| Whole-run keyring accounting | **PASS** | final `module-key: keyring` report; identical in all four cells: `capacity=8 trusted=0 revoked=2 provisions=2 rotations=1 revocations=1 verifications=28 failures=10` |
| Full matrix | **PASS** | 265/265 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m31-panic-bios-tcg.log`](../evidence/stage1/m31-panic-bios-tcg.log), [`m31-canary-bios-tcg.log`](../evidence/stage1/m31-canary-bios-tcg.log), and [`m31-canary-module-bios-tcg.log`](../evidence/stage1/m31-canary-module-bios-tcg.log); each runs 265 PASS lines with no FAIL, reports the final keyring/rotation counters, and exits 35 through its expected panic path |
| Release key lifecycle and persistence | **PASS** | [`m31-release-boot1.log`](../evidence/stage1/m31-release-boot1.log) and [`m31-release-boot2.log`](../evidence/stage1/m31-release-boot2.log); the same virtio-blk image boots at `0xffffffffe7611000` and `0xffffffffb387e000`, each boot re-provisions only key id 1, reports one verification from the signed `m12sample` load with zero rotations/revocations, and increments the persistent counter and audit boot id from 1 to 2 |
| Lockdown ordering | **PASS** | [`m31-lockdown.log`](../evidence/stage1/m31-lockdown.log); at generated `cmdline: m4 lockdown=integrity`, the release ELF boots at `0xffffffffed465000`, prints the boot-anchor keyring line with `verifications=0`, applies the denial `lockdown denies module loading`, loads no module, and persists five records |
| Framebuffer output | **PASS** | [`m31-framebuffer.png`](../evidence/stage1/m31-framebuffer.png); 1280×800 release capture shows the M31 idle banner with `RSA-2048/SHA-256 module signatures and key provisioning/rotation/revocation enforced` and the key-lifecycle report |
| Key persistence, expiry, and certificate chains | **NOT CLAIMED** | The keyring is volatile and rebuilt from the compiled-in anchor on every boot; there is no user-visible provisioning/rotation/revocation syscall, no expiry, key-usage constraints, certificate chain, threshold signature, or hardware trust root, and the committed private keys remain test-only |

All four positive M31 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=16 capacity=16 arena=488768/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0x...`,
`kpti: kernel CR3=0x7f000 entry_text=[0x...,0x...) idt=0x...`,
`pcid: supported=... enabled=... kernel_pcid=0 ...`,
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`module-key: keyring capacity=8 trusted=1 revoked=0 provisions=1 rotations=0
revocations=0 verifications=0 failures=0` before module loading and the same
line with `verifications=1` after the verified load,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`,
`syscall: ABI=1..71 count=71`, the boot-time/after-test CET lines, the
retained EEVDF/namespace/IPC/container/VMX/audit/livepatch/device/network
startup lines, the ring-3 init and workload lines, the six M31 `[TEST]`
results with their diagnostics, and `[TEST] summary: 265 passed, 0 failed`.
The four runtime bases are distinct: `0xffffffffc1ea7000` (BIOS/TCG),
`0xffffffffc1d18000` (UEFI/TCG), `0xffffffffd8f47000` (BIOS/KVM), and
`0xffffffff8540d000` (UEFI/KVM).
`tools/check-kaslr.py` passes for the self-test ELF with 2,921 RELATIVE
entries and the release ELF with 2,476; `tools/check-kaslr-logs.py` reports
four distinct bases.

## M32 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| CPUID/MSR detection and conservative policy | **PASS** | `spec.detection`; re-reads CPUID leaf 7 and IA32_ARCH_CAPABILITIES and requires every stored feature/capability flag, the conservative vulnerability expressions, and the control decisions to match, with `cpus_configured` equal to the online CPU count. KVM reports all optional features except RTM/TSX_CTRL; TCG reports every optional feature absent, so both the mitigated and fallback policies are executed |
| Retpoline baseline | **PASS** | `spec.retpoline`; all fifteen register thunks have the `call`/`LFENCE`/`ret` shape, volatile and direct indirect calls return 42 and 3, and the text scan finds 44 direct calls to the thunks in the kernel image, proving the compiler emitted the external-thunk pattern. Observed `thunks=15 call_sites=44 indirect=1` in all four cells |
| Control writability and restoration | **PASS** | `spec.controls`; each enabled IA32_SPEC_CTRL bit matches the policy, is temporarily cleared with interrupts disabled, and is restored and re-read; every probe is classified as writable or hardwired. KVM `probes=3 writable=3 hardwired=0 tsx=no`; TCG enumerates no bit and reports `probes=0 writable=0 hardwired=0` |
| Process-boundary IBPB | **PASS** | `spec.ibpb`; two explicit IBPBs advance the request counter when supported, and a real `/bin/m30test` run advances the process-changing context-switch counter on KVM (`requests=155 context=153` BIOS, `192/190` UEFI). Without IBRS/IBPB the context counter must stay fixed; TCG reports `supported=no requests=0 context=0` |
| Buffer clearing and L1TF VM-entry flush | **PASS** | `spec.buffer_clear`; the unconditional helper executes exactly one VERW, the ring-3 window accounts exactly one decision per exit (`flushed=9 skipped=0` on KVM, `flushed=0 skipped=9` on TCG), the direct flush advances the request or skip counter, and the HLT guest observes exactly one L1D flush before VM entry when the policy requires it. KVM `vm-entry l1d_flush=1 expected=1 exit_reason=12` |
| Unchanged syscall ABI | **PASS** | `syscall.m32_table`; `UAPI_SYSCALL_M32_MAX`, `UAPI_SYSCALL_MAX`, and `syscall_count()` are 71, every number 1–71 is valid and named, and the retpoline baseline flag is set. Observed `count=71 abi=71 retpoline=1` |
| Whole-run reports | **PASS** | the boot-time `spec: features`, `spec: caps`, `spec: policy`, `spec: controls`, and `spec: stats` lines are present in all four matrix logs and both release boots; the KVM control line reports `spec_ctrl_writes=4 ibrs_writes=4 stibp_writes=4 ssbd_writes=4` and the TCG line reports all zero |
| Full matrix | **PASS** | 276/276 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m32-panic-bios-tcg.log`](../evidence/stage1/m32-panic-bios-tcg.log), [`m32-canary-bios-tcg.log`](../evidence/stage1/m32-canary-bios-tcg.log), and [`m32-canary-module-bios-tcg.log`](../evidence/stage1/m32-canary-module-bios-tcg.log); each runs all 271 test PASS lines with no FAIL, reports the M32 speculation lines, and exits 35 through its expected panic path |
| Release persistence | **PASS** | [`m32-release-boot1.log`](../evidence/stage1/m32-release-boot1.log) and [`m32-release-boot2.log`](../evidence/stage1/m32-release-boot2.log); the same virtio-blk image boots at `0xffffffffe92a0000` and `0xffffffff96d81000`, the KFS counter and audit boot id advance from 1 to 2, exactly one verified module load occurs per boot, rotations advance from 2,036 to 2,038, and both boots print the TCG retpoline/fallback policy |
| Lockdown ordering | **PASS** | [`m32-lockdown.log`](../evidence/stage1/m32-lockdown.log); at generated `cmdline: m4 lockdown=integrity`, the release ELF boots at `0xffffffffa7dcf000`, applies `lockdown: level=integrity`, denies the sample module with `lockdown denies module loading`, loads no module, persists five records, and retains the speculation policy line |
| Signature gates rebuilt for M32 | **PASS** | [`m32-sig-unsigned.log`](../evidence/stage1/m32-sig-unsigned.log) and [`m32-sig-tampered.log`](../evidence/stage1/m32-sig-tampered.log); the frozen release tree produces `module is not signed` at `0xfffffffff806c000` and `module signature digest mismatch` at `0xffffffffe04c7000`, neither loads `m12sample`, and both keep the speculation policy lines |
| Framebuffer output | **PASS** | [`m32-framebuffer.png`](../evidence/stage1/m32-framebuffer.png); the 1280×800 release capture shows the M32 idle banner with `speculative-execution mitigations active (IBRS/IBPB/STIBP/SSBD where enumerated, retpoline indirect branches, MDS/TAA/L1TF policy)` and is non-black (`YMIN=0`, `YAVG=49.0282`, `YMAX=255`) |
| Optional-MSR execution on TCG | **RECORDED** | QEMU TCG on the recording host enumerates no IBRS/IBPB, STIBP, SSBD, MD_CLEAR, L1D_FLUSH, ARCH_CAPABILITIES, or VMX, so its cells exercise retpoline plus the documented fallback and accounting paths; the KVM cells execute the MSR writes, IBPB, VERW, and L1D flush. Neither cell proves that a specific transient-execution attack is blocked |
| RSB filling, BHI, microcode, AMD alternatives, per-thread STIBP, heterogeneous detection | **NOT CLAIMED** | These are not implemented; the policy is detected once on the BSP and applied uniformly, and there is no performance measurement or side-channel regression suite |

All four positive M32 logs report `-smp 4`, `smp: detected=4 online=4`,
`module: copied=16 capacity=16 arena=488768/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0x...`,
`kpti: kernel CR3=0x7f000 entry_text=[0x...,0x...) idt=0x...`,
`pcid: supported=... enabled=... kernel_pcid=0 ...`,
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`module-key: keyring capacity=8 trusted=1 revoked=0 provisions=1 rotations=0
revocations=0 verifications=0 failures=0` before module loading and the same
line with `verifications=1` after the verified load,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`,
`syscall: ABI=1..71 count=71`, the five `spec:` lines, the boot-time/after-test
CET lines, the retained EEVDF/namespace/IPC/container/VMX/audit/livepatch/
device/network startup lines, the ring-3 init and workload lines, the six M32
`[TEST]` results with their diagnostics, and
`[TEST] summary: 276 passed, 0 failed`.
The four runtime bases are distinct: `0xffffffff8ca10000` (BIOS/TCG),
`0xffffffffc8c41000` (UEFI/TCG), `0xffffffffb74d5000` (BIOS/KVM), and
`0xffffffffcee03000` (UEFI/KVM).
`tools/check-kaslr.py` passes for the self-test ELF with 3,023 RELATIVE
entries and the release ELF with 2,535; `tools/check-kaslr-logs.py` reports
four distinct bases.
The M32 matrix was recorded from one frozen ISO. One initial UEFI/KVM attempt
hit an unrelated m16 page-fault/timeout before completing the suite; the
recorded log is a clean retry of the same frozen ISO with no source or harness
change.

## M33 gate verification

| Gate | Result | Evidence |
| --- | --- | --- |
| Typed registry and audit | **PASS** | `cfi.targets`; accepted, wrong-type, unregistered, out-of-range, invalid-argument, and missing-ENDBR registration paths all produce the expected status and audit records. |
| Syscall targets | **PASS** | `cfi.syscalls`; all 71 handlers are registered and allowed as `CFI_TYPE_SYSCALL`, and all 71 wrong-type probes are denied. |
| Module entry/export scope | **PASS** | `cfi.module`; 12 typed module targets, 10 exports, opposite-type denial, successful gated `kmod_add`, and range/target removal on unload. |
| Live-patch replacements | **PASS** | `cfi.livepatch`; both replacements are typed and wrong-type calls are denied. |
| Audit records | **PASS** | `cfi.targets` counts `AUDIT_TYPE_CFI_DENIED` records by status and subject for type, unregistered, and range denials. |
| Unchanged ABI | **PASS** | `syscall.m33_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M33_MAX`, and `syscall_count()` are 71, with zero syscall CFI denials. |
| Full matrix | **PASS** | [`m33-bios-tcg.log`](../evidence/stage1/m33-bios-tcg.log), [`m33-uefi-tcg.log`](../evidence/stage1/m33-uefi-tcg.log), [`m33-bios-kvm.log`](../evidence/stage1/m33-bios-kvm.log), and [`m33-uefi-kvm.log`](../evidence/stage1/m33-uefi-kvm.log); 276/276 in each, no FAIL, exit PASS. |
| Release CFI report | **PASS** | [`m33-release.log`](../evidence/stage1/m33-release.log); release build prints `cfi: targets=71 ranges=1` and reaches the M33 idle banner. |

This is software forward-edge CFI, not a hardware CET-IBT execution claim and
not proof that every indirect branch is covered. The recorded QEMU TCG and
i5-7200U hosts do not execute CET-IBT, so `cet: ibt=no` remains expected.


## M34 gate verification

| Gate | Result | Evidence |
| --- | --- | --- |
| Policy parsing and matrix | **PASS** | `secureboot.parse` and `secureboot.evaluate`; three valid tokens, malformed rejection, strictest-repeat selection, and 15 evaluated combinations with four require denials. |
| Firmware state observation | **PASS** | `secureboot.state`; BIOS `unsupported`, ordinary UEFI `inactive`, and policy coverage for `setup` and `active`. |
| Positive Secure Boot chain | **PASS** | [`m34-secureboot-tcg.log`](../evidence/stage1/m34-secureboot-tcg.log) and [`m34-secureboot-kvm.log`](../evidence/stage1/m34-secureboot-kvm.log); db/KEK/PK enrollment, `SetupMode=0 SecureBoot=1`, signed Limine chainload, `state=active`, lockdown integrity, 282/282 tests. |
| Fail-closed require policy | **PASS** | [`m34-secureboot-require.log`](../evidence/stage1/m34-secureboot-require.log); inactive state, denial log, panic exit 35, exact reason, no PASS marker. |
| Audit and lockdown | **PASS** | `secureboot.audit` and `secureboot.lockdown`; STATE/DENIED records and an `INTEGRITY` transition on the active platform. |
| Unchanged ABI | **PASS** | `syscall.m34_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M34_MAX`, and `syscall_count()` are 71. |
| Full matrix | **PASS** | [`m34-bios-tcg.log`](../evidence/stage1/m34-bios-tcg.log), [`m34-uefi-tcg.log`](../evidence/stage1/m34-uefi-tcg.log), [`m34-bios-kvm.log`](../evidence/stage1/m34-bios-kvm.log), [`m34-uefi-kvm.log`](../evidence/stage1/m34-uefi-kvm.log); 282/282 in each, plus 282/282 in both Secure Boot cells. |
| Release idle and evidence preservation | **PASS** | [`m34-release.log`](../evidence/stage1/m34-release.log); release prints the M34 banner and times out as expected; M0–M33 evidence and `m32-final-*` artifacts are unchanged. |

The Secure Boot certificate and private key are generated per build and are
not committed. Production key management, firmware update, revocation
databases, TPM-backed measurement, and hardware attestation are not claimed;
M35 measured boot and the later M36–M42 controls are recorded in their own
sections.

## M35 gate verification

| Gate | Result | Evidence |
| --- | --- | --- |
| ACPI/CRB and TPM commands | **PASS** | `tpm.acpi` and `tpm.startup`; `control=0xfed40040 method=7`, `started=1 selftest=1`, and `commands=15 failures=0` in both swtpm cells. |
| Limine TCG2 event-log replay | **PASS** | `tpm.pcr`; 23,975 bytes, 89 records, PCR 8/9 replay matches, and 32 module-path descriptions across the two PCRs. |
| Kernel measurement and PCR 10 | **PASS** | `tpm.measure`; eight entries, five modules, recomputed digests/chain, and `pcr10_match=1` with swtpm. |
| Extend semantics | **PASS** | `tpm.extend`; deterministic non-idempotent extends in software and on PCR 16; counter increases by two. |
| Policy and audit | **PASS** | `tpm.policy` and [`m35-tpm-require.log`](../evidence/stage1/m35-tpm-require.log); nine evaluations, three denials, and a fail-closed require panic with no PASS marker. |
| Software fallback | **PASS** | [`m35-bios-tcg.log`](../evidence/stage1/m35-bios-tcg.log), [`m35-uefi-tcg.log`](../evidence/stage1/m35-uefi-tcg.log), [`m35-bios-kvm.log`](../evidence/stage1/m35-bios-kvm.log), [`m35-uefi-kvm.log`](../evidence/stage1/m35-uefi-kvm.log); 289/289 with a complete software chain and no TPM commands. |
| Unchanged ABI | **PASS** | `syscall.m35_table`; `UAPI_SYSCALL_MAX` and `syscall_count()` remain 71 with zero CFI denials. |
| Full matrix and release | **PASS** | 289/289 in all six positive cells (four no-TPM, two swtpm), expected timeout 124 in [`m35-release.log`](../evidence/stage1/m35-release.log), and fail-closed exit 35 for `tpm=require`. |
| swtpm evidence | **PASS** | [`m35-swtpm-tcg.log`](../evidence/stage1/m35-swtpm-tcg.log) and [`m35-swtpm-kvm.log`](../evidence/stage1/m35-swtpm-kvm.log); TPM2_Startup, 10 password-session PCR_Extends, and the persistent state file. |
| Scope limits | **NOT CLAIMED** | Remote attestation, event-log signing, TPM NV/sealing, and physical TPM validation are out of scope. |

## M36 gate verification

| Gate | Result | Evidence |
| --- | --- | --- |
| Certificate import and rejection | **PASS** | `keyring.certificate`; `certificates=1` and `denied=14`, with distinct `EINVAL`/`EACCES` errors and audit records for every rejection. |
| Chain and leaf-signed module | **PASS** | `keyring.chain`; id 2 depth 1, id 3/id 4 depth 2, grandchild depth 3 denied, and a verified `m36sample` load/unload. |
| Expiry boundary and terminal state | **PASS** | `keyring.expiry`; `[1000,2000)` is not yet valid at 999, valid at 1500, expired at 2000, and cannot be acquired, rotated, revoked, or resurrected. |
| Persistence and tombstones | **PASS** | `keyring.persist`; four records, exact header, `saves=1 loads=2`, restored 2 trusted/1 revoked/1 expired, and a resurrected image remains tombstoned. |
| Store validation | **PASS** | `keyring.store`; checksum, size, header, duplicate, linkage, window, and live-conflict denials (`errors=7`), then the good image loads. |
| Unchanged ABI | **PASS** | `syscall.m36_table`; ABI and table count remain 71. |
| Full matrix and release | **PASS** | 295/295 in [`m36-bios-tcg.log`](../evidence/stage1/m36-bios-tcg.log), [`m36-uefi-tcg.log`](../evidence/stage1/m36-uefi-tcg.log), [`m36-bios-kvm.log`](../evidence/stage1/m36-bios-kvm.log), [`m36-uefi-kvm.log`](../evidence/stage1/m36-uefi-kvm.log), [`m36-tpm-tcg.log`](../evidence/stage1/m36-tpm-tcg.log), and [`m36-tpm-kvm.log`](../evidence/stage1/m36-tpm-kvm.log); release idles at the M36 banner with timeout 124 in [`m36-release.log`](../evidence/stage1/m36-release.log). |
| Fail-closed TPM policy retained | **PASS** | [`m36-tpm-require.log`](../evidence/stage1/m36-tpm-require.log); `tpm=require` without swtpm exits 35 with no PASS marker. |
| Scope limits | **NOT CLAIMED** | A hardware key root, revocation distribution, remote attestation, TPM sealing, production key custody, and wall-clock freshness across boots are out of scope. |

## M37 gate verification

| Gate | Result | Evidence |
| --- | --- | --- |
| Exhaustive build flags | **PASS** | Every kernel and module C object uses `-fstack-protector-all -finstrument-functions -fno-partial-inlining`; the audit sees 2750 functions and 2750 ENDBR64 prologues. |
| Leaf canaries | **PASS** | `coverage.leaf_canaries`; source leaf and `strlen` carry both ENDBR64 and a canary load, while the two pre-bootstrap symbols carry ENDBR64 only. |
| Coverage growth and uniqueness | **PASS** | `coverage.growth`; absent target becomes covered, unique total grows, and the repeat call does not double-count. |
| Key-subsystem coverage | **PASS** | `coverage.key_subsystem`; `covered=4/4` and the full suite exceeds half of all functions. |
| Recursion safety | **PASS** | `coverage.recursion`; `nested-delta=1` twice with the suppressed counter restored to the per-CPU stats. |
| Per-CPU accounting | **PASS** | `coverage.per_cpu`; four CPUs, nonzero entries/exits, bounded covered counts, nonzero current-CPU coverage. |
| Module coverage | **PASS** | `coverage.module`; text-range match, entries before/after `kmod_add`, nonzero covered bits, and registry removal on unload. |
| Unchanged ABI | **PASS** | `syscall.m37_table`; ABI and table count remain 71. |
| Host instrumentation audit | **PASS** | [`m37-instrumentation-audit.txt`](../evidence/stage1/m37-instrumentation-audit.txt); 2750/2750 ENDBR64, 2736/2750 canaries with 14 documented exceptions, 0 ENDBR exceptions. |
| Full matrix and release | **PASS** | 302/302 in [`m37-bios-tcg.log`](../evidence/stage1/m37-bios-tcg.log), [`m37-uefi-tcg.log`](../evidence/stage1/m37-uefi-tcg.log), [`m37-bios-kvm.log`](../evidence/stage1/m37-bios-kvm.log), [`m37-uefi-kvm.log`](../evidence/stage1/m37-uefi-kvm.log), [`m37-tpm-tcg.log`](../evidence/stage1/m37-tpm-tcg.log), and [`m37-tpm-kvm.log`](../evidence/stage1/m37-tpm-kvm.log); release idles at the M37 banner with timeout 124 in [`m37-release.log`](../evidence/stage1/m37-release.log). |
| Fail-closed TPM policy retained | **PASS** | [`m37-tpm-require.log`](../evidence/stage1/m37-tpm-require.log); `tpm=require` without swtpm exits 35 with no PASS marker. |
| Scope limits | **NOT CLAIMED** | Branch/line coverage, collision-free module coverage, a performance budget, hardware CET enforcement, and coverage-guided fuzzing are out of scope. |

## M38 gate verification

| Gate | Result | Evidence |
| --- | --- | --- |
| User-root isolation | **PASS** | `sidechannel.map_isolation`; kernel text/rodata/data/BSS and HHDM absent; `.entry.text` present, supervisor, executable; KASLR base page-aligned in the canonical top 2 GiB. |
| KPTI/PCID transitions | **PASS** | `sidechannel.transitions`; entries/returns grow, syscall/initial rotation reasons advance, CR3 root and PCID 0 pinned, and PCID is enabled only with both features. |
| Speculation controls | **PASS** | `sidechannel.transitions` and `sidechannel.retpoline`; IBPB grows on KVM only, VERW flushes once per exit on KVM and skips on TCG, L1D request/skip follows the vulnerability/feature gate, and 15 thunks/44 call sites are present. |
| Speculative-index masking | **PASS** | `nospec.mask` and `nospec.dispatch`; 8,943 exhaustive mask cases, eight invalid syscall masks, and ten module-export masks with exact accounting. |
| Privileged read denied | **PASS** | `sidechannel.user_probe`; `/bin/m38test` faults with vector 14 and exit status 142, one user fault, no leaked value. |
| Cache-timing calibration | **PASS** | `sidechannel.cache_timing`; 64 cold/warm samples and medians in every cell. TCG is indistinguishable (638/638, 641/640, 662/662); KVM is distinguishable (329/162, 364/196, 391/224). This is calibration, not an attack-resistance proof. |
| Host audit | **PASS** | [`m38-instrumentation-audit.txt`](../evidence/stage1/m38-instrumentation-audit.txt); 2783/2783 self-test ENDBR64, 2769 canaries with 14 documented exceptions, 2154/2154 release ENDBR64, 2141 release canaries with 13 exceptions. |
| Full matrix | **PASS** | 309/309 in [`m38-bios-tcg.log`](../evidence/stage1/m38-bios-tcg.log), [`m38-uefi-tcg.log`](../evidence/stage1/m38-uefi-tcg.log), [`m38-bios-kvm.log`](../evidence/stage1/m38-bios-kvm.log), [`m38-uefi-kvm.log`](../evidence/stage1/m38-uefi-kvm.log), [`m38-tpm-tcg.log`](../evidence/stage1/m38-tpm-tcg.log), and [`m38-tpm-kvm.log`](../evidence/stage1/m38-tpm-kvm.log). |
| Fail-closed TPM policy retained | **PASS** | [`m38-tpm-require.log`](../evidence/stage1/m38-tpm-require.log); `tpm=require` without swtpm exits 35 with no PASS marker. |
| TPM/key preservation | **PASS** | Both TPM cells retain `tpm: state=ready`, PCR 8/9 replay, eight measurements, `pcr10_match=1 final=dd590d20`, and the M36 keyring. The per-build key fingerprints are recorded in [`m38-manifest.txt`](../evidence/stage1/m38-manifest.txt); no new private key is committed. |
| Release idle | **PASS** | [`m38-release.log`](../evidence/stage1/m38-release.log); SELFTEST=0 prints 2467 functions and the M38 banner, then times out at 124 as expected. |
| Scope limits | **NOT CLAIMED** | Cache timing is calibration only, not a covert-channel proof; no transient-execution exploit is run; hardware CET execution is unavailable on TCG and the i5-7200U host; M38 does not prove attack resistance. |
