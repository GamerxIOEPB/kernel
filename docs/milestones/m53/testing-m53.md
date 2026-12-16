## M53 test cases

M53 adds tests 390–396. Tests 1–389 keep their behavior in ordinary self-test
and coverage builds; the retained live-ABI bound checks remain at the 85-call
table and release builds still omit the test suite. The seven M53 tests run in
the ordinary self-test cell with the fuzz view inactive and in the separate
`FUZZ=1` build with the collector and view active. M53 keeps the ABI at 85 and
adds no syscall, no Limine module
(16), no module path, and no kernel-linked user bytes. The driver and corpus
are initramfs-only.

| # | Test | Coverage |
| --- | --- | --- |
| 390 | `fuzz.corpus_replay` | Builds a two-entry corpus, parses the 56-byte header and entry table, requires deterministic entry views, and compares two independent edge-set checksums and two identical seeded mutations byte-for-byte. Corrupt magic, trailing data, a zero entry count, and a resealed checksum change must all be rejected. |
| 391 | `fuzz.coverage_feedback` | Adds a fixed input's edges to a 4,096-bit edge set, requires the first pass to retain new edges and the duplicate pass to add none, and checks the exact edge count. In `FUZZ=1` builds it snapshots the live view before and after publishing a synthetic edge and requires generation, unique-edge, and retain transitions; ordinary builds require an inactive view and failed snapshots. |
| 392 | `fuzz.syscall_bounds` | Invokes syscall numbers 0, 86, and `UINT64_MAX`, invalid pointer arguments for `open`, `write`, and `mmap`, and invalid socket arguments. It checks the syscall call/unknown counters and `user_range_valid()` for mapped and unmapped ranges. In `FUZZ=1` builds it loads `/bin/fuzz` into a probe process, maps the read-only view, starts it, waits, and requires exit status 0. |
| 393 | `fuzz.parser_seed` | Replays the loaded ELF module and initramfs cpio module through the parser probe; a corrupted ELF magic and a zeroed cpio header must be rejected. It builds a valid KFS superblock and rejects a checksum change, builds a valid IPv4 loopback frame and rejects a bad IP checksum, accepts `/etc/motd`, rejects a missing path, and rejects an unsupported boundary probe. |
| 394 | `fuzz.timeout` | Rejects a zero-millisecond arm, arms a 2 ms watchdog, spins until the TSC deadline expires, and requires the armed/expired state transitions and at least one check. A 60-second watchdog must not expire immediately, and a timeout triage record must format with `kind=timeout`. |
| 395 | `fuzz.crash_triage` | Builds a synthetic input containing `CRSH` with a trailing `0x5a`, minimizes it twice, and requires identical minimized bytes, a minimized size between 5 and the original, the trailing marker, an unchanged checksum between the two runs, and a formatted `[FUZZ] TRIAGE kind=fault ... data=` line. Inputs without the trigger and `NULL` input must be rejected. |
| 396 | `syscall.m53_table` | Pins `UAPI_SYSCALL_MAX == UAPI_SYSCALL_M53_MAX == 85`, `UAPI_SYSCALL_M53_MAX == UAPI_SYSCALL_M52_MAX`, the live call count, validity of 85, invalidity of 0 and 86, `UAPI_FUZZ_ABI == 85`, the `fuzz=1` boot protocol, and the view-active contract for `CONFIG_FUZZ`. The harness separately enforces 16 Limine module paths. |

The fuzz cell is independent of the ordinary and coverage cells:

```bash
make -j8 FUZZ=1 BUILD_DIR=build/m53-final-fuzz iso
BUILD_DIR=build/m53-final-fuzz TIMEOUT=600 \
    tools/test-qemu.sh bios kvm fuzz
```

The recorded dedicated fuzz cell is BIOS/KVM; no BIOS/TCG or UEFI fuzz cell is
claimed.

A successful fuzz boot reports all seven M53 PASS lines, `[TEST] summary: 396
passed, 0 failed`, `[FUZZ] PARSER SUMMARY entries=19 mismatches=0`, `[FUZZ]
DRIVER exit status=0`, and `[FUZZ] BOOT exit status=0 parser_mismatches=0
abi=85 view=1`. The parser summary is printed before the driver starts; the
boot line is printed after the driver exits and the final coverage dump.

The host runner is exercised separately:

```bash
python3 tools/make-fuzz-corpus.py --check --output build/fuzz/fuzz-corpus.bin
tools/fuzz-run.py check --corpus build/fuzz/fuzz-corpus.bin --strict-seed
tools/fuzz-run.py replay --corpus build/fuzz/fuzz-corpus.bin --timeout 420
tools/fuzz-run.py campaign --budget 900 --boots 2 --boot-timeout 420
tools/fuzz-run.py hang-probe --timeout 240 --restart-timeout 420
```

`replay` requires a clean driver and boot line. `campaign` rebuilds the ISO
with the retained corpus each boot, merges `KEEP` records, records each seed
and corpus checksum, and stops at the wall-clock budget. `hang-probe` boots a
corpus whose `HANG` entry spins after printing `[FUZZ] HANG begin`, requires
the host timeout and triage record, then requires a clean re-boot from the
saved seed corpus. Timeout is a classified campaign outcome, not a harness
pass: `campaign` exits nonzero when it records a crash, and `hang-probe`
exits zero only when both the timeout and the restart are observed.
