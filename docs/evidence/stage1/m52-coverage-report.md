# M52 branch and line coverage

> Coverage reflects the paths executed by the self-test suite in the
> recorded COVERAGE=1 build. It is not exhaustive path coverage, MC/DC,
> proof of test adequacy, or a timing-neutral measurement.

## Summary

| Metric | Covered | Total | Percent |
| --- | ---: | ---: | ---: |
| Lines | 18126 | 23622 | 76.73% |
| Branch outcomes | 7601 | 31331 | 24.26% |
| Instrumented blocks | 22833 | 37534 | 60.83% |

- Build id: `m52-dev`
- Runtime PIE base: `0xffffffffee653000`
- Dump records: 22833 PCs, 36734 edges; loss 434 PCs / 3127 edges
- Dump checksum: `0x97aa9b82a67325ab`
- Instrumented ranges: 1

## Per-subsystem coverage

| Subsystem | Lines | Line % | Branch outcomes | Branch % |
| --- | ---: | ---: | ---: | ---: |
| arch | 525/806 | 65.14% | 121/767 | 15.78% |
| core | 4400/5651 | 77.86% | 2082/7615 | 27.34% |
| crypto | 64/67 | 95.52% | 38/73 | 52.05% |
| debug | 48/97 | 49.48% | 14/71 | 19.72% |
| drivers | 497/689 | 72.13% | 161/612 | 26.31% |
| fs | 830/1190 | 69.75% | 377/1530 | 24.64% |
| lib | 128/162 | 79.01% | 103/310 | 33.23% |
| mm | 742/971 | 76.42% | 394/1042 | 37.81% |
| namespaces | 428/478 | 89.54% | 181/473 | 38.27% |
| net | 998/1246 | 80.10% | 596/1472 | 40.49% |
| sched | 302/354 | 85.31% | 138/346 | 39.88% |
| security | 1138/1930 | 58.96% | 565/2435 | 23.20% |
| tests | 8026/9981 | 80.41% | 2831/14585 | 19.41% |

## Instrumented ranges

| Id | Name | Start | End | PCs | Edges | Hits |
| ---: | --- | --- | --- | ---: | ---: | ---: |
| 0 | kernel | 0xffffffffee653000 | 0xfffffffff142b010 | 36630 | 58842 | 40165127549 |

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
