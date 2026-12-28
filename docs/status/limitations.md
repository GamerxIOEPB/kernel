# Limitations

This page records the source-verified limits and explicit non-claims for the
current tree at M54. Items below are real code or recorded behavior, but they
are deliberately not claimed as complete features. For verification records,
see the [status overview](README.md); for milestone scope, see the
[Stage 13 plan](../plans/stage13.md).

## Partial / limited

- **Interrupts:** the LAPIC and one I/O APIC are initialized, and every CPU
  runs a 100 Hz LAPIC timer. MSI/MSI-X messages to the LAPIC use vectors
  `0x50`–`0xDF` from a bitmap allocator. Legacy INTx routing through
  `irq_route_gsi()` programs a single I/O APIC redirection entry with the
  resolved level/active-low flags; the legacy PIC remains fully masked. M51
  parses root and per-bridge `_PRT`/`PRTA` tables into a 256-route table and
  selects bridge, root, or swizzle routes, but GSI sharing is not supported,
  each GSI maps to one route, and legacy INTx is not remapped by VT-d.
  Bounded legacy-GSI and MSI/MSI-X affinity records a CPU mask and programs
  the lowest online CPU; there is no migration, automatic balancing, or
  per-vector MSI-X affinity. VT-d interrupt remapping covers MSI/MSI-X through
  a 256-entry IRT and xAPIC destinations, but it does not validate source IDs,
  support x2APIC/EIM destinations, or remap legacy INTx. There is no bottom
  half, deferred-work, or IRQ-thread mechanism. IDT gates are interrupt gates,
  so handlers do not nest. Console output is serialized by a global spinlock,
  but the heap, PMM, slab, DMA, and most other subsystems are not generally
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
  space, descriptor table, VFS root, namespace set, credentials, and
  signal-disposition set; tid, scheduler slot, user stack, registers, FS base,
  blocked mask, thread pending set, active signal frame, and CET shadow-stack
  window are per thread. `clone` accepts only the raw
  `CLONE_VM | CLONE_FS | CLONE_FILES | CLONE_SIGHAND | CLONE_THREAD` subset
  plus optional `CLONE_SETTLS` and `CLONE_CHILD_CLEARTID`; there is no
  `vfork`, `posix_spawn`, pthreads library, full TLS ABI, or thread-directed
  signal syscall. A 64-entry futex table implements aligned 32-bit wait/wake
  with nanosecond timeouts capped at 86,400 seconds, but no robust futexes,
  priority inheritance, requeue, or waitbits. `waitpid` is a spin-wait and
  only reaps the caller's direct children; process groups and sessions are
  absent. PIDs are assigned when a process starts, with no reuse policy beyond
  the static pool. User threads are assigned to an online CPU at creation and
  are not migrated or load-balanced across CPUs; affinity masks and real-time
  classes are absent. `fork` and `execve` from a group with more than one live
  thread return `-EAGAIN` without changing the image. M13 adds uid/gid
  credentials and a single-id user-namespace mapping, but there are no
  supplementary groups, capability sets, or full POSIX credential rules.
  Signals are bounded to 1–31 with process-shared dispositions; there are no
  real-time signals, `siginfo`/`SA_SIGINFO`, alternate stacks, `ptrace`, core
  dumps, process groups, or job control, and `kill` accepts positive PIDs only.
  `execve` accepts only regular `ET_EXEC` images with an execute bit (even for
  uid 0), copies the image into immutable private pages, bounds argv/env to 16
  entries of 128 bytes each (1 MiB image cap), supports `O_CLOEXEC`, and rejects
  interpreters, dynamic linking, non-`ET_EXEC` images, setuid transitions,
  vectored exec, and POSIX `ARG_MAX` semantics. The user image window is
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
  limited to the fixed three-page LAPIC/I/O APIC/HPET window, the 4 KiB VT-d
  register window, and the fixed 128 MiB PCI BAR window; there is no general
  `ioremap`/`vmalloc`, and BAR mappings are never unmapped or reused. Each
  process has a minimal user PML4 with private kernel-half upper-level tables;
  destroying it frees the user hierarchy and those private tables but never
  kernel leaf frames. PCID and INVPCID are used when both CPUID bits are
  present, but there is no targeted remote PCID shootdown, ASID support,
  5-level paging, user huge pages, page migration, `mremap`, `madvise`,
  `msync`, `mlock`, userfaultfd, or OOM killer. W^X/NX is enforced for the
  kernel image and for every loaded segment; user RX pages are non-writable,
  user RW pages are NX, and the stack is writable/NX. Guard pages exist for
  the main kernel stack, each per-CPU boot/idle/IST stack, each scheduler
  thread stack, and both sides of the heap.
- **Virtual memory and swap:** the VM layer has static limits of 64 VMAs per
  process, 16 processes, 16 cached files, 128 cache pages per file, and 8,192
  managed page descriptors (32 MiB of reclaimable memory). Reclaim is a
  single-clock policy driven by a low watermark, not an LRU with per-zone
  balancing. File mappings are backed by `vm_file` objects shared with the VFS
  page cache; `memfd` objects and regular files both use that path. There is
  no `msync`, background writeback daemon, or page-cache eviction coordinated
  with filesystem writeback beyond `fsync`/unmount. Swap is polling PIO on the
  ATA primary master only; the harness image is 16 MiB with 4,095 slots, and
  the RAM fallback is 256 pages. A swap slot is owned by one PTE, so
  multi-mapped COW pages are not swapped out. There is no swap encryption,
  swap hotplug, multiple swap devices, or swap readahead.
- **VFS and filesystems:** static limits are 256 inodes, 512 dentries, 64 open
  files, 8 superblocks, 32 mounts, and 256-byte path buffers. Paths must be
  absolute; there is no cwd, `chdir`, hard links, symlink creation or
  following, device nodes, FIFOs, sockets, or file locking. `VFS_MAX_SYMLINKS`
  is defined but there are no symlink operations. Rename refuses an existing
  target and cannot cross superblocks. `umount` ignores its `force` argument
  and refuses the root, non-mounts, or any open file from that superblock. It
  does not scan for nested mounts, so nested mounts must be unmounted before
  their parent. Regular-file caches are capped at 128 pages (512 KiB), and the
  VM pool holds only 16 concurrent caches, so at most 16 large files can be
  mapped or read/written through the cache at once even though 64 descriptors
  may be open. There is no background writeback thread, delayed allocation,
  quota, ACL, xattr, or sparse-file representation. tmpfs is memory-only with
  an eight-instance pool (`TMPFS_MAX_MOUNTS`) and 256 nodes per mount. KFS has
  a four-instance static pool (`KFS_MAX_MOUNTS`), 4,096 blocks, 256 inodes, 12
  direct plus one single-indirect block per inode, and no double-indirect use.
  The initramfs parser accepts newc/CRC cpio, rejects malformed or truncated
  archives and duplicate regular files, ignores unsupported entry types, does
  not reject `..` components inside entry names, and does not verify CRC
  checksums. It does not support compression, device nodes, or symlinks. The
  block layer supports polling-PIO ATA, static RAM devices, and synchronous
  virtio-blk requests over coherent DMA. It has no request queue, elevator,
  partition table, block hotplug, or filesystem-level discard/TRIM.
- **Mount views and overlays:** M50 adds reference binds over source
  superblocks and dentry trees, recursive bind views, and read-only bind views
  that reject writes and mutating operations with `-EROFS`. Bind cycles and
  unbounded recursion return `-EINVAL`; bind-only unmount leaves open files
  referenced. The bounded `overlay` type supports one to four lowers
  (`OVERLAY_MAX_LOWER`), one upper and work directory on the same tmpfs/KFS
  superblock, upper-first reads, deterministic merged directories, file and
  parent copy-up, `.wh.` whiteouts, and `.wh..wh..opq` opaque directories, with
  four static overlay mounts (`OVERLAY_MAX_MOUNTS`). It does not implement full
  overlayfs semantics, metacopy, index directories, NFS export, user xattrs,
  persistent upper layers across reboot, mount propagation events,
  `pivot_root`, remount, or complete container-root isolation; the mount pool
  remains one global 32-record table across namespaces.
- **PCI and driver core:** the registry holds at most 64 devices and 16
  drivers. M9 enumerates type-1 bridges recursively and falls back to a flat
  scan of unreached buses; M10 adds a PCIe extended-capability walk, native
  slot hotplug, and AER recovery, but there is no bus renumbering, MPS/MRR
  programming, or ACPI PCI hotplug. Resource assignment is static at boot: it
  preserves valid firmware BARs and bridge windows, fills only unassigned
  root-bus BARs, and rebuilds a bridge subtree from the fixed root pools when
  its windows do not cover its children. Hotplug addition re-runs assignment
  and binding, but there is no dynamic rebalancing or resize, and the resource
  tree is limited to the single root bus. Root and per-bridge `_PRT`/`PRTA`
  tables are parsed, but GSI sharing is unsupported, each GSI maps to one
  route, and the fallback uses the device IRQ line. Driver matching is a
  linear scan with no autoload, refcount, deferred probe, or device tree. BAR
  mappings are monotonic in a fixed 128 MiB window and are never released, so
  repeated unbind/rebind eventually exhausts the window. `pci_init()` runs
  once; hotplug uses a targeted rescan rather than a global one. The four
  `driver_init()` drivers are `virtio-blk`, `virtio-net`, `virtio-input`, and
  `framebuffer`; M11 adds the polled `e1000` driver, which binds `8086:100E`
  and installs no interrupt handler. Each driver is exercised only with QEMU's
  device models. A virtio device exposing neither MSI nor MSI-X still cannot
  be probed, and the `00:08.0` e1000e remains an IOMMU/AER endpoint rather than
  a bound network device.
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
- **Live patching, audit, lockdown, and hardening:** live patching supports
  four sites, a five-byte architectural NOP-sled entry only, and a `rel32`
  replacement in kernel text; there is no patch module, per-task/thread
  consistency protocol, `stop_machine` semantics, unwinder/ORC metadata
  update, patch dependency/versioning, or automatic rollback on a later fault.
  Only online CPUs are quiesced during the write; offline CPUs are not patched.
  The audit ring is a fixed 32-record overwrite ring with fixed event types and
  user-visible snapshot/read syscalls. Persistent audit logging uses an
  append-only `KAUDIT10` KFS file with per-boot ids and a privileged sync; M22
  adds 16 KiB rotation with three retained generations and a privileged
  streaming reader that walks the retained chain oldest-first. There is no
  filtering, rate limiting, sequence subscription, separate audit capability,
  or per-container/syscall-wide auditing, and a reader that falls behind by 32
  records observes gaps as 0 results. The effective audit-file capacity is the
  524,288-byte VFS per-file limit (about 10,921 entries), not the 65,536
  format bound; a full file returns `-EIO` and advances `errors`.
  AUDIT_INFO/READ, AUDIT_SYNC, and AUDIT_STREAM require the initial user
  namespace plus `CAP_SYS_ADMIN`. Lockdown has three levels, a public getter,
  an initial-namespace `CAP_SYS_ADMIN` setter, and a boot-time command-line
  parameter applied once before module loading; there is no sysctl, file
  interface, runtime re-parse, signed policy, or per-container policy, and
  multiple boot tokens take the maximum rather than last-one-wins.
  Enforcement remains only at module load and live-patch apply; there is no
  restriction of `/dev/mem`, kexec, debugfs, BPF, or user namespaces because
  those features do not exist. The seccomp mask remains two 64-bit words:
  syscall numbers at or above 64 fail closed when a filter is active, with no
  argument filtering or install-interface change. Kernel and module objects
  build with `-fstack-protector-all -mstack-protector-guard=tls
  -mstack-protector-guard-reg=fs` (M37 exhaustive instrumentation), while user
  images use `-fstack-protector-strong` with a per-process guard at
  `0x600000`. TLS guards are per CPU, thread, and user process, and rotate at
  ring-3 boundaries. Kernel-image KASLR, KPTI, PCID/INVPCID, supervisor
  CET-IBT, user CET shadow stacks, an eight-slot RSA-2048 module-signing
  keyring with provisioning, rotation, certificate-chain import, persistent
  checksummed KFS storage, tombstones, and permanent revocation, retpoline,
  and CPUID/MSR-gated speculation controls are present. These do not add
  hardware-verified CET execution on this host, backward-edge CFI or hardware
  CET enforcement, per-process kernel-half randomization or trampoline
  aliasing, measured TLB-flush costs, targeted remote PCID shootdowns, general
  exploit-resistance claims, or a production profiler or proof.
- **Secure Boot and measured boot:** Secure Boot discovery runs through
  Limine's EFI system table under UEFI firmware and supports
  `secureboot=off|detect|require|production`; `require` fails closed when
  Secure Boot is inactive, and `production` also requires a compiled
  production-anchor fingerprint in the firmware `db`. Measured boot uses a
  TPM 2.0 CRB/ACPI interface, extends PCRs 8 and 9 with event-log replay and
  PCR 10 with the kernel chain, and falls back to software measurement when no
  TPM is available. There is no kernel firmware-key management, HSM-backed key
  custody, UEFI revocation handling, signed measured-boot log, protection
  against a compromised build host, physical TPM validation, or claim that the
  recorded PCRs uniquely identify a trusted kernel.
- **Key store:** M36 adds fixed 608-byte RSA-2048/SHA-256 certificate chains
  rooted at the M25 anchor, monotonic boot-time validity windows with terminal
  expiry, and a checksummed KFS key store with tombstones. M43 seals the store
  at rest with AES-256-GCM and a TPM PCR 7/10 policy, but it is not hardware
  key custody and does not protect a running kernel or live keyring from a
  compromised kernel. There is no TPM ownership or provisioning workflow, no
  NV index, no per-key sealing, no sealing of runtime memory, no
  anti-rollback NV counter (the envelope generation is authenticated but not
  monotonic against an older valid envelope), and no claim that the recorded
  PCRs uniquely identify a trusted kernel. The plaintext store remains
  available under `keyseal=off` and as the reported `auto` fallback; a fallback
  is never counted as sealed. The release evidence uses swtpm, not physical
  TPM hardware, and the tamper cell mutates only one tag byte.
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
- **Production Secure Boot keys:** M46 adds an external offline root,
  intermediate, and release signer, a compiled production-anchor fingerprint
  checked against the UEFI `db`, `secureboot=production` that rejects test
  chains, and operator enrollment/rotation tooling. There is no automated key
  ceremony, HSM integration, firmware key management from the kernel, UEFI
  revocation, or protection against a compromised build host.
- **Speculation:** retpoline is unconditional. CPUID/MSR-gated IBRS/IBPB/STIBP/
  SSBD, TSX disable, VERW buffer clearing, and L1D flush before VM entry are
  applied where supported; M40 adds a bounded 32-call `__rsb_fill` sequence on
  context switch, ring-3 exit, and VM entry, plus `ARCH_CAP_BHI_NO` and
  `CPUID.7.2:EDX.BHI_CTRL` decode. `SPEC_CTRL.BHI_DIS_S` is attempted only
  where enumerated, requires readback, and restores the prior value on
  failure; unsupported and not-affected hosts are reported honestly, and no
  live cell claims a successful `BHI_DIS_S` write. On this host QEMU TCG
  exposes none of the optional speculation MSRs, so the TCG cells prove
  retpoline plus the fallback and accounting paths; they do not execute IBRS,
  STIBP, SSBD, IBPB, VERW, or L1D flush. KVM executes the per-CPU control
  writes, the process-boundary IBPB path, VERW on every recorded ring-3 exit,
  and the L1D flush before VM entry. Neither cell proves that a specific
  transient-execution attack is blocked. The policy is detected once on the
  BSP and applied uniformly; there is no heterogeneous per-CPU detection,
  enhanced-IBRS/no-RSBA skip path, live BHI_DIS_S write, microcode loading or
  blob verification, AMD-specific alternative, SMT topology validation,
  per-thread STIBP, performance measurement, or persistent policy. M39 records
  Intel microcode revision floors and a fail-closed `microcode=off|warn|require`
  policy without loading or verifying microcode. M41 adds a bounded user
  probe, not a kernel memory scan or exploit. M42 exposes only per-process
  SSBD control (`spec_info`/`spec_control`); there is no general mitigation
  switch. M38's side-channel suite is regression and calibration coverage, not
  proof of attack resistance.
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
  a fixed pool of 64 2 KiB buffers with 160 bytes of headroom. IPv4 rejects
  every fragment and has no fragmentation/reassembly. IPv6 walks extension
  headers but rejects fragment headers, has no reassembly, and has no neighbor
  discovery; IPv6 is exercised on loopback only and off-link IPv6 is not
  claimed. TCP is in-order with a fixed 8,192-byte receive window and
  1,400-byte MSS, and has no retransmission timer, out-of-order queue, SACK,
  congestion control, urgent data, or TIME_WAIT expiry timer. It retransmits
  the last segment from a poll (five retries at 500 ms), but without RTT
  estimation. The socket layer has 32 static sockets shared by IPv4 and IPv6
  stream and datagram sockets, four queued datagrams per UDP socket, an 8 KiB
  TCP receive ring, bounded polling with timeouts, and no select/poll/epoll,
  socket options, raw sockets, or credential passing. DHCP is a client only
  (no renew, release, server, or lease persistence). DNS resolves A/AAAA over
  UDP with a single outstanding query and no TCP fallback, cache, search list,
  or DNSSEC. Routing has 48 static entries and longest-prefix lookup but no
  dynamic protocol or policy routing. The e1000 driver matches only
  `8086:100E`, supports up to four devices, uses 16-entry rings, and has no
  checksum offload, TSO, RSS, or multi-queue. There is no IPv4/IPv6
  fragmentation, IPsec, multicast routing, firewall, NAT, or bridging.
- **Display:** the display driver binds PCI class `0x03` to the Limine
  framebuffer but does not program a GPU, modeset, EDID, or acceleration; only
  the single 1280×800×32 QEMU framebuffer has been exercised. The framebuffer
  text console is still the M1 console.
- **Allocators:** the heap is a fixed 8 MiB first-fit free list that never
  grows and has no lock. The PMM and slab caches likewise have no concurrency
  control, so they are safe only on one CPU at a time. The VM layer has its own
  IRQ-safe spinlock, but user faults should not be assumed to be concurrent
  outside the tested paths. Boot-time initialization and the tests allocate
  from the BSP; the scheduler does not allocate after startup, and no
  interrupt handler allocates. The slab cache supports objects up to 2 KiB and
  page-aligned slab pages only; it has no constructors/destructors or reclaim
  path. Allocation failure returns `NULL` and records diagnostics; it does not
  recover memory from anywhere.
- **Scheduler:** kernel threads plus process-bound ring-3 threads, at most 32
  threads, assigned to the CPU chosen at creation, with static 16 KiB stacks
  and per-CPU EEVDF run queues. Each entity carries a weighted virtual runtime,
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
  balancing or migration and exposes no affinity mask. M54 performance probes
  use a calibrated TSC source, separate from the scheduler timer.
- **Namespaces and IPC:** the six namespace types share static pools of 64
  namespace objects, 16 `nsproxy` objects, and 12 non-initial objects per type.
  There is no `setns` and no namespace file descriptor, so a process can only
  inherit a namespace at fork or create a new one with `unshare`; there is no
  namespace hierarchy beyond the recorded parent link, no namespace-wide
  process list, and no per-namespace init/reaper behavior. PID namespaces allow
  four levels including the initial namespace, do not signal or reparent
  members when the namespace loses its last process, and are joined only by
  future children of an `unshare` caller. User namespaces implement one inside
  ID mapped to one parent ID in the shape of a `uid_map`, not arbitrary ranges;
  there is no `/proc` map interface, no uid_map write path, and no capability
  model. Mount namespaces share refcounted superblocks but have no
  shared/slave/private propagation groups or mount events; a container's
  composed mount namespace receives its own tmpfs root, and the global mount
  pool remains 32 records across all namespaces. M17 adds a per-process chroot
  anchor for path lookup, but not a namespace-wide root. Network namespaces tag
  the existing global device/route/packet/socket pools instead of allocating
  independent stacks; each non-initial namespace gets only a loopback,
  physical NICs stay in the initial namespace, there is no veth/bridge/device
  move, and network counters plus DHCP/DNS pending state are global. IPC
  namespaces scope keys and qids but implement only a SysV message-queue
  subset: 16 queues, 8 messages each, 256-byte messages, a 1,024-byte queue
  limit, no blocking send/receive, no `MSG_COPY` or `IPC_SET`, no permission
  enforcement beyond storing the mode, no sysctl interface, and no semaphores
  or shared memory. A full queue returns `-EAGAIN` even without `IPC_NOWAIT`.
- **Loadable modules:** the loader accepts fully linked ET_REL objects only; it
  does not compile, link, compress, or split modules and does not read debug
  information. Relocation support is limited to the x86-64 types listed in the
  architecture page; a module needing another type is rejected. The export
  table is a fixed whitelist of nine unconditional versioned kernel symbols
  (`kmod_print`, `kmod_alloc`, `kmod_free`, `kmod_ticks`, `kmod_syscalls`,
  `__stack_chk_guard`, `__stack_chk_fail`, `__cyg_profile_func_enter`,
  `__cyg_profile_func_exit`) plus `__sanitizer_cov_trace_pc` only under
  `CONFIG_COVERAGE`; modules cannot extend it, so there is no dependency graph,
  symbol namespace, or automatic dependency loading. The module region is eight
  4 MiB slots with one guard page at each slot base and at most 1,022 mapped
  pages; loaded modules cannot be resized or relocated, and the kernel has no
  general `vmalloc`-style module allocator. Section permissions are
  page-granular, so sections sharing a page receive a single strictest mapping.
  Fault recovery catches only non-fatal ring-0 exceptions on the CPU that armed
  the guarded call and only during `kmod_init`, `kmod_exit`, or `kmod_call`; it
  is not full isolation. Modules run in ring 0 with full kernel privileges and
  can corrupt kernel state, disable interrupts, or hang a CPU. References are
  counted, but no file descriptor, device registration, callback, or other
  subsystem holds one automatically because no such module-facing API exists.
  There is no unload-while-busy queue and no load address randomization. The
  mandatory signature uses the volatile eight-slot keyring plus the M36
  persistent checksummed store with tombstones; keys are bounded to RSA-2048
  certificate chains, per-boot monotonic validity windows, and permanent
  revocation, and there is no hardware trust root, HSM, expiry based on a wall
  clock, or user-visible lifecycle syscall. Signatures cover ET_REL modules at
  load time only; the kernel, initramfs, and user ELFs are not covered by the
  module signature check.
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
  IST-stack trace, no user-stack trace, and a 24-frame cap. The main stack has
  a real guard page, but a corrupt frame pointer can still truncate the trace;
  reads are bounded but not otherwise recoverable.
- **Framebuffer:** first framebuffer only, RGB memory model only, ASCII
  0x20–0x7E only, no cursor, no double buffering, no dirty-rectangle
  optimization, and no hardware acceleration. Serialized console output
  prevents character interleaving, but AP startup and report ordering can
  still vary between boots.
- **Symbols:** static linked kernel symbols only, fixed 128 KiB table, no
  loaded-module symbol insertion, no dynamic symbol resolution; counts differ
  between self-test and release builds as recorded in the snapshot.
- **Formatter and strings:** no floating point, `%n`, `*` width/precision, wide
  characters, or locale; several formatter conversion/narrowing paths are
  implemented but not directly tested. `strcpy`, `strlcpy`, and `strchr` are
  implemented but not directly exercised.
- **Serial:** COM1 polling only, no input, and no missing-UART detection.
  Console output is serialized by a global spinlock from M4 onward; panic
  output bypasses it. Output before `serial_init()` is dropped.
- **ACPI:** RSDP, RSDT/XSDT, FADT, MADT, and HPET are parsed and validated; at
  most 32 tables (1 MiB each) are retained, with exactly one FADT and MADT and
  at most one HPET. All ACPI tables and all ACPI-described MMIO must be below
  4 GiB. M9 adds a limited AML package walker for root `_PRT`/`PRTA` tables and
  their `_CRS`/`_UID` link devices; M51 extends this to per-bridge `_PRT`
  packages with a 256-route bound, but it is not a general AML interpreter.
  M10 uses the DMAR table and native PCIe slot registers, but there is no
  SRAT/other table consumer, no ACPI PCI hotplug, no S3/S4, no ACPI
  interrupt/event handling, and no table unmap. Root and child tables stay
  mapped through the HHDM for the kernel lifetime.
- **APIC:** xAPIC only. x2APIC is unsupported; firmware that leaves x2APIC
  enabled makes APIC initialization fail rather than misprogram the interrupt
  hardware. Exactly one I/O APIC is required, and a MADT describing additional
  controllers is rejected. The parser can retain up to eight LAPIC entries;
  M4 starts every CPU in the Limine MP response, up to the eight-CPU limit.
- **MMIO:** one fixed three-page window at `0xffffe00000000000` for the LAPIC,
  I/O APIC, and HPET, plus a fixed 4 KiB VT-d register window at
  `0xffffc80000000000` and the fixed 128 MiB PCI BAR window. There is no
  general `ioremap`/`vmalloc`, no per-device mapping API, no PAT policy beyond
  PCD/PWT, and no cache-coherent DMA management.
- **Timer and clock:** one 100 Hz LAPIC periodic timer per CPU with 10 ms
  resolution. There is no one-shot/deadline mode, TSC timekeeping clocksource,
  HPET clock source, wall clock/RTC, NTP-style adjustment, high-resolution
  timer, or deadline scheduling. Each CPU keeps its own timer tick count for
  scheduler statistics; the global monotonic clock is advanced only by the
  BSP's count. The HPET is initialized but not read as a clocksource. M54
  performance probes use a calibrated TSC source derived from the boot TSC
  frequency or CPU information; that does not make the scheduler timer
  high-resolution.
- **Coverage:** M52 compiles a separate `COVERAGE=1` build with
  `-fsanitize-coverage=trace-pc -g`. The collector uses bounded four-way
  per-CPU tables of 65,536 entries with round-robin eviction and a
  262,144-bit hashed global unique-edge bitmap, so it is lossy and approximate
  rather than a complete or production profiling system. Symbolized line and
  branch reports are approximations derived from `addr2line`/`objdump`, only
  paths exercised by the self-test or dedicated cells are covered, and there is
  no multicore/instrumentation proof, MC/DC analysis, or coverage guarantee for
  untested code.
- **Fuzzing:** M53's `FUZZ=1` build forces self-test and coverage, publishes a
  fixed 4 KiB read-only coverage view at `0x700000`, and uses a bounded
  56-byte-header corpus (256 KiB, 256 entries, 512-byte inputs, 100,000
  mutations, 16 syscall ops, 32 rounds) plus replay through the same
  ELF/cpio/KFS/network validators. It is bounded by a 300-second kernel wait
  and host wall-clock timeout, uses synthetic crash triage, and records the
  BIOS/KVM fuzz cell only. It does not prove absence of bugs, exhaustively
  cover the syscall/parser surface, or fuzz hardware, firmware, signed modules,
  or remote services. The user-facing `tools/fuzzer` under `make fuzz` is a
  separate black-box syscall campaign and does not replace the M53
  coverage-guided flow.
- **Performance and CI:** M54 measures nine calibrated-TSC probes (boot-to-idle,
  self-test duration, `getpid`, `fork+waitpid`, futex wake, VFS
  open/stat/read, tmpfs write/read, loopback TCP, and virtio-blk read); release
  builds run only boot-to-idle. The versioned baseline has cell-specific
  tolerances (TCG 0.5, KVM 0.25) that act as regression alarms for the recorded
  host cells, not universal performance guarantees; missing baselines or cells
  fail closed, and an over-budget result exits 2. Hosted CI lacks `/dev/kvm`,
  so KVM cells, the full fuzz campaign, and performance budgets remain on the
  optional self-hosted/nightly KVM runner; `fuzz-smoke` is a bounded scheduled
  workflow job and `evidence-hashes` checks frozen manifests.
- **Build portability:** the kernel, separate userland, and modules are
  x86-64 ELF images built with GNU GCC/binutils semantics (including
  GCC-specific flags such as `-mindirect-branch=*` and
  `-mstack-protector-guard=tls`), so Clang/LLD is not a drop-in target
  toolchain. `mk/toolchain.mk` and `tools/lib/host.sh` select native tools on
  Linux and an `x86_64-elf-` cross toolchain by default on macOS and
  Windows/MSYS2, with explicit `TARGET_*`, `CC`/`LD`/binutils, and host-tool
  overrides. ISO creation still depends on host-installed or
  `tools/setup-limine.sh`-prepared Limine 12.12.0 assets/utility, `xorriso`,
  `nasm`, and (for UEFI cells) OVMF/edk2 firmware. GNU `cpio` is optional;
  the repository's Python newc writer matches the tested GNU archive layout,
  but host toolchain versions and object/link layout can still differ across
  Linux, macOS, and Windows. Build timestamps and relinked `build_info.o`
  make links non-reproducible, and the frozen M54 hashes/coverage/performance
  evidence and baselines were recorded only on the Linux x86-64 host described
  in the environment record. Portable QEMU TCG cells are supported across
  hosts; KVM and `/dev/kvm` remain Linux-specific. TPM evidence cells require
  `swtpm`/`swtpm_setup` on a Unix-like host (Unix socket) in addition to QEMU;
  where those tools are absent, TPM cells are unavailable rather than run.
  Secure Boot and production-key image tooling requires additional host
  tools (`clang`, `lld-link`, `mtools`, `b2sum`, `mkfs.fat`, EFI signing
  utilities) and remains specialized. macOS and Windows compute-verify/TCG
  smoke paths are defined in `.github/workflows/portable.yml`; results there
  apply only to the commit and runner that produced them, and are not claimed
  as part of the frozen M54 Linux evidence until the corresponding job runs.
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
