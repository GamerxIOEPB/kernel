# Boot path and memory management

Covers the Limine boot path, PIE/KASLR layout, initial requests, physical and virtual memory, page tables, heap, slab, VMAs, page cache, reclaim, and swap. See the [architecture overview](README.md) for the document map.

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
                                print the build banner (`kernel: M37 build <id> (<date>)`) and stack-protector report, then the startup reports for instrumentation, measured boot, Secure Boot, CFI, KPTI/PCID/CET, keyring/keyseal, attestation, speculation, and microcode, the M38–M54 markers, rotation report, and runtime base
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
`m15test.elf`, `m16test.elf`, `m17test.elf`, `m20test.elf`, and the five M12
module ELFs are copied into the kernel arena while that memory is still valid.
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
