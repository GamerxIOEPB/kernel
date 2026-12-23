# M54 performance budget report

- Cell: `uefi-tcg` (firmware `uefi`, accelerator `tcg`)
- TSC source: `limine` at 2727948300 Hz
- Baseline: `docs/perf-baseline.json`
- Tolerance: 0.500
- Phase mode: `boot`
- Result: **PASS**

## Boot and self-test phases

| Probe | Samples | Median ns | Limit ns | p95 ns | Limit ns | Result |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| `boot_to_idle` | 1 | 19326076949 | 28989115424 | 19326076949 | 28989115424 | pass |

## Microbenchmarks

| Probe | Samples | Median ns | Limit ns | p95 ns | Limit ns | Result |
| --- | ---: | ---: | ---: | ---: | ---: | --- |

## Method and non-claims

- Each probe reports min/median/p95/max in nanoseconds converted from the
  calibrated TSC; samples are bounded by the kernel probe and checked by
  this tool.
- Effective limits are `ceil(reference * (1 + tolerance))` per cell.
  Boot-to-idle and self-test phase budgets are kept separate from
  microbenchmarks, and missing baselines or cells fail closed.
- These budgets are regression alarms for the recorded tree and host
  cell, not a universal performance guarantee or hardware benchmark.
