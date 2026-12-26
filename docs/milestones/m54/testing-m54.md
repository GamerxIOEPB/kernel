## M54 test cases

M54 adds tests 397–403. Tests 1–396 keep their behavior in ordinary self-test
and coverage builds; the retained live-ABI bound checks remain at the 85-call
table and release builds still omit the test suite. The seven M54 tests run in
the ordinary self-test matrix and in the dedicated coverage and fuzz cells.
M54 keeps the ABI at 85 and adds no syscall, no Limine module (16), no module
path, and no kernel-linked user bytes. `/bin/perfprobe` is initramfs-only.

| # | Test | Coverage |
| --- | --- | --- |
| 397 | `perf.getpid` | Loads `/bin/perfprobe` in `perf-getpid` mode, collects 32 TSC sample pairs from `/perfprobe.out`, validates monotonic sample ordering and the sanity bound (5 s; 20 s in coverage builds), requires the file to be unlinked, checks process load/start/exit counters, and verifies the deterministic report line carries the current cell identity. |
| 398 | `perf.fork` | Runs `perf-fork` for 8 fork/exit samples, validates the sample record and stats ordering, requires exact `forks`/`waits`/`reaps` deltas of 8 with no leaked or zombie children, and checks the bounded sample limit (5 s; 20 s in coverage builds where instrumented TCG fork latency is higher). |
| 399 | `perf.vfs` | Runs 16 open/stat/read samples against `/bin/hello` and 16 tmpfs write/read/compare samples against `/m54-perf.tmp`, checks VFS reference and descriptor deltas, requires the temporary file to be removed, and validates both probe records and stats. |
| 400 | `perf.futex` | Runs `perf-futex` for 16 wait/wake rounds in the four-CPU matrix, validates the 16-sample record and stats, requires the wake count to advance by at least twice the sample count with no rejected futex operations or active waiters, and checks the sanity bound (5 s; 20 s in coverage builds). |
| 401 | `perf.report` | Runs the loopback TCP and virtio-blk read probes (8 samples each), verifies all 7 microbenchmarks are available, requires deterministic `[PERF]` JSON lines with the recorded alphabetical key order and `perf:` aggregate, checks cell/TSC source/frequency and budget pass/over-median/over-p95/empty/missing paths, and rejects invalid probe IDs and buffers. |
| 402 | `ci.contract` | Pins schema 1, milestone M54, timeout 3600, 7 jobs, 4 required checks (build, docs, tcg-matrix, coverage), 4 artifacts, fuzz smoke ops=200/seed=1/boots=1, full fuzz budget=900/boots=2, performance tolerance 0.25, job/artifact names, required-check ordering, local script/target/modes (required, nightly-fuzz, nightly-kvm), perf tool/baseline paths, and the hosted `/dev/kvm` skip contract. |
| 403 | `syscall.m54_table` | Pins `UAPI_SYSCALL_MAX == UAPI_SYSCALL_M54_MAX == UAPI_SYSCALL_M53_MAX == 85`, the historical M48–M52 bounds, mount/clone/futex/set_tid_address numbers, live call count and invalid-call rejection, and the fuzz-view contract. It also checks zero VFS reference/inode/dentry/mount/superblock/descriptor/socket leaks and removal of both probe files. |

A successful M54 self-test boot reports all seven M54 PASS lines,
`[TEST] summary: 403 passed, 0 failed`, `[PERF]` JSON lines for each probe,
and the aggregate `perf: schema=1 cell=<firmware>-<accelerator> ...` line.
The release boot reports the M54 banner and the boot-to-idle `[PERF]` record
and aggregate before idling.

The performance budget gate is exercised on recorded cell logs:

```bash
python3 tools/perf-budget.py --self-test
python3 tools/perf-budget.py --log build/m54-final-selftest/logs/bios-kvm.log \
    --baseline docs/perf-baseline.json --report m54-perf.md --json m54-perf.json
```

The CI contract and local parity are checked with:

```bash
python3 tools/ci-contract.py --check
python3 tools/ci-contract.py --self-test
tools/ci-local.sh required
tools/ci-local.sh nightly-fuzz
make ci
```

The recorded matrix is BIOS/UEFI64 with QEMU TCG and KVM for the self-test
cells, with release boot cells and the dedicated coverage and fuzz smoke cells.
Hosted CI runners may skip KVM when `/dev/kvm` is unavailable; KVM cells, the
full fuzz campaign, and the performance budget gate run on the self-hosted or
nightly job when KVM is available. The hosted `fuzz-smoke` job now lives in
`.github/workflows/nightly-fuzz.yml` on the daily `17 3 * * *` cron and
`workflow_dispatch`; required push/PR checks are build, docs, tcg-matrix, and
coverage. When hosted coverage runs under TCG, it gates against
`docs/coverage-baseline-tcg.json` because emulated TCG CPUs lack host-only
arch paths; the BIOS/KVM baseline remains `docs/coverage-baseline.json`. The
TCG baseline was rolled forward from a complete BIOS/TCG coverage rerun
(403/403 tests, 18,498/24,406 lines or 75.79%, and 7,691/32,322 branches or
23.79%, `build_id m54-dev`, tolerance 0.5). Hosted CI run `51984878277` on
`a708312` completed green with all six hosted jobs passing and `nightly-kvm`
skipped; full logs, URLs, artifact list, and hashes are recorded in
`docs/evidence/stage1/m54-ci-*`.
