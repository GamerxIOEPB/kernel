## Coverage-guided fuzzing ownership

`kernel/fuzz.c` owns the kernel-side corpus parser, coverage view allocation,
parser probes, deterministic mutation, edge-set checksum, watchdog, and triage
minimizer; `include/kernel/fuzz.h` is its contract. `user/fuzz.c` is the
initramfs-only driver and `uapi/fuzz.h` is the shared view/corpus layout. The
host owns campaign orchestration, corpus persistence, timeouts, and reports in
`tools/fuzz-run.py`; `tools/make-fuzz-corpus.py` owns the deterministic seed
and hang corpora.

The view is one physical page mapped at `UAPI_FUZZ_VIEW_BASE` (`0x700000`) and
mapped read-only only into the driver's address space. It carries a magic,
version, active flag, generation counter, unique-edge estimate, bitmap length,
result ring head/count, ABI, a 2,048-byte bitmap, and 64 `(from, to, sequence)`
records. `fuzz_coverage_note_edge()` is called after the M52 collector inserts
a first-seen global edge; it publishes the record with release stores and
increments the generation. The view is instrumentation: it has no syscall
number, no module path, and no write mapping.

The corpus is a little-endian container with a 56-byte header and 8-byte entry
headers. It is bounded to 256 KiB, 256 entries, 512 bytes per input, 100,000
mutation inputs, and 32 mutation rounds. The header carries a seed, flags,
limits,
total size, and a 32-bit FNV-1a checksum over the container with the checksum
field itself skipped. The kernel and user parser compute the same 64-bit FNV
and compare the low 32 bits. Entry kinds are syscall, path, network, ELF,
cpio, KFS, boundary, and hang; flags distinguish raw Ethernet frames from
sockaddr payloads and mark ELF seeds that are safe to execute.

The driver replays seed entries, then performs `max_inputs` deterministic
mutations from the recorded seed. A mutation is retained only when the view
generation advances; retained records carry a kind, flags, and hex data.
Parser seeds for ELF, cpio, KFS, and raw network frames are replayed in the
kernel through the same validators used by the loader, VFS, KFS, and network
paths. Syscall, path, sockaddr, boundary, and safe ELF entries execute in the
driver. Pointer-marked syscall arguments are replaced with bounded scratch
addresses, so mutations exercise pointer validation without gaining arbitrary
kernel access. The driver clears accept/reject/exec flags on `KEEP`, so the
next boot does not turn a mutated input into a parser replay assertion.

The kernel watchdog arms a TSC deadline and is checked between inputs; a
timed-out driver wait prints a timeout triage record and exits. The host
runner is the outer bound: it re-packages the retained corpus into the
initramfs for each boot, kills QEMU at the campaign or per-boot deadline,
records the hanging input, and starts a clean boot from the saved corpus.
Triage minimization is deterministic greedy byte deletion while the `CRSH`
marker and trailing `0x5a` remain, so a minimized record is reproducible and
bounded by `size^2` probes. None of this state is user-writable or exported
through the syscall table.
