# Reproducibility

This page explains how to reproduce recorded builds and evidence, what varies
between runs, and where the frozen records live. For host dependencies see
[environment](environment.md); for target and harness options see
[build and run](build-and-run.md); for the current result summary see the
[verification matrix](../status/verification-matrix.md).

## Deterministic inputs and varying outputs

- `build/<kind>/kernel/build_info.o` (compiled from `kernel/build_info.c`) is
  regenerated at link time and `make` relinks on each invocation, so final ELF
  and ISO hashes change between links even with identical sources. Hashes in
  manifests identify the recorded evidence only.
- The target must be GNU GCC/binutils for x86-64 ELF (native on Linux, or an
  `x86_64-elf-` cross toolchain on macOS/MSYS2, selected by
  `mk/toolchain.mk`/`tools/lib/host.sh` or overridden with `TARGET_*`/`CC`/
  `LD`/binutils variables). Different GCC/binutils versions, host OSes,
  assemblers, and linker builds can change object layout, instruction
  selection, and build metadata even with identical sources.
- The build consumes the host's GCC/binutils/NASM, Limine 12.12.0 host utility
  and assets, xorriso, optional cpio, OVMF, QEMU, and (for selected cells)
  swtpm and OpenSSL. These host assets are not vendored. The Limine protocol
  header and the font are vendored and pinned. `bash tools/setup-limine.sh`
  prepares pinned Limine 12.12.0 assets and utility under `build/limine` by
  default (compiling the host utility with `HOST_CC` on Linux/macOS, or using
  the bundled `limine.exe` on Windows); system Linux assets remain a fallback.
- `tools/make-initramfs.sh` uses GNU `cpio --reproducible` when available and
  it passes its probe; otherwise (including on Windows/MSYS2) it uses
  `tools/make-newc-cpio.py`, which emits the same tested newc layout (uppercase
  hex fields, normalized directory/regular-file link counts) and honors
  `INITRAMFS_EXECUTABLES`. This parity was verified on the recorded Linux host
  with GNU cpio 2.15, not on every host/tool version.
- KVM results depend on host CPU features and the host kernel. TCG `-cpu max`
  provides a software CPU model independent of the host. Both accelerators are
  recorded in the ordinary matrix; guest topology defaults to four CPUs with a
  static limit of eight. Portable QEMU TCG runs on Linux, macOS, and
  Windows/MSYS2, but TCG emulation speed and instruction-level timing differ
  by host hardware and QEMU build; release/coverage/perf timings are not
  portable reproducibility guarantees.
- QEMU UEFI/KVM runs have historically shown occasional pre-kernel
  Limine/OVMF stalls that are not kernel test failures. If a run stalls before
  the kernel banner, retry before treating it as a regression.
- The coverage collector is a lossy hashed trace-pc collector. A clean rerun
  can differ by a branch in a small subsystem. The recorded evidence gate in
  `m54-coverage.txt` uses a 0.5 percentage-point tolerance; local CI parity in
  `tools/ci-local.sh` uses `CI_COVERAGE_TOLERANCE=3.0`, and hosted TCG coverage
  compares against `docs/coverage-baseline-tcg.json` instead of the KVM
  baseline `docs/coverage-baseline.json`.
- Performance budgets in `docs/perf-baseline.json` are regression alarms for
  the recorded tree, host, and cells, not universal performance guarantees
  across hosts, toolchains, or accelerators.
- The M53 fuzz smoke campaign is evidence only for its recorded build, seed,
  corpus, budget, and BIOS/KVM host cell; it is not a security or
  absence-of-bugs proof.
- The portable workflow jobs (`portable-linux`, `portable-macos`,
  `portable-windows` in `.github/workflows/portable.yml`) exercise the build,
  `make verify`, and TCG smoke/self-test paths on their respective hosted
  runners and upload logs under `portable-<host>-artifacts`. A pass applies
  only to that commit, runner image, package versions, and configuration;
  frozen M54 evidence was not collected on macOS or Windows, and those hosts
  are unverified until their jobs run successfully.

## Reproducing the M54 evidence

The frozen M54 commands and outputs are recorded in
[`m54-environment.txt`](../evidence/stage1/m54-environment.txt),
[`m54-manifest.txt`](../evidence/stage1/m54-manifest.txt),
[`m54-coverage.txt`](../evidence/stage1/m54-coverage.txt),
[`m54-fuzz-smoke.txt`](../evidence/stage1/m54-fuzz-smoke.txt), and
[`m54-make-ci.txt`](../evidence/stage1/m54-make-ci.txt). The recorded build
directories (`build/m54-final-selftest`, `build/m54-final-release`,
`build/m54-final-coverage`, and `build/m54-final-fuzz`) identify the frozen
artifact hashes; they are not required to be present in a fresh checkout.

### Ordinary self-test matrix

Prepare the pinned Limine assets if needed (`bash tools/setup-limine.sh`).
Use one build for all four cells so the four logs share one build ID, and do
not run `make` between boots. `TIMEOUT=1200` matches the recorded M54 cell
timeout. The exact recorded hashes require the recorded Linux host/toolchain
from [environment](environment.md); substitute tool overrides only for
portability checks, not for matching frozen hashes.

```bash
bash tools/setup-limine.sh
make -j4 BUILD_DIR=build/m54-selftest SELFTEST=1 iso
make verify SELFTEST=1 BUILD_DIR=build/m54-selftest

BUILD_DIR=build/m54-selftest TIMEOUT=1200 bash tools/test-qemu.sh bios kvm
BUILD_DIR=build/m54-selftest TIMEOUT=1200 bash tools/test-qemu.sh uefi kvm
BUILD_DIR=build/m54-selftest TIMEOUT=1200 bash tools/test-qemu.sh bios tcg
BUILD_DIR=build/m54-selftest TIMEOUT=1200 bash tools/test-qemu.sh uefi tcg
```

Each passing cell reports `[TEST] summary: 403 passed, 0 failed` and
`[TEST] exit: PASS`, eight `[PERF] JSON` records (single-sample `selftest`
plus seven microbenchmarks), and one `perf:` aggregate. KVM cells return exit
`77` when `/dev/kvm` is unavailable; use the TCG cells on macOS/Windows/MSYS2.

### Release cells

```bash
make -j4 BUILD_DIR=build/m54-release SELFTEST=0 iso
make verify SELFTEST=0 BUILD_DIR=build/m54-release

BUILD_DIR=build/m54-release TIMEOUT=600 bash tools/test-qemu.sh bios kvm release
BUILD_DIR=build/m54-release TIMEOUT=600 bash tools/test-qemu.sh uefi kvm release
BUILD_DIR=build/m54-release TIMEOUT=600 bash tools/test-qemu.sh bios tcg release
BUILD_DIR=build/m54-release TIMEOUT=600 bash tools/test-qemu.sh uefi tcg release
```

Release cells require the M54 idle banner, ABI 85, a boot-to-idle `[PERF]`
record and aggregate, and no `[TEST]` marker; the harness expects timeout exit
`124` after idle. Release/idle cells use `-monitor none` and skip the M11
host peer.

### Coverage cell

```bash
source tools/lib/host.sh
make -j"$(host_cpu_count)" COVERAGE=1 SELFTEST=1 BUILD_DIR=build/m54-coverage iso
make verify SELFTEST=1 COVERAGE=1 BUILD_DIR=build/m54-coverage
BUILD_DIR=build/m54-coverage TIMEOUT=5400 \
    bash tools/test-qemu.sh bios kvm coverage
"$PYTHON" tools/coverage-report.py \
    --log build/m54-coverage/logs/bios-kvm-coverage.log \
    --kernel build/m54-coverage/kernel.elf \
    --module-dir build/m54-coverage/modules \
    --baseline docs/coverage-baseline.json \
    --tolerance 0.5 \
    --report build/m54-coverage/coverage-report.md \
    --json build/m54-coverage/coverage.json
```

On hosts without KVM, run `bash tools/test-qemu.sh bios tcg coverage` with a
larger timeout (TCG coverage is much slower) and use
`--baseline docs/coverage-baseline-tcg.json`. The frozen M54 BIOS/KVM run
passed 403/403 with 18,728/24,368 lines (76.85%) and 7,761/32,250 branch
outcomes (24.07%). The clean local `make ci` rerun recorded 18,739/24,368 lines
(76.90%) and 7,779/32,250 branches (24.12%).

### Fuzz smoke and CI parity

```bash
tools/ci-local.sh nightly-fuzz
tools/ci-local.sh required
```

`nightly-fuzz` builds a `FUZZ=1` image, runs the bounded smoke campaign, and
writes `build/ci/artifacts/ci-fuzz-corpus`. `required` runs the four required
checks from `docs/ci-contract.json`: `docs`, `build`, `tcg-matrix`, and
`coverage`. `nightly-kvm` runs the KVM matrix, performance budgets, and full
fuzz campaign, and exits `77` when `/dev/kvm` is unavailable. The M53
coverage-guided kernel fuzzer is separate from the user-facing black-box
`tools/fuzzer` workflow invoked by `make fuzz`; see
[`tools/fuzzer/README.md`](../../tools/fuzzer/README.md).

### Evidence hash checks

```bash
source tools/lib/host.sh
"$PYTHON" tools/check-evidence-hashes.py --manifest \
    docs/evidence/stage1/m54-manifest.txt --require-prefix m54-
make docs-check
```

`make docs-check` validates documentation links/anchors, milestone specs, the
CI contract, performance-budget fixtures, and evidence-hash checker self-tests.
Frozen logs, manifests, images, and historical evidence pages are retained as
records of the milestone that produced them.

## Historical procedures

The procedures below are retained from earlier milestones. Their build paths,
test counts, and ABI bounds are historical and must not be used as current M54
expectations.

### Historical M32 long-form procedure

Build the self-test kernel and ISO once:

```bash
make -j4 BUILD_DIR=build/m32-final-selftest SELFTEST=1 all iso
```

That command also builds the separate userland at
`build/m32-final-selftest/user/init.elf`, `build/m32-final-selftest/user/m6test.elf`,
`build/m32-final-selftest/user/m7test.elf`, `build/m32-final-selftest/user/m11test.elf`,
`build/m32-final-selftest/user/m13test.elf`, `build/m32-final-selftest/user/m14test.elf`,
`build/m32-final-selftest/user/m15test.elf`, `build/m32-final-selftest/user/m16test.elf`,
`build/m32-final-selftest/user/m17test.elf`, `build/m32-final-selftest/user/m20test.elf`,
`build/m32-final-selftest/user/m29test.elf`, and
`build/m32-final-selftest/user/m30test.elf`, plus
`build/m32-final-selftest/initramfs.cpio`, and installs them in the ISO as
`/boot/init.elf`, `/boot/m6test.elf`, `/boot/m7test.elf`, `/boot/m11test.elf`,
`/boot/m13test.elf`, `/boot/m14test.elf`, `/boot/m15test.elf`,
`/boot/m16test.elf`, `/boot/m17test.elf`, `/boot/m20test.elf`, and
`/boot/initramfs.cpio`; `m29test.elf`, `m30test.elf`, and the key-2-signed
`m31sample.elf` fixture are packed into the initramfs as `/bin/m29test`,
`/bin/m30test`, and `/bin/m31module`. No user object is linked into
the kernel. It also
builds the five ET_REL modules under `build/m32-final-selftest/modules/` from
`modules/*.c`, signs each with `tools/sign-module.py` and the test key, and
installs them as `/boot/m12sample.elf`, `/boot/m12fault.elf`,
`/boot/m12undef.elf`, `/boot/m12badver.elf`, and `/boot/m12fail.elf`; no
module object is linked into the kernel. The M31 fixture is linked separately
under `build/m32-final-selftest/modules/m31sample.elf` and signed with
`certs/m31-test-key.json`; it is excluded from `MODULE_ELVES`. M20 adds the
separate `m20test.elf`
user program as Limine module 15; the ISO contains sixteen Limine modules
and the copied-module arena reports `copied=16 capacity=16`. M21 and M22 add no
Limine module
and no new user program; both extend `m20test.elf`. M23 through M28 add
neither as well. M29 adds no Limine module and adds `m29test.elf` only inside
the initramfs as `/bin/m29test`. M30 likewise adds no Limine module and adds
`m30test.elf` only inside the initramfs as `/bin/m30test` (its second
`m30test-irq` mode is selected by argv[0]). M31 adds no Limine module; its
key-2 fixture is reachable only as `/bin/m31module`.

Run the four configurations directly so they share one link. The harness
defaults to QEMU `-smp 4`; `SMP_CPUS` overrides it. Each run creates a fresh
16 MiB raw swap image and attaches it as an ATA primary-master disk on q35, a
fresh 16 MiB virtio-blk image, a `pci-bridge` at `00:04.0`, an `e1000` at
`01:01.0`, an `ivshmem-plain` at `01:02.0`, a `virtio-keyboard-pci` at
`00:05.0`, and a `virtio-net-pci` at `00:06.0` on user-mode networking. M10
also adds `-device intel-iommu,intremap=on`, a `pcie-root-port` at `00:07.0`,
a hotplug `e1000` at `02:00.0`, an `e1000e` at `00:08.0`, and
`-global ICH9-LPC.acpi-pci-hotplug-with-bridge-support=off`; KVM uses
`-M q35,kernel-irqchip=split`. M11 gives the bridge e1000 host-forwarded TCP
39004 and UDP 39005 and starts `tools/m11-peer.py` on host TCP 39001, UDP
39002, and DNS 39003 for normal and panic runs. It also creates a 16 MiB ATA
primary-slave KFS image if one does not exist and reuses that image on later
runs. M12 adds the five module ELFs to the ISO; M13 adds `m13test.elf`, M14 adds
`m14test.elf`, M15 adds `m15test.elf`, M16 adds `m16test.elf`, M17 adds
`m17test.elf`, and M20 adds `m20test.elf`, for sixteen modules. M18 and M19
added no Limine module; M21 through M31 add none either. The module,
namespace, scheduler, tracing, container, filesystem-view, virtualization,
M19–M31 hardening tests use the Limine modules already installed and need no
new harness injection. The monitor
watcher injects `sendkey a`, removes and re-adds the hotplug device, and injects
the AER errors at the kernel's request points:

```bash
BUILD_DIR=build/m32-final-selftest TIMEOUT=300 tools/test-qemu.sh bios tcg
BUILD_DIR=build/m32-final-selftest TIMEOUT=900 tools/test-qemu.sh uefi tcg
BUILD_DIR=build/m32-final-selftest TIMEOUT=300 tools/test-qemu.sh bios kvm
BUILD_DIR=build/m32-final-selftest TIMEOUT=300 tools/test-qemu.sh uefi kvm
tools/check-kaslr.py build/m32-final-selftest/kernel.elf
tools/check-kaslr-logs.py \
    docs/evidence/stage1/m32-bios-tcg.log \
    docs/evidence/stage1/m32-uefi-tcg.log \
    docs/evidence/stage1/m32-bios-kvm.log \
    docs/evidence/stage1/m32-uefi-kvm.log
```

The static gate requires ET_DYN, `PT_DYNAMIC`, relative relocations, and
`DF_1_PIE`; the log gate requires four distinct runtime bases and validates
each module arena against the plus-or-minus 512 MiB anchor.

QEMU KVM uses `-cpu host` and exposes VMX/EPT, so the M18 tests launch all three
guests and assert exit reasons 12, 48, and 18. QEMU TCG uses `-cpu max`, which
does not expose VMX; the same tests assert the clean unsupported path, where
detection reports unsupported, enable returns `-ENODEV` without touching CR4,
and every guest run returns `-ENODEV`. The TCG result is a supported negative
configuration, not a skipped test. TCG also rejects `cet-ss`/`cet-ibt`, and
the KVM host CPU lacks both, so M29 exercises the documented fallback rather
than hardware CET; `QEMU_CPU` overrides the harness CPU model when a CET host
is available. M30 rotation runs on both accelerators because it needs no
optional CPU feature; the matrix still exercises the CET-less and PCID-less
fallbacks. The UEFI/TCG run needs the larger timeout in the recorded
environment.

`make test` and `make test-kvm` are convenience targets. Separate `make`
invocations rebuild `build_info.o` and change the link timestamp, so use one
build plus direct harness commands when the evidence must share a build ID.

Deliberate panic:

```bash
make -j4 BUILD_DIR=build/m32-final-panic PANIC_TEST=1 all iso
BUILD_DIR=build/m32-final-panic TIMEOUT=900 tools/test-qemu.sh bios tcg panic
```

Deliberate kernel stack-canary corruption (separate build and harness
expectation):

```bash
make -j4 BUILD_DIR=build/m32-final-canary PANIC_TEST=1 CANARY_TEST=1 all iso
BUILD_DIR=build/m32-final-canary TIMEOUT=900 tools/test-qemu.sh bios tcg canary
```

The kernel-canary build runs all 271 tests, then the overflow helper writes 40
bytes into a 32-byte array and trips the compiler check. The harness accepts
only QEMU exit 35, 271 test PASS lines, no FAIL, the `[TEST] panic.canary ...
ARMED` marker, `detail: stack canary corrupted (return=... failures=1)`, and
the resolved trace through `stack_protector_fail` and
`m23_canary_overflow_probe`. The recorded M32 detail is
`return=0xffffffffe414b5f4 failures=1`.

Deliberate module stack-canary corruption (separate build and harness
expectation):

```bash
make -j4 BUILD_DIR=build/m32-final-canary-module \
    PANIC_TEST=1 CANARY_TEST=2 all iso
BUILD_DIR=build/m32-final-canary-module TIMEOUT=900 \
    tools/test-qemu.sh bios tcg canary-module
```

The module-canary build runs all 271 tests, loads `m12sample` through the
self-test-only unchecked loader entry because the M31 suite ends with every
key revoked, and calls `kmod_canary_overflow()`. The harness
accepts only QEMU exit 35, 271 test PASS lines, no FAIL, the module ARMED
marker, `detail: stack canary corrupted
(return=0xffffffffe899a276 module=m12sample failures=1)`, and the resolved
trace through `stack_protector_fail`, `kmod_guard_invoke`, and `kmod_call`.

Release persistence (same virtio-blk image across two boots):

```bash
make -j4 BUILD_DIR=build/m32-final-release SELFTEST=0 all iso
rm -f build/m32-final-release/virtio-blk-bios-tcg.img \
      build/m32-final-release/kfs-bios-tcg.img
BUILD_DIR=build/m32-final-release TIMEOUT=60 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/m32-final-release TIMEOUT=60 \
    tools/test-qemu.sh bios tcg release
```

The release run is intentionally killed after 60 seconds; status 124 is the
expected result after the M31 idle banner. Boot 1 must print
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`module-key: keyring capacity=8 trusted=1 revoked=0 provisions=1 rotations=0
revocations=0 verifications=0 failures=0` before the module load and the same
line with `verifications=1` after it,
`kfs: persistent storage device=vda`, `kfs: persistent counter=1`,
`cet: ss=no ibt=no cr4_cet=no kernel_ibt=no user_shstk=no`, and
`audit: persist path=/mnt/audit.log boot=1 records=3 syncs=1 errors=0 dropped=0
last=3 rotations=0 retired=0`; boot 2 must print
`kfs: persistent counter=2` and `boot=2 records=3` from the same
`build/m32-final-release/virtio-blk-bios-tcg.img`, with a different runtime base
and the same one-trusted-key, one-verification accounting.
Boot 1 reports the rotation line
`stack: canary rotations=2036 seeds=6 retires=0 syscall_entry=1017
syscall_exit=1016 irq_entry=1 irq_exit=1 initial=1 test=0 failures=0`; boot 2
reports `rotations=2038 ... irq_entry=2 irq_exit=2 ...` after timer
interrupts crossed the user boundary on those boots.
Both boots should also report
`kfs: fsck errors=0 fixed=0`, the sixteen-module snapshot, the loader report,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`, the
`kmod: loaded "m12sample"` line with 25 relocations and ten exports and
`signatures_verified=1 signature_failures=0`, the namespace/IPC initialization
lines, the EEVDF startup line, the trace report with only `boot=1`, the
`container: ready ... rootfs=0/0` line, the `vmx:` capability line, the
`audit: capacity=32 ...`, `lockdown: level=none ... boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`, and
`livepatch: sites=0 ...` lines, the PCI bridge/resource report, the
IOMMU/hotplug/AER lines, the e1000 and net stack lines, the VFS report,
`syscall: ABI=1..71 count=71`, and
`user: pid=1 ... exited status=0`. The release path falls back to `ata1` only
when virtio-blk is absent. Both boots also report the M32 speculation lines:
`spec: policy spectre_v2=retpoline mds=unmitigated taa=not-affected
l1tf=unmitigated ssb=unmitigated` and `spec: controls ... verw=no
l1d_flush=no cpus=4`, the TCG fallback.

M32 rebuilds the unsigned and tampered signature gates from the frozen release
tree. `tools/make-signature-gate.sh` strips the signature trailer for the first
gate and mutates a description byte inside the signed payload for the second;
the release kernel, sixteen-module `limine.conf`, and M32 harness are used
unchanged:

```bash
tools/make-signature-gate.sh build/m32-final-release unsigned \
    build/m32-final-sig-unsigned
BUILD_DIR=build/m32-final-sig-unsigned \
    ISO=build/m32-final-sig-unsigned/kernel.iso \
    TIMEOUT=60 tools/test-qemu.sh bios tcg sig-unsigned

tools/make-signature-gate.sh build/m32-final-release tampered \
    build/m32-final-sig-tampered
BUILD_DIR=build/m32-final-sig-tampered \
    ISO=build/m32-final-sig-tampered/kernel.iso \
    TIMEOUT=60 tools/test-qemu.sh bios tcg sig-tampered
```

The unsigned run must report
`sample module load failed: module is not signed`, and the tampered run must
report `sample module load failed: module signature digest mismatch`. Neither
may print `kmod: loaded "m12sample"`; both must print the M32 speculation
policy lines, reach the idle banner, and exit 124 after the expected timeout.
The recorded unsigned log selects `0xfffffffff806c000`; the tampered log
selects `0xffffffffe04c7000`.

Boot lockdown (generated alternate configuration, separate ISO, fresh image):

```bash
sed 's/^    cmdline: m4$/    cmdline: m4 lockdown=integrity/' \
    limine.conf > build/m32-final-release/m32-limine-lockdown.conf
BUILD_DIR=build/m32-final-release \
    LIMINE_CONF=build/m32-final-release/m32-limine-lockdown.conf \
    tools/make-iso.sh build/m32-final-release/kernel.elf \
    build/m32-final-release/kernel-lockdown.iso
rm -f build/m32-final-release/virtio-blk-lockdown.img \
      build/m32-final-release/kfs-lockdown.img
BUILD_DIR=build/m32-final-release ISO=build/m32-final-release/kernel-lockdown.iso \
    VIRTIO_BLK_IMAGE=build/m32-final-release/virtio-blk-lockdown.img \
    KFS_IMAGE=build/m32-final-release/kfs-lockdown.img \
    TIMEOUT=90 tools/test-qemu.sh bios tcg lockdown
```

The boot must apply `INTEGRITY`, print the boot-anchor keyring line with
`verifications=0`, deny the sample module with
`lockdown denies module loading`, omit `kmod: loaded "m12sample"`, persist
five records under `/mnt/audit.log`, report the M32 speculation policy lines,
and report the 2,036-rotation release line with `failures=0`. The repository
`limine.conf` is not modified.
The M32 framebuffer screenshot procedure, including the HMP `screendump` call,
is documented in
[`docs/evidence/stage1/m32-environment.txt`](../evidence/stage1/m32-environment.txt).
The M31, M30, M29, M28, M27, M26, M25, M24, M23, M22, M21, M20, M19, M18, M17, M16,
M15, M14, M13, M12, M11, M10, M7, M6, M5, M4, M3, M2, and M1 capture
procedures remain in
[`docs/evidence/stage1/m31-environment.txt`](../evidence/stage1/m31-environment.txt),
[`docs/evidence/stage1/m30-environment.txt`](../evidence/stage1/m30-environment.txt),
[`docs/evidence/stage1/m29-environment.txt`](../evidence/stage1/m29-environment.txt),
[`docs/evidence/stage1/m28-environment.txt`](../evidence/stage1/m28-environment.txt),
[`docs/evidence/stage1/m27-environment.txt`](../evidence/stage1/m27-environment.txt),
[`docs/evidence/stage1/m26-environment.txt`](../evidence/stage1/m26-environment.txt),
[`docs/evidence/stage1/m25-environment.txt`](../evidence/stage1/m25-environment.txt),
[`docs/evidence/stage1/m23-environment.txt`](../evidence/stage1/m23-environment.txt),
[`docs/evidence/stage1/m22-environment.txt`](../evidence/stage1/m22-environment.txt),
[`docs/evidence/stage1/m21-environment.txt`](../evidence/stage1/m21-environment.txt),
[`docs/evidence/stage1/m20-environment.txt`](../evidence/stage1/m20-environment.txt),
[`docs/evidence/stage1/m19-environment.txt`](../evidence/stage1/m19-environment.txt),
[`docs/evidence/stage1/m18-environment.txt`](../evidence/stage1/m18-environment.txt),
[`docs/evidence/stage1/m17-environment.txt`](../evidence/stage1/m17-environment.txt),
[`docs/evidence/stage1/m16-environment.txt`](../evidence/stage1/m16-environment.txt),
[`docs/evidence/stage1/m15-environment.txt`](../evidence/stage1/m15-environment.txt),
[`docs/evidence/stage1/m14-environment.txt`](../evidence/stage1/m14-environment.txt),
[`docs/evidence/stage1/m13-environment.txt`](../evidence/stage1/m13-environment.txt),
[`docs/evidence/stage1/m12-environment.txt`](../evidence/stage1/m12-environment.txt),
[`docs/evidence/stage1/m11-environment.txt`](../evidence/stage1/m11-environment.txt),
[`docs/evidence/stage1/m10-environment.txt`](../evidence/stage1/m10-environment.txt),
[`docs/evidence/stage1/m7-environment.txt`](../evidence/stage1/m7-environment.txt),
[`docs/evidence/stage1/m6-environment.txt`](../evidence/stage1/m6-environment.txt),
[`docs/evidence/stage1/m5-environment.txt`](../evidence/stage1/m5-environment.txt),
[`docs/evidence/stage1/m4-environment.txt`](../evidence/stage1/m4-environment.txt),
[`docs/evidence/stage1/m3-environment.txt`](../evidence/stage1/m3-environment.txt),
[`docs/evidence/stage1/m2-environment.txt`](../evidence/stage1/m2-environment.txt),
and
[`docs/evidence/stage1/m1-environment.txt`](../evidence/stage1/m1-environment.txt)
as historical evidence.

Current test instructions are in [testing](README.md). Design notes are in
[architecture](../architecture/README.md). Evidence is indexed in the
[Stage 1 evidence index](../evidence/stage1/README.md).
