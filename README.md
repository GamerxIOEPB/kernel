# x86-64 Kernel — Stage 1

A freestanding monolithic x86-64 kernel built from scratch. The current
milestone, **M2**, boots through Limine 12.9.4 under BIOS and UEFI64, owns its
physical frame allocator, 4-level page tables, heap, and slab caches, enforces
kernel W^X/NX policy and guard pages, runs 47 in-kernel self-tests, and drives
both a serial console and a framebuffer console.

**Status:** M0, M1, and M2 are complete and tested under BIOS/UEFI64 with QEMU
TCG and KVM. Stages 2–11 are planned, not implemented. See
[`KERNEL_STATUS.md`](KERNEL_STATUS.md) for the living status, limitations,
roadmap, and evidence.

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

## What M2 actually does

- Loads as a high-half ELF at `0xffffffff80000000` via Limine base revision 6
  and switches to a kernel-owned 64 KiB stack with a dedicated guard page.
- Snapshots every bootloader-owned value the kernel needs into `.bss` before
  allocator or page-table work, then clears the live Limine response pointers so
  stale accesses fail instead of becoming use-after-free.
- Manages physical memory below 4 GiB with 4 KiB frames, two static 128 KiB
  bitmaps, explicit kernel/frame-0/ACPI/framebuffer/non-usable reservations,
  and deferred reclamation of bootloader-reclaimable ranges.
- Builds kernel-owned 4-level page tables: a `0..4 GiB` HHDM made of 2 MiB
  RW/NX pages, framebuffer cache-disable mappings, and 4 KiB kernel-image
  mappings with RX text, read-only NX rodata, and RW NX data/BSS.
- Unmaps the page below `kernel_stack_bottom` and both heap guards, then proves
  the guards with real not-present page faults.
- Provides an 8 MiB first-fit heap at `0xffffc00000000000` with splitting,
  coalescing, aligned allocations, overflow checks, validation, accounting, and
  exhaustion diagnostics.
- Provides page-backed slab caches up to 2 KiB objects on top of the heap.
- Runs 47 self-tests, including 256-frame PMM stress, 128-block heap stress,
  80-object slab growth, read-only/NX/guard fault probes, and post-reclaim
  snapshot/HHDM access. Pass writes `0x10` to QEMU port `0x501` (exit 33);
  failure or panic writes `0x11` (exit 35).
- Release builds print the diagnostics, reclaim bootloader memory, and idle in
  `hlt` with no test code.

## What M2 does not do

No SMP or AP startup, no APIC/IOAPIC, no timer, no device interrupts, no
processes, no ring 3, no syscalls, no filesystems, no networking, and no
containers or virtualization. The kernel runs on one bootstrap processor with
interrupts disabled.

The allocator covers only physical memory below 4 GiB. There is one
supervisor-only kernel address space, no demand paging, COW, swap, or
per-process page tables, and the heap is a fixed 8 MiB. The HHDM maps
`0..4 GiB` plus framebuffer chunks rather than all physical memory. These
boundaries are listed in [`KERNEL_STATUS.md`](KERNEL_STATUS.md) and
[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

This is not Linux: it does not implement the Linux ABI or syscall interface,
and no Linux source is copied. Future user pointers must go through checked
copy helpers with SMAP handling; raw dereferences are not acceptable.

## Verification

The recorded M2 matrix is 47/47 in all four configurations:

| Firmware | Acceleration | Result |
| --- | --- | --- |
| BIOS | QEMU TCG | PASS, 47/47 |
| UEFI64 | QEMU TCG | PASS, 47/47 |
| BIOS | QEMU KVM | PASS, 47/47 |
| UEFI64 | QEMU KVM | PASS, 47/47 |

The deliberate page-fault build produces a structured `#PF` panic report and
the expected trace, with QEMU exit 35; the release build reaches the idle
message. Logs and the 1280×800 framebuffer screenshot are in
[`docs/evidence/stage1/`](docs/evidence/stage1/). The four normal logs share
self-test build `m2-dev (2026-10-27T09:22:32Z)`; the panic build is
`09:22:58Z` and the release build is `09:23:16Z`.

Recorded self-test artifacts:

```text
ELF  881,216 bytes  sha256 a5e153c515bf8a86fc116a170c77aff9817033835d9895a0a832d876e89a4418
ISO  5,197,824 bytes  sha256 8c720ce956963e901f81f1874e6cf5c3d6b2f957ca81e342c3b378970832c72c
```

The panic and release hashes, per-log hashes, section layout, and the
screenshot hash are in
[`docs/evidence/stage1/m2-environment.txt`](docs/evidence/stage1/m2-environment.txt).
M0 and M1 evidence remains byte-for-byte unchanged in the same directory.

## Documentation

- [`KERNEL_STATUS.md`](KERNEL_STATUS.md) — implemented / partial / planned
  status, M2 gate, M1–M2 test matrix, Stage 1–11 roadmap, and evidence rules.
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) — boot flow, linker layout,
  boot snapshot, PMM, page tables, heap/slab, CPU/exception design, and
  ownership boundaries.
- [`docs/TESTING.md`](docs/TESTING.md) — build and QEMU instructions, all 47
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
                          exceptions, PIC, paging, QEMU exit
kernel/mm/                physical frame allocator, heap, slab
kernel/debug/             logging, console, panic, symbols, unwinder
kernel/drivers/           framebuffer console
kernel/lib/               string/memory and formatter
kernel/tests/             in-kernel test framework, M0/M1/M2 tests
kernel/boot.c             Limine requests, boot snapshot, boot report
kernel/acpi.c             RSDP validation
kernel/linker.lds         high-half ELF layout and fixed .ksymtab reservation
third_party/limine/       pinned 0BSD Limine protocol header
third_party/fonts/        pinned public-domain 8x8 font
tools/gen-symbols.py      two-pass runtime symbol table generator
tools/make-iso.sh         hybrid ISO assembly
tools/test-qemu.sh        QEMU boot and exit-code/marker validation
```
