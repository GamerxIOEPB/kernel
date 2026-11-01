# x86-64 Kernel — Stage 6 (M10)

A freestanding monolithic x86-64 kernel built from scratch. The current
milestone, **M10**, boots through Limine 12.9.6 under BIOS and UEFI64, owns its
physical frame allocator, per-process 4-level page tables, heap, and slab
caches, enforces W^X/NX policy and guard pages, discovers ACPI tables, brings up
the local APIC, one I/O APIC, and the HPET, dispatches external IRQ vectors, and
runs a calibrated 100 Hz LAPIC timer on every CPU. It starts the application
processors through Limine MP, installs per-CPU state, sends IPIs, performs TLB
shootdowns, and runs a per-CPU preemptive round-robin scheduler. On top of the
ring-3/syscall and VM foundation it adds a VFS with path resolution, permissions,
a dentry cache, and a mount tree; a tmpfs root and mountable tmpfs instances; an
initramfs unpacked from a reproducible newc cpio module; a named block-device
layer over ATA, RAM, and virtio-blk devices; KFS, a persistent filesystem with
dual superblocks, bitmaps, a checksummed 32-block redo journal, mount-time
replay, and fsck repair; growable page-cache-backed regular files with shared
`mmap`; and 28 syscalls. M8 adds PCI enumeration through ACPI MCFG ECAM with
legacy CF8/CFC fallback, BAR discovery and mapping, a static driver core with
bind/unbind, MSI/MSI-X, coherent DMA, legacy and modern virtio PCI transports,
virtio-blk/net/input drivers, and a framebuffer display driver. M9 adds
bridge-aware recursive enumeration, BAR/resource assignment with bridge
windows, ACPI `_PRT` legacy INTx routing through the I/O APIC, and IRQ/DMA
allocator stress. M10 adds PCIe native hotplug, VT-d DMA remapping with queued
invalidation and interrupt remapping, and PCIe AER parsing, reporting, and
secondary-bus-reset recovery. It runs 122 in-kernel self-tests and drives both a
serial console and a framebuffer console.

**Status:** M0 through M10 are complete and tested under BIOS/UEFI64 with QEMU
TCG and KVM, using four emulated CPUs. Stages 1–5 are complete. Stage 6 is
complete: M8 delivers PCI, the driver core, MSI/MSI-X, DMA, virtio, and display;
M9 delivers bridge enumeration, BAR/resource assignment, ACPI INTx routing, and
allocator stress; M10 delivers native PCIe hotplug, VT-d DMA/interrupt
remapping, and AER error recovery. Stages 7–11 are planned. See
[`KERNEL_STATUS.md`](KERNEL_STATUS.md) for the living status, limitations,
roadmap, and evidence.

The userland is genuinely separate: `user/` has its own Makefile and links three
freestanding programs, `init.elf`, `m6test.elf`, and `m7test.elf`, plus the
`initramfs.cpio` archive. The kernel consumes all four as Limine modules, and no
user object, archive byte, or user symbol is linked into `kernel.elf`. The only
shared interface is the deliberately small, non-Linux ABI in `uapi/syscall.h`.

## Quick start

Requirements: Linux x86-64, GCC, GNU ld, NASM, GNU make, QEMU, xorriso, Limine
12.9.6 host tools/assets in `/usr/bin/limine` and `/usr/share/limine`, and OVMF
at `/usr/share/edk2/x64/OVMF.4m.fd`.

```bash
make                  # build the self-test kernel
make test             # BIOS + UEFI64 under QEMU TCG, -smp 4
make test-kvm         # BIOS + UEFI64 under QEMU KVM, -smp 4
make test-panic       # deliberate page-fault panic path
make inspect          # ELF layout, Limine requests, symbols
```

Artifacts:

```text
build/selftest/kernel.elf
build/selftest/kernel.iso
build/selftest/user/init.elf
build/selftest/user/m6test.elf
build/selftest/user/m7test.elf
build/selftest/initramfs.cpio
build/selftest/logs/{bios,uefi}-{tcg,kvm}.log
```

For a release kernel with no test code, and for the persistent virtio-blk check:

```bash
make SELFTEST=0
make SELFTEST=0 iso
rm -f build/release/virtio-blk-bios-tcg.img build/release/kfs-bios-tcg.img
TIMEOUT=120 BUILD_DIR=build/release tools/test-qemu.sh bios tcg release
TIMEOUT=120 BUILD_DIR=build/release tools/test-qemu.sh bios tcg release
```

The QEMU harness defaults to `-smp 4`; set `SMP_CPUS` to override it. Each
self-test boot gets a fresh 16 MiB raw swap image on the ATA primary master, a
16 MiB KFS image on the ATA primary slave, a fresh 16 MiB virtio-blk image, a
`pci-bridge` at `00:04.0`, an `e1000` at `01:01.0`, an `ivshmem-plain` at
`01:02.0`, a `virtio-keyboard-pci` at `00:05.0`, and a `virtio-net-pci` at
`00:06.0` on QEMU user-mode networking. M10 adds an `intel-iommu` with
`intremap=on`, a `pcie-root-port` at `00:07.0` with an `e1000` behind it, and an
`e1000e` at `00:08.0`; KVM uses `-M q35,kernel-irqchip=split` so interrupt
remapping works. The harness removes and re-adds the hotplug `e1000` and
injects correctable/uncorrectable AER errors through the HMP monitor. The e1000
at `01:01.0` supplies the legacy INTx endpoint and the ivshmem device supplies
the 64-bit prefetchable BAR. The release path prefers `vda` and falls back to
`ata1` only when virtio-blk is absent. The virtio-blk image is reused across
release boots, which is what makes the persistence check observable.

## What M10 actually does

- Retains the M0–M7 boot snapshot, physical frame allocator, kernel-owned
  4-level page tables, W^X/NX image policy, guard pages, 8 MiB heap, slab
  caches, ACPI discovery, APIC/HPET setup, IRQ dispatch, LAPIC timer, SMP
  bring-up, IPIs, preemptive scheduler, separate userland, ELF loader, ring 3,
  checked user copies, per-process address spaces, VMAs, demand/file-backed
  paging, COW `fork`, reclaim, swap, VFS, tmpfs/initramfs, KFS, and custom
  syscall ABI.
- Implements a VFS object model with static pools of 256 inodes, 512 dentries,
  64 open files, 8 superblocks, and 16 mounts under one IRQ-safe spinlock.
  Paths are absolute, shorter than 256 bytes, and resolved through `.`, `..`,
  repeated `/`, and mount crossings. Permission checks use owner/group/other
  mode bits with uid 0 bypass; `chmod` is root-only.
- Implements a tmpfs root and up to three additional tmpfs mounts from a
  four-instance pool, each with 256 nodes. Nodes allocate 4 KiB data chunks on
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
  `umount=28`. `UAPI_SYSCALL_MAX` is `UAPI_SYS_UMOUNT`; the frozen M5 and M6
  prefix constants remain for older tests. `read`, `write`, and `lseek` accept
  VFS descriptors as well as `memfd` descriptors.
- Runs a third separate ring-3 program, `m7test.elf`, as pid 5. It exercises
  open/create/write/read, mkdir/rmdir, unlink, rename, truncate, `getdents`,
  `stat`/`fstat`, `fsync`, `chmod`, tmpfs mount/umount, and file-backed `mmap`,
  then exits 0. The kernel test asserts the process status and the
  open/mount/getdents statistics.
- Runs 122 self-tests, including 12 M8 PCI/ECAM/BAR/IRQ/DMA/driver/MSI-X/
  virtio/display tests, 6 M9 bridge/resource/INTx/IRQ-stress/DMA-stress tests,
  and 8 M10 DMAR/DMA/fault/interrupt-remapping/hotplug/AER tests. Pass writes
  `0x10` to QEMU port `0x501` (exit 33); failure or panic writes `0x11`
  (exit 35).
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
- Binds PCI class `0x03` to the Limine framebuffer through a display driver
  that records the physical address, geometry, pitch, and bits per pixel; the
  M1 framebuffer console remains the output path.
- Release builds initialize PCI, the IOMMU, DMA, the block layer, and the four
  drivers, report hotplug/AER capabilities, mount the initramfs root, prefer
  virtio-blk `vda` (falling back to `ata1`), format it if needed, run fsck,
  mount KFS at `/mnt`, increment and fsync `/mnt/persist`, start the scheduler
  on all four CPUs, enable interrupts, launch the separate init module, wait for
  status 0, print
  `M10 boot complete; ring-3 init exited status=0; VFS/KFS active; PCI/drivers
  active; IOMMU/hotplug/AER active; SMP scheduler active on 4 CPUs, idling`,
  and halt in the idle threads with the LAPIC timers running. The release build
  does not start `m6test.elf` or `m7test.elf`; those are exercised by the
  self-test suite.

## What M10 does not do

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
cannot be probed; the e1000 is an INTx endpoint, not a network driver.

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

virtio-blk issues one synchronous request at a time. virtio-net is not a network
stack: there is no IPv4/IPv6, ARP cache, routing, socket layer, checksum offload,
or multi-queue, and the recorded evidence is one ARP request/reply against QEMU
user-mode networking. virtio-input is polled by the test rather than delivered
through an input subsystem. There is no virtio-gpu, virtio-scsi, virtio-console,
or device passthrough. The display driver binds the existing Limine framebuffer
and does not program a GPU, modeset, EDID, or acceleration.

No `exec`, signals, process groups, sessions, credentials beyond the simple
VFS uid/gid model, or multi-threaded processes. `fork` is supported only for
the calling single-threaded process; there is no `clone`, `vfork`,
`posix_spawn`, or thread creation from user mode. The process table is a static
16-entry pool, and each process has a 16-entry descriptor table. PIDs are
assigned when a process starts, not when it is loaded.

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
unmount, or filesystem write-through. tmpfs is memory-only with four instances
(the root plus up to three mounts) and 256 nodes each. KFS has a static
two-mount pool, 4,096 blocks, 256 inodes, and no double-indirect use. The
initramfs parser accepts only uncompressed newc/CRC cpio. ATA remains polling
PIO; virtio-blk uses coherent DMA but has no request queue, elevator, partition
table, hotplug, or TRIM.

`mmap` supports only the fixed user window, page-aligned offsets, and a 128-page
cache per file. There is no `mremap`, `madvise`, `msync`, `mlock`, userfaultfd,
huge user page, KPTI, PCID/INVPCID, 5-level paging, page migration, OOM killer,
swap encryption, swap hotplug, multiple swap devices, or swap readahead.

The VM pools are static: 64 VMAs per process, 16 processes, 16 cached files,
128 cache pages per file, and 8,192 managed page descriptors (32 MiB of
reclaimable memory). Reclaim is a single-clock policy driven by a low watermark;
it is not an LRU with per-zone balancing. The ATA swap path is polling PIO on the
primary master only, and the harness swap image is 16 MiB. The RAM fallback is
256 pages.

Ring 3 still runs only on the BSP in the recorded matrix. The scheduler can
switch CR3 per thread, but user processes are pinned to the BSP at creation, and
there is no load balancing, migration, priority/deadline policy, sleep/wakeup
queue, or blocking wait other than the `waitpid` spin. The heap, PMM, slab, and
DMA allocators remain non-concurrency-safe; the VM and VFS layers have their own
IRQ-safe spinlocks, but user faults are expected on the BSP in this milestone.

The allocator still covers only physical memory below 4 GiB; the HHDM maps
`0..4 GiB` plus framebuffer chunks rather than all physical memory. The kernel
remains mapped in the user address space (no KPTI). These boundaries are listed
in [`KERNEL_STATUS.md`](KERNEL_STATUS.md) and
[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

This is not Linux: it does not implement the Linux ABI, Linux syscall numbers,
or the Linux syscall interface, and no Linux source is copied. User pointers
must go through the checked copy helpers with SMAP handling; raw dereferences
are not acceptable. The current ABI is this kernel's own contract in
`uapi/syscall.h`.

## Verification

The recorded M10 matrix is 122/122 in all four configurations, each with
`-smp 4`:

| Firmware | Acceleration | Result |
| --- | --- | --- |
| BIOS | QEMU TCG | PASS, 122/122 |
| UEFI64 | QEMU TCG | PASS, 122/122 |
| BIOS | QEMU KVM | PASS, 122/122 |
| UEFI64 | QEMU KVM | PASS, 122/122 |

Every positive log reports `M10 build m10-dev (2026-10-31T16:42:57Z)`,
`module: copied=4`, `syscall: ABI=1..28 count=28`, `block: devices=4`,
`swap: device=ata slots=4095`, `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`,
`pci: devices=15 used=15 ecam=1 drivers=4 buses=3 bridges=2`,
`iommu: DMA translation=1 identity_domain=1 ir=1 irtes=0 faults=0`,
`m10: hotplug port 00:07.0 secondary=2 slot_cap=0x7b control=0x3f9 status=0x50`,
`m10: aer device 00:07.0 ...`, `m10: aer device 00:08.0 ...`,
`driver: registered=4 bound=4`, `display: devices=1`, the ring-3 init output,
`user: pid=1 ... exited status=0`, the `m6test` and `m7test` ring-3 lines,
`user: pid=5 ... exited status=0`,
`m7: ring-3 program pid=5 opens=6 mounts=1 getdents=1`, the
virtio/display/bridge/resource/INTx/IRQ-stress/DMA-stress results, the
DMAR/restricted-DMA/fault/remapped-IR/hotplug/AER results, and
`[TEST] summary: 122 passed, 0 failed`. The deliberate page-fault build runs
all 122 tests, then produces a structured `#PF` panic report and resolved
trace, with QEMU exit 35. The release build enables the IOMMU, reports the
hotplug port and both AER devices, formats/mounts KFS on virtio-blk `vda`,
persists a counter, and reaches the M10 idle message with the PCI/driver layer,
IOMMU/hotplug/AER, VFS/KFS, and scheduler running on all four CPUs. Two boots of
the same virtio-blk image report `kfs: persistent counter=1` and `=2`, with
`kfs: fsck errors=0 fixed=0` both times and the expected timeout (exit 124).

Logs, the 1280×800 framebuffer screenshot, the persistent virtio-blk image
hash, and the environment record are in
[`docs/evidence/stage1/`](docs/evidence/stage1/). The four normal logs share
self-test build `m10-dev (2026-10-31T16:42:57Z)`; the panic build is
`16:46:22Z` and the release build is `16:47:39Z`. The M10 matrix passed on its
first attempts; earlier milestones recorded a pre-kernel OVMF/QEMU/Limine
UEFI/KVM stall that is not a kernel test failure.

Recorded self-test artifacts:

```text
kernel.elf    11,365,880 bytes  sha256 ef055e6c7fa3d7065b1c51763d379e03f830936962e8a85c53aa23b3ab7fc567
kernel.iso    15,796,224 bytes  sha256 302740059a00a49ebf2db85378553f757c37992a1e4fb98f9bda133570abcf84
init.elf          20,016 bytes  sha256 6cef8360a462c3e4f15c9a6cf4f6a7b48d19d7ae0a3dd28894d33c91691ea027
m6test.elf        40,216 bytes  sha256 6de4a4dd0148349340aae6628fb6e14579025325d8bcfe6c3f05b107f372ad0b
m7test.elf        40,080 bytes  sha256 c7341ac3502162df2b7b66c538397cf4ab8d725ea7fff245c935a09d2203bd2d
initramfs.cpio     1,024 bytes  sha256 d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
```

The panic and release hashes, per-log hashes, section layout, module/userland
layout, PCI bridge/resource/INTx/IRQ/DMA/driver/display/virtio diagnostics,
IOMMU DMAR/DRHD/IR diagnostics, hotplug and AER records, syscall statistics,
per-CPU timer values, PMM counts, and the screenshot and virtio-blk-image hashes
are in
[`docs/evidence/stage1/m10-environment.txt`](docs/evidence/stage1/m10-environment.txt).
M0–M9 evidence remains byte-for-byte unchanged in the same directory; the M9
matrix still records 114/114, M8 108/108, M7 96/96, M6 82/82, M5 72/72, M4
67/67, M3 57/57, M2 47/47, M1 28/28, and M0 13/13.

## Documentation

- [`KERNEL_STATUS.md`](KERNEL_STATUS.md) — implemented / partial / planned
  status, M10 and retained M9–M1 gates, M0–M10 test matrix, Stage 1–11
  roadmap, and evidence rules.
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) — boot flow, linker layout,
  boot snapshot, PMM, per-process page tables, VMAs, page cache, COW, reclaim,
  swap, ATA, VFS/tmpfs/initramfs/block/KFS design, PCI bridge/resource/ACPI
  `_PRT`/driver/virtio/DMA/display design, PCIe hotplug/AER and VT-d
  DMA/interrupt-remapping design, heap/slab, ACPI/APIC/IRQ/timer design,
  SMP/per-CPU/IPI/scheduler design, module snapshot, ELF loader, ring-3 and
  syscall design, CPU/exception design, and ownership boundaries.
- [`docs/TESTING.md`](docs/TESTING.md) — build and QEMU instructions, all 122
  test assertions, `-smp 4` procedures, swap/KFS/virtio-blk-disk setup,
  bridge/e1000/ivshmem/IOMMU/root-port topology, input/hotplug/AER injection,
  panic, release persistence, framebuffer verification, and reproducibility
  notes.
- [`docs/evidence/stage1/`](docs/evidence/stage1/) — captured serial logs,
  environment records, hashes, framebuffer screenshots, and the persistent
  virtio-blk record.
- [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) — vendored Limine header
  and font provenance/licensing.

## Layout

```text
include/                  freestanding C headers and kernel interfaces
uapi/                     shared syscall ABI used by kernel and userland
user/                     separate freestanding userland: entry, start, init,
                          m6test, m7test, userlib, initramfs staging, linker
                          script, and its own Makefile
kernel/arch/x86_64/       entry, serial, CPUID/MSR, GDT/TSS, IDT/stubs,
                          exceptions, syscall/ring-3 entry, PIC, APIC,
                          timer, paging, QEMU exit
kernel/mm/                physical frame allocator, heap, slab, coherent DMA,
                          VM/VMA/page cache/reclaim, swap
kernel/fs/                tmpfs and KFS implementations
kernel/vfs.c              VFS objects, path/mount resolution, files, initramfs
kernel/block.c            named block-device registry
kernel/pci.c              PCI bridge enumeration, ECAM/legacy config, BARs,
                          resource assignment/bridge windows, MSI/MSI-X,
                          PCIe native hotplug, AER, and rescan
kernel/iommu.c            ACPI DMAR/DRHD, VT-d DMA domains, queued
                          invalidation, interrupt remapping, fault records
kernel/driver.c           driver initialization order and bound-device reporting
kernel/display.c          PCI class-0x03 display driver over the Limine framebuffer
kernel/drivers/           framebuffer console, ATA PIO disk, virtio PCI transport,
                          virtio-blk, virtio-net, and virtio-input
kernel/debug/             logging, console lock, panic, symbols, unwinder
kernel/lib/               string/memory and formatter
kernel/tests/             in-kernel test framework, M0–M10 tests
kernel/boot.c             Limine requests, boot snapshot, MP snapshot, report
kernel/acpi.c             RSDP/RSDT/XSDT/FADT/MADT/HPET/DMAR discovery
kernel/acpi_pci.c         root _PRT/PRTA parsing and GSI-link resolution
kernel/irq.c              IRQ registry, dispatch, stats, vector allocator,
                          LAPIC EOI, I/O APIC GSI routing
kernel/smp.c              AP startup, IPIs, cross-CPU calls, TLB shootdown
kernel/percpu.c           per-CPU state, GS base, stack layout
kernel/sched.c            per-CPU run queues, context switch, CR3 switch
kernel/module.c           Limine module snapshot into a static arena
kernel/elf.c              ELF64 validation
kernel/user.c             processes, VMAs, fork/waitpid, descriptors, copies
kernel/syscall.c          syscall table, handlers, MSR setup, statistics
kernel/linker.lds         high-half ELF layout and fixed .ksymtab reservation
third_party/limine/       pinned 0BSD Limine protocol header
third_party/fonts/        pinned public-domain 8x8 font
tools/gen-symbols.py      two-pass runtime symbol table generator
tools/make-initramfs.sh   reproducible newc cpio initramfs builder
tools/make-iso.sh         hybrid ISO assembly with four modules
tools/test-qemu.sh        QEMU boot, swap/KFS/virtio-blk disks,
                          bridge/e1000/ivshmem/IOMMU/root-port topology,
                          input/hotplug/AER injection, exit-code/marker
                          validation
```
