# Troubleshooting

Use this page for common build, boot, and verification failures in the current
M54 tree on Linux, macOS, and Windows/MSYS2. For build variants and harness
options see [build and run](build-and-run.md); for host dependencies and
toolchain overrides see [environment](environment.md); for milestone-specific
failure procedures see [panic and failure](panic-and-failure.md) and
[release and hardening](release-and-hardening.md).

## Build failures

| Symptom | Check |
| --- | --- |
| `make` fails with a warning error | Fix the warning; the build intentionally uses `-Werror` |
| `x86_64-elf-gcc: command not found` or wrong-architecture objects on macOS/MSYS2 | Install the GNU x86-64 ELF cross toolchain (`x86_64-elf-gcc`/`x86_64-elf-binutils` on macOS; `mingw-w64-ucrt-x86_64-x86_64-elf-gcc`/`-binutils` in MSYS2 UCRT64). The default `TARGET_PREFIX` on those hosts is `x86_64-elf-`; override `TARGET_CC`/`TARGET_LD`/binutils or `TARGET_PREFIX` for a different location. Clang/LLD is not supported because the kernel uses GCC-specific flags |
| `make` picks the wrong compiler after exporting `CC`/`LD` | Set explicit `TARGET_CC`, `TARGET_LD`, `TARGET_NM`, etc. (or `TARGET_PREFIX`); `mk/toolchain.mk` ignores GNU Make's built-in defaults but honors explicit tool variables. Keep kernel and userland on the same target toolchain |
| `Limine does not support the requested base revision` | Use Limine 12.12.0; verify the ISO contains the current `limine.conf` and assets from `LIMINE_DIR` |
| `required file not found: .../limine-bios.sys` or missing `BOOTX64.EFI` | Run `bash tools/setup-limine.sh` (defaults to `build/limine`), install the Limine 12.12.0 assets, or set `LIMINE_DIR`; see [environment](environment.md) |
| `Limine host utility 'limine' not found` | Run `bash tools/setup-limine.sh`, install the Limine `limine`/`limine.exe` binary, or set `LIMINE` |
| `tools/setup-limine.sh` fails to download, extract, or compile | It uses curl/wget/Python for download, tar/Python for extraction, and `HOST_CC` (default `cc`) to compile `limine.c` on Linux/macOS; on Windows it installs the archive's `limine.exe`. Check network access, `LIMINE_URL` for a mirror, `tar`/Python, and `HOST_CC`. Re-run with `--force` after changing mirrors |
| Build fails in `gen-symbols.py` | The generated table exceeded the fixed 256 KiB `.ksymtab` reservation or the first-pass ELF lacks `__kernel_start`/`__ksymtab_start` |
| Build fails because `xorriso` or OpenSSL is missing | Install the base dependencies from [environment](environment.md). On macOS, `openssl@3` is keg-only: export `OPENSSL="$(brew --prefix openssl@3)/bin/openssl"` |
| `cpio` is missing or the initramfs differs from GNU cpio output | GNU `cpio` is optional. `tools/make-initramfs.sh` uses GNU `cpio --reproducible` only when it exists and passes its probe (and never on Windows); otherwise it uses the standard-library Python writer, which emits the same newc layout and explicit executable modes. Check the configured `PYTHON` if the fallback fails |
| Python script fails to find `python3` on Windows/MSYS2 | MSYS2 may expose only `python`; set `PYTHON=python` or install the `python` package. Both `mk/toolchain.mk` and `tools/lib/host.sh` fall back from `python3` to `python` |
| `nproc: command not found` when copying a `-j"$(nproc)"` command | Use `make -j4`, or run `source tools/lib/host.sh` and `make -j"$(host_cpu_count)"`; `host_cpu_count` works on Linux, macOS (`sysctl`), and Windows (`NUMBER_OF_PROCESSORS`) |
| Module signing fails | Rebuild modules with the configured `MODULE_SIGN_KEY`; confirm `tools/sign-module.py` is present and the key JSON fixture is unchanged |
| Stale image after switching modes | Outputs are isolated (`build/selftest`, `build/release`, `build/coverage`, `build/fuzz`, `build/panic-test`, `build/canary-test`, `build/canary-module-test`); pass a new `BUILD_DIR` rather than `make clean` if earlier artifacts must be preserved |
| `make verify` fails after a successful-looking build | Inspect `verify-elf` or `verify-iso` output. The portable verifiers check the kernel PIE/RELATIVE/dynamic contract, userland static ELF layout, module `.kmod_info`/relocations, ISO Rock Ridge tree, BIOS/UEFI El Torito entries, hybrid MBR Limine signature, and byte equality of embedded files against the build directory |

## QEMU and firmware failures

| Symptom | Check |
| --- | --- |
| KVM run exits `77` | `/dev/kvm` is not readable and writable, or the host is not Linux; use TCG or fix KVM permissions. TCG is the portable accelerator on every supported host |
| UEFI run does not reach the kernel | The harness searches explicit `OVMF_FD`, repository `build/ovmf`, common edk2/OVMF locations, QEMU-adjacent share directories, Homebrew paths, and MSYS2 `/ucrt64` QEMU paths; it falls back to split `OVMF_CODE`/`OVMF_VARS` firmware (including `edk2-x86_64-code.fd`/`edk2-x86_64-vars.fd`). Set `OVMF_FD` or `OVMF_CODE`/`OVMF_VARS` explicitly if discovery fails. Also confirm the ISO contains `/EFI/BOOT/BOOTX64.EFI` with `make verify-iso`, and retry a Limine/OVMF pre-kernel stall |
| BIOS run does not reach the kernel | Verify `limine bios-install` ran and `/boot/limine/limine-bios.sys` exists; set `LIMINE`/`LIMINE_DIR` if the host utility or assets are missing and run `make verify-iso` |
| Secure Boot cells fail before the kernel | Check split `OVMF_CODE`/`OVMF_VARS` with SMM support (the harness discovers common 2 MiB/4 MiB secboot pairs and Ubuntu `OVMF_CODE_4M.secboot.fd`/`OVMF_VARS_4M.fd`), SMM-enabled q35, and the matching variant ISO from `secureboot-iso` or `prod-*` targets. This specialized tooling is not assumed on macOS/Windows |
| TPM-backed cells cannot start | Install `swtpm`/`swtpm_setup` and run on a Unix-like host that supports the `swtpm` Unix socket (`tpm-crb`); missing `swtpm` or Windows hosts are unavailable-environment conditions, not kernel failures |
| Keyseal unseal/tamper/PCR modes fail with missing state | Run `keyseal-seal` first; each accelerator uses its own persistent state directory |
| Monitor-injected input/hotplug/AER tests fail | On Unix-like hosts the harness uses `socat` if installed, otherwise the Python `tools/qemu-monitor.py` client over the monitor Unix socket; on Windows/MSYS2 it allocates a loopback TCP monitor port and uses the Python client. No Linux `socat`/Unix-socket support is required. Check that Python is available, the monitor socket/port is not blocked, and the serial log shows the kernel's request marker |
| QEMU cannot open an ISO/disk/firmware path on Windows | Paths passed to QEMU go through `host_path` (`cygpath -m` on Windows/MSYS2). Ensure `cygpath` is available in the MSYS2 shell (repair `msys2-runtime`/`coreutils` if missing) rather than passing raw `/c/...` paths |
| QEMU ignores `TIMEOUT` or leaves a process behind | The harness runs QEMU through `tools/run-with-timeout.py`; verify `PYTHON` resolves to a working Python 3. On Windows do not rely on `timeout(1)` or Unix signals from another environment |
| M11 network cells time out or fail | Free host TCP 39001–39005, ensure `tools/m11-peer.py` starts with Python 3, and check host firewall/QEMU user networking. Release and keyseal/revocation idle cells intentionally skip the M11 peer and monitor watcher |
| No serial output | Confirm `-serial stdio` (or the captured serial log) and that COM1 is not disabled in QEMU |
| QEMU times out in a self-test run | Inspect the serial log; increase `TIMEOUT` (recorded M54 cells use 1200 s, coverage 5400 s). With both accelerators available, M11 waits on the host peer and monitor-injected tests wait for bounded events. Check for unrelated host load or a stuck `swtpm`/monitor process. TCG self-test cells commonly need ~3 minutes; the 180 s default is too short |
| Release cell does not exit `124` | Release mode expects the idle banner and then the harness timeout; ensure `SELFTEST=0` and the `release` mode argument were used |
| Panic mode does not exit `35` | Build with `PANIC_TEST=1` (or the matching canary setting); a normal self-test build exits `35` only on failure |

## Result and marker failures

| Symptom | Check |
| --- | --- |
| Normal cell exits `33` but the harness fails | Exit `33` alone is not trusted; the log must also contain `[TEST] exit: PASS` and `[TEST] summary: 403 passed, 0 failed` |
| Normal log contains a panic or exit `35` | Treat as a failure; inspect the panic banner, fault vector, and trace, and confirm the build matches the intended mode |
| Release log contains `[TEST]` | Confirm the build used `SELFTEST=0` and that the ISO was rebuilt after switching modes |
| Coverage cell fails the baseline gate | Check the log has both valid M52 coverage dumps and compare with `docs/coverage-baseline.json` (KVM) or `docs/coverage-baseline-tcg.json` (TCG); small branch variance is expected from the lossy collector, and CI parity allows `CI_COVERAGE_TOLERANCE=3.0`. Hosted/local runs without `/dev/kvm` select the TCG baseline automatically |
| Fuzz smoke produces no campaign result | Confirm the image was built with `FUZZ=1` (which forces coverage instrumentation), check the campaign JSON/log under `build/ci/artifacts/ci-fuzz-corpus`, and verify `/bin/fuzz` and `/etc/fuzz/corpus` are in the initramfs |
| Performance budget check exits `2` | A probe exceeded the baseline tolerance for the recorded cell; inspect the `[PERF] JSON` line and `perf:` aggregate. Missing baseline/cell exits `1`. Budgets were recorded on the Linux host/cells and are not universal across hosts or accelerators |
| Dependency or test fails after a host-load spike | Rerun on an idle host; earlier recorded CI notes include a TCG timer timing flake and a KVM TLB-shootdown timeout under unrelated host load |
| Portable CI job fails only on macOS/Windows | Download the `portable-macos-artifacts` or `portable-windows-artifacts` logs from the workflow run; local macOS/Windows hosts are not assumed to reproduce the recorded Linux evidence, and such a failure indicates a cross-platform build/harness issue to fix rather than a kernel test result |

## Subsystem test failures

The per-milestone test inventory in [test cases](test-cases.md) describes each
test's contract. Historic failure checklists are retained in
[gate verification](gate-verification.md), [panic and failure](panic-and-failure.md),
and [release and hardening](release-and-hardening.md). For current source
limits and non-claims, see [limitations](../status/limitations.md). Note that
the historical procedures assume the recorded Linux host/tool paths; adapt
Limine setup with `bash tools/setup-limine.sh` and use QEMU TCG when KVM or
`swtpm` is unavailable.

Common current checks:

| Symptom | Check |
| --- | --- |
| `debug.symbols` fails | Verify the two-pass link and that `.ksymtab` was not moved or truncated |
| `boot.snapshot`, `pmm.*`, or `paging.*` fails | Confirm Limine snapshot copying/clear ordering, frame reservations, W^X/read-only/NX controls, and stack guard placement |
| `smp.*` or `sched.*` fails | Check the Limine MP response, per-CPU FS base and timer setup, IPI registration, TLB shootdown acks, and that interrupts are enabled while waiting |
| `acpi.*`, `apic.*`, or `timer.*` fails | Check q35 firmware tables, the single I/O APIC, MMIO mappings, and that the timer starts before `sti`; TCG timer timing can be sensitive to host load |
| `vm.*`, `swap.device`, or `user.m6_program` fails | Verify the QEMU ATA swap/virtio disks, VMA/page-cache state, COW flags, reclaim watermarks, and `/boot/m6test.elf` |
| `vfs.*`, `kfs.*`, or `user.m7_program` fails | Verify initramfs module order, tmpfs/KFS pools, mount/reference accounting, journal replay, and `/boot/m7test.elf` |
| `pci.*`, `virtio.*`, `irq.*`, or `dma.*` fails | Confirm the harness topology (bridge, e1000, ivshmem, IOMMU, root port, e1000e), monitor injection (socat or Python fallback/TCP on Windows), BAR/window programming, and vector/DMA accounting |
| `net.*` or `user.m11_program` fails | Confirm the host peer, host-forwarded ports, QEMU user networking, ARP/DHCP/DNS/routing state, and `tools/m11-peer.py` |
| `module.*`, `crypto.*`, or `module_key.*` fails | Confirm modules came from the same build and were re-signed after changes; check `.kmod_info`, relocation support, slot guards, and the keyring state/trailer |
| `ns.*`, `ipc.*`, `container.*`, `vfs.chroot*`, or `user.m13..m17_program` fails | Check static pool release on failed tests (namespace/proxy/container/mount references can otherwise leak), rootfs cpio subset rules, and the matching `/boot/m13test..m17test.elf` modules |
| `sched.eevdf_*`, `trace.*`, `audit.*`, `lockdown.*`, `hardening.*`, or livepatch tests fail | Check EEVDF timing windows on an idle host, ring/policy monotonicity, the self-test-only livepatch targets, and image W^X policy |
| `vmx.*` fails on KVM but passes unsupported path on TCG | Confirm KVM uses `-cpu host`; on TCG the expected clean unsupported path is not VMX enablement |
| `stack.*`, `m24`, `m30`, or module-canary tests fail | Check TLS guard binding/rebinding, per-CPU/per-thread seeds, rotation boundaries, and that modules were built with the kernel flags |
| `kaslr.*`, `kpti.*`, `pcid.*`, `cet.*`, or `m29` fails | Check the PIE/RELATIVE link gate, entry-page placement, CR3 transitions, and the documented feature fallback on the chosen CPU model |
| `spec.*`, `m39`, `m40`, `m41`, or `m42` tests fail | Check CPUID/MSR feature discovery, retpoline thunks, RSB/BHI controls, microcode policy tokens, and the expected TCG no-speculation fallback |
| `m43`–`m51` tests fail | Check TPM/swtpm state or no-TPM fallback policy, key store persistence/tombstones, revocation bundle, exec fixtures, signal/thread/mount syscalls, and the M51 bridge `_PRT`/affinity fixtures |
| `m52` coverage, `m53` fuzz, or `m54` perf/CI tests fail | Confirm the required build flags (`COVERAGE=1`, `FUZZ=1`), `PERF` baseline/tolerance data, and the CI contract header synchronization; run `make docs-check` for host-side checks |

For frozen evidence and per-milestone expected markers, start at
[verification matrix](../status/verification-matrix.md) and the
[Stage 1 evidence index](../evidence/stage1/README.md).
