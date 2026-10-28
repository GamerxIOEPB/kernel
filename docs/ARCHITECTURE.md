# Architecture — Stage 3, M5

## Scope

M1 built on the M0 boot foundation and took ownership of the CPU structures
needed for controlled fault handling — the GDT, TSS, IST stacks, IDT, and the
exception entry path — plus structured diagnostics, a frame-pointer unwinder, a
generated runtime symbol table, and a framebuffer text console.

M2 added kernel-owned memory management: a physical frame allocator over the
Limine map, kernel-owned 4-level page tables with W^X/NX policy and guard pages,
an 8 MiB heap, and page-backed slab caches. It also snapshots bootloader data
before reclaiming bootloader memory.

M3 added interrupt and time ownership: validated ACPI discovery, a fixed
LAPIC/I/O APIC/HPET MMIO window, xAPIC enablement, I/O APIC masking, HPET
initialization, an IRQ registry and dispatch path with LAPIC EOI, a calibrated
100 Hz LAPIC timer, and a monotonic 10 ms clock.

M4 adds application-processor and scheduling ownership: Limine MP startup,
per-CPU state addressed through `%gs:0`, per-CPU GDT/TSS/IST and boot/idle
stacks with guard pages, four IPI vectors, synchronous TLB shootdowns wired
into page-table changes, cross-CPU calls, spinlocks and atomics, and a
preemptive per-CPU round-robin scheduler. Four CPUs are tested; the static limit
is eight.

M5 adds user-mode ownership: a Limine module snapshot for a separately built
init ELF, ELF64 validation and loading into user pages, a fixed user stack,
U/S propagation through the page tables, checked user copies under SMEP/SMAP,
a `syscall` entry path and custom five-call ABI, one pinned ring-3 init thread,
and process-only termination for CPL3 faults.

M5 still **does not** own device interrupts, multiple processes, or a full
process model. Every I/O APIC redirection and the legacy PIC remain masked, so
the LAPIC timers and IPIs are the only interrupt sources. There is one init
process on the BSP sharing the kernel PML4; no process table, second process,
`fork`/`exec`/`waitpid`, signals, per-process address space, KPTI, demand
paging, or user execution on an AP exists. The allocator covers only physical
memory below 4 GiB, and the heap does not grow. Those boundaries are part of
the M5 result: passing the M5 gate is not a claim that Stage 4 or later stages
are complete or that the kernel is a general-purpose or Linux-compatible
system.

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
                                print the M5 build banner
                                validate Limine base revision 6
                                boot_snapshot (copy and detach Limine data)
                                symbols_init (generated .ksymtab)
                                cpu_detect + cpu_apply_controls + cpu_report
                                percpu_init (GS base, per-CPU stacks)
                                gdt_init (per-CPU GDT, TSS, IST stacks)
                                idt_init (256 gates and stubs)
                                pic_init (remap and mask)
                                pmm_init + pmm_report
                                paging_init (new PML4, CR3 switch)
                                heap_init
                                module_init + module_report
                                fb_console_init
                                boot_report
                                user_init (syscall MSRs)
                                irq_init
                                acpi_init + acpi_report
                                apic_init + apic_report
                                timer_init + timer_report
                                smp_init (MP validation, AP startup)
                                pmm_reclaim_bootloader
                                self-tests -> QEMU exit 33/35
                                  or sched_init + sched_start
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
every AP has switched to kernel state. The MP records are detached before the
PMM releases bootloader memory. The module snapshot also precedes reclamation:
Limine owns the module bytes, so they are copied into the kernel arena while
that memory is still valid. `user_init` programs the syscall MSRs before any
ring-3 thread can exist. The self-tests therefore run in the
post-reclamation state, with the APs parked until the scheduler tests start
them.

The Limine configuration uses `timeout: 0`, so the sole entry is selected
immediately. The menu is still available by holding a key during boot.

## Linker and runtime layout

The kernel is a non-PIE ELF64 executable linked in the topmost 2 GiB, as
required by the Limine protocol. The recorded M5 self-test build has this
layout:

| Virtual address | Section | Size | Permissions | Purpose |
| --- | --- | ---: | --- | --- |
| `0xffffffff80000000` | `.limine_requests` | `0x370` | RW | Base revision, markers, twelve requests |
| `0xffffffff80001000` | `.text` | `0x1c97a` | RX | Entry, CPU, memory, interrupt, SMP, scheduler, user/syscall code, tests |
| `0xffffffff8001e000` | `.rodata` | `0xbda0` | R | Strings, tables, constant data |
| `0xffffffff8002a000` | `.data` | `0x408` | RW | Initialized writable state |
| `0xffffffff8002b000` | `.bss` | `0x40e000` | RW, NOBITS | Zeroed state, PMM bitmaps, heap/slab, per-CPU state, stacks, GDT/IDT/TSS, 2 MiB module arena |
| `0xffffffff80439000` | `.ksymtab` | `0x20000` | RW | Fixed-size runtime symbol table |
| `0xffffffff80459000` | `__kernel_end` | — | — | End of the loaded image |

`__kernel_start` is exactly `0xffffffff80000000`; the recorded self-test entry
point is `0xffffffff8001cdc0` (`_start`). The physical load address is chosen
by Limine; the recorded BIOS/TCG self-test run loaded the image at
`0x1f60b000`. Release builds omit the test objects, so their section sizes and
addresses differ; the fixed `.ksymtab` reservation and layout rules are the
same.

The linker script defines `__bss_start` at `__data_end`
(`0xffffffff8002a408`), while the `.bss` output section begins at the next
4 KiB boundary, `0xffffffff8002b000`. The 0x0bf8-byte gap is inside the RW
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

The BSP keeps that 64 KiB main stack and adopts it as its boot thread in the
scheduler. Each AP starts on its own 32 KiB per-CPU boot stack, and every CPU
has a separate 32 KiB idle stack plus 16 KiB double-fault, NMI, and
machine-check IST stacks. All of these stacks live in `.bss` (inside
`struct percpu` for AP and idle/IST stacks) and have an unmapped 4 KiB guard
page directly below them; the main stack's guard is proven by
`paging.guards`, and the per-CPU and scheduler guards are unmapped during
initialization. The per-CPU TSS `rsp0` points at that CPU's current kernel
stack top. M5 uses it for the actual CPL3→CPL0 transition: both syscalls and
hardware interrupts from the init thread land on that thread's kernel stack.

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
| `limine_module_request` | Boot module list, used for `/boot/init.elf` |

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
4 GiB is direct-mapped, so ACPI tables and the LAPIC/I/O APIC/HPET blocks must
be below 4 GiB.

The kernel image is mapped with 4 KiB pages: RX text, read-only NX rodata, and
RW NX data/BSS, all supervisor-only. The page at `kernel_stack_guard` is
unmapped before the CR3 switch, and `paging_init()` verifies the
`__kernel_start` translation afterward. `paging_flush_tlb()` toggles CR4.PGE
around the CR3 reload so global inherits from Limine cannot survive.

M3 adds one non-HHDM mapping region: `APIC_MMIO_WINDOW_BASE =
0xffffe00000000000` with three 4 KiB pages for the LAPIC, I/O APIC, and HPET.
Those leaves are writable, supervisor-only, NX, global, and cache-disabled
(`PAGE_PCD | PAGE_PWT`). There is no general `ioremap` or device-mapping
allocator; the window is fixed and mapped once during APIC initialization.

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
framebuffer when the framebuffer console is ready. From M4 onward a global
spinlock with interrupt disabling serializes whole writes, so messages from
different CPUs are not character-interleaved; panic output bypasses the lock.
Before framebuffer initialization, output is serial-only. The serial driver has
no interrupt or input path.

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

NX is enabled at the CPU level, and M3–M5 retain the kernel-owned page tables
that apply W^X/NX policy to the kernel image (see
[Kernel page tables](#kernel-page-tables)). SMEP/SMAP are enabled when
available. M5 adds user mappings and routes every user access through the
checked copy helpers rather than raw dereferences.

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

The 104-byte TSS has `rsp0` set to that CPU's kernel stack top, IST1/IST2/IST3
set to the tops of its separate double-fault, NMI, and machine-check stacks,
and `iomap_base` set past the end of the TSS. Installation uses `lgdt`, a far
return to reload CS, explicit reloads of DS/ES/FS/GS/SS, and `ltr`. M4 runs this
path once per CPU, and each CPU's `struct percpu` contains its own GDT entries,
GDT pointer, TSS, and IST stacks.

Immediately after installation, `KASSERT` checks the live CS, SS, and task
register. `arch.gdt` validates the SGDT pointer, descriptor configuration bits,
selectors, task register, `rsp0`, all three IST pointers, their alignment,
their distinctness, and that IST1 lies inside the kernel image.

The CPU owns the accessed bit on loaded segment descriptors and the busy bit on
the loaded TSS. The test masks those hardware-updated bits when checking the
configured attributes, then checks the live selectors and task register
separately. The user code/data descriptors are used by the M5 ring-3
transition; the TSS `rsp0` remains the kernel-stack target for CPL3 traps.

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
are wired to IST1, IST2, and IST3 respectively. All 256 gates are interrupt
gates, so IF is cleared on entry and external handlers do not nest.

`exception_dispatch()` treats vectors 0–31 as CPU exceptions and vectors 32–255
as external interrupts. The external range is routed to `irq_dispatch()` (see
[IRQ dispatch](#irq-dispatch)); the exception probe and panic paths do not see
external vectors. Vector `0xFF` is the LAPIC spurious vector and is not given an
EOI. Every other external dispatch ends with a LAPIC EOI.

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

M4 onward retains the remap-and-mask state but enables the per-CPU LAPIC
timers and the IPI vectors. The PIC remains fully masked, so it cannot deliver
an interrupt. `sti` is executed only when the timer tests or the scheduler need
interrupts, and in the release scheduler/init/idle path after the timers have
been calibrated and started.

### ACPI discovery

`kernel/acpi.c` validates the RSDP response captured by the boot snapshot. It
checks the signature, the 20-byte v1 checksum, and, for revision 2 or later, the
36-byte minimum length, the declared length (20–4096 bytes), and the extended
checksum. It then follows XSDT when the RSDP is revision 2+ and the XSDT address
is nonzero; otherwise it follows RSDT.

The root table must have the expected `RSDT`/`XSDT` signature, a valid standard
checksum, an entry-aligned length, no more than 32 entries, and every entry
below 4 GiB. Zero entries are skipped. Each table header is validated for
signature, length (at least 36 bytes, at most 1 MiB), and checksum before it is
retained. A table that fails validation is counted invalid and does not become
usable. Exactly one FADT (`FACP`) and one MADT (`APIC`) are required; at most one
HPET is allowed. A missing, duplicated, or unparsable critical table fails ACPI
initialization.

FADT parsing requires at least `0x50` bytes and a usable PM timer port, using
the extended address when the legacy field is zero. The timer is 24-bit or
32-bit according to the FADT flags. MADT parsing accepts processor LAPIC
(type 0), I/O APIC (type 1), interrupt source override (type 2), NMI source
(type 4), LAPIC address override (type 5), and x2APIC (type 9) records. Every
record is bounds-checked; LAPIC and I/O APIC addresses must be aligned, and
multiple LAPIC address overrides are rejected. The parser retains up to eight
LAPICs, four I/O APICs, sixteen interrupt overrides, and four NMI sources.

HPET parsing requires a system-memory address below 4 GiB, 4 KiB alignment,
and a body of at least 56 bytes, and records the block ID, address, timer
count, minimum tick, and page-protection field. Tables are read through the HHDM
and remain mapped for the kernel lifetime. There is no ACPI table copy, AML
interpreter, MCFG/SRAT/other consumer, hotplug handling, or table unmap.

### LAPIC, I/O APIC, HPET, and MMIO

`kernel/arch/x86_64/apic.c` maps three 4 KiB pages at the fixed window
`0xffffe00000000000`: LAPIC at offset 0, I/O APIC at `+0x1000`, and HPET at
`+0x2000`. The leaves are writable, supervisor-only, NX, global, and
cache-disabled (`PAGE_PCD | PAGE_PWT`). There is no general `ioremap`.

LAPIC setup reads `IA32_APIC_BASE`, rejects firmware-left-enabled x2APIC, writes
the ACPI/current base with the enable bit, verifies the enable bit, and maps the
page. It records the LAPIC ID and version, compares the ID with the CPUID APIC
ID (recording a warning on a mismatch; the test requires agreement), masks the
timer, thermal, performance, LINT0, LINT1, and error LVTs, clears TPR, writes
the spurious-vector register as `0xFF | (1 << 8)` to enable the APIC, and clears
ESR with the required two reads.

M3, M4, and M5 require exactly one I/O APIC; a MADT describing any other count
fails initialization rather than leaving an unexamined controller. The driver
maps the controller, validates a nonzero version and a maximum redirection not
above `0x77`, masks every redirection register, and reads each one back to prove
the mask stuck. No redirection is ever routed or unmasked.

HPET setup validates a nonzero revision, at least one timer, a 32- or 64-bit
counter encoding, and a nonzero femtosecond period. It enables the main counter
if firmware left it stopped, reads the configuration back, and reads the
main-counter register once; the `apic.hpet` test later confirms the counter
advances. The HPET is not used as the clock source.

### IRQ dispatch

`kernel/irq.c` owns a 256-entry handler table and counters for dispatched,
handled, unhandled, EOI, and spurious events. Vectors 32–254 are registrable.
Registration rejects NULL handlers, out-of-range vectors, and duplicate
vectors; unregister requires the exact registered function. The table is
installed and cleared with compare-exchange atomics, so IPI registration and
dispatch can coexist with other CPUs online.

`exception_dispatch()` routes every vector ≥ 32 to `irq_dispatch()`. The
spurious vector increments `spurious` and returns without EOI. A registered
handler increments `handled` and runs; an unregistered vector increments
`unhandled`. Every other dispatch sends the LAPIC EOI and increments `eoi`
before it calls the handler, so a handler that context-switches cannot leave
the vector in service on the old thread's stack. After the handler,
`exception_dispatch()` decrements the per-CPU exception nesting depth, and the
scheduler may switch at IRQ exit through `sched_irq_exit()`. Handlers receive
the vector and the saved frame. There is no deferred bottom half, IRQ
threading, per-vector affinity, dynamic vector allocation, or interrupt-safe
allocator.

### Timer and monotonic clock

`kernel/arch/x86_64/timer.c` calibrates the LAPIC timer over 50 ms against the
ACPI PM timer at 3,579,545 Hz. A TSC-frequency calibration path exists, but ACPI
discovery currently rejects a FADT without a usable PM timer, so the boot path
and every recorded test use the PM timer. Calibration programs divide-by-16 and
a one-shot `0xFFFFFFFF` count while the LVT timer is masked, measures the
elapsed LAPIC and reference ticks, derives the LAPIC frequency with rounding,
and computes a 100 Hz period. Accepted frequencies are 100 kHz–1 GHz; zero
counts, overflow, and out-of-range results fail initialization.

The calibrated timer is then programmed in periodic mode but left masked, so
boot-time tests and CPU fault probes cannot take an asynchronous interrupt.
`timer_start()` clears and reloads the counter, unmasks the LVT timer with the
periodic bit, and marks the timer started. M5 inherits the per-CPU timer
startup through `timer_start_ap()`. The release build starts the BSP timer,
adopts the BSP boot context, starts every AP timer as the AP enters the
scheduler, executes `sti`, starts the separate ring-3 init process, waits for
it to exit with status 0, prints `M5 boot complete; ring-3 init exited
status=0; SMP scheduler active on 4 CPUs, idling`, and idles in the per-CPU
idle threads. The self-test build starts the BSP timer for the M3
timer tests and the full per-CPU timer set when `sched.init` starts the
scheduler; interrupts are disabled again around tests that do not need them.

`timer_ticks()` returns the calling CPU's 64-bit count of 10 ms periods;
`timer_cpu_ticks(cpu)` reads another CPU's count. The BSP's count also advances
the global monotonic clock, so `clock_monotonic_ns()` returns
`bsp_ticks * 10,000,000`. There is no wall clock, RTC, TSC clocksource,
one-shot/deadline mode, high-resolution timer, NTP-style adjustment, or
deadline scheduling. The HPET is initialized but never read by the clock.

### SMP, per-CPU state, and IPIs

`kernel/boot.c` requests the Limine MP response with
`LIMINE_MP_REQUEST_X86_64_X2APIC` omitted, so the bootloader uses xAPIC. The
snapshot validates that the CPU count is between 1 and `KERNEL_MAX_CPUS` = 8,
every record is non-NULL, xAPIC IDs fit in 8 bits, no LAPIC ID is duplicated,
and the BSP's LAPIC ID is present. It retains kernel copies of the CPU records
but deliberately keeps the live Limine records until `boot_mp_detach()`, because
the AP trampoline needs them. `boot_mp_detach()` runs only after every AP is
online and executing on kernel state, before PMM reclamation.

`kernel/percpu.c` owns a static, page-aligned array of eight `struct percpu`
objects. The first field is `self`; `cpu_write_msr(MSR_IA32_GS_BASE, ...)`
points `%gs` at the current object, and `percpu_current()` reads `%gs:0`. Each
object holds the CPU index, LAPIC ID/version, online/timer flags, kernel stack
top, exception nesting depth, timer and IPI counters, a private GDT and TSS,
and the boot, idle, double-fault, NMI, and machine-check stacks with their guard
pages. `gdt_init()` installs the BSP's GDT/TSS; `gdt_init_ap()` does the same on
an AP; both reload segments and restore `%gs` afterward. `percpu_unmap_guards()`
removes every stack guard page from the kernel page tables.

`kernel/smp.c:smp_init()` validates the MP response against the detected local
APIC, registers the four IPI vectors, and releases each non-BSP CPU through
`boot_mp_release_cpu()` with an `ap_bootstrap` block containing the kernel
stack top, kernel CR3, CPU index, and LAPIC ID. `ap_entry` loads CR3 and RSP,
calls `ap_main`, and never returns to Limine. `ap_main` initializes per-CPU
state, GDT/TSS/IST, IDT, CPU controls, and the local APIC, marks the CPU online,
and parks in `hlt` until `smp_scheduler_ready` is published; it then enters
`sched_ap_enter()`. Startup waits up to five seconds for every CPU to report
online and fails the boot if one is missing.

The four IPI vectors are fixed: reschedule `0xE0`, TLB `0xE1`, call `0xE2`, and
ping `0xE3`. `apic_send_ipi()` and `apic_send_ipi_all_but_self()` program the
per-CPU ICR under `ipi_lock` with interrupts disabled, because the ICR is a
single register pair and a preemption between the high and low writes would
corrupt the command. The ping handler increments `ipi_count`; the reschedule
handler sets `need_resched`; the TLB handler flushes the local TLB and increments
`tlb_acknowledgements`; the call handler runs the function from that CPU's
single call slot in interrupt context, then publishes `done` and clears
`pending`.

`smp_tlb_shootdown()` broadcasts to all other online CPUs, waits for
`online - 1` acknowledgements under a five-second deadline, and panics on
timeout or send failure. `paging_map_page()`, `paging_unmap_page()`, and
`paging_protect_page()` flush the caller's TLB and invoke the shootdown, so a
remote CPU cannot keep using a stale translation after a remap. The M4 test
remaps one virtual address to a second frame and reads the new contents from
every CPU.

`smp_call_async()` supports one outstanding function per target CPU; a second
request fails instead of queueing. `smp_call_wait()` waits for the slot's
`done` flag with a five-second TSC deadline. `smp_call_on_cpu()` combines the
two and executes directly when the target is the current CPU. The test suite
uses these paths for per-CPU self-pointer checks as well as the TLB test.

`include/kernel/spinlock.h` supplies an atomic-exchange spinlock with relaxed
polling, `pause`, release-store unlock, and irqsave/irqrestore variants.
`include/kernel/atomic.h` wraps acquire/release loads and stores, exchange,
fetch-add/sub, compare-exchange, and fences. The scheduler, console, IPI send
path, and TLB shootdown use spinlocks; the IRQ registry uses compare-exchange.
These are not fair/ticket locks and have no priority inheritance or lock
validation. The PMM, heap, and slab allocators have no locks and are not safe
for concurrent allocation; boot and tests allocate from one CPU at a time.

### Scheduler

`kernel/sched.c` owns a fixed table of `SCHED_MAX_THREADS` = 32 threads, one
per-CPU run queue, one idle thread per CPU, and per-CPU scheduling statistics.
A thread records its state, CPU, name, entry/argument, saved RSP, static stack
bounds, quantum, tick count, and switch count. Worker stacks are 16 KiB with an
unmapped guard page directly below; idle threads use the per-CPU idle stack,
and AP boot threads use the per-CPU boot stack. The BSP boot thread adopts the
main 64 KiB kernel stack in place with `rsp = 0`.

`SCHED_QUANTUM_TICKS` is 2. A timer tick increments the CPU's scheduler tick
counter and the current thread's tick count, decrements the quantum, and sets
`need_resched` when the quantum expires and another thread is queued. The
reschedule IPI sets the same flag. Handlers never call the scheduler directly.
`exception_dispatch()` sends the LAPIC EOI before running the handler and
decrements `exception_depth` after it; `sched_irq_exit()` then calls
`sched_schedule(true)` if a request is pending, so the switch happens with no
interrupt frame left on the old stack. Interrupts stay disabled through the
switch and are restored from the resuming thread's saved RFLAGS.

`sched_schedule()` locks the scheduler, consumes `need_resched`, keeps a
runnable current thread if the queue is empty, otherwise pops the next runnable
thread or falls back to the idle thread. A running non-idle thread is requeued
as ready; a running idle thread becomes blocked. It publishes the new current
thread, updates statistics, unlocks, and calls the assembly `context_switch()`
on `old->rsp`/`next->rsp`. A new thread starts through
`thread_entry_trampoline`, which calls its entry function and then
`sched_exit()`.

`sched_create()` pins a thread to a selected online CPU and rejects invalid
names, entries, CPU indexes, or a full table. `sched_yield()` requeues the
current thread; `sched_exit()` marks it finished and schedules away;
`sched_enter_idle()` blocks the current non-idle thread and enters the idle
loop, which enables interrupts and halts. `sched_start()` adopts the BSP boot
context. `sched_start_all_cpus()` starts the BSP timer, publishes
`smp_scheduler_ready`, sends reschedule IPIs to the APs, and waits up to five
seconds for every online CPU to report an enabled scheduler. Each AP starts its
own timer, parks its boot context, and enters the scheduler. The release path
then enables interrupts and idles; the self-test path starts the same machinery
from `sched.init` and creates pinned test workers.

There is no load balancing, migration after creation, priority or deadline
scheduling, EEVDF accounting, sleep/wakeup queue, blocking wait with timeout,
FPU state, or address-space context. A blocked thread is simply not runnable;
the tests wait by spinning with interrupts enabled, not by sleeping.

### Userland module and static arena

The Stage 3 userland is a separate build, not part of the kernel. `user/`
contains `entry.asm` (process entry, aligned stack handoff), `start.c` (calls
`user_main` and then `user_exit`), `init.c` (the ring-3 checks),
`include/userlib.h` (inline syscall wrappers), `user.lds`, and its own
`Makefile`. It links at
`0x400000` with its own `_start`, and the only header it shares with the
kernel is `uapi/syscall.h`.

The top-level build produces `build/<kind>/user/init.elf` with that Makefile;
`tools/make-iso.sh` installs it as `/boot/init.elf`, and `limine.conf` names
`module_path: boot():/boot/init.elf`. The kernel command line deliberately
stays `m4` because the frozen M2 `boot.snapshot` test asserts that exact
string. The milestone is identified by the build banner and evidence, not by
changing the tested command line.

`kernel/module.c` requests the Limine module response, limits the list to 8
modules and 128-byte paths, rejects images larger than 16 MiB, and copies each
image into a static 2 MiB arena in `.bss` with 16-byte alignment. The copy
happens before `pmm_reclaim_bootloader()`, because Limine owns the original
pages. The arena is deliberately not heap-backed: module initialization runs
before the frozen M2 heap/slab tests, whose exact accounting would otherwise
change. `module_report()` prints the count and arena use; `module_get(0)` is
the init image consumed by the loader. No userland bytes or user symbols are
compiled into the kernel image.

### ELF64 validation and loading

`kernel/elf.c` separates parsing from mapping. `elf_validate()` accepts a
little-endian ELF64 `ET_EXEC` image for `EM_X86_64`, with 64-byte headers,
56-byte program headers, a maximum of 64 program headers, and at most 8
PT_LOAD segments. It rejects bad magic/class/data/version/type/machine,
zero/oversized program-header counts, tables outside the image, overflowed
ranges, empty segments, file size larger than memory size, unsupported
permission bits, W+X segments, non-power-of-two or incongruent alignment, and
segments whose page ranges overlap. Every PT_LOAD address range must be inside
the user window, and the entry point must lie in an executable segment.

`kernel/user.c:user_process_load()` applies the image. It limits the image to
`[0x400000, 0x7ffff00000 - 16 KiB)`, allocates one zeroed 4 KiB frame per
segment page (up to `USER_PROCESS_MAX_PAGES` = 64), copies the file-backed
prefix, and maps each page with `PAGE_USER`. Writable segments get
`PAGE_WRITE`; non-executable segments get `PAGE_NX`. Every mapping is recorded
in the process page list for teardown.

The stack is a fixed 16 KiB mapping ending at `0x7ffff00000`,
writable/NX. The loader writes `argc`, `argv[0]`, and a NULL terminator near
the top and copies `argv[0]` from the module path (or `/init` for direct
loads). The returned RSP is aligned for the SysV ABI. Teardown queries each
tracked page, reports an owner change, unmaps it, frees the recorded frame, and
marks the process unloaded.

There is one page-table hierarchy. `paging_map_page()` and the lower-level
table allocation now propagate `PAGE_USER` through every newly created or
shared intermediate table, so U/S is set at P4D/PUD/PD/PT levels for user
leaves while kernel mappings stay supervisor-only. The init process shares the
kernel PML4; there is no per-process PML4, CR3 switch, or KPTI. User mappings
are therefore visible to every CPU, and map/unmap still use the M4 TLB
shootdown. Only the BSP executes user code in this milestone.

### Checked user copies

User pointers are never dereferenced directly by kernel C code.
`user_range_valid(address, length, write)` rejects length truncation,
non-canonical addresses, addresses outside the user window, overflow, unmapped
pages, supervisor-only leaves, huge pages, and non-writable destinations for
writes. It walks every page in the range; a zero-length range is valid.

`copy_from_user()` and `copy_to_user()` validate the complete range first and
then wrap the copy in `stac`/`clac` when SMAP is active. A validation failure
returns false without faulting, which the syscall layer translates to
`-UAPI_EFAULT`. SMEP and SMAP are enabled by `cpu_apply_controls()` when the
CPU advertises them; the checked-copy path is what makes SMAP safe. The init
program deliberately passes `0xdead00` to `write` and receives `-EFAULT`,
proving the rejection path without a kernel fault.

### Syscall ABI and entry

`uapi/syscall.h` defines a deliberately non-Linux contract. `rax` carries the
syscall number; arguments 1–6 use `rdi`, `rsi`, `rdx`, `r10`, `r8`, `r9`; the
return value is in `rax`, and negative values are `-UAPI_E*`. The five valid
numbers are `write=1`, `exit=2`, `getpid=3`, `yield=4`, and `gettid=5`; 0 and
numbers above 5 return `-UAPI_ENOSYS`. `write` accepts stdout (1) and stderr
(2), copies through a bounded kernel buffer, and writes with
`console_write`; `exit` records the status and never returns; `getpid` returns
1; `gettid` returns the scheduler thread id + 1; `yield` calls `sched_yield()`.

`syscall_init()` programs EFER.SCE, STAR with the kernel CS/SS selectors,
LSTAR with `syscall_entry`, and FMASK to clear IF, TF, DF, AC, and NT. It reads
EFER and LSTAR back and fails initialization if the values did not stick. The
MSRs are programmed on the BSP, the only CPU that enters ring 3 in M5.

`usermode_enter()` loads user data selectors, builds an `iretq` frame with user
CS `0x23`, SS `0x1B`, and RFLAGS `0x202`, clears the general registers, executes
`swapgs`, and enters at the ELF entry with the constructed RSP. On `syscall`,
the CPU has already loaded the kernel CS/SS from STAR; `syscall_entry` executes
`swapgs`, saves the user RSP at `%gs:16`, loads the kernel stack from `%gs:8`,
and builds a 22-word frame with the same layout as `struct exception_frame`
(user SS/RSP/RFLAGS/CS/RIP, vector, error code, and 15 GPRs). It enables
interrupts, calls `syscall_dispatch()`, restores the registers, discards the
vector/error words, and returns with `cli; swapgs; iretq`. The push order is
matched to `struct syscall_frame`; the end-to-end `user.init` test is what
proves the register frame, because a unit copy test alone cannot detect a
reversed frame.

Hardware interrupts from CPL3 use the regular IDT stubs. The stub tests the
saved CS and conditionally `swapgs`; the return path swaps back only for a CPL3
frame. The TSS `rsp0` and `%gs:8` both name the current thread's kernel stack,
so syscalls and interrupts from user mode land on the same stack.

### Init lifecycle

`user_init()` verifies and reports the user base/stack and programs the syscall
MSRs. `user_start_init()` loads module 0 through `user_process_load()`, then
creates one scheduler thread named `user-init`, pinned to the BSP, and records
pid 1. In the recorded run it is scheduler thread 18 and tid 19 (the scheduler
slot plus one); in the release run it is thread 8 and tid 9 because fewer test
threads exist.

The thread sets `%gs:8` and TSS `rsp0` to its kernel stack top, then enters
ring 3. `user_exit_current()` records the status, marks the process completed,
updates statistics, prints the exit line, and calls `sched_exit()`. On a CPL3
fault, `user_terminate_from_exception()` records vector/error/RIP/CR2, marks
the process failed, increments the fault count, and schedules away; the kernel
does not panic. That check runs before `exception_depth` is incremented because
the abandoned frame never returns to decrement it, so a later timer interrupt
cannot mistake the CPU for a nested exception.

`user_process_wait()` spins with interrupts enabled until the thread is
finished and the process completed, with a TSC deadline. The release path
waits up to 30 seconds and panics unless init exits with status 0, prints
`M5 boot complete; ring-3 init exited status=0; SMP scheduler active on 4
CPUs, idling`, and enters the idle loop. The self-test `user.init` uses the
same wait, validates the syscall statistics, then destroys the process and
unmaps its pages.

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

1. The first link includes a fixed 128 KiB `.ksymtab` reservation before
   `__kernel_end`.
2. The script reads `nm -n --defined-only` output, keeps defined text/data/BSS
   symbols below `__ksymtab_start`, and emits sorted 16-byte records plus a
   zero terminator as NASM `.ksymtab` data.
3. The second link fills the reservation. Because the reservation size is
   fixed, no code or data address moves.

The recorded M5 self-test table is at `0xffffffff80439000`, size `0x20000`;
`__kernel_end` is `0xffffffff80459000`. First-pass and final addresses match
for `__kernel_start`, `__kernel_end`, `__ksymtab_start`, `__ksymtab_end`,
`_start`, and `kmain`. `symbols_init()` validates ordering, names, and the
terminator; lookup is a binary search. The table holds 813 symbols in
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
  offsets, symbol-record size (16), RSDP v2 size (36), and ACPI SDT header size
  (36).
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
| `kernel/arch/x86_64/ap_entry.asm` | Limine AP trampoline entry and kernel stack/CR3 switch |
| `kernel/arch/x86_64/context.asm` | Scheduler context switch and new-thread trampoline |
| `kernel/arch/x86_64/usermode.asm` | Ring-3 entry, syscall gate, and `iretq` return |
| `kernel/arch/x86_64/segments.asm` | GDT load, IDT stubs, conditional `swapgs`, test fault helpers |
| `kernel/arch/x86_64/serial.c` | COM1 polling driver |
| `kernel/arch/x86_64/cpu.c` | CPUID, MSR/CR controls, CPU report |
| `kernel/arch/x86_64/gdt.c` | Per-CPU GDT, TSS, IST stacks |
| `kernel/arch/x86_64/idt.c` | 256-entry IDT and IST wiring |
| `kernel/arch/x86_64/exceptions.c` | Dispatch, probes, page-fault decode, IRQ-exit hook |
| `kernel/arch/x86_64/pic.c` | 8259 remap and mask |
| `kernel/arch/x86_64/apic.c` | MMIO window, LAPIC, I/O APIC, HPET, IPI send |
| `kernel/arch/x86_64/timer.c` | LAPIC timer calibration, per-CPU 100 Hz tick, monotonic clock |
| `kernel/arch/x86_64/paging.c` | Kernel PML4, HHDM/image maps, walk/map/protect/unmap, TLB shootdown |
| `kernel/arch/x86_64/qemu_exit.c` | `isa-debug-exit` protocol |
| `kernel/mm/pmm.c` | Physical frame allocator, reservations, reclamation |
| `kernel/mm/heap.c` | Fixed 8 MiB first-fit heap |
| `kernel/mm/slab.c` | Page-backed slab caches |
| `kernel/boot.c` | Limine requests, boot/MP snapshot, accessors, report |
| `kernel/acpi.c` | RSDP/RSDT/XSDT/FADT/MADT/HPET discovery |
| `kernel/irq.c` | External IRQ registry, dispatch, stats, LAPIC EOI |
| `kernel/percpu.c` | Per-CPU state, `%gs` base, stack bounds and guards |
| `kernel/smp.c` | MP startup, IPIs, cross-CPU calls, TLB shootdown |
| `kernel/sched.c` | Per-CPU run queues, threads, context switch, preemption |
| `kernel/module.c` | Limine module snapshot into a static 2 MiB arena |
| `kernel/elf.c` | ELF64 validation and segment description |
| `kernel/user.c` | User mappings, stack, checked copies, init lifecycle |
| `kernel/syscall.c` | Syscall table, handlers, MSR setup, statistics |
| `kernel/debug/console.c` | Serial-first, spinlock-serialized console multiplexer |
| `kernel/debug/log.c` | Log-level prefixing |
| `kernel/debug/panic.c` | Panic report and halt/exit |
| `kernel/debug/symbols.c` | Symbol table validation and lookup |
| `kernel/debug/unwind.c` | Frame-pointer capture and trace printing |
| `kernel/drivers/fb_console.c` | Framebuffer text console and pixel helpers |
| `kernel/lib/string.c` | Freestanding memory/string routines |
| `kernel/lib/printf.c` | Formatter |
| `kernel/tests/ktest.c` | Test registration, reporting, exit |
| `kernel/tests/selftests.c` | M0/M1/M2/M3/M4/M5 test order and panic injection hook |
| `kernel/tests/m0_tests.c` | Thirteen M0 boot/library tests |
| `kernel/tests/m1_tests.c` | Fifteen M1 CPU/exception/diagnostic tests |
| `kernel/tests/m2_tests.c` | Nineteen PMM/paging/heap/slab tests |
| `kernel/tests/m3_tests.c` | Ten ACPI/APIC/IRQ/timer tests |
| `kernel/tests/m4_tests.c` | Ten SMP/IPI/scheduler tests |
| `kernel/tests/m5_tests.c` | Five ELF/syscall/ring-3 tests |
| `kernel/main.c` | Boot orchestration and M5 ordering |
| `kernel/linker.lds` | High-half layout, program headers, `.ksymtab` reservation |
| `tools/gen-symbols.py` | Two-pass runtime symbol table generator |
| `include/` | Kernel headers and freestanding C headers |
| `uapi/syscall.h` | Shared non-Linux syscall ABI for kernel and userland |
| `user/Makefile` | Separate freestanding userland build |
| `user/entry.asm` | User `_start`, argc/argv handoff |
| `user/start.c` | Calls `user_main` and exits through the ABI |
| `user/init.c` | Ring-3 init checks, writable marker, syscall stress |
| `user/include/userlib.h` | Inline user-side syscall wrappers |
| `user/user.lds` | User image at `0x400000` with RX/RW segments |
| `third_party/limine/limine.h` | Pinned 0BSD Limine protocol header |
| `third_party/fonts/font8x8_basic.h` | Pinned public-domain 8×8 font |

## Ownership boundary after M5

The kernel owns:

- its loaded image, the BSP's 64 KiB main stack, and every per-CPU boot, idle,
  and IST stack with its guard page;
- the live per-CPU GDT/TSS sets and the shared IDT;
- the CPU control bits it explicitly enables on every CPU;
- the PIC remap/mask state, each CPU's LAPIC, one I/O APIC with every
  redirection masked, and the initialized HPET;
- the fixed LAPIC/I/O APIC/HPET MMIO window and the page tables backing it;
- the IRQ registry, dispatch counters, LAPIC EOI path, and four IPI vectors;
- the calibrated 100 Hz LAPIC timer on every CPU and the BSP-driven monotonic
  10 ms clock;
- the MP CPU snapshot, per-CPU state via `%gs:0`, AP startup handoff, TLB
  shootdown, and cross-CPU call slots;
- the scheduler's 32-thread table, per-CPU run queues, idle and boot contexts,
  static worker stacks, and scheduling statistics;
- the static 2 MiB module arena and its kernel-owned copies of the Limine
  modules, including `/boot/init.elf`;
- the ELF loader, user page mappings and fixed 16 KiB stack, checked user-copy
  helpers, syscall MSRs and table, and the single init process lifecycle;
- the kernel-owned PML4 and all page tables built for the HHDM, kernel image,
  heap, MMIO window, and user mappings;
- the physical frame allocator over Limine's memory map, including the
  kernel image, frame 0, ACPI, framebuffer, and non-usable reservations;
- the 8 MiB heap and its slab caches;
- COM1 output, the locked framebuffer text console, panic reporting, the
  unwinder, and the generated symbol table.

Limine's boot data no longer owns anything the kernel needs: the values are
copied into `.bss` before `bootloader-reclaimable` frames are released, the
module bytes are copied into the static arena, and the live MP records are
detached only after every AP has switched to kernel CR3, stacks, GDT/TSS, and
per-CPU state. ACPI tables, the LAPIC, the I/O APIC, and the HPET are accessed
through the HHDM or the fixed MMIO window; the bootloader stack is abandoned
and its reclaimable pages are returned to the PMM.

The kernel runs in ring 0 and supports one CPL3 process on the BSP. Every I/O
APIC redirection and the legacy PIC remain masked, so device interrupts are
not delivered; the per-CPU LAPIC timers and IPIs are the only enabled sources.
There is one page-table hierarchy shared by the kernel and the init process;
per-process address spaces, KPTI, demand paging, COW, file-backed mappings,
swap, and page-table-frame reclamation are later work. The heap, PMM, and slab
allocators are not concurrency-safe, and no interrupt handler allocates. The
scheduler has no load balancing, migration, priorities, or sleep queues, and a
maximum of 32 pinned threads. The static CPU limit is eight (four tested).
Stage 4, not Stage 3, is the next milestone.
