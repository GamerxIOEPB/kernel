## What M53 actually does

- Adds a `FUZZ=1` build kind under `build/fuzz`. It forces `SELFTEST=1` and
  `COVERAGE=1`, links the M52 trace-pc collector, and adds the initramfs-only
  `/bin/fuzz` driver plus `/etc/fuzz/corpus`. The stable ABI stays at 85 and
  the image adds no syscall and no Limine module.
- Allocates one fixed 4 KiB coverage view at `0x700000`. The page contains the
  view magic/version/ABI, a generation counter, the M52 unique-edge estimate,
  a 16,384-bit hit bitmap, and a 64-record ring of first-seen edges. Only the
  fuzz driver process receives a read-only user mapping; it is
  instrumentation, not a stable syscall interface.
- Defines a versioned 56-byte corpus header and 8-byte entry headers with
  bounds of 256 KiB, 256 entries, 512 bytes per input, 16 syscall operations,
  100,000 mutation inputs, and 32 mutation rounds. The deterministic seed
  corpus has 19 entries covering
  valid/invalid syscall tables, VFS paths, Ethernet/IPv4 and sockaddr inputs,
  ELF headers, cpio archives, KFS superblocks, and boundary values; a
  separate two-entry hang corpus provides the watchdog probe.
- Adds `user/fuzz.c`, which parses the corpus, replays parser seeds through
  the same kernel validators, executes syscall/path/sockaddr/ELF/boundary
  inputs, mutates deterministically from the recorded seed, and emits
  `[FUZZ] KEEP` records over serial when an input increases the view
  generation. Mutations are bounded to mapped scratch buffers; `MAP_FIXED` is
  cleared so a mutation cannot replace the driver's own image.
- Adds the kernel-side corpus parser, parser probes, deterministic mutation,
  edge-set checksum, TSC watchdog, crash classification, and byte-deletion
  triage minimizer. A FUZZ image diverts to `/bin/fuzz` after all 396 kernel
  tests pass; the driver has a 300-second kernel wait and the host runner also
  enforces a wall-clock budget.
- Adds `tools/fuzz-run.py` with `campaign`, `replay`, `hang-probe`, `check`,
  and `report` commands. Each boot re-packages the current retained corpus
  into the initramfs, parses `[FUZZ] KEEP` lines, persists new entries,
  restarts after crashes, records timeout triage, and writes
  `campaign.json`. `tools/make-fuzz-corpus.py` is the deterministic corpus
  generator and validator.
- Adds tests 390–396 for deterministic corpus replay, coverage feedback,
  syscall bounds, parser seeds, watchdog timeout, crash triage, and the
  unchanged 85-call ABI. The recorded BIOS/KVM fuzz cell runs all 396 tests and
  then the driver and parser replay; the host campaign runs separately from the
  saved corpus. No BIOS/TCG or UEFI fuzz cell is claimed.

The campaign is evidence for the recorded corpus, seed, budget, and build.
It is not a proof of security or exhaustive input-space coverage.
