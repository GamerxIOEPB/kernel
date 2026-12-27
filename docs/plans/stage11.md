# Stage 11 completion plan: M33 through M38

> **Archival record.** This completed plan is retained for historical scope and gate detail. It was written against the original monolithic documentation layout (`README.md`, `KERNEL_STATUS.md`, `docs/ARCHITECTURE.md`, and `docs/TESTING.md`); those files have been split up, and the technical detail remains in the current [architecture](../architecture/README.md), [testing](../testing/README.md), and [status](../status/README.md) sections. Current documentation starts at the [documentation index](../README.md) and the [plans index](README.md).


Stage 11 is **COMPLETE (M38)**. Every milestone below has code, executable
self-tests, reproducible evidence, and documentation, and each milestone was
committed separately. M0–M32 artifacts, evidence, and `m32-final-*` outputs are
preserved byte-for-byte; new outputs use `m33-*` through `m38-*` names.

Status: M33, M34, M35, M36, M37, and M38 are delivered. M38 is committed
separately after its frozen evidence matrix and host audit pass.

## Milestone split

| Milestone | Scope | Primary gate |
| --- | --- | --- |
| M33 | Forward-edge CFI beyond ENDBR | Typed indirect-call registry for syscall dispatch, module entry/export calls, and live-patching; forged/mistyped/unregistered targets denied and audited |
| M34 | Secure Boot | UEFI `SecureBoot`/`SetupMode` discovery through Limine’s EFI system table, fail-closed boot policy, test-signed Limine chain, positive and negative QEMU evidence |
| M35 | Measured boot | ACPI TPM2/CRB driver, TPM2 startup/PCR read/extend, Limine TCG event-log validation, kernel measurement log, PCR 8/9 replay and kernel extend tests |
| M36 | Key persistence, expiry, certificate chains | Compact RSA-2048 certificate chain verification, validity windows, persistent KFS key store with tombstones, chain/persistence/expiry tests |
| M37 | Exhaustive instrumentation | `-fstack-protector-all` plus function-entry coverage instrumentation for kernel and modules, coverage self-tests, instrumentation audit gate |
| M38 | Side-channel regression suite | Consolidated KPTI/PCID/IBPB/VERW/L1D/retpoline/canary/KASLR regression checks, cache-timing calibration and privileged-probe userspace workload, recorded limitations |

## Invariants

- `limine.conf` keeps `cmdline: m4`, exactly 16 `module_path` entries, and
  `kaslr: yes`.
- `VFS_MAX_MOUNTS` stays `32u`.
- The syscall ABI stays at 71 calls. New security facilities are internal or
  use existing calls; any future ABI change needs its own explicit milestone.
- Stage 11 was raised to COMPLETE only after M38 passed its frozen matrix,
  host audit, and evidence review; M33–M37 were already delivered.
- Evidence from earlier milestones is never overwritten. M33+ evidence uses new
  prefixes and fresh build directories.
- No `make clean`.

## M33 — CFI beyond ENDBR

- Add a typed CFI target registry in `kernel/cfi.c` and `include/kernel/cfi.h`
  with a permanent kernel-text range and per-module executable ranges.
- A target has an address, a 32-bit type hash, a class, and a name. Registration
  checks canonical kernel/module text, ENDBR64, and type alignment.
- Gate syscall dispatch, module init/exit/export calls, and live-patch calls on
  `cfi_check()` with the matching type.
- Module loading registers executable exports with `CFI_TYPE_MODULE_EXPORT`;
  init/exit use `CFI_TYPE_MODULE_ENTRY`.
- Denials emit audit records and increment per-type counters.
- Tests cover valid calls, wrong types, unregistered functions, data pointers,
  non-canonical addresses, module exports, syscall targets, audit records, and
  the unchanged 71-call ABI.

## M34 — Secure Boot

- Add `LIMINE_EFI_SYSTEM_TABLE_REQUEST` to the boot snapshot and call UEFI
  `GetVariable` for `SecureBoot`, `SetupMode`, `AuditMode`, and `DeployedMode`.
- Add `secureboot=off|detect|require` boot policy. `require` fails closed when
  the firmware is not in Secure Boot user mode. Active Secure Boot raises
  lockdown to integrity and is audited.
- Add a test-only Authenticode PE signer (`tools/sign-pe.py`), a tiny UEFI
  enrollment/chainload application (`tools/efi-bootstrap.c`), and a secure-boot
  test runner. The bootstrap enrolls a committed test certificate in `db`,
  `KEK`, and `PK`, then chainloads a signed copy of Limine whose config hash is
  enrolled. Limine enforces BLAKE2b hashes on the kernel and all 16 modules.
- Evidence: a positive UEFI run under `OVMF_CODE.secboot` with the kernel
  reporting `SecureBoot=1 SetupMode=0`, plus a `secureboot=require` negative
  run under ordinary OVMF that panics because Secure Boot is inactive.

## M35 — Measured boot

- Parse the ACPI TPM2 table and drive a TPM 2.0 CRB at its control address.
- Implement TPM2 startup, self-test, PCR read, and PCR extend with bounded
  polling and response validation.
- Snapshot Limine’s TPM event log request, parse TCG2 events, replay the PCR 8
  command-line and module-path chain, and compare it with the TPM value.
- Maintain a kernel measurement log, extend PCR 10 with the kernel build,
  command line, secure-boot state, and module signature digests, then read back
  and replay the chain.
- Add `tpm=off|auto|require` policy. Tests cover ACPI discovery, startup, PCR
  read/replay, deterministic non-idempotent extend, kernel measurement log,
  policy fallback, and the unchanged ABI.
- Evidence runs use `swtpm` with `tpm-crb`; a no-TPM run proves the fallback.

## M36 — Key persistence, expiry, certificate chains

Delivered: tests 290–295, the 608-byte certificate body/signature layout, chain
import and depth limit, terminal expiry, the checksummed KFS store with
tombstones, the per-build leaf/short/grandchild fixtures, and the leaf-signed
`/bin/m36module` image. Evidence is recorded under `m36-*`; all six positive
cells pass 295/295.

- Extend key records with validity windows, issuer/subject linkage, chain
  depth, and `EXPIRED` state.
- Add a compact canonical RSA-2048/SHA-256 certificate format. Chain import
  requires a trusted issuer, a valid signature over the certificate body, a
  matching subject modulus/fingerprint, a bounded depth, no cycles, and a
  currently valid window.
- Expired keys cannot be acquired, rotated from, or reused; expiry is audited.
- Add a checksummed KFS key-store format containing trusted material and
  revocation/expiry tombstones. Loading verifies every record and rejects
  tampering. Save/load is crash-safe through VFS fsync.
- Add build-time certificate fixtures rooted at the M25 test anchor and a leaf
  signed module.
- Tests cover certificate success and every rejection, expiry at the window
  boundary, rotation denial, persistence across keyring reset and store reload,
  tampered-store denial, tombstone survival, and the unchanged ABI.

## M37 — Exhaustive instrumentation

Delivered: tests 296–302, the 3070-entry `.kfncov` function table, the
per-CPU/per-module coverage engine, the compiler-hook stubs, the host audit
gate with 14 documented canary exceptions, and the `m37-*` evidence matrix.
All six positive cells pass 302/302; the host audit covers 2750 self-test C
functions across 131 objects with zero ENDBR exceptions.

- Build every C translation unit with `-fstack-protector-all` and
  `-finstrument-functions`; modules use the same policy.
- Implement recursion-safe function-entry coverage with a per-CPU bitmap,
  unique-function accounting, and a callback that is never instrumented.
- Add a host-side instrumentation audit that checks every C function symbol for
  ENDBR64 and a stack-canary prologue, with explicit assembly/naked exceptions.
- Self-tests verify leaf-function canaries, coverage growth, key-subsystem
  coverage, callback recursion safety, per-CPU accounting, module coverage, and
  the unchanged ABI.
- Evidence records kernel/module function counts and coverage ratios.

## M38 — Side-channel regression suite

Delivered: tests 303–309, `include/kernel/nospec.h`, masked syscall-table and
module-export indices, the `/bin/m38test` privileged-read probe, the
cache-timing calibration, and the `m38-*` evidence matrix. All six positive
cells pass 309/309; `tpm=require` still fails closed and the release build idles
at the M38 banner. The host audit covers 2783 self-test C functions across 132
objects with zero ENDBR exceptions.

- Add a consolidated regression suite that rechecks the properties M27–M32
  established: user roots do not map kernel text/rodata/data, CR3/PCID
  transitions, IBPB on process switch, VERW on ring-3 exit, L1D flush on VM
  entry, retpoline thunk shape and call-site count, KASLR base separation, and
  canary rotation.
- Add `nospec` index masking at syscall dispatch and module export lookup, with
  exhaustive mask tests.
- Add a userspace privileged-read probe that faults instead of observing kernel
  data, and a cache-timing calibration that records cold/warm medians and
  explicitly reports when the emulator cannot distinguish them.
- Evidence includes BIOS/UEFI TCG and KVM logs. The documentation states that
  the suite is a regression harness, not proof of attack resistance.
