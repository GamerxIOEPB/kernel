# x86-64 Kernel

A freestanding monolithic x86-64 kernel built from scratch and booted through
Limine 12.12.0 under BIOS and UEFI64. It exposes its own syscall ABI (not the
Linux ABI), with a separate freestanding userland, signed loadable modules,
and an in-kernel self-test suite. The current tree is the M54 completion state.

## Feature highlights

- Physical and virtual memory management, per-CPU EEVDF scheduling, VFS with
  tmpfs/KFS/overlay mounts, and a reproducible newc initramfs.
- PCI, virtio, ATA, e1000/e1000e, IOMMU, and a poll-driven IPv4/IPv6 TCP/UDP
  network stack.
- Ring-3 processes, threads, signals, `execve`, namespaces and containers,
  signed loadable modules, hardening controls, Intel VT-x/EPT guests, TPM key
  sealing and attestation, coverage-guided fuzzing, and performance probes.
- Hybrid BIOS/UEFI ISO images and a QEMU harness with TCG and KVM cells.

See the [architecture overview](docs/architecture/README.md) for design
details, the [status overview](docs/status/README.md) for recorded results,
and [limitations](docs/status/limitations.md) for explicit non-claims.

## Platform support

The kernel, userland, and modules are built as x86-64 ELF binaries with GNU GCC
and binutils. The build and test scripts run natively on:

- **Linux x86-64** with the distribution GCC/binutils toolchain, or an
  explicit `x86_64-elf-` cross toolchain.
- **macOS** (Intel or Apple Silicon) with Homebrew's `x86_64-elf-gcc` and
  `x86_64-elf-binutils` cross toolchain.
- **Windows** with MSYS2 UCRT64 and the
  `mingw-w64-ucrt-x86_64-x86_64-elf-gcc`,
  `mingw-w64-ucrt-x86_64-x86_64-elf-binutils`, and
  `mingw-w64-ucrt-x86_64-qemu` packages.

Linux is the recorded M54 evidence platform. The macOS and MSYS2 jobs in
`.github/workflows/portable.yml` are configured to run the same build and
release smoke path. KVM, `swtpm` TPM cells, and production-key Secure Boot
tooling remain Linux or specialized-host features; see
[environment](docs/testing/environment.md) for exact packages, overrides, and
unverified items.

## Prerequisites

Every host needs GNU make, NASM, Python 3, OpenSSL, xorriso, the pinned
Limine 12.12.0 assets and host utility, and QEMU (`qemu-system-x86_64`) plus
OVMF firmware for UEFI cells. macOS and Windows also need the `x86_64-elf`
GCC/binutils cross toolchain. Host and target tools can be overridden as
described in [environment](docs/testing/environment.md).

Prepare Limine 12.12.0 in `build/limine` (downloads the pinned archive and
builds the host utility on Linux/macOS, or installs the bundled `limine.exe` on
Windows/MSYS2):

```bash
bash tools/setup-limine.sh
```

On macOS, install the base tools with Homebrew and point OpenSSL at the
keg-only package:

```bash
brew install x86_64-elf-gcc x86_64-elf-binutils xorriso qemu nasm openssl@3 python
export OPENSSL="$(brew --prefix openssl@3)/bin/openssl"
```

On Windows, use an MSYS2 UCRT64 shell. Install the MSYS packages `make nasm
xorriso python openssl socat curl tar ca-certificates` and the UCRT64 packages
`mingw-w64-ucrt-x86_64-x86_64-elf-gcc`,
`mingw-w64-ucrt-x86_64-x86_64-elf-binutils`, and
`mingw-w64-ucrt-x86_64-qemu`.

## Building

From the repository root:

```bash
make -j4 iso                 # self-test hybrid ISO at build/selftest/kernel.iso
make -j4 SELFTEST=0 iso      # release/idle kernel and ISO at build/release/
make -j4 COVERAGE=1 iso      # coverage-instrumented self-test image
make -j4 FUZZ=1 iso          # coverage-guided fuzz image at build/fuzz/
make verify                  # verify ELF contracts and hybrid ISO layout
```

`make` builds the kernel and separate userland ELFs; no user object is linked
into `kernel.elf`. `make verify` runs the portable `verify-elf` and `verify-iso`
checks (`make verify-elf` and `make verify-iso` are also available). Use
`BUILD_DIR=<dir>` to isolate outputs. For portable parallel job selection,
source `tools/lib/host.sh` and use `make -j"$(host_cpu_count)" iso`. Build
variants, artifact layout, and toolchain overrides are documented in
[build and run](docs/testing/build-and-run.md).

## Running

Boot the self-test ISO with QEMU TCG, using `TIMEOUT=1200` for full self-test
cells:

```bash
TIMEOUT=1200 make test        # BIOS + UEFI64 under QEMU TCG
TIMEOUT=1200 make test-kvm    # BIOS + UEFI64 under QEMU KVM (Linux with /dev/kvm)
TIMEOUT=1200 bash tools/test-qemu.sh bios tcg
```

TCG works on every supported host. KVM and `/dev/kvm` are Linux-specific; the
harness exits `77` when KVM is unavailable. A single cell can be run directly
with `bash tools/test-qemu.sh <bios|uefi> <tcg|kvm> [mode]`; release smoke
tests use the `release` mode. Optional TPM (`swtpm`), split OVMF Secure Boot,
and monitor-injection facilities are described in
[environment](docs/testing/environment.md) and
[troubleshooting](docs/testing/troubleshooting.md).

## Documentation

- [Documentation index](docs/README.md)
- [Build and run](docs/testing/build-and-run.md)
- [Testing overview](docs/testing/README.md)
- [Status overview](docs/status/README.md) and [limitations](docs/status/limitations.md)
- [Architecture](docs/architecture/README.md)
- [Syscall fuzzer](tools/fuzzer/README.md)

Run `make docs-check` after editing documentation.

## Licensing and contributing

- Repository: <https://github.com/GamerxIOEPB/kernel.git>
- This repository has no `LICENSE` or `COPYING` file, and this README does not
  declare a project-wide license. Ask the repository owner before
  redistributing project code.
- [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) records the licenses of the
  two vendored components (the 0BSD Limine protocol header and the
  public-domain 8x8 font) and notes that host-installed build dependencies are
  not redistributed here.
- The committed keys under `certs/` are test-only fixtures, not production
  trust material; see [certs/README.md](certs/README.md).
- There is no `CONTRIBUTING.md`. Before proposing a change, run the checks
  relevant to it: `make docs-check` for documentation, `make verify` for build
  artifacts, `make test` or `make test-kvm` (with `TIMEOUT=1200` for full
  self-test cells) for kernel boot tests, and `make ci` for the required local
  CI parity path. Failure-path and hardening variants are documented under
  [testing](docs/testing/README.md).
