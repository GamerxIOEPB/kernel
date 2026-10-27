# Architecture — Stage 1, M2

## Scope

M1 built on the M0 boot foundation and took ownership of the CPU structures
needed for controlled fault handling — the GDT, TSS, IST stacks, IDT, and the
exception entry path — plus structured diagnostics, a frame-pointer unwinder, a
generated runtime symbol table, and a framebuffer text console.

M2 keeps that work and adds kernel-owned memory management: a physical frame
allocator over the Limine map, kernel-owned 4-level page tables with W^X/NX
policy and guard pages, an 8 MiB heap, and page-backed slab caches. It also
snapshots bootloader data before reclaiming bootloader memory.

M2 still **does not** own interrupts, application processors, timers, or user
mode. The CPU runs on one bootstrap processor in ring 0 with interrupts
disabled. The allocator covers only physical memory below 4 GiB, there is one
supervisor-only address space, and the heap does not grow. Those boundaries are
part of the M2 result: passing the M2 gate is not a claim that the kernel is a
general-purpose or Linux-compatible system.

## Boot path

```text
BIOS or UEFI firmware
        |
        +-- El Torito boot image
              |
              +-- Limine 12.9.4 (BIOS stage or BOOTX64.EFI)
                    |
                    +-- reads /boot/limine/limine.conf
                    +-- loads /boot/kernel.elf at 0xffffffff80000000
                    +-- builds initial page tables, HHDM, and a boot stack
                    +-- jumps to _start
                          |
                          +-- entry.asm: cli, cld, switch to the kernel stack
                          +-- kmain:
                                serial_init
                                print the M2 build banner
                                validate Limine base revision 6
                                boot_snapshot (copy and detach Limine data)
                                symbols_init (generated .ksymtab)
                                cpu_detect + cpu_apply_controls + cpu_report
                                gdt_init (GDT, TSS, IST stacks)
                                idt_init (256 gates and stubs)
                                pic_init (remap and mask)
                                pmm_init + pmm_report
                                paging_init (new PML4, CR3 switch)
                                heap_init
                                fb_console_init
                                boot_report
                                pmm_reclaim_bootloader
                                self-tests -> QEMU exit 33/35
                                  or release idle loop
```

The order matters: boot data is copied before any allocator can hand out
bootloader-reclaimable memory; the symbol table is validated before any panic
or trace can use it; CPU controls are applied before the kernel relies on them;
the IDT is installed before the self-tests deliberately fault; and the page
tables are active before the heap is mapped. Bootloader memory is reclaimed only
after the snapshot is complete, the new CR3 is active, the framebuffer and RSDP
addresses have been consumed, and the boot report is finished. The self-tests
therefore run in the post-reclamation state.

The Limine configuration uses `timeout: 0`, so the sole entry is selected
immediately. The menu is still available by holding a key during boot.

## Linker and runtime layout

The kernel is a non-PIE ELF64 executable linked in the topmost 2 GiB, as
required by the Limine protocol. The recorded M2 self-test build has this
layout:

| Virtual address | Section | Size | Permissions | Purpose |
| --- | --- | ---: | --- | --- |
| `0xffffffff80000000` | `.limine_requests` | `0x2e0` | RW | Base revision, markers, ten requests |
| `0xffffffff80001000` | `.text` | `0xf324` | RX | Entry, CPU, memory, architecture code, tests |
| `0xffffffff80011000` | `.rodata` | `0x6440` | R | Strings, tables, constant data |
| `0xffffffff80018000` | `.data` | `0x400` | RW | Initialized writable state |
| `0xffffffff80019000` | `.bss` | `0x63000` | RW, NOBITS | Zeroed state, PMM bitmaps, heap/slab, stacks, GDT/IDT/TSS |
| `0xffffffff8007c000` | `.ksymtab` | `0x10000` | RW | Fixed-size runtime symbol table |
| `0xffffffff8008c000` | `__kernel_end` | — | — | End of the loaded image |

`__kernel_start` is exactly `0xffffffff80000000`; the recorded self-test entry
point is `0xffffffff8000f840` (`_start`). The physical load address is chosen
by Limine; the recorded BIOS/TCG self-test run loaded the image at
`0x1fdea000`. Release builds omit the test objects, so their section sizes and
addresses differ; the fixed `.ksymtab` reservation and layout rules are the
same.

The linker script defines `__bss_start` at `__data_end`
(`0xffffffff80018400`), while the `.bss` output section begins at the next
4 KiB boundary, `0xffffffff80019000`. The 0x0c00-byte gap is inside the RW
segment and is covered by the zero-filled BSS mapping. The four program headers
separate the request block (writable because Limine stores response pointers
there), executable text, read-only data, and writable data/BSS. `.bss` is
NOBITS; however, because the `.ksymtab` PROGBITS section follows it in the same
RW segment, the segment's file size spans the `.bss` virtual range. The ELF
therefore carries zero padding over that range (a sparse hole on this
filesystem) rather than serializing live stack contents. Limine still maps the
range writable and zero-filled.

### Entry stack and kernel stacks

Limine enters the kernel on a bootloader-owned stack in
bootloader-reclaimable memory. `entry.asm` immediately switches `rsp` to
`kernel_stack_top`, the end of a 64 KiB `.bss` array:

- `cli` and `cld` make no assumptions about inherited interrupt or direction
  flags.
- `rsp` is 16-byte aligned before `call kmain`, so the C function observes the
  SysV ABI-required `rsp % 16 == 8` at entry.
- `xor ebp, ebp` terminates the initial frame-pointer chain.

The TSS `rsp0` field points at the same main stack top for a future privilege
transition. M2 has no ring-3 transition, so `rsp0` is configured and validated
but not exercised. Three separate 16 KiB stacks in `.bss` are wired to the
double-fault, NMI, and machine-check IST slots. The main stack has a dedicated
unmapped page immediately below `kernel_stack_bottom`, proven by
`paging.guards`; the three IST stacks still have no guard pages.

The Limine-provided stack is abandoned before entering C. Its
bootloader-reclaimable pages are returned to the PMM after the snapshot and CR3
switch, so nothing uses that memory as a stack afterward.

## Limine requests

All requests are `volatile` objects in `.limine_requests`, enclosed by the
protocol start/end markers and kept by the linker script. Limine reported ten
requests:

| Request | Use |
| --- | --- |
| `limine_bootloader_info_request` | Loader name and version |
| `limine_firmware_type_request` | BIOS vs UEFI64 |
| `limine_executable_cmdline_request` | Kernel command line (`m2`) |
| `limine_hhdm_request` | Higher-half direct-map offset |
| `limine_paging_mode_request` | Force and verify 4-level paging |
| `limine_memmap_request` | Physical memory map |
| `limine_executable_address_request` | Kernel physical/virtual base |
| `limine_rsdp_request` | ACPI RSDP address |
| `limine_framebuffer_request` | Framebuffer geometry and pixel format |
| `limine_tsc_frequency_request` | Best-effort TSC frequency |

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
The HHDM maps physical `0..4 GiB` at `hhdm_offset` with 2 MiB RW/NX/global
pages. A framebuffer-overlapping chunk gets `PAGE_PCD`; framebuffer chunks above
4 GiB are mapped separately with `PAGE_PCD` as well. No other memory above
4 GiB is direct-mapped.

The kernel image is mapped with 4 KiB pages: RX text, read-only NX rodata, and
RW NX data/BSS, all supervisor-only. The page at `kernel_stack_guard` is
unmapped before the CR3 switch, and `paging_init()` verifies the
`__kernel_start` translation afterward. `paging_flush_tlb()` toggles CR4.PGE
around the CR3 reload so global inherits from Limine cannot survive.

`paging_query` walks 1 GiB/2 MiB/4 KiB entries and reports present, writable,
user, executable, huge, and physical address. `paging_map_page`,
`paging_map_range`, `paging_unmap_page`, and `paging_protect_page` edit leaf
entries, reject unaligned addresses, panic on duplicate mappings, and use
`invlpg` for leaf changes. Unmapping a leaf does not free intermediate page
tables. The page tables are one supervisor-only kernel address space; there is
no per-process table or address-space switch.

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

## Subsystems

### Serial and logging

`kernel/arch/x86_64/serial.c` initializes COM1 to 115200 8N1 with FIFOs and
polling transmit. `kernel/debug/log.c` prepends `[DEBUG]`, `[INFO]`, `[WARN]`,
`[ERROR]`, or `[FATAL]`, formats into a 1 KiB buffer, and emits CRLF.
`kernel/debug/console.c` sends every write to serial first and mirrors it to the
framebuffer when the framebuffer console is ready. Before framebuffer
initialization, output is serial-only. The serial driver has no interrupt or
input path.

### Formatter and strings

`kernel/lib/printf.c` is a freestanding formatter shared by logging, panic,
exception reports, and tests. It supports the conversions and flags listed in
`KERNEL_STATUS.md`. `kvsnprintf`/`ksnprintf` follow C truncation semantics: at
most `size - 1` characters are written, the result is NUL-terminated when
`size > 0`, and the return value is the length the full output would have
required.

`kernel/lib/string.c` supplies the memory and string routines the kernel uses.
No host `libc` or `libgcc` is linked.

### CPU identification and controls

`kernel/arch/x86_64/cpu.c` executes CPUID leaves 0 and 1, leaf 7 when
available, `0x80000000`, `0x80000001`, and leaves `0x80000002`–`0x80000004` for
the brand string. Extended family/model fields are decoded with the standard
Intel/AMD rules. The brand string is copied with `memcpy` to avoid unaligned
32-bit stores.

The detected state covers vendor/brand/family/model/stepping, MSR, TSC, PSE,
PGE, PCID, INVPCID, FSGSBASE, APIC, x2APIC, NX, SMEP, SMAP, LA57, RDTSCP, and
TSC-deadline support. MSR helpers use `rdmsr`/`wrmsr`; control-register and
`rflags` accessors are inline assembly.

`cpu_apply_controls()`:

- sets `EFER.NXE` when CPUID reports NX;
- sets `CR0.WP` unconditionally;
- sets `CR4.PGE`, `CR4.SMEP`, and `CR4.SMAP` when the corresponding CPUID bit is
  reported;
- reads everything back and panics if a requested control did not stick.

`cpu.controls` repeats the readback in the test suite. `cpu.msr` saves,
writes, verifies, and restores `MSR_IA32_LSTAR`.

NX is enabled at the CPU level, and M2 installs kernel-owned page tables that
apply W^X/NX policy to the kernel image (see [Kernel page tables](#kernel-page-tables)).
SMEP/SMAP are enabled when available. There are still no user pointers; future
user access must use checked copy helpers rather than raw dereferences.

### GDT, TSS, and IST stacks

`kernel/arch/x86_64/gdt.c` installs seven GDT entries:

| Index | Selector | Descriptor | DPL | Notes |
| ---: | ---: | --- | ---: | --- |
| 0 | — | Null | — | All zero |
| 1 | `0x08` | Kernel code | 0 | Long mode, access `0x9A` |
| 2 | `0x10` | Kernel data | 0 | Access `0x92` |
| 3 | `0x18` | User data | 3 | Access `0xF2` |
| 4 | `0x20` | User code | 3 | Long mode, access `0xFA` |
| 5–6 | `0x28` | 64-bit TSS | 0 | Two-slot descriptor, access `0x89` |

The 104-byte TSS has `rsp0` set to the main kernel stack top, IST1/IST2/IST3
set to the tops of the separate double-fault, NMI, and machine-check stacks,
and `iomap_base` set past the end of the TSS. Installation uses `lgdt`, a far
return to reload CS, explicit reloads of DS/ES/FS/GS/SS, and `ltr`.

Immediately after installation, `KASSERT` checks the live CS, SS, and task
register. `arch.gdt` validates the SGDT pointer, descriptor configuration bits,
selectors, task register, `rsp0`, all three IST pointers, their alignment,
their distinctness, and that IST1 lies inside the kernel image.

The CPU owns the accessed bit on loaded segment descriptors and the busy bit on
the loaded TSS. The test masks those hardware-updated bits when checking the
configured attributes, then checks the live selectors and task register
separately. The user code/data descriptors are present so the layout is ready
for a later ring-3 stage, but M2 does not enter ring 3.

### IDT, exception stubs, and dispatch

`kernel/arch/x86_64/idt.c` installs 256 interrupt-gate descriptors. Vectors 0–31
use the architectural error-code convention:

- vectors 8, 10, 11, 12, 13, 14, 17, 21, 29, and 30 receive a CPU-pushed error
  code and must not get a synthetic zero;
- every other vector gets a synthetic zero so all entries share one frame
  layout.

`kernel/arch/x86_64/segments.asm` defines one stub per vector. The stubs push
the vector (and, for no-error vectors, a zero), then jump to a common path that
saves fifteen general-purpose registers, aligns the stack, calls
`exception_dispatch()`, restores the registers, discards the vector/error
words, and executes `iretq`.

The C-visible `struct exception_frame` is 22 words: fifteen saved GPRs, vector,
error code, RIP, CS, RFLAGS, RSP, SS. Static assertions cover the size and the
vector/RIP offsets. For a same-privilege non-IST exception the CPU pushes only
RIP/CS/RFLAGS; the RSP/SS slots are then live caller stack words, which is why
dispatch uses a separate reporting copy (below).

Gates are `0x8E` (present, DPL0, 64-bit interrupt gate) except `int3` (3) and
overflow (4), which are `0xEE` DPL3 gates. Double fault, NMI, and machine check
are wired to IST1, IST2, and IST3 respectively. Vectors 32–255 have stubs but no
external interrupt handler, EOI path, or device source; every external IRQ is
masked. If such a vector arrives anyway, it is treated as an unhandled
exception.

### Exception reporting and test probes

`exception_dispatch()` treats a nested exception or an exception during a panic
as fatal and enters a dedicated emergency halt path instead of recursing. It
also refuses to probe NMI, double fault, or machine check.

The CPU pushes SS:RSP only when an exception changes privilege or switches to
an IST stack. For a ring-0 exception on the current stack those frame slots are
caller stack words, not a hardware frame. `exception_normalize_frame()` copies
the frame and, for a ring-0 non-IST exception, sets the copy's RSP to the
address of the frame's saved RSP slot and its SS to the live SS. That address is
the interrupted RSP, because the three hardware-pushed words sit immediately
below the slot. The original frame is left untouched for `iretq`; overwriting
it would corrupt the caller stack. `exc.breakpoint` asserts that the recorded
RSP lies inside `[kernel_stack_bottom, kernel_stack_top)` and that the recorded
SS is the kernel data selector.

Unhandled exceptions go to `kpanic_exception()`, which prints the fatal vector,
error code, RIP, CS/RFLAGS/RSP/SS, control registers, page-fault decode,
general-purpose registers, and a stack trace before halting.

The self-tests use a test-only probe mechanism. `exception_probe_arm()` records
the expected vector; the faulting helper executes a real `int3`, `ud2`, bad
segment load, or unmapped read through the real IDT entry. The handler records
the normalized frame, prints an `[EXC] probe` report, and redirects the saved
RIP to `exc_probe_resume`. The stub returns to the C caller without the kernel
having to decode instruction lengths. A mismatched vector is fatal. The probe
path is not a general fault-recovery or signal mechanism.

Page-fault decoding covers present, write, user, reserved-bit, instruction
fetch, protection-key, shadow-stack, and SGX bits. `page_fault_format()` renders
the same bits for probe and panic reports.

### PIC

The two 8259 PICs are remapped from the legacy vectors to `0x20`/`0x28`,
configured for cascade and 8086 mode, and then fully masked. `arch.pic` reads
back `0xFFFF` from both mask registers.

There is no APIC/IOAPIC setup, no interrupt unmask, no EOI path, and no timer.
`cli` is executed at entry and the kernel never executes `sti`, so this is not
an interrupt-driven system.

### Panic reports, unwinder, and symbols

`kpanic()` and `kpanic_exception()` disable interrupts, reinitialize serial,
print the build ID/date and reason, dump the structured exception state and
registers, print a stack trace, then halt. Self-test and panic-test builds exit
QEMU with status 35 on panic; release builds halt forever. Nested panics take a
dedicated nested path instead of recursing.

The unwinder walks frame pointers on the main kernel stack. Every read is
bounded to `[kernel_stack_bottom, kernel_stack_top)`, the trace is capped at 24
frames, and frame pointers must be aligned and strictly increasing. Each
address is resolved through the generated symbol table. The build uses
`-fno-optimize-sibling-calls` and the test helpers use compiler barriers so
`debug.unwind` can require `unwind_middle`, `unwind_outer`, and
`m1_test_unwind` to remain visible.

`tools/gen-symbols.py` implements a two-pass link:

1. The first link includes a fixed 64 KiB `.ksymtab` reservation before
   `__kernel_end`.
2. The script reads `nm -n --defined-only` output, keeps defined text/data/BSS
   symbols below `__ksymtab_start`, and emits sorted 16-byte records plus a
   zero terminator as NASM `.ksymtab` data.
3. The second link fills the reservation. Because the reservation size is
   fixed, no code or data address moves.

The recorded M2 self-test table is at `0xffffffff8007c000`, size `0x10000`;
`__kernel_end` is `0xffffffff8008c000`. First-pass and final addresses match
for `__kernel_start`, `__kernel_end`, `__ksymtab_start`, `__ksymtab_end`,
`_start`, and `kmain`. `symbols_init()` validates ordering, names, and the
terminator; lookup is a binary search. The table holds 575 symbols in
self-test/panic builds and 511 in release builds. The exact M1 link values
remain in the M1 evidence record.

The unwinder is frame-pointer-only and covers only the main kernel stack. It
does not use ORC/DWARF, does not trace IST stacks, and does not trace user
stacks. A corrupt frame pointer can truncate the trace; reads are bounded but
not otherwise recoverable.

### Framebuffer console

`kernel/drivers/fb_console.c` validates the first Limine framebuffer: nonzero
geometry and pitch, RGB memory model, 16/24/32 bpp, pitch at least
`width * bytes_per_pixel`, and 1–16 bit channel masks. It stores the channel
shifts/sizes and packs/unpacks RGB through the reported masks.

The console selects scale 2 at 800×600 or larger and scale 1 otherwise. At
1280×800 it produces an 80×50 cell grid. Glyphs come from the vendored
public-domain `font8x8_basic.h`; ASCII 0x20–0x7E render directly and other
characters render as `?`. Cells are black with white foreground, and the
console handles newline, carriage return, backspace, tab, line wrap, and
one-line scrolling via `memmove`.

`fb.pixels` fills a rectangle, reads a pixel back, and checks that only the
green channel is set. `fb.console` writes a newline and a `W`, then counts
every pixel in the resulting cell and requires both foreground and background
ink. The screenshot is supplementary evidence; the in-kernel readback tests are
the gate.

### Assertions and build checks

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

## Compilation model

The build uses GCC in freestanding mode with:

- `-mcmodel=kernel`, because the kernel lives in the top 2 GiB;
- `-mno-red-zone`, because exception and future interrupt paths use the same
  stack;
- `-mno-sse -mno-mmx -mno-80387`, so the kernel does not depend on FPU state
  that Limine does not define;
- `-fno-pic -fno-pie -fno-stack-protector`, no runtime relocation or stack
  canary machinery;
- `-fno-asynchronous-unwind-tables -fno-unwind-tables`, no unwinder tables;
- `-fno-optimize-sibling-calls`, so test call frames remain visible to the
  frame-pointer unwinder;
- `-fcf-protection=none`, no CET instrumentation while the kernel has no CET
  setup;
- `-ffreestanding`, no hosted C library assumptions.

The linker uses `-nostdlib -static -no-pie -z noexecstack
-z max-page-size=0x1000 --build-id=none` and the kernel linker script. No
`libgcc` or host `libc` is linked. `nm -u` on each final ELF is empty and
`readelf -r` reports no relocations.

## Source map

| Path | Responsibility |
| --- | --- |
| `kernel/arch/x86_64/entry.asm` | Stack switch and C entry |
| `kernel/arch/x86_64/segments.asm` | GDT load, IDT stubs, test fault helpers |
| `kernel/arch/x86_64/serial.c` | COM1 polling driver |
| `kernel/arch/x86_64/cpu.c` | CPUID, MSR/CR controls, CPU report |
| `kernel/arch/x86_64/gdt.c` | GDT, TSS, IST stacks |
| `kernel/arch/x86_64/idt.c` | 256-entry IDT and IST wiring |
| `kernel/arch/x86_64/exceptions.c` | Dispatch, probes, page-fault decode |
| `kernel/arch/x86_64/pic.c` | 8259 remap and mask |
| `kernel/arch/x86_64/paging.c` | Kernel PML4, HHDM/image maps, walk/map/protect/unmap |
| `kernel/arch/x86_64/qemu_exit.c` | `isa-debug-exit` protocol |
| `kernel/mm/pmm.c` | Physical frame allocator, reservations, reclamation |
| `kernel/mm/heap.c` | Fixed 8 MiB first-fit heap |
| `kernel/mm/slab.c` | Page-backed slab caches |
| `kernel/boot.c` | Limine requests, boot snapshot/accessors, boot report |
| `kernel/acpi.c` | RSDP validation |
| `kernel/debug/console.c` | Serial-first console multiplexer |
| `kernel/debug/log.c` | Log-level prefixing |
| `kernel/debug/panic.c` | Panic report and halt/exit |
| `kernel/debug/symbols.c` | Symbol table validation and lookup |
| `kernel/debug/unwind.c` | Frame-pointer capture and trace printing |
| `kernel/drivers/fb_console.c` | Framebuffer text console and pixel helpers |
| `kernel/lib/string.c` | Freestanding memory/string routines |
| `kernel/lib/printf.c` | Formatter |
| `kernel/tests/ktest.c` | Test registration, reporting, exit |
| `kernel/tests/selftests.c` | M0/M1/M2 test order and panic injection hook |
| `kernel/tests/m0_tests.c` | Thirteen M0 boot/library tests |
| `kernel/tests/m1_tests.c` | Fifteen M1 CPU/exception/diagnostic tests |
| `kernel/tests/m2_tests.c` | Nineteen PMM/paging/heap/slab tests |
| `kernel/main.c` | Boot orchestration and M2 ordering |
| `kernel/linker.lds` | High-half layout, program headers, `.ksymtab` reservation |
| `tools/gen-symbols.py` | Two-pass runtime symbol table generator |
| `include/` | Kernel headers and freestanding C headers |
| `third_party/limine/limine.h` | Pinned 0BSD Limine protocol header |
| `third_party/fonts/font8x8_basic.h` | Pinned public-domain 8×8 font |

## Ownership boundary after M2

The kernel owns:

- its loaded image, `.bss` main stack, and the three IST stacks;
- the live GDT, TSS, and IDT;
- the CPU control bits it explicitly enables;
- the PIC remap/mask state;
- the kernel-owned PML4 and all page tables built for the HHDM, kernel image,
  and heap;
- the physical frame allocator over Limine's memory map, including the
  kernel image, frame 0, ACPI, framebuffer, and non-usable reservations;
- the 8 MiB heap and its slab caches;
- COM1 output, the framebuffer text console, panic reporting, the unwinder,
  and the generated symbol table.

Limine's boot data no longer owns anything the kernel needs: the values are
copied into `.bss` before `bootloader-reclaimable` frames are released. The ACPI
tables themselves are still not parsed or mapped; only the RSDP response is
retained. The bootloader stack is abandoned and its reclaimable pages are
returned to the PMM.

Interrupts remain disabled, there is one CPU, and no ring-3 path exists. There
is one supervisor-only address space; per-process address spaces, demand
paging, COW, file-backed mappings, swap, and page-table-frame reclamation are
later work. The heap is fixed-size, and the HHDM covers `0..4 GiB` plus
framebuffer chunks rather than all physical memory.
