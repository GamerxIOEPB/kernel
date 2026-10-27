# Testing — Stage 1, M1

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

The exact artifact, log, screenshot, toolchain, and host-asset hashes are in
[`evidence/stage1/m1-environment.txt`](evidence/stage1/m1-environment.txt).
The M0 environment record remains at
[`evidence/stage1/environment.txt`](evidence/stage1/environment.txt).

## Build

```bash
make                     # self-test kernel: build/selftest/kernel.elf
make iso                 # hybrid ISO:     build/selftest/kernel.iso
make PANIC_TEST=1 iso    # deliberate page-fault build: build/panic-test/
make SELFTEST=0 iso      # release/idle kernel: build/release/
```

The build is strict: all warnings are errors. Self-test, panic-test, and release
builds use separate object directories and ISO paths, so switching modes cannot
reuse a stale image.

`make inspect` prints the ELF header, program headers, Limine request bytes,
key kernel symbols, and size. A healthy self-test build has:

- entry point `_start` in the high half;
- four `PT_LOAD` program headers (RW requests, RX text, R rodata, RW data/BSS);
- no undefined symbols (`nm -u` empty);
- no runtime relocations (`readelf -r` empty);
- no SSE/x87 instructions;
- a fixed 64 KiB `.ksymtab` ending at `__kernel_end`.

The symbol table is produced by two links. `tools/gen-symbols.py` reads the
first-pass `nm` output and generates assembly for the reserved `.ksymtab`
region. If the table exceeds 64 KiB, the build fails rather than silently
truncating symbols. `debug.symbols` checks lookup and formatting at runtime.

## Running QEMU

```bash
make test          # BIOS + UEFI64, TCG
make test-kvm      # BIOS + UEFI64, KVM
make test-panic    # BIOS/TCG deliberate page-fault panic
# or directly:
tools/test-qemu.sh bios tcg
tools/test-qemu.sh uefi tcg
tools/test-qemu.sh bios kvm
tools/test-qemu.sh uefi kvm
tools/test-qemu.sh bios tcg panic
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
Serial output is captured under
`build/<kind>/logs/<firmware>-<accel>[-panic].log`.

### One frozen build for the matrix

The four positive logs must share one link. `make` regenerates `build_info.o`
and relinks on every invocation, so run the four harness commands directly
against an already-built ISO instead of interleaving `make test` calls:

```bash
make clean
make -j"$(nproc)" iso

BUILD_DIR=build/selftest ISO=build/selftest/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh bios tcg
BUILD_DIR=build/selftest ISO=build/selftest/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh uefi tcg
BUILD_DIR=build/selftest ISO=build/selftest/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh bios kvm
BUILD_DIR=build/selftest ISO=build/selftest/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh uefi kvm
```

### Result contract

The kernel writes to QEMU's `isa-debug-exit` port:

| Kernel action | Port write | QEMU exit status | Harness interpretation |
| --- | ---: | ---: | --- |
| `ktest_summary_and_exit`, no failures | `0x10` | 33 | candidate PASS |
| `ktest_summary_and_exit`, failures | `0x11` | 35 | FAIL |
| `kpanic` in a self-test or panic-test build | `0x11` | 35 | FAIL in normal mode; expected in panic mode |
| Timeout | — | 124 | FAIL |

Exit 33 alone is not trusted. Normal mode also requires the literal line
`[TEST] exit: PASS`. Panic mode is a separate expectation selected with the
third harness argument; it requires exit 35 **and** all of:

- `[TEST] panic.injection ... ARMED`;
- `*** KERNEL PANIC ***`;
- `[EXC] fatal vector=14 (page fault)`;
- `page-fault flags:`;
- a `[TRACE]` block that resolves `panic_fault_leaf`;
- no `[TEST] ... FAIL` line before the injection.

Panic mode is accepted only for a build made with `PANIC_TEST=1`. A normal
self-test panic is still a failure.

Expected self-test tail:

```text
[TEST] boot.protocol ... PASS
...
[TEST] lib.printf ... PASS
[INFO] selftest: starting M1 CPU/exception/diagnostic tests
[TEST] cpu.cpuid ... PASS
...
[TEST] fb.console ... PASS
[TEST] summary: 28 passed, 0 failed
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
Torito boot images, then runs `limine bios-install` on the resulting image. The
image has a protective MBR and a GPT. The recorded self-test ISO is 4,741,120
bytes and reports:

```text
El Torito boot img :   1  BIOS  y   none  0x0000  0x00      4        1573
El Torito boot img :   2  UEFI  y   none  0x0000  0x00   6144          35
```

## M0 test cases

The M0 tests remain in the suite. `boot.cmdline` now expects the M1 command
line `m1`.

| # | Name | Main assertions |
| ---: | --- | --- |
| 1 | `boot.protocol` | Limine supports the requested base revision; requested and loaded revisions are both 6 |
| 2 | `boot.loader` | Loader name and version responses exist and are non-empty |
| 3 | `boot.cmdline` | Executable command line is exactly `m1` |
| 4 | `boot.firmware` | Firmware is x86 BIOS or UEFI64 |
| 5 | `boot.hhdm` | HHDM offset is non-zero, page-aligned, and above `0xffff000000000000` |
| 6 | `boot.kernel_address` | Kernel physical/virtual bases exist; virtual base equals `__kernel_start`; both page-aligned |
| 7 | `boot.paging_mode` | Paging-mode response exists and reports 4-level x86-64 paging |
| 8 | `boot.memmap` | Map and entries exist; entries are non-NULL and non-overflowing; at least one usable region and nonzero usable bytes are present |
| 9 | `boot.rsdp` | RSDP response exists, address is non-NULL, signature and checksums are valid |
| 10 | `cpu.identify` | CPUID max basic leaf ≥ 1, vendor string non-empty, family non-zero |
| 11 | `cpu.paging_state` | CR0.PE/PG, CR3 alignment, CR4.PAE, EFER.LME/LMA are all set |
| 12 | `lib.string` | copy/compare/memmove overlap/strlen/strnlen/strncmp behavior |
| 13 | `lib.printf` | integer/string/pointer/octal formatting, flags, width, truncation, required-length return, `%%` |

Test numbers 1–9 validate actual firmware/bootloader data, not constants. The
host has no way to fake those responses without changing the boot image.

## M1 test cases

| # | Name | Main assertions |
| ---: | --- | --- |
| 14 | `cpu.cpuid` | CPUID leaf 0 reports max basic leaf ≥ 1; a fresh 12-character vendor string equals the detected vendor; leaf 1 is available |
| 15 | `cpu.msr` | Save/write/read/restore of `MSR_IA32_LSTAR` observes the probe value and then the original value |
| 16 | `cpu.controls` | CR0.WP is set; EFER.NXE, CR4.PGE, CR4.SMEP, and CR4.SMAP are set exactly when the CPU reports support and the controls record says enabled |
| 17 | `arch.gdt` | SGDT limit/base match the in-memory GDT; null, code, data, user, and TSS descriptors are configured (accessed/busy bits masked); live CS/SS/DS/ES and TR match; TSS `rsp0` is nonzero/aligned; IST1–3 are aligned, distinct, and IST1 lies inside the kernel image |
| 18 | `arch.idt` | SIDT limit/base match 256 entries; every gate is present, type `0xE`, uses the kernel code selector, has a zero reserved field, and points inside the kernel image; only vectors 8/2/18 use IST1/2/3; `int3` is the DPL3 `0xEE` gate |
| 19 | `arch.pic` | Both 8259 mask registers read back `0xFFFF` |
| 20 | `exc.breakpoint` | A real `int3` reaches the IDT; the record is valid, vector 3, error 0, RIP nonzero, CS kernel code, RSP inside the main kernel stack, SS kernel data, CR3 nonzero |
| 21 | `exc.invalid_opcode` | A real `ud2` reaches the IDT; the record is valid, vector 6, error 0, RIP nonzero, CS kernel code |
| 22 | `exc.general_protection` | A real `mov ds, 0x28` load faults with vector 13 and error code `0x28`; DS remains the kernel data selector |
| 23 | `exc.page_fault` | A real read of `0xffffffffc0000000` faults with vector 14; CR2 holds the address; the decode says not-present, not-write, not-user, not-instruction |
| 24 | `exc.page_fault_decode` | Error-code bits 0–7 decode to present/write/user/reserved/instruction/protection-key/shadow-stack/SGX; formatting is non-empty; the error-code classification is correct for double fault, #GP, #PF, breakpoint, and #UD |
| 25 | `debug.symbols` | At least 20 symbols; `kmain` lookup has offset 0 and the exact address; `_start` resolves; formatting `kmain` produces the bare name |
| 26 | `debug.unwind` | At least four frames; every frame has a nonzero address and a resolved symbol; `unwind_middle`, `unwind_outer`, and `m1_test_unwind` all appear |
| 27 | `fb.pixels` | Framebuffer geometry and scale are usable; fill a 16×16 green rectangle; the center pixel has green set and red/blue clear |
| 28 | `fb.console` | Newline resets the column; writing `W` produces a cell with both foreground and background pixels, and every pixel in the cell was accounted for |

## M1 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| Real `int3` handler | **PASS** | `exc.breakpoint`; real IDT entry and `int3` instruction |
| Real `#UD` handler | **PASS** | `exc.invalid_opcode`; real `ud2` |
| Real `#GP` handler | **PASS** | `exc.general_protection`; real bad-segment load, error code `0x28` |
| Real `#PF` handler and decode | **PASS** | `exc.page_fault`, `exc.page_fault_decode`; CR2 `0xffffffffc0000000` |
| Structured diagnostics | **PASS** | `[EXC]` probe reports and fatal panic report |
| Deliberate page-fault panic report | **PASS** | [`m1-panic-bios-tcg.log`](evidence/stage1/m1-panic-bios-tcg.log), QEMU exit 35 |
| Usable panic stack trace | **PASS** | trace resolves `panic_fault_leaf`, `m1_panic_injection`, `kernel_selftests_run`, `kmain`, `_start.hang` |
| Framebuffer output verified | **PASS** | `fb.pixels`, `fb.console`, plus the 1280×800 screenshot |

The deliberate fault is a genuine unmapped read at
`0xffffffffc0000000`. The `PANIC_TEST=1` build prints
`[TEST] panic.injection ... ARMED (deliberate page fault)` and then executes the
real fault path. There is no synthetic panic text standing in for a fault.

### Deliberate panic procedure

```bash
make PANIC_TEST=1 -j"$(nproc)" iso
BUILD_DIR=build/panic-test ISO=build/panic-test/kernel.iso TIMEOUT=180 \
    tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m1-dev (2026-10-26T18:58:06Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](#result-contract). Selected output:

```text
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m1-dev (2026-10-26T18:58:06Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff80006620
state: cs=0x8 rflags=0x10046 rsp=0xffffffff8002b5e0 ss=0x10
fault: cr2=0xffffffffc0000000 cr3=0x1ff82000 cr0=0x80010011 cr4=0x3000a0 efer=0xd00
page-fault flags: present=0 write=0 user=0 reserved=0 instruction=0 pk=0 shadow_stack=0 sgx=0
registers: rax=0x39 rbx=0xffffffff8000a3d7 rcx=0x500 rdx=0x4
...
[TRACE] exception stack
[TRACE] #0 0xffffffff80006620 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff800082be m1_panic_injection+0x1e
[TRACE] #2 0xffffffff8000851c kernel_selftests_run+0x24c
[TRACE] #3 0xffffffff80005743 kmain+0x163
[TRACE] #4 0xffffffff80008553 _start.hang+0x0
*** SYSTEM HALTED ***
```

The panic stack is on the main kernel stack, which is what the frame-pointer
unwinder supports. IST-stack tracing is not implemented.

## Framebuffer screenshot

The framebuffer gate is the in-kernel `fb.pixels` and `fb.console` readback
tests. A screenshot is supplementary visual evidence captured from the release
build with QEMU's QMP `screendump` command.

```bash
rm -f /tmp/opencode/qmp.sock /tmp/opencode/m1-fb.ppm /tmp/opencode/m1-fb.png
qemu-system-x86_64 \
    -accel tcg,thread=single -cpu max -M q35 -m 512M -smp 1 \
    -display none -monitor none \
    -serial file:/tmp/opencode/m1-fb-serial.log -no-reboot \
    -device isa-debug-exit,iobase=0x501,iosize=4 \
    -cdrom build/release/kernel.iso -boot order=d -net none \
    -qmp unix:/tmp/opencode/qmp.sock,server=on,wait=off &
qpid=$!
sleep 8

python3 - /tmp/opencode/qmp.sock /tmp/opencode/m1-fb.ppm <<'PY'
import json, socket, sys

sock_path, output = sys.argv[1], sys.argv[2]
sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
sock.connect(sock_path)
stream = sock.makefile("rwb", buffering=0)

def read_message():
    line = stream.readline()
    if not line:
        raise SystemExit("QMP closed the connection")
    return json.loads(line)

def command(name, arguments=None):
    request = {"execute": name}
    if arguments is not None:
        request["arguments"] = arguments
    stream.write((json.dumps(request) + "\n").encode())
    while True:
        message = read_message()
        if "event" in message:
            continue
        if "error" in message:
            raise SystemExit(message["error"])
        return message.get("return", {})

read_message()  # QMP greeting
command("qmp_capabilities")
command("screendump", {"filename": output})
sock.close()
PY

kill "$qpid" 2>/dev/null || true
wait "$qpid" 2>/dev/null || true
ffmpeg -y -loglevel error -i /tmp/opencode/m1-fb.ppm /tmp/opencode/m1-fb.png
sha256sum /tmp/opencode/m1-fb.png
```

The recorded image is
[`m1-framebuffer.png`](evidence/stage1/m1-framebuffer.png), 1280×800, SHA-256
`0ac8fe565a73f00f94ca0b434232af25a1e6ca8f83e2ed8370d588328371feb0`. Its serial
log showed `fb: 1280x800 pitch=5120 bpp=32 scale=2 console=80x50` and the
release build banner `18:59:22Z`.

## Failure-path verification

### M0 injection logs

The two M0 failure-injection logs are retained unchanged and are **not**
regressions in the final tree. They came from temporary injection builds:

- [`failure-ktest.log`](evidence/stage1/failure-ktest.log): a temporary
  `KTEST_ASSERT(0)` in `m0_test_printf`, producing
  `[TEST] lib.printf ... FAIL`, summary `12 passed, 1 failed`, exit `FAIL`,
  QEMU status 35, and harness exit 1.
- [`failure-panic.log`](evidence/stage1/failure-panic.log): a temporary
  `kpanic("intentional M0 failure-path verification")` after `boot_report()`,
  producing the panic banner, QEMU status 35, and harness exit 1.

Both injections were removed before the final M0 build. Confirm there is no
M0-style injection in the current source tree:

```bash
grep -R "TEMPORARY FAULT INJECTION\|KTEST_ASSERT(0)" kernel || true
```

The M1 tree does contain the intentional `m1_panic_injection()` path, but it is
compiled only under `CONFIG_PANIC_TEST` and is reached only after all 28 tests
pass. It is the panic-mode test, not a hidden self-test failure.

### M1 panic mode

The deliberate panic path is described above. The recorded run passed the
harness checks with QEMU exit 35. It is a separate build (`build/panic-test`),
so it does not share the self-test build ID or artifact hashes.

## Release/idle verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. A 20-second
BIOS/TCG run timed out as expected (exit 124) after printing:

```text
[INFO] kernel: M1 build m1-dev (2026-10-26T18:59:22Z)
...
[INFO] fb: 1280x800 pitch=5120 bpp=32 scale=2 console=80x50
[INFO] kernel: M1 boot complete; no work is queued, idling
```

Timeout is the expected outcome for this run; the kernel is intentionally
idling with interrupts disabled. Evidence:
[`m1-release-idle.log`](evidence/stage1/m1-release-idle.log).

## Recorded matrix

Self-test build: `m1-dev (2026-10-26T18:57:29Z)`.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 28/28 | [`m1-bios-tcg.log`](evidence/stage1/m1-bios-tcg.log) | `aab0f874d46679aa057381730ce5e23ffda5ee3ed2bfbcbc6d8de757411afd46` |
| UEFI64 | TCG | PASS, 28/28 | [`m1-uefi-tcg.log`](evidence/stage1/m1-uefi-tcg.log) | `c0fe4fab9cbc5c3756683f245922ce87ef293ab346946e13ad7f4c3b2ce6e4e6` |
| BIOS | KVM | PASS, 28/28 | [`m1-bios-kvm.log`](evidence/stage1/m1-bios-kvm.log) | `41381d90c906a519fa6abb4452e81d9351250429258b88b9d90db2c8a7464d05` |
| UEFI64 | KVM | PASS, 28/28 | [`m1-uefi-kvm.log`](evidence/stage1/m1-uefi-kvm.log) | `e6cd0fbdad38fec3b30ae31ff6911bf9f0df2d0f14e0ef59eaf68371996ce240` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `18:58:06Z` | QEMU exit 35, panic PASS | [`m1-panic-bios-tcg.log`](evidence/stage1/m1-panic-bios-tcg.log) | `069535306750eaf318728df19acb331bbb939c8a3a332ef9e4d9f1e827a2e107` |
| Release idle | `18:59:22Z` | timeout 124 expected | [`m1-release-idle.log`](evidence/stage1/m1-release-idle.log) | `4138987c6f0e074af06babd16d01e24d9a27f33b7c44314dab16e94828f8a010` |
| Framebuffer screenshot | release ISO | 1280×800 PNG | [`m1-framebuffer.png`](evidence/stage1/m1-framebuffer.png) | `0ac8fe565a73f00f94ca0b434232af25a1e6ca8f83e2ed8370d588328371feb0` |

Artifacts:

```text
self-test  ELF  425,320 bytes  1909d6e6f2cdaee5331f4fa0b1670905f57e3da34185cbef6b9008bd4e4821a5
           ISO  4,741,120 bytes  ef44f2a8fa6728f1e07c485c196f660bf48cae205b1668cdb12029853a4ed61c
panic      ELF  429,560 bytes  120aaff0dddfa9596f60905f96a853a7a76dd4fbc43f01a9e06cf662125107fe
           ISO  4,745,216 bytes  8fa912f960209290236eaa5114a4ffcf3f682d1db15f5b822e24aed9cbe21294
release    ELF  363,208 bytes  7002dd0b2380f3260a3a2636057a47b9d0d712f2c958f711813c56f91dff4063
           ISO  4,679,680 bytes  3890ad6e08acc2c4e0237f6eace4b6d3a1da539b5cd77427d1c60af6c128588f
```

UEFI serial logs contain ANSI positioning escapes from Limine/OVMF before the
kernel banner. They do not affect the marker checks. To read them comfortably:

```bash
sed 's/\x1b\[[0-9;]*[A-Za-z]//g' docs/evidence/stage1/m1-uefi-tcg.log
```

One earlier UEFI/KVM attempt stalled before Limine and produced a 183-byte log
containing only terminal escapes. An immediate retry and the final 240-second
UEFI/KVM matrix run passed 28/28. This is recorded as an OVMF/QEMU boot flake,
not a kernel result.

## Reproducibility notes

- `kernel/build_info.o` is regenerated at link time and `make` relinks every
  invocation, so final ELF/ISO hashes change between links even with identical
  sources. The hashes above identify the recorded evidence only.
- Use one build plus direct `tools/test-qemu.sh` commands when the four normal
  logs must share a build ID.
- The ISO build uses the host's Limine 12.9.4 assets and host `xorriso`; those
  are not vendored. The Limine protocol header and the font are vendored and
  pinned.
- KVM results depend on the host CPU features and kernel; TCG `-cpu max`
  provides a software model independent of the host.
- M1 has only been exercised under QEMU, not physical hardware.
- The recorded evidence was captured with the source tree before the M1 commit;
  the M0 evidence files were not modified.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| `make` fails with a warning error | Fix the warning; the build intentionally uses `-Werror` |
| `Limine does not support the requested base revision` | Use Limine 12.9.4 or newer; verify the ISO contains the current `limine.conf` |
| Build fails in `gen-symbols.py` | The generated table exceeded the fixed 64 KiB `.ksymtab` reservation or the first-pass ELF lacks `__kernel_start`/`__ksymtab_start` |
| `debug.symbols` fails | Verify the two-pass link and that `.ksymtab` was not moved or truncated |
| `debug.unwind` misses a frame | Check `-fno-optimize-sibling-calls`, the test barriers, and that the stack is the main kernel stack |
| UEFI run does not reach the kernel | Check the OVMF path and that the ISO has `/EFI/BOOT/BOOTX64.EFI` |
| BIOS run does not reach the kernel | Verify `limine bios-install` ran and `/boot/limine/limine-bios.sys` exists |
| KVM run exits 77 | `/dev/kvm` is not accessible; use TCG |
| QEMU times out | Inspect the log; `timeout: 0` should select the only entry immediately |
| Panic mode does not exit 35 | Build with `PANIC_TEST=1`; a normal self-test build exits 35 only on failure |
| No serial output | Confirm `-serial stdio` (or the screenshot command's serial file) and that COM1 is not disabled in QEMU |
| `fb.pixels` or `fb.console` fails | Inspect the reported framebuffer geometry/format; QEMU BIOS/TCG uses 1280×800, 32 bpp here |
| Stale image after switching modes | Paths are per-mode (`build/selftest`, `build/panic-test`, `build/release`); run `make clean` if unsure |

## Next tests for M2

M2 should add physical-frame allocator invariants under stress, page-table
permission tests (read-only, NX, supervisor-only, unmapped), a provable
guard-page fault, heap alignment/overflow/exhaustion diagnostics, and
bootloader-memory reclamation without use-after-free. None of these are claimed
by M1.
