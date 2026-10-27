# x86-64 Kernel — Stage 1

A freestanding monolithic x86-64 kernel built from scratch. The current
milestone, **M1**, boots through Limine 12.9.4 under BIOS and UEFI64, takes
ownership of the GDT/TSS and IDT, handles CPU exceptions with structured
diagnostics, masks the legacy PIC, runs 28 in-kernel self-tests, and drives
both a serial console and a framebuffer console.

**Status:** M0 and M1 complete and tested under BIOS/UEFI with QEMU TCG and
KVM. Stage 1 M2 (physical memory, page tables, heap) and Stages 2–11 are
planned, not implemented. See [`KERNEL_STATUS.md`](KERNEL_STATUS.md) for the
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

## What M1 actually does

- Loads as a high-half ELF at `0xffffffff80000000` via Limine base revision 6.
- Switches to a kernel-owned 64 KiB stack in `.bss`.
- Initializes COM1 at 115200 8N1 and logs through a custom formatter.
- Validates and reports the bootloader, firmware, command line (`m1`), HHDM,
  kernel addresses, active 4-level paging mode, TSC frequency, physical
  memory map, ACPI RSDP, and the Limine framebuffer.
- Detects CPUID vendor/brand/family/model/stepping and reports APIC/x2APIC/NX/
  SMEP/SMAP/TSC-deadline plus CR0/CR3/CR4/EFER.
- Enables EFER.NXE, CR0.WP, and CR4.PGE/SMEP/SMAP when the CPU reports support,
  with readback checks.
- Installs a 7-entry GDT, a 104-byte TSS, a 64 KiB main stack, and separate
  16 KiB IST stacks for double fault, NMI, and machine check.
- Installs a 256-entry IDT with 256 assembly stubs, correct error-code handling
  for vectors 0–31, and IST wiring for vectors 8, 2, and 18.
- Handles real `int3`, `#UD`, `#GP`, and `#PF` exceptions with structured
  register, fault-address, page-fault-flag, and stack-trace output.
- Remaps the 8259 PIC to `0x20`/`0x28` and masks every IRQ. Interrupts remain
  disabled; there is no APIC, timer, or device interrupt path yet.
- Uses a frame-pointer unwinder on the main kernel stack and a generated,
  fixed-size runtime symbol table (449 symbols in self-test builds).
- Initializes a framebuffer console with the vendored public-domain 8×8 font;
  at 1280×800 it renders an 80×50 text grid and scrolls.
- Runs 28 self-tests. Pass writes `0x10` to QEMU port `0x501` (exit 33);
  failure or panic writes `0x11` (exit 35).
- Release builds print the diagnostics and idle in `hlt` with no test code.

## What M1 does not do

No SMP or AP startup, no APIC/IOAPIC, no timer, no device interrupts, no
processes, no ring 3, no syscalls, no physical page allocator, no heap, no
kernel-owned page tables, no filesystems, no networking, and no containers or
virtualization. Limine still owns the page tables and HHDM. The kernel runs on
one bootstrap processor with interrupts disabled. These boundaries are listed
in [`KERNEL_STATUS.md`](KERNEL_STATUS.md) and
[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

This is not Linux: it does not implement the Linux ABI or syscall interface,
and no Linux source is copied. Future user pointers must go through checked
copy helpers with SMAP handling; raw dereferences are not acceptable.

## Verification

The recorded M1 matrix is 28/28 in all four configurations:

| Firmware | Acceleration | Result |
| --- | --- | --- |
| BIOS | QEMU TCG | PASS, 28/28 |
| UEFI64 | QEMU TCG | PASS, 28/28 |
| BIOS | QEMU KVM | PASS, 28/28 |
| UEFI64 | QEMU KVM | PASS, 28/28 |

The deliberate page-fault build produces a structured `#PF` panic report and
the expected trace, with QEMU exit 35; the release build reaches the idle
message. Logs and the 1280×800 framebuffer screenshot are in
[`docs/evidence/stage1/`](docs/evidence/stage1/). The four normal logs share
self-test build `m1-dev (2026-10-26T18:57:29Z)`; the panic build is
`18:58:06Z` and the release build is `18:59:22Z`.

Recorded self-test artifacts:

```text
ELF  425,320 bytes  sha256 1909d6e6f2cdaee5331f4fa0b1670905f57e3da34185cbef6b9008bd4e4821a5
ISO  4,741,120 bytes  sha256 ef44f2a8fa6728f1e07c485c196f660bf48cae205b1668cdb12029853a4ed61c
```

The panic and release hashes, per-log hashes, and the screenshot hash are in
[`docs/evidence/stage1/m1-environment.txt`](docs/evidence/stage1/m1-environment.txt).

## Documentation

- [`KERNEL_STATUS.md`](KERNEL_STATUS.md) — implemented / partial / planned
  status, M1 gate, Stage 1–11 roadmap, and test matrix.
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) — boot flow, memory layout,
  CPU/GDT/TSS/IDT design, exception path, unwinder, framebuffer, and ownership
  boundaries.
- [`docs/TESTING.md`](docs/TESTING.md) — build and QEMU instructions, all 28
  test assertions, panic and framebuffer verification, and reproducibility
  notes.
- [`docs/evidence/stage1/`](docs/evidence/stage1/) — captured serial logs,
  environment, hashes, and framebuffer screenshot.
- [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) — vendored Limine header
  and font provenance/licensing.

## Layout

```text
include/                  freestanding C headers and kernel interfaces
kernel/arch/x86_64/       entry, serial, CPUID/MSR, GDT/TSS, IDT/stubs,
                          exceptions, PIC, QEMU exit
kernel/debug/             logging, console, panic, symbols, unwinder
kernel/drivers/           framebuffer console
kernel/lib/               string/memory and formatter
kernel/tests/             in-kernel test framework, M0 and M1 tests
kernel/boot.c             Limine requests and boot report
kernel/acpi.c             RSDP validation
kernel/linker.lds         high-half ELF layout and fixed .ksymtab reservation
third_party/limine/       pinned 0BSD Limine protocol header
third_party/fonts/        pinned public-domain 8x8 font
tools/gen-symbols.py      two-pass runtime symbol table generator
tools/make-iso.sh         hybrid ISO assembly
tools/test-qemu.sh        QEMU boot and exit-code/marker validation
```
