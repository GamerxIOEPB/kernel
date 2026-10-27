# x86-64 Kernel — Stage 1

A freestanding monolithic x86-64 kernel built from scratch. The current
milestone, **M3**, boots through Limine 12.9.4 under BIOS and UEFI64, owns its
physical frame allocator, 4-level page tables, heap, and slab caches, enforces
kernel W^X/NX policy and guard pages, discovers ACPI tables, brings up the
local APIC, one I/O APIC, and the HPET, dispatches external IRQ vectors, and
runs a calibrated 100 Hz LAPIC timer with a monotonic clock. It runs 57
in-kernel self-tests and drives both a serial console and a framebuffer
console.

**Status:** M0, M1, M2, and M3 are complete and tested under BIOS/UEFI64 with
QEMU TCG and KVM. Stage 2 is partial: its ACPI/APIC/timer portion is complete,
while application-processor startup and scheduling remain planned. Stages 3–11
are planned, not implemented. See [`KERNEL_STATUS.md`](KERNEL_STATUS.md) for the
living status, limitations, roadmap, and evidence.

## Quick start

Requirements: Linux x86-64, GCC, GNU ld, NASM, GNU make, QEMU, xorriso, Limine
12.9.4 host tools/assets in `/usr/bin/limine` and `/usr/share/limine`, and OVMF
at `/usr/share/edk2/x64/OVMF.4m.fd`.

```bash
make                  # build the self-test kernel
make test             # BIOS + UEFI64 under QEMU TCG
make test-kvm         # BIOS + UEFI64 under QEMU KVM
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

## What M3 actually does

- Retains the M2 boot snapshot, physical frame allocator, kernel-owned 4-level
  page tables, W^X/NX image policy, guard pages, 8 MiB heap, and slab caches.
- Loads as a high-half ELF at `0xffffffff80000000` via Limine base revision 6
  and switches to a kernel-owned 64 KiB stack with a dedicated guard page.
- Validates the ACPI RSDP, follows RSDT or XSDT, and validates the FADT, MADT,
  and HPET checksums, lengths, signatures, and physical addresses. Tables must
  be below 4 GiB; exactly one FADT and MADT and at most one HPET are required.
- Maps the LAPIC, I/O APIC, and HPET through a fixed three-page PCD/PWT/NX
  window at `0xffffe00000000000`. The legacy 8259 PIC stays remapped and fully
  masked.
- Enables the xAPIC, checks its ID against CPUID, masks every LVT entry, and
  enables the APIC through the spurious-vector register. Firmware-left-enabled
  x2APIC is rejected rather than misprogrammed.
- Requires exactly one I/O APIC, validates its version and redirection count,
  and masks every redirection, reading each one back to prove the mask.
- Initializes the HPET, validates its capabilities and period, and starts and
  observes the main counter. The HPET is not the clock source.
- Dispatches vectors 32–254 through an IRQ registry with handlers, dispatch/
  handled/unhandled/EOI/spurious counters, and LAPIC EOI. Unregistered vectors
  are counted, not treated as fatal exceptions.
- Calibrates the LAPIC timer against the ACPI PM timer at 3,579,545 Hz,
  programs divide-by-16 and a masked 100 Hz periodic timer, and starts it only
  when requested. A TSC-frequency calibration path exists in the timer driver,
  but ACPI discovery currently requires a usable PM timer and the recorded
  tests always use the PM timer.
- Provides a 10 ms monotonic clock (`timer_ticks()` and
  `clock_monotonic_ns()`), delivers real timer interrupts, and verifies that
  ticks, dispatches, EOIs, and monotonic time advance together.
- Runs 57 self-tests, including 10 M3 ACPI/APIC/IRQ/timer tests. Pass writes
  `0x10` to QEMU port `0x501` (exit 33); failure or panic writes `0x11`
  (exit 35).
- Release builds start the timer, enable interrupts, print the idle message,
  and idle in `hlt` with the LAPIC timer running.

## What M3 does not do

No SMP or application-processor startup, no IPIs, no scheduler, no device
interrupts, and no MSI/MSI-X. Every I/O APIC redirection remains masked; the
LAPIC timer is the only enabled interrupt source. The kernel runs on one
bootstrap processor.

x2APIC is unsupported. ACPI tables, the LAPIC, the I/O APIC, and the HPET must
be below 4 GiB, and exactly one I/O APIC is accepted. There is no AML
interpreter, MCFG/SRAT consumer, ACPI hotplug, or wall-clock/RTC timekeeping.

No processes, ring 3, syscalls, filesystems, networking, containers, or
virtualization. The allocator still covers only physical memory below 4 GiB,
there is one supervisor-only kernel address space, and the heap is a fixed
8 MiB. The HHDM maps `0..4 GiB` plus framebuffer chunks rather than all
physical memory. These boundaries are listed in
[`KERNEL_STATUS.md`](KERNEL_STATUS.md) and
[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

This is not Linux: it does not implement the Linux ABI or syscall interface,
and no Linux source is copied. Future user pointers must go through checked
copy helpers with SMAP handling; raw dereferences are not acceptable.

## Verification

The recorded M3 matrix is 57/57 in all four configurations:

| Firmware | Acceleration | Result |
| --- | --- | --- |
| BIOS | QEMU TCG | PASS, 57/57 |
| UEFI64 | QEMU TCG | PASS, 57/57 |
| BIOS | QEMU KVM | PASS, 57/57 |
| UEFI64 | QEMU KVM | PASS, 57/57 |

The deliberate page-fault build runs all 57 tests, then produces a structured
`#PF` panic report and the expected trace, with QEMU exit 35. The release build
reaches the idle message with the APIC timer running. Logs and the 1280×800
framebuffer screenshot are in [`docs/evidence/stage1/`](docs/evidence/stage1/).
The four normal logs share self-test build `m3-dev (2026-10-27T10:17:48Z)`;
the panic build is `10:21:28Z` and the release build is `10:21:38Z`.

Recorded self-test artifacts:

```text
ELF  990,960 bytes  sha256 d91a8153a8b433abeefef633ebdcd9f61c3565a9d39e5d13c6fecbd209302272
ISO  5,306,368 bytes  sha256 b02dc2f16f036d64a76d5003e9ae8289eb666e35ca66069b26cc1585be21cbad
```

The panic and release hashes, per-log hashes, section layout, ACPI/APIC/timer
diagnostics, and the screenshot hash are in
[`docs/evidence/stage1/m3-environment.txt`](docs/evidence/stage1/m3-environment.txt).
M0, M1, and M2 evidence remains byte-for-byte unchanged in the same directory;
the M2 matrix still records 47/47, M1 28/28, and M0 13/13.

## Documentation

- [`KERNEL_STATUS.md`](KERNEL_STATUS.md) — implemented / partial / planned
  status, M3 gate, M0–M3 test matrix, Stage 1–11 roadmap, and evidence rules.
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) — boot flow, linker layout,
  boot snapshot, PMM, page tables, heap/slab, ACPI/APIC/IRQ/timer design,
  CPU/exception design, and ownership boundaries.
- [`docs/TESTING.md`](docs/TESTING.md) — build and QEMU instructions, all 57
  test assertions, panic and framebuffer verification, and reproducibility
  notes.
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
kernel/debug/             logging, console, panic, symbols, unwinder
kernel/drivers/           framebuffer console
kernel/lib/               string/memory and formatter
kernel/tests/             in-kernel test framework, M0/M1/M2/M3 tests
kernel/boot.c             Limine requests, boot snapshot, boot report
kernel/acpi.c             RSDP/RSDT/XSDT/FADT/MADT/HPET discovery
kernel/irq.c              external IRQ registry, dispatch, stats, LAPIC EOI
kernel/linker.lds         high-half ELF layout and fixed .ksymtab reservation
third_party/limine/       pinned 0BSD Limine protocol header
third_party/fonts/        pinned public-domain 8x8 font
tools/gen-symbols.py      two-pass runtime symbol table generator
tools/make-iso.sh         hybrid ISO assembly
tools/test-qemu.sh        QEMU boot and exit-code/marker validation
```
