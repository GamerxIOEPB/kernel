## M52 test cases

M52 adds tests 384–389. Tests 1–383 keep their behavior and the ordinary build
keeps its assertions, with only the robustness allowances documented below;
the retained live-ABI bound checks remain at the 85-call table. The six M52
tests run in the ordinary self-test cells with the
collector inactive, and in the separate `COVERAGE=1` build with trace-pc
instrumentation active. M52 keeps the ABI at 85 and adds no syscall, no Limine
module (16), no module path, no kernel-linked user bytes, and no persistent
on-disk profile. The new interfaces are kernel-side: `coverage_init()`,
`coverage_report()`, `coverage_dump()`, the collector statistics and
normalization helpers, and the module text-range registration hooks called by
the module loader.

| # | Test | Coverage |
| --- | --- | --- |
| 384 | `coverage.collect` | Requires instrumentation to be active in the coverage build, runs a deterministic hot target twice, and checks that per-CPU PC, edge, and global unique-edge counters grow. The recursion probe enters the callback guard, calls `__sanitizer_cov_trace_pc` once, and requires exactly one suppressed recursive call. Statistics must be internally consistent: hits, PCs, and edges are nonzero, unique edges do not exceed recorded edges, the runtime base is the live `__kernel_start`, and at least one range is registered. In a normal build the test instead requires an inactive collector and zero counts. |
| 385 | `coverage.edge_unique` | Records a synthetic edge repeatedly and proves that the per-CPU four-way record coalesces hits rather than growing the table. Distinct predecessor offsets remain distinct records with independent hit counts, and the global unique-edge counter advances only when a new edge is inserted. The test tolerates concurrent edge discovery from other CPUs by checking the new-edge transition and monotonicity, not an exact global total. |
| 386 | `coverage.dump` | Emits a complete serial block and validates the magic, dump version, build id, live runtime base, range count, bounded PC and edge lengths, nonzero chunk count, and checksum. The dump loss counters must be at least the collector's eviction counters at that point. The harness separately verifies the `[COVERAGE] BEGIN`/`END` markers and the report tool revalidates the checksum, sorted order, contiguous chunk sequence, counts, and duplicates. |
| 387 | `coverage.module` | Loads `/boot/m12sample.elf`, requires exactly one new module range, and checks that its start/end match the loader's text range and that the range has nonzero PCs, edges, and hits. Calls the instrumented `kmod_add` export and requires the range hit count to increase; unload must remove the range and its statistics. |
| 388 | `coverage.normalize` | Normalizes the same text offset against the live base and a synthetic base four MiB higher, requires identical keys, and rebases each key back to its own runtime address. This is the report invariant that lets a KASLR-relocated coverage run symbolize against the link-time ELF. |
| 389 | `syscall.m52_table` | Pins `UAPI_SYSCALL_MAX == UAPI_SYSCALL_M52_MAX == 85`, the M51/M50/M49/M48/M47/M46/M45/M44/M41/M24 bounds, `set_tid_address == 85`, the live call count, validity of 85 and invalidity of 86, and the handler/name lookup. M52 adds no syscall; the harness separately enforces 16 Limine module paths. |

The M52 coverage cell is independent of the four ordinary cells and the
Secure Boot cell:

```bash
make -j8 COVERAGE=1 BUILD_DIR=build/m52-final-coverage SELFTEST=1 iso
BUILD_DIR=build/m52-final-coverage TIMEOUT=5400 \
    tools/test-qemu.sh bios kvm coverage
```

Trace-pc instrumentation stretches the executed path, so the coverage build
has a small set of documented allowances; the ordinary self-test build keeps
the original values. The M3 timer-interrupt upper bound widens from 2x to 8x
while its tick-count, dispatch, EOI, monotonicity, and lower-bound assertions
stay unchanged. The M14 weighted window grows from 700 ms to 2,100 ms so the
same weight-ratio assertions accumulate enough scheduler slices. The M11 DHCP
test retries its bounded acquisition up to five times at 2 s each to absorb the
slirp service-startup race instead of relying on one 10 s transaction. The
M15 user program reads up to `UAPI_TRACE_MAX_READ` records so the snapshot
spans every per-CPU ring; the retained full-ring overwrite check still asks
for exactly 64 records. If instrumentation has already evicted this process's
start record from the launching CPU's 64-entry ring, the coverage build
accepts the persistent user-category counter as proof that the start event
fired; the ordinary build still requires the retained start record. The M49
futex scenario requires at least 16 successful wakeups in the ordinary build
because its 128-round ping-pong is intentionally racy and a wake can
legitimately find no sleeper (the Secure Boot cell measured 44 of 128). The
coverage build does not impose a wakeup floor: trace-pc widens the
publish/wake race enough that the ping-pong can complete through the
post-publish recheck, while the deterministic timeout child still proves the
blocking path. The 128-round completion, waits, `FUTEX_WAKE` calls, timeout,
mismatch, and active-waiter assertions are otherwise unchanged, and the
coverage log records the measured futex deltas. The dump test snapshots
collector losses before emitting the block so its own instrumented assertions
cannot invalidate the comparison.

```bash
python3 tools/coverage-report.py \
    --log build/m52-final-coverage/logs/bios-kvm-coverage.log \
    --kernel build/m52-final-coverage/kernel.elf \
    --module-dir build/m52-final-coverage/modules \
    --report docs/evidence/stage1/m52-coverage-report.md \
    --json docs/evidence/stage1/m52-coverage.json \
    --update-baseline docs/coverage-baseline.json
python3 tools/coverage-report.py \
    --log build/m52-final-coverage/logs/bios-kvm-coverage.log \
    --kernel build/m52-final-coverage/kernel.elf \
    --module-dir build/m52-final-coverage/modules \
    --baseline docs/coverage-baseline.json --tolerance 0.5
```

The coverage build emits:

```text
[COVERAGE] BEGIN version=1 magic=0x4d3532434f564552 build=m52-dev base=... ranges=...
[COVERAGE] R id=0 name=kernel start=... end=... pcs=... edges=... hits=...
[COVERAGE] P seq=0 ...
[COVERAGE] E seq=... ...
[COVERAGE] END version=1 magic=0x4d3532434f564552 chunks=... checksum=0x...
[INFO] coverage: instrumentation=on version=1 build=m52-dev base=... cpus=... ranges=... hits=... pcs=... edges=... unique_edges=... lost=.../...
```

Coverage reflects only the self-test paths executed in the recorded build. The
collector is lossy by construction, the global unique-edge bitmap is a hashed
estimate, and the baseline gate is a regression check rather than a universal
percentage target.
