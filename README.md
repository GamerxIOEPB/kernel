# x86-64 Kernel — Stage 3 (M5)

A freestanding monolithic x86-64 kernel built from scratch. The current
milestone, **M5**, boots through Limine 12.9.4 under BIOS and UEFI64, owns its
physical frame allocator, 4-level page tables, heap, and slab caches, enforces
W^X/NX policy and guard pages, discovers ACPI tables, brings up the local APIC,
one I/O APIC, and the HPET, dispatches external IRQ vectors, and runs a
calibrated 100 Hz LAPIC timer on every CPU. It starts the application
processors through Limine MP, installs per-CPU state, sends IPIs, performs TLB
shootdowns, and runs a per-CPU preemptive round-robin scheduler. It also loads
a separate userland ELF from a Limine module, enters ring 3, services a custom
syscall ABI, and reaps the init process. It runs 72 in-kernel self-tests and
drives both a serial console and a framebuffer console.

**Status:** M0, M1, M2, M3, M4, and M5 are complete and tested under
BIOS/UEFI64 with QEMU TCG and KVM, using four emulated CPUs. Stages 1–3 are
complete. Stages 4–11 are planned, not implemented. See
[`KERNEL_STATUS.md`](KERNEL_STATUS.md) for the living status, limitations,
roadmap, and evidence.

The userland is genuinely separate: `user/` has its own Makefile and links a
freestanding `init.elf`, the kernel consumes it as a Limine module, and no
user object or init symbol is linked into `kernel.elf`. The only shared
interface is the deliberately small, non-Linux ABI in `uapi/syscall.h`.

## Quick start

Requirements: Linux x86-64, GCC, GNU ld, NASM, GNU make, QEMU, xorriso, Limine
12.9.4 host tools/assets in `/usr/bin/limine` and `/usr/share/limine`, and OVMF
at `/usr/share/edk2/x64/OVMF.4m.fd`.

```bash
make                  # build the self-test kernel
make test             # BIOS + UEFI64 under QEMU TCG, -smp 4
make test-kvm         # BIOS + UEFI64 under QEMU KVM, -smp 4
make test-panic       # deliberate page-fault panic path
make inspect          # ELF layout, Limine requests, symbols
```

Artifacts:

```text
build/selftest/kernel.elf
build/selftest/kernel.iso
build/selftest/user/init.elf
build/selftest/logs/{bios,uefi}-{tcg,kvm}.log
```

For a release/idle kernel with no test code:

```bash
make SELFTEST=0
make SELFTEST=0 iso
```

The QEMU harness defaults to `-smp 4`; set `SMP_CPUS` to override it.

## What M5 actually does

- Retains the M0–M4 boot snapshot, physical frame allocator, kernel-owned
  4-level page tables, W^X/NX image policy, guard pages, 8 MiB heap, slab
  caches, ACPI discovery, APIC/HPET setup, IRQ dispatch, LAPIC timer, SMP
  bring-up, IPIs, and preemptive scheduler.
- Loads as a high-half ELF at `0xffffffff80000000` via Limine base revision 6
  and switches to a kernel-owned stack with a dedicated guard page.
- Validates the ACPI RSDP, follows RSDT or XSDT, and validates the FADT, MADT,
  and HPET checksums, lengths, signatures, and physical addresses. Tables must
  be below 4 GiB; exactly one FADT and MADT and at most one HPET are required.
- Maps the LAPIC, I/O APIC, and HPET through a fixed three-page PCD/PWT/NX
  window at `0xffffe00000000000`. The legacy 8259 PIC stays remapped and fully
  masked; every I/O APIC redirection remains masked.
- Requests the Limine MP response with x2APIC disabled, validates it, and
  starts every listed AP through the Limine trampoline before bootloader memory
  is reclaimed. Each AP installs its own GDT/TSS/IST set, `%gs`-based per-CPU
  state, kernel stack, and local APIC, then reports online.
- Gives each CPU 32 KiB boot and idle stacks plus 16 KiB double-fault, NMI, and
  machine-check stacks, all with unmapped guard pages.
- Provides four IPIs: reschedule `0xE0`, TLB `0xE1`, call `0xE2`, and ping
  `0xE3`. The ICR is serialized by a spinlock. Cross-CPU calls run a function
  on a target CPU; page map/unmap/protect trigger an all-but-self TLB
  shootdown and wait for every acknowledgement.
- Provides atomic-exchange spinlocks with IRQ-save variants, atomic helpers,
  CAS-based IRQ registration, and a global console lock.
- Runs a per-CPU round-robin scheduler with `SCHED_QUANTUM_TICKS = 2`, idle and
  boot threads, pinned worker threads, static 16 KiB stacks with guard pages,
  cross-CPU dispatch, and preemption only at IRQ exit after EOI and exception
  depth unwind.
- Starts a 100 Hz LAPIC timer on every CPU. The BSP's per-CPU count advances
  the global 10 ms monotonic clock; every CPU's count feeds scheduler tick
  statistics.
- Requests the Limine module response and snapshots every module into a static
  2 MiB kernel arena before `pmm_reclaim_bootloader()`. The init ELF is
  installed as `/boot/init.elf`; using an arena instead of the heap keeps the
  frozen M2 heap/slab accounting tests exact. The recorded module is 20,008
  bytes and occupies 20,016 arena bytes.
- Builds the userland from `user/` with its own Makefile and a shared
  `uapi/syscall.h` ABI. There is no user object in the kernel link: `user_main`,
  `user_start_c`, and `init_data_marker` exist only in `init.elf`.
- Validates and loads ELF64 `ET_EXEC`/`EM_X86_64` images at `0x400000`:
  at most 8 PT_LOAD segments, in-window file/memory ranges, no W+X, at least
  one RX and one RW segment, and an entry point inside executable code. Each
  page is zeroed, file-backed, tracked for teardown, and mapped RX or RW/NX.
- Builds a fixed 16 KiB user stack at `0x7ffff00000` with `argc`/`argv` and a
  NULL terminator, and tears down every mapped page and frame on exit.
- Enters ring 3 through the per-CPU GDT/TSS and an `iretq` frame, with
  conditional `swapgs`. `syscall` entry uses EFER.SCE, STAR, LSTAR, and FMASK,
  builds the same normalized frame as exceptions, dispatches, and returns with
  `iretq`.
- Implements a custom non-Linux ABI: `rax` carries the number; arguments use
  `rdi`, `rsi`, `rdx`, `r10`, `r8`, `r9`; negative returns are `-UAPI_E*`.
  The five syscalls are `write=1`, `exit=2`, `getpid=3`, `yield=4`, and
  `gettid=5`; unknown numbers return `-ENOSYS`.
- Provides checked user copies that validate every page, reject unmapped,
  kernel, overflowing, and non-writable ranges, and use `stac`/`clac` around
  SMAP-protected copies. Invalid pointers become `-EFAULT`, not kernel faults.
- Launches one init thread pinned to the BSP, sharing the kernel PML4, and
  waits for it to exit. The recorded init prints three lines, receives
  `-EFAULT` for `0xdead00`, performs 1,000 `getpid` calls and 10 yields, reads
  a positive tid, and exits 0. CPL3 faults terminate only that process.
- Runs 72 self-tests, including 5 M5 ELF/syscall/ring-3 tests. Pass writes
  `0x10` to QEMU port `0x501` (exit 33); failure or panic writes `0x11`
  (exit 35).
- Release builds start the scheduler on all four CPUs, enable interrupts,
  launch the same separate init module, wait for status 0, print
  `M5 boot complete; ring-3 init exited status=0; SMP scheduler active on 4
  CPUs, idling`, and halt in the idle threads with the LAPIC timers running.

## What M5 does not do

No device interrupts, MSI/MSI-X, I/O APIC routing, or interrupt affinity.
Every I/O APIC redirection remains masked; the LAPIC timers and IPIs are the
only enabled interrupt sources. x2APIC is unsupported, exactly one I/O APIC is
accepted, and the static CPU limit is eight (four tested). ACPI tables, the
LAPIC, the I/O APIC, and the HPET must be below 4 GiB.

No process table, second process, `fork`/`exec`/`waitpid`, signals, file
descriptors beyond stdout/stderr, filesystems, networking, containers, or
virtualization. Ring 3 is one pinned init thread sharing the kernel PML4; there
are no per-process page tables, address-space switching, KPTI, demand paging,
COW, or user execution on APs. The scheduler still has no load balancing,
migration, priorities, sleep/wakeup queues, or blocking waits; at most 32
threads exist, each pinned to one CPU. Only one outstanding `smp_call_async()`
per target CPU is supported. The allocator still covers only physical memory
below 4 GiB; the heap, PMM, and slab caches are not safe for concurrent
allocation; and the HHDM maps `0..4 GiB` plus framebuffer chunks rather than
all physical memory. These boundaries are listed in
[`KERNEL_STATUS.md`](KERNEL_STATUS.md) and
[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

This is not Linux: it does not implement the Linux ABI, Linux syscall numbers,
or the Linux syscall interface, and no Linux source is copied. User pointers
must go through the checked copy helpers with SMAP handling; raw dereferences
are not acceptable. The current ABI is this kernel's own contract in
`uapi/syscall.h`.

## Verification

The recorded M5 matrix is 72/72 in all four configurations, each with
`-smp 4`:

| Firmware | Acceleration | Result |
| --- | --- | --- |
| BIOS | QEMU TCG | PASS, 72/72 |
| UEFI64 | QEMU TCG | PASS, 72/72 |
| BIOS | QEMU KVM | PASS, 72/72 |
| UEFI64 | QEMU KVM | PASS, 72/72 |

Every positive log reports `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`, `module: copied=1`, the three `init:`
lines, `user: pid=1 tid=19 exited status=0`, and `[TEST] exit: PASS`. The
deliberate page-fault build runs all 72 tests, then produces a structured
`#PF` panic report and resolved trace, with QEMU exit 35. The release build
launches the same separate init module, waits for status 0, then reaches the
M5 idle message with the timers and scheduler running on all four CPUs. A
supplementary throwaway-init run intentionally faults at CPL3 and confirms
that the process is terminated without a kernel panic (71/72, with the expected
`user.init` failure, exit 35). Logs, the fault sanity run, and the 1280×800
framebuffer screenshot are in
[`docs/evidence/stage1/`](docs/evidence/stage1/). The four normal logs share
self-test build `m5-dev (2026-10-27T12:37:08Z)`; the panic build is
`12:42:02Z` and the release build is `12:42:17Z`.

Recorded self-test artifacts:

```text
kernel.elf  5,149,056 bytes  sha256 1efb168e99825264850a8f4eab01eec7457596c7a5e21ed524d5dea87526d5e8
kernel.iso  9,486,336 bytes  sha256 e211ebc53e0d1d728cc5159beb7a8c2bc2ddb7a8bb362c9840205e0f443c482a
init.elf       20,008 bytes  sha256 0aaf04f169a10559c485ef1acbbb25080fe664e25ba765019130c090f0d2784b
```

The panic and release hashes, per-log hashes, section layout, module/userland
layout, ring-3 diagnostics, syscall statistics, per-CPU timer values, PMM
counts, and the screenshot hash are in
[`docs/evidence/stage1/m5-environment.txt`](docs/evidence/stage1/m5-environment.txt).
M0, M1, M2, M3, and M4 evidence remains byte-for-byte unchanged in the same
directory; the M4 matrix still records 67/67, M3 57/57, M2 47/47, M1 28/28,
and M0 13/13.

## Documentation

- [`KERNEL_STATUS.md`](KERNEL_STATUS.md) — implemented / partial / planned
  status, M5 and retained M4/M3/M2/M1 gates, M0–M5 test matrix, Stage 1–11
  roadmap, and evidence rules.
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) — boot flow, linker layout,
  boot snapshot, PMM, page tables, heap/slab, ACPI/APIC/IRQ/timer design,
  SMP/per-CPU/IPI/scheduler design, module snapshot, ELF loader, ring-3 and
  syscall design, CPU/exception design, and ownership boundaries.
- [`docs/TESTING.md`](docs/TESTING.md) — build and QEMU instructions, all 72
  test assertions, `-smp 4` procedures, panic, release, ring-3 fault, and
  framebuffer verification, and reproducibility notes.
- [`docs/evidence/stage1/`](docs/evidence/stage1/) — captured serial logs,
  environment records, hashes, and framebuffer screenshots.
- [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) — vendored Limine header
  and font provenance/licensing.

## Layout

```text
include/                  freestanding C headers and kernel interfaces
uapi/                     shared syscall ABI used by kernel and userland
user/                     separate freestanding userland: entry, start, init,
                          userlib, linker script, and its own Makefile
kernel/arch/x86_64/       entry, serial, CPUID/MSR, GDT/TSS, IDT/stubs,
                          exceptions, syscall/ring-3 entry, PIC, APIC,
                          timer, paging, QEMU exit
kernel/mm/                physical frame allocator, heap, slab
kernel/debug/             logging, console lock, panic, symbols, unwinder
kernel/drivers/           framebuffer console
kernel/lib/               string/memory and formatter
kernel/tests/             in-kernel test framework, M0–M5 tests
kernel/boot.c             Limine requests, boot snapshot, MP snapshot, report
kernel/acpi.c             RSDP/RSDT/XSDT/FADT/MADT/HPET discovery
kernel/irq.c              external IRQ registry, dispatch, stats, LAPIC EOI
kernel/smp.c              AP startup, IPIs, cross-CPU calls, TLB shootdown
kernel/percpu.c           per-CPU state, GS base, stack layout
kernel/sched.c            per-CPU run queues, context switch, preemption
kernel/module.c           Limine module snapshot into a static arena
kernel/elf.c              ELF64 validation
kernel/user.c             user mappings, stack, checked copies, init lifecycle
kernel/syscall.c          syscall table, handlers, MSR setup, statistics
kernel/linker.lds         high-half ELF layout and fixed .ksymtab reservation
third_party/limine/       pinned 0BSD Limine protocol header
third_party/fonts/        pinned public-domain 8x8 font
tools/gen-symbols.py      two-pass runtime symbol table generator
tools/make-iso.sh         hybrid ISO assembly
tools/test-qemu.sh        QEMU boot and exit-code/marker validation
```
