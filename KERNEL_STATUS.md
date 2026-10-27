# Kernel Status

**Stage 1 / milestone M2: COMPLETE**
**Next: Stage 2 (ACPI, APIC, SMP, timers, scheduler): PLANNED**

Last verified: 2026-10-27 (Asia/Kolkata); the M2 evidence builds are stamped
2026-10-27 in UTC.

This is a living status document. A feature is listed as **complete** only
when it is implemented in this tree and has executable evidence. A successful
compile, a code review, or a roadmap entry is never sufficient. Items that are
implemented only in part, or tested only in a narrower configuration, are
listed under [Partial / limited](#partial--limited). Stage 2–11 are plans, not
implemented features.

## Current snapshot

| Item | Value |
| --- | --- |
| Architecture | x86-64, 4-level paging; bootstrap processor only |
| Bootloader | Limine 12.9.4, Limine boot protocol base revision 6 |
| Firmware | x86 BIOS and UEFI64 |
| CPU mode | Long mode, ring 0 only, interrupts disabled |
| Physical memory | 4 GiB allocator window, 4 KiB frames, 128 KiB used + 128 KiB allocated bitmaps |
| Page tables | Kernel-owned PML4; HHDM `0..4 GiB` as 2 MiB RW/NX pages; W^X kernel image |
| Heap and slab | 8 MiB first-fit heap at `0xffffc00000000000`; page-backed slab caches |
| Self-test build | `m2-dev`, `2026-10-27T09:22:32Z` |
| Self-test kernel | `build/selftest/kernel.elf`, 881,216 bytes |
| Self-test ISO | `build/selftest/kernel.iso`, 5,197,824 bytes |
| Panic-test build | `m2-dev`, `2026-10-27T09:22:58Z` |
| Panic-test kernel | `build/panic-test/kernel.elf`, 881,360 bytes |
| Panic-test ISO | `build/panic-test/kernel.iso`, 5,197,824 bytes |
| Release/idle build | `m2-dev`, `2026-10-27T09:23:16Z` |
| Release/idle kernel | `build/release/kernel.elf`, 740,584 bytes |
| Release/idle ISO | `build/release/kernel.iso`, 5,056,512 bytes |
| In-kernel tests | 47 (13 M0 + 15 M1 + 19 M2) |
| Runtime symbols | 575 in self-test/panic builds; 511 in release builds |

The self-test ELF and ISO hashes for the recorded matrix are:

```text
ELF  a5e153c515bf8a86fc116a170c77aff9817033835d9895a0a832d876e89a4418
ISO  8c720ce956963e901f81f1874e6cf5c3d6b2f957ca81e342c3b378970832c72c
```

The recorded deliberate panic build is
`eb0984b288d52724056f3d50cacc74478e6ce8c0b813f1a0841dfb771b83aac9`
(ELF) and `ad1e0d5d6d8e5b477de04e5c919590ef0a0c8c9196e4230a2ca146b452ac55e1`
(ISO). The release/idle build is
`afdb34efe3dac73ae02aa3260061e2a58cb7b5bbbb7acfa6a87d52ee2229859f`
(ELF) and `b1f43f3a58782c87faa6f1d3e0762e80de390ac36b34ee34a6d8d5d849d68416`
(ISO). See [`docs/evidence/stage1/m2-environment.txt`](docs/evidence/stage1/m2-environment.txt)
for sizes, section layout, log hashes, toolchain details, and the full capture
procedure.

`make` regenerates `build_info.o` and relinks on every invocation, so these
hashes identify the recorded snapshot, not every future build. The four
positive matrix logs were produced from one frozen self-test build; no `make`
was run between those boots and the hash capture.

## Verification matrix

The harness trusts only QEMU exit status **and** a kernel log marker. For a
normal run it requires exit 33 and `[TEST] exit: PASS`; for a panic run it
requires exit 35 and the structured panic markers.

| Firmware | Acceleration | Result | Evidence |
| --- | --- | --- | --- |
| BIOS | QEMU TCG | **PASS**, 47/47 | [`m2-bios-tcg.log`](docs/evidence/stage1/m2-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 47/47 | [`m2-uefi-tcg.log`](docs/evidence/stage1/m2-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 47/47 | [`m2-bios-kvm.log`](docs/evidence/stage1/m2-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 47/47 | [`m2-uefi-kvm.log`](docs/evidence/stage1/m2-uefi-kvm.log) |
| BIOS | QEMU TCG | **PANIC PASS**, deliberate `#PF`, exit 35 | [`m2-panic-bios-tcg.log`](docs/evidence/stage1/m2-panic-bios-tcg.log) |
| BIOS | QEMU TCG | **IDLE**, release build, timeout 124 expected | [`m2-release-idle.log`](docs/evidence/stage1/m2-release-idle.log) |

All four normal logs contain `M2 build m2-dev (2026-10-27T09:22:32Z)` and
`[TEST] summary: 47 passed, 0 failed`. The UEFI logs prefix the banner with
ANSI positioning escapes from Limine/OVMF, but the build marker and summary are
present. The supplementary framebuffer image is
[`m2-framebuffer.png`](docs/evidence/stage1/m2-framebuffer.png), captured from
the release build at 1280×800 through QEMU's QMP `screendump` command. The
framebuffer gate itself is satisfied independently by the in-kernel
`fb.pixels` and `fb.console` readback tests.

The M1 evidence remains unchanged and still records 28/28 in all four
configurations from build `m1-dev (2026-10-26T18:57:29Z)`; see
[`docs/evidence/stage1/README.md`](docs/evidence/stage1/README.md). M0 remains
13/13 in its original logs. Neither historical matrix is rewritten by M2.

### M2 gate

| Gate item | Result | Evidence |
| --- | --- | --- |
| Allocator invariants under stress | **PASS** | `pmm.stats`, `pmm.alloc`, `pmm.contiguous`, `pmm.stress` (256 frames), `pmm.exhaustion`; deltas and statistics restored exactly |
| Heap/slab invariants under stress | **PASS** | `heap.basic`, `heap.aligned`, `heap.stress` (128 blocks), `heap.exhaustion`, `slab.basic`, `slab.grow` (80 objects); validation after each phase |
| Page-table permission tests | **PASS** | `paging.wx` (text RX, rodata R/NX, data/BSS RW/NX, supervisor), `paging.readonly`, `paging.nx`, `paging.map`, `paging.layout` |
| Provable guard-page fault | **PASS** | `paging.guards`; real writes to the unmapped stack guard and heap low/high guards produce not-present `#PF` records |
| Bootloader-memory reclamation without use-after-free | **PASS** | `pmm.reclaim` checks the snapshot copies after reclaim and writes/reads the first reclaimed frame through the HHDM; all 47 tests run after reclamation |
| Release build reaches idle | **PASS** | [`m2-release-idle.log`](docs/evidence/stage1/m2-release-idle.log); `M2 boot complete; no work is queued, idling`, expected timeout 124 |
| Real page-fault evidence | **PASS** | probe records for read-only (`error=0x3`), NX (`error=0x11`), and guard/unmapped (`error=0x2`) faults; no synthetic pass markers |

The reclaim test is deliberate about ordering: `pmm_reclaim_bootloader()` runs
before `kernel_selftests_run()`, so every M2 test executes with the bootloader
ranges already released. The test then reads `boot_memmap()`,
`boot_framebuffer()`, and `boot_cmdline()` again, proving those accessors
resolve to kernel copies rather than reclaimed Limine memory.

### M1 gate (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Real `int3` handler | **PASS** | `exc.breakpoint`; real IDT entry and `int3` instruction |
| Real `#UD` handler | **PASS** | `exc.invalid_opcode`; real `ud2` |
| Real `#GP` handler | **PASS** | `exc.general_protection`; real `mov ds, 0x28` fault, error code `0x28` |
| Real `#PF` handler and decode | **PASS** | `exc.page_fault`, `exc.page_fault_decode`; CR2 `0xffffffffc0000000` |
| Structured diagnostics | **PASS** | `[EXC]` probe reports and fatal panic report |
| Deliberate page-fault panic report | **PASS** | `m1-panic-bios-tcg.log`, QEMU exit 35 |
| Usable panic stack trace | **PASS** | trace resolves `panic_fault_leaf`, `m1_panic_injection`, `kernel_selftests_run`, `kmain`, `_start.hang` |
| Framebuffer output verified | **PASS** | `fb.pixels`, `fb.console`, plus 1280×800 screenshot |

The deliberate fault is a genuine unmapped read at
`0xffffffffc0000000`. The `PANIC_TEST=1` build prints
`[TEST] panic.injection ... ARMED (deliberate page fault)` and then lets the
real handler run. There is no synthetic panic text standing in for a fault.

## Implemented and tested

### M0: boot foundation

M0 remains complete and its original logs are retained unchanged. It provides:

- A high-half ELF loaded by Limine 12.9.4 under both BIOS and UEFI64, with
  base revision 6 and 4-level paging.
- A kernel-owned 64 KiB `.bss` stack; the bootloader stack is abandoned before
  entering C.
- Nine Limine request structures (bootloader, firmware, command line, HHDM,
  paging mode, memory map, executable address, RSDP, TSC frequency) plus the
  base-revision marker. M1 adds the framebuffer request, bringing the current
  tree to ten.
- Boot validation and reporting for loader/version, firmware, command line
  (`m2` in the current tree; the historical M0 logs recorded their own value),
  HHDM, kernel physical/virtual addresses, paging mode, TSC frequency,
  physical memory map, and RSDP checksums.
- COM1 serial output at 115200 8N1 with polling transmit and a custom
  formatter; no host libc, no libgcc, no undefined symbols, and no runtime
  relocations.
- Four `PT_LOAD` program headers: writable Limine requests, RX text, R
  rodata, and RW data/BSS.
- `isa-debug-exit` result reporting: normal pass exits QEMU 33, failure exits
  35, and release builds halt forever.

M0 evidence (unchanged): [`bios-tcg.log`](docs/evidence/stage1/bios-tcg.log),
[`uefi-tcg.log`](docs/evidence/stage1/uefi-tcg.log),
[`bios-kvm.log`](docs/evidence/stage1/bios-kvm.log),
[`uefi-kvm.log`](docs/evidence/stage1/uefi-kvm.log). M0 was 13/13 in each
configuration; the current 47-test matrix is in the table above. The M0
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
enforces the policy described below. SMEP/SMAP are enabled when available;
there are no user pointers yet, and any future user access must use checked
copy helpers rather than raw dereferences.

#### GDT, TSS, and IST stacks

- Seven GDT entries: null, kernel code (`0x08`), kernel data (`0x10`), user
  data (`0x18`), user code (`0x20`), and a two-slot 64-bit TSS descriptor at
  selector `0x28`.
- A 104-byte TSS with `rsp0` pointing at the main kernel stack top and IST1,
  IST2, and IST3 pointing at separate 16 KiB stacks in `.bss`.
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
- There is no APIC/IOAPIC setup, no interrupt unmask, no EOI path, and no
  timer. `cli` is executed at entry and the kernel never executes `sti`, so
  this is not an interrupt-driven system.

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
  fixed 64 KiB `.ksymtab`, `nm` output generates assembly, and the second link
  fills the reservation without moving code or data. In the recorded M1
  self-test link the section was at `0xffffffff8002a650`, size `0x10000`, and
  `__kernel_end` was `0xffffffff8003a650`; panic and release links place it at
  different addresses because their text sizes differ. For the recorded M1
  self-test link, first-pass and final addresses for `__kernel_start`, `_start`,
  `kmain`, `__ksymtab_start`, and `__kernel_end` match exactly. M2's larger
  image uses a `.ksymtab` at `0xffffffff8007c000` and 575 runtime symbols; the
  exact current layout is in the M2 environment record.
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
  [`m1-framebuffer.png`](docs/evidence/stage1/m1-framebuffer.png)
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
- The linked self-test ELF has four `PT_LOAD` segments, no undefined symbols,
  and no runtime relocations.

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

The 13 M0 tests are unchanged in intent; `boot.cmdline` now expects the M2
command line `m2`. See [`docs/TESTING.md`](docs/TESTING.md) for the complete
47-test inventory and assertions.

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

The M2 boot order is: boot snapshot, symbol validation, CPU controls,
GDT/TSS/IDT/PIC, PMM, page tables and CR3 switch, heap, framebuffer console,
boot report, bootloader reclamation, then self-tests or the release idle loop.
The build ID is `m2-dev`, the command line is `m2`, and the kernel banner is
`M2`. All 47 tests execute after reclamation, so a stale bootloader pointer or
a broken reclamation path would fail the suite rather than hide in an earlier
phase.

### M2 test inventory

| # | Test | What it establishes |
| ---: | --- | --- |
| 29 | `boot.snapshot` | Every boot accessor returns kernel-owned memory, including map entries, framebuffer, RSDP, strings, and `m2` command line |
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

## Partial / limited

These items are real code but are deliberately not claimed as complete
features:

- **Interrupts:** all external interrupts are masked. The PIC is remapped and
  masked, but no APIC/IOAPIC, timer, device IRQ, EOI, or interrupt-driven work
  exists. The CPU stays in a `cli` state.
- **SMP:** one bootstrap processor only. There is no AP trampoline, per-CPU
  state, IPI, or cross-CPU synchronization.
- **Processes and user mode:** no ring 3, syscall entry, scheduler, process
  table, address-space switch, or ELF loader. The user GDT entries are
  reserved for a later stage and are not exercised.
- **Memory management:** the PMM manages only physical memory below 4 GiB
  with 4 KiB frames, fixed 128 KiB bitmaps, and a linear first-fit scan. There
  is no NUMA, memory hotplug, or frame-count scaling beyond the static bitmap.
  The HHDM covers `0..4 GiB` with 2 MiB pages plus framebuffer chunks above
  that range; it is not a general map of all physical memory. The kernel owns
  one supervisor-only address space: there are no per-process page tables,
  address-space switching, PCID/INVPCID use, KPTI, 5-level paging, demand
  paging, COW, file-backed mappings, swap, or page-table-frame reclamation.
  Unmapping a leaf does not free its intermediate tables. W^X/NX is enforced
  for the kernel image; user mappings do not exist. Guard pages exist only for
  the main kernel stack and the heap; the IST stacks have none.
- **Allocators:** the heap is a fixed 8 MiB first-fit free list that never
  grows and is not thread-safe (the kernel is single-CPU with interrupts
  disabled). The slab cache supports objects up to 2 KiB and page-aligned slab
  pages only; it has no constructors/destructors or reclaim path. Allocation
  failure returns `NULL` and records diagnostics; it does not recover memory
  from anywhere.
- **Boot snapshot:** fixed capacities of 512 memory-map entries and 256-byte
  strings; only the first framebuffer descriptor is copied; EDID and video
  modes are dropped. The RSDP response is copied, but ACPI tables themselves
  are not parsed or mapped. Reclamation covers only
  `LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE` ranges.
- **Fatal-vector testing:** double fault, NMI, and machine check have IDT IST
  wiring and TSS stacks that are checked by `arch.gdt`/`arch.idt`, but they are
  not fault-injected. Only vectors 3, 6, 13, and 14 are exercised as real
  faults.
- **Exception-frame reporting:** SS:RSP are normalized only for ring-0
  exceptions that do not use an IST stack. IST exceptions and any future ring-3
  frames rely on hardware-pushed SS:RSP. No privilege transition exists yet.
- **Unwinder:** frame-pointer-only, main kernel stack only, no ORC/DWARF, no
  IST-stack trace, no user-stack trace, and a 24-frame cap. The main stack now
  has a real guard page, but a corrupt frame pointer can still truncate the
  trace; reads are bounded but not otherwise recoverable.
- **Framebuffer:** first framebuffer only, RGB memory model only, ASCII
  0x20–0x7E only, no cursor, no double buffering, no dirty-rectangle
  optimization, and no hardware acceleration. The M2 screenshot was captured
  under QEMU BIOS/TCG; the pixel-readback tests run in all four matrix
  configurations.
- **Symbols:** static linked symbols only, fixed 64 KiB table, no modules, no
  dynamic symbol resolution, and 575 versus 511 symbols depending on whether
  test objects are linked.
- **Formatter and strings:** the M0 limitations still apply: no floating
  point, `%n`, `*` width/precision, wide characters, or locale; several
  formatter conversion/narrowing paths are implemented but not directly
  tested. `strcpy`, `strlcpy`, and `strchr` are implemented but not directly
  exercised.
- **Serial:** COM1 polling only, no input, no missing-UART detection, and no
  locking. Output before `serial_init()` is dropped.
- **ACPI:** RSDP validation and RSDT/XSDT address reporting only. No MADT,
  FADT, HPET, MCFG, table mapping, or AML. ACPI memory ranges are reserved in
  the PMM but are not otherwise managed.
- **Build portability:** ISO creation depends on host-installed Limine
  12.9.4 assets, `xorriso`, `nasm`, and OVMF. Only Linux/QEMU has been
  exercised. Build timestamps make links non-reproducible.
- **Test automation:** in-kernel tests plus QEMU exit-code/marker checks.
  There are no host-side unit tests, coverage measurements, or CI runners.
- **Historical environment flake:** one earlier M1 UEFI/KVM attempt stalled
  before Limine and produced a 183-byte log containing only terminal escapes.
  An immediate retry and the final 240-second M1 UEFI/KVM run passed 28/28.
  The four final M2 runs all completed at 47/47. This remains an OVMF/QEMU boot
  observation, not a kernel result.

## Compatibility and provenance

This project is not Linux and does not implement the Linux ABI, Linux syscall
numbers, Linux data structures, or Linux source code. No Linux source is
copied into this tree. The x86-64 architecture, Limine boot protocol, and
general operating-system concepts are used directly; compatibility with Linux
is not claimed.

Future user-mode work must use checked `copy_from_user`/`copy_to_user`-style
helpers that validate ranges and handle SMAP with `stac`/`clac`. M2 has no user
mode and no user pointers, so that boundary is not yet exercised. It must not
be replaced by unchecked dereferences when ring 3 arrives.

Vendored third-party material is pinned and licensed; see
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md). The Limine protocol header
is 0BSD, the framebuffer font is public domain, and host-installed Limine
binaries are build dependencies rather than vendored files.

## Stage 1–11 roadmap

The roadmap below is the target architecture in stages. Stage 1 M0, M1, and M2
are complete. Stages 2–11 have no implementation in this tree unless a row
explicitly says otherwise.

| Stage | Scope | Status |
| --- | --- | --- |
| 1 M0 | Limine boot, high-half kernel, serial diagnostics, M0 tests | **COMPLETE** |
| 1 M1 | CPU controls, GDT/TSS/IST, IDT/exceptions, PIC masking, panic/unwinder/symbols, framebuffer | **COMPLETE** |
| 1 M2 | Physical memory, kernel-owned page tables, heap/slab | **COMPLETE** |
| 2 | ACPI, APIC, SMP, timers, interrupt-driven scheduler | **PLANNED** |
| 3 | Ring 3, syscalls, ELF loader, init process | **PLANNED** |
| 4 | VMAs, COW, reclaim, swap | **PLANNED** |
| 5 | VFS and filesystems | **PLANNED** |
| 6 | PCI and device drivers | **PLANNED** |
| 7 | Networking | **PLANNED** |
| 8 | Modules, namespaces, EEVDF, tracing | **PLANNED** |
| 9 | Containers | **PLANNED** |
| 10 | Virtualization | **PLANNED** |
| 11 | Live patching and hardening | **PLANNED** |

### Stage 1 M2: physical memory, page tables, heap

Delivered:

- A 4 GiB physical frame allocator over the Limine memory map with explicit
  kernel-image, frame-0, ACPI, framebuffer, and non-usable reservations, plus
  deferred reclamation of bootloader memory after the boot snapshot and CR3
  switch.
- Kernel-owned 4-level page tables with HHDM/framebuffer mapping, kernel-image
  W^X/NX policy, a page-table walk/map/protect/unmap API, and unmapped guard
  pages below the main kernel stack and around the heap.
- A fixed 8 MiB first-fit heap with alignment and overflow checks, validation,
  accounting, exhaustion diagnostics, and stress tests, plus page-backed slab
  caches up to 2 KiB objects.
- Permission and fault tests for read-only, no-execute, supervisor-only, and
  unmapped pages, including real `#PF` probes for the stack and heap guards.

Gate evidence: `pmm.*`, `paging.*`, `heap.*`, and `slab.*` pass in all four
normal configurations (`m2-bios-tcg.log`, `m2-uefi-tcg.log`, `m2-bios-kvm.log`,
`m2-uefi-kvm.log`); `pmm.reclaim` proves the boot snapshot and a reclaimed
frame remain usable; the deliberate panic and release/idle runs are recorded
in `m2-panic-bios-tcg.log` and `m2-release-idle.log`. The exact artifacts,
hashes, and procedures are in
[`docs/evidence/stage1/m2-environment.txt`](docs/evidence/stage1/m2-environment.txt).

### Stage 2: ACPI, APIC, SMP, timers, scheduler

Planned deliverables:

- Walk RSDP → RSDT/XSDT with full checksum validation; parse at least MADT
  (LAPIC/IOAPIC), FADT, and HPET; map ACPI tables safely.
- Initialize the local APIC/x2APIC and I/O APIC; route and acknowledge
  interrupts; add a calibrated APIC timer and a monotonic clock.
- Start application processors with INIT/SIPI and a trampoline; per-CPU GDT,
  IDT, TSS, stacks, and state; IPIs and cross-CPU synchronization.
- Spinlocks, atomic operations, wait queues, and a preemptive scheduler with
  idle, sleep, wakeup, priorities, and context switching.

Exit evidence: all APs online, timer interrupts counted, scheduler switches
tasks under load, SMP stress runs without lost interrupts or corruption, and
the interrupt path remains diagnostic under deliberate faults.

### Stage 3: ring 3, syscalls, ELF, init

Planned deliverables:

- Enter ring 3 through the GDT/TSS/`iretq` path; per-process page tables and
  kernel stacks.
- `syscall`/`sysret` entry using the architectural MSRs, a syscall table,
  argument validation, and a return-value convention.
- Checked user-copy helpers with range validation and SMAP `stac`/`clac`.
- ELF64 loader (starting with ET_EXEC), stack/argv/envp/auxv setup, an init
  process, `exit`/`wait`, and a minimal descriptor table.

Exit evidence: a ring-3 init program runs, issues syscalls, and exits
cleanly; invalid user pointers are rejected without a kernel crash; an ELF
image loads and runs; user/kernel transitions survive stress.

### Stage 4: VMAs, COW, reclaim, swap

Planned deliverables:

- Virtual-memory-area tracking, `mmap`/`munmap`/`mprotect`, demand paging,
  and file-backed mappings.
- Copy-on-write `fork`, reverse mapping or an equivalent COW lookup,
  page-cache integration, and correct TLB shootdowns on SMP.
- Reclaim under pressure, an LRU or clock policy, dirty writeback, and swap
  device support with swap-in/swap-out.

Exit evidence: COW correctness under multi-threaded stress, reclaim under
memory pressure, swap round-trips, accounting checks, and no stale TLB or
use-after-free failures.

### Stage 5: VFS and filesystems

Planned deliverables:

- VFS objects (superblock, inode, dentry, file), mount points, path
  resolution, permissions, and page-cache integration.
- An initramfs/tmpfs implementation, a block-device layer, and at least one
  persistent filesystem (for example ext2 or FAT) with crash-consistency
  checks.
- File operations needed by init and containers: open/read/write/seek/
  truncate/rename/unlink, directory iteration, and `fsync`.

Exit evidence: mount/unmount, file and directory operations, permission
checks, fsck/consistency validation, and recovery tests against simulated
power loss.

### Stage 6: PCI and device drivers

Planned deliverables:

- PCI configuration via ECAM and/or legacy ports, BAR discovery, resource
  assignment, MSI/MSI-X, DMA mapping, and a driver-model core.
- Block, input, display, and network drivers, starting with virtio devices
  and a small set of emulated hardware.
- Interrupt handling, DMA safety (IOMMU where available), hotplug, and
  device error recovery.

Exit evidence: enumeration of QEMU devices, block I/O, input events, IRQ and
DMA stress, and clean driver unbind/rebind.

### Stage 7: networking

Planned deliverables:

- Ethernet, ARP, IPv4 and IPv6, ICMP, UDP, TCP, and a socket API; packet
  buffer and checksum infrastructure.
- Loopback, a virtio-net/e1000-class driver, DHCP/DNS client basics, and
  routing.
- Defensive parsing and fuzzing for malformed frames and socket state.

Exit evidence: loopback and guest/host traffic, TCP and UDP transfers,
malformed-packet fuzzing, and no crashes under network stress.

### Stage 8: modules, namespaces, EEVDF, tracing

Planned deliverables:

- Loadable modules with relocations, symbol exports, version checks,
  load/unload lifecycle, and fault isolation.
- PID, mount, network, user, UTS, and IPC namespaces.
- An EEVDF scheduler with latency/fairness accounting, plus tracing
  (tracepoints, ring buffers, counters, and a user-readable trace interface).

Exit evidence: module load/unload and symbol resolution, namespace isolation,
scheduler fairness/latency measurements, and tracing overhead/records.

### Stage 9: containers

Planned deliverables:

- Namespace composition, cgroup-style CPU/memory/I/O/PID limits, capability
  checks, seccomp-like filtering, and an overlay/chroot filesystem view.
- A container lifecycle API and isolation tests, including escape attempts.

Exit evidence: a container runs an isolated workload with enforced limits and
no host-visible escape, plus negative tests for capability and namespace
violations.

### Stage 10: virtualization

Planned deliverables:

- Intel VT-x/AMD-V detection and enablement, VMCS/VMCB management, EPT/NPT,
  vCPU scheduling, VM exits, and a small device model.
- Guest boot, isolation between guests and the host, and passthrough where
  hardware supports it.

Exit evidence: a minimal guest boots, VM exits are handled correctly, guest
isolation is tested, and host resources are reclaimed on guest exit.

### Stage 11: live patching and hardening

Planned deliverables:

- Live patching (for example an ftrace-based patch mechanism) with atomic
  activation, rollback, and safety checks.
- KASLR, W^X, guard pages, KPTI, SMEP/SMAP, CET/shadow-stack support where
  available, CFI, stack canaries, speculation mitigations, secure boot, audit,
  and lockdown policy.
- A reproducible exploit-regression suite for the hardened kernel.

Exit evidence: a patch activates without reboot and survives rollback tests;
hardening self-tests pass; known exploit regressions are blocked; the
hardening does not break the normal boot/test matrix.

## Status rules

1. **Complete** means implemented here and exercised by an executable test,
   diagnostic, or captured boot result. The test must be named and the
   evidence must be linked.
2. **Partial / limited** means code exists but a required capability,
   configuration, stress case, or safety property is missing. It is not
   counted toward a gate.
3. **Planned** means design only. No behavior, performance, compatibility, or
   security property may be inferred from a planned row.
4. Compilation, code presence, and a successful link are not implementation
   evidence.
5. A new milestone must update this file, the test inventory, the evidence
   README, and the artifact/environment record in the same change.
6. M0 and M1 evidence is retained byte-for-byte. New M2 evidence uses the
   `m2-` prefix, and future milestones must use their own prefix, so historical
   matrices remain distinguishable.

## Reproduce

Build the self-test kernel and ISO once:

```bash
make clean
make -j"$(nproc)" iso
```

Run the four configurations directly so they share one link:

```bash
BUILD_DIR=build/selftest ISO=build/selftest/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh bios tcg
BUILD_DIR=build/selftest ISO=build/selftest/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh uefi tcg
BUILD_DIR=build/selftest ISO=build/selftest/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh bios kvm
BUILD_DIR=build/selftest ISO=build/selftest/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh uefi kvm
```

`make test` and `make test-kvm` are convenience targets. Separate `make`
invocations rebuild `build_info.o` and change the link timestamp, so use one
build plus direct harness commands when the evidence must share a build ID.

Deliberate panic:

```bash
make PANIC_TEST=1 -j"$(nproc)" iso
BUILD_DIR=build/panic-test ISO=build/panic-test/kernel.iso TIMEOUT=180 \
    tools/test-qemu.sh bios tcg panic
```

Release/idle:

```bash
make SELFTEST=0 -j"$(nproc)" iso
timeout --foreground 20 qemu-system-x86_64 \
    -accel tcg,thread=single -cpu max -M q35 -m 512M -smp 1 \
    -display none -monitor none -serial stdio -no-reboot \
    -device isa-debug-exit,iobase=0x501,iosize=4 \
    -cdrom build/release/kernel.iso -boot order=d -net none
```

The release run is expected to time out with status 124 after printing the
idle message. The framebuffer screenshot procedure, including the QMP
`screendump` call, is documented in
[`docs/evidence/stage1/m2-environment.txt`](docs/evidence/stage1/m2-environment.txt).
The M1 capture procedure remains in
[`docs/evidence/stage1/m1-environment.txt`](docs/evidence/stage1/m1-environment.txt)
as historical evidence.

Detailed instructions are in [`docs/TESTING.md`](docs/TESTING.md). Design notes
are in [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md). Evidence is indexed in
[`docs/evidence/stage1/README.md`](docs/evidence/stage1/README.md).
