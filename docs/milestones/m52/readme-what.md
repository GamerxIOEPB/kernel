## What M52 actually does

- Adds a separate `COVERAGE=1` build mode under `build/coverage`. Every C
  translation unit is compiled with GCC `-fsanitize-coverage=trace-pc` and
  keeps `-g` debug information; the release and ordinary self-test build flags
  and object trees are unchanged. Kernel and module objects share the mode,
  and the module export table resolves the sanitizer callback only in coverage
  builds.
- Adds a recursion-safe `__sanitizer_cov_trace_pc` collector. PCs are
  normalized to `(range, offset)` keys so a KASLR slide does not change a
  report. Each CPU owns bounded four-way PC and edge tables plus a global
  unique-edge bitmap; evictions, table pressure, and suppressed recursive
  calls are counted. Kernel text is range 0 and loaded module text is
  registered and removed with the module.
- Emits a versioned, checksummed serial block with the build id, runtime PIE
  base, instrumented ranges, sorted PC and edge records, bounded chunks, and
  loss counters. A test-only request dumps the block during the suite, and the
  end-of-suite hook dumps the final state before the summary.
- Adds `tools/coverage-report.py`, which verifies the dump checksum, recovers
  the instrumented block universe from every `__sanitizer_cov_trace_pc` call
  in the ELF, symbolizes PCs with `addr2line`, derives direct conditional-jump
  outcomes from `objdump`, and writes a Markdown report plus JSON. The report
  contains per-subsystem and total line and branch coverage and can gate a
  recorded baseline with a percentage-point tolerance.
- Adds tests 384–389 for collection, edge coalescing, dump validation, module
  range registration, runtime-base normalization, and the unchanged 85-call
  ABI. Normal builds still run 389 tests with the collector inactive.

The coverage build is evidence for the paths exercised by the self-test suite
in that build. It is not a production profiler and it does not change the
stable syscall or Limine-module interface.
