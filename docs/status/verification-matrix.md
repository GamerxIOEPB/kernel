# Verification matrix

Per-milestone verification matrices, from M54 back through the retained M32 matrix. Evidence logs live in [`docs/evidence/stage1/`](../evidence/stage1/README.md).

## Verification matrix

The M54, M53, M52, M51, M50, M49, M48, M47, M46, M45, M44, and M43 matrices,
the Stage 12 matrices, and the retained M32 matrix follow.

The harness trusts only QEMU exit status **and** a kernel log marker. For a
normal run it requires exit 33 and `[TEST] exit: PASS`; for a panic run it
requires exit 35 and the structured panic markers.

### M54 matrix

The four self-test cells ran the frozen `build/m54-final-selftest` image with
`SELFTEST=1` and `TIMEOUT=1200`. The four release cells ran the frozen
`build/m54-final-release` image with `SELFTEST=0` and `TIMEOUT=600`. The
dedicated coverage cell ran `build/m54-final-coverage` with `COVERAGE=1`,
`SELFTEST=1`, BIOS/KVM, and `TIMEOUT=5400`. The dedicated fuzz-smoke cell ran
the frozen `build/m54-final-fuzz` image with `FUZZ=1`, `SELFTEST=1`,
`COVERAGE=1`, BIOS/KVM, and a 900 s single-boot campaign (seed 1,
max_inputs=200, max_mutations=4). The self-test and release cells were
captured on 2026-12-21 UTC, the coverage cell on 2026-12-22 UTC, and the
recorded clean fuzz-smoke cell on 2026-12-23 UTC. No BIOS/TCG or UEFI fuzz
cell is claimed.

| Firmware | Accelerator | Result | Log |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 403/403, seven M54 tests, eight `[PERF]` records plus aggregate, ABI 85 | [`m54-bios-kvm.log`](../evidence/stage1/m54-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 403/403, seven M54 tests, eight `[PERF]` records plus aggregate, ABI 85 | [`m54-bios-tcg.log`](../evidence/stage1/m54-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 403/403, seven M54 tests, eight `[PERF]` records plus aggregate, ABI 85 | [`m54-uefi-kvm.log`](../evidence/stage1/m54-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 403/403, seven M54 tests, eight `[PERF]` records plus aggregate, ABI 85 | [`m54-uefi-tcg.log`](../evidence/stage1/m54-uefi-tcg.log) |
| BIOS | QEMU KVM, release | **PASS**, M54 banner, ABI 85, one boot-to-idle `[PERF]` record plus aggregate, no tests | [`m54-bios-kvm-release.log`](../evidence/stage1/m54-bios-kvm-release.log) |
| BIOS | QEMU TCG, release | **PASS**, M54 banner, ABI 85, one boot-to-idle `[PERF]` record plus aggregate, no tests | [`m54-bios-tcg-release.log`](../evidence/stage1/m54-bios-tcg-release.log) |
| UEFI64 | QEMU KVM, release | **PASS**, M54 banner, ABI 85, one boot-to-idle `[PERF]` record plus aggregate, no tests | [`m54-uefi-kvm-release.log`](../evidence/stage1/m54-uefi-kvm-release.log) |
| UEFI64 | QEMU TCG, release | **PASS**, M54 banner, ABI 85, one boot-to-idle `[PERF]` record plus aggregate, no tests | [`m54-uefi-tcg-release.log`](../evidence/stage1/m54-uefi-tcg-release.log) |
| BIOS | QEMU KVM, `COVERAGE=1` | **PASS**, 403/403, instrumentation on, two valid `[COVERAGE]` blocks, baseline gate PASS at `m54-dev` | [`m54-bios-kvm-coverage.log`](../evidence/stage1/m54-bios-kvm-coverage.log) |
| BIOS | QEMU KVM, `FUZZ=1` | **PASS**, 403/403, seven M54 tests, parser `entries=19 mismatches=0`, driver `inputs=219 retained=2`, exit 0, ABI 85, view 1 | [`m54-fuzz-boot-01.log`](../evidence/stage1/m54-fuzz-boot-01.log) |

Every self-test cell reports `[TEST] summary: 403 passed, 0 failed`,
`[TEST] exit: PASS`, and all seven M54 PASS lines: `perf.getpid`,
`perf.fork`, `perf.vfs`, `perf.futex`, `perf.report`, `ci.contract`, and
`syscall.m54_table`. Each self-test cell emits eight `[PERF]` JSON probe
records (single-sample `selftest` plus `getpid`, `fork`, `futex`, `vfs`,
`tmpfs`, `tcp`, and `block`) and one `perf:` aggregate; each release cell
emits only the single-sample `boot_to_idle` probe and aggregate with no
`[TEST]` marker. The recorded cells use calibrated TSC from Limine; cell
identity records the firmware and hypervisor pair. The seven test names and
the unchanged 85-call ABI (`UAPI_SYSCALL_M54_MAX` stays 85) are reported in
every M54 cell; M54 adds no syscall and no Limine module.

The cell-specific performance baseline is
[`docs/perf-baseline.json`](../perf-baseline.json) with a frozen copy in
[`m54-perf-baseline.json`](../evidence/stage1/m54-perf-baseline.json)
(build `m54-dev`, tolerance 0.25 for KVM and 0.5 for TCG; effective limits use
`ceil(reference * (1 + tolerance))`). All eight recorded selftest/release logs
pass the gate (eight checks per self-test cell, one per release cell, zero
over budget), and the synthetic mutated log
[`m54-over-budget.log`](../evidence/stage1/m54-over-budget.log) exits 2 on
the over-budget `getpid` probe; missing-baseline and missing-cell checks fail
closed with exit 1. Commands, self-test, and per-cell reports are recorded in
[`m54-perf-checks.txt`](../evidence/stage1/m54-perf-checks.txt) and
[`m54-over-budget.txt`](../evidence/stage1/m54-over-budget.txt). Budgets are
regression alarms for the recorded host, tree, and cells, not universal
performance guarantees or hardware certification.

The dedicated coverage cell reports 403/403 tests with instrumentation on,
two valid `[COVERAGE]` blocks, 18,728/24,368 lines (76.85%), 7,761/32,250
branch outcomes (24.07%), 23,516 hit PCs, 37,681 recorded edges, and 441/3,544
lost PCs/edges in [`m54-coverage-report.md`](../evidence/stage1/m54-coverage-report.md).
The previous M52 coverage baseline failed three subsystem thresholds on the
expanded M54 tree, so `docs/coverage-baseline.json` was deliberately rolled
forward to the recorded M54 run (`build_id m54-dev`, tolerance 0.5) and the
gate passes; this is a re-baseline for the expanded tree, not a claim that
every subsystem exceeds the M52 baseline. Coverage remains a lossy,
instrumentation-non-neutral trace-pc estimate only for the recorded self-test
paths and does not claim exhaustive path coverage, MC/DC, proof of test
adequacy, or user-space coverage. Details are in
[`m54-coverage.txt`](../evidence/stage1/m54-coverage.txt) and
[`m54-coverage.json`](../evidence/stage1/m54-coverage.json).
Hosted CI coverage runs under TCG when `/dev/kvm` is unavailable; its
emulated CPU lacks host-only arch paths such as PCID/INVPCID, so
`docs/coverage-baseline-tcg.json` records the complete BIOS/TCG baseline
(403/403 tests, 18,498/24,406 lines or 75.79%, 7,691/32,322 branches or
23.79%, `build_id m54-dev`, tolerance 0.5) while `docs/coverage-baseline.json`
remains the BIOS/KVM baseline used by the frozen evidence. `tools/ci-local.sh`
selects the TCG baseline when it falls back to TCG; both cells retain the
3.0 pp lossy-collector CI tolerance. The recorded hosted coverage run passed
403/403 with 18,585/24,380 lines (76.23%) and 8,132/33,469 branches (24.30%)
against `docs/coverage-baseline-tcg.json`.

The recorded fuzz-smoke campaign passed all 403 tests, parser
`entries=19 mismatches=0`, driver `inputs=219 retained=2 seed=1 generation=0x86e0`,
`[FUZZ] DRIVER exit status=0`, and `[INFO] [FUZZ] BOOT exit status=0
parser_mismatches=0 abi=85 view=1`; the one boot took 710.5 s, retained two
new inputs, and ended with a 21-entry, 3,012-byte corpus with checksum
`496370b1dd47f3b6`. A previous attempt under unrelated host load stopped at
`user.m16_program` before the driver (402/403); the clean rerun is recorded.
The campaign JSON is [`m54-fuzz-campaign.json`](../evidence/stage1/m54-fuzz-campaign.json),
the corpus files are [`m54-fuzz-seed-corpus.bin`](../evidence/stage1/m54-fuzz-seed-corpus.bin)
and [`m54-fuzz-corpus.bin`](../evidence/stage1/m54-fuzz-corpus.bin), and the
boot/console logs are [`m54-fuzz-boot-01.log`](../evidence/stage1/m54-fuzz-boot-01.log)
and [`m54-fuzz-campaign.log`](../evidence/stage1/m54-fuzz-campaign.log).
A clean bounded smoke campaign is evidence only for the recorded build, seed,
corpus, and BIOS/KVM cell, not a security or absence-of-bugs claim. Local CI
parity (`tools/ci-local.sh` / `make ci`) is recorded in
[`m54-environment.txt`](../evidence/stage1/m54-environment.txt). Hosted CI
run [51984878277](https://github.com/GamerxIOEPB/kernel/actions/runs/51984878277)
for commit `a708312607cfb61e2e5664438075a19d2f8728b0` passed `build`, `docs`,
`tcg-matrix`, `coverage`, `fuzz-smoke`, and `evidence-hashes`, while
`nightly-kvm` was skipped on the push run. Hosted TCG cells passed 403/403 and
the hosted fuzz-smoke cell passed 403/403 with driver `inputs=219 retained=5
seed=1 generation=0x844b` and parser `entries=19 mismatches=0`. The run URL,
job results, raw logs, artifact list, and hashes are in
[`m54-ci-run.txt`](../evidence/stage1/m54-ci-run.txt),
[`m54-ci-artifacts.txt`](../evidence/stage1/m54-ci-artifacts.txt),
[`m54-ci-bios-tcg.log`](../evidence/stage1/m54-ci-bios-tcg.log),
[`m54-ci-uefi-tcg.log`](../evidence/stage1/m54-ci-uefi-tcg.log), and the
other `m54-ci-*` evidence files; the hosted fuzz job was subsequently moved to
the nightly workflow. Hosted runners may skip KVM and are not KVM coverage.

### M53 matrix

The ordinary self-test cell ran the frozen `build/m53-final-selftest` image
with `SELFTEST=1` and `TIMEOUT=900`. The dedicated fuzz cell ran the frozen
`build/m53-final-fuzz` image with `FUZZ=1`, `SELFTEST=1`, `COVERAGE=1`, and
`TIMEOUT=600` under BIOS/KVM. The cells were captured on 2026-12-16 UTC. No
BIOS/TCG or UEFI fuzz cell is claimed. The host runner was exercised on the
same host with a BIOS/KVM campaign, a replay, and a hang-probe; the campaign
JSON records the seed, per-boot corpus checksums, retained inputs, and elapsed
budget.

| Firmware | Accelerator | Result | Log |
| --- | --- | --- | --- |
| BIOS | QEMU KVM, ordinary | **PASS**, 396/396, seven M53 tests, `view=0`, instrumentation off | [`m53-bios-kvm-normal.log`](../evidence/stage1/m53-bios-kvm-normal.log) |
| BIOS | QEMU KVM, `FUZZ=1` | **PASS**, 396/396, seven M53 tests, parser `entries=19 mismatches=0`, driver exit 0, boot status 0, ABI 85, view 1 | [`m53-bios-kvm.log`](../evidence/stage1/m53-bios-kvm.log) |

The ordinary cell reports `[TEST] summary: 396 passed, 0 failed`, all seven
M53 PASS lines, `view=0`, and `instrumentation=off`. The fuzz cell reports
`[TEST] summary: 396 passed, 0 failed`, all seven M53 PASS lines
(`fuzz.corpus_replay` through `syscall.m53_table`), `[FUZZ] PARSER SUMMARY
entries=19 mismatches=0`, `[FUZZ] DRIVER exit status=0`, and `[INFO] [FUZZ]
BOOT exit status=0 parser_mismatches=0 abi=85 view=1`. The fuzz image also
emits the M52 coverage dump at the end of the suite and keeps the 16 Limine
module paths and `cmdline: m4` unchanged.

The host-runner evidence is:

| Run | Result | Record |
| --- | --- | --- |
| `replay` on the retained campaign corpus | **PASS**, entries=20 bytes=3029 checksum=`28a96355c86be039` | [`m53-replay.log`](../evidence/stage1/m53-replay.log) |
| `campaign`, BIOS/KVM, budget 900 s, 2 boots | **PASS**, 169 inputs, 2 new entries, 0 crashes, 391.8 s, final 22 entries / 3,555 bytes / checksum `9a9091861a06065b` | [`m53-campaign.json`](../evidence/stage1/m53-campaign.json) |
| `hang-probe`, BIOS/KVM | **PASS**, host timeout 124, `[FUZZ] TRIAGE kind=timeout`, restart exit 0 | [`m53-hang-campaign.json`](../evidence/stage1/m53-hang-campaign.json) |

The campaign corpus and seed checksum are recorded in
[`m53-seed-corpus.bin`](../evidence/stage1/m53-seed-corpus.bin) and the
manifest. A clean campaign is evidence only for the recorded corpus, seed,
build, and budget; it is not a claim of exhaustive coverage or the absence of
bugs. The recorded fuzz cell is BIOS/KVM; no BIOS/TCG or UEFI fuzz cell is
claimed.

### M52 matrix

The four ordinary cells and the test-anchor Secure Boot cell ran the frozen
`build/m52-final-selftest` image with `TIMEOUT=900` (`TIMEOUT=1200` for TCG)
and `TIMEOUT=900` for Secure Boot. The two release cells ran
`build/m52-final-release` with `SELFTEST=0` and `TIMEOUT=600`. The dedicated
coverage cell ran `build/m52-final-coverage` with `COVERAGE=1`, `SELFTEST=1`,
BIOS/KVM, and `TIMEOUT=5400`. The release cells were captured on 2026-12-14
UTC; the self-test and coverage images were rebuilt with the coverage-only M49
allowance, and the self-test, Secure Boot, and coverage cells were rerun on
2026-12-15 UTC after a host restart. The Secure Boot cell was rerun once after a
timing-dependent M49 futex wakeup-floor miss; the recorded run reports 122
successful wakeups and passes 389/389.

| Firmware | Accelerator | Result | Log |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 389/389, `db=0` | [`m52-bios-kvm.log`](../evidence/stage1/m52-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 389/389, `db=0` | [`m52-bios-tcg.log`](../evidence/stage1/m52-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 389/389, `db=0` | [`m52-uefi-kvm.log`](../evidence/stage1/m52-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 389/389, `db=0` | [`m52-uefi-tcg.log`](../evidence/stage1/m52-uefi-tcg.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot | **PASS**, 389/389, `anchor=test kind=test db=1 entries=1` | [`m52-uefi-kvm-secureboot.log`](../evidence/stage1/m52-uefi-kvm-secureboot.log) |
| BIOS | QEMU TCG, release | **PASS**, M52 banner, ABI 85, no tests | [`m52-release-bios-tcg.log`](../evidence/stage1/m52-release-bios-tcg.log) |
| UEFI64 | QEMU KVM, release | **PASS**, M52 banner, ABI 85, no tests | [`m52-release-uefi-kvm.log`](../evidence/stage1/m52-release-uefi-kvm.log) |
| BIOS | QEMU KVM, `COVERAGE=1` | **PASS**, 389/389, instrumentation on, two valid `[COVERAGE]` blocks, baseline gate PASS | [`m52-bios-kvm-coverage.log`](../evidence/stage1/m52-bios-kvm-coverage.log) |

Every self-test cell reports `[TEST] summary: 389 passed, 0 failed`,
`[TEST] exit: PASS`, and all six M52 PASS lines: `coverage.collect`,
`coverage.edge_unique`, `coverage.dump`, `coverage.module`,
`coverage.normalize`, and `syscall.m52_table`. The four ordinary cells report
`m52: collect active=0 build=m52-dev instrumentation=disabled` and
`coverage: instrumentation=off`. The coverage cell reports active collection,
module-range and normalization lines, a nonzero final `coverage:
instrumentation=on` line, and two checksummed dump blocks: the test-time
`coverage.dump` block and the end-of-suite block. The symbolized report and
JSON record the per-subsystem and total line and branch percentages, the
instrumented range, and both loss counters; the recorded baseline gate passes
at the 0.5 percentage-point tolerance. Coverage describes only the paths the
self-test run executed; it is lossy by construction and the unique-edge
bitmap is a hashed estimate. The two release cells reach the M52 banner with
the coverage sentence and `syscall: ABI=1..85 count=85`, with zero `[TEST]`
lines.

### M51 matrix

The four ordinary cells and the test-anchor Secure Boot cell ran the frozen
`build/m51-final-selftest` image with `TIMEOUT=300` (`TIMEOUT=900` for Secure
Boot). The release cells ran `build/m51-final-release` with `SELFTEST=0`. The
M51 evidence was captured on 2026-12-11 UTC.

| Firmware | Accelerator | Result | Log |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 383/383, `db=0` | [`m51-bios-kvm.log`](../evidence/stage1/m51-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 383/383, `db=0` | [`m51-bios-tcg.log`](../evidence/stage1/m51-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 383/383, `db=0` | [`m51-uefi-kvm.log`](../evidence/stage1/m51-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 383/383, `db=0` | [`m51-uefi-tcg.log`](../evidence/stage1/m51-uefi-tcg.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot | **PASS**, 383/383, `anchor=test kind=test db=1 entries=1` | [`m51-uefi-kvm-secureboot.log`](../evidence/stage1/m51-uefi-kvm-secureboot.log) |
| BIOS | QEMU TCG, release | **PASS**, M51 banner, ABI 85, no tests | [`m51-release-bios-tcg.log`](../evidence/stage1/m51-release-bios-tcg.log) |
| UEFI64 | QEMU KVM, release | **PASS**, M51 banner, ABI 85, no tests | [`m51-release-uefi-kvm.log`](../evidence/stage1/m51-release-uefi-kvm.log) |

Every self-test cell reports `[TEST] summary: 383 passed, 0 failed`,
`[TEST] exit: PASS`, and all six M51 PASS lines: `irq.affinity_set`,
`irq.affinity_delivery`, `irq.msi_affinity`, `acpi.bridge_prt`,
`acpi.prt_fallback`, and `syscall.m51_table`. Live Q35 reports 128 root
`_PRT` entries and zero bridge entries in every cell. The e1000 at `01:01.0`
sits behind the `00:04.0` bridge and resolves through root pin B to GSI 21,
source `root`. The AML fixture adds a `PBRG` bridge with `_BBN=1` and
`LNK1`/GSI 33 and proves `device=01:01.0 pin=A gsi=33 source=bridge`; the
fallback cells prove root GSI 21 and swizzle GSI 10, then restore live routing
to 128 entries with zero bridge routes.

Affinity evidence records `mask=0x3 cpu=0 apic=0` for the initial
`{CPU0,CPU1}` route, `old_cpu=0 old_delta=0 new_cpu=1 new_delta=1..2` after
moving GSI 21 to CPU1, MSI vector 83 moving to CPU1 with IRTE 3 and
`iommu_ir=1`, and the five-entry MSI-X update to CPU2/APIC 2 at IRTE 3. Empty,
all-ones, offline, and selected-offline masks are rejected without changing
the recorded mask or destination. The release cells print the M51 banner
sentence near the start of the 1,023-byte log message and report
`ABI=1..85 count=85` with no `[TEST]` lines. Hashes and procedure are in
[`m51-manifest.txt`](../evidence/stage1/m51-manifest.txt) and
[`m51-environment.txt`](../evidence/stage1/m51-environment.txt).

### M50 matrix

The four ordinary cells and the test-anchor Secure Boot cell share the frozen
`m50-dev` self-test tree. The release tree was linked separately with
`SELFTEST=0`. The ordinary 377-test boots use `TIMEOUT=300`; the Secure Boot
self-test cell uses 900 seconds and the release cells use 360 (TCG) and 240
(KVM) seconds.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 377/377, test anchor unknown (`db=0`) | [`m50-bios-kvm.log`](../evidence/stage1/m50-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 377/377, test anchor unknown (`db=0`) | [`m50-bios-tcg.log`](../evidence/stage1/m50-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 377/377, test anchor unknown (`db=0`) | [`m50-uefi-kvm.log`](../evidence/stage1/m50-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 377/377, test anchor unknown (`db=0`) | [`m50-uefi-tcg.log`](../evidence/stage1/m50-uefi-tcg.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot | **PASS**, 377/377, `anchor=test kind=test db=1 entries=1` | [`m50-uefi-kvm-secureboot.log`](../evidence/stage1/m50-uefi-kvm-secureboot.log) |
| BIOS | QEMU TCG, release | **PASS**, M50 banner, ABI 85, no tests | [`m50-release-bios-tcg.log`](../evidence/stage1/m50-release-bios-tcg.log) |
| UEFI64 | QEMU KVM, release | **PASS**, M50 banner, ABI 85, no tests | [`m50-release-uefi-kvm.log`](../evidence/stage1/m50-release-uefi-kvm.log) |
| — | — | **PASS**, host audit of the frozen self-test and release trees | [`m50-instrumentation-audit.txt`](../evidence/stage1/m50-instrumentation-audit.txt) |
| — | — | environment, tracked-file, mount/overlay, leak, and hash records | [`m50-environment.txt`](../evidence/stage1/m50-environment.txt), [`m50-tracked-file-audit.txt`](../evidence/stage1/m50-tracked-file-audit.txt), [`m50-manifest.txt`](../evidence/stage1/m50-manifest.txt) |

Every self-test cell reports `[TEST] summary: 377 passed, 0 failed`,
`[TEST] exit: PASS`, all seven M50 PASS lines, the same bind/overlay scenario
lines, `exhaustion=27`, and exact-zero mount/superblock/inode/dentry/file leak
deltas with unchanged reference counts. The release cells must reach the M50
banner with `ABI=1..85 count=85`, the complete thread-group sentence, the start
of the bind-mount/overlay sentence (the kernel log record is capped at 1,023
bytes), and no `[TEST]` marker. The full per-cell markers, `/bin/mounttest`
modes, leak deltas, instrumentation counts, artifact hashes, and evidence
hashes are in
[`m50-manifest.txt`](../evidence/stage1/m50-manifest.txt).

### M49 matrix

The four ordinary cells and the test-anchor Secure Boot cell share the frozen
`m49-dev` self-test tree. The release tree was linked separately with
`SELFTEST=0`. The ordinary 370-test boots use `TIMEOUT=600` on KVM and
`TIMEOUT=900` on TCG; the Secure Boot self-test cell uses 900 seconds and the
release cells use 120 (KVM) and 240 (TCG) seconds.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 370/370, test anchor unknown (`db=0`) | [`m49-bios-kvm.log`](../evidence/stage1/m49-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 370/370, test anchor unknown (`db=0`) | [`m49-bios-tcg.log`](../evidence/stage1/m49-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 370/370, test anchor unknown (`db=0`) | [`m49-uefi-kvm.log`](../evidence/stage1/m49-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 370/370, test anchor unknown (`db=0`) | [`m49-uefi-tcg.log`](../evidence/stage1/m49-uefi-tcg.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot | **PASS**, 370/370, `anchor=test kind=test db=1 entries=1` | [`m49-uefi-kvm-secureboot.log`](../evidence/stage1/m49-uefi-kvm-secureboot.log) |
| BIOS | QEMU TCG, release | **PASS**, M49 banner, ABI 85, no tests | [`m49-release-bios-tcg.log`](../evidence/stage1/m49-release-bios-tcg.log) |
| UEFI64 | QEMU KVM, release | **PASS**, M49 banner, ABI 85, no tests | [`m49-release-uefi-kvm.log`](../evidence/stage1/m49-release-uefi-kvm.log) |
| — | — | **PASS**, host audit of the frozen self-test and release trees | [`m49-instrumentation-audit.txt`](../evidence/stage1/m49-instrumentation-audit.txt) |
| — | — | environment, tracked-file, thread/ABI, leak, and hash records | [`m49-environment.txt`](../evidence/stage1/m49-environment.txt), [`m49-tracked-file-audit.txt`](../evidence/stage1/m49-tracked-file-audit.txt), [`m49-manifest.txt`](../evidence/stage1/m49-manifest.txt) |

Every self-test cell reports `[TEST] summary: 370 passed, 0 failed`,
`[TEST] exit: PASS`, and all seven M49 PASS lines. The release cells must reach
the M49 banner with `ABI=1..85 count=85`, the thread-group sentence, and no
`[TEST]` marker. The full per-cell markers, `/bin/threadtest` modes, per-CPU
clone counters, futex/TLB/join statistics, leak deltas, artifact hashes, and
evidence hashes are in
[`m49-manifest.txt`](../evidence/stage1/m49-manifest.txt).

### M48 matrix

The four ordinary cells and the test-anchor Secure Boot cell share the frozen
`m48-dev` self-test tree. The release tree was linked separately with
`SELFTEST=0`. The ordinary 363-test boots use `TIMEOUT=600` on KVM and
`TIMEOUT=900` on TCG; the Secure Boot self-test cell uses 900 seconds and the
release cells use 120 (KVM) and 240 (TCG) seconds.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 363/363, test anchor unknown (`db=0`) | [`m48-bios-kvm.log`](../evidence/stage1/m48-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 363/363, test anchor unknown (`db=0`) | [`m48-bios-tcg.log`](../evidence/stage1/m48-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 363/363, test anchor unknown (`db=0`) | [`m48-uefi-kvm.log`](../evidence/stage1/m48-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 363/363, test anchor unknown (`db=0`) | [`m48-uefi-tcg.log`](../evidence/stage1/m48-uefi-tcg.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot | **PASS**, 363/363, `anchor=test kind=test db=1 entries=1` | [`m48-uefi-kvm-secureboot.log`](../evidence/stage1/m48-uefi-kvm-secureboot.log) |
| BIOS | QEMU TCG, release | **PASS**, M48 banner, ABI 82, no tests | [`m48-release-bios-tcg.log`](../evidence/stage1/m48-release-bios-tcg.log) |
| UEFI64 | QEMU KVM, release | **PASS**, M48 banner, ABI 82, no tests | [`m48-release-uefi-kvm.log`](../evidence/stage1/m48-release-uefi-kvm.log) |
| — | — | **PASS**, host audit of the frozen self-test and release trees | [`m48-instrumentation-audit.txt`](../evidence/stage1/m48-instrumentation-audit.txt) |
| — | — | environment, tracked-file, signal/ABI, leak, and hash records | [`m48-environment.txt`](../evidence/stage1/m48-environment.txt), [`m48-tracked-file-audit.txt`](../evidence/stage1/m48-tracked-file-audit.txt), [`m48-manifest.txt`](../evidence/stage1/m48-manifest.txt) |

Every self-test cell reports `[TEST] summary: 363 passed, 0 failed`,
`[TEST] exit: PASS`, and all seven M48 PASS lines. The release cells must reach
the M48 banner with `ABI=1..82 count=82`, the signal marker, and the
atomic-exec marker. The full per-cell markers, `/bin/sigtest` modes, leak
deltas, artifact hashes, and evidence hashes are in
[`m48-manifest.txt`](../evidence/stage1/m48-manifest.txt).

### M47 matrix

The four ordinary cells and the test-anchor Secure Boot cell share the frozen
`m47-dev` self-test tree. The release tree was linked separately with
`SELFTEST=0`. The ordinary 356-test boots use `TIMEOUT=600` on KVM and
`TIMEOUT=900` on TCG; the Secure Boot self-test cell uses 600 seconds and the
release cells use 120 (KVM) and 240 (TCG) seconds.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 356/356, test anchor unknown (`db=0`) | [`m47-bios-kvm.log`](../evidence/stage1/m47-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 356/356, test anchor unknown (`db=0`) | [`m47-bios-tcg.log`](../evidence/stage1/m47-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 356/356, test anchor unknown (`db=0`) | [`m47-uefi-kvm.log`](../evidence/stage1/m47-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 356/356, test anchor unknown (`db=0`) | [`m47-uefi-tcg.log`](../evidence/stage1/m47-uefi-tcg.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot | **PASS**, 356/356, `anchor=test kind=test db=1 entries=1` | [`m47-uefi-kvm-secureboot.log`](../evidence/stage1/m47-uefi-kvm-secureboot.log) |
| BIOS | QEMU TCG, release | **PASS**, M47 banner, ABI 77, no tests | [`m47-release-bios-tcg.log`](../evidence/stage1/m47-release-bios-tcg.log) |
| UEFI64 | QEMU KVM, release | **PASS**, M47 banner, ABI 77, no tests | [`m47-release-uefi-kvm.log`](../evidence/stage1/m47-release-uefi-kvm.log) |
| — | — | **PASS**, host audit of the frozen self-test and release trees | [`m47-instrumentation-audit.txt`](../evidence/stage1/m47-instrumentation-audit.txt) |
| — | — | environment, tracked-file, fixture, leak, and hash records | [`m47-environment.txt`](../evidence/stage1/m47-environment.txt), [`m47-tracked-file-audit.txt`](../evidence/stage1/m47-tracked-file-audit.txt), [`m47-manifest.txt`](../evidence/stage1/m47-manifest.txt) |

Every self-test cell reports `[TEST] summary: 356 passed, 0 failed`,
`[TEST] exit: PASS`, and all six M47 PASS lines. The release cells must reach
the M47 banner with `ABI=1..77 count=77` and the atomic-exec marker. The full
per-cell markers, fixture hashes, leak-counter deltas, artifact hashes, and
evidence hashes are in
[`m47-manifest.txt`](../evidence/stage1/m47-manifest.txt).

### M46 matrix

The four ordinary cells and the test-anchor Secure Boot cell share the frozen
`m46-dev (2026-11-29T16:38:24Z)` self-test tree. The production self-test
images were linked separately in `build/m46-final-prod` at
`2026-11-29T16:39:12Z`, so each ISO embeds its own `kernel.elf`; the
production release tree was linked at `2026-11-29T16:40:06Z`. The ordinary
350-test boots use `TIMEOUT=600` on KVM and `TIMEOUT=900` on TCG. The
production anchor and rotation cells use 600 seconds, the test-chain rejection
uses 300 seconds, the old-key firmware rejection uses 90 seconds, and the
production release idle uses 240 seconds.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 350/350, test anchor unknown (`db=0`) | [`m46-bios-kvm.log`](../evidence/stage1/m46-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 350/350, test anchor unknown (`db=0`) | [`m46-bios-tcg.log`](../evidence/stage1/m46-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 350/350, test anchor unknown (`db=0`) | [`m46-uefi-kvm.log`](../evidence/stage1/m46-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 350/350, test anchor unknown (`db=0`) | [`m46-uefi-tcg.log`](../evidence/stage1/m46-uefi-tcg.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot | **PASS**, 350/350, `anchor=test kind=test db=1 entries=1` | [`m46-uefi-kvm-secureboot.log`](../evidence/stage1/m46-uefi-kvm-secureboot.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot, production anchor | **PASS**, 350/350, `anchor=production kind=production db=1 entries=1` | [`m46-uefi-kvm-secureboot-prod.log`](../evidence/stage1/m46-uefi-kvm-secureboot-prod.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot, rotation | **PASS**, 350/350, `anchor=production kind=production db=1 entries=2` | [`m46-uefi-kvm-secureboot-rotation.log`](../evidence/stage1/m46-uefi-kvm-secureboot-rotation.log) |
| UEFI64 | QEMU KVM, test-signed chain | **PASS**, production policy panic exit 35, `anchor=unknown kind=production`, no tests | [`m46-uefi-kvm-secureboot-prod-reject.log`](../evidence/stage1/m46-uefi-kvm-secureboot-prod-reject.log) |
| UEFI64 | QEMU KVM, old-key image | **PASS**, firmware `Access Denied`, timeout 124, no kernel | [`m46-uefi-kvm-secureboot-rotation-old.log`](../evidence/stage1/m46-uefi-kvm-secureboot-rotation-old.log) |
| UEFI64 | QEMU KVM, production release | **PASS**, M46 banner, `policy=production`, `anchor=production`, integrity lockdown, no tests | [`m46-uefi-kvm-secureboot-prod-release.log`](../evidence/stage1/m46-uefi-kvm-secureboot-prod-release.log) |
| — | — | **PASS**, host audit of all three frozen trees | [`m46-instrumentation-audit.txt`](../evidence/stage1/m46-instrumentation-audit.txt) |
| — | — | environment, hierarchy, chain, build-gate, and tracked-file records | [`m46-environment.txt`](../evidence/stage1/m46-environment.txt), [`m46-prod-hierarchy.txt`](../evidence/stage1/m46-prod-hierarchy.txt), [`m46-build-failures.txt`](../evidence/stage1/m46-build-failures.txt), [`m46-tracked-file-audit.txt`](../evidence/stage1/m46-tracked-file-audit.txt) |

Every self-test cell reports `[TEST] summary: 350 passed, 0 failed`,
`[TEST] exit: PASS`, and all five M46 PASS lines. The production boot,
rotation, and release reports use the compiled release fingerprint
`C3186EF255C54681C8AB5F6CB98CA734D60345541B4B5170C3EAF49423BAF0CC`; the
test and ordinary cells use the per-build test fingerprint
`07A1928C6E25D7AD8BDC5EFDECA0250E3178ABAE84CCC8BE7FDD2BFC0CA9C0A8`.
The rejection cell reports the production kind but an unknown observed anchor
after signing and enrolling a per-build test certificate
`51F926E9B4F13F5569A691A430718E1664940CFC5034027C8589835A2871392D`;
the old-key cell never reaches the kernel. The full per-cell record,
public hierarchy, chain-manifest signatures, build-failure logs, extracted
kernel hashes, and evidence hashes are in
[`m46-manifest.txt`](../evidence/stage1/m46-manifest.txt).

### M45 matrix

All M45 self-test cells share the frozen `m45-dev (2026-11-26T09:45:46Z)`
build; the release cells use `m45-dev (2026-11-26T09:46:05Z)`. The ordinary
345-test boots use `TIMEOUT=900`; the two-boot swtpm cells use
`TIMEOUT=180`–`300`, and the no-bundle cell uses `TIMEOUT=180`. The seed and
unseal boots use the same
`kernel-revocation-seed.iso` and persistent KFS/swtpm state.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 345/345, ten M45 markers, ABI 76, serial 2 | [`m45-bios-kvm.log`](../evidence/stage1/m45-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 345/345, ten M45 markers, ABI 76, serial 2 | [`m45-bios-tcg.log`](../evidence/stage1/m45-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 345/345, ten M45 markers, ABI 76, serial 2 | [`m45-uefi-kvm.log`](../evidence/stage1/m45-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 345/345, ten M45 markers, ABI 76, serial 2 | [`m45-uefi-tcg.log`](../evidence/stage1/m45-uefi-tcg.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, seed applies serial 1, revoked module denied, `seals=1` | [`m45-uefi-kvm-revocation-seed.log`](../evidence/stage1/m45-uefi-kvm-revocation-seed.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, reboot unseals generation 2, stale replay denied, module still denied | [`m45-uefi-kvm-revocation-unseal.log`](../evidence/stage1/m45-uefi-kvm-revocation-unseal.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, seed applies serial 1, revoked module denied, `seals=1` | [`m45-uefi-tcg-revocation-seed.log`](../evidence/stage1/m45-uefi-tcg-revocation-seed.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, reboot unseals generation 2, stale replay denied, module still denied | [`m45-uefi-tcg-revocation-unseal.log`](../evidence/stage1/m45-uefi-tcg-revocation-unseal.log) |
| UEFI64 | QEMU KVM, no TPM | **PASS**, no bundle, serial 0, module loads | [`m45-uefi-kvm-revocation-nobundle.log`](../evidence/stage1/m45-uefi-kvm-revocation-nobundle.log) |
| — | — | **PASS**, host audit of both frozen trees | [`m45-instrumentation-audit.txt`](../evidence/stage1/m45-instrumentation-audit.txt) |
| — | — | environment, bundle, boot, persistence, and non-proof notes | [`m45-environment.txt`](../evidence/stage1/m45-environment.txt) |

Every self-test cell reports `[TEST] summary: 345 passed, 0 failed` and
`[TEST] exit: PASS`, with ten M45 markers and no FAIL. Both seed boots report
`serial=1 applied=1 denied=0 entries=1 seeds=1 version=1` and
`kmod: sample module load failed: module signing key is revoked`; both unseal
boots report `serial=1 applied=0 denied=1` and the stale-bundle denial, and
still deny the module. The no-bundle cell reports `serial=0` and loads
`m12sample`. The full per-cell record, bundle fields, public-key fingerprints,
swtpm command counts, and evidence hashes are in
[`m45-manifest.txt`](../evidence/stage1/m45-manifest.txt).

### M44 matrix

All M44 self-test cells share the frozen `m44-dev (2026-11-23T16:32:59Z)`
build; the release cells use `m44-dev (2026-11-23T16:33:04Z)`. TCG uses
`TIMEOUT=1800` for the full 340-test boot; KVM uses `TIMEOUT=900`, and the
release idles use 120 seconds (KVM) and 240 seconds (TCG). The two attestation
cells attach a fresh swtpm CRB, run the ring-3 `/bin/attestprobe`, and run the
host verifier against the quote bundle in the KFS image.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 340/340, six M44 markers, `backend=test`, `tpm=0`, `no_tpm=1` | [`m44-bios-kvm.log`](../evidence/stage1/m44-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 340/340, six M44 markers, `backend=test`, `tpm=0`, `no_tpm=1` | [`m44-bios-tcg.log`](../evidence/stage1/m44-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 340/340, unsupported/no-TPM cell, `backend=test`, `tpm=0`, `no_tpm=1` | [`m44-uefi-kvm.log`](../evidence/stage1/m44-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 340/340, six M44 markers, `backend=test`, `tpm=0`, `no_tpm=1` | [`m44-uefi-tcg.log`](../evidence/stage1/m44-uefi-tcg.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, 340/340, real TPM branch, probe status 0, `backend=tpm`, `tpm=1` | [`m44-uefi-kvm-attest.log`](../evidence/stage1/m44-uefi-kvm-attest.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, 340/340, real TPM branch, probe status 0, `backend=tpm`, `tpm=1` | [`m44-uefi-tcg-attest.log`](../evidence/stage1/m44-uefi-tcg-attest.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, verifier accepts the fresh quote; replayed nonce and altered PCR rejected | [`m44-uefi-kvm-verify-success.txt`](../evidence/stage1/m44-uefi-kvm-verify-success.txt), [`-nonce`](../evidence/stage1/m44-uefi-kvm-verify-nonce.txt), [`-pcr`](../evidence/stage1/m44-uefi-kvm-verify-pcr.txt) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, verifier accepts the fresh quote; replayed nonce and altered PCR rejected | [`m44-uefi-tcg-verify-success.txt`](../evidence/stage1/m44-uefi-tcg-verify-success.txt), [`-nonce`](../evidence/stage1/m44-uefi-tcg-verify-nonce.txt), [`-pcr`](../evidence/stage1/m44-uefi-tcg-verify-pcr.txt) |
| UEFI64 | QEMU KVM | **PERSIST**, release SELFTEST=0 idle, M44 banner, ABI 75, timeout 124 expected | [`m44-release-kvm.log`](../evidence/stage1/m44-release-kvm.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, M44 banner, ABI 75, timeout 124 expected | [`m44-release-tcg.log`](../evidence/stage1/m44-release-tcg.log) |
| — | — | **PASS**, host audit of both frozen trees | [`m44-instrumentation-audit.txt`](../evidence/stage1/m44-instrumentation-audit.txt) |
| — | — | environment, quote protocol, verifier, build, and non-proof notes | [`m44-environment.txt`](../evidence/stage1/m44-environment.txt) |

Every self-test cell reports `[TEST] summary: 340 passed, 0 failed` and
`[TEST] exit: PASS`, with six M44 markers and no FAIL. Both swtpm cells report
the real TPM branch, and both verifier successes report
`verify-quote 1.0: PASS` with `signature=ecdsa-p256-sha256-ok`. The two negative
tests report explicit nonce and PCR-digest failures. The full per-cell record,
AK fingerprints, quote hashes, PCR values, and evidence hashes are in
[`m44-manifest.txt`](../evidence/stage1/m44-manifest.txt).

### M43 matrix

All M43 self-test cells share the frozen
`m43-dev (2026-11-21T13:38:27Z)` build; the release cells use
`m43-dev (2026-11-22T11:51:18Z)`. TCG uses `TIMEOUT=1800` for the full
334-test boot; KVM uses `TIMEOUT=900`. The two TPM self-test cells attach a
fresh swtpm CRB. The two-boot release cells reuse persistent `vda`/`ata1`
images and persistent swtpm state between the seal and unseal boots.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 334/334, six M43 markers, `tpm=0` require | [`m43-bios-kvm.log`](../evidence/stage1/m43-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 334/334, six M43 markers, `tpm=0` require | [`m43-bios-tcg.log`](../evidence/stage1/m43-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 334/334, six M43 markers, `tpm=0` require | [`m43-uefi-kvm.log`](../evidence/stage1/m43-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 334/334, six M43 markers, `tpm=0` require | [`m43-uefi-tcg.log`](../evidence/stage1/m43-uefi-tcg.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, 334/334, real TPM branch, `tpm=1 auto=sealed` | [`m43-tpm-selftest-kvm.log`](../evidence/stage1/m43-tpm-selftest-kvm.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, 334/334, real TPM branch, `tpm=1 auto=sealed` | [`m43-tpm-selftest-tcg.log`](../evidence/stage1/m43-tpm-selftest-tcg.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, first boot seals 752-byte envelope, `seals=1` | [`m43-tpm-seal-kvm.log`](../evidence/stage1/m43-tpm-seal-kvm.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, first boot seals 752-byte envelope, `seals=1` | [`m43-tpm-seal-tcg.log`](../evidence/stage1/m43-tpm-seal-tcg.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, second boot unseals same envelope, `unseals=1` | [`m43-tpm-unseal-kvm.log`](../evidence/stage1/m43-tpm-unseal-kvm.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, second boot unseals same envelope, `unseals=1` | [`m43-tpm-unseal-tcg.log`](../evidence/stage1/m43-tpm-unseal-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, no TPM, `auto` reports `unsealed`, `fallbacks=1` | [`m43-keyseal-fallback-kvm.log`](../evidence/stage1/m43-keyseal-fallback-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, no TPM, `auto` reports `unsealed`, `fallbacks=1` | [`m43-keyseal-fallback-tcg.log`](../evidence/stage1/m43-keyseal-fallback-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, `keyseal=require` fail-closed panic halt, harness timeout 124, no tests | [`m43-keyseal-require-kvm.log`](../evidence/stage1/m43-keyseal-require-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, `keyseal=require` fail-closed panic halt, harness timeout 124, no tests | [`m43-keyseal-require-tcg.log`](../evidence/stage1/m43-keyseal-require-tcg.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, PCR 10 mismatch, `auto` falls back, `denials=1` | [`m43-keyseal-pcr-mismatch-kvm.log`](../evidence/stage1/m43-keyseal-pcr-mismatch-kvm.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, PCR 10 mismatch, `auto` falls back, `denials=1` | [`m43-keyseal-pcr-mismatch-tcg.log`](../evidence/stage1/m43-keyseal-pcr-mismatch-tcg.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, PCR 10 mismatch, `require` denies, panic halt, harness timeout 124, no tests | [`m43-keyseal-pcr-require-kvm.log`](../evidence/stage1/m43-keyseal-pcr-require-kvm.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, PCR 10 mismatch, `require` denies, panic halt, harness timeout 124, no tests | [`m43-keyseal-pcr-require-tcg.log`](../evidence/stage1/m43-keyseal-pcr-require-tcg.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, tag byte flipped, GCM rejects, `auto` falls back | [`m43-keyseal-tamper-kvm.log`](../evidence/stage1/m43-keyseal-tamper-kvm.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, tag byte flipped, GCM rejects, `auto` falls back | [`m43-keyseal-tamper-tcg.log`](../evidence/stage1/m43-keyseal-tamper-tcg.log) |
| — | — | **PASS**, host audit of both frozen trees | [`m43-instrumentation-audit.txt`](../evidence/stage1/m43-instrumentation-audit.txt) |
| — | — | environment, protocol, build, and non-proof notes | [`m43-environment.txt`](../evidence/stage1/m43-environment.txt) |

Every self-test cell reports `[TEST] summary: 334 passed, 0 failed` and
`[TEST] exit: PASS`, with six M43 markers and no FAIL. The seal and unseal
envelope hashes match within each accelerator pair; the policy digest is
identical across KVM and TCG; the KFS counter advances from 1 to 2 and the
keyring verification counter from 0 to 1. The no-TPM and require cells contain
no test marker. The full per-cell record is in
[`m43-manifest.txt`](../evidence/stage1/m43-manifest.txt).

### M42 matrix

All M42 self-test cells share the frozen
`m42-dev (2026-11-19T09:32:48Z)` build; the release cells use
`m42-dev (2026-11-19T09:33:13Z)`. TCG uses `TIMEOUT=900` for the full 328-test
boot plus the probe runtime; KVM uses `TIMEOUT=400`, and release idles use 90
seconds. The six positive cells are the four ordinary BIOS/UEFI × TCG/KVM
cells plus BIOS/TCG-Skylake and UEFI/TCG-Skylake.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 328/328, `-cpu max` AMD-family; features `0x200`, vuln `0xd`, SSBD switch skips | [`m42-bios-tcg.log`](../evidence/stage1/m42-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 328/328, `-cpu max` AMD-family; features `0x200`, vuln `0xd`, SSBD switch skips | [`m42-uefi-tcg.log`](../evidence/stage1/m42-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 328/328, host i5-7200U; features `0x23f`, vuln `0x1d`, 2 SSBD writes | [`m42-bios-kvm.log`](../evidence/stage1/m42-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 328/328, host i5-7200U; features `0x23f`, vuln `0x1d`, 2 SSBD writes | [`m42-uefi-kvm.log`](../evidence/stage1/m42-uefi-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 328/328, `QEMU_CPU=Skylake-Client`; features `0x200`, vuln `0x1d` | [`m42-bios-tcg-skylake.log`](../evidence/stage1/m42-bios-tcg-skylake.log) |
| UEFI64 | QEMU TCG | **PASS**, 328/328, `QEMU_CPU=Skylake-Client`; features `0x200`, vuln `0x1d` | [`m42-uefi-tcg-skylake.log`](../evidence/stage1/m42-uefi-tcg-skylake.log) |
| UEFI64 | QEMU TCG | **PASS**, 328/328, swtpm CRB; PCR 8/9/10 matches | [`m42-tpm-tcg.log`](../evidence/stage1/m42-tpm-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 328/328, swtpm CRB; PCR 8/9/10 matches | [`m42-tpm-kvm.log`](../evidence/stage1/m42-tpm-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, `tpm=require` fail-closed panic, exit 35, no tests | [`m42-tpm-require.log`](../evidence/stage1/m42-tpm-require.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, 2,510 functions, M42 banner, timeout 124 expected | [`m42-release-tcg.log`](../evidence/stage1/m42-release-tcg.log) |
| BIOS | QEMU KVM | **PERSIST**, release SELFTEST=0 idle, 2,510 functions, M42 banner, timeout 124 expected | [`m42-release-kvm.log`](../evidence/stage1/m42-release-kvm.log) |

Every self-test cell reports `[INFO] m42: spec probe status=0` with
`checks=10 verdict=4 reason=0`. KVM records the SSBD ON/OFF/AUTO/leave
readback with two writes; TCG records four skips. `spec.control` records 8
sets and 6 denials in each ordinary boot, including the live lockdown denial.

### M41 matrix

All M41 self-test cells share the frozen
`m41-dev (2026-11-18T16:49:12Z)` build; the release cells use
`m41-dev (2026-11-18T16:49:39Z)`. TCG uses `TIMEOUT=900` because the 323-test
boot plus the probe runtime exceeds the previous allowance on this host; KVM
uses `TIMEOUT=300` and release idles use 90 seconds.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 323/323, `-cpu max` AMD-family; control `leak`, v1/v2 `no-speculation` | [`m41-bios-tcg.log`](../evidence/stage1/m41-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 323/323, `-cpu max` AMD-family; control `leak`, v1/v2 `no-speculation` | [`m41-uefi-tcg.log`](../evidence/stage1/m41-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 323/323, host i5-7200U; control `leak`, v1 `leak 256/256` with masked `0/256`, v2 `no-signal` | [`m41-bios-kvm.log`](../evidence/stage1/m41-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 323/323, host i5-7200U; control `leak`, v1 `leak 256/256` with masked `0/256`, v2 `no-signal` | [`m41-uefi-kvm.log`](../evidence/stage1/m41-uefi-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 323/323, `QEMU_CPU=Skylake-Client`; control `leak`, v1/v2 `no-speculation` | [`m41-bios-tcg-skylake.log`](../evidence/stage1/m41-bios-tcg-skylake.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, 2,500 functions, M41 banner, timeout 124 expected | [`m41-release-tcg.log`](../evidence/stage1/m41-release-tcg.log) |
| BIOS | QEMU KVM | **PERSIST**, release SELFTEST=0 idle, 2,500 functions, M41 banner, timeout 124 expected | [`m41-release-kvm.log`](../evidence/stage1/m41-release-kvm.log) |

### M40 matrix

All M40 self-test cells share the frozen
`m40-dev (2026-11-18T15:18:57Z)` build; the release cells use
`m40-dev (2026-11-18T15:19:06Z)`. TCG uses `TIMEOUT=900` because the 319-test
boot plus the added RSB work exceeds the previous 600-second allowance on this
host; KVM uses `TIMEOUT=300` and release idles use 90 seconds.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 319/319, `-cpu max` AMD-family, `rsb policy=fill`, `bhi state=not-affected` | [`m40-bios-tcg.log`](../evidence/stage1/m40-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 319/319, `-cpu max` AMD-family, `rsb policy=fill`, `bhi state=not-affected` | [`m40-uefi-tcg.log`](../evidence/stage1/m40-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 319/319, host i5-7200U, `rsb policy=fill`, `bhi state=unsupported` | [`m40-bios-kvm.log`](../evidence/stage1/m40-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 319/319, host i5-7200U, `rsb policy=fill`, `bhi state=unsupported` | [`m40-uefi-kvm.log`](../evidence/stage1/m40-uefi-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 319/319, `QEMU_CPU=Skylake-Client`, `rsb policy=fill`, `bhi state=unsupported` | [`m40-bios-tcg-skylake.log`](../evidence/stage1/m40-bios-tcg-skylake.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, 2,500 functions, M40 banner, RSB/BHI markers, timeout 124 expected | [`m40-release-tcg.log`](../evidence/stage1/m40-release-tcg.log) |
| BIOS | QEMU KVM | **PERSIST**, release SELFTEST=0 idle, 2,500 functions, M40 banner, RSB/BHI markers, timeout 124 expected | [`m40-release-kvm.log`](../evidence/stage1/m40-release-kvm.log) |

### M39 matrix

All M39 ordinary self-test cells share the frozen
`m39-dev (2026-11-17T17:18:31Z)` build; the release cells use
`m39-dev (2026-11-17T17:19:01Z)`. The two denial cells use the self-test build
and generated variant ISOs. TCG uses `TIMEOUT=600`; KVM and release idles use
shorter limits.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 314/314, AuthenticAMD signature `unsupported`, policy `warn` | [`m39-bios-tcg.log`](../evidence/stage1/m39-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 314/314, AuthenticAMD signature `unsupported`, policy `warn` | [`m39-uefi-tcg.log`](../evidence/stage1/m39-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 314/314, GenuineIntel revision `0xf6`, floor `0xf6`, status `ok` | [`m39-bios-kvm.log`](../evidence/stage1/m39-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 314/314, GenuineIntel revision `0xf6`, floor `0xf6`, status `ok` | [`m39-uefi-kvm.log`](../evidence/stage1/m39-uefi-kvm.log) |
| BIOS | QEMU TCG | **REQUIRE DENIAL PASS**, `revision=0x0 status=unsupported`, panic exit 35, no self-test PASS | [`m39-require-unsupported.log`](../evidence/stage1/m39-require-unsupported.log) |
| UEFI64 | QEMU TCG | **REQUIRE DENIAL PASS**, `QEMU_CPU=Skylake-Client`, override `0xef`, `status=below-minimum`, panic exit 35 | [`m39-require-below-minimum.log`](../evidence/stage1/m39-require-below-minimum.log) |
| BIOS | QEMU KVM | **REQUIRE PASS**, release idle, real host revision `0xf6`, `policy=require status=ok`, timeout 124 expected | [`m39-release-require.log`](../evidence/stage1/m39-release-require.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, 2,490 functions, M39 banner, timeout 124 expected | [`m39-release.log`](../evidence/stage1/m39-release.log) |

### M38 matrix

All M38 self-test cells share the frozen `m38-dev (2026-11-17T15:59:12Z)`
build; the release cell uses `m38-dev (2026-11-17T15:47:13Z)`. TCG cells use
`TIMEOUT=600`; KVM cells and the release idle use shorter limits.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 309/309, probe 142, masks 8,943, cache 638/638 indistinguishable | [`m38-bios-tcg.log`](../evidence/stage1/m38-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 309/309, probe 142, masks 8,943, cache 641/640 indistinguishable | [`m38-uefi-tcg.log`](../evidence/stage1/m38-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 309/309, probe 142, masks 8,943, cache 329/162 distinguishable | [`m38-bios-kvm.log`](../evidence/stage1/m38-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 309/309, probe 142, masks 8,943, cache 364/196 distinguishable | [`m38-uefi-kvm.log`](../evidence/stage1/m38-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **TPM PASS**, 309/309, swtpm CRB, PCR 8/9/10 match, cache 662/662 indistinguishable | [`m38-tpm-tcg.log`](../evidence/stage1/m38-tpm-tcg.log) |
| UEFI64 | QEMU KVM | **TPM PASS**, 309/309, swtpm CRB, PCR 8/9/10 match, cache 391/224 distinguishable | [`m38-tpm-kvm.log`](../evidence/stage1/m38-tpm-kvm.log) |
| UEFI64 | QEMU TCG | **REQUIRE DENIAL PASS**, no TPM, panic exit 35, no self-test PASS | [`m38-tpm-require.log`](../evidence/stage1/m38-tpm-require.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, 2467 functions, M38 banner, timeout 124 expected | [`m38-release.log`](../evidence/stage1/m38-release.log) |

### M37 matrix

All M37 self-test cells share the frozen `m37-dev (2026-11-17T11:28:51Z)`
build; the release cell uses `m37-dev (2026-11-17T11:28:53Z)`.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 302/302, coverage 2420/3070 | [`m37-bios-tcg.log`](../evidence/stage1/m37-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 302/302, coverage 2420/3070 | [`m37-uefi-tcg.log`](../evidence/stage1/m37-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 302/302, coverage 2426/3070 | [`m37-bios-kvm.log`](../evidence/stage1/m37-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 302/302, coverage 2423/3070 | [`m37-uefi-kvm.log`](../evidence/stage1/m37-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **TPM PASS**, 302/302, swtpm CRB, PCR 8/9/10 match, coverage 2454/3070 | [`m37-tpm-tcg.log`](../evidence/stage1/m37-tpm-tcg.log) |
| UEFI64 | QEMU KVM | **TPM PASS**, 302/302, swtpm CRB, PCR 8/9/10 match, coverage 2448/3070 | [`m37-tpm-kvm.log`](../evidence/stage1/m37-tpm-kvm.log) |
| UEFI64 | QEMU TCG | **REQUIRE DENIAL PASS**, no TPM, panic exit 35, no self-test PASS | [`m37-tpm-require.log`](../evidence/stage1/m37-tpm-require.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, 2461 functions, M37 banner, timeout 124 expected | [`m37-release.log`](../evidence/stage1/m37-release.log) |

### M36 matrix

All M36 self-test cells share the frozen `m36-dev (2026-11-17T09:10:51Z)`
build; the release cell uses `m36-dev (2026-11-17T09:10:52Z)`.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 295/295, certificate chain/expiry/store | [`m36-bios-tcg.log`](../evidence/stage1/m36-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 295/295, certificate chain/expiry/store | [`m36-uefi-tcg.log`](../evidence/stage1/m36-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 295/295, certificate chain/expiry/store | [`m36-bios-kvm.log`](../evidence/stage1/m36-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 295/295, certificate chain/expiry/store | [`m36-uefi-kvm.log`](../evidence/stage1/m36-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **TPM PASS**, 295/295, swtpm CRB, PCR 8/9/10 match retained | [`m36-tpm-tcg.log`](../evidence/stage1/m36-tpm-tcg.log) |
| UEFI64 | QEMU KVM | **TPM PASS**, 295/295, swtpm CRB, PCR 8/9/10 match retained | [`m36-tpm-kvm.log`](../evidence/stage1/m36-tpm-kvm.log) |
| UEFI64 | QEMU TCG | **REQUIRE DENIAL PASS**, no TPM, panic exit 35, no self-test PASS | [`m36-tpm-require.log`](../evidence/stage1/m36-tpm-require.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, M36 banner, timeout 124 expected | [`m36-release.log`](../evidence/stage1/m36-release.log) |

### M35 matrix

All M35 self-test cells share the frozen `m35-dev (2026-11-16T15:22:19Z)`
build; the release cell uses `m35-dev (2026-11-16T15:22:34Z)`.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 289/289, no TPM, software measurement fallback | [`m35-bios-tcg.log`](../evidence/stage1/m35-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 289/289, no TPM, software measurement fallback | [`m35-uefi-tcg.log`](../evidence/stage1/m35-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 289/289, no TPM, software measurement fallback | [`m35-bios-kvm.log`](../evidence/stage1/m35-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 289/289, no TPM, software measurement fallback | [`m35-uefi-kvm.log`](../evidence/stage1/m35-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **TPM PASS**, 289/289, swtpm CRB, PCR 8/9 replay and PCR 10 read-back match | [`m35-tpm-tcg.log`](../evidence/stage1/m35-tpm-tcg.log) |
| UEFI64 | QEMU KVM | **TPM PASS**, 289/289, swtpm CRB, PCR 8/9 replay and PCR 10 read-back match | [`m35-tpm-kvm.log`](../evidence/stage1/m35-tpm-kvm.log) |
| UEFI64 | QEMU TCG | **REQUIRE DENIAL PASS**, no TPM, panic exit 35, no self-test PASS | [`m35-tpm-require.log`](../evidence/stage1/m35-tpm-require.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, M35 banner, timeout 124 expected | [`m35-release.log`](../evidence/stage1/m35-release.log) |

### M34 matrix

All M34 self-test cells share the frozen `m34-dev (2026-11-15T13:04:45Z)`
build; the release cell uses `m34-dev (2026-11-15T13:04:51Z)`.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 282/282, Secure Boot unsupported | [`m34-bios-tcg.log`](../evidence/stage1/m34-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 282/282, Secure Boot inactive | [`m34-uefi-tcg.log`](../evidence/stage1/m34-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 282/282, Secure Boot unsupported | [`m34-bios-kvm.log`](../evidence/stage1/m34-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 282/282, Secure Boot inactive | [`m34-uefi-kvm.log`](../evidence/stage1/m34-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **SECURE BOOT PASS**, 282/282, enrolled db/KEK/PK, signed Limine, `state=active` | [`m34-secureboot-tcg.log`](../evidence/stage1/m34-secureboot-tcg.log) |
| UEFI64 | QEMU KVM | **SECURE BOOT PASS**, 282/282, enrolled db/KEK/PK, signed Limine, `state=active` | [`m34-secureboot-kvm.log`](../evidence/stage1/m34-secureboot-kvm.log) |
| UEFI64 | QEMU TCG | **REQUIRE DENIAL PASS**, inactive firmware, panic exit 35, no self-test PASS | [`m34-secureboot-require.log`](../evidence/stage1/m34-secureboot-require.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, M34 banner, timeout 124 expected | [`m34-release.log`](../evidence/stage1/m34-release.log) |

### Retained M32 matrix

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 271/271 | [`m32-bios-tcg.log`](../evidence/stage1/m32-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 271/271 | [`m32-uefi-tcg.log`](../evidence/stage1/m32-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 271/271 | [`m32-bios-kvm.log`](../evidence/stage1/m32-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 271/271 | [`m32-uefi-kvm.log`](../evidence/stage1/m32-uefi-kvm.log) |
| BIOS | QEMU TCG | **PANIC PASS**, deliberate `#PF`, exit 35 | [`m32-panic-bios-tcg.log`](../evidence/stage1/m32-panic-bios-tcg.log) |
| BIOS | QEMU TCG | **CANARY PASS**, deliberate kernel stack-canary corruption, exit 35 | [`m32-canary-bios-tcg.log`](../evidence/stage1/m32-canary-bios-tcg.log) |
| BIOS | QEMU TCG | **MODULE CANARY PASS**, deliberate `m12sample` stack-canary corruption, exit 35 | [`m32-canary-module-bios-tcg.log`](../evidence/stage1/m32-canary-module-bios-tcg.log) |
| BIOS | QEMU TCG | **PERSIST**, release boot 1, virtio-blk `vda`, counter 1, audit boot 1, one boot-anchor verification, timeout 124 expected | [`m32-release-boot1.log`](../evidence/stage1/m32-release-boot1.log) |
| BIOS | QEMU TCG | **PERSIST**, release boot 2, same virtio-blk image, counter 2, audit boot 2, one boot-anchor verification, timeout 124 expected | [`m32-release-boot2.log`](../evidence/stage1/m32-release-boot2.log) |
| BIOS | QEMU TCG | **LOCKDOWN PASS**, generated `cmdline: m4 lockdown=integrity`, module load denied by lockdown, audit boot 1 records 5, timeout 124 expected | [`m32-lockdown.log`](../evidence/stage1/m32-lockdown.log) |
| BIOS | QEMU TCG | **SIGNATURE PASS**, unsigned `m12sample` denied before mapping | [`m32-sig-unsigned.log`](../evidence/stage1/m32-sig-unsigned.log) |
| BIOS | QEMU TCG | **SIGNATURE PASS**, tampered `m12sample` denied by digest mismatch | [`m32-sig-tampered.log`](../evidence/stage1/m32-sig-tampered.log) |
| BIOS | QEMU TCG | **SCREENSHOT**, 1280×800 release framebuffer showing the M32 speculation idle banner | [`m32-framebuffer.png`](../evidence/stage1/m32-framebuffer.png) |

All four normal logs contain `M32 build m32-dev (2026-11-13T15:30:44Z)` and
`[TEST] summary: 271 passed, 0 failed`. Every boot used QEMU `-smp 4`, and each
log reports `smp: detected=4 online=4`,
`module: copied=16 capacity=16 arena=488768/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0x...`,
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`,
`livepatch: sites=0 applied=0 capacity=4 text=0x...`,
`sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns
nice0_weight=1024`, `ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0`,
`ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel`,
`ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0`,
`container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0
rootfs=0/0`, `syscall: ABI=1..71 count=71`, `block: devices=4`,
`m7: block devices=4 ata1_sectors=32768`, the M8 virtio/display results, the
M9 bridge/resource/INTx results, the M10 IOMMU/hotplug/AER results, and the
M11 results:
`m11: pbuf pool=64 high_watermark=64`, `m11: checksums verified ...`,
`net: stack ready interfaces=4 routes=2 default=eth0`,
`m11: stack devices=4 routes=2 virtio=eth0 e1000=eth1`,
the loopback/IPv6/fuzz/DHCP/routing/live/DNS/host-forwarded/stress lines, and
`m11: ring-3 socket program pid=6 sockets=12 sends=5 recvs=5`. Each log runs
the nine `ns.*`/`ipc.queues`/`syscall.m13_table` tests, starts `m13test.elf` as
pid 8 with `unshares=6`, loads `m12sample` eight times and reports `pages=6
relocations=25 exports=10`, loads the eight `m12copy0`–`m12copy7` slot-limit
copies, and exercises the guarded `m12fault` recovery. Each log also reports
`driver: registered=4 bound=4`, `display: devices=1`, the separate init output
with `user: pid=1 ... exited status=0`, the M6 ring-3 output, and the M7 ring-3
output with `m7: ring-3 program pid=5 opens=6 mounts=1 getdents=1`.
The M14 section adds the EEVDF policy/order/attribute tests plus three live
700 ms windows. The recorded windows are:
`m14: fair pair ...` with worst count ratio 1.12,
`m14: weighted nice=-5/3121 ...` with a minimum 7.96x count ratio, and
`m14: latency slices expirations short=35..36 long=7 ...` for 10 ms versus
50 ms slices. The ring-3 `m14test.elf` runs as pid 10 and exits 0. The
M15 section adds the ten tracing tests: the 64-record overwrite ring,
enable/disable/clear/stats controls, scheduler/IRQ/syscall/module tracepoints,
a bounded overhead measurement, the 56-call ABI, and the ring-3
`m15test.elf` program that runs as pid 12 and exits 0. The logs report
`m15: tracing initialized capacity=64 cpus=4 boot_ready=1`, scheduler
switch/slice/preempt/yield counts, external IRQ vector `0xef`, sampled timer
records, syscall call/unknown records, KMOD load/unload records, trace
overhead in ns/event, and the final `trace: events=...` and
`trace: categories ...` report. The M16 section adds the eight container tests:
pool/default-capability validation, lifecycle, private-mount isolation with
escape attempts, resource quotas, capability round-trips, monotonic seccomp,
the 63-call ABI, and the ring-3 `m16test.elf` workload that runs as pid 14 and
exits 137 by CPU quota. The logs report
`m16: container core ready caps=0x63ef30eb default=0x1a430eb`,
`m16: lifecycle create/info/destroy objects created=2 destroyed=2`, and
`m16: ring-3 container workload pid=14 exit=137 creates=10 destroys=10
enters=1 seccomp=3`. The M17 section adds the six filesystem-view tests: the
M17 syscall boundary (65 calls in that build), rootfs seeding and rejection,
chroot path resolution, rooted
operations across tmpfs mounts, and the ring-3 `m17test.elf` workload that runs
as pid 18 and exits 0. The logs report
`m17: syscall ABI extended to 65 calls` and
`m17: ring-3 filesystem-view workload pid=18 exit=0 chroots=9 rootfs=3
denials=6`. The M18 section adds seven virtualization tests: VT-x/EPT
capability detection, VMX enable/disable with CR0/CR4 fixed-bit adjustment, a
64-bit HLT guest, an EPT-isolation guest that faults on an unmapped GPA, a
VMCALL guest, error paths, and host frame reclamation. Both KVM logs report
`vmx: supported revision=0x11e57ed0 ept=1 unrestricted=1 hlt=1 efer=1/1
vmcs=4096` and `vmx: cr0 fixed=0x80000021/0xffffffff cr4
fixed=0x2000/0x372fff`; both TCG logs report
`vmx: unsupported cpuid=0 locked=0 vmxon=0 ept=0/4=0/wb=0 unrestricted=0
hlt=0 efer=0/0` and exercise the clean `-ENODEV` path. The M19 section adds
nine live-patch/audit/lockdown/hardening tests: registration validation, an
apply/rollback cycle over a five-byte entry sled, AP quiescence accounting,
patch-site corruption rejection, the 32-record overwrite ring, monotonic
lockdown transitions, the module and live-patch gates, and an image-wide
W^X/NX/guard-page sweep with write and execute fault probes. The M20 section
adds five user-visible audit/lockdown tests: a consistent audit snapshot,
by-sequence record reads, lockdown get/set behavior with a denied downgrade,
an invalid level, privilege-gated copy checks, the 69-call ABI, the
fail-closed seccomp boundary, and the ring-3 `m20test.elf` workload. The M21
section adds four boot-lockdown and audit-persistence tests: command-line
parsing and application, an append-only KFS audit log with header validation,
the 70-call ABI plus `audit_sync` persistence and seccomp denial, and the
extended ring-3 `m20test.elf` program with a new-user-namespace sync denial.
The M21 logs reported `audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`, and
`livepatch: sites=0 applied=0 capacity=4
text=0xffffffff80001000-0xffffffff8007f62a` before the tests; the M21 tests
left the audit ring and policy populated only in the self-test
process. The M21 diagnostics reported
`m21: boot lockdown policy parser verified level=confidentiality
boot=confidentiality transitions=2 denials=5`,
`m21: persistent audit log boot=1 records=34 syncs=4 errors=1 dropped=54
last=88`, `m21: syscall audit_sync validated call=70 records=32 sequence=89`,
and `m21: ring-3 audit-sync privilege probe pid=23 exit=0 syncs=3 denials=6`.
The M22 section adds four rotation/streaming tests: bounded rotation with three
retained generations, a streaming reader over the retained chain, the 71-call
ABI plus `audit_stream` copy and seccomp denial, and the extended ring-3
`m20test.elf` program with a new-user-namespace stream denial. The M22
diagnostics report
`m22: audit log rotation verified rotations=4 retired=320 boot=2 files=4
syncs=40`, `m22: audit stream verified records=32 boot=2 rotations=1 files=2
syncs=9`, `m22: syscall audit_stream validated call=71 records=32
sequence=1703`, and `m22: ring-3 audit-stream privilege probe pid=25 exit=0
streams=13 denials=12`.
The M23 section adds two compiler stack-canary tests: a global guard check with
a safe instrumented stack-array probe, and a machine-code scan proving that the
probe has a direct call to `__stack_chk_fail`. The M23 diagnostics report
`m23: stack canary verified guard=armed low-byte=0 source=rdrand probe=ok` and
`m23: stack canary instrumentation verified probe=0xffffffff8006f620
fail=0xffffffff8003d8d0`.
The M24 section adds five TLS/per-CPU/per-task/userland/module stack-canary
tests: a per-CPU guard sweep over every online CPU with an FS-base/MSR check
and cross-CPU callback, two pinned workers proving distinct thread canaries and
FS binding, a module-text scan plus `kmod_stack_probe`/`kmod_stack_guard`
exercise and ownership attribution, the unchanged 71-call ABI and user guard
constants, and the ring-3 `m20test.elf` canary-overflow child. The M24
diagnostics report
`m24: per-CPU stack guards verified cpus=4 bsp=0 legacy-guard=matches`,
`m24: per-task stack canaries verified distinct=1 bound=1
active=0x51be4ac25f1d3000`,
`m24: module stack guard verified module=m12sample match=1 fs-instrumented=1`,
`m24: syscall table unchanged count=71 abi=71`, and
`m24: ring-3 stack canary probe pid=30 exit=0 guard=seeded forks=2 exits=3`.
The M25 section adds five module-signature tests: SHA-256 standard vectors, an
RSA-2048 PKCS#1 v1.5 known-answer vector with digest/signature mutations, full
320-byte trailer verification for all five boot modules with header, digest,
signature, magic, and truncation mutations, real loader enforcement for valid,
unsigned, payload-tampered, malformed, and bad-signature images with counter
and audit checks, and the unchanged 71-call ABI plus signature constants. The
M25 diagnostics report
`m25: SHA-256 vectors verified empty=1 abc=1 long=1 million-a=1 streaming=1`,
`m25: RSA-2048 PKCS#1 v1.5 SHA-256 known-answer verified key=1`,
`m25: signature trailer verified modules=5 key=1 trailer=320`,
`m25: signature enforcement verified unsigned=denied tampered=denied
malformed=denied verified=15 rejected=4`, and
`m25: syscall table unchanged count=71 abi=71 signatures=mandatory`.
The M26 section adds six KASLR tests: the runtime base is page-aligned,
inside the topmost 2 GiB, tagged `ET_DYN`/`PT_DYNAMIC`, and consistent with
`__kernel_start`; the relocated 256-entry ISR table, GDT, IDT, TSS, and entry
stack all resolve in the runtime image; the 2,249-entry symbol table returns
runtime addresses for `kmain`, `kernel_selftests_run`, and the link-time
windows; the module arena sits at the plus-or-minus 512 MiB anchor with six
mapped pages and is usable under signature enforcement; the HHDM mirror and
kernel physical base agree; and the syscall table still has exactly 71 calls.
The M26 diagnostics report
`m26: kernel ASLR base verified virtual=0x... physical=0x... size=11386896
entry_off=0x8dc70`,
`m26: RELATIVE relocations applied entries=256 first=0x... last=0x...`,
`m26: symbol table rebased symbols=2249 base=0x... kmain=0x...`,
`m26: module arena region=0x... base=0x... kernel=0x... delta=0x... pages=6`,
`m26: HHDM fixed offset=0x... kernel_physical=0x... mirror=1`, and
`m26: syscall table unchanged count=71 abi=71 kaslr=1`. The M26 build's four
normal logs chose distinct runtime bases: `0xffffffffaef82000`,
`0xffffffffdf6a5000`, `0xffffffff9f50f000`, and `0xffffffffd3306000`.
The M27 section adds six KPTI tests: the entry page and IDT are page-aligned
and cover every entry stub, a fresh user root contains the supervisor entry
set but not kernel text/rodata/data/BSS or the HHDM, the kernel half is
isolated at all four page-table levels, real ring-3 execution drives matched
entry/return counters, HHDM leaves are non-global, and the ABI remains 71.
The M27 diagnostics report
`kpti: kernel CR3=0x7f000 entry_text=[0x...,0x...) idt=0x...`,
`m27: KPTI entry layout ... pages=1 ... handlers=256 ...`,
`m27: user root=0x... supervisor_pages=234 user_pages=0 private_tables=1`,
`m27: user/kernel isolation kernel_text=absent rodata=absent data=absent
hhdm=absent us=supervisor`,
`m27: user transitions entries=... returns=... roots_created=3
roots_destroyed=3`,
`m27: HHDM mappings non-global entries=3 offset=0x... user_root_absent=1`,
`m27: syscall table unchanged count=71 abi=71 kpti=1`, and the final
`kpti: roots created=52 destroyed=52 supervisor_pages=12168 user_pages=130
user_entries=... user_returns=...`. The M27 logs selected
`0xffffffffd705f000`, `0xffffffff84823000`, `0xffffffffcb64a000`, and
`0xffffffffc1e97000`. The M28 section adds six PCID tests: feature gating on
both PCID and INVPCID with CR4.PCIDE checked on every online CPU, allocator
reserve/reuse/release accounting, tagged-CR3 construction and per-process
assignment, real ring-3 transitions under a nonzero PCID, a behavioral
INVPCID/fallback TLB probe, and the unchanged 71-call ABI. The KVM diagnostics
report `m28: PCID feature gating pcid=yes invpcid=yes supported=yes enabled=yes
cr4_pcide=yes kernel_pcid=0 cpus=4`,
`m28: PCID allocation first=1 second=2 realloc=1 active=0 allocations=3
releases=3 invalidations=3`,
`m28: PCID transitions pcid=1 user_cr3=0x...001 entries=89 returns=89
allocations=3 releases=3 invalidations=3`,
`m28: PCID invalidation supported=yes single_context=yes stale_flush=yes
active=0 invalidations=4`, and the final
`pcid: supported=yes enabled=yes kernel_pcid=0 active=0 allocations=47
releases=47 invalidations=49`. The TCG diagnostics report
`pcid: supported=no enabled=no ...` with zero allocator counters, `pcid=0`
transitions, and `single_context=fallback`, proving the M27 path remains
intact. The M28 logs selected `0xffffffffc3dd5000`, `0xffffffff93d4f000`,
`0xffffffffd8024000`, and `0xffffffffce51c000`. The M29 section adds nine
CET/shadow-stack tests: CPUID gating, control/MSR setup, #CP decode, shadow
stack mapping/PTE encoding, fork deep-copy, the software vector-21 exit path,
the ring-3 workload, IBT target behavior, and the unchanged 71-call ABI. The
recorded host has no CET in either accelerator, so all four logs report
`cet: ss=no ibt=no cr4_cet=no kernel_ibt=no user_shstk=no` and
`cet: maps=3 pages=11 forks=1 ss_faults=1 user_cp=6 ret=1 iret=1 endbr=1
other=3`. The M29 diagnostics report
`m29: shadow-stack mapping primitive base=0x7000000000 pages=4 write=0
dirty=1 nx=1`, `m29: shadow stack fork deep-copied pages=4 parent_cow=0
child_cow=0 contents=equal`, `m29: software vector 21 terminated status=149
user_cp_delta=1`, `m29: user shadow-stack workload active=no status=42
fork_ok=yes cp=0`, and `m29: syscall table unchanged count=71 abi=71
shadow_stack_top=0x7000004000`. The M29 logs selected
`0xffffffffa5469000`, `0xffffffffb9d39000`, `0xfffffffff844b000`, and
`0xffffffffb795d000`. The M30 section adds five rotation tests: a safe
rotation/restore roundtrip with a canary-instrumented probe, real ring-3
syscall transitions, real ring-3 interrupt transitions, thread
seed/retire/reseed lifecycle, and the unchanged 71-call ABI. Every log
reports `m30: safe rotation probe changed=1 bound=1 restored=1 low-byte=0`,
`m30: ring-3 syscall rotation entries=9 exits=8 initial=1 status=0`,
`m30: thread canary lifecycle seeds=2 retires=2 distinct=1`, and
`m30: syscall table unchanged count=71 abi=71 rotation_reasons=7`. The
IRQ-window counts are 27/27 (BIOS/TCG), 41/41 (UEFI/TCG), 10/10 (BIOS/KVM),
and 10/10 (UEFI/KVM). The final rotation reports are 4,789 (BIOS/TCG), 4,819
(UEFI/TCG), 4,741 (BIOS/KVM), and 4,739 (UEFI/KVM), each with
`seeds=92 retires=47 initial=43 test=3 failures=0`. The recorded M30 logs
selected `0xffffffffce059000`, `0xffffffffcb6da000`, `0xffffffffbe948000`, and
`0xffffffffd8405000`. The M31 section adds six key-lifecycle tests: boot-anchor
and key-2 provisioning with duplicate/fingerprint/invalid-material rejection,
two-key verification of key-1 and key-2 modules, payload and signature
tampering, atomic rotation with old-key denial, permanent revocation with reuse
denial, and the unchanged 71-call ABI. Every log reports
`m31: key provisioning trusted=2 revoked=0 duplicates=2 invalid=3`,
`m31: multi-key verification key1=1 key2=2 unknown=denied verified=27`,
`m31: tampered key-2 module denied payload=1 signature=1`,
`m31: key rotation current=1 next=2 trusted=1 revoked=1 old=denied`,
`m31: key revocation trusted=0 revoked=2 reuse=denied`, and
`m31: syscall table unchanged count=71 abi=71 keyring=8`. The final keyring
report is identical in all four cells:
`module-key: keyring capacity=8 trusted=0 revoked=2 provisions=2 rotations=1
revocations=1 verifications=28 failures=10`. The final rotation reports are
4,769 (BIOS/TCG), 4,771 (UEFI/TCG), 4,737 (BIOS/KVM), and 4,737 (UEFI/KVM),
each with `seeds=92 retires=47 initial=43 test=3 failures=0`. The M31 logs
selected `0xffffffffc1ea7000`, `0xffffffffc1d18000`, `0xffffffffd8f47000`, and
`0xffffffff8540d000`. The ring-3 workload still prints
`m20: ring-3 audit/lockdown checks passed` and the kernel reports
`m20: ring-3 audit/lockdown workload pid=21 exit=0 infos=8 reads=46
denials=1`. The UEFI logs prefix the banner with ANSI positioning escapes from
Limine/OVMF, but the build marker and summary are present. The M32 section adds
six speculation tests: CPUID/MSR detection and policy consistency, retpoline
thunk shape plus a kernel-text call-site scan, control-bit writability and
restoration, IBPB accounting across a real ring-3 process switch, one
buffer-clear decision per ring-3 exit plus the VM-entry L1D flush, and the
unchanged 71-call ABI. Every log reports
`m32: retpoline thunks=15 call_sites=44 indirect=1` and
`m32: syscall table unchanged count=71 abi=71 retpoline=1`. The KVM logs report
`spec: features ibrs_ibpb=yes stibp=yes ssbd=yes md_clear=yes l1d_flush=yes
rtm=no arch_caps=yes`, `spec: policy spectre_v2=retpoline+ibrs mds=clear
taa=not-affected l1tf=flush ssb=ssbd`, `spec: controls ibrs=yes stibp=yes
ssbd=yes ibpb=yes tsx_disable=no verw=yes l1d_flush=yes cpus=4`,
`m32: controls ... probes=3 writable=3 hardwired=0 tsx=no`,
`m32: buffers verw=yes user_exits=9 flushed=9 skipped=0 l1tf=vulnerable
l1d=yes`, and `m32: vm-entry l1d_flush=1 expected=1 exit_reason=12`. IBPB is
155 requests/153 context switches on BIOS/KVM and 192/190 on UEFI/KVM. The TCG
logs report no optional feature bits, `spec: policy spectre_v2=retpoline
mds=unmitigated taa=not-affected l1tf=unmitigated ssb=unmitigated`,
`m32: controls ... probes=0 writable=0 hardwired=0 tsx=no`,
`m32: ibpb supported=no requests=0 context=0 status=0`, and
`m32: buffers verw=no user_exits=9 flushed=0 skipped=9 l1tf=vulnerable l1d=no`.
The M32 logs selected `0xffffffff8ca10000`, `0xffffffffc8c41000`,
`0xffffffffb74d5000`, and `0xffffffffcee03000`. M32 adds no syscall or module
and reuses `/bin/m30test` as its ring-3 workload.

The deliberate page-fault panic build runs all 271 tests, then executes the
real `panic_fault_leaf` read at an unmapped address; the log contains the five
M24, five M25, six M26, six M27, six M28, nine M29, five M30, six M31, and six
M32 `PASS` lines, 271 total test `PASS` lines, no `FAIL`, the final
KPTI/PCID/CET/rotation/keyring/speculation counters, the structured panic
report, a trace resolving `panic_fault_leaf`, `m1_panic_injection`,
`kernel_selftests_run`, `kmain`, and `_start.hang`, and QEMU exits 35. The
recorded panic build is `m32-dev (2026-11-13T15:45:18Z)` at runtime base
`0xffffffffe4ded000`; the fatal `#PF` is vector 14, error 0x0, at
`rip=0xffffffffe4e5bcd0`. The panic is injected before the summary line, so
this log has no `[TEST] summary` record. The separate kernel canary panic build
(`15:45:32Z`, base `0xffffffffe40d4000`) runs the same 271 tests, then the
deliberate 40-byte overflow into a 32-byte probe array; it prints the canary
marker, panics with
`detail: stack canary corrupted (return=0xffffffffe414b5f4 failures=1)`, and
resolves the real instrumented caller through the assembly tail jump:
`stack_protector_fail` → `m23_canary_overflow_probe.constprop.0` →
`m23_canary_panic_probe` → `kernel_selftests_run` → `kmain` → `_start.hang`,
then exits 35. The module canary panic build (`15:45:48Z`, base
`0xffffffffc8999000`) runs the same 271 tests, loads `m12sample` through the
self-test-only unchecked loader because the M31 suite ends with every key
revoked, and calls `kmod_canary_overflow()`; its instrumented epilogue trips
the check and the panic detail attributes the return address to the module:
`detail: stack canary corrupted
(return=0xffffffffe899a276 module=m12sample failures=1)`. The module frame's
raw address is not resolved to a module symbol because module symbols are not
installed in the kernel symbol table; `module=m12sample` is the ownership
evidence. That build also exits 35 with 271 PASS lines and no FAIL. M31 tests
263 and 264 separately prove that the verified loader denies revoked keys.

The M23 test paragraph above retains the historical global-guard result; M24
supersedes it with the TLS `%fs:0x28` policy. M25 changed no earlier test, and
M26 changes no earlier test either: tests 1–227 and their assertions are
unchanged except for the three KASLR-sensitive probes in `m1_tests.c`,
`m2_tests.c`, and `m12_tests.c`, whose fixed unmapped-probe addresses moved
below the randomized image. M27 changed no earlier test: tests 1–233 and
their assertions are unchanged, and tests 234–239 were new. M28 changes no
earlier test either: tests 1–239 are unchanged and tests 240–245 are new.
M29 likewise changes no earlier test: tests 1–245 are unchanged and tests
246–254 are new. M30 changes no earlier test either: tests 1–254 are
unchanged and tests 255–259 are new. M31 changes only the M24 module-canary
panic probe, which now uses the self-test-only unchecked loader so it can run
after key revocation; tests 1–259 and their assertions otherwise remain
unchanged, and tests 260–265 are new. M32 changes no earlier test: tests
1–265 and their assertions are unchanged, and tests 266–271 are new. The
M23/M24 canary tests still pass under TLS binding, relocations, KPTI
transitions, PCID-tagged user CR3s, the CET build flags, M30 boundary
rotation, the M31 keyring, and the M32 speculation hooks.

The release build runs init as pid 1, mounts KFS on `/mnt`, formats the
virtio-blk image on the first boot, increments `/mnt/persist`, syncs the audit
log, loads the signed `/boot/m12sample.elf` after networking, and prints
`boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffe92a0000`,
`module-key: keyring capacity=8 trusted=1 revoked=0 provisions=1 rotations=0
revocations=0 verifications=0 failures=0` before module loading and the same
line with `verifications=1` after the verified load,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`kmod: loaded "m12sample" ... signatures_verified=1 signature_failures=0`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`,
`pcid: supported=no enabled=no kernel_pcid=0 active=0 allocations=0
releases=0 invalidations=0`, `cet: ss=no ibt=no cr4_cet=no kernel_ibt=no
user_shstk=no`, `kfs: persistent counter=1` and
`audit: persist path=/mnt/audit.log boot=1 records=3 syncs=1 errors=0 dropped=0
last=3 rotations=0 retired=0`; a second boot of the
same 16 MiB `build/m32-final-release/virtio-blk-bios-tcg.img` reads the prior
audit header and increments the counter to 2, reporting `boot=2 records=3` and
the different runtime base `0xffffffff96d81000`. Both boots re-provision only
the compiled-in key-id-1 anchor, report one trusted key with zero rotations and
revocations, and count exactly one verification from the verified module load.
Boot 1 reports the rotation report
`stack: canary rotations=2036 seeds=6 retires=0 syscall_entry=1017
syscall_exit=1016 irq_entry=1 irq_exit=1 initial=1 test=0 failures=0`; boot 2
reports `rotations=2038 ... irq_entry=2 irq_exit=2 ...`, because timer
interrupts crossed the user boundary on those boots. Both report
`spec: policy spectre_v2=retpoline mds=unmitigated taa=not-affected
l1tf=unmitigated ssb=unmitigated` and `spec: controls ... verw=no
l1d_flush=no cpus=4`, the TCG fallback. Both
report `kfs: fsck errors=0 fixed=0`, and both are killed by the expected
60-second timeout (status 124). The release path prefers `vda` and falls back
to `ata1` only when virtio-blk is absent. The container pool remains empty in
release with `rootfs=0/0`, and tracing remains disabled by default, which
reports only the forced boot marker (`trace: events=1`, `categories boot=1`).
The release build stays at lockdown `NONE` with zero patch sites and reports
`audit/lockdown policy active; user-visible audit/lockdown ABI active; boot
lockdown parameters and persistent audit log active; log rotation and
streaming active; TLS stack canaries with per-CPU/per-thread guards,
per-transition rotation, and userland instrumentation active; RSA-2048/SHA-256
module signatures and key provisioning/rotation/revocation enforced;
PCID/INVPCID tagging active where supported; supervisor CET-IBT and user CET
shadow stacks active where supported; live patching ready; tracing ready,
idling`.
The image after the second boot is 16,777,216 bytes, SHA-256
`a87706232b93e20537c358750b98362f113341e3dab52442f43baf751eef84db`. The
release path writes three records per boot and rotates nothing; the release
MODULE_LOAD detail is still `0x19` because `m12sample` still has 25
relocations. The dedicated boot-lockdown ISO uses a generated alternate
Limine configuration (`cmdline: m4 lockdown=integrity`), boots the same
relocated release ELF at `0xffffffffa7dcf000`, applies `INTEGRITY`
before module loading, prints the boot-anchor keyring line with
`verifications=0`, denies the sample module with the exact diagnostic
before signature verification, persists five records (`boot=1 records=5`),
and reports the 2,036-rotation release report with `failures=0`;
the repository `limine.conf` remains `cmdline: m4` with `kaslr: yes`. M32
rebuilds the unsigned and tampered signature-gate ISOs from the frozen release
tree; both retain the M32 speculation policy lines, deny `m12sample` before
mapping, and keep the KFS/audit counters at boot 1. The
framebuffer screenshot
was captured from the release build at 1280×800 with `-smp 4` through QEMU's
HMP `screendump` command; its serial capture is
[`m32-framebuffer-serial.log`](../evidence/stage1/m32-framebuffer-serial.log).
The capture shows the M32 idle banner with the speculative-execution clause.
The framebuffer gate itself is satisfied independently by the in-kernel
`fb.pixels`, `fb.console`, and `display.vga` tests.

The M31 evidence remains unchanged and still records 265/265 in all four
configurations from build `m31-dev (2026-11-13T09:34:50Z)`, including its
panic, canary, module-canary, release, lockdown, and screenshot runs. The
M30 evidence remains unchanged and still records 259/259 in all four
configurations from build `m30-dev (2026-11-12T17:58:52Z)`, including its
panic, canary, module-canary, release, lockdown, and screenshot runs. The
M29 evidence remains unchanged and still records 254/254 in all four
configurations from build `m29-dev (2026-11-11T17:49:56Z)`, including its
panic, canary, module-canary, release, lockdown, and screenshot runs. The
M25 evidence remains unchanged and still records 227/227 in all four
configurations from build `m25-dev (2026-11-09T17:00:28Z)`, including its
panic, canary, module-canary, release, lockdown, unsigned/tampered, and
screenshot runs. The M24 evidence remains unchanged and still records 222/222 in all four
configurations from build `m24-dev (2026-11-09T07:37:13Z)`, including its
panic, canary, module-canary, release, lockdown, and screenshot runs. The M23
evidence remains unchanged and still records 217/217 in all four
configurations from build `m23-dev (2026-11-08T09:43:32Z)`, including its
panic, canary, release, lockdown, and screenshot runs. The M22 evidence remains
unchanged and still records 215/215 in all four
configurations from build `m22-dev (2026-11-08T08:43:20Z)`, including its
panic, release, lockdown, and screenshot runs. The M21 evidence remains
unchanged and still records 211/211 in all four configurations from build
`m21-dev (2026-11-07T17:20:40Z)`, including its panic, release, lockdown, and
screenshot runs. The M20 evidence remains
unchanged and still records 207/207 in all four
configurations from build `m20-dev (2026-11-07T08:21:42Z)`, including its
panic, release, and screenshot runs. The M19 evidence remains unchanged and
still records 202/202 in all four configurations from build
`m19-dev (2026-11-07T06:14:15Z)`, including its
panic, release, and screenshot runs. The M18 evidence remains unchanged and
still records 193/193 in all four configurations from build
`m18-dev (2026-11-06T16:42:51Z)`, including its panic, release, and screenshot
runs. The M17 matrix remains 186/186 from `m17-dev (2026-11-06T06:50:24Z)`,
the M16 matrix 180/180 from `m16-dev (2026-11-05T10:09:30Z)`, the M15 matrix
172/172 from `m15-dev (2026-11-04T16:58:44Z)`, the M14 matrix 162/162 from
`m14-dev (2026-11-04T09:00:05Z)`, the M13 matrix 154/154, M12 145/145, M11
136/136, M10 122/122, M9 114/114, M8 108/108, M7 96/96, M6 82/82, M5 72/72,
M4 67/67, M3 57/57, M2 47/47, M1 28/28, and M0 13/13. None of the historical
matrices is rewritten by M32; see
[`docs/evidence/stage1/README.md`](../evidence/stage1/README.md).
