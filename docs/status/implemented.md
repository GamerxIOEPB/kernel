# Implemented and tested inventory

Historical implementation and test inventory for M0 through M32. Later milestones are described in [milestone notes](milestone-notes.md), [milestone gates](milestone-gates.md), and the [verification matrix](verification-matrix.md).

## Implemented and tested

This section preserves the historical implementation and test inventory for
M0–M32. M33–M47 gate tables are in the
[milestone gates](milestone-gates.md) (with the M33 gate in
[gate verification](../testing/gate-verification.md)), and M48–M54 records are
in the [verification matrix](verification-matrix.md). M49–M54 summaries are in
[milestone notes](milestone-notes.md), the full per-test index is in
[test cases](../testing/test-cases.md), and the completed Stage 13 scope is in
the [Stage 13 plan](../plans/stage13.md).

### M0: boot foundation

M0 remains complete and its original logs are retained unchanged. It provides:

- A high-half ELF loaded by Limine 12.9.4 under both BIOS and UEFI64, with
  base revision 6 and 4-level paging.
- A kernel-owned 64 KiB `.bss` stack; the bootloader stack is abandoned before
  entering C.
- Nine Limine request structures (bootloader, firmware, command line, HHDM,
  paging mode, memory map, executable address, RSDP, TSC frequency) plus the
  base-revision marker. M1 adds the framebuffer request, M4 adds the MP
  request, and M5 adds the module request, bringing the current tree to
  twelve.
- Boot validation and reporting for loader/version, firmware, command line
  (`m4` in the current tree; the historical M0 logs recorded their own value),
  HHDM, kernel physical/virtual addresses, paging mode, TSC frequency,
  physical memory map, and RSDP checksums.
- COM1 serial output at 115200 8N1 with polling transmit and a custom
  formatter; no host libc, no libgcc, no undefined symbols, and no runtime
  relocations.
- Four `PT_LOAD` program headers: writable Limine requests, RX text, R
  rodata, and RW data/BSS.
- `isa-debug-exit` result reporting: normal pass exits QEMU 33, failure exits
  35, and release builds halt forever.

M0 evidence (unchanged): [`bios-tcg.log`](../evidence/stage1/bios-tcg.log),
[`uefi-tcg.log`](../evidence/stage1/uefi-tcg.log),
[`bios-kvm.log`](../evidence/stage1/bios-kvm.log),
[`uefi-kvm.log`](../evidence/stage1/uefi-kvm.log). M0 was 13/13 in each
configuration; the current 82-test matrix is in the table above. The M0
failure-injection logs and release-idle log are also preserved in the evidence
directory.

### M1: CPU state, exceptions, and diagnostics

This subsection records the M1 milestone that is retained in the current tree.
M2 keeps the M1 CPU, exception, diagnostic, and framebuffer work and replaces
the M1 memory-ownership boundary with kernel-owned page tables and allocators.

#### CPUID, MSR, and control registers

- `cpu_cpuid(leaf, subleaf)` helper and MSR read/write helpers.
- Runtime detection of vendor/brand/family/model/stepping, MSR, TSC, PSE,
  PGE, PCID, INVPCID, FSGSBASE, APIC, x2APIC, NX, SMEP, SMAP, LA57, RDTSCP,
  and TSC-deadline.
- `cpu_apply_controls()` enables EFER.NXE (when supported), CR0.WP
  (unconditionally), and CR4.PGE/SMEP/SMAP (when reported by CPUID). It then
  reads back the state and panics if a requested control did not stick.
- `cpu.controls` verifies the readback and CR0/CR4/EFER bits. `cpu.cpuid`
  re-reads CPUID leaf 0 and compares the vendor string with the detected
  state. `cpu.msr` performs a save/write/read/restore probe on
  `MSR_IA32_LSTAR`.

In M1 the kernel still ran on Limine's page tables, so NX was enabled at the
CPU level without a kernel-owned NX/W^X policy. M2 replaces those tables and
enforces the policy described below. SMEP/SMAP are enabled when available; at
M2 there were no user pointers. M5 adds user mappings and routes every user
access through checked copy helpers rather than raw dereferences.

#### GDT, TSS, and IST stacks

- Seven GDT entries per CPU: null, kernel code (`0x08`), kernel data (`0x10`),
  user data (`0x18`), user code (`0x20`), and a two-slot 64-bit TSS descriptor
  at selector `0x28`. M1–M3 install one GDT on the BSP; M4 installs a
  per-CPU GDT/TSS/IST set (see the M4 section).
- A 104-byte TSS with `rsp0` pointing at the main kernel stack top and IST1,
  IST2, and IST3 pointing at separate 16 KiB stacks in `.bss`. In M4 these
  become per-CPU TSS images and per-CPU IST stacks; `rsp0` still points at the
  per-CPU boot stack and remains unused until ring 3 exists.
- `lgdt`, a far return to reload CS, reload of DS/ES/FS/GS/SS, and `ltr`.
- `KASSERT` checks after installation for CS, SS, and the task register.
- `arch.gdt` validates the SGDT pointer, descriptor configuration bits,
  selectors, task register, TSS `rsp0`, all three IST pointers, their
  alignment, and their distinctness.

The CPU owns the accessed bit on loaded segment descriptors and the busy bit
on the loaded TSS. The test masks those hardware-updated bits when checking
the configured attributes, then checks the live selectors and task register
separately.

The user code/data descriptors are present so the layout is ready for a later
ring-3 stage, but M1 does not enter ring 3. The TSS `rsp0` value is not
exercised by a privilege transition.

#### IDT, exception stubs, and probes

- 256 IDT entries and 256 assembly stubs. Vectors 0–31 use the correct
  error-code convention: vectors 8, 10, 11, 12, 13, 14, 17, 21, 29, and 30 do
  not get a synthetic error word; all others push a zero before the vector.
- One common stub saves fifteen general-purpose registers, builds the
  22-word `struct exception_frame`, calls `exception_dispatch()`, restores the
  registers, discards the vector/error words, and executes `iretq`.
- Interrupt gates are `0x8E`; `int3` (vector 3) and overflow (vector 4) are
  DPL3 gates. Double fault, NMI, and machine check are wired to IST1, IST2,
  and IST3 respectively.
- `exception_dispatch()` treats a nested exception or an exception during a
  panic as fatal, records probe results for the four tested vectors, and sends
  every other exception to the structured panic path.
- The CPU pushes SS:RSP only when an exception changes privilege or switches to
  an IST stack. For a ring-0 exception on the current stack those frame slots
  hold live caller stack words. `exception_dispatch()` therefore builds a
  reporting copy: for ring-0 non-IST exceptions it sets the copy's RSP to the
  address of the frame's saved RSP slot and its SS to the live SS. The
  hardware frame used by `iretq` is not modified. `exc.breakpoint` asserts that
  the reported RSP lies inside the main kernel stack and that the reported SS
  is the kernel data selector.
- Page-fault decoding covers present, write, user, reserved-bit, instruction
  fetch, protection-key, shadow-stack, and SGX bits. `page_fault_format()`
  renders the same bits for panic and probe reports.
- `exc.breakpoint`, `exc.invalid_opcode`, `exc.general_protection`, and
  `exc.page_fault` execute real faulting instructions through the real IDT.
  The test-only probe mechanism redirects the saved RIP to a resume stub after
  the handler records the frame, avoiding instruction-length decoding in the
  test path. A mismatched vector is fatal.
- `exc.page_fault_decode` checks every defined error-code bit and the
  error-code classification for double fault, general protection, page fault,
  breakpoint, and invalid opcode.
- `arch.idt` validates all 256 entries, handler addresses, gate types,
  selectors, reserved fields, IST assignments, and the DPL3 breakpoint gate.

#### PIC

- The two 8259 PICs are remapped from the legacy vectors to `0x20`/`0x28`,
  configured for cascade and 8086 mode, and then fully masked.
- `arch.pic` reads back `0xFFFF` from both mask registers.
- M1 itself had no APIC/IOAPIC setup, interrupt unmask, EOI path, or timer;
  `cli` was executed at entry and the kernel never executed `sti`. M3 retains
  the PIC masking and adds the LAPIC timer described below.

#### Panic reports, unwinder, and symbols

- `kpanic()` and `kpanic_exception()` disable interrupts, reinitialize serial,
  print the build ID/date and reason, dump the exception vector/error, RIP,
  CS/RFLAGS/RSP/SS, CR2/CR3/CR0/CR4/EFER, all saved general-purpose registers,
  page-fault flags, and a stack trace, then halt.
- Self-test and panic-test builds exit QEMU with status 35 on panic; release
  builds halt forever. Nested panics take a dedicated nested path instead of
  recursing.
- The unwinder walks frame pointers on the main kernel stack, bounds every
  read to `[kernel_stack_bottom, kernel_stack_top)`, caps the trace at 24
  frames, and resolves each address through the generated symbol table.
- `debug.unwind` deliberately keeps `unwind_middle` and `unwind_outer` frames
  (the build uses `-fno-optimize-sibling-calls` and test barriers) and checks
  that both plus `m1_test_unwind` appear.
- `tools/gen-symbols.py` performs a two-pass link: the first link reserves a
  fixed `.ksymtab` (64 KiB through M4, 128 KiB in M5), `nm` output generates
  assembly, and the second link fills the reservation without moving code or
  data. In the recorded M1 self-test link the section was at
  `0xffffffff8002a650`, size `0x10000`, and `__kernel_end` was
  `0xffffffff8003a650`; panic and release links place it at different addresses
  because their text sizes differ. For the recorded M1 self-test link,
  first-pass and final addresses for `__kernel_start`, `_start`, `kmain`,
  `__ksymtab_start`, and `__kernel_end` match exactly. M2's larger image used a
  `.ksymtab` at `0xffffffff8007c000` and 575 runtime symbols; M3
  used `0xffffffff80083000` and 625; M4 used `0xffffffff80232000` and 749
  symbols in self-test/panic links; M5 uses `0xffffffff80439000` and 813.
  The exact current layout is in the M5 environment record.
- `debug.symbols` checks symbol count, lookup of `kmain` and `_start`, exact
  symbol addresses/offsets, and formatted output.

#### Framebuffer console

- The Limine framebuffer request is validated for the RGB memory model,
  16/24/32 bpp, pitch, and channel masks. The first framebuffer is used.
- The console writes serial first and mirrors to the framebuffer once
  initialization succeeds. Before initialization, output is serial-only.
- The vendored `font8x8_basic.h` provides ASCII glyphs 0x20–0x7E; other
  characters render as `?`. At 1280×800 the console uses scale 2, an 80×50
  grid, and black/white cells with line scrolling.
- `fb.pixels` fills a rectangle, reads a pixel back, and checks that only the
  green channel is set. `fb.console` writes a newline and a `W`, then reads
  every pixel in the resulting cell and requires both foreground and
  background pixels.
- The supplementary screenshot is stored as
  [`m1-framebuffer.png`](../evidence/stage1/m1-framebuffer.png)
  (1280×800, SHA-256 `0ac8fe565a73f00f94ca0b434232af25a1e6ca8f83e2ed8370d588328371feb0`).
  It was captured from the final release build (`18:59:22Z`); the pixel
  readback tests in the self-test build remain the primary gate evidence.

#### Assertions and build checks

- `_Static_assert` covers GDT entry size (8), TSS size (104), GDT entry count
  (7), IDT entry size (16), IDT entry count (256), exception-frame size and
  offsets, and symbol-record size (16).
- `KASSERT` checks the live CS, SS, and task register immediately after the
  GDT/TSS load.
- The strict build uses `-Wall -Wextra -Werror -Wformat=2
  -Wmissing-prototypes -Wstrict-prototypes -Wold-style-definition -Wvla
  -Wpointer-arith -Wwrite-strings -Wshadow -Wundef`.
- At M1 the linked self-test ELF had four `PT_LOAD` segments, no undefined
  symbols, and no runtime relocations. Since M26 the kernel is ET_DYN/PIE with
  five program headers including `PT_DYNAMIC` and only relative relocations;
  the current contract is recorded under the M26 gate; M27's one-page
  `.entry.text` layout is recorded under the M27 gate.

### M1 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 14 | `cpu.cpuid` | CPUID helper agrees with detected vendor; leaf 1 is available |
| 15 | `cpu.msr` | MSR read/write/restore works on `IA32_LSTAR` |
| 16 | `cpu.controls` | NX/WP/PGE/SMEP/SMAP readback matches detected support |
| 17 | `arch.gdt` | SGDT, descriptors, selectors, TR, TSS, and three IST stacks |
| 18 | `arch.idt` | All 256 gates, handlers, IST wiring, and DPL3 `int3` |
| 19 | `arch.pic` | Both PIC masks read back as fully masked |
| 20 | `exc.breakpoint` | Real `int3` delivers to the IDT; frame, kernel-stack RSP, and SS are recorded |
| 21 | `exc.invalid_opcode` | Real `ud2` delivers `#UD` |
| 22 | `exc.general_protection` | Real bad-segment load delivers `#GP` with error `0x28` |
| 23 | `exc.page_fault` | Real unmapped read delivers `#PF`, CR2, and decode |
| 24 | `exc.page_fault_decode` | Every defined page-fault bit and error-code class |
| 25 | `debug.symbols` | Generated symbol lookup and formatting |
| 26 | `debug.unwind` | Frame-pointer trace retains caller frames |
| 27 | `fb.pixels` | Framebuffer rectangle fill and pixel readback |
| 28 | `fb.console` | Glyph cell contains both foreground and background ink |

The 13 M0 tests are unchanged in intent; `boot.cmdline` still expects the
command line `m4`, unchanged since M2. See the [test cases](../testing/test-cases.md)
for the current per-test index and assertions; this page preserves the
historical M0–M32 inventory.

### M2: physical memory, page tables, heap, and slab

#### Boot snapshot and safe access

- `boot_snapshot()` runs after the base-revision check and before any allocator
  or page-table work. It copies loader name/version, command line, firmware,
  HHDM offset, kernel physical/virtual bases, TSC frequency, paging mode, the
  full memory map (up to 512 entries, copied by value with a kernel-owned
  pointer array), the RSDP response, and the first framebuffer descriptor into
  `.bss`. Strings are copied with a 256-byte capacity. EDID and video-mode
  arrays are deliberately dropped because the kernel does not use them.
- After the copy, every live Limine response pointer is set to `NULL`. A stale
  dereference therefore fails immediately instead of becoming a use-after-free
  after bootloader memory is reclaimed. `boot_*` accessors return only the
  kernel copies.
- `boot.snapshot` checks that every returned memory-map entry, framebuffer
  descriptor, RSDP response, loader string, and command-line string lies inside
  the kernel image. `pmm.reclaim` reads the same accessors again after the
  bootloader ranges have been released.

#### Physical frame allocator

- `kernel/mm/pmm.c` manages physical addresses below 4 GiB: 1,048,576 4 KiB
  frames. Two static 128 KiB bitmaps in `.bss` track used and allocated frames;
  no allocator metadata comes from bootloader memory.
- The bitmap starts fully used. `LIMINE_MEMMAP_USABLE` ranges are freed;
  `LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE` ranges are recorded as deferred (up to
  64 ranges) and are not allocatable yet. Every other memory-map type, notably
  ACPI, reserved, framebuffer, and executable/module ranges, stays reserved.
  Frame 0 is reserved unconditionally because zero is the allocator's failure
  value and firmware may report page 0 as usable. The kernel image's physical
  range is reserved explicitly.
- Memory-map entries are clamped to the 4 GiB window. A map extending above
  4 GiB produces a warning; that memory is reported but never handed out.
- `pmm_alloc_frames(count)` performs a first-fit search for a contiguous run,
  marks the frames used and allocated, zeroes the whole run through the HHDM,
  and returns the physical base. Zero, an over-free request, and a request
  larger than the managed frame count are rejected with a warning and no state
  change. `pmm_alloc_frame()` is the single-frame wrapper.
- `pmm_free_frames()` validates alignment, range, and the allocated bit before
  clearing it. Double frees, frees of reserved frames, and out-of-range frees
  panic. Statistics count free, allocated, deferred, reserved, usable, and
  reclaimed frames; `pmm.stats` and the allocator tests check them exactly.
- `pmm_reclaim_bootloader()` runs only after the snapshot is complete, the
  kernel-owned CR3 is active, the framebuffer and RSDP have been consumed, and
  the boot report is finished. It releases every deferred frame except any
  frame overlapping the kernel image, records the first reclaimed frame, and
  drains the deferred count to zero. The recorded runs reclaimed 467 frames on
  BIOS/TCG and 10,305 on UEFI/TCG.

#### Kernel-owned page tables

- `kernel/arch/x86_64/paging.c` allocates a new PML4 from the PMM and builds
  4-level tables. Page-table frames are zeroed by the PMM before use.
- The direct map covers `HHDM + 0..4 GiB` with 2 MiB huge pages, read/write,
  NX, and global. A 2 MiB chunk overlapping the framebuffer gets `PAGE_PCD`
  (cache disable). If the framebuffer extends above 4 GiB, only those extra
  framebuffer chunks are mapped, also with `PAGE_PCD`; the rest of memory above
  4 GiB is not direct-mapped.
- The kernel image is mapped with 4 KiB pages derived from the linker symbols:
  `.text` is read/execute with NX clear, `.rodata` is read-only with NX set,
  and `.data`/`.bss` are read/write with NX set. All kernel mappings are
  supervisor-only. No page is both writable and executable.
- The page immediately below `kernel_stack_bottom` is `kernel_stack_guard`. It
  is part of the image mapping and is explicitly unmapped before the CR3
  switch, so overflow of the main kernel stack hits a real not-present fault.
- `paging_init()` writes the new PML4 to CR3. `paging_flush_tlb()` toggles
  CR4.PGE around the CR3 reload so global translations inherited from Limine
  cannot survive. The code then verifies `__kernel_start` translates to the
  recorded physical base before continuing.
- `paging_query`, `paging_map_page`, `paging_map_range`, `paging_unmap_page`,
  and `paging_protect_page` walk and edit the tables. Mapping rejects
  unaligned addresses and panics on a duplicate present mapping; range mapping
  checks overflow and page alignment and rolls back earlier pages if a later
  page fails. Unmap and protect fail if the page is not present. Leaf changes
  use `invlpg`; TLB maintenance is local to the bootstrap processor.
- `paging_query` reports present, writable, user, executable, huge, and the
  translated physical address, and understands 1 GiB and 2 MiB huge entries.
  There is no page-table-frame teardown: unmapping a leaf frees the data frame
  only if the caller frees it, while the intermediate table frames remain
  allocated. `paging.map` accounts for the three table frames created by the
  scratch mapping.

#### Heap

- `kernel/mm/heap.c` maps a fixed 8 MiB region at
  `HEAP_VIRTUAL_BASE = 0xffffc00000000000`, starting one page above the base.
  The page at the base is an unmapped low guard; the page immediately above
  the 8 MiB region is an unmapped high guard. The 2,048 payload pages are
  allocated from the PMM and mapped read/write, NX, supervisor.
- The allocator is a first-fit free list with a 64-byte block header and an
  80-byte minimum block. Allocation splits free blocks; free coalesces with
  the physical neighbors. Default alignment is 16 bytes; `heap_alloc_aligned`
  accepts power-of-two alignments from 16 through 4096 and records the user
  offset so `heap_free` can validate the exact pointer.
- Size and alignment arithmetic is checked before use. Zero-size requests,
  non-power-of-two or oversized alignments, size overflow, and exhaustion
  return `NULL`, increment `failures`, and leave a message in
  `heap_last_error()`. They do not panic.
- `heap_zalloc` zeroes the payload. `heap_validate()` checks block magic,
  bounds, sizes, physical links, flags, live-allocation metadata, free-list
  links and membership, the end-of-heap sentinel, and byte accounting.
  `heap_get_stats()` exposes total, mapped, free, used, allocated, peak,
  block, allocation, free, and failure counts.
- The heap is fixed-size and never grows. A failed allocation can be retried
  after frees; `heap.exhaustion` proves full recovery to one 8 MiB free block
  and a subsequent small allocation.

#### Slab

- `kernel/mm/slab.c` builds caches on top of the heap. A cache accepts a
  non-empty name, object sizes from `sizeof(void *)` through 2048 bytes, and a
  power-of-two alignment from `sizeof(void *)` through 4096 bytes. Objects are
  padded to the requested alignment and carry an embedded free-list pointer.
- Each slab is one page obtained from the heap with page alignment. The slab
  header stores the cache, next-slab link, and capacity; allocation pops from
  the embedded free list, `zalloc` zeroes the object, free pushes it back, and
  destroy returns every slab page to the heap.
- Cache statistics track slab count, capacity, in-use/peak-in-use, allocations,
  and frees. `kmem_cache_validate()` walks the slab and free lists, checks
  object alignment and bounds, and verifies the accounting. `slab.basic` and
  `slab.grow` exercise 48/16 and 128/64 caches, including 80 live objects and
  at least three slabs.

#### Integration

The M2 boot order was: boot snapshot, symbol validation, CPU controls,
GDT/TSS/IDT/PIC, PMM, page tables and CR3 switch, heap, framebuffer console,
boot report, bootloader reclamation, then self-tests or the release idle loop.
The M2 build ID was `m2-dev`, the command line was `m2`, and the banner was
`M2`. All 47 M2-era tests executed after reclamation, so a stale bootloader
pointer or a broken reclamation path would fail the suite rather than hide in
an earlier phase. M3 retains the same ordering and inserts interrupt-hardware
initialization before reclamation; see the M3 integration note below.

### M2 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 29 | `boot.snapshot` | Every boot accessor returns kernel-owned memory, including map entries, framebuffer, RSDP, strings, and the M2-era command line |
| 30 | `pmm.stats` | Frame accounting sums to the total; usable/reserved/free/allocated/deferred values are consistent; frame 0 is not free |
| 31 | `pmm.alloc` | A frame is aligned, zeroed, writable/readable through the HHDM, and exactly accounted; free restores the prior stats |
| 32 | `pmm.contiguous` | An 8-frame contiguous run is aligned, individually writable through the HHDM, and fully restored on free |
| 33 | `pmm.stress` | 256 unique frames, pattern writes, exact accounting, and exact restoration after freeing |
| 34 | `pmm.exhaustion` | Zero, free+1, and max+1 frame requests are rejected without changing stats |
| 35 | `pmm.reclaim` | Deferred frames are drained; the first reclaimed frame is free and outside the image; snapshot accessors survive; a direct HHDM write/read succeeds |
| 36 | `paging.layout` | CR3 matches the kernel PML4; kernel virtual→physical is correct; HHDM is a 2 MiB RW/NX supervisor huge page; the deliberate address is unmapped |
| 37 | `paging.wx` | Text is RX, rodata is R/NX, data and BSS are RW/NX, all supervisor; no page is W+X |
| 38 | `paging.map` | New 4 KiB mapping, user flags false, write/read, protect to read-only, unmap; three page-table frames are accounted; a 4-page range maps/unmaps correctly |
| 39 | `paging.readonly` | A real write to rodata faults with present+write set and leaves the byte unchanged |
| 40 | `paging.nx` | A real instruction fetch from data faults with present+instruction set |
| 41 | `paging.guards` | Stack guard is exactly one page before the stack and unmapped; heap low/high guards are unmapped; real writes fault with not-present |
| 42 | `heap.basic` | Three allocations, 16-byte alignment, zeroed `zalloc`, contents, accounting, validation, and full coalescing on free |
| 43 | `heap.aligned` | 16/64/256/4096 alignments work; invalid alignment, zero size, and `SIZE_MAX` fail cleanly and leave the heap intact |
| 44 | `heap.stress` | 128 varied allocations keep their patterns; interleaved frees coalesce to one 8 MiB block with no failures |
| 45 | `heap.exhaustion` | 64 KiB allocations exhaust the heap once, report `heap exhausted`, and fully recover after frees |
| 46 | `slab.basic` | 48/16 cache allocations, zeroing, patterns, stats, frees, destroy, heap restoration, and invalid-create rejection |
| 47 | `slab.grow` | 80 live 128/64 objects across at least three slabs; all patterns survive; free and reallocation work; destroy restores the heap |

### M3: ACPI, APIC, HPET, interrupts, and timer

#### ACPI discovery

- `kernel/acpi.c` validates the bootloader-provided RSDP: signature, the
  20-byte v1 checksum, and for revision 2+ the 36-byte minimum length, the
  declared length (20–4096 bytes), and the extended checksum.
- It follows XSDT when the RSDP is revision 2+ and the XSDT address is
  nonzero; otherwise it follows RSDT. The root table must have the expected
  signature, a valid standard checksum, an entry-aligned length, no more than
  32 entries, and every entry must be below 4 GiB. Zero entries are skipped.
  A table that fails header, length, checksum, or physical-window validation is
  counted as invalid and does not become a usable table; a critical table that
  is missing, duplicated, or unparsable fails initialization.
- Exactly one FADT (`FACP`) and one MADT (`APIC`) are required; at most one
  HPET is allowed. FADT must be at least `0x50` bytes and provide a usable PM
  timer port (with the extended address path used when the legacy port is
  zero). Timer width is 24-bit or 32-bit according to the FADT flags.
- MADT parsing accepts processor LAPIC (type 0), I/O APIC (type 1), interrupt
  source override (type 2), NMI source (type 4), LAPIC address override
  (type 5), and x2APIC (type 9) records. Every record is bounds-checked, the
  LAPIC address must be aligned and nonzero, I/O APIC addresses are validated,
  and multiple LAPIC address overrides are rejected. It records up to 8
  LAPICs, 4 I/O APICs, 16 interrupt overrides, and 4 NMI sources.
- HPET parsing requires a system-memory address below 4 GiB, 4 KiB alignment,
  and a body of at least 56 bytes; it records the event-timer block ID,
  address, number, minimum tick, and page-protection field.
- Tables are accessed through the existing HHDM. There is no separate ACPI
  table copy or general AML interpreter. M9 adds a limited root `_PRT`/`PRTA`
  package walker for PCI INTx routing; there is no SRAT/other table consumer
  and no table unmap path. The physical-window checks reject any table, LAPIC,
  I/O APIC, or HPET address at or above 4 GiB.

#### LAPIC, I/O APIC, HPET, and MMIO

- `kernel/arch/x86_64/apic.c` allocates three 4 KiB PCD/PWT/NX/global mappings
  at `0xffffe00000000000`: LAPIC, I/O APIC, and HPET. The MMIO window is fixed;
  there is no general `ioremap`.
- Local APIC: reads `IA32_APIC_BASE`, rejects x2APIC when firmware left it
  enabled, programs the LAPIC base, verifies the enable bit, maps the page,
  validates ID/version, and compares the LAPIC ID with CPUID. It masks the
  timer, thermal, performance, LINT0, LINT1, and error LVTs, clears TPR and
  ESR, and enables the APIC through SVR `0xFF | (1 << 8)`.
- I/O APIC: M3 requires exactly one controller. It maps the page, validates
  ID/version/max-redirection (capped at `0x77`), masks every redirection, and
  reads every redirection register back to prove the mask stuck. No
  redirection is ever routed or unmasked.
- HPET: maps the block, validates nonzero revision, timer count,
  counter-size encoding, and nonzero femtosecond period, then enables the main
  counter if stopped, reads it once, and records that it is running. The HPET
  is not used as the clock source; it is initialized and observed only.

#### IRQ registry and dispatch

- `kernel/irq.c` owns a 256-entry handler table and
  dispatched/handled/unhandled/EOI/spurious counters. Vectors 32–254 are
  registrable; NULL handlers, out-of-range vectors, and duplicate
  registrations are rejected, and unregister requires the exact registered
  handler. M4 installs and clears handlers with compare-exchange atomics so
  IPI registration and dispatch are safe with multiple CPUs online.
- `exception_dispatch()` routes every vector ≥ 32 to `irq_dispatch()` instead
  of the exception/panic path. The spurious vector `0xFF` increments the
  spurious counter and returns without EOI. A registered handler increments
  handled and runs; an unregistered vector increments unhandled. M4 sends the
  LAPIC EOI and increments the EOI counter before invoking the handler, so a
  handler that context-switches cannot leave the vector in service on the old
  thread's stack.
- IDT gates are interrupt gates, so IF is clear during dispatch and handlers do
  not nest. Handlers receive the vector and saved frame. There is no deferred
  bottom half, IRQ threading, per-vector affinity, or dynamic vector
  allocation. M4 uses the same path for IPIs and the timer, and only asks the
  scheduler to preempt at IRQ exit.

#### Timer and monotonic clock

- `kernel/arch/x86_64/timer.c` calibrates the LAPIC timer over 50 ms against
  the ACPI PM timer at 3,579,545 Hz. A TSC-frequency calibration path exists,
  but ACPI discovery currently rejects a FADT without a usable PM timer, so the
  recorded path is always the PM timer.
- It programs divide-by-16, a one-shot `0xFFFFFFFF` calibration count with the
  LVT timer masked, derives the LAPIC frequency from the reference count,
  rounds the period to 100 Hz, and leaves a masked periodic timer programmed
  at the computed count. Accepted frequencies are 100 kHz–1 GHz; zero counts,
  overflow, and out-of-range results fail initialization.
- `timer_start()` unmasks the LVT timer in periodic mode and starts the 100 Hz
  (10 ms) tick. M4 added per-CPU timer startup through `timer_start_ap()`, and
  M5/M6 inherit it: each CPU keeps its own `timer_ticks`, and the BSP's per-CPU
  count also advances the global monotonic tick. The release build starts all
  CPUs, enables interrupts, launches the ring-3 init process, waits for status
  0, prints
  `M6 boot complete; ring-3 init exited status=0; VM/swap active; SMP scheduler
  active on 4 CPUs, idling`, and idles. The self-test build starts the BSP timer
  for the timer tests and the full per-CPU timer set during scheduler tests.
- `timer_ticks()` returns the calling CPU's 64-bit count of 10 ms periods;
  `timer_cpu_ticks(cpu)` reads another CPU's count; `clock_monotonic_ns()`
  returns the BSP `tick_count * 10,000,000`. There is no wall clock, TSC
  clocksource, one-shot/deadline mode, NTP-style adjustment, high-resolution
  timer, or deadline scheduling. The HPET counter is not read by the clock.
- The legacy PIC remains remapped and fully masked (`0xFFFF`), the LAPIC timer
  and IPI vectors are the only enabled interrupt sources, and all I/O APIC
  redirections stay masked.

#### Integration

The M3 boot order is: boot snapshot, symbol validation, CPU controls,
GDT/TSS/IDT/PIC, PMM, page tables and CR3 switch, heap, framebuffer console,
boot report, `irq_init`, ACPI discovery, APIC/HPET initialization, timer
calibration, bootloader reclamation, then self-tests or the release timer/idle
path. ACPI/APIC/HPET/timer initialization runs before reclamation because the
MMIO mappings allocate page-table frames. This preserves the M2 `pmm.reclaim`
contract: the recorded logs reclaim the same first frames (`0x1000` under BIOS,
`0x87000` under UEFI) even though M3 allocates three page-table frames and
three MMIO leaf mappings before reclamation. Every M3 test then executes after
bootloader memory has been released.

### M3 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 48 | `acpi.rsdp` | RSDP matches the boot response and validates; physical address is below 4 GiB and matches the page-table translation; root is RSDT or XSDT with a valid checksum; root choice agrees with RSDP revision; 1–32 tables and zero invalid tables |
| 49 | `acpi.tables` | Every retained table has a valid header, length, checksum, NUL-terminated signature, and physical translation below 4 GiB; FADT, MADT, and HPET are found and cached; absent and NULL lookups fail; FADT PM timer and aligned HPET address are usable |
| 50 | `acpi.madt` | LAPIC address is aligned; exactly one LAPIC and one enabled LAPIC; exactly one aligned I/O APIC; at least one interrupt override; ISA IRQ0 maps to GSI 2; an NMI source exists for the BSP or all processors |
| 51 | `apic.local` | LAPIC is initialized, x2APIC is off, MMIO mapping is RW/NX/supervisor/4 KiB and matches the physical base; LAPIC/CPUID IDs agree; version is valid; SVR is enabled with vector `0xFF`; TPR and ESR are zero; LVT timer is masked with vector `0x40` |
| 52 | `apic.ioapic` | I/O APIC is initialized and mapped; physical base matches ACPI; ID/version/max-redirection agree with MMIO; at least 16 redirections exist; every redirection reads back masked |
| 53 | `apic.hpet` | HPET is present and mapped; revision is nonzero, at least one timer, counter is 32- or 64-bit, period nonzero, main counter enabled and advancing |
| 54 | `irq.registry` | Invalid, out-of-range, NULL, and duplicate registrations fail; a test vector registers and dispatches; dispatch, handled, and EOI counters advance by exactly one; unregister requires the exact handler |
| 55 | `timer.calibration` | ACPI-PM calibration was used (not the TSC fallback); vector `0x40`, divide-by-16, frequency in 100 kHz–1 GHz, period is rounded `frequency / 100`; calibration counts are nonzero; PM timer advances; LVT is still masked |
| 56 | `timer.interrupts` | Timer starts; enabling interrupts delivers at least 10 ticks/dispatches/EOIs; handled and EOI deltas match dispatch; unhandled and spurious do not change; monotonic time advances by at least 100 ms; elapsed TSC is within 2× of the tick-derived expectation; ISR bit clears and current count stays within the period |
| 57 | `timer.monotonic` | Timer is started and at least 10 ticks have elapsed; `clock_monotonic_ns()` equals `ticks * 10 ms`; after waiting for two more ticks, ticks and monotonic time advance and dispatch/EOI counts remain equal |

### M4: application processors, IPIs, SMP synchronization, and scheduler

#### MP startup and per-CPU state

- `kernel/boot.c` requests and snapshots the Limine MP response with x2APIC
  disabled. The snapshot records the CPU count, BSP index, per-CPU LAPIC IDs,
  and whether the bootloader marked x2APIC enabled. `boot_mp_detach()` releases
  the live Limine pointers after every AP has switched to kernel-owned state.
- `kernel/smp.c:smp_init()` requires an available MP response, a CPU count of
  1–8 (`KERNEL_MAX_CPUS`), a BSP index inside that set, and a BSP LAPIC ID that
  matches the one already detected through the local APIC. It rejects a
  per-CPU layout that disagrees with the MP response.
- Each AP receives a small `struct ap_bootstrap` containing the top of its
  kernel stack, the kernel PML4 physical address, its CPU index, and its LAPIC
  ID. Limine's MP trampoline jumps to `ap_entry`, which loads the kernel CR3 and
  stack, calls `ap_main`, and never returns to the bootloader.
- `ap_main` installs per-CPU state, a per-CPU GDT/TSS/IST set, the shared IDT,
  the CPU control settings, and its local APIC. It restores the per-CPU GS base
  after the GDT reload, marks the CPU online, and parks with interrupts enabled
  and `hlt` until `smp_scheduler_ready` is published. It then calls
  `sched_ap_enter()`. AP startup has a 5-second TSC deadline; failure to bring
  every CPU online fails `smp_init()`.
- `struct percpu` is a static, page-aligned array of eight entries. The first
  member is the self pointer, and `%gs:0` always resolves to the current entry.
  Each entry holds the CPU index, LAPIC ID/version, online/timer flags, kernel
  stack top, exception nesting depth, timer and IPI counters, GDT entries and
  pointer, TSS, and dedicated boot (32 KiB), idle (32 KiB), double-fault, NMI,
  and machine-check (16 KiB each) stacks. Every stack has its own unmapped
  4 KiB guard page.
- The MP request and AP startup run before `pmm_reclaim_bootloader()`. APs
  allocate no PMM frames; `boot_mp_detach()` runs before reclamation, so no AP
  retains a pointer into bootloader memory. `ap_entry` and the AP scheduler
  entry are part of this tree, not copied bootloader code.

#### IPIs and TLB shootdown

- Four fixed IPI vectors are registered through the normal IRQ registry:
  reschedule `0xE0`, TLB `0xE1`, call `0xE2`, and ping `0xE3`. The ICR is a
  single per-CPU register pair, so `apic_send_ipi()` and
  `apic_send_ipi_all_but_self()` serialize programming it with the `ipi_lock`
  spinlock and interrupt disabling, then wait for delivery.
- Ping increments the target's per-CPU `ipi_count`. Reschedule sets the
  target's `need_resched` flag. The TLB handler flushes the local TLB and
  increments a global acknowledgement counter. The call handler executes the
  function stored in that target's single call slot in interrupt context, then
  publishes completion and clears the slot.
- `smp_call_async()` accepts one outstanding request per target CPU and rejects
  a second request rather than queueing it. `smp_call_wait()` waits up to five
  seconds for the completion flag; `smp_call_on_cpu()` is asynchronous call
  plus wait, with direct execution when the target is the current CPU.
- `smp_tlb_shootdown()` broadcasts to all other online CPUs and waits for
  `online - 1` acknowledgements under a five-second deadline, panicking on
  timeout or IPI failure. `paging_map_page()`, `paging_unmap_page()`, and
  `paging_protect_page()` flush the local TLB and then invoke the shootdown, so
  remote CPUs cannot retain a stale translation after a remap. The M4 test
  proves this by remapping one virtual address to a different frame and
  reading it from every CPU.

#### Synchronization primitives

- `include/kernel/spinlock.h` provides an atomic-exchange spinlock with relaxed
  polling and `pause`, release-store unlock, and `irqsave`/`irqrestore`
  variants. `include/kernel/atomic.h` wraps the compiler atomics used by the
  scheduler, SMP, IRQ registry, timers, and tests.
- The IRQ registry installs and clears handlers with compare-exchange, so IPI
  registration and dispatch are safe while other CPUs run. The scheduler,
  console, IPI send path, and TLB shootdown use their own locks.
- The M4 stress test runs four pinned threads, one per CPU, each performing
  2,000 locked increments; the final counter is exactly 8,000, so no update is
  lost in the recorded matrix.
- These locks are not ticket locks and provide no fairness, priority
  inheritance, or lockdep instrumentation. The heap, PMM, and slab allocators do
  not take locks and are not safe for concurrent allocation; the scheduler
  preempts only at IRQ exit, and no test allocates from two CPUs at once.

#### Scheduler

- `kernel/sched.c` implements per-CPU run queues over a fixed table of 32
  threads (`SCHED_MAX_THREADS`). Each CPU has one idle thread, adopted boot
  threads, and test/worker threads pinned at creation to one CPU.
- Each non-idle thread has a static 16 KiB stack with an unmapped guard page.
  Idle threads use the per-CPU idle stack; boot threads adopt the stack they
  are already executing on. The BSP boot context is adopted in place with
  `rsp = 0`; AP boot contexts are parked and never resumed after switching to
  idle or a queued thread.
- `kernel/eevdf.c` is the policy core. Every thread embeds a `struct
  eevdf_entity` with a weighted virtual runtime, a virtual deadline, a nice
  value, and a requested slice. The 40-entry Linux nice table maps −20..19 to
  weights 88761..15 (nice 0 = 1024). Virtual time advances by `delta_ns *
  1024 / weight`; deadlines are `vruntime + slice_ns * 1024 / weight`.
- Eligibility is `vruntime <= min_vruntime`. `eevdf_pick()` chooses the
  earliest deadline among eligible entities and falls back to the
  smallest-vruntime entity when none is eligible. Enqueue clamps a waking
  entity up to `min_vruntime`, so sleep cannot bank virtual time. The per-CPU
  `min_vruntime` is monotonic and excludes idle.
- A per-CPU timer tick charges 10 ms of virtual time and decrements
  `slice_left`. On expiry the slice is rearmed, per-thread and global
  expiration counters advance, and a reschedule is requested when another
  entity is queued. A reschedule IPI sets the same need-resched flag.
- The scheduler preempts a running entity only when its slice expires, when it
  is no longer eligible, or when a queued entity has an earlier deadline.
  `schedset(nice, slice_ns)` is self-only and validates nice −20..19 and slice
  1–100 ms; `schedget()` returns the caller's scheduler snapshot.
- Preemption happens only at IRQ exit. The timer and IPI handlers send EOI
  before invoking handlers and only record a request; `exception_dispatch()`
  decrements the per-CPU exception depth, then `sched_irq_exit()` runs
  `sched_schedule(true)`. Interrupts stay disabled through the stack switch
  and are restored from the flags saved by the resuming thread. This avoids
  switching away with the interrupt frame still live on the old stack.
- `sched_yield()` requeues the current thread and schedules; `sched_exit()`
  marks the thread finished and schedules away; `sched_enter_idle()` blocks the
  current non-idle thread and enters the per-CPU idle loop, which enables
  interrupts and halts.
- The release path calls `sched_init()`, adopts the BSP boot context in
  `sched_start()`, starts the BSP timer, publishes `smp_scheduler_ready`, sends
  reschedule IPIs to the APs, and waits up to five seconds for every online CPU
  to report an enabled scheduler. Each AP starts its own timer, parks its boot
  context, and enters the scheduler. The self-test path does the same from
  `sched.init`, after which the M4 tests create and wait for threads.
- There is no load balancing, CPU affinity mask, migration after creation,
  real-time or deadline scheduling class, bandwidth control, cgroup
  accounting, sleep/wakeup queue, or blocking wait with a timeout. A thread
  can wait by spinning with interrupts enabled (as the tests do), not by
  sleeping. EEVDF is per thread, not per process or control group, and a
  thread's entity is pinned to its creation CPU.

#### Integration

The M4 boot order is: boot snapshot, symbol validation, CPU controls,
GDT/TSS/IDT/PIC, PMM, page tables and CR3 switch, heap, framebuffer console,
boot report, `irq_init`, ACPI discovery, APIC/HPET initialization, timer
calibration, `smp_init` and AP startup, bootloader reclamation, then self-tests
or scheduler start and idle. AP startup precedes reclamation because the
Limine MP trampoline and per-CPU initialization must complete while the MP
response is live; `boot_mp_detach()` drops those pointers before the PMM frees
bootloader ranges. Since Limine's MP trampoline adds reclaimable low memory
under UEFI, the first reclaimed frame is `0x1000` in every recorded M4
configuration, including UEFI, rather than M3's `0x87000`. The general
`pmm.reclaim` contract still passes: the first reclaimed frame is free,
outside the kernel image, and writable through the HHDM.

In the self-test build, the APs are parked with their timers masked while the
M0–M3 tests run. `sched.init` then starts the per-CPU timers and scheduler on
all four CPUs; the remaining scheduler tests run with SMP active and APs
idling or executing pinned worker threads. The release build never runs the
tests: it starts the scheduler on every CPU and idles with the LAPIC timer
running.

### M4 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 58 | `smp.online` | MP response is available and x2APIC is off; CPU count is 1–8 with a valid BSP index; `smp_cpu_count()`/`smp_online_count()` equal the MP count; the BSP's `percpu` is current and every CPU has a matching self pointer, index, and LAPIC ID; every CPU is online; the BSP timer is running and AP timers are still masked; a cross-CPU call records each CPU's own `percpu`; invalid CPU indexes fail |
| 59 | `smp.ping` | A ping IPI to every online CPU increments that CPU's delivery count by exactly one, including the local CPU path |
| 60 | `smp.call` | Synchronous calls execute on every CPU with the correct per-CPU pointer; an asynchronous call plus `smp_call_wait()` executes on a remote CPU and increments its counter a second time |
| 61 | `smp.tlb` | A page mapped with magic A is observed as A on every CPU; after unmap and remap to a different frame with magic B, every CPU observes B, proving the all-but-self TLB shootdown invalidated stale translations; the final unmap leaves the address unmapped and frames are freed |
| 62 | `sched.init` | `sched_init()`, BSP adoption, per-CPU start, and AP scheduler entry succeed; every CPU reports enabled with a current thread and a nonempty name; every CPU reports its timer started; the switch counter does not go backwards |
| 63 | `sched.thread` | A 5,000-iteration worker created on the BSP starts, runs to completion entirely on the BSP, increments its counter exactly 5,000 times, and reports finished |
| 64 | `sched.cross_cpu` | One 10,000-iteration worker per AP is created pinned to that AP; each starts, reports the expected CPU, increments its own counter exactly 10,000 times, and finishes |
| 65 | `sched.preempt` | Two CPU-bound threads created on the BSP both make progress while interrupts are enabled; the scheduler records additional preemptions and switches under the active EEVDF policy; both finish |
| 66 | `sched.spinlock` | One 2,000-iteration locked-increment thread per CPU runs concurrently; the shared counter ends at exactly `cpus * 2,000` with no lost updates; all threads finish |
| 67 | `sched.ticks` | With interrupts enabled, every CPU's per-CPU timer count and scheduler tick count advance by at least two within the test deadline, proving per-CPU timer delivery and scheduler accounting on all four CPUs |

### M5: ring 3, custom syscalls, ELF64, and init

#### Separate userland and the Limine module

- `user/` is a standalone freestanding program: `entry.asm` receives the
  process stack, `start.c` calls `user_main`, and `init.c` performs the ring-3
  checks. Its own `Makefile` compiles and links it at `0x400000`; no user object
  is part of the kernel link. The only shared file is `uapi/syscall.h`, which
  defines syscall numbers, register usage, error values, and stdout/stderr
  descriptors.
- The top-level `Makefile` builds `build/<kind>/user/init.elf`, and the ISO
  target depends on it. `tools/make-iso.sh` installs it as `/boot/init.elf`,
  and `limine.conf` names `module_path: boot():/boot/init.elf`. The kernel
  command line intentionally remains `m4` because the frozen M2
  `boot.snapshot` test asserts that exact string.
- `kernel/module.c` requests the Limine module response and snapshots every
  module before `pmm_reclaim_bootloader()`. Modules are limited to eight,
  paths to 128 bytes, and each image to 16 MiB. The copies live in a static
  2 MiB arena in `.bss`, not the heap: module initialization happens before the
  frozen M2 heap/slab accounting tests, and using the heap would change their
  exact `allocated_bytes` expectations. The recorded init module is 20,008
  bytes and occupies 20,016 arena bytes after 16-byte alignment.
- `module_report()` prints the copied count, capacity, arena use, path, and
  size. `module_get(0)` is the init image consumed by the loader; no kernel
  code contains the userland program or its bytes.

#### ELF64 validation and loading

- `kernel/elf.c:elf_validate()` is a parser only. It accepts little-endian
  ELF64, `ET_EXEC`, `EM_X86_64`, version 1, a 64-byte header, and 56-byte
  program headers, with a 64-header cap. It rejects bad magic/class/data/
  version/type/machine, zero or oversized program-header counts, a table
  outside the image, and overflowed ranges.
- PT_LOAD segments are limited to eight. Each must have a nonzero memory size,
  file size no larger than memory size, an in-image file range, a
  non-overflowing virtual range, only R/W/X permission bits, and no writable-
  executable combination. Alignment, when greater than one, must be a power of
  two and congruent with the file offset. PT_LOAD page ranges may not overlap
  another segment's pages.
- The entry point must lie inside an executable PT_LOAD segment. The parser
  records only an `elf_image` description; mapping is the loader's job.
- `kernel/user.c:user_process_load()` restricts the image to
  `[0x400000, 0x7ffff00000 - 16 KiB)`, allocates a zeroed 4 KiB frame per
  segment page, copies the file-backed prefix, and maps each page with
  `PAGE_USER`. Writable segments get `PAGE_WRITE`; non-executable segments get
  `PAGE_NX`. Every page is tracked for teardown.
- A fixed 16 KiB stack is mapped at the top of the user window
  (`0x7ffff00000`), writable and NX. The loader builds `argc`, `argv[0]`, and a
  NULL terminator, with `argv[0]` copied from the module path (or `/init` for
  direct loads), and returns the initial RSP.
- `paging.c` now propagates `PAGE_USER` through newly created or shared
  intermediate page tables, so the U/S check succeeds at every level. Kernel
  mappings remain supervisor-only. In M5 there was no per-process PML4: the
  user mappings were installed in the kernel page tables, and the init thread
  shared them with the kernel. M6 replaces this with per-process address
  spaces (see the M6 section).
- Teardown unmaps every tracked virtual page after checking that its physical
  owner did not change, frees each frame, clears the page list, and marks the
  process unloaded.

#### Checked user copies

- `user_range_valid(address, length, write)` rejects non-canonical or
  out-of-window ranges, `length` overflow, unmapped pages, non-user pages,
  huge pages, and (for writes) non-writable pages. It walks every page in the
  range; zero length is valid and copies nothing.
- `copy_from_user()` and `copy_to_user()` validate the entire range before
  touching it, then wrap the memcpy in `stac`/`clac` when SMAP is enabled. A
  failed validation returns false without a fault; `syscall.write` turns that
  into `-UAPI_EFAULT`. The recorded init uses this path to prove that
  `0xdead00` is rejected without a kernel fault.
- These helpers are used by the syscall layer, stack construction, and the M5
  tests. There are no direct dereferences of user pointers in the kernel.

#### Syscall ABI and entry

- `uapi/syscall.h` defines a deliberately non-Linux ABI: `rax` carries the
  number; arguments are `rdi`, `rsi`, `rdx`, `r10`, `r8`, `r9`; the return
  value is in `rax`; negative values are `-UAPI_E*`. The five numbers are
  `write=1`, `exit=2`, `getpid=3`, `yield=4`, `gettid=5`; zero and numbers
  above five are invalid.
- `kernel/syscall.c` owns the table (`write`, `exit`, `getpid`, `yield`,
  `gettid`), per-call statistics, and the dispatcher. `write` accepts stdout
  (1) or stderr (2), validates the range, copies through a 256-byte kernel
  buffer, and writes with `console_write`; `exit` records the status and calls
  `user_exit_current()`, which never returns; `getpid` returns 1; `gettid`
  returns the scheduler thread id + 1; `yield` calls `sched_yield()`.
  Unknown numbers return `-UAPI_ENOSYS`; bad descriptors return
  `-UAPI_EBADF`; bad buffers return `-UAPI_EFAULT`.
- `syscall_init()` sets EFER.SCE, STAR (kernel CS/SS), LSTAR to
  `syscall_entry`, and FMASK to clear IF, TF, DF, AC, and NT. It reads back
  EFER and LSTAR and fails initialization if the architectural MSRs did not
  stick. The MSRs are programmed for the BSP, the only CPU that runs user code
  in this milestone.
- `kernel/arch/x86_64/usermode.asm` implements the ring-3 transition:
  `usermode_enter()` loads user data selectors, builds an `iretq` frame with
  user CS `0x23`, SS `0x1B`, and RFLAGS `0x202`, clears the general registers,
  executes `swapgs`, and enters at the ELF entry with the constructed RSP.
- `syscall_entry` executes `swapgs`, saves the user RSP at `%gs:16`, loads the
  kernel stack from `%gs:8`, builds the same 22-word frame as
  `struct exception_frame` (GPRs, vector, error code, RIP/CS/RFLAGS/RSP/SS),
  enables interrupts, and calls `syscall_dispatch()`. The dispatcher writes the
  return value into the saved `rax`, and the stub restores all registers and
  returns with `cli`, `swapgs`, and `iretq`. The push order
  was verified against `struct syscall_frame`; `syscall.copy` alone cannot
  catch a reversed frame, so the end-to-end `user.init` test is the check that
  the register frame is correct.
- Interrupts arriving from CPL3 use the same normalized exception frame. The
  assembly stub performs a conditional `swapgs` based on the saved CS. The CPL3
  fault path terminates the user process, records the vector/error/RIP/CR2,
  marks the process failed, and schedules away. That check runs before
  `exception_depth` is incremented because the abandoned frame never returns to
  decrement it; a nonzero depth would turn the next timer interrupt into a
  false nested-exception panic. The supplementary fault run exercises this
  path.

#### Init lifecycle

- `user_init()` programs the syscall MSRs and reports the user base/stack.
  `user_start_init()` loads module 0 through `user_process_load()`, creates one
  scheduler thread pinned to the BSP, and records pid 1, tid 19 in the
  recorded run (thread id 18 is the scheduler slot; tid is slot + 1).
- The user thread enters ring 3 with the current kernel stack top stored in
  `%gs:8` and `TSS.rsp0`. Both the syscall path and hardware interrupts from
  CPL3 therefore land on the same per-thread kernel stack.
- `user_process_wait()` spins with interrupts enabled until the thread is
  finished and the process marked completed, or until a TSC deadline. The
  release path waits up to 30 seconds and panics if init does not exit with
  status 0. The self-test path uses the same wait in `user.init`.
- `user_exit_current()` records the status, marks the process completed,
  updates stats, prints the exit line, and calls `sched_exit()`. The process is
  then destroyed by the test or after the release wait, unmapping its pages and
  freeing its frames.
- There is no process table, fork, exec, waitpid, signals, file descriptors
  beyond stdout/stderr, or more than one user thread. The init process shares
  the kernel PML4 and is pinned to the BSP.

#### Integration

The M5 boot order is: boot snapshot, symbol validation, CPU controls,
GDT/TSS/IDT/PIC, PMM, page tables, heap, module snapshot, framebuffer console,
boot report, `user_init` (syscall MSRs), IRQ/ACPI/APIC/timer/SMP setup,
bootloader reclamation, then either the self-test suite or scheduler startup.
The module snapshot must precede reclamation; `user_init` is early enough that
the syscall MSRs are ready before any ring-3 thread exists. In the release
build, `sched_init`/`sched_start`/`sched_start_all_cpus` run, interrupts are
enabled, `user_start_init()` launches init, `user_wait_init()` waits for status
0, and only then does the kernel print the M5 idle banner and enter the idle
loop. In the self-test build, the M0–M4 tests run first, then the M5
ELF/syscall tests; `user.init` launches the same module on the already-running
scheduler.

The frozen M2 `boot.snapshot` test requires the command line to equal `m4`; M5
therefore keeps `cmdline: m4` in `limine.conf` while adding the M5 title and
the module path. The M5 build marker and evidence identify the milestone.

### M5 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 68 | `elf.validate` | The boot module parses as ET_EXEC/x86-64 with entry `0x400000`, at least two PT_LOAD segments, at least one RX and one RW segment, no W+X segment, in-window ranges, and an entry inside an executable segment; corrupted magic, ET_REL, zero phnum, and W+X copies are rejected with non-NULL diagnostics |
| 69 | `elf.load` | A user process can be loaded without starting it: entry/data mappings are present, user, and W^X/NX-correct; the stack is writable/NX; argv[0]/argc are readable; code bytes match the module; page count is bounded; teardown unmaps every page and frees every frame |
| 70 | `syscall.copy` | Code bytes round-trip through `copy_from_user`; unmapped, kernel-space, overflowing, and non-writable destinations are rejected without faulting; a writable stack range round-trips a 64-bit value; zero-length validation succeeds |
| 71 | `syscall.table` | Exactly five syscall numbers are valid; all names are nonempty and match `write`/`exit`/`getpid`/`yield`/`gettid`; 0, 6, and `UINT64_MAX` are invalid and return `-UAPI_ENOSYS`; invalid names are NULL |
| 72 | `user.init` | The separate init module enters ring 3 at `0x400000`, prints three lines, receives pid 1, gets `-EFAULT` for an unmapped user pointer, survives 1,000 `getpid` calls and 10 yields, gets a positive tid, exits 0, and leaves `loaded>=3`, `started>=1`, `entered>=1`, `exited>=1`, `faults==0`, `rejected_user_ranges>=2`, and syscall stats `getpid>=1000`, `yields>=10`, `writes>=3`, `gettid>=1`, `exits>=1` |

### M6: per-process VMAs, demand paging, COW fork, reclaim, and swap

M6 supersedes the shared-PML4, single-process design described in the M5
sections. The M5 tests and evidence remain valid historical records; the
current kernel gives every process its own user page-table hierarchy and keeps
the M5 init program working as pid 1.

#### Per-process address spaces and scheduler CR3

- `paging_create_address_space()` allocates a zeroed PML4 and copies PML4
  entries 256–511 from the kernel root. The kernel image, HHDM, MMIO window,
  and per-CPU structures are therefore shared by every address space, while
  entries 0–255 belong to the process. `paging_destroy_address_space()` walks
  and frees the user page-table hierarchy without touching the shared kernel
  half.
- `struct sched_thread` carries `void *process` and `uint64_t cr3`. The context
  switch loads the next thread's CR3 when it differs from the current one.
  `sched_create_user()` creates a process-bound ring-3 thread, and
  `sched_release_thread()` clears the slot after reaping.
- `user_process_load()` creates a root before parsing/mapping the image.
  `user_fork_current()` creates a child root and clone; `user_process_destroy()`
  releases the root, VMAs, descriptors, and page descriptors. PIDs are assigned
  when a process starts, not when it is loaded, so the M5 test's load-only
  process does not consume pid 1 before init starts.
- Checked user copies no longer dereference the current address space. The
  helpers resolve each page through the target process's root and copy through
  the HHDM physical mapping, with SMAP `stac`/`clac`. A process can therefore be
  inspected, loaded, or forked while another process is current.

#### VMAs, `mmap`, and demand paging

- Each process has 64 `struct vm_area` entries. Areas record start/end,
  protection, flags, type (anonymous, file, image, stack), backing file and
  offset, and reference counts. `vm_map()` places fixed or automatic mappings
  in `[0x1000000000, 0x7000000000)`, rejects overlap and W+X, and coalesces
  compatible neighbours. `vm_unmap()` removes pages and splits/merges areas.
  `vm_protect()` updates VMA permissions and present PTEs while preserving COW.
- `mmap` supports anonymous and file-backed mappings, `MAP_PRIVATE` and
  `MAP_SHARED`, `MAP_FIXED`, page-aligned lengths, and the usual
  `PROT_READ/WRITE/EXEC` combinations. `munmap` and `mprotect` operate on page-
  aligned ranges. Executable+writable anonymous mappings are rejected.
- Anonymous pages and the 16 KiB user stack are demand-paged. A not-present
  fault inside a VMA allocates a zeroed managed page, records a demand fault,
  installs a user PTE with the VMA's NX/write/COW flags, and retries the access.
  ELF image segments remain eagerly loaded into anonymous VMA-backed pages so
  the frozen M5 `elf.load` and `user.init` semantics remain valid.

#### File-backed page cache and `memfd`

- A static pool of 16 `struct vm_file` objects backs in-memory files. Each file
  has a byte buffer and up to 128 cached 4 KiB pages. `memfd_create`, `read`,
  `write`, `lseek`, and `close` are implemented as M6 syscalls; descriptors
  live in a 16-entry per-process table and are inherited across `fork` with
  reference counting.
- File mappings fault cache pages into the process. Shared writable mappings
  update the cache and write back on unmap or reclaim. Private mappings start
  read-only with `PAGE_COW`; a write allocates a private frame and never changes
  the file. `vm_file_writeback()` is used by the tests and by reclaim.

#### COW fork and `waitpid`

- `fork` allocates a child process and root, copies the VMA metadata, duplicates
  the descriptor table with file references, and clones every present private
  PTE as read-only with `PAGE_COW`. Parent and child share the physical frame
  and its managed-page descriptor. Shared mappings stay writable and shared.
- A write fault on a COW PTE allocates a private copy, clears COW, restores
  write permission, decrements the old descriptor's mapcount, and flushes the
  target root. The child resumes at the same instruction and stack with a
  return value of zero; the parent receives the child PID.
- `waitpid` waits for a child, returns its exit status, reaps the process, and
  releases its address space and scheduler slot. The M6 ring-3 program performs
  two forks and two waits, including a shared-file inheritance check.

#### Managed pages, reclaim, and swap

- Up to 8,192 managed page descriptors record physical frame, owning file and
  page index, refcount, mapcount, dirty/reference state, and flags. A reverse
  lookup table maps physical frames back to descriptors. Clock reclaim clears
  reference bits on the first pass and evicts unreferenced pages on later
  passes.
- Clean file-cache pages are freed; dirty file pages are written back before
  eviction; single-mapped anonymous pages are written to swap. Multi-mapped COW
  pages are skipped because a swap slot is owned by one PTE. `vm_reclaim_pages()`
  drops the VM lock before TLB shootdown to avoid a lock/shootdown deadlock.
- A low watermark (default 32 free PMM frames) triggers reclaim before a new
  allocation. `vm.pressure` forces the watermark to `UINT64_MAX` and proves the
  next fault reclaims first, then restores the watermark.
- `swap_init()` uses an ATA PIO primary-master disk when present. The harness
  creates a fresh 16 MiB image with an 8-sector header and 4,095 4 KiB slots;
  slots are allocated from a bitmap, written in eight 512-byte sectors, and
  freed on swap-in. Without an ATA disk, a 256-page static RAM backend is used.
  `vm_swap_roundtrip_test()` and `vm.reclaim_swap` exercise the real device.

#### Integration and M6 tests

The M6 boot order adds `vm_init()` and `swap_init()` after the existing memory
and module setup. The module snapshot now copies both `/boot/init.elf` and
`/boot/m6test.elf` before reclamation. The release path starts the scheduler,
launches init as pid 1, waits for status 0, prints the M6 idle banner, and halts
in the idle threads. The self-test path runs M0–M5 first, then the ten M6 tests;
`user.m6_program` launches `m6test.elf` as pid 2 on the running scheduler.
`limine.conf` keeps `cmdline: m4` because the frozen M2 `boot.snapshot` test
requires that exact string.

### M6 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 73 | `vm.address_space` | Two processes map the same virtual address to distinct physical frames, read back only their own value, see no mapping past the page, and the current root remains the kernel root when no process is active |
| 74 | `vm.vma` | `mmap` creates one three-page VMA, `mprotect` splits it into three with the requested protections, range validation distinguishes read-only from writable, `munmap` removes and merges areas, and automatic placement is page-aligned in the mmap window |
| 75 | `vm.demand` | A fresh anonymous page is absent, the first write raises the demand-fault count and installs a present user/writable/NX PTE, data round-trips, and `mprotect` toggles write access |
| 76 | `vm.file_mapping` | A shared file mapping faults from the page cache, a shared write reaches the file after writeback, a private mapping starts COW/read-only, its write stays private, and the file is unchanged |
| 77 | `vm.cow_fork` | Clone shares physical frames with `PAGE_COW` and read-only PTEs, a parent write allocates a new frame and raises the COW count while the child keeps the old value, and a child write remains private |
| 78 | `vm.reclaim_swap` | Eight anonymous pages are written, clock reclaim swaps at least one out, the PTE carries `PAGE_SWAP` and a used slot, every value faults back in unchanged, and all slots are freed |
| 79 | `vm.pressure` | Setting the low watermark to `UINT64_MAX` forces the next fault through pressure reclaim, increments the pressure/reclaim counters, and preserves all four page values |
| 80 | `swap.device` | The harness ATA disk is present, swap is available with more than the 256-page RAM fallback, the device flag is set, and a swap round-trip test succeeds |
| 81 | `syscall.m6_table` | The ABI ends at `close=14`, exactly 14 calls are valid, the frozen M5 prefix is shorter, every name matches, and invalid numbers return `-ENOSYS` |
| 82 | `user.m6_program` | The separate `m6test.elf` runs in ring 3 as pid 2, performs mmap/mprotect/munmap, demand, shared/private memfd, two COW forks, and waitpid checks, exits 0, and updates the user/syscall statistics |

### M7: VFS, tmpfs/initramfs, block devices, and persistent KFS

M7 supersedes the M6 `memfd`-only file model. Regular files opened through the
VFS now have a growable page cache, may live on tmpfs or the persistent KFS,
and may be shared-mapped into a process. The M6 `memfd` ABI and tests remain
valid.

#### VFS objects, path resolution, and permissions

- Static pools hold 256 inodes, 512 dentries, 64 open files, 8 superblocks,
  and 32 mounts. `struct vfs_inode`, `vfs_dentry`, `vfs_superblock`, and
  `vfs_file` carry reference counts, type-specific `inode_ops`, and optional
  block-device and mount links. A single IRQ-safe spinlock protects the VFS;
  filesystem entry points that are already called under that lock use the
  `_locked` variants.
- Paths are absolute and shorter than `VFS_MAX_PATH` bytes. Resolution walks the
  root or a caller-supplied start dentry, handles `.`, `..`, repeated `/`, and
  mount crossings, and stops at the first non-directory component with
  `-ENOTDIR`. Relative paths return `-EINVAL`; names are limited to
  `UAPI_NAME_MAX`.
- Permissions use owner/group/other read/write/execute bits against
  `struct vfs_cred`; uid 0 bypasses the mode checks. `chmod` is root-only.
  Open, lookup, mkdir, unlink, rmdir, and rename all check the parent and
  target permissions before changing state.
- The dentry cache keeps children linked under their parent. Mounts attach a
  superblock to a dentry, and lookup switches to the mounted root; `..` from a
  mounted root returns to the mountpoint. Unmount refuses the root, a
  non-mount, or a superblock with open files. The `force` argument is accepted
  but does not override those checks. Nested mounts must be unmounted before
  their parent; the unmount path does not scan for nested mounts.
- File operations are `open`, `mkdir`, `rmdir`, `unlink`, `rename`,
  `truncate`, `ftruncate`, `getdents`, `stat`, `fstat`, `fsync`, `chmod`,
  `mount`, and `umount`; `read`, `write`, and `lseek` accept VFS descriptors as
  well as `memfd` descriptors. Directory `getdents` returns fixed-size
  `struct uapi_dirent` records. Rename refuses an existing target and cannot
  cross superblocks.

#### tmpfs and initramfs

- tmpfs is both the root filesystem and a mountable filesystem with a static
  pool of four instances (the root plus up to three additional mounts) and 256
  nodes each. Nodes allocate 4 KiB chunks on
  demand, track mode/uid/gid/nlink/timestamps/size/blocks, and store 64-byte
  directory entries with 56-byte names.
- At boot the VFS mounts a tmpfs root. If Limine module 3 is present, the VFS
  parses the newc cpio archive, creates directories and regular files, and
  applies archive modes. It strips leading `/` and `./`, skips `.` and `..`
  entries, tolerates duplicate directories, rejects duplicate regular files,
  ignores unsupported entry types, and rejects malformed or truncated archives.
  The staged archive contains `/etc/motd`, `/bin/hello`, and `/mnt`.
- In self-test builds, VFS boot initialization is deferred until the M7 test
  section. That keeps the frozen M2 heap-accounting tests running against a
  pristine heap while still testing the real initramfs path.

#### Regular files, page cache, and mmap

- Opening a regular file allocates a `struct vm_file` cache with up to 128
  pages (512 KiB). Reads fault or grow the cache from the inode; writes update
  the cache, extend the inode size, and call the inode's write operation.
  `vfs_fsync` writes dirty cache pages back through the inode `sync` path.
  Truncate shrinks or zero-extends both the inode and the cache. There is no
  background writeback; dirty data is persisted by `fsync`, truncate, unmount,
  or filesystem write-through.
- `mmap` of a VFS descriptor maps the same cache object used by `read`/`write`.
  A shared writable mapping therefore becomes visible to `vfs_fsync` and
  subsequent reads. The cache limit and the VM pool's 16 concurrent
  `vm_file` objects bound how many large files can be cached at once; the VFS
  still allows 64 open descriptors.
- `stat`/`fstat` report type, mode, uid/gid, size, blocks, inode number, link
  count, and timestamps. `UAPI_S_IFREG`, `UAPI_S_IFDIR`, and the permission bits
  are populated by both tmpfs and KFS.

#### Block devices

- `kernel/block.c` registers `ata0` (primary master, used by swap), `ata1`
  (primary slave, used by KFS), `ram0` (64 sectors), and `ram1` (2,048
  sectors), all with 512-byte sectors. Reads and writes validate device,
  range, count, and read-only state, and the RAM devices wrap a static
  buffer.
- ATA master and slave share the existing PIO driver with separate device
  selection. The QEMU harness always creates a fresh swap image and
  preserves/reuses the KFS image, so release persistence evidence comes from a
  real ATA disk rather than a RAM device.

#### KFS: layout, journal, replay, and fsck

- KFS uses 4 KiB blocks, at most 4,096 blocks and 256 inodes, and a fixed
  layout: blocks 0–1 are dual superblock copies, 2 is the block bitmap, 3 the
  inode bitmap, 4–11 the inode table (32 inodes per block), 12–43 a 32-block
  redo journal, and 44+ data. Root inode 1 is a directory. Inodes are 128 bytes
  with 12 direct block pointers plus one single-indirect block; the
  `double_indirect` field exists but is unused. Directory entries are 64 bytes
  with 56-byte names.
- Superblocks carry the `KFS1M7` magic, version, geometry, generation, flags,
  and checksum; format writes identical copies at blocks 0 and 1, and mount
  falls back to block 1 when block 0 is invalid. The supplementary
  `m7-superblock-fallback.log` boot exercises this fallback. Both inode and
  superblock structures are statically size-checked.
- A transaction stages up to 12 blocks in memory. Commit writes a checksummed
  descriptor block, the data blocks, and a checksummed commit block, then
  writes the home blocks and clears the journal slots. The crash hook
  `kfs_test_set_crash_after_commit()` stops after the commit record, leaving
  the home blocks stale.
- Mount scans the journal. Replay accepts only a descriptor with a valid
  checksum and plausible sequence/count, a matching commit record, and data
  blocks whose checksums match the descriptor; valid transactions are copied
  to their target blocks, the sequence is advanced, and the journal slots are
  cleared. Invalid or incomplete records are discarded.
- `kfs_fsck` cross-checks the block bitmap, inode bitmap, inode validity, block
  ownership, directory entries, and link counts, and repairs mismatches. It
  reports errors, fixes, blocks fixed, inodes fixed, journal replays, and free
  blocks/inodes. `kfs_test_corrupt_block_bitmap()` injects a bitmap error for
  the repair test.
- KFS supports a static pool of two mounted instances and one filesystem per
  mount. The release path formats `vda` when it is not already formatted, runs
  fsck, mounts it at `/mnt`, and maintains a small persistent counter. It falls
  back to `ata1` only when virtio-blk is absent.

#### Integration and M7 tests

The M7 boot order adds `block_init()` and, outside self-test builds,
`vfs_boot_init()` plus KFS mount/fsck. The module snapshot now copies four
modules: `/boot/init.elf`, `/boot/m6test.elf`, `/boot/m7test.elf`, and
`/boot/initramfs.cpio`. The release path prints the M7 banner, runs init,
prints the VFS report, and enters the idle loop after persisting the counter.
The self-test path runs M0–M6 first, then the 14 M7 tests, and launches
`m7test.elf` as pid 5 on the running scheduler. `limine.conf` keeps
`cmdline: m4` because the frozen M2 `boot.snapshot` test requires that exact
string.

### M7 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 83 | `block.device` | Four block devices enumerate, `ram1` is large enough with 512-byte sectors, a sector round-trips, out-of-range I/O fails, and `ata1` is readable |
| 84 | `vfs.root` | The tmpfs root mounts, the initramfs unpacks, `/etc/motd` reads back its expected text, `fstat`/`stat` report regular-file and directory types, `/bin/hello` exists, and a missing path returns `-ENOENT` |
| 85 | `vfs.path` | Nested paths resolve through `.`, `..`, and repeated `/`, a file used as a directory returns `-ENOTDIR`, a relative path is rejected, and duplicate creation returns `-EEXIST` |
| 86 | `vfs.file_io` | Create/write/read/seek, `fsync`, `fstat`, truncate down/up with zero fill, directory iteration, and `stat` size all agree |
| 87 | `vfs.rename_unlink` | Rename moves contents and removes the old name, unlink removes a file, `rmdir` refuses a non-empty directory, `unlink` refuses a directory, and missing names return `-ENOENT` |
| 88 | `vfs.permissions` | A 0600 root-owned file denies a uid-1000 reader, non-root `chmod` returns `-EPERM`, root `chmod 0644` succeeds, and the user can then read but not write |
| 89 | `vfs.mount` | tmpfs mount hides and unmount restores the underlying directory, remount starts empty, nested mounts are independent, and unmounting an absent mount fails |
| 90 | `vfs.page_cache` | A regular file's cache is shared-mapped into a process, written through the mapping, unmapped, synced, and read back through the VFS |
| 91 | `kfs.format` | `ram1` formats with the `KFS1M7` magic, 4 KiB blocks, zero fsck errors, positive free space/inodes, and mounts at `/kfs` |
| 92 | `kfs.persistence` | A file survives unmount, fsck, and remount with identical contents |
| 93 | `kfs.recovery` | A post-commit crash forces journal replay on remount, the committed entry exists, and new data survives another unmount/remount |
| 94 | `kfs.fsck` | An injected block-bitmap error is detected and repaired, the second fsck is clean, and the earlier file still reads back |
| 95 | `syscall.m7_table` | `UAPI_SYSCALL_M7_MAX == UAPI_SYS_UMOUNT`, the table now has 37 calls, the frozen M6 prefix is shorter, every open–recv name is valid, all 14 M7 names match, and invalid numbers return `-ENOSYS` |
| 96 | `user.m7_program` | The separate `m7test.elf` runs in ring 3 as pid 5, exercises the M7 file/directory/mount/mmap calls, exits 0, and advances the user/syscall statistics |

### M8: PCI, drivers, virtio, DMA, and display

M8 adds the first Stage 6 device layer:

- **PCI enumeration:** `kernel/pci.c` scans all 256 buses through the ACPI
  MCFG ECAM window when available, with legacy CF8/CFC as the fallback and for
  buses outside the MCFG range. It records identity, class, header type, IRQ
  line/pin, command/status, six BARs, and MSI/MSI-X capabilities in a
  64-device static registry. It follows multifunction bit 7 and probes
  functions 1–7. M8 itself has no recursive bridge scan or resource
  assignment; M9 adds them.
- **BARs:** each BAR is saved, sized by writing all ones, and restored. I/O
  BARs up to 64 KiB and 32/64-bit memory BARs up to 4 GiB are supported.
  `pci_map_bar()` maps memory BARs into a fixed 128 MiB window at
  `0xffffd00000000000` with PCD/PWT/NX/global flags and caches the mapping in
  the BAR entry. I/O BARs remain port-I/O only.
- **Driver core:** a 16-entry static table of `struct pci_driver` records with
  `name`, `match`, `probe`, and optional `remove`. `pci_bind_device()` probes
  the first match, `pci_unbind_device()` calls `remove`, and
  `pci_unregister_driver()` refuses while a device is bound. There is no
  autoload, refcount, deferred probe, or bus hotplug.
- **IRQ vectors and MSI/MSI-X:** `kernel/irq.c` allocates vectors `0x50`–`0xDF`
  from a bitmap. `pci_msix_enable()` maps the MSI-X table BAR, programs every
  entry with the LAPIC message address and the allocated vector, unmasks it,
  sets the enable bit, and disables INTx. `pci_msi_enable()` handles
  conventional 32/64-bit MSI capabilities and per-vector masks.
  `pci_msi_disable()` masks the table and clears the enable state. In M8,
  MSI/MSI-X messages go to the LAPIC and the I/O APIC remains unused; M9 adds
  explicit I/O APIC routing for legacy INTx.
- **Coherent DMA:** `kernel/mm/dma.c` allocates up to 32 physically contiguous
  regions of at most 1 MiB, zero-fills them, records the HHDM virtual and
  physical addresses, and releases them by exact size. There is no IOMMU,
  streaming DMA, or bounce buffer.
- **Virtio PCI transport:** `kernel/drivers/virtio_pci.c` implements the
  legacy I/O BAR register layout and the modern vendor-capability layout
  (common, notify, ISR, device config), negotiates `VIRTIO_F_VERSION_1`, and
  shares split-virtqueue setup over a 16 KiB coherent allocation. Legacy MSI-X
  uses `VIRTIO_MSI_CONFIG_VECTOR` at 0x14 and
  `VIRTIO_MSI_QUEUE_VECTOR` at 0x16; device config shifts to 0x18 when MSI-X is
  enabled. Modern devices use the common-config MSI-X fields. A device with
  neither MSI nor MSI-X cannot be probed.
- **virtio-blk:** binds `1af4:1001`/`1af4:1042`, reads capacity and block size,
  registers `vda`/`vdb` with the block layer, and issues synchronous
  header/data/status requests. The completion interrupt is counted. Remove
  unregisters the block device, resets the device, unregisters the IRQ, frees
  the queue and DMA region, and leaves the PCI device re-bindable.
- **virtio-net:** binds `1af4:1000`/`1af4:1041`, reads the MAC, uses RX/TX
  queues with the 10-byte virtio-net header, and exposes raw frame send/receive.
  It is not an IP stack; the test uses one ARP request/reply.
- **virtio-input:** binds `1af4:1012`/`1af4:1052` through the modern transport
  because QEMU's `virtio-keyboard-pci` is modern-only. It queries EV_BITS for
  key-A support and polls an event queue for real `EV_KEY`/`EV_SYN` events.
- **Display:** `kernel/display.c` binds PCI class `0x03` to the existing Limine
  framebuffer and records its physical address, geometry, pitch, and bpp. It
  does not program a GPU or mode; the M1 framebuffer console remains the output
  path.
- **Initialization:** `driver_init()` runs `pci_init()`, `dma_init()`,
  `block_init()`, registers the four drivers, and calls `pci_bind_all()`. In
  self-test builds it runs from the M8 section after the M7 tests; in release
  builds `release_storage_boot()` calls it before the VFS/KFS mount. The
  release path prefers `vda` and falls back to `ata1`.

The userland is unchanged: `user/` still builds `init.elf`, `m6test.elf`, and
`m7test.elf`, plus `initramfs.cpio`; all four remain Limine modules, and M8
adds no user object or symbol. `limine.conf` keeps `cmdline: m4`.

### M8 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 97 | `pci.enum` | At least five PCI devices enumerate; virtio-blk `1af4:1001`, virtio-net `1af4:1000`, virtio-input `1af4:1052`, and a class-`0x03` display are found with vendor `0x1AF4` |
| 98 | `pci.ecam` | MCFG ECAM is available; reads at 0x00/0x08/0x10 equal legacy CF8/CFC reads, and the vendor ID is valid |
| 99 | `pci.bars` | The virtio-blk I/O BAR is 128 bytes and its 64-bit MMIO BAR is 16 KiB; both map; a display BAR contains the Limine framebuffer and maps |
| 100 | `irq.vectors` | Eight unique vectors allocate in `0x50`–`0xDF`, report allocated, release, reject double-free, and reject vector 0 |
| 101 | `dma.alloc` | 4 KiB and 8 KiB coherent allocations are zero-filled, page-aligned, writable, distinct, and physically reported; eight concurrent regions allocate and all release |
| 102 | `driver.core` | Four or more drivers bind; virtio-blk owns `vda`; unbind removes `vda`; rebind restores the driver and `vda`; the bound count returns to at least four |
| 103 | `pci.msix` | Virtio-blk exposes a five-entry MSI-X table in a valid BAR, MSI is enabled, entry 2 has a nonzero address, and entry 3 is unmasked |
| 104 | `virtio.blk` | `vda` has positive capacity; sector 0 reads; write/read round-trip matches; the completion interrupt advances; the original sector is restored |
| 105 | `virtio.blk_recover` | A pattern survives virtio-blk unbind/rebind, `vda` returns, and a post-rebind read advances the interrupt count |
| 106 | `virtio.input` | Key-A is supported; QEMU-injected `a` produces `EV_KEY`/30/1; the interrupt count advances |
| 107 | `virtio.net` | An ARP request is sent; a 42+ byte reply with EtherType `0x0806`, opcode 2, and sender 10.0.2.2 arrives; the interrupt count advances |
| 108 | `display.vga` | A class-`0x03` device is bound as `framebuffer`; its address, width, height, pitch, and bpp match Limine |

### M9: PCI bridges, resource assignment, ACPI INTx, and allocator stress

M9 extends the device layer:

- **Bridge enumeration:** `pci_scan_bus()` marks visited buses, records the
  parent bridge on every child, and recurses through type-1 bridges when the
  secondary bus is programmed and the subordinate bus covers it. A
  `bus_seen[]` bitmap prevents duplicate enumeration. If firmware leaves a
  bridge's secondary bus unprogrammed, `pci_init()` flat-scans the buses the
  hierarchy did not reach. Devices record their parent bridge, and type-1
  headers record primary/secondary/subordinate buses and decoded I/O, memory,
  and prefetchable windows.
- **Resource assignment:** `pci_assign_resources()` runs at the end of
  `pci_init()`, before driver probes. It preserves valid firmware assignments,
  fills only unassigned root-bus BARs, and checks each bridge subtree. A
  subtree is rebuilt from the fixed root pools when a child BAR is unassigned
  or lies outside its bridge window. The pools are I/O
  `[0x1000-0xEFFF]`, non-prefetchable MMIO `[0xC0000000-0xC7FFFFFF]`, and
  prefetchable MMIO `[0xC8000000-0xCFFFFFFF]`. Allocation is power-of-two
  sized and naturally aligned; `pci_pool_alloc()` skips preserved root-bus BAR
  ranges and fails cleanly on exhaustion. `pci_program_bridge_windows()`
  tightens each bridge window to the actual descendant extent, with
  `0x1000` I/O and `0x100000` memory alignment. Empty windows are disabled.
- **ACPI `_PRT` and INTx:** `kernel/acpi_pci.c` parses the FADT DSDT and every
  SSDT for a named `PRTA` or `_PRT` package, stores up to 128 routes, and
  resolves source names such as `GSIF` through the link device's `_CRS` buffer
  or `_UID`. QEMU q35 resolves `GSIA`–`GSIH` to GSI 16–23. The parser records
  active-low and level-triggered flags. `pci_legacy_route()` applies standard
  bridge swizzling from the device pin and bridge slot numbers up to the root,
  then looks up the root slot/pin. Without an ACPI route it falls back to the
  device's nonzero, non-`0xFF` IRQ line as active-high level.
- **I/O APIC routing:** `irq_route_gsi()` validates the GSI against the first
  I/O APIC's base and redirection count, requires a masked destination entry,
  rejects an already-routed GSI, writes the destination APIC ID, vector,
  active-low bit 13, and level-triggered bit 15, verifies the low-word
  readback, and records the route. `irq_unroute_gsi()` masks the entry and
  clears the record. GSI sharing is not supported.
- **DMA exact-size free:** `dma_free_coherent()` now returns `bool` and
  rejects a wrong-size or stale free without changing the region table.
- **Topology and tests:** the QEMU harness adds a `pci-bridge` at `00:04.0`,
  an `e1000` at `01:01.0` (MMIO BAR, I/O BAR, pin B), and an
  `ivshmem-plain` at `01:02.0` (64-bit prefetchable BAR). Six tests cover the
  bridge, resource rebuild, ACPI route, real INTx delivery, IRQ allocator
  stress, and DMA allocator stress.

The userland remains unchanged: `user/` still builds `init.elf`, `m6test.elf`,
and `m7test.elf`, plus `initramfs.cpio`; all four remain Limine modules, and
M9 adds no user object or symbol. `limine.conf` keeps `cmdline: m4`.

### M9 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 109 | `pci.bridge` | Bridge `00:04.0` has secondary bus 1 and subordinate bus 1; `pci_bus_count() >= 2` and `pci_bridge_count() >= 1`; e1000 `01:01.0` and ivshmem `01:02.0` share the bridge as parent; ECAM and legacy reads agree behind the bridge; child BARs lie inside the decoded bridge windows |
| 110 | `pci.resources` | Clearing all bridge windows and child BARs and calling `pci_assign_resources()` rebuilds non-prefetchable, I/O, and prefetchable windows from `0xc0000000`, `0x1000`, and `0xc8000000`; every BAR is aligned, non-overlapping, inside its window, and reads back; the e1000 MMIO BAR maps and reads a real register; `pci_program_bridge_windows()` keeps the windows covering the children |
| 111 | `pci.intx_route` | The e1000 pin-B route swizzles through bridge slot 4 to root pin B; the root `_PRT` entry resolves through `GSIF` to GSI 21, level-triggered, active-high; `pci_legacy_route()` agrees with `acpi_pci_route_lookup()`; at least 32 routes parse |
| 112 | `irq.intx` | Vector 83 allocates and registers; `irq_route_gsi(21, ...)` programs the I/O APIC entry with level/active-high and the BSP destination; the e1000 interrupt is unmasked and two real interrupts arrive; the mask is restored, the GSI unrouted, and the vector freed |
| 113 | `irq.stress` | Driver vectors `0x50`–`0x52` stay allocated; four rounds exhaust the free `0x50`–`0xDF` space, verify the bitmap and allocation failure, free every vector, and restore the baseline; duplicate registration is rejected, and unregister/free reject a second call |
| 114 | `dma.stress` | 24 concurrent 4–96 KiB allocations are page-aligned, physically non-overlapping, pattern-preserving, and counted exactly; a wrong-size free fails without changing the count; all regions release to the baseline; a 512 KiB allocation succeeds and releases; zero-size, NULL-physical, NULL-free, and stale-free calls fail |

### M10: PCIe hotplug, VT-d DMA/interrupt remapping, and AER recovery

M10 completes Stage 6:

- **VT-d discovery and tables:** `iommu_init()` finds the ACPI DMAR table,
  validates the first segment-0 DRHD, maps its 4 KiB register page at
  `0xffffc80000000000`, and reads version, capability, and extended
  capability. It allocates a 256-entry root table and one 4 KiB context table
  per bus, so all 256 buses and 32 devfns start in identity domain 1. The
  identity domain maps `0–4 GiB` with 2 MiB second-level pages. Translation
  and queued invalidation are enabled through the global command register.
- **Restricted DMA domains:** `iommu_domain_create()` allocates one of eight
  domains and a 4 KiB second-level table. `iommu_domain_map()` maps 4 KiB
  pages and records `mapped_pages`; `iommu_attach()`/`iommu_detach()` update
  the device's context entry and invalidate through a 256-descriptor
  queued-invalidation ring. The device records its current domain, and
  `dma_alloc_coherent()` remains the physical-frame source.
- **Interrupt remapping:** when VT-d IR is available, the IOMMU allocates a
  256-entry interrupt-remap table (IRTA size code 7) and enables it. MSI and
  MSI-X programming asks `iommu_ir_alloc()` for an IRTE, writes the IRTE with
  the vector and xAPIC destination, and programs the MSI address as
  `0xfee00000 | (handle << 5) | (1 << 4)` with zero data. Disabling MSI frees
  the IRTE. Existing virtio MSI-X paths therefore deliver remapped interrupts.
- **Fault reporting:** `iommu_poll_fault()` reads the fault status and fault
  record registers, counts the fault, and clears the pending bit. The hardware
  fault interrupt is masked; the M10 fault test polls.
- **PCIe capabilities and hotplug:** `pci.c` walks the PCIe extended
  capability list, records the PCIe capability type, slot capability, slot
  control, and slot status, and enables attention, power-controller,
  data-link-change, and presence-detect reporting. `pci_hotplug_poll()` reads
  the slot status and handles power-controller removal by powering the slot
  off and rescanning; it handles addition by powering the slot on, rescanning
  the secondary bus, assigning resources, and binding drivers.
- **AER:** the extended-capability walk finds AER capability structures,
  records the uncorrectable severity vector, enables correctable, non-fatal,
  fatal, and unsupported-request reporting, and exposes status read/clear.
  `pci_aer_recover()` clears status, performs a secondary bus reset on a
  bridge, removes and rescans the secondary bus, and rebinds the child.
- **Topology and tests:** QEMU adds `intel-iommu,intremap=on`, a
  `pcie-root-port` at `00:07.0`, a hotplug `e1000` at `02:00.0`, and an
  `e1000e` at `00:08.0`. The monitor removes and re-adds the hotplug device and
  injects correctable and uncorrectable AER errors. Eight tests cover DMAR,
  DMA translation, faults, interrupt remapping, hotplug removal/addition, AER
  status, and AER recovery.

The userland remains unchanged: `user/` still builds `init.elf`, `m6test.elf`,
and `m7test.elf`, plus `initramfs.cpio`; all four remain Limine modules, and
M10 adds no user object or symbol. `limine.conf` keeps `cmdline: m4`.

### M10 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 115 | `iommu.dmar` | The DMAR table parses; the first segment-0 DRHD is page-aligned with nonzero version; QI and IR capabilities are present; translation and IR are enabled; the identity domain is used with a nonzero root table |
| 116 | `iommu.dma` | The `e1000e` starts in identity domain 1; a restricted domain maps two 4 KiB pages at `0x20000000`/`0x20001000`; the attached device transmits through those IOVAs, the descriptor completes, the head advances to 1, and no fault is pending; detach restores identity and all allocations release |
| 117 | `iommu.fault` | An empty restricted domain is attached, the device is pointed at unmapped `0x30000000`, exactly one new fault is polled and consumed, and detach restores identity |
| 118 | `iommu.ir` | The `e1000e` has a 64-bit MSI capability and starts with MSI disabled; enabling MSI allocates an IRTE, programs the remap address and zero data, increments the IR count, and a real interrupt arrives; disabling releases the IRTE and restores the baseline |
| 119 | `pci.hotplug` | The `00:07.0` root port advertises hotplug and its `02:00.0` e1000 child is present and powered; after the monitor removes the device, the slot reports removal, the child disappears, and the registry shrinks |
| 120 | `pci.hotplug_add` | After the monitor re-adds the e1000, the slot reports addition, the child reappears with a valid config-space ID, BAR 0 is present, non-I/O, and nonzero, and presence-detect is set |
| 121 | `pci.aer` | AER is supported on the root port; a correctable receiver error sets correctable status and is cleared; an uncorrectable unexpected completion sets bit 16 and the severity vector; polling reports both event classes |
| 122 | `pci.aer_recover` | Recovery clears correctable and uncorrectable status, resets the secondary bus, rescans it, and verifies the child and its BAR return with no pending uncorrectable event |

### M11: Ethernet, IP, transport, sockets, and network clients

M11 completes Stage 7 with a poll-driven network stack:

- **Core and packet buffers:** `kernel/net/core.c` owns an 8-device registry,
  a 24-entry route table, per-device and global statistics, the loopback
  device, virtio-net registration, and the default-device choice. `net_init()`
  creates `lo` with IPv4 `127.0.0.1/8` and IPv6 `::1/128`, registers the
  virtio-net devices, registers the e1000 driver, binds PCI drivers, and
  selects the first non-loopback device as default. `net_poll()` drains the
  device receive paths. `kernel/net/pbuf.c` implements a fixed pool of 64
  2 KiB buffers with 160 bytes of headroom, reference counting, push/pull, and
  high-watermark accounting. `kernel/net/checksum.c` provides the
  one's-complement checksum and IPv4/IPv6 pseudo-header helpers.
- **Ethernet and ARP:** `kernel/net/ethernet.c` validates frame length,
  destination MAC, and one optional 802.1Q tag, then dispatches ARP, IPv4,
  and IPv6. The ARP cache holds 16 entries, answers requests for the local
  address, learns from requests and replies, and resolves a next hop with a
  timeout. A reentrancy guard prevents nested polling from recursively
  entering resolve while a TCP reset/ACK is being sent.
- **IPv4 and IPv6:** `kernel/net/ipv4.c` validates version, IHL, total length,
  and header checksum, rejects every fragment, accepts unicast, broadcast, and
  limited-broadcast destinations, and dispatches ICMP, UDP, and TCP.
  `kernel/net/ipv6.c` validates the fixed header and payload length, walks
  hop-by-hop, routing, destination, and AH extension headers up to eight
  levels, rejects fragment headers, accepts loopback, local, and multicast
  destinations, and dispatches ICMPv6, UDP, and TCP. `kernel/net/icmp.c`
  implements IPv4 and IPv6 echo request/reply with identifier/sequence
  matching.
- **UDP and TCP:** `kernel/net/udp.c` validates the IPv4/IPv6 pseudo-header
  checksum, delivers to the matching socket, and emits replies with the
  correct source address. `kernel/net/tcp.c` implements a minimal in-order
  state machine: SYN/SYN-ACK/ACK, data with a fixed 8,192-byte receive window
  and 1,400-byte MSS, ACK advancement, FIN handling, CLOSE_WAIT, LAST_ACK,
  and TIME_WAIT. Sequence advancement is synchronous for loopback delivery.
  The socket poll retransmits the last segment up to five times at 500 ms
  intervals, but there is no RTT estimation, out-of-order queue, SACK, or
  congestion control.
- **Sockets:** `kernel/net/socket.c` provides 24 static sockets, IPv4 and IPv6
  SOCK_STREAM/SOCK_DGRAM, bind/connect/listen/accept, sendto/recvfrom,
  send/recv, close, ephemeral ports 49152–65535, four queued datagrams per
  UDP socket, an 8 KiB TCP receive ring, and bounded polling with timeouts.
  `kernel/syscall.c` maps syscalls 29–37 onto this API and copies user buffers
  through the existing checked user-pointer path.
- **DHCP and DNS:** `kernel/net/dhcp.c` is a client that performs
  DISCOVER/OFFER/REQUEST/ACK and installs the address, netmask, gateway, and
  DNS server. `kernel/net/dns.c` encodes A and AAAA queries, parses
  compression pointers, and returns one address per query.
- **e1000:** `kernel/drivers/e1000.c` matches only `8086:100E` (82540EM),
  supports up to four devices, maps BAR 0, resets the controller, reads the
  MAC from RAL/RAH, and runs 16-entry RX and TX descriptor rings with 2 KiB
  buffers. It is polled and installs no interrupt handler. Registration is
  deferred to `net_init()` so the driver binds after the M10 hotplug tests
  have settled the bus.
- **Topology and tests:** the harness keeps the M10 IOMMU/root-port/e1000e
  topology, gives the bridge e1000 host-forwarded TCP/UDP ports 39004/39005,
  and starts `tools/m11-peer.py` on host TCP 39001, UDP 39002, and DNS 39003.
  Fourteen tests cover buffers, checksums, stack setup, IPv4/IPv6 loopback,
  fuzzing, DHCP, routing/ARP, live sockets, DNS, host-forwarded servers,
  stress, the syscall table, and the ring-3 program.

The M7 syscall table test now anchors on `UAPI_SYSCALL_M7_MAX` so the frozen
M7 boundary remains testable after the ABI grows; the M11 table test anchors on
`UAPI_SYSCALL_MAX` and the M7 boundary separately.

The userland now also builds `m11test.elf`. `user/` produces `init.elf`,
`m6test.elf`, `m7test.elf`, and `m11test.elf`, plus `initramfs.cpio`; all five
remain Limine modules, and M11 adds no user object or symbol. `limine.conf`
keeps `cmdline: m4`.

### M11 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 123 | `net.pbuf` | The 64-buffer pool allocates to exhaustion and returns `NULL`; the high-water mark reaches 64; push/pull and reference counting work; freeing every buffer returns the allocated count to zero |
| 124 | `net.checksum` | A valid IPv4 header checksum is zero, the all-zero two-byte case is `0xFFFF`, a corrupted header is detected, and the pseudo-header helper matches |
| 125 | `net.stack` | `net_init()` registers loopback, virtio-net, and e1000; at least two devices and two routes exist; the e1000 MAC is nonzero; the packet pool is empty after initialization |
| 126 | `net.loopback` | IPv4 ICMP echo, UDP request/reply, and TCP connect/accept/send/recv complete over `lo`, with the expected source port and payloads |
| 127 | `net.ipv6` | IPv6 ICMPv6 echo, UDP request/reply with a 16-byte source address, and TCP connect/accept/send/recv complete over `lo` |
| 128 | `net.fuzz` | Eight hand-built malformed frames and 256 deterministic random frames across IPv4, IPv6, ARP, and VLAN are rejected; malformed/ARP/IP/UDP/TCP counters increase; no packet buffer or socket leaks |
| 129 | `net.dhcp` | The e1000 client completes DISCOVER/OFFER/REQUEST/ACK, installs `10.0.2.15/24`, gateway `10.0.2.2`, DNS `10.0.2.3`, records at least two transmits/receives, and pings the gateway |
| 130 | `net.routing` | Longest-prefix IPv4 lookup selects the connected route, the default route, and a more-specific static route in turn; IPv6 loopback lookup selects `lo`; the ARP cache populates, flushes, and resolves the gateway to a unicast MAC |
| 131 | `net.live_sockets` | A UDP datagram and a TCP stream round-trip through the e1000 to the host peer on ports 39002 and 39001, with increased UDP/TCP receive counters |
| 132 | `net.dns` | A and AAAA queries to the host peer on port 39003 return `192.0.2.45` and `2001:db8::45`, with at least two DNS transmits/receives |
| 133 | `net.hostfwd` | A guest TCP listener on 39004 and a guest UDP socket on 39005 accept host-forwarded probes, echo the expected payloads, and close cleanly |
| 134 | `net.stress` | All 24 socket slots allocate and exhaust; 32 UDP datagrams round-trip over loopback; a 4 KiB TCP stream and a 2 KiB reply round-trip in order |
| 135 | `syscall.m11_table` | `UAPI_SYSCALL_MAX == UAPI_SYS_RECV`; the frozen M7 boundary is `UAPI_SYS_UMOUNT`; 37 calls have the nine expected names; call 38 is invalid and returns `-ENOSYS` |
| 136 | `user.m11_program` | The separate `m11test.elf` runs in ring 3 as pid 6, exercises all nine socket calls, exits 0, advances every syscall counter, and leaves no socket allocated |

### M12: loadable kernel modules

M12 delivers the module portion of Stage 8:

- **Shared ABI and metadata:** `uapi/kmod.h` is the only contract shared by the
  kernel and modules. A module carries a packed 124-byte `.kmod_info` record
  with magic `0x444f4d4b` (`"KMOD"`), ABI version 1, export version 1, flags, a
  32-byte name, a 16-byte version, and a 64-byte description. The ABI is
  deliberately small and is not a Linux module ABI.
- **Kernel exports:** the loader resolves undefined imports against a fixed
  whitelist of five version-1 functions: `kmod_print`, `kmod_alloc`,
  `kmod_free`, `kmod_ticks`, and `kmod_syscalls`. Module-defined functions are
  the only module exports; they are looked up by name through `kmod_call`.
- **ELF parsing and validation:** `kernel/module_loader.c` accepts little-endian
  ELF64 `ET_REL` objects for `EM_X86_64` with at most 64 sections, 512 symbols,
  and 16,384 relocations. It validates every header, table, string, section,
  symbol, and file range; requires one valid `.kmod_info`; requires a global
  `kmod_init` in an executable section; accepts an optional `kmod_exit`; rejects
  common symbols and W+X sections; and caps module exports at 16. Relocations
  against non-allocated debug/note sections and allocated `SHT_NOTE` sections
  are ignored, so modules build with `-g0` and minimal toolchain notes.
- **Layout and relocation:** allocated `SHT_PROGBITS` and `SHT_NOBITS` sections
  are packed page-aligned into a slot, copied or zero-filled, and then
  relocated in place. The loader implements `R_X86_64_64`, `PC32`, `PLT32`,
  `32`, `32S`, `16`, `PC16`, `8`, `PC8`, and `PC64`, including addends and
  overflow checks; any other relocation type is rejected with `-EINVAL`.
- **Slots and W^X:** modules live in eight 4 MiB slots in a boot-time arena
  anchored 512 MiB above the randomized kernel image, or 512 MiB below it when
  the upper anchor would wrap. Each slot begins with an unmapped guard page; the
  module's first mapped page is slot base + 4 KiB, and a module may span at
  most 1,022 mapped pages (3,997,952 bytes). Executable sections are RX,
  writable sections are RW/NX, read-only sections including `.kmod_info` are
  R/NX, and the loader never maps a section writable and executable. Mapping is
  page-granular, so sections sharing a page receive the strictest permission
  chosen for that page.
- **Lifecycle and references:** `kmod_load()` / `kmod_load_boot()` parse, map,
  relocate, resolve, protect, and call `kmod_init` under a guarded frame.
  `kmod_get_ref`/`kmod_put_ref` count references; unload with a live reference
  returns `-EBUSY`, a clean unload calls `kmod_exit`, unmaps every module page,
  and returns the slot to the pool. `kmod_call` invokes a module function with
  zero, one, or two arguments under the same guard. `kmod_get_stats`,
  `kmod_get_info`, and `kmod_loader_report` expose counts, per-module ranges,
  and fault information.
- **Fault recovery:** `kernel/arch/x86_64/kmod.asm` saves the caller stack,
  callee-saved registers, and RFLAGS in a `struct kmod_recovery`, and records
  the return address separately because the module call reuses that stack slot.
  The CPU-exception path calls `kmod_recovery_handle` before its probe or panic
  paths. A non-fatal ring-0 exception on the arming CPU while a guarded call is
  active rewrites the frame to resume through `kmod_recovery_resume` with the
  saved state. A fault during `kmod_init` or `kmod_call` records the RIP and
  CR2, returns `-EFAULT`, and force-unloads the module; a fault during
  `kmod_exit` is counted and the module is still unmapped. NMI, double fault,
  machine check, and external interrupts are never converted into module
  failures.
- **Integration:** the Makefile compiles every `modules/*.c` with the kernel
  flags plus `-g0` and links it with `ld -r` into a standalone ET_REL ELF;
  `tools/make-iso.sh` installs every module under `/boot/`, and `limine.conf`
  lists the five test modules after the five earlier userland/archive modules.
  Boot module capacity is 12 (the static 2 MiB arena still holds the copies),
  while the loadable-module region is separate. The release path loads
  `/boot/m12sample.elf` after networking and prints the loader report.
- **Test modules:** `m12sample.elf` exercises relocations, exports, lifecycle,
  W^X, and slot exhaustion; `m12fault.elf` writes `0xffffffffdead0000` during
  `kmod_init`; `m12undef.elf` imports a nonexistent kernel symbol;
  `m12badver.elf` advertises export version 2; and `m12fail.elf` returns `-5`
  from `kmod_init`.
- **Tests:** nine M12 tests (numbers 137–145) cover parsing, load and exports,
  relocations, W^X and guards, refcounted unload, symbol/name rejection, guarded
  faults, the eight-slot limit, and a non-faulting init failure.

The loader and exception hook are the only new kernel-wide integration points.
No module object or module symbol is linked into `kernel.elf`; the modules
remain separate Limine modules. `limine.conf` keeps the frozen M2 command line
`cmdline: m4`.

### M12 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 137 | `module.parse` | The sample parses as ELF64 `ET_REL`/`EM_X86_64` with a 0x7c-byte `.kmod_info` named `m12sample`; bad magic, truncation, ABI version 2, and export version 2 all return `-EINVAL` and advance the failure counter |
| 138 | `module.load` | The sample loads, `kmod_get_info(0)` reports name `m12sample`, version `1.0`, nonzero pages, disjoint text/data, and a metadata address; four exported calls return expected values, an unexported symbol returns `-ENOENT`, and unload leaves no module |
| 139 | `module.reloc` | `kmod_add(1, 2)` returns `0x112233445566778b`, proving 64-bit absolute and PC-relative/addend relocation; `kmod_globals()` matches the 64/32/16/8-bit globals; the string pointer resolves; a 128-byte heap round-trip returns `0x128`; unload is clean |
| 140 | `module.wx` | The text page is present, executable, and not writable; the data page is present, writable, and not executable; `.kmod_info` is read-only/NX; the slot guard page and the first page after the module span are unmapped |
| 141 | `module.unload` | A reference makes unload return `-EBUSY`; `kmod_put_ref` then allows unload; every base/text/last page is unmapped; a second unload returns `-ENOENT`; a second put returns `-EINVAL` |
| 142 | `module.symbol` | `m12undef.elf` is rejected with `-ENOENT` for its missing kernel import; a module name containing a space is rejected with `-EINVAL`; a duplicate loaded name returns `-EEXIST` while the original remains loaded |
| 143 | `module.fault` | `0xffffffffdead0000` is confirmed unmapped; `m12fault.elf` returns `-EFAULT` with exactly one new fault, `last_fault_cr2` equal to the target, a nonzero fault RIP, and no module left loaded |
| 144 | `module.limit` | Eight renamed sample copies fill all eight slots; a ninth load returns `-ENOSPC`; all eight unload and the active count returns to zero |
| 145 | `module.init_fail` | `m12fail.elf` returns `-EINVAL` from its clean `kmod_init` failure, increments `init_failures` exactly once, and leaves no module loaded |

### M13: namespaces and SysV message queues

M13 delivers the namespace and IPC portion of Stage 8:

- **Namespace core:** `include/kernel/ns.h` and `kernel/ns.c` define a
  refcounted `ns_common` header with type, ID, parent, owner, and use count.
  Six types share static pools (64 namespace objects, 16 `nsproxy` objects,
  12 non-initial objects per type) and a permanent initial instance of each:
  user=1, UTS=2, PID=3, mount=4, network=5, IPC=6. A process owns one
  `nsproxy`; `unshare` clones the proxy, replaces only the requested members,
  and leaves the old proxy to be released when its last reference drops. The
  initial namespace objects and initial proxy are permanent and have no
  parent.
- **Unshare ABI:** the six flags are the kernel's own values:
  `UAPI_CLONE_NEWUSER` `(1 << 0)`, `NEWUTS` `(1 << 1)`, `NEWPID` `(1 << 2)`,
  `NEWNS` `(1 << 3)`, `NEWNET` `(1 << 4)`, `NEWIPC` `(1 << 5)`, and
  `NEWALL` combining all six. Zero, unknown bits, and a missing current
  process return `-EINVAL`/`-EPERM`; allocation failure returns `-ENOMEM`.
  There is no `setns` and no namespace file descriptor.
- **User namespaces:** the initial namespace identity-maps every uid/gid. A
  non-initial namespace stores a single parent offset and count one; `unshare`
  maps inside 0 to the caller's current uid/gid and resets the caller to 0.
  Nested namespaces compose through the parent chain, and only mapped IDs are
  accepted by `setuid`/`setgid`. Uid/gid 0 in the current namespace is the
  administrative check, and UTS administration additionally requires the
  namespace owner to be the current user namespace.
- **UTS namespaces:** each has a 65-byte hostname and domain, copied from its
  parent at creation. Setting validates non-empty names, rejects `/` and NUL,
  enforces the length limit, and affects only that namespace. The initial
  values are `kernel` and `localdomain`.
- **PID namespaces:** each has its own next-PID counter starting at 1, and at
  most four levels exist including the initial namespace
  (`NS_MAX_PID_DEPTH=4`). `unshare(CLONE_NEWPID)` installs a *pending*
  namespace for future children; the caller keeps its identity until it forks.
  The child enters the pending namespace as PID 1 with PPID 0. Processes keep
  a global PID for identity and ancestor visibility, and `pid_map[]` records
  the active namespace PID plus the global PID in each ancestor namespace.
  `getpid`/`waitpid` resolve through the caller's namespace, and `nsgetid`
  reports the active namespace ID.
- **Mount namespaces:** the VFS mount table is keyed by mount namespace, so
  each namespace has its own mount records while superblocks are refcounted
  and shared. `unshare(CLONE_NEWNS)` clones the parent's records and takes a
  superblock reference for each. A namespace-local unmount removes only that
  namespace's record; another namespace can keep reading the same file.
  Mounts created in a non-initial namespace are invisible to the initial
  namespace, and releasing a namespace drops its records and superblock
  references.
- **Network namespaces:** the device, route, packet, and socket pools remain
  global but are tagged with the owning `net_namespace`. Every non-initial
  namespace receives a private loopback with `127.0.0.1/8` and `::1/128`,
  marked up and set as its default device. Physical NICs, global counters, and
  the DHCP/DNS pending state remain in the initial namespace; device lookup,
  default selection, route lookup, and socket creation filter by namespace.
- **IPC namespaces and SysV queues:** `kernel/ipc.c` provides 16 queues, 8
  messages per queue, 256-byte messages (`UAPI_MSGMAX`), and a 1,024-byte
  queue limit (`UAPI_MSGMNB`). Keys and qids are namespace-scoped, so a qid
  from another IPC namespace is rejected with `-EINVAL`. `msgget` supports
  `IPC_PRIVATE`, `IPC_CREAT`, and `IPC_EXCL`; `msgsnd` supports positive types
  and `IPC_NOWAIT`; `msgrcv` supports type 0, exact positive types, negative
  type selection, `IPC_NOWAIT`, and `MSG_NOERROR`; `msgctl` supports `IPC_STAT`
  and `IPC_RMID`. A full queue returns `-EAGAIN`; there is no blocking path.
  Killing an IPC namespace removes its queues and counts the removals.
- **Syscalls:** M13 adds numbers 38–52 (`unshare`, `sethostname`,
  `gethostname`, `setdomainname`, `getdomainname`, `getuid`, `getgid`,
  `setuid`, `setgid`, `getppid`, `nsgetid`, `msgget`, `msgsnd`, `msgrcv`,
  `msgctl`), making the table contiguous from 1 through 52. The frozen
  M5/M6/M7/M11/M12 maximums are unchanged; call 53 is invalid and returns
  `-ENOSYS`.
- **Integration:** `ns_init()` creates the initial namespaces and proxy before
  the VFS and network initialization; `ipc_report()` prints queue statistics.
  The VFS takes mount-namespace arguments on the new operations, network
  lookups take namespace filters, user credentials are namespace-aware, and
  the scheduler carries the proxy with the process. The kernel release banner
  reports `user/mount/PID/network/UTS/IPC namespaces active`.
- **Tests:** nine M13 tests (numbers 146–154) cover the namespace registry,
  UTS isolation, user mapping/nesting, PID allocation/depth, mount
  clone/sharing/isolation, network loopback/routing isolation, IPC queues and
  error paths, the extended syscall table, and the ring-3 program. The ring-3
  `m13test.elf` is the eleventh Limine module and verifies all six unshare
  types, uid/gid mapping, UTS names, IPC cross-namespace rejection, and a
  PID-namespace fork with PID 1/PPID 0/exit status 7.
- **Test leak fix:** `m11_test_user_program` now destroys its
  `user_process` after the ring-3 run. Without this, the stale process-table
  entry was walked by M13 mount writeback and caused a hang.

The namespace and IPC code adds no user or module object to `kernel.elf`.
`limine.conf` keeps the frozen M2 command line `cmdline: m4`.

### M13 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 146 | `ns.init` | Six distinct initial namespaces (`user=1`, `uts=2`, `pid=3`, `mnt=4`, `net=5`, `ipc=6`), registry lookup, type names, initial hostname/domain, and creation statistics |
| 147 | `ns.uts` | Clone parent/owner/refcount, name copied from the initial namespace, isolated hostname/domain changes, empty/`/`/NUL/overlong rejection, and destroy accounting |
| 148 | `ns.user` | Initial identity mapping, child inside 0→parent 1000/2000 with count one, unmapped inside 1 rejection, nested composition to the initial IDs, and release |
| 149 | `ns.pid` | Per-namespace counters start at 1, independent child allocation, a fourth level rejected at the depth limit, and NULL-namespace allocation returns 0 |
| 150 | `ns.mount` | Clone shares a refcounted superblock and file contents, namespace-local unmount makes the path `ENOENT` only in the clone, a clone-only mount is invisible initially, and teardown restores the mount count |
| 151 | `ns.net` | A new network namespace has one private loopback at `127.0.0.1`, its own default device and route to itself, and no change to initial-namespace devices |
| 152 | `ipc.queues` | Key lookup, `IPC_EXCL`, `IPC_PRIVATE` distinctness, `IPC_STAT`/`IPC_RMID` error paths, and exact create/remove counters |
| 153 | `syscall.m13_table` | `UAPI_SYSCALL_MAX == UAPI_SYS_MSGCTL`, frozen M11/M12 boundaries, 52 calls with all fifteen new names, and invalid/`-ENOSYS` call 53 |
| 154 | `user.m13_program` | `m13test.elf` runs in ring 3 as pid 8, unshares all six types, maps uid/gid, isolates UTS/IPC, forks a PID-namespace child, exits 0, and advances all fifteen syscall counters |

### M14: EEVDF scheduler

M14 delivers the scheduler portion of Stage 8:

- **Policy core:** `include/kernel/eevdf.h` and `kernel/eevdf.c` implement
  EEVDF over a fixed 32-entity array. Each entity has a virtual runtime, a
  virtual deadline, a nice value, a weight, and a requested slice. The weight
  table is Linux's 40-entry table: nice 0 = 1024, −5 = 3121, +5 = 335, −20 =
  88761, +19 = 15. Virtual time advances by `delta_ns * 1024 / weight` and a
  deadline is `vruntime + slice_ns * 1024 / weight`.
- **Run queues:** each CPU owns a `struct eevdf_rq` with a monotonic
  `min_vruntime`. An entity is eligible when `vruntime <= min_vruntime`;
  `eevdf_pick()` selects the eligible entity with the earliest deadline and
  falls back to the smallest virtual runtime when none is eligible. Enqueue
  clamps a waking entity to `min_vruntime`, so it cannot bank virtual time it
  did not consume. Idle is excluded from the run queue.
- **Scheduler integration:** `kernel/sched.c` charges `TIMER_PERIOD_NS` (10 ms)
  per tick, decrements the running entity's slice, re-arms expired slices, and
  requests a reschedule when another entity is queued. A wakeup or IPI only
  switches when the running entity is ineligible or a queued entity has an
  earlier deadline. Slice lengths are 1–100 ms with a 20 ms default and are
  clamped to `ceil(slice_ns / 10 ms)` timer ticks.
- **Inspection and control:** `struct sched_thread_info` reports thread state,
  CPU, nice, weight, slice ticks/left/ns, virtual runtime, deadline, ticks,
  switches, slice expirations, and name. `sched_set_thread_parameters()` is
  self-only. The statistics include created, finished, switches, preemptions,
  yields, idle entries, slice expirations, and deadline preemptions.
- **Syscalls:** `schedset(nice, slice_ns)` (53) sets the caller's nice and
  requested slice and returns `-EINVAL` for out-of-range values.
  `schedget(struct uapi_sched_info *)` (54) returns the caller's pid, tid,
  nice, weight, CPU, state, queued/running flags, slice, virtual runtime,
  deadline, ticks, and switches; null or unmapped buffers return `-EFAULT`.
  `UAPI_SYSCALL_MAX` to 54, and the M13 maximum remains frozen at 52.
- **Fork inheritance:** a child inherits the parent's nice and slice. The
  kernel reads the parent's scheduler snapshot after `sched_create_user()` and
  applies it to the child's thread slot before returning to ring 3.
- **Userspace and boot integration:** `user/m14test.c` is the sixth separate
  ring-3 program and the twelfth Limine module. The startup banner reports
  `sched: EEVDF initialized idle threads=4 threads=32 slice=20000000 ns
  nice0_weight=1024`; the release banner reports `EEVDF scheduler active on 4
  CPUs, idling`.
- **Tests:** eight M14 tests (numbers 155–162) cover the weight table and
  deadlines, queue ordering and eligibility, attribute/inspection APIs, live
  equal-weight and weighted windows, slice-expiration latency, the syscall
  table, and the ring-3 program. The equal-weight and weighted windows run on
  a non-BSP CPU for 700 ms; the recorded worst equal-weight count ratio is
  1.12, the minimum nice −5/+5 ratio is 7.96, and 10 ms versus 50 ms slices
  produce 35–36 versus 7 expirations.

The EEVDF code adds no user or module object to `kernel.elf`. `limine.conf`
keeps the frozen M2 command line `cmdline: m4`.

### M14 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 155 | `sched.eevdf_policy` | Nice range and the 40-entry weight table, `eevdf_scaled_delta()`, entity initialization, parameter validation/clamping, virtual-time accounting, slice rearm, and deadline computation |
| 156 | `sched.eevdf_order` | Empty-queue behavior, enqueue/dequeue ordering, duplicate rejection, wakeup clamping, eligibility, monotonic `min_vruntime`, weighted deadlines, mid-queue removal, and deadline-based preemption |
| 157 | `sched.eevdf_attrs` | Thread-info fields and state names, self set/get, invalid IDs and parameters, slice-tick rounding, `min_vruntime` progress, run-queue bounds, and global slice-expiration accounting |
| 158 | `sched.eevdf_fair` | Two nice-0 CPU-bound workers on one AP both make progress; counts stay within a 4× ratio, vruntimes stay within 200 ms, and switches/expirations advance |
| 159 | `sched.eevdf_weighted` | Nice −5 and +5 workers report weights 3121/335; the high-weight worker receives more than twice the CPU counts and ticks, with vruntimes within 200 ms |
| 160 | `sched.eevdf_latency` | 10 ms and 50 ms slice workers keep comparable CPU shares while the short-slice entity accumulates more than twice the slice expirations |
| 161 | `syscall.m14_table` | Frozen M13 prefix (`msgctl` = 52), ABI maximum 54 (`schedget`), names and validity, `-ENOSYS` for 55, and public slice constants |
| 162 | `user.m14_program` | Module 11 `/boot/m14test.elf` loads at `/m14test`, runs as pid 10, exits 0, and advances the `schedset`/`schedget` counters |

### M16: container core

M16 begins Stage 9 with the container core:

- **ABI and API:** `uapi/syscall.h` defines syscalls 57–63, the container
  name/namespace/seccomp/state constants, the four limits, the 64-bit
  capability numbering and default set, the CPU exit status 137, and the frozen
  M13/M14/M15/M16 ABI maxima. `include/kernel/container.h` exposes the kernel
  API and `kernel/container.c` implements it.
- **Objects and lifecycle:** eight static containers, a monotonic 32-bit id,
  a reference count, and a `ready` flag that publishes an object only after all
  six namespaces and the composed `nsproxy` are constructed. Create composes
  fresh user, UTS, PID, mount, network, and IPC namespaces; destroy removes the
  lookup entry and drops the creation reference while attached processes keep
  their reference.
- **Private filesystem view:** each container's mount namespace starts with a
  fresh tmpfs root named `container`; no host mount is cloned, so host paths are
  absent. `..` clamps at the container root. The tmpfs pool rises from four to
  eight instances. Containers may mount only tmpfs; block-backed `kfs` mounts
  require the initial user namespace plus `CAP_SYS_ADMIN` and `CAP_SYS_RAWIO`.
- **Capabilities:** a 64-bit per-container bitmap. Create rejects bits outside
  `UAPI_CAP_ALL` with `-EINVAL` and bits the caller lacks with `-EPERM`. Enter
  intersects the process bitmap and sets uid/gid 0 inside the user namespace.
  Default capabilities are CHOWN, DAC_OVERRIDE, FOWNER, KILL, SETGID, SETUID,
  NET_ADMIN, NET_RAW, SYS_CHROOT, SYS_ADMIN, SYS_NICE, and SYS_RESOURCE;
  module, raw I/O, ptrace, boot, time, TTY config, and trace are excluded.
  Syscall gates cover
  unshare/hostname/domainname/mount/umount (SYS_ADMIN), setuid (SETUID), setgid
  (SETGID), schedset (SYS_NICE), and tracectl/traceread (SYS_TRACE).
- **Limits and accounting:** `cpu_ns`, `memory_pages`, `io_bytes`, and
  `pid_max`; zero means unlimited. The 100 Hz scheduler tick charges 10 ms per
  tick and terminates the offending task at IRQ exit with status 137 on a CPU
  breach. A memory breach fails the fault without installing the PTE; mapped
  4 KiB user pages are charged and unmap/reclaim/teardown uncharge them. Regular
  file reads/writes reserve the requested bytes and refund the unused tail; a
  breach returns `-EDQUOT` without transferring. PID attachment is capped by
  `pid_max` (and `CONTAINER_MAX_PIDS=16`). Per-container and global hit
  counters cover CPU, memory, I/O, PID, and seccomp denials.
- **Seccomp:** two 32-bit words cover syscalls 0–63. An uninstalled filter starts
  all ones; installation may only clear bits, and widening returns `-EPERM`. A
  denied call returns `-EPERM` and advances the denial counters. Calls above 63
  return `-ENOSYS` before filtering in the M16 ABI; M20 supersedes that path
  with fail-closed denial when a filter is active.
- **Syscalls:** `container_create` (57), `container_enter` (58),
  `container_info` (59), `container_limits` (60), `container_destroy` (61),
  `seccomp` (62), and `capget` (63). `UAPI_SYSCALL_MAX` is 63; the M15 maximum
  remains frozen at 56.
- **Userspace and boot integration:** `user/m16test.c` is the eighth separate
  ring-3 program and the fourteenth Limine module. It creates and enters a
  container, verifies private paths and traversal clamping, mounts a private
  tmpfs, checks capability denial and nested-container creation, exercises the
  I/O, memory, and PID limits, narrows the seccomp mask, and ends through the CPU
  quota with exit 137. The release banner reports
  `container core ready; tracing ready, idling`.
- **Tests:** eight M16 tests (numbers 173–180) cover the core, lifecycle,
  isolation, limits, capabilities, seccomp, the ABI, and the ring-3 workload.

The container code adds no user or module object to `kernel.elf`. `limine.conf`
keeps the frozen M2 command line `cmdline: m4`.

### M16 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 173 | `container.init` | Eight ready objects and zero counters, frozen M13/M14/M15 maxima, live maximum 63, ABI/state/exit/quota constants, default capability composition and exclusions, kernel-context capability checks, NULL getter rejection, and invalid create parameters |
| 174 | `container.create` | Create/info/destroy with exact name, owner, limits, and state; six distinct namespaces different from the initial set; proxy identity; missing-id and double-destroy `-ESRCH`; and slot reuse with zero capabilities and unlimited limits |
| 175 | `container.isolation` | Private tmpfs root, absent host paths, clamped parent traversal, container-local file visibility, unchanged host view, and mount-count restoration |
| 176 | `container.limits` | CPU/memory/I/O/PID quota boundaries and release, exact used amounts and per-limit hit counters, and zero limits meaning unlimited |
| 177 | `container.caps` | Kernel context holds every capability, `capget` rejects NULL, default/none/all bitmaps round-trip through create/info, and destroy succeeds |
| 178 | `container.seccomp` | Monotonic mask clearing, `-EPERM` denial and counters, widening and NULL-process rejection, and a second narrowing step denying `capget` while leaving `getpid` and `seccomp` allowed |
| 179 | `syscall.m16_table` | Frozen M13/M14/M15 maximums, live maximum 63, contiguous table, all seven names, call 64 invalid and `-ENOSYS`, and exact call/unknown increments |
| 180 | `user.m16_program` | Module 13 `/boot/m16test.elf` loads at `/m16test`, runs as pid 14, exits 137 by CPU quota, advances the container/seccomp/capget counters, and leaves no container behind |

### M17: filesystem view — chroot and container rootfs seeding

M17 completes Stage 9 for the recorded filesystem-view scope:

- **Rooted resolution:** `struct vfs_root { struct mnt_namespace *ns; struct
  vfs_dentry *dentry; }` anchors path resolution. A NULL `ns` selects the
  caller's current mount namespace and a NULL `dentry` selects its root. The
  resolver tracks a depth counter, so a `..` at depth zero resolves to the
  anchor instead of escaping through a mountpoint's host-tree parent.
- **Rooted API:** `vfs_chroot_at()` resolves an absolute directory below the
  current anchor and returns a referenced dentry. Rooted wrappers
  `vfs_open_at`, `vfs_mkdir_at`, `vfs_rmdir_at`, `vfs_unlink_at`,
  `vfs_rename_at`, `vfs_truncate_at`, `vfs_stat_at`, `vfs_chmod_at`,
  `vfs_mount_tmpfs_at`, `vfs_mount_kfs_at`, and `vfs_umount_at` layer on the
  existing unrooted implementations. The dentry helpers `vfs_dentry_ref` and
  `vfs_dentry_put` publish and release anchors.
- **Per-process root:** `struct user_process` owns `fs_root`. Fork increments
  and copies it, teardown puts it, and `container_attach()` clears an inherited
  root when entering a different container. The same-container path is
  idempotent and retains the root. This is per-process state, not a
  mount-namespace mutation.
- **Rootfs seeding:** `container_rootfs(id, image, size)` copies a bounded
  newc cpio image and unpacks it under the VFS lock into the container's
  private mount namespace. `070701` and `070702` are accepted; directories and
  regular files only; names with a `..` component, symlinks, devices, FIFOs,
  sockets, bad magic, missing trailer, and truncated fields are rejected. The
  seed is one-shot: the first success sets `rootfs_ready`, a second call
  returns `-EEXIST`, a concurrent call returns `-EBUSY`, and failures do not
  consume the state. Access requires the container owner or
  initial-namespace `CAP_SYS_ADMIN`.
- **Syscalls:** `chroot` (64) is gated by `UAPI_CAP_SYS_CHROOT`, rejects a NULL
  path with `-EFAULT`, a relative path with `-EINVAL`, and a non-directory with
  `-ENOTDIR`. `container_rootfs` (65) rejects a NULL image or zero size with
  `-EINVAL` and an image above 65,536 bytes with `-E2BIG`.
  `UAPI_SYSCALL_MAX` is 65; the M16 maximum remains frozen at 63.
- **Userspace and boot integration:** `user/m17test.c` is the ninth separate
  ring-3 program and the fifteenth Limine module. It seeds a container rootfs,
  reads a file through the private tree, chroots into directories, verifies
  inherited chroot state across fork, and exercises denial paths. The release
  banner reports `per-process chroot and container rootfs seeding active`.
- **Tests:** six M17 tests (numbers 181–186) cover the ABI, rootfs seeding and
  rejection, chroot resolution, rooted operations across a mounted anchor, and
  the ring-3 workload.

The filesystem-view code adds no user or module object to `kernel.elf`.
`limine.conf` keeps the frozen M2 command line `cmdline: m4`.

### M17 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 181 | `syscall.m17_table` | Frozen M16 maximum `capget`, M17 maximum `container_rootfs` (65), live maximum at least 65 (69 in M20), contiguous table, both handler names, the 64 KiB rootfs limit, the first call above `UAPI_SYSCALL_MAX` invalid/nameless/`-ENOSYS`, and exact call/unknown increments |
| 182 | `container.rootfs` | Valid newc seeding of nested directories and files, exact 18-byte payload, outside-file check, second-seed `-EEXIST`, success/denial counters, and clean destroy |
| 183 | `container.rootfs_reject` | NULL/zero/oversized image, unknown id, missing trailer, bad magic, `..` path, and symlink entry each return the exact error without consuming the one-shot seed; a valid image then succeeds |
| 184 | `vfs.chroot` | Rooted open/read, `stat("/..")` as a directory, `/../hello.txt`, host-path invisibility, `-ENOTDIR` for a file, `-EINVAL` for a relative path, and NULL output on failure |
| 185 | `vfs.chroot_ops` | Rooted mkdir/create/write/stat/chmod/rename/truncate/unlink/rmdir and tmpfs mount/write/umount, `..` clamped at a mounted anchor, and host view restored after release |
| 186 | `user.m17_program` | Module 14 `/boot/m17test.elf` loads at `/m17test`, runs as pid 18, exits 0, advances chroot/rootfs/container counters, records denials, and leaves no container behind |

### M18: Intel VT-x, EPT, and minimal 64-bit guests

M18 completes Stage 10 for the recorded Intel VT-x/EPT scope:

- **Detection and enablement:** `vmx_init()` reads CPUID leaf 1 for the VMX
  bit, `IA32_FEATURE_CONTROL` for the lock and VMXON-outside-SMX bits, and
  `IA32_VMX_BASIC` for the 32-bit VMCS revision. It caches the CR0/CR4 fixed
  masks, the primary/secondary control capabilities, the EPT/VPID
  capabilities, and the entry/exit EFER-load capabilities. Support requires
  locked VMXON, 4-level EPT, write-back EPT memory, unrestricted guest, HLT
  exiting, and both EFER load controls. `vmx_enable()` adjusts CR0 and CR4
  through the fixed masks, sets CR4.VMXE, allocates and zeroes a 4 KiB
  VMXON/VMCS region with the revision in its first dword, and executes VMXON.
  `vmx_disable()` executes VMXOFF, frees the region, and restores the saved
  CR0/CR4. Both operations are idempotent and counted.
- **VMCS and controls:** each guest run allocates 13 tracked frames: a VMCS,
  four EPT tables, four guest page tables, a guest code page, a guest stack
  page, and two spare guest data pages. The VMCS is VMclear/VMptrlded, then
  programmed with zero pin-based controls; HLT exiting plus the secondary
  controls; EPT and unrestricted guest; 64-bit host address space and
  EFER-load on exit; IA-32e guest and EFER-load on entry. The guest has
  identity segments, protected/long-mode CR0 (`0x80000011` adjusted through
  the fixed masks), CR4.PAE, `EFER=0x500` (LME|LMA), RIP 0, RSP `0x1FF0`,
  and RFLAGS 2. Host state records the current kernel CR0/CR3/CR4, GDTR/IDTR,
  TSS, syscall MSRs, FS/GS bases, and EFER; ES/DS are published as the
  kernel data selector and FS/GS selectors as zero so a syscall's RPL-3
  selectors cannot fail VM entry.
- **EPT and guest paging:** the EPT is a four-level hierarchy with
  write-back, 4-level-walk flags (`VMX_EPTP_FLAGS`) and eight identity 4 KiB
  leaves with read/write/execute permissions. Guest page tables at GPAs
  `0x2000`–`0x5000` identity-map guest linear 0 and `0x1000`, and map
  `0x100000` to the same GPA; the EPT deliberately omits `0x100000`, so the
  isolation guest takes a translation fault instead of reaching host memory.
  Guest code and stack live at GPAs 0 and `0x1000`.
- **Guests and launch path:** `kernel/arch/x86_64/vmx_guest.asm` contains
  three position-independent images copied into the guest code page: an HLT
  guest, an EPT-violation guest that reads linear `0x100000`, and a VMCALL
  guest. Each writes marker `0x4d31384d` at offset `0x110` and a 1/2/3
  version at `0x114`. The trampoline saves the launch context, clears CF,
  executes VMLAUNCH, and returns; C distinguishes a real exit (nonzero exit
  reason), VMfailValid (VM-instruction error), and VMfailInvalid (CF). HLT,
  EPT-violation, and VMCALL exits are counted by named reason (`12`, `48`,
  `18`).
- **Lifecycle and reclamation:** interrupts are disabled across the
  VM-entry/exit traversal and the caller's interrupt state is restored. Every
  run releases its VMCS/EPT/guest frames through a 16-entry tracker on every
  success and error path; VMX is disabled again unless the caller had already
  enabled it. `vmx_run_guest()` rejects an unknown kind or NULL result with
  `-EINVAL`, requires an initialized supported CPU, and rejects re-entry with
  `-EBUSY`.
- **Scope and portability:** M18 is Intel VT-x only. QEMU TCG's `-cpu max`
  does not expose VMX, so those boots report the unsupported capability set
  and all guest tests assert the clean `-ENODEV` path; the QEMU KVM runs use
  `-cpu host` and execute all three guests. There is no AMD-V/NPT backend, no
  vCPU scheduling or migration, no nested VMX, no VMCS shadowing, and no
  device model or guest OS boot.
- **Tests:** seven M18 tests (numbers 187–193) cover detection, the
  enable/disable lifecycle, the three guest exits, error paths, and frame
  reclamation.

M18 adds no user or module object to `kernel.elf`; the syscall ABI remains at
65 calls, the userland and module counts remain nine and five, and
`limine.conf` keeps the frozen M2 command line `cmdline: m4`.

### M18 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 187 | `vmx.detect` | CPUID VMX bit, locked FEATURE_CONTROL, VMXON-outside-SMX, nonzero VMCS revision, 4-level EPT and WB capabilities, unrestricted guest, HLT exiting, `vmx_available()` consistency with the full supported predicate (including EPT and EFER load controls), and disabled state; unsupported hardware reports a clean capability set |
| 188 | `vmx.enable` | `-ENODEV` without changing CR4 when unsupported; otherwise CR4.VMXE set, VMXON succeeds, idempotent enable, launch/VMXON counters, disable via VMXOFF, VMXOFF counter, and CR4 restored when the kernel did not already own VMXE |
| 189 | `vmx.guest_hlt` | A long-mode guest reaches HLT, exits with reason 12, no instruction error, marker version 1, and advance launch/exit/HLT counters; unsupported hardware returns `-ENODEV` and stays disabled |
| 190 | `vmx.guest_ept` | The guest reads linear `0x100000`; paging identity-translates it to an EPT-unmapped GPA; exit reason 48, qualification bit 0 set (read) and bit 2 clear (not write), GPA `0x100000`, marker version 2, and the EPT counter advances |
| 191 | `vmx.guest_vmcall` | The guest executes VMCALL; exit reason 18, no instruction error, marker version 3, and the VMCALL counter advances |
| 192 | `vmx.guest_errors` | Unknown guest kind and NULL result each return `-EINVAL`, leave `completed=false`, and do not enable VMX; unsupported hardware returns `-ENODEV` |
| 193 | `vmx.guest_reclaim` | PMM free and allocated frame counts are unchanged across a successful guest run, proving the VMCS/EPT/guest frames are released and VMX is disabled |

### M19: live patching, audit, lockdown, and hardening self-tests

M19 begins Stage 11 for the recorded live-patch/audit/lockdown/hardening
scope:

- **Live-patch registry:** `include/kernel/livepatch.h` exposes
  `LIVEPATCH_MAX_SITES = 4`, `LIVEPATCH_NAME_MAX = 32`, and
  `LIVEPATCH_PATCH_SIZE = 5`. `livepatch_register()` validates the name,
  the target and replacement text range, page straddling, displacement,
  duplicate targets, and the current five bytes; it captures
  `0f 1f 44 00 00` and emits `AUDIT_TYPE_LIVEPATCH_REGISTER`.
  `livepatch_apply()` re-reads the site, quiesces every online peer through
  `smp_call_async()`/`smp_call_wait()`, writes `E9 <rel32>` through the HHDM
  alias of the target's physical page, serializes with `cpuid`, re-reads the
  text mapping, and restores the original bytes on failure.
  `livepatch_rollback()` verifies the installed JMP before restoring the
  sled. One IRQ-safe spinlock serializes transitions; monotonic statistics
  count registrations, applies, rollbacks, failures, denials, quiesce calls,
  quiesced CPUs, registered sites, and applied sites. `livepatch_report()`
  prints the site/applied counts, capacity, and text range.
- **Audit ring:** `include/kernel/audit.h` defines a fixed
  `AUDIT_RING_CAPACITY = 32` overwrite ring. Each record carries a monotonic
  sequence, a timer-tick timestamp, and type/status/subject/detail fields.
  `audit_init()` clears the ring, records the capacity, and emits a BOOT
  record; `audit_emit()` is IRQ-safe and cannot allocate or fail;
  `audit_read()` rejects sequence 0, future sequences, overwritten records,
  slot mismatches, and NULL output; `audit_report()` prints capacity, the
  latest sequence, and the overwrite count. Recorded types cover boot,
  live-patch register/apply/rollback/denial, lockdown set/denial, module
  load/denial, and self-test.
- **Lockdown policy:** `include/kernel/lockdown.h` defines monotonic
  `LOCKDOWN_NONE`, `LOCKDOWN_INTEGRITY`, and `LOCKDOWN_CONFIDENTIALITY`.
  `lockdown_set()` accepts higher levels, treats a same-level set as a
  silent no-op, rejects downgrades with `-EPERM` plus a denial record, and
  rejects values above CONFIDENTIALITY with `-EINVAL`. The level uses
  release/acquire atomics and never decreases. The module gate closes at
  INTEGRITY; the live-patch gate closes at CONFIDENTIALITY. `kmod_load()`
  and `kmod_load_boot()` audit denials and successful loads, and
  `livepatch_apply()` audits its denial.
- **Hardening self-test:** `hardening.image_policy` sweeps every 4 KiB page
  of text, rodata, and data/bss for present/supervisor/writable/executable
  bits, checks the 38 known guard pages (main stack, five per-CPU stacks for
  each of eight CPUs, and 32 scheduler thread stacks), verifies CR0.WP and
  NX/SMEP/SMAP, and uses the exception-probe machinery to prove that a text
  write faults with present/write/supervisor and a rodata execute faults with
  present/instruction. These mechanisms predate M19 and are revalidated, not
  claimed as new.
- **Integration:** `audit_init()`, `lockdown_init()`, and `livepatch_init()`
  run in `kmain()` after timer initialization and before runtime module
  loading. The nine M19 tests run after M18 and before `trace_report`, with
  the two lockdown tests last because they raise the policy monotonically.
  `kernel/tests/m19_livepatch_targets.asm` is linked only when
  `SELFTEST=1`; release builds exclude the test code and targets.
- **Tests:** nine M19 tests (numbers 194–202) cover registration, activation,
  quiescence, corruption safety, the audit ring, lockdown transitions, the
  two enforcement gates, and the image policy sweep.

M19 adds no user or module object to `kernel.elf`; the syscall ABI remains at
65 calls, the userland and module counts remain nine and five, the ISO keeps
fifteen Limine modules, `VFS_MAX_MOUNTS` remains `32u`, and `limine.conf`
keeps the frozen M2 command line `cmdline: m4`.

### M19 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 194 | `livepatch.register` | NULL/empty name, non-text target/replacement, duplicate target, out-of-range id, and NULL info rejection; two registered sites with the captured NOP sled; `-EEXIST` for a duplicate |
| 195 | `livepatch.activate` | `target_a(41)=42`, apply, `target_a(41)=141`, replacement counter, installed `E9`, RX text mapping, apply counter and audit record, `-EBUSY` on second apply, rollback restores 42 and the sled, rollback audit record, second rollback rejected, and a repeat cycle |
| 196 | `livepatch.quiesce` | Apply plus rollback produce two quiesce calls and `2*(online-1)` quiesced CPUs on SMP, or zero when only the BSP is online |
| 197 | `livepatch.safety` | Corrupted original sled makes apply `-EIO` with no site applied and a failure audit record; applied-site JMP corruption makes rollback `-EIO` and leaves the site applied; restoring the byte allows a clean rollback |
| 198 | `audit.ring` | Capacity+8 records, monotonic sequences, exact overwrite accounting including a partially filled ring, rejection of overwritten/future sequences, retention of the newest 32 records, exact marker payloads, and NULL/zero read rejection |
| 199 | `lockdown.transitions` | NONE with both gates open, INTEGRITY closes the module gate while the patch gate stays open, transition counter and audit record advance, same-level set is a silent no-op, downgrade is `-EPERM` with a denial record, and out-of-range is `-EINVAL` |
| 200 | `lockdown.module_gate` | At INTEGRITY, `kmod_load_boot` and `kmod_load` return `-EPERM` with the exact diagnostic, leave load/active statistics unchanged, and emit `MODULE_DENIED` records |
| 201 | `lockdown.livepatch_gate` | At CONFIDENTIALITY, live-patch apply returns `-EPERM` with one `LIVEPATCH_DENIED` record and no applied site; module loading stays denied; downgrade and out-of-range levels are rejected without changing the level |
| 202 | `hardening.image_policy` | Text/rodata/data/bss permissions, 38 guard pages, CR0.WP, NX/SMEP/SMAP, text-write fault with present/write/supervisor, and rodata-execute fault with present/instruction |

### M20: user-visible audit and lockdown

M20 is the second Stage 11 portion for the recorded user-visible
audit/lockdown scope:

- **Syscall ABI:** `uapi/syscall.h` adds `UAPI_SYS_AUDIT_INFO` (66),
  `UAPI_SYS_AUDIT_READ` (67), `UAPI_SYS_LOCKDOWN_GET` (68), and
  `UAPI_SYS_LOCKDOWN_SET` (69), with `UAPI_SYSCALL_MAX` and
  `UAPI_SYSCALL_M20_MAX` at 69. The earlier milestone maxima remain pinned.
  `struct uapi_audit_info` carries capacity/latest/oldest/overwrites;
  `struct uapi_audit_record` carries sequence/timestamp/type/status/subject/
  detail; `UAPI_AUDIT_RING_CAPACITY` is 32; the lockdown constants are
  `NONE`/`INTEGRITY`/`CONFIDENTIALITY`/`MAX` = 0/1/2/2; and
  `UAPI_AUDIT_TYPE_LOCKDOWN_PRIVILEGE` is 22.
- **Audit snapshot and read:** `audit_info` and `audit_read` both require
  `ns_current_user() == user_ns_initial()` and `CAP_SYS_ADMIN` before copying
  through the checked user path. Info returns 0 after copying a consistent
  snapshot; read returns 1 for a retained sequence and 0 for sequence 0, a
  future sequence, or an overwritten slot, without touching the output.
  Invalid or unmapped pointers return `-EFAULT`; privilege failures return
  `-EPERM` and advance the audit-denial counter.
- **Lockdown get and set:** `lockdown_get` is public and returns the current
  level. `lockdown_set` requires the initial user namespace plus
  `CAP_SYS_ADMIN`, rejects values above `UAPI_LOCKDOWN_MAX` with `-EINVAL`,
  accepts equal/higher levels through the existing monotonic `lockdown_set()`
  path, and returns `-EPERM` for a downgrade with the existing
  `LOCKDOWN_DENIED` record. A privilege failure returns `-EPERM` and emits
  `AUDIT_TYPE_LOCKDOWN_PRIVILEGE` with the requested level as the subject and
  the current level as the detail.
- **Seccomp boundary:** `container_syscall_allowed()` keeps the M16 two-word
  mask semantics for numbers 0–63 and now fails closed for every number at or
  above 64 once a filter is active, instead of letting later ABI additions
  bypass the mask. With no filter, all numbers remain allowed. The install
  interface and `allow_low`/`allow_high` ABI are unchanged.
- **User-visible workload:** `user/m20test.c` is the tenth separate ring-3
  program and Limine module 15. It validates the info snapshot, the retained
  read window (zero/future/NULL cases), reads every retained record, checks
  the `LOCKDOWN_SET` record, exercises idempotent set, a denied downgrade,
  and an invalid level, then forks; the child unshares `CLONE_NEWUSER` and
  confirms audit info/read and lockdown set return `-EPERM` while lockdown get
  still reports the level. Failure prints `m20: FAIL <name>`; success prints
  `m20: ring-3 audit/lockdown checks passed`.
- **Integration and tests:** the M20 tests run after M19, so the policy is
  already at `CONFIDENTIALITY`; the tests therefore exercise idempotent set,
  the denied downgrade, invalid levels, and initial-namespace privilege
  denial rather than an upward transition, and never weaken the M19 gates.
  Five tests (numbers 203–207) cover the snapshot, record reads, the lockdown
  API and privilege gate, the 69-call table plus seccomp boundary, and the
  ring-3 program. The module snapshot now reports
  `copied=16 capacity=16 arena=423584/2097152 bytes`.

M20 adds `m20test.elf` as a separate user program and Limine module; no user
or module object is linked into `kernel.elf`. The syscall ABI grows from 65 to
69, the userland from nine to ten ELFs plus `initramfs.cpio`, and the ISO from
fifteen to sixteen modules, exactly filling the copied-module arena.
`VFS_MAX_MOUNTS` remains `32u` and `limine.conf` keeps the frozen M2 command
line `cmdline: m4`.

### M20 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 203 | `audit.snapshot` | UAPI capacity equals the 32-record kernel capacity; the snapshot's capacity, latest, overwrites, and oldest match the ring; an emitted self-test record advances latest by one, advances overwrites exactly when the pre-emit ring was full, recomputes oldest, and keeps the retained window at or below capacity |
| 204 | `audit.read` | Sequence 0, a future sequence, and NULL output are rejected; an emitted marker with status −7 returns every field exactly; `oldest-1` is rejected after a wrap; every retained sequence reads back in order and the window length is exact and at most 32 |
| 205 | `lockdown.api` | Get matches the kernel level and advances its counter; an equal set succeeds with no transition; when above NONE, a downgrade returns `-EPERM` with the level unchanged, the denial counter advanced, and a `LOCKDOWN_DENIED` record carrying the requested and current levels; `MAX+1` and `UINT64_MAX` return `-EINVAL`; kernel-address and NULL info/read copies return `-EFAULT` without moving the denial counters |
| 206 | `syscall.m20_table` | Pins calls 66–69, `UAPI_SYSCALL_M20_MAX`, and `UAPI_SYSCALL_MAX` to 69; the table is contiguous and all four names resolve exactly; call 70 is invalid, nameless, and `-ENOSYS`; an all-ones two-word seccomp filter now denies `AUDIT_INFO` and `LOCKDOWN_GET` |
| 207 | `user.m20_program` | Module 15 is `/boot/m20test.elf`; it loads at `/m20test`, runs as pid 21, and exits 0; the audit-info/read, audit-denial, lockdown-get/set, and lockdown-denial counters advance; the ring-3 program itself checks the snapshot/read window, set/downgrade/invalid paths, and new-user-namespace denials |

### M21: boot-time lockdown and persistent audit

M21 is the third Stage 11 portion for the recorded boot-lockdown and
audit-persistence scope:

- **Boot lockdown parameter:** `lockdown_parse_boot()` scans the kernel
  command line for whitespace-separated `lockdown=none|integrity|confidentiality`
  tokens (numeric `0|1|2` also accepted). Tokens with any other value return
  `-EINVAL`; a missing token leaves the level at `NONE`; multiple valid tokens
  take the maximum. Parsing never changes the policy. `lockdown_apply_boot()`
  runs once after `lockdown_init()` and before `kmod_load_boot()`, applies the
  requested level through the monotonic `lockdown_set()` path, and emits
  `AUDIT_TYPE_LOCKDOWN_BOOT` (23) with the requested level as subject and the
  previous level as detail. A downgrade is rejected with `-EPERM` and the
  existing `LOCKDOWN_DENIED` record. `lockdown_report()` appends
  `boot=default` when no token was present or `boot=<level>` after a successful
  application.
- **Persistent audit log:** `kernel/audit.c` writes an append-only KFS file,
  default `/mnt/audit.log`. The format is a 40-byte little-endian header
  (magic `KAUDIT10`/`0x4B41554449543130`, version 1, entry size 48, per-boot id,
  record count, reserved) followed by 48-byte entries (boot id, sequence,
  timestamp, type, status, subject, detail). `audit_persist_sync()` validates
  or initializes the header, advances the boot id from the previous header,
  appends only ring records newer than the last successful sync with
  `O_CREAT|O_RDWR` mode 0644, rewrites the header, and calls `vfs_fsync`.
  Repeated syncs are idempotent; overwritten ring records advance `dropped`;
  a failure advances `errors` and leaves the last durable header and
  `last_sequence` unchanged so a later sync retries. Path selection is
  kernel-owned through `audit_persist_set_path()` and must be non-empty and
  shorter than `AUDIT_PERSIST_PATH_MAX` (128 bytes).
- **Privileged sync syscall:** `UAPI_SYS_AUDIT_SYNC` (70) has no arguments and
  requires the initial user namespace plus `CAP_SYS_ADMIN`. Success returns the
  persistence result and advances `audit_syncs`; a privilege failure returns
  `-EPERM` and advances `audit_denials`. `UAPI_SYSCALL_MAX` and
  `UAPI_SYSCALL_M21_MAX` are 70; earlier milestone maxima remain pinned, and
  M20's absolute `UAPI_SYSCALL_MAX == 69` check is relaxed to a prefix check
  (`>= UAPI_SYSCALL_M20_MAX`). `AUDIT_TYPE_LOCKDOWN_BOOT` is 23 in the shared
  UAPI header.
- **Seccomp boundary:** the M20 two-word mask still covers numbers 0–63; the
  fail-closed rule continues to deny every number at or above 64, including
  70, whenever a filter is active. The install ABI and filter words are
  unchanged.
- **User-visible probe:** `user/m20test.c` gains an `audit_sync` call in its
  new-user-namespace child and requires `-EPERM`. No new user program or
  Limine module is added; `m20test.elf` remains module 15 and the ISO still
  carries sixteen modules.
- **Integration and tests:** four tests (numbers 208–211) cover boot parsing
  and application, persistent storage, the 70-call table plus sync/seccomp, and
  the extended ring-3 program. The boot application runs before module
  loading; the normal matrix uses `cmdline: m4`, so it reports `boot=default`
  and the M19/M20 tests still raise the self-test process to
  `CONFIDENTIALITY` afterwards.

M21 adds no new module and no user or module object linked into `kernel.elf`.
The syscall ABI grows from 69 to 70, the module arena remains exactly full
(`copied=16 capacity=16`), `VFS_MAX_MOUNTS` remains `32u`, and the repository
`limine.conf` keeps `cmdline: m4`. The dedicated boot-lockdown gate uses a
generated alternate configuration and a separate ISO; its 1,169-byte config is
retained as `docs/evidence/stage1/m21-limine-lockdown.conf`.

### M21 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 208 | `lockdown.boot_policy` | NULL command line/level/present pointers return `-EINVAL`; `m4` has no token; `lockdown=integrity` and `lockdown=confidentiality` parse with surrounding whitespace; `lockdown=none` and `lockdown=2` parse; two-token strings take the maximum in either order; `xlockdown=` and a bare `lockdown` are ignored; `lockdown=bogus`, `lockdown=`, and `lockdown=3` return `-EINVAL`; parsing leaves level/transitions/denials unchanged; applying the current level succeeds without a transition and emits `LOCKDOWN_BOOT` with the correct subject/detail; applying an invalid token leaves the audit sequence unchanged; above `NONE`, a downgrade returns `-EPERM` with an unchanged level, one more denial, and a `LOCKDOWN_DENIED` record |
| 209 | `audit.persist` | Selects `vda`, `ata1`, then `ram1`; formats KFS, creates `/m21`, mounts it, resets stats, and selects `/m21/audit.log`; rejects NULL and empty paths; the first sync appends exactly the retained window with `dropped = oldest-1`, `syncs=1`, `boot_id=1`, `errors=0`, and `last_sequence=latest`; the header, record count, and exact `40 + records*48` size are verified; the final on-disk entry equals the newest ring record field for field; a second sync is idempotent; a missing nested path returns `-ENOENT` and advances errors without advancing records or `last_sequence`; the restored path appends a pending marker once; unmount/remount re-reads the header and final entry; `/m21` is removed and the default path restored |
| 210 | `syscall.m21_table` | Pins `AUDIT_SYNC` to 70, both M21 maxima to 70, and requires `UAPI_SYSCALL_MAX > UAPI_SYSCALL_M20_MAX`; checks contiguous table validity, the exact `audit_sync` name, and that 71 is invalid, nameless, and `-ENOSYS` with exact call/unknown counters; redirects persistence to `/m21-sync.log`, emits a marker, invokes the handler from kernel context, requires 0, verifies `audit_syncs` advanced, and checks the on-disk header/record count and file size; unlinks the file and restores the default path; a synthetic all-ones two-word seccomp mask allows `AUDIT_SYNC` before installation and denies it after |
| 211 | `user.m21_program` | Module 15 exists with data and `module_find()` resolves `/boot/m20test.elf`; loads and starts it at `/m21test`, waits up to 90 seconds, and requires exit 0; verifies the audit-sync counter advanced and the ring-3 privilege probe advanced the audit denial counter; the new-user-namespace child requires `-EPERM` from `audit_sync` |

### M22: audit-log rotation and streaming

M22 is the fourth Stage 11 portion for the recorded audit-rotation and
streaming scope:

- **Rotation and retention:** the persistent log uses a 16,384-byte
  `AUDIT_LOG_ROTATE_BYTES` threshold and three `AUDIT_LOG_GENERATIONS`
  (`.1`–`.3`). Before an append that would exceed the threshold, sync retires
  `.3` (counting its records in `retired`), renames `.2`→`.3`, `.1`→`.2`, and
  the active file→`.1`, then recreates the active file with the same boot id
  and `records=0`. A complete 32-record window fits in one rotation. The
  persistence statistics gain `rotations` and `retired`; the active file plus
  three generations bound the log to four files.
- **Boot-id discovery:** the first sync of an epoch scans the active file and
  every generation, takes the maximum valid header `boot_id`, and uses
  `maximum + 1` (or 1 when none is valid). Entries retain the id of the boot
  that produced them, so a retained chain can span boots. The id is cached
  until `audit_persist_reset()`.
- **Path bound:** `audit_persist_set_path()` now requires
  `strlen(path) + 3 <= AUDIT_PERSIST_PATH_MAX` (128) to leave room for the
  highest suffix; longer paths return `-ENAMETOOLONG`.
- **Streaming reader:** `audit_persist_stream(index, entry)` treats the index
  as a zero-based position in the retained chain, oldest first (`.3`, `.2`,
  `.1`, active). It skips missing files, returns 1 with the entry, 0 past the
  end, `-EINVAL` for a NULL internal pointer, `-ENODEV` without VFS,
  `-EBUSY` when sync or another stream holds the guard, and `-EIO` for a
  short/invalid header or malformed entry. Sync and stream share the same
  atomic guard, so a reader never sees a half-written header.
- **Privileged stream syscall:** `UAPI_SYS_AUDIT_STREAM` (71) takes an index
  and a `struct uapi_audit_entry` pointer, requires the initial user namespace
  plus `CAP_SYS_ADMIN`, returns `-EPERM` (advancing `audit_denials`) otherwise,
  `-EFAULT` for a bad output pointer, and increments `audit_streams` on every
  call. `UAPI_SYSCALL_MAX` and `UAPI_SYSCALL_M22_MAX` are 71; the two-word
  seccomp mask still covers 0–63 and fails closed for 71.
- **KFS correctness:** `kfs_write()` no longer shrinks the tail on a partial
  write. Audit sync rewrites its 40-byte header at offset 0 after appending,
  and the old implicit shrink would have freed the entry blocks. Explicit
  truncation remains in `kfs_truncate()`.
- **Integration and tests:** four tests (numbers 212–215) cover rotation and
  retirement, the streaming reader, the 71-call table plus stream/seccomp, and
  the extended ring-3 program. The reused `m20test.elf` gains `audit_stream`
  pointer and privilege probes; no new module or user program is added.

M22 adds no new module and no user or module object linked into `kernel.elf`.
The syscall ABI grows from 70 to 71, the module arena remains exactly full
(`copied=16 capacity=16`), `VFS_MAX_MOUNTS` remains `32u`, and the repository
`limine.conf` keeps `cmdline: m4`. The dedicated boot-lockdown gate uses a
generated alternate configuration; its 1,157-byte config is retained as
`docs/evidence/stage1/m22-limine-lockdown.conf`.

### M22 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 212 | `audit.rotation` | Formats KFS at `/m22`, resets persistence, and selects `/m22/audit.log`; a 126-character path returns `-ENAMETOOLONG`; empty sync reports boot id 1 with zero rotations/retired/errors; one rotation moves the old active file to `.1` with the same boot id and a positive record count, and the new active sequence continues exactly; three generations yield four valid files with a coherent size/header/sequence chain and `retained + retired == records`; a fourth rotation grows `retired` by the captured `.3` count and creates no `.4`; after reset, a boot-2 marker is found by sequence through the stream; the default path is restored |
| 213 | `audit.stream` | Formats KFS at `/m22s`; a synced marker is found by walking the retained log; 40 more records overwrite the 32-entry ring so `audit_read(marker)` fails, while the stream still returns the persisted marker; one rotation yields two files with `total == records` and the marker is found again; truncating `.1` to zero bytes returns `-EIO`, and unlinking it resumes the stream; a reset plus boot-2 marker sync finds the marker again; the default path is restored |
| 214 | `syscall.m22_table` | Pins `AUDIT_STREAM` and both M22 maxima to 71 and requires the maximum to exceed `UAPI_SYSCALL_M21_MAX`; the table is contiguous, the name resolves, and 72 is invalid/nameless/`-ENOSYS` with exact counters; a NULL output returns `-EFAULT` and advances `audit_streams`; `/m22-sync.log` receives a marker whose header, size, and streamed fields are verified; an all-ones two-word filter allows the call before installation and denies it after |
| 215 | `user.m22_program` | Module 15 `/boot/m20test.elf` resolves through `module_find()`; a fresh KFS at `/m22u` receives a replayed `LOCKDOWN_SET` plus an M22 marker and a sync; the reused program loads at `/m22test`, runs as pid 25, and exits 0; the parent probes NULL/index 0/`UINT64_MAX`, the `CLONE_NEWUSER` child requires `-EPERM` (exit 107 on failure), and `audit_streams`/`audit_denials` advance (`streams=13 denials=12`) |

### M30: per-transition stack-canary rotation

M30 is the twelfth Stage 11 portion for the recorded canary-rotation scope:
the kernel TLS guard is rotated at ring-3 boundaries, and thread guards are
seeded and retired with the scheduler slot lifecycle. Userland canaries stay
non-rotating.

- **Rotation scope:** `stack_protector_rotate_current(reason)` writes a fresh
  `canary_generate()` value to `%fs:0x28`. It and the low-level
  `stack_protector_set_current_guard()` / `stack_protector_retire_guard()`
  helpers carry `KERNEL_NOINLINE KERNEL_NO_STACK_PROTECTOR`, as do the
  generator helpers that can run before `%fs` is usable. Rotation is allowed
  only when no live instrumented kernel frame can still check the old value.
- **Reasons:** `STACK_ROTATE_SYSCALL_ENTRY=1`, `SYSCALL_EXIT=2`,
  `IRQ_ENTRY=3`, `IRQ_EXIT=4`, `INITIAL_ENTRY=5`, `TEST=6`, and
  `STACK_ROTATE_REASON_COUNT=7`. The values are assembly immediates mirrored
  in `stack_protector.h`.
- **Syscall boundaries:** after the kernel CR3 switch and before `sti`,
  `syscall_entry` rotates with SYSCALL_ENTRY; after `syscall_dispatch()`
  returns it executes `cli` and rotates with SYSCALL_EXIT before restoring
  user registers and CR3.
- **Interrupt boundaries:** `isr_common` tests the interrupted CS. A CPL3
  origin rotates with IRQ_ENTRY before the C dispatcher; after the dispatcher
  returns, a CPL3 destination executes `cli` and rotates with IRQ_EXIT before
  restoring the interrupted CR3. Supervisor-origin interrupts never rotate.
  Both calls use `sub rsp, 16` before `and rsp, -16` so the return address
  cannot overwrite the saved-CR3 slot.
- **Initial and fork resume:** `usermode_enter()` and `usermode_resume()`
  abandon their C callers at `iretq`, so both execute `cli` and rotate with
  INITIAL_ENTRY before building the user return frame. The resume path keeps
  its argument in `rbx` across the call.
- **Thread lifecycle:** `sched_create_internal()` seeds non-boot threads with
  `stack_protector_next_canary()` and the scheduler rebinds
  `MSR_IA32_FS_BASE` before the switch. `sched_release_thread()` retires a
  finished thread's guard under the scheduler lock before publishing
  `THREAD_UNUSED`; an enqueue failure also retires the guard. A released
  thread never resumes, so no live epilogue can observe the replacement.
- **Compatibility:** only the TLS guard rotates. The legacy global
  `__stack_chk_guard` stays at the bootstrap value for older global-guard
  modules, and user images keep the M24 `0x600000` per-process guard inherited
  by fork.
- **Reporting:** `stack_protector_rotation_report()` prints total rotations,
  seeds, retirements, the six production reason counts, the TEST count, and
  failures. It runs after the tests and again in release idle.
- **Gates and limits:** five tests (255–259) cover the safe roundtrip, real
  ring-3 syscall and IRQ transitions, thread lifecycle, and the unchanged ABI.
  Userland rotation, per-thread userland canaries, stack-clash protection,
  SafeStack, return-address authentication, and speculation mitigations are
  not claimed.

M30 adds no Limine module, no new `/boot` module, and no syscall. The user
workload is packed into the initramfs as `/bin/m30test` and read through VFS.
The ABI stays at 71 calls, `VFS_MAX_MOUNTS` stays `32u`, and the repository
`limine.conf` keeps `cmdline: m4` with sixteen `module_path` entries.

### M30 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 255 | `canary.rotate` | Rotates and restores from a no-canary frame, exercises a canary-instrumented probe with the new value, requires the TLS and scheduler slots to agree before and after restoration, and advances only the TEST reason counter |
| 256 | `canary.user_syscalls` | Runs `/bin/m30test` through eight `getpid` calls and pins nine SYSCALL_ENTRY, eight SYSCALL_EXIT, and one INITIAL_ENTRY rotation with exit 0 and no failure |
| 257 | `canary.user_irq` | Runs `/bin/m30test-irq` in user mode without syscalls, requires at least two user-origin IRQ entries, exact entry/exit equality in the window, exit 0, and no failure |
| 258 | `canary.thread_lifecycle` | Seeds a worker, verifies its guard in the TLS slot and scheduler slot, retires it, requires the slot lookup to fail, creates a second worker with a distinct guard, and retires that guard |
| 259 | `syscall.m30_table` | Pins `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M30_MAX`, and older maxima to 71; requires a contiguous named table of 71 entries and seven rotation reasons |

### M31: module-signing key lifecycle

M31 is the thirteenth Stage 11 portion for the recorded module-key scope: the
single compiled-in module-signing key becomes an eight-slot in-kernel RSA-2048
keyring with provisioning, atomic rotation, permanent revocation, and
verification accounting. Key state is volatile and rebuilt on every boot.

- **Keyring state:** `include/kernel/module_keyring.h` defines
  `MODULE_KEYRING_CAPACITY=8`, a 256-byte modulus, a 32-byte SHA-256
  fingerprint, id 0 as invalid, id 1 as the boot anchor, and states `EMPTY`,
  `TRUSTED`, and `REVOKED`. `kernel/module_keyring.c` owns the slots behind one
  IRQ-safe spinlock. `struct module_key_material` is a copied snapshot safe to
  use after unlock; `struct module_key_info` exposes id, state, and fingerprint
  without the modulus.
- **Provisioning:** the kernel accepts an id, a canonical 2048-bit modulus, and
  a fingerprint, recomputes SHA-256 over the modulus, and rejects a mismatch.
  It also rejects id 0, a duplicate id, a duplicate fingerprint, invalid
  material, and any id or fingerprint that was ever revoked. A revoked slot is
  never cleared, so reuse would otherwise be possible through a separate
  tombstone table. `kmod_loader_init()` calls `module_keyring_init()`, which
  provisions id 1 from the compiled-in M25 test anchor and records one
  provision.
- **Rotation and revocation:** rotation moves the previous trusted key to
  `REVOKED` and leaves the next key trusted in one locked step. Rotation from a
  revoked key, to a revoked key, to itself, or to an unknown id fails with a
  specific error. Revocation is permanent for the boot and releases no slot;
  re-revoking returns `EACCES`, and the id and fingerprint stay reserved.
- **Verification integration:** `kmod_signature_verify()` reads the trailer key
  id, acquires that key's modulus from the keyring under lock, and performs the
  existing RSA-2048/PKCS#1 v1.5/SHA-256 check. Unknown ids fail `EINVAL`,
  revoked ids fail `EACCES`, and digest or signature mismatches still fail
  `EACCES`. `kmod_signature_peek_key_id()` reports the trailer id for denial
  auditing even when verification never reaches RSA.
- **Audit and accounting:** audit types 33–36 are `MODULE_KEY_PROVISION`,
  `MODULE_KEY_ROTATE`, `MODULE_KEY_REVOKE`, and `MODULE_KEY_DENIED`.
  Successful records carry the affected id; denials carry the negative status.
  Module-signature denials now record the trailer id rather than always the
  boot key. The keyring keeps provision, rotation, revocation, verification,
  and verification-failure counters plus trusted and revoked gauges, and
  `module_keyring_report()` prints a summary and one slot line per occupied
  key, including the hex fingerprint.
- **Fixture and ABI:** key 2 is a committed TEST-ONLY RSA-2048 key. `modules/m31sample.c`
  is filtered out of `MODULE_ELVES`, signed separately with
  `certs/m31-test-key.json`, and packed into the initramfs as `/bin/m31module`;
  it is not a Limine module. No syscall is added, `VFS_MAX_MOUNTS` stays
  `32u`, and the repository `limine.conf` keeps `cmdline: m4` with sixteen
  `module_path` entries and `kaslr: yes`.
- **One-shot suite:** tests 260–264 end with both keys permanently revoked, so
  the M31 suite cannot be rerun in the same boot. The M24 module-canary panic
  probe therefore uses the self-test-only `kmod_load_selftest_unchecked()`
  path; M31 tests 263 and 264 separately prove that the verified loader denies
  revoked keys.
- **Gates and limits:** six tests (260–265) cover provisioning and rejection,
  two-key verification, tampering, rotation, revocation, and the unchanged ABI.
  Key persistence, user-visible lifecycle syscalls, expiry, key-usage
  constraints, certificate chains, threshold signatures, a hardware trust root,
  and protection against an attacker who can rewrite the kernel image are not
  claimed.
- **Harness update:** the six M31 markers are required in every normal log, and
  the release and lockdown expectations require the boot-anchor keyring lines.
  The final matrix is 265 tests.

### M31 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 260 | `module_key.provision` | Verifies the boot state and anchor slot, provisions key 2 with its fingerprint, checks counters, and rejects duplicate id, duplicate fingerprint, corrupted fingerprint, zero modulus, and id 0 with the stable error strings and matching audit records |
| 261 | `module_key.multi` | Reads and verifies `/bin/m31module` under key 2, loads and unloads it, re-verifies and reloads the key-1 `/boot/m12sample.elf`, rejects an unknown trailer id 3, and checks loader and keyring counters |
| 262 | `module_key.tamper` | Flips one payload byte and one signature byte, requires digest and RSA denial through both direct verification and the verified loader, and requires no change to the loaded count with verification failures increasing |
| 263 | `module_key.rotation` | Rotates 1 to 2, requires one trusted and one revoked key, denies the old key for verification and loading, keeps key 2 usable, rejects four invalid rotations, and requires one ROTATE audit and the expected denial records |
| 264 | `module_key.revoke` | Revokes key 2, requires zero trusted and two revoked keys, denies a second revoke, denies verification and loading, refuses reuse of the id and fingerprint, and requires REVOKE and DENIED audit records |
| 265 | `syscall.m31_table` | Pins `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M31_MAX`, and older maxima to 71; requires a contiguous named table of 71 entries, keyring capacity 8, modulus 256, fingerprint 32, boot id 1, and M31 key id 2 |

### M32: speculative-execution mitigations

M32 is the fourteenth Stage 11 portion for the recorded speculation scope:
retpoline is the unconditional indirect-branch baseline, and architectural
MSR controls are applied only where CPUID and IA32_ARCH_CAPABILITIES enumerate
them.

- **Build policy:** kernel C objects build with
  `-mindirect-branch=thunk-extern -mindirect-branch-register`; fifteen
  thunks in `kernel/arch/x86_64/retpoline.asm` cover
  `rax/rbx/rcx/rdx/rsi/rdi/rbp/r8`–`r15`. Each thunk captures the target on
  the stack, spins on a `pause`/`lfence` trap, then replaces the return
  address with the real target and returns. Module objects build with
  `-mindirect-branch=thunk-inline`, so they do not depend on the seven-symbol
  kernel export whitelist.
- **Detection:** `speculation_init()` reads CPUID leaf 7 subleaf 0 and, when
  ARCH_CAPABILITIES is reported, IA32_ARCH_CAPABILITIES. It records
  IBRS/IBPB, STIBP, SSBD, L1D_FLUSH, MD_CLEAR, RTM, RDCL_NO, IBRS_ALL,
  SSB_NO, MDS_NO, TAA_NO, and TSX_CTRL. An unproven CPU is treated as
  vulnerable: `mds_vulnerable = !MDS_NO`, `l1tf_vulnerable = !RDCL_NO`,
  `ssb_vulnerable = !SSB_NO`, and `taa_vulnerable = !TAA_NO && RTM`.
- **Controls:** `speculation_apply_controls()` is called from
  `cpu_apply_controls()` on the BSP and every AP. It writes IBRS and STIBP
  when enumerated, SSBD when enumerated and SSB-vulnerable, and disables TSX
  when TAA applies and TSX_CTRL exists. VERW is selected when MD_CLEAR is
  present and either MDS is possible or TAA remains possible after the TSX
  decision. The report requires `cpus_configured` to equal the online count.
- **IBPB:** `speculation_context_switch()` issues IBPB only when the incoming
  thread has a different process pointer and IBRS/IBPB is enumerated. The
  scheduler calls it after the CR3 decision and before the next thread runs.
- **Ring-3 buffer clear:** `speculation_user_exit()` runs from syscall exit,
  initial user entry, fork resume, and the ring-3 interrupt-return path. It
  executes VERW when `verw_on` is set and accounts a skip otherwise. The
  interrupt path reserves sixteen bytes before stack alignment so the saved
  CR3 slot remains intact.
- **L1TF:** `speculation_l1tf_vm_entry()` runs immediately before
  `vmx_launch()`; it writes IA32_FLUSH_CMD when the CPU is L1TF-vulnerable and
  enumerates L1D_FLUSH, otherwise it accounts a skip.
- **Reporting:** five `spec:` lines cover features, architectural
  capabilities, applied policy, controls, and counters. The policy strings are
  derived from the applied state, so a KVM host can report
  `m32: detection ... mds=vulnerable` while the policy says `mds=clear`.
- **Gates and limits:** six tests (266–271) cover detection/policy
  consistency, thunk shape and call sites, control-bit writability and
  restoration, IBPB accounting, buffer-clear/VM-entry accounting, and the
  unchanged ABI. M32 adds no syscall, Limine module, or user program; tests
  269 and 270 reuse `/bin/m30test`. The tests prove architecture and
  accounting, not that a specific side channel is blocked. RSB filling, BHI,
  microcode loading, AMD alternatives, per-thread STIBP, heterogeneous per-CPU
  detection, performance measurement, and a side-channel regression suite
  were deferred to M38, which now provides a consolidated regression harness
  with the same non-proof scope; TCG does not execute the optional MSR paths.
- **Harness update:** the six M32 markers are required in every normal log,
  and the release/lockdown/signature expectations require the speculation
  feature, policy, and controls lines. The final matrix is 271 tests.

### M32 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 266 | `spec.detection` | Re-reads CPUID leaf 7 and IA32_ARCH_CAPABILITIES, matches every feature/capability/vulnerability/control field, and requires `cpus_configured` to equal the online CPU count |
| 267 | `spec.retpoline` | Requires all fifteen thunks to contain the call/LFENCE/ret shape, executes an indirect call through a volatile pointer and a direct call, and requires at least one kernel-text call site; observed `thunks=15 call_sites=44 indirect=1` |
| 268 | `spec.controls` | Checks the enabled IA32_SPEC_CTRL bits against the policy, temporarily clears and restores each enabled bit with interrupts disabled, counts writable/hardwired probes, and checks IA32_TSX_CTRL when used |
| 269 | `spec.ibpb` | Issues two explicit IBPBs when supported, runs `/bin/m30test`, and requires process-changing context switches to increase on supported hosts and remain unchanged otherwise |
| 270 | `spec.buffer_clear` | Executes the unconditional VERW helper, requires exactly one VERW or one skip per ring-3 exit, exercises the direct L1D flush, and when VMX is available requires the VM-entry flush delta to match the L1TF policy |
| 271 | `syscall.m32_table` | Pins `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M32_MAX`, and older maxima to 71; requires a contiguous named 71-entry table and the retpoline baseline flag |

### M29: supervisor CET-IBT and user shadow stacks

M29 is the eleventh Stage 11 portion for the recorded CET scope: supervisor
IBT is enabled where CPUID supports it, user shadow stacks are enabled where
CPUID supports them, and CPUs without CET keep the unmodified path.

- **Build policy:** the kernel compiles with `-fcf-protection=branch`, which
  places ENDBR at indirect-call targets. Kernel shadow stacks remain
  deliberately disabled; only supervisor IBT is requested.
- **Detection:** `cpu_detect_cet()` reads CPUID leaf 7 CET-SS and CET-IBT
  independently on the BSP and every AP. `cpu_enable_kernel_cet()` sets
  CR4.CET and `IA32_S_CET = CET_ENDBR_EN` only when IBT is present.
  `cpu_enable_user_shstk()` sets `IA32_U_CET = CET_SHSTK_EN` only when SHSTK
  is present, leaves WRSS clear, and runs on the BSP from `user_init()` and
  on every AP from `ap_main()`.
- **Shadow-stack mapping:** `VM_AREA_SHADOW_STACK` is a first-class VMA type.
  `vm_shadow_stack_create()` maps `PAGE_USER|PAGE_PRESENT|PAGE_DIRTY|PAGE_NX`
  with write clear, at the fixed `UAPI_USER_SHADOW_STACK_BASE 0x7000000000`,
  size 16 KiB. The architectural Write=0/Dirty=1 signature is the shadow-stack
  marker; there is no separate software PTE bit. Creation, duplication,
  write/mprotect/unmap denial, and partial-failure accounting are covered.
- **Process lifecycle:** each process records `shadow_stack_base/top`. With
  CET-SS active, creation maps the region and sets the initial PL3 SSP to the
  top (`0x7000004000`). Fork deep-copies the pages rather than sharing them
  copy-on-write and resumes the child at the parent's captured
  `IA32_PL3_SSP`. Teardown unmaps the region. The scheduler saves and restores
  a per-thread `user_ssp` around `context_switch()` only when
  `cpu_get_controls()->user_shstk_enabled` is set.
- **Faults:** user #CP terminates the process with status 149 and increments
  `user_cp`; the decode counters classify near-ret, far-iret, ENDBR, RSTORSSP,
  SETSSBSY, and other causes. Page faults with the shadow-stack error
  signature increment `ss_faults`.
- **Reporting:** the boot line reports
  `cet: ss=... ibt=... cr4_cet=... kernel_ibt=... user_shstk=...`, and the
  final line reports
  `cet: maps=... pages=... forks=... ss_faults=... user_cp=... ret=...
  iret=... endbr=... other=...`. The nine M29 tests run after M28 and before
  the final KPTI/PCID/CET reports.
- **Gates and limits:** nine tests (246–254) cover CPUID gating, controls,
  #CP decode, mapping, fork deep-copy, the software vector-21 exit, the ring-3
  workload, IBT targets, and the unchanged ABI. Hardware CET execution is not
  claimed on this host: QEMU TCG rejects the feature and the KVM CPU lacks it.

M29 adds no Limine module, no new `/boot` module, and no syscall. The user
workload is packed into the initramfs as `/bin/m29test` and read through VFS.
The ABI stays at 71 calls, `VFS_MAX_MOUNTS` stays `32u`, and the repository
`limine.conf` keeps `cmdline: m4` with sixteen `module_path` entries.

### M29 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 246 | `cet.cpuid` | Requires the reported CET-SS/CET-IBT flags to match CPUID on the running CPU and every online per-CPU block, and asserts the recorded no-CET fallback state consistently |
| 247 | `cet.controls` | Programs CR4.CET, `IA32_S_CET`, and `IA32_U_CET` only under the matching feature gates; verifies kernel SHSTK and WRSS stay disabled; checks the unsupported path leaves CR4 without CET bits |
| 248 | `cet.decode` | Exercises the #CP decoder for near-ret, far-iret, ENDBR, RSTORSSP, SETSSBSY, and other/unknown causes and verifies each accounting counter advances |
| 249 | `shadow_stack.map` | Creates a synthetic shadow-stack VMA and verifies the fixed base, four-page size, Write=0/Dirty=1/NX PTE bits, VM and CET accounting, duplicate rejection, write/mprotect/unmap denial, and no overwrite of an existing mapping |
| 250 | `shadow_stack.fork_copy` | Deep-copies a shadow-stack VMA through fork, requires distinct physical pages with equal contents, zero parent/child COW, and an advanced fork counter, then proves later writes stay private |
| 251 | `cet.user_vector21` | Installs a temporary DPL-3 vector-21 gate, runs a user probe, and requires the real exception path to terminate with status 149 and advance `user_cp` |
| 252 | `shadow_stack.user` | Loads `/bin/m29test` through VFS, runs its recursion/fork workload, requires exit 42 with `active=no` on this CET-less host, and checks the parent/child and marker results |
| 253 | `cet.ibt` | Invokes ENDBR-valid and ENDBR-invalid indirect targets and verifies the supported/unsupported behavior and the `endbr` accounting |
| 254 | `syscall.m29_table` | Pins `UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M29_MAX`, and older maxima to 71; requires a contiguous named table of 71 entries; checks the shadow-stack constants and top |

### M28: PCID/ASID tagging for KPTI

M28 is the tenth Stage 11 portion for the recorded PCID scope: tagged user
CR3s are used only on CPUs that report both PCID and INVPCID, and the tested
M27 untagged path remains the fallback.

- **Feature gate:** `paging_init()` enables PCID only when CPUID reports both
  PCID and INVPCID. It then sets CR4.PCIDE on the BSP, and each AP repeats the
  check and sets CR4.PCIDE before joining the scheduler. A CPU missing either
  feature leaves CR4.PCIDE clear and `pcid_enabled` false; there is no
  partial-mode claim.
- **Identifier space:** PCID 0 is reserved for the kernel root. Processes
  allocate identifiers 1–4095 from a bitmap; `paging_pcid_alloc()` returns 0
  when unsupported, and `paging_pcid_release()` rejects PCID 0. Allocation and
  release statistics are global.
- **Publication:** `struct user_process` keeps the untagged `root` for page
  table walks and a separate `user_cr3 = paging_user_cr3(root, pcid)`. The
  scheduler stores the tagged value in the thread, and `sched_schedule()`
  publishes `next->cr3` into `cpu->user_cr3`; ring-0 transitions use the
  untagged kernel root, whose identifier is always 0.
- **Invalidation:** `paging_invalidate_pcid(pcid)` issues INVPCID type 1 for
  that context on the local CPU and then runs `smp_tlb_shootdown()` for
  peers. Release invalidates before clearing the bitmap bit, so a reused
  identifier cannot expose stale translations. `paging_flush_tlb()` uses
  INVPCID type 2 (all contexts, including globals) when PCID is active and the
  existing CR4.PGE toggle otherwise. Masked-root comparisons in
  `paging_current_root()` and `paging_flush_root()` ignore the identifier
  bits.
- **Reporting:** the boot and final diagnostics report
  `pcid: supported=... enabled=... kernel_pcid=0 active=... allocations=...
  releases=... invalidations=...`. The six M28 tests run after the M27 tests
  and before the final KPTI/PCID reports.
- **Gates and limits:** six tests (240–245) cover feature gating, allocator
  lifecycle, tagged-CR3 construction, real ring-3 transitions, behavioral
  invalidation/fallback, and the unchanged ABI. M28 does not claim a
  performance improvement, targeted remote PCID shootdowns, ASID support on
  other architectures, or a measured side-channel evaluation.

M28 adds no Limine module, no user program, and no syscall. The ABI stays at
71 calls, `VFS_MAX_MOUNTS` stays `32u`, and the repository `limine.conf` keeps
`cmdline: m4` with sixteen `module_path` entries.

### M28 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 240 | `pcid.feature` | Requires support/enablement to equal `has_pcid && has_invpcid`, CR4.PCIDE to match, every online per-CPU block to agree, ring 0 to run on PCID 0 and the untagged kernel root, and at least one online CPU; reports the CPUID/CR4 state and CPU count |
| 241 | `pcid.alloc` | Allocates two distinct identifiers, checks active/allocation counters, releases one and verifies invalidation, repeats the release as a no-op, verifies reuse of the lowest freed identifier, and returns the active count to the starting value; the unsupported path verifies that every counter stays fixed |
| 242 | `pcid.cr3` | Checks `paging_user_cr3()` bit placement for arbitrary roots and identifiers, loads `m6test` as a process, requires an untagged `root` and a tagged `user_cr3`, verifies the allocator advanced exactly once when supported, and verifies destruction releases and invalidates exactly once |
| 243 | `pcid.transitions` | Runs `m6test` as ring 3, requires exit 0, matched increasing entry/return counters, a nonzero PCID under KVM, zero PCID under TCG, and balanced active/release/invalidation accounting after destruction |
| 244 | `pcid.invalidate` | Proves allocator reserve/invalid/release behavior, then changes a live supervisor leaf without flushing and observes the stale value; a full flush and an INVPCID type 1 (or PGE fallback) each discard a stale translation; the temporary PDPT/PD/PT and data frames are freed and the scratch PML4 slot is absent |
| 245 | `syscall.m28_table` | Pins `UAPI_SYSCALL_MAX == 71`, `UAPI_SYSCALL_M28_MAX == UAPI_SYSCALL_MAX`, and the M27/M26/M25 maxima; requires `syscall_count() == 71`; validates every number 1–71 and its nonempty name; reports `count=71 abi=71 pcid=...` |

### M27: kernel page-table isolation

M27 is the ninth Stage 11 portion for the recorded KPTI scope: ring 0 runs on
the complete kernel root, and ring 3 runs on a minimal process root.

- **One kernel root:** `paging_pml4_physical()` remains the only complete
  kernel address space. Scheduler, interrupt, syscall, and exception C code all
  run on it. `paging_init()` publishes it as `kernel_cr3` in every per-CPU
  block, with fixed offsets checked by `_Static_assert`.
- **Minimal user roots:** `paging_create_address_space()` allocates a fresh
  PML4 and builds only the lower-half user mappings plus a supervisor-only
  entry set: the page-aligned `.entry.text` page, the page-aligned IDT, one
  per-CPU metadata page holding the GDT, TSS, and transition fields, the three
  per-CPU IST stacks, and all 32 scheduler thread stacks. Each root gets
  private PML4, PDPT, and PD tables for the kernel half. Destruction walks and
  frees those private tables and never frees kernel leaf frames.
- **Entry:** every ISR stub and `isr_common` live in `.entry.text`. The
  assembly pushes the 15 GPRs, saves the interrupted CR3 in a slot directly
  below the C frame, switches to `kernel_cr3`, and only then calls
  `exception_dispatch()`. `syscall_entry` saves the user RSP, switches to the
  kernel stack and `kernel_cr3`, and increments the per-CPU entry counter.
  `usermode_enter()` and `usermode_resume()` publish and activate the process
  root at the last instruction before `iretq`.
- **Return:** `isr_common` reads the saved CR3, restores it, pops the GPRs, and
  executes `iretq`. `syscall_entry` restores the published `user_cr3` before
  returning to ring 3. Every user return increments the per-CPU return
  counter.
- **Scheduler policy:** `sched_schedule()` keeps CR3 on the kernel root,
  publishes the next thread's `user_cr3` for the return path, and installs the
  next TSS RSP0 and syscall stack while interrupts are disabled.
- **TLB policy:** HHDM 2 MiB mappings no longer set `PAGE_GLOBAL`, so a CR3
  write flushes direct-map translations; M27 itself added no PCID/ASID tagging
  and made no flush-cost claim (M28 adds the gated tagging path).
- **Checked user copies:** `vm_copy_from_process()` and
  `vm_copy_to_process()` resolve user PTEs in `process->root` and access leaf
  frames through the HHDM, so syscall copy helpers never need the user CR3.
- **Entry mapping set:** a user root carries 234 supervisor pages: one entry
  page, one IDT page, eight per-CPU metadata pages, eight CPUs × three IST
  stacks × four pages, and 32 scheduler stacks × four pages. This is the set
  required before entry assembly can switch CR3, not a claim that it is the
  minimum possible set.
- **Gates and limits:** six tests (234–239) cover the entry layout, user-root
  construction, supervisor isolation, real ring-3 transitions, non-global HHDM
  mappings, and the unchanged 71-call ABI. M27 keeps one global kernel root;
  it did not add PCID/ASID tagging (M28 does, behind the dual-feature gate),
  per-process kernel-half randomization or a trampoline alias, a measured
  TLB-flush cost, or microarchitectural side-channel proofs. The supervisor
  entry pages remain mapped in every user root by design.

M27 adds no Limine module, no user program, and no syscall. The ABI stays at
71 calls, `VFS_MAX_MOUNTS` stays `32u`, and the repository `limine.conf` keeps
`cmdline: m4` with sixteen `module_path` entries.

### M27 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 234 | `kpti.layout` | Requires `.entry.text` to start at `__text_start`, be page-aligned, end page-aligned inside `.text`, and hold all 256 ISR stubs plus `syscall_entry`, `usermode_enter`, and `usermode_resume`; requires a 4 KiB-aligned one-page IDT; requires the current CR3 and every online CPU's `kernel_cr3` to equal `paging_pml4_physical()`; reports the entry range, page count, IDT, handler count, and kernel root |
| 235 | `kpti.user_root` | Creates a fresh root and requires it to differ from the kernel root; requires created/supervisor counters to advance; checks supervisor RX entry text, supervisor RO/NX IDT, supervisor RW/NX metadata with the expected physical page, and supervisor RW/NX IST and scheduler stacks; maps a user RW/NX leaf and verifies it; requires the root's kernel-half upper table to differ from the kernel root's; destroys the root and leaf and requires the destroyed counter to advance; reports `supervisor_pages=234 user_pages=0 private_tables=1` |
| 236 | `kpti.isolation` | Creates a root and requires kernel text past the entry page, rodata, data, BSS, `kmain`, a live test function, the HHDM base, and HHDM+2 MiB to be absent; walks the entry page and IDT and requires PRESENT with U/S clear at all four levels; requires the kernel root to retain the entry page and a supervisor huge HHDM mapping; destroys the root; reports the isolation summary |
| 237 | `kpti.transitions` | Loads Limine module 1 (`/boot/m6test.elf`) as a new process, starts it, waits up to 30 seconds, and requires exit status 0; requires root creation, user entries, and user returns to advance, at least two entries, and entries and returns to remain equal after destruction; reports transitions and root counts |
| 238 | `kpti.hhdm` | Requires the HHDM base, base+2 MiB, and the last 2 MiB below 4 GiB to be PRESENT 2 MiB huge RW/NX leaves with GLOBAL clear in the kernel root; requires the same addresses to be absent from a fresh user root; reports the entry count, offset, and absence flag |
| 239 | `syscall.m27_table` | Pins `UAPI_SYSCALL_MAX == 71`, `UAPI_SYSCALL_M27_MAX == UAPI_SYSCALL_MAX`, `UAPI_SYSCALL_M26_MAX == UAPI_SYSCALL_MAX`, and `UAPI_SYSCALL_M25_MAX == UAPI_SYSCALL_MAX`; requires `syscall_count() == 71`; validates every number 1–71 and its nonempty name; requires `audit_stream` to resolve exactly; reports `count=71 abi=71 kpti=1` |

### M26: kernel-image KASLR through a relocated PIE

M26 is the eighth Stage 11 portion for the recorded KASLR scope: the kernel is
no longer a fixed-address executable.

- **Base-0 PIE layout:** the kernel builds with `-fPIE -mcmodel=small` and links
  `-static -pie` against `kernel/linker.lds`, which starts the image at `. = 0`.
  The script emits a `PT_DYNAMIC` program header, places `.dynamic` before
  `.data`, and folds `.got` inputs into `.data`. The self-test ELF is `ET_DYN`
  with entry offset `0x8dc70`, 2,781 `R_X86_64_RELATIVE` entries, `DF_1_PIE`,
  and no `PT_INTERP`; the release ELF has 2,398 relative entries and entry
  offset `0x4d9c0`.
- **Limine relocation and KASLR:** `limine.conf` adds `kaslr: yes`. Limine
  chooses a page-aligned randomized base in the topmost 2 GiB
  (`[0xffffffff80000000, 2^64)`), loads the segments there, and applies the
  `.rela.dyn` relative relocations before entering `_start`. The boot line
  records both addresses:
  `boot: relocatable PIE link_base=0x0 runtime_base=0x...`.
  Limine also randomizes the HHDM offset by default when KASLR is active, so
  the kernel reads the actual offset from the boot response instead of assuming
  a fixed value across boots.
- **Entry and symbol rebasing:** entry assembly reaches the boot stack with
  `lea rsp, [rel kernel_stack_top]`, and the relocated IDT/GDT/TSS and ISR stub
  table follow the image. The generated `.ksymtab` keeps link-time addresses;
  `symbols_init()` derives the runtime bias from the relocated
  `__kernel_start` and applies it during lookup, so panic traces and the
  symbol test report runtime addresses.
- **KASLR-aware module arena:** the eight 4 MiB module slots remain in a static
  arena, but its base is no longer a fixed constant. The loader anchors the
  arena 512 MiB above the kernel image; when adding the 32 MiB arena and the
  guard would wrap the unsigned 64-bit address space, it anchors 512 MiB below
  the image instead. Either direction keeps module PC-relative relocations
  against kernel exports within signed 32-bit reach. Slot numbering, per-slot
  guard pages, per-section W^X mappings, and signature enforcement are
  unchanged.
- **KASLR-sensitive probes:** the M1 deliberate page-fault probe, the M2
  unmapped-frame probe, and the M12 guarded-fault target moved from the old
  fixed `0xffffffffc0000000`/`0xffffffffdead0000` addresses to
  `0xffffffff7ffff000`, which is always below the randomized image. Their
  assertions and the other early tests are unchanged.
- **Gates and limits:** `tools/check-kaslr.py` verifies the dynamic-relocation
  contract, and `tools/check-kaslr-logs.py` requires distinct runtime bases
  across the four committed matrix logs while validating each module arena
  against the plus-or-minus anchor. M26 randomizes the kernel image only: it
  makes no entropy or minimum-slide claim, and it does not randomize physical
  addresses, the HHDM offset as a separately proven property, userland
  `ET_EXEC` addresses, stacks/heaps/mmap, or individual module slots.

M26 adds no Limine module, no user program, and no syscall. The ABI stays at 71
calls, `VFS_MAX_MOUNTS` stays `32u`, and the repository `limine.conf` keeps
`cmdline: m4` with sixteen `module_path` entries and adds `kaslr: yes`. The
copied-module arena is exactly full at 446,096 bytes. `m12sample` is 32 bytes
larger because it is compiled as PIE; the other four M12 payloads are
byte-identical to M25. The M25 unsigned/tampered gate ISOs are retained
unchanged rather than rebuilt.

### M26 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 228 | `kaslr.base` | Requires `__kernel_start` to be nonzero, page-aligned, at or above `0xffffffff80000000`, equal to `boot_kernel_virtual_base()`, and to contain `_start` and `.text`; requires a nonzero page-aligned physical base; reports `virtual`, `physical`, image `size`, and `entry_off` |
| 229 | `kaslr.relocation` | Requires the `isr_stub_table` to live in `.rodata`; for all 256 vectors, its entry must be a runtime address inside `.text` at or above the random base and must equal the offset installed in the matching IDT entry; reports the first and last relocated handlers |
| 230 | `kaslr.symbols` | Requires at least 1,000 symbols; `symbols_lookup()` must resolve runtime `kmain`, `kmain+3` with offset 3, runtime `__kernel_start`, and runtime `_start` with the expected names and addresses; reports `symbols=2249 base=0x... kmain=0x...` |
| 231 | `kaslr.module_region` | Loads `m12sample` through the signature-enforcing self-test entry; requires the arena to equal the kernel plus 512 MiB, or minus 512 MiB when the upper anchor would wrap; the base is page-aligned, the span is at most one 4 MiB slot, the distance is under 2 GiB, the arena does not overlap the image, text is RX, data is RW/NX, and unload succeeds; reports `region`, `base`, `kernel`, `delta`, and `pages=6` |
| 232 | `kaslr.hhdm` | Requires a nonzero 2 MiB-aligned HHDM offset below the kernel with the kernel at least 4 GiB above it; when the physical image is below 4 GiB, requires the HHDM mirror to be present, writable, NX, supervisor-only, and byte-identical for the first 64 bytes; reports `offset`, `kernel_physical`, and `mirror=1` |
| 233 | `syscall.m26_table` | Pins `UAPI_SYSCALL_MAX == 71`, `UAPI_SYSCALL_M26_MAX == UAPI_SYSCALL_MAX`, and `UAPI_SYSCALL_M25_MAX == UAPI_SYSCALL_MAX`; requires `syscall_count() == 71`; validates every number 1–71 and its nonempty name; requires `audit_stream` to resolve exactly; reports `count=71 abi=71 kaslr=1` |

### M25: mandatory RSA-2048/SHA-256 module signatures

M25 is the seventh Stage 11 portion and delivers the module-signature item
that M19 through M24 deferred:

- **Trailer and algorithm:** every ET_REL module is linked with `ld -r` and
  then receives a 320-byte trailer appended after the complete ELF file. The
  trailer is `"KMODSIG1"`, version 1, algorithm 1 (RSA-2048 PKCS#1 v1.5 +
  SHA-256), key id 1, zero reserved, an eight-byte payload length, a 32-byte
  SHA-256 digest, and a 256-byte RSA signature. `signed_size` must equal the
  file length minus 320. The struct is packed and statically asserted to the
  trailer size.
- **Public-key-only verification:** the kernel embeds the 256-byte modulus
  and fingerprint
  `f79e1d4f438de3644c8631c582b3b3ae3496f309b1de5db5b46e103257aa81f5`
  and uses public exponent 65537. `kernel/crypto/rsa.c` performs bit-serial
  2048-bit limb exponentiation and strict PKCS#1 v1.5 DigestInfo/padding
  checks; `kernel/crypto/sha256.c` provides one-shot and streaming SHA-256.
  The kernel never performs a private-key operation and does not contain the
  private exponent.
- **Mandatory enforcement:** `kmod_load()` and `kmod_load_boot()` both pass
  `enforce_signature = true` to `kmod_load_internal()`. The order is lockdown,
  signature verification, ELF parse/metadata validation, mapping, relocation,
  and init. An absent trailer or bad magic returns `-EACCES` with `module is
  not signed`; a bad version/algorithm/key id/reserved/size returns `-EINVAL`
  with `module signature header is invalid`; a payload or digest mismatch
  returns `-EACCES` with `module signature digest mismatch`; a bad RSA
  signature or padding returns `-EACCES` with `module signature verification
  failed`. There is no off switch in release code. Failures increment
  `failures` and `signature_failures` and emit audit type 32 with the status,
  image size, and key id; successes increment `signatures_verified`.
- **Test-only loader split:** M12's mutation tests still need to load images
  whose `.kmod_info` bytes they deliberately rewrite, so they use the
  `CONFIG_SELFTEST`-only `kmod_load_selftest_unchecked()` entry. M25's
  enforcement tests never use it. They use `kmod_load_selftest_verified()`,
  which skips the M19 lockdown (now at `CONFIDENTIALITY`) but still enforces
  the real signature path; `kmod_load_boot_selftest()`, used by the M24 module
  canary, also skips lockdown but enforces signatures. Release builds compile
  none of the self-test entries.
- **Signing flow:** the Makefile signs each module immediately after `ld -r`
  with `tools/sign-module.py`. The signer is deterministic: it strips any old
  trailer, hashes the payload, builds the PKCS#1 v1.5 encoding, and appends
  the 320-byte trailer. The payload hashes are byte-for-byte identical to M24,
  so only the file length and trailer changed; all five signed modules are
  exactly 320 bytes larger. The committed `certs/m25-test-key.json` contains
  the private exponent solely so the fixtures are reproducible; it is a
  mechanism test key, not a production trust anchor.
- **Tests and gates:** five tests (223–227) cover SHA-256 vectors, RSA/PKCS#1
  known-answer and mutation checks, full trailer verification for all five boot
  modules, mandatory loader enforcement with counters and audit, and the
  unchanged 71-call ABI. Dedicated release gates boot an otherwise unchanged
  release ISO with only `/boot/m12sample.elf` replaced by an unsigned or
  tampered copy; both deny the module before mapping and still reach the idle
  banner. The release double boot loads the signed sample and reports
  `signatures_verified=1 signature_failures=0` on both boots.

M25 adds no Limine module, no new user program, and no syscall. The ABI stays
at 71 calls, `VFS_MAX_MOUNTS` stays `32u`, and the repository `limine.conf`
keeps `cmdline: m4` with sixteen `module_path` entries. The copied-module arena
grows from 444,464 to 446,064 bytes, exactly five trailers. The dedicated
boot-lockdown gate still uses a generated 1,143-byte alternate configuration
retained as `docs/evidence/stage1/m25-limine-lockdown.conf`; lockdown remains
an earlier, independent gate. Key provisioning, rotation, revocation, multiple
keys, secure boot, signed initramfs/userland, and alternate algorithms remain
deferred.

### M25 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 223 | `crypto.sha256` | Hashes the empty string, `"abc"`, the 56-byte NIST long message, and one million `a` bytes (1,000 streaming updates of 1,000 bytes each); verifies three one-byte streaming updates equal the one-shot `"abc"` digest; requires all five standard digests; reports `empty=1 abc=1 long=1 million-a=1 streaming=1` |
| 224 | `crypto.rsa` | Requires a 256-byte modulus, a 32-byte fingerprint with the expected value, and key id 1; hashes the modulus and requires the fixed fingerprint; verifies a fixed PKCS#1 v1.5 SHA-256 known-answer signature; rejects a mutated digest, a mutated signature byte, an all-zero signature, and the modulus used as a signature; reports `key=1` |
| 225 | `module.signature` | Requires `/boot/m12sample.elf` in the boot snapshot and its 320-byte trailer; verifies the trailer digest equals the recomputed payload hash; verifies all five M12 modules with key id 1; on a heap copy, checks payload tamper, trailer-digest tamper, signature-byte tamper, version/algorithm/key-id/reserved/size mutations, magic mutation, and truncation; reports `modules=5 key=1 trailer=320` |
| 226 | `module.enforce` | Loads the valid image through `kmod_load_selftest_verified()` and the valid boot image through `kmod_load_boot_selftest()`, unloading each; requires `-EACCES`/`-EINVAL` for unsigned, payload-tampered, malformed-header, and bad-signature images with the exact diagnostics; requires the loaded count unchanged, `signatures_verified` +2, `signature_failures` +4, and matching audit type 32 records; reports the cumulative `verified=15 rejected=4` |
| 227 | `syscall.m25_table` | Pins `UAPI_SYSCALL_MAX == 71`, `UAPI_SYSCALL_M25_MAX == UAPI_SYSCALL_MAX`, and `UAPI_SYSCALL_M24_MAX == UAPI_SYSCALL_MAX`; requires `syscall_count() == 71`, the 320-byte trailer, version 1, algorithm 1, and key id 1; validates every number 1–71 and its nonempty name; requires `audit_stream` to resolve exactly; reports `count=71 abi=71 signatures=mandatory` |

### M24: TLS per-CPU/per-task, userland, and module stack canaries

M24 is the sixth Stage 11 portion and extends the M23 compiler-canary scope
from one global guard to per-CPU and per-task TLS guards, userland
instrumentation, and an exercised module canary:

- **Compiler policy:** kernel and module objects now build with
  `-fstack-protector-strong -mstack-protector-guard=tls
  -mstack-protector-guard-reg=fs`; the compiler reads and verifies
  `%fs:0x28`. The missing `-mstack-protector-guard-reg=fs` initially made GCC
  default to `%gs:0x28`, which triple-faulted early boot; the explicit register
  and TLS model fixed it. `kmain` is `KERNEL_NO_STACK_PROTECTOR` because the
  guard is installed by its first statement.
- **Per-CPU guards:** every possible CPU has a 64-bit boot `stack_guard` in
  `struct percpu`. `stack_protector_init()` seeds the BSP guard before serial
  output; `stack_protector_rebind_bsp()` runs after `boot_snapshot()` assigns
  the BSP index and rebinds `MSR_IA32_FS_BASE` to the per-CPU slot. AP entry
  assembly installs `fs_base` from `struct ap_bootstrap`, and `gdt_load`
  preserves and restores `MSR_IA32_FS_BASE` because long-mode segment reloads
  clear the base.
- **Per-task guards:** each scheduler thread owns a `canary`. The scheduler
  calls `stack_protector_bind_guard(&next->canary)` immediately before
  `context_switch()`, so `%fs:0x28` names the incoming thread's guard for its
  entire run. The two worker canaries are distinct and nonzero.
- **Failure path:** `__stack_chk_fail` is an assembly tail jump to
  `stack_protector_fail()`, so the captured return address is the real
  instrumented caller rather than a `__stack_chk_fail` frame. The panic detail
  includes the return address, the atomic failure count, and a lock-free
  `module=<name>` field when `kmod_name_for_address()` attributes the address
  to a loaded module. The ownership range is inclusive of `text_end` because a
  noreturn failure stub can be the final text instruction.
- **Legacy compatibility:** the global `__stack_chk_guard` remains defined,
  and the seven-symbol kernel export table (five `kmod_*` plus
  `__stack_chk_guard`/`__stack_chk_fail`) remains for older global-guard
  modules. `m12sample` now exports ten functions and has 25 relocations.
- **Userland instrumentation:** user programs build with
  `-fstack-protector-strong` against a global guard at fixed user VA
  `0x600000`. The loader seeds a per-process canary into that page, protects
  it read-only, and verifies the mapping; forked children inherit the parent
  canary, and only a fresh load receives a new one. Userland
  `__stack_chk_fail` exits with status `0x5a`. `m20test.elf` forks a
  deliberate overflow child and the parent verifies the status.
- **Module exercise:** `m12sample` adds `kmod_stack_probe`,
  `kmod_stack_guard`, and `kmod_canary_overflow`. The self-test scans module
  text for both GCC TLS forms, calls the probes, and triggers the module
  overflow only in the dedicated module-canary build. Because M19 leaves
  lockdown at `CONFIDENTIALITY`, the self-test uses the selftest-only
  `kmod_load_boot_selftest()` entry, which bypasses the lockdown check inside
  `kmod_load_internal()`; normal `kmod_load_boot()` still enforces lockdown and
  the M19 gate remains valid.
- **Diagnostics and tests:** the startup report adds
  `stack: guards tls=fs:0x28 per-cpu=4 per-thread=1 active=yes`. Five tests
  (218–222) cover per-CPU guards/FS base, distinct per-task canaries and
  scheduler binding, module instrumentation and ownership, the unchanged
  71-call ABI plus user guard constants, and the ring-3 overflow program. The
  panic, kernel-canary, and module-canary builds are separate
  `PANIC_TEST=1` variants and are accepted only by the harness `panic`,
  `canary`, and `canary-module` expectations.

M24 adds no Limine module, no new user program, and no syscall. The ABI stays
at 71 calls, `VFS_MAX_MOUNTS` stays `32u`, and the repository `limine.conf`
keeps `cmdline: m4` with sixteen `module_path` entries. The copied-module arena
is still exactly full (`copied=16 capacity=16`). The dedicated boot-lockdown
gate uses a generated 1,143-byte alternate configuration retained as
`docs/evidence/stage1/m24-limine-lockdown.conf`. Userland per-thread
canaries, userland canary rotation, and a user TLS ABI remain deferred; M30
adds kernel TLS rotation only, and forked children still share the parent
canary by design.

### M24 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 218 | `stack.percpu` | Requires the protector to be ready, a CPU count of 1–`KERNEL_MAX_CPUS`, and a nonzero low-byte-zero guard in every present CPU's `struct percpu`; verifies each FS base is `&state->stack_guard - 0x28` and each CPU is online; dispatches a callback to every CPU that reads `MSR_IA32_FS_BASE` and `%fs:0x28`, requires agreement, and publishes a release-store sample; requires all samples, BSP guard equality with `__stack_chk_guard`, and current guard equality with `sched_current_canary()`; reports `cpus=4 bsp=0 legacy-guard=matches` |
| 219 | `stack.task` | Creates two workers pinned to the current CPU; each reads `%fs:0x28`, its scheduler canary, and its FS base and requires all three agree; requires both guards nonzero, low-byte zero, and distinct; waits, releases, and reports `distinct=1 bound=1 active=0x...` |
| 220 | `stack.module` | Ensures `m12sample` is loaded via `kmod_load_boot_selftest()` if needed; requires a nonzero text range, `kmod_name_for_address(text_start)` and `(text_end)` both equal `m12sample`, and no owner one page past `text_end`; scans module text for `mov %fs:0x28` and `sub %fs:0x28` forms; calls `kmod_stack_probe(0x1122334455667788)` and checks the two-round result; requires `kmod_stack_guard()` to equal the current guard with a zero low byte; unloads the module; reports `module=m12sample match=1 fs-instrumented=1` |
| 221 | `syscall.m24_table` | Pins `UAPI_SYSCALL_MAX == 71`, `UAPI_SYSCALL_M24_MAX == UAPI_SYSCALL_MAX`, and `UAPI_SYSCALL_M22_MAX == UAPI_SYSCALL_MAX`; requires `syscall_count() == 71`, user guard address `0x600000`, and failure status `0x5a`; validates every number 1–71 and its nonempty name; requires `audit_stream` to resolve exactly; reports `count=71 abi=71` |
| 222 | `user.m24_program` | Requires Limine module 15 to be `/boot/m20test.elf`, loads it at `/m20test`, and requires a nonzero low-byte-zero process canary; finds the `0x600000` guard VMA with `UAPI_PROT_READ` and reads it back with `vm_copy_from_process()` to confirm the process canary; starts the process and waits up to 30 seconds; requires exit 0 and fork/exit counter advancement of at least 2/3, proving the privilege-probe and deliberate canary-overflow children ran; reports `pid=30 exit=0 guard=seeded forks=2 exits=3` |

### M23: compiler stack canaries

M23 is the fifth Stage 11 portion for the recorded compiler stack-canary
scope. It replaces the previous `-fno-stack-protector` policy with:

- **Compiler instrumentation:** kernel and module objects build with
  `-fstack-protector-strong -mstack-protector-guard=global
  -mstack-protector-guard-symbol=__stack_chk_guard`. The compiler instruments
  functions with qualifying local stack objects and emits a check against the
  named global before returning. Assembly entry stubs, functions without
  qualifying locals, and helpers marked `KERNEL_NO_STACK_PROTECTOR` are not
  instrumented.
- **Global guard:** `kernel/stack_protector.c` defines the real
  `uintptr_t __stack_chk_guard`. `stack_protector_init()` runs as the first
  statement of `kmain()`, before serial output and every other subsystem. It
  is one-shot, uses up to ten RDRAND samples when CPUID advertises the
  instruction, falls back to a TSC/stack-address/guard-address mix otherwise,
  finalizes with a splitmix64-style mix, clears the low byte, substitutes a
  fixed nonzero value if the result is zero, and publishes the guard with a
  release store. It is never rotated.
- **Fail-closed corruption path:** a mismatch calls `__stack_chk_fail`, which
  increments an atomic failure counter, captures the failure-path return
  address (the call site inside `__stack_chk_fail`), and calls
  `stack_protector_fail()`/`kpanic` with
  `stack canary corrupted (return=... failures=...)`. There is no recovery,
  task kill, logging-only mode, or retry.
- **Module exports:** `kernel_exports[]` now publishes `__stack_chk_guard` and
  `__stack_chk_fail` at version 1 in addition to the five `kmod_*` symbols, so
  an instrumented ET_REL module can resolve both. The loader reports
  `exports=7`; the arena remains exactly full at `copied=16 capacity=16`.
- **Diagnostics and tests:** `stack_protector_report()` prints
  `stack: canary armed source=rdrand low-byte=zero failures=0` after the build
  banner. Two tests (216–217) verify the global guard and check function, and
  scan the safe probe's machine code for a direct `call rel32` to
  `__stack_chk_fail`. A separate `PANIC_TEST=1 CANARY_TEST=1` build adds the
  deliberate 40-byte overflow into a 32-byte array and is accepted only by the
  harness `canary` expectation; no boot command-line token is added.

M23 adds no Limine module, no new user program, and no syscall. The ABI stays
at 71 calls, `VFS_MAX_MOUNTS` stays `32u`, and the repository `limine.conf`
keeps `cmdline: m4` with sixteen `module_path` entries. The dedicated
boot-lockdown gate uses a generated 1,143-byte alternate configuration
retained as `docs/evidence/stage1/m23-limine-lockdown.conf`. The sample module
ELFs are unchanged and contain no canary relocation; the exports establish
resolvability, not a module canary failure.

### M23 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 216 | `stack.canary` | Requires the guard to be ready, nonzero, and low-byte zero; the getter and the global symbol agree; `stack_protector_check()` accepts the live value and rejects `value ^ 1`; the failure count is zero and the source is exactly `rdrand` or `tsc`; a second init leaves the guard unchanged; the instrumented 32-byte probe with count 32 returns `0xb4` and leaves the guard and failure count unchanged |
| 217 | `stack.instrumentation` | Requires the safe probe and `__stack_chk_fail` addresses to be nonzero and distinct; scans the first 256 bytes of the probe for a direct `call rel32` targeting `__stack_chk_fail`, proving the compiler emitted the check in that function; calls the probe again and requires the expected result with the guard and failure count unchanged |

### M15: per-CPU tracing

M15 delivers the tracing milestone and completes Stage 8:

- **ABI and API:** `uapi/trace.h` defines the record, six categories, event
  identifiers, statistics block, control commands, and the 64-record capacity /
  eight-CPU / 256-record read limits. `include/kernel/trace.h` exposes the
  kernel API, and `kernel/trace.c` implements it.
- **Rings and ordering:** each CPU owns a 64-record overwrite ring. Sequence
  numbers are global and monotonic across CPUs. A snapshot copies each CPU's
  retained records in CPU order, oldest first.
- **Timestamps and locking:** every record carries a TSC timestamp. One global
  spinlock serializes all public operations and is taken with interrupts saved
  and disabled; the disabled fast path is an acquire load before touching the
  lock.
- **Default policy:** tracing starts disabled. `trace_init()` force-records one
  BOOT_READY marker with the TSC frequency and ring capacity so the facility is
  self-describing even when disabled.
- **Statistics and clear:** the stats block reports events, overwrites, reads,
  clears, TSC frequency, six category counts, per-CPU event/ring counts, enable
  state, initialization, CPU count, and ring capacity. Clear resets the rings
  and counters, then increments `clears`; it does not change the enable state.
- **Tracepoints:** scheduler switch/slice/preempt/yield, external and sampled
  timer IRQs, syscall call/unknown, module load/unload, and user
  start/exit/fault. Timer interrupts are sampled every 16th vector-0x40 entry;
  external IRQs are recorded individually.
- **Syscalls:** `tracectl(command, argument)` (55) implements
  ENABLE/DISABLE/CLEAR/STATS, with `-EINVAL` for unknown commands and `-EFAULT`
  for bad stats pointers. `traceread(records, capacity)` (56) copies the
  retained rings and returns the record count; capacity 0 returns 0 and bad
  buffers return `-EFAULT`. `UAPI_SYSCALL_MAX` is 56, while the M13 and M14
  maximums remain frozen at 52 and 54.
- **Userspace and boot integration:** `user/m15test.c` is the seventh separate
  ring-3 program and the thirteenth Limine module. Module capacity rises from
  12 to 16 to hold it. The release banner reports
  `tracing ready, idling`, and the release path prints the final trace report
  with `enabled=0` and only the boot marker.
- **Tests:** ten M15 tests (numbers 163–172) cover the core, overwrite ring,
  controls, scheduler/IRQ/syscall/module tracepoints, overhead, the ABI, and
  the ring-3 program.

The tracing code adds no user or module object to `kernel.elf`. `limine.conf`
keeps the frozen M2 command line `cmdline: m4`.

### M15 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 163 | `trace.core` | Initialized/disabled state, stats getters with NULL rejection, ring capacity 64, CPU count, TSC frequency, every category/event name, unknown names, NULL snapshot, and the retained boot-ready marker |
| 164 | `trace.ring` | 80 injected records retain 64 with at least 16 overwritten, retained `arg0` spans 16–79, sequence numbers increase strictly, and the per-CPU count equals capacity |
| 165 | `trace.control` | Disabled recording is a no-op, enable/disable state agrees with stats, clear resets events/overwrites/reads/counters and advances clears, and bounded snapshots copy only the prefix |
| 166 | `trace.sched` | Two nice-0 AP workers for 300 ms produce switch, slice, preempt, and yield records |
| 167 | `trace.irq` | A vector `0xEF` self-IPI and 450 ms of timer activity produce external and sampled-timer records |
| 168 | `trace.syscall` | GETPID and an invalid call above the ABI maximum produce CALL(3) and UNKNOWN(57) records and advance the counters by 2/1 |
| 169 | `trace.kmod` | Loading and unloading `/boot/m12sample.elf` with tracing enabled produces KMOD LOAD and UNLOAD records |
| 170 | `trace.overhead` | 20,000 disabled and 20,000 enabled records retain the expected window and stay below 100,000 ns/event |
| 171 | `syscall.m15_table` | Frozen M13/M14 maximums 52/54, live maximum 56, contiguous table, both names, call 57 invalid and `-ENOSYS`, and exact counter increments |
| 172 | `user.m15_program` | Module 12 `/boot/m15test.elf` loads at `/m15test`, runs as pid 12, exercises controls/reads/overwrite/fork tracing, exits 0, and advances the tracectl/traceread counters |
