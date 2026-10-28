# Kernel Status

**Stage 1: COMPLETE (M0–M3)**
**Stage 2: COMPLETE — ACPI, APIC, HPET, IRQ dispatch, LAPIC timer, AP startup, IPIs, SMP synchronization, and a preemptive scheduler**
**Stage 3: COMPLETE (M5) — ring 3, custom syscalls, ELF64 loader, and a separate init process**
**Stage 4: COMPLETE (M6) — per-process address spaces, VMAs, demand/file-backed paging, COW fork, reclaim, and swap**
**Next: Stage 5 (VFS and filesystems): PLANNED**

Last verified: 2026-10-28 (Asia/Kolkata); the M6 evidence builds are stamped
2026-10-28 in UTC.

This is a living status document. A feature is listed as **complete** only
when it is implemented in this tree and has executable evidence. A successful
compile, a code review, or a roadmap entry is never sufficient. Items that are
implemented only in part, or tested only in a narrower configuration, are
listed under [Partial / limited](#partial--limited). Stage 2 is complete as of
M4, Stage 3 is complete as of M5, Stage 4 is complete as of M6, and Stages
5–11 are plans, not implemented features.

## Current snapshot

| Item | Value |
| --- | --- |
| Architecture | x86-64, 4-level paging; per-process PML4s with a shared kernel high half; 4 CPUs tested, 8-CPU static limit; xAPIC with one I/O APIC |
| Bootloader | Limine 12.9.6, Limine boot protocol base revision 6, Limine MP request with x2APIC disabled, Limine module request for `init.elf` and `m6test.elf` |
| Firmware | x86 BIOS and UEFI64 |
| CPU mode | Long mode, ring 0 and ring 3; each process has its own PML4, and the scheduler switches CR3 per thread |
| Userland | Separate `user/` build producing `init.elf` and `m6test.elf`; not linked into the kernel; installed as `/boot/init.elf` and `/boot/m6test.elf` and snapshotted from the Limine module response |
| Syscalls | Custom ABI (`rax` number, `rdi/rsi/rdx/r10/r8/r9`, negative `UAPI_E*`); `write`, `exit`, `getpid`, `yield`, `gettid`, `mmap`, `munmap`, `mprotect`, `fork`, `waitpid`, `memfd_create`, `read`, `lseek`, `close` |
| ELF loader | ELF64 `ET_EXEC`, x86-64, at most 8 PT_LOAD segments, W^X validation; image pages loaded eagerly into anonymous VMAs; 16 KiB demand-paged stack |
| ACPI | RSDP/RSDT/XSDT/FADT/MADT/HPET validated through the HHDM; tables below 4 GiB |
| MMIO | Fixed three-page window at `0xffffe00000000000` for LAPIC, I/O APIC, and HPET, mapped PCD/PWT/NX/global |
| SMP | Limine MP startup; per-CPU state via `%gs:0`; per-CPU GDT/TSS/IST/boot/idle stacks; 4/4 APs online |
| IPIs | Reschedule `0xE0`, TLB `0xE1`, call `0xE2`, ping `0xE3`; ICR serialized by a spinlock |
| Synchronization | Interrupt-safe spinlocks, atomics, TLB shootdown on page map/unmap/protect; VM lock with IRQ-save |
| Scheduler | Per-CPU run queues, pinned threads, round-robin quantum of 2 ticks, IRQ-exit preemption, idle/boot/worker threads, process-bound ring-3 threads with per-thread CR3 |
| Virtual memory | 64 VMAs/process, 16 processes, 16 files, 128 cache pages/file, 8,192 managed page descriptors; mmap window `0x1000000000`–`0x7000000000` |
| Swap | ATA PIO primary-master device; 16 MiB harness image, 8-sector header, 4,095 4 KiB slots; 256-page static RAM fallback |
| Interrupts | LAPIC enabled; per-CPU 100 Hz LAPIC timer; all IPI vectors; legacy PIC and every I/O APIC redirection masked |
| Clock | Monotonic 10 ms BSP tick counter for the global clock; per-CPU timer ticks used as scheduler statistics |
| Physical memory | 4 GiB allocator window, 4 KiB frames, 128 KiB used + 128 KiB allocated bitmaps |
| Page tables | Per-process PML4 with user half zeroed and kernel half shared; HHDM `0..4 GiB` as 2 MiB RW/NX pages; W^X kernel image; fixed MMIO window; U/S propagated through user page-table levels |
| Heap and slab | 8 MiB first-fit heap at `0xffffc00000000000`; page-backed slab caches |
| Module storage | Static 2 MiB kernel arena, up to 8 modules; two modules copied before bootloader reclamation; not heap-backed |
| Self-test build | `m6-dev`, `2026-10-28T10:37:35Z` |
| Self-test kernel | `build/selftest/kernel.elf`, 9,061,312 bytes |
| Self-test ISO | `build/selftest/kernel.iso`, 13,449,216 bytes |
| User init ELF | `build/selftest/user/init.elf`, 20,016 bytes; `0x400000`, 2 PT_LOAD segments |
| User m6test ELF | `build/selftest/user/m6test.elf`, 40,216 bytes; `0x400000`, 2 PT_LOAD segments |
| Panic-test build | `m6-dev`, `2026-10-28T10:44:11Z` |
| Panic-test kernel | `build/panic-test/kernel.elf`, 9,061,464 bytes |
| Panic-test ISO | `build/panic-test/kernel.iso`, 13,449,216 bytes |
| Release/idle build | `m6-dev`, `2026-10-28T10:44:26Z` |
| Release/idle kernel | `build/release/kernel.elf`, 8,738,784 bytes |
| Release/idle ISO | `build/release/kernel.iso`, 13,125,632 bytes |
| In-kernel tests | 82 (13 M0 + 15 M1 + 19 M2 + 10 M3 + 10 M4 + 5 M5 + 10 M6) |
| Runtime symbols | 1,913 in self-test/panic builds; 1,661 in release builds |

The self-test ELF and ISO hashes for the recorded matrix are:

```text
ELF  445db4ecc6b9144d86451f056c848251e987f93aaa96fc6e12ba83ba05c3284e
ISO  0b531f8a55eb4e1db7e9f2025df57c70e8cb8a0f894f47f74e7fb071610531a8
```

The separate userland artifacts are
`c02f197d4348a8aecbdfcae6c8e5281f42e0ade75257c3ee9ce8475c15359900`
(`build/selftest/user/init.elf`, 20,016 bytes) and
`3eb98cd1b88794b492bf424555e14aa23ceb35b255a8d2ca076a6e1e92659122`
(`build/selftest/user/m6test.elf`, 40,216 bytes). The recorded deliberate panic
build is
`253346004fdf5d3d4264c67d815e54cdbbbc5251741dc1cb89d663d5d6150a2e`
(ELF) and `6f2a2ffcd56b5fac9ff7ab2a56c5dc3a69cc799154c92b740a73d169e18c541e`
(ISO). The release/idle build is
`2c276d05feb893ee7408198a6f7aee7af0741d74f533a606c4901644b92def1a`
(ELF) and `12f47c6db178e1471638418c97f981d2a1e757a04797005a1eac53efc54c1dae`
(ISO). See [`docs/evidence/stage1/m6-environment.txt`](docs/evidence/stage1/m6-environment.txt)
for sizes, section layout, userland layout, log hashes, toolchain details, and
the full capture procedure.

`make` regenerates `build_info.o` and relinks on every invocation, so these
hashes identify the recorded snapshot, not every future build. The four
positive matrix logs were produced from one frozen self-test build; no `make`
was run between those boots and the hash capture.

## Verification matrix

The harness trusts only QEMU exit status **and** a kernel log marker. For a
normal run it requires exit 33 and `[TEST] exit: PASS`; for a panic run it
requires exit 35 and the structured panic markers.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 82/82 | [`m6-bios-tcg.log`](docs/evidence/stage1/m6-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 82/82 | [`m6-uefi-tcg.log`](docs/evidence/stage1/m6-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 82/82 | [`m6-bios-kvm.log`](docs/evidence/stage1/m6-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 82/82 | [`m6-uefi-kvm.log`](docs/evidence/stage1/m6-uefi-kvm.log) |
| BIOS | QEMU TCG | **PANIC PASS**, deliberate `#PF`, exit 35 | [`m6-panic-bios-tcg.log`](docs/evidence/stage1/m6-panic-bios-tcg.log) |
| BIOS | QEMU TCG | **IDLE**, release build, ring-3 init status 0, VM/swap and SMP scheduler active, timeout 124 expected | [`m6-release-idle.log`](docs/evidence/stage1/m6-release-idle.log) |

All four normal logs contain `M6 build m6-dev (2026-10-28T10:37:35Z)` and
`[TEST] summary: 82 passed, 0 failed`. Every boot used QEMU `-smp 4`, and each
log reports `smp: detected=4 online=4` and
`sched: scheduler active on 4 CPUs`, the separate init output with
`user: pid=1 ... exited status=0`, the `m6test` ring-3 output with
`user: pid=2 ... exited status=0`, and
`m6: ring-3 program pid=2 forks=2 mmaps=6 memfds=2`. Each log also reports
`module: copied=2` and `swap: device=ata slots=4095`. The UEFI logs prefix the
banner with ANSI positioning escapes from Limine/OVMF, but the build marker and
summary are present. The supplementary framebuffer image is
[`m6-framebuffer.png`](docs/evidence/stage1/m6-framebuffer.png), captured from
the release build at 1280×800 with `-smp 4` through QEMU's QMP `screendump`
command; its serial capture is
[`m6-framebuffer-serial.log`](docs/evidence/stage1/m6-framebuffer-serial.log).
The framebuffer gate itself is satisfied independently by the in-kernel
`fb.pixels` and `fb.console` readback tests.

The deliberate panic build runs all 82 tests, then executes the real
`panic_fault_leaf` read at `0xffffffffc0000000`; the log contains the structured
panic report, a trace resolving `panic_fault_leaf`, `m1_panic_injection`,
`kernel_selftests_run`, `kmain`, and `_start.hang`, and QEMU exits 35. The
release build starts the scheduler on all four CPUs, runs the separate init
module to status 0, prints
`M6 boot complete; ring-3 init exited status=0; VM/swap active; SMP scheduler
active on 4 CPUs, idling`, and is killed by the expected 90-second timeout
(status 124). The UEFI/KVM M6 capture required three attempts because Limine
stalled before kernel entry twice; the third attempt passed 82/82. This is the
same pre-kernel OVMF/QEMU/Limine flake recorded for earlier milestones, not a
kernel test failure.

The M5 evidence remains unchanged and still records 72/72 in all four
configurations from build `m5-dev (2026-10-27T12:37:08Z)`, including its
supplementary CPL3 fault run; the M4 matrix remains 67/67, M3 57/57, M2 47/47,
M1 28/28, and M0 13/13. None of the historical matrices is rewritten by M6; see
[`docs/evidence/stage1/README.md`](docs/evidence/stage1/README.md).

### M6 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Userland is separate from the kernel | **PASS** | `user/` has its own Makefile and produces `init.elf` and `m6test.elf`; no user object or user symbol appears in `kernel.elf`; the kernel only knows the module paths and generic ABI |
| Per-process address spaces and CR3 switching | **PASS** | `vm.address_space`; two processes map the same virtual address to different physical frames, read back their own values, and observe no cross-process mapping; `paging_create_address_space()` shares PML4 entries 256–511 and frees the user hierarchy on teardown |
| VMA lifecycle and permissions | **PASS** | `vm.vma`; `mmap`/`mprotect` split a three-page area into three VMAs with the expected protections, range validation rejects writes to read-only areas, `munmap` removes and merges areas, and automatic placement is page-aligned inside the mmap window |
| Demand paging | **PASS** | `vm.demand`; a fresh anonymous mapping has no present PTE, the first write raises `demand_faults`, installs a present user/writable/NX page, reads back correctly, and `mprotect` toggles write permission |
| File-backed page cache and COW private mappings | **PASS** | `vm.file_mapping`; shared `memfd`-style mapping faults pages in from the cache, writes reach the cache after writeback, a private writable mapping starts read-only/COW, and its write does not modify the file |
| COW `fork` and `waitpid` | **PASS** | `vm.cow_fork`; clone shares physical pages with `PAGE_COW`, both parent and child entries are read-only, a parent write allocates a private frame and raises `cow_faults`, the child keeps the old contents, and a child write remains private |
| Reclaim and swap round-trip | **PASS** | `vm.reclaim_swap`; eight anonymous pages are written, clock reclaim swaps at least one out, the PTE carries `PAGE_SWAP` and a slot, all eight values fault back in unchanged, and `swap_used_slots()` returns to zero |
| Pressure reclaim | **PASS** | `vm.pressure`; forcing the low watermark to `UINT64_MAX` makes the next fault reclaim first, increments `pressure_reclaims` and `reclaims`, and preserves all four page values across reclaim/swap-in |
| ATA swap device | **PASS** | `swap.device`; the QEMU harness attaches a fresh 16 MiB ATA disk, `swap_available()`, `ata_present()`, and `swap_get_stats()->device` are true, the slot count exceeds the 256-page RAM fallback, and `vm_swap_roundtrip_test()` succeeds |
| M6 syscall table | **PASS** | `syscall.m6_table`; 14 valid calls (`write=1` through `close=14`), the frozen M5 prefix is shorter, every name is nonempty and matches, and 0/max+1/UINT64_MAX return `-ENOSYS` |
| Ring-3 M6 program | **PASS** | `user.m6_program`; the separate `m6test.elf` enters ring 3 as pid 2, exercises `mmap`/`mprotect`/`munmap`, demand paging, shared and private `memfd` mappings, two COW forks, and `waitpid`, exits 0, and leaves fork/wait/reap/mmap/munmap/mprotect/memfd/read/lseek/close/write statistics |
| Full matrix | **PASS** | 82/82 on BIOS/UEFI TCG/KVM from one frozen build |
| Deliberate panic after all tests | **PASS** | [`m6-panic-bios-tcg.log`](docs/evidence/stage1/m6-panic-bios-tcg.log); all 82 tests pass, real `#PF`, resolved trace, exit 35 |
| Release build runs ring-3 init and reaches M6 idle | **PASS** | [`m6-release-idle.log`](docs/evidence/stage1/m6-release-idle.log); init exits 0, then `M6 boot complete; ring-3 init exited status=0; VM/swap active; SMP scheduler active on 4 CPUs, idling`, expected timeout 124 |

### M5 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Userland is separate from the kernel | **PASS** | `user/` has its own Makefile and ELF; no user object or `user_main`/`user_start_c`/`init_data_marker` symbol appears in `kernel.elf`; the kernel only knows the module path and generic ABI |
| Limine module snapshot before reclamation | **PASS** | `module_init` copied `/boot/init.elf` into a static 2 MiB arena before `pmm_reclaim_bootloader()`; the M5 logs print `module: copied=1 ... size=20008` |
| ELF64 validation and malformed-image rejection | **PASS** | `elf.validate`; real module parses with entry `0x400000`, two PT_LOAD segments, RX/RW flags; bad magic, ET_REL, zero phnum, and W+X are rejected with diagnostics |
| ELF loading, W^X/NX, stack, and teardown | **PASS** | `elf.load`; entry is present, user, executable, non-writable; data is writable/NX; stack is writable/NX; argv is readable; teardown unmaps every tracked page and frees every frame |
| Checked user copies and EFAULT | **PASS** | `syscall.copy`; code bytes round-trip; unmapped, kernel, overflow, and non-writable destinations are rejected; writable stack round-trips |
| Syscall table and error convention | **PASS** | `syscall.table`; the frozen M5 prefix has exactly five valid numbers, names match, 0/max+1/UINT64_MAX return `-ENOSYS`, invalid names are NULL |
| Ring-3 init and syscall stress | **PASS** | `user.init`; prints from CPL3, `getpid()==1`, bad pointer returns `-EFAULT`, 1,000 `getpid` calls, 10 yields, `gettid()>0`, status 0; `faults == 0` |
| Full matrix | **PASS** | 72/72 on BIOS/UEFI TCG/KVM from one frozen build |
| Deliberate panic after all tests | **PASS** | [`m5-panic-bios-tcg.log`](docs/evidence/stage1/m5-panic-bios-tcg.log); all 72 tests pass, real `#PF`, resolved trace, exit 35 |
| Release build runs ring-3 init | **PASS** | [`m5-release-idle.log`](docs/evidence/stage1/m5-release-idle.log); init exits 0, then `M5 boot complete; ring-3 init exited status=0`, expected timeout 124 |
| CPL3 fault terminates only the process | **PASS** | supplementary [`m5-user-fault-sanity.log`](docs/evidence/stage1/m5-user-fault-sanity.log); intentional user `#PF` at `0xdead00` terminates pid 1, no nested panic, remaining tests run |

### M4 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Limine MP response and all APs online | **PASS** | `smp.online`; 4/4 CPUs online, BSP index 0, MP records detached after startup, x2APIC off |
| Per-CPU state and `%gs` self pointer | **PASS** | `smp.online`; every `percpu` self pointer matches its index, LAPIC IDs agree, per-CPU stacks are installed |
| IPI ping delivery | **PASS** | `smp.ping`; per-target IPI counts and delivered acknowledgements advance by exactly one |
| Synchronous cross-CPU calls | **PASS** | `smp.call`; a call runs on each target with that CPU's `percpu` pointer, invalid CPU indexes fail |
| Asynchronous call plus wait | **PASS** | `smp.call`; `smp_call_async` followed by `smp_call_wait` executes on the target CPU |
| TLB shootdown on remote CPUs | **PASS** | `smp.tlb`; remote reads observe remapped page contents after map/unmap, proving the shootdown completed |
| Per-CPU timer startup | **PASS** | `sched.init`, `sched.ticks`; every CPU reports its timer started and advances both timer and scheduler ticks |
| Scheduler startup on every CPU | **PASS** | `sched.init`; every CPU has an enabled current thread, BSP adopts its boot context, APs park theirs and enter the scheduler |
| Pinned thread execution and completion | **PASS** | `sched.thread`, `sched.cross_cpu`; worker threads run on the requested CPU and their counters reach the expected totals |
| Preemption at IRQ exit | **PASS** | `sched.preempt`; two CPU-bound threads both run and the kernel records additional preemptions/switches while round-robin quantum 2 is active |
| SMP spinlock stress | **PASS** | `sched.spinlock`; four CPUs perform 2,000 locked increments each with no lost updates |
| Release build reaches SMP idle | **PASS** | [`m4-release-idle.log`](docs/evidence/stage1/m4-release-idle.log); `M4 boot complete; SMP scheduler active on 4 CPUs, idling`, expected timeout 124 |
| Deliberate panic after all tests | **PASS** | [`m4-panic-bios-tcg.log`](docs/evidence/stage1/m4-panic-bios-tcg.log); all 67 tests pass, real `#PF`, resolved trace, exit 35 |

### M3 gate (retained)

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
| Release build reaches idle with timer running | **PASS** | [`m3-release-idle.log`](docs/evidence/stage1/m3-release-idle.log); `M3 boot complete; APIC timer clock running, idling`, expected timeout 124 |

### M2 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Allocator invariants under stress | **PASS** | `pmm.stats`, `pmm.alloc`, `pmm.contiguous`, `pmm.stress` (256 frames), `pmm.exhaustion`; deltas and statistics restored exactly |
| Heap/slab invariants under stress | **PASS** | `heap.basic`, `heap.aligned`, `heap.stress` (128 blocks), `heap.exhaustion`, `slab.basic`, `slab.grow` (80 objects); validation after each phase |
| Page-table permission tests | **PASS** | `paging.wx` (text RX, rodata R/NX, data/BSS RW/NX, supervisor), `paging.readonly`, `paging.nx`, `paging.map`, `paging.layout` |
| Provable guard-page fault | **PASS** | `paging.guards`; real writes to the unmapped stack guard and heap low/high guards produce not-present `#PF` records |
| Bootloader-memory reclamation without use-after-free | **PASS** | `pmm.reclaim` checks the snapshot copies after reclaim and writes/reads the first reclaimed frame through the HHDM; all 47 M2-era tests ran after reclamation |
| Release build reaches idle | **PASS** | [`m2-release-idle.log`](docs/evidence/stage1/m2-release-idle.log); `M2 boot complete; no work is queued, idling`, expected timeout 124 |
| Real page-fault evidence | **PASS** | probe records for read-only (`error=0x3`), NX (`error=0x11`), and guard/unmapped (`error=0x2`) faults; no synthetic pass markers |

The reclaim test is deliberate about ordering: `pmm_reclaim_bootloader()` runs
before `kernel_selftests_run()`, so every M2 test executes with the
bootloader ranges already released. M3 inserted ACPI/APIC/MMIO/timer
initialization ahead of reclamation; those paths allocate page-table frames,
so M3's first reclaimed frames were `0x1000` (BIOS) and `0x87000` (UEFI), and
`pmm.reclaim` passed in all four M3 logs. M4 additionally starts every AP from
the Limine MP response before reclamation. Limine's MP trampoline adds
reclaimable low memory under UEFI, so the first reclaimed frame is now
`0x1000` in every M4 configuration. The contract is unchanged and passes:
the first reclaimed frame is free, outside the kernel image, and writable
through the HHDM. The test then reads `boot_memmap()`,
`boot_framebuffer()`, and `boot_cmdline()` again, proving those accessors
resolve to kernel copies rather than reclaimed Limine memory.

### M1 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Real `int3` handler | **PASS** | `exc.breakpoint`; real IDT entry and `int3` instruction |
| Real `#UD` handler | **PASS** | `exc.invalid_opcode`; real `ud2` |
| Real `#GP` handler | **PASS** | `exc.general_protection`; real `mov ds, 0x28` fault, error code `0x28` |
| Real `#PF` handler and decode | **PASS** | `exc.page_fault`, `exc.page_fault_decode`; CR2 `0xffffffffc0000000` |
| Structured diagnostics | **PASS** | `[EXC]` probe reports and fatal panic report |
| Deliberate page-fault panic report | **PASS** | `m1-panic-bios-tcg.log`, QEMU exit 35 |
| Usable panic stack trace | **PASS** | trace resolves `panic_fault_leaf`, `m1_panic_injection`, `kernel_selftests_run`, `kmain`, `_start.hang` |
| Framebuffer output verified | **PASS** | `fb.pixels`, `fb.console`, plus 1280×800 screenshot |

The deliberate fault is a genuine unmapped read at
`0xffffffffc0000000`. The `PANIC_TEST=1` build prints
`[TEST] panic.injection ... ARMED (deliberate page fault)` and then lets the
real handler run. There is no synthetic panic text standing in for a fault.

## Implemented and tested

### M0: boot foundation

M0 remains complete and its original logs are retained unchanged. It provides:

- A high-half ELF loaded by Limine 12.9.4 under both BIOS and UEFI64, with
  base revision 6 and 4-level paging.
- A kernel-owned 64 KiB `.bss` stack; the bootloader stack is abandoned before
  entering C.
- Nine Limine request structures (bootloader, firmware, command line, HHDM,
  paging mode, memory map, executable address, RSDP, TSC frequency) plus the
  base-revision marker. M1 adds the framebuffer request, M4 adds the MP
  request, and M5 adds the module request, bringing the current tree to
  twelve.
- Boot validation and reporting for loader/version, firmware, command line
  (`m4` in the current tree; the historical M0 logs recorded their own value),
  HHDM, kernel physical/virtual addresses, paging mode, TSC frequency,
  physical memory map, and RSDP checksums.
- COM1 serial output at 115200 8N1 with polling transmit and a custom
  formatter; no host libc, no libgcc, no undefined symbols, and no runtime
  relocations.
- Four `PT_LOAD` program headers: writable Limine requests, RX text, R
  rodata, and RW data/BSS.
- `isa-debug-exit` result reporting: normal pass exits QEMU 33, failure exits
  35, and release builds halt forever.

M0 evidence (unchanged): [`bios-tcg.log`](docs/evidence/stage1/bios-tcg.log),
[`uefi-tcg.log`](docs/evidence/stage1/uefi-tcg.log),
[`bios-kvm.log`](docs/evidence/stage1/bios-kvm.log),
[`uefi-kvm.log`](docs/evidence/stage1/uefi-kvm.log). M0 was 13/13 in each
configuration; the current 82-test matrix is in the table above. The M0
failure-injection logs and release-idle log are also preserved in the evidence
directory.

### M1: CPU state, exceptions, and diagnostics

This subsection records the M1 milestone that is retained in the current tree.
M2 keeps the M1 CPU, exception, diagnostic, and framebuffer work and replaces
the M1 memory-ownership boundary with kernel-owned page tables and allocators.

#### CPUID, MSR, and control registers

- `cpu_cpuid(leaf, subleaf)` helper and MSR read/write helpers.
- Runtime detection of vendor/brand/family/model/stepping, MSR, TSC, PSE,
  PGE, PCID, INVPCID, FSGSBASE, APIC, x2APIC, NX, SMEP, SMAP, LA57, RDTSCP,
  and TSC-deadline.
- `cpu_apply_controls()` enables EFER.NXE (when supported), CR0.WP
  (unconditionally), and CR4.PGE/SMEP/SMAP (when reported by CPUID). It then
  reads back the state and panics if a requested control did not stick.
- `cpu.controls` verifies the readback and CR0/CR4/EFER bits. `cpu.cpuid`
  re-reads CPUID leaf 0 and compares the vendor string with the detected
  state. `cpu.msr` performs a save/write/read/restore probe on
  `MSR_IA32_LSTAR`.

In M1 the kernel still ran on Limine's page tables, so NX was enabled at the
CPU level without a kernel-owned NX/W^X policy. M2 replaces those tables and
enforces the policy described below. SMEP/SMAP are enabled when available; at
M2 there were no user pointers. M5 adds user mappings and routes every user
access through checked copy helpers rather than raw dereferences.

#### GDT, TSS, and IST stacks

- Seven GDT entries per CPU: null, kernel code (`0x08`), kernel data (`0x10`),
  user data (`0x18`), user code (`0x20`), and a two-slot 64-bit TSS descriptor
  at selector `0x28`. M1–M3 install one GDT on the BSP; M4 installs a
  per-CPU GDT/TSS/IST set (see the M4 section).
- A 104-byte TSS with `rsp0` pointing at the main kernel stack top and IST1,
  IST2, and IST3 pointing at separate 16 KiB stacks in `.bss`. In M4 these
  become per-CPU TSS images and per-CPU IST stacks; `rsp0` still points at the
  per-CPU boot stack and remains unused until ring 3 exists.
- `lgdt`, a far return to reload CS, reload of DS/ES/FS/GS/SS, and `ltr`.
- `KASSERT` checks after installation for CS, SS, and the task register.
- `arch.gdt` validates the SGDT pointer, descriptor configuration bits,
  selectors, task register, TSS `rsp0`, all three IST pointers, their
  alignment, and their distinctness.

The CPU owns the accessed bit on loaded segment descriptors and the busy bit
on the loaded TSS. The test masks those hardware-updated bits when checking
the configured attributes, then checks the live selectors and task register
separately.

The user code/data descriptors are present so the layout is ready for a later
ring-3 stage, but M1 does not enter ring 3. The TSS `rsp0` value is not
exercised by a privilege transition.

#### IDT, exception stubs, and probes

- 256 IDT entries and 256 assembly stubs. Vectors 0–31 use the correct
  error-code convention: vectors 8, 10, 11, 12, 13, 14, 17, 21, 29, and 30 do
  not get a synthetic error word; all others push a zero before the vector.
- One common stub saves fifteen general-purpose registers, builds the
  22-word `struct exception_frame`, calls `exception_dispatch()`, restores the
  registers, discards the vector/error words, and executes `iretq`.
- Interrupt gates are `0x8E`; `int3` (vector 3) and overflow (vector 4) are
  DPL3 gates. Double fault, NMI, and machine check are wired to IST1, IST2,
  and IST3 respectively.
- `exception_dispatch()` treats a nested exception or an exception during a
  panic as fatal, records probe results for the four tested vectors, and sends
  every other exception to the structured panic path.
- The CPU pushes SS:RSP only when an exception changes privilege or switches to
  an IST stack. For a ring-0 exception on the current stack those frame slots
  hold live caller stack words. `exception_dispatch()` therefore builds a
  reporting copy: for ring-0 non-IST exceptions it sets the copy's RSP to the
  address of the frame's saved RSP slot and its SS to the live SS. The
  hardware frame used by `iretq` is not modified. `exc.breakpoint` asserts that
  the reported RSP lies inside the main kernel stack and that the reported SS
  is the kernel data selector.
- Page-fault decoding covers present, write, user, reserved-bit, instruction
  fetch, protection-key, shadow-stack, and SGX bits. `page_fault_format()`
  renders the same bits for panic and probe reports.
- `exc.breakpoint`, `exc.invalid_opcode`, `exc.general_protection`, and
  `exc.page_fault` execute real faulting instructions through the real IDT.
  The test-only probe mechanism redirects the saved RIP to a resume stub after
  the handler records the frame, avoiding instruction-length decoding in the
  test path. A mismatched vector is fatal.
- `exc.page_fault_decode` checks every defined error-code bit and the
  error-code classification for double fault, general protection, page fault,
  breakpoint, and invalid opcode.
- `arch.idt` validates all 256 entries, handler addresses, gate types,
  selectors, reserved fields, IST assignments, and the DPL3 breakpoint gate.

#### PIC

- The two 8259 PICs are remapped from the legacy vectors to `0x20`/`0x28`,
  configured for cascade and 8086 mode, and then fully masked.
- `arch.pic` reads back `0xFFFF` from both mask registers.
- M1 itself had no APIC/IOAPIC setup, interrupt unmask, EOI path, or timer;
  `cli` was executed at entry and the kernel never executed `sti`. M3 retains
  the PIC masking and adds the LAPIC timer described below.

#### Panic reports, unwinder, and symbols

- `kpanic()` and `kpanic_exception()` disable interrupts, reinitialize serial,
  print the build ID/date and reason, dump the exception vector/error, RIP,
  CS/RFLAGS/RSP/SS, CR2/CR3/CR0/CR4/EFER, all saved general-purpose registers,
  page-fault flags, and a stack trace, then halt.
- Self-test and panic-test builds exit QEMU with status 35 on panic; release
  builds halt forever. Nested panics take a dedicated nested path instead of
  recursing.
- The unwinder walks frame pointers on the main kernel stack, bounds every
  read to `[kernel_stack_bottom, kernel_stack_top)`, caps the trace at 24
  frames, and resolves each address through the generated symbol table.
- `debug.unwind` deliberately keeps `unwind_middle` and `unwind_outer` frames
  (the build uses `-fno-optimize-sibling-calls` and test barriers) and checks
  that both plus `m1_test_unwind` appear.
- `tools/gen-symbols.py` performs a two-pass link: the first link reserves a
  fixed `.ksymtab` (64 KiB through M4, 128 KiB in M5), `nm` output generates
  assembly, and the second link fills the reservation without moving code or
  data. In the recorded M1 self-test link the section was at
  `0xffffffff8002a650`, size `0x10000`, and `__kernel_end` was
  `0xffffffff8003a650`; panic and release links place it at different addresses
  because their text sizes differ. For the recorded M1 self-test link,
  first-pass and final addresses for `__kernel_start`, `_start`, `kmain`,
  `__ksymtab_start`, and `__kernel_end` match exactly. M2's larger image used a
  `.ksymtab` at `0xffffffff8007c000` and 575 runtime symbols; M3
  used `0xffffffff80083000` and 625; M4 used `0xffffffff80232000` and 749
  symbols in self-test/panic links; M5 uses `0xffffffff80439000` and 813.
  The exact current layout is in the M5 environment record.
- `debug.symbols` checks symbol count, lookup of `kmain` and `_start`, exact
  symbol addresses/offsets, and formatted output.

#### Framebuffer console

- The Limine framebuffer request is validated for the RGB memory model,
  16/24/32 bpp, pitch, and channel masks. The first framebuffer is used.
- The console writes serial first and mirrors to the framebuffer once
  initialization succeeds. Before initialization, output is serial-only.
- The vendored `font8x8_basic.h` provides ASCII glyphs 0x20–0x7E; other
  characters render as `?`. At 1280×800 the console uses scale 2, an 80×50
  grid, and black/white cells with line scrolling.
- `fb.pixels` fills a rectangle, reads a pixel back, and checks that only the
  green channel is set. `fb.console` writes a newline and a `W`, then reads
  every pixel in the resulting cell and requires both foreground and
  background pixels.
- The supplementary screenshot is stored as
  [`m1-framebuffer.png`](docs/evidence/stage1/m1-framebuffer.png)
  (1280×800, SHA-256 `0ac8fe565a73f00f94ca0b434232af25a1e6ca8f83e2ed8370d588328371feb0`).
  It was captured from the final release build (`18:59:22Z`); the pixel
  readback tests in the self-test build remain the primary gate evidence.

#### Assertions and build checks

- `_Static_assert` covers GDT entry size (8), TSS size (104), GDT entry count
  (7), IDT entry size (16), IDT entry count (256), exception-frame size and
  offsets, and symbol-record size (16).
- `KASSERT` checks the live CS, SS, and task register immediately after the
  GDT/TSS load.
- The strict build uses `-Wall -Wextra -Werror -Wformat=2
  -Wmissing-prototypes -Wstrict-prototypes -Wold-style-definition -Wvla
  -Wpointer-arith -Wwrite-strings -Wshadow -Wundef`.
- The linked self-test ELF has four `PT_LOAD` segments, no undefined symbols,
  and no runtime relocations.

### M1 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 14 | `cpu.cpuid` | CPUID helper agrees with detected vendor; leaf 1 is available |
| 15 | `cpu.msr` | MSR read/write/restore works on `IA32_LSTAR` |
| 16 | `cpu.controls` | NX/WP/PGE/SMEP/SMAP readback matches detected support |
| 17 | `arch.gdt` | SGDT, descriptors, selectors, TR, TSS, and three IST stacks |
| 18 | `arch.idt` | All 256 gates, handlers, IST wiring, and DPL3 `int3` |
| 19 | `arch.pic` | Both PIC masks read back as fully masked |
| 20 | `exc.breakpoint` | Real `int3` delivers to the IDT; frame, kernel-stack RSP, and SS are recorded |
| 21 | `exc.invalid_opcode` | Real `ud2` delivers `#UD` |
| 22 | `exc.general_protection` | Real bad-segment load delivers `#GP` with error `0x28` |
| 23 | `exc.page_fault` | Real unmapped read delivers `#PF`, CR2, and decode |
| 24 | `exc.page_fault_decode` | Every defined page-fault bit and error-code class |
| 25 | `debug.symbols` | Generated symbol lookup and formatting |
| 26 | `debug.unwind` | Frame-pointer trace retains caller frames |
| 27 | `fb.pixels` | Framebuffer rectangle fill and pixel readback |
| 28 | `fb.console` | Glyph cell contains both foreground and background ink |

The 13 M0 tests are unchanged in intent; `boot.cmdline` still expects the
command line `m4`, unchanged since M2. See
[`docs/TESTING.md`](docs/TESTING.md) for the complete 82-test inventory and
assertions.

### M2: physical memory, page tables, heap, and slab

#### Boot snapshot and safe access

- `boot_snapshot()` runs after the base-revision check and before any allocator
  or page-table work. It copies loader name/version, command line, firmware,
  HHDM offset, kernel physical/virtual bases, TSC frequency, paging mode, the
  full memory map (up to 512 entries, copied by value with a kernel-owned
  pointer array), the RSDP response, and the first framebuffer descriptor into
  `.bss`. Strings are copied with a 256-byte capacity. EDID and video-mode
  arrays are deliberately dropped because the kernel does not use them.
- After the copy, every live Limine response pointer is set to `NULL`. A stale
  dereference therefore fails immediately instead of becoming a use-after-free
  after bootloader memory is reclaimed. `boot_*` accessors return only the
  kernel copies.
- `boot.snapshot` checks that every returned memory-map entry, framebuffer
  descriptor, RSDP response, loader string, and command-line string lies inside
  the kernel image. `pmm.reclaim` reads the same accessors again after the
  bootloader ranges have been released.

#### Physical frame allocator

- `kernel/mm/pmm.c` manages physical addresses below 4 GiB: 1,048,576 4 KiB
  frames. Two static 128 KiB bitmaps in `.bss` track used and allocated frames;
  no allocator metadata comes from bootloader memory.
- The bitmap starts fully used. `LIMINE_MEMMAP_USABLE` ranges are freed;
  `LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE` ranges are recorded as deferred (up to
  64 ranges) and are not allocatable yet. Every other memory-map type, notably
  ACPI, reserved, framebuffer, and executable/module ranges, stays reserved.
  Frame 0 is reserved unconditionally because zero is the allocator's failure
  value and firmware may report page 0 as usable. The kernel image's physical
  range is reserved explicitly.
- Memory-map entries are clamped to the 4 GiB window. A map extending above
  4 GiB produces a warning; that memory is reported but never handed out.
- `pmm_alloc_frames(count)` performs a first-fit search for a contiguous run,
  marks the frames used and allocated, zeroes the whole run through the HHDM,
  and returns the physical base. Zero, an over-free request, and a request
  larger than the managed frame count are rejected with a warning and no state
  change. `pmm_alloc_frame()` is the single-frame wrapper.
- `pmm_free_frames()` validates alignment, range, and the allocated bit before
  clearing it. Double frees, frees of reserved frames, and out-of-range frees
  panic. Statistics count free, allocated, deferred, reserved, usable, and
  reclaimed frames; `pmm.stats` and the allocator tests check them exactly.
- `pmm_reclaim_bootloader()` runs only after the snapshot is complete, the
  kernel-owned CR3 is active, the framebuffer and RSDP have been consumed, and
  the boot report is finished. It releases every deferred frame except any
  frame overlapping the kernel image, records the first reclaimed frame, and
  drains the deferred count to zero. The recorded runs reclaimed 467 frames on
  BIOS/TCG and 10,305 on UEFI/TCG.

#### Kernel-owned page tables

- `kernel/arch/x86_64/paging.c` allocates a new PML4 from the PMM and builds
  4-level tables. Page-table frames are zeroed by the PMM before use.
- The direct map covers `HHDM + 0..4 GiB` with 2 MiB huge pages, read/write,
  NX, and global. A 2 MiB chunk overlapping the framebuffer gets `PAGE_PCD`
  (cache disable). If the framebuffer extends above 4 GiB, only those extra
  framebuffer chunks are mapped, also with `PAGE_PCD`; the rest of memory above
  4 GiB is not direct-mapped.
- The kernel image is mapped with 4 KiB pages derived from the linker symbols:
  `.text` is read/execute with NX clear, `.rodata` is read-only with NX set,
  and `.data`/`.bss` are read/write with NX set. All kernel mappings are
  supervisor-only. No page is both writable and executable.
- The page immediately below `kernel_stack_bottom` is `kernel_stack_guard`. It
  is part of the image mapping and is explicitly unmapped before the CR3
  switch, so overflow of the main kernel stack hits a real not-present fault.
- `paging_init()` writes the new PML4 to CR3. `paging_flush_tlb()` toggles
  CR4.PGE around the CR3 reload so global translations inherited from Limine
  cannot survive. The code then verifies `__kernel_start` translates to the
  recorded physical base before continuing.
- `paging_query`, `paging_map_page`, `paging_map_range`, `paging_unmap_page`,
  and `paging_protect_page` walk and edit the tables. Mapping rejects
  unaligned addresses and panics on a duplicate present mapping; range mapping
  checks overflow and page alignment and rolls back earlier pages if a later
  page fails. Unmap and protect fail if the page is not present. Leaf changes
  use `invlpg`; TLB maintenance is local to the bootstrap processor.
- `paging_query` reports present, writable, user, executable, huge, and the
  translated physical address, and understands 1 GiB and 2 MiB huge entries.
  There is no page-table-frame teardown: unmapping a leaf frees the data frame
  only if the caller frees it, while the intermediate table frames remain
  allocated. `paging.map` accounts for the three table frames created by the
  scratch mapping.

#### Heap

- `kernel/mm/heap.c` maps a fixed 8 MiB region at
  `HEAP_VIRTUAL_BASE = 0xffffc00000000000`, starting one page above the base.
  The page at the base is an unmapped low guard; the page immediately above
  the 8 MiB region is an unmapped high guard. The 2,048 payload pages are
  allocated from the PMM and mapped read/write, NX, supervisor.
- The allocator is a first-fit free list with a 64-byte block header and an
  80-byte minimum block. Allocation splits free blocks; free coalesces with
  the physical neighbors. Default alignment is 16 bytes; `heap_alloc_aligned`
  accepts power-of-two alignments from 16 through 4096 and records the user
  offset so `heap_free` can validate the exact pointer.
- Size and alignment arithmetic is checked before use. Zero-size requests,
  non-power-of-two or oversized alignments, size overflow, and exhaustion
  return `NULL`, increment `failures`, and leave a message in
  `heap_last_error()`. They do not panic.
- `heap_zalloc` zeroes the payload. `heap_validate()` checks block magic,
  bounds, sizes, physical links, flags, live-allocation metadata, free-list
  links and membership, the end-of-heap sentinel, and byte accounting.
  `heap_get_stats()` exposes total, mapped, free, used, allocated, peak,
  block, allocation, free, and failure counts.
- The heap is fixed-size and never grows. A failed allocation can be retried
  after frees; `heap.exhaustion` proves full recovery to one 8 MiB free block
  and a subsequent small allocation.

#### Slab

- `kernel/mm/slab.c` builds caches on top of the heap. A cache accepts a
  non-empty name, object sizes from `sizeof(void *)` through 2048 bytes, and a
  power-of-two alignment from `sizeof(void *)` through 4096 bytes. Objects are
  padded to the requested alignment and carry an embedded free-list pointer.
- Each slab is one page obtained from the heap with page alignment. The slab
  header stores the cache, next-slab link, and capacity; allocation pops from
  the embedded free list, `zalloc` zeroes the object, free pushes it back, and
  destroy returns every slab page to the heap.
- Cache statistics track slab count, capacity, in-use/peak-in-use, allocations,
  and frees. `kmem_cache_validate()` walks the slab and free lists, checks
  object alignment and bounds, and verifies the accounting. `slab.basic` and
  `slab.grow` exercise 48/16 and 128/64 caches, including 80 live objects and
  at least three slabs.

#### Integration

The M2 boot order was: boot snapshot, symbol validation, CPU controls,
GDT/TSS/IDT/PIC, PMM, page tables and CR3 switch, heap, framebuffer console,
boot report, bootloader reclamation, then self-tests or the release idle loop.
The M2 build ID was `m2-dev`, the command line was `m2`, and the banner was
`M2`. All 47 M2-era tests executed after reclamation, so a stale bootloader
pointer or a broken reclamation path would fail the suite rather than hide in
an earlier phase. M3 retains the same ordering and inserts interrupt-hardware
initialization before reclamation; see the M3 integration note below.

### M2 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 29 | `boot.snapshot` | Every boot accessor returns kernel-owned memory, including map entries, framebuffer, RSDP, strings, and the M2-era command line |
| 30 | `pmm.stats` | Frame accounting sums to the total; usable/reserved/free/allocated/deferred values are consistent; frame 0 is not free |
| 31 | `pmm.alloc` | A frame is aligned, zeroed, writable/readable through the HHDM, and exactly accounted; free restores the prior stats |
| 32 | `pmm.contiguous` | An 8-frame contiguous run is aligned, individually writable through the HHDM, and fully restored on free |
| 33 | `pmm.stress` | 256 unique frames, pattern writes, exact accounting, and exact restoration after freeing |
| 34 | `pmm.exhaustion` | Zero, free+1, and max+1 frame requests are rejected without changing stats |
| 35 | `pmm.reclaim` | Deferred frames are drained; the first reclaimed frame is free and outside the image; snapshot accessors survive; a direct HHDM write/read succeeds |
| 36 | `paging.layout` | CR3 matches the kernel PML4; kernel virtual→physical is correct; HHDM is a 2 MiB RW/NX supervisor huge page; the deliberate address is unmapped |
| 37 | `paging.wx` | Text is RX, rodata is R/NX, data and BSS are RW/NX, all supervisor; no page is W+X |
| 38 | `paging.map` | New 4 KiB mapping, user flags false, write/read, protect to read-only, unmap; three page-table frames are accounted; a 4-page range maps/unmaps correctly |
| 39 | `paging.readonly` | A real write to rodata faults with present+write set and leaves the byte unchanged |
| 40 | `paging.nx` | A real instruction fetch from data faults with present+instruction set |
| 41 | `paging.guards` | Stack guard is exactly one page before the stack and unmapped; heap low/high guards are unmapped; real writes fault with not-present |
| 42 | `heap.basic` | Three allocations, 16-byte alignment, zeroed `zalloc`, contents, accounting, validation, and full coalescing on free |
| 43 | `heap.aligned` | 16/64/256/4096 alignments work; invalid alignment, zero size, and `SIZE_MAX` fail cleanly and leave the heap intact |
| 44 | `heap.stress` | 128 varied allocations keep their patterns; interleaved frees coalesce to one 8 MiB block with no failures |
| 45 | `heap.exhaustion` | 64 KiB allocations exhaust the heap once, report `heap exhausted`, and fully recover after frees |
| 46 | `slab.basic` | 48/16 cache allocations, zeroing, patterns, stats, frees, destroy, heap restoration, and invalid-create rejection |
| 47 | `slab.grow` | 80 live 128/64 objects across at least three slabs; all patterns survive; free and reallocation work; destroy restores the heap |

### M3: ACPI, APIC, HPET, interrupts, and timer

#### ACPI discovery

- `kernel/acpi.c` validates the bootloader-provided RSDP: signature, the
  20-byte v1 checksum, and for revision 2+ the 36-byte minimum length, the
  declared length (20–4096 bytes), and the extended checksum.
- It follows XSDT when the RSDP is revision 2+ and the XSDT address is
  nonzero; otherwise it follows RSDT. The root table must have the expected
  signature, a valid standard checksum, an entry-aligned length, no more than
  32 entries, and every entry must be below 4 GiB. Zero entries are skipped.
  A table that fails header, length, checksum, or physical-window validation is
  counted as invalid and does not become a usable table; a critical table that
  is missing, duplicated, or unparsable fails initialization.
- Exactly one FADT (`FACP`) and one MADT (`APIC`) are required; at most one
  HPET is allowed. FADT must be at least `0x50` bytes and provide a usable PM
  timer port (with the extended address path used when the legacy port is
  zero). Timer width is 24-bit or 32-bit according to the FADT flags.
- MADT parsing accepts processor LAPIC (type 0), I/O APIC (type 1), interrupt
  source override (type 2), NMI source (type 4), LAPIC address override
  (type 5), and x2APIC (type 9) records. Every record is bounds-checked, the
  LAPIC address must be aligned and nonzero, I/O APIC addresses are validated,
  and multiple LAPIC address overrides are rejected. It records up to 8
  LAPICs, 4 I/O APICs, 16 interrupt overrides, and 4 NMI sources.
- HPET parsing requires a system-memory address below 4 GiB, 4 KiB alignment,
  and a body of at least 56 bytes; it records the event-timer block ID,
  address, number, minimum tick, and page-protection field.
- Tables are accessed through the existing HHDM. There is no separate ACPI
  table copy, AML interpreter, MCFG/SRAT/other table consumer, or table unmap
  path. The physical-window checks reject any table, LAPIC, I/O APIC, or HPET
  address at or above 4 GiB.

#### LAPIC, I/O APIC, HPET, and MMIO

- `kernel/arch/x86_64/apic.c` allocates three 4 KiB PCD/PWT/NX/global mappings
  at `0xffffe00000000000`: LAPIC, I/O APIC, and HPET. The MMIO window is fixed;
  there is no general `ioremap`.
- Local APIC: reads `IA32_APIC_BASE`, rejects x2APIC when firmware left it
  enabled, programs the LAPIC base, verifies the enable bit, maps the page,
  validates ID/version, and compares the LAPIC ID with CPUID. It masks the
  timer, thermal, performance, LINT0, LINT1, and error LVTs, clears TPR and
  ESR, and enables the APIC through SVR `0xFF | (1 << 8)`.
- I/O APIC: M3 requires exactly one controller. It maps the page, validates
  ID/version/max-redirection (capped at `0x77`), masks every redirection, and
  reads every redirection register back to prove the mask stuck. No
  redirection is ever routed or unmasked.
- HPET: maps the block, validates nonzero revision, timer count,
  counter-size encoding, and nonzero femtosecond period, then enables the main
  counter if stopped, reads it once, and records that it is running. The HPET
  is not used as the clock source; it is initialized and observed only.

#### IRQ registry and dispatch

- `kernel/irq.c` owns a 256-entry handler table and
  dispatched/handled/unhandled/EOI/spurious counters. Vectors 32–254 are
  registrable; NULL handlers, out-of-range vectors, and duplicate
  registrations are rejected, and unregister requires the exact registered
  handler. M4 installs and clears handlers with compare-exchange atomics so
  IPI registration and dispatch are safe with multiple CPUs online.
- `exception_dispatch()` routes every vector ≥ 32 to `irq_dispatch()` instead
  of the exception/panic path. The spurious vector `0xFF` increments the
  spurious counter and returns without EOI. A registered handler increments
  handled and runs; an unregistered vector increments unhandled. M4 sends the
  LAPIC EOI and increments the EOI counter before invoking the handler, so a
  handler that context-switches cannot leave the vector in service on the old
  thread's stack.
- IDT gates are interrupt gates, so IF is clear during dispatch and handlers do
  not nest. Handlers receive the vector and saved frame. There is no deferred
  bottom half, IRQ threading, per-vector affinity, or dynamic vector
  allocation. M4 uses the same path for IPIs and the timer, and only asks the
  scheduler to preempt at IRQ exit.

#### Timer and monotonic clock

- `kernel/arch/x86_64/timer.c` calibrates the LAPIC timer over 50 ms against
  the ACPI PM timer at 3,579,545 Hz. A TSC-frequency calibration path exists,
  but ACPI discovery currently rejects a FADT without a usable PM timer, so the
  recorded path is always the PM timer.
- It programs divide-by-16, a one-shot `0xFFFFFFFF` calibration count with the
  LVT timer masked, derives the LAPIC frequency from the reference count,
  rounds the period to 100 Hz, and leaves a masked periodic timer programmed
  at the computed count. Accepted frequencies are 100 kHz–1 GHz; zero counts,
  overflow, and out-of-range results fail initialization.
- `timer_start()` unmasks the LVT timer in periodic mode and starts the 100 Hz
  (10 ms) tick. M4 added per-CPU timer startup through `timer_start_ap()`, and
  M5/M6 inherit it: each CPU keeps its own `timer_ticks`, and the BSP's per-CPU
  count also advances the global monotonic tick. The release build starts all
  CPUs, enables interrupts, launches the ring-3 init process, waits for status
  0, prints
  `M6 boot complete; ring-3 init exited status=0; VM/swap active; SMP scheduler
  active on 4 CPUs, idling`, and idles. The self-test build starts the BSP timer
  for the timer tests and the full per-CPU timer set during scheduler tests.
- `timer_ticks()` returns the calling CPU's 64-bit count of 10 ms periods;
  `timer_cpu_ticks(cpu)` reads another CPU's count; `clock_monotonic_ns()`
  returns the BSP `tick_count * 10,000,000`. There is no wall clock, TSC
  clocksource, one-shot/deadline mode, NTP-style adjustment, high-resolution
  timer, or deadline scheduling. The HPET counter is not read by the clock.
- The legacy PIC remains remapped and fully masked (`0xFFFF`), the LAPIC timer
  and IPI vectors are the only enabled interrupt sources, and all I/O APIC
  redirections stay masked.

#### Integration

The M3 boot order is: boot snapshot, symbol validation, CPU controls,
GDT/TSS/IDT/PIC, PMM, page tables and CR3 switch, heap, framebuffer console,
boot report, `irq_init`, ACPI discovery, APIC/HPET initialization, timer
calibration, bootloader reclamation, then self-tests or the release timer/idle
path. ACPI/APIC/HPET/timer initialization runs before reclamation because the
MMIO mappings allocate page-table frames. This preserves the M2 `pmm.reclaim`
contract: the recorded logs reclaim the same first frames (`0x1000` under BIOS,
`0x87000` under UEFI) even though M3 allocates three page-table frames and
three MMIO leaf mappings before reclamation. Every M3 test then executes after
bootloader memory has been released.

### M3 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 48 | `acpi.rsdp` | RSDP matches the boot response and validates; physical address is below 4 GiB and matches the page-table translation; root is RSDT or XSDT with a valid checksum; root choice agrees with RSDP revision; 1–32 tables and zero invalid tables |
| 49 | `acpi.tables` | Every retained table has a valid header, length, checksum, NUL-terminated signature, and physical translation below 4 GiB; FADT, MADT, and HPET are found and cached; absent and NULL lookups fail; FADT PM timer and aligned HPET address are usable |
| 50 | `acpi.madt` | LAPIC address is aligned; exactly one LAPIC and one enabled LAPIC; exactly one aligned I/O APIC; at least one interrupt override; ISA IRQ0 maps to GSI 2; an NMI source exists for the BSP or all processors |
| 51 | `apic.local` | LAPIC is initialized, x2APIC is off, MMIO mapping is RW/NX/supervisor/4 KiB and matches the physical base; LAPIC/CPUID IDs agree; version is valid; SVR is enabled with vector `0xFF`; TPR and ESR are zero; LVT timer is masked with vector `0x40` |
| 52 | `apic.ioapic` | I/O APIC is initialized and mapped; physical base matches ACPI; ID/version/max-redirection agree with MMIO; at least 16 redirections exist; every redirection reads back masked |
| 53 | `apic.hpet` | HPET is present and mapped; revision is nonzero, at least one timer, counter is 32- or 64-bit, period nonzero, main counter enabled and advancing |
| 54 | `irq.registry` | Invalid, out-of-range, NULL, and duplicate registrations fail; a test vector registers and dispatches; dispatch, handled, and EOI counters advance by exactly one; unregister requires the exact handler |
| 55 | `timer.calibration` | ACPI-PM calibration was used (not the TSC fallback); vector `0x40`, divide-by-16, frequency in 100 kHz–1 GHz, period is rounded `frequency / 100`; calibration counts are nonzero; PM timer advances; LVT is still masked |
| 56 | `timer.interrupts` | Timer starts; enabling interrupts delivers at least 10 ticks/dispatches/EOIs; handled and EOI deltas match dispatch; unhandled and spurious do not change; monotonic time advances by at least 100 ms; elapsed TSC is within 2× of the tick-derived expectation; ISR bit clears and current count stays within the period |
| 57 | `timer.monotonic` | Timer is started and at least 10 ticks have elapsed; `clock_monotonic_ns()` equals `ticks * 10 ms`; after waiting for two more ticks, ticks and monotonic time advance and dispatch/EOI counts remain equal |

### M4: application processors, IPIs, SMP synchronization, and scheduler

#### MP startup and per-CPU state

- `kernel/boot.c` requests and snapshots the Limine MP response with x2APIC
  disabled. The snapshot records the CPU count, BSP index, per-CPU LAPIC IDs,
  and whether the bootloader marked x2APIC enabled. `boot_mp_detach()` releases
  the live Limine pointers after every AP has switched to kernel-owned state.
- `kernel/smp.c:smp_init()` requires an available MP response, a CPU count of
  1–8 (`KERNEL_MAX_CPUS`), a BSP index inside that set, and a BSP LAPIC ID that
  matches the one already detected through the local APIC. It rejects a
  per-CPU layout that disagrees with the MP response.
- Each AP receives a small `struct ap_bootstrap` containing the top of its
  kernel stack, the kernel PML4 physical address, its CPU index, and its LAPIC
  ID. Limine's MP trampoline jumps to `ap_entry`, which loads the kernel CR3 and
  stack, calls `ap_main`, and never returns to the bootloader.
- `ap_main` installs per-CPU state, a per-CPU GDT/TSS/IST set, the shared IDT,
  the CPU control settings, and its local APIC. It restores the per-CPU GS base
  after the GDT reload, marks the CPU online, and parks with interrupts enabled
  and `hlt` until `smp_scheduler_ready` is published. It then calls
  `sched_ap_enter()`. AP startup has a 5-second TSC deadline; failure to bring
  every CPU online fails `smp_init()`.
- `struct percpu` is a static, page-aligned array of eight entries. The first
  member is the self pointer, and `%gs:0` always resolves to the current entry.
  Each entry holds the CPU index, LAPIC ID/version, online/timer flags, kernel
  stack top, exception nesting depth, timer and IPI counters, GDT entries and
  pointer, TSS, and dedicated boot (32 KiB), idle (32 KiB), double-fault, NMI,
  and machine-check (16 KiB each) stacks. Every stack has its own unmapped
  4 KiB guard page.
- The MP request and AP startup run before `pmm_reclaim_bootloader()`. APs
  allocate no PMM frames; `boot_mp_detach()` runs before reclamation, so no AP
  retains a pointer into bootloader memory. `ap_entry` and the AP scheduler
  entry are part of this tree, not copied bootloader code.

#### IPIs and TLB shootdown

- Four fixed IPI vectors are registered through the normal IRQ registry:
  reschedule `0xE0`, TLB `0xE1`, call `0xE2`, and ping `0xE3`. The ICR is a
  single per-CPU register pair, so `apic_send_ipi()` and
  `apic_send_ipi_all_but_self()` serialize programming it with the `ipi_lock`
  spinlock and interrupt disabling, then wait for delivery.
- Ping increments the target's per-CPU `ipi_count`. Reschedule sets the
  target's `need_resched` flag. The TLB handler flushes the local TLB and
  increments a global acknowledgement counter. The call handler executes the
  function stored in that target's single call slot in interrupt context, then
  publishes completion and clears the slot.
- `smp_call_async()` accepts one outstanding request per target CPU and rejects
  a second request rather than queueing it. `smp_call_wait()` waits up to five
  seconds for the completion flag; `smp_call_on_cpu()` is asynchronous call
  plus wait, with direct execution when the target is the current CPU.
- `smp_tlb_shootdown()` broadcasts to all other online CPUs and waits for
  `online - 1` acknowledgements under a five-second deadline, panicking on
  timeout or IPI failure. `paging_map_page()`, `paging_unmap_page()`, and
  `paging_protect_page()` flush the local TLB and then invoke the shootdown, so
  remote CPUs cannot retain a stale translation after a remap. The M4 test
  proves this by remapping one virtual address to a different frame and
  reading it from every CPU.

#### Synchronization primitives

- `include/kernel/spinlock.h` provides an atomic-exchange spinlock with relaxed
  polling and `pause`, release-store unlock, and `irqsave`/`irqrestore`
  variants. `include/kernel/atomic.h` wraps the compiler atomics used by the
  scheduler, SMP, IRQ registry, timers, and tests.
- The IRQ registry installs and clears handlers with compare-exchange, so IPI
  registration and dispatch are safe while other CPUs run. The scheduler,
  console, IPI send path, and TLB shootdown use their own locks.
- The M4 stress test runs four pinned threads, one per CPU, each performing
  2,000 locked increments; the final counter is exactly 8,000, so no update is
  lost in the recorded matrix.
- These locks are not ticket locks and provide no fairness, priority
  inheritance, or lockdep instrumentation. The heap, PMM, and slab allocators do
  not take locks and are not safe for concurrent allocation; the scheduler
  preempts only at IRQ exit, and no test allocates from two CPUs at once.

#### Scheduler

- `kernel/sched.c` implements per-CPU run queues over a fixed table of 32
  threads (`SCHED_MAX_THREADS`). Each CPU has one idle thread, adopted boot
  threads, and test/worker threads pinned at creation to one CPU.
- Each non-idle thread has a static 16 KiB stack with an unmapped guard page.
  Idle threads use the per-CPU idle stack; boot threads adopt the stack they
  are already executing on. The BSP boot context is adopted in place with
  `rsp = 0`; AP boot contexts are parked and never resumed after switching to
  idle or a queued thread.
- Scheduling is round-robin with `SCHED_QUANTUM_TICKS = 2`. A per-CPU timer
  tick decrements the running thread's quantum and sets `need_resched` only
  when another thread is queued. A reschedule IPI sets the same flag.
- Preemption happens only at IRQ exit. The timer and IPI handlers send EOI
  before invoking handlers and only record a request; `exception_dispatch()`
  decrements the per-CPU exception depth, then `sched_irq_exit()` runs
  `sched_schedule(true)`. Interrupts stay disabled through the stack switch
  and are restored from the flags saved by the resuming thread. This avoids
  switching away with the interrupt frame still live on the old stack.
- `sched_yield()` requeues the current thread and schedules; `sched_exit()`
  marks the thread finished and schedules away; `sched_enter_idle()` blocks the
  current non-idle thread and enters the per-CPU idle loop, which enables
  interrupts and halts.
- The release path calls `sched_init()`, adopts the BSP boot context in
  `sched_start()`, starts the BSP timer, publishes `smp_scheduler_ready`, sends
  reschedule IPIs to the APs, and waits up to five seconds for every online CPU
  to report an enabled scheduler. Each AP starts its own timer, parks its boot
  context, and enters the scheduler. The self-test path does the same from
  `sched.init`, after which the M4 tests create and wait for threads.
- There is no load balancing, CPU affinity change after creation, priority or
  deadline scheduling, sleep/wakeup queue, blocking wait with a timeout,
  accounting beyond counters, or migration of runnable threads. A thread can
  wait by spinning with interrupts enabled (as the tests do), not by sleeping.

#### Integration

The M4 boot order is: boot snapshot, symbol validation, CPU controls,
GDT/TSS/IDT/PIC, PMM, page tables and CR3 switch, heap, framebuffer console,
boot report, `irq_init`, ACPI discovery, APIC/HPET initialization, timer
calibration, `smp_init` and AP startup, bootloader reclamation, then self-tests
or scheduler start and idle. AP startup precedes reclamation because the
Limine MP trampoline and per-CPU initialization must complete while the MP
response is live; `boot_mp_detach()` drops those pointers before the PMM frees
bootloader ranges. Since Limine's MP trampoline adds reclaimable low memory
under UEFI, the first reclaimed frame is `0x1000` in every recorded M4
configuration, including UEFI, rather than M3's `0x87000`. The general
`pmm.reclaim` contract still passes: the first reclaimed frame is free,
outside the kernel image, and writable through the HHDM.

In the self-test build, the APs are parked with their timers masked while the
M0–M3 tests run. `sched.init` then starts the per-CPU timers and scheduler on
all four CPUs; the remaining scheduler tests run with SMP active and APs
idling or executing pinned worker threads. The release build never runs the
tests: it starts the scheduler on every CPU and idles with the LAPIC timer
running.

### M4 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 58 | `smp.online` | MP response is available and x2APIC is off; CPU count is 1–8 with a valid BSP index; `smp_cpu_count()`/`smp_online_count()` equal the MP count; the BSP's `percpu` is current and every CPU has a matching self pointer, index, and LAPIC ID; every CPU is online; the BSP timer is running and AP timers are still masked; a cross-CPU call records each CPU's own `percpu`; invalid CPU indexes fail |
| 59 | `smp.ping` | A ping IPI to every online CPU increments that CPU's delivery count by exactly one, including the local CPU path |
| 60 | `smp.call` | Synchronous calls execute on every CPU with the correct per-CPU pointer; an asynchronous call plus `smp_call_wait()` executes on a remote CPU and increments its counter a second time |
| 61 | `smp.tlb` | A page mapped with magic A is observed as A on every CPU; after unmap and remap to a different frame with magic B, every CPU observes B, proving the all-but-self TLB shootdown invalidated stale translations; the final unmap leaves the address unmapped and frames are freed |
| 62 | `sched.init` | `sched_init()`, BSP adoption, per-CPU start, and AP scheduler entry succeed; every CPU reports enabled with a current thread and a nonempty name; every CPU reports its timer started; the switch counter does not go backwards |
| 63 | `sched.thread` | A 5,000-iteration worker created on the BSP starts, runs to completion entirely on the BSP, increments its counter exactly 5,000 times, and reports finished |
| 64 | `sched.cross_cpu` | One 10,000-iteration worker per AP is created pinned to that AP; each starts, reports the expected CPU, increments its own counter exactly 10,000 times, and finishes |
| 65 | `sched.preempt` | Two CPU-bound threads created on the BSP both make progress while interrupts are enabled; the scheduler records additional preemptions and switches under the two-tick round-robin quantum; both finish |
| 66 | `sched.spinlock` | One 2,000-iteration locked-increment thread per CPU runs concurrently; the shared counter ends at exactly `cpus * 2,000` with no lost updates; all threads finish |
| 67 | `sched.ticks` | With interrupts enabled, every CPU's per-CPU timer count and scheduler tick count advance by at least two within the test deadline, proving per-CPU timer delivery and scheduler accounting on all four CPUs |

### M5: ring 3, custom syscalls, ELF64, and init

#### Separate userland and the Limine module

- `user/` is a standalone freestanding program: `entry.asm` receives the
  process stack, `start.c` calls `user_main`, and `init.c` performs the ring-3
  checks. Its own `Makefile` compiles and links it at `0x400000`; no user object
  is part of the kernel link. The only shared file is `uapi/syscall.h`, which
  defines syscall numbers, register usage, error values, and stdout/stderr
  descriptors.
- The top-level `Makefile` builds `build/<kind>/user/init.elf`, and the ISO
  target depends on it. `tools/make-iso.sh` installs it as `/boot/init.elf`,
  and `limine.conf` names `module_path: boot():/boot/init.elf`. The kernel
  command line intentionally remains `m4` because the frozen M2
  `boot.snapshot` test asserts that exact string.
- `kernel/module.c` requests the Limine module response and snapshots every
  module before `pmm_reclaim_bootloader()`. Modules are limited to eight,
  paths to 128 bytes, and each image to 16 MiB. The copies live in a static
  2 MiB arena in `.bss`, not the heap: module initialization happens before the
  frozen M2 heap/slab accounting tests, and using the heap would change their
  exact `allocated_bytes` expectations. The recorded init module is 20,008
  bytes and occupies 20,016 arena bytes after 16-byte alignment.
- `module_report()` prints the copied count, capacity, arena use, path, and
  size. `module_get(0)` is the init image consumed by the loader; no kernel
  code contains the userland program or its bytes.

#### ELF64 validation and loading

- `kernel/elf.c:elf_validate()` is a parser only. It accepts little-endian
  ELF64, `ET_EXEC`, `EM_X86_64`, version 1, a 64-byte header, and 56-byte
  program headers, with a 64-header cap. It rejects bad magic/class/data/
  version/type/machine, zero or oversized program-header counts, a table
  outside the image, and overflowed ranges.
- PT_LOAD segments are limited to eight. Each must have a nonzero memory size,
  file size no larger than memory size, an in-image file range, a
  non-overflowing virtual range, only R/W/X permission bits, and no writable-
  executable combination. Alignment, when greater than one, must be a power of
  two and congruent with the file offset. PT_LOAD page ranges may not overlap
  another segment's pages.
- The entry point must lie inside an executable PT_LOAD segment. The parser
  records only an `elf_image` description; mapping is the loader's job.
- `kernel/user.c:user_process_load()` restricts the image to
  `[0x400000, 0x7ffff00000 - 16 KiB)`, allocates a zeroed 4 KiB frame per
  segment page, copies the file-backed prefix, and maps each page with
  `PAGE_USER`. Writable segments get `PAGE_WRITE`; non-executable segments get
  `PAGE_NX`. Every page is tracked for teardown.
- A fixed 16 KiB stack is mapped at the top of the user window
  (`0x7ffff00000`), writable and NX. The loader builds `argc`, `argv[0]`, and a
  NULL terminator, with `argv[0]` copied from the module path (or `/init` for
  direct loads), and returns the initial RSP.
- `paging.c` now propagates `PAGE_USER` through newly created or shared
  intermediate page tables, so the U/S check succeeds at every level. Kernel
  mappings remain supervisor-only. In M5 there was no per-process PML4: the
  user mappings were installed in the kernel page tables, and the init thread
  shared them with the kernel. M6 replaces this with per-process address
  spaces (see the M6 section).
- Teardown unmaps every tracked virtual page after checking that its physical
  owner did not change, frees each frame, clears the page list, and marks the
  process unloaded.

#### Checked user copies

- `user_range_valid(address, length, write)` rejects non-canonical or
  out-of-window ranges, `length` overflow, unmapped pages, non-user pages,
  huge pages, and (for writes) non-writable pages. It walks every page in the
  range; zero length is valid and copies nothing.
- `copy_from_user()` and `copy_to_user()` validate the entire range before
  touching it, then wrap the memcpy in `stac`/`clac` when SMAP is enabled. A
  failed validation returns false without a fault; `syscall.write` turns that
  into `-UAPI_EFAULT`. The recorded init uses this path to prove that
  `0xdead00` is rejected without a kernel fault.
- These helpers are used by the syscall layer, stack construction, and the M5
  tests. There are no direct dereferences of user pointers in the kernel.

#### Syscall ABI and entry

- `uapi/syscall.h` defines a deliberately non-Linux ABI: `rax` carries the
  number; arguments are `rdi`, `rsi`, `rdx`, `r10`, `r8`, `r9`; the return
  value is in `rax`; negative values are `-UAPI_E*`. The five numbers are
  `write=1`, `exit=2`, `getpid=3`, `yield=4`, `gettid=5`; zero and numbers
  above five are invalid.
- `kernel/syscall.c` owns the table (`write`, `exit`, `getpid`, `yield`,
  `gettid`), per-call statistics, and the dispatcher. `write` accepts stdout
  (1) or stderr (2), validates the range, copies through a 256-byte kernel
  buffer, and writes with `console_write`; `exit` records the status and calls
  `user_exit_current()`, which never returns; `getpid` returns 1; `gettid`
  returns the scheduler thread id + 1; `yield` calls `sched_yield()`.
  Unknown numbers return `-UAPI_ENOSYS`; bad descriptors return
  `-UAPI_EBADF`; bad buffers return `-UAPI_EFAULT`.
- `syscall_init()` sets EFER.SCE, STAR (kernel CS/SS), LSTAR to
  `syscall_entry`, and FMASK to clear IF, TF, DF, AC, and NT. It reads back
  EFER and LSTAR and fails initialization if the architectural MSRs did not
  stick. The MSRs are programmed for the BSP, the only CPU that runs user code
  in this milestone.
- `kernel/arch/x86_64/usermode.asm` implements the ring-3 transition:
  `usermode_enter()` loads user data selectors, builds an `iretq` frame with
  user CS `0x23`, SS `0x1B`, and RFLAGS `0x202`, clears the general registers,
  executes `swapgs`, and enters at the ELF entry with the constructed RSP.
- `syscall_entry` executes `swapgs`, saves the user RSP at `%gs:16`, loads the
  kernel stack from `%gs:8`, builds the same 22-word frame as
  `struct exception_frame` (GPRs, vector, error code, RIP/CS/RFLAGS/RSP/SS),
  enables interrupts, and calls `syscall_dispatch()`. The dispatcher writes the
  return value into the saved `rax`, and the stub restores all registers and
  returns with `cli`, `swapgs`, and `iretq`. The push order
  was verified against `struct syscall_frame`; `syscall.copy` alone cannot
  catch a reversed frame, so the end-to-end `user.init` test is the check that
  the register frame is correct.
- Interrupts arriving from CPL3 use the same normalized exception frame. The
  assembly stub performs a conditional `swapgs` based on the saved CS. The CPL3
  fault path terminates the user process, records the vector/error/RIP/CR2,
  marks the process failed, and schedules away. That check runs before
  `exception_depth` is incremented because the abandoned frame never returns to
  decrement it; a nonzero depth would turn the next timer interrupt into a
  false nested-exception panic. The supplementary fault run exercises this
  path.

#### Init lifecycle

- `user_init()` programs the syscall MSRs and reports the user base/stack.
  `user_start_init()` loads module 0 through `user_process_load()`, creates one
  scheduler thread pinned to the BSP, and records pid 1, tid 19 in the
  recorded run (thread id 18 is the scheduler slot; tid is slot + 1).
- The user thread enters ring 3 with the current kernel stack top stored in
  `%gs:8` and `TSS.rsp0`. Both the syscall path and hardware interrupts from
  CPL3 therefore land on the same per-thread kernel stack.
- `user_process_wait()` spins with interrupts enabled until the thread is
  finished and the process marked completed, or until a TSC deadline. The
  release path waits up to 30 seconds and panics if init does not exit with
  status 0. The self-test path uses the same wait in `user.init`.
- `user_exit_current()` records the status, marks the process completed,
  updates stats, prints the exit line, and calls `sched_exit()`. The process is
  then destroyed by the test or after the release wait, unmapping its pages and
  freeing its frames.
- There is no process table, fork, exec, waitpid, signals, file descriptors
  beyond stdout/stderr, or more than one user thread. The init process shares
  the kernel PML4 and is pinned to the BSP.

#### Integration

The M5 boot order is: boot snapshot, symbol validation, CPU controls,
GDT/TSS/IDT/PIC, PMM, page tables, heap, module snapshot, framebuffer console,
boot report, `user_init` (syscall MSRs), IRQ/ACPI/APIC/timer/SMP setup,
bootloader reclamation, then either the self-test suite or scheduler startup.
The module snapshot must precede reclamation; `user_init` is early enough that
the syscall MSRs are ready before any ring-3 thread exists. In the release
build, `sched_init`/`sched_start`/`sched_start_all_cpus` run, interrupts are
enabled, `user_start_init()` launches init, `user_wait_init()` waits for status
0, and only then does the kernel print the M5 idle banner and enter the idle
loop. In the self-test build, the M0–M4 tests run first, then the M5
ELF/syscall tests; `user.init` launches the same module on the already-running
scheduler.

The frozen M2 `boot.snapshot` test requires the command line to equal `m4`; M5
therefore keeps `cmdline: m4` in `limine.conf` while adding the M5 title and
the module path. The M5 build marker and evidence identify the milestone.

### M5 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 68 | `elf.validate` | The boot module parses as ET_EXEC/x86-64 with entry `0x400000`, at least two PT_LOAD segments, at least one RX and one RW segment, no W+X segment, in-window ranges, and an entry inside an executable segment; corrupted magic, ET_REL, zero phnum, and W+X copies are rejected with non-NULL diagnostics |
| 69 | `elf.load` | A user process can be loaded without starting it: entry/data mappings are present, user, and W^X/NX-correct; the stack is writable/NX; argv[0]/argc are readable; code bytes match the module; page count is bounded; teardown unmaps every page and frees every frame |
| 70 | `syscall.copy` | Code bytes round-trip through `copy_from_user`; unmapped, kernel-space, overflowing, and non-writable destinations are rejected without faulting; a writable stack range round-trips a 64-bit value; zero-length validation succeeds |
| 71 | `syscall.table` | Exactly five syscall numbers are valid; all names are nonempty and match `write`/`exit`/`getpid`/`yield`/`gettid`; 0, 6, and `UINT64_MAX` are invalid and return `-UAPI_ENOSYS`; invalid names are NULL |
| 72 | `user.init` | The separate init module enters ring 3 at `0x400000`, prints three lines, receives pid 1, gets `-EFAULT` for an unmapped user pointer, survives 1,000 `getpid` calls and 10 yields, gets a positive tid, exits 0, and leaves `loaded>=3`, `started>=1`, `entered>=1`, `exited>=1`, `faults==0`, `rejected_user_ranges>=2`, and syscall stats `getpid>=1000`, `yields>=10`, `writes>=3`, `gettid>=1`, `exits>=1` |

### M6: per-process VMAs, demand paging, COW fork, reclaim, and swap

M6 supersedes the shared-PML4, single-process design described in the M5
sections. The M5 tests and evidence remain valid historical records; the
current kernel gives every process its own user page-table hierarchy and keeps
the M5 init program working as pid 1.

#### Per-process address spaces and scheduler CR3

- `paging_create_address_space()` allocates a zeroed PML4 and copies PML4
  entries 256–511 from the kernel root. The kernel image, HHDM, MMIO window,
  and per-CPU structures are therefore shared by every address space, while
  entries 0–255 belong to the process. `paging_destroy_address_space()` walks
  and frees the user page-table hierarchy without touching the shared kernel
  half.
- `struct sched_thread` carries `void *process` and `uint64_t cr3`. The context
  switch loads the next thread's CR3 when it differs from the current one.
  `sched_create_user()` creates a process-bound ring-3 thread, and
  `sched_release_thread()` clears the slot after reaping.
- `user_process_load()` creates a root before parsing/mapping the image.
  `user_fork_current()` creates a child root and clone; `user_process_destroy()`
  releases the root, VMAs, descriptors, and page descriptors. PIDs are assigned
  when a process starts, not when it is loaded, so the M5 test's load-only
  process does not consume pid 1 before init starts.
- Checked user copies no longer dereference the current address space. The
  helpers resolve each page through the target process's root and copy through
  the HHDM physical mapping, with SMAP `stac`/`clac`. A process can therefore be
  inspected, loaded, or forked while another process is current.

#### VMAs, `mmap`, and demand paging

- Each process has 64 `struct vm_area` entries. Areas record start/end,
  protection, flags, type (anonymous, file, image, stack), backing file and
  offset, and reference counts. `vm_map()` places fixed or automatic mappings
  in `[0x1000000000, 0x7000000000)`, rejects overlap and W+X, and coalesces
  compatible neighbours. `vm_unmap()` removes pages and splits/merges areas.
  `vm_protect()` updates VMA permissions and present PTEs while preserving COW.
- `mmap` supports anonymous and file-backed mappings, `MAP_PRIVATE` and
  `MAP_SHARED`, `MAP_FIXED`, page-aligned lengths, and the usual
  `PROT_READ/WRITE/EXEC` combinations. `munmap` and `mprotect` operate on page-
  aligned ranges. Executable+writable anonymous mappings are rejected.
- Anonymous pages and the 16 KiB user stack are demand-paged. A not-present
  fault inside a VMA allocates a zeroed managed page, records a demand fault,
  installs a user PTE with the VMA's NX/write/COW flags, and retries the access.
  ELF image segments remain eagerly loaded into anonymous VMA-backed pages so
  the frozen M5 `elf.load` and `user.init` semantics remain valid.

#### File-backed page cache and `memfd`

- A static pool of 16 `struct vm_file` objects backs in-memory files. Each file
  has a byte buffer and up to 128 cached 4 KiB pages. `memfd_create`, `read`,
  `write`, `lseek`, and `close` are implemented as M6 syscalls; descriptors
  live in a 16-entry per-process table and are inherited across `fork` with
  reference counting.
- File mappings fault cache pages into the process. Shared writable mappings
  update the cache and write back on unmap or reclaim. Private mappings start
  read-only with `PAGE_COW`; a write allocates a private frame and never changes
  the file. `vm_file_writeback()` is used by the tests and by reclaim.

#### COW fork and `waitpid`

- `fork` allocates a child process and root, copies the VMA metadata, duplicates
  the descriptor table with file references, and clones every present private
  PTE as read-only with `PAGE_COW`. Parent and child share the physical frame
  and its managed-page descriptor. Shared mappings stay writable and shared.
- A write fault on a COW PTE allocates a private copy, clears COW, restores
  write permission, decrements the old descriptor's mapcount, and flushes the
  target root. The child resumes at the same instruction and stack with a
  return value of zero; the parent receives the child PID.
- `waitpid` waits for a child, returns its exit status, reaps the process, and
  releases its address space and scheduler slot. The M6 ring-3 program performs
  two forks and two waits, including a shared-file inheritance check.

#### Managed pages, reclaim, and swap

- Up to 8,192 managed page descriptors record physical frame, owning file and
  page index, refcount, mapcount, dirty/reference state, and flags. A reverse
  lookup table maps physical frames back to descriptors. Clock reclaim clears
  reference bits on the first pass and evicts unreferenced pages on later
  passes.
- Clean file-cache pages are freed; dirty file pages are written back before
  eviction; single-mapped anonymous pages are written to swap. Multi-mapped COW
  pages are skipped because a swap slot is owned by one PTE. `vm_reclaim_pages()`
  drops the VM lock before TLB shootdown to avoid a lock/shootdown deadlock.
- A low watermark (default 32 free PMM frames) triggers reclaim before a new
  allocation. `vm.pressure` forces the watermark to `UINT64_MAX` and proves the
  next fault reclaims first, then restores the watermark.
- `swap_init()` uses an ATA PIO primary-master disk when present. The harness
  creates a fresh 16 MiB image with an 8-sector header and 4,095 4 KiB slots;
  slots are allocated from a bitmap, written in eight 512-byte sectors, and
  freed on swap-in. Without an ATA disk, a 256-page static RAM backend is used.
  `vm_swap_roundtrip_test()` and `vm.reclaim_swap` exercise the real device.

#### Integration and M6 tests

The M6 boot order adds `vm_init()` and `swap_init()` after the existing memory
and module setup. The module snapshot now copies both `/boot/init.elf` and
`/boot/m6test.elf` before reclamation. The release path starts the scheduler,
launches init as pid 1, waits for status 0, prints the M6 idle banner, and halts
in the idle threads. The self-test path runs M0–M5 first, then the ten M6 tests;
`user.m6_program` launches `m6test.elf` as pid 2 on the running scheduler.
`limine.conf` keeps `cmdline: m4` because the frozen M2 `boot.snapshot` test
requires that exact string.

### M6 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 73 | `vm.address_space` | Two processes map the same virtual address to distinct physical frames, read back only their own value, see no mapping past the page, and the current root remains the kernel root when no process is active |
| 74 | `vm.vma` | `mmap` creates one three-page VMA, `mprotect` splits it into three with the requested protections, range validation distinguishes read-only from writable, `munmap` removes and merges areas, and automatic placement is page-aligned in the mmap window |
| 75 | `vm.demand` | A fresh anonymous page is absent, the first write raises the demand-fault count and installs a present user/writable/NX PTE, data round-trips, and `mprotect` toggles write access |
| 76 | `vm.file_mapping` | A shared file mapping faults from the page cache, a shared write reaches the file after writeback, a private mapping starts COW/read-only, its write stays private, and the file is unchanged |
| 77 | `vm.cow_fork` | Clone shares physical frames with `PAGE_COW` and read-only PTEs, a parent write allocates a new frame and raises the COW count while the child keeps the old value, and a child write remains private |
| 78 | `vm.reclaim_swap` | Eight anonymous pages are written, clock reclaim swaps at least one out, the PTE carries `PAGE_SWAP` and a used slot, every value faults back in unchanged, and all slots are freed |
| 79 | `vm.pressure` | Setting the low watermark to `UINT64_MAX` forces the next fault through pressure reclaim, increments the pressure/reclaim counters, and preserves all four page values |
| 80 | `swap.device` | The harness ATA disk is present, swap is available with more than the 256-page RAM fallback, the device flag is set, and a swap round-trip test succeeds |
| 81 | `syscall.m6_table` | The ABI ends at `close=14`, exactly 14 calls are valid, the frozen M5 prefix is shorter, every name matches, and invalid numbers return `-ENOSYS` |
| 82 | `user.m6_program` | The separate `m6test.elf` runs in ring 3 as pid 2, performs mmap/mprotect/munmap, demand, shared/private memfd, two COW forks, and waitpid checks, exits 0, and updates the user/syscall statistics |


## Partial / limited

These items are real code but are deliberately not claimed as complete
features:

- **Interrupts:** the LAPIC and one I/O APIC are initialized, and every CPU
  runs a 100 Hz LAPIC timer. The legacy PIC remains fully masked and every
  I/O APIC redirection remains masked, so there are no device interrupts, MSI/
  MSI-X, interrupt routing, affinity, or bottom halves. IDT gates are
  interrupt gates, so handlers do not nest. Console output is serialized by a
  global spinlock, but the heap, PMM, slab, and most other subsystems are not
  interrupt-safe or thread-safe; no interrupt handler allocates, and the
  scheduler performs no allocation after boot. There is no deferred-work or
  IRQ-thread mechanism.
- **SMP:** application-processor startup, per-CPU state, IPIs, TLB shootdown,
  and cross-CPU calls are implemented and tested with four CPUs. The static
  limit is eight CPUs (`KERNEL_MAX_CPUS`), only four have been exercised, and
  x2APIC is deliberately unsupported: firmware that leaves it enabled makes
  APIC initialization fail. There is one outstanding `smp_call_async()` per
  target CPU; a second request is rejected rather than queued. TLB shootdowns
  are synchronous and wait for every online peer before returning.
- **Processes and user mode:** ring 3, syscall entry, an ELF64 loader, a
  16-entry process table, per-process PML4s, `fork`/`waitpid`, and a 16-entry
  descriptor table exist. There is no `exec`, signals, process groups,
  sessions, credentials, or multi-threaded process support. `fork` is supported
  only for the calling single-threaded process; there is no `clone`, `vfork`,
  `posix_spawn`, or user thread creation. `waitpid` is a spin-wait and only
  reaps the caller's direct children. PIDs are assigned when a process starts,
  and there is no PID reuse policy beyond the static pool. User processes are
  pinned to the BSP at creation even though the scheduler can switch CR3 per
  thread, so there is no SMP user execution or migration. The user image
  window is `[0x400000, 0x7ffff00000)`, the stack is a 16 KiB demand-paged
  mapping, and the loader accepts only `ET_EXEC` images with at most 8 PT_LOAD
  segments. The custom syscall ABI is not the Linux ABI. SMEP and SMAP are
  enabled, and checked copies use `stac`/`clac`; KPTI is not implemented, so
  the kernel remains mapped in the user address space.
- **Memory management:** the PMM manages only physical memory below 4 GiB
  with 4 KiB frames, fixed 128 KiB bitmaps, and a linear first-fit scan. There
  is no NUMA, memory hotplug, or frame-count scaling beyond the static bitmap.
  The HHDM covers `0..4 GiB` with 2 MiB pages plus framebuffer chunks above
  that range; it is not a general map of all physical memory. ACPI tables and
  the LAPIC/I/O APIC/HPET blocks must also be below 4 GiB; the only non-HHDM
  MMIO mapping is the fixed three-page window. Each process has a user PML4
  whose entries 256–511 share the kernel half; destroying it frees the user
  page-table hierarchy. There is no PCID/INVPCID use, KPTI, 5-level paging,
  user huge pages, page migration, `mremap`, `madvise`, `msync`, `mlock`,
  userfaultfd, or OOM killer. W^X/NX is enforced for the kernel image and for
  every loaded segment; user RX pages are non-writable, user RW pages are NX,
  and the stack is writable/NX. Guard pages exist for the main kernel stack,
  each per-CPU boot/idle/IST stack, each scheduler thread stack, and both sides
  of the heap.
- **Virtual memory and swap:** the VM layer has static limits of 64 VMAs per
  process, 16 processes, 16 files, 128 cache pages per file, and 8,192 managed
  page descriptors (32 MiB of reclaimable memory). Reclaim is a single-clock
  policy driven by a low watermark, not an LRU with per-zone balancing. File
  mappings are backed by in-memory `memfd` objects only; there is no
  filesystem-backed page cache, `msync`, writeback daemon, or persistent file.
  Swap is polling PIO on the ATA primary master only; the harness image is
  16 MiB with 4,095 slots, and the RAM fallback is 256 pages. A swap slot is
  owned by one PTE, so multi-mapped COW pages are not swapped out. There is no
  swap encryption, swap hotplug, multiple swap devices, or swap readahead.
- **Allocators:** the heap is a fixed 8 MiB first-fit free list that never
  grows and has no lock. The PMM and slab caches likewise have no concurrency
  control, so they are safe only on one CPU at a time. The VM layer has its own
  IRQ-safe spinlock, but user faults are expected on the BSP in this
  milestone. Boot-time initialization and the tests allocate from the BSP; the
  scheduler does not allocate after startup, and no interrupt handler
  allocates. The slab cache supports objects up to 2 KiB and page-aligned slab
  pages only; it has no constructors/destructors or reclaim path. Allocation
  failure returns `NULL` and records diagnostics; it does not recover memory
  from anywhere.
- **Scheduler:** kernel threads plus process-bound ring-3 threads, at most 32
  threads, pinned to the CPU chosen at creation, with static 16 KiB stacks and
  a two-tick round-robin quantum. Each thread carries its process and CR3, and
  the context switch loads a new CR3 when the address space changes. Preemption
  occurs only at IRQ exit. There is no load balancing, migration,
  priority/deadline policy, EEVDF fairness, sleep queue, blocking wait, wakeup,
  per-thread floating-point state, or address-space lifetime beyond the process
  table. The idle thread halts with interrupts enabled. The boot threads are
  adopted in place rather than created with a fresh context, which keeps their
  original stack and unwind chain. User threads are normal scheduler threads
  until they enter CPL3; syscall and fault handling then run on their kernel
  stack.
- **Boot snapshot:** fixed capacities of 512 memory-map entries and 256-byte
  strings; only the first framebuffer descriptor is copied; EDID and video
  modes are dropped. The RSDP response is copied and M3 parses ACPI tables
  through the HHDM; the table contents are not copied into the snapshot.
  Reclamation covers only `LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE` ranges.
- **Fatal-vector testing:** double fault, NMI, and machine check have IDT IST
  wiring and TSS stacks that are checked by `arch.gdt`/`arch.idt`, but they are
  not fault-injected. Only vectors 3, 6, 13, and 14 are exercised as real
  faults.
- **Exception-frame reporting:** SS:RSP are normalized only for ring-0
  exceptions that do not use an IST stack. IST exceptions and ring-3 frames
  rely on hardware-pushed SS:RSP. The ring-3 frame is exercised by the
  supplementary user-fault sanity run.
- **Unwinder:** frame-pointer-only, main kernel stack only, no ORC/DWARF, no
  IST-stack trace, no user-stack trace, and a 24-frame cap. The main stack now
  has a real guard page, but a corrupt frame pointer can still truncate the
  trace; reads are bounded but not otherwise recoverable.
- **Framebuffer:** first framebuffer only, RGB memory model only, ASCII
  0x20–0x7E only, no cursor, no double buffering, no dirty-rectangle
  optimization, and no hardware acceleration. The M6 screenshot was captured
  under QEMU BIOS/TCG; the pixel-readback tests run in all four matrix
  configurations. Serialized console output prevents character interleaving,
  but AP startup and report ordering can still vary between boots.
- **Symbols:** static linked symbols only, fixed 128 KiB table, no modules, no
  dynamic symbol resolution, and 1,913 versus 1,661 symbols depending on
  whether test objects are linked.
- **Formatter and strings:** the M0 limitations still apply: no floating
  point, `%n`, `*` width/precision, wide characters, or locale; several
  formatter conversion/narrowing paths are implemented but not directly
  tested. `strcpy`, `strlcpy`, and `strchr` are implemented but not directly
  exercised.
- **Serial:** COM1 polling only, no input, and no missing-UART detection.
  Console output is serialized by a global spinlock from M4 onward; panic
  output bypasses it. Output before `serial_init()` is dropped.
- **ACPI:** RSDP, RSDT/XSDT, FADT, MADT, and HPET are parsed and validated; at
  most 32 tables (1 MiB each) are retained, with exactly one FADT and MADT and
  at most one HPET. All ACPI tables and all ACPI-described MMIO must be below
  4 GiB. There is no AML interpreter, no MCFG/SRAT/other table consumer, no
  ACPI hotplug, no S3/S4, no ACPI interrupt/event handling, and no table
  unmap. Root and child tables stay mapped through the HHDM for the kernel
  lifetime.
- **APIC:** xAPIC only. x2APIC is unsupported; firmware that leaves x2APIC
  enabled makes APIC initialization fail rather than misprogram the interrupt
  hardware. Exactly one I/O APIC is required, and a MADT describing additional
  controllers is rejected. The parser can retain up to eight LAPIC entries;
  M4 starts every CPU in the Limine MP response, up to the eight-CPU limit.
- **MMIO:** one fixed three-page window at `0xffffe00000000000` for the LAPIC,
  I/O APIC, and HPET. There is no general `ioremap`/`vmalloc`, no per-device
  mapping API, no PAT policy beyond PCD/PWT, and no cache-coherent DMA
  management.
- **Timer and clock:** one 100 Hz LAPIC periodic timer per CPU with 10 ms
  resolution. There is no one-shot/deadline mode, TSC clocksource, HPET clock
  source, wall clock/RTC, NTP-style adjustment, high-resolution timer, or
  deadline scheduling. Each CPU keeps its own timer tick count for scheduler
  statistics; the global monotonic clock is advanced only by the BSP's count.
  The HPET is initialized but not read as a clocksource.
- **Build portability:** ISO creation depends on host-installed Limine
  12.9.6 assets, `xorriso`, `nasm`, and OVMF. Only Linux/QEMU has been
  exercised. Build timestamps make links non-reproducible.
- **Test automation:** in-kernel tests plus QEMU exit-code/marker checks.
  There are no host-side unit tests, coverage measurements, or CI runners.
- **Historical environment flake:** M1, M3, M4, M5, and M6 UEFI/KVM attempts
  stalled inside Limine before kernel entry. The M1 stall produced a 183-byte
  terminal-escape-only log; the M3 stalls ended at
  `limine: Loading executable ...`; two M4 UEFI/KVM attempts stalled the same
  way before a third passed 67/67; the first M5 UEFI/KVM attempt stalled the
  same way and the immediate retry passed 72/72; two M6 UEFI/KVM attempts
  stalled before the third passed 82/82. Immediate retries passed every time,
  and the final frozen matrices are complete. This remains an
  OVMF/QEMU/Limine boot observation, not a kernel result.

## Compatibility and provenance

This project is not Linux and does not implement the Linux ABI, Linux syscall
numbers, Linux data structures, or Linux source code. No Linux source is
copied into this tree. The x86-64 architecture, Limine boot protocol, and
general operating-system concepts are used directly; compatibility with Linux
is not claimed. The M6 syscall numbers, register convention, and error values
are this kernel's own contract in `uapi/syscall.h`, deliberately different
from Linux.

Ring-3 code must use the checked `copy_from_user`/`copy_to_user` helpers,
which resolve pages through the target process's page tables, validate ranges,
and use SMAP `stac`/`clac`, and it must not dereference user pointers directly.
The kernel follows that rule in the syscall layer, stack construction, fork,
and tests. The current user boundary has per-process address spaces, VMAs,
COW fork, and 14 syscalls, but still lacks `exec`, signals, multi-threaded
processes, KPTI, and SMP user execution. That scope is stated explicitly
rather than presented as general process isolation.

Vendored third-party material is pinned and licensed; see
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md). The Limine protocol header
is 0BSD, the framebuffer font is public domain, and host-installed Limine
binaries are build dependencies rather than vendored files.

## Stage 1–11 roadmap

The roadmap below is the target architecture in stages. Stage 1 M0, M1, M2,
M3, and M4 are complete; Stage 2 is complete; Stage 3 is complete as of M5;
Stage 4 is complete as of M6. Stages 5–11 are plans, not implemented features.

| Stage | Scope | Status |
| --- | --- | --- |
| 1 M0 | Limine boot, high-half kernel, serial diagnostics, M0 tests | **COMPLETE** |
| 1 M1 | CPU controls, GDT/TSS/IST, IDT/exceptions, PIC masking, panic/unwinder/symbols, framebuffer | **COMPLETE** |
| 1 M2 | Physical memory, kernel-owned page tables, heap/slab | **COMPLETE** |
| 1 M3 | ACPI, LAPIC/I/O APIC/HPET, IRQ dispatch, LAPIC timer, monotonic clock | **COMPLETE** |
| 2 M4 | Application processors, per-CPU state, IPIs, SMP synchronization, preemptive scheduler | **COMPLETE** |
| 2 | Stage 2 overall (M3 + M4) | **COMPLETE** |
| 3 M5 | Ring 3, custom syscalls, ELF64 loader, separate init process | **COMPLETE** |
| 3 | Stage 3 overall (M5) | **COMPLETE** |
| 4 M6 | Per-process VMAs, demand/file-backed paging, COW fork, reclaim, swap | **COMPLETE** |
| 4 | Stage 4 overall (M6) | **COMPLETE** |
| 5 | VFS and filesystems | **PLANNED** |
| 6 | PCI and device drivers | **PLANNED** |
| 7 | Networking | **PLANNED** |
| 8 | Modules, namespaces, EEVDF, tracing | **PLANNED** |
| 9 | Containers | **PLANNED** |
| 10 | Virtualization | **PLANNED** |
| 11 | Live patching and hardening | **PLANNED** |

### Stage 1 M2: physical memory, page tables, heap

Delivered:

- A 4 GiB physical frame allocator over the Limine memory map with explicit
  kernel-image, frame-0, ACPI, framebuffer, and non-usable reservations, plus
  deferred reclamation of bootloader memory after the boot snapshot and CR3
  switch.
- Kernel-owned 4-level page tables with HHDM/framebuffer mapping, kernel-image
  W^X/NX policy, a page-table walk/map/protect/unmap API, and unmapped guard
  pages below the main kernel stack and around the heap.
- A fixed 8 MiB first-fit heap with alignment and overflow checks, validation,
  accounting, exhaustion diagnostics, and stress tests, plus page-backed slab
  caches up to 2 KiB objects.
- Permission and fault tests for read-only, no-execute, supervisor-only, and
  unmapped pages, including real `#PF` probes for the stack and heap guards.

Gate evidence: `pmm.*`, `paging.*`, `heap.*`, and `slab.*` pass in all four
normal configurations (`m2-bios-tcg.log`, `m2-uefi-tcg.log`, `m2-bios-kvm.log`,
`m2-uefi-kvm.log`); `pmm.reclaim` proves the boot snapshot and a reclaimed
frame remain usable; the deliberate panic and release/idle runs are recorded
in `m2-panic-bios-tcg.log` and `m2-release-idle.log`. The exact artifacts,
hashes, and procedures are in
[`docs/evidence/stage1/m2-environment.txt`](docs/evidence/stage1/m2-environment.txt).

### Stage 1 M3: ACPI, APIC, timer

Delivered:

- Validated RSDP, RSDT/XSDT, FADT, MADT, and HPET discovery below 4 GiB, with
  exactly one FADT and MADT, at most one HPET, and up to 32 retained tables.
- A fixed three-page LAPIC/I/O APIC/HPET MMIO window, xAPIC enablement,
  exactly-one-I/O-APIC enforcement, and all I/O APIC redirections masked.
- An IRQ registry and dispatch path for vectors 32–254 with LAPIC EOI,
  spurious-vector accounting, and handlers for external interrupts.
- ACPI-PM-timer calibration of the LAPIC timer, a masked 100 Hz periodic
  timer, a monotonic 10 ms clock, real timer interrupt delivery, and a release
  idle path with the timer running.

Gate evidence: `acpi.*`, `apic.*`, `irq.registry`, and `timer.*` pass in all
four normal configurations (`m3-bios-tcg.log`, `m3-uefi-tcg.log`,
`m3-bios-kvm.log`, `m3-uefi-kvm.log`). The PIC remains masked, all I/O APIC
redirections read back masked, and the LAPIC timer is the only enabled
interrupt source. The deliberate panic and release/idle runs are recorded in
`m3-panic-bios-tcg.log` and `m3-release-idle.log`. The exact artifacts,
hashes, and procedures are in
[`docs/evidence/stage1/m3-environment.txt`](docs/evidence/stage1/m3-environment.txt).

### Stage 2: SMP and scheduling (M3 + M4; complete)

Delivered in M3: ACPI discovery, xAPIC and one I/O APIC, HPET initialization,
IRQ dispatch with LAPIC EOI, LAPIC timer calibration and 100 Hz periodic
interrupts, and a monotonic 10 ms clock.

Delivered in M4:

- Application-processor startup through the Limine MP response, per-CPU state
  addressed through `%gs:0`, per-CPU GDT/TSS/IST boot/idle stacks and guard
  pages, and x2APIC-disabled bring-up.
- Fixed reschedule, TLB, call, and ping IPI vectors; ICR serialization; an
  all-but-self TLB shootdown wired into page map/unmap/protect; synchronous and
  single-outstanding asynchronous cross-CPU calls.
- Spinlocks with IRQ-save variants, atomic helpers, CAS-based IRQ registration,
  and a console lock.
- A per-CPU round-robin scheduler with idle/boot/worker threads, pinned
  threads, early-boot context adoption, two-tick quanta, IRQ-exit preemption,
  and cross-CPU dispatch.

Gate evidence: `smp.*` and `sched.*` pass in all four normal configurations
(`m4-bios-tcg.log`, `m4-uefi-tcg.log`, `m4-bios-kvm.log`,
`m4-uefi-kvm.log`); all four report `smp: detected=4 online=4` and
`sched: scheduler active on 4 CPUs`. The deliberate panic and release/idle
runs are recorded in `m4-panic-bios-tcg.log` and `m4-release-idle.log`. The
exact artifacts, hashes, per-CPU timer values, and procedures are in
[`docs/evidence/stage1/m4-environment.txt`](docs/evidence/stage1/m4-environment.txt).
The tested behavior still excludes device interrupts, multiple processes, and
all later-stage services; those remain **PLANNED**.

### Stage 3: ring 3, syscalls, ELF, init (M5; complete)

Delivered in M5:

- A standalone userland in `user/`, built by its own Makefile against
  `uapi/syscall.h`, linked at `0x400000`, and installed as `/boot/init.elf`.
  It is not linked into the kernel and no user object or init symbol appears in
  `kernel.elf`.
- A Limine module request and a static 2 MiB module arena. Module images are
  copied before `pmm_reclaim_bootloader()`, so the init ELF survives bootloader
  reclamation without perturbing the frozen M2 heap accounting.
- ELF64 validation for `ET_EXEC`/`EM_X86_64`, at most 8 PT_LOAD segments, W^X
  rejection, range checks, and an entry-point check, plus a loader that maps
  zeroed user pages, applies RX/RW/NX permissions, builds a 16 KiB user stack
  with `argc`/`argv`, and tears every page down on exit.
- Ring-3 entry through the per-CPU GDT and TSS, an `iretq` frame with user
  CS/SS, and conditional `swapgs`; syscall entry through `syscall` with
  EFER.SCE, STAR, LSTAR, and FMASK, returning through `iretq`.
- A custom syscall table and ABI (`write`, `exit`, `getpid`, `yield`,
  `gettid`), negative `UAPI_E*` errors, per-call statistics, and a non-Linux
  register convention.
- Checked `copy_from_user`/`copy_to_user` helpers that validate every page and
  use SMAP `stac`/`clac`, with `-EFAULT` instead of a kernel fault on invalid
  pointers.
- One pinned init thread sharing the kernel PML4, a per-thread kernel stack
  used by both syscalls and interrupts, a wait-for-exit lifecycle, clean
  status-0 shutdown, and process-only termination for CPL3 faults.

Not delivered in Stage 3: per-process page tables, address-space switching,
KPTI, file descriptors beyond stdout/stderr, `fork`/`exec`/`waitpid`, signals,
and more than one process. Those remain future work.

Gate evidence: `elf.validate`, `elf.load`, `syscall.copy`, `syscall.table`,
and `user.init` pass in all four normal configurations (`m5-bios-tcg.log`,
`m5-uefi-tcg.log`, `m5-bios-kvm.log`, `m5-uefi-kvm.log`), 72/72. The ring-3
init prints three lines, receives `-EFAULT` for an unmapped pointer, performs
1,000 `getpid` calls and 10 yields, and exits 0 in every log. The deliberate
panic and release/idle runs are recorded in `m5-panic-bios-tcg.log` and
`m5-release-idle.log`; the supplementary CPL3 fault run is
`m5-user-fault-sanity.log`. The exact artifacts, hashes, userland layout, and
procedures are in
[`docs/evidence/stage1/m5-environment.txt`](docs/evidence/stage1/m5-environment.txt).

### Stage 4: VMAs, COW, reclaim, swap (M6; complete)

Delivered in M6:

- Per-process PML4s with a shared kernel high half, CR3 switching in the
  scheduler, process-bound user threads, and page-table hierarchy teardown.
- VMA tracking, `mmap`/`munmap`/`mprotect`, anonymous and file-backed
  mappings, automatic placement, demand-zero paging, and a demand-paged user
  stack.
- A `memfd`-backed page cache with shared/private mappings, COW private
  mappings, writeback, and descriptor inheritance across `fork`.
- COW `fork`, `waitpid`, a 16-entry process table, and checked user copies that
  resolve through the target process's page tables.
- Managed page descriptors, clock reclaim with reference bits, reverse
  physical lookup, dirty file writeback, pressure reclaim at a low watermark,
  and an ATA PIO swap device with swap-out/swap-in and a RAM fallback.
- Ten M6 tests plus the separate `m6test.elf` ring-3 program.

Limits: static pools (64 VMAs/process, 16 processes, 16 files, 128 cache
pages/file, 8,192 managed pages, 4,095 swap slots), one clock policy, no
`exec`/signals/threads, `memfd` only, user pinned to the BSP, and no KPTI.

Gate evidence: `vm.address_space`, `vm.vma`, `vm.demand`, `vm.file_mapping`,
`vm.cow_fork`, `vm.reclaim_swap`, `vm.pressure`, `swap.device`,
`syscall.m6_table`, and `user.m6_program` pass in all four normal
configurations (`m6-bios-tcg.log`, `m6-uefi-tcg.log`, `m6-bios-kvm.log`,
`m6-uefi-kvm.log`), 82/82. The deliberate panic and release/idle runs are
recorded in `m6-panic-bios-tcg.log` and `m6-release-idle.log`. The exact
artifacts, hashes, VM/swap diagnostics, and procedures are in
[`docs/evidence/stage1/m6-environment.txt`](docs/evidence/stage1/m6-environment.txt).

### Stage 5: VFS and filesystems

Planned deliverables:

- VFS objects (superblock, inode, dentry, file), mount points, path
  resolution, permissions, and page-cache integration.
- An initramfs/tmpfs implementation, a block-device layer, and at least one
  persistent filesystem (for example ext2 or FAT) with crash-consistency
  checks.
- File operations needed by init and containers: open/read/write/seek/
  truncate/rename/unlink, directory iteration, and `fsync`.

Exit evidence: mount/unmount, file and directory operations, permission
checks, fsck/consistency validation, and recovery tests against simulated
power loss.

### Stage 6: PCI and device drivers

Planned deliverables:

- PCI configuration via ECAM and/or legacy ports, BAR discovery, resource
  assignment, MSI/MSI-X, DMA mapping, and a driver-model core.
- Block, input, display, and network drivers, starting with virtio devices
  and a small set of emulated hardware.
- Interrupt handling, DMA safety (IOMMU where available), hotplug, and
  device error recovery.

Exit evidence: enumeration of QEMU devices, block I/O, input events, IRQ and
DMA stress, and clean driver unbind/rebind.

### Stage 7: networking

Planned deliverables:

- Ethernet, ARP, IPv4 and IPv6, ICMP, UDP, TCP, and a socket API; packet
  buffer and checksum infrastructure.
- Loopback, a virtio-net/e1000-class driver, DHCP/DNS client basics, and
  routing.
- Defensive parsing and fuzzing for malformed frames and socket state.

Exit evidence: loopback and guest/host traffic, TCP and UDP transfers,
malformed-packet fuzzing, and no crashes under network stress.

### Stage 8: modules, namespaces, EEVDF, tracing

Planned deliverables:

- Loadable modules with relocations, symbol exports, version checks,
  load/unload lifecycle, and fault isolation.
- PID, mount, network, user, UTS, and IPC namespaces.
- An EEVDF scheduler with latency/fairness accounting, plus tracing
  (tracepoints, ring buffers, counters, and a user-readable trace interface).

Exit evidence: module load/unload and symbol resolution, namespace isolation,
scheduler fairness/latency measurements, and tracing overhead/records.

### Stage 9: containers

Planned deliverables:

- Namespace composition, cgroup-style CPU/memory/I/O/PID limits, capability
  checks, seccomp-like filtering, and an overlay/chroot filesystem view.
- A container lifecycle API and isolation tests, including escape attempts.

Exit evidence: a container runs an isolated workload with enforced limits and
no host-visible escape, plus negative tests for capability and namespace
violations.

### Stage 10: virtualization

Planned deliverables:

- Intel VT-x/AMD-V detection and enablement, VMCS/VMCB management, EPT/NPT,
  vCPU scheduling, VM exits, and a small device model.
- Guest boot, isolation between guests and the host, and passthrough where
  hardware supports it.

Exit evidence: a minimal guest boots, VM exits are handled correctly, guest
isolation is tested, and host resources are reclaimed on guest exit.

### Stage 11: live patching and hardening

Planned deliverables:

- Live patching (for example an ftrace-based patch mechanism) with atomic
  activation, rollback, and safety checks.
- KASLR, W^X, guard pages, KPTI, SMEP/SMAP, CET/shadow-stack support where
  available, CFI, stack canaries, speculation mitigations, secure boot, audit,
  and lockdown policy.
- A reproducible exploit-regression suite for the hardened kernel.

Exit evidence: a patch activates without reboot and survives rollback tests;
hardening self-tests pass; known exploit regressions are blocked; the
hardening does not break the normal boot/test matrix.

## Status rules

1. **Complete** means implemented here and exercised by an executable test,
   diagnostic, or captured boot result. The test must be named and the
   evidence must be linked.
2. **Partial / limited** means code exists but a required capability,
   configuration, stress case, or safety property is missing. It is not
   counted toward a gate.
3. **Planned** means design only. No behavior, performance, compatibility, or
   security property may be inferred from a planned row.
4. Compilation, code presence, and a successful link are not implementation
   evidence.
5. A new milestone must update this file, the test inventory, the evidence
   README, and the artifact/environment record in the same change.
6. M0, M1, and M2 evidence is retained byte-for-byte. M3, M4, M5, and M6
   evidence use the `m3-`, `m4-`, `m5-`, and `m6-` prefixes, and future
   milestones must use their own prefix, so historical matrices remain
   distinguishable. No earlier prefixed file may be overwritten.
7. A milestone may complete only part of a stage. M3 completed Stage 2's
   interrupt and timekeeping portion; M4 completed its SMP and scheduler
   portion, so Stage 2 is **COMPLETE**. M5 completes Stage 3, so Stage 3 is
   **COMPLETE**. M6 completes Stage 4, so Stage 4 is **COMPLETE**; Stage 5
   remains **PLANNED**.

## Reproduce

Build the self-test kernel and ISO once:

```bash
make clean
make -j"$(nproc)" iso
```

That command also builds the separate userland at
`build/selftest/user/init.elf` and `build/selftest/user/m6test.elf` and
installs them in the ISO as `/boot/init.elf` and `/boot/m6test.elf`; no user
object is linked into the kernel.

Run the four configurations directly so they share one link. The harness
defaults to QEMU `-smp 4`; `SMP_CPUS` overrides it. Each run creates a fresh
16 MiB raw swap image and attaches it as an ATA primary-master disk on q35:

```bash
BUILD_DIR=build/selftest ISO=build/selftest/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh bios tcg
BUILD_DIR=build/selftest ISO=build/selftest/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh uefi tcg
BUILD_DIR=build/selftest ISO=build/selftest/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh bios kvm
BUILD_DIR=build/selftest ISO=build/selftest/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh uefi kvm
```

`make test` and `make test-kvm` are convenience targets. Separate `make`
invocations rebuild `build_info.o` and change the link timestamp, so use one
build plus direct harness commands when the evidence must share a build ID.

Deliberate panic:

```bash
make PANIC_TEST=1 -j"$(nproc)" iso
BUILD_DIR=build/panic-test ISO=build/panic-test/kernel.iso TIMEOUT=180 \
    tools/test-qemu.sh bios tcg panic
```

Release/idle:

```bash
make SELFTEST=0 -j"$(nproc)" iso
truncate -s 16M /tmp/opencode/m6-swap.img
timeout --foreground 90 qemu-system-x86_64 \
    -accel tcg,thread=single -cpu max -M q35 -m 512M -smp 4 \
    -display none -monitor none -serial stdio -no-reboot \
    -device isa-debug-exit,iobase=0x501,iosize=4 \
    -device piix3-ide,id=ide \
    -drive id=swap,if=none,format=raw,file=/tmp/opencode/m6-swap.img \
    -device ide-hd,drive=swap,bus=ide.0,unit=0 \
    -cdrom build/release/kernel.iso -boot order=d -net none
```

The release run is expected to time out with status 124 after printing
`M6 boot complete; ring-3 init exited status=0; VM/swap active; SMP scheduler
active on 4 CPUs, idling`. The release log should also show the two-module
snapshot, the three `init:` lines, and `user: pid=1 ... exited status=0`. The
M6 framebuffer screenshot procedure, including the QMP `screendump` call, is
documented in
[`docs/evidence/stage1/m6-environment.txt`](docs/evidence/stage1/m6-environment.txt).
The M4, M3, M2, and M1 capture procedures remain in
[`docs/evidence/stage1/m4-environment.txt`](docs/evidence/stage1/m4-environment.txt),
[`docs/evidence/stage1/m3-environment.txt`](docs/evidence/stage1/m3-environment.txt),
[`docs/evidence/stage1/m2-environment.txt`](docs/evidence/stage1/m2-environment.txt),
and
[`docs/evidence/stage1/m1-environment.txt`](docs/evidence/stage1/m1-environment.txt)
as historical evidence.

Detailed instructions are in [`docs/TESTING.md`](docs/TESTING.md). Design notes
are in [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md). Evidence is indexed in
[`docs/evidence/stage1/README.md`](docs/evidence/stage1/README.md).
