# M54 performance budget report

- Cell: `uefi-tcg` (firmware `uefi`, accelerator `tcg`)
- TSC source: `limine` at 2722158500 Hz
- Baseline: `docs/perf-baseline.json`
- Tolerance: 0.500
- Phase mode: `selftest`
- Result: **PASS**

## Boot and self-test phases

| Probe | Samples | Median ns | Limit ns | p95 ns | Limit ns | Result |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| `selftest` | 1 | 172118619434 | 258177929151 | 172118619434 | 258177929151 | pass |

## Microbenchmarks

| Probe | Samples | Median ns | Limit ns | p95 ns | Limit ns | Result |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| `getpid` | 32 | 171651 | 257477 | 751026 | 1126539 | pass |
| `fork` | 8 | 176503331 | 264754997 | 247719200 | 371578800 | pass |
| `futex` | 16 | 10016003 | 15024005 | 70330719 | 105496079 | pass |
| `vfs` | 16 | 752192 | 1128288 | 1001415 | 1502123 | pass |
| `tmpfs` | 16 | 1565673 | 2348510 | 2078113 | 3117170 | pass |
| `tcp` | 8 | 351977 | 527966 | 697418 | 1046127 | pass |
| `block` | 8 | 67804 | 101706 | 716771 | 1075157 | pass |

## Method and non-claims

- Each probe reports min/median/p95/max in nanoseconds converted from the
  calibrated TSC; samples are bounded by the kernel probe and checked by
  this tool.
- Effective limits are `ceil(reference * (1 + tolerance))` per cell.
  Boot-to-idle and self-test phase budgets are kept separate from
  microbenchmarks, and missing baselines or cells fail closed.
- These budgets are regression alarms for the recorded tree and host
  cell, not a universal performance guarantee or hardware benchmark.
