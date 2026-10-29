# x86-64 Kernel — Stage 5 (M7)

A freestanding monolithic x86-64 kernel built from scratch. The current
milestone, **M7**, boots through Limine 12.9.6 under BIOS and UEFI64, owns its
physical frame allocator, per-process 4-level page tables, heap, and slab
caches, enforces W^X/NX policy and guard pages, discovers ACPI tables, brings up
the local APIC, one I/O APIC, and the HPET, dispatches external IRQ vectors, and
runs a calibrated 100 Hz LAPIC timer on every CPU. It starts the application
processors through Limine MP, installs per-CPU state, sends IPIs, performs TLB
shootdowns, and runs a per-CPU preemptive round-robin scheduler. On top of the
ring-3/syscall and VM foundation it adds a VFS with path resolution, permissions,
a dentry cache, and a mount tree; a tmpfs root and mountable tmpfs instances; an
initramfs unpacked from a reproducible newc cpio module; a named block-device
layer over ATA primary master/slave and two RAM devices; KFS, a persistent
filesystem with dual superblocks, bitmaps, a checksummed 32-block redo journal,
mount-time replay, and fsck repair; growable page-cache-backed regular files with
shared `mmap`; and 14 new syscalls. It runs 96 in-kernel self-tests and drives
both a serial console and a framebuffer console.

**Status:** M0, M1, M2, M3, M4, M5, M6, and M7 are complete and tested under
BIOS/UEFI64 with QEMU TCG and KVM, using four emulated CPUs. Stages 1–5 are
complete. Stages 6–11 are planned, not implemented. See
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

For a release kernel with no test code, and for the persistent KFS check:

```bash
make SELFTEST=0
make SELFTEST=0 iso
rm -f build/release/kfs-bios-tcg.img
TIMEOUT=90 BUILD_DIR=build/release tools/test-qemu.sh bios tcg release
TIMEOUT=90 BUILD_DIR=build/release tools/test-qemu.sh bios tcg release
```

The QEMU harness defaults to `-smp 4`; set `SMP_CPUS` to override it. Each
self-test boot gets a fresh 16 MiB raw swap image attached as an ATA
primary-master disk and a 16 MiB KFS image attached as the primary slave on the
q35 IDE controller, so swap and the persistent filesystem run against real block
devices rather than RAM fallbacks. The KFS image is reused across boots, which
is what makes the release persistence check observable.

## What M7 actually does

- Retains the M0–M6 boot snapshot, physical frame allocator, kernel-owned
  4-level page tables, W^X/NX image policy, guard pages, 8 MiB heap, slab
  caches, ACPI discovery, APIC/HPET setup, IRQ dispatch, LAPIC timer, SMP
  bring-up, IPIs, preemptive scheduler, separate userland, ELF loader, ring 3,
  checked user copies, per-process address spaces, VMAs, demand/file-backed
  paging, COW `fork`, reclaim, swap, and custom syscall ABI.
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
  `ata1` (primary slave, used by KFS), `ram0` (64 sectors), and `ram1` (2,048
  sectors), all with 512-byte sectors. Reads and writes validate device, range,
  count, and read-only state.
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
- Runs 96 self-tests, including 14 M7 block/VFS/tmpfs/KFS/syscall/ring-3 tests.
  Pass writes `0x10` to QEMU port `0x501` (exit 33); failure or panic writes
  `0x11` (exit 35).
- Release builds initialize the block layer and VFS, mount the initramfs root,
  format `ata1` if needed, run fsck, mount KFS at `/mnt`, increment and fsync
  `/mnt/persist`, start the scheduler on all four CPUs, enable
  interrupts, launch the separate init module, wait for status 0, print
  `M7 boot complete; ring-3 init exited status=0; VFS/KFS active; SMP scheduler
  active on 4 CPUs, idling`, and halt in the idle threads with the LAPIC timers
  running. The release build does not start `m6test.elf` or `m7test.elf`; those
  are exercised by the self-test suite.

## What M7 does not do

No device interrupts, MSI/MSI-X, I/O APIC routing, or interrupt affinity.
Every I/O APIC redirection remains masked; the LAPIC timers and IPIs are the
only enabled interrupt sources. x2APIC is unsupported, exactly one I/O APIC is
accepted, and the static CPU limit is eight (four tested). ACPI tables, the
LAPIC, the I/O APIC, and the HPET must be below 4 GiB.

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
initramfs parser accepts only uncompressed newc/CRC cpio. The block layer is
polling PIO or static RAM only: no DMA, request queue, partition table,
hotplug, or non-ATA transport.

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
queue, or blocking wait other than the `waitpid` spin. The heap, PMM, and slab
allocators remain non-concurrency-safe; the VM and VFS layers have their own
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

The recorded M7 matrix is 96/96 in all four configurations, each with
`-smp 4`:

| Firmware | Acceleration | Result |
| --- | --- | --- |
| BIOS | QEMU TCG | PASS, 96/96 |
| UEFI64 | QEMU TCG | PASS, 96/96 |
| BIOS | QEMU KVM | PASS, 96/96 |
| UEFI64 | QEMU KVM | PASS, 96/96 |

Every positive log reports `M7 build m7-dev (2026-10-28T11:59:57Z)`,
`module: copied=4`, `syscall: ABI=1..28 count=28`, `block: devices=4`,
`swap: device=ata slots=4095`, `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`, the ring-3 init output,
`user: pid=1 ... exited status=0`, the `m6test` and `m7test` ring-3 lines,
`user: pid=5 ... exited status=0`,
`m7: ring-3 program pid=5 opens=6 mounts=1 getdents=1`, and
`[TEST] summary: 96 passed, 0 failed`. The deliberate page-fault build runs all
96 tests, then produces a structured `#PF` panic report and resolved trace,
with QEMU exit 35. The release build formats/mounts KFS, persists a counter, and
reaches the M7 idle message with the VFS/KFS layers and scheduler running on all
four CPUs. Three boots of the same KFS image lineage report
`kfs: persistent counter=1`, `=2`, and, after zeroing primary superblock copy
0 on a copy of the boot-2 image, `=3` through the secondary copy, with
`kfs: fsck errors=0 fixed=0` every time and the expected timeout (exit 124).

Logs, the 1280×800 framebuffer screenshot, the persistent KFS image hash, and
the environment record are in
[`docs/evidence/stage1/`](docs/evidence/stage1/). The four normal logs share
self-test build `m7-dev (2026-10-28T11:59:57Z)`; the panic build is
`12:21:19Z` and the release build is `12:21:43Z`. The UEFI/KVM capture stalled
inside Limine before kernel entry on five attempts and passed on the sixth; this
is the same pre-kernel OVMF/QEMU/Limine flake recorded for earlier milestones,
not a kernel test failure.

Recorded self-test artifacts:

```text
kernel.elf    10,867,272 bytes  sha256 64cd3b9ed14f7899395e057154341fa39f5fba7aff2c69396bb51d9fc1017143
kernel.iso    15,298,560 bytes  sha256 f3acfec583241b99ee9413de38e1d3e6e84d7ccb078b01a1edf24fecc74eab2c
init.elf          20,016 bytes  sha256 6cef8360a462c3e4f15c9a6cf4f6a7b48d19d7ae0a3dd28894d33c91691ea027
m6test.elf        40,216 bytes  sha256 6de4a4dd0148349340aae6628fb6e14579025325d8bcfe6c3f05b107f372ad0b
m7test.elf        40,080 bytes  sha256 c7341ac3502162df2b7b66c538397cf4ab8d725ea7fff245c935a09d2203bd2d
initramfs.cpio     1,024 bytes  sha256 d7e0938c992316975a496799be336f173ea4d46411c7acb0f5a56d728e6051d6
```

The panic and release hashes, per-log hashes, section layout, module/userland
layout, VFS/KFS diagnostics, syscall statistics, per-CPU timer values, PMM
counts, and the screenshot and KFS-image hashes are in
[`docs/evidence/stage1/m7-environment.txt`](docs/evidence/stage1/m7-environment.txt).
M0, M1, M2, M3, M4, M5, and M6 evidence remains byte-for-byte unchanged in the
same directory; the M6 matrix still records 82/82, M5 72/72, M4 67/67, M3 57/57,
M2 47/47, M1 28/28, and M0 13/13.

## Documentation

- [`KERNEL_STATUS.md`](KERNEL_STATUS.md) — implemented / partial / planned
  status, M7 and retained M6–M1 gates, M0–M7 test matrix, Stage 1–11 roadmap,
  and evidence rules.
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) — boot flow, linker layout,
  boot snapshot, PMM, per-process page tables, VMAs, page cache, COW, reclaim,
  swap, ATA, VFS/tmpfs/initramfs/block/KFS design, heap/slab,
  ACPI/APIC/IRQ/timer design, SMP/per-CPU/IPI/scheduler design, module snapshot,
  ELF loader, ring-3 and syscall design, CPU/exception design, and ownership
  boundaries.
- [`docs/TESTING.md`](docs/TESTING.md) — build and QEMU instructions, all 96
  test assertions, `-smp 4` procedures, swap/KFS-disk setup, panic, release
  persistence and secondary-superblock fallback, framebuffer verification, and
  reproducibility notes.
- [`docs/evidence/stage1/`](docs/evidence/stage1/) — captured serial logs,
  environment records, hashes, framebuffer screenshots, and the persistent KFS
  record.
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
kernel/mm/                physical frame allocator, heap, slab, VM/VMA/page
                          cache/reclaim, swap
kernel/fs/                tmpfs and KFS implementations
kernel/vfs.c              VFS objects, path/mount resolution, files, initramfs
kernel/block.c            named block-device registry
kernel/drivers/           framebuffer console, ATA PIO master/slave disk
kernel/debug/             logging, console lock, panic, symbols, unwinder
kernel/lib/               string/memory and formatter
kernel/tests/             in-kernel test framework, M0–M7 tests
kernel/boot.c             Limine requests, boot snapshot, MP snapshot, report
kernel/acpi.c             RSDP/RSDT/XSDT/FADT/MADT/HPET discovery
kernel/irq.c              external IRQ registry, dispatch, stats, LAPIC EOI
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
tools/test-qemu.sh        QEMU boot, swap/KFS disks, exit-code/marker validation
```
