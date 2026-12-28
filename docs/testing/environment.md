# Environment

This page records the host and toolchain used for the frozen M54 evidence,
lists the dependencies for each supported native host and build/test path, and
notes which checks cannot run when optional host facilities are missing. For
commands, see [build and run](build-and-run.md); for the current page index,
return to [testing](README.md).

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
default). The frozen M54 evidence and hashes describe only this Linux host and
toolchain.

## Supported native hosts

The kernel, userland, and loadable modules are freestanding x86-64 ELF images.
The build and test scripts support three native host environments:

- **Linux x86-64** using the distribution GCC/binutils toolchain, or an
  explicit `x86_64-elf-` cross toolchain.
- **macOS** (Intel or Apple Silicon) using Homebrew's `x86_64-elf-gcc` and
  `x86_64-elf-binutils` cross toolchain.
- **Windows** using MSYS2 UCRT64 (preferred over WSL2), with the
  `mingw-w64-ucrt-x86_64-x86_64-elf-gcc`,
  `mingw-w64-ucrt-x86_64-x86_64-elf-binutils`, and
  `mingw-w64-ucrt-x86_64-qemu` packages.

macOS and Windows require GNU GCC/binutils cross tools for the `x86_64-elf`
target rather than Clang/LLD: the kernel build uses GCC-specific code-generation
options such as `-mindirect-branch=*` and `-mstack-protector-guard=tls`. Linux
uses the native compiler because it already targets x86-64 ELF. On macOS the
system `/usr/bin/make` (GNU Make 3.81) is supported in addition to newer GNU
Make releases.

### Linux x86-64

Install the equivalents of these distribution packages (for example on
Debian/Ubuntu: `build-essential nasm xorriso python3 openssl qemu-system-x86
ovmf socat curl tar cpio`):

- GNU make, GCC, and GNU binutils (`ld`, `nm`, `readelf`, `objdump`, `size`,
  `addr2line`) targeting x86-64 ELF
- NASM, Python 3, OpenSSL command-line tool, `xorriso`, and `tar`/`curl`
- QEMU (`qemu-system-x86_64`) and edk2/OVMF firmware for UEFI cells
- Limine 12.12.0, preferably via `bash tools/setup-limine.sh` into
  `build/limine`; a distribution install with `limine` on `PATH` and assets in
  `/usr/share/limine` is also discovered

Linux is also the host for KVM (`/dev/kvm`), `swtpm` TPM cells, and the
specialized Secure Boot production-key tooling listed below.

### macOS

Install the cross toolchain and host tools with Homebrew:

```bash
brew install x86_64-elf-gcc x86_64-elf-binutils xorriso qemu nasm openssl@3 python
export OPENSSL="$(brew --prefix openssl@3)/bin/openssl"
```

`openssl@3` is keg-only, so exporting `OPENSSL` avoids resolving the obsolete
system OpenSSL. GNU `cpio` is not assumed to be present; the initramfs writer
falls back to the repository's standard-library Python implementation. On
macOS, `bash tools/setup-limine.sh` downloads the pinned Limine archive and
compiles the small `limine` host utility with the host C compiler (`HOST_CC`,
default `cc`). The target tool prefix defaults to `x86_64-elf-`.

QEMU TCG provides the portable execution path. `/dev/kvm`, `swtpm`, and
Secure Boot Firmware/tooling are not assumed on macOS. Homebrew QEMU may
provide only split `edk2-x86_64-code.fd`/`edk2-x86_64-vars.fd` firmware; the
harness discovers those paths for ordinary UEFI cells and also accepts
`OVMF_FD`, `OVMF_CODE`, or `OVMF_VARS` overrides.

### Windows (MSYS2 UCRT64)

Run commands from an MSYS2 UCRT64 shell. Install the MSYS packages `make nasm
xorriso python openssl socat curl tar ca-certificates` and the UCRT64 packages
`mingw-w64-ucrt-x86_64-x86_64-elf-gcc`,
`mingw-w64-ucrt-x86_64-x86_64-elf-binutils`, and
`mingw-w64-ucrt-x86_64-qemu` with `pacman`. The `x86_64-elf` tools are in the
UCRT64 environment and the target prefix defaults to `x86_64-elf-`.

`bash tools/setup-limine.sh` uses the official PE32 `limine.exe` from the
Limine archive and installs it with the boot assets in `build/limine`.
`tools/make-initramfs.sh` always uses the Python newc writer on Windows, and
script-driven path conversions go through `cygpath -m` when available. The
QEMU harness uses a TCP HMP monitor and the pure-Python monitor client instead
of Unix sockets/`socat`, and TCG is the expected QEMU accelerator. OVMF is not
assumed to be bundled with every QEMU package; set `OVMF_FD` or
`OVMF_CODE`/`OVMF_VARS` if discovery does not find a firmware image.

### Verification status and limits

The frozen M54 evidence, manifests, and performance/coverage baselines were
produced only on the recorded Linux host. The `portable-macos` and
`portable-windows` jobs in `.github/workflows/portable.yml` are configured to
build a release ISO, run `make verify`, and boot a BIOS/TCG release smoke cell
on those hosts; the `portable-linux` job runs the self-test build,
`make verify`, and BIOS/UEFI TCG self-test cells. A portable workflow run is
evidence only for its commit, runner, and configuration; do not assume a
platform passed until the corresponding job is green. TPM, KVM, and
production-key Secure Boot behavior on macOS/Windows, and Homebrew
limine-utility compilation details, remain unverified until exercised by a
matching run.

## Toolchain resolution and overrides

`mk/toolchain.mk` (included by the root `Makefile`, `user/Makefile`, and
`tools/fuzzer/Makefile`) and `tools/lib/host.sh` (sourced by shell build and
test scripts) provide one shared host/target configuration layer. They detect
the host OS (`linux`, `macos`, or `windows` from `OS=Windows_NT` or
`uname -s`), resolve target and host tools, discover Limine assets/utilities
and OVMF firmware, and export the selections so the kernel, separate userland
build, nested `make` invocations, and fuzzer use the same toolchain.

Target tool precedence is:

1. Explicit `TARGET_<TOOL>` (for example `TARGET_CC`) from the command line or
   environment.
2. Explicit `<TOOL>` (for example `CC`) from the command line or environment,
   ignoring GNU Make's built-in `default` `CC=cc`, `LD=ld`, `NM=nm`, and
   similar defaults.
3. `$(TARGET_PREFIX)<tool>`, where `TARGET_PREFIX` defaults to empty on Linux
   and `x86_64-elf-` on macOS and Windows.

The target variables are `TARGET_CC`, `TARGET_LD`, `TARGET_NM`, `TARGET_OBJDUMP`,
`TARGET_READELF`, `TARGET_SIZE`, and `TARGET_ADDR2LINE`; the resolved values
are also exposed as `CC`, `LD`, `NM`, `OBJDUMP`, `READELF`, `SIZE`, and
`ADDR2LINE`. The same precedence is implemented in
`tools/fuzzer/tools/campaign.py`.

| Variable | Default / resolution | Purpose |
| --- | --- | --- |
| `TARGET_PREFIX` | empty on Linux; `x86_64-elf-` on macOS/Windows | Prefix for target tools |
| `TARGET_CC`, `TARGET_LD`, `TARGET_NM`, `TARGET_OBJDUMP`, `TARGET_READELF`, `TARGET_SIZE`, `TARGET_ADDR2LINE` | platform prefix + `gcc`, `ld`, `nm`, `objdump`, `readelf`, `size`, `addr2line` | Explicit target toolchain overrides |
| `CC`, `LD`, `NM`, `OBJDUMP`, `READELF`, `SIZE`, `ADDR2LINE` | resolved target tools | Aliases used by build rules |
| `NASM` | `nasm` | x86-64 assembler |
| `HOST_CC` | `cc` | Compiles the Limine host utility on Linux/macOS; also used by `setup-limine.sh` |
| `PYTHON` | `python3`, falling back to `python` | Host scripts, cpio fallback, monitors, CI helpers |
| `XORRISO` | `xorriso` | ISO writer |
| `OPENSSL` | `openssl` | Certificate/key generation and anchor tooling |
| `QEMU` | `qemu-system-x86_64` | QEMU binary |
| `SOCAT` | `socat` | Optional HMP monitor client (Python fallback otherwise) |
| `SWTPM` | `swtpm` | Optional TPM 2.0 emulator for TPM cells |
| `CPIO` | `cpio` | Optional GNU cpio; Python newc fallback on failure/Windows |
| `LIMINE` | `<repo>/build/limine/limine` or `limine.exe`; otherwise `limine` from `PATH` | Limine host utility for `bios-install` (default resolved absolutely) |
| `LIMINE_DIR` | `<repo>/build/limine` when populated, Linux `/usr/share/limine` fallback | Limine boot assets (default resolved absolutely) |
| `LIMINE_CONF` | `limine.conf` | Boot configuration installed in the ISO |

`tools/test-qemu.sh` also accepts `BUILD_DIR`, `ISO`, `TIMEOUT`, `SMP_CPUS`,
`OVMF_FD`, `OVMF_CODE`, `OVMF_VARS`, `QEMU_CPU`, `QEMU_TCG_THREAD`,
`QEMU_TCG_TB_SIZE`, disk image paths/sizes, and the M11 host-peer port
variables; all are documented in [build and run](build-and-run.md).
`BUILD_DIR` selects the build directory and defaults to `build/selftest` for
the harness.

### Limine assets

`bash tools/setup-limine.sh` downloads the pinned v12.12.0 `limine-binary.tar.gz`
release asset (override `LIMINE_URL` for an offline mirror) and installs
`limine-bios.sys`, `limine-bios-cd.bin`, `limine-uefi-cd.bin`, `BOOTX64.EFI`,
`LICENSE`, and the `limine`/`limine.exe` host utility into `build/limine`. It
reuses an existing verified installation unless `--force` is passed, and
`--dir DIR` selects another destination. The makefiles and shell scripts
prefer `<repo>/build/limine` over system assets and resolve those defaults from
the repository root, so nested `make -C tools/fuzzer`/`user` builds and fuzz
campaigns see the same absolute paths; on Linux an existing system install in
`/usr/share/limine` and `limine` on `PATH` are still discovered when the local
directory is absent. Set `LIMINE` and `LIMINE_DIR` to override discovery; if
you set them to relative paths, use absolute paths when invoking nested make
directories.

### OVMF discovery

For ordinary UEFI cells the harness prefers an explicit `OVMF_FD` combined
image, then searches repository `build/ovmf`, common edk2/OVMF locations,
QEMU's adjacent/share directories, Homebrew paths, and MSYS2 `/ucrt64` QEMU
paths. If no combined image is found it falls back to a split
`OVMF_CODE`/`OVMF_VARS` pflash pair (including `edk2-x86_64-code.fd`/
`edk2-x86_64-vars.fd` candidates). Secure Boot cells require split firmware
with SMM support and can be overridden with `OVMF_CODE`/`OVMF_VARS`.

## Optional and unavailable facilities

| Facility | Missing behavior |
| --- | --- |
| `/dev/kvm` | Linux-only accelerator; the harness exits `77` and reports `SKIP`; TCG cells still run on every supported host. Local `make ci` selects TCG coverage when KVM is unavailable; hosted Linux CI may skip KVM entirely. |
| `swtpm` | TPM-backed expectations (`tpm`, `attest`, keyseal/revocation two-boot cells, and TPM denial cells that need a TPM socket) cannot run. This is an unavailable-environment condition, not a kernel test failure. |
| split OVMF Secure Boot firmware | Secure Boot cells cannot run; ordinary UEFI cells still use the combined image or split plain firmware. |
| `socat` | Not required for ordinary runs: the harness falls back to the Python monitor client over the Unix monitor socket, and uses a TCP monitor on Windows. |
| `cpio` | Not required: GNU cpio `--reproducible` is used when available and passes its probe; otherwise `tools/make-newc-cpio.py` emits the same newc archive layout and explicit executable modes. |
| `mtools`/`clang`/`lld-link`/`cert-to-efi-sig-list`/`sign-efi-sig-list`/`b2sum`/`mkfs.fat` | Production-key and Secure Boot image tooling cannot run; ordinary ISO builds and tests are unaffected. These specialized tools are not assumed on macOS/Windows. |
| monitor socket/port conflicts or busy host ports 39001–39005 | M11 network cells fail to reach the host peer; free the ports and host firewall before rerunning. |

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
