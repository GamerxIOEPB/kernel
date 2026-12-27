# Environment

This page records the host and toolchain used for the frozen M54 evidence,
lists the dependencies for each build and test path, and notes which checks
cannot run when optional host facilities are missing. For commands, see
[build and run](build-and-run.md); for the current page index, return to
[testing](README.md).

## Recorded M54 environment

The recorded M54 evidence was produced on an x86-64 Linux host with the
following versions. Details and hashes are in
[`m54-environment.txt`](../evidence/stage1/m54-environment.txt) and
[`m54-manifest.txt`](../evidence/stage1/m54-manifest.txt).

| Component | Recorded M54 value |
| --- | --- |
| Host | CachyOS (Arch-based), x86-64, Intel Core i5-7200U, 4 logical CPUs, VT-x |
| Host kernel | Linux 7.3.9-1-cachyos |
| Compiler | GCC 16.2.1 |
| Linker | GNU ld 2.47 |
| Assembler | NASM 3.02 |
| Emulator | QEMU 11.2.0 |
| Bootloader | Limine 12.12.0 at `/usr/bin/limine`; assets in `/usr/share/limine` |
| TPM emulator | swtpm (`--tpm2`, unix socket, `tpm-crb`) |
| ISO tool | xorriso 1.5.8.pl02 |
| UEFI firmware | OVMF 202611: `/usr/share/edk2/x64/OVMF.4m.fd` |
| Secure Boot firmware | Split `OVMF_CODE.secboot.4m.fd` and `OVMF_VARS.4m.fd`, SMM-enabled q35 |
| Host verifier | Python 3.14.10 and dependency-free `tools/verify-quote.py` 1.0 |
| Signing and FAT tools | OpenSSL 4.1.1 CLI, `cert-to-efi-sig-list`, `sign-efi-sig-list`, mtools |
| Secure Boot image tooling | `clang`, `lld-link`, `b2sum`, `mkfs.fat`; no `sbsign` or `osslsigncode` |

QEMU was the only execution environment in the recorded matrix. Physical
hardware was not exercised, and the recorded QEMU CPU models do not expose CET,
so the CET-less fallback is the recorded path. KVM cells depend on host CPU
features and the host kernel; TCG uses a software CPU model (`-cpu max` by
default).

## Required host tools

The build is a Linux-hosted x86-64 build. A Linux x86-64 environment is the
only tested native platform; macOS and Windows are not tested native hosts.
Use a Linux virtual machine or container, or WSL2 on Windows, as described in
the [root README](../../README.md).

Base build and ISO dependencies:

- GNU make
- GCC and GNU binutils (`ld`, `nm`, `readelf`, `objdump` for coverage reports)
- NASM
- Python 3
- OpenSSL command-line tool
- `xorriso`
- `cpio`
- Limine 12.12.0 host command and assets (`limine-bios.sys`,
  `limine-bios-cd.bin`, `limine-uefi-cd.bin`, `BOOTX64.EFI`)
- `mtools` (`mcopy`, `mmd`) and `mtools`-adjacent FAT tooling where secure
  boot images are built

Test and harness dependencies:

- `qemu-system-x86_64`
- OVMF combined image for ordinary UEFI cells
- split OVMF code and variable-store images for Secure Boot cells
- `socat` for HMP monitor injections (keyboard, hotplug, AER)
- Python 3 for `tools/m11-peer.py` and the host checkers
- `/dev/kvm` readable and writable for KVM cells
- `swtpm` (and its setup workflow) for TPM-backed cells

Secure Boot production-key and image targets also use `clang`, `lld-link`,
`cert-to-efi-sig-list`, `sign-efi-sig-list`, `b2sum`, and `mkfs.fat`.

### Tool overrides

The makefiles accept these overrides:

| Variable | Default | Purpose |
| --- | --- | --- |
| `CC`, `LD`, `NASM`, `NM` | `gcc`, `ld`, `nasm`, `nm` | Cross-prefix or alternate toolchain |
| `PYTHON` | `python3` | Host scripts |
| `XORRISO` | `xorriso` | ISO writer |
| `LIMINE` | `limine` | Limine host binary used by `bios-install`, resolved from `PATH` or set to an explicit path |
| `LIMINE_DIR` | `/usr/share/limine` | Limine boot assets |
| `LIMINE_CONF` | `limine.conf` | Boot configuration installed in the ISO |

`tools/test-qemu.sh` accepts environment overrides including `OVMF_FD`,
`OVMF_CODE`, `OVMF_VARS`, `QEMU_CPU`, `QEMU_TCG_THREAD`,
`QEMU_TCG_TB_SIZE`, `TIMEOUT`, `SMP_CPUS`, disk image paths/sizes, and the
host-peer port numbers. `BUILD_DIR` selects the build directory and defaults
to `build/selftest` for the harness.

## Optional and unavailable facilities

| Facility | Missing behavior |
| --- | --- |
| `/dev/kvm` | The harness exits `77` and reports `SKIP`; TCG cells still run. Local `make ci` selects TCG coverage when KVM is unavailable; hosted CI may skip KVM entirely. |
| `swtpm` | TPM-backed expectations (`tpm`, `attest`, keyseal/revocation two-boot cells, and TPM denial cells that need a TPM socket) cannot run. This is an unavailable-environment condition, not a kernel test failure. |
| split OVMF Secure Boot firmware | Secure Boot cells cannot run; ordinary UEFI cells still use the combined image. |
| `socat` | Keyboard, hotplug, and AER monitor injection is skipped and the corresponding tests fail. |
| `socat`/monitor socket conflicts or busy host ports 39001–39005 | M11 network cells fail to reach the host peer; free the ports and host firewall before rerunning. |

Coverage, fuzzing, and performance evidence are tied to the recorded build,
cell, and host. They are not universal claims. See
[reproducibility](reproducibility.md) for the exact reproduction rules and
[limitations](../status/limitations.md) for current non-claims.

## Historical environment records

Every milestone retains its original environment record under
`docs/evidence/stage1/`. The complete index is
[`docs/evidence/stage1/README.md`](../evidence/stage1/README.md). Key
current-facing records:

- [M54 environment](../evidence/stage1/m54-environment.txt) and
  [manifest](../evidence/stage1/m54-manifest.txt)
- [M53 evidence index](../evidence/stage1/README.md) and frozen
  `m53-*` evidence files
- [M52 evidence index](../evidence/stage1/README.md) and frozen
  `m52-*` evidence files
- [M48 environment](../evidence/stage1/m48-environment.txt) and
  [manifest](../evidence/stage1/m48-manifest.txt)
- [M47 environment](../evidence/stage1/m47-environment.txt) and
  [manifest](../evidence/stage1/m47-manifest.txt)
- [M46 environment](../evidence/stage1/m46-environment.txt) and
  [manifest](../evidence/stage1/m46-manifest.txt)
- [M45 environment](../evidence/stage1/m45-environment.txt) and
  [manifest](../evidence/stage1/m45-manifest.txt)
- [M44 environment](../evidence/stage1/m44-environment.txt) and
  [manifest](../evidence/stage1/m44-manifest.txt)
- [M43 environment](../evidence/stage1/m43-environment.txt) and
  [manifest](../evidence/stage1/m43-manifest.txt)
- [M42 environment](../evidence/stage1/m42-environment.txt) and
  [manifest](../evidence/stage1/m42-manifest.txt)
- [M32 environment](../evidence/stage1/m32-environment.txt)
- [Stage 1 baseline environment](../evidence/stage1/environment.txt)

Frozen environment records describe the milestone that produced them and are
not edited to match later source layouts or tool versions.
