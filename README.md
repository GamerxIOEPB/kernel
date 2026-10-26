# x86-64 Kernel — Stage 1

A freestanding monolithic x86-64 kernel built from scratch. The current
milestone, **M0**, boots through Limine 12.9.4 under both BIOS and UEFI,
initializes a serial console, reports platform state, runs thirteen in-kernel
self-tests, and terminates QEMU with a machine-checkable pass/fail status.

**Status:** M0 complete and tested under BIOS/UEFI with QEMU TCG and KVM. See
[`KERNEL_STATUS.md`](KERNEL_STATUS.md) for the living status, limitations, and
evidence.

## Quick start

Requirements: Linux x86-64, GCC, GNU ld, NASM, GNU make, QEMU, xorriso, Limine
12.9.4 host tools/assets in `/usr/bin/limine` and `/usr/share/limine`, and OVMF
at `/usr/share/edk2/x64/OVMF.4m.fd`.

```bash
make                  # build the self-test kernel
make test             # BIOS + UEFI64 under QEMU TCG
make test-kvm         # BIOS + UEFI64 under QEMU KVM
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

## What M0 actually does

- Loads as a high-half ELF at `0xffffffff80000000` via Limine base revision 6.
- Switches to a kernel-owned 64 KiB stack in `.bss`.
- Initializes COM1 at 115200 8N1 and logs through a custom formatter.
- Validates and reports the bootloader, firmware, command line, HHDM, kernel
  addresses, active paging mode, TSC frequency, physical memory map, and ACPI
  RSDP.
- Detects CPUID vendor/brand/family/model/stepping and reports APIC/x2APIC/NX/
  SMEP/SMAP/TSC-deadline plus CR0/CR3/CR4/EFER.
- Runs 13 self-tests. Pass writes `0x10` to QEMU port `0x501` (exit 33); failure
  or panic writes `0x11` (exit 35).
- Release builds idle in `hlt` after the boot report.

## What M0 does not do

No IDT/GDT/TSS, interrupts, timer, APIC setup, physical allocator, heap, kernel
page tables, ACPI table parsing, SMP/AP startup, framebuffer console, or
userspace. The kernel still runs on Limine's page tables and bootloader-owned
resources. These boundaries are listed in
[`KERNEL_STATUS.md`](KERNEL_STATUS.md) and
[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

## Documentation

- [`KERNEL_STATUS.md`](KERNEL_STATUS.md) — implemented / partial / experimental /
  planned status and the test matrix.
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) — boot flow, memory layout,
  Limine requests, subsystem design, and ownership boundaries.
- [`docs/TESTING.md`](docs/TESTING.md) — build and QEMU instructions, test
  assertions, failure injection, and reproducibility notes.
- [`docs/evidence/stage1/`](docs/evidence/stage1/) — captured serial logs and
  environment.

## Layout

```text
include/                  freestanding C headers and kernel interfaces
kernel/arch/x86_64/       entry, serial, CPUID, QEMU exit
kernel/debug/             logging and panic
kernel/lib/               string/memory and formatter
kernel/tests/             in-kernel test framework and M0 tests
kernel/boot.c             Limine requests and boot report
kernel/acpi.c             RSDP validation
kernel/linker.lds         high-half ELF layout
third_party/limine/       pinned 0BSD Limine protocol header
tools/make-iso.sh         hybrid ISO assembly
tools/test-qemu.sh        QEMU boot and exit-code validation
```

The vendored Limine protocol header is 0BSD; its provenance and SHA-256 are in
[`third_party/limine/README.md`](third_party/limine/README.md).
