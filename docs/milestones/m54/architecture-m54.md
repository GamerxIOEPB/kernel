## Performance budgets and CI ownership

`kernel/perf.c` owns the in-kernel probe store, calibrated-TSC conversion,
cell naming, phase hooks, statistics, synthetic budget comparison, and serial
report formatting; `include/kernel/perf.h` is its contract. The TSC frequency
comes from the Limine boot source when available, then the recorded CPU
frequency, then a documented 1 GHz fallback; the chosen source is included in
every report. Cell identity combines the boot firmware name (`bios`, `uefi`,
`sbi`, or `unknown`) with the CPUID hypervisor name (`kvm`, `tcg`, `native`, or
`other`), so budgets are keyed by firmware and accelerator rather than by one
global number.

`user/perfprobe.c` is the initramfs-only round-trip helper. It measures
`getpid`, `fork`+`waitpid`, and futex wake samples in user space, writes a
bounded binary sample record to `/perfprobe.out`, and exits; the kernel test
validates the record, converts TSC deltas to nanoseconds, records the samples,
and unlinks the file. The VFS, tmpfs, loopback TCP, and virtio-blk probes run
directly in the kernel with reference and descriptor leak checks around them.
Boot-to-idle and self-test phase probes are single-sample records reported
separately from the microbenchmarks.

`tools/perf-budget.py` owns report parsing, schema and sample-count validation,
statistics ordering, aggregate consistency, baseline lookup, and budget
enforcement. `docs/perf-baseline.json` is the versioned cell baseline with
separate phase and microbenchmark budgets and documented TCG/KVM tolerances.
The tool fails closed on a missing baseline or cell and exits 2 on a measured
over-budget result; synthetic self-tests cover both directions.

`docs/ci-contract.json` is the authoritative CI contract and
`include/kernel/ci_contract.h` is generated from it by
`tools/ci-contract.py`. The workflows own hosted job orchestration and artifact
upload: `ci.yml` carries the required push/PR checks plus the self-hosted
nightly KVM job, while `nightly-fuzz.yml` runs the scheduled/manual fuzz smoke
campaign. `tools/ci-local.sh` and `make ci` reproduce the required checks
locally and expose `nightly-fuzz`/`nightly-kvm` modes. `tools/check-docs.py`
validates active documentation links and code fences, and
`tools/check-evidence-hashes.py` verifies frozen Stage 1 evidence manifests.
The performance and CI state is host-side evidence and instrumentation; it has
no syscall, write mapping, module path, or stable-ABI role.
