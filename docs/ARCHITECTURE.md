# Architecture — Stage 1, M1

## Scope

M1 builds on the M0 boot foundation. It takes ownership of the CPU structures
needed for controlled fault handling — the GDT, TSS, IST stacks, IDT, and the
exception entry path — and adds structured diagnostics, a frame-pointer
unwinder, a generated runtime symbol table, and a framebuffer text console.

M1 still **does not** own page tables, physical memory, interrupts, application
processors, or user mode. The CPU runs on one bootstrap processor in ring 0
with interrupts disabled. Those boundaries are part of the M1 result: passing
the M1 gate is not a claim that the kernel is a general-purpose or
Linux-compatible system.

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
                    +-- builds page tables, HHDM, and a bootloader stack
                    +-- jumps to _start
                          |
                          +-- entry.asm: cli, cld, switch to the kernel stack
                          +-- kmain:
                                serial_init
                                print the M1 build banner
                                validate Limine base revision 6
                                symbols_init (generated .ksymtab)
                                cpu_detect + cpu_apply_controls + cpu_report
                                gdt_init (GDT, TSS, IST stacks)
                                idt_init (256 gates and stubs)
                                pic_init (remap and mask)
                                fb_console_init (best effort)
                                boot_report
                                self-tests -> QEMU exit 33/35
                                  or release idle loop
```

The order matters: the symbol table is validated before any panic or trace can
use it, CPU controls are applied before the kernel relies on them, and the IDT
is installed before the self-tests deliberately fault. The framebuffer console
starts after the serial console and mirrors output only after initialization
succeeds.

The Limine configuration uses `timeout: 0`, so the sole entry is selected
immediately. The menu is still available by holding a key during boot.

## Linker and runtime layout

The kernel is a non-PIE ELF64 executable linked in the topmost 2 GiB, as
required by the Limine protocol. The recorded self-test build has this layout:

| Virtual address | Section | Size | Permissions | Purpose |
| --- | --- | ---: | --- | --- |
| `0xffffffff80000000` | `.limine_requests` | `0x2e0` | RW | Base revision, markers, ten requests |
| `0xffffffff80001000` | `.text` | `0x7ffd` | RX | Entry, CPU/architecture code, tests |
| `0xffffffff80009000` | `.rodata` | `0x3a00` | R | Strings, tables, constant data |
| `0xffffffff8000d000` | `.data` | `0x400` | RW | Initialized writable state |
| `0xffffffff8000d400` | `.bss` | `0x1d250` | RW, NOBITS | Zeroed state, stacks, GDT/IDT/TSS |
| `0xffffffff8002a650` | `.ksymtab` | `0x10000` | RW | Fixed-size runtime symbol table |
| `0xffffffff8003a650` | `__kernel_end` | — | — | End of the loaded image |

`__kernel_start` is exactly `0xffffffff80000000`; the recorded self-test entry
point is `0xffffffff80008520` (`_start`). The physical load address is chosen
by Limine; the recorded BIOS/TCG run loaded the image at `0x1feab000`. Release
builds omit the test objects, so their section sizes and addresses differ; the
fixed `.ksymtab` reservation and layout rules are the same.

The four program headers separate the request block (writable because Limine
stores response pointers there), executable text, read-only data, and writable
data/BSS. `.bss` is NOBITS; however, because the `.ksymtab` PROGBITS section
follows it in the same RW segment, the segment's file size spans the `.bss`
virtual range. The ELF therefore carries zero padding over that range (a sparse
hole on this filesystem) rather than serializing live stack contents. Limine
still maps the range writable and zero-filled.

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
transition. M1 has no ring-3 transition, so `rsp0` is configured and validated
but not exercised. Three separate 16 KiB stacks in `.bss` are wired to the
double-fault, NMI, and machine-check IST slots. There is no guard page below any
of these stacks, so overflow is not detected by hardware.

The Limine-provided stack is abandoned, not reclaimed. No memory is reclaimed
in M1.

## Limine requests

All requests are `volatile` objects in `.limine_requests`, enclosed by the
protocol start/end markers and kept by the linker script. Limine reported ten
requests:

| Request | Use |
| --- | --- |
| `limine_bootloader_info_request` | Loader name and version |
| `limine_firmware_type_request` | BIOS vs UEFI64 |
| `limine_executable_cmdline_request` | Kernel command line (`m1`) |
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

All pointers returned by Limine already include the HHDM offset. The kernel
reads them directly; M1 has no identity-map assumptions and does not reclaim
bootloader-reclaimable memory.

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

NX is enabled at the CPU level, but the page tables are still Limine's, so
there is no kernel-owned NX/W^X policy yet. SMEP/SMAP are enabled when
available. M1 has no user pointers; future user access must use checked copy
helpers rather than raw dereferences.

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
for a later ring-3 stage, but M1 does not enter ring 3.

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

The recorded selftest table is at `0xffffffff8002a650`, size `0x10000`;
`__kernel_end` is `0xffffffff8003a650`. First-pass and final addresses match
for `__kernel_start`, `__kernel_end`, `__ksymtab_start`, `__ksymtab_end`,
`_start`, and `kmain`. `symbols_init()` validates ordering, names, and the
terminator; lookup is a binary search. The table holds 449 symbols in
self-test/panic builds and 406 in release builds.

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
| `kernel/arch/x86_64/qemu_exit.c` | `isa-debug-exit` protocol |
| `kernel/boot.c` | Limine requests, boot report, memmap/RSDP diagnostics |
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
| `kernel/tests/selftests.c` | M0/M1 test order and panic injection hook |
| `kernel/tests/m0_tests.c` | Thirteen M0 boot/library tests |
| `kernel/tests/m1_tests.c` | Fifteen M1 CPU/exception/diagnostic tests |
| `kernel/main.c` | Boot orchestration |
| `kernel/linker.lds` | High-half layout, program headers, `.ksymtab` reservation |
| `tools/gen-symbols.py` | Two-pass runtime symbol table generator |
| `include/` | Kernel headers and freestanding C headers |
| `third_party/limine/limine.h` | Pinned 0BSD Limine protocol header |
| `third_party/fonts/font8x8_basic.h` | Pinned public-domain 8×8 font |

## Ownership boundary after M1

The kernel owns:

- its loaded image, `.bss` main stack, and the three IST stacks;
- the live GDT, TSS, and IDT;
- the CPU control bits it explicitly enables;
- the PIC remap/mask state;
- COM1 output, the framebuffer text console, panic reporting, the unwinder,
  and the generated symbol table.

Limine still owns the page tables, the HHDM, the physical memory map, the ACPI
tables, and bootloader-reclaimable memory. The bootloader stack is abandoned but
not reclaimed. The kernel writes to the framebuffer but has no allocator or
ownership claim over physical memory.

Interrupts remain disabled, there is one CPU, and no ring-3 path exists. M2 is
the transition to kernel-owned memory: a physical frame allocator over the
Limine memory map, kernel-owned 4-level page tables, W^X/NX policy, guard pages,
and a heap/slab allocator. None of that is present in M1.
