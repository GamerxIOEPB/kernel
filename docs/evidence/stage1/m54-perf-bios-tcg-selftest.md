# M54 performance budget report

- Cell: `bios-tcg` (firmware `bios`, accelerator `tcg`)
- TSC source: `limine` at 2712008093 Hz
- Baseline: `docs/perf-baseline.json`
- Tolerance: 0.500
- Phase mode: `selftest`
- Result: **PASS**

## Boot and self-test phases

| Probe | Samples | Median ns | Limit ns | p95 ns | Limit ns | Result |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| `selftest` | 1 | 245113984256 | 367670976384 | 245113984256 | 367670976384 | pass |

## Microbenchmarks

| Probe | Samples | Median ns | Limit ns | p95 ns | Limit ns | Result |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| `getpid` | 32 | 93547 | 140321 | 132488 | 198732 | pass |
| `fork` | 8 | 134078969 | 201118454 | 139476758 | 209215137 | pass |
| `futex` | 16 | 20149857 | 30224786 | 46113195 | 69169793 | pass |
| `vfs` | 16 | 228840 | 343260 | 561481 | 842222 | pass |
| `tmpfs` | 16 | 689595 | 1034393 | 1029696 | 1544544 | pass |
| `tcp` | 8 | 175551 | 263327 | 807613 | 1211420 | pass |
| `block` | 8 | 118111 | 177167 | 5937893 | 8906840 | pass |

## Method and non-claims

- Each probe reports min/median/p95/max in nanoseconds converted from the
  calibrated TSC; samples are bounded by the kernel probe and checked by
  this tool.
- Effective limits are `ceil(reference * (1 + tolerance))` per cell.
  Boot-to-idle and self-test phase budgets are kept separate from
  microbenchmarks, and missing baselines or cells fail closed.
- These budgets are regression alarms for the recorded tree and host
  cell, not a universal performance guarantee or hardware benchmark.
