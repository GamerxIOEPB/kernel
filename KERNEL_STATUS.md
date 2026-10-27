# Kernel Status

**Stage 1 / milestone M1: COMPLETE**
**Next: Stage 1 / milestone M2 (physical memory, page tables, heap): PLANNED**

Last verified: 2026-10-27 (Asia/Kolkata); evidence builds are stamped
2026-10-26 in UTC.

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
| Self-test build | `m1-dev`, `2026-10-26T18:57:29Z` |
| Self-test kernel | `build/selftest/kernel.elf`, 425,320 bytes |
| Self-test ISO | `build/selftest/kernel.iso`, 4,741,120 bytes |
| Panic-test build | `m1-dev`, `2026-10-26T18:58:06Z` |
| Panic-test kernel | `build/panic-test/kernel.elf`, 429,560 bytes |
| Panic-test ISO | `build/panic-test/kernel.iso`, 4,745,216 bytes |
| Release/idle build | `m1-dev`, `2026-10-26T18:59:22Z` |
| Release/idle kernel | `build/release/kernel.elf`, 363,208 bytes |
| Release/idle ISO | `build/release/kernel.iso`, 4,679,680 bytes |
| In-kernel tests | 28 (13 M0 + 15 M1) |
| Runtime symbols | 449 in self-test/panic builds; 406 in release builds |

The self-test ELF and ISO hashes for the recorded matrix are:

```text
ELF  1909d6e6f2cdaee5331f4fa0b1670905f57e3da34185cbef6b9008bd4e4821a5
ISO  ef44f2a8fa6728f1e07c485c196f660bf48cae205b1668cdb12029853a4ed61c
```

The recorded release idle build is `7002dd0b2380f3260a3a2636057a47b9d0d712f2c958f711813c56f91dff4063`
(ELF) and `3890ad6e08acc2c4e0237f6eace4b6d3a1da539b5cd77427d1c60af6c128588f`
(ISO). The deliberate panic build is
`120aaff0dddfa9596f60905f96a853a7a76dd4fbc43f01a9e06cf662125107fe`
(ELF) and `8fa912f960209290236eaa5114a4ffcf3f682d1db15f5b822e24aed9cbe21294`
(ISO). See [`docs/evidence/stage1/m1-environment.txt`](docs/evidence/stage1/m1-environment.txt)
for sizes, log hashes, toolchain details, and the full capture procedure.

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
| BIOS | QEMU TCG | **PASS**, 28/28 | [`m1-bios-tcg.log`](docs/evidence/stage1/m1-bios-tcg.log) |
| UEFI64 | QEMU TCG | **PASS**, 28/28 | [`m1-uefi-tcg.log`](docs/evidence/stage1/m1-uefi-tcg.log) |
| BIOS | QEMU KVM | **PASS**, 28/28 | [`m1-bios-kvm.log`](docs/evidence/stage1/m1-bios-kvm.log) |
| UEFI64 | QEMU KVM | **PASS**, 28/28 | [`m1-uefi-kvm.log`](docs/evidence/stage1/m1-uefi-kvm.log) |
| BIOS | QEMU TCG | **PANIC PASS**, deliberate `#PF`, exit 35 | [`m1-panic-bios-tcg.log`](docs/evidence/stage1/m1-panic-bios-tcg.log) |
| BIOS | QEMU TCG | **IDLE**, release build, timeout 124 expected | [`m1-release-idle.log`](docs/evidence/stage1/m1-release-idle.log) |

All four normal logs contain `M1 build m1-dev (2026-10-26T18:57:29Z)` and
`[TEST] summary: 28 passed, 0 failed`. The UEFI logs prefix the banner with
ANSI positioning escapes from Limine/OVMF, but the build marker and summary are
present. The supplementary framebuffer image is
[`m1-framebuffer.png`](docs/evidence/stage1/m1-framebuffer.png), captured from
the release build at 1280×800 through QEMU's QMP `screendump` command. The
framebuffer gate itself is satisfied independently by the in-kernel
`fb.pixels` and `fb.console` readback tests.

### M1 gate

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
  (`m1`), HHDM, kernel physical/virtual addresses, paging mode, TSC frequency,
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
configuration; the current 28-test matrix is in the table above. The M0
failure-injection logs and release-idle log are also preserved in the evidence
directory.

### M1: CPU state, exceptions, and diagnostics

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

The kernel still runs on Limine's page tables, so NX is enabled at the CPU
level but there is no kernel-owned NX policy yet. SMEP/SMAP are enabled when
available; there are no user pointers in M1, and any future user access must
use checked copy helpers rather than raw dereferences.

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
  fills the reservation without moving code or data. In the recorded self-test
  link the section is at `0xffffffff8002a650`, size `0x10000`, and
  `__kernel_end` is `0xffffffff8003a650`; panic and release links place it at
  different addresses because their text sizes differ. For the recorded
  self-test link, first-pass and final addresses for `__kernel_start`, `_start`,
  `kmain`, `__ksymtab_start`, and `__kernel_end` match exactly.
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
| 1 | `cpu.cpuid` | CPUID helper agrees with detected vendor; leaf 1 is available |
| 2 | `cpu.msr` | MSR read/write/restore works on `IA32_LSTAR` |
| 3 | `cpu.controls` | NX/WP/PGE/SMEP/SMAP readback matches detected support |
| 4 | `arch.gdt` | SGDT, descriptors, selectors, TR, TSS, and three IST stacks |
| 5 | `arch.idt` | All 256 gates, handlers, IST wiring, and DPL3 `int3` |
| 6 | `arch.pic` | Both PIC masks read back as fully masked |
| 7 | `exc.breakpoint` | Real `int3` delivers to the IDT; frame, kernel-stack RSP, and SS are recorded |
| 8 | `exc.invalid_opcode` | Real `ud2` delivers `#UD` |
| 9 | `exc.general_protection` | Real bad-segment load delivers `#GP` with error `0x28` |
| 10 | `exc.page_fault` | Real unmapped read delivers `#PF`, CR2, and decode |
| 11 | `exc.page_fault_decode` | Every defined page-fault bit and error-code class |
| 12 | `debug.symbols` | Generated symbol lookup and formatting |
| 13 | `debug.unwind` | Frame-pointer trace retains caller frames |
| 14 | `fb.pixels` | Framebuffer rectangle fill and pixel readback |
| 15 | `fb.console` | Glyph cell contains both foreground and background ink |

The 13 M0 tests are unchanged in intent; `boot.cmdline` now expects the M1
command line `m1`. See [`docs/TESTING.md`](docs/TESTING.md) for the complete
28-test inventory and assertions.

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
- **Memory management:** Limine still owns the page tables and HHDM. There is
  no physical frame allocator, heap, slab, page-table builder, guard page,
  demand paging, reclamation, or swap. NX is enabled at the CPU, but kernel
  W^X/NX policy is not established because the page tables are not ours.
- **Fatal-vector testing:** double fault, NMI, and machine check have IDT IST
  wiring and TSS stacks that are checked by `arch.gdt`/`arch.idt`, but they are
  not fault-injected. Only vectors 3, 6, 13, and 14 are exercised as real
  faults.
- **Exception-frame reporting:** SS:RSP are normalized only for ring-0
  exceptions that do not use an IST stack. IST exceptions and any future ring-3
  frames rely on hardware-pushed SS:RSP. No privilege transition exists yet.
- **Unwinder:** frame-pointer-only, main kernel stack only, no ORC/DWARF, no
  IST-stack trace, no user-stack trace, no stack guard page, and a 24-frame
  cap. A corrupt frame pointer can truncate the trace; reads are bounded but
  not otherwise recoverable.
- **Framebuffer:** first framebuffer only, RGB memory model only, ASCII
  0x20–0x7E only, no cursor, no double buffering, no dirty-rectangle
  optimization, and no hardware acceleration. The screenshot was captured
  under QEMU BIOS/TCG; the pixel-readback tests run in all four matrix
  configurations.
- **Symbols:** static linked symbols only, fixed 64 KiB table, no modules, no
  dynamic symbol resolution, and 449 versus 406 symbols depending on whether
  test objects are linked.
- **Formatter and strings:** the M0 limitations still apply: no floating
  point, `%n`, `*` width/precision, wide characters, or locale; several
  formatter conversion/narrowing paths are implemented but not directly
  tested. `strcpy`, `strlcpy`, and `strchr` are implemented but not directly
  exercised.
- **Serial:** COM1 polling only, no input, no missing-UART detection, and no
  locking. Output before `serial_init()` is dropped.
- **ACPI:** RSDP validation and RSDT/XSDT address reporting only. No MADT,
  FADT, HPET, MCFG, table mapping, or AML.
- **Build portability:** ISO creation depends on host-installed Limine
  12.9.4 assets, `xorriso`, `nasm`, and OVMF. Only Linux/QEMU has been
  exercised. Build timestamps make links non-reproducible.
- **Test automation:** in-kernel tests plus QEMU exit-code/marker checks.
  There are no host-side unit tests, coverage measurements, or CI runners.
- **Environment flake:** one earlier UEFI/KVM attempt stalled before Limine
  and produced a 183-byte log containing only terminal escapes. An immediate
  retry and the final 240-second UEFI/KVM matrix run passed 28/28. This is
  recorded as an OVMF/QEMU boot flake, not a kernel result.

## Compatibility and provenance

This project is not Linux and does not implement the Linux ABI, Linux syscall
numbers, Linux data structures, or Linux source code. No Linux source is
copied into this tree. The x86-64 architecture, Limine boot protocol, and
general operating-system concepts are used directly; compatibility with Linux
is not claimed.

Future user-mode work must use checked `copy_from_user`/`copy_to_user`-style
helpers that validate ranges and handle SMAP with `stac`/`clac`. M1 has no user
mode and no user pointers, so that boundary is not yet exercised. It must not
be replaced by unchecked dereferences when ring 3 arrives.

Vendored third-party material is pinned and licensed; see
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md). The Limine protocol header
is 0BSD, the framebuffer font is public domain, and host-installed Limine
binaries are build dependencies rather than vendored files.

## Stage 1–11 roadmap

The roadmap below is the target architecture in stages. Only Stage 1 M0 and M1
are complete. Stages 2–11 and Stage 1 M2 have no implementation in this tree
unless a row explicitly says otherwise.

| Stage | Scope | Status |
| --- | --- | --- |
| 1 M0 | Limine boot, high-half kernel, serial diagnostics, M0 tests | **COMPLETE** |
| 1 M1 | CPU controls, GDT/TSS/IST, IDT/exceptions, PIC masking, panic/unwinder/symbols, framebuffer | **COMPLETE** |
| 1 M2 | Physical memory, kernel-owned page tables, heap/slab | **PLANNED** |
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

Planned deliverables:

- A physical frame allocator over the Limine memory map, with explicit
  reservations for the kernel image, ACPI tables, framebuffer, and other
  unavailable regions.
- Reclamation of bootloader-reclaimable memory once no boot-time pointer can
  refer to it.
- Kernel-owned 4-level page tables, a page-table walk/map/unmap API, W^X/NX
  policy, and guard pages around at least the kernel stack and heap.
- A heap/slab allocator with alignment, overflow checks, accounting,
  exhaustion diagnostics, and stress tests.
- Permission and fault tests for read-only, no-execute, supervisor-only, and
  unmapped pages.

Exit evidence: allocator invariants under stress, page-table permission
tests, a provable guard-page fault, bootloader-memory reclamation without
use-after-free, and a release build that still reaches idle. M2 is not
claimed until those tests exist.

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
6. M0 evidence is retained byte-for-byte. New evidence uses the `m1-` prefix
   so the historical M0 matrix remains distinguishable.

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
[`docs/evidence/stage1/m1-environment.txt`](docs/evidence/stage1/m1-environment.txt).

Detailed instructions are in [`docs/TESTING.md`](docs/TESTING.md). Design notes
are in [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md). Evidence is indexed in
[`docs/evidence/stage1/README.md`](docs/evidence/stage1/README.md).
