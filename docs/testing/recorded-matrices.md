# Recorded matrices

Archived per-milestone verification matrices from M2 through M32 (excluding
M19, whose test cases are retained in [test cases](test-cases.md)), recorded as
historical snapshots of their milestone runs with older counts and ABI bounds.
The current M54 matrix and the retained M34–M54 milestone records are in the
[verification matrix](../status/verification-matrix.md); the M33 gate record is
in [gate verification](gate-verification.md). No value on this page is a
current M54 expectation.

## Recorded M32 matrix

Self-test build: `m32-dev (2026-11-13T15:30:44Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35 -accel tcg,thread=single -cpu max`; KVM used
`-M q35,kernel-irqchip=split -accel kvm -cpu host` so VT-d interrupt remapping
works and VMX/PCID/optional speculation MSRs are exposed. The harness injected
`sendkey a` after `m8: input waiting`, removed and re-added `hot0` at the
hotplug request points, injected the two AER errors at the AER request points,
and started `tools/m11-peer.py` on host TCP 39001, UDP 39002, and DNS 39003.
M32 adds no Limine module, no initramfs file, and no harness injection; the
sixteen modules are unchanged and the six speculation tests reuse
`/bin/m30test`. BIOS/TCG, BIOS/KVM, and UEFI/KVM used `TIMEOUT=300`; UEFI/TCG
used `TIMEOUT=900` because the firmware-plus-TCG run is slow. All four boots
used one frozen ISO. No `make` invocation ran between the four boots and the
hash capture. One initial UEFI/KVM attempt hit an unrelated m16
page-fault/timeout; its clean retry of the same frozen ISO produced the
recorded log.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 271/271 | [`m32-bios-tcg.log`](../evidence/stage1/m32-bios-tcg.log) | `226c640a0c71499ea4189ff9693be73b2bb6add9ad673b0f988130795fa1364b` |
| UEFI64 | TCG | PASS, 271/271 | [`m32-uefi-tcg.log`](../evidence/stage1/m32-uefi-tcg.log) | `25d54ceb41d97c5236111664f24d9758aae6d511c8f19c3cddab6038e61993c9` |
| BIOS | KVM | PASS, 271/271 | [`m32-bios-kvm.log`](../evidence/stage1/m32-bios-kvm.log) | `1bcca904739cabae5f874d6cca4fad92419bc2c0314c88b58db13df6a25d0e58` |
| UEFI64 | KVM | PASS, 271/271 | [`m32-uefi-kvm.log`](../evidence/stage1/m32-uefi-kvm.log) | `33336b07e4ec889fa4709b1310875b8ae442d9ab68df766ad91ff1ce55f24cf5` |

The logs report `[INFO] kernel: M32 build m32-dev (2026-11-13T15:30:44Z)`,
`[TEST] summary: 276 passed, 0 failed`, and `[TEST] exit: PASS`. The M32
startup lines are `module: copied=16 capacity=16 arena=488768/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0x...`,
`kpti: kernel CR3=0x7f000 entry_text=[0x...,0x...) idt=0x...`,
`pcid: supported=... enabled=... kernel_pcid=0 ...`,
`module-key: keyring capacity=8 trusted=1 revoked=0 provisions=1 rotations=0
revocations=0 verifications=0 failures=0` before module loading,
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`kmod: active=1/8 loads=1 ... signatures_verified=1 signature_failures=0`,
the same keyring line with `verifications=1` after the load,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`,
`livepatch: sites=0 applied=0 capacity=4 text=0x...`, and the five `spec:`
lines. The KVM logs report the supported `vmx:` line and execute the three
guests; the TCG logs report the unsupported line and exercise the clean
`-ENODEV` path. All four logs contain 272 `[TEST] ... PASS` lines (271 tests
plus the exit line) and no FAIL lines. The M32 diagnostics are:
`m32: retpoline thunks=15 call_sites=44 indirect=1` in all four logs;
`m32: controls ibrs=yes stibp=yes ssbd=yes probes=3 writable=3 hardwired=0
tsx=no` on both KVM boots and `... probes=0 writable=0 hardwired=0 ...` on both
TCG boots;
`m32: ibpb supported=yes requests=155 context=153 status=0` (BIOS/KVM) and
`192/190` (UEFI/KVM), with `supported=no requests=0 context=0 status=0` on
TCG;
`m32: vm-entry l1d_flush=1 expected=1 exit_reason=12` on both KVM boots;
`m32: buffers verw=yes user_exits=9 flushed=9 skipped=0 l1tf=vulnerable
l1d=yes` on KVM and `verw=no user_exits=9 flushed=0 skipped=9
l1tf=vulnerable l1d=no` on TCG; and
`m32: syscall table unchanged count=71 abi=71 retpoline=1` in all four logs.
The KVM detection line reports all optional features except RTM/TSX_CTRL,
`arch_caps=yes`, and `taa=not-affected`; the TCG line reports every optional
feature absent, `arch_caps=no`, and `taa=not-affected`. The KVM policy is
`spec: policy spectre_v2=retpoline+ibrs mds=clear taa=not-affected l1tf=flush
ssb=ssbd`; the TCG policy is `spectre_v2=retpoline mds=unmitigated
taa=not-affected l1tf=unmitigated ssb=unmitigated`. The final rotation reports
are
`stack: canary rotations=4809 seeds=96 retires=49 syscall_entry=2088
syscall_exit=2045 irq_entry=315 irq_exit=313 initial=45 test=3 failures=0`
(BIOS/TCG), `rotations=6729 ... syscall_entry=3046 syscall_exit=3003
irq_entry=317 irq_exit=315` (UEFI/TCG), `rotations=4775 ... syscall_exit=2046
irq_entry=298 irq_exit=295` (BIOS/KVM), and `rotations=6487 ...
syscall_entry=2944 syscall_exit=2902 irq_entry=298 irq_exit=295` (UEFI/KVM).
The final KPTI line is
`kpti: roots created=67 destroyed=67 supervisor_pages=15678 user_pages=154
user_entries=2403 user_returns=2403` on BIOS/TCG, `... entries=3363
returns=3363` on UEFI/TCG, or `roots created=68 destroyed=68
supervisor_pages=15912 user_pages=155` with `entries=2386 returns=2386` on
BIOS/KVM and `entries=3242 returns=3242` on UEFI/KVM. The final
PCID line is `pcid: supported=yes enabled=yes kernel_pcid=0 active=0
allocations=55 releases=55 invalidations=57` on both KVM boots and all zeros
on both TCG boots. The final CET line is
`cet: maps=3 pages=11 forks=1 ss_faults=1 user_cp=6 ret=1 iret=1 endbr=1
other=3` in all four logs. The four runtime bases are distinct:
`0xffffffff8ca10000`, `0xffffffffc8c41000`, `0xffffffffb74d5000`, and
`0xffffffffcee03000`.

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `15:45:18Z` | 271 PASS lines, no FAIL, QEMU exit 35, structured page-fault flags including `shadow_stack=0`, M32 speculation lines, relocated RIP/stack, resolved trace | [`m32-panic-bios-tcg.log`](../evidence/stage1/m32-panic-bios-tcg.log) | `a739bca7ed96f019f68234d9bafe67f165a815fb665ae7f40cc05fc8848f94aa` |
| Deliberate kernel canary corruption | `15:45:32Z` | 271 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffffe414b5f4 failures=1)`, resolved trace through `m23_canary_overflow_probe` | [`m32-canary-bios-tcg.log`](../evidence/stage1/m32-canary-bios-tcg.log) | `1453b2bca783cece2e6bd2563014ff4c9e268169f230ea16592275ececb3ff40` |
| Deliberate module canary corruption | `15:45:48Z` | 271 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffffe899a276 module=m12sample failures=1)`, `kmod_guard_invoke`/`kmod_call` trace | [`m32-canary-module-bios-tcg.log`](../evidence/stage1/m32-canary-module-bios-tcg.log) | `63d2346f4e1941a55842617ce45c7c6d069efb03f94e6c8018149691b4844b06` |
| Release persistence boot 1 | `15:41:54Z` | timeout 124 expected, CET/PCID/MSR fallback reports, boot-anchor keyring with `verifications=0` then `verifications=1`, formats `vda`, `persistent counter=1`, audit boot 1 records 3, fsck clean, signed sample module loaded with 25 relocations/10 exports, `signatures_verified=1 signature_failures=0`, runtime base `0xffffffffe92a0000`, 2,036 rotations, retpoline/fallback policy, lockdown `NONE`, ABI 71 | [`m32-release-boot1.log`](../evidence/stage1/m32-release-boot1.log) | `126a489a4b3c2c556c0101894f370fbb56ca056e088afe613482f917e4dd297f` |
| Release persistence boot 2 | `15:41:54Z` | same virtio-blk image, timeout 124 expected, boot-anchor keyring with one verification, `persistent counter=2`, audit boot 2 records 3, fsck clean, signed sample module loaded, `signatures_verified=1 signature_failures=0`, runtime base `0xffffffff96d81000`, 2,038 rotations, retpoline/fallback policy, lockdown `NONE`, ABI 71 | [`m32-release-boot2.log`](../evidence/stage1/m32-release-boot2.log) | `62809200390a76da08471f44840b0c23811a783076dcc6809b33e96ce37cadd0` |
| Boot lockdown gate | `15:41:54Z` | timeout 124 expected, generated `cmdline: m4 lockdown=integrity`, runtime base `0xffffffffa7dcf000`, boot-anchor keyring with `verifications=0`, module load denied by lockdown before signature verification, audit boot 1 records 5, fresh KFS counter 1, 2,036 rotations, retpoline/fallback policy, CET fallback line present | [`m32-lockdown.log`](../evidence/stage1/m32-lockdown.log) | `fa025f54150376898c4817495265023e617f378537d5405d2689a72aa6bcff8f` |
| Unsigned signature gate | release tree | timeout 124 expected, runtime base `0xfffffffff806c000`, `module is not signed`, no `m12sample` load, speculation policy lines present | [`m32-sig-unsigned.log`](../evidence/stage1/m32-sig-unsigned.log) | `df2b0fc96705bcced660dd640a3d7e98d455f93d3e63189de754c096458d4786` |
| Tampered signature gate | release tree | timeout 124 expected, runtime base `0xffffffffe04c7000`, `module signature digest mismatch`, no `m12sample` load, speculation policy lines present | [`m32-sig-tampered.log`](../evidence/stage1/m32-sig-tampered.log) | `743652cc3df7d29f2112780a25663e153afa51d520c826b6ca7d065c462c2721` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, build banner, KPTI/PCID/CET boot lines, relocated-PIE boot line, keyring summary and boot-anchor slot, signature policy, verified module load, `signatures_verified=1`, speculation policy/control lines, rotation report, and idle banner with `speculative-execution mitigations active (IBRS/IBPB/STIBP/SSBD where enumerated, retpoline indirect branches, MDS/TAA/L1TF policy)` | [`m32-framebuffer.png`](../evidence/stage1/m32-framebuffer.png) | `e59d9370a8af25b261f060483f62ccbdb464246184473669ee02e70cea3c41ba` |
| Framebuffer serial | release ISO | build banner, `kpti: kernel CR3=0x7f000 ...`, `cet: ss=no ibt=no ...`, `boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffd47e4000`, `module: copied=16`, `arena=488768/2097152`, keyring lines, signature policy, verified module load, KFS counter=1, speculation policy, rotation report, M32 idle banner | [`m32-framebuffer-serial.log`](../evidence/stage1/m32-framebuffer-serial.log) | `81a142bc1706d14d7d415a29cac60a2fbd6dfba12870479d29608658d02470e3` |

The lockdown and signature-gate images are ephemeral and are not retained. The
M32 self-test ELF is 14,685,968 bytes, SHA-256
`a24b4a2cb1e6bdffcc35795c259f9c01d9d9e9d77774603bd354c98cebb6d8a4`;
the self-test ISO is 19,517,440 bytes, SHA-256
`d42277444910b0f1c52db8dc8ccd776e9826a834ed8993ae1b708fce43d0e8dc`;
the release ELF is 12,890,808 bytes, SHA-256
`d7839302e9aa4cfcfe49c7b6311cac3d0ad08e3fee918c78986651cfb76c389b`;
the release ISO is 17,723,392 bytes, SHA-256
`743d31fc69d01bd18d6b0bcd1c330fa9819d86feca4519ce70a4f316390096c2`;
and the lockdown ISO is 17,723,392 bytes, SHA-256
`593f2158a12038938ab31ac1d13141650ddc9eb831aa5df523625563edd782ab`.

## Recorded M31 matrix

Self-test build: `m31-dev (2026-11-13T09:34:50Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35 -accel tcg,thread=single -cpu max`; KVM used
`-M q35,kernel-irqchip=split -accel kvm -cpu host` so VT-d interrupt remapping
works and VMX/PCID are exposed. The harness injected `sendkey a` after
`m8: input waiting`, removed and re-added `hot0` at the hotplug request points,
injected the two AER errors at the AER request points, and started
`tools/m11-peer.py` on host TCP 39001, UDP 39002, and DNS 39003. M31 adds no
Limine module and no harness injection; the sixteen modules are unchanged and
`/bin/m31module` is already inside the initramfs. BIOS/TCG, BIOS/KVM, and
UEFI/KVM used `TIMEOUT=300`; UEFI/TCG used `TIMEOUT=900` because the
firmware-plus-TCG run is slow. All four boots used one frozen ISO. No `make`
invocation ran between the four boots and the hash capture.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 265/265 | [`m31-bios-tcg.log`](../evidence/stage1/m31-bios-tcg.log) | `46dc8a114354f0fe67bdbcb25ece8abcda4d0b9570f5451f65905337a837315f` |
| UEFI64 | TCG | PASS, 265/265 | [`m31-uefi-tcg.log`](../evidence/stage1/m31-uefi-tcg.log) | `9e2f27c5ce5638a46072595cb0a70a1c41adf9514583c790e9ef6763c2c31a2d` |
| BIOS | KVM | PASS, 265/265 | [`m31-bios-kvm.log`](../evidence/stage1/m31-bios-kvm.log) | `a3ede2d8d747d54c374b2fe8b9bdaa8be36f0937c2bdb256f4c7ef6732177802` |
| UEFI64 | KVM | PASS, 265/265 | [`m31-uefi-kvm.log`](../evidence/stage1/m31-uefi-kvm.log) | `4c9085a24f3bcb55c05a2bd914c0cbd30a6f8cba9ab6754d2f8a0541f7f90d4b` |

The logs report `[INFO] kernel: M31 build m31-dev (2026-11-13T09:34:50Z)`,
`[TEST] summary: 265 passed, 0 failed`, and `[TEST] exit: PASS`. The M31
startup lines are `module: copied=16 capacity=16 arena=488768/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0x...`,
`kpti: kernel CR3=0x7f000 entry_text=[0x...,0x...) idt=0x...`,
`pcid: supported=... enabled=... kernel_pcid=0 ...`,
`module-key: keyring capacity=8 trusted=1 revoked=0 provisions=1 rotations=0
revocations=0 verifications=0 failures=0` before module loading,
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`kmod: active=1/8 loads=1 ... signatures_verified=1 signature_failures=0`,
the same keyring line with `verifications=1` after the load,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`, and
`livepatch: sites=0 applied=0 capacity=4 text=0x...`. The KVM logs report the
supported `vmx:` line and execute the three guests; the TCG logs report the
unsupported line and exercise the clean `-ENODEV` path. All four logs contain
266 `[TEST] ... PASS` lines (265 tests plus the exit line) and no FAIL lines.
The M31 diagnostics are:
`m31: key provisioning trusted=2 revoked=0 duplicates=2 invalid=3`,
`m31: multi-key verification key1=1 key2=2 unknown=denied verified=27`,
`m31: tampered key-2 module denied payload=1 signature=1`,
`m31: key rotation current=1 next=2 trusted=1 revoked=1 old=denied`,
`m31: key revocation trusted=0 revoked=2 reuse=denied`, and
`m31: syscall table unchanged count=71 abi=71 keyring=8`. The final keyring
report is identical in all four logs:
`module-key: keyring capacity=8 trusted=0 revoked=2 provisions=2 rotations=1
revocations=1 verifications=28 failures=10`. The final rotation reports are
`stack: canary rotations=4769 seeds=92 retires=47 syscall_entry=2070
syscall_exit=2029 irq_entry=313 irq_exit=311 initial=43 test=3 failures=0`
(BIOS/TCG), `rotations=4771 ... irq_entry=314 irq_exit=312` (UEFI/TCG),
`rotations=4737 ... syscall_exit=2030 irq_entry=297 irq_exit=294` (BIOS/KVM),
and the same 4,737 report on UEFI/KVM. The final KPTI line is
`kpti: roots created=65 destroyed=65 supervisor_pages=15210 user_pages=154
user_entries=2383 user_returns=2383` on BIOS/TCG and
`... entries=2384 returns=2384` on UEFI/TCG, or
`roots created=66 destroyed=66 supervisor_pages=15444 user_pages=155` with
`entries=2367 returns=2367` on both KVM boots. The final
PCID line is `pcid: supported=yes enabled=yes kernel_pcid=0 active=0
allocations=53 releases=53 invalidations=55` on both KVM boots and all zeros
on both TCG boots. The final CET line is
`cet: maps=3 pages=11 forks=1 ss_faults=1 user_cp=6 ret=1 iret=1 endbr=1
other=3` in all four logs. The four runtime bases are distinct:
`0xffffffffc1ea7000`, `0xffffffffc1d18000`, `0xffffffffd8f47000`, and
`0xffffffff8540d000`.

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `09:35:05Z` | 265 PASS lines, no FAIL, QEMU exit 35, structured page-fault flags including `shadow_stack=0`, final keyring/rotation/CET/KPTI/PCID counters, relocated RIP/stack, resolved trace | [`m31-panic-bios-tcg.log`](../evidence/stage1/m31-panic-bios-tcg.log) | `9c4f1ab1fede26535256a73b13c62cba51efa4700545fa78f29aab8c67284656` |
| Deliberate kernel canary corruption | `09:35:19Z` | 265 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffff85433934 failures=1)`, resolved trace through `m23_canary_overflow_probe` | [`m31-canary-bios-tcg.log`](../evidence/stage1/m31-canary-bios-tcg.log) | `21cf7f085c19ed9af17ab1d217439313da0d9bc3bffad6319f0beefe8fd0bc4a` |
| Deliberate module canary corruption | `09:35:34Z` | 265 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffffc3113276 module=m12sample failures=1)`, `kmod_guard_invoke`/`kmod_call` trace | [`m31-canary-module-bios-tcg.log`](../evidence/stage1/m31-canary-module-bios-tcg.log) | `04b31235083def66e278b18b461ca7a4023454d1e2832fbaae969ac8eb1de6c4` |
| Release persistence boot 1 | `09:35:49Z` | timeout 124 expected, CET/PCID fallback reports, boot-anchor keyring with `verifications=0` then `verifications=1`, formats `vda`, `persistent counter=1`, audit boot 1 records 3, fsck clean, signed sample module loaded with 25 relocations/10 exports, `signatures_verified=1 signature_failures=0`, runtime base `0xffffffffe7611000`, 2,034 rotations, lockdown `NONE`, both TLS stack lines, ABI 71 | [`m31-release-boot1.log`](../evidence/stage1/m31-release-boot1.log) | `e969b8d9fc3c2cb080da8ddac469e0b00174b091b34f10367eceee64400a52bd` |
| Release persistence boot 2 | `09:35:49Z` | same virtio-blk image, timeout 124 expected, boot-anchor keyring with one verification, `persistent counter=2`, audit boot 2 records 3, fsck clean, signed sample module loaded, `signatures_verified=1 signature_failures=0`, runtime base `0xffffffffb387e000`, 2,036 rotations, lockdown `NONE`, both TLS stack lines, ABI 71 | [`m31-release-boot2.log`](../evidence/stage1/m31-release-boot2.log) | `76efad7dfabf76b0720cd12d1279238fbcec98cb8ff28adf3b26888ddaf47cea` |
| Boot lockdown gate | `09:35:49Z` | timeout 124 expected, generated `cmdline: m4 lockdown=integrity`, runtime base `0xffffffffed465000`, boot-anchor keyring with `verifications=0`, module load denied by lockdown before signature verification, audit boot 1 records 5, fresh KFS counter 1, 2,034 rotations, CET fallback line present | [`m31-lockdown.log`](../evidence/stage1/m31-lockdown.log) | `cb74bc114ab5d1719721e7a333edbff9ac0653f95c952b77a32ad7b737bb0eaa` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, build banner, KPTI/PCID/CET boot lines, relocated-PIE boot line, keyring summary and boot-anchor slot, signature policy, verified module load, `signatures_verified=1`, rotation report, and idle banner with `RSA-2048/SHA-256 module signatures and key provisioning/rotation/revocation enforced` | [`m31-framebuffer.png`](../evidence/stage1/m31-framebuffer.png) | `f224023e1fe9c8784a8bf06aa70dfa02ec6e5f59a04a7961f673b4fe84dad8f8` |
| Framebuffer serial | release ISO | build banner, `kpti: kernel CR3=0x7f000 ...`, `cet: ss=no ibt=no ...`, `boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffbe136000`, `module: copied=16`, `arena=488768/2097152`, keyring lines, signature policy, verified module load, KFS counter=1, rotation report, M31 idle banner | [`m31-framebuffer-serial.log`](../evidence/stage1/m31-framebuffer-serial.log) | `dae699c31c853b1d90fa8dbaa2a3d29757c03e9e2ccdc5238083b0050772f79b` |

The release image after boot 2 is 16,777,216 bytes with SHA-256
`e5419073803ba3c70b5dc486123fa929e66c597de54f9216a4bc12f16c1c83a9`; the
lockdown images were ephemeral and are not retained. The M31 self-test ELF is
14,555,976 bytes, SHA-256
`7f0268c50a80d2bb764704a5c53bc56d81692d6cceb61ea5b49083c109719f74`;
the self-test ISO is 19,388,416 bytes, SHA-256
`8c509576e7753659e6dd8571e928dd459e95cd94be78a294f9026ca471cd2440`;
the release ELF is 12,871,424 bytes, SHA-256
`6e0e7a6db9f74c93d66a09c460d6f3b5d6cd3c45636405a0ca97aa39afc24b34`;
the release ISO is 17,702,912 bytes, SHA-256
`e9809f04e0d5cb8c55674cb7e50de3fa3a57b29a8d1d502a4c78434b66e4452c`;
and the lockdown ISO is 17,702,912 bytes, SHA-256
`09606a04f72affe99ddcabf76d25f4e35ec11b59c5627a182880e6ff88e8223a`.
The M30 matrix remains recorded at 259/259 with its evidence unchanged.

## Recorded M30 matrix

Self-test build: `m30-dev (2026-11-12T17:58:52Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35 -accel tcg,thread=single -cpu max`; KVM used
`-M q35,kernel-irqchip=split -accel kvm -cpu host` so VT-d interrupt remapping
works and VMX/PCID are exposed. The harness injected `sendkey a` after
`m8: input waiting`, removed and re-added `hot0` at the hotplug request points,
injected the two AER errors at the AER request points, and started
`tools/m11-peer.py` on host TCP 39001, UDP 39002, and DNS 39003. M30 adds no
Limine module and no harness injection; the sixteen modules are unchanged and
`/bin/m30test` is already inside the initramfs. BIOS/TCG, BIOS/KVM, and
UEFI/KVM used `TIMEOUT=300`; UEFI/TCG used `TIMEOUT=900` because the
firmware-plus-TCG run is slow. All four boots used one frozen ISO. No `make`
invocation ran between the four boots and the hash capture.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 259/259 | [`m30-bios-tcg.log`](../evidence/stage1/m30-bios-tcg.log) | `c8854a83334e4773b33ead091f5147e52737ee75c408ee7132c60ae27085e733` |
| UEFI64 | TCG | PASS, 259/259 | [`m30-uefi-tcg.log`](../evidence/stage1/m30-uefi-tcg.log) | `776149c71ef4bd1153b7da86fb457916a766e497677e0c942fe2b23f242f9e7a` |
| BIOS | KVM | PASS, 259/259 | [`m30-bios-kvm.log`](../evidence/stage1/m30-bios-kvm.log) | `8b48ecdba2eacf242b61946cb77a792001ceb0d43917df40179ac95575c7fc3e` |
| UEFI64 | KVM | PASS, 259/259 | [`m30-uefi-kvm.log`](../evidence/stage1/m30-uefi-kvm.log) | `83a1931c8483b6e1fc7db16cabe95636962c070654d713dfcf5a26c89d698ea4` |

The logs report `[INFO] kernel: M30 build m30-dev (2026-11-12T17:58:52Z)`,
`[TEST] summary: 259 passed, 0 failed`, and `[TEST] exit: PASS`. The M30
startup lines are `module: copied=16 capacity=16 arena=486208/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0x...`,
`kpti: kernel CR3=0x7f000 entry_text=[0x...,0x...) idt=0x...`,
`pcid: supported=... enabled=... kernel_pcid=0 ...`,
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`, and
`livepatch: sites=0 applied=0 capacity=4 text=0x...`. The KVM logs report the
supported `vmx:` line and execute the three guests; the TCG logs report the
unsupported line and exercise the clean `-ENODEV` path. All four logs contain
260 `[TEST] ... PASS` lines (259 tests plus the exit line) and no FAIL lines.
The M30 diagnostics are:
`m30: safe rotation probe changed=1 bound=1 restored=1 low-byte=0`,
`m30: ring-3 syscall rotation entries=9 exits=8 initial=1 status=0`,
`m30: ring-3 IRQ rotation entries=27 exits=27 status=0` (BIOS/TCG),
`entries=41 exits=41` (UEFI/TCG), and `entries=10 exits=10` in both KVM cells,
`m30: thread canary lifecycle seeds=2 retires=2 distinct=1`, and
`m30: syscall table unchanged count=71 abi=71 rotation_reasons=7`. The final
rotation reports are `stack: canary rotations=4789 seeds=92 retires=47
syscall_entry=2070 syscall_exit=2029 irq_entry=323 irq_exit=321 initial=43
test=3 failures=0` (BIOS/TCG), `rotations=4819 ... irq_entry=338 irq_exit=336`
(UEFI/TCG), `rotations=4741 ... syscall_exit=2030 irq_entry=299 irq_exit=296`
(BIOS/KVM), and `rotations=4739 ... syscall_exit=2030 irq_entry=298
irq_exit=295` (UEFI/KVM). The final KPTI line is
`kpti: roots created=65 destroyed=65 supervisor_pages=15210 user_pages=154
user_entries=2393 user_returns=2393` on BIOS/TCG and
`... entries=2408 returns=2408` on UEFI/TCG, or
`roots created=66 destroyed=66 supervisor_pages=15444 user_pages=155` with
`entries=2369 returns=2369` on BIOS/KVM and `2368/2368` on UEFI/KVM. The final
PCID line is `pcid: supported=yes enabled=yes kernel_pcid=0 active=0
allocations=53 releases=53 invalidations=55` on both KVM boots and all zeros
on both TCG boots. The final CET line is
`cet: maps=3 pages=11 forks=1 ss_faults=1 user_cp=6 ret=1 iret=1 endbr=1
other=3` in all four logs. The four runtime bases are distinct:
`0xffffffffce059000`, `0xffffffffcb6da000`, `0xffffffffbe948000`, and
`0xffffffffd8405000`.

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `18:06:07Z` | 259 PASS lines, no FAIL, QEMU exit 35, structured page-fault flags including `shadow_stack=0`, final rotation/CET/KPTI/PCID counters, relocated RIP/stack, resolved trace | [`m30-panic-bios-tcg.log`](../evidence/stage1/m30-panic-bios-tcg.log) | `1b722ad78111a403c2a41af32b4c9c8484efa493b384016e90311f2883e02318` |
| Deliberate kernel canary corruption | `18:07:56Z` | 259 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffff83ad2b34 failures=1)`, resolved trace through `m23_canary_overflow_probe` | [`m30-canary-bios-tcg.log`](../evidence/stage1/m30-canary-bios-tcg.log) | `01e15634d78736c3bad1d7ff8c0b791bd363d08d3a74c07bdc4586262383365f` |
| Deliberate module canary corruption | `18:09:39Z` | 259 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffffb7459276 module=m12sample failures=1)`, `kmod_guard_invoke`/`kmod_call` trace | [`m30-canary-module-bios-tcg.log`](../evidence/stage1/m30-canary-module-bios-tcg.log) | `a5d59b345f326ba0d8ff81d06742f174fb5003522a5664902080a28eeaac9299` |
| Release persistence boot 1 | `18:11:21Z` | timeout 124 expected, CET/PCID fallback reports, formats `vda`, `persistent counter=1`, audit boot 1 records 3, fsck clean, signed sample module loaded with 25 relocations/10 exports, `signatures_verified=1 signature_failures=0`, runtime base `0xffffffff9f2e3000`, 2,034 rotations, lockdown `NONE`, both TLS stack lines, ABI 71 | [`m30-release-boot1.log`](../evidence/stage1/m30-release-boot1.log) | `d0b0addf4e0c340e73c2e0e267971c35a3ef902db54560364bc9682f9b7c79d4` |
| Release persistence boot 2 | `18:11:21Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, audit boot 2 records 3, fsck clean, signed sample module loaded, `signatures_verified=1 signature_failures=0`, runtime base `0xffffffff97db5000`, 2,036 rotations, lockdown `NONE`, both TLS stack lines, ABI 71 | [`m30-release-boot2.log`](../evidence/stage1/m30-release-boot2.log) | `62745395f84c01969f90d5f4208fa19efadb0d1bd85d48392dd5e90d51975214` |
| Boot lockdown gate | `18:11:21Z` | timeout 124 expected, generated `cmdline: m4 lockdown=integrity`, runtime base `0xffffffffcd155000`, module load denied by lockdown before signature verification, audit boot 1 records 5, fresh KFS counter 1, 2,036 rotations, CET fallback line present | [`m30-lockdown.log`](../evidence/stage1/m30-lockdown.log) | `fa6fecaf2c6e814d31e2d816fcdcd9f4e6e43e56a9c5f85de075f0ad0a4e7984` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, build banner, KPTI/PCID/CET boot lines, relocated-PIE boot line, signature policy, verified module load, `signatures_verified=1`, rotation report, and idle banner with `TLS stack canaries with per-CPU/per-thread guards, per-transition rotation, and userland instrumentation active` | [`m30-framebuffer.png`](../evidence/stage1/m30-framebuffer.png) | `11cb04c84f8859946b88b13a9a6ff5b3f23b922c451b4dc4d6ada856224219f7` |
| Framebuffer serial | release ISO | build banner, `kpti: kernel CR3=0x7f000 ...`, `cet: ss=no ibt=no ...`, `boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffc798c000`, `module: copied=16`, `arena=486208/2097152`, signature policy, verified module load, KFS counter=1, rotation report, M30 idle banner | [`m30-framebuffer-serial.log`](../evidence/stage1/m30-framebuffer-serial.log) | `f1745048e79591fbd3d074799b9d0250ec2ce26dd7d4d59615750600f411f993` |

The release image after boot 2 is 16,777,216 bytes with SHA-256
`e5419073803ba3c70b5dc486123fa929e66c597de54f9216a4bc12f16c1c83a9`; the
lockdown images were ephemeral and are not retained. The M30 self-test ELF is
14,406,280 bytes, SHA-256
`73585cadbb2d7d9f3f956c218c1b07665b297e2cc357a775cdab6774d8d4d27e`;
the self-test ISO is 19,234,816 bytes, SHA-256
`925aec29461c9f0b2085f5464a25b468a94a2758257202471f84706a750fc2c3`;
the release ELF is 12,838,528 bytes, SHA-256
`8309f5c3bc94eb4d3c7054c33e633ef75b5e36491b183fe616a2c5066831406d`;
the release ISO is 17,666,048 bytes, SHA-256
`d2bdabb1f5a9e06dfb6bf3bdc9581375e95f6504ddf8e26c81cd7ab1039b0e71`;
and the lockdown ISO is 17,666,048 bytes, SHA-256
`f48bc1604c9e0346a0efd89368f491f5616c68df5048b71f258905c96ac59ebf`.
The M29 matrix remains recorded at 254/254 with its evidence unchanged.

## Recorded M29 matrix

Self-test build: `m29-dev (2026-11-11T17:49:56Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35 -accel tcg,thread=single -cpu max`; KVM used
`-M q35,kernel-irqchip=split -accel kvm -cpu host` so VT-d interrupt remapping
works and VMX/PCID are exposed. The harness injected `sendkey a` after
`m8: input waiting`, removed and re-added `hot0` at the hotplug request points,
injected the two AER errors at the AER request points, and started
`tools/m11-peer.py` on host TCP 39001, UDP 39002, and DNS 39003. M29 adds no
Limine module and no harness injection; the sixteen modules are unchanged and
`/bin/m29test` is already inside the initramfs. BIOS/TCG, BIOS/KVM, and
UEFI/KVM used `TIMEOUT=300`; UEFI/TCG used `TIMEOUT=900` because the
firmware-plus-TCG run is slow. All four boots used one frozen ISO. No `make`
invocation ran between the four boots and the hash capture.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 254/254 | [`m29-bios-tcg.log`](../evidence/stage1/m29-bios-tcg.log) | `513017eb0b57edae0d1d3e7758c9020848fcc960c73c8f94b38a9ae7b1db9791` |
| UEFI64 | TCG | PASS, 254/254 | [`m29-uefi-tcg.log`](../evidence/stage1/m29-uefi-tcg.log) | `164e7af8acbeaa302ecd9f50a85f83875e9bcbdfca528b6412c7f5787bf3b4bf` |
| BIOS | KVM | PASS, 254/254 | [`m29-bios-kvm.log`](../evidence/stage1/m29-bios-kvm.log) | `92ec1ad889f085b1a11614368fc61677c95e5c76ed867556794c9a17fe6a4052` |
| UEFI64 | KVM | PASS, 254/254 | [`m29-uefi-kvm.log`](../evidence/stage1/m29-uefi-kvm.log) | `8ad9f3051f3322a893a145de1441c74dc97bf84d142548f541e9879579ebfa6d` |

The logs report `[INFO] kernel: M29 build m29-dev (2026-11-11T17:49:56Z)`,
`[TEST] summary: 254 passed, 0 failed`, and `[TEST] exit: PASS`. The M29
startup lines are `module: copied=16 capacity=16 arena=467232/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0x...`,
`kpti: kernel CR3=0x7f000 entry_text=[0x...,0x...) idt=0x...`,
`pcid: supported=... enabled=... kernel_pcid=0 ...`,
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`, and
`livepatch: sites=0 applied=0 capacity=4 text=0x...`. The KVM logs report the
supported `vmx:` line and execute the three guests; the TCG logs report the
unsupported line and exercise the clean `-ENODEV` path. All four logs contain
255 `[TEST] ... PASS` lines (254 tests plus the exit line) and no FAIL lines.
The M29 diagnostics are:
`m29: CET CPUID ss=no ibt=no`,
`m29: CET controls cr4=0x3000a0 cet=no ibt=no shstk=no
kernel_shstk=disabled wrss=disabled` on TCG and `cr4=0x3200a0` on KVM,
`m29: #CP decode near-ret/far-iret/endbr/rstorssp/setssbsy accounted`,
`m29: loaded process has no shadow stack (SHSTK unavailable)`,
`m29: shadow-stack mapping primitive base=0x7000000000 pages=4 write=0 dirty=1
nx=1`,
`m29: shadow stack fork deep-copied pages=4 parent_cow=0 child_cow=0
contents=equal`,
`m29: software vector 21 terminated status=149 user_cp_delta=1`,
`m29: user shadow-stack workload active=no status=42 fork_ok=yes cp=0`,
`m29: IBT unavailable; indirect target executed unmarked`, and
`m29: syscall table unchanged count=71 abi=71
shadow_stack_top=0x7000004000`. The final CET line is
`cet: ss=no ibt=no cr4_cet=no kernel_ibt=no user_shstk=no` followed by
`cet: maps=3 pages=11 forks=1 ss_faults=1 user_cp=6 ret=1 iret=1 endbr=1
other=3` in all four logs. The final KPTI line is
`kpti: roots created=63 destroyed=63 supervisor_pages=14742 user_pages=154
user_entries=2353 user_returns=2353` on BIOS/TCG and
`... entries=3675 returns=3675` on UEFI/TCG, or
`roots created=64 destroyed=64 supervisor_pages=14976 user_pages=155` with
`entries=2347 returns=2347` on both KVM boots. The final PCID line is
`pcid: supported=yes enabled=yes kernel_pcid=0 active=0 allocations=51
releases=51 invalidations=53` on both KVM boots and all zeros on both TCG
boots. The four runtime bases are distinct:
`0xffffffffa5469000`, `0xffffffffb9d39000`, `0xfffffffff844b000`, and
`0xffffffffb795d000`.

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `17:56:22Z` | 254 PASS lines, no FAIL, QEMU exit 35, structured page-fault flags including `shadow_stack=0`, CET/KPTI counters, relocated RIP/stack, resolved trace | [`m29-panic-bios-tcg.log`](../evidence/stage1/m29-panic-bios-tcg.log) | `702ef02afbae21226f91c2fa09bce112781ea480a8eec965e2f4d60996571bdd` |
| Deliberate kernel canary corruption | `17:56:26Z` | 254 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffffdfa9c9b4 failures=1)`, resolved trace through `m23_canary_overflow_probe` | [`m29-canary-bios-tcg.log`](../evidence/stage1/m29-canary-bios-tcg.log) | `9d36297f6760db6fbbcf4bb357fdcf7867d6b14bf126ec2c24c60ff9f3083c37` |
| Deliberate module canary corruption | `17:56:29Z` | 254 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffffbf64c276 module=m12sample failures=1)`, `kmod_guard_invoke`/`kmod_call` trace | [`m29-canary-module-bios-tcg.log`](../evidence/stage1/m29-canary-module-bios-tcg.log) | `dbbeae17ea5bc20bac9d570add5bf19c43bd9e2db13859e7ace486ce0abf62b1` |
| Release persistence boot 1 | `17:56:33Z` | timeout 124 expected, CET fallback report, `cet: ss=no ibt=no ... user_shstk=no`, formats `vda`, `persistent counter=1`, audit boot 1 records 3, fsck clean, signed sample module loaded with 25 relocations/10 exports, `signatures_verified=1 signature_failures=0`, runtime base `0xffffffffcf527000`, lockdown `NONE`, both TLS stack lines, ABI 71 | [`m29-release-boot1.log`](../evidence/stage1/m29-release-boot1.log) | `16f09a81d833279e8852f557bdf10676102cce362f61893e2ee6fd2b5f501196` |
| Release persistence boot 2 | `17:56:33Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, audit boot 2 records 3, fsck clean, signed sample module loaded, `signatures_verified=1 signature_failures=0`, runtime base `0xfffffffff8bc4000`, lockdown `NONE`, both TLS stack lines, ABI 71 | [`m29-release-boot2.log`](../evidence/stage1/m29-release-boot2.log) | `b2d96da4ef8489925330afa798f6d7a912305aa852e0b26a9ef67e289da41bb7` |
| Boot lockdown gate | `17:56:33Z` | timeout 124 expected, generated `cmdline: m4 lockdown=integrity`, runtime base `0xffffffffa75f4000`, module load denied by lockdown before signature verification, audit boot 1 records 5, fresh KFS counter 1, CET fallback line present | [`m29-lockdown.log`](../evidence/stage1/m29-lockdown.log) | `f8c6712f0a848eb88a819263dc98d1a8c5f02efd37f5a5c51dd8059de1e1ac62` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, build banner, KPTI/CET boot lines, relocated-PIE boot line, signature policy, verified module load, `signatures_verified=1`, and idle banner with `kernel page-table isolation active`, `PCID/INVPCID tagging active where supported`, and `supervisor CET-IBT and user CET shadow stacks active where supported` | [`m29-framebuffer.png`](../evidence/stage1/m29-framebuffer.png) | `875296d43e981ddb1a70efaa08f4c80e3fdfa11e96b85d1031fbb54768c49e54` |
| Framebuffer serial | release ISO | build banner, `kpti: kernel CR3=0x7f000 ...`, `cet: ss=no ibt=no ...`, `boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffd0035000`, `module: copied=16`, `arena=467232/2097152`, signature policy, verified module load, KFS counter=1, M29 idle banner | [`m29-framebuffer-serial.log`](../evidence/stage1/m29-framebuffer-serial.log) | `0f3630185605622f8fe5822fd02e798a5c9784cbe326055bcb58a9917e8628fa` |

The release image after boot 2 is 16,777,216 bytes with SHA-256
`e5419073803ba3c70b5dc486123fa929e66c597de54f9216a4bc12f16c1c83a9`; the
lockdown images were ephemeral and are not retained. The M29 self-test ELF is
14,304,496 bytes, SHA-256
`d24b9188f87f4f751be0f60d04150b52ade4828081824b23efbd4c4b049eacdd`;
the self-test ISO is 19,113,984 bytes, SHA-256
`df33db6b5881b15257077368a32dc8263b813bf241e86d90fb183bee07239d60`;
the release ELF is 12,830,560 bytes, SHA-256
`ab482560ef777cf5d4c0bfc19f3d2b9e1f869f27e710fc839d4280ab0876fed7`;
the release ISO is 17,639,424 bytes, SHA-256
`7d4b4a3a75708fcb41c16149a1e16781ae382819fbfad06fdae620922abd5190`;
and the lockdown ISO is 17,639,424 bytes, SHA-256
`7bf5fceb2f6356487c05a07ad87c398c4deaaa1f067ed3d948139a555f410e5d`.
The M28 matrix remains recorded at 245/245 with its evidence unchanged.

## Recorded M28 matrix

Self-test build: `m28-dev (2026-11-11T13:20:22Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35 -accel tcg,thread=single -cpu max`; KVM used
`-M q35,kernel-irqchip=split -accel kvm -cpu host` so VT-d interrupt remapping
works and VMX/PCID are exposed. The harness injected `sendkey a` after
`m8: input waiting`, removed and re-added `hot0` at the hotplug request points,
injected the two AER errors at the AER request points, and started
`tools/m11-peer.py` on host TCP 39001, UDP 39002, and DNS 39003. M28 adds no
Limine module and no harness injection; the sixteen modules are unchanged.
BIOS/TCG, BIOS/KVM, and UEFI/KVM used `TIMEOUT=300`; UEFI/TCG used `TIMEOUT=900`
because the firmware-plus-TCG run is slow. All four boots used one frozen ISO.
No `make` invocation ran between the four boots and the hash capture.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 245/245 | [`m28-bios-tcg.log`](../evidence/stage1/m28-bios-tcg.log) | `13a006d55b39830118416f74ee8e6bafc85eb3d08837fc88a53e63f88c61b579` |
| UEFI64 | TCG | PASS, 245/245 | [`m28-uefi-tcg.log`](../evidence/stage1/m28-uefi-tcg.log) | `842708b6738b95f6d6650b296de3986553998308397363fcfb8f7cffe20120fc` |
| BIOS | KVM | PASS, 245/245 | [`m28-bios-kvm.log`](../evidence/stage1/m28-bios-kvm.log) | `dbff407a153d5dfacd09c47247f4f1d718429c9ee0513f0bc5ab391053384c5d` |
| UEFI64 | KVM | PASS, 245/245 | [`m28-uefi-kvm.log`](../evidence/stage1/m28-uefi-kvm.log) | `e2dbeb708701b519782eb5f1c5c1814a4f3ccec3fa2e14565c96cb9377e5279b` |

The logs report `[INFO] kernel: M28 build m28-dev (2026-11-11T13:20:22Z)`,
`[TEST] summary: 245 passed, 0 failed`, and `[TEST] exit: PASS`. The M28
startup lines are `module: copied=16 capacity=16 arena=446096/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0x...`,
`kpti: kernel CR3=0x7f000 entry_text=[0x...,0x...) idt=0x...`,
`pcid: supported=... enabled=... kernel_pcid=0 ...`,
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`, and
`livepatch: sites=0 applied=0 capacity=4 text=0x...`. The KVM logs report the
supported `vmx:` line and execute the three guests; the TCG logs report the
unsupported line and exercise the clean `-ENODEV` path. All four logs contain
246 `[TEST] ... PASS` lines (245 tests plus the exit line) and no FAIL lines.
The M28 diagnostics are:
`m28: PCID feature gating pcid=yes invpcid=yes supported=yes enabled=yes
cr4_pcide=yes kernel_pcid=0 cpus=4` (all `no` on TCG),
`m28: PCID allocation first=1 second=2 realloc=1 active=0 allocations=3
releases=3 invalidations=3` (TCG `fallback supported=no alloc=0 active=0`),
`m28: PCID CR3 root=0x123456000 pcid=291 user_cr3=0x123456123 supported=yes
tagged=yes`,
`m28: PCID transitions pcid=1 user_cr3=0x57001 entries=89 returns=89
allocations=3 releases=3 invalidations=3` (TCG `pcid=0 user_cr3=0x57000`
with zero counters),
`m28: PCID invalidation supported=yes single_context=yes stale_flush=yes
active=0 invalidations=4` (TCG `supported=no single_context=fallback`), and
`m28: syscall table unchanged count=71 abi=71 pcid=1` (`pcid=0` on TCG). The
final KPTI line is
`kpti: roots created=56 destroyed=56 supervisor_pages=13104 user_pages=145
user_entries=2345 user_returns=2345` on BIOS/TCG and
`... entries=2346 returns=2346` on UEFI/TCG, or
`roots created=57 destroyed=57 supervisor_pages=13338 user_pages=146` with
`entries=2341 returns=2341` on BIOS/KVM and `2339/2339` on UEFI/KVM. The final
PCID line is
`pcid: supported=yes enabled=yes kernel_pcid=0 active=0 allocations=47
releases=47 invalidations=49` on both KVM boots and all zeros on both TCG
boots. The four runtime bases are distinct:
`0xffffffffc3dd5000`, `0xffffffff93d4f000`, `0xffffffffd8024000`, and
`0xffffffffce51c000`.

The peer migration logs are retained as `m28-peer-bios-tcg.log` (582 bytes),
`m28-peer-bios-kvm.log` (627 bytes), `m28-peer-uefi-tcg.log` (582 bytes), and
`m28-peer-uefi-kvm.log` (627 bytes). Their hashes are
`dae0dd6ccfe630eb18f24b8dbe55a9d47725d6ee0d6b1e67fa302e08ecfac4a0`,
`aa0f4a8c4cd90ae437a4665bd8f2b6f8e65295d58bf2be21e48936d161755abd`,
`f058b86e25bc4d120d6ec2a8bd3260b2433efc25b0726e4d1119d5b71d474809`, and
`9cdd4b4a33350810b0a0080cd079ba7ffdb3a52dcff8c117a3a1a9dd33d6a4ca`.

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `13:29:21Z` | 245 PASS lines, no FAIL, QEMU exit 35, CR2 `0xffffffff7ffff000`, PCID/KPTI counters, relocated RIP/stack, resolved trace | [`m28-panic-bios-tcg.log`](../evidence/stage1/m28-panic-bios-tcg.log) | `d5427e5cc92c4bc0cee27584b370599c55a2bf310cabe79fe5623a257623feef` |
| Deliberate kernel canary corruption | `13:29:21Z` | 245 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffffa47a7d94 failures=1)`, resolved trace | [`m28-canary-bios-tcg.log`](../evidence/stage1/m28-canary-bios-tcg.log) | `ddb83970daa5bd7644706116385ecd19fddcb9c7be07c799d5a2caf8776f775b` |
| Deliberate module canary corruption | `13:29:57Z` | 245 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffffa8568252 module=m12sample failures=1)`, `kmod_guard_invoke`/`kmod_call` trace | [`m28-canary-module-bios-tcg.log`](../evidence/stage1/m28-canary-module-bios-tcg.log) | `cefe6de2c70f3974251544bcbbd510ed344f5c6fa03e65b3669313693ec0de5b` |
| Release persistence boot 1 | `13:29:56Z` | timeout 124 expected, PCID diagnostics and untagged fallback, formats `vda`, `persistent counter=1`, audit boot 1 records 3, fsck clean, signed sample module loaded with 25 relocations/10 exports, `signatures_verified=1 signature_failures=0`, runtime base `0xffffffffbc97b000`, lockdown `NONE`, both TLS stack lines, ABI 71 | [`m28-release-boot1.log`](../evidence/stage1/m28-release-boot1.log) | `800133820d9eea0a5f9d5cd622b8609bfcd7d04ac8af024211014f1984586f07` |
| Release persistence boot 2 | `13:29:56Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, audit boot 2 records 3, fsck clean, signed sample module loaded, `signatures_verified=1 signature_failures=0`, runtime base `0xffffffff9dd7d000`, lockdown `NONE`, both TLS stack lines, ABI 71 | [`m28-release-boot2.log`](../evidence/stage1/m28-release-boot2.log) | `50fe39194e6f61fb9d6b3f8eb219f481b84804b53a49e77f4ffc514d71932267` |
| Boot lockdown gate | `13:29:56Z` | timeout 124 expected, generated `cmdline: m4 lockdown=integrity`, runtime base `0xffffffff91ac9000`, module load denied by lockdown before signature verification, audit boot 1 records 5, fresh KFS counter 1 | [`m28-lockdown.log`](../evidence/stage1/m28-lockdown.log) | `54719803fea1a6c458018388af5c8a328fb7f5d0f51fe858104f37f590ab8ef4` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, build banner, KPTI/PCID boot lines, relocated-PIE boot line, signature policy, verified module load, `signatures_verified=1`, and idle banner with `kernel page-table isolation active` and `PCID/INVPCID tagging active where supported` | [`m28-framebuffer.png`](../evidence/stage1/m28-framebuffer.png) | `c78a014fb42d3afecd31f60f86183dad4251321c849ca5a92c826ed6d26e57a5` |
| Framebuffer serial | release ISO | build banner, `kpti: kernel CR3=0x7f000 ...`, `pcid: supported=no enabled=no ...`, `boot: relocatable PIE link_base=0x0 runtime_base=0xffffffffbe5b3000`, `module: copied=16`, signature policy, verified module load, KFS counter=1, M28 idle banner | [`m28-framebuffer-serial.log`](../evidence/stage1/m28-framebuffer-serial.log) | `94f24f490ec56ec404355ec7102fd21bfb1cc8aa83f96424b4a4ca32e7b6ccad` |

The release image after boot 2 is 16,777,216 bytes with SHA-256
`e5419073803ba3c70b5dc486123fa929e66c597de54f9216a4bc12f16c1c83a9`; the
lockdown image is 16,777,216 bytes with SHA-256
`a87706232b93e20537c358750b98362f113341e3dab52442f43baf751eef84db`.
The M28 self-test ELF is 14,151,192 bytes, SHA-256
`bffca3601473b79464aa79361960cb2f0590d670a82cc8c0f140e5686856e1e2`;
the self-test ISO is 18,939,904 bytes, SHA-256
`5a1521caeec350991ddfa76691cb3c13ce70ff785546df4026ea3ceaa9c1e679`;
the release ELF is 12,804,240 bytes, SHA-256
`7c191f3df9e57e434181019e1b3966c2e0048697e5dc9fcd472839c6e784b3ba`;
and the release ISO is 17,594,368 bytes, SHA-256
`cb01c60dafbc55992291b926725497af0e9549b4ef5bb87f4ac525c4c897f8e7`.
The M27 matrix remains recorded at 239/239 with its evidence unchanged.

## Recorded M27 matrix

Self-test build: `m27-dev (2026-11-11T11:24:35Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35 -accel tcg,thread=single -cpu max`; KVM used
`-M q35,kernel-irqchip=split -accel kvm -cpu host` so VT-d interrupt remapping
works and VMX is exposed. The harness injected `sendkey a` after
`m8: input waiting`, removed and re-added `hot0` at the hotplug request points,
injected the two AER errors at the AER request points, and started
`tools/m11-peer.py` on host TCP 39001, UDP 39002, and DNS 39003. M27 adds no
Limine module and no harness injection; the sixteen modules are unchanged.
BIOS/TCG, BIOS/KVM, and UEFI/KVM used `TIMEOUT=300`; UEFI/TCG used `TIMEOUT=900`
because the firmware-plus-TCG run is slow. All four boots used one frozen ISO.
No `make` invocation ran between the four boots and the hash capture.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 239/239 | [`m27-bios-tcg.log`](../evidence/stage1/m27-bios-tcg.log) | `db7ff1843009bfcd424652784c9d2d10261de599a62dbb182185061d933dd948` |
| UEFI64 | TCG | PASS, 239/239 | [`m27-uefi-tcg.log`](../evidence/stage1/m27-uefi-tcg.log) | `44a60be7c1c6750449325aed883b4f3c90e26eea0970fa5abff5977ef0758dee` |
| BIOS | KVM | PASS, 239/239 | [`m27-bios-kvm.log`](../evidence/stage1/m27-bios-kvm.log) | `74d889d29977695aeaf5b50b3f99c17bd6891b5525c890b55a49a54f1e150936` |
| UEFI64 | KVM | PASS, 239/239 | [`m27-uefi-kvm.log`](../evidence/stage1/m27-uefi-kvm.log) | `64dbaca50d05b4a86cfa1e6fb731e61fad55733429be5b0daf0cae606a3be490` |

The logs report `[INFO] kernel: M27 build m27-dev (2026-11-11T11:24:35Z)`,
`[TEST] summary: 239 passed, 0 failed`, and `[TEST] exit: PASS`. The M27
startup lines are `module: copied=16 capacity=16 arena=446096/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0x...`,
`kpti: kernel CR3=0x7f000 entry_text=[0x...,0x...) idt=0x...`,
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`, and
`livepatch: sites=0 applied=0 capacity=4 text=0x...`. The KVM logs report the
supported `vmx:` line and execute the three guests; the TCG logs report the
unsupported line and exercise the clean `-ENODEV` path. All four logs contain
240 `[TEST] ... PASS` lines (239 tests plus the exit line) and no FAIL lines.
The M27 diagnostics are:
`m27: KPTI entry layout entry_text=0x... pages=1 idt=0x... handlers=256
kernel_cr3=0x...`,
`m27: user root=0x... supervisor_pages=234 user_pages=0 private_tables=1`,
`m27: user/kernel isolation kernel_text=absent rodata=absent data=absent
hhdm=absent us=supervisor`,
`m27: user transitions entries=... returns=... roots_created=3
roots_destroyed=3`,
`m27: HHDM mappings non-global entries=3 offset=0x... user_root_absent=1`,
`m27: syscall table unchanged count=71 abi=71 kpti=1`, and the final
`kpti: roots created=52 destroyed=52 supervisor_pages=12168 user_pages=130
user_entries=... user_returns=...`. The four runtime bases are distinct:
`0xffffffffd705f000`, `0xffffffff84823000`, `0xffffffffcb64a000`, and
`0xffffffffc1e97000`; the entry/return totals are 2,258, 2,252, 2,260, and
2,253 respectively, equal in every log.

The peer migration logs are retained as `m27-peer-bios-tcg.log` (582 bytes),
`m27-peer-bios-kvm.log` (627 bytes), `m27-peer-uefi-tcg.log` (582 bytes), and
`m27-peer-uefi-kvm.log` (537 bytes). Their hashes are
`442ec7d29d0e65fdc037e3b066deb0f1ddd2efaba81992060900d4ccfd93f6f0`,
`8d833da78ad4e7748ff08ca174f4c4d0f1edee13e953ad7aa14140b13adced70`,
`488b01c933333a9a72f65cd624d652808495cd8a2a05b297f2e1398b4cac72d1`, and
`8dd2a1066c38c5c5a949e27b2621a19012f0bad9a9990efee39e96aac4138e7a`.

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `11:34:25Z` | 239 PASS lines, no FAIL, QEMU exit 35, CR2 `0xffffffff7ffff000`, KPTI counters, relocated RIP/stack, resolved trace | [`m27-panic-bios-tcg.log`](../evidence/stage1/m27-panic-bios-tcg.log) | `2b75b15a42601689ffc173b3e3971d749d1aaeb516f678bd4c3b047424465045` |
| Deliberate kernel canary corruption | `11:34:39Z` | 239 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffffe96df794 failures=1)`, resolved trace | [`m27-canary-bios-tcg.log`](../evidence/stage1/m27-canary-bios-tcg.log) | `8d1d9cab820de749bc106f9910e08440dd417d56ee094371aafafc455bdc101a` |
| Deliberate module canary corruption | `11:34:56Z` | 239 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffffea093252 module=m12sample failures=1)`, `kmod_guard_invoke`/`kmod_call` trace | [`m27-canary-module-bios-tcg.log`](../evidence/stage1/m27-canary-module-bios-tcg.log) | `c310525f6e28953a3373aedc45ef3f70d98bf0c75cadc8b745a8d46a4b97ed0c` |
| Release persistence boot 1 | `11:34:15Z` | timeout 124 expected, KPTI active, formats `vda`, `persistent counter=1`, audit boot 1 records 3, fsck clean, signed sample module loaded with 25 relocations/10 exports, `signatures_verified=1 signature_failures=0`, runtime base `0xfffffffff4550000`, lockdown `NONE`, both TLS stack lines, ABI 71 | [`m27-release-boot1.log`](../evidence/stage1/m27-release-boot1.log) | `5f793fd3aae391c1e14f03f108d9865edbcedecba6d557507fccb74bb7a5cb9b` |
| Release persistence boot 2 | `11:34:15Z` | same virtio-blk image, timeout 124 expected, KPTI active, `persistent counter=2`, audit boot 2 records 3, fsck clean, signed sample module loaded, `signatures_verified=1 signature_failures=0`, runtime base `0xffffffffacdd3000`, lockdown `NONE`, both TLS stack lines, ABI 71 | [`m27-release-boot2.log`](../evidence/stage1/m27-release-boot2.log) | `e7dd9bce421cd9e0b708b502999310759469b7439819c5504017dc0908d88d15` |
| Boot lockdown gate | `11:34:15Z` | timeout 124 expected, generated `cmdline: m4 lockdown=integrity`, KPTI active, runtime base `0xffffffffd9fb2000`, module load denied by lockdown before signature verification, audit boot 1 records 5, fresh KFS counter 1 | [`m27-lockdown.log`](../evidence/stage1/m27-lockdown.log) | `25eab626aa668ee1037d9d582fa7debe6341ac18eef8beee14156793e607bef9` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, KPTI boot line, relocated-PIE boot line, signature policy, verified module load, `signatures_verified=1`, and idle banner with `kernel page-table isolation active` | [`m27-framebuffer.png`](../evidence/stage1/m27-framebuffer.png) | `58ab53a8c93ada9df981cf74abc7c63cdc088d32903a3a18c4e5c86a9d58eeba` |
| Framebuffer serial | release ISO | build banner, `kpti: kernel CR3=0x7f000 ...`, `boot: relocatable PIE link_base=0x0 runtime_base=0x...`, `module: copied=16`, signature policy, verified module load, KFS counter=1, M27 idle banner | [`m27-framebuffer-serial.log`](../evidence/stage1/m27-framebuffer-serial.log) | `0f60d2adac3ded46b6361a60684fb4d6b9e2ea3ff7020047e9c7ee2bb5c62e8c` |

The release image after boot 2 is 16,777,216 bytes with SHA-256
`e5419073803ba3c70b5dc486123fa929e66c597de54f9216a4bc12f16c1c83a9`; the
lockdown image is 16,777,216 bytes with SHA-256
`a87706232b93e20537c358750b98362f113341e3dab52442f43baf751eef84db`.
The M27 self-test ELF is 14,097,408 bytes, SHA-256
`8601d9883e26c7872159685dd3622d7b2ce054c89a825c4832162a2cdb29eb8a`;
the self-test ISO is 18,886,656 bytes, SHA-256
`2147e13cd83dca0792bbdfa4fa98e8015bdc1670d5245de75979c33128af1c60`;
the release ELF is 12,789,496 bytes, SHA-256
`1494bdfd96322bc98f00790257617fd882e0c7dd14259dc712b1a0d4887b6577`;
and the release ISO is 17,577,984 bytes, SHA-256
`8c8190b83610fb6c1f329a2f06515604066c5c092217d80083982a9e6503895b`.
The M26 matrix remains recorded at 233/233 with its evidence unchanged.

## Recorded M26 matrix

Self-test build: `m26-dev (2026-11-10T15:00:49Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35 -accel tcg,thread=single -cpu max`; KVM used
`-M q35,kernel-irqchip=split -accel kvm -cpu host` so VT-d interrupt remapping
works and VMX is exposed. The harness injected `sendkey a` after
`m8: input waiting`, removed and re-added `hot0` at the hotplug request points,
injected the two AER errors at the AER request points, and started
`tools/m11-peer.py` on host TCP 39001, UDP 39002, and DNS 39003. M26 adds no
Limine module and no harness injection; the sixteen modules are unchanged.
BIOS/TCG, BIOS/KVM, and UEFI/KVM used `TIMEOUT=300`; UEFI/TCG used `TIMEOUT=900`
because the firmware-plus-TCG run is slow. All four boots used one frozen ISO.
No `make` invocation ran between the four boots and the hash capture.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 233/233 | [`m26-bios-tcg.log`](../evidence/stage1/m26-bios-tcg.log) | `b5d15e35ea6b32c89be1c72e4bb556d9a5bb36bfb58fa881b204221f625d93c3` |
| UEFI64 | TCG | PASS, 233/233 | [`m26-uefi-tcg.log`](../evidence/stage1/m26-uefi-tcg.log) | `5f857d97a32ae981044777d4cfe4183b50d5093dfebb6add1f647a8716f096b8` |
| BIOS | KVM | PASS, 233/233 | [`m26-bios-kvm.log`](../evidence/stage1/m26-bios-kvm.log) | `da0ee0ad248805dd529b08207016c43b484f2bd881bcf3fd54e78bfdf24e861d` |
| UEFI64 | KVM | PASS, 233/233 | [`m26-uefi-kvm.log`](../evidence/stage1/m26-uefi-kvm.log) | `e56a9820a62810ea8731615d81671bd4f7601955e928873502688daa71db102d` |

The logs report `[INFO] kernel: M26 build m26-dev (2026-11-10T15:00:49Z)`,
`[TEST] summary: 233 passed, 0 failed`, and `[TEST] exit: PASS`. The M26
startup lines are `module: copied=16 capacity=16 arena=446096/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8 region=0x...`,
`boot: relocatable PIE link_base=0x0 runtime_base=0x...`,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`, and
`livepatch: sites=0 applied=0 capacity=4 text=0x...`. The KVM logs report the
supported `vmx:` line and execute the three guests; the TCG logs report the
unsupported line and exercise the clean `-ENODEV` path. All four logs contain
234 `[TEST] ... PASS` lines (233 tests plus the exit line) and no FAIL lines.
The M26 diagnostics are:
`m26: kernel ASLR base verified virtual=0x... physical=0x... size=11386896
entry_off=0x8dc70`,
`m26: RELATIVE relocations applied entries=256 first=0x... last=0x...`,
`m26: symbol table rebased symbols=2249 base=0x... kmain=0x...`,
`m26: module arena region=0x... base=0x... kernel=0x... delta=0x... pages=6`,
`m26: HHDM fixed offset=0x... kernel_physical=0x... mirror=1`, and
`m26: syscall table unchanged count=71 abi=71 kaslr=1`. The four runtime
bases are distinct: `0xffffffffaef82000`, `0xffffffffdf6a5000`,
`0xffffffff9f50f000`, and `0xffffffffd3306000`.

The peer migration logs are retained as `m26-peer-bios-tcg.log` (582 bytes),
`m26-peer-bios-kvm.log` (537 bytes), `m26-peer-uefi-tcg.log` (537 bytes), and
`m26-peer-uefi-kvm.log` (537 bytes). Their hashes are
`6b919ac18a105dd90d4e0ce1f8d757686015b15961367fea8620a983bc78cfd0`,
`ba411b5dce9899f9b412e67df6e6e54555761f86541e3cfaa2801f6a4149482c`,
`46f301ec83339fbba4fb3fc416dbf1c2d9a427426c33c6c13e9c666f866f28a7`, and
`9219ec7ad2e465003a4e4187ffc0b9df9a72432610d0113198f34f3a242398be`.

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `15:14:15Z` | 233 PASS lines, no FAIL, QEMU exit 35, CR2 `0xffffffff7ffff000`, relocated RIP/stack, resolved trace | [`m26-panic-bios-tcg.log`](../evidence/stage1/m26-panic-bios-tcg.log) | `8771dc4487a4de1c3affbaa9fabe2f307ece754a727eed20c242e5c9c294b0be` |
| Deliberate kernel canary corruption | `15:16:35Z` | 233 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffffef619314 failures=1)`, resolved trace | [`m26-canary-bios-tcg.log`](../evidence/stage1/m26-canary-bios-tcg.log) | `75f4c4ab953df3f39ad0dc2a66a974476f8378e078d1d83cbdccfa250af06390` |
| Deliberate module canary corruption | `15:19:27Z` | 233 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffffdb9d4252 module=m12sample failures=1)`, `kmod_guard_invoke`/`kmod_call` trace | [`m26-canary-module-bios-tcg.log`](../evidence/stage1/m26-canary-module-bios-tcg.log) | `835278216dff04b72e66e4f7c8780add467d7e9346097dd70b7a96475ca8ef6f` |
| Release persistence boot 1 | `15:22:04Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, audit boot 1 records 3, fsck clean, signed sample module loaded with 25 relocations/10 exports, `signatures_verified=1 signature_failures=0`, runtime base `0xffffffffb3d86000`, lockdown `NONE`, both TLS stack lines, ABI 71 | [`m26-release-boot1.log`](../evidence/stage1/m26-release-boot1.log) | `e432b3fc043a824c28669d81fb7edf1a7ba02408dc72b8b2742e3eaf83b922af` |
| Release persistence boot 2 | `15:22:04Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, audit boot 2 records 3, fsck clean, signed sample module loaded, `signatures_verified=1 signature_failures=0`, runtime base `0xffffffff864d7000`, lockdown `NONE`, both TLS stack lines, ABI 71 | [`m26-release-boot2.log`](../evidence/stage1/m26-release-boot2.log) | `b9e0cdcc5a425feddd2df45dac12da1d9014d6833353c2b9683e0607166274a8` |
| Boot lockdown gate | `15:22:04Z` | timeout 124 expected, generated `cmdline: m4 lockdown=integrity`, runtime base `0xffffffffd3f21000`, module load denied by lockdown before signature verification, audit boot 1 records 5, fresh KFS counter 1 | [`m26-lockdown.log`](../evidence/stage1/m26-lockdown.log) | `52b101c208dd554fa41ccc212c4d92ccbd0efa5ecc0b7060d64a5a4c503f3e0e` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, relocated-PIE boot line, signature policy, verified module load, `signatures_verified=1`, and `RSA-2048/SHA-256 module signatures enforced; live patching ready; tracing ready, idling` banner | [`m26-framebuffer.png`](../evidence/stage1/m26-framebuffer.png) | `567cefb8b4ed0276df3e6072078ca4be4150c1b7a0b4a238fa8e85c2c99b184e` |
| Framebuffer serial | release ISO | build banner, `boot: relocatable PIE link_base=0x0 runtime_base=0x...`, `module: copied=16`, signature policy, verified module load, KFS counter=1, M26 idle banner | [`m26-framebuffer-serial.log`](../evidence/stage1/m26-framebuffer-serial.log) | `8eeae89783d7fb047eac1ca8158b9b90394406c31afb19436810f53c07140911` |

The release image after boot 2 is 16,777,216 bytes with SHA-256
`e5419073803ba3c70b5dc486123fa929e66c597de54f9216a4bc12f16c1c83a9`; the
lockdown image is 16,777,216 bytes with SHA-256
`a87706232b93e20537c358750b98362f113341e3dab52442f43baf751eef84db`.
The M26 self-test ELF is 14,045,104 bytes, SHA-256
`ef0751e58e9f4e9b1ba233b2ff269f9254c0af1173126042b0235c00ef1d6205`;
the self-test ISO is 18,833,408 bytes, SHA-256
`897d5f82756ca5af8c9d70bb2d196e6d64a691390ecb2c900c9203149c729dda`;
the release ELF is 12,772,160 bytes, SHA-256
`42a4af93faf65e2155c0d3aae823f1085bdf388ec7eb71e2d3a3f8348e80f4a2`;
and the release ISO is 17,561,600 bytes, SHA-256
`6f4a16d173cd8e6b94122c367fce2a6e378382a5ab60cde45a63a712b9e1782e`.

## Recorded M25 matrix

Self-test build: `m25-dev (2026-11-09T17:00:28Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35 -accel tcg,thread=single -cpu max`; KVM used
`-M q35,kernel-irqchip=split -accel kvm -cpu host` so VT-d interrupt remapping
works and VMX is exposed. The harness injected `sendkey a` after
`m8: input waiting`, removed and re-added `hot0` at the hotplug request points,
injected the two AER errors at the AER request points, and started
`tools/m11-peer.py` on host TCP 39001, UDP 39002, and DNS 39003. M25 adds no
Limine module and no harness injection; the sixteen modules are unchanged.
BIOS/TCG, BIOS/KVM, and UEFI/KVM used `TIMEOUT=300`; UEFI/TCG used `TIMEOUT=900`
because the firmware-plus-TCG run is slow. All four boots used one frozen ISO.
No `make` invocation ran between the four boots and the hash capture.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 227/227 | [`m25-bios-tcg.log`](../evidence/stage1/m25-bios-tcg.log) | `9191ce92e429b7784eb6b3d660acd2f81d3e9d4e15cec92441311e3af543ddcb` |
| UEFI64 | TCG | PASS, 227/227 | [`m25-uefi-tcg.log`](../evidence/stage1/m25-uefi-tcg.log) | `128e13f22d46fe8e126680b6abcfcf067b9b67c801d6531a17f76eebc8091b03` |
| BIOS | KVM | PASS, 227/227 | [`m25-bios-kvm.log`](../evidence/stage1/m25-bios-kvm.log) | `5dde935d75a26dd5ea21a60d758aad7604105e40fbd0ed22c97e7a9ec4155d85` |
| UEFI64 | KVM | PASS, 227/227 | [`m25-uefi-kvm.log`](../evidence/stage1/m25-uefi-kvm.log) | `6badb050cd672c6b00e98e543bb0789f5b6821a0d4c3ce8173500f18286b4842` |

The logs report `[INFO] kernel: M25 build m25-dev (2026-11-09T17:00:28Z)`,
`[TEST] summary: 227 passed, 0 failed`, and `[TEST] exit: PASS`. The M25
startup lines are `module: copied=16 capacity=16 arena=446064/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8`,
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`, and
`livepatch: sites=0 applied=0 capacity=4
text=0xffffffff80001000-0xffffffff8008c72a`. The KVM logs report the supported
`vmx:` line and execute the three
guests; the TCG logs report the unsupported line and exercise the clean
`-ENODEV` path. All four logs contain 228 `[TEST] ... PASS` lines (227 tests
plus the exit line) and no FAIL lines. The M25 diagnostics are:
`m25: SHA-256 vectors verified empty=1 abc=1 long=1 million-a=1 streaming=1`,
`m25: RSA-2048 PKCS#1 v1.5 SHA-256 known-answer verified key=1`,
`m25: signature trailer verified modules=5 key=1 trailer=320`,
`m25: signature enforcement verified unsigned=denied tampered=denied
malformed=denied verified=15 rejected=4`, and
`m25: syscall table unchanged count=71 abi=71 signatures=mandatory`.

The peer migration logs are retained as `m25-peer-bios-tcg.log`,
`m25-peer-bios-kvm.log`, `m25-peer-uefi-tcg.log`, and `m25-peer-uefi-kvm.log`
(582 bytes each). Their hashes are
`6a9a6d34b28c06e285237b0c960c055ddba6a715a04590da1c775b2fcee89eef`,
`b01460cef5ddf89d49c56831a20a52bf4f7a33bff1277a8c8d2607780d12d90d`,
`35626663642a53c71ccf1d222f26e0a13fab12e88444158300df4422d289cf46`, and
`0a692ae438a7f024afb8a9bb0205a8137a7ec7b7eef649b56c416cc24f01308c`.

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `17:23:12Z` | 227 PASS lines, no FAIL, QEMU exit 35, panic PASS | [`m25-panic-bios-tcg.log`](../evidence/stage1/m25-panic-bios-tcg.log) | `afc0ef9533455926a2739aa1267a48b1054fe4fb2463627224219492a06bec3a` |
| Deliberate kernel canary corruption | `17:23:25Z` | 227 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffff80071384 failures=1)`, resolved trace | [`m25-canary-bios-tcg.log`](../evidence/stage1/m25-canary-bios-tcg.log) | `2a9efc0b81bf84a2bc5d541a36a3a91d4fe29eac58fd07d6176fb66a7e53e62d` |
| Deliberate module canary corruption | `17:23:40Z` | 227 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffffa0001252 module=m12sample failures=1)`, `kmod_guard_invoke`/`kmod_call` trace | [`m25-canary-module-bios-tcg.log`](../evidence/stage1/m25-canary-module-bios-tcg.log) | `8d773abd6b3d21b48bb49b31d962a630e6c91b490d8aeebcf6a02820d77f6720` |
| Release persistence boot 1 | `16:53:51Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, audit boot 1 records 3, fsck clean, signed sample module loaded with 25 relocations/10 exports, `signatures_verified=1 signature_failures=0`, lockdown `NONE`, both TLS stack lines, ABI 71 | [`m25-release-boot1.log`](../evidence/stage1/m25-release-boot1.log) | `6307003b26829ac1360d0dd62e057acbfddc35aa226d07aad08d66566a26aa79` |
| Release persistence boot 2 | `16:53:51Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, audit boot 2 records 3, fsck clean, signed sample module loaded, `signatures_verified=1 signature_failures=0`, lockdown `NONE`, both TLS stack lines, ABI 71 | [`m25-release-boot2.log`](../evidence/stage1/m25-release-boot2.log) | `d3fb2fcb87082b3bdd266523e9dfd37e32525a0748b4c589cabe743ebc818d4e` |
| Unsigned signature gate | release ISO | timeout 124 expected, `module is not signed`, no module load, idle banner | [`m25-gate-unsigned.log`](../evidence/stage1/m25-gate-unsigned.log) | `ed2284a10c6f0c7a7a9001e217ce13e3c4dba28314da1ee903d63d3fbffe6d2c` |
| Tampered signature gate | release ISO | timeout 124 expected, `module signature digest mismatch`, no module load, idle banner | [`m25-gate-tampered.log`](../evidence/stage1/m25-gate-tampered.log) | `4db17df59450675716cb13ef9b91cf871682183a3f6a369c5a1046e50fff78fb` |
| Boot lockdown gate | `16:53:51Z` | timeout 124 expected, generated `cmdline: m4 lockdown=integrity`, module load denied by lockdown before signature verification, audit boot 1 records 5, fresh KFS counter 1 | [`m25-lockdown.log`](../evidence/stage1/m25-lockdown.log) | `373c2d89f909ef2ad3d57c89eac191bc85882022027d742d4f2e567866a9e051` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, signature policy, verified module load, `signatures_verified=1`, and `RSA-2048/SHA-256 module signatures enforced; live patching ready; tracing ready, idling` banner | [`m25-framebuffer.png`](../evidence/stage1/m25-framebuffer.png) | `7cd60e925ee9663fc2336cf6735211a20517113b63dc990fb02cf40ee99e6eee` |
| Framebuffer serial | release ISO | build banner, `module: copied=16`, signature policy, verified module load, KFS counter=1, M25 idle banner | [`m25-framebuffer-serial.log`](../evidence/stage1/m25-framebuffer-serial.log) | `593d24dcd31ffbf04d80dd587eb3c9f80f2bb95005287d7c5e53d22d3108ca9a` |

The release image after boot 2 is 16,777,216 bytes with SHA-256
`e5419073803ba3c70b5dc486123fa929e66c597de54f9216a4bc12f16c1c83a9`; the
lockdown image is 16,777,216 bytes with SHA-256
`a87706232b93e20537c358750b98362f113341e3dab52442f43baf751eef84db`.

## Recorded M24 matrix

Self-test build: `m24-dev (2026-11-09T07:37:13Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35 -accel tcg,thread=single -cpu max`; KVM used
`-M q35,kernel-irqchip=split -accel kvm -cpu host` so VT-d interrupt remapping
works and VMX is exposed. The harness injected `sendkey a` after
`m8: input waiting`, removed and re-added `hot0` at the hotplug request points,
injected the two AER errors at the AER request points, and started
`tools/m11-peer.py` on host TCP 39001, UDP 39002, and DNS 39003. M24 adds no
Limine module and no harness injection; the sixteen modules are unchanged.
BIOS/TCG, BIOS/KVM, and UEFI/KVM used `TIMEOUT=300`; UEFI/TCG used `TIMEOUT=900`
because the firmware-plus-TCG run is slow. All four boots used one frozen ISO.
No `make` invocation ran between the four boots and the hash capture.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 222/222 | [`m24-bios-tcg.log`](../evidence/stage1/m24-bios-tcg.log) | `5bdd855378470b1e212f861449bd317486c45de8612e5ffa88618440a7bc9b6a` |
| UEFI64 | TCG | PASS, 222/222 | [`m24-uefi-tcg.log`](../evidence/stage1/m24-uefi-tcg.log) | `feb3a7a1cb3ad2632c93b47f6a89e3f5cb230dc257427926f393775d1ced09ae` |
| BIOS | KVM | PASS, 222/222 | [`m24-bios-kvm.log`](../evidence/stage1/m24-bios-kvm.log) | `a0fc1ccae303a560cb76f068446babb56851142f7f8d20b5d11ca9f49a6f117f` |
| UEFI64 | KVM | PASS, 222/222 | [`m24-uefi-kvm.log`](../evidence/stage1/m24-uefi-kvm.log) | `ae5d5e0b317ff52d58db0ecacddc922b4f35cecf39d0a70d60b0fd8e07f8e522` |

The logs report `[INFO] kernel: M24 build m24-dev (2026-11-09T07:37:13Z)`,
`[TEST] summary: 222 passed, 0 failed`, and `[TEST] exit: PASS`. The M24
startup lines are `module: copied=16 capacity=16 arena=444464/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`,
`stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`, and
`livepatch: sites=0 applied=0 capacity=4
text=0xffffffff80001000-0xffffffff8008977a`. The KVM logs report the
supported `vmx:` line and execute the three guests; the TCG logs report the
unsupported line and exercise the clean `-ENODEV` path. All four logs contain
223 `[TEST] ... PASS` lines (222 tests plus the exit line) and no FAIL lines.
The M24 diagnostics are:
`m24: per-CPU stack guards verified cpus=4 bsp=0 legacy-guard=matches`,
`m24: per-task stack canaries verified distinct=1 bound=1
active=0x51be4ac25f1d3000`,
`m24: module stack guard verified module=m12sample match=1 fs-instrumented=1`,
`m24: syscall table unchanged count=71 abi=71`, and
`m24: ring-3 stack canary probe pid=30 exit=0 guard=seeded forks=2 exits=3`.

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `07:53:21Z` | 222 PASS lines, no FAIL, QEMU exit 35, panic PASS | [`m24-panic-bios-tcg.log`](../evidence/stage1/m24-panic-bios-tcg.log) | `ed9fff2007b4b773f413c5d58682533bc91286d7d77d03535fe2fc74b1aa4049` |
| Deliberate kernel canary corruption | `07:54:56Z` | 222 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffff80070284 failures=1)`, resolved trace | [`m24-canary-bios-tcg.log`](../evidence/stage1/m24-canary-bios-tcg.log) | `e354cd549011db55be3c167a817914b08a98555523e7940e5d1ea28f3fd22098` |
| Deliberate module canary corruption | `07:56:41Z` | 222 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffffa0001252 module=m12sample failures=1)`, `kmod_guard_invoke`/`kmod_call` trace | [`m24-canary-module-bios-tcg.log`](../evidence/stage1/m24-canary-module-bios-tcg.log) | `dac36dc93e78532c383d3bc6d2bacefff883a2d1a22ce34ffdc51a879bad0300` |
| Release persistence boot 1 | `07:44:21Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, audit boot 1 records 3, fsck clean, sample module loaded with 25 relocations/10 exports, lockdown `NONE`, zero rotations/retired, both TLS stack lines, ABI 71 | [`m24-release-boot1.log`](../evidence/stage1/m24-release-boot1.log) | `944229724576ee4d1555052bcc9c634929807ece42d97574dd7359e126ca2289` |
| Release persistence boot 2 | `07:44:21Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, audit boot 2 records 3, fsck clean, sample module loaded, lockdown `NONE`, zero rotations/retired, both TLS stack lines, ABI 71 | [`m24-release-boot2.log`](../evidence/stage1/m24-release-boot2.log) | `3a065e535636c66197c82ec4ff098ae605873cd3e9211b203ce2ad8dcec1bb4f` |
| Boot lockdown gate | `07:44:21Z` | timeout 124 expected, generated `cmdline: m4 lockdown=integrity`, module load denied, audit boot 1 records 5, fresh KFS counter 1, both TLS stack lines | [`m24-lockdown.log`](../evidence/stage1/m24-lockdown.log) | `dfbc63d55b764d53c6c910930333bd3400069656fdeb56055ac3e391fd657be5` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, TLS/audit/lockdown/livepatch startup and `TLS stack canaries with per-CPU/per-thread guards and userland instrumentation active; live patching ready; tracing ready, idling` banner | [`m24-framebuffer.png`](../evidence/stage1/m24-framebuffer.png) | `5c13ab40cc290b3d896ad4d3df1ec2600eeb2a90128a35674dcc6123bdca044b` |
| Framebuffer serial | release ISO | build banner, `module: copied=16`, both TLS stack lines, audit/lockdown/livepatch startup, KFS counter=1, M24 idle banner | [`m24-framebuffer-serial.log`](../evidence/stage1/m24-framebuffer-serial.log) | `71a15c2985a436503acad521cfd11c6da57fdbc9b7e0d12adbb74a22b231f526` |

The release image after boot 2 is 16,777,216 bytes with SHA-256
`e5419073803ba3c70b5dc486123fa929e66c597de54f9216a4bc12f16c1c83a9`; the
lockdown image is 16,777,216 bytes with SHA-256
`a87706232b93e20537c358750b98362f113341e3dab52442f43baf751eef84db`
(byte-identical to M23). [`m24-audit-image.txt`](../evidence/stage1/m24-audit-image.txt)
is the direct on-disk parse of both audit logs.

Peer logs:

| Firmware | Acceleration | Log | SHA-256 |
| --- | --- | --- | --- |
| BIOS | TCG | [`m24-peer-bios-tcg.log`](../evidence/stage1/m24-peer-bios-tcg.log) | `217bdfc556d2b6fe7e68d81b92212974f3ac461059841a1039317a8068bbd4ad` |
| UEFI64 | TCG | [`m24-peer-uefi-tcg.log`](../evidence/stage1/m24-peer-uefi-tcg.log) | `8d75c9961dd628b29c10aa6b49feb64cdc248a32d0a8ae5fbfabaeb2f5217490` |
| BIOS | KVM | [`m24-peer-bios-kvm.log`](../evidence/stage1/m24-peer-bios-kvm.log) | `1e55c8d07dc5b3d20c0402594fe3602b2fb216a0d31895b43a1819a27e33843e` |
| UEFI64 | KVM | [`m24-peer-uefi-kvm.log`](../evidence/stage1/m24-peer-uefi-kvm.log) | `c775bcb3c3afe4a266bdcc48ec3aecbe001d823a4f1fe8a87af6c0b2bb04fd81` |

Artifacts:

```text
self-test  ELF 13,889,136 bytes  884701adc369baa81523e79b75198c05e7e555559f108962a69a5fb5eb593877
           ISO 18,675,712 bytes  e232e061d9c3607a4717f340373a6525d8782f6c645580fab0a0762d07ba0cda
panic      ELF 13,889,552 bytes  18062b921177229145b360ea0c232a654ed20b28bf5f151d2ee729b6ccd439c4
           ISO 18,677,760 bytes  b56b273d1e4f555964a638db155ff4e55fb4495f102dfa7c3f2dde5c5b729b79
canary     ELF 13,889,256 bytes  45e0046328afab2ccb7a6685c66dca9ed7b68d1c8e78d11c94b1d5e29a21a555
           ISO 18,675,712 bytes  ca001035ae54e036f6f4365b966f4dfca28ab9489148f6c1f4f75cbfa8cffe89
module-canary ELF 13,889,264 bytes d14184a6005a1b6a57d360b54194e796b5ec94ce5ac0e00bba848aa64c736f22
           ISO 18,675,712 bytes  8d728ce68181f3938bf21a5c39781ff4b771021e035f610604f966ed5fff8c0a
release    ELF 12,678,752 bytes  b940767e81f6d91d9a2523df4ca2a858fe8004ddaa31f512329c7d5e8146e49b
           ISO 17,465,344 bytes  f8dd09e28d76b227fc53b04fb442629fa7e751db6b08557e2ba0b3fea3533852
lockdown   ISO 17,465,344 bytes  475f7af3172d47974b727244c6232d66e59fbbd286afc98679e987be1e6f93a9
init       ELF     20,928 bytes  7f9b0ec077ef1b7f8f45820ac59ccd586707143a63b5b3ef0f0a3cf4edd81f1a
m6test     ELF     41,152 bytes  269bac054df5e552d04e691badcf74c57a86f5e7bbab9882ba24ec139764acfd
m7test     ELF     41,080 bytes  c27d525d66ee1477cee6a950a9d698c82b89b77535df5af946804a4f7b103858
m11test    ELF     50,904 bytes  0b915a1547c91a94857383dc9a2790fde6f8b4c5f424fcbefbc0119faa51d423
m13test    ELF     51,832 bytes  5d37351bc82e6bdaf158199dd0b1b1200844e2139adea94d525b518fc3d740ff
m14test    ELF     30,344 bytes  8794128cea116a5a1ec5c696bf76d79505db8ca8e6266f32957da8800d06cdbe
m15test    ELF     29,432 bytes  d6ec2b5bc5604994eff9906bdf314144825c9e5eb7c952241acbf3288c3d64e4
m16test    ELF     61,320 bytes  ae5e2b4c82f6bef3e907d909d65472da826acc8a19b68126dcba6deb8bb89cd2
m17test    ELF     66,112 bytes  f94cb75ab17f9d8a5f5fd8d9d4c143376f857a7d47c311dcc5b712fd0a48b910
m20test    ELF     40,776 bytes  882e9552e30e028ecdd15a7ef5789a23cd71920c2b4801d6afb660f0110eb1f4
initramfs  cpio     1,024 bytes  d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
m12sample  ELF      3,784 bytes  d8f4aa7a787b7d91a4e175e814c46f408c3d0d8e2fcaaba8d5c2d73d401eb62e
m12fault   ELF      1,400 bytes  07b1ffa74d798198e646b7dfabad2399c12a62c4ba8e476051e7b961ac21a9c5
m12undef   ELF      1,528 bytes  24e9f7bbf63ad435202dd21da38048f138c5300858ae472cf75006550374650e
m12badver  ELF      1,376 bytes  cfad9674962ce55634c8608cdb48f854e3b417648fd046eb50f46084f476ab35
m12fail    ELF      1,384 bytes  61d32e1f524d5517722021c66f6a78cae69408eef0222eba29c56231c29c86c9
```

The alternate lockdown config
[`m24-limine-lockdown.conf`](../evidence/stage1/m24-limine-lockdown.conf) is
1,143 bytes with SHA-256
`91e34db7b92c7c3d27b4115d12059df1730fe0bc0114b5eeb5db70299184c5a0`.

## Recorded M23 matrix

Self-test build: `m23-dev (2026-11-08T09:43:32Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35 -accel tcg,thread=single -cpu max`; KVM used
`-M q35,kernel-irqchip=split -accel kvm -cpu host` so VT-d interrupt remapping
works and VMX is exposed. The harness injected `sendkey a` after
`m8: input waiting`, removed and re-added `hot0` at the hotplug request points,
injected the two AER errors at the AER request points, and started
`tools/m11-peer.py` on host TCP 39001, UDP 39002, and DNS 39003. M23 adds no
Limine module and no harness injection; the sixteen modules are unchanged.
BIOS/TCG, BIOS/KVM, and UEFI/KVM used `TIMEOUT=300`; UEFI/TCG used `TIMEOUT=900`
because the firmware-plus-TCG run is slow. All four boots used one frozen ISO.
No `make` invocation ran between the four boots and the hash capture.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 217/217 | [`m23-bios-tcg.log`](../evidence/stage1/m23-bios-tcg.log) | `16cb74e4fc94bbcf337f932f1337bd8b7ce044c0912dce7a656d55b693d5adfc` |
| UEFI64 | TCG | PASS, 217/217 | [`m23-uefi-tcg.log`](../evidence/stage1/m23-uefi-tcg.log) | `9fa053590f00e09d1e0668ee536bea61d1a84c0f818a41cf02e514a08705c2de` |
| BIOS | KVM | PASS, 217/217 | [`m23-bios-kvm.log`](../evidence/stage1/m23-bios-kvm.log) | `6874942e0402bfeee69eca51df8152d8ede7694f94e05b47fc2ac4ca834e997b` |
| UEFI64 | KVM | PASS, 217/217 | [`m23-uefi-kvm.log`](../evidence/stage1/m23-uefi-kvm.log) | `e718e0b10aee9ea46c99e04439aaeeb6ece5e5051f540bffd318d09b004c5d65` |

The logs report `[INFO] kernel: M23 build m23-dev (2026-11-08T09:43:32Z)`,
`[TEST] summary: 217 passed, 0 failed`, and `[TEST] exit: PASS`. The M23
startup lines are `module: copied=16 capacity=16 arena=426736/2097152 bytes`,
`kmod: loader ABI=1 export_version=1 exports=7 slots=8`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`,
`stack: canary armed source=rdrand low-byte=zero failures=0`, and
`livepatch: sites=0 applied=0 capacity=4
text=0xffffffff80001000-0xffffffff8008753a`. The KVM logs report the
supported `vmx:` line and execute the three guests; the TCG logs report the
unsupported line and exercise the clean `-ENODEV` path. All four logs contain
218 `[TEST] ... PASS` lines (217 tests plus the exit line) and no FAIL lines.
The M23 diagnostics are:
`m23: stack canary verified guard=armed low-byte=0 source=rdrand probe=ok` and
`m23: stack canary instrumentation verified probe=0xffffffff8006f620
fail=0xffffffff8003d8d0`.

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `09:50:23Z` | 217 PASS lines, no FAIL, QEMU exit 35, panic PASS | [`m23-panic-bios-tcg.log`](../evidence/stage1/m23-panic-bios-tcg.log) | `6a9f258f6170600b1db5a0c5675b6cefeb5712910dd687ac5b3eb2581b966f8c` |
| Deliberate canary corruption | `09:52:39Z` | 217 PASS lines, no FAIL, QEMU exit 35, `detail: stack canary corrupted (return=0xffffffff8003d8d9 failures=1)`, resolved trace | [`m23-canary-bios-tcg.log`](../evidence/stage1/m23-canary-bios-tcg.log) | `a92f8661e5e2afcf0c8f465e6263c05fee77d26bffebe71266ebb50ba15fa270` |
| Release persistence boot 1 | `15:11:21Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, audit boot 1 records 3, fsck clean, sample module loaded, lockdown `NONE`, zero rotations/retired, stack canary armed, ABI 71 | [`m23-release-boot1.log`](../evidence/stage1/m23-release-boot1.log) | `16286fa2b1749e4a4ef918d95b420bbb144d555eaf73b01c4ea1eeacd24762ee` |
| Release persistence boot 2 | `15:11:21Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, audit boot 2 records 3, fsck clean, sample module loaded, lockdown `NONE`, zero rotations/retired, stack canary armed, ABI 71 | [`m23-release-boot2.log`](../evidence/stage1/m23-release-boot2.log) | `f4fac7f451b19d9a1620007c2e4e6c68ea4c43a849a201a59ffc09465ffd6042` |
| Boot lockdown gate | `15:11:21Z` | timeout 124 expected, generated `cmdline: m4 lockdown=integrity`, module load denied, audit boot 1 records 5, fresh KFS counter 1, stack canary armed | [`m23-lockdown.log`](../evidence/stage1/m23-lockdown.log) | `4bcb778c5e6e1d325428a0f75d7acbd17078930f3733ffa09df25af80dc15729` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, stack-canary/audit/lockdown/livepatch startup and `log rotation and streaming active; compiler stack canaries active; live patching ready; tracing ready, idling` banner | [`m23-framebuffer.png`](../evidence/stage1/m23-framebuffer.png) | `917ad0f399fcc29547b03ac6cfe0b6252d8715e30ed903c351452d4b30acd260` |
| Framebuffer serial | release ISO | build banner, `module: copied=16`, stack-canary marker, audit/lockdown/livepatch startup, KFS counter=1, M23 idle banner | [`m23-framebuffer-serial.log`](../evidence/stage1/m23-framebuffer-serial.log) | `8ceb9183c2f444cc6b669846de79cb51c15a30edcb278a72cadc52ad5b7cb502` |

The release image after boot 2 is 16,777,216 bytes with SHA-256
`9c66774fe6b1ee4ed02b445459cc69718f96be6c7685cadbee031950bbafb54c`; the
lockdown image is 16,777,216 bytes with SHA-256
`a87706232b93e20537c358750b98362f113341e3dab52442f43baf751eef84db`.
[`m23-audit-image.txt`](../evidence/stage1/m23-audit-image.txt) is the direct
on-disk parse of both audit logs. Both images are byte-identical to the M21/M22
images because the release path writes the same three records per boot and
leaves the same KFS/counter state.

Peer logs:

| Firmware | Acceleration | Log | SHA-256 |
| --- | --- | --- | --- |
| BIOS | TCG | [`m23-peer-bios-tcg.log`](../evidence/stage1/m23-peer-bios-tcg.log) | `d751634cc1ffe0d5a5209fc03c6d95608591c2f2b7e59e6f905638f419cf3fe3` |
| UEFI64 | TCG | [`m23-peer-uefi-tcg.log`](../evidence/stage1/m23-peer-uefi-tcg.log) | `82058f2e7936e4546e1f97a87ee755bd9221f1278cf873768636a15f14efe790` |
| BIOS | KVM | [`m23-peer-bios-kvm.log`](../evidence/stage1/m23-peer-bios-kvm.log) | `9094c75cef801c29e2acaf94d05534a85a45d57fa0d87c3a006d831c5ce426a6` |
| UEFI64 | KVM | [`m23-peer-uefi-kvm.log`](../evidence/stage1/m23-peer-uefi-kvm.log) | `f03234cdf253b3c6cdbd6b51477d07b6a38e069980ccfc1d20d7a8f4bc17c129` |

Artifacts:

```text
self-test  ELF 13,842,176 bytes  c91bf8543e37c757e02a594a47f1f1795b2c5d73aa19eb8d73fd37e7f562b2e8
           ISO 18,606,080 bytes  26bac4180a6504f46a121a902a6f01535c246ea9f081aea9c38bcc2a8341af6d
panic      ELF 13,842,304 bytes  917ff7327c0e4d3383226d7a4ab78fb6fa969ee428e6c3e11bd8f66dce39bc6c
           ISO 18,606,080 bytes  61d92360c38cb022f3ef131dfafd4c836840f72bd576a788ded8a0f96ad86784
canary     ELF 13,842,304 bytes  09e078ab7a1ae130f0967f83e4619f76269a33f6d7b9e0aac4dc69cba04f559e
           ISO 18,606,080 bytes  d1aeae80c04550702ed6caf79e7dc178c4927130e73644276e9c712375a62f1c
release    ELF 12,662,680 bytes  c9304b718fb0ce405b0b5e9242092c69218eef0131f38c5874e52ff4086571f7
           ISO 17,426,432 bytes  c6941767357241350936b884698175f6ebd6dbd6e49b29e394faf5751ea76bd5
lockdown   ISO 17,426,432 bytes  dcef6e6cbb7ef3a348f937006c35dbbf539d00579d3ae5c7fe36444f8aa40a7c
init       ELF     20,312 bytes  9f883e9589b115cc1ae0470b7fcc2f062c10cb88fed5a395d277b38c72c2b123
m6test     ELF     40,560 bytes  c014907cd3248d28ec7de60ffed11454f2b55c8b61e682a76c85499e26cae939
m7test     ELF     40,392 bytes  e3e3e73b75ed9178c560db0896f6bb06fd8f3543e7f406f16c656d07bd57c45a
m11test    ELF     46,136 bytes  29f1148d80f5618df2fc947cda88d30d3349782014b5fca68db43f76cc1da54d
m13test    ELF     51,112 bytes  a5c98d4233893c3b5e25b6c86b2cadc5fddf4264bc7fada0e3543f7bdeb50bb0
m14test    ELF     29,808 bytes  5735abdc18e46825afe184e6c6fe481a33b92f6c2a446a9a0275edb199588240
m15test    ELF     28,416 bytes  95f8fc121d8e4d1ea53e452956f9a5815b568a71e17b84646a1dd50149a5baca
m16test    ELF     60,112 bytes  511ed51299ebade9c064a12878e59880a241134d6e9b1ad1c36f412407658b1a
m17test    ELF     65,480 bytes  aef21d9d9f37bc4ea56f9aed914729960ce623823db36b0a97cf0bdc183ac205
m20test    ELF     34,288 bytes  6a1714691129002745e4106c09dacb5b3f1b9762ed887a704a6ee8fde5e24320
initramfs  cpio     1,024 bytes  d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
```

The alternate lockdown config
[`m23-limine-lockdown.conf`](../evidence/stage1/m23-limine-lockdown.conf) is
1,143 bytes with SHA-256
`91e34db7b92c7c3d27b4115d12059df1730fe0bc0114b5eeb5db70299184c5a0`.

## Recorded M22 matrix

Self-test build: `m22-dev (2026-11-08T08:43:20Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35 -accel tcg,thread=single -cpu max`; KVM used
`-M q35,kernel-irqchip=split -accel kvm -cpu host` so VT-d interrupt remapping
works and VMX is exposed. The harness injected `sendkey a` after
`m8: input waiting`, removed and re-added `hot0` at the hotplug request points,
injected the two AER errors at the AER request points, and started
`tools/m11-peer.py` on host TCP 39001, UDP 39002, and DNS 39003. M22 adds no
Limine module and no harness injection; the sixteen modules are unchanged, and
the reused `m20test.elf` now carries the `audit_stream` probes. BIOS/TCG,
BIOS/KVM, and UEFI/KVM used `TIMEOUT=300`; UEFI/TCG used `TIMEOUT=900` because
the firmware-plus-TCG run is slow. All four boots used one frozen ISO. No `make`
invocation ran between the four boots and the hash capture.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 215/215 | [`m22-bios-tcg.log`](../evidence/stage1/m22-bios-tcg.log) | `b7361dd3acdc5c4d243c8346015f78f790c60bb19d27a40ffe02cc8cd3e2084d` |
| UEFI64 | TCG | PASS, 215/215 | [`m22-uefi-tcg.log`](../evidence/stage1/m22-uefi-tcg.log) | `440add0dde9c37b97e02b8b5524c494e38b24b18c7586eb6b4f5da174440d4fa` |
| BIOS | KVM | PASS, 215/215 | [`m22-bios-kvm.log`](../evidence/stage1/m22-bios-kvm.log) | `fd7922018f7e93e5a5f4a0daa7eab06e8ec2ed0d7c3f3f958d15755a85d8a0a0` |
| UEFI64 | KVM | PASS, 215/215 | [`m22-uefi-kvm.log`](../evidence/stage1/m22-uefi-kvm.log) | `d11b7aefc6888d19ff8f9b3cdc87357941c5920f4e7a4bbd4c53a4d051eebd49` |

The logs report `[INFO] kernel: M22 build m22-dev (2026-11-08T08:43:20Z)`,
`[TEST] summary: 215 passed, 0 failed`, and `[TEST] exit: PASS`. The M22
startup lines are `module: copied=16 capacity=16 arena=426736/2097152 bytes`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`, and
`livepatch: sites=0 applied=0 capacity=4
text=0xffffffff80001000-0xffffffff80082bca`. The KVM logs report the
supported `vmx:` line and execute the three guests; the TCG logs report the
unsupported line and exercise the clean `-ENODEV` path. All four logs contain
216 `[TEST] ... PASS` lines (215 tests plus the exit line) and no FAIL lines.
The M22 diagnostics are:
`m22: audit log rotation verified rotations=4 retired=320 boot=2 files=4
syncs=40`, `m22: audit stream verified records=32 boot=2 rotations=1 files=2
syncs=9`, `m22: syscall audit_stream validated call=71 records=32
sequence=1703`, and `m22: ring-3 audit-stream privilege probe pid=25 exit=0
streams=13 denials=12`.

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `08:50:17Z` | 215 PASS lines, no FAIL, QEMU exit 35, panic PASS | [`m22-panic-bios-tcg.log`](../evidence/stage1/m22-panic-bios-tcg.log) | `946d92a683cbc0415bdc4569b01a7b9f11c9b55a47a6a3957a8b77b291109028` |
| Release persistence boot 1 | `08:52:09Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, audit boot 1 records 3, fsck clean, sample module loaded, lockdown `NONE`, zero rotations/retired, ABI 71 | [`m22-release-boot1.log`](../evidence/stage1/m22-release-boot1.log) | `a90ec21e30ef6a0b9bcb748ef76ae58d11120e7d04415423985e7129385fd790` |
| Release persistence boot 2 | `08:52:09Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, audit boot 2 records 3, fsck clean, sample module loaded, lockdown `NONE`, zero rotations/retired, ABI 71 | [`m22-release-boot2.log`](../evidence/stage1/m22-release-boot2.log) | `4734e5073a403fab833c347154118bb1d1123875e4a536c40a80b230be96f2e3` |
| Boot lockdown gate | `08:52:09Z` | timeout 124 expected, generated `cmdline: m4 lockdown=integrity`, module load denied, audit boot 1 records 5, fresh KFS counter 1 | [`m22-lockdown.log`](../evidence/stage1/m22-lockdown.log) | `9d0c65ed404573bd03456bc325b0b435a6e3750c1d1385fd1785c9a4a6fd35ed` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, audit/lockdown/livepatch startup and `boot lockdown parameters and persistent audit log active; log rotation and streaming active; live patching ready; tracing ready, idling` banner | [`m22-framebuffer.png`](../evidence/stage1/m22-framebuffer.png) | `2b061e2729fc03438a91fc36961f19a5c53f7c04c92fcbe35236c6474a56d952` |
| Framebuffer serial | release ISO | build banner, `module: copied=16`, audit/lockdown/livepatch startup, KFS counter=1, M22 idle banner | [`m22-framebuffer-serial.log`](../evidence/stage1/m22-framebuffer-serial.log) | `5091f7631d36a95194de23f342e5f62232d0c4b9d32f6e3d3587ba4cda3d6485` |

The release image after boot 2 is 16,777,216 bytes with SHA-256
`9c66774fe6b1ee4ed02b445459cc69718f96be6c7685cadbee031950bbafb54c`; the
lockdown image is 16,777,216 bytes with SHA-256
`a87706232b93e20537c358750b98362f113341e3dab52442f43baf751eef84db`.
[`m22-audit-image.txt`](../evidence/stage1/m22-audit-image.txt) is the direct
on-disk parse of both audit logs. Both images are byte-identical to the M21
images because the release path writes the same three records per boot and
leaves the same KFS/counter state.

Peer logs:

| Firmware | Acceleration | Log | SHA-256 |
| --- | --- | --- | --- |
| BIOS | TCG | [`m22-peer-bios-tcg.log`](../evidence/stage1/m22-peer-bios-tcg.log) | `f8651d471066278772030d1a6c2b82fe9807e8e25f08745733932bac75f4c97a` |
| UEFI64 | TCG | [`m22-peer-uefi-tcg.log`](../evidence/stage1/m22-peer-uefi-tcg.log) | `cbe1bbcb9378ca9ca8580bdeebd2b68a26901211aa312eb2f8b559b418446dde` |
| BIOS | KVM | [`m22-peer-bios-kvm.log`](../evidence/stage1/m22-peer-bios-kvm.log) | `799aec13dd4ec4560e645fb7daf39bcfb8ca400d75cf13d377c2bac3a6249190` |
| UEFI64 | KVM | [`m22-peer-uefi-kvm.log`](../evidence/stage1/m22-peer-uefi-kvm.log) | `b55f8a04586f8a495c3eb730889e441f2694ba7b628ca06c22cee27ef7139301` |

Artifacts:

```text
self-test  ELF 13,825,896 bytes  770c42e22ce791d1a26ae0f83d6c6c595be6579f111dde93844526d75fc4c879
           ISO 18,589,696 bytes  8068c99eb7fc4ef72fec3dd6d5c4e3f4682b054a6e2ab39b9db1501de2f6c790
panic      ELF 13,826,024 bytes  bbe32be9b7ab8a6d05ec4a4d724cf11bae3068a14849eb6de2d95e22b23a8446
           ISO 18,589,696 bytes  4d1881c8b272fa2330936f68a206d09793e8aa5472c55a85c30e27a6a51f1e92
release    ELF 12,644,208 bytes  9f7a93b18156ec58998e281e78be8b41259ddf94eeca0fe1e7f9d7cbde8ce86b
           ISO 17,408,000 bytes  e4147dccb82063ceb8181b7779127665bc9f88842e2bae3346309a1667adad6c
lockdown   ISO 17,408,000 bytes  3b059ddc66b05165dc9053b63ad6d88004c78b7a29c90d2814a4d920fda2ee66
init       ELF     20,312 bytes  9f883e9589b115cc1ae0470b7fcc2f062c10cb88fed5a395d277b38c72c2b123
m6test     ELF     40,560 bytes  c014907cd3248d28ec7de60ffed11454f2b55c8b61e682a76c85499e26cae939
m7test     ELF     40,392 bytes  e3e3e73b75ed9178c560db0896f6bb06fd8f3543e7f406f16c656d07bd57c45a
m11test    ELF     46,136 bytes  29f1148d80f5618df2fc947cda88d30d3349782014b5fca68db43f76cc1da54d
m13test    ELF     51,112 bytes  a5c98d4233893c3b5e25b6c86b2cadc5fddf4264bc7fada0e3543f7bdeb50bb0
m14test    ELF     29,808 bytes  5735abdc18e46825afe184e6c6fe481a33b92f6c2a446a9a0275edb199588240
m15test    ELF     28,416 bytes  95f8fc121d8e4d1ea53e452956f9a5815b568a71e17b84646a1dd50149a5baca
m16test    ELF     60,112 bytes  511ed51299ebade9c064a12878e59880a241134d6e9b1ad1c36f412407658b1a
m17test    ELF     65,480 bytes  aef21d9d9f37bc4ea56f9aed914729960ce623823db36b0a97cf0bdc183ac205
m20test    ELF     34,288 bytes  6a1714691129002745e4106c09dacb5b3f1b9762ed887a704a6ee8fde5e24320
initramfs  cpio     1,024 bytes  d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
```

The alternate lockdown config
[`m22-limine-lockdown.conf`](../evidence/stage1/m22-limine-lockdown.conf) is
1,157 bytes with SHA-256
`01158169d45bd5f7082d0aec699beda9d1138d7cb9737e4b78938383908688af`.

## Recorded M21 matrix

Self-test build: `m21-dev (2026-11-07T17:20:40Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35 -accel tcg,thread=single -cpu max`; KVM used
`-M q35,kernel-irqchip=split -accel kvm -cpu host` so VT-d interrupt remapping
works and VMX is exposed. The harness injected `sendkey a` after
`m8: input waiting`, removed and re-added `hot0` at the hotplug request points,
injected the two AER errors at the AER request points, and started
`tools/m11-peer.py` on host TCP 39001, UDP 39002, and DNS 39003. M21 adds no
Limine module and no harness injection; the sixteen modules are unchanged.
BIOS/TCG, BIOS/KVM, and UEFI/KVM used `TIMEOUT=300`; UEFI/TCG used
`TIMEOUT=900` because the firmware-plus-TCG run is slow. All four boots used
one frozen ISO. No `make` invocation ran between the four boots and the hash
capture.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 211/211 | [`m21-bios-tcg.log`](../evidence/stage1/m21-bios-tcg.log) | `9611d62fe34c59c06b9be46d54df24ffaa132818e3d62dad450af520294f0682` |
| UEFI64 | TCG | PASS, 211/211 | [`m21-uefi-tcg.log`](../evidence/stage1/m21-uefi-tcg.log) | `d8e8b7bea8e9010430bdfbe3f91090bfc93506affb2707ac396ff50d2f6b88d6` |
| BIOS | KVM | PASS, 211/211 | [`m21-bios-kvm.log`](../evidence/stage1/m21-bios-kvm.log) | `6a32c255a1a660d3561f1d9ed7581be04a7e17277e9304a8a737601f5a00d1ec` |
| UEFI64 | KVM | PASS, 211/211 | [`m21-uefi-kvm.log`](../evidence/stage1/m21-uefi-kvm.log) | `2f4dc6714663e95ef4b1dedf0ca939fa20a6c61827e22f5c4f2adbc9326181c5` |

The logs report `[INFO] kernel: M21 build m21-dev (2026-11-07T17:20:40Z)`,
`[TEST] summary: 211 passed, 0 failed`, and `[TEST] exit: PASS`. The M21
startup lines are `module: copied=16 capacity=16 arena=423888/2097152 bytes`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0 boot=default`, and
`livepatch: sites=0 applied=0 capacity=4
text=0xffffffff80001000-0xffffffff8007f62a`. The KVM logs report the
supported `vmx:` line and execute the three guests; the TCG logs report the
unsupported line and exercise the clean `-ENODEV` path. All four logs contain
212 `[TEST] ... PASS` lines (211 tests plus the exit line) and no FAIL lines.
The M21 diagnostics are:
`m21: boot lockdown policy parser verified level=confidentiality
boot=confidentiality transitions=2 denials=5`,
`m21: persistent audit log boot=1 records=34 syncs=4 errors=1 dropped=54
last=88`, `m21: syscall audit_sync validated call=70 records=32 sequence=89`,
and `m21: ring-3 audit-sync privilege probe pid=23 exit=0 syncs=3 denials=6`.

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `17:24:38Z` | 211 PASS lines, no FAIL, QEMU exit 35, panic PASS | [`m21-panic-bios-tcg.log`](../evidence/stage1/m21-panic-bios-tcg.log) | `91390d491f2bc8aca80185f47aeaa8db139ef4b7e06fa826b026052da2d9eed1` |
| Release persistence boot 1 | `17:25:38Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, audit boot 1 records 3, fsck clean, sample module loaded, lockdown `NONE`, zero patch sites, ABI 70 | [`m21-release-boot1.log`](../evidence/stage1/m21-release-boot1.log) | `7c47013f9d8685c4c20bdb1c58b16b4c2a4c5c23f92b95b313e4942fcaf2943e` |
| Release persistence boot 2 | `17:25:38Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, audit boot 2 records 3, fsck clean, sample module loaded, lockdown `NONE`, zero patch sites, ABI 70 | [`m21-release-boot2.log`](../evidence/stage1/m21-release-boot2.log) | `1c48537bba2228c4f6bfdfc817199fe50440db686cd6424518b6f1037ca482e2` |
| Boot lockdown gate | `17:25:38Z` | timeout 124 expected, generated `cmdline: m4 lockdown=integrity`, module load denied, audit boot 1 records 5, fresh KFS counter 1 | [`m21-lockdown.log`](../evidence/stage1/m21-lockdown.log) | `ad1c382317cdad4b50dc34eb86014a56e19a33ba55db47398c436d671a35fbd7` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, audit/lockdown/livepatch startup and `boot lockdown parameters and persistent audit log active; live patching ready; tracing ready, idling` banner | [`m21-framebuffer.png`](../evidence/stage1/m21-framebuffer.png) | `9429e9980002ee026185b5e8a002604f8966ea79388105ac2dcd2648de0c5ab5` |
| Framebuffer serial | release ISO | build banner, `module: copied=16`, audit/lockdown/livepatch startup, KFS counter=1, M21 idle banner | [`m21-framebuffer-serial.log`](../evidence/stage1/m21-framebuffer-serial.log) | `917bbe4914a0b67683ac8396cbeea38513ab0a9e1e059d4541dafde0708a7b51` |

The release image after boot 2 is 16,777,216 bytes with SHA-256
`9c66774fe6b1ee4ed02b445459cc69718f96be6c7685cadbee031950bbafb54c`; the
lockdown image is 16,777,216 bytes with SHA-256
`a87706232b93e20537c358750b98362f113341e3dab52442f43baf751eef84db`.
[`m21-audit-image.txt`](../evidence/stage1/m21-audit-image.txt) is the direct
on-disk parse of both audit logs.

Peer logs:

| Firmware | Acceleration | Log | SHA-256 |
| --- | --- | --- | --- |
| BIOS | TCG | [`m21-peer-bios-tcg.log`](../evidence/stage1/m21-peer-bios-tcg.log) | `b261c267d79c8b2b81e767cadf3688f0164dc6f04a34e76fbe0435c4d920cde0` |
| UEFI64 | TCG | [`m21-peer-uefi-tcg.log`](../evidence/stage1/m21-peer-uefi-tcg.log) | `674e78a55fd225c972a28b748d467631037a87016ad4051bf3bb287c15cd423b` |
| BIOS | KVM | [`m21-peer-bios-kvm.log`](../evidence/stage1/m21-peer-bios-kvm.log) | `be811039c190974e002fa05bcd1926e3c77561073ec407203fb847ba34c687b4` |
| UEFI64 | KVM | [`m21-peer-uefi-kvm.log`](../evidence/stage1/m21-peer-uefi-kvm.log) | `8be4163ba4d5f92751b4a02842d66e91b360db3bea02a80d9a2151d6fa6da8f8` |

Artifacts:

```text
self-test  ELF 13,763,232 bytes  cc36db848488eed7682c0b82e958266a4f745a6b505adad3cdc89323b6c24993
           ISO 18,526,208 bytes  5f5d722052baf06c0f05caa4910ed0135918f0de9053fc7bef91fcf94d70551d
panic      ELF 13,763,352 bytes  4c4070178d1b5de5cafac2e92af6f5e570016576575811eadc263ca559ae7d68
           ISO 18,526,208 bytes  cbba53b4ed8d72854623447680a2310738c138c3ba16d07a3c5a99ee78f2be5d
release    ELF 12,635,496 bytes  cc0b3661195a43f399411571ce634fa8017c787e227fa0037bb57d33e63c986a
           ISO 17,397,760 bytes  11c075fdaeea56b7ad44a2fdecd8151f9d2d9705720ed83c41ea756545411fb4
lockdown   ISO 17,397,760 bytes  fb2d0661e2f25565a3f158b3350beb2249873dfc18d84f8db6a5cd260f93beae
init       ELF     20,312 bytes  1da70b05234f3d09914eaba94ddf7301982eda698d5810dd2bfcb012e2ed7825
m6test     ELF     40,552 bytes  e63191d3185adaad72078a7214a09f1ef20297b82bb3dd45a22bcbf8c734c578
m7test     ELF     40,384 bytes  5d98c95927c10034c349f3d3d705363dfe1d01e8e1ea75938152d2309135f204
m11test    ELF     46,136 bytes  925cb8ebcc9682b9431a6bd45db433bc600837a03d2190f53ccad901a6890ef1
m13test    ELF     51,112 bytes  d4d25f115d87a8a906a7f09e42634b9c37d287d4280bbbe7a211ce07951eda40
m14test    ELF     29,808 bytes  814eaf353d2ab59613397253b9f7f72675dcaeb0aac316661f166720096f3b72
m15test    ELF     28,416 bytes  87defc20a1f463f26513f9b48d57d9110d680735405e84b4f720a645daecce8f
m16test    ELF     60,112 bytes  b9818341c06adf62d7979e32a5e007816847aafcea062e32458569d5eaac666b
m17test    ELF     65,472 bytes  bf53ca94275bd08bc8f1eb9804a3353055965fc893cad5920924e6947ddc32d6
m20test    ELF     31,472 bytes  f4fac630f70c70d241eb07b71e2bfc0bd089293cfc83f7f0df91af6cf7f4bdf7
initramfs  cpio     1,024 bytes  d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
```

The alternate lockdown config
[`m21-limine-lockdown.conf`](../evidence/stage1/m21-limine-lockdown.conf) is
1,169 bytes with SHA-256
`14888ad01d3cae0ce5c94a1c1c3ac0e5529017df7a4a857ffe95234ec7b56344`.

## Recorded M20 matrix

Self-test build: `m20-dev (2026-11-07T08:21:42Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35 -accel tcg,thread=single -cpu max`; KVM used
`-M q35,kernel-irqchip=split -accel kvm -cpu host` so VT-d interrupt remapping
works and VMX is exposed. The harness injected `sendkey a` after
`m8: input waiting`, removed and re-added `hot0` at the hotplug request points,
injected the two AER errors at the AER request points, and started
`tools/m11-peer.py` on host TCP 39001, UDP 39002, and DNS 39003. M20 added the
sixteenth Limine module, `m20test.elf`, and no new harness injection.
BIOS/TCG, BIOS/KVM, and UEFI/KVM used `TIMEOUT=300`; UEFI/TCG used
`TIMEOUT=900` because the firmware-plus-TCG run is slow. All four boots used
one frozen ISO. No `make` invocation ran between the four boots and the hash
capture.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 207/207 | [`m20-bios-tcg.log`](../evidence/stage1/m20-bios-tcg.log) | `c310087585ac72e2642c8962d6d778cf3a8b411c16a7411b37ca73c9d903dc94` |
| UEFI64 | TCG | PASS, 207/207 | [`m20-uefi-tcg.log`](../evidence/stage1/m20-uefi-tcg.log) | `b1140d15cc2ad580baa752474896f3f67db2c943232aba5903971ec1348e72d1` |
| BIOS | KVM | PASS, 207/207 | [`m20-bios-kvm.log`](../evidence/stage1/m20-bios-kvm.log) | `12b9710352836221038e175baeafa714116271b08911566094873b4ed95ebe98` |
| UEFI64 | KVM | PASS, 207/207 | [`m20-uefi-kvm.log`](../evidence/stage1/m20-uefi-kvm.log) | `586c34d06617b6ee32ee884fe17c8d763fe72acfca7dc53105a8fa13edee1d6f` |

The logs report `[INFO] kernel: M20 build m20-dev (2026-11-07T08:21:42Z)`,
`[TEST] summary: 207 passed, 0 failed`, and `[TEST] exit: PASS`. The M20
startup lines are `module: copied=16 capacity=16 arena=423584/2097152 bytes`,
`audit: capacity=32 sequence=2 overwrites=0`,
`lockdown: level=none transitions=0 denials=0`, and `livepatch: sites=0
applied=0 capacity=4 text=0xffffffff80001000-0xffffffff8007c88a`. The KVM logs
report the supported `vmx:` line and execute the three guests; the TCG logs
report the unsupported line and exercise the clean `-ENODEV` path. All four
logs contain 208 `[TEST] ... PASS` lines (207 tests plus the exit line) and no
FAIL lines.

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `08:24:06Z` | 207 PASS lines, no FAIL, QEMU exit 35, panic PASS | [`m20-panic-bios-tcg.log`](../evidence/stage1/m20-panic-bios-tcg.log) | `406eb573c003c2c362e700b5ad45ab186a6fa5232ecd6e56364c3d5d3161cbd8` |
| Release persistence boot 1 | `08:25:28Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, fsck clean, sample module loaded, lockdown `NONE`, zero patch sites, ABI 69 | [`m20-release-boot1.log`](../evidence/stage1/m20-release-boot1.log) | `010fde1259dd21ddfecccd6517b2b09631a70f3453c24e2f05d1ce37fd28ad3f` |
| Release persistence boot 2 | `08:25:28Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, fsck clean, sample module loaded, lockdown `NONE`, zero patch sites, ABI 69 | [`m20-release-boot2.log`](../evidence/stage1/m20-release-boot2.log) | `99e944febb036c78cc978e07d4a5be82961f7250127dbcf696b15ad578d5f095` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, audit/lockdown/livepatch startup and `user-visible audit/lockdown ABI active; live patching ready; tracing ready, idling` banner | [`m20-framebuffer.png`](../evidence/stage1/m20-framebuffer.png) | `7b22e686529e4df9cd5069edfddc39b1a1ac8f4698389ba381753205f2fc1038` |
| Framebuffer serial | release ISO | build banner, `module: copied=16`, audit/lockdown/livepatch startup, KFS counter=1, M20 idle banner | [`m20-framebuffer-serial.log`](../evidence/stage1/m20-framebuffer-serial.log) | `ef466671db5b74d2f031a6e57c8c87bebde545ffbb2dd74f5a03c058d3c332dc` |

Peer logs:

| Firmware | Acceleration | Log | SHA-256 |
| --- | --- | --- | --- |
| BIOS | TCG | [`m20-peer-bios-tcg.log`](../evidence/stage1/m20-peer-bios-tcg.log) | `c0274d6d63b0873c38752d5fb7a95c7aa23c94b12c36fdec39ca18d2a3840f9e` |
| UEFI64 | TCG | [`m20-peer-uefi-tcg.log`](../evidence/stage1/m20-peer-uefi-tcg.log) | `435cf57d9a7b8e8419b5afb36d02e5b39a2f200c8530cbc65e651bf519c7f330` |
| BIOS | KVM | [`m20-peer-bios-kvm.log`](../evidence/stage1/m20-peer-bios-kvm.log) | `42eb5ab7f2f415f7a88a6d21dfff88b71984f9392099405945f94f9e4b53d165` |
| UEFI64 | KVM | [`m20-peer-uefi-kvm.log`](../evidence/stage1/m20-peer-uefi-kvm.log) | `6b8a4ff49306d452f6c0af1f952880473f1aeef09ed38f66ab36a75b6bfc2c54` |

Artifacts:

```text
self-test  ELF 13,697,408 bytes  0f713053778bfd5c9a21f53fdf4eb6334d3b90557b970dc57ed176e6dbf79a8d
           ISO 18,460,672 bytes  59fa20d81efdd4b7aaf564f335ac1873794497762008af0c4d99e0c54fabbca2
init       ELF     20,312 bytes  3681d2d1028141bb17fb8d7496bebe6956658a470cb13f81903e4be5a2b81a69
m6test     ELF     40,552 bytes  93c4578ca00f71bed0113cbfc05b7d4d3f87399f2a74c662c40811e0e3e14123
m7test     ELF     40,384 bytes  71fee8ee7ac442112b2b39bc91afa1983c07f73c22e4d0c61ea9f69252bd7fa3
m11test    ELF     46,128 bytes  c29b690c1f95486b3e74f164af1e018626eac25d3741b758610393ba00fef45f
m13test    ELF     51,112 bytes  33e18dbc125ecc4466a9e6a65271ac99d7f9bb6daf65e7ea1c9278c49d8f68c3
m14test    ELF     29,816 bytes  c69e53731fcb04db8a40f8df68145f5493ea7fb91cee03681332ccee26eb2b92
m15test    ELF     28,416 bytes  7f1e1f994012f0a2fe74bf95788d3c5c7af0937f4df41934a88803c9db4f9beb
m16test    ELF     60,112 bytes  d0b78236f6ea44d7a9c1c541a24bdcd9e786b633503271cb07a7218887ef14ec
m17test    ELF     65,480 bytes  5b563f1a16a748ee2498f68dde67ae87c49058a49016888438523228ee8fb033
m20test    ELF     31,144 bytes  ac2ff5efe42f15b8715fa3b8ddec1c878fa13fbd629441c228dac58859bf4397
initramfs  cpio     1,024 bytes  d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
m12sample  ELF      3,336 bytes  788ad8bdc1b4581eb5dbc0d4199687109f98ffa3951c9b8578f770a4237ca8a6
m12fault   ELF      1,400 bytes  07b1ffa74d798198e646b7dfabad2399c12a62c4ba8e476051e7b961ac21a9c5
m12undef   ELF      1,528 bytes  24e9f7bbf63ad435202dd21da38048f138c5300858ae472cf75006550374650e
m12badver  ELF      1,376 bytes  cfad9674962ce55634c8608cdb48f854e3b417648fd046eb50f46084f476ab35
m12fail    ELF      1,384 bytes  61d32e1f524d5517722021c66f6a78cae69408eef0222eba29c56231c29c86c9
panic      ELF 13,697,528 bytes  6c23c1f3745c693060ed37b5c35fa5974b6a87cb8347c5b60b4b7123fc34aa5b
           ISO 18,460,672 bytes  85bc42bcc1d50e25ec2f6ada80b3efaf5f0ee4f1a21deae666e5c0ec11f8713f
release    ELF 12,614,016 bytes  362573577f5cc120052a094712134f8efbbb03b39f3fe1430869a3807555bb30
           ISO 17,377,280 bytes  4b9b41bbbbb8c93d1386531db760fdce341a31d466c5ddd5366d49498766a8e4
virtio-blk image   16,777,216 bytes  90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff
```

The persisted image is `build/m20-release/virtio-blk-bios-tcg.img` after boot 2.
Boot 1 formats it and reports `free_blocks=4051 free_inodes=255`; boot 2 reports
`free_blocks=4050 free_inodes=254` and `persistent counter=2`. Both runs are
killed by the expected 90-second timeout (exit 124) after the M20 idle banner.
The normal logs contain QEMU's VT-d diagnostics during the deliberate fault test
and the M11 fuzz test's intentionally malformed frames; these are expected test
inputs, not harness failures. The guarded module fault test adds one deliberate
`#PF` at `0xffffffffdead0000`, which the exception path converts into `-EFAULT`
without a panic. The M16 memory-limit child adds one deliberate ring-3 `#PF` as
it touches beyond its quota; the fault kills only that child and the parent
observes the expected exit status. The ring-3 M13–M17 and M20 workloads fork
children as their tests require, producing the expected extra `user:` records.
The M16 workload terminates itself by exceeding the CPU quota, so `user: pid=14
... exited status=137` is the expected success path. The M17 workload exits 0
with `m17: ring-3 filesystem-view workload pid=18 exit=0 chroots=9 rootfs=3
denials=6`. The M20 workload runs as pid 21 and reports `m20: ring-3
audit/lockdown workload pid=21 exit=0 infos=8 reads=46 denials=1`. The M19
lockdown tests intentionally raise the policy to CONFIDENTIALITY and leave it
there in self-test builds; this happens after all other tests and before the
panic injection. The M20 tests run after M19 at CONFIDENTIALITY and only
exercise the idempotent set, denied downgrade, invalid level, and
new-user-namespace denial paths. The M19 live-patch tests register, apply, and
roll back sites, but restore the sled and leave no site applied at the end;
release builds never run them and remain at `sites=0`. M20 adds no process,
module, device, or monitor interaction beyond the sixteenth Limine module.

## Recorded M18 matrix

Self-test build: `m18-dev (2026-11-06T16:42:51Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35 -accel tcg,thread=single -cpu max`; KVM used
`-M q35,kernel-irqchip=split -accel kvm -cpu host` so VT-d interrupt remapping
works and VMX is exposed. The harness injected `sendkey a` after
`m8: input waiting`, removed and re-added `hot0` at the hotplug request points,
injected the two AER errors at the AER request points, and started
`tools/m11-peer.py` on host TCP 39001, UDP 39002, and DNS 39003. M18 added no
Limine module and no new harness injection; its seven tests run in the kernel.
All four configurations used `TIMEOUT=300` and one frozen ISO. No `make`
invocation ran between the four boots and the hash capture.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 193/193 | [`m18-bios-tcg.log`](../evidence/stage1/m18-bios-tcg.log) | `cfc276ba929c2bc9b3005ff7be0c5e9522b8264a68fed0e8f5b3977d52ca6fa7` |
| UEFI64 | TCG | PASS, 193/193 | [`m18-uefi-tcg.log`](../evidence/stage1/m18-uefi-tcg.log) | `d53b829be4af31471a451ab5eb8dd2659dacb1259e03042a3888f9aaa88263ee` |
| BIOS | KVM | PASS, 193/193 | [`m18-bios-kvm.log`](../evidence/stage1/m18-bios-kvm.log) | `147a38722ff79ea93b6767f7bef175b9e3f3d3faa56e04c1d4b32646f7e70bbe` |
| UEFI64 | KVM | PASS, 193/193 | [`m18-uefi-kvm.log`](../evidence/stage1/m18-uefi-kvm.log) | `c1b7ae2994de196c202507451fc7dbe0c54e6b8386e193436e1ebad41ce1ed61` |

The KVM logs report `vmx: supported revision=0x11e57ed0 ept=1 unrestricted=1
hlt=1 efer=1/1 vmcs=4096` and `vmx: cr0 fixed=0x80000021/0xffffffff cr4
fixed=0x2000/0x372fff`; the TCG logs report `vmx: unsupported cpuid=0 locked=0
vmxon=0 ept=0/4=0/wb=0 unrestricted=0 hlt=0 efer=0/0`. Both KVM runs execute
the HLT, EPT-violation, and VMCALL guests; both TCG runs assert the clean
`-ENODEV` path.

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `16:45:29Z` | 193 PASS lines, no FAIL, QEMU exit 35, panic PASS | [`m18-panic-bios-tcg.log`](../evidence/stage1/m18-panic-bios-tcg.log) | `9661350bbaca06f34b90672e176fc0a65b4164b09ec273d777b5ee50b2cd542e` |
| Release persistence boot 1 | `16:45:46Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, fsck clean, sample module loaded, VMX unsupported line, container pool empty with `rootfs=0/0` | [`m18-release-boot1.log`](../evidence/stage1/m18-release-boot1.log) | `100d15f974b814fb20653c94d69748842cabae8c67fdf4ee361943064027d130` |
| Release persistence boot 2 | `16:45:46Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, fsck clean, sample module loaded, VMX unsupported line, container pool empty with `rootfs=0/0` | [`m18-release-boot2.log`](../evidence/stage1/m18-release-boot2.log) | `3b038118b0226718c51132298363427beb9b8437d9b124ffd3be15e93eddb3e4` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, VMX unsupported line and `VMX/EPT virtualization initialized; tracing ready, idling` banner | [`m18-framebuffer.png`](../evidence/stage1/m18-framebuffer.png) | `70f80c7ad214bbc439df5d3dc32c1b3ee95141639b7246a2406ea9ed21d26ae3` |
| Framebuffer serial | release ISO | build banner, `module: copied=15`, VMX unsupported line, KFS counter=1, M18 idle banner | [`m18-framebuffer-serial.log`](../evidence/stage1/m18-framebuffer-serial.log) | `a3262f29a95445a4caaa3142930780fc41f10d7245193a9fb7f0573ac949a2b1` |

Peer logs:

| Firmware | Acceleration | Log | SHA-256 |
| --- | --- | --- | --- |
| BIOS | TCG | [`m18-peer-bios-tcg.log`](../evidence/stage1/m18-peer-bios-tcg.log) | `107eeabab358fbbaebb42ba1bfedf1cf12ed0b69183d547f3331c4ea3967bc19` |
| UEFI64 | TCG | [`m18-peer-uefi-tcg.log`](../evidence/stage1/m18-peer-uefi-tcg.log) | `4c413474e7fe44ad746868965ff1e8346332a90031e26171c4359fd197062f35` |
| BIOS | KVM | [`m18-peer-bios-kvm.log`](../evidence/stage1/m18-peer-bios-kvm.log) | `160e5fccf6f552fa13e905d02abbec3aad045fd760ba9e748722e8c24756f601` |
| UEFI64 | KVM | [`m18-peer-uefi-kvm.log`](../evidence/stage1/m18-peer-uefi-kvm.log) | `4196c566e3dd4b2fd2f8d936a7eb7347f81b56d54ade94444e7860aa267686c5` |

Artifacts:

```text
self-test  ELF 13,571,344 bytes  a53be1f392e9619ab2bbfc5e68abdc4d097b97fcbdd2d0946cb0460b468109b1
           ISO 18,300,928 bytes  b0b180a7f10e8ea99118527d6842c9497a104762f05e86e7340fc505e13faf81
init       ELF     20,312 bytes  b6c4722ef6d4627be5c2e5b29aac7b0fb0ad4ab1d4b88c16bc558b1046d95a02
m6test     ELF     40,544 bytes  a135d0e8518987abaff3b5ef2da7f293218ffcc6332f728fbd6de5a9cd78b3f3
m7test     ELF     40,376 bytes  391c6cf14bdede7a3f0ee981fd72e452fbb2aecba9aed575cf67717ef8e0e977
m11test    ELF     46,104 bytes  2036d9655fb3438d21eb9afb6dfe854721c16d9d1e08a5885c43a201da93f209
m13test    ELF     51,104 bytes  35aede9fa5a13bd12539e15c76015ebe487ee7fb09dae893cce21cd08995346a
m14test    ELF     29,792 bytes  70d15394b737823700816036517bfaccda85b8f7874b6e78326218a141a783b6
m15test    ELF     28,416 bytes  33e13d469c2cec495ae6bc39a36c2d6720bddadac941c0a873a993c80499033c
m16test    ELF     60,104 bytes  25ca6160d50c1b8eb79a7458b492badc314370b2a289b453cf953614fc870820
m17test    ELF     65,480 bytes  4d244553d4c2645d6d6d451b09d0bf7866788403d7247deecdd198cfa111e6a3
initramfs  cpio     1,024 bytes  d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
m12sample  ELF      3,336 bytes  788ad8bdc1b4581eb5dbc0d4199687109f98ffa3951c9b8578f770a4237ca8a6
m12fault   ELF      1,400 bytes  07b1ffa74d798198e646b7dfabad2399c12a62c4ba8e476051e7b961ac21a9c5
m12undef   ELF      1,528 bytes  24e9f7bbf63ad435202dd21da38048f138c5300858ae472cf75006550374650e
m12badver  ELF      1,376 bytes  cfad9674962ce55634c8608cdb48f854e3b417648fd046eb50f46084f476ab35
m12fail    ELF      1,384 bytes  61d32e1f524d5517722021c66f6a78cae69408eef0222eba29c56231c29c86c9
panic      ELF 13,571,472 bytes  782278158e7eee3a65b36c2e8dc8af8d6a2db5ec15b97cd2007804e1175e42c0
           ISO 18,300,928 bytes  5b8db66c99fcb5392e342e9fbfc80fbfcad41532dab575da3240cfb26bd9891e
release    ELF 12,567,856 bytes  7b70017145e19ddead3ee0d7efd025dd203f2dbf1b5878b5408cd5283b60839f
           ISO 17,297,408 bytes  9c17c2cc9faf444ef389498e1723ebff73b7487008cb743a62ee00a52832c2cc
virtio-blk image   16,777,216 bytes  90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff
```

The persisted image is `build/m19-release/virtio-blk-bios-tcg.img` after boot 2.
Boot 1 formats it and reports `free_blocks=4051 free_inodes=255`; boot 2 reports
`free_blocks=4050 free_inodes=254` and `persistent counter=2`. Both runs are
killed by the expected 120-second timeout (exit 124) after the M18 idle banner.
The normal logs contain QEMU's VT-d diagnostics during the deliberate fault test
and the M11 fuzz test's intentionally malformed frames; these are expected test
inputs, not harness failures. The guarded module fault test adds one deliberate
`#PF` at `0xffffffffdead0000`, which the exception path converts into `-EFAULT`
without a panic. The M16 memory-limit child adds one deliberate ring-3 `#PF` as
it touches beyond its quota; the fault kills only that child and the parent
observes the expected exit status. The ring-3 M13, M14, M15, M16, and M17
workloads fork children as their tests require, producing the expected extra
`user:` records. The M16 workload terminates itself by exceeding the CPU quota,
so `user: pid=14 ... exited status=137` is the expected success path. The M17
workload exits 0 with `m17: ring-3 filesystem-view workload pid=18 exit=0
chroots=9 rootfs=3 denials=6`. M18 adds no process, module, device, or monitor
interaction.

## Recorded M17 matrix

Self-test build: `m17-dev (2026-11-06T06:50:24Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35`; KVM used `-M q35,kernel-irqchip=split` so VT-d interrupt remapping
works. The harness injected `sendkey a` after `m8: input waiting`, removed and
re-added `hot0` at the hotplug request points, injected the two AER errors at
the AER request points, and started `tools/m11-peer.py` on host TCP 39001, UDP
39002, and DNS 39003. M17 installed the fifteenth Limine module
(`/boot/m17test.elf`) but added no new harness injection. All four
configurations used `TIMEOUT=300` and one frozen ISO.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 186/186 | [`m17-bios-tcg.log`](../evidence/stage1/m17-bios-tcg.log) | `8f499e6570d22e7b710886e368a61ff9cd75d2d90661f67e50cd9d3a657976e3` |
| UEFI64 | TCG | PASS, 186/186 | [`m17-uefi-tcg.log`](../evidence/stage1/m17-uefi-tcg.log) | `cc47dada1ccfd5a68e84980cb1b3bdddb366676e7d09349b26cf45f51f157512` |
| BIOS | KVM | PASS, 186/186 | [`m17-bios-kvm.log`](../evidence/stage1/m17-bios-kvm.log) | `37d119db5c1ec26c2ff69b2fa1ead8db0431e45132c12c1de668421e96563750` |
| UEFI64 | KVM | PASS, 186/186 | [`m17-uefi-kvm.log`](../evidence/stage1/m17-uefi-kvm.log) | `fff6ffaafef3107ac5f1020f837fec559a6ce110bda3b05a3dfee9edc6d688a7` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `06:52:36Z` | 186 PASS lines, no FAIL, QEMU exit 35, panic PASS | [`m17-panic-bios-tcg.log`](../evidence/stage1/m17-panic-bios-tcg.log) | `90fbca5ebb5549145867fa3099d1ed1fa705c3d89f38f1183de22994ce4d1bcb` |
| Release persistence boot 1 | `06:53:14Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, fsck clean, sample module loaded, container pool empty with `rootfs=0/0`, tracing default-off | [`m17-release-boot1.log`](../evidence/stage1/m17-release-boot1.log) | `bb72276b721e6e2ad6d9071ed79922788588f271e2a1c1f55e2eb587ea15f67e` |
| Release persistence boot 2 | `06:53:14Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, fsck clean, sample module loaded, container pool empty with `rootfs=0/0`, tracing default-off | [`m17-release-boot2.log`](../evidence/stage1/m17-release-boot2.log) | `828a0fc4fddec71cf0acedf063f12b7e56cf049cd12186147df05f79e5d630ed` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, container `rootfs=0/0` and `per-process chroot and container rootfs seeding active; tracing ready, idling` banner | [`m17-framebuffer.png`](../evidence/stage1/m17-framebuffer.png) | `beb6fe62c447adf5695e3839ea9a88b7d9b46fd9f5fe56e858eda6cc6b530524` |
| Framebuffer serial | release ISO | build banner, `module: copied=15`, container ready line, KFS counter=1, M17 idle banner | [`m17-framebuffer-serial.log`](../evidence/stage1/m17-framebuffer-serial.log) | `834a9e2ac23ce993fc6b6108cc975ba345eae398e423ee27b51eb5ee2baefe3c` |

Peer logs:

| Firmware | Acceleration | Log | SHA-256 |
| --- | --- | --- | --- |
| BIOS | TCG | [`m17-peer-bios-tcg.log`](../evidence/stage1/m17-peer-bios-tcg.log) | `120bcba061e7ac570353fd1e70ba0accd4593ad7c7a0eaeea638cd2583020640` |
| UEFI64 | TCG | [`m17-peer-uefi-tcg.log`](../evidence/stage1/m17-peer-uefi-tcg.log) | `6dc064b91f1825a2e75e9624b7ef24bbd77f0af1f9bf82ecdbe9569d2031693f` |
| BIOS | KVM | [`m17-peer-bios-kvm.log`](../evidence/stage1/m17-peer-bios-kvm.log) | `61e9246733ad620295fb68986d24d1cdbc33da2bfda3b843e5ed7b87bba8abea` |
| UEFI64 | KVM | [`m17-peer-uefi-kvm.log`](../evidence/stage1/m17-peer-uefi-kvm.log) | `babcb39e8340872d2a4f4c8a46cf0c8efccf59fb41aae23a7f2857a7a7d04483` |

Artifacts:

```text
self-test  ELF 13,494,680 bytes  55d1ec1bbb5ed6eac05a6ea3eeee25f6421a25fa2c8a56deb78b6baf28d3b37e
           ISO 18,225,152 bytes  f1df0e95f8f24d3542b3bdddb074b7e93b27f81cbfac3221185caa32c27823c7
init       ELF     20,312 bytes  b6c4722ef6d4627be5c2e5b29aac7b0fb0ad4ab1d4b88c16bc558b1046d95a02
m6test     ELF     40,544 bytes  a135d0e8518987abaff3b5ef2da7f293218ffcc6332f728fbd6de5a9cd78b3f3
m7test     ELF     40,376 bytes  391c6cf14bdede7a3f0ee981fd72e452fbb2aecba9aed575cf67717ef8e0e977
m11test    ELF     46,104 bytes  2036d9655fb3438d21eb9afb6dfe854721c16d9d1e08a5885c43a201da93f209
m13test    ELF     51,104 bytes  35aede9fa5a13bd12539e15c76015ebe487ee7fb09dae893cce21cd08995346a
m14test    ELF     29,792 bytes  70d15394b737823700816036517bfaccda85b8f7874b6e78326218a141a783b6
m15test    ELF     28,416 bytes  33e13d469c2cec495ae6bc39a36c2d6720bddadac941c0a873a993c80499033c
m16test    ELF     60,104 bytes  25ca6160d50c1b8eb79a7458b492badc314370b2a289b453cf953614fc870820
m17test    ELF     65,480 bytes  4d244553d4c2645d6d6d451b09d0bf7866788403d7247deecdd198cfa111e6a3
initramfs  cpio     1,024 bytes  d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
m12sample  ELF      3,336 bytes  788ad8bdc1b4581eb5dbc0d4199687109f98ffa3951c9b8578f770a4237ca8a6
m12fault   ELF      1,400 bytes  07b1ffa74d798198e646b7dfabad2399c12a62c4ba8e476051e7b961ac21a9c5
m12undef   ELF      1,528 bytes  24e9f7bbf63ad435202dd21da38048f138c5300858ae472cf75006550374650e
m12badver  ELF      1,376 bytes  cfad9674962ce55634c8608cdb48f854e3b417648fd046eb50f46084f476ab35
m12fail    ELF      1,384 bytes  61d32e1f524d5517722021c66f6a78cae69408eef0222eba29c56231c29c86c9
panic      ELF 13,494,800 bytes  74157948a6550f8ae682e3127c342d3042ed6e868d37b2662cecd69770ca61e5
           ISO 18,225,152 bytes  4d0c9f8664a9b1543e46669f32e5a5aa426cef3c2af81670bd6a058c4c9c7499
release    ELF 12,511,672 bytes  ef10a6e4e8320c9aca29e59676213ab7d83373820c09baf4553c1d3c473ea44a
           ISO 17,242,112 bytes  fd06dfa73de5070fd617a7f7ede79fe13885acd738d68f1c7e5d3faa1cfff27f
virtio-blk image   16,777,216 bytes  90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff
```

The persisted image is `build/m17-release/virtio-blk-bios-tcg.img` after boot 2.
Boot 1 formats it and reports `free_blocks=4051 free_inodes=255`; boot 2 reports
`free_blocks=4050 free_inodes=254` and `persistent counter=2`. Both runs are
killed by the expected 120-second timeout (exit 124) after the M17 idle banner.
The normal logs contain QEMU's VT-d diagnostics during the deliberate fault test
and the M11 fuzz test's intentionally malformed frames; these are expected test
inputs, not harness failures. The guarded module fault test adds one deliberate
`#PF` at `0xffffffffdead0000`, which the exception path converts into `-EFAULT`
without a panic. The M16 memory-limit child adds one deliberate ring-3 `#PF` as
it touches beyond its quota; the fault kills only that child and the parent
observes the expected exit status. The ring-3 M13 program forks a PID-namespace
child; that fork and the parent's `waitpid` are expected and produce a second
`user:` record. The ring-3 M14 program forks a child to verify scheduler
inheritance and waits for it, producing another expected `user:` record. The
ring-3 M15 program also forks a child, exercises the trace controls and
overwrite path, and reads the rings; its fork/exit and syscall records are
expected. The ring-3 M16 program forks children for the memory and PID quota
checks and finally terminates itself by exceeding the CPU quota, so
`user: pid=14 ... exited status=137` and the `m16: ring-3 container workload
pid=14 exit=137` line are the expected success path, not a crash. The M17
ring-3 workload forks one child to verify chroot inheritance; both processes
exit 0, and `m17: ring-3 filesystem-view workload pid=18 exit=0 chroots=9
rootfs=3 denials=6` is the expected result.

## Recorded M16 matrix

Self-test build: `m16-dev (2026-11-05T10:09:30Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35`; KVM used `-M q35,kernel-irqchip=split` so VT-d interrupt remapping
works. The harness injected `sendkey a` after `m8: input waiting`, removed and
re-added `hot0` at the hotplug request points, injected the two AER errors at
the AER request points, and started `tools/m11-peer.py` on host TCP 39001, UDP
39002, and DNS 39003. M16 installed the fourteenth Limine module
(`/boot/m16test.elf`) but added no new harness injection. The UEFI/KVM
configuration was rerun once with `TIMEOUT=420` after an earlier attempt hit the
M11 network timeout; the rerun passed 180/180 with no source changes.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 180/180 | [`m16-bios-tcg.log`](../evidence/stage1/m16-bios-tcg.log) | `9957d29d006b7ab87820bdacccd30c47217707766257c72c5f3619c90a9e7bbb` |
| UEFI64 | TCG | PASS, 180/180 | [`m16-uefi-tcg.log`](../evidence/stage1/m16-uefi-tcg.log) | `e4c4222a03e171ccb9bad37839cc3ab2ad63ac9612ebb94cf0953625f3c690a6` |
| BIOS | KVM | PASS, 180/180 | [`m16-bios-kvm.log`](../evidence/stage1/m16-bios-kvm.log) | `c6ec8b846345133e9809fd03d5b2b2bacc201aaaaa5138cc1a8585a684851177` |
| UEFI64 | KVM | PASS, 180/180 | [`m16-uefi-kvm.log`](../evidence/stage1/m16-uefi-kvm.log) | `33dc1f1bc72639fbd05377ff005dada43a7aa2646b48a2bed2770376aade73d4` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `10:11:27Z` | 180 PASS lines, no FAIL, QEMU exit 35, panic PASS | [`m16-panic-bios-tcg.log`](../evidence/stage1/m16-panic-bios-tcg.log) | `c903fc2bb2df8407c51298bf5a96c868a20a7db8fdc379b942ac662b251fd4c7` |
| Release persistence boot 1 | `10:12:11Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, fsck clean, sample module loaded, container pool empty, tracing default-off | [`m16-release-boot1.log`](../evidence/stage1/m16-release-boot1.log) | `ae489c86d9c197f3cb9643fd5e3d2e42243e980367302401a07d6b85c54d5d61` |
| Release persistence boot 2 | `10:12:11Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, fsck clean, sample module loaded, container pool empty, tracing default-off | [`m16-release-boot2.log`](../evidence/stage1/m16-release-boot2.log) | `75654e284654f410627901d209e826532a5518099ecc8746e2dd7fbc5c355c51` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, container/trace report and `container core ready; tracing ready, idling` banner | [`m16-framebuffer.png`](../evidence/stage1/m16-framebuffer.png) | `7738a4d55735d39d54f26a2883ecdb99dcb9757aca9c9000ac542f6796c33ba3` |
| Framebuffer serial | release ISO | build banner, container ready line, KFS counter=1, M16 idle banner | [`m16-framebuffer-serial.log`](../evidence/stage1/m16-framebuffer-serial.log) | `96df78c84052218a5d10bf4f243a8186afc9c1bf769141a6031b7332c0ef432e` |

Peer logs:

| Firmware | Acceleration | Log | SHA-256 |
| --- | --- | --- | --- |
| BIOS | TCG | [`m16-peer-bios-tcg.log`](../evidence/stage1/m16-peer-bios-tcg.log) | `9cb3641a7ef040207e0b90e551393c40b68bfb37be56e452923eed3bc7416727` |
| UEFI64 | TCG | [`m16-peer-uefi-tcg.log`](../evidence/stage1/m16-peer-uefi-tcg.log) | `522bcafca6a5da8669daca0c9f541d7c9eebece73944383a6e53d587dc34b010` |
| BIOS | KVM | [`m16-peer-bios-kvm.log`](../evidence/stage1/m16-peer-bios-kvm.log) | `94703069f32cb8bf90666477995db8efe6f6881570b095a59e1d196d14a87f8a` |
| UEFI64 | KVM | [`m16-peer-uefi-kvm.log`](../evidence/stage1/m16-peer-uefi-kvm.log) | `54e98ee22ff763f066c327c10386dae6c393a0ab199875812c2925d0754f7be3` |

Artifacts:

```text
self-test  ELF 13,400,968 bytes  14c89683a9bd11a867a863175170184455870c7d511b4061fd91620cfc2731bf
           ISO 18,065,408 bytes  b351e8efd9180f41dd54c99a2c37a04745605425abfed2337b54735e1e936086
init       ELF     20,312 bytes  82adab84330f3642075347e33d3dd2c9fac7963917005e8430464dc23cdead04
m6test     ELF     40,544 bytes  4931d17ac34afb0d4eb23b6e7a7a4fdd53e28f7e0a1ea0abc6fa2e8e5f1161f0
m7test     ELF     40,376 bytes  844776dc4374f0dc494a9a500d7d2681ba018dead5a107e10b03d6242225c62b
m11test    ELF     46,104 bytes  c5b71c784c18c8df369ee0944c7131ab0316a0cda615a537e80a373674238166
m13test    ELF     51,096 bytes  8a08708c3878da6b653b4809d3bb04885abdb255548ef5073391c21690d5525a
m14test    ELF     29,792 bytes  627e4d0c810132cfca6dc921fc685cba237bf5731ca19a3e25fb4d501be054b7
m15test    ELF     28,416 bytes  807700c4f7203ec0aa6cd7c29fedfd655a6766f72d12aaceeee0576303c08b98
m16test    ELF     60,080 bytes  f374d0eec3b07dd5f8fbccecbb6b7079844709015e743ab7e370ef6ea8cd3c81
initramfs  cpio     1,024 bytes  d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
m12sample  ELF      3,336 bytes  788ad8bdc1b4581eb5dbc0d4199687109f98ffa3951c9b8578f770a4237ca8a6
m12fault   ELF      1,400 bytes  07b1ffa74d798198e646b7dfabad2399c12a62c4ba8e476051e7b961ac21a9c5
m12undef   ELF      1,528 bytes  24e9f7bbf63ad435202dd21da38048f138c5300858ae472cf75006550374650e
m12badver  ELF      1,376 bytes  cfad9674962ce55634c8608cdb48f854e3b417648fd046eb50f46084f476ab35
m12fail    ELF      1,384 bytes  61d32e1f524d5517722021c66f6a78cae69408eef0222eba29c56231c29c86c9
panic      ELF 13,401,096 bytes  a98362396eb601797442655e430f9d9ac87a7e2d18717cfc53b9b3034d0910a0
           ISO 18,065,408 bytes  468053e595a295c1e1c8962a512183ae93d34f568cedbd8796cc0c63efb8fbed
release    ELF 12,462,432 bytes  45664bd5498b5425334c0550c7b1c151c613db56901b0f8fbd55458ee1f4c227
           ISO 17,127,424 bytes  a4bee9fd29bae0c2e79f12481079469ff0a98af0f10cc60cd9e3ba2e2908dd8e
virtio-blk image   16,777,216 bytes  90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff
```

The persisted image is `build/m16-release/virtio-blk-bios-tcg.img` after boot 2.
Boot 1 formats it and reports `free_blocks=4051 free_inodes=255`; boot 2 reports
`free_blocks=4050 free_inodes=254` and `persistent counter=2`. Both runs are
killed by the expected 120-second timeout (exit 124) after the M16 idle banner.
The normal logs contain QEMU's VT-d diagnostics during the deliberate fault test
and the M11 fuzz test's intentionally malformed frames; these are expected test
inputs, not harness failures. The guarded module fault test adds one deliberate
`#PF` at `0xffffffffdead0000`, which the exception path converts into `-EFAULT`
without a panic. The M16 memory-limit child adds one deliberate ring-3 `#PF` as
it touches beyond its quota; the fault kills only that child and the parent
observes the expected exit status. The ring-3 M13 program forks a PID-namespace
child; that fork and the parent's `waitpid` are expected and produce a second
`user:` record. The ring-3 M14 program forks a child to verify scheduler
inheritance and waits for it, producing another expected `user:` record. The
ring-3 M15 program also forks a child, exercises the trace controls and
overwrite path, and reads the rings; its fork/exit and syscall records are
expected. The ring-3 M16 program forks children for the memory and PID quota
checks and finally terminates itself by exceeding the CPU quota, so
`user: pid=14 ... exited status=137` and the `m16: ring-3 container workload
pid=14 exit=137` line are the expected success path, not a crash.

## Recorded M15 matrix (retained)

Self-test build: `m15-dev (2026-11-04T16:58:44Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35`; KVM used `-M q35,kernel-irqchip=split` so VT-d interrupt remapping
works. The harness injected `sendkey a` after `m8: input waiting`, removed and
re-added `hot0` at the hotplug request points, injected the two AER errors at
the AER request points, and started `tools/m11-peer.py` on host TCP 39001, UDP
39002, and DNS 39003. M15 installed the thirteenth Limine module
(`/boot/m15test.elf`) but added no new harness injection.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 172/172 | [`m15-bios-tcg.log`](../evidence/stage1/m15-bios-tcg.log) | `3670088cb28de501f6ca52e8ccd0b9985aa42585c085427405d11a2dc187cd0f` |
| UEFI64 | TCG | PASS, 172/172 | [`m15-uefi-tcg.log`](../evidence/stage1/m15-uefi-tcg.log) | `42e6b3a799b146c3333c3f388bc2291372baf0ab8d84c8b587e9fa6c14ead2ca` |
| BIOS | KVM | PASS, 172/172 | [`m15-bios-kvm.log`](../evidence/stage1/m15-bios-kvm.log) | `2badd07bd76f37d437a6200f43c2ddece79eb8b589befbe147925d74a8b3dd2e` |
| UEFI64 | KVM | PASS, 172/172 | [`m15-uefi-kvm.log`](../evidence/stage1/m15-uefi-kvm.log) | `c6356c189eddc88c04bb7de17c0b87d4b47097d268913cbdd2fd37e98b30c88f` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `17:00:58Z` | 172 PASS lines, no FAIL, QEMU exit 35, panic PASS | [`m15-panic-bios-tcg.log`](../evidence/stage1/m15-panic-bios-tcg.log) | `890bd85fe6b410358a6ee632886273e7e9940525d8ae866e091b33bfdfa0526b` |
| Release persistence boot 1 | `17:01:46Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, fsck clean, sample module loaded, tracing default-off | [`m15-release-boot1.log`](../evidence/stage1/m15-release-boot1.log) | `b98533fa08762aede001d1eb4bd24888357e49f5bd38039cacd9b50ebe628404` |
| Release persistence boot 2 | `17:01:46Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, fsck clean, sample module loaded, tracing default-off | [`m15-release-boot2.log`](../evidence/stage1/m15-release-boot2.log) | `d17caa18dda764cf539d4898e3a9a41db15cbddb0bef1818b64f95be957bbe3f` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, trace report and `tracing ready, idling` banner | [`m15-framebuffer.png`](../evidence/stage1/m15-framebuffer.png) | `7be862576f08a577f469299efdd4b3dc3e173dfc86325d6500d9e23c2cac9631` |
| Framebuffer serial | release ISO | build banner, M15 trace report, module load, KFS counter=1, M15 idle banner | [`m15-framebuffer-serial.log`](../evidence/stage1/m15-framebuffer-serial.log) | `8936abbe387e1d13dd11684c0fc066534b33828e9fb47f5049cb11fcef442557` |

Peer logs:

| Firmware | Acceleration | Log | SHA-256 |
| --- | --- | --- | --- |
| BIOS | TCG | [`m15-peer-bios-tcg.log`](../evidence/stage1/m15-peer-bios-tcg.log) | `71659b489b856c3a29b96d69dd8a1f3dc09bb552824a50f64b41923d05fd9245` |
| UEFI64 | TCG | [`m15-peer-uefi-tcg.log`](../evidence/stage1/m15-peer-uefi-tcg.log) | `107263840e7f3d69303e55da1480cd634748a0e1ae470d01598019372a0ba148` |
| BIOS | KVM | [`m15-peer-bios-kvm.log`](../evidence/stage1/m15-peer-bios-kvm.log) | `b9b2851634f7e5753318ca55c642627e5efab54c221cda003aafd23ce360aa0e` |
| UEFI64 | KVM | [`m15-peer-uefi-kvm.log`](../evidence/stage1/m15-peer-uefi-kvm.log) | `0eb83843cfac11f0956ac3a5d8920125cc138fe118e64721ab1623ef9ffe9137` |

Artifacts:

```text
self-test  ELF 13,177,624 bytes  7c9f1037231b9a12032c8d8b4ce3af7b6d12e4700662f5eae776ca2561e6cf0f
           ISO 17,780,736 bytes  98d2960869f798f8d2ba56ec9ea4385f39c16d99d7a2ed184a423f9b7a23d6ca
init       ELF     20,312 bytes  6030036b70eb01bde6e522980083239e25db358346e7372a5d65d88c518a3c7c
m6test     ELF     40,544 bytes  d3d9009a4647e902248d32e4d9a2e9831ab121a2faf22fe39043bb7dca49ae4e
m7test     ELF     40,376 bytes  5199fb7338ed7460e4b39374a260629342d0d600e26f6ea2a11a98b85055e576
m11test    ELF     46,104 bytes  a4e1c2b6d22ffeaa4d1296e0c65f5664ddd7e7906da3155c2aec6d70106adf9f
m13test    ELF     51,096 bytes  0bffcbfcffeddbf9b742e905a9c6aba770fa06b01d4bb8ba8284c71a3799e0ca
m14test    ELF     29,792 bytes  c7f44bd7d877c9856bf687645f5bf805e3aac364c131c4b4a3ee7b499ee99b94
m15test    ELF     28,416 bytes  cbc4543545def9df72b03d1d01de3f8f8e20b19e3d56f8f2f22246ab7982b0c6
initramfs  cpio     1,024 bytes  d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
m12sample  ELF      3,336 bytes  788ad8bdc1b4581eb5dbc0d4199687109f98ffa3951c9b8578f770a4237ca8a6
m12fault   ELF      1,400 bytes  07b1ffa74d798198e646b7dfabad2399c12a62c4ba8e476051e7b961ac21a9c5
m12undef   ELF      1,528 bytes  24e9f7bbf63ad435202dd21da38048f138c5300858ae472cf75006550374650e
m12badver  ELF      1,376 bytes  cfad9674962ce55634c8608cdb48f854e3b417648fd046eb50f46084f476ab35
m12fail    ELF      1,384 bytes  61d32e1f524d5517722021c66f6a78cae69408eef0222eba29c56231c29c86c9
panic      ELF 13,177,744 bytes  31f6171d6d5c5c74bf4566be2bbe5cf6abca1c599692ab1015b43d3de18940c9
           ISO 17,780,736 bytes  06225936f09c09432dacb00e9cd5ffddc360f4fd09b765647c073b87476a3c61
release    ELF 12,290,192 bytes  cc2a54cdf166b88d8c8370d637efc261b586c4292154ac6867f7ceaf4a7b0930
           ISO 16,893,952 bytes  c1d135f6c7b2bc310a3d83d00658318aeaa4f1eed4deb775ef9ba7aff8041505
virtio-blk image   16,777,216 bytes  90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff
```

The persisted image is `build/release/virtio-blk-bios-tcg.img` after boot 2.
Boot 1 formats it and reports `free_blocks=4051 free_inodes=255`; boot 2 reports
`free_blocks=4050 free_inodes=254` and `persistent counter=2`. Both runs are
killed by the expected 120-second timeout (exit 124) after the M15 idle banner.
The normal logs contain QEMU's VT-d diagnostics during the deliberate fault test
and the M11 fuzz test's intentionally malformed frames; these are expected test
inputs, not harness failures. The guarded module fault test adds one deliberate
`#PF` at `0xffffffffdead0000`, which the exception path converts into `-EFAULT`
without a panic. The ring-3 M13 program forks a PID-namespace child; that fork
and the parent's `waitpid` are expected and produce a second `user:` record. The
ring-3 M14 program forks a child to verify scheduler inheritance and waits for
it, producing another expected `user:` record. The ring-3 M15 program also forks
a child, exercises the trace controls and overwrite path, and reads the rings;
its fork/exit and syscall records are expected.

## Recorded M14 matrix (retained)

Self-test build: `m14-dev (2026-11-04T09:00:05Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35`; KVM used `-M q35,kernel-irqchip=split` so VT-d interrupt remapping
works. The harness injected `sendkey a` after `m8: input waiting`, removed and
re-added `hot0` at the hotplug request points, injected the two AER errors at
the AER request points, and started `tools/m11-peer.py` on host TCP 39001, UDP
39002, and DNS 39003. M14 installed the twelfth Limine module
(`/boot/m14test.elf`) but added no new harness injection.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 162/162 | [`m14-bios-tcg.log`](../evidence/stage1/m14-bios-tcg.log) | `c1d34d9cb873f428f1cf4ab6a2c54e606540a3fd11a8f35d3cd48a67e46f3bbd` |
| UEFI64 | TCG | PASS, 162/162 | [`m14-uefi-tcg.log`](../evidence/stage1/m14-uefi-tcg.log) | `426e336ccbdbc781acd6a253fdb80560cb7c4dfc9fd263a0ede7619ce431e993` |
| BIOS | KVM | PASS, 162/162 | [`m14-bios-kvm.log`](../evidence/stage1/m14-bios-kvm.log) | `b85765b9f1a52e38a08b65e870a1523ce35833d5c0c06820c7e3e03cddec216b` |
| UEFI64 | KVM | PASS, 162/162 | [`m14-uefi-kvm.log`](../evidence/stage1/m14-uefi-kvm.log) | `fe0fa987eca2a022a29159855e47533e7e1623f4a0bf3c26e8e95396334fd4e3` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `09:02:01Z` | 162 PASS lines, no FAIL, QEMU exit 35, panic PASS | [`m14-panic-bios-tcg.log`](../evidence/stage1/m14-panic-bios-tcg.log) | `957defd5b079d3ef9aed88208cbfab2cb1d5f3514431b52ab91d165cb64f8a1a` |
| Release persistence boot 1 | `09:02:45Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, fsck clean, sample module loaded | [`m14-release-boot1.log`](../evidence/stage1/m14-release-boot1.log) | `dc98d5285d6b95f49c33fc6cd83f522927af197881fefd80aa0bafde8f538907` |
| Release persistence boot 2 | `09:02:45Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, fsck clean, sample module loaded | [`m14-release-boot2.log`](../evidence/stage1/m14-release-boot2.log) | `fea70985e2d8033b030452fef8645e987878d296e6e074248e7bf4e7704817f7` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, EEVDF startup and `EEVDF scheduler active on 4 CPUs` idle banner | [`m14-framebuffer.png`](../evidence/stage1/m14-framebuffer.png) | `f76085400b018900714bfc0c637d33eab794f8cefccd784c179723fb22c22652` |
| Framebuffer serial | release ISO | build banner, EEVDF lines, module load, KFS counter=1, M14 idle banner | [`m14-framebuffer-serial.log`](../evidence/stage1/m14-framebuffer-serial.log) | `e4ada4795b663ef46d06330cf80fc5ca914b1e0dd356dda2470a89e1208eeffd` |

Peer logs:

| Firmware | Acceleration | Log | SHA-256 |
| --- | --- | --- | --- |
| BIOS | TCG | [`m14-peer-bios-tcg.log`](../evidence/stage1/m14-peer-bios-tcg.log) | `a3fdc4e7ee74e8400b97fd22512863881f6938201526500ed33671d5b977cce6` |
| UEFI64 | TCG | [`m14-peer-uefi-tcg.log`](../evidence/stage1/m14-peer-uefi-tcg.log) | `47d2fdbcf2569c06018c8cd2f12ddf70a5745719dc97a09eb89b97e4943ba506` |
| BIOS | KVM | [`m14-peer-bios-kvm.log`](../evidence/stage1/m14-peer-bios-kvm.log) | `3fd59dda695169deb153f45d484313b6213e3a4cb04f4611a2d9975e304a798e` |
| UEFI64 | KVM | [`m14-peer-uefi-kvm.log`](../evidence/stage1/m14-peer-uefi-kvm.log) | `10a7c29f062a3458fd9798e69cde4d0c23491ca5ec4e9a640081f18bae4e476c` |

Artifacts:

```text
self-test  ELF 12,940,816 bytes  62cc0c6d786a911ed79229a0d38483ec731ab8efe0c7ddef568ff9bd36f02831
           ISO 17,512,448 bytes  5dbf7436a4b542b3838dee6148a0adf0f15e82626c2557079da9d1cb4c858d96
init       ELF     20,032 bytes  77a0c53b9f8628e7a62f46377f4bed63f143ebd7bb154166d3bd4a59934c8c25
m6test     ELF     40,264 bytes  b1e613056e38a356082dc19fe8ff907ae6c8dce53befdacef68430f8017ec6a7
m7test     ELF     40,112 bytes  e767ebdd347a481a9c0980170b4fbefca2258dc364ebfb72fbb0a30b207c500a
m11test    ELF     45,832 bytes  39a08590d698d7df363b9b50cc45c0ed5ba3f4b4fe217372977c003e33a7141b
m13test    ELF     50,824 bytes  21feb1eb2905ee00fca3cd1292bdd6eba9b8194c253f94bac6549098da2a565e
m14test    ELF     29,528 bytes  a2567fde616bb744cc49e4da0474cd26569e9f312686000250c63f743aea98cd
initramfs  cpio     1,024 bytes  d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
m12sample  ELF      3,336 bytes  788ad8bdc1b4581eb5dbc0d4199687109f98ffa3951c9b8578f770a4237ca8a6
m12fault   ELF      1,400 bytes  07b1ffa74d798198e646b7dfabad2399c12a62c4ba8e476051e7b961ac21a9c5
m12undef   ELF      1,528 bytes  24e9f7bbf63ad435202dd21da38048f138c5300858ae472cf75006550374650e
m12badver  ELF      1,376 bytes  cfad9674962ce55634c8608cdb48f854e3b417648fd046eb50f46084f476ab35
m12fail    ELF      1,384 bytes  61d32e1f524d5517722021c66f6a78cae69408eef0222eba29c56231c29c86c9
panic      ELF 12,940,960 bytes  604fb86328cfbbc0fc6d8be4c4bec9d5292b865e3e9cc6a56d318662666a2a62
           ISO 17,512,448 bytes  1892025556742bf9d9838e9dd86ba5f60424cc5999101fd01e9e008758fdfbcc
release    ELF 12,137,544 bytes  a2a2b500129ace517366fd1a49876d51f1f0693ed30749dea6e57ba7b763728b
           ISO 16,709,632 bytes  dcb42ce5b07cb0dff1d324f8d6ae7ccf6d7cc5a76a8455a8be19a4d52d20985e
virtio-blk image   16,777,216 bytes  90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff
```

The persisted image is `build/release/virtio-blk-bios-tcg.img` after boot 2.
Boot 1 formats it and reports `free_blocks=4051 free_inodes=255`; boot 2 reports
`free_blocks=4050 free_inodes=254` and `persistent counter=2`. Both runs are
killed by the expected 120-second timeout (exit 124) after the M14 idle banner.
The normal logs contain QEMU's VT-d diagnostics during the deliberate fault test
and the M11 fuzz test's intentionally malformed frames; these are expected test
inputs, not harness failures. The guarded module fault test adds one deliberate
`#PF` at `0xffffffffdead0000`, which the exception path converts into `-EFAULT`
without a panic. The ring-3 M13 program forks a PID-namespace child; that fork
and the parent's `waitpid` are expected and produce a second `user:` record. The
ring-3 M14 program forks a child to verify scheduler inheritance and waits for
it, producing another expected `user:` record.

## Recorded M13 matrix (retained)

Self-test build: `m13-dev (2026-11-03T10:19:12Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35`; KVM used `-M q35,kernel-irqchip=split` so VT-d interrupt remapping
works. The harness injected `sendkey a` after `m8: input waiting`, removed and
re-added `hot0` at the hotplug request points, injected the two AER errors at
the AER request points, and started `tools/m11-peer.py` on host TCP 39001, UDP
39002, and DNS 39003. M13 installed the eleventh Limine module
(`/boot/m13test.elf`) but added no new harness injection.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 154/154 | [`m13-bios-tcg.log`](../evidence/stage1/m13-bios-tcg.log) | `7781bff94fffa359bbb307123485d3dbc99fe1e84138448b82d7d135471349c8` |
| UEFI64 | TCG | PASS, 154/154 | [`m13-uefi-tcg.log`](../evidence/stage1/m13-uefi-tcg.log) | `30f1ffcbb19480d6999d05bcc7290145c106d857a11751f909dd7e27e62c90e2` |
| BIOS | KVM | PASS, 154/154 | [`m13-bios-kvm.log`](../evidence/stage1/m13-bios-kvm.log) | `2a485eb9fa9a0ddafa776ac53cb8edf237a623ab42c6ec93ee557b0b7bc98a36` |
| UEFI64 | KVM | PASS, 154/154 | [`m13-uefi-kvm.log`](../evidence/stage1/m13-uefi-kvm.log) | `0ac44650823dc019cc69430f1dbe59deeab3822d725c2d73dc1222143c8f779a` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `10:21:59Z` | 154 PASS lines, no FAIL, QEMU exit 35, panic PASS | [`m13-panic-bios-tcg.log`](../evidence/stage1/m13-panic-bios-tcg.log) | `9686d6dbb913b78087314257597760adfda9270b6157308acf0ac7441725c896` |
| Release persistence boot 1 | `10:22:58Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, fsck clean, sample module loaded | [`m13-release-boot1.log`](../evidence/stage1/m13-release-boot1.log) | `3346e6463f8b2bce40c389bc0744fe9ba9e766709aad8241116d6b25cff0b7e9` |
| Release persistence boot 2 | `10:22:58Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, fsck clean, sample module loaded | [`m13-release-boot2.log`](../evidence/stage1/m13-release-boot2.log) | `c45e1fde18b62bafb01bf40325d3347c8abd99d65c197fa428d298c33862ce75` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, namespace/IPC lines, `user/mount/PID/network/UTS/IPC namespaces active` | [`m13-framebuffer.png`](../evidence/stage1/m13-framebuffer.png) | `00c951718b09242706df056d0f4cf33f6283efd16cb4365a1d5eeceda7162667` |
| Framebuffer serial | release ISO | build banner, namespace/IPC lines, module load, KFS counter=1, M13 idle banner | [`m13-framebuffer-serial.log`](../evidence/stage1/m13-framebuffer-serial.log) | `f225e6dbdc25341d9ac221cd746cbf9c17afda4441f7137da690ce466b3a0adb` |

Peer logs:

| Firmware | Acceleration | Log | SHA-256 |
| --- | --- | --- | --- |
| BIOS | TCG | [`m13-peer-bios-tcg.log`](../evidence/stage1/m13-peer-bios-tcg.log) | `e8bfd25bba9e1f908bde6950538f5aec154febb90843e92c640fc0542b66a675` |
| UEFI64 | TCG | [`m13-peer-uefi-tcg.log`](../evidence/stage1/m13-peer-uefi-tcg.log) | `1deeba9659d64d2dabb27715e1aaa47f2fd8c5eec6569acd8fb108909104bdfb` |
| BIOS | KVM | [`m13-peer-bios-kvm.log`](../evidence/stage1/m13-peer-bios-kvm.log) | `a7d6fc468d82cbad3595ddbe0b000468d126a4665d4ad3150b5be4464aa6c256` |
| UEFI64 | KVM | [`m13-peer-uefi-kvm.log`](../evidence/stage1/m13-peer-uefi-kvm.log) | `48f19a559ffc5e113cb99dfef1d19aa17d0f59028337de55d5328b683ee1ea5a` |

Artifacts:

```text
self-test  ELF 12,837,168 bytes  0d4a893ecfbe6eed6be5866ca2511f504f652a9583576502ac594da796a28889
           ISO 17,379,328 bytes  bebc4a2373378f30ffb2d8f269a2fb6cf1a7e65943f59658c9147d6793046a72
init       ELF     20,032 bytes  2d94e3d29f281971017ecb100199c4d900afabacf606e00b4b772d693b14ad62
m6test     ELF     40,256 bytes  c8795b919b903bdae83c33e3053d302bded49ea239a6f4738c498b6b6c8cffc5
m7test     ELF     40,096 bytes  fdc0ef7c4173f20072581be6314d32e6d6658952eb2bf61c69ef794724cce1c1
m11test    ELF     45,792 bytes  cabf8527b129f6125a3cb78565fb9f35a1fdf487f39e6cba051bf3b398c17d2d
m13test    ELF     50,816 bytes  9266f3eda6e9089ef2961dba2a740922db7d94eb11a290dc4cfc8fa1bbac9b1f
initramfs  cpio     1,024 bytes  d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
m12sample  ELF      3,336 bytes  788ad8bdc1b4581eb5dbc0d4199687109f98ffa3951c9b8578f770a4237ca8a6
m12fault   ELF      1,400 bytes  07b1ffa74d798198e646b7dfabad2399c12a62c4ba8e476051e7b961ac21a9c5
m12undef   ELF      1,528 bytes  24e9f7bbf63ad435202dd21da38048f138c5300858ae472cf75006550374650e
m12badver  ELF      1,376 bytes  cfad9674962ce55634c8608cdb48f854e3b417648fd046eb50f46084f476ab35
m12fail    ELF      1,384 bytes  61d32e1f524d5517722021c66f6a78cae69408eef0222eba29c56231c29c86c9
panic      ELF 12,837,304 bytes  871b79f8dd9674d12daaf582647c13f751dbfcd2f771865c586c1a413800842d
           ISO 17,379,328 bytes  adac6af048575835d2edb455a2339d08e6bef8657bfae36e3f1f44357d272791
release    ELF 12,111,112 bytes  00921d59d6bc011de700e30b5004a15873614176905c74acf39dea91ce731c83
           ISO 16,652,288 bytes  732c8e5dfdae126f42910052498b37690046f7f884b48db5bf4ee14dd1a672fb
virtio-blk image   16,777,216 bytes  90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff
```

The persisted image is `build/release/virtio-blk-bios-tcg.img` after boot 2.
Boot 1 formats it and reports `free_blocks=4051 free_inodes=255`; boot 2 reports
`free_blocks=4050 free_inodes=254` and `persistent counter=2`. Both runs are
killed by the expected 120-second timeout (exit 124) after the M13 idle banner.
The normal logs contain QEMU's VT-d diagnostics during the deliberate fault test
and the M11 fuzz test's intentionally malformed frames; these are expected test
inputs, not harness failures. The guarded module fault test adds one deliberate
`#PF` at `0xffffffffdead0000`, which the exception path converts into `-EFAULT`
without a panic. The ring-3 M13 program forks a PID-namespace child; that fork
and the parent's `waitpid` are expected and produce a second `user:` record.

## Recorded M12 matrix

Self-test build: `m12-dev (2026-11-01T16:44:23Z)`. Every boot used `-smp 4`,
the harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh
16 MiB virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35`; KVM used `-M q35,kernel-irqchip=split` so VT-d interrupt remapping
works. The harness injected `sendkey a` after `m8: input waiting`, removed and
re-added `hot0` at the hotplug request points, injected the two AER errors at
the AER request points, and started `tools/m11-peer.py` on host TCP 39001, UDP
39002, and DNS 39003. M12 installed five additional Limine modules but added
no new harness injection.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 145/145 | [`m12-bios-tcg.log`](../evidence/stage1/m12-bios-tcg.log) | `ba82ba7d56c4d587afcadc29c458d267cfeb801eaa22cec755e0759b651d2fbd` |
| UEFI64 | TCG | PASS, 145/145 | [`m12-uefi-tcg.log`](../evidence/stage1/m12-uefi-tcg.log) | `3ac2e3bc95a18eee90b8f46a8f993075c2a9ee7fb44d10e0a070dac90803521a` |
| BIOS | KVM | PASS, 145/145 | [`m12-bios-kvm.log`](../evidence/stage1/m12-bios-kvm.log) | `f868f76ac695abfee06213dc106d5735b7da6f9426148cbb943d2821273d1441` |
| UEFI64 | KVM | PASS, 145/145 | [`m12-uefi-kvm.log`](../evidence/stage1/m12-uefi-kvm.log) | `0c8e9e0a2ec78b4091823fbf5b05ad652dff72cde41cdb2b97ffe3e74007a0e6` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `16:46:41Z` | 145 PASS lines, no FAIL, QEMU exit 35, panic PASS | [`m12-panic-bios-tcg.log`](../evidence/stage1/m12-panic-bios-tcg.log) | `d32d5e6571d295cabd0f35a8b27c2f1c69efa25c0d2abbc38b17007147f1288f` |
| Release persistence boot 1 | `16:47:21Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, fsck clean, sample module loaded | [`m12-release-boot1.log`](../evidence/stage1/m12-release-boot1.log) | `cd52ca82d8d272458a1bbc89ccde33c4c2f8e4c8edd6e47f9b462562292cf09f` |
| Release persistence boot 2 | `16:47:21Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, fsck clean, sample module loaded | [`m12-release-boot2.log`](../evidence/stage1/m12-release-boot2.log) | `7154b216dd78b2289a9228e98602526d6ef4b68594f9da497658ba30967b9896` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, module load/loader report, `loadable modules active` | [`m12-framebuffer.png`](../evidence/stage1/m12-framebuffer.png) | `295eb8cf6db231c206307f0367b1f9e371c4deec8ffd600178ed7b9a3dc47068` |
| Framebuffer serial | release ISO | build banner, module load, KFS counter=1, M12 idle banner | [`m12-framebuffer-serial.log`](../evidence/stage1/m12-framebuffer-serial.log) | `b4f0632e50db1800b3d8f7f225c8dc3adf261e8317902a0d5f6b39b2988f46e8` |

Peer logs:

| Firmware | Acceleration | Log | SHA-256 |
| --- | --- | --- | --- |
| BIOS | TCG | [`m12-peer-bios-tcg.log`](../evidence/stage1/m12-peer-bios-tcg.log) | `cd04f5c69e1928375d8595dbb89a1a151d7a245dcbf0e220091876b29eab4a29` |
| UEFI64 | TCG | [`m12-peer-uefi-tcg.log`](../evidence/stage1/m12-peer-uefi-tcg.log) | `9e00b98e505265f5e2ac135ab45d91affb31ebba0fa34d3d7164175b4cacbc3a` |
| BIOS | KVM | [`m12-peer-bios-kvm.log`](../evidence/stage1/m12-peer-bios-kvm.log) | `676558c8b2366124426f328b81b1a636c8887685e9cbf89828a7ee5a7d9a83da` |
| UEFI64 | KVM | [`m12-peer-uefi-kvm.log`](../evidence/stage1/m12-peer-uefi-kvm.log) | `be1dbaaf19675797f1e933a103351215691c614198a3f6b941f06aaab43e881c` |

Artifacts:

```text
self-test  ELF 12,464,824 bytes  4d1d2219e1f5e0b1d8dd65249bb4799b5b5ed7057a04de1e18811eb2631ab6a9
           ISO 16,955,392 bytes  5eeb4718d23d1ce52097b056f19e1f87c48259cfa2217a45580913ea3d953348
init       ELF     20,016 bytes  ee98f0d76dc5195e6c92c31e1690bb60be86b4f76ee13edc25ac85cfa53c19df
m6test     ELF     40,216 bytes  fc65095a89f1789c106a906c41668dec9eb471123b0af67d3c40e0428393a2cd
m7test     ELF     40,080 bytes  b5fb8266dfb0e0d99515bb61472e34859bc17cb1da6fabdee38385641bd71cdf
m11test    ELF     45,744 bytes  112a1342195f5d20a78bff63a3db56117dd6389f333b8ea164277f2c9ad9679d
initramfs  cpio     1,024 bytes  d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
m12sample  ELF      3,336 bytes  788ad8bdc1b4581eb5dbc0d4199687109f98ffa3951c9b8578f770a4237ca8a6
m12fault   ELF      1,400 bytes  07b1ffa74d798198e646b7dfabad2399c12a62c4ba8e476051e7b961ac21a9c5
m12undef   ELF      1,528 bytes  24e9f7bbf63ad435202dd21da38048f138c5300858ae472cf75006550374650e
m12badver  ELF      1,376 bytes  cfad9674962ce55634c8608cdb48f854e3b417648fd046eb50f46084f476ab35
m12fail    ELF      1,384 bytes  61d32e1f524d5517722021c66f6a78cae69408eef0222eba29c56231c29c86c9
panic      ELF 12,464,968 bytes  310c3d25dbd55e6f501af731d6788bb698ba79662cbdab1720b73b2cd3c009cc
           ISO 16,955,392 bytes  b40507d7924c8e09d76f7f48cfeb6552460cff032f64b0eccd66e447c1a1192c
release    ELF 11,797,592 bytes  432a7eec92726b15b5da2bec11050691a59801f2c4e3309e8a3292cf4e50b7bd
           ISO 16,287,744 bytes  00d1696c72b7a354a164ef44abe279350f100265149143a6ac346735e82960ca
virtio-blk image   16,777,216 bytes  90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff
```

The persisted image is `build/m12-release/virtio-blk-bios-tcg.img` after boot
2. Boot 1 formats it and reports `free_blocks=4051 free_inodes=255`; boot 2
reports `free_blocks=4050 free_inodes=254` and `persistent counter=2`. Both
runs are killed by the expected 120-second timeout (exit 124) after the M12
idle banner. The normal logs contain QEMU's VT-d diagnostics during the
deliberate fault test and the M11 fuzz test's intentionally malformed frames;
these are expected test inputs, not harness failures. The guarded module fault
test adds one deliberate `#PF` at `0xffffffffdead0000`, which the exception
path converts into `-EFAULT` without a panic.

## Recorded M11 matrix

Self-test build: `m11-dev (2026-11-01T09:52:50Z)`. Every boot used `-smp 4`, the
harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh 16 MiB
virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. The bridge
e1000 (`net1`) carried host-forwarded TCP 39004 and UDP 39005. TCG used plain
`-M q35`; KVM used `-M q35,kernel-irqchip=split` so VT-d interrupt remapping
works. The harness injected `sendkey a` after `m8: input waiting`, removed and
re-added `hot0` at the hotplug request points, injected the two AER errors at
the AER request points, and started `tools/m11-peer.py` on host TCP 39001, UDP
39002, and DNS 39003.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 136/136 | [`m11-bios-tcg.log`](../evidence/stage1/m11-bios-tcg.log) | `87dc1831a56d2ed471fd436310fbba3a027edaf3950aa6ede8e7085a42ac7e98` |
| UEFI64 | TCG | PASS, 136/136 | [`m11-uefi-tcg.log`](../evidence/stage1/m11-uefi-tcg.log) | `5fd9aa4d164df0ea9f7ca539ad1c1b75f931b7690d32913f50dfa914e21d2116` |
| BIOS | KVM | PASS, 136/136 | [`m11-bios-kvm.log`](../evidence/stage1/m11-bios-kvm.log) | `e6a3a000231f6c2dca06f9752e1ec8b1d444e485e530055acea682585b8a9921` |
| UEFI64 | KVM | PASS, 136/136 | [`m11-uefi-kvm.log`](../evidence/stage1/m11-uefi-kvm.log) | `8600869e85c876c4088c88cc7bcc0a3d28203da650d63cd77cad691b0f1cb1b5` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `09:54:31Z` | all 136 pass, QEMU exit 35, panic PASS | [`m11-panic-bios-tcg.log`](../evidence/stage1/m11-panic-bios-tcg.log) | `a1d855b6928efb8c2198cc489e5730f32593e407ba94c96bc708ba79da1e0562` |
| Release persistence boot 1 | `09:55:15Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, fsck clean | [`m11-release-boot1.log`](../evidence/stage1/m11-release-boot1.log) | `fead66f0ea24717e4e5d860aa1fbcbb1a21f0af2cef6bbc43b36d4ff0f1e172d` |
| Release persistence boot 2 | `09:55:15Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, fsck clean | [`m11-release-boot2.log`](../evidence/stage1/m11-release-boot2.log) | `06b70ba765ff9a530370a300a856fb4f4d678fb7c8a5b37931cf37cf95584481` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, e1000/net stack report, `Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active` | [`m11-framebuffer.png`](../evidence/stage1/m11-framebuffer.png) | `8f2d2a543403d92d55f1800037c612ca8c084c5297bf7dfb7866c9d3931e080e` |
| Framebuffer serial | release ISO | build banner, e1000 eth1/eth2, net stack ready, `persistent counter=1` | [`m11-framebuffer-serial.log`](../evidence/stage1/m11-framebuffer-serial.log) | `0c89f5463e7ca5831801437e2855ddb181a6d0484323b1b8e7b86a1a70cdc4a1` |

Peer logs:

| Firmware | Acceleration | Log | SHA-256 |
| --- | --- | --- | --- |
| BIOS | TCG | [`m11-peer-bios-tcg.log`](../evidence/stage1/m11-peer-bios-tcg.log) | `8de7f7bdd02b4578492a7af38b5688f25ac054206aafaa2a0fbf4505ef6fe7ac` |
| UEFI64 | TCG | [`m11-peer-uefi-tcg.log`](../evidence/stage1/m11-peer-uefi-tcg.log) | `387a01070747b01b08e3b90dbd9a2c1fc4d4b5e265dc07dfb6ac58f3d1da0d4c` |
| BIOS | KVM | [`m11-peer-bios-kvm.log`](../evidence/stage1/m11-peer-bios-kvm.log) | `2427d2db905aabf83da3624c07a9055762b62d6d82c28a0129567e1079777082` |
| UEFI64 | KVM | [`m11-peer-uefi-kvm.log`](../evidence/stage1/m11-peer-uefi-kvm.log) | `be6f6418d70dd87c80654382a4fd0c9988abef767ee659c665a01ef128936fc8` |

Artifacts:

```text
self-test  ELF 12,338,784 bytes  826d4f7cba5d0412fe33b42a58788710405f1d15646a59e443cf3d97d72f7789
           ISO 16,816,128 bytes  e957834edb88fc98f3a867acfd25ebc831b12e10304b11c369d20aca735807d9
init       ELF     20,016 bytes  ee98f0d76dc5195e6c92c31e1690bb60be86b4f76ee13edc25ac85cfa53c19df
m6test     ELF     40,216 bytes  fc65095a89f1789c106a906c41668dec9eb471123b0af67d3c40e0428393a2cd
m7test     ELF     40,080 bytes  b5fb8266dfb0e0d99515bb61472e34859bc17cb1da6fabdee38385641bd71cdf
m11test    ELF     45,744 bytes  112a1342195f5d20a78bff63a3db56117dd6389f333b8ea164277f2c9ad9679d
initramfs  cpio     1,024 bytes  d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
panic      ELF 12,338,928 bytes  569bb0144155785095b87798cd61a3f981616b28da94fd2a50140d39cb3d2206
           ISO 16,816,128 bytes  9e034edef0838877166d38f85a725e677b445fba9b339bbff0054a61d7feeb70
release    ELF 11,709,536 bytes  581cefb80725fbcc38f0303b1ca587a962e57aea5b03d4e58ec5ff4e2fe72448
           ISO 16,187,392 bytes  c174f8015abbd1275f9e011f140e4c1fd8ea9f1b33aafc905cf0193496476f94
virtio-blk image   16,777,216 bytes  90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff
```

The persisted image is `build/m11-release/virtio-blk-bios-tcg.img` after boot 2.
Boot 1 formats it and reports `free_blocks=4051 free_inodes=255`; boot 2 reports
`free_blocks=4050 free_inodes=254` and `persistent counter=2`. Both runs are
killed by the expected 120-second timeout (exit 124) after the M11 idle banner.

The normal logs contain QEMU's VT-d diagnostics during the deliberate fault
test and the M11 fuzz test's intentionally malformed frames; these are expected
test inputs, not harness failures. UEFI serial logs contain ANSI positioning
escapes from Limine/OVMF before the kernel banner. To read them comfortably:

```bash
sed 's/\x1b\[[0-9;]*[A-Za-z]//g' docs/evidence/stage1/m11-uefi-tcg.log
```

All four M11 normal runs passed on their first attempts. The M10, M9, M8, M7,
M6, M5, M4, M3, M2, M1, and M0 matrices below are retained unchanged as
historical evidence.

## Recorded M10 matrix

Self-test build: `m10-dev (2026-10-31T16:42:57Z)`. Every boot used `-smp 4`, the
harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh 16 MiB
virtio-blk image, the M9 `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, a `virtio-net-pci` device on QEMU user-mode
networking, an `intel-iommu` with `intremap=on`, a `pcie-root-port` at
`00:07.0`, an `e1000` behind it, and an `e1000e` at `00:08.0`. TCG used plain
`-M q35`; KVM used `-M q35,kernel-irqchip=split` so VT-d interrupt remapping
works. The harness injected `sendkey a` after `m8: input waiting`, removed and
re-added `hot0` at the hotplug request points, and injected the two AER errors
at the AER request points.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 122/122 | [`m10-bios-tcg.log`](../evidence/stage1/m10-bios-tcg.log) | `0c3faf0d15372598bb7749c5ccfa4b8e2c2d9747893018c6c81b97f1fbcb9a48` |
| UEFI64 | TCG | PASS, 122/122 | [`m10-uefi-tcg.log`](../evidence/stage1/m10-uefi-tcg.log) | `e19afd8430905fdd4365233187dbf1ae0f70380c9a8e0a2e49b815a529c14701` |
| BIOS | KVM | PASS, 122/122 | [`m10-bios-kvm.log`](../evidence/stage1/m10-bios-kvm.log) | `769e8a9765128c4ffb68073b790be14248a2fd550bdaf92a2b8105b7d86560cc` |
| UEFI64 | KVM | PASS, 122/122 | [`m10-uefi-kvm.log`](../evidence/stage1/m10-uefi-kvm.log) | `cce64898c12f9e1605567ccbbbad1077a17a571fcc78ac9404a5d3d8215e015b` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `16:46:22Z` | all 122 pass, QEMU exit 35, panic PASS | [`m10-panic-bios-tcg.log`](../evidence/stage1/m10-panic-bios-tcg.log) | `05eab82ac9b60b79817e0336f75f68ed6084da4a108ac6516b92ca48e9780bcc` |
| Release persistence boot 1 | `16:47:39Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, fsck clean | [`m10-release-boot1.log`](../evidence/stage1/m10-release-boot1.log) | `e7917b3dc36c56f2ce1d422860cb0b4470cd3baf45dcb83b5f63864dca68f5b8` |
| Release persistence boot 2 | `16:47:39Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, fsck clean | [`m10-release-boot2.log`](../evidence/stage1/m10-release-boot2.log) | `2f532629987e5b8cec13e219a7c88f4063f15c98033f741490fefb188f179974` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, M10 banner, both bridges, `IOMMU/hotplug/AER active` | [`m10-framebuffer.png`](../evidence/stage1/m10-framebuffer.png) | `69f551a3ea8deb918327f1120f3b2237f37ab44c02d9d448b72c0b4f8c997d1a` |
| Framebuffer serial | release ISO | DMAR/DRHD, IOMMU `ir=1`, hotplug port, AER devices, `persistent counter=1` | [`m10-framebuffer-serial.log`](../evidence/stage1/m10-framebuffer-serial.log) | `781f9ee8a9dd1bccb4d58cafd65d87f8c6e28848aabdd5af187c8a10b64a4787` |

Artifacts:

```text
self-test  ELF 11,365,880 bytes  ef055e6c7fa3d7065b1c51763d379e03f830936962e8a85c53aa23b3ab7fc567
           ISO 15,796,224 bytes  302740059a00a49ebf2db85378553f757c37992a1e4fb98f9bda133570abcf84
init       ELF     20,016 bytes  6cef8360a462c3e4f15c9a6cf4f6a7b48d19d7ae0a3dd28894d33c91691ea027
m6test     ELF     40,216 bytes  6de4a4dd0148349340aae6628fb6e14579025325d8bcfe6c3f05b107f372ad0b
m7test     ELF     40,080 bytes  c7341ac3502162df2b7b66c538397cf4ab8d725ea7fff245c935a09d2203bd2d
initramfs  cpio     1,024 bytes  d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
panic      ELF 11,366,024 bytes  6406f8e203c5651e561de0cbdb06a91ee58e54adbf6b15419a6999d1bc910092
           ISO 15,796,224 bytes  e7c6e4ae630d4a1dc58a2b358d755a69517535e77242f0219278273ba7df52b2
release    ELF 10,814,728 bytes  94b8ef5c7a7ff5a151065058514dd161221ce130e901ccf81da22fd350f91dfd
           ISO 15,245,312 bytes  155f52ce4fb019329fd9eefd6c6602dfc49f26114b681c2e44fa036943c854a2
virtio-blk image   16,777,216 bytes  90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff
```

The persisted image is `build/m10-release/virtio-blk-bios-tcg.img` after boot 2.
Boot 1 formats it and reports `free_blocks=4051 free_inodes=255`; boot 2 reports
`free_blocks=4050 free_inodes=254` and `persistent counter=2`. Both runs are
killed by the expected 120-second timeout (exit 124) after the M10 idle banner.

The normal logs contain QEMU's VT-d diagnostics during the deliberate fault
test (`vtd_iova_to_sspte`, `vtd_iommu_translate`, and fault compression). They
are generated by the unmapped IOVA the test requests and are not harness
failures. UEFI serial logs contain ANSI positioning escapes from Limine/OVMF
before the kernel banner. To read them comfortably:

```bash
sed 's/\x1b\[[0-9;]*[A-Za-z]//g' docs/evidence/stage1/m10-uefi-tcg.log
```

All four M10 normal runs passed on their first attempts. The M9, M8, M7, M6,
M5, M4, M3, M2, M1, and M0 matrices below are retained unchanged as historical
evidence.

## Recorded M9 matrix

Self-test build: `m9-dev (2026-10-30T09:46:35Z)`. Every boot used `-smp 4`, the
harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh 16 MiB
virtio-blk image, the `pci-bridge`/e1000/ivshmem topology, a
`virtio-keyboard-pci` device, and a `virtio-net-pci` device on QEMU user-mode
networking. The harness injected `sendkey a` after `m8: input waiting`.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 114/114 | [`m9-bios-tcg.log`](../evidence/stage1/m9-bios-tcg.log) | `1215f54c6313544570f02f231494d26e5408cd45b1999b3dffd9c64ef1491349` |
| UEFI64 | TCG | PASS, 114/114 | [`m9-uefi-tcg.log`](../evidence/stage1/m9-uefi-tcg.log) | `820b4d8fb1866935d6f4780a0ed2f1a220d45068951e2b59c853dad896a3a586` |
| BIOS | KVM | PASS, 114/114 | [`m9-bios-kvm.log`](../evidence/stage1/m9-bios-kvm.log) | `d3656a245661c742952c9c89b95ed221f8a225257a546a7f7c7ce14ad1f192c5` |
| UEFI64 | KVM | PASS, 114/114 | [`m9-uefi-kvm.log`](../evidence/stage1/m9-uefi-kvm.log) | `f1a6741b62c9cd131a03db25a9ee8a0ed14a7b01b57fc1c0268d86e349c44658` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `09:46:43Z` | all 114 pass, QEMU exit 35, panic PASS | [`m9-panic-bios-tcg.log`](../evidence/stage1/m9-panic-bios-tcg.log) | `09a63c69a9ef5b077d311d893ead026b521aaf98c0150f6acfd8b37c389a1188` |
| Release persistence boot 1 | `09:46:52Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, fsck clean | [`m9-release-boot1.log`](../evidence/stage1/m9-release-boot1.log) | `fd71b96f79c5a861957a83b9448509dbac5646c326e2f33a24c5020a698ead91` |
| Release persistence boot 2 | `09:46:52Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, fsck clean | [`m9-release-boot2.log`](../evidence/stage1/m9-release-boot2.log) | `9ed64dab715e42466e484bd18e4246800d8a21731fd912487cd7dd6dafcc22df` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, M9 banner, bridge windows, prefetchable range | [`m9-framebuffer.png`](../evidence/stage1/m9-framebuffer.png) | `b8508eb55036183d74e7097e9802c3bb35ca64e55f681ae29b279485096acef2` |
| Framebuffer serial | release ISO | M9 banner, bridge windows, `persistent counter=1` | [`m9-framebuffer-serial.log`](../evidence/stage1/m9-framebuffer-serial.log) | `f0aa01a6c8d2dd20c7c365dd5b359197879d1a4613a7890e6f22c9bcf61a7631` |

Artifacts:

```text
self-test  ELF 11,229,080 bytes  86d7705575c8173176d79fa7c1f5c6313202a81bc4a5bbd4d5ff5a18bbb32f34
           ISO 15,659,008 bytes  c9ae8c8ef3c2c441df4f1893257e7e0dfe9892cf0117ab13379d7a56b32d2247
init       ELF     20,016 bytes  6cef8360a462c3e4f15c9a6cf4f6a7b48d19d7ae0a3dd28894d33c91691ea027
m6test     ELF     40,216 bytes  6de4a4dd0148349340aae6628fb6e14579025325d8bcfe6c3f05b107f372ad0b
m7test     ELF     40,080 bytes  c7341ac3502162df2b7b66c538397cf4ab8d725ea7fff245c935a09d2203bd2d
initramfs  cpio     1,024 bytes  d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
panic      ELF 11,229,216 bytes  71415090d462803c2d3b00b179e41fb55cae743cde73ff49504e5e6d1d8a5522
           ISO 15,661,056 bytes  052cda5962d0a592b6958f7d540a347273516569d3cf461f07c986b4d4a43ab6
release    ELF 10,740,960 bytes  0aa0cc71cb2f899b0e9a1eddaf462ac91efaff08a20d3efbba4b60b3ec04ce82
           ISO 15,171,584 bytes  d54153f977d3c0b60c2b153dd16f22d4b78efd25dcf36b0ed68449ae15793478
virtio-blk image   16,777,216 bytes  90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff
```

The persisted image is `build/m9-release/virtio-blk-bios-tcg.img` after boot 2.
Boot 1 formats it and reports `free_blocks=4051 free_inodes=255`; boot 2 reports
`free_blocks=4050 free_inodes=254` and `persistent counter=2`. Both runs are
killed by the expected 120-second timeout (exit 124) after the M9 idle banner.

UEFI serial logs contain ANSI positioning escapes from Limine/OVMF before the
kernel banner. They do not affect the marker checks. To read them comfortably:

```bash
sed 's/\x1b\[[0-9;]*[A-Za-z]//g' docs/evidence/stage1/m9-uefi-tcg.log
```

All four M9 normal runs passed on their first attempts; M9 did not reproduce the
OVMF/QEMU/Limine UEFI/KVM pre-kernel stall seen in earlier milestones. The M8,
M7, M6, M5, M4, M3, M2, M1, and M0 matrices below are retained unchanged as
historical evidence.

## Recorded M8 matrix (retained)

Self-test build: `m8-dev (2026-10-29T06:21:38Z)`. Every boot used `-smp 4`, the
harness ATA swap disk, the 16 MiB ATA primary-slave KFS image, a fresh 16 MiB
virtio-blk image, a `virtio-keyboard-pci` device, and a `virtio-net-pci` device
on QEMU user-mode networking. The harness injected `sendkey a` after
`m8: input waiting`.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 108/108 | [`m8-bios-tcg.log`](../evidence/stage1/m8-bios-tcg.log) | `c1ce88d208a53bee95dba55d7fdec697795d3d1e66aba7763fb1b101d2a77af7` |
| UEFI64 | TCG | PASS, 108/108 | [`m8-uefi-tcg.log`](../evidence/stage1/m8-uefi-tcg.log) | `262d0ab83b2952ee4527d963721b76f7c0ce159829dca36d3384b54d657032ce` |
| BIOS | KVM | PASS, 108/108 | [`m8-bios-kvm.log`](../evidence/stage1/m8-bios-kvm.log) | `2bf10c9a8bb4d23462f7c3b9c4f3a706764d0ca50bfe5fd16ca6cfd1cb84854d` |
| UEFI64 | KVM | PASS, 108/108 | [`m8-uefi-kvm.log`](../evidence/stage1/m8-uefi-kvm.log) | `07f6f9f7bd259c482c9ce3baac97a4be6512e1bc1bb528d9a7d74e7ca7a6d639` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `06:27:00Z` | all 108 pass, QEMU exit 35, panic PASS | [`m8-panic-bios-tcg.log`](../evidence/stage1/m8-panic-bios-tcg.log) | `f2710f783b70cba433852a2823724cdbc7814b9338521ca612b65668fda38528` |
| Release persistence boot 1 | `06:14:19Z` | timeout 124 expected, formats `vda`, `persistent counter=1`, fsck clean | [`m8-release-boot1.log`](../evidence/stage1/m8-release-boot1.log) | `8fe364748c6c76cb71360b65c76dedc70b69e6cb19c0d35810ba797393d8b526` |
| Release persistence boot 2 | `06:14:19Z` | same virtio-blk image, timeout 124 expected, `persistent counter=2`, fsck clean | [`m8-release-boot2.log`](../evidence/stage1/m8-release-boot2.log) | `5a99edd3f7ee3718f61f6f3191fbf6b4ad47bd052fc7c07a6e35a34aa3cc1032` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, PCI/driver report, M8 banner, `persistent counter=1` | [`m8-framebuffer.png`](../evidence/stage1/m8-framebuffer.png) | `32c4150e5b8044d94a59a7bc5ce6e5443efe7b75555704e36fa880c63cb0d370` |
| Framebuffer serial | release ISO | M8 banner and `persistent counter=1` | [`m8-framebuffer-serial.log`](../evidence/stage1/m8-framebuffer-serial.log) | `4739ce7af8c00237d4f141a54eaa2045ee9a5c4a4924a582207cf24d60f3bf18` |

Artifacts:

```text
self-test  ELF 11,095,600 bytes  7f7cefabc7f8f588ec8f74732264361c5d6a6b5bf22db0f13fb51feb514074dd
           ISO 15,525,888 bytes  8ba08cee3a004213e2682e9b45abd9ec7ce83a63e79a9702d5a8c40bf9361947
init       ELF     20,016 bytes  6cef8360a462c3e4f15c9a6cf4f6a7b48d19d7ae0a3dd28894d33c91691ea027
m6test     ELF     40,216 bytes  6de4a4dd0148349340aae6628fb6e14579025325d8bcfe6c3f05b107f372ad0b
m7test     ELF     40,080 bytes  c7341ac3502162df2b7b66c538397cf4ab8d725ea7fff245c935a09d2203bd2d
initramfs  cpio     1,024 bytes  d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
panic      ELF 11,095,744 bytes  2353d9050b0f2164baad12316c4f6d8d1e2ca5fafc8f28e7bebe57b5dc7b0399
           ISO 15,525,888 bytes  db16c1739719104f390c0f547a7b9cdf122ba49a25395c75e19b60fbe67aafa6
release    ELF 10,654,112 bytes  8337703082435bc338a6095ca322b4be91fad7dd17b4c1fc4143630710f40f64
           ISO 15,085,568 bytes  57fb60fa2816aeedd260c2d85f85bab0e087921f593f67eb2ff9baf1d8ee0b57
virtio-blk image   16,777,216 bytes  90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff
```

The persisted image is `build/m8-release/virtio-blk-bios-tcg.img` after boot 2.
Boot 1 formats it and reports `free_blocks=4051 free_inodes=255`; boot 2 reports
`free_blocks=4050 free_inodes=254` and `persistent counter=2`. Both runs are
killed by the expected 120-second timeout (exit 124) after the M8 idle banner.

UEFI serial logs contain ANSI positioning escapes from Limine/OVMF before the
kernel banner. They do not affect the marker checks. To read them comfortably:

```bash
sed 's/\x1b\[[0-9;]*[A-Za-z]//g' docs/evidence/stage1/m8-uefi-tcg.log
```

All four M8 normal runs passed on their first attempts; M8 did not reproduce the
OVMF/QEMU/Limine UEFI/KVM pre-kernel stall seen in earlier milestones. The M7,
M6, M5, M4, M3, M2, M1, and M0 matrices below are retained unchanged as
historical evidence.

## Recorded M7 matrix (retained)

Self-test build: `m7-dev (2026-10-28T11:59:57Z)`. Every boot used `-smp 4`, the
harness ATA swap disk, and the 16 MiB ATA primary-slave KFS image.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 96/96 | [`m7-bios-tcg.log`](../evidence/stage1/m7-bios-tcg.log) | `de68518d82a87ce9e48172aeda56f82c66d732aa80497578a33d97c93ed84626` |
| UEFI64 | TCG | PASS, 96/96 | [`m7-uefi-tcg.log`](../evidence/stage1/m7-uefi-tcg.log) | `9c6cc6ce5e5ae5bdaad066325886b00b6a61f9ef8cc127f8180b133b3f2b323a` |
| BIOS | KVM | PASS, 96/96 | [`m7-bios-kvm.log`](../evidence/stage1/m7-bios-kvm.log) | `cff7addc0914be24444df906562c615f0c3412b853a9925a058ade815fd0129c` |
| UEFI64 | KVM | PASS, 96/96 | [`m7-uefi-kvm.log`](../evidence/stage1/m7-uefi-kvm.log) | `685bc1ffbcd53edf6e8fa4acf6de0417e71aa4aee4862e91963b13ef1b3efaed` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `12:21:19Z` | all 96 pass, QEMU exit 35, panic PASS | [`m7-panic-bios-tcg.log`](../evidence/stage1/m7-panic-bios-tcg.log) | `8ed0edd00be5658637dc880d4867c0ab6757725009be40dce1a5d6c8516a45d4` |
| Release persistence boot 1 | `12:21:43Z` | timeout 124 expected, formats KFS, `persistent counter=1`, fsck clean | [`m7-release-boot1.log`](../evidence/stage1/m7-release-boot1.log) | `77f5bccae28681400b8d58f49d73dd44ae443e423d945b0ddbc1b5189ff6df05` |
| Release persistence boot 2 | `12:21:43Z` | same KFS image, timeout 124 expected, `persistent counter=2`, fsck clean | [`m7-release-boot2.log`](../evidence/stage1/m7-release-boot2.log) | `10e68f0142a996178ddc893aa9468d2d11bea0af3d3b39cc4c0019807261b7f5` |
| Secondary superblock fallback | `12:21:43Z` | copy of boot-2 image with superblock 0 zeroed, mount via copy 1, `persistent counter=3`, fsck clean | [`m7-superblock-fallback.log`](../evidence/stage1/m7-superblock-fallback.log) | `a152ae45f51920131ea6ce857de324b4ee276f67f40cc1a071fd19b0017c41a1` |
| Framebuffer screenshot | release ISO | 1280×800 PNG, M7 banner and `persistent counter=1` | [`m7-framebuffer.png`](../evidence/stage1/m7-framebuffer.png) | `baaef846c4d2fe14900d73a84505b42167d91a70a1efe8f2c1b61d878464375d` |
| Framebuffer serial | release ISO | M7 banner present | [`m7-framebuffer-serial.log`](../evidence/stage1/m7-framebuffer-serial.log) | `83c50d730b358c8084b09bf9924ac2391c1f895ace142b71d066ae13e5fef95b` |

Artifacts:

```text
self-test  ELF 10,867,272 bytes  64cd3b9ed14f7899395e057154341fa39f5fba7aff2c69396bb51d9fc1017143
           ISO 15,298,560 bytes  f3acfec583241b99ee9413de38e1d3e6e84d7ccb078b01a1edf24fecc74eab2c
init       ELF     20,016 bytes  6cef8360a462c3e4f15c9a6cf4f6a7b48d19d7ae0a3dd28894d33c91691ea027
m6test     ELF     40,216 bytes  6de4a4dd0148349340aae6628fb6e14579025325d8bcfe6c3f05b107f372ad0b
m7test     ELF     40,080 bytes  c7341ac3502162df2b7b66c538397cf4ab8d725ea7fff245c935a09d2203bd2d
initramfs  cpio     1,024 bytes  d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
panic      ELF 10,867,408 bytes  f2460cdc8de085cfabaa38e08e41d90891f28909cf2728e9e16afe786cc08f67
           ISO 15,298,560 bytes  a7793a36b84229f534e2264e43282ed57039111f4f469e69bbc5e2bf59f7df9f
release    ELF 10,472,288 bytes  f5ff3eddc0b41e4ae406bef9d3fa8ce10e15fd60ece27744ade768fa643478e3
           ISO 14,903,296 bytes  d34d9666163aead35387727d5ddee34b31bc1a19d71b5e5042c0a1208ac2f86d
KFS image         16,777,216 bytes  90e654bd93033e348116bbb8b091e6dba69c6d4840dc4956be57d4c07e116bff
```

The KFS image is `build/release/kfs-bios-tcg.img` after boot 2. Boot 1 formats
it and reports `free_blocks=4051 free_inodes=255`; boot 2 reports
`free_blocks=4050 free_inodes=254` and `persistent counter=2`. Both runs are
killed by the expected 90-second timeout (exit 124) after the M7 idle banner.

UEFI serial logs contain ANSI positioning escapes from Limine/OVMF before the
kernel banner. They do not affect the marker checks. To read them comfortably:

```bash
sed 's/\x1b\[[0-9;]*[A-Za-z]//g' docs/evidence/stage1/m7-uefi-tcg.log
```

The recorded M7 runs all completed at 96/96. The UEFI/KVM capture stalled inside
Limine before kernel entry on five attempts and passed on the sixth; the frozen
matrix above is complete. This is recorded as an OVMF/QEMU/Limine environment
flake, not a kernel result. M1, M3, M4, M5, and M6 recorded similar pre-kernel
UEFI/KVM stalls. The M6, M5, M4, M3, M2, M1, and M0 matrices below are retained
unchanged as historical evidence.

## Recorded M6 matrix (retained)

Self-test build: `m6-dev (2026-10-28T10:37:35Z)`. Every boot used `-smp 4` and
the harness ATA swap disk.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 82/82 | [`m6-bios-tcg.log`](../evidence/stage1/m6-bios-tcg.log) | `9cb601172afa864b8e5c0321671f51077ca42cccaaa96b9e3a4e65513df2ee5c` |
| UEFI64 | TCG | PASS, 82/82 | [`m6-uefi-tcg.log`](../evidence/stage1/m6-uefi-tcg.log) | `4c3299b9de0b0dc1cf84c4eccec2b62725e757e2aa2f9bfc03790747e207e179` |
| BIOS | KVM | PASS, 82/82 | [`m6-bios-kvm.log`](../evidence/stage1/m6-bios-kvm.log) | `8b852d240fda6e70fb11a021baf72f75edaa7cbb3bc1ced68e72f160aab32948` |
| UEFI64 | KVM | PASS, 82/82 | [`m6-uefi-kvm.log`](../evidence/stage1/m6-uefi-kvm.log) | `6301e3f73e10b1e6bea150c9ebe065b35e14b638e84f8cd18f683da881f08b0f` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `10:44:11Z` | all 82 pass, QEMU exit 35, panic PASS | [`m6-panic-bios-tcg.log`](../evidence/stage1/m6-panic-bios-tcg.log) | `edeafe40be05823b3f2f47224818fda8f5d402f2ad00c3b3b6e49950a4762316` |
| Release idle | `10:44:26Z` | timeout 124 expected, init status 0, VM/swap and scheduler idle | [`m6-release-idle.log`](../evidence/stage1/m6-release-idle.log) | `ee8289a5153665a917f6fb0ce373c7e62c8b2d6e75be5dce0985779e76563444` |
| Framebuffer screenshot | release ISO | 1280×800 PNG | [`m6-framebuffer.png`](../evidence/stage1/m6-framebuffer.png) | `da94a9e87c83abb565275934b14b77d9390ffd106c9fbee2a222e6d6bb3b326c` |
| Framebuffer serial | release ISO | M6 idle banner present | [`m6-framebuffer-serial.log`](../evidence/stage1/m6-framebuffer-serial.log) | `66980b989494e11150fef713b509ff16a6f8cb34a7b171645583e6aa74aaf141` |

Artifacts:

```text
self-test  ELF  9,061,312 bytes  445db4ecc6b9144d86451f056c848251e987f93aaa96fc6e12ba83ba05c3284e
           ISO 13,449,216 bytes  0b531f8a55eb4e1db7e9f2025df57c70e8cb8a0f894f47f74e7fb071610531a8
init       ELF     20,016 bytes  c02f197d4348a8aecbdfcae6c8e5281f42e0ade75257c3ee9ce8475c15359900
m6test     ELF     40,216 bytes  3eb98cd1b88794b492bf424555e14aa23ceb35b255a8d2ca076a6e1e92659122
panic      ELF  9,061,464 bytes  253346004fdf5d3d4264c67d815e54cdbbbc5251741dc1cb89d663d5d6150a2e
           ISO 13,449,216 bytes  6f2a2ffcd56b5fac9ff7ab2a56c5dc3a69cc799154c92b740a73d169e18c541e
release    ELF  8,738,784 bytes  2c276d05feb893ee7408198a6f7aee7af0741d74f533a606c4901644b92def1a
           ISO 13,125,632 bytes  12f47c6db178e1471638418c97f981d2a1e757a04797005a1eac53efc54c1dae
```

UEFI serial logs contain ANSI positioning escapes from Limine/OVMF before the
kernel banner. They do not affect the marker checks. To read them comfortably:

```bash
sed 's/\x1b\[[0-9;]*[A-Za-z]//g' docs/evidence/stage1/m6-uefi-tcg.log
```

The recorded M6 runs all completed at 82/82. The first two UEFI/KVM attempts
stalled inside Limine before kernel entry; the third passed, and the frozen
matrix above is complete. This is recorded as an OVMF/QEMU/Limine environment
flake, not a kernel result. M1, M3, M4, and M5 recorded similar pre-kernel
UEFI/KVM stalls.

## Recorded M5 matrix (retained)

Self-test build: `m5-dev (2026-10-27T12:37:08Z)`. Every boot used `-smp 4`.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 72/72 | [`m5-bios-tcg.log`](../evidence/stage1/m5-bios-tcg.log) | `4819cf67bdb655dfb54b9e2f957c1ca46aa53ecf597f4acbbac90eaffab3c5b9` |
| UEFI64 | TCG | PASS, 72/72 | [`m5-uefi-tcg.log`](../evidence/stage1/m5-uefi-tcg.log) | `ace254de3f0349daf2ed2648c1cd667685c96398849917147f1cb6b85a592116` |
| BIOS | KVM | PASS, 72/72 | [`m5-bios-kvm.log`](../evidence/stage1/m5-bios-kvm.log) | `e0401b5aafd405fa16a6fbccfb01cf5a66084f9f300dca6f297426f7a4c0e385` |
| UEFI64 | KVM | PASS, 72/72 | [`m5-uefi-kvm.log`](../evidence/stage1/m5-uefi-kvm.log) | `e9a9ff2c758e1aa4325cb5a0679c9ddccaa625d768c37ea1a832a2ba9c429c73` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `12:42:02Z` | all 72 pass, QEMU exit 35, panic PASS | [`m5-panic-bios-tcg.log`](../evidence/stage1/m5-panic-bios-tcg.log) | `b7e771b0e10696adce54ac8c58073ad0c80c241bd9cc11fa11039f1208aa1e22` |
| Release idle | `12:42:17Z` | timeout 124 expected, init status 0, scheduler idle | [`m5-release-idle.log`](../evidence/stage1/m5-release-idle.log) | `9b913cb188e1acd09325ae6a2dab1441398eb702b3d9f2adc01ded723cfdb971` |
| Framebuffer screenshot | release ISO | 1280×800 PNG | [`m5-framebuffer.png`](../evidence/stage1/m5-framebuffer.png) | `4437e995957d2eaf9ac9750eb593c1aa8f1c43975d55bebf04ef670eb1b9d8b8` |
| Framebuffer serial | release ISO | M5 idle banner present | [`m5-framebuffer-serial.log`](../evidence/stage1/m5-framebuffer-serial.log) | `55c5a995e41440b3c74df7fb73a15e9c0714a0d3194663a6255257021bac4be7` |
| CPL3 fault sanity | frozen self-test kernel + throwaway init | 71/72, only `user.init` fails as expected, exit 35 | [`m5-user-fault-sanity.log`](../evidence/stage1/m5-user-fault-sanity.log) | `ee680a2328533db13ffa84c05a943284fe818ebd57f58c9bbe6d07c62f04aa11` |

Artifacts:

```text
self-test  ELF  5,149,056 bytes  1efb168e99825264850a8f4eab01eec7457596c7a5e21ed524d5dea87526d5e8
           ISO  9,486,336 bytes  e211ebc53e0d1d728cc5159beb7a8c2bc2ddb7a8bb362c9840205e0f443c482a
user       ELF     20,008 bytes  0aaf04f169a10559c485ef1acbbb25080fe664e25ba765019130c090f0d2784b
panic      ELF  5,149,200 bytes  42ba94019a7e2532a2559b3342df924490203ee50471bb8346bc430a8bb045f9
           ISO  9,486,336 bytes  7f52bf1cba47b6792b7c54d144b5d96284cdb121d7dce635296f645663188555
release    ELF  4,889,784 bytes  d9a5b37920d150b611bd012354a79c2e8c229b1972335c16f9643162de1cee0e
           ISO  9,226,240 bytes  b4e1f4d0d3678bb830166e91657bf4704ce736b76bcf0c0a036e3e718be6c3dc
```

UEFI serial logs contain ANSI positioning escapes from Limine/OVMF before the
kernel banner. They do not affect the marker checks. To read them comfortably:

```bash
sed 's/\x1b\[[0-9;]*[A-Za-z]//g' docs/evidence/stage1/m5-uefi-tcg.log
```

The recorded M5 runs all completed at 72/72. The first UEFI/KVM attempt stalled
inside Limine at `limine: Loading executable ...` before kernel entry; the
immediate retry passed, and the frozen matrix above is complete. This is
recorded as an OVMF/QEMU/Limine environment flake, not a kernel result. M1, M3,
and M4 recorded similar pre-kernel UEFI/KVM stalls.

## Recorded M4 matrix (retained)

Self-test build: `m4-dev (2026-10-27T11:51:31Z)`. Every boot used `-smp 4`.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 67/67 | [`m4-bios-tcg.log`](../evidence/stage1/m4-bios-tcg.log) | `b11a124e048a520562e1ef03a5fa31ffc5146fa36552be24000d56252635b494` |
| UEFI64 | TCG | PASS, 67/67 | [`m4-uefi-tcg.log`](../evidence/stage1/m4-uefi-tcg.log) | `9bc2cbe46a82612c84c04b1fec60babc682e0517197c9f4d7aed86955b2c7ce4` |
| BIOS | KVM | PASS, 67/67 | [`m4-bios-kvm.log`](../evidence/stage1/m4-bios-kvm.log) | `efbe23904c102d57b74840e11f7aecee27acae81097d48cfd2cce371a7793e28` |
| UEFI64 | KVM | PASS, 67/67 | [`m4-uefi-kvm.log`](../evidence/stage1/m4-uefi-kvm.log) | `6388c8a472738fd7aa73df9f41da3ef13eb9ea399878c9ce81f079afbbe9c49e` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `11:52:54Z` | QEMU exit 35, panic PASS | [`m4-panic-bios-tcg.log`](../evidence/stage1/m4-panic-bios-tcg.log) | `a1cabfd28789a1709c5d4aa0b5a7384d79dcb83a9d9500015d1a2179daeda079` |
| Release idle | `11:53:12Z` | timeout 124 expected, scheduler idle | [`m4-release-idle.log`](../evidence/stage1/m4-release-idle.log) | `cd9f66f683c9706c1d94cac3d3a35eb71a40cf4e9aa177cc7870e0a67ab5ebe1` |
| Framebuffer screenshot | release ISO | 1280×800 PNG | [`m4-framebuffer.png`](../evidence/stage1/m4-framebuffer.png) | `55f9626834096326cd758d0ca835d49f56cdfc3f3b1d80d717b2b2526308b98b` |
| Framebuffer serial | release ISO | idle banner present | [`m4-framebuffer-serial.log`](../evidence/stage1/m4-framebuffer-serial.log) | `e8e8782b45064d802952c0a9e187bd493a1fc39f4e285e490d407c77bf8388f4` |

Artifacts:

```text
self-test  ELF  2,881,784 bytes  611944ed7d315bf5c8968d6902f2cbe0c5f6e191cb7a708729e1aab3a2f05c51
           ISO  7,198,720 bytes  021795e3d23850357c2257715b43f34a12a14bcfb39ed0f28a004da20074f061
panic      ELF  2,886,016 bytes  8bed7de58b2f88161bb6edd46eb4ec75326f2f37eedfe02b1ef71dbb7a568a05
           ISO  7,202,816 bytes  5acb0ef04b173dbbe0502774de2826979cf15892fde4bd31456d3eda5d85fd57
release    ELF  2,649,752 bytes  352675850f2baa58d01bcf91e4107bb61be7f4ab362fdb6d4ab5d27d1ad5f070
           ISO  6,965,248 bytes  c9e0ba06ab4e1f4aae40c7d14f790971f3a6def5881230b5c82d6b9d0eb12e70
```

UEFI serial logs contain ANSI positioning escapes from Limine/OVMF before the
kernel banner. They do not affect the marker checks. To read them comfortably:

```bash
sed 's/\x1b\[[0-9;]*[A-Za-z]//g' docs/evidence/stage1/m4-uefi-tcg.log
```

The recorded M4 runs all completed at 67/67. Two earlier UEFI/KVM attempts
stalled inside Limine at `limine: Loading executable ...` before kernel entry;
the third passed, and the frozen matrix above is complete. This is recorded as
an OVMF/QEMU/Limine environment flake, not a kernel result. M1 and M3 recorded
similar pre-kernel UEFI/KVM stalls.

## Recorded M3 matrix (retained)

Self-test build: `m3-dev (2026-10-27T10:17:48Z)`.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 57/57 | [`m3-bios-tcg.log`](../evidence/stage1/m3-bios-tcg.log) | `17b3c3c9f765f8c66bf3e008385d1c6bb7cba3302953e96dc25dae24fa9c4698` |
| UEFI64 | TCG | PASS, 57/57 | [`m3-uefi-tcg.log`](../evidence/stage1/m3-uefi-tcg.log) | `339729de944528cadd00f284c8c675320114f7d08e3cadd1869c423d723b2845` |
| BIOS | KVM | PASS, 57/57 | [`m3-bios-kvm.log`](../evidence/stage1/m3-bios-kvm.log) | `91c3b20e7e3a8e2089c20dfc0efb0cc2eab9a568874ef69865f16c086fa728e4` |
| UEFI64 | KVM | PASS, 57/57 | [`m3-uefi-kvm.log`](../evidence/stage1/m3-uefi-kvm.log) | `0ba964cf515b7ecd3a18affec769b393ba10010f9fa6307cf6eb04c07b339bb8` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `10:21:28Z` | QEMU exit 35, panic PASS | [`m3-panic-bios-tcg.log`](../evidence/stage1/m3-panic-bios-tcg.log) | `b247f20d1b7b37a3dee6aeb242e333bd03f6bf011327807e0decbdea150263ae` |
| Release idle | `10:21:38Z` | timeout 124 expected, timer running | [`m3-release-idle.log`](../evidence/stage1/m3-release-idle.log) | `b81c6b0fa1d153d5cfe7a0e44033add66bdda40951bb44e0e794dedd1375243b` |
| Framebuffer screenshot | release ISO | 1280×800 PNG | [`m3-framebuffer.png`](../evidence/stage1/m3-framebuffer.png) | `7db4bac8ae6580ce5d384e8146c7ada8d767c3aa7a4a5690e35aa5e2274c7fd6` |

Artifacts:

```text
self-test  ELF  990,960 bytes  d91a8153a8b433abeefef633ebdcd9f61c3565a9d39e5d13c6fecbd209302272
           ISO  5,306,368 bytes  b02dc2f16f036d64a76d5003e9ae8289eb666e35ca66069b26cc1585be21cbad
panic      ELF  991,096 bytes  33b8793980c5dbe07939660e55c5f96047de0ffb964796bd9414548c0063f8cc
           ISO  5,306,368 bytes  f79c4345bd490fa5bb72999f596c0c7b243eb7f8995f12a1aa9281470e16dfc5
release    ELF  807,480 bytes  dfe9a19b3a9989df602803e1c04caa108ae5128a954846d3e4c158bd4fea3260
           ISO  5,124,096 bytes  9a2835fbbf1ba8a71ad879dbc6a1ea503062a7bb897553f452424c9b392b601b
```

UEFI serial logs contain ANSI positioning escapes from Limine/OVMF before the
kernel banner. They do not affect the marker checks. To read them comfortably:

```bash
sed 's/\x1b\[[0-9;]*[A-Za-z]//g' docs/evidence/stage1/m3-uefi-tcg.log
```

The recorded M3 runs all completed at 57/57. Several earlier M3 UEFI/KVM
attempts stalled inside Limine at `limine: Loading executable ...` before kernel
entry; immediate retries passed, and the frozen matrix above is complete. This
is recorded as an OVMF/QEMU/Limine environment flake, not a kernel result. M1
recorded a similar pre-kernel UEFI/KVM stall.

## Recorded M2 matrix (retained)

This section records the earlier M2 evidence and is retained byte-for-byte in
the evidence directory. It is not the current milestone matrix.

Self-test build: `m2-dev (2026-10-27T09:22:32Z)`.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 47/47 | [`m2-bios-tcg.log`](../evidence/stage1/m2-bios-tcg.log) | `6820d5ef0e0af2cccde2d98adea066eeadfebd9471b30d51221a28fad6ff38ca` |
| UEFI64 | TCG | PASS, 47/47 | [`m2-uefi-tcg.log`](../evidence/stage1/m2-uefi-tcg.log) | `df327e433d4518c918ed0aeced09a4ebab8e68e5635120372ee1c55315686bd3` |
| BIOS | KVM | PASS, 47/47 | [`m2-bios-kvm.log`](../evidence/stage1/m2-bios-kvm.log) | `b430cf4040144b951f44a4a5f79ddc0795a16f7d311ed3b0c38bae07a53925a0` |
| UEFI64 | KVM | PASS, 47/47 | [`m2-uefi-kvm.log`](../evidence/stage1/m2-uefi-kvm.log) | `0d930b4a287703c47edfb131b71a3fd251c6591afed8b526e7bf849b3ee4d35f` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `09:22:58Z` | QEMU exit 35, panic PASS | [`m2-panic-bios-tcg.log`](../evidence/stage1/m2-panic-bios-tcg.log) | `97d3409635cbc5926a0c53390945ed90f528ba2a208b4e247dcc6d5e7234ac06` |
| Release idle | `09:23:16Z` | timeout 124 expected | [`m2-release-idle.log`](../evidence/stage1/m2-release-idle.log) | `0ae720832ba74dd5b65b340c61726aaeb0428cfe70a949b9d66c5ea135a58b08` |
| Framebuffer screenshot | release ISO | 1280×800 PNG | [`m2-framebuffer.png`](../evidence/stage1/m2-framebuffer.png) | `eae35e0e0ad7f06d914867937922ee0215b02c93586b46d9f6789285cbfdb9e4` |

Artifacts:

```text
self-test  ELF  881,216 bytes  a5e153c515bf8a86fc116a170c77aff9817033835d9895a0a832d876e89a4418
           ISO  5,197,824 bytes  8c720ce956963e901f81f1874e6cf5c3d6b2f957ca81e342c3b378970832c72c
panic      ELF  881,360 bytes  eb0984b288d52724056f3d50cacc74478e6ce8c0b813f1a0841dfb771b83aac9
           ISO  5,197,824 bytes  ad1e0d5d6d8e5b477de04e5c919590ef0a0c8c9196e4230a2ca146b452ac55e1
release    ELF  740,584 bytes  afdb34efe3dac73ae02aa3260061e2a58cb7b5bbbb7acfa6a87d52ee2229859f
           ISO  5,056,512 bytes  b1f43f3a58782c87faa6f1d3e0762e80de390ac36b34ee34a6d8d5d849d68416
```

UEFI serial logs contain ANSI positioning escapes from Limine/OVMF before the
kernel banner. They do not affect the marker checks. To read them comfortably:

```bash
sed 's/\x1b\[[0-9;]*[A-Za-z]//g' docs/evidence/stage1/m2-uefi-tcg.log
```

The recorded M2 runs all completed at 47/47. The earlier M1 UEFI/KVM boot flake
remains documented in the M1 evidence; it is not a current M2 result.
