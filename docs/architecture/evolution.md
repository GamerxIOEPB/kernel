# Architecture evolution

This page records how the kernel architecture grew milestone by milestone. For the current subsystem design, start at the [architecture overview](README.md).

## Scope

## M1: CPU state, exceptions, and diagnostics

M1 built on the M0 boot foundation and took ownership of the CPU structures
needed for controlled fault handling — the GDT, TSS, IST stacks, IDT, and the
exception entry path — plus structured diagnostics, a frame-pointer unwinder, a
generated runtime symbol table, and a framebuffer text console.

## M2: Physical memory, paging, heap, and slab

M2 added kernel-owned memory management: a physical frame allocator over the
Limine map, kernel-owned 4-level page tables with W^X/NX policy and guard pages,
an 8 MiB heap, and page-backed slab caches. It also snapshots bootloader data
before reclaiming bootloader memory.

## M3: ACPI, APIC, HPET, and timers

M3 added interrupt and time ownership: validated ACPI discovery, a fixed
LAPIC/I/O APIC/HPET MMIO window, xAPIC enablement, I/O APIC masking, HPET
initialization, an IRQ registry and dispatch path with LAPIC EOI, a calibrated
100 Hz LAPIC timer, and a monotonic 10 ms clock.

## M4: SMP, IPIs, and scheduler

M4 adds application-processor and scheduling ownership: Limine MP startup,
per-CPU state addressed through `%gs:0`, per-CPU GDT/TSS/IST and boot/idle
stacks with guard pages, four IPI vectors, synchronous TLB shootdowns wired
into page-table changes, cross-CPU calls, spinlocks and atomics, and a
preemptive per-CPU scheduler (round-robin in M4, replaced by EEVDF in M14).
Four CPUs are tested; the static limit is eight.

## M5: Ring 3, syscalls, ELF, and init

M5 adds user-mode ownership: a Limine module snapshot for a separately built
init ELF, ELF64 validation and loading into user pages, a fixed user stack,
U/S propagation through the page tables, checked user copies under SMEP/SMAP,
a `syscall` entry path and custom five-call ABI, one pinned ring-3 init thread,
and process-only termination for CPL3 faults.

## M6: VMAs, demand paging, COW fork, reclaim, and swap

M6 added virtual-memory and process ownership: per-process PML4s, a 16-entry
process table,
VMAs, `mmap`/`munmap`/`mprotect`, demand-zero and file-backed paging, a
`memfd`-backed page cache, COW `fork`, `waitpid`, managed page descriptors,
clock reclaim, and an ATA swap device. The separate userland now builds
`init.elf` and `m6test.elf`; both are Limine modules and neither is linked into
the kernel.

## M7: VFS, tmpfs/initramfs, block devices, and KFS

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

## M8: PCI, drivers, virtio, DMA, and display

M8 adds PCI and device-driver ownership: PCI enumeration through legacy
CF8/CFC and the ACPI MCFG ECAM window; BAR discovery, sizing, and mapping into a
kernel MMIO window; a static driver registry with match/probe/remove and
bind/unbind; an IRQ vector allocator; MSI and MSI-X programming; a coherent DMA
allocator; legacy and modern virtio PCI transports; virtio block, network, and
input drivers; and a framebuffer display driver bound to the Limine
framebuffer. The block driver registers `vda` and the release path prefers it
over `ata1`. The separate userland is unchanged.

## M9: PCI bridges, resource assignment, and INTx routing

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

## M10: PCIe hotplug, VT-d, and AER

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

## M11: Networking and sockets

M11 adds network ownership: a poll-driven Ethernet/IP stack with a fixed packet
pool and software checksums; ARP; IPv4 and IPv6; ICMP/ICMPv6 echo; UDP and a
minimal in-order TCP; a socket layer with 24 IPv4/IPv6 stream and datagram
sockets; loopback; virtio-net and a polled e1000 driver; DHCP and DNS clients;
a longest-prefix route table; syscalls 29–37; a ring-3 `m11test.elf`; and
deterministic frame fuzzing plus socket/TCP stress. The separate userland now
builds `init.elf`, `m6test.elf`, `m7test.elf`, and `m11test.elf` plus
`initramfs.cpio`; all five are Limine modules and none is linked into the
kernel.

## M12: Loadable modules

M12 adds loadable-module ownership: a shared `.kmod_info` metadata ABI, an
ELF64 `ET_REL` parser and section layout, ten x86-64 relocation types, a fixed
versioned kernel export table, module export lookup, load/unload and reference
lifecycle, eight guarded 4 MiB module slots with page-granular W^X, and
ring-0 fault recovery for guarded module init, exit, and call frames. Five
separate test modules are built from `modules/` and installed as Limine
modules; none is linked into the kernel. This is the module milestone of
Stage 8, not the whole stage.

## M13: Namespaces and SysV IPC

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

## M14: EEVDF scheduler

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

## M15: Tracing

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

## M16: Containers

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

## M17: Filesystem views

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

## M18: Intel VT-x/EPT virtualization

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

## M19: Live patching, audit, lockdown, and hardening self-test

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

## M20: User-visible audit/lockdown ABI and seccomp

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

## M21: Boot lockdown and persistent audit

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

## M22: Audit rotation and streaming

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

## M23: Global compiler stack canaries

M23 delivered the compiler stack-canary portion with one global guard. Kernel
and module objects were then built with `-fstack-protector-strong
-mstack-protector-guard=global
-mstack-protector-guard-symbol=__stack_chk_guard` (M37 later upgraded
kernel and module C objects to `-fstack-protector-all`); the compiler emits a load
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

## M24: TLS stack canaries

M24 extends that compiler-canary scope to TLS per-CPU/per-task guards,
userland, and an exercised module canary. Kernel and module objects then built
with `-fstack-protector-strong -mstack-protector-guard=tls
-mstack-protector-guard-reg=fs` (M37 later changed the kernel/module build to
`-fstack-protector-all`), so the compiler read and checked `%fs:0x28`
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
final text instruction. The legacy global `__stack_chk_guard` remained fixed
for older global-guard modules; M37 and the coverage hook later extended the
export table beyond the M24 seven symbols, while `m12sample` exported ten
functions and had 25 relocations. User programs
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

## M25: Mandatory module signatures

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

## M26: KASLR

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

## M27: KPTI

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

## M28: PCID/ASID tagging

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

## M29: CET-IBT and shadow stacks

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

## M30: TLS canary rotation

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

## M31: Module-signing key lifecycle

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

## M32: Speculative-execution mitigations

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
thunks and do not consume a slot in the kernel export whitelist.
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

## M33: Typed forward-edge CFI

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

## M34: Secure Boot discovery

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

## M35: Measured boot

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

## M36: Certificate-chain key store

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

## M37: Exhaustive instrumentation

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

## M38: Side-channel regression suite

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

## M39: Microcode revision policy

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

## M40: RSB filling and BHI policy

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

## M41: Userspace exploit-regression harness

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

## M42: Speculation status/control ABI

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

## M43: TPM-sealed key store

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

## M44: Remote attestation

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

## M45: Signed revocation bundles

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

## M46: Production Secure Boot keys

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

## M47: Atomic ELF64 execve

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

## M48: Process signals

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

## M49: Thread groups and futexes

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

## M50: Bind mounts and overlays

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

## M51: Interrupt affinity and PCI routing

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

## M52: Symbolized coverage

M52 adds a separate `COVERAGE=1` build (`build/coverage`) with
`-fsanitize-coverage=trace-pc` and `-g` debug information while leaving
ordinary self-test and release flags unchanged. `kernel/coverage.c` normalizes
each PC to `(range_id << 56) | (offset + 1)` against `__kernel_start` or a
registered module text range, records `(previous, current)` edges in bounded
per-CPU four-way tables with round-robin eviction, and hashes newly inserted
edges into a global unique-edge bitmap. `__sanitizer_cov_trace_pc` is exported
to modules only in coverage builds. A versioned, checksummed serial dump
reports the build ID, runtime base, range table, sorted PC and edge records,
and loss counters; `tools/coverage-report.py` recovers the instrumented block
universe from ELF call sites and direct conditional branches, symbolizes with
`addr2line`, and emits Markdown plus JSON baseline checks. The suite grows to
389 tests (tests 384–389), and the ABI stays at 85.

## M53: Coverage-guided fuzzing and triage

M53 adds a separate `FUZZ=1` build (`build/fuzz`) that forces
`SELFTEST=1` and `COVERAGE=1`, links the M52 collector, and packages the
initramfs-only `/bin/fuzz` driver plus `/etc/fuzz/corpus`; it adds no syscall
or Limine module and keeps ABI 85. One 4 KiB coverage view at `0x700000` is
mapped read-only into the driver process: it carries a generation
counter, the M52 unique-edge estimate, a 16,384-bit hit bitmap, and a
64-record first-seen edge ring. `kernel/fuzz.c` owns the bounded corpus parser
(256 KiB, 256 entries, 512 bytes per input, 100,000 mutation inputs, and 32
mutation rounds), parser probes, deterministic mutation, edge-set checksum,
TSC watchdog, and byte-deletion triage minimizer; `user/fuzz.c` replays seeds
through the same ELF, cpio, KFS, and network validators and executes bounded
inputs. `tools/fuzz-run.py` re-packages the retained corpus into each boot,
enforces timeouts, records crash and timeout triage, restarts from the saved
corpus, and writes `campaign.json`; `tools/make-fuzz-corpus.py` generates and
validates the seed and hang corpora. The suite grows to 396 tests (tests
390–396).

## M54: Performance budgets and CI automation

M54 adds calibrated-TSC performance probes in `kernel/perf.c` and
`include/kernel/perf.h` for boot-to-idle, self-test duration, `getpid`,
`fork`+`waitpid`, futex wake, VFS open/stat/read, tmpfs write/read, loopback
TCP round-trip, and a virtio-blk read. The initramfs-only `/bin/perfprobe`
measures the user round trips; the kernel runs the rest and emits
deterministic `[PERF]` JSON records and one aggregate `perf:` line. A versioned
`docs/perf-baseline.json` holds cell-specific TCG/KVM budgets checked by
`tools/perf-budget.py`, which fails closed on missing baselines or cells and
exits 2 on an over-budget measurement. `docs/ci-contract.json` and the
generated `include/kernel/ci_contract.h` define seven jobs with four required
checks (`build`, `docs`, `tcg-matrix`, `coverage`), plus non-required
`fuzz-smoke` and `evidence-hashes` jobs and a self-hosted `nightly-kvm` job
that requires `/dev/kvm`. `.github/workflows/ci.yml` and
`.github/workflows/nightly-fuzz.yml` orchestrate hosted and nightly runs, while
`tools/ci-local.sh` and `make ci` reproduce the required checks locally. The
suite grows to 403 tests (tests 397–403), and the ABI stays at 85.

## Recorded non-claims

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
adds a per-process chroot root over it; M50 later adds reference bind mounts
and a bounded overlay, but there is no general image layering or
`pivot_root`. CPU time is charged only on the 100 Hz tick to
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
numbers above the current `UAPI_SYSCALL_MAX` (85) return `-ENOSYS`.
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
dependency graph, symbol namespace, automatic dependency loading, or
load-address randomization; M25 makes RSA-2048/SHA-256 module signatures
mandatory, and M31/M36/M43/M45 add the keyring, certificate/key store, TPM
sealing, and signed revocation lifecycle. The relocation set is fixed at the
ten types below, the kernel export table has nine unconditional version-1
functions plus `__sanitizer_cov_trace_pc` under `CONFIG_COVERAGE`, and module
exports are capped at 16. The module region is eight 4 MiB slots with one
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
TLS ABI, thread-directed signals, robust futexes, thread affinity masks,
thread migration, user huge pages, or page migration. M49 runs user threads on
any online CPU (assigned at creation), M51 adds bounded interrupt affinity
masks for legacy GSIs and MSI/MSI-X vectors, and M27/M28 confine CR3 writes to
the ring-3 entry/return assembly. The VFS accepts absolute paths only and has no symlinks,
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
production Secure Boot key handling, M47 adds atomic ELF64 `execve`,
M48 adds bounded process signals, M49 adds bounded thread groups and
futexes, M50 adds reference bind mounts and bounded overlays, M51 adds
per-bridge `_PRT` routing and bounded interrupt affinity, M52 adds symbolized
coverage, M53 adds coverage-guided fuzzing and triage, and M54 adds
calibrated-TSC performance budgets and CI automation, so
Stage 11 is **COMPLETE**
for its recorded scope and Stage 12 is **COMPLETE** for its recorded scope,
and Stage 13 is **COMPLETE** for the recorded scope with M43, M44, M45, M46, M47, M48, M49, M50, M51, M52, M53, and M54 complete.
The kernel and system are still not general-purpose or Linux-compatible.
