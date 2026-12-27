# x86-64 Kernel

A freestanding monolithic x86-64 kernel built from scratch and booted through
Limine 12.12.0 under BIOS and UEFI64. The current tree is at **M54**, which
completes Stage 13 for the recorded scope. It exposes a custom 85-call syscall
ABI (not the Linux ABI) and runs a 403-test in-kernel self-test suite.

The kernel owns its physical frame allocator, per-process 4-level page tables,
heap and slab, preemptive per-CPU EEVDF scheduler, VFS with tmpfs/KFS/overlay
mounts and a reproducible initramfs, block-device layer, PCI/virtio/ATA/e1000
drivers, IOMMU, poll-driven IPv4/IPv6 TCP/UDP stack, ring-3 process, thread,
signal, and `execve` support, signed loadable modules, namespaces and
containers, Intel VT-x/EPT guests, hardening controls, TPM key sealing and
attestation, coverage-guided fuzzing, and calibrated-TSC performance probes.
Current verification covers BIOS and UEFI64 firmware under QEMU TCG and KVM
with four emulated CPUs; see the [status overview](docs/status/README.md) for
recorded results and [limitations](docs/status/limitations.md) for explicit
non-claims.

## Status

M0 through M54 are complete for the recorded scope. M54 adds calibrated-TSC
performance probes, cell-specific TCG/KVM budgets, a versioned baseline, and a
shared CI contract with hosted and local parity. Required CI checks are
`build`, `docs`, `tcg-matrix`, and `coverage`; `fuzz-smoke`, `evidence-hashes`,
and `nightly-kvm` are optional or nightly jobs. M50–M54 add no syscall, so the
ABI remains at 85 calls.

- [Verification matrix](docs/status/verification-matrix.md) — per-milestone
  test counts, cell results, and evidence links.
- [Milestone notes](docs/status/milestone-notes.md) — delivered-scope notes
  for M50–M54.
- [Stage 13 plan](docs/plans/stage13.md) — completed M43–M54 scope and gates.

## Platform support

Linux x86-64 is the only tested native host. The build relies on Linux host
tools, paths, and QEMU; macOS and Windows are not natively supported or
tested. As a practical alternative, use a Linux virtual machine or container,
or WSL2 on Windows, and install the Linux toolchain and firmware there. Those
alternative host setups were not exercised in the recorded test matrix.

Required build and test tools:

- GNU make, GCC, GNU binutils (`ld`, `nm`, `readelf`, `objdump`), NASM,
  Python 3, OpenSSL command-line tool, `cpio`, `xorriso`, and `mtools`
- Limine 12.12.0 host command (`limine`, resolved from `PATH`) with assets in
  `/usr/share/limine` (overridable with `LIMINE` and `LIMINE_DIR`)
- QEMU (`qemu-system-x86_64`) and combined OVMF at
  `/usr/share/edk2/x64/OVMF.4m.fd` (overridable with `OVMF_FD`)

Optional facilities: `/dev/kvm` for KVM cells, `socat` for monitor-injected
tests, `swtpm` for TPM-backed cells, split OVMF code/variable images for Secure
Boot cells, and `clang`, `lld-link`, `cert-to-efi-sig-list`,
`sign-efi-sig-list`, `b2sum`, and `mkfs.fat` for production-key Secure Boot
image tooling. Missing optional facilities make the corresponding cells
unavailable rather than turned into kernel failures. See
[environment](docs/testing/environment.md) for the recorded versions and
overrides, and [troubleshooting](docs/testing/troubleshooting.md) for common
host issues.

## Quick start

From the repository root:

```bash
make -j"$(nproc)" iso
TIMEOUT=1200 make test
TIMEOUT=1200 make test-kvm  # BIOS + UEFI64 under QEMU KVM, when /dev/kvm is available
make fuzz             # syscall-fuzz the newest release build
make fuzz-build       # fresh release kernel in build/fuzz + fuzzer guest
make docs-check
make ci
```

`make iso` builds the default self-test image at `build/selftest/kernel.iso`.
`make test` boots the BIOS/TCG and UEFI/TCG cells through `tools/test-qemu.sh`;
`make test-kvm` runs the same two firmware cells under KVM. The harness
default timeout is 180 seconds, so the full self-test cells can need the
larger `TIMEOUT=1200` shown above. A single cell can be run directly with
`tools/test-qemu.sh <bios|uefi> <tcg|kvm> [mode]`:

```bash
TIMEOUT=1200 tools/test-qemu.sh bios tcg
TIMEOUT=1200 tools/test-qemu.sh uefi kvm
```

The default mode is `normal`. KVM exits `77` when `/dev/kvm` is not readable
and writable. `make docs-check` validates documentation, links, milestone
specs, CI contract data, performance-budget fixtures, and evidence hashes;
`make ci` runs the four required local CI checks (`build`, `docs`,
`tcg-matrix`, `coverage`). See [build and run](docs/testing/build-and-run.md)
for build variants, harness modes, the ISO layout, and the exact result
contract.

`make fuzz` drives the in-tree harness in `tools/fuzzer`. It selects the newest
release build under `build/` (set `FUZZ_KERNEL_BUILD=build/<dir>` to pin one),
uses that build's kernel, ISO root, and userland objects, and leaves its own
guest/ISOs/logs under `tools/fuzzer/build/`. `make fuzz-build` builds a fresh
release kernel in `build/fuzz` (override with `FUZZ_BUILD_DIR=...`), which the
next `make fuzz` then picks up as the newest build. See
`tools/fuzzer/README.md` for campaign options and
`tools/fuzzer/docs/DESIGN.md` for the execution model.

This host-driven fuzzer is separate from the M53 in-kernel coverage-guided
flow built with `FUZZ=1 make iso`. See the
[syscall fuzzer documentation](tools/fuzzer/README.md) and
[test cases](docs/testing/test-cases.md) for both workflows.

## Build variants and artifacts

`BUILD_DIR` overrides the default `build/<kind>` directory for any build.

| Command | Default build directory | Output |
| --- | --- | --- |
| `make` or `make all` | `build/selftest` | Self-test kernel plus separate userland ELFs |
| `make iso` | `build/selftest` | Hybrid BIOS/UEFI ISO at `build/selftest/kernel.iso` |
| `make SELFTEST=0 iso` | `build/release` | Release/idle kernel and ISO |
| `make COVERAGE=1 iso` | `build/coverage` | 403-test kernel with trace-pc coverage collection |
| `make FUZZ=1 iso` | `build/fuzz` | Coverage-instrumented 403-test image with `/bin/fuzz` and `/etc/fuzz/corpus`; forces `SELFTEST=1` and `COVERAGE=1` |
| `make fuzz-build` | `build/fuzz` by default | Fresh release kernel/ISO plus the separate `tools/fuzzer` guest and ISOs |
| `make PANIC_TEST=1 iso` | `build/panic-test` | Deliberate page-fault panic image |
| `make clean` | — | Remove the entire `build/` directory |

Artifacts are isolated by build kind and contain:

```text
build/<kind>/kernel.elf          kernel ELF
build/<kind>/kernel.iso          hybrid ISO (after `make iso`)
build/<kind>/initramfs.cpio      newc initramfs archive
build/<kind>/user/*.elf          separate userland programs
build/<kind>/modules/*.elf       signed ET_REL test modules and fixtures
build/<kind>/generated/          generated headers, fixtures, keys, and tables
build/<kind>/logs/               QEMU serial, monitor, peer, and swtpm logs
build/ci/artifacts/              local CI logs, coverage, fuzz, and perf output
tools/fuzzer/build/              fuzzer guest, ISOs, and logs
```

Variant ISO targets (`secureboot-iso`, `require-iso`, `tpm-require-iso`,
`keyseal-*-iso`, `revocation-seed-iso`, `microcode-require-iso`, and the
production/rotation/reject targets) write their images alongside the ordinary
ISO in the selected build directory. Production-key targets require an
external key hierarchy and fail before emitting an image if it is missing or
test-labelled. See [build and run](docs/testing/build-and-run.md) for the
complete target table and QEMU topology.

## Documentation

Start at the [documentation index](docs/README.md).

| Document | Contents |
| --- | --- |
| [Architecture](docs/architecture/README.md) | Boot and memory, storage/devices/networking, modules and isolation, core subsystems, build ownership, and milestone evolution |
| [Testing](docs/testing/README.md) | Environment, build and run, test cases, gate verification, failure paths, release hardening, reproducibility, and troubleshooting |
| [Status](docs/status/README.md) | Current snapshot, milestone notes and gates, verification matrix, limitations, provenance, and history |
| [Plans](docs/plans/README.md) | Completed Stage 11, Stage 12, and Stage 13 plan records |
| [Frozen evidence](docs/evidence/stage1/README.md) | Per-milestone logs, manifests, hashes, and environment records |
| [Milestone workflow](docs/milestones/README.md) | Milestone documentation specs and fragments |
| [Third-party notices](THIRD_PARTY_NOTICES.md) | Vendored Limine header and public-domain font provenance/licensing |
| [Test certificates](certs/README.md) | Committed test-only signing key fixtures; not production trust anchors |
| [Syscall fuzzer](tools/fuzzer/README.md) | Host-driven black-box fuzzer usage, findings, and [design](tools/fuzzer/docs/DESIGN.md) |

Historical pages and frozen evidence describe the milestone that produced
them and are not rewritten to match later layouts. Run `make docs-check` after
editing documentation.

## Repository layout

```text
Makefile, mk/              build entry and split rules (config, sources,
                           fixtures, kernel, images, tests, fuzz)
include/                   freestanding headers and kernel interfaces
uapi/                      shared syscall and ABI headers (syscall, kmod, trace,
                           fuzz, attest, revocation, spec, specprobe)
kernel/                    kernel sources: arch/x86_64, mm, fs, net, drivers,
                           crypto, debug, lib, and per-milestone tests
user/                      separate freestanding user programs, initramfs
                           staging, linker script, and own Makefile
modules/                   five ET_REL Limine test modules, M31/M36/M45 module
                           fixtures, and shared module headers
certs/                     committed test-only signing key fixtures
tools/                     build, ISO, signing, verification, coverage, and CI
                           helper scripts
tools/fuzzer/             deterministic syscall fuzzer (guest, host, findings)
third_party/               pinned 0BSD Limine protocol header and
                           public-domain 8x8 font
docs/                      architecture, testing, status, plans, milestone
                           records, and frozen Stage 1 evidence
tests/host/                host-test directory (currently empty)
```

The userland and kernel are separate builds: no user object or archive is
linked into `kernel.elf`, and the custom user/kernel ABI lives in `uapi/`.

## Repository and licensing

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
  relevant to it: `make docs-check` for documentation, `make test` or
  `make test-kvm` (with `TIMEOUT=1200` for the full suite) for kernel boot
  tests, and `make ci` for the required local CI parity path. Failure-path and hardening variants are documented under
  [testing](docs/testing/README.md).
