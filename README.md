# x86-64 Kernel — Stage 1

A freestanding monolithic x86-64 kernel built from scratch. The current
milestone, **M4**, boots through Limine 12.9.4 under BIOS and UEFI64, owns its
physical frame allocator, 4-level page tables, heap, and slab caches, enforces
kernel W^X/NX policy and guard pages, discovers ACPI tables, brings up the
local APIC, one I/O APIC, and the HPET, dispatches external IRQ vectors, and
runs a calibrated 100 Hz LAPIC timer on every CPU. It starts the application
processors through Limine MP, installs per-CPU state, sends IPIs, performs TLB
shootdowns, and runs a per-CPU preemptive round-robin scheduler. It runs 67
in-kernel self-tests and drives both a serial console and a framebuffer
console.

**Status:** M0, M1, M2, M3, and M4 are complete and tested under BIOS/UEFI64
with QEMU TCG and KVM, using four emulated CPUs. Stage 2 is complete.
Stages 3–11 are planned, not implemented. See
[`KERNEL_STATUS.md`](KERNEL_STATUS.md) for the living status, limitations,
roadmap, and evidence.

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
build/selftest/logs/{bios,uefi}-{tcg,kvm}.log
```

For a release/idle kernel with no test code:

```bash
make SELFTEST=0
make SELFTEST=0 iso
```

The QEMU harness defaults to `-smp 4`; set `SMP_CPUS` to override it.

## What M4 actually does

- Retains the M0–M3 boot snapshot, physical frame allocator, kernel-owned
  4-level page tables, W^X/NX image policy, guard pages, 8 MiB heap, slab
  caches, ACPI discovery, APIC/HPET setup, IRQ dispatch, and LAPIC timer.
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
- Runs 67 self-tests, including 10 M4 SMP/scheduler tests. Pass writes `0x10`
  to QEMU port `0x501` (exit 33); failure or panic writes `0x11` (exit 35).
- Release builds start the scheduler on all four CPUs, enable interrupts,
  print `M4 boot complete; SMP scheduler active on 4 CPUs, idling`, and halt in
  the idle threads with the LAPIC timers running.

## What M4 does not do

No device interrupts, MSI/MSI-X, I/O APIC routing, or interrupt affinity.
Every I/O APIC redirection remains masked; the LAPIC timers and IPIs are the
only enabled interrupt sources. x2APIC is unsupported, exactly one I/O APIC is
accepted, and the static CPU limit is eight (four tested). ACPI tables, the
LAPIC, the I/O APIC, and the HPET must be below 4 GiB.

No processes, ring 3, syscalls, ELF loader, filesystems, networking,
containers, or virtualization. The scheduler manages kernel threads only and
has no load balancing, migration, priorities, sleep/wakeup queues, or blocking
waits. At most 32 threads exist, each pinned to one CPU. Only one outstanding
`smp_call_async()` per target CPU is supported. The allocator still covers only
physical memory below 4 GiB; there is one supervisor-only kernel address space;
the heap, PMM, and slab caches are not safe for concurrent allocation; and the
HHDM maps `0..4 GiB` plus framebuffer chunks rather than all physical memory.
The TSS `rsp0` field is not yet usable from ring 3 because no privilege
transition exists. These boundaries are listed in
[`KERNEL_STATUS.md`](KERNEL_STATUS.md) and
[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

This is not Linux: it does not implement the Linux ABI or syscall interface,
and no Linux source is copied. Future user pointers must go through checked
copy helpers with SMAP handling; raw dereferences are not acceptable.

## Verification

The recorded M4 matrix is 67/67 in all four configurations, each with
`-smp 4`:

| Firmware | Acceleration | Result |
| --- | --- | --- |
| BIOS | QEMU TCG | PASS, 67/67 |
| UEFI64 | QEMU TCG | PASS, 67/67 |
| BIOS | QEMU KVM | PASS, 67/67 |
| UEFI64 | QEMU KVM | PASS, 67/67 |

Every positive log reports `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`, and `[TEST] exit: PASS`. The deliberate
page-fault build runs all 67 tests, then produces a structured `#PF` panic
report and resolved trace, with QEMU exit 35. The release build reaches the
SMP idle message with the timers and scheduler running on all four CPUs. Logs
and the 1280×800 framebuffer screenshot are in
[`docs/evidence/stage1/`](docs/evidence/stage1/). The four normal logs share
self-test build `m4-dev (2026-10-27T11:51:31Z)`; the panic build is
`11:52:54Z` and the release build is `11:53:12Z`.

Recorded self-test artifacts:

```text
ELF  2,881,784 bytes  sha256 611944ed7d315bf5c8968d6902f2cbe0c5f6e191cb7a708729e1aab3a2f05c51
ISO  7,198,720 bytes  sha256 021795e3d23850357c2257715b43f34a12a14bcfb39ed0f28a004da20074f061
```

The panic and release hashes, per-log hashes, section layout, SMP/scheduler
diagnostics, per-CPU timer values, PMM counts, and the screenshot hash are in
[`docs/evidence/stage1/m4-environment.txt`](docs/evidence/stage1/m4-environment.txt).
M0, M1, M2, and M3 evidence remains byte-for-byte unchanged in the same
directory; the M3 matrix still records 57/57, M2 47/47, M1 28/28, and M0 13/13.

## Documentation

- [`KERNEL_STATUS.md`](KERNEL_STATUS.md) — implemented / partial / planned
  status, M4 and retained M3/M2/M1 gates, M0–M4 test matrix, Stage 1–11
  roadmap, and evidence rules.
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) — boot flow, linker layout,
  boot snapshot, PMM, page tables, heap/slab, ACPI/APIC/IRQ/timer design,
  SMP/per-CPU/IPI/scheduler design, CPU/exception design, and ownership
  boundaries.
- [`docs/TESTING.md`](docs/TESTING.md) — build and QEMU instructions, all 67
  test assertions, `-smp 4` procedures, panic, release, and framebuffer
  verification, and reproducibility notes.
- [`docs/evidence/stage1/`](docs/evidence/stage1/) — captured serial logs,
  environment records, hashes, and framebuffer screenshots.
- [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) — vendored Limine header
  and font provenance/licensing.

## Layout

```text
include/                  freestanding C headers and kernel interfaces
kernel/arch/x86_64/       entry, serial, CPUID/MSR, GDT/TSS, IDT/stubs,
                          exceptions, PIC, APIC, timer, paging, QEMU exit
kernel/mm/                physical frame allocator, heap, slab
kernel/debug/             logging, console lock, panic, symbols, unwinder
kernel/drivers/           framebuffer console
kernel/lib/               string/memory and formatter
kernel/tests/             in-kernel test framework, M0–M4 tests
kernel/boot.c             Limine requests, boot snapshot, MP snapshot, report
kernel/acpi.c             RSDP/RSDT/XSDT/FADT/MADT/HPET discovery
kernel/irq.c              external IRQ registry, dispatch, stats, LAPIC EOI
kernel/smp.c              AP startup, IPIs, cross-CPU calls, TLB shootdown
kernel/percpu.c           per-CPU state, GS base, stack layout
kernel/sched.c            per-CPU run queues, context switch, preemption
kernel/linker.lds         high-half ELF layout and fixed .ksymtab reservation
third_party/limine/       pinned 0BSD Limine protocol header
third_party/fonts/        pinned public-domain 8x8 font
tools/gen-symbols.py      two-pass runtime symbol table generator
tools/make-iso.sh         hybrid ISO assembly
tools/test-qemu.sh        QEMU boot and exit-code/marker validation
```
