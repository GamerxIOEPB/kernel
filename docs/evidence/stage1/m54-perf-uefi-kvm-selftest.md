# M54 performance budget report

- Cell: `uefi-kvm` (firmware `uefi`, accelerator `kvm`)
- TSC source: `limine` at 2715446500 Hz
- Baseline: `docs/perf-baseline.json`
- Tolerance: 0.250
- Phase mode: `selftest`
- Result: **PASS**

## Boot and self-test phases

| Probe | Samples | Median ns | Limit ns | p95 ns | Limit ns | Result |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| `selftest` | 1 | 147106638642 | 183883298303 | 147106638642 | 183883298303 | pass |

## Microbenchmarks

| Probe | Samples | Median ns | Limit ns | p95 ns | Limit ns | Result |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| `getpid` | 32 | 18689 | 23362 | 55394 | 69243 | pass |
| `fork` | 8 | 32804140 | 41005175 | 43880918 | 54851148 | pass |
| `futex` | 16 | 10000946 | 12501183 | 10199562 | 12749453 | pass |
| `vfs` | 16 | 131213 | 164017 | 174583 | 218229 | pass |
| `tmpfs` | 16 | 272682 | 340853 | 381345 | 476682 | pass |
| `tcp` | 8 | 17312 | 21640 | 21313 | 26642 | pass |
| `block` | 8 | 33484 | 41855 | 94574 | 118218 | pass |

## Method and non-claims

- Each probe reports min/median/p95/max in nanoseconds converted from the
  calibrated TSC; samples are bounded by the kernel probe and checked by
  this tool.
- Effective limits are `ceil(reference * (1 + tolerance))` per cell.
  Boot-to-idle and self-test phase budgets are kept separate from
  microbenchmarks, and missing baselines or cells fail closed.
- These budgets are regression alarms for the recorded tree and host
  cell, not a universal performance guarantee or hardware benchmark.
