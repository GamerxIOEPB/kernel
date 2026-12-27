# Status history

Historical stage status, milestone narratives, and a superseded M49 snapshot.
These records are retained from the milestone that produced them and are not
updated for later repository or documentation-layout changes. See the
[status overview](README.md), [snapshot](snapshot.md),
[limitations](limitations.md), and [provenance](provenance.md) for current
records.

## Status by stage

**Stage 1: COMPLETE (M0–M2)**

**Stage 2: COMPLETE (M3–M4) — ACPI, APIC, HPET, IRQ dispatch, LAPIC timer, AP startup, IPIs, SMP synchronization, and a preemptive scheduler**

**Stage 3: COMPLETE (M5) — ring 3, custom syscalls, ELF64 loader, and a separate init process**

**Stage 4: COMPLETE (M6) — per-process address spaces, VMAs, demand/file-backed paging, COW fork, reclaim, and swap**

**Stage 5: COMPLETE (M7) — VFS, tmpfs/initramfs, block devices, and persistent KFS with journaling and fsck**

**Stage 6: COMPLETE (M10) — bridge-aware PCI enumeration, BAR/resource assignment, ACPI `_PRT` INTx routing, driver core, MSI/MSI-X, coherent DMA, virtio block/net/input, framebuffer display, PCIe native hotplug, Intel VT-d DMA/interrupt remapping, and PCIe AER recovery**

**Stage 7: COMPLETE (M11) — Ethernet, ARP, IPv4/IPv6, ICMP/ICMPv6, UDP, TCP, socket API, packet buffers and checksums, loopback, virtio-net and e1000, DHCP/DNS clients, routing, defensive parsing, and stress**

**Stage 8: COMPLETE (M15) — loadable ET_REL modules, six namespace types and SysV-style message queues, a per-CPU EEVDF scheduler, and per-CPU overwrite-ring tracing**

**Stage 9: COMPLETE (M17) — container lifecycle API, six-namespace composition, a private tmpfs mount root, per-process chroot, container rootfs seeding, a capability bitmap, CPU/memory/I/O/PID limits, and monotonic seccomp-style filtering**

**Stage 10: COMPLETE (M18) — Intel VT-x/EPT detection and enablement, VMCS lifecycle, a four-level EPT, three 64-bit guest images, VM exits for HLT/EPT violation/VMCALL, guest isolation, and host resource reclamation**

**Stage 11: COMPLETE (M38) — UEFI Secure Boot discovery and fail-closed policy, TPM 2.0 CRB measured boot with TCG2 event-log replay and software fallback, typed forward-edge control-flow integrity for syscall, module, and live-patch indirect targets, live patching with atomic apply/rollback and safety checks, a 32-record audit ring, a monotonic lockdown policy with a boot-time parameter, persistent audit storage with bounded rotation/retention and streaming retrieval, hardening self-tests, a user-visible audit/lockdown syscall ABI with privileged sync/stream, compiler stack canaries with TLS per-CPU/per-thread guards, per-process userland instrumentation, an exercised module canary, per-transition TLS kernel guard rotation at ring-3 boundaries with thread-lifecycle seed and retirement, mandatory RSA-2048/SHA-256 module-signature verification with unsigned/tampered/malformed denial, an eight-slot module-signing keyring with fingerprint-validated provisioning, atomic rotation, permanent revocation, reuse denial, verification accounting, and key-lifecycle audit records, certificate-chain import rooted at the M25 anchor with fixed 608-byte RSA-2048/SHA-256 certificates, monotonic-boot-time validity windows with terminal expiry, a checksummed KFS key store that preserves revocation/expiry tombstones across save/load, a fail-closed seccomp boundary above syscall 63, kernel-image KASLR through a relocated static ET_DYN/PIE image with a rebased symbol table and a KASLR-aware module arena, kernel page-table isolation with a full kernel root, per-process minimal user roots, and CR3 switches confined to ring-3 entry/return assembly, PCID/INVPCID tagging gated on both features with per-process identifiers, single-context invalidation, and a tested no-PCID fallback, supervisor CET-IBT plus per-process user CET shadow stacks with fork deep-copy, scheduler SSP restore, #CP accounting, and a tested no-CET fallback, and retpoline indirect branches with CPUID/MSR-gated IBRS/IBPB/STIBP/SSBD, TSX disable, VERW buffer clearing, and L1D flush before VM entry, exhaustive C-function instrumentation with a generated function-coverage table, per-CPU recursion-safe coverage bitmaps, module text-range coverage registration, and a host audit gate over every kernel and module C object, and a consolidated side-channel regression suite with branchless speculative-index masks at syscall dispatch and module-export lookup, a CPL3 kernel-read denial probe, and cache-timing calibration; the suite is a regression harness, not proof of attack resistance**

**Stage 12: COMPLETE (M42) — Intel microcode revision discovery with a recorded family/model/stepping floor table and fail-closed `microcode=off|warn|require` policy, bounded RSB filling on context switch, ring-3 exit, and VM entry with per-reason accounting and conservative `BHI_DIS_S` gating, a reproducible userspace Spectre-v1/v2 exploit-regression harness with positive controls, a masked-lookup model, bounded userspace targets, and an explicit TCG `no-speculation` contract, and the terminal ABI 73 with read-only `spec_info`, privileged per-process `spec_control` for SSBD, scheduler apply/restore, and a ring-3 info/control probe; no microcode loading, blob verification, successful live BHI_DIS_S write, general mitigation switch, or attack-resistance claim**

**Stage 13: COMPLETE (M43–M54) — M43 delivers a TPM-sealed key store with AES-256-GCM, a `keyseal=off|auto|require` boot policy, and a PCR 7/10 default policy over the M36 key-store format, with swtpm seal/unseal, no-TPM fallback, require denial, PCR-mismatch, and tamper evidence; M44 adds a nonce-bound TPM 2.0 remote-attestation ABI (`attest_quote`/`attest_log`), an endorsement-hierarchy ECDSA P-256 attestation key, TCG2 and kernel measurement log retrieval, a host ECDSA/log-replay verifier, and swtpm KVM/TCG quote evidence with replayed-nonce and altered-PCR rejection; M45 adds signed revocation bundles with a monotonic serial, atomic apply, persistent tombstones, syscall 76 `revocation_apply`, boot-time `/mnt/revocations.bundle` loading, and two-boot swtpm evidence; M46 adds an external production Secure Boot hierarchy with an offline root, intermediate, and release signer, a compiled production-anchor fingerprint checked against the UEFI `db`, a `secureboot=production` policy that rejects test chains, operator enrollment/rotation tooling, and build gates that refuse missing or test-labelled production material; M47 adds atomic ELF64 `execve` with bounded argv/env, close-on-exec descriptors, immutable image pages, and explicit rejection of interpreters, non-`ET_EXEC` images, and W^X violations; M48 adds bounded process signals 1–31 with `sigaction`, `sigprocmask`, `sigpending`, `kill`, and `sigreturn`, per-process dispositions, masks, and pending sets, default terminate/ignore/stop/continue actions, asynchronous syscall/interrupt-return delivery, synchronous fault delivery, validated user frames with a per-process restorer, uncatchable `SIGKILL`/`SIGSTOP`, signalled-child wait status, and exec-time disposition reset; M49 adds bounded thread groups with `clone`, `futex`, and `set_tid_address`, per-thread scheduler slots, stacks, registers, FS base, signal mask/pending set, and CET shadow-stack state over a shared address space, descriptors, VFS root, namespaces, credentials, and dispositions, publish-then-recheck futex wait/wake with nanosecond timeouts and exit cleanup, clear-tid join words, per-thread FS/SSP restore, scheduling of user threads on any online CPU with the existing TLB-shootdown path, non-leader exit with leader `waitpid` status, and `-EAGAIN` rejection of `fork`/`execve` from a multi-threaded group; M50 adds reference bind mounts with recursive and read-only views over source superblocks/dentry trees, bind-only unmount, bind-cycle rejection, and a bounded `overlay` type with one to four lowers, upper-first reads, deterministic merged directories, file and parent copy-up, `.wh.` whiteouts, `.wh..wh..opq` opaque directories, same-superblock upper/work validation, layer-limit rejection, and exact-zero mount/superblock/inode/dentry/file leak deltas while keeping the ABI at 85 and `mount`/`umount` at 27/28; M51 adds per-bridge `_PRT` parsing keyed by bus/slot/function/pin, bridge `_CRS`/`_UID` GSI-link resolution, bridge-before-root-before-swizzle route selection with a recorded source, bounded legacy-GSI and MSI/MSI-X CPU affinity that records the selected mask and programs the lowest online CPU, per-CPU vector delivery counters, route-source/GSI/vector/CPU `irq:` reports, and a test-only AML fixture while keeping the ABI at 85 and adding no syscall or Limine module; M52 adds a separate `COVERAGE=1` GCC trace-pc build with debug information, a recursion-safe normalized PC and `(previous, current)` edge collector over bounded per-CPU four-way tables, a hashed global unique-edge bitmap, registered kernel/module text ranges, a versioned checksummed serial dump with explicit loss counters, a symbolized line and branch report with per-subsystem totals, and a recorded regression baseline, while keeping the ABI at 85 and adding no syscall or Limine module; M53 adds a `FUZZ=1` self-test build with a fixed read-only coverage view, a bounded deterministic corpus and mutation loop, replay through the same ELF/cpio/KFS/network parsers, a TSC watchdog and crash triage, an initramfs-only `/bin/fuzz` driver, and a host campaign runner with corpus re-packaging, timeouts, and restart, while keeping the ABI at 85 and adding no syscall or Limine module; M54 adds calibrated-TSC performance probes for boot-to-idle, self-test duration, getpid, fork+waitpid, futex wake, VFS open/stat/read, tmpfs write/read, loopback TCP, and virtio-blk read; deterministic `[PERF]` JSON and aggregate reports; a versioned cell-specific TCG/KVM baseline and fail-closed budget gate; a shared CI contract (`docs/ci-contract.json` and generated `include/kernel/ci_contract.h`); local parity (`tools/ci-local.sh`, `make ci`); and a GitHub Actions workflow with build, docs, BIOS/UEFI TCG matrix, coverage, fuzz-smoke, evidence-hash, and nightly KVM jobs, while keeping the ABI at 85 and adding no syscall or Limine module; Stage 13 is complete for the recorded scope**

**Next: Stage 13 is complete for the recorded scope; no later stage is planned**

Last verified: 2026-12-23 (Asia/Kolkata); the M43 evidence builds are stamped
2026-11-20, the M44 evidence builds 2026-11-23, the M45 evidence builds
2026-11-26, the M46 evidence builds 2026-11-29, the M47 evidence builds
2026-12-01, the M48 evidence builds 2026-12-02, the M49 self-test evidence
builds 2026-12-06, the M49 release build 2026-12-07, the M50 self-test and
release evidence builds 2026-12-10, the M51 self-test and release evidence
builds 2026-12-11, the M52 release evidence builds 2026-12-14, the M52
self-test and coverage evidence builds 2026-12-15 in UTC, the M53 fuzz
evidence build 2026-12-16 in UTC, the M54 self-test and release evidence
builds 2026-12-21 in UTC, the M54 coverage evidence build 2026-12-22 in UTC,
and the M54 fuzz and local CI evidence builds 2026-12-23 in UTC.

This is a living status document. A feature is listed as **complete** only
when it is implemented in this tree and has executable evidence. A successful
compile, a code review, or a roadmap entry is never sufficient. Items that are
implemented only in part, or tested only in a narrower configuration, are
listed under [Partial / limited](limitations.md#partial--limited). Stage 2 is complete as of
M4, Stage 3 is complete as of M5, Stage 4 is complete as of M6, Stage 5 is
complete as of M7, M8 is the first complete milestone of Stage 6, M9 is the
second, M10 completes Stage 6, and M11 completes Stage 7. M12 delivers the
loadable-module portion, M13 the namespace/SysV-queue portion, M14 the EEVDF
scheduler portion, and M15 the tracing portion of Stage 8. Stage 8 is complete
for the recorded scope. M16 began Stage 9 with the container core, and M17
completes Stage 9 for the recorded filesystem-view scope with per-process
chroot and container rootfs seeding. M18 completes Stage 10 for the recorded
Intel VT-x/EPT scope: VMX detection/enablement, a VMCS and EPT, and three tiny
64-bit guests under QEMU KVM. M19 begins Stage 11 for the recorded
live-patch/audit/lockdown/hardening-self-test scope: atomic five-byte entry
patches with rollback and safety validation, a bounded kernel audit ring, a
monotonic lockdown policy at two enforcement points, and self-tests over the
existing image W^X/NX policy. M20 is the second Stage 11 portion for the recorded
user-visible audit/lockdown scope: four syscalls expose a consistent audit
snapshot, validated record reads, a public lockdown getter, and a
privilege-gated monotonic lockdown setter; rejected privileged writes are
audited; and a seccomp filter now fails closed for syscall numbers above 63.
M21 is the third Stage 11 portion for the recorded boot-time-lockdown and
persistent-audit scope: the kernel command line can raise the monotonic
lockdown level before module loading, an append-only audit log on KFS survives
reboots with a per-boot identifier, and a privileged `audit_sync` syscall
flushes the retained ring to that log. M22 is the fourth Stage 11 portion for
the recorded audit-rotation and streaming scope: the persistent log rotates
before exceeding 16 KiB and retains three older generations, boot-id discovery
scans the active file and all generations, and a privileged `audit_stream`
syscall walks the retained chain oldest-first. M23 is the fifth Stage 11
portion for the recorded compiler stack-canary scope: the kernel and modules
build with `-fstack-protector-strong` against one global guard installed
before any instrumented return, and a corrupted canary routes to a fail-closed
panic. M24 is the sixth Stage 11 portion for the recorded TLS/per-CPU/
per-thread/userland/module canary scope: the kernel and modules read the guard
through `%fs:0x28`, each CPU and each scheduler thread has its own guard, the
scheduler rebinds the FS base before every switch, user images carry a
per-process guard at a fixed read-only page, and `m12sample` exercises an
instrumented module canary. M25 is the seventh Stage 11 portion for the
recorded module-signature scope: every ET_REL module carries a 320-byte
RSA-2048 PKCS#1 v1.5 + SHA-256 trailer, and the normal loader verifies it
before parsing, mapping, relocation, or execution, with no off switch. Five
tests plus dedicated unsigned/tampered release gates prove denial. M26 is the
eighth Stage 11 portion for the recorded KASLR scope: the kernel is a static
ET_DYN/PIE linked at virtual address 0 and relocated by Limine through
`PT_DYNAMIC` and the `.rela.dyn` `R_X86_64_RELATIVE` table, `kaslr: yes` makes
Limine choose a random base in the topmost 2 GiB, the runtime symbol table
rebases through the relocated `__kernel_start`, and the eight-slot module arena
is anchored plus or minus 512 MiB from the image. Six tests plus a static ELF
gate and a multi-log distinct-base gate prove the behavior. M27 is the ninth
Stage 11 portion for the recorded KPTI scope: ring 0 always runs on one full
kernel PML4, each process gets a minimal user root containing the lower-half
user mappings plus supervisor-only entry text, IDT, per-CPU metadata, IST
stacks, and scheduler stacks, and the entry/return assembly switches CR3 only
at the ring boundary. Six tests cover entry layout, user-root construction,
supervisor isolation, real ring-3 transitions, non-global HHDM mappings, and
the unchanged ABI. M28 is the tenth Stage 11 portion for the recorded PCID
scope: when CPUID reports both PCID and INVPCID, the kernel sets CR4.PCIDE on
every CPU, reserves PCID 0 for ring 0, allocates identifiers 1–4095 per
process, and publishes `root | pcid` as the user CR3; context teardown uses
INVPCID single-context invalidation before the identifier can be reused, and
full flushes use INVPCID all-context (including globals). CPUs missing either
feature keep the M27 untagged CR3/PGE-toggle path, and the six M28 tests run
both branches. M29 is the eleventh Stage 11 portion for the recorded
CET/shadow-stack scope: the kernel builds with `-fcf-protection=branch` and,
when CPUID reports CET-IBT, enables CR4.CET with `IA32_S_CET = ENDBR_EN` on
the BSP and every AP while deliberately keeping kernel shadow stacks disabled;
when CPUID reports CET-SS, every user process receives a private 16 KiB
shadow stack at `0x7000000000` with the architectural Write=0/Dirty=1/NX PTE
signature, initial PL3 SSP at the top, and `IA32_U_CET = CET_SHSTK_EN` with
WRSS disabled. Fork deep-copies the pages and resumes the child at the
parent's captured PLP3 SSP, the scheduler saves and restores the per-thread
SSP, user #CP terminates with status 149 and is accounted, and CPUs without
CET keep the unmodified path; the nine M29 tests exercise both branches plus
a software vector-21 exit path. M30 is the twelfth Stage 11 portion for the
recorded stack-canary rotation scope: the kernel TLS guard at `%fs:0x28` is
replaced at syscall entry and exit, user-origin interrupt entry and exit, the
initial ring-3 entry, and fork resume, where no live instrumented kernel frame
remains. The rotation helper carries no compiler canary and runs at ring-3
boundaries with interrupts disabled; supervisor-origin interrupts never
rotate. A newly created thread is seeded with a fresh guard, and a finished
thread's guard is retired under the scheduler lock before its slot can be
reused. Userland process canaries remain non-rotating, fork inherits the
parent guard, and the legacy global `__stack_chk_guard` stays fixed for older
global-guard modules. The five M30 tests cover a safe rotation/restore
roundtrip with a canary-instrumented probe, real ring-3 syscall transitions,
real ring-3 interrupt transitions, thread seed/retire/reseed lifecycle, and
the unchanged 71-call ABI. M31 is the thirteenth Stage 11 portion for the
recorded module-key lifecycle scope: the loader owns an eight-slot RSA-2048
public-key keyring, initialized with the compiled-in key-id-1 boot anchor.
Provisioning validates a 256-byte canonical modulus and its SHA-256
fingerprint, rejects id 0, duplicate ids, duplicate fingerprints, and any id
or fingerprint that was ever revoked, and serializes slot state with an
IRQ-safe spinlock. Rotation atomically makes the next trusted key usable and
the previous key permanently revoked; revocation releases no slot, so the id
and fingerprint stay reserved for the rest of the boot. Signature verification
acquires the trailer's key id from the keyring, distinguishes an unknown id
(`EINVAL`) from a revoked id (`EACCES`), and records success and failure
counters. Four new audit types cover provision, rotate, revoke, and denial, and
signature denials now record the trailer key id via
`kmod_signature_peek_key_id()`. The six M31 tests cover provisioning and all
rejection paths, two-key verification of the key-1 boot module and a
key-2-signed `/bin/m31module` fixture, payload and signature tampering,
rotation and old-key denial, permanent revocation and reuse denial, and the
unchanged 71-call ABI. The key-2 fixture is packed into the initramfs and is
not a Limine module. M32 is the fourteenth Stage 11 portion for the recorded
speculative-execution scope: the kernel compiles every indirect C branch
through one of fifteen register-specific retpoline thunks, and modules use
inline thunks. CPUID leaf 7 and IA32_ARCH_CAPABILITIES gate IBRS/IBPB, STIBP,
SSBD, MD_CLEAR, L1D_FLUSH, and TSX_CTRL; the kernel applies the per-CPU
control set on the BSP and every AP, issues IBPB when the scheduler switches
to a different process, executes VERW immediately before a ring-3 return when
the MDS/TAA policy requires it, and flushes L1D before VM entry when L1TF and
L1D_FLUSH apply. Unsupported hosts keep retpoline and record the documented
fallback. The six M32 tests cover detection/policy consistency, thunk shape
and call-site presence, control-bit writability and restoration, IBPB
accounting across a real ring-3 process switch, one buffer-clear decision per
ring-3 exit plus the VM-entry flush, and the unchanged 71-call ABI. M32 adds
no syscall, Limine module, or user program; its ring-3 workload reuses
`/bin/m30test`. M33 is the fifteenth Stage 11 portion for the recorded
forward-edge CFI scope: a typed target registry adds the interface dimension
that ENDBR64 cannot express. Every syscall handler is registered as
`CFI_TYPE_SYSCALL`; module init/exit and exports register as
`CFI_TYPE_MODULE_ENTRY` and `CFI_TYPE_MODULE_EXPORT` when their text range is
mapped and are removed before unmapping; live-patch replacements register as
`CFI_TYPE_LIVEPATCH`. A branch is allowed only when the runtime target is
canonical kernel/module text, still begins with ENDBR64, and is registered for
the type requested by the call site. Wrong-type, unregistered, out-of-range,
and invalid-argument targets are denied, counted by reason, and audited as
`AUDIT_TYPE_CFI_DENIED`. Five M33 tests cover registry semantics and audit,
all 71 syscall targets, both live-patch replacements, module init/export
registration plus unload removal, and the unchanged 71-call ABI. M33 adds no
syscall, Limine module, initramfs file, or user program. M34 is the sixteenth
Stage 11 portion for the recorded Secure Boot scope: the kernel samples
`SecureBoot` and `SetupMode` from the UEFI system table before paging
initialization, while firmware runtime services are still reachable, and
classifies the platform as unsupported, setup, inactive, active, or error.
The `secureboot=off|detect|require` boot policy defaults to `detect`;
`require` panics before any self-test or module load when firmware is not in
Secure Boot user mode, malformed tokens panic at boot, and repeated tokens
select the strictest policy. Active Secure Boot raises lockdown to
`INTEGRITY`. The probe uses a temporary identity-mapped low-4-GiB page table
with copied high-half entries and disables CR4.CET around the firmware call.
The M34 test-signed image enrolls a per-build self-signed certificate into
db, KEK, and PK through a small UEFI bootstrap, chainloads an Authenticode
signed Limine, and Limine enforces BLAKE2b-512 hashes on the kernel and all
16 modules. Six M34 tests cover token parsing, the 15-case policy matrix,
firmware state observation, audit records, the active-Secure-Boot lockdown
transition, and the unchanged 71-call ABI. M34 adds no syscall, Limine
module, initramfs file, or user program. M35 is the seventeenth Stage 11
portion for the recorded measured-boot scope: the kernel parses the ACPI TPM2
table, drives a TPM 2.0 CRB at the reported control address, sends
Startup/SelfTest, reads and extends PCRs with bounded polling, snapshots
Limine's TCG2 event log before reclaiming bootloader memory, replays the
SHA-256 chain for PCRs 8 and 9, and compares each with the TPM. A kernel
measurement log records the build ID, command line, Secure Boot state, and
five signed module trailer digests; it extends PCR 10 and reads it back.
`tpm=off|auto|require` defaults to `auto`; malformed tokens panic, repeated
tokens select the strictest, `off` disables all TPM use, `require` fails closed
without a usable CRB, and `auto` keeps a complete software chain when no TPM
exists. Seven M35 tests cover ACPI/CRB discovery, startup/self-test, PCR read
and event-log replay, the measurement log, deterministic non-idempotent
extends on hardware and software, policy evaluation/audit, and the unchanged
ABI. Swtpm-backed UEFI TCG and KVM cells prove PCR 8/9/10 matches; BIOS and
no-TPM UEFI cells prove the fallback. M35 adds no syscall, Limine module,
initramfs file, or user program. M36 is the eighteenth Stage 11 portion for the
recorded key-persistence scope: a fixed 608-byte canonical RSA-2048/SHA-256
certificate carries a 352-byte body (subject id, depth, validity window,
issuer/subject fingerprints, modulus) and a 256-byte PKCS#1 v1.5 signature.
Import accepts only a trusted issuer at depth 1 or 2, verifies the signature
over the body, matches the subject modulus and fingerprint, rejects cycles and
depth 3, and enforces a half-open monotonic-boot-second window. Expiry is
terminal: an expired key cannot be acquired, rotated from, revoked, or
resurrected, and the transition is audited. A checksummed 56-byte-header,
352-byte-record KFS store saves through fsync plus rename, loads only after
full size, checksum, record, duplicate, linkage, and live-keyring conflict
validation, and preserves revocation and expiry tombstones. Six M36 tests
cover certificate success and every rejection, chain depth and leaf-signed
module loading, the expiry boundary and terminal state, save/load persistence,
seven corrupt-store denials plus tombstone survival, and the unchanged
71-call ABI. The final keyring reports 2 trusted, 1 revoked, 1 expired, 3
certificates, chain depth 2, 2 saves, 1 load, and 7 rejected-store errors.
M36 adds no syscall, Limine module, or user program. M37 is the nineteenth
Stage 11 portion for the recorded exhaustive-instrumentation scope: every
kernel and module C translation unit builds with `-fstack-protector-all`,
`-finstrument-functions`, and `-fno-partial-inlining` in addition to the
existing ENDBR and retpoline policy. `tools/gen-functions.py` emits a sorted
3103-entry table into the reserved `.kfncov` section during the second link;
`instrumentation_init()` rebases the stored link-time addresses with the
runtime PIE bias, builds a 16384-slot exact address hash, and maintains
8192-bit per-CPU coverage bitmaps, entry/exit counters, a global unique
bitmap, and a 64-entry direct-mapped cache. A per-CPU re-entry guard makes the
compiler callback recursion-safe; 16 module slots register a hashed 2048-bit
coverage bitmap and the executable text range on load and remove it before
unmap. Seven M37 tests cover leaf canaries in real prologues, coverage growth
and uniqueness, key-subsystem coverage, callback recursion suppression,
per-CPU accounting, module coverage registration/unregistration, and the
unchanged 71-call ABI. The host audit gate checks every C function symbol in
the kernel and modules for ENDBR64 and a `%fs:0x28` canary load, with 14
documented bootstrap/rotation exceptions and zero ENDBR exceptions. All six
positive cells pass 302/302 at 78.8–79.9% runtime function coverage; the
release link has 2467 functions. M37 adds no syscall, Limine module,
initramfs file, or user program. M38 is the twentieth and final Stage 11
portion: `include/kernel/nospec.h` masks syscall-table and module-export
indices with a branchless `cmpq`/`sbbq` pair, `/bin/m38test` is an
initramfs-only CPL3 probe that must fault on a kernel read, and seven tests
cover user-root isolation, KPTI/PCID transitions, retpoline shape, exhaustive
mask behavior, dispatch accounting, the privileged-read denial, and
cache-timing calibration. The frozen self-test suite passes 309/309 in all
six positive cells; `tpm=require` still fails closed, and the release image
idles at the M38 banner. Stage 11 is **COMPLETE** for the recorded scope; the
suite is a regression harness, not a proof that transient-execution attacks
are blocked. M39 opens Stage 12: it reads Intel's IA32_BIOS_SIGN_ID revision
with the documented zero/CPUID.1/read sequence, records vendor/family/model/
stepping and per-CPU agreement, compares the revision with a small recorded
model-floor table, and enforces `microcode=off|warn|require` with audit types
44/45. Unknown models are `unknown`, never `patched`; `require` fails closed on
an unreadable signature, an unknown model, a missing or disagreeing AP, or a
below-floor revision. M39 brought the suite to 314 tests in all four ordinary
cells; two denial cells prove `unsupported` and `below-minimum` fail-closed behavior,
and a release `require` boot on the real host revision 0xf6 reaches the M39
banner. M39 does not load microcode or prove that a revision fixes a
vulnerability. M40 adds a 27-byte bounded `__rsb_fill` sequence and calls it on
every context switch, every ring-3 exit, and before VM entry, skipping only
when enhanced IBRS is active and `ARCH_CAP_RSBA` is clear; fills and skips are
counted per reason. It decodes `ARCH_CAP_BHI_NO` (bit 20) and CPUID.7.2:EDX
bit 4, attempts `BHI_DIS_S` only for an enumerated Intel control, requires
readback, and restores the prior value on failure. The suite is now 319 tests;
all five cells report `rsb policy=fill`, and BHI is honestly `not-affected` on
the AMD-family TCG model and `unsupported` on KVM and Skylake TCG. The
enhanced-IBRS/no-RSBA live skip path and a successful `BHI_DIS_S` write are
not reachable on the recording host or TCG; both gating paths are unit-tested
but no live cell claims them. M41 adds the initramfs-only `/bin/specprobe`
and a kernel harness that validates a packed 128-byte result record, including
its magic, version, mode, PID freshness, and FNV-1a checksum. The control mode
proves the Flush+Reload harness can see a known userspace line. On KVM the
unmasked Spectre-v1 model leaks 256/256 while the branchless masked model
leaks 0/256; the best-effort v2 BTB probe reports `inconclusive/no-signal`
because this host produces no signal. QEMU TCG has a timing split but no
speculation model, so v1/v2 report `inconclusive/no-speculation` and run no
model. The probe uses only its own userspace addresses and never receives or
scans a kernel address. M41 adds no syscall and keeps the ABI at 71 calls and
the Limine module count at 16. M42 completes Stage 12 and is the only milestone
that changes the ABI: calls 72 `spec_info` and 73 `spec_control` raise the live
maximum to 73 while every historical M24–M41 bound stays frozen at 71.
`spec_info` returns a fixed 192-byte snapshot to any process; `spec_control`
stores only the caller's SSBD policy, with AUTO/ON available to all and OFF
restricted to uid 0 and denied under confidentiality lockdown. The scheduler
applies the incoming policy before its IBPB decision, restores the kernel
default when leaving, inherits the policy across fork, and counts switches,
writes, applies, releases, restores, no-ops, skips, and denials. The M21 boot
policy raises lockdown to confidentiality, so the recorded cells exercise the
root OFF denial and preserve the stored ON policy; the pure policy helper covers
every uid/policy/lockdown combination. Mode 5 of `/bin/specprobe` exercises
ring-3 info/control, inheritance, invalid policy rejection, and non-root denial.
KVM reads `IA32_SPEC_CTRL` back across ON/OFF/AUTO and leave-process
transitions with two writes; TCG records skips because it does not model SSBD. The suite is now 328 tests;
M42 adds two syscalls, no Limine module, and keeps the module count at 16 and
`VFS_MAX_MOUNTS` at 32. Stage 12 is **COMPLETE** for the recorded scope; this is
not an attack-resistance proof.

M43 opens Stage 13 with a TPM 2.0 sealing layer over the M36 key-store format.
A random 256-bit data key encrypts the store with AES-256-GCM, the data key is
sealed to a PCR policy, and the 80-byte envelope header is authenticated as
GCM AAD. The default policy is PCR 7 and PCR 10 (`pcr7_10`); `pcr7` is a
documented narrower recovery policy. `keyseal=off|auto|require` defaults to
`auto`, while `require` fails closed on a missing TPM, a policy mismatch, an
authentication failure, or unavailable persistent storage. `auto` may fall
back to the M36 plaintext store, but reports `unsealed` and never counts a
fallback as sealed. Audit types 48/49 record state changes and denials. M43
keeps the ABI at 73, adds no syscall and no Limine module, and keeps the module
count at 16 and `VFS_MAX_MOUNTS` at 32. The suite is now 334 tests. The
recorded evidence includes four ordinary self-test cells, two swtpm self-test
cells, KVM/TCG two-boot seal/unseal cells, no-TPM fallback, `require` denial,
PCR-mismatch, and tag-tamper cells. Stage 13 is complete for the recorded scope.

M44 adds remote attestation to the same TPM 2.0 CRB driver and is the
Stage 13 milestone that changes the ABI: calls 74 `attest_quote` and 75
`attest_log` raise the live maximum to 75 while every historical M24–M41 bound
stays frozen at 71 and the M42/M43 bounds stay pinned at 73. A restricted
ECDSA P-256 signing key under the endorsement hierarchy, created with
TPM2_CreatePrimary, signs a caller-nonce quote over a bounded PCR selection.
`attest_quote` returns a versioned header, the AK public area and fingerprint,
the selected PCR values, the raw `TPMS_ATTEST`, and the raw `TPMT_SIGNATURE`;
`attest_log` pages the TCG2 event log and the kernel measurement log in bounded
chunks, with a zero-pointer zero-capacity query returning the total length.
Quote generation is serialized and audited as types 50/51. The
dependency-free Python host verifier checks the ECDSA P-256/SHA-256 signature,
the nonce, the quoted PCR digest, and replays both logs into the quoted PCRs.
M44 adds no Limine module and keeps the module count at 16; the initramfs gains
`/bin/attestprobe`. The suite is now 340 tests. The recorded evidence includes
four ordinary no-TPM cells, two swtpm self-test cells, host verifier success
plus replayed-nonce and altered-PCR rejection for both accelerators, AK
fingerprints, quote hashes, and two release cells at the M44 banner and ABI 75.
Stage 13 is complete for the recorded scope. A quote proves what the TPM signed
for the selected PCRs and nonce; it is not proof that the running kernel is
free of compromise.

M45 adds signed revocation distribution over the M36 keyring and raises the
live ABI to 76 with `revocation_apply`; the M24–M41 bounds stay frozen at 71,
M42/M43 at 73, and M44 at 75. A bounded bundle carries an 80-byte versioned
header (magic `KREVB001`, format version 1, signature algorithm 1, entry count,
monotonic serial, issuance metadata, issuer id, and a 32-byte issuer
fingerprint), 40-byte key-id/fingerprint entries, and a 256-byte RSA-2048
PKCS#1 v1.5 SHA-256 signature. The public revocation key is compiled in from a
per-build header and is separate from the M25 anchor. `revocation_boot()`
applies `/mnt/revocations.bundle` before module loading; the
`revocation=seed` variant ISO copies `/etc/revocations.bundle` only when the
destination is absent, so both boots of a two-boot cell use the same measured
image. The key store keeps its M36 header/records and appends a 56-byte
`MKREV001` trailer with the serial, tombstones, and a SHA-256 checksum; load
rejects rollback and a missing trailer when a nonzero serial is live.
`keyseal_persist_store()` re-seals generation + 1, and a persistence failure
rolls back the in-memory serial and every slot. Re-provisioning a revoked id or
the same key material under a fresh id returns `-UAPI_EEXIST`. The initramfs
gains `/bin/revocationctl`, `/bin/m45module`, and `/etc/revocations.bundle`;
the module count stays 16 and `VFS_MAX_MOUNTS` stays 32. The suite is now 345
tests. Evidence includes four ordinary 345/345 cells, KVM/TCG two-boot swtpm
seed/unseal cells with serial 1 applied and then replayed as stale, a no-bundle
cell with serial 0 and a successful module load, a 376-byte release bundle,
public-key fingerprints, and denial extracts. Stage 13 continued with M46,
M47, M48, M49, M50, M51, M52, M53, and M54. Revocation is file-based and permanent for the persisted keyring;
it is not an online service, transparency log, or recovery from a compromised
revocation key.

M46 adds external production Secure Boot key handling and keeps the ABI at 76.
The build compiles exactly one expected UEFI anchor certificate fingerprint
and subject; the kernel reads the firmware `db` variable under the image
security database GUID, walks `EFI_SIGNATURE_LIST` X.509 entries, skips the
16-byte `EFI_SIGNATURE_DATA` owner, and compares the DER SHA-256 with the
compiled value. It reports `anchor=production`, `anchor=test`, or
`anchor=unknown` separately from the compiled `kind`. `secureboot=production`
requires active Secure Boot and the compiled production anchor; `off`,
`detect`, and `require` retain their M34 behavior. `PROD_SB=1` requires
`SECUREBOOT_KEY_DIR` to contain an offline root, an intermediate, and a release
certificate, verifies the chain, rejects test-labelled subjects, compiles the
production anchor, and fails before emitting an image when material is missing.
`tools/make-prod-key-hierarchy.sh` generates a throwaway root/intermediate/
release/old hierarchy under `build/`; `tools/sign-boot-chain.sh` verifies the
chain, PE-signs Limine and the enrollment bootstrap with the release key,
keeps the independent KMODSIG1 module signatures, signs a chain manifest, and
emits PK/KEK/db enrollment payloads. The rotation image trusts both the old and
new release certificates while signing with the new key; the old-key image is
rejected once `db` contains only the new certificate. The suite is now 350
tests. Evidence includes four ordinary 350/350 cells, a test-anchor
`secureboot` cell, production-anchor boot and release cells, a test-chain
rejection panic, a two-certificate rotation boot, an old-key firmware
rejection, missing-key and test-anchor build-failure logs, public
fingerprints, chain manifests, and a tracked-file audit. Stage 13 continued with M47 through M54. M46 does not provide an automated operator
ceremony, HSM integration, firmware key management from the kernel, UEFI
revocation, or protection against a compromised build host.

M47 raises the ABI to 77 with atomic ELF64 `execve`. `user_exec_current()`
validates the image, stages a complete new address space, VMA set, stack, and
descriptor view in the live process slot, and commits only after every
allocation and copy succeeds. On success it publishes the new user thread,
closes `O_CLOEXEC` descriptors, destroys the old address space, updates the
per-CPU user CR3 and `IA32_PL3_SSP`, and rewrites the syscall frame; on any
failure the old image keeps its stack, descriptors, and VM state. The kernel
reads the exec file into a heap buffer and copies it into private pages, so
later writes to the backing file cannot change the running image. Vectors are
bounded to 16 argv and 16 env entries and 128 bytes per NUL-terminated string;
over-limit counts or strings return `-E2BIG`. Only regular `ET_EXEC` images
with at least one execute bit are accepted, including for uid 0; directories
and special files return `-EACCES`, malformed ELF, W^X, `PT_INTERP`, and
non-`ET_EXEC` images return `-ENOEXEC`, and bad user pointers return
`-EFAULT`. The suite is now 356 tests. Evidence includes four ordinary
356/356 cells, a test-anchor Secure Boot 356/356 cell, two release cells that
reach the M47 banner with ABI 77, six exec/ABI tests, fixture hashes, and a
balanced mapped/unmapped, page-allocation/free, and VFS open/close delta over
the M47 section. Stage 13 continued with M48, M49, M50, M51, M52, M53, and
M54. M47 does not claim
shebang or dynamic-linker support, `execveat`/`fexecve`, setuid transitions,
POSIX `ARG_MAX`, or exec from a multi-threaded process.

M48 raises the ABI to 82 with `sigaction` (78), `sigprocmask` (79),
`sigpending` (80), `kill` (81), and `sigreturn` (82). The kernel accepts the
bounded signal set 1–31 documented in `uapi/syscall.h`, stores dispositions,
blocked masks, and pending sets per process, and implements terminate, ignore,
stop, and continue default actions without core dumps. Asynchronous signals are
delivered at syscall and interrupt return; synchronous `SIGSEGV`, `SIGILL`,
`SIGFPE`, `SIGBUS`, and `SIGTRAP` faults are delivered from the CPL3 exception
path. A delivery builds a validated user frame carrying the interrupted
context, mask, and previous-frame link, places a restorer trampoline at the
fixed `0x610000` page, and enters the handler with the signal number in `rdi`;
the restorer invokes `sigreturn`, which rejects forged or stale frames by
active-frame pointer, magic, cookie, selector, and flags checks. `SIGKILL` and
`SIGSTOP` are uncatchable and unblockable. `waitpid` reports a signalled child
with `0x80000000 | signum`, distinct from `exit(128 + signum)`. `exec` resets
caught dispositions to default, preserves ignored dispositions, keeps the
blocked mask, clears pending deliveries, and rotates the frame cookie. `kill`
accepts same-uid targets or root and rejects invalid pids; process groups are
not implemented. The suite is now 363 tests. Evidence includes four ordinary
363/363 cells, a test-anchor Secure Boot 363/363 cell, two release cells that
reach the M48 banner with ABI 82, seven signal/ABI tests, `/bin/sigtest`
modes, a 200-iteration signal storm, wait-status checks, and balanced
mapped/unmapped, page-allocation/free, and VFS open/close deltas over the M48
section. M48 does not claim real-time signals, `siginfo`/`SA_SIGINFO`,
alternate stacks, `ptrace`, core dumps, process groups, terminal job control,
or full Linux signal semantics.

M49 raises the ABI to 85 with `clone` (83), `futex` (84), and
`set_tid_address` (85). One `user_process` becomes a thread group of up to
eight threads. The address space, VMAs, descriptor table, VFS root,
namespaces, credentials, signal dispositions, and group pending set stay
shared; the tid, scheduler slot, user stack, registers, FS base, blocked mask,
thread pending set, active signal frame, and CET shadow-stack window are per
thread. `clone` accepts only `CLONE_VM | CLONE_FS | CLONE_FILES |
CLONE_SIGHAND | CLONE_THREAD` plus optional `CLONE_SETTLS` and
`CLONE_CHILD_CLEARTID`, returns the child tid to the parent, and starts the
child at `rax = 0` on the supplied stack. A 64-entry futex table implements
aligned 32-bit wait/wake with publish-then-recheck ordering, nanosecond
timeouts, `-EAGAIN` value mismatches, `-EINTR`, and exit cleanup; a full table
or a ninth thread returns `-EAGAIN`. Non-leader exits leave the group alive,
the last exit completes it, and `waitpid` reports the leader's status. `fork`
and `execve` from a multi-threaded group return `-EAGAIN` without changing the
image. User threads are placed on an online CPU at creation and run under the
existing EEVDF policy; switches restore the per-thread FS base and PL3 SSP,
and shared mapping changes use the TLB shootdown path. The shootdown wait
unmasks interrupts when it entered from a user fault, so two CPUs that fault
at the same time acknowledge each other instead of both waiting with
interrupts disabled. A wait-loop yield that parks on idle marks the waiter so
the next idle-return pick prefers another runnable thread; this prevents a
polling `waitpid` from starving the process it waits for. The suite is now 370
tests. Evidence includes four
ordinary 370/370 cells, a test-anchor Secure Boot 370/370 cell, two release
cells that reach the M49 banner with ABI 85, seven thread/ABI tests,
`/bin/threadtest` modes, per-CPU clone counters, a 64-phase TLB stress, futex
wait/wake/timeout/mismatch statistics, and balanced mapped/unmapped,
page-allocation/free, and VFS open/close deltas over the M49 section. Stage 13
continued with M50 through M54. M49 does not claim a pthreads library, a full
TLS ABI, thread-directed signals, robust futexes, priority inheritance,
affinity masks, thread migration, load balancing, or a new scheduler.

M50 adds reference bind mounts and bounded overlays while keeping the ABI at
85 and `mount`/`umount` at 27/28. `MS_BIND` (4096) mounts a file or directory
source through the caller's namespace and root; the bind references the
source superblock and dentry tree instead of copying it, and `umount` removes
only the bind while open files keep their references. `MS_REC` (16384)
exposes nested source mounts through one shared-tree view. `MS_RDONLY` (1)
rejects writable opens, truncate, chmod, create, mkdir, unlink, rmdir, and
rename with `-EROFS` without changing the source mount. Bind cycles and
unbounded recursion return `-EINVAL`; a full mount table returns `-ENOSPC`.
The `overlay` type accepts one to four `lowerdir` entries, one `upperdir`, and
one `workdir` on tmpfs or KFS. Reads search the upper first and then the lowers
in configured order; readdir merges deterministically. A writable open or
truncate copies the file and missing parents into the upper layer before the
operation, and the lower layer is never modified. Unlink and rmdir create
`.wh.` whiteouts; `.wh..wh..opq` marks an opaque directory. Validation rejects
more than four lowers, an overlay used as a lower, an upper/work pair on
different superblocks or the same directory, and bind cycles. Overlay mounts
use a synthetic superblock and the existing 32-mount pool.

The suite is now 377 tests. Evidence includes four ordinary 377/377 cells, a
test-anchor Secure Boot 377/377 cell, two release cells that reach the M50
banner with ABI 85, seven mount/ABI tests, `/bin/mounttest` scenarios,
mount-table exhaustion, overlay layer/cycle/rejection checks, and exact-zero
mount, superblock, inode, dentry, and file deltas with unchanged reference
counts across the M50 section. Stage 13 continued with M51, M52, M53, and
M54. M50
does not claim full overlayfs semantics, metacopy, index directories, NFS
export, user xattrs, persistent upper layers across reboot, mount propagation,
`pivot_root`, remount, or complete container-root isolation.

M51 adds per-bridge ACPI `_PRT` routing and bounded interrupt affinity while
keeping the ABI at 85. Routes are keyed by bus, slot, function, and pin. A
bridge package is associated with its bus through `_BBN`, the root PCI HID
(`PNP0A03`/`PNP0A08`), or bus 0; link names resolve through the link device's
`_CRS` interrupt descriptor or `_UID`. `pci_legacy_route_info()` walks the
parent bridges, asks the bridge table first, then the root `_PRT`, then the
standard swizzle path, and records `bridge`, `root`, or `swizzle` as the
source. `acpi_pci_report_routes()` dumps every live route with bus, slot,
function, pin, GSI, link, and bridge. The live q35 topology exposes 128 root
routes and no bridge routes, so the bridge path in every cell is exercised by
a test-only AML fixture; live routing is restored after each fixture.

`irq_set_affinity()` and `irq_get_affinity()` operate on a routed legacy GSI.
The mask must be nonempty, contain only online CPUs, and fit
`KERNEL_MAX_CPUS`; the complete selected set is recorded and the lowest
selected CPU's APIC ID is programmed into the I/O APIC entry. Empty,
all-ones, offline, and out-of-range masks are rejected without changing the
recorded set or destination. `irq_set_msi_affinity()` and
`irq_get_msi_affinity()` apply the same selection to an MSI or MSI-X vector
bound at enable time; the device destination is updated for MSI, every MSI-X
table entry, or the IOMMU IRTE. There is no automatic balancing. Per-vector
total and per-CPU delivery counters prove that e1000 INTx traffic follows the
selected CPU and that e1000e MSI/MSI-X traffic follows the new destination.

The suite is now 383 tests. Evidence includes four ordinary 383/383 cells, a
test-anchor Secure Boot 383/383 cell, two release cells that reach the M51
banner with ABI 85, six IRQ/ACPI/ABI tests, live Q35 `_PRT` dumps, the
per-bridge and fallback AML fixtures, before/after per-CPU delivery counters,
MSI vector and IRTE state, and the MSI-X five-entry device-level update. Stage
13 continued with M52, M53, and M54. M51 does not claim automatic IRQ
balancing, IRQ isolation or nohz, GSI sharing, per-bridge hotplug `_PRT`
reparse, per-vector independent MSI-X affinity beyond the device-level update,
or IOMMU interrupt-remapping changes. The lowest selected CPU is a
deterministic policy, not a general affinity scheduler.

M52 adds a separate `COVERAGE=1` build while leaving the ordinary self-test
and release flags untouched. Every kernel and module C translation unit is
compiled with `-fsanitize-coverage=trace-pc` and `-g`; the sanitizer callback
is exported to modules only in that mode. `kernel/coverage.c` normalizes each
PC to `(range_id << 56) | (offset + 1)` against `__kernel_start` or a
registered module text range, records `(previous_pc, current_pc)` edges, and
keeps bounded four-way PC and edge tables per CPU with round-robin eviction.
Only a newly inserted edge reaches the hashed global unique-edge bitmap. The
callback is recursion-guarded and carries `no_sanitize_coverage` and
`no_instrument_function`; the host instrumentation audit lists it as a
documented canary exception.

The dump is a versioned, checksummed serial block. It reports the build id,
runtime base, range table, merged sorted PC and edge records in bounded chunks,
and both collector and dump loss counters. It runs at the end of the suite and
on the test-only `coverage.dump` request. `tools/coverage-report.py` verifies
the checksum and chunk sequence, recovers the trace-pc block universe from
call sites and direct conditional branches from the linked ELF, rebases kernel
and relocatable module offsets, symbolizes with `addr2line`, and writes a
Markdown report plus JSON. The JSON baseline gate compares total and
per-subsystem line and branch percentages with a configurable percentage-point
tolerance.

The suite is now 389 tests, with tests 384–389 for collection, edge
coalescing, dump validation, module range lifecycle, normalization, and the
unchanged 85-call ABI. The collector is inactive in ordinary builds and the
tests then assert zero counts. Coverage describes only the paths the recorded
self-test run executed. It is lossy by construction, the unique-edge bitmap is
a hashed estimate, and instrumentation is not timing-neutral. M52 does not
claim exhaustive path coverage, MC/DC, indirect-branch or call/return
coverage, user-space coverage, or test adequacy. The recorded KVM coverage
cell measures 18,126/23,622 lines (76.73%) and 7,601/31,331 branch outcomes
(24.26%) across the executed self-test paths, with 22,833 hit PCs, 36,734
recorded edges, and 434/3,127 lost PCs/edges. The 389/389 ordinary matrix and
the dedicated KVM coverage cell are recorded below; the coverage build is not
part of the release matrix.

M53 adds a separate `FUZZ=1` build that forces `SELFTEST=1` and `COVERAGE=1`,
links the M52 trace-pc collector, and packages the initramfs-only `/bin/fuzz`
driver plus `/etc/fuzz/corpus`. The ordinary, release, and coverage builds are
unchanged. The stable ABI remains at 85; the image adds no syscall and no
Limine module.

The kernel publishes one 4 KiB coverage view at `0x700000` only into the fuzz
driver process. It carries a magic, version, ABI, active flag, generation
counter, unique-edge estimate, a 16,384-bit hit bitmap, and a 64-record
first-seen edge ring. `fuzz_coverage_note_edge()` runs after the M52 collector
inserts a new global edge and publishes the record with release stores. The
view is read-only instrumentation: it has no syscall number, no write mapping,
and no module path.

The corpus container is bounded to 256 KiB, 256 entries, 512 bytes per input,
100,000 mutation inputs, and 32 mutation rounds. The deterministic 19-entry
seed
covers valid and invalid syscall tables, VFS paths, Ethernet/IPv4 and sockaddr
inputs, ELF headers, cpio archives, KFS superblocks, and boundary values; a
separate two-entry hang corpus provides the watchdog probe. The driver
replays parser seeds through the same ELF, cpio, KFS,
and network validators, executes bounded syscall/path/sockaddr/ELF/boundary
inputs, and mutates deterministically from the recorded seed. `MAP_FIXED` is
cleared for driver scratch mappings, and pointer-marked syscall arguments are
replaced with bounded scratch addresses. Retained inputs are emitted as
`[FUZZ] KEEP` serial records only when the view generation advances.

`tools/fuzz-run.py` re-packages the retained corpus into the initramfs for each
boot, merges `KEEP` records, records seed and checksum identity, enforces a
wall-clock budget and per-boot timeout, records crash and timeout triage, and
restarts from the saved corpus. `tools/make-fuzz-corpus.py` deterministically
generates and validates the seed and hang corpora. Triage minimization uses
deterministic byte-deletion delta debugging against the `CRSH` marker. The
host is the outer watchdog for a driver that stops responding; the in-kernel
TSC deadline is checked between inputs.

The suite is now 396 tests, with tests 390–396 for corpus replay, coverage
feedback, syscall bounds, parser seeds, watchdog timeout, crash triage, and the
unchanged 85-call ABI. M53 does not claim exhaustive or minimal coverage,
optimal scheduling, hardware or firmware fuzzing, signed-module mutation,
remote network service fuzzing, or that a clean campaign proves the absence of
bugs. Coverage is a hashed edge estimate from M52, the campaign is bounded by
the recorded corpus and budget, and the fuzz build is not part of the release
matrix. The recorded BIOS/KVM fuzz cell runs all 396 tests, reports
`[FUZZ] PARSER SUMMARY entries=19 mismatches=0`, `[FUZZ] DRIVER exit status=0`,
and `[FUZZ] BOOT exit status=0 parser_mismatches=0 abi=85 view=1`. No BIOS/TCG
or UEFI fuzz cell is claimed.

M54 adds calibrated-TSC performance probes and CI automation without changing
the stable ABI. `kernel/perf.c` owns a bounded probe store, phase timestamps,
cell identity, statistics, and deterministic serial reports;
`include/kernel/perf.h` is the API. TSC frequency comes from Limine, then the
recorded CPU frequency, then a documented 1 GHz fallback, and every record
names its source. Cell identity combines the normalized firmware (`bios`,
`uefi`, `sbi`, or `unknown`) with the CPUID hypervisor (`kvm`, `tcg`, `native`,
or `other`). Each probe reports min/median/p95/max nanoseconds and a sample
count; `[PERF] {...}` JSON lines use alphabetical keys and one `perf:`
aggregate follows the probe lines. Boot-to-idle and self-test duration are
single-sample phase records reported separately from the seven microbenchmarks
(`getpid` 32 samples, `fork` 8, futex 16, VFS 16, tmpfs 16, TCP 8, block 8).
The initramfs-only `/bin/perfprobe` helper measures getpid, fork+waitpid, and
futex wake in user space and writes a bounded TSC sample record to
`/perfprobe.out`, which the kernel validates and unlinks; VFS, tmpfs, loopback
TCP, and virtio-blk probes run in the kernel.

`tools/perf-budget.py` validates report schema, keys, sample counts, statistics
ordering, aggregate consistency, cell identity, and the versioned
`docs/perf-baseline.json`; missing baselines or cells fail closed (exit 1) and
an over-budget measurement exits 2. Effective limits are
`ceil(reference * (1 + tolerance))` with per-cell tolerances (KVM 0.25, TCG
0.5), and boot/self-test phases have their own budgets separate from
microbenchmarks. `docs/ci-contract.json` is the authoritative CI contract with
matching generated `include/kernel/ci_contract.h`; it pins seven jobs, the four
required push/PR checks (build, docs, tcg-matrix, coverage), per-job workflow
ownership, timeout, artifact names, fuzz smoke/full bounds, performance
paths/tolerance, and local parity. `.github/workflows/ci.yml` runs build,
docs, BIOS/UEFI TCG matrix, coverage, and evidence-hash jobs on hosted runners,
and runs KVM cells, the full fuzz campaign, and performance budgets only on
the self-hosted daily/manual `nightly-kvm` job when `/dev/kvm` is available; a
hosted push skips that job and is not KVM coverage.
`.github/workflows/nightly-fuzz.yml` runs the bounded hosted `fuzz-smoke`
campaign from the daily `17 3 * * *` cron and `workflow_dispatch`, not on
push/PR. `tools/ci-local.sh` and `make ci` reproduce the four required checks
locally, `tools/ci-local.sh nightly-fuzz` runs the scheduled campaign locally,
and CI uploads logs, coverage, fuzz corpus, and performance JSON artifacts.

The suite is now 403 tests, with tests 397–403 for getpid, fork+waitpid,
VFS/tmpfs, futex, deterministic report/budget paths, the CI contract, and the
unchanged 85-call ABI. M54 does not claim a universal performance guarantee,
hardware certification, absence of regressions outside the measured probes, or
continuous KVM coverage on hosted runners. Budgets are regression alarms for
the recorded tree and host cells, not benchmarks for other systems; the
synthetic over-budget failure demonstrates the gate, not a kernel regression.
The recorded four-cell self-test and release matrix, coverage and fuzz-smoke
cells, and cell-specific budgets are in `docs/evidence/stage1/m54-*`.

## Stage 1–11 roadmap

> Historical record. The current overview is the [roadmap](snapshot.md#roadmap).
> This section preserves the original Stage 1–11 target and completion text;
> Stage 12 is recorded in the gates and the [Stage 12 plan](../plans/stage12.md),
> and Stage 13 is complete for the recorded scope in the
> [Stage 13 plan](../plans/stage13.md).

The roadmap below is the target architecture in stages. Stage 1 M0, M1, M2,
M3, and M4 are complete; Stage 2 is complete; Stage 3 is complete as of M5;
Stage 4 is complete as of M6; Stage 5 is complete as of M7. Stage 6 is complete
as of M10: M8 delivers PCI, the driver core, MSI/MSI-X, DMA, virtio, and
display; M9 delivers bridge enumeration, BAR/resource assignment, ACPI INTx
routing, and allocator stress; M10 delivers PCIe native hotplug, VT-d
DMA/interrupt remapping, and AER recovery. Stage 7 is complete as of M11:
Ethernet, ARP, IPv4/IPv6, ICMP/ICMPv6, UDP, TCP, sockets, packet buffers,
checksums, loopback, virtio-net and e1000, DHCP/DNS clients, routing,
defensive parsing, and stress. Stage 8 is complete: M12 delivers loadable
modules, M13 delivers user, UTS, PID, mount, network, and IPC namespaces plus
SysV-style message queues, M14 delivers the per-CPU EEVDF scheduler, and M15
delivers per-CPU overwrite-ring tracing. M16 begins Stage 9 and M17 completes
its recorded filesystem-view scope. M18 completes Stage 10 for the recorded
Intel VT-x/EPT scope. M19 begins Stage 11 with live patching, audit, lockdown,
and hardening self-tests for the recorded scope, M20 exposes the audit ring
and lockdown policy to ring 3 with privilege checks and closes the seccomp
boundary above syscall 63, and M21 adds a boot-time lockdown parameter and a
persistent audit log with a privileged sync ABI. M22 adds bounded audit-log
rotation and a privileged streaming reader, M23 and M24 add compiler and TLS
per-CPU/per-task/userland/module stack canaries, M25 makes RSA-2048
PKCS#1 v1.5 + SHA-256 module signatures mandatory at the loader, M26
makes the kernel a relocated PIE with a randomized runtime base, M27 adds
kernel page-table isolation with minimal per-process user roots, M28 adds
PCID/INVPCID-gated address-space tagging, M29 adds supervisor CET-IBT and
per-process user shadow stacks, M30 adds per-transition kernel canary rotation,
and M31 adds an eight-slot module-signing keyring with provisioning, atomic
rotation, and permanent revocation. M32 adds retpoline indirect branches and
CPUID/MSR-gated IBRS/IBPB/STIBP/SSBD, TSX disable, VERW buffer clearing, and
L1TF VM-entry flushes. M33 adds typed forward-edge CFI, M34 Secure Boot
discovery and fail-closed policy, M35 TPM 2.0 measured boot, M36 certificate
chains and a persistent key store, M37 exhaustive function-entry
instrumentation, and M38 the consolidated side-channel regression suite.
Stage 11 is **COMPLETE** for the recorded scope.

| Stage | Scope | Status |
| --- | --- | --- |
| 1 M0 | Limine boot, high-half kernel, serial diagnostics, M0 tests | **COMPLETE** |
| 1 M1 | CPU controls, GDT/TSS/IST, IDT/exceptions, PIC masking, panic/unwinder/symbols, framebuffer | **COMPLETE** |
| 1 M2 | Physical memory, kernel-owned page tables, heap/slab | **COMPLETE** |
| 1 M3 | ACPI, LAPIC/I/O APIC/HPET, IRQ dispatch, LAPIC timer, monotonic clock | **COMPLETE** |
| 2 M4 | Application processors, per-CPU state, IPIs, SMP synchronization, preemptive scheduler | **COMPLETE** |
| 2 | Stage 2 overall (M3 + M4) | **COMPLETE** |
| 3 M5 | Ring 3, custom syscalls, ELF64 loader, separate init process | **COMPLETE** |
| 3 | Stage 3 overall (M5) | **COMPLETE** |
| 4 M6 | Per-process VMAs, demand/file-backed paging, COW fork, reclaim, swap | **COMPLETE** |
| 4 | Stage 4 overall (M6) | **COMPLETE** |
| 5 M7 | VFS, tmpfs/initramfs, block devices, persistent KFS with journal/fsck | **COMPLETE** |
| 5 | Stage 5 overall (M7) | **COMPLETE** |
| 6 M8 | PCI/ECAM, driver core, MSI/MSI-X, DMA, virtio, display | **COMPLETE** |
| 6 M9 | Bridge enumeration, BAR/resource assignment, ACPI `_PRT` INTx, allocator stress | **COMPLETE** |
| 6 M10 | PCIe native hotplug, VT-d DMA/interrupt remapping, PCIe AER recovery | **COMPLETE** |
| 6 | Stage 6 overall (M8 + M9 + M10) | **COMPLETE** |
| 7 M11 | Ethernet, ARP, IPv4/IPv6, ICMP/ICMPv6, UDP, TCP, sockets, DHCP/DNS, routing, e1000 | **COMPLETE** |
| 7 | Stage 7 overall (M11) | **COMPLETE** |
| 8 M12 | ET_REL loadable modules, relocations, versioned exports, metadata, lifecycle, W^X, guard pages, fault recovery | **COMPLETE** |
| 8 M13 | User, UTS, PID, mount, network, and IPC namespaces; `unshare`; uid/gid mapping; SysV-style message queues | **COMPLETE** |
| 8 M14 | Per-CPU EEVDF, weighted nice values, slices, virtual deadlines, eligibility/wakeup clamping, inspection, `schedset`/`schedget` | **COMPLETE** |
| 8 M15 | Per-CPU 64-record overwrite rings, monotonic sequence, TSC timestamps, scheduler/IRQ/syscall/module/user tracepoints, stats, `tracectl`/`traceread` | **COMPLETE** |
| 8 | Modules, namespaces, EEVDF, tracing | **COMPLETE** |
| 9 M16 | Container lifecycle, six-namespace composition, private root, capabilities, CPU/memory/I/O/PID limits, seccomp | **COMPLETE** |
| 9 M17 | Per-process chroot, rooted path operations, container rootfs seeding | **COMPLETE** |
| 9 | Containers | **COMPLETE** |
| 10 M18 | Intel VT-x/EPT, VMCS lifecycle, three 64-bit guests, isolation, host reclamation | **COMPLETE** |
| 10 | Virtualization (recorded Intel VT-x/EPT scope) | **COMPLETE** |
| 11 M19 | Five-byte entry live patches with apply/rollback and safety checks, 32-record audit ring, monotonic lockdown policy, image hardening self-tests | **COMPLETE** |
| 11 M20 | User-visible audit snapshot/read syscalls, public lockdown get and privileged monotonic set, privilege auditing, fail-closed seccomp above 63 | **COMPLETE** |
| 11 M21 | Boot-time lockdown command-line parameter applied before module loading, append-only persistent audit log with per-boot ids, privileged `audit_sync` syscall | **COMPLETE** |
| 11 M22 | Bounded audit-log rotation with three retained generations, boot-id discovery across retained files, privileged `audit_stream` reader | **COMPLETE** |
| 11 M23 | Compiler stack canaries with a global guard, fail-closed panic, and machine-code instrumentation checks | **COMPLETE** |
| 11 M24 | TLS per-CPU/per-task guards, FS-base rebinding, per-process userland guard, exercised module canary | **COMPLETE** |
| 11 M25 | Mandatory RSA-2048 PKCS#1 v1.5 + SHA-256 module-signature trailer, pre-parse loader enforcement, unsigned/tampered release gates | **COMPLETE** |
| 11 M26 | Static ET_DYN/PIE kernel relocated by Limine with KASLR, rebased runtime symbol table, plus-or-minus 512 MiB module arena, static and multi-log gates | **COMPLETE** |
| 11 M27 | Full kernel PML4 plus minimal per-process user roots, page-aligned entry text and IDT, CR3 switches confined to ring-3 entry/return assembly, non-global HHDM, transition accounting | **COMPLETE** |
| 11 M28 | PCID/INVPCID-gated tagging, per-process identifiers 1–4095 with PCID 0 for the kernel, tagged user CR3 publication, single-context invalidation before reuse, all-context flush, tested untagged fallback | **COMPLETE** |
| 11 M29 | Supervisor CET-IBT with kernel shadow stacks disabled, per-process user CET-SS shadow stacks with fork deep-copy and SSP restore, #CP accounting and status-149 termination, tested no-CET fallback and software vector-21 probe | **COMPLETE** |
| 11 M30 | Per-transition kernel TLS canary rotation at syscall, user-IRQ, initial-entry, and fork-resume boundaries, thread guard seed/retire lifecycle, safe rotation/restore probe, tested ring-3 transitions and unchanged ABI | **COMPLETE** |
| 11 M31 | Eight-slot RSA-2048 module-signing keyring with fingerprint-validated provisioning, atomic rotation, permanent per-boot revocation, reuse denial, verification accounting, key-lifecycle audit records, and a key-2-signed initramfs fixture | **COMPLETE** |
| 11 M32 | Retpoline indirect branches with fifteen thunks, CPUID/MSR-gated IBRS/IBPB/STIBP/SSBD, TSX disable, process-boundary IBPB, VERW buffer clearing before ring 3, L1TF L1D flush before VM entry, per-CPU controls, and tested KVM/TCG policies | **COMPLETE** |
| 11 M33 | Typed forward-edge CFI for syscall, module entry/export, and live-patch indirect targets with denied forged/mistyped/unregistered calls and audit records | **COMPLETE** |
| 11 M34 | UEFI Secure Boot discovery, fail-closed `secureboot=require` policy, test-signed Limine chain, and positive/negative QEMU evidence | **COMPLETE** |
| 11 M35 | ACPI TPM2/CRB measured boot, TPM2 startup/PCR read/extend, Limine TCG2 event-log replay, kernel measurement log and PCR 10, `tpm=off\|auto\|require` policy with software fallback | **COMPLETE** |
| 11 M36 | 608-byte certificate-chain import rooted at the M25 anchor, half-open monotonic validity windows with terminal expiry, checksummed KFS key store with save/load validation and revocation/expiry tombstones, leaf-signed module fixture | **COMPLETE** |
| 11 M37 | Exhaustive `-fstack-protector-all`/`-finstrument-functions` instrumentation, generated 3070-entry `.kfncov` table, PIE-bias address hash, per-CPU recursion-safe coverage, module text-range coverage registry, host ENDBR64/canary audit gate | **COMPLETE** |
| 11 M38 | Consolidated side-channel regression suite: user-root/KPTI/PCID transitions, retpoline shape, branchless `nospec` masks at syscall dispatch and module-export lookup, CPL3 kernel-read denial probe, cache-timing calibration, BIOS/UEFI TCG/KVM evidence, explicit non-proof limits | **COMPLETE** |
| 11 | Attack-resistance proof and exploit-regression suite | **NOT CLAIMED** |

### Stage 1 M2: physical memory, page tables, heap

Delivered:

- A 4 GiB physical frame allocator over the Limine memory map with explicit
  kernel-image, frame-0, ACPI, framebuffer, and non-usable reservations, plus
  deferred reclamation of bootloader memory after the boot snapshot and CR3
  switch.
- Kernel-owned 4-level page tables with HHDM/framebuffer mapping, kernel-image
  W^X/NX policy, a page-table walk/map/protect/unmap API, and unmapped guard
  pages below the main kernel stack and around the heap.
- A fixed 8 MiB first-fit heap with alignment and overflow checks, validation,
  accounting, exhaustion diagnostics, and stress tests, plus page-backed slab
  caches up to 2 KiB objects.
- Permission and fault tests for read-only, no-execute, supervisor-only, and
  unmapped pages, including real `#PF` probes for the stack and heap guards.

Gate evidence: `pmm.*`, `paging.*`, `heap.*`, and `slab.*` pass in all four
normal configurations (`m2-bios-tcg.log`, `m2-uefi-tcg.log`, `m2-bios-kvm.log`,
`m2-uefi-kvm.log`); `pmm.reclaim` proves the boot snapshot and a reclaimed
frame remain usable; the deliberate panic and release/idle runs are recorded
in `m2-panic-bios-tcg.log` and `m2-release-idle.log`. The exact artifacts,
hashes, and procedures are in
[`docs/evidence/stage1/m2-environment.txt`](../evidence/stage1/m2-environment.txt).

### Stage 1 M3: ACPI, APIC, timer

Delivered:

- Validated RSDP, RSDT/XSDT, FADT, MADT, and HPET discovery below 4 GiB, with
  exactly one FADT and MADT, at most one HPET, and up to 32 retained tables.
- A fixed three-page LAPIC/I/O APIC/HPET MMIO window, xAPIC enablement,
  exactly-one-I/O-APIC enforcement, and all I/O APIC redirections masked.
- An IRQ registry and dispatch path for vectors 32–254 with LAPIC EOI,
  spurious-vector accounting, and handlers for external interrupts.
- ACPI-PM-timer calibration of the LAPIC timer, a masked 100 Hz periodic
  timer, a monotonic 10 ms clock, real timer interrupt delivery, and a release
  idle path with the timer running.

Gate evidence: `acpi.*`, `apic.*`, `irq.registry`, and `timer.*` pass in all
four normal configurations (`m3-bios-tcg.log`, `m3-uefi-tcg.log`,
`m3-bios-kvm.log`, `m3-uefi-kvm.log`). The PIC remains masked, all I/O APIC
redirections read back masked, and the LAPIC timer is the only enabled
interrupt source. The deliberate panic and release/idle runs are recorded in
`m3-panic-bios-tcg.log` and `m3-release-idle.log`. The exact artifacts,
hashes, and procedures are in
[`docs/evidence/stage1/m3-environment.txt`](../evidence/stage1/m3-environment.txt).

### Stage 2: SMP and scheduling (M3 + M4; complete)

Delivered in M3: ACPI discovery, xAPIC and one I/O APIC, HPET initialization,
IRQ dispatch with LAPIC EOI, LAPIC timer calibration and 100 Hz periodic
interrupts, and a monotonic 10 ms clock.

Delivered in M4:

- Application-processor startup through the Limine MP response, per-CPU state
  addressed through `%gs:0`, per-CPU GDT/TSS/IST boot/idle stacks and guard
  pages, and x2APIC-disabled bring-up.
- Fixed reschedule, TLB, call, and ping IPI vectors; ICR serialization; an
  all-but-self TLB shootdown wired into page map/unmap/protect; synchronous and
  single-outstanding asynchronous cross-CPU calls.
- Spinlocks with IRQ-save variants, atomic helpers, CAS-based IRQ registration,
  and a console lock.
- A per-CPU round-robin scheduler with idle/boot/worker threads, pinned
  threads, early-boot context adoption, two-tick quanta, IRQ-exit preemption,
  and cross-CPU dispatch. M14 replaces the round-robin policy with EEVDF while
  retaining the same thread model, boot contexts, and IRQ-exit preemption.

Gate evidence: `smp.*` and `sched.*` pass in all four normal configurations
(`m4-bios-tcg.log`, `m4-uefi-tcg.log`, `m4-bios-kvm.log`,
`m4-uefi-kvm.log`); all four report `smp: detected=4 online=4` and
`sched: scheduler active on 4 CPUs`. The deliberate panic and release/idle
runs are recorded in `m4-panic-bios-tcg.log` and `m4-release-idle.log`. The
exact artifacts, hashes, per-CPU timer values, and procedures are in
[`docs/evidence/stage1/m4-environment.txt`](../evidence/stage1/m4-environment.txt).
The M4 tested behavior excluded device interrupts, multiple processes, and all
later-stage services; those were delivered by later milestones or remain
**PLANNED**.

### Stage 3: ring 3, syscalls, ELF, init (M5; complete)

Delivered in M5:

- A standalone userland in `user/`, built by its own Makefile against
  `uapi/syscall.h`, linked at `0x400000`, and installed as `/boot/init.elf`.
  It is not linked into the kernel and no user object or init symbol appears in
  `kernel.elf`.
- A Limine module request and a static 2 MiB module arena. Module images are
  copied before `pmm_reclaim_bootloader()`, so the init ELF survives bootloader
  reclamation without perturbing the frozen M2 heap accounting.
- ELF64 validation for `ET_EXEC`/`EM_X86_64`, at most 8 PT_LOAD segments, W^X
  rejection, range checks, and an entry-point check, plus a loader that maps
  zeroed user pages, applies RX/RW/NX permissions, builds a 16 KiB user stack
  with `argc`/`argv`, and tears every page down on exit.
- Ring-3 entry through the per-CPU GDT and TSS, an `iretq` frame with user
  CS/SS, and conditional `swapgs`; syscall entry through `syscall` with
  EFER.SCE, STAR, LSTAR, and FMASK, returning through `iretq`.
- A custom syscall table and ABI (`write`, `exit`, `getpid`, `yield`,
  `gettid`), negative `UAPI_E*` errors, per-call statistics, and a non-Linux
  register convention.
- Checked `copy_from_user`/`copy_to_user` helpers that validate every page and
  use SMAP `stac`/`clac`, with `-EFAULT` instead of a kernel fault on invalid
  pointers.
- One pinned init thread sharing the kernel PML4, a per-thread kernel stack
  used by both syscalls and interrupts, a wait-for-exit lifecycle, clean
  status-0 shutdown, and process-only termination for CPL3 faults.

Not delivered in Stage 3: per-process page tables, address-space switching,
KPTI, file descriptors beyond stdout/stderr, `fork`/`exec`/`waitpid`, signals,
and more than one process. Those remain future work.

Gate evidence: `elf.validate`, `elf.load`, `syscall.copy`, `syscall.table`,
and `user.init` pass in all four normal configurations (`m5-bios-tcg.log`,
`m5-uefi-tcg.log`, `m5-bios-kvm.log`, `m5-uefi-kvm.log`), 72/72. The ring-3
init prints three lines, receives `-EFAULT` for an unmapped pointer, performs
1,000 `getpid` calls and 10 yields, and exits 0 in every log. The deliberate
panic and release/idle runs are recorded in `m5-panic-bios-tcg.log` and
`m5-release-idle.log`; the supplementary CPL3 fault run is
`m5-user-fault-sanity.log`. The exact artifacts, hashes, userland layout, and
procedures are in
[`docs/evidence/stage1/m5-environment.txt`](../evidence/stage1/m5-environment.txt).

### Stage 4: VMAs, COW, reclaim, swap (M6; complete)

Delivered in M6:

- Per-process PML4s with a shared kernel high half, CR3 switching in the
  scheduler, process-bound user threads, and page-table hierarchy teardown.
- VMA tracking, `mmap`/`munmap`/`mprotect`, anonymous and file-backed
  mappings, automatic placement, demand-zero paging, and a demand-paged user
  stack.
- A `memfd`-backed page cache with shared/private mappings, COW private
  mappings, writeback, and descriptor inheritance across `fork`.
- COW `fork`, `waitpid`, a 16-entry process table, and checked user copies that
  resolve through the target process's page tables.
- Managed page descriptors, clock reclaim with reference bits, reverse
  physical lookup, dirty file writeback, pressure reclaim at a low watermark,
  and an ATA PIO swap device with swap-out/swap-in and a RAM fallback.
- Ten M6 tests plus the separate `m6test.elf` ring-3 program.

Limits: static pools (64 VMAs/process, 16 processes, 16 files, 128 cache
pages/file, 8,192 managed pages, 4,095 swap slots), one clock policy, no
`exec`/signals/threads, `memfd` only, user pinned to the BSP, and no KPTI.

Gate evidence: `vm.address_space`, `vm.vma`, `vm.demand`, `vm.file_mapping`,
`vm.cow_fork`, `vm.reclaim_swap`, `vm.pressure`, `swap.device`,
`syscall.m6_table`, and `user.m6_program` pass in all four normal
configurations (`m6-bios-tcg.log`, `m6-uefi-tcg.log`, `m6-bios-kvm.log`,
`m6-uefi-kvm.log`), 82/82. The deliberate panic and release/idle runs are
recorded in `m6-panic-bios-tcg.log` and `m6-release-idle.log`. The exact
artifacts, hashes, VM/swap diagnostics, and procedures are in
[`docs/evidence/stage1/m6-environment.txt`](../evidence/stage1/m6-environment.txt).

### Stage 5: VFS and filesystems (M7; complete)

Delivered in M7:

- A VFS object model (superblock, inode, dentry, file) with static pools, an
  IRQ-safe lock, absolute-path resolution, a dentry cache, mount traversal,
  permission checks, and root-only `chmod`.
- A tmpfs root and mountable tmpfs instances, plus initramfs unpacking from a
  reproducible newc cpio Limine module.
- A block-device layer over ATA primary master/slave and two RAM devices, with
  named lookup, range validation, and 512-byte sectors.
- KFS, a persistent filesystem with 4 KiB blocks, dual superblocks, block and
  inode bitmaps, 12 direct plus one single-indirect block per inode, a
  32-block redo journal with checksummed descriptor/data/commit records,
  mount-time replay, and an fsck that repairs bitmap, inode, directory, and
  link-count mismatches.
- Growable page-cache-backed regular files with `read`/`write`/`lseek`,
  truncate, `fsync`, shared `mmap`, and VFS integration into the existing VM
  reclaim path.
- Fourteen new syscalls (`open` through `umount`), a ring-3 `m7test.elf`, and
  14 in-kernel M7 tests.

Limits: absolute paths only, no cwd/symlinks/hard links/device nodes, no
cross-superblock rename, no background writeback, 512 KiB and 16 concurrent
cached files, a four-instance tmpfs pool/256 nodes, 4,096 KFS blocks/256
inodes, and
polling PIO block I/O. See [Partial / limited](limitations.md#partial--limited).

Gate evidence: `block.device`, `vfs.root`, `vfs.path`, `vfs.file_io`,
`vfs.rename_unlink`, `vfs.permissions`, `vfs.mount`, `vfs.page_cache`,
`kfs.format`, `kfs.persistence`, `kfs.recovery`, `kfs.fsck`,
`syscall.m7_table`, and `user.m7_program` pass in all four normal
configurations (`m7-bios-tcg.log`, `m7-uefi-tcg.log`, `m7-bios-kvm.log`,
`m7-uefi-kvm.log`), 96/96. The deliberate panic run is
`m7-panic-bios-tcg.log`. The same release KFS image boots twice, reporting
`kfs: persistent counter=1` then `=2` with a clean fsck both times, in
`m7-release-boot1.log` and `m7-release-boot2.log`. The exact artifacts,
hashes, KFS image hash, section layout, and procedures are in
[`docs/evidence/stage1/m7-environment.txt`](../evidence/stage1/m7-environment.txt).

### Stage 6: PCI and device drivers (M10; complete)

Delivered in M8:

- PCI enumeration over ACPI MCFG ECAM with legacy CF8/CFC fallback, BAR
  discovery and sizing, a 128 MiB uncached/NX MMIO window, and class/vendor
  lookup.
- A static driver registry with match/probe/remove, bind/unbind, and clean
  rebind; an IRQ vector allocator; MSI and MSI-X programming to the LAPIC.
- A coherent DMA allocator over physically contiguous frames.
- Legacy and modern virtio PCI transports, virtio-blk (`vda`/`vdb`),
  virtio-net raw frames, and modern virtio-input, plus a PCI class-`0x03`
  framebuffer display driver.
- Twelve in-kernel tests and a release path that prefers virtio-blk `vda`
  with an `ata1` fallback.

Delivered in M9:

- Recursive type-1 bridge enumeration with parent-bridge tracking, bridge
  bus/window decode, and a flat fallback for unreached buses.
- Static BAR/resource assignment and relocation over fixed I/O,
  non-prefetchable MMIO, and prefetchable MMIO pools, including 64-bit
  prefetchable BARs, subtree rebuilds, and bridge-window tightening.
- A root DSDT/SSDT `_PRT`/`PRTA` parser with `_CRS`/`_UID` GSI-link
  resolution, standard PCI bridge swizzling, and I/O APIC redirection
  programming for legacy INTx.
- Exact-size DMA free validation and IRQ/DMA allocator stress.

Delivered in M10:

- Intel VT-d discovery through DMAR/DRHD, a 256-bus root table, per-bus
  context tables, an identity domain over `0–4 GiB`, eight restricted 4 KiB
  domains, a 256-entry queued-invalidation ring, and polled fault reporting.
- VT-d interrupt remapping with a 256-entry IRT; MSI/MSI-X programming is
  IRTE-aware and existing virtio MSI-X paths deliver remapped interrupts.
- PCIe capability walking, native slot hotplug with power-controller
  removal/addition, targeted rescan, resource assignment, and driver binding.
- PCIe AER capability/severity discovery, correctable and uncorrectable status
  reporting, and recovery through status clear, secondary bus reset, rescan,
  and rebind.

Gate evidence: the M10 tests `iommu.dmar`, `iommu.dma`, `iommu.fault`,
`iommu.ir`, `pci.hotplug`, `pci.hotplug_add`, `pci.aer`, and `pci.aer_recover`
pass with the retained M0–M9 suite in all four normal configurations
(`m10-bios-tcg.log`, `m10-uefi-tcg.log`, `m10-bios-kvm.log`,
`m10-uefi-kvm.log`), 122/122. The deliberate panic run is
`m10-panic-bios-tcg.log`; the release virtio-blk image boots twice, reporting
`kfs: persistent counter=1` then `=2` with a clean fsck both times, in
`m10-release-boot1.log` and `m10-release-boot2.log`, and
`m10-framebuffer.png` records the M10 idle banner on the framebuffer. The exact
artifacts, hashes, image hash, section layout, and procedures are in
[`docs/evidence/stage1/m10-environment.txt`](../evidence/stage1/m10-environment.txt).

Stage 6 is complete for the requested device scope. Non-gate enhancements
remain documented as limitations rather than planned stage work: ACPI PCI
hotplug, dynamic resource rebalancing, per-bridge `_PRT` tables, GSI sharing,
interrupt affinity, streaming DMA/scatter-gather, additional drivers beyond
QEMU virtio, a block request queue, and virtio-gpu.

### Stage 7: networking (M11; complete)

Delivered in M11:

- Ethernet framing with one optional 802.1Q tag, ARP request/reply and a
  16-entry cache, IPv4 and IPv6 parsing, ICMP/ICMPv6 echo, UDP, and TCP.
- A fixed packet-buffer pool, software checksums, IPv4/IPv6 pseudo-header
  helpers, loopback, and routing with longest-prefix lookup.
- A socket layer with IPv4/IPv6 stream and datagram sockets, bind, connect,
  listen, accept, sendto, recvfrom, send, recv, close, ephemeral ports, and
  bounded polling.
- A polled e1000 82540EM driver, reuse of the M8 virtio-net transport, DHCP
  client, A/AAAA DNS client, and host-forwarded server paths.
- Syscalls 29–37, a ring-3 `m11test.elf`, deterministic frame fuzzing, and
  socket/TCP stress.

Gate evidence: the M11 tests `net.pbuf`, `net.checksum`, `net.stack`,
`net.loopback`, `net.ipv6`, `net.fuzz`, `net.dhcp`, `net.routing`,
`net.live_sockets`, `net.dns`, `net.hostfwd`, `net.stress`,
`syscall.m11_table`, and `user.m11_program` pass with the retained M0–M10
suite in all four normal configurations (`m11-bios-tcg.log`,
`m11-uefi-tcg.log`, `m11-bios-kvm.log`, `m11-uefi-kvm.log`), 136/136. The
deliberate panic run is `m11-panic-bios-tcg.log`; the release virtio-blk image
boots twice, reporting `kfs: persistent counter=1` then `=2` with a clean fsck
both times, in `m11-release-boot1.log` and `m11-release-boot2.log`, and
`m11-framebuffer.png` records the M11 network idle banner on the framebuffer.
The host peer logs (`m11-peer-*.log`) record the TCP/UDP echo, DNS answers,
and host-forwarded probes. The exact artifacts, hashes, image hash, section
layout, and procedures are in
[`docs/evidence/stage1/m11-environment.txt`](../evidence/stage1/m11-environment.txt).

Stage 7 is complete for the M11 scope. Non-gate enhancements remain documented
as limitations: TCP RTT estimation, out-of-order reassembly, SACK, and
congestion control; IPv4 and IPv6 fragmentation/reassembly; IPv6 neighbor
discovery; dynamic routing; socket options and select/poll/epoll; raw sockets;
DHCP renew/release/server; DNS caching/TCP fallback; additional NIC drivers;
checksum offload; and firewall/NAT/bridging.

### Stage 8: modules, namespaces, EEVDF, tracing

Stage 8 is **COMPLETE**. M12 delivers the loadable-module milestone, M13
the namespace/SysV-queue milestone, M14 the EEVDF scheduler milestone, and M15
the tracing milestone.

Delivered in M12:

- An ET_REL loader for x86-64 modules with ELF/header/section/symbol/relocation
  validation and `.kmod_info` metadata (`magic 0x444f4d4b`, ABI 1, export
  version 1).
- Ten relocation types, an explicit five-function versioned kernel export
  table, and up to 16 module-defined exported functions resolved by name.
- Eight 4 MiB slots in a KASLR-aware arena anchored 512 MiB above or below the
  image with an unmapped guard page at each
  slot base, a 1,022-page module cap, RX/RW-NX/R-NX per-section permissions,
  and R/NX metadata.
- `kmod_init`/`kmod_exit` lifecycle, reference counting with `-EBUSY`, clean
  unload/unmap, statistics, and per-module reports.
- Guarded module init, exit, and call frames with ring-0 exception recovery, so
  a module fault becomes `-EFAULT` and a forced unload instead of a panic.
- Five separate ET_REL test modules and nine new in-kernel tests.

Delivered in M13:

- A refcounted namespace core with permanent initial user, UTS, PID, mount,
  network, and IPC namespaces and per-process `nsproxy` objects.
- All six namespace types: identity/single-id user mapping, UTS hostname and
  domain isolation, four-level PID namespaces with pending namespaces and
  per-namespace PID maps, per-namespace mount tables over shared refcounted
  superblocks, per-namespace loopback/device/route/socket filtering, and
  namespace-scoped keys and qids.
- `unshare` for each type and all six together, with Linux-style flag names
  using the kernel's own values, plus UID/GID credentials and mapped-ID
  enforcement.
- SysV-style message queues (`msgget`, `msgsnd`, `msgrcv`, `msgctl`) with
  `IPC_CREAT`/`IPC_EXCL`/`IPC_PRIVATE`, type selection, `IPC_STAT`,
  `IPC_RMID`, `IPC_NOWAIT`, `MSG_NOERROR`, and namespace teardown.
- Fifteen new syscalls (38–52), a ring-3 `m13test.elf` program, and nine new
  in-kernel tests.

Delivered in M14:

- A per-CPU EEVDF run queue with weighted virtual runtimes, virtual deadlines,
  monotonic `min_vruntime`, eligibility, and wakeup clamping.
- Linux nice weights (−20..19), requested slices of 1–100 ms with a 20 ms
  default, tick-based virtual-time accounting, slice expiry, and deadline
  preemption.
- Scheduler inspection APIs, per-thread slice-expiration accounting, `fork`
  inheritance, and the self-only `schedset`/`schedget` syscalls (53–54).
- Live equal-weight, weighted, and slice-latency windows, eight new in-kernel
  tests, and a sixth ring-3 program, `m14test.elf`.

Delivered in M15:

- Per-CPU 64-record overwrite rings with global monotonic sequence numbers,
  TSC timestamps, one global IRQ-safe spinlock, and a default-disabled policy
  with a forced boot-ready marker.
- Six categories and scheduler, IRQ, syscall, module, and user tracepoints,
  aggregate/per-CPU statistics, clear/read accounting, and a final diagnostic
  report.
- The ring-3 `tracectl`/`traceread` syscalls (55–56), ten new in-kernel tests,
  and a seventh ring-3 program, `m15test.elf`, installed as the thirteenth
  Limine module.

M13 gate evidence: `ns.init`, `ns.uts`, `ns.user`, `ns.pid`, `ns.mount`,
`ns.net`, `ipc.queues`, `syscall.m13_table`, and `user.m13_program` pass with
the retained M0–M12 suite in all four normal configurations
(`m13-bios-tcg.log`, `m13-uefi-tcg.log`, `m13-bios-kvm.log`,
`m13-uefi-kvm.log`), 154/154. The deliberate panic run is
`m13-panic-bios-tcg.log`; the release virtio-blk image boots twice, reporting
`kfs: persistent counter=1` then `=2` with a clean fsck both times and loading
`m12sample`, in `m13-release-boot1.log` and `m13-release-boot2.log`; and
`m13-framebuffer.png` records the namespace/IPC banner on the framebuffer. The
exact artifacts, hashes, namespace layouts, image hash, and procedures are in
[`docs/evidence/stage1/m13-environment.txt`](../evidence/stage1/m13-environment.txt).

M14 gate evidence: `sched.eevdf_policy`, `sched.eevdf_order`,
`sched.eevdf_attrs`, `sched.eevdf_fair`, `sched.eevdf_weighted`,
`sched.eevdf_latency`, `syscall.m14_table`, and `user.m14_program` pass with
the retained M0–M13 suite in all four normal configurations
(`m14-bios-tcg.log`, `m14-uefi-tcg.log`, `m14-bios-kvm.log`,
`m14-uefi-kvm.log`), 162/162. The deliberate panic run is
`m14-panic-bios-tcg.log`; the release virtio-blk image boots twice, reporting
`kfs: persistent counter=1` then `=2` with a clean fsck both times and loading
`m12sample`, in `m14-release-boot1.log` and `m14-release-boot2.log`; and
`m14-framebuffer.png` records the EEVDF startup and idle banner. The exact
artifacts, hashes, scheduler measurements, image hash, and procedures are in
[`docs/evidence/stage1/m14-environment.txt`](../evidence/stage1/m14-environment.txt).

M15 gate evidence: `trace.core`, `trace.ring`, `trace.control`,
`trace.sched`, `trace.irq`, `trace.syscall`, `trace.kmod`, `trace.overhead`,
`syscall.m15_table`, and `user.m15_program` pass with the retained M0–M14
suite in all four normal configurations (`m15-bios-tcg.log`,
`m15-uefi-tcg.log`, `m15-bios-kvm.log`, `m15-uefi-kvm.log`), 172/172. The
deliberate panic run is `m15-panic-bios-tcg.log`; the release virtio-blk image
boots twice, reporting `kfs: persistent counter=1` then `=2` with a clean fsck
both times, loading `m12sample`, and reporting only the boot trace marker with
tracing disabled, in `m15-release-boot1.log` and `m15-release-boot2.log`; and
`m15-framebuffer.png` records the trace report and `tracing ready, idling`
banner. The exact artifacts, hashes, tracing design/ABI, measurements, image
hash, and procedures are in
[`docs/evidence/stage1/m15-environment.txt`](../evidence/stage1/m15-environment.txt).

Stage 8 exit evidence is complete: the M15 matrix, deliberate panic, two-boot
release persistence, framebuffer capture, ABI freeze, separation checks, and
tracing overhead/record evidence all pass. EEVDF fairness, weighted CPU share,
and slice latency are measured and claimed. Namespace isolation is claimed for
the six documented scopes.

### Stage 9: containers (M16–M17; complete)

M16 delivers the container core:

- A container lifecycle API (`container_create`/`enter`/`info`/`limits`/
  `destroy`) and isolation tests, including host-path and parent-traversal
  escape attempts.
- Six-namespace composition, cgroup-style CPU/memory/I/O/PID limits, capability
  checks, seccomp-like filtering, and a private tmpfs mount root with no host
  mounts.

M17 delivers the filesystem view:

- A per-process chroot root with anchored absolute-path resolution and a
  depth-clamped `..`, inherited across fork, cleared on container switch, and
  released at teardown.
- One-shot container rootfs seeding from a bounded newc cpio image, with
  directories and regular files, rejection of escapes and unsupported entries,
  and owner/`CAP_SYS_ADMIN` access.

Exit evidence: a container runs an isolated workload with enforced limits and
no host-visible escape, plus negative tests for capability and namespace
violations. The M16 ring-3 workload covers isolation, quota, capability, and
seccomp; the M17 ring-3 workload covers the private rootfs seed, chroot
inheritance, rooted path operations, and denial paths. Stage 9 is complete for
the recorded scope. It is not an overlay or layered-image runtime and does not
provide `pivot_root`, bind mounts, whiteouts, or an OCI runtime.

### Stage 10: virtualization (M18; complete for the recorded Intel VT-x/EPT scope)

M18 delivers:

- Intel VT-x/EPT detection and enablement. VMXON requires CR0/CR4 fixed-bit
  adjustment; unsupported hardware reports its capability set and returns
  `-ENODEV` without modifying either control register.
- A 4 KiB VMCS with the CPU's revision, VMclear/VMptrld, the required
  pin-based/primary/secondary/exit/entry controls, full guest and host state,
  and IA-32e entry with EFER loading.
- A four-level write-back EPT over eight identity 4 KiB guest pages, plus
  identity guest page tables. The guest linear `0x100000` mapping is
  intentionally absent from the EPT and produces the isolation exit.
- Three tiny 64-bit guests launched by VMLAUNCH: HLT (exit 12), EPT
  violation (exit 48, read qualification, GPA `0x100000`), and VMCALL (exit
  18). The assembly trampoline distinguishes VMfailValid (VM-instruction
  error), VMfailInvalid (CF), and a real exit.
- Per-run frame tracking and release of the VMCS, EPT tables, guest page
  tables, code, stack, and spare pages; VMX is disabled and CR0/CR4 restored
  after each run unless the caller already owned VMX. PMM free/allocated
  counts are unchanged across a run.
- Seven tests (187–193) and four-configuration evidence. VMX executes under
  KVM with `-cpu host`; TCG exposes no VMX and tests the clean unsupported
  path.

Exit evidence: three minimal guests enter and exit correctly, the EPT guest
cannot reach an unmapped GPA, host frames are reclaimed, and the full matrix,
panic, release-persistence, and framebuffer gates pass. This completes Stage
10 for the recorded Intel VT-x/EPT scope. It does not include AMD-V/NPT, a
device model, guest firmware/OS boot, vCPU scheduling, nested virtualization,
or passthrough.

### Stage 11: live patching, audit, lockdown, user-visible policy, stack canaries, and KASLR

M19 delivers the first Stage 11 portion for the recorded scope:

- Live patching with registration, atomic apply, rollback, AP quiescence,
  original/installed-byte validation, and audit records. The implementation
  targets a five-byte architectural NOP sled at a function entry and is not
  an ftrace-style general patch framework.
- A fixed 32-record audit overwrite ring, a monotonic lockdown policy with
  module-load and live-patch enforcement points, and an image-wide hardening
  self-test over the existing W^X/NX, CR0.WP, SMEP, SMAP, and guard-page
  mechanisms.

M20 adds the recorded user-visible policy interface:

- Four syscalls (`audit_info` 66, `audit_read` 67, `lockdown_get` 68,
  `lockdown_set` 69) expose the audit snapshot/read path and the monotonic
  lockdown policy to ring 3. Audit info/read and lockdown set require the
  initial user namespace plus `CAP_SYS_ADMIN`; lockdown get is public.
  Rejected privileged lockdown writes emit
  `AUDIT_TYPE_LOCKDOWN_PRIVILEGE`.
- The M16 two-word seccomp mask now fails closed for syscall numbers at or
  above 64 once a filter is active, so the new ABI stays inside the
  containment boundary without changing the filter ABI.
- A tenth userland program, `m20test.elf`, runs the snapshot/read/get/set/
  downgrade/invalid-level workload and a new-user-namespace privilege probe.

M21 adds the recorded boot-lockdown and persistent-audit portion:

- A boot-time `lockdown=` command-line parameter (also numeric 0/1/2) applied
  once after `lockdown_init()` and before any module load. Multiple tokens
  take the maximum; invalid tokens return `-EINVAL` without changing policy;
  application emits `AUDIT_TYPE_LOCKDOWN_BOOT`.
- An append-only KFS audit log at `/mnt/audit.log` with a 40-byte `KAUDIT10`
  header, 48-byte entries, per-boot ids, idempotent sync, and error/dropped
  accounting; the privileged `audit_sync` syscall (70) flushes it. The
  seccomp fail-closed rule covers the new number without changing the mask
  ABI.
- The existing `m20test.elf` gains an `audit_sync` denial probe in its
  new-user-namespace child; no new module or user program is added.

M22 adds the recorded audit-rotation and streaming portion:

- A bounded persistent-log policy: rotate before an append exceeds 16,384
  bytes, retain three older generations (`.1`–`.3`), count retired records,
  and discover the next boot id across the active file and all generations.
- A privileged `audit_stream` syscall (71) that walks the retained chain
  oldest-first and copies one entry per call; sync and stream share an atomic
  guard. The KFS partial-write path no longer truncates the tail, so the
  header rewrite after appending is safe.

M23 adds the recorded compiler stack-canary portion:

- Kernel and module objects build with `-fstack-protector-strong` and a
  global-symbol guard; one 64-bit `__stack_chk_guard` is installed as the
  first statement of `kmain()` from RDRAND or a TSC/address fallback, with a
  zero low byte, and is never rotated.
- A corrupted canary calls `__stack_chk_fail` and panics fail-closed with the
  failing return address and failure count. `__stack_chk_guard` and
  `__stack_chk_fail` are module exports (loader `exports=7`), so instrumented
  modules can resolve them.
- The M23 tests verify the guard and a compiler-emitted check; a separate
  deliberate-overflow build proves the panic path end to end without adding a
  boot parameter. The sample modules contain no instrumented function, so no
  module canary is claimed as exercised.

M24 adds the recorded TLS per-CPU/per-task/userland/module portion:

- Kernel and module objects build with `-fstack-protector-strong
  -mstack-protector-guard=tls -mstack-protector-guard-reg=fs` and read the
  guard through `%fs:0x28`. Every possible CPU has a boot guard in
  `struct percpu`, and the BSP rebinds its FS base after `boot_snapshot()`;
  AP entry loads its FS base from `struct ap_bootstrap`, and `gdt_load`
  preserves the base across segment reloads.
- Every scheduler thread has a canary, and the scheduler binds
  `MSR_IA32_FS_BASE` to it immediately before `context_switch()`. A failure
  tail-jumps through the assembly `__stack_chk_fail` to the fail-closed panic,
  preserving the real caller and adding `module=<name>` ownership through the
  lock-free `kmod_name_for_address()`.
- User programs build against a global guard at fixed user VA `0x600000`; the
  loader seeds a per-process canary, maps the page read-only, and forked
  children inherit it. `m20test.elf` forks a deliberate overflow child whose
  exit status is `0x5a`.
- `m12sample` adds `kmod_stack_probe`, `kmod_stack_guard`, and
  `kmod_canary_overflow`; the five M24 tests cover per-CPU guards, per-task
  canaries, module instrumentation/ownership, the unchanged 71-call ABI, and
  the ring-3 program. The module-canary panic build proves the module epilogue
  end to end. The self-test uses the selftest-only loader entry because M19
  intentionally leaves lockdown at `CONFIDENTIALITY`; normal boot loading
  still enforces lockdown.

M25 adds the recorded mandatory module-signature portion:

- Each module is linked with `ld -r` and receives a 320-byte trailer appended
  after the complete ELF: `"KMODSIG1"`, version 1, algorithm 1 (RSA-2048
  PKCS#1 v1.5 + SHA-256), key id 1, zero reserved, payload length, 32-byte
  SHA-256 digest, and 256-byte signature. The signer is deterministic, so the
  five payload hashes are byte-for-byte identical to M24 and each signed file
  is exactly 320 bytes larger.
- The kernel embeds only the 256-byte public modulus and its SHA-256
  fingerprint `f79e1d4f438de3644c8631c582b3b3ae3496f309b1de5db5b46e103257aa81f5`,
  with public exponent 65537. `kernel/crypto/sha256.c` and
  `kernel/crypto/rsa.c` implement the hash and strict PKCS#1 v1.5 public
  operation; the kernel performs no private-key operation.
- `kmod_load()` and `kmod_load_boot()` pass `enforce_signature = true`; the
  check runs after lockdown and before ELF parsing, mapping, relocation, or
  init. There is no release off switch. Failures increment
  `signature_failures`, emit `AUDIT_TYPE_MODULE_SIGNATURE` (32) with the
  status/size/key id, and return the specific `not signed`, `header invalid`,
  `digest mismatch`, or `verification failed` diagnostic.
- The self-test-only `kmod_load_selftest_verified()` and
  `kmod_load_boot_selftest()` skip the M19 `CONFIDENTIALITY` lockdown but
  still enforce signatures; `kmod_load_selftest_unchecked()` remains for the
  M12 mutation tests only. Release builds compile none of them.
- The five M25 tests cover SHA-256 vectors, an RSA known-answer and mutation
  checks, all five boot-module trailers, loader enforcement with counters and
  audit, and the unchanged 71-call ABI. Dedicated unsigned and tampered
  release ISOs replace only `/boot/m12sample.elf`; both deny the module before
  mapping and reach the idle banner.

M26 adds the recorded kernel-image KASLR portion:

- The kernel builds as `-fPIE -mcmodel=small`, links `-static -pie` at virtual
  address 0, and emits `PT_DYNAMIC` plus a `.rela.dyn` relative-relocation
  table. `.dynamic` precedes `.data`, and `.got` inputs are folded into
  `.data`. Limine consumes the dynamic metadata, applies the relocations, and,
  with `kaslr: yes`, chooses a page-aligned base in the topmost 2 GiB.
- Runtime symbols rebase through the relocated `__kernel_start`; the generated
  `.ksymtab` keeps link-time addresses and `symbols_lookup()` adds the runtime
  bias. Entry assembly uses RIP-relative addressing to reach the boot stack.
- The module arena is anchored 512 MiB above or below the image so PC-relative
  module relocations against kernel exports stay within signed 32-bit reach.
  The loader computes the anchor with unsigned-64 overflow handling rather
  than assuming a fixed address.
- The six M26 tests cover the runtime base, relocated 256-entry ISR table,
  symbol rebasing, the module arena, the HHDM mirror, and the unchanged
  71-call ABI. `tools/check-kaslr.py` gates the static dynamic-relocation
  contract, and `tools/check-kaslr-logs.py` requires distinct bases across the
  four recorded boots and validates each arena anchor.

Exit evidence for M19: `livepatch.*`, `audit.ring`, `lockdown.*`, and
`hardening.image_policy` pass in all four normal configurations; the
deliberate panic, release-persistence, and framebuffer gates pass; and the
M19 matrix remains recorded at 202/202. M19 evidence uses the `m19-` prefix and
leaves M0–M18 evidence byte-for-byte unchanged.

Exit evidence for M20: `audit.snapshot`, `audit.read`, `lockdown.api`,
`syscall.m20_table`, and `user.m20_program` pass in all four normal
configurations; the deliberate panic, release-persistence, and framebuffer
gates pass; and the normal matrix is unbroken at 207/207. M20 evidence uses the
`m20-` prefix and leaves M0–M19 evidence byte-for-byte unchanged.

Exit evidence for M21: `lockdown.boot_policy`, `audit.persist`,
`syscall.m21_table`, and `user.m21_program` pass in all four normal
configurations; the deliberate panic, two-boot release persistence with audit
boot ids 1/2, the dedicated boot-lockdown gate, and the framebuffer captures
pass; and the normal matrix is unbroken at 211/211. M21 evidence uses the
`m21-` prefix and leaves M0–M20 evidence byte-for-byte unchanged.

Exit evidence for M22: `audit.rotation`, `audit.stream`,
`syscall.m22_table`, and `user.m22_program` pass in all four normal
configurations; the deliberate panic, two-boot release persistence with audit
boot ids 1/2, the dedicated boot-lockdown gate, and the framebuffer captures
pass; and the normal matrix is unbroken at 215/215. M22 evidence uses the
`m22-` prefix and leaves M0–M21 evidence byte-for-byte unchanged.

Exit evidence for M23: `stack.canary` and `stack.instrumentation` pass in all
four normal configurations; the deliberate page-fault panic, the deliberate
stack-canary corruption panic, two-boot release persistence with audit boot
ids 1/2, the dedicated boot-lockdown gate, and the framebuffer capture pass;
and the normal matrix is unbroken at 217/217. M23 evidence uses the `m23-`
prefix and leaves M0–M22 evidence byte-for-byte unchanged.

Exit evidence for M24: `stack.percpu`, `stack.task`, `stack.module`,
`syscall.m24_table`, and `user.m24_program` pass in all four normal
configurations; the deliberate page-fault panic, the deliberate kernel
stack-canary corruption panic, the deliberate module stack-canary corruption
panic, two-boot release persistence with audit boot ids 1/2, the dedicated
boot-lockdown gate, and the framebuffer capture pass; and the normal matrix is
unbroken at 222/222. M24 evidence uses the `m24-` prefix and leaves M0–M23
evidence byte-for-byte unchanged.

Exit evidence for M25: `crypto.sha256`, `crypto.rsa`, `module.signature`,
`module.enforce`, and `syscall.m25_table` pass in all four normal
configurations; the deliberate page-fault panic, the deliberate kernel and
module stack-canary panics, two-boot release persistence with a verified
signed module on each boot, the unsigned and tampered signature gates, the
dedicated boot-lockdown gate, and the framebuffer capture pass; and the normal
matrix is unbroken at 227/227. M25 evidence uses the `m25-` prefix and leaves
M0–M24 evidence byte-for-byte unchanged.

Exit evidence for M26: `kaslr.base`, `kaslr.relocation`, `kaslr.symbols`,
`kaslr.module_region`, `kaslr.hhdm`, and `syscall.m26_table` pass in all four
normal configurations; the static ELF gate passes for the self-test and
release kernels; the four normal logs select four distinct runtime bases and
pass the module-arena log gate; the deliberate page-fault panic, kernel
stack-canary panic, and module stack-canary panic pass after all 233 tests;
two-boot release persistence loads the signed module with different runtime
bases; the dedicated boot-lockdown gate passes; and the framebuffer capture
shows the relocated-PIE boot line. The normal matrix is unbroken at 233/233.
M26 evidence uses the `m26-` prefix and leaves M0–M25 evidence byte-for-byte
unchanged.

Exit evidence for M27: `kpti.layout`, `kpti.user_root`, `kpti.isolation`,
`kpti.transitions`, `kpti.hhdm`, and `syscall.m27_table` pass in all four
normal configurations; the final `kpti:` report shows 52/52 roots and equal
entry/return counts; the deliberate page-fault panic, kernel stack-canary
panic, and module stack-canary panic pass after all 239 tests; two-boot
release persistence loads the signed module with KPTI active and different
runtime bases; the dedicated boot-lockdown gate passes; and the framebuffer
capture shows the M27 KPTI idle banner. The normal matrix is unbroken at 239/239.
M27 evidence uses the `m27-` prefix and leaves M0–M26 evidence byte-for-byte
unchanged.

Exit evidence for M28: `pcid.feature`, `pcid.alloc`, `pcid.cr3`,
`pcid.transitions`, `pcid.invalidate`, and `syscall.m28_table` pass in all
four normal configurations; KVM executes the tagged path and TCG exercises the
untagged fallback; the deliberate page-fault panic, kernel stack-canary panic,
and module stack-canary panic pass after all 245 tests; two-boot release
persistence loads the signed module with the boot-time PCID report and
different runtime bases; the dedicated boot-lockdown gate passes; the
framebuffer capture shows the M28 PCID idle banner; and the four normal logs
select four distinct runtime bases. The normal matrix is unbroken at 245/245.
M28 evidence uses the `m28-` prefix and leaves M0–M27 evidence byte-for-byte
unchanged.

Exit evidence for M29: `cet.cpuid`, `cet.controls`, `cet.decode`,
`shadow_stack.map`, `shadow_stack.fork_copy`, `cet.user_vector21`,
`shadow_stack.user`, `cet.ibt`, and `syscall.m29_table` pass in all four
normal configurations; the synthetic mapping/fork/guard tests and the
software vector-21 status-149 path run on this CET-less host; the deliberate
page-fault panic, kernel stack-canary panic, and module stack-canary panic
pass after all 254 tests; two-boot release persistence loads the signed module
with the CET fallback report and different runtime bases; the dedicated
boot-lockdown gate passes; the framebuffer capture shows the M29 CET idle
banner; and the four normal logs select four distinct runtime bases. The
normal matrix is unbroken at 254/254. M29 evidence uses the `m29-` prefix and
leaves M0–M28 evidence byte-for-byte unchanged. Hardware CET-SS/IBT execution
is not claimed because neither accelerator on this host supports it.

Exit evidence for M30: `canary.rotate`, `canary.user_syscalls`,
`canary.user_irq`, `canary.thread_lifecycle`, and `syscall.m30_table` pass in
all four normal configurations; the ring-3 workload shows exactly nine
syscall entries, eight syscall exits, and one initial entry; the IRQ window
shows equal user-origin entry/exit counts; each run reports 92 seeds, 47
retirements, three TEST rotations, and zero failures; the deliberate
page-fault panic, kernel stack-canary panic, and module stack-canary panic
pass after all 259 tests; two-boot release persistence reports 2,034 and
2,036 rotations and loads the signed module with different runtime bases;
the dedicated boot-lockdown gate passes; the framebuffer capture shows the
M30 rotation idle banner; and the four normal logs select four distinct
runtime bases. The normal matrix is unbroken at 259/259. M30 evidence uses the
`m30-` prefix and leaves M0–M29 evidence byte-for-byte unchanged. Userland
canary rotation is not claimed.

Exit evidence for M31: `module_key.provision`, `module_key.multi`,
`module_key.tamper`, `module_key.rotation`, `module_key.revoke`, and
`syscall.m31_table` pass in all four normal configurations; the four cells
report identical keyring accounting
(`capacity=8 trusted=0 revoked=2 provisions=2 rotations=1 revocations=1
verifications=28 failures=10`) and identical six M31 markers; the deliberate
page-fault panic, kernel stack-canary panic, and module stack-canary panic
pass after all 265 tests; two-boot release persistence re-provisions only the
boot anchor, counts one verified module load per boot, and advances the
persistent counter and audit boot id from 1 to 2 at different runtime bases;
the dedicated boot-lockdown gate passes with the keyring line and module
denial; the framebuffer capture shows the M31 key-lifecycle idle banner; and
the four normal logs select four distinct runtime bases. The normal matrix is
unbroken at 265/265. M31 evidence uses the `m31-` prefix and leaves M0–M30
evidence byte-for-byte unchanged. Key persistence, expiry, certificate
chains, and a user-visible key-lifecycle ABI are not claimed.

Exit evidence for M32: `spec.detection`, `spec.retpoline`, `spec.controls`,
`spec.ibpb`, `spec.buffer_clear`, and `syscall.m32_table` pass in all four
normal configurations; every cell reports 15 thunks and 44 direct call sites
to them, KVM reports all three control bits writable and restored, executes
155/153 and 192/190 IBPB request/context counts on BIOS and UEFI, executes
VERW on all nine ring-3 exits, and records one L1D flush before the HLT guest
with exit reason 12, while TCG reports no optional features, zero control
probes, zero IBPB requests, and nine skipped buffer clears; the deliberate
page-fault panic, kernel stack-canary panic, and module stack-canary panic
pass after all 271 tests; two-boot release persistence advances the KFS
counter and audit boot id from 1 to 2 at `0xffffffffe92a0000` and
`0xffffffff96d81000`, reports the retpoline/fallback policy on both boots, and
increments canary rotations from 2,036 to 2,038; the dedicated boot-lockdown
gate and the rebuilt unsigned/tampered signature gates pass; the framebuffer
capture shows the M32 speculation idle banner; and the four normal logs select
four distinct runtime bases. The normal matrix is unbroken at 271/271. M32
evidence uses the `m32-` prefix and leaves M0–M31 evidence byte-for-byte
unchanged. A side-channel proof, RSB filling, BHI mitigation, microcode
loading, AMD-specific alternatives, per-thread STIBP, heterogeneous per-CPU
detection, performance measurement, and a user-visible control ABI are not
claimed.

Deferred and not claimed by M19–M32 (historical M32 boundary; M33–M36
close some of these items and their own sections record the current limits):

- Hardware-verified CET execution on this host (the code paths are gated,
  the fallback and synthetic paths are tested, and the software vector-21
  exit is recorded, but no hardware #CP, shadow-stack push, or IBT violation
  was executed), control-flow integrity beyond ENDBR, per-process kernel-half
  randomization or trampoline aliasing, a measured TLB-flush cost, and
  targeted remote PCID shootdowns.
- Speculation coverage beyond retpoline and the enumerated MSR policy: RSB
  filling, BHI mitigation, microcode loading or revision checks, AMD-specific
  alternatives, SMT topology validation, per-thread STIBP, heterogeneous
  per-CPU detection, performance measurement, side-channel regression
  testing, a user-visible control ABI, and persistent policy. QEMU TCG does
  not execute the optional MSR paths on this host.
- Secure boot, measured boot, signed boot policy, signing of the kernel,
  initramfs, or userland, persistent key provisioning, key expiry or rotation
  across boots, multiple trusted boot anchors, revocation lists that survive a
  reboot, certificate chains, threshold signatures, key-usage constraints, and
  alternate signature algorithms. M25 verifies only ET_REL modules at load time;
  M31 adds a volatile eight-slot in-kernel RSA-2048 keyring with provisioning,
  atomic rotation, and permanent per-boot revocation, but no persistent key
  store and no user-visible lifecycle syscall.
- Configurable audit-rotation size or generation count, time-based rotation,
  compression, archival sinks, external log shipping, integrity
  chaining/signatures, secure deletion, and a repair pass for partially
  rotated files. The reader is a synchronous index walk, not a pollable file
  descriptor: there is no seek cursor, poll/wakeup, subscription, filtering,
  rate limiting, per-container view, or cancellation, and a concurrent sync
  returns `-EBUSY`. Records overwritten in the 32-entry ring before any sync
  remain unrecoverable. There is no separate audit capability, per-container
  audit scoping, or syscall-wide auditing.
- Runtime lockdown reconfiguration beyond the boot parameter, sysctl/file
  interfaces, per-container lockdown policy, and enforcement points beyond
  module loading and live-patch apply.
- An extension of the seccomp mask beyond two words, argument filtering, or a
  changed filter installation ABI.
- Patch modules loaded from storage, per-task/thread live-patch consistency,
  `stop_machine` semantics, unwinder metadata updates, patch
  dependency/versioning, and automatic rollback on a later fault.
- A reproducible exploit-regression suite; known exploit regressions are not
  claimed to be blocked.
- Stack-canary coverage beyond the recorded M24/M30 TLS scope: userland
  canary rotation and per-thread userland canaries or a user TLS ABI (children
  inherit the parent guard on fork, and a fresh load is the only reseed
  point); stack-clash protection; SafeStack; return-address authentication;
  an exhaustive whole-image instrumentation proof; RDRAND-failure fault
  injection; instrumented coverage of every module or assembly path; and
  module call-site symbolization (the panic detail names the module, but the
  frame trace does not install module symbols in the kernel table).
  `-fstack-protector-strong` is a heuristic, and a canary failure is always
  fatal, with no recovery or task-level handling. M30 rotates only the kernel
  TLS guard, and only at boundaries with no live instrumented kernel frame.

Stage 11 is **COMPLETE** for the recorded scope with M38. The existing NX,
W^X, SMEP, SMAP, CR0.WP, and guard-page mechanisms predate M19 and are
revalidated by the new tests, not claimed as new hardening. M38 is a
regression harness: it does not run a transient-execution exploit, does not
prove that a specific attack is blocked, and does not establish a usable or
unusable covert channel from the cache-timing calibration.

> **Historical snapshot.** The counts, ABI bounds, and limitations
> below describe the tree at M49 and are superseded by the current
> [snapshot](snapshot.md), [implemented inventory](implemented.md), and
> [limitations](limitations.md).

## Historical M49 snapshot (superseded)

- Retains the M0–M38 boot snapshot, physical frame allocator, kernel-owned
  4-level page tables, W^X/NX image policy, guard pages, 8 MiB heap, slab
  caches, ACPI discovery, APIC/HPET setup, IRQ dispatch, LAPIC timer, SMP
  bring-up, IPIs, preemptive scheduler, separate userland, ELF loader, ring 3,
  checked user copies, per-process address spaces, VMAs, demand/file-backed
  paging, COW `fork`, reclaim, swap, VFS, tmpfs/initramfs, KFS, custom syscall
  ABI, loadable modules, the network stack, EEVDF scheduling, namespaces,
  tracing, the container core, the chroot/rootfs filesystem view, the
  Intel VT-x/EPT hypervisor, live patching/audit/lockdown, persistent audit,
  TLS stack canaries, mandatory module signatures, the module-signing
  keyring, speculative-execution mitigations, M39 microcode revision
  discovery and boot policy, M40 RSB filling and BHI policy, the M41
  userspace Spectre-v1/v2 exploit-regression harness with its positive
  control, masked model, bounded contract, and TCG `no-speculation` gate, the
  M42 status/control ABI with per-process SSBD policy and scheduler
  apply/restore, the M43 TPM-sealed key store with AES-256-GCM, a PCR 7/10
  default policy, and fail-closed `keyseal=require` behavior, the M44
  nonce-bound remote-attestation ABI with an endorsement-hierarchy ECDSA P-256
  attestation key, TCG2/kernel log retrieval, a ring-3 probe, and a host
  verifier, and the M45 signed revocation distribution with a monotonic
  serial, atomic boot/syscall apply, persistent tombstones, and a ring-3
  revocation tool, and the M46 production Secure Boot hierarchy with an
  offline root, intermediate, and release signer, a compiled production-anchor
  fingerprint checked against the firmware `db`, a fail-closed
  `secureboot=production` policy, and operator enrollment/rotation tooling,
  and the M47 atomic `execve` path with staged address-space construction,
  bounded argv/env vectors, close-on-exec descriptors, immutable image pages,
  and permission/interpreter/W^X rejection, and the M48 bounded signal engine
  with per-process dispositions, masks, and pending sets, validated user
  frames plus a per-process restorer trampoline, asynchronous syscall/interrupt
  return delivery, synchronous fault delivery, default stop/continue/terminate
  actions, uncatchable `SIGKILL`/`SIGSTOP`, signalled-child wait status, and
  exec-time disposition reset.
- Splits the process into a bounded thread group. One `user_process` owns the
  shared address space, descriptors, VFS root, namespaces, credentials, and
  signal dispositions; up to eight `user_thread` records hold a private tid,
  scheduler slot, user stack, registers, FS base, signal mask and pending set,
  active signal frame, and CET shadow-stack window. `clone` accepts the
  `CLONE_VM | CLONE_FS | CLONE_FILES | CLONE_SIGHAND | CLONE_THREAD` subset
  plus `CLONE_SETTLS` and `CLONE_CHILD_CLEARTID`, returns the child tid to the
  parent, and starts the child at `rax = 0` on its supplied stack. A bounded
  64-entry futex table implements aligned 32-bit wait/wake with
  publish-then-recheck ordering, nanosecond timeouts, `-EAGAIN` value
  mismatches, `-EINTR`, and exit/group cleanup. Non-leader exits leave the
  group alive; the last exit completes it and `waitpid` reports the leader's
  status. `fork` and `execve` return `-EAGAIN` from a multi-threaded group
  without changing the image. User threads run on any online CPU under the
  existing EEVDF policy, switches restore the per-thread FS base and PL3 SSP,
  and shared mapping changes use the TLB shootdown path.
- Implements a VFS object model with static pools of 256 inodes, 512 dentries,
  64 open files, 8 superblocks, and 32 mounts under one IRQ-safe spinlock.
  Paths are absolute, shorter than 256 bytes, and resolved through `.`, `..`,
  repeated `/`, and mount crossings. Permission checks use owner/group/other
  mode bits with uid 0 bypass for ordinary access; `execve` additionally
  requires at least one execute bit even for uid 0. `chmod` is root-only.
- Adds a per-process root. `struct vfs_root` selects a mount namespace (NULL
  means the caller's current namespace) and an anchor dentry (NULL means the
  namespace root). The resolver tracks depth below the anchor and clamps `..`
  at depth zero, including when the anchor is a mounted filesystem root.
  Rooted `_at` variants of open, mkdir, rmdir, unlink, rename, truncate, stat,
  chmod, tmpfs/KFS mount, and umount layer on the unrooted APIs.
- Adds `chroot(path)` (64), gated by `UAPI_CAP_SYS_CHROOT`. It rejects a null
  path with `-EFAULT`, a relative path with `-EINVAL`, and a non-directory with
  `-ENOTDIR`. The anchor lives in the process, is copied with a dentry
  reference across fork, is cleared when the process enters a different
  container, and is released at teardown.
- Adds `container_rootfs(id, image, size)` (65) for one-shot seeding of a
  container's private tmpfs root from a newc cpio image. The image is capped at
  64 KiB, accepts `070701`/`070702`, creates directories and regular files
  only, rejects `..` components, links, devices, FIFOs, sockets, bad magic,
  missing `TRAILER!!!`, and truncation, and returns `-EEXIST` on a second
  successful seed. The owner or an initial-namespace `CAP_SYS_ADMIN` caller
  may seed it.
- Implements a tmpfs root and additional tmpfs mounts from a shared
  eight-instance pool, each with 256 nodes. Nodes allocate 4 KiB data chunks on
  demand and store 64-byte directory entries. Unmount refuses the root, a
  non-mount, or a superblock with open files; nested mounts must be unmounted
  before their parent.
- Parses a newc cpio initramfs from Limine module 3 at boot, creates its
  directories and regular files with archive modes, strips leading `/` and
  `./`, skips `.` and `..` entries, tolerates duplicate directories, rejects
  duplicate regular files, ignores unsupported entry types, and rejects
  malformed or truncated archives. The staged archive contains `/etc/motd`,
  `/bin/hello`, and `/mnt`.
- Provides a named block-device registry: `ata0` (primary master, used by swap),
  `ata1` (primary slave, KFS fallback), `ram0` (64 sectors), and `ram1` (2,048
  sectors), all with 512-byte sectors, plus virtio-blk `vda`/`vdb` devices.
  Reads and writes validate device, range, count, and read-only state.
- Implements KFS with 4 KiB blocks, at most 4,096 blocks and 256 inodes, dual
  superblock copies, block and inode bitmaps, 32 inodes per table block, 12
  direct block pointers plus one single-indirect block per inode, and 64-byte
  directory entries. The `KFS1M7` magic, version, geometry, generation, and
  checksums are validated on mount.
- Journals every metadata/data transaction in a 32-block redo area. Commit
  writes a checksummed descriptor block, the data blocks, and a checksummed
  commit block before the home blocks; mount-time replay accepts only a
  descriptor with a valid checksum and plausible sequence/count, a matching
  commit record, and matching data checksums, then copies the data to its
  targets. `kfs_fsck` cross-checks the block bitmap, inode bitmap, inode
  validity, block ownership, directory entries, and link counts, and repairs
  mismatches.
- Gives every open regular file a growable `vm_file` page cache of up to 128
  pages (512 KiB). `read` fills the cache from the inode, `write` extends the
  cache and inode, `lseek` supports `SEEK_SET`/`SEEK_CUR`/`SEEK_END`, truncate
  shrinks or zero-extends both cache and inode, and `fsync` writes dirty cache
  pages back through the filesystem. A shared `mmap` maps the same cache used by
  `read`/`write`; a private mapping is COW and never changes the file.
- Adds 14 syscalls to the frozen M6 14-call prefix: `open=15`, `mkdir=16`,
  `rmdir=17`, `unlink=18`, `rename=19`, `truncate=20`, `ftruncate=21`,
  `getdents=22`, `stat=23`, `fstat=24`, `fsync=25`, `chmod=26`, `mount=27`, and
  `umount=28`. M11 adds `socket=29`, `bind=30`, `connect=31`, `listen=32`,
  `accept=33`, `sendto=34`, `recvfrom=35`, `send=36`, and `recv=37`; M13 adds
  `unshare=38`, `sethostname=39`, `gethostname=40`, `setdomainname=41`,
  `getdomainname=42`, `getuid=43`, `getgid=44`, `setuid=45`, `setgid=46`,
  `getppid=47`, `nsgetid=48`, `msgget=49`, `msgsnd=50`, `msgrcv=51`, and
  `msgctl=52`; M14 adds `schedset=53` and `schedget=54`; M15 adds
  `tracectl=55` and `traceread=56`; M16 adds `container_create=57`,
  `container_enter=58`, `container_info=59`, `container_limits=60`,
  `container_destroy=61`, `seccomp=62`, and `capget=63`; M17 adds `chroot=64`
  and `container_rootfs=65`; M20 adds `audit_info=66`, `audit_read=67`,
  `lockdown_get=68`, and `lockdown_set=69`; M21 adds `audit_sync=70`; M22 adds
  `audit_stream=71`.
  `UAPI_SYSCALL_MAX` is
  now 71, while the frozen M5, M6, M7, M11, M12, M13, M14, M15, M16, M17,
  M20, and M21 boundary
  constants remain for older tests. M18 and M19 add no syscall, M21 adds
  only `audit_sync`, M22 adds only `audit_stream`, and M23 through M32 add
  no syscall at all; M32 keeps the ABI at 71. `read`, `write`,
  and `lseek` accept VFS
  descriptors as well as `memfd` descriptors.
- Runs a third separate ring-3 program, `m7test.elf`, as pid 5. It exercises
  open/create/write/read, mkdir/rmdir, unlink, rename, truncate, `getdents`,
  `stat`/`fstat`, `fsync`, `chmod`, tmpfs mount/umount, and file-backed `mmap`,
  then exits 0. The kernel test asserts the process status and the
  open/mount/getdents statistics.
- Runs a fourth separate ring-3 program, `m11test.elf`, as pid 6. It exercises
  `socket`, `bind`, `connect`, `listen`, `accept`, `sendto`, `recvfrom`, `send`,
  and `recv`, then exits 0. The kernel test asserts the process status and the
  socket/send/receive statistics.
- Runs 383 self-tests, including 12 M8 PCI/ECAM/BAR/IRQ/DMA/driver/MSI-X/
  virtio/display tests, 6 M9 bridge/resource/INTx/IRQ-stress/DMA-stress tests,
  8 M10 DMAR/DMA/fault/interrupt-remapping/hotplug/AER tests, 14 M11
  packet-buffer/checksum/stack/loopback/IPv6/fuzz/DHCP/routing/live/DNS/
  host-forwarded/stress/syscall/ring-3 tests, 9 M12
  parse/load/relocation/W^X/unload/symbol/fault/limit/init-failure tests,
  9 M13 registry/UTS/user/PID/mount/network/IPC/syscall/ring-3 tests,
  8 M14 policy/order/attribute/fairness/weighted/latency/syscall/ring-3 tests,
  10 M15 core/ring/control/scheduler/IRQ/syscall/module/overhead/syscall/
  ring-3 tests, 8 M16 core/lifecycle/isolation/limits/capability/seccomp/
  syscall/ring-3 tests, 6 M17 ABI/rootfs/rootfs-reject/chroot/
  rooted-operation/ring-3 tests, 7 M18
  detection/lifecycle/HLT/EPT/VMCALL/error/reclamation tests, 9 M19
  registration/activation/quiescence/safety/audit/lockdown/gate/hardening
  tests, 5 M20 snapshot/read/lockdown-API/syscall-table/ring-3 tests,
  4 M21 boot-policy/persistence/syscall-table/ring-3 tests, 4 M22
  rotation/stream/syscall-table/ring-3 tests, 2 M23 stack-canary/
  instrumentation tests, 5 M24 per-CPU/per-task/module/ABI/ring-3 tests,
  5 M25 SHA-256/RSA/trailer/enforcement/ABI tests, 6 M26
  base/relocation/symbol/module-arena/HHDM/ABI tests, 6 M27
  entry-layout/user-root/isolation/transition/HHDM-non-global/ABI tests,
  6 M28 feature/allocator/tagged-CR3/transition/invalidation/ABI tests,
  9 M29 CPUID/controls/decode/map/fork-copy/vector-21/workload/IBT/ABI tests,
  5 M30 rotation/ring-3-syscall/ring-3-IRQ/thread-lifecycle/ABI tests,
  6 M31 key-provisioning/multi-key/tamper/rotation/revocation/ABI tests,
  6 M32 detection/retpoline/control/IBPB/buffer-clear/ABI tests,
  5 M33 typed-target/syscall-target/livepatch/module/ABI tests,
  6 M34 Secure-Boot parse/evaluate/state/audit/lockdown/ABI tests,
  7 M35 ACPI/startup/PCR/measurement/extend/policy/ABI tests,
  6 M36 certificate/chain/expiry/persist/store/ABI tests, and
  7 M37 leaf-canary/coverage-growth/key-subsystem/recursion/per-CPU/module/
  ABI tests, 7 M38 map-isolation/transition/retpoline/mask/dispatch/
  privileged-probe/cache-timing tests, 5 M39
  discovery/policy/minimum/report/ABI tests, 5 M40
  RSB-shape/RSB-accounting/BHI-decode/BHI-control/ABI tests, 4 M41
  harness/spectre-v1/spectre-v2/contract tests, 5 M42
  info/control/switch/report/ABI tests, 6 M43
  keyseal-roundtrip/policy/tamper/PCR-mismatch/require/ABI tests, 6 M44
  quote-shape/PCR-binding/nonce/log-replay/denial/ABI tests, and 5 M45
  revocation-import/replay/signature/persist/ABI tests, 5 M46
  production-anchor/test-chain-rejection/rotation/key-policy/ABI tests, and
  6 M47 basic-exec/argv-env/close-on-exec/atomic-failure/permissions-immutable/
  ABI-leak tests, 7 M48 signal-delivery/mask/default-action/kill/fault/
  exec-reset/ABI-leak tests, 7 M49 thread-clone/shared-vm/futex/exit/
  smp-run/tlb/ABI-leak tests, 7 M50 bind-directory/bind-file/bind-
  namespace/overlay-read/overlay-copyup/overlay-whiteout/ABI-leak tests, and
  6 M51 affinity-set/affinity-delivery/MSI-affinity/bridge-PRT/fallback/ABI
  tests, 6 M52 coverage-collect/edge-unique/dump/module/normalize/ABI tests,
  7 M53 corpus-replay/coverage-feedback/syscall-bounds/parser-seed/
  timeout/crash-triage/ABI tests, and 7 M54 getpid/fork/VFS-futex/report/
  CI-contract/ABI tests.
  Pass writes `0x10` to QEMU port `0x501` (exit 33); failure or panic writes
  `0x11` (exit 35).
- M8 adds a 64-device static PCI registry scanned through ACPI MCFG ECAM with
  legacy CF8/CFC fallback, BAR sizing and mapping into a 128 MiB uncached/NX
  window, a 16-entry driver table with match/probe/remove and bind/unbind, an
  IRQ vector allocator (`0x50`–`0xDF`), MSI/MSI-X programming to the LAPIC, and
  a 32-region coherent DMA allocator.
- Implements legacy and modern virtio PCI transports. virtio-blk binds
  `1af4:1001`/`1af4:1042`, registers `vda`/`vdb`, and performs synchronous
  sector I/O over a split virtqueue with a completion interrupt. virtio-net
  binds `1af4:1000`/`1af4:1041` and exposes raw frame TX/RX. virtio-input binds
  `1af4:1012`/`1af4:1052` through the modern transport and delivers real
  `EV_KEY`/`EV_SYN` events.
- M9 recurses through type-1 PCI bridges, records each device's parent bridge
  and decoded I/O/memory/prefetchable windows, and flat-scans buses that
  firmware did not connect. It assigns and relocates BARs from fixed I/O,
  non-prefetchable MMIO, and prefetchable MMIO pools, rebuilds a bridge subtree
  when its windows do not cover its children, and tightens bridge windows to
  the actual descendant extent. Root-bus firmware BARs and valid bridge windows
  are preserved.
- M9 parses the root DSDT/SSDT `_PRT`/`PRTA` package, resolves `GSIA`–`GSIH`
  link names through `_CRS`/`_UID`, and applies standard PCI bridge swizzling.
  `irq_route_gsi()` programs an I/O APIC redirection entry with the resolved
  level/active-low flags; the e1000 at `01:01.0` exercises real INTx delivery
  through GSI 21.
- M10 parses the ACPI DMAR table and the first segment-0 DRHD, maps the VT-d
  register window at `0xffffc80000000000`, and enables DMA translation with a
  2 MiB identity map covering 0–4 GiB for identity domain 1. Each bus owns a
  4 KiB context table; all 256 buses start on the identity domain, and a queued
  invalidation ring publishes mapping changes.
- M10 supports eight restricted 4 KiB domains in addition to the identity
  domain. `iommu_domain_map()`, `iommu_attach()`, `iommu_detach()`, and
  `iommu_domain_destroy()` translate device DMA through per-domain page tables;
  the `e1000e` at `00:08.0` completes a transmit ring built from remapped IOVAs.
- M10 records VT-d faults with source ID, reason, and fault address. The fault
  test points a restricted-domain transmit ring at an unmapped IOVA and polls
  exactly one fault record before restoring the identity domain.
- M10 enables VT-d interrupt remapping with a 256-entry IR table (IRTA size
  code 7). MSI and MSI-X programming allocates an IRTE and writes the remapped
  `0xFEE00000 | handle << 5 | 1 << 4` address, so the existing virtio MSI-X
  paths and the `e1000e` MSI test deliver interrupts through the IOMMU.
- M10 implements PCIe native hotplug on root ports: slot capability/control/
  status parsing, presence-detect and link-state tracking, power-controller
  sequencing, event polling, child removal, bus rescan, and driver rebinding
  after insertion. QEMU `device_del`/`device_add` of the `e1000` behind
  `00:07.0` exercises both directions.
- M10 walks PCIe extended capabilities for AER, parses correctable and
  uncorrectable status and severity masks, reports source IDs, clears status,
  and recovers uncorrectable errors with a secondary-bus reset followed by a
  rescan. QEMU-injected correctable and uncorrectable errors exercise parsing,
  and the recovery test verifies the child returns with a valid BAR.
- M11 implements a poll-driven network stack under `kernel/net/`. A fixed pool
  of 64 2 KiB packet buffers provides 160 bytes of header headroom, reference
  counting, and push/pull operations; checksums are computed in software.
  Ethernet validates frame length and destination MAC, strips one optional
  802.1Q tag, and dispatches ARP, IPv4, and IPv6.
- ARP answers requests, learns mappings, keeps a 16-entry cache, and resolves
  next hops with a timeout and a reentrancy guard. IPv4 validates the header
  length and checksum and rejects all fragments; IPv6 walks hop-by-hop,
  routing, destination, and AH extension headers, rejects fragment headers,
  and has no neighbor discovery. ICMP and ICMPv6 implement echo request/reply.
- UDP validates the IPv4/IPv6 pseudo-header checksum and queues four datagrams
  per socket. TCP implements an in-order SYN/SYN-ACK/ACK state machine with an
  8,192-byte receive window, 1,400-byte MSS, FIN/CLOSE_WAIT/LAST_ACK/TIME_WAIT,
  and poll-driven retransmission of the last segment (five retries at 500 ms).
- The socket layer has 24 IPv4/IPv6 stream and datagram sockets, bind, connect,
  listen, accept, sendto, recvfrom, send, recv, close, ephemeral ports
  49152–65535, and bounded polling. Syscalls 29–37 copy user buffers through
  the existing checked user-pointer path.
- M11 adds a polled Intel 82540EM e1000 driver that matches only `8086:100E`,
  maps BAR 0, reads the MAC, and runs 16-entry RX/TX rings with 2 KiB buffers.
  It is registered by `net_init()` so it binds after the M10 hotplug tests;
  virtio-net supplies `eth0` through the M8 transport. The stack also has
  loopback `lo`, a DHCP client, an A/AAAA DNS client, a 24-entry
  longest-prefix route table, deterministic frame fuzzing, and socket/TCP
  stress.
- M12 adds a loadable-module ABI in `uapi/kmod.h`: a packed 124-byte
  `.kmod_info` record with magic `0x444f4d4b`, ABI version 1, export version 1,
  name, version, and description, plus the `kmod_init`/`kmod_exit` lifecycle.
  `kernel/module_loader.c` validates ELF64 `ET_REL` objects for `EM_X86_64`
  (64 sections, 512 symbols, and 16,384 relocations), lays out allocated
  sections page-aligned, applies relocations, and resolves imports against five
  version-1 kernel exports: `kmod_print`, `kmod_alloc`, `kmod_free`,
  `kmod_ticks`, and `kmod_syscalls`. Up to 16 module functions are exported for
  name lookup through `kmod_call`.
- M12 implements `R_X86_64_64`, `PC32`, `PLT32`, `32`, `32S`, `16`, `PC16`,
  `8`, `PC8`, and `PC64`, with addend handling and overflow checks. Modules
  live in eight 4 MiB slots in a boot-time arena anchored 512 MiB above or
  below the randomized kernel image; each slot starts with an
  unmapped guard page, a module spans at most 1,022 mapped pages, executable
  sections map RX, writable sections map RW/NX, and read-only sections
  including `.kmod_info` map R/NX. `kmod_get_ref`/`kmod_put_ref` count
  references, unload with a live reference returns `-EBUSY`, and a clean unload
  calls `kmod_exit` and unmaps every page.
- M12 guards module init, exit, and calls with a recovery frame in
  `kernel/arch/x86_64/kmod.asm` and a hook in the CPU-exception path. A
  non-fatal ring-0 fault on the arming CPU records the RIP and CR2, returns
  `-EFAULT`, and force-unloads the module instead of panicking; NMI, double
  fault, machine check, and external interrupts are excluded. This is recovery,
  not full isolation: modules still run in ring 0.
- M12 builds every `modules/*.c` with `-g0`, links it with `ld -r` into a
  standalone ET_REL ELF, and installs the five test modules as Limine modules.
  Boot module capacity is 16, holding the ten userland programs,
  `initramfs.cpio`, and the five M12 modules, while the loadable region is
  separate. The release path loads `/boot/m12sample.elf` after networking and
  prints the loader report.
- M13 adds `include/kernel/ns.h` and `kernel/ns.c`: a refcounted `ns_common`
  header with type, ID, parent, owner, and use count; six permanent initial
  namespaces (`user=1`, `uts=2`, `pid=3`, `mnt=4`, `net=5`, `ipc=6`); static
  pools of 64 namespace objects, 16 `nsproxy` objects, and 12 non-initial
  objects per type; and one proxy per process. `unshare` clones the proxy,
  replaces only the requested members, and releases the old proxy. Zero,
  unknown flags, and a missing current process are rejected.
- M13 user namespaces identity-map the initial namespace and map inside 0 to
  the creator's uid/gid in a child namespace, with nested composition through
  the parent chain. `setuid`/`setgid` accept only mapped IDs; UTS
  administration requires uid/gid 0 and ownership by the current user
  namespace.
- M13 UTS namespaces hold a 65-byte hostname and domain copied from the parent;
  changes are namespace-local and validate empty, `/`, NUL, and length. PID
  namespaces have independent counters starting at 1, a four-level depth limit,
  and a pending namespace installed by `unshare` so the next child becomes
  PID 1 with PPID 0. Processes keep a global PID and `pid_map[]` ancestor
  entries; `getpid`, `getppid`, and `waitpid` resolve through the caller's
  namespace.
- M13 mount namespaces key the VFS mount table by namespace while sharing
  refcounted superblocks. A clone copies the parent's records and takes a
  superblock reference; a namespace-local unmount removes only that record, so
  another namespace can keep reading the same file. Mounts created in a
  non-initial namespace are invisible to the initial namespace.
- M13 network namespaces tag the existing global device, route, packet, and
  socket pools. Each non-initial namespace gets a private, up loopback with
  `127.0.0.1/8` and `::1/128` and uses it as the default device; device lookup,
  default selection, route lookup, and socket creation filter by namespace.
  Physical NICs and global DHCP/DNS state remain in the initial namespace.
- M13 adds namespace-scoped SysV-style message queues in `kernel/ipc.c`: 16
  queues, 8 messages per queue, 256-byte messages, and a 1,024-byte queue
  limit. Keys and qids are namespace-scoped. `msgget` supports `IPC_PRIVATE`,
  `IPC_CREAT`, and `IPC_EXCL`; `msgsnd` and `msgrcv` support type selection,
  `IPC_NOWAIT`, and `MSG_NOERROR`; `msgctl` supports `IPC_STAT` and `IPC_RMID`.
  A full queue returns `-EAGAIN`, and namespace teardown removes its queues.
- M13 adds `unshare`, `sethostname`, `gethostname`, `setdomainname`,
  `getdomainname`, `getuid`, `getgid`, `setuid`, `setgid`, `getppid`,
  `nsgetid`, `msgget`, `msgsnd`, `msgrcv`, and `msgctl` as syscalls 38–52.
  `UAPI_SYSCALL_MAX` is 52; the frozen M5/M6/M7/M11/M12 maximums are unchanged.
- Runs a fifth separate ring-3 program, `m13test.elf`, as pid 8. It checks the
  initial namespace IDs, performs a private-queue message round trip, rejects
  invalid unshare flags, unshares each namespace type in turn, maps uid/gid,
  sets a private UTS name/domain, proves cross-IPC-namespace queue rejection,
  unshares the PID namespace, forks a child that observes PID 1 and PPID 0,
  waits for status 7, and exits 0. The kernel test asserts the status and all
  fifteen M13 syscall counters.
- M14 adds `include/kernel/eevdf.h` and `kernel/eevdf.c`, an EEVDF policy core
  over 32 entities with a weighted virtual runtime, a virtual deadline, a nice
  value, and a requested slice. The 40-entry Linux nice table maps −20..19 to
  weights 88,761..15 with nice 0 = 1,024; virtual time advances by
  `delta_ns * 1024 / weight`, and deadlines are
  `vruntime + slice_ns * 1024 / weight`.
- Each CPU owns an EEVDF run queue with a monotonic `min_vruntime`. An entity is
  eligible when `vruntime <= min_vruntime`; the scheduler picks the eligible
  entity with the earliest deadline and falls back to the smallest virtual
  runtime when none is eligible. Enqueue clamps a waking entity up to
  `min_vruntime`, so a sleeping thread cannot bank virtual time. Idle is
  excluded from the queue.
- `kernel/sched.c` charges each 10 ms timer tick, decrements the running
  entity's slice, re-arms expired slices, and requests a reschedule when another
  entity is queued. A running entity is preempted when its slice expires, when
  it becomes ineligible, or when a queued entity has an earlier deadline. The
  default slice is 20 ms; accepted slices are 1–100 ms and round up to timer
  ticks.
- Scheduler inspection reports state, CPU, nice, weight, slice ticks/left/ns,
  virtual runtime, deadline, ticks, switches, slice expirations, and name, with
  global counters for switches, preemptions, yields, idle entries, slice
  expirations, and deadline preemptions. `fork` inherits the parent's nice and
  slice. `schedset(nice, slice_ns)` is self-only; `schedget` returns the
  caller's snapshot and rejects null or unmapped buffers.
- Runs a sixth separate ring-3 program, `m14test.elf`, as pid 10. It checks
  `schedset`/`schedget` round trips, invalid nice/slice values, invalid
  pointers, tick monotonicity, fork inheritance, and the initial niceness and
  slice, then exits 0. The kernel test asserts the status and the `schedset`/
  `schedget` counters.
- M15 adds `include/kernel/trace.h`, `kernel/trace.c`, and `uapi/trace.h`. Each
  CPU owns a 64-record overwrite ring; sequence numbers are global and
  monotonic, records carry TSC timestamps, and one global IRQ-safe spinlock
  serializes every public operation. The disabled fast path is an acquire load.
  Tracing is off by default, and `trace_init()` force-records one boot-ready
  marker with the TSC frequency and ring capacity.
- Records cover six categories: boot, scheduler switch/slice/preempt/yield,
  external and sampled timer IRQs, syscall call/unknown, module load/unload,
  and user start/exit/fault. Timer IRQs are sampled every 16th interrupt;
  external IRQs are recorded individually. Statistics report events,
  overwrites, reads, clears, per-category and per-CPU counts, enable state,
  CPU count, and ring capacity. Clear resets the rings/counters without
  changing the enable state.
- `tracectl(command, argument)` (55) implements enable, disable, clear, and
  stats, returning `-EINVAL` for unknown commands and `-EFAULT` for bad
  pointers. `traceread(records, capacity)` (56) copies the retained rings
  oldest-first, returns the copied count, and rejects null/unmapped buffers.
- Runs a seventh separate ring-3 program, `m15test.elf`, as pid 12. It checks
  its retained USER_START record, stats/enable/disable/clear, invalid
  commands/pointers, bounded reads, and overwrite during 100 `getpid` calls;
  clears mid-run; re-enables; forks a child that exits 7; reaps it; verifies
  the post-clear USER/SYSCALL counters and a retained syscall record; and exits
  0. The kernel test asserts the status, the `tracectl`/`traceread` counters,
  and the USER/SYSCALL category counters.
- M16 adds `include/kernel/container.h`, `kernel/container.c`, and the
  container ABI in `uapi/syscall.h`. Eight static containers carry a monotonic
  id, a reference count, and a `ready` publication flag. Creation composes
  fresh user, UTS, PID, mount, network, and IPC namespaces and a private tmpfs
  root with no host mounts; `..` clamps at the container root. The tmpfs pool
  grows from four to eight instances.
- Container capabilities are a 64-bit bitmap. Create rejects bits outside
  `UAPI_CAP_ALL` with `-EINVAL` and bits the caller lacks with `-EPERM`; the
  default set excludes module, raw I/O, ptrace, boot, time, TTY config, and
  trace. Enter intersects the process bitmap and sets uid/gid 0 inside the user namespace.
  Privileged calls are gated by SYS_ADMIN, SETUID, SETGID, SYS_NICE, and
  SYS_TRACE as appropriate, and block-backed KFS mounts require the initial
  user namespace plus SYS_ADMIN and SYS_RAWIO.
- CPU/memory/I/O/PID limits are per container; zero means unlimited. The
  100 Hz tick charges 10 ms and terminates a CPU-quota offender at IRQ exit
  with status 137. Memory faults fail without installing a PTE on breach;
  regular-file I/O reserves bytes and returns `-EDQUOT` without transferring;
  PID attachment is capped by `pid_max`. Per-container and global hit counters
  cover every resource.
- Seccomp is a monotonic two-word allow mask over syscalls 0–63. Installation
  may only clear bits and widening returns `-EPERM`; a denied call returns
  `-EPERM` and advances the denial counters. Calls above 63 return `-ENOSYS`
  before filtering in the M16 state; M20 supersedes that path with fail-closed
  denial when a filter is active.
- Adds `container_create` (57), `container_enter` (58), `container_info` (59),
  `container_limits` (60), `container_destroy` (61), `seccomp` (62), and
  `capget` (63); `UAPI_SYSCALL_MAX` is 63 with the M15 maximum frozen at 56.
- Runs an eighth separate ring-3 program, `m16test.elf`, as pid 14. It creates
  and enters a container, verifies host-path invisibility and traversal
  clamping, mounts a private tmpfs, checks capability denial and nested-container
  creation, exercises the I/O, memory, and PID limits, narrows its seccomp mask,
  destroys its containers, and ends through the CPU quota with exit 137. The
  kernel test asserts the exit status, module index, and all counters.
- M17 adds `struct vfs_root` and routed `_at` entry points in
  `include/kernel/vfs.h`/`kernel/vfs.c`, plus `vfs_chroot_at`,
  `vfs_dentry_ref`/`vfs_dentry_put`, and `vfs_unpack_cpio_in_ns`. Path
  resolution counts components below the anchor and clamps `..` at zero; a
  mounted anchor clamps at the mounted root rather than escaping to the host
  dentry.
- M17 adds a `fs_root` dentry pointer to `struct user_process`. `fork` copies it
  with a reference, entering a different container clears it, and teardown
  releases it. The anchor is per process, not a mount-namespace mutation.
- M17 adds one-shot rootfs seeding to the container core. The newc image is
  copied through the checked user-copy path, capped at 64 KiB, and unpacked
  under the VFS lock into the container's private mount namespace. Failures do
  not consume the seed state; a successful second attempt returns `-EEXIST`.
- Adds `chroot` (64) and `container_rootfs` (65); `UAPI_SYSCALL_MAX` is 65 with
  the M16 maximum frozen at 63. The seccomp two-word mask still covers syscalls
  0–63, so the M17 calls bypass filtering and numbers above 65 return
  `-ENOSYS` in the M17 state; M20 changes the above-63 path to fail closed when
  a filter is active.
- Runs a ninth separate ring-3 program, `m17test.elf`, as pid 18. It creates a
  container, seeds its private rootfs, reads a file through the private tree,
  chroots into directories, forks a child that inherits the anchor, checks
  denial paths, and exits 0 with
  `m17: ring-3 filesystem-view workload pid=18 exit=0 chroots=9 rootfs=3
  denials=6`.
- Runs six M17 tests: the M17-boundary ABI (relaxed in M20 to `UAPI_SYSCALL_MAX >= UAPI_SYS_CONTAINER_ROOTFS`), rootfs seeding, rootfs rejection,
  chroot resolution, rooted operations across a tmpfs mount, and the ring-3
  workload.
- M18 adds Intel VT-x/EPT ownership in `kernel/arch/x86_64/vmx.c` and
  `include/kernel/vmx.h`. Detection reads CPUID leaf 1, the locked
  `IA32_FEATURE_CONTROL` VMXON bit, the VMCS revision, the CR0/CR4 fixed masks,
  the primary/secondary controls, the EPT capability MSR, and the entry/exit
  controls. `vmx_enable()`/`vmx_disable()` own CR4.VMXE, a zeroed 4 KiB
  VMXON/VMCS region, VMXON/VMXOFF, and the saved CR0/CR4 restoration.
- M18 adds a per-run VMCS, a four-level write-back EPT over eight identity
  4 KiB guest pages, identity guest page tables, and three tiny 64-bit guest
  images in `kernel/arch/x86_64/vmx_guest.asm`. The launch trampoline writes
  host RSP/RIP, clears CF, executes VMLAUNCH, and lets C distinguish
  VMfailValid, VMfailInvalid, and a real VM exit.
- M18's guests exercise HLT (exit 12), an EPT violation on the deliberately
  unmapped guest physical `0x100000` (exit 48, qualification bit 0 set, bit 2
  clear), and VMCALL (exit 18). Guest code writes marker `0x4d31384d` and a
  per-guest version before exiting. A 16-entry tracker releases the VMCS, EPT,
  guest page tables, code, stack, and spare frames on every path, and
  `vmx.guest_reclaim` proves the PMM free/allocated counts are unchanged.
- Runs seven M18 tests: detection, enable/disable lifecycle, HLT, EPT
  isolation, VMCALL, error paths, and host frame reclamation. M18 adds no
  syscall, userland program, module, or device.
- M19 adds live patching in `kernel/livepatch.c` and
  `include/kernel/livepatch.h` for four registered sites. A site is a function
  entry whose first five bytes are the architectural NOP sled
  `0f 1f 44 00 00`. Registration validates the name, the target and
  replacement text range, duplicate targets, and the current bytes; the
  page-straddle and `rel32` displacement checks are enforced by the same
  registration path. Apply quiesces every online peer through the
  existing cross-CPU call IPI, writes `E9 <rel32>` through the HHDM physical
  alias of the text page, serializes with `cpuid`, re-reads the text mapping,
  and restores the sled on failure; rollback verifies the installed JMP before
  restoring the original bytes. Both transitions are serialized by one IRQ-safe
  spinlock and emit audit records. Statistics cover registrations, applies,
  rollbacks, failures, denials, quiesce calls, quiesced CPUs, registered sites,
  and applied sites.
- M19 adds a fixed 32-record audit overwrite ring in `kernel/audit.c` and
  `include/kernel/audit.h`. Records carry a monotonic sequence, a timer-tick
  timestamp, and type/status/subject/detail fields; `audit_emit()` is IRQ-safe
  and cannot allocate or fail, and `audit_read()` rejects sequence 0, future
  sequences, overwritten records, slot mismatches, and NULL output. Recorded
  types cover boot, live-patch register/apply/rollback/denial, lockdown
  set/denial, module load/denial, and self-test.
- M19 adds a monotonic lockdown policy in `kernel/lockdown.c` and
  `include/kernel/lockdown.h`. `LOCKDOWN_NONE`, `LOCKDOWN_INTEGRITY`, and
  `LOCKDOWN_CONFIDENTIALITY` only move upward: a same-level set is a silent
  no-op, a downgrade returns `-EPERM` with a denial record, and an
  out-of-range level returns `-EINVAL`. Module loading is denied at INTEGRITY
  and live-patch apply is denied at CONFIDENTIALITY; `kmod_load`,
  `kmod_load_boot`, and `livepatch_apply` record denials and successful
  operations.
- M19 adds `hardening.image_policy`, which sweeps every 4 KiB page of text,
  rodata, and data/bss for the expected present/supervisor/writable/executable
  bits, checks the 38 known guard pages, verifies CR0.WP and NX/SMEP/SMAP, and
  proves a text write faults with present/write/supervisor and a rodata execute
  faults with present/instruction. The W^X/NX/SMEP/SMAP/guard-page mechanisms
  predate M19 and are revalidated, not claimed as new.
- Runs nine M19 tests: registration, activation, quiescence, corruption
  safety, audit ring, lockdown transitions, module gate, live-patch gate, and
  the image hardening sweep. The lockdown tests run last because they raise the
  policy monotonically. M19 adds no syscall, userland program, module, or
  device.
- M20 adds `audit_info` (66), `audit_read` (67), `lockdown_get` (68), and
  `lockdown_set` (69). Audit info/read and lockdown set require the initial
  user namespace plus `CAP_SYS_ADMIN` and use the checked copy helpers; the
  getter is public. Info returns a consistent capacity/latest/oldest/overwrites
  snapshot; read returns 1 for a retained sequence and 0 for sequence 0, a
  future sequence, or an overwritten slot. Set is monotonic, rejects values
  above CONFIDENTIALITY with `-EINVAL`, and returns `-EPERM` for a downgrade;
  a rejected privileged write emits `AUDIT_TYPE_LOCKDOWN_PRIVILEGE`.
- M20 makes `container_syscall_allowed()` fail closed for syscall numbers at or
  above 64 when a seccomp filter is active, so the new ABI cannot bypass the
  two-word M16 mask. M21–M32 inherit that rule for calls 70 and 71. The install interface
  and mask semantics for 0–63 are unchanged, and an unfiltered process still
  reaches every call.
- M20 adds the tenth ring-3 program, `m20test.elf`, as Limine module 15. It
  validates the snapshot/read window, exercises idempotent set, a denied
  downgrade, and an invalid level, then forks and confirms that a child in a
  new user namespace receives `-EPERM` for audit info/read, lockdown set,
  the M21 `audit_sync` flush, and the M22 `audit_stream` reader while lockdown
  get still reports the level. It
  runs as pid 21 and exits 0.
- Runs five M20 tests: `audit.snapshot`, `audit.read`, `lockdown.api`,
  `syscall.m20_table`, and `user.m20_program`. The tests run after M19, so the
  lockdown policy is already at CONFIDENTIALITY; they exercise the idempotent
  set, denied downgrade, invalid level, and new-user-namespace privilege
  denial without weakening the M19 gates. M20 adds no module artifact.
- M21 adds the boot-time lockdown parameter in `kernel/lockdown.c`.
  `lockdown_parse_boot()` scans the kernel command line for
  whitespace-separated `lockdown=none|integrity|confidentiality` (or `0|1|2`)
  tokens, takes the maximum valid request, ignores unrelated tokens, and
  returns `-EINVAL` for an unrecognized value without touching policy.
  `lockdown_apply_boot()` runs once after `lockdown_init()` and before module
  loading, raises the level through the monotonic setter, and emits
  `AUDIT_TYPE_LOCKDOWN_BOOT` with the requested and previous levels.
- M21 adds an append-only persistent audit log at `/mnt/audit.log` in
  `kernel/audit.c`. `audit_persist_sync()` writes a 40-byte `KAUDIT10` version-1
  header followed by 48-byte entries, advances a per-boot id read from the
  previous header, appends only records newer than the last successful sync,
  rewrites the header, and calls `vfs_fsync`. The sync is idempotent;
  overwritten ring records advance `dropped`; a failure advances `errors` and
  leaves the retry point unchanged. The effective capacity is the 524,288-byte
  VFS per-file limit (about 10,921 entries); a full file returns `-EIO`.
- M21 adds `audit_sync` (70), which requires the initial user namespace plus
  `CAP_SYS_ADMIN`, returns 0 after flushing, and uses the checked copy path for
  its no-argument signature. The release path syncs once after mounting KFS.
- Runs four M21 tests: `lockdown.boot_policy`, `audit.persist`,
  `syscall.m21_table`, and `user.m21_program`. M21 adds no module artifact and
  no new user program.
- M22 bounds the persistent audit log with rotation and retention in
  `kernel/audit.c`. The active file is `/mnt/audit.log`; before an append that
  would push it past `AUDIT_LOG_ROTATE_BYTES` (16,384), the sync retires
  generation `.3` (adding its record count to `retired`), renames `.2`→`.3`,
  `.1`→`.2`, and the active file→`.1`, then recreates the active file with the
  same boot id and `records=0`. Three generations plus the active file bound
  the log to four files, and a complete 32-record window fits in one
  generation. Statistics gain `rotations` and `retired`; the release path
  reports both as zero because it writes only three records per boot.
- M22 discovers the next boot id across the whole retained chain. The first
  sync of an epoch validates the active file and every generation, takes the
  maximum valid header `boot_id`, and uses `maximum + 1` (or 1 when none is
  valid). Entries keep the id of the boot that produced them, so a retained
  chain can span boots. The id is cached until `audit_persist_reset()`.
- M22 bounds the configured path: `audit_persist_set_path()` requires
  `strlen(path) + 3 <= AUDIT_PERSIST_PATH_MAX` (128) so the highest `.3`
  suffix still fits, returning `-ENAMETOOLONG` otherwise.
- M22 adds the streaming reader `audit_persist_stream(index, entry)`. The index
  is a zero-based position in the retained chain, oldest first (`.3`, `.2`,
  `.1`, active); it skips missing generations, returns 1 with the entry, 0
  past the retained end, `-EINVAL` for a NULL internal pointer, `-ENODEV`
  without VFS, `-EBUSY` when sync or another stream holds the guard, and
  `-EIO` for a short/invalid header or malformed entry. Stream and sync share
  the same guard, so a reader never sees a half-written header.
- M22 adds `audit_stream` (71), which reads one persisted entry by index into
  a `struct uapi_audit_entry` (including its boot id). It requires the initial
  user namespace plus `CAP_SYS_ADMIN`, returns `-EPERM` and advances
  `audit_denials` otherwise, returns `-EFAULT` for a bad output pointer, and
  advances `audit_streams` on every call. `UAPI_SYSCALL_MAX` and
  `UAPI_SYSCALL_M22_MAX` are 71; the two-word seccomp mask still covers 0–63
  and fails closed for 71.
- M22 fixes `kfs_write()` so a partial write no longer implicitly truncates the
  file. Audit sync rewrites its 40-byte header at offset 0 after appending
  entries, and the old implicit shrink would have freed the entry blocks.
  Explicit truncation remains in `kfs_truncate()`.
- Runs four M22 tests: `audit.rotation`, `audit.stream`, `syscall.m22_table`,
  and `user.m22_program`. M22 adds no module artifact and no new user program;
  it extends the reused `m20test.elf` with `audit_stream` pointer/index and
  new-user-namespace privilege probes.
- M23 introduced the compiler stack-canary policy and one global
  `uintptr_t __stack_chk_guard` initialized once from up to ten RDRAND samples
  (or a TSC/address mix), with the low byte cleared and an all-zero value
  replaced by `0x9e3779b97f4a7c00`. The guard was published with a release
  store and never rotated, and `__stack_chk_guard`/`__stack_chk_fail` joined
  the five `kmod_*` helpers in the version-1 module export table
  (`exports=7`). The M23 sample modules contained no instrumented function and
  no canary relocation, so those exports established resolvability only.
- M24 supersedes the compilation and binding policy: kernel and module objects
  build with `-fstack-protector-strong -mstack-protector-guard=tls
  -mstack-protector-guard-reg=fs` and check `%fs:0x28`. The legacy global
  guard and its two exports remain for older global-guard modules.
  `-fstack-protector-strong` is still a heuristic; assembly entry stubs,
  functions without qualifying local objects, and explicitly exempted helpers
  are not instrumented.
- M24 installs a 64-bit boot guard in every `struct percpu`.
  `stack_protector_init()` seeds the BSP slot before serial output,
  `stack_protector_rebind_bsp()` rebinds `MSR_IA32_FS_BASE` after
  `boot_snapshot()` identifies the BSP index, AP entry assembly loads its
  `fs_base` from `struct ap_bootstrap`, and `gdt_load()` preserves and
  restores the base across long-mode segment reloads. The report is
  `stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`.
- M24 gives every scheduler thread its own canary and calls
  `stack_protector_bind_guard(&next->canary)` immediately before
  `context_switch()`, so `%fs:0x28` names the incoming thread for its whole
  run. Two pinned workers prove the guards are nonzero, low-byte zero, and
  distinct.
- M24 makes `__stack_chk_fail` an assembly tail jump to
  `stack_protector_fail()`, so the panic detail reports the real instrumented
  caller, the atomic failure count, and a lock-free `module=<name>` field when
  `kmod_name_for_address()` attributes the return address to a loaded module.
  The ownership range includes `text_end` because a noreturn failure stub can
  be the final text instruction. A canary failure is always fatal, with no
  recovery, logging-only mode, task kill, or retry.
- M24 compiles user programs with `-fstack-protector-strong` against a guard
  at fixed user VA `0x600000`. The loader seeds a per-process canary, maps the
  page read-only, and verifies it; forked children inherit the parent canary,
  and only a fresh load reseeds it. Userland `__stack_chk_fail` exits with
  status `0x5a`, and `m20test.elf` forks a deliberate overflow child whose
  status the parent checks.
- M24 extends `m12sample` with `kmod_stack_probe`, `kmod_stack_guard`, and
  `kmod_canary_overflow`; the module exports ten functions and has 25
  relocations. The self-test scans module text for both GCC TLS forms, calls
  the probes, verifies inclusive `text_start`/`text_end` ownership, and
  unloads the module. Because M19 leaves lockdown at `CONFIDENTIALITY`, the
  self-test loads it through the selftest-only `kmod_load_boot_selftest()`
  entry; normal `kmod_load_boot()` still enforces lockdown.
- M23 added two tests: `stack.canary` verifies the ready/nonzero/low-byte-zero
  global guard, the getter/global agreement, accept-live/reject-`value ^ 1`,
  the zero failure count, the `rdrand`/`tsc` source, one-shot
  reinitialization, and the instrumented 32-byte probe returning `0xb4`;
  `stack.instrumentation` scans the probe's first 256 bytes for a direct
  `call rel32` to `__stack_chk_fail`. M24 retains both and runs five more:
  `stack.percpu` verifies every present CPU's guard and FS base, dispatches a
  cross-CPU callback that reads the MSR and `%fs:0x28`, and checks the
  BSP/legacy/current-guard relationships; `stack.task` proves distinct thread
  canaries and binding; `stack.module` verifies module TLS instrumentation,
  probe values, and ownership; `syscall.m24_table` pins the unchanged 71-call
  ABI and user guard constants; `user.m24_program` checks the read-only
  per-process guard and the canary-overflow child. Separate
  `PANIC_TEST=1 CANARY_TEST=1` and `CANARY_TEST=2` builds exercise the kernel
  and module failure paths. No boot command-line token is added.
- M25 makes module signatures mandatory. The Makefile signs every ET_REL
  module after `ld -r` with a 320-byte trailer appended to the complete ELF:
  `"KMODSIG1"`, version 1, algorithm 1 (RSA-2048 PKCS#1 v1.5 + SHA-256), key id
  1, a 64-bit payload length, a 32-byte SHA-256 digest, and a 256-byte
  signature. The kernel embeds only the 256-byte public modulus and its
  SHA-256 fingerprint
  `f79e1d4f438de3644c8631c582b3b3ae3496f309b1de5db5b46e103257aa81f5`;
  the committed private exponent in `certs/m25-test-key.json` is a mechanism
  test key, not a production trust anchor. `kernel/crypto/sha256.c` provides
  one-shot and streaming hashing, and `kernel/crypto/rsa.c` performs public-only
  bit-serial 2048-bit exponentiation with strict PKCS#1 v1.5 DigestInfo and
  padding checks. The loader verifies after lockdown and before ELF parsing,
  mapping, relocation, or execution, with no release off switch; it reports
  `kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
  increments `signatures_verified`/`signature_failures`, and emits audit type
  32 on denial. Five tests cover the hash vectors, a known-answer RSA
  signature plus mutations, all five signed boot modules and trailer
  mutations, loader denial of unsigned/tampered/malformed/bad-signature
  images, and the unchanged 71-call ABI. The M12 mutation tests retain the
  self-test-only unchecked loader entry; all other loads enforce signatures.
- M26 makes the kernel a relocated PIE. The build uses `-fPIE
  -mcmodel=small`, links with `-static -pie`, and starts the image at
  `. = 0`; `kernel/linker.lds` emits a `PT_DYNAMIC` program header and places
  `.dynamic` before `.data`, with `.got` inputs folded into `.data`.
  `limine.conf` adds `kaslr: yes`, so Limine chooses a page-aligned base in
  `[0xffffffff80000000, 2^64)` and applies every `R_X86_64_RELATIVE` entry.
  Entry assembly reaches the boot stack with `lea rsp, [rel
  kernel_stack_top]`. The generated `.ksymtab` retains link-time addresses;
  `symbols_init()` derives `runtime __kernel_start - link-time
  __kernel_start` and applies that bias on lookup. The module loader anchors
  its eight 4 MiB slots 512 MiB above the kernel image, or 512 MiB below it
  when adding the offset plus the 32 MiB arena would wrap the 64-bit address
  space; the anchor keeps module PC-relative relocations against kernel
  exports within signed 32-bit reach. Six tests cover the runtime base, the
  relocated 256-entry ISR table, symbol rebasing, the module arena, the HHDM
  direct map, and the unchanged 71-call ABI. `tools/check-kaslr.py` gates the
  ELF's dynamic-relocation contract and `tools/check-kaslr-logs.py` requires
  distinct runtime bases across boot logs.
- M27 adds kernel page-table isolation (KPTI). The kernel keeps one complete
  root, `paging_pml4_physical()`, and every ring-0 path runs on it, including
  the scheduler, interrupts, syscalls, and C code. `paging_create_address_space()`
  now builds a minimal process root containing only the lower-half user
  mappings plus a supervisor-only entry set: the page-aligned `.entry.text`
  stubs, the page-aligned IDT, one per-CPU metadata page holding the GDT, TSS,
  and transition fields, the three per-CPU IST stacks, and all 32 scheduler
  thread stacks. Upper-level tables for the kernel half are private to each
  root; destruction frees those tables but never kernel leaf frames. The
  ISR path saves the interrupted CR3, switches to `kernel_cr3`, services the
  exception on the kernel root, then restores the saved CR3 immediately before
  `iretq`. The syscall gate switches to `kernel_cr3` before `syscall_dispatch()`
  and restores `user_cr3` at the end. `usermode_enter()` and
  `usermode_resume()` switch to the published process root at the last possible
  instruction. Per-CPU `%gs` slots hold both roots and locked entry/return
  counters; HHDM mappings are no longer `PAGE_GLOBAL`, so a CR3 write flushes
  direct-map translations. Six tests cover entry layout, the user root,
  supervisor isolation, real ring-3 transitions, non-global HHDM mappings, and
  the unchanged 71-call ABI.
- M28 adds PCID/ASID tagging to the M27 KPTI design. PCID is enabled only when
  CPUID reports both PCID and INVPCID; the BSP and every AP then set
  CR4.PCIDE. PCID 0 is reserved for the kernel root, and each process
  allocates an identifier from bitmap entries 1–4095. The process keeps an
  untagged `root` for walks and publishes `user_cr3 = root | pcid`; entry
  assembly loads the tag at the ring boundary, while every ring-0 path stays
  on untagged PCID 0. `paging_invalidate_pcid()` issues INVPCID type 1 for the
  context, shoots down peers, and only then releases the identifier, so a
  recycled PCID cannot observe stale translations. `paging_flush_tlb()` uses
  INVPCID type 2 (all contexts, including globals) when PCID is active and the
  previous CR4.PGE toggle otherwise. CPUs missing either CPUID bit keep the
  M27 untagged path, which the TCG boots exercise. Six tests cover feature
  gating, allocator lifecycle, tagged-CR3 construction, real ring-3
  transitions, invalidation/fallback behavior, and the unchanged 71-call ABI.
  M28 does not claim a measured performance gain, targeted remote PCID
  shootdowns, or a side-channel evaluation.
- M29 adds supervisor CET-IBT and per-process user CET shadow stacks. The
  kernel compiles with `-fcf-protection=branch`, and `cpu_detect_cet()` reads
  CPUID leaf 7 CET-SS and CET-IBT independently on the BSP and every AP. When
  CET-IBT is present, CR4.CET and `IA32_S_CET = ENDBR_EN` are programmed on
  every CPU while kernel shadow stacks stay deliberately disabled. When
  CET-SS is present, `IA32_U_CET = CET_SHSTK_EN` is programmed with WRSS
  clear, and every user process gets a private 16 KiB shadow stack at
  `0x7000000000`: `vm_shadow_stack_create()` maps
  `PAGE_USER|PAGE_PRESENT|PAGE_DIRTY|PAGE_NX` with write clear, the
  architectural Write=0/Dirty=1 signature identifies the pages, and the
  initial PL3 SSP is `0x7000004000`. `fork` deep-copies the pages rather than
  sharing them copy-on-write and resumes the child at the parent's captured
  SSP; the scheduler saves and restores a per-thread `user_ssp` around
  `context_switch()`. User #CP terminates with status 149 and feeds the CET
  accounting; shadow-stack page faults increment `ss_faults`. Nine tests cover
  CPUID gating, control/MSR setup, #CP decode, mapping and protection, fork
  deep-copy, a software `int $21` status-149 exit, the `/bin/m29test` ring-3
  workload, IBT target behavior, and the unchanged ABI. Hardware CET
  execution is not claimed on this host: QEMU TCG rejects `cet-ss`/`cet-ibt`
  and the KVM i5-7200U CPUID lacks both.
- M30 rotates the TLS stack guard at ring-3 boundaries. `stack_protector.c`
  gains rotate/set/retire/snapshot/report APIs with seven reason counters, and
  every rotation produces a fresh low-byte-zero guard, writes `%fs:0x28`, and
  updates the scheduler thread slot while interrupts are disabled. The
  syscall entry/exit stubs, user-origin interrupt entry/exit stubs, initial
  ring-3 entry, and fork-resume path rotate only at points where no live
  instrumented C frame exists; a canary-instrumented probe proves the new
  value is the active one, then the test-only roundtrip restores the old guard
  before returning to instrumented code. Finished threads retire their guard
  on release, enqueue failure retires the seed, and a new thread receives a
  distinct guard. Userland keeps its per-process guard at `0x600000`, inherited
  unchanged by fork, and the legacy global `__stack_chk_guard` remains fixed
  for modules built against the old ABI. Five tests cover the safe roundtrip,
  real ring-3 syscall rotation, real user-origin IRQ rotation, the
  seed/retire/reseed lifecycle, and the unchanged 71-call ABI. The recorded
  matrix reports 4,769 (BIOS/TCG), 4,771 (UEFI/TCG), 4,737 (BIOS/KVM), and
  4,737 (UEFI/KVM) rotations with `failures=0`; userland rotation is not
  claimed.
- M31 replaces the single fixed module-signing key with an eight-slot
  in-kernel RSA-2048 keyring. `module_keyring_init()` provisions id 1 from the
  compiled-in M25 anchor on every boot; provisioning validates a canonical
  256-byte modulus, recomputes and compares the SHA-256 fingerprint, and
  rejects id 0, duplicate ids, duplicate fingerprints, and any id or
  fingerprint that was ever revoked. Rotation moves the old key to permanent
  `REVOKED` and makes the next key trusted in one locked step, while
  revocation releases no slot so the id and fingerprint stay reserved for the
  boot. `kmod_signature_verify()` reads the trailer key id, acquires that key
  under lock, and performs the existing RSA-2048/PKCS#1 v1.5/SHA-256 check:
  unknown ids fail `EINVAL`, revoked ids fail `EACCES`, and digest/signature
  mismatches still fail `EACCES`. Audit types 33–36 cover provision, rotate,
  revoke, and denial, and signature denials record the trailer id. The key-2
  fixture `m31sample.elf` is signed with `certs/m31-test-key.json` and packed
  into the initramfs as `/bin/m31module`; it is not a Limine module. Six tests
  cover provisioning and rejection, two-key verification, tampering, rotation,
  permanent revocation, and the unchanged 71-call ABI. The final matrix reports
  `capacity=8 trusted=0 revoked=2 provisions=2 rotations=1 revocations=1
  verifications=28 failures=10` in all four cells. Keys are volatile, there is
  no user-visible lifecycle syscall, and persistence, expiry, certificate
  chains, threshold signatures, and a hardware trust root are not claimed.
- M32 adds speculative-execution mitigations. The Makefile builds kernel C
  objects with `-mindirect-branch=thunk-extern
  -mindirect-branch-register` and `kernel/arch/x86_64/retpoline.asm` defines
  fifteen register-specific thunks (`rax`–`r15`); each captures the target on
  the stack, spins on a `pause`/`lfence` trap, replaces the return address
  with the real target, and returns. Module objects use
  `-mindirect-branch=thunk-inline` so they do not depend on the seven-symbol
  export whitelist. `kernel/speculation.c` reads CPUID leaf 7 and, when
  ARCH_CAPABILITIES is enumerated, IA32_ARCH_CAPABILITIES. It records
  IBRS/IBPB, STIBP, SSBD, L1D_FLUSH, MD_CLEAR, RTM, RDCL_NO, IBRS_ALL,
  SSB_NO, MDS_NO, TAA_NO, and TSX_CTRL, and treats an unproven CPU as
  vulnerable. `speculation_apply_controls()` runs from `cpu_apply_controls()`
  on the BSP and every AP: it writes IA32_SPEC_CTRL once with the enabled
  IBRS/STIBP/SSBD bits, disables TSX through IA32_TSX_CTRL when TAA applies
  and TSX_CTRL exists, reads the result back, and refines the VERW decision
  from the observed TSX state. The report requires `cpus_configured` to equal
  the online CPU count. The scheduler issues IBPB when the incoming thread
  belongs to a different process than the outgoing thread. The syscall-exit,
  initial-entry, resume, and ring-3 interrupt-return paths execute VERW
  immediately before CPL3 when the MDS/TAA policy requires it and account a
  skip otherwise; the interrupt path reserves sixteen bytes before aligning
  the stack so the saved CR3 slot is preserved. `speculation_l1tf_vm_entry()`
  runs immediately before `vmx_launch()` and writes IA32_FLUSH_CMD when the
  CPU is L1TF-vulnerable and enumerates L1D_FLUSH. Five `spec:` lines report
  features, capabilities, applied policy, controls, and counters. Six tests
  cover detection/policy consistency, thunk shape and call sites,
  control-bit writability and restoration, IBPB across a real ring-3 process
  switch, one buffer-clear decision per ring-3 exit plus the VM-entry flush,
  and the unchanged 71-call ABI. The recorded KVM cells report IBRS/STIBP/SSBD
  enabled, `mds=clear`, `l1tf=flush`, `ssb=ssbd`, three writable control
  probes, and nine VERW executions; TCG exposes no optional MSR and records
  the retpoline fallback. Neither cell proves a specific transient-execution
  attack is blocked; RSB filling, BHI mitigation, microcode loading,
  AMD-specific alternatives, per-thread STIBP, heterogeneous per-CPU
  detection, performance measurement, and a side-channel regression suite
  were deferred to M38, which now provides a consolidated regression harness
  with the same non-proof scope.
- M33 adds typed CFI. `kernel/cfi.c` maintains 512 typed target records and 32
  executable ranges. Registration is restricted to canonical kernel addresses,
  requires an ENDBR64 prologue, and is idempotent for the same
  address/type pair. `cfi_init()` permanently records `__text_start` through
  `__text_end`; syscall initialization registers every handler as
  `CFI_TYPE_SYSCALL`; module mapping registers its text range plus
  `CFI_TYPE_MODULE_ENTRY` init/exit and `CFI_TYPE_MODULE_EXPORT` exports, and
  unmapping removes both range and targets; live-patch registration adds the
  replacement as `CFI_TYPE_LIVEPATCH`. `cfi_check()` revalidates the canonical
  address, registered range, exact type, and current ENDBR64 bytes inside the
  registry lock, so a target whose text was replaced after registration is
  denied. Denials increment total and per-reason counters, emit
  `AUDIT_TYPE_CFI_DENIED` with the target and requested type, and return
  `EACCES`. Five tests cover registry acceptance/rejection and audit, all 71
  syscall targets including a wrong-type check for each, both live-patch
  replacements, a real module's init/exports plus removal on unload, and the
  unchanged 71-call ABI. The recorded final line is `cfi: targets=73 ranges=1
  checks=... allowed=... denied=92 unregistered=1 type=87 range=2 endbr=0`.
  This is software forward-edge CFI layered on ENDBR64, not a claim of
  hardware CET-IBT execution, backward-edge protection, or coverage of every
  indirect branch in the kernel. The retpoline transformation still protects
  the branch target prediction path, and hardware CET-IBT remains unavailable
  on the recorded TCG and i5-7200U hosts.
- M34 adds Secure Boot detection and policy. `secureboot_probe()` runs before
  `paging_init()` while the UEFI runtime service table is still reachable.
  It invokes `GetVariable` through a temporary page table that identity-maps
  the low 4 GiB, copies the high-half PML4 entries, switches CR3, and clears
  and restores CR4.CET around the call. Missing `SecureBoot`/`SetupMode`
  variables (`EFI_NOT_FOUND`) classify an ordinary UEFI platform as
  `inactive`; a missing system table or runtime service classifies BIOS as
  `unsupported`; `SetupMode=1` is `setup`; and `SecureBoot=1` with
  `SetupMode=0` is `active`. The boot policy is
  `secureboot=off|detect|require`, default `detect`; malformed tokens panic,
  repeated tokens select the strictest, and `require` denies an inactive
  platform with an audit record and a fail-closed panic before self-tests.
  Active Secure Boot raises lockdown to `INTEGRITY`. The test chain uses a
  per-build RSA-2048 self-signed CA, Authenticode-signed Limine and bootstrap,
  BLAKE2b-512 config hashing, and authenticated db/KEK/PK enrollment with PK
  last. Six tests cover parsing, a 15-case policy matrix, state observation,
  audit records, the active lockdown transition, and the unchanged 71-call
  ABI. The private key is test-only and never leaves the build directory.
- M35 adds measured boot. `tpm_probe()` finds the ACPI TPM2 table, requires
  start method 7 (CRB), and drives the device at `control_address - 0x40`
  through the CRB head/tail registers. It requests locality 0, issues bounded
  `TPM2_Startup(CLEAR)` and `TPM2_SelfTest(fullTest=1)`, reads PCRs, and
  extends with the TPM2 one-auth form (`TPM2_ST_SESSIONS` plus an empty
  `TPM_RS_PW` password session). Before bootloader memory is reclaimed,
  `boot.c` copies Limine's TCG2 event log into a 256 KiB kernel buffer. The
  parser validates the `Spec ID Event03` header, learns SHA-256 sizes, walks
  the records, replays PCR 8 (cmdline, kernel path, 16 module paths) and
  PCR 9 (config, kernel bytes, 16 module bytes), and requires each replayed
  digest to equal the TPM value. The kernel measurement log records the build
  ID, command line, Secure Boot state, and five signed module trailer
  digests; its eight-entry chain is computed in full before any hardware
  command, extended into PCR 10, read back, and compared. Without a TPM the
  same chain is retained as software-only. `tpm=off|auto|require` defaults
  to `auto`; malformed tokens panic, repeated tokens select the strictest,
  `off` disables TPM use, and `require` panics before self-tests when no CRB
  exists. Seven tests cover ACPI/CRB discovery, startup/self-test, event-log
  replay, the measurement log, deterministic non-idempotent extend
  semantics, the policy matrix and audit, and the unchanged ABI.
- M36 adds certificate-chain key management and durable tombstones. A fixed
  608-byte `module_key_certificate` carries a 352-byte body (magic, version,
  subject id, depth, validity window, subject modulus, issuer/subject
  fingerprints) and a 256-byte RSA-2048 PKCS#1 v1.5 SHA-256 signature.
  Import requires a trusted issuer at depth 1 or 2, verifies the signature
  over the body, matches the modulus and fingerprint, rejects cycles, and
  rejects depth 3. Windows are half-open on monotonic boot seconds
  (`not_before <= now < not_after`); an expired key becomes terminal
  `EXPIRED` and cannot be acquired, rotated, revoked, or resurrected. A
  checksummed store with a 56-byte header and 352-byte records saves through
  a temporary file, fsync, and rename; load validates size, checksum, every
  record, duplicate ids, linkage, windows, and live-keyring conflicts before
  applying atomically. Six tests cover import and fourteen denials, chain
  depth and leaf-signed module loading, the expiry boundary, persistence,
  seven corrupt-store denials plus tombstone survival, and the unchanged ABI.
- M37 instruments every kernel and module C function. `-fstack-protector-all`
  gives each function a TLS canary check, and `-finstrument-functions` emits
  `__cyg_profile_func_enter/exit` hooks. Between the two links,
  `tools/gen-functions.py` fills the reserved 0x12000-byte `.kfncov` section
  with a sorted table of 3070 link-time function addresses. Boot translates
  them with the runtime PIE bias and builds an 8192-function exact-address
  hash with a 64-entry direct-mapped cache. Each CPU has an 8192-bit coverage
  bitmap, entry/exit counters, a new-function counter, and a recursion flag;
  a global bitmap keeps the unique total, and 16 module slots track a hashed
  2048-bit coverage bitmap over each registered executable text range. The
  callback stubs are assembly ENDBR64 entries to non-instrumented C bodies, so
  bootstrap runs before the TLS guard exists and nested entries are suppressed
  rather than recursing. Seven tests cover real leaf/`strlen` prologues,
  absent-to-covered growth, key-subsystem coverage, recursion suppression,
  per-CPU accounting, module range/coverage register/unregister, and the
  unchanged ABI. A host audit walks every kernel and module C object and
  requires ENDBR64 plus a `%fs:0x28` reference, with 14 documented
  bootstrap/rotation exceptions: 2750 self-test functions across 131 objects
  in the M37 snapshot; the M38 link carries 3103 self-test functions and the
  host audit now covers 2783 functions across 132 objects.
- M38 adds `include/kernel/nospec.h`, an always-inline branchless
  `cmpq`/`sbbq` mask. `nospec_mask(index, limit)` returns all ones only when
  `index < limit`, and `nospec_index()` ANDs the index with the mask so an
  invalid index becomes 0. `syscall_handler()` masks the syscall-table index
  before the lookup while preserving `-ENOSYS` for unknown calls, and
  `kmod_call()` masks the module-export index before `strcmp`.
  `syscall_nospec_masks()` and `kmod_nospec_masks()` expose the probe
  counters, and `syscall_report()` appends `nospec_masks=<n>`. Seven tests
  cover user-root isolation, KPTI/PCID transition accounting, retpoline thunk
  shape, 8,943 exhaustive mask cases, eight invalid syscall dispatches plus a
  missing module export, the `/bin/m38test` privileged-read denial (vector 14,
  exit 142), and 64-sample cache-timing calibration. The self-test tree audits
  2783 functions (2783 ENDBR64, 2769 canaries, 14 documented exceptions); the
  release tree audits 2154 functions (2154 ENDBR64, 2141 canaries, 13
  exceptions).
- M39 adds `kernel/microcode.c` and `include/kernel/microcode.h`. It reads
  Intel's IA32_BIOS_SIGN_ID (MSR 0x8b) with the documented zero/CPUID.1/read
  sequence, takes bits 63:32 as the revision, and records vendor, family,
  model, stepping, revision, and per-CPU agreement. A small family/model/
  stepping table supplies project revision floors for the Intel families this
  project boots; an unknown model is `unknown`, never `patched`. The boot token
  `microcode=off|warn|require` defaults to `warn`; `require` fails closed when
  the signature is unreadable, the model is unknown, an AP is missing or
  disagrees, or any CPU is below the floor. Five tests cover discovery,
  token parsing, at/above/below-floor and unknown-model evaluation, the
  read-only report, and the unchanged 71-call ABI. Audit types 44 and 45
  record state and denial, and the self-test-only
  `microcode_test_revision=<hex>` override makes the fail-closed path
  executable under QEMU. M39 does not load or verify microcode.
- M40 adds `kernel/arch/x86_64/rsb.asm`, `kernel/tests/m40_tests.c`, and
  `include/kernel/m40_tests.h`. The 27-byte `__rsb_fill` sequence executes 32
  architectural calls with `pause`/`lfence`, discards the pushed addresses,
  and returns; it is invoked on every context switch, every ring-3 exit, and
  before VM entry. The fill is skipped only under enhanced IBRS without
  `ARCH_CAP_RSBA`, and every fill or skip is counted per reason. BHI decode
  reads `ARCH_CAP_BHI_NO` (bit 20) and CPUID.7.2:EDX bit 4; `BHI_DIS_S` is
  attempted only for an enumerated Intel control, requires a successful
  readback, and restores the previous `IA32_SPEC_CTRL` on failure. Five tests
  pin the linked sequence, exercise all three fill reasons and the pure
  fill/skip helper, check both BHI decoders against a fresh CPUID read, cover
  the complete control-gating matrix and state names, and pin the unchanged
  71-call ABI. M40 does not prove that a transient-execution attack is
  blocked, and no live cell can exercise a successful `BHI_DIS_S` write.
- M41 adds `uapi/specprobe.h`, `user/specprobe.c`, `kernel/tests/m41_tests.c`,
  and `include/kernel/m41_tests.h`. `/bin/specprobe` runs from the initramfs
  with its mode in `argv[0]`: `control` proves the Flush+Reload harness can
  see a known cached userspace line, `v1` compares an unmasked conditional
  gadget with a branchless `cmova` masked model, `v2` is a best-effort BTB
  probe, and `contract` pins the bounded trial and error contract. The probe
  writes a packed 128-byte record with magic `0x53455031`, version 1, and an
  FNV-1a checksum at offset 120; the kernel validates the record, the PID, the
  userspace target bound, and the trial count. Four tests cover the harness,
  v1, v2, and contract/ABI behavior. On KVM v1 leaks 256/256 unmasked and
  0/256 masked; v2 records `inconclusive/no-signal`; QEMU TCG has no
  speculation model and v1/v2 must report `inconclusive/no-speculation`
  instead of a fabricated result. M41 does not scan kernel memory, does not
  receive a kernel address or secret, and does not prove attack resistance.
- M42 adds `uapi/spec.h`, `kernel/tests/m42_tests.c`, and
  `include/kernel/m42_tests.h`, and extends the syscall table, speculation
  core, process state, audit types, probe ABI, and probe program. Calls 72/73
  raise `UAPI_SYSCALL_MAX` to 73 while the M24–M41 historical bounds stay at
  71. `spec_info` returns a fixed 192-byte snapshot; `spec_control` stores only
  the caller's SSBD policy (AUTO/ON for any process, OFF for uid 0 and denied
  under confidentiality lockdown) and audits changes/denials. The scheduler
  applies the incoming policy before IBPB handling, restores the kernel
  default when leaving, and inherits the policy across fork. `/bin/specprobe`
  mode 5 exercises ring-3 info/control, inheritance, invalid policy, and
  non-root denial. KVM reads the SSBD MSR back across ON/OFF/AUTO and
  leave-process transitions; TCG records skips because it does not model
  SSBD. M42 does not add a general
  mitigation switch and does not prove attack resistance.
- M43 adds `include/kernel/aes_gcm.h`, `include/kernel/keyseal.h`,
  `include/kernel/m43_tests.h`, `kernel/aes_gcm.c`, `kernel/keyseal.c`, and
  `kernel/tests/m43_tests.c`, and extends the TPM CRB path, key-store
  export/import, audit types, release boot, harness, and Makefile. AES-256-GCM
  encrypts the M36 store with a random data key; the data key is sealed to
  PCR 7/10 by default and the 80-byte envelope header is GCM AAD.
  `keyseal=off|auto|require` defaults to `auto`; `require` fails closed on a
  missing TPM, policy mismatch, authentication failure, or unavailable
  persistent storage, while `auto` reports a plaintext fallback as `unsealed`.
  The tests cover NIST vectors, the four-record seal/open/reimport cycle, all
  mutation classes, policy parsing, PCR mismatch, and both require branches.
  M43 keeps the ABI at 73, adds no syscall and no Limine module, and does not
  claim hardware key custody, runtime-memory sealing, or anti-rollback.
- M44 adds `include/kernel/attest.h`, `include/kernel/m44_tests.h`,
  `kernel/attest.c`, `kernel/tests/m44_tests.c`, `uapi/attest.h`,
  `user/attestprobe.c`, `user/include/attest_probe.h`, and
  `tools/verify-quote.py`, and extends the TPM CRB path, syscall table, audit
  types, KFS mount capacity, initramfs, harness, and Makefile. The
  endorsement-hierarchy ECDSA P-256 AK signs TPM2_Quote over the caller's nonce
  and PCR selection; `attest_quote` (74) returns a versioned 176-byte header,
  the AK public area and fingerprint, the selected PCR values, the raw
  `TPMS_ATTEST`, and the raw `TPMT_SIGNATURE`; `attest_log` (75) pages the TCG2
  and kernel measurement logs in bounded chunks. Quote generation is
  serialized and audited as types 50/51. `/bin/attestprobe` writes a KFS bundle
  and the dependency-free verifier checks the ECDSA signature, nonce, PCR
  digest, and both log replays. M44 raises the ABI to 75, pins the M42/M43
  bounds at 73, adds no Limine module, and does not expose the test backend
  through the syscall ABI or claim a remote service or hardware TPM.
- M45 adds `include/kernel/revocation.h`, `include/kernel/m45_tests.h`,
  `kernel/revocation.c`, `kernel/tests/m45_tests.c`, `uapi/revocation.h`,
  `user/revocationctl.c`, `modules/m45sample.c`, and
  `tools/make-revocation-fixtures.py`, and extends the module keyring,
  keyseal, syscall table, audit types, boot path, initramfs, harness, and
  Makefile. An 80-byte `KREVB001` header, 40-byte key-id/fingerprint entries,
  and a 256-byte RSA-2048 PKCS#1 v1.5 SHA-256 signature form a bounded bundle
  signed by a compiled-in revocation key separate from the M25 anchor.
  `/mnt/revocations.bundle` is applied before module loading;
  `revocation_apply` (76) applies or queries for root in the initial user
  namespace. The key store keeps the M36 header/records and appends a 56-byte
  `MKREV001` trailer with the serial, tombstones, and a SHA-256 checksum; a
  failed persistence step rolls back the in-memory serial and slots.
  `/bin/revocationctl` drives the syscall from ring 3. M45 raises the ABI to
  76, pins the M44 bound at 75 and M42/M43 at 73, adds no Limine module, and
  does not claim an online CRL/OCSP service, transparency log, wall-clock
  expiry, or recovery from a compromised revocation key.
- M46 adds `include/kernel/m46_tests.h`, `kernel/tests/m46_tests.c`,
  `tools/make-prod-key-hierarchy.sh`, `tools/make-secureboot-anchor.py`, and
  `tools/sign-boot-chain.sh`, and extends `include/kernel/secureboot.h`,
  `kernel/secureboot.c`, `kernel/main.c`, `include/kernel/config.h`,
  `uapi/syscall.h`, `Makefile`, `tools/make-secureboot-image.sh`,
  `tools/sign-pe.py`, and `tools/test-qemu.sh`. The build compiles exactly one
  public production-certificate SHA-256 fingerprint and subject; at boot the
  kernel reads the UEFI `db` variable, walks `EFI_SIGNATURE_LIST` X.509
  entries, skips the 16-byte owner, and classifies the anchor as `production`,
  `test`, or `unknown`. `secureboot=production` requires active Secure Boot
  and the compiled production anchor; `PROD_SB=1` fails before emitting an
  image when the hierarchy is missing, broken, or test-labelled.
  `sign-boot-chain.sh` verifies the chain, PE-signs Limine and the bootstrap,
  keeps KMODSIG1 module signatures independent, signs a chain manifest, and
  emits PK/KEK/db `.auth` payloads; rotation trusts old and new release
  certificates in `db` while signing with the new key. M46 keeps the ABI at
  76, adds no syscall, no Limine module, no user program, and no initramfs
  entry, and does not claim an HSM, an automated operator ceremony, kernel
  firmware-key management, UEFI revocation, or protection from a compromised
  build host.
- Binds PCI class `0x03` to the Limine framebuffer through a display driver
  that records the physical address, geometry, pitch, and bits per pixel; the
  M1 framebuffer console remains the output path.
- Release builds initialize PCI, the IOMMU, DMA, the block layer, the four
  drivers, and then `net_init()` with loopback, virtio-net, and the e1000
  driver, report hotplug/AER and network capabilities, mount the initramfs
  root, prefer virtio-blk `vda` (falling back to `ata1`), format it if needed,
  run fsck, mount KFS at `/mnt`, increment and fsync `/mnt/persist`, load
  `/boot/m12sample.elf`, initialize the TLS stack protector, start the EEVDF
  scheduler on all four CPUs, initialize
  the container core with an empty pool and zero rootfs counters, initialize
  the tracing facility disabled, detect VMX/EPT and initialize the
  virtualization subsystem, initialize the audit ring, apply the boot lockdown
  parameter (default `NONE`), initialize persistent audit storage with
  rotation and streaming, initialize
  live patching with zero sites, enable
  interrupts, launch the separate init module, wait for status 0, sync the
  audit ring to `/mnt/audit.log`, print
  `M52 boot complete; KASLR-relocated PIE kernel active; coverage
  instrumentation with normalized per-CPU PC/edge tables and checksummed
  serial reports active; interrupt affinity
  with per-bridge _PRT and bridge/root/swizzle route sources plus MSI
  destination updates active; TPM-sealed key store with AES-256-GCM and PCR
  7/10 policy active; signed revocation bundles with
  monotonic serials and persistent tombstones active; remote attestation with
  nonce-bound TPM 2.0 quotes and event-log retrieval active; microcode revision
  policy validated; RSB filling and BHI policy active; user-space Spectre-v1/v2
  exploit-regression probes with positive controls and explicit TCG
  no-speculation reporting active; speculation status/control ABI 85 with
  per-process SSBD policy and scheduler apply/restore active; measured boot with
  TPM 2.0 CRB PCR read/extend and Limine TCG2 event-log replay active; UEFI
  Secure Boot detection, production-anchor verification, key rotation, and
  fail-closed require/production policy active; atomic execve with bounded
  argv/env, close-on-exec descriptors, and immutable image pages active;
  signals 1-31 with sigaction, sigprocmask, sigpending, kill, and sigreturn,
  validated signal frames, per-process dispositions, masks, and pending sets,
  default actions, fault delivery, and exec reset active; thread groups with
  clone, futex, and set_tid_address, per-thread TLS and join words, and
  multi-CPU user execution active; bind mounts with recursive and read-only
  views and bounded overlays with copy-up and whiteouts active; typed
  forward-edge CFI active for syscall, module, and live-patch indirect
  targets; kernel page-table isolation active; PCID/INVPCID tagging active
  where supported; supervisor CET-IBT and user CET shadow stacks active where
  supported; ring-3 init exited status=0; user/mount/PID/network/UTS/IPC
  namespaces active; VFS/KFS active; PCI/drivers active; IOMMU/hotplug/AER
  active; Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active; loadable modules
  active; EEVDF scheduler active on 4 CPUs; container core ready; per-process
  chroot and container rootfs seeding active; VMX/EPT virtualization
  initialized; audit/lockdown policy active; user-visible audit/lockdown ABI
  active; boot lockdown parameters and persistent audit log active; log
  rotation and streaming active; TLS stack canaries with per-CPU/per-thread
  guards, per-transition rotation, and userland instrumentation active;
  exhaustive -fstack-protector-all/-finstrument-functions function-entry
  coverage active; speculative-index masking and the side-channel regression
  suite active; RSA-2048/SHA-256 module signatures, certificate-chain
  verification, key validity windows, persistent key-store tombstones, and
  key provisioning/rotation/revocation enforced; speculative-execution
  mitigations active (IBRS/IBPB/STIBP/SSBD where enumerated, retpoline
  indirect branches, RSB filling, assessed BHI policy, MDS/TAA/L1TF policy);
  live patching ready; tracing
  ready, idling`, and halt
  in the idle
  threads with the LAPIC timers running. The release build does not start `m6test.elf`,
  `m7test.elf`, `m11test.elf`, `m13test.elf`, `m14test.elf`, `m15test.elf`,
  `m16test.elf`, `m17test.elf`, or `m20test.elf`; those are exercised by the
  self-test suite,
  and the seven M18, nine M19, five M20, four M21, four M22, two M23, five
  M24, five M25, six M26, six M27, six M28, nine M29, five M30, six M31, six
  M32, five M33, six M34, seven M35, six M36, seven M37, seven M38, five M39,
  five M40, four M41, five M42, six M43, six M44, five M45, five M46, and six
  M47 tests are
  kernel-only
  (except for the reused M20 ring-3 workload, the M29/M30 `/bin` ring-3
  workloads, the M38 `/bin/m38test` probe, the M41/M42 `/bin/specprobe`
  harness workloads, the M44 `/bin/attestprobe` workload, the M45
  `/bin/revocationctl` plus `/bin/m45module` workloads, and the M47
  `/bin/exectest` and its exec-target fixtures; M32 reuses `/bin/m30test`).
- Seven M48 signal tests drive the initramfs-only `/bin/sigtest` process in
  six modes (delivery, mask, default, kill, fault, exec-reset); the seventh
  test checks the live ABI and the section-wide leak deltas.
- Six M49 thread tests drive the initramfs-only `/bin/threadtest` process in
  seven modes (clone, shared VM, futex, exit, leader-exit, SMP run, and TLB);
  the seventh test checks the live ABI and the section-wide leak deltas.
- Seven M50 mount tests drive the initramfs-only `/bin/mounttest` process:
  six scenarios (directory, file, and namespace binds; overlay read, copy-up,
  and whiteout) and the ABI/leak check, which also records the mount-table
  exhaustion and overlay-rejection assertions.
- Six M51 tests exercise the live e1000 INTx and e1000e MSI/MSI-X paths plus a
  test-only ACPI AML fixture. They cover mask validation and destination
  programming, real delivery before and after an affinity move, MSI and
  MSI-X destination updates, bridge `_PRT` resolution, root/swizzle fallback,
  and the unchanged 85-call ABI.
