# Build and run

This page covers the current M54 build targets, artifact layout, QEMU harness,
ISO layout, and result contract. Install host dependencies from
[environment](environment.md); for test inventories and historical evidence,
return to [testing](README.md).

## Quick start

From the repository root:

```bash
make -j"$(nproc)" iso
TIMEOUT=1200 make test
```

`make iso` builds the default self-test kernel and its initramfs-only user
programs. `make test` runs the BIOS/TCG and UEFI/TCG cells through
`tools/test-qemu.sh`. The harness default timeout is 180 seconds, so use
`TIMEOUT=1200` (as shown) for full self-test cells. A single cell can be run
directly:

```bash
TIMEOUT=1200 tools/test-qemu.sh bios tcg
TIMEOUT=1200 tools/test-qemu.sh uefi tcg
TIMEOUT=1200 tools/test-qemu.sh bios kvm
TIMEOUT=1200 tools/test-qemu.sh uefi kvm
```

The harness signature is `tools/test-qemu.sh <bios|uefi> <tcg|kvm> [mode]`.
The default mode is `normal`. KVM returns exit `77` when `/dev/kvm` is not
readable and writable.

## Build variants

Build output is isolated by build kind. `BUILD_DIR` overrides the default
`build/<kind>` path.

| Command | Build kind and default directory | Result |
| --- | --- | --- |
| `make` or `make all` | `build/selftest` | Self-test kernel plus separate userland ELFs (and `fuzz.elf` when `FUZZ=1`) |
| `make iso` | `build/selftest` | Hybrid BIOS/UEFI ISO at `build/selftest/kernel.iso` |
| `make SELFTEST=0 iso` | `build/release` | Release/idle kernel and ISO |
| `make COVERAGE=1 iso` | `build/coverage` | 403-test kernel with trace-pc coverage collection |
| `make FUZZ=1 iso` | `build/fuzz` | Coverage-instrumented 403-test image with `/bin/fuzz` and `/etc/fuzz/corpus`; forces `SELFTEST=1` and `COVERAGE=1` |
| `make PANIC_TEST=1 iso` | `build/panic-test` | Deliberate page-fault panic image |
| `make PANIC_TEST=1 CANARY_TEST=1 iso` | `build/canary-test` | Deliberate kernel stack-canary image |
| `make PANIC_TEST=1 CANARY_TEST=2 iso` | `build/canary-module-test` | Deliberate module stack-canary image |
| `make fuzz-build` | `build/fuzz` by default | Fresh release kernel/ISO plus the separate `tools/fuzzer` guest and ISOs |
| `make clean` | — | Removes the entire `build/` directory |

The M54 self-test suite has 403 tests. The default target does not create an
ISO; `make iso` and `make test` do.

### Compiler and linker model

The kernel is a freestanding static ET_DYN/PIE linked at virtual address 0 and
relocated by Limine through `PT_DYNAMIC` and `.rela.dyn`. With
`kaslr: yes` Limine selects the runtime base. Kernel C objects use:

- `-std=gnu17 -O2 -g -ffreestanding`
- `-fPIE -mcmodel=small`
- `-fstack-protector-all -mstack-protector-guard=tls`
  `-mstack-protector-guard-reg=fs`
- `-finstrument-functions`
- `-fcf-protection=branch`
- `-mindirect-branch=thunk-extern -mindirect-branch-register`
- `-Wall -Wextra -Werror` and the repository warning set; warnings are errors

`COVERAGE=1` adds `-fsanitize-coverage=trace-pc`. Module objects use the kernel
C flags plus `-g0` and `-mindirect-branch=thunk-inline`, and are linked as
standalone `ET_REL` ELFs under `build/<kind>/modules/`. Loadable modules are
signed after `ld -r` with the M25/M31 RSA-2048 PKCS#1 v1.5 + SHA-256 trailer
and verified by the loader.

User programs are built separately by `user/Makefile` into
`build/<kind>/user/*.elf`; no user object or archive is linked into
`kernel.elf`. User images use `-fstack-protector-strong` with a global guard
symbol at fixed user VA `0x600000` and are not part of the kernel coverage or
instrumentation audit.

The build split lives under `mk/` and is included in order by the root
`Makefile`: configuration, sources, fixtures, kernel, images, tests, and fuzz
targets. Root `Makefile` defaults to `all`.

### Userland and initramfs artifacts

`user/Makefile` builds these programs: `init`, `m6test`, `m7test`, `m11test`,
`m13test`, `m14test`, `m15test`, `m16test`, `m17test`, `m20test`, `m29test`,
`m30test`, `m38test`, `specprobe`, `attestprobe`, `revocationctl`, `exectest`,
`sigtest`, `threadtest`, `mounttest`, and `perfprobe`; `FUZZ=1` adds `fuzz`.

`tools/make-initramfs.sh` builds a reproducible newc cpio archive from
`user/initramfs/` plus generated fixtures and the initramfs-only programs:

- `/bin/hello`, `/etc/motd`, and `/mnt` from the base stage
- `/bin/exectest`, `/bin/exectarget`, `/bin/execmutable`,
  `/bin/execnoexec`, `/bin/execbad`, `/bin/execwx`, and `/mnt/exectarget`
  from `tools/make-exec-fixtures.py`
- `/bin/sigtest`, `/bin/threadtest`, `/bin/mounttest`, `/bin/perfprobe`,
  `/bin/m29test`, `/bin/m30test`, `/bin/m38test`, `/bin/specprobe`,
  `/bin/attestprobe`, `/bin/revocationctl`
- `/bin/m31module`, `/bin/m36module`, `/bin/m45module`, and
  `/etc/revocations.bundle`
- `FUZZ=1` only: `/bin/fuzz` and `/etc/fuzz/corpus`

The generated M31, M36, and M45 module fixtures are signed initramfs artifacts,
not Limine boot modules.

### Artifacts and build directories

Each build directory contains the primary outputs plus generated intermediates:

```text
build/<kind>/kernel.elf          kernel ELF
build/<kind>/kernel.iso          hybrid ISO (after `make iso`)
build/<kind>/initramfs.cpio      newc initramfs archive
build/<kind>/user/*.elf          separate userland programs
build/<kind>/modules/*.elf       signed ET_REL test modules (five M12 modules plus fixtures)
build/<kind>/generated/          generated headers, revocation fixtures, keys, and tables
build/<kind>/logs/               QEMU serial, monitor, peer, and swtpm logs from the harness
```

With `FUZZ=1`, `build/<kind>/fuzz-corpus.bin` is also produced. With
`make fuzz`/`make fuzz-build`, the separate host-driven fuzzer uses
`tools/fuzzer/build/` for its guest/ISOs/logs and `FUZZ_BUILD_DIR` (default
`build/fuzz`) when `make fuzz-build` builds a fresh release kernel.

### Variant ISO targets

Variant images are written alongside the ordinary ISO in the selected
`BUILD_DIR`:

| Target | Image |
| --- | --- |
| `secureboot-iso` | `kernel-secureboot.iso` |
| `require-iso` | `kernel-require.iso` |
| `tpm-require-iso` | `kernel-tpm-require.iso` |
| `keyseal-require-iso` | `kernel-keyseal-require.iso` |
| `keyseal-pcr-iso` | `kernel-keyseal-pcr.iso` |
| `keyseal-pcr-require-iso` | `kernel-keyseal-pcr-require.iso` |
| `revocation-seed-iso` | `kernel-revocation-seed.iso` |
| `microcode-require-iso` | `kernel-microcode-require.iso` |
| `prod-secureboot-iso` | `kernel-prod-secureboot.iso` |
| `prod-release-iso` | `kernel-prod-release.iso` |
| `prod-rotation-iso` | `kernel-prod-rotation.iso` |
| `prod-old-reject-iso` | `kernel-prod-old-reject.iso` |
| `prod-reject-iso` | `kernel-prod-reject.iso` |

Production-key targets pass `PROD_SB=1` and require the external hierarchy in
`SECUREBOOT_KEY_DIR` (default `build/prod-keys`); missing material or a
test-labelled production subject fails before an image is emitted. Historical
gate procedures and marker details for these variants are retained in
[gate verification](gate-verification.md),
[release and hardening](release-and-hardening.md), and
[panic and failure](panic-and-failure.md).

## Running QEMU

Common make targets:

```bash
TIMEOUT=1200 make test        # BIOS + UEFI64, TCG
TIMEOUT=1200 make test-kvm    # BIOS + UEFI64, KVM
TIMEOUT=1200 make test-bios
TIMEOUT=1200 make test-uefi
TIMEOUT=1200 make test-bios-kvm
TIMEOUT=1200 make test-uefi-kvm
TIMEOUT=1200 make test-panic  # deliberate page-fault panic
TIMEOUT=1200 make test-canary # deliberate kernel stack-canary corruption
TIMEOUT=1200 make test-canary-module # deliberate module stack-canary corruption
make inspect                  # ELF layout, Limine requests, symbols
```

Direct harness invocations:

```bash
TIMEOUT=1200 tools/test-qemu.sh bios tcg
TIMEOUT=1200 tools/test-qemu.sh uefi tcg
TIMEOUT=1200 tools/test-qemu.sh bios kvm
TIMEOUT=1200 tools/test-qemu.sh uefi kvm
TIMEOUT=1200 tools/test-qemu.sh bios tcg panic
TIMEOUT=1200 tools/test-qemu.sh bios tcg canary
TIMEOUT=1200 tools/test-qemu.sh bios tcg canary-module
tools/test-qemu.sh bios tcg release
tools/test-qemu.sh uefi kvm keyseal-seal
tools/test-qemu.sh uefi kvm keyseal-unseal
tools/test-qemu.sh uefi kvm keyseal-fallback
tools/test-qemu.sh uefi kvm keyseal-require
tools/test-qemu.sh uefi kvm keyseal-tamper
tools/test-qemu.sh uefi kvm keyseal-pcr
tools/test-qemu.sh uefi kvm keyseal-pcr-require
```

The harness supports these modes (third argument):

- normal: `normal`
- failure and release: `panic`, `canary`, `canary-module`, `release`,
  `lockdown`
- module signature: `sig-unsigned`, `sig-tampered`
- Secure Boot: `secureboot`, `secureboot-require`, `secureboot-prod`,
  `secureboot-prod-release`, `secureboot-prod-reject`,
  `secureboot-rotation`, `secureboot-rotation-old`
- TPM, attestation, key sealing, microcode, and revocation: `tpm`,
  `attest`, `tpm-require`, `keyseal-seal`, `keyseal-unseal`,
  `keyseal-fallback`, `keyseal-require`, `keyseal-tamper`, `keyseal-pcr`,
  `keyseal-pcr-require`, `microcode-require`, `microcode-require-ok`,
  `revocation-seed`, `revocation-unseal`, `revocation-nobundle`
- coverage and fuzz: `coverage`, `fuzz`

Variant expectations select the matching image directly (for example
`secureboot` uses `kernel-secureboot.iso` and `revocation-seed` uses
`kernel-revocation-seed.iso`). Build the corresponding target first. The
`keyseal-seal` mode wipes its persistent media and TPM state; the
`keyseal-unseal`, `keyseal-tamper`, and `keyseal-pcr` modes require that state
to exist. Each accelerator uses its own persistent images and state directory.

### Harness topology and environment

The harness boots with QEMU `q35`, 512 MiB RAM, 4 CPUs by default
(`SMP_CPUS` overrides), `-serial stdio`, `-no-reboot`, and
`isa-debug-exit`. It attaches:

- ATA primary master swap image (fresh 16 MiB raw image by default)
- ATA primary slave KFS image (16 MiB, created if missing and reused)
- virtio-blk disk (16 MiB; normal/panic runs recreate it, release runs keep
  it across boots)
- A `pci-bridge` at `00:04.0` with an `e1000` at `01:01.0` and an
  `ivshmem-plain` device at `01:02.0`
- `virtio-keyboard-pci`, `virtio-net-pci`, and an `e1000e` at `00:08.0`
- `intel-iommu,intremap=on` and a `pcie-root-port` at `00:07.0` with hotplug
- A host network peer (`tools/m11-peer.py`) on TCP 39001, UDP 39002, DNS
  39003 for normal and panic runs, with QEMU host forwarding of TCP 39004 and
  UDP 39005 to the guest

Disk paths and sizes are overridable with `SWAP_IMAGE`, `SWAP_SIZE`,
`KFS_IMAGE`, `KFS_SIZE`, `VIRTIO_BLK_IMAGE`, and `VIRTIO_BLK_SIZE`.

TCG uses `-M q35 -accel tcg,thread=single -cpu max`; `QEMU_TCG_THREAD=multi`
and `QEMU_TCG_TB_SIZE=<MiB>` are optional tuning overrides. KVM uses
`-M q35,kernel-irqchip=split -accel kvm -cpu host`, which is required for VT-d
interrupt remapping; `QEMU_CPU` overrides the CPU model. TCG does not expose
VMX, so the M18 virtualization tests assert the documented unsupported path;
KVM with `-cpu host` executes the guests.

Ordinary UEFI cells use a fresh writable copy of the combined OVMF image
(`OVMF_FD`, default `/usr/share/edk2/x64/OVMF.4m.fd`). Secure Boot cells use
a fresh copy of `OVMF_VARS` (`OVMF_VARS`, default
`/usr/share/edk2/x64/OVMF_VARS.4m.fd`) with `OVMF_CODE`
(`/usr/share/edk2/x64/OVMF_CODE.secboot.4m.fd`) and SMM-enabled q35. TPM-backed
cells start `swtpm` on a unix socket and attach `tpm-crb`. If `swtpm` is not
installed, those cells cannot run; that is an environment limitation, not a
kernel failure.

The default timeout is 180 seconds (`TIMEOUT` overrides it). Full self-test
cells are usually run with larger timeouts: the recorded M54 matrix used
`TIMEOUT=1200`, coverage used `TIMEOUT=5400`, release cells used `TIMEOUT=600`
(recorded evidence) or `120` (KVM idle), and the two-boot revocation cells use
180–300 seconds. Serial logs are written under `build/<kind>/logs/`; monitor,
peer, and swtpm state live alongside them.

### One frozen build for the matrix

`make` regenerates `build_info.o` and relinks on each invocation, so final
ELF/ISO hashes change even with identical sources. To compare the four ordinary
cells under one build ID, build once and then invoke the harness directly
without another `make` in between:

```bash
make -j"$(nproc)" BUILD_DIR=build/m54-selftest SELFTEST=1 iso

BUILD_DIR=build/m54-selftest TIMEOUT=1200 tools/test-qemu.sh bios kvm
BUILD_DIR=build/m54-selftest TIMEOUT=1200 tools/test-qemu.sh uefi kvm
BUILD_DIR=build/m54-selftest TIMEOUT=1200 tools/test-qemu.sh bios tcg
BUILD_DIR=build/m54-selftest TIMEOUT=1200 tools/test-qemu.sh uefi tcg
```

Use a fresh build directory rather than `make clean` when earlier artifacts
must be preserved.

## Result contract

The kernel reports completion through QEMU's `isa-debug-exit` device:

| Kernel action | Port write | QEMU exit | Harness interpretation |
| --- | ---: | ---: | --- |
| `ktest_summary_and_exit`, no failures | `0x10` | 33 | candidate PASS |
| `ktest_summary_and_exit`, failures | `0x11` | 35 | FAIL |
| `kpanic` in self-test or panic-test | `0x11` | 35 | FAIL in normal mode; expected in panic mode |
| Timeout | — | 124 | FAIL except release/idle or fail-closed expectations |

Exit 33 alone is not trusted. Normal mode also requires the literal line
`[TEST] exit: PASS` and `[TEST] summary: 403 passed, 0 failed`. Failure-path
modes (`panic`, `canary`, `canary-module`, signature denial, lockdown denial,
Secure Boot denial, TPM/keyseal/microcode denial, and unsigned/tampered modules)
require exit `35`, the specific panic/failure markers, and the absence of a
self-test PASS marker as documented in the milestone evidence and retained
procedures. Release mode expects the idle banner and then timeout exit `124`,
with no `[TEST]` marker. See [panic and failure](panic-and-failure.md) and
[release and hardening](release-and-hardening.md) for the retained detailed
expectations.

Self-test logs also carry eight `[PERF] JSON` records (single-sample
`selftest` plus seven microbenchmarks) and one `perf:` aggregate before the
summary; release logs carry a one-sample boot-to-idle record and aggregate. Coverage runs carry the M52 dump markers; fuzz runs carry
M53 `[FUZZ]` markers. Expected negative-path warnings (intentional PMM/heap
rejections, the initial program's invalid-pointer probe, the deliberate module
fault) are test inputs, not regressions.

## ISO layout

`make iso` installs the kernel, the ten Limine user modules, the initramfs, and
the five M12 ET_REL test modules:

```text
/EFI/BOOT/BOOTX64.EFI
/boot/kernel.elf
/boot/init.elf
/boot/m6test.elf
/boot/m7test.elf
/boot/m11test.elf
/boot/m13test.elf
/boot/m14test.elf
/boot/m15test.elf
/boot/m16test.elf
/boot/m17test.elf
/boot/m20test.elf
/boot/initramfs.cpio
/boot/m12sample.elf
/boot/m12fault.elf
/boot/m12undef.elf
/boot/m12badver.elf
/boot/m12fail.elf
/boot/limine/limine.conf
/boot/limine/limine-bios.sys
/boot/limine/limine-bios-cd.bin
/boot/limine/limine-uefi-cd.bin
```

`limine.conf` lists sixteen module paths in order: `init.elf`, `m6test.elf`,
`m7test.elf`, `initramfs.cpio`, `m11test.elf`, the five `m12*.elf` modules,
`m13test.elf`, `m14test.elf`, `m15test.elf`, `m16test.elf`, `m17test.elf`,
and `m20test.elf`. The primary configuration uses `cmdline: m4`, `kaslr: yes`,
`measured_boot: yes`, and `timeout: 0`. All later initramfs-only programs and
fixtures are inside `/boot/initramfs.cpio`; no extra Limine module path is
added for M21–M54.

`tools/make-iso.sh` creates the ISO directory tree, calls `xorriso` with both
BIOS and UEFI El Torito images, then runs `limine bios-install`. The resulting
image has a protective MBR and GPT. The frozen M54 self-test ISO is
26,712,064 bytes with SHA-256
`799837267a822d52a5f48f8cba2623ec950dd5d59d998381a484d94b909e6b7b`; those
hashes identify the recorded evidence only because relinking changes final
build hashes.

## CI and automation

The M54 CI contract lives in `docs/ci-contract.json` and its generated header
`include/kernel/ci_contract.h`. Required checks are `build`, `docs`,
`tcg-matrix`, and `coverage`; optional/nightly jobs are `fuzz-smoke`,
`evidence-hashes`, and `nightly-kvm`. Run the required gates locally with:

```bash
make docs-check
make ci
```

`make ci` invokes `tools/ci-local.sh required` (docs, build, TCG matrix,
coverage). Other modes are `tools/ci-local.sh nightly-fuzz`,
`tools/ci-local.sh nightly-kvm`, and individual stages `build`, `docs`,
`tcg-matrix`, `coverage`, `fuzz-smoke`, `evidence-hashes`. Artifacts default
to `build/ci/artifacts` (`ci-logs`, `ci-coverage`, `ci-fuzz-corpus`,
`ci-perf`). `nightly-kvm` exits `77` when `/dev/kvm` is unavailable. Hosted
GitHub runners may lack `/dev/kvm`; no hosted KVM or full-fuzz result is
claimed. Performance budgets use `docs/perf-baseline.json` and
`tools/perf-budget.py`; coverage uses `docs/coverage-baseline.json` for KVM
cells and `docs/coverage-baseline-tcg.json` for hosted TCG cells with
`CI_COVERAGE_TOLERANCE=3.0` in local CI parity and the recorded 0.5 percentage
point evidence gate. See [reproducibility](reproducibility.md) and the
[current verification matrix](../status/verification-matrix.md) for recorded
results.
