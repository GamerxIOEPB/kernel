# M54 performance budget report

- Cell: `bios-kvm` (firmware `bios`, accelerator `kvm`)
- TSC source: `limine` at 2712000629 Hz
- Baseline: `docs/perf-baseline.json`
- Tolerance: 0.250
- Phase mode: `selftest`
- Result: **REGRESSION**

## Boot and self-test phases

| Probe | Samples | Median ns | Limit ns | p95 ns | Limit ns | Result |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| `selftest` | 1 | 91768015009 | 114710018762 | 91768015009 | 114710018762 | pass |

## Microbenchmarks

| Probe | Samples | Median ns | Limit ns | p95 ns | Limit ns | Result |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| `getpid` | 32 | 1702300 | 21279 | 2510600 | 31383 | over_budget |
| `fork` | 8 | 33940829 | 42426037 | 41501795 | 51877244 | pass |
| `futex` | 16 | 54427 | 68034 | 20280001 | 25350002 | pass |
| `vfs` | 16 | 30394 | 37993 | 62065 | 77582 | pass |
| `tmpfs` | 16 | 49512 | 61890 | 68942 | 86178 | pass |
| `tcp` | 8 | 17370 | 21713 | 20039 | 25049 | pass |
| `block` | 8 | 33171 | 41464 | 90361 | 112952 | pass |

## Method and non-claims

- Each probe reports min/median/p95/max in nanoseconds converted from the
  calibrated TSC; samples are bounded by the kernel probe and checked by
  this tool.
- Effective limits are `ceil(reference * (1 + tolerance))` per cell.
  Boot-to-idle and self-test phase budgets are kept separate from
  microbenchmarks, and missing baselines or cells fail closed.
- These budgets are regression alarms for the recorded tree and host
  cell, not a universal performance guarantee or hardware benchmark.
