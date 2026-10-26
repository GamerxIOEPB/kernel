# Stage 1 M0 evidence

This directory contains serial logs captured during M0 verification on
2026-10-26. All logs were produced from this source tree with:

```text
make clean
make test
BUILD_DIR=build/selftest tools/test-qemu.sh bios kvm
BUILD_DIR=build/selftest tools/test-qemu.sh uefi kvm
```

The four positive logs share self-test build `m0-dev
(2026-10-26T17:56:39Z)`:

| Log | Firmware | Acceleration | Observed result |
| --- | --- | --- | --- |
| `bios-tcg.log` | BIOS | QEMU TCG | 13 passed, 0 failed, exit PASS |
| `uefi-tcg.log` | UEFI64 | QEMU TCG | 13 passed, 0 failed, exit PASS |
| `bios-kvm.log` | BIOS | QEMU KVM | 13 passed, 0 failed, exit PASS |
| `uefi-kvm.log` | UEFI64 | QEMU KVM | 13 passed, 0 failed, exit PASS |

The harness accepted each run only because QEMU returned status 33 **and** the
kernel log contained `[TEST] exit: PASS`. The full matrix is recorded in
[`../../KERNEL_STATUS.md`](../../KERNEL_STATUS.md).

## Failure-path logs

`failure-ktest.log` and `failure-panic.log` are **deliberate fault-injection
runs**, not regressions in the final tree. They were captured from separate
injection builds and therefore have their own build timestamps, distinct from
the positive matrix:

- `failure-ktest.log`: a temporary `KTEST_ASSERT(0)` was added at the start of
  `m0_test_printf`, producing `[TEST] lib.printf ... FAIL`, summary
  `12 passed, 1 failed`, exit `FAIL`, QEMU status 35, and harness exit 1.
- `failure-panic.log`: a temporary
  `kpanic("intentional M0 failure-path verification")` was added after
  `boot_report()`, producing the panic banner, QEMU status 35, and harness
  exit 1.

Both injections were removed before the final build. The source tree contains
no injected failure:

```bash
grep -R "TEMPORARY FAULT INJECTION\|KTEST_ASSERT(0)" kernel || true
```

See [`../../TESTING.md`](../../TESTING.md) for the exact procedure.

## Release idle log

`release-idle.log` comes from a `SELFTEST=0` build (`m0-dev`,
`2026-10-26T17:57:02Z`) booted with a 20-second QEMU timeout. The kernel prints the boot report and the idle message, then
continues halting; exit 124 (timeout) is the expected result for this run, not
a test failure.

## Log format notes

- Serial output uses CRLF, so lines end with `\r`.
- UEFI logs contain ANSI terminal-positioning escapes emitted by Limine/OVMF
  before the kernel banner. They do not affect the test marker.
- Kernel build timestamps in each log identify the link that produced it.
  Because `build_info.o` is rebuilt on every `make`, later rebuilds will have a
  different timestamp and hash even with identical sources.

The recorded ISO and kernel hashes are in
[`../../KERNEL_STATUS.md`](../../KERNEL_STATUS.md) and
[`environment.txt`](environment.txt).
