## M49 test cases

M49 adds tests 364–370. Tests 1–363 and their assertions are unchanged at the
behavior level, with retained live-ABI bound checks updated to the 85-call
table; the frozen M48 bound remains pinned at 82, M47 at 77, M45/M46 at 76,
M44 at 75, M42/M43 at 73, and M24–M41 at 71. The seven M49 tests run in all
four ordinary cells and the Secure Boot self-test cell. M49 raises the ABI from
82 to 85, adds no Limine module (16), no module path, and no kernel-linked user
bytes, and keeps `VFS_MAX_MOUNTS` at 32. `/bin/threadtest` is initramfs-only
and drives seven modes.

| # | Test | Coverage |
| --- | --- | --- |
| 364 | `thread.clone` | Loads `/bin/threadtest` in `m49-clone`. A cloned thread gets a distinct tid, the parent's pid, the tid returned by `set_tid_address`, and the `CLONE_SETTLS` FS base; it runs on the supplied stack, does not alias the parent's stack, and `CLONE_CHILD_CLEARTID` zeroes its join word at exit. Requires at least two threads, exits, and clone calls. |
| 365 | `thread.shared_vm` | Runs `m49-shared-vm`. A shared memfd mapping written by the child is visible to the parent, a shared global is visible in both directions, and the child's private stack does not overlap the parent's local variable. Requires an mmap/munmap pair and at least one new thread. |
| 366 | `thread.futex` | Runs `m49-futex`. A 128-round ping-pong forces real futex waits and wakes; a 20 ms wait times out with `-ETIMEDOUT`; a wake with no waiters returns 0; a value mismatch returns `-EAGAIN`; a sleeper left behind when the group is killed is removed. Requires at least 64 waits, wakeups, and wakes, one timeout, one mismatch, and `active_waiters == 0` after the group is reaped. |
| 367 | `thread.exit` | Runs `m49-exit` and `m49-exit-leader`. A non-leader exit leaves the group alive and the leader's `exit(42)` status is reported; `fork` and `execve` from the live group return `-EAGAIN` while the pid, tid, and image marker are unchanged. In the second run the leader exits first and `waitpid` still reports its `exit(43)` status after the child finishes. Requires at least four threads and exits plus one fork and one exec rejection. |
| 368 | `smp.user_run` | Runs `m49-smp-run` with three workers. Each worker records `schedget().cpu`; the image returns the number of distinct CPUs observed. The kernel requires at least two distinct CPUs and two per-CPU `clone_starts` counters when at least two CPUs are online, and prints every per-CPU count. |
| 369 | `smp.tlb` | Runs `m49-tlb`. A worker reads a fixed address while the leader unmaps and remaps it 64 times; every phase must observe the newly written value, which requires the shared-address-space TLB shootdown to complete before the reader resumes. Requires at least 60 mmaps and munmaps. |
| 370 | `syscall.m49_table` | Pins `UAPI_SYSCALL_MAX == UAPI_SYSCALL_M49_MAX == 85`, the M48/M47/M46/M45/M44/M41/M24 bounds, syscall numbers 83–85, the required/optional clone flags, futex wait/wake constants, `UAPI_EINTR`, handler addresses and names, three kernel-context `-EPERM` invocations, and balanced mapped/unmapped, page-allocation/free, and VFS open/close deltas across the section. |

The M49 section prints:

```text
[INFO] m49: clone ok threads=... exits=... calls=... group_high_water=...
[INFO] m49: shared vm ok mmaps=... munmaps=... threads=...
[INFO] m49: futex ok waits=... wakeups=... wakes=... timeouts=... mismatches=... active=... high_water=...
[INFO] m49: exit ok leader-status=42/43 fork_eagain=... exec_eagain=... thread_exits=...
[INFO] m49: smp cpu[0] clone_starts=...
[INFO] m49: smp cpu[1] clone_starts=...
[INFO] m49: smp user run ok online=4 distinct_cpus=... active_cpus=...
[INFO] m49: tlb ok online=4 mmaps=... munmaps=... threads=...
[INFO] m49: leak deltas pages_alloc=... pages_free=... mapped=... unmapped=... opens=... closes=...
[INFO] m49: syscall table count=85 abi=85 frozen=71/73/75/76/77/82 threads=... thread_exits=... clone_calls=... clone_eagain=... fork_eagain=... exec_eagain=... high_water=... heap_used=.../... vfs_opens=... closes=... pages_alloc_delta=... pages_free_delta=... mapped_delta=... unmapped_delta=...
```

The leak line is a delta check, not a claim that absolute counters are
unchanged: each mapped/unmapped, allocation/free, and open/close pair must
balance across the M49 section. The futex test ends with a group `SIGKILL`, so
its wait status is the signalled encoding `0x80000000 | SIGKILL`; the kernel
checks the same `active_waiters == 0` after teardown. Values are recorded in
[`evidence/stage1/m49-manifest.txt`](evidence/stage1/m49-manifest.txt).

The four ordinary cells and the Secure Boot cell use one frozen self-test
build:

```bash
make -j4 BUILD_DIR=build/m49-final-selftest SELFTEST=1 all iso secureboot-iso
BUILD_DIR=build/m49-final-selftest TIMEOUT=900 \
    tools/test-qemu.sh bios tcg normal
BUILD_DIR=build/m49-final-selftest TIMEOUT=600 \
    tools/test-qemu.sh bios kvm normal
BUILD_DIR=build/m49-final-selftest TIMEOUT=900 \
    tools/test-qemu.sh uefi tcg normal
BUILD_DIR=build/m49-final-selftest TIMEOUT=600 \
    tools/test-qemu.sh uefi kvm normal
BUILD_DIR=build/m49-final-selftest TIMEOUT=900 \
    ISO=build/m49-final-selftest/kernel-secureboot.iso \
    tools/test-qemu.sh uefi kvm secureboot
```

Every 370-test cell must report `[TEST] summary: 370 passed, 0 failed`,
`[TEST] exit: PASS`, all seven M49 PASS lines, and no FAIL. The release tree is
separate:

```bash
make -j4 BUILD_DIR=build/m49-final-release SELFTEST=0 all iso
BUILD_DIR=build/m49-final-release TIMEOUT=240 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/m49-final-release TIMEOUT=120 \
    tools/test-qemu.sh uefi kvm release
```

The release cells must reach the M49 banner with `ABI=1..85 count=85`, the
thread marker, the atomic-exec marker, and no `[TEST]` marker.

| Gate item | Result | Evidence |
| --- | --- | --- |
| Thread creation and identity | **PASS** | `thread.clone`; distinct tid, shared pid, `set_tid_address`, `CLONE_SETTLS` FS base, supplied stack, clear-tid join word, and a second clone all succeed. |
| Shared address space | **PASS** | `thread.shared_vm`; shared mapping and global writes cross threads while private stacks do not alias. |
| Futex progress and cleanup | **PASS** | `thread.futex`; 128 blocking rounds complete without a lost wakeup, timeout and mismatch return the documented errors, and a killed sleeper is removed. |
| Thread exit and join | **PASS** | `thread.exit`; non-leader and leader-first exits preserve the leader's `waitpid` status, and `fork`/`execve` from the group return `-EAGAIN` without touching the image. |
| Multi-CPU user execution | **PASS** | `smp.user_run`; three workers report at least two distinct CPUs and the kernel observes clone starts on at least two per-CPU counters in the four-CPU matrix. |
| Shared-address-space TLB | **PASS** | `smp.tlb`; 64 unmap/remap phases are observed through the existing shootdown path with at least 60 mmaps and munmaps. |
| Leak accounting | **PASS** | `syscall.m49_table`; mapped/unmapped, allocation/free, and open/close deltas balance across the whole section, and `active_waiters` is zero. |
| ABI and configuration | **PASS** | `syscall.m49_table`; 85 calls, frozen M24–M48 bounds, 16 Limine modules, 32 mounts, `cmdline: m4`, `kaslr: yes`, and `measured_boot: yes`. |
| Full matrix | **PASS** | 370/370 in four ordinary cells and the Secure Boot cell; two release cells idle at the M49 banner with ABI 85; artifacts and hashes in [`evidence/stage1/m49-manifest.txt`](evidence/stage1/m49-manifest.txt). |
| Unsupported thread features | **NOT CLAIMED** | No pthreads library, full TLS ABI, thread-directed signals, `fork`/`exec` from a multi-threaded process, robust futexes, priority inheritance, affinity masks, migration after creation, or new scheduler. |
