# Provenance

Compatibility rules, status rules, and historical verification/artifact
records. See the [status overview](README.md), [snapshot](snapshot.md),
[limitations](limitations.md), and [history](history.md).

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
COW fork, a VFS, separate ring-3 test programs, M27 KPTI, atomic M47 `execve`,
M48 signals, M49 bounded thread groups with multi-CPU user execution, M50
reference bind mounts and bounded overlays, M51 per-bridge `_PRT` routing and
bounded interrupt affinity, M52 coverage, M53 fuzzing, and M54 performance
budgets and CI automation. The remaining gaps — a pthreads library and full
TLS ABI, thread-directed signals, `fork`/`execve` from a multi-threaded group,
robust futexes, priority inheritance, affinity masks, thread migration, and
general process isolation — remain explicit non-claims rather than presented
as complete POSIX process semantics.

Vendored third-party material is pinned and licensed; see
[`THIRD_PARTY_NOTICES.md`](../../THIRD_PARTY_NOTICES.md). The Limine protocol header
is 0BSD, the framebuffer font is public domain, and host-installed Limine
binaries are build dependencies rather than vendored files.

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
6. M0, M1, and M2 evidence is retained byte-for-byte. M3–M42 evidence uses
   the `m3-` through `m42-` prefixes, and M43–M54 evidence uses the `m43-`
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
   recorded scope. M43–M54 are **COMPLETE**, so Stage 13 is **COMPLETE** for
   the recorded scope.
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

> **Historical record.** This section preserves the recorded M32
> verification matrix, artifact hashes, and environment summary. It is
> superseded by the M54 [verification matrix](verification-matrix.md)
> and current [snapshot](snapshot.md).

## Historical M32 verification record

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
[`docs/evidence/stage1/`](../evidence/stage1/). The four normal logs share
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
[`m32-environment.txt`](../evidence/stage1/m32-environment.txt).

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
[`docs/evidence/stage1/m32-environment.txt`](../evidence/stage1/m32-environment.txt).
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

## Historical built artifact records

These rows and hashes were retained from earlier status snapshots and the M49/M32-era verification record. They are historical identity records, not the current build output. Current M54 hashes are in the [snapshot](snapshot.md).

| Item | Value |
| --- | --- |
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
| Production self-test build | `m46-dev`, `2026-11-29T16:39:12Z` |
| Production Secure Boot ISO | `build/m46-final-prod/kernel-prod-secureboot.iso`, 124,475,392 bytes |
| Production rotation ISO | `build/m46-final-prod/kernel-prod-rotation.iso`, 124,475,392 bytes |
| Production test-reject ISO | `build/m46-final-prod/kernel-prod-reject.iso`, 124,475,392 bytes |
| Production old-key ISO | `build/m46-final-prod/kernel-prod-old-reject.iso`, 124,475,392 bytes |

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
[`docs/evidence/stage1/m32-environment.txt`](../evidence/stage1/m32-environment.txt)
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

