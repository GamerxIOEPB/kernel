# Testing

The kernel has one in-kernel self-test suite with 403 tests, a QEMU boot
harness for multiple firmware/accelerator cells and variant images, host-side
checkers, and a local CI parity runner. The tests are not a separate host test
binary: they boot inside the kernel under QEMU and report `[TEST]` lines.

## Quick path

Set up the toolchain and Limine 12.12.0 as described in
[environment](environment.md), then build and run the default self-test image
from the repository root (any supported native host):

```bash
bash tools/setup-limine.sh
make -j4 BUILD_DIR=build/selftest SELFTEST=1 iso
make verify SELFTEST=1 BUILD_DIR=build/selftest
TIMEOUT=1200 bash tools/test-qemu.sh bios tcg
```

To run both BIOS and UEFI64 TCG cells through make, use
`TIMEOUT=1200 make test`; use `TIMEOUT=1200 make test-kvm` on Linux when
`/dev/kvm` is available. The harness default timeout is 180 seconds, which can
cut off a full TCG self-test cell before it completes. TCG is the portable
accelerator for Linux, macOS, and Windows/MSYS2; KVM and `swtpm` TPM cells are
Linux/specialized-host facilities.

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

Fresh checkouts can exercise builds and tests on Linux, macOS, and MSYS2 via
the portable workflow jobs (`portable-linux`, `portable-macos`,
`portable-windows`) in `.github/workflows/portable.yml`; see
[build and run](build-and-run.md) for job and artifact details. A platform is
verified only after its job passes for that commit. Local macOS and Windows
hosts were not available for the frozen M54 evidence, so those configurations
remain CI-verified only once the workflow runs.

## Prerequisites

- **Linux x86-64:** GCC/binutils targeting x86-64 ELF, GNU make, NASM,
  Python 3, OpenSSL, xorriso, QEMU (`qemu-system-x86_64`), and OVMF for UEFI
  cells. Optional: `/dev/kvm`, `swtpm`/`swtpm_setup`, `socat`, GNU `cpio`,
  and the specialized Secure Boot tooling.
- **macOS:** Homebrew `x86_64-elf-gcc`, `x86_64-elf-binutils`, xorriso, qemu,
  nasm, `openssl@3` (set `OPENSSL` to the keg-only tool), and python. A host C
  compiler (`HOST_CC`, default `cc`) builds the Limine utility.
- **Windows:** MSYS2 UCRT64 with MSYS `make nasm xorriso python openssl socat
  curl tar ca-certificates` and UCRT64
  `mingw-w64-ucrt-x86_64-x86_64-elf-gcc`,
  `mingw-w64-ucrt-x86_64-x86_64-elf-binutils`, and
  `mingw-w64-ucrt-x86_64-qemu`.
- **Limine:** run `bash tools/setup-limine.sh` to populate `build/limine` with
  pinned 12.12.0 assets and the `limine`/`limine.exe` host utility. Linux hosts
  may instead use a system install (`limine` on `PATH`, assets in
  `/usr/share/limine`). See [environment](environment.md) for discovery and
  overrides.
- Optional facilities: `/dev/kvm` for KVM cells, `swtpm`/`swtpm_setup` for TPM
  cells, split OVMF firmware for Secure Boot cells, and `socat` (Python monitor
  client fallback is built in). Without them, those cells are unavailable
  rather than failed; GNU `cpio` is optional because the portable Python newc
  writer matches it.

## Page map

| Page | Use it for |
| --- | --- |
| [Environment](environment.md) | Recorded host/toolchain versions, per-platform prerequisites, tool overrides, unavailable-environment notes |
| [Build and run](build-and-run.md) | Build variants, targets, verify commands, QEMU commands, artifact locations, ISO layout, CI automation |
| [Test cases](test-cases.md) | Per-milestone test inventory from M0 through M54 |
| [Gate verification](gate-verification.md) | Historical M1–M38 milestone gate tables and evidence links; M39–M54 are in the [verification matrix](../status/verification-matrix.md) |
| [Panic and failure](panic-and-failure.md) | Historical panic, canary, and failure-path verification procedures |
| [Release and hardening](release-and-hardening.md) | Historical release-idle, signature, lockdown, and hardening gates |
| [Recorded matrices](recorded-matrices.md) | Archived M2–M32 recorded self-test matrices; current results are in the [verification matrix](../status/verification-matrix.md) |
| [Reproducibility](reproducibility.md) | Deterministic inputs, host/toolchain variance, hash changes, and report regeneration |
| [Troubleshooting](troubleshooting.md) | Common build, boot, and verification failures across Linux, macOS, and MSYS2 |

## Result contract

- Ordinary self-test logs end with `[TEST] summary: 403 passed, 0 failed` when
  the suite passes.
- Release builds omit the in-kernel test suite and idle after the boot banner.
- Failure-path variants are expected to panic with a documented exit code.
- Host-side checks exit non-zero on failure; warnings in the kernel build are
  errors (`-Werror`).
- `make verify-elf` and `make verify-iso` (`make verify`) check ELF contracts
  and hybrid ISO layout without relying on host-specific tool output.
- CI artifacts are written under `build/ci/artifacts` by default. Frozen
  evidence and manifests remain under `docs/evidence/stage1/`.

For exact command options, toolchain overrides, and paths, see
[build and run](build-and-run.md) and [environment](environment.md).
