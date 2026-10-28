# x86-64 Kernel — Stage 4 (M6)

A freestanding monolithic x86-64 kernel built from scratch. The current
milestone, **M6**, boots through Limine 12.9.6 under BIOS and UEFI64, owns its
physical frame allocator, per-process 4-level page tables, heap, and slab
caches, enforces W^X/NX policy and guard pages, discovers ACPI tables, brings up
the local APIC, one I/O APIC, and the HPET, dispatches external IRQ vectors, and
runs a calibrated 100 Hz LAPIC timer on every CPU. It starts the application
processors through Limine MP, installs per-CPU state, sends IPIs, performs TLB
shootdowns, and runs a per-CPU preemptive round-robin scheduler. On top of the
ring-3/syscall foundation it adds per-process address spaces with CR3 switching,
VMAs, `mmap`/`munmap`/`mprotect`, demand-zero and file-backed paging, copy-on-
write `fork` and `waitpid`, `memfd` descriptors, clock-based reclaim, and an ATA
swap device. It runs 82 in-kernel self-tests and drives both a serial console
and a framebuffer console.

**Status:** M0, M1, M2, M3, M4, M5, and M6 are complete and tested under
BIOS/UEFI64 with QEMU TCG and KVM, using four emulated CPUs. Stages 1–4 are
complete. Stages 5–11 are planned, not implemented. See
[`KERNEL_STATUS.md`](KERNEL_STATUS.md) for the living status, limitations,
roadmap, and evidence.

The userland is genuinely separate: `user/` has its own Makefile and links two
freestanding programs, `init.elf` and `m6test.elf`. The kernel consumes both as
Limine modules, and no user object or user symbol is linked into `kernel.elf`.
The only shared interface is the deliberately small, non-Linux ABI in
`uapi/syscall.h`.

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
build/selftest/logs/{bios,uefi}-{tcg,kvm}.log
```

For a release/idle kernel with no test code:

```bash
make SELFTEST=0
make SELFTEST=0 iso
```

The QEMU harness defaults to `-smp 4`; set `SMP_CPUS` to override it. Each
self-test boot also gets a fresh 16 MiB raw swap image attached as an ATA
primary-master disk on the q35 IDE controller, so the swap tests run against a
real block device rather than the RAM fallback.

## What M6 actually does

- Retains the M0–M5 boot snapshot, physical frame allocator, kernel-owned
  4-level page tables, W^X/NX image policy, guard pages, 8 MiB heap, slab
  caches, ACPI discovery, APIC/HPET setup, IRQ dispatch, LAPIC timer, SMP
  bring-up, IPIs, preemptive scheduler, separate userland, ELF loader, ring 3,
  checked user copies, and custom syscall ABI.
- Loads as a high-half ELF at `0xffffffff80000000` via Limine base revision 6
  and switches to a kernel-owned stack with a dedicated guard page.
- Creates a PML4 per process with the user half zeroed and the kernel half
  (PML4 entries 256–511) shared, so the kernel image, HHDM, MMIO window, and
  per-CPU structures remain mapped without duplication. `paging_destroy_
  address_space()` frees the user page-table hierarchy when the process dies.
- Carries the owning process and CR3 in each scheduler thread and switches CR3
  during the context switch when the next thread belongs to another address
  space. `sched_create_user()` creates process-bound ring-3 threads;
  `sched_release_thread()` releases the slot after reaping.
- Tracks up to 64 VMAs per process. `mmap` supports anonymous and file-backed
  mappings, `MAP_PRIVATE`/`MAP_SHARED`, `MAP_FIXED` or automatic placement in
  `[0x1000000000, 0x7000000000)`, and page-aligned lengths. `munmap` removes
  pages and splits/merges areas; `mprotect` changes permissions and preserves
  COW state. Executable+writable anonymous mappings are rejected.
- Demand-pages anonymous memory on first touch, including the 16 KiB user
  stack, and keeps ELF image segments eagerly loaded into anonymous VMA-backed
  pages so the frozen M5 load/query semantics remain valid.
- Implements a file-backed page cache: a static pool of 16 `vm_file` objects,
  128 cached pages per file, and `memfd_create`/`read`/`write`/`lseek`/`close`.
  Shared writable mappings update the cache and write back on unmap or reclaim;
  private mappings start read-only/COW and never modify the file.
- Implements COW `fork`: the child gets a new PML4, copied VMA metadata, a
  duplicated descriptor table, and shared physical pages. Every private PTE is
  made read-only with `PAGE_COW`; a write fault copies the page and gives the
  writer a private frame. Shared mappings stay shared. `waitpid` reaps the
  child, returns its status, and releases the address space and thread slot.
- Reclaims under pressure with a clock policy over up to 8,192 managed page
  descriptors. Each descriptor records refcount, mapcount, backing file/page,
  reference and dirty state; a reverse lookup maps physical frames back to the
  owning PTE. Clean file-cache pages are freed, dirty file pages are written
  back before eviction, and single-mapped anonymous pages are swapped out.
  TLB flushes happen after the VM lock is released.
- Swaps over an ATA PIO primary-master disk. The 16 MiB harness image has an
  8-sector header and 4,095 4 KiB slots; when no ATA disk is present,
  `swap_init()` falls back to a 256-page static RAM backend. Swap-in restores
  the page and frees the slot.
- Adds 9 syscalls to the frozen M5 five-call prefix: `mmap=6`, `munmap=7`,
  `mprotect=8`, `fork=9`, `waitpid=10`, `memfd_create=11`, `read=12`,
  `lseek=13`, and `close=14`. The M5 prefix remains `write=1` through
  `gettid=5`; the M5 table test checks that frozen prefix while the M6 test
  checks the full 14-call table.
- Runs a second separate ring-3 program, `m6test.elf`, as pid 2. It exercises
  anonymous `mmap`/`mprotect`/`munmap`, 32-page demand paging, a `memfd` with
  shared and private file mappings, COW `fork`, shared file inheritance across
  `fork`, and `waitpid`, then exits 0. The kernel test asserts the process
  status and the fork/mmap/memfd/read/lseek/close statistics.
- Runs 82 self-tests, including 10 M6 address-space/VMA/fault/page-cache/COW/
  reclaim/swap/syscall/user-program tests. Pass writes `0x10` to QEMU port
  `0x501` (exit 33); failure or panic writes `0x11` (exit 35).
- Release builds start the scheduler on all four CPUs, enable interrupts,
  launch the separate init module, wait for status 0, print
  `M6 boot complete; ring-3 init exited status=0; VM/swap active; SMP scheduler
  active on 4 CPUs, idling`, and halt in the idle threads with the LAPIC timers
  running. The release build does not start `m6test.elf`; the M6 test program is
  exercised by the self-test suite.

## What M6 does not do

No device interrupts, MSI/MSI-X, I/O APIC routing, or interrupt affinity.
Every I/O APIC redirection remains masked; the LAPIC timers and IPIs are the
only enabled interrupt sources. x2APIC is unsupported, exactly one I/O APIC is
accepted, and the static CPU limit is eight (four tested). ACPI tables, the
LAPIC, the I/O APIC, and the HPET must be below 4 GiB.

No `exec`, signals, process groups, sessions, credentials, or multi-threaded
processes. `fork` is supported only for the calling single-threaded process;
there is no `clone`, `vfork`, `posix_spawn`, or thread creation from user mode.
The process table is a static 16-entry pool, and each process has a 16-entry
descriptor table. PIDs are assigned when a process starts, not when it is
loaded. There is no PID reuse policy beyond the static pool.

No filesystems or persistent files. `memfd_create` provides anonymous in-memory
files only; there is no `open`, directory, mount, or block-device namespace.
`mmap` supports only the fixed user window, page-aligned offsets, and a 128-page
cache per file. There is no `mremap`, `madvise`, `msync`, `mlock`, userfaultfd,
huge user page, KPTI, PCID/INVPCID, 5-level paging, page migration, OOM killer,
swap encryption, swap hotplug, multiple swap devices, or swap readahead.

The VM pools are static: 64 VMAs per process, 16 processes, 16 files, 128 cache
pages per file, and 8,192 managed page descriptors (32 MiB of reclaimable
memory). Reclaim is a single-clock policy driven by a low watermark; it is not
an LRU with per-zone balancing. The ATA swap path is polling PIO on the primary
master only, and the harness swap image is 16 MiB. The RAM fallback is 256
pages.

Ring 3 still runs only on the BSP in the recorded matrix. The scheduler can
switch CR3 per thread, but user processes are pinned to the BSP at creation, and
there is no load balancing, migration, priority/deadline policy, sleep/wakeup
queue, or blocking wait other than the `waitpid` spin. The heap, PMM, and slab
allocators remain non-concurrency-safe; the VM layer has its own IRQ-safe
spinlock, but user faults are expected on the BSP in this milestone.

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

The recorded M6 matrix is 82/82 in all four configurations, each with
`-smp 4`:

| Firmware | Acceleration | Result |
| --- | --- | --- |
| BIOS | QEMU TCG | PASS, 82/82 |
| UEFI64 | QEMU TCG | PASS, 82/82 |
| BIOS | QEMU KVM | PASS, 82/82 |
| UEFI64 | QEMU KVM | PASS, 82/82 |

Every positive log reports `M6 build m6-dev (2026-10-28T10:37:35Z)`,
`module: copied=2`, `swap: device=ata slots=4095`, `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`, the ring-3 init output,
`user: pid=1 ... exited status=0`, the `m6test` ring-3 lines,
`user: pid=2 ... exited status=0`, and `[TEST] summary: 82 passed, 0 failed`.
The deliberate page-fault build runs all 82 tests, then produces a structured
`#PF` panic report and resolved trace, with QEMU exit 35. The release build
launches the same separate init module, waits for status 0, then reaches the
M6 idle message with the VM/swap layer and scheduler running on all four CPUs.
Logs, the 1280×800 framebuffer screenshot, and the environment record are in
[`docs/evidence/stage1/`](docs/evidence/stage1/). The four normal logs share
self-test build `m6-dev (2026-10-28T10:37:35Z)`; the panic build is
`10:44:11Z` and the release build is `10:44:26Z`.

Recorded self-test artifacts:

```text
kernel.elf   9,061,312 bytes  sha256 445db4ecc6b9144d86451f056c848251e987f93aaa96fc6e12ba83ba05c3284e
kernel.iso  13,449,216 bytes  sha256 0b531f8a55eb4e1db7e9f2025df57c70e8cb8a0f894f47f74e7fb071610531a8
init.elf        20,016 bytes  sha256 c02f197d4348a8aecbdfcae6c8e5281f42e0ade75257c3ee9ce8475c15359900
m6test.elf      40,216 bytes  sha256 3eb98cd1b88794b492bf424555e14aa23ceb35b255a8d2ca076a6e1e92659122
```

The panic and release hashes, per-log hashes, section layout, module/userland
layout, VM/swap diagnostics, syscall statistics, per-CPU timer values, PMM
counts, and the screenshot hash are in
[`docs/evidence/stage1/m6-environment.txt`](docs/evidence/stage1/m6-environment.txt).
M0, M1, M2, M3, M4, and M5 evidence remains byte-for-byte unchanged in the same
directory; the M5 matrix still records 72/72, M4 67/67, M3 57/57, M2 47/47,
M1 28/28, and M0 13/13. The UEFI/KVM M6 capture needed two retries because
Limine stalled before kernel entry; the third attempt passed 82/82. This is the
same pre-kernel OVMF/QEMU/Limine flake recorded for earlier milestones, not a
kernel test failure.

## Documentation

- [`KERNEL_STATUS.md`](KERNEL_STATUS.md) — implemented / partial / planned
  status, M6 and retained M5/M4/M3/M2/M1 gates, M0–M6 test matrix, Stage 1–11
  roadmap, and evidence rules.
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) — boot flow, linker layout,
  boot snapshot, PMM, per-process page tables, VMAs, page cache, COW, reclaim,
  swap, ATA, heap/slab, ACPI/APIC/IRQ/timer design, SMP/per-CPU/IPI/scheduler
  design, module snapshot, ELF loader, ring-3 and syscall design, CPU/exception
  design, and ownership boundaries.
- [`docs/TESTING.md`](docs/TESTING.md) — build and QEMU instructions, all 82
  test assertions, `-smp 4` procedures, swap-disk setup, panic, release, and
  framebuffer verification, and reproducibility notes.
- [`docs/evidence/stage1/`](docs/evidence/stage1/) — captured serial logs,
  environment records, hashes, and framebuffer screenshots.
- [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) — vendored Limine header
  and font provenance/licensing.

## Layout

```text
include/                  freestanding C headers and kernel interfaces
uapi/                     shared syscall ABI used by kernel and userland
user/                     separate freestanding userland: entry, start, init,
                          m6test, userlib, linker script, and its own Makefile
kernel/arch/x86_64/       entry, serial, CPUID/MSR, GDT/TSS, IDT/stubs,
                          exceptions, syscall/ring-3 entry, PIC, APIC,
                          timer, paging, QEMU exit
kernel/mm/                physical frame allocator, heap, slab, VM/VMA/page
                          cache/reclaim, swap
kernel/drivers/           framebuffer console, ATA PIO disk
kernel/debug/             logging, console lock, panic, symbols, unwinder
kernel/lib/               string/memory and formatter
kernel/tests/             in-kernel test framework, M0–M6 tests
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
tools/make-iso.sh         hybrid ISO assembly
tools/test-qemu.sh        QEMU boot, swap disk, exit-code/marker validation
```
