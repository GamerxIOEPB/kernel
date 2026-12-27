# fuzzsys design notes

## Goal

Find kernel bugs that the 403 in-kernel self-tests and the M53 coverage-guided
fuzzer do not reach: wrong validation in the 85-entry syscall table,
pointer/length mistakes in `copy_from_user`/`copy_to_user`, missing bounds on
ids and flags, lifetime bugs in the VFS/socket/IPC/container and thread-group
objects, and anything that reaches `kpanic` from a syscall.

This host tool is deliberately black-box: it does not read kernel coverage and
drives deterministic syscall sequences from its own ring-3 init. M53 provides a
separate in-kernel coverage-guided flow (`FUZZ=1`, `/bin/fuzz`,
`tools/fuzz-run.py`) that consumes M52 edge feedback. The two workflows are
complementary: use the M53 kernel fuzzer for coverage-guided corpus mutation
inside the image, and this harness for longer host-driven black-box campaigns
with automatic bisection and reproducible findings.

## Build integration

The harness lives in the kernel repository at `tools/fuzzer`. `campaign.py`
resolves the newest release build under `build/` (a self-test build is skipped
because it never launches the fuzzer as init), or uses `KERNEL_BUILD_DIR` when
set. It compiles the guest against that build's kernel headers and links with
`start.o` and `entry.o` from that build's `user/` directory, then assembles
each window's ISO from the same build's `iso_root`. If no release build exists, it builds
`build/release` with `SELFTEST=0`. The top-level `make fuzz` target is a thin
wrapper around this; `make fuzz-build` builds a fresh release kernel in
`build/fuzz` (or `FUZZ_BUILD_DIR`) and the guest. If the selected build is
older than the kernel sources, the harness warns rather than silently fuzzing a
stale kernel. Kernel and fuzzer artifacts stay in their own build trees.

## Constraints the kernel imposes

| Constraint | Consequence |
| --- | --- |
| No `exec`, no userland loader | The fuzzer must be the module the kernel launches as init. |
| Init exit status != 0 panics the kernel | Harness failures must exit 0 and report an `ABORT` line instead. |
| Init gets a 30 s wall-clock budget | Each boot runs a bounded number of operations. |
| `waitpid(-1, ...)` blocks until a child completes | Never generate `pid == -1`. |
| A CPL3 exception kills the process but not the machine | Run operations in a forked child; PID 1 survives to report. |
| Ring-3 output goes to the serial console | Fuzzed writes to fds 0-2 must stay printable and short. |
| A kernel panic kills the machine | Only bytes already on serial are evidence. |

## Execution model

```
PID 1 supervisor                       forked runner (per batch)
  memfd_create + MAP_SHARED page  --->  publishes op index, args, progress
  mmap arena at 0x30000000         --->  inherited, same addresses
  loop over batches:
    generate nothing (child does)       generates op[i] = f(seed, i)
    fork() ------------------------->   runs 256 syscalls
    waitpid()                           exits 0
    read shared page
    if progress < count: report
  print SUMMARY, exit 0
```

The supervisor only ever calls `memfd_create`, `mmap`, `fork`, `waitpid` and
`write`, so a bug in a fuzzed syscall can only kill a runner. A runner that dies
is reported with the exact op and its six arguments, read from shared memory
after the fact.

`fork` inside a batch is handled specially: the new child exits immediately and
the runner reaps it, so fork is exercised without leaking process-pool slots.
`exit` is exercised in a grandchild for the same reason: it must not truncate
the batch. `clone` returns 0 in the new thread on its *supplied* stack, so none
of the caller's stack locals are valid there. The runner therefore performs the
clone syscall in inline assembly, tests the result in a register, and makes the
child issue `exit` before it can read any stack slot; only the parent returns
to the C loop. A successful `execve` would replace the runner, so generated
paths never name a runnable image.

## Determinism

Every field of operation *i* is derived from `splitmix64(seed + i * φ)` with a
fixed number of draws, so:

* the same `(seed, index)` always means the same syscall and arguments;
* any window can be generated without replaying the preceding operations;
* the host can bisect by re-booting `[start, start+count/2)` and the other half.

The kernel's *behaviour* is not fully deterministic: CPU quotas, timer
preemption and scheduler decisions are wall-clock dependent, so a batch can end
early in one boot and not the next. Findings are therefore confirmed by a second
boot of the minimized window before they are filed, and the `deterministic`
field in `meta.json` records the outcome.

## Argument shaping

Uniform random 64-bit arguments reach the validation code but rarely the
implementation. `guest/fuzzops.c` therefore shapes arguments per syscall from a
fixed vocabulary:

* pointers: arena, arena + 64, last byte of the arena (partial copy), read-only
  text, the M24 stack-guard page at `0x600000`, NULL, an unmapped canonical
  address, an unmapped address above the mmap limit, a non-canonical address;
* strings: 24 dictionary entries including `.`, `..`, `/mnt/../..`, a 254-byte
  name, a 48-byte name, an unterminated string two bytes from the arena edge;
* lengths: 0, 1, page-1, page, page+1, 64 KiB, `2^63-1`;
* fds: -1, 0-8, 1023, `0x7fffffff`;
* flags: real UAPI constants plus all-ones;
* one operation in sixteen uses an out-of-range syscall number (0-255), which
  is the only way to test the dispatcher's bounds check.

Destructive syscalls (`munmap`, `mprotect`) target a dedicated 256 KiB sandbox
with disjoint sub-ranges, so one operation cannot invalidate the target of a
later one.

## Non-blocking policy

Blocking in a batch looks like a hang: the kernel's 30 s init timeout fires and
panics. The generator avoids accidental blocking:

* `recv`, `recvfrom`, `msgsnd`, and `msgrcv` always get their non-blocking flag;
* `waitpid` never gets `-1`;
* `connect` targets loopback addresses with small ports (immediate refusal);
* `write` to the console is capped so serial output cannot dominate;
* `futex` waits always carry a finite timeout and never zero (infinite);
* `kill` never targets PID 1, and `SIGKILL`/`SIGSTOP` are only aimed at
  invalid pids;
* the supervisor installs an empty catch-all handler, and self-delivery is
  limited to `SIGCHLD`/`SIGCONT` (whose defaults are ignore/continue) so a
  fuzzed `sigaction` that installs `SIG_DFL` cannot end the batch.

A genuine hang is still possible (`accept` on a fuzzed listening socket, `read`
on a socket with no data). It is reported as a panic whose detail is
`ring-3 init process did not exit`, and bisects like any other finding.

## Host-side triage

```
run window  ->  panic?
                 | no  -> next window
                 | yes -> bisect to [start, count=1]
                          confirm twice (determinism)
                          describe operation by running it alone
                          file findings/<sig>/{meta.json,log.txt,repro.sh}
```

Panic detection is textual (`*** KERNEL PANIC ***`) because the release kernel
halts rather than exiting with the self-test status. A panic kills the guest, so
the window that panicked is the one the host asked for; the `[FB]` batch lines
are informational only.

Signature = SHA-256 of the panic detail line plus its first trace lines, which
groups two crashes with the same cause across seeds.

## Known limits

* No coverage feedback; mutations are seed-and-index driven, not corpus driven.
  Coverage-guided corpus mutation is the separate M53 in-kernel flow, not this
  harness.
* `seccomp` and `lockdown_set` are off by default: their effects are monotonic
  and would end the campaign (aggressive mode includes them with the syscalls
  the runner needs pinned open).
* Multi-process interaction (two runners racing on shared kernel objects) is not
  modelled yet: batches are sequential.
* The 30 s init budget means a boot cannot run more than ~10^4 operations
  comfortably; campaigns are chunked across boots.
* A kernel that panics because of accumulated state (a leak) bisects down to the
  smallest *prefix* that reproduces, not to a single operation.

## Two harness bugs worth remembering

Both were found by the fuzzer's own integrity checks, not by reading the code.
They are the reason `fuzz_shared` carries a magic value and the runner compares
it around every syscall.

**An inherited fd pointed at the harness's own state.** The shared status page is
a memfd mapped `MAP_SHARED`, and the memfd handle stayed open, so it became fd 3
in every process. A generated `write(fd=3, arena, 1024)` therefore copied arena
strings straight into the campaign's control page: the magic became `"//"`, the
per-syscall counters became ASCII, and batches appeared to be slow. Closing the
handle after `mmap` fixes it; the mapping keeps the page alive.

**"Unmapped" addresses were not always unmapped.** The poison vocabulary
included `0x100000000` (4 GiB), which sits inside the kernel's user mmap window
`[VM_MMAP_BASE 0x1000000000, VM_MMAP_LIMIT 0x7000000000)`. The first mapping
the harness makes lands exactly at `VM_MMAP_BASE`, so a poisoned copy could hit
another mapping. Poison addresses are now confined to the region above
`VM_MMAP_LIMIT` and below `USER_ADDRESS_LIMIT`, and the arena/sandbox ask for
fixed addresses inside the mmap window instead of below it.

## Cost accounting

The runner records `rdtsc` around every syscall and publishes
`calls[nr]`/`cycles[nr]` in the shared page; the summary prints the five most
expensive syscall numbers. Two entries dominate a campaign on this kernel:

* `audit_sync` (~0.5 s per call: it journals and syncs the audit log to KFS),
* `fork` (~12 ms per call: new address space and thread).

The numbers are also how the harness caught a blocking read: `read(0, ...)`
against the console returned after ~0.4 s, so console fds are excluded from the
generated `read` set. A TSC delta is discarded when it is negative, because the
TSC is per-vCPU and a migrated process can see it move backwards.
