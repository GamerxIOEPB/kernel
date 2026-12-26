# Branch and line coverage

> Coverage reflects the paths executed by the self-test suite in the
> recorded COVERAGE=1 build. It is not exhaustive path coverage, MC/DC,
> proof of test adequacy, or a timing-neutral measurement.

## Summary

| Metric | Covered | Total | Percent |
| --- | ---: | ---: | ---: |
| Lines | 18585 | 24380 | 76.23% |
| Branch outcomes | 8132 | 33469 | 24.30% |
| Instrumented blocks | 23139 | 38439 | 60.20% |

- Build id: `m54-dev`
- Runtime PIE base: `0xffffffff8b57d000`
- Dump records: 23139 PCs, 37190 edges; loss 350 PCs / 3311 edges
- Dump checksum: `0x44a9068a8bcb666f`
- Instrumented ranges: 1

- Baseline: `docs/coverage-baseline-tcg.json`
- Regression gate: PASS

## Per-subsystem coverage

| Subsystem | Lines | Line % | Branch outcomes | Branch % |
| --- | ---: | ---: | ---: | ---: |
| arch | 401/814 | 49.26% | 116/829 | 13.99% |
| core | 4573/5896 | 77.56% | 2267/8151 | 27.81% |
| crypto | 66/69 | 95.65% | 40/75 | 53.33% |
| debug | 50/98 | 51.02% | 16/85 | 18.82% |
| drivers | 501/685 | 73.14% | 179/645 | 27.75% |
| fs | 820/1179 | 69.55% | 381/1576 | 24.18% |
| lib | 130/166 | 78.31% | 113/324 | 34.88% |
| mm | 736/960 | 76.67% | 427/1123 | 38.02% |
| namespaces | 430/475 | 90.53% | 212/516 | 41.09% |
| net | 1008/1237 | 81.49% | 613/1467 | 41.79% |
| sched | 307/356 | 86.24% | 161/410 | 39.27% |
| security | 1120/1932 | 57.97% | 575/2555 | 22.50% |
| tests | 8443/10513 | 80.31% | 3032/15713 | 19.30% |

## Instrumented ranges

| Id | Name | Start | End | PCs | Edges | Hits |
| ---: | --- | --- | --- | ---: | ---: | ---: |
| 0 | kernel | 0xffffffff8b57d000 | 0xffffffff8e39c010 | 36664 | 58873 | 33860626477 |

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
