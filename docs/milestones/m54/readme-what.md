## What M54 actually does

- Adds calibrated-TSC performance probes in `kernel/perf.c` and
  `include/kernel/perf.h` for boot-to-idle, self-test duration, `getpid`
  round-trip, `fork`+`waitpid`, futex wake, VFS open/stat/read, tmpfs
  write/read, loopback TCP round-trip, and a virtio-blk read. Each probe reports
  sample count, min/median/p95/max nanoseconds, TSC source and frequency, and a
  firmware-accelerator cell identity such as `bios-kvm` or `uefi-tcg`.
- Adds the initramfs-only `/bin/perfprobe` user helper for the `getpid`,
  `fork`, and futex round-trip probes. It writes bounded TSC sample pairs to
  `/perfprobe.out`, which the kernel validates, records, and removes; the VFS,
  tmpfs, TCP, and block probes run in the kernel.
- Emits deterministic `[PERF] {...}` JSON lines with alphabetically ordered
  keys and one aggregate `perf:` line per report. Release boots report
  boot-to-idle timing before idle; self-test builds report self-test duration
  after the suite and keep boot/self-test phase budgets separate from
  microbenchmark budgets.
- Adds `tools/perf-budget.py` and the versioned `docs/perf-baseline.json`.
  Budgets are cell-specific, with documented TCG and KVM tolerances; missing
  baselines, missing cells, malformed reports, or missing probe budgets fail
  closed, while an over-budget measurement exits with status 2. The tool also
  provides synthetic under-budget/over-budget checks, JSON/report output, and
  baseline extraction.
- Adds `docs/ci-contract.json`, the generated `include/kernel/ci_contract.h`,
  and `tools/ci-contract.py` to keep job IDs, per-job workflows, required
  checks, timeout, artifact names, fuzz smoke/full limits, performance
  settings, and local parity in one contract. Adds `.github/workflows/ci.yml`
  with build, documentation, TCG matrix, coverage, evidence-hash, and nightly
  KVM jobs, plus `.github/workflows/nightly-fuzz.yml` for the scheduled/manual
  hosted fuzz smoke campaign. Hosted runners record the `/dev/kvm` limitation;
  KVM, the full fuzz campaign, and performance budgets run when KVM is
  available.
- Adds `tools/ci-local.sh` and `make ci` as the local parity path for the
  required checks, with `nightly-fuzz` and `nightly-kvm` modes, plus
  `tools/check-docs.py` for local links/code fences and
  `tools/check-evidence-hashes.py` for frozen evidence SHA-256 manifests. CI
  uploads logs, coverage, fuzz corpus, and perf JSON artifacts.
- Adds tests 397–403 for `getpid`, `fork`, VFS/tmpfs, futex, deterministic
  report/budget checks, the CI contract, and the unchanged 85-call ABI. The
  ordinary BIOS/UEFI TCG/KVM matrix, release boot cells, coverage cell, and
  fuzz smoke campaign are recorded in `m54-*` evidence with cell-specific
  budgets.

Budgets are regression alarms for the recorded tree and host cell, not a
universal performance guarantee or a benchmark for other systems.
