# Stage 12 plan: security verification (M39–M42)

> **Archival record.** This completed plan is retained for historical scope and gate detail. It was written against the original monolithic documentation layout; those files have been split up, and the technical detail remains in the current [architecture](../architecture/README.md), [testing](../testing/README.md), and [status](../status/README.md) sections. Current documentation starts at the [documentation index](../README.md) and the [plans index](README.md).


Stage 12 is **COMPLETE** for the recorded scope. M39–M42 are implemented and
recorded. M38 closed Stage 11 at commit `9eedf8b` with 309 passing self-tests,
a 71-call syscall ABI, 16 Limine modules, and frozen `m38-*` evidence. M39
brings the suite to 314 tests with frozen `m39-*` evidence, M40 brings it to
319 tests with frozen `m40-*` evidence, M41 brings it to 323 tests with frozen
`m41-*` evidence, and M42 brings it to 328 tests with frozen `m42-*` evidence
and the final ABI at 73 calls. M39–M41 keep the ABI at 71; M42 is the only
Stage 12 ABI change. M41 adds only the initramfs-only `/bin/specprobe`, and M42
extends that probe with mode 5 without adding a Limine module.

Stage 12 targets the security-verification items that Stage 11 deferred:
microcode revision validation, RSB filling and BHI policy, reproducible
userspace exploit-regression probes, and a user-visible speculation status and
control ABI. Every claimed capability must have an executable test and recorded
evidence, and every probe must state what it does **not** prove.

## Milestone split

| Milestone | Status | Scope | Primary gate |
| --- | --- | --- | --- |
| M39 | **COMPLETE** | Microcode and vulnerability discovery | Per-CPU revision/signature read, model-specific minimum table, `microcode=off\|warn\|require` fail-closed policy, audit and report tests 310–314 |
| M40 | **COMPLETE** | RSB filling and BHI policy | RSB fill sequence on context switch, user exit, and VM entry; `ARCH_CAP_BHI_NO` decode; `BHI_DIS_S` set/readback where supported; fallback accounting; tests 315–319 |
| M41 | **COMPLETE** | Exploit-regression probes | Userspace Spectre v1/v2 probes with positive controls, masked-lookup model tests, bounded userspace targets, and an explicit TCG `no-speculation` contract; tests 320–323 |
| M42 | **COMPLETE** | Speculation status and control ABI | Explicit ABI 71→73, read-only `spec_info`, privileged per-process `spec_control` for SSBD, scheduler integration, final matrix and docs; tests 324–328 |

Stage 12 ends at 328 in-kernel tests: the retained 309 plus 19 new tests. Each
milestone is committed separately after its tests, evidence, and docs pass.

## Invariants

- `limine.conf` keeps `cmdline: m4`, exactly 16 `module_path` entries,
  `kaslr: yes`, and `measured_boot: yes`.
- `VFS_MAX_MOUNTS` stays `32u`.
- The syscall ABI stays at 71 calls through M41. M42 is the only Stage 12
  milestone allowed to change it, to 72 `spec_info` and 73 `spec_control`, with
  new `UAPI_SYSCALL_M42_MAX` bounds. All frozen `M5`–`M38` prefix tests remain
  unchanged.
- M0–M41 evidence and every `m32-final-*` artifact are preserved byte-for-byte.
  New evidence uses `m39-*` through `m42-*` prefixes and fresh build
  directories.
- No `make clean`. Generated keys stay under the ignored `build/` tree and are
  never committed.
- Stage 12 does not claim attack resistance, hardware CET execution, microcode
  loading, or a general-purpose `lfence`/barrier replacement.

## M39 — Microcode and vulnerability discovery

- Add `kernel/microcode.c`, `include/kernel/microcode.h`, `kernel/tests/m39_tests.c`,
  and `include/kernel/m39_tests.h`.
- Read the Intel microcode revision with the documented stale-value sequence:
  write zero to `IA32_BIOS_SIGN_ID` (MSR `0x8b`), execute `CPUID.1`, then read
  the MSR. Record vendor, family, model, stepping, and revision per CPU.
  Non-Intel vendors report `unknown` rather than guessing.
- Keep a small model-specific minimum-revision table for the Intel families the
  project can actually boot on. Lookup is keyed by family/model/stepping with
  the extended model folded in; an unknown model is `unknown`, not `patched`.
- Add the boot token `microcode=off|warn|require`, default `warn`. `require`
  fails closed when the revision is unreadable, the model is unknown, or the
  revision is below the table minimum. Every below-minimum or unsupported
  result is audited; `off` records but does not gate boot.
- Add a self-test-only `microcode_test_revision=<hex>` override so the
  fail-closed path is executable under QEMU. The token is parsed only under
  `CONFIG_SELFTEST`; the release image does not accept it, and the override is
  never a claim that the real revision changed.
- Tests:
  - `microcode.discovery` — vendor/signature/revision consistency, per-CPU
    agreement, unreadable-MSR fallback.
  - `microcode.policy` — token parsing, defaults, invalid tokens, `off` vs
    `warn` vs `require`, and audit records.
  - `microcode.minimum` — below/at/above minimum, unknown model, and the
    test-only override.
  - `microcode.report` — report line, snapshot values, and counter stability.
  - `syscall.m39_table` — ABI remains 71 and no Limine module is added.
- Evidence: BIOS/UEFI TCG and KVM cells; a `microcode=require` denial run with
  the test override on UEFI/TCG. TCG may report an unreadable or fixed
  revision; KVM records the host revision. The report distinguishes `unknown`,
  `below-minimum`, and `ok`.

## M40 — RSB filling and BHI policy (complete)

- Add `kernel/arch/x86_64/rsb.asm` with a `__rsb_fill` sequence and a
  `speculation_fill_rsb(reason)` wrapper. The sequence is bounded and uses the
  architectural call/return shape; the host audit checks its bytes and the call
  sites.
- Fill the RSB on every context switch, on every ring-3 exit path, and before
  VM entry when the policy requires it. Skip when enhanced IBRS is active and
  `ARCH_CAP_RSBA` is clear; count both fills and skips with a reason.
- Decode `ARCH_CAP_BHI_NO` (bit 20) and expose whether the CPU is BHI-no. Add
  `BHI_DIS_S` (SPEC_CTRL bit 10) to the control policy only where the CPU is
  known to support it. Detection is conservative: set, read back, and require
  the bit to stick; restore the previous value on failure. Unsupported hosts
  record `bhi=unsupported` and do not claim mitigation.
- Extend `struct speculation_info`, `struct speculation_stats`, and the
  `spec:` report with `rsb`, `bhi`, and fill/skip/control counters.
- Tests:
  - `spec.rsb_shape` — sequence length/shape, `lfence` placement, and all three
    call sites present.
  - `spec.rsb_accounting` — fill/skip deltas across context switches, user
    exits, and VM entry; feature gating matches `IBRS_ALL`/`RSBA`.
  - `spec.bhi_decode` — `BHI_NO`, capability, and vulnerability-state
    combinations.
  - `spec.bhi_controls` — set/readback/restore when supported; skip accounting
    and `unsupported` reporting when not; no #GP on either path.
  - `syscall.m40_table` — ABI remains 71.
- Evidence: the normal TCG/KVM matrix plus at least one alternate CPU model per
  accelerator (`QEMU_CPU=max` under TCG, `QEMU_CPU=host` under KVM) to exercise
  both gating outcomes. The logs record `rsb=` and `bhi=` state; no log claims
  a mitigation the readback did not confirm.

## M41 — Exploit-regression probes (complete)

- Add `user/specprobe.c`, packed into the initramfs as `/bin/specprobe` only.
  Modes:
  - `control` — a userspace bounds-check-bypass gadget that leaks a known
    userspace secret. This is the positive control that proves the timing
    harness can detect a leak on the current cell.
  - `v1` — the same gadget shape compiled once with a conditional bounds check
    and once with the `nospec` mask, so the measurement shows the mask removes
    the observable leak in the model.
  - `v2` — a BTB-mistraining probe against a userspace target, with retpoline
    and IBPB/RSB state reported around the run.
  - `contract` — a bounded trial loop that reports trial count, timing source,
    leak score, threshold, and a stable exit status.
- Add a kernel-side harness that loads and waits for the probe, exactly as M38
  does for `/bin/m38test`, and records the probe's parsed result. The probe
  never receives a kernel address or secret.
- Tests:
  - `exploit.harness` — positive control leaks above threshold on the
    measurement cell, and the exit contract is honored.
  - `exploit.spectre_v1` — unmasked model leaks, masked model stays below
    threshold, and the kernel-side target scan is bounded.
  - `exploit.spectre_v2` — positive control produces a measurable signal where
    the cell allows it; retpoline/IBRS/RSB accounting is consistent; the probe
    does not fault or panic.
  - `exploit.contract` — trial counts, timeout handling, result encoding, and
    the TCG `inconclusive` path when cache timing cannot distinguish.
- KVM is the primary measurement cell. The recorded KVM cells leak 256/256
  with the unmasked v1 gadget and 0/256 with the branchless masked model; v2
  reports `inconclusive/no-signal` because this host produces no BTB signal.
  QEMU TCG has a timing split for the architectural control but no speculation
  model, so v1/v2 must report `inconclusive/no-speculation` rather than turn an
  emulator artifact into a leak or mitigation claim. A negative result is a
  regression signal, not proof that the kernel cannot be attacked. The probe
  uses only userspace targets and never scans kernel address space.

## M42 — Speculation status and control ABI (complete)

- Add syscalls 72 and 73 and raise `UAPI_SYSCALL_MAX` to 73:
  - `UAPI_SYS_SPEC_INFO = 72` returns a fixed, versioned struct containing
    features, vulnerability state, active controls, RSB/BHI state, and
    counters. Available to every process.
  - `UAPI_SYS_SPEC_CONTROL = 73` sets the calling process's SSBD policy:
    `AUTO`, `ON`, or `OFF`. `ON` is allowed to any process; `OFF` requires
    effective uid 0 and is denied under high lockdown. Invalid flags, unknown
    process state, and kernel threads use `AUTO`.
- Store the per-process policy in `struct user_process`, apply it in the
  existing scheduler/context-switch hook, and restore the kernel default when
  leaving the process. Count the per-process SPEC_CTRL writes and denials.
- Add audit records for policy changes and denials, and extend the boot/self-test
  reports with the active per-process control state.
- Tests:
  - `spec.info` — struct version/size, values match `speculation_get_info()`,
    counters are monotonic, and the call works for a ring-3 process.
  - `spec.control` — root set/query, non-root denial for `OFF`, lockdown
    denial, invalid flags, and unchanged `AUTO` behavior.
  - `spec.switch` — per-process SSBD applied on context switch, restored for
    kernel/other processes, inherited across fork, and counted exactly.
  - `spec.report` — augmented report line and audit records for changes and
    denials.
  - `syscall.m42_table` — ABI 73, table names/handlers present, frozen prefixes
    unchanged, and `UAPI_SYSCALL_M42_MAX` correct.
- Evidence: the full six-cell positive matrix, both TPM cells, `tpm=require`
  denial, release idle, host audit, and a ring-3 `/bin/specprobe` info/control
  run. This is the only Stage 12 ABI change and must be called out in
  the status, root README, architecture, and testing documents.

## Stage 12 test inventory

| Range | Milestone | Tests |
| --- | --- | --- |
| 310–314 | M39 | `microcode.discovery`, `microcode.policy`, `microcode.minimum`, `microcode.report`, `syscall.m39_table` |
| 315–319 | M40 | `spec.rsb_shape`, `spec.rsb_accounting`, `spec.bhi_decode`, `spec.bhi_controls`, `syscall.m40_table` |
| 320–323 | M41 | `exploit.harness`, `exploit.spectre_v1`, `exploit.spectre_v2`, `exploit.contract` |
| 324–328 | M42 | `spec.info`, `spec.control`, `spec.switch`, `spec.report`, `syscall.m42_table` |

## Evidence plan

- Each milestone rebuilds frozen self-test and release trees in fresh
  directories and runs the normal BIOS/UEFI × TCG/KVM matrix. M42 also runs the
  TPM cells, `tpm=require`, and the release idle.
- M39 records the readable/unreadable microcode split and one fail-closed
  denial. M40 records the `rsb=`/`bhi=` state per CPU model. M41 records the
  positive control and target result separately so an inconclusive TCG cell is
  not reported as a pass. M42 records the ABI transition and the ring-3
  info/control probe.
- Every matrix copies its logs to `docs/evidence/stage1/m39-*` through
  `m42-*`, writes an environment note, a manifest with SHA-256 hashes, and an
  instrumentation audit covering the new objects. Hashes are verified against
  the committed files before the milestone commit.
- Build IDs, artifact sizes, function counts, audit counts, and per-cell
  markers are recorded exactly as in M37/M38.

## Stage 12 completion gates

| Gate | Requirement |
| --- | --- |
| Microcode policy | Revision/signature read and the model table are tested; `require` fails closed; `unknown` is never reported as patched |
| RSB/BHI | Fill sites and accounting are tested; `BHI_DIS_S` is claimed only after readback; unsupported cells are explicit |
| Exploit regression | Positive control is demonstrated on at least the KVM measurement cell; probes are bounded and use the documented result contract |
| Status/control ABI | ABI 73 is tested; `spec_info` matches kernel state; `spec_control` cannot disable mitigations for other processes and is denied under lockdown |
| Historical compatibility | All 323 retained tests pass with unchanged behavior; frozen ABI prefixes and M0–M41 evidence are untouched |
| Matrix | 328/328 in all six positive cells, both TPM cells, `tpm=require` denial, and release idle with the M42 banner |
| Documentation | Status, architecture, testing, evidence README, and this plan record the new scope, hashes, and non-claims |

## What Stage 12 does not claim

- No microcode **loading**; M39 only validates the revision the platform
  reports.
- No generic Spectre/Meltdown/BHI proof. M41 is a reproducible regression
  harness: a negative result does not prove the absence of a leak, and a
  positive control only proves the measurement works on that cell.
- No hardware CET-SS/IBT execution verification. QEMU TCG and the i5-7200U host
  do not execute that hardware path.
- No AMD-specific alternatives, SMT topology validation, per-thread STIBP,
  RSB-depth observability, or performance budget. The RSB fill sequence is
  verified structurally and by accounting, not by reading a hardware depth.
- No successful live `BHI_DIS_S` write/readback and no live
  enhanced-IBRS/no-RSBA RSB-skip path on the recording host or QEMU TCG. M40
  records `unsupported` where the control is absent; the gating helpers are
  tested but no live cell claims either path.
- No coverage-guided fuzzing or general exploit-regression suite beyond the
  bounded speculation probes. Fuzzing remains a separate stage candidate.
- No general mitigation switch. `spec_control` changes only the caller's SSBD
  selection, cannot weaken another process or kernel execution, and its OFF
  state is root-only and denied under confidentiality lockdown. TCG cells do
  not model SSBD and record skips; the KVM cells confirm the MSR path without
  measuring an attack.

## Hardware contingencies

- QEMU KVM on the recording host did not enumerate `BHI_DIS_S`. M40 recorded
  `bhi=unsupported` on KVM and `Skylake-Client`, kept the readback path tested
  through the gating/accounting tests, and did not claim support. The milestone
  is complete for the recorded scope; the missing hardware path is a
  documented limitation.
- If the host microcode revision is not in the model table, M39 reports
  `unknown` and `microcode=require` denies. The table is updated only from
  recorded evidence, never from an assumed model.
- If TCG cannot produce a cache-timing positive control, M41 records
  `inconclusive` there and requires the positive control on KVM. The probe
  contract and the negative kernel-target result are still tested everywhere.
- QEMU TCG does not model SSBD. M42 records the skip path there and requires
  the `IA32_SPEC_CTRL` apply/release/restore readback on KVM; no TCG cell
  claims an SSBD write.

## Reproduce

The commands remain the Stage 11 harness commands with fresh build directories
and `m39-*`–`m42-*` output prefixes. No existing log is regenerated, no
`m32-final-*` artifact is overwritten, and no `make clean` is used.
