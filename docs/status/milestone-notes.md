# Milestone notes

Delivered-scope notes for the Stage 13 milestones M50 through M54. Counts
within each milestone section describe the tree at that milestone; the current
counts and behavior are in the [status snapshot](snapshot.md). For the complete
per-milestone evidence and gates, see [verification matrix](verification-matrix.md),
[milestone gates](milestone-gates.md), and the [Stage 13 plan](../plans/stage13.md).
Non-claims and current limits are in [limitations](limitations.md).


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


## What M53 actually does

- Adds a `FUZZ=1` build kind under `build/fuzz`. It forces `SELFTEST=1` and
  `COVERAGE=1`, links the M52 trace-pc collector, and adds the initramfs-only
  `/bin/fuzz` driver plus `/etc/fuzz/corpus`. The stable ABI stays at 85 and
  the image adds no syscall and no Limine module.
- Allocates one fixed 4 KiB coverage view at `0x700000`. The page contains the
  view magic/version/ABI, a generation counter, the M52 unique-edge estimate,
  a 16,384-bit hit bitmap, and a 64-record ring of first-seen edges. Only the
  fuzz driver process receives a read-only user mapping; it is
  instrumentation, not a stable syscall interface.
- Defines a versioned 56-byte corpus header and 8-byte entry headers with
  bounds of 256 KiB, 256 entries, 512 bytes per input, 16 syscall operations,
  100,000 mutation inputs, and 32 mutation rounds. The deterministic seed
  corpus has 19 entries covering
  valid/invalid syscall tables, VFS paths, Ethernet/IPv4 and sockaddr inputs,
  ELF headers, cpio archives, KFS superblocks, and boundary values; a
  separate two-entry hang corpus provides the watchdog probe.
- Adds `user/fuzz.c`, which parses the corpus, replays parser seeds through
  the same kernel validators, executes syscall/path/sockaddr/ELF/boundary
  inputs, mutates deterministically from the recorded seed, and emits
  `[FUZZ] KEEP` records over serial when an input increases the view
  generation. Mutations are bounded to mapped scratch buffers; `MAP_FIXED` is
  cleared so a mutation cannot replace the driver's own image.
- Adds the kernel-side corpus parser, parser probes, deterministic mutation,
  edge-set checksum, TSC watchdog, crash classification, and byte-deletion
  triage minimizer. A FUZZ image diverts to `/bin/fuzz` after all 396 kernel
  tests pass; the driver has a 300-second kernel wait and the host runner also
  enforces a wall-clock budget.
- Adds `tools/fuzz-run.py` with `campaign`, `replay`, `hang-probe`, `check`,
  and `report` commands. Each boot re-packages the current retained corpus
  into the initramfs, parses `[FUZZ] KEEP` lines, persists new entries,
  restarts after crashes, records timeout triage, and writes
  `campaign.json`. `tools/make-fuzz-corpus.py` is the deterministic corpus
  generator and validator.
- Adds tests 390–396 for deterministic corpus replay, coverage feedback,
  syscall bounds, parser seeds, watchdog timeout, crash triage, and the
  unchanged 85-call ABI. The recorded BIOS/KVM fuzz cell runs all 396 tests and
  then the driver and parser replay; the host campaign runs separately from the
  saved corpus. No BIOS/TCG or UEFI fuzz cell is claimed.

The campaign is evidence for the recorded corpus, seed, budget, and build.
It is not a proof of security or exhaustive input-space coverage.


## What M52 actually does

- Adds a separate `COVERAGE=1` build mode under `build/coverage`. Every C
  translation unit is compiled with GCC `-fsanitize-coverage=trace-pc` and
  keeps `-g` debug information; the release and ordinary self-test build flags
  and object trees are unchanged. Kernel and module objects share the mode,
  and the module export table resolves the sanitizer callback only in coverage
  builds.
- Adds a recursion-safe `__sanitizer_cov_trace_pc` collector. PCs are
  normalized to `(range, offset)` keys so a KASLR slide does not change a
  report. Each CPU owns bounded four-way PC and edge tables plus a global
  unique-edge bitmap; evictions, table pressure, and suppressed recursive
  calls are counted. Kernel text is range 0 and loaded module text is
  registered and removed with the module.
- Emits a versioned, checksummed serial block with the build id, runtime PIE
  base, instrumented ranges, sorted PC and edge records, bounded chunks, and
  loss counters. A test-only request dumps the block during the suite, and the
  end-of-suite hook dumps the final state before the summary.
- Adds `tools/coverage-report.py`, which verifies the dump checksum, recovers
  the instrumented block universe from every `__sanitizer_cov_trace_pc` call
  in the ELF, symbolizes PCs with `addr2line`, derives direct conditional-jump
  outcomes from `objdump`, and writes a Markdown report plus JSON. The report
  contains per-subsystem and total line and branch coverage and can gate a
  recorded baseline with a percentage-point tolerance.
- Adds tests 384–389 for collection, edge coalescing, dump validation, module
  range registration, runtime-base normalization, and the unchanged 85-call
  ABI. Normal builds still run 389 tests with the collector inactive.

The coverage build is evidence for the paths exercised by the self-test suite
in that build. It is not a production profiler and it does not change the
stable syscall or Limine-module interface.


## What M51 actually does

- Parses per-bridge ACPI `_PRT` packages and keys routes by bus, slot,
  function, and pin. A bridge package is associated with its bus through
  `_BBN`, the root PCI HID (`PNP0A03`/`PNP0A08`), or bus 0; link names resolve
  through the link device's `_CRS` interrupt descriptor or `_UID`. Route
  resolution walks the parent bridges, tries the bridge table first, then the
  root `_PRT`, then the standard swizzle, and records `bridge`, `root`, or
  `swizzle` as the source. Every route is dumped with bus, slot, function,
  pin, GSI, link, and bridge.
- Adds bounded affinity for routed legacy GSIs and bound MSI/MSI-X vectors.
  A mask must be nonempty, contain only online CPUs, and fit
  `KERNEL_MAX_CPUS`; the full selected set is recorded and the lowest selected
  CPU's APIC ID is programmed into the I/O APIC entry. MSI updates the message
  destination, MSI-X updates every table entry (or the IOMMU IRTE), and
  disabling the vector unbinds it. There is no automatic balancing.
- Uses the existing q35 e1000 behind `pci-bridge` for real INTx delivery and
  the `00:08.0` e1000e for MSI/MSI-X. The live firmware exposes 128 root
  `_PRT` entries and no bridge table, so the per-bridge path is proved by an
  AML fixture with `PBRG` (`_BBN=1`) and `LNK1`/GSI 33; fallback cells prove
  root GSI 21 and swizzle GSI 10 before restoring live routing.


## What M50 actually does

- Extends the VFS mount record with a kind, a read-only view, and a serial, and
  adds `MS_BIND`, `MS_REC`, and `MS_RDONLY` to `mount`. A bind resolves its
  source through the caller's mount namespace and root, references the source
  superblock and dentry tree without copying data, supports directory and file
  targets, and unmounts only the bind. A recursive bind exposes the source
  subtree, including nested source mounts, through one shared-tree view; cycles
  and unbounded recursion are rejected with `-EINVAL`. A read-only bind
  rejects writes, truncate, chmod, create, mkdir, unlink, rmdir, and rename
  with `-EROFS` without changing the source mount.
- Adds an `overlay` filesystem type with one to four `lowerdir` entries, one
  `upperdir`, and one `workdir`, all on tmpfs or KFS. Lookups read the upper
  layer first and then the lowers in configured order; directory reads merge
  layers deterministically. A writable open or truncate copies the file and
  missing parent directories into the upper layer before the operation, and
  the lower layer stays unchanged. Unlink and rmdir create `.wh.` whiteouts;
  `.wh..wh..opq` marks an opaque directory that hides all lower entries.
  Mount validation rejects more than four lowers, a lower that is itself an
  overlay superblock, an upper/work pair that is the same directory or lives on
  different superblocks, and a bind cycle. Overlay mounts use a synthetic
  superblock and consume the existing 32-mount pool; the ABI remains 85 and
  `mount`/`umount` keep numbers 27 and 28.
- Runs seven M50 tests through the initramfs-only `/bin/mounttest`: directory,
  file, and cross-namespace binds; overlay read, copy-up, and whiteout; and
  the ABI/leak check. The directory test also covers read-only bind enforcement,
  recursive bind visibility, bind-only unmount with an open file, and mount
  table exhaustion; the overlay read test covers the layer limit, split
  superblock, self-layer, and bind-cycle rejections.
