# Troubleshooting

Use this page for common build, boot, and verification failures in the current
M54 tree. For build variants and harness options see
[build and run](build-and-run.md); for host dependencies see
[environment](environment.md); for milestone-specific failure procedures see
[panic and failure](panic-and-failure.md) and
[release and hardening](release-and-hardening.md).

## Build failures

| Symptom | Check |
| --- | --- |
| `make` fails with a warning error | Fix the warning; the build intentionally uses `-Werror` |
| `Limine does not support the requested base revision` | Use Limine 12.12.0; verify the ISO contains the current `limine.conf` and assets from `LIMINE_DIR` |
| `required file not found: .../limine-bios.sys` or missing `BOOTX64.EFI` | Install the Limine 12.12.0 assets or set `LIMINE_DIR`; see [environment](environment.md) |
| `Limine host utility 'limine' not found` | Install the Limine binary or set `LIMINE` |
| Build fails in `gen-symbols.py` | The generated table exceeded the fixed 256 KiB `.ksymtab` reservation or the first-pass ELF lacks `__kernel_start`/`__ksymtab_start` |
| Build fails because `cpio`, `xorriso`, or `openssl` is missing | Install the base dependencies from [environment](environment.md) |
| Module signing fails | Rebuild modules with the configured `MODULE_SIGN_KEY`; confirm `tools/sign-module.py` is present and the key JSON fixture is unchanged |
| Stale image after switching modes | Outputs are isolated (`build/selftest`, `build/release`, `build/coverage`, `build/fuzz`, `build/panic-test`, `build/canary-test`, `build/canary-module-test`); pass a new `BUILD_DIR` rather than `make clean` if earlier artifacts must be preserved |

## QEMU and firmware failures

| Symptom | Check |
| --- | --- |
| KVM run exits `77` | `/dev/kvm` is not readable and writable; use TCG or fix KVM permissions |
| UEFI run does not reach the kernel | Check `OVMF_FD` (default `/usr/share/edk2/x64/OVMF.4m.fd`) and that the ISO contains `/EFI/BOOT/BOOTX64.EFI`; retry a Limine/OVMF pre-kernel stall |
| BIOS run does not reach the kernel | Verify `limine bios-install` ran and `/boot/limine/limine-bios.sys` exists |
| Secure Boot cells fail before the kernel | Check split `OVMF_CODE`/`OVMF_VARS`, SMM-enabled q35, and the matching variant ISO from `secureboot-iso` or `prod-*` targets |
| TPM-backed cells cannot start | Install `swtpm` and its setup tools; missing `swtpm` is an unavailable-environment condition, not a kernel failure |
| Keyseal unseal/tamper/PCR modes fail with missing state | Run `keyseal-seal` first; each accelerator uses its own persistent state directory |
| `socat` injection skipped and input/hotplug/AER tests fail | Install `socat` and ensure the HMP monitor socket can be opened |
| M11 network cells time out or fail | Free host TCP 39001–39005, ensure `tools/m11-peer.py` starts with Python 3, and check host firewall/QEMU user networking |
| No serial output | Confirm `-serial stdio` (or the captured serial log) and that COM1 is not disabled in QEMU |
| QEMU times out in a self-test run | Inspect the serial log; increase `TIMEOUT` (recorded M54 cells use 1200 s, coverage 5400 s). With both accelerators available, M11 waits on the host peer and monitor-injected tests wait for bounded events. Check for unrelated host load or a stuck `swtpm`/monitor process |
| Release cell does not exit `124` | Release mode expects the idle banner and then the harness timeout; ensure `SELFTEST=0` and the `release` mode argument were used |
| Panic mode does not exit `35` | Build with `PANIC_TEST=1` (or the matching canary setting); a normal self-test build exits `35` only on failure |

## Result and marker failures

| Symptom | Check |
| --- | --- |
| Normal cell exits `33` but the harness fails | Exit `33` alone is not trusted; the log must also contain `[TEST] exit: PASS` and `[TEST] summary: 403 passed, 0 failed` |
| Normal log contains a panic or exit `35` | Treat as a failure; inspect the panic banner, fault vector, and trace, and confirm the build matches the intended mode |
| Release log contains `[TEST]` | Confirm the build used `SELFTEST=0` and that the ISO was rebuilt after switching modes |
| Coverage cell fails the baseline gate | Check the log has both valid M52 coverage dumps and compare with `docs/coverage-baseline.json` (KVM) or `docs/coverage-baseline-tcg.json` (TCG); small branch variance is expected from the lossy collector, and CI parity allows `CI_COVERAGE_TOLERANCE=3.0` |
| Fuzz smoke produces no campaign result | Confirm the image was built with `FUZZ=1` (which forces coverage instrumentation), check the campaign JSON/log under `build/ci/artifacts/ci-fuzz-corpus`, and verify `/bin/fuzz` and `/etc/fuzz/corpus` are in the initramfs |
| Performance budget check exits `2` | A probe exceeded the baseline tolerance for the recorded cell; inspect the `[PERF] JSON` line and `perf:` aggregate. Missing baseline/cell exits `1` |
| Dependency or test fails after a host-load spike | Rerun on an idle host; earlier recorded CI notes include a TCG timer timing flake and a KVM TLB-shootdown timeout under unrelated host load |

## Subsystem test failures

The per-milestone test inventory in [test cases](test-cases.md) describes each
test's contract. Historic failure checklists are retained in
[gate verification](gate-verification.md), [panic and failure](panic-and-failure.md),
and [release and hardening](release-and-hardening.md). For current source
limits and non-claims, see [limitations](../status/limitations.md).

Common current checks:

| Symptom | Check |
| --- | --- |
| `debug.symbols` fails | Verify the two-pass link and that `.ksymtab` was not moved or truncated |
| `boot.snapshot`, `pmm.*`, or `paging.*` fails | Confirm Limine snapshot copying/clear ordering, frame reservations, W^X/read-only/NX controls, and stack guard placement |
| `smp.*` or `sched.*` fails | Check the Limine MP response, per-CPU FS base and timer setup, IPI registration, TLB shootdown acks, and that interrupts are enabled while waiting |
| `acpi.*`, `apic.*`, or `timer.*` fails | Check q35 firmware tables, the single I/O APIC, MMIO mappings, and that the timer starts before `sti`; TCG timer timing can be sensitive to host load |
| `vm.*`, `swap.device`, or `user.m6_program` fails | Verify the QEMU ATA swap/virtio disks, VMA/page-cache state, COW flags, reclaim watermarks, and `/boot/m6test.elf` |
| `vfs.*`, `kfs.*`, or `user.m7_program` fails | Verify initramfs module order, tmpfs/KFS pools, mount/reference accounting, journal replay, and `/boot/m7test.elf` |
| `pci.*`, `virtio.*`, `irq.*`, or `dma.*` fails | Confirm the harness topology (bridge, e1000, ivshmem, IOMMU, root port, e1000e), monitor injection with `socat`, BAR/window programming, and vector/DMA accounting |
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
