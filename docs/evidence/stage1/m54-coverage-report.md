# Branch and line coverage

> Coverage reflects the paths executed by the self-test suite in the
> recorded COVERAGE=1 build. It is not exhaustive path coverage, MC/DC,
> proof of test adequacy, or a timing-neutral measurement.

## Summary

| Metric | Covered | Total | Percent |
| --- | ---: | ---: | ---: |
| Lines | 18728 | 24368 | 76.85% |
| Branch outcomes | 7761 | 32250 | 24.07% |
| Instrumented blocks | 23516 | 38646 | 60.85% |

- Build id: `m54-dev`
- Runtime PIE base: `0xffffffffcf6e1000`
- Dump records: 23516 PCs, 37681 edges; loss 441 PCs / 3544 edges
- Dump checksum: `0x609e689c8025ccb4`
- Instrumented ranges: 1

- Baseline: `docs/coverage-baseline.json`
- Regression gate: PASS

## Per-subsystem coverage

| Subsystem | Lines | Line % | Branch outcomes | Branch % |
| --- | ---: | ---: | ---: | ---: |
| arch | 522/813 | 64.21% | 120/777 | 15.44% |
| core | 4571/5883 | 77.70% | 2170/7855 | 27.63% |
| crypto | 64/67 | 95.52% | 37/73 | 50.68% |
| debug | 48/97 | 49.48% | 12/71 | 16.90% |
| drivers | 498/689 | 72.28% | 159/612 | 25.98% |
| fs | 835/1194 | 69.93% | 380/1532 | 24.80% |
| lib | 128/162 | 79.01% | 104/310 | 33.55% |
| mm | 742/971 | 76.42% | 394/1042 | 37.81% |
| namespaces | 428/478 | 89.54% | 181/473 | 38.27% |
| net | 1002/1246 | 80.42% | 599/1472 | 40.69% |
| sched | 301/354 | 85.03% | 138/346 | 39.88% |
| security | 1143/1930 | 59.22% | 556/2435 | 22.83% |
| tests | 8446/10484 | 80.56% | 2911/15252 | 19.09% |

## Instrumented ranges

| Id | Name | Start | End | PCs | Edges | Hits |
| ---: | --- | --- | --- | ---: | ---: | ---: |
| 0 | kernel | 0xffffffffcf6e1000 | 0xffffffffd250c010 | 37351 | 59900 | 41546858538 |

## Method

- Every C translation unit in the COVERAGE=1 build carries
  `-fsanitize-coverage=trace-pc`; the collector stores normalized
  `(range, offset)` keys and consecutive `(previous, current)` edges.
- The universe of instrumented blocks is recovered from the final ELF
  by locating each call to `__sanitizer_cov_trace_pc` and taking the
  following instruction as the block entry.
- Line coverage counts source lines that contain at least one
  instrumented block. Branch coverage counts each direct conditional
  jump successor whose entry is an instrumented block and whose edge
  appears in the dump. Indirect jumps and call/return edges are
  excluded from the branch denominator and are reported only as
  observed edges.
- `addr2line` and `objdump` from the recorded toolchain map addresses
  and control flow. The recorded tolerance is a regression gate, not
  a target.

## Non-claims

This report does not claim exhaustive path coverage, MC/DC, proof of
test adequacy, or timing-neutral instrumentation. Code that never
executed during the self-test run is not covered, and bounded collector
tables can evict records; both loss counters are printed above.
