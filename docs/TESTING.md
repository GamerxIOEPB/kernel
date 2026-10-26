# Testing — Stage 1, M0

## Tested environment

| Component | Tested version |
| --- | --- |
| Host | Arch Linux, x86-64, Intel Core i5-7200U, 4 threads, VT-x |
| Kernel host | Linux 7.2.11-arch1-1 |
| Compiler | GCC 16.2.1 |
| Linker | GNU ld 2.47 |
| Assembler | NASM 3.02 |
| Emulator | QEMU 11.1.2 |
| Bootloader | Limine 12.9.4 (`/usr/bin/limine`, assets in `/usr/share/limine`) |
| ISO tool | xorriso 1.5.8.pl02 |
| UEFI firmware | `/usr/share/edk2/x64/OVMF.4m.fd` |

The exact hashes of the recorded artifacts are recorded in
[`../KERNEL_STATUS.md`](../KERNEL_STATUS.md) and in
[`evidence/stage1/environment.txt`](evidence/stage1/environment.txt).

## Build

```bash
make                     # self-test kernel: build/selftest/kernel.elf
make iso                 # hybrid ISO:     build/selftest/kernel.iso
make SELFTEST=0          # release/idle kernel: build/release/kernel.elf
make SELFTEST=0 iso      # release hybrid ISO
```

The build is strict: all warnings are errors. The self-test and release builds
use separate object directories and separate ISO paths, so switching
`SELFTEST` cannot reuse a stale image.

`make inspect` prints the ELF header, program headers, Limine request bytes,
kernel symbols, and size. A healthy self-test build has:

- entry point `_start` in the high half;
- four `PT_LOAD` program headers (RW requests, RX text, R rodata, RW data/BSS);
- no undefined symbols (`nm -u` empty);
- no runtime relocations (`readelf -r` empty);
- no SSE/x87 instructions.

## Running QEMU

```bash
make test          # BIOS + UEFI64, TCG
make test-kvm      # BIOS + UEFI64, KVM
# or directly:
tools/test-qemu.sh bios tcg
tools/test-qemu.sh uefi tcg
tools/test-qemu.sh bios kvm
tools/test-qemu.sh uefi kvm
```

The harness boots with:

```text
-M q35 -m 512M -smp 1 -display none -monitor none -serial stdio
-no-reboot -device isa-debug-exit,iobase=0x501,iosize=4
-cdrom <iso> -boot order=d -net none
```

TCG uses `-accel tcg,thread=single -cpu max`. KVM uses `-accel kvm -cpu host`
and is skipped with exit 77 if `/dev/kvm` is not readable and writable.

UEFI runs use a fresh writable copy of the 4 MiB combined OVMF image as a
pflash drive, so NVRAM state never leaks between runs.

Each run is killed after 180 seconds by default (`TIMEOUT` overrides this).
Serial output is captured under `build/selftest/logs/<firmware>-<accel>.log`.

### Result contract

The kernel writes to QEMU's `isa-debug-exit` port:

| Kernel action | Port write | QEMU exit status | Harness interpretation |
| --- | ---: | ---: | --- |
| `ktest_summary_and_exit`, no failures | `0x10` | 33 | candidate PASS |
| `ktest_summary_and_exit`, failures | `0x11` | 35 | FAIL |
| `kpanic` in a self-test build | `0x11` | 35 | FAIL |
| Timeout | — | 124 | FAIL |

Exit 33 alone is not trusted. The harness also requires the literal line
`[TEST] exit: PASS` in the serial log, so a bootloader or firmware exit cannot
masquerade as a kernel pass.

Expected kernel tail:

```text
[TEST] boot.protocol ... PASS
...
[TEST] lib.printf ... PASS
[TEST] summary: 13 passed, 0 failed
[TEST] exit: PASS
```

## ISO layout

```text
/EFI/BOOT/BOOTX64.EFI
/boot/kernel.elf
/boot/limine/limine.conf
/boot/limine/limine-bios.sys
/boot/limine/limine-bios-cd.bin
/boot/limine/limine-uefi-cd.bin
```

`tools/make-iso.sh` creates the directory tree, runs `xorriso` with both El
Torito boot images, then runs `limine bios-install` on the resulting image.
The image has a protective MBR and a GPT, and `xorriso -report_el_torito plain`
shows a BIOS boot image and a UEFI boot image.

The recorded ISO is 4.21 MiB and reports:

```text
El Torito boot img : 1  BIOS  y  none  4     1573
El Torito boot img : 2  UEFI  y  none  6144    35
```

## M0 test cases

| # | Name | Main assertions |
| ---: | --- | --- |
| 1 | `boot.protocol` | Limine supports the requested base revision; requested and loaded revisions are both 6 |
| 2 | `boot.loader` | Loader name and version responses exist and are non-empty |
| 3 | `boot.cmdline` | Executable command line is exactly `m0` |
| 4 | `boot.firmware` | Firmware is x86 BIOS or UEFI64 |
| 5 | `boot.hhdm` | HHDM offset is non-zero, page-aligned, and in the high half |
| 6 | `boot.kernel_address` | Kernel physical/virtual bases exist; virtual base equals `__kernel_start`; both page-aligned |
| 7 | `boot.paging_mode` | Paging-mode response exists and reports 4-level x86-64 paging |
| 8 | `boot.memmap` | Map and entries exist; entries are non-NULL and non-overflowing; at least one usable region is present |
| 9 | `boot.rsdp` | RSDP response exists, address is non-NULL, signature and checksums are valid |
| 10 | `cpu.identify` | CPUID max basic leaf ≥ 1, vendor string non-empty, family non-zero |
| 11 | `cpu.paging_state` | CR0.PE/PG, CR3 alignment, CR4.PAE, EFER.LME/LMA are all set |
| 12 | `lib.string` | copy/compare/memmove overlap/strlen/strnlen/strncmp behavior |
| 13 | `lib.printf` | integer/string/pointer/octal formatting, flags, width, truncation, required-length return, `%%` |

Test numbers 1–9 validate actual firmware/bootloader data, not constants. The
host has no way to fake those responses without changing the boot image.

## Failure-path verification

Two temporary fault injections were run against the 13-test tree. Both are
recorded, then removed; the final source tree contains no injection. These
logs carry the build timestamp of their own injection build, which differs
from the final positive matrix. Confirm there is no injection with:

```bash
grep -R "TEMPORARY FAULT INJECTION\|KTEST_ASSERT(0)" kernel || true
```

### Self-test failure

A temporary `KTEST_ASSERT(0)` was placed at the start of `m0_test_printf`.
Observed result:

```text
[TEST] lib.printf ... FAIL
       assertion failed: 0 (kernel/tests/m0_tests.c:165)
[TEST] summary: 12 passed, 1 failed
[TEST] exit: FAIL
```

QEMU exit status 35; harness exit status 1. Evidence:
[`evidence/stage1/failure-ktest.log`](evidence/stage1/failure-ktest.log).

### Kernel panic

A temporary `kpanic("intentional M0 failure-path verification")` was placed
after `boot_report()`. Observed result:

```text
*** KERNEL PANIC ***
build: m0-dev (2026-10-26T17:51:53Z)
reason: intentional M0 failure-path verification
*** SYSTEM HALTED ***
```

QEMU exit status 35; harness exit status 1. Evidence:
[`evidence/stage1/failure-panic.log`](evidence/stage1/failure-panic.log).

The panic banner and boot banner now read build metadata from the same
translation unit, so their timestamps agree.

## Release/idle verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. A 20-second
QEMU KVM run timed out as expected (exit 124) after printing:

```text
[INFO] kernel: M0 build m0-dev (2026-10-26T17:57:02Z)
[INFO] boot: cmdline="m0"
...
[INFO] kernel: M0 boot complete; no work is queued, idling
```

Timeout is the expected outcome for this run; the kernel is intentionally
idling with interrupts disabled. Evidence:
[`evidence/stage1/release-idle.log`](evidence/stage1/release-idle.log).

## Recorded matrix

Final self-test build timestamp: `2026-10-26T17:56:39Z`.

| Firmware | Acceleration | Result | Log |
| --- | --- | --- | --- |
| BIOS | TCG | PASS, 13/13 | [`bios-tcg.log`](evidence/stage1/bios-tcg.log) |
| UEFI64 | TCG | PASS, 13/13 | [`uefi-tcg.log`](evidence/stage1/uefi-tcg.log) |
| BIOS | KVM | PASS, 13/13 | [`bios-kvm.log`](evidence/stage1/bios-kvm.log) |
| UEFI64 | KVM | PASS, 13/13 | [`uefi-kvm.log`](evidence/stage1/uefi-kvm.log) |

UEFI serial logs contain ANSI positioning escapes from Limine/OVMF before the
kernel banner. They do not affect the test marker. To read them comfortably:

```bash
sed 's/\x1b\[[0-9;]*[A-Za-z]//g' docs/evidence/stage1/uefi-tcg.log
```

## Reproducibility notes

- The build date in `build_info.c` is generated at link time, and
  `kernel/build_info.o` is intentionally rebuilt on every `make`, so the final
  ELF/ISO hashes change between links even with identical sources. The hashes
  in `KERNEL_STATUS.md` identify the recorded evidence only.
- The ISO build uses the host's Limine 12.9.4 assets and host `xorriso`; those
  are not vendored. The protocol header is vendored and pinned.
- KVM results depend on the host CPU features and kernel; TCG `-cpu max`
  provides a software model independent of the host.
- M0 has only been exercised under QEMU, not physical hardware.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| `make` fails with a warning error | Fix the warning; the build intentionally uses `-Werror` |
| `Limine does not support the requested base revision` | Use Limine 12.9.4 or newer; verify the ISO contains the vendored config |
| UEFI run does not reach the kernel | Check the OVMF path and that the ISO has `/EFI/BOOT/BOOTX64.EFI` |
| BIOS run does not reach the kernel | Verify `limine bios-install` ran and `/boot/limine/limine-bios.sys` exists |
| KVM run exits 77 | `/dev/kvm` is not accessible; use `make test` (TCG) |
| QEMU times out | Inspect the log; `timeout: 0` should select the only entry immediately |
| No serial output | Confirm `-serial stdio` and that COM1 is not disabled in QEMU |
| Stale image after switching modes | Paths are now per-mode (`build/selftest/...`, `build/release/...`); run `make clean` if unsure |

## Next tests for M1

The M1 test suite should add: exception delivery and register dumps, timer
interrupts, allocator invariants, page-table permission checks, and
bootloader-memory reclamation. Those are not claimed by M0.
