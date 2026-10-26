# Kernel Status

**Stage 1 / milestone M0: COMPLETE**

Last verified: 2026-10-26

| Item | Value |
| --- | --- |
| Architecture | x86-64, 4-level paging |
| Bootloader | Limine 12.9.4, Limine boot protocol base revision 6 |
| Firmware | x86 BIOS and UEFI64 |
| CPU mode | Bootstrap processor only, long mode, interrupts disabled |
| Self-test build | `m0-dev`, linked 2026-10-26T17:56:39Z |
| Kernel ELF | `build/selftest/kernel.elf` (102,968 bytes on disk; 85,911 bytes including BSS) |
| Hybrid ISO | `build/selftest/kernel.iso` (4,419,584 bytes, 4.21 MiB) |

## Verification snapshot

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 13/13 | [`docs/evidence/stage1/bios-tcg.log`](docs/evidence/stage1/bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 13/13 | [`docs/evidence/stage1/uefi-tcg.log`](docs/evidence/stage1/uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 13/13 | [`docs/evidence/stage1/bios-kvm.log`](docs/evidence/stage1/bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 13/13 | [`docs/evidence/stage1/uefi-kvm.log`](docs/evidence/stage1/uefi-kvm.log) |

The harness requires both QEMU exit status 33 and the kernel's
`[TEST] exit: PASS` marker. A deliberate self-test failure and a deliberate
panic both produced QEMU exit status 35 and harness failure; see
[`docs/evidence/stage1/README.md`](docs/evidence/stage1/README.md).

Recorded artifact hashes:

```text
ISO   cb081517e4c907861d46d671cfec323812b84720a1afc357bd9dcc076e3cff60
ELF   de2563a090a33983af5685b52e4cc964b0f3c5e4bebfa868fbff792ce8486ccc
```

`make` regenerates the build timestamp and relinks, so these hashes identify
the recorded snapshot rather than every future build.

## Implemented and tested

### Boot and platform

- Hybrid BIOS/UEFI ISO using Limine 12.9.4, with a 4-level paging request and
  base revision 6.
- Dedicated 64 KiB kernel-owned stack in `.bss`; the bootloader stack is
  abandoned before entering C.
- Freestanding C17-style kernel, no host libc and no libgcc; no undefined
  symbols or runtime relocations in the linked ELF.
- Separate RX, R, and RW program headers; Limine request block is writable and
  preserved by the linker script.
- Serial console on COM1 at 115200 8N1 with polling transmit, used for all
  diagnostics.
- Minimal panic path that prints the build, reason, and halt status. Self-test
  builds exit QEMU with the failure status.
- Deterministic QEMU exit protocol through `isa-debug-exit`: kernel pass writes
  `0x10` to port `0x501` (QEMU exit 33); failure writes `0x11` (exit 35).

### Boot diagnostics

- Bootloader name and version.
- Firmware type (BIOS / UEFI64).
- Requested and loaded Limine base revisions.
- Executable command line.
- HHDM offset.
- Kernel physical base, virtual base, and loaded size.
- Active paging mode (rejects anything but 4-level paging).
- TSC frequency, when supplied by Limine.
- Physical memory map: every entry's type/base/length, usable and covered
  totals, and overflow detection.
- RSDP discovery, signature validation, version-1 and extended checksums, and
  RSDT/XSDT address reporting.

### CPU

- CPUID vendor and 48-byte brand string.
- Family, model, and stepping (including extended family/model fields).
- APIC, x2APIC, NX, SMEP, SMAP, and TSC-deadline feature flags.
- TSC frequency propagated from the Limine request.
- CR0, CR3, CR4, and EFER reporting.

### Libraries and test framework

- Freestanding `memcpy`, `memmove`, `memset`, `memcmp`, `strlen`, `strnlen`,
  `strcmp`, `strncmp`, `strcpy`, `strlcpy`, and `strchr`.
- Custom formatter supporting `%d`, `%i`, `%u`, `%x`, `%X`, `%o`, `%b`, `%p`,
  `%s`, `%c`, `%%`, length modifiers `hh/h/l/ll/z/t/j`, and the
  `-`, `0`, `#`, `+`, and space flags, numeric width, and precision. Truncating
  `ksnprintf` semantics and required-length return value are tested.
- Thirteen in-kernel self-tests covering boot protocol, loader, command line,
  firmware, HHDM, kernel address, paging mode, memory map, RSDP, CPU identity,
  long-mode paging state, string routines, and the formatter.
- Strict build: `-Wall -Wextra -Werror -Wformat=2 -Wmissing-prototypes`,
  `-Wstrict-prototypes`, `-Wvla`, `-Wshadow`, and related warnings.
- `SELFTEST=0` release kernel boots the same diagnostics, omits all test code,
  and idles. Verified by booting to the idle message; see
  [`docs/evidence/stage1/release-idle.log`](docs/evidence/stage1/release-idle.log).

## Partial / limited

- **Formatter:** no floating point, `%n`, `*` width/precision, wide characters,
  or locale support. The `h`/`hh` modifiers are parsed but arguments are not
  narrowed to 8/16 bits. Numeric flag/width/precision behavior covers the
  tested subset, not every ISO C corner case. M0 tests exercise `%s`, `%u`,
  `%llx`, `%d`, `%#x`, `%+d`, `%05d`, `%-4s`, `%#o`, `%p`, `%%`, truncation,
  and the required-length return value; `%i`, `%X`, `%b`, `%c`, the space flag,
  explicit precision, and the `hh/h/l/z/t/j` narrowing paths are implemented
  but not directly exercised.
- **String routines:** `memcpy`, `memmove`, `memset`, `memcmp`, `strlen`,
  `strnlen`, `strcmp`, and `strncmp` are exercised by `lib.string`; `strcpy`,
  `strlcpy`, and `strchr` are implemented but not directly covered by an M0
  test.
- **Serial:** COM1 only, polling transmit, no input, no detection of a missing
  UART, and no locking. Output is silently dropped before `serial_init()`.
- **ACPI:** only RSDP signature/checksum validation and address reporting. No
  RSDT/XSDT walk, MADT/FADT parsing, table mapping, or AML.
- **Memory management:** the memory map is reported but not owned. There is no
  physical allocator, heap, page-table construction, guard page, or
  bootloader-memory reclamation.
- **Paging:** the kernel runs on Limine's page tables. M0 forces 4-level paging
  even when the CPU supports 5-level. No kernel page-table teardown or
  re-mapping exists yet.
- **CPU state:** no kernel GDT, IDT, TSS, exception stubs, interrupt
  controllers, timers, or SMP/AP startup. The kernel relies on the base
  revision 6 machine state established by Limine.
- **Diagnostics:** no register/fault dump and no framebuffer console. A CPU
  exception without an IDT can triple-fault before the panic path runs.
- **Build portability:** ISO creation depends on host-installed Limine 12.9.4
  assets, `xorriso`, `nasm`, and OVMF. Only Linux/QEMU has been exercised.
  Build metadata is refreshed on every `make`, so builds are not
  bit-reproducible.
- **Test automation:** in-kernel tests plus QEMU exit-code checks only. There
  are no host-side unit tests, coverage measurements, or CI runners yet.

## Experimental

None claimed for M0. The boot diagnostics, the 13-test suite, both failure
paths, and the release idle path were exercised in the recorded runs. Utility
routines implemented but not directly covered by those tests are identified as
limited above rather than being claimed as verified.

## Planned

### M1

- Kernel GDT, IDT, TSS, exception stubs, and register/fault dumps.
- PIC/APIC setup, timer calibration, and interrupt-driven scheduling tick.
- Physical memory manager over the Limine map, kernel heap, and reclamation of
  bootloader-reclaimable regions.
- Kernel-owned page tables, guard pages, NX/WP policy, and an explicit
  4-level/5-level decision.
- ACPI table parsing (at least MADT and FADT).

### Later Stage 1

- M2: SMP AP startup, per-CPU state, synchronization primitives, and scheduler
  foundations.
- M3: first userspace isolation path and syscall entry, with the boundaries
  and tests defined when those milestones start.

## Reproduce

```bash
make                 # self-test kernel
make test            # BIOS + UEFI under QEMU TCG
make test-kvm        # BIOS + UEFI under QEMU KVM
make SELFTEST=0      # release/idle kernel
make inspect         # ELF headers, requests, symbols, size
```

Detailed instructions and expected output are in
[`docs/TESTING.md`](docs/TESTING.md). Design notes are in
[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).
