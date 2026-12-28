# fuzzsys - deterministic syscall fuzzer for the x86-64 kernel

Black-box fuzzer for the 85-syscall ABI of the kernel in this repository
(current M54 tree: ABI 85 with thread groups, futexes, exec, signals, mounts,
and multi-CPU user execution).
It boots the kernel in QEMU with its own fuzzer as ring-3 init, executes
deterministic pseudo-random syscall sequences from a forked runner process,
and turns anything that panics the kernel into a single-operation repro.

Run it from the repository root:

```bash
bash tools/setup-limine.sh    # prepare pinned Limine 12.12.0 in build/limine
make fuzz                       # campaign: 2000 ops, newest release build
make fuzz FUZZ_OPS=20000 FUZZ_SEED=7
make fuzz FUZZ_AGGRESSIVE=1     # also fuzz seccomp and lockdown_set
make fuzz FUZZ_ACCEL=tcg        # force portable TCG (auto uses KVM if usable)
make fuzz-run FUZZ_START=0 FUZZ_COUNT=200
make fuzz-check                 # host-side self-test of the harness
make fuzz-report                # rebuild findings/index.md
```

Or from this directory (`tools/fuzzer`):

```bash
make build                 # guest build against the selected kernel
make fuzz                  # campaign: 2000 ops, bisect any panic
make fuzz OPS=20000 SEED=7 # bigger campaign, different seed
make fuzz AGGRESSIVE=1     # also fuzz seccomp and lockdown_set
make fuzz ACCEL=tcg        # force portable TCG
make run START=0 COUNT=200 # one boot, one window, verbose result
make triage                # host-side self-test of the parsing/bisection logic
make report                # rebuild findings/index.md
```

`ACCEL=auto` (`FUZZ_ACCEL=auto` from the repository root) uses KVM only when
`/dev/kvm` is readable and writable on Linux, otherwise it uses QEMU TCG;
`ACCEL=tcg` and `ACCEL=kvm` force the choice. TCG works on Linux, macOS, and
Windows/MSYS2 (KVM is Linux-only). TCG boot and campaign times are much
slower than the recorded KVM measurement, so size `FUZZ_OPS`/`--timeout`
accordingly.

## Which kernel build is used

By default the fuzzer scans `build/` for the newest *release* build that has a
`kernel.elf`, an `iso_root`, and the userland `start.o`/`entry.o`, and boots
that. Self-test builds are skipped (their symbol table contains
`kernel_selftests_run`) because they run the kernel's own tests instead of
launching the fuzzer as init. If no release build exists, it builds
`build/release` on demand. If the selected build is older than the kernel
sources, the harness prints a warning; `make fuzz-build` from the repository
root builds a fresh release kernel in `build/fuzz` (override with
`FUZZ_BUILD_DIR=...`), which the next `make fuzz` then selects as the newest.

Pin a specific build with either form:

```
make fuzz FUZZ_KERNEL_BUILD=build/m49-final-release
tools/fuzzer/tools/campaign.py run --kernel-build build/m49-final-release ...
```

`KERNEL_BUILD_DIR` is the equivalent environment variable. Kernel artifacts
stay in the project's `build/` tree; the fuzzer's own guest, ISOs, logs, and
findings stay in `tools/fuzzer/build/` and `tools/fuzzer/findings/`.

Measured on this machine (QEMU/KVM, 2 vCPU): ~9 s to boot the release kernel and
~70-100 syscall operations per second once it is up. A 12,000-operation campaign
is about four minutes. The summary prints the five most expensive syscall
numbers, which is how you can tell whether a slow campaign is the target
(`audit_sync` journals to KFS, ~0.5 s per call) or the harness.

Results land in `findings/<signature>/` with `meta.json`, the serial `log.txt`
and an executable `repro.sh`. The log path for every boot is printed.

## Relation to the in-kernel M53 fuzzer

This directory is a separate host-driven black-box harness: it boots a normal
release kernel, runs its own ring-3 init, and does not read kernel coverage.
M53 adds a different, in-kernel coverage-guided flow: a `FUZZ=1` build links
the M52 coverage collector, packages `/bin/fuzz` and a deterministic corpus in
the initramfs, and is driven by `tools/fuzz-run.py`. The M53 flow and this
black-box fuzzer are complementary and use different build artifacts. See
[`docs/testing/test-cases.md`](../../docs/testing/test-cases.md) and
[`docs/status/milestone-notes.md`](../../docs/status/milestone-notes.md) for
the M53 flow.

## Why it is structured this way

* **The kernel needs no patches.** The kernel launches Limine module 0 as PID 1
  and hands it the module *path* as `argv[0]`. The harness names that module
  `f_<seed>_<start>_<count>.elf`, so the whole campaign configuration travels
  through the bootloader with zero kernel-side changes.
* **PID 1 never issues a fuzzed syscall.** The supervisor only uses
  `memfd_create`, `mmap`, `fork`, `waitpid`, `write`. Each batch of up to 256
  operations runs in a fresh forked child, so a user-mode crash costs one batch
  instead of the whole boot, and the supervisor can still report what happened.
* **Operations are pure functions of `(seed, index)`.** No PRNG state is carried
  between calls, so the host can boot any `[start, start+count)` window and get
  exactly the operations a full campaign would have run. Bisection depends on
  this; changing `fuzzops.c` therefore invalidates old findings.
* **Crashes are attributed through shared memory.** The runner publishes the
  operation in flight and its progress into a `MAP_SHARED` memfd page before
  every syscall. When the child dies, the supervisor reads the exact op back out
  of that page and prints it, including all six arguments.
* **Kernel panics are attributed through the serial log.** A panic kills the
  machine, so only already-flushed output survives: the supervisor prints one
  `[FB] base=<n> n=<batch>` line per batch, the host reads the last one and
  bisects inside that window.

## Coverage model

`guest/fuzzops.c` shapes each syscall's six arguments instead of throwing pure
randomness at the dispatcher:

| argument class | values exercised |
| --- | --- |
| pointers | mapped RW arena, last byte of a mapping (partial copy), read-only text, the M24 user stack guard page, NULL, unmapped canonical, non-canonical |
| strings | empty, `/`, `..`, deep `../..`, 47/48/254-byte names, unterminated tail at a page edge, embedded NUL, high bytes |
| lengths | 0, 1, page-1, page, page+1, 64 KiB, 2^63-1 |
| fds | -1, 0..8, 1023, 0x7fffffff |
| flags | the real UAPI constants plus all-ones bit patterns |

Two syscalls are excluded unless `--aggressive` is passed, because their effect
would end the campaign rather than test it: `seccomp` (a monotonic mask can deny
the runner's own `exit`) and `lockdown_set` (monotonic, machine-wide policy).
Aggressive mode keeps `exit`, `fork`, `waitpid` and `mmap` allowed in masks.

The M47-M49 calls get dedicated policies:

* `execve` only receives paths that cannot name a runnable image, so loader
  validation is fuzzed without replacing the runner mid-batch.
* `clone` uses the required thread flags plus optional `SETTLS`/`CLEARTID`; a
  successful child exits immediately, and the parent never waits on a tid.
* `futex` uses `FUTEX_WAKE` or a `FUTEX_WAIT` with a 1 us-1 ms timeout. Zero
  (infinite) is never generated.
* `kill` targets an invalid pid or the runner itself through a sentinel that the
  runner resolves with `getpid()`. The supervisor installs an empty handler for
  every catchable signal, and self-delivery is limited to `SIGCHLD` and
  `SIGCONT` (plus signal 0): a fuzzed `sigaction` may reset a handler to
  `SIG_DFL`, and those two cannot end the batch even then. `SIGKILL`/`SIGSTOP`
  are only aimed at invalid pids.

Blocking syscalls are made non-blocking where the ABI has a flag
(`MSG_DONTWAIT`, `IPC_NOWAIT`) and `waitpid(-1, ...)` is never generated. A
syscall that still blocks shows up as the kernel's 30-second init timeout, which
bisects like any other panic and is reported as a hang.

## Files

```
guest/fuzzproto.h   protocol, fixed arena layout, deterministic RNG
guest/fuzzops.c     per-syscall argument shaping
guest/fuzzsys.c     supervisor + runner
tools/fuzziso.sh    injects the config-named init module, rebuilds the ISO
tools/campaign.py   build, boot, parse, bisect, dedupe, report
```

## Requirements

The fuzzer uses the same host/target configuration layer as the kernel build:
`mk/toolchain.mk` from its `Makefile` and `tools/lib/host.sh` from
`tools/fuzziso.sh`. It needs:

- GNU GCC/binutils x86-64 ELF target tools (`gcc`, `ld`, `nm`, plus `objdump`
  where needed), selected as on Linux natively or with the `x86_64-elf-` cross
  prefix on macOS and Windows/MSYS2. Explicit `TARGET_CC`/`TARGET_LD`/
  `TARGET_NM`/`TARGET_OBJDUMP`/`TARGET_READELF`/`TARGET_SIZE`, plain
  `CC`/`LD`/`NM`/binutils variables, or `TARGET_PREFIX` override the platform
  default. The guest is compiled with the same target toolchain as the kernel
  and userland.
- GNU make, NASM, Python 3, `xorriso`, `qemu-system-x86_64`, and Limine 12.12.0
  assets/utility. Run `bash tools/setup-limine.sh` from the repository root to
  populate `build/limine` (it installs `limine.exe` on Windows/MSYS2), or set
  `LIMINE`/`LIMINE_DIR` to another installation. A Linux system install in
  `/usr/share/limine` remains a fallback.
- `bash`. On Windows use an MSYS2 UCRT64 shell; `tools/fuzziso.sh` converts
  paths for QEMU using `cygpath -m` when available, and `campaign.py` converts
  shell/process paths for Windows. `socat` is not required (the campaign uses
  `-monitor none`), and neither `cpio` nor `swtpm` is needed for fuzzing.

The fuzzer selects an existing release build under `build/` and builds
`build/release` if none exists, so a separate kernel checkout is not needed.
On Windows/macOS use `tools/fuzzer/tools/campaign.py ... --accel tcg` or
`make fuzz ACCEL=tcg`; `auto` falls back to TCG when KVM is unavailable.
