# Stage 1 evidence (M0, M1, and M2)

This directory contains serial logs and framebuffer screenshots captured from
this source tree. Each milestone's evidence is kept separate: M0 files retain
their original bytes, M1 files use the `m1-` prefix, and M2 files use the `m2-`
prefix.

## M0 (unchanged)

The M0 logs were produced from self-test build `m0-dev
(2026-10-26T17:56:39Z)`:

| Log | Firmware | Acceleration | Observed result |
| --- | --- | --- | --- |
| `bios-tcg.log` | BIOS | QEMU TCG | 13 passed, 0 failed, exit PASS |
| `uefi-tcg.log` | UEFI64 | QEMU TCG | 13 passed, 0 failed, exit PASS |
| `bios-kvm.log` | BIOS | QEMU KVM | 13 passed, 0 failed, exit PASS |
| `uefi-kvm.log` | UEFI64 | QEMU KVM | 13 passed, 0 failed, exit PASS |

The harness accepted each run only because QEMU returned status 33 **and** the
kernel log contained `[TEST] exit: PASS`.

### M0 failure-path logs

`failure-ktest.log` and `failure-panic.log` are **deliberate fault-injection
runs**, not regressions in the final tree. They were captured from separate
injection builds and therefore have their own build timestamps:

- `failure-ktest.log`: a temporary `KTEST_ASSERT(0)` at the start of
  `m0_test_printf`, producing `[TEST] lib.printf ... FAIL`, summary
  `12 passed, 1 failed`, exit `FAIL`, QEMU status 35, and harness exit 1.
- `failure-panic.log`: a temporary
  `kpanic("intentional M0 failure-path verification")` after `boot_report()`,
  producing the panic banner, QEMU status 35, and harness exit 1.

Both injections were removed before the final M0 build. See
[`../../TESTING.md`](../../TESTING.md) for the procedure.

### M0 release idle

`release-idle.log` comes from a `SELFTEST=0` build (`m0-dev`,
`2026-10-26T17:57:02Z`) booted with a 20-second QEMU timeout. The kernel prints
the boot report and the idle message, then continues halting; exit 124 is the
expected result for this run.

The M0 environment, toolchain, artifact hashes, and log hashes are recorded in
[`environment.txt`](environment.txt).

## M1

The four positive M1 logs share one frozen self-test build,
`m1-dev (2026-10-26T18:57:29Z)`. No `make` invocation was run between the four
boots and the hash capture.

| Log | Firmware | Acceleration | Observed result | SHA-256 |
| --- | --- | --- | --- | --- |
| `m1-bios-tcg.log` | BIOS | QEMU TCG | 28 passed, 0 failed, exit PASS | `aab0f874d46679aa057381730ce5e23ffda5ee3ed2bfbcbc6d8de757411afd46` |
| `m1-uefi-tcg.log` | UEFI64 | QEMU TCG | 28 passed, 0 failed, exit PASS | `c0fe4fab9cbc5c3756683f245922ce87ef293ab346946e13ad7f4c3b2ce6e4e6` |
| `m1-bios-kvm.log` | BIOS | QEMU KVM | 28 passed, 0 failed, exit PASS | `41381d90c906a519fa6abb4452e81d9351250429258b88b9d90db2c8a7464d05` |
| `m1-uefi-kvm.log` | UEFI64 | QEMU KVM | 28 passed, 0 failed, exit PASS | `e6cd0fbdad38fec3b30ae31ff6911bf9f0df2d0f14e0ef59eaf68371996ce240` |

The harness accepted each run only because QEMU returned status 33 **and** the
log contained `[TEST] exit: PASS` after
`[TEST] summary: 28 passed, 0 failed`.

### M1 deliberate panic

`m1-panic-bios-tcg.log` comes from a separate `PANIC_TEST=1` build,
`m1-dev (2026-10-26T18:58:06Z)`. The run executes a real unmapped read, produces
the structured `#PF` panic report and a resolved trace, and exits QEMU with
status 35. The harness accepts this run only in panic mode and requires the
injection marker, panic banner, structured vector-14 report, page-fault decode,
and `panic_fault_leaf` in the trace. Log SHA-256:
`069535306750eaf318728df19acb331bbb939c8a3a332ef9e4d9f1e827a2e107`.

### M1 release idle

`m1-release-idle.log` comes from a `SELFTEST=0` build,
`m1-dev (2026-10-26T18:59:22Z)`, booted with a 20-second QEMU timeout. It prints
the build banner, framebuffer geometry, and idle message, then continues
halting; exit 124 is expected. Log SHA-256:
`4138987c6f0e074af06babd16d01e24d9a27f33b7c44314dab16e94828f8a010`.

### M1 framebuffer screenshot

`m1-framebuffer.png` is a 1280×800 screenshot captured from the release build
through QEMU's QMP `screendump` command. SHA-256:
`0ac8fe565a73f00f94ca0b434232af25a1e6ca8f83e2ed8370d588328371feb0`.

The framebuffer gate is satisfied independently by the in-kernel `fb.pixels`
and `fb.console` readback tests in all four self-test configurations. The
screenshot is supplementary visual evidence.

### M1 environment and artifacts

[`m1-environment.txt`](m1-environment.txt) records:

- final artifact sizes and hashes for the self-test, panic, and release builds;
- ELF segment/section layout and first-pass/final symbol addresses;
- the log and screenshot hashes;
- toolchain versions and host asset hashes;
- the exact build, boot, panic, idle, and screenshot procedures;
- the recorded OVMF/QEMU flake.

## M2

The four positive M2 logs share one frozen self-test build,
`m2-dev (2026-10-27T09:22:32Z)`. No `make` invocation was run between the four
boots and the hash capture. All four logs contain
`[TEST] summary: 47 passed, 0 failed` and `[TEST] exit: PASS`.

| Log | Firmware | Acceleration | Observed result | SHA-256 |
| --- | --- | --- | --- | --- |
| `m2-bios-tcg.log` | BIOS | QEMU TCG | 47 passed, 0 failed, exit PASS | `6820d5ef0e0af2cccde2d98adea066eeadfebd9471b30d51221a28fad6ff38ca` |
| `m2-uefi-tcg.log` | UEFI64 | QEMU TCG | 47 passed, 0 failed, exit PASS | `df327e433d4518c918ed0aeced09a4ebab8e68e5635120372ee1c55315686bd3` |
| `m2-bios-kvm.log` | BIOS | QEMU KVM | 47 passed, 0 failed, exit PASS | `b430cf4040144b951f44a4a5f79ddc0795a16f7d311ed3b0c38bae07a53925a0` |
| `m2-uefi-kvm.log` | UEFI64 | QEMU KVM | 47 passed, 0 failed, exit PASS | `0d930b4a287703c47edfb131b71a3fd251c6591afed8b526e7bf849b3ee4d35f` |

The M2 gate is covered by these tests:

- PMM accounting, allocation, contiguous runs, 256-frame stress, exhaustion
  rejection, and deferred bootloader reclamation (`pmm.*`);
- kernel PML4/CR3 layout, HHDM huge-page flags, W^X/NX image permissions, leaf
  map/protect/unmap, read-only and NX faults, and stack/heap guard faults
  (`paging.*`);
- heap alignment, overflow, exhaustion, 128-block stress, slab growth, and slab
  exhaustion-free destroy paths (`heap.*`, `slab.*`);
- post-reclamation snapshot accessors and a direct HHDM write/read of the first
  reclaimed frame (`pmm.reclaim`);
- the retained M0/M1 CPU, exception, diagnostic, and framebuffer tests, which
  still run in the same post-reclamation state.

The complete pass/fail evidence is the four logs above. The expected warnings
in them are deliberate negative-path inputs: PMM zero/free+1/max+1 rejection,
heap invalid-alignment/zero-size/overflow/exhaustion, and a note when physical
memory above 4 GiB is outside the M2 allocator.

### M2 deliberate panic

`m2-panic-bios-tcg.log` comes from a separate `PANIC_TEST=1` build,
`m2-dev (2026-10-27T09:22:58Z)`. All 47 tests pass first; the build then arms a
real unmapped read at `0xffffffffc0000000`, produces the structured `#PF` panic
report and a resolved trace, and exits QEMU with status 35. The panic record
shows the kernel-owned CR3 (`0x7e000`). Log SHA-256:
`97d3409635cbc5926a0c53390945ed90f528ba2a208b4e247dcc6d5e7234ac06`.

### M2 release idle

`m2-release-idle.log` comes from a `SELFTEST=0` build,
`m2-dev (2026-10-27T09:23:16Z)`, booted with a 20-second QEMU timeout. It prints
the M2 banner, PMM/page-table/heap diagnostics, and
`M2 boot complete; no work is queued, idling`, then continues halting; exit 124
is expected. Log SHA-256:
`0ae720832ba74dd5b65b340c61726aaeb0428cfe70a949b9d66c5ea135a58b08`.

### M2 framebuffer screenshot

`m2-framebuffer.png` is a 1280×800 screenshot captured from the release build
through QEMU's QMP `screendump` command. SHA-256:
`eae35e0e0ad7f06d914867937922ee0215b02c93586b46d9f6789285cbfdb9e4`.

The framebuffer gate is satisfied independently by the in-kernel `fb.pixels`
and `fb.console` readback tests in all four self-test configurations. The
screenshot is supplementary visual evidence.

### M2 environment and artifacts

[`m2-environment.txt`](m2-environment.txt) records:

- final artifact sizes and hashes for the self-test, panic, and release builds;
- the 575/575/511 runtime symbol counts;
- ELF segment/section layout and first-pass/final symbol addresses;
- the log and screenshot hashes;
- PMM counts before and after reclamation for BIOS and UEFI;
- toolchain versions and host asset hashes;
- the exact build, boot, panic, idle, and screenshot procedures.

Recorded M2 artifacts:

```text
self-test  ELF  881,216 bytes  a5e153c515bf8a86fc116a170c77aff9817033835d9895a0a832d876e89a4418
           ISO  5,197,824 bytes  8c720ce956963e901f81f1874e6cf5c3d6b2f957ca81e342c3b378970832c72c
panic      ELF  881,360 bytes  eb0984b288d52724056f3d50cacc74478e6ce8c0b813f1a0841dfb771b83aac9
           ISO  5,197,824 bytes  ad1e0d5d6d8e5b477de04e5c919590ef0a0c8c9196e4230a2ca146b452ac55e1
release    ELF  740,584 bytes  afdb34efe3dac73ae02aa3260061e2a58cb7b5bbbb7acfa6a87d52ee2229859f
           ISO  5,056,512 bytes  b1f43f3a58782c87faa6f1d3e0762e80de390ac36b34ee34a6d8d5d849d68416
```

## Log format notes

- Serial output uses CRLF, so lines end with `\r`.
- UEFI logs contain ANSI terminal-positioning escapes emitted by Limine/OVMF
  before the kernel banner. They do not affect the marker checks.
- Kernel build timestamps in each log identify the link that produced it.
  Because `build_info.o` is rebuilt on every `make`, later rebuilds will have a
  different timestamp and hash even with identical sources.
- M0 logs and `environment.txt` are retained byte-for-byte; M1 and M2 records
  are additive and use the `m1-` and `m2-` prefixes. Earlier logs were not
  rewritten.

The full matrix, M1/M2 gates, and limitations are summarized in
[`../../../KERNEL_STATUS.md`](../../../KERNEL_STATUS.md). Test procedures are in
[`../../TESTING.md`](../../TESTING.md).
