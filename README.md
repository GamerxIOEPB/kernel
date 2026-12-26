# x86-64 Kernel — M54 Delivered, Stage 13 Complete

A freestanding monolithic x86-64 kernel built from scratch. The latest
delivered milestone, **M54**, boots through Limine 12.12.0 under BIOS and UEFI64, owns its
physical frame allocator, per-process 4-level page tables, heap, and slab
caches, enforces W^X/NX policy and guard pages, discovers ACPI tables, brings up
the local APIC, one I/O APIC, and the HPET, dispatches external IRQ vectors, and
runs a calibrated 100 Hz LAPIC timer on every CPU. It starts the application
processors through Limine MP, installs per-CPU state, sends IPIs, performs TLB
shootdowns, and runs a per-CPU preemptive EEVDF scheduler with weighted nice
values, virtual deadlines, and priority slices. On top of the
ring-3/syscall and VM foundation it adds a VFS with path resolution, permissions,
a dentry cache, and a mount tree; a tmpfs root and mountable tmpfs instances; an
initramfs unpacked from a reproducible newc cpio module; a named block-device
layer over ATA, RAM, and virtio-blk devices; KFS, a persistent filesystem with
dual superblocks, bitmaps, a checksummed 32-block redo journal, mount-time
replay, and fsck repair; growable page-cache-backed regular files with shared
`mmap`; and 85 syscalls. M8 adds PCI enumeration through ACPI MCFG ECAM with
legacy CF8/CFC fallback, BAR discovery and mapping, a static driver core with
bind/unbind, MSI/MSI-X, coherent DMA, legacy and modern virtio PCI transports,
virtio-blk/net/input drivers, and a framebuffer display driver. M9 adds
bridge-aware recursive enumeration, BAR/resource assignment with bridge
windows, ACPI `_PRT` legacy INTx routing through the I/O APIC, and IRQ/DMA
allocator stress. M10 adds PCIe native hotplug, VT-d DMA remapping with queued
invalidation and interrupt remapping, and PCIe AER parsing, reporting, and
secondary-bus-reset recovery. M11 adds a poll-driven network stack: Ethernet,
ARP, IPv4/IPv6, ICMP/ICMPv6, UDP, TCP, a socket API, packet buffers and
checksums, loopback, virtio-net and a polled e1000 driver, DHCP and DNS clients,
and longest-prefix routing. M12 adds loadable kernel modules: separate x86-64
ET_REL ELFs with `.kmod_info` metadata, ten relocation types, a versioned
kernel export table (five `kmod_*` helpers plus the two stack-protector
symbols), load/unload/reference lifecycle, per-section
W^X in eight guarded 4 MiB slots, and guarded fault recovery during module
init and calls. M13 adds all six namespace types — user, UTS, PID, mount,
network, and IPC — with Linux-style `unshare` flags, per-process namespace
proxies, uid/gid mapping, pending PID namespaces, per-namespace mount tables
over shared superblocks, per-namespace loopback and device filtering, and
namespace-scoped SysV-style message queues. M14 replaces the FIFO round-robin
policy with per-CPU EEVDF scheduling: Linux's 40-entry nice weight table,
weighted virtual runtimes, virtual deadlines, monotonic `min_vruntime`,
eligibility and wakeup clamping, 1–100 ms priority slices, deadline
preemption, scheduler inspection, and the self-only `schedset`/`schedget`
syscalls. M15 adds per-CPU 64-record overwrite-ring tracing with global
monotonic sequence numbers, TSC timestamps, six event categories, aggregate
statistics, scheduler/IRQ/syscall/module/user tracepoints, and the ring-3
`tracectl`/`traceread` syscalls. M16 begins Stage 9 with a container core: a
lifecycle API, fresh six-namespace composition per container, a private tmpfs
mount root with no host mounts, a capability bitmap enforced at creation and on
privileged syscalls, CPU/memory/I/O/PID quotas, and a monotonic seccomp-style
syscall allow mask. M17 completes Stage 9 for the recorded filesystem-view
scope: a per-process chroot anchor with depth-clamped `..`, rooted variants of
the path syscalls, and one-shot container rootfs seeding from a bounded newc
cpio image. M18 adds Stage 10's Intel VT-x/EPT hypervisor: CPUID and
FEATURE_CONTROL detection, CR4.VMXE/VMXON lifecycle, a per-run VMCS and
four-level EPT, identity guest paging, three tiny 64-bit guests that exit on
HLT, an EPT violation, and VMCALL, and host frame reclamation. M19 begins
Stage 11 with live patching (five-byte entry patching with apply/rollback and
AP quiescence), a 32-record audit overwrite ring, a monotonic lockdown policy,
and image hardening self-tests. M20 exposes the audit ring and lockdown policy
through four ring-3 syscalls with initial-namespace/`CAP_SYS_ADMIN` checks,
adds public lockdown get and privileged monotonic set, audits rejected
privileged writes, and makes the two-word seccomp mask fail closed above
syscall 63. M21 adds the boot-time lockdown command-line parameter and the
append-only persistent audit log, exposes a privileged `audit_sync` flush, and
keeps every earlier behavior. M22 bounds that log with rotation and three
retained generations, discovers the next boot id across the retained chain,
exposes a privileged `audit_stream` reader, and keeps every earlier behavior.
M23 adds compiler stack canaries and M24 moves them to TLS: kernel and module
objects now build with `-fstack-protector-strong
-mstack-protector-guard=tls -mstack-protector-guard-reg=fs` and check
`%fs:0x28`. Each CPU has a boot guard, each scheduler thread has its own
canary bound immediately before `context_switch()`, user programs run against
a per-process guard at `0x600000`, and `m12sample` gains instrumented probes
and an exercised failure path. The kernel attributes a module corruption to
`m12sample`, tails through an assembly `__stack_chk_fail` so the real caller
is reported, and panics fail-closed; the legacy global guard and module
exports remain for older modules. M25 makes module signatures mandatory: every
ET_REL module carries a 320-byte RSA-2048 PKCS#1 v1.5 + SHA-256 trailer, and
the loader verifies it after lockdown and before ELF parsing, mapping,
relocation, or execution. The kernel embeds only the public test key; there is
no release off switch, and unsigned, malformed, or tampered modules are denied
with an audit record. M26 makes the kernel itself a relocatable static
ET_DYN/PIE image linked at virtual address 0: Limine applies the `.rela.dyn`
R_X86_64_RELATIVE relocations and, with `kaslr: yes`, chooses a random base in
the topmost 2 GiB. The runtime symbol table rebases through the relocated
`__kernel_start`, the eight-slot module arena is anchored plus or minus
512 MiB from the image so PC-relative module relocations stay within signed
32-bit reach, and every boot publishes its link and runtime bases. M27 adds
kernel page-table isolation: ring 0 always runs on the full kernel PML4, each
process gets a minimal user root, and the entry/return stubs switch CR3 only at
the ring boundary. The minimal root contains user mappings plus the supervisor
entry text, IDT, per-CPU metadata/GDT/TSS page, IST stacks, and scheduler
thread stacks needed before entry assembly reaches the kernel root. Every
user-origin entry switches to the kernel root before C; the return path
restores the saved or published user root immediately before `iretq`. M28 adds
PCID/ASID tagging for that KPTI design when CPUID reports both PCID and
INVPCID: ring 0 keeps PCID 0 on the full kernel root, each process owns an
identifier from 1–4095, and the published user CR3 is `root | pcid`. Context
teardown invalidates with INVPCID type 1 and shoots down peers before the
identifier is recycled; full flushes use INVPCID type 2 including globals.
CPUs with either feature missing keep the M27 untagged CR3/PGE-toggle path, so
the recorded TCG boots exercise the fallback. M29 adds supervisor CET-IBT for
the kernel and per-process user CET shadow stacks. The kernel builds with
`-fcf-protection=branch`; when CPUID reports CET-IBT, the BSP and every AP set
CR4.CET and `IA32_S_CET = ENDBR_EN` while deliberately leaving kernel shadow
stacks disabled. When CPUID reports CET-SS, every user process gets a private
16 KiB shadow stack at `0x7000000000`, mapped Write=0/Dirty=1/NX with initial
PL3 SSP at the top; `fork` deep-copies the pages and resumes the child at the
parent's captured SSP, and the scheduler saves/restores the per-thread SSP.
User #CP exits with status 149 and is accounted. Neither QEMU TCG nor the KVM
host CPU on this machine implements CET, so the hardware paths are gated and
the fallback plus a software `int $21` status-149 probe are the recorded
evidence. M30 rotates those TLS kernel guards at ring-3 boundaries: `%fs:0x28`
and the scheduler slot receive a fresh low-byte-zero value on syscall entry and
exit, user-origin interrupt entry and exit, the first ring-3 entry, and fork
resume, with interrupts disabled across the swap so no interrupted frame
observes a mismatched pair. Finished threads retire their guard on release,
new threads seed a fresh one, userland keeps its single per-process guard, and
the legacy global `__stack_chk_guard` stays fixed for older modules. M31 adds
an eight-slot in-kernel RSA-2048 module-signing keyring: the boot anchor is
provisioned from the compiled-in key-id-1 material, further keys are accepted
only with a matching SHA-256 fingerprint and a canonical 2048-bit modulus,
rotation atomically replaces the trusted key and revokes the old one, and
revocation is permanent for the boot so a revoked id or fingerprint cannot be
re-provisioned. Signature verification acquires the trailer's key id from the
keyring, unknown ids fail `EINVAL`, revoked ids fail `EACCES`, and four audit
types plus provision/rotation/revocation/verification counters record the
lifecycle. M32 adds speculative-execution mitigations: every kernel C indirect
branch compiles through one of fifteen register-specific retpoline thunks,
while modules use inline thunks; CPUID leaf 7 and IA32_ARCH_CAPABILITIES gate
IBRS/IBPB, STIBP, SSBD, MD_CLEAR, L1D_FLUSH, and TSX_CTRL; the BSP and every AP
program IA32_SPEC_CTRL when the features are enumerated, TAA disables TSX when
TSX_CTRL exists, the scheduler issues IBPB when the next thread belongs to a
different process, VERW runs immediately before ring-3 return when the MDS/TAA
policy requires it, and L1D is flushed before VM entry when L1TF and L1D_FLUSH
apply. Unsupported hosts keep retpoline and record the documented fallback.
M33 adds typed forward-edge control-flow integrity beyond ENDBR64: a bounded
target registry records the interface type of every legitimate syscall
handler, module entry/export, and live-patch replacement; indirect calls pass
through a check that requires a canonical, currently mapped text range, a
live ENDBR64 prologue, and the exact type requested by the call site. Wrong
types, unregistered functions, data pointers, and invalid arguments are
denied, counted by reason, and audited. M34 adds UEFI Secure Boot discovery
and fail-closed policy: the kernel samples the firmware `SecureBoot` and
`SetupMode` variables before paging initialization, classifies the platform,
raises lockdown to integrity when Secure Boot is active, and supports
`secureboot=off|detect|require`, where `require` panics before any test or
module load on an inactive platform. A per-build test-signed chain enrolls a
self-signed certificate into db/KEK/PK and chainloads an Authenticode-signed
Limine that enforces BLAKE2b-512 hashes on the kernel and all sixteen
modules. M35 adds measured boot: the kernel discovers the ACPI TPM2 CRB,
starts and self-tests a TPM 2.0, reads and extends PCRs, copies Limine's TCG2
event log before reclaiming bootloader memory, replays the PCR 8 and PCR 9
chains, records an eight-entry kernel measurement log, extends PCR 10, and
compares the read-back value. `tpm=off|auto|require` controls the policy;
`auto` keeps a complete software measurement chain when no TPM exists and
`require` fails closed. M36 adds certificate-chain key management: fixed
608-byte RSA-2048/SHA-256 certificates rooted at the M25 anchor, half-open
monotonic-boot-time validity windows with terminal expiry, and a checksummed
KFS key store that preserves revocation and expiry tombstones across save and
load. M37 makes instrumentation exhaustive: every kernel and module C function
is built with `-fstack-protector-all` and `-finstrument-functions`, a generated
function table records link-time addresses into a recursion-safe per-CPU
coverage engine, and a host audit proves ENDBR64 and canary prologues across
the frozen objects. M38 closes Stage 11 with a consolidated side-channel
regression suite: branchless `nospec` masks at syscall dispatch and
module-export lookup, a CPL3 kernel-read denial probe, and cache-timing
calibration across BIOS/UEFI and TCG/KVM. M39 opens Stage 12 with Intel
microcode revision discovery, a model-specific minimum table, and an
`off`/`warn`/`require` boot policy that fails closed on an unknown, unreadable,
or below-floor revision. M40 adds bounded return-stack-buffer filling on
context switch, ring-3 exit, and VM entry plus a conservative BHI policy that
only claims `BHI_DIS_S` where the CPU enumerates it and readback succeeds. M41
adds a reproducible userspace Spectre-v1/v2 exploit-regression harness,
packaged as the initramfs-only `/bin/specprobe`, with a positive control, an
unmasked and branchless masked v1 model, a best-effort v2 BTB probe, a bounded
contract, a packed checksummed result record, and an explicit TCG
`no-speculation` verdict. M42 completes Stage 12 with the terminal syscall ABI
at 73: `spec_info` returns a fixed 192-byte speculation snapshot to any
process, `spec_control` sets the caller's SSBD policy with AUTO/ON available to
all and OFF restricted to root and denied under confidentiality lockdown, and
the scheduler applies and restores the per-process SSBD bit. M43 opens Stage
13 with a TPM 2.0 sealed key store: AES-256-GCM over the M36 key-store image,
a TPM-sealed data key bound to PCR 7/10, a `keyseal=off|auto|require` boot
policy, and fail-closed `require` behavior. M44 adds nonce-bound TPM 2.0
remote attestation: an endorsement-hierarchy ECDSA P-256 attestation key,
`attest_quote`/`attest_log` syscalls, TCG2 and kernel measurement log retrieval,
a ring-3 attestation probe, and a dependency-free host verifier. M45 adds
signed revocation distribution over the module-signing keyring: a versioned
`KREVB001` bundle with a monotonic serial, an offline RSA-2048/SHA-256
signature, boot-time `/mnt/revocations.bundle` apply, a persistent key-store
trailer, and syscall 76 `revocation_apply` with `/bin/revocationctl`. M46 adds
production Secure Boot key handling: an external offline root, intermediate,
and release signer, a production-only build gate, a compiled anchor
fingerprint checked against the firmware `db`, a `secureboot=production`
policy that rejects test chains, operator enrollment and rotation tooling, and
independent KMODSIG1 module signatures. M47 adds atomic ELF64 `execve` with a
complete staged address space, bounded argv/env vectors, `O_CLOEXEC`
descriptors, immutable image pages, and explicit rejection of interpreters,
non-`ET_EXEC` images, W^X segments, and non-executable files. M48 adds bounded
process signals 1–31 with `sigaction`, `sigprocmask`, `sigpending`, `kill`,
and `sigreturn`: per-process dispositions, blocked masks, and pending sets;
default terminate, ignore, stop, and continue actions; asynchronous delivery
at syscall and interrupt return; synchronous fault delivery from the exception
path; validated user signal frames with a per-process restorer trampoline;
uncatchable and unblockable `SIGKILL`/`SIGSTOP`; signalled-child `waitpid`
status encoding; and exec-time disposition reset. M49 splits the process
into a bounded thread group with a shared address space, descriptors, VFS
root, namespaces, credentials, and dispositions, plus per-thread tid,
scheduler slot, stack, registers, FS base, signal mask and pending set, and
shadow-stack state; it adds `clone`, `futex`, and `set_tid_address`, runs user
threads on any online CPU, and returns `EAGAIN` for `fork`/`exec` from a
multi-threaded group. M50 adds reference bind mounts with recursive and
read-only views and a bounded overlay with copy-up, whiteouts, and opaque
directories. M51 adds per-bridge ACPI `_PRT` routing with bridge/root/swizzle
source tracking and bounded legacy-GSI and MSI/MSI-X CPU affinity with real
delivery evidence. M53 adds a `FUZZ=1` coverage-guided fuzz build, an initramfs-only
`/bin/fuzz` driver, a fixed read-only coverage view, a bounded deterministic
corpus and mutation loop, watchdog/triage handling, and a host campaign
runner. M54 adds calibrated-TSC performance probes, cell-specific TCG/KVM
budgets, a versioned baseline, and a shared CI contract with hosted and local
parity. It runs 403 in-kernel self-tests and drives both a serial console and
a framebuffer console.

**Status:** M0 through M54 are delivered and tested under BIOS/UEFI64 with QEMU
TCG and KVM, using four emulated CPUs; M53 adds the recorded BIOS/KVM ordinary
and `FUZZ=1` cells, and M54 adds BIOS/UEFI64 TCG/KVM self-test cells, release
boot cells, coverage, fuzz smoke, and cell-specific performance budgets. M43,
M44, and M45 also have swtpm cells, and M46 adds production-anchor,
test-chain rejection, and rotation Secure Boot cells. Stages 1–12 are complete
for the recorded scope, and Stage 13 is **COMPLETE** for the recorded scope
with M43 through M54 complete; see
[`docs/STAGE13_PLAN.md`](docs/STAGE13_PLAN.md). For
the delivered stages: Stage 6
delivers PCI, the driver core, MSI/MSI-X, DMA, virtio, display, bridge-aware
resource assignment, ACPI INTx routing, PCIe native hotplug, VT-d
DMA/interrupt remapping, and AER recovery; Stage 7 delivers Ethernet,
ARP, IPv4/IPv6, ICMP/ICMPv6, UDP, TCP, sockets, packet buffers and checksums,
loopback, virtio-net/e1000, DHCP/DNS clients, routing, defensive parsing, and
stress. Stage 8 is complete: M12 delivers loadable modules, M13 the
namespace/SysV-queue milestone, M14 the EEVDF scheduler milestone, and M15 the
tracing milestone. M16 began Stage 9 with the container core and M17 completed
it with per-process chroot and container rootfs seeding. M18 completes Stage 10
for the recorded Intel VT-x/EPT scope. M19 begins Stage 11 with live patching,
audit, lockdown, and hardening self-tests, M20 adds the user-visible
audit/lockdown ABI and fail-closed seccomp boundary, M21 adds the boot-time
lockdown parameter and persistent audit storage, M22 adds bounded
audit-log rotation/retention and streaming retrieval, M23 adds compiler stack
canaries, M24 adds TLS per-CPU/per-task guards, per-process userland
instrumentation, and an exercised module canary, M25 makes RSA-2048/SHA-256
module signatures mandatory, M26 adds KASLR through a relocated PIE kernel
with a rebased symbol table and a KASLR-aware module arena, M27 adds
kernel page-table isolation with a full kernel root, per-process minimal user
roots, and CR3 transitions confined to the ring-3 entry/return assembly, M28
adds PCID/INVPCID tagging behind a dual-feature gate with per-process
identifiers, single-context invalidation before reuse, and the tested M27
fallback, M29 adds supervisor CET-IBT plus per-process user CET shadow
stacks with fork deep-copy, SSP restore, #CP accounting, and a tested no-CET
fallback, M30 adds per-transition TLS guard rotation at the ring-3
boundary plus thread seed/retire lifecycle, M31 adds a fingerprint-validated
module-signing keyring with atomic rotation, permanent revocation, and
key-lifecycle auditing, and M32 adds retpoline indirect branches with
CPUID/MSR-gated IBRS/IBPB/STIBP/SSBD, TSX disable, process-boundary IBPB, VERW
buffer clearing before ring 3, L1D flush before VM entry, M33 adds typed
forward-edge CFI for syscall, module, and live-patch indirect targets, and M34
adds UEFI Secure Boot discovery with a fail-closed require policy and a
test-signed firmware chain, M35 adds TPM 2.0 CRB measured boot with
Limine TCG2 event-log replay, a kernel measurement log, and a software
fallback, M36 adds certificate-chain verification, key validity windows,
a persistent key store with tombstones, M37 adds exhaustive function-entry
instrumentation with per-CPU coverage and a host audit gate, and M38 adds the
consolidated side-channel regression suite with masked speculative indices, a
privileged-read denial probe, and cache-timing calibration. Stage 11 is
**complete** for the recorded scope; M38 is a regression harness, not proof of
attack resistance. Stage 12 opens with M39, which reads the Intel
IA32_BIOS_SIGN_ID revision, compares it with a small recorded model table,
records per-CPU agreement, and enforces `microcode=off|warn|require`; it does
not load microcode or prove that a revision fixes a vulnerability. M40 fills
the RSB on context switch, ring-3 exit, and VM entry, and gates `BHI_DIS_S` on
the enumerated Intel control with a readback check; unsupported hosts are
reported honestly, not claimed as mitigated. M41 adds an initramfs-only
`/bin/specprobe` and a kernel harness that validates its packed result record.
The control proves the timing harness works; KVM v1 leaks 256/256 unmasked and
0/256 masked; v2 is best-effort; TCG reports `no-speculation` because it has no
speculation model. The probe uses only its own userspace addresses and never
scans kernel memory. M42 completes Stage 12 by raising the ABI to 73 with
`spec_info` and `spec_control`, adding per-process SSBD policy with scheduler
apply/restore, and extending the probe with a ring-3 info/control mode. OFF is
root-only and denied under confidentiality lockdown; the frozen historical ABI
prefixes remain at 71. M43 opens Stage 13 with an AES-256-GCM and TPM 2.0
sealed key store over the M36 format. A random 256-bit data key is sealed to
PCR 7 and PCR 10 by default, the envelope header is authenticated as GCM AAD,
and `keyseal=off|auto|require` defaults to `auto`. `require` fails closed when
the TPM, policy, authentication, or persistent storage is unavailable; `auto`
may fall back to the plaintext store but reports `unsealed` and never counts a
fallback as sealed. The recorded evidence includes KVM/TCG two-boot seal and
unseal cells, no-TPM fallback, require denial, PCR-mismatch, and tag-tamper
cells. M44 adds remote attestation without changing the module count: the
endorsement-hierarchy AK signs a caller-nonce TPM2 quote over a bounded PCR
selection, `attest_quote` returns the versioned record with the AK public area,
selected PCRs, `TPMS_ATTEST`, and signature, and `attest_log` pages the TCG2
and kernel measurement logs. The ABI rises to 75 with the M42/M43 bounds
pinned at 73, and the synthetic test backend stays out of the syscall ABI.
`/bin/attestprobe` runs in ring 3, and `tools/verify-quote.py` checks the
signature, nonce, PCR digest, and both log replays from public bytes only. M45
adds signed, file-based revocation distribution: an 80-byte versioned bundle
header with a monotonic serial, issuance metadata, and an issuer SHA-256
fingerprint; 40-byte key-id/fingerprint entries; and a 256-byte RSA-2048
PKCS#1 v1.5 SHA-256 signature from a compiled-in revocation key separate from
the M25 anchor. `revocation_boot()` applies `/mnt/revocations.bundle` before
module loading, the applied serial and tombstones persist in a 56-byte trailer
after the M36 key-store records, and syscall 76 `revocation_apply` (plus the
initramfs-only `/bin/revocationctl`) applies or queries bundles for root in
the initial user namespace. Equal/lower serials, malformed bundles, bad
signatures, duplicate or conflicting entries, unknown ids, fingerprint
mismatches, and self-naming bundles are denied without changing the keyring or
serial. M46 adds production Secure Boot key handling without changing the ABI
or module count: a build-time hierarchy gate (`PROD_SB=1`) requires an offline
root, an intermediate, and a release signer under `SECUREBOOT_KEY_DIR`,
verifies the chain, rejects test-labelled subjects, and compiles only the
release certificate's public SHA-256 fingerprint and subject into the kernel.
At boot the kernel reads the firmware `db` variable, walks its
`EFI_SIGNATURE_LIST` X.509 entries, skips the 16-byte `EFI_SIGNATURE_DATA`
owner, and classifies the observed anchor as `production`, `test`, or
`unknown`; `secureboot=production` requires active Secure Boot and the compiled
production anchor, while `off`, `detect`, and `require` keep their M34
behavior. `tools/sign-boot-chain.sh` verifies the chain, PE-signs Limine and
the enrollment bootstrap with the release key, signs independent KMODSIG1
module copies, signs a chain manifest, and emits PK/KEK/db `.auth` payloads;
`tools/make-prod-key-hierarchy.sh` generates a throwaway hierarchy under
`build/`. Rotation trusts the old and new release certificates in `db` while
signing with the new key, and the old-key image is rejected once `db` holds
only the new certificate. See
[`KERNEL_STATUS.md`](KERNEL_STATUS.md)
for the living status, limitations, roadmap, and evidence.

The userland is genuinely separate: `user/` has its own Makefile and links
sixteen freestanding programs, `init.elf`, `m6test.elf`, `m7test.elf`,
`m11test.elf`, `m13test.elf`, `m14test.elf`, `m15test.elf`, `m16test.elf`,
`m17test.elf`, `m20test.elf`, `m29test.elf`, `m30test.elf`, `m38test.elf`,
`specprobe.elf`, `attestprobe.elf`, and `revocationctl.elf`, plus the
`initramfs.cpio` archive. The five M12 test modules are separate ET_REL objects
built from `modules/`. The kernel consumes all sixteen as Limine modules;
`m29test.elf`, `m30test.elf`, `m38test.elf`, `specprobe.elf`,
`attestprobe.elf`, and `revocationctl.elf` are packed
into the initramfs as `/bin/m29test`, `/bin/m30test`, `/bin/m38test`,
`/bin/specprobe`, `/bin/attestprobe`, and `/bin/revocationctl`; the probes and
tool are not Limine modules,
the key-2-signed
`m31sample.elf` fixture is packed as `/bin/m31module`, the leaf-signed
`m36sample.elf` fixture is `/bin/m36module`, and no
user object, archive byte, user symbol, module object, or module symbol is
linked into `kernel.elf`. M21 through M28 add no
user program and no Limine module; they reuse the ten user programs and
sixteen modules, extending `m20test.elf` with an `audit_sync` denial probe in
M21, `audit_stream` pointer and privilege probes in M22, and a
deliberate canary-overflow child in M24. M29 adds no Limine module and adds
`m29test.elf` only inside the initramfs; M30 likewise adds no Limine module and
adds `m30test.elf` only inside the initramfs, selecting its IRQ-spin mode by
argv[0]; M31 adds no Limine module and adds only the key-2-signed initramfs
fixture; M32 adds no Limine module, no user program, and no workload, reusing
`/bin/m30test` for its ring-3 probes; M33 likewise adds no Limine module, no
user program, no initramfs file, and no workload, and M34 adds only the
Secure Boot test image, its enrollment bootstrap, and signed Limine, with no
kernel module, user program, initramfs file, or runtime workload. M35 likewise
adds no kernel module, user program, initramfs file, or runtime workload; it
adds only the TPM policy token, a `measured_boot: yes` Limine config line, and
the swtpm harness path. M36 adds no Limine module and no user program, but it
does add the leaf-signed `m36sample` module as the initramfs file
`/bin/m36module` for the chain test. M37 adds no Limine module, user program,
initramfs file, or runtime workload; it reuses the existing sixteen modules
and the self-test harness. M38 adds no Limine module and no Limine workload,
but adds the initramfs-only `m38test.elf` as `/bin/m38test`. The four
lockdown/audit-persistence tests, four rotation/streaming tests, five M24
stack-canary tests, five M25 signature tests, six M26 KASLR tests, six M27
KPTI tests, six M28 PCID tests, nine M29 CET/shadow-stack tests, five M30
rotation tests, six M31 key-lifecycle tests, six M32
speculation/ABI tests, five M33 CFI/ABI tests, six M34
Secure-Boot/ABI tests, seven M35 measured-boot/ABI tests, seven M37
instrumentation/ABI tests, and seven M38
side-channel/nospec/probe/timing tests are kernel-only except for those ring-3
workloads,
and
the M19 patch targets exist only in self-test builds. M39 and M40 add no
Limine module, user program, initramfs file, or runtime workload; their ten
tests are kernel-only. M41 adds no Limine module and no syscall, but adds the
initramfs-only `specprobe.elf` as `/bin/specprobe` and runs it from the kernel
harness; the probe is not part of the Limine module set or the kernel C-function
audit. M42 adds syscalls 72/73 and extends that probe with mode 5 for ring-3
info/control, but still adds no Limine module or initramfs file. M43 adds no
Limine module, no user program, and no initramfs file; it keeps the ABI at 73
and adds six kernel-only tests plus the keyseal variant ISOs. M44 raises the ABI
to 75 and adds the initramfs-only `/bin/attestprobe` and host verifier; it adds
no Limine module and six kernel/ring-3 attestation tests. M45 raises the ABI to
76 and adds the initramfs-only `/bin/revocationctl`, `/bin/m45module`, and
`/etc/revocations.bundle`, plus five revocation/ABI tests; it adds no Limine
module and keeps the module count at 16. M46 adds no syscall, no Limine module,
no user program, and no initramfs file; its five anchor/policy/rotation/ABI
tests are kernel-only, and the production key hierarchy lives outside the
source tree. M47 raises the ABI to 77 with `execve`, adds the initramfs-only
`/bin/exectest`, `/bin/exectarget`, `/bin/execmutable`, `/bin/execnoexec`,
`/bin/execbad`, `/bin/execwx`, and `/mnt/exectarget`, and adds six exec/ABI
tests; it adds no Limine module and keeps the module count at 16. M48 raises
the ABI to 82 with `sigaction`, `sigprocmask`, `sigpending`, `kill`, and
`sigreturn`, adds the initramfs-only `/bin/sigtest`, and adds seven signal/ABI
tests; it adds no Limine module and keeps the module count at 16. M49 raises
the ABI to 85 with `clone`, `futex`, and `set_tid_address`, adds the
initramfs-only `/bin/threadtest`, and adds seven thread/SMP/ABI tests; it adds
no Limine module and keeps the module count at 16. The M12 mutation tests
use the selftest-only unchecked loader entry because they deliberately rewrite
module metadata; the M24 module canary uses that same self-test-only path
because the M31 suite ends with every key revoked, the M25 enforcement test and
the M26 module-arena test use signature-enforcing entries, and normal boot
loading still enforces lockdown and signatures. The shared interfaces are the
deliberately
small, non-Linux ABI in `uapi/syscall.h`, the tracing ABI in `uapi/trace.h`,
the module ABI in `uapi/kmod.h`, the probe record ABI in
`uapi/specprobe.h`, the attestation record ABI in `uapi/attest.h`, and the
revocation bundle ABI in `uapi/revocation.h`.

## Quick start

Requirements: Linux x86-64, GCC, GNU ld, NASM, GNU make, QEMU, xorriso, Limine
12.12.0 host tools/assets in `/usr/bin/limine` and `/usr/share/limine`, and OVMF
at `/usr/share/edk2/x64/OVMF.4m.fd`.

```bash
make                  # build the self-test kernel
make test             # BIOS + UEFI64 under QEMU TCG, -smp 4
make test-kvm         # BIOS + UEFI64 under QEMU KVM, -smp 4
make test-panic       # deliberate page-fault panic path
make test-canary      # deliberate kernel stack-canary corruption path
make test-canary-module # deliberate module stack-canary corruption path
make inspect          # ELF layout, Limine requests, symbols
```

Artifacts:

```text
build/selftest/kernel.elf
build/selftest/kernel.iso
build/selftest/user/init.elf
build/selftest/user/m6test.elf
build/selftest/user/m7test.elf
build/selftest/user/m11test.elf
build/selftest/user/m13test.elf
build/selftest/user/m14test.elf
build/selftest/user/m15test.elf
build/selftest/user/m16test.elf
build/selftest/user/m17test.elf
build/selftest/user/m20test.elf
build/selftest/user/m29test.elf
build/selftest/user/m30test.elf
build/selftest/initramfs.cpio
build/selftest/modules/m12sample.elf
build/selftest/modules/m12fault.elf
build/selftest/modules/m12undef.elf
build/selftest/modules/m12badver.elf
build/selftest/modules/m12fail.elf
build/selftest/modules/m31sample.elf
build/selftest/logs/{bios,uefi}-{tcg,kvm}.log
```

For a release kernel with no test code, for the persistent virtio-blk check, and
for the KASLR gates:

```bash
make -j4 BUILD_DIR=build/m32-final-release SELFTEST=0 all iso
rm -f build/m32-final-release/virtio-blk-bios-tcg.img build/m32-final-release/kfs-bios-tcg.img
TIMEOUT=60 BUILD_DIR=build/m32-final-release tools/test-qemu.sh bios tcg release
TIMEOUT=60 BUILD_DIR=build/m32-final-release tools/test-qemu.sh bios tcg release
tools/check-kaslr.py build/selftest/kernel.elf
tools/check-kaslr.py build/m32-final-release/kernel.elf
tools/check-kaslr-logs.py \
    docs/evidence/stage1/m32-bios-tcg.log \
    docs/evidence/stage1/m32-uefi-tcg.log \
    docs/evidence/stage1/m32-bios-kvm.log \
    docs/evidence/stage1/m32-uefi-kvm.log
```

The multi-log gate proves that the committed boots chose distinct randomized
bases and that each module arena follows the plus-or-minus 512 MiB anchor. M32
rebuilds the unsigned and tampered signature gates with
`tools/make-signature-gate.sh` from the frozen release tree; both deny
`m12sample` and retain the speculation policy lines. The procedure is
documented in [`docs/TESTING.md`](docs/TESTING.md). M32 also re-exercises
signature enforcement in the self-test matrix, the dedicated key-lifecycle
tests, and the release load.

The QEMU harness defaults to `-smp 4`; set `SMP_CPUS` to override it. Each
self-test boot gets a fresh 16 MiB raw swap image on the ATA primary master, a
16 MiB KFS image on the ATA primary slave, a fresh 16 MiB virtio-blk image, a
`pci-bridge` at `00:04.0`, an `e1000` at `01:01.0`, an `ivshmem-plain` at
`01:02.0`, a `virtio-keyboard-pci` at `00:05.0`, and a `virtio-net-pci` at
`00:06.0` on QEMU user-mode networking. M10 adds an `intel-iommu` with
`intremap=on`, a `pcie-root-port` at `00:07.0` with an `e1000` behind it, and an
`e1000e` at `00:08.0`; KVM uses `-M q35,kernel-irqchip=split` so interrupt
remapping works. M11 gives the bridge e1000 host-forwarded TCP 39004 and UDP
39005 and starts `tools/m11-peer.py` on host TCP 39001, UDP 39002, and DNS
39003 for normal and panic runs. The harness removes and re-adds the hotplug
`e1000`, injects correctable/uncorrectable AER errors through the HMP monitor,
and stops the peer after the run. M12 adds the five module ELFs to the ISO;
M13 adds `m13test.elf`, M14 adds `m14test.elf`, M15 adds `m15test.elf`,
M16 adds `m16test.elf`, M17 adds `m17test.elf`, and M20 adds `m20test.elf`,
for sixteen modules. M18, M19, M21, M22, M23, M24, M25, M26, M27, M28, M29,
M30, M31, and M32
add no Limine module;
their VMX, live-patch/audit/lockdown, boot-lockdown/persistent-audit,
audit-rotation/streaming, compiler-canary, TLS
per-CPU/per-task/module-canary, module-signature, KASLR, KPTI, PCID,
CET/shadow-stack, guard-rotation, key-lifecycle, and speculation tests run in
the kernel,
and M21–M24 reuse
`m20test.elf` for the ring-3 `audit_sync`, `audit_stream`, and
canary-overflow probes. M29's ring-3 workload is `m29test.elf` inside the
initramfs as `/bin/m29test`, loaded through VFS; M30's is `m30test.elf` as
`/bin/m30test`, also loaded through VFS. M31 keeps its key-2 fixture only at
`/bin/m31module`; M32 reuses `/bin/m30test` and adds no artifact. The module, namespace,
scheduler, tracing, container,
filesystem-view, virtualization, user-visible audit/lockdown, M21 audit-sync,
M22 audit-stream, M24 stack-canary, M25 signature, M26 KASLR, M27 KPTI, M28
PCID, M29 CET, M30 guard-rotation, M31 key-lifecycle, and M32 speculation tests
use the Limine
modules already installed and need no new harness injection. The
`sig-unsigned`
and `sig-tampered` modes instead boot separate ISOs from
`tools/make-signature-gate.sh`; the repository `limine.conf` stays at
`cmdline: m4`, adds `kaslr: yes`, and lists sixteen `module_path` entries. The
KVM harness uses `-cpu host` and executes all three
guests; TCG's `-cpu max` does not expose VMX and exercises the clean unsupported
path. `QEMU_CPU` overrides the CPU model for both accelerators; neither model
on this host exposes CET, so the CET-less fallback is what the recorded logs
exercise. The
e1000 at `01:01.0` supplies the legacy
INTx endpoint and the ivshmem device supplies the 64-bit prefetchable BAR. The
release path prefers `vda` and falls back to `ata1` only when virtio-blk is
absent. The virtio-blk image is reused across release boots, which is what
makes the persistence check observable.

## What M49 actually does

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

## What M54 actually does

- Adds calibrated-TSC performance probes in `kernel/perf.c` and
  `include/kernel/perf.h` for boot-to-idle, self-test duration, `getpid`
  round-trip, `fork`+`waitpid`, futex wake, VFS open/stat/read, tmpfs
  write/read, loopback TCP round-trip, and a virtio-blk read. Each probe reports
  sample count, min/median/p95/max nanoseconds, TSC source and frequency, and a
  firmware-accelerator cell identity such as `bios-kvm` or `uefi-tcg`.
- Adds the initramfs-only `/bin/perfprobe` user helper for the `getpid`,
  `fork`, and futex round-trip probes. It writes bounded TSC sample pairs to
  `/perfprobe.out`, which the kernel validates, records, and removes; the VFS,
  tmpfs, TCP, and block probes run in the kernel.
- Emits deterministic `[PERF] {...}` JSON lines with alphabetically ordered
  keys and one aggregate `perf:` line per report. Release boots report
  boot-to-idle timing before idle; self-test builds report self-test duration
  after the suite and keep boot/self-test phase budgets separate from
  microbenchmark budgets.
- Adds `tools/perf-budget.py` and the versioned `docs/perf-baseline.json`.
  Budgets are cell-specific, with documented TCG and KVM tolerances; missing
  baselines, missing cells, malformed reports, or missing probe budgets fail
  closed, while an over-budget measurement exits with status 2. The tool also
  provides synthetic under-budget/over-budget checks, JSON/report output, and
  baseline extraction.
- Adds `docs/ci-contract.json`, the generated `include/kernel/ci_contract.h`,
  and `tools/ci-contract.py` to keep job IDs, per-job workflows, required
  checks, timeout, artifact names, fuzz smoke/full limits, performance
  settings, and local parity in one contract. Adds `.github/workflows/ci.yml`
  with build, documentation, TCG matrix, coverage, evidence-hash, and nightly
  KVM jobs, plus `.github/workflows/nightly-fuzz.yml` for the scheduled/manual
  hosted fuzz smoke campaign. Hosted runners record the `/dev/kvm` limitation;
  KVM, the full fuzz campaign, and performance budgets run when KVM is
  available.
- Adds `tools/ci-local.sh` and `make ci` as the local parity path for the
  required checks, with `nightly-fuzz` and `nightly-kvm` modes, plus
  `tools/check-docs.py` for local links/code fences and
  `tools/check-evidence-hashes.py` for frozen evidence SHA-256 manifests. CI
  uploads logs, coverage, fuzz corpus, and perf JSON artifacts.
- Adds tests 397–403 for `getpid`, `fork`, VFS/tmpfs, futex, deterministic
  report/budget checks, the CI contract, and the unchanged 85-call ABI. The
  ordinary BIOS/UEFI TCG/KVM matrix, release boot cells, coverage cell, and
  fuzz smoke campaign are recorded in `m54-*` evidence with cell-specific
  budgets.

Budgets are regression alarms for the recorded tree and host cell, not a
universal performance guarantee or a benchmark for other systems.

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

## What M52 actually does

- Adds a separate `COVERAGE=1` build mode under `build/coverage`. Every C
  translation unit is compiled with GCC `-fsanitize-coverage=trace-pc` and
  keeps `-g` debug information; the release and ordinary self-test build flags
  and object trees are unchanged. Kernel and module objects share the mode,
  and the module export table resolves the sanitizer callback only in coverage
  builds.
- Adds a recursion-safe `__sanitizer_cov_trace_pc` collector. PCs are
  normalized to `(range, offset)` keys so a KASLR slide does not change a
  report. Each CPU owns bounded four-way PC and edge tables plus a global
  unique-edge bitmap; evictions, table pressure, and suppressed recursive
  calls are counted. Kernel text is range 0 and loaded module text is
  registered and removed with the module.
- Emits a versioned, checksummed serial block with the build id, runtime PIE
  base, instrumented ranges, sorted PC and edge records, bounded chunks, and
  loss counters. A test-only request dumps the block during the suite, and the
  end-of-suite hook dumps the final state before the summary.
- Adds `tools/coverage-report.py`, which verifies the dump checksum, recovers
  the instrumented block universe from every `__sanitizer_cov_trace_pc` call
  in the ELF, symbolizes PCs with `addr2line`, derives direct conditional-jump
  outcomes from `objdump`, and writes a Markdown report plus JSON. The report
  contains per-subsystem and total line and branch coverage and can gate a
  recorded baseline with a percentage-point tolerance.
- Adds tests 384–389 for collection, edge coalescing, dump validation, module
  range registration, runtime-base normalization, and the unchanged 85-call
  ABI. Normal builds still run 389 tests with the collector inactive.

The coverage build is evidence for the paths exercised by the self-test suite
in that build. It is not a production profiler and it does not change the
stable syscall or Limine-module interface.

## What M51 actually does

- Parses per-bridge ACPI `_PRT` packages and keys routes by bus, slot,
  function, and pin. A bridge package is associated with its bus through
  `_BBN`, the root PCI HID (`PNP0A03`/`PNP0A08`), or bus 0; link names resolve
  through the link device's `_CRS` interrupt descriptor or `_UID`. Route
  resolution walks the parent bridges, tries the bridge table first, then the
  root `_PRT`, then the standard swizzle, and records `bridge`, `root`, or
  `swizzle` as the source. Every route is dumped with bus, slot, function,
  pin, GSI, link, and bridge.
- Adds bounded affinity for routed legacy GSIs and bound MSI/MSI-X vectors.
  A mask must be nonempty, contain only online CPUs, and fit
  `KERNEL_MAX_CPUS`; the full selected set is recorded and the lowest selected
  CPU's APIC ID is programmed into the I/O APIC entry. MSI updates the message
  destination, MSI-X updates every table entry (or the IOMMU IRTE), and
  disabling the vector unbinds it. There is no automatic balancing.
- Uses the existing q35 e1000 behind `pci-bridge` for real INTx delivery and
  the `00:08.0` e1000e for MSI/MSI-X. The live firmware exposes 128 root
  `_PRT` entries and no bridge table, so the per-bridge path is proved by an
  AML fixture with `PBRG` (`_BBN=1`) and `LNK1`/GSI 33; fallback cells prove
  root GSI 21 and swizzle GSI 10 before restoring live routing.

## What M50 actually does

- Extends the VFS mount record with a kind, a read-only view, and a serial, and
  adds `MS_BIND`, `MS_REC`, and `MS_RDONLY` to `mount`. A bind resolves its
  source through the caller's mount namespace and root, references the source
  superblock and dentry tree without copying data, supports directory and file
  targets, and unmounts only the bind. A recursive bind exposes the source
  subtree, including nested source mounts, through one shared-tree view; cycles
  and unbounded recursion are rejected with `-EINVAL`. A read-only bind
  rejects writes, truncate, chmod, create, mkdir, unlink, rmdir, and rename
  with `-EROFS` without changing the source mount.
- Adds an `overlay` filesystem type with one to four `lowerdir` entries, one
  `upperdir`, and one `workdir`, all on tmpfs or KFS. Lookups read the upper
  layer first and then the lowers in configured order; directory reads merge
  layers deterministically. A writable open or truncate copies the file and
  missing parent directories into the upper layer before the operation, and
  the lower layer stays unchanged. Unlink and rmdir create `.wh.` whiteouts;
  `.wh..wh..opq` marks an opaque directory that hides all lower entries.
  Mount validation rejects more than four lowers, a lower that is itself an
  overlay superblock, an upper/work pair that is the same directory or lives on
  different superblocks, and a bind cycle. Overlay mounts use a synthetic
  superblock and consume the existing 32-mount pool; the ABI remains 85 and
  `mount`/`umount` keep numbers 27 and 28.
- Runs seven M50 tests through the initramfs-only `/bin/mounttest`: directory,
  file, and cross-namespace binds; overlay read, copy-up, and whiteout; and
  the ABI/leak check. The directory test also covers read-only bind enforcement,
  recursive bind visibility, bind-only unmount with an open file, and mount
  table exhaustion; the overlay read test covers the layer limit, split
  superblock, self-layer, and bind-cycle rejections.

## What M47 does not do

M47 implements a single-threaded `execve` over regular `ET_EXEC` images. It
does not support shebang scripts, dynamic linking or `PT_INTERP` interpreters,
`execveat`, `fexecve`, setuid/setgid credential transitions, POSIX `ARG_MAX`,
or exec from a multi-threaded process; those image classes are rejected rather
than partially executed. The argv and environment limits are 16 vectors each
and 128 bytes per NUL-terminated string, not the host `ARG_MAX`. "Immutable
image" means the kernel copies the file into private pages at exec time, so
later writes to the backing file cannot change the running image; it is not a
general file-integrity or signature check. The permission test records a
zero-execute-bit denial and a chroot-relative lookup, not a complete security
model for every mount, namespace, or credential combination.

## What M48 does not do

M48 implements a bounded, non-realtime signal subset over a single-threaded
process model. It does not provide POSIX real-time signals or queuing,
`siginfo`/`SA_SIGINFO` payloads, alternate signal stacks, `ptrace`, core
dumps, process groups, terminal job control, or the complete Linux signal
semantics. Dispositions, masks, and pending sets are per process for M48; M49
moves masks and pending sets per thread. The signal frame is a kernel-defined
structure protected by a magic value and a per-process cookie, not a
general-purpose ABI; forged and stale frames are rejected, but the contract is
not a hardened userspace sandbox. Only the documented signal set is accepted;
other numbers are rejected or ignored as described. Delivery points are
syscall return, interrupt return, and the synchronous CPL3 exception path, not
every instruction boundary.

## What M49 does not do

M49 implements a bounded raw thread and futex subset, not a POSIX threads
library. There is no pthread API, thread-local-storage ABI beyond a raw
`CLONE_SETTLS` FS base, thread-directed signal syscall, per-thread credential
or namespace set, thread groups beyond one process, or thread migration after
creation. `fork` and `execve` from a multi-threaded process are refused with
`-EAGAIN` rather than implemented. Futexes support only 32-bit wait/wake:
there are no robust futexes, priority inheritance, requeue/waitbits, PI or
shared/private flag distinctions, or 64-bit futexes. The scheduler is the
existing EEVDF policy with a 10 ms tick; M49 removes the BSP pin and proves
multi-CPU execution, but adds no load balancing, affinity mask, real-time
class, or FPU context. The 64-waiter table and eight-thread group are fixed
bounds, and a full table returns `-EAGAIN`.

## What M50 does not do

M50 implements reference binds and a bounded overlay, not full overlayfs. It
does not implement metacopy, index directories, NFS export, user xattrs,
persistent overlay upper layers across reboot, mount propagation, or
`pivot_root`; the upper layer is an ordinary tmpfs/KFS directory and its
whiteout convention is the documented `.wh.` subset. Nested bind views are
resolved through the shared source tree rather than replicated mount records,
and read-only enforcement is at the VFS operation boundary, not a general
immutable-file guarantee. The mount table remains 32 entries and the overlay
pool four mounts; there is no dynamic remount, no mount-option
reconfiguration, and no test claims complete container-root isolation or
Linux overlayfs compatibility.

## What M54 does not do

M54 adds bounded performance probes, recorded budgets, and a CI contract, not a
universal performance guarantee, hardware certification, or a proof that no
regression exists outside the measured probes. A budget is a regression alarm
for the recorded tree and host cell, and TCG and KVM baselines are kept
separate because their timing characteristics differ. The probes are bounded
to a small fixed sample count and measure the recorded boot, VFS, loopback,
futex, and virtio-blk paths; they do not claim scheduler fairness, network
throughput, filesystem throughput, or multi-host benchmarking.

Hosted CI runners may not expose `/dev/kvm`, so the workflow records that
limitation and skips KVM cells there. KVM, the full fuzz campaign, and the
performance budget gate run on a self-hosted or nightly runner only when KVM is
available; a skipped hosted KVM cell is not evidence of KVM coverage. The
synthetic over-budget failure demonstrates the budget tool's failure path, not
a real regression in the kernel. CI logs and uploaded artifacts are evidence
only for the recorded run, commit, runner, and configuration.

M54 keeps the ABI at 85 and adds no syscall, Limine module, module path, or
kernel-linked user bytes. `/bin/perfprobe` is an initramfs-only helper, and
`/perfprobe.out` is a transient probe file removed during the test. The CI
workflow, local parity script, and performance budget tool are host-side
automation; they do not change the kernel's runtime security or isolation
boundary.

## What M53 does not do

M53 adds a deterministic, coverage-guided campaign and a host watchdog, not a
proof of security. It does not claim exhaustive or minimal input coverage,
optimal mutation scheduling, hardware or firmware fuzzing, signed-module
mutation, remote network service fuzzing, filesystem journal replay, or that a
clean campaign proves the absence of bugs. The corpus and mutation count are
bounded, the coverage edge bitmap is a hashed estimate from M52, and serial
`KEEP` records are the only corpus transport. The in-kernel watchdog is a
deadline checked between inputs, while a driver that stops responding is
bounded by the host runner's wall-clock timeout and a fresh boot. Triage
minimization is demonstrated on a recorded synthetic `CRSH` input, not on
every possible fault. The recorded dedicated fuzz cell is BIOS/KVM; no
BIOS/TCG or UEFI fuzz cell is claimed. The 4 KiB view is read-only
instrumentation and is not part of the stable ABI; no syscall, Limine module,
persistent guest corpus, or network fuzzing service is added.

## What M52 does not do

M52 adds bounded trace-pc collection and a regression report, not a proof of
test adequacy. It does not claim exhaustive path coverage, MC/DC, branch
coverage of indirect jumps or call/return edges, user-space coverage, timing-
neutral instrumentation, or that every instrumented block fits in the bounded
per-CPU tables. Coverage reflects only the self-test paths that executed in
the recorded build, and evictions are reported rather than hidden. The
baseline gate compares that recorded run with a later run; it is not a
universal percentage target. The coverage build adds no syscall, no Limine
module, and no persistent on-disk profile.

## What M51 does not do

M51 adds deterministic affinity and per-bridge `_PRT` parsing, not an IRQ
manager. It does not implement automatic balancing, IRQ isolation or nohz,
GSI sharing/refcounting, per-bridge hotplug `_PRT` reparse, per-vector
independent MSI-X affinity beyond the device-level update, or IOMMU
interrupt-remapping changes. The lowest selected CPU is a fixed policy, not a
general affinity scheduler, and a mask containing any offline CPU is rejected
rather than narrowed. The live q35 cells exercise root `_PRT` only; the
bridge-table path is fixture evidence. The route dump is bounded to 256
entries, and the tests do not claim shared-GSI ownership or exclusive
allocation.

## What M46 does not do

M46 provides a scripted production key hierarchy, a compiled anchor check, and
operator enrollment/rotation payloads. It is not an HSM integration, an
automated key ceremony, or a kernel firmware-key management interface: the
root and intermediate keys are ordinary files on the build host, and the
scripts assume the operator protects and transports them out of band. The
kernel reads but never writes `PK`, `KEK`, `db`, or `dbx`, does not perform
UEFI revocation, and cannot detect a compromised build host, a malicious
release signer, or a firmware that lies about its variable store. Anchor
matching covers only the compiled release certificate fingerprint; it does not
appraise the full chain, the signed chain manifest, or the module signatures.
Module authenticity remains a separate KMODSIG1 requirement. The recorded
production cells use a throwaway hierarchy under `build/`, OVMF, and QEMU, not
a physical HSM, vendor firmware, or a real product signing service.

M45 distributes revocation bundles from a file and persists the applied serial
and tombstones in the key store. It is not an online CRL/OCSP service, a TLS
distribution channel, a transparency log, or a wall-clock-expiring policy; the
kernel has no wall clock, so a stale bundle is rejected by serial rather than
time. Revocation is permanent for the persisted keyring, but there is no
recovery from a compromised revocation signing key, no revocation of UEFI
firmware keys, no production key ceremony, and no protection against an
attacker who can replace the kernel image or the compiled-in revocation public
key. The `revocation=seed` boot path copies the initramfs bundle only when
`/mnt/revocations.bundle` is absent; it is a test/evidence aid, not a
general-purpose distribution agent. The recorded cells use swtpm and per-build
test keys, not a physical TPM or production signing hardware, and the
signature path does not claim resistance to a fault or side-channel attack on
the signing host.

M44 produces a TPM-signed quote over the selected PCRs and the caller's nonce
and returns both event logs, but it is not a remote attestation service or a
proof that the running kernel is free of compromise. The AK is created under
the endorsement hierarchy each boot and has no vendor certificate chain, so a
verifier learns its fingerprint from the quote itself. There is no TPM
ownership or provisioning workflow, NV storage, DAA/ECDAA, privacy-preserving
quoting, appraisal policy engine, freshness beyond the caller nonce, userspace
attestation, or resistance to a compromised kernel. The quote covers the
selected PCRs, not the whole running configuration. The recorded cells use
swtpm, not a physical TPM 2.0 device. The synthetic test backend serves only
`CONFIG_SELFTEST` in-kernel tests and is not reachable through syscall 74.

M43 protects the M36 key store at rest with AES-256-GCM and binds the data key
to a TPM PCR policy. It is not hardware key custody and does not protect a
running kernel or a live keyring from a compromised kernel. There is no TPM
ownership or provisioning workflow, no NV index, no per-key sealing, no
sealing of runtime memory, no anti-rollback NV counter (the envelope generation
is authenticated but not monotonic against an older valid envelope), no remote
attestation, and no claim that the recorded PCRs uniquely identify a trusted
kernel. The M36 plaintext store remains available under `keyseal=off` and as
the reported `auto` fallback; a fallback is never counted as sealed. The
release cells use swtpm, not physical TPM hardware, and the tamper cell flips
one tag byte.

M42's status/control surface remains narrower than a general mitigation
switch. `spec_info` reports conservative kernel state derived from CPUID, MSRs, and the
boot policy; it is not a hardware attestation or a microcode-verification
result. `spec_control` is not a general mitigation switch: it changes only the
calling process's SSBD selection, cannot weaken another process or kernel
execution, and its OFF state is root-only and denied under confidentiality
lockdown. The scheduler writes the architectural SSBD bit only where the CPU
enumerates SSBD and reports an SSB vulnerability; TCG cells record skips and
the KVM cells confirm the MSR path without measuring an attack. M42 does not
load microcode, verify a microcode blob, exercise a successful live
`BHI_DIS_S` write, execute hardware CET, or prove resistance to any
transient-execution attack.

Key management is rooted in the committed test anchors, not a hardware root of
trust. Per-build leaf, short-window, and grandchild private keys exist only
under the build directory and are never committed; there is no key-usage
restriction beyond module signing, no threshold signature, no revocation
distribution beyond the per-boot KFS store, no online key escrow, no remote
attestation, and no sealing of the store to a TPM. The store is a single
fixed-size image: there is no log-structured growth, replication, external
audit sink, or repair pass for an interrupted save, and the VFS rename
primitive forces a brief unlink-before-rename window when replacing an
existing image. Certificate validity uses monotonic boot seconds, so elapsed
wall-clock time and cross-boot freshness depend on the platform clock policy;
the test harness overrides the clock to exercise exact boundaries. Keys are
still per-boot unless a caller explicitly saves and loads the store.

Instrumentation proves function entry, not branch or line execution. The
generated table is capped at 8192 functions (3195 self-test, 2510 release), the
module bitmap is a 2048-bit hash that can over-count on collisions, and the
direct-mapped cache only accelerates repeated entries. The audit is a host-side
static check of compiled prologues, not a runtime proof; QEMU TCG and the
i5-7200U host do not execute hardware CET, so ENDBR64 enforcement is not
observed. There is no performance budget, no hardware-assisted tracing, no
coverage-guided fuzzing, and assembly entry/exit paths are outside the C
function table.

Legacy INTx routing is limited to the root `_PRT`/`PRTA` table. Per-bridge
`_PRT` tables are not parsed, GSI sharing is unsupported, and INTx has only
been exercised on one e1000 behind one bridge. The legacy PIC remains fully
masked, and there is no interrupt affinity control, bottom-half, or
deferred-work mechanism. x2APIC is unsupported, exactly one I/O APIC is
accepted, and the static CPU limit is eight (four tested). ACPI tables, the
LAPIC, the I/O APIC, and the HPET must be below 4 GiB.

PCI resource assignment is static at boot. It preserves valid firmware BARs and
bridge windows, fills only unassigned root-bus BARs, and rebuilds a bridge
subtree from fixed root pools when its windows do not cover its children; it
does not rebalance resources after hotplug or resize windows after drivers
bind. Hotplug is native PCIe root-port hotplug only: there is no ACPI hotplug
notification path, no Thunderbolt/power-budget policy, and no surprise-removal
callback into bound drivers. The PCIe extended-capability walk is used for AER
only; MPS/MRR programming, DPC, ECRC, and per-device AER policy are absent.
AER recovery clears status and performs a secondary-bus reset plus rescan; it
does not invoke driver-specific recovery callbacks, APEI/firmware-first
handling, or retry individual transactions. BAR mappings are monotonic in a
fixed 128 MiB window and are never unmapped, so repeated unbind/rebind
eventually exhausts it. A virtio device exposing neither MSI nor MSI-X still
cannot be probed; the bridge e1000 also serves as the M11 network interface
after `net_init()` registers the e1000 driver.

VT-d support covers the first segment-0 DRHD only and identity-maps 0–4 GiB
with 2 MiB pages. There are eight restricted 4 KiB domains, one 4 KiB context
table per bus, a 256-entry queued-invalidation ring, and a 256-entry interrupt
remapping table. IRTEs use xAPIC destination mode and the kernel does not
validate source IDs, support extended interrupt mode, posted interrupts,
PASID, ATS, PRI, nested paging, or device passthrough. IOMMU faults are polled
rather than delivered through a fault interrupt. There is no streaming DMA or
scatter-gather API; coherent allocations remain physically contiguous and are
mapped explicitly into restricted domains.

The DMA allocator has 32 static regions, requires physically contiguous frames,
caps each allocation at 1 MiB, and validates the exact requested size on free.
It has no streaming DMA API, scatter-gather list, bounce buffer, or
cache-coherency management beyond uncached MMIO mappings.

virtio-blk issues one synchronous request at a time. virtio-net supplies the
M11 `eth0` frame path through the M8 transport but has no checksum offload or
multi-queue. virtio-input is polled by the test rather than delivered through
an input subsystem. There is no virtio-gpu, virtio-scsi, virtio-console, or
device passthrough. The display driver binds the existing Limine framebuffer
and does not program a GPU, modeset, EDID, or acceleration.

The network stack is poll-driven: `net_poll()` drains the receive rings, and
the e1000 installs no interrupt handler. Packet buffers are a fixed pool of 64
2 KiB buffers. IPv4 rejects every fragment and has no fragmentation or
reassembly. IPv6 walks extension headers but rejects fragment headers, has no
reassembly, and has no neighbor discovery; IPv6 is exercised on loopback only
and off-link IPv6 is not claimed. TCP is in-order with a fixed 8,192-byte
receive window and 1,400-byte MSS, and has no RTT estimation, out-of-order
reassembly, SACK, congestion control, urgent data, or TIME_WAIT expiry timer;
it retransmits only the last segment from a poll. The socket layer has 24
static sockets, four queued datagrams per UDP socket, an 8 KiB TCP receive
ring, bounded polling, and no `select`/`poll`/`epoll`, socket options, raw
sockets, or credential passing. DHCP is a client only (no renew, release,
server, or lease persistence). DNS resolves A/AAAA over UDP with a single
outstanding query and no TCP fallback, cache, search list, or DNSSEC. Routing
has 24 static entries and longest-prefix lookup but no dynamic protocol or
policy routing. The e1000 driver matches only `8086:100E`, uses 16-entry rings,
and has no checksum offload, TSO, RSS, or multi-queue. There is no
IPv4/IPv6 fragmentation, IPsec, multicast routing, firewall, NAT, or bridging,
and no NIC driver other than virtio-net and the Intel 82540EM e1000.

Loadable modules are fully linked ET_REL objects only; the kernel does not
compile, link, compress, or split modules or consume debug information. The ten
relocation types above are the complete set, the export table is fixed at five
`kmod_*` functions plus `__stack_chk_guard` and `__stack_chk_fail` and cannot be
extended by modules, and there is no dependency graph, symbol namespace, or
automatic dependency loading. The region has eight
4 MiB slots, one guard page per slot, and at most 1,022 mapped pages; loaded
modules cannot be resized or relocated. Permissions are page-granular, so
sections sharing a page get one strictest mapping. Fault recovery covers only
non-fatal ring-0 exceptions on the CPU that armed a guarded init, exit, or call;
modules still run with full kernel privileges and can corrupt state, disable
interrupts, or hang a CPU. References are explicit, with no automatic reference
from descriptors, devices, or callbacks, and there is no unload-while-busy
queue or per-module load-address randomization. M25 verifies a 320-byte trailer at load
time with one fixed RSA-2048 test key; key provisioning, rotation, revocation,
expiry, multiple trusted keys or key ids, revocation lists, measured boot,
signed kernel/initramfs/userland, detached or ELF-section signatures,
alternate algorithms, and rollback protection are not implemented, and the
signature covers only the five ET_REL modules loaded through this loader. Stage
8 is complete for
the recorded scope: M15 adds tracing as an observability facility, not a
security, audit, or accounting mechanism.

EEVDF is per-thread and pinned: each thread's entity belongs to the run queue of
the CPU where it was created, and there is no load balancing, migration, CPU
affinity mask, real-time or deadline scheduling class, bandwidth control, or
cgroup accounting. Slices are weighted virtual-time requests, not hard timers,
and the 100 Hz clock bounds slice and preemption resolution to 10 ms.
`min_vruntime` is monotonic with a 64-bit wrap guard rather than Linux's
periodic rebasing. There is no sleep/wakeup queue or blocking wait with a
timeout, so kernel tests and `waitpid` still spin with interrupts enabled.
Priority changes take effect at the next enqueue or tick and do not rebalance
past virtual time. Scheduler statistics are global counters plus per-thread
snapshots; there is no latency histogram, and the tracing rings are fixed-size
and lossy rather than a scheduler accounting source.

Namespaces are static-pool objects: 64 registry entries, 16 proxies, and 12
non-initial objects per type. There is no `setns` and no namespace file
descriptor, so a process can only inherit a namespace at fork or create a new
one with `unshare`; there is no namespace hierarchy beyond the parent link, no
namespace-wide process list, and no per-namespace init/reaper behavior. PID
namespaces allow four levels including the initial namespace and do not signal
or reparent members when the last process leaves. User namespaces implement a
single-id mapping in the shape of a `uid_map`, not arbitrary ranges, and have
no `/proc` interface, map-write path, or capability model. Mount namespaces
share refcounted superblocks but have no propagation groups or mount events; a
container's composed mount namespace receives its own tmpfs root, and the
global mount pool remains 32 records. Network
namespaces tag the global device/route/packet/socket pools rather than
allocating independent stacks; each non-initial namespace gets only a loopback,
physical NICs stay in the initial namespace, there is no veth/bridge/device
move, and network counters plus DHCP/DNS pending state are global. IPC
namespaces implement a SysV message-queue subset: 16 queues, 8 messages each,
256-byte messages, a 1,024-byte queue limit, no blocking send/receive, no
`MSG_COPY` or `IPC_SET`, no permission enforcement beyond storing the mode, no
sysctl interface, and no semaphores or shared memory. A full queue returns
`-EAGAIN` even without `IPC_NOWAIT`. M16 adds a kernel container core and M17 a
per-process chroot/rootfs view, but there is no cgroup hierarchy, OCI/runtime
protocol, image builder, overlay filesystem, bind mount, namespace-global
chroot, or `pivot_root` syscall. There is no general namespace filesystem.

M16 containers use a fixed eight-object pool and cap each container at 16
attached PIDs. Creation always composes all six fresh namespaces; the API cannot
request a subset or clone a specific host namespace. The private root is tmpfs;
M17 roots each process individually with a chroot anchor, but there is no
overlay, bind mounting, image layering, or `pivot_root`. CPU time is charged
only on the 100 Hz tick to the task running
when it fires, and a quota breach terminates rather than throttles. Memory
accounting covers resident 4 KiB user pages installed by faults and COW
clones, not kernel allocations, page tables, unmapped file-cache pages, or DMA. I/O
accounting covers regular-file read/write syscall bytes only. The capability
bitmap uses Linux numbering but has no bounding, inheritable, ambient, or
effective/permitted sets, no file capabilities, and no user-namespace capability
translation. Seccomp is a two-word allow mask with no argument filtering,
instruction interpreter, per-thread divergence, or return-value rewriting;
numbers at or above 64 are outside the mask and fail closed when a filter is
active, while numbers above `UAPI_SYSCALL_MAX` (85) return `-ENOSYS`. The
chroot anchor is per process, not shared through
the mount namespace, and open descriptors are not re-rooted. Container rootfs
seeding accepts only directories and regular files, does not merge a partially
failed tree, and is not a layered image format. Isolation is tested with
negative in-kernel and ring-3 cases, not a formal escape-proof or side-channel
analysis. Container objects, limits, and masks are not persisted across reboot.

Atomic `execve` (M47), signals 1–31 (M48), bounded thread groups (M49),
reference bind mounts with bounded overlays (M50), and bounded interrupt
affinity with per-bridge `_PRT` (M51) exist, but there are no
process groups or sessions, and only simple uid/gid
credentials with namespace mapping, not a full POSIX credential or capability
model. A group holds at most eight threads created through the raw `clone`
subset; there is no pthreads library, full TLS ABI, `vfork`, `posix_spawn`,
thread-directed signal syscall, or `fork`/`execve` from a multi-threaded group
(both return `-EAGAIN`). The process table is a static 16-entry pool, and each
process has a 16-entry descriptor table. PIDs are assigned when a process
starts, not when it is loaded.

The VFS accepts absolute paths only: there is no cwd, `chdir`, hard link,
symlink creation or following, device node, FIFO, socket, file locking, quota,
ACL, xattr, or sparse-file representation. Rename refuses an existing target and
cannot cross superblocks. `umount` ignores its `force` argument and refuses the
root, non-mounts, or any open file from that superblock. It does not scan for
nested mounts, so nested mounts must be unmounted before their parent. Regular
file caches are capped at 128 pages (512 KiB), and the VM pool holds only 16
concurrent `vm_file` objects, so at most 16 large files can be mapped or cached
at once even though 64 descriptors may be open. There is no background writeback
thread or delayed allocation; dirty data is persisted by `fsync`, truncate,
unmount, or filesystem write-through. tmpfs is memory-only with eight instances
(the root plus additional mounts) and 256 nodes each. KFS has a static
two-mount pool, 4,096 blocks, 256 inodes, and no double-indirect use. The
initramfs parser accepts only uncompressed newc/CRC cpio. ATA remains polling
PIO; virtio-blk uses coherent DMA but has no request queue, elevator, partition
table, hotplug, or TRIM.

`mmap` supports only the fixed user window, page-aligned offsets, and a 128-page
cache per file. There is no `mremap`, `madvise`, `msync`, `mlock`, userfaultfd,
huge user page, 5-level paging, page migration, OOM killer,
swap encryption, swap hotplug, multiple swap devices, or swap readahead.

The VM pools are static: 64 VMAs per process, 16 processes, 16 cached files,
128 cache pages per file, and 8,192 managed page descriptors (32 MiB of
reclaimable memory). Reclaim is a single-clock policy driven by a low watermark;
it is not an LRU with per-zone balancing. The ATA swap path is polling PIO on the
primary master only, and the harness swap image is 16 MiB. The RAM fallback is
256 pages.

Ring 3 runs on any online CPU in the recorded four-CPU matrix. The scheduler
switches CR3 per thread, and M49 places each user thread on an online CPU at
creation, but there is no load balancing, migration, CPU affinity mask,
real-time scheduling class, sleep/wakeup queue, or blocking wait other than the
`waitpid` spin. The heap, PMM, slab, and DMA allocators remain
non-concurrency-safe; the VM and VFS layers have their own IRQ-safe spinlocks.

The allocator still covers only physical memory below 4 GiB; the HHDM maps
`0..4 GiB` plus framebuffer chunks rather than all physical memory. M27 KPTI
keeps the full kernel mappings out of user roots; each user root contains only
its lower-half user mappings plus the supervisor-only entry text, IDT, per-CPU
metadata/IST stacks, and scheduler stacks. Tracing is an observability
facility, not a security or accounting mechanism: rings are fixed 64-record
per-CPU arrays, sequence numbers are global but snapshots are not an atomic
cut across CPUs, there is no persistence across reboot, no dynamic filtering or
per-event mask, no task/cgroup scoping, and no trace file descriptor. One global
spinlock serializes all operations, so an enabled high-frequency tracepoint can
contend across CPUs; the recorded overhead is a same-CPU, interrupts-disabled
measurement rather than a four-CPU contention benchmark.

Virtualization is Intel VMX only; there is no AMD-V/NPT backend. There is one
vCPU and one VMCS at a time, one guest at a time, no vCPU scheduling or
migration, no nested VMX/VMCS shadowing, no posted interrupts or APIC
virtualization, no VMX-preemption timer, no MSR or I/O bitmaps, no EPT
accessed/dirty tracking, and no EPT large pages. The EPT maps eight 4 KiB guest
pages and guest paging is identity-mapped. There is no device model, guest
firmware/OS boot, passthrough, or general guest-image loader; the three fixed
guests are copied into guest physical page 0. VMX execution is claimed only
under QEMU KVM with `-cpu host`. QEMU TCG does not expose VMX, so the TCG matrix
asserts the clean unsupported path (`-ENODEV`, CR4 unchanged, VMX disabled).
Those boundaries are
listed in [`KERNEL_STATUS.md`](KERNEL_STATUS.md) and
[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

Stage 11 is complete for the recorded scope with M38; Stage 12 is complete for
the recorded scope with M42. Stage 13 is **COMPLETE** for the recorded scope:
M43, M44, M45, M46, M47, M48, M49, M50, M51, M52, M53, and M54 are complete
and evidenced; see
[`docs/STAGE13_PLAN.md`](docs/STAGE13_PLAN.md).
Live patching supports four sites, a five-byte NOP-sled
entry only, and a `rel32` replacement; there is no patch module, general
instruction relocation, per-task/thread consistency protocol, `stop_machine`
semantics, unwinder/ORC metadata update, patch dependency/versioning, or
automatic rollback on a later fault. Only online CPUs are quiesced, so offline
CPUs are not patched. The audit log is a fixed 32-record overwrite ring with
fixed event types, user-visible info/read/sync/stream syscalls, and a persistent
file that rotates at 16 KiB with three retained generations; rotation size and
count are compile-time constants, and there is no time-based rotation,
compression, archival sink, external log shipping, integrity chaining or
signatures, secure deletion, or repair pass for a partially rotated chain. The
reader is a synchronous index walk, not a pollable file descriptor: there is no
seek cursor, poll/wakeup, subscription, filtering, rate limiting, per-container
view, or cancellation, and a concurrent sync returns `-EBUSY`. Records
overwritten in the 32-entry ring before any sync remain unrecoverable, and a
reader that falls behind by 32 records observes gaps as 0 results. Each of the
four retained files is bounded by the 524,288-byte VFS per-file limit (about
10,921 entries), not the 65,536-record format bound, and a full file returns
`-EIO`; the boot id is discovered as the maximum retained header id plus one,
while the record count and append position come from the last successful sync,
and a corrupt active header is reinitialized rather than repaired. Lockdown has
a public getter, an
initial-namespace/`CAP_SYS_ADMIN` setter, and a boot command-line parameter
applied once, but no sysctl or file interface, no runtime re-parse, no signed
policy, and no per-container policy; it is enforced only at module load and
live-patch apply. The seccomp filter remains two 32-bit words; M20–M32 fail
closed above 63 but add no argument filtering or wider mask. The kernel guard
scope is now TLS per-CPU and per-thread with M30 ring-3 rotation, but userland
has one per-process guard inherited by fork and no rotation: only a fresh load
reseeds it, and there is no user TLS
ABI or per-thread userland canary. `-fstack-protector-strong` remains a
heuristic; assembly entry/exit paths are not instrumented, and the probes
verify the TLS forms and selected module functions rather than the whole
image. There is no stack-clash protection, SafeStack split,
return-address authentication, RDRAND-failure fault injection, or module
call-site symbolization (the panic detail names the module, but module symbols
are not installed in the kernel table), and a canary failure is always fatal.
M30 rotation covers only the recorded ring-3 boundary points, initial entry,
fork resume, and thread release; interrupted kernel frames are never rotated,
there is no periodic or timer-driven rotation, and the fixed legacy global
guard is retained for old modules.
M29 supplies user shadow stacks where the CPU supports them, but this host
cannot execute that hardware path; there is no kernel shadow stack, and
hardware #CP, hardware shadow-stack pushes, and IBT violations are not
recorded. Hardening in M19 is a self-test over
the existing W^X/NX, CR0.WP, SMEP, SMAP, and guard-page mechanisms, M26
adds kernel-image KASLR, M27 adds KPTI, M28 adds PCID/INVPCID tagging, M29
adds supervisor CET-IBT and per-process user CET shadow stacks, M30 adds
ring-3 TLS guard rotation, M31 adds volatile per-boot module-key
provisioning, rotation, and revocation, and M32 adds retpoline indirect
branches plus CPUID/MSR-gated IBRS/IBPB/STIBP/SSBD, TSX disable, VERW buffer
clearing, and L1TF VM-entry flushes, M33 adds typed forward-edge CFI beyond
ENDBR for syscall, module, and live-patch targets, M34 adds UEFI Secure
Boot discovery with a fail-closed require policy and a test-signed chain,
M35 adds TPM 2.0 CRB measured boot with TCG2 event-log replay and a
software fallback, M36 adds certificate-chain verification, terminal
validity windows, and a persistent key store with tombstones, M37 adds
exhaustive function-entry instrumentation with a host audit gate, and M38 adds
the consolidated side-channel regression suite, but not hardware-verified CET
execution, coverage of every indirect branch,
per-thread userland canaries or a user TLS ABI, stack-clash protection,
a remote attestation service, vendor AK certificate chain, or TPM
provisioning, production Secure Boot key management or
firmware update, a hardware key root, revocation distribution,
an attack-resistance proof, a live
enhanced-IBRS/no-RSBA RSB-skip path, a successful live `BHI_DIS_S` write or
readback, microcode loading, AMD-specific alternatives, SMT topology
validation, per-thread STIBP, heterogeneous per-CPU detection, speculation
performance measurement, a user-visible speculation-control ABI, persistent
speculation policy, microcode loading or blob verification, an exhaustive
Intel model table, or a vulnerability-specific patch guarantee. None of those
deferred items is claimed complete. M39 checks a reported revision against
recorded floors; it does not prove that any revision fixes a specific issue,
and an at-floor result is not an attack-resistance claim. M40 verifies the RSB
sequence shape and accounting and reports BHI policy honestly on each host; it
does not measure predictor state or prove that Spectre-BHB or RSB-overflow is
blocked. M41 provides a reproducible userspace regression harness, not an
attack or mitigation proof: the control proves only that the timing harness can
see a known cached line on that cell; the KVM v1 leak proves that this gadget
and training pattern produce an observable side effect, not that kernel data is
reachable; a masked zero does not prove that no other Spectre-v1 shape exists;
and the best-effort v2 `no-signal` result is not a mitigation claim. M42
exposes speculation status and a narrow per-process SSBD policy; it is not a
hardware attestation, a general mitigation switch, or proof that any
transient-execution attack is blocked. TCG has no
speculation model, so its v1/v2 cells are contract tests. The probe never
scans kernel address space, never receives a kernel address or secret, and does
not test kernel usercopy/swapgs barriers. M38
does not run a Spectre, Meltdown, MDS, TAA, or L1TF exploit. The
cache-timing test is calibration only: TCG reports indistinguishable medians
and KVM distinguishable medians, but neither demonstrates a usable
user-visible covert channel or its absence. The privileged-read probe checks
one canonical kernel address and one fault path, not every alias or timing
channel, and `nospec_mask()` protects array indices rather than acting as a
general speculation barrier.

M26 randomizes the kernel image only. It does not claim an entropy bound,
minimum slide bits, or a distribution test; Limine chooses the base and the
kernel publishes and validates it. It does not randomize physical addresses,
the HHDM offset as a separately proven property, userland load addresses, the
stack/heap/mmap regions, or individual modules. User ELFs stay `ET_EXEC` at
`0x400000`, and the module arena is one boot-time region whose slot index still
determines each module address. The kernel does not run its own relocation
engine: Limine consumes `PT_DYNAMIC` and `R_X86_64_RELATIVE`, and the static
gate checks that contract. `.got` inputs are folded into `.data`, so there is
no standalone `.got` output section or GOT-specific relocation claim. Future
inline assembly or static data must use RIP-relative or relocated references;
absolute link-time addresses would break under a slide.

M27 isolates the kernel half from ring 3 but keeps one global kernel root for
all CPUs and processes. Each process root still maps the supervisor entry text,
IDT, per-CPU metadata page, IST stacks, and scheduler stacks because those
pages must be addressable before entry assembly can switch CR3; those mappings
are supervisor-only, and ordinary kernel text, rodata, data/BSS, HHDM, and heap
are absent. M28 tags those roots with PCIDs only when both PCID and INVPCID
are present; there is no targeted remote PCID shootdown, no ASID support on
other architectures, no per-process kernel-half randomization or trampoline
alias, no measured TLB-flush cost, and no claim that the entry-page set is the
minimum possible. User copies do not switch CR3: the checked copy helpers
resolve user PTEs in the process root and access the leaf frames through the
HHDM, so syscalls stay on the kernel root. M29 adds user shadow stacks on top
of those roots, but the shadow-stack PTE signature and SSP transitions are
exercised synthetically and through the software vector-21 probe on this host;
the hardware path is not recorded. M32's optional MSR paths are only proven
on hosts that enumerate them: QEMU TCG exposes none, so the TCG cells exercise
retpoline plus the fallback and accounting paths, while KVM executes the
control writes, IBPB, VERW, and L1D flush. Neither cell proves a specific
transient-execution attack is blocked. The M27/M28/M29/M30/M31/M32 evidence
exercises
ring-3 entry, syscall, interrupt, fork, wait, and exit transitions but does not
measure performance or prove resistance to every microarchitectural side
channel.

This is not Linux: it does not implement the Linux ABI, Linux syscall numbers,
or the Linux syscall interface, and no Linux source is copied. User pointers
must go through the checked copy helpers with SMAP handling; raw dereferences
are not acceptable. The current ABI is this kernel's own contract in
`uapi/syscall.h`.

## Stage 13 plan

Stage 13 is **COMPLETE** for the recorded scope. M43, M44, M45, M46, M47, M48,
M49, M50, M51, M52, M53, and M54 are implemented and evidenced. The
authoritative scope, tests, gates, evidence, and non-claims are in
[`docs/STAGE13_PLAN.md`](docs/STAGE13_PLAN.md).

| Workstream | Milestones | Scope |
| --- | --- | --- |
| A — Key management and attestation | M43–M46 | TPM-sealed key store (**M43 complete**), remote attestation (**M44 complete**), revocation distribution (**M45 complete**), production Secure Boot keys (**M46 complete**) |
| B — General-purpose kernel | M47–M51 | `exec` (**M47 complete**), signals (**M48 complete**), threads and SMP user execution (**M49 complete**), bind mounts and bounded overlays (**M50 complete**), interrupt affinity and per-bridge `_PRT` (**M51 complete**) |
| C — Assurance and automation | M52–M54 | Branch/line coverage (**M52 complete**), coverage-guided fuzzing (**M53 complete**), performance budgets and CI (**M54 complete**) |

The plan extends the ABI from 73 to a planned maximum of 85 across M44, M45,
M47, M48, and M49, and keeps the historical M24–M42 bounds frozen at 71 and 73;
M43 keeps the ABI at 73, M44 raises it to 75, M45 raises it to 76, M46 adds
no call, M47 raises it to 77 with `execve`, M48 raises it to 82 with
`sigaction`, `sigprocmask`, `sigpending`, `kill`, and `sigreturn`, and M49
raises it to 85 with `clone`, `futex`, and `set_tid_address`. Every
Stage 13 claim requires
named tests and frozen `m43-*` through `m54-*` evidence; a planned row is not a
capability claim.

## Verification

The recorded M32 matrix is 271/271 in all four configurations, each with
`-smp 4`:

| Firmware | Acceleration | Result |
| --- | --- | --- |
| BIOS | QEMU TCG | PASS, 271/271 |
| UEFI64 | QEMU TCG | PASS, 271/271 |
| BIOS | QEMU KVM | PASS, 271/271 |
| UEFI64 | QEMU KVM | PASS, 271/271 |

Every positive log reports `M32 build m32-dev (2026-11-13T15:30:44Z)`,
`module: copied=16 capacity=16 arena=488768/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0x...`,
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`module-key: keyring capacity=8 ...`,
`sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns
nice0_weight=1024`, `ns: ready=1 created=6 destroyed=0 unshares=0 proxies=0/0`,
`ns: initial user=1 uts=2 pid=3 mnt=4 net=5 ipc=6 hostname=kernel`,
`ipc: ready=1 queues=0 creates=0 sends=0 receives=0 removes=0`,
`container: ready objects=8 created=0 destroyed=0 enters=0 denials=0/0/0
rootfs=0/0`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`,
`livepatch: sites=0 applied=0 capacity=4 text=0x...`,
`syscall: ABI=1..71 count=71`, `block: devices=4`,
`swap: device=ata slots=4095`, `smp: detected=4 online=4`,
`pci: devices=15 used=15 ecam=1 drivers=4 buses=3 bridges=2`,
`iommu: DMA translation=1 identity_domain=1 ir=1 irtes=0 faults=0`,
`m10: hotplug port 00:07.0 secondary=2 slot_cap=0x7b control=0x3f9 status=0x50`,
`m10: aer device 00:07.0 ...`, `m10: aer device 00:08.0 ...`,
`driver: registered=4 bound=4`, `display: devices=1`, `e1000: eth1 ...`,
`e1000: eth2 ...`, `net: stack ready interfaces=4 routes=2 default=eth0`, the
ring-3 init output, `user: pid=1 ... exited status=0`, the `m6test`, `m7test`,
`m11test`, and `m13test` ring-3 lines, `user: pid=5 ... exited status=0`,
`user: pid=6 ... exited status=0`,
`m7: ring-3 program pid=5 opens=6 mounts=1 getdents=1`,
`m13: ring-3 namespace/IPC program pid=8 unshares=6`, the
virtio/display/bridge/resource/INTx/IRQ-stress/DMA-stress results, the
DMAR/restricted-DMA/fault/remapped-IR/hotplug/AER results, the
pbuf/checksum/stack/loopback/IPv6/fuzz/DHCP/routing/live/DNS/host-forwarded/
stress/syscall/ring-3 results, the eight EEVDF results including
`m14: fair pair ...` (worst count ratio 1.12),
`m14: weighted nice=-5/3121 ...` (minimum ratio 7.96),
`m14: latency slices expirations short=35..36 long=7 ...`, and
`m14: ring-3 scheduler program pid=10`, the ten M15 results including
`m15: tracing initialized capacity=64 cpus=4 boot_ready=1`,
`m15: overwrite ring retained=64 overwritten=16 first=16 last=79`,
`m15: scheduler tracepoints ...`, `m15: IRQ tracepoints external_vector=0xef`,
`m15: trace overhead events=20000 ... ns_per_event=...`,
`m15: ring-3 tracing program pid=12 ...`, the final
`trace: events=...`/`trace: categories ...` report, the eight M16 results
including `m16: container core ready caps=0x63ef30eb default=0x1a430eb`,
`m16: lifecycle create/info/destroy objects created=2 destroyed=2`,
`m16: private root hides host paths and clamps parent traversal`,
`m16: cpu/memory/io/pid quotas enforced with per-limit hit counters`,
`m16: capability bitmap stored per container and subset-checked at create`,
`m16: monotonic seccomp mask denies getuid/capget and rejects widening`,
`m16: syscall ABI extended to 63 calls`,
`m16: ring-3 container workload pid=14 exit=137 creates=10 destroys=10
enters=1 seccomp=3`, the six M17 results including
`m17: syscall ABI extended to 65 calls`,
`m17: private rootfs verified`, `m17: rooted path operations verified`,
`m17: chroot inheritance verified`,
`m17: ring-3 filesystem-view workload pid=18 exit=0 chroots=9 rootfs=3
denials=6`, the seven M18 results, the nine M19 results, the five M20
results including the `m20: ring-3 audit/lockdown checks passed` marker and
`m20: ring-3 audit/lockdown workload pid=21 exit=0 infos=8 reads=46
denials=1`, the four M21 results including
`m21: boot lockdown policy parser verified level=confidentiality
boot=confidentiality transitions=2 denials=5`,
`m21: persistent audit log boot=1 records=34 syncs=4 errors=1 dropped=54
last=88`, `m21: syscall audit_sync validated call=70 records=32 sequence=89`,
and `m21: ring-3 audit-sync privilege probe pid=23 exit=0 syncs=3 denials=6`,
the four M22 results including
`m22: audit log rotation verified rotations=4 retired=320 boot=2 files=4
syncs=40`, `m22: audit stream verified records=32 boot=2 rotations=1 files=2
syncs=9`, `m22: syscall audit_stream validated call=71 records=32
sequence=1703`, and `m22: ring-3 audit-stream privilege probe pid=25 exit=0
streams=13 denials=12`,
the two M23 results and diagnostics
`m23: stack canary verified guard=armed low-byte=0 source=rdrand probe=ok` and
`m23: stack canary instrumentation verified probe=0xffffffff8006f620
fail=0xffffffff8003d8d0`, the five M24 results and diagnostics
`m24: per-CPU stack guards verified cpus=4 bsp=0 legacy-guard=matches`,
`m24: per-task stack canaries verified distinct=1 bound=1
active=0x51be4ac25f1d3000`,
`m24: module stack guard verified module=m12sample match=1 fs-instrumented=1`,
`m24: syscall table unchanged count=71 abi=71`, and
`m24: ring-3 stack canary probe pid=30 exit=0 guard=seeded forks=2 exits=3`,
the five M25 results and diagnostics
`m25: SHA-256 vectors verified empty=1 abc=1 long=1 million-a=1 streaming=1`,
`m25: RSA-2048 PKCS#1 v1.5 SHA-256 known-answer verified key=1`,
`m25: signature trailer verified modules=5 key=1 trailer=320`,
`m25: signature enforcement verified unsigned=denied tampered=denied
malformed=denied verified=15 rejected=4`, and
`m25: syscall table unchanged count=71 abi=71 signatures=mandatory`,
the six M26 results and diagnostics
`m26: kernel ASLR base verified virtual=0x... physical=0x... size=11407376
entry_off=0x90c40`,
`m26: RELATIVE relocations applied entries=256 first=0x... last=0x...`,
`m26: symbol table rebased symbols=2327 base=0x... kmain=0x...`,
`m26: module arena region=0x... base=0x... kernel=0x... delta=0x... pages=6`,
`m26: HHDM fixed offset=0x... kernel_physical=0x... mirror=1`, and
`m26: syscall table unchanged count=71 abi=71 kaslr=1`,
the six M27 results and diagnostics
`kpti: kernel CR3=0x... entry_text=[0x...,0x...) idt=0x...`,
`m27: KPTI entry layout ... pages=1 ... handlers=256 ...`,
`m27: user root=... supervisor_pages=234 user_pages=0 private_tables=1`,
`m27: user/kernel isolation kernel_text=absent rodata=absent data=absent
hhdm=absent us=supervisor`,
`m27: user transitions entries=... returns=... roots_created=3
roots_destroyed=3`,
`m27: HHDM mappings non-global entries=3 ... user_root_absent=1`,
`m27: syscall table unchanged count=71 abi=71 kpti=1`,
`kpti: roots created=64 destroyed=64 ... user_entries=... user_returns=...`
on KVM or `63/63` on TCG, the boot-time and final `pcid:` lines, the six
M28 results:
`m28: PCID feature gating pcid=yes invpcid=yes supported=yes enabled=yes
cr4_pcide=yes kernel_pcid=0 cpus=4` (all `no` on TCG),
`m28: PCID allocation first=1 second=2 realloc=1 active=0 allocations=3
releases=3 invalidations=3` (fallback `alloc=0 active=0` on TCG),
`m28: PCID CR3 root=0x123456000 pcid=291 user_cr3=0x123456123 supported=yes
tagged=yes`,
`m28: PCID transitions pcid=1 user_cr3=0x57001 entries=89 returns=89
allocations=3 releases=3 invalidations=3` (TCG `pcid=0 user_cr3=0x57000
entries=90 returns=90`),
`m28: PCID invalidation supported=yes single_context=yes stale_flush=yes
active=0 invalidations=4` (TCG `single_context=fallback`),
`m28: syscall table unchanged count=71 abi=71 pcid=1`, the nine M29 results
`m29: CET CPUID ss=no ibt=no`,
`m29: CET controls cr4=0x3000a0 cet=no ibt=no shstk=no kernel_shstk=disabled
wrss=disabled`,
`m29: #CP decode near-ret/far-iret/endbr/rstorssp/setssbsy accounted`,
`m29: loaded process has no shadow stack (SHSTK unavailable)`,
`m29: shadow-stack mapping primitive base=0x7000000000 pages=4 write=0
dirty=1 nx=1`,
`m29: shadow stack fork deep-copied pages=4 parent_cow=0 child_cow=0
contents=equal`,
`m29: software vector 21 terminated status=149 user_cp_delta=1`,
`m29: user shadow-stack workload active=no status=42 fork_ok=yes cp=0`,
`m29: IBT unavailable; indirect target executed unmarked`, and
`m29: syscall table unchanged count=71 abi=71 shadow_stack_top=0x7000004000`,
the five M30 results
`m30: safe rotation probe changed=1 bound=1 restored=1 low-byte=0`,
`m30: ring-3 syscall rotation entries=9 exits=8 initial=1 status=0`,
`m30: ring-3 IRQ rotation entries=24 exits=24 status=0` (BIOS/TCG; 24/24
UEFI/TCG, 10/10 both KVM cells),
`m30: thread canary lifecycle seeds=2 retires=2 distinct=1`, and
`m30: syscall table unchanged count=71 abi=71 rotation_reasons=7`, the final
rotation reports `stack: canary rotations=4769 seeds=92 retires=47 ...`
(BIOS/TCG), 4,771 (UEFI/TCG), 4,737 (BIOS/KVM), and 4,737 (UEFI/KVM), each
with `failures=0`, the six M31 results
`m31: key provisioning trusted=2 revoked=0 duplicates=2 invalid=3`,
`m31: multi-key verification key1=1 key2=2 unknown=denied verified=27`,
`m31: tampered key-2 module denied payload=1 signature=1`,
`m31: key rotation current=1 next=2 trusted=1 revoked=1 old=denied`,
`m31: key revocation trusted=0 revoked=2 reuse=denied`, and
`m31: syscall table unchanged count=71 abi=71 keyring=8`, the final keyring
report `module-key: keyring capacity=8 trusted=0 revoked=2 provisions=2
rotations=1 revocations=1 verifications=28 failures=10`, the six M32 results
`m32: detection ibrs_ibpb=... stibp=... ssbd=... md_clear=... l1d_flush=...
arch_caps=... tsx_ctrl=... mds=... taa=... l1tf=... ssb=...`,
`m32: retpoline thunks=15 call_sites=44 indirect=1`,
`m32: controls ibrs=yes stibp=yes ssbd=yes probes=3 writable=3 hardwired=0
tsx=no` on KVM (`probes=0 writable=0` on TCG),
`m32: ibpb supported=yes requests=155 context=153 status=0` on BIOS/KVM
(192/190 UEFI/KVM; `supported=no requests=0 context=0` on TCG),
`m32: vm-entry l1d_flush=1 expected=1 exit_reason=12` and
`m32: buffers verw=yes user_exits=9 flushed=9 skipped=0 l1tf=vulnerable
l1d=yes` on KVM (`verw=no ... flushed=0 skipped=9 l1tf=vulnerable l1d=no` on
TCG), and
`m32: syscall table unchanged count=71 abi=71 retpoline=1`, the `spec:`
feature/capability/policy/control/counter lines, the boot-time and
final `cet:` reports, the `vmx:`
capability line, the `audit:`/`lockdown:`/`stack:`/`livepatch:` startup lines,
and `[TEST] summary: 271 passed, 0 failed`. On KVM the capability line is
`vmx: supported revision=0x11e57ed0 ept=1 unrestricted=1 hlt=1 efer=1/1
vmcs=4096` plus `vmx: cr0 fixed=0x80000021/0xffffffff cr4
fixed=0x2000/0x372fff`; on TCG it is `vmx: unsupported cpuid=0 locked=0 vmxon=0
ept=0/4=0/wb=0 unrestricted=0 hlt=0 efer=0/0`. Each normal log also loads
`m12sample` eight times with `pages=6 relocations=25 exports=10`, loads eight
`m12copy0`–`m12copy7` slot-limit copies, exercises the guarded `m12fault`
recovery, and records nine module `PASS` lines. The deliberate page-fault,
kernel-canary, and module-canary builds run all 271 tests, then produce a
structured `#PF` or `stack canary corrupted` panic report and resolved trace,
with QEMU exit 35. The release build initializes EEVDF, the namespaces,
IPC, the container pool with `rootfs=0/0`, tracing (disabled), the
virtualization subsystem, the audit ring, the boot lockdown policy (`NONE` by
default), persistent audit storage with rotation and streaming, the TLS stack
protector with guard rotation, the keyring-limited RSA-2048/SHA-256 module
signature path, the speculation policy and per-CPU controls, and live patching
with zero sites, enables the
IOMMU, reports the hotplug port, both
AER devices, and the four-interface/two-route network stack,
formats/mounts KFS on virtio-blk `vda`, persists a counter, verifies and loads
`/boot/m12sample.elf`, syncs the retained audit ring to `/mnt/audit.log`, and
reaches the M32 idle message with the KASLR-relocated PIE kernel, kernel
page-table isolation active, PCID/INVPCID tagging active where supported,
supervisor CET-IBT and user CET shadow stacks active where supported, the
container core,
per-process chroot/rootfs seeding, VMX/EPT virtualization, audit/lockdown
policy, the user-visible audit/lockdown ABI, boot lockdown parameters,
persistent audit storage, log rotation and streaming, TLS per-CPU/per-thread
canaries with per-transition rotation and userland instrumentation,
RSA-2048/SHA-256 module signatures and key provisioning/rotation/revocation,
speculative-execution mitigations,
live patching, and the
tracing
facility
ready, the EEVDF
scheduler, namespace/IPC layer,
PCI/driver layer, IOMMU/hotplug/AER, network stack, VFS/KFS, and loadable
modules running on all four CPUs. Two boots of the same virtio-blk image report
`kfs: persistent counter=1` and `=2`, with
`kfs: fsck errors=0 fixed=0` both times, a verified module load with
`signatures_verified=1 signature_failures=0` and one keyring verification both
times, different runtime
bases (`0xffffffffe92a0000` and `0xffffffff96d81000`), 2,036 and 2,038
rotations respectively with `failures=0`, one trusted boot-anchor key with no
rotation or revocation on either boot, the TCG retpoline/fallback speculation
policy on both boots, and the expected
timeout (exit 124).

Logs, the 1280×800 framebuffer screenshot, the persistent virtio-blk image
hash, and the environment record are in
[`docs/evidence/stage1/`](docs/evidence/stage1/). The four normal logs share
self-test build `m32-dev (2026-11-13T15:30:44Z)`; the page-fault panic build
is `15:45:18Z`, the kernel-canary build is `15:45:32Z`, the module-canary
build is `15:45:48Z`, and the release build is `15:41:54Z`. The M32 matrix
passed on its designated attempts; UEFI/TCG used a 900-second timeout because
firmware plus TCG is slow. The four runtime bases are distinct:
`0xffffffff8ca10000`, `0xffffffffc8c41000`, `0xffffffffb74d5000`, and
`0xffffffffcee03000`. Every M32 log uses the plus-512 MiB module-arena anchor
(`delta=0x20001000`). M32 rebuilds the unsigned and tampered signature-gate
evidence from the frozen release tree; both gates deny `m12sample` and retain
the speculation policy lines, while the M25 and M31 historical logs remain
recorded byte-for-byte. The boot-lockdown gate uses
a generated alternate Limine configuration against the same release ELF and
records `lockdown denies module loading` plus the boot-anchor keyring line.
Earlier milestones recorded a
pre-kernel OVMF/QEMU/Limine UEFI/KVM stall that is not a kernel test failure.

Recorded self-test artifacts:

```text
kernel.elf    14,685,968 bytes  sha256 a24b4a2cb1e6bdffcc35795c259f9c01d9d9e9d77774603bd354c98cebb6d8a4
kernel.iso    19,517,440 bytes  sha256 d42277444910b0f1c52db8dc8ccd776e9826a834ed8993ae1b708fce43d0e8dc
init.elf          20,928 bytes  sha256 7f9b0ec077ef1b7f8f45820ac59ccd586707143a63b5b3ef0f0a3cf4edd81f1a
m6test.elf        41,152 bytes  sha256 269bac054df5e552d04e691badcf74c57a86f5e7bbab9882ba24ec139764acfd
m7test.elf        41,080 bytes  sha256 4ccf17c5b235cf8e80418f68b43230a4a5182e3821ae02e073d58a59ffe471c0
m11test.elf       50,904 bytes  sha256 e2684671730085d5d73949e04c932d65e92364c05814cdc95dcf5db913d7d41f
m13test.elf       51,832 bytes  sha256 c240695cb905dcc315b121db7c70e2bc08c09cd0eb02946e1bb6cdf1d82fd994
m14test.elf       30,344 bytes  sha256 a30d95b7e07320c5bd6a972452a6702078c4be105efc6cf6939430d750b0d29e
m15test.elf       29,432 bytes  sha256 d6ec2b5bc5604994eff9906bdf314144825c9e5eb7c952241acbf3288c3d64e4
m16test.elf       61,320 bytes  sha256 73234c53ca25d8b2b25602914098de871cb36c5518da96d762577d72905deb46
m17test.elf       66,112 bytes  sha256 9c833cbe807ec854417a78ef203cf994831444fb0f332b6f62f3e25ad44a85f3
m20test.elf       40,824 bytes  sha256 1b25862de1dbad02164e175251cc91348cb08e564dfe2aaa91d401e56826315e
m29test.elf       20,712 bytes  sha256 eab259a2ce422fca2cb83c0342f773f6c53afab05a1f7e23369a47680f1d05c5
m30test.elf       19,000 bytes  sha256 ba9b4a79b142e5bba55509b8e251d34c2426a6c34713eca0251294c66fe22cce
initramfs.cpio    43,520 bytes  sha256 c67b1ce266b9689bcba8ff758ff838d77275272dccfb94cf8fdaeb3748bc6b9f
m12sample.elf      4,184 bytes  sha256 3d9b411de85c8a845e88d8b020031149748e3aa0f08c1c35598af3c66278e238
m12fault.elf       1,736 bytes  sha256 d4bad2dad2776d61aaaa83ef941208ac278b97f17cb99ce81f6377529d4865aa
m12undef.elf       1,864 bytes  sha256 f6f5c1025572ea304d9c30c5715e7d361d5c19f2df6f8977e5784cad4ca7f81b
m12badver.elf      1,720 bytes  sha256 432605cbc0b04f74d75859ebe3ac2d537ea9ae2dfce6491b1be7461c5969473c
m12fail.elf        1,720 bytes  sha256 c481e499f13a48e347061d1daf1ad8df7581cd51d3893b27781ae2505bacf7e8
m31sample.elf      2,312 bytes  sha256 e48bd423f334468c6dea073a0ef74b46770c749efeec97d6bfdd7bc628dd4f43
```

The five module payloads are rebuilt from the same sources as M26/M28 but
carry the current build metadata and signatures, so their signed files and
sizes differ slightly; the copied-module arena is 488,768 bytes, including the
43,520-byte initramfs with `/bin/m29test`, `/bin/m30test`, and the key-2-signed
`/bin/m31module` fixture. The user ELFs
remain `ET_EXEC` at `0x400000`; their code semantics are unchanged, while
several file hashes differ because the shared ABI header and debug sections
were regenerated. The release, panic, canary, module-canary, lockdown, KASLR,
signature-gate, and framebuffer artifact hashes are recorded in
[`m32-environment.txt`](docs/evidence/stage1/m32-environment.txt).

The panic and release hashes, per-log and peer-log hashes, section layout,
module/userland layout, PCI bridge/resource/INTx/IRQ/DMA/driver/display/virtio
diagnostics, IOMMU DMAR/DRHD/IR diagnostics, hotplug and AER records, M11
packet-buffer/checksum/stack/DHCP/fuzz/routing/socket diagnostics, M12
module/relocation/W^X/fault diagnostics, M13 namespace/IPC diagnostics, M14
scheduler weights/deadlines/fairness/weighted/latency measurements, M15
trace-ring/control/tracepoint/overhead measurements, M16
container/capability/quota/seccomp diagnostics, M17 chroot/rootfs/rooted-
operation diagnostics, M18 VMX capability/guest/exit/reclamation diagnostics,
M19 live-patch/audit/lockdown/hardening diagnostics, M20
user-visible-audit/lockdown-ABI and seccomp-boundary diagnostics, M21
boot-lockdown/persistent-audit/audit-sync diagnostics, M22
audit-rotation/retention/streaming diagnostics, M23
compiler-stack-canary/global-guard diagnostics, M24
TLS/per-CPU/per-task/userland/module-canary, FS-base-binding, failure-path,
and module-export diagnostics, M25
SHA-256/RSA/trailer/loader-enforcement, signed-module, and
unsigned/tampered-gate diagnostics, M26
ET_DYN/PT_DYNAMIC/RELATIVE, symbol-bias, module-arena, distinct-base, and
HHDM diagnostics, M27 KPTI entry-layout, user-root, isolation, transition,
and non-global-HHDM diagnostics, M28 PCID feature-gating, allocator, tagged-CR3,
transition, invalidation, and fallback diagnostics, M29 CET CPUID,
control/MSR, #CP decode, shadow-stack mapping, fork deep-copy, software
vector-21, ring-3 workload, IBT, and ABI diagnostics, M30 rotation
reason/roundtrip, ring-3 syscall, user-origin IRQ, thread lifecycle, and ABI
diagnostics, M31 keyring provisioning/fingerprint/duplicate/reuse,
multi-key verification, tamper/rotation/revocation, audit, and ABI
diagnostics, M32 CPUID/MSR feature and capability detection, conservative
policy derivation, retpoline thunk/call-site scan, control-bit writability and
restoration, IBPB request/context counts, VERW-per-exit and skip accounting,
VM-entry L1D flush, fallback policy, and ABI
diagnostics, syscall
statistics, per-CPU timer values, PMM counts, and the screenshot and
virtio-blk-image hashes are in
[`docs/evidence/stage1/m32-environment.txt`](docs/evidence/stage1/m32-environment.txt).
M0–M31 evidence remains byte-for-byte unchanged in the same directory; the
M31 matrix still records 265/265, the M30 matrix still records 259/259, the
M29 matrix still records 254/254, the
M28 matrix still records 245/245, the M27 matrix still records 239/239, the
M26 matrix still records 233/233, the M25
matrix still records 227/227, the M24
matrix still records 222/222, the M23
matrix still records 217/217, the M22 matrix still records 215/215, the M21
matrix still records 211/211, the M20
matrix still records 207/207, the M19
matrix still records 202/202, the M18
matrix still records 193/193, the M17
matrix still records 186/186, the M16
matrix still records 180/180, M15 172/172, M14 162/162, M13 154/154, M12
145/145, M11 136/136, M10 122/122, M9 114/114, M8 108/108, M7 96/96, M6 82/82,
M5 72/72, M4 67/67, M3 57/57, M2 47/47, M1 28/28, and M0 13/13.

## Documentation

- [`KERNEL_STATUS.md`](KERNEL_STATUS.md) — progress Roadmap, implemented /
  partial / in-progress status, M54/M53/M52/M51/M50/M49/M48/M47/M46/M45/M44/M43
  and retained M42–M1 gates, M0–M54 test matrix, Stage 13 plan summary, Stage
  1–12 history, and evidence rules.
- [`docs/STAGE13_PLAN.md`](docs/STAGE13_PLAN.md) — completed M43–M54
  attestation, general-purpose kernel, and assurance milestones with tests,
  gates, evidence, and non-claims; M43, M44, M45, M46, M47, M48, M49, M50, M51,
  M52, M53, and M54 delivered.
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) — boot flow, linker layout,
  boot snapshot, PMM, per-process page tables, VMAs, page cache, COW, reclaim,
  swap, ATA, VFS/tmpfs/initramfs/block/KFS design, PCI bridge/resource/ACPI
  `_PRT`/driver/virtio/DMA/display design, PCIe hotplug/AER and VT-d
  DMA/interrupt-remapping design, the M11 device-registry/pbuf/checksum/
  Ethernet/ARP/IPv4/IPv6/ICMP/UDP/TCP/socket/DHCP/DNS/routing/e1000 design,
  the M12 `.kmod_info`/ET_REL/relocation/export/W^X/guard/fault-recovery
  design, the M13 namespace registry/proxy/user-mapping/PID/mount/network/IPC
  design, the M14 EEVDF policy/queue/eligibility/deadline/slice/syscall design,
  the M15 trace-ring/record/locking/tracepoint/syscall design,
  the M16 container lifecycle/namespace-composition/private-root/capability/
  quota/seccomp design,
  the M17 `vfs_root`/rooted-`_at`/depth-clamp/per-process-root/newc-rootfs
  design, the M18 VMX/EPT detection/lifecycle/VMCS/EPT/guest/reclamation
  design, the M19 live-patch/audit-ring/lockdown-policy/hardening-test
  design, the M20 audit/lockdown syscall-ABI/privilege-gate/seccomp-boundary
  design, the M21 boot-lockdown/persistent-audit/audit-sync design, the M22
  rotation/retention/boot-id-discovery/streaming design, the M23
  compiler-stack-canary/global-guard design, the M24
  TLS/per-CPU/per-task/userland/module-canary, FS-base-binding, failure-path,
  and ownership-attribution design, the M25
  trailer/RSA-2048/SHA-256/public-key, loader-ordering, key-fingerprint, and
  signature-gate design, the M26 ET_DYN/PIE layout, Limine relocation,
  symbol-bias, module-arena, and distinct-base gate design, the M27 KPTI
  entry-page/user-root/isolation/transition/HHDM design, the M28
  PCID/INVPCID gate, allocator, tagged-CR3, invalidation/release, and
  fallback design, the M29 CET CPUID gating, control/MSR setup, shadow-stack
  VMA/PTE, fork deep-copy, SSP save/restore, #CP decode, and software
  vector-21 design, the M30 rotation-reason, TLS/scheduler-slot rebind,
  ring-3 boundary, initial/fork-resume, and thread seed/retire design, the M31
  keyring slot/state, fingerprint-validated provisioning, atomic rotation,
  permanent revocation, verification integration, and audit/accounting design,
  the M32 retpoline baseline, CPUID/MSR feature and capability detection,
  conservative vulnerability policy, per-CPU control programming, IBPB
  process-boundary rule, VERW placement and IRQ stack discipline, L1TF
  VM-entry flush, and fallback reporting design, the M43 AES-GCM/sealed-envelope/
  PCR-policy/key-store design, the M44 AK/quote/log/verifier design, the M45
  bundle/signature/serial/tombstone/boot-apply/syscall design, the M46
  production hierarchy/anchor-probe/policy/rotation/enrollment design,
  heap/slab, ACPI/APIC/IRQ/timer design, SMP/per-CPU/IPI/scheduler design,
  module snapshot, ELF loader, ring-3 and syscall design, CPU/exception design,
  and ownership boundaries.
- [`docs/TESTING.md`](docs/TESTING.md) — build and QEMU instructions, all 271
  test assertions, `-smp 4` procedures, swap/KFS/virtio-blk-disk setup,
  bridge/e1000/ivshmem/IOMMU/root-port topology, input/hotplug/AER injection,
  M11 host peer and host-forwarded ports, M12 module build/load procedures,
  M13 namespace/IPC procedures, M14 EEVDF procedures, M15 tracing procedures,
  M16 container procedures, M17 chroot/rootfs procedures, M18 VMX/EPT
  procedures, M19 live-patch/audit/lockdown/hardening procedures, M20
  user-visible audit/lockdown/seccomp procedures, M21 boot-lockdown,
  persistent-audit, and audit-sync procedures, M22
  rotation/retention/streaming procedures, M23 compiler-canary procedures,
  M24 TLS/per-CPU/per-task/userland/module-canary procedures, M25
  SHA-256/RSA/trailer/enforcement and unsigned/tampered signature-gate
  procedures, M26 PIE/link, relocation, symbol-rebasing, module-arena,
  HHDM, static-gate, and multi-log distinct-base procedures, M27
  entry-layout/user-root/isolation/transition/HHDM procedures, M28 PCID
  feature-gating/allocator/tagged-CR3/transition/invalidation/fallback
  procedures, M29 CET CPUID/control/decode, shadow-stack
  mapping/fork-copy, software vector-21, ring-3 workload, and IBT procedures,
  M30 rotation roundtrip, ring-3 syscall/IRQ, thread seed/retire, and
  unchanged-ABI procedures, M31 provisioning/fingerprint/reuse,
  multi-key/tamper/rotation/revocation, and unchanged-ABI procedures, M32
  detection/policy, retpoline/thunk, control-writability, IBPB,
  buffer-clear/VM-entry-flush, KVM-versus-TCG fallback, and unchanged-ABI
  procedures,
  the hardware-CET limitation, the kernel, module-canary, and page-fault
  panic paths, release persistence, framebuffer verification, and
  reproducibility notes.
- [`docs/evidence/stage1/`](docs/evidence/stage1/) — captured serial logs,
  environment records, hashes, framebuffer screenshots, and the persistent
  virtio-blk record.
- [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) — vendored Limine header
  and font provenance/licensing.

## Layout

```text
include/                  freestanding C headers and kernel interfaces
uapi/                     shared syscall, tracing, loadable-module,
                          speculation-probe, and attestation ABIs
user/                     separate freestanding userland: entry, start, init,
                          m6test, m7test, m11test, m13test, m14test, m15test,
                          m16test, m17test, m20test, m29test, m30test, m38test,
                          specprobe, attestprobe, userlib, initramfs staging,
                          linker script, and its own Makefile
modules/                  five separate ET_REL Limine test modules, the
                          key-2-signed M31 initramfs fixture, and shared headers
kernel/arch/x86_64/       entry, serial, CPUID/MSR/CET, GDT/TSS, IDT/stubs,
                          exceptions and #CP decode, syscall/ring-3 entry,
                          PIC, APIC, timer, paging, VMX/EPT, retpoline thunks,
                          QEMU exit, guarded module-call stub, stack-check tail
                          jump
kernel/mm/                physical frame allocator, heap, slab, coherent DMA,
                          VM/VMA/page cache/reclaim, swap
kernel/fs/                tmpfs and KFS implementations
kernel/net/               packet buffers, checksums, Ethernet/ARP, IPv4/IPv6,
                          ICMP/ICMPv6, UDP, TCP, sockets, DHCP, DNS, core
kernel/vfs.c              VFS objects, path/mount resolution, rooted anchors,
                          files, initramfs/rootfs cpio
kernel/block.c            named block-device registry
kernel/pci.c              PCI bridge enumeration, ECAM/legacy config, BARs,
                          resource assignment/bridge windows, MSI/MSI-X,
                          PCIe native hotplug, AER, and rescan
kernel/iommu.c            ACPI DMAR/DRHD, VT-d DMA domains, queued
                          invalidation, interrupt remapping, fault records
kernel/driver.c           driver initialization order and bound-device reporting
kernel/display.c          PCI class-0x03 display driver over the Limine framebuffer
kernel/drivers/           framebuffer console, ATA PIO disk, virtio PCI transport,
                          virtio-blk, virtio-net, virtio-input, and e1000
kernel/debug/             logging, console lock, panic, symbols, unwinder
kernel/lib/               string/memory and formatter
kernel/tests/             in-kernel test framework, M0–M51 tests
kernel/boot.c             Limine requests, boot snapshot, MP snapshot, report
kernel/acpi.c             RSDP/RSDT/XSDT/FADT/MADT/HPET/DMAR discovery
kernel/acpi_pci.c         root _PRT/PRTA parsing and GSI-link resolution
kernel/irq.c              IRQ registry, dispatch, stats, vector allocator,
                          LAPIC EOI, I/O APIC GSI routing
kernel/smp.c              AP startup, IPIs, cross-CPU calls, TLB shootdown
kernel/percpu.c           per-CPU state, GS base, stack layout, CR3 fields
kernel/sched.c            per-CPU EEVDF run queues, context switch, user-CR3 publish
kernel/eevdf.c            EEVDF policy core: weights, vruntime, deadlines, pick
kernel/module.c           Limine module snapshot into a static arena
kernel/module_loader.c    ET_REL parsing, relocations, exports, W^X, lifecycle,
                          and mandatory signature enforcement
kernel/module_signature.c 320-byte trailer parsing and RSA/SHA-256 verification
kernel/module_keyring.c   eight-slot RSA-2048 keyring: provisioning, rotation,
                          permanent revocation, counters, audit, reporting
kernel/crypto/            one-shot/streaming SHA-256 and public-only RSA-2048
kernel/elf.c              ELF64 validation
kernel/ns.c               namespace registry, proxies, unshare, UID/GID mapping
kernel/ipc.c              namespace-scoped SysV-style message queues
kernel/user.c             processes, VMAs, fork/waitpid, descriptors, copies,
                          CET shadow-stack lifecycle and SSP capture
kernel/trace.c            per-CPU tracing rings, tracepoints, statistics
kernel/audit.c            32-record overwrite audit ring, persistent log,
                          rotation/retention, and streaming reader
kernel/lockdown.c         monotonic lockdown policy and enforcement gates
kernel/livepatch.c        five-byte entry live patches, apply/rollback, stats
kernel/stack_protector.c  TLS guard initialization, per-CPU/BSP/thread FS
                          binding, ring-3 rotation reasons/statistics, thread
                          seed/retire, module attribution, and fail-closed path
kernel/speculation.c      CPUID/MSR detection, per-CPU controls, IBPB, VERW,
                          L1TF VM-entry flush, RSB fill/accounting, BHI policy
kernel/arch/x86_64/rsb.asm  bounded 32-entry return-stack-buffer fill
kernel/aes_gcm.c          AES-256-GCM encryption/decryption, GHASH, and
                          constant-time tag comparison
kernel/keyseal.c          TPM-sealed key-store envelope, boot policy,
                          persistence, audit, and statistics
kernel/attest.c           nonce-bound quote assembly, PCR selection, log
                          chunking, test backend, audit, and statistics
kernel/tpm.c              TPM 2.0 CRB transport, PCR/event-log replay,
                          PCR-policy sealing/unsealing, AK, and TPM2_Quote
kernel/container.c        container lifecycle, namespaces, limits, caps,
                          seccomp, rootfs seeding
kernel/syscall.c          syscall table, handlers, MSR setup, statistics
kernel/linker.lds         base-0 PIE layout, page-aligned entry text, .ksymtab reservation
third_party/limine/       pinned 0BSD Limine protocol header
third_party/fonts/        pinned public-domain 8x8 font
tools/gen-symbols.py      two-pass runtime symbol table generator
tools/make-initramfs.sh   reproducible newc cpio initramfs builder
tools/m11-peer.py         host TCP/UDP echo and DNS peer for M11 live tests
tools/make-iso.sh         hybrid ISO assembly with sixteen modules
tools/sign-module.py      deterministic module signer/verifier/stripper
tools/check-kaslr.py     static ET_DYN/PT_DYNAMIC/RELATIVE gate
tools/check-kaslr-logs.py  distinct-base and module-arena log gate
tools/make-signature-gate.sh  unsigned/tampered release-like ISO builder
tools/verify-quote.py     dependency-free attestation bundle verifier
certs/m25-test-key.json   committed test-only RSA boot-anchor key (not production trust)
certs/m31-test-key.json   committed test-only RSA key-2 rotation/revocation fixture
tools/test-qemu.sh        QEMU boot, swap/KFS/virtio-blk disks,
                          bridge/e1000/ivshmem/IOMMU/root-port topology,
                          M11 peer/host-forwarded ports, M12–M32 module paths,
                          KASLR ELF/log gates, KPTI/PCID/CET/rotation/keyring/
                          speculation markers,
                          boot-lockdown, persistent-audit, rotation, streaming,
                          canary, module-canary, key-lifecycle, and
                          unsigned/tampered
                          signature gates,
                          TPM seal/unseal, fallback, require, PCR-mismatch,
                          tamper, and attestation-verifier modes,
                          input/hotplug/AER injection, exit-code/marker
                          validation
```
