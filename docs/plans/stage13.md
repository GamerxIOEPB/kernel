# Stage 13 plan: attestation, general-purpose kernel, and assurance (M43–M54)

See the [documentation index](../README.md) and the [plans index](README.md) for the rest of the current documentation.

Stage 13 is **COMPLETE** for the recorded scope. M43, M44, M45, M46, M47, M48,
M49, M50, M51, M52, M53, and M54 are complete and evidenced in separate
commits. M42
closed Stage 12 at commit `ffb2cd4` with 328 passing self-tests, the terminal Stage 12 syscall
ABI at 73 calls, 16 Limine modules, a 32-mount VFS limit, and frozen `m42-*`
evidence. M0–M42 evidence and every `m32-final-*` artifact remain byte-for-byte
unchanged.

Stage 13 has three workstreams:

- **A — Key management and attestation (M43–M46):** TPM-sealed key storage,
  remote attestation, revocation distribution, and production Secure Boot key
  handling.
- **B — General-purpose kernel (M47–M51):** `exec`, signals, multi-threaded
  processes with SMP user execution, bind mounts and overlays, and interrupt
  affinity with per-bridge `_PRT` routing.
- **C — Assurance and automation (M52–M54):** branch/line coverage,
  coverage-guided fuzzing, and performance budgets enforced by CI.

Every claimed capability must have an executable test, a named gate, and
recorded evidence. A feature that cannot be exercised on the available
hardware or firmware must report that limitation explicitly, not substitute a
software-only success. Stage 13 was a delivery plan; every item below is now
complete for the recorded scope, and this page is retained as the authoritative
record of scope, tests, gates, and non-claims.

## Milestone split

| Milestone | Workstream | Scope | Primary gate |
| --- | --- | --- | --- |
| M43 | A | TPM-sealed key store | Store round-trips across reboot; wrong PCR policy, tampered ciphertext, and missing TPM under `require` are denied |
| M44 | A | Remote attestation | TPM quote verifies against the AK; nonce replay and PCR mismatch are rejected; event log replays to the quoted PCRs |
| M45 | A | Revocation distribution | Signed revocation bundle applies once; stale, replayed, or wrongly signed bundles are denied; tombstones persist |
| M46 | A | Production Secure Boot keys | Production-mode image accepts only a production-signed chain; test keys are rejected in that mode; rotation scenario boots |
| M47 | B | `exec` | Image replacement is atomic; argv/env and descriptor rules hold; failed exec leaves the old image intact |
| M48 | B | Signals | Handlers, masks, pending sets, default actions, `SIGKILL`, fault signals, and exec reset behave as specified |
| M49 | B | Threads and SMP user execution | Threads share VM/fds, have private stacks, use futexes, and run on multiple CPUs with correct TLB behavior |
| M50 | B | Bind mounts and overlays | Bind file/dir and namespace cases work; overlay read, copy-up, and whiteout are bounded and correct |
| M51 | B | Interrupt affinity and per-bridge `_PRT` | Per-bridge routes resolve; affinity moves delivery to the selected CPU; MSI affinity follows |
| M52 | C | Branch and line coverage | Coverage build emits a valid symbolized report; baseline is recorded and regression-gated |
| M53 | C | Coverage-guided fuzzing | Corpus replay is deterministic; new-edge feedback works; a bounded campaign completes without an unexplained panic |
| M54 | C | Performance budgets and CI | Budgets are recorded and enforced; required CI checks build, boot, check documentation, and cover the tree, with nightly fuzz smoke and KVM jobs documented separately |

Stage 13 ends at 403 in-kernel tests: the retained 328 plus 75 new tests.
M43–M54 deliver all 75 new tests, so the suite stands at 403. Each milestone
is committed separately after its implementation, tests, evidence, and
documentation pass.

## Invariants

- `limine.conf` keeps `cmdline: m4`, exactly 16 `module_path` entries,
  `kaslr: yes`, and `measured_boot: yes`.
- `VFS_MAX_MOUNTS` stays `32u`; bind mounts and overlay layers must fit the
  existing mount and superblock pools or return a clean resource error.
- Stage 13 starts at ABI 73. Only M44 (74–75), M45 (76), M47 (77), M48
  (78–82), and M49 (83–85) may extend it. M46 keeps the ABI at 76; after M49
  it is 85, and M50–M54 keep it there. Every extension adds a new
  `UAPI_SYSCALL_Mnn_MAX` bound; all earlier bounds stay frozen.
- M0–M42 tests and evidence remain unchanged. The 328 retained tests must still
  pass in every ordinary Stage 13 matrix cell unless a later milestone
  explicitly changes the test's contract, in which case both the old and new
  expectations are recorded.
- New evidence uses `m43-*` through `m54-*` prefixes and fresh build
  directories. No earlier prefixed file may be overwritten.
- No `make clean`. Generated keys, private key material, `efi.img`,
  `sec-qemu.log`, `vars-sec.fd`, `xorriso.log`, `tools/__pycache__/`, and
  `tmp/` are never committed.
- A TPM, Secure Boot, attestation, revocation, or production-key claim requires
  a TPM-backed or Secure Boot cell. A software-only fallback is reported as a
  fallback and cannot satisfy the gate.
- Stage 13 does not claim POSIX compatibility, hardware-backed key custody,
  exhaustive fuzzing, or universal performance numbers.

## Workstream A — Key management and attestation

### M43 — TPM-sealed key store

**Status:** COMPLETE (commit `10f8b73`; evidence `m43-*`, tests 329–334).

**Scope**

- Add a TPM 2.0 sealing layer over the M36 key-store format. The store is
  encrypted with a random 256-bit data key and authenticated with
  AES-256-GCM; the data key is sealed to a PCR policy. The envelope records a
  format version, generation, nonce, ciphertext, and authentication tag.
- Add a compact AES-256-GCM implementation with NIST test vectors and a
  constant-time tag comparison. The sealed envelope lives at a configurable
  KFS path (default `/mnt/keys.sealed`); the plaintext record validation from
  M36 still runs after decryption.
- Support `keyseal=off|auto|require`, default `auto`. `off` keeps the M36
  plaintext store only when the operator explicitly selects it; `require`
  fails closed when the TPM is missing, the policy PCRs do not match, or the
  envelope cannot be authenticated. `auto` may fall back, but the fallback is
  reported as `unsealed` and is never counted as sealed.
- Bind the default policy to PCR 7 (Secure Boot state) and PCR 10 (kernel
  measurement chain), with a documented narrower `pcr7` policy for recovery.
  Sealing and unsealing use the existing CRB transport; no new TPM NV index is
  required.
- Keep the ABI at 73.

**Tests (329–334)**

- `keyseal.roundtrip` — seal, save, reload, unseal, and recover every key-store
  record and tombstone across a simulated reboot.
- `keyseal.policy` — `off`/`auto`/`require` parsing, defaults, repeated-token
  strictness, and the reported sealed/unsealed state.
- `keyseal.tamper` — modified ciphertext, nonce, tag, header, and truncated
  envelope are denied without touching the live keyring.
- `keyseal.pcr_mismatch` — a policy mismatch is denied; `auto` reports the
  fallback and `require` denies the boot path.
- `keyseal.require` — no-TPM and unusable-TPM cells fail closed under
  `require` without a plaintext fallback claim.
- `syscall.m43_table` — ABI remains 73, M24–M42 bounds remain frozen, and no
  Limine module is added.

**Evidence**

Fresh `m43-*` logs for BIOS/UEFI × TCG/KVM, plus swtpm UEFI TCG and KVM
two-boot seal/unseal cells, a no-TPM fallback cell, a `keyseal=require` denial
cell, and tamper logs. Record the TPM state, PCR selection, envelope hashes,
keyring counters, artifact hashes, and host instrumentation audit in
`m43-environment.txt` and `m43-manifest.txt`.

**Does not claim**

No TPM ownership, provisioning, NV storage, hardware key custody, per-key
sealing, sealing of runtime memory, or protection against a compromised kernel.
Sealing protects the store at rest and binds it to the recorded PCR policy; it
does not make the running keyring immutable.

### M44 — Remote attestation

**Status:** COMPLETE (commit `45dd866`; evidence `m44-*`, tests 335–340).

**Scope**

- Create or load a TPM-backed attestation key (AK) under the endorsement
  hierarchy, and record its public area and fingerprint. The AK is not a
  module-signing key and cannot verify modules.
- Add `UAPI_SYS_ATTEST_QUOTE = 74` and `UAPI_SYS_ATTEST_LOG = 75`; raise
  `UAPI_SYSCALL_MAX` to 75 and add `UAPI_SYSCALL_M44_MAX`.
- `attest_quote` accepts a caller-supplied nonce, a bounded PCR selection, and
  an output buffer. It returns a versioned header, the selected PCR values, and
  a TPM2 quote signed by the AK. `attest_log` returns the captured TCG2 event
  log and the kernel measurement log in bounded chunks with an offset and
  total length.
- Validate every user pointer with the checked copy helpers; reject zero-length
  nonces, oversized selections, and output buffers that cannot hold the quote.
  Quote generation is serialized and audited; failures return a negative
  `UAPI_E*` without exposing TPM internals.
- Add a host verifier, `tools/verify-quote.py`, that checks the AK signature,
  nonce, PCR digest, and event-log replay. It consumes only public values.

**Tests (335–340)**

- `attest.quote_shape` — version, lengths, PCR selection, and signature shape
  are consistent; no kernel pointer is copied to user space.
- `attest.pcr_binding` — changed PCR values invalidate the quote; the returned
  PCRs match the TPM reads.
- `attest.nonce` — a fresh nonce is echoed; reuse, truncation, and oversized
  nonces are rejected.
- `attest.log_replay` — the returned event log replays to the quoted PCR
  values, including the kernel measurement chain.
- `attest.denial` — no-TPM, stopped-TPM, malformed-AK, and bad-user-pointer
  paths fail cleanly and are audited.
- `syscall.m44_table` — ABI 74–75, names, handlers, and frozen earlier bounds.

**Evidence**

Fresh `m44-*` logs from swtpm UEFI TCG and KVM cells, with host verifier
output for a successful quote and explicit rejection output for a replayed
nonce and altered PCR. Include an unsupported/no-TPM cell. Record AK public
fingerprints, quote hashes, verifier versions, and artifact hashes.

**Does not claim**

No remote attestation service, AK certificate chain to a vendor, TPM
provisioning, DAA/ECDAA, freshness beyond the caller nonce, or attestation of
userspace. A quote proves what the TPM signed for the selected PCRs; it is not
proof that the running kernel is free of compromise.

### M45 — Revocation distribution

**Status:** COMPLETE (evidence `m45-*`, tests 341–345; committed separately
after the M45 documentation pass).

**Scope**

- Define a bounded, signed revocation bundle containing a format version,
  monotonically increasing serial, issuance metadata, and a list of key ids
  and SHA-256 fingerprints to revoke. The bundle is signed with an offline
  revocation key whose public half is provisioned separately from the M25
  module-signing anchor.
- Add `UAPI_SYS_REVOCATION_APPLY = 76`; raise `UAPI_SYSCALL_MAX` to 76 and add
  `UAPI_SYSCALL_M45_MAX`. The call requires root in the initial user namespace,
  validates the bundle signature and serial, applies revocations atomically,
  persists the new serial and tombstones, and emits audit records for success
  and denial.
- Reject equal or lower serials, unknown formats, duplicate/conflicting
  entries, bad signatures, and bundles that name the current revocation key.
  A failed apply leaves the keyring and stored serial unchanged.
- Load `/mnt/revocations.bundle` at boot when present, before module loading,
  and expose a small `/bin/revocationctl` initramfs tool for explicit apply and
  status. Distribution is file-based; no online service is added.

**Tests (341–345)**

- `revocation.import` — a valid bundle revokes the named keys atomically and
  the serial advances.
- `revocation.replay` — equal and lower serials are denied and audited.
- `revocation.signature` — wrong key, modified body, truncated bundle, and
  malformed entries are denied.
- `revocation.persist` — the serial and tombstones survive save/load and a
  reboot; revoked keys cannot verify modules or be re-provisioned.
- `syscall.m45_table` — ABI 76, handler, privilege gate, and frozen bounds.

**Evidence**

A two-boot swtpm scenario that applies a signed bundle, reboots, and proves the
revocation survived; replay/tamper denial logs; a no-bundle cell; the public
revocation key fingerprint; bundle and artifact hashes.

**Does not claim**

No online CRL/OCSP service, TLS distribution, transparency log, wall-clock
expiry (the kernel has no wall clock), key-compromise recovery beyond
revocation, or revocation of UEFI firmware keys. A stale bundle is rejected by
serial, not by time.

### M46 — Production Secure Boot key handling

**Status:** COMPLETE (evidence `m46-*`, tests 346–350; committed separately
after the M46 documentation pass).

**Scope**

- Replace the per-build test enrollment as the only path with an external
  production key hierarchy: an offline root, an intermediate signing key, and
  a release signing key used for the Limine image, the enrollment bootstrap,
  the signed chain manifest, and the independent KMODSIG1 module copies.
  Private keys are read from an ignored directory such as
  `build/prod-keys/` or `SECUREBOOT_KEY_DIR`; no private key, enrollment
  payload, or generated `.auth` file is tracked.
- Add `PROD_SB=1` (or the equivalent build variable) that refuses to build a
  release image with the test anchor or a missing production certificate.
  The resulting image reports `secureboot: anchor=production`; test-signed
  builds report `anchor=test`.
- Add `tools/make-prod-key-hierarchy.sh` to generate a throwaway hierarchy
  under `build/` for CI and `tools/sign-boot-chain.sh` to sign Limine, the
  enrollment bootstrap, the chain manifest, and all module copies and emit
  operator enrollment payloads. Document the operator ceremony and key
  rotation: enroll the new db entry, boot and verify, then remove the old
  entry.
- Extend the Secure Boot policy with a production-only mode that rejects a
  test-signed chain; keep `off`, `detect`, and `require` behavior compatible.
  Module signatures remain mandatory and independent of the UEFI anchor.

**Tests (346–350)**

- `secureboot.prod_anchor` — production-anchored self-test boots report
  `anchor=production kind=production`, observe the enrolled certificate in
  `db`, and run all 350 tests; a test build reports `anchor=test` and an
  ordinary platform reports `anchor=unknown`.
- `secureboot.test_reject` — a production-only build rejects the test-signed
  chain before self-tests.
- `secureboot.rotation` — an image signed by the new key boots with the old
  and new release certificates in `db`; the old-key image is rejected by
  firmware after the old entry is removed.
- `secureboot.key_policy` — the production build reports the production anchor
  and expected public fingerprint, a test build reports the test anchor, and
  no private-key path is compiled into the kernel. The host build gate that
  rejects missing production material is recorded separately and never emits
  an image.
- `syscall.m46_table` — ABI remains 76 and no runtime module count changes.

**Evidence**

Generated throwaway PKI under `build/` only; OVMF Secure Boot logs for the
production-mode boot, test-anchor rejection, and rotation; public certificate
fingerprints; a build-failure log for missing keys; a tracked-file audit
proving no private key or enrollment payload is committed. No private key
material appears in evidence.

**Does not claim**

No automated operator ceremony, HSM integration, firmware key management from
the kernel, UEFI revocation, or protection against a compromised build host.
The kernel verifies the chain it is given; it does not provision the platform.

## Workstream B — General-purpose kernel

### M47 — `exec`

**Status:** COMPLETE (evidence `m47-*`, tests 351–356; committed separately
after M46).

**Scope**

- Add `UAPI_SYS_EXECVE = 77`; raise `UAPI_SYSCALL_MAX` to 77 and add
  `UAPI_SYSCALL_M47_MAX`.
- Refactor the ELF loader so an existing process can replace its image
  atomically: validate the new ELF and W^X policy, build a new user address
  space and stack with bounded argv/env strings, then commit the new VMAs and
  registers. Any failure before commit returns a negative `UAPI_E*` and leaves
  the old image, stack, and descriptors intact.
- Preserve pid, ppid, uid/gid, namespaces, root, and descriptors except those
  marked close-on-exec. Add `UAPI_O_CLOEXEC` to the open flags and retain it in
  the descriptor table. Reset user canary, shadow-stack, and (after M48) signal
  state on success.
- Reject recursive interpreters and unsupported ELF types explicitly. This
  milestone supports ELF64 `ET_EXEC` only; no dynamic linker and no shebang.

**Tests (351–356)**

- `exec.basic` — a child replaces itself with a known image and exits with the
  expected status while its pid is unchanged.
- `exec.argv_env` — bounded argv/env counts, empty strings, embedded spaces,
  and over-limit inputs are handled correctly.
- `exec.fd_cloexec` — descriptors survive unless `UAPI_O_CLOEXEC` is set;
  closed descriptors are not reused by the new image.
- `exec.failure_atomic` — missing file, malformed ELF, bad W^X, and bad user
  pointers return an error and the old image continues.
- `exec.permissions` — execute permission, immutable-image rules, and
  namespace/root resolution are enforced.
- `syscall.m47_table` — ABI 77, handler, close-on-exec flag, and frozen bounds.

**Evidence**

Fresh `m47-*` logs with an initramfs-only `/bin/exectest`; success, atomic
failure, descriptor, and permission cells; page/fd leak counters before and
after; artifact and evidence hashes.

**Does not claim**

No shebang, dynamic linking, `execveat`, `fexecve`, setuid transition, POSIX
`ARG_MAX`, or `exec` from a multi-threaded process (M49 rejects that case
explicitly).

### M48 — Signals

**Status:** COMPLETE (evidence `m48-*`, tests 357–363; committed separately
after M47).

**Scope**

- Add a bounded signal ABI for signals 1–31:
  `UAPI_SYS_SIGACTION = 78`, `UAPI_SYS_SIGPROCMASK = 79`,
  `UAPI_SYS_SIGPENDING = 80`, `UAPI_SYS_KILL = 81`, and
  `UAPI_SYS_SIGRETURN = 82`. Raise `UAPI_SYSCALL_MAX` to 82 and add
  `UAPI_SYSCALL_M48_MAX`.
- Store dispositions, masks, and pending sets per process for M48; M49 moves
  masks and pending sets per thread and keeps dispositions shared. Support
  `SIGKILL`, `SIGSTOP`, `SIGCONT`, `SIGTERM`, `SIGINT`, `SIGQUIT`, `SIGHUP`,
  `SIGUSR1`, `SIGUSR2`, `SIGCHLD`, `SIGPIPE`, `SIGALRM`, `SIGSEGV`, `SIGILL`,
  `SIGFPE`, `SIGBUS`, `SIGTRAP`, and `SIGABRT`; other signals are ignored or
  rejected as documented.
- Deliver asynchronous signals at syscall and interrupt return to user mode.
  Deliver synchronous fault signals from the exception path. Build a validated
  user signal frame carrying the saved context, mask, and a magic/cookie, plus
  a per-process restorer trampoline that invokes `sigreturn`. `sigreturn`
  restores the frame and rejects forged or stale frames. `SIGKILL` and
  `SIGSTOP` cannot be caught or blocked.
- Default actions: terminate, ignore, stop, or continue. No core dumps. Extend
  `waitpid` status so a signalled child is distinguishable from an exited
  child. `exec` resets caught dispositions to default while preserving ignored
  dispositions where the documented contract requires it.
- `kill` targets a process id and checks same-uid or root permission; signals
  to the caller and to children are covered. No process groups in this
  milestone.

**Tests (357–363)**

- `signal.delivery` — a handled signal runs at user level and `sigreturn`
  resumes with the exact interrupted registers and mask.
- `signal.mask` — blocked signals stay pending, become deliverable after
  unblocking, and nested masks behave deterministically.
- `signal.default` — terminate, ignore, stop, and continue actions, including
  `waitpid` status encoding, match the contract.
- `signal.kill` — permission checks, invalid pids, self-signals, and an
  uncatchable `SIGKILL` are enforced and audited where required.
- `signal.fault` — `SIGSEGV`, `SIGILL`, `SIGFPE`, `SIGBUS`, and `SIGTRAP`
  reach a handler or take the default action without corrupting kernel state.
- `signal.exec_reset` — handled dispositions reset on `exec`, ignored
  dispositions follow the documented rule, and forged signal frames fail.
- `syscall.m48_table` — ABI 82, names, handlers, and frozen earlier bounds.

**Evidence**

Fresh `m48-*` logs with `/bin/sigtest`; delivery, mask, default-action,
`SIGKILL`, fault, exec-reset, and forged-frame cells; a signal storm with no
lost wakeups; wait-status logs; artifact hashes.

**Does not claim**

No POSIX real-time signals, `siginfo`/`SA_SIGINFO`, alternate signal stacks,
`ptrace`, core dumps, process groups, terminal job control, or full Linux
signal semantics. Signal delivery is checked against this kernel's contract.

### M49 — Threads and SMP user execution

**Status:** COMPLETE (evidence `m49-*`, tests 364–370; committed separately
after M48).

**Scope**

- Split the process abstraction into a thread group and per-thread state while
  preserving the existing `fork`/`waitpid` behavior. Threads share the address
  space, descriptor table, VFS root, namespaces, and signal dispositions; each
  thread has its own kernel scheduler slot, tid, user stack, registers, user
  FS base, signal mask, pending set, and shadow-stack state.
- Add `UAPI_SYS_CLONE = 83`, `UAPI_SYS_FUTEX = 84`, and
  `UAPI_SYS_SET_TID_ADDRESS = 85`; raise `UAPI_SYSCALL_MAX` to 85 and add
  `UAPI_SYSCALL_M49_MAX`. Support thread creation flags
  `CLONE_VM | CLONE_FS | CLONE_FILES | CLONE_SIGHAND | CLONE_THREAD`, plus
  `CLONE_SETTLS` and `CLONE_CHILD_CLEARTID`. `fork` remains process creation.
- Implement futex wait/wake with a bounded waiter table, no lost wakeups, and
  cleanup on thread exit. `set_tid_address` and `CLONE_CHILD_CLEARTID` support
  a thread library's join path. Thread exit runs only when the last thread in
  the group exits; the group leader's `waitpid` status is preserved.
- Remove the BSP-only user-thread pin. Schedule eligible user threads on any
  online CPU, keep per-CPU current-process and TSS state correct, restore the
  user FS base and shadow-stack SSP on every switch, and use the existing TLB
  shootdown path for shared address-space changes. Page-table and VMA updates
  must be safe when two threads fault or map concurrently.
- Reject `fork` and `exec` from a multi-threaded process with `UAPI_EAGAIN`
  rather than silently duplicating only one thread or leaking another thread's
  state. The limitation is recorded until a later milestone changes it.

**Tests (364–370)**

- `thread.clone` — a thread starts on its own stack with a distinct tid and
  the expected shared process identity.
- `thread.shared_vm` — writes through shared mappings are visible to both
  threads; private stacks do not alias.
- `thread.futex` — wait/wake, timeout, spurious wakeup, and exit cleanup
  preserve the futex word contract without lost wakeups.
- `thread.exit` — a non-leader exit leaves the group alive; the last exit
  produces the correct `waitpid` status; `fork`/`exec` from the group return
  `UAPI_EAGAIN` without changing the image.
- `smp.user_run` — two or more threads execute concurrently on at least two
  CPUs in the four-CPU matrix, with per-CPU switch counters.
- `smp.tlb` — a mapping change in one thread is visible after a cross-CPU
  shootdown; stale translations do not survive reuse.
- `syscall.m49_table` — ABI 85, clone/futex/tid handlers, and frozen bounds.

**Evidence**

Fresh `m49-*` logs with `/bin/threadtest` on the four-CPU BIOS/UEFI × TCG/KVM
matrix; per-CPU user execution counters; shared-memory and TLB stress; futex
and join logs; a documented `EAGAIN` fork rejection; artifact hashes.

**Does not claim**

No POSIX threads library, full user TLS ABI, thread-directed signals beyond
the process contract, `fork` from a multi-threaded process, robust futexes,
priority inheritance, CPU affinity masks, or automatic load balancing. Threads
are scheduled by the existing EEVDF policy; this milestone removes the BSP pin
and proves SMP execution, not a new scheduler.

### M50 — Bind mounts and overlays

**Status:** COMPLETE (evidence `m50-*`, tests 371–377; committed separately
after M49).

**Scope**

- Extend the mount contract with `MS_BIND`, recursive bind, and read-only bind
  flags. A bind references the source mount's superblock and dentry tree; it
  does not copy data. Bind file and directory targets, cross-namespace source
  resolution, and unmount of only the bind are supported. Cycles and unbounded
  recursion are rejected.
- Add an `overlay` filesystem type with a bounded configuration: up to four
  lower directories, one upper directory, and one work directory, all on
  tmpfs/KFS superblocks. Reads search upper first, then lowers. Writes trigger
  copy-up of the file and its parent directories; whiteouts use a reserved
  `.wh.` name and opaque directories use `.wh..wh..opq`.
- Enforce the existing 32-mount limit and clean resource errors. Reject
  overlay configurations whose upper/work directories are not on the same
  superblock, that exceed the layer limit, or that contain a bind cycle.
  Unmount releases references and rejects use while files are open when the
  existing VFS contract requires it.
- Keep the ABI at 85; `mount` and `umount` keep their existing numbers.

**Tests (371–377)**

- `mount.bind_dir` — a directory bind reflects source changes and unmount
  removes only the bind.
- `mount.bind_file` — a file bind preserves inode identity and read/write
  permissions, including read-only binds.
- `mount.bind_ns` — a bind in one mount namespace is invisible in another and
  source references remain valid.
- `mount.overlay_read` — upper files shadow lower files and directory merges
  are deterministic across the documented layer order.
- `mount.overlay_copyup` — opening for write copies up the file and parents;
  the lower layer remains unchanged.
- `mount.overlay_whiteout` — file whiteouts and opaque directories hide lower
  entries without corrupting the upper layer.
- `syscall.m50_table` — ABI remains 85 and mount/umount semantics are pinned.

**Evidence**

Fresh `m50-*` logs with `/bin/mounttest`; bind file/dir/namespace cells;
overlay read, copy-up, whiteout, layer-limit, and cycle-rejection cells; a
32-mount exhaustion test; VFS reference and leak counters; artifact hashes.

**Does not claim**

No full overlayfs semantics (metacopy, index, NFS export, user xattrs), no
persistent overlay upper layer across reboot, no mount propagation, no
`pivot_root`, and no complete container root isolation. Bind mounts are
references, not copies; overlay writes are limited to the configured upper
layer.

### M51 — Interrupt affinity and per-bridge `_PRT`

**Status:** COMPLETE (evidence `m51-*`, tests 378–383; committed separately
after M50).

**Scope**

- Parse per-bridge `_PRT` objects in the ACPI namespace and key routes by
  bridge, device/slot, and interrupt pin. Resolve `_CRS`/`_UID` GSI links per
  bridge, use the bridge table before root `_PRT`, and retain the standard
  swizzle as a fallback. Record the source of every route (bridge, root, or
  swizzle) in the PCI/IRQ report. Add a test-only ACPI fixture with a
  per-bridge `_PRT` so the parsing path is executable even if the emulated
  firmware does not expose one; evidence records whether the live q35 cell or
  only the fixture exercised a bridge table.
- Add a bounded affinity API for legacy GSI and MSI/MSI-X vectors:
  `irq_set_affinity(gsi, cpu_mask)` and `irq_get_affinity(gsi, ...)`. The mask
  must name at least one online CPU; with one I/O APIC destination per entry,
  the lowest selected CPU is programmed and the selected set is recorded.
  MSI/MSI-X affinity updates the message destination APIC id for the device's
  allocated vectors. No automatic balancing is added.
- Keep the ABI at 85. Add a self-test-only query/report hook and an `irq:`
  report line with route source, GSI, vector, selected CPU, and delivery
  counters.
- Use the e1000 INTx/MSI path in the existing q35 topology to prove real
  delivery. Shared GSIs remain a documented limitation; do not silently claim
  exclusive ownership.

**Tests (378–383)**

- `irq.affinity_set` — valid masks select the expected CPU; empty, offline,
  and invalid masks are rejected without changing the current route.
- `irq.affinity_delivery` — generated e1000 traffic increments the target
  CPU's IRQ counter and not the previously selected CPU's counter beyond the
  documented in-flight tolerance.
- `irq.msi_affinity` — an MSI/MSI-X vector's destination changes and delivery
  follows the new CPU.
- `acpi.bridge_prt` — a device behind a bridge resolves through the bridge
  `_PRT`, including the correct pin and GSI link.
- `acpi.prt_fallback` — a missing bridge table falls back to root `_PRT` or
  swizzle and reports the source.
- `syscall.m51_table` — ABI remains 85 and no syscall or Limine module is
  added.

**Evidence**

Fresh `m51-*` logs on BIOS/UEFI × TCG/KVM with the e1000 bridge topology;
ACPI `_PRT` dumps; per-CPU IRQ counters before and after affinity changes; MSI
vector state; fallback cells; artifact hashes.

**Does not claim**

No automatic IRQ balancing, IRQ isolation/nohz, GSI sharing, per-bridge
hotplug `_PRT` reparse, MSI-X per-vector independent affinity beyond the
documented device-level update, or IOMMU interrupt-remapping changes. The
lowest selected CPU is a deterministic policy, not a general affinity
scheduler.

## Workstream C — Assurance and automation

### M52 — Branch and line coverage

**Status:** COMPLETE (evidence `m52-*`, tests 384–389; committed separately
after M51).

**Scope**

- Add a `COVERAGE=1` build mode with GCC sanitizer coverage instrumentation
  (`-fsanitize-coverage=trace-pc`, optionally `trace-cmp`) and debug
  information. The release and normal self-test builds are unchanged.
- Add `kernel/coverage.c` with a recursion-safe `__sanitizer_cov_trace_pc`
  collector. Record normalized program counters and
  `(previous_pc, current_pc)` edges in bounded per-CPU tables, plus a global
  unique edge bitmap. Keep module text ranges registered and normalize by the
  runtime PIE base.
- Dump a versioned, checksummed coverage block over the serial console at the
  end of the self-test run and on an explicit test-only request. The block
  includes the build id, runtime base, instrumented object ranges, and sorted
  hit records; chunking is bounded and loss is counted.
- Add `tools/coverage-report.py` to symbolize the dump with
  `addr2line`/`objdump`, map basic blocks to source lines, reconstruct edge
  outcomes, and emit a report plus JSON. Report per-subsystem and total line
  and branch coverage. CI enforces a recorded baseline and a regression
  tolerance; no universal percentage is claimed before the first run.
- Keep the ABI at 85.

**Tests (384–389)**

- `coverage.collect` — instrumentation is active, hit edges grow during the
  suite, and the collector is recursion-safe.
- `coverage.edge_unique` — repeated edges coalesce; distinct predecessor
  edges remain distinct.
- `coverage.dump` — magic, version, build id, runtime base, lengths, checksum,
  and chunk ordering validate.
- `coverage.module` — a loaded module's PCs normalize and symbolize against
  its text range; unload removes the range.
- `coverage.normalize` — KASLR runtime bases produce the same symbolized
  report after rebasing.
- `syscall.m52_table` — ABI remains 85 and the coverage build adds no syscall.

**Evidence**

A frozen `m52-*` coverage build, serial dump, symbolized report, baseline JSON,
per-subsystem tables, instrumentation audit, and artifact hashes. Record the
exact toolchain and note that coverage reflects the executed self-test paths
only.

**Does not claim**

No exhaustive path coverage, MC/DC, proof of test adequacy, or timing-neutral
instrumentation. Branch coverage is derived from instrumented basic blocks and
recorded edges; code that never executes is not covered.

### M53 — Coverage-guided fuzzing

**Status:** COMPLETE (evidence `m53-*`, tests 390–396; committed separately
after M52).

**Scope**

- Add a `FUZZ=1` self-test build that includes the M52 collector and an
  initramfs-only `/bin/fuzz` driver. The driver consumes a versioned,
  length-bounded corpus, executes syscall sequences and parser inputs, reads
  the coverage feedback, and keeps inputs that add new edges.
- Use a fixed, read-only coverage view mapped only in `FUZZ=1` builds, not a
  new syscall. The page contains a generation counter, hit bitmap, and a
  bounded result area. It is instrumentation, not part of the stable ABI.
- Seed the corpus with valid and invalid syscall tables, VFS path strings,
  socket/loopback frames, ELF headers, cpio/KFS headers, and boundary values.
  Mutations are deterministic from a recorded seed. A watchdog bounds each
  input; hangs and panics are classified, and the host runner restarts QEMU
  from the saved corpus.
- Add `tools/fuzz-run.py` to boot the fuzz image, stream corpus updates over
  the serial protocol, persist new coverage inputs on the host, enforce a
  campaign budget, and produce a crash/triage report. A short smoke campaign
  runs in CI; a longer campaign is a recorded manual/nightly gate.
- Keep the ABI at 85.

**Tests (390–396)**

- `fuzz.corpus_replay` — a recorded corpus replays deterministically and
  produces the same edge set.
- `fuzz.coverage_feedback` — a mutation that adds an edge is retained; a
  duplicate mutation is discarded.
- `fuzz.syscall_bounds` — invalid numbers, pointers, counts, and flags return
  errors without corrupting kernel state.
- `fuzz.parser_seed` — seeded ELF/cpio/KFS/network inputs reach their intended
  validation paths and are rejected or accepted as recorded.
- `fuzz.timeout` — a deliberately blocking input is stopped by the watchdog
  and reported without hanging the boot.
- `fuzz.crash_triage` — a recorded synthetic failure is classified, minimized,
  and emitted in the triage format.
- `syscall.m53_table` — ABI remains 85 and the fuzz build adds no stable call.

**Evidence**

A frozen `m53-*` fuzz build, seed corpus, coverage delta, campaign logs,
watchdog/triage report, and artifact hashes. State the exact duration, input
count, and any crash found.

**Does not claim**

No proof of security, exhaustive input space, hardware/firmware fuzzing,
signed-module mutation, remote network service fuzzing, or a guarantee that
the corpus is minimal. A clean campaign is evidence for the recorded budget,
not an absence-of-bugs proof.

### M54 — Performance budgets and CI automation

**Status:** COMPLETE (evidence `m54-*`, tests 397–403; committed separately
after M53).

**Scope**

- Add bounded performance probes: boot-to-idle time, self-test duration,
  `getpid` syscall round-trip, `fork`+`waitpid`, futex wake, VFS
  open/stat/read, tmpfs write/read, loopback TCP round-trip, and a virtio-blk
  read. Use the existing calibrated TSC source and report median, p95, sample
  count, and cell identity.
- Add `tools/perf-budget.py` and a versioned `docs/perf-baseline.json`.
  Separate TCG and KVM budgets with documented tolerances; a missing baseline
  fails closed until one is recorded. Boot and self-test budgets are reported
  separately from microbenchmarks.
- Add `.github/workflows/ci.yml` with required push/PR jobs for build
  (self-test and release), documentation/link checks, the BIOS/UEFI TCG
  self-test matrix, and coverage, plus non-required evidence-hash and nightly
  KVM jobs. Add `.github/workflows/nightly-fuzz.yml` for the scheduled/manual
  fuzz smoke campaign. KVM, the full fuzz campaign, and performance budgets run
  on a self-hosted or nightly job when the runner exposes KVM; the
  hosted-runner limitation is recorded.
- Add `tools/ci-local.sh` and a `make ci` convenience path that run the same
  required checks locally. CI uploads logs, coverage, fuzz corpus, and perf
  JSON; required checks are build, docs, TCG matrix, and coverage. The hosted
  fuzz smoke campaign runs in its own nightly workflow, while the full fuzz
  campaign and KVM performance budgets run when `/dev/kvm` is available.
- Keep the ABI at 85.

**Tests (397–403)**

- `perf.getpid` — measured round-trip is bounded, samples are monotonic, and
  the report includes cell identity.
- `perf.fork` — fork/wait latency is measured and reported without accepting
  leaked or zombie children.
- `perf.vfs` — open/stat/read and tmpfs write/read probes complete with
  bounded sample counts and no descriptor leaks.
- `perf.futex` — wait/wake latency is measured in the four-CPU matrix and
  reports the correct sample count.
- `perf.report` — the `perf:` report line, JSON schema, baseline lookup, and
  over-budget/under-budget paths are deterministic.
- `ci.contract` — the CI job list, required checks, timeout, artifact names,
  and local/remote parity match the recorded contract.
- `syscall.m54_table` — ABI remains 85 and no runtime behavior changes.

**Evidence**

A frozen `m54-*` matrix, baseline JSON, over-budget synthetic failure, CI run
logs/URLs, uploaded artifact list, local `make ci` output, and artifact hashes.
Record that hosted runners may skip KVM and that budgets are cell-specific.

**Does not claim**

No universal performance guarantee, hardware certification, absence of
regressions outside the measured probes, or continuous KVM coverage on hosted
runners. A budget is a regression alarm for this tree and recorded host, not a
benchmark for other systems.

## Order and dependencies

- Workstream A can proceed independently of B and C. M43 establishes the TPM
  command and policy layer used by M44; M45 depends only on the M36 keyring;
  M46 depends on the build and Secure Boot harness, not on M43–M45.
- Workstream B is ordered M47 → M48 → M49. `exec` must be able to reset the
  signal state that M48 adds, and M49 depends on the process refactor and the
  per-thread signal state. M50 and M51 can run after M49; M51 does not depend
  on M50.
- Workstream C is ordered M52 → M53 → M54. M53 needs the M52 collector and
  feedback format; M54 records the budgets and CI contract for all prior work.
- A milestone may be developed in parallel with another workstream, but it is
  committed only when its own tests, evidence, and documentation pass. A later
  milestone never retroactively satisfies an earlier gate.

## Stage 13 test inventory

| Range | Milestone | Tests |
| --- | --- | --- |
| 329–334 | M43 | `keyseal.roundtrip`, `keyseal.policy`, `keyseal.tamper`, `keyseal.pcr_mismatch`, `keyseal.require`, `syscall.m43_table` |
| 335–340 | M44 | `attest.quote_shape`, `attest.pcr_binding`, `attest.nonce`, `attest.log_replay`, `attest.denial`, `syscall.m44_table` |
| 341–345 | M45 | `revocation.import`, `revocation.replay`, `revocation.signature`, `revocation.persist`, `syscall.m45_table` |
| 346–350 | M46 | `secureboot.prod_anchor`, `secureboot.test_reject`, `secureboot.rotation`, `secureboot.key_policy`, `syscall.m46_table` |
| 351–356 | M47 | `exec.basic`, `exec.argv_env`, `exec.fd_cloexec`, `exec.failure_atomic`, `exec.permissions`, `syscall.m47_table` |
| 357–363 | M48 | `signal.delivery`, `signal.mask`, `signal.default`, `signal.kill`, `signal.fault`, `signal.exec_reset`, `syscall.m48_table` |
| 364–370 | M49 | `thread.clone`, `thread.shared_vm`, `thread.futex`, `thread.exit`, `smp.user_run`, `smp.tlb`, `syscall.m49_table` |
| 371–377 | M50 | `mount.bind_dir`, `mount.bind_file`, `mount.bind_ns`, `mount.overlay_read`, `mount.overlay_copyup`, `mount.overlay_whiteout`, `syscall.m50_table` |
| 378–383 | M51 | `irq.affinity_set`, `irq.affinity_delivery`, `irq.msi_affinity`, `acpi.bridge_prt`, `acpi.prt_fallback`, `syscall.m51_table` |
| 384–389 | M52 | `coverage.collect`, `coverage.edge_unique`, `coverage.dump`, `coverage.module`, `coverage.normalize`, `syscall.m52_table` |
| 390–396 | M53 | `fuzz.corpus_replay`, `fuzz.coverage_feedback`, `fuzz.syscall_bounds`, `fuzz.parser_seed`, `fuzz.timeout`, `fuzz.crash_triage`, `syscall.m53_table` |
| 397–403 | M54 | `perf.getpid`, `perf.fork`, `perf.vfs`, `perf.futex`, `perf.report`, `ci.contract`, `syscall.m54_table` |

## ABI progression

| Milestone | Calls added | `UAPI_SYSCALL_MAX` | Notes |
| --- | --- | ---: | --- |
| M43 | none | 73 | Sealing is kernel-internal |
| M44 | 74 `attest_quote`, 75 `attest_log` | 75 | Quote and event-log retrieval |
| M45 | 76 `revocation_apply` | 76 | Root-only signed bundle |
| M46 | none | 76 | Build/boot key handling only |
| M47 | 77 `execve` | 77 | ELF64 `ET_EXEC` only |
| M48 | 78 `sigaction`, 79 `sigprocmask`, 80 `sigpending`, 81 `kill`, 82 `sigreturn` | 82 | Signals 1–31, bounded |
| M49 | 83 `clone`, 84 `futex`, 85 `set_tid_address` | 85 | Thread creation and wait/wake |
| M50 | none | 85 | Bind/overlay mount flags; `mount`/`umount` stay 27/28 |
| M51–M54 | none | 85 | IRQ and assurance work is ABI-neutral |

Every historical `UAPI_SYSCALL_Mnn_MAX` bound from M24 through M42 stays frozen
at 71 or 73 as recorded. New bounds are added only in the milestone that
implements the call.

## Evidence plan

- Each milestone rebuilds frozen self-test and release trees in fresh
  directories and runs the normal BIOS/UEFI × TCG/KVM matrix. M43–M46 add the
  swtpm and Secure Boot cells described above; M49 adds the four-CPU
  multi-threaded matrix; M51 adds the e1000/ACPI bridge topology; M52 adds the
  coverage build and M53–M54 add the fuzz and performance builds.
- Every matrix copies its logs to `docs/evidence/stage1/m43-*` through
  `m54-*`, writes an environment note, a manifest with SHA-256 hashes, and an
  instrumentation audit covering the new objects. Hashes are verified against
  the committed files before the milestone commit.
- Evidence must distinguish a supported negative configuration (for example,
  no TPM or no KVM) from a skipped test. A software fallback cannot satisfy a
  TPM/Secure Boot gate.
- Public certificates, public fingerprints, and signatures may be committed;
  private keys, `efi.img`, `sec-qemu.log`, `vars-sec.fd`, `xorriso.log`,
  `tools/__pycache__/`, and `tmp/` may not.
- Build IDs, artifact sizes, function counts, audit counts, and per-cell
  markers are recorded exactly as in M37–M42.

## Stage 13 completion gates

| Gate | Requirement |
| --- | --- |
| Sealed key store | Sealed round-trip across reboot; wrong PCR, tamper, and missing-TPM `require` denial; plaintext fallback reported and not claimed as sealed |
| Remote attestation | AK quote verifies; nonce replay and PCR mismatch fail; event log replays; no-TPM path is explicit |
| Revocation | Signed bundle applies atomically; stale/replayed/tampered bundles denied; tombstones persist; revoked keys stay unusable |
| Production Secure Boot | Production-mode chain boots from an external key hierarchy; test anchor rejected; rotation boots; no private key tracked |
| `exec` | Atomic image replacement, argv/env, descriptor rules, failure atomicity, and permission checks |
| Signals | Handler/mask/pending/default/`SIGKILL`/fault/exec-reset behavior and wait-status encoding |
| Threads and SMP | Shared VM/fds, private stacks, futex progress, last-thread exit, multi-CPU execution, TLB correctness |
| Mounts | Bind file/dir/namespace semantics and overlay read/copy-up/whiteout within the 32-mount pool |
| IRQ routing | Bridge `_PRT` and fallback selection, affinity validation/delivery, MSI affinity, explicit sharing limitation |
| Coverage | Symbolized line/branch report, baseline recorded, regression gate enforced, module normalization |
| Fuzzing | Deterministic replay, coverage feedback, watchdog/triage, bounded campaign with no unexplained panic |
| Performance and CI | Cell-specific budgets, over-budget failure path, required CI checks, uploaded logs/artifacts |
| Historical compatibility | All 328 retained tests pass; M0–M42 evidence byte-for-byte; frozen ABI bounds and 16 Limine modules unchanged |
| Documentation | Status, architecture, testing, evidence README, and this plan record scope, hashes, and non-claims |

## What Stage 13 does not claim

- No hardware-backed key custody, TPM ownership/provisioning, NV storage,
  remote attestation service, DAA/ECDAA, or attestation of userspace.
- No online revocation service, TLS distribution, transparency log, wall-clock
  expiry, or recovery from a compromised revocation key.
- No automated production key ceremony, HSM integration, firmware key
  management from the kernel, or protection against a compromised build host.
- No POSIX compatibility, dynamic linking, shebang, `execveat`, setuid
  transitions, real-time signals, `siginfo`, alternate stacks, `ptrace`, core
  dumps, process groups, job control, pthreads library, full TLS ABI, or
  `fork` from a multi-threaded process.
- No full overlayfs semantics, persistent overlay upper layer, mount
  propagation, `pivot_root`, or complete container isolation.
- No automatic IRQ balancing, IRQ isolation, GSI sharing, or per-bridge
  hotplug `_PRT` reparse.
- No exhaustive coverage, MC/DC, proof of test adequacy, security proof,
  exhaustive fuzzing, or universal performance guarantee.
- No claim that any planned milestone is complete until its implementation,
  named tests, frozen evidence, and documentation land together.
