# Storage, devices, and networking

Covers the VFS, filesystems, block devices, PCI, drivers, IOMMU, DMA, display, and the networking stack. See the [architecture overview](README.md) for the document map.

## VFS and filesystems

### VFS objects, mounts, and path resolution

`kernel/vfs.c` implements a small in-kernel VFS over static pools:
`VFS_MAX_INODES` = 256, `VFS_MAX_DENTRIES` = 512, `VFS_MAX_FILES` = 64,
`VFS_MAX_SUPERBLOCKS` = 8, `VFS_MAX_MOUNTS` = 32, and `VFS_MAX_PATH` = 256.
`VFS_MAX_SYMLINKS` is defined as 8 but there are no symlink operations or
following.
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

### Bind mounts and overlays

M50 extends the existing mount/umount syscalls (numbers 27/28) with
`MS_RDONLY` (1), `MS_BIND` (4096), and `MS_REC` (16384) while keeping the ABI
at 85. A bind resolves its source through the caller's namespace and root,
references the source superblock and dentry tree instead of copying it, and
supports file and directory targets. A recursive bind exposes nested source
mounts through one shared-tree view. Read-only binds reject writable opens and
mutating VFS operations with `-EROFS` without changing the source mount; bind
cycles and unbounded recursion return `-EINVAL`. Unmount removes only the bind
while open files retain their references.

The `overlay` filesystem type accepts one to four `lowerdir` entries
(`OVERLAY_MAX_LOWER`) plus an upper and a work directory on one tmpfs or KFS
superblock, with a static pool of four overlay mounts (`OVERLAY_MAX_MOUNTS`).
Reads search the upper layer first and then the lowers in configured order;
readdir merges deterministically. A writable open or truncate copies the file
and missing parent directories into the upper layer before the operation.
Unlink and rmdir create `.wh.` whiteouts, and `.wh..wh..opq` marks an opaque
directory. Validation rejects more than four lowers, an overlay used as a
lower, an upper/work pair on different superblocks or the same directory, and
bind cycles. Overlay mounts use a synthetic superblock and the global
32-record mount pool. They do not provide full overlayfs semantics, metacopy,
index directories, NFS export, user xattrs, persistent upper layers across
reboot, mount propagation events, `pivot_root`, or remount.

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

KFS supports four mounted instances in its static pool (`KFS_MAX_MOUNTS`) and
one filesystem per mount. The release path prefers virtio-blk `vda`, falling back to `ata1` when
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
source index, and stores up to 256 routes. A source name such as `GSIF` is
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

M51 adds bounded interrupt affinity. `irq_set_affinity()`/`irq_get_affinity()`
cover routed legacy GSIs, and `irq_set_msi_affinity()`/`irq_get_msi_affinity()`
cover MSI/MSI-X vectors bound by `pci_msi_enable()`/`pci_msix_enable()`. A mask
must be nonempty, contain only online CPUs, and fit `KERNEL_MAX_CPUS`; the
selected set is recorded and the lowest online CPU's APIC ID is programmed into
the I/O APIC entry or MSI destination. MSI-X updates every table entry at the
device level (or the IRTE when remapping is active), and disable unbinds the
vector. Per-vector total and per-CPU delivery counters feed
`irq_report_routes()`, which prints the source, GSI, vector, selected CPU,
destination APIC ID, and delivery count. There is no automatic balancing,
migration, per-vector MSI-X affinity, or affinity control for MSI-X entries
individually.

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
M11, and M51 adds per-bridge `_PRT` routing and bounded interrupt affinity.
ACPI PCI hotplug `_PRT` reparse, dynamic resource rebalancing, GSI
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

`kernel/net/core.c` owns a static registry of 16 `struct net_device`
entries (`NET_MAX_DEVICES`). Each entry records a name (`lo`, `eth0`, …), a driver name, a MAC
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

`kernel/net/socket.c` provides 32 static sockets (`NET_MAX_SOCKETS`) shared by
IPv4 and IPv6, `SOCK_STREAM` and `SOCK_DGRAM`. Operations include bind, connect, listen,
accept, sendto, recvfrom, send, recv, and close; ephemeral ports are allocated
from 49152–65535. Each UDP socket queues four datagrams and each TCP socket
has an 8 KiB receive ring. Blocking calls poll with bounded timeouts, and the
internal `NET_MSG_DONTWAIT` flag provides nonblocking behavior. There is no
`select`/`poll`/`epoll`, socket-option API, raw socket, or credential passing.

`kernel/syscall.c` maps syscalls 29–37 (`socket`, `bind`, `connect`, `listen`,
`accept`, `sendto`, `recvfrom`, `send`, `recv`) onto the socket API and copies
user buffers through the existing checked user-pointer path. The current
`UAPI_SYSCALL_MAX` is 85; the historical M7–M41 bounds stay pinned in
`uapi/syscall.h` for frozen milestone tests. A separate ring-3 program,
`user/m11test.c`, exercises all nine calls and is installed as its own Limine
module.

### DHCP, DNS, and routing

`kernel/net/dhcp.c` is a DHCP client: it broadcasts DISCOVER, waits for OFFER,
sends REQUEST, validates ACK, and installs the address, netmask, gateway, and
DNS server on the interface. It does not renew, release, act as a server, or
persist a lease across boots. `kernel/net/dns.c` encodes A and AAAA queries,
parses compressed answers, and resolves one address per query over UDP with a
single outstanding query; there is no TCP fallback, cache, search list, or
DNSSEC.

`kernel/net/core.c` also owns a 48-entry route table (`NET_MAX_ROUTES`) with
connected, default, and static routes, longest-prefix IPv4 and IPv6 lookup,
add/remove operations,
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
