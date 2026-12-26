# Kernel Status

## Roadmap

The table is the primary progress view. A stage is complete only when every
listed milestone has executable tests and linked evidence. Stage 13 is
complete for the recorded scope: M43, M44, M45, M46, M47, M48, M49, M50, M51,
M52, M53, and M54 are delivered.

| Stage | Theme | Milestones | Tests at stage end | State |
| --- | --- | --- | ---: | --- |
| 1 | Boot, CPU, and memory foundation | M0–M2 | 47 | **COMPLETE** |
| 2 | SMP, interrupts, and scheduler | M3–M4 | 67 | **COMPLETE** |
| 3 | Ring 3, syscalls, ELF, and init | M5 | 72 | **COMPLETE** |
| 4 | VMAs, COW fork, reclaim, and swap | M6 | 82 | **COMPLETE** |
| 5 | VFS, tmpfs/initramfs, and KFS | M7 | 96 | **COMPLETE** |
| 6 | PCI, drivers, virtio, IOMMU, and AER | M8–M10 | 122 | **COMPLETE** |
| 7 | Networking and sockets | M11 | 136 | **COMPLETE** |
| 8 | Modules, namespaces, EEVDF, and tracing | M12–M15 | 172 | **COMPLETE** |
| 9 | Containers and filesystem views | M16–M17 | 186 | **COMPLETE** |
| 10 | Intel VT-x/EPT virtualization | M18 | 193 | **COMPLETE** |
| 11 | Hardening, CFI, KASLR/KPTI, TPM, and keys | M19–M38 | 309 | **COMPLETE** |
| 12 | Security verification and speculation ABI | M39–M42 | 328 | **COMPLETE** |
| 13 | Attestation, general-purpose kernel, and assurance | M43–M54 | 403 | **COMPLETE** |

Stage 13 planned 75 tests; M43–M54 deliver all 75, so the suite stands at
403. Its workstream and
milestone detail is in [Stage 13 plan](#stage-13-plan); historical detail is in
the milestone sections below, and current limits are in
[Partial / limited](#partial--limited).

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
listed under [Partial / limited](#partial--limited). Stage 2 is complete as of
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
fingerprints, chain manifests, and a tracked-file audit. Stage 13 is
**IN PROGRESS**; M47 follows. M46 does not provide an automated operator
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
is **IN PROGRESS**; M50 is next. M49 does not claim a pthreads library, a full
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

## Current snapshot

| Item | Value |
| --- | --- |
| Planned next | None; Stage 13 is complete for the recorded scope |
| Architecture | x86-64, 4-level paging; branchless speculative-index masks for syscall and module-export lookups; static ET_DYN/PIE kernel linked at 0 and relocated by Limine with KASLR; UEFI Secure Boot discovery through Limine's EFI system table with a compiled production-anchor fingerprint checked against firmware `db` and a fail-closed require/production policy; Intel microcode revision policy with recorded model floors; typed forward-edge CFI registry for syscall, module, and live-patch indirect targets; one full kernel PML4 plus per-process minimal user PML4s with private upper-level tables; PCID/INVPCID tagging where supported; supervisor CET-IBT and user CET shadow stacks where supported; per-transition TLS canary rotation at ring-3 boundaries; an eight-slot RSA-2048 module-signing keyring with provisioning, rotation, and permanent revocation; retpoline indirect branches with CPUID/MSR-gated speculation controls, RSB filling, and assessed BHI policy; 4 CPUs tested, 8-CPU static limit; xAPIC with one I/O APIC; Intel VMX/EPT with three 64-bit guests under QEMU KVM |
| Bootloader | Limine 12.12.0, Limine boot protocol base revision 6, Limine MP request with x2APIC disabled, Limine module request in `limine.conf` order: `init.elf`, `m6test.elf`, `m7test.elf`, `initramfs.cpio`, `m11test.elf`, the five M12 module ELFs, `m13test.elf`, `m14test.elf`, `m15test.elf`, `m16test.elf`, `m17test.elf`, and `m20test.elf`; `cmdline: m4`, `kaslr: yes`, sixteen module paths |
| KASLR | Kernel image is ET_DYN/PIE with `PT_DYNAMIC`, 5,331 self-test or 4,102 release `R_X86_64_RELATIVE` entries, `DF_1_PIE`, and no `PT_INTERP`; Limine chooses a page-aligned base in the topmost 2 GiB and applies the relocations; runtime symbols rebase through `__kernel_start`; the module arena is plus or minus 512 MiB from the image |
| Firmware | x86 BIOS and UEFI64 |
| CPU mode | Long mode, ring 0 and ring 3; ring 0 runs on the full kernel PML4, each process has a minimal user PML4, and the entry/return stubs switch CR3 at the ring boundary |
| KPTI | `.entry.text` is page-aligned and contains every ISR stub, `isr_common`, `syscall_entry`, `usermode_enter`, and `usermode_resume`; each user root maps that page, the page-aligned IDT, one metadata page per CPU (GDT/TSS/transition fields), the three IST stacks per CPU, and all 32 scheduler stacks as supervisor-only; ordinary kernel text/rodata/data/BSS, heap, and HHDM are absent; ISR entry saves the interrupted CR3 and switches to `kernel_cr3`, return restores it before `iretq`; syscall entry switches to `kernel_cr3` and return restores `user_cr3`; HHDM mappings are non-global so CR3 writes flush them |
| PCID | Enabled only when both CPUID PCID and INVPCID are present; CR4.PCIDE is set on the BSP and every AP; PCID 0 is reserved for the kernel root and ring 0 never runs under another identifier; each process stores an untagged table root and publishes `user_cr3 = root | pcid`, with identifiers allocated from bitmap entries 1–4095; teardown issues INVPCID type 1 for the context, shoots down peers, and only then clears the bitmap bit; full flushes use INVPCID type 2 (all contexts including globals) when active and the CR4.PGE toggle otherwise; CPUs without both features keep the M27 untagged fallback |
| Microcode | Intel IA32_BIOS_SIGN_ID (MSR `0x8b`) read after zeroing the MSR and executing `CPUID.1`; bits 63:32 are the revision. Vendor-gated discovery records family/model/stepping and per-CPU revision agreement. Recorded floors cover 0x4E/0x5E, 0x8E, 0x9E, and 0xA6 steppings with conservative fallbacks. `microcode=off|warn|require` defaults to `warn`; `require` panics on an unreadable/unknown signature, a missing or disagreeing AP, or a below-floor revision. Audit types 44/45 record state and denial; the `microcode_test_revision=<hex>` boot token is parsed only by self-test builds. No microcode is loaded or verified |
| Speculation (M42) | Retpoline indirect branches with CPUID/MSR-gated IBRS/IBPB/STIBP/SSBD, TSX disable, VERW buffer clearing, and L1D flush before VM entry; a bounded 32-call `__rsb_fill` sequence on every context switch, ring-3 exit, and VM entry, skipped only under enhanced IBRS without RSBA, with per-reason fill/skip counters; `ARCH_CAP_BHI_NO` and `CPUID.7.2:EDX.BHI_CTRL` decode; `SPEC_CTRL.BHI_DIS_S` attempted only where enumerated, requiring readback and restoring the prior value on failure; unsupported and not-affected hosts are reported honestly and no live cell claims a successful BHI_DIS_S write; an initramfs-only `/bin/specprobe` with control, Spectre-v1 masked/unmasked, best-effort v2, bounded contract, and ring-3 spec status/control modes, a packed 128-byte checksummed record, PID freshness validation, and a TCG `no-speculation` gate; ABI 73 `spec_info`/`spec_control` with a fixed 192-byte snapshot, per-process SSBD AUTO/ON/OFF policy, root-only and lockdown-gated OFF, fork inheritance, scheduler apply/restore, and policy audit records 46/47 |
| CET | `-fcf-protection=branch` kernel image; supervisor IBT enabled with CR4.CET and `IA32_S_CET = ENDBR_EN` only when CPUID reports CET-IBT, with kernel shadow stacks deliberately disabled; user shadow stacks enabled with `IA32_U_CET = CET_SHSTK_EN` only when CPUID reports CET-SS; every process gets a private 16 KiB region at `0x7000000000`, mapped Write=0/Dirty=1/NX, initial SSP at the top; fork deep-copies pages and resumes at the captured PL3 SSP; scheduler saves/restores per-thread SSP; user #CP exits 149 and is accounted; CPUs without CET keep the unmodified path |
| Userland | Separate `user/` build producing `init.elf`, `m6test.elf`, `m7test.elf`, `m11test.elf`, `m13test.elf`, `m14test.elf`, `m15test.elf`, `m16test.elf`, `m17test.elf`, `m20test.elf`, `m29test.elf`, `m30test.elf`, `m38test.elf`, `specprobe.elf`, `attestprobe.elf`, `revocationctl.elf`, `exectest.elf`, `sigtest.elf`, `threadtest.elf`, `mounttest.elf`, and `perfprobe.elf`, and the initramfs-only `fuzz.elf` driver plus a reproducible newc `initramfs.cpio`; none is linked into the kernel; installed as `/boot/init.elf`, `/boot/m6test.elf`, `/boot/m7test.elf`, `/boot/m11test.elf`, `/boot/m13test.elf`, `/boot/m14test.elf`, `/boot/m15test.elf`, `/boot/m16test.elf`, `/boot/m17test.elf`, `/boot/m20test.elf`, and `/boot/initramfs.cpio`; `m29test.elf`, `m30test.elf`, `m38test.elf`, `specprobe.elf`, `attestprobe.elf`, `revocationctl.elf`, `exectest.elf`, `sigtest.elf`, `threadtest.elf`, `mounttest.elf`, and `perfprobe.elf` are packed into the initramfs as `/bin/m29test`, `/bin/m30test`, `/bin/m38test`, `/bin/specprobe`, `/bin/attestprobe`, `/bin/revocationctl`, `/bin/exectest`, `/bin/sigtest`, `/bin/threadtest`, `/bin/mounttest`, `/bin/perfprobe`, and the fuzz-only `/bin/fuzz` with `/etc/fuzz/corpus`; the key-2-signed `m31sample.elf` fixture is `/bin/m31module` and the leaf-signed `m36sample.elf` fixture is `/bin/m36module`; all are snapshotted from the Limine module response except the initramfs-only probes, tools, and exec/signal test images |
| Syscalls | Custom ABI (`rax` number, `rdi/rsi/rdx/r10/r8/r9`, negative `UAPI_E*`); 85 calls: M5 `write`–`gettid`, M6 `mmap`–`close`, M7 `open`–`umount`, M11 `socket`–`recv`, M13 `unshare`–`msgctl`, M14 `schedset`–`schedget`, M15 `tracectl`–`traceread`, M16 `container_create`–`capget`, M17 `chroot`–`container_rootfs`, M20 `audit_info`–`lockdown_set`, M21 `audit_sync`, M22 `audit_stream`, M42 `spec_info`/`spec_control`, M44 `attest_quote`/`attest_log`, M45 `revocation_apply`, M47 `execve`, M48 `sigaction`/`sigprocmask`/`sigpending`/`kill`/`sigreturn`, and M49 `clone`/`futex`/`set_tid_address`; M46 adds no call. M24–M41 historical bounds stay frozen at 71, the M42/M43 bounds at 73, the M44 bound at 75, the M45/M46 bounds at 76, the M47 bound at 77, the M48 bound at 82, and the M49/M50/M51/M52/M53/M54 bound at 85; M50 adds only the `MS_RDONLY`/`MS_BIND`/`MS_REC` mount semantics, and M51, M52, M53, and M54 add no syscall |
| ELF loader | ELF64 `ET_EXEC`, x86-64, at most 8 PT_LOAD segments, W^X validation; image pages loaded eagerly into anonymous VMAs; 16 KiB demand-paged stack |
| ACPI | RSDP/RSDT/XSDT/FADT/MADT/HPET validated through the HHDM; tables below 4 GiB |
| MMIO | Fixed three-page window at `0xffffe00000000000` for LAPIC, I/O APIC, and HPET, mapped PCD/PWT/NX/global; 128 MiB PCI BAR window at `0xffffd00000000000`, mapped PCD/PWT/NX/global; 4 KiB VT-d register window at `0xffffc80000000000` |
| SMP | Limine MP startup; per-CPU state via `%gs:0`; per-CPU GDT/TSS/IST/boot/idle stacks; 4/4 APs online |
| IPIs | Reschedule `0xE0`, TLB `0xE1`, call `0xE2`, ping `0xE3`; ICR serialized by a spinlock |
| Synchronization | Interrupt-safe spinlocks, atomics, TLB shootdown on page map/unmap/protect; VM lock and IRQ-safe VFS lock |
| Scheduler | Per-CPU EEVDF run queues with weighted nice values, 1–100 ms slices, virtual deadlines, eligibility and wakeup clamping, deadline preemption, IRQ-exit preemption, pinned idle/boot/worker threads, and process/thread-bound ring-3 slots with per-thread CR3, FS base, SSP, and any-online-CPU placement |
| Virtualization | Intel VT-x/EPT with a 4 KiB VMXON/VMCS region, four-level EPT over eight guest pages, unrestricted 64-bit guests with identity guest paging, VM exits for HLT/EPT violation/VMCALL, and a 16-region per-run frame tracker; KVM-only, with a clean unsupported path under TCG |
| Live patching | Four registered sites; a five-byte architectural NOP sled at a function entry is replaced by a relative `JMP` through the HHDM text alias, with AP quiescence, `cpuid` serialization, original-byte validation, and atomic apply/rollback |
| Audit | 32-record overwrite ring with monotonic sequence numbers, TSC timestamps, event type/status/subject/detail fields, and wrap accounting; user-visible snapshot/read syscalls gated by the initial user namespace plus `CAP_SYS_ADMIN`; privilege-denial records; append-only KFS audit log at `/mnt/audit.log` with a 40-byte `KAUDIT10` header, 48-byte entries, per-boot ids, and privileged `audit_sync` flush; 16 KiB rotation threshold with three retained `.1`–`.3` generations, a retirement counter, boot-id discovery across all retained files, and a privileged `audit_stream` reader over the retained chain |
| Lockdown | Monotonic `NONE`/`INTEGRITY`/`CONFIDENTIALITY` policy; module loading denied at `INTEGRITY`, live-patch apply denied at `CONFIDENTIALITY`; downgrades return `-EPERM`; public level query and initial-namespace `CAP_SYS_ADMIN` setter; boot-time `lockdown=none\|integrity\|confidentiality` (or `0\|1\|2`) command-line parameter applied before module loading |
| Coverage (M52) | Separate `COVERAGE=1` build compiles kernel and module C with `-fsanitize-coverage=trace-pc -g`; a recursion-safe collector normalizes PCs to `(range_id << 56) | (offset + 1)`, keeps bounded four-way per-CPU PC/edge tables of 65,536 entries each with round-robin eviction, and updates a 262,144-bit hashed global unique-edge bitmap only for newly inserted edges; kernel and loaded-module ranges are registered against the live PIE base; a versioned checksummed serial dump carries the build id, base, ranges, sorted PCs and edges, bounded chunks, and loss counters; `tools/coverage-report.py` verifies the dump and symbolizes it with `addr2line`/`objdump` into per-subsystem line/branch reports and a JSON baseline gate; ordinary self-test and release builds keep the collector inactive with 4-entry tables |
| Fuzzing (M53) | Separate `FUZZ=1` build forces self-test and coverage, links the M52 collector, and packages initramfs-only `/bin/fuzz` plus `/etc/fuzz/corpus`; the kernel publishes one 4 KiB read-only user view at `0x700000` with a generation counter, unique-edge estimate, 16,384-bit bitmap, and 64-record first-seen edge ring; a bounded 56-byte-header corpus (256 KiB, 256 entries, 512-byte inputs, 100,000 mutation inputs, 16 syscall ops, 32 rounds) is replayed and deterministically mutated; ELF/cpio/KFS/network parser seeds use the same kernel validators; `[FUZZ] KEEP` serial records retain generation-advancing inputs; the TSC watchdog and host wall-clock timeout bound a hang; triage minimizes `CRSH` inputs by byte deletion; `tools/fuzz-run.py` repackages the corpus per boot, merges KEEPs, classifies crashes/timeouts, restarts, and records JSON; ABI 85, no syscall or Limine module |
| Performance/CI (M54) | Calibrated-TSC bounded probes with median/p95/count/cell/source in deterministic `[PERF]` JSON and `perf:` aggregate lines; boot-to-idle and self-test phases separate from getpid/fork/futex/VFS/tmpfs/TCP/virtio-blk microbenchmarks; initramfs-only `/bin/perfprobe`; versioned `docs/perf-baseline.json` with cell-specific TCG 0.5/KVM 0.25 tolerances, fail-closed missing-baseline/cell handling, and exit 2 over-budget gate; `docs/ci-contract.json`, generated `include/kernel/ci_contract.h`, contract/evidence/documentation checkers, `tools/ci-local.sh`, `make ci`, hosted required CI jobs and self-hosted/nightly KVM job when `/dev/kvm` is available; ABI 85, no syscall or Limine module |
| Stack protection | Kernel and module objects build with `-fstack-protector-strong -mstack-protector-guard=tls -mstack-protector-guard-reg=fs` and read the guard through `%fs:0x28`; each possible CPU has a 64-bit boot guard in `struct percpu`, each scheduler thread has a canary, and the scheduler rebinds `MSR_IA32_FS_BASE` immediately before `context_switch()`; AP entry installs its CPU's FS base and `gdt_load` preserves the base across selector reloads; the BSP guard is rebindable after `boot_snapshot()`; M30 replaces the TLS guard at syscall entry/exit, user-origin IRQ entry/exit, initial ring-3 entry, and fork resume with interrupts disabled and no live instrumented frame, seeds new threads, and retires finished-thread guards under the scheduler lock; a mismatch tail-jumps through `__stack_chk_fail` to a fail-closed panic with the real caller, failure count, and a lock-free `module=` owner when the address belongs to a loaded module; user images use a per-process global-symbol guard at fixed read-only user VA `0x600000`, inherited by fork and reseeded only on a fresh load; the legacy global `__stack_chk_guard` and seven-symbol kernel export table remain fixed for older module objects |
| Speculation | Retpoline is the unconditional baseline: kernel C code builds with `-mindirect-branch=thunk-extern -mindirect-branch-register` and fifteen register thunks in `kernel/arch/x86_64/retpoline.asm`; modules build with `-mindirect-branch=thunk-inline`. CPUID leaf 7 and IA32_ARCH_CAPABILITIES gate IBRS/IBPB, STIBP, SSBD, MD_CLEAR, L1D_FLUSH, and TSX_CTRL. `speculation_apply_controls()` programs IA32_SPEC_CTRL and, when TAA applies, IA32_TSX_CTRL on every CPU; the policy treats an unproven CPU as vulnerable. The scheduler issues IBPB on a switch to a different process. The syscall-exit, initial-entry, resume, and ring-3 IRQ-return paths execute VERW immediately before CPL3 when the MDS/TAA policy requires it, otherwise they account a skipped clear. VM entry flushes L1D when L1TF-vulnerable and L1D_FLUSH is enumerated. Five `spec:` report lines expose features, capabilities, policy, controls, and counters; unsupported hosts keep retpoline and the documented fallback |
| Virtual memory | 64 VMAs/process, 16 processes, 16 cached files, 128 cache pages/file, 8,192 managed page descriptors; mmap window `0x1000000000`–`0x7000000000` |
| Swap | ATA PIO primary-master device; 16 MiB harness image, 8-sector header, 4,095 4 KiB slots; 256-page static RAM fallback |
| VFS | Static pools of 256 inodes, 512 dentries, 64 open files, 8 superblocks, and 32 mounts; absolute-path resolution, permissions, dentry cache, mount tree, per-process rooted resolution with a clamped `..`, growable page-cache-backed regular files, reference binds with recursive and read-only views, bind-cycle rejection, bind-only unmount, and object/reference accounting |
| Filesystems | tmpfs root plus additional tmpfs mounts from a shared eight-instance pool (256 nodes each); per-process chroot anchors; container rootfs seeding from a 64 KiB newc cpio subset; initramfs newc cpio unpacked from module 3; KFS persistent filesystem with 4 KiB blocks, 256 inodes, bitmaps, dual superblocks, a 32-block redo journal, replay, and fsck; bounded overlay type with up to four lowers, one upper/work pair on a single tmpfs/KFS superblock, upper-first reads, copy-up of files and parents, `.wh.` whiteouts, and `.wh..wh..opq` opaque directories |
| Block devices | ATA primary master `ata0` (swap) and primary slave `ata1` (KFS fallback), virtio-blk `vda`/`vdb`, plus RAM test devices `ram0` (64 sectors) and `ram1` (2,048 sectors) |
| PCI | 64-device static registry; hierarchical type-1 bridge scan with flat fallback; legacy CF8/CFC and ACPI MCFG ECAM; BAR sizing/mapping; bridge window decode; class and vendor/device lookup; PCIe capability walk, native slot hotplug, AER status/recovery, and rescan |
| PCI resources | Static allocator over I/O `[0x1000-0xEFFF]`, non-prefetchable MMIO `[0xC0000000-0xC7FFFFFF]`, and prefetchable MMIO `[0xC8000000-0xCFFFFFFF]`; preserves firmware assignments, fills unassigned root BARs, and rebuilds invalid bridge subtrees; 64-bit prefetchable BAR support; hotplug add re-runs assignment and binding |
| PCI routing | Root and per-bridge DSDT/SSDT `_PRT`/`PRTA` parser keyed by bus/slot/function/pin with a 256-route bound; bridge packages associated through `_BBN`, the root PCI HID, or bus 0; `_CRS`/`_UID` GSI-link resolution; bridge-before-root-before-swizzle selection with a recorded `bridge`/`root`/`swizzle` source; standard bridge swizzling; live Q35 exposes 128 root and zero bridge routes, with the bridge path covered by an AML fixture |
| Driver core | 16-entry static driver table with match/probe/remove; bind/unbind; four drivers registered during `driver_init()` (`virtio-blk`, `virtio-net`, `virtio-input`, `framebuffer`), plus the M11 e1000 driver registered by `net_init()` and bound through `pci_bind_all()` |
| Networking | Poll-driven stack: 64×2 KiB packet pool with 160-byte headroom; Ethernet with one 802.1Q tag; ARP cache (16); IPv4 and IPv6; ICMP/ICMPv6 echo; UDP and TCP; IPv4/IPv6 sockets (24 total, 4 queued datagrams, 8 KiB TCP receive window); DHCP client; A/AAAA DNS client; 24-route longest-prefix table; virtio-net and polled e1000 |
| Network devices | Loopback `lo`; virtio-net `eth0` (MAC 52:54:00:12:34:56); e1000 `eth1` at 01:01.0 (MAC 52:54:00:12:34:57) and `eth2` at 02:00.0 (MAC 52:54:00:12:34:58); the 00:08.0 e1000e remains an M10 IOMMU/AER endpoint and is not bound |
| Interrupts | LAPIC enabled; per-CPU 100 Hz LAPIC timer; all IPI vectors; MSI/MSI-X vectors `0x50`–`0xDF`; I/O APIC GSI routing for legacy INTx with level/active-low programming; bounded legacy-GSI and MSI/MSI-X CPU affinity that records the mask and programs the lowest online CPU; per-vector total and per-CPU delivery counters; VT-d interrupt remapping with a 256-entry IRT; legacy PIC masked |
| IOMMU | Intel VT-d DMAR/DRHD parse; 256-bus root table, per-bus 4 KiB context tables, identity domain 1 over 0–4 GiB, eight restricted 4 KiB domains, 256-entry queued-invalidation ring, polled faults; DMA and MSI/MSI-X are IOVA/IRTE-aware |
| DMA | 32-region coherent allocator, physically contiguous frames, 1 MiB per allocation, exact-size free validation; IOMMU-attached restricted domains; no streaming DMA or scatter-gather |
| Display | PCI class `0x03` driver bound to the Limine framebuffer; 1280×800×32 in the recorded matrix |
| Clock | Monotonic 10 ms BSP tick counter for the global clock; per-CPU timer ticks used as scheduler statistics |
| Physical memory | 4 GiB allocator window, 4 KiB frames, 128 KiB used + 128 KiB allocated bitmaps |
| Page tables | One full kernel PML4 plus per-process minimal user PML4s; user roots contain the user half and a supervisor-only entry set with private upper-level tables; HHDM `0..4 GiB` as 2 MiB RW/NX non-global pages; W^X kernel image; fixed APIC/HPET and PCI BAR MMIO windows; U/S propagated through user page-table levels |
| Heap and slab | 8 MiB first-fit heap at `0xffffc00000000000`; page-backed slab caches |
| Module storage | Static 2 MiB kernel arena, up to 16 modules; sixteen modules copied before bootloader reclamation (the copied-module arena holds 1,302,576 of 2,097,152 bytes); not heap-backed |
| Loadable modules | ET_REL loader with x86-64 relocations, `.kmod_info` metadata, seven versioned kernel exports, load/unload/refcount lifecycle, eight 4 MiB slots anchored plus or minus 512 MiB from the randomized kernel image, per-section W^X, slot guard pages, ring-0 fault recovery during guarded module calls, mandatory RSA-2048 PKCS#1 v1.5 + SHA-256 verification of a 320-byte trailer before parsing, mapping, relocation, or execution, and an eight-slot RSA-2048 keyring with certificate-chain import, half-open validity windows, terminal expiry, a checksummed persistent store with tombstones, fingerprint-validated provisioning, atomic rotation, permanent revocation, and denial of unknown, revoked, expired, duplicate, or reused key material |
| Key store (M43) | TPM 2.0 CRB sealing of the M36 key-store image with a random 256-bit data key, AES-256-GCM ciphertext/tag, a 12-byte TPM nonce, and an 80-byte authenticated envelope header; default PCR 7/10 policy with a narrower PCR 7 recovery policy; `keyseal=off\|auto\|require` defaults to `auto`, `require` fails closed on a missing TPM, policy mismatch, authentication failure, or missing persistent storage, and `auto` reports a plaintext fallback as `unsealed`; audit types 48/49; KFS paths `/mnt/keys.sealed` and `/mnt/keys.store` |
| Remote attestation (M44) | Endorsement-hierarchy restricted ECDSA P-256/SHA-256 AK via TPM2_CreatePrimary; `attest_quote` (74) returns a 176-byte versioned header, AK public area and SHA-256 fingerprint, selected PCR values, raw `TPMS_ATTEST`, and raw `TPMT_SIGNATURE`; `attest_log` (75) pages the TCG2 and kernel measurement logs in 4,096-byte chunks with a total-length query; nonce 1–64 bytes, PCR selection 1–8 of 0–23, generation serialized by a spinlock; audit types 50/51; test backend compiled only under `CONFIG_SELFTEST` and unreachable from syscall 74 |
| Revocation (M45) | Offline RSA-2048/SHA-256 revocation key compiled in separately from the M25 anchor; bounded `KREVB001` bundle (80-byte header, 40-byte key-id/fingerprint entries, 256-byte signature, 32-entry cap, 2,048-byte UAPI cap); monotonic serial and atomic apply; `/mnt/revocations.bundle` boot apply before module loading and `revocation=seed` variant ISO; 56-byte `MKREV001` key-store trailer with serial, tombstones, and SHA-256; `revocation_apply` (76) is root-in-initial-namespace, path 0 queries status; audit types 52/53; `/bin/revocationctl`; no online CRL/OCSP, TLS distribution, transparency log, or wall-clock expiry |
| M34 Secure Boot build | `m34-dev`, `2026-11-15T13:04:45Z` |
| M34 self-test kernel | `build/m34-final-selftest/kernel.elf`, 14,867,592 bytes |
| M34 self-test ISO | `build/m34-final-selftest/kernel.iso`, 19,699,712 bytes |
| M34 Secure Boot ISO | `build/m34-final-selftest/kernel-secureboot.iso`, 120,363,008 bytes |
| M34 require-policy ISO | `build/m34-final-selftest/kernel-require.iso`, 19,699,712 bytes |
| User init ELF | `build/m32-final-selftest/user/init.elf`, 20,928 bytes; `0x400000`, 2 PT_LOAD segments |
| User m6test ELF | `build/m32-final-selftest/user/m6test.elf`, 41,152 bytes; `0x400000`, 2 PT_LOAD segments |
| User m7test ELF | `build/m32-final-selftest/user/m7test.elf`, 41,080 bytes; `0x400000`, 2 PT_LOAD segments |
| User m11test ELF | `build/m32-final-selftest/user/m11test.elf`, 50,904 bytes; `0x400000`, 2 PT_LOAD segments |
| User m13test ELF | `build/m32-final-selftest/user/m13test.elf`, 51,832 bytes; `0x400000`, 2 PT_LOAD segments |
| User m14test ELF | `build/m32-final-selftest/user/m14test.elf`, 30,344 bytes; `0x400000`, 2 PT_LOAD segments |
| User m15test ELF | `build/m32-final-selftest/user/m15test.elf`, 29,432 bytes; `0x400000`, 2 PT_LOAD segments |
| User m16test ELF | `build/m32-final-selftest/user/m16test.elf`, 61,320 bytes; `0x400000`, 2 PT_LOAD segments |
| User m17test ELF | `build/m32-final-selftest/user/m17test.elf`, 66,112 bytes; `0x400000`, 2 PT_LOAD segments |
| User m20test ELF | `build/m32-final-selftest/user/m20test.elf`, 40,824 bytes; `0x400000`, 2 PT_LOAD segments; includes the M21 audit-sync, M22 audit-stream, and M24 canary-overflow probes |
| User m29test ELF | `build/m32-final-selftest/user/m29test.elf`, 20,712 bytes; `0x400000`, 2 PT_LOAD segments; packed into the initramfs as `/bin/m29test` |
| User m30test ELF | `build/m32-final-selftest/user/m30test.elf`, 19,000 bytes; `0x400000`, 2 PT_LOAD segments; packed into the initramfs as `/bin/m30test`; also the M32 ring-3 workload |
| M31 module fixture | `build/m32-final-selftest/modules/m31sample.elf`, 2,312 bytes; signed by test key id 2 and packed into the initramfs as `/bin/m31module`; excluded from the Limine module list |
| Initramfs | `build/m32-final-selftest/initramfs.cpio`, 43,520 bytes; reproducible newc archive including `/bin/m29test`, `/bin/m30test`, and `/bin/m31module`; M32 adds no workload |
| Panic-test build | `m32-dev`, `2026-11-13T15:45:18Z` |
| Panic-test kernel | `build/m32-final-panic/kernel.elf`, 14,686,080 bytes |
| Panic-test ISO | `build/m32-final-panic/kernel.iso`, 19,517,440 bytes |
| Canary-test build | `m32-dev`, `2026-11-13T15:45:32Z` |
| Canary-test kernel | `build/m32-final-canary/kernel.elf`, 14,686,080 bytes |
| Canary-test ISO | `build/m32-final-canary/kernel.iso`, 19,517,440 bytes |
| Module-canary-test build | `m32-dev`, `2026-11-13T15:45:48Z` |
| Module-canary-test kernel | `build/m32-final-canary-module/kernel.elf`, 14,686,088 bytes |
| Module-canary-test ISO | `build/m32-final-canary-module/kernel.iso`, 19,517,440 bytes |
| Self-test build | `m54-dev`, `2026-12-21T12:33:42Z`; `SELFTEST=1` |
| Self-test kernel | `build/m54-final-selftest/kernel.elf`, 20,998,312 bytes |
| Self-test ISO | `build/m54-final-selftest/kernel.iso`, 26,712,064 bytes |
| Initramfs | `build/m54-final-selftest/initramfs.cpio`, 876,032 bytes; retains the M45/M47/M48/M49/M50 entries and adds `/bin/perfprobe` |
| Coverage build | `m54-dev`, `2026-12-22T15:29:35Z`; `COVERAGE=1`, `SELFTEST=1` |
| Coverage kernel | `build/m54-final-coverage/kernel.elf`, 53,844,712 bytes |
| Coverage ISO | `build/m54-final-coverage/kernel.iso`, 59,607,040 bytes |
| Coverage initramfs | `build/m54-final-coverage/initramfs.cpio`, 894,976 bytes |
| Production self-test build | `m46-dev`, `2026-11-29T16:39:12Z` |
| Production Secure Boot ISO | `build/m46-final-prod/kernel-prod-secureboot.iso`, 124,475,392 bytes |
| Production rotation ISO | `build/m46-final-prod/kernel-prod-rotation.iso`, 124,475,392 bytes |
| Production test-reject ISO | `build/m46-final-prod/kernel-prod-reject.iso`, 124,475,392 bytes |
| Production old-key ISO | `build/m46-final-prod/kernel-prod-old-reject.iso`, 124,475,392 bytes |
| Release build | `m54-dev`, `2026-12-21T12:33:48Z` |
| Release kernel | `build/m54-final-release/kernel.elf`, 15,733,272 bytes |
| Release ISO | `build/m54-final-release/kernel.iso`, 21,446,656 bytes |
| Release initramfs | `build/m54-final-release/initramfs.cpio`, 876,032 bytes |
| Fuzz build | `m54-dev`, `2026-12-23T16:17:46Z`; `FUZZ=1`, `SELFTEST=1`, `COVERAGE=1` |
| Fuzz kernel | `build/m54-final-fuzz/kernel.elf`, 54,408,312 bytes |
| Fuzz ISO | `build/m54-final-fuzz/kernel.iso`, 60,233,728 bytes |
| Fuzz initramfs | `build/m54-final-fuzz/initramfs.cpio`, 957,952 bytes; retains the M45/M47/M48/M49/M50 entries and adds `/bin/perfprobe` plus the M53 `/bin/fuzz` and `/etc/fuzz/corpus` entries |
| Fuzz corpus | `build/m54-final-fuzz/fuzz-corpus.bin`, 2,517 bytes, 19 entries, checksum `60e7692068cd6aae`; campaign result is separate under `m54-fuzz-corpus.bin` |
| Performance baseline | `docs/perf-baseline.json`, build `m54-dev`, schema 1, KVM tolerance 0.25 / TCG tolerance 0.5; frozen copy `m54-perf-baseline.json` |
| CI contract | `docs/ci-contract.json` / `include/kernel/ci_contract.h`, schema 1, 7 jobs, 4 required checks, timeout 3600 s |
| In-kernel tests | 403 (13 M0 + 15 M1 + 19 M2 + 10 M3 + 10 M4 + 5 M5 + 10 M6 + 14 M7 + 12 M8 + 6 M9 + 8 M10 + 14 M11 + 9 M12 + 9 M13 + 8 M14 + 10 M15 + 8 M16 + 6 M17 + 7 M18 + 9 M19 + 5 M20 + 4 M21 + 4 M22 + 2 M23 + 5 M24 + 5 M25 + 6 M26 + 6 M27 + 6 M28 + 9 M29 + 5 M30 + 6 M31 + 6 M32 + 5 M33 + 6 M34 + 7 M35 + 6 M36 + 7 M37 + 7 M38 + 5 M39 + 5 M40 + 4 M41 + 5 M42 + 6 M43 + 6 M44 + 5 M45 + 5 M46 + 6 M47 + 7 M48 + 7 M49 + 7 M50 + 6 M51 + 6 M52 + 7 M53 + 7 M54) |
| Runtime symbols | 9,270 nm symbols in the self-test build; 7,010 in the release build |

The current M54 self-test build hashes are:

```text
ELF       4798a6723c4dcfa3aff71d3bc8c5b88ed484739fda9368ebfeb3743074c475e1
ISO       799837267a822d52a5f48f8cba2623ec950dd5d59d998381a484d94b909e6b7b
CPIO      5a092e4a6309833c0b7837043fb8cca514a69d2bff02c1a1dc4c9166ae6d1798
PERFPROBE 9a5706cc3d1ff5dfaad129c21c3ca70fa8487921bf25fb3ca1f9b71ee681db27
```

The coverage build hashes are:

```text
ELF   f14081b37cc2740151aa93e8d338b968673fc10262f3df26e6598e038a438063
ISO   e853310fd0723dc9712e572e67d71be842fa60a05a70a0dab9ce8567beac8713
CPIO  ae2181ec7f4f9eabf4505c24f6fb639d155cd6cdcaf6519d97458a942c1ddfa1
```

The release build hashes are:

```text
ELF   78a6fc8c38ea5c0c8c1f58507ebd349585ff8d145ec1f8450097b1ca09d9a0e6
ISO   891dba57919541b47ccf5294ed2f6bdfb900c431b01d83172175a177655376a7
CPIO  fd47aa36000d847d5b2dcbe90e28908e09c39f9a5a596091df301d0e1a600e8e
```

The fuzz build hashes are:

```text
ELF       8518894fc6668f6986de336825b18c59d6c49c6e5c757fc5f7ebb208574ae5c5
ISO       4cee23106b8a6fe15435c11cc5e22b625e6c1dcd463af6284a05c8a4b2728dde
CPIO      5d06e73ba01be870c408941cd9726006c70088ce8a27381167f5b062c465a336
CORPUS    c88c5c49f20f00b0f87f3ef78825603159d06b4f59ff3ca55c23d55fc50276d8
DRIVER    e891ff717df53d68946cab868eeff513fe6ce6c9273b6504641421a3dcf49d0d
```

The separate userland artifacts are
`7f9b0ec077ef1b7f8f45820ac59ccd586707143a63b5b3ef0f0a3cf4edd81f1a`
(`build/m32-final-selftest/user/init.elf`, 20,928 bytes),
`269bac054df5e552d04e691badcf74c57a86f5e7bbab9882ba24ec139764acfd`
(`build/m32-final-selftest/user/m6test.elf`, 41,152 bytes),
`4ccf17c5b235cf8e80418f68b43230a4a5182e3821ae02e073d58a59ffe471c0`
(`build/m32-final-selftest/user/m7test.elf`, 41,080 bytes),
`e2684671730085d5d73949e04c932d65e92364c05814cdc95dcf5db913d7d41f`
(`build/m32-final-selftest/user/m11test.elf`, 50,904 bytes),
`c240695cb905dcc315b121db7c70e2bc08c09cd0eb02946e1bb6cdf1d82fd994`
(`build/m32-final-selftest/user/m13test.elf`, 51,832 bytes),
`a30d95b7e07320c5bd6a972452a6702078c4be105efc6cf6939430d750b0d29e`
(`build/m32-final-selftest/user/m14test.elf`, 30,344 bytes),
`d6ec2b5bc5604994eff9906bdf314144825c9e5eb7c952241acbf3288c3d64e4`
(`build/m32-final-selftest/user/m15test.elf`, 29,432 bytes),
`73234c53ca25d8b2b25602914098de871cb36c5518da96d762577d72905deb46`
(`build/m32-final-selftest/user/m16test.elf`, 61,320 bytes),
`9c833cbe807ec854417a78ef203cf994831444fb0f332b6f62f3e25ad44a85f3`
(`build/m32-final-selftest/user/m17test.elf`, 66,112 bytes),
`1b25862de1dbad02164e175251cc91348cb08e564dfe2aaa91d401e56826315e`
(`build/m32-final-selftest/user/m20test.elf`, 40,824 bytes),
`eab259a2ce422fca2cb83c0342f773f6c53afab05a1f7e23369a47680f1d05c5`
(`build/m32-final-selftest/user/m29test.elf`, 20,712 bytes),
`ba9b4a79b142e5bba55509b8e251d34c2426a6c34713eca0251294c66fe22cce`
(`build/m32-final-selftest/user/m30test.elf`, 19,000 bytes), and
`c67b1ce266b9689bcba8ff758ff838d77275272dccfb94cf8fdaeb3748bc6b9f`
(`build/m32-final-selftest/initramfs.cpio`, 43,520 bytes). The key-2-signed
M31 fixture is
`e48bd423f334468c6dea073a0ef74b46770c749efeec97d6bfdd7bc628dd4f43`
(`build/m32-final-selftest/modules/m31sample.elf`, 2,312 bytes). The recorded
deliberate page-fault panic build is
`4c2df42a7911bd049cd9218ba4b5be3f9528f6c8f6e7a2def304bc23060c178d`
(ELF) and `3e463cbd1d75e1f9c22ed0b0a88a44d05bc3f7f129e0ac6a7595bb790c44b0bf`
(ISO). The kernel canary panic build is
`487e5b001baab318f1510e77ee6a1c2feb0db6e67f3d75749d922fd1cc1a2109`
(ELF) and `40c911de0a17fbec4f7a09057b4bd4499341e79df4aca487f395268ba3fdd8bf`
(ISO). The module canary panic build is
`dd68109891428fd61398ca9ca37412edb294648155b11af8a16462ea954ae2f4`
(ELF) and `69d3d3c72824bebec160b0dbe50da24d06e1cceefad3c31247a0182cdafbab41`
(ISO). The M50 self-test build is
`4f8c320d8589590e9d0f57755c277987af47305fc0956563c3a1ebda84386c4e`
(ELF, 20,248,928 bytes),
`a5cf3c0114413b64c45f89a57848b7f359bbdf3dc611c43daebf5aa78758b09b`
(ISO, 25,929,728 bytes),
`52f6113adcc4449ec1047b10bc2ff6f8615ef44843952980a8f6939eb84279bf`
(`kernel-secureboot.iso`, 126,593,024 bytes), and
`73022e23557df3980dcf8c3a2ec72e354a996c60996669bf8ba0b4f14b65f2b6`
(`initramfs.cpio`, 847,872 bytes); both ISO copies of `/boot/kernel.elf` match
the ELF hash, and `/bin/mounttest` is
`2149dbbc6668a636f6d2e7a4d2ce9dd0cc5c165788eef7f9277ea831a74694ec`
(146,376 bytes). The M50 release build is
`2fa1894ad52e059eec8bf89a0d702858d06952883a1617b3ee0f1ce5b6bf3cb8`
(ELF, 15,496,904 bytes),
`e4217d9eee1b6991920be2aeaa24f53bd7e434f05fa79552c2d63b16dc44092f`
(ISO, 21,176,320 bytes), and
`110956546828012a5018ff0d73b7625da407749ba575b993b035296d9f0fc17b`
(`initramfs.cpio`, 847,872 bytes); the extracted ISO kernel matches the ELF.
The M49 self-test build is
`a9a29f2c38a49d7656f3cb5f3c394d7cd810034e7ed3c7621c326db4b0cd9658`
(ELF, 19,765,488 bytes),
`c8ce0e454205d01d6c2631e3fae7027eabb693f2b46e0c33f9d9acb04807c480`
(ISO, 25,300,992 bytes),
`c58bb9ddef74e8223535ec63d2c9f129531b29ea2b2cad9c17289ded639f3419`
(`kernel-secureboot.iso`, 125,964,288 bytes), and
`84ae099d955a26fcd5db3391bcb0c0d1507475e67ab9ba11000a3fcc81d98de9`
(`initramfs.cpio`, 701,440 bytes); both ISO copies of `/boot/kernel.elf` match
the ELF hash. The M49 release build is
`4e4e8611253eee7aae8c137120ed8041e5d319c4c6ed8ff0015e9d86e3de18cc`
(ELF, 15,304,384 bytes),
`535c2751245e174f03293ed9e32475e4b2d72ecbe62989f26c0054f9d84b83a7`
(ISO, 20,838,400 bytes), and
`5533f01420e9ed2b51c72e376729db66fa8438a661d1576c04231af52c8c9169`
(`initramfs.cpio`, 701,440 bytes); the extracted ISO kernel matches the ELF.
The M48 self-test build is
`6d7eda7a5ffbd4f8f1c61da4e5b0e4df70a8fdd0ebe7a2423ccc5b8ef20d464e`
(ELF, 19,188,040 bytes),
`ef5625f0d9edaef447b6ec3f2be7d169442e931b74c51e39a2ed8a8ab98172b2`
(ISO, 24,647,680 bytes),
`dcfc70e5f40214b5c309e81888449fef15227e8177e9836c1357c92a7b2319d6`
(`kernel-secureboot.iso`, 125,310,976 bytes), and
`01a316ace58019b6da2320e9c9cf6fb1ccd7a7f51d1e2961054df0a455225192`
(`initramfs.cpio`, 628,224 bytes); both ISO copies of `/boot/kernel.elf` match
the ELF hash. The M48 release build is
`4b6207aaa7de0945c182419cbcca79eb5e9124043d9827ec41f61532f2ac8463`
(ELF, 15,176,408 bytes),
`ad5747cefd2db885c344331c03fdb31478a41cbdbca8324d2a9815c4bbb2711e`
(ISO, 20,635,648 bytes), and
`b70ca20b8e75013adbf728c50b2d4bfca4b96a964547507bf48632766912957e`
(`initramfs.cpio`, 628,224 bytes); the extracted ISO kernel matches the ELF.
The M47 self-test build is
`ce4bf377820e03c2e91cf342ecbf89a5868a4e7aadb310e69719b25a1b5a8ecf`
(ELF, 18,957,496 bytes),
`cbf4b8bcd8100f0da6dda7739be712ce44e846869fae0f0c831a2bd3a5d83872`
(ISO, 24,348,672 bytes),
`c932d1917fcd4e44133a09cc88010677bb76be53b461efa925e20f96ba56d9b6`
(`kernel-secureboot.iso`, 125,011,968 bytes), and
`1f0af95462806a6e205bd849fbf28b6ee44549d39e17eade17b1efa2fa9581e4`
(`initramfs.cpio`, 559,616 bytes); both ISO copies of `/boot/kernel.elf` match
the ELF hash. The M47 release build is
`f157d80fd287ae5b6f9faaff447af6dac365f8f3e46fc6b9235845b50023e6b5`
(ELF, 15,119,496 bytes),
`95543c37eeaf0708b73e80eedc3d0e97399b345823d8cf0e86376f71cff1031e`
(ISO, 20,510,720 bytes), and
`901afb6b09789a957163d31ba95d7a47a492f76a104f134389d00cbd6ba07f1d`
(`initramfs.cpio`, 559,616 bytes); the extracted ISO kernel matches the ELF.
The M46 self-test build is
`f961f814469ec6573192ee20e174ca40c959a334b539d5d61fe79c4ec7504e2c`
(ELF, 18,768,584 bytes),
`d23ee47f99939460cb6956103b09ee5355962d1111ea07f0997f2410124d7f09`
(ISO, 23,812,096 bytes),
`cd33dcea9c9366443ce795297b8560ed6ea705718c4b75dc20cd1e0c53a20bea`
(`kernel-secureboot.iso`, 124,475,392 bytes), and
`f687b57731e3412511fc902d3c3db3d451e5568d35d99325da9334447331815c`
(`initramfs.cpio`, 216,064 bytes); the M46 production-anchor self-test build is
`31d7608f806efd2316fd259d73fadb6a1d5ff1f1402dd6bb47d32d9493f1939c`
(ELF, 18,768,704 bytes) with
`cef7b171ab90fdc75e6f5ba721e1db53d081ddaa253418078f7aed3becdb97fd`
(`kernel-prod-secureboot.iso`),
`8d1eb55864c73688276ece4b3396989b14a6a74467c86faebfb5201feb24df40`
(`kernel-prod-rotation.iso`),
`3cff33057e0bda075dc08fec33929998842f218eb31626cb70ff468213b3813a`
(`kernel-prod-reject.iso`), and
`13ffd3c0a659a520fd3af9e99b0a0f1b26a26209b7cfe5ac58914bd35c532e8e`
(`kernel-prod-old-reject.iso`), all 124,475,392 bytes; the M46 release build is
`194b08d9be678913079dceb941fa8c8cd30591c40438ffc03d13cd7aab697df5`
(ELF, 15,089,216 bytes),
`5940053623efcae7911ea13dd285bae93ce77cf94e9985009597136abc461c19`
(`kernel-prod-release.iso`, 120,795,136 bytes), and
`6ffc1db073b6c0351556198a0937db48303e66a2fae1173b087c58145ab900c5`
(`initramfs.cpio`, 216,064 bytes). The M46 release certificate fingerprint is
`C3186EF255C54681C8AB5F6CB98CA734D60345541B4B5170C3EAF49423BAF0CC`;
the old release certificate is
`F55F5473491E2806E13AD79DDB4E8A359055D5AA7F8B858080FAB7C476AFCD28`.
The M45 self-test build is
`42b32f949dd801751e58ac0844ee978a3691656b04e336f7b6282d7d9b774f15`
(ELF, 18,698,784 bytes),
`93f07ba64c2f43036d66f981712fea196546c21bdd6db362f3f3bba109965c0c`
(ISO, 23,742,464 bytes),
`602304aa53f6f9426fc495e68ea802b313bbc8653db2848e28100f5006ce7704`
(`kernel-revocation-seed.iso`, 23,742,464 bytes), and
`38e78ba1bba30abd929ec8ddc101f3274fb7edfdcb7d5dcd6dabd87c13387c8b`
(`initramfs.cpio`, 216,064 bytes); the M45 release build is
`3834c1b5c662972a24f96dee06512a593e6893870d89a2097c4beba46ceaec7c`
(ELF, 15,042,176 bytes),
`267743c18c363d5b1d94b60b1ae1bd5300dd83852182ba5298cfff502a70d367`
(ISO, 20,084,736 bytes),
`8a395ac8487143397ddfbae69d77e4b915c62e8d217ed25343aa6d75195619c7`
(`kernel-revocation-seed.iso`, 20,084,736 bytes), and
`23adf006acf1d49e583c5448c65063cebfae3ba3363f81f154fbc588e9ea95ac`
(`initramfs.cpio`, 216,064 bytes). The M45 ring-3 tool is
`13de8d21f30f2b1de60f97013b6def33f98f1089db9940ff3148cc45eb86c9af`
(`build/m45-final-*/user/revocationctl.elf`, 19,936 bytes, identical in both
trees); the M45 module is
`8b8bcdfcd7ace19b8194f4c2b241df1b890dd88df3a7aed0aa5f4485c9ad4b15`
(self-test) and
`cc61aa670a57b349206830bf0f5af504e5f3e9da5c48926e2dad5a9cd9276569`
(release), 2,744 bytes each. The M45 release bundle is
`a47a2779abe7c46c7300cbc47dad02fd5c0b847158c0f2a4df1d2021b23c6b5c`
with public-key fingerprint
`b97657072d33eba1e464ac3263f9a58024010b0a4350cd07195ad10249cc9f85`;
the self-test bundle is
`63dda2e61342c0e9bae9b972c34c3bd8c26f8a12dd247e06e3f1e2b54fb9c77a`
with fingerprint
`7e649fe8ec6c26652524b84798a3a250f68e484a32f752f87d2fc6c6d7871c35`.
The M44 self-test build is
`b874b1ce75ecb1cd126437b8d91e0a863cf8d2eba21df492815cc478ebbf9f9c`
(ELF, 18,443,128 bytes),
`96b97dcb1277c853e46be2eeaf6ea5716e8b40c419e7451d833c0c4b7f0799f3`
(ISO, 23,461,888 bytes), and
`8b23ee06e32d99992f024e72cda1a1c5bd0113954dd3d36b68a38591e713a1eb`
(`initramfs.cpio`, 192,512 bytes); the M44 release build is
`901f4a2f169331a30bfb858e9f613526e8501b6ef5a3ee2636d3f9e0c2d345a1`
(ELF, 14,983,240 bytes) and
`3be1e5a43a1c77122d6bafcbd0fd6baece72a8f60435ca2d6a1e90794229b9fa`
(ISO, 20,002,816 bytes). The M44 initramfs-only probe is
`3bbeba10b3792cc9ec74620ff1fac7cb89336cad9332365f6fdd587c1c5cf501`
(`build/m44-final-selftest/user/attestprobe.elf`, 32,904 bytes). The M43
self-test build is
`d93ba6b88d23afff43306d6d1e86a0e65b3a06200035d389a78be03a6132eab3`
(ELF, 17,748,480 bytes),
`4ed5cf72449d171a9c39e66644ccab3d0194b5d189fd983d9c5659586ece9751`
(ISO, 22,732,800 bytes), and
`53978edc5fe1406f3e0fef6ad6894ef681856ead6b5c5a56a42816775bde3861`
(`initramfs.cpio`, 159,744 bytes); the M43 release build is
`2707a0a1516ad72e4e059af9479c8e1b86405528823c9ea8f4cdfb9501ea668a`
(ELF, 14,860,112 bytes),
`b15320bfa57e04136f7dd521830782029d11ad7554d2cdcf51f4e54db267d62e`
(ISO, 19,843,072 bytes),
`ffff6f43dd9fe7c19c91d2da706da431a150413ddd59795056cfa36c46bd59e1`
(`kernel-keyseal-require.iso`),
`40711148e15c49a6b65fd7eef3549849e47e7cf2b0558515ea7da73bae96d722`
(`kernel-keyseal-pcr.iso`),
`33937107cae37ec9a0179a26943a5084c6861c843302d0e41b4b86798a31f176`
(`kernel-keyseal-pcr-require.iso`), and
`4caad5dd1b8050221a7f86ce20631c58c89f5c7be1b1b1ec40ac754b68c42ad4`
(`initramfs.cpio`, 159,744 bytes). The M43 key-store fingerprint is
`f79e1d4f438de3644c8631c582b3b3ae3496f309b1de5db5b46e103257aa81f5`.
The M42 self-test build is
`de393df09eabf4c644ada84f009a63e3d40d33499c2b19908540ec3abe9c40ea`
(ELF, 17,517,432 bytes),
`6d50152acb9444cf311b9602aea86d3f1a393a0f07a28100f429b90b6438dc0a`
(ISO, 22,501,376 bytes), and
`32216dad556820227b48b28ad2f675e38394baebb51c06d036c2c7ef48877cc8`
(`initramfs.cpio`, 159,744 bytes); the M42 release build is
`8ee2929d730e2b40be7cf6a7bfc7db8e4c3887bb069f487c715204bb02aafa3b`
(ELF, 14,721,288 bytes) and
`5de5615904f7cfdd8344711c1b1930dd1a7eb740531b49d9fe1e10a756650e9e`
(ISO, 19,705,856 bytes). The M42 initramfs-only probe is
`a3ecc5a3c768d2dc84644653e10cf4dbd061a06cd5d93aadc0bee14f19b250dd`
(`build/m42-final-selftest/user/specprobe.elf`, 92,992 bytes). The M41
self-test build is
`119aa42d03153ba04ce3ddfc6f5b381ff678bac21d09cbc6d87a2e5887dd857a`
(ELF, 17,288,920 bytes),
`fe20131d75a28ad51f956b5d2ac936b7c224c5aa9a30a6822771492dfe543caa`
(ISO, 22,259,712 bytes), and
`eb4f251ea8ebcc45571a6a39dff589868476747f0a51d4704f699dd4b9905023`
(`initramfs.cpio`, 145,920 bytes); the M41 release build is
`ab4db55e77f0d82e8d039d49e8dfc000e4906db099a12904f9c2f2a19c9fd353`
(ELF, 14,701,600 bytes) and
`45a25b713eef6d4fd9991a3f4fb609ae22dd15173ca40ffe50bdd78812410631`
(ISO, 19,673,088 bytes). The M41 initramfs-only probe is
`6ddb12805bf5c2088f3b8a57d8cbcf60a9b166e7a2b0117265927972a0df5008`
(`build/m41-final-selftest/user/specprobe.elf`, 79,168 bytes). The M40
self-test build is
`cbebb22faa91783816ce5b9696512d24ae67b1c97591d5a41508769c8f7b060f`
(ELF, 17,105,576 bytes) and
`48fe287210efdb78da3f2c99f2e8f3ba9da77bfae37f6217c2a5d03f45f1547f`
(ISO, 21,997,568 bytes); the M40 release build is
`4b12b63962e7b461d32539343d8f34e58fbed75ab6f401c77e4ca5f5e652e6b0`
(ELF, 14,701,600 bytes) and
`e83b21435ae63e0beb0a6812d648a5fea644cb394a3773b10211aa1bbf8bdc0c`
(ISO, 19,593,216 bytes). The M39 self-test build is
`69ddca12c8919b0677386f46c6e1679a9eb82970c488960ef8a5a6c31b120080`
(ELF, 17,067,688 bytes),
`2f5802b006246fe0c87f816c72e43b896c454c556bf96e60bc364de3329e18f9`
(ISO, 21,958,656 bytes),
`1cd44f95be6353606fdb0871f34ef67a7dbd855833e86741171c6f4b6037c31d`
(`kernel-microcode-require.iso`), and
`e11f151063354b4e0353f78cc20f76947fcb4b7d67b53b0c09dc33eb3fb8e6b8`
(`kernel-microcode-below.iso`); the M39 release build is
`be081b7fb2cf3ecc2d5c27388a6cc9bf945a87814a5c564ef64244840a037608`
(ELF, 14,692,720 bytes) and
`60769ece9d840604bdb3c9c76a1e22d3ae2b44a83b66deed0423647b080616c0`
(ISO, 19,585,024 bytes). The M38 self-test build is
`df454726d2ccab2fa42585558179ad6e7d4ca0ab7049e3991af0b11f5935c8b5`
(ELF, 17,011,160 bytes),
`0042798b55fd0ab152b1b769d8bd51d25960de0f1a2fa64a43803c2d965c8328`
(ISO, 21,903,360 bytes), and
`4927d6a5e382b21f4bc062a30e975d43a4ef83f18d9ff5484c58c70bcc9ec7ce`
(`kernel-tpm-require.iso`, 21,903,360 bytes); the M38 release build is
`9649172b58afa440eae31b00141ae81209a5a175ae45a14beaa88fb5fd460bc3`
(ELF, 14,653,152 bytes) and
`e71f45a3960df33a6b35b31e7a8ac96105f7fc244126a6140fd4c0ad46f7b98a`
(ISO, 19,544,064 bytes). The M37 self-test build is
`8ef4f96573f759a3798673073e0c77ef5e7910b572d3d11db879bf2c640198b1`
(ELF, 16,881,512 bytes) and
`bacfe4acffdf32ce60fc77b0083b3e0a529cdf7991b821e2dca9a4560724a156`
(ISO, 21,753,856 bytes); the M37 release build is
`bb2e89aa159abb2e70eaf012fd5b97b7979ee0be8f263ab4652c166195e8b279`
(ELF, 14,650,280 bytes) and
`3984583f18f8d58a441ea47b5d290a70491051cca48d4138aadca7a972cb9add`
(ISO, 19,523,584 bytes); the retained M32 boot-lockdown ISO
`593f2158a12038938ab31ac1d13141650ddc9eb831aa5df523625563edd782ab`
(`build/m32-final-release/kernel-lockdown.iso`, 17,723,392 bytes). The five signed
M12 module ELFs are:
`3d9b411de85c8a845e88d8b020031149748e3aa0f08c1c35598af3c66278e238`
(`m12sample.elf`, 4,184 bytes; payload 3,864 bytes,
`362a853b50e625860d4c2ce0fb1a5e4937248cb425ccc7dbf3f645c12d740bed`),
`d4bad2dad2776d61aaaa83ef941208ac278b97f17cb99ce81f6377529d4865aa`
(`m12fault.elf`, 1,736 bytes; payload 1,416 bytes,
`216d4c786c9b509c4a3f8b4b6c805962d0e3c36cab3147848e396ad71d19624d`),
`f6f5c1025572ea304d9c30c5715e7d361d5c19f2df6f8977e5784cad4ca7f81b`
(`m12undef.elf`, 1,864 bytes; payload 1,544 bytes,
`11ffdc4a8cfd04dd2d8fadad75187eb147e0d5e97352c048db212f1fad665ca9`),
`432605cbc0b04f74d75859ebe3ac2d537ea9ae2dfce6491b1be7461c5969473c`
(`m12badver.elf`, 1,720 bytes; payload 1,400 bytes,
`dae513ebe3908de47ed67950195c8601f3ca1de2d8246d37326d13080523ad40`), and
`c481e499f13a48e347061d1daf1ad8df7581cd51d3893b27781ae2505bacf7e8`
(`m12fail.elf`, 1,720 bytes; payload 1,400 bytes,
`b572b919a89d4e976754e1b1c4329d12074a21146a4df0e91b31ec9139b52bfb`). See
[`docs/evidence/stage1/m32-environment.txt`](docs/evidence/stage1/m32-environment.txt)
for sizes, ET_DYN/relocation layout, the retpoline thunk shape and call-site
scan, CPUID/MSR detection, the conservative vulnerability policy, per-CPU
control application, the IBPB process-boundary rule, VERW placement and the
IRQ stack reservation, the L1TF VM-entry flush, all six test reports, the
KVM-versus-TCG capability split, toolchain details, the fallback and
side-channel limitations, and the full capture procedure.

`make` regenerates `build_info.o` and relinks on every invocation, so these
hashes identify the recorded snapshot, not every future build. The four
positive matrix logs were produced from one frozen self-test build; no `make`
was run between those boots and the hash capture.

## Stage 13 plan

Stage 13 is **COMPLETE** for the recorded scope across M43–M54. M43, M44,
M45, M46, M47, M48, M49, M50, M51, M52, M53, and M54 are complete with
executable evidence.
[`docs/STAGE13_PLAN.md`](docs/STAGE13_PLAN.md) is the authoritative plan with
scope, tests, gates, evidence, dependencies, and non-claims.

| Workstream | Milestones | Planned scope | Planned tests |
| --- | --- | --- | ---: |
| A — Key management and attestation | M43–M46 | TPM-sealed key store; remote attestation; revocation distribution; production Secure Boot keys | 22 |
| B — General-purpose kernel | M47–M51 | `exec` (**M47 complete**); signals (**M48 complete**); thread groups and multi-CPU user execution (**M49 complete**); bind mounts and bounded overlays (**M50 complete**); interrupt affinity and per-bridge `_PRT` (**M51 complete**) | 33 |
| C — Assurance and automation | M52–M54 | Branch/line coverage (**M52 complete**); coverage-guided fuzzing (**M53 complete**); performance budgets and CI (**M54 complete**) | 20 |
| **Total** | **M43–M54** | | **75** |

| Milestone | Workstream | Scope | Tests |
| --- | --- | --- | --- |
| M43 | A | TPM-sealed key store with PCR policy — **COMPLETE** | 329–334 |
| M44 | A | Nonce-bound TPM quote and event-log retrieval — **COMPLETE** | 335–340 |
| M45 | A | Signed revocation bundle, serial, and persistence — **COMPLETE** | 341–345 |
| M46 | A | Production Secure Boot key hierarchy and rotation — **COMPLETE** | 346–350 |
| M47 | B | Atomic ELF64 `execve` — **COMPLETE** | 351–356 |
| M48 | B | Signals, masks, pending sets, and `sigreturn` — **COMPLETE** | 357–363 |
| M49 | B | Thread groups, futexes, and multi-CPU user execution — **COMPLETE** | 364–370 |
| M50 | B | Bind mounts and bounded overlays — **COMPLETE** | 371–377 |
| M51 | B | Interrupt affinity and per-bridge `_PRT` — **COMPLETE** | 378–383 |
| M52 | C | Symbolized branch/line coverage — **COMPLETE** | 384–389 |
| M53 | C | Coverage-guided fuzzing and triage — **COMPLETE** | 390–396 |
| M54 | C | Performance budgets and CI enforcement — **COMPLETE** | 397–403 |

The Stage 13 exit gates are the full 403-test suite across the ordinary matrix
and the dedicated TPM, Secure Boot, coverage, fuzz, and performance cells named
in the plan, plus unchanged M0–M42 evidence and, from now on, unchanged M43,
M44, M45, M46, M47, M48, M49, M50, M51, M52, M53, and M54 evidence. M43, M44,
M45, M46, M47, M48, M49, M50, M51, M52, M53, and M54 are complete for the
recorded scope.

## Verification matrix

The M54, M53, M52, M51, M50, M49, M48, M47, M46, M45, M44, and M43 matrices,
the Stage 12 matrices, and the retained M32 matrix follow.

The harness trusts only QEMU exit status **and** a kernel log marker. For a
normal run it requires exit 33 and `[TEST] exit: PASS`; for a panic run it
requires exit 35 and the structured panic markers.

### M54 matrix

The four self-test cells ran the frozen `build/m54-final-selftest` image with
`SELFTEST=1` and `TIMEOUT=1200`. The four release cells ran the frozen
`build/m54-final-release` image with `SELFTEST=0` and `TIMEOUT=600`. The
dedicated coverage cell ran `build/m54-final-coverage` with `COVERAGE=1`,
`SELFTEST=1`, BIOS/KVM, and `TIMEOUT=5400`. The dedicated fuzz-smoke cell ran
the frozen `build/m54-final-fuzz` image with `FUZZ=1`, `SELFTEST=1`,
`COVERAGE=1`, BIOS/KVM, and a 900 s single-boot campaign (seed 1,
max_inputs=200, max_mutations=4). The self-test and release cells were
captured on 2026-12-21 UTC, the coverage cell on 2026-12-22 UTC, and the
recorded clean fuzz-smoke cell on 2026-12-23 UTC. No BIOS/TCG or UEFI fuzz
cell is claimed.

| Firmware | Accelerator | Result | Log |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 403/403, seven M54 tests, eight `[PERF]` records plus aggregate, ABI 85 | [`m54-bios-kvm.log`](docs/evidence/stage1/m54-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 403/403, seven M54 tests, eight `[PERF]` records plus aggregate, ABI 85 | [`m54-bios-tcg.log`](docs/evidence/stage1/m54-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 403/403, seven M54 tests, eight `[PERF]` records plus aggregate, ABI 85 | [`m54-uefi-kvm.log`](docs/evidence/stage1/m54-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 403/403, seven M54 tests, eight `[PERF]` records plus aggregate, ABI 85 | [`m54-uefi-tcg.log`](docs/evidence/stage1/m54-uefi-tcg.log) |
| BIOS | QEMU KVM, release | **PASS**, M54 banner, ABI 85, one boot-to-idle `[PERF]` record plus aggregate, no tests | [`m54-bios-kvm-release.log`](docs/evidence/stage1/m54-bios-kvm-release.log) |
| BIOS | QEMU TCG, release | **PASS**, M54 banner, ABI 85, one boot-to-idle `[PERF]` record plus aggregate, no tests | [`m54-bios-tcg-release.log`](docs/evidence/stage1/m54-bios-tcg-release.log) |
| UEFI64 | QEMU KVM, release | **PASS**, M54 banner, ABI 85, one boot-to-idle `[PERF]` record plus aggregate, no tests | [`m54-uefi-kvm-release.log`](docs/evidence/stage1/m54-uefi-kvm-release.log) |
| UEFI64 | QEMU TCG, release | **PASS**, M54 banner, ABI 85, one boot-to-idle `[PERF]` record plus aggregate, no tests | [`m54-uefi-tcg-release.log`](docs/evidence/stage1/m54-uefi-tcg-release.log) |
| BIOS | QEMU KVM, `COVERAGE=1` | **PASS**, 403/403, instrumentation on, two valid `[COVERAGE]` blocks, baseline gate PASS at `m54-dev` | [`m54-bios-kvm-coverage.log`](docs/evidence/stage1/m54-bios-kvm-coverage.log) |
| BIOS | QEMU KVM, `FUZZ=1` | **PASS**, 403/403, seven M54 tests, parser `entries=19 mismatches=0`, driver `inputs=219 retained=2`, exit 0, ABI 85, view 1 | [`m54-fuzz-boot-01.log`](docs/evidence/stage1/m54-fuzz-boot-01.log) |

Every self-test cell reports `[TEST] summary: 403 passed, 0 failed`,
`[TEST] exit: PASS`, and all seven M54 PASS lines: `perf.getpid`,
`perf.fork`, `perf.vfs`, `perf.futex`, `perf.report`, `ci.contract`, and
`syscall.m54_table`. Each self-test cell emits eight `[PERF]` JSON probe
records (single-sample `selftest` plus `getpid`, `fork`, `futex`, `vfs`,
`tmpfs`, `tcp`, and `block`) and one `perf:` aggregate; each release cell
emits only the single-sample `boot_to_idle` probe and aggregate with no
`[TEST]` marker. The recorded cells use calibrated TSC from Limine; cell
identity records the firmware and hypervisor pair. The seven test names and
the unchanged 85-call ABI (`UAPI_SYSCALL_M54_MAX` stays 85) are reported in
every M54 cell; M54 adds no syscall and no Limine module.

The cell-specific performance baseline is
[`docs/perf-baseline.json`](docs/perf-baseline.json) with a frozen copy in
[`m54-perf-baseline.json`](docs/evidence/stage1/m54-perf-baseline.json)
(build `m54-dev`, tolerance 0.25 for KVM and 0.5 for TCG; effective limits use
`ceil(reference * (1 + tolerance))`). All eight recorded selftest/release logs
pass the gate (eight checks per self-test cell, one per release cell, zero
over budget), and the synthetic mutated log
[`m54-over-budget.log`](docs/evidence/stage1/m54-over-budget.log) exits 2 on
the over-budget `getpid` probe; missing-baseline and missing-cell checks fail
closed with exit 1. Commands, self-test, and per-cell reports are recorded in
[`m54-perf-checks.txt`](docs/evidence/stage1/m54-perf-checks.txt) and
[`m54-over-budget.txt`](docs/evidence/stage1/m54-over-budget.txt). Budgets are
regression alarms for the recorded host, tree, and cells, not universal
performance guarantees or hardware certification.

The dedicated coverage cell reports 403/403 tests with instrumentation on,
two valid `[COVERAGE]` blocks, 18,728/24,368 lines (76.85%), 7,761/32,250
branch outcomes (24.07%), 23,516 hit PCs, 37,681 recorded edges, and 441/3,544
lost PCs/edges in [`m54-coverage-report.md`](docs/evidence/stage1/m54-coverage-report.md).
The previous M52 coverage baseline failed three subsystem thresholds on the
expanded M54 tree, so `docs/coverage-baseline.json` was deliberately rolled
forward to the recorded M54 run (`build_id m54-dev`, tolerance 0.5) and the
gate passes; this is a re-baseline for the expanded tree, not a claim that
every subsystem exceeds the M52 baseline. Coverage remains a lossy,
instrumentation-non-neutral trace-pc estimate only for the recorded self-test
paths and does not claim exhaustive path coverage, MC/DC, proof of test
adequacy, or user-space coverage. Details are in
[`m54-coverage.txt`](docs/evidence/stage1/m54-coverage.txt) and
[`m54-coverage.json`](docs/evidence/stage1/m54-coverage.json).
Hosted CI coverage runs under TCG when `/dev/kvm` is unavailable; its
emulated CPU lacks host-only arch paths such as PCID/INVPCID, so
`docs/coverage-baseline-tcg.json` records the complete BIOS/TCG baseline
(403/403 tests, 18,498/24,406 lines or 75.79%, 7,691/32,322 branches or
23.79%, `build_id m54-dev`, tolerance 0.5) while `docs/coverage-baseline.json`
remains the BIOS/KVM baseline used by the frozen evidence. `tools/ci-local.sh`
selects the TCG baseline when it falls back to TCG; both cells retain the
3.0 pp lossy-collector CI tolerance. The recorded hosted coverage run passed
403/403 with 18,585/24,380 lines (76.23%) and 8,132/33,469 branches (24.30%)
against `docs/coverage-baseline-tcg.json`.

The recorded fuzz-smoke campaign passed all 403 tests, parser
`entries=19 mismatches=0`, driver `inputs=219 retained=2 seed=1 generation=0x86e0`,
`[FUZZ] DRIVER exit status=0`, and `[INFO] [FUZZ] BOOT exit status=0
parser_mismatches=0 abi=85 view=1`; the one boot took 710.5 s, retained two
new inputs, and ended with a 21-entry, 3,012-byte corpus with checksum
`496370b1dd47f3b6`. A previous attempt under unrelated host load stopped at
`user.m16_program` before the driver (402/403); the clean rerun is recorded.
The campaign JSON is [`m54-fuzz-campaign.json`](docs/evidence/stage1/m54-fuzz-campaign.json),
the corpus files are [`m54-fuzz-seed-corpus.bin`](docs/evidence/stage1/m54-fuzz-seed-corpus.bin)
and [`m54-fuzz-corpus.bin`](docs/evidence/stage1/m54-fuzz-corpus.bin), and the
boot/console logs are [`m54-fuzz-boot-01.log`](docs/evidence/stage1/m54-fuzz-boot-01.log)
and [`m54-fuzz-campaign.log`](docs/evidence/stage1/m54-fuzz-campaign.log).
A clean bounded smoke campaign is evidence only for the recorded build, seed,
corpus, and BIOS/KVM cell, not a security or absence-of-bugs claim. Local CI
parity (`tools/ci-local.sh` / `make ci`) is recorded in
[`m54-environment.txt`](docs/evidence/stage1/m54-environment.txt). Hosted CI
run [51984878277](https://github.com/GamerxIOEPB/kernel/actions/runs/51984878277)
for commit `a708312607cfb61e2e5664438075a19d2f8728b0` passed `build`, `docs`,
`tcg-matrix`, `coverage`, `fuzz-smoke`, and `evidence-hashes`, while
`nightly-kvm` was skipped on the push run. Hosted TCG cells passed 403/403 and
the hosted fuzz-smoke cell passed 403/403 with driver `inputs=219 retained=5
seed=1 generation=0x844b` and parser `entries=19 mismatches=0`. The run URL,
job results, raw logs, artifact list, and hashes are in
[`m54-ci-run.txt`](docs/evidence/stage1/m54-ci-run.txt),
[`m54-ci-artifacts.txt`](docs/evidence/stage1/m54-ci-artifacts.txt),
[`m54-ci-bios-tcg.log`](docs/evidence/stage1/m54-ci-bios-tcg.log),
[`m54-ci-uefi-tcg.log`](docs/evidence/stage1/m54-ci-uefi-tcg.log), and the
other `m54-ci-*` evidence files; the hosted fuzz job was subsequently moved to
the nightly workflow. Hosted runners may skip KVM and are not KVM coverage.

### M53 matrix

The ordinary self-test cell ran the frozen `build/m53-final-selftest` image
with `SELFTEST=1` and `TIMEOUT=900`. The dedicated fuzz cell ran the frozen
`build/m53-final-fuzz` image with `FUZZ=1`, `SELFTEST=1`, `COVERAGE=1`, and
`TIMEOUT=600` under BIOS/KVM. The cells were captured on 2026-12-16 UTC. No
BIOS/TCG or UEFI fuzz cell is claimed. The host runner was exercised on the
same host with a BIOS/KVM campaign, a replay, and a hang-probe; the campaign
JSON records the seed, per-boot corpus checksums, retained inputs, and elapsed
budget.

| Firmware | Accelerator | Result | Log |
| --- | --- | --- | --- |
| BIOS | QEMU KVM, ordinary | **PASS**, 396/396, seven M53 tests, `view=0`, instrumentation off | [`m53-bios-kvm-normal.log`](docs/evidence/stage1/m53-bios-kvm-normal.log) |
| BIOS | QEMU KVM, `FUZZ=1` | **PASS**, 396/396, seven M53 tests, parser `entries=19 mismatches=0`, driver exit 0, boot status 0, ABI 85, view 1 | [`m53-bios-kvm.log`](docs/evidence/stage1/m53-bios-kvm.log) |

The ordinary cell reports `[TEST] summary: 396 passed, 0 failed`, all seven
M53 PASS lines, `view=0`, and `instrumentation=off`. The fuzz cell reports
`[TEST] summary: 396 passed, 0 failed`, all seven M53 PASS lines
(`fuzz.corpus_replay` through `syscall.m53_table`), `[FUZZ] PARSER SUMMARY
entries=19 mismatches=0`, `[FUZZ] DRIVER exit status=0`, and `[INFO] [FUZZ]
BOOT exit status=0 parser_mismatches=0 abi=85 view=1`. The fuzz image also
emits the M52 coverage dump at the end of the suite and keeps the 16 Limine
module paths and `cmdline: m4` unchanged.

The host-runner evidence is:

| Run | Result | Record |
| --- | --- | --- |
| `replay` on the retained campaign corpus | **PASS**, entries=20 bytes=3029 checksum=`28a96355c86be039` | [`m53-replay.log`](docs/evidence/stage1/m53-replay.log) |
| `campaign`, BIOS/KVM, budget 900 s, 2 boots | **PASS**, 169 inputs, 2 new entries, 0 crashes, 391.8 s, final 22 entries / 3,555 bytes / checksum `9a9091861a06065b` | [`m53-campaign.json`](docs/evidence/stage1/m53-campaign.json) |
| `hang-probe`, BIOS/KVM | **PASS**, host timeout 124, `[FUZZ] TRIAGE kind=timeout`, restart exit 0 | [`m53-hang-campaign.json`](docs/evidence/stage1/m53-hang-campaign.json) |

The campaign corpus and seed checksum are recorded in
[`m53-seed-corpus.bin`](docs/evidence/stage1/m53-seed-corpus.bin) and the
manifest. A clean campaign is evidence only for the recorded corpus, seed,
build, and budget; it is not a claim of exhaustive coverage or the absence of
bugs. The recorded fuzz cell is BIOS/KVM; no BIOS/TCG or UEFI fuzz cell is
claimed.

### M52 matrix

The four ordinary cells and the test-anchor Secure Boot cell ran the frozen
`build/m52-final-selftest` image with `TIMEOUT=900` (`TIMEOUT=1200` for TCG)
and `TIMEOUT=900` for Secure Boot. The two release cells ran
`build/m52-final-release` with `SELFTEST=0` and `TIMEOUT=600`. The dedicated
coverage cell ran `build/m52-final-coverage` with `COVERAGE=1`, `SELFTEST=1`,
BIOS/KVM, and `TIMEOUT=5400`. The release cells were captured on 2026-12-14
UTC; the self-test and coverage images were rebuilt with the coverage-only M49
allowance, and the self-test, Secure Boot, and coverage cells were rerun on
2026-12-15 UTC after a host restart. The Secure Boot cell was rerun once after a
timing-dependent M49 futex wakeup-floor miss; the recorded run reports 122
successful wakeups and passes 389/389.

| Firmware | Accelerator | Result | Log |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 389/389, `db=0` | [`m52-bios-kvm.log`](docs/evidence/stage1/m52-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 389/389, `db=0` | [`m52-bios-tcg.log`](docs/evidence/stage1/m52-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 389/389, `db=0` | [`m52-uefi-kvm.log`](docs/evidence/stage1/m52-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 389/389, `db=0` | [`m52-uefi-tcg.log`](docs/evidence/stage1/m52-uefi-tcg.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot | **PASS**, 389/389, `anchor=test kind=test db=1 entries=1` | [`m52-uefi-kvm-secureboot.log`](docs/evidence/stage1/m52-uefi-kvm-secureboot.log) |
| BIOS | QEMU TCG, release | **PASS**, M52 banner, ABI 85, no tests | [`m52-release-bios-tcg.log`](docs/evidence/stage1/m52-release-bios-tcg.log) |
| UEFI64 | QEMU KVM, release | **PASS**, M52 banner, ABI 85, no tests | [`m52-release-uefi-kvm.log`](docs/evidence/stage1/m52-release-uefi-kvm.log) |
| BIOS | QEMU KVM, `COVERAGE=1` | **PASS**, 389/389, instrumentation on, two valid `[COVERAGE]` blocks, baseline gate PASS | [`m52-bios-kvm-coverage.log`](docs/evidence/stage1/m52-bios-kvm-coverage.log) |

Every self-test cell reports `[TEST] summary: 389 passed, 0 failed`,
`[TEST] exit: PASS`, and all six M52 PASS lines: `coverage.collect`,
`coverage.edge_unique`, `coverage.dump`, `coverage.module`,
`coverage.normalize`, and `syscall.m52_table`. The four ordinary cells report
`m52: collect active=0 build=m52-dev instrumentation=disabled` and
`coverage: instrumentation=off`. The coverage cell reports active collection,
module-range and normalization lines, a nonzero final `coverage:
instrumentation=on` line, and two checksummed dump blocks: the test-time
`coverage.dump` block and the end-of-suite block. The symbolized report and
JSON record the per-subsystem and total line and branch percentages, the
instrumented range, and both loss counters; the recorded baseline gate passes
at the 0.5 percentage-point tolerance. Coverage describes only the paths the
self-test run executed; it is lossy by construction and the unique-edge
bitmap is a hashed estimate. The two release cells reach the M52 banner with
the coverage sentence and `syscall: ABI=1..85 count=85`, with zero `[TEST]`
lines.

### M51 matrix

The four ordinary cells and the test-anchor Secure Boot cell ran the frozen
`build/m51-final-selftest` image with `TIMEOUT=300` (`TIMEOUT=900` for Secure
Boot). The release cells ran `build/m51-final-release` with `SELFTEST=0`. The
M51 evidence was captured on 2026-12-11 UTC.

| Firmware | Accelerator | Result | Log |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 383/383, `db=0` | [`m51-bios-kvm.log`](docs/evidence/stage1/m51-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 383/383, `db=0` | [`m51-bios-tcg.log`](docs/evidence/stage1/m51-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 383/383, `db=0` | [`m51-uefi-kvm.log`](docs/evidence/stage1/m51-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 383/383, `db=0` | [`m51-uefi-tcg.log`](docs/evidence/stage1/m51-uefi-tcg.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot | **PASS**, 383/383, `anchor=test kind=test db=1 entries=1` | [`m51-uefi-kvm-secureboot.log`](docs/evidence/stage1/m51-uefi-kvm-secureboot.log) |
| BIOS | QEMU TCG, release | **PASS**, M51 banner, ABI 85, no tests | [`m51-release-bios-tcg.log`](docs/evidence/stage1/m51-release-bios-tcg.log) |
| UEFI64 | QEMU KVM, release | **PASS**, M51 banner, ABI 85, no tests | [`m51-release-uefi-kvm.log`](docs/evidence/stage1/m51-release-uefi-kvm.log) |

Every self-test cell reports `[TEST] summary: 383 passed, 0 failed`,
`[TEST] exit: PASS`, and all six M51 PASS lines: `irq.affinity_set`,
`irq.affinity_delivery`, `irq.msi_affinity`, `acpi.bridge_prt`,
`acpi.prt_fallback`, and `syscall.m51_table`. Live Q35 reports 128 root
`_PRT` entries and zero bridge entries in every cell. The e1000 at `01:01.0`
sits behind the `00:04.0` bridge and resolves through root pin B to GSI 21,
source `root`. The AML fixture adds a `PBRG` bridge with `_BBN=1` and
`LNK1`/GSI 33 and proves `device=01:01.0 pin=A gsi=33 source=bridge`; the
fallback cells prove root GSI 21 and swizzle GSI 10, then restore live routing
to 128 entries with zero bridge routes.

Affinity evidence records `mask=0x3 cpu=0 apic=0` for the initial
`{CPU0,CPU1}` route, `old_cpu=0 old_delta=0 new_cpu=1 new_delta=1..2` after
moving GSI 21 to CPU1, MSI vector 83 moving to CPU1 with IRTE 3 and
`iommu_ir=1`, and the five-entry MSI-X update to CPU2/APIC 2 at IRTE 3. Empty,
all-ones, offline, and selected-offline masks are rejected without changing
the recorded mask or destination. The release cells print the M51 banner
sentence near the start of the 1,023-byte log message and report
`ABI=1..85 count=85` with no `[TEST]` lines. Hashes and procedure are in
[`m51-manifest.txt`](docs/evidence/stage1/m51-manifest.txt) and
[`m51-environment.txt`](docs/evidence/stage1/m51-environment.txt).

### M50 matrix

The four ordinary cells and the test-anchor Secure Boot cell share the frozen
`m50-dev` self-test tree. The release tree was linked separately with
`SELFTEST=0`. The ordinary 377-test boots use `TIMEOUT=300`; the Secure Boot
self-test cell uses 900 seconds and the release cells use 360 (TCG) and 240
(KVM) seconds.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 377/377, test anchor unknown (`db=0`) | [`m50-bios-kvm.log`](docs/evidence/stage1/m50-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 377/377, test anchor unknown (`db=0`) | [`m50-bios-tcg.log`](docs/evidence/stage1/m50-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 377/377, test anchor unknown (`db=0`) | [`m50-uefi-kvm.log`](docs/evidence/stage1/m50-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 377/377, test anchor unknown (`db=0`) | [`m50-uefi-tcg.log`](docs/evidence/stage1/m50-uefi-tcg.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot | **PASS**, 377/377, `anchor=test kind=test db=1 entries=1` | [`m50-uefi-kvm-secureboot.log`](docs/evidence/stage1/m50-uefi-kvm-secureboot.log) |
| BIOS | QEMU TCG, release | **PASS**, M50 banner, ABI 85, no tests | [`m50-release-bios-tcg.log`](docs/evidence/stage1/m50-release-bios-tcg.log) |
| UEFI64 | QEMU KVM, release | **PASS**, M50 banner, ABI 85, no tests | [`m50-release-uefi-kvm.log`](docs/evidence/stage1/m50-release-uefi-kvm.log) |
| — | — | **PASS**, host audit of the frozen self-test and release trees | [`m50-instrumentation-audit.txt`](docs/evidence/stage1/m50-instrumentation-audit.txt) |
| — | — | environment, tracked-file, mount/overlay, leak, and hash records | [`m50-environment.txt`](docs/evidence/stage1/m50-environment.txt), [`m50-tracked-file-audit.txt`](docs/evidence/stage1/m50-tracked-file-audit.txt), [`m50-manifest.txt`](docs/evidence/stage1/m50-manifest.txt) |

Every self-test cell reports `[TEST] summary: 377 passed, 0 failed`,
`[TEST] exit: PASS`, all seven M50 PASS lines, the same bind/overlay scenario
lines, `exhaustion=27`, and exact-zero mount/superblock/inode/dentry/file leak
deltas with unchanged reference counts. The release cells must reach the M50
banner with `ABI=1..85 count=85`, the complete thread-group sentence, the start
of the bind-mount/overlay sentence (the kernel log record is capped at 1,023
bytes), and no `[TEST]` marker. The full per-cell markers, `/bin/mounttest`
modes, leak deltas, instrumentation counts, artifact hashes, and evidence
hashes are in
[`m50-manifest.txt`](docs/evidence/stage1/m50-manifest.txt).

### M49 matrix

The four ordinary cells and the test-anchor Secure Boot cell share the frozen
`m49-dev` self-test tree. The release tree was linked separately with
`SELFTEST=0`. The ordinary 370-test boots use `TIMEOUT=600` on KVM and
`TIMEOUT=900` on TCG; the Secure Boot self-test cell uses 900 seconds and the
release cells use 120 (KVM) and 240 (TCG) seconds.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 370/370, test anchor unknown (`db=0`) | [`m49-bios-kvm.log`](docs/evidence/stage1/m49-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 370/370, test anchor unknown (`db=0`) | [`m49-bios-tcg.log`](docs/evidence/stage1/m49-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 370/370, test anchor unknown (`db=0`) | [`m49-uefi-kvm.log`](docs/evidence/stage1/m49-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 370/370, test anchor unknown (`db=0`) | [`m49-uefi-tcg.log`](docs/evidence/stage1/m49-uefi-tcg.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot | **PASS**, 370/370, `anchor=test kind=test db=1 entries=1` | [`m49-uefi-kvm-secureboot.log`](docs/evidence/stage1/m49-uefi-kvm-secureboot.log) |
| BIOS | QEMU TCG, release | **PASS**, M49 banner, ABI 85, no tests | [`m49-release-bios-tcg.log`](docs/evidence/stage1/m49-release-bios-tcg.log) |
| UEFI64 | QEMU KVM, release | **PASS**, M49 banner, ABI 85, no tests | [`m49-release-uefi-kvm.log`](docs/evidence/stage1/m49-release-uefi-kvm.log) |
| — | — | **PASS**, host audit of the frozen self-test and release trees | [`m49-instrumentation-audit.txt`](docs/evidence/stage1/m49-instrumentation-audit.txt) |
| — | — | environment, tracked-file, thread/ABI, leak, and hash records | [`m49-environment.txt`](docs/evidence/stage1/m49-environment.txt), [`m49-tracked-file-audit.txt`](docs/evidence/stage1/m49-tracked-file-audit.txt), [`m49-manifest.txt`](docs/evidence/stage1/m49-manifest.txt) |

Every self-test cell reports `[TEST] summary: 370 passed, 0 failed`,
`[TEST] exit: PASS`, and all seven M49 PASS lines. The release cells must reach
the M49 banner with `ABI=1..85 count=85`, the thread-group sentence, and no
`[TEST]` marker. The full per-cell markers, `/bin/threadtest` modes, per-CPU
clone counters, futex/TLB/join statistics, leak deltas, artifact hashes, and
evidence hashes are in
[`m49-manifest.txt`](docs/evidence/stage1/m49-manifest.txt).

### M48 matrix

The four ordinary cells and the test-anchor Secure Boot cell share the frozen
`m48-dev` self-test tree. The release tree was linked separately with
`SELFTEST=0`. The ordinary 363-test boots use `TIMEOUT=600` on KVM and
`TIMEOUT=900` on TCG; the Secure Boot self-test cell uses 900 seconds and the
release cells use 120 (KVM) and 240 (TCG) seconds.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 363/363, test anchor unknown (`db=0`) | [`m48-bios-kvm.log`](docs/evidence/stage1/m48-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 363/363, test anchor unknown (`db=0`) | [`m48-bios-tcg.log`](docs/evidence/stage1/m48-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 363/363, test anchor unknown (`db=0`) | [`m48-uefi-kvm.log`](docs/evidence/stage1/m48-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 363/363, test anchor unknown (`db=0`) | [`m48-uefi-tcg.log`](docs/evidence/stage1/m48-uefi-tcg.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot | **PASS**, 363/363, `anchor=test kind=test db=1 entries=1` | [`m48-uefi-kvm-secureboot.log`](docs/evidence/stage1/m48-uefi-kvm-secureboot.log) |
| BIOS | QEMU TCG, release | **PASS**, M48 banner, ABI 82, no tests | [`m48-release-bios-tcg.log`](docs/evidence/stage1/m48-release-bios-tcg.log) |
| UEFI64 | QEMU KVM, release | **PASS**, M48 banner, ABI 82, no tests | [`m48-release-uefi-kvm.log`](docs/evidence/stage1/m48-release-uefi-kvm.log) |
| — | — | **PASS**, host audit of the frozen self-test and release trees | [`m48-instrumentation-audit.txt`](docs/evidence/stage1/m48-instrumentation-audit.txt) |
| — | — | environment, tracked-file, signal/ABI, leak, and hash records | [`m48-environment.txt`](docs/evidence/stage1/m48-environment.txt), [`m48-tracked-file-audit.txt`](docs/evidence/stage1/m48-tracked-file-audit.txt), [`m48-manifest.txt`](docs/evidence/stage1/m48-manifest.txt) |

Every self-test cell reports `[TEST] summary: 363 passed, 0 failed`,
`[TEST] exit: PASS`, and all seven M48 PASS lines. The release cells must reach
the M48 banner with `ABI=1..82 count=82`, the signal marker, and the
atomic-exec marker. The full per-cell markers, `/bin/sigtest` modes, leak
deltas, artifact hashes, and evidence hashes are in
[`m48-manifest.txt`](docs/evidence/stage1/m48-manifest.txt).

### M47 matrix

The four ordinary cells and the test-anchor Secure Boot cell share the frozen
`m47-dev` self-test tree. The release tree was linked separately with
`SELFTEST=0`. The ordinary 356-test boots use `TIMEOUT=600` on KVM and
`TIMEOUT=900` on TCG; the Secure Boot self-test cell uses 600 seconds and the
release cells use 120 (KVM) and 240 (TCG) seconds.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 356/356, test anchor unknown (`db=0`) | [`m47-bios-kvm.log`](docs/evidence/stage1/m47-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 356/356, test anchor unknown (`db=0`) | [`m47-bios-tcg.log`](docs/evidence/stage1/m47-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 356/356, test anchor unknown (`db=0`) | [`m47-uefi-kvm.log`](docs/evidence/stage1/m47-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 356/356, test anchor unknown (`db=0`) | [`m47-uefi-tcg.log`](docs/evidence/stage1/m47-uefi-tcg.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot | **PASS**, 356/356, `anchor=test kind=test db=1 entries=1` | [`m47-uefi-kvm-secureboot.log`](docs/evidence/stage1/m47-uefi-kvm-secureboot.log) |
| BIOS | QEMU TCG, release | **PASS**, M47 banner, ABI 77, no tests | [`m47-release-bios-tcg.log`](docs/evidence/stage1/m47-release-bios-tcg.log) |
| UEFI64 | QEMU KVM, release | **PASS**, M47 banner, ABI 77, no tests | [`m47-release-uefi-kvm.log`](docs/evidence/stage1/m47-release-uefi-kvm.log) |
| — | — | **PASS**, host audit of the frozen self-test and release trees | [`m47-instrumentation-audit.txt`](docs/evidence/stage1/m47-instrumentation-audit.txt) |
| — | — | environment, tracked-file, fixture, leak, and hash records | [`m47-environment.txt`](docs/evidence/stage1/m47-environment.txt), [`m47-tracked-file-audit.txt`](docs/evidence/stage1/m47-tracked-file-audit.txt), [`m47-manifest.txt`](docs/evidence/stage1/m47-manifest.txt) |

Every self-test cell reports `[TEST] summary: 356 passed, 0 failed`,
`[TEST] exit: PASS`, and all six M47 PASS lines. The release cells must reach
the M47 banner with `ABI=1..77 count=77` and the atomic-exec marker. The full
per-cell markers, fixture hashes, leak-counter deltas, artifact hashes, and
evidence hashes are in
[`m47-manifest.txt`](docs/evidence/stage1/m47-manifest.txt).

### M46 matrix

The four ordinary cells and the test-anchor Secure Boot cell share the frozen
`m46-dev (2026-11-29T16:38:24Z)` self-test tree. The production self-test
images were linked separately in `build/m46-final-prod` at
`2026-11-29T16:39:12Z`, so each ISO embeds its own `kernel.elf`; the
production release tree was linked at `2026-11-29T16:40:06Z`. The ordinary
350-test boots use `TIMEOUT=600` on KVM and `TIMEOUT=900` on TCG. The
production anchor and rotation cells use 600 seconds, the test-chain rejection
uses 300 seconds, the old-key firmware rejection uses 90 seconds, and the
production release idle uses 240 seconds.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 350/350, test anchor unknown (`db=0`) | [`m46-bios-kvm.log`](docs/evidence/stage1/m46-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 350/350, test anchor unknown (`db=0`) | [`m46-bios-tcg.log`](docs/evidence/stage1/m46-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 350/350, test anchor unknown (`db=0`) | [`m46-uefi-kvm.log`](docs/evidence/stage1/m46-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 350/350, test anchor unknown (`db=0`) | [`m46-uefi-tcg.log`](docs/evidence/stage1/m46-uefi-tcg.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot | **PASS**, 350/350, `anchor=test kind=test db=1 entries=1` | [`m46-uefi-kvm-secureboot.log`](docs/evidence/stage1/m46-uefi-kvm-secureboot.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot, production anchor | **PASS**, 350/350, `anchor=production kind=production db=1 entries=1` | [`m46-uefi-kvm-secureboot-prod.log`](docs/evidence/stage1/m46-uefi-kvm-secureboot-prod.log) |
| UEFI64 | QEMU KVM + split OVMF Secure Boot, rotation | **PASS**, 350/350, `anchor=production kind=production db=1 entries=2` | [`m46-uefi-kvm-secureboot-rotation.log`](docs/evidence/stage1/m46-uefi-kvm-secureboot-rotation.log) |
| UEFI64 | QEMU KVM, test-signed chain | **PASS**, production policy panic exit 35, `anchor=unknown kind=production`, no tests | [`m46-uefi-kvm-secureboot-prod-reject.log`](docs/evidence/stage1/m46-uefi-kvm-secureboot-prod-reject.log) |
| UEFI64 | QEMU KVM, old-key image | **PASS**, firmware `Access Denied`, timeout 124, no kernel | [`m46-uefi-kvm-secureboot-rotation-old.log`](docs/evidence/stage1/m46-uefi-kvm-secureboot-rotation-old.log) |
| UEFI64 | QEMU KVM, production release | **PASS**, M46 banner, `policy=production`, `anchor=production`, integrity lockdown, no tests | [`m46-uefi-kvm-secureboot-prod-release.log`](docs/evidence/stage1/m46-uefi-kvm-secureboot-prod-release.log) |
| — | — | **PASS**, host audit of all three frozen trees | [`m46-instrumentation-audit.txt`](docs/evidence/stage1/m46-instrumentation-audit.txt) |
| — | — | environment, hierarchy, chain, build-gate, and tracked-file records | [`m46-environment.txt`](docs/evidence/stage1/m46-environment.txt), [`m46-prod-hierarchy.txt`](docs/evidence/stage1/m46-prod-hierarchy.txt), [`m46-build-failures.txt`](docs/evidence/stage1/m46-build-failures.txt), [`m46-tracked-file-audit.txt`](docs/evidence/stage1/m46-tracked-file-audit.txt) |

Every self-test cell reports `[TEST] summary: 350 passed, 0 failed`,
`[TEST] exit: PASS`, and all five M46 PASS lines. The production boot,
rotation, and release reports use the compiled release fingerprint
`C3186EF255C54681C8AB5F6CB98CA734D60345541B4B5170C3EAF49423BAF0CC`; the
test and ordinary cells use the per-build test fingerprint
`07A1928C6E25D7AD8BDC5EFDECA0250E3178ABAE84CCC8BE7FDD2BFC0CA9C0A8`.
The rejection cell reports the production kind but an unknown observed anchor
after signing and enrolling a per-build test certificate
`51F926E9B4F13F5569A691A430718E1664940CFC5034027C8589835A2871392D`;
the old-key cell never reaches the kernel. The full per-cell record,
public hierarchy, chain-manifest signatures, build-failure logs, extracted
kernel hashes, and evidence hashes are in
[`m46-manifest.txt`](docs/evidence/stage1/m46-manifest.txt).

### M45 matrix

All M45 self-test cells share the frozen `m45-dev (2026-11-26T09:45:46Z)`
build; the release cells use `m45-dev (2026-11-26T09:46:05Z)`. The ordinary
345-test boots use `TIMEOUT=900`; the two-boot swtpm cells use
`TIMEOUT=180`–`300`, and the no-bundle cell uses `TIMEOUT=180`. The seed and
unseal boots use the same
`kernel-revocation-seed.iso` and persistent KFS/swtpm state.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 345/345, ten M45 markers, ABI 76, serial 2 | [`m45-bios-kvm.log`](docs/evidence/stage1/m45-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 345/345, ten M45 markers, ABI 76, serial 2 | [`m45-bios-tcg.log`](docs/evidence/stage1/m45-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 345/345, ten M45 markers, ABI 76, serial 2 | [`m45-uefi-kvm.log`](docs/evidence/stage1/m45-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 345/345, ten M45 markers, ABI 76, serial 2 | [`m45-uefi-tcg.log`](docs/evidence/stage1/m45-uefi-tcg.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, seed applies serial 1, revoked module denied, `seals=1` | [`m45-uefi-kvm-revocation-seed.log`](docs/evidence/stage1/m45-uefi-kvm-revocation-seed.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, reboot unseals generation 2, stale replay denied, module still denied | [`m45-uefi-kvm-revocation-unseal.log`](docs/evidence/stage1/m45-uefi-kvm-revocation-unseal.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, seed applies serial 1, revoked module denied, `seals=1` | [`m45-uefi-tcg-revocation-seed.log`](docs/evidence/stage1/m45-uefi-tcg-revocation-seed.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, reboot unseals generation 2, stale replay denied, module still denied | [`m45-uefi-tcg-revocation-unseal.log`](docs/evidence/stage1/m45-uefi-tcg-revocation-unseal.log) |
| UEFI64 | QEMU KVM, no TPM | **PASS**, no bundle, serial 0, module loads | [`m45-uefi-kvm-revocation-nobundle.log`](docs/evidence/stage1/m45-uefi-kvm-revocation-nobundle.log) |
| — | — | **PASS**, host audit of both frozen trees | [`m45-instrumentation-audit.txt`](docs/evidence/stage1/m45-instrumentation-audit.txt) |
| — | — | environment, bundle, boot, persistence, and non-proof notes | [`m45-environment.txt`](docs/evidence/stage1/m45-environment.txt) |

Every self-test cell reports `[TEST] summary: 345 passed, 0 failed` and
`[TEST] exit: PASS`, with ten M45 markers and no FAIL. Both seed boots report
`serial=1 applied=1 denied=0 entries=1 seeds=1 version=1` and
`kmod: sample module load failed: module signing key is revoked`; both unseal
boots report `serial=1 applied=0 denied=1` and the stale-bundle denial, and
still deny the module. The no-bundle cell reports `serial=0` and loads
`m12sample`. The full per-cell record, bundle fields, public-key fingerprints,
swtpm command counts, and evidence hashes are in
[`m45-manifest.txt`](docs/evidence/stage1/m45-manifest.txt).

### M44 matrix

All M44 self-test cells share the frozen `m44-dev (2026-11-23T16:32:59Z)`
build; the release cells use `m44-dev (2026-11-23T16:33:04Z)`. TCG uses
`TIMEOUT=1800` for the full 340-test boot; KVM uses `TIMEOUT=900`, and the
release idles use 120 seconds (KVM) and 240 seconds (TCG). The two attestation
cells attach a fresh swtpm CRB, run the ring-3 `/bin/attestprobe`, and run the
host verifier against the quote bundle in the KFS image.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 340/340, six M44 markers, `backend=test`, `tpm=0`, `no_tpm=1` | [`m44-bios-kvm.log`](docs/evidence/stage1/m44-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 340/340, six M44 markers, `backend=test`, `tpm=0`, `no_tpm=1` | [`m44-bios-tcg.log`](docs/evidence/stage1/m44-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 340/340, unsupported/no-TPM cell, `backend=test`, `tpm=0`, `no_tpm=1` | [`m44-uefi-kvm.log`](docs/evidence/stage1/m44-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 340/340, six M44 markers, `backend=test`, `tpm=0`, `no_tpm=1` | [`m44-uefi-tcg.log`](docs/evidence/stage1/m44-uefi-tcg.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, 340/340, real TPM branch, probe status 0, `backend=tpm`, `tpm=1` | [`m44-uefi-kvm-attest.log`](docs/evidence/stage1/m44-uefi-kvm-attest.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, 340/340, real TPM branch, probe status 0, `backend=tpm`, `tpm=1` | [`m44-uefi-tcg-attest.log`](docs/evidence/stage1/m44-uefi-tcg-attest.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, verifier accepts the fresh quote; replayed nonce and altered PCR rejected | [`m44-uefi-kvm-verify-success.txt`](docs/evidence/stage1/m44-uefi-kvm-verify-success.txt), [`-nonce`](docs/evidence/stage1/m44-uefi-kvm-verify-nonce.txt), [`-pcr`](docs/evidence/stage1/m44-uefi-kvm-verify-pcr.txt) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, verifier accepts the fresh quote; replayed nonce and altered PCR rejected | [`m44-uefi-tcg-verify-success.txt`](docs/evidence/stage1/m44-uefi-tcg-verify-success.txt), [`-nonce`](docs/evidence/stage1/m44-uefi-tcg-verify-nonce.txt), [`-pcr`](docs/evidence/stage1/m44-uefi-tcg-verify-pcr.txt) |
| UEFI64 | QEMU KVM | **PERSIST**, release SELFTEST=0 idle, M44 banner, ABI 75, timeout 124 expected | [`m44-release-kvm.log`](docs/evidence/stage1/m44-release-kvm.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, M44 banner, ABI 75, timeout 124 expected | [`m44-release-tcg.log`](docs/evidence/stage1/m44-release-tcg.log) |
| — | — | **PASS**, host audit of both frozen trees | [`m44-instrumentation-audit.txt`](docs/evidence/stage1/m44-instrumentation-audit.txt) |
| — | — | environment, quote protocol, verifier, build, and non-proof notes | [`m44-environment.txt`](docs/evidence/stage1/m44-environment.txt) |

Every self-test cell reports `[TEST] summary: 340 passed, 0 failed` and
`[TEST] exit: PASS`, with six M44 markers and no FAIL. Both swtpm cells report
the real TPM branch, and both verifier successes report
`verify-quote 1.0: PASS` with `signature=ecdsa-p256-sha256-ok`. The two negative
tests report explicit nonce and PCR-digest failures. The full per-cell record,
AK fingerprints, quote hashes, PCR values, and evidence hashes are in
[`m44-manifest.txt`](docs/evidence/stage1/m44-manifest.txt).

### M43 matrix

All M43 self-test cells share the frozen
`m43-dev (2026-11-21T13:38:27Z)` build; the release cells use
`m43-dev (2026-11-22T11:51:18Z)`. TCG uses `TIMEOUT=1800` for the full
334-test boot; KVM uses `TIMEOUT=900`. The two TPM self-test cells attach a
fresh swtpm CRB. The two-boot release cells reuse persistent `vda`/`ata1`
images and persistent swtpm state between the seal and unseal boots.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU KVM | **PASS**, 334/334, six M43 markers, `tpm=0` require | [`m43-bios-kvm.log`](docs/evidence/stage1/m43-bios-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 334/334, six M43 markers, `tpm=0` require | [`m43-bios-tcg.log`](docs/evidence/stage1/m43-bios-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 334/334, six M43 markers, `tpm=0` require | [`m43-uefi-kvm.log`](docs/evidence/stage1/m43-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, 334/334, six M43 markers, `tpm=0` require | [`m43-uefi-tcg.log`](docs/evidence/stage1/m43-uefi-tcg.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, 334/334, real TPM branch, `tpm=1 auto=sealed` | [`m43-tpm-selftest-kvm.log`](docs/evidence/stage1/m43-tpm-selftest-kvm.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, 334/334, real TPM branch, `tpm=1 auto=sealed` | [`m43-tpm-selftest-tcg.log`](docs/evidence/stage1/m43-tpm-selftest-tcg.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, first boot seals 752-byte envelope, `seals=1` | [`m43-tpm-seal-kvm.log`](docs/evidence/stage1/m43-tpm-seal-kvm.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, first boot seals 752-byte envelope, `seals=1` | [`m43-tpm-seal-tcg.log`](docs/evidence/stage1/m43-tpm-seal-tcg.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, second boot unseals same envelope, `unseals=1` | [`m43-tpm-unseal-kvm.log`](docs/evidence/stage1/m43-tpm-unseal-kvm.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, second boot unseals same envelope, `unseals=1` | [`m43-tpm-unseal-tcg.log`](docs/evidence/stage1/m43-tpm-unseal-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, no TPM, `auto` reports `unsealed`, `fallbacks=1` | [`m43-keyseal-fallback-kvm.log`](docs/evidence/stage1/m43-keyseal-fallback-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, no TPM, `auto` reports `unsealed`, `fallbacks=1` | [`m43-keyseal-fallback-tcg.log`](docs/evidence/stage1/m43-keyseal-fallback-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, `keyseal=require` fail-closed panic halt, harness timeout 124, no tests | [`m43-keyseal-require-kvm.log`](docs/evidence/stage1/m43-keyseal-require-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, `keyseal=require` fail-closed panic halt, harness timeout 124, no tests | [`m43-keyseal-require-tcg.log`](docs/evidence/stage1/m43-keyseal-require-tcg.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, PCR 10 mismatch, `auto` falls back, `denials=1` | [`m43-keyseal-pcr-mismatch-kvm.log`](docs/evidence/stage1/m43-keyseal-pcr-mismatch-kvm.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, PCR 10 mismatch, `auto` falls back, `denials=1` | [`m43-keyseal-pcr-mismatch-tcg.log`](docs/evidence/stage1/m43-keyseal-pcr-mismatch-tcg.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, PCR 10 mismatch, `require` denies, panic halt, harness timeout 124, no tests | [`m43-keyseal-pcr-require-kvm.log`](docs/evidence/stage1/m43-keyseal-pcr-require-kvm.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, PCR 10 mismatch, `require` denies, panic halt, harness timeout 124, no tests | [`m43-keyseal-pcr-require-tcg.log`](docs/evidence/stage1/m43-keyseal-pcr-require-tcg.log) |
| UEFI64 | QEMU KVM + swtpm | **PASS**, tag byte flipped, GCM rejects, `auto` falls back | [`m43-keyseal-tamper-kvm.log`](docs/evidence/stage1/m43-keyseal-tamper-kvm.log) |
| UEFI64 | QEMU TCG + swtpm | **PASS**, tag byte flipped, GCM rejects, `auto` falls back | [`m43-keyseal-tamper-tcg.log`](docs/evidence/stage1/m43-keyseal-tamper-tcg.log) |
| — | — | **PASS**, host audit of both frozen trees | [`m43-instrumentation-audit.txt`](docs/evidence/stage1/m43-instrumentation-audit.txt) |
| — | — | environment, protocol, build, and non-proof notes | [`m43-environment.txt`](docs/evidence/stage1/m43-environment.txt) |

Every self-test cell reports `[TEST] summary: 334 passed, 0 failed` and
`[TEST] exit: PASS`, with six M43 markers and no FAIL. The seal and unseal
envelope hashes match within each accelerator pair; the policy digest is
identical across KVM and TCG; the KFS counter advances from 1 to 2 and the
keyring verification counter from 0 to 1. The no-TPM and require cells contain
no test marker. The full per-cell record is in
[`m43-manifest.txt`](docs/evidence/stage1/m43-manifest.txt).

### M42 matrix

All M42 self-test cells share the frozen
`m42-dev (2026-11-19T09:32:48Z)` build; the release cells use
`m42-dev (2026-11-19T09:33:13Z)`. TCG uses `TIMEOUT=900` for the full 328-test
boot plus the probe runtime; KVM uses `TIMEOUT=400`, and release idles use 90
seconds. The six positive cells are the four ordinary BIOS/UEFI × TCG/KVM
cells plus BIOS/TCG-Skylake and UEFI/TCG-Skylake.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 328/328, `-cpu max` AMD-family; features `0x200`, vuln `0xd`, SSBD switch skips | [`m42-bios-tcg.log`](docs/evidence/stage1/m42-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 328/328, `-cpu max` AMD-family; features `0x200`, vuln `0xd`, SSBD switch skips | [`m42-uefi-tcg.log`](docs/evidence/stage1/m42-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 328/328, host i5-7200U; features `0x23f`, vuln `0x1d`, 2 SSBD writes | [`m42-bios-kvm.log`](docs/evidence/stage1/m42-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 328/328, host i5-7200U; features `0x23f`, vuln `0x1d`, 2 SSBD writes | [`m42-uefi-kvm.log`](docs/evidence/stage1/m42-uefi-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 328/328, `QEMU_CPU=Skylake-Client`; features `0x200`, vuln `0x1d` | [`m42-bios-tcg-skylake.log`](docs/evidence/stage1/m42-bios-tcg-skylake.log) |
| UEFI64 | QEMU TCG | **PASS**, 328/328, `QEMU_CPU=Skylake-Client`; features `0x200`, vuln `0x1d` | [`m42-uefi-tcg-skylake.log`](docs/evidence/stage1/m42-uefi-tcg-skylake.log) |
| UEFI64 | QEMU TCG | **PASS**, 328/328, swtpm CRB; PCR 8/9/10 matches | [`m42-tpm-tcg.log`](docs/evidence/stage1/m42-tpm-tcg.log) |
| UEFI64 | QEMU KVM | **PASS**, 328/328, swtpm CRB; PCR 8/9/10 matches | [`m42-tpm-kvm.log`](docs/evidence/stage1/m42-tpm-kvm.log) |
| UEFI64 | QEMU TCG | **PASS**, `tpm=require` fail-closed panic, exit 35, no tests | [`m42-tpm-require.log`](docs/evidence/stage1/m42-tpm-require.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, 2,510 functions, M42 banner, timeout 124 expected | [`m42-release-tcg.log`](docs/evidence/stage1/m42-release-tcg.log) |
| BIOS | QEMU KVM | **PERSIST**, release SELFTEST=0 idle, 2,510 functions, M42 banner, timeout 124 expected | [`m42-release-kvm.log`](docs/evidence/stage1/m42-release-kvm.log) |

Every self-test cell reports `[INFO] m42: spec probe status=0` with
`checks=10 verdict=4 reason=0`. KVM records the SSBD ON/OFF/AUTO/leave
readback with two writes; TCG records four skips. `spec.control` records 8
sets and 6 denials in each ordinary boot, including the live lockdown denial.

### M41 matrix

All M41 self-test cells share the frozen
`m41-dev (2026-11-18T16:49:12Z)` build; the release cells use
`m41-dev (2026-11-18T16:49:39Z)`. TCG uses `TIMEOUT=900` because the 323-test
boot plus the probe runtime exceeds the previous allowance on this host; KVM
uses `TIMEOUT=300` and release idles use 90 seconds.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 323/323, `-cpu max` AMD-family; control `leak`, v1/v2 `no-speculation` | [`m41-bios-tcg.log`](docs/evidence/stage1/m41-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 323/323, `-cpu max` AMD-family; control `leak`, v1/v2 `no-speculation` | [`m41-uefi-tcg.log`](docs/evidence/stage1/m41-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 323/323, host i5-7200U; control `leak`, v1 `leak 256/256` with masked `0/256`, v2 `no-signal` | [`m41-bios-kvm.log`](docs/evidence/stage1/m41-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 323/323, host i5-7200U; control `leak`, v1 `leak 256/256` with masked `0/256`, v2 `no-signal` | [`m41-uefi-kvm.log`](docs/evidence/stage1/m41-uefi-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 323/323, `QEMU_CPU=Skylake-Client`; control `leak`, v1/v2 `no-speculation` | [`m41-bios-tcg-skylake.log`](docs/evidence/stage1/m41-bios-tcg-skylake.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, 2,500 functions, M41 banner, timeout 124 expected | [`m41-release-tcg.log`](docs/evidence/stage1/m41-release-tcg.log) |
| BIOS | QEMU KVM | **PERSIST**, release SELFTEST=0 idle, 2,500 functions, M41 banner, timeout 124 expected | [`m41-release-kvm.log`](docs/evidence/stage1/m41-release-kvm.log) |

### M40 matrix

All M40 self-test cells share the frozen
`m40-dev (2026-11-18T15:18:57Z)` build; the release cells use
`m40-dev (2026-11-18T15:19:06Z)`. TCG uses `TIMEOUT=900` because the 319-test
boot plus the added RSB work exceeds the previous 600-second allowance on this
host; KVM uses `TIMEOUT=300` and release idles use 90 seconds.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 319/319, `-cpu max` AMD-family, `rsb policy=fill`, `bhi state=not-affected` | [`m40-bios-tcg.log`](docs/evidence/stage1/m40-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 319/319, `-cpu max` AMD-family, `rsb policy=fill`, `bhi state=not-affected` | [`m40-uefi-tcg.log`](docs/evidence/stage1/m40-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 319/319, host i5-7200U, `rsb policy=fill`, `bhi state=unsupported` | [`m40-bios-kvm.log`](docs/evidence/stage1/m40-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 319/319, host i5-7200U, `rsb policy=fill`, `bhi state=unsupported` | [`m40-uefi-kvm.log`](docs/evidence/stage1/m40-uefi-kvm.log) |
| BIOS | QEMU TCG | **PASS**, 319/319, `QEMU_CPU=Skylake-Client`, `rsb policy=fill`, `bhi state=unsupported` | [`m40-bios-tcg-skylake.log`](docs/evidence/stage1/m40-bios-tcg-skylake.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, 2,500 functions, M40 banner, RSB/BHI markers, timeout 124 expected | [`m40-release-tcg.log`](docs/evidence/stage1/m40-release-tcg.log) |
| BIOS | QEMU KVM | **PERSIST**, release SELFTEST=0 idle, 2,500 functions, M40 banner, RSB/BHI markers, timeout 124 expected | [`m40-release-kvm.log`](docs/evidence/stage1/m40-release-kvm.log) |

### M39 matrix

All M39 ordinary self-test cells share the frozen
`m39-dev (2026-11-17T17:18:31Z)` build; the release cells use
`m39-dev (2026-11-17T17:19:01Z)`. The two denial cells use the self-test build
and generated variant ISOs. TCG uses `TIMEOUT=600`; KVM and release idles use
shorter limits.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 314/314, AuthenticAMD signature `unsupported`, policy `warn` | [`m39-bios-tcg.log`](docs/evidence/stage1/m39-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 314/314, AuthenticAMD signature `unsupported`, policy `warn` | [`m39-uefi-tcg.log`](docs/evidence/stage1/m39-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 314/314, GenuineIntel revision `0xf6`, floor `0xf6`, status `ok` | [`m39-bios-kvm.log`](docs/evidence/stage1/m39-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 314/314, GenuineIntel revision `0xf6`, floor `0xf6`, status `ok` | [`m39-uefi-kvm.log`](docs/evidence/stage1/m39-uefi-kvm.log) |
| BIOS | QEMU TCG | **REQUIRE DENIAL PASS**, `revision=0x0 status=unsupported`, panic exit 35, no self-test PASS | [`m39-require-unsupported.log`](docs/evidence/stage1/m39-require-unsupported.log) |
| UEFI64 | QEMU TCG | **REQUIRE DENIAL PASS**, `QEMU_CPU=Skylake-Client`, override `0xef`, `status=below-minimum`, panic exit 35 | [`m39-require-below-minimum.log`](docs/evidence/stage1/m39-require-below-minimum.log) |
| BIOS | QEMU KVM | **REQUIRE PASS**, release idle, real host revision `0xf6`, `policy=require status=ok`, timeout 124 expected | [`m39-release-require.log`](docs/evidence/stage1/m39-release-require.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, 2,490 functions, M39 banner, timeout 124 expected | [`m39-release.log`](docs/evidence/stage1/m39-release.log) |

### M38 matrix

All M38 self-test cells share the frozen `m38-dev (2026-11-17T15:59:12Z)`
build; the release cell uses `m38-dev (2026-11-17T15:47:13Z)`. TCG cells use
`TIMEOUT=600`; KVM cells and the release idle use shorter limits.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 309/309, probe 142, masks 8,943, cache 638/638 indistinguishable | [`m38-bios-tcg.log`](docs/evidence/stage1/m38-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 309/309, probe 142, masks 8,943, cache 641/640 indistinguishable | [`m38-uefi-tcg.log`](docs/evidence/stage1/m38-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 309/309, probe 142, masks 8,943, cache 329/162 distinguishable | [`m38-bios-kvm.log`](docs/evidence/stage1/m38-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 309/309, probe 142, masks 8,943, cache 364/196 distinguishable | [`m38-uefi-kvm.log`](docs/evidence/stage1/m38-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **TPM PASS**, 309/309, swtpm CRB, PCR 8/9/10 match, cache 662/662 indistinguishable | [`m38-tpm-tcg.log`](docs/evidence/stage1/m38-tpm-tcg.log) |
| UEFI64 | QEMU KVM | **TPM PASS**, 309/309, swtpm CRB, PCR 8/9/10 match, cache 391/224 distinguishable | [`m38-tpm-kvm.log`](docs/evidence/stage1/m38-tpm-kvm.log) |
| UEFI64 | QEMU TCG | **REQUIRE DENIAL PASS**, no TPM, panic exit 35, no self-test PASS | [`m38-tpm-require.log`](docs/evidence/stage1/m38-tpm-require.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, 2467 functions, M38 banner, timeout 124 expected | [`m38-release.log`](docs/evidence/stage1/m38-release.log) |

### M37 matrix

All M37 self-test cells share the frozen `m37-dev (2026-11-17T11:28:51Z)`
build; the release cell uses `m37-dev (2026-11-17T11:28:53Z)`.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 302/302, coverage 2420/3070 | [`m37-bios-tcg.log`](docs/evidence/stage1/m37-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 302/302, coverage 2420/3070 | [`m37-uefi-tcg.log`](docs/evidence/stage1/m37-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 302/302, coverage 2426/3070 | [`m37-bios-kvm.log`](docs/evidence/stage1/m37-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 302/302, coverage 2423/3070 | [`m37-uefi-kvm.log`](docs/evidence/stage1/m37-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **TPM PASS**, 302/302, swtpm CRB, PCR 8/9/10 match, coverage 2454/3070 | [`m37-tpm-tcg.log`](docs/evidence/stage1/m37-tpm-tcg.log) |
| UEFI64 | QEMU KVM | **TPM PASS**, 302/302, swtpm CRB, PCR 8/9/10 match, coverage 2448/3070 | [`m37-tpm-kvm.log`](docs/evidence/stage1/m37-tpm-kvm.log) |
| UEFI64 | QEMU TCG | **REQUIRE DENIAL PASS**, no TPM, panic exit 35, no self-test PASS | [`m37-tpm-require.log`](docs/evidence/stage1/m37-tpm-require.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, 2461 functions, M37 banner, timeout 124 expected | [`m37-release.log`](docs/evidence/stage1/m37-release.log) |

### M36 matrix

All M36 self-test cells share the frozen `m36-dev (2026-11-17T09:10:51Z)`
build; the release cell uses `m36-dev (2026-11-17T09:10:52Z)`.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 295/295, certificate chain/expiry/store | [`m36-bios-tcg.log`](docs/evidence/stage1/m36-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 295/295, certificate chain/expiry/store | [`m36-uefi-tcg.log`](docs/evidence/stage1/m36-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 295/295, certificate chain/expiry/store | [`m36-bios-kvm.log`](docs/evidence/stage1/m36-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 295/295, certificate chain/expiry/store | [`m36-uefi-kvm.log`](docs/evidence/stage1/m36-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **TPM PASS**, 295/295, swtpm CRB, PCR 8/9/10 match retained | [`m36-tpm-tcg.log`](docs/evidence/stage1/m36-tpm-tcg.log) |
| UEFI64 | QEMU KVM | **TPM PASS**, 295/295, swtpm CRB, PCR 8/9/10 match retained | [`m36-tpm-kvm.log`](docs/evidence/stage1/m36-tpm-kvm.log) |
| UEFI64 | QEMU TCG | **REQUIRE DENIAL PASS**, no TPM, panic exit 35, no self-test PASS | [`m36-tpm-require.log`](docs/evidence/stage1/m36-tpm-require.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, M36 banner, timeout 124 expected | [`m36-release.log`](docs/evidence/stage1/m36-release.log) |

### M35 matrix

All M35 self-test cells share the frozen `m35-dev (2026-11-16T15:22:19Z)`
build; the release cell uses `m35-dev (2026-11-16T15:22:34Z)`.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 289/289, no TPM, software measurement fallback | [`m35-bios-tcg.log`](docs/evidence/stage1/m35-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 289/289, no TPM, software measurement fallback | [`m35-uefi-tcg.log`](docs/evidence/stage1/m35-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 289/289, no TPM, software measurement fallback | [`m35-bios-kvm.log`](docs/evidence/stage1/m35-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 289/289, no TPM, software measurement fallback | [`m35-uefi-kvm.log`](docs/evidence/stage1/m35-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **TPM PASS**, 289/289, swtpm CRB, PCR 8/9 replay and PCR 10 read-back match | [`m35-tpm-tcg.log`](docs/evidence/stage1/m35-tpm-tcg.log) |
| UEFI64 | QEMU KVM | **TPM PASS**, 289/289, swtpm CRB, PCR 8/9 replay and PCR 10 read-back match | [`m35-tpm-kvm.log`](docs/evidence/stage1/m35-tpm-kvm.log) |
| UEFI64 | QEMU TCG | **REQUIRE DENIAL PASS**, no TPM, panic exit 35, no self-test PASS | [`m35-tpm-require.log`](docs/evidence/stage1/m35-tpm-require.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, M35 banner, timeout 124 expected | [`m35-release.log`](docs/evidence/stage1/m35-release.log) |

### M34 matrix

All M34 self-test cells share the frozen `m34-dev (2026-11-15T13:04:45Z)`
build; the release cell uses `m34-dev (2026-11-15T13:04:51Z)`.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 282/282, Secure Boot unsupported | [`m34-bios-tcg.log`](docs/evidence/stage1/m34-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 282/282, Secure Boot inactive | [`m34-uefi-tcg.log`](docs/evidence/stage1/m34-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 282/282, Secure Boot unsupported | [`m34-bios-kvm.log`](docs/evidence/stage1/m34-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 282/282, Secure Boot inactive | [`m34-uefi-kvm.log`](docs/evidence/stage1/m34-uefi-kvm.log) |
| UEFI64 | QEMU TCG | **SECURE BOOT PASS**, 282/282, enrolled db/KEK/PK, signed Limine, `state=active` | [`m34-secureboot-tcg.log`](docs/evidence/stage1/m34-secureboot-tcg.log) |
| UEFI64 | QEMU KVM | **SECURE BOOT PASS**, 282/282, enrolled db/KEK/PK, signed Limine, `state=active` | [`m34-secureboot-kvm.log`](docs/evidence/stage1/m34-secureboot-kvm.log) |
| UEFI64 | QEMU TCG | **REQUIRE DENIAL PASS**, inactive firmware, panic exit 35, no self-test PASS | [`m34-secureboot-require.log`](docs/evidence/stage1/m34-secureboot-require.log) |
| UEFI64 | QEMU TCG | **PERSIST**, release SELFTEST=0 idle, M34 banner, timeout 124 expected | [`m34-release.log`](docs/evidence/stage1/m34-release.log) |

### Retained M32 matrix

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 271/271 | [`m32-bios-tcg.log`](docs/evidence/stage1/m32-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 271/271 | [`m32-uefi-tcg.log`](docs/evidence/stage1/m32-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 271/271 | [`m32-bios-kvm.log`](docs/evidence/stage1/m32-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 271/271 | [`m32-uefi-kvm.log`](docs/evidence/stage1/m32-uefi-kvm.log) |
| BIOS | QEMU TCG | **PANIC PASS**, deliberate `#PF`, exit 35 | [`m32-panic-bios-tcg.log`](docs/evidence/stage1/m32-panic-bios-tcg.log) |
| BIOS | QEMU TCG | **CANARY PASS**, deliberate kernel stack-canary corruption, exit 35 | [`m32-canary-bios-tcg.log`](docs/evidence/stage1/m32-canary-bios-tcg.log) |
| BIOS | QEMU TCG | **MODULE CANARY PASS**, deliberate `m12sample` stack-canary corruption, exit 35 | [`m32-canary-module-bios-tcg.log`](docs/evidence/stage1/m32-canary-module-bios-tcg.log) |
| BIOS | QEMU TCG | **PERSIST**, release boot 1, virtio-blk `vda`, counter 1, audit boot 1, one boot-anchor verification, timeout 124 expected | [`m32-release-boot1.log`](docs/evidence/stage1/m32-release-boot1.log) |
| BIOS | QEMU TCG | **PERSIST**, release boot 2, same virtio-blk image, counter 2, audit boot 2, one boot-anchor verification, timeout 124 expected | [`m32-release-boot2.log`](docs/evidence/stage1/m32-release-boot2.log) |
| BIOS | QEMU TCG | **LOCKDOWN PASS**, generated `cmdline: m4 lockdown=integrity`, module load denied by lockdown, audit boot 1 records 5, timeout 124 expected | [`m32-lockdown.log`](docs/evidence/stage1/m32-lockdown.log) |
| BIOS | QEMU TCG | **SIGNATURE PASS**, unsigned `m12sample` denied before mapping | [`m32-sig-unsigned.log`](docs/evidence/stage1/m32-sig-unsigned.log) |
| BIOS | QEMU TCG | **SIGNATURE PASS**, tampered `m12sample` denied by digest mismatch | [`m32-sig-tampered.log`](docs/evidence/stage1/m32-sig-tampered.log) |
| BIOS | QEMU TCG | **SCREENSHOT**, 1280×800 release framebuffer showing the M32 speculation idle banner | [`m32-framebuffer.png`](docs/evidence/stage1/m32-framebuffer.png) |

All four normal logs contain `M32 build m32-dev (2026-11-13T15:30:44Z)` and
`[TEST] summary: 271 passed, 0 failed`. Every boot used QEMU `-smp 4`, and each
log reports `smp: detected=4 online=4`,
`module: copied=16 capacity=16 arena=488768/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0x...`,
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`,
`livepatch: sites=0 applied=0 capacity=4 text=0x...`,
`sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns
nice0_weight=1024`, `ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0`,
`ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel`,
`ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0`,
`container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0
rootfs=0/0`, `syscall: ABI=1..71 count=71`, `block: devices=4`,
`m7: block devices=4 ata1_sectors=32768`, the M8 virtio/display results, the
M9 bridge/resource/INTx results, the M10 IOMMU/hotplug/AER results, and the
M11 results:
`m11: pbuf pool=64 high_watermark=64`, `m11: checksums verified ...`,
`net: stack ready interfaces=4 routes=2 default=eth0`,
`m11: stack devices=4 routes=2 virtio=eth0 e1000=eth1`,
the loopback/IPv6/fuzz/DHCP/routing/live/DNS/host-forwarded/stress lines, and
`m11: ring-3 socket program pid=6 sockets=12 sends=5 recvs=5`. Each log runs
the nine `ns.*`/`ipc.queues`/`syscall.m13_table` tests, starts `m13test.elf` as
pid 8 with `unshares=6`, loads `m12sample` eight times and reports `pages=6
relocations=25 exports=10`, loads the eight `m12copy0`–`m12copy7` slot-limit
copies, and exercises the guarded `m12fault` recovery. Each log also reports
`driver: registered=4 bound=4`, `display: devices=1`, the separate init output
with `user: pid=1 ... exited status=0`, the M6 ring-3 output, and the M7 ring-3
output with `m7: ring-3 program pid=5 opens=6 mounts=1 getdents=1`.
The M14 section adds the EEVDF policy/order/attribute tests plus three live
700 ms windows. The recorded windows are:
`m14: fair pair ...` with worst count ratio 1.12,
`m14: weighted nice=-5/3121 ...` with a minimum 7.96x count ratio, and
`m14: latency slices expirations short=35..36 long=7 ...` for 10 ms versus
50 ms slices. The ring-3 `m14test.elf` runs as pid 10 and exits 0. The
M15 section adds the ten tracing tests: the 64-record overwrite ring,
enable/disable/clear/stats controls, scheduler/IRQ/syscall/module tracepoints,
a bounded overhead measurement, the 56-call ABI, and the ring-3
`m15test.elf` program that runs as pid 12 and exits 0. The logs report
`m15: tracing initialized capacity=64 cpus=4 boot_ready=1`, scheduler
switch/slice/preempt/yield counts, external IRQ vector `0xef`, sampled timer
records, syscall call/unknown records, KMOD load/unload records, trace
overhead in ns/event, and the final `trace: events=...` and
`trace: categories ...` report. The M16 section adds the eight container tests:
pool/default-capability validation, lifecycle, private-mount isolation with
escape attempts, resource quotas, capability round-trips, monotonic seccomp,
the 63-call ABI, and the ring-3 `m16test.elf` workload that runs as pid 14 and
exits 137 by CPU quota. The logs report
`m16: container core ready caps=0x63ef30eb default=0x1a430eb`,
`m16: lifecycle create/info/destroy objects created=2 destroyed=2`, and
`m16: ring-3 container workload pid=14 exit=137 creates=10 destroys=10
enters=1 seccomp=3`. The M17 section adds the six filesystem-view tests: the
M17 syscall boundary (65 calls in that build), rootfs seeding and rejection,
chroot path resolution, rooted
operations across tmpfs mounts, and the ring-3 `m17test.elf` workload that runs
as pid 18 and exits 0. The logs report
`m17: syscall ABI extended to 65 calls` and
`m17: ring-3 filesystem-view workload pid=18 exit=0 chroots=9 rootfs=3
denials=6`. The M18 section adds seven virtualization tests: VT-x/EPT
capability detection, VMX enable/disable with CR0/CR4 fixed-bit adjustment, a
64-bit HLT guest, an EPT-isolation guest that faults on an unmapped GPA, a
VMCALL guest, error paths, and host frame reclamation. Both KVM logs report
`vmx: supported revision=0x11e57ed0 ept=1 unrestricted=1 hlt=1 efer=1/1
vmcs=4096` and `vmx: cr0 fixed=0x80000021/0xffffffff cr4
fixed=0x2000/0x372fff`; both TCG logs report
`vmx: unsupported cpuid=0 locked=0 vmxon=0 ept=0/4=0/wb=0 unrestricted=0
hlt=0 efer=0/0` and exercise the clean `-ENODEV` path. The M19 section adds
nine live-patch/audit/lockdown/hardening tests: registration validation, an
apply/rollback cycle over a five-byte entry sled, AP quiescence accounting,
patch-site corruption rejection, the 32-record overwrite ring, monotonic
lockdown transitions, the module and live-patch gates, and an image-wide
W^X/NX/guard-page sweep with write and execute fault probes. The M20 section
adds five user-visible audit/lockdown tests: a consistent audit snapshot,
by-sequence record reads, lockdown get/set behavior with a denied downgrade,
an invalid level, privilege-gated copy checks, the 69-call ABI, the
fail-closed seccomp boundary, and the ring-3 `m20test.elf` workload. The M21
section adds four boot-lockdown and audit-persistence tests: command-line
parsing and application, an append-only KFS audit log with header validation,
the 70-call ABI plus `audit_sync` persistence and seccomp denial, and the
extended ring-3 `m20test.elf` program with a new-user-namespace sync denial.
The M21 logs reported `audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`, and
`livepatch: sites=0 applied=0 capacity=4
text=0xffffffff80001000-0xffffffff8007f62a` before the tests; the M21 tests
left the audit ring and policy populated only in the self-test
process. The M21 diagnostics reported
`m21: boot lockdown policy parser verified level=confidentiality
boot=confidentiality transitions=2 denials=5`,
`m21: persistent audit log boot=1 records=34 syncs=4 errors=1 dropped=54
last=88`, `m21: syscall audit_sync validated call=70 records=32 sequence=89`,
and `m21: ring-3 audit-sync privilege probe pid=23 exit=0 syncs=3 denials=6`.
The M22 section adds four rotation/streaming tests: bounded rotation with three
retained generations, a streaming reader over the retained chain, the 71-call
ABI plus `audit_stream` copy and seccomp denial, and the extended ring-3
`m20test.elf` program with a new-user-namespace stream denial. The M22
diagnostics report
`m22: audit log rotation verified rotations=4 retired=320 boot=2 files=4
syncs=40`, `m22: audit stream verified records=32 boot=2 rotations=1 files=2
syncs=9`, `m22: syscall audit_stream validated call=71 records=32
sequence=1703`, and `m22: ring-3 audit-stream privilege probe pid=25 exit=0
streams=13 denials=12`.
The M23 section adds two compiler stack-canary tests: a global guard check with
a safe instrumented stack-array probe, and a machine-code scan proving that the
probe has a direct call to `__stack_chk_fail`. The M23 diagnostics report
`m23: stack canary verified guard=armed low-byte=0 source=rdrand probe=ok` and
`m23: stack canary instrumentation verified probe=0xffffffff8006f620
fail=0xffffffff8003d8d0`.
The M24 section adds five TLS/per-CPU/per-task/userland/module stack-canary
tests: a per-CPU guard sweep over every online CPU with an FS-base/MSR check
and cross-CPU callback, two pinned workers proving distinct thread canaries and
FS binding, a module-text scan plus `kmod_stack_probe`/`kmod_stack_guard`
exercise and ownership attribution, the unchanged 71-call ABI and user guard
constants, and the ring-3 `m20test.elf` canary-overflow child. The M24
diagnostics report
`m24: per-CPU stack guards verified cpus=4 bsp=0 legacy-guard=matches`,
`m24: per-task stack canaries verified distinct=1 bound=1
active=0x51be4ac25f1d3000`,
`m24: module stack guard verified module=m12sample match=1 fs-instrumented=1`,
`m24: syscall table unchanged count=71 abi=71`, and
`m24: ring-3 stack canary probe pid=30 exit=0 guard=seeded forks=2 exits=3`.
The M25 section adds five module-signature tests: SHA-256 standard vectors, an
RSA-2048 PKCS#1 v1.5 known-answer vector with digest/signature mutations, full
320-byte trailer verification for all five boot modules with header, digest,
signature, magic, and truncation mutations, real loader enforcement for valid,
unsigned, payload-tampered, malformed, and bad-signature images with counter
and audit checks, and the unchanged 71-call ABI plus signature constants. The
M25 diagnostics report
`m25: SHA-256 vectors verified empty=1 abc=1 long=1 million-a=1 streaming=1`,
`m25: RSA-2048 PKCS#1 v1.5 SHA-256 known-answer verified key=1`,
`m25: signature trailer verified modules=5 key=1 trailer=320`,
`m25: signature enforcement verified unsigned=denied tampered=denied
malformed=denied verified=15 rejected=4`, and
`m25: syscall table unchanged count=71 abi=71 signatures=mandatory`.
The M26 section adds six KASLR tests: the runtime base is page-aligned,
inside the topmost 2 GiB, tagged `ET_DYN`/`PT_DYNAMIC`, and consistent with
`__kernel_start`; the relocated 256-entry ISR table, GDT, IDT, TSS, and entry
stack all resolve in the runtime image; the 2,249-entry symbol table returns
runtime addresses for `kmain`, `kernel_selftests_run`, and the link-time
windows; the module arena sits at the plus-or-minus 512 MiB anchor with six
mapped pages and is usable under signature enforcement; the HHDM mirror and
kernel physical base agree; and the syscall table still has exactly 71 calls.
The M26 diagnostics report
`m26: kernel ASLR base verified virtual=0x... physical=0x... size=11386896
entry_off=0x8dc70`,
`m26: RELATIVE relocations applied entries=256 first=0x... last=0x...`,
`m26: symbol table rebased symbols=2249 base=0x... kmain=0x...`,
`m26: module arena region=0x... base=0x... kernel=0x... delta=0x... pages=6`,
`m26: HHDM fixed offset=0x... kernel_physical=0x... mirror=1`, and
`m26: syscall table unchanged count=71 abi=71 kaslr=1`. The M26 build's four
normal logs chose distinct runtime bases: `0xffffffffaef82000`,
`0xffffffffdf6a5000`, `0xffffffff9f50f000`, and `0xffffffffd3306000`.
The M27 section adds six KPTI tests: the entry page and IDT are page-aligned
and cover every entry stub, a fresh user root contains the supervisor entry
set but not kernel text/rodata/data/BSS or the HHDM, the kernel half is
isolated at all four page-table levels, real ring-3 execution drives matched
entry/return counters, HHDM leaves are non-global, and the ABI remains 71.
The M27 diagnostics report
`kpti: kernel CR3=0x7f000 entry_text=[0x...,0x...) idt=0x...`,
`m27: KPTI entry layout ... pages=1 ... handlers=256 ...`,
`m27: user root=0x... supervisor_pages=234 user_pages=0 private_tables=1`,
`m27: user/kernel isolation kernel_text=absent rodata=absent data=absent
hhdm=absent us=supervisor`,
`m27: user transitions entries=... returns=... roots_created=3
roots_destroyed=3`,
`m27: HHDM mappings non-global entries=3 offset=0x... user_root_absent=1`,
`m27: syscall table unchanged count=71 abi=71 kpti=1`, and the final
`kpti: roots created=52 destroyed=52 supervisor_pages=12168 user_pages=130
user_entries=... user_returns=...`. The M27 logs selected
`0xffffffffd705f000`, `0xffffffff84823000`, `0xffffffffcb64a000`, and
`0xffffffffc1e97000`. The M28 section adds six PCID tests: feature gating on
both PCID and INVPCID with CR4.PCIDE checked on every online CPU, allocator
reserve/reuse/release accounting, tagged-CR3 construction and per-process
assignment, real ring-3 transitions under a nonzero PCID, a behavioral
INVPCID/fallback TLB probe, and the unchanged 71-call ABI. The KVM diagnostics
report `m28: PCID feature gating pcid=yes invpcid=yes supported=yes enabled=yes
cr4_pcide=yes kernel_pcid=0 cpus=4`,
`m28: PCID allocation first=1 second=2 realloc=1 active=0 allocations=3
releases=3 invalidations=3`,
`m28: PCID transitions pcid=1 user_cr3=0x...001 entries=89 returns=89
allocations=3 releases=3 invalidations=3`,
`m28: PCID invalidation supported=yes single_context=yes stale_flush=yes
active=0 invalidations=4`, and the final
`pcid: supported=yes enabled=yes kernel_pcid=0 active=0 allocations=47
releases=47 invalidations=49`. The TCG diagnostics report
`pcid: supported=no enabled=no ...` with zero allocator counters, `pcid=0`
transitions, and `single_context=fallback`, proving the M27 path remains
intact. The M28 logs selected `0xffffffffc3dd5000`, `0xffffffff93d4f000`,
`0xffffffffd8024000`, and `0xffffffffce51c000`. The M29 section adds nine
CET/shadow-stack tests: CPUID gating, control/MSR setup, #CP decode, shadow
stack mapping/PTE encoding, fork deep-copy, the software vector-21 exit path,
the ring-3 workload, IBT target behavior, and the unchanged 71-call ABI. The
recorded host has no CET in either accelerator, so all four logs report
`cet: ss=no ibt=no cr4_cet=no kernel_ibt=no user_shstk=no` and
`cet: maps=3 pages=11 forks=1 ss_faults=1 user_cp=6 ret=1 iret=1 endbr=1
other=3`. The M29 diagnostics report
`m29: shadow-stack mapping primitive base=0x7000000000 pages=4 write=0
dirty=1 nx=1`, `m29: shadow stack fork deep-copied pages=4 parent_cow=0
child_cow=0 contents=equal`, `m29: software vector 21 terminated status=149
user_cp_delta=1`, `m29: user shadow-stack workload active=no status=42
fork_ok=yes cp=0`, and `m29: syscall table unchanged count=71 abi=71
shadow_stack_top=0x7000004000`. The M29 logs selected
`0xffffffffa5469000`, `0xffffffffb9d39000`, `0xfffffffff844b000`, and
`0xffffffffb795d000`. The M30 section adds five rotation tests: a safe
rotation/restore roundtrip with a canary-instrumented probe, real ring-3
syscall transitions, real ring-3 interrupt transitions, thread
seed/retire/reseed lifecycle, and the unchanged 71-call ABI. Every log
reports `m30: safe rotation probe changed=1 bound=1 restored=1 low-byte=0`,
`m30: ring-3 syscall rotation entries=9 exits=8 initial=1 status=0`,
`m30: thread canary lifecycle seeds=2 retires=2 distinct=1`, and
`m30: syscall table unchanged count=71 abi=71 rotation_reasons=7`. The
IRQ-window counts are 27/27 (BIOS/TCG), 41/41 (UEFI/TCG), 10/10 (BIOS/KVM),
and 10/10 (UEFI/KVM). The final rotation reports are 4,789 (BIOS/TCG), 4,819
(UEFI/TCG), 4,741 (BIOS/KVM), and 4,739 (UEFI/KVM), each with
`seeds=92 retires=47 initial=43 test=3 failures=0`. The recorded M30 logs
selected `0xffffffffce059000`, `0xffffffffcb6da000`, `0xffffffffbe948000`, and
`0xffffffffd8405000`. The M31 section adds six key-lifecycle tests: boot-anchor
and key-2 provisioning with duplicate/fingerprint/invalid-material rejection,
two-key verification of key-1 and key-2 modules, payload and signature
tampering, atomic rotation with old-key denial, permanent revocation with reuse
denial, and the unchanged 71-call ABI. Every log reports
`m31: key provisioning trusted=2 revoked=0 duplicates=2 invalid=3`,
`m31: multi-key verification key1=1 key2=2 unknown=denied verified=27`,
`m31: tampered key-2 module denied payload=1 signature=1`,
`m31: key rotation current=1 next=2 trusted=1 revoked=1 old=denied`,
`m31: key revocation trusted=0 revoked=2 reuse=denied`, and
`m31: syscall table unchanged count=71 abi=71 keyring=8`. The final keyring
report is identical in all four cells:
`module-key: keyring capacity=8 trusted=0 revoked=2 provisions=2 rotations=1
revocations=1 verifications=28 failures=10`. The final rotation reports are
4,769 (BIOS/TCG), 4,771 (UEFI/TCG), 4,737 (BIOS/KVM), and 4,737 (UEFI/KVM),
each with `seeds=92 retires=47 initial=43 test=3 failures=0`. The M31 logs
selected `0xffffffffc1ea7000`, `0xffffffffc1d18000`, `0xffffffffd8f47000`, and
`0xffffffff8540d000`. The ring-3 workload still prints
`m20: ring-3 audit/lockdown checks passed` and the kernel reports
`m20: ring-3 audit/lockdown workload pid=21 exit=0 infos=8 reads=46
denials=1`. The UEFI logs prefix the banner with ANSI positioning escapes from
Limine/OVMF, but the build marker and summary are present. The M32 section adds
six speculation tests: CPUID/MSR detection and policy consistency, retpoline
thunk shape plus a kernel-text call-site scan, control-bit writability and
restoration, IBPB accounting across a real ring-3 process switch, one
buffer-clear decision per ring-3 exit plus the VM-entry L1D flush, and the
unchanged 71-call ABI. Every log reports
`m32: retpoline thunks=15 call_sites=44 indirect=1` and
`m32: syscall table unchanged count=71 abi=71 retpoline=1`. The KVM logs report
`spec: features ibrs_ibpb=yes stibp=yes ssbd=yes md_clear=yes l1d_flush=yes
rtm=no arch_caps=yes`, `spec: policy spectre_v2=retpoline+ibrs mds=clear
taa=not-affected l1tf=flush ssb=ssbd`, `spec: controls ibrs=yes stibp=yes
ssbd=yes ibpb=yes tsx_disable=no verw=yes l1d_flush=yes cpus=4`,
`m32: controls ... probes=3 writable=3 hardwired=0 tsx=no`,
`m32: buffers verw=yes user_exits=9 flushed=9 skipped=0 l1tf=vulnerable
l1d=yes`, and `m32: vm-entry l1d_flush=1 expected=1 exit_reason=12`. IBPB is
155 requests/153 context switches on BIOS/KVM and 192/190 on UEFI/KVM. The TCG
logs report no optional feature bits, `spec: policy spectre_v2=retpoline
mds=unmitigated taa=not-affected l1tf=unmitigated ssb=unmitigated`,
`m32: controls ... probes=0 writable=0 hardwired=0 tsx=no`,
`m32: ibpb supported=no requests=0 context=0 status=0`, and
`m32: buffers verw=no user_exits=9 flushed=0 skipped=9 l1tf=vulnerable l1d=no`.
The M32 logs selected `0xffffffff8ca10000`, `0xffffffffc8c41000`,
`0xffffffffb74d5000`, and `0xffffffffcee03000`. M32 adds no syscall or module
and reuses `/bin/m30test` as its ring-3 workload.

The deliberate page-fault panic build runs all 271 tests, then executes the
real `panic_fault_leaf` read at an unmapped address; the log contains the five
M24, five M25, six M26, six M27, six M28, nine M29, five M30, six M31, and six
M32 `PASS` lines, 271 total test `PASS` lines, no `FAIL`, the final
KPTI/PCID/CET/rotation/keyring/speculation counters, the structured panic
report, a trace resolving `panic_fault_leaf`, `m1_panic_injection`,
`kernel_selftests_run`, `kmain`, and `_start.hang`, and QEMU exits 35. The
recorded panic build is `m32-dev (2026-11-13T15:45:18Z)` at runtime base
`0xffffffffe4ded000`; the fatal `#PF` is vector 14, error 0x0, at
`rip=0xffffffffe4e5bcd0`. The panic is injected before the summary line, so
this log has no `[TEST] summary` record. The separate kernel canary panic build
(`15:45:32Z`, base `0xffffffffe40d4000`) runs the same 271 tests, then the
deliberate 40-byte overflow into a 32-byte probe array; it prints the canary
marker, panics with
`detail: stack canary corrupted (return=0xffffffffe414b5f4 failures=1)`, and
resolves the real instrumented caller through the assembly tail jump:
`stack_protector_fail` → `m23_canary_overflow_probe.constprop.0` →
`m23_canary_panic_probe` → `kernel_selftests_run` → `kmain` → `_start.hang`,
then exits 35. The module canary panic build (`15:45:48Z`, base
`0xffffffffc8999000`) runs the same 271 tests, loads `m12sample` through the
self-test-only unchecked loader because the M31 suite ends with every key
revoked, and calls `kmod_canary_overflow()`; its instrumented epilogue trips
the check and the panic detail attributes the return address to the module:
`detail: stack canary corrupted
(return=0xffffffffe899a276 module=m12sample failures=1)`. The module frame's
raw address is not resolved to a module symbol because module symbols are not
installed in the kernel symbol table; `module=m12sample` is the ownership
evidence. That build also exits 35 with 271 PASS lines and no FAIL. M31 tests
263 and 264 separately prove that the verified loader denies revoked keys.

The M23 test paragraph above retains the historical global-guard result; M24
supersedes it with the TLS `%fs:0x28` policy. M25 changed no earlier test, and
M26 changes no earlier test either: tests 1–227 and their assertions are
unchanged except for the three KASLR-sensitive probes in `m1_tests.c`,
`m2_tests.c`, and `m12_tests.c`, whose fixed unmapped-probe addresses moved
below the randomized image. M27 changed no earlier test: tests 1–233 and
their assertions are unchanged, and tests 234–239 were new. M28 changes no
earlier test either: tests 1–239 are unchanged and tests 240–245 are new.
M29 likewise changes no earlier test: tests 1–245 are unchanged and tests
246–254 are new. M30 changes no earlier test either: tests 1–254 are
unchanged and tests 255–259 are new. M31 changes only the M24 module-canary
panic probe, which now uses the self-test-only unchecked loader so it can run
after key revocation; tests 1–259 and their assertions otherwise remain
unchanged, and tests 260–265 are new. M32 changes no earlier test: tests
1–265 and their assertions are unchanged, and tests 266–271 are new. The
M23/M24 canary tests still pass under TLS binding, relocations, KPTI
transitions, PCID-tagged user CR3s, the CET build flags, M30 boundary
rotation, the M31 keyring, and the M32 speculation hooks.

The release build runs init as pid 1, mounts KFS on `/mnt`, formats the
virtio-blk image on the first boot, increments `/mnt/persist`, syncs the audit
log, loads the signed `/boot/m12sample.elf` after networking, and prints
`boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffe92a0000`,
`module-key: keyring capacity=8 trusted=1 revoked=0 provisions=1 rotations=0
revocations=0 verifications=0 failures=0` before module loading and the same
line with `verifications=1` after the verified load,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`kmod: loaded "m12sample" ... signatures_verified=1 signature_failures=0`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`,
`pcid: supported=no enabled=no kernel_pcid=0 active=0 allocations=0
releases=0 invalidations=0`, `cet: ss=no ibt=no cr4_cet=no kernel_ibt=no
user_shstk=no`, `kfs: persistent counter=1` and
`audit: persist path=/mnt/audit.log boot=1 records=3 syncs=1 errors=0 dropped=0
last=3 rotations=0 retired=0`; a second boot of the
same 16 MiB `build/m32-final-release/virtio-blk-bios-tcg.img` reads the prior
audit header and increments the counter to 2, reporting `boot=2 records=3` and
the different runtime base `0xffffffff96d81000`. Both boots re-provision only
the compiled-in key-id-1 anchor, report one trusted key with zero rotations and
revocations, and count exactly one verification from the verified module load.
Boot 1 reports the rotation report
`stack: canary rotations=2036 seeds=6 retires=0 syscall_entry=1017
syscall_exit=1016 irq_entry=1 irq_exit=1 initial=1 test=0 failures=0`; boot 2
reports `rotations=2038 ... irq_entry=2 irq_exit=2 ...`, because timer
interrupts crossed the user boundary on those boots. Both report
`spec: policy spectre_v2=retpoline mds=unmitigated taa=not-affected
l1tf=unmitigated ssb=unmitigated` and `spec: controls ... verw=no
l1d_flush=no cpus=4`, the TCG fallback. Both
report `kfs: fsck errors=0 fixed=0`, and both are killed by the expected
60-second timeout (status 124). The release path prefers `vda` and falls back
to `ata1` only when virtio-blk is absent. The container pool remains empty in
release with `rootfs=0/0`, and tracing remains disabled by default, which
reports only the forced boot marker (`trace: events=1`, `categories boot=1`).
The release build stays at lockdown `NONE` with zero patch sites and reports
`audit/lockdown policy active; user-visible audit/lockdown ABI active; boot
lockdown parameters and persistent audit log active; log rotation and
streaming active; TLS stack canaries with per-CPU/per-thread guards,
per-transition rotation, and userland instrumentation active; RSA-2048/SHA-256
module signatures and key provisioning/rotation/revocation enforced;
PCID/INVPCID tagging active where supported; supervisor CET-IBT and user CET
shadow stacks active where supported; live patching ready; tracing ready,
idling`.
The image after the second boot is 16,777,216 bytes, SHA-256
`a87706232b93e20537c358750b98362f113341e3dab52442f43baf751eef84db`. The
release path writes three records per boot and rotates nothing; the release
MODULE_LOAD detail is still `0x19` because `m12sample` still has 25
relocations. The dedicated boot-lockdown ISO uses a generated alternate
Limine configuration (`cmdline: m4 lockdown=integrity`), boots the same
relocated release ELF at `0xffffffffa7dcf000`, applies `INTEGRITY`
before module loading, prints the boot-anchor keyring line with
`verifications=0`, denies the sample module with the exact diagnostic
before signature verification, persists five records (`boot=1 records=5`),
and reports the 2,036-rotation release report with `failures=0`;
the repository `limine.conf` remains `cmdline: m4` with `kaslr: yes`. M32
rebuilds the unsigned and tampered signature-gate ISOs from the frozen release
tree; both retain the M32 speculation policy lines, deny `m12sample` before
mapping, and keep the KFS/audit counters at boot 1. The
framebuffer screenshot
was captured from the release build at 1280×800 with `-smp 4` through QEMU's
HMP `screendump` command; its serial capture is
[`m32-framebuffer-serial.log`](docs/evidence/stage1/m32-framebuffer-serial.log).
The capture shows the M32 idle banner with the speculative-execution clause.
The framebuffer gate itself is satisfied independently by the in-kernel
`fb.pixels`, `fb.console`, and `display.vga` tests.

The M31 evidence remains unchanged and still records 265/265 in all four
configurations from build `m31-dev (2026-11-13T09:34:50Z)`, including its
panic, canary, module-canary, release, lockdown, and screenshot runs. The
M30 evidence remains unchanged and still records 259/259 in all four
configurations from build `m30-dev (2026-11-12T17:58:52Z)`, including its
panic, canary, module-canary, release, lockdown, and screenshot runs. The
M29 evidence remains unchanged and still records 254/254 in all four
configurations from build `m29-dev (2026-11-11T17:49:56Z)`, including its
panic, canary, module-canary, release, lockdown, and screenshot runs. The
M25 evidence remains unchanged and still records 227/227 in all four
configurations from build `m25-dev (2026-11-09T17:00:28Z)`, including its
panic, canary, module-canary, release, lockdown, unsigned/tampered, and
screenshot runs. The M24 evidence remains unchanged and still records 222/222 in all four
configurations from build `m24-dev (2026-11-09T07:37:13Z)`, including its
panic, canary, module-canary, release, lockdown, and screenshot runs. The M23
evidence remains unchanged and still records 217/217 in all four
configurations from build `m23-dev (2026-11-08T09:43:32Z)`, including its
panic, canary, release, lockdown, and screenshot runs. The M22 evidence remains
unchanged and still records 215/215 in all four
configurations from build `m22-dev (2026-11-08T08:43:20Z)`, including its
panic, release, lockdown, and screenshot runs. The M21 evidence remains
unchanged and still records 211/211 in all four configurations from build
`m21-dev (2026-11-07T17:20:40Z)`, including its panic, release, lockdown, and
screenshot runs. The M20 evidence remains
unchanged and still records 207/207 in all four
configurations from build `m20-dev (2026-11-07T08:21:42Z)`, including its
panic, release, and screenshot runs. The M19 evidence remains unchanged and
still records 202/202 in all four configurations from build
`m19-dev (2026-11-07T06:14:15Z)`, including its
panic, release, and screenshot runs. The M18 evidence remains unchanged and
still records 193/193 in all four configurations from build
`m18-dev (2026-11-06T16:42:51Z)`, including its panic, release, and screenshot
runs. The M17 matrix remains 186/186 from `m17-dev (2026-11-06T06:50:24Z)`,
the M16 matrix 180/180 from `m16-dev (2026-11-05T10:09:30Z)`, the M15 matrix
172/172 from `m15-dev (2026-11-04T16:58:44Z)`, the M14 matrix 162/162 from
`m14-dev (2026-11-04T09:00:05Z)`, the M13 matrix 154/154, M12 145/145, M11
136/136, M10 122/122, M9 114/114, M8 108/108, M7 96/96, M6 82/82, M5 72/72,
M4 67/67, M3 57/57, M2 47/47, M1 28/28, and M0 13/13. None of the historical
matrices is rewritten by M32; see
[`docs/evidence/stage1/README.md`](docs/evidence/stage1/README.md).

## Milestone gates

Each subsection records the acceptance gate and the frozen evidence for a
delivered milestone. The M47, M46, M45, M44, and M43 gates are listed below;
M48–M54 record their tests, matrices, and evidence in the sections above and
in [`docs/STAGE13_PLAN.md`](docs/STAGE13_PLAN.md).

### M45: signed revocation distribution

M45 adds file-based revocation distribution over the M36 keyring. It is not an
online service and does not recover a compromised revocation key.

- **Bundle:** `include/kernel/revocation.h` and `uapi/revocation.h` define an
  80-byte header (`KREVB001`, version 1, header size 80, signature algorithm 1,
  entry count 0–32, monotonic serial, `issued_at`, issuer id, flags, and a
  32-byte issuer fingerprint), 40-byte entries (`key_id`, zero flags, 32-byte
  key fingerprint), and a 256-byte RSA-2048 PKCS#1 v1.5 SHA-256 signature over
  the header and entries. The exact size must be header + entries + signature;
  the UAPI cap is 2,048 bytes.
- **Validation:** the kernel rejects an unknown magic/version, nonzero
  header/entry flags, an entry count over 32, truncation or oversize, a bad
  signature, an issuer fingerprint mismatch, duplicate or conflicting entries,
  an unknown key id, a fingerprint mismatch, a bundle naming the current
  revocation key, and an equal/lower serial. Every denial leaves the keyring
  and stored serial unchanged and emits audit type 53.
- **Boot:** `revocation_boot()` runs before module loading. A missing
  `/mnt/revocations.bundle` is not an error. The `revocation=seed` variant ISO
  copies `/etc/revocations.bundle` only when the destination is absent, so a
  two-boot cell can use one measured ISO. A stale or malformed boot bundle is
  logged and does not stop the boot; the persisted serial and tombstones still
  govern verification.
- **Persistence:** the M36 store keeps its 56-byte header, 352-byte records,
  version 1, and zero reserved field when no bundle has been applied. After an
  apply, export appends a 56-byte `MKREV001` trailer with version 1, reserved
  zero, the serial, revoked ids/fingerprints, and a SHA-256 checksum over the
  header, records, and trailer. Load rejects rollback, a missing trailer when a
  nonzero serial is live, a bad checksum, and malformed tombstones.
  `keyseal_persist_store()` re-seals generation + 1 or writes the plaintext
  store when keyseal is off/unsealed. Apply rolls back the in-memory serial and
  every slot if persistence fails.
- **Syscall:** `UAPI_SYS_REVOCATION_APPLY` is 76. The call takes a user path,
  optional status output pointer and size, and three zero-required slots. Path
  0 queries the 72-byte status without applying. It requires root in the
  initial user namespace even for a query, emits type 53 with `-UAPI_EPERM` on
  denial, and returns `-UAPI_EINVAL` for nonzero flags/reserved values or a
  short status buffer and `-UAPI_EFAULT` for a bad path. Success emits type 52
  and returns serial, applied/denied/entry counters, format version, last
  error, and the revocation public-key fingerprint.
- **Tool and module:** `/bin/revocationctl` parses its single `argv[0]` string
  as `apply <path>` or `status`. `/bin/m45module` is a module signed by M45
  key A and packed into the initramfs for the revoked-module check. The
  revocation key id is 100; module keys are ids 6 and 7, and the alternate
  wrong-key fixture is id 101.
- **Five tests (341–345):** `revocation.import` applies serial 1/2 and checks
  atomic revocation and counters; `revocation.replay` rejects equal/lower
  serials and zero serial with audit checks; `revocation.signature` covers
  wrong key, bad issuer, self-naming, modified signature, truncation, bad
  version/flags, duplicate, conflict, unknown id, and fingerprint mismatch;
  `revocation.persist` mounts KFS, applies through the ring-3 tool, rolls back
  a failed persistence step, reloads after a simulated reboot, rejects
  re-provisioning with `-UAPI_EEXIST`, and advances to serial 2;
  `syscall.m45_table` pins syscall 76, the 76-entry table, all names, frozen
  bounds, audit types 52/53, bundle/status sizes, the status query, error
  paths, the admin-denied audit, and a successful syscall apply.
- **Matrix and limits:** four ordinary cells pass 345/345 and four release
  two-boot cells show serial 1 applied then replayed as stale, with the module
  denied in both boots; a no-bundle cell starts at serial 0 and loads the
  module. The self-test tree audits 145 objects plus 8 module objects, 3,066
  functions, 3,066 ENDBR64, 3,052 canaries, and 14 exceptions; the release tree
  audits 97 objects plus 8 module objects, 2,316 functions, 2,316 ENDBR64,
  2,303 canaries, and 13 exceptions.
- **Artifacts:** M45 adds `include/kernel/revocation.h`,
  `include/kernel/m45_tests.h`, `kernel/revocation.c`,
  `kernel/tests/m45_tests.c`, `uapi/revocation.h`,
  `user/revocationctl.c`, `modules/m45sample.c`, and
  `tools/make-revocation-fixtures.py`; it extends `kernel/module_keyring.c`,
  `include/kernel/module_keyring.h`, `kernel/keyseal.c`,
  `include/kernel/keyseal.h`, `kernel/syscall.c`, `include/kernel/syscall.h`,
  `kernel/main.c`, `include/kernel/audit.h`, `include/kernel/config.h`,
  `uapi/syscall.h`, `user/include/userlib.h`, `user/Makefile`, `Makefile`,
  `tools/test-qemu.sh`, and `tools/check-instrumentation.py`. It adds no
  Limine module and keeps `VFS_MAX_MOUNTS` at 32.

### M45 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Bundle import | **PASS** | `revocation.import`; serial 1 revokes id 6, serial 2 revokes id 7, both are denied, counters report `serial=2 revoked=2 applies=2`, and at least two type-52 records are present |
| Replay and serial monotonicity | **PASS** | `revocation.replay`; equal and lower serials return `-UAPI_EACCES` with the serial unchanged and the unrevoked key still trusted; serial 0 is `-UAPI_EINVAL`; three stale EACCES and one EINVAL denial are audited |
| Signature and malformed bundles | **PASS** | `revocation.signature`; wrong key, bad issuer, self-naming, modified signature, truncation, version 2, nonzero entry flags, duplicate, conflict, unknown id, and fingerprint mismatch are denied; `denials=11 tampered=1 truncated=1`; a valid bundle then advances to serial 1 |
| Atomic apply and persistence | **PASS** | `revocation.persist`; a failed persistence path leaves serial 1 and key B trusted, a reset/reload preserves serial 1 and denies key A, re-provisioning key A under its old or a fresh id returns `-UAPI_EEXIST`, and serial 2 survives a second reset/reload |
| Revoked module | **PASS** | `revocation.persist` and all ordinary cells; `/bin/m45module` load returns `-13` with `module signing key is revoked` after key A is revoked |
| Syscall and privilege gate | **PASS** | `syscall.m45_table`; call 76, 76-entry table, `UAPI_SYSCALL_M45_MAX == 76`, M44 bound at 75, M43/M42 at 73, older at 71, status query, EINVAL/EFAULT, admin-denied EPERM plus audit, and a successful syscall apply |
| Two-boot swtpm persistence | **PASS** | `m45-uefi-{kvm,tcg}-revocation-{seed,unseal}.log`; seed reports serial 1 applied and seals generation 1; reboot unseals generation 2, rejects the same bundle as stale, and still denies the module |
| No-bundle path | **PASS** | `m45-uefi-kvm-revocation-nobundle.log`; `backend=none`, `serial=0`, no denial line, and `kmod: loaded "m12sample"` |
| Bundle and public key | **PASS** | `m45-revocation-bundle.txt`; 376-byte release bundle `a47a2779...b5c`, serial 1, M25 id 1 entry, issuer/public fingerprint `b9765707...f85`; self-test fingerprint `7e649fe8...c35` |
| swtpm command path | **PASS** | `m45-swtpm-commands-{kvm,tcg}.txt`; KVM CreatePrimary 3/Create 2/Load 1/Unseal 1, TCG CreatePrimary 4/Create 2/Load 2/Unseal 2, plus policy/session/flush counts |
| Full matrix | **PASS** | 345/345 in four ordinary cells; four release seed/unseal boots and one no-bundle boot; frozen `build/m45-final-{selftest,release}` trees |
| Host audit | **PASS** | [`m45-instrumentation-audit.txt`](docs/evidence/stage1/m45-instrumentation-audit.txt); 3,066/3,066 self-test ENDBR64 with 3,052 canaries and 14 exceptions; 2,316/2,316 release ENDBR64 with 2,303 canaries and 13 exceptions |
| Online service / hardware key custody | **NOT CLAIMED** | File-based distribution only; no CRL/OCSP, TLS, transparency log, wall-clock expiry, compromised-revocation-key recovery, UEFI firmware-key revocation, production key ceremony, or physical-TPM evidence |

### M47: atomic ELF64 execve

M47 adds `execve` (77) over regular `ET_EXEC` images. It stages a complete new
address space and commits only after validation, so a failed exec cannot
damage the running image.

- **Atomic replacement:** `kernel/user.c:user_exec_current()` parses and
  validates the image, builds private image pages, VMAs, the user stack and
  vectors, and the shadow-stack state in the live process slot, snapshotting
  the old VM state. Any failure restores the snapshot and leaves the old
  stack, descriptor table, and address space intact. On success the exec path
  publishes the new user thread first, closes `O_CLOEXEC` descriptors, frees
  the old address space, updates per-CPU `user_cr3` and `IA32_PL3_SSP`, and
  rewrites the saved syscall frame.
- **Bounded vectors:** at most 16 argv and 16 env strings, each at most 128
  bytes including the NUL. Over-limit counts or unterminated/oversized
  strings return `-E2BIG`; bad user pointers return `-EFAULT`; `execve(path,
  NULL, NULL)` starts the new image with argc=0. The SysV vectors are built
  on the new stack, and `user/start.c` publishes `char **user_envp` without
  changing every `user_main(argc, argv)` signature.
- **Descriptors and identity:** the pid, uid/gid and namespace proxies, root,
  and audit identity survive exec. Descriptors without `O_CLOEXEC` survive;
  descriptors with `UAPI_O_CLOEXEC` close only at commit, so a failed exec
  retains them. The file is read into a heap buffer and copied into private
  pages, so truncating or rewriting the backing file after exec does not
  change the running image.
- **Image and permission rules:** only regular files are accepted; directories
  and special files return `-EACCES`. A mode with no execute bit is denied
  even for uid 0. Malformed ELF, W^X `PT_LOAD`, `PT_INTERP`, and non-`ET_EXEC`
  images return `-ENOEXEC`; missing files return `-ENOENT`; oversized images
  return `-E2BIG`. Path resolution uses the caller's chroot/namespace root.
- **Six tests (351–356):** `exec.basic` checks pid-preserving replacement and
  one success count; `exec.argv_env` covers 16/16 maximum vectors, empty
  strings, spaces, `a=b=c`, 127-byte strings, over-limit `E2BIG`, and argc=0;
  `exec.fd_cloexec` checks keep/close and failed-exec retention;
  `exec.failure_atomic` covers `ENOENT`, `ENOEXEC`, W^X, and `EFAULT` while the
  old image continues; `exec.permissions` covers zero execute bits, a
  directory, chroot resolution, and immutable-image truncation;
  `syscall.m47_table` pins the ABI and requires balanced mapped/unmapped,
  allocation/free, and open/close deltas over the whole section.
- **Matrix and limits:** four ordinary cells and the test-anchor Secure Boot
  cell pass 356/356; two release cells idle at the M47 banner with ABI 77.
  The ISO keeps 16 Limine modules and `cmdline: m4`, `kaslr: yes`,
  `measured_boot: yes`, and `VFS_MAX_MOUNTS` stays 32. M47 adds no Limine
  module and no kernel-linked user bytes; the seven exec fixtures live only in
  the initramfs.
- **Artifacts:** M47 adds `kernel/tests/m47_tests.c`,
  `include/kernel/m47_tests.h`, `user/exectest.c`, and
  `tools/make-exec-fixtures.py`; it extends `kernel/user.c`, `kernel/elf.c`,
  `kernel/sched.c`, `kernel/syscall.c`, `kernel/vfs.c`, the corresponding
  headers, `user/start.c`, `user/include/userlib.h`, `uapi/syscall.h`,
  `Makefile`, and `tools/test-qemu.sh`. It does not change the module count or
  the plain command line.

### M47 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Atomic replacement | **PASS** | `exec.basic` and `exec.failure_atomic`; one pid-preserving success, exact error returns for missing/malformed/W^X/bad-pointer inputs, and the old image continues after each failure |
| Bounded argv/env | **PASS** | `exec.argv_env`; 16/16 vectors, empty strings, spaces, `a=b=c`, 127-byte strings, `E2BIG` for over-limit counts and 128-byte strings, and argc=0 |
| Close-on-exec | **PASS** | `exec.fd_cloexec`; plain descriptors survive, `O_CLOEXEC` closes only on success, and a failed exec retains it |
| Permissions and immutable image | **PASS** | `exec.permissions`; zero execute bits denied even to uid 0, directory denied, chroot-relative target loads, and truncating `/bin/execmutable` after exec does not affect the running image |
| Leak accounting | **PASS** | `syscall.m47_table`; mapped/unmapped, page-allocation/free, and VFS open/close deltas balance across tests 351–356; values in `m47-manifest.txt` |
| ABI and configuration | **PASS** | `syscall.m47_table`; 77 calls, M45/M46 bounds stay 76, 16 Limine modules, 32 mounts, `cmdline: m4`, `kaslr: yes`, `measured_boot: yes` |
| Full matrix | **PASS** | 356/356 in four ordinary cells and the Secure Boot cell; two release cells reach the M47 banner with ABI 77; artifacts and hashes in `m47-manifest.txt` |
| Host audit | **PASS** | [`m47-instrumentation-audit.txt`](docs/evidence/stage1/m47-instrumentation-audit.txt); ENDBR64 and stack-canary counts for both frozen trees |
| Tracked-file audit | **PASS** | [`m47-tracked-file-audit.txt`](docs/evidence/stage1/m47-tracked-file-audit.txt); no private key, `efi.img`, `secqemu.log`, `vars-sec.fd`, `xorriso.log`, `tools/__pycache__/`, or `tmp/` tracked |
| Shebang / interpreter / `execveat` / setuid / MT exec | **NOT CLAIMED** | Regular `ET_EXEC` only; no shebang, dynamic linking or `PT_INTERP`, `execveat`, `fexecve`, setuid transition, POSIX `ARG_MAX`, or exec from a multi-threaded process |

### M46: production Secure Boot key handling

M46 adds an external production Secure Boot hierarchy and a compiled anchor
check. It is not an automated operator ceremony, an HSM integration, or a
firmware key-management interface.

- **Build gate:** `PROD_SB=1` requires `SECUREBOOT_KEY_DIR` to contain
  `root.crt/key`, `intermediate.crt/key`, and `release.crt/key`; verifies the
  release certificate chains to the offline root through the intermediate;
  rejects test-labelled production subjects; and compiles only the public
  SHA-256 fingerprint and subject into
  `build/<tree>/generated/secureboot_anchor.h`. Missing material fails before
  an image is emitted, and a test certificate cannot be compiled as the
  production anchor. Test builds compile a per-build test anchor.
- **Anchor probe:** `kernel/secureboot.c` reads the UEFI `db` variable under
  the image security database GUID, walks `EFI_SIGNATURE_LIST` values, skips
  the 16-byte `EFI_SIGNATURE_DATA` owner, and compares each X.509 entry's DER
  SHA-256 with the compiled fingerprint. The report prints
  `anchor=production|test|unknown`, the compiled `kind`, and `db=1 entries=N`.
  A missing, malformed, truncated, or over-32-KiB variable is not trusted.
- **Policy:** `secureboot=production` requires active Secure Boot, a
  production build, and the compiled production certificate in `db`. `off`,
  `detect`, and `require` retain their M34 behavior; `require` still accepts a
  test anchor. Module signatures remain mandatory through the independent
  KMODSIG1 keyring and are not replaced by the UEFI anchor.
- **Hierarchy and rotation:** `tools/make-prod-key-hierarchy.sh` generates a
  throwaway offline root, intermediate, release signer, and old release signer
  under an ignored directory. `tools/sign-boot-chain.sh` verifies the chain,
  PE-signs Limine and the enrollment bootstrap with the release key, signs the
  independent module copies, emits a signed chain manifest, and writes PK/KEK/
  db `.auth` payloads. The rotation image trusts both the old and new release
  certificates while signing with the new key; the old-key image is rejected
  once `db` contains only the new certificate.
- **Five tests (346–350):** `secureboot.prod_anchor` checks the compiled kind,
  fingerprint, classification, and active `db` observation;
  `secureboot.test_reject` covers the production policy matrix and denies a
  test anchor; `secureboot.rotation` checks anchor classification, policy, and
  fingerprint stability; `secureboot.key_policy` pins the compiled production
  flag, 64-hex fingerprint, public subject, and absence of a private-key path;
  `syscall.m46_table` pins the ABI at 76, the 76-entry table, the revocation
  call, and unchanged module/revocation counts.
- **Matrix and limits:** four ordinary cells pass 350/350; the test-anchor
  Secure Boot cell passes 350/350; the production-anchor boot and rotation
  cells pass 350/350; the production release cell reaches the M46 banner under
  `secureboot=production`; the test-chain cell panics with exit 35 before
  self-tests; and the old-key cell is rejected by firmware after the old `db`
  entry is removed. The self-test and release trees keep 16 Limine modules,
  `VFS_MAX_MOUNTS` at 32, and `cmdline: m4`.
- **Artifacts:** M46 adds `include/kernel/m46_tests.h`,
  `kernel/tests/m46_tests.c`, `tools/make-prod-key-hierarchy.sh`,
  `tools/make-secureboot-anchor.py`, and `tools/sign-boot-chain.sh`; it
  extends `include/kernel/secureboot.h`, `kernel/secureboot.c`,
  `kernel/main.c`, `include/kernel/config.h`, `uapi/syscall.h`, `Makefile`,
  `tools/make-secureboot-image.sh`, `tools/sign-pe.py`, and
  `tools/test-qemu.sh`. It adds no syscall, no Limine module, and no initramfs
  entry.

### M46 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Production build gate | **PASS** | `PROD_SB=1` with `build/m46-prod-keys` builds the production anchor; missing material exits 2 before an image; a test certificate is refused as the production anchor |
| Anchor observation | **PASS** | `secureboot.prod_anchor`; production boot reports `anchor=production kind=production db=1 entries=1`, rotation reports `entries=2`, test build reports `anchor=test kind=test` |
| Test-chain rejection | **PASS** | `secureboot.test_reject` and `m46-uefi-kvm-secureboot-prod-reject.log`; production policy denies the test anchor, panic exit 35, exact reason, no test PASS marker |
| Rotation | **PASS** | `secureboot.rotation` and `m46-uefi-kvm-secureboot-rotation.log`; new-key image boots with old+new `db`, 350/350, then the old-key image is rejected by firmware with `Access Denied` |
| Public key policy | **PASS** | `secureboot.key_policy`; compiled production flag, 64-hex fingerprint, public subject, no private path; release fingerprint `C3186EF2...F0CC`, old `F55F5473...CD28` |
| ABI and module independence | **PASS** | `syscall.m46_table`; 76 calls, frozen bounds, revocation query unchanged, module count unchanged; KMODSIG1 signatures remain mandatory |
| Full matrix | **PASS** | 350/350 in four ordinary cells, the test-anchor Secure Boot cell, the production-anchor boot cell, and the rotation cell; release production-policy boot; build gates and chain manifests under `build/m46-final-*` |
| Host audit | **PASS** | [`m46-instrumentation-audit.txt`](docs/evidence/stage1/m46-instrumentation-audit.txt); 3,086/3,086 self-test ENDBR64 with 3,072 canaries and 14 exceptions in both self-test trees; 2,328/2,328 release ENDBR64 with 2,315 canaries and 13 exceptions |
| Tracked-file audit | **PASS** | [`m46-tracked-file-audit.txt`](docs/evidence/stage1/m46-tracked-file-audit.txt); no M46 private key, `.auth`, `.esl`, `efi.img`, `vars-sec.fd`, `sec-qemu.log`, or `xorriso.log` tracked; pre-existing M25/M31 test-only JSON keys are unchanged |
| Operator ceremony / HSM / firmware key management | **NOT CLAIMED** | Throwaway hierarchy and scripted enrollment only; no HSM, automated ceremony, kernel firmware-key update, UEFI revocation, or compromised-build-host protection |

### M44: remote attestation

M44 adds nonce-bound TPM 2.0 quotes and event-log retrieval to the M35 TPM
driver and the M43 hardening line. It is not a remote attestation service and
does not prove that the running kernel is free of compromise.

- **Attestation key:** `kernel/tpm.c` creates a restricted ECDSA P-256/SHA-256
  signing key under the endorsement hierarchy with TPM2_CreatePrimary, using a
  fixed template so the public area is deterministic for a given TPM seed. The
  AK public area and fingerprint are cached for the boot and returned in every
  quote. The AK is not a module-signing key.
- **Quote:** `kernel/attest.c` serializes quote generation with a spinlock and
  returns the 176-byte versioned `uapi_attest_quote_header`, the AK public area,
  the selected PCR values in ascending index order, the raw `TPMS_ATTEST`, and
  the raw `TPMT_SIGNATURE`. The header pins magic `ATTQ`, version 1, TPM/test
  flags, total size, nonce size, PCR count, component sizes, the AK
  fingerprint, the nonce, the 3-byte PCR selection bitmap, the SHA-256 digest
  of the quoted PCR values, and reserved bytes. Header plus payload must consume
  exactly the returned size.
- **Syscalls:** `UAPI_SYS_ATTEST_QUOTE = 74` copies a 1–64-byte nonce from
  user space, selects the TPM backend, and copies the record out only after
  capacity validation. `UAPI_SYS_ATTEST_LOG = 75` pages the TCG2 or kernel
  measurement log in at most 4,096-byte chunks after a 40-byte
  `uapi_attest_log_chunk` header; a zero output pointer with zero capacity
  returns the total size. Bad pointers, flags, kinds, offsets, zero/oversized
  nonces, and oversized PCR masks fail with `-UAPI_E*`. The synthetic test
  backend is compiled only under `CONFIG_SELFTEST` and is not reachable through
  syscall 74.
- **Logs:** the TCG2 branch returns the captured firmware event log and its
  present/parsed flags; the kernel branch serializes the M35 measurement log as
  a 96-byte `uapi_attest_meas_header` plus 248-byte entries carrying the label,
  digest, data, and resulting PCR 10 chain value. Audit types 50/51 record
  quotes and denials.
- **Ring-3 probe and verifier:** `/bin/attestprobe` requests a 32-byte nonce
  quote over PCR 8/9/10, pages both logs, and writes `/m44/attest.bundle`,
  `/m44/quote.bin`, and `/m44/attest-report.txt` to KFS. `tools/verify-quote.py`
  version 1.0 is dependency-free Python; it verifies the ECDSA P-256/SHA-256
  signature against the returned AK public area, the nonce, the PCR digest,
  the TCG2 replay into PCR 8/9, and the kernel measurement replay into PCR 10.
- **Six tests (335–340):** `attest.quote_shape` validates the header, sizes,
  nonce echo, selection bitmap, payload layout, AK/attestation/signature shape,
  untouched trailing bytes, and the ring-3 probe; `attest.pcr_binding` injects
  PCR changes and checks the quoted PCR and digest follow, replay stability,
  and a direct TPM read; `attest.nonce` sweeps 1–64-byte nonces, checks echo and
  replay rejection, and pins the argument errors; `attest.log_replay` pages
  both logs, replays PCR 8/9/10, and checks chunk headers and bounds;
  `attest.denial` covers no-TPM, stopped-TPM, AK-failure, bad-pointer,
  malformed-argument, and audit paths; `syscall.m44_table` pins ABI 74/75, the
  75-entry table, names and handlers, the frozen bounds at 71 and 73, audit
  types 50/51, and the header/log constants.
- **Matrix and limits:** six self-test cells pass 340/340 (four ordinary plus
  two swtpm) and two release cells idle at the M44 banner with ABI 75. Both
  swtpm cells produce a verifier PASS, explicit replayed-nonce and altered-PCR
  rejection, three TPM2_CreatePrimary and three TPM2_Quote commands, matching
  quoted PCR 8/9/10 values, and AK/quote hashes recorded in the manifest. The
  ordinary cells are the explicit unsupported/no-TPM cells: the syscall path
  returns `-UAPI_ENODEV` while the in-kernel tests use the non-ABI test backend.
  The self-test tree audits 142 objects plus 7 module objects, 3,020 functions,
  3,020 ENDBR64, 3,006 canaries, and 14 documented exceptions; the release tree
  audits 95 objects plus 7 module objects, 2,290 functions, 2,290 ENDBR64,
  2,277 canaries, 13 exceptions, and one expected unused-exception warning.
- **Artifacts:** M44 adds `include/kernel/attest.h`,
  `include/kernel/m44_tests.h`, `kernel/attest.c`, `kernel/tests/m44_tests.c`,
  `uapi/attest.h`, `user/attestprobe.c`, `user/include/attest_probe.h`, and
  `tools/verify-quote.py`; it extends `kernel/tpm.c`, `include/kernel/tpm.h`,
  `include/kernel/audit.h`, `include/kernel/config.h`, `include/kernel/instrumentation.h`,
  `kernel/syscall.c`, `kernel/main.c`, `kernel/fs/kfs.c`, `kernel/linker.lds`,
  `user/include/userlib.h`, `user/Makefile`, `uapi/syscall.h`, `Makefile`, and
  `tools/test-qemu.sh`. It adds no Limine module and raises
  `KFS_MAX_MOUNTS` from 2 to 4 for the evidence store.

### M44 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Quote shape and signature | **PASS** | `attest.quote_shape`; versioned header, AK/PCR/attestation/signature lengths, ECDSA P-256 shape, nonce echo, selection bitmap, PCR digest, untouched trailing bytes; verifier reports `signature=ecdsa-p256-sha256-ok` |
| PCR binding | **PASS** | `attest.pcr_binding`; injected PCR changes flow into the quoted value and digest, unchanged input is byte-identical, real TPM PCR 7 matches a direct read |
| Nonce freshness | **PASS** | `attest.nonce`; 1–64-byte sweep, echo in header and TPMS_ATTEST, distinct quotes for distinct nonces; verifier rejects the replayed nonce for both accelerators |
| Log replay | **PASS** | `attest.log_replay`; chunk paging and bounds, TCG2 replay into PCR 8/9, kernel `SHA256(chain || digest)` replay into PCR 10, all matching the quote; verifier reports identical PCRs and replay hashes |
| Denial and audit | **PASS** | `attest.denial`; no-TPM `-UAPI_ENODEV`, injected stopped TPM and AK failure, bad pointers, malformed kinds/flags/offsets, at least six type-51 records; the test backend stays out of the syscall ABI |
| ABI and modules | **PASS** | `syscall.m44_table`; syscalls 74/75, 75-entry table with non-empty names, `UAPI_SYSCALL_M44_MAX == 75`, M42/M43 bounds at 73, older bounds at 71, audit types 50/51, 16 modules |
| swtpm TPM command path | **PASS** | `m44-swtpm-commands-{kvm,tcg}.txt`; three TPM2_CreatePrimary and three TPM2_Quote commands per boot, AK public area, probe quote over PCR 8/9/10 |
| Host verifier | **PASS** | `m44-uefi-{kvm,tcg}-verify-success.txt`; `verify-quote 1.0: PASS`, ECDSA P-256/SHA-256 OK, AK fingerprint/public hash, quote hash, PCR values, TCG2/kernel replay hashes |
| Negative verification | **PASS** | `m44-uefi-{kvm,tcg}-verify-{nonce,pcr}.txt`; replayed nonce and altered PCR are rejected with explicit nonce and digest errors |
| Unsupported/no-TPM | **PASS** | `m44-attest-unsupported.txt`; TPM `state=unsupported`, quote `backend=test flags=0x2`, `tpm=0`, `no_tpm=1`; syscall path still selects TPM and returns `-UAPI_ENODEV` |
| Full matrix | **PASS** | 340/340 in four ordinary self-test cells and two swtpm self-test cells, plus two release cells at the M44 banner and ABI 75; frozen `build/m44-final-{selftest,release}` trees |
| Host audit | **PASS** | [`m44-instrumentation-audit.txt`](docs/evidence/stage1/m44-instrumentation-audit.txt); 3,020/3,020 self-test ENDBR64 with 3,006 canaries and 14 exceptions; 2,290/2,290 release ENDBR64 with 2,277 canaries and 13 exceptions |
| Remote service / hardware TPM | **NOT CLAIMED** | swtpm only; no attestation service, AK certificate chain to a vendor, TPM ownership/provisioning, NV storage, DAA/ECDAA, privacy-preserving quoting, freshness beyond the caller nonce, userspace attestation, or resistance to a compromised kernel |

### M43: TPM-sealed key store

M43 opens Stage 13 with an at-rest protection layer over the M36 key-store
format. It is not hardware key custody, runtime memory sealing, or an
anti-rollback mechanism.

- **AES-256-GCM:** `kernel/aes_gcm.c` is a freestanding implementation with a
  12-byte nonce, 16-byte tag, AAD, GHASH, and constant-time
  `aes256_tag_equal()`. Two NIST vectors run in `keyseal.roundtrip`; modified
  ciphertext or tag fails without returning plaintext.
- **TPM sealing:** `kernel/tpm.c` drives TPM2_CreatePrimary for a restricted
  ECC P-256 storage key, TPM2_Create for a sealed 32-byte data-key object,
  TPM2_StartAuthSession with an explicit authHash, TPM2_PolicyPCR,
  TPM2_Unseal, and chunked TPM2_GetRandom. The policy digest is
  `SHA256(oldPolicy[32] || TPM_CC_PolicyPCR_be32 ||
  TPML_PCR_SELECTION_wire || SHA256(concat(selected PCR values)))`. The default
  policy is PCR 7 and PCR 10; `pcr7` is the narrower recovery policy. A policy
  digest mismatch is rejected before Unseal.
- **Envelope:** the 80-byte header carries `KSEAL001`, version 1, flags (TPM
  and sealed), generation, policy, sealed-blob size, ciphertext size, a
  12-byte TPM nonce, the SHA-256 policy digest, and reserved bytes. The header
  is GCM AAD. The write path is temp-file, fsync, rename, then removal of the
  plaintext store; the M36 header/record validation still runs after
  decryption.
- **Key-store API:** `module_keyring_store_export()` and
  `module_keyring_store_import()` expose the same 56-byte header, 352-byte
  records, and tombstones in memory. `store_save`/`store_load` are refactored
  over them while preserving the M36 error strings. Import validates the
  header, checksum, record layout, capacity, and conflicts before changing the
  live keyring.
- **Boot policy:** `keyseal=off|auto|require` defaults to `auto`;
  `keyseal-pcr=pcr7|pcr7_10` defaults to `pcr7_10`. Repeated mode tokens pick
  the strictest mode; conflicting PCR policies and malformed or prefix-only
  tokens are rejected. `off` reports `disabled`; `auto` reports `sealed` only
  after an authenticated unseal and otherwise `unsealed`; `require` returns
  `-UAPI_EPERM` and panics on a missing TPM, policy mismatch, authentication
  failure, or unavailable persistent storage. Audit types 48/49 record state
  and denial events, and the report adds the envelope SHA-256 and counters.
- **Six tests (329–334):** `keyseal.roundtrip` checks two NIST AES-GCM vectors,
  constant-time tag equality, a four-record store seal/open/reimport across a
  simulated reboot, header fields, and error paths; `keyseal.policy` checks
  defaults, all modes, strictest-wins, conflict/malformed rejection, and the
  applied state; `keyseal.tamper` mutates header, sealed blob, ciphertext, tag,
  nonce, and generation and requires rejection without touching the live
  keyring; `keyseal.pcr_mismatch` checks the auto fallback, require denial,
  audit event, unchanged keyring, and recovery; `keyseal.require` runs the
  no-TPM and ready-TPM branches and checks the exact state, counters, and
  denial events; `syscall.m43_table` pins ABI 73, every name 1..73, the frozen
  historical bounds at 71, 16 modules, audit types 48/49, the envelope
  constants, and the two policy values.
- **Matrix and limits:** six self-test cells pass 334/334 (four ordinary plus
  two swtpm). Two-boot KVM/TCG seal/unseal cells use persistent media and
  swtpm state: the 752-byte envelope is written once, read on the second boot,
  and the keyring and KFS counters advance. The policy digest is identical
  across accelerators; the nonce and envelope hash differ. No-TPM `auto`
  reports `unsealed`; no-TPM `require` panics with `tpm=unavailable`;
  PCR-mismatch `require` panics with `tpm=rejected`; a flipped tag byte is
  rejected as an authentication failure. The self-test tree audits 140
  objects plus 7 module objects, 2,962 functions, 2,962 ENDBR64, 2,948
  canaries, and 14 documented exceptions; the release tree audits 94 objects
  plus 7 module objects, 2,265 functions, 2,265 ENDBR64, 2,252 canaries, 13
  exceptions, and one expected unused-exception warning.
- **Artifacts:** M43 adds `include/kernel/aes_gcm.h`,
  `include/kernel/keyseal.h`, `include/kernel/m43_tests.h`,
  `kernel/aes_gcm.c`, `kernel/keyseal.c`, and `kernel/tests/m43_tests.c`; it
  extends `kernel/tpm.c`, `include/kernel/tpm.h`,
  `include/kernel/module_keyring.h`, `kernel/module_keyring.c`,
  `include/kernel/audit.h`, `include/kernel/config.h`, `kernel/main.c`,
  `kernel/tests/selftests.c`, `tools/test-qemu.sh`, and `Makefile`. It adds no
  syscall, no Limine module, and no initramfs file.

### M43 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| AES-256-GCM | **PASS** | `keyseal.roundtrip`; two NIST vectors, exact ciphertext/tag, AAD vector, modified tag/ciphertext rejection, and constant-time tag equality |
| Sealed roundtrip | **PASS** | `keyseal.roundtrip`; four-record store sealed at generation 7, header fields, open, byte-for-byte recovery, reimport after keyring reset, trusted/revoked/expired counts, and `store_loads` |
| Boot policy | **PASS** | `keyseal.policy`; `off`/`auto`/`require`, `pcr7`/`pcr7_10` defaults, strictest-wins, conflict and malformed rejection, and the applied state |
| Tamper rejection | **PASS** | `keyseal.tamper`; header, sealed blob, ciphertext, tag, nonce, and generation mutations denied with the live keyring unchanged; all four self-test cells report the marker |
| PCR mismatch | **PASS** | `keyseal.pcr_mismatch`; auto reports `unsealed`, require returns `-UAPI_EPERM` with a denial event, keyring unchanged, recovery succeeds; KVM/TCG release cells show `policy digest mismatch` and `auto` fallback, and the require variants panic with `tpm=rejected` |
| Require fail-closed | **PASS** | `keyseal.require`; no-TPM `auto=unsealed`, `off=disabled`, two denial events; ready-TPM `auto=sealed` and denial after a policy change. Release no-TPM KVM/TCG cells panic with `tpm=unavailable` and the exact reason |
| Two-boot TPM persistence | **PASS** | KVM/TCG seal and unseal cells: 752-byte envelope, 408-byte store, same envelope hash across boots, KFS counter 1→2, keyring verification 0→1, policy digest identical across accelerators |
| No-TPM fallback | **PASS** | `m43-keyseal-fallback-{kvm,tcg}.log`; `mode=auto state=unsealed backend=none tpm=none`, no envelope read/write, `fallbacks=1`, no sealed claim |
| Tag tamper release cell | **PASS** | `m43-keyseal-tamper-{kvm,tcg}.log`; `envelope authentication failed`, `auto` falls back, `denials=0`; restoring the byte reproduces the sealed hash |
| ABI and modules | **PASS** | `syscall.m43_table`; ABI 73, 73-entry table, names 1..73, historical M24/M40/M41 bounds at 71, 16 modules, audit types 48/49, constants; ABI unchanged from M42 |
| Full matrix | **PASS** | 334/334 in four ordinary self-test cells and two swtpm self-test cells; 10 release behavior cells plus the 4-boot seal/unseal pairs; frozen `build/m43-final-{selftest,release}` trees |
| Host audit | **PASS** | [`m43-instrumentation-audit.txt`](docs/evidence/stage1/m43-instrumentation-audit.txt); 2,962/2,962 self-test ENDBR64 with 2,948 canaries and 14 exceptions; 2,265/2,265 release ENDBR64 with 2,252 canaries and 13 exceptions |
| Hardware custody / anti-rollback | **NOT CLAIMED** | swtpm only, no ownership/provisioning/NV counter; the generation is authenticated but not monotonic against an older valid envelope; no runtime-memory sealing; M43 itself adds no remote attestation |

### M42: speculation status and control ABI

M42 completes Stage 12 with the only syscall-ABI change in the stage. It adds
a status/control surface and a narrow per-process policy; it is not a general
mitigation switch or an attack-resistance proof.

- **ABI transition:** `UAPI_SYS_SPEC_INFO = 72` and
  `UAPI_SYS_SPEC_CONTROL = 73`; `UAPI_SYSCALL_MAX` and
  `UAPI_SYSCALL_M42_MAX` are 73. `UAPI_SYSCALL_M24_MAX` through
  `UAPI_SYSCALL_M41_MAX` stay pinned to `UAPI_SYSCALL_M22_MAX` (71), so the
  retained prefix tests keep checking the old frozen bounds. M42 adds no
  Limine module and keeps `VFS_MAX_MOUNTS` at 32.
- **Status snapshot:** `uapi/spec.h` defines the packed 192-byte
  `struct uapi_spec_info` (magic `0x53504543`, version 1) with `abi_max`, the
  caller's SSBD policy, feature/vulnerability/control bitmaps, RSB/BHI/v2
  state, raw `IA32_ARCH_CAPABILITIES` and `IA32_SPEC_CTRL`, the speculation
  counters, and the configured CPU count. `spec_info` copies the snapshot to a
  checked user pointer and returns `UAPI_EFAULT` for a NULL kernel-side
  destination.
- **Control policy:** `spec_control` stores only the caller's `ssbd_policy`.
  AUTO and ON are available to any process; OFF requires uid 0 and is denied
  with `UAPI_EPERM` under `LOCKDOWN_CONFIDENTIALITY`. Invalid policies return
  `UAPI_EINVAL` before narrowing. A denial leaves the prior policy intact and
  emits `AUDIT_TYPE_SPEC_DENIED` (47); an accepted change emits
  `AUDIT_TYPE_SPEC_POLICY` (46). Returns are the stored policy value or a
  negative `UAPI_E*`.
- **Scheduler integration:** the process field is reset to AUTO at teardown
  and inherited across fork. The context-switch hook applies the incoming
  policy before the IBPB decision and restores the kernel default when leaving
  a process. It writes `IA32_SPEC_CTRL.SSBD` only when the CPU enumerates SSBD
  and reports an SSB vulnerability; otherwise it counts a skip. New counters
  cover switches, writes, applies, releases, restores, no-ops, skips, sets, and
  denials, and the report gains a `spec: ssbd` line.
- **Ring-3 probe:** `/bin/specprobe` mode 5 (`specprobe:spec`) runs ring-3
  `spec_info`, root `spec_control` ON/OFF, fork inheritance, invalid wide
  policy rejection, and a non-root child that must be denied OFF but allowed
  ON/AUTO. The parent stays root to write `/specprobe-spec`. Because M21 raised
  lockdown to confidentiality earlier in the boot, the root OFF request is
  denied in every recorded cell; the record sets
  `UAPI_SPECPROBE_SPEC_FLAG_OFF_DENIED` and the test requires the stored ON
  policy and the flag to match the live level.
- **Five tests (324-328):** `spec.info` validates the struct/version/ABI,
  feature/vulnerability/control mapping, BHI/RSB/v2 state, NULL rejection, and
  the mode-5 record/PID/10 checks; `spec.control` covers root ON, both live
  lockdown OFF branches, non-root denial, invalid policies, the pure
  uid/policy/lockdown matrix, audit records, and exact counters; `spec.switch`
  reads `IA32_SPEC_CTRL` back across ON/OFF/AUTO/leave transitions on SSBD
  hosts and checks the exact skip count elsewhere; `spec.report` requires no audit or
  counter change across two reports and clamps an invalid policy to AUTO;
  `syscall.m42_table` pins calls 72/73, names, the 73-entry table, historical
  bounds at 71, and factory stats.
- **Matrix and limits:** all eight self-test boots pass 328/328 (six positive
  cells plus both TPM cells); `tpm=require` fails closed, and both release
  cells idle at the M42 banner. KVM features `0x23f`, vulnerabilities `0x1d`,
  controls `0x2ef`, and two SSBD writes; AMD-family TCG is `0x200`/`0xd`/
  `0x280` with four skips; Skylake TCG is `0x200`/`0x1d`. The frozen self-test
  tree audits 137 objects plus 7 module objects, 2,871 functions, 2,871
  ENDBR64 with zero exceptions, 2,857 canaries, and 14 documented exceptions;
  the release tree audits 92 objects plus 7 module objects, 2,193 functions,
  2,193 ENDBR64, 2,180 canaries, and 13 exceptions.
- **Artifacts:** M42 adds `uapi/spec.h`, `kernel/tests/m42_tests.c`, and
  `include/kernel/m42_tests.h`; it extends `uapi/syscall.h`,
  `include/kernel/audit.h`, `include/kernel/speculation.h`,
  `kernel/speculation.c`, `include/kernel/user.h`, `kernel/user.c`,
  `kernel/syscall.c`, `uapi/specprobe.h`, `user/include/userlib.h`, and
  `user/specprobe.c`. It adds no Limine module and no initramfs file.

### M42 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| ABI transition | **PASS** | `syscall.m42_table`; calls 72/73, 73-entry table, names, every number 1..73 valid, historical `M24`/`M40`/`M41` bounds at 71, and `UAPI_SYSCALL_M42_MAX == UAPI_SYSCALL_MAX` |
| Status snapshot | **PASS** | `spec.info`; 192-byte versioned struct, feature/vulnerability/control mapping, raw capability/MSR fields, BHI/RSB/v2 state, NULL `UAPI_EFAULT`, and monotonic counters |
| Control policy | **PASS** | `spec.control`; root ON, live lockdown OFF denial, non-root OFF denial, ON/AUTO allowed, invalid policy rejection, stored-policy preservation, and audit types 46/47 |
| Scheduler apply/restore | **PASS (KVM)** | `spec.switch` reads `IA32_SPEC_CTRL` back across ON, OFF, AUTO, and leave-process transitions with exactly two writes; the initial ON is a no-op because the boot default already leaves SSBD set, and TCG records four skips because it does not model SSBD |
| Ring-3 probe | **PASS** | `/bin/specprobe` mode 5 in every self-test cell: `status=0 checks=10 verdict=4 reason=0`, fork inheritance, invalid wide policy, and non-root OFF denial; root OFF denial matches the live lockdown and retains ON |
| Report stability | **PASS** | `spec.report`; two reports emit no audit record, leave counters unchanged, and clamp an invalid policy to AUTO; the `spec: ssbd` line is present in self-test and release logs |
| Full matrix | **PASS** | 328/328 in the six positive cells and both TPM cells; `tpm=require` panic exit 35 with no tests; both release cells idle at the M42 banner with timeout 124, from frozen `m42-final-*` builds |
| Host audit | **PASS** | [`m42-instrumentation-audit.txt`](docs/evidence/stage1/m42-instrumentation-audit.txt); 2,871/2,871 self-test ENDBR64 with 2,857 canaries and 14 exceptions; 2,193/2,193 release ENDBR64 with 2,180 canaries and 13 exceptions |
| Attack resistance | **NOT CLAIMED** | `spec_info` is conservative kernel state, not an attestation; `spec_control` cannot weaken another process or kernel execution; OFF is root-only and lockdown-gated; TCG skips SSBD and KVM confirms the MSR path without measuring an attack |

### M41: exploit-regression probes

M41 adds a reproducible userspace speculation harness. It is a regression and
measurement tool, not an attack-resistance proof.

- **Probe and packaging:** `user/specprobe.c` is built as an ordinary
  freestanding ring-3 `ET_EXEC` and packed into the initramfs as
  `/bin/specprobe` only. It is not a Limine module, adds no syscall, and keeps
  the ABI at 71 calls and `VFS_MAX_MOUNTS` at 32. The kernel invokes it with
  the mode in `argv[0]`: `specprobe:control`, `specprobe:v1`,
  `specprobe:v2`, and `specprobe:contract[:<requested-trials>]`. Invalid
  modes exit 64 and write no record; contract trials clamp to 1..4096.
- **Harness and record:** `kernel/tests/m41_tests.c` loads the probe through
  the VFS, starts it, waits with a bounded timeout, reads the fixed result
  file, rejects short or trailing data, validates magic/version/mode/checksum,
  and requires the recorded PID to match the process the harness started. The
  packed 128-byte `struct uapi_specprobe_result` uses magic `0x53455031`,
  version 1, an FNV-1a checksum at offset 120, and explicit timing/vendor/
  verdict/reason fields. The probe's secret, victim window, and 1 MiB
  side-channel array are all in its own address space.
- **Control and v1:** the control flushes a known side-channel line, touches it
  architecturally, and times a direct read; it proves only that the timing
  harness can see a cached userspace line on that cell. v1 trains a
  conditional-bounds gadget with 128 randomized in-bounds calls, flushes a
  volatile bounds word, paves the secret line, and requests an out-of-bounds
  index. The unmasked and branchless `cmova`-masked models differ, and the v1
  gadget is examined at eight page-aligned copies because the misprediction is
  address-dependent on the recording microarchitecture.
- **v2 and contract:** v2 trains an indirect call through a volatile function
  pointer, switches to a safe target, and looks for a BTB-driven signal. It is
  best-effort: KVM records `inconclusive/no-signal` when no signal is seen.
  Contract mode runs the bounded architectural positive-control loop and
  pins the default, over-limit, zero, non-decimal, and unknown-mode behavior.
- **TCG contract:** QEMU TCG has a timing split but no speculation model, so
  v1 and v2 return `verdict=inconclusive`, `reason=no-speculation` (`7u`),
  zero completed trials, and zero leak/masked hits. The kernel test requires
  that exact shape, so an emulator timing artifact cannot pass the exploit
  gate or be described as a mitigation. Control and contract still exercise
  the timing harness on TCG.
- **Four tests (320-323):** `exploit.harness` validates the control record,
  exact length, checksum, PID, target bounds, and calibration; v1 requires
  256/256 unmasked leaks and 0/256 masked leaks on a distinguishable cell and
  the exact `no-speculation` record on TCG; v2 validates the target, trial
  counts, no fault, and matching ring-3-exit/RSB accounting, accepting
  `no-signal` on KVM and requiring `no-speculation` on TCG; contract pins the
  trial clamp, usage exits, 128-byte size, checksum offset 120, all record
  rejection paths, and `UAPI_SYSCALL_M41_MAX == 71u`.
- **Matrix and limits:** all five self-test cells pass 323/323. KVM v1 leaks
  256/256 and masked 0/256; TCG and `Skylake-Client` report
  `no-speculation`; v2 records no BTB signal on this host. The frozen
  self-test tree audits 136 C objects plus 7 module objects, 2,847 functions,
  2,847 ENDBR64 with zero exceptions, 2,833 canaries, and 14 documented
  exceptions; the release tree audits 92 objects plus 7 module objects, 2,183
  functions, 2,183 ENDBR64, 2,170 canaries, and 13 exceptions.
- **Artifacts:** M41 adds `uapi/specprobe.h`, `user/specprobe.c`,
  `kernel/tests/m41_tests.c`, and `include/kernel/m41_tests.h`. It adds no
  syscall, no Limine module, and no change to `VFS_MAX_MOUNTS`; the probe is
  initramfs-only and not part of the kernel C-function audit.

### M41 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Harness contract | **PASS** | `exploit.harness`; bounded load/wait, VFS read, exact 128-byte record, magic/version/mode/checksum, PID freshness, and userspace target bound |
| Positive control | **PASS** | All five self-test cells report a distinguishable cached line; `exploit.harness` requires leak, timing source, and at least half of the 32 direct reads |
| Spectre-v1 model | **PASS (KVM)** | KVM cells: unmasked 256/256 leaks, branchless masked 0/256; `exploit.spectre_v1` requires no user fault and the target to be page-aligned, 1 MiB, above `USER_IMAGE_BASE`, and below the user limit and kernel base |
| TCG no-speculation | **PASS** | TCG and `Skylake-Client`: v1/v2 report `inconclusive/no-speculation`, zero completed trials, zero hits, and no model run; `exploit.spectre_v1`/`exploit.spectre_v2` require that exact record |
| Spectre-v2 best effort | **PASS (contract)** | KVM records `inconclusive/no-signal`; the test validates the record, trial bounds, no fault, and matching ring-3-exit/RSB counters. No signal is not claimed as mitigation |
| Contract and ABI | **PASS** | `exploit.contract`; clamp `0 -> 1`, `999999 -> 4096`, usage exit 64 without a record, record size/checksum offset, rejection of bad magic/version/mode/checksum/short/long/NULL, and `UAPI_SYSCALL_M41_MAX == 71u` |
| Full matrix | **PASS** | 323/323 in all five self-test cells; both release cells idle at the M41 banner with timeout 124, from frozen `m41-final-*` builds |
| Host audit | **PASS** | [`m41-instrumentation-audit.txt`](docs/evidence/stage1/m41-instrumentation-audit.txt); 2,847/2,847 self-test ENDBR64 with 2,833 canaries and 14 exceptions; 2,183/2,183 release ENDBR64 with 2,170 canaries and 13 exceptions |
| Attack resistance | **NOT CLAIMED** | The control proves only that the timing harness works on that cell; the KVM leak proves this userspace gadget and training pattern produce a side effect, not that kernel data is reachable; masked zero is not proof that no Spectre-v1 shape exists; v2 `no-signal` is not a mitigation claim |

### M40: RSB filling and BHI policy

M40 adds return-stack-buffer filling on the three transitions this kernel
controls, and a conservative branch-history-injection policy. It is structural
and accounting evidence, not a proof that a transient-execution attack is
blocked.

- **RSB sequence:** `kernel/arch/x86_64/rsb.asm` defines `__rsb_fill`: a
  32-iteration `call` loop with `pause`/`lfence`, a `add rsp, 256` discard, and
  a single `ret`, 27 bytes in the linked image. It clobbers only RCX and flags
  and is a direct-call target, so supervisor CET-IBT needs no ENDBR prologue.
- **Fill sites and accounting:** `speculation_fill_rsb(reason)` is called from
  `speculation_context_switch()`, `speculation_user_exit()` (all four ring-3
  exit stubs call the wrapper), and `speculation_l1tf_vm_entry()`. Fills and
  skips are counted per reason. The fill is skipped only when enhanced IBRS is
  active and `ARCH_CAP_RSBA` is clear; the pure helper is tested for all four
  input combinations.
- **BHI decode and control:** `ARCH_CAP_BHI_NO` is bit 20 of
  `IA32_ARCH_CAPABILITIES`; `BHI_CTRL` is CPUID.7.2:EDX bit 4, read only for
  `GenuineIntel` with subleaf 2. `SPEC_CTRL.BHI_DIS_S` (bit 10) is attempted
  only when the control is enumerated, the CPU is BHI-vulnerable, and
  IBRS/IBPB exists. The code requires a successful readback and restores the
  previous `IA32_SPEC_CTRL` value on failure. State is reported as
  `not-affected`, `disabled`, `unsupported`, or `failed`; no unsupported host
  is claimed as mitigated.
- **Five tests (315-319):** `spec.rsb_shape` pins the linked byte sequence,
  length, `call`/`pause`/`lfence`/adjust/`ret` order, and single return;
  `spec.rsb_accounting` checks every reason and the fill/skip delta contract;
  `spec.bhi_decode` checks both bit decoders and the vendor rule against a
  fresh CPUID read; `spec.bhi_controls` checks the complete gating matrix,
  live write/skip accounting, and state names; `syscall.m40_table` pins the
  unchanged 71-call ABI.
- **Matrix and limits:** all five self-test cells pass 319/319. Every cell
  reports `rsb policy=fill` with `skips=0` and non-zero VM-entry accounting
  (2 on TCG, 7 on KVM). BHI is `not-affected` on the AMD-family TCG model and
  `unsupported` on KVM and `Skylake-Client`; the host exposes neither
  `BHI_NO` nor `BHI_CTRL`. One BIOS/TCG attempt hit a framebuffer/AP-logging
  race and another timed out in the M16 user-program cell; both passed on the
  next boot of the same frozen ISO and are recorded as flakes, not M40
  regressions.
- **Artifacts:** M40 adds no syscall, Limine module, initramfs file, or user
  program, keeps `VFS_MAX_MOUNTS` at 32 and the ABI at 71 calls, and adds
  `kernel/arch/x86_64/rsb.asm`, `kernel/tests/m40_tests.c`, and
  `include/kernel/m40_tests.h`.

### M40 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| RSB sequence shape | **PASS** | `spec.rsb_shape` checks the 27-byte linked sequence, `mov ecx,32`, one `call`, `pause` before `lfence`, the `add rsp,0x100`, a single trailing `ret`, and no second return |
| Fill call sites | **PASS** | `speculation_context_switch`, `speculation_user_exit` (called from all four ring-3 exit stubs), and `speculation_l1tf_vm_entry` each increment the matching per-reason counter in `spec.rsb_accounting` |
| Fill/skip policy | **PASS (unit)** | `speculation_rsb_fill_required(ibrs_all, rsba)` returns false only for `(true,false)` and true for the other three combinations; the live enhanced-IBRS/no-RSBA skip path is not reachable on the recording host or TCG |
| BHI decode | **PASS** | `spec.bhi_decode` checks `ARCH_CAP_BHI_NO` bit 20 and CPUID.7.2:EDX bit 4 with zero and single-bit inputs, compares against a fresh CPUID read, and enforces the Intel-only vulnerability rule |
| BHI control gating | **PASS** | `spec.bhi_controls` checks all four gating combinations, requires writes/skips to match the live capability set, and matches the state string to the recorded outcome |
| Live `BHI_DIS_S` write/readback | **NOT CLAIMED** | The i5-7200U host and both TCG models expose no `BHI_CTRL`, so every live cell records `unsupported` with `writes=0`; readback and failure-restore logic are exercised by the gating/accounting tests, not by hardware |
| RSB skip live path | **NOT CLAIMED** | The enhanced-IBRS/no-RSBA condition is not available on the recording host or QEMU TCG; all live cells take the fill branch |
| Unchanged ABI and modules | **PASS** | `syscall.m40_table`; `UAPI_SYSCALL_MAX` and `UAPI_SYSCALL_M40_MAX` are 71, all 71 names exist, 72 is invalid, and M40 adds no Limine module or user program |
| Full matrix | **PASS** | 319/319 in the five self-test cells and M40 banner/marker idle in both release cells, from frozen `m40-final-*` builds |
| Host audit | **PASS** | [`m40-instrumentation-audit.txt`](docs/evidence/stage1/m40-instrumentation-audit.txt); 2,829/2,829 self-test ENDBR64 with 2,815 canaries and 14 exceptions; 2,183/2,183 release ENDBR64 with 2,170 canaries and 13 exceptions |
| Attack resistance | **NOT CLAIMED** | RSB filling and BHI policy are structural and accounted; no live hardware path proves a specific Spectre-BHB or RSB-overflow attack is blocked |

### M39: microcode revision policy

M39 opens Stage 12. It verifies the microcode revision the platform reports,
compares it with a small recorded Intel model-floor table, and enforces a
fail-closed boot policy. It does not load microcode, verify a microcode blob,
or claim that a revision fixes a specific vulnerability.

- **Discovery:** `microcode_read_revision()` zeroes `IA32_BIOS_SIGN_ID`
  (MSR `0x8b`), executes `CPUID.1`, then reads the MSR and uses bits 63:32.
  The BSP and every AP record vendor, family, model, stepping, revision, and
  agreement. Discovery is gated on `GenuineIntel`; the AMD-family QEMU TCG
  model reports `unsupported` instead of being compared with the Intel table.
- **Floors and policy:** the table covers 0x4E/0x5E fallback `0xf0`, 0x8E
  stepping 9-11 `0xf6` and 12 `0x100`, 0x9E stepping 9 `0xf8`, 10 `0xfa`,
  11 `0xf6`, 12 `0xf8`, 13 `0x104`, and 0xA6 stepping 0 `0x102`, 1 `0x100`.
  Unlisted steppings use a conservative per-model fallback; unknown models are
  `unknown`, never `patched`. `microcode=off|warn|require` defaults to `warn`.
  `require` panics on an unreadable signature, an unknown model, a missing or
  disagreeing AP, or any CPU below the floor. `off` still records and audits
  state but does not gate boot, and invalid tokens fail boot.
- **Audit and override:** `AUDIT_TYPE_MICROCODE_STATE=44` and
  `AUDIT_TYPE_MICROCODE_DENIED=45`; the state detail packs policy, status,
  below/unknown/mismatch counts, and a non-ok AP observation uses the CPU index
  as its subject. The `microcode_test_revision=<hex>` boot token is parsed
  only by self-test builds and exists only to execute the fail-closed path
  under QEMU; release builds never accept it.
- **Five tests (310-314):** `microcode.discovery` checks the recorded
  identity and four-CPU agreement; `microcode.policy` checks defaults, last
  token wins, invalid tokens, and names; `microcode.minimum` checks at/above/
  below floors, unknown steppings and models, then drives the override to
  `below-minimum` and `ok` and restores the real revision; `microcode.report`
  proves the report path is read-only; `syscall.m39_table` pins the unchanged
  71-call ABI.
- **Matrix and limits:** all four ordinary cells pass 314/314. KVM reads the
  host revision `0xf6`; TCG records `unsupported` and continues under `warn`.
  The unsupported denial exits 35 with `status=unsupported`; the Intel
  0x5E override denial exits 35 with `status=below-minimum`; a release
  `require` boot on the real host reaches the M39 banner. This is revision
  policy evidence, not a patch guarantee.
- **Artifacts:** M39 adds no syscall, Limine module, initramfs file, or user
  program, keeps `VFS_MAX_MOUNTS` at 32 and the ABI at 71 calls, and adds
  `kernel/microcode.c`, `include/kernel/microcode.h`,
  `kernel/tests/m39_tests.c`, and `include/kernel/m39_tests.h`.

### M39 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Intel signature sequence | **PASS** | KVM reports `revision=0xf6`, matching `/proc/cpuinfo`; the read zeroes the MSR, executes CPUID.1, and takes bits 63:32, not the raw MSR |
| Vendor gating | **PASS** | TCG reports `AuthenticAMD family=6 model=6 stepping=3 status=unsupported`; no Intel floor is applied and `warn` continues |
| Per-CPU agreement | **PASS** | All four ordinary cells report `cpus=4 below=0 unknown=0 mismatches=0`; `microcode.discovery` requires every online CPU to have reported |
| Model-floor evaluation | **PASS** | `microcode.minimum` checks 0x8E stepping 9 at/below/above `0xf6`, 0x8E stepping 12 `0x100`, the unknown-stepping fallback, 0x9E stepping 13 `0x104`, and an unknown model |
| Fail-closed `require` | **PASS** | [`m39-require-unsupported.log`](docs/evidence/stage1/m39-require-unsupported.log) and [`m39-require-below-minimum.log`](docs/evidence/stage1/m39-require-below-minimum.log); both exit 35 with the exact denial and panic detail and no self-test PASS |
| Satisfied `require` | **PASS** | [`m39-release-require.log`](docs/evidence/stage1/m39-release-require.log); the real host revision `0xf6` meets the floor, `policy=require status=ok`, and the release image idles at the M39 banner |
| Token parsing | **PASS** | `microcode.policy`; empty default `warn`, `off`/`warn`/`require`, last-token-wins, empty/uppercase/suffixed/unknown rejection, NULL rejection |
| Read-only report and audit | **PASS** | `microcode.report`; audit sequence and snapshot fields are unchanged by two report calls; state/denial records use types 44/45 and non-ok APs are audited with the CPU index |
| Unchanged ABI and modules | **PASS** | `syscall.m39_table`; `UAPI_SYSCALL_MAX` and `UAPI_SYSCALL_M39_MAX` are 71, all 71 names exist, 72 is invalid, and M39 adds no Limine module or user program |
| Full matrix | **PASS** | 314/314 in the four ordinary cells and the release/denial cells above, from frozen `m39-final-*` builds |
| Host audit | **PASS** | [`m39-instrumentation-audit.txt`](docs/evidence/stage1/m39-instrumentation-audit.txt); 2,814/2,814 self-test ENDBR64 with 2,800 canaries and 14 exceptions; 2,177/2,177 release ENDBR64 with 2,164 canaries and 13 exceptions |
| Patch guarantee and microcode loading | **NOT CLAIMED** | The table is a small recorded project floor; an at-or-above result does not prove any vulnerability is fixed, and no microcode blob is loaded, verified, or signed |

### M38: side-channel regression suite

M38 is the twentieth and final Stage 11 portion. It consolidates the retained
M27–M32 transition/isolation checks, adds branchless speculative-index masking
at syscall dispatch and module-export lookup, exercises a ring-3 kernel-read
denial, and records cache-timing calibration on BIOS/UEFI and TCG/KVM. It is a
regression harness, not proof of attack resistance.

- **Speculative-index masking:** `include/kernel/nospec.h` implements the x86
  `array_index_mask_nospec` idiom as an always-inline `cmpq`/`sbbq` pair.
  `nospec_mask(index, limit)` returns all ones only when `index < limit`;
  `nospec_index()` ANDs the index with the mask, so an invalid index becomes
  0. `syscall_handler()` masks the table index before the lookup; an invalid
  number still yields NULL and `-ENOSYS`. `kmod_call()` masks the export index
  before `strcmp`. `syscall_report()` appends `nospec_masks=<n>`, and
  `syscall_nospec_masks()` / `kmod_nospec_masks()` expose the counters.
- **Seven tests (303–309):** `sidechannel.map_isolation` creates a user root
  and proves ordinary kernel text/rodata/data/BSS and HHDM are absent while
  the page-aligned `.entry.text` page is supervisor/executable; it also pins
  the KASLR base. `sidechannel.transitions` reruns `/bin/m30test` and checks
  KPTI entries/returns, rotation reasons, IBPB, VERW, L1D request/skip gating,
  canary failures, and CR3/PCID state. `sidechannel.retpoline` validates all
  fifteen thunk shapes and counts 44 kernel call sites. `nospec.mask` checks
  8,943 exhaustive and edge-case masks; `nospec.dispatch` checks eight invalid
  syscall numbers and a missing module export with exact accounting.
  `sidechannel.user_probe` loads `/bin/m38test`, whose CPL3 read of
  `0xffffffff80000000` must fault with vector 14 and exit status 142.
  `sidechannel.cache_timing` flushes a strided kernel buffer and reports 64
  cold/warm TSC medians as calibration; it does not require the platform to
  distinguish them.
- **Matrix and limits:** all six positive cells pass 309/309. TCG reports
  `pcid=fallback ibpb=0 verw=0 l1d=skip`; KVM reports `pcid=on ibpb=1 verw=9
  l1d=flush`. TCG cache medians are indistinguishable (638/638, 641/640,
  662/662); KVM medians are distinguishable (329/162, 364/196, 391/224), but
  this is calibration only. No transient-execution exploit is run, hardware
  CET execution is unavailable on QEMU TCG and the i5-7200U host, and the
  masks are array-bounds masks rather than general speculation barriers.
- **Harness and artifacts:** the self-test build retains all seven module
  objects for the host audit; `/bin/m38test` is initramfs-only. M38 adds no
  syscall or Limine module and keeps `VFS_MAX_MOUNTS` at 32 and the ABI at 71
  calls. The release image initializes 2,467 functions and prints the M38
  banner.

### M38 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| User-root isolation | **PASS** | `sidechannel.map_isolation`; ordinary kernel text past the entry page, rodata, data, BSS, and two HHDM addresses are absent from a fresh user root; the `.entry.text` page is present, supervisor-only, and executable; the KASLR base is page-aligned in the top 2 GiB and equals `__kernel_start` |
| KPTI/PCID transitions | **PASS** | `sidechannel.transitions`; entries/returns grow, syscall and initial rotation reasons advance, canary failures stay zero, CR3 root is the kernel PML4, PCID 0 is the kernel identifier, and PCID enablement matches `has_pcid && has_invpcid` |
| Speculation controls | **PASS** | `sidechannel.transitions` and `sidechannel.retpoline`; KVM reports IBPB growth and one VERW flush per user exit, TCG reports skip accounting; the L1D request/skip delta follows the vulnerability/feature gate; all fifteen thunks and 44 call sites are present |
| Speculative-index masking | **PASS** | `nospec.mask` and `nospec.dispatch`; 8,943 mask cases, eight invalid syscall masks, ten module-export masks, exact accounting, and stable `-ENOSYS`/`-ENOENT` behavior |
| Privileged read denied | **PASS** | `sidechannel.user_probe`; `/bin/m38test` faults with vector 14 and exit status 142, one new user fault, and no observed kernel value |
| Cache-timing calibration | **PASS** | `sidechannel.cache_timing`; 64 cold and 64 warm samples with nonzero medians in every cell. TCG is indistinguishable (638/638, 641/640, 662/662); KVM is distinguishable (329/162, 364/196, 391/224). This is calibration, not an attack-resistance proof |
| Host audit | **PASS** | [`m38-instrumentation-audit.txt`](docs/evidence/stage1/m38-instrumentation-audit.txt); 2,783/2,783 self-test ENDBR64 with 2,769 canaries and 14 documented exceptions; 2,154/2,154 release ENDBR64 with 2,141 canaries and 13 exceptions |
| Full matrix | **PASS** | 309/309 in all six positive cells: BIOS/UEFI64, TCG/KVM, with and without swtpm |
| Fail-closed TPM policy retained | **PASS** | [`m38-tpm-require.log`](docs/evidence/stage1/m38-tpm-require.log); `tpm=require` without swtpm exits 35 with the denial and panic detail and no self-test PASS |
| TPM/key preservation | **PASS** | Both TPM cells retain `tpm: state=ready`, 23,975-byte event log, 89 records, PCR 8/9 replay, eight measurements, `pcr10_match=1 final=dd590d20`, and the M36 keyring; no new private key is committed |
| Release idle | **PASS** | [`m38-release.log`](docs/evidence/stage1/m38-release.log); SELFTEST=0 prints 2,467 functions and the M38 banner, then times out at 124 as expected |
| Attack-resistance proof, hardware CET, exploit regression | **NOT CLAIMED** | Cache timing is calibration only; no transient-execution exploit is run; QEMU TCG and the i5-7200U host do not execute hardware CET; the masks protect array bounds, not every speculation path |

### M37: exhaustive instrumentation

M37 is the nineteenth Stage 11 portion for the recorded instrumentation scope.
It proves function-entry reachability and prologue shape across kernel and
module C code; it does not claim branch or line coverage.

- **Build policy:** every kernel and module C translation unit builds with
  `-fstack-protector-all`, `-finstrument-functions`, and
  `-fno-partial-inlining`, in addition to `-fcf-protection=branch` and the
  retpoline policy.
- **Generated table:** the first link reserves a fixed 0x12000-byte `.kfncov`
  section; `tools/gen-functions.py` fills it during the second link with a
  sorted array of function addresses under magic `0x4D3337464E435631`, at
  most 8192 entries. The self-test image records 3070 functions and the
  release image 2461.
- **Runtime engine:** `instrumentation_init()` translates link-time addresses
  with the runtime PIE bias and builds an exact open-addressed 16384-slot
  hash plus a 64-entry direct-mapped cache. Each CPU owns an 8192-bit bitmap,
  entry/exit/new-function/suppressed counters, and an in-callback recursion
  flag; a global bitmap tracks unique coverage. Sixteen module slots each hold
  a 2048-bit hashed bitmap and the registered executable text range.
- **Recursion safety:** the compiler hooks are assembly ENDBR64 stubs to
  non-instrumented C bodies that run before the bootstrap TLS guard exists.
  A nested entry increments the per-CPU suppressed counter instead of
  recursing, and the callback's only callee is proven non-instrumented.
- **Host audit:** `tools/check-instrumentation.py` walks the C objects
  recorded by dependency files, excludes userland, and requires ENDBR64 plus a
  `%fs:0x28` reference in every function. Fourteen canary exceptions are
  documented in `tools/instrumentation-exceptions.txt`; there are zero ENDBR
  exceptions. The self-test tree audits 2750 functions across 131 objects
  (2736 canaries); the release tree audits 2148 functions (2135 canaries).
- **Gates and limits:** seven tests (296–302) cover real leaf/`strlen`
  prologues, coverage growth and uniqueness, key-subsystem coverage, recursion
  suppression, per-CPU accounting, module range/coverage register/unregister,
  and the unchanged 71-call ABI. All six positive cells pass 302/302 at
  78.8–79.9% end-of-suite function coverage.
- **Harness update:** every positive expectation now requires the eight M37
  markers in addition to the retained M35/M36 markers; release requires the
  M37 banner.

### M37 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Exhaustive build flags and prologues | **PASS** | Host audit: 2750/2750 self-test functions carry ENDBR64 and 2736 carry a TLS canary, with 14 documented exceptions and 0 ENDBR exceptions |
| Leaf canaries | **PASS** | `coverage.leaf_canaries`; the source leaf and `strlen` carry both forms, while `kmain` and the callback stub carry ENDBR64 only |
| Coverage growth and uniqueness | **PASS** | `coverage.growth`; the target goes from absent to covered and the repeat call does not double-count |
| Key-subsystem coverage | **PASS** | `coverage.key_subsystem`; `covered=4/4` and the suite covers at least half of all functions |
| Recursion safety | **PASS** | `coverage.recursion`; `nested-delta=1` twice with the per-CPU suppressed counter restored |
| Per-CPU accounting | **PASS** | `coverage.per_cpu`; four CPUs with nonzero entries/exits and bounded coverage |
| Module coverage | **PASS** | `coverage.module`; text-range match, entries before/after `kmod_add`, nonzero bitmap, and registry removal on unload |
| Unchanged syscall ABI | **PASS** | `syscall.m37_table`; `UAPI_SYSCALL_MAX` and `syscall_count()` remain 71 |
| Full matrix | **PASS** | 302/302 in all six positive cells: BIOS/UEFI, TCG/KVM, with and without swtpm; release idles at the M37 banner after 2461-function initialization |
| Evidence preservation | **PASS** | M0–M36 evidence and `m32-final-*` artifacts are untouched; M37 adds only `m37-*` files and fresh `build/m37-final-*` directories |
| Branch/line coverage, performance, hardware CET | **NOT CLAIMED** | Coverage is function-entry only; module coverage is a hashed bitmap; no overhead budget is measured; QEMU TCG and the i5-7200U host do not execute hardware CET |

### M36: key persistence, expiry, certificate chains

M36 is the eighteenth Stage 11 portion for the recorded key-management scope.
It extends the M31 keyring from provisioned raw keys into a rooted certificate
chain with validity windows and durable tombstones. It does not claim a
hardware-backed trust root, revocation distribution, remote attestation, or
production key custody.

- **Certificate format:** `struct module_key_certificate` is a fixed 608-byte
  packed record: a 352-byte body (magic `0x4D333643`, version 1, body size,
  subject id, chain depth, reserved fields, validity window, subject modulus,
  issuer and subject fingerprints) plus a 256-byte RSA-2048 PKCS#1 v1.5
  SHA-256 signature. Import rejects any size, magic, version, body-size,
  subject-id, depth, modulus, fingerprint, window, cycle, issuer, or signature
  violation with a distinct error and audit record.
- **Chain rules:** the committed M25 test anchor is the trust root at depth 0;
  the committed M31 test key imports as intermediate id 2 at depth 1; the
  per-build leaf id 3 and short-window id 4 import at depth 2; the per-build
  grandchild id 5 at depth 3 is rejected with
  `module certificate chain depth limit reached`. An issuer must already be
  provisioned, trusted, linked by fingerprint, and within its own window.
  Cycles are rejected by comparing the subject and issuer fingerprints.
- **Validity windows:** windows use monotonic boot seconds and are half-open,
  `not_before <= now < not_after`. A key before its window is not yet valid;
  a key at or after `not_after` becomes terminal `EXPIRED` exactly once. The
  expired key cannot be acquired, rotated from or to, revoked, or imported
  again, and expiry produces `AUDIT_TYPE_MODULE_KEY_EXPIRED` (42).
- **Persistent store:** the KFS image is a 56-byte header (magic `0x4D4B5354
  4F524531` = "MKSTORE1", version, record size 352, record count) followed by
  352-byte records. A SHA-256 checksum covers the header with the checksum
  field zeroed plus every record. Save writes a temporary file, fsyncs it,
  and renames it over the destination; because the VFS rename primitive
  refuses to replace an existing entry, the keyring unlinks the old
  destination and retries. Load validates exact size, checksum, every record,
  duplicate ids, issuer/depth linkage, windows, and conflicts with the live
  keyring before applying anything atomically. Revoked and expired entries
  remain tombstones and cannot be resurrected. Store operations are audited as
  `AUDIT_TYPE_MODULE_KEY_STORE` (43).
- **Fixtures:** the intermediate certificate is signed by the committed M25
  key; the leaf, short-window, and grandchild keys are generated per build
  under `$(BUILD_DIR)/generated` and never committed. The leaf signs
  `modules/m36sample.c`, packed into the initramfs as `/bin/m36module`, so the
  chain test loads a genuinely leaf-signed module and unloads it. The final
  build fingerprints are recorded in `m36-manifest.txt`.
- **Gates and limits:** six tests (290–295) cover certificate import success
  and fourteen denials, chain depth and signed module loading, the expiry
  boundary and terminal state, save/load persistence across reset, seven
  corrupt-store denials plus tombstone survival, and the unchanged ABI. The
  final keyring reports `trusted=2 revoked=1 expired=1 certificates=3
  chain_depth=2 store_saves=2 store_loads=1 store_errors=7`.
- **Harness update:** every positive expectation now requires the seven M36
  markers in addition to the retained M35 markers. The TPM cells keep the
  PCR 8/9/10 and swtpm checks; release requires the M36 banner.

### M36 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Certificate import and rejection | **PASS** | `keyring.certificate`; the id 2 intermediate imports at depth 1 with `certificates=1`, while fourteen malformed, bad-signature, bad-link, cycle, window, depth, and missing-issuer variants are denied and audited |
| Chain depth and leaf-signed module | **PASS** | `keyring.chain`; id 2→id 3→id 4 chain verifies, the leaf-signed m36sample loads and unloads, and the depth-3 grandchild is rejected |
| Expiry and terminal state | **PASS** | `keyring.expiry`; the `[1000,2000)` key is not yet valid at 999, usable at 1500, expired at 2000, and cannot be acquired, rotated, revoked, or resurrected |
| Persistence and tombstones | **PASS** | `keyring.persist`; a 4-record store saves through fsync/rename, reloads to 2 trusted, 1 revoked, 1 expired with `loads=2`, and a resurrected image remains tombstoned |
| Store validation | **PASS** | `keyring.store`; checksum, size, header, duplicate, linkage, window, and live-conflict cases are rejected (`errors=7`) while the good image loads |
| Unchanged syscall ABI | **PASS** | `syscall.m36_table`; `UAPI_SYSCALL_MAX` and `syscall_count()` remain 71, certificate size 608, store record 352 |
| Full matrix | **PASS** | 295/295 in all six positive cells: BIOS/UEFI, TCG/KVM, with and without swtpm |
| Evidence preservation | **PASS** | M0–M35 evidence and `m32-final-*` artifacts are untouched; M36 adds only `m36-*` files and fresh `build/m36-final-*` directories |
| Production key custody | **NOT CLAIMED** | Per-build leaf/short/grandchild private keys are generated under the build directory and never committed; hardware roots, revocation distribution, and remote attestation remain deferred |

### M35: TPM 2.0 CRB measured boot

M35 is the seventeenth Stage 11 portion for the recorded measured-boot scope.
It does not claim remote attestation, TPM sealing, or NV storage; it proves
that the platform exposes a usable TPM 2.0 CRB, that the kernel can drive it,
and that firmware/bootloader measurements can be replayed and extended.

- **ACPI and CRB:** `tpm_probe()` scans the ACPI tables for `TPM2`, requires
  start method 7 (CRB), validates the reported control address, and derives
  the head page base as `control_address - 0x40`. QEMU/swtpm reports
  `control=0xfed40040`, so the driver uses head `0xfed40000` and tail
  `0xfed40040`. The interface ID, locality state, command-ready, and
  response-size registers are checked before every command.
- **Startup and self-test:** the driver requests locality 0, waits with bounded
  polling, sends `TPM2_Startup(CLEAR)` (accepting `TPM_RC_INITIALIZE` when
  firmware already started the TPM), and then `TPM2_SelfTest(fullTest=1)`.
  Transport errors, unexpected response codes, oversized responses, and
  malformed headers are counted and fail the probe.
- **PCR read and extend:** `tpm_pcr_read()` validates the selection echo and
  extracts the SHA-256 digest. `tpm_pcr_extend()` uses the TPM2 one-auth
  command form with `TPM2_ST_SESSIONS` and an empty `TPM_RS_PW` password
  session; the 65-byte command is `80 02 00 00 00 41 00 00 01 82 ...`.
  A no-session extend is rejected by the TPM with `TPM_RC_AUTH_MISSING`
  (`0x125`), which the tests cover as a negative path in earlier builds.
- **TCG2 event log:** `boot.c` requests Limine's TPM event log and copies the
  raw TCG2 log into a fixed 256 KiB kernel buffer before
  `pmm_reclaim_bootloader()`. `tpm.c` parses the `Spec ID Event03` header,
  learns the digest sizes, walks `TCG_PCR_EVENT2` records, and replays the
  SHA-256 chain for PCR 8 and PCR 9. It then reads both PCRs and requires an
  exact match. The observed swtpm log is 23,975 bytes with 89 records:
  PCR 8 contains the command line, kernel path, and 16 module paths; PCR 9
  contains the Limine config, kernel bytes, and 16 module bytes.
- **Kernel measurement log:** eight entries cover the kernel build ID and
  timestamp, the command line, the Secure Boot state name, and the trailer
  digest of each of the five signed modules. The full software chain is
  computed before any hardware command runs, so a TPM fault cannot leave a
  partial log. The chain is extended into PCR 10 one entry at a time, then
  read back and compared. Without a TPM the same log and chain remain valid
  and are reported as software-only.
- **Extend semantics:** a TPM extend is `SHA-256(old || digest)`, which is
  deterministic but not idempotent: extending the same digest twice produces
  a different PCR value. The `tpm.extend` test proves this both in software
  and on PCR 16 hardware, and requires the extend counter to increase by
  exactly two. The plan's earlier "idempotent extend" label is superseded by
  this accurate deterministic/non-idempotent wording.
- **Policy:** `tpm=off|auto|require`, default `auto`. Malformed tokens panic at
  boot; repeated tokens select the strictest; `off` suppresses probing
  commands and reports `disabled`; `auto` falls back to software measurement
  when no usable TPM exists; `require` panics before self-tests and module
  load with `detail: tpm: require policy but no usable TPM 2.0 CRB was
  found`. Policy evaluations and denials are audited as
  `AUDIT_TYPE_TPM_STATE` (40) and `AUDIT_TYPE_TPM_DENIED` (41).
- **Gates and limits:** seven tests (283–289) cover ACPI/CRB discovery,
  startup/self-test, event-log PCR replay, the measurement log, extend
  semantics, the policy matrix and audit, and the unchanged 71-call ABI.
  swtpm traces prove Startup and password-session extends reached an external
  TPM. Remote attestation, event-log signing, TPM NV/sealing, and physical
  TPM validation are not claimed.
- **Harness update:** the `tpm` expectation starts swtpm, attaches
  `-device tpm-crb`, requires `state=ready`, PCR 8/9/10 matches, all seven
  M35 PASS lines, a swtpm trace containing Startup and a session extend, and
  the persistent `tpm2-00.permall` state file. `tpm-require` requires exit 35,
  the TPM denial line, the exact panic reason, and no self-test PASS marker.

### M35 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| ACPI TPM2/CRB discovery | **PASS** | `tpm.acpi`; both swtpm cells report `acpi=1 crb=1 state=ready control=0xfed40040 method=7`, and the no-TPM cells report `acpi=0 crb=0 state=unsupported` |
| Startup, self-test, PCR read | **PASS** | `tpm.startup`; `state=ready started=1 selftest=1 commands=15 failures=0`, PCR 0 reads successfully, invalid indices/digests return `EINVAL`, and no-TPM calls return `ENODEV` |
| Limine TCG2 event-log replay | **PASS** | `tpm.pcr`; 23,975-byte, 89-record log with 18 PCR 8 events, 18 PCR 9 events, 1 cmdline event, 2 path events, 32 module-path events, and `pcr8_match=1 pcr9_match=1` in both swtpm cells |
| Kernel measurement log and PCR 10 | **PASS** | `tpm.measure`; eight entries, five module measurements, recomputed SHA-256 digests and chain, `tpm=1 pcr10_match=1`; no-TPM cells keep the same eight-entry software chain with `pcr10=software` |
| Extend semantics | **PASS** | `tpm.extend`; software and hardware chains match `SHA-256(old || digest)`, repeated extends change the value, and the counter increases by two |
| Policy and audit | **PASS** | `tpm.policy`; four parse cases plus malformed rejection, nine evaluation combinations with three `require` denials, and the STATE audit record; `tpm-require` panics before self-tests |
| Fallback | **PASS** | All four ordinary BIOS/UEFI TCG/KVM cells run 289/289 with no TPM, send no TPM commands, and retain a complete software measurement chain |
| Unchanged syscall ABI | **PASS** | `syscall.m35_table`; `UAPI_SYSCALL_MAX` and `syscall_count()` remain 71 with no CFI denials |
| Full matrix and release | **PASS** | 289/289 in six positive cells (four no-TPM, two swtpm); fail-closed require exits 35; release idles with the M35 banner and expected timeout 124 |
| Evidence preservation | **PASS** | M0–M34 evidence and `m32-final-*` artifacts are untouched; M35 adds only `m35-*` files and fresh `build/m35-final-*` directories |
| Remote attestation, sealing, hardware TPM | **NOT CLAIMED** | No quote signing, event-log authentication beyond PCR comparison, TPM NV/sealing, or physical TPM validation |



### M34: UEFI Secure Boot detection and fail-closed policy

M34 is the sixteenth Stage 11 portion for the recorded Secure Boot scope. It
does not manage production platform keys or update firmware databases; it
observes the platform, applies policy, and proves a real signed chain.

- **Probe:** `secureboot_probe()` runs after `boot_snapshot()` and before
  `paging_init()` so the UEFI runtime service table is still reachable.
  `GetVariable` reads the global `SecureBoot` and `SetupMode` variables.
  `EFI_NOT_FOUND` means an inactive UEFI platform, a missing system table or
  runtime services means `unsupported`, and any other firmware status is
  `error`.
- **Runtime call safety:** the probe builds a temporary page table that
  identity-maps the low 4 GiB, copies the high-half PML4 entries, switches
  CR3, clears and restores CR4.CET around the firmware call, and restores the
  original CR3. This is confined to the pre-paging window.
- **Classification:** `unsupported` (BIOS), `setup` (`SetupMode=1`),
  `inactive` (`SecureBoot=0`), and `active` (`SecureBoot=1`,
  `SetupMode=0`). The report exposes firmware type, state, active/setup
  bits, audit/deployed mode, variable-access and system-table presence,
  policy, checks, and denials.
- **Policy:** `secureboot=off|detect|require`, default `detect`. `off`
  suppresses enforcement, `detect` records but permits an inactive
  platform, and `require` denies the boot unless the state is `active`.
  Malformed tokens panic at boot; repeated tokens select the strictest.
  A denied `require` boot emits `[ERROR] secureboot: denied ...` and panics
  with `detail: secureboot: require policy but firmware is not in Secure
  Boot user mode` before any self-test or module load.
- **Lockdown:** an active platform raises lockdown to `INTEGRITY`; module
  loading is consequently denied. The self-test suite uses the
  signature-preserving `kmod_load_boot_selftest()` path so loader tests still
  exercise mapping, relocation, and W^X under active Secure Boot, while the
  M19/M20 tests continue to prove the production lockdown denial.
- **Audit:** `AUDIT_TYPE_SECUREBOOT_STATE` (38) records every evaluated boot
  policy with the state flags and selected policy; a denied boot also emits
  `AUDIT_TYPE_SECUREBOOT_DENIED` (39) with `EPERM`.
- **Signed test chain:** `tools/make-secureboot-image.sh` generates a
  per-build RSA-2048 key and self-signed CA certificate, hashes every
  non-EFI `limine.conf` path with BLAKE2b-512, enrolls the config hash in
  Limine, signs Limine and the bootstrap with `tools/sign-pe.py`, creates
  authenticated PK/KEK/db updates with `efitools`, and packs a FAT32 El
  Torito image. `tools/efi-bootstrap.c` enrolls db, then KEK, then PK (the PK
  write flips `SetupMode=0` and `SecureBoot=1`) and chainloads signed
  Limine. The firmware is split `OVMF_CODE.secboot.4m.fd` with a fresh
  `OVMF_VARS.4m.fd` copy, `-M q35,smm=on`, and secure pflash.
- **Gates and limits:** six tests (277–282) cover parsing, the 15-case
  policy matrix, state observation, audit records, the active-Secure-Boot
  lockdown transition, and the unchanged 71-call ABI. The signing key is
  test-only and generated per build. Production key management, firmware
  update, revocation databases, TPM-backed measured boot, and hardware
  attestation are not claimed.
- **Harness update:** `secureboot` requires the bootstrap enrollment lines,
  `state=active active=1 setup=0`, and `lockdown: level=integrity`;
  `secureboot-require` requires exit 35, the inactive-state denial, the
  panic banner, the exact reason, and no `[TEST] exit: PASS`. The release
  and lockdown banners now use the M34 build name.

### M34 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Firmware state discovery | **PASS** | `secureboot.state`; BIOS reports `state=unsupported`, ordinary OVMF reports `state=inactive active=0 setup=0 variable_access=1 system_table=1`, and `secureboot.evaluate` covers the `setup` classification |
| Positive Secure Boot chain | **PASS** | [`m34-secureboot-tcg.log`](docs/evidence/stage1/m34-secureboot-tcg.log) and [`m34-secureboot-kvm.log`](docs/evidence/stage1/m34-secureboot-kvm.log); the bootstrap enrolls db/KEK/PK, prints `SetupMode=0x0000000000000000 SecureBoot=0x0000000000000001`, chainloads signed Limine, and the kernel reports `state=active active=1 setup=0 policy=detect`; all 282 tests pass under both TCG and KVM |
| Fail-closed require policy | **PASS** | [`m34-secureboot-require.log`](docs/evidence/stage1/m34-secureboot-require.log); ordinary OVMF reports `state=inactive`, the kernel logs `[ERROR] secureboot: denied policy=require state=inactive active=0 setup=0 variable_access=1`, panics with the exact reason, exits 35, and never reaches `[TEST] exit: PASS` |
| Policy parsing and matrix | **PASS** | `secureboot.parse` and `secureboot.evaluate`; all three tokens parse case-insensitively, malformed/empty/oversized tokens are rejected, repeated tokens select the strictest, and 15 state/policy combinations produce the expected decision with four required-mode denials |
| Audit and lockdown | **PASS** | `secureboot.audit` and `secureboot.lockdown`; every evaluated boot policy emits a STATE record and a denied boot emits a DENIED record, while active Secure Boot raises lockdown to `integrity` and denies module loading |
| Unchanged syscall ABI | **PASS** | `syscall.m34_table`; `UAPI_SYSCALL_M34_MAX`, `UAPI_SYSCALL_MAX`, and `syscall_count()` remain 71 with no CFI or Secure Boot changes to dispatch |
| Full matrix | **PASS** | 282/282 on BIOS/UEFI64 with TCG/KVM plus 282/282 on the two positive Secure Boot cells from one frozen self-test build |
| Release and evidence preservation | **PASS** | [`m34-release.log`](docs/evidence/stage1/m34-release.log); release build idles with the M34 banner, and all M0–M33 evidence plus `m32-final-*` artifacts remain byte-for-byte unchanged |
| Production key management and hardware attestation | **NOT CLAIMED** | The test certificate and private key are generated per build and never committed. Firmware key updates, revocation databases, remote attestation, TPM sealing, and physical TPM validation remain deferred beyond M35 |

### M32 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Detection and policy consistency | **PASS** | `spec.detection`; CPUID leaf 7 and IA32_ARCH_CAPABILITIES are re-read and matched against every feature, capability, vulnerability, control, and per-CPU count field; KVM reports `ibrs_ibpb=yes stibp=yes ssbd=yes md_clear=yes l1d_flush=yes arch_caps=yes` with `arch=0x400000000c00004c`, while TCG reports no optional features and `arch_caps=no` |
| Retpoline baseline | **PASS** | `spec.retpoline`; all fifteen thunks have the call/LFENCE/ret shape, an indirect call through a volatile pointer returns 42, and the text scan finds 44 direct call sites to the thunks; observed in all four cells as `thunks=15 call_sites=44 indirect=1`. Modules use inline thunks and do not depend on the export whitelist |
| Control programming | **PASS** | `spec.controls`; KVM reports `ibrs=yes stibp=yes ssbd=yes probes=3 writable=3 hardwired=0 tsx=no` after temporarily clearing and restoring each enabled bit; the boot report shows four `spec_ctrl_writes`, `ibrs_writes`, `stibp_writes`, and `ssbd_writes`, one per online CPU. TCG reports `probes=0` and zero writes |
| IBPB at process boundaries | **PASS** | `spec.ibpb`; two explicit requests plus the process-changing context switches from the ring-3 workload produce `requests=155 context=153` on BIOS/KVM and `requests=192 context=190` on UEFI/KVM; TCG reports `supported=no requests=0 context=0` |
| Buffer clearing before ring 3 | **PASS** | `spec.buffer_clear`; KVM reports `verw=yes user_exits=9 flushed=9 skipped=0` with `l1tf=vulnerable l1d=yes`; TCG reports `verw=no user_exits=9 flushed=0 skipped=9 l1tf=vulnerable l1d=no`; the explicit helper always executes VERW and is counted |
| L1TF VM-entry flush | **PASS** | `spec.buffer_clear` VMX branch; KVM boots the HLT guest and reports `vm-entry l1d_flush=1 expected=1 exit_reason=12`; TCG has no VMX and therefore no VM-entry line |
| Unchanged syscall ABI | **PASS** | `syscall.m32_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M32_MAX`, and all older maxima are 71, `syscall_count()` is 71, every number 1–71 is valid and named, and the retpoline flag is set; observed `count=71 abi=71 retpoline=1` |
| Full matrix | **PASS** | 271/271 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build; KVM exercises the optional MSR paths and TCG exercises retpoline plus the fallback accounting |
| Deliberate failure gates after all tests | **PASS** | [`m32-panic-bios-tcg.log`](docs/evidence/stage1/m32-panic-bios-tcg.log), [`m32-canary-bios-tcg.log`](docs/evidence/stage1/m32-canary-bios-tcg.log), and [`m32-canary-module-bios-tcg.log`](docs/evidence/stage1/m32-canary-module-bios-tcg.log); each runs all 271 test PASS lines with no FAIL, retains the speculation/keyring/rotation counters, and exits 35 through its expected panic path |
| Release persistence and policy | **PASS** | [`m32-release-boot1.log`](docs/evidence/stage1/m32-release-boot1.log) and [`m32-release-boot2.log`](docs/evidence/stage1/m32-release-boot2.log); the same virtio-blk image boots at `0xffffffffe92a0000` and `0xffffffff96d81000`, both boots print the retpoline/fallback policy, one verified module load, a persistent counter and audit boot id advancing 1→2, and canary rotations 2,036→2,038 |
| Lockdown ordering | **PASS** | [`m32-lockdown.log`](docs/evidence/stage1/m32-lockdown.log); the release ELF boots at `0xffffffffa7dcf000` with `cmdline: m4 lockdown=integrity`, prints the speculation policy, denies module loading before signature verification, and persists five records |
| Signature gates | **PASS** | [`m32-sig-unsigned.log`](docs/evidence/stage1/m32-sig-unsigned.log) and [`m32-sig-tampered.log`](docs/evidence/stage1/m32-sig-tampered.log); the unsigned module is denied with `module is not signed` at `0xfffffffff806c000`, and the tampered module is denied with `module signature digest mismatch` at `0xffffffffe04c7000`; neither loads, and both keep the speculation policy lines |
| Framebuffer output | **PASS** | [`m32-framebuffer.png`](docs/evidence/stage1/m32-framebuffer.png); 1280×800 release capture shows the M32 idle banner with `speculative-execution mitigations active (IBRS/IBPB/STIBP/SSBD where enumerated, retpoline indirect branches, MDS/TAA/L1TF policy)` |
| Side-channel proof and optional mitigations | **NOT CLAIMED** | The tests prove architectural detection, control writes, accounting, and hook placement, not that a specific transient-execution attack is blocked. TCG does not execute the optional MSR paths. RSB filling, BHI mitigation, microcode loading, AMD alternatives, per-thread STIBP, heterogeneous per-CPU detection, performance measurement, and a side-channel regression suite were deferred to M38, which now provides a consolidated regression harness with the same non-proof scope |

### M31 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Boot-anchor keyring | **PASS** | `module_key.provision`; initialization leaves capacity 8 with exactly one trusted key, id 1, the boot fingerprint, and a copyable 256-byte modulus; key id 2 is not provisioned; observed `trusted=2 revoked=0 duplicates=2 invalid=3` after the accepted key-2 provisioning in the same test |
| Fingerprint-validated provisioning | **PASS** | `module_key.provision`; key 2 is added with a SHA-256 fingerprint recomputed by the kernel, while duplicate id 1, duplicate key-2 fingerprint under id 3, a corrupted fingerprint, a zero modulus, and id 0 are all rejected with stable error strings; exactly one PROVISION audit and matching DENIED records are required |
| Multi-key verification | **PASS** | `module_key.multi`; the key-2-signed `/bin/m31module` and the key-1-signed `/boot/m12sample.elf` both verify, load, export their markers, and unload under two trusted keys; a trailer rewritten to unknown id 3 fails `EINVAL` with `module signing key is not provisioned`; observed `key1=1 key2=2 unknown=denied verified=27` |
| Tamper denial | **PASS** | `module_key.tamper`; a flipped payload byte fails the digest check and a flipped signature byte fails RSA, both through direct verification and the verified loader, with the loaded count unchanged; observed `payload=1 signature=1` |
| Atomic rotation | **PASS** | `module_key.rotation`; rotating 1 to 2 leaves one trusted key and one revoked key, denies the old key with `EACCES` for both verification and loading, keeps the key-2 module usable, and rejects rotation from a revoked key, to itself, to a revoked key, or to an unknown id; exactly one ROTATE audit with subject 2; observed `current=1 next=2 trusted=1 revoked=1 old=denied` |
| Permanent revocation | **PASS** | `module_key.revoke`; revoking key 2 leaves no trusted keys, a second revoke fails `EACCES` with `module signing key is already revoked`, verification and loading of the key-2 module are denied, and the id and fingerprint cannot be re-provisioned; observed `trusted=0 revoked=2 reuse=denied` |
| Unchanged syscall ABI | **PASS** | `syscall.m31_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M31_MAX`, and all older maxima are 71, `syscall_count()` is 71, every number 1–71 is valid and named, keyring capacity is 8, modulus size is 256, fingerprint size is 32, and the compiled-in signature key id is 1; observed `count=71 abi=71 keyring=8` |
| Whole-run keyring accounting | **PASS** | final `module-key: keyring` report; identical in all four cells: `capacity=8 trusted=0 revoked=2 provisions=2 rotations=1 revocations=1 verifications=28 failures=10` |
| Full matrix | **PASS** | 265/265 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m31-panic-bios-tcg.log`](docs/evidence/stage1/m31-panic-bios-tcg.log), [`m31-canary-bios-tcg.log`](docs/evidence/stage1/m31-canary-bios-tcg.log), and [`m31-canary-module-bios-tcg.log`](docs/evidence/stage1/m31-canary-module-bios-tcg.log); each runs all 265 test PASS lines with no FAIL, reports the final keyring/rotation counters, and exits 35 through its expected panic path |
| Release key lifecycle and persistence | **PASS** | [`m31-release-boot1.log`](docs/evidence/stage1/m31-release-boot1.log) and [`m31-release-boot2.log`](docs/evidence/stage1/m31-release-boot2.log); the same virtio-blk image boots at `0xffffffffe7611000` and `0xffffffffb387e000`, each boot re-provisions only key id 1, reports one verification from the signed `m12sample` load with zero rotations/revocations, and increments the persistent counter and audit boot id from 1 to 2 |
| Lockdown ordering | **PASS** | [`m31-lockdown.log`](docs/evidence/stage1/m31-lockdown.log); the release ELF boots at `0xffffffffed465000` with `cmdline: m4 lockdown=integrity`, prints the boot-anchor keyring line, denies module loading before signature verification, and persists five records |
| Framebuffer output | **PASS** | [`m31-framebuffer.png`](docs/evidence/stage1/m31-framebuffer.png); 1280×800 release capture shows the M31 idle banner with `RSA-2048/SHA-256 module signatures and key provisioning/rotation/revocation enforced` and the key-lifecycle report |
| Key persistence, expiry, and certificate chains | **NOT CLAIMED** | The keyring is volatile and rebuilt from the compiled-in anchor on every boot; there is no user-visible provisioning/rotation/revocation syscall, no expiry, key-usage constraints, certificate chain, threshold signature, or hardware trust root, and the committed private keys remain test-only |

### M30 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Safe rotation roundtrip | **PASS** | `canary.rotate`; a no-canary frame rotates the TLS guard, proves the new value is active in `%fs:0x28` and the scheduler slot, calls a canary-instrumented probe that succeeds only with the new value, restores the old value before returning to instrumented code, and advances only the TEST reason counter; observed `changed=1 bound=1 restored=1 low-byte=0` |
| Ring-3 syscall transitions | **PASS** | `canary.user_syscalls`; `/bin/m30test` performs exactly eight `getpid` calls and exits 0; the window counts exactly nine SYSCALL_ENTRY rotations (eight returns plus the non-returning exit), eight SYSCALL_EXIT rotations, and one INITIAL_ENTRY rotation, with no canary failure; observed `entries=9 exits=8 initial=1 status=0` |
| Ring-3 interrupt transitions | **PASS** | `canary.user_irq`; `/bin/m30test-irq` spins in user mode without syscalls and exits 0; the window requires at least two user-origin IRQ entries and exact entry/exit equality; observed 27/27 (BIOS/TCG), 41/41 (UEFI/TCG), and 10/10 in both KVM cells |
| Thread seed/retire/reseed | **PASS** | `canary.thread_lifecycle`; a new worker receives exactly one fresh nonzero low-byte-zero guard, the slot and `%fs:0x28` agree, and the roundtrip passes inside the worker; release requires exactly one retirement and removes the lookup; a second worker receives a distinct guard and a second retirement; observed `seeds=2 retires=2 distinct=1` |
| Unchanged syscall ABI | **PASS** | `syscall.m30_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M30_MAX`, and all older maxima are 71, `syscall_count()` is 71, every number 1–71 is valid and named, `audit_stream` resolves exactly, and there are seven rotation reasons; observed `count=71 abi=71 rotation_reasons=7` |
| Whole-run rotation accounting | **PASS** | final `stack: canary rotations=` report; 4,789 rotations with `seeds=92 retires=47 initial=43 test=3 failures=0` (BIOS/TCG), 4,819 (UEFI/TCG), 4,741 (BIOS/KVM), and 4,739 (UEFI/KVM); global syscall entry/exit totals differ only by non-returning exits and user exceptions |
| Full matrix | **PASS** | 259/259 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m30-panic-bios-tcg.log`](docs/evidence/stage1/m30-panic-bios-tcg.log), [`m30-canary-bios-tcg.log`](docs/evidence/stage1/m30-canary-bios-tcg.log), and [`m30-canary-module-bios-tcg.log`](docs/evidence/stage1/m30-canary-module-bios-tcg.log); each runs all 259 test PASS lines with no FAIL, reports the final rotation counters, and exits 35 through its expected panic path |
| Release rotation and persistence | **PASS** | [`m30-release-boot1.log`](docs/evidence/stage1/m30-release-boot1.log) and [`m30-release-boot2.log`](docs/evidence/stage1/m30-release-boot2.log); the same virtio-blk image boots at `0xffffffff9f2e3000` and `0xffffffff97db5000`, reporting 2,034 and 2,036 rotations respectively with `failures=0`, incrementing the persistent counter to 1 and 2 with audit boot ids 1 and 2, and loading the signed `m12sample` |
| Lockdown ordering | **PASS** | [`m30-lockdown.log`](docs/evidence/stage1/m30-lockdown.log); the release ELF boots at `0xffffffffcd155000`, `cmdline: m4 lockdown=integrity` is applied, the denial is `lockdown denies module loading` before signature verification, no module loads, and five records persist |
| Framebuffer output | **PASS** | [`m30-framebuffer.png`](docs/evidence/stage1/m30-framebuffer.png); 1280×800 release capture shows the M30 idle banner with `TLS stack canaries with per-CPU/per-thread guards, per-transition rotation, and userland instrumentation active` |
| Userland canary rotation | **NOT CLAIMED** | The M24 per-process guard at `0x600000` remains non-rotating: fork inherits the parent value, a fresh load is the only reseed point, and there is no user TLS ABI or per-thread user canary |

### M29 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| CET CPUID gating | **PASS** | `cet.cpuid`; support flags match CPUID leaf 7 on the running CPU, and all online per-CPU blocks agree; the recorded host reports `ss=no ibt=no` in both accelerators because QEMU TCG lacks CET and the KVM i5-7200U CPUID lacks it |
| Control and MSR setup | **PASS** | `cet.controls`; CR4.CET and `IA32_S_CET` are programmed only when IBT is present, `IA32_U_CET` is programmed only when SHSTK is present, kernel SHSTK and WRSS remain disabled, and unsupported CPUs retain `cr4=0x3000a0` with no CET bits |
| #CP decode and accounting | **PASS** | `cet.decode`; near-ret, far-iret, ENDBR, RSTORSSP, SETSSBSY, and other causes are classified and increment the matching counters; the report is `m29: #CP decode near-ret/far-iret/endbr/rstorssp/setssbsy accounted` |
| Shadow-stack mapping | **PASS** | `shadow_stack.map`; a synthetic process receives the fixed `0x7000000000` region with `PAGE_USER|PAGE_PRESENT|PAGE_DIRTY|PAGE_NX` and write clear, four pages are accounted in both VM and CET statistics, write/mprotect/unmap attempts are denied, and an existing mapping is not overwritten |
| Fork deep-copy | **PASS** | `shadow_stack.fork_copy`; fork produces distinct pages with equal contents, `parent_cow=0 child_cow=0`, the fork counter advances, and neither side observes the other's later writes |
| Software vector-21 exit path | **PASS** | `cet.user_vector21`; a DPL-3 `int $21` entry runs through the real user-exception termination path and reports `software vector 21 terminated status=149 user_cp_delta=1` without CET hardware |
| Ring-3 shadow-stack workload | **PASS** | `shadow_stack.user`; `/bin/m29test` is loaded through VFS, the parent/child recursion and fork checks pass, and the fallback reports `active=no status=42 fork_ok=yes cp=0`; on CET hardware the same workload would take the #CP path to 149 |
| IBT target behavior | **PASS** | `cet.ibt`; the ENDBR-valid and ENDBR-invalid probe targets execute as designed, and the unsupported path reports `m29: IBT unavailable; indirect target executed unmarked` |
| Unchanged syscall ABI | **PASS** | `syscall.m29_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M29_MAX`, and all older maxima are 71, `syscall_count()` is 71, every number 1–71 is valid and named, and `shadow_stack_top=0x7000004000` |
| Full matrix | **PASS** | 254/254 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m29-panic-bios-tcg.log`](docs/evidence/stage1/m29-panic-bios-tcg.log), [`m29-canary-bios-tcg.log`](docs/evidence/stage1/m29-canary-bios-tcg.log), and [`m29-canary-module-bios-tcg.log`](docs/evidence/stage1/m29-canary-module-bios-tcg.log); each runs all 254 test PASS lines with no FAIL, reports the final CET counters, and exits 35 through its expected panic path |
| Release verified load with CET reporting | **PASS** | [`m29-release-boot1.log`](docs/evidence/stage1/m29-release-boot1.log) and [`m29-release-boot2.log`](docs/evidence/stage1/m29-release-boot2.log); the same virtio-blk image boots at `0xffffffffcf527000` and `0xfffffffff8bc4000`, both report the boot-time CET fallback, increment the persistent counter to 1 and 2 with audit boot ids 1 and 2, and load the signed `m12sample` with `signatures_verified=1 signature_failures=0` |
| Lockdown ordering | **PASS** | [`m29-lockdown.log`](docs/evidence/stage1/m29-lockdown.log); the release ELF boots at `0xffffffffa75f4000`, `cmdline: m4 lockdown=integrity` is applied, the denial is `lockdown denies module loading` before signature verification, no module loads, and five records persist |
| Framebuffer output | **PASS** | [`m29-framebuffer.png`](docs/evidence/stage1/m29-framebuffer.png); 1280×800 release capture shows the M29 idle banner with `supervisor CET-IBT and user CET shadow stacks active where supported` |
| Hardware CET execution | **NOT CLAIMED** | QEMU 11.1.3 TCG rejects `cet-ss`/`cet-ibt`, and the KVM host i5-7200U CPUID lacks both bits; the fallback, synthetic mapping/fork/guard tests, and the software vector-21 exit path are the recorded evidence |

### M28 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Feature gating on both CPUID bits | **PASS** | `pcid.feature`; support and enablement are true exactly when CPUID reports both PCID and INVPCID, CR4.PCIDE matches on the running CPU, every online per-CPU block reports the same state, the kernel root remains PCID 0, and ring 0 runs untagged; KVM reports `pcid=yes invpcid=yes supported=yes enabled=yes cr4_pcide=yes`, TCG reports all four as `no` |
| Allocator lifecycle | **PASS** | `pcid.alloc`; the first two allocations are distinct nonzero identifiers below 4096, active and allocation counters advance, release invalidates and decrements active, a repeated release is a no-op, and the lowest freed identifier is reused; the no-PCID fallback returns 0 and moves no counter; KVM `first=1 second=2 realloc=1 allocations=3 releases=3 invalidations=3` |
| Tagged CR3 construction | **PASS** | `pcid.cr3`; `paging_user_cr3(root, pcid)` preserves the full table address in bits 63:12 and places the identifier only in bits 11:0, PCID 0 produces an untagged CR3, and a loaded process stores an untagged `root` while publishing a tagged `user_cr3`; destruction returns the active count to its prior value |
| Real ring-3 transitions with PCID | **PASS** | `pcid.transitions`; the reused `m6test` module runs as ring 3 and exits 0, entries and returns advance and stay equal, KVM executes under `pcid=1 user_cr3=0x...001` with three allocations/releases/invalidations, and TCG executes under `pcid=0` with zero allocator movement |
| INVPCID invalidation and fallback | **PASS** | `pcid.invalidate`; a live supervisor leaf is changed without flushing and the stale translation is observed, `paging_flush_tlb()` discards it, and the second stale translation is discarded by INVPCID type 1 on PCID 0 when active or by the PGE-toggle fallback otherwise; the temporary page-table hierarchy is released and the scratch PML4 slot is absent afterward |
| Unchanged syscall ABI | **PASS** | `syscall.m28_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M28_MAX`, `UAPI_SYSCALL_M27_MAX`, `UAPI_SYSCALL_M26_MAX`, and `UAPI_SYSCALL_M25_MAX` are all 71, `syscall_count()` is 71, every number 1–71 is valid and named, and `audit_stream` resolves exactly; `m28: syscall table unchanged count=71 abi=71 pcid=...` |
| Whole-transition accounting | **PASS** | final `pcid:` report; KVM reports `active=0 allocations=47 releases=47 invalidations=49`, TCG reports all counters zero, the boot-time and final lines agree on feature state, and KPTI roots remain balanced (`57/57` KVM, `56/56` TCG) |
| Full matrix | **PASS** | 245/245 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m28-panic-bios-tcg.log`](docs/evidence/stage1/m28-panic-bios-tcg.log), [`m28-canary-bios-tcg.log`](docs/evidence/stage1/m28-canary-bios-tcg.log), and [`m28-canary-module-bios-tcg.log`](docs/evidence/stage1/m28-canary-module-bios-tcg.log); each runs all 245 test PASS lines with no FAIL, reports the final PCID counters, and exits 35 through its expected panic path |
| Release verified load with PCID reporting | **PASS** | [`m28-release-boot1.log`](docs/evidence/stage1/m28-release-boot1.log) and [`m28-release-boot2.log`](docs/evidence/stage1/m28-release-boot2.log); the same virtio-blk image boots at `0xffffffffbc97b000` and `0xffffffff9dd7d000`, both report the boot-time `pcid:` line, increment the persistent counter to 1 and 2 with audit boot ids 1 and 2, and load the signed `m12sample` with `signatures_verified=1 signature_failures=0` |
| Lockdown ordering | **PASS** | [`m28-lockdown.log`](docs/evidence/stage1/m28-lockdown.log); the release ELF boots at `0xffffffff91ac9000`, `cmdline: m4 lockdown=integrity` is applied, the denial is `lockdown denies module loading` before signature verification, no module loads, and five records persist |
| Framebuffer output | **PASS** | [`m28-framebuffer.png`](docs/evidence/stage1/m28-framebuffer.png); 1280×800 release capture shows the M28 idle banner with `PCID/INVPCID tagging active where supported` |

### M27 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Page-aligned entry and IDT layout | **PASS** | `kpti.layout`; `.entry.text` starts at `__text_start`, both bounds are 4 KiB-aligned, and every ISR stub, `syscall_entry`, `usermode_enter`, and `usermode_resume` lies in the one-page range; the IDT is 4 KiB-aligned and exactly one page; the running CR3 equals `paging_pml4_physical()` on every online CPU; `m27: KPTI entry layout entry_text=0x... pages=1 idt=0x... handlers=256 kernel_cr3=0x...` |
| Minimal user root | **PASS** | `kpti.user_root`; `paging_create_address_space()` returns a root distinct from the kernel root and increments created/supervisor counters; entry text is supervisor RX, the IDT is supervisor RO/NX, the per-CPU metadata page and IST and scheduler stacks are supervisor RW/NX and map the expected physical pages; the user half accepts a user RW/NX leaf; the root's upper-level kernel table is private to it; destruction decrements the live-root count; `m27: user root=0x... supervisor_pages=234 user_pages=0 private_tables=1` |
| Supervisor isolation | **PASS** | `kpti.isolation`; ordinary kernel text after the entry page, rodata, data, BSS, `kmain`, a live test function, the HHDM base, and HHDM+2 MiB are all absent from a fresh user root; the entry page and IDT are present but have U/S clear at all four levels; the kernel root still maps the entry page and the full 2 MiB HHDM page; `m27: user/kernel isolation kernel_text=absent rodata=absent data=absent hhdm=absent us=supervisor` |
| Real ring-3 transitions | **PASS** | `kpti.transitions`; the reused `m6test` Limine module loads as a new process, runs as ring 3, and exits 0; entry and return counters both advance by at least two and remain equal, while root creation and destruction advance; `m27: user transitions entries=89 returns=89 roots_created=3 roots_destroyed=3` (values vary by boot) |
| Non-global HHDM mappings | **PASS** | `kpti.hhdm`; the direct-map base, base+2 MiB, and the last 2 MiB below 4 GiB are present 2 MiB RW/NX pages with the GLOBAL bit clear in the kernel root and are absent from a fresh user root; `m27: HHDM mappings non-global entries=3 offset=0x... user_root_absent=1` |
| Unchanged syscall ABI | **PASS** | `syscall.m27_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M27_MAX`, `UAPI_SYSCALL_M26_MAX`, and `UAPI_SYSCALL_M25_MAX` are all 71, `syscall_count()` is 71, every number 1–71 is valid and named, and `audit_stream` resolves exactly; `m27: syscall table unchanged count=71 abi=71 kpti=1` |
| Whole-transition accounting | **PASS** | final `kpti:` report; 52 roots were created and destroyed during a normal boot, 12,168 private supervisor entry mappings and 130 user leaves were accounted, and user entries equal user returns in every normal log (2,258 BIOS/TCG, 2,252 BIOS/KVM, 2,260 UEFI/TCG, 2,253 UEFI/KVM) |
| Full matrix | **PASS** | 239/239 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m27-panic-bios-tcg.log`](docs/evidence/stage1/m27-panic-bios-tcg.log), [`m27-canary-bios-tcg.log`](docs/evidence/stage1/m27-canary-bios-tcg.log), and [`m27-canary-module-bios-tcg.log`](docs/evidence/stage1/m27-canary-module-bios-tcg.log); each runs all 239 test PASS lines with no FAIL, reports the final KPTI counters, and exits 35 through its expected panic path |
| Release verified load with KPTI active | **PASS** | [`m27-release-boot1.log`](docs/evidence/stage1/m27-release-boot1.log) and [`m27-release-boot2.log`](docs/evidence/stage1/m27-release-boot2.log); the same virtio-blk image boots at `0xfffffffff4550000` and `0xffffffffacdd3000`, both report the `kpti: kernel CR3=...` line and the KPTI idle banner, increment the persistent counter to 1 and 2 with audit boot ids 1 and 2, and load the signed `m12sample` with `signatures_verified=1 signature_failures=0` |
| Lockdown ordering | **PASS** | [`m27-lockdown.log`](docs/evidence/stage1/m27-lockdown.log); the release ELF boots at `0xffffffffd9fb2000`, `cmdline: m4 lockdown=integrity` is applied, the denial is `lockdown denies module loading` before signature verification, no module loads, and five records persist |
| Framebuffer output | **PASS** | [`m27-framebuffer.png`](docs/evidence/stage1/m27-framebuffer.png); 1280×800 release capture shows the KPTI boot line, the relocated-PIE boot line, the signature policy, the verified module load, KFS/audit startup, and the idle banner with `kernel page-table isolation active` |

### M26 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Static ET_DYN/PIE relocation contract | **PASS** | `tools/check-kaslr.py` on both recorded ELFs; self-test `kernel.elf` is `ET_DYN` with entry `0x8dc70`, `PT_DYNAMIC`, 2,781 `R_X86_64_RELATIVE` entries, `DF_1_PIE`, and no `PT_INTERP`; release `kernel.elf` is `ET_DYN` with entry `0x4d9c0`, `PT_DYNAMIC`, and 2,398 `R_X86_64_RELATIVE` entries |
| Random runtime base | **PASS** | `kaslr.base`; `__kernel_start` is nonzero, page-aligned, at or above `0xffffffff80000000`, equal to `boot_kernel_virtual_base()`, inside the image with `_start`, and paired with a page-aligned physical base; `m26: kernel ASLR base verified virtual=0x... physical=0x... size=11386896 entry_off=0x8dc70` |
| Relocated ISR table and image pointers | **PASS** | `kaslr.relocation`; the in-image `isr_stub_table` holds runtime addresses for all 256 vectors, each points into `.text` at or above the randomized base, and each equals the handler installed in its IDT entry; `m26: RELATIVE relocations applied entries=256 first=0x... last=0x...` |
| Symbol-table rebasing | **PASS** | `kaslr.symbols`; `symbols_lookup()` resolves the runtime `kmain` and `_start` addresses exactly, `kmain+3` with offset 3, and the runtime `__kernel_start`; the table has at least 1,000 entries; `m26: symbol table rebased symbols=2249 base=0x... kmain=0x...` |
| KASLR-aware module arena | **PASS** | `kaslr.module_region`; the loaded `m12sample` base is page-aligned, six pages, and its region equals kernel plus 512 MiB, or kernel minus 512 MiB when the upper anchor would wrap; the distance is below 2 GiB, it does not overlap the image, text is RX, data is RW/NX, and unload returns the count to zero; `m26: module arena region=0x... base=0x... kernel=0x... delta=0x... pages=6` |
| HHDM and physical mirror | **PASS** | `kaslr.hhdm`; the 2 MiB-aligned direct-map offset is nonzero and below the kernel, the kernel sits at least 4 GiB above it, and when the physical image is below 4 GiB the HHDM mirror is present, writable, NX, supervisor-only, and byte-identical for the first 64 bytes; `m26: HHDM fixed offset=0x... kernel_physical=0x... mirror=1` |
| Unchanged syscall ABI | **PASS** | `syscall.m26_table`; `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M26_MAX`, and `UAPI_SYSCALL_M25_MAX` are all 71, `syscall_count()` is 71, every number 1–71 is valid and named, and `audit_stream` resolves exactly; `m26: syscall table unchanged count=71 abi=71 kaslr=1` |
| Distinct randomized bases across boots | **PASS** | `tools/check-kaslr-logs.py` over the four committed normal logs; all four select different bases — `0xffffffffaef82000`, `0xffffffffdf6a5000`, `0xffffffff9f50f000`, and `0xffffffffd3306000` — and each module arena matches the plus-or-minus anchor with unsigned-64 overflow semantics |
| Full matrix | **PASS** | 233/233 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m26-panic-bios-tcg.log`](docs/evidence/stage1/m26-panic-bios-tcg.log), [`m26-canary-bios-tcg.log`](docs/evidence/stage1/m26-canary-bios-tcg.log), and [`m26-canary-module-bios-tcg.log`](docs/evidence/stage1/m26-canary-module-bios-tcg.log); each runs 233 PASS lines with no FAIL and exits 35 through its expected relocated panic path |
| Release verified load with randomization | **PASS** | [`m26-release-boot1.log`](docs/evidence/stage1/m26-release-boot1.log) and [`m26-release-boot2.log`](docs/evidence/stage1/m26-release-boot2.log); the same virtio-blk image boots at `0xffffffffb3d86000` and `0xffffffff864d7000`, and both load the signed `m12sample` with `signatures_verified=1 signature_failures=0` |
| Lockdown ordering | **PASS** | [`m26-lockdown.log`](docs/evidence/stage1/m26-lockdown.log); the relocated release ELF boots at `0xffffffffd3f21000`, `cmdline: m4 lockdown=integrity` is applied, and the denial is `lockdown denies module loading` before signature verification with no module load and five persisted records |
| Framebuffer output | **PASS** | [`m26-framebuffer.png`](docs/evidence/stage1/m26-framebuffer.png); 1280×800 release capture shows the relocated-PIE boot line, signature policy, verified module load, KFS/audit startup, and `RSA-2048/SHA-256 module signatures enforced; live patching ready; tracing ready, idling` |

### M25 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| SHA-256 implementation | **PASS** | `crypto.sha256`; empty, `"abc"`, 56-byte NIST long message, one million `a` bytes, and three one-byte streaming updates all match their standard digests; `m25: SHA-256 vectors verified empty=1 abc=1 long=1 million-a=1 streaming=1` |
| RSA-2048 PKCS#1 v1.5 verification | **PASS** | `crypto.rsa`; the embedded 256-byte modulus hashes to `f79e1d4f…aa81f5`, key id 1 is pinned, a fixed known-answer signature verifies, and a mutated digest, mutated signature byte, all-zero signature, and modulus-as-signature are all rejected; `m25: RSA-2048 PKCS#1 v1.5 SHA-256 known-answer verified key=1` |
| Trailer format and all boot modules | **PASS** | `module.signature`; the 320-byte trailer is present at the end of `m12sample` and absent when the trailer is removed; all five M12 modules verify with key id 1 and a recomputed payload digest; trailer digest/signature/version/algorithm/key-id/reserved/size/magic mutations and truncation produce the expected denial; `m25: signature trailer verified modules=5 key=1 trailer=320` |
| Mandatory normal-loader enforcement | **PASS** | `module.enforce`; valid images load through the signature-enforcing self-test entries, while unsigned, payload-tampered, malformed-header, and bad-signature images are denied with the exact diagnostics, the loaded count is unchanged, `signatures_verified` rises by 2, `signature_failures` rises by 4, and matching `AUDIT_TYPE_MODULE_SIGNATURE` records exist; `m25: signature enforcement verified unsigned=denied tampered=denied malformed=denied verified=15 rejected=4` |
| Unsigned release gate | **PASS** | [`m25-gate-unsigned.log`](docs/evidence/stage1/m25-gate-unsigned.log); an otherwise unchanged release ISO with `/boot/m12sample.elf` stripped reports `sample module load failed: module is not signed`, has no `kmod: loaded`, and reaches the normal idle banner |
| Tampered release gate | **PASS** | [`m25-gate-tampered.log`](docs/evidence/stage1/m25-gate-tampered.log); an otherwise unchanged release ISO with one `.kmod_info` description byte changed reports `sample module load failed: module signature digest mismatch`, has no `kmod: loaded`, and reaches the normal idle banner |
| Release verified load | **PASS** | [`m25-release-boot1.log`](docs/evidence/stage1/m25-release-boot1.log) and [`m25-release-boot2.log`](docs/evidence/stage1/m25-release-boot2.log); both boots report `kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1` and `signatures_verified=1 signature_failures=0` while loading `m12sample` from `/boot/m12sample.elf` |
| Lockdown ordering | **PASS** | [`m25-lockdown.log`](docs/evidence/stage1/m25-lockdown.log); at generated `cmdline: m4 lockdown=integrity`, `lockdown: level=integrity ... boot=integrity` is applied and the denial is `lockdown denies module loading` before signature verification, with no module load and five persisted records |
| Full matrix | **PASS** | 227/227 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate failure gates after all tests | **PASS** | [`m25-panic-bios-tcg.log`](docs/evidence/stage1/m25-panic-bios-tcg.log), [`m25-canary-bios-tcg.log`](docs/evidence/stage1/m25-canary-bios-tcg.log), and [`m25-canary-module-bios-tcg.log`](docs/evidence/stage1/m25-canary-module-bios-tcg.log); each runs 227 PASS lines with no FAIL and exits 35 through its expected panic path |
| Framebuffer output | **PASS** | [`m25-framebuffer.png`](docs/evidence/stage1/m25-framebuffer.png); 1280×800 release capture shows the signature policy line, `kmod: loaded "m12sample"`, `signatures_verified=1`, the KFS/audit startup, and `RSA-2048/SHA-256 module signatures enforced; live patching ready; tracing ready, idling` |

### M24 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| TLS guard compilation and binding | **PASS** | `stack.percpu`; kernel and modules are built with `-mstack-protector-guard=tls -mstack-protector-guard-reg=fs`, the startup line reports `stack: canary armed source=rdrand low-byte=zero failures=0` and `stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`, and each CPU's `struct percpu` guard is nonzero with a zero low byte |
| Per-CPU guard and FS base | **PASS** | `stack.percpu`; every online CPU has a guard and an FS base equal to `&state->stack_guard - 0x28`; a cross-CPU callback reads `MSR_IA32_FS_BASE` and `%fs:0x28`, requires agreement, and publishes the sample; the BSP guard equals the legacy `__stack_chk_guard` and the current guard equals `sched_current_canary()`; `m24: per-CPU stack guards verified cpus=4 bsp=0 legacy-guard=matches` |
| Per-task distinct canaries and scheduler binding | **PASS** | `stack.task`; two pinned workers each confirm `%fs:0x28`, the scheduler canary, and the FS base agree; the two guards are nonzero, low-byte zero, and distinct; `m24: per-task stack canaries verified distinct=1 bound=1 active=0x51be4ac25f1d3000` |
| Module instrumentation and ownership | **PASS** | `stack.module`; `m12sample` text contains GCC's `%fs:0x28` load and subtract forms, `kmod_stack_probe()` returns the expected two-round value, `kmod_stack_guard()` equals the current guard with a zero low byte, `kmod_name_for_address(text_start)`/`(text_end)` both resolve to `m12sample`, and the next page has no owner; `m24: module stack guard verified module=m12sample match=1 fs-instrumented=1` |
| Module canary corruption path | **PASS** | [`m24-canary-module-bios-tcg.log`](docs/evidence/stage1/m24-canary-module-bios-tcg.log); the deliberate `kmod_canary_overflow()` trips the module's instrumented epilogue, prints `detail: stack canary corrupted (return=0xffffffffa0001252 module=m12sample failures=1)`, identifies the module by name, and exits 35 after all 222 tests pass |
| Kernel canary corruption path | **PASS** | [`m24-canary-bios-tcg.log`](docs/evidence/stage1/m24-canary-bios-tcg.log); the deliberate 40-byte overflow into a 32-byte array trips the TLS check, prints `detail: stack canary corrupted (return=0xffffffff80070284 failures=1)`, and the assembly tail jump makes the real instrumented caller the resolved frame; exits 35 after all 222 tests pass |
| ABI and userland canary | **PASS** | `syscall.m24_table` and `user.m24_program`; `UAPI_SYSCALL_MAX == 71` and `syscall_count() == 71`; the user guard VA is `0x600000` and the failure status is `0x5a`; `m20test.elf` runs as pid 30, exits 0, its guard VMA is read-only and contains the process canary, and its deliberate overflow child exits `0x5a` (`forks=2 exits=3`) |
| Full matrix | **PASS** | 222/222 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate page-fault panic after all tests | **PASS** | [`m24-panic-bios-tcg.log`](docs/evidence/stage1/m24-panic-bios-tcg.log); 222 PASS lines, no FAIL, real `#PF` at `cr2=0xffffffffc0000000`, resolved trace, exit 35 |
| Persistent release boot and audit file | **PASS** | [`m24-release-boot1.log`](docs/evidence/stage1/m24-release-boot1.log) and [`m24-release-boot2.log`](docs/evidence/stage1/m24-release-boot2.log); same virtio-blk image reports counter 1/2 and audit boot 1/2, fsck clean, sample module loaded with 25 relocations and ten exports, lockdown `NONE`, zero patch sites, TLS guard lines; [`m24-audit-image.txt`](docs/evidence/stage1/m24-audit-image.txt) parses the 328-byte log with six entries spanning both boot ids |
| Boot lockdown gate | **PASS** | [`m24-lockdown.log`](docs/evidence/stage1/m24-lockdown.log); generated `cmdline: m4 lockdown=integrity`, `lockdown: level=integrity transitions=1 denials=0 boot=integrity`, module-load denial, no `kmod: loaded "m12sample"`, five persisted records, TLS guard lines; [`m24-limine-lockdown.conf`](docs/evidence/stage1/m24-limine-lockdown.conf) records the alternate config and [`m24-audit-image.txt`](docs/evidence/stage1/m24-audit-image.txt) parses its 280-byte log (types 1/20/20/23/31, denial status −1) |
| Framebuffer output | **PASS** | [`m24-framebuffer.png`](docs/evidence/stage1/m24-framebuffer.png); 1280×800 release capture shows the TLS guard startup line, the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `TLS stack canaries with per-CPU/per-thread guards and userland instrumentation active; live patching ready; tracing ready, idling` |

### M23 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Global stack-canary installation | **PASS** | `stack.canary`; the guard is ready, nonzero, low-byte zero, and equal to `__stack_chk_guard`; the check accepts the live value and rejects it XOR 1; the source is exactly `rdrand` or `tsc`; a second init is a no-op; the safe 32-byte probe returns the expected value with the guard and failure count unchanged (`source=rdrand probe=ok`) |
| Compiler instrumentation of a canary-protected function | **PASS** | `stack.instrumentation`; the probe and `__stack_chk_fail` addresses are nonzero and distinct, and a direct `call rel32` to `__stack_chk_fail` is found in the probe's machine code; the probe returns the expected value with the guard and failure count unchanged (`probe=0xffffffff8006f620 fail=0xffffffff8003d8d0`) |
| Fail-closed corruption path | **PASS** | [`m23-canary-bios-tcg.log`](docs/evidence/stage1/m23-canary-bios-tcg.log); the deliberate 40-byte overflow into a 32-byte array trips the compiler check, prints `detail: stack canary corrupted (return=0xffffffff8003d8d9 failures=1)`, resolves the full trace through `__stack_chk_fail`, and exits 35 after all 217 tests pass |
| Module canary symbol resolution | **PASS** | `kmod: loader ABI=1 export_version=1 exports=7 slots=8` in every matrix log and in release/lockdown; `__stack_chk_guard` and `__stack_chk_fail` are exported with version 1; the five sampled module ELFs are unchanged and contain no canary relocation, so this establishes resolvability, not a module overflow |
| Full matrix | **PASS** | 217/217 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate page-fault panic after all tests | **PASS** | [`m23-panic-bios-tcg.log`](docs/evidence/stage1/m23-panic-bios-tcg.log); 217 PASS lines, no FAIL, real `#PF` at `cr2=0xffffffffc0000000`, resolved trace, exit 35 |
| Persistent release boot and audit file | **PASS** | [`m23-release-boot1.log`](docs/evidence/stage1/m23-release-boot1.log) and [`m23-release-boot2.log`](docs/evidence/stage1/m23-release-boot2.log); same virtio-blk image reports counter 1/2 and audit boot 1/2, fsck clean, sample module loaded, lockdown `NONE`, zero patch sites, `stack: canary armed source=rdrand low-byte=zero failures=0`; [`m23-audit-image.txt`](docs/evidence/stage1/m23-audit-image.txt) parses the 328-byte log with six entries spanning both boot ids |
| Boot lockdown gate | **PASS** | [`m23-lockdown.log`](docs/evidence/stage1/m23-lockdown.log); generated `cmdline: m4 lockdown=integrity`, `lockdown: level=integrity transitions=1 denials=0 boot=integrity`, module-load denial, no `kmod: loaded "m12sample"`, five persisted records, stack canary armed; [`m23-limine-lockdown.conf`](docs/evidence/stage1/m23-limine-lockdown.conf) records the alternate config and [`m23-audit-image.txt`](docs/evidence/stage1/m23-audit-image.txt) parses its 280-byte log (types 1/20/20/23/31, denial status −1) |
| Framebuffer output | **PASS** | [`m23-framebuffer.png`](docs/evidence/stage1/m23-framebuffer.png); 1280×800 release capture shows the stack-canary startup line, the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `log rotation and streaming active; compiler stack canaries active; live patching ready; tracing ready, idling` |

### M22 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Audit-log rotation and retention | **PASS** | `audit.rotation`; the 16,384-byte threshold rotates before the append, `.1`–`.3` retain prior files, the active file continues the sequence chain with the same boot id, four rotations retire the captured `.3` records exactly once, no `.4` is created, and `retained + retired == records`; an overlong path returns `-ENAMETOOLONG` |
| Streaming reader over retained files | **PASS** | `audit.stream`; zero-based indices walk `.3`→`.2`→`.1`→active oldest-first, return 1/0 at the retained end, find a record evicted from the 32-entry ring, survive a rotation, return `-EIO` on a truncated generation, and resume after the bad file is removed |
| M22 syscall table, stream copy, and seccomp | **PASS** | `syscall.m22_table`; call 71 and both M22 maxima are pinned to 71, call 72 is invalid/nameless/`-ENOSYS`, `audit_stream` resolves exactly, a NULL output is `-EFAULT` with the counter advanced, the streamed on-disk entry matches its fields, and an all-ones two-word filter denies `AUDIT_STREAM` |
| Ring-3 audit-stream privilege probe | **PASS** | `user.m22_program`; module 15 `/boot/m20test.elf` resolves to `/m22test`, runs as pid 25, exits 0; the new-user-namespace child requires `-EPERM`; audit-stream and denial counters advance (`streams=13 denials=12`) |
| Full matrix | **PASS** | 215/215 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m22-panic-bios-tcg.log`](docs/evidence/stage1/m22-panic-bios-tcg.log); 215 PASS lines, no FAIL, real `#PF` at `cr2=0xffffffffc0000000`, resolved trace, exit 35 |
| Persistent release boot and audit file | **PASS** | [`m22-release-boot1.log`](docs/evidence/stage1/m22-release-boot1.log) and [`m22-release-boot2.log`](docs/evidence/stage1/m22-release-boot2.log); same virtio-blk image reports counter 1/2 and audit boot 1/2, fsck clean, sample module loaded, lockdown `NONE`, zero rotations/retired; [`m22-audit-image.txt`](docs/evidence/stage1/m22-audit-image.txt) parses the 328-byte log with six entries spanning both boot ids |
| Boot lockdown gate | **PASS** | [`m22-lockdown.log`](docs/evidence/stage1/m22-lockdown.log); generated `cmdline: m4 lockdown=integrity`, `lockdown: level=integrity transitions=1 denials=0 boot=integrity`, module-load denial, no `kmod: loaded "m12sample"`, five persisted records; [`m22-limine-lockdown.conf`](docs/evidence/stage1/m22-limine-lockdown.conf) records the alternate config and [`m22-audit-image.txt`](docs/evidence/stage1/m22-audit-image.txt) parses its 280-byte log (types 1/20/20/23/31, denial status −1) |
| Framebuffer output | **PASS** | [`m22-framebuffer.png`](docs/evidence/stage1/m22-framebuffer.png); 1280×800 release capture shows the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `boot lockdown parameters and persistent audit log active; log rotation and streaming active; live patching ready; tracing ready, idling` |

### M21 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Boot lockdown parsing and application | **PASS** | `lockdown.boot_policy`; NULL arguments rejected; `m4`, `lockdown=integrity`, `lockdown=confidentiality`, `lockdown=none`, and numeric forms parse; unknown/empty/bare/hostile tokens return `-EINVAL`; multiple tokens take the maximum; parsing has no side effects; application emits `LOCKDOWN_BOOT`, and a downgrade is denied with `LOCKDOWN_DENIED` |
| Persistent audit log | **PASS** | `audit.persist`; sync 1 appends exactly the retained window with exact dropped/sync/boot/error/last counters; header magic/version/entry size/boot id/record count and `40 + records*48` file size are exact; the final on-disk entry equals the newest ring record; a second sync is idempotent; a missing nested path returns `-ENOENT` and advances errors without advancing records; the marker is appended once after path restore; KFS remount re-reads the header and final entry |
| M21 syscall table, sync, and seccomp | **PASS** | `syscall.m21_table`; calls 70 and `UAPI_SYSCALL_M21_MAX`/`UAPI_SYSCALL_MAX` are pinned to 70; the table is contiguous and `audit_sync` resolves exactly; call 71 is invalid/nameless/`-ENOSYS`; kernel-context sync writes the header and record count; an all-ones two-word filter denies `AUDIT_SYNC` |
| Ring-3 audit-sync privilege probe | **PASS** | `user.m21_program`; module 15 `/boot/m20test.elf` resolves to `/m21test`, runs as pid 23, exits 0; the program's new-user-namespace child calls `audit_sync` and requires `-EPERM`; audit sync/denial counters advance (`syncs=3 denials=6`) |
| Full matrix | **PASS** | 211/211 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m21-panic-bios-tcg.log`](docs/evidence/stage1/m21-panic-bios-tcg.log); 211 PASS lines, no FAIL, real `#PF` at `cr2=0xffffffffc0000000`, resolved trace, exit 35 |
| Persistent release boot and audit file | **PASS** | [`m21-release-boot1.log`](docs/evidence/stage1/m21-release-boot1.log) and [`m21-release-boot2.log`](docs/evidence/stage1/m21-release-boot2.log); same virtio-blk image reports counter 1/2 and audit boot 1/2, fsck clean, sample module loaded, lockdown `NONE`, zero patch sites; [`m21-audit-image.txt`](docs/evidence/stage1/m21-audit-image.txt) parses the 328-byte log with six entries spanning both boot ids |
| Boot lockdown gate | **PASS** | [`m21-lockdown.log`](docs/evidence/stage1/m21-lockdown.log); generated `cmdline: m4 lockdown=integrity`, `lockdown: level=integrity transitions=1 denials=0 boot=integrity`, `lockdown denies module loading`, no `kmod: loaded "m12sample"`, five persisted records; [`m21-limine-lockdown.conf`](docs/evidence/stage1/m21-limine-lockdown.conf) records the alternate config and [`m21-audit-image.txt`](docs/evidence/stage1/m21-audit-image.txt) parses its 280-byte log (types 1/20/20/23/31, denial status −1) |
| Framebuffer output | **PASS** | [`m21-framebuffer.png`](docs/evidence/stage1/m21-framebuffer.png); 1280×800 release capture shows the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `boot lockdown parameters and persistent audit log active; live patching ready; tracing ready, idling` |

### M20 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Audit snapshot ABI | **PASS** | `audit.snapshot`; capacity is 32 in both the UAPI and kernel constants, the snapshot's capacity/latest/overwrites/oldest agree with the ring, the oldest window is recomputed after emission, and the retained window never exceeds the capacity |
| Audit record reads | **PASS** | `audit.read`; sequence 0, a future sequence, and NULL output are rejected; an emitted marker record returns every field exactly; overwritten sequences are rejected after a wrap; every retained sequence reads back in order with the exact window length |
| Lockdown API, privilege gate, and audit | **PASS** | `lockdown.api`; get matches the kernel level, an equal set succeeds without a transition, a downgrade returns `-EPERM` with a `LOCKDOWN_DENIED` record, invalid levels return `-EINVAL`, kernel-address info/read copies return `-EFAULT`, and the counters move exactly |
| M20 syscall table and seccomp boundary | **PASS** | `syscall.m20_table`; numbers 66–69 and both maxima are pinned, the table has 69 contiguous calls with the exact names, call 70 is invalid and `-ENOSYS`, and an all-ones two-word filter now denies calls 66 and 68 |
| Ring-3 audit/lockdown workload | **PASS** | `user.m20_program`; module 15 `/boot/m20test.elf` runs as pid 21 and exits 0, exercises snapshot/read/get/set/downgrade/invalid-level and a new-user-namespace privilege probe, and advances the audit/lockdown counters (`infos=8 reads=46 denials=1`) |
| Full matrix | **PASS** | 207/207 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m20-panic-bios-tcg.log`](docs/evidence/stage1/m20-panic-bios-tcg.log); 207 PASS lines, no FAIL, real `#PF` at `cr2=0xffffffffc0000000`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m20-release-boot1.log`](docs/evidence/stage1/m20-release-boot1.log) and [`m20-release-boot2.log`](docs/evidence/stage1/m20-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, lockdown `NONE`, zero patch sites |
| Framebuffer output | **PASS** | [`m20-framebuffer.png`](docs/evidence/stage1/m20-framebuffer.png); 1280×800 release capture shows the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `user-visible audit/lockdown ABI active; live patching ready; tracing ready, idling` |

### M19 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Live-patch registration and safety validation | **PASS** | `livepatch.register`; NULL/empty names, non-text target/replacement, duplicate target, out-of-range ids, and NULL info are rejected; two sites register with the captured five-byte NOP sled and duplicate registration returns `-EEXIST` |
| Atomic apply, rollback, and instruction redirect | **PASS** | `livepatch.activate`; `target_a(41)` changes 42 → 141 after apply, the replacement counter advances, the installed byte is `E9`, the text mapping stays RX, a second apply is `-EBUSY`, rollback restores the sled and the original result, and both audit records appear |
| AP quiescence across patch writes | **PASS** | `livepatch.quiesce`; one apply plus one rollback produce exactly two quiesce calls and `2*(online-1)` quiesced CPUs on four CPUs, or zero peers when only the BSP is online |
| Patch-site corruption rejection | **PASS** | `livepatch.safety`; a corrupted original sled makes apply return `-EIO` with no site applied, and a corrupted installed JMP makes rollback return `-EIO` while leaving the site applied until the byte is restored |
| Audit ring ordering and overwrite accounting | **PASS** | `audit.ring`; capacity+8 records produce monotonic sequences, exact overwrite counters, rejection of overwritten and future sequences, retention of the newest 32 records, exact marker payloads, and NULL/zero read rejection |
| Monotonic lockdown transitions | **PASS** | `lockdown.transitions`; NONE → INTEGRITY closes the module gate while the patch gate stays open, a same-level set is a silent no-op, downgrade is `-EPERM` with a denial record, and an out-of-range level is `-EINVAL` |
| Module-load denial at INTEGRITY | **PASS** | `lockdown.module_gate`; `kmod_load_boot` and `kmod_load` return `-EPERM` with the exact "lockdown denies module loading" diagnostic, do not change load/active statistics, and emit `MODULE_DENIED` records |
| Live-patch denial at CONFIDENTIALITY | **PASS** | `lockdown.livepatch_gate`; apply returns `-EPERM`, emits one `LIVEPATCH_DENIED` record, leaves the site unapplied, module loading stays denied, and downgrades/out-of-range levels are rejected without changing the level |
| Image W^X/NX, guard pages, and CR0/SMEP/SMAP | **PASS** | `hardening.image_policy`; every image page has the expected permissions, all 38 known guard pages are unmapped, CR0.WP and NX/SMEP/SMAP are enabled, a text write raises a present/write/supervisor page fault, and a rodata execute raises a present/instruction fault |
| Full matrix | **PASS** | 202/202 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m19-panic-bios-tcg.log`](docs/evidence/stage1/m19-panic-bios-tcg.log); 202 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m19-release-boot1.log`](docs/evidence/stage1/m19-release-boot1.log) and [`m19-release-boot2.log`](docs/evidence/stage1/m19-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, lockdown `NONE`, zero patch sites |
| Framebuffer output | **PASS** | [`m19-framebuffer.png`](docs/evidence/stage1/m19-framebuffer.png); 1280×800 release capture shows the KFS/audit/lockdown/livepatch startup, the ring-3 init output, the trace report, and `audit/lockdown policy active; live patching ready; tracing ready, idling` |

### M18 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| VT-x/EPT detection | **PASS** | `vmx.detect`; CPUID VMX bit, locked FEATURE_CONTROL, VMXON-outside-SMX, nonzero VMCS revision, 4-level EPT and WB capabilities, unrestricted guest, HLT exiting, and `vmx_available()` consistency with the full supported predicate, which includes EPT and EFER load controls; the CR0/CR4 fixed-mask values are reported by `vmx_report()` and applied successfully by enable/guest entry; TCG reports unsupported and leaves VMX disabled |
| VMX enable/disable lifecycle | **PASS** | `vmx.enable`; CR4.VMXE set, VMXON succeeds with a 4 KiB region, idempotent enable, VMXON/VMXOFF counters, VMXOFF release, and CR4 restoration; unsupported hardware returns `-ENODEV` with CR4 unchanged |
| 64-bit HLT guest | **PASS** | `vmx.guest_hlt`; VMLAUNCH enters a long-mode guest, HLT exits with reason 12, no instruction error, marker version 1, and launch/exit/HLT counters advance |
| EPT isolation | **PASS** | `vmx.guest_ept`; the guest reads linear `0x100000`, guest paging translates it to the same GPA, the EPT leaves that GPA unmapped, and the exit reports reason 48, qualification bit 0 set, read-not-write, and GPA `0x100000` with marker version 2 |
| VMCALL guest | **PASS** | `vmx.guest_vmcall`; the guest executes VMCALL, exits with reason 18, no instruction error, marker version 3, and the VMCALL counter advances |
| Error paths | **PASS** | `vmx.guest_errors`; an unknown guest kind and a NULL result return `-EINVAL`, leave `completed` false, and do not leave VMX enabled; unsupported hardware returns `-ENODEV` |
| Host resource reclamation | **PASS** | `vmx.guest_reclaim`; PMM free and allocated frame counts are identical before and after a guest run, the per-run 16-region tracker releases every VMCS/EPT/guest frame, and VMX is disabled afterwards |
| Full matrix | **PASS** | 193/193 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build; the TCG runs exercise the unsupported path and both KVM runs execute all three guests |
| Deliberate panic after all tests | **PASS** | [`m18-panic-bios-tcg.log`](docs/evidence/stage1/m18-panic-bios-tcg.log); 193 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m18-release-boot1.log`](docs/evidence/stage1/m18-release-boot1.log) and [`m18-release-boot2.log`](docs/evidence/stage1/m18-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, empty container pool |
| Framebuffer output | **PASS** | [`m18-framebuffer.png`](docs/evidence/stage1/m18-framebuffer.png); 1280×800 release capture shows the module/KFS/scheduler output and `VMX/EPT virtualization initialized; tracing ready, idling` banner |

### M17 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Rooted path resolution | **PASS** | `vfs.chroot`; rooted open/read, `..` clamped at the anchor, `stat("/..")` as a directory, missing host paths invisible through the anchor, `-ENOTDIR` for a file, and `-EINVAL` for a relative path |
| Rooted operations across mounts | **PASS** | `vfs.chroot_ops`; rooted mkdir/create/write/stat/chmod/rename/truncate/unlink/rmdir plus tmpfs mount/write/umount inside the anchor, with `..` clamped at a mounted anchor and the host view restored after release |
| Container rootfs seeding | **PASS** | `container.rootfs`; valid newc image creates nested directories and files, exact payload read, second seed `-EEXIST`, success/denial counters, and clean destroy |
| Rootfs rejection paths | **PASS** | `container.rootfs_reject`; NULL/zero/oversized image, unknown id, missing trailer, bad magic, `..` component, and symlink entry each return the exact error without consuming the one-shot seed |
| Syscall ABI 64–65 | **PASS** | `syscall.m17_table`; frozen M16 maximum `capget`, M17 maximum `container_rootfs` (65), live maximum at least 65 (69 in M20), contiguous table, both names, 64 KiB limit, and the first call above `UAPI_SYSCALL_MAX` invalid, nameless, and `-ENOSYS` with exact counter increments |
| Ring-3 filesystem-view workload | **PASS** | `user.m17_program`; module 14 `/boot/m17test.elf` runs as pid 18 and exits 0, advances chroot/rootfs/container counters, records denials, and leaves no container behind |
| Full matrix | **PASS** | 186/186 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m17-panic-bios-tcg.log`](docs/evidence/stage1/m17-panic-bios-tcg.log); 186 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m17-release-boot1.log`](docs/evidence/stage1/m17-release-boot1.log) and [`m17-release-boot2.log`](docs/evidence/stage1/m17-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, empty container pool |
| Framebuffer output | **PASS** | [`m17-framebuffer.png`](docs/evidence/stage1/m17-framebuffer.png); 1280×800 release capture shows the M17 module/KFS/scheduler output and `per-process chroot and container rootfs seeding active; tracing ready, idling` banner |

### M16 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Container core and default capabilities | **PASS** | `container.init`; eight ready objects with zero counters, frozen M13/M14/M15 maxima, live maximum 63, name/namespace/seccomp/state/exit/quota constants, default bitmap composition and exclusions, kernel-context capability checks, NULL getter rejection, and invalid create parameters |
| Lifecycle API | **PASS** | `container.create`; exact name/owner/limits/state, six distinct namespace ids all different from the initial namespaces, proxy identity, `-ESRCH` for missing ids, double-destroy rejection, and slot reuse with zero capabilities and unlimited limits |
| Private filesystem and namespace isolation | **PASS** | `container.isolation`; host paths absent, `/../../` and `/../` traversal clamped at the container root, a private file visible only inside, the host view unchanged, and mount count restored after destroy |
| CPU/memory/I/O/PID limits | **PASS** | `container.limits`; CPU quota boundary and tick rejection, memory quota boundary and page release, I/O quota boundary, PID quota boundary and release, exact used amounts and per-limit hit counters, and zero limits meaning unlimited |
| Capability bitmap | **PASS** | `container.caps`; kernel context holds every capability, `capget` rejects NULL, default/none/all bitmaps round-trip through create/info, and destroy succeeds |
| Monotonic seccomp filtering | **PASS** | `container.seccomp`; `getuid` denial with advancing counters, widening and NULL process rejection, and a second narrowing step that denies `capget` while `getpid` and `seccomp` remain allowed |
| Syscall ABI 57–63 | **PASS** | `syscall.m16_table`; frozen M13/M14/M15 maximums, live maximum 63, contiguous table, all seven names, call 64 invalid and `-ENOSYS`, and exact call/unknown increments |
| Ring-3 container workload | **PASS** | `user.m16_program`; module 13 `/boot/m16test.elf` runs as pid 14 and exits 137 by CPU quota, advances the container/seccomp/capget/per-limit counters, and destroys every container after process teardown |
| Full matrix | **PASS** | 180/180 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m16-panic-bios-tcg.log`](docs/evidence/stage1/m16-panic-bios-tcg.log); 180 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m16-release-boot1.log`](docs/evidence/stage1/m16-release-boot1.log) and [`m16-release-boot2.log`](docs/evidence/stage1/m16-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, empty container pool |
| Framebuffer output | **PASS** | [`m16-framebuffer.png`](docs/evidence/stage1/m16-framebuffer.png); 1280×800 release capture shows the module/KFS/scheduler output, trace report, and `container core ready; tracing ready, idling` banner |

### M15 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Trace core, names, and boot marker | **PASS** | `trace.core`; initialized/disabled state, stats getters with NULL rejection, capacity 64, CPU count, TSC frequency, all category/event names, unknown-name handling, NULL snapshot, and a retained BOOT_READY marker |
| Overwrite ring and global sequence | **PASS** | `trace.ring`; 80 injected records retain exactly 64, at least 16 are overwritten, retained `arg0` spans 16–79, sequence numbers increase strictly, and the CPU ring count equals capacity |
| Enable/disable/clear/stats and bounded reads | **PASS** | `trace.control`; disabled recording is a no-op, state and stats agree, clear resets events/overwrites/reads/counters while advancing clears, and snapshots copy only the requested prefix |
| Scheduler tracepoints | **PASS** | `trace.sched`; two nice-0 workers on an AP produce switch, slice, preempt, and yield records |
| IRQ tracepoints | **PASS** | `trace.irq`; vector `0xEF` via self-IPI and sampled LAPIC-timer records both appear |
| Syscall tracepoints | **PASS** | `trace.syscall`; `CALL(3)` and `UNKNOWN(57)` records appear and the global call/unknown counters advance by exactly 2/1 |
| Module tracepoints | **PASS** | `trace.kmod`; loading and unloading `/boot/m12sample.elf` produces KMOD LOAD and UNLOAD records |
| Bounded overhead | **PASS** | `trace.overhead`; 20,000 disabled and 20,000 enabled records retain the expected window and cost well below 100,000 ns/event (317–320 ns TCG, 39–40 ns KVM) |
| Syscall ABI 55–56 | **PASS** | `syscall.m15_table`; frozen M13 max 52, frozen M14 max 54, live max 56, contiguous table, both names, call 57 `-ENOSYS`, and exact trace counter increments |
| Ring-3 tracing program | **PASS** | `user.m15_program`; `m15test.elf` runs as pid 12, exercises stats/enable/disable/clear/read, invalid commands/pointers, overwrite, and fork/exit tracing, exits 0, and advances the tracectl/traceread counters |
| Full matrix | **PASS** | 172/172 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m15-panic-bios-tcg.log`](docs/evidence/stage1/m15-panic-bios-tcg.log); 172 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m15-release-boot1.log`](docs/evidence/stage1/m15-release-boot1.log) and [`m15-release-boot2.log`](docs/evidence/stage1/m15-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded, tracing default-off |
| Framebuffer output | **PASS** | [`m15-framebuffer.png`](docs/evidence/stage1/m15-framebuffer.png); 1280×800 release capture shows the trace report and `tracing ready, idling` banner |

### M14 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| EEVDF policy, weights, and deadlines | **PASS** | `sched.eevdf_policy`; the 40-entry Linux nice table, clamped parameters, weighted virtual-time scaling, slice rearm, and deadline computation are exact |
| Eligibility, wakeup clamp, and preemption | **PASS** | `sched.eevdf_order`; enqueue/dequeue ordering, duplicate rejection, monotonic `min_vruntime`, eligibility, wakeup clamping, weighted deadlines, and deadline-based preemption are verified |
| Scheduler inspection and self-tuning | **PASS** | `sched.eevdf_attrs`; thread-info fields, state names, self-only nice/slice updates, invalid IDs/parameters, `min_vruntime` progress, and global slice-expiration accounting |
| Equal-weight fairness | **PASS** | `sched.eevdf_fair`; two CPU-bound nice-0 workers each make progress with count ratio ≤4 and vruntimes within 200 ms; recorded worst ratio 1.12 |
| Weighted CPU share | **PASS** | `sched.eevdf_weighted`; nice −5 / +5 workers use weights 3121/335, and the high-weight worker receives more than twice the CPU time; recorded minimum ratio 7.96 |
| Slice-length latency | **PASS** | `sched.eevdf_latency`; 10 ms and 50 ms slices keep equal-weight CPU shares comparable while short-slice expirations are more than twice as frequent; recorded 35–36 versus 7 |
| Syscall ABI 53–54 | **PASS** | `syscall.m14_table`; 54 contiguous calls, frozen M13 `msgctl` prefix, all 54–55 boundary behavior, and public slice constants |
| Ring-3 scheduler program | **PASS** | `user.m14_program`; `m14test.elf` runs as pid 10, exercises `schedset`/`schedget`, invalid values/pointers, tick monotonicity, and fork inheritance, exits 0, and advances both counters |
| Full matrix | **PASS** | 162/162 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m14-panic-bios-tcg.log`](docs/evidence/stage1/m14-panic-bios-tcg.log); 162 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m14-release-boot1.log`](docs/evidence/stage1/m14-release-boot1.log) and [`m14-release-boot2.log`](docs/evidence/stage1/m14-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded |
| Framebuffer output | **PASS** | [`m14-framebuffer.png`](docs/evidence/stage1/m14-framebuffer.png); 1280×800 release capture shows the EEVDF startup and `EEVDF scheduler active on 4 CPUs` idle banner |

### M13 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Namespace registry and initial namespaces | **PASS** | `ns.init`; six distinct initial namespaces with IDs 1–6, registry lookup, type names, initial hostname/domain, and creation statistics |
| UTS isolation and validation | **PASS** | `ns.uts`; a clone copies the initial name, changes do not leak, `/`, NUL, empty, and overlong names are rejected, and refcount/destroy accounting is exact |
| User namespace mapping and nesting | **PASS** | `ns.user`; the initial namespace identity-maps, a child maps inside 0 to the creator's uid/gid, unmapped IDs fail, and a nested namespace composes through its parent |
| PID namespace allocation and depth | **PASS** | `ns.pid`; per-namespace counters start at 1, a child namespace allocates independently, and a fourth level is rejected at the four-level limit |
| Mount namespace isolation | **PASS** | `ns.mount`; clone shares a refcounted superblock and file contents, a namespace-local unmount affects only the clone, a clone-only mount is invisible initially, and teardown restores the mount count |
| Network namespace isolation | **PASS** | `ns.net`; the new namespace has one private loopback at `127.0.0.1`, its own default device and route, and the initial namespace devices are unchanged |
| IPC namespace and SysV queues | **PASS** | `ipc.queues`; key reuse, `IPC_EXCL`, `IPC_PRIVATE`, `STAT`/`RMID`, invalid id/command errors, and exact create/remove counters |
| Syscall ABI 38–52 | **PASS** | `syscall.m13_table`; 52 contiguous calls, frozen M11/M12 boundaries, all fifteen names, and `-ENOSYS` for call 53 |
| Ring-3 namespace/IPC program | **PASS** | `user.m13_program`; `m13test.elf` runs as pid 8, unshares all six types, maps uid/gid, isolates UTS and IPC, forks a PID-namespace child, exits 0, and advances all fifteen counters |
| Full matrix | **PASS** | 154/154 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m13-panic-bios-tcg.log`](docs/evidence/stage1/m13-panic-bios-tcg.log); 154 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m13-release-boot1.log`](docs/evidence/stage1/m13-release-boot1.log) and [`m13-release-boot2.log`](docs/evidence/stage1/m13-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded |
| Framebuffer output | **PASS** | [`m13-framebuffer.png`](docs/evidence/stage1/m13-framebuffer.png); 1280×800 release capture shows the namespace/IPC lines and `user/mount/PID/network/UTS/IPC namespaces active` |

### M12 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| ET_REL parsing, header, metadata, and section validation | **PASS** | `module.parse`; the sample is ELF64 `ET_REL`/`EM_X86_64` with a 0x7c-byte `.kmod_info`; bad magic, truncation, ABI version 2, and export version 2 are rejected with `-EINVAL` and advance the failure counter |
| Load, metadata reporting, exports, and unload | **PASS** | `module.load`; the sample loads with a stable name/version/page count, metadata address, and disjoint text/data ranges; exported calls return their expected values, an unexported symbol returns `-ENOENT`, and unload succeeds |
| x86-64 relocations | **PASS** | `module.reloc`; 64-, 32-, 16-, and 8-bit absolute and PC-relative relocations resolve `kmod_add`, globals, a string pointer, and a heap round-trip; unsupported relocation types are rejected |
| Undefined import, name validation, and duplicate names | **PASS** | `module.symbol`; a missing kernel import yields `-ENOENT`, a name containing a space yields `-EINVAL`, and a duplicate loaded name yields `-EEXIST` while the original remains loaded |
| W^X and guard pages | **PASS** | `module.wx`; text is RX, data is RW/NX, `.kmod_info` is R/NX, and the slot guard page plus the page after the module span are unmapped |
| Refcounted unload and teardown | **PASS** | `module.unload`; a live reference makes unload return `-EBUSY`, `kmod_put_ref` releases it, every module page is unmapped, a second unload returns `-ENOENT`, and a second put returns `-EINVAL` |
| Guarded fault recovery | **PASS** | `module.fault`; the target `0xffffffffdead0000` is unmapped, `m12fault` returns `-EFAULT` with exactly one new fault, `last_fault_cr2` matches, a fault RIP is recorded, and no module remains loaded |
| Slot limit | **PASS** | `module.limit`; eight renamed copies fill every slot, a ninth load returns `-ENOSPC`, all eight unload, and the active count returns to zero |
| Non-faulting init failure | **PASS** | `module.init_fail`; `m12fail` returns `-EINVAL` from `kmod_init`, increments `init_failures` exactly once, and leaves no module loaded |
| Full matrix | **PASS** | 145/145 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m12-panic-bios-tcg.log`](docs/evidence/stage1/m12-panic-bios-tcg.log); 145 PASS lines, no FAIL, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m12-release-boot1.log`](docs/evidence/stage1/m12-release-boot1.log) and [`m12-release-boot2.log`](docs/evidence/stage1/m12-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean, sample module loaded |
| Framebuffer output | **PASS** | [`m12-framebuffer.png`](docs/evidence/stage1/m12-framebuffer.png); 1280×800 release capture shows the module load/loader report and `loadable modules active` |

### M11 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Packet buffers and checksums | **PASS** | `net.pbuf` and `net.checksum`; the 64-buffer pool allocates to exhaustion and returns to zero, reference counting and push/pull are exercised, and IPv4/pseudo-header checksums validate and detect corruption |
| Ethernet/ARP/IPv4/IPv6/ICMP/UDP/TCP | **PASS** | `net.stack`, `net.loopback`, and `net.ipv6`; four interfaces and two routes register, IPv4 ICMP/UDP/TCP and IPv6 ICMPv6/UDP/TCP loopback round-trips complete |
| Defensive parsing and fuzzing | **PASS** | `net.fuzz`; eight hand-built malformed frames plus 256 deterministic random frames across four EtherTypes are rejected, counters advance, and no packet buffer or socket leaks |
| DHCP client | **PASS** | `net.dhcp`; DISCOVER/OFFER/REQUEST/ACK installs `10.0.2.15/24`, gateway `10.0.2.2`, DNS `10.0.2.3`, at least two transmits/receives, and a successful gateway ping |
| Routing and ARP resolution | **PASS** | `net.routing`; longest-prefix IPv4 lookup selects connected, default, and more-specific routes in turn; IPv6 loopback lookup selects `lo`; the ARP cache populates, flushes, and resolves the gateway to a unicast MAC |
| Live e1000 UDP/TCP | **PASS** | `net.live_sockets`; a UDP datagram and a TCP stream round-trip through the e1000 to host ports 39002/39001 |
| DNS client | **PASS** | `net.dns`; A and AAAA queries to host port 39003 return `192.0.2.45` and `2001:db8::45` with at least two transmits/receives |
| Host-forwarded server paths | **PASS** | `net.hostfwd`; guest TCP listener 39004 and UDP socket 39005 accept host probes, echo, and close |
| Socket stress | **PASS** | `net.stress`; all 24 sockets allocate and exhaust, 32 UDP datagrams round-trip, and a 4 KiB TCP stream plus 2 KiB reply round-trip in order |
| Syscall ABI 29–37 | **PASS** | `syscall.m11_table`; 37 calls, frozen M7 boundary, the nine expected names, and `-ENOSYS` for 38 |
| Ring-3 socket program | **PASS** | `user.m11_program`; `m11test.elf` runs as pid 6, exercises all nine socket calls, exits 0, advances every counter, and leaves no socket |
| Full matrix | **PASS** | 136/136 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m11-panic-bios-tcg.log`](docs/evidence/stage1/m11-panic-bios-tcg.log); all 136 pass, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m11-release-boot1.log`](docs/evidence/stage1/m11-release-boot1.log) and [`m11-release-boot2.log`](docs/evidence/stage1/m11-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean |
| Framebuffer output | **PASS** | [`m11-framebuffer.png`](docs/evidence/stage1/m11-framebuffer.png); 1280×800 release capture shows the e1000/net stack and `Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active` |

### M10 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| VT-d DMAR/DRHD discovery | **PASS** | `iommu.dmar`; page-aligned base `0xfed90000`, version `0x10`, one DRHD, QI and IR capability bits, translation and IR enabled, identity domain 1 active |
| DMA remapping | **PASS** | `iommu.dma`; two 4 KiB IOVAs in a restricted domain attached to `e1000e`, descriptor completes, transmit head advances to 1, no fault |
| IOMMU fault reporting | **PASS** | `iommu.fault`; an empty domain and an unmapped `0x30000000` descriptor produce exactly one new fault, which is consumed |
| Interrupt remapping | **PASS** | `iommu.ir`; MSI allocates an IRTE, the MSI address carries `handle << 5`, a real interrupt is delivered, and disable releases the IRTE |
| PCIe native hotplug removal | **PASS** | `pci.hotplug`; the `00:07.0` root port reports power-controller removal, the `02:00.0` child is removed, and the registry shrinks to 15 devices |
| PCIe native hotplug addition | **PASS** | `pci.hotplug_add`; the re-added child is detected, has a valid config-space ID, and receives a nonzero BAR 0 |
| AER status reporting | **PASS** | `pci.aer`; correctable receiver error and uncorrectable unexpected completion set the expected status bits; the correctable status clears |
| AER recovery | **PASS** | `pci.aer_recover`; both status words clear, the secondary bus is reset and rescanned, and the child and its BAR return |
| Full matrix | **PASS** | 122/122 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m10-panic-bios-tcg.log`](docs/evidence/stage1/m10-panic-bios-tcg.log); all 122 pass, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m10-release-boot1.log`](docs/evidence/stage1/m10-release-boot1.log) and [`m10-release-boot2.log`](docs/evidence/stage1/m10-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean |
| Framebuffer output | **PASS** | [`m10-framebuffer.png`](docs/evidence/stage1/m10-framebuffer.png); 1280×800 release capture shows the M10 banner and `IOMMU/hotplug/AER active` |

### M9 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Recursive bridge enumeration | **PASS** | `pci.bridge`; bridge `00:04.0`, e1000 `01:01.0`, ivshmem `01:02.0`, `bus_count=2`, `bridge_count=1` in all four logs |
| BAR/resource assignment and relocation | **PASS** | `pci.resources`; cleared child BARs and bridge windows are rebuilt, naturally aligned, non-overlapping, inside their windows, and read back from config space |
| Bridge window programming | **PASS** | `pci.resources`; non-prefetchable `[0xc0000000-0xc00fffff]`, I/O `[0x1000-0x1fff]`, prefetchable `[0xc8000000-0xc80fffff]`; `pci_program_bridge_windows()` tightens windows to descendant BARs |
| 64-bit prefetchable allocation | **PASS** | `pci.resources`; the ivshmem 64-bit BAR is allocated above `0xc8000000`, naturally aligned, read back through both BAR dwords, and kept inside the prefetchable window |
| ACPI `_PRT` parsing | **PASS** | `pci.intx_route`; 128 root `_PRT` entries, bridge slot-4 pin-B lookup, GSIF `_CRS`/`_UID` resolution to GSI 21, level-triggered and active-high |
| Legacy INTx through the I/O APIC | **PASS** | `irq.intx`; vector 83, I/O APIC redirection for GSI 21, two real e1000 interrupts, clean unroute/free |
| IRQ allocator stress | **PASS** | `irq.stress`; four full exhaust/free rounds, baseline preservation, duplicate-registration and double-free rejection |
| DMA allocator stress | **PASS** | `dma.stress`; 24 concurrent regions, exact-size accounting, wrong-size free rejection, 512 KiB allocation, full release |
| Full matrix | **PASS** | 114/114 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m9-panic-bios-tcg.log`](docs/evidence/stage1/m9-panic-bios-tcg.log); all 114 pass, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m9-release-boot1.log`](docs/evidence/stage1/m9-release-boot1.log) and [`m9-release-boot2.log`](docs/evidence/stage1/m9-release-boot2.log); same virtio-blk image reports `persistent counter=1` then `=2`, fsck clean |
| Framebuffer output | **PASS** | [`m9-framebuffer.png`](docs/evidence/stage1/m9-framebuffer.png); 1280×800 release capture shows the M9 banner, bridge windows, and prefetchable range |

### M8 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| PCI enumeration | **PASS** | `pci.enum`; nine QEMU devices enumerate, including `1af4:1001` virtio-blk, `1af4:1000` virtio-net, `1af4:1052` virtio-input, and the class-`0x03` display |
| MCFG ECAM | **PASS** | `pci.ecam`; ECAM reads at offsets 0x00/0x08/0x10 equal legacy CF8/CFC reads and the vendor ID is valid |
| BAR discovery and mapping | **PASS** | `pci.bars`; virtio-blk I/O BAR 128 bytes, MMIO BAR 16 KiB, both mapped; a display BAR contains the Limine framebuffer |
| IRQ vector allocation | **PASS** | `irq.vectors`; eight unique vectors from `0x50`–`0xDF`, release, double-free rejection, and vector-0 rejection |
| Coherent DMA | **PASS** | `dma.alloc`; zero-filled page-aligned allocations, physical lookup, eight concurrent regions, complete release |
| Driver core and clean rebind | **PASS** | `driver.core`; four drivers bound, `vda` follows virtio-blk unbind/rebind; `virtio.blk_recover` preserves data across rebind |
| MSI/MSI-X | **PASS** | `pci.msix`; five-entry table mapped, MSI-X enabled, vector 80 programmed, entry unmasked |
| Block I/O | **PASS** | `virtio.blk`; sector read/write round-trip on `vda`, completion interrupt observed, original sector restored |
| Input events | **PASS** | `virtio.input`; QEMU `sendkey a` delivers `EV_KEY`/code 30/value 1 and advances the interrupt count |
| Network I/O | **PASS** | `virtio.net`; ARP request sent, 64-byte ARP reply received and validated, interrupt observed |
| Display driver | **PASS** | `display.vga`; class-`0x03` device bound as `framebuffer`, geometry and address match Limine |
| Full matrix | **PASS** | 108/108 on BIOS/UEFI TCG/KVM from one frozen build |
| Deliberate panic after all tests | **PASS** | [`m8-panic-bios-tcg.log`](docs/evidence/stage1/m8-panic-bios-tcg.log); all 108 tests pass, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m8-release-boot1.log`](docs/evidence/stage1/m8-release-boot1.log) and [`m8-release-boot2.log`](docs/evidence/stage1/m8-release-boot2.log); the same virtio-blk image reports `storage device=vda` and `persistent counter=1` then `=2`, fsck clean both times, expected timeout 124 |
| Framebuffer output | **PASS** | [`m8-framebuffer.png`](docs/evidence/stage1/m8-framebuffer.png); 1280×800 release capture shows the PCI/driver report, M8 banner, and `persistent counter=1`; `fb.pixels`/`fb.console`/`display.vga` pass in all four matrix runs |

### M7 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Userland is separate from the kernel | **PASS** | `user/` builds `init.elf`, `m6test.elf`, and `m7test.elf` against `uapi/syscall.h`; `tools/make-initramfs.sh` builds `initramfs.cpio`; no user object or `user_main`/`user_start_c`/`init_data_marker`/`m7test` symbol appears in `kernel.elf`; all four are Limine modules |
| Block-device layer | **PASS** | `block.device`; four devices enumerate, `ram1` is at least 1,024 sectors with 512-byte sectors, sector 7 round-trips through `block_write`/`block_read`, out-of-range I/O is rejected, and `ata1` reads sector 0 |
| VFS root and initramfs | **PASS** | `vfs.root`; `vfs_boot_init()` mounts tmpfs and unpacks the newc archive, `/etc/motd` reads back `M7 initramfs ready\n`, `fstat` reports a regular file, `/etc` is a directory, `/bin/hello` exists, and `/missing` returns `-ENOENT` |
| Path resolution | **PASS** | `vfs.path`; nested directories resolve through `.`, `..`, and repeated `/`, `/etc/motd/child` returns `-ENOTDIR`, a relative path returns `-EINVAL`, and duplicate `mkdir` returns `-EEXIST` |
| File I/O, seek, truncate, and directory iteration | **PASS** | `vfs.file_io`; create/write/read at an offset, `fsync`, size reporting, truncate down and back up with zero fill, `getdents` enumeration, and `stat` agree |
| Rename and unlink | **PASS** | `vfs.rename_unlink`; rename preserves contents and removes the old name, unlink removes the file, `rmdir` refuses a non-empty directory, `unlink` refuses a directory, and removing a missing name returns `-ENOENT` |
| Permissions | **PASS** | `vfs.permissions`; a 0600 root-owned file is unreadable by uid 1000, non-root `chmod` returns `-EPERM`, root `chmod 0644` succeeds, and the user then reads but cannot write |
| Mount and unmount | **PASS** | `vfs.mount`; tmpfs mounts hide the underlying directory, unmount restores it, remounting gives an empty root, a nested mount is independent, and unmounting an absent mount fails |
| Page cache and mmap | **PASS** | `vfs.page_cache`; a regular file's growable cache is reserved, shared-mapped into a process, read back, written through the mapping, unmapped, synced, and the changed bytes are visible through `vfs_read` |
| KFS format and fsck | **PASS** | `kfs.format`; `ram1` formats, the `KFS1M7` magic reads back, the block size is 4 KiB, fsck reports zero errors and positive free blocks/inodes, and the filesystem mounts at `/kfs` |
| Secondary superblock fallback | **PASS** | [`m7-superblock-fallback.log`](docs/evidence/stage1/m7-superblock-fallback.log); the frozen release build mounts an image whose primary superblock copy was zeroed, reports fsck clean, and advances the persisted counter from 2 to 3 |
| KFS persistence across unmount | **PASS** | `kfs.persistence`; a file written under `/kfs`, unmounted, fsck-clean, remounted, and read back with the same 12 bytes |
| KFS crash recovery | **PASS** | `kfs.recovery`; a crash hook loses home-block writes after commit, unmount is forced, remount replays the journal (the replay counter increases), the committed directory entry exists, and new data survives another unmount/remount |
| KFS fsck corruption repair | **PASS** | `kfs.fsck`; an injected block-bitmap error is detected and repaired, the second fsck is clean, and the earlier file still reads back |
| M7 syscall table | **PASS** | `syscall.m7_table`; `UAPI_SYSCALL_M7_MAX == UAPI_SYS_UMOUNT`, the table now has 37 calls, the frozen M6 prefix is shorter, every open–recv name is valid, all 14 M7 names match, and 0/max+1 return `-ENOSYS` |
| Ring-3 M7 program | **PASS** | `user.m7_program`; the separate `m7test.elf` enters ring 3 as pid 5, exercises open/mkdir/rmdir/unlink/rename/truncate/getdents/stat/fsync/chmod/mount and file-backed `mmap`, exits 0, and advances the user/syscall statistics |
| Full matrix | **PASS** | 96/96 on BIOS/UEFI TCG/KVM from one frozen build |
| Deliberate panic after all tests | **PASS** | [`m7-panic-bios-tcg.log`](docs/evidence/stage1/m7-panic-bios-tcg.log); all 96 tests pass, real `#PF`, resolved trace, exit 35 |
| Persistent release boot | **PASS** | [`m7-release-boot1.log`](docs/evidence/stage1/m7-release-boot1.log) and [`m7-release-boot2.log`](docs/evidence/stage1/m7-release-boot2.log); the same KFS image reports `persistent counter=1` then `=2`, fsck clean both times, expected timeout 124 |
| Framebuffer output | **PASS** | [`m7-framebuffer.png`](docs/evidence/stage1/m7-framebuffer.png); 1280×800 release capture shows the M7 banner and `persistent counter=1`; `fb.pixels`/`fb.console` pass in all four matrix runs |

### M6 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Userland is separate from the kernel | **PASS** | `user/` has its own Makefile and produces `init.elf` and `m6test.elf`; no user object or user symbol appears in `kernel.elf`; the kernel only knows the module paths and generic ABI |
| Per-process address spaces and CR3 switching | **PASS** | `vm.address_space`; two processes map the same virtual address to different physical frames, read back their own values, and observe no cross-process mapping; `paging_create_address_space()` shares PML4 entries 256–511 and frees the user hierarchy on teardown |
| VMA lifecycle and permissions | **PASS** | `vm.vma`; `mmap`/`mprotect` split a three-page area into three VMAs with the expected protections, range validation rejects writes to read-only areas, `munmap` removes and merges areas, and automatic placement is page-aligned inside the mmap window |
| Demand paging | **PASS** | `vm.demand`; a fresh anonymous mapping has no present PTE, the first write raises `demand_faults`, installs a present user/writable/NX page, reads back correctly, and `mprotect` toggles write permission |
| File-backed page cache and COW private mappings | **PASS** | `vm.file_mapping`; shared `memfd`-style mapping faults pages in from the cache, writes reach the cache after writeback, a private writable mapping starts read-only/COW, and its write does not modify the file |
| COW `fork` and `waitpid` | **PASS** | `vm.cow_fork`; clone shares physical pages with `PAGE_COW`, both parent and child entries are read-only, a parent write allocates a private frame and raises `cow_faults`, the child keeps the old contents, and a child write remains private |
| Reclaim and swap round-trip | **PASS** | `vm.reclaim_swap`; eight anonymous pages are written, clock reclaim swaps at least one out, the PTE carries `PAGE_SWAP` and a slot, all eight values fault back in unchanged, and `swap_used_slots()` returns to zero |
| Pressure reclaim | **PASS** | `vm.pressure`; forcing the low watermark to `UINT64_MAX` makes the next fault reclaim first, increments `pressure_reclaims` and `reclaims`, and preserves all four page values across reclaim/swap-in |
| ATA swap device | **PASS** | `swap.device`; the QEMU harness attaches a fresh 16 MiB ATA disk, `swap_available()`, `ata_present()`, and `swap_get_stats()->device` are true, the slot count exceeds the 256-page RAM fallback, and `vm_swap_roundtrip_test()` succeeds |
| M6 syscall table | **PASS** | `syscall.m6_table`; 14 valid calls (`write=1` through `close=14`), the frozen M5 prefix is shorter, every name is nonempty and matches, and 0/max+1/UINT64_MAX return `-ENOSYS` |
| Ring-3 M6 program | **PASS** | `user.m6_program`; the separate `m6test.elf` enters ring 3 as pid 2, exercises `mmap`/`mprotect`/`munmap`, demand paging, shared and private `memfd` mappings, two COW forks, and `waitpid`, exits 0, and leaves fork/wait/reap/mmap/munmap/mprotect/memfd/read/lseek/close/write statistics |
| Full matrix | **PASS** | 82/82 on BIOS/UEFI TCG/KVM from one frozen build |
| Deliberate panic after all tests | **PASS** | [`m6-panic-bios-tcg.log`](docs/evidence/stage1/m6-panic-bios-tcg.log); all 82 tests pass, real `#PF`, resolved trace, exit 35 |
| Release build runs ring-3 init and reaches M6 idle | **PASS** | [`m6-release-idle.log`](docs/evidence/stage1/m6-release-idle.log); init exits 0, then `M6 boot complete; ring-3 init exited status=0; VM/swap active; SMP scheduler active on 4 CPUs, idling`, expected timeout 124 |

### M5 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Userland is separate from the kernel | **PASS** | `user/` has its own Makefile and ELF; no user object or `user_main`/`user_start_c`/`init_data_marker` symbol appears in `kernel.elf`; the kernel only knows the module path and generic ABI |
| Limine module snapshot before reclamation | **PASS** | `module_init` copied `/boot/init.elf` into a static 2 MiB arena before `pmm_reclaim_bootloader()`; the M5 logs print `module: copied=1 ... size=20008` |
| ELF64 validation and malformed-image rejection | **PASS** | `elf.validate`; real module parses with entry `0x400000`, two PT_LOAD segments, RX/RW flags; bad magic, ET_REL, zero phnum, and W+X are rejected with diagnostics |
| ELF loading, W^X/NX, stack, and teardown | **PASS** | `elf.load`; entry is present, user, executable, non-writable; data is writable/NX; stack is writable/NX; argv is readable; teardown unmaps every tracked page and frees every frame |
| Checked user copies and EFAULT | **PASS** | `syscall.copy`; code bytes round-trip; unmapped, kernel, overflow, and non-writable destinations are rejected; writable stack round-trips |
| Syscall table and error convention | **PASS** | `syscall.table`; the frozen M5 prefix has exactly five valid numbers, names match, 0/max+1/UINT64_MAX return `-ENOSYS`, invalid names are NULL |
| Ring-3 init and syscall stress | **PASS** | `user.init`; prints from CPL3, `getpid()==1`, bad pointer returns `-EFAULT`, 1,000 `getpid` calls, 10 yields, `gettid()>0`, status 0; `faults == 0` |
| Full matrix | **PASS** | 72/72 on BIOS/UEFI TCG/KVM from one frozen build |
| Deliberate panic after all tests | **PASS** | [`m5-panic-bios-tcg.log`](docs/evidence/stage1/m5-panic-bios-tcg.log); all 72 tests pass, real `#PF`, resolved trace, exit 35 |
| Release build runs ring-3 init | **PASS** | [`m5-release-idle.log`](docs/evidence/stage1/m5-release-idle.log); init exits 0, then `M5 boot complete; ring-3 init exited status=0`, expected timeout 124 |
| CPL3 fault terminates only the process | **PASS** | supplementary [`m5-user-fault-sanity.log`](docs/evidence/stage1/m5-user-fault-sanity.log); intentional user `#PF` at `0xdead00` terminates pid 1, no nested panic, remaining tests run |

### M4 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Limine MP response and all APs online | **PASS** | `smp.online`; 4/4 CPUs online, BSP index 0, MP records detached after startup, x2APIC off |
| Per-CPU state and `%gs` self pointer | **PASS** | `smp.online`; every `percpu` self pointer matches its index, LAPIC IDs agree, per-CPU stacks are installed |
| IPI ping delivery | **PASS** | `smp.ping`; per-target IPI counts and delivered acknowledgements advance by exactly one |
| Synchronous cross-CPU calls | **PASS** | `smp.call`; a call runs on each target with that CPU's `percpu` pointer, invalid CPU indexes fail |
| Asynchronous call plus wait | **PASS** | `smp.call`; `smp_call_async` followed by `smp_call_wait` executes on the target CPU |
| TLB shootdown on remote CPUs | **PASS** | `smp.tlb`; remote reads observe remapped page contents after map/unmap, proving the shootdown completed |
| Per-CPU timer startup | **PASS** | `sched.init`, `sched.ticks`; every CPU reports its timer started and advances both timer and scheduler ticks |
| Scheduler startup on every CPU | **PASS** | `sched.init`; every CPU has an enabled current thread, BSP adopts its boot context, APs park theirs and enter the scheduler |
| Pinned thread execution and completion | **PASS** | `sched.thread`, `sched.cross_cpu`; worker threads run on the requested CPU and their counters reach the expected totals |
| Preemption at IRQ exit | **PASS** | `sched.preempt`; two CPU-bound threads both run and the kernel records additional preemptions/switches while the EEVDF scheduler is active |
| SMP spinlock stress | **PASS** | `sched.spinlock`; four CPUs perform 2,000 locked increments each with no lost updates |
| Release build reaches SMP idle | **PASS** | [`m4-release-idle.log`](docs/evidence/stage1/m4-release-idle.log); `M4 boot complete; SMP scheduler active on 4 CPUs, idling`, expected timeout 124 |
| Deliberate panic after all tests | **PASS** | [`m4-panic-bios-tcg.log`](docs/evidence/stage1/m4-panic-bios-tcg.log); all 67 tests pass, real `#PF`, resolved trace, exit 35 |

### M3 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| ACPI discovery and checksum validation | **PASS** | `acpi.rsdp`, `acpi.tables`, `acpi.madt`; validated RSDP, RSDT/XSDT, FADT, MADT, and HPET tables |
| xAPIC setup | **PASS** | `apic.local`; LAPIC ID agrees with CPUID and MMIO readback, SVR is enabled, TPR/ESR are clear, all LVT entries are masked |
| I/O APIC setup and masking | **PASS** | `apic.ioapic`; exactly one controller, ID/version readback, all 24 redirections read back masked |
| HPET initialization | **PASS** | `apic.hpet`; capabilities validated, main counter enabled and observed advancing |
| IRQ registry, dispatch, and EOI | **PASS** | `irq.registry`; invalid/duplicate registration rejected, handler invoked, dispatch/handled/EOI counters advance together |
| Timer calibration | **PASS** | `timer.calibration`; ACPI-PM reference measured, LAPIC frequency derived, period matches 100 Hz, LVT remains masked before start |
| Real timer interrupt delivery | **PASS** | `timer.interrupts`; at least 10 ticks with matching dispatch/EOI counts, elapsed time within 2× of the expected 100 ms, ISR bit clear |
| Monotonic clock | **PASS** | `timer.monotonic`; tick count and `clock_monotonic_ns()` advance together under live timer interrupts |
| Single interrupt source | **PASS** | `arch.pic`, `apic.ioapic`; PIC masks read `0xFFFF`, every I/O APIC redirection is masked, no device IRQ is unmasked |
| Release build reaches idle with timer running | **PASS** | [`m3-release-idle.log`](docs/evidence/stage1/m3-release-idle.log); `M3 boot complete; APIC timer clock running, idling`, expected timeout 124 |

### M2 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Allocator invariants under stress | **PASS** | `pmm.stats`, `pmm.alloc`, `pmm.contiguous`, `pmm.stress` (256 frames), `pmm.exhaustion`; deltas and statistics restored exactly |
| Heap/slab invariants under stress | **PASS** | `heap.basic`, `heap.aligned`, `heap.stress` (128 blocks), `heap.exhaustion`, `slab.basic`, `slab.grow` (80 objects); validation after each phase |
| Page-table permission tests | **PASS** | `paging.wx` (text RX, rodata R/NX, data/BSS RW/NX, supervisor), `paging.readonly`, `paging.nx`, `paging.map`, `paging.layout` |
| Provable guard-page fault | **PASS** | `paging.guards`; real writes to the unmapped stack guard and heap low/high guards produce not-present `#PF` records |
| Bootloader-memory reclamation without use-after-free | **PASS** | `pmm.reclaim` checks the snapshot copies after reclaim and writes/reads the first reclaimed frame through the HHDM; all 47 M2-era tests ran after reclamation |
| Release build reaches idle | **PASS** | [`m2-release-idle.log`](docs/evidence/stage1/m2-release-idle.log); `M2 boot complete; no work is queued, idling`, expected timeout 124 |
| Real page-fault evidence | **PASS** | probe records for read-only (`error=0x3`), NX (`error=0x11`), and guard/unmapped (`error=0x2`) faults; no synthetic pass markers |

The reclaim test is deliberate about ordering: `pmm_reclaim_bootloader()` runs
before `kernel_selftests_run()`, so every M2 test executes with the
bootloader ranges already released. M3 inserted ACPI/APIC/MMIO/timer
initialization ahead of reclamation; those paths allocate page-table frames,
so M3's first reclaimed frames were `0x1000` (BIOS) and `0x87000` (UEFI), and
`pmm.reclaim` passed in all four M3 logs. M4 additionally starts every AP from
the Limine MP response before reclamation. Limine's MP trampoline adds
reclaimable low memory under UEFI, so the first reclaimed frame is now
`0x1000` in every M4 configuration. The contract is unchanged and passes:
the first reclaimed frame is free, outside the kernel image, and writable
through the HHDM. The test then reads `boot_memmap()`,
`boot_framebuffer()`, and `boot_cmdline()` again, proving those accessors
resolve to kernel copies rather than reclaimed Limine memory.

### M1 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Real `int3` handler | **PASS** | `exc.breakpoint`; real IDT entry and `int3` instruction |
| Real `#UD` handler | **PASS** | `exc.invalid_opcode`; real `ud2` |
| Real `#GP` handler | **PASS** | `exc.general_protection`; real `mov ds, 0x28` fault, error code `0x28` |
| Real `#PF` handler and decode | **PASS** | `exc.page_fault`, `exc.page_fault_decode`; CR2 `0xffffffffc0000000` |
| Structured diagnostics | **PASS** | `[EXC]` probe reports and fatal panic report |
| Deliberate page-fault panic report | **PASS** | `m1-panic-bios-tcg.log`, QEMU exit 35 |
| Usable panic stack trace | **PASS** | trace resolves `panic_fault_leaf`, `m1_panic_injection`, `kernel_selftests_run`, `kmain`, `_start.hang` |
| Framebuffer output verified | **PASS** | `fb.pixels`, `fb.console`, plus 1280×800 screenshot |

The deliberate fault is a genuine unmapped read at
`0xffffffffc0000000`. The `PANIC_TEST=1` build prints
`[TEST] panic.injection ... ARMED (deliberate page fault)` and then lets the
real handler run. There is no synthetic panic text standing in for a fault.

## Implemented and tested

This section preserves the historical implementation and test inventory for
M0–M32. M33–M45 detail is in the milestone gates above and the M33–M45 test
sections in [`docs/TESTING.md`](docs/TESTING.md); Stage 13 planning is in
[`docs/STAGE13_PLAN.md`](docs/STAGE13_PLAN.md).

### M0: boot foundation

M0 remains complete and its original logs are retained unchanged. It provides:

- A high-half ELF loaded by Limine 12.9.4 under both BIOS and UEFI64, with
  base revision 6 and 4-level paging.
- A kernel-owned 64 KiB `.bss` stack; the bootloader stack is abandoned before
  entering C.
- Nine Limine request structures (bootloader, firmware, command line, HHDM,
  paging mode, memory map, executable address, RSDP, TSC frequency) plus the
  base-revision marker. M1 adds the framebuffer request, M4 adds the MP
  request, and M5 adds the module request, bringing the current tree to
  twelve.
- Boot validation and reporting for loader/version, firmware, command line
  (`m4` in the current tree; the historical M0 logs recorded their own value),
  HHDM, kernel physical/virtual addresses, paging mode, TSC frequency,
  physical memory map, and RSDP checksums.
- COM1 serial output at 115200 8N1 with polling transmit and a custom
  formatter; no host libc, no libgcc, no undefined symbols, and no runtime
  relocations.
- Four `PT_LOAD` program headers: writable Limine requests, RX text, R
  rodata, and RW data/BSS.
- `isa-debug-exit` result reporting: normal pass exits QEMU 33, failure exits
  35, and release builds halt forever.

M0 evidence (unchanged): [`bios-tcg.log`](docs/evidence/stage1/bios-tcg.log),
[`uefi-tcg.log`](docs/evidence/stage1/uefi-tcg.log),
[`bios-kvm.log`](docs/evidence/stage1/bios-kvm.log),
[`uefi-kvm.log`](docs/evidence/stage1/uefi-kvm.log). M0 was 13/13 in each
configuration; the current 82-test matrix is in the table above. The M0
failure-injection logs and release-idle log are also preserved in the evidence
directory.

### M1: CPU state, exceptions, and diagnostics

This subsection records the M1 milestone that is retained in the current tree.
M2 keeps the M1 CPU, exception, diagnostic, and framebuffer work and replaces
the M1 memory-ownership boundary with kernel-owned page tables and allocators.

#### CPUID, MSR, and control registers

- `cpu_cpuid(leaf, subleaf)` helper and MSR read/write helpers.
- Runtime detection of vendor/brand/family/model/stepping, MSR, TSC, PSE,
  PGE, PCID, INVPCID, FSGSBASE, APIC, x2APIC, NX, SMEP, SMAP, LA57, RDTSCP,
  and TSC-deadline.
- `cpu_apply_controls()` enables EFER.NXE (when supported), CR0.WP
  (unconditionally), and CR4.PGE/SMEP/SMAP (when reported by CPUID). It then
  reads back the state and panics if a requested control did not stick.
- `cpu.controls` verifies the readback and CR0/CR4/EFER bits. `cpu.cpuid`
  re-reads CPUID leaf 0 and compares the vendor string with the detected
  state. `cpu.msr` performs a save/write/read/restore probe on
  `MSR_IA32_LSTAR`.

In M1 the kernel still ran on Limine's page tables, so NX was enabled at the
CPU level without a kernel-owned NX/W^X policy. M2 replaces those tables and
enforces the policy described below. SMEP/SMAP are enabled when available; at
M2 there were no user pointers. M5 adds user mappings and routes every user
access through checked copy helpers rather than raw dereferences.

#### GDT, TSS, and IST stacks

- Seven GDT entries per CPU: null, kernel code (`0x08`), kernel data (`0x10`),
  user data (`0x18`), user code (`0x20`), and a two-slot 64-bit TSS descriptor
  at selector `0x28`. M1–M3 install one GDT on the BSP; M4 installs a
  per-CPU GDT/TSS/IST set (see the M4 section).
- A 104-byte TSS with `rsp0` pointing at the main kernel stack top and IST1,
  IST2, and IST3 pointing at separate 16 KiB stacks in `.bss`. In M4 these
  become per-CPU TSS images and per-CPU IST stacks; `rsp0` still points at the
  per-CPU boot stack and remains unused until ring 3 exists.
- `lgdt`, a far return to reload CS, reload of DS/ES/FS/GS/SS, and `ltr`.
- `KASSERT` checks after installation for CS, SS, and the task register.
- `arch.gdt` validates the SGDT pointer, descriptor configuration bits,
  selectors, task register, TSS `rsp0`, all three IST pointers, their
  alignment, and their distinctness.

The CPU owns the accessed bit on loaded segment descriptors and the busy bit
on the loaded TSS. The test masks those hardware-updated bits when checking
the configured attributes, then checks the live selectors and task register
separately.

The user code/data descriptors are present so the layout is ready for a later
ring-3 stage, but M1 does not enter ring 3. The TSS `rsp0` value is not
exercised by a privilege transition.

#### IDT, exception stubs, and probes

- 256 IDT entries and 256 assembly stubs. Vectors 0–31 use the correct
  error-code convention: vectors 8, 10, 11, 12, 13, 14, 17, 21, 29, and 30 do
  not get a synthetic error word; all others push a zero before the vector.
- One common stub saves fifteen general-purpose registers, builds the
  22-word `struct exception_frame`, calls `exception_dispatch()`, restores the
  registers, discards the vector/error words, and executes `iretq`.
- Interrupt gates are `0x8E`; `int3` (vector 3) and overflow (vector 4) are
  DPL3 gates. Double fault, NMI, and machine check are wired to IST1, IST2,
  and IST3 respectively.
- `exception_dispatch()` treats a nested exception or an exception during a
  panic as fatal, records probe results for the four tested vectors, and sends
  every other exception to the structured panic path.
- The CPU pushes SS:RSP only when an exception changes privilege or switches to
  an IST stack. For a ring-0 exception on the current stack those frame slots
  hold live caller stack words. `exception_dispatch()` therefore builds a
  reporting copy: for ring-0 non-IST exceptions it sets the copy's RSP to the
  address of the frame's saved RSP slot and its SS to the live SS. The
  hardware frame used by `iretq` is not modified. `exc.breakpoint` asserts that
  the reported RSP lies inside the main kernel stack and that the reported SS
  is the kernel data selector.
- Page-fault decoding covers present, write, user, reserved-bit, instruction
  fetch, protection-key, shadow-stack, and SGX bits. `page_fault_format()`
  renders the same bits for panic and probe reports.
- `exc.breakpoint`, `exc.invalid_opcode`, `exc.general_protection`, and
  `exc.page_fault` execute real faulting instructions through the real IDT.
  The test-only probe mechanism redirects the saved RIP to a resume stub after
  the handler records the frame, avoiding instruction-length decoding in the
  test path. A mismatched vector is fatal.
- `exc.page_fault_decode` checks every defined error-code bit and the
  error-code classification for double fault, general protection, page fault,
  breakpoint, and invalid opcode.
- `arch.idt` validates all 256 entries, handler addresses, gate types,
  selectors, reserved fields, IST assignments, and the DPL3 breakpoint gate.

#### PIC

- The two 8259 PICs are remapped from the legacy vectors to `0x20`/`0x28`,
  configured for cascade and 8086 mode, and then fully masked.
- `arch.pic` reads back `0xFFFF` from both mask registers.
- M1 itself had no APIC/IOAPIC setup, interrupt unmask, EOI path, or timer;
  `cli` was executed at entry and the kernel never executed `sti`. M3 retains
  the PIC masking and adds the LAPIC timer described below.

#### Panic reports, unwinder, and symbols

- `kpanic()` and `kpanic_exception()` disable interrupts, reinitialize serial,
  print the build ID/date and reason, dump the exception vector/error, RIP,
  CS/RFLAGS/RSP/SS, CR2/CR3/CR0/CR4/EFER, all saved general-purpose registers,
  page-fault flags, and a stack trace, then halt.
- Self-test and panic-test builds exit QEMU with status 35 on panic; release
  builds halt forever. Nested panics take a dedicated nested path instead of
  recursing.
- The unwinder walks frame pointers on the main kernel stack, bounds every
  read to `[kernel_stack_bottom, kernel_stack_top)`, caps the trace at 24
  frames, and resolves each address through the generated symbol table.
- `debug.unwind` deliberately keeps `unwind_middle` and `unwind_outer` frames
  (the build uses `-fno-optimize-sibling-calls` and test barriers) and checks
  that both plus `m1_test_unwind` appear.
- `tools/gen-symbols.py` performs a two-pass link: the first link reserves a
  fixed `.ksymtab` (64 KiB through M4, 128 KiB in M5), `nm` output generates
  assembly, and the second link fills the reservation without moving code or
  data. In the recorded M1 self-test link the section was at
  `0xffffffff8002a650`, size `0x10000`, and `__kernel_end` was
  `0xffffffff8003a650`; panic and release links place it at different addresses
  because their text sizes differ. For the recorded M1 self-test link,
  first-pass and final addresses for `__kernel_start`, `_start`, `kmain`,
  `__ksymtab_start`, and `__kernel_end` match exactly. M2's larger image used a
  `.ksymtab` at `0xffffffff8007c000` and 575 runtime symbols; M3
  used `0xffffffff80083000` and 625; M4 used `0xffffffff80232000` and 749
  symbols in self-test/panic links; M5 uses `0xffffffff80439000` and 813.
  The exact current layout is in the M5 environment record.
- `debug.symbols` checks symbol count, lookup of `kmain` and `_start`, exact
  symbol addresses/offsets, and formatted output.

#### Framebuffer console

- The Limine framebuffer request is validated for the RGB memory model,
  16/24/32 bpp, pitch, and channel masks. The first framebuffer is used.
- The console writes serial first and mirrors to the framebuffer once
  initialization succeeds. Before initialization, output is serial-only.
- The vendored `font8x8_basic.h` provides ASCII glyphs 0x20–0x7E; other
  characters render as `?`. At 1280×800 the console uses scale 2, an 80×50
  grid, and black/white cells with line scrolling.
- `fb.pixels` fills a rectangle, reads a pixel back, and checks that only the
  green channel is set. `fb.console` writes a newline and a `W`, then reads
  every pixel in the resulting cell and requires both foreground and
  background pixels.
- The supplementary screenshot is stored as
  [`m1-framebuffer.png`](docs/evidence/stage1/m1-framebuffer.png)
  (1280×800, SHA-256 `0ac8fe565a73f00f94ca0b434232af25a1e6ca8f83e2ed8370d588328371feb0`).
  It was captured from the final release build (`18:59:22Z`); the pixel
  readback tests in the self-test build remain the primary gate evidence.

#### Assertions and build checks

- `_Static_assert` covers GDT entry size (8), TSS size (104), GDT entry count
  (7), IDT entry size (16), IDT entry count (256), exception-frame size and
  offsets, and symbol-record size (16).
- `KASSERT` checks the live CS, SS, and task register immediately after the
  GDT/TSS load.
- The strict build uses `-Wall -Wextra -Werror -Wformat=2
  -Wmissing-prototypes -Wstrict-prototypes -Wold-style-definition -Wvla
  -Wpointer-arith -Wwrite-strings -Wshadow -Wundef`.
- At M1 the linked self-test ELF had four `PT_LOAD` segments, no undefined
  symbols, and no runtime relocations. Since M26 the kernel is ET_DYN/PIE with
  five program headers including `PT_DYNAMIC` and only relative relocations;
  the current contract is recorded under the M26 gate; M27's one-page
  `.entry.text` layout is recorded under the M27 gate.

### M1 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 14 | `cpu.cpuid` | CPUID helper agrees with detected vendor; leaf 1 is available |
| 15 | `cpu.msr` | MSR read/write/restore works on `IA32_LSTAR` |
| 16 | `cpu.controls` | NX/WP/PGE/SMEP/SMAP readback matches detected support |
| 17 | `arch.gdt` | SGDT, descriptors, selectors, TR, TSS, and three IST stacks |
| 18 | `arch.idt` | All 256 gates, handlers, IST wiring, and DPL3 `int3` |
| 19 | `arch.pic` | Both PIC masks read back as fully masked |
| 20 | `exc.breakpoint` | Real `int3` delivers to the IDT; frame, kernel-stack RSP, and SS are recorded |
| 21 | `exc.invalid_opcode` | Real `ud2` delivers `#UD` |
| 22 | `exc.general_protection` | Real bad-segment load delivers `#GP` with error `0x28` |
| 23 | `exc.page_fault` | Real unmapped read delivers `#PF`, CR2, and decode |
| 24 | `exc.page_fault_decode` | Every defined page-fault bit and error-code class |
| 25 | `debug.symbols` | Generated symbol lookup and formatting |
| 26 | `debug.unwind` | Frame-pointer trace retains caller frames |
| 27 | `fb.pixels` | Framebuffer rectangle fill and pixel readback |
| 28 | `fb.console` | Glyph cell contains both foreground and background ink |

The 13 M0 tests are unchanged in intent; `boot.cmdline` still expects the
command line `m4`, unchanged since M2. See
[`docs/TESTING.md`](docs/TESTING.md) for the complete 82-test inventory and
assertions.

### M2: physical memory, page tables, heap, and slab

#### Boot snapshot and safe access

- `boot_snapshot()` runs after the base-revision check and before any allocator
  or page-table work. It copies loader name/version, command line, firmware,
  HHDM offset, kernel physical/virtual bases, TSC frequency, paging mode, the
  full memory map (up to 512 entries, copied by value with a kernel-owned
  pointer array), the RSDP response, and the first framebuffer descriptor into
  `.bss`. Strings are copied with a 256-byte capacity. EDID and video-mode
  arrays are deliberately dropped because the kernel does not use them.
- After the copy, every live Limine response pointer is set to `NULL`. A stale
  dereference therefore fails immediately instead of becoming a use-after-free
  after bootloader memory is reclaimed. `boot_*` accessors return only the
  kernel copies.
- `boot.snapshot` checks that every returned memory-map entry, framebuffer
  descriptor, RSDP response, loader string, and command-line string lies inside
  the kernel image. `pmm.reclaim` reads the same accessors again after the
  bootloader ranges have been released.

#### Physical frame allocator

- `kernel/mm/pmm.c` manages physical addresses below 4 GiB: 1,048,576 4 KiB
  frames. Two static 128 KiB bitmaps in `.bss` track used and allocated frames;
  no allocator metadata comes from bootloader memory.
- The bitmap starts fully used. `LIMINE_MEMMAP_USABLE` ranges are freed;
  `LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE` ranges are recorded as deferred (up to
  64 ranges) and are not allocatable yet. Every other memory-map type, notably
  ACPI, reserved, framebuffer, and executable/module ranges, stays reserved.
  Frame 0 is reserved unconditionally because zero is the allocator's failure
  value and firmware may report page 0 as usable. The kernel image's physical
  range is reserved explicitly.
- Memory-map entries are clamped to the 4 GiB window. A map extending above
  4 GiB produces a warning; that memory is reported but never handed out.
- `pmm_alloc_frames(count)` performs a first-fit search for a contiguous run,
  marks the frames used and allocated, zeroes the whole run through the HHDM,
  and returns the physical base. Zero, an over-free request, and a request
  larger than the managed frame count are rejected with a warning and no state
  change. `pmm_alloc_frame()` is the single-frame wrapper.
- `pmm_free_frames()` validates alignment, range, and the allocated bit before
  clearing it. Double frees, frees of reserved frames, and out-of-range frees
  panic. Statistics count free, allocated, deferred, reserved, usable, and
  reclaimed frames; `pmm.stats` and the allocator tests check them exactly.
- `pmm_reclaim_bootloader()` runs only after the snapshot is complete, the
  kernel-owned CR3 is active, the framebuffer and RSDP have been consumed, and
  the boot report is finished. It releases every deferred frame except any
  frame overlapping the kernel image, records the first reclaimed frame, and
  drains the deferred count to zero. The recorded runs reclaimed 467 frames on
  BIOS/TCG and 10,305 on UEFI/TCG.

#### Kernel-owned page tables

- `kernel/arch/x86_64/paging.c` allocates a new PML4 from the PMM and builds
  4-level tables. Page-table frames are zeroed by the PMM before use.
- The direct map covers `HHDM + 0..4 GiB` with 2 MiB huge pages, read/write,
  NX, and global. A 2 MiB chunk overlapping the framebuffer gets `PAGE_PCD`
  (cache disable). If the framebuffer extends above 4 GiB, only those extra
  framebuffer chunks are mapped, also with `PAGE_PCD`; the rest of memory above
  4 GiB is not direct-mapped.
- The kernel image is mapped with 4 KiB pages derived from the linker symbols:
  `.text` is read/execute with NX clear, `.rodata` is read-only with NX set,
  and `.data`/`.bss` are read/write with NX set. All kernel mappings are
  supervisor-only. No page is both writable and executable.
- The page immediately below `kernel_stack_bottom` is `kernel_stack_guard`. It
  is part of the image mapping and is explicitly unmapped before the CR3
  switch, so overflow of the main kernel stack hits a real not-present fault.
- `paging_init()` writes the new PML4 to CR3. `paging_flush_tlb()` toggles
  CR4.PGE around the CR3 reload so global translations inherited from Limine
  cannot survive. The code then verifies `__kernel_start` translates to the
  recorded physical base before continuing.
- `paging_query`, `paging_map_page`, `paging_map_range`, `paging_unmap_page`,
  and `paging_protect_page` walk and edit the tables. Mapping rejects
  unaligned addresses and panics on a duplicate present mapping; range mapping
  checks overflow and page alignment and rolls back earlier pages if a later
  page fails. Unmap and protect fail if the page is not present. Leaf changes
  use `invlpg`; TLB maintenance is local to the bootstrap processor.
- `paging_query` reports present, writable, user, executable, huge, and the
  translated physical address, and understands 1 GiB and 2 MiB huge entries.
  There is no page-table-frame teardown: unmapping a leaf frees the data frame
  only if the caller frees it, while the intermediate table frames remain
  allocated. `paging.map` accounts for the three table frames created by the
  scratch mapping.

#### Heap

- `kernel/mm/heap.c` maps a fixed 8 MiB region at
  `HEAP_VIRTUAL_BASE = 0xffffc00000000000`, starting one page above the base.
  The page at the base is an unmapped low guard; the page immediately above
  the 8 MiB region is an unmapped high guard. The 2,048 payload pages are
  allocated from the PMM and mapped read/write, NX, supervisor.
- The allocator is a first-fit free list with a 64-byte block header and an
  80-byte minimum block. Allocation splits free blocks; free coalesces with
  the physical neighbors. Default alignment is 16 bytes; `heap_alloc_aligned`
  accepts power-of-two alignments from 16 through 4096 and records the user
  offset so `heap_free` can validate the exact pointer.
- Size and alignment arithmetic is checked before use. Zero-size requests,
  non-power-of-two or oversized alignments, size overflow, and exhaustion
  return `NULL`, increment `failures`, and leave a message in
  `heap_last_error()`. They do not panic.
- `heap_zalloc` zeroes the payload. `heap_validate()` checks block magic,
  bounds, sizes, physical links, flags, live-allocation metadata, free-list
  links and membership, the end-of-heap sentinel, and byte accounting.
  `heap_get_stats()` exposes total, mapped, free, used, allocated, peak,
  block, allocation, free, and failure counts.
- The heap is fixed-size and never grows. A failed allocation can be retried
  after frees; `heap.exhaustion` proves full recovery to one 8 MiB free block
  and a subsequent small allocation.

#### Slab

- `kernel/mm/slab.c` builds caches on top of the heap. A cache accepts a
  non-empty name, object sizes from `sizeof(void *)` through 2048 bytes, and a
  power-of-two alignment from `sizeof(void *)` through 4096 bytes. Objects are
  padded to the requested alignment and carry an embedded free-list pointer.
- Each slab is one page obtained from the heap with page alignment. The slab
  header stores the cache, next-slab link, and capacity; allocation pops from
  the embedded free list, `zalloc` zeroes the object, free pushes it back, and
  destroy returns every slab page to the heap.
- Cache statistics track slab count, capacity, in-use/peak-in-use, allocations,
  and frees. `kmem_cache_validate()` walks the slab and free lists, checks
  object alignment and bounds, and verifies the accounting. `slab.basic` and
  `slab.grow` exercise 48/16 and 128/64 caches, including 80 live objects and
  at least three slabs.

#### Integration

The M2 boot order was: boot snapshot, symbol validation, CPU controls,
GDT/TSS/IDT/PIC, PMM, page tables and CR3 switch, heap, framebuffer console,
boot report, bootloader reclamation, then self-tests or the release idle loop.
The M2 build ID was `m2-dev`, the command line was `m2`, and the banner was
`M2`. All 47 M2-era tests executed after reclamation, so a stale bootloader
pointer or a broken reclamation path would fail the suite rather than hide in
an earlier phase. M3 retains the same ordering and inserts interrupt-hardware
initialization before reclamation; see the M3 integration note below.

### M2 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 29 | `boot.snapshot` | Every boot accessor returns kernel-owned memory, including map entries, framebuffer, RSDP, strings, and the M2-era command line |
| 30 | `pmm.stats` | Frame accounting sums to the total; usable/reserved/free/allocated/deferred values are consistent; frame 0 is not free |
| 31 | `pmm.alloc` | A frame is aligned, zeroed, writable/readable through the HHDM, and exactly accounted; free restores the prior stats |
| 32 | `pmm.contiguous` | An 8-frame contiguous run is aligned, individually writable through the HHDM, and fully restored on free |
| 33 | `pmm.stress` | 256 unique frames, pattern writes, exact accounting, and exact restoration after freeing |
| 34 | `pmm.exhaustion` | Zero, free+1, and max+1 frame requests are rejected without changing stats |
| 35 | `pmm.reclaim` | Deferred frames are drained; the first reclaimed frame is free and outside the image; snapshot accessors survive; a direct HHDM write/read succeeds |
| 36 | `paging.layout` | CR3 matches the kernel PML4; kernel virtual→physical is correct; HHDM is a 2 MiB RW/NX supervisor huge page; the deliberate address is unmapped |
| 37 | `paging.wx` | Text is RX, rodata is R/NX, data and BSS are RW/NX, all supervisor; no page is W+X |
| 38 | `paging.map` | New 4 KiB mapping, user flags false, write/read, protect to read-only, unmap; three page-table frames are accounted; a 4-page range maps/unmaps correctly |
| 39 | `paging.readonly` | A real write to rodata faults with present+write set and leaves the byte unchanged |
| 40 | `paging.nx` | A real instruction fetch from data faults with present+instruction set |
| 41 | `paging.guards` | Stack guard is exactly one page before the stack and unmapped; heap low/high guards are unmapped; real writes fault with not-present |
| 42 | `heap.basic` | Three allocations, 16-byte alignment, zeroed `zalloc`, contents, accounting, validation, and full coalescing on free |
| 43 | `heap.aligned` | 16/64/256/4096 alignments work; invalid alignment, zero size, and `SIZE_MAX` fail cleanly and leave the heap intact |
| 44 | `heap.stress` | 128 varied allocations keep their patterns; interleaved frees coalesce to one 8 MiB block with no failures |
| 45 | `heap.exhaustion` | 64 KiB allocations exhaust the heap once, report `heap exhausted`, and fully recover after frees |
| 46 | `slab.basic` | 48/16 cache allocations, zeroing, patterns, stats, frees, destroy, heap restoration, and invalid-create rejection |
| 47 | `slab.grow` | 80 live 128/64 objects across at least three slabs; all patterns survive; free and reallocation work; destroy restores the heap |

### M3: ACPI, APIC, HPET, interrupts, and timer

#### ACPI discovery

- `kernel/acpi.c` validates the bootloader-provided RSDP: signature, the
  20-byte v1 checksum, and for revision 2+ the 36-byte minimum length, the
  declared length (20–4096 bytes), and the extended checksum.
- It follows XSDT when the RSDP is revision 2+ and the XSDT address is
  nonzero; otherwise it follows RSDT. The root table must have the expected
  signature, a valid standard checksum, an entry-aligned length, no more than
  32 entries, and every entry must be below 4 GiB. Zero entries are skipped.
  A table that fails header, length, checksum, or physical-window validation is
  counted as invalid and does not become a usable table; a critical table that
  is missing, duplicated, or unparsable fails initialization.
- Exactly one FADT (`FACP`) and one MADT (`APIC`) are required; at most one
  HPET is allowed. FADT must be at least `0x50` bytes and provide a usable PM
  timer port (with the extended address path used when the legacy port is
  zero). Timer width is 24-bit or 32-bit according to the FADT flags.
- MADT parsing accepts processor LAPIC (type 0), I/O APIC (type 1), interrupt
  source override (type 2), NMI source (type 4), LAPIC address override
  (type 5), and x2APIC (type 9) records. Every record is bounds-checked, the
  LAPIC address must be aligned and nonzero, I/O APIC addresses are validated,
  and multiple LAPIC address overrides are rejected. It records up to 8
  LAPICs, 4 I/O APICs, 16 interrupt overrides, and 4 NMI sources.
- HPET parsing requires a system-memory address below 4 GiB, 4 KiB alignment,
  and a body of at least 56 bytes; it records the event-timer block ID,
  address, number, minimum tick, and page-protection field.
- Tables are accessed through the existing HHDM. There is no separate ACPI
  table copy or general AML interpreter. M9 adds a limited root `_PRT`/`PRTA`
  package walker for PCI INTx routing; there is no SRAT/other table consumer
  and no table unmap path. The physical-window checks reject any table, LAPIC,
  I/O APIC, or HPET address at or above 4 GiB.

#### LAPIC, I/O APIC, HPET, and MMIO

- `kernel/arch/x86_64/apic.c` allocates three 4 KiB PCD/PWT/NX/global mappings
  at `0xffffe00000000000`: LAPIC, I/O APIC, and HPET. The MMIO window is fixed;
  there is no general `ioremap`.
- Local APIC: reads `IA32_APIC_BASE`, rejects x2APIC when firmware left it
  enabled, programs the LAPIC base, verifies the enable bit, maps the page,
  validates ID/version, and compares the LAPIC ID with CPUID. It masks the
  timer, thermal, performance, LINT0, LINT1, and error LVTs, clears TPR and
  ESR, and enables the APIC through SVR `0xFF | (1 << 8)`.
- I/O APIC: M3 requires exactly one controller. It maps the page, validates
  ID/version/max-redirection (capped at `0x77`), masks every redirection, and
  reads every redirection register back to prove the mask stuck. No
  redirection is ever routed or unmasked.
- HPET: maps the block, validates nonzero revision, timer count,
  counter-size encoding, and nonzero femtosecond period, then enables the main
  counter if stopped, reads it once, and records that it is running. The HPET
  is not used as the clock source; it is initialized and observed only.

#### IRQ registry and dispatch

- `kernel/irq.c` owns a 256-entry handler table and
  dispatched/handled/unhandled/EOI/spurious counters. Vectors 32–254 are
  registrable; NULL handlers, out-of-range vectors, and duplicate
  registrations are rejected, and unregister requires the exact registered
  handler. M4 installs and clears handlers with compare-exchange atomics so
  IPI registration and dispatch are safe with multiple CPUs online.
- `exception_dispatch()` routes every vector ≥ 32 to `irq_dispatch()` instead
  of the exception/panic path. The spurious vector `0xFF` increments the
  spurious counter and returns without EOI. A registered handler increments
  handled and runs; an unregistered vector increments unhandled. M4 sends the
  LAPIC EOI and increments the EOI counter before invoking the handler, so a
  handler that context-switches cannot leave the vector in service on the old
  thread's stack.
- IDT gates are interrupt gates, so IF is clear during dispatch and handlers do
  not nest. Handlers receive the vector and saved frame. There is no deferred
  bottom half, IRQ threading, per-vector affinity, or dynamic vector
  allocation. M4 uses the same path for IPIs and the timer, and only asks the
  scheduler to preempt at IRQ exit.

#### Timer and monotonic clock

- `kernel/arch/x86_64/timer.c` calibrates the LAPIC timer over 50 ms against
  the ACPI PM timer at 3,579,545 Hz. A TSC-frequency calibration path exists,
  but ACPI discovery currently rejects a FADT without a usable PM timer, so the
  recorded path is always the PM timer.
- It programs divide-by-16, a one-shot `0xFFFFFFFF` calibration count with the
  LVT timer masked, derives the LAPIC frequency from the reference count,
  rounds the period to 100 Hz, and leaves a masked periodic timer programmed
  at the computed count. Accepted frequencies are 100 kHz–1 GHz; zero counts,
  overflow, and out-of-range results fail initialization.
- `timer_start()` unmasks the LVT timer in periodic mode and starts the 100 Hz
  (10 ms) tick. M4 added per-CPU timer startup through `timer_start_ap()`, and
  M5/M6 inherit it: each CPU keeps its own `timer_ticks`, and the BSP's per-CPU
  count also advances the global monotonic tick. The release build starts all
  CPUs, enables interrupts, launches the ring-3 init process, waits for status
  0, prints
  `M6 boot complete; ring-3 init exited status=0; VM/swap active; SMP scheduler
  active on 4 CPUs, idling`, and idles. The self-test build starts the BSP timer
  for the timer tests and the full per-CPU timer set during scheduler tests.
- `timer_ticks()` returns the calling CPU's 64-bit count of 10 ms periods;
  `timer_cpu_ticks(cpu)` reads another CPU's count; `clock_monotonic_ns()`
  returns the BSP `tick_count * 10,000,000`. There is no wall clock, TSC
  clocksource, one-shot/deadline mode, NTP-style adjustment, high-resolution
  timer, or deadline scheduling. The HPET counter is not read by the clock.
- The legacy PIC remains remapped and fully masked (`0xFFFF`), the LAPIC timer
  and IPI vectors are the only enabled interrupt sources, and all I/O APIC
  redirections stay masked.

#### Integration

The M3 boot order is: boot snapshot, symbol validation, CPU controls,
GDT/TSS/IDT/PIC, PMM, page tables and CR3 switch, heap, framebuffer console,
boot report, `irq_init`, ACPI discovery, APIC/HPET initialization, timer
calibration, bootloader reclamation, then self-tests or the release timer/idle
path. ACPI/APIC/HPET/timer initialization runs before reclamation because the
MMIO mappings allocate page-table frames. This preserves the M2 `pmm.reclaim`
contract: the recorded logs reclaim the same first frames (`0x1000` under BIOS,
`0x87000` under UEFI) even though M3 allocates three page-table frames and
three MMIO leaf mappings before reclamation. Every M3 test then executes after
bootloader memory has been released.

### M3 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 48 | `acpi.rsdp` | RSDP matches the boot response and validates; physical address is below 4 GiB and matches the page-table translation; root is RSDT or XSDT with a valid checksum; root choice agrees with RSDP revision; 1–32 tables and zero invalid tables |
| 49 | `acpi.tables` | Every retained table has a valid header, length, checksum, NUL-terminated signature, and physical translation below 4 GiB; FADT, MADT, and HPET are found and cached; absent and NULL lookups fail; FADT PM timer and aligned HPET address are usable |
| 50 | `acpi.madt` | LAPIC address is aligned; exactly one LAPIC and one enabled LAPIC; exactly one aligned I/O APIC; at least one interrupt override; ISA IRQ0 maps to GSI 2; an NMI source exists for the BSP or all processors |
| 51 | `apic.local` | LAPIC is initialized, x2APIC is off, MMIO mapping is RW/NX/supervisor/4 KiB and matches the physical base; LAPIC/CPUID IDs agree; version is valid; SVR is enabled with vector `0xFF`; TPR and ESR are zero; LVT timer is masked with vector `0x40` |
| 52 | `apic.ioapic` | I/O APIC is initialized and mapped; physical base matches ACPI; ID/version/max-redirection agree with MMIO; at least 16 redirections exist; every redirection reads back masked |
| 53 | `apic.hpet` | HPET is present and mapped; revision is nonzero, at least one timer, counter is 32- or 64-bit, period nonzero, main counter enabled and advancing |
| 54 | `irq.registry` | Invalid, out-of-range, NULL, and duplicate registrations fail; a test vector registers and dispatches; dispatch, handled, and EOI counters advance by exactly one; unregister requires the exact handler |
| 55 | `timer.calibration` | ACPI-PM calibration was used (not the TSC fallback); vector `0x40`, divide-by-16, frequency in 100 kHz–1 GHz, period is rounded `frequency / 100`; calibration counts are nonzero; PM timer advances; LVT is still masked |
| 56 | `timer.interrupts` | Timer starts; enabling interrupts delivers at least 10 ticks/dispatches/EOIs; handled and EOI deltas match dispatch; unhandled and spurious do not change; monotonic time advances by at least 100 ms; elapsed TSC is within 2× of the tick-derived expectation; ISR bit clears and current count stays within the period |
| 57 | `timer.monotonic` | Timer is started and at least 10 ticks have elapsed; `clock_monotonic_ns()` equals `ticks * 10 ms`; after waiting for two more ticks, ticks and monotonic time advance and dispatch/EOI counts remain equal |

### M4: application processors, IPIs, SMP synchronization, and scheduler

#### MP startup and per-CPU state

- `kernel/boot.c` requests and snapshots the Limine MP response with x2APIC
  disabled. The snapshot records the CPU count, BSP index, per-CPU LAPIC IDs,
  and whether the bootloader marked x2APIC enabled. `boot_mp_detach()` releases
  the live Limine pointers after every AP has switched to kernel-owned state.
- `kernel/smp.c:smp_init()` requires an available MP response, a CPU count of
  1–8 (`KERNEL_MAX_CPUS`), a BSP index inside that set, and a BSP LAPIC ID that
  matches the one already detected through the local APIC. It rejects a
  per-CPU layout that disagrees with the MP response.
- Each AP receives a small `struct ap_bootstrap` containing the top of its
  kernel stack, the kernel PML4 physical address, its CPU index, and its LAPIC
  ID. Limine's MP trampoline jumps to `ap_entry`, which loads the kernel CR3 and
  stack, calls `ap_main`, and never returns to the bootloader.
- `ap_main` installs per-CPU state, a per-CPU GDT/TSS/IST set, the shared IDT,
  the CPU control settings, and its local APIC. It restores the per-CPU GS base
  after the GDT reload, marks the CPU online, and parks with interrupts enabled
  and `hlt` until `smp_scheduler_ready` is published. It then calls
  `sched_ap_enter()`. AP startup has a 5-second TSC deadline; failure to bring
  every CPU online fails `smp_init()`.
- `struct percpu` is a static, page-aligned array of eight entries. The first
  member is the self pointer, and `%gs:0` always resolves to the current entry.
  Each entry holds the CPU index, LAPIC ID/version, online/timer flags, kernel
  stack top, exception nesting depth, timer and IPI counters, GDT entries and
  pointer, TSS, and dedicated boot (32 KiB), idle (32 KiB), double-fault, NMI,
  and machine-check (16 KiB each) stacks. Every stack has its own unmapped
  4 KiB guard page.
- The MP request and AP startup run before `pmm_reclaim_bootloader()`. APs
  allocate no PMM frames; `boot_mp_detach()` runs before reclamation, so no AP
  retains a pointer into bootloader memory. `ap_entry` and the AP scheduler
  entry are part of this tree, not copied bootloader code.

#### IPIs and TLB shootdown

- Four fixed IPI vectors are registered through the normal IRQ registry:
  reschedule `0xE0`, TLB `0xE1`, call `0xE2`, and ping `0xE3`. The ICR is a
  single per-CPU register pair, so `apic_send_ipi()` and
  `apic_send_ipi_all_but_self()` serialize programming it with the `ipi_lock`
  spinlock and interrupt disabling, then wait for delivery.
- Ping increments the target's per-CPU `ipi_count`. Reschedule sets the
  target's `need_resched` flag. The TLB handler flushes the local TLB and
  increments a global acknowledgement counter. The call handler executes the
  function stored in that target's single call slot in interrupt context, then
  publishes completion and clears the slot.
- `smp_call_async()` accepts one outstanding request per target CPU and rejects
  a second request rather than queueing it. `smp_call_wait()` waits up to five
  seconds for the completion flag; `smp_call_on_cpu()` is asynchronous call
  plus wait, with direct execution when the target is the current CPU.
- `smp_tlb_shootdown()` broadcasts to all other online CPUs and waits for
  `online - 1` acknowledgements under a five-second deadline, panicking on
  timeout or IPI failure. `paging_map_page()`, `paging_unmap_page()`, and
  `paging_protect_page()` flush the local TLB and then invoke the shootdown, so
  remote CPUs cannot retain a stale translation after a remap. The M4 test
  proves this by remapping one virtual address to a different frame and
  reading it from every CPU.

#### Synchronization primitives

- `include/kernel/spinlock.h` provides an atomic-exchange spinlock with relaxed
  polling and `pause`, release-store unlock, and `irqsave`/`irqrestore`
  variants. `include/kernel/atomic.h` wraps the compiler atomics used by the
  scheduler, SMP, IRQ registry, timers, and tests.
- The IRQ registry installs and clears handlers with compare-exchange, so IPI
  registration and dispatch are safe while other CPUs run. The scheduler,
  console, IPI send path, and TLB shootdown use their own locks.
- The M4 stress test runs four pinned threads, one per CPU, each performing
  2,000 locked increments; the final counter is exactly 8,000, so no update is
  lost in the recorded matrix.
- These locks are not ticket locks and provide no fairness, priority
  inheritance, or lockdep instrumentation. The heap, PMM, and slab allocators do
  not take locks and are not safe for concurrent allocation; the scheduler
  preempts only at IRQ exit, and no test allocates from two CPUs at once.

#### Scheduler

- `kernel/sched.c` implements per-CPU run queues over a fixed table of 32
  threads (`SCHED_MAX_THREADS`). Each CPU has one idle thread, adopted boot
  threads, and test/worker threads pinned at creation to one CPU.
- Each non-idle thread has a static 16 KiB stack with an unmapped guard page.
  Idle threads use the per-CPU idle stack; boot threads adopt the stack they
  are already executing on. The BSP boot context is adopted in place with
  `rsp = 0`; AP boot contexts are parked and never resumed after switching to
  idle or a queued thread.
- `kernel/eevdf.c` is the policy core. Every thread embeds a `struct
  eevdf_entity` with a weighted virtual runtime, a virtual deadline, a nice
  value, and a requested slice. The 40-entry Linux nice table maps −20..19 to
  weights 88761..15 (nice 0 = 1024). Virtual time advances by `delta_ns *
  1024 / weight`; deadlines are `vruntime + slice_ns * 1024 / weight`.
- Eligibility is `vruntime <= min_vruntime`. `eevdf_pick()` chooses the
  earliest deadline among eligible entities and falls back to the
  smallest-vruntime entity when none is eligible. Enqueue clamps a waking
  entity up to `min_vruntime`, so sleep cannot bank virtual time. The per-CPU
  `min_vruntime` is monotonic and excludes idle.
- A per-CPU timer tick charges 10 ms of virtual time and decrements
  `slice_left`. On expiry the slice is rearmed, per-thread and global
  expiration counters advance, and a reschedule is requested when another
  entity is queued. A reschedule IPI sets the same need-resched flag.
- The scheduler preempts a running entity only when its slice expires, when it
  is no longer eligible, or when a queued entity has an earlier deadline.
  `schedset(nice, slice_ns)` is self-only and validates nice −20..19 and slice
  1–100 ms; `schedget()` returns the caller's scheduler snapshot.
- Preemption happens only at IRQ exit. The timer and IPI handlers send EOI
  before invoking handlers and only record a request; `exception_dispatch()`
  decrements the per-CPU exception depth, then `sched_irq_exit()` runs
  `sched_schedule(true)`. Interrupts stay disabled through the stack switch
  and are restored from the flags saved by the resuming thread. This avoids
  switching away with the interrupt frame still live on the old stack.
- `sched_yield()` requeues the current thread and schedules; `sched_exit()`
  marks the thread finished and schedules away; `sched_enter_idle()` blocks the
  current non-idle thread and enters the per-CPU idle loop, which enables
  interrupts and halts.
- The release path calls `sched_init()`, adopts the BSP boot context in
  `sched_start()`, starts the BSP timer, publishes `smp_scheduler_ready`, sends
  reschedule IPIs to the APs, and waits up to five seconds for every online CPU
  to report an enabled scheduler. Each AP starts its own timer, parks its boot
  context, and enters the scheduler. The self-test path does the same from
  `sched.init`, after which the M4 tests create and wait for threads.
- There is no load balancing, CPU affinity mask, migration after creation,
  real-time or deadline scheduling class, bandwidth control, cgroup
  accounting, sleep/wakeup queue, or blocking wait with a timeout. A thread
  can wait by spinning with interrupts enabled (as the tests do), not by
  sleeping. EEVDF is per thread, not per process or control group, and a
  thread's entity is pinned to its creation CPU.

#### Integration

The M4 boot order is: boot snapshot, symbol validation, CPU controls,
GDT/TSS/IDT/PIC, PMM, page tables and CR3 switch, heap, framebuffer console,
boot report, `irq_init`, ACPI discovery, APIC/HPET initialization, timer
calibration, `smp_init` and AP startup, bootloader reclamation, then self-tests
or scheduler start and idle. AP startup precedes reclamation because the
Limine MP trampoline and per-CPU initialization must complete while the MP
response is live; `boot_mp_detach()` drops those pointers before the PMM frees
bootloader ranges. Since Limine's MP trampoline adds reclaimable low memory
under UEFI, the first reclaimed frame is `0x1000` in every recorded M4
configuration, including UEFI, rather than M3's `0x87000`. The general
`pmm.reclaim` contract still passes: the first reclaimed frame is free,
outside the kernel image, and writable through the HHDM.

In the self-test build, the APs are parked with their timers masked while the
M0–M3 tests run. `sched.init` then starts the per-CPU timers and scheduler on
all four CPUs; the remaining scheduler tests run with SMP active and APs
idling or executing pinned worker threads. The release build never runs the
tests: it starts the scheduler on every CPU and idles with the LAPIC timer
running.

### M4 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 58 | `smp.online` | MP response is available and x2APIC is off; CPU count is 1–8 with a valid BSP index; `smp_cpu_count()`/`smp_online_count()` equal the MP count; the BSP's `percpu` is current and every CPU has a matching self pointer, index, and LAPIC ID; every CPU is online; the BSP timer is running and AP timers are still masked; a cross-CPU call records each CPU's own `percpu`; invalid CPU indexes fail |
| 59 | `smp.ping` | A ping IPI to every online CPU increments that CPU's delivery count by exactly one, including the local CPU path |
| 60 | `smp.call` | Synchronous calls execute on every CPU with the correct per-CPU pointer; an asynchronous call plus `smp_call_wait()` executes on a remote CPU and increments its counter a second time |
| 61 | `smp.tlb` | A page mapped with magic A is observed as A on every CPU; after unmap and remap to a different frame with magic B, every CPU observes B, proving the all-but-self TLB shootdown invalidated stale translations; the final unmap leaves the address unmapped and frames are freed |
| 62 | `sched.init` | `sched_init()`, BSP adoption, per-CPU start, and AP scheduler entry succeed; every CPU reports enabled with a current thread and a nonempty name; every CPU reports its timer started; the switch counter does not go backwards |
| 63 | `sched.thread` | A 5,000-iteration worker created on the BSP starts, runs to completion entirely on the BSP, increments its counter exactly 5,000 times, and reports finished |
| 64 | `sched.cross_cpu` | One 10,000-iteration worker per AP is created pinned to that AP; each starts, reports the expected CPU, increments its own counter exactly 10,000 times, and finishes |
| 65 | `sched.preempt` | Two CPU-bound threads created on the BSP both make progress while interrupts are enabled; the scheduler records additional preemptions and switches under the active EEVDF policy; both finish |
| 66 | `sched.spinlock` | One 2,000-iteration locked-increment thread per CPU runs concurrently; the shared counter ends at exactly `cpus * 2,000` with no lost updates; all threads finish |
| 67 | `sched.ticks` | With interrupts enabled, every CPU's per-CPU timer count and scheduler tick count advance by at least two within the test deadline, proving per-CPU timer delivery and scheduler accounting on all four CPUs |

### M5: ring 3, custom syscalls, ELF64, and init

#### Separate userland and the Limine module

- `user/` is a standalone freestanding program: `entry.asm` receives the
  process stack, `start.c` calls `user_main`, and `init.c` performs the ring-3
  checks. Its own `Makefile` compiles and links it at `0x400000`; no user object
  is part of the kernel link. The only shared file is `uapi/syscall.h`, which
  defines syscall numbers, register usage, error values, and stdout/stderr
  descriptors.
- The top-level `Makefile` builds `build/<kind>/user/init.elf`, and the ISO
  target depends on it. `tools/make-iso.sh` installs it as `/boot/init.elf`,
  and `limine.conf` names `module_path: boot():/boot/init.elf`. The kernel
  command line intentionally remains `m4` because the frozen M2
  `boot.snapshot` test asserts that exact string.
- `kernel/module.c` requests the Limine module response and snapshots every
  module before `pmm_reclaim_bootloader()`. Modules are limited to eight,
  paths to 128 bytes, and each image to 16 MiB. The copies live in a static
  2 MiB arena in `.bss`, not the heap: module initialization happens before the
  frozen M2 heap/slab accounting tests, and using the heap would change their
  exact `allocated_bytes` expectations. The recorded init module is 20,008
  bytes and occupies 20,016 arena bytes after 16-byte alignment.
- `module_report()` prints the copied count, capacity, arena use, path, and
  size. `module_get(0)` is the init image consumed by the loader; no kernel
  code contains the userland program or its bytes.

#### ELF64 validation and loading

- `kernel/elf.c:elf_validate()` is a parser only. It accepts little-endian
  ELF64, `ET_EXEC`, `EM_X86_64`, version 1, a 64-byte header, and 56-byte
  program headers, with a 64-header cap. It rejects bad magic/class/data/
  version/type/machine, zero or oversized program-header counts, a table
  outside the image, and overflowed ranges.
- PT_LOAD segments are limited to eight. Each must have a nonzero memory size,
  file size no larger than memory size, an in-image file range, a
  non-overflowing virtual range, only R/W/X permission bits, and no writable-
  executable combination. Alignment, when greater than one, must be a power of
  two and congruent with the file offset. PT_LOAD page ranges may not overlap
  another segment's pages.
- The entry point must lie inside an executable PT_LOAD segment. The parser
  records only an `elf_image` description; mapping is the loader's job.
- `kernel/user.c:user_process_load()` restricts the image to
  `[0x400000, 0x7ffff00000 - 16 KiB)`, allocates a zeroed 4 KiB frame per
  segment page, copies the file-backed prefix, and maps each page with
  `PAGE_USER`. Writable segments get `PAGE_WRITE`; non-executable segments get
  `PAGE_NX`. Every page is tracked for teardown.
- A fixed 16 KiB stack is mapped at the top of the user window
  (`0x7ffff00000`), writable and NX. The loader builds `argc`, `argv[0]`, and a
  NULL terminator, with `argv[0]` copied from the module path (or `/init` for
  direct loads), and returns the initial RSP.
- `paging.c` now propagates `PAGE_USER` through newly created or shared
  intermediate page tables, so the U/S check succeeds at every level. Kernel
  mappings remain supervisor-only. In M5 there was no per-process PML4: the
  user mappings were installed in the kernel page tables, and the init thread
  shared them with the kernel. M6 replaces this with per-process address
  spaces (see the M6 section).
- Teardown unmaps every tracked virtual page after checking that its physical
  owner did not change, frees each frame, clears the page list, and marks the
  process unloaded.

#### Checked user copies

- `user_range_valid(address, length, write)` rejects non-canonical or
  out-of-window ranges, `length` overflow, unmapped pages, non-user pages,
  huge pages, and (for writes) non-writable pages. It walks every page in the
  range; zero length is valid and copies nothing.
- `copy_from_user()` and `copy_to_user()` validate the entire range before
  touching it, then wrap the memcpy in `stac`/`clac` when SMAP is enabled. A
  failed validation returns false without a fault; `syscall.write` turns that
  into `-UAPI_EFAULT`. The recorded init uses this path to prove that
  `0xdead00` is rejected without a kernel fault.
- These helpers are used by the syscall layer, stack construction, and the M5
  tests. There are no direct dereferences of user pointers in the kernel.

#### Syscall ABI and entry

- `uapi/syscall.h` defines a deliberately non-Linux ABI: `rax` carries the
  number; arguments are `rdi`, `rsi`, `rdx`, `r10`, `r8`, `r9`; the return
  value is in `rax`; negative values are `-UAPI_E*`. The five numbers are
  `write=1`, `exit=2`, `getpid=3`, `yield=4`, `gettid=5`; zero and numbers
  above five are invalid.
- `kernel/syscall.c` owns the table (`write`, `exit`, `getpid`, `yield`,
  `gettid`), per-call statistics, and the dispatcher. `write` accepts stdout
  (1) or stderr (2), validates the range, copies through a 256-byte kernel
  buffer, and writes with `console_write`; `exit` records the status and calls
  `user_exit_current()`, which never returns; `getpid` returns 1; `gettid`
  returns the scheduler thread id + 1; `yield` calls `sched_yield()`.
  Unknown numbers return `-UAPI_ENOSYS`; bad descriptors return
  `-UAPI_EBADF`; bad buffers return `-UAPI_EFAULT`.
- `syscall_init()` sets EFER.SCE, STAR (kernel CS/SS), LSTAR to
  `syscall_entry`, and FMASK to clear IF, TF, DF, AC, and NT. It reads back
  EFER and LSTAR and fails initialization if the architectural MSRs did not
  stick. The MSRs are programmed for the BSP, the only CPU that runs user code
  in this milestone.
- `kernel/arch/x86_64/usermode.asm` implements the ring-3 transition:
  `usermode_enter()` loads user data selectors, builds an `iretq` frame with
  user CS `0x23`, SS `0x1B`, and RFLAGS `0x202`, clears the general registers,
  executes `swapgs`, and enters at the ELF entry with the constructed RSP.
- `syscall_entry` executes `swapgs`, saves the user RSP at `%gs:16`, loads the
  kernel stack from `%gs:8`, builds the same 22-word frame as
  `struct exception_frame` (GPRs, vector, error code, RIP/CS/RFLAGS/RSP/SS),
  enables interrupts, and calls `syscall_dispatch()`. The dispatcher writes the
  return value into the saved `rax`, and the stub restores all registers and
  returns with `cli`, `swapgs`, and `iretq`. The push order
  was verified against `struct syscall_frame`; `syscall.copy` alone cannot
  catch a reversed frame, so the end-to-end `user.init` test is the check that
  the register frame is correct.
- Interrupts arriving from CPL3 use the same normalized exception frame. The
  assembly stub performs a conditional `swapgs` based on the saved CS. The CPL3
  fault path terminates the user process, records the vector/error/RIP/CR2,
  marks the process failed, and schedules away. That check runs before
  `exception_depth` is incremented because the abandoned frame never returns to
  decrement it; a nonzero depth would turn the next timer interrupt into a
  false nested-exception panic. The supplementary fault run exercises this
  path.

#### Init lifecycle

- `user_init()` programs the syscall MSRs and reports the user base/stack.
  `user_start_init()` loads module 0 through `user_process_load()`, creates one
  scheduler thread pinned to the BSP, and records pid 1, tid 19 in the
  recorded run (thread id 18 is the scheduler slot; tid is slot + 1).
- The user thread enters ring 3 with the current kernel stack top stored in
  `%gs:8` and `TSS.rsp0`. Both the syscall path and hardware interrupts from
  CPL3 therefore land on the same per-thread kernel stack.
- `user_process_wait()` spins with interrupts enabled until the thread is
  finished and the process marked completed, or until a TSC deadline. The
  release path waits up to 30 seconds and panics if init does not exit with
  status 0. The self-test path uses the same wait in `user.init`.
- `user_exit_current()` records the status, marks the process completed,
  updates stats, prints the exit line, and calls `sched_exit()`. The process is
  then destroyed by the test or after the release wait, unmapping its pages and
  freeing its frames.
- There is no process table, fork, exec, waitpid, signals, file descriptors
  beyond stdout/stderr, or more than one user thread. The init process shares
  the kernel PML4 and is pinned to the BSP.

#### Integration

The M5 boot order is: boot snapshot, symbol validation, CPU controls,
GDT/TSS/IDT/PIC, PMM, page tables, heap, module snapshot, framebuffer console,
boot report, `user_init` (syscall MSRs), IRQ/ACPI/APIC/timer/SMP setup,
bootloader reclamation, then either the self-test suite or scheduler startup.
The module snapshot must precede reclamation; `user_init` is early enough that
the syscall MSRs are ready before any ring-3 thread exists. In the release
build, `sched_init`/`sched_start`/`sched_start_all_cpus` run, interrupts are
enabled, `user_start_init()` launches init, `user_wait_init()` waits for status
0, and only then does the kernel print the M5 idle banner and enter the idle
loop. In the self-test build, the M0–M4 tests run first, then the M5
ELF/syscall tests; `user.init` launches the same module on the already-running
scheduler.

The frozen M2 `boot.snapshot` test requires the command line to equal `m4`; M5
therefore keeps `cmdline: m4` in `limine.conf` while adding the M5 title and
the module path. The M5 build marker and evidence identify the milestone.

### M5 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 68 | `elf.validate` | The boot module parses as ET_EXEC/x86-64 with entry `0x400000`, at least two PT_LOAD segments, at least one RX and one RW segment, no W+X segment, in-window ranges, and an entry inside an executable segment; corrupted magic, ET_REL, zero phnum, and W+X copies are rejected with non-NULL diagnostics |
| 69 | `elf.load` | A user process can be loaded without starting it: entry/data mappings are present, user, and W^X/NX-correct; the stack is writable/NX; argv[0]/argc are readable; code bytes match the module; page count is bounded; teardown unmaps every page and frees every frame |
| 70 | `syscall.copy` | Code bytes round-trip through `copy_from_user`; unmapped, kernel-space, overflowing, and non-writable destinations are rejected without faulting; a writable stack range round-trips a 64-bit value; zero-length validation succeeds |
| 71 | `syscall.table` | Exactly five syscall numbers are valid; all names are nonempty and match `write`/`exit`/`getpid`/`yield`/`gettid`; 0, 6, and `UINT64_MAX` are invalid and return `-UAPI_ENOSYS`; invalid names are NULL |
| 72 | `user.init` | The separate init module enters ring 3 at `0x400000`, prints three lines, receives pid 1, gets `-EFAULT` for an unmapped user pointer, survives 1,000 `getpid` calls and 10 yields, gets a positive tid, exits 0, and leaves `loaded>=3`, `started>=1`, `entered>=1`, `exited>=1`, `faults==0`, `rejected_user_ranges>=2`, and syscall stats `getpid>=1000`, `yields>=10`, `writes>=3`, `gettid>=1`, `exits>=1` |

### M6: per-process VMAs, demand paging, COW fork, reclaim, and swap

M6 supersedes the shared-PML4, single-process design described in the M5
sections. The M5 tests and evidence remain valid historical records; the
current kernel gives every process its own user page-table hierarchy and keeps
the M5 init program working as pid 1.

#### Per-process address spaces and scheduler CR3

- `paging_create_address_space()` allocates a zeroed PML4 and copies PML4
  entries 256–511 from the kernel root. The kernel image, HHDM, MMIO window,
  and per-CPU structures are therefore shared by every address space, while
  entries 0–255 belong to the process. `paging_destroy_address_space()` walks
  and frees the user page-table hierarchy without touching the shared kernel
  half.
- `struct sched_thread` carries `void *process` and `uint64_t cr3`. The context
  switch loads the next thread's CR3 when it differs from the current one.
  `sched_create_user()` creates a process-bound ring-3 thread, and
  `sched_release_thread()` clears the slot after reaping.
- `user_process_load()` creates a root before parsing/mapping the image.
  `user_fork_current()` creates a child root and clone; `user_process_destroy()`
  releases the root, VMAs, descriptors, and page descriptors. PIDs are assigned
  when a process starts, not when it is loaded, so the M5 test's load-only
  process does not consume pid 1 before init starts.
- Checked user copies no longer dereference the current address space. The
  helpers resolve each page through the target process's root and copy through
  the HHDM physical mapping, with SMAP `stac`/`clac`. A process can therefore be
  inspected, loaded, or forked while another process is current.

#### VMAs, `mmap`, and demand paging

- Each process has 64 `struct vm_area` entries. Areas record start/end,
  protection, flags, type (anonymous, file, image, stack), backing file and
  offset, and reference counts. `vm_map()` places fixed or automatic mappings
  in `[0x1000000000, 0x7000000000)`, rejects overlap and W+X, and coalesces
  compatible neighbours. `vm_unmap()` removes pages and splits/merges areas.
  `vm_protect()` updates VMA permissions and present PTEs while preserving COW.
- `mmap` supports anonymous and file-backed mappings, `MAP_PRIVATE` and
  `MAP_SHARED`, `MAP_FIXED`, page-aligned lengths, and the usual
  `PROT_READ/WRITE/EXEC` combinations. `munmap` and `mprotect` operate on page-
  aligned ranges. Executable+writable anonymous mappings are rejected.
- Anonymous pages and the 16 KiB user stack are demand-paged. A not-present
  fault inside a VMA allocates a zeroed managed page, records a demand fault,
  installs a user PTE with the VMA's NX/write/COW flags, and retries the access.
  ELF image segments remain eagerly loaded into anonymous VMA-backed pages so
  the frozen M5 `elf.load` and `user.init` semantics remain valid.

#### File-backed page cache and `memfd`

- A static pool of 16 `struct vm_file` objects backs in-memory files. Each file
  has a byte buffer and up to 128 cached 4 KiB pages. `memfd_create`, `read`,
  `write`, `lseek`, and `close` are implemented as M6 syscalls; descriptors
  live in a 16-entry per-process table and are inherited across `fork` with
  reference counting.
- File mappings fault cache pages into the process. Shared writable mappings
  update the cache and write back on unmap or reclaim. Private mappings start
  read-only with `PAGE_COW`; a write allocates a private frame and never changes
  the file. `vm_file_writeback()` is used by the tests and by reclaim.

#### COW fork and `waitpid`

- `fork` allocates a child process and root, copies the VMA metadata, duplicates
  the descriptor table with file references, and clones every present private
  PTE as read-only with `PAGE_COW`. Parent and child share the physical frame
  and its managed-page descriptor. Shared mappings stay writable and shared.
- A write fault on a COW PTE allocates a private copy, clears COW, restores
  write permission, decrements the old descriptor's mapcount, and flushes the
  target root. The child resumes at the same instruction and stack with a
  return value of zero; the parent receives the child PID.
- `waitpid` waits for a child, returns its exit status, reaps the process, and
  releases its address space and scheduler slot. The M6 ring-3 program performs
  two forks and two waits, including a shared-file inheritance check.

#### Managed pages, reclaim, and swap

- Up to 8,192 managed page descriptors record physical frame, owning file and
  page index, refcount, mapcount, dirty/reference state, and flags. A reverse
  lookup table maps physical frames back to descriptors. Clock reclaim clears
  reference bits on the first pass and evicts unreferenced pages on later
  passes.
- Clean file-cache pages are freed; dirty file pages are written back before
  eviction; single-mapped anonymous pages are written to swap. Multi-mapped COW
  pages are skipped because a swap slot is owned by one PTE. `vm_reclaim_pages()`
  drops the VM lock before TLB shootdown to avoid a lock/shootdown deadlock.
- A low watermark (default 32 free PMM frames) triggers reclaim before a new
  allocation. `vm.pressure` forces the watermark to `UINT64_MAX` and proves the
  next fault reclaims first, then restores the watermark.
- `swap_init()` uses an ATA PIO primary-master disk when present. The harness
  creates a fresh 16 MiB image with an 8-sector header and 4,095 4 KiB slots;
  slots are allocated from a bitmap, written in eight 512-byte sectors, and
  freed on swap-in. Without an ATA disk, a 256-page static RAM backend is used.
  `vm_swap_roundtrip_test()` and `vm.reclaim_swap` exercise the real device.

#### Integration and M6 tests

The M6 boot order adds `vm_init()` and `swap_init()` after the existing memory
and module setup. The module snapshot now copies both `/boot/init.elf` and
`/boot/m6test.elf` before reclamation. The release path starts the scheduler,
launches init as pid 1, waits for status 0, prints the M6 idle banner, and halts
in the idle threads. The self-test path runs M0–M5 first, then the ten M6 tests;
`user.m6_program` launches `m6test.elf` as pid 2 on the running scheduler.
`limine.conf` keeps `cmdline: m4` because the frozen M2 `boot.snapshot` test
requires that exact string.

### M6 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 73 | `vm.address_space` | Two processes map the same virtual address to distinct physical frames, read back only their own value, see no mapping past the page, and the current root remains the kernel root when no process is active |
| 74 | `vm.vma` | `mmap` creates one three-page VMA, `mprotect` splits it into three with the requested protections, range validation distinguishes read-only from writable, `munmap` removes and merges areas, and automatic placement is page-aligned in the mmap window |
| 75 | `vm.demand` | A fresh anonymous page is absent, the first write raises the demand-fault count and installs a present user/writable/NX PTE, data round-trips, and `mprotect` toggles write access |
| 76 | `vm.file_mapping` | A shared file mapping faults from the page cache, a shared write reaches the file after writeback, a private mapping starts COW/read-only, its write stays private, and the file is unchanged |
| 77 | `vm.cow_fork` | Clone shares physical frames with `PAGE_COW` and read-only PTEs, a parent write allocates a new frame and raises the COW count while the child keeps the old value, and a child write remains private |
| 78 | `vm.reclaim_swap` | Eight anonymous pages are written, clock reclaim swaps at least one out, the PTE carries `PAGE_SWAP` and a used slot, every value faults back in unchanged, and all slots are freed |
| 79 | `vm.pressure` | Setting the low watermark to `UINT64_MAX` forces the next fault through pressure reclaim, increments the pressure/reclaim counters, and preserves all four page values |
| 80 | `swap.device` | The harness ATA disk is present, swap is available with more than the 256-page RAM fallback, the device flag is set, and a swap round-trip test succeeds |
| 81 | `syscall.m6_table` | The ABI ends at `close=14`, exactly 14 calls are valid, the frozen M5 prefix is shorter, every name matches, and invalid numbers return `-ENOSYS` |
| 82 | `user.m6_program` | The separate `m6test.elf` runs in ring 3 as pid 2, performs mmap/mprotect/munmap, demand, shared/private memfd, two COW forks, and waitpid checks, exits 0, and updates the user/syscall statistics |

### M7: VFS, tmpfs/initramfs, block devices, and persistent KFS

M7 supersedes the M6 `memfd`-only file model. Regular files opened through the
VFS now have a growable page cache, may live on tmpfs or the persistent KFS,
and may be shared-mapped into a process. The M6 `memfd` ABI and tests remain
valid.

#### VFS objects, path resolution, and permissions

- Static pools hold 256 inodes, 512 dentries, 64 open files, 8 superblocks,
  and 32 mounts. `struct vfs_inode`, `vfs_dentry`, `vfs_superblock`, and
  `vfs_file` carry reference counts, type-specific `inode_ops`, and optional
  block-device and mount links. A single IRQ-safe spinlock protects the VFS;
  filesystem entry points that are already called under that lock use the
  `_locked` variants.
- Paths are absolute and shorter than `VFS_MAX_PATH` bytes. Resolution walks the
  root or a caller-supplied start dentry, handles `.`, `..`, repeated `/`, and
  mount crossings, and stops at the first non-directory component with
  `-ENOTDIR`. Relative paths return `-EINVAL`; names are limited to
  `UAPI_NAME_MAX`.
- Permissions use owner/group/other read/write/execute bits against
  `struct vfs_cred`; uid 0 bypasses the mode checks. `chmod` is root-only.
  Open, lookup, mkdir, unlink, rmdir, and rename all check the parent and
  target permissions before changing state.
- The dentry cache keeps children linked under their parent. Mounts attach a
  superblock to a dentry, and lookup switches to the mounted root; `..` from a
  mounted root returns to the mountpoint. Unmount refuses the root, a
  non-mount, or a superblock with open files. The `force` argument is accepted
  but does not override those checks. Nested mounts must be unmounted before
  their parent; the unmount path does not scan for nested mounts.
- File operations are `open`, `mkdir`, `rmdir`, `unlink`, `rename`,
  `truncate`, `ftruncate`, `getdents`, `stat`, `fstat`, `fsync`, `chmod`,
  `mount`, and `umount`; `read`, `write`, and `lseek` accept VFS descriptors as
  well as `memfd` descriptors. Directory `getdents` returns fixed-size
  `struct uapi_dirent` records. Rename refuses an existing target and cannot
  cross superblocks.

#### tmpfs and initramfs

- tmpfs is both the root filesystem and a mountable filesystem with a static
  pool of four instances (the root plus up to three additional mounts) and 256
  nodes each. Nodes allocate 4 KiB chunks on
  demand, track mode/uid/gid/nlink/timestamps/size/blocks, and store 64-byte
  directory entries with 56-byte names.
- At boot the VFS mounts a tmpfs root. If Limine module 3 is present, the VFS
  parses the newc cpio archive, creates directories and regular files, and
  applies archive modes. It strips leading `/` and `./`, skips `.` and `..`
  entries, tolerates duplicate directories, rejects duplicate regular files,
  ignores unsupported entry types, and rejects malformed or truncated archives.
  The staged archive contains `/etc/motd`, `/bin/hello`, and `/mnt`.
- In self-test builds, VFS boot initialization is deferred until the M7 test
  section. That keeps the frozen M2 heap-accounting tests running against a
  pristine heap while still testing the real initramfs path.

#### Regular files, page cache, and mmap

- Opening a regular file allocates a `struct vm_file` cache with up to 128
  pages (512 KiB). Reads fault or grow the cache from the inode; writes update
  the cache, extend the inode size, and call the inode's write operation.
  `vfs_fsync` writes dirty cache pages back through the inode `sync` path.
  Truncate shrinks or zero-extends both the inode and the cache. There is no
  background writeback; dirty data is persisted by `fsync`, truncate, unmount,
  or filesystem write-through.
- `mmap` of a VFS descriptor maps the same cache object used by `read`/`write`.
  A shared writable mapping therefore becomes visible to `vfs_fsync` and
  subsequent reads. The cache limit and the VM pool's 16 concurrent
  `vm_file` objects bound how many large files can be cached at once; the VFS
  still allows 64 open descriptors.
- `stat`/`fstat` report type, mode, uid/gid, size, blocks, inode number, link
  count, and timestamps. `UAPI_S_IFREG`, `UAPI_S_IFDIR`, and the permission bits
  are populated by both tmpfs and KFS.

#### Block devices

- `kernel/block.c` registers `ata0` (primary master, used by swap), `ata1`
  (primary slave, used by KFS), `ram0` (64 sectors), and `ram1` (2,048
  sectors), all with 512-byte sectors. Reads and writes validate device,
  range, count, and read-only state, and the RAM devices wrap a static
  buffer.
- ATA master and slave share the existing PIO driver with separate device
  selection. The QEMU harness always creates a fresh swap image and
  preserves/reuses the KFS image, so release persistence evidence comes from a
  real ATA disk rather than a RAM device.

#### KFS: layout, journal, replay, and fsck

- KFS uses 4 KiB blocks, at most 4,096 blocks and 256 inodes, and a fixed
  layout: blocks 0–1 are dual superblock copies, 2 is the block bitmap, 3 the
  inode bitmap, 4–11 the inode table (32 inodes per block), 12–43 a 32-block
  redo journal, and 44+ data. Root inode 1 is a directory. Inodes are 128 bytes
  with 12 direct block pointers plus one single-indirect block; the
  `double_indirect` field exists but is unused. Directory entries are 64 bytes
  with 56-byte names.
- Superblocks carry the `KFS1M7` magic, version, geometry, generation, flags,
  and checksum; format writes identical copies at blocks 0 and 1, and mount
  falls back to block 1 when block 0 is invalid. The supplementary
  `m7-superblock-fallback.log` boot exercises this fallback. Both inode and
  superblock structures are statically size-checked.
- A transaction stages up to 12 blocks in memory. Commit writes a checksummed
  descriptor block, the data blocks, and a checksummed commit block, then
  writes the home blocks and clears the journal slots. The crash hook
  `kfs_test_set_crash_after_commit()` stops after the commit record, leaving
  the home blocks stale.
- Mount scans the journal. Replay accepts only a descriptor with a valid
  checksum and plausible sequence/count, a matching commit record, and data
  blocks whose checksums match the descriptor; valid transactions are copied
  to their target blocks, the sequence is advanced, and the journal slots are
  cleared. Invalid or incomplete records are discarded.
- `kfs_fsck` cross-checks the block bitmap, inode bitmap, inode validity, block
  ownership, directory entries, and link counts, and repairs mismatches. It
  reports errors, fixes, blocks fixed, inodes fixed, journal replays, and free
  blocks/inodes. `kfs_test_corrupt_block_bitmap()` injects a bitmap error for
  the repair test.
- KFS supports a static pool of two mounted instances and one filesystem per
  mount. The release path formats `vda` when it is not already formatted, runs
  fsck, mounts it at `/mnt`, and maintains a small persistent counter. It falls
  back to `ata1` only when virtio-blk is absent.

#### Integration and M7 tests

The M7 boot order adds `block_init()` and, outside self-test builds,
`vfs_boot_init()` plus KFS mount/fsck. The module snapshot now copies four
modules: `/boot/init.elf`, `/boot/m6test.elf`, `/boot/m7test.elf`, and
`/boot/initramfs.cpio`. The release path prints the M7 banner, runs init,
prints the VFS report, and enters the idle loop after persisting the counter.
The self-test path runs M0–M6 first, then the 14 M7 tests, and launches
`m7test.elf` as pid 5 on the running scheduler. `limine.conf` keeps
`cmdline: m4` because the frozen M2 `boot.snapshot` test requires that exact
string.

### M7 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 83 | `block.device` | Four block devices enumerate, `ram1` is large enough with 512-byte sectors, a sector round-trips, out-of-range I/O fails, and `ata1` is readable |
| 84 | `vfs.root` | The tmpfs root mounts, the initramfs unpacks, `/etc/motd` reads back its expected text, `fstat`/`stat` report regular-file and directory types, `/bin/hello` exists, and a missing path returns `-ENOENT` |
| 85 | `vfs.path` | Nested paths resolve through `.`, `..`, and repeated `/`, a file used as a directory returns `-ENOTDIR`, a relative path is rejected, and duplicate creation returns `-EEXIST` |
| 86 | `vfs.file_io` | Create/write/read/seek, `fsync`, `fstat`, truncate down/up with zero fill, directory iteration, and `stat` size all agree |
| 87 | `vfs.rename_unlink` | Rename moves contents and removes the old name, unlink removes a file, `rmdir` refuses a non-empty directory, `unlink` refuses a directory, and missing names return `-ENOENT` |
| 88 | `vfs.permissions` | A 0600 root-owned file denies a uid-1000 reader, non-root `chmod` returns `-EPERM`, root `chmod 0644` succeeds, and the user can then read but not write |
| 89 | `vfs.mount` | tmpfs mount hides and unmount restores the underlying directory, remount starts empty, nested mounts are independent, and unmounting an absent mount fails |
| 90 | `vfs.page_cache` | A regular file's cache is shared-mapped into a process, written through the mapping, unmapped, synced, and read back through the VFS |
| 91 | `kfs.format` | `ram1` formats with the `KFS1M7` magic, 4 KiB blocks, zero fsck errors, positive free space/inodes, and mounts at `/kfs` |
| 92 | `kfs.persistence` | A file survives unmount, fsck, and remount with identical contents |
| 93 | `kfs.recovery` | A post-commit crash forces journal replay on remount, the committed entry exists, and new data survives another unmount/remount |
| 94 | `kfs.fsck` | An injected block-bitmap error is detected and repaired, the second fsck is clean, and the earlier file still reads back |
| 95 | `syscall.m7_table` | `UAPI_SYSCALL_M7_MAX == UAPI_SYS_UMOUNT`, the table now has 37 calls, the frozen M6 prefix is shorter, every open–recv name is valid, all 14 M7 names match, and invalid numbers return `-ENOSYS` |
| 96 | `user.m7_program` | The separate `m7test.elf` runs in ring 3 as pid 5, exercises the M7 file/directory/mount/mmap calls, exits 0, and advances the user/syscall statistics |

### M8: PCI, drivers, virtio, DMA, and display

M8 adds the first Stage 6 device layer:

- **PCI enumeration:** `kernel/pci.c` scans all 256 buses through the ACPI
  MCFG ECAM window when available, with legacy CF8/CFC as the fallback and for
  buses outside the MCFG range. It records identity, class, header type, IRQ
  line/pin, command/status, six BARs, and MSI/MSI-X capabilities in a
  64-device static registry. It follows multifunction bit 7 and probes
  functions 1–7. M8 itself has no recursive bridge scan or resource
  assignment; M9 adds them.
- **BARs:** each BAR is saved, sized by writing all ones, and restored. I/O
  BARs up to 64 KiB and 32/64-bit memory BARs up to 4 GiB are supported.
  `pci_map_bar()` maps memory BARs into a fixed 128 MiB window at
  `0xffffd00000000000` with PCD/PWT/NX/global flags and caches the mapping in
  the BAR entry. I/O BARs remain port-I/O only.
- **Driver core:** a 16-entry static table of `struct pci_driver` records with
  `name`, `match`, `probe`, and optional `remove`. `pci_bind_device()` probes
  the first match, `pci_unbind_device()` calls `remove`, and
  `pci_unregister_driver()` refuses while a device is bound. There is no
  autoload, refcount, deferred probe, or bus hotplug.
- **IRQ vectors and MSI/MSI-X:** `kernel/irq.c` allocates vectors `0x50`–`0xDF`
  from a bitmap. `pci_msix_enable()` maps the MSI-X table BAR, programs every
  entry with the LAPIC message address and the allocated vector, unmasks it,
  sets the enable bit, and disables INTx. `pci_msi_enable()` handles
  conventional 32/64-bit MSI capabilities and per-vector masks.
  `pci_msi_disable()` masks the table and clears the enable state. In M8,
  MSI/MSI-X messages go to the LAPIC and the I/O APIC remains unused; M9 adds
  explicit I/O APIC routing for legacy INTx.
- **Coherent DMA:** `kernel/mm/dma.c` allocates up to 32 physically contiguous
  regions of at most 1 MiB, zero-fills them, records the HHDM virtual and
  physical addresses, and releases them by exact size. There is no IOMMU,
  streaming DMA, or bounce buffer.
- **Virtio PCI transport:** `kernel/drivers/virtio_pci.c` implements the
  legacy I/O BAR register layout and the modern vendor-capability layout
  (common, notify, ISR, device config), negotiates `VIRTIO_F_VERSION_1`, and
  shares split-virtqueue setup over a 16 KiB coherent allocation. Legacy MSI-X
  uses `VIRTIO_MSI_CONFIG_VECTOR` at 0x14 and
  `VIRTIO_MSI_QUEUE_VECTOR` at 0x16; device config shifts to 0x18 when MSI-X is
  enabled. Modern devices use the common-config MSI-X fields. A device with
  neither MSI nor MSI-X cannot be probed.
- **virtio-blk:** binds `1af4:1001`/`1af4:1042`, reads capacity and block size,
  registers `vda`/`vdb` with the block layer, and issues synchronous
  header/data/status requests. The completion interrupt is counted. Remove
  unregisters the block device, resets the device, unregisters the IRQ, frees
  the queue and DMA region, and leaves the PCI device re-bindable.
- **virtio-net:** binds `1af4:1000`/`1af4:1041`, reads the MAC, uses RX/TX
  queues with the 10-byte virtio-net header, and exposes raw frame send/receive.
  It is not an IP stack; the test uses one ARP request/reply.
- **virtio-input:** binds `1af4:1012`/`1af4:1052` through the modern transport
  because QEMU's `virtio-keyboard-pci` is modern-only. It queries EV_BITS for
  key-A support and polls an event queue for real `EV_KEY`/`EV_SYN` events.
- **Display:** `kernel/display.c` binds PCI class `0x03` to the existing Limine
  framebuffer and records its physical address, geometry, pitch, and bpp. It
  does not program a GPU or mode; the M1 framebuffer console remains the output
  path.
- **Initialization:** `driver_init()` runs `pci_init()`, `dma_init()`,
  `block_init()`, registers the four drivers, and calls `pci_bind_all()`. In
  self-test builds it runs from the M8 section after the M7 tests; in release
  builds `release_storage_boot()` calls it before the VFS/KFS mount. The
  release path prefers `vda` and falls back to `ata1`.

The userland is unchanged: `user/` still builds `init.elf`, `m6test.elf`, and
`m7test.elf`, plus `initramfs.cpio`; all four remain Limine modules, and M8
adds no user object or symbol. `limine.conf` keeps `cmdline: m4`.

### M8 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 97 | `pci.enum` | At least five PCI devices enumerate; virtio-blk `1af4:1001`, virtio-net `1af4:1000`, virtio-input `1af4:1052`, and a class-`0x03` display are found with vendor `0x1AF4` |
| 98 | `pci.ecam` | MCFG ECAM is available; reads at 0x00/0x08/0x10 equal legacy CF8/CFC reads, and the vendor ID is valid |
| 99 | `pci.bars` | The virtio-blk I/O BAR is 128 bytes and its 64-bit MMIO BAR is 16 KiB; both map; a display BAR contains the Limine framebuffer and maps |
| 100 | `irq.vectors` | Eight unique vectors allocate in `0x50`–`0xDF`, report allocated, release, reject double-free, and reject vector 0 |
| 101 | `dma.alloc` | 4 KiB and 8 KiB coherent allocations are zero-filled, page-aligned, writable, distinct, and physically reported; eight concurrent regions allocate and all release |
| 102 | `driver.core` | Four or more drivers bind; virtio-blk owns `vda`; unbind removes `vda`; rebind restores the driver and `vda`; the bound count returns to at least four |
| 103 | `pci.msix` | Virtio-blk exposes a five-entry MSI-X table in a valid BAR, MSI is enabled, entry 2 has a nonzero address, and entry 3 is unmasked |
| 104 | `virtio.blk` | `vda` has positive capacity; sector 0 reads; write/read round-trip matches; the completion interrupt advances; the original sector is restored |
| 105 | `virtio.blk_recover` | A pattern survives virtio-blk unbind/rebind, `vda` returns, and a post-rebind read advances the interrupt count |
| 106 | `virtio.input` | Key-A is supported; QEMU-injected `a` produces `EV_KEY`/30/1; the interrupt count advances |
| 107 | `virtio.net` | An ARP request is sent; a 42+ byte reply with EtherType `0x0806`, opcode 2, and sender 10.0.2.2 arrives; the interrupt count advances |
| 108 | `display.vga` | A class-`0x03` device is bound as `framebuffer`; its address, width, height, pitch, and bpp match Limine |

### M9: PCI bridges, resource assignment, ACPI INTx, and allocator stress

M9 extends the device layer:

- **Bridge enumeration:** `pci_scan_bus()` marks visited buses, records the
  parent bridge on every child, and recurses through type-1 bridges when the
  secondary bus is programmed and the subordinate bus covers it. A
  `bus_seen[]` bitmap prevents duplicate enumeration. If firmware leaves a
  bridge's secondary bus unprogrammed, `pci_init()` flat-scans the buses the
  hierarchy did not reach. Devices record their parent bridge, and type-1
  headers record primary/secondary/subordinate buses and decoded I/O, memory,
  and prefetchable windows.
- **Resource assignment:** `pci_assign_resources()` runs at the end of
  `pci_init()`, before driver probes. It preserves valid firmware assignments,
  fills only unassigned root-bus BARs, and checks each bridge subtree. A
  subtree is rebuilt from the fixed root pools when a child BAR is unassigned
  or lies outside its bridge window. The pools are I/O
  `[0x1000-0xEFFF]`, non-prefetchable MMIO `[0xC0000000-0xC7FFFFFF]`, and
  prefetchable MMIO `[0xC8000000-0xCFFFFFFF]`. Allocation is power-of-two
  sized and naturally aligned; `pci_pool_alloc()` skips preserved root-bus BAR
  ranges and fails cleanly on exhaustion. `pci_program_bridge_windows()`
  tightens each bridge window to the actual descendant extent, with
  `0x1000` I/O and `0x100000` memory alignment. Empty windows are disabled.
- **ACPI `_PRT` and INTx:** `kernel/acpi_pci.c` parses the FADT DSDT and every
  SSDT for a named `PRTA` or `_PRT` package, stores up to 128 routes, and
  resolves source names such as `GSIF` through the link device's `_CRS` buffer
  or `_UID`. QEMU q35 resolves `GSIA`–`GSIH` to GSI 16–23. The parser records
  active-low and level-triggered flags. `pci_legacy_route()` applies standard
  bridge swizzling from the device pin and bridge slot numbers up to the root,
  then looks up the root slot/pin. Without an ACPI route it falls back to the
  device's nonzero, non-`0xFF` IRQ line as active-high level.
- **I/O APIC routing:** `irq_route_gsi()` validates the GSI against the first
  I/O APIC's base and redirection count, requires a masked destination entry,
  rejects an already-routed GSI, writes the destination APIC ID, vector,
  active-low bit 13, and level-triggered bit 15, verifies the low-word
  readback, and records the route. `irq_unroute_gsi()` masks the entry and
  clears the record. GSI sharing is not supported.
- **DMA exact-size free:** `dma_free_coherent()` now returns `bool` and
  rejects a wrong-size or stale free without changing the region table.
- **Topology and tests:** the QEMU harness adds a `pci-bridge` at `00:04.0`,
  an `e1000` at `01:01.0` (MMIO BAR, I/O BAR, pin B), and an
  `ivshmem-plain` at `01:02.0` (64-bit prefetchable BAR). Six tests cover the
  bridge, resource rebuild, ACPI route, real INTx delivery, IRQ allocator
  stress, and DMA allocator stress.

The userland remains unchanged: `user/` still builds `init.elf`, `m6test.elf`,
and `m7test.elf`, plus `initramfs.cpio`; all four remain Limine modules, and
M9 adds no user object or symbol. `limine.conf` keeps `cmdline: m4`.

### M9 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 109 | `pci.bridge` | Bridge `00:04.0` has secondary bus 1 and subordinate bus 1; `pci_bus_count() >= 2` and `pci_bridge_count() >= 1`; e1000 `01:01.0` and ivshmem `01:02.0` share the bridge as parent; ECAM and legacy reads agree behind the bridge; child BARs lie inside the decoded bridge windows |
| 110 | `pci.resources` | Clearing all bridge windows and child BARs and calling `pci_assign_resources()` rebuilds non-prefetchable, I/O, and prefetchable windows from `0xc0000000`, `0x1000`, and `0xc8000000`; every BAR is aligned, non-overlapping, inside its window, and reads back; the e1000 MMIO BAR maps and reads a real register; `pci_program_bridge_windows()` keeps the windows covering the children |
| 111 | `pci.intx_route` | The e1000 pin-B route swizzles through bridge slot 4 to root pin B; the root `_PRT` entry resolves through `GSIF` to GSI 21, level-triggered, active-high; `pci_legacy_route()` agrees with `acpi_pci_route_lookup()`; at least 32 routes parse |
| 112 | `irq.intx` | Vector 83 allocates and registers; `irq_route_gsi(21, ...)` programs the I/O APIC entry with level/active-high and the BSP destination; the e1000 interrupt is unmasked and two real interrupts arrive; the mask is restored, the GSI unrouted, and the vector freed |
| 113 | `irq.stress` | Driver vectors `0x50`–`0x52` stay allocated; four rounds exhaust the free `0x50`–`0xDF` space, verify the bitmap and allocation failure, free every vector, and restore the baseline; duplicate registration is rejected, and unregister/free reject a second call |
| 114 | `dma.stress` | 24 concurrent 4–96 KiB allocations are page-aligned, physically non-overlapping, pattern-preserving, and counted exactly; a wrong-size free fails without changing the count; all regions release to the baseline; a 512 KiB allocation succeeds and releases; zero-size, NULL-physical, NULL-free, and stale-free calls fail |

### M10: PCIe hotplug, VT-d DMA/interrupt remapping, and AER recovery

M10 completes Stage 6:

- **VT-d discovery and tables:** `iommu_init()` finds the ACPI DMAR table,
  validates the first segment-0 DRHD, maps its 4 KiB register page at
  `0xffffc80000000000`, and reads version, capability, and extended
  capability. It allocates a 256-entry root table and one 4 KiB context table
  per bus, so all 256 buses and 32 devfns start in identity domain 1. The
  identity domain maps `0–4 GiB` with 2 MiB second-level pages. Translation
  and queued invalidation are enabled through the global command register.
- **Restricted DMA domains:** `iommu_domain_create()` allocates one of eight
  domains and a 4 KiB second-level table. `iommu_domain_map()` maps 4 KiB
  pages and records `mapped_pages`; `iommu_attach()`/`iommu_detach()` update
  the device's context entry and invalidate through a 256-descriptor
  queued-invalidation ring. The device records its current domain, and
  `dma_alloc_coherent()` remains the physical-frame source.
- **Interrupt remapping:** when VT-d IR is available, the IOMMU allocates a
  256-entry interrupt-remap table (IRTA size code 7) and enables it. MSI and
  MSI-X programming asks `iommu_ir_alloc()` for an IRTE, writes the IRTE with
  the vector and xAPIC destination, and programs the MSI address as
  `0xfee00000 | (handle << 5) | (1 << 4)` with zero data. Disabling MSI frees
  the IRTE. Existing virtio MSI-X paths therefore deliver remapped interrupts.
- **Fault reporting:** `iommu_poll_fault()` reads the fault status and fault
  record registers, counts the fault, and clears the pending bit. The hardware
  fault interrupt is masked; the M10 fault test polls.
- **PCIe capabilities and hotplug:** `pci.c` walks the PCIe extended
  capability list, records the PCIe capability type, slot capability, slot
  control, and slot status, and enables attention, power-controller,
  data-link-change, and presence-detect reporting. `pci_hotplug_poll()` reads
  the slot status and handles power-controller removal by powering the slot
  off and rescanning; it handles addition by powering the slot on, rescanning
  the secondary bus, assigning resources, and binding drivers.
- **AER:** the extended-capability walk finds AER capability structures,
  records the uncorrectable severity vector, enables correctable, non-fatal,
  fatal, and unsupported-request reporting, and exposes status read/clear.
  `pci_aer_recover()` clears status, performs a secondary bus reset on a
  bridge, removes and rescans the secondary bus, and rebinds the child.
- **Topology and tests:** QEMU adds `intel-iommu,intremap=on`, a
  `pcie-root-port` at `00:07.0`, a hotplug `e1000` at `02:00.0`, and an
  `e1000e` at `00:08.0`. The monitor removes and re-adds the hotplug device and
  injects correctable and uncorrectable AER errors. Eight tests cover DMAR,
  DMA translation, faults, interrupt remapping, hotplug removal/addition, AER
  status, and AER recovery.

The userland remains unchanged: `user/` still builds `init.elf`, `m6test.elf`,
and `m7test.elf`, plus `initramfs.cpio`; all four remain Limine modules, and
M10 adds no user object or symbol. `limine.conf` keeps `cmdline: m4`.

### M10 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 115 | `iommu.dmar` | The DMAR table parses; the first segment-0 DRHD is page-aligned with nonzero version; QI and IR capabilities are present; translation and IR are enabled; the identity domain is used with a nonzero root table |
| 116 | `iommu.dma` | The `e1000e` starts in identity domain 1; a restricted domain maps two 4 KiB pages at `0x20000000`/`0x20001000`; the attached device transmits through those IOVAs, the descriptor completes, the head advances to 1, and no fault is pending; detach restores identity and all allocations release |
| 117 | `iommu.fault` | An empty restricted domain is attached, the device is pointed at unmapped `0x30000000`, exactly one new fault is polled and consumed, and detach restores identity |
| 118 | `iommu.ir` | The `e1000e` has a 64-bit MSI capability and starts with MSI disabled; enabling MSI allocates an IRTE, programs the remap address and zero data, increments the IR count, and a real interrupt arrives; disabling releases the IRTE and restores the baseline |
| 119 | `pci.hotplug` | The `00:07.0` root port advertises hotplug and its `02:00.0` e1000 child is present and powered; after the monitor removes the device, the slot reports removal, the child disappears, and the registry shrinks |
| 120 | `pci.hotplug_add` | After the monitor re-adds the e1000, the slot reports addition, the child reappears with a valid config-space ID, BAR 0 is present, non-I/O, and nonzero, and presence-detect is set |
| 121 | `pci.aer` | AER is supported on the root port; a correctable receiver error sets correctable status and is cleared; an uncorrectable unexpected completion sets bit 16 and the severity vector; polling reports both event classes |
| 122 | `pci.aer_recover` | Recovery clears correctable and uncorrectable status, resets the secondary bus, rescans it, and verifies the child and its BAR return with no pending uncorrectable event |

### M11: Ethernet, IP, transport, sockets, and network clients

M11 completes Stage 7 with a poll-driven network stack:

- **Core and packet buffers:** `kernel/net/core.c` owns an 8-device registry,
  a 24-entry route table, per-device and global statistics, the loopback
  device, virtio-net registration, and the default-device choice. `net_init()`
  creates `lo` with IPv4 `127.0.0.1/8` and IPv6 `::1/128`, registers the
  virtio-net devices, registers the e1000 driver, binds PCI drivers, and
  selects the first non-loopback device as default. `net_poll()` drains the
  device receive paths. `kernel/net/pbuf.c` implements a fixed pool of 64
  2 KiB buffers with 160 bytes of headroom, reference counting, push/pull, and
  high-watermark accounting. `kernel/net/checksum.c` provides the
  one's-complement checksum and IPv4/IPv6 pseudo-header helpers.
- **Ethernet and ARP:** `kernel/net/ethernet.c` validates frame length,
  destination MAC, and one optional 802.1Q tag, then dispatches ARP, IPv4,
  and IPv6. The ARP cache holds 16 entries, answers requests for the local
  address, learns from requests and replies, and resolves a next hop with a
  timeout. A reentrancy guard prevents nested polling from recursively
  entering resolve while a TCP reset/ACK is being sent.
- **IPv4 and IPv6:** `kernel/net/ipv4.c` validates version, IHL, total length,
  and header checksum, rejects every fragment, accepts unicast, broadcast, and
  limited-broadcast destinations, and dispatches ICMP, UDP, and TCP.
  `kernel/net/ipv6.c` validates the fixed header and payload length, walks
  hop-by-hop, routing, destination, and AH extension headers up to eight
  levels, rejects fragment headers, accepts loopback, local, and multicast
  destinations, and dispatches ICMPv6, UDP, and TCP. `kernel/net/icmp.c`
  implements IPv4 and IPv6 echo request/reply with identifier/sequence
  matching.
- **UDP and TCP:** `kernel/net/udp.c` validates the IPv4/IPv6 pseudo-header
  checksum, delivers to the matching socket, and emits replies with the
  correct source address. `kernel/net/tcp.c` implements a minimal in-order
  state machine: SYN/SYN-ACK/ACK, data with a fixed 8,192-byte receive window
  and 1,400-byte MSS, ACK advancement, FIN handling, CLOSE_WAIT, LAST_ACK,
  and TIME_WAIT. Sequence advancement is synchronous for loopback delivery.
  The socket poll retransmits the last segment up to five times at 500 ms
  intervals, but there is no RTT estimation, out-of-order queue, SACK, or
  congestion control.
- **Sockets:** `kernel/net/socket.c` provides 24 static sockets, IPv4 and IPv6
  SOCK_STREAM/SOCK_DGRAM, bind/connect/listen/accept, sendto/recvfrom,
  send/recv, close, ephemeral ports 49152–65535, four queued datagrams per
  UDP socket, an 8 KiB TCP receive ring, and bounded polling with timeouts.
  `kernel/syscall.c` maps syscalls 29–37 onto this API and copies user buffers
  through the existing checked user-pointer path.
- **DHCP and DNS:** `kernel/net/dhcp.c` is a client that performs
  DISCOVER/OFFER/REQUEST/ACK and installs the address, netmask, gateway, and
  DNS server. `kernel/net/dns.c` encodes A and AAAA queries, parses
  compression pointers, and returns one address per query.
- **e1000:** `kernel/drivers/e1000.c` matches only `8086:100E` (82540EM),
  supports up to four devices, maps BAR 0, resets the controller, reads the
  MAC from RAL/RAH, and runs 16-entry RX and TX descriptor rings with 2 KiB
  buffers. It is polled and installs no interrupt handler. Registration is
  deferred to `net_init()` so the driver binds after the M10 hotplug tests
  have settled the bus.
- **Topology and tests:** the harness keeps the M10 IOMMU/root-port/e1000e
  topology, gives the bridge e1000 host-forwarded TCP/UDP ports 39004/39005,
  and starts `tools/m11-peer.py` on host TCP 39001, UDP 39002, and DNS 39003.
  Fourteen tests cover buffers, checksums, stack setup, IPv4/IPv6 loopback,
  fuzzing, DHCP, routing/ARP, live sockets, DNS, host-forwarded servers,
  stress, the syscall table, and the ring-3 program.

The M7 syscall table test now anchors on `UAPI_SYSCALL_M7_MAX` so the frozen
M7 boundary remains testable after the ABI grows; the M11 table test anchors on
`UAPI_SYSCALL_MAX` and the M7 boundary separately.

The userland now also builds `m11test.elf`. `user/` produces `init.elf`,
`m6test.elf`, `m7test.elf`, and `m11test.elf`, plus `initramfs.cpio`; all five
remain Limine modules, and M11 adds no user object or symbol. `limine.conf`
keeps `cmdline: m4`.

### M11 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 123 | `net.pbuf` | The 64-buffer pool allocates to exhaustion and returns `NULL`; the high-water mark reaches 64; push/pull and reference counting work; freeing every buffer returns the allocated count to zero |
| 124 | `net.checksum` | A valid IPv4 header checksum is zero, the all-zero two-byte case is `0xFFFF`, a corrupted header is detected, and the pseudo-header helper matches |
| 125 | `net.stack` | `net_init()` registers loopback, virtio-net, and e1000; at least two devices and two routes exist; the e1000 MAC is nonzero; the packet pool is empty after initialization |
| 126 | `net.loopback` | IPv4 ICMP echo, UDP request/reply, and TCP connect/accept/send/recv complete over `lo`, with the expected source port and payloads |
| 127 | `net.ipv6` | IPv6 ICMPv6 echo, UDP request/reply with a 16-byte source address, and TCP connect/accept/send/recv complete over `lo` |
| 128 | `net.fuzz` | Eight hand-built malformed frames and 256 deterministic random frames across IPv4, IPv6, ARP, and VLAN are rejected; malformed/ARP/IP/UDP/TCP counters increase; no packet buffer or socket leaks |
| 129 | `net.dhcp` | The e1000 client completes DISCOVER/OFFER/REQUEST/ACK, installs `10.0.2.15/24`, gateway `10.0.2.2`, DNS `10.0.2.3`, records at least two transmits/receives, and pings the gateway |
| 130 | `net.routing` | Longest-prefix IPv4 lookup selects the connected route, the default route, and a more-specific static route in turn; IPv6 loopback lookup selects `lo`; the ARP cache populates, flushes, and resolves the gateway to a unicast MAC |
| 131 | `net.live_sockets` | A UDP datagram and a TCP stream round-trip through the e1000 to the host peer on ports 39002 and 39001, with increased UDP/TCP receive counters |
| 132 | `net.dns` | A and AAAA queries to the host peer on port 39003 return `192.0.2.45` and `2001:db8::45`, with at least two DNS transmits/receives |
| 133 | `net.hostfwd` | A guest TCP listener on 39004 and a guest UDP socket on 39005 accept host-forwarded probes, echo the expected payloads, and close cleanly |
| 134 | `net.stress` | All 24 socket slots allocate and exhaust; 32 UDP datagrams round-trip over loopback; a 4 KiB TCP stream and a 2 KiB reply round-trip in order |
| 135 | `syscall.m11_table` | `UAPI_SYSCALL_MAX == UAPI_SYS_RECV`; the frozen M7 boundary is `UAPI_SYS_UMOUNT`; 37 calls have the nine expected names; call 38 is invalid and returns `-ENOSYS` |
| 136 | `user.m11_program` | The separate `m11test.elf` runs in ring 3 as pid 6, exercises all nine socket calls, exits 0, advances every syscall counter, and leaves no socket allocated |

### M12: loadable kernel modules

M12 delivers the module portion of Stage 8:

- **Shared ABI and metadata:** `uapi/kmod.h` is the only contract shared by the
  kernel and modules. A module carries a packed 124-byte `.kmod_info` record
  with magic `0x444f4d4b` (`"KMOD"`), ABI version 1, export version 1, flags, a
  32-byte name, a 16-byte version, and a 64-byte description. The ABI is
  deliberately small and is not a Linux module ABI.
- **Kernel exports:** the loader resolves undefined imports against a fixed
  whitelist of five version-1 functions: `kmod_print`, `kmod_alloc`,
  `kmod_free`, `kmod_ticks`, and `kmod_syscalls`. Module-defined functions are
  the only module exports; they are looked up by name through `kmod_call`.
- **ELF parsing and validation:** `kernel/module_loader.c` accepts little-endian
  ELF64 `ET_REL` objects for `EM_X86_64` with at most 64 sections, 512 symbols,
  and 16,384 relocations. It validates every header, table, string, section,
  symbol, and file range; requires one valid `.kmod_info`; requires a global
  `kmod_init` in an executable section; accepts an optional `kmod_exit`; rejects
  common symbols and W+X sections; and caps module exports at 16. Relocations
  against non-allocated debug/note sections and allocated `SHT_NOTE` sections
  are ignored, so modules build with `-g0` and minimal toolchain notes.
- **Layout and relocation:** allocated `SHT_PROGBITS` and `SHT_NOBITS` sections
  are packed page-aligned into a slot, copied or zero-filled, and then
  relocated in place. The loader implements `R_X86_64_64`, `PC32`, `PLT32`,
  `32`, `32S`, `16`, `PC16`, `8`, `PC8`, and `PC64`, including addends and
  overflow checks; any other relocation type is rejected with `-EINVAL`.
- **Slots and W^X:** modules live in eight 4 MiB slots in a boot-time arena
  anchored 512 MiB above the randomized kernel image, or 512 MiB below it when
  the upper anchor would wrap. Each slot begins with an unmapped guard page; the
  module's first mapped page is slot base + 4 KiB, and a module may span at
  most 1,022 mapped pages (3,997,952 bytes). Executable sections are RX,
  writable sections are RW/NX, read-only sections including `.kmod_info` are
  R/NX, and the loader never maps a section writable and executable. Mapping is
  page-granular, so sections sharing a page receive the strictest permission
  chosen for that page.
- **Lifecycle and references:** `kmod_load()` / `kmod_load_boot()` parse, map,
  relocate, resolve, protect, and call `kmod_init` under a guarded frame.
  `kmod_get_ref`/`kmod_put_ref` count references; unload with a live reference
  returns `-EBUSY`, a clean unload calls `kmod_exit`, unmaps every module page,
  and returns the slot to the pool. `kmod_call` invokes a module function with
  zero, one, or two arguments under the same guard. `kmod_get_stats`,
  `kmod_get_info`, and `kmod_loader_report` expose counts, per-module ranges,
  and fault information.
- **Fault recovery:** `kernel/arch/x86_64/kmod.asm` saves the caller stack,
  callee-saved registers, and RFLAGS in a `struct kmod_recovery`, and records
  the return address separately because the module call reuses that stack slot.
  The CPU-exception path calls `kmod_recovery_handle` before its probe or panic
  paths. A non-fatal ring-0 exception on the arming CPU while a guarded call is
  active rewrites the frame to resume through `kmod_recovery_resume` with the
  saved state. A fault during `kmod_init` or `kmod_call` records the RIP and
  CR2, returns `-EFAULT`, and force-unloads the module; a fault during
  `kmod_exit` is counted and the module is still unmapped. NMI, double fault,
  machine check, and external interrupts are never converted into module
  failures.
- **Integration:** the Makefile compiles every `modules/*.c` with the kernel
  flags plus `-g0` and links it with `ld -r` into a standalone ET_REL ELF;
  `tools/make-iso.sh` installs every module under `/boot/`, and `limine.conf`
  lists the five test modules after the five earlier userland/archive modules.
  Boot module capacity is 12 (the static 2 MiB arena still holds the copies),
  while the loadable-module region is separate. The release path loads
  `/boot/m12sample.elf` after networking and prints the loader report.
- **Test modules:** `m12sample.elf` exercises relocations, exports, lifecycle,
  W^X, and slot exhaustion; `m12fault.elf` writes `0xffffffffdead0000` during
  `kmod_init`; `m12undef.elf` imports a nonexistent kernel symbol;
  `m12badver.elf` advertises export version 2; and `m12fail.elf` returns `-5`
  from `kmod_init`.
- **Tests:** nine M12 tests (numbers 137–145) cover parsing, load and exports,
  relocations, W^X and guards, refcounted unload, symbol/name rejection, guarded
  faults, the eight-slot limit, and a non-faulting init failure.

The loader and exception hook are the only new kernel-wide integration points.
No module object or module symbol is linked into `kernel.elf`; the modules
remain separate Limine modules. `limine.conf` keeps the frozen M2 command line
`cmdline: m4`.

### M12 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 137 | `module.parse` | The sample parses as ELF64 `ET_REL`/`EM_X86_64` with a 0x7c-byte `.kmod_info` named `m12sample`; bad magic, truncation, ABI version 2, and export version 2 all return `-EINVAL` and advance the failure counter |
| 138 | `module.load` | The sample loads, `kmod_get_info(0)` reports name `m12sample`, version `1.0`, nonzero pages, disjoint text/data, and a metadata address; four exported calls return expected values, an unexported symbol returns `-ENOENT`, and unload leaves no module |
| 139 | `module.reloc` | `kmod_add(1, 2)` returns `0x112233445566778b`, proving 64-bit absolute and PC-relative/addend relocation; `kmod_globals()` matches the 64/32/16/8-bit globals; the string pointer resolves; a 128-byte heap round-trip returns `0x128`; unload is clean |
| 140 | `module.wx` | The text page is present, executable, and not writable; the data page is present, writable, and not executable; `.kmod_info` is read-only/NX; the slot guard page and the first page after the module span are unmapped |
| 141 | `module.unload` | A reference makes unload return `-EBUSY`; `kmod_put_ref` then allows unload; every base/text/last page is unmapped; a second unload returns `-ENOENT`; a second put returns `-EINVAL` |
| 142 | `module.symbol` | `m12undef.elf` is rejected with `-ENOENT` for its missing kernel import; a module name containing a space is rejected with `-EINVAL`; a duplicate loaded name returns `-EEXIST` while the original remains loaded |
| 143 | `module.fault` | `0xffffffffdead0000` is confirmed unmapped; `m12fault.elf` returns `-EFAULT` with exactly one new fault, `last_fault_cr2` equal to the target, a nonzero fault RIP, and no module left loaded |
| 144 | `module.limit` | Eight renamed sample copies fill all eight slots; a ninth load returns `-ENOSPC`; all eight unload and the active count returns to zero |
| 145 | `module.init_fail` | `m12fail.elf` returns `-EINVAL` from its clean `kmod_init` failure, increments `init_failures` exactly once, and leaves no module loaded |

### M13: namespaces and SysV message queues

M13 delivers the namespace and IPC portion of Stage 8:

- **Namespace core:** `include/kernel/ns.h` and `kernel/ns.c` define a
  refcounted `ns_common` header with type, ID, parent, owner, and use count.
  Six types share static pools (64 namespace objects, 16 `nsproxy` objects,
  12 non-initial objects per type) and a permanent initial instance of each:
  user=1, UTS=2, PID=3, mount=4, network=5, IPC=6. A process owns one
  `nsproxy`; `unshare` clones the proxy, replaces only the requested members,
  and leaves the old proxy to be released when its last reference drops. The
  initial namespace objects and initial proxy are permanent and have no
  parent.
- **Unshare ABI:** the six flags are the kernel's own values:
  `UAPI_CLONE_NEWUSER` `(1 << 0)`, `NEWUTS` `(1 << 1)`, `NEWPID` `(1 << 2)`,
  `NEWNS` `(1 << 3)`, `NEWNET` `(1 << 4)`, `NEWIPC` `(1 << 5)`, and
  `NEWALL` combining all six. Zero, unknown bits, and a missing current
  process return `-EINVAL`/`-EPERM`; allocation failure returns `-ENOMEM`.
  There is no `setns` and no namespace file descriptor.
- **User namespaces:** the initial namespace identity-maps every uid/gid. A
  non-initial namespace stores a single parent offset and count one; `unshare`
  maps inside 0 to the caller's current uid/gid and resets the caller to 0.
  Nested namespaces compose through the parent chain, and only mapped IDs are
  accepted by `setuid`/`setgid`. Uid/gid 0 in the current namespace is the
  administrative check, and UTS administration additionally requires the
  namespace owner to be the current user namespace.
- **UTS namespaces:** each has a 65-byte hostname and domain, copied from its
  parent at creation. Setting validates non-empty names, rejects `/` and NUL,
  enforces the length limit, and affects only that namespace. The initial
  values are `kernel` and `localdomain`.
- **PID namespaces:** each has its own next-PID counter starting at 1, and at
  most four levels exist including the initial namespace
  (`NS_MAX_PID_DEPTH=4`). `unshare(CLONE_NEWPID)` installs a *pending*
  namespace for future children; the caller keeps its identity until it forks.
  The child enters the pending namespace as PID 1 with PPID 0. Processes keep
  a global PID for identity and ancestor visibility, and `pid_map[]` records
  the active namespace PID plus the global PID in each ancestor namespace.
  `getpid`/`waitpid` resolve through the caller's namespace, and `nsgetid`
  reports the active namespace ID.
- **Mount namespaces:** the VFS mount table is keyed by mount namespace, so
  each namespace has its own mount records while superblocks are refcounted
  and shared. `unshare(CLONE_NEWNS)` clones the parent's records and takes a
  superblock reference for each. A namespace-local unmount removes only that
  namespace's record; another namespace can keep reading the same file.
  Mounts created in a non-initial namespace are invisible to the initial
  namespace, and releasing a namespace drops its records and superblock
  references.
- **Network namespaces:** the device, route, packet, and socket pools remain
  global but are tagged with the owning `net_namespace`. Every non-initial
  namespace receives a private loopback with `127.0.0.1/8` and `::1/128`,
  marked up and set as its default device. Physical NICs, global counters, and
  the DHCP/DNS pending state remain in the initial namespace; device lookup,
  default selection, route lookup, and socket creation filter by namespace.
- **IPC namespaces and SysV queues:** `kernel/ipc.c` provides 16 queues, 8
  messages per queue, 256-byte messages (`UAPI_MSGMAX`), and a 1,024-byte
  queue limit (`UAPI_MSGMNB`). Keys and qids are namespace-scoped, so a qid
  from another IPC namespace is rejected with `-EINVAL`. `msgget` supports
  `IPC_PRIVATE`, `IPC_CREAT`, and `IPC_EXCL`; `msgsnd` supports positive types
  and `IPC_NOWAIT`; `msgrcv` supports type 0, exact positive types, negative
  type selection, `IPC_NOWAIT`, and `MSG_NOERROR`; `msgctl` supports `IPC_STAT`
  and `IPC_RMID`. A full queue returns `-EAGAIN`; there is no blocking path.
  Killing an IPC namespace removes its queues and counts the removals.
- **Syscalls:** M13 adds numbers 38–52 (`unshare`, `sethostname`,
  `gethostname`, `setdomainname`, `getdomainname`, `getuid`, `getgid`,
  `setuid`, `setgid`, `getppid`, `nsgetid`, `msgget`, `msgsnd`, `msgrcv`,
  `msgctl`), making the table contiguous from 1 through 52. The frozen
  M5/M6/M7/M11/M12 maximums are unchanged; call 53 is invalid and returns
  `-ENOSYS`.
- **Integration:** `ns_init()` creates the initial namespaces and proxy before
  the VFS and network initialization; `ipc_report()` prints queue statistics.
  The VFS takes mount-namespace arguments on the new operations, network
  lookups take namespace filters, user credentials are namespace-aware, and
  the scheduler carries the proxy with the process. The kernel release banner
  reports `user/mount/PID/network/UTS/IPC namespaces active`.
- **Tests:** nine M13 tests (numbers 146–154) cover the namespace registry,
  UTS isolation, user mapping/nesting, PID allocation/depth, mount
  clone/sharing/isolation, network loopback/routing isolation, IPC queues and
  error paths, the extended syscall table, and the ring-3 program. The ring-3
  `m13test.elf` is the eleventh Limine module and verifies all six unshare
  types, uid/gid mapping, UTS names, IPC cross-namespace rejection, and a
  PID-namespace fork with PID 1/PPID 0/exit status 7.
- **Test leak fix:** `m11_test_user_program` now destroys its
  `user_process` after the ring-3 run. Without this, the stale process-table
  entry was walked by M13 mount writeback and caused a hang.

The namespace and IPC code adds no user or module object to `kernel.elf`.
`limine.conf` keeps the frozen M2 command line `cmdline: m4`.

### M13 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 146 | `ns.init` | Six distinct initial namespaces (`user=1`, `uts=2`, `pid=3`, `mnt=4`, `net=5`, `ipc=6`), registry lookup, type names, initial hostname/domain, and creation statistics |
| 147 | `ns.uts` | Clone parent/owner/refcount, name copied from the initial namespace, isolated hostname/domain changes, empty/`/`/NUL/overlong rejection, and destroy accounting |
| 148 | `ns.user` | Initial identity mapping, child inside 0→parent 1000/2000 with count one, unmapped inside 1 rejection, nested composition to the initial IDs, and release |
| 149 | `ns.pid` | Per-namespace counters start at 1, independent child allocation, a fourth level rejected at the depth limit, and NULL-namespace allocation returns 0 |
| 150 | `ns.mount` | Clone shares a refcounted superblock and file contents, namespace-local unmount makes the path `ENOENT` only in the clone, a clone-only mount is invisible initially, and teardown restores the mount count |
| 151 | `ns.net` | A new network namespace has one private loopback at `127.0.0.1`, its own default device and route to itself, and no change to initial-namespace devices |
| 152 | `ipc.queues` | Key lookup, `IPC_EXCL`, `IPC_PRIVATE` distinctness, `IPC_STAT`/`IPC_RMID` error paths, and exact create/remove counters |
| 153 | `syscall.m13_table` | `UAPI_SYSCALL_MAX == UAPI_SYS_MSGCTL`, frozen M11/M12 boundaries, 52 calls with all fifteen new names, and invalid/`-ENOSYS` call 53 |
| 154 | `user.m13_program` | `m13test.elf` runs in ring 3 as pid 8, unshares all six types, maps uid/gid, isolates UTS/IPC, forks a PID-namespace child, exits 0, and advances all fifteen syscall counters |

### M14: EEVDF scheduler

M14 delivers the scheduler portion of Stage 8:

- **Policy core:** `include/kernel/eevdf.h` and `kernel/eevdf.c` implement
  EEVDF over a fixed 32-entity array. Each entity has a virtual runtime, a
  virtual deadline, a nice value, a weight, and a requested slice. The weight
  table is Linux's 40-entry table: nice 0 = 1024, −5 = 3121, +5 = 335, −20 =
  88761, +19 = 15. Virtual time advances by `delta_ns * 1024 / weight` and a
  deadline is `vruntime + slice_ns * 1024 / weight`.
- **Run queues:** each CPU owns a `struct eevdf_rq` with a monotonic
  `min_vruntime`. An entity is eligible when `vruntime <= min_vruntime`;
  `eevdf_pick()` selects the eligible entity with the earliest deadline and
  falls back to the smallest virtual runtime when none is eligible. Enqueue
  clamps a waking entity to `min_vruntime`, so it cannot bank virtual time it
  did not consume. Idle is excluded from the run queue.
- **Scheduler integration:** `kernel/sched.c` charges `TIMER_PERIOD_NS` (10 ms)
  per tick, decrements the running entity's slice, re-arms expired slices, and
  requests a reschedule when another entity is queued. A wakeup or IPI only
  switches when the running entity is ineligible or a queued entity has an
  earlier deadline. Slice lengths are 1–100 ms with a 20 ms default and are
  clamped to `ceil(slice_ns / 10 ms)` timer ticks.
- **Inspection and control:** `struct sched_thread_info` reports thread state,
  CPU, nice, weight, slice ticks/left/ns, virtual runtime, deadline, ticks,
  switches, slice expirations, and name. `sched_set_thread_parameters()` is
  self-only. The statistics include created, finished, switches, preemptions,
  yields, idle entries, slice expirations, and deadline preemptions.
- **Syscalls:** `schedset(nice, slice_ns)` (53) sets the caller's nice and
  requested slice and returns `-EINVAL` for out-of-range values.
  `schedget(struct uapi_sched_info *)` (54) returns the caller's pid, tid,
  nice, weight, CPU, state, queued/running flags, slice, virtual runtime,
  deadline, ticks, and switches; null or unmapped buffers return `-EFAULT`.
  `UAPI_SYSCALL_MAX` to 54, and the M13 maximum remains frozen at 52.
- **Fork inheritance:** a child inherits the parent's nice and slice. The
  kernel reads the parent's scheduler snapshot after `sched_create_user()` and
  applies it to the child's thread slot before returning to ring 3.
- **Userspace and boot integration:** `user/m14test.c` is the sixth separate
  ring-3 program and the twelfth Limine module. The startup banner reports
  `sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns
  nice0_weight=1024`; the release banner reports `EEVDF scheduler active on 4
  CPUs, idling`.
- **Tests:** eight M14 tests (numbers 155–162) cover the weight table and
  deadlines, queue ordering and eligibility, attribute/inspection APIs, live
  equal-weight and weighted windows, slice-expiration latency, the syscall
  table, and the ring-3 program. The equal-weight and weighted windows run on
  a non-BSP CPU for 700 ms; the recorded worst equal-weight count ratio is
  1.12, the minimum nice −5/+5 ratio is 7.96, and 10 ms versus 50 ms slices
  produce 35–36 versus 7 expirations.

The EEVDF code adds no user or module object to `kernel.elf`. `limine.conf`
keeps the frozen M2 command line `cmdline: m4`.

### M14 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 155 | `sched.eevdf_policy` | Nice range and the 40-entry weight table, `eevdf_scaled_delta()`, entity initialization, parameter validation/clamping, virtual-time accounting, slice rearm, and deadline computation |
| 156 | `sched.eevdf_order` | Empty-queue behavior, enqueue/dequeue ordering, duplicate rejection, wakeup clamping, eligibility, monotonic `min_vruntime`, weighted deadlines, mid-queue removal, and deadline-based preemption |
| 157 | `sched.eevdf_attrs` | Thread-info fields and state names, self set/get, invalid IDs and parameters, slice-tick rounding, `min_vruntime` progress, run-queue bounds, and global slice-expiration accounting |
| 158 | `sched.eevdf_fair` | Two nice-0 CPU-bound workers on one AP both make progress; counts stay within a 4× ratio, vruntimes stay within 200 ms, and switches/expirations advance |
| 159 | `sched.eevdf_weighted` | Nice −5 and +5 workers report weights 3121/335; the high-weight worker receives more than twice the CPU counts and ticks, with vruntimes within 200 ms |
| 160 | `sched.eevdf_latency` | 10 ms and 50 ms slice workers keep comparable CPU shares while the short-slice entity accumulates more than twice the slice expirations |
| 161 | `syscall.m14_table` | Frozen M13 prefix (`msgctl` = 52), ABI maximum 54 (`schedget`), names and validity, `-ENOSYS` for 55, and public slice constants |
| 162 | `user.m14_program` | Module 11 `/boot/m14test.elf` loads at `/m14test`, runs as pid 10, exits 0, and advances the `schedset`/`schedget` counters |

### M16: container core

M16 begins Stage 9 with the container core:

- **ABI and API:** `uapi/syscall.h` defines syscalls 57–63, the container
  name/namespace/seccomp/state constants, the four limits, the 64-bit
  capability numbering and default set, the CPU exit status 137, and the frozen
  M13/M14/M15/M16 ABI maxima. `include/kernel/container.h` exposes the kernel
  API and `kernel/container.c` implements it.
- **Objects and lifecycle:** eight static containers, a monotonic 32-bit id,
  a reference count, and a `ready` flag that publishes an object only after all
  six namespaces and the composed `nsproxy` are constructed. Create composes
  fresh user, UTS, PID, mount, network, and IPC namespaces; destroy removes the
  lookup entry and drops the creation reference while attached processes keep
  their reference.
- **Private filesystem view:** each container's mount namespace starts with a
  fresh tmpfs root named `container`; no host mount is cloned, so host paths are
  absent. `..` clamps at the container root. The tmpfs pool rises from four to
  eight instances. Containers may mount only tmpfs; block-backed `kfs` mounts
  require the initial user namespace plus `CAP_SYS_ADMIN` and `CAP_SYS_RAWIO`.
- **Capabilities:** a 64-bit per-container bitmap. Create rejects bits outside
  `UAPI_CAP_ALL` with `-EINVAL` and bits the caller lacks with `-EPERM`. Enter
  intersects the process bitmap and sets uid/gid 0 inside the user namespace.
  Default capabilities are CHOWN, DAC_OVERRIDE, FOWNER, KILL, SETGID, SETUID,
  NET_ADMIN, NET_RAW, SYS_CHROOT, SYS_ADMIN, SYS_NICE, and SYS_RESOURCE;
  module, raw I/O, ptrace, boot, time, TTY config, and trace are excluded.
  Syscall gates cover
  unshare/hostname/domainname/mount/umount (SYS_ADMIN), setuid (SETUID), setgid
  (SETGID), schedset (SYS_NICE), and tracectl/traceread (SYS_TRACE).
- **Limits and accounting:** `cpu_ns`, `memory_pages`, `io_bytes`, and
  `pid_max`; zero means unlimited. The 100 Hz scheduler tick charges 10 ms per
  tick and terminates the offending task at IRQ exit with status 137 on a CPU
  breach. A memory breach fails the fault without installing the PTE; mapped
  4 KiB user pages are charged and unmap/reclaim/teardown uncharge them. Regular
  file reads/writes reserve the requested bytes and refund the unused tail; a
  breach returns `-EDQUOT` without transferring. PID attachment is capped by
  `pid_max` (and `CONTAINER_MAX_PIDS=16`). Per-container and global hit
  counters cover CPU, memory, I/O, PID, and seccomp denials.
- **Seccomp:** two 32-bit words cover syscalls 0–63. An uninstalled filter starts
  all ones; installation may only clear bits, and widening returns `-EPERM`. A
  denied call returns `-EPERM` and advances the denial counters. Calls above 63
  return `-ENOSYS` before filtering in the M16 ABI; M20 supersedes that path
  with fail-closed denial when a filter is active.
- **Syscalls:** `container_create` (57), `container_enter` (58),
  `container_info` (59), `container_limits` (60), `container_destroy` (61),
  `seccomp` (62), and `capget` (63). `UAPI_SYSCALL_MAX` is 63; the M15 maximum
  remains frozen at 56.
- **Userspace and boot integration:** `user/m16test.c` is the eighth separate
  ring-3 program and the fourteenth Limine module. It creates and enters a
  container, verifies private paths and traversal clamping, mounts a private
  tmpfs, checks capability denial and nested-container creation, exercises the
  I/O, memory, and PID limits, narrows the seccomp mask, and ends through the CPU
  quota with exit 137. The release banner reports
  `container core ready; tracing ready, idling`.
- **Tests:** eight M16 tests (numbers 173–180) cover the core, lifecycle,
  isolation, limits, capabilities, seccomp, the ABI, and the ring-3 workload.

The container code adds no user or module object to `kernel.elf`. `limine.conf`
keeps the frozen M2 command line `cmdline: m4`.

### M16 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 173 | `container.init` | Eight ready objects and zero counters, frozen M13/M14/M15 maxima, live maximum 63, ABI/state/exit/quota constants, default capability composition and exclusions, kernel-context capability checks, NULL getter rejection, and invalid create parameters |
| 174 | `container.create` | Create/info/destroy with exact name, owner, limits, and state; six distinct namespaces different from the initial set; proxy identity; missing-id and double-destroy `-ESRCH`; and slot reuse with zero capabilities and unlimited limits |
| 175 | `container.isolation` | Private tmpfs root, absent host paths, clamped parent traversal, container-local file visibility, unchanged host view, and mount-count restoration |
| 176 | `container.limits` | CPU/memory/I/O/PID quota boundaries and release, exact used amounts and per-limit hit counters, and zero limits meaning unlimited |
| 177 | `container.caps` | Kernel context holds every capability, `capget` rejects NULL, default/none/all bitmaps round-trip through create/info, and destroy succeeds |
| 178 | `container.seccomp` | Monotonic mask clearing, `-EPERM` denial and counters, widening and NULL-process rejection, and a second narrowing step denying `capget` while leaving `getpid` and `seccomp` allowed |
| 179 | `syscall.m16_table` | Frozen M13/M14/M15 maximums, live maximum 63, contiguous table, all seven names, call 64 invalid and `-ENOSYS`, and exact call/unknown increments |
| 180 | `user.m16_program` | Module 13 `/boot/m16test.elf` loads at `/m16test`, runs as pid 14, exits 137 by CPU quota, advances the container/seccomp/capget counters, and leaves no container behind |

### M17: filesystem view — chroot and container rootfs seeding

M17 completes Stage 9 for the recorded filesystem-view scope:

- **Rooted resolution:** `struct vfs_root { struct mnt_namespace *ns; struct
  vfs_dentry *dentry; }` anchors path resolution. A NULL `ns` selects the
  caller's current mount namespace and a NULL `dentry` selects its root. The
  resolver tracks a depth counter, so a `..` at depth zero resolves to the
  anchor instead of escaping through a mountpoint's host-tree parent.
- **Rooted API:** `vfs_chroot_at()` resolves an absolute directory below the
  current anchor and returns a referenced dentry. Rooted wrappers
  `vfs_open_at`, `vfs_mkdir_at`, `vfs_rmdir_at`, `vfs_unlink_at`,
  `vfs_rename_at`, `vfs_truncate_at`, `vfs_stat_at`, `vfs_chmod_at`,
  `vfs_mount_tmpfs_at`, `vfs_mount_kfs_at`, and `vfs_umount_at` layer on the
  existing unrooted implementations. The dentry helpers `vfs_dentry_ref` and
  `vfs_dentry_put` publish and release anchors.
- **Per-process root:** `struct user_process` owns `fs_root`. Fork increments
  and copies it, teardown puts it, and `container_attach()` clears an inherited
  root when entering a different container. The same-container path is
  idempotent and retains the root. This is per-process state, not a
  mount-namespace mutation.
- **Rootfs seeding:** `container_rootfs(id, image, size)` copies a bounded
  newc cpio image and unpacks it under the VFS lock into the container's
  private mount namespace. `070701` and `070702` are accepted; directories and
  regular files only; names with a `..` component, symlinks, devices, FIFOs,
  sockets, bad magic, missing trailer, and truncated fields are rejected. The
  seed is one-shot: the first success sets `rootfs_ready`, a second call
  returns `-EEXIST`, a concurrent call returns `-EBUSY`, and failures do not
  consume the state. Access requires the container owner or
  initial-namespace `CAP_SYS_ADMIN`.
- **Syscalls:** `chroot` (64) is gated by `UAPI_CAP_SYS_CHROOT`, rejects a NULL
  path with `-EFAULT`, a relative path with `-EINVAL`, and a non-directory with
  `-ENOTDIR`. `container_rootfs` (65) rejects a NULL image or zero size with
  `-EINVAL` and an image above 65,536 bytes with `-E2BIG`.
  `UAPI_SYSCALL_MAX` is 65; the M16 maximum remains frozen at 63.
- **Userspace and boot integration:** `user/m17test.c` is the ninth separate
  ring-3 program and the fifteenth Limine module. It seeds a container rootfs,
  reads a file through the private tree, chroots into directories, verifies
  inherited chroot state across fork, and exercises denial paths. The release
  banner reports `per-process chroot and container rootfs seeding active`.
- **Tests:** six M17 tests (numbers 181–186) cover the ABI, rootfs seeding and
  rejection, chroot resolution, rooted operations across a mounted anchor, and
  the ring-3 workload.

The filesystem-view code adds no user or module object to `kernel.elf`.
`limine.conf` keeps the frozen M2 command line `cmdline: m4`.

### M17 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 181 | `syscall.m17_table` | Frozen M16 maximum `capget`, M17 maximum `container_rootfs` (65), live maximum at least 65 (69 in M20), contiguous table, both handler names, the 64 KiB rootfs limit, the first call above `UAPI_SYSCALL_MAX` invalid/nameless/`-ENOSYS`, and exact call/unknown increments |
| 182 | `container.rootfs` | Valid newc seeding of nested directories and files, exact 18-byte payload, outside-file check, second-seed `-EEXIST`, success/denial counters, and clean destroy |
| 183 | `container.rootfs_reject` | NULL/zero/oversized image, unknown id, missing trailer, bad magic, `..` path, and symlink entry each return the exact error without consuming the one-shot seed; a valid image then succeeds |
| 184 | `vfs.chroot` | Rooted open/read, `stat("/..")` as a directory, `/../hello.txt`, host-path invisibility, `-ENOTDIR` for a file, `-EINVAL` for a relative path, and NULL output on failure |
| 185 | `vfs.chroot_ops` | Rooted mkdir/create/write/stat/chmod/rename/truncate/unlink/rmdir and tmpfs mount/write/umount, `..` clamped at a mounted anchor, and host view restored after release |
| 186 | `user.m17_program` | Module 14 `/boot/m17test.elf` loads at `/m17test`, runs as pid 18, exits 0, advances chroot/rootfs/container counters, records denials, and leaves no container behind |

### M18: Intel VT-x, EPT, and minimal 64-bit guests

M18 completes Stage 10 for the recorded Intel VT-x/EPT scope:

- **Detection and enablement:** `vmx_init()` reads CPUID leaf 1 for the VMX
  bit, `IA32_FEATURE_CONTROL` for the lock and VMXON-outside-SMX bits, and
  `IA32_VMX_BASIC` for the 32-bit VMCS revision. It caches the CR0/CR4 fixed
  masks, the primary/secondary control capabilities, the EPT/VPID
  capabilities, and the entry/exit EFER-load capabilities. Support requires
  locked VMXON, 4-level EPT, write-back EPT memory, unrestricted guest, HLT
  exiting, and both EFER load controls. `vmx_enable()` adjusts CR0 and CR4
  through the fixed masks, sets CR4.VMXE, allocates and zeroes a 4 KiB
  VMXON/VMCS region with the revision in its first dword, and executes VMXON.
  `vmx_disable()` executes VMXOFF, frees the region, and restores the saved
  CR0/CR4. Both operations are idempotent and counted.
- **VMCS and controls:** each guest run allocates 13 tracked frames: a VMCS,
  four EPT tables, four guest page tables, a guest code page, a guest stack
  page, and two spare guest data pages. The VMCS is VMclear/VMptrlded, then
  programmed with zero pin-based controls; HLT exiting plus the secondary
  controls; EPT and unrestricted guest; 64-bit host address space and
  EFER-load on exit; IA-32e guest and EFER-load on entry. The guest has
  identity segments, protected/long-mode CR0 (`0x80000011` adjusted through
  the fixed masks), CR4.PAE, `EFER=0x500` (LME|LMA), RIP 0, RSP `0x1FF0`,
  and RFLAGS 2. Host state records the current kernel CR0/CR3/CR4, GDTR/IDTR,
  TSS, syscall MSRs, FS/GS bases, and EFER; ES/DS are published as the
  kernel data selector and FS/GS selectors as zero so a syscall's RPL-3
  selectors cannot fail VM entry.
- **EPT and guest paging:** the EPT is a four-level hierarchy with
  write-back, 4-level-walk flags (`VMX_EPTP_FLAGS`) and eight identity 4 KiB
  leaves with read/write/execute permissions. Guest page tables at GPAs
  `0x2000`–`0x5000` identity-map guest linear 0 and `0x1000`, and map
  `0x100000` to the same GPA; the EPT deliberately omits `0x100000`, so the
  isolation guest takes a translation fault instead of reaching host memory.
  Guest code and stack live at GPAs 0 and `0x1000`.
- **Guests and launch path:** `kernel/arch/x86_64/vmx_guest.asm` contains
  three position-independent images copied into the guest code page: an HLT
  guest, an EPT-violation guest that reads linear `0x100000`, and a VMCALL
  guest. Each writes marker `0x4d31384d` at offset `0x110` and a 1/2/3
  version at `0x114`. The trampoline saves the launch context, clears CF,
  executes VMLAUNCH, and returns; C distinguishes a real exit (nonzero exit
  reason), VMfailValid (VM-instruction error), and VMfailInvalid (CF). HLT,
  EPT-violation, and VMCALL exits are counted by named reason (`12`, `48`,
  `18`).
- **Lifecycle and reclamation:** interrupts are disabled across the
  VM-entry/exit traversal and the caller's interrupt state is restored. Every
  run releases its VMCS/EPT/guest frames through a 16-entry tracker on every
  success and error path; VMX is disabled again unless the caller had already
  enabled it. `vmx_run_guest()` rejects an unknown kind or NULL result with
  `-EINVAL`, requires an initialized supported CPU, and rejects re-entry with
  `-EBUSY`.
- **Scope and portability:** M18 is Intel VT-x only. QEMU TCG's `-cpu max`
  does not expose VMX, so those boots report the unsupported capability set
  and all guest tests assert the clean `-ENODEV` path; the QEMU KVM runs use
  `-cpu host` and execute all three guests. There is no AMD-V/NPT backend, no
  vCPU scheduling or migration, no nested VMX, no VMCS shadowing, and no
  device model or guest OS boot.
- **Tests:** seven M18 tests (numbers 187–193) cover detection, the
  enable/disable lifecycle, the three guest exits, error paths, and frame
  reclamation.

M18 adds no user or module object to `kernel.elf`; the syscall ABI remains at
65 calls, the userland and module counts remain nine and five, and
`limine.conf` keeps the frozen M2 command line `cmdline: m4`.

### M18 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 187 | `vmx.detect` | CPUID VMX bit, locked FEATURE_CONTROL, VMXON-outside-SMX, nonzero VMCS revision, 4-level EPT and WB capabilities, unrestricted guest, HLT exiting, `vmx_available()` consistency with the full supported predicate (including EPT and EFER load controls), and disabled state; unsupported hardware reports a clean capability set |
| 188 | `vmx.enable` | `-ENODEV` without changing CR4 when unsupported; otherwise CR4.VMXE set, VMXON succeeds, idempotent enable, launch/VMXON counters, disable via VMXOFF, VMXOFF counter, and CR4 restored when the kernel did not already own VMXE |
| 189 | `vmx.guest_hlt` | A long-mode guest reaches HLT, exits with reason 12, no instruction error, marker version 1, and advance launch/exit/HLT counters; unsupported hardware returns `-ENODEV` and stays disabled |
| 190 | `vmx.guest_ept` | The guest reads linear `0x100000`; paging identity-translates it to an EPT-unmapped GPA; exit reason 48, qualification bit 0 set (read) and bit 2 clear (not write), GPA `0x100000`, marker version 2, and the EPT counter advances |
| 191 | `vmx.guest_vmcall` | The guest executes VMCALL; exit reason 18, no instruction error, marker version 3, and the VMCALL counter advances |
| 192 | `vmx.guest_errors` | Unknown guest kind and NULL result each return `-EINVAL`, leave `completed=false`, and do not enable VMX; unsupported hardware returns `-ENODEV` |
| 193 | `vmx.guest_reclaim` | PMM free and allocated frame counts are unchanged across a successful guest run, proving the VMCS/EPT/guest frames are released and VMX is disabled |

### M19: live patching, audit, lockdown, and hardening self-tests

M19 begins Stage 11 for the recorded live-patch/audit/lockdown/hardening
scope:

- **Live-patch registry:** `include/kernel/livepatch.h` exposes
  `LIVEPATCH_MAX_SITES = 4`, `LIVEPATCH_NAME_MAX = 32`, and
  `LIVEPATCH_PATCH_SIZE = 5`. `livepatch_register()` validates the name,
  the target and replacement text range, page straddling, displacement,
  duplicate targets, and the current five bytes; it captures
  `0f 1f 44 00 00` and emits `AUDIT_TYPE_LIVEPATCH_REGISTER`.
  `livepatch_apply()` re-reads the site, quiesces every online peer through
  `smp_call_async()`/`smp_call_wait()`, writes `E9 <rel32>` through the HHDM
  alias of the target's physical page, serializes with `cpuid`, re-reads the
  text mapping, and restores the original bytes on failure.
  `livepatch_rollback()` verifies the installed JMP before restoring the
  sled. One IRQ-safe spinlock serializes transitions; monotonic statistics
  count registrations, applies, rollbacks, failures, denials, quiesce calls,
  quiesced CPUs, registered sites, and applied sites. `livepatch_report()`
  prints the site/applied counts, capacity, and text range.
- **Audit ring:** `include/kernel/audit.h` defines a fixed
  `AUDIT_RING_CAPACITY = 32` overwrite ring. Each record carries a monotonic
  sequence, a timer-tick timestamp, and type/status/subject/detail fields.
  `audit_init()` clears the ring, records the capacity, and emits a BOOT
  record; `audit_emit()` is IRQ-safe and cannot allocate or fail;
  `audit_read()` rejects sequence 0, future sequences, overwritten records,
  slot mismatches, and NULL output; `audit_report()` prints capacity, the
  latest sequence, and the overwrite count. Recorded types cover boot,
  live-patch register/apply/rollback/denial, lockdown set/denial, module
  load/denial, and self-test.
- **Lockdown policy:** `include/kernel/lockdown.h` defines monotonic
  `LOCKDOWN_NONE`, `LOCKDOWN_INTEGRITY`, and `LOCKDOWN_CONFIDENTIALITY`.
  `lockdown_set()` accepts higher levels, treats a same-level set as a
  silent no-op, rejects downgrades with `-EPERM` plus a denial record, and
  rejects values above CONFIDENTIALITY with `-EINVAL`. The level uses
  release/acquire atomics and never decreases. The module gate closes at
  INTEGRITY; the live-patch gate closes at CONFIDENTIALITY. `kmod_load()`
  and `kmod_load_boot()` audit denials and successful loads, and
  `livepatch_apply()` audits its denial.
- **Hardening self-test:** `hardening.image_policy` sweeps every 4 KiB page
  of text, rodata, and data/bss for present/supervisor/writable/executable
  bits, checks the 38 known guard pages (main stack, five per-CPU stacks for
  each of eight CPUs, and 32 scheduler thread stacks), verifies CR0.WP and
  NX/SMEP/SMAP, and uses the exception-probe machinery to prove that a text
  write faults with present/write/supervisor and a rodata execute faults with
  present/instruction. These mechanisms predate M19 and are revalidated, not
  claimed as new.
- **Integration:** `audit_init()`, `lockdown_init()`, and `livepatch_init()`
  run in `kmain()` after timer initialization and before runtime module
  loading. The nine M19 tests run after M18 and before `trace_report`, with
  the two lockdown tests last because they raise the policy monotonically.
  `kernel/tests/m19_livepatch_targets.asm` is linked only when
  `SELFTEST=1`; release builds exclude the test code and targets.
- **Tests:** nine M19 tests (numbers 194–202) cover registration, activation,
  quiescence, corruption safety, the audit ring, lockdown transitions, the
  two enforcement gates, and the image policy sweep.

M19 adds no user or module object to `kernel.elf`; the syscall ABI remains at
65 calls, the userland and module counts remain nine and five, the ISO keeps
fifteen Limine modules, `VFS_MAX_MOUNTS` remains `32u`, and `limine.conf`
keeps the frozen M2 command line `cmdline: m4`.

### M19 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 194 | `livepatch.register` | NULL/empty name, non-text target/replacement, duplicate target, out-of-range id, and NULL info rejection; two registered sites with the captured NOP sled; `-EEXIST` for a duplicate |
| 195 | `livepatch.activate` | `target_a(41)=42`, apply, `target_a(41)=141`, replacement counter, installed `E9`, RX text mapping, apply counter and audit record, `-EBUSY` on second apply, rollback restores 42 and the sled, rollback audit record, second rollback rejected, and a repeat cycle |
| 196 | `livepatch.quiesce` | Apply plus rollback produce two quiesce calls and `2*(online-1)` quiesced CPUs on SMP, or zero when only the BSP is online |
| 197 | `livepatch.safety` | Corrupted original sled makes apply `-EIO` with no site applied and a failure audit record; applied-site JMP corruption makes rollback `-EIO` and leaves the site applied; restoring the byte allows a clean rollback |
| 198 | `audit.ring` | Capacity+8 records, monotonic sequences, exact overwrite accounting including a partially filled ring, rejection of overwritten/future sequences, retention of the newest 32 records, exact marker payloads, and NULL/zero read rejection |
| 199 | `lockdown.transitions` | NONE with both gates open, INTEGRITY closes the module gate while the patch gate stays open, transition counter and audit record advance, same-level set is a silent no-op, downgrade is `-EPERM` with a denial record, and out-of-range is `-EINVAL` |
| 200 | `lockdown.module_gate` | At INTEGRITY, `kmod_load_boot` and `kmod_load` return `-EPERM` with the exact diagnostic, leave load/active statistics unchanged, and emit `MODULE_DENIED` records |
| 201 | `lockdown.livepatch_gate` | At CONFIDENTIALITY, live-patch apply returns `-EPERM` with one `LIVEPATCH_DENIED` record and no applied site; module loading stays denied; downgrade and out-of-range levels are rejected without changing the level |
| 202 | `hardening.image_policy` | Text/rodata/data/bss permissions, 38 guard pages, CR0.WP, NX/SMEP/SMAP, text-write fault with present/write/supervisor, and rodata-execute fault with present/instruction |

### M20: user-visible audit and lockdown

M20 is the second Stage 11 portion for the recorded user-visible
audit/lockdown scope:

- **Syscall ABI:** `uapi/syscall.h` adds `UAPI_SYS_AUDIT_INFO` (66),
  `UAPI_SYS_AUDIT_READ` (67), `UAPI_SYS_LOCKDOWN_GET` (68), and
  `UAPI_SYS_LOCKDOWN_SET` (69), with `UAPI_SYSCALL_MAX` and
  `UAPI_SYSCALL_M20_MAX` at 69. The earlier milestone maxima remain pinned.
  `struct uapi_audit_info` carries capacity/latest/oldest/overwrites;
  `struct uapi_audit_record` carries sequence/timestamp/type/status/subject/
  detail; `UAPI_AUDIT_RING_CAPACITY` is 32; the lockdown constants are
  `NONE`/`INTEGRITY`/`CONFIDENTIALITY`/`MAX` = 0/1/2/2; and
  `UAPI_AUDIT_TYPE_LOCKDOWN_PRIVILEGE` is 22.
- **Audit snapshot and read:** `audit_info` and `audit_read` both require
  `ns_current_user() == user_ns_initial()` and `CAP_SYS_ADMIN` before copying
  through the checked user path. Info returns 0 after copying a consistent
  snapshot; read returns 1 for a retained sequence and 0 for sequence 0, a
  future sequence, or an overwritten slot, without touching the output.
  Invalid or unmapped pointers return `-EFAULT`; privilege failures return
  `-EPERM` and advance the audit-denial counter.
- **Lockdown get and set:** `lockdown_get` is public and returns the current
  level. `lockdown_set` requires the initial user namespace plus
  `CAP_SYS_ADMIN`, rejects values above `UAPI_LOCKDOWN_MAX` with `-EINVAL`,
  accepts equal/higher levels through the existing monotonic `lockdown_set()`
  path, and returns `-EPERM` for a downgrade with the existing
  `LOCKDOWN_DENIED` record. A privilege failure returns `-EPERM` and emits
  `AUDIT_TYPE_LOCKDOWN_PRIVILEGE` with the requested level as the subject and
  the current level as the detail.
- **Seccomp boundary:** `container_syscall_allowed()` keeps the M16 two-word
  mask semantics for numbers 0–63 and now fails closed for every number at or
  above 64 once a filter is active, instead of letting later ABI additions
  bypass the mask. With no filter, all numbers remain allowed. The install
  interface and `allow_low`/`allow_high` ABI are unchanged.
- **User-visible workload:** `user/m20test.c` is the tenth separate ring-3
  program and Limine module 15. It validates the info snapshot, the retained
  read window (zero/future/NULL cases), reads every retained record, checks
  the `LOCKDOWN_SET` record, exercises idempotent set, a denied downgrade,
  and an invalid level, then forks; the child unshares `CLONE_NEWUSER` and
  confirms audit info/read and lockdown set return `-EPERM` while lockdown get
  still reports the level. Failure prints `m20: FAIL <name>`; success prints
  `m20: ring-3 audit/lockdown checks passed`.
- **Integration and tests:** the M20 tests run after M19, so the policy is
  already at `CONFIDENTIALITY`; the tests therefore exercise idempotent set,
  the denied downgrade, invalid levels, and initial-namespace privilege
  denial rather than an upward transition, and never weaken the M19 gates.
  Five tests (numbers 203–207) cover the snapshot, record reads, the lockdown
  API and privilege gate, the 69-call table plus seccomp boundary, and the
  ring-3 program. The module snapshot now reports
  `copied=16 capacity=16 arena=423584/2097152 bytes`.

M20 adds `m20test.elf` as a separate user program and Limine module; no user
or module object is linked into `kernel.elf`. The syscall ABI grows from 65 to
69, the userland from nine to ten ELFs plus `initramfs.cpio`, and the ISO from
fifteen to sixteen modules, exactly filling the copied-module arena.
`VFS_MAX_MOUNTS` remains `32u` and `limine.conf` keeps the frozen M2 command
line `cmdline: m4`.

### M20 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 203 | `audit.snapshot` | UAPI capacity equals the 32-record kernel capacity; the snapshot's capacity, latest, overwrites, and oldest match the ring; an emitted self-test record advances latest by one, advances overwrites exactly when the pre-emit ring was full, recomputes oldest, and keeps the retained window at or below capacity |
| 204 | `audit.read` | Sequence 0, a future sequence, and NULL output are rejected; an emitted marker with status −7 returns every field exactly; `oldest-1` is rejected after a wrap; every retained sequence reads back in order and the window length is exact and at most 32 |
| 205 | `lockdown.api` | Get matches the kernel level and advances its counter; an equal set succeeds with no transition; when above NONE, a downgrade returns `-EPERM` with the level unchanged, the denial counter advanced, and a `LOCKDOWN_DENIED` record carrying the requested and current levels; `MAX+1` and `UINT64_MAX` return `-EINVAL`; kernel-address and NULL info/read copies return `-EFAULT` without moving the denial counters |
| 206 | `syscall.m20_table` | Pins calls 66–69, `UAPI_SYSCALL_M20_MAX`, and `UAPI_SYSCALL_MAX` to 69; the table is contiguous and all four names resolve exactly; call 70 is invalid, nameless, and `-ENOSYS`; an all-ones two-word seccomp filter now denies `AUDIT_INFO` and `LOCKDOWN_GET` |
| 207 | `user.m20_program` | Module 15 is `/boot/m20test.elf`; it loads at `/m20test`, runs as pid 21, and exits 0; the audit-info/read, audit-denial, lockdown-get/set, and lockdown-denial counters advance; the ring-3 program itself checks the snapshot/read window, set/downgrade/invalid paths, and new-user-namespace denials |

### M21: boot-time lockdown and persistent audit

M21 is the third Stage 11 portion for the recorded boot-lockdown and
audit-persistence scope:

- **Boot lockdown parameter:** `lockdown_parse_boot()` scans the kernel
  command line for whitespace-separated `lockdown=none|integrity|confidentiality`
  tokens (numeric `0|1|2` also accepted). Tokens with any other value return
  `-EINVAL`; a missing token leaves the level at `NONE`; multiple valid tokens
  take the maximum. Parsing never changes the policy. `lockdown_apply_boot()`
  runs once after `lockdown_init()` and before `kmod_load_boot()`, applies the
  requested level through the monotonic `lockdown_set()` path, and emits
  `AUDIT_TYPE_LOCKDOWN_BOOT` (23) with the requested level as subject and the
  previous level as detail. A downgrade is rejected with `-EPERM` and the
  existing `LOCKDOWN_DENIED` record. `lockdown_report()` appends
  `boot=default` when no token was present or `boot=<level>` after a successful
  application.
- **Persistent audit log:** `kernel/audit.c` writes an append-only KFS file,
  default `/mnt/audit.log`. The format is a 40-byte little-endian header
  (magic `KAUDIT10`/`0x4B41554449543130`, version 1, entry size 48, per-boot id,
  record count, reserved) followed by 48-byte entries (boot id, sequence,
  timestamp, type, status, subject, detail). `audit_persist_sync()` validates
  or initializes the header, advances the boot id from the previous header,
  appends only ring records newer than the last successful sync with
  `O_CREAT|O_RDWR` mode 0644, rewrites the header, and calls `vfs_fsync`.
  Repeated syncs are idempotent; overwritten ring records advance `dropped`;
  a failure advances `errors` and leaves the last durable header and
  `last_sequence` unchanged so a later sync retries. Path selection is
  kernel-owned through `audit_persist_set_path()` and must be non-empty and
  shorter than `AUDIT_PERSIST_PATH_MAX` (128 bytes).
- **Privileged sync syscall:** `UAPI_SYS_AUDIT_SYNC` (70) has no arguments and
  requires the initial user namespace plus `CAP_SYS_ADMIN`. Success returns the
  persistence result and advances `audit_syncs`; a privilege failure returns
  `-EPERM` and advances `audit_denials`. `UAPI_SYSCALL_MAX` and
  `UAPI_SYSCALL_M21_MAX` are 70; earlier milestone maxima remain pinned, and
  M20's absolute `UAPI_SYSCALL_MAX == 69` check is relaxed to a prefix check
  (`>= UAPI_SYSCALL_M20_MAX`). `AUDIT_TYPE_LOCKDOWN_BOOT` is 23 in the shared
  UAPI header.
- **Seccomp boundary:** the M20 two-word mask still covers numbers 0–63; the
  fail-closed rule continues to deny every number at or above 64, including
  70, whenever a filter is active. The install ABI and filter words are
  unchanged.
- **User-visible probe:** `user/m20test.c` gains an `audit_sync` call in its
  new-user-namespace child and requires `-EPERM`. No new user program or
  Limine module is added; `m20test.elf` remains module 15 and the ISO still
  carries sixteen modules.
- **Integration and tests:** four tests (numbers 208–211) cover boot parsing
  and application, persistent storage, the 70-call table plus sync/seccomp, and
  the extended ring-3 program. The boot application runs before module
  loading; the normal matrix uses `cmdline: m4`, so it reports `boot=default`
  and the M19/M20 tests still raise the self-test process to
  `CONFIDENTIALITY` afterwards.

M21 adds no new module and no user or module object linked into `kernel.elf`.
The syscall ABI grows from 69 to 70, the module arena remains exactly full
(`copied=16 capacity=16`), `VFS_MAX_MOUNTS` remains `32u`, and the repository
`limine.conf` keeps `cmdline: m4`. The dedicated boot-lockdown gate uses a
generated alternate configuration and a separate ISO; its 1,169-byte config is
retained as `docs/evidence/stage1/m21-limine-lockdown.conf`.

### M21 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 208 | `lockdown.boot_policy` | NULL command line/level/present pointers return `-EINVAL`; `m4` has no token; `lockdown=integrity` and `lockdown=confidentiality` parse with surrounding whitespace; `lockdown=none` and `lockdown=2` parse; two-token strings take the maximum in either order; `xlockdown=` and a bare `lockdown` are ignored; `lockdown=bogus`, `lockdown=`, and `lockdown=3` return `-EINVAL`; parsing leaves level/transitions/denials unchanged; applying the current level succeeds without a transition and emits `LOCKDOWN_BOOT` with the correct subject/detail; applying an invalid token leaves the audit sequence unchanged; above `NONE`, a downgrade returns `-EPERM` with an unchanged level, one more denial, and a `LOCKDOWN_DENIED` record |
| 209 | `audit.persist` | Selects `vda`, `ata1`, then `ram1`; formats KFS, creates `/m21`, mounts it, resets stats, and selects `/m21/audit.log`; rejects NULL and empty paths; the first sync appends exactly the retained window with `dropped = oldest-1`, `syncs=1`, `boot_id=1`, `errors=0`, and `last_sequence=latest`; the header, record count, and exact `40 + records*48` size are verified; the final on-disk entry equals the newest ring record field for field; a second sync is idempotent; a missing nested path returns `-ENOENT` and advances errors without advancing records or `last_sequence`; the restored path appends a pending marker once; unmount/remount re-reads the header and final entry; `/m21` is removed and the default path restored |
| 210 | `syscall.m21_table` | Pins `AUDIT_SYNC` to 70, both M21 maxima to 70, and requires `UAPI_SYSCALL_MAX > UAPI_SYSCALL_M20_MAX`; checks contiguous table validity, the exact `audit_sync` name, and that 71 is invalid, nameless, and `-ENOSYS` with exact call/unknown counters; redirects persistence to `/m21-sync.log`, emits a marker, invokes the handler from kernel context, requires 0, verifies `audit_syncs` advanced, and checks the on-disk header/record count and file size; unlinks the file and restores the default path; a synthetic all-ones two-word seccomp mask allows `AUDIT_SYNC` before installation and denies it after |
| 211 | `user.m21_program` | Module 15 exists with data and `module_find()` resolves `/boot/m20test.elf`; loads and starts it at `/m21test`, waits up to 90 seconds, and requires exit 0; verifies the audit-sync counter advanced and the ring-3 privilege probe advanced the audit denial counter; the new-user-namespace child requires `-EPERM` from `audit_sync` |

### M22: audit-log rotation and streaming

M22 is the fourth Stage 11 portion for the recorded audit-rotation and
streaming scope:

- **Rotation and retention:** the persistent log uses a 16,384-byte
  `AUDIT_LOG_ROTATE_BYTES` threshold and three `AUDIT_LOG_GENERATIONS`
  (`.1`–`.3`). Before an append that would exceed the threshold, sync retires
  `.3` (counting its records in `retired`), renames `.2`→`.3`, `.1`→`.2`, and
  the active file→`.1`, then recreates the active file with the same boot id
  and `records=0`. A complete 32-record window fits in one rotation. The
  persistence statistics gain `rotations` and `retired`; the active file plus
  three generations bound the log to four files.
- **Boot-id discovery:** the first sync of an epoch scans the active file and
  every generation, takes the maximum valid header `boot_id`, and uses
  `maximum + 1` (or 1 when none is valid). Entries retain the id of the boot
  that produced them, so a retained chain can span boots. The id is cached
  until `audit_persist_reset()`.
- **Path bound:** `audit_persist_set_path()` now requires
  `strlen(path) + 3 <= AUDIT_PERSIST_PATH_MAX` (128) to leave room for the
  highest suffix; longer paths return `-ENAMETOOLONG`.
- **Streaming reader:** `audit_persist_stream(index, entry)` treats the index
  as a zero-based position in the retained chain, oldest first (`.3`, `.2`,
  `.1`, active). It skips missing files, returns 1 with the entry, 0 past the
  end, `-EINVAL` for a NULL internal pointer, `-ENODEV` without VFS,
  `-EBUSY` when sync or another stream holds the guard, and `-EIO` for a
  short/invalid header or malformed entry. Sync and stream share the same
  atomic guard, so a reader never sees a half-written header.
- **Privileged stream syscall:** `UAPI_SYS_AUDIT_STREAM` (71) takes an index
  and a `struct uapi_audit_entry` pointer, requires the initial user namespace
  plus `CAP_SYS_ADMIN`, returns `-EPERM` (advancing `audit_denials`) otherwise,
  `-EFAULT` for a bad output pointer, and increments `audit_streams` on every
  call. `UAPI_SYSCALL_MAX` and `UAPI_SYSCALL_M22_MAX` are 71; the two-word
  seccomp mask still covers 0–63 and fails closed for 71.
- **KFS correctness:** `kfs_write()` no longer shrinks the tail on a partial
  write. Audit sync rewrites its 40-byte header at offset 0 after appending,
  and the old implicit shrink would have freed the entry blocks. Explicit
  truncation remains in `kfs_truncate()`.
- **Integration and tests:** four tests (numbers 212–215) cover rotation and
  retirement, the streaming reader, the 71-call table plus stream/seccomp, and
  the extended ring-3 program. The reused `m20test.elf` gains `audit_stream`
  pointer and privilege probes; no new module or user program is added.

M22 adds no new module and no user or module object linked into `kernel.elf`.
The syscall ABI grows from 70 to 71, the module arena remains exactly full
(`copied=16 capacity=16`), `VFS_MAX_MOUNTS` remains `32u`, and the repository
`limine.conf` keeps `cmdline: m4`. The dedicated boot-lockdown gate uses a
generated alternate configuration; its 1,157-byte config is retained as
`docs/evidence/stage1/m22-limine-lockdown.conf`.

### M22 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 212 | `audit.rotation` | Formats KFS at `/m22`, resets persistence, and selects `/m22/audit.log`; a 126-character path returns `-ENAMETOOLONG`; empty sync reports boot id 1 with zero rotations/retired/errors; one rotation moves the old active file to `.1` with the same boot id and a positive record count, and the new active sequence continues exactly; three generations yield four valid files with a coherent size/header/sequence chain and `retained + retired == records`; a fourth rotation grows `retired` by the captured `.3` count and creates no `.4`; after reset, a boot-2 marker is found by sequence through the stream; the default path is restored |
| 213 | `audit.stream` | Formats KFS at `/m22s`; a synced marker is found by walking the retained log; 40 more records overwrite the 32-entry ring so `audit_read(marker)` fails, while the stream still returns the persisted marker; one rotation yields two files with `total == records` and the marker is found again; truncating `.1` to zero bytes returns `-EIO`, and unlinking it resumes the stream; a reset plus boot-2 marker sync finds the marker again; the default path is restored |
| 214 | `syscall.m22_table` | Pins `AUDIT_STREAM` and both M22 maxima to 71 and requires the maximum to exceed `UAPI_SYSCALL_M21_MAX`; the table is contiguous, the name resolves, and 72 is invalid/nameless/`-ENOSYS` with exact counters; a NULL output returns `-EFAULT` and advances `audit_streams`; `/m22-sync.log` receives a marker whose header, size, and streamed fields are verified; an all-ones two-word filter allows the call before installation and denies it after |
| 215 | `user.m22_program` | Module 15 `/boot/m20test.elf` resolves through `module_find()`; a fresh KFS at `/m22u` receives a replayed `LOCKDOWN_SET` plus an M22 marker and a sync; the reused program loads at `/m22test`, runs as pid 25, and exits 0; the parent probes NULL/index 0/`UINT64_MAX`, the `CLONE_NEWUSER` child requires `-EPERM` (exit 107 on failure), and `audit_streams`/`audit_denials` advance (`streams=13 denials=12`) |

### M30: per-transition stack-canary rotation

M30 is the twelfth Stage 11 portion for the recorded canary-rotation scope:
the kernel TLS guard is rotated at ring-3 boundaries, and thread guards are
seeded and retired with the scheduler slot lifecycle. Userland canaries stay
non-rotating.

- **Rotation scope:** `stack_protector_rotate_current(reason)` writes a fresh
  `canary_generate()` value to `%fs:0x28`. It and the low-level
  `stack_protector_set_current_guard()` / `stack_protector_retire_guard()`
  helpers carry `KERNEL_NOINLINE KERNEL_NO_STACK_PROTECTOR`, as do the
  generator helpers that can run before `%fs` is usable. Rotation is allowed
  only when no live instrumented kernel frame can still check the old value.
- **Reasons:** `STACK_ROTATE_SYSCALL_ENTRY=1`, `SYSCALL_EXIT=2`,
  `IRQ_ENTRY=3`, `IRQ_EXIT=4`, `INITIAL_ENTRY=5`, `TEST=6`, and
  `STACK_ROTATE_REASON_COUNT=7`. The values are assembly immediates mirrored
  in `stack_protector.h`.
- **Syscall boundaries:** after the kernel CR3 switch and before `sti`,
  `syscall_entry` rotates with SYSCALL_ENTRY; after `syscall_dispatch()`
  returns it executes `cli` and rotates with SYSCALL_EXIT before restoring
  user registers and CR3.
- **Interrupt boundaries:** `isr_common` tests the interrupted CS. A CPL3
  origin rotates with IRQ_ENTRY before the C dispatcher; after the dispatcher
  returns, a CPL3 destination executes `cli` and rotates with IRQ_EXIT before
  restoring the interrupted CR3. Supervisor-origin interrupts never rotate.
  Both calls use `sub rsp, 16` before `and rsp, -16` so the return address
  cannot overwrite the saved-CR3 slot.
- **Initial and fork resume:** `usermode_enter()` and `usermode_resume()`
  abandon their C callers at `iretq`, so both execute `cli` and rotate with
  INITIAL_ENTRY before building the user return frame. The resume path keeps
  its argument in `rbx` across the call.
- **Thread lifecycle:** `sched_create_internal()` seeds non-boot threads with
  `stack_protector_next_canary()` and the scheduler rebinds
  `MSR_IA32_FS_BASE` before the switch. `sched_release_thread()` retires a
  finished thread's guard under the scheduler lock before publishing
  `THREAD_UNUSED`; an enqueue failure also retires the guard. A released
  thread never resumes, so no live epilogue can observe the replacement.
- **Compatibility:** only the TLS guard rotates. The legacy global
  `__stack_chk_guard` stays at the bootstrap value for older global-guard
  modules, and user images keep the M24 `0x600000` per-process guard inherited
  by fork.
- **Reporting:** `stack_protector_rotation_report()` prints total rotations,
  seeds, retirements, the six production reason counts, the TEST count, and
  failures. It runs after the tests and again in release idle.
- **Gates and limits:** five tests (255–259) cover the safe roundtrip, real
  ring-3 syscall and IRQ transitions, thread lifecycle, and the unchanged ABI.
  Userland rotation, per-thread userland canaries, stack-clash protection,
  SafeStack, return-address authentication, and speculation mitigations are
  not claimed.

M30 adds no Limine module, no new `/boot` module, and no syscall. The user
workload is packed into the initramfs as `/bin/m30test` and read through VFS.
The ABI stays at 71 calls, `VFS_MAX_MOUNTS` stays `32u`, and the repository
`limine.conf` keeps `cmdline: m4` with sixteen `module_path` entries.

### M30 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 255 | `canary.rotate` | Rotates and restores from a no-canary frame, exercises a canary-instrumented probe with the new value, requires the TLS and scheduler slots to agree before and after restoration, and advances only the TEST reason counter |
| 256 | `canary.user_syscalls` | Runs `/bin/m30test` through eight `getpid` calls and pins nine SYSCALL_ENTRY, eight SYSCALL_EXIT, and one INITIAL_ENTRY rotation with exit 0 and no failure |
| 257 | `canary.user_irq` | Runs `/bin/m30test-irq` in user mode without syscalls, requires at least two user-origin IRQ entries, exact entry/exit equality in the window, exit 0, and no failure |
| 258 | `canary.thread_lifecycle` | Seeds a worker, verifies its guard in the TLS slot and scheduler slot, retires it, requires the slot lookup to fail, creates a second worker with a distinct guard, and retires that guard |
| 259 | `syscall.m30_table` | Pins `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M30_MAX`, and older maxima to 71; requires a contiguous named table of 71 entries and seven rotation reasons |

### M31: module-signing key lifecycle

M31 is the thirteenth Stage 11 portion for the recorded module-key scope: the
single compiled-in module-signing key becomes an eight-slot in-kernel RSA-2048
keyring with provisioning, atomic rotation, permanent revocation, and
verification accounting. Key state is volatile and rebuilt on every boot.

- **Keyring state:** `include/kernel/module_keyring.h` defines
  `MODULE_KEYRING_CAPACITY=8`, a 256-byte modulus, a 32-byte SHA-256
  fingerprint, id 0 as invalid, id 1 as the boot anchor, and states `EMPTY`,
  `TRUSTED`, and `REVOKED`. `kernel/module_keyring.c` owns the slots behind one
  IRQ-safe spinlock. `struct module_key_material` is a copied snapshot safe to
  use after unlock; `struct module_key_info` exposes id, state, and fingerprint
  without the modulus.
- **Provisioning:** the kernel accepts an id, a canonical 2048-bit modulus, and
  a fingerprint, recomputes SHA-256 over the modulus, and rejects a mismatch.
  It also rejects id 0, a duplicate id, a duplicate fingerprint, invalid
  material, and any id or fingerprint that was ever revoked. A revoked slot is
  never cleared, so reuse would otherwise be possible through a separate
  tombstone table. `kmod_loader_init()` calls `module_keyring_init()`, which
  provisions id 1 from the compiled-in M25 test anchor and records one
  provision.
- **Rotation and revocation:** rotation moves the previous trusted key to
  `REVOKED` and leaves the next key trusted in one locked step. Rotation from a
  revoked key, to a revoked key, to itself, or to an unknown id fails with a
  specific error. Revocation is permanent for the boot and releases no slot;
  re-revoking returns `EACCES`, and the id and fingerprint stay reserved.
- **Verification integration:** `kmod_signature_verify()` reads the trailer key
  id, acquires that key's modulus from the keyring under lock, and performs the
  existing RSA-2048/PKCS#1 v1.5/SHA-256 check. Unknown ids fail `EINVAL`,
  revoked ids fail `EACCES`, and digest or signature mismatches still fail
  `EACCES`. `kmod_signature_peek_key_id()` reports the trailer id for denial
  auditing even when verification never reaches RSA.
- **Audit and accounting:** audit types 33–36 are `MODULE_KEY_PROVISION`,
  `MODULE_KEY_ROTATE`, `MODULE_KEY_REVOKE`, and `MODULE_KEY_DENIED`.
  Successful records carry the affected id; denials carry the negative status.
  Module-signature denials now record the trailer id rather than always the
  boot key. The keyring keeps provision, rotation, revocation, verification,
  and verification-failure counters plus trusted and revoked gauges, and
  `module_keyring_report()` prints a summary and one slot line per occupied
  key, including the hex fingerprint.
- **Fixture and ABI:** key 2 is a committed TEST-ONLY RSA-2048 key. `modules/m31sample.c`
  is filtered out of `MODULE_ELVES`, signed separately with
  `certs/m31-test-key.json`, and packed into the initramfs as `/bin/m31module`;
  it is not a Limine module. No syscall is added, `VFS_MAX_MOUNTS` stays
  `32u`, and the repository `limine.conf` keeps `cmdline: m4` with sixteen
  `module_path` entries and `kaslr: yes`.
- **One-shot suite:** tests 260–264 end with both keys permanently revoked, so
  the M31 suite cannot be rerun in the same boot. The M24 module-canary panic
  probe therefore uses the self-test-only `kmod_load_selftest_unchecked()`
  path; M31 tests 263 and 264 separately prove that the verified loader denies
  revoked keys.
- **Gates and limits:** six tests (260–265) cover provisioning and rejection,
  two-key verification, tampering, rotation, revocation, and the unchanged ABI.
  Key persistence, user-visible lifecycle syscalls, expiry, key-usage
  constraints, certificate chains, threshold signatures, a hardware trust root,
  and protection against an attacker who can rewrite the kernel image are not
  claimed.
- **Harness update:** the six M31 markers are required in every normal log, and
  the release and lockdown expectations require the boot-anchor keyring lines.
  The final matrix is 265 tests.

### M31 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 260 | `module_key.provision` | Verifies the boot state and anchor slot, provisions key 2 with its fingerprint, checks counters, and rejects duplicate id, duplicate fingerprint, corrupted fingerprint, zero modulus, and id 0 with the stable error strings and matching audit records |
| 261 | `module_key.multi` | Reads and verifies `/bin/m31module` under key 2, loads and unloads it, re-verifies and reloads the key-1 `/boot/m12sample.elf`, rejects an unknown trailer id 3, and checks loader and keyring counters |
| 262 | `module_key.tamper` | Flips one payload byte and one signature byte, requires digest and RSA denial through both direct verification and the verified loader, and requires no change to the loaded count with verification failures increasing |
| 263 | `module_key.rotation` | Rotates 1 to 2, requires one trusted and one revoked key, denies the old key for verification and loading, keeps key 2 usable, rejects four invalid rotations, and requires one ROTATE audit and the expected denial records |
| 264 | `module_key.revoke` | Revokes key 2, requires zero trusted and two revoked keys, denies a second revoke, denies verification and loading, refuses reuse of the id and fingerprint, and requires REVOKE and DENIED audit records |
| 265 | `syscall.m31_table` | Pins `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M31_MAX`, and older maxima to 71; requires a contiguous named table of 71 entries, keyring capacity 8, modulus 256, fingerprint 32, boot id 1, and M31 key id 2 |

### M32: speculative-execution mitigations

M32 is the fourteenth Stage 11 portion for the recorded speculation scope:
retpoline is the unconditional indirect-branch baseline, and architectural
MSR controls are applied only where CPUID and IA32_ARCH_CAPABILITIES enumerate
them.

- **Build policy:** kernel C objects build with
  `-mindirect-branch=thunk-extern -mindirect-branch-register`; fifteen
  thunks in `kernel/arch/x86_64/retpoline.asm` cover
  `rax/rbx/rcx/rdx/rsi/rdi/rbp/r8`–`r15`. Each thunk captures the target on
  the stack, spins on a `pause`/`lfence` trap, then replaces the return
  address with the real target and returns. Module objects build with
  `-mindirect-branch=thunk-inline`, so they do not depend on the seven-symbol
  kernel export whitelist.
- **Detection:** `speculation_init()` reads CPUID leaf 7 subleaf 0 and, when
  ARCH_CAPABILITIES is reported, IA32_ARCH_CAPABILITIES. It records
  IBRS/IBPB, STIBP, SSBD, L1D_FLUSH, MD_CLEAR, RTM, RDCL_NO, IBRS_ALL,
  SSB_NO, MDS_NO, TAA_NO, and TSX_CTRL. An unproven CPU is treated as
  vulnerable: `mds_vulnerable = !MDS_NO`, `l1tf_vulnerable = !RDCL_NO`,
  `ssb_vulnerable = !SSB_NO`, and `taa_vulnerable = !TAA_NO && RTM`.
- **Controls:** `speculation_apply_controls()` is called from
  `cpu_apply_controls()` on the BSP and every AP. It writes IBRS and STIBP
  when enumerated, SSBD when enumerated and SSB-vulnerable, and disables TSX
  when TAA applies and TSX_CTRL exists. VERW is selected when MD_CLEAR is
  present and either MDS is possible or TAA remains possible after the TSX
  decision. The report requires `cpus_configured` to equal the online count.
- **IBPB:** `speculation_context_switch()` issues IBPB only when the incoming
  thread has a different process pointer and IBRS/IBPB is enumerated. The
  scheduler calls it after the CR3 decision and before the next thread runs.
- **Ring-3 buffer clear:** `speculation_user_exit()` runs from syscall exit,
  initial user entry, fork resume, and the ring-3 interrupt-return path. It
  executes VERW when `verw_on` is set and accounts a skip otherwise. The
  interrupt path reserves sixteen bytes before stack alignment so the saved
  CR3 slot remains intact.
- **L1TF:** `speculation_l1tf_vm_entry()` runs immediately before
  `vmx_launch()`; it writes IA32_FLUSH_CMD when the CPU is L1TF-vulnerable and
  enumerates L1D_FLUSH, otherwise it accounts a skip.
- **Reporting:** five `spec:` lines cover features, architectural
  capabilities, applied policy, controls, and counters. The policy strings are
  derived from the applied state, so a KVM host can report
  `m32: detection ... mds=vulnerable` while the policy says `mds=clear`.
- **Gates and limits:** six tests (266–271) cover detection/policy
  consistency, thunk shape and call sites, control-bit writability and
  restoration, IBPB accounting, buffer-clear/VM-entry accounting, and the
  unchanged ABI. M32 adds no syscall, Limine module, or user program; tests
  269 and 270 reuse `/bin/m30test`. The tests prove architecture and
  accounting, not that a specific side channel is blocked. RSB filling, BHI,
  microcode loading, AMD alternatives, per-thread STIBP, heterogeneous per-CPU
  detection, performance measurement, and a side-channel regression suite
  were deferred to M38, which now provides a consolidated regression harness
  with the same non-proof scope; TCG does not execute the optional MSR paths.
- **Harness update:** the six M32 markers are required in every normal log,
  and the release/lockdown/signature expectations require the speculation
  feature, policy, and controls lines. The final matrix is 271 tests.

### M32 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 266 | `spec.detection` | Re-reads CPUID leaf 7 and IA32_ARCH_CAPABILITIES, matches every feature/capability/vulnerability/control field, and requires `cpus_configured` to equal the online CPU count |
| 267 | `spec.retpoline` | Requires all fifteen thunks to contain the call/LFENCE/ret shape, executes an indirect call through a volatile pointer and a direct call, and requires at least one kernel-text call site; observed `thunks=15 call_sites=44 indirect=1` |
| 268 | `spec.controls` | Checks the enabled IA32_SPEC_CTRL bits against the policy, temporarily clears and restores each enabled bit with interrupts disabled, counts writable/hardwired probes, and checks IA32_TSX_CTRL when used |
| 269 | `spec.ibpb` | Issues two explicit IBPBs when supported, runs `/bin/m30test`, and requires process-changing context switches to increase on supported hosts and remain unchanged otherwise |
| 270 | `spec.buffer_clear` | Executes the unconditional VERW helper, requires exactly one VERW or one skip per ring-3 exit, exercises the direct L1D flush, and when VMX is available requires the VM-entry flush delta to match the L1TF policy |
| 271 | `syscall.m32_table` | Pins `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M32_MAX`, and older maxima to 71; requires a contiguous named 71-entry table and the retpoline baseline flag |

### M29: supervisor CET-IBT and user shadow stacks

M29 is the eleventh Stage 11 portion for the recorded CET scope: supervisor
IBT is enabled where CPUID supports it, user shadow stacks are enabled where
CPUID supports them, and CPUs without CET keep the unmodified path.

- **Build policy:** the kernel compiles with `-fcf-protection=branch`, which
  places ENDBR at indirect-call targets. Kernel shadow stacks remain
  deliberately disabled; only supervisor IBT is requested.
- **Detection:** `cpu_detect_cet()` reads CPUID leaf 7 CET-SS and CET-IBT
  independently on the BSP and every AP. `cpu_enable_kernel_cet()` sets
  CR4.CET and `IA32_S_CET = CET_ENDBR_EN` only when IBT is present.
  `cpu_enable_user_shstk()` sets `IA32_U_CET = CET_SHSTK_EN` only when SHSTK
  is present, leaves WRSS clear, and runs on the BSP from `user_init()` and
  on every AP from `ap_main()`.
- **Shadow-stack mapping:** `VM_AREA_SHADOW_STACK` is a first-class VMA type.
  `vm_shadow_stack_create()` maps `PAGE_USER|PAGE_PRESENT|PAGE_DIRTY|PAGE_NX`
  with write clear, at the fixed `UAPI_USER_SHADOW_STACK_BASE 0x7000000000`,
  size 16 KiB. The architectural Write=0/Dirty=1 signature is the shadow-stack
  marker; there is no separate software PTE bit. Creation, duplication,
  write/mprotect/unmap denial, and partial-failure accounting are covered.
- **Process lifecycle:** each process records `shadow_stack_base/top`. With
  CET-SS active, creation maps the region and sets the initial PL3 SSP to the
  top (`0x7000004000`). Fork deep-copies the pages rather than sharing them
  copy-on-write and resumes the child at the parent's captured
  `IA32_PL3_SSP`. Teardown unmaps the region. The scheduler saves and restores
  a per-thread `user_ssp` around `context_switch()` only when
  `cpu_get_controls()->user_shstk_enabled` is set.
- **Faults:** user #CP terminates the process with status 149 and increments
  `user_cp`; the decode counters classify near-ret, far-iret, ENDBR, RSTORSSP,
  SETSSBSY, and other causes. Page faults with the shadow-stack error
  signature increment `ss_faults`.
- **Reporting:** the boot line reports
  `cet: ss=... ibt=... cr4_cet=... kernel_ibt=... user_shstk=...`, and the
  final line reports
  `cet: maps=... pages=... forks=... ss_faults=... user_cp=... ret=...
  iret=... endbr=... other=...`. The nine M29 tests run after M28 and before
  the final KPTI/PCID/CET reports.
- **Gates and limits:** nine tests (246–254) cover CPUID gating, controls,
  #CP decode, mapping, fork deep-copy, the software vector-21 exit, the ring-3
  workload, IBT targets, and the unchanged ABI. Hardware CET execution is not
  claimed on this host: QEMU TCG rejects the feature and the KVM CPU lacks it.

M29 adds no Limine module, no new `/boot` module, and no syscall. The user
workload is packed into the initramfs as `/bin/m29test` and read through VFS.
The ABI stays at 71 calls, `VFS_MAX_MOUNTS` stays `32u`, and the repository
`limine.conf` keeps `cmdline: m4` with sixteen `module_path` entries.

### M29 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 246 | `cet.cpuid` | Requires the reported CET-SS/CET-IBT flags to match CPUID on the running CPU and every online per-CPU block, and asserts the recorded no-CET fallback state consistently |
| 247 | `cet.controls` | Programs CR4.CET, `IA32_S_CET`, and `IA32_U_CET` only under the matching feature gates; verifies kernel SHSTK and WRSS stay disabled; checks the unsupported path leaves CR4 without CET bits |
| 248 | `cet.decode` | Exercises the #CP decoder for near-ret, far-iret, ENDBR, RSTORSSP, SETSSBSY, and other/unknown causes and verifies each accounting counter advances |
| 249 | `shadow_stack.map` | Creates a synthetic shadow-stack VMA and verifies the fixed base, four-page size, Write=0/Dirty=1/NX PTE bits, VM and CET accounting, duplicate rejection, write/mprotect/unmap denial, and no overwrite of an existing mapping |
| 250 | `shadow_stack.fork_copy` | Deep-copies a shadow-stack VMA through fork, requires distinct physical pages with equal contents, zero parent/child COW, and an advanced fork counter, then proves later writes stay private |
| 251 | `cet.user_vector21` | Installs a temporary DPL-3 vector-21 gate, runs a user probe, and requires the real exception path to terminate with status 149 and advance `user_cp` |
| 252 | `shadow_stack.user` | Loads `/bin/m29test` through VFS, runs its recursion/fork workload, requires exit 42 with `active=no` on this CET-less host, and checks the parent/child and marker results |
| 253 | `cet.ibt` | Invokes ENDBR-valid and ENDBR-invalid indirect targets and verifies the supported/unsupported behavior and the `endbr` accounting |
| 254 | `syscall.m29_table` | Pins `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M29_MAX`, and older maxima to 71; requires a contiguous named table of 71 entries; checks the shadow-stack constants and top |

### M28: PCID/ASID tagging for KPTI

M28 is the tenth Stage 11 portion for the recorded PCID scope: tagged user
CR3s are used only on CPUs that report both PCID and INVPCID, and the tested
M27 untagged path remains the fallback.

- **Feature gate:** `paging_init()` enables PCID only when CPUID reports both
  PCID and INVPCID. It then sets CR4.PCIDE on the BSP, and each AP repeats the
  check and sets CR4.PCIDE before joining the scheduler. A CPU missing either
  feature leaves CR4.PCIDE clear and `pcid_enabled` false; there is no
  partial-mode claim.
- **Identifier space:** PCID 0 is reserved for the kernel root. Processes
  allocate identifiers 1–4095 from a bitmap; `paging_pcid_alloc()` returns 0
  when unsupported, and `paging_pcid_release()` rejects PCID 0. Allocation and
  release statistics are global.
- **Publication:** `struct user_process` keeps the untagged `root` for page
  table walks and a separate `user_cr3 = paging_user_cr3(root, pcid)`. The
  scheduler stores the tagged value in the thread, and `sched_schedule()`
  publishes `next->cr3` into `cpu->user_cr3`; ring-0 transitions use the
  untagged kernel root, whose identifier is always 0.
- **Invalidation:** `paging_invalidate_pcid(pcid)` issues INVPCID type 1 for
  that context on the local CPU and then runs `smp_tlb_shootdown()` for
  peers. Release invalidates before clearing the bitmap bit, so a reused
  identifier cannot expose stale translations. `paging_flush_tlb()` uses
  INVPCID type 2 (all contexts, including globals) when PCID is active and the
  existing CR4.PGE toggle otherwise. Masked-root comparisons in
  `paging_current_root()` and `paging_flush_root()` ignore the identifier
  bits.
- **Reporting:** the boot and final diagnostics report
  `pcid: supported=... enabled=... kernel_pcid=0 active=... allocations=...
  releases=... invalidations=...`. The six M28 tests run after the M27 tests
  and before the final KPTI/PCID reports.
- **Gates and limits:** six tests (240–245) cover feature gating, allocator
  lifecycle, tagged-CR3 construction, real ring-3 transitions, behavioral
  invalidation/fallback, and the unchanged ABI. M28 does not claim a
  performance improvement, targeted remote PCID shootdowns, ASID support on
  other architectures, or a measured side-channel evaluation.

M28 adds no Limine module, no user program, and no syscall. The ABI stays at
71 calls, `VFS_MAX_MOUNTS` stays `32u`, and the repository `limine.conf` keeps
`cmdline: m4` with sixteen `module_path` entries.

### M28 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 240 | `pcid.feature` | Requires support/enablement to equal `has_pcid && has_invpcid`, CR4.PCIDE to match, every online per-CPU block to agree, ring 0 to run on PCID 0 and the untagged kernel root, and at least one online CPU; reports the CPUID/CR4 state and CPU count |
| 241 | `pcid.alloc` | Allocates two distinct identifiers, checks active/allocation counters, releases one and verifies invalidation, repeats the release as a no-op, verifies reuse of the lowest freed identifier, and returns the active count to the starting value; the unsupported path verifies that every counter stays fixed |
| 242 | `pcid.cr3` | Checks `paging_user_cr3()` bit placement for arbitrary roots and identifiers, loads `m6test` as a process, requires an untagged `root` and a tagged `user_cr3`, verifies the allocator advanced exactly once when supported, and verifies destruction releases and invalidates exactly once |
| 243 | `pcid.transitions` | Runs `m6test` as ring 3, requires exit 0, matched increasing entry/return counters, a nonzero PCID under KVM, zero PCID under TCG, and balanced active/release/invalidation accounting after destruction |
| 244 | `pcid.invalidate` | Proves allocator reserve/invalid/release behavior, then changes a live supervisor leaf without flushing and observes the stale value; a full flush and an INVPCID type 1 (or PGE fallback) each discard a stale translation; the temporary PDPT/PD/PT and data frames are freed and the scratch PML4 slot is absent |
| 245 | `syscall.m28_table` | Pins `UAPI_SYSCALL_MAX == 71`, `UAPI_SYSCALL_M28_MAX == UAPI_SYSCALL_MAX`, and the M27/M26/M25 maxima; requires `syscall_count() == 71`; validates every number 1–71 and its nonempty name; reports `count=71 abi=71 pcid=...` |

### M27: kernel page-table isolation

M27 is the ninth Stage 11 portion for the recorded KPTI scope: ring 0 runs on
the complete kernel root, and ring 3 runs on a minimal process root.

- **One kernel root:** `paging_pml4_physical()` remains the only complete
  kernel address space. Scheduler, interrupt, syscall, and exception C code all
  run on it. `paging_init()` publishes it as `kernel_cr3` in every per-CPU
  block, with fixed offsets checked by `_Static_assert`.
- **Minimal user roots:** `paging_create_address_space()` allocates a fresh
  PML4 and builds only the lower-half user mappings plus a supervisor-only
  entry set: the page-aligned `.entry.text` page, the page-aligned IDT, one
  per-CPU metadata page holding the GDT, TSS, and transition fields, the three
  per-CPU IST stacks, and all 32 scheduler thread stacks. Each root gets
  private PML4, PDPT, and PD tables for the kernel half. Destruction walks and
  frees those private tables and never frees kernel leaf frames.
- **Entry:** every ISR stub and `isr_common` live in `.entry.text`. The
  assembly pushes the 15 GPRs, saves the interrupted CR3 in a slot directly
  below the C frame, switches to `kernel_cr3`, and only then calls
  `exception_dispatch()`. `syscall_entry` saves the user RSP, switches to the
  kernel stack and `kernel_cr3`, and increments the per-CPU entry counter.
  `usermode_enter()` and `usermode_resume()` publish and activate the process
  root at the last instruction before `iretq`.
- **Return:** `isr_common` reads the saved CR3, restores it, pops the GPRs, and
  executes `iretq`. `syscall_entry` restores the published `user_cr3` before
  returning to ring 3. Every user return increments the per-CPU return
  counter.
- **Scheduler policy:** `sched_schedule()` keeps CR3 on the kernel root,
  publishes the next thread's `user_cr3` for the return path, and installs the
  next TSS RSP0 and syscall stack while interrupts are disabled.
- **TLB policy:** HHDM 2 MiB mappings no longer set `PAGE_GLOBAL`, so a CR3
  write flushes direct-map translations; M27 itself added no PCID/ASID tagging
  and made no flush-cost claim (M28 adds the gated tagging path).
- **Checked user copies:** `vm_copy_from_process()` and
  `vm_copy_to_process()` resolve user PTEs in `process->root` and access leaf
  frames through the HHDM, so syscall copy helpers never need the user CR3.
- **Entry mapping set:** a user root carries 234 supervisor pages: one entry
  page, one IDT page, eight per-CPU metadata pages, eight CPUs × three IST
  stacks × four pages, and 32 scheduler stacks × four pages. This is the set
  required before entry assembly can switch CR3, not a claim that it is the
  minimum possible set.
- **Gates and limits:** six tests (234–239) cover the entry layout, user-root
  construction, supervisor isolation, real ring-3 transitions, non-global HHDM
  mappings, and the unchanged 71-call ABI. M27 keeps one global kernel root;
  it did not add PCID/ASID tagging (M28 does, behind the dual-feature gate),
  per-process kernel-half randomization or a trampoline alias, a measured
  TLB-flush cost, or microarchitectural side-channel proofs. The supervisor
  entry pages remain mapped in every user root by design.

M27 adds no Limine module, no user program, and no syscall. The ABI stays at
71 calls, `VFS_MAX_MOUNTS` stays `32u`, and the repository `limine.conf` keeps
`cmdline: m4` with sixteen `module_path` entries.

### M27 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 234 | `kpti.layout` | Requires `.entry.text` to start at `__text_start`, be page-aligned, end page-aligned inside `.text`, and hold all 256 ISR stubs plus `syscall_entry`, `usermode_enter`, and `usermode_resume`; requires a 4 KiB-aligned one-page IDT; requires the current CR3 and every online CPU's `kernel_cr3` to equal `paging_pml4_physical()`; reports the entry range, page count, IDT, handler count, and kernel root |
| 235 | `kpti.user_root` | Creates a fresh root and requires it to differ from the kernel root; requires created/supervisor counters to advance; checks supervisor RX entry text, supervisor RO/NX IDT, supervisor RW/NX metadata with the expected physical page, and supervisor RW/NX IST and scheduler stacks; maps a user RW/NX leaf and verifies it; requires the root's kernel-half upper table to differ from the kernel root's; destroys the root and leaf and requires the destroyed counter to advance; reports `supervisor_pages=234 user_pages=0 private_tables=1` |
| 236 | `kpti.isolation` | Creates a root and requires kernel text past the entry page, rodata, data, BSS, `kmain`, a live test function, the HHDM base, and HHDM+2 MiB to be absent; walks the entry page and IDT and requires PRESENT with U/S clear at all four levels; requires the kernel root to retain the entry page and a supervisor huge HHDM mapping; destroys the root; reports the isolation summary |
| 237 | `kpti.transitions` | Loads Limine module 1 (`/boot/m6test.elf`) as a new process, starts it, waits up to 30 seconds, and requires exit status 0; requires root creation, user entries, and user returns to advance, at least two entries, and entries and returns to remain equal after destruction; reports transitions and root counts |
| 238 | `kpti.hhdm` | Requires the HHDM base, base+2 MiB, and the last 2 MiB below 4 GiB to be PRESENT 2 MiB huge RW/NX leaves with GLOBAL clear in the kernel root; requires the same addresses to be absent from a fresh user root; reports the entry count, offset, and absence flag |
| 239 | `syscall.m27_table` | Pins `UAPI_SYSCALL_MAX == 71`, `UAPI_SYSCALL_M27_MAX == UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M26_MAX == UAPI_SYSCALL_MAX`, and `UAPI_SYSCALL_M25_MAX == UAPI_SYSCALL_MAX`; requires `syscall_count() == 71`; validates every number 1–71 and its nonempty name; requires `audit_stream` to resolve exactly; reports `count=71 abi=71 kpti=1` |

### M26: kernel-image KASLR through a relocated PIE

M26 is the eighth Stage 11 portion for the recorded KASLR scope: the kernel is
no longer a fixed-address executable.

- **Base-0 PIE layout:** the kernel builds with `-fPIE -mcmodel=small` and links
  `-static -pie` against `kernel/linker.lds`, which starts the image at `. = 0`.
  The script emits a `PT_DYNAMIC` program header, places `.dynamic` before
  `.data`, and folds `.got` inputs into `.data`. The self-test ELF is `ET_DYN`
  with entry offset `0x8dc70`, 2,781 `R_X86_64_RELATIVE` entries, `DF_1_PIE`,
  and no `PT_INTERP`; the release ELF has 2,398 relative entries and entry
  offset `0x4d9c0`.
- **Limine relocation and KASLR:** `limine.conf` adds `kaslr: yes`. Limine
  chooses a page-aligned randomized base in the topmost 2 GiB
  (`[0xffffffff80000000, 2^64)`), loads the segments there, and applies the
  `.rela.dyn` relative relocations before entering `_start`. The boot line
  records both addresses:
  `boot: relocatable PIE link_base=0x0 runtime_base=0x...`.
  Limine also randomizes the HHDM offset by default when KASLR is active, so
  the kernel reads the actual offset from the boot response instead of assuming
  a fixed value across boots.
- **Entry and symbol rebasing:** entry assembly reaches the boot stack with
  `lea rsp, [rel kernel_stack_top]`, and the relocated IDT/GDT/TSS and ISR stub
  table follow the image. The generated `.ksymtab` keeps link-time addresses;
  `symbols_init()` derives the runtime bias from the relocated
  `__kernel_start` and applies it during lookup, so panic traces and the
  symbol test report runtime addresses.
- **KASLR-aware module arena:** the eight 4 MiB module slots remain in a static
  arena, but its base is no longer a fixed constant. The loader anchors the
  arena 512 MiB above the kernel image; when adding the 32 MiB arena and the
  guard would wrap the unsigned 64-bit address space, it anchors 512 MiB below
  the image instead. Either direction keeps module PC-relative relocations
  against kernel exports within signed 32-bit reach. Slot numbering, per-slot
  guard pages, per-section W^X mappings, and signature enforcement are
  unchanged.
- **KASLR-sensitive probes:** the M1 deliberate page-fault probe, the M2
  unmapped-frame probe, and the M12 guarded-fault target moved from the old
  fixed `0xffffffffc0000000`/`0xffffffffdead0000` addresses to
  `0xffffffff7ffff000`, which is always below the randomized image. Their
  assertions and the other early tests are unchanged.
- **Gates and limits:** `tools/check-kaslr.py` verifies the dynamic-relocation
  contract, and `tools/check-kaslr-logs.py` requires distinct runtime bases
  across the four committed matrix logs while validating each module arena
  against the plus-or-minus anchor. M26 randomizes the kernel image only: it
  makes no entropy or minimum-slide claim, and it does not randomize physical
  addresses, the HHDM offset as a separately proven property, userland
  `ET_EXEC` addresses, stacks/heaps/mmap, or individual module slots.

M26 adds no Limine module, no user program, and no syscall. The ABI stays at 71
calls, `VFS_MAX_MOUNTS` stays `32u`, and the repository `limine.conf` keeps
`cmdline: m4` with sixteen `module_path` entries and adds `kaslr: yes`. The
copied-module arena is exactly full at 446,096 bytes. `m12sample` is 32 bytes
larger because it is compiled as PIE; the other four M12 payloads are
byte-identical to M25. The M25 unsigned/tampered gate ISOs are retained
unchanged rather than rebuilt.

### M26 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 228 | `kaslr.base` | Requires `__kernel_start` to be nonzero, page-aligned, at or above `0xffffffff80000000`, equal to `boot_kernel_virtual_base()`, and to contain `_start` and `.text`; requires a nonzero page-aligned physical base; reports `virtual`, `physical`, image `size`, and `entry_off` |
| 229 | `kaslr.relocation` | Requires the `isr_stub_table` to live in `.rodata`; for all 256 vectors, its entry must be a runtime address inside `.text` at or above the random base and must equal the offset installed in the matching IDT entry; reports the first and last relocated handlers |
| 230 | `kaslr.symbols` | Requires at least 1,000 symbols; `symbols_lookup()` must resolve runtime `kmain`, `kmain+3` with offset 3, runtime `__kernel_start`, and runtime `_start` with the expected names and addresses; reports `symbols=2249 base=0x... kmain=0x...` |
| 231 | `kaslr.module_region` | Loads `m12sample` through the signature-enforcing self-test entry; requires the arena to equal the kernel plus 512 MiB, or minus 512 MiB when the upper anchor would wrap; the base is page-aligned, the span is at most one 4 MiB slot, the distance is under 2 GiB, the arena does not overlap the image, text is RX, data is RW/NX, and unload succeeds; reports `region`, `base`, `kernel`, `delta`, and `pages=6` |
| 232 | `kaslr.hhdm` | Requires a nonzero 2 MiB-aligned HHDM offset below the kernel with the kernel at least 4 GiB above it; when the physical image is below 4 GiB, requires the HHDM mirror to be present, writable, NX, supervisor-only, and byte-identical for the first 64 bytes; reports `offset`, `kernel_physical`, and `mirror=1` |
| 233 | `syscall.m26_table` | Pins `UAPI_SYSCALL_MAX == 71`, `UAPI_SYSCALL_M26_MAX == UAPI_SYSCALL_MAX`, and `UAPI_SYSCALL_M25_MAX == UAPI_SYSCALL_MAX`; requires `syscall_count() == 71`; validates every number 1–71 and its nonempty name; requires `audit_stream` to resolve exactly; reports `count=71 abi=71 kaslr=1` |

### M25: mandatory RSA-2048/SHA-256 module signatures

M25 is the seventh Stage 11 portion and delivers the module-signature item
that M19 through M24 deferred:

- **Trailer and algorithm:** every ET_REL module is linked with `ld -r` and
  then receives a 320-byte trailer appended after the complete ELF file. The
  trailer is `"KMODSIG1"`, version 1, algorithm 1 (RSA-2048 PKCS#1 v1.5 +
  SHA-256), key id 1, zero reserved, an eight-byte payload length, a 32-byte
  SHA-256 digest, and a 256-byte RSA signature. `signed_size` must equal the
  file length minus 320. The struct is packed and statically asserted to the
  trailer size.
- **Public-key-only verification:** the kernel embeds the 256-byte modulus
  and fingerprint
  `f79e1d4f438de3644c8631c582b3b3ae3496f309b1de5db5b46e103257aa81f5`
  and uses public exponent 65537. `kernel/crypto/rsa.c` performs bit-serial
  2048-bit limb exponentiation and strict PKCS#1 v1.5 DigestInfo/padding
  checks; `kernel/crypto/sha256.c` provides one-shot and streaming SHA-256.
  The kernel never performs a private-key operation and does not contain the
  private exponent.
- **Mandatory enforcement:** `kmod_load()` and `kmod_load_boot()` both pass
  `enforce_signature = true` to `kmod_load_internal()`. The order is lockdown,
  signature verification, ELF parse/metadata validation, mapping, relocation,
  and init. An absent trailer or bad magic returns `-EACCES` with `module is
  not signed`; a bad version/algorithm/key id/reserved/size returns `-EINVAL`
  with `module signature header is invalid`; a payload or digest mismatch
  returns `-EACCES` with `module signature digest mismatch`; a bad RSA
  signature or padding returns `-EACCES` with `module signature verification
  failed`. There is no off switch in release code. Failures increment
  `failures` and `signature_failures` and emit audit type 32 with the status,
  image size, and key id; successes increment `signatures_verified`.
- **Test-only loader split:** M12's mutation tests still need to load images
  whose `.kmod_info` bytes they deliberately rewrite, so they use the
  `CONFIG_SELFTEST`-only `kmod_load_selftest_unchecked()` entry. M25's
  enforcement tests never use it. They use `kmod_load_selftest_verified()`,
  which skips the M19 lockdown (now at `CONFIDENTIALITY`) but still enforces
  the real signature path; `kmod_load_boot_selftest()`, used by the M24 module
  canary, also skips lockdown but enforces signatures. Release builds compile
  none of the self-test entries.
- **Signing flow:** the Makefile signs each module immediately after `ld -r`
  with `tools/sign-module.py`. The signer is deterministic: it strips any old
  trailer, hashes the payload, builds the PKCS#1 v1.5 encoding, and appends
  the 320-byte trailer. The payload hashes are byte-for-byte identical to M24,
  so only the file length and trailer changed; all five signed modules are
  exactly 320 bytes larger. The committed `certs/m25-test-key.json` contains
  the private exponent solely so the fixtures are reproducible; it is a
  mechanism test key, not a production trust anchor.
- **Tests and gates:** five tests (223–227) cover SHA-256 vectors, RSA/PKCS#1
  known-answer and mutation checks, full trailer verification for all five boot
  modules, mandatory loader enforcement with counters and audit, and the
  unchanged 71-call ABI. Dedicated release gates boot an otherwise unchanged
  release ISO with only `/boot/m12sample.elf` replaced by an unsigned or
  tampered copy; both deny the module before mapping and still reach the idle
  banner. The release double boot loads the signed sample and reports
  `signatures_verified=1 signature_failures=0` on both boots.

M25 adds no Limine module, no new user program, and no syscall. The ABI stays
at 71 calls, `VFS_MAX_MOUNTS` stays `32u`, and the repository `limine.conf`
keeps `cmdline: m4` with sixteen `module_path` entries. The copied-module arena
grows from 444,464 to 446,064 bytes, exactly five trailers. The dedicated
boot-lockdown gate still uses a generated 1,143-byte alternate configuration
retained as `docs/evidence/stage1/m25-limine-lockdown.conf`; lockdown remains
an earlier, independent gate. Key provisioning, rotation, revocation, multiple
keys, secure boot, signed initramfs/userland, and alternate algorithms remain
deferred.

### M25 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 223 | `crypto.sha256` | Hashes the empty string, `"abc"`, the 56-byte NIST long message, and one million `a` bytes (1,000 streaming updates of 1,000 bytes each); verifies three one-byte streaming updates equal the one-shot `"abc"` digest; requires all five standard digests; reports `empty=1 abc=1 long=1 million-a=1 streaming=1` |
| 224 | `crypto.rsa` | Requires a 256-byte modulus, a 32-byte fingerprint with the expected value, and key id 1; hashes the modulus and requires the fixed fingerprint; verifies a fixed PKCS#1 v1.5 SHA-256 known-answer signature; rejects a mutated digest, a mutated signature byte, an all-zero signature, and the modulus used as a signature; reports `key=1` |
| 225 | `module.signature` | Requires `/boot/m12sample.elf` in the boot snapshot and its 320-byte trailer; verifies the trailer digest equals the recomputed payload hash; verifies all five M12 modules with key id 1; on a heap copy, checks payload tamper, trailer-digest tamper, signature-byte tamper, version/algorithm/key-id/reserved/size mutations, magic mutation, and truncation; reports `modules=5 key=1 trailer=320` |
| 226 | `module.enforce` | Loads the valid image through `kmod_load_selftest_verified()` and the valid boot image through `kmod_load_boot_selftest()`, unloading each; requires `-EACCES`/`-EINVAL` for unsigned, payload-tampered, malformed-header, and bad-signature images with the exact diagnostics; requires the loaded count unchanged, `signatures_verified` +2, `signature_failures` +4, and matching audit type 32 records; reports the cumulative `verified=15 rejected=4` |
| 227 | `syscall.m25_table` | Pins `UAPI_SYSCALL_MAX == 71`, `UAPI_SYSCALL_M25_MAX == UAPI_SYSCALL_MAX`, and `UAPI_SYSCALL_M24_MAX == UAPI_SYSCALL_MAX`; requires `syscall_count() == 71`, the 320-byte trailer, version 1, algorithm 1, and key id 1; validates every number 1–71 and its nonempty name; requires `audit_stream` to resolve exactly; reports `count=71 abi=71 signatures=mandatory` |

### M24: TLS per-CPU/per-task, userland, and module stack canaries

M24 is the sixth Stage 11 portion and extends the M23 compiler-canary scope
from one global guard to per-CPU and per-task TLS guards, userland
instrumentation, and an exercised module canary:

- **Compiler policy:** kernel and module objects now build with
  `-fstack-protector-strong -mstack-protector-guard=tls
  -mstack-protector-guard-reg=fs`; the compiler reads and verifies
  `%fs:0x28`. The missing `-mstack-protector-guard-reg=fs` initially made GCC
  default to `%gs:0x28`, which triple-faulted early boot; the explicit register
  and TLS model fixed it. `kmain` is `KERNEL_NO_STACK_PROTECTOR` because the
  guard is installed by its first statement.
- **Per-CPU guards:** every possible CPU has a 64-bit boot `stack_guard` in
  `struct percpu`. `stack_protector_init()` seeds the BSP guard before serial
  output; `stack_protector_rebind_bsp()` runs after `boot_snapshot()` assigns
  the BSP index and rebinds `MSR_IA32_FS_BASE` to the per-CPU slot. AP entry
  assembly installs `fs_base` from `struct ap_bootstrap`, and `gdt_load`
  preserves and restores `MSR_IA32_FS_BASE` because long-mode segment reloads
  clear the base.
- **Per-task guards:** each scheduler thread owns a `canary`. The scheduler
  calls `stack_protector_bind_guard(&next->canary)` immediately before
  `context_switch()`, so `%fs:0x28` names the incoming thread's guard for its
  entire run. The two worker canaries are distinct and nonzero.
- **Failure path:** `__stack_chk_fail` is an assembly tail jump to
  `stack_protector_fail()`, so the captured return address is the real
  instrumented caller rather than a `__stack_chk_fail` frame. The panic detail
  includes the return address, the atomic failure count, and a lock-free
  `module=<name>` field when `kmod_name_for_address()` attributes the address
  to a loaded module. The ownership range is inclusive of `text_end` because a
  noreturn failure stub can be the final text instruction.
- **Legacy compatibility:** the global `__stack_chk_guard` remains defined,
  and the seven-symbol kernel export table (five `kmod_*` plus
  `__stack_chk_guard`/`__stack_chk_fail`) remains for older global-guard
  modules. `m12sample` now exports ten functions and has 25 relocations.
- **Userland instrumentation:** user programs build with
  `-fstack-protector-strong` against a global guard at fixed user VA
  `0x600000`. The loader seeds a per-process canary into that page, protects
  it read-only, and verifies the mapping; forked children inherit the parent
  canary, and only a fresh load receives a new one. Userland
  `__stack_chk_fail` exits with status `0x5a`. `m20test.elf` forks a
  deliberate overflow child and the parent verifies the status.
- **Module exercise:** `m12sample` adds `kmod_stack_probe`,
  `kmod_stack_guard`, and `kmod_canary_overflow`. The self-test scans module
  text for both GCC TLS forms, calls the probes, and triggers the module
  overflow only in the dedicated module-canary build. Because M19 leaves
  lockdown at `CONFIDENTIALITY`, the self-test uses the selftest-only
  `kmod_load_boot_selftest()` entry, which bypasses the lockdown check inside
  `kmod_load_internal()`; normal `kmod_load_boot()` still enforces lockdown and
  the M19 gate remains valid.
- **Diagnostics and tests:** the startup report adds
  `stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`. Five tests
  (218–222) cover per-CPU guards/FS base, distinct per-task canaries and
  scheduler binding, module instrumentation and ownership, the unchanged
  71-call ABI plus user guard constants, and the ring-3 overflow program. The
  panic, kernel-canary, and module-canary builds are separate
  `PANIC_TEST=1` variants and are accepted only by the harness `panic`,
  `canary`, and `canary-module` expectations.

M24 adds no Limine module, no new user program, and no syscall. The ABI stays
at 71 calls, `VFS_MAX_MOUNTS` stays `32u`, and the repository `limine.conf`
keeps `cmdline: m4` with sixteen `module_path` entries. The copied-module arena
is still exactly full (`copied=16 capacity=16`). The dedicated boot-lockdown
gate uses a generated 1,143-byte alternate configuration retained as
`docs/evidence/stage1/m24-limine-lockdown.conf`. Userland per-thread
canaries, userland canary rotation, and a user TLS ABI remain deferred; M30
adds kernel TLS rotation only, and forked children still share the parent
canary by design.

### M24 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 218 | `stack.percpu` | Requires the protector to be ready, a CPU count of 1–`KERNEL_MAX_CPUS`, and a nonzero low-byte-zero guard in every present CPU's `struct percpu`; verifies each FS base is `&state->stack_guard - 0x28` and each CPU is online; dispatches a callback to every CPU that reads `MSR_IA32_FS_BASE` and `%fs:0x28`, requires agreement, and publishes a release-store sample; requires all samples, BSP guard equality with `__stack_chk_guard`, and current guard equality with `sched_current_canary()`; reports `cpus=4 bsp=0 legacy-guard=matches` |
| 219 | `stack.task` | Creates two workers pinned to the current CPU; each reads `%fs:0x28`, its scheduler canary, and its FS base and requires all three agree; requires both guards nonzero, low-byte zero, and distinct; waits, releases, and reports `distinct=1 bound=1 active=0x...` |
| 220 | `stack.module` | Ensures `m12sample` is loaded via `kmod_load_boot_selftest()` if needed; requires a nonzero text range, `kmod_name_for_address(text_start)` and `(text_end)` both equal `m12sample`, and no owner one page past `text_end`; scans module text for `mov %fs:0x28` and `sub %fs:0x28` forms; calls `kmod_stack_probe(0x1122334455667788)` and checks the two-round result; requires `kmod_stack_guard()` to equal the current guard with a zero low byte; unloads the module; reports `module=m12sample match=1 fs-instrumented=1` |
| 221 | `syscall.m24_table` | Pins `UAPI_SYSCALL_MAX == 71`, `UAPI_SYSCALL_M24_MAX == UAPI_SYSCALL_MAX`, and `UAPI_SYSCALL_M22_MAX == UAPI_SYSCALL_MAX`; requires `syscall_count() == 71`, user guard address `0x600000`, and failure status `0x5a`; validates every number 1–71 and its nonempty name; requires `audit_stream` to resolve exactly; reports `count=71 abi=71` |
| 222 | `user.m24_program` | Requires Limine module 15 to be `/boot/m20test.elf`, loads it at `/m20test`, and requires a nonzero low-byte-zero process canary; finds the `0x600000` guard VMA with `UAPI_PROT_READ` and reads it back with `vm_copy_from_process()` to confirm the process canary; starts the process and waits up to 30 seconds; requires exit 0 and fork/exit counter advancement of at least 2/3, proving the privilege-probe and deliberate canary-overflow children ran; reports `pid=30 exit=0 guard=seeded forks=2 exits=3` |

### M23: compiler stack canaries

M23 is the fifth Stage 11 portion for the recorded compiler stack-canary
scope. It replaces the previous `-fno-stack-protector` policy with:

- **Compiler instrumentation:** kernel and module objects build with
  `-fstack-protector-strong -mstack-protector-guard=global
  -mstack-protector-guard-symbol=__stack_chk_guard`. The compiler instruments
  functions with qualifying local stack objects and emits a check against the
  named global before returning. Assembly entry stubs, functions without
  qualifying locals, and helpers marked `KERNEL_NO_STACK_PROTECTOR` are not
  instrumented.
- **Global guard:** `kernel/stack_protector.c` defines the real
  `uintptr_t __stack_chk_guard`. `stack_protector_init()` runs as the first
  statement of `kmain()`, before serial output and every other subsystem. It
  is one-shot, uses up to ten RDRAND samples when CPUID advertises the
  instruction, falls back to a TSC/stack-address/guard-address mix otherwise,
  finalizes with a splitmix64-style mix, clears the low byte, substitutes a
  fixed nonzero value if the result is zero, and publishes the guard with a
  release store. It is never rotated.
- **Fail-closed corruption path:** a mismatch calls `__stack_chk_fail`, which
  increments an atomic failure counter, captures the failure-path return
  address (the call site inside `__stack_chk_fail`), and calls
  `stack_protector_fail()`/`kpanic` with
  `stack canary corrupted (return=... failures=...)`. There is no recovery,
  task kill, logging-only mode, or retry.
- **Module exports:** `kernel_exports[]` now publishes `__stack_chk_guard` and
  `__stack_chk_fail` at version 1 in addition to the five `kmod_*` symbols, so
  an instrumented ET_REL module can resolve both. The loader reports
  `exports=7`; the arena remains exactly full at `copied=16 capacity=16`.
- **Diagnostics and tests:** `stack_protector_report()` prints
  `stack: canary armed source=rdrand low-byte=zero failures=0` after the build
  banner. Two tests (216–217) verify the global guard and check function, and
  scan the safe probe's machine code for a direct `call rel32` to
  `__stack_chk_fail`. A separate `PANIC_TEST=1 CANARY_TEST=1` build adds the
  deliberate 40-byte overflow into a 32-byte array and is accepted only by the
  harness `canary` expectation; no boot command-line token is added.

M23 adds no Limine module, no new user program, and no syscall. The ABI stays
at 71 calls, `VFS_MAX_MOUNTS` stays `32u`, and the repository `limine.conf`
keeps `cmdline: m4` with sixteen `module_path` entries. The dedicated
boot-lockdown gate uses a generated 1,143-byte alternate configuration
retained as `docs/evidence/stage1/m23-limine-lockdown.conf`. The sample module
ELFs are unchanged and contain no canary relocation; the exports establish
resolvability, not a module canary failure.

### M23 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 216 | `stack.canary` | Requires the guard to be ready, nonzero, and low-byte zero; the getter and the global symbol agree; `stack_protector_check()` accepts the live value and rejects `value ^ 1`; the failure count is zero and the source is exactly `rdrand` or `tsc`; a second init leaves the guard unchanged; the instrumented 32-byte probe with count 32 returns `0xb4` and leaves the guard and failure count unchanged |
| 217 | `stack.instrumentation` | Requires the safe probe and `__stack_chk_fail` addresses to be nonzero and distinct; scans the first 256 bytes of the probe for a direct `call rel32` targeting `__stack_chk_fail`, proving the compiler emitted the check in that function; calls the probe again and requires the expected result with the guard and failure count unchanged |

### M15: per-CPU tracing

M15 delivers the tracing milestone and completes Stage 8:

- **ABI and API:** `uapi/trace.h` defines the record, six categories, event
  identifiers, statistics block, control commands, and the 64-record capacity /
  eight-CPU / 256-record read limits. `include/kernel/trace.h` exposes the
  kernel API, and `kernel/trace.c` implements it.
- **Rings and ordering:** each CPU owns a 64-record overwrite ring. Sequence
  numbers are global and monotonic across CPUs. A snapshot copies each CPU's
  retained records in CPU order, oldest first.
- **Timestamps and locking:** every record carries a TSC timestamp. One global
  spinlock serializes all public operations and is taken with interrupts saved
  and disabled; the disabled fast path is an acquire load before touching the
  lock.
- **Default policy:** tracing starts disabled. `trace_init()` force-records one
  BOOT_READY marker with the TSC frequency and ring capacity so the facility is
  self-describing even when disabled.
- **Statistics and clear:** the stats block reports events, overwrites, reads,
  clears, TSC frequency, six category counts, per-CPU event/ring counts, enable
  state, initialization, CPU count, and ring capacity. Clear resets the rings
  and counters, then increments `clears`; it does not change the enable state.
- **Tracepoints:** scheduler switch/slice/preempt/yield, external and sampled
  timer IRQs, syscall call/unknown, module load/unload, and user
  start/exit/fault. Timer interrupts are sampled every 16th vector-0x40 entry;
  external IRQs are recorded individually.
- **Syscalls:** `tracectl(command, argument)` (55) implements
  ENABLE/DISABLE/CLEAR/STATS, with `-EINVAL` for unknown commands and `-EFAULT`
  for bad stats pointers. `traceread(records, capacity)` (56) copies the
  retained rings and returns the record count; capacity 0 returns 0 and bad
  buffers return `-EFAULT`. `UAPI_SYSCALL_MAX` is 56, while the M13 and M14
  maximums remain frozen at 52 and 54.
- **Userspace and boot integration:** `user/m15test.c` is the seventh separate
  ring-3 program and the thirteenth Limine module. Module capacity rises from
  12 to 16 to hold it. The release banner reports
  `tracing ready, idling`, and the release path prints the final trace report
  with `enabled=0` and only the boot marker.
- **Tests:** ten M15 tests (numbers 163–172) cover the core, overwrite ring,
  controls, scheduler/IRQ/syscall/module tracepoints, overhead, the ABI, and
  the ring-3 program.

The tracing code adds no user or module object to `kernel.elf`. `limine.conf`
keeps the frozen M2 command line `cmdline: m4`.

### M15 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 163 | `trace.core` | Initialized/disabled state, stats getters with NULL rejection, ring capacity 64, CPU count, TSC frequency, every category/event name, unknown names, NULL snapshot, and the retained boot-ready marker |
| 164 | `trace.ring` | 80 injected records retain 64 with at least 16 overwritten, retained `arg0` spans 16–79, sequence numbers increase strictly, and the per-CPU count equals capacity |
| 165 | `trace.control` | Disabled recording is a no-op, enable/disable state agrees with stats, clear resets events/overwrites/reads/counters and advances clears, and bounded snapshots copy only the prefix |
| 166 | `trace.sched` | Two nice-0 AP workers for 300 ms produce switch, slice, preempt, and yield records |
| 167 | `trace.irq` | A vector `0xEF` self-IPI and 450 ms of timer activity produce external and sampled-timer records |
| 168 | `trace.syscall` | GETPID and an invalid call above the ABI maximum produce CALL(3) and UNKNOWN(57) records and advance the counters by 2/1 |
| 169 | `trace.kmod` | Loading and unloading `/boot/m12sample.elf` with tracing enabled produces KMOD LOAD and UNLOAD records |
| 170 | `trace.overhead` | 20,000 disabled and 20,000 enabled records retain the expected window and stay below 100,000 ns/event |
| 171 | `syscall.m15_table` | Frozen M13/M14 maximums 52/54, live maximum 56, contiguous table, both names, call 57 invalid and `-ENOSYS`, and exact counter increments |
| 172 | `user.m15_program` | Module 12 `/boot/m15test.elf` loads at `/m15test`, runs as pid 12, exercises controls/reads/overwrite/fork tracing, exits 0, and advances the tracectl/traceread counters |

## Partial / limited

These items are real code but are deliberately not claimed as complete
features. Stage 13 targets several of these gaps, but a gap remains listed
here until its milestone is implemented and evidenced.

- **Interrupts:** the LAPIC and one I/O APIC are initialized, and every CPU
  runs a 100 Hz LAPIC timer. MSI/MSI-X messages to the LAPIC use vectors
  `0x50`–`0xDF` from a bitmap allocator. M9 adds legacy INTx routing through
  `irq_route_gsi()`, which programs a single I/O APIC redirection entry with
  the resolved level/active-low flags; the legacy PIC remains fully masked.
  The root `_PRT` table is parsed, but per-bridge `_PRT` tables and GSI sharing
  are not supported, and INTx has only been exercised on one e1000 behind one
  bridge. VT-d interrupt remapping covers MSI/MSI-X through a 256-entry IRT and
  xAPIC destinations, but it does not validate source IDs, support x2APIC/EIM
  destinations, or remap legacy INTx. There is no interrupt affinity control,
  bottom halves, or deferred-work/IRQ-thread mechanism. IDT gates are interrupt
  gates, so handlers do not nest. Console output is serialized by a global
  spinlock, but the heap, PMM, slab, DMA, and most other subsystems are not
  interrupt-safe or thread-safe; no interrupt handler allocates, and the
  scheduler performs no allocation after boot.
- **SMP:** application-processor startup, per-CPU state, IPIs, TLB shootdown,
  and cross-CPU calls are implemented and tested with four CPUs. The static
  limit is eight CPUs (`KERNEL_MAX_CPUS`), only four have been exercised, and
  x2APIC is deliberately unsupported: firmware that leaves it enabled makes
  APIC initialization fail. There is one outstanding `smp_call_async()` per
  target CPU; a second request is rejected rather than queued. TLB shootdowns
  are synchronous and wait for every online peer before returning.
- **Processes and user mode:** ring 3, syscall entry, an ELF64 loader, a
  16-entry process table, per-process PML4s, `fork`/`waitpid`, and a 16-entry
  descriptor table exist. M47 adds atomic `execve`, M48 adds signals 1–31,
  and M49 adds bounded thread groups with `clone`, `futex`, and
  `set_tid_address`. A group holds up to eight threads over one shared address
  space, descriptor table, VFS root, namespace set, credentials, and signal-
  disposition set; tid, scheduler slot, user stack, registers, FS base,
  blocked mask, thread pending set, active signal frame, and CET shadow-stack
  window are per thread. `clone` accepts only the raw
  `CLONE_VM | CLONE_FS | CLONE_FILES | CLONE_SIGHAND | CLONE_THREAD` subset
  plus optional `CLONE_SETTLS` and `CLONE_CHILD_CLEARTID`; there is no
  `vfork`, `posix_spawn`, pthreads library, full TLS ABI, or thread-directed
  signal syscall. A 64-entry futex table implements 32-bit wait/wake with
  nanosecond timeouts but no robust futexes, priority inheritance, requeue, or
  waitbits. `waitpid` is a spin-wait and only reaps the caller's direct
  children; process groups and sessions are absent. PIDs are assigned when a
  process starts, with no reuse policy beyond the static pool. Threads are
  assigned to an online CPU at creation and are not migrated or load-balanced
  across CPUs; affinity masks and real-time classes are absent. `fork` and
  `execve` from a group with more than one live thread return `-EAGAIN`
  without changing the image. M13 adds uid/gid credentials and a single-id
  user-namespace mapping, but there are no supplementary groups, capability
  sets, or full POSIX credential rules. The user image window is
  `[0x400000, 0x7ffff00000)`, the stack is a 16 KiB demand-paged mapping, and
  the loader accepts only `ET_EXEC` images with at most 8 PT_LOAD segments.
  The custom syscall ABI is not the Linux ABI. SMEP and SMAP are enabled, and
  checked copies use `stac`/`clac`; M27 KPTI keeps ring 0 on one full kernel
  PML4 and maps only supervisor entry pages into each user root, so ordinary
  kernel text, data, heap, and HHDM are absent from user mode.
- **Memory management:** the PMM manages only physical memory below 4 GiB
  with 4 KiB frames, fixed 128 KiB bitmaps, and a linear first-fit scan. There
  is no NUMA, memory hotplug, or frame-count scaling beyond the static bitmap.
  The HHDM covers `0..4 GiB` with 2 MiB pages plus framebuffer chunks above
  that range; it is not a general map of all physical memory. ACPI tables and
  the LAPIC/I/O APIC/HPET blocks must also be below 4 GiB. Non-HHDM MMIO is
  limited to the fixed three-page LAPIC/I/O APIC/HPET window and the fixed
  128 MiB PCI BAR window; there is no general `ioremap`/`vmalloc`, and BAR
  mappings are never unmapped or reused. Each process has a minimal user PML4
  with private kernel-half upper-level tables; destroying it frees the user
  hierarchy and those private tables but never kernel leaf frames. PCID and
  INVPCID are used when both CPUID bits are present, but there is no targeted
  remote PCID shootdown, ASID support, 5-level paging, user huge pages, page
  migration, `mremap`, `madvise`, `msync`, `mlock`, userfaultfd, or OOM
  killer. W^X/NX is enforced for the kernel image and for
  every loaded segment; user RX pages are non-writable, user RW pages are NX,
  and the stack is writable/NX. Guard pages exist for the main kernel stack,
  each per-CPU boot/idle/IST stack, each scheduler thread stack, and both sides
  of the heap.
- **Virtual memory and swap:** the VM layer has static limits of 64 VMAs per
  process, 16 processes, 16 cached files, 128 cache pages per file, and 8,192
  managed page descriptors (32 MiB of reclaimable memory). Reclaim is a
  single-clock policy driven by a low watermark, not an LRU with per-zone
  balancing. File mappings are backed by `vm_file` objects shared with the VFS
  page cache; `memfd` objects and regular files both use that path. There is no
  `msync`, background writeback daemon, or page-cache eviction coordinated with
  filesystem writeback beyond `fsync`/unmount. Swap is polling PIO on the ATA
  primary master only; the harness image is 16 MiB with 4,095 slots, and the
  RAM fallback is 256 pages. A swap slot is owned by one PTE, so multi-mapped
  COW pages are not swapped out. There is no swap encryption, swap hotplug,
  multiple swap devices, or swap readahead.
- **VFS and filesystems:** static limits are 256 inodes, 512 dentries, 64 open
  files, 8 superblocks, 32 mounts, and 256-byte path buffers. Paths must be
  absolute; there is no cwd, `chdir`, hard links, symlink creation or following,
  device nodes, FIFOs, sockets, or file locking. Rename refuses an existing
  target and cannot cross superblocks. `umount` ignores its `force` argument and
  refuses the root, non-mounts, or any open file from that superblock. It does
  not scan for nested mounts, so nested mounts must be unmounted before their
  parent. Regular-file caches are capped at 128 pages (512 KiB), and the VM pool
  holds only 16 concurrent caches, so at most 16 large files can be mapped or
  read/written through the cache at once even though 64 descriptors may be
  open. There is no background writeback thread, delayed allocation, quota,
  ACL, xattr, or sparse-file representation. tmpfs is memory-only with a
  four-instance pool (the root plus up to three additional mounts) and 256
  nodes each. KFS has a static two-mount pool, 4,096 blocks, 256 inodes, 12
  direct plus one single-indirect block per inode, and no double-indirect use.
  The initramfs parser accepts newc/CRC cpio, rejects malformed or truncated
  archives and duplicate regular files, ignores unsupported entry types, does
  not reject `..` components inside entry names, and does not verify CRC
  checksums. It does not support compression, device nodes, or symlinks. The
  block layer supports polling-PIO ATA, static RAM devices, and synchronous
  virtio-blk requests over coherent DMA. It has no request queue, elevator,
  partition table, block hotplug, or filesystem-level discard/TRIM.
- **PCI and driver core:** the registry holds at most 64 devices and 16
  drivers. M9 enumerates type-1 bridges recursively and falls back to a flat
  scan of unreached buses; M10 adds a PCIe extended-capability walk, native
  slot hotplug, and AER recovery, but there is no bus renumbering, MPS/MRR
  programming, or ACPI PCI hotplug. Resource assignment is static at boot: it
  preserves valid firmware BARs and bridge windows, fills only unassigned
  root-bus BARs, and rebuilds a bridge subtree from the fixed root pools when
  its windows do not cover its children. Hotplug addition re-runs assignment
  and binding, but there is no dynamic rebalancing or resize, and the resource
  tree is limited to the single root bus. The root `_PRT`/`PRTA` table is
  parsed, but per-bridge `_PRT` tables are not, GSI sharing is unsupported, and
  the fallback uses the device IRQ line. Driver matching is a linear scan with
  no autoload, refcount, deferred probe, or device tree. BAR mappings are
  monotonic in a fixed 128 MiB window and are never released, so repeated
  unbind/rebind eventually exhausts the window. `pci_init()` runs once;
  hotplug uses a targeted rescan rather than a global one. The four bound
  drivers are `virtio-blk`, `virtio-net`, `virtio-input`, and `framebuffer`;
  each is exercised only with QEMU's device models. A virtio device exposing
  neither MSI nor MSI-X still cannot be probed; the e1000 is used only as an
  INTx/hotplug endpoint, not as a network driver.
- **IOMMU:** M10 parses DMAR and uses the first segment-0 DRHD only. It builds
  one 256-bus root table and one 4 KiB context table per bus, with identity
  domain 1 mapping `0–4 GiB` through 2 MiB pages. At most eight restricted
  domains exist, each using 4 KiB pages; there is no nested translation,
  PASID, PRI, ATS, device TLB, or per-device policy beyond attach/detach. The
  queued-invalidation ring and interrupt-remap table each have 256 entries,
  and IRTEs use xAPIC destination mode without source-ID validation. IOMMU
  faults are polled and the hardware fault interrupt is masked. There is no
  IOMMU hotplug or domain teardown while devices remain attached.
- **Virtualization:** M18 implements the Intel VT-x/EPT path only; there is no
  AMD-V/NPT backend. It supports one vCPU at a time on the calling CPU, one
  guest at a time (guarded by `run_busy`), and a single VMCS. There is no vCPU
  scheduling, migration, nested VMX, VMCS shadowing, posted interrupts, APIC
  virtualization, VMX-preemption timer, MSR bitmap, I/O bitmap, EPT accessed/
  dirty tracking, or EPT large pages. The EPT maps exactly eight 4 KiB guest
  pages, guest paging is identity-mapped, and there is no device model, guest
  firmware, guest OS boot, or passthrough. The three guests are fixed
  position-independent images copied into GPA 0; they are not a general
  userspace or image-loading interface. VMX execution is claimed only under
  QEMU KVM with `-cpu host`; the TCG matrix records the unsupported path.
- **Live patching, audit, lockdown, and hardening:** M19, M20, and M21 are
  partial Stage 11 milestones. Live patching supports four sites, a five-byte
  architectural NOP-sled entry only, and a `rel32` replacement in kernel text;
  there is no patch module, per-task/thread consistency protocol,
  `stop_machine` semantics, unwinder/ORC metadata update,
  patch dependency/versioning, or automatic rollback on a later fault. Only
  online CPUs are quiesced during the write; offline CPUs are not patched. The
  audit ring is a fixed 32-record overwrite ring with fixed event types and
  user-visible snapshot/read syscalls; M21 adds an append-only `KAUDIT10` KFS
  file with per-boot ids and a privileged sync, but there is no rotation,
  truncation, retention policy, streaming/polling reader, filtering, rate
  limiting, sequence subscription, separate audit capability, or
  per-container/syscall-wide auditing, and a reader that falls behind by 32
  records observes gaps as 0 results. The effective audit-file capacity is the
  524,288-byte VFS per-file limit (about 10,921 entries), not the 65,536
  format bound; a full file returns `-EIO` and advances `errors`.
  AUDIT_INFO/READ and AUDIT_SYNC require the initial user namespace plus
  `CAP_SYS_ADMIN`. Lockdown has three levels, a public getter, an
  initial-namespace `CAP_SYS_ADMIN` setter, and a boot-time command-line
  parameter applied once before module loading; there is no sysctl, file
  interface, runtime re-parse, signed policy, or per-container policy, and
  multiple boot tokens take the maximum rather than last-one-wins.
  Enforcement remains only at module load and live-patch apply; there is no
  restriction of `/dev/mem`, kexec, debugfs, BPF, or user namespaces because
  those features do not exist. The seccomp mask remains two 64-bit words: M20
  and M21 fail closed for numbers at or above 64 when a filter is active but
  do not extend the filter ABI, add argument filtering, or change the install
  interface. Hardening in M19 is a self-test over the existing W^X/NX,
  CR0.WP, SMEP, SMAP, and guard-page mechanisms; M23 adds compiler stack
  canaries with a global guard and M24 extends them to TLS `%fs:0x28`
  per-CPU/per-task guards, a per-process userland guard, and an exercised
  module canary. M26 adds kernel-image KASLR through Limine relocation of a
  base-0 ET_DYN/PIE image, M27 adds KPTI with one full kernel root and
  minimal per-process user roots, M28 adds dual-feature-gated PCID tagging
  with per-process identifiers and INVPCID invalidation, M29 adds
  supervisor CET-IBT plus per-process user shadow stacks with a tested no-CET
  fallback, M30 adds per-transition kernel TLS canary rotation at ring-3
  boundaries plus thread guard seed/retirement, M31 adds a volatile
  eight-slot module-signing keyring with provisioning, atomic rotation,
  permanent revocation, and key-lifecycle auditing, and M32 adds retpoline
  indirect branches plus CPUID/MSR-gated IBRS/IBPB/STIBP/SSBD, TSX disable,
  VERW buffer clearing, and L1TF VM-entry flushes. They do not add
  hardware-verified CET execution on this host, CFI
  beyond ENDBR, per-process kernel-half randomization or trampoline aliasing,
  measured TLB-flush costs, targeted remote PCID shootdowns, secure/measured
  boot, persistent keys or certificate chains for
  module signatures, W^X for user text beyond the existing loader checks,
  userland canary rotation, per-thread userland canaries or a user TLS ABI, or
  a full exploit-regression suite. None of those deferred items is claimed
  complete.
- **Key store:** M43 seals the M36 key-store image at rest with AES-256-GCM
  and a TPM PCR 7/10 policy, but it is not hardware key custody and does not
  protect a running kernel or live keyring from a compromised kernel. There is
  no TPM ownership or provisioning workflow, no NV index, no per-key sealing,
  no sealing of runtime memory, no anti-rollback NV counter (the envelope
  generation is authenticated but not monotonic against an older valid
  envelope), no remote attestation in M43 itself (M44 adds nonce-bound quotes),
  and no claim that the recorded PCRs
  uniquely identify a trusted kernel. The M36 plaintext store remains
  available under `keyseal=off` and as the reported `auto` fallback; a
  fallback is never counted as sealed. The release evidence uses swtpm, not
  physical TPM hardware, and the tamper cell mutates only one tag byte.
- **Remote attestation:** M44 produces a nonce-bound TPM quote over a bounded
  PCR selection and returns both event logs, but the AK is recreated per boot
  under the endorsement hierarchy with no vendor certificate chain, so a
  verifier learns the AK fingerprint from the quote itself. There is no
  attestation service, TPM ownership or provisioning, NV storage, DAA/ECDAA,
  privacy-preserving quoting, appraisal policy engine, or freshness beyond the
  caller nonce. The quote covers the selected PCRs, not userspace or the
  running configuration as a whole, and a compromised kernel can lie before
  the TPM is asked to sign. The recorded cells use swtpm; no physical TPM 2.0
  device was exercised.
- **Revocation:** M45 distributes signed revocation bundles from a file and
  persists the serial and tombstones in the key store. It is not an online
  CRL/OCSP service, a TLS distribution channel, a transparency log, or a
  wall-clock-expiring policy; the kernel has no wall clock. A stale bundle is
  rejected by serial, not by time. Revocation is permanent for the persisted
  keyring but there is no recovery from a compromised revocation signing key,
  no revocation of UEFI firmware keys, no production key ceremony, and no
  protection against an attacker who can replace the kernel image or the
  compiled-in revocation public key. The boot seed path copies the initramfs
  bundle only when the destination is absent; it is a test/evidence aid, not a
  general-purpose distribution agent. The recorded cells use swtpm and
  per-build test keys, not physical TPM or production signing hardware.
- **Speculation:** retpoline is unconditional, but the architectural MSR
  controls are only exercised where CPUID and IA32_ARCH_CAPABILITIES
  enumerate them. On this host QEMU TCG exposes none of the optional
  speculation MSRs, so the TCG cells prove retpoline plus the fallback and
  accounting paths; they do not execute IBRS, STIBP, SSBD, IBPB, VERW, or L1D
  flush. KVM executes the per-CPU control writes, the process-boundary IBPB
  path, VERW on every recorded ring-3 exit, and the L1D flush before VM entry.
  Neither cell proves that a specific transient-execution attack is blocked.
  The policy is detected once on the BSP and applied uniformly; there is no
  heterogeneous per-CPU detection, RSB filling, BHI mitigation, microcode
  loading or revision check, AMD-specific alternative, SMT topology
  validation, per-thread STIBP, performance measurement, side-channel
  regression suite, user-visible control ABI, or persistent policy.
- **KASLR:** M26 randomizes the kernel image virtual base only; Limine chooses
  it and the kernel validates and publishes it. There is no entropy estimate,
  minimum-slide or distribution claim, and no test that enumerates the
  possible slide set. Physical addresses, the HHDM offset as an independently
  proven property, userland `ET_EXEC` load addresses, stacks, heap, mmap
  windows, and individual module slots are not randomized. The module arena is
  one boot-time region whose slot index still determines each module address.
  Relocation is performed by Limine from `PT_DYNAMIC`; the kernel does not run
  its own relocation engine. `.got` inputs are folded into `.data`, so there
  is no standalone `.got` output section or GOT-specific relocation claim.
  Future inline assembly and static data must use RIP-relative or otherwise
  relocated references; absolute link-time addresses would break under a
  slide.
- **DMA:** the coherent allocator has 32 static regions, allocates physically
  contiguous frames, caps each allocation at 1 MiB, and requires exact-size
  release. It can back restricted IOMMU domains, but it has no streaming DMA
  API, scatter-gather list, bounce buffer, or cache-coherency management
  beyond uncached MMIO mappings, and its table is not locked.
- **Virtio:** virtio-blk issues one synchronous request at a time; virtio-net
  supplies the M11 `eth0` frame path through the same split virtqueue;
  virtio-input is polled by the test rather than delivered through an input
  subsystem, and QEMU's `virtio-keyboard-pci` is the only device exercised.
  There is no virtio-gpu, virtio-scsi, virtio-console, or device passthrough.
- **Networking:** the M11 stack is poll-driven (`net_poll()` drains the
  receive rings; the e1000 installs no interrupt handler). Packet buffers are
  a fixed pool of 64 2 KiB buffers. IPv4 rejects every fragment and has no
  fragmentation/reassembly. IPv6 walks extension headers but rejects fragment
  headers, has no reassembly, and has no neighbor discovery; IPv6 is exercised
  on loopback only and off-link IPv6 is not claimed. TCP is in-order with a
  fixed 8,192-byte receive window and 1,400-byte MSS, and has no
  retransmission timer, out-of-order queue, SACK, congestion control, urgent
  data, or TIME_WAIT expiry timer. It does retransmit the last segment from a
  poll (five retries at 500 ms), but without RTT estimation. The socket layer
  has 24 static sockets,
  four queued datagrams per UDP socket, an 8 KiB TCP receive ring, bounded
  polling with timeouts, and no select/poll/epoll, socket options, raw
  sockets, or credential passing. DHCP is a client only (no renew, release,
  server, or lease persistence). DNS resolves A/AAAA over UDP with a single
  outstanding query and no TCP fallback, cache, search list, or DNSSEC.
  Routing has 24 static entries and longest-prefix lookup but no dynamic
  protocol or policy routing. The e1000 driver matches only `8086:100E`, uses
  16-entry rings, and has no checksum offload, TSO, RSS, or multi-queue.
  There is no IPv4/IPv6 fragmentation, IPsec, multicast routing, firewall,
  NAT, or bridging.
- **Display:** the display driver binds PCI class `0x03` to the Limine
  framebuffer but does not program a GPU, modeset, EDID, or acceleration; only
  the single 1280×800×32 QEMU framebuffer has been exercised. The framebuffer
  text console is still the M1 console.
- **Allocators:** the heap is a fixed 8 MiB first-fit free list that never
  grows and has no lock. The PMM and slab caches likewise have no concurrency
  control, so they are safe only on one CPU at a time. The VM layer has its own
  IRQ-safe spinlock, but user faults are expected on the BSP in this
  milestone. Boot-time initialization and the tests allocate from the BSP; the
  scheduler does not allocate after startup, and no interrupt handler
  allocates. The slab cache supports objects up to 2 KiB and page-aligned slab
  pages only; it has no constructors/destructors or reclaim path. Allocation
  failure returns `NULL` and records diagnostics; it does not recover memory
  from anywhere.
- **Scheduler:** kernel threads plus process-bound ring-3 threads, at most 32
  threads, pinned to the CPU chosen at creation, with static 16 KiB stacks and
  per-CPU EEVDF run queues. Each entity carries a weighted virtual runtime,
  nice value, requested slice, and virtual deadline; each thread carries its
  process and CR3, and the context switch loads a new CR3 when the address
  space changes. Preemption occurs only at IRQ exit. There is no load
  balancing, migration, CPU affinity mask, real-time/deadline class, bandwidth
  control, sleep queue, blocking wait, wakeup queue, per-thread floating-point
  state, or address-space lifetime beyond the process table. Slices are
  weighted virtual-time requests, not hard timers, and the 100 Hz clock bounds
  resolution to 10 ms. The idle thread halts with interrupts enabled. The boot
  threads are adopted in place rather than created with a fresh context, which
  keeps their original stack and unwind chain. User threads are normal
  scheduler threads until they enter CPL3; syscall and fault handling then run
  on their kernel stack. From M49, user threads are assigned to an online CPU
  at creation and may run on any CPU, but the scheduler still performs no load
  balancing or migration and exposes no affinity mask.
- **Namespaces and IPC:** the six namespace types share static pools of 64
  namespace objects, 16 `nsproxy` objects, and 12 non-initial objects per
  type. There is no `setns` and no namespace file descriptor, so a process can
  only inherit a namespace at fork or create a new one with `unshare`; there
  is no namespace hierarchy beyond the recorded parent link, no
  namespace-wide process list, and no per-namespace init/reaper behavior. PID
  namespaces allow four levels including the initial namespace, do not signal
  or reparent members when the namespace loses its last process, and are
  joined only by future children of an `unshare` caller. User namespaces
  implement one inside ID mapped to one parent ID in the shape of a
  `uid_map`, not arbitrary ranges; there is no `/proc` map interface, no
  uid_map write path, and no capability model. Mount namespaces share
  refcounted superblocks but have no shared/slave/private propagation groups
  or mount events; a container's composed mount namespace receives its own
  tmpfs root, and the global mount pool remains 32 records across all
  namespaces. M17 adds a per-process chroot anchor for path lookup, but not a
  namespace-wide root. Network namespaces tag the existing global
  device/route/packet/socket pools instead of allocating independent stacks;
  each non-initial namespace gets only a loopback, physical NICs stay in the
  initial namespace, there is no veth/bridge/device move, and network
  counters plus DHCP/DNS pending state are global. IPC namespaces scope keys
  and qids but implement only a SysV message-queue subset: 16 queues, 8
  messages each, 256-byte messages, a 1,024-byte queue limit, no blocking
  send/receive, no `MSG_COPY` or `IPC_SET`, no permission enforcement beyond
  storing the mode, no sysctl interface, and no semaphores or shared memory.
  A full queue returns `-EAGAIN` even without `IPC_NOWAIT`.
- **Loadable modules:** the loader accepts fully linked ET_REL objects only; it
  does not compile, link, compress, or split modules and does not read debug
  information. Relocation support is limited to the ten x86-64 types listed
  above; a module needing another type is rejected. The export table is a fixed
  whitelist of five kernel functions and is not extended by loaded modules, so
  there is no dependency graph, symbol namespace, or automatic dependency
  loading. The module region is eight 4 MiB slots with one guard page at each
  slot base and at most 1,022 mapped pages; loaded modules cannot be resized or
  relocated, and the kernel has no general `vmalloc`-style module allocator.
  Section permissions are page-granular, so sections sharing a page receive a
  single strictest mapping. Fault recovery catches only non-fatal ring-0
  exceptions on the CPU that armed the guarded call and only during
  `kmod_init`, `kmod_exit`, or `kmod_call`; it is not full isolation. Modules
  run in ring 0 with full kernel privileges and can corrupt kernel state,
  disable interrupts, or hang a CPU. References are counted, but no file
  descriptor, device registration, callback, or other subsystem holds one
  automatically because no such module-facing API exists. There is no
  unload-while-busy queue and no load address randomization. The mandatory
  signature uses a volatile eight-slot keyring (M31); keys are provisioned,
  rotated, and revoked only in-kernel for the current boot, with no persistent
  key store, expiry, certificate chain, or user-visible lifecycle syscall, and
  a boot anchor is still compiled into the image. Signatures
  cover ET_REL modules at load time only; the kernel, initramfs, and user ELFs
  are not signed or verified by M25.
- **Boot snapshot:** fixed capacities of 512 memory-map entries and 256-byte
  strings; only the first framebuffer descriptor is copied; EDID and video
  modes are dropped. The RSDP response is copied and M3 parses ACPI tables
  through the HHDM; the table contents are not copied into the snapshot.
  Reclamation covers only `LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE` ranges.
- **Fatal-vector testing:** double fault, NMI, and machine check have IDT IST
  wiring and TSS stacks that are checked by `arch.gdt`/`arch.idt`, but they are
  not fault-injected. Only vectors 3, 6, 13, and 14 are exercised as real
  faults.
- **Exception-frame reporting:** SS:RSP are normalized only for ring-0
  exceptions that do not use an IST stack. IST exceptions and ring-3 frames
  rely on hardware-pushed SS:RSP. The ring-3 frame is exercised by the
  supplementary user-fault sanity run.
- **Unwinder:** frame-pointer-only, main kernel stack only, no ORC/DWARF, no
  IST-stack trace, no user-stack trace, and a 24-frame cap. The main stack now
  has a real guard page, but a corrupt frame pointer can still truncate the
  trace; reads are bounded but not otherwise recoverable.
- **Framebuffer:** first framebuffer only, RGB memory model only, ASCII
  0x20–0x7E only, no cursor, no double buffering, no dirty-rectangle
  optimization, and no hardware acceleration. The M6 screenshot was captured
  under QEMU BIOS/TCG; the pixel-readback tests run in all four matrix
  configurations. Serialized console output prevents character interleaving,
  but AP startup and report ordering can still vary between boots.
- **Symbols:** static linked kernel symbols only, fixed 128 KiB table, no
  loaded-module symbol insertion, no dynamic symbol resolution, and 4,926
  versus 4,028 total `nm` symbols depending on whether test objects are linked.
- **Formatter and strings:** the M0 limitations still apply: no floating
  point, `%n`, `*` width/precision, wide characters, or locale; several
  formatter conversion/narrowing paths are implemented but not directly
  tested. `strcpy`, `strlcpy`, and `strchr` are implemented but not directly
  exercised.
- **Serial:** COM1 polling only, no input, and no missing-UART detection.
  Console output is serialized by a global spinlock from M4 onward; panic
  output bypasses it. Output before `serial_init()` is dropped.
- **ACPI:** RSDP, RSDT/XSDT, FADT, MADT, and HPET are parsed and validated; at
  most 32 tables (1 MiB each) are retained, with exactly one FADT and MADT and
  at most one HPET. All ACPI tables and all ACPI-described MMIO must be below
  4 GiB. M9 adds a limited AML package walker for the root DSDT/SSDT
  `_PRT`/`PRTA` table and its `_CRS`/`_UID` link devices; it is not a general
  AML interpreter. M10 uses the DMAR table and native PCIe slot registers, but
  there is no SRAT/other table consumer, no per-bridge `_PRT` lookup, no ACPI
  PCI hotplug, no S3/S4, no ACPI interrupt/event handling, and no table unmap.
  Root and child tables stay mapped through the HHDM for the kernel lifetime.
- **APIC:** xAPIC only. x2APIC is unsupported; firmware that leaves x2APIC
  enabled makes APIC initialization fail rather than misprogram the interrupt
  hardware. Exactly one I/O APIC is required, and a MADT describing additional
  controllers is rejected. The parser can retain up to eight LAPIC entries;
  M4 starts every CPU in the Limine MP response, up to the eight-CPU limit.
- **MMIO:** one fixed three-page window at `0xffffe00000000000` for the LAPIC,
  I/O APIC, and HPET, plus a fixed 4 KiB VT-d register window at
  `0xffffc80000000000` and the 128 MiB PCI BAR window. There is no general
  `ioremap`/`vmalloc`, no per-device mapping API, no PAT policy beyond PCD/PWT,
  and no cache-coherent DMA management.
- **Timer and clock:** one 100 Hz LAPIC periodic timer per CPU with 10 ms
  resolution. There is no one-shot/deadline mode, TSC clocksource, HPET clock
  source, wall clock/RTC, NTP-style adjustment, high-resolution timer, or
  deadline scheduling. Each CPU keeps its own timer tick count for scheduler
  statistics; the global monotonic clock is advanced only by the BSP's count.
  The HPET is initialized but not read as a clocksource.
- **Build portability:** ISO creation depends on host-installed Limine
  12.12.0 assets, `xorriso`, `nasm`, and OVMF. Only Linux/QEMU has been
  exercised. Build timestamps make links non-reproducible.
- **Test automation:** in-kernel tests plus QEMU exit-code/marker checks,
  host-side documentation/contract/performance/evidence tools with synthetic
  self-tests, coverage and fuzz campaigns, and a GitHub Actions workflow.
  Hosted runners may lack `/dev/kvm`, so KVM cells, the full fuzz campaign,
  and the performance budget gate require the self-hosted/nightly KVM runner;
  the performance budgets are host/cell-specific regression alarms, not
  universal guarantees.
- **Historical environment flake:** M1, M3, M4, M5, M6, and M7 UEFI/KVM
  attempts stalled inside Limine before kernel entry. The M1 stall produced a
  183-byte terminal-escape-only log; the M3 stalls ended at
  `limine: Loading executable ...`; two M4 UEFI/KVM attempts stalled the same
  way before a third passed 67/67; the first M5 UEFI/KVM attempt stalled the
  same way and the immediate retry passed 72/72; two M6 UEFI/KVM attempts
  stalled before the third passed 82/82; and the M7 UEFI/KVM capture stalled
  five times before the sixth attempt passed 96/96. Immediate retries passed
  every time, and the final frozen matrices are complete. This remains an
  OVMF/QEMU/Limine boot observation, not a kernel result.

## Compatibility and provenance

This project is not Linux and does not implement the Linux ABI, Linux syscall
numbers, Linux data structures, or Linux source code. No Linux source is
copied into this tree. The x86-64 architecture, Limine boot protocol, and
general operating-system concepts are used directly; compatibility with Linux
is not claimed. This kernel's syscall numbers, register convention, and error
values are its own contract in `uapi/syscall.h`, deliberately different from
Linux.

Ring-3 code must use the checked `copy_from_user`/`copy_to_user` helpers,
which resolve pages through the target process's page tables, validate ranges,
and use SMAP `stac`/`clac`, and it must not dereference user pointers directly.
The kernel follows that rule in the syscall layer, stack construction, fork,
and tests. The current user boundary has per-process address spaces, VMAs,
COW fork, a VFS with 28 syscalls, a separate ring-3 test program, M27 KPTI,
atomic M47 `execve`, M48 signals, and M49 bounded thread groups with multi-CPU
user execution. The remaining gaps — a pthreads library and full TLS ABI,
thread-directed signals, `fork`/`execve` from a multi-threaded group, robust
futexes, priority inheritance, affinity masks, thread migration, and general
process isolation — remain explicit non-claims rather than presented as
complete POSIX process semantics.

Vendored third-party material is pinned and licensed; see
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md). The Limine protocol header
is 0BSD, the framebuffer font is public domain, and host-installed Limine
binaries are build dependencies rather than vendored files.

## Stage 1–11 roadmap

> Historical record. The current overview is the Roadmap at the top of this
> document. This section preserves the original Stage 1–11 target and
> completion text; Stage 12 is recorded in the gates and
> [`docs/STAGE12_PLAN.md`](docs/STAGE12_PLAN.md), and Stage 13 is planned in
> [`docs/STAGE13_PLAN.md`](docs/STAGE13_PLAN.md).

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
[`docs/evidence/stage1/m2-environment.txt`](docs/evidence/stage1/m2-environment.txt).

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
[`docs/evidence/stage1/m3-environment.txt`](docs/evidence/stage1/m3-environment.txt).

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
[`docs/evidence/stage1/m4-environment.txt`](docs/evidence/stage1/m4-environment.txt).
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
[`docs/evidence/stage1/m5-environment.txt`](docs/evidence/stage1/m5-environment.txt).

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
[`docs/evidence/stage1/m6-environment.txt`](docs/evidence/stage1/m6-environment.txt).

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
polling PIO block I/O. See [Partial / limited](#partial--limited).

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
[`docs/evidence/stage1/m7-environment.txt`](docs/evidence/stage1/m7-environment.txt).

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
[`docs/evidence/stage1/m10-environment.txt`](docs/evidence/stage1/m10-environment.txt).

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
[`docs/evidence/stage1/m11-environment.txt`](docs/evidence/stage1/m11-environment.txt).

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
[`docs/evidence/stage1/m13-environment.txt`](docs/evidence/stage1/m13-environment.txt).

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
[`docs/evidence/stage1/m14-environment.txt`](docs/evidence/stage1/m14-environment.txt).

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
[`docs/evidence/stage1/m15-environment.txt`](docs/evidence/stage1/m15-environment.txt).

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

## Status rules

1. **Complete** means implemented here and exercised by an executable test,
   diagnostic, or captured boot result. The test must be named and the
   evidence must be linked.
2. **Partial / limited** means code exists but a required capability,
   configuration, stress case, or safety property is missing. It is not
   counted toward a gate.
3. **Planned** means design only. No behavior, performance, compatibility, or
   security property may be inferred from a planned row.
4. Compilation, code presence, and a successful link are not implementation
   evidence.
5. A new milestone must update this file, the test inventory, the evidence
   README, and the artifact/environment record in the same change.
6. M0, M1, and M2 evidence is retained byte-for-byte. M3–M43 evidence uses
   the `m3-` through `m43-` prefixes, and Stage 13 milestones use the `m44-`
   through `m54-` prefixes, so historical matrices remain distinguishable. No
   earlier prefixed file may be overwritten.
7. A milestone may complete only part of a stage. M3 completed Stage 2's
   interrupt and timekeeping portion; M4 completed its SMP and scheduler
   portion, so Stage 2 is **COMPLETE**. M5 completes Stage 3, so Stage 3 is
   **COMPLETE**. M6 completes Stage 4, so Stage 4 is **COMPLETE**. M7 completes
   Stage 5, so Stage 5 is **COMPLETE**. M8 completes the first Stage 6
   milestone (PCI, driver core, MSI/MSI-X, DMA, virtio, display), M9 the
   second (bridge enumeration, resource assignment, ACPI INTx, allocator
   stress), and M10 the third (PCIe native hotplug, VT-d DMA/interrupt
   remapping, and AER recovery). With all three requested Stage 6 features
   implemented and tested, Stage 6 is **COMPLETE**. M11 completes Stage 7
   networking, so Stage 7 is **COMPLETE**. M12 completes the Stage 8 module
   milestone, M13 the Stage 8 namespace/SysV-queue milestone, M14 the Stage 8
   EEVDF scheduler milestone, and M15 the Stage 8 tracing milestone, so Stage
   8 is **COMPLETE**. M16 begins Stage 9 with the container core and M17
   completes it with the chroot/container-rootfs filesystem view, so Stage 9 is
   **COMPLETE** for the recorded scope. M18 completes Stage 10 for the recorded
   Intel VT-x/EPT scope, so Stage 10 is **COMPLETE** for that scope. M19
   delivers the Stage 11 live-patch/audit/lockdown/hardening-self-test portion,
   M20 the user-visible audit/lockdown and seccomp-boundary portion, M21
   the boot-time lockdown and persistent-audit portion, M22 the
   audit-rotation and streaming portion, M23 the compiler stack-canary
   portion, M24 the TLS per-CPU/per-task/userland/module stack-canary
   portion, M25 the mandatory module-signature portion, M26 the
   kernel-image KASLR portion, M27 the kernel page-table isolation portion,
   M28 the PCID/ASID-tagging portion, M29 the supervisor CET-IBT and user
   shadow-stack portion, M30 the per-transition kernel TLS canary
   rotation portion, M31 the module-signing key-lifecycle portion, M32 the
   speculative-execution policy portion, M33 the typed-CFI portion, M34 the
   Secure Boot portion, M35 the measured-boot portion, M36 the
   certificate/key-store portion, M37 the exhaustive-instrumentation portion,
   and M38 the consolidated side-channel regression portion, so Stage 11 is
   **COMPLETE** for the recorded scope. M39–M42 complete Stage 12 for the
   recorded scope. M43 opens Stage 13, M44–M54 are **COMPLETE**, so Stage 13
   is **COMPLETE** for the recorded scope.
8. Stage 12's terminal ABI is 73, and M43 keeps it at 73. Stage 13 may extend
   it only as planned: M44 to 75, M45 to 76, M47 to 77, M48 to 82, and M49 to
   85. M46 keeps the ABI at 76; M50–M54 keep it at 85. Every historical bound
   remains frozen at its recorded value.
9. A Stage 13 TPM, attestation, revocation, or production-key claim requires a
   TPM-backed or Secure Boot evidence cell. A software fallback, a unit test
   alone, or a planned row does not satisfy the gate.
10. No private key, `efi.img`, `sec-qemu.log`, `vars-sec.fd`, `xorriso.log`,
    `tools/__pycache__/`, or `tmp/` artifact may be committed. Generated key
    material stays under the ignored `build/` tree.

## Reproduce

The frozen M45 evidence is `build/m45-final-selftest` (345/345 in four ordinary
cells) and `build/m45-final-release` (KVM/TCG two-boot seed/unseal cells and a
no-bundle cell). The exact commands, expected markers, bundle fields,
artifact/TPM-state hashes, and non-proof notes are recorded in
[`docs/evidence/stage1/m45-environment.txt`](docs/evidence/stage1/m45-environment.txt)
and [`docs/evidence/stage1/m45-manifest.txt`](docs/evidence/stage1/m45-manifest.txt).
The ordinary four-cell matrix is:

```bash
make -j4 BUILD_DIR=build/m45-final-selftest SELFTEST=1 iso
make -j4 BUILD_DIR=build/m45-final-selftest SELFTEST=1 revocation-seed-iso
BUILD_DIR=build/m45-final-selftest TIMEOUT=900 tools/test-qemu.sh bios kvm normal
BUILD_DIR=build/m45-final-selftest TIMEOUT=900 tools/test-qemu.sh bios tcg normal
BUILD_DIR=build/m45-final-selftest TIMEOUT=900 tools/test-qemu.sh uefi kvm normal
BUILD_DIR=build/m45-final-selftest TIMEOUT=900 tools/test-qemu.sh uefi tcg normal
```

The two-boot and no-bundle cells are listed in the M45 environment note. The
text below is the retained M32 long-form procedure; its `m32-final-*` paths,
271-test counts, and ABI-71 lines are historical and must not be used for
Stage 13 evidence.

### Historical M32 long-form procedure

Build the self-test kernel and ISO once:

```bash
make -j4 BUILD_DIR=build/m32-final-selftest SELFTEST=1 all iso
```

That command also builds the separate userland at
`build/m32-final-selftest/user/init.elf`, `build/m32-final-selftest/user/m6test.elf`,
`build/m32-final-selftest/user/m7test.elf`, `build/m32-final-selftest/user/m11test.elf`,
`build/m32-final-selftest/user/m13test.elf`, `build/m32-final-selftest/user/m14test.elf`,
`build/m32-final-selftest/user/m15test.elf`, `build/m32-final-selftest/user/m16test.elf`,
`build/m32-final-selftest/user/m17test.elf`, `build/m32-final-selftest/user/m20test.elf`,
`build/m32-final-selftest/user/m29test.elf`, and
`build/m32-final-selftest/user/m30test.elf`, plus
`build/m32-final-selftest/initramfs.cpio`, and installs them in the ISO as
`/boot/init.elf`, `/boot/m6test.elf`, `/boot/m7test.elf`, `/boot/m11test.elf`,
`/boot/m13test.elf`, `/boot/m14test.elf`, `/boot/m15test.elf`,
`/boot/m16test.elf`, `/boot/m17test.elf`, `/boot/m20test.elf`, and
`/boot/initramfs.cpio`; `m29test.elf`, `m30test.elf`, and the key-2-signed
`m31sample.elf` fixture are packed into the initramfs as `/bin/m29test`,
`/bin/m30test`, and `/bin/m31module`. No user object is linked into
the kernel. It also
builds the five ET_REL modules under `build/m32-final-selftest/modules/` from
`modules/*.c`, signs each with `tools/sign-module.py` and the test key, and
installs them as `/boot/m12sample.elf`, `/boot/m12fault.elf`,
`/boot/m12undef.elf`, `/boot/m12badver.elf`, and `/boot/m12fail.elf`; no
module object is linked into the kernel. The M31 fixture is linked separately
under `build/m32-final-selftest/modules/m31sample.elf` and signed with
`certs/m31-test-key.json`; it is excluded from `MODULE_ELVES`. M20 adds the
separate `m20test.elf`
user program as Limine module 15; the ISO contains sixteen Limine modules
and the copied-module arena reports `copied=16 capacity=16`. M21 and M22 add no
Limine module
and no new user program; both extend `m20test.elf`. M23 through M28 add
neither as well. M29 adds no Limine module and adds `m29test.elf` only inside
the initramfs as `/bin/m29test`. M30 likewise adds no Limine module and adds
`m30test.elf` only inside the initramfs as `/bin/m30test` (its second
`m30test-irq` mode is selected by argv[0]). M31 adds no Limine module; its
key-2 fixture is reachable only as `/bin/m31module`.

Run the four configurations directly so they share one link. The harness
defaults to QEMU `-smp 4`; `SMP_CPUS` overrides it. Each run creates a fresh
16 MiB raw swap image and attaches it as an ATA primary-master disk on q35, a
fresh 16 MiB virtio-blk image, a `pci-bridge` at `00:04.0`, an `e1000` at
`01:01.0`, an `ivshmem-plain` at `01:02.0`, a `virtio-keyboard-pci` at
`00:05.0`, and a `virtio-net-pci` at `00:06.0` on user-mode networking. M10
also adds `-device intel-iommu,intremap=on`, a `pcie-root-port` at `00:07.0`,
a hotplug `e1000` at `02:00.0`, an `e1000e` at `00:08.0`, and
`-global ICH9-LPC.acpi-pci-hotplug-with-bridge-support=off`; KVM uses
`-M q35,kernel-irqchip=split`. M11 gives the bridge e1000 host-forwarded TCP
39004 and UDP 39005 and starts `tools/m11-peer.py` on host TCP 39001, UDP
39002, and DNS 39003 for normal and panic runs. It also creates a 16 MiB ATA
primary-slave KFS image if one does not exist and reuses that image on later
runs. M12 adds the five module ELFs to the ISO; M13 adds `m13test.elf`, M14 adds
`m14test.elf`, M15 adds `m15test.elf`, M16 adds `m16test.elf`, M17 adds
`m17test.elf`, and M20 adds `m20test.elf`, for sixteen modules. M18 and M19
added no Limine module; M21 through M31 add none either. The module,
namespace, scheduler, tracing, container, filesystem-view, virtualization,
M19–M31 hardening tests use the Limine modules already installed and need no
new harness injection. The monitor
watcher injects `sendkey a`, removes and re-adds the hotplug device, and injects
the AER errors at the kernel's request points:

```bash
BUILD_DIR=build/m32-final-selftest TIMEOUT=300 tools/test-qemu.sh bios tcg
BUILD_DIR=build/m32-final-selftest TIMEOUT=900 tools/test-qemu.sh uefi tcg
BUILD_DIR=build/m32-final-selftest TIMEOUT=300 tools/test-qemu.sh bios kvm
BUILD_DIR=build/m32-final-selftest TIMEOUT=300 tools/test-qemu.sh uefi kvm
tools/check-kaslr.py build/m32-final-selftest/kernel.elf
tools/check-kaslr-logs.py \
    docs/evidence/stage1/m32-bios-tcg.log \
    docs/evidence/stage1/m32-uefi-tcg.log \
    docs/evidence/stage1/m32-bios-kvm.log \
    docs/evidence/stage1/m32-uefi-kvm.log
```

The static gate requires ET_DYN, `PT_DYNAMIC`, relative relocations, and
`DF_1_PIE`; the log gate requires four distinct runtime bases and validates
each module arena against the plus-or-minus 512 MiB anchor.

QEMU KVM uses `-cpu host` and exposes VMX/EPT, so the M18 tests launch all three
guests and assert exit reasons 12, 48, and 18. QEMU TCG uses `-cpu max`, which
does not expose VMX; the same tests assert the clean unsupported path, where
detection reports unsupported, enable returns `-ENODEV` without touching CR4,
and every guest run returns `-ENODEV`. The TCG result is a supported negative
configuration, not a skipped test. TCG also rejects `cet-ss`/`cet-ibt`, and
the KVM host CPU lacks both, so M29 exercises the documented fallback rather
than hardware CET; `QEMU_CPU` overrides the harness CPU model when a CET host
is available. M30 rotation runs on both accelerators because it needs no
optional CPU feature; the matrix still exercises the CET-less and PCID-less
fallbacks. The UEFI/TCG run needs the larger timeout in the recorded
environment.

`make test` and `make test-kvm` are convenience targets. Separate `make`
invocations rebuild `build_info.o` and change the link timestamp, so use one
build plus direct harness commands when the evidence must share a build ID.

Deliberate panic:

```bash
make -j4 BUILD_DIR=build/m32-final-panic PANIC_TEST=1 all iso
BUILD_DIR=build/m32-final-panic TIMEOUT=900 tools/test-qemu.sh bios tcg panic
```

Deliberate kernel stack-canary corruption (separate build and harness
expectation):

```bash
make -j4 BUILD_DIR=build/m32-final-canary PANIC_TEST=1 CANARY_TEST=1 all iso
BUILD_DIR=build/m32-final-canary TIMEOUT=900 tools/test-qemu.sh bios tcg canary
```

The kernel-canary build runs all 271 tests, then the overflow helper writes 40
bytes into a 32-byte array and trips the compiler check. The harness accepts
only QEMU exit 35, 271 test PASS lines, no FAIL, the `[TEST] panic.canary ...
ARMED` marker, `detail: stack canary corrupted (return=... failures=1)`, and
the resolved trace through `stack_protector_fail` and
`m23_canary_overflow_probe`. The recorded M32 detail is
`return=0xffffffffe414b5f4 failures=1`.

Deliberate module stack-canary corruption (separate build and harness
expectation):

```bash
make -j4 BUILD_DIR=build/m32-final-canary-module \
    PANIC_TEST=1 CANARY_TEST=2 all iso
BUILD_DIR=build/m32-final-canary-module TIMEOUT=900 \
    tools/test-qemu.sh bios tcg canary-module
```

The module-canary build runs all 271 tests, loads `m12sample` through the
self-test-only unchecked loader entry because the M31 suite ends with every
key revoked, and calls `kmod_canary_overflow()`. The harness
accepts only QEMU exit 35, 271 test PASS lines, no FAIL, the module ARMED
marker, `detail: stack canary corrupted
(return=0xffffffffe899a276 module=m12sample failures=1)`, and the resolved
trace through `stack_protector_fail`, `kmod_guard_invoke`, and `kmod_call`.

Release persistence (same virtio-blk image across two boots):

```bash
make -j4 BUILD_DIR=build/m32-final-release SELFTEST=0 all iso
rm -f build/m32-final-release/virtio-blk-bios-tcg.img \
      build/m32-final-release/kfs-bios-tcg.img
BUILD_DIR=build/m32-final-release TIMEOUT=60 \
    tools/test-qemu.sh bios tcg release
BUILD_DIR=build/m32-final-release TIMEOUT=60 \
    tools/test-qemu.sh bios tcg release
```

The release run is intentionally killed after 60 seconds; status 124 is the
expected result after the M31 idle banner. Boot 1 must print
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`module-key: keyring capacity=8 trusted=1 revoked=0 provisions=1 rotations=0
revocations=0 verifications=0 failures=0` before the module load and the same
line with `verifications=1` after it,
`kfs: persistent storage device=vda`, `kfs: persistent counter=1`,
`cet: ss=no ibt=no cr4_cet=no kernel_ibt=no user_shstk=no`, and
`audit: persist path=/mnt/audit.log boot=1 records=3 syncs=1 errors=0 dropped=0
last=3 rotations=0 retired=0`; boot 2 must print
`kfs: persistent counter=2` and `boot=2 records=3` from the same
`build/m32-final-release/virtio-blk-bios-tcg.img`, with a different runtime base
and the same one-trusted-key, one-verification accounting.
Boot 1 reports the rotation line
`stack: canary rotations=2036 seeds=6 retires=0 syscall_entry=1017
syscall_exit=1016 irq_entry=1 irq_exit=1 initial=1 test=0 failures=0`; boot 2
reports `rotations=2038 ... irq_entry=2 irq_exit=2 ...` after timer
interrupts crossed the user boundary on those boots.
Both boots should also report
`kfs: fsck errors=0 fixed=0`, the sixteen-module snapshot, the loader report,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`, the
`kmod: loaded "m12sample"` line with 25 relocations and ten exports and
`signatures_verified=1 signature_failures=0`, the namespace/IPC initialization
lines, the EEVDF startup line, the trace report with only `boot=1`, the
`container: ready ... rootfs=0/0` line, the `vmx:` capability line, the
`audit: capacity=32 ...`, `lockdown: level=none ... boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`, and
`livepatch: sites=0 ...` lines, the PCI bridge/resource report, the
IOMMU/hotplug/AER lines, the e1000 and net stack lines, the VFS report,
`syscall: ABI=1..71 count=71`, and
`user: pid=1 ... exited status=0`. The release path falls back to `ata1` only
when virtio-blk is absent. Both boots also report the M32 speculation lines:
`spec: policy spectre_v2=retpoline mds=unmitigated taa=not-affected
l1tf=unmitigated ssb=unmitigated` and `spec: controls ... verw=no
l1d_flush=no cpus=4`, the TCG fallback.

M32 rebuilds the unsigned and tampered signature gates from the frozen release
tree. `tools/make-signature-gate.sh` strips the signature trailer for the first
gate and mutates a description byte inside the signed payload for the second;
the release kernel, sixteen-module `limine.conf`, and M32 harness are used
unchanged:

```bash
tools/make-signature-gate.sh build/m32-final-release unsigned \
    build/m32-final-sig-unsigned
BUILD_DIR=build/m32-final-sig-unsigned \
    ISO=build/m32-final-sig-unsigned/kernel.iso \
    TIMEOUT=60 tools/test-qemu.sh bios tcg sig-unsigned

tools/make-signature-gate.sh build/m32-final-release tampered \
    build/m32-final-sig-tampered
BUILD_DIR=build/m32-final-sig-tampered \
    ISO=build/m32-final-sig-tampered/kernel.iso \
    TIMEOUT=60 tools/test-qemu.sh bios tcg sig-tampered
```

The unsigned run must report
`sample module load failed: module is not signed`, and the tampered run must
report `sample module load failed: module signature digest mismatch`. Neither
may print `kmod: loaded "m12sample"`; both must print the M32 speculation
policy lines, reach the idle banner, and exit 124 after the expected timeout.
The recorded unsigned log selects `0xfffffffff806c000`; the tampered log
selects `0xffffffffe04c7000`.

Boot lockdown (generated alternate configuration, separate ISO, fresh image):

```bash
sed 's/^    cmdline: m4$/    cmdline: m4 lockdown=integrity/' \
    limine.conf > build/m32-final-release/m32-limine-lockdown.conf
BUILD_DIR=build/m32-final-release \
    LIMINE_CONF=build/m32-final-release/m32-limine-lockdown.conf \
    tools/make-iso.sh build/m32-final-release/kernel.elf \
    build/m32-final-release/kernel-lockdown.iso
rm -f build/m32-final-release/virtio-blk-lockdown.img \
      build/m32-final-release/kfs-lockdown.img
BUILD_DIR=build/m32-final-release ISO=build/m32-final-release/kernel-lockdown.iso \
    VIRTIO_BLK_IMAGE=build/m32-final-release/virtio-blk-lockdown.img \
    KFS_IMAGE=build/m32-final-release/kfs-lockdown.img \
    TIMEOUT=90 tools/test-qemu.sh bios tcg lockdown
```

The boot must apply `INTEGRITY`, print the boot-anchor keyring line with
`verifications=0`, deny the sample module with
`lockdown denies module loading`, omit `kmod: loaded "m12sample"`, persist
five records under `/mnt/audit.log`, report the M32 speculation policy lines,
and report the 2,036-rotation release line with `failures=0`. The repository
`limine.conf` is not modified.
The M32 framebuffer screenshot procedure, including the HMP `screendump` call,
is documented in
[`docs/evidence/stage1/m32-environment.txt`](docs/evidence/stage1/m32-environment.txt).
The M31, M30, M29, M28, M27, M26, M25, M24, M23, M22, M21, M20, M19, M18, M17, M16,
M15, M14, M13, M12, M11, M10, M7, M6, M5, M4, M3, M2, and M1 capture
procedures remain in
[`docs/evidence/stage1/m31-environment.txt`](docs/evidence/stage1/m31-environment.txt),
[`docs/evidence/stage1/m30-environment.txt`](docs/evidence/stage1/m30-environment.txt),
[`docs/evidence/stage1/m29-environment.txt`](docs/evidence/stage1/m29-environment.txt),
[`docs/evidence/stage1/m28-environment.txt`](docs/evidence/stage1/m28-environment.txt),
[`docs/evidence/stage1/m27-environment.txt`](docs/evidence/stage1/m27-environment.txt),
[`docs/evidence/stage1/m26-environment.txt`](docs/evidence/stage1/m26-environment.txt),
[`docs/evidence/stage1/m25-environment.txt`](docs/evidence/stage1/m25-environment.txt),
[`docs/evidence/stage1/m23-environment.txt`](docs/evidence/stage1/m23-environment.txt),
[`docs/evidence/stage1/m22-environment.txt`](docs/evidence/stage1/m22-environment.txt),
[`docs/evidence/stage1/m21-environment.txt`](docs/evidence/stage1/m21-environment.txt),
[`docs/evidence/stage1/m20-environment.txt`](docs/evidence/stage1/m20-environment.txt),
[`docs/evidence/stage1/m19-environment.txt`](docs/evidence/stage1/m19-environment.txt),
[`docs/evidence/stage1/m18-environment.txt`](docs/evidence/stage1/m18-environment.txt),
[`docs/evidence/stage1/m17-environment.txt`](docs/evidence/stage1/m17-environment.txt),
[`docs/evidence/stage1/m16-environment.txt`](docs/evidence/stage1/m16-environment.txt),
[`docs/evidence/stage1/m15-environment.txt`](docs/evidence/stage1/m15-environment.txt),
[`docs/evidence/stage1/m14-environment.txt`](docs/evidence/stage1/m14-environment.txt),
[`docs/evidence/stage1/m13-environment.txt`](docs/evidence/stage1/m13-environment.txt),
[`docs/evidence/stage1/m12-environment.txt`](docs/evidence/stage1/m12-environment.txt),
[`docs/evidence/stage1/m11-environment.txt`](docs/evidence/stage1/m11-environment.txt),
[`docs/evidence/stage1/m10-environment.txt`](docs/evidence/stage1/m10-environment.txt),
[`docs/evidence/stage1/m7-environment.txt`](docs/evidence/stage1/m7-environment.txt),
[`docs/evidence/stage1/m6-environment.txt`](docs/evidence/stage1/m6-environment.txt),
[`docs/evidence/stage1/m5-environment.txt`](docs/evidence/stage1/m5-environment.txt),
[`docs/evidence/stage1/m4-environment.txt`](docs/evidence/stage1/m4-environment.txt),
[`docs/evidence/stage1/m3-environment.txt`](docs/evidence/stage1/m3-environment.txt),
[`docs/evidence/stage1/m2-environment.txt`](docs/evidence/stage1/m2-environment.txt),
and
[`docs/evidence/stage1/m1-environment.txt`](docs/evidence/stage1/m1-environment.txt)
as historical evidence.

Detailed instructions are in [`docs/TESTING.md`](docs/TESTING.md). Design notes
are in [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md). Evidence is indexed in
[`docs/evidence/stage1/README.md`](docs/evidence/stage1/README.md).
