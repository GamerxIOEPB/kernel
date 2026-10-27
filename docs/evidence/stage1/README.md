# Stage 1 evidence (M0 and M1)

This directory contains serial logs and a framebuffer screenshot captured from
this source tree. M0 and M1 evidence are kept separate: M0 files retain their
original bytes and M1 files use the `m1-` prefix.

## M0 (unchanged)

The M0 logs were produced from self-test build `m0-dev
(2026-10-26T17:56:39Z)`:

| Log | Firmware | Acceleration | Observed result |
| --- | --- | --- | --- |
| `bios-tcg.log` | BIOS | QEMU TCG | 13 passed, 0 failed, exit PASS |
| `uefi-tcg.log` | UEFI64 | QEMU TCG | 13 passed, 0 failed, exit PASS |
| `bios-kvm.log` | BIOS | QEMU KVM | 13 passed, 0 failed, exit PASS |
| `uefi-kvm.log` | UEFI64 | QEMU KVM | 13 passed, 0 failed, exit PASS |

The harness accepted each run only because QEMU returned status 33 **and** the
kernel log contained `[TEST] exit: PASS`.

### M0 failure-path logs

`failure-ktest.log` and `failure-panic.log` are **deliberate fault-injection
runs**, not regressions in the final tree. They were captured from separate
injection builds and therefore have their own build timestamps:

- `failure-ktest.log`: a temporary `KTEST_ASSERT(0)` at the start of
  `m0_test_printf`, producing `[TEST] lib.printf ... FAIL`, summary
  `12 passed, 1 failed`, exit `FAIL`, QEMU status 35, and harness exit 1.
- `failure-panic.log`: a temporary
  `kpanic("intentional M0 failure-path verification")` after `boot_report()`,
  producing the panic banner, QEMU status 35, and harness exit 1.

Both injections were removed before the final M0 build. See
[`../../TESTING.md`](../../TESTING.md) for the procedure.

### M0 release idle

`release-idle.log` comes from a `SELFTEST=0` build (`m0-dev`,
`2026-10-26T17:57:02Z`) booted with a 20-second QEMU timeout. The kernel prints
the boot report and the idle message, then continues halting; exit 124 is the
expected result for this run.

The M0 environment, toolchain, artifact hashes, and log hashes are recorded in
[`environment.txt`](environment.txt).

## M1

The four positive M1 logs share one frozen self-test build,
`m1-dev (2026-10-26T18:57:29Z)`. No `make` invocation was run between the four
boots and the hash capture.

| Log | Firmware | Acceleration | Observed result | SHA-256 |
| --- | --- | --- | --- | --- |
| `m1-bios-tcg.log` | BIOS | QEMU TCG | 28 passed, 0 failed, exit PASS | `aab0f874d46679aa057381730ce5e23ffda5ee3ed2bfbcbc6d8de757411afd46` |
| `m1-uefi-tcg.log` | UEFI64 | QEMU TCG | 28 passed, 0 failed, exit PASS | `c0fe4fab9cbc5c3756683f245922ce87ef293ab346946e13ad7f4c3b2ce6e4e6` |
| `m1-bios-kvm.log` | BIOS | QEMU KVM | 28 passed, 0 failed, exit PASS | `41381d90c906a519fa6abb4452e81d9351250429258b88b9d90db2c8a7464d05` |
| `m1-uefi-kvm.log` | UEFI64 | QEMU KVM | 28 passed, 0 failed, exit PASS | `e6cd0fbdad38fec3b30ae31ff6911bf9f0df2d0f14e0ef59eaf68371996ce240` |

The harness accepted each run only because QEMU returned status 33 **and** the
log contained `[TEST] exit: PASS` after
`[TEST] summary: 28 passed, 0 failed`.

### M1 deliberate panic

`m1-panic-bios-tcg.log` comes from a separate `PANIC_TEST=1` build,
`m1-dev (2026-10-26T18:58:06Z)`. The run executes a real unmapped read, produces
the structured `#PF` panic report and a resolved trace, and exits QEMU with
status 35. The harness accepts this run only in panic mode and requires the
injection marker, panic banner, structured vector-14 report, page-fault decode,
and `panic_fault_leaf` in the trace. Log SHA-256:
`069535306750eaf318728df19acb331bbb939c8a3a332ef9e4d9f1e827a2e107`.

### M1 release idle

`m1-release-idle.log` comes from a `SELFTEST=0` build,
`m1-dev (2026-10-26T18:59:22Z)`, booted with a 20-second QEMU timeout. It prints
the build banner, framebuffer geometry, and idle message, then continues
halting; exit 124 is expected. Log SHA-256:
`4138987c6f0e074af06babd16d01e24d9a27f33b7c44314dab16e94828f8a010`.

### M1 framebuffer screenshot

`m1-framebuffer.png` is a 1280×800 screenshot captured from the release build
through QEMU's QMP `screendump` command. SHA-256:
`0ac8fe565a73f00f94ca0b434232af25a1e6ca8f83e2ed8370d588328371feb0`.

The framebuffer gate is satisfied independently by the in-kernel `fb.pixels`
and `fb.console` readback tests in all four self-test configurations. The
screenshot is supplementary visual evidence.

### M1 environment and artifacts

[`m1-environment.txt`](m1-environment.txt) records:

- final artifact sizes and hashes for the self-test, panic, and release builds;
- ELF segment/section layout and first-pass/final symbol addresses;
- the log and screenshot hashes;
- toolchain versions and host asset hashes;
- the exact build, boot, panic, idle, and screenshot procedures;
- the recorded OVMF/QEMU flake.

## Log format notes

- Serial output uses CRLF, so lines end with `\r`.
- UEFI logs contain ANSI terminal-positioning escapes emitted by Limine/OVMF
  before the kernel banner. They do not affect the marker checks.
- Kernel build timestamps in each log identify the link that produced it.
  Because `build_info.o` is rebuilt on every `make`, later rebuilds will have a
  different timestamp and hash even with identical sources.
- M0 logs and `environment.txt` are retained byte-for-byte; M1 records are
  additive and use the `m1-` prefix.

The full matrix and M1 gate are summarized in
[`../../../KERNEL_STATUS.md`](../../../KERNEL_STATUS.md). Test procedures are in
[`../../TESTING.md`](../../TESTING.md).
