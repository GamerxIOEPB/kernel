# Testing

The kernel has one in-kernel self-test suite with 403 tests, a QEMU boot
harness for multiple firmware/accelerator cells and variant images, host-side
checkers, and a local CI parity runner. The tests are not a separate host test
binary: they boot inside the kernel under QEMU and report `[TEST]` lines.

## Quick path

Set up the toolchain and bootloader as described in
[build and run](build-and-run.md), then build and run the default self-test
image:

```bash
make BUILD_DIR=build/selftest SELFTEST=1 iso
TIMEOUT=1200 tools/test-qemu.sh bios tcg
```

To run both BIOS and UEFI64 TCG cells through make, use
`TIMEOUT=1200 make test`; use `TIMEOUT=1200 make test-kvm` when `/dev/kvm` is
available. The harness default timeout is 180 seconds, which can cut off a
full TCG self-test cell before it completes.

For the required CI checks locally, use:

```bash
make docs-check
make ci
```

`make ci` runs `tools/ci-local.sh required`, which executes the four required
checks from `docs/ci-contract.json`: build, docs, TCG matrix, and coverage.
Nightly fuzz smoke and KVM/performance jobs are separate modes:

```bash
tools/ci-local.sh nightly-fuzz
tools/ci-local.sh nightly-kvm
```

## Prerequisites

- Linux x86-64 host with GCC, GNU ld, NASM, Python 3, OpenSSL, xorriso,
  mtools, socat, QEMU (`qemu-system-x86_64`), and OVMF for UEFI cells.
- Limine 12.12.0 host command (`limine`, resolved from `PATH`) and assets in
  `/usr/share/limine` by default; see [environment](environment.md) for
  overrides and recorded versions.
- Optional: `/dev/kvm` for KVM cells and `swtpm`/`swtpm_setup` for TPM cells.
  Without them, those cells are unavailable rather than failed.

## Page map

| Page | Use it for |
| --- | --- |
| [Environment](environment.md) | Recorded host/toolchain versions, required assets, unavailable-environment notes |
| [Build and run](build-and-run.md) | Build variants, targets, QEMU commands, artifact locations, ISO layout |
| [Test cases](test-cases.md) | Per-milestone test inventory from M0 through M54 |
| [Gate verification](gate-verification.md) | Historical M1–M38 milestone gate tables and evidence links; M39–M54 are in the [verification matrix](../status/verification-matrix.md) |
| [Panic and failure](panic-and-failure.md) | Historical panic, canary, and failure-path verification procedures |
| [Release and hardening](release-and-hardening.md) | Historical release-idle, signature, lockdown, and hardening gates |
| [Recorded matrices](recorded-matrices.md) | Archived M2–M32 recorded self-test matrices; current results are in the [verification matrix](../status/verification-matrix.md) |
| [Reproducibility](reproducibility.md) | Deterministic inputs, hash changes, and report regeneration |
| [Troubleshooting](troubleshooting.md) | Common build, boot, and verification failures |

## Result contract

- Ordinary self-test logs end with `[TEST] summary: 403 passed, 0 failed` when
  the suite passes.
- Release builds omit the in-kernel test suite and idle after the boot banner.
- Failure-path variants are expected to panic with a documented exit code.
- Host-side checks exit non-zero on failure; warnings in the kernel build are
  errors (`-Werror`).
- CI artifacts are written under `build/ci/artifacts` by default. Frozen
  evidence and manifests remain under `docs/evidence/stage1/`.

For exact command options and paths, see [build and run](build-and-run.md).
