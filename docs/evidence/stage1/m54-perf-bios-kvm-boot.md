# M54 performance budget report

- Cell: `bios-kvm` (firmware `bios`, accelerator `kvm`)
- TSC source: `limine` at 2712016465 Hz
- Baseline: `docs/perf-baseline.json`
- Tolerance: 0.250
- Phase mode: `boot`
- Result: **PASS**

## Boot and self-test phases

| Probe | Samples | Median ns | Limit ns | p95 ns | Limit ns | Result |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| `boot_to_idle` | 1 | 4119602441 | 5149503052 | 4119602441 | 5149503052 | pass |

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
