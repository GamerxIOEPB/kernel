# Architecture — M54 and Stage 13 Complete

## Scope

M1 built on the M0 boot foundation and took ownership of the CPU structures
needed for controlled fault handling — the GDT, TSS, IST stacks, IDT, and the
exception entry path — plus structured diagnostics, a frame-pointer unwinder, a
generated runtime symbol table, and a framebuffer text console.

M2 added kernel-owned memory management: a physical frame allocator over the
Limine map, kernel-owned 4-level page tables with W^X/NX policy and guard pages,
an 8 MiB heap, and page-backed slab caches. It also snapshots bootloader data
before reclaiming bootloader memory.

M3 added interrupt and time ownership: validated ACPI discovery, a fixed
LAPIC/I/O APIC/HPET MMIO window, xAPIC enablement, I/O APIC masking, HPET
initialization, an IRQ registry and dispatch path with LAPIC EOI, a calibrated
100 Hz LAPIC timer, and a monotonic 10 ms clock.

M4 adds application-processor and scheduling ownership: Limine MP startup,
per-CPU state addressed through `%gs:0`, per-CPU GDT/TSS/IST and boot/idle
stacks with guard pages, four IPI vectors, synchronous TLB shootdowns wired
into page-table changes, cross-CPU calls, spinlocks and atomics, and a
preemptive per-CPU scheduler (round-robin in M4, replaced by EEVDF in M14).
Four CPUs are tested; the static limit is eight.

M5 adds user-mode ownership: a Limine module snapshot for a separately built
init ELF, ELF64 validation and loading into user pages, a fixed user stack,
U/S propagation through the page tables, checked user copies under SMEP/SMAP,
a `syscall` entry path and custom five-call ABI, one pinned ring-3 init thread,
and process-only termination for CPL3 faults.

M6 added virtual-memory and process ownership: per-process PML4s, a 16-entry
process table,
VMAs, `mmap`/`munmap`/`mprotect`, demand-zero and file-backed paging, a
`memfd`-backed page cache, COW `fork`, `waitpid`, managed page descriptors,
clock reclaim, and an ATA swap device. The separate userland now builds
`init.elf` and `m6test.elf`; both are Limine modules and neither is linked into
the kernel.

M7 adds filesystem ownership: a VFS object model with static inode, dentry,
file, superblock, and mount pools; absolute-path resolution, a dentry cache,
permission checks, and a mount tree; a tmpfs root and mountable tmpfs
instances; initramfs unpacking from a newc cpio module; a block-device layer
over ATA primary master/slave and two RAM devices; KFS, a persistent filesystem
with dual superblocks, bitmaps, a 32-block redo journal, replay, and fsck
repair; growable page-cache-backed regular files with shared `mmap`; and 14 new
syscalls. The separate userland now builds `init.elf`, `m6test.elf`, and
`m7test.elf` plus `initramfs.cpio`; all four are Limine modules and none is
linked into the kernel.

M8 adds PCI and device-driver ownership: PCI enumeration through legacy
CF8/CFC and the ACPI MCFG ECAM window; BAR discovery, sizing, and mapping into a
kernel MMIO window; a static driver registry with match/probe/remove and
bind/unbind; an IRQ vector allocator; MSI and MSI-X programming; a coherent DMA
allocator; legacy and modern virtio PCI transports; virtio block, network, and
input drivers; and a framebuffer display driver bound to the Limine
framebuffer. The block driver registers `vda` and the release path prefers it
over `ata1`. The separate userland is unchanged.

M9 adds bridge-aware PCI enumeration, BAR/resource assignment with bridge
windows, ACPI `_PRT` legacy INTx routing, and IRQ/DMA allocator stress. The
scanner now recurses through type-1 bridges, records each device's parent
bridge and decoded I/O, memory, and prefetchable windows, and falls back to a
flat bus scan when firmware leaves a secondary bus unprogrammed. `pci_init()`
parses the root DSDT/SSDT `_PRT` table (QEMU q35 exposes `PRTA`), resolves
GSI link names through `_CRS`/`_UID`, and applies standard PCI bridge
swizzling. `irq_route_gsi()` programs an I/O APIC redirection entry with the
resolved polarity and trigger mode. Resource assignment preserves valid
firmware BARs and windows, fills only unassigned root-bus BARs, and rebuilds a
bridge subtree from the fixed root pools when its windows do not cover its
children. The DMA free path now validates the exact requested size.

M10 completes the device layer with Intel VT-d DMA and interrupt remapping,
PCIe native hotplug, and PCIe AER status/recovery. `iommu_init()` parses the
ACPI DMAR table, validates the first segment-0 DRHD, maps its register page,
builds a 256-bus root table and one 4 KiB context table per bus, and starts
every device in identity domain 1 over `0–4 GiB`. Up to eight restricted
domains use 4 KiB second-level pages and a 256-entry queued-invalidation ring.
When interrupt remapping is available, MSI/MSI-X allocation programs a
256-entry IRT and the MSI address carries the IRTE handle. The PCIe capability
walk records slot capability/control/status, enables hotplug reporting, and
polls attention, presence-detect, and data-link-change events. Removal powers
the slot off and rescans; addition powers it on, rescans, assigns resources,
and binds drivers. AER discovery enables correctable, non-fatal, fatal, and
unsupported-request reporting; recovery clears status, resets the secondary
bus, rescans, and rebinds.

M11 adds network ownership: a poll-driven Ethernet/IP stack with a fixed packet
pool and software checksums; ARP; IPv4 and IPv6; ICMP/ICMPv6 echo; UDP and a
minimal in-order TCP; a socket layer with 24 IPv4/IPv6 stream and datagram
sockets; loopback; virtio-net and a polled e1000 driver; DHCP and DNS clients;
a longest-prefix route table; syscalls 29–37; a ring-3 `m11test.elf`; and
deterministic frame fuzzing plus socket/TCP stress. The separate userland now
builds `init.elf`, `m6test.elf`, `m7test.elf`, and `m11test.elf` plus
`initramfs.cpio`; all five are Limine modules and none is linked into the
kernel.

M12 adds loadable-module ownership: a shared `.kmod_info` metadata ABI, an
ELF64 `ET_REL` parser and section layout, ten x86-64 relocation types, a fixed
versioned kernel export table, module export lookup, load/unload and reference
lifecycle, eight guarded 4 MiB module slots with page-granular W^X, and
ring-0 fault recovery for guarded module init, exit, and call frames. Five
separate test modules are built from `modules/` and installed as Limine
modules; none is linked into the kernel. This is the module milestone of
Stage 8, not the whole stage.

M13 adds namespace and SysV-IPC ownership: a refcounted `ns_common` registry
with permanent initial user, UTS, PID, mount, network, and IPC namespaces; a
per-process `nsproxy`; `unshare` for each type and all six together; single-id
user-namespace UID/GID mapping with mapped-ID `setuid`/`setgid`; namespace-local
UTS hostname and domain; four-level PID namespaces with pending namespaces and
ancestor PID maps; per-namespace mount tables over refcounted shared
superblocks; network namespace tags, filtering, and a private loopback per
non-initial namespace; and namespace-scoped SysV-style message queues. Fifteen
new syscalls (38–52) and a fifth ring-3 program, `m13test.elf`, exercise the
scope. The separate userland now builds `init.elf`, `m6test.elf`, `m7test.elf`,
`m11test.elf`, and `m13test.elf` plus `initramfs.cpio`; all six are Limine
modules and none is linked into the kernel.

M14 adds EEVDF scheduler ownership. A policy core in `kernel/eevdf.c` keeps 32
entities with Linux's 40-entry nice weight table, weighted virtual runtimes,
virtual deadlines, monotonic per-CPU `min_vruntime`, eligibility, and wakeup
clamping. `kernel/sched.c` charges virtual time per 10 ms tick, re-arms 1–100 ms
requested slices, preempts on slice expiry or an earlier queued deadline, and
exposes per-thread inspection plus global statistics. `schedset` (53) and
`schedget` (54) are self-only; `fork` inherits nice and slice. Eight new tests
and a sixth ring-3 program, `m14test.elf`, exercise the policy and live
fairness, weighted-share, and slice-latency windows. The separate userland then
built `init.elf`, `m6test.elf`, `m7test.elf`, `m11test.elf`, `m13test.elf`,
and `m14test.elf` plus `initramfs.cpio`; all seven were Limine modules (with the
five ET_REL modules, twelve modules total), and none is linked into the kernel.

M15 adds tracing ownership. `kernel/trace.c` implements per-CPU 64-record
overwrite rings, global monotonic sequence numbers, TSC timestamps, six event
categories, aggregate and per-CPU statistics, and a default-disabled policy
with one forced boot-ready marker. One global IRQ-safe spinlock serializes all
operations; the disabled fast path is an acquire load. Scheduler switch, slice,
preempt, and yield events, external and sampled timer IRQs, syscall
call/unknown events, module load/unload events, and user start/exit/fault events
are recorded. `tracectl` (55) and `traceread` (56) expose controls, statistics,
and a bounded ring snapshot to ring 3. Ten new tests and a seventh ring-3
program, `m15test.elf`, exercise the core, overwrite path, controls,
tracepoints, overhead, ABI, and userspace. The separate userland then built
`init.elf`, `m6test.elf`, `m7test.elf`, `m11test.elf`, `m13test.elf`,
`m14test.elf`, and `m15test.elf` plus `initramfs.cpio`; all eight were Limine
modules (with the five ET_REL modules, thirteen modules total), and none was
linked into the kernel.

M16 begins Stage 9 with container ownership. `kernel/container.c` keeps eight
static containers with monotonic IDs, reference counts, and a `ready`
publication flag. Creation composes fresh user, UTS, PID, mount, network, and
IPC namespaces, a private tmpfs root with no host mounts, and a capability
bitmap; `container_enter` intersects capabilities, switches the mount namespace,
and sets the in-container uid/gid to 0. CPU ticks, faulted and COW pages,
regular-file bytes, and attached PIDs are charged against per-container limits
with global and per-container hit counters; a CPU breach terminates the task at
IRQ exit with status 137. `seccomp` is a monotonic two-word allow mask over
syscalls 0–63, and `container_create` (57) through `capget` (63) extend the ABI.
Eight tests and an eighth ring-3 program, `m16test.elf`, exercise the core,
lifecycle, private root, limits, capabilities, seccomp, ABI, and a container
workload. The separate userland now builds `init.elf`, `m6test.elf`,
`m7test.elf`, `m11test.elf`, `m13test.elf`,
`m14test.elf`, `m15test.elf`, and `m16test.elf` plus `initramfs.cpio`; all nine
are Limine modules (with the five ET_REL modules, fourteen modules total), and
none is linked into the kernel.

M17 completes Stage 9 for the recorded filesystem-view scope. It adds a
per-process root anchor: `struct vfs_root { struct mnt_namespace *ns; struct
vfs_dentry *dentry; }`, where a NULL namespace selects the caller's current
mount namespace and a NULL dentry selects that namespace's root. The resolver
tracks its distance below the anchor and clamps `..` at depth zero, including
when the anchor is a mounted filesystem root, so a rooted view cannot escape
through the host dentry tree. Rooted `_at` variants of open, mkdir, rmdir,
unlink, rename, truncate, stat, chmod, tmpfs/KFS mount, and umount layer on the
existing unrooted implementations. `chroot` (64) stores a referenced directory
dentry in the process; fork copies the reference, a switch to a different
container clears it, and teardown releases it. `container_rootfs` (65) seeds a
container's private tmpfs root once from a bounded newc cpio image, accepting
directories and regular files and rejecting traversal, links, devices, FIFOs,
sockets, malformed headers, and images above 64 KiB. Six tests and a ninth
ring-3 program, `m17test.elf`, exercise the ABI, rootfs seeding and rejection,
rooted resolution, rooted operations across a mount, and the ring-3 workload.
The separate userland now builds `init.elf`, `m6test.elf`, `m7test.elf`,
`m11test.elf`, `m13test.elf`, `m14test.elf`, `m15test.elf`, `m16test.elf`,
`m17test.elf`, and `m20test.elf` plus `initramfs.cpio`; all eleven are Limine
modules (with the five
ET_REL modules, sixteen modules total), and none is linked into the kernel.

M18 completes Stage 10 for the recorded Intel VT-x/EPT scope. `vmx_init()` in
`kernel/arch/x86_64/vmx.c` detects VMX through CPUID leaf 1, `IA32_FEATURE_CONTROL`,
`IA32_VMX_BASIC`, the CR0/CR4 fixed masks, the primary/secondary controls, the
EPT capability MSR, and the entry/exit controls. A supported CPU is reported
with its VMCS revision, EPT/unrestricted-guest/HLT-exiting/EFER capabilities,
and fixed-mask values. `vmx_enable()` saves CR0/CR4, applies the fixed masks,
sets CR4.VMXE, installs a zeroed 4 KiB VMXON/VMCS region with the CPU's
revision, and executes VMXON; `vmx_disable()` executes VMXOFF, releases the
frame, and restores CR0/CR4. Each `vmx_run_guest()` allocates a VMCS and a
four-level write-back EPT with eight identity 4 KiB leaves, identity guest page
tables, guest code/stack/spare pages, fills the required controls and full
guest/host state, and launches through the `vmx_launch()` trampoline in
`kernel/arch/x86_64/vmx_guest.asm`. The trampoline writes host RSP/RIP, clears
CF before VMLAUNCH, and C classifies VMfailValid, VMfailInvalid, and a real VM
exit. The three position-independent 64-bit guests perform HLT, an EPT
violation on the intentionally unmapped guest physical `0x100000`, and VMCALL,
yielding exit reasons 12, 48, and 18. A 16-entry tracker releases every frame
on success and error paths, VMX is disabled unless the caller already owned it,
and CR0/CR4 are restored. Seven kernel-only tests (187–193) exercise detection,
the enable/disable lifecycle, the three guests, error paths, and PMM-neutral
reclamation; M18 adds no syscall, userland program, or Limine module.

M19 begins Stage 11 with security-control ownership for the recorded scope.
`kernel/livepatch.c` registers up to four function-entry sites whose first five
bytes are the architectural NOP sled `0f 1f 44 00 00`, validates the target and
replacement text range, page straddling, `rel32` displacement, duplicate
targets, and current bytes, then applies `E9 <rel32>` through the HHDM alias of
the target's physical page after quiescing every online peer through the
cross-CPU call IPI. Apply and rollback are serialized by one IRQ-safe spinlock,
verify the installed/original bytes, serialize instruction fetch with `cpuid`,
and restore the sled on failure. `kernel/audit.c` provides a fixed 32-record
overwrite ring with monotonic sequence numbers, timer-tick timestamps,
type/status/subject/detail fields, wrap accounting, and validated reads.
`kernel/lockdown.c` provides monotonic `NONE`/`INTEGRITY`/`CONFIDENTIALITY`
levels that deny module loading at INTEGRITY and live-patch apply at
CONFIDENTIALITY, reject downgrades with `-EPERM`, and emit audit records.
`hardening.image_policy` revalidates the existing W^X/NX, CR0.WP, SMEP, SMAP,
and 38 guard-page mechanisms with an image-wide page sweep and exception
probes. Nine kernel-only tests (194–202) cover registration, activation,
quiescence, corruption safety, the audit ring, lockdown transitions, both
enforcement gates, and the image policy; M19 adds no syscall, userland program,
or Limine module.

M20 exposes the audit ring and lockdown policy to ring 3 and closes the seccomp
boundary above the M16 mask width. `uapi/syscall.h` adds `audit_info` (66),
`audit_read` (67), `lockdown_get` (68), and `lockdown_set` (69), pinning
`UAPI_SYSCALL_MAX` and `UAPI_SYSCALL_M20_MAX` at 69. The info/read syscalls and
the setter require the initial user namespace plus `CAP_SYS_ADMIN` through the
checked copy helpers; the getter is public. A rejected privileged lockdown write
emits `AUDIT_TYPE_LOCKDOWN_PRIVILEGE`. The setter is monotonic and accepts
equal/higher levels through `lockdown_set()`, rejects values above
CONFIDENTIALITY with `-EINVAL`, and returns `-EPERM` without changing the level
for a downgrade. `container_syscall_allowed()` now fails closed for every
syscall number at or above 64 once a seccomp filter is active, preserving the
M16 two-word mask for numbers 0–63 without changing its installation ABI. The
tenth userland program, `user/m20test.c`, runs the snapshot/read/get/set/
downgrade/invalid-level workload and a new-user-namespace privilege probe.
Five kernel tests (203–207) cover the snapshot, record reads, the lockdown API
and privilege gate, the 69-call table plus seccomp boundary, and the ring-3
program.

M21 delivers the boot-lockdown and persistent-audit portion. `lockdown_parse_boot()`
scans the kernel command line for whitespace-separated `lockdown=` tokens
(`none`/`integrity`/`confidentiality`, numeric `0`/`1`/`2`) and returns the
maximum requested level without touching policy; an unrecognized value returns
`-EINVAL`. `lockdown_apply_boot()` runs once after `lockdown_init()` and before
`kmod_load_boot()`, applies the level through the monotonic setter, and emits
`AUDIT_TYPE_LOCKDOWN_BOOT` (23) with the requested level and previous level.
`audit_persist_sync()` appends the retained ring to `/mnt/audit.log` through
the VFS as a 40-byte `KAUDIT10` header plus 48-byte entries, advances a per-boot
id read from the previous header, tracks sync/record/error/dropped/last
counters, and calls `vfs_fsync`; a failed sync leaves the durable header and
retry point unchanged. `UAPI_SYS_AUDIT_SYNC` (70) exposes the flush under the
initial user namespace plus `CAP_SYS_ADMIN`, and the seccomp fail-closed rule
covers 70 unchanged. The existing `m20test.elf` gains an `audit_sync` denial
probe. Four kernel tests (208–211) cover boot parsing/application, persistence,
the 70-call table plus sync/seccomp, and the extended ring-3 program.

M22 bounds the persistent log and makes it retrievable. `audit_persist_sync()`
now rotates before an append that would push the active file past
`AUDIT_LOG_ROTATE_BYTES` (16,384): `audit_rotate()` retires and counts `.3`,
renames `.2`→`.3`, `.1`→`.2`, and the active file→`.1`, then the sync recreates
`/mnt/audit.log` with the same boot id and `records=0`. Three
`AUDIT_LOG_GENERATIONS` plus the active file bound the chain to four files, and
one 32-record ring window (1,536 bytes) always fits in a generation. The first
sync of an epoch calls `audit_next_boot_id()`, which validates the active file
and every generation, takes the maximum header boot id, and uses that plus one
(or 1 when no header is valid); entries keep the id of the producing boot, so a
retained chain can span boots. `audit_persist_set_path()` now rejects paths
where `strlen(path) + 3 > AUDIT_PERSIST_PATH_MAX` with `-ENAMETOOLONG`.
`audit_persist_stream()` walks the retained chain oldest-first (`.3`, `.2`,
`.1`, active) by zero-based index, skipping missing files and returning 1/0 at
the retained end, `-EIO` for a short/invalid header or malformed entry,
`-EBUSY` when the shared sync/stream guard is held, and `-ENODEV` without VFS.
`UAPI_SYS_AUDIT_STREAM` (71) copies one `struct uapi_audit_entry` including its
`boot_id` under the initial user namespace plus `CAP_SYS_ADMIN`; denial returns
`-EPERM` and advances the audit-denial counter, a bad output pointer returns
`-EFAULT`, and each call advances `audit_streams`. `UAPI_SYSCALL_MAX` and
`UAPI_SYSCALL_M22_MAX` are 71, and the seccomp fail-closed rule covers 71
unchanged. The reused `m20test.elf` gains `audit_stream` pointer/index and
new-user-namespace privilege probes. The KFS write path is corrected at the
same time: a partial `kfs_write()` no longer shrinks the tail, because audit
sync rewrites its 40-byte header at offset 0 after appending entries; explicit
truncation remains in `kfs_truncate()`. Four kernel tests (212–215) cover
rotation/retirement, the streaming reader, the 71-call table plus stream/seccomp,
and the extended ring-3 program.

M23 delivered the compiler stack-canary portion with one global guard. Kernel
and module objects then built with `-fstack-protector-strong
-mstack-protector-guard=global
-mstack-protector-guard-symbol=__stack_chk_guard`; the compiler emits a load
and check of the named global in functions with qualifying local stack
objects. `kernel/stack_protector.c` defines the real `uintptr_t
__stack_chk_guard` and installs it once from `stack_protector_init()`, called
as the first statement of `kmain()` before serial output and every other
subsystem. Initialization is one-shot, tries up to ten RDRAND samples when
CPUID leaf 1 advertises the instruction, and otherwise mixes the TSC with the
addresses of a stack local and the guard plus a fixed constant. A splitmix64-
style finalizer produces the value; the low byte is cleared, an all-zero
result is replaced by `0x9e3779b97f4a7c00`, and the guard is published with a
release store. It is never rotated. A mismatch calls `__stack_chk_fail`, which
increments an atomic failure count, captures the failure-path return address
(the call site inside `__stack_chk_fail`), and calls
`stack_protector_fail()`/`kpanic` with
`stack canary corrupted (return=... failures=...)`; there is no recovery,
logging-only mode, task kill, or retry. The initialization, RDRAND, and failure
helpers are marked `KERNEL_NO_STACK_PROTECTOR` so they cannot recursively
depend on a guard that is not yet valid or is known to be corrupted.
`stack_protector_report()` prints `stack: canary armed source=rdrand
low-byte=zero failures=0`. The module export table gains `__stack_chk_guard`
and `__stack_chk_fail` at version 1, so an instrumented ET_REL module can
resolve both; the loader therefore reports `exports=7`. The five recorded
sample modules contained no function that the heuristic instrumented and no
canary relocation, so M23 claimed resolvability, not an exercised module
canary; M24 updates `m12sample` with instrumented probes, as described below.
Two tests (216–217) verify the guard and check function and scan the
safe probe for a direct `call rel32` to `__stack_chk_fail`; a separate
`PANIC_TEST=1 CANARY_TEST=1` build performs a 40-byte overflow into a 32-byte
array so the 8-byte canary slot is corrupted while the saved frame pointer and
return address remain intact, and requires the fail-closed panic.

M24 extends that compiler-canary scope to TLS per-CPU/per-task guards,
userland, and an exercised module canary. Kernel and module objects build with
`-fstack-protector-strong -mstack-protector-guard=tls
-mstack-protector-guard-reg=fs`, so the compiler reads and checks `%fs:0x28`
instead of a named global. The missing `-mstack-protector-guard-reg=fs`
initially let GCC default to `%gs:0x28`, which triple-faulted early boot; the
explicit register fixed it. `struct percpu` carries a 64-bit boot
`stack_guard`; `stack_protector_init()` seeds the BSP slot before serial
output, `stack_protector_rebind_bsp()` rebinds `MSR_IA32_FS_BASE` after
`boot_snapshot()` identifies the BSP index, and AP entry assembly loads its
`fs_base` from `struct ap_bootstrap`. `gdt_load()` preserves and restores
`MSR_IA32_FS_BASE` because reloading long-mode segment selectors clears the
base. Every scheduler thread owns a `canary`, and the scheduler calls
`stack_protector_bind_guard(&next->canary)` immediately before
`context_switch()`, so the incoming thread's `%fs:0x28` is valid for its whole
run. `__stack_chk_fail` is now a small assembly tail jump to
`stack_protector_fail()`, which makes the captured return address the real
instrumented caller instead of an intermediate `__stack_chk_fail` frame. The
panic detail adds a lock-free `module=<name>` field when
`kmod_name_for_address()` attributes the address to a loaded module; the
ownership range includes `text_end` because a noreturn failure stub can be the
final text instruction. The legacy global `__stack_chk_guard` and the
seven-symbol export table remain for older global-guard modules, while
`m12sample` now exports ten functions and has 25 relocations. User programs
build with `-fstack-protector-strong` against a global guard at fixed user VA
`0x600000`; the loader seeds a per-process canary, maps the page read-only, and
forked children inherit it. Userland `__stack_chk_fail` exits with status
`0x5a`, and `m20test.elf` forks a deliberate overflow child. The `m12sample`
probes `kmod_stack_probe`, `kmod_stack_guard`, and `kmod_canary_overflow` let
the kernel scan the module text for both TLS forms and trigger a module
overflow in the dedicated build. Five tests (218–222) cover per-CPU guards and
FS bases, distinct per-task canaries and scheduler binding, module
instrumentation/ownership, the unchanged 71-call ABI and user guard constants,
and the ring-3 program. Because M19 intentionally leaves lockdown at
`CONFIDENTIALITY`, the self-test loads `m12sample` through the selftest-only
`kmod_load_boot_selftest()` entry, which bypasses the lockdown check inside
`kmod_load_internal()`; normal `kmod_load_boot()` still enforces lockdown, and
the M19 gate remains valid.

M25 makes module signatures mandatory. Every ET_REL module is linked with
`ld -r` and then receives a 320-byte trailer after the complete ELF:
`"KMODSIG1"`, version 1, algorithm 1 (RSA-2048 PKCS#1 v1.5 + SHA-256), key id
1, zero reserved, an eight-byte payload length, a 32-byte SHA-256 digest, and a
256-byte signature. The kernel embeds only the 256-byte public modulus and its
SHA-256 fingerprint
`f79e1d4f438de3644c8631c582b3b3ae3496f309b1de5db5b46e103257aa81f5`, with
public exponent 65537. `kernel/crypto/sha256.c` provides one-shot and streaming
SHA-256, and `kernel/crypto/rsa.c` performs bit-serial 2048-bit limb
exponentiation plus strict PKCS#1 v1.5 DigestInfo and padding checks. The
loader checks the trailer after lockdown and before ELF parsing, mapping,
relocation, or execution, increments `signatures_verified` or
`signature_failures`, emits `AUDIT_TYPE_MODULE_SIGNATURE` (32), and has no
release off switch. Five tests (223–227) cover the hash, the RSA known-answer
and mutations, all five boot-module trailers, loader denial of unsigned,
tampered, malformed, and bad-signature images, and the unchanged 71-call ABI.
The M12 mutation tests use the self-test-only unchecked loader entry;
signature-enforcing entries are used everywhere else. The committed private
exponent in `certs/m25-test-key.json` is a mechanism test key, not a production
trust anchor.

M26 makes the kernel image relocatable and randomizes its virtual base. The
kernel builds with `-fPIE -mcmodel=small`, links `-static -pie` at `. = 0`, and
emits a `PT_DYNAMIC` program header with a `.rela.dyn` table of 2,859
self-test or 2,444 release `R_X86_64_RELATIVE` entries. `.dynamic` precedes
`.data`, and `.got` inputs are folded into `.data`. With `kaslr: yes`, Limine
chooses a page-aligned base in the topmost 2 GiB and applies the relocations
before entering `_start`. Entry assembly reaches the boot stack with
`lea rsp, [rel kernel_stack_top]`. The generated `.ksymtab` retains link-time
addresses, and `symbols_init()` derives a runtime bias from the relocated
`__kernel_start` so symbol lookup returns runtime addresses. The eight-slot
module arena is anchored 512 MiB above the kernel image, or 512 MiB below it
when the upper anchor plus the 32 MiB arena would wrap, keeping module
PC-relative relocations against kernel exports within signed 32-bit reach.
Limine also randomizes the HHDM offset when KASLR is active, so the kernel
uses the offset reported in the boot response rather than a fixed constant.
Six tests (228–233) cover the runtime base, the relocated 256-entry ISR table,
symbol rebasing, the module arena, the HHDM mirror, and the unchanged 71-call
ABI. `tools/check-kaslr.py` gates the static dynamic-relocation contract and
`tools/check-kaslr-logs.py` requires distinct runtime bases across boot logs.
M26 randomizes the image only; it makes no entropy claim and does not
randomize physical addresses, userland `ET_EXEC` addresses, stacks, heaps,
mmap windows, or individual module slots.

M27 adds kernel page-table isolation for the recorded scope. The kernel keeps
one complete root from `paging_pml4_physical()` and every ring-0 path runs on
it. `paging_create_address_space()` builds a minimal user root containing only
the lower-half user mappings plus a supervisor-only entry set: the page-aligned
`.entry.text` page, the page-aligned IDT, one per-CPU metadata page with the
GDT/TSS/transition fields, the three per-CPU IST stacks, and all 32 scheduler
thread stacks. The kernel half uses private upper-level tables per root; the
destroy path frees those tables and never kernel leaf frames. Every ISR stub
and `isr_common` live in `.entry.text`; entry saves the interrupted CR3,
switches to `kernel_cr3`, and then calls C. The return path restores the saved
root immediately before `iretq`. `syscall_entry` switches to the kernel root
before dispatch and restores the published `user_cr3` before returning.
`usermode_enter()` and `usermode_resume()` activate the process root at the
last instruction. The scheduler stays on the kernel root, publishes the next
thread's `user_cr3`, and installs the next TSS RSP0 and syscall stack with
interrupts disabled. HHDM leaves are no longer `PAGE_GLOBAL`, so a CR3 write
flushes direct-map translations. Checked user copies resolve user PTEs in the
process root and copy through the HHDM, so they never switch CR3. Six tests
(234–239) cover the entry layout, user-root construction, supervisor
isolation, real ring-3 transitions, non-global HHDM mappings, and the
unchanged 71-call ABI.

M28 adds PCID/ASID tagging for the KPTI roots. `paging_init()` enables the
feature only when CPUID reports both PCID and INVPCID. The BSP sets
CR4.PCIDE, and each AP repeats the CPUID check and sets CR4.PCIDE before it
enters the scheduler. A CPU missing either bit leaves CR4.PCIDE clear; there
is no partial mode. PCID 0 is reserved for the kernel root, and every ring-0
path continues to run on `kernel_cr3`, whose low 12 bits are zero. Processes
allocate identifiers 1–4095 from a 4,096-bit bitmap. The process keeps an
untagged `root` for page-table walks and publishes
`user_cr3 = paging_user_cr3(root, pcid)`, which copies bits 63:12 unchanged
and stores the identifier in bits 11:0. `sched_schedule()` publishes that
tagged value and entry assembly loads it at the ring boundary;
`paging_current_root()` and `paging_flush_root()` mask the identifier when
they compare roots. `paging_invalidate_pcid()` issues INVPCID type 1 for one
context, runs `smp_tlb_shootdown()` for peers, and release calls it before
clearing the bitmap bit, so a recycled identifier starts without stale
translations. `paging_flush_tlb()` uses INVPCID type 2 (all contexts,
including globals) when PCID is active and falls back to the CR4.PGE toggle
otherwise. Six tests (240–245) cover feature gating, allocator lifecycle,
tagged-CR3 construction, real ring-3 transitions, invalidation/fallback, and
the unchanged ABI. The KVM matrix executes the tagged path; TCG exposes
neither feature and executes the M27 untagged fallback.

M29 adds supervisor CET-IBT and per-process user CET shadow stacks. The kernel
is compiled with `-fcf-protection=branch`, so indirect-call targets begin with
ENDBR. `cpu_detect_cet()` reads CPUID leaf 7 CET-SS and CET-IBT independently
on the BSP and every AP. When CET-IBT is present, the BSP and each AP set
CR4.CET and program `IA32_S_CET = CET_ENDBR_EN`; kernel shadow stacks remain
deliberately disabled, so supervisor execution keeps using the ordinary kernel
stacks. When CET-SS is present, `cpu_enable_user_shstk()` programs
`IA32_U_CET = CET_SHSTK_EN` with WRSS clear. Every user process then receives
a private 16 KiB shadow-stack VMA at the fixed user address `0x7000000000`.
`vm_shadow_stack_create()` maps `PAGE_USER|PAGE_PRESENT|PAGE_DIRTY|PAGE_NX`
with write clear: the architectural Write=0/Dirty=1 signature identifies the
shadow stack, and no separate software PTE bit is used. The initial PL3 SSP
is the region top, `0x7000004000`. `fork` deep-copies the pages rather than
sharing them copy-on-write and resumes the child at the parent's captured
`IA32_PL3_SSP`; the scheduler stores and reloads a per-thread `user_ssp`
around `context_switch()` only when the feature is enabled. User #CP
terminates the process with status 149 and increments the CET accounting;
shadow-stack page faults increment `ss_faults`. CPUs without the matching
CPUID bit keep the unmodified path, and the software `int $21` test proves the
status-149 user-exception path without CET hardware. Nine tests (246–254)
cover CPUID gating, control/MSR setup, #CP decode, mapping and protection,
fork deep-copy, the software vector-21 exit, the ring-3 workload, IBT target
behavior, and the unchanged ABI. Neither accelerator on the recording host
implements CET: QEMU TCG rejects `cet-ss`/`cet-ibt`, and the KVM i5-7200U
CPUID lacks both, so hardware #CP, shadow-stack pushes, and IBT violations are
not claimed.

M30 rotates the TLS kernel stack guard at ring-3 boundaries. The legacy global
`__stack_chk_guard` and its module exports remain fixed for modules built
against the old ABI; only the per-thread TLS value at `%fs:0x28`, which is also
the scheduler's per-thread canary slot, changes. `stack_protector_rotate_current()`
generates a fresh low-byte-zero canary, writes it through `%fs:0x28`, and
increments one of seven reason counters (`SYSCALL_ENTRY`, `SYSCALL_EXIT`,
`IRQ_ENTRY`, `IRQ_EXIT`, `INITIAL_ENTRY`, `TEST`, and the unused slot 0). The
helper and its set/retire companions are `KERNEL_NO_STACK_PROTECTOR`: they run
without a compiler canary frame, so changing the guard cannot break their own
epilogue. Rotation happens only where no live instrumented C frame is
outstanding. The syscall entry stub rotates after the kernel stack and saved
user state are established; the syscall exit stub rotates immediately before
`iretq`. User-origin interrupt entry rotates after the common frame is built
and exit rotates just before return, with interrupts disabled around the swap.
Initial ring-3 entry and fork resume rotate at the same boundary. Interrupted
kernel-mode frames never rotate, so their saved guards still match. The
test-only roundtrip rotates from a no-canary frame, verifies the new value
through `%fs:0x28`, the scheduler slot, and a canary-instrumented probe, then
restores the original value before returning. On thread release,
`stack_protector_retire_guard()` zeroes the slot and counts one retirement; a
new thread seeds through `stack_protector_next_canary()` before its first
switch. Userland keeps the M24 per-process guard at `0x600000`: fork inherits
it unchanged and only a fresh load reseeds it. The rotation report prints
`stack: canary rotations=... seeds=... retires=... syscall_entry=...
syscall_exit=... irq_entry=... irq_exit=... initial=... test=... failures=0`.
Five tests (255–259) cover the safe roundtrip, real ring-3 syscall and IRQ
transitions, thread seed/retire/reseed, and the unchanged ABI. Rotation needs
no optional CPU feature, so both accelerators execute it.

M31 adds the module-signing key lifecycle. The fixed compiled-in key becomes an
eight-slot RSA-2048 keyring in `kernel/module_keyring.c`, protected by one
IRQ-safe spinlock. Each slot stores an id, a state (`EMPTY`, `TRUSTED`, or
`REVOKED`), a 256-byte big-endian modulus, and a 32-byte SHA-256 fingerprint.
`struct module_key_material` is a copied snapshot returned after the lock is
dropped, so verification never holds keyring state while doing RSA. The loader
initializes the keyring from the compiled-in M25 anchor as id 1 on every boot.
Provisioning validates that the modulus is exactly 256 bytes, nonzero, and has
its top bit set, recomputes SHA-256 over the modulus, and rejects a fingerprint
mismatch, id 0, a duplicate id, a duplicate fingerprint, or any id or
fingerprint that was ever revoked. Revoked slots are never reused or cleared,
which is what makes revocation permanent for the boot without a separate
tombstone table. Rotation from the current trusted key to another trusted key
moves the old key to `REVOKED` and publishes the next key as trusted in one
locked step; rotating from a revoked key, to a revoked key, to itself, or to an
unknown id fails. Revocation changes a trusted slot to permanent `REVOKED` and
returns `EACCES` on a second attempt. `kmod_signature_verify()` reads the
trailer key id, acquires that key's material under lock, and runs the existing
RSA-2048/PKCS#1 v1.5/SHA-256 check: an unknown id is `EINVAL`, a revoked id is
`EACCES`, and digest/signature mismatches remain `EACCES`.
`kmod_signature_peek_key_id()` exposes the trailer id before RSA so a denial
audit can name the offending id. Audit types 33–36 record provision, rotation,
revocation, and denial, and module-signature denials now carry the trailer key
id. The keyring counters cover provisions, rotations, revocations,
verifications, and verification failures, plus trusted/revoked gauges; the
report prints a summary and one line per occupied slot with the hex
fingerprint. The key-2 fixture is signed with `certs/m31-test-key.json` and
packed into the initramfs as `/bin/m31module`, not passed as a Limine module.
Six tests (260–265) cover boot and key-2 provisioning with every rejection
path, two-key verification, tamper denial, rotation, permanent revocation and
reuse denial, and the unchanged 71-call ABI. The tests are one-shot per boot:
tests 263 and 264 leave every key revoked, so later tests cannot verify through
the keyring. The M24 module-canary probe uses the self-test-only unchecked
loader for that reason; the verified loader is still proved to deny revoked
keys by tests 263 and 264.

M32 adds speculative-execution mitigations in `kernel/speculation.c`,
`include/kernel/speculation.h`, and `kernel/arch/x86_64/retpoline.asm`. The
indirect-branch baseline is unconditional: the Makefile builds kernel C objects
with `-mindirect-branch=thunk-extern -mindirect-branch-register`, and the
assembly file defines fifteen global register thunks
`__x86_indirect_thunk_{rax,rbx,rcx,rdx,rsi,rdi,rbp,r8,r9,r10,r11,r12,r13,r14,r15}`.
Each thunk is a call into a two-part sequence: the call pushes the target as a
return address, a `pause`/`lfence` trap never falls through, and the capture
path replaces the return-address slot with the real target before `ret`. Module
objects build with `-mindirect-branch=thunk-inline` so they carry their own
thunks and do not consume a slot in the seven-symbol kernel export whitelist.
The thunk address table used by the retpoline test is writable `.data`; a const
table would leave `R_X86_64_64` relocations in `.rodata` and force `DT_TEXTREL`
in the relocated PIE image.

Detection runs once on the BSP in `speculation_init()`. It reads CPUID leaf 7
subleaf 0 for MD_CLEAR, IBRS/IBPB, STIBP, L1D_FLUSH, ARCH_CAPABILITIES, SSBD,
and RTM, and, when ARCH_CAPABILITIES is reported, reads
`IA32_ARCH_CAPABILITIES` for RDCL_NO, IBRS_ALL, RSBA, SSB_NO, MDS_NO, TAA_NO,
BHI_NO, and TSX_CTRL, and CPUID.7.2:EDX for BHI_CTRL; the M40 section covers
the RSB and BHI additions. The policy is conservative: without a capability bit that proves the
CPU is unaffected, the matching vulnerability is treated as present. Thus
`mds_vulnerable = !MDS_NO`, `l1tf_vulnerable = !RDCL_NO`,
`ssb_vulnerable = !SSB_NO`, and `taa_vulnerable = !TAA_NO && RTM`. Controls are
enabled only when the CPUID feature exists: IBRS/IBPB and STIBP when
enumerated, SSBD when enumerated and SSB-vulnerable, TSX disable when TAA
applies and TSX_CTRL exists, VERW when MD_CLEAR exists and either MDS is
possible or TAA remains possible after the TSX decision, and L1D flush when
L1TF is possible and L1D_FLUSH is enumerated. The detection and applied policy
are reported separately, so a KVM host can print `m32: detection ...
mds=vulnerable` while `spec: policy` says `mds=clear` because the mitigation is
active.

`speculation_apply_controls()` is called from `cpu_apply_controls()` on the
BSP and every AP after the per-CPU feature setup. It writes `IA32_SPEC_CTRL`
once with the enabled IBRS/STIBP/SSBD bits, reads it back, writes
`IA32_TSX_CTRL` when the TAA policy requires it, and refines `verw_on` from the
observed TSX state. The report's `cpus_configured` must equal the online CPU
count. Policy is detected once on the BSP and applied uniformly; there is no
heterogeneous per-CPU detection. The scheduler calls
`speculation_context_switch(old->process, next->process)` after the CR3
decision and before the incoming thread resumes; IBPB is issued only when the
process pointers differ and IBRS/IBPB is enumerated, so kernel-only thread
switches do not pay for it.

The ring-3 buffer-clear hook runs from four entry points:
`speculation_user_exit()` in `syscall_entry` after the final M30 canary
rotation, in `usermode_enter()` before the user frame is built, in
`usermode_resume()` before the resume frame is built, and in `isr_common` only
when the interrupted context was CPL3. When `verw_on` is set the hook executes
VERW immediately before the return to CPL3 and increments the flushed counter;
otherwise it increments the skipped counter. The interrupt path executes
`sub rsp, 16`, aligns `rsp` down, clears `ebp`, calls the hook, and restores the
original `rsp`, so the hook's return address sits below the saved-CR3 slot and
the M27/M28 return path still finds the correct root. `speculation_l1tf_vm_entry()`
runs immediately before `vmx_launch()` after interrupts are disabled and writes
`IA32_FLUSH_CMD` when L1TF is possible and L1D_FLUSH is enumerated, otherwise
it records a skip.

Five `spec:` lines report features, architectural capabilities, applied
policy, controls, and cumulative counters (SPEC_CTRL writes, per-control
writes, IBPB requests and process-changing switches, TSX writes, L1D requests
and skips, buffer-clear calls/VERW/skips, and ring-3 exits). Six tests (266–271)
cover detection/policy consistency and per-CPU application, thunk shape plus a
text call-site scan, control-bit writability and restoration, IBPB accounting
across a real ring-3 process switch, one buffer-clear decision per ring-3 exit
plus the VM-entry flush, and the unchanged 71-call ABI. Tests 269 and 270 reuse
`/bin/m30test` as the ring-3 workload. M32 adds no syscall, Limine module, or
user program.

M33 adds forward-edge CFI in `kernel/cfi.c` and `include/kernel/cfi.h`. This
is a typed target registry, not a linker-collected table: the syscall table,
module loader, live-patch layer, and self-tests explicitly register indirect
targets. Each of 512 records stores a canonical address, a 32-bit interface
type, flags, and a 48-byte name; up to 32 executable ranges describe kernel
text and mapped module text. `cfi_init()` installs the permanent kernel range
from `__text_start` to `__text_end` before any syscall registration.
`cfi_register_range()` adds module text, and `cfi_unregister_range()` plus
`cfi_unregister_targets()` remove it only after module teardown. A target is
accepted only if it lies in a registered range, starts with `f3 0f 1e fa`
(ENDBR64), and has a non-zero type and name. Registration is idempotent for
the same address/type pair and bounded by `CFI_REGISTRY_CAPACITY`.

`cfi_check(target, type)` increments the check counter and then, under the
registry lock, revalidates the same properties at call time: non-zero canonical
address, registered executable range, an exact address/type record, and the
current ENDBR64 bytes. The registry distinguishes invalid argument, outside
text, unregistered target, wrong type, missing ENDBR, and full registry
reasons. A denial increments the total and per-reason counters and emits
`AUDIT_TYPE_CFI_DENIED` with the target in `subject` and requested type in
`detail`. Syscall initialization registers all 71 handlers as
`CFI_TYPE_SYSCALL` and `syscall_invoke_counted()` checks before dispatch.
Module loading registers its mapped text range, init/exit as
`CFI_TYPE_MODULE_ENTRY`, and every export as `CFI_TYPE_MODULE_EXPORT`;
`kmod_guard_invoke()` checks the expected type before every init, exit, or
export call, and `kmod_unload` removes the range and all target records.
Live-patch registration requires the replacement to be in text and registers
it as `CFI_TYPE_LIVEPATCH`; `livepatch_apply()` rechecks it before writing the
five-byte jump. Five tests (272–276) cover registry semantics and audit,
all 71 syscall targets plus 71 deliberate wrong-type checks, both live-patch
replacements, a real module's 12 init/export records and their removal on
unload, and the unchanged ABI. This is software CFI layered on the
architectural ENDBR marker. It does not prove hardware CET-IBT is active, does
not protect backward edges, and does not cover every indirect branch in the
kernel; the retpoline baseline remains the branch-predictor mitigation.

M34 adds Secure Boot discovery in `kernel/secureboot.c` and
`include/kernel/secureboot.h`. The probe runs from `kmain` after
`boot_snapshot()` and before `paging_init()`, when the UEFI runtime service
table supplied through Limine is still reachable. It reads the global
`SecureBoot` and `SetupMode` variables, treating `EFI_NOT_FOUND` as an
ordinary inactive UEFI platform, a missing system table or runtime services
as `unsupported` (BIOS), `SetupMode=1` as `setup`, and `SecureBoot=1` with
`SetupMode=0` as `active`. The runtime call runs under a temporary page table
that identity-maps the low 4 GiB, copies the high-half PML4 entries, switches
CR3, and clears and restores CR4.CET. No runtime service is called after
paging initialization.

`secureboot_apply_boot()` parses `secureboot=off|detect|require` (default
`detect`), applies the strictest repeated token, rejects malformed tokens with
a boot panic, and evaluates a 3×5 state/policy matrix. `require` emits
`[ERROR] secureboot: denied ...`, records
`AUDIT_TYPE_SECUREBOOT_DENIED`, and panics with
`secureboot: require policy but firmware is not in Secure Boot user mode`
before self-tests or module loading. Every evaluation records
`AUDIT_TYPE_SECUREBOOT_STATE` with state and policy flags. Active Secure Boot
raises lockdown to `INTEGRITY`. The test image uses a per-build self-signed
RSA-2048 certificate, Authenticode-signed Limine and bootstrap, a
BLAKE2b-512-hashed `limine.conf`, and authenticated db/KEK/PK enrollment with
PK last. Six tests (277–282) cover parsing, the policy matrix, state
observation, audit records, the active lockdown transition, and the unchanged
ABI. Production firmware key management, revocation databases, TPM-backed
measurement, and hardware attestation are not claimed.

M35 adds measured boot in `kernel/tpm.c` and `include/kernel/tpm.h`, with the
Limine event-log snapshot in `kernel/boot.c`. `tpm_probe()` scans ACPI for the
`TPM2` table, requires start method 7 (CRB), rejects a control address outside
the direct map, and derives the CRB head page as `control_address - 0x40`.
It checks the CRB interface ID selector and capability bits, requests
locality 0, waits for `CMD_READY` with bounded polling, sends
`TPM2_Startup(CLEAR)` and `TPM2_SelfTest(fullTest=1)` (accepting
`TPM_RC_INITIALIZE` when firmware already started the TPM), and records every
command, failure, read, and extend. Command headers, sizes, response tags,
and response codes are validated before parameters are parsed.

`tpm_pcr_read()` issues `TPM2_PCR_Read`, checks the returned selection echo,
and extracts the SHA-256 digest. `tpm_pcr_extend()` uses the TPM2 one-auth
command form: tag `TPM2_ST_SESSIONS`, the PCR handle, a nine-byte
authorization area naming `TPM_RS_PW` with an empty nonce and HMAC, then the
one-digest `TPML_DIGEST_VALUES`. The resulting 65-byte command is visible in
the swtpm trace as `80 02 00 00 00 41 00 00 01 82`. A command without the
password session is rejected with `TPM_RC_AUTH_MISSING` (`0x125`).

`boot.c` requests `LIMINE_TPM_EVENT_LOG_REQUEST_ID` and copies the raw TCG2
log into a fixed 256 KiB kernel buffer before `pmm_reclaim_bootloader()`.
`tpm.c` validates the `Spec ID Event03` header, rejects non-SHA-256-only
records and malformed lengths, and walks `TCG_PCR_EVENT2` records. It replays
the SHA-256 chain for PCR 8 and PCR 9 and compares each replay with a TPM
read. PCR 8 contains `cmdline: `, `path: `, and `module_path: ` descriptions;
PCR 9 contains `limine_cfg`, kernel bytes, and module bytes. The event log is
untrusted input: sizes are bounded by the copied length, digest counts are
bounded, and unsupported algorithms fail parsing rather than being skipped
silently.

The kernel measurement log has eight entries: `kernel-build`, `cmdline`,
`secureboot`, and one `module:<basename>` per signed module. Each entry stores
the SHA-256 digest of its data and the running chain value
`SHA-256(previous || digest)`. The full software chain is computed before any
hardware extend, so an extend failure cannot leave a partially filled log.
When a TPM is ready, each digest is extended into PCR 10 in log order and the
PCR is read back and compared with the software chain. With no TPM the chain
is still complete and is reported as software-only.

`tpm_apply_boot()` parses `tpm=off|auto|require` (default `auto`), selects the
strictest repeated token, panics on malformed tokens, disables all TPM use for
`off`, and evaluates the boot decision. `require` emits
`[ERROR] tpm: denied ...`, records `AUDIT_TYPE_TPM_DENIED`, and panics with
`tpm: require policy but no usable TPM 2.0 CRB was found` before self-tests or
module loading. `auto` falls back to software measurement. Every evaluation
records `AUDIT_TYPE_TPM_STATE` with the state/policy subject. Seven tests
(283–289) cover ACPI/CRB discovery, startup/self-test, PCR replay, the
measurement log, deterministic non-idempotent extends, policy/audit, and the
unchanged ABI. Remote attestation, event-log signing, TPM NV indices, and
physical TPM validation are not claimed; M43 later adds PCR-policy sealing.

M36 adds certificate-chain key management in `kernel/module_keyring.c`, the
canonical layout in `include/kernel/module_certificate.h`, and per-build
fixture generation in `tools/make-key-certs.py`. A key record now carries its
issuer fingerprint, subject fingerprint, chain depth, half-open validity
window, and an `EXPIRED` state in addition to the M31 material and state.
`module_keyring_import_certificate()` validates the fixed 608-byte record
(352-byte body plus a 256-byte RSA-2048 PKCS#1 v1.5 SHA-256 signature),
recomputes the subject fingerprint from the modulus, compares the issuer
fingerprint to a provisioned trusted key, verifies the signature over the
canonical body, rejects depth 0, depth 3, cycles, empty or reversed windows,
not-yet-valid and expired certificates, and duplicate material before
publishing the key.

The fixture chain is the committed M25 root at depth 0, the committed M31 key
as intermediate id 2 at depth 1, and per-build leaf id 3 and short-window id 4
at depth 2. The leaf signs `modules/m36sample.c`; the short key has window
`[1000,2000)`; the per-build grandchild id 5 is signed by the leaf at depth 3
and must be rejected. `module_keyring_acquire()` checks the window on every
use. At `now >= not_after` the key transitions once to terminal `EXPIRED`,
increments the expiry counter, emits `AUDIT_TYPE_MODULE_KEY_EXPIRED`, and can
no longer be acquired, rotated from or to, revoked, or imported again.
Revocation and expiry are tombstones, not deletions.

The persistent store is a 56-byte header (`MODULE_KEY_STORE_MAGIC`
`0x4D4B53544F524531`, version, 352-byte record size, count) plus 352-byte
records containing material, state, depth, window, fingerprints, and issuer
linkage. The SHA-256 checksum covers the header with the checksum field zeroed
plus every record. Save writes `<path>.tmp`, fsyncs it, and renames it over the
destination; the VFS rename primitive returns `-EEXIST` when the destination
exists, so the keyring unlinks the old image and retries without ever writing
the destination in place. Load validates exact size, magic/version/geometry,
checksum, every record, duplicate ids, issuer/depth linkage, windows, and
conflicts with the live keyring; validation completes before any record is
applied, so a rejected image leaves the keyring unchanged. Store operations
emit `AUDIT_TYPE_MODULE_KEY_STORE`.

Six tests (290–295) cover import plus fourteen denials, the depth-2 chain and
leaf-signed module, the expiry boundary and terminal state, save/load with
tombstone survival, seven corrupt-store denials and atomic rejection, and the
unchanged ABI. The final report is 2 trusted, 1 revoked, 1 expired, 3
certificates, chain depth 2, 2 saves, 1 load, and 7 store errors. A hardware
key root, revocation distribution, remote attestation, TPM
ownership/provisioning, production key custody, and wall-clock freshness
across boots are not claimed; M43 later seals the store at rest.

M37 makes instrumentation exhaustive across kernel and module C code. The
build uses `-fstack-protector-all` (every function, not only those with
qualifying arrays), `-finstrument-functions` (a compiler hook at every C entry
and exit), and `-fno-partial-inlining` so the emitted prologue remains
attributable to its source function. `tools/gen-functions.py` runs between the
first and second links: the first link reserves `.kfncov` at a fixed size
(0x12000 bytes) so filling the table cannot move code or data, and the second
link emits a sorted array of link-time function addresses under magic
`0x4D3337464E435631`. The table capacity is 8192; the self-test image records
3103 functions and the release image 2467.

At boot `instrumentation_init()` computes the runtime PIE bias from
`__kernel_start` minus the stored link base and translates every table entry.
Lookup is an exact open-addressed address-to-index hash with 16384 slots,
backed by a 64-entry direct-mapped per-CPU cache. Each possible CPU owns an
8192-bit coverage bitmap, entry and exit counters, a new-function counter, a
suppressed-entry counter, and an in-callback recursion flag; a global bitmap
maintains the unique covered total. The compiler hook enters through an
assembly ENDBR64 stub (`instrumentation_callback_enter`) that jumps to
`instrumentation_record_enter`; the stub and the C bodies are built
`no_instrument_function` and `no_stack_protector` because they run before the
bootstrap `%fs:0x28` guard exists. `instrumentation_callback_exit` is the
matching exit stub. A per-CPU `in_callback` flag suppresses nested entries and
increments the suppressed counter instead of recursing; the callback's only
callee is deliberately non-instrumented.

Modules build with the same flags. `module_loader.c` exports the hooks through
`cyg_enter_entry`/`cyg_exit_entry`, registers a module's executable text range
on load, records a 2048-bit hashed per-module coverage bitmap plus entry
counters, and unregisters the range before unmapping on unload. Sixteen module
slots are available. Seven tests (296–302) cover real leaf and `strlen`
prologues, coverage growth and uniqueness, key-subsystem coverage, callback
recursion suppression, per-CPU accounting, module range/coverage registration
and removal, and the unchanged 71-call ABI. The companion
`tools/check-instrumentation.py` walks the C objects recorded by dependency
files and requires ENDBR64 plus a `%fs:0x28` reference in every function, with
`tools/instrumentation-exceptions.txt` naming the 14 bootstrap/rotation
exceptions. It audits 2783 self-test functions across 132 objects (2769
canaries, zero ENDBR exceptions) and 2154 release functions across 91 objects
(2141 canaries). Branch coverage, line coverage, collision-free module
coverage, a performance budget, hardware CET enforcement, and coverage-guided
fuzzing are not claimed.

M38 closes the Stage 11 plan with a consolidated side-channel regression
suite. `include/kernel/nospec.h` provides an always-inline branchless
`cmpq`/`sbbq` mask: `nospec_mask(index, limit)` returns all ones only for
`index < limit`, and `nospec_index()` ANDs the index with that mask. An invalid
index becomes 0 instead of a speculative out-of-range subscript.

`syscall_handler()` computes the masked index before the table access and
increments a mask counter for every probe; an out-of-range number still
returns NULL so `syscall_invoke_counted()` reports `-ENOSYS`. The name lookup
in the same function also uses the masked index. `syscall_report()` appends
`nospec_masks=<n>`, and `syscall_nospec_masks()` exposes the counter to the
test. `kmod_call()` masks the export-array index in the same way before
`strcmp`, accounts every probe, and `kmod_nospec_masks()` exposes its counter.
The mask protects the array bounds; it is not a general speculation barrier.

Seven tests (303–309) reuse no new syscall or Limine module and add one
initramfs-only program, `/bin/m38test`. `sidechannel.map_isolation` creates a
user root and proves ordinary kernel text/rodata/data/BSS and HHDM are absent
while the page-aligned `.entry.text` page is present, supervisor, and
executable; it also pins the KASLR base. `sidechannel.transitions` runs
`/bin/m30test` and rechecks KPTI entries/returns, rotation reasons, IBPB,
VERW, L1D request/skip gating, canary failures, and CR3/PCID state.
`sidechannel.retpoline` validates the fifteen thunk shapes and counts 44 kernel
call sites. `nospec.mask` checks 8,943 exhaustive and edge-case indices;
`nospec.dispatch` checks eight invalid syscall numbers and a missing module
export with exact mask accounting. `sidechannel.user_probe` loads
`/bin/m38test`, whose CPL3 read of `0xffffffff80000000` must fault with vector
14 and exit status 142 instead of returning data. `sidechannel.cache_timing`
flushes a strided kernel buffer (when CLFLUSH exists), samples 64 cold and 64
warm TSC reads with interrupts disabled, and reports medians as a calibration
probe. TCG reports indistinguishable medians, KVM reports distinguishable
medians, and neither result proves or disproves a usable attack.

M39 opens Stage 12 with microcode revision discovery and a boot policy. The
revision is read with Intel's documented sequence: zero `IA32_BIOS_SIGN_ID`
(MSR `0x8b`), execute `CPUID.1`, then read the MSR and use bits 63:32. The
kernel records vendor, family, model, stepping, revision, and per-CPU
agreement. Discovery is gated on `GenuineIntel`; an AMD-family or non-Intel
platform reports `unsupported` instead of being compared with an Intel table.

A small family/model/stepping table supplies project revision floors for the
families this project boots: 0x4E/0x5E fallback 0xf0, 0x8E stepping 9-11
0xf6 and stepping 12 0x100, 0x9E stepping 9 0xf8, 10 0xfa, 11 0xf6, 12 0xf8,
13 0x104, and 0xA6 stepping 0 0x102, 1 0x100. Steppings not listed use a
conservative per-model fallback, and an unknown family/model is `unknown`,
never `patched`. The table is a recorded floor, not an Intel support statement.

`microcode=off|warn|require` is parsed from the boot command line and defaults
to `warn`. `require` fails closed when the signature is unreadable, the model is
unknown, an AP did not report or reports a different revision, or any CPU is
below the floor. `off` still records and audits state but never gates boot.
Invalid tokens are rejected and fail boot. `microcode_observe_cpu()` runs after
each AP installs its per-CPU state; a non-ok observation emits an audit record
with the CPU index as its subject. Audit types 44 and 45 carry state and
denial; the state detail packs the policy, status, below/unknown/mismatch
counts into one word.

Five tests (310–314) cover discovery and per-CPU agreement, token parsing and
invalid inputs, at/above/below-floor and unknown-model evaluation plus the
self-test override, the read-only report, and the unchanged 71-call ABI. The
`microcode_test_revision=<hex>` boot token is parsed only by self-test
builds; it exists so the fail-closed path can be executed under QEMU, and
release builds never accept it.
The evidence matrix includes a BIOS/TCG denial for an unsupported AMD-family
signature and a UEFI/TCG below-minimum denial using the override on an Intel
0x5E model, plus a release `require` boot on the real host revision 0xf6. M39
does not load microcode, does not verify a blob, and does not claim that any
revision fixes a vulnerability.

M40 adds RSB filling and a conservative BHI policy. `kernel/arch/x86_64/rsb.asm`
defines a 27-byte `__rsb_fill` sequence: `mov ecx,32`, a `call`/`pause`/
`lfence` loop, `add rsp,0x100`, and one `ret`. The sequence is a direct-call
target and clobbers only RCX and flags. `speculation_fill_rsb(reason)` is
called on every context switch, on every ring-3 exit, and before VM entry. The
fill is skipped only when enhanced IBRS is active and `ARCH_CAP_RSBA` is
clear; the pure helper `speculation_rsb_fill_required(ibrs_all, rsba)` is
tested for all four combinations, and fills and skips are counted per reason.
The live skip path is not reachable on the recording host or QEMU TCG.

`ARCH_CAP_BHI_NO` is bit 20 of `IA32_ARCH_CAPABILITIES`. `BHI_CTRL` is
CPUID.7.2:EDX bit 4, read only for `GenuineIntel` with subleaf 2.
`SPEC_CTRL.BHI_DIS_S` (bit 10) is attempted only when the control is
enumerated, the CPU is BHI-vulnerable, and IBRS/IBPB is available. The code
sets the bit, reads `IA32_SPEC_CTRL` back, requires it to stick, and restores
the previous value on failure. The report state is `not-affected`, `disabled`,
`unsupported`, or `failed`; an unsupported host is never reported as
mitigated.

Five tests (315–319) pin the linked RSB sequence, exercise the three fill
reasons and the pure fill/skip helper, check both BHI decoders against a fresh
CPUID read, cover the complete control-gating matrix and state names, and pin
the unchanged 71-call ABI. All five self-test cells report `rsb policy=fill`
with `skips=0`; BHI is `not-affected` on the AMD-family TCG model and
`unsupported` on KVM and `Skylake-Client`. No live cell can exercise a
successful `BHI_DIS_S` write or the enhanced-IBRS/no-RSBA skip path. M40 is
structural and accounting evidence, not an attack-resistance proof.

M41 adds a userspace exploit-regression harness. `user/specprobe.c` is built
as an ordinary freestanding ring-3 `ET_EXEC` and packed into the initramfs as
`/bin/specprobe` only. The kernel invokes it with the mode in `argv[0]`:
`specprobe:control`, `specprobe:v1`, `specprobe:v2`, and
`specprobe:contract[:<requested-trials>]`. Invalid modes exit 64 and write no
record. Contract trials clamp to 1..4096. The probe owns its secret, a
one-page victim window, and a 1 MiB 256-line side-channel array; it never
receives or scans a kernel address.

The probe writes the packed 128-byte `struct uapi_specprobe_result` from
`uapi/specprobe.h`: magic `0x53455031`, version 1, mode, PID, requested and
completed trials, timing source, vendor, secret/recovered byte, leak and
masked hit/trial counts, verdict, reason, calibration, userspace target and
size, model indices, and an FNV-1a checksum at offset 120. The kernel harness
loads `/bin/specprobe` through the VFS, starts it, waits with a bounded
timeout, reads the fixed file, rejects short or trailing data, validates the
record, and requires the PID to match the process it started.

Control mode flushes a known side-channel line, touches it architecturally,
and times a direct cached read; it proves only that the timing harness can
see a known line on that cell. v1 trains a conditional-bounds gadget with 128
randomized in-bounds calls, flushes a volatile bounds-size word, paves the
secret line, and requests an out-of-bounds index. The unmasked model can fill
the secret line; the branchless `cmova` masked model indexes 0. The conditional
gadget is examined at eight page-aligned copies because the misprediction is
address-dependent on the recording microarchitecture. v2 trains an indirect
call through a volatile function pointer and switches to a safe target to look
for a BTB signal; it is best-effort, and KVM records `inconclusive/no-signal`
when no signal is seen. Contract mode runs the bounded architectural
positive-control loop.

QEMU TCG has a timing split but no speculation model, so v1 and v2 return
`verdict=inconclusive`, `reason=no-speculation` (`7u`), zero completed trials,
and zero hit counts. The kernel requires that exact shape instead of treating
an emulator artifact as a leak or a mitigation. Control and contract still
exercise the timing harness.

Four tests (320–323) validate the harness/control record, the v1 model or the
exact TCG no-speculation record, the best-effort v2 record with ring-3-exit
and RSB accounting, and the contract/ABI behavior. On KVM, v1 leaks 256/256
unmasked and 0/256 masked; v2 records `inconclusive/no-signal`. The probe is
not a proof that kernel data is reachable, that no other Spectre-v1 shape
exists, or that v2 is mitigated. It uses only userspace addresses and does not
test kernel usercopy/swapgs barriers.

M42 completes Stage 12 with the terminal syscall ABI at 73. `uapi/spec.h`
defines the packed 192-byte `struct uapi_spec_info` (magic `0x53504543`,
version 1), and `uapi/syscall.h` adds `spec_info` (72) and `spec_control`
(73). `UAPI_SYSCALL_MAX` and `UAPI_SYSCALL_M42_MAX` become 73; the M24–M41
bounds stay pinned to `UAPI_SYSCALL_M22_MAX` (71), so the retained prefix
tests keep checking the frozen historical contract.

`spec_info` copies a versioned snapshot of the speculation policy and counters
to a checked user pointer. The snapshot includes the live ABI maximum, the
caller's SSBD policy, feature/vulnerability/control bitmaps, RSB/BHI/v2 state,
the raw `IA32_ARCH_CAPABILITIES` and `IA32_SPEC_CTRL` values, counters, and
the configured CPU count. It is readable from ring 3 and reports conservative
kernel state, not a hardware attestation.

`spec_control` stores only the calling process's `ssbd_policy`. AUTO follows
the kernel default, ON forces the architectural SSBD bit on context switch,
and OFF clears it only for uid 0 and only below `LOCKDOWN_CONFIDENTIALITY`.
AUTO/ON are allowed to any process; non-root OFF and lockdown denial return
`-UAPI_EPERM`, leave the stored policy unchanged, and emit
`AUDIT_TYPE_SPEC_DENIED` (47). Accepted changes emit `AUDIT_TYPE_SPEC_POLICY`
(46). Invalid policies return `-UAPI_EINVAL` before narrowing. The live M21
boot policy raises lockdown to confidentiality for the rest of the self-test
boot, so root OFF is denied in every recorded cell and the stored ON policy
survives the denial.

The scheduler applies the incoming process's policy before its IBPB decision
and restores the kernel default when switching away (`next_process == NULL`).
Fork inherits `ssbd_policy`; teardown resets it to AUTO; a policy request
applies the new state immediately. The bit is written only when the CPU
enumerates SSBD and reports an SSB vulnerability; every other transition
counts a skip. Counters cover switches, writes, applies, releases, restores,
no-ops, skips, sets, and denials, and the report gains a `spec: ssbd` line.

`/bin/specprobe` mode 5 (`specprobe:spec`) exercises ring-3 `spec_info`, root
`spec_control` ON/OFF, fork inheritance, invalid wide policy rejection, and a
non-root child that must be denied OFF but allowed ON/AUTO; the parent stays
root to write `/specprobe-spec`. Because root OFF is denied by lockdown, the
record sets `UAPI_SPECPROBE_SPEC_FLAG_OFF_DENIED` in `reserved`, and the test
requires the flag to match the live level. Five tests (324–328) validate the
snapshot, control/audit matrix, scheduler readback or skip path, report
stability, and the ABI transition. KVM reads `IA32_SPEC_CTRL` back across
ON/OFF/AUTO and leave-process transitions with two writes (the initial ON is
a no-op because the host default already leaves SSBD set); TCG records four
skips. M42 adds two
syscalls, no Limine module, no initramfs file, and keeps `VFS_MAX_MOUNTS` at
32.

M43 opens Stage 13 with an at-rest key-store layer. `kernel/aes_gcm.c`
implements AES-256-GCM with a 12-byte nonce, 16-byte tag, GHASH, AAD, and a
constant-time `aes256_tag_equal()`. `kernel/keyseal.c` exports the M36
key-store image through `module_keyring_store_export()`, encrypts it with a
random 256-bit data key, and writes an 80-byte envelope header followed by the
TPM-sealed data-key blob, ciphertext, and tag. The header carries `KSEAL001`,
version 1, TPM/sealed flags, generation, policy, sealed/ciphertext sizes, a
TPM nonce, the SHA-256 policy digest, and reserved bytes; it is authenticated
as GCM AAD. The write path is temp file, fsync, rename, then removal of the
plaintext store.

`kernel/tpm.c` extends the M35 CRB transport with TPM2_CreatePrimary for a
restricted ECC P-256 storage key, TPM2_Create for a sealed 32-byte data-key
object, TPM2_StartAuthSession with an explicit authHash, TPM2_PolicyPCR,
TPM2_Unseal, and chunked TPM2_GetRandom. The default policy is PCR 7 and PCR
10; `pcr7` is the narrower recovery policy. The policy digest is
`SHA256(oldPolicy[32] || TPM_CC_PolicyPCR_be32 ||
TPML_PCR_SELECTION_wire || SHA256(concat(selected PCR values)))`, and a
digest mismatch is rejected before Unseal. The data key is returned only after
the TPM policy succeeds, and the M36 header/checksum/record validation still
runs after decryption.

`keyseal=off|auto|require` defaults to `auto`; `keyseal-pcr=pcr7|pcr7_10`
defaults to `pcr7_10`. Repeated mode tokens select the strictest mode,
conflicting PCR policies and malformed tokens are rejected, `off` reports
`disabled`, and `auto` reports `sealed` only after an authenticated unseal.
A fallback is reported as `unsealed` and never counted as sealed. `require`
returns `-UAPI_EPERM` and the release path panics on a missing TPM, policy
mismatch, authentication failure, or unavailable persistent storage. Audit
types 48/49 record state and denial events, and the report includes the
envelope SHA-256 and counters. Six tests (329–334) cover two NIST vectors, a
four-record seal/open/reimport cycle, policy parsing, header/nonce/generation/
blob/ciphertext/tag mutation, PCR mismatch, both require branches, and the
unchanged ABI. M43 keeps the ABI at 73, adds no syscall and no Limine module,
and keeps `VFS_MAX_MOUNTS` at 32.

M44 adds remote attestation over the same CRB transport. `kernel/tpm.c`
creates a restricted ECDSA P-256/SHA-256 attestation key under the endorsement
hierarchy with TPM2_CreatePrimary, caches its public area and handle, and
issues TPM2_Quote for a caller nonce and PCR selection. `kernel/attest.c`
assembles a self-describing record: the 176-byte `uapi_attest_quote_header`
(native little endian, magic `ATTQ`, version 1, TPM/test flags, total size,
nonce size, PCR count, component sizes, AK fingerprint, 64-byte nonce buffer,
3-byte PCR selection bitmap, SHA-256 of the quoted PCR values, and reserved
bytes), followed by the AK public area, the selected PCR values in ascending
index order, the raw `TPMS_ATTEST`, and the raw `TPMT_SIGNATURE`. The embedded
TPM structures keep their big-endian wire encoding. Quote generation is
serialized by a spinlock, and the header plus every component length must
consume exactly the returned size. The AK is an attestation key only; it is not
the module-signing key.

`UAPI_SYS_ATTEST_QUOTE` (74) copies a 1–64-byte nonce from user space with the
checked helpers, selects the TPM backend, allocates a kernel scratch buffer,
and copies the record out only after capacity validation. The synthetic test
backend exists only in `CONFIG_SELFTEST` kernels and is never selected by the
syscall. `UAPI_SYS_ATTEST_LOG` (75) pages the TCG2 firmware log (kind 0) or the
M35 kernel measurement log (kind 1) in at most 4,096-byte chunks after a
40-byte `uapi_attest_log_chunk` header; a zero output pointer with zero capacity
returns the total size. The kernel log is a 96-byte `uapi_attest_meas_header`
followed by 248-byte entries carrying label, digest, data, and the resulting
PCR 10 chain value. Unknown kinds, flags, reserved values, zero/oversized
nonces, zero/oversized masks, capacity below the header, and invalid offsets
return `-UAPI_EINVAL`; bad user pointers return `-UAPI_EFAULT`. Audit types
50/51 record quotes and denials.

The ABI rises from 73 to 75: `UAPI_SYSCALL_M44_MAX` equals
`UAPI_SYSCALL_MAX` (75), while `UAPI_SYSCALL_M42_MAX` and
`UAPI_SYSCALL_M43_MAX` stay pinned at 73 and the M24–M41 bounds stay at 71.
M44 adds no Limine module and keeps the module count at 16; the initramfs gains
`/bin/attestprobe`. That ring-3 probe requests a 32-byte nonce quote over PCR
8/9/10, pages both logs, validates the headers, and writes
`/m44/attest.bundle`, `/m44/quote.bin`, and `/m44/attest-report.txt` to a KFS
image. The bundle is a 112-byte `M44B` header followed by the quote, TCG2 log,
and kernel measurement log. `tools/verify-quote.py` version 1.0 is a
dependency-free Python verifier: it parses the bundle, verifies the ECDSA
P-256/SHA-256 signature over the `TPMS_ATTEST` body using only the returned AK
public area, checks the nonce and PCR digest, replays the TCG2 SHA-256 events
into PCR 8/9, and replays the kernel measurement chain into PCR 10. Six tests
(335–340) cover quote shape, PCR binding, nonce freshness, log replay, denial
paths, and the ABI table.

M45 adds signed, file-based revocation distribution over the M36 keyring.
`uapi/revocation.h` defines the shared 72-byte status record and the bounded
bundle constants. `include/kernel/revocation.h` and `kernel/revocation.c`
define an 80-byte `KREVB001` header (version 1, header size 80, signature
algorithm 1, entry count, monotonic serial, `issued_at`, issuer id, flags, and
a 32-byte issuer SHA-256 fingerprint), 40-byte entries (`uint32_t key_id`,
`uint32_t flags`, 32-byte key fingerprint), and a 256-byte RSA-2048 PKCS#1
v1.5 SHA-256 signature over the header and entries. The bundle is capped at
2,048 bytes and 32 entries, and the exact size must be header + entries +
signature. The public revocation key is compiled in from a per-build header
and is separate from the M25 module anchor; a bundle that names the current
revocation key, an unknown key id, a duplicate or conflicting entry, a bad
signature, an unknown magic/version, nonzero flags, truncation, or an
equal/lower serial is denied before any state changes. Apply revokes the named
keyring slots and records their fingerprints as tombstones atomically; a
failed apply leaves the keyring and stored serial unchanged, and denials are
audited as type 53.

The key store keeps its legacy 56-byte header, 352-byte records, version 1,
and zero reserved field when the serial is 0. After an apply, export appends a
56-byte `MKREV001` trailer with version 1, reserved zero, the serial, the
revoked ids/fingerprints, and a SHA-256 checksum over the header, records, and
trailer; load rejects rollback, a missing trailer when a nonzero serial is
live, a bad checksum, and malformed tombstones. `keyseal_persist_store()`
re-seals the store into the active TPM envelope with generation + 1, or saves
the plaintext store when keyseal is off or unsealed. Apply rolls back the
in-memory serial and every slot if persistence fails.

`revocation_boot()` runs before module loading and applies
`/mnt/revocations.bundle` when present; a missing bundle is not an error, and
a stale or malformed boot bundle is logged without stopping the boot. The
`revocation=seed` variant ISO copies `/etc/revocations.bundle` to
`/mnt/revocations.bundle` only when the destination is absent, so both boots
of a two-boot cell use the same measured ISO. `UAPI_SYS_REVOCATION_APPLY` (76)
takes a user path, an optional status output pointer and size, and three
zero-required slots; path 0 queries the 72-byte status without applying. It
requires root in the initial user namespace even for a query, emits type 53
with `-UAPI_EPERM` when denied, and returns `-UAPI_EINVAL` for nonzero
flags/reserved values or a short status buffer and `-UAPI_EFAULT` for a bad
path. Success emits type 52. The ABI rises from 75 to 76:
`UAPI_SYSCALL_M45_MAX` equals `UAPI_SYSCALL_MAX` (76), the M44 bound stays at
75, M42/M43 at 73, and M24–M41 at 71. M45 adds no Limine module and keeps the
module count at 16 and `VFS_MAX_MOUNTS` at 32; the initramfs gains
`/bin/revocationctl`, `/bin/m45module`, and `/etc/revocations.bundle`. Five
tests (341–345) cover import, replay, signature, persistence, and the ABI.

M46 adds production Secure Boot key handling to the M34 probe without changing
the syscall ABI or module count. `tools/make-secureboot-anchor.py` generates
`secureboot_anchor.h` from exactly one release certificate: the compiled public
subject, the anchor kind (`production` or `test`), and the DER SHA-256
fingerprint as a 32-byte array and a 64-hex string. `PROD_SB=1` requires
`SECUREBOOT_KEY_DIR/{root,intermediate,release}.crt` and matching private keys,
verifies the release certificate against the intermediate and the intermediate
against the offline root, rejects production subjects containing `test`, and
fails the build before an ISO is emitted when material is missing or
mislabeled. Test builds generate a per-build self-signed anchor and compile
`SECUREBOOT_ANCHOR_IS_PRODUCTION=0`.

At boot, after the M34 state probe, `secureboot_read_db()` reads the UEFI
`db` variable under the image security database GUID into a 32-KiB buffer. The
parser walks concatenated `EFI_SIGNATURE_LIST` records, validates list and
header sizes, and for each `EFI_CERT_X509_GUID` entry hashes the DER payload
after skipping the 16-byte `EFI_SIGNATURE_DATA` owner. A malformed, truncated,
or over-capacity variable stops the scan without matching. The observed anchor
is `production` or `test` only when the variable is accessible, an X.509 entry
matches the compiled fingerprint, and the compiled kind agrees; otherwise it
is `unknown`. The M34 report gains `anchor=`, `kind=`, `fingerprint=`, `db=1`,
and `entries=N`, and the audit state carries the observed anchor and compiled
kind in bits 32 and 36.

`secureboot_apply_boot()` adds `secureboot=production` to
`off|detect|require`. Production policy requires active Secure Boot, a
production build, and an observed production anchor; `off`, `detect`, and
`require` retain their M34 behavior, and `require` still accepts a test anchor.
A denial emits the M34 audit record and panics through
`secureboot_denial_reason()` before self-tests or module loading. UEFI
enrollment is an operator step: `tools/make-prod-key-hierarchy.sh` creates a
throwaway offline root, intermediate, release signer, and old release signer
under an ignored directory; `tools/sign-boot-chain.sh` verifies the hierarchy
and key matches, PE-signs Limine and the enrollment bootstrap with the release
key, signs independent KMODSIG1 module copies, records the image and signer
fingerprints in a signed chain manifest, and emits authenticated PK/KEK/db
payloads. The rotation image enrolls both old and new release certificates in
`db` while signing with the new key; the old-key image is rejected by firmware
once `db` contains only the new certificate. `make-secureboot-image.sh`
pre-signs the FAT module payloads with the same KMODSIG1 key the kernel
enforces and compares the chain copies byte-for-byte before building the ISO.

Five tests (346–350) cover the compiled production anchor and `db`
observation, the production-policy matrix and test-anchor denial, rotation
classification and fingerprint stability, the public-key policy and absence of
a private-key path, and the unchanged 76-call ABI with unchanged module and
revocation counts. M46 adds no syscall, Limine module, user program, or
initramfs entry.

M47 raises the ABI to 77 with `execve` and keeps the ISO at 16 Limine modules.
`tools/make-exec-fixtures.py` generates the initramfs-only `/bin/exectest`,
`/bin/exectarget`, `/bin/execmutable`, `/bin/execnoexec`, `/bin/execbad`,
`/bin/execwx`, and `/mnt/exectarget`; one image receives a W|X `PT_LOAD` patch
for the rejection case and `execnoexec` is installed with mode 0644. Six tests
(351–356) cover pid-preserving replacement, the 16/16/128-byte vector bounds,
`O_CLOEXEC` keep/close behavior, atomic failure on missing/malformed/W^X/bad
pointers, execute-bit/directory/chroot/immutable-image rules, and the ABI plus
leak accounting. The section requires mapped/unmapped, page-allocation/free,
and VFS open/close deltas to balance. M47 adds no Limine module and does not
claim shebang, dynamic linking, `execveat`, `fexecve`, setuid transition, POSIX
`ARG_MAX`, or exec from a multi-threaded process.

M48 raises the ABI to 82 with `sigaction`, `sigprocmask`, `sigpending`, `kill`,
and `sigreturn`, and adds the initramfs-only `/bin/sigtest`. The kernel keeps
per-process dispositions, blocked masks, pending bits, a per-process frame
cookie, and one active-frame pointer. The supported set is the 18 signals
named in `uapi/syscall.h`; `SIGKILL` and `SIGSTOP` are removed from every
caught/blocked representation and cannot be caught or blocked. Async delivery
runs after a syscall handler and after interrupt return to CPL3, while
`SIGSEGV`, `SIGILL`, `SIGFPE`, `SIGBUS`, and `SIGTRAP` are delivered from the
CPL3 exception path. Delivery writes a 240-byte `uapi_signal_frame` below the
interrupted stack with the saved GPR/segment/RFLAGS context, mask, previous
frame, saved shadow-stack pointer, magic, and cookie, plus the fixed restorer
return address. The per-process restorer page at `0x610000` contains the
trampoline that calls `sigreturn` with the frame pointer in `rdi`; the frame is
validated against the active-frame pointer, magic, cookie, user selectors,
canonical RIP/RSP, and RFLAGS before it is restored. `SIGKILL`/`SIGSTOP`
defaults are uncatchable termination/stop; other defaults terminate or ignore,
and zero core dumps are produced. `waitpid` encodes a signalled child as
`0x80000000 | signum`, distinct from `exit(128 + signum)`. `exec` resets caught
dispositions to `SIG_DFL`, preserves `SIG_IGN`, keeps the blocked mask, clears
pending deliveries and the active frame, and rotates the cookie. Fork copies
dispositions and the mask but clears pending/active state. Seven tests
(357–363) cover syscall/interrupt delivery and register restore, blocked and
nested masks with a 200-iteration storm, terminate/ignore/stop/continue plus
wait status, permission/invalid-pid/self/`SIGKILL` cases, five synchronous
faults, exec reset and forged-frame rejection, and the ABI plus section-wide
leak deltas. M48 adds no Limine module and does not claim real-time signals,
`siginfo`/`SA_SIGINFO`, alternate stacks, `ptrace`, core dumps, process groups,
terminal job control, or full Linux semantics.

M49 raises the ABI to 85 with `clone`, `futex`, and `set_tid_address`, and adds
the initramfs-only `/bin/threadtest`. One `user_process` becomes a thread group
with eight per-thread records; address space, descriptors, VFS root,
namespaces, credentials, and signal dispositions stay shared, while tid,
scheduler slot, stack, registers, FS base, signal mask/pending set, active
signal frame, and CET shadow-stack window are per thread. `clone` accepts only
the `CLONE_VM | CLONE_FS | CLONE_FILES | CLONE_SIGHAND | CLONE_THREAD` subset
plus optional `CLONE_SETTLS` and `CLONE_CHILD_CLEARTID`, returns the child tid
to the parent, and starts the child at `rax = 0` on its supplied stack. A
64-entry futex table implements aligned 32-bit wait/wake with
publish-then-recheck ordering, nanosecond timeouts, `-EAGAIN` value
mismatches, `-EINTR`, and exit/group teardown cleanup. Non-leader exits leave
the group alive; the last exit completes it and `waitpid` reports the leader's
status. `fork` and `execve` return `-EAGAIN` from a multi-threaded group
without changing the image. User threads are assigned to online CPUs at
creation and scheduled by the existing EEVDF policy; switches restore the
per-thread FS base and PL3 SSP, and shared mapping changes use the TLB
shootdown path. The shootdown wait unmasks interrupts when it entered from a
user fault, so two CPUs that fault at the same time acknowledge each other
instead of both blocking on the incoming IPI. Seven tests (364–370) cover
clone identity and TLS, shared/private VM behavior, futex progress, timeout,
spurious wakeup and cleanup, leader and non-leader exit with the `EAGAIN`
rejection, multi-CPU user execution with per-CPU counters, a 64-phase TLB
stress, and the ABI plus section-wide leak deltas. M49 adds no Limine module
and does not claim a pthreads library, a full TLS ABI, thread-directed
signals, robust futexes, priority inheritance, affinity masks, or a new
scheduler.

M50 adds reference bind mounts and a bounded overlay. `struct vfs_mount` gains
a kind, a read-only view, and a serial, so `MS_BIND`, `MS_REC`, and
`MS_RDONLY` share the existing mount and umount calls. A bind resolves its
source through the caller's namespace and root, references the source
superblock and dentry tree without copying, supports file and directory
targets, and unmounts only the bind while open files keep their references.
A recursive bind exposes nested source mounts through one shared-tree view;
bind cycles and unbounded recursion return `-EINVAL`. Read-only binds reject
writable opens and every mutating VFS operation with `-EROFS`. The `overlay`
type takes one to four lowers plus an upper and a work directory on one
tmpfs/KFS superblock. Lookups and readdir search the upper first and then the
lowers in order; a writable open or truncate copies the file and missing
parents into the upper layer before the operation. Unlink and rmdir create
`.wh.` whiteouts and `.wh..wh..opq` marks an opaque directory. Mount
validation rejects more than four lowers, overlay lowers, an upper/work pair
that is the same directory or spans superblocks, and bind cycles; the mount
pool stays at 32 and the ABI stays at 85, with `mount` and `umount` still
numbers 27 and 28. Seven tests (371–377) cover bind directory/file/namespace
views, overlay read/copy-up/whiteout, mount-table exhaustion, rejection paths,
and the ABI plus exact-zero reference and leak deltas.

M51 adds per-bridge PCI routing and bounded interrupt affinity. `_PRT` routes
are stored by bus, slot, function, and pin in a 256-entry table; each bridge
package is associated with its bus through `_BBN`, the root PCI HID
(`PNP0A03`/`PNP0A08`), or bus 0, and link names resolve through the link
device's `_CRS` interrupt descriptor or `_UID`. `pci_legacy_route_info()` walks
the device's parent bridges, tries the bridge table first, then the root
`_PRT`, then the standard swizzle, and records the selected source. The live
q35 platform exposes 128 root routes and no bridge routes; a self-test AML
fixture supplies `PBRG`/`_BBN=1` and `LNK1`/GSI 33 to exercise the bridge path,
and the fixture hooks restore the live table afterward.

`irq_set_affinity()` and `irq_get_affinity()` cover routed legacy GSIs.
`irq_set_msi_affinity()` and `irq_get_msi_affinity()` cover vectors bound by
`pci_msi_enable()`/`pci_msix_enable()`. A mask must be nonempty, contain only
online CPUs, and fit `KERNEL_MAX_CPUS`; the selected set is stored and the
lowest CPU's APIC ID is programmed into the I/O APIC entry or MSI destination.
MSI-X updates every table entry at the device level (or the IRTE when
remapping is active), and disable unbinds the vector. Per-vector total and
per-CPU counters feed `irq_report_routes()`, which prints the source, GSI,
vector, selected CPU, destination APIC ID, and delivery count. No automatic
balancing is added; tests 378–383 cover mask rejection, real e1000 INTx
delivery before/after a move, e1000e MSI/MSI-X destination changes, bridge and
fallback route selection, and the unchanged ABI.

M19–M54 cover Stage 11, Stage 12, and M43–M54 of Stage 13 for the recorded
scope; they do not claim the following. Hardware-verified CET execution is
absent on the recording host.
Speculation coverage beyond retpoline, the enumerated MSR policy, RSB filling,
the gated BHI policy, and the per-process SSBD policy is not claimed: there is
no live enhanced-IBRS/no-RSBA skip path, no successful live `BHI_DIS_S` write,
no hardware RSB-depth or predictor-state measurement, microcode loading or
blob verification, an AMD-specific alternative, SMT topology validation,
per-thread STIBP, heterogeneous per-CPU detection, performance measurement, an
attack-resistance proof, a general mitigation switch, or persistent policy.
QEMU TCG exposes none of the optional speculation MSRs on the recording host,
so the TCG cells exercise retpoline plus the fallback and accounting paths;
KVM executes the control writes, IBPB, VERW, L1D flush, and RSB fills. Neither
cell proves
that a specific transient-execution attack is blocked. M38's side-channel
suite is regression coverage and calibration, not an exploit: it does not
prove that a specific transient-execution attack is blocked, and the
cache-timing medians alone neither establish nor refute a usable
user-visible covert channel. Module signatures cover
only ET_REL modules at load time; M36 adds certificate chains, half-open
expiry, and a checksummed KFS key store whose revocation/expiry tombstones
survive reload, and M43 seals the store at rest to a TPM PCR policy, but there
is no threshold signature, key-usage constraint, hardware trust root, online
revocation distribution service, TPM ownership/provisioning workflow,
anti-rollback sealed-store counter, user-visible
provisioning/rotation ABI, or signed
kernel/initramfs/userland, and wall-clock freshness across boots is not
established. M45 adds file-based signed revocation bundles with a monotonic
serial and persistent tombstones, but it is not an online CRL/OCSP service, a
transparency log, wall-clock expiry, or recovery from a compromised revocation
key, and it does not revoke UEFI firmware keys. M44 quotes the selected PCRs
to a caller nonce with an AK that has
no vendor certificate chain; there is no attestation service, DAA/ECDAA,
privacy-preserving quoting, appraisal policy engine, userspace attestation, or
resistance to a compromised kernel, and the recorded cells use swtpm rather
than a physical TPM. M46 matches one compiled release-certificate fingerprint
against the firmware `db`; it does not appraise the full chain, the signed
chain manifest, or module signatures, and it provides no HSM integration,
automated key ceremony, kernel firmware-key write path, UEFI revocation, or
protection from a compromised build host or release signer. The production
cells use a throwaway hierarchy under `build/` with OVMF and QEMU, not a
physical HSM or vendor firmware.
KPTI uses one global kernel root. M28 tags user roots when PCID and INVPCID
are both present, but there is no targeted remote PCID shootdown, no ASID
support beyond x86 PCID, no per-process kernel-half randomization or
trampoline alias, and no measured TLB-flush-cost or microarchitectural
side-channel claim. Live patching is not an
ftrace-style general patch framework: it has no patch module, instruction
relocation, per-task/thread consistency protocol, `stop_machine` semantics,
unwinder/ORC metadata update, patch dependency/versioning, or automatic
rollback on a later fault, and only online CPUs are quiesced. The audit ring
has user-visible snapshot/read/stream syscalls and a persistent file that
rotates at a fixed 16 KiB threshold with three retained generations, but
rotation size/count are compile-time constants, and there is no time-based
rotation, compression, archival sink, external log shipping, integrity chaining
or signatures, secure deletion, repair pass for a partially rotated chain,
filtering, rate limiting, sequence subscription, separate audit capability, or
syscall-wide coverage. The stream reader is a synchronous index walk, not a
pollable file descriptor: it has no seek cursor, poll/wakeup, subscription,
filter, rate limit, per-container view, or cancellation, and a concurrent sync
returns `-EBUSY`. The effective per-file capacity remains the VFS per-file
limit. Lockdown has a public
getter, a privileged setter, and a boot command-line parameter applied once,
but no sysctl/file interface, runtime re-parse, signed policy, or per-container
policy, and is enforced only at module load and live-patch apply. The seccomp
filter remains two 32-bit words; M20–M32 fail closed above 63 but add no
argument filtering or wider mask. The stack canary is now per-CPU and
per-thread for the kernel with M30 ring-3 rotation, but userland has one
per-process guard inherited by fork and no rotation, and there is no user TLS
ABI or per-thread userland canary. Rotation covers only the recorded ring-3
boundary points, initial entry, fork resume, and thread release; interrupted
kernel frames, periodic timer-driven rotation, and the fixed legacy global
guard are outside that scope. M37 upgrades kernel and module C code to
`-fstack-protector-all` and audits every function label, but the audit is a
static host check of the compiled objects, and assembly entry and exit paths
remain outside both the canary and coverage instrumentation. There is
no stack-clash protection, SafeStack split, return-address authentication,
RDRAND-failure fault injection, or module call-site
symbolization (the detail names the module, but module symbols are not in the
kernel table). A canary failure is always fatal. Hardware-verified CET
execution is not available on the recording host, so the M29 shadow-stack and
IBT paths beyond the software vector-21 probe remain unexercised. Hardening is
a self-test over mechanisms that predate M19 plus the recorded M23/M24 canary
scope, the M25 signature scope, the M26 KASLR scope, the M27 KPTI scope, the
M28 PCID scope, the M29 CET scope, the M30 rotation scope, the M31
key-lifecycle scope, the M32 retpoline/MSR speculation scope, the M33 CFI
scope, the M34 Secure Boot scope, the M35 measured-boot scope, the M36
certificate/key-store scope, the M37 instrumentation scope, the M38
side-channel regression scope, the M39 microcode revision-policy scope, the
M40 RSB/BHI scope, the M41 userspace probe scope, and the M42
status/control/policy scope, not a claim that the full attack surface is
covered. M41 adds a reproducible userspace exploit-regression harness, but a
negative or inconclusive probe is not proof that no attack exists. M42 exposes
status and a narrow per-process SSBD policy, not an attestation or a general
mitigation switch.

M15 still **does not** implement a general-purpose tracing framework. Rings are
fixed 64-record per-CPU arrays; sequence numbers are global but a snapshot is
not an atomic cut across CPUs. There is no persistence across reboot, dynamic
event filtering, per-event enable mask, task/cgroup scoping, per-CPU selection,
nanosecond timestamp conversion, or trace file descriptor. One global spinlock
serializes all operations, and timer IRQs are sampled every 16th interrupt
rather than recorded individually, so timer counts are approximate. `tracectl`
and `traceread` are self-service and do not restrict access by privilege.
M16 containers use a fixed eight-object pool and cap each at 16 attached PIDs.
Creation always composes all six fresh namespaces; the API cannot request a
subset or clone a specific host namespace. The private root is tmpfs, and M17
adds a per-process chroot root over it, but there is no overlay, bind mounting,
image layering, or `pivot_root`. CPU time is charged only on the 100 Hz tick to
the task running
when it fires, and a breach terminates rather than throttles. Memory accounting
covers resident 4 KiB user pages installed by faults and COW clones, not kernel
allocations, page tables, unmapped file-cache pages, or DMA. I/O accounting
covers regular-file read/write syscall bytes only. The capability bitmap has no
bounding, inheritable, ambient, or effective/permitted sets, no file
capabilities, and no user-namespace capability translation. Seccomp is a
two-word allow mask with no argument filtering, instruction interpreter,
per-thread divergence, or return-value rewriting; numbers at or above 64 are
outside the two-word mask and fail closed when a filter is active, while
numbers above `UAPI_SYSCALL_MAX` (71) return `-ENOSYS`.
Container objects, limits, and masks are not persisted
across reboot. Namespace objects
come from static pools (64 registry entries, 16 proxies, 12 non-initial objects
per type) and there is no `setns`, namespace file descriptor, process list per
namespace, or init/reaper behavior. User namespaces map one inside ID to one
parent ID rather than arbitrary ranges and have no map-write interface or
capability model. Mount namespaces have no propagation groups, mount events, or
per-namespace root, and the global mount pool stays at 32 records. Network
namespaces tag global pools rather than allocate independent stacks; only a
loopback exists per non-initial namespace, physical NICs stay in the initial
namespace, and global counters plus DHCP/DNS pending state are shared. IPC
namespaces implement only a SysV message-queue subset: 16 queues, 8 messages
each, 256-byte messages, a 1,024-byte queue limit, no blocking operations, no
`MSG_COPY`/`IPC_SET`, no permission enforcement beyond the mode, and no
semaphores or shared memory. Loadable modules are fully linked ET_REL objects
only: there is no in-kernel compiler/linker, debug-information consumption,
dependency graph, symbol namespace, automatic dependency loading, module
signing, or load-address randomization. The relocation set is fixed at the ten
types below, the kernel export table is fixed at five version-1 functions, and
module exports are capped at 16. The module region is eight 4 MiB slots with one
guard page per slot and at most 1,022 mapped pages; loaded modules cannot be
resized or relocated, and permissions are page-granular. Fault recovery catches
only non-fatal ring-0 exceptions on the CPU that armed the guarded call; modules
still run with full kernel privileges and can corrupt kernel state, disable
interrupts, or hang a CPU. EEVDF is per-thread and pinned to the creation CPU:
there is no load balancing, migration, CPU affinity mask, real-time/deadline
class, bandwidth control, or cgroup accounting. Slices are weighted virtual-time
requests rather than hard timers, the 100 Hz tick bounds resolution to 10 ms,
`min_vruntime` is monotonic with a wrap guard rather than periodically rebased,
and there is no sleep/wakeup queue or blocking wait with timeout. Scheduler
statistics are counters and per-thread snapshots, not a trace-derived
accounting source. It also
still **does not** implement ACPI PCI hotplug `_PRT` reparse, dynamic resource
rebalancing, GSI sharing/refcounting, automatic IRQ balancing or isolation,
per-vector MSI-X affinity,
streaming DMA/scatter-gather, a general `ioremap`/`vmalloc`, a block request
queue, virtio-gpu, IPv4/IPv6 fragmentation or reassembly, IPv6 neighbor
discovery, TCP retransmission/out-of-order/SACK/congestion control, socket
options or `select`/`poll`/`epoll`, raw sockets, DHCP renew/release/server,
DNS caching/TCP fallback, dynamic routing, firewall/NAT/bridging, or NIC
drivers other than virtio-net and the Intel 82540EM e1000. The IOMMU uses the
first segment-0 DRHD only, a `0–4 GiB` identity map, eight restricted domains,
and 256-entry QI/IRT rings; faults are polled, IRTEs use xAPIC destinations,
and source IDs are not validated. INTx is exercised on one device behind one
bridge. There are no process groups or sessions, a pthreads library, a full
TLS ABI, thread-directed signals, robust futexes, affinity masks, thread
migration, user huge pages, or page migration. M49 runs user threads on any
online CPU; M27/M28 confine CR3 writes to the ring-3 entry/return assembly. The VFS accepts absolute paths only and has no symlinks,
hard links, device nodes, FIFOs, sockets, cwd, or cross-superblock rename.
File caches are capped at 128 pages (512 KiB) and 16 concurrent `vm_file`
objects, tmpfs to an eight-instance pool (the root plus additional mounts) with
256 nodes each, KFS to 4,096 blocks and 256 inodes, and the ATA path remains
polling PIO. Swap is polling PIO on the ATA primary master. The allocator
covers only physical memory below 4 GiB, the PCI MMIO window is fixed at
128 MiB, the DMA allocator has 32 static regions and a 1 MiB per-allocation
limit, and the heap does not grow. M18 virtualization is Intel VMX only: there
is no AMD-V/NPT backend, one vCPU and one VMCS at a time, no vCPU scheduling or
migration, no nested VMX or VMCS shadowing, no posted interrupts or APIC
virtualization, no VMX-preemption timer, no MSR or I/O bitmaps, no EPT
accessed/dirty tracking, and no EPT large pages. The EPT maps exactly eight
4 KiB guest pages and guest paging is identity-mapped. There is no device
model, guest firmware/OS boot, passthrough, or general guest-image loader; the
three fixed guests are copied into guest physical page 0. VMX execution is
claimed only under QEMU KVM with `-cpu host`; QEMU TCG hides VMX, so the TCG
matrix records the clean unsupported path. Those boundaries are part of the
M18 result:
passing the M18 gate delivers Intel VT-x/EPT detection, lifecycle, three guest
exits, host reclamation, and the recorded matrix; Stage 9 remains complete for
its recorded scope, and Stage 10 is complete for the recorded Intel VT-x/EPT
scope. M19 begins Stage 11 with the recorded live-patch/audit/lockdown/
hardening-self-test scope, M20 adds the user-visible audit/lockdown ABI and
fail-closed seccomp boundary, M21 adds the boot-time lockdown parameter and
persistent audit storage, M22 adds bounded rotation/retention and streaming
retrieval, M23 adds global compiler stack canaries for kernel and module
objects, M24 extends them to TLS `%fs:0x28` per-CPU/per-task guards,
userland instrumentation, and an exercised module canary, M25 makes
RSA-2048 PKCS#1 v1.5 + SHA-256 module signatures mandatory at the loader, M26
makes the kernel a relocated PIE whose runtime base is chosen by Limine,
M27 adds KPTI with a full kernel root and minimal per-process user roots,
M28 adds dual-feature-gated PCID tagging with per-process identifiers and
INVPCID invalidation, M29 adds supervisor CET-IBT and per-process user
CET shadow stacks with a tested no-CET fallback, M30 rotates the TLS
kernel stack guard at ring-3 boundaries with thread seed/retire lifecycle,
M31 adds the eight-slot module-signing keyring with fingerprint-validated
provisioning, atomic rotation, and permanent per-boot revocation, and M32 adds
retpoline indirect branches plus CPUID/MSR-gated IBRS/IBPB/STIBP/SSBD, TSX
disable, VERW buffer clearing, and L1TF VM-entry flushes, M33 adds typed
forward-edge CFI for syscall, module, and live-patch indirect targets, M34
adds UEFI Secure Boot discovery with a fail-closed require policy and a
test-signed firmware chain, M35 adds TPM 2.0 CRB measured boot with TCG2
event-log replay and a software fallback, and M36 adds certificate-chain
verification, terminal validity windows, and a persistent key store with
tombstones. Hardware-verified CET
execution, backward-edge CFI, coverage of every indirect branch, targeted
remote PCID shootdowns, a live enhanced-IBRS/no-RSBA RSB-skip path, a
successful live `BHI_DIS_S` write, hardware RSB-depth or predictor
measurement, microcode loading, AMD-specific alternatives, per-thread STIBP,
heterogeneous per-CPU speculation detection, a remote attestation service,
vendor AK certificate chain, or TPM
ownership, a hardware key root or online revocation distribution, time-based or
configurable rotation, per-thread userland canaries, compressed/remote audit
sinks, patch modules, an attack-resistance proof, a general
exploit-regression suite beyond the bounded M41 probes, anti-rollback
protected storage, and kernel-target scanning remain outside the recorded
scope. M37 makes instrumentation exhaustive, M38 provides the consolidated
side-channel regression suite, M39 adds microcode policy, M40 adds RSB filling
and a gated BHI policy, M41 adds the userspace Spectre-v1/v2 probe harness,
M42 adds the status/control ABI with a per-process SSBD policy, M43 adds
the TPM-sealed key store, M44 adds nonce-bound remote attestation, M45
adds signed revocation bundles with persistent tombstones, M46 adds
production Secure Boot key handling, M47 adds atomic ELF64 `execve`, and
M48 adds bounded process signals, so
Stage 11 is **COMPLETE**
for its recorded scope and Stage 12 is **COMPLETE** for its recorded scope,
and Stage 13 is **COMPLETE** for the recorded scope with M43, M44, M45, M46, M47, M48, M49, M50, M51, M52, M53, and M54 complete.
The kernel and system are still not general-purpose or Linux-compatible.

## Boot path

```text
BIOS or UEFI firmware
        |
        +-- El Torito boot image
              |
              +-- Limine 12.12.0 (BIOS stage or BOOTX64.EFI)
                    |
                    +-- reads /boot/limine/limine.conf
                    +-- loads /boot/kernel.elf at a randomized base in the
                    |   topmost 2 GiB and applies .rela.dyn relocations
                    +-- builds initial page tables, HHDM, and a boot stack
                    +-- jumps to _start
                          |
                          +-- entry.asm: cli, cld, lea rsp, [rel kernel_stack_top]
                          +-- kmain:
                                serial_init
                                print the M44 build banner, instrumentation/measured-boot/Secure Boot/CFI/KPTI/PCID/CET/keyring/keyseal/attestation/speculation/microcode lines, M38 side-channel, M39 microcode, M40 RSB/BHI, M41 probe, M42 status/control, M43 keyseal, and M44 attestation markers, rotation report, and runtime base
                                validate Limine base revision 6
                                boot_snapshot (copy and detach Limine data, including the TCG2 event log)
                                symbols_init (generated .ksymtab)
                                cpu_detect + cpu_apply_controls + cpu_report
                                percpu_init (GS base, per-CPU stacks)
                                gdt_init (per-CPU GDT, TSS, IST stacks)
                                idt_init (256 gates and stubs)
                                pic_init (remap and mask)
                                secureboot_probe (before paging_init)
                                pmm_init + pmm_report
                                paging_init (kernel PML4, CR3 switch)
                                heap_init
                                vm_init + vm_report
                                swap_init + swap_report
                                module_init + module_report (sixteen modules)
                                kmod_loader_init + module_keyring_init
                                ns_init + ns_report
                                ipc_report
                                container_init + container_report
                                fb_console_init
                                boot_report
                                user_init (syscall MSRs)
                                irq_init
                                acpi_init + acpi_report
                                apic_init + apic_report
                                timer_init + timer_report
                                tpm_probe (ACPI TPM2/CRB + event-log snapshot)
                                audit_init/lockdown_init
                                secureboot_apply_boot + tpm_apply_boot
                                lockdown_apply_boot(boot command line)
                                livepatch_init + reports
                                secureboot_report + tpm_report
                                iommu_init + iommu_report (DMAR/VT-d, optional)
                                smp_init (MP validation, AP startup)
                                pmm_reclaim_bootloader
                                self-tests -> QEMU exit 33/35
                                  or release_storage_boot:
                                     driver_init (PCI/hotplug/AER, DMA, block, drivers)
                                     net_init + net_report (loopback/virtio/e1000)
                                     kmod_load_boot(/boot/m12sample.elf)
                                     kmod_loader_report
                                     vfs_boot_init (tmpfs root + initramfs)
                                     mkdir /mnt
                                     kfs_is_formatted/format + fsck
                                     mount vda (ata1 fallback) + counter fsync
                                     audit_persist_sync + audit_persist_report
                                     sched_init (EEVDF) + sched_start
                                     + sched_start_all_cpus
                                     + interrupts_enable
                                     + user_start_init + user_wait_init
                                     + idle
```

The order matters: boot data is copied before any allocator can hand out
bootloader-reclaimable memory; the symbol table is validated before any panic
or trace can use it; CPU and per-CPU state are installed before the GDT/TSS
references them; the IDT is installed before the self-tests deliberately fault
or a timer can deliver; and the page tables are active before the heap or MMIO
window is mapped. ACPI/APIC/HPET/timer initialization and AP startup run while
bootloader memory is still reserved because those paths allocate page-table
frames for the fixed MMIO window and the Limine MP records must stay live until
every AP has switched to kernel state. The IOMMU is initialized after the timer
and before AP startup so DMA translation and interrupt remapping are active
before any driver programs MSI/MSI-X; a missing DMAR table leaves physical DMA
and legacy MSI in place. The MP records are detached before the PMM releases
bootloader memory. The VM and swap layers are initialized before
the module snapshot and before any user process can fault; `swap_init()` finds
the harness ATA disk or selects the RAM fallback. The module snapshot also
precedes reclamation: Limine owns the module bytes, so `init.elf`, `m6test.elf`,
`m7test.elf`, `initramfs.cpio`, `m11test.elf`, `m13test.elf`, `m14test.elf`,
`m15test.elf`, `m16test.elf`, `m17test.elf`, and the five M12 module ELFs are
copied into the
kernel arena while that memory is still valid.
`kmod_loader_init()` initializes the loadable-module state immediately after
the snapshot; the ET_REL loader consumes the kernel-owned copies on demand.
`ns_init()` then creates the initial namespaces and proxy before the VFS,
network, or syscall layers can ask for them. `container_init()` runs after the
namespace and IPC report and before ring-3 can create or destroy a process, so
the eight-object pool is ready before any container reference can exist.
`user_init` programs the syscall MSRs
before any ring-3 thread can exist. The self-tests therefore run in the
post-reclamation state, with the APs parked until the scheduler tests start
them. In self-test builds the block layer and VFS boot initialization are
deferred to the M7 tests, PCI/DMA/driver initialization to the M8 tests, and
network initialization to the M11 tests, so the frozen M2 heap tests see the
same heap state; in release builds `release_storage_boot()` runs immediately
after reclamation, calls `net_init()` after `driver_init()`, and then loads
`/boot/m12sample.elf` through the module loader.

The Limine configuration uses `timeout: 0`, so the sole entry is selected
immediately. The menu is still available by holding a key during boot.

## Linker and runtime layout

The kernel is a static ET_DYN/PIE ELF64 executable linked at link-time virtual
address 0. Limine loads it at a randomized page-aligned base in the topmost
2 GiB and applies the `.rela.dyn` relative relocations. The recorded M32
self-test build has this link-time layout; runtime addresses add that boot's
randomized base:

| Link-time offset | Section | Size | Permissions | Purpose |
| --- | --- | ---: | --- | --- |
| `0x0` | `.limine_requests` | `0x370` | RW | Base revision, markers, twelve requests |
| `0x1000` | `.text` (entry page) | `0x1000` | RX | Page-aligned first `.text` page holding the `.entry.text` input section: all 256 ISR stubs, `isr_common`, `syscall_entry`, `usermode_enter`, `usermode_resume`; `__entry_text_start`/`__entry_text_end` bound it |
| `0x2000` | `.text` (remainder) | `0x9cb6c` | RX | CPU/CET/speculation control, memory, interrupt, SMP, EEVDF and scheduler, tracing, audit/lockdown/livepatch, boot lockdown parser, persistent audit sync/rotation/streaming, TLS stack-guard binding, rotation, and failure path, PCID allocator/invalidation/report, shadow-stack VMA and SSP handling, retpoline thunks, containers, VM, VFS/filesystem, namespaces/IPC, PCI bridge/resource/ACPI routing, PCIe hotplug/AER, VT-d, driver/virtio, networking, module loader and keyring, user/syscall code, VMX/EPT, KASLR/KPTI/PCID/CET/rotation/key-lifecycle/speculation tests, tests |
| `0x9f000` | `.rodata` | `0x306ec` | R | Strings, tables, constant data |
| `0xe2000` | `.dynamic` | `0x130` | RW | `PT_DYNAMIC` metadata: `.rela.dyn`, hash/string/symbol tables, `DF_1_PIE` |
| `0xe2140` | `.data` | `0xf78` | RW | Initialized writable state, RIP-relative pointers, per-CPU stack guards, rotation counters, the speculation thunk-address table, and the legacy `__stack_chk_guard` |
| `0xe4000` | `.bss` | `0xa1b010` | RW, NOBITS | Zeroed state, PMM bitmaps, heap/slab, VM descriptors/page cache, VFS/tmpfs/KFS pools, chroot anchors, namespace/IPC pools, container objects/namespaces, EEVDF run queues/entities, tracing rings, audit ring and persistent-log state, live-patch registry, lockdown state, PCI bridge/resource/ACPI-route/DMA/driver state, IOMMU tables/domains/IRT/QI, network state, module arena and loader state, keyring slots, VMX state, PCID bitmap/statistics, CET/shadow-stack accounting, rotation statistics, speculation policy/control/counter state, per-CPU state, stacks, GDT/IDT/TSS |
| `0xaff010` | `.ksymtab` | `0x40000` | RW | Fixed-size runtime symbol table with link-time addresses |
| `0xb3f010` | `__kernel_end` | — | — | End of the loaded image |

`__kernel_start` is the runtime load base, and the recorded self-test entry
point is at link-time offset `0x9e870` (`_start`); `__text_end` is
`0x9eb6c`. The physical load address is chosen by Limine at boot. Release
builds omit the test objects, so their section sizes and offsets differ: the
recorded release entry is `0x52a80`, `__text_end` is `0x52d2c`,
`__kernel_end` is `0xa7a010`, and the fixed `.ksymtab` reservation and layout
rules are the same.

The linker script defines `__bss_start` at `__data_end` (`0xe30b8`), while the
`.bss` output section begins at the next 4 KiB boundary, `0xe4000`. The
0x50-byte gap is inside the RW segment and is covered by the zero-filled BSS
mapping. The five program headers separate the request block (writable because
Limine stores response pointers there), executable text, read-only data plus
dynamic-relocation inputs, writable `.dynamic`/data/BSS/`.ksymtab`, and the
`PT_DYNAMIC` metadata itself. `.bss` is NOBITS; however, because the
`.ksymtab` PROGBITS section follows it in the same RW segment, the segment's
file size spans the `.bss` virtual range. The ELF therefore carries zero
padding over that range (a sparse hole on this filesystem) rather than
serializing live stack contents. Limine still maps the range writable and
zero-filled.

### KASLR and relocation

The self-test and release ELFs are `ET_DYN` with `PT_DYNAMIC`, `DF_1_PIE`,
2,887 or 2,456 `R_X86_64_RELATIVE` entries, and no `PT_INTERP`. The linker
script starts the first segment at offset 0, emits the dynamic program header,
places `.dynamic` before `.data`, and keeps `.got` inputs inside `.data`;
there is no separate `.got` output section. `limine.conf` sets `kaslr: yes`,
so Limine selects a page-aligned runtime base at or above
`0xffffffff80000000`, relocates every relative entry, and enters `_start` at
the relocated address. The kernel reports
`boot: relocatable PIE link_base=0x0 runtime_base=0x...` before the self-tests.

The kernel does not run its own relocation engine. Any new static data or
inline assembly must use RIP-relative or relocated references; an absolute
link-time address would point into the wrong place after the slide. The
`kaslr.base` test checks the page-aligned runtime base against
`boot_kernel_virtual_base()`, `_start`, and the physical base;
`kaslr.relocation` checks that all 256 `isr_stub_table` entries hold relocated
text addresses and match the installed IDT handlers.

The generated `.ksymtab` still stores link-time addresses. `symbols_init()`
computes `runtime __kernel_start - link-time __kernel_start` and adds that bias
when resolving a symbol, so panic traces and `kaslr.symbols` see runtime
addresses. Limine randomizes the HHDM offset as well; `boot_hhdm_offset()`
reads the per-boot value from the boot response, and the HHDM test validates
the mirror within that boot rather than assuming a constant offset across
boots.

### Entry stack and kernel stacks

Limine enters the kernel on a bootloader-owned stack in
bootloader-reclaimable memory. `entry.asm` immediately switches `rsp` to
`kernel_stack_top`, the end of a 64 KiB `.bss` array, with the RIP-relative
`lea rsp, [rel kernel_stack_top]` form so the address follows the randomized
image base:

- `cli` and `cld` make no assumptions about inherited interrupt or direction
  flags.
- `rsp` is 16-byte aligned before `call kmain`, so the C function observes the
  SysV ABI-required `rsp % 16 == 8` at entry.
- `xor ebp, ebp` terminates the initial frame-pointer chain.

The BSP keeps that 64 KiB main stack and adopts it as its boot thread in the
scheduler. Each AP starts on its own 32 KiB per-CPU boot stack, and every CPU
has a separate 32 KiB idle stack plus 16 KiB double-fault, NMI, and
machine-check IST stacks. All of these stacks live in `.bss` (inside
`struct percpu` for AP and idle/IST stacks) and have an unmapped 4 KiB guard
page directly below them; the main stack's guard is proven by
`paging.guards`, and the per-CPU and scheduler guards are unmapped during
initialization. The per-CPU TSS `rsp0` points at that CPU's current kernel
stack top. M5–M10 use it for the actual CPL3→CPL0 transition: both syscalls and
hardware interrupts from a user thread land on that thread's kernel stack.

The Limine-provided stack is abandoned before entering C. Its
bootloader-reclaimable pages are returned to the PMM after the snapshot, CR3
switch, and MP detach, so nothing uses that memory as a stack afterward.

## Limine requests

All requests are `volatile` objects in `.limine_requests`, enclosed by the
protocol start/end markers and kept by the linker script. Limine reported
twelve requests:

| Request | Use |
| --- | --- |
| `limine_bootloader_info_request` | Loader name and version |
| `limine_firmware_type_request` | BIOS vs UEFI64 |
| `limine_executable_cmdline_request` | Kernel command line (`m4`) |
| `limine_hhdm_request` | Higher-half direct-map offset |
| `limine_paging_mode_request` | Force and verify 4-level paging |
| `limine_memmap_request` | Physical memory map |
| `limine_executable_address_request` | Kernel physical/virtual base |
| `limine_rsdp_request` | ACPI RSDP address |
| `limine_framebuffer_request` | Framebuffer geometry and pixel format |
| `limine_tsc_frequency_request` | Best-effort TSC frequency |
| `limine_mp_request` | Application-processor list and startup trampoline, x2APIC disabled |
| `limine_module_request` | Boot module list, used for `/boot/init.elf`, `/boot/m6test.elf`, `/boot/m7test.elf`, and `/boot/initramfs.cpio` |

The base revision tag (`LIMINE_BASE_REVISION(6)`) is also present. The kernel
refuses to continue unless Limine writes zero to the tag's third word, meaning
revision 6 was accepted. Both firmware paths report loaded revision 6.

All pointers returned by Limine already include the HHDM offset. `boot_snapshot()`
copies the responses the kernel needs into `.bss` and then clears every live
response pointer. The rest of the kernel must use the `boot_*` accessors, which
return kernel-owned copies. This is what makes bootloader-memory reclamation
safe: no later code path can follow a stale Limine pointer.

## Memory management

### Boot snapshot

The snapshot has fixed capacities: 512 memory-map entries, 256-byte loader and
command-line strings, one framebuffer descriptor, and one RSDP response. The
memory-map entries are copied by value with a kernel-owned pointer array.
EDID and video-mode arrays are dropped. The snapshot is validated by
`boot.snapshot`; after reclamation, `pmm.reclaim` reads the map, framebuffer,
and command line again to prove the copies are still the source of truth.

### Physical frame allocator

`kernel/mm/pmm.c` manages 4 KiB frames below 4 GiB: 1,048,576 frames described
by two static 128 KiB bitmaps in `.bss`. The map starts fully used. Usable
ranges are freed, bootloader-reclaimable ranges are deferred, and every other
Limine type (ACPI, reserved, framebuffer, executable/modules) remains reserved.
Frame 0 is reserved even when firmware reports it usable, because zero is the
allocator's failure value. The kernel image's physical range is reserved
explicitly, and ranges above 4 GiB are ignored with a warning.

Allocation is a first-fit scan for a contiguous run. The PMM marks the frames
used and allocated, zeroes them through the HHDM, and returns the physical base.
Free validates alignment, range, and the allocated bit; double frees and
out-of-range frees panic. `pmm_reclaim_bootloader()` releases the deferred
ranges after the snapshot, CR3 switch, framebuffer/RSDP consumption, and boot
report, skipping any frame that overlaps the kernel image.

### Kernel page tables

`kernel/arch/x86_64/paging.c` allocates a new PML4 and builds 4-level tables.
The HHDM maps physical `0..4 GiB` at `hhdm_offset` with 2 MiB RW/NX non-global
pages. A framebuffer-overlapping chunk gets `PAGE_PCD`; framebuffer chunks above
4 GiB are mapped separately with `PAGE_PCD` as well. No other memory above
4 GiB is direct-mapped, so ACPI tables and the LAPIC/I/O APIC/HPET blocks must
be below 4 GiB.

The kernel image is mapped with 4 KiB pages: RX text, read-only NX rodata, and
RW NX data/BSS, all supervisor-only. The page at `kernel_stack_guard` is
unmapped before the CR3 switch, and `paging_init()` verifies the
`__kernel_start` translation afterward. The kernel HHDM leaves are non-global,
so a CR3 reload flushes their translations; `paging_flush_tlb()` still toggles
CR4.PGE around the CR3 reload so any global inheritance from Limine cannot
survive. CR4.PGE stays enabled because the M1 CPU-control test asserts it.

M3 adds one non-HHDM mapping region: `APIC_MMIO_WINDOW_BASE =
0xffffe00000000000` with three 4 KiB pages for the LAPIC, I/O APIC, and HPET.
Those leaves are writable, supervisor-only, NX, global, and cache-disabled
(`PAGE_PCD | PAGE_PWT`). There is no general `ioremap` or device-mapping
allocator; the window is fixed and mapped once during APIC initialization.

`paging_query` walks 1 GiB/2 MiB/4 KiB entries and reports present, writable,
user, executable, huge, and physical address. `paging_map_page`,
`paging_map_range`, `paging_unmap_page`, and `paging_protect_page` edit leaf
entries, reject unaligned addresses, panic on duplicate mappings, and use
`invlpg` for leaf changes. The root-specific API (`paging_query_root`,
`paging_query_entry_root`, `paging_map_page_root`,
`paging_map_page_root_noflush`, `paging_set_entry_root`, and
`paging_flush_root`) performs the same operations on an arbitrary PML4 so the
kernel can inspect and modify a process address space that is not current.
Unmapping a leaf does not free intermediate kernel-half tables.

### Per-process address spaces

`paging_create_address_space()` allocates a zeroed PML4 and builds a KPTI
minimal user root. The lower 256 entries hold the process user mappings. The
upper half contains only a supervisor-only entry set: the page-aligned
`.entry.text` page, the page-aligned IDT, one metadata page per CPU holding the
GDT, TSS, and transition fields, the three IST stacks per CPU, and all 32
scheduler thread stacks. The upper-level PML4/PDPT/PD tables for that set are
private to each root; ordinary kernel text, rodata, data/BSS, heap, MMIO
windows, and the HHDM are absent. `paging_destroy_address_space()` walks the
private tables and frees them, but it never frees kernel leaf frames.
`paging_activate_address_space()` loads a root into CR3 and
`paging_flush_root()` flushes the local TLB when the root is current, then
calls `smp_tlb_shootdown()`.

The scheduler stores the owning `struct user_process *` and `uint64_t cr3` in
each thread. `sched_schedule()` keeps ring 0 on the complete kernel root,
installs the next thread's TSS RSP0 and syscall stack while interrupts are
disabled, and publishes `cpu->user_cr3 = next->cr3`. It no longer writes CR3
for a thread switch. Kernel threads carry `cr3 = 0`; their returns never
activate a user root. User threads are created with `sched_create_user()` and
released with `sched_release_thread()` after reaping. M49 places user threads
on an online CPU at creation, and the CR3 transition path is exercised by the
M6, M7, M27, M28, M29, M30, M31, M32, and ring-3 workload tests. The scheduler also
saves each thread's `user_ssp` and reloads `IA32_PL3_SSP` on the next resume
when user CET shadow stacks are active.

Every ISR stub and `isr_common` live in `.entry.text`. The assembly pushes the
15 GPRs, saves the interrupted CR3 in a slot directly below the C frame,
switches to the per-CPU `kernel_cr3`, and only then calls
`exception_dispatch()`; the return path restores that saved root immediately
before `iretq` and abandons the slot. `syscall_entry` switches to `kernel_cr3`
before `syscall_dispatch()` and restores `user_cr3` at the end.
`usermode_enter()` and `usermode_resume()` activate the published process root
at the last instruction before `iretq`. Per-CPU locked counters record user
entries and returns, and `paging_report_kpti()` sums them after the tests.

Checked user copies resolve each page through the target process's root rather
than through the current CR3. They translate the resulting physical address
through the HHDM and perform the copy with SMAP `stac`/`clac`. Because syscalls
run on the kernel root, the copy helpers never switch CR3; they walk
`process->root` directly and access the leaf through the HHDM. This lets the
loader, fork, tests, and syscall layer operate on a process that is not the
currently running one, without ever dereferencing a user virtual address
directly.

### Heap

`kernel/mm/heap.c` maps a fixed 8 MiB region at
`HEAP_VIRTUAL_BASE = 0xffffc00000000000`. The base page is an unmapped low
guard, the payload starts at base+0x1000, and the page above the payload is an
unmapped high guard. The 2,048 payload pages come from the PMM and are mapped
RW/NX/supervisor.

The allocator is a first-fit free list with 64-byte block headers and an
80-byte minimum block. Allocation splits free blocks; free coalesces with
physical neighbors. Default alignment is 16 bytes, aligned allocation accepts
powers of two through 4096, and the recorded user offset makes `heap_free`
validate the exact pointer. Size/alignment arithmetic is checked; zero size,
invalid alignment, overflow, and exhaustion return `NULL`, increment a failure
counter, and record `heap_last_error()` rather than panicking. `heap_validate()`
checks magic, bounds, sizes, links, flags, free-list membership, the end
sentinel, and accounting. The heap never grows.

### Slab

`kernel/mm/slab.c` builds page-backed caches on the heap. Objects are 8–2048
bytes, alignments are powers of two from 8 through 4096, and each slab is one
page obtained with page alignment. Slabs carry a header and an embedded object
free list; allocation pops, `zalloc` zeroes, free pushes, destroy returns the
slab pages to the heap. Cache statistics and `kmem_cache_validate()` cover slab
count, capacity, in-use/peak, allocations, frees, object alignment/bounds, and
free-list integrity.

### VMAs, faults, and the page cache

`kernel/mm/vm.c` owns the process-visible memory model. A process has up to
`VM_MAX_AREAS` = 64 `struct vm_area` records. Each records `[start, end)`,
protection, mapping flags, type (`ANON`, `FILE`, `IMAGE`, `STACK`), backing
file and file offset. `vm_map()` accepts a fixed address or allocates the first
free gap in `[VM_MMAP_BASE, VM_MMAP_LIMIT)` (`0x1000000000`–`0x7000000000`),
aligns lengths to pages, rejects overlaps and W+X, and merges compatible
neighbours. `vm_unmap()` removes pages, splits overlapping areas, and merges
what remains. `vm_protect()` updates both the VMA and present PTEs while
preserving `PAGE_COW`.

A page fault inside a VMA is resolved by `vm_handle_fault()`:

- anonymous memory allocates a zeroed managed page and installs a user PTE
  with the VMA's write/NX/COW flags;
- a COW fault allocates a private copy, copies the old page, restores write
  permission, and drops the old mapping;
- a swapped-out PTE allocates a frame, reads the slot, and frees the slot;
- a file VMA resolves the page through the page cache, allocating and reading
  a cache page on a miss;
- an ELF image VMA is already populated by the loader, so a fault there is a
  real invalid access rather than a demand miss.

`vm_ensure_page()` is the internal "fault now" helper used by checked copies.
`vm_process_range_valid()` walks a range through the target root and enforces
user, present, and write checks before a copy.

The file cache is a static pool of `VM_MAX_FILES` = 16 `struct vm_file`
objects. Each file has a byte buffer, size/capacity, a reference count, and up
to `VM_FILE_MAX_PAGES` = 128 cached pages. `memfd_create` allocates one; VFS
regular files also allocate one and grow it from their inode. `read`/`write`/
`lseek` operate on the descriptor offset; `close` drops the reference. Shared
mappings use the cache page directly and write back on unmap or reclaim.
Private mappings install the cache page read-only with `PAGE_COW`, and a write
allocates a private frame, so the file is never modified by a private mapping.
`vm_file_writeback()` copies dirty cache pages back to the file buffer; for a
VFS file, `vfs_fsync` additionally invokes the inode's filesystem `sync`
operation.

### COW fork and process lifecycle

`user_fork_current()` allocates a child `struct user_process` and a new root,
copies the descriptor table with `vm_file_ref()`, then calls `vm_clone()`.
`vm_clone()` first faults any swapped parent pages back in, because a swap slot
is owned by one PTE and cannot be shared without slot reference counts. It then
copies the VMA array and walks every present private PTE: the child gets the
same physical frame, both PTEs become read-only with `PAGE_COW`, and the
managed page's mapcount is incremented. Shared mappings remain writable and
shared. The child's saved syscall/exception frame is adjusted so it resumes at
the same instruction with a return value of zero; the parent receives the child
PID.

`waitpid` waits for a direct child, returns its status, marks it reaped, and
calls `user_process_destroy()`. Destruction closes descriptors, unmaps every
present user page through the process root, drops managed-page references,
frees the VMA array, destroys the page-table hierarchy, and unregisters the
process. PIDs are assigned at start time, so loading an image without starting
it does not consume pid 1; this preserves the M5 init expectation.

### Managed pages, reclaim, and swap

`kernel/mm/vm.c` also owns up to `VM_MAX_MANAGED_PAGES` = 8,192 page
descriptors. Each records the physical frame, optional backing file/page,
last-use tick, refcount, mapcount, dirty/reference flags, and a free-list link.
A reverse table indexed by physical frame maps a frame back to its descriptor.
`vm_page_alloc()` obtains a zeroed PMM frame and a descriptor;
`vm_page_get()`/`vm_page_put()` adjust references; `vm_page_mark_mapped()`
and `vm_page_mark_unmapped()` maintain mapcounts.

Reclaim is a clock over the descriptor array. A first pass clears the
reference bit and moves on; a later pass evicts an unreferenced page:

- a clean file-cache page is freed;
- a dirty file-cache page is written back, then freed;
- a single-mapped anonymous page is written to swap and its PTE is replaced
  with `PAGE_SWAP | slot`;
- a multi-mapped COW page is skipped because the slot cannot be shared.

`vm_reclaim_pages(target)` takes the VM lock, scans at most twice the
descriptor count, releases the lock, and only then performs TLB flushes. This
ordering avoids a deadlock between the VM lock and the synchronous TLB
shootdown path. `vm_set_low_watermark()` and `vm_low_watermark()` expose the
pressure threshold; `vm_prepare_memory()` calls reclaim before an allocation
when the PMM free count is at or below it.

`kernel/mm/swap.c` implements the backing store. With an ATA disk present it
uses polling PIO on the primary master. The harness image is 16 MiB: LBA 0–7
hold an `M6SWAP01` header (version, page size, slot count), and slots start at
LBA 8, each eight 512-byte sectors. A bitmap tracks 4,095 slots. Swap-out
writes eight sectors and records the slot in the non-present PTE; swap-in
reads the page and frees the slot. Without an ATA disk, `swap_init()` selects a
256-page static RAM array. `vm_swap_roundtrip_test()` exercises the selected
backend directly.

## VFS and filesystems

### VFS objects, mounts, and path resolution

`kernel/vfs.c` implements a small in-kernel VFS over static pools:
`VFS_MAX_INODES` = 256, `VFS_MAX_DENTRIES` = 512, `VFS_MAX_FILES` = 64,
`VFS_MAX_SUPERBLOCKS` = 8, `VFS_MAX_MOUNTS` = 32, and `VFS_MAX_PATH` = 256.
`struct vfs_superblock` names a filesystem type and points at its root inode,
root dentry, operations, private data, optional block device, and mountpoint.
`struct vfs_inode` carries type/mode/uid/gid, size/blocks, timestamps, a
reference count, an `inode_ops` table, and private filesystem data.
`struct vfs_dentry` links a name under a parent, caches the inode, and can point
at a mounted superblock. `struct vfs_file` records the dentry, inode, open
flags, a `vm_file` cache for regular files, and the directory cursor used by
`getdents`.

A single IRQ-safe spinlock protects every VFS pool and dentry operation.
Public entry points take the lock and call `_locked` helpers; filesystem code
that is invoked from the VFS uses the corresponding `_locked` variants to avoid
recursive locking. Reference counts keep inodes and dentries alive while a
file is open or a path walk is in progress.

Paths are absolute. An unrooted resolution starts at the mount-namespace root
or an explicit start dentry and splits on `/`, skipping empty components and
`.`. A rooted resolution is described by

```c
struct vfs_root {
    struct mnt_namespace *ns;      /* NULL: caller's current namespace */
    struct vfs_dentry *dentry;     /* NULL: that namespace's root */
};
```

and starts at the anchor instead. The resolver tracks the number of path
components below that anchor; `..` moves to the parent (or back across a
mountpoint) and decrements the depth, but at depth zero it resolves to the
anchor itself. The clamp also applies when the anchor is a mounted filesystem
root, so the host dentry above the mount is unreachable. Each component checks
execute permission. A non-directory component returns `-ENOTDIR`; a missing
name returns `-ENOENT`; a relative path returns `-EINVAL`. When a dentry has a
mounted superblock, resolution continues at that superblock's root. Mounts are
stored on the mountpoint dentry and in the superblock, and unmount is refused
for the root, a non-mount, or a superblock that still has open files. Nested
mounts must be unmounted before their parent; unmount does not scan for them.

Rooted entry points are `vfs_open_at`, `vfs_mkdir_at`, `vfs_rmdir_at`,
`vfs_unlink_at`, `vfs_rename_at`, `vfs_truncate_at`, `vfs_stat_at`,
`vfs_chmod_at`, `vfs_mount_tmpfs_at`, `vfs_mount_kfs_at`, and `vfs_umount_at`;
each takes a `const struct vfs_root *` and layers on the unrooted
implementation. `vfs_chroot_at()` resolves an absolute directory below the
current anchor and returns a referenced dentry. `vfs_dentry_ref()` and
`vfs_dentry_put()` publish and release that reference. A `NULL` root pointer,
namespace, or dentry means the caller's current namespace and its root; the
anchor structure itself is caller-owned and is not retained by the VFS.

Permissions use the low nine mode bits and owner/group/other classes against a
`struct vfs_cred` of uid/gid. uid 0 bypasses mode checks. `chmod` is restricted
to uid 0. Create, lookup, mkdir, rmdir, unlink, and rename check the parent
directory's write/execute permission and the target as appropriate. Rename
refuses an existing target and cannot cross superblocks.

### Regular files, page cache, and syscalls

`vfs_open` resolves the path, checks flags and permissions, and allocates a
`struct vfs_file`. For a regular file it also allocates a `vm_file` cache.
`read` fills the cache from the inode on a miss and returns bytes from the
requested offset; `write` extends the cache and inode, updates timestamps, and
calls the inode's write operation; `lseek` validates `SEEK_SET`, `SEEK_CUR`,
and `SEEK_END`; `ftruncate`/`truncate` shrink or zero-extend both the inode and
the cache. `fsync` writes dirty cache pages back through the inode's `sync`
operation and then asks the superblock to sync.

`getdents` calls the inode's `readdir` operation with a monotonically
increasing index and emits `struct uapi_dirent` records (inode, type, name).
`stat`/`fstat` fill `struct uapi_stat` with type, mode, uid/gid, size, blocks,
inode number, link count, and timestamps. `mkdir`, `rmdir`, `unlink`, `rename`,
and `chmod` delegate to the filesystem through `inode_ops`.

A shared `mmap` of a VFS descriptor maps the same `vm_file` cache used by
`read`/`write`, so a write through the mapping is visible to `fsync` and to
later reads. A private mapping uses COW and never changes the file. Because the
cache is a `vm_file`, it participates in the existing VM reference counting,
writeback, and reclaim paths. The cache is capped at 128 pages (512 KiB), and
the VM pool has only 16 `vm_file` objects, so at most 16 regular files can have
a live cache at once even though 64 descriptors may be open.

### tmpfs and initramfs

`kernel/fs/tmpfs.c` provides both the root filesystem and mountable tmpfs
instances. It has eight mount slots (the root uses one) and 256 nodes per mount.
A node owns a
`vfs_inode`, an optional data buffer allocated in 4 KiB chunks, mode/uid/gid,
link count, size/blocks, and timestamps. Directories store fixed 64-byte
entries with a 32-bit inode number, type byte, length byte, and 56-byte name.
Create, mkdir, unlink, rmdir, rename, read, write, truncate, readdir, setattr,
and sync are implemented over those nodes.

At boot `vfs_boot_init()` mounts a tmpfs root. If Limine module 3 is present,
`vfs_unpack_initramfs_locked()` parses a newc cpio archive: it reads the ASCII
header, validates the magic, name length, file size, and alignment, creates
directories and regular files, applies the archive mode, and skips the
trailer. Leading `/` and `./` are stripped, `.` and `..` entries are skipped,
duplicate directories are tolerated, duplicate regular files are rejected,
unsupported entry types are ignored, and malformed or truncated archives are
rejected. `..` components inside entry names are not rejected, and CRC
archives are accepted without checking the CRC. The build stages `/etc/motd`,
`/bin/hello`, and `/mnt` and `tools/make-initramfs.sh` produces a reproducible
archive with `cpio -H newc --reproducible`.

M17 adds `vfs_unpack_cpio_in_ns()` for container rootfs seeding. It runs under
the VFS lock against the container's mount namespace and accepts the same
`070701`/`070702` newc framing but a stricter entry set: directories and
regular files only. Every name is normalized and rejected if any component is
`..`; symlinks, devices, FIFOs, sockets, bad magic, missing `TRAILER!!!`, and
truncated or overflowing fields fail the whole seed with `-EINVAL`. The caller
supplies a bounded image (64 KiB maximum), and the container records a one-shot
`rootfs_ready` state only after a fully successful unpack. A second seed
returns `-EEXIST`, a concurrent attempt returns `-EBUSY`, and a failure leaves
the state untouched so a corrected image can be retried.

### Block devices

`kernel/block.c` is a small named block-device registry. Each
`struct block_device` has a name, sector count, sector size, read-only flag,
and read/write callbacks. `block_init()` registers four fixed devices on the
QEMU harness, and the virtio-blk driver adds `vda`/`vdb` when it binds:

| Name | Backend | Size | Use |
| --- | --- | --- | --- |
| `ata0` | ATA primary master, polling PIO | 16 MiB harness image | Swap |
| `ata1` | ATA primary slave, polling PIO | 16 MiB harness image | KFS fallback |
| `ram0` | Static RAM | 64 sectors | Block-layer test |
| `ram1` | Static RAM | 2,048 sectors (1 MiB) | KFS tests |
| `vda`/`vdb` | virtio-blk over coherent DMA | device capacity | Persistent KFS (preferred) and block tests |

Reads and writes validate the device, range, count, and read-only state.
`block_find()` resolves a name; the mount syscall uses it to turn a KFS source
string such as `vda` or `ata1` into a device. ATA remains polling PIO; virtio
requests are synchronous but use a split virtqueue, coherent DMA, and an MSI
completion interrupt. There is no request queue, elevator, partitioning,
hotplug, or TRIM.

### KFS: on-disk layout

`kernel/fs/kfs.c` implements KFS, the persistent filesystem. It uses 4 KiB
blocks, at most 4,096 blocks and 256 inodes, and this fixed layout:

| Blocks | Contents |
| --- | --- |
| 0–1 | Two superblock copies |
| 2 | Block bitmap (4,096 bits) |
| 3 | Inode bitmap (256 bits) |
| 4–11 | Inode table, 32 inodes per block |
| 12–43 | Journal, 32 blocks |
| 44+ | Data blocks |

The superblock records `KFS1M7` magic, version, block size, total blocks, data
start, inode count, bitmap/inode-table/journal locations, root inode, and a
generation/checksum. Format writes identical copies at blocks 0 and 1; mount
validates block 0 and falls back to block 1 when block 0 is invalid. Inodes are
128 bytes and contain mode, uid/gid, link count, size,
timestamps, 12 direct block pointers, one single-indirect pointer, an unused
`double_indirect` field, generation, block count, and checksum. Directory
entries are 64 bytes with a 32-bit inode number, type byte, length byte, and
56-byte name. Root inode 1 is a directory.

A transaction stages at most `KFS_TXN_MAX` = 12 blocks in memory. Commit
writes a checksummed descriptor block containing sequence, count, target
blocks, and per-data-block checksums; writes the data blocks; writes a
checksummed commit block with the same sequence/count; and only then writes
the home blocks and clears the journal. `kfs_test_set_crash_after_commit()`
stops after the commit record, leaving the home blocks stale.

Mount scans the journal for a descriptor with a valid checksum and plausible
sequence/count, verifies a matching commit record, verifies every data block's
checksum, copies valid data to the target blocks, advances the sequence, and
clears the used slots. Invalid or incomplete transactions are discarded.
`kfs_fsck()` cross-checks the block bitmap, inode bitmap, inode validity, block
ownership, directory entries, and link counts, repairs mismatches, and reports
errors/fixes/blocks fixed/inodes fixed/journal replays/free blocks/free inodes.
`kfs_test_corrupt_block_bitmap()` injects a bitmap error for the repair test.

`kfs_write()` writes the requested range and does not implicitly truncate or
shrink the inode when the write is partial or starts at a nonzero offset.
Audit sync depends on this: it appends 48-byte entries and then rewrites the
40-byte header at offset 0, which is a shorter partial write. The earlier
implicit tail shrink would have freed the newly appended entry blocks. Size
changes are explicit through `kfs_truncate()`, which both shrinks and
zero-extends.

KFS supports two mounted instances in its static pool and one filesystem per
mount. The release path prefers virtio-blk `vda`, falling back to `ata1` when
virtio-blk is absent. It formats the device when it is not already formatted,
runs fsck, mounts it at `/mnt`, and maintains a small persistent counter.

### VFS initialization

`block_init()` is called from `driver_init()` in self-test builds (from the M8
section) and from `release_storage_boot()` in release builds. `vfs_boot_init()`
mounts the tmpfs root and unpacks module 3. In self-test builds the block, VFS,
and driver initialization are deferred until the M7/M8 test sections so the
frozen M2 heap-accounting tests see the same heap state as before those
milestones; in release builds `release_storage_boot()` runs immediately after
`pmm_reclaim_bootloader()`.

The VFS and filesystems are kernel code. The three ELFs and the initramfs
archive are separate userland/build artifacts consumed through Limine modules;
no user object, archive byte, or user symbol is linked into `kernel.elf`. The
M7 syscall layer copies paths with the checked user-copy helpers and never
dereferences a user pointer directly.

## PCI and device drivers

### Enumeration and configuration space

`kernel/pci.c` owns a static registry of up to 64 `struct pci_device` entries.
`pci_init()` parses the ACPI MCFG table once, then enumerates the hierarchy
from bus 0 and flat-scans any buses it did not reach. When a segment-0 MCFG
entry is valid, configuration space is accessed through ECAM
(`base + bus << 20 | slot << 15 | function << 12 | offset`); otherwise, and for
buses outside the MCFG range, the legacy CF8/CFC address/data ports are used.
Every device records its address, vendor/device and subsystem IDs, revision,
class/subclass/programming interface, header type, IRQ line/pin, command,
status, six BARs, MSI/MSI-X capability metadata, and (for type-1 headers) the
decoded bridge buses and windows. The scan follows multifunction bit 7 and
probes functions 1–7 on multifunction slots.

M9 makes the scan hierarchical. `pci_scan_bus()` marks each visited bus,
records the parent bridge on every child, and recurses into a type-1 bridge
when its secondary bus is nonzero, differs from its primary bus, and its
subordinate bus is at least its secondary bus. A `bus_seen[]` bitmap prevents
duplicate enumeration. If firmware leaves a bridge's secondary bus
unprogrammed, `pci_init()` performs a flat fallback scan over buses the
hierarchy did not reach. Bridge windows are decoded from the I/O base/limit
registers (including the 16-bit upper halves), the 32-bit memory base/limit
registers, and the 64-bit prefetchable base/limit registers. The implied low
address bits (`0xFFF` for I/O and `0xFFFFF` for memory) are ORed into each
limit after decoding, because firmware may leave them clear in the register
image. M10 adds a PCIe extended-capability walk, records the PCIe capability
type, slot capability/control/status, and AER capability/severity, and uses the
native slot registers for hotplug. IOMMU discovery is separate, in
`kernel/iommu.c`.

### Resource assignment and bridge windows

`pci_assign_resources()` runs at the end of `pci_init()`, before any driver
probe. It uses three fixed root pools:

```text
I/O           [0x00001000, 0x0000EFFF]        (0xE000 bytes)
non-pref MMIO [0xC0000000, 0xC7FFFFFF]        (128 MiB)
prefetch MMIO [0xC8000000, 0xCFFFFFFF]        (128 MiB)
```

The 256 MiB `PCI_RESOURCE_MMIO` region is split in half so a 64-bit
prefetchable BAR cannot consume the non-prefetchable pool. Each BAR's
allocation size is rounded up to a power of two and its address is aligned to
that size. `pci_pool_alloc()` advances a per-pool cursor, skips ranges that
overlap a preserved root-bus BAR, and fails cleanly when the pool is
exhausted.

The allocator preserves valid firmware assignments. It fills only unassigned
root-bus BARs, then checks each root bridge's subtree. A subtree is valid when
every child BAR is assigned, lies inside the matching bridge window, and every
nested bridge window lies inside its parent's window. An invalid subtree is
rebuilt from the root pools: `pci_compute_requirements()` recursively sums the
power-of-two BAR sizes and child-window requirements, `pci_reassign_subtree()`
allocates aligned I/O (`0x1000`), memory (`0x100000`), and prefetchable
(`0x100000`) windows from the parent, programs the bridge, and assigns every
descendant BAR from the child pools. `pci_program_bridge_windows()` then
tightens each bridge window to the actual extent of its descendant BARs,
rounding the base down and the limit up to the window alignment. A window with
no descendants is disabled with the standard all-ones base and zero limit.
The allocator is static: hotplug addition re-runs assignment and driver
binding for the affected root-port subtree, but there is no dynamic
rebalancing, no bridge-window resize after drivers bind, and no resource tree
beyond the single root bus.

### ACPI `_PRT` and legacy INTx

`kernel/acpi_pci.c` parses the FADT's DSDT and every SSDT for a named package
`PRTA` or `_PRT`. It walks the AML package length and value encodings, accepts
entries with an address, a pin (0–3), a source name or zero source, and a
source index, and stores up to 128 routes. A source name such as `GSIF` is
resolved by finding that device package and reading its `_CRS` buffer or
`_UID`; the QEMU q35 `GSIA`–`GSIH` links resolve to GSI 16–23. If neither is
present, the `GSIA`–`GSIH` naming convention is used as a fallback. The parser
records the active-low and level-triggered flags from the link's `_CRS`
resource descriptor.

`pci_legacy_route_info()` walks the device's parent bridges and applies
standard PCI bridge swizzling while looking for a per-bridge `_PRT` entry. It
tries the bridge table first, then the root table for the swizzled slot/pin,
and finally the device's nonzero, non-`0xFF` IRQ line as an active-high level
interrupt. It records the selected source as `bridge`, `root`, or `swizzle`.
Bridge `_PRT` packages are keyed by bus, slot, function, and pin; a package is
associated with its bus through `_BBN`, the root PCI HID
(`PNP0A03`/`PNP0A08`), or bus 0, and link names resolve through `_CRS` or
`_UID`. GSI sharing/refcounting is not supported. Legacy INTx is not remapped
by VT-d; the interrupt-remapping path covers MSI/MSI-X, described below.

`irq_route_gsi()` in `kernel/irq.c` programs the I/O APIC. It validates the
GSI against the first I/O APIC's GSI base and redirection count, the vector
against `0x20`–`0xFE`, and the destination APIC ID against 8 bits; it refuses
to reprogram a redirection entry that is not masked or a GSI that is already
routed. It writes the destination in the high word and the vector, active-low
bit 13, and level-triggered bit 15 in the low word, verifies the low-word
readback, and records the vector in `gsi_routed[]`/`gsi_vectors[]`.
`irq_unroute_gsi()` masks the entry and clears the record. The legacy PIC
remains fully masked; only explicitly routed GSI entries are unmasked.

The scanner sizes each BAR by saving it, writing all ones, reading the mask,
and restoring the original value. I/O BARs are limited to 64 KiB; memory BARs
may be 32- or 64-bit and are limited to 4 GiB. QEMU's 64-bit BARs with a
hard-wired zero upper mask are handled by sizing from the low half. `pci_report()`
prints one line per device and its bound driver.

### BAR mapping

`pci_map_bar()` maps a memory BAR into a fixed 128 MiB kernel window at
`0xffffd00000000000`. The physical address is page-aligned, the mapping covers
the BAR plus its page offset, and the mapping uses `PAGE_WRITE | PAGE_NX |
PAGE_PCD | PAGE_PWT | PAGE_GLOBAL` so device memory is uncached and
non-executable. The first map is cached in `struct pci_bar` and reused.
Mappings are never unmapped or reused after a driver unbind; the window is
consumed monotonically. I/O BARs are not mapped and are accessed through port
I/O.

### Driver core and IRQ vectors

`struct pci_driver` contains a name and `match`, `probe`, and optional `remove`
callbacks. `pci_register_driver()` adds it to a 16-entry static table;
`pci_bind_device()` walks the table, calls the first matching `probe`, and
records the driver on success. `pci_unbind_device()` calls `remove` and clears
the binding; it refuses to unregister a driver that is still bound.
`pci_bind_all()` binds every unbound device. The driver core does not
autoload, refcount, or support deferred probe.

`kernel/irq.c` adds a bitmap allocator for vectors `0x50`–`0xDF`.
`irq_alloc_vector()` returns the first free vector, `irq_free_vector()`
releases it, and `irq_vector_is_allocated()` queries the bitmap. Vector 0 and
vectors outside the range are rejected. Each device driver registers its
handler with `irq_register_handler()` before enabling MSI/MSI-X.

`pci_msix_enable()` maps the MSI-X table BAR, programs every table entry with
the LAPIC message address and the allocated vector, unmasks it, sets the
MSI-X enable bit, and sets `PCI_COMMAND_INTX_DISABLE`. `pci_msi_enable()`
programs a conventional MSI capability, including 64-bit address and
per-vector mask handling. `pci_msi_disable()` masks the table, clears the
enable bits, and restores INTx. MSI/MSI-X messages target the LAPIC. Legacy
INTx is separate: `irq_route_gsi()` programs an I/O APIC redirection entry to
the same per-vector dispatch path, and the M9 e1000 test uses it for GSI 21.

### PCIe hotplug and AER

`pci_parse_pcie()` reads the PCIe capability type, slot-implemented bit, and
the slot capability/control/status registers. `pci_hotplug_supported()` accepts
a device that has a PCIe capability, implements a slot, and advertises
hotplug-capable. `pci_hotplug_init()` enables attention-button,
power-controller, data-link-change, and presence-detect reporting and clears
the stale status bits. `pci_hotplug_poll()` reads the slot status and returns
`PCI_HOTPLUG_EVENT_ADDED` or `PCI_HOTPLUG_EVENT_REMOVED`.

On an attention-button press without presence-detect, the guest powers the
slot off (`PIC=OFF`, `PCC=1`), waits for command-complete, removes every device
on the secondary bus, and reports removal. On a presence-detect change with
`PDS=1`, it powers the slot on (`PIC=ON`), rescans the secondary bus, re-runs
`pci_assign_resources()`, and binds drivers. On a presence-detect change with
`PDS=0`, it removes the secondary-bus devices. The implementation uses native
PCIe slot registers only; it does not implement ACPI PCI hotplug or surprise
link-down recovery.

`pci_parse_extended_capabilities()` walks the PCIe extended capability list
when ECAM is available, records the AER capability offset and uncorrectable
severity vector, and `pci_aer_init_device()` enables correctable, non-fatal,
fatal, and unsupported-request reporting. Root and downstream ports also
enable the root error command bits. `pci_aer_status()` reads the correctable
and uncorrectable status words, `pci_aer_clear()` writes back the set bits and
clears the PCIe device status and root status, and `pci_aer_poll()` reports
pending correctable/uncorrectable events. `pci_aer_recover()` clears status;
for an uncorrectable error on a bridge it asserts the secondary bus reset for
20 ms, releases it, removes and rescans the secondary bus, and rebinds. There
is no per-driver recovery callback, firmware-first/APEI path, or AER interrupt
handler; status is polled.

### IOMMU and interrupt remapping

`kernel/iommu.c` owns VT-d. `iommu_init()` finds the ACPI DMAR table through
`acpi_find_table("DMAR")`, validates its length and host-address width, walks
the remapping structures, and selects the first segment-0 DRHD with a nonzero
base. It maps the 4 KiB register page at `0xffffc80000000000` with
PCD/PWT/NX/global flags and reads version, capability, and extended capability.

The root table has 256 entries, one per bus. A contiguous 256-page allocation
holds one 4 KiB context table per bus; every one of the 256 devfns initially
points at identity domain 1 with a 48-bit address width. The identity domain's
second-level tables map `0–4 GiB` using 2 MiB huge pages. `iommu_setup_qi()`
enables a 256-entry queued-invalidation ring, and `iommu_enable_translation()`
sets the root table pointer and translation-enable bit, then issues global
context-cache and IOTLB invalidations.

`iommu_domain_create()` allocates one of eight restricted domains with a fresh
4 KiB second-level table; domain IDs start at 2. `iommu_domain_map()` maps
page-aligned 4 KiB ranges with present/write bits and counts `mapped_pages`.
`iommu_attach()` rewrites the device's context entry to the domain's table and
domain ID, updates attachment counts, and issues context-cache and IOTLB
invalidations; `iommu_detach()` reattaches identity domain 1. A device records
its current `iommu_domain`.

When `DMAR_ECAP_IR` is set, `iommu_setup_ir()` allocates a 256-entry
interrupt-remap table, programs IRTA with size code 7, and enables IR. MSI and
MSI-X allocation calls `iommu_ir_alloc()`, which finds a free IRTE, programs
the vector and xAPIC destination, and returns the handle. The MSI address
becomes `0xfee00000 | (handle << 5) | (1 << 4)` with zero data, so the IOMMU
translates the message through the IRTE. `iommu_ir_free()` clears the entry and
issues an IEC invalidation. There is no source-ID validation, x2APIC/EIM
destination support, or legacy INTx remapping.

`iommu_poll_fault()` reads the fault status and fault-record registers, prints
the source/reason/address, clears the pending bit, and increments the fault
count. The fault interrupt is masked, so faults are reported only when polled.
A missing DMAR table is not fatal: `iommu_init()` returns false, PCI devices
keep physical DMA addresses, and MSI/MSI-X uses the legacy LAPIC message
format.

### Coherent DMA

`kernel/mm/dma.c` provides a 32-entry coherent allocator.
`dma_alloc_coherent()` allocates physically contiguous frames from the PMM,
returns the HHDM virtual address, zeroes the region, records the physical
address and size, and rejects zero, over-1 MiB, and allocation-table-full
requests. `dma_free_coherent()` is a `bool` function: it validates that the
virtual address names a live region and that the requested size exactly
matches the recorded size, then returns the frames. A wrong-size or stale free
returns `false` without changing the region table. `dma_region_info()` looks up
a virtual address. The allocator supplies physical frames that can be mapped
into restricted IOMMU domains; it does not provide streaming DMA, scatter-
gather lists, or bounce buffers.

### Virtio PCI transport

`kernel/drivers/virtio_pci.c` implements both transports. Legacy devices use an
I/O BAR and the 0x00–0x13 register layout. If no suitable I/O BAR exists, the
driver parses vendor capabilities (types 1–4) for the common, notify, ISR, and
device-config regions, maps them, and negotiates `VIRTIO_F_VERSION_1` through
the 64-bit feature words. Both paths share a split virtqueue with a descriptor
table, available ring, used ring, and a 16 KiB coherent queue allocation.
Queue setup programs the descriptor/available/used addresses, queue size, and
notify offset. `virtio_legacy_ready()` sets `DRIVER_OK`; reset and failure paths
clear the status and release the queue.

The legacy MSI path programs `VIRTIO_MSI_CONFIG_VECTOR` at 0x14 and
`VIRTIO_MSI_QUEUE_VECTOR` at 0x16, and shifts the device-config window to 0x18
when MSI-X is enabled. Modern devices use the common-config MSI-X vector
fields. Every driver registers its IRQ handler, allocates a vector, and enables
MSI-X when the device exposes it, otherwise conventional MSI. A virtio device
that exposes neither cannot be probed; there is no INTx fallback.

### Virtio drivers

`kernel/drivers/virtio_blk.c` binds `1af4:1001` (legacy) or `1af4:1042`
(modern). It negotiates the block feature set, reads capacity and block size
from the device-config region, registers a `vda` block device with the M7 block
layer, and implements a single-request read/write path: a 16-byte header, a
data buffer, and a one-byte status descriptor. Requests are synchronous at the
block-layer API but the completion interrupt is observed and counted. The
remove path tears down the queue, disables MSI, unregisters `vda`, and leaves
the device re-bindable.

`kernel/drivers/virtio_net.c` binds `1af4:1000`/`1af4:1041`. It reads the MAC
from device config, uses two queues (RX/TX), prepends the 10-byte
`virtio_net_hdr`, and exposes raw `virtio_net_send()`/`virtio_net_receive()`
frame operations. M11 registers the device as `eth0` through
`net_register_device()` and drives those frame operations from `net_poll()`;
the driver itself still has no IP, ARP, routing, or socket logic.

`kernel/drivers/virtio_input.c` binds `1af4:1012`/`1af4:1052`. QEMU's
`virtio-keyboard-pci` is modern-only, so this driver uses the modern transport.
It reads the EV_BITS config for key-A support, posts an event queue, and polls
`virtio_input_poll()` for `EV_KEY`/`EV_SYN` events. The M8 test uses a real
QEMU `sendkey a`, not a synthetic event.

### Display driver

`kernel/display.c` binds PCI class `0x03` to the existing Limine framebuffer.
The probe records the framebuffer physical address, width, height, pitch, and
bits per pixel and exposes them through `struct display_device`; it does not
program a GPU or a mode. The framebuffer text console remains the M1 console,
so display output and the screenshot gate exercise the same pixels.

### Initialization and ownership boundary

`iommu_init()` runs in `kmain()` after the timer and before AP startup, so
translation and interrupt remapping are active before any driver programs
MSI/MSI-X. `driver_init()` runs `pci_init()`, `dma_init()`, `block_init()`,
then registers the four drivers (`virtio-blk`, `virtio-net`, `virtio-input`,
and `framebuffer`) and calls `pci_bind_all()`. `pci_init()` ends with
`acpi_pci_routing_init()`, `pci_assign_resources()`, `pci_hotplug_init()`, and
`pci_aer_init()`, so every driver probe sees final BAR addresses, bridge
windows, enabled hotplug reporting, and enabled AER reporting. In self-test
builds `driver_init()` is invoked from the M8 test section, after the M7 tests;
in release builds it runs from `release_storage_boot()` before the VFS/KFS
mount. This keeps the frozen M2 heap-accounting tests and the M7 `ram1` tests
unchanged. The M9 tests call `pci_init()` again (subsequent calls are no-ops)
and then exercise the resource allocator and INTx path. The M10 tests call
`pci_hotplug_poll()`, which handles the monitor's remove/add handshake, and
`pci_aer_recover()`, which resets and rescans the root-port bus. The M11 tests
call `net_init()`, which registers the loopback and virtio-net devices, then
registers the e1000 driver and binds it through `pci_bind_all()`; in release
builds `release_storage_boot()` calls `net_init()` right after `driver_init()`.

The kernel owns the PCI registry, configuration-space access, BAR mappings,
bridge windows, resource pools, ACPI `_PRT` route table, PCIe slot and AER
state, driver table, IRQ vector bitmap, MSI/MSI-X state, I/O APIC GSI routes,
VT-d root/context/identity/restricted tables, queued-invalidation ring,
interrupt-remap table, DMA regions, virtqueues, the `vda` block device, and the
M11 network device registry, packet pool, ARP cache, route table, sockets, and
protocol state. Device MMIO is only reachable through the PCI window; device
memory is mapped uncached/NX. The userland has no PCI access and no device
driver ABI; no user object is linked into the kernel. Stage 7 is complete as of
M11. ACPI PCI hotplug `_PRT` reparse, dynamic resource rebalancing, GSI
sharing/refcounting, automatic IRQ balancing or isolation, per-vector MSI-X
affinity, streaming DMA/scatter-gather, TCP RTT
estimation/out-of-order reassembly/SACK/congestion control, IP fragmentation
and reassembly, IPv6 neighbor discovery, socket options, and the other
limitations listed in Scope remain later work.

## Networking

M11 adds a poll-driven network stack under `kernel/net/` plus a polled Intel
82540EM driver in `kernel/drivers/e1000.c`. The stack is deliberately
synchronous: every blocking socket operation and client exchange loops on
`net_poll()`, which drains the receive rings of the registered devices. No
network interrupt handler is installed, and no thread blocks on a network
condition variable.

### Device registry and polling

`kernel/net/core.c` owns a static registry of eight `struct net_device`
entries. Each entry records a name (`lo`, `eth0`, …), a driver name, a MAC
address, an MTU, flags, a send callback, and an optional poll callback. The
first non-loopback device becomes the default route device. `net_init()` is
idempotent; it resets the registry, route table, and statistics, initializes
the packet pool and random seed, creates loopback with `127.0.0.1/8` and
`::1/128`, registers every virtio-net device through
`net_register_virtio()`, registers the e1000 driver, calls `pci_bind_all()`,
and selects the default device. Driver registration is deferred to
`net_init()` so the M10 hotplug tests can settle the bus first; the e1000
driver matches only `8086:100E`, leaving the M10 `e1000e` at `00:08.0`
unbound.

`net_poll()` walks the registry and invokes each device's poll callback. The
virtio-net callback reuses the M8 `virtio_net_receive()` path; the e1000
callback scans its 16-entry RX ring, copies frames into packet buffers, and
recycles descriptors. Both paths call the Ethernet input routine, so receive
processing happens in the caller's context. The loopback device delivers by
calling `net_input()` directly. Statistics count receive/transmit frames and
bytes, malformed frames, ARP requests/replies, IPv4/IPv6 input/output, UDP and
TCP input/output, socket allocation failures, and DHCP/DNS exchanges.

### Packet buffers and checksums

`kernel/net/pbuf.c` implements a fixed pool of 64 `struct net_pbuf` objects,
each backed by a 2 KiB buffer with 160 bytes of headroom for link and network
headers. Buffers support allocation, reference counting, `put` (append),
`push` (prepend into headroom), `pull` (consume from the front), and length
queries. Allocation fails with `NULL` when the pool is empty; the high-water
mark records peak use. Tests assert that exhausting the pool returns `NULL`
and that freeing every buffer returns the allocated count to zero.

`kernel/net/checksum.c` implements the Internet one's-complement checksum and
IPv4/IPv6 pseudo-header helpers. Checksums are always computed in software;
no device offload is negotiated or used.

### Ethernet, ARP, and VLAN

`kernel/net/ethernet.c` validates the minimum frame length, accepts frames
addressed to the device MAC, the broadcast address, or a joined multicast
address, and strips one optional 802.1Q tag. It dispatches ARP, IPv4, and
IPv6 by EtherType and drops unknown types with a counter. The ARP layer
answers requests for the device address, learns sender mappings from requests
and replies, maintains a 16-entry cache, and resolves a next hop with a
timeout while polling. A reentrancy guard (`arp_resolving`) prevents a
nested poll from recursively entering resolution while a TCP reset or ACK is
being transmitted.

### IPv4 and IPv6

`kernel/net/ipv4.c` validates the version, IHL, total length, and header
checksum; rejects every fragment (MF set or nonzero offset); accepts unicast,
broadcast, and limited-broadcast destinations; and dispatches ICMP, UDP, and
TCP. There is no fragmentation or reassembly. `kernel/net/ipv6.c` validates
the fixed header and payload length, walks hop-by-hop, routing, destination,
and AH extension headers up to eight levels, rejects fragment headers, accepts
loopback, local, and multicast destinations, and dispatches ICMPv6, UDP, and
TCP. Neighbor discovery is not implemented, and IPv6 is exercised on loopback
only; off-link IPv6 is not claimed.

`kernel/net/icmp.c` implements IPv4 ICMP and IPv6 ICMPv6 echo request/reply
with identifier and sequence matching, and supplies `net_ping()`/`net_ping6()`
for synchronous tests.

### UDP and TCP

`kernel/net/udp.c` validates the IPv4 or IPv6 pseudo-header checksum, delivers
datagrams to the matching socket queue, and emits replies with the correct
source address. Zero checksums are accepted where the protocol allows them.

`kernel/net/tcp.c` implements a minimal in-order state machine:
SYN/SYN-ACK/ACK handshake, data transfer with a fixed 8,192-byte receive
window and 1,400-byte MSS, acknowledgement advancement, FIN handling,
CLOSE_WAIT, LAST_ACK, and TIME_WAIT. Loopback delivery is synchronous, so
sequence advancement accounts for an ACK that arrives during the send call.
The socket poll path retransmits the last segment up to five times at 500 ms
intervals; there is no RTT estimation or timer-driven retransmission engine,
no out-of-order reassembly or SACK, no congestion control, no urgent data, and
no TIME_WAIT expiry timer.

### Sockets and syscalls

`kernel/net/socket.c` provides 24 static sockets shared by IPv4 and IPv6,
`SOCK_STREAM` and `SOCK_DGRAM`. Operations include bind, connect, listen,
accept, sendto, recvfrom, send, recv, and close; ephemeral ports are allocated
from 49152–65535. Each UDP socket queues four datagrams and each TCP socket
has an 8 KiB receive ring. Blocking calls poll with bounded timeouts, and the
internal `NET_MSG_DONTWAIT` flag provides nonblocking behavior. There is no
`select`/`poll`/`epoll`, socket-option API, raw socket, or credential passing.

`kernel/syscall.c` maps syscalls 29–37 (`socket`, `bind`, `connect`, `listen`,
`accept`, `sendto`, `recvfrom`, `send`, `recv`) onto the socket API and copies
user buffers through the existing checked user-pointer path.
`UAPI_SYSCALL_MAX` is 37; `UAPI_SYSCALL_M7_MAX` remains `umount` so the frozen
M7 boundary is still testable. A separate ring-3 program, `user/m11test.c`,
exercises all nine calls and is installed as its own Limine module.

### DHCP, DNS, and routing

`kernel/net/dhcp.c` is a DHCP client: it broadcasts DISCOVER, waits for OFFER,
sends REQUEST, validates ACK, and installs the address, netmask, gateway, and
DNS server on the interface. It does not renew, release, act as a server, or
persist a lease across boots. `kernel/net/dns.c` encodes A and AAAA queries,
parses compressed answers, and resolves one address per query over UDP with a
single outstanding query; there is no TCP fallback, cache, search list, or
DNSSEC.

`kernel/net/core.c` also owns a 24-entry route table with connected, default,
and static routes, longest-prefix IPv4 and IPv6 lookup, add/remove operations,
and next-hop resolution through ARP. There is no dynamic routing protocol,
policy routing, or source-address selection beyond the socket/interface rules.

### e1000 driver

`kernel/drivers/e1000.c` binds only `8086:100E` (82540EM), supports up to four
devices, maps BAR 0 uncached, resets the controller, reads the MAC from
RAL/RAH, and runs 16-entry RX and TX descriptor rings with 2 KiB buffers.
Transmit is synchronous: the driver posts a descriptor and waits for the
device to report completion. Receive is polled from `net_poll()`. The driver
installs no interrupt handler (`e1000_irq_count()` stays zero), and there is
no checksum offload, TSO, RSS, or multi-queue support.

### Initialization and data flow

In self-test builds `net_init()` runs from the M11 test section after the M10
tests, so the hotplug tests have already removed and re-added the root-port
NIC. In release builds `release_storage_boot()` calls `net_init()` right after
`driver_init()`. A received frame follows this path:

```text
e1000 RX ring or virtio-net RX queue
        |
        +-- net_poll() -> device poll callback -> packet buffer
              |
              +-- net_input() (Ethernet)
                    |
                    +-- ARP -> cache/answer
                    +-- IPv4 -> ICMP/UDP/TCP
                    +-- IPv6 -> ICMPv6/UDP/TCP
                          |
                          +-- socket queue -> recv/recvfrom
```

A transmitted frame is built in a packet buffer, resolved through the route
table and ARP, wrapped in the link header, and passed to the device send
callback. The loopback device short-circuits the link layer by calling
`net_input()` with the same frame.

## Loadable kernel modules

M12 adds a separate loadable-module path alongside the ELF64 user-process
loader. The two are deliberately unrelated: `kernel/elf.c` validates
`ET_EXEC` user images, while `kernel/module_loader.c` accepts `ET_REL` kernel
objects and never maps them into a user address space. No module object is
linked into `kernel.elf`; each module is its own Limine module and its bytes
are copied into the static boot arena before reclamation.

### ABI and metadata

`uapi/kmod.h` is the only header shared by the kernel and module builds. An
allocated `.kmod_info` section must contain exactly one packed 124-byte
`struct kmod_info`:

```text
offset  size  field
0x00     4    magic = 0x444f4d4b ("KMOD" little-endian)
0x04     2    abi_version = 1
0x06     2    export_version = 1
0x08     4    flags = 0
0x0c    32    name[32]
0x2c    16    version[16]
0x3c    64    description[64]
```

The loader rejects any other magic, ABI version, export version, nonzero flag,
unterminated string, or name containing characters outside its safe set
(letters, digits, `_`, `-`, and `.`; no spaces or `/`). Module names must be
unique among loaded modules. The ABI is intentionally not a Linux module ABI.

The kernel export table is a fixed array of five entries, each with the export
version `1`:

```text
kmod_print     void kmod_print(const char *message)
kmod_alloc     void *kmod_alloc(uint64_t size)
kmod_free      void kmod_free(void *pointer)
kmod_ticks     uint64_t kmod_ticks(void)
kmod_syscalls  uint64_t kmod_syscalls(void)
```

An undefined module symbol is resolved only against this table. A name that is
absent returns `-ENOENT`; an entry whose version does not match returns
`-EINVAL`. Modules cannot extend the table, import each other, or ask the
loader to load a dependency.

### ELF validation and image layout

The parser accepts only little-endian ELF64, version 1, `ET_REL`, `EM_X86_64`,
with a 64-byte ELF header, 64-byte section headers, at most 64 sections, at
most 512 symbols, and at most 16,384 relocations. It requires a section-name
string table, one symbol table with a valid linked string table, and exactly
one `.kmod_info` `SHT_PROGBITS` section of the expected size. Every table,
string, and file range is checked against the image before use. `SHT_REL` is
rejected because the loader implements `RELA` only; common symbols are
rejected; and allocated sections must be `SHT_PROGBITS` or `SHT_NOBITS` with
page-aligned-or-smaller power-of-two alignment and no W+X flags. Allocated
`SHT_NOTE` sections and relocations against non-allocated debug/notes are
ignored rather than mapped.

Allocated sections are laid out in section-header order. Each section starts
at the next page boundary (or its own larger alignment, though alignment above
4 KiB is rejected), `SHT_PROGBITS` bytes are copied from the file, and
`SHT_NOBITS` bytes are left zero. The resulting span is rounded to a page and
must fit in 1,022 pages. Symbol values are section-relative; a defined symbol
resolves to `section_address + st_value`, `SHN_ABS` uses `st_value` directly,
and `SHN_UNDEF` goes through the kernel export table. `kmod_init` must be a
global/weak function (or notype) in an executable allocated section; an
optional `kmod_exit` has the same requirement; other function symbols become
module exports, up to 16.

### Relocations

The loader walks every `SHT_RELA` section whose target is allocated and applies
the following x86-64 types at `section_address + r_offset`:

| Type | Width | Value written |
| --- | ---: | --- |
| `R_X86_64_64` | 8 | `S + A` |
| `R_X86_64_PC64` | 8 | `S + A - P` |
| `R_X86_64_PC32` / `PLT32` | 4 | `S + A - P`, signed 32-bit |
| `R_X86_64_32` | 4 | `S + A`, unsigned 32-bit |
| `R_X86_64_32S` | 4 | `S + A`, signed 32-bit |
| `R_X86_64_16` | 2 | `S + A`, unsigned 16-bit |
| `R_X86_64_PC16` | 2 | `S + A - P`, signed 16-bit |
| `R_X86_64_8` | 1 | `S + A`, unsigned 8-bit |
| `R_X86_64_PC8` | 1 | `S + A - P`, signed 8-bit |

`R_X86_64_NONE` is skipped. Every other type, a relocation outside its target
section, or a value that does not fit the destination width fails the load
with `-EINVAL`. Relocation counts and resolved module export counts are added
to the loader statistics only after a successful load.

### Module region, W^X, and guard pages

The module region is a boot-time computed anchor, not a fixed address.
`kmod_loader_init()` takes the relocated `boot_kernel_virtual_base()` and adds
512 MiB. If that addition overflows unsigned 64-bit or adding the 32 MiB region
would overflow, it subtracts 512 MiB from the kernel image instead. The
resulting anchor keeps every PC-relative module relocation against a kernel
export within signed 32-bit reach. The loader reports the anchor as
`region=0x...`. Each of the eight slots is 4 MiB:

```text
region base + slot*0x400000 + 0x000000   unmapped guard page
region base + slot*0x400000 + 0x001000   first mapped module page
...                                      up to 1,022 mapped pages
region base + slot*0x400000 + 0x400000   next slot
```

The `kaslr.module_region` test checks that the loaded module base is exactly
one page above the computed region, that the region is plus or minus 512 MiB
from the runtime image, that the distance is below 2 GiB, and that the arena
does not overlap the image.

`kmod_map_image()` allocates one physical frame per page, maps it initially
RW/NX, zeroes it, copies the `SHT_PROGBITS` sections, and applies relocations.
`kmod_protect_image()` then maps each page according to the sections that
occupy it: executable sections become RX (`PAGE_NX` clear, write clear),
writable sections become RW/NX, and read-only sections become R/NX. Because
x86-64 page tables have no per-section permissions, sections sharing a page
receive one strictest mapping. `.kmod_info` is always in a read-only/NX page
for the sample layout. The guard page at the slot base is never mapped, and
the page immediately after the module span is likewise left unmapped because
the loader maps exactly `page_count` pages.

On load failure or unload, `kmod_unmap_slot()` walks only the mapped pages,
frees their frames, and returns the slot to the pool. There is no separate
module heap: the data sections and `.bss` live in the slot pages, while
`kmod_alloc()` uses the kernel heap.

### Lifecycle, references, and exports

`kmod_load()` serializes on an IRQ-safe loader lock. It validates and lays out
the image, checks for a duplicate name and a free slot, maps and relocates,
resolves `kmod_init`, records exports, applies permissions, and calls
`kmod_init` through the guarded frame. A parse, map, relocation, symbol, or
export-resolution failure increments `failures` and leaves no slot allocated.
A non-faulting negative `kmod_init` return increments `init_failures` and also
leaves no module. Only a successful init increments `loads` and publishes the
module name/version.

`kmod_get_ref()` and `kmod_put_ref()` adjust a module refcount;
`kmod_unload()` refuses a nonzero refcount with `-EBUSY`, otherwise calls
`kmod_exit` if present, unmaps every page, clears the slot, and increments
`unloads`. `kmod_call(name, symbol, arg0, arg1, argc, result)` accepts at most
two arguments, finds only the module's exported function symbols, and invokes
them through the same guard. `kmod_get_info(index)` exposes the name, version,
base, page count, text/data ranges, metadata address, refcount, and fault
count; `kmod_loader_report()` prints the loader counters and one line per
loaded module. The release path uses these reports for the sample module.

### Guarded fault recovery

`include/kernel/module_loader.h` defines `struct kmod_recovery`. Its first
eight words are consumed by `kernel/arch/x86_64/kmod.asm` and must not be
reordered:

```text
rsp, rbp, rbx, r12, r13, r14, r15, rflags
active, faulted, reserved, cpu_index
fault_rip, fault_cr2, fault_vector, fault_error
```

`kmod_guard_invoke()` resets the fault fields, records the current CPU, sets
`active`, and calls `kmod_recovery_enter()`. The assembly stub saves the
caller's stack pointer, callee-saved registers, and RFLAGS. It saves the
return address in a separate static slot because the module call made after
the stub returns reuses the stack slot that originally held it. When
`kmod_recovery_enter()` returns 0, the C code calls the module function and
clears `active`; when it returns 1, the call faulted.

The exception dispatch path calls `kmod_recovery_handle()` before its probe
and panic paths. The handler accepts a fault only when the recovery frame is
active on the current CPU, the vector is a non-fatal CPU exception (below 32,
excluding NMI, double fault, and machine check), and a guarded call is in
progress. It records the fault RIP, CR2, vector, and error code, then rewrites
the exception frame to resume at `kmod_recovery_resume` with the saved
callee-saved registers and RFLAGS. The resume stub switches back to the saved
stack, re-pushes the original return address, and returns 1 from
`kmod_recovery_enter()`. The loader then records the fault, increments the
global and per-module fault counters, and force-unloads the module. External
interrupts and fatal exceptions are never converted into module failures.

This is recovery, not isolation. A module executes in ring 0 with full kernel
privileges; it can write kernel memory, disable interrupts, corrupt the loader
lock, or hang the CPU. The guard only converts a synchronous fault during a
loader-issued init/exit/call into an error path.

### Mandatory signatures

M25 appends a 320-byte `struct kmod_signature_trailer` to every module after
the final `ld -r` link. The trailer is outside the signed payload by
construction: `signed_size` names the payload length, and verification requires
the payload plus trailer to exactly fill the file. The layout is:

```text
offset  size  field
0x000      8  magic "KMODSIG1"
0x008      4  version 1
0x00c      4  algorithm 1 (RSA-2048 PKCS#1 v1.5 + SHA-256)
0x010      4  key_id (1 for the boot anchor; 2 for the M31 fixture)
0x014      4  reserved 0
0x018      8  signed_size
0x020     32  SHA-256(payload)
0x040    256  RSA signature over the PKCS#1 v1.5 DigestInfo
0x140          end
```

`include/kernel/module_signature_key.h` holds the id-1 boot-anchor modulus and
fingerprint plus the id-2 fixture modulus and fingerprint, and the test
certificates hold the matching private exponents for reproducible fixtures.
M31 resolves the trailer's key id through the in-kernel keyring instead of
assuming key 1.
`kmod_signature_present()` checks the magic at the end
of the file, and `kmod_signature_verify()` validates the header, payload
length, digest, PKCS#1 v1.5 padding, DigestInfo prefix, and RSA public
operation. A bad magic or missing trailer returns `module is not signed`; a
bad version, algorithm, unknown key id, reserved field, or size returns `module
signature header is invalid`; a revoked key returns `module signing key is
revoked`; a digest mismatch returns `module signature
digest mismatch`; and a bad RSA signature or padding returns `module signature
verification failed`.

`kmod_load_internal()` runs the signature check when `enforce_signature` is
true, which both `kmod_load()` and `kmod_load_boot()` now pass. The order is
lockdown, signature, ELF parse/metadata, mapping/relocation, then init, so an
untrusted image is rejected before any of its bytes are interpreted as an ELF
or mapped executable. Success increments `signatures_verified`; failure
increments `failures` and `signature_failures`, emits audit type 32 with the
negative status, image size, and key id, and returns the specific diagnostic.
The loader startup line reports
`kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=1`, and
`module-key: keyring` lines report the keyring state before and after boot
module loading.

Release builds have no way to disable enforcement. Self-test builds add three
entries: `kmod_load_selftest_verified()` and `kmod_load_boot_selftest()` skip
the M19 lockdown but still enforce signatures, and
`kmod_load_selftest_unchecked()` bypasses both and is used only by the M12
mutation tests and the M24/M31 module-canary probes after the keyring suite
revokes every key. `CONFIG_SELFTEST` compiles all three; release builds compile
none. Lockdown remains an earlier, independent gate, so a lockdown denial is
reported before signature verification.

`tools/sign-module.py` implements deterministic `sign`, `verify`, and `strip`
operations. The Makefile invokes `sign` immediately after `ld -r`, and
`tools/make-signature-gate.sh` builds unsigned or tampered release-like ISOs by
replacing only `/boot/m12sample.elf`. The five payload hashes are unchanged
from M24 and each signed file is exactly 320 bytes larger, so the copied-module
arena grows from 444,464 to 446,064 bytes with no change in module count.

## Namespaces and SysV IPC

M13 adds a namespace layer that is shared by the VFS, network stack, process
code, and syscall table. The model is deliberately smaller than Linux's but
keeps the same composition idea: a process owns one `nsproxy`, and `unshare`
creates a new proxy with selected members replaced.

### Namespace registry and proxies

`include/kernel/ns.h` defines `struct ns_common` at the head of every namespace:

```text
u32 type; u32 id; u32 refcount; bool used;
struct ns_common *parent;
struct ns_common *owner;      /* user namespace */
```

`kernel/ns.c` owns a 64-entry registry, 16 `nsproxy` objects, and 12
non-initial objects per type. `ns_init()` creates the permanent initial user,
UTS, PID, mount, network, and IPC namespaces in that order (IDs 1–6). They have
no parent, are never freed, and their IDs are reported by `nsgetid`. Each
namespace also records an owning user namespace: a child created by `unshare`
is owned by the new user namespace when `CLONE_NEWUSER` is present, otherwise
by the caller's current one.

`struct nsproxy` holds one reference to each of the six namespace types. A
process starts with `nsproxy_initial()` and receives a cloned proxy on
`unshare`. `nsproxy_clone()` takes references to all six members, then
`nsproxy_replace()` swaps only the requested entries. The old proxy is released
after the new one is published, so a failed allocation leaves the process on
its previous view. Namespace objects are released through `ns_put()`; the
registry entry is marked free when the refcount reaches zero, except for the
permanent initial objects.

`ns_unshare(flags)` validates that `flags` is nonzero and contains only
`UAPI_CLONE_NEWALL`. It rejects a missing current process with `-EPERM` and
returns `-ENOMEM` when a creation fails, rolling back every object created by
that call. The flags use the kernel's own values (`1 << 0` through `1 << 5`);
they are not the Linux clone values. There is no `setns` path and no namespace
file descriptor, so a process can only create or inherit namespaces.

### User and UTS namespaces

The initial user namespace contains a zero offset and a "count" that means
"identity-map everything." `user_ns_map_uid()` and `user_ns_map_gid()` map an
inside ID to the parent through a single offset when the namespace has a
non-initial mapping; `user_ns_to_initial_uid()`/`_gid()` walk the parent chain
to the initial namespace. A child namespace created by `unshare` maps inside 0
to the caller's current uid/gid and sets both counts to one. Nested namespaces
compose because each step applies its own offset and bound.

`setuid`/`setgid` first translate the requested ID through the current user
namespace and reject an unmapped ID with `-EINVAL`. `getuid`/`getgid` return
the process's current namespace-local IDs. Administrative checks require
uid 0 and gid 0 in the current namespace. UTS changes additionally call
`ns_owner_is_current_user()` so a process cannot rename a UTS namespace owned
by a different user namespace.

A UTS namespace stores 65-byte hostname and domain buffers copied from its
parent. `uts_ns_set_hostname()` and `uts_ns_set_domainname()` reject an empty
name, `/`, an embedded NUL, and a length at or above the buffer size, then copy
the bytes. The initial values are `kernel` and `localdomain`. The syscalls
`sethostname`, `gethostname`, `setdomainname`, and `getdomainname` operate on
the caller's current UTS namespace.

### PID namespaces

Each PID namespace has its own `next_pid` counter starting at 1. A new
namespace may be created only while the parent chain is shorter than
`NS_MAX_PID_DEPTH` (four including the initial namespace); a fifth level is
rejected. `pid_ns_alloc()` allocates monotonically from the namespace counter
and returns 0 for a NULL namespace.

`unshare(CLONE_NEWPID)` does not move the caller. It takes a reference to the
new namespace and stores it in `process->pending_pid_ns`; the caller keeps its
current PID identity and proxy. When the process forks, the child's `nsproxy`
replaces the PID member with the pending namespace, the child allocates PID 1
there, and its PPID in that namespace is 0. The pending slot is cleared on the
parent. A process keeps a global `pid` used for scheduler/process-table
identity and a `pid_map[]` recording the active namespace PID plus the global
PID visible in each ancestor namespace. `getpid`, `getppid`, and `waitpid`
resolve through the caller's namespace; `nsgetid` returns the active namespace
ID regardless of type.

The implementation does not maintain a per-namespace process list, does not
signal or reparent members when a namespace loses its last process, and does
not create a namespace-specific init/reaper beyond PID 1.

### Mount namespaces

The VFS mount table is keyed by `struct mnt_namespace`. `vfs_mount_ns_clone()`
copies each parent mount record into the child namespace and increments the
superblock's mount reference; the superblock itself is shared. Path resolution,
`stat`, `read`, `write`, and the mount/umount helpers take a namespace argument
when the caller is namespace-aware. A mount record created in a non-initial
namespace is not present in the initial namespace, and a namespace-local
unmount removes only that record. If another namespace still mounts the
superblock, the superblock and its file data survive; the final reference
destroys it. Releasing a mount namespace drops all of its records and
superblock references.

This is a mount-table view, not a full propagation model: there are no
shared/slave/private peer groups and no mount events. A container's newly
composed mount namespace receives its own tmpfs root; other namespaces have no
separate VFS root. M17 adds a per-process anchor on top of this view: each
process may root its own path resolution at a directory, but the mount
namespace itself is unchanged and other processes in the same namespace are
unaffected. The mount pool remains a global 32-record pool across
namespaces.

### Network namespaces

`struct net_namespace` is a tag on the existing global device, route, packet,
and socket pools. `net_ns_create()` creates one private loopback device for
each non-initial namespace, assigns `127.0.0.1/8` and `::1/128`, marks it up,
and makes it the namespace default. `net_device_count_in_ns()`,
`net_find_device_in_ns()`, `net_default_device_in_ns()`, and
`net_route_lookup4_in_ns()` filter by the owning namespace, and socket creation
records the caller's namespace. Physical devices (virtio-net and e1000) remain
in the initial namespace.

The stack is not duplicated per namespace: packet buffers, DMA state, sockets,
routes, and global counters are shared objects with namespace filters. DHCP and
DNS client pending state, the peer-test topology, and address assignment beyond
the per-namespace loopback are also global or initial-namespace-only.

### IPC namespaces and message queues

`kernel/ipc.c` implements a namespace-scoped SysV-style message-queue subset.
A queue record holds its IPC namespace, key, qid, mode, message count, byte
count, and last sender/receiver PIDs. The global table has 16 queues; each queue
holds 8 messages of up to 256 bytes (`UAPI_MSGMAX`), with a 1,024-byte queue
limit (`UAPI_MSGMNB`). Message headers are an 8-byte positive type followed by
the text bytes.

`msgget(key, flags)` handles `IPC_PRIVATE`, `IPC_CREAT`, and `IPC_EXCL`;
lookup requires both the key and the caller's IPC namespace, so a qid from
another namespace is rejected with `-EINVAL`. `msgsnd` validates a positive
type, the size, and `IPC_NOWAIT`, appends a message, and returns `-EAGAIN` when
the queue is full (there is no blocking wait). `msgrcv` selects type 0 (first),
a positive exact type, or a negative type (lowest type at or below the absolute
value), supports `IPC_NOWAIT` and `MSG_NOERROR`, and returns `-ENOMSG` for an
empty non-waiting queue or `-E2BIG` when the destination is too small without
`MSG_NOERROR`. `msgctl` implements `IPC_STAT` and `IPC_RMID`; other commands
return `-EINVAL`. Destroying an IPC namespace removes its queues and increments
`ipc_stats.namespace_removes`.

The ABI is SysV-shaped, not Linux-compatible: the descriptor is 24 bytes, the
message is an 8-byte type plus 256 text bytes, and there is no `msqid64_ds`,
`IPC_SET`, `MSG_COPY`, semaphore set, or shared-memory segment.

### Syscall and process integration

M13 extends the table to 52 entries. The new calls are:

```text
38 unshare       39 sethostname   40 gethostname   41 setdomainname
42 getdomainname 43 getuid        44 getgid        45 setuid
46 setgid        47 getppid       48 nsgetid       49 msgget
50 msgsnd        51 msgrcv        52 msgctl
```

M14 extends it to 54 entries:

```text
53 schedset      54 schedget
```

M15 extends it to 56 entries:

```text
55 tracectl      56 traceread
```

M16 extends it to 63 entries:

```text
57 container_create 58 container_enter 59 container_info 60 container_limits
61 container_destroy 62 seccomp       63 capget
```

M17 extends it to 65 entries:

```text
64 chroot          65 container_rootfs
```

M20 extends it to 69 entries:

```text
66 audit_info      67 audit_read    68 lockdown_get   69 lockdown_set
```

M21 extends it to 70 entries:

```text
70 audit_sync
```

M22 extends it to 71 entries:

```text
71 audit_stream
```

M25 through M41 add no syscall, so the table remains 71 entries through M41.
M42 extends it to 73 entries:

```text
72 spec_info      73 spec_control
```

M43 adds no syscall. M44 extends the table to 75 entries:

```text
74 attest_quote   75 attest_log
```

M45 extends the table to 76 entries:

```text
76 revocation_apply
```

M46 adds no syscall. M47 extends the table to 77 entries:

```text
77 execve
```

M48 extends the table to 82 entries:

```text
78 sigaction
79 sigprocmask
80 sigpending
81 kill
82 sigreturn
```

M49 extends the table to 85 entries:

```text
83 clone
84 futex
85 set_tid_address
```

`syscall_count()` returns `UAPI_SYSCALL_MAX` (85), and
`UAPI_SYSCALL_M49_MAX` equals it. `UAPI_SYSCALL_M48_MAX` stays pinned at 82,
`UAPI_SYSCALL_M47_MAX` at 77,
`UAPI_SYSCALL_M45_MAX` and `UAPI_SYSCALL_M46_MAX` at 76,
`UAPI_SYSCALL_M44_MAX` at 75, and
`UAPI_SYSCALL_M42_MAX`/`UAPI_SYSCALL_M43_MAX` at 73. Every number 1..85 is
valid. M50 keeps the table and every bound unchanged; it adds no syscall and
defines only the `MS_RDONLY`, `MS_BIND`, and `MS_REC` mount-flag semantics
used by calls 27 and 28. M51 also keeps the table at 85 and adds no syscall;
its new affinity and `_PRT` APIs are kernel-internal and the test-only report
hook is not user-visible. The
M24–M41
historical maximums stay pinned to `UAPI_SYSCALL_M22_MAX` (71) so the retained
prefix tests keep checking the frozen contract, and the M13, M14, M15, M16,
M17, M20, and M21 maximums remain frozen at `msgctl` (52), `schedget` (54),
`traceread` (56), `capget` (63), `container_rootfs` (65), `lockdown_set`
(69), and `audit_sync` (70) for the older table tests. The
syscall layer stores the current process's namespace
proxy with the process, resolves credentials through the user namespace, and
counts each new operation in `struct ns_stats` and `struct ipc_stats`.
`ns_init()` runs before VFS and network initialization, and `ipc_report()`
prints the queue counters in the boot report. The release banner includes
`user/mount/PID/network/UTS/IPC namespaces active`.

`schedset(nice, slice_ns)` is self-only. It validates nice −20..19 and slice
1–100 ms, calls `sched_set_thread_parameters()` on the caller's scheduler
thread, and returns 0. `schedget(struct uapi_sched_info *)` copies the caller's
thread ID, pid, nice, weight, CPU, state, queued/running flags, slice fields,
virtual runtime, deadline, ticks, and switches through the checked user-copy
path; a null or unmapped pointer returns `-EFAULT`. Both calls increment
`schedset`/`schedget` counters in the syscall statistics. The `uapi_sched_info`
record is 80 bytes and `UAPI_SCHED_SLICE_MIN_NS`/`MAX_NS` publish the 1–100 ms
range.

`tracectl(command, argument)` (55) implements `ENABLE`, `DISABLE`, `CLEAR`, and
`STATS`. `STATS` copies a `struct uapi_trace_stats` through the checked
user-copy path; a null or unmapped pointer returns `-EFAULT`, and an unknown
command returns `-EINVAL`. `traceread(records, capacity)` (56) copies the
oldest-first retained per-CPU rings into a user array, capped at 256 records;
capacity 0 returns 0 and a null or unmapped buffer returns `-EFAULT`. Every
call increments the `tracectls`/`tracereads` counters in the syscall
statistics. The tracing ABI lives in `uapi/trace.h`.

The ring-3 `m13test.elf` program is installed as the eleventh Limine module,
`m14test.elf` as the twelfth, `m15test.elf` as the thirteenth, `m16test.elf`
as the fourteenth, and `m17test.elf` as the fifteenth. `m13test` checks the
initial IDs, does a
private-queue round trip, rejects invalid unshare flags, unshares each type in
turn, maps uid/gid, sets a private UTS name, proves cross-IPC-namespace queue
rejection, unshares the PID namespace, forks a child that observes PID 1 and
PPID 0, waits for status 7, and exits 0. `m14test` checks `schedset`/`schedget`
round trips, invalid nice/slice values, null and unmapped pointers, tick
monotonicity, fork inheritance, and the initial nice/slice, then exits 0.
`m15test` checks its retained USER_START record, controls, invalid
commands/pointers, bounded reads, overwrite during 100 `getpid` calls, clears
mid-run, re-enables, forks a child that exits 7, reaps it, verifies the
post-clear USER/SYSCALL counters and a retained syscall record, and exits 0.
`m16test` creates containers, enters one, checks the private root and `..`
clamp, rejects an invalid capability request, installs a narrowing seccomp
mask, verifies memory/I/O/PID limits through forked children, destroys every
container it created, and ends by exceeding its CPU quota (status 137).
`m17test` creates a container, seeds its private rootfs from a newc image, reads
a file through the private tree, chroots into directories (including a
subdirectory), verifies that a forked child inherits the same anchor, checks
denial paths, and exits 0.

## Virtualization

`kernel/arch/x86_64/vmx.c` implements the M18 Intel VT-x backend and
`include/kernel/vmx.h` publishes the capability, statistics, guest-kind, and
exit-reason API. Detection reads CPUID leaf 1 ECX bit 5, the locked and
VMXON-outside-SMX bits of `IA32_FEATURE_CONTROL`, the VMCS revision in the low
31 bits of `IA32_VMX_BASIC`, the CR0/CR4 fixed masks, the primary and secondary
capability MSRs, the EPT capability MSR, and the entry/exit capability MSRs.
The supported predicate requires locked VMXON outside SMX, 4-level EPT with
write-back memory, unrestricted guest, HLT exiting, and EFER load on entry and
exit. The published `struct vmx_capabilities` records the revision, the
capability bits used by the tests, and the raw EPT capability value; the fixed
masks are cached in the backend. Unsupported hardware leaves a clean zeroed
capability set and `vmx_available()` false.

`vmx_enable()` saves the caller's CR0 and CR4, applies the fixed-bit masks,
sets CR4.VMXE, allocates and zeroes one 4 KiB frame, writes the VMCS revision at
offset 0, and executes VMXON with the frame's physical address. It is
idempotent while enabled. `vmx_disable()` executes VMXOFF, frees the frame,
clears the execution state, and restores the saved CR0/CR4; it is idempotent
while disabled. Unsupported hardware leaves both control registers untouched.
`vmx_enabled()` reports the cached state, and the statistics block counts
VMXON/VMXOFF, launches, exits, HLT exits, EPT violations, VMCALL exits, and
instruction failures.

Each `vmx_run_guest()` is a self-contained ownership transaction. A 16-entry
tracker allocates 13 zeroed 4 KiB frames: the VMCS, four EPT tables, four guest
page tables, guest code, guest stack, and two spare pages. The VMCS is loaded
with VMclear/VMptrld, the CPU's revision, and the required controls: HLT exiting
and activate-secondary for primary, EPT and unrestricted guest for secondary,
64-bit host address space and load-EFER for exit, and IA-32e guest and
load-EFER for entry. The exception bitmap, MSR load/store lists, and I/O
bitmap are zero. Guest state uses flat identity selectors, a busy 64-bit TSS
descriptor for TR, CR0/CR4 adjusted through the fixed masks, CR3 pointing at
the guest PML4, EFER `LME|LMA`, RIP 0, RSP `0x1FF0`, and RFLAGS 2. Host state
captures the current CR0/CR3/CR4, GDTR/IDTR, TR, syscall MSRs, FS/GS bases, and
EFER; ES/DS are forced to the kernel data selector and FS/GS selectors to 0 so
a syscall entry's ring-3 selectors cannot fail VM entry. The trampoline writes
host RSP and the after-launch RIP, clears CF, executes VMLAUNCH, and records the
exit reason, qualification, guest physical address, instruction error, and
post-launch RFLAGS. C distinguishes VMfailValid, VMfailInvalid, and a real
exit, and interrupts remain disabled across the traversal until the caller's
original state is restored.

Guest paging identity-maps linear `0x0000`, `0x1000`, and `0x100000` through
the guest page tables at guest physical `0x2000`–`0x5000`. The EPT is a
four-level write-back hierarchy with EPTP flags `0x1e` and eight identity 4 KiB
leaves with read/write/execute permissions over guest physical
`0x0000`–`0x7fff`; guest physical `0x100000` is deliberately absent. The three
guests live in `kernel/arch/x86_64/vmx_guest.asm` as position-independent
copies installed at guest physical page 0. They write marker `0x4d31384d` and a
version at `0x110`/`0x114`, then execute HLT (exit 12), read linear `0x100000`
(EPT violation, exit 48, qualification bit 0 set, bit 2 clear), or VMCALL
(exit 18). Unknown guest kinds and NULL results return `-EINVAL`; unsupported
hardware returns `-ENODEV`; re-entry while a run is active returns `-EBUSY`;
VM-instruction failure returns `-EIO`; and frame exhaustion returns `-ENOMEM`.

Every run releases every tracked frame on success and failure and disables VMX
unless the caller had already enabled it, restoring the saved CR0/CR4. The
`vmx.guest_reclaim` test proves that the PMM free and allocated frame counts
are unchanged across a run. The backend is single-vCPU, single-VMCS, and
single-guest: there is no vCPU scheduling or migration, nested VMX, VMCS
shadowing, posted interrupts, APIC virtualization, VMX-preemption timer, MSR or
I/O bitmap, EPT accessed/dirty tracking, EPT large page, device model, guest
firmware/OS boot, or passthrough. VMX execution is claimed only under QEMU KVM
with `-cpu host`; QEMU TCG does not expose VMX, so the TCG matrix exercises the
detection and `-ENODEV` paths rather than guest entry.

## Live patching, audit, lockdown, and hardening

`kernel/livepatch.c` and `include/kernel/livepatch.h` implement the M19 live
patch registry. `LIVEPATCH_MAX_SITES` is 4, names are capped at 31 characters,
and a patch site must be a kernel text function entry whose first
`LIVEPATCH_PATCH_SIZE` bytes are the architectural five-byte NOP
`0f 1f 44 00 00`. `livepatch_register()` rejects NULL or empty names, a target
or replacement outside `[__text_start, __text_end)`, a target that straddles a
page, a replacement too far for a signed 32-bit relative displacement, and a
duplicate target; it captures the original sled and emits
`AUDIT_TYPE_LIVEPATCH_REGISTER`. Registration and the two transitions share one
IRQ-safe spinlock.

`livepatch_apply()` re-reads the original bytes, computes the `E9 <rel32>`
encoding, quiesces every online peer through `smp_call_async()` +
`smp_call_wait()`, writes through the HHDM alias of the target's physical page,
executes `cpuid` to serialize instruction fetch, re-reads the text mapping, and
restores the sled if verification fails. `livepatch_rollback()` verifies the
installed JMP before restoring the sled. Text mappings stay RX because the write
uses the separate physical alias, not the executable mapping. Statistics count
registrations, applies, rollbacks, failures, denials, quiesce calls, quiesced
CPUs, registered sites, and applied sites. The implementation patches only
online CPUs, has no patch module, no general instruction relocation, no
per-task/thread consistency protocol, no `stop_machine` semantics, and no
unwinder/ORC metadata update.

`kernel/audit.c` and `include/kernel/audit.h` keep a fixed
`AUDIT_RING_CAPACITY = 32` overwrite ring. Each record carries a monotonically
assigned 64-bit sequence, a timer-tick timestamp, a type, a status, a subject,
and a detail value. `audit_init()` clears the ring, records the capacity, and
emits a boot record. `audit_emit()` is IRQ-safe and never allocates or fails;
the oldest record is overwritten when the ring is full. `audit_read()` rejects
sequence 0, future sequences, sequences already overwritten, slot mismatches,
and NULL output, and `audit_report()` prints capacity, the latest sequence, and
the overwrite count. Event types cover boot, live-patch register/apply/rollback/
denial, lockdown set/denial/privilege, module load/denial, and self-test. M20
adds the `audit_info`/`audit_read` syscalls, which require the initial user
namespace plus `CAP_SYS_ADMIN` and copy through the checked user path. A reader
that falls behind by 32 records observes gaps as 0 results. M21 adds a persistent
log at `/mnt/audit.log`: a 40-byte little-endian header
(`KAUDIT10` magic, version 1, entry size 48, per-boot id, record count,
reserved) followed by 48-byte entries (boot id, sequence, timestamp, type,
status, subject, detail). `audit_persist_sync()` validates or initializes the
header, appends only records
newer than the last successful sync, rewrites the header, and calls
`vfs_fsync`. The sync is idempotent; overwritten ring records advance
`dropped`; a failed append or final header write advances `errors` and leaves
`last_sequence` unchanged so a later sync retries. The format bound is 65,536
records, but the effective per-file capacity is the 524,288-byte VFS limit
(about 10,921 entries); a full file returns `-EIO`.

M22 bounds and streams that log. Before an append that would push the active
file past `AUDIT_LOG_ROTATE_BYTES` (16,384), `audit_rotate()` retires
generation `.3` (its header record count is added to `retired`), renames
`.2`→`.3`, `.1`→`.2`, and the active file→`.1`, and the sync recreates the
active file with the same boot id and `records=0`. `AUDIT_LOG_GENERATIONS` is
3, so the chain is at most four files and a 32-entry ring window (1,536 bytes)
fits in one generation. `audit_next_boot_id()` scans the active file and all
generations on the first sync of an epoch, takes the maximum valid header boot
id, and returns that plus one (or 1 when none is valid); the id is cached until
`audit_persist_reset()`, and every appended entry records the producing boot.
`audit_persist_set_path()` requires `strlen(path) + 3 <=
AUDIT_PERSIST_PATH_MAX` (128) so the highest suffix fits and otherwise returns
`-ENAMETOOLONG`. `audit_persist_stream(index, entry)` walks the retained chain
oldest-first (`.3`, `.2`, `.1`, active), skipping missing files, and returns 1
with the entry, 0 past the retained end, `-EINVAL` for NULL internal pointers,
`-ENODEV` without VFS, `-EBUSY` when sync or another stream holds the shared
guard, and `-EIO` for a short/invalid header or malformed entry. Sync and
stream therefore never share a half-written header. A rotation or append
failure is counted in `errors` and retried from the unchanged
`last_sequence`, but the chain is not rolled back or repaired, so a failure in
the middle of the rename sequence can leave a partially rotated set. There is
no time-based or configurable rotation, compression, archival sink, external
shipping, integrity chaining/signatures, secure deletion, repair pass,
filtering, rate limiting, subscription, per-container view, or syscall-wide
auditing. `UAPI_SYS_AUDIT_SYNC` (70) exposes the flush and
`UAPI_SYS_AUDIT_STREAM` (71) exposes one indexed entry including its boot id,
both under the initial user namespace plus `CAP_SYS_ADMIN`. The stream denial
advances the audit-denial counter, a bad output pointer returns `-EFAULT`, and
every call advances the stream counter.

`kernel/lockdown.c` and `include/kernel/lockdown.h` implement a monotonic
policy: `LOCKDOWN_NONE` < `LOCKDOWN_INTEGRITY` < `LOCKDOWN_CONFIDENTIALITY`.
`lockdown_set()` accepts a higher level, treats a same-level set as a silent
no-op, rejects a downgrade with `-EPERM` plus an audit denial, and rejects values
above CONFIDENTIALITY with `-EINVAL`. The level is stored with release/acquire
atomics and never decreases. Module loading is denied at INTEGRITY, so
`kmod_load()` and `kmod_load_boot()` return `-EPERM` and emit `MODULE_DENIED`;
live-patch apply is denied at CONFIDENTIALITY and emits `LIVEPATCH_DENIED`.
Successful module loads and patch transitions are also audited. M20 adds the
public `lockdown_get` syscall and the initial-namespace/`CAP_SYS_ADMIN`
`lockdown_set` syscall; rejected privileged writes emit
`AUDIT_TYPE_LOCKDOWN_PRIVILEGE`. M21 adds `lockdown_parse_boot()` and
`lockdown_apply_boot()`: the command line is scanned for
whitespace-separated `lockdown=none|integrity|confidentiality` (or `0|1|2`)
tokens, the maximum valid request wins, invalid values return `-EINVAL`
without touching policy, and the single application happens after
`lockdown_init()` and before `kmod_load_boot()`. A successful application
emits `AUDIT_TYPE_LOCKDOWN_BOOT` (23); a downgrade is rejected with `-EPERM`.
The policy still has no sysctl or file interface, no runtime re-parse, no
signed policy, and no enforcement points beyond module load and patch apply.
`container_syscall_allowed()` now treats syscall numbers at or
above 64 as denied when a seccomp filter is active, so the M20–M32 ABI
additions cannot bypass the two-word mask; an unfiltered process still reaches
every call, and the install interface is unchanged.

Hardening in M19 is a self-test over mechanisms that predate it. The
`hardening.image_policy` test sweeps every 4 KiB image page and requires text to
be present/supervisor/RX, rodata to be present/supervisor/R/NX, and data/bss to
be present/supervisor/RW/NX. It checks the 38 known guard pages (the 64 KiB
main stack, five stacks for each of eight CPUs, and 32 scheduler thread stacks)
are unmapped, verifies CR0.WP and NX/SMEP/SMAP, and uses the exception-probe
machinery to prove that a text write faults with present/write/supervisor and a
rodata execute faults with present/instruction. M23 adds a global compiler
stack guard, M24 extends it to TLS `%fs:0x28` per-CPU/per-task guards,
userland instrumentation, and an exercised module canary, M25 adds
mandatory RSA-2048/SHA-256 module signatures with pre-parse loader enforcement,
M26 adds kernel-image KASLR through Limine relocation of the PIE image,
M27 adds KPTI, M28 adds dual-feature-gated PCID tagging, M29 adds
supervisor CET-IBT and per-process user CET shadow stacks, M30 adds
ring-3 TLS guard rotation with thread seed/retire, M31 adds the volatile
module-signing keyring with provisioning, rotation, and permanent per-boot
revocation, and M32 adds retpoline plus the CPUID/MSR-gated speculation
controls; this M19
self-test
still does not cover CFI beyond ENDBR,
per-thread userland canaries or a user TLS ABI, stack-clash protection,
secure/measured boot, persistent module keys or
certificate chains, KASLR entropy or physical/userland
randomization, microcode loading,
AMD-specific alternatives, per-thread STIBP, heterogeneous per-CPU
speculation detection, or an attack-resistance proof. RSB filling and BHI
policy arrive in M40, M41 adds the bounded userspace Spectre-v1/v2 regression
harness, and M42 adds the status/control ABI with per-process SSBD policy and
scheduler apply/restore; M33–M38 add typed CFI, Secure Boot, measured boot,
certificate chains and the persistent key store, instrumentation coverage, and
the side-channel suite, M43 adds the TPM-sealed key store, and M44 adds
nonce-bound TPM quotes with event-log retrieval. Hardware-verified
CET execution is also absent on the recording host.

## Subsystems

### Serial and logging

`kernel/arch/x86_64/serial.c` initializes COM1 to 115200 8N1 with FIFOs and
polling transmit. `kernel/debug/log.c` prepends `[DEBUG]`, `[INFO]`, `[WARN]`,
`[ERROR]`, or `[FATAL]`, formats into a 1 KiB buffer, and emits CRLF.
`kernel/debug/console.c` sends every write to serial first and mirrors it to the
framebuffer when the framebuffer console is ready. From M4 onward a global
spinlock with interrupt disabling serializes whole writes, so messages from
different CPUs are not character-interleaved; panic output bypasses the lock.
Before framebuffer initialization, output is serial-only. The serial driver has
no interrupt or input path.

### Formatter and strings

`kernel/lib/printf.c` is a freestanding formatter shared by logging, panic,
exception reports, and tests. It supports the conversions and flags listed in
`KERNEL_STATUS.md`. `kvsnprintf`/`ksnprintf` follow C truncation semantics: at
most `size - 1` characters are written, the result is NUL-terminated when
`size > 0`, and the return value is the length the full output would have
required.

`kernel/lib/string.c` supplies the memory and string routines the kernel uses.
No host `libc` or `libgcc` is linked.

### CPU identification and controls

`kernel/arch/x86_64/cpu.c` executes CPUID leaves 0 and 1, leaf 7 when
available, `0x80000000`, `0x80000001`, and leaves `0x80000002`–`0x80000004` for
the brand string. Extended family/model fields are decoded with the standard
Intel/AMD rules. The brand string is copied with `memcpy` to avoid unaligned
32-bit stores.

The detected state covers vendor/brand/family/model/stepping, MSR, TSC, PSE,
PGE, PCID, INVPCID, FSGSBASE, APIC, x2APIC, NX, SMEP, SMAP, LA57, RDTSCP, and
TSC-deadline support. MSR helpers use `rdmsr`/`wrmsr`; control-register and
`rflags` accessors are inline assembly.

`cpu_apply_controls()`:

- sets `EFER.NXE` when CPUID reports NX;
- sets `CR0.WP` unconditionally;
- sets `CR4.PGE`, `CR4.SMEP`, and `CR4.SMAP` when the corresponding CPUID bit is
  reported;
- reads everything back and panics if a requested control did not stick.

`cpu.controls` repeats the readback in the test suite. `cpu.msr` saves,
writes, verifies, and restores `MSR_IA32_LSTAR`.

NX is enabled at the CPU level, and M3–M10 retain the kernel-owned page tables
that apply W^X/NX policy to the kernel image (see
[Kernel page tables](#kernel-page-tables)). SMEP/SMAP are enabled when
available. M5 added user mappings, M6 gives each process its own user page
tables, and M7 routes filesystem syscalls through the same checked copy
helpers rather than raw dereferences.

### GDT, TSS, and IST stacks

`kernel/arch/x86_64/gdt.c` installs seven GDT entries:

| Index | Selector | Descriptor | DPL | Notes |
| ---: | ---: | --- | ---: | --- |
| 0 | — | Null | — | All zero |
| 1 | `0x08` | Kernel code | 0 | Long mode, access `0x9A` |
| 2 | `0x10` | Kernel data | 0 | Access `0x92` |
| 3 | `0x18` | User data | 3 | Access `0xF2` |
| 4 | `0x20` | User code | 3 | Long mode, access `0xFA` |
| 5–6 | `0x28` | 64-bit TSS | 0 | Two-slot descriptor, access `0x89` |

The 104-byte TSS has `rsp0` set to that CPU's kernel stack top, IST1/IST2/IST3
set to the tops of its separate double-fault, NMI, and machine-check stacks,
and `iomap_base` set past the end of the TSS. Installation uses `lgdt`, a far
return to reload CS, explicit reloads of DS/ES/FS/GS/SS, and `ltr`. M4 runs this
path once per CPU, and each CPU's `struct percpu` contains its own GDT entries,
GDT pointer, TSS, and IST stacks.

Immediately after installation, `KASSERT` checks the live CS, SS, and task
register. `arch.gdt` validates the SGDT pointer, descriptor configuration bits,
selectors, task register, `rsp0`, all three IST pointers, their alignment,
their distinctness, and that IST1 lies inside the kernel image.

The CPU owns the accessed bit on loaded segment descriptors and the busy bit on
the loaded TSS. The test masks those hardware-updated bits when checking the
configured attributes, then checks the live selectors and task register
separately. The user code/data descriptors are used by the M5–M12 ring-3
transition; the TSS `rsp0` remains the kernel-stack target for CPL3 traps.

### IDT, exception stubs, and dispatch

`kernel/arch/x86_64/idt.c` installs 256 interrupt-gate descriptors. Vectors 0–31
use the architectural error-code convention:

- vectors 8, 10, 11, 12, 13, 14, 17, 21, 29, and 30 receive a CPU-pushed error
  code and must not get a synthetic zero;
- every other vector gets a synthetic zero so all entries share one frame
  layout.

`kernel/arch/x86_64/segments.asm` defines one stub per vector. The stubs push
the vector (and, for no-error vectors, a zero), then jump to a common path that
saves fifteen general-purpose registers, aligns the stack, calls
`exception_dispatch()`, restores the registers, discards the vector/error
words, and executes `iretq`.

The C-visible `struct exception_frame` is 22 words: fifteen saved GPRs, vector,
error code, RIP, CS, RFLAGS, RSP, SS. Static assertions cover the size and the
vector/RIP offsets. For a same-privilege non-IST exception the CPU pushes only
RIP/CS/RFLAGS; the RSP/SS slots are then live caller stack words, which is why
dispatch uses a separate reporting copy (below).

Gates are `0x8E` (present, DPL0, 64-bit interrupt gate) except `int3` (3) and
overflow (4), which are `0xEE` DPL3 gates. Double fault, NMI, and machine check
are wired to IST1, IST2, and IST3 respectively. All 256 gates are interrupt
gates, so IF is cleared on entry and external handlers do not nest.

`exception_dispatch()` treats vectors 0–31 as CPU exceptions and vectors 32–255
as external interrupts. The external range is routed to `irq_dispatch()` (see
[IRQ dispatch](#irq-dispatch)); the exception probe and panic paths do not see
external vectors. Vector `0xFF` is the LAPIC spurious vector and is not given an
EOI. Every other external dispatch ends with a LAPIC EOI.

### Exception reporting and test probes

`exception_dispatch()` treats a nested exception or an exception during a panic
as fatal and enters a dedicated emergency halt path instead of recursing. It
also refuses to probe NMI, double fault, or machine check.

The CPU pushes SS:RSP only when an exception changes privilege or switches to
an IST stack. For a ring-0 exception on the current stack those frame slots are
caller stack words, not a hardware frame. `exception_normalize_frame()` copies
the frame and, for a ring-0 non-IST exception, sets the copy's RSP to the
address of the frame's saved RSP slot and its SS to the live SS. That address is
the interrupted RSP, because the three hardware-pushed words sit immediately
below the slot. The original frame is left untouched for `iretq`; overwriting
it would corrupt the caller stack. `exc.breakpoint` asserts that the recorded
RSP lies inside `[kernel_stack_bottom, kernel_stack_top)` and that the recorded
SS is the kernel data selector.

Unhandled exceptions go to `kpanic_exception()`, which prints the fatal vector,
error code, RIP, CS/RFLAGS/RSP/SS, control registers, page-fault decode,
general-purpose registers, and a stack trace before halting.

The self-tests use a test-only probe mechanism. `exception_probe_arm()` records
the expected vector; the faulting helper executes a real `int3`, `ud2`, bad
segment load, or unmapped read through the real IDT entry. The handler records
the normalized frame, prints an `[EXC] probe` report, and redirects the saved
RIP to `exc_probe_resume`. The stub returns to the C caller without the kernel
having to decode instruction lengths. A mismatched vector is fatal. The probe
path is not a general fault-recovery or signal mechanism.

Page-fault decoding covers present, write, user, reserved-bit, instruction
fetch, protection-key, shadow-stack, and SGX bits. `page_fault_format()` renders
the same bits for probe and panic reports.

### PIC

The two 8259 PICs are remapped from the legacy vectors to `0x20`/`0x28`,
configured for cascade and 8086 mode, and then fully masked. `arch.pic` reads
back `0xFFFF` from both mask registers.

M4 onward retains the remap-and-mask state but enables the per-CPU LAPIC
timers and the IPI vectors. The PIC remains fully masked, so it cannot deliver
an interrupt. `sti` is executed only when the timer tests or the scheduler need
interrupts, and in the release scheduler/init/idle path after the timers have
been calibrated and started.

### ACPI discovery

`kernel/acpi.c` validates the RSDP response captured by the boot snapshot. It
checks the signature, the 20-byte v1 checksum, and, for revision 2 or later, the
36-byte minimum length, the declared length (20–4096 bytes), and the extended
checksum. It then follows XSDT when the RSDP is revision 2+ and the XSDT address
is nonzero; otherwise it follows RSDT.

The root table must have the expected `RSDT`/`XSDT` signature, a valid standard
checksum, an entry-aligned length, no more than 32 entries, and every entry
below 4 GiB. Zero entries are skipped. Each table header is validated for
signature, length (at least 36 bytes, at most 1 MiB), and checksum before it is
retained. A table that fails validation is counted invalid and does not become
usable. Exactly one FADT (`FACP`) and one MADT (`APIC`) are required; at most one
HPET is allowed. A missing, duplicated, or unparsable critical table fails ACPI
initialization.

FADT parsing requires at least `0x50` bytes and a usable PM timer port, using
the extended address when the legacy field is zero. The timer is 24-bit or
32-bit according to the FADT flags. MADT parsing accepts processor LAPIC
(type 0), I/O APIC (type 1), interrupt source override (type 2), NMI source
(type 4), LAPIC address override (type 5), and x2APIC (type 9) records. Every
record is bounds-checked; LAPIC and I/O APIC addresses must be aligned, and
multiple LAPIC address overrides are rejected. The parser retains up to eight
LAPICs, four I/O APICs, sixteen interrupt overrides, and four NMI sources.

HPET parsing requires a system-memory address below 4 GiB, 4 KiB alignment,
and a body of at least 56 bytes, and records the block ID, address, timer
count, minimum tick, and page-protection field. Tables are read through the HHDM
and remain mapped for the kernel lifetime. There is no ACPI table copy, AML
interpreter, MCFG/SRAT/other consumer, hotplug handling, or table unmap.

### LAPIC, I/O APIC, HPET, and MMIO

`kernel/arch/x86_64/apic.c` maps three 4 KiB pages at the fixed window
`0xffffe00000000000`: LAPIC at offset 0, I/O APIC at `+0x1000`, and HPET at
`+0x2000`. The leaves are writable, supervisor-only, NX, global, and
cache-disabled (`PAGE_PCD | PAGE_PWT`). There is no general `ioremap`.

LAPIC setup reads `IA32_APIC_BASE`, rejects firmware-left-enabled x2APIC, writes
the ACPI/current base with the enable bit, verifies the enable bit, and maps the
page. It records the LAPIC ID and version, compares the ID with the CPUID APIC
ID (recording a warning on a mismatch; the test requires agreement), masks the
timer, thermal, performance, LINT0, LINT1, and error LVTs, clears TPR, writes
the spurious-vector register as `0xFF | (1 << 8)` to enable the APIC, and clears
ESR with the required two reads.

M3–M6 require exactly one I/O APIC; a MADT describing any other count
fails initialization rather than leaving an unexamined controller. The driver
maps the controller, validates a nonzero version and a maximum redirection not
above `0x77`, masks every redirection register, and reads each one back to prove
the mask stuck. No redirection is ever routed or unmasked.

HPET setup validates a nonzero revision, at least one timer, a 32- or 64-bit
counter encoding, and a nonzero femtosecond period. It enables the main counter
if firmware left it stopped, reads the configuration back, and reads the
main-counter register once; the `apic.hpet` test later confirms the counter
advances. The HPET is not used as the clock source.

### IRQ dispatch

`kernel/irq.c` owns a 256-entry handler table and counters for dispatched,
handled, unhandled, EOI, and spurious events. Vectors 32–254 are registrable.
Registration rejects NULL handlers, out-of-range vectors, and duplicate
vectors; unregister requires the exact registered function. The table is
installed and cleared with compare-exchange atomics, so IPI registration and
dispatch can coexist with other CPUs online.

`exception_dispatch()` routes every vector ≥ 32 to `irq_dispatch()`. The
spurious vector increments `spurious` and returns without EOI. A registered
handler increments `handled` and runs; an unregistered vector increments
`unhandled`. Every other dispatch sends the LAPIC EOI and increments `eoi`
before it calls the handler, so a handler that context-switches cannot leave
the vector in service on the old thread's stack. After the handler,
`exception_dispatch()` decrements the per-CPU exception nesting depth, and the
scheduler may switch at IRQ exit through `sched_irq_exit()`. Handlers receive
the vector and the saved frame. M51 adds bounded legacy-GSI and MSI/MSI-X
affinity (`irq_set_affinity()`/`irq_set_msi_affinity()`), recording the
selected CPU mask and programming the lowest online CPU; MSI-X affinity is a
device-level update of every table entry, not independent per-entry control.
There is no deferred bottom half, IRQ threading, automatic balancing, or
interrupt-safe allocator.

### Timer and monotonic clock

`kernel/arch/x86_64/timer.c` calibrates the LAPIC timer over 50 ms against the
ACPI PM timer at 3,579,545 Hz. A TSC-frequency calibration path exists, but ACPI
discovery currently rejects a FADT without a usable PM timer, so the boot path
and every recorded test use the PM timer. Calibration programs divide-by-16 and
a one-shot `0xFFFFFFFF` count while the LVT timer is masked, measures the
elapsed LAPIC and reference ticks, derives the LAPIC frequency with rounding,
and computes a 100 Hz period. Accepted frequencies are 100 kHz–1 GHz; zero
counts, overflow, and out-of-range results fail initialization.

The calibrated timer is then programmed in periodic mode but left masked, so
boot-time tests and CPU fault probes cannot take an asynchronous interrupt.
`timer_start()` clears and reloads the counter, unmasks the LVT timer with the
periodic bit, and marks the timer started. M5–M14 inherit the per-CPU timer
startup through `timer_start_ap()`. The release build starts the BSP timer,
adopts the BSP boot context, starts every AP timer as the AP enters the
scheduler, executes `sti`, starts the separate ring-3 init process, waits for
it to exit with status 0, prints `M32 boot complete; KASLR-relocated PIE
kernel active; kernel page-table isolation active; PCID/INVPCID tagging active
where supported; supervisor CET-IBT and user CET shadow stacks active where
supported; ring-3 init exited
status=0; user/mount/PID/network/UTS/IPC namespaces active; VFS/KFS active;
PCI/drivers active; IOMMU/hotplug/AER active; Ethernet/IP/TCP/UDP/DHCP/DNS/socket
stack active; loadable modules active; EEVDF scheduler active on 4 CPUs;
container core ready; per-process chroot and container rootfs seeding active;
VMX/EPT virtualization initialized; audit/lockdown policy active; user-visible
audit/lockdown ABI active; boot lockdown parameters and persistent audit log
active; log rotation and streaming active; TLS stack canaries with
per-CPU/per-thread guards, per-transition rotation, and userland instrumentation
active; RSA-2048/SHA-256
module signatures enforced; live
patching ready; tracing ready, idling`, and idles
in the per-CPU idle threads. The self-test build starts the BSP timer for the M3
timer tests and the full per-CPU timer set when `sched.init` starts the
scheduler; interrupts are disabled again around tests that do not need them.

`timer_ticks()` returns the calling CPU's 64-bit count of 10 ms periods;
`timer_cpu_ticks(cpu)` reads another CPU's count. The BSP's count also advances
the global monotonic clock, so `clock_monotonic_ns()` returns
`bsp_ticks * 10,000,000`. There is no wall clock, RTC, TSC clocksource,
one-shot/deadline mode, high-resolution timer, NTP-style adjustment, or
deadline scheduling. The HPET is initialized but never read by the clock.

### SMP, per-CPU state, and IPIs

`kernel/boot.c` requests the Limine MP response with
`LIMINE_MP_REQUEST_X86_64_X2APIC` omitted, so the bootloader uses xAPIC. The
snapshot validates that the CPU count is between 1 and `KERNEL_MAX_CPUS` = 8,
every record is non-NULL, xAPIC IDs fit in 8 bits, no LAPIC ID is duplicated,
and the BSP's LAPIC ID is present. It retains kernel copies of the CPU records
but deliberately keeps the live Limine records until `boot_mp_detach()`, because
the AP trampoline needs them. `boot_mp_detach()` runs only after every AP is
online and executing on kernel state, before PMM reclamation.

`kernel/percpu.c` owns a static, page-aligned array of eight `struct percpu`
objects. The first field is `self`; `cpu_write_msr(MSR_IA32_GS_BASE, ...)`
points `%gs` at the current object, and `percpu_current()` reads `%gs:0`. Each
object holds the CPU index, LAPIC ID/version, online/timer flags, kernel stack
top, exception nesting depth, timer and IPI counters, a private GDT and TSS,
and the boot, idle, double-fault, NMI, and machine-check stacks with their guard
pages. `gdt_init()` installs the BSP's GDT/TSS; `gdt_init_ap()` does the same on
an AP; both reload segments and restore `%gs` afterward. `percpu_unmap_guards()`
removes every stack guard page from the kernel page tables.

`kernel/smp.c:smp_init()` validates the MP response against the detected local
APIC, registers the four IPI vectors, and releases each non-BSP CPU through
`boot_mp_release_cpu()` with an `ap_bootstrap` block containing the kernel
stack top, kernel CR3, CPU index, and LAPIC ID. `ap_entry` loads CR3 and RSP,
calls `ap_main`, and never returns to Limine. `ap_main` initializes per-CPU
state, GDT/TSS/IST, IDT, CPU controls, and the local APIC, marks the CPU online,
and parks in `hlt` until `smp_scheduler_ready` is published; it then enters
`sched_ap_enter()`. Startup waits up to five seconds for every CPU to report
online and fails the boot if one is missing.

The four IPI vectors are fixed: reschedule `0xE0`, TLB `0xE1`, call `0xE2`, and
ping `0xE3`. `apic_send_ipi()` and `apic_send_ipi_all_but_self()` program the
per-CPU ICR under `ipi_lock` with interrupts disabled, because the ICR is a
single register pair and a preemption between the high and low writes would
corrupt the command. The ping handler increments `ipi_count`; the reschedule
handler sets `need_resched`; the TLB handler flushes the local TLB and increments
`tlb_acknowledgements`; the call handler runs the function from that CPU's
single call slot in interrupt context, then publishes `done` and clears
`pending`.

`smp_tlb_shootdown()` broadcasts to all other online CPUs, waits for
`online - 1` acknowledgements under a five-second deadline, and panics on
timeout or send failure. `paging_map_page()`, `paging_unmap_page()`, and
`paging_protect_page()` flush the caller's TLB and invoke the shootdown, so a
remote CPU cannot keep using a stale translation after a remap. The M4 test
remaps one virtual address to a second frame and reads the new contents from
every CPU.

`smp_call_async()` supports one outstanding function per target CPU; a second
request fails instead of queueing. `smp_call_wait()` waits for the slot's
`done` flag with a five-second TSC deadline. `smp_call_on_cpu()` combines the
two and executes directly when the target is the current CPU. The test suite
uses these paths for per-CPU self-pointer checks as well as the TLB test.

`include/kernel/spinlock.h` supplies an atomic-exchange spinlock with relaxed
polling, `pause`, release-store unlock, and irqsave/irqrestore variants.
`include/kernel/atomic.h` wraps acquire/release loads and stores, exchange,
fetch-add/sub, compare-exchange, and fences. The scheduler, console, IPI send
path, and TLB shootdown use spinlocks; the IRQ registry uses compare-exchange.
These are not fair/ticket locks and have no priority inheritance or lock
validation. The PMM, heap, and slab allocators have no locks and are not safe
for concurrent allocation; boot and tests allocate from one CPU at a time.

### Scheduler

`kernel/sched.c` owns a fixed table of `SCHED_MAX_THREADS` = 32 threads, one
per-CPU EEVDF run queue, one idle thread per CPU, and per-CPU scheduling
statistics. A thread records its state, CPU, name, entry/argument, saved RSP,
static stack bounds, tick count, switch count, slice state, slice-expiration
count, owning process pointer, CR3, and an embedded `struct eevdf_entity`.
`context_switch()` compares the next thread's CR3 with the current one and
writes CR3 when they differ; kernel threads carry `cr3 = 0` and keep the kernel
root.

Worker stacks are 16 KiB with an unmapped guard page directly below; idle
threads use the per-CPU idle stack, and AP boot threads use the per-CPU boot
stack. The BSP boot thread adopts the main 64 KiB kernel stack in place with
`rsp = 0`.

#### EEVDF policy core

`include/kernel/eevdf.h` and `kernel/eevdf.c` implement a 32-entity EEVDF
policy core. Each entity has:

```text
uint64_t vruntime;    /* weighted virtual runtime in ns */
uint64_t deadline;    /* virtual deadline in ns */
uint64_t slice_ns;    /* requested slice */
uint32_t weight;      /* nice weight */
int      nice;        /* -20..19 */
uint32_t order;       /* FIFO tie-break within equal deadlines */
bool     queued;
```

`eevdf_weight_from_nice()` uses Linux's 40-entry table: nice 0 = 1,024,
−5 = 3,121, +5 = 335, −20 = 88,761, and +19 = 15. Virtual time advances by
`eevdf_scaled_delta(delta_ns, weight) = delta_ns * 1024 / weight`, and
`eevdf_rearm()` sets `deadline = vruntime + slice_ns * 1024 / weight`.

Each CPU owns a `struct eevdf_rq` with a 32-slot `tasks[]` array, a `count`, a
monotonic `min_vruntime`, and a tie-break counter. `eevdf_enqueue()` rejects a
duplicate and clamps a waking entity's `vruntime` up to `min_vruntime`, so sleep
cannot bank virtual time. `eevdf_pick()` scans the queue for the eligible
entity (`vruntime <= min_vruntime`) with the earliest deadline and falls back
to the smallest virtual runtime when none is eligible. `eevdf_preempts()`
compares the running entity's deadline against the best queued candidate.
Because the queue is a fixed array scan, the policy is O(32) rather than a
red-black tree, and `min_vruntime` is monotonic with a wrap guard rather than
Linux's weighted average.

#### Tick accounting and preemption

A timer tick increments the CPU's scheduler tick counter and the current
thread's tick count, charges `TIMER_PERIOD_NS` (10 ms) through
`eevdf_account()`, and updates `min_vruntime` from the running entity's virtual
runtime. It decrements `slice_left`; at zero it re-arms the entity, increments
the per-thread and global slice-expiration counters, and requests a reschedule
when another entity is queued. The reschedule IPI sets the same
`need_resched` flag. Handlers never call the scheduler directly.

`exception_dispatch()` sends the LAPIC EOI before running the handler and
decrements `exception_depth` after it; `sched_irq_exit()` then calls
`sched_schedule(true)` if a request is pending, so the switch happens with no
interrupt frame left on the old stack. Interrupts stay disabled through the
switch and are restored from the resuming thread's saved RFLAGS.

`sched_schedule()` locks the scheduler, consumes `need_resched`, and keeps the
running thread when the queue is empty. When a switch is requested, it
preempts only if the running entity's slice expired, it is no longer eligible,
or a queued entity has an earlier deadline; otherwise the running thread keeps
the CPU and the request is dropped. A running non-idle thread is requeued as
ready; a running idle thread becomes blocked. The scheduler publishes the new
current thread, updates switch/preemption/deadline-preemption statistics,
unlocks, and calls the assembly `context_switch()` on
`old->rsp`/`next->rsp`. A new thread starts through
`thread_entry_trampoline`, which calls its entry function and then
`sched_exit()`. Every selection restarts the entity's requested slice; the
per-thread and global slice-expiration counters record completed slices.

#### Threads, slices, and inspection

`sched_create()` pins a kernel thread to a selected online CPU and rejects
invalid names, entries, CPU indexes, or a full table. `sched_create_user()`
does the same for a process-bound ring-3 thread and records its process/CR3;
`sched_release_thread()` frees that slot after the process is reaped.
`sched_yield()` requeues the current thread; `sched_exit()` marks it finished
and schedules away; `sched_enter_idle()` blocks the current non-idle thread and
enters the idle loop, which enables interrupts and halts. `sched_start()`
adopts the BSP boot context. `sched_start_all_cpus()` starts the BSP timer,
publishes `smp_scheduler_ready`, sends reschedule IPIs to the APs, and waits up
to five seconds for every online CPU to report an enabled scheduler. Each AP
starts its own timer, parks its boot context, and enters the scheduler. The
release path then enables interrupts and idles; the self-test path starts the
same machinery from `sched.init` and creates pinned test workers.

`struct sched_thread_info` and `sched_get_thread_info()` expose thread ID,
pid, state, CPU, name, nice, weight, slice ticks/left/ns, virtual runtime,
deadline, ticks, switches, slice expirations, and queued/running flags.
`sched_set_thread_parameters()` changes nice and slice for the calling thread
only; `sched_set_self_parameters()` is the self-only scheduler wrapper.
Accepted nice values are −20..19 and slices are clamped to 1–100 ms, defaulting
to 20 ms and rounding up to whole 10 ms ticks. `fork` copies the parent's nice
and slice to the child. Global statistics cover created and finished threads,
switches, preemptions, yields, idle entries, slice expirations, and
deadline preemptions; `sched_report()` prints the per-CPU `min_vruntime` and
runnable count.

There is no load balancing, migration after creation, CPU affinity mask,
real-time or deadline scheduling class, bandwidth control, cgroup accounting,
sleep/wakeup queue, blocking wait with timeout, or FPU state. Address-space
context is limited to the per-thread CR3 switch; from M49 user threads are
placed on an online CPU at creation, and they are not migrated afterward. A
blocked thread is simply not runnable; the tests and `waitpid` wait by spinning
with interrupts enabled, not by sleeping. Slices are weighted virtual-time
requests rather than hard timers, and the 100 Hz tick bounds preemption
resolution to 10 ms.

#### User threads on multiple CPUs

There is no load balancing, migration after creation, CPU affinity mask,
real-time or deadline scheduling class, bandwidth control, cgroup accounting,
sleep/wakeup queue, blocking wait with timeout, or FPU state. A blocked thread
is simply not runnable; the tests and `waitpid` wait by spinning with
interrupts enabled, not by sleeping. Slices are weighted virtual-time requests
rather than hard timers, and the 100 Hz tick bounds preemption resolution to
10 ms. M49 schedules user threads on any online CPU, so address-space context
is no longer limited to the BSP: `sched_create_user()` records the owning
process, thread record, CR3, user FS base, and PL3 SSP, and the switch path
restores them. A finished non-leader slot is detached with `auto_release`;
the leader slot remains `THREAD_FINISHED` until `waitpid` reaps the group.
Because the scheduler publishes `current` before the assembly switch, an
`on_cpu` flag is cleared by the incoming thread after the stack switch; slot
retirement and canary rotation wait for that flag rather than for `current`
alone.

An ordinary yield keeps EEVDF's normal pick. A wait-loop yield
(`sched_yield_idle()`) that finds nothing else runnable parks the waiter on
idle and marks it; the next idle-return pick prefers a different runnable
entity over that marked waiter. This prevents a wait loop that yields
immediately from keeping its virtual runtime low and starving the thread it
waits for.

### Thread groups and futexes

`struct user_process` is the M49 thread group. The address-space root and
tagged CR3, VMAs, descriptor table, VFS root, namespaces, uid/gid,
capabilities, seccomp mask, signal dispositions, and group-directed pending set
stay shared. `struct user_thread threads[USER_MAX_THREADS]` holds the
per-thread state: `tid`, scheduler slot, leader flag, FS base, clear-tid
address, blocked mask, thread pending set, signal cookie and active frame, stop
state, shadow-stack window, and startup syscall frame. `USER_MAX_THREADS` is 8,
including the leader; a ninth live thread makes `clone` return `-EAGAIN`.

`user_clone_current()` validates the flags, stack, clear-tid pointer, and TLS
base, allocates a thread record and scheduler slot, copies the caller's syscall
frame with `rax = 0` and `rsp = child_stack`, and publishes the thread. The
child enters `user_clone_thread_entry()`, adopts the per-thread FS base, and
returns to user mode through the same frame-restore path as a syscall. `tid` is
the scheduler slot plus one, so the value is unique while the thread is live
but may be reused after exit. `set_tid_address()` records the same clear-tid
word and returns the caller's tid.

Futex state is a fixed 64-entry global waiter table keyed by
`(user_process *, user address)`. `FUTEX_WAIT` validates a 4-byte aligned
address, copies the 32-bit word, returns `-EAGAIN` on a mismatch, publishes the
waiter under the futex lock, rechecks the word, and then blocks by yielding
until a wake flag, a TSC deadline, or a deliverable signal ends the wait. The
publish-then-recheck order closes the lost-wakeup window. `FUTEX_WAKE` marks up
to the requested number of matching waiters and returns the count. A
`CLONE_CHILD_CLEARTID` or `set_tid_address` exit stores zero to the user word
before waking it, and `user_futex_thread_exit()` removes any remaining waiters
owned by the exiting thread. Timeouts are clamped to 24 hours and the wait
returns `-ETIMEDOUT`; a zero timeout waits until woken or interrupted.

Thread exit is per thread. `user_thread_finish()` records the leader's status,
clears the join word, removes futex waiters, decrements `live_threads`, and
marks the group `completed` only on the last exit. The leader's scheduler slot
is retained until `waitpid`; non-leader slots carry `auto_release` and are
recycled once the scheduler has actually switched away from them. `fork` and
`execve` check `user_group_single_threaded()` and return `-EAGAIN` without
touching the image when more than one thread is live.

### Tracing

`kernel/trace.c` owns the tracing facility. Each online CPU has a fixed
64-record overwrite ring (`UAPI_TRACE_RING_CAPACITY`) and a per-CPU event
counter. Every record contains a global sequence number, a TSC timestamp,
`arg0`, `arg1`, the CPU index, the category, the event, flags, and reserved
space. Sequence numbers are allocated from one global counter, so they are
monotonic across CPUs; a snapshot walks the CPU rings in index order and copies
each retained window oldest-first, up to `UAPI_TRACE_MAX_READ` (256) records.

All public operations take one global spinlock with interrupts saved and
disabled. The disabled fast path performs an acquire load of the enable flag
before taking the lock, so a disabled event is a single read and a branch.
`trace_init()` records one boot-ready event even while tracing is disabled;
that event carries the TSC frequency in `arg0` and the ring capacity in `arg1`.
`trace_set_enabled()`, `trace_clear()`, `trace_get_stats()`, and
`trace_snapshot()` are the control/read API. Clear resets the rings, sequence,
events, overwrites, reads, and category/per-CPU counters, then increments
`clears`; the enable state is unchanged. A snapshot adds the number of copied
records to the persistent read counter.

The six categories are boot, scheduler, IRQ, syscall, module, and user.
Scheduler events are switch, slice, preempt, and yield; scheduler events carry
thread IDs (and slice ticks for slice). IRQ events are external and timer, with
the vector in `arg0`; vector `0x40` is sampled every 16th interrupt and external
IRQs are recorded individually. Syscall events are call and unknown, with the
syscall number in `arg0` and the first argument in `arg1`. Module events are
load and unload with page/relocation or remaining-module counts. User events are
start, exit, and fault with pid/thread, exit status, or vector/RIP arguments.
The stats block aggregates events, overwrites, reads, clears, per-category and
per-CPU counts, enable state, initialization, CPU count, and ring capacity.
`trace_report()` prints the final aggregate report at the end of the self-test
and in the release path.

There is no dynamic filtering, per-event mask, task/cgroup scoping, per-CPU
selection, persistence, nanosecond conversion, or trace file descriptor. The
rings are fixed-size and lossy by design: a burst larger than 64 records per CPU
overwrites the oldest entries, and a snapshot is not an atomic cross-CPU cut.
`tracectl`/`traceread` do not restrict access by privilege.

### Containers

`container_create(name, limits, caps, id_out)` (57) does not require a specific
capability; it copies the optional name and
limits, rejects any capability bit the caller does not hold, composes six fresh
namespaces and a private tmpfs root, records the limits, and writes a container
ID. `container_enter(id)` (58) attaches the caller, switches its namespace
proxy, intersects its capabilities with the container bitmap, sets uid/gid 0 in
the container user namespace, and returns `-EBUSY` if the caller already belongs
to a different container. `container_info` (59) and `container_limits` (60) copy
`struct uapi_container_info` and `struct uapi_container_limits` through the
checked user-copy path. `container_destroy(id)` (61) may be called by the
container owner; any other caller needs `UAPI_CAP_SYS_ADMIN` in the initial
user namespace. Destroy removes the object from lookup and drops the creation
reference; attached processes keep their own references until they exit.
`seccomp(low, high)` (62) installs a monotonic allow mask over
syscalls 0–63; a bit outside the current mask returns `-EPERM`, and a denied
call returns `-EPERM` before dispatch. `capget(buffer)` (63) copies the
caller's capability bitmap and returns `-EFAULT` for a null or unmapped
pointer. Each call increments its counter in the syscall statistics.
The two-word mask covers 0–63. Once a filter is installed, calls 64–71 fail
closed because they are outside the mask; with no filter active they dispatch
normally. Numbers above `UAPI_SYSCALL_MAX` (71) return `-ENOSYS`.

`chroot(path)` (64) requires `UAPI_CAP_SYS_CHROOT`. It rejects a null path with
`-EFAULT`, a relative path with `-EINVAL`, and a non-directory with
`-ENOTDIR`; on success it resolves the directory below the caller's current
anchor, takes a dentry reference, swaps it into the process, and releases the
previous anchor. `container_rootfs(id, image, size)` (65) is callable by the
container owner or by a caller with `UAPI_CAP_SYS_ADMIN` in the initial user
namespace. The core rejects a null image or zero size with `-EINVAL` and an
image above `UAPI_CONTAINER_ROOTFS_MAX` (65,536 bytes) with `-E2BIG`; the
syscall layer rejects a null or invalid user pointer with `-EFAULT`, zero size
with `-EINVAL`, and an oversized request with `-E2BIG` before copying. An
unknown container returns `-ESRCH`, and a container whose root has already been
seeded returns `-EEXIST`. The image is copied from the checked user-copy path
before the VFS lock is taken, so a user fault cannot occur while the namespace
is locked. Both calls have syscall statistics counters, and their failures are
counted by the container denial counters where applicable.

The container core in `kernel/container.c` owns a fixed eight-object pool of
`struct container` objects protected by one spinlock, with monotonic IDs,
reference counts, a `ready` publication flag, per-container limit values,
current CPU-tick/page/byte/PID accounting, and per-limit hit counters. A
container reference may be held by any number of processes; `container_get()`
and `container_put()` do not search a partially initialized slot, and the last
reference releases the composed namespace proxy and the private tmpfs mount.
Global statistics track creates, destroys, enters, access denials, and each
quota class.

Creation composes a fresh user namespace with inside uid/gid 0 mapped to the
creator's credentials, a UTS
namespace with the container name as hostname, a PID namespace with an optional
per-container `pid_max` cap (0 means unlimited, maximum 16), a mount namespace
whose root is a new
tmpfs superblock with no host mounts, a network namespace with a private
loopback, and an IPC namespace. The six namespaces come from the existing
static namespace pools. `..` resolution clamps at the container root, so host
paths cannot be reached by traversal.

M17 adds `struct vfs_dentry *fs_root` to `struct user_process`. `fork`
increments the dentry reference and copies the pointer, so parent and child
share the same anchor; `chroot` replaces it; process teardown releases it.
Entering a different container clears any inherited root, while re-entering the
same container is idempotent and retains it. The anchor is process state, not
part of the mount namespace, so it does not affect another process that shares
the namespace. The container's own tmpfs root remains the namespace root; a
chroot can only narrow the view below it. Container destruction drops the
namespace and its mounts, but a process still attached keeps its container
reference until exit.

Limits are CPU ticks, resident 4 KiB user pages, regular-file I/O bytes, and
attached PIDs; a zero field means unlimited. The 100 Hz scheduler tick charges
the running task's container
and terminates the task at IRQ exit when the CPU quota is exhausted, with
`UAPI_CONTAINER_EXIT_CPU` (137) as the recorded status. Page faults and COW
clones charge one page; unmap, teardown, and reclaim uncharge. `read`/`write`
on regular files charge the byte counts and return `-EDQUOT` when the I/O quota
would be exceeded. Attachment enforces the PID cap, and each attached process
holds one container reference until it exits.

Capabilities are one 64-bit bitmap. The full set is `UAPI_CAP_ALL`; the default
container set is `UAPI_CAP_CONTAINER_DEFAULT`, which omits
`UAPI_CAP_SYS_MODULE`, `UAPI_CAP_SYS_RAWIO`,
`UAPI_CAP_SYS_PTRACE`, `UAPI_CAP_SYS_BOOT`, `UAPI_CAP_SYS_TRACE`,
`UAPI_CAP_SYS_TIME`, and `UAPI_CAP_SYS_TTY_CONFIG`; the
kernel context holds every bit.
`container_capable()` checks the current process bitmap when attached and
grants the kernel context full access. Mounts backed by a block device require
`UAPI_CAP_SYS_ADMIN` in the initial user namespace plus `UAPI_CAP_SYS_RAWIO`;
containers may mount only tmpfs. `chroot` requires
`UAPI_CAP_SYS_CHROOT`, and container rootfs seeding requires the container
owner or initial-namespace `UAPI_CAP_SYS_ADMIN`. The seccomp mask is two words
stored per
process (the low 32 bits of each 64-bit word cover syscalls 0–31 and 32–63),
starts all ones, and can only be narrowed. Mask bits use syscall
number 0–31 for word 0 and 32–63 for word 1; numbers at or above 64 are
outside the mask, so when a filter is active the M17 and M20–M32 calls 64–71
fail closed, and with no filter installed they dispatch normally. Numbers above
`UAPI_SYSCALL_MAX` (71) follow the normal `-ENOSYS` path.

### Userland module and static arena

The userland is a separate build, not part of the kernel. `user/` contains
`entry.asm` (process entry, aligned stack handoff), `start.c` (calls
`user_main` and then `user_exit`), `init.c` (the M5 ring-3 checks),
`m6test.c` (the M6 VM/fork/file checks), `m7test.c` (the M7 VFS/filesystem
checks), `m11test.c` (the M11 socket checks), `m13test.c` (the M13
namespace/IPC checks), `m14test.c` (the M14 EEVDF scheduler checks),
`m15test.c` (the M15 tracing checks), `m16test.c` (the M16 container checks),
`m17test.c` (the M17 filesystem-view checks),
`initramfs/` (the staged `/etc/motd`, `/bin/hello`, and `/mnt`),
`m20test.c` (the M20–M24 audit/lockdown, audit-sync, audit-stream, and
canary-overflow checks), `m29test.c` (the M29 CET/shadow-stack workload), and
`m30test.c` (the M30 syscall and IRQ rotation workloads),
`include/userlib.h` (inline syscall wrappers), `user.lds`, and its own
`Makefile`. The twelve programs link at `0x400000` with their own `_start`. The
kernel and userland share `uapi/syscall.h`, `uapi/trace.h`, and
`uapi/specprobe.h`; the kernel and modules share only `uapi/kmod.h`.

The top-level build produces `build/<kind>/user/init.elf`,
`build/<kind>/user/m6test.elf`, `build/<kind>/user/m7test.elf`,
`build/<kind>/user/m11test.elf`, `build/<kind>/user/m13test.elf`,
`build/<kind>/user/m14test.elf`, `build/<kind>/user/m15test.elf`,
`build/<kind>/user/m16test.elf`, `build/<kind>/user/m17test.elf`,
`build/<kind>/user/m20test.elf`, `build/<kind>/user/m29test.elf`, and
`build/<kind>/user/m30test.elf`, plus `build/<kind>/initramfs.cpio` from
`tools/make-initramfs.sh`, which stages `/bin/m29test`, `/bin/m30test`, and the
key-2-signed `/bin/m31module` fixture.
It also builds every `modules/*.c` into a
`build/<kind>/modules/*.elf` ET_REL object. `tools/make-iso.sh` installs the
user programs as `/boot/init.elf`, `/boot/m6test.elf`, `/boot/m7test.elf`,
`/boot/m11test.elf`, `/boot/m13test.elf`, `/boot/m14test.elf`,
`/boot/m15test.elf`, `/boot/m16test.elf`, `/boot/m17test.elf`, and
`/boot/m20test.elf`, the archive as `/boot/initramfs.cpio`, and the five M12
modules as `/boot/m12sample.elf`,
`/boot/m12fault.elf`, `/boot/m12undef.elf`, `/boot/m12badver.elf`, and
`/boot/m12fail.elf`. `limine.conf` lists all sixteen module paths. The kernel
command line deliberately stays `m4` because the
frozen M2 `boot.snapshot` test asserts that exact string. The milestone is
identified by the build banner and evidence, not by changing the tested command
line.

`kernel/module.c` requests the Limine module response, limits the list to 16
modules and 128-byte paths, rejects images larger than 16 MiB, and copies each
image into a static 2 MiB arena in `.bss` with 16-byte alignment. The copy
happens before `pmm_reclaim_bootloader()`, because Limine owns the original
pages. The arena is deliberately not heap-backed: module initialization runs
before the frozen M2 heap/slab tests, whose exact accounting would otherwise
change. `module_report()` prints the count and arena use. The boot order is
`module_get(0)` init, `module_get(1)` M6 test, `module_get(2)` M7 test,
`module_get(3)` initramfs, `module_get(4)` M11 test, `module_get(5..9)` the five
M12 ET_REL modules in `limine.conf` order, `module_get(10)` the M13
namespace/IPC test, `module_get(11)` the M14 EEVDF test, `module_get(12)`
the M15 tracing test, `module_get(13)` the M16 container test,
`module_get(14)` the M17 filesystem-view test, and `module_get(15)` the M20
audit/lockdown workload.
`kmod_loader_init()` initializes the separate
loadable-module state, and `kmod_load_boot()` finds the kernel-owned copy by
path. No userland bytes, module bytes, or user/module symbols are compiled into
the kernel image.

### ELF64 validation and loading

`kernel/elf.c` separates parsing from mapping. `elf_validate()` accepts a
little-endian ELF64 `ET_EXEC` image for `EM_X86_64`, with 64-byte headers,
56-byte program headers, a maximum of 64 program headers, and at most 8
PT_LOAD segments. It rejects bad magic/class/data/version/type/machine,
zero/oversized program-header counts, tables outside the image, overflowed
ranges, empty segments, file size larger than memory size, unsupported
permission bits, W+X segments, non-power-of-two or incongruent alignment, and
segments whose page ranges overlap. Every PT_LOAD address range must be inside
the user window, and the entry point must lie in an executable segment.

`kernel/user.c:user_process_load()` applies the image. It limits the image to
`[0x400000, 0x7ffff00000 - 16 KiB)`, creates a process root and VMAs, then
loads each PT_LOAD segment eagerly into anonymous VMA-backed pages. The loader
allocates a zeroed managed page per segment page (up to
`USER_PROCESS_MAX_PAGES` = 4096), copies the file-backed prefix, and installs
a user PTE with the segment's RX/RW/NX permissions. Eager image loading keeps
the frozen M5 `elf.load` and `user.init` semantics valid while the stack and
ordinary `mmap` regions use demand paging.

The stack is a 16 KiB anonymous VMA ending at `0x7ffff00000`, writable/NX and
demand-paged on first touch. `user_build_stack_vectors()` writes `argc`, the
`argv` and `envp` pointer arrays, the strings, and the NULL terminators near
the top; the init load uses `argv[0]` from the module path (or `/init` for
direct loads) and no environment. The returned RSP is aligned for the SysV
ABI. `user/start.c` publishes the environment pointer as `char **user_envp`
without changing the existing `user_main(argc, argv)` entry signatures.
Teardown walks the process VMAs, unmaps every present page through the process
root, drops managed-page references, frees the page-table hierarchy, closes
descriptors, and unregisters the process.

M47 adds `user_exec_current()` for atomic image replacement. It validates the
new ELF, reads the file into a heap buffer, and stages a complete new root,
VMA set, image pages, stack vectors, and shadow stack in the live process
slot. `user_exec_snapshot()`/`user_exec_restore()` preserve the old VM state
until every allocation and copy succeeds; a failed exec returns its specific
error and leaves the old stack, descriptors, and address space untouched. On
commit the new thread is published first with `sched_update_user_thread()`,
`O_CLOEXEC` descriptors are closed, the old address space is destroyed, the
per-CPU `user_cr3` and `IA32_PL3_SSP` are updated, and the saved syscall frame
is rewritten to the new entry and RSP. Image bytes are copied into private
pages, so truncating or rewriting the backing file after exec cannot change
the running image.

`execve` accepts only regular `ET_EXEC` files. Directories and special files
return `-EACCES`, a mode with no execute bit is denied even for uid 0,
malformed ELF/W^X/`PT_INTERP`/non-`ET_EXEC` images return `-ENOEXEC`, missing
files return `-ENOENT`, and images beyond the loader's capacity return
`-E2BIG`. `kernel/elf.c` rejects `PT_INTERP` explicitly. The syscall copies at
most 16 argv and 16 env pointers, each string at most 128 bytes including the
NUL; over-limit counts or strings return `-E2BIG`, and bad user pointers
return `-EFAULT`. `execve(path, NULL, NULL)` reaches `_start` with argc=0.
`vfs_permission_mode()` supplies the one-execute-bit check without changing
ordinary uid-0 access.

`paging_create_address_space()` and the lower-level table allocation propagate
`PAGE_USER` through every newly created or shared intermediate table, so U/S is
set at P4D/PUD/PD/PT levels for user leaves while kernel mappings stay
supervisor-only. Each process has its own PML4; the kernel half is shared and
the user half is private. Map/unmap/protect use the root-specific API and the
M4 TLB shootdown. Only the BSP executes user code in this milestone.

### Checked user copies

User pointers are never dereferenced directly by kernel C code.
`user_range_valid()` and `vm_process_range_valid()` reject length truncation,
non-canonical addresses, addresses outside the user window, overflow,
unmapped pages, supervisor-only leaves, huge pages, and non-writable
destinations for writes. They walk every page through the target process's
page tables; a zero-length range is valid.

`copy_from_user()` and `copy_to_user()` resolve the current process's root,
translate each page through the HHDM, and wrap the copy in `stac`/`clac` when
SMAP is active. `vm_copy_from_process()`/`vm_copy_to_process()` perform the
same operation for an explicit process, which is what the loader, fork, and
tests use. A validation failure returns false without faulting, which the
syscall layer translates to `-UAPI_EFAULT`. SMEP and SMAP are enabled by
`cpu_apply_controls()` when the CPU advertises them; the checked-copy path is
what makes SMAP safe. The init program deliberately passes `0xdead00` to
`write` and receives `-EFAULT`, proving the rejection path without a kernel
fault.

### Syscall ABI and entry

`uapi/syscall.h` defines a deliberately non-Linux contract. `rax` carries the
syscall number; arguments 1–6 use `rdi`, `rsi`, `rdx`, `r10`, `r8`, `r9`; the
return value is in `rax`, and negative values are `-UAPI_E*`. The frozen M5
prefix is `write=1`, `exit=2`, `getpid=3`, `yield=4`, `gettid=5`; M6 adds
`mmap=6`, `munmap=7`, `mprotect=8`, `fork=9`, `waitpid=10`,
`memfd_create=11`, `read=12`, `lseek=13`, and `close=14`; M7 adds `open=15`,
`mkdir=16`, `rmdir=17`, `unlink=18`, `rename=19`, `truncate=20`,
`ftruncate=21`, `getdents=22`, `stat=23`, `fstat=24`, `fsync=25`, `chmod=26`,
`mount=27`, and `umount=28`. `UAPI_SYSCALL_MAX` is `UAPI_SYS_UMOUNT`; zero and
numbers above 28 return `-UAPI_ENOSYS`. The frozen `UAPI_SYSCALL_M5_MAX` and
`UAPI_SYSCALL_M6_MAX` prefixes let older tests assert their original table
boundaries.

`write` accepts stdout (1) and stderr (2), copies through a bounded kernel
buffer, and writes with `console_write`; `exit` records the status and never
returns; `getpid` returns the current pid; `gettid` returns the scheduler
thread id + 1; `yield` calls `sched_yield()`. `mmap`/`munmap`/`mprotect`
validate flags and delegate to the VM layer; `fork` clones the current process;
`waitpid` reaps a direct child; `memfd_create` allocates a page-cache file;
`read`/`write` copy through checked buffers at the descriptor offset; `lseek`
updates that offset; `close` drops the descriptor reference. M7 `open` copies
the path and calls `vfs_open`; `mkdir`, `rmdir`, `unlink`, `rename`, `truncate`,
`chmod`, and `mount`/`umount` copy paths and delegate to the VFS;
`ftruncate`, `getdents`, `fstat`, and `fsync` operate on a descriptor;
`stat` resolves a path. `mount` accepts type `tmpfs` (source ignored) or `kfs`
(source is a block-device name such as `ata1`), rejects unknown types with
`-ENODEV`, and requires zero flags. Every handler uses the checked-copy helpers
and returns `-UAPI_EFAULT`, `-UAPI_EBADF`, `-UAPI_EINVAL`, `-UAPI_ENOMEM`, or
`-UAPI_EAGAIN` as appropriate.

`syscall_init()` programs EFER.SCE, STAR with the kernel CS/SS selectors,
LSTAR with `syscall_entry`, and FMASK to clear IF, TF, DF, AC, and NT. It reads
EFER and LSTAR back and fails initialization if the values did not stick. The
MSRs are programmed on the BSP, the only CPU that enters ring 3 in M5–M12.

`usermode_enter()` loads user data selectors, builds an `iretq` frame with user
CS `0x23`, SS `0x1B`, and RFLAGS `0x202`, clears the general registers, executes
`swapgs`, and enters at the ELF entry with the constructed RSP. On `syscall`,
the CPU has already loaded the kernel CS/SS from STAR; `syscall_entry` executes
`swapgs`, saves the user RSP at `%gs:16`, loads the kernel stack from `%gs:8`,
and builds a 22-word frame with the same layout as `struct exception_frame`
(user SS/RSP/RFLAGS/CS/RIP, vector, error code, and 15 GPRs). It enables
interrupts, calls `syscall_dispatch()`, restores the registers, discards the
vector/error words, and returns with `cli; swapgs; iretq`. The push order is
matched to `struct syscall_frame`; the end-to-end `user.init` test is what
proves the register frame, because a unit copy test alone cannot detect a
reversed frame.

Hardware interrupts from CPL3 use the regular IDT stubs. The stub tests the
saved CS and conditionally `swapgs`; the return path swaps back only for a CPL3
frame. The TSS `rsp0` and `%gs:8` both name the current thread's kernel stack,
so syscalls and interrupts from user mode land on the same stack.

### Init lifecycle

`user_init()` verifies and reports the user base/stack and programs the syscall
MSRs. `user_start_init()` loads module 0 through `user_process_load()`, starts
it with `user_process_start()`, and records pid 1. PIDs are assigned at start
time, not at load time, so the M5 test's load-only process does not consume pid
1. In the recorded self-test run init is scheduler thread 18 and tid 19 (the
scheduler slot plus one); in the release run it is thread 8 and tid 9 because
fewer test threads exist.

The thread sets `%gs:8` and TSS `rsp0` to its kernel stack top, then enters
ring 3. `user_exit_current()` records the status, marks the process completed,
updates statistics, prints the exit line, and calls `sched_exit()`. On a CPL3
fault, `user_terminate_from_exception()` records vector/error/RIP/CR2, marks
the process failed, increments the fault count, and schedules away; the kernel
does not panic. That check runs before `exception_depth` is incremented because
the abandoned frame never returns to decrement it, so a later timer interrupt
cannot mistake the CPU for a nested exception.

`user_process_wait()` spins with interrupts enabled until the thread is
finished and the process completed, with a TSC deadline. The release path
waits up to 30 seconds and panics unless init exits with status 0, prints
`M52 boot complete; KASLR-relocated PIE kernel active; coverage instrumentation
with normalized per-CPU PC/edge tables and checksummed serial reports active;
interrupt affinity
with per-bridge _PRT and bridge/root/swizzle route sources plus MSI
destination updates active; TPM-sealed key store with AES-256-GCM and PCR
7/10 policy active; signed revocation bundles with
monotonic serials and persistent tombstones active; remote attestation with
nonce-bound TPM 2.0 quotes and event-log retrieval active; microcode revision
policy validated; RSB filling and BHI policy active; user-space Spectre-v1/v2
exploit-regression probes with positive controls and explicit TCG
no-speculation reporting active; speculation status/control ABI 85 with
per-process SSBD policy and scheduler apply/restore active; measured boot with TPM
2.0 CRB PCR read/extend and Limine TCG2 event-log replay active; UEFI Secure
Boot detection, production-anchor verification, key rotation, and fail-closed
require/production policy active; atomic execve with bounded argv/env,
close-on-exec descriptors, and immutable image pages active; signals 1-31 with
sigaction, sigprocmask, sigpending, kill, and sigreturn, validated signal
frames, per-process dispositions, masks, and pending sets, default actions,
fault delivery, and exec reset active; thread groups with clone, futex, and
set_tid_address, per-thread TLS and join words, and multi-CPU user execution
active; typed forward-edge
CFI
active; kernel page-table
isolation active; PCID/INVPCID tagging active where supported; supervisor
CET-IBT and user CET shadow stacks active where supported; ring-3 init
exited status=0; user/mount/PID/network/UTS/IPC
namespaces active; VFS/KFS active; PCI/drivers active; IOMMU/hotplug/AER
active; Ethernet/IP/TCP/UDP/DHCP/DNS/socket stack active; loadable modules
active; EEVDF scheduler active on 4 CPUs; container core ready; per-process
chroot and container rootfs seeding active; VMX/EPT virtualization initialized;
audit/lockdown policy active; user-visible audit/lockdown ABI active; boot
lockdown parameters and persistent audit log active; log rotation and streaming
active; TLS stack canaries with per-CPU/per-thread guards, per-transition
rotation, and userland instrumentation active; exhaustive
-fstack-protector-all/-finstrument-functions function-entry coverage active;
speculative-index masking and the side-channel regression suite active;
RSA-2048/SHA-256 module signatures, certificate-chain
verification, key validity windows, and persistent key-store tombstones
enforced; speculative-execution mitigations
active (IBRS/IBPB/STIBP/SSBD where enumerated, retpoline indirect branches,
MDS/TAA/L1TF policy); live
patching ready; tracing ready, idling`, and
enters
the idle loop. The
self-test `user.init` uses the same wait, validates the syscall statistics,
then destroys the process and unmaps its pages. The M6 `user.m6_program` test
launches module 1 as pid 2 on the running scheduler; it forks twice, waits
twice, and exits 0 before the test destroys it. The M7 `user.m7_program` test
launches module 2 as pid 5, exercises the VFS/filesystem calls, and exits 0.
The M11 `user.m11_program` test launches module 4 as pid 6 and exercises the
nine socket calls. The M13 `user.m13_program` test launches module 10 as pid 8
and exercises the namespace and IPC calls. The M14 `user.m14_program` test
launches module 11 as pid 10 and exercises `schedset`/`schedget`. The M15
`user.m15_program` test launches module 12 as pid 12 and exercises the tracing
controls, reads, overwrite path, and fork/exit records. The M16
`user.m16_program` test launches module 13 as pid 14, verifies the container
API, private root, capabilities, seccomp, memory/I/O/PID limits, and the final
CPU-quota termination at status 137. The M17 `user.m17_program` test launches
module 14 as pid 18, verifies rootfs seeding and rooted operations, forks a
child that inherits the chroot anchor, and exits 0. The M20 `user.m20_program`
test launches module 15 as pid 21, verifies the audit snapshot/read window, the
lockdown get/set/downgrade/invalid paths, and a new-user-namespace privilege
denial, and exits 0. The M21 `user.m21_program` test relaunches the same module
as pid 23, requires exit 0, and checks that the audit-sync counter advanced and
that the new-user-namespace `audit_sync` probe advanced the audit-denial
counter. The M22 `user.m22_program` test relaunches it again as pid 25 after
mounting a fresh KFS at `/m22u` and replaying a `LOCKDOWN_SET` record plus an
M22 marker; it requires exit 0, probes `audit_stream` with NULL, index 0, and
`UINT64_MAX` from the parent, and requires `-EPERM` from the
`CLONE_NEWUSER` child while the stream and denial counters advance. M24 adds
no user program; its tests reuse the existing images, `m20test.elf` gains a
deliberate userland canary-overflow child, and the module-canary overflow runs
in the separate module-canary build. M25, M26, M27, and M28 also add no user
program or module artifact; M25 signs the five existing modules and adds only
the SHA-256/RSA/trailer/enforcement/ABI kernel tests, M26 adds the
base/relocation/symbol/module-arena/HHDM/ABI kernel tests, M27 adds the
entry-layout/user-root/isolation/transition/HHDM/ABI kernel tests, and M28
adds the feature/allocator/tagged-CR3/transition/invalidation/ABI kernel
tests. M29 adds no Limine module but installs `m29test.elf` in the initramfs
as `/bin/m29test`; its nine tests cover CET CPUID gating, control/MSR setup,
#CP decode, shadow-stack mapping, fork deep-copy, the software vector-21 exit,
the ring-3 workload, IBT target behavior, and the unchanged ABI. M30 adds no
Limine module and installs `m30test.elf` as `/bin/m30test`; its five tests
cover the safe rotation roundtrip, ring-3 syscall rotation, user-origin IRQ
rotation, thread seed/retire/reseed, and the unchanged ABI. M31 adds no Limine
module; it signs `modules/m31sample.c` separately with
`certs/m31-test-key.json`, installs it as `/bin/m31module` inside the
initramfs, and its six tests cover anchor and key-2 provisioning with every
rejection path, two-key verification, tamper denial, atomic rotation,
permanent revocation with reuse denial, and the unchanged ABI. M32 adds no
Limine module, user program, or initramfs artifact; its six tests cover
CPUID/MSR detection and policy consistency, retpoline thunk shape and call
sites, control-bit writability and restoration, IBPB across a real ring-3
process switch, one buffer-clear decision per ring-3 exit plus the VM-entry
L1D flush, and the unchanged ABI, reusing `/bin/m30test` as the ring-3
workload. The M8, M9,
M10, and M12 tests do
not add a userland program; M12 loads separate ET_REL modules through the
kernel loader instead.

### Panic reports, unwinder, and symbols

`kpanic()` and `kpanic_exception()` disable interrupts, reinitialize serial,
print the build ID/date and reason, dump the structured exception state and
registers, print a stack trace, then halt. Self-test and panic-test builds exit
QEMU with status 35 on panic; release builds halt forever. Nested panics take a
dedicated nested path instead of recursing.

The unwinder walks frame pointers on the main kernel stack. Every read is
bounded to `[kernel_stack_bottom, kernel_stack_top)`, the trace is capped at 24
frames, and frame pointers must be aligned and strictly increasing. Each
address is resolved through the generated symbol table. The build uses
`-fno-optimize-sibling-calls` and the test helpers use compiler barriers so
`debug.unwind` can require `unwind_middle`, `unwind_outer`, and
`m1_test_unwind` to remain visible.

`tools/gen-symbols.py` implements a two-pass link:

1. The first link includes a fixed 256 KiB `.ksymtab` reservation before
   `__kernel_end`.
2. The script reads `nm -n --defined-only` output, keeps defined text/data/BSS
   symbols below `__ksymtab_start`, and emits sorted 16-byte records plus a
   zero terminator as NASM `.ksymtab` data.
3. The second link fills the reservation. Because the reservation size is
   fixed, no code or data address moves.

The recorded M32 self-test table is at link-time `0xaff010`, size `0x40000`;
`__kernel_end` is `0xb3f010`. First-pass and final addresses match
for `__kernel_start`, `__kernel_end`, `__ksymtab_start`, `__ksymtab_end`,
`_start`, and `kmain`. The table stores link-time addresses; `symbols_init()`
computes the runtime bias from the relocated `__kernel_start`, and lookup adds
that bias before returning an address. `symbols_init()` validates ordering,
names, and the terminator; lookup is a binary search. The table holds 2,461
runtime symbols in self-test/panic/canary/module-canary builds and 2,012 in
release builds (4,926/4,028 total `nm` symbols respectively). The
exact M1 link values remain in the M1 evidence record.

The unwinder is frame-pointer-only and covers only the main kernel stack. It
does not use ORC/DWARF, does not trace IST stacks, and does not trace user
stacks. A corrupt frame pointer can truncate the trace; reads are bounded but
not otherwise recoverable.

### Framebuffer console

`kernel/drivers/fb_console.c` validates the first Limine framebuffer: nonzero
geometry and pitch, RGB memory model, 16/24/32 bpp, pitch at least
`width * bytes_per_pixel`, and 1–16 bit channel masks. It stores the channel
shifts/sizes and packs/unpacks RGB through the reported masks.

The console selects scale 2 at 800×600 or larger and scale 1 otherwise. At
1280×800 it produces an 80×50 cell grid. Glyphs come from the vendored
public-domain `font8x8_basic.h`; ASCII 0x20–0x7E render directly and other
characters render as `?`. Cells are black with white foreground, and the
console handles newline, carriage return, backspace, tab, line wrap, and
one-line scrolling via `memmove`.

`fb.pixels` fills a rectangle, reads a pixel back, and checks that only the
green channel is set. `fb.console` writes a newline and a `W`, then counts
every pixel in the resulting cell and requires both foreground and background
ink. The screenshot is supplementary evidence; the in-kernel readback tests are
the gate.

### Assertions and build checks

- `_Static_assert` covers GDT entry size (8), TSS size (104), GDT entry count
  (7), IDT entry size (16), IDT entry count (256), exception-frame size and
  offsets, symbol-record size (16), RSDP v2 size (36), and ACPI SDT header size
  (36).
- `KASSERT` checks the live CS, SS, and task register immediately after the
  GDT/TSS load.
- The strict build uses `-Wall -Wextra -Werror -Wformat=2
  -Wmissing-prototypes -Wstrict-prototypes -Wold-style-definition -Wvla
  -Wpointer-arith -Wwrite-strings -Wshadow -Wundef`.
- The linked self-test ELF has five program headers including `PT_DYNAMIC`,
  no undefined symbols, and only `R_X86_64_RELATIVE` runtime relocations.

## Compilation model

The build uses GCC in freestanding mode with:

- `-fPIE -mcmodel=small`, so the kernel can be linked at address 0 and
  relocated into the top 2 GiB;
- `-mno-red-zone`, because exception and future interrupt paths use the same
  stack;
- `-mno-sse -mno-mmx -mno-80387`, so the kernel does not depend on FPU state
  that Limine does not define;
- `-fstack-protector-all -mstack-protector-guard=tls
  -mstack-protector-guard-reg=fs`, which instruments every kernel and module
  function against the TLS guard at `%fs:0x28`;
- `-finstrument-functions`, which emits the `__cyg_profile_func_enter/exit`
  hooks for the function-entry coverage engine, and `-fno-partial-inlining`,
  which keeps the instrumented prologue attached to its source function;
- `-fno-asynchronous-unwind-tables -fno-unwind-tables`, no unwinder tables;
- `-fno-optimize-sibling-calls`, so test call frames remain visible to the
  frame-pointer unwinder;
- `-fcf-protection=branch`, ENDBR64 at every valid indirect-branch target;
- `-ffreestanding`, no hosted C library assumptions.

The linker uses `-nostdlib -static -pie -z noexecstack
-z max-page-size=0x1000 --build-id=none` and the kernel linker script. No
`libgcc` or host `libc` is linked. `nm -u` on each final ELF is empty, and
`readelf -r` reports only the relative relocations consumed by Limine.

## Source map

| Path | Responsibility |
| --- | --- |
| `kernel/arch/x86_64/entry.asm` | Stack switch and C entry |
| `kernel/arch/x86_64/ap_entry.asm` | Limine AP trampoline entry and kernel stack/CR3 switch |
| `kernel/arch/x86_64/context.asm` | Scheduler context switch and new-thread trampoline |
| `kernel/arch/x86_64/usermode.asm` | Ring-3 entry, syscall gate, and `iretq` return |
| `kernel/arch/x86_64/kmod.asm` | Guarded module-call save/resume stub |
| `kernel/arch/x86_64/stack_chk.asm` | Assembly `__stack_chk_fail` tail jump to the C failure path |
| `kernel/arch/x86_64/segments.asm` | GDT load, IDT stubs, conditional `swapgs`, test fault helpers |
| `kernel/arch/x86_64/serial.c` | COM1 polling driver |
| `kernel/arch/x86_64/cpu.c` | CPUID, MSR/CR controls, CET detection and enablement, CPU report |
| `kernel/arch/x86_64/gdt.c` | Per-CPU GDT, TSS, IST stacks |
| `kernel/arch/x86_64/idt.c` | 256-entry IDT and IST wiring plus test-only DPL-3 gate install/restore hooks |
| `kernel/arch/x86_64/exceptions.c` | Dispatch, probes, page-fault decode, user #CP termination, shadow-stack fault accounting, IRQ-exit hook |
| `kernel/arch/x86_64/cet.c` | #CP cause decode and CET/shadow-stack accounting and reporting |
| `kernel/arch/x86_64/pic.c` | 8259 remap and mask |
| `kernel/arch/x86_64/apic.c` | MMIO window, LAPIC, I/O APIC, HPET, IPI send |
| `kernel/arch/x86_64/timer.c` | LAPIC timer calibration, per-CPU 100 Hz tick, monotonic clock |
| `kernel/arch/x86_64/paging.c` | Kernel and per-process PML4s, HHDM/image maps, root walk/map/protect/unmap, TLB shootdown |
| `kernel/arch/x86_64/vmx.c` | Intel VMX/EPT detection, VMXON/VMXOFF, VMCS/EPT setup, guest launch, frame reclamation |
| `kernel/arch/x86_64/vmx_guest.asm` | VMX launch trampoline and three tiny 64-bit guest images |
| `kernel/arch/x86_64/qemu_exit.c` | `isa-debug-exit` protocol |
| `kernel/mm/pmm.c` | Physical frame allocator, reservations, reclamation |
| `kernel/mm/heap.c` | Fixed 8 MiB first-fit heap |
| `kernel/mm/slab.c` | Page-backed slab caches |
| `kernel/mm/vm.c` | VMAs, mmap/munmap/mprotect, faults, page cache, COW clone, reclaim, CET shadow-stack VMA create/fork-copy/guards |
| `kernel/mm/swap.c` | ATA swap slots, header, bitmap, RAM fallback |
| `kernel/mm/dma.c` | Coherent DMA region allocator and physical lookup |
| `kernel/block.c` | Named block-device registry over ATA master/slave, RAM devices, and virtio-blk |
| `kernel/vfs.c` | VFS objects, path/mount resolution, anchored roots and `..` clamping, permissions, files, initramfs/rootfs cpio unpack, reference binds with recursive and read-only views, bind-cycle rejection, overlay mount validation, and object/reference accounting |
| `kernel/fs/tmpfs.c` | tmpfs root/mount implementation |
| `kernel/fs/kfs.c` | KFS format, inodes/directories, journal, replay, fsck |
| `kernel/pci.c` | PCI enumeration, ECAM/legacy config access, BARs, PCIe slot hotplug, AER, MSI/MSI-X, driver binding, bridge/root/swizzle route resolution with source tracking, and MSI/MSI-X destination updates |
| `kernel/iommu.c` | VT-d DMAR/DRHD parse, root/context tables, identity and restricted domains, QI, IR, faults |
| `kernel/driver.c` | Driver initialization order and bound-device reporting |
| `kernel/display.c` | PCI class-`0x03` display driver over the Limine framebuffer |
| `kernel/drivers/virtio_pci.c` | Legacy and modern virtio PCI transports, virtqueues, MSI setup |
| `kernel/drivers/virtio_blk.c` | Virtio block driver and `vda`/`vdb` block devices |
| `kernel/drivers/virtio_net.c` | Virtio-net raw frame TX/RX |
| `kernel/drivers/virtio_input.c` | Modern virtio-input keyboard driver |
| `kernel/drivers/ata.c` | ATA PIO primary-master/slave block I/O |
| `kernel/boot.c` | Limine requests, boot/MP snapshot, accessors, report |
| `kernel/acpi.c` | RSDP/RSDT/XSDT/FADT/MADT/HPET discovery |
| `kernel/acpi_pci.c` | Root and per-bridge DSDT/SSDT `_PRT`/`PRTA` parsing, `_BBN`/root-HID bridge association, `_CRS`/`_UID` GSI-link resolution, route dump, and test-only AML fixture load/restore |
| `kernel/irq.c` | External IRQ registry, dispatch, stats, LAPIC EOI, legacy-GSI and MSI/MSI-X affinity with per-CPU delivery counters, and route reporting |
| `kernel/percpu.c` | Per-CPU state, `%gs` base, stack bounds and guards |
| `kernel/smp.c` | MP startup, IPIs, cross-CPU calls, TLB shootdown |
| `kernel/sched.c` | Per-CPU EEVDF run queues, threads, context switch, user SSP save/restore, preemption, inspection |
| `kernel/eevdf.c` | EEVDF policy: nice weights, vruntime, eligibility, deadlines, pick |
| `kernel/trace.c` | Per-CPU overwrite rings, tracepoints, stats, control/read API |
| `kernel/audit.c` | Fixed 32-record overwrite audit ring, sequence/wrap accounting, validated reads, persistent log with bounded rotation/retention, boot-id discovery, sync, and streaming reads |
| `kernel/lockdown.c` | Monotonic lockdown levels, boot-parameter parsing/application, module and live-patch enforcement gates, stats |
| `kernel/livepatch.c` | Five-byte entry live-patch registry, validated apply/rollback, AP quiescence, stats |
| `kernel/module.c` | Limine module snapshot into a static 2 MiB arena |
| `kernel/module_loader.c` | ET_REL parse/layout/relocations, masked export table, slots, W^X, lifecycle, fault recovery, mandatory signature enforcement, selftest-only verified/unchecked entries, and lock-free module ownership lookup |
| `kernel/module_signature.c` | 320-byte trailer parsing, keyring-mediated key acquisition, and RSA-2048 PKCS#1 v1.5 + SHA-256 verification |
| `kernel/module_keyring.c` | Eight-slot RSA-2048 signing keyring: fingerprint-validated provisioning, certificate-chain import, validity windows and terminal expiry, checksummed persistent store with tombstones, atomic rotation, permanent revocation, verification accounting, audit, and report |
| `kernel/crypto/sha256.c` | One-shot and streaming SHA-256 |
| `kernel/crypto/rsa.c` | Public-only 2048-bit RSA and strict PKCS#1 v1.5 verification |
| `kernel/ns.c` | Namespace registry/proxies, initial namespaces, unshare, user UID/GID mapping, stats |
| `kernel/ipc.c` | Namespace-scoped SysV-style message queues, control commands, stats |
| `kernel/elf.c` | ELF64 validation and segment description |
| `kernel/user.c` | Processes and M49 thread groups, address spaces, ELF loading, atomic exec staging/rollback/commit, bounded argv/env stacks, fork/waitpid with signal status encoding, descriptors including `O_CLOEXEC`, checked copies, signal lifecycle/fork/exec reset, shadow-stack lifecycle and SSP capture, per-process SSBD policy inheritance/teardown, and clone/futex/set_tid_address with per-thread FS/SSP restore and clear-tid join |
| `kernel/signal.c` | Bounded signal engine: per-process dispositions/masks/pending bits, sanitized uncatchable `SIGKILL`/`SIGSTOP`, validated user frame build and `sigreturn` restore, syscall/interrupt-return async delivery, CPL3 fault delivery, default terminate/ignore/stop/continue actions, frame cookies, and statistics |
| `kernel/syscall.c` | Syscall table (85 calls), handlers including `spec_info`/`spec_control`, `attest_quote`/`attest_log`, `revocation_apply`, `execve`, the five M48 signal calls, clone/futex/set_tid_address, and the M50 bind/recursive/read-only/overlay `mount` dispatch, bounded exec-vector copies, async signal delivery hook, speculative-index masks, `nospec_masks` reporting, MSR setup, and statistics |
| `kernel/debug/console.c` | Serial-first, spinlock-serialized console multiplexer |
| `kernel/debug/log.c` | Log-level prefixing |
| `kernel/debug/panic.c` | Panic report and halt/exit |
| `kernel/debug/symbols.c` | Symbol table validation and lookup |
| `kernel/debug/unwind.c` | Frame-pointer capture and trace printing |
| `kernel/drivers/fb_console.c` | Framebuffer text console and pixel helpers |
| `kernel/lib/string.c` | Freestanding memory/string routines |
| `kernel/lib/printf.c` | Formatter |
| `kernel/tests/ktest.c` | Test registration, reporting, exit |
| `kernel/tests/selftests.c` | M0–M54 test order and panic injection hook |
| `kernel/tests/m0_tests.c` | Thirteen M0 boot/library tests |
| `kernel/tests/m1_tests.c` | Fifteen M1 CPU/exception/diagnostic tests |
| `kernel/tests/m2_tests.c` | Nineteen PMM/paging/heap/slab tests |
| `kernel/tests/m3_tests.c` | Ten ACPI/APIC/IRQ/timer tests |
| `kernel/tests/m4_tests.c` | Ten SMP/IPI/scheduler tests |
| `kernel/tests/m5_tests.c` | Five ELF/syscall/ring-3 tests |
| `kernel/tests/m6_tests.c` | Ten VM/VMA/fault/page-cache/COW/reclaim/swap/ring-3 tests |
| `kernel/tests/m7_tests.c` | Fourteen block/VFS/tmpfs/KFS/syscall/ring-3 tests |
| `kernel/tests/m8_tests.c` | Twelve PCI/ECAM/BAR/IRQ/DMA/driver/MSI-X/virtio/display tests |
| `kernel/tests/m9_tests.c` | Six bridge/resource/INTx/IRQ-stress/DMA-stress tests |
| `kernel/tests/m10_tests.c` | Eight DMAR/DMA/fault/IR/hotplug/AER tests |
| `kernel/tests/m11_tests.c` | Fourteen packet-buffer/checksum/stack/loopback/IPv6/fuzz/DHCP/routing/live/DNS/host-forwarded/stress/syscall/ring-3 tests |
| `kernel/tests/m12_tests.c` | Nine module parse/load/relocation/W^X/unload/symbol/fault/limit/init-failure tests |
| `kernel/tests/m13_tests.c` | Nine namespace registry/UTS/user/PID/mount/network/IPC/syscall/ring-3 tests |
| `kernel/tests/m14_tests.c` | Eight EEVDF policy/order/attribute/fairness/weighted/latency/syscall/ring-3 tests |
| `kernel/tests/m15_tests.c` | Ten tracing core/ring/control/scheduler/IRQ/syscall/module/overhead/syscall/ring-3 tests |
| `kernel/tests/m16_tests.c` | Eight container core/lifecycle/isolation/limit/capability/seccomp/ABI/ring-3 tests |
| `kernel/tests/m17_tests.c` | Six chroot/rootfs/rooted-operation/ABI/ring-3 tests |
| `kernel/tests/m18_tests.c` | Seven VMX detection/lifecycle/HLT/EPT/VMCALL/error/reclamation tests |
| `kernel/tests/m19_tests.c` | Nine live-patch/audit/lockdown/gate/hardening tests |
| `kernel/tests/m20_tests.c` | Five user-visible audit snapshot/read, lockdown API, syscall-table/seccomp, and ring-3 tests |
| `kernel/tests/m21_tests.c` | Four boot-lockdown policy, persistent-audit, sync syscall-table/seccomp, and ring-3 tests |
| `kernel/tests/m22_tests.c` | Four audit rotation/retention, streaming-reader, stream syscall-table/seccomp, and ring-3 tests |
| `kernel/tests/m23_tests.c` | Two global stack-canary guard/instrumentation tests plus the kernel-canary-only overflow probe |
| `kernel/tests/m24_tests.c` | Five TLS per-CPU/per-task/module/ABI/userland tests plus the module-canary panic probe |
| `kernel/tests/m25_tests.c` | Five SHA-256, RSA, trailer, loader-enforcement, and ABI tests |
| `kernel/tests/m26_tests.c` | Six KASLR base, relocation, symbol-bias, module-arena, HHDM, and ABI tests |
| `kernel/tests/m27_tests.c` | Six KPTI entry-layout, user-root, isolation, transition, HHDM, and ABI tests |
| `kernel/tests/m28_tests.c` | Six PCID feature-gating, allocator, tagged-CR3, transition, invalidation/fallback, and ABI tests |
| `kernel/tests/m29_tests.c` | Nine CET CPUID/control/decode, shadow-stack map/fork-copy, software vector-21, ring-3 workload, IBT, and ABI tests |
| `kernel/tests/m30_tests.c` | Five rotation roundtrip, ring-3 syscall, user-origin IRQ, thread seed/retire/reseed, and ABI tests |
| `kernel/tests/m31_tests.c` | Six keyring boot/key-2 provisioning, multi-key verification, tamper denial, atomic rotation, permanent revocation, and ABI tests plus the keyring report/audit diagnostics |
| `kernel/tests/m32_tests.c` | Six CPUID/MSR detection and policy, retpoline thunk/call-site, control-writability, IBPB, buffer-clear/VM-entry-flush, and ABI tests plus the speculation diagnostics |
| `kernel/tests/m33_tests.c` | Five typed-target, syscall-target, live-patch, module, and ABI tests plus the CFI diagnostics |
| `kernel/tests/m34_tests.c` | Six Secure Boot parse, policy-matrix, state, audit, lockdown, and ABI tests |
| `kernel/tests/m35_tests.c` | Seven ACPI/CRB, startup, PCR replay, measurement, extend, policy, and ABI tests |
| `kernel/tests/m36_tests.c` | Six certificate, chain, expiry, persistence, store-validation, and ABI tests plus the keyring report |
| `kernel/tests/m37_tests.c` | Seven leaf-canary, coverage-growth, key-subsystem, recursion, per-CPU, module-coverage, and ABI tests plus the final coverage report |
| `kernel/tests/m38_tests.c` | Seven map-isolation, transition, retpoline, exhaustive nospec-mask, dispatch/export, privileged-read probe, and cache-timing calibration tests plus the M38 markers |
| `kernel/tests/m39_tests.c` | Five microcode discovery, policy-parsing, model-floor/override, read-only-report, and ABI tests plus the M39 markers |
| `kernel/tests/m40_tests.c` | Five RSB-shape, RSB-accounting, BHI-decode, BHI-control, and ABI tests plus the M40 markers |
| `kernel/tests/m41_tests.c` | Four probe-harness, Spectre-v1, Spectre-v2, and contract/ABI tests plus the M41 markers; loads, waits for, and validates `/bin/specprobe` |
| `kernel/tests/m42_tests.c` | Five info, control, switch, report, and ABI-transition tests plus the M42 markers; runs `/bin/specprobe` mode 5 and validates its record |
| `kernel/tests/m43_tests.c` | Six AES-GCM/roundtrip, policy, tamper, PCR-mismatch, require, and ABI tests plus the M43 markers |
| `kernel/tests/m44_tests.c` | Six quote-shape, PCR-binding, nonce, log-replay, denial, and ABI tests plus the M44 markers; runs `/bin/attestprobe` and validates its KFS bundle on a ready TPM |
| `kernel/tests/m45_tests.c` | Five import, replay, signature, persistence, and ABI tests plus the M45 markers; runs `/bin/revocationctl` and `/bin/m45module` from a mounted KFS image |
| `kernel/tests/m46_tests.c` | Five production-anchor, test-chain-rejection, rotation, key-policy, and ABI tests plus the M46 markers |
| `kernel/tests/m47_tests.c` | Six basic, argv/env, close-on-exec, atomic-failure, permission/immutable-image, and ABI/leak-accounting tests; loads `/bin/exectest` and validates its scenarios |
| `kernel/tests/m48_tests.c` | Seven delivery, mask/pending/storm, default-action/wait-status, kill-permission/`SIGKILL`, fault-signal, exec-reset/forged-frame, and ABI/leak-accounting tests; loads `/bin/sigtest` in six modes and validates signal statistics |
| `kernel/tests/m49_tests.c` | Seven clone, shared-VM, futex, exit/EAGAIN, multi-CPU-run, TLB-stress, and ABI/leak-accounting tests; loads `/bin/threadtest` in seven modes and validates thread, futex, and per-CPU statistics |
| `kernel/tests/m50_tests.c` | Seven bind-directory/file/namespace, overlay read/copy-up/whiteout, and ABI/leak-accounting tests; loads `/bin/mounttest` in six scenarios, checks mount-table exhaustion and rejection paths, and requires exact-zero mount/superblock/inode/dentry/file deltas |
| `kernel/tests/m51_tests.c` | Six legacy affinity-set, real INTx delivery, MSI/MSI-X affinity, bridge-`_PRT`, fallback, and ABI tests; builds test-only AML fixtures, validates live route restoration, and checks per-CPU delivery counters; M52 adds the separate coverage tests below |
| `kernel/tests/m52_tests.c` | Six collection, edge-coalescing, dump-validation, module-range, normalization, and ABI tests; runs only the collector assertions in COVERAGE builds and checks the inactive contract otherwise |
| `kernel/tests/m53_tests.c` | Seven deterministic-replay, coverage-feedback, syscall-bound, parser-seed, watchdog, triage-minimization, and ABI tests; loads `/bin/fuzz` for the probe in FUZZ builds and checks the inactive view otherwise |
| `kernel/tests/m54_tests.c` | Seven calibrated-TSC performance-probe, user-probe parsing, VFS/tmpfs/TCP/block leak, deterministic report/budget, CI-contract, and ABI tests |
| `include/kernel/acpi_pci.h` | Bus-keyed route structures, bridge/root/swizzle source enum, lookup/dump API, and test-only fixture hooks |
| `include/kernel/irq.h` | GSI/MSI route and affinity structures, mask/destination/delivery APIs, and route report hook |
| `kernel/aes_gcm.c` | AES-256-GCM key expansion, GHASH, AAD encryption/decryption, and constant-time tag comparison |
| `kernel/keyseal.c` | Key-store envelope create/open, boot-policy parsing, TPM seal/unseal orchestration, persistence, audit, and statistics |
| `kernel/attest.c` | Nonce-bound quote-header/payload assembly, PCR selection and digest, TPM/test backend dispatch, serialized generation, log chunking, audit, and statistics |
| `kernel/revocation.c` | `KREVB001` bundle parse/validation, RSA-2048/SHA-256 signature verification, atomic keyring apply, boot seed/apply, status/report, audit, and statistics |
| `kernel/secureboot.c` | UEFI Secure Boot state/audit probe, bounded `db` read and X.509 fingerprint match, observed-anchor classification, production policy, report, and denial reason |
| `include/kernel/secureboot.h` | Secure Boot state/policy/anchor enums, probe/apply/report/anchor APIs, statistics, and the compiled anchor-header contract |
| `include/kernel/aes_gcm.h` | AES-256-GCM context, nonce/tag sizes, and encrypt/decrypt API |
| `include/kernel/keyseal.h` | Envelope layout, policy/state constants, boot application, persistence, and report API |
| `include/kernel/attest.h` | Quote/log limits, backend enum, PCR selection helpers, TPM hook API, test hooks, and report structures |
| `include/kernel/revocation.h` | Bundle layout/limits, revocation-key fingerprint, boot/apply/status API, and report structures |
| `kernel/fs/overlay.c` | Bounded overlay parser, upper-first lookup/readdir, file and parent copy-up, `.wh.`/`.wh..wh..opq` whiteouts, create/mkdir/unlink/rmdir/rename/truncate/setattr/sync, and superblock lifecycle |
| `include/kernel/overlay.h` | Overlay option/layer structures, the four-lower limit, parser, and mount API |
| `kernel/microcode.c` | Intel IA32_BIOS_SIGN_ID discovery, vendor/CPU gating, family/model/stepping floor table, `off`/`warn`/`require` policy, per-CPU observation/agreement, self-test revision override, audit, and report |
| `include/kernel/microcode.h` | Microcode policy/status/info API, MSR 0x8b, table evaluation, and the self-test revision hook |
| `kernel/speculation.c` | CPUID/IA32_ARCH_CAPABILITIES detection, conservative vulnerability policy, per-CPU IA32_SPEC_CTRL/IA32_TSX_CTRL programming, IBPB, VERW exit hooks, L1TF VM-entry flush, RSB fill/accounting, BHI decode/control, the versioned status snapshot, per-process SSBD control/policy helpers, scheduler apply/restore, counters, and report |
| `kernel/arch/x86_64/retpoline.asm` | Fifteen register-specific retpoline thunks for the `-mindirect-branch=thunk-extern` kernel build |
| `kernel/arch/x86_64/rsb.asm` | Bounded 32-call return-stack-buffer fill sequence used on context switch, ring-3 exit, and VM entry |
| `kernel/stack_protector.c` | TLS guard generation, per-CPU/BSP/thread FS binding, ring-3 rotation with reason counters, thread seed/retire, check API, failure attribution, and fail-closed failure path |
| `kernel/instrumentation.c` | Generated `.kfncov` table parse, PIE-bias translation, exact address hash, per-CPU coverage/counters/cache, recursion guard, module text-range registry, prologue probe, and report; M52 adds the separate trace-pc collector below |
| `kernel/coverage.c` | M52 trace-pc collector: range-normalized PCs and `(previous, current)` edges, per-CPU four-way bounded tables, global unique-edge bitmap, module text-range registration, merged sorted dump records, FNV checksum, and loss counters |
| `kernel/fuzz.c` | M53 corpus parser, coverage-view allocation/publication, parser probes, deterministic mutation, edge-set checksum, watchdog, triage minimization/formatting, boot diversion, and driver launch |
| `include/kernel/fuzz.h` | M53 view/corpus/driver constants, corpus/feedback/edgeset/watchdog/triage structures, and kernel API |
| `kernel/perf.c` | M54 calibrated-TSC probe store, phase hooks, cell naming, statistics, synthetic budget comparison, and deterministic `[PERF]`/`perf:` report formatting |
| `include/kernel/perf.h` | M54 probe IDs, sample/budget structures, calibrated-TSC conversion, cell/probe API, and report formatting contract |
| `include/kernel/ci_contract.h` | M54 generated CI contract macros matching `docs/ci-contract.json` |
| `include/kernel/coverage.h` | M52 dump version/magic, table capacities, normalized key encoding, instrumentation attributes, collector/dump API, and test hooks |
| `kernel/arch/x86_64/instrumentation.asm` | ENDBR64 `__cyg_profile_func_enter/exit` stubs that jump to the non-instrumented callback bodies |
| `kernel/tests/m19_livepatch_targets.asm` | Self-test-only five-byte NOP-sled patch targets; excluded from release builds |
| `kernel/tests/m29_cet_targets.asm` | Self-test-only ENDBR-valid/invalid indirect targets and the no-error vector-21 test stub; excluded from release builds |
| `kernel/container.c` | Container pool, namespace composition, private tmpfs root, rootfs seeding, accounting, capabilities, seccomp |
| `kernel/net/` | Packet buffers, checksums, Ethernet/ARP, IPv4/IPv6, ICMP/ICMPv6, UDP, TCP, sockets, DHCP, DNS, and the device/route core |
| `kernel/drivers/e1000.c` | Polled Intel 82540EM e1000 network driver |
| `kernel/main.c` | Boot orchestration, first-statement stack-guard initialization and later BSP rebind, IOMMU placement, namespace/IPC initialization, container initialization, tracing initialization, virtualization initialization, audit/lockdown/live-patch initialization, boot lockdown application, microcode initialization/policy/verification/report, persistent audit sync/rotation/streaming, loadable-module and keyring initialization, keyseal policy application and release boot integration, revocation boot apply/reporting, attestation initialization/reporting, speculation initialization and reporting, CET user-shadow-stack enablement, rotation report, instrumentation initialization, and M39/M40/M41/M42/M43/M44/M45/M46/M47/M48/M49/M50/M51 ordering |
| `kernel/linker.lds` | Base-0 PIE layout, page-aligned `.entry.text`, `PT_DYNAMIC`, `.dynamic` before `.data`, `.got` inputs in `.data`, `__ksymtab` and fixed-size `.kfncov` reservations |
| `tools/gen-symbols.py` | Two-pass link-time runtime symbol table generator |
| `tools/gen-functions.py` | Sorted `.kfncov` function-address table generator for the second link |
| `tools/check-instrumentation.py` | Host audit gate for ENDBR64 and TLS-canary prologues over kernel/module C objects, including the pre-bootstrap M52 callback |
| `tools/coverage-report.py` | M52 dump parser/checksum verifier, ELF trace-pc block and direct-branch reconstruction, `addr2line` symbolization, per-subsystem line/branch report, JSON baseline writer, and tolerance gate |
| `tools/fuzz-run.py` | M53 host campaign runner: corpus packaging, boot/replay/campaign/hang-probe commands, `KEEP` merge, wall-clock budget, crash/timeout triage, restart, and JSON report |
| `tools/make-fuzz-corpus.py` | M53 deterministic seed and hang corpus generator/validator with the shared FNV checksum and bounded container layout |
| `tools/perf-budget.py` | M54 performance-report validator and cell-baseline gate with TCG/KVM tolerances, fail-closed missing baseline/cell handling, synthetic checks, and JSON/report output |
| `tools/ci-contract.py` | M54 CI contract validator, generated-header checker, and workflow consistency self-test |
| `tools/ci-local.sh` | M54 local parity runner for required checks, TCG matrix, coverage, fuzz smoke, evidence hashes, and nightly KVM |
| `tools/check-docs.py` | M54 active-documentation local-link and code-fence checker |
| `tools/check-evidence-hashes.py` | M54 frozen Stage 1 evidence SHA-256 manifest verifier |
| `docs/ci-contract.json` | M54 authoritative CI jobs, required checks, artifacts, fuzz limits, performance settings, and local parity contract |
| `docs/perf-baseline.json` | M54 versioned cell-specific boot/self-test and microbenchmark budget baseline |
| `.github/workflows/ci.yml` | M54 hosted required jobs, self-hosted/nightly KVM job, artifact uploads, and recorded hosted `/dev/kvm` skip |
| `uapi/fuzz.h` | M53 shared read-only view and versioned corpus/entry/syscall-op layout; no syscall and no stable ABI change |
| `.github/workflows/nightly-fuzz.yml` | M54 scheduled/manual nightly fuzz-smoke workflow with bounded `FUZZ=1` campaign and corpus artifact upload |
| `tools/instrumentation-exceptions.txt` | Documented canary exceptions for bootstrap guard machinery, the M30 rotation test, and the pre-bootstrap M52 sanitizer callback |
| `tools/make-initramfs.sh` | Reproducible newc cpio initramfs builder |
| `tools/make-iso.sh` | Installs the kernel and sixteen modules into the hybrid ISO |
| `tools/sign-module.py` | Deterministic RSA-2048/SHA-256 module signer, verifier, and stripper |
| `tools/make-key-certs.py` | Per-build RSA key/certificate fixture generator and canonical certificate-chain header writer |
| `include/kernel/module_certificate.h` | Canonical 608-byte certificate body/signature layout, chain-depth, store, and state constants |
| `include/kernel/nospec.h` | Always-inline branchless `cmpq`/`sbbq` speculative-index mask helpers for syscall dispatch and module export lookup |
| `tools/make-signature-gate.sh` | Builds unsigned or tampered release-like ISOs by replacing only `/boot/m12sample.elf` |
| `certs/m25-test-key.json` | Committed test-only RSA key for reproducible module fixtures; not a production trust anchor |
| `certs/m31-test-key.json` | Committed test-only RSA key-2 rotation/revocation fixture; not a production trust anchor |
| `tools/check-kaslr.py` | Static ET_DYN/PT_DYNAMIC/RELATIVE/DF_1_PIE gate |
| `tools/check-kaslr-logs.py` | Multi-log distinct-base and plus-or-minus module-arena gate |
| `tools/verify-quote.py` | Dependency-free M44 attestation bundle parser and ECDSA/nonce/PCR/log-replay verifier |
| `tools/make-revocation-fixtures.py` | Per-build M45 revocation/module/alternate RSA keys and signed `KREVB001` bundle fixture generator with an OpenSSL fallback |
| `tools/make-prod-key-hierarchy.sh` | Throwaway M46 offline root/intermediate/release/old hierarchy generator and chain verifier under an ignored directory |
| `tools/make-secureboot-anchor.py` | M46 compiled anchor-header generator that accepts one public certificate, records its SHA-256 and subject, and rejects test-labelled production subjects |
| `tools/sign-boot-chain.sh` | M46 hierarchy/key-match check, PE signing, KMODSIG1 module signing, signed chain manifest, and PK/KEK/db enrollment-payload generator with rotation support |
| `tools/make-exec-fixtures.py` | M47 initramfs-only exec fixture generator: copies one user ELF into the good images, sets the `execnoexec` mode, emits a non-ELF and a W\|X `PT_LOAD` image, and seeds the chroot target |
| `tools/m11-peer.py` | Host TCP/UDP echo and DNS peer for the M11 live tests |
| `tools/test-qemu.sh` | QEMU boot harness, swap/KFS/virtio-blk disks, bridge/e1000/ivshmem/IOMMU/root-port/e1000e topology, M11 peer/host-forwarded ports, M12–M54 module paths, KASLR ELF/log gates, instrumentation/coverage markers, KPTI entry/transition, PCID, CET, rotation, keyring/certificate/store, speculation, M38 side-channel/nospec/probe/timing markers, M39 microcode markers and require/require-ok/denial gates, M40 RSB/BHI markers, M41 probe markers, M42 status/control markers, M43 keyseal seal/unseal/fallback/require/tamper/PCR markers, M44 attestation swtpm/bundle/verifier markers, M45 revocation seed/unseal/no-bundle markers and variant-ISO selection, M46 production-anchor/test-rejection/rotation/old-key markers and variant-ISO selection, M47 exec/leak markers and initramfs fixture checks, M48 signal/ABI/leak markers and `/bin/sigtest` checks, M49 thread/futex/SMP/TLB markers and `/bin/threadtest` checks, M50 bind/overlay/ref/leak markers and `/bin/mounttest` checks, M51 affinity/`_PRT`/MSI markers and 383-test/release gates; M52 coverage markers and the 389-test coverage gate; M53 fuzz markers and the 396-test fuzz gate; M54 perf/CI markers and the 403-test gate, `QEMU_CPU` override, VMX capability checks, audit/lockdown/livepatch/TLS-canary/signature release markers, persistent-audit, rotation/streaming, canary, module-canary, boot-lockdown, key-lifecycle, key-store, keyseal, attestation, revocation, secureboot-anchor, speculation-policy, and unsigned/tampered signature gates, input/hotplug/AER monitor injection, result-marker validation |
| `include/` | Kernel headers and freestanding C headers |
| `uapi/syscall.h` | Shared non-Linux syscall ABI for kernel and userland; 85 calls with `spec_info`/`spec_control`, `attest_quote`/`attest_log`, `revocation_apply`, `execve`, the five signal calls, and clone/futex/set_tid_address, frozen M24–M41 bounds at 71, pinned M42/M43 bounds at 73, the M44 bound at 75, the M45/M46 bound at 76, the M47 bound at 77, the M48 bound at 82, and the M49/M50/M51/M52/M53/M54 bound at 85; M50 adds only `MS_RDONLY`/`MS_BIND`/`MS_REC` semantics for `mount`/`umount`, and M51, M52, M53, and M54 add no syscall |
| `uapi/trace.h` | Shared tracing record/category/statistics/control ABI |
| `uapi/spec.h` | Shared M42 192-byte speculation snapshot, SSBD policy, feature, vulnerability, and control ABI for `spec_info`/`spec_control` |
| `uapi/specprobe.h` | Shared M41/M42 probe mode/verdict/reason/result-record ABI; no syscall |
| `uapi/attest.h` | Shared M44 attestation quote header, flag/magic/size limits, log chunk, and kernel-measurement header ABI |
| `uapi/revocation.h` | Shared M45 72-byte revocation status, bundle/entry limits, format version, and syscall argument contract |
| `uapi/kmod.h` | Shared loadable-module ABI and metadata |
| `modules/` | Five separate ET_REL modules, the key-2-signed M31 initramfs fixture, the leaf-signed M36 initramfs fixture, the M45 revocation fixture, plus shared metadata/API headers |
| `user/Makefile` | Separate freestanding userland build |
| `user/entry.asm` | User `_start`, argc/argv handoff |
| `user/exectest.c` | M47 ring-3 `execve` scenarios for success, argv/env bounds, close-on-exec, atomic failure, chroot/permission, and immutable-image truncation |
| `user/sigtest.c` | M48 ring-3 signal scenarios for delivery/register restore, mask/pending/nesting/storm, default actions and wait status, kill permissions and `SIGKILL`, five synchronous faults, and exec-reset/forged frames |
| `user/threadtest.c` | M49 ring-3 clone/TLS/clear-tid, shared-VM, futex ping-pong/timeout/mismatch/cleanup, exit and leader-exit with `EAGAIN`, multi-CPU worker, and TLB-stress scenarios |
| `user/mounttest.c` | M50 ring-3 bind directory/file/namespace, read-only and recursive bind, mount-table exhaustion, overlay read/order/rejection, copy-up with parent creation, and file/opaque whiteout scenarios |
| `user/start.c` | Calls `user_main`, exits through the ABI, and provides the userland `__stack_chk_fail` status-`0x5a` exit |
| `user/init.c` | Ring-3 init checks, writable marker, syscall stress |
| `user/m6test.c` | Ring-3 mmap/demand/file/COW/fork checks |
| `user/m7test.c` | Ring-3 VFS/file/directory/mount/mmap checks |
| `user/m11test.c` | Ring-3 socket/bind/connect/listen/accept/send/recv checks |
| `user/m13test.c` | Ring-3 namespace unshare/UID-GID/UTS/IPC/PID-fork checks |
| `user/m14test.c` | Ring-3 `schedset`/`schedget`, invalid-argument, tick, and fork-inheritance checks |
| `user/m15test.c` | Ring-3 trace controls, bounded reads, overwrite, and fork/exit records |
| `user/m16test.c` | Ring-3 container lifecycle, private root, capability, seccomp, limit, and workload checks |
| `user/m17test.c` | Ring-3 rootfs seeding, chroot resolution, rooted operations, fork inheritance, and denial checks |
| `user/m20test.c` | Ring-3 audit snapshot/read, lockdown get/set/downgrade/invalid, new-user-namespace privilege checks, the M21 `audit_sync` denial probe, the M22 `audit_stream` pointer/index/privilege probes, and the M24 canary-overflow child |
| `user/m29test.c` | Ring-3 CET/shadow-stack workload: canary-protected recursion, fork and data-marker checks, return-mismatch fallback probe, and the `int $21` software vector-21 exit branch; packed as initramfs `/bin/m29test` |
| `user/m30test.c` | Ring-3 rotation workload: eight fixed `getpid` calls for exact syscall-boundary accounting, and an argv[0]-selected IRQ-spin mode that crosses the user boundary without syscalls; packed as initramfs `/bin/m30test` |
| `user/m38test.c` | Ring-3 privileged-read probe: reads `0xffffffff80000000`, which must terminate with vector 14 and status 142; packed as initramfs `/bin/m38test` |
| `user/specprobe.c` | Ring-3 Spectre-v1/v2, contract, and M42 status/control probe with a userspace-only secret/victim/side-channel window, packed 128-byte result record, and TCG no-speculation gate; packed as initramfs `/bin/specprobe` |
| `user/attestprobe.c` | Ring-3 M44 nonce-quote and event-log probe that validates the headers and writes `/m44/attest.bundle`, `/m44/quote.bin`, and `/m44/attest-report.txt`; packed as initramfs `/bin/attestprobe` |
| `user/revocationctl.c` | Ring-3 M45 `apply <path>` / `status` tool over syscall 76 with a packed status line; packed as initramfs `/bin/revocationctl` |
| `user/include/attest_probe.h` | Shared M44 112-byte `M44B` probe-bundle header and record limits |
| `user/initramfs/` | Staged `/etc/motd`, `/bin/hello`, and `/mnt` |
| `user/include/userlib.h` | Inline user-side syscall wrappers |
| `user/user.lds` | User image at `0x400000` with RX/RW segments and the fixed read-only canary page at `0x600000` |
| `third_party/limine/limine.h` | Pinned 0BSD Limine protocol header |
| `third_party/fonts/font8x8_basic.h` | Pinned public-domain 8×8 font |

## Coverage instrumentation ownership

`kernel/coverage.c` owns the runtime collector and `include/kernel/coverage.h`
is its contract. The collector is deliberately outside the M37 function-entry
instrumentation and trace-pc instrumentation: its entry points carry
`no_instrument_function` and `no_sanitize_coverage`, and the callback uses no
stack canary so it can run before the bootstrap `%fs` guard exists. The host
audit lists the callback as a documented canary exception.

Coverage keys are `(range_id << 56) | (offset + 1)`. Range 0 is the kernel
image and its offset is measured from `__kernel_start`; module ranges are
registered by `module_loader.c` with the loaded text start and end and removed
on unload. A dump is only a transport format: it records the runtime base and
the range table so the host tool can rebase kernel and module PCs without
assuming a KASLR slide.

The collector is lossy by construction. Each CPU owns bounded four-way tables;
a full set evicts one way in round-robin order and increments `lost_pcs` or
`lost_edges`. The global unique-edge bitmap is hashed and therefore is a
unique-bit estimate, not a collision-free set. The dump records both loss
counters and the checksum protects the serialized records from truncation.

## Coverage-guided fuzzing ownership

`kernel/fuzz.c` owns the kernel-side corpus parser, coverage view allocation,
parser probes, deterministic mutation, edge-set checksum, watchdog, and triage
minimizer; `include/kernel/fuzz.h` is its contract. `user/fuzz.c` is the
initramfs-only driver and `uapi/fuzz.h` is the shared view/corpus layout. The
host owns campaign orchestration, corpus persistence, timeouts, and reports in
`tools/fuzz-run.py`; `tools/make-fuzz-corpus.py` owns the deterministic seed
and hang corpora.

The view is one physical page mapped at `UAPI_FUZZ_VIEW_BASE` (`0x700000`) and
mapped read-only only into the driver's address space. It carries a magic,
version, active flag, generation counter, unique-edge estimate, bitmap length,
result ring head/count, ABI, a 2,048-byte bitmap, and 64 `(from, to, sequence)`
records. `fuzz_coverage_note_edge()` is called after the M52 collector inserts
a first-seen global edge; it publishes the record with release stores and
increments the generation. The view is instrumentation: it has no syscall
number, no module path, and no write mapping.

The corpus is a little-endian container with a 56-byte header and 8-byte entry
headers. It is bounded to 256 KiB, 256 entries, 512 bytes per input, 100,000
mutation inputs, and 32 mutation rounds. The header carries a seed, flags,
limits,
total size, and a 32-bit FNV-1a checksum over the container with the checksum
field itself skipped. The kernel and user parser compute the same 64-bit FNV
and compare the low 32 bits. Entry kinds are syscall, path, network, ELF,
cpio, KFS, boundary, and hang; flags distinguish raw Ethernet frames from
sockaddr payloads and mark ELF seeds that are safe to execute.

The driver replays seed entries, then performs `max_inputs` deterministic
mutations from the recorded seed. A mutation is retained only when the view
generation advances; retained records carry a kind, flags, and hex data.
Parser seeds for ELF, cpio, KFS, and raw network frames are replayed in the
kernel through the same validators used by the loader, VFS, KFS, and network
paths. Syscall, path, sockaddr, boundary, and safe ELF entries execute in the
driver. Pointer-marked syscall arguments are replaced with bounded scratch
addresses, so mutations exercise pointer validation without gaining arbitrary
kernel access. The driver clears accept/reject/exec flags on `KEEP`, so the
next boot does not turn a mutated input into a parser replay assertion.

The kernel watchdog arms a TSC deadline and is checked between inputs; a
timed-out driver wait prints a timeout triage record and exits. The host
runner is the outer bound: it re-packages the retained corpus into the
initramfs for each boot, kills QEMU at the campaign or per-boot deadline,
records the hanging input, and starts a clean boot from the saved corpus.
Triage minimization is deterministic greedy byte deletion while the `CRSH`
marker and trailing `0x5a` remain, so a minimized record is reproducible and
bounded by `size^2` probes. None of this state is user-writable or exported
through the syscall table.

## Performance budgets and CI ownership

`kernel/perf.c` owns the in-kernel probe store, calibrated-TSC conversion,
cell naming, phase hooks, statistics, synthetic budget comparison, and serial
report formatting; `include/kernel/perf.h` is its contract. The TSC frequency
comes from the Limine boot source when available, then the recorded CPU
frequency, then a documented 1 GHz fallback; the chosen source is included in
every report. Cell identity combines the boot firmware name (`bios`, `uefi`,
`sbi`, or `unknown`) with the CPUID hypervisor name (`kvm`, `tcg`, `native`, or
`other`), so budgets are keyed by firmware and accelerator rather than by one
global number.

`user/perfprobe.c` is the initramfs-only round-trip helper. It measures
`getpid`, `fork`+`waitpid`, and futex wake samples in user space, writes a
bounded binary sample record to `/perfprobe.out`, and exits; the kernel test
validates the record, converts TSC deltas to nanoseconds, records the samples,
and unlinks the file. The VFS, tmpfs, loopback TCP, and virtio-blk probes run
directly in the kernel with reference and descriptor leak checks around them.
Boot-to-idle and self-test phase probes are single-sample records reported
separately from the microbenchmarks.

`tools/perf-budget.py` owns report parsing, schema and sample-count validation,
statistics ordering, aggregate consistency, baseline lookup, and budget
enforcement. `docs/perf-baseline.json` is the versioned cell baseline with
separate phase and microbenchmark budgets and documented TCG/KVM tolerances.
The tool fails closed on a missing baseline or cell and exits 2 on a measured
over-budget result; synthetic self-tests cover both directions.

`docs/ci-contract.json` is the authoritative CI contract and
`include/kernel/ci_contract.h` is generated from it by
`tools/ci-contract.py`. The workflows own hosted job orchestration and artifact
upload: `ci.yml` carries the required push/PR checks plus the self-hosted
nightly KVM job, while `nightly-fuzz.yml` runs the scheduled/manual fuzz smoke
campaign. `tools/ci-local.sh` and `make ci` reproduce the required checks
locally and expose `nightly-fuzz`/`nightly-kvm` modes. `tools/check-docs.py`
validates active documentation links and code fences, and
`tools/check-evidence-hashes.py` verifies frozen Stage 1 evidence manifests.
The performance and CI state is host-side evidence and instrumentation; it has
no syscall, write mapping, module path, or stable-ABI role.

## Ownership boundary after M54

The kernel owns:

- its loaded image at Limine's randomized runtime base, the applied relative
  relocations, the BSP's 64 KiB main stack, and every per-CPU boot, idle,
  and IST stack with its guard page;
- the complete kernel PML4 and every process's minimal user PML4, including
  each root's private kernel-half upper tables, supervisor entry page, IDT,
  per-CPU metadata/IST pages, and scheduler stack mappings;
- the PCID feature state, the 4,096-bit identifier bitmap with PCID 0 reserved
  for the kernel root, each process's identifier and tagged `user_cr3`, and
  the allocation/release/invalidation statistics;
- the CET feature state and CR4/`IA32_S_CET`/`IA32_U_CET` setup on every CPU,
  each process's 16 KiB shadow-stack VMA and pages, each thread's saved SSP,
  and the #CP/shadow-stack accounting counters;
- the live per-CPU GDT/TSS sets and the shared IDT;
- the CPU control bits it explicitly enables on every CPU;
- the per-CPU and per-thread stack-guard values, each CPU's active FS base,
  the legacy global guard, the ring-3 rotation counters and reasons, the
  thread seed/retire state, and each process's user canary page at `0x600000`;
- the generated `.kfncov` table, the PIE-bias-translated address hash, every
  per-CPU coverage bitmap and entry/exit counter, the global unique bitmap,
  the direct-mapped cache, and the module text-range/coverage registry, with
  the separate M52 trace-pc collector below; user processes have no mapping
  of, or handle to, any of this state;
- the M52 trace-pc collector's per-CPU bounded PC/edge tables, last-PC state,
  eviction and recursion counters, the hashed global unique-edge bitmap, the
  dump staging/index buffers, and the registered kernel/module range table;
  the collector observes only in-kernel and loaded-module text and has no
  user-space or on-disk profile interface;
- the M53 fuzz coverage page (view metadata, generation, unique-edge estimate,
  hit bitmap, and first-seen edge ring), corpus/parser scratch buffers, the
  driver process, watchdog/triage state, and the read-only view mapping; the
  page is mapped only into `/bin/fuzz`, has no syscall or write mapping, and
  is instrumentation rather than stable ABI state;
- the M54 calibrated-TSC probe samples, phase timestamps, cell identity, and
  generated CI-contract macros; the probe store is reported over serial and
  has no syscall, write mapping, or stable-ABI role, and CI artifacts and
  performance baselines remain host-side;
- the speculation feature/capability snapshot, the derived vulnerability and
  control policy, each CPU's applied `IA32_SPEC_CTRL`/`IA32_TSX_CTRL` state,
  the buffer-clear and VM-entry flush decisions, the retpoline thunk text, and
  the IBPB/VERW/flush/control counters; the M42 status snapshot and ABI
  version, each process's `ssbd_policy` and its fork/teardown rules, the
  scheduler apply/release/restore decisions and skip accounting, and the
  policy/denial audit records; the M41 probe result-record validation,
  PID-freshness rule, and bounded userspace-target policy, while the probe's
  secret, victim window, and side-channel array remain in the process's own
  userspace address space;
- the M43 key-store envelope format, AES-256-GCM data key and nonce, TPM
  storage/data-key blobs and PCR-policy digest, the selected
  `off`/`auto`/`require` and PCR policy state, the envelope generation and
  authenticated header, and the seal/open/fallback/denial counters; the
  plaintext M36 store remains available under `off` and as the reported
  `auto` fallback, never as a sealed claim;
- the M44 attestation-key handle, public area, and fingerprint, the cached
  PCR-selection and quote scratch state, the quote serialization lock, the TPM
  and synthetic test quote generators, the log-chunking cursors, the
  quote/log/denial counters, and the audit records; the AK is not a
  module-signing key, and the synthetic backend is compiled only into
  self-test kernels and is not reachable from syscall 74;
- the M45 revocation public key and fingerprint, the bundle parse/validation
  and signature scratch buffers, the applied serial and per-slot tombstones,
  the boot seed/apply state, the status/report counters, the revocation
  syscall privilege gate, and the type-52/53 audit records; the persisted
  serial and tombstones live in the M36 key store and its authenticated
  trailer, and the `revocation=seed` copy runs only in the variant ISO;
- the M46 compiled production-anchor subject, kind, and certificate SHA-256
  fingerprint, the bounded UEFI `db` read buffer and parsed X.509 entry count,
  the observed-anchor classification, the `secureboot=production` policy
  decision and denial reason, and the anchor/kind audit flags; the release
  private keys, enrollment payloads, and chain manifests remain host-side
  operator material and are never mapped or reachable from the kernel;
- the VMX capability snapshot, the VMXON frame and CR4.VMXE state, each run's
  16-entry frame tracker with its VMCS/EPT/guest frames, the VMX exit
  statistics, and the CR0/CR4 restoration rules, including leaving VMX enabled
  only when the caller already owned it;
- the PIC remap/mask state, each CPU's LAPIC, one I/O APIC with its
  redirection entries, and the initialized HPET;
- the fixed LAPIC/I/O APIC/HPET MMIO window, the VT-d register window, and the
  page tables backing them;
- the IRQ registry, dispatch counters, LAPIC EOI path, and four IPI vectors;
- the calibrated 100 Hz LAPIC timer on every CPU and the BSP-driven monotonic
  10 ms clock;
- the MP CPU snapshot, per-CPU state via `%gs:0`, AP startup handoff, TLB
  shootdown, and cross-CPU call slots;
- the scheduler's 32-thread table, per-CPU EEVDF run queues and entities,
  idle and boot contexts, static worker stacks, per-thread process/CR3 state,
  nice/slice/deadline state, and scheduling statistics;
- the static 2 MiB module arena and its kernel-owned copies of the Limine
  modules, including `/boot/init.elf`, `/boot/m6test.elf`, `/boot/m7test.elf`,
  `/boot/initramfs.cpio`, `/boot/m11test.elf`, `/boot/m13test.elf`,
  `/boot/m14test.elf`, `/boot/m15test.elf`, `/boot/m16test.elf`,
  `/boot/m17test.elf`, `/boot/m20test.elf`, `/boot/initramfs.cpio` with
  `/bin/m29test`, `/bin/m30test`, `/bin/m38test`, `/bin/specprobe`,
  `/bin/attestprobe`, `/bin/revocationctl`, `/bin/m45module`, and
  `/etc/revocations.bundle`, the
  key-2-signed `/bin/m31module`, and the
  leaf-signed `/bin/m36module`, and the five
  `/boot/m12*.elf` module images;
- the loadable-module region at its boot-time plus-or-minus 512 MiB anchor,
  its eight slots and
  guard pages, the loader/export tables, per-module refcounts and statistics,
  the guarded-call recovery state, and every mapped module page;
- the eight-slot module-signing keyring, including every slot's id, state,
  modulus, fingerprint, issuer link, chain depth, and validity window, the
  trusted/revoked/expired gauges, the certificate/store counters, the
  provision/rotation/revocation/verification counters, and the
  key-lifecycle/expiry/store audit records;
- the 16-entry process table, per-process PML4s and user page-table
  hierarchies, VMA arrays, descriptor tables, COW/fork state, and
  `waitpid` lifecycle;
- the ELF loader, eagerly loaded image pages, demand-paged stack, checked
  user-copy helpers, syscall MSRs, and the 76-call table;
- the tracing facility: per-CPU 64-record rings, the global sequence counter,
  the trace lock and enable state, category/per-CPU statistics, and the
  tracepoint call sites;
- the audit ring and every record it retains, the persistent audit log and its
  rotation/retention chain, boot-id and sync/stream state, the live-patch
  registry and its
  site bytes/installed state, the lockdown level and transition/denial
  counters, the user-visible audit/lockdown syscall privilege checks, and the
  text-alias write and AP-quiescence path used by patching;
- the namespace registry, 16 `nsproxy` objects, six permanent initial
  namespaces, per-process namespace membership, user UID/GID mappings, UTS
  names, PID counters/maps and pending namespaces, mount namespace records,
  network namespace tags/loopbacks, and IPC namespace queue ownership;
- the container pool, per-container namespace/private-root/capability state,
  limit accounting and hit counters, seccomp masks, rootfs seed state, and the
  container syscalls;
- the per-process chroot anchor, its dentry references, the rooted `_at`
  resolution path, and the depth-clamped `..` handling;
- the VFS pools, dentry cache, mount tree, path resolver, permission checks,
  and regular-file page caches;
- the tmpfs root and mounts, initramfs parser, block-device registry, and the
  persistent KFS with its journal, replay, and fsck;
- the VM page cache, managed-page descriptors, clock reclaim, reverse lookup,
  and swap slots;
- the ATA PIO driver, both ATA disks, the RAM block devices, the virtio-blk
  `vda`/`vdb` devices, and the selected swap backend;
- the static PCI device registry, hierarchical bridge scan, configuration-space
  access (ECAM or CF8/CFC), BAR sizing, the 256 MiB resource pool (128 MiB
  non-prefetchable plus 128 MiB prefetchable), the 128 MiB PCI MMIO mapping
  window, and its uncached/NX mappings;
- the ACPI `_PRT` route table, GSI-link resolution, bridge swizzling, and the
  I/O APIC redirection entries programmed by `irq_route_gsi()`;
- the PCIe slot capability/control/status state, hotplug reporting and rescan
  path, AER capability/severity state, and AER recovery path;
- the VT-d root/context tables, identity and restricted domains, second-level
  page tables, queued-invalidation ring, interrupt-remap table, IRTE bitmap,
  and the 4 KiB IOMMU register window;
- the PCI driver table, bind/unbind state, MSI/MSI-X capabilities and table
  programming, IRTE-aware MSI address programming, and the IRQ vector bitmap;
- the coherent DMA region table and every virtqueue, descriptor ring, and
  device buffer allocated through it;
- the virtio-blk, virtio-net, virtio-input, and framebuffer display drivers
  and the class-`0x03` display registry;
- the physical frame allocator over Limine's memory map, including the
  kernel image, frame 0, ACPI, framebuffer, and non-usable reservations;
- the 8 MiB heap and its slab caches;
- COM1 output, the locked framebuffer text console, panic reporting, the
  unwinder, and the generated symbol table.

Limine's boot data no longer owns anything the kernel needs: the values are
copied into `.bss` before `bootloader-reclaimable` frames are released, the
module bytes are copied into the static arena, and the live MP records are
detached only after every AP has switched to kernel CR3, stacks, GDT/TSS, and
per-CPU state. ACPI tables, the LAPIC, the I/O APIC, and the HPET are accessed
through the HHDM or the fixed MMIO windows; the bootloader stack is abandoned
and its reclaimable pages are returned to the PMM.

The kernel runs in ring 0 on the complete kernel PML4 and supports multiple
CPL3 processes and thread groups on any online CPU, each with its own minimal user PML4 and VMAs. The legacy PIC remains fully masked. Device
interrupts arrive through MSI/MSI-X messages to the LAPIC, remapped through
VT-d IRTEs when IR is available, and, for explicitly routed legacy INTx lines,
through I/O APIC redirection entries programmed by `irq_route_gsi()`; the M9
e1000 test uses GSI 21. M51 adds
per-bridge `_PRT` routing with bridge/root/swizzle source tracking and bounded
legacy-GSI/MSI/MSI-X affinity. ACPI PCI hotplug `_PRT` reparse, dynamic
resource rebalancing, GSI sharing/refcounting, automatic IRQ balancing or
isolation, streaming DMA/scatter-gather, `pivot_root`, mount propagation, and
complete container isolation remain later work. Stage 13 has now closed the
execution, mount, IRQ, coverage, fuzzing, and performance/CI portions in
M47–M54. M43 landed the sealed key store, M44 added nonce-bound remote
attestation, M45 added signed revocation distribution, M46 added production
Secure Boot key handling, M47 added atomic `execve`, M48 added the bounded
signal engine, M49 added thread groups, futexes, and multi-CPU user execution,
M50 added reference bind mounts and bounded overlays, and M51 added interrupt
affinity and per-bridge `_PRT`. The
M19–M54 security
controls are
likewise scoped: hardware-verified
CET execution on this host, CFI beyond ENDBR, targeted remote PCID shootdowns,
per-process kernel-half randomization,
per-thread userland canaries or a
user TLS ABI, stack-clash protection, a live enhanced-IBRS/no-RSBA RSB-skip
path, a successful live `BHI_DIS_S` write, hardware RSB-depth or predictor
measurement, microcode loading or blob verification, an exhaustive Intel model table or
vulnerability-specific patch guarantee, AMD-specific alternatives, per-thread STIBP, heterogeneous per-CPU
speculation detection, speculation performance measurement, an
attack-resistance proof, a general mitigation switch, persistent speculation
policy, a hardware key root, an online revocation distribution service, TPM
provisioning or anti-rollback sealed storage, a remote attestation service or
vendor AK chain, or a
user-visible provisioning/rotation ABI, signed
boot policy, KASLR entropy guarantees, physical/userland/stack randomization,
time-based or configurable audit rotation, compressed/remote audit sinks,
integrity chaining or signatures, secure deletion, partial-rotation repair,
syscall-wide auditing, wider seccomp masks,
patch modules,
per-task live-patch consistency, `stop_machine` semantics, unwinder metadata
updates, automatic rollback on a later fault, and a general exploit-regression
suite beyond the bounded M41 userspace probes are not implemented. The VFS,
tmpfs,
initramfs, block layer, KFS, PCI core, bridge/resource allocator, ACPI `_PRT`
router, PCIe hotplug/AER path, VT-d tables, driver core, virtio/display
drivers, namespace registry, IPC queue table, module region, export table,
loader state, VMX/EPT state, audit ring, live-patch registry, and lockdown
policy are owned by the kernel, but their limits are those listed above.
The heap, PMM, slab, and DMA allocators are not concurrency-safe, and no
interrupt handler allocates; the VM, VFS, namespace, IPC, and module-loader
paths have their own IRQ-safe locks. The EEVDF scheduler has no load
balancing, migration, CPU affinity mask, real-time/deadline class, or sleep
queues, and a maximum of 32 pinned threads. The static CPU limit is eight (four
tested). Stage 6 is complete as of M10; Stage 7 is complete as of M11; M12
completes the loadable-module milestone, M13 the namespace/SysV-queue
milestone, M14 the EEVDF scheduler milestone, M15 the tracing milestone, M16
the container-core milestone, and M17 the filesystem-view milestone; Stage 8 is
complete for the recorded scope, and Stage 9 is complete for the recorded
container and filesystem-view scope. M18 completes Stage 10 for the recorded
Intel VT-x/EPT scope. M19 begins Stage 11 with live patching, audit, lockdown,
and hardening self-tests for the recorded scope, M20 adds the user-visible
audit/lockdown ABI and fail-closed seccomp boundary, M21 adds the boot-time
lockdown parameter and persistent audit storage, M22 adds bounded
rotation/retention and streaming retrieval, M23 adds the global compiler
stack-canary scope, M24 adds the TLS per-CPU/per-task/userland/module
canary scope, M25 adds mandatory RSA-2048/SHA-256 module signatures, M26
adds kernel-image KASLR through a relocated PIE, M27 adds KPTI with
minimal per-process user roots, M28 adds dual-feature-gated PCID tagging, M29
adds supervisor CET-IBT and per-process user CET shadow stacks with a tested
no-CET fallback, M30 adds ring-3 TLS guard rotation with thread
seed/retire lifecycle, M31 adds the module-signing keyring with
provisioning, atomic rotation, and permanent per-boot revocation, M32 adds
retpoline indirect branches with CPUID/MSR-gated IBRS/IBPB/STIBP/SSBD, TSX
disable, VERW buffer clearing, and L1TF VM-entry flushes, M33 adds typed
forward-edge CFI, M34 adds UEFI Secure Boot discovery with a fail-closed
policy and test-signed chain, M35 adds TPM 2.0 CRB measured boot, M36 adds
certificate-chain verification, validity windows, and a persistent key store,
M37 adds exhaustive function-entry instrumentation with a host audit gate,
M38 adds the consolidated side-channel regression suite, M39 begins Stage 12
with Intel microcode revision discovery, a recorded model-floor table, and the
`off`/`warn`/`require` fail-closed policy, M40 adds bounded RSB filling and a
conservative BHI policy, M41 adds the initramfs-only userspace Spectre-v1/v2
exploit-regression harness with its explicit TCG `no-speculation` contract,
M42 adds the ABI 73 status/control surface with per-process SSBD
policy, scheduler apply/restore, and probe mode 5, M43 adds the
TPM-sealed key store with AES-256-GCM, PCR 7/10 policy, and fail-closed
`keyseal=require`, M44 adds the ABI 75 nonce-bound attestation quote and
event-log ABI with a host verifier, M45 adds the ABI 76 signed revocation
bundle, boot apply, persistent tombstones, and syscall, M46 adds
production Secure Boot anchor verification, a production-only policy, and
rotation/enrollment tooling, and M47 adds the ABI 77 atomic `execve` path with
bounded vectors and immutable image pages, M48 adds the ABI 82 bounded signal
engine with per-process dispositions/masks/pending bits, validated frames, a
restorer trampoline, default actions, and wait-status encoding, M49 adds
the ABI 85 thread group with per-thread state, clone/futex/set_tid_address,
clear-tid join, and multi-CPU user execution, M50 adds bind mounts with
recursive and read-only views plus bounded overlays with copy-up and
whiteouts, and M51 adds per-bridge `_PRT` routing, bridge/root/swizzle source
tracking, and bounded legacy-GSI/MSI/MSI-X affinity while keeping the ABI at
85; Stage 11 is
**COMPLETE** for
its recorded scope and Stage 12 is **COMPLETE** for its recorded scope, and
Stage 13 is **COMPLETE** for the recorded scope with M43, M44, M45, M46, M47, M48, M49, M50, M51, M52, M53, and M54 complete.
Modules
execute in ring 0 and
the guarded fault path is recovery, not isolation.

## Stage 13 ownership

Stage 13 is **COMPLETE** for the recorded scope. M43 adds the sealed key-store envelope and
AES-GCM data key plus the TPM PCR policy and unseal state; M44 adds the
attestation key, quote serialization, and log retrieval; M45 adds the
revocation bundle/serial/tombstone state and offline revocation-key anchor;
M46 adds the compiled production-anchor fingerprint, the bounded `db` parse
state, the observed-anchor classification, and the production policy decision;
M47 adds the staged exec address space, bounded vector buffers, the
close-on-exec descriptor rule, and the immutable private image pages; M48 adds
the per-process dispositions, masks, pending bits, active-frame pointer and
cookie, and the fixed restorer page, and the signal frame/`sigreturn`
validation path; M49 adds the shared thread group and per-thread records, the
futex waiter table, clear-tid join words, and per-thread FS/SSP restore; M50
adds the bind view over a source superblock/dentry tree, the read-only mount
view, the overlay layer stack and upper/work binding, copy-up state, whiteout
names, and opaque-directory state; M51 adds the bus-keyed `_PRT` table, bridge
association and route-source state, per-GSI affinity masks/destinations, the
MSI/MSI-X vector binding table, and per-CPU delivery counters; M52 adds the
per-CPU trace-pc PC/edge tables, global unique-edge bitmap, dump staging
buffers, and module text-range registry; M53 adds the read-only fuzz coverage
view, first-seen edge ring, bounded corpus/parser buffers, driver process, and
watchdog/triage state in FUZZ builds only; M54 adds the calibrated-TSC probe
records, phase timing, cell identity, and generated CI-contract macros. All
Stage 13 additions are complete for the recorded scope:

| Workstream | Milestones | New state the kernel owns or would own |
| --- | --- | --- |
| A — Key management and attestation | M43–M46 | **M43 complete:** the sealed key-store envelope and AES-GCM data key, TPM PCR policy and unseal state. **M44 complete:** the endorsement-hierarchy attestation key and public area, quote serialization/scratch state, and TCG2/kernel log chunk cursors. **M45 complete:** the revoking serial and per-slot tombstones in the authenticated store trailer, the compiled-in offline revocation-key fingerprint, bundle parse/apply scratch state, and the boot/syscall apply paths. **M46 complete:** the compiled production-anchor subject/fingerprint, bounded UEFI `db` read/parse state, observed-anchor classification, and the production policy/denial decision |
| B — General-purpose kernel | M47–M51 | **M47 complete:** the staged exec address space, bounded argv/env vectors, close-on-exec descriptor rule, and immutable private image pages. **M48 complete:** per-process dispositions, blocked masks, pending bits, frame cookie/active frame, and the fixed restorer page. **M49 complete:** the shared thread group and per-thread records, the futex waiter table, clear-tid join words, and per-thread FS/SSP restore. **M50 complete:** bind views over referenced superblocks/dentry trees, read-only mount state, the bounded overlay layer stack and upper/work binding, copy-up state, whiteout names, and opaque-directory state. **M51 complete:** the bus-keyed bridge/root `_PRT` table, bridge association and route-source state, per-GSI affinity masks/destinations, MSI/MSI-X bindings, and per-CPU delivery counters |
| C — Assurance and automation | M52–M54 | **M52 complete:** coverage instrumentation tables, normalized PC/edge records, the global unique-edge estimate, dump staging/checksum state, and registered module text ranges. **M53 complete:** the read-only fuzz coverage view, first-seen edge ring, bounded corpus/parser buffers, driver process, and watchdog/triage state in FUZZ builds only. **M54 complete:** calibrated-TSC probe records, cell identity, phase timing, and generated CI-contract macros; performance baselines and CI artifacts remain host-side |

The detailed scope, test ranges, gates, evidence, and non-claims are in
[`STAGE13_PLAN.md`](STAGE13_PLAN.md). A planned row does not change the
current ownership or isolation claims.
