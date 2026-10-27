# Testing — Stage 1, M3

## Tested environment

| Component | Tested version |
| --- | --- |
| Host | Arch Linux, x86-64, Intel Core i5-7200U, 4 threads, VT-x |
| Kernel host | Linux 7.2.11-arch1-1 |
| Compiler | GCC 16.2.1 |
| Linker | GNU ld 2.47 |
| Assembler | NASM 3.02 |
| Emulator | QEMU 11.1.2 |
| Bootloader | Limine 12.9.4 (`/usr/bin/limine`, assets in `/usr/share/limine`) |
| ISO tool | xorriso 1.5.8.pl02 |
| UEFI firmware | `/usr/share/edk2/x64/OVMF.4m.fd` |

The exact artifact, log, screenshot, toolchain, and host-asset hashes for M3 are
in [`evidence/stage1/m3-environment.txt`](evidence/stage1/m3-environment.txt).
The M0, M1, and M2 environment records remain at
[`evidence/stage1/environment.txt`](evidence/stage1/environment.txt),
[`evidence/stage1/m1-environment.txt`](evidence/stage1/m1-environment.txt), and
[`evidence/stage1/m2-environment.txt`](evidence/stage1/m2-environment.txt).

## Build

```bash
make                     # self-test kernel: build/selftest/kernel.elf
make iso                 # hybrid ISO:     build/selftest/kernel.iso
make PANIC_TEST=1 iso    # deliberate page-fault build: build/panic-test/
make SELFTEST=0 iso      # release/idle kernel: build/release/
```

The build is strict: all warnings are errors. Self-test, panic-test, and release
builds use separate object directories and ISO paths, so switching modes cannot
reuse a stale image.

`make inspect` prints the ELF header, program headers, Limine request bytes,
key kernel symbols, and size. A healthy self-test build has:

- entry point `_start` in the high half;
- four `PT_LOAD` program headers (RW requests, RX text, R rodata, RW data/BSS);
- no undefined symbols (`nm -u` empty);
- no runtime relocations (`readelf -r` empty);
- no SSE/x87 instructions;
- a fixed 64 KiB `.ksymtab` ending at `__kernel_end`.

The symbol table is produced by two links. `tools/gen-symbols.py` reads the
first-pass `nm` output and generates assembly for the reserved `.ksymtab`
region. If the table exceeds 64 KiB, the build fails rather than silently
truncating symbols. `debug.symbols` checks lookup and formatting at runtime. The
recorded M3 self-test/panic links carry 625 symbols and the release link carries
546.

## Running QEMU

```bash
make test          # BIOS + UEFI64, TCG
make test-kvm      # BIOS + UEFI64, KVM
make test-panic    # BIOS/TCG deliberate page-fault panic
# or directly:
tools/test-qemu.sh bios tcg
tools/test-qemu.sh uefi tcg
tools/test-qemu.sh bios kvm
tools/test-qemu.sh uefi kvm
tools/test-qemu.sh bios tcg panic
```

The harness boots with:

```text
-M q35 -m 512M -smp 1 -display none -monitor none -serial stdio
-no-reboot -device isa-debug-exit,iobase=0x501,iosize=4
-cdrom <iso> -boot order=d -net none
```

TCG uses `-accel tcg,thread=single -cpu max`. KVM uses `-accel kvm -cpu host`
and is skipped with exit 77 if `/dev/kvm` is not readable and writable.

UEFI runs use a fresh writable copy of the 4 MiB combined OVMF image as a
pflash drive, so NVRAM state never leaks between runs.

Each run is killed after 180 seconds by default (`TIMEOUT` overrides this).
Serial output is captured under
`build/<kind>/logs/<firmware>-<accel>[-panic].log`.

### One frozen build for the matrix

The four positive logs must share one link. `make` regenerates `build_info.o`
and relinks on every invocation, so run the four harness commands directly
against an already-built ISO instead of interleaving `make test` calls:

```bash
make clean
make -j"$(nproc)" iso

BUILD_DIR=build/selftest ISO=build/selftest/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh bios tcg
BUILD_DIR=build/selftest ISO=build/selftest/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh uefi tcg
BUILD_DIR=build/selftest ISO=build/selftest/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh bios kvm
BUILD_DIR=build/selftest ISO=build/selftest/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh uefi kvm
```

Do not run `make` between those four commands and the hash capture. Build the
panic and release images only after the self-test matrix has been frozen.

### Result contract

The kernel writes to QEMU's `isa-debug-exit` port:

| Kernel action | Port write | QEMU exit status | Harness interpretation |
| --- | ---: | ---: | --- |
| `ktest_summary_and_exit`, no failures | `0x10` | 33 | candidate PASS |
| `ktest_summary_and_exit`, failures | `0x11` | 35 | FAIL |
| `kpanic` in a self-test or panic-test build | `0x11` | 35 | FAIL in normal mode; expected in panic mode |
| Timeout | — | 124 | FAIL, except the release idle run where it is expected |

Exit 33 alone is not trusted. Normal mode also requires the literal line
`[TEST] exit: PASS`. Panic mode is a separate expectation selected with the
third harness argument; it requires exit 35 **and** all of:

- `[TEST] panic.injection ... ARMED`;
- `*** KERNEL PANIC ***`;
- `[EXC] fatal vector=14 (page fault)`;
- `page-fault flags:`;
- a `[TRACE]` block that resolves `panic_fault_leaf`;
- no `[TEST] ... FAIL` line before the injection.

Panic mode is accepted only for a build made with `PANIC_TEST=1`. A normal
self-test panic is still a failure.

Expected self-test tail:

```text
[TEST] boot.protocol ... PASS
...
[TEST] lib.printf ... PASS
[INFO] selftest: starting M1 CPU/exception/diagnostic tests
[TEST] cpu.cpuid ... PASS
...
[TEST] fb.console ... PASS
[INFO] selftest: starting M2 memory-management tests
[TEST] boot.snapshot ... PASS
...
[TEST] slab.grow ... PASS
[INFO] selftest: starting M3 ACPI/APIC/IRQ/timer tests
[TEST] acpi.rsdp ... PASS
...
[TEST] timer.monotonic ... PASS
[TEST] summary: 57 passed, 0 failed
[TEST] exit: PASS
```

The normal logs also contain expected negative-path warnings: PMM rejection of
zero, free+1, and max+1 frame requests; heap rejection of zero size, invalid
alignment, size overflow, and exhaustion; and a note that physical memory above
4 GiB is outside the allocator. These are test inputs, not regressions.

## ISO layout

```text
/EFI/BOOT/BOOTX64.EFI
/boot/kernel.elf
/boot/limine/limine.conf
/boot/limine/limine-bios.sys
/boot/limine/limine-bios-cd.bin
/boot/limine/limine-uefi-cd.bin
```

`tools/make-iso.sh` creates the directory tree, runs `xorriso` with both El
Torito boot images, then runs `limine bios-install` on the resulting image. The
image has a protective MBR and a GPT. The recorded self-test ISO is 5,306,368
bytes and reports:

```text
El Torito boot img :   1  BIOS  y   none  0x0000  0x00      4        1573
El Torito boot img :   2  UEFI  y   none  0x0000  0x00   6144          35
```

## M0 test cases

The M0 tests remain in the suite. `boot.cmdline` now expects the M3 command
line `m3`.

| # | Name | Main assertions |
| ---: | --- | --- |
| 1 | `boot.protocol` | Limine supports the requested base revision; requested and loaded revisions are both 6 |
| 2 | `boot.loader` | Loader name and version responses exist and are non-empty |
| 3 | `boot.cmdline` | Executable command line is exactly `m3` |
| 4 | `boot.firmware` | Firmware is x86 BIOS or UEFI64 |
| 5 | `boot.hhdm` | HHDM offset is non-zero, page-aligned, and above `0xffff000000000000` |
| 6 | `boot.kernel_address` | Kernel physical/virtual bases exist; virtual base equals `__kernel_start`; both page-aligned |
| 7 | `boot.paging_mode` | Paging-mode response exists and reports 4-level x86-64 paging |
| 8 | `boot.memmap` | Map and entries exist; entries are non-NULL and non-overflowing; at least one usable region and nonzero usable bytes are present |
| 9 | `boot.rsdp` | RSDP response exists, address is non-NULL, signature and checksums are valid |
| 10 | `cpu.identify` | CPUID max basic leaf ≥ 1, vendor string non-empty, family non-zero |
| 11 | `cpu.paging_state` | CR0.PE/PG, CR3 alignment, CR4.PAE, EFER.LME/LMA are all set |
| 12 | `lib.string` | copy/compare/memmove overlap/strlen/strnlen/strncmp behavior |
| 13 | `lib.printf` | integer/string/pointer/octal formatting, flags, width, truncation, required-length return, `%%` |

Test numbers 1–9 validate actual firmware/bootloader data, not constants. The
host has no way to fake those responses without changing the boot image.

## M1 test cases

| # | Name | Main assertions |
| ---: | --- | --- |
| 14 | `cpu.cpuid` | CPUID leaf 0 reports max basic leaf ≥ 1; a fresh 12-character vendor string equals the detected vendor; leaf 1 is available |
| 15 | `cpu.msr` | Save/write/read/restore of `MSR_IA32_LSTAR` observes the probe value and then the original value |
| 16 | `cpu.controls` | CR0.WP is set; EFER.NXE, CR4.PGE, CR4.SMEP, and CR4.SMAP are set exactly when the CPU reports support and the controls record says enabled |
| 17 | `arch.gdt` | SGDT limit/base match the in-memory GDT; null, code, data, user, and TSS descriptors are configured (accessed/busy bits masked); live CS/SS/DS/ES and TR match; TSS `rsp0` is nonzero/aligned; IST1–3 are aligned, distinct, and IST1 lies inside the kernel image |
| 18 | `arch.idt` | SIDT limit/base match 256 entries; every gate is present, type `0xE`, uses the kernel code selector, has a zero reserved field, and points inside the kernel image; only vectors 8/2/18 use IST1/2/3; `int3` is the DPL3 `0xEE` gate |
| 19 | `arch.pic` | Both 8259 mask registers read back `0xFFFF` |
| 20 | `exc.breakpoint` | A real `int3` reaches the IDT; the record is valid, vector 3, error 0, RIP nonzero, CS kernel code, RSP inside the main kernel stack, SS kernel data, CR3 nonzero |
| 21 | `exc.invalid_opcode` | A real `ud2` reaches the IDT; the record is valid, vector 6, error 0, RIP nonzero, CS kernel code |
| 22 | `exc.general_protection` | A real `mov ds, 0x28` load faults with vector 13 and error code `0x28`; DS remains the kernel data selector |
| 23 | `exc.page_fault` | A real read of `0xffffffffc0000000` faults with vector 14; CR2 holds the address; the decode says not-present, not-write, not-user, not-instruction |
| 24 | `exc.page_fault_decode` | Error-code bits 0–7 decode to present/write/user/reserved/instruction/protection-key/shadow-stack/SGX; formatting is non-empty; the error-code classification is correct for double fault, #GP, #PF, breakpoint, and #UD |
| 25 | `debug.symbols` | At least 20 symbols; `kmain` lookup has offset 0 and the exact address; `_start` resolves; formatting `kmain` produces the bare name |
| 26 | `debug.unwind` | At least four frames; every frame has a nonzero address and a resolved symbol; `unwind_middle`, `unwind_outer`, and `m1_test_unwind` all appear |
| 27 | `fb.pixels` | Framebuffer geometry and scale are usable; fill a 16×16 green rectangle; the center pixel has green set and red/blue clear |
| 28 | `fb.console` | Newline resets the column; writing `W` produces a cell with both foreground and background pixels, and every pixel in the cell was accounted for |

## M2 test cases

| # | Name | Main assertions |
| ---: | --- | --- |
| 29 | `boot.snapshot` | Memory-map response, entry array, and every entry lie inside the kernel image; entry count is 1–512; command line is exactly `m3` and kernel-owned; loader name/version are non-empty and kernel-owned; RSDP response and address exist and the response is kernel-owned; framebuffer descriptor and address exist and the descriptor is kernel-owned |
| 30 | `pmm.stats` | Total frames are nonzero and equal `align_up(max_physical) / 4096`; max physical is nonzero and ≤ 4 GiB; free, allocated, and reserved counts are nonzero; deferred frames are zero; usable ≥ allocated; frame 0 is not free; free + allocated + reserved equals total; `pmm_max_physical()` matches the stats |
| 31 | `pmm.alloc` | An allocated frame is nonzero, page-aligned, below max physical, and not free; the first and last qwords read as zero through the HHDM; sentinel writes read back; free count drops and allocated count rises by one; freeing restores every statistic exactly |
| 32 | `pmm.contiguous` | An 8-frame request is nonzero, aligned, and inside the managed range; every page is zero and accepts a distinct value through the HHDM; accounting changes by exactly 8 frames; freeing restores every statistic exactly |
| 33 | `pmm.stress` | 256 allocated frames are nonzero, unique, and not free; each accepts a distinct pattern through the HHDM; free/allocated counts change by exactly 256; freeing each frame succeeds and restores every statistic exactly |
| 34 | `pmm.exhaustion` | Requests for 0 frames, all free frames + 1, and 1,048,577 frames all return zero and leave every statistic unchanged |
| 35 | `pmm.reclaim` | Deferred frames are zero and reclaimed frames are nonzero; the first reclaimed frame is aligned, below max physical, free, and outside the kernel image; `boot_memmap()`, `boot_framebuffer()`, and `boot_cmdline()` still work after reclamation; the reclaimed frame accepts a write, readback, and zero through the HHDM |
| 36 | `paging.layout` | CR3 is aligned and its physical address equals the kernel PML4; the PML4 physical is nonzero; `__kernel_start` and `__text_start` translate to the recorded physical base plus their offsets; the HHDM mapping at +2 MiB is present, writable, NX, supervisor, 2 MiB huge, and translates to physical `0x200000`; `0xffffffffc0000000` is unmapped |
| 37 | `paging.wx` | Text is present, supervisor, read-only, executable, and 4 KiB; rodata is present, supervisor, read-only, NX, and 4 KiB; data and BSS are present, supervisor, writable, and NX; no checked region is both writable and executable |
| 38 | `paging.map` | A scratch address starts unmapped; a PMM frame maps RW/NX/supervisor/4 KiB at that address; a write/read succeeds; protection changes it to read-only NX; unmap removes it; three page-table frames are accounted exactly; a 4-page range maps with the expected physical frames, all writes succeed, and unmapping plus freeing restores the post-table statistics |
| 39 | `paging.readonly` | A real write to `__rodata_start` raises `#PF` with present + write set, user clear, instruction clear; the original byte is unchanged |
| 40 | `paging.nx` | A real instruction fetch at `__data_start` raises `#PF` with present + instruction set, write clear, user clear |
| 41 | `paging.guards` | The stack guard is page-aligned and exactly one page below `kernel_stack_bottom`; the stack guard, heap low guard, and heap high guard are all unmapped; real writes to each raise not-present `#PF` with write set; the stack-guard record also has instruction clear |
| 42 | `heap.basic` | Initial total is 8 MiB with zero allocated bytes; 64, 256, and 1,024-byte allocations are non-NULL and 16-byte aligned; `zalloc` is zero; accounting is exactly 1,344 bytes with at least three allocations and a valid peak; validation passes before and after frees; the free list coalesces to one block and reports zero allocated bytes and the full 8 MiB free |
| 43 | `heap.aligned` | 1/16, 7/64, 300/256, and 33/4096 size/alignment requests return correctly aligned blocks whose patterns survive; invalid alignment 24, zero size, and `SIZE_MAX` each return NULL, increment failures by exactly three, and leave a non-empty error; the heap fully recovers |
| 44 | `heap.stress` | 128 allocations with sizes `1 + (i * 37) % 512` all succeed and keep their patterns; validation passes; freeing even then odd indices coalesces to one block with no new failures, zero allocated bytes, the full 8 MiB free, and one free block |
| 45 | `heap.exhaustion` | Repeated 64 KiB allocations exhaust the heap before 256 blocks; at least one block succeeds; failures increase by one; `heap_last_error()` begins with `heap exhausted`; freeing everything validates and restores the full heap; a subsequent 32-byte allocation succeeds |
| 46 | `slab.basic` | A 48-byte/16-byte cache validates with zero in-use; three allocations are unique, aligned, and two keep their patterns while `zalloc` is zero; in-use is 3, allocations 3, with at least one slab and capacity ≥ 3; frees, validation, and destroy restore the heap; NULL/empty names, size 1, size 4096, alignment 24, and alignment 4096 are rejected |
| 47 | `slab.grow` | An 128-byte/64-byte cache serves 80 live aligned objects across at least three slabs; every pattern survives; in-use and peak-in-use are both 80 and capacity ≥ 80; all frees validate; a 10-object reallocation works; destroy restores the heap to zero allocated bytes and the full 8 MiB free |

## M3 test cases

| # | Name | Main assertions |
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

## M3 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| ACPI discovery and checksum validation | **PASS** | `acpi.rsdp`, `acpi.tables`, `acpi.madt`; validated RSDP, RSDT/XSDT, FADT, MADT, and HPET tables |
| xAPIC setup | **PASS** | `apic.local`; LAPIC ID agrees with CPUID and MMIO readback, SVR is enabled, TPR/ESR are clear, all LVT entries are masked |
| I/O APIC setup and masking | **PASS** | `apic.ioapic`; exactly one controller, ID/version readback, all 24 redirections read back masked |
| HPET initialization | **PASS** | `apic.hpet`; capabilities validated, main counter enabled and observed advancing |
| IRQ registry, dispatch, and EOI | **PASS** | `irq.registry`; invalid/duplicate registration rejected, handler invoked, dispatch/handled/EOI counters advance together |
| Timer calibration | **PASS** | `timer.calibration`; ACPI-PM reference measured, LAPIC frequency derived, period matches 100 Hz, LVT remains masked before start |
| Real timer interrupt delivery | **PASS** | `timer.interrupts`; at least 10 ticks with matching dispatch/EOI counts, elapsed time within 2× of the expected 100 ms, ISR bit clear |
| Monotonic clock | **PASS** | `timer.monotonic`; tick count and `clock_monotonic_ns()` advance together under live timer interrupts |
| Single interrupt source | **PASS** | `arch.pic`, `apic.ioapic`; PIC masks read `0xFFFF`, every I/O APIC redirection is masked, no device IRQ is unmasked |
| Release build reaches idle with timer running | **PASS** | [`m3-release-idle.log`](evidence/stage1/m3-release-idle.log); `M3 boot complete; APIC timer clock running, idling`, expected timeout 124 |

M3 initialization is ordered deliberately. `irq_init`, ACPI discovery, APIC/HPET
setup, and timer calibration run before `pmm_reclaim_bootloader()`. Those paths
allocate three page-table frames and three MMIO leaf mappings, so reclamation
sees the post-setup allocator state. The M2 `pmm.reclaim` contract still holds:
the first reclaimed frame is `0x1000` under BIOS and `0x87000` under UEFI, and
all 57 tests run after bootloader memory has been released.

## M2 gate verification (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Allocator invariants under stress | **PASS** | `pmm.stats`, `pmm.alloc`, `pmm.contiguous`, `pmm.stress`, `pmm.exhaustion`; exact statistic deltas and restoration |
| Heap/slab invariants under stress | **PASS** | `heap.basic`, `heap.aligned`, `heap.stress`, `heap.exhaustion`, `slab.basic`, `slab.grow`; validation after each phase |
| Page-table permission tests | **PASS** | `paging.layout`, `paging.wx`, `paging.map`, `paging.readonly`, `paging.nx` |
| Provable guard-page fault | **PASS** | `paging.guards`; real writes to the stack and heap guards produce not-present `#PF` records |
| Bootloader-memory reclamation without use-after-free | **PASS** | `pmm.reclaim`; snapshot accessors re-read after reclamation and the first reclaimed frame is written/read through the HHDM |
| Real page-fault evidence | **PASS** | probe records for read-only (`error=0x3`), NX (`error=0x11`), and guard/unmapped (`error=0x2`) faults |
| Release build reaches idle | **PASS** | [`m2-release-idle.log`](evidence/stage1/m2-release-idle.log), idle marker, expected timeout 124 |

The test order is deliberate. `pmm_reclaim_bootloader()` runs before
`kernel_selftests_run()`, so every M2 test executes after the bootloader ranges
are released. `pmm.reclaim` then re-reads the snapshot accessors and touches
the first reclaimed frame through the direct map, which would fail if a stale
Limine pointer or a use-after-free remained.

## M1 gate verification (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Real `int3` handler | **PASS** | `exc.breakpoint` |
| Real `#UD` handler | **PASS** | `exc.invalid_opcode` |
| Real `#GP` handler | **PASS** | `exc.general_protection`, error code `0x28` |
| Real `#PF` handler and decode | **PASS** | `exc.page_fault`, `exc.page_fault_decode` |
| Structured diagnostics | **PASS** | `[EXC]` probe reports and fatal panic report |
| Deliberate page-fault panic report | **PASS** | [`m1-panic-bios-tcg.log`](evidence/stage1/m1-panic-bios-tcg.log), QEMU exit 35 |
| Framebuffer output verified | **PASS** | `fb.pixels`, `fb.console`, plus the M1 screenshot |

The M1 evidence is historical and is not rewritten by the M2 or M3 runs.

## M3 panic procedure

The panic build runs all 57 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make PANIC_TEST=1 -j"$(nproc)" iso
BUILD_DIR=build/panic-test ISO=build/panic-test/kernel.iso TIMEOUT=180 \
    tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m3-dev (2026-10-27T10:21:28Z)`. The harness
accepts it only with QEMU exit 35 and the markers listed under
[Result contract](#result-contract). Selected output:

```text
[TEST] timer.monotonic ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m3-dev (2026-10-27T10:21:28Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff8000bda0
state: cs=0x8 rflags=0x10046 rsp=0xffffffff80082f90 ss=0x10
fault: cr2=0xffffffffc0000000 cr3=0x7e000 cr0=0x80010011 cr4=0x3000a0 efer=0xd00
page-fault flags: present=0 write=0 user=0 reserved=0 instruction=0 pk=0 shadow_stack=0 sgx=0
registers: rax=0x39 rbx=0xffffffff80015458 rcx=0x500 rdx=0x4
registers: rsi=0x13fc rdi=0xffffffff8001a8c0 rbp=0xffffffff80082fb0
registers: r8=0x0 r9=0x320 r10=0x320 r11=0x0
registers: r12=0x0 r13=0x0 r14=0x0 r15=0x0
[TRACE] exception stack
[TRACE] #0 0xffffffff8000bda0 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff8000da3e m1_panic_injection+0x1e
[TRACE] #2 0xffffffff80014209 kernel_selftests_run+0x499
[TRACE] #3 0xffffffff80008d13 kmain+0x233
[TRACE] #4 0xffffffff80014243 _start.hang+0x0
*** SYSTEM HALTED ***
```

CR3 is the kernel PML4 physical address (`0x7e000` in this run), not a
Limine-owned table. The panic stack is the main kernel stack, which is what the
frame-pointer unwinder supports; IST-stack tracing is not implemented.

## Release/idle verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. A 20-second
BIOS/TCG run timed out as expected (exit 124) after printing:

```text
[INFO] timer: started vector=0x40 period=626218 ticks frequency=62621787 Hz
[INFO] kernel: M3 boot complete; APIC timer clock running, idling
```

Timeout is the expected outcome for this run; the kernel is intentionally
idling with interrupts enabled and the LAPIC timer running. The frame counts
differ from the self-test build because the release image is smaller and its
physical reservations differ. Evidence:
[`m3-release-idle.log`](evidence/stage1/m3-release-idle.log).

## Framebuffer screenshot

The framebuffer gate is the in-kernel `fb.pixels` and `fb.console` readback
tests. A screenshot is supplementary visual evidence captured from the release
build with QEMU's QMP `screendump` command.

```bash
rm -f /tmp/opencode/qmp.sock /tmp/opencode/m3-fb.ppm /tmp/opencode/m3-fb.png
qemu-system-x86_64 \
    -accel tcg,thread=single -cpu max -M q35 -m 512M -smp 1 \
    -display none -monitor none \
    -serial file:/tmp/opencode/m3-fb-serial.log -no-reboot \
    -device isa-debug-exit,iobase=0x501,iosize=4 \
    -cdrom build/release/kernel.iso -boot order=d -net none \
    -qmp unix:/tmp/opencode/qmp.sock,server=on,wait=off &
qpid=$!
sleep 8

python3 - /tmp/opencode/qmp.sock /tmp/opencode/m3-fb.ppm <<'PY'
import json, socket, sys

sock_path, output = sys.argv[1], sys.argv[2]
sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
sock.connect(sock_path)
stream = sock.makefile("rwb", buffering=0)

def read_message():
    line = stream.readline()
    if not line:
        raise SystemExit("QMP closed the connection")
    return json.loads(line)

def command(name, arguments=None):
    request = {"execute": name}
    if arguments is not None:
        request["arguments"] = arguments
    stream.write((json.dumps(request) + "\n").encode())
    while True:
        message = read_message()
        if "event" in message:
            continue
        if "error" in message:
            raise SystemExit(message["error"])
        return message.get("return", {})

read_message()  # QMP greeting
command("qmp_capabilities")
command("screendump", {"filename": output})
sock.close()
PY

kill "$qpid" 2>/dev/null || true
wait "$qpid" 2>/dev/null || true
ffmpeg -y -loglevel error -i /tmp/opencode/m3-fb.ppm /tmp/opencode/m3-fb.png
sha256sum /tmp/opencode/m3-fb.png
```

The recorded image is
[`m3-framebuffer.png`](evidence/stage1/m3-framebuffer.png), 1280×800, SHA-256
`7db4bac8ae6580ce5d384e8146c7ada8d767c3aa7a4a5690e35aa5e2274c7fd6`. Its release
serial log reported `fb: 1280x800 pitch=5120 bpp=32 scale=2 console=80x50` and
the M3 banner. The screenshot is captured under QEMU BIOS/TCG.

## Failure-path verification

### M0 injection logs

The two M0 failure-injection logs are retained unchanged and are **not**
regressions in the final tree. They came from temporary injection builds:

- [`failure-ktest.log`](evidence/stage1/failure-ktest.log): a temporary
  `KTEST_ASSERT(0)` in `m0_test_printf`, producing
  `[TEST] lib.printf ... FAIL`, summary `12 passed, 1 failed`, exit `FAIL`,
  QEMU status 35, and harness exit 1.
- [`failure-panic.log`](evidence/stage1/failure-panic.log): a temporary
  `kpanic("intentional M0 failure-path verification")` after `boot_report()`,
  producing the panic banner, QEMU status 35, and harness exit 1.

Both injections were removed before the final M0 build. Confirm there is no
M0-style injection in the current source tree:

```bash
grep -R "TEMPORARY FAULT INJECTION\|KTEST_ASSERT(0)" kernel || true
```

The current tree contains the intentional `m1_panic_injection()` path, but it is
compiled only under `CONFIG_PANIC_TEST` and is reached only after all 57 tests
pass. It is the panic-mode test, not a hidden self-test failure.

### M1 panic mode

The M1 panic evidence remains in
[`m1-panic-bios-tcg.log`](evidence/stage1/m1-panic-bios-tcg.log). That run was
captured from the M1 build and is not replaced by the M3 panic log.

## Recorded M3 matrix

Self-test build: `m3-dev (2026-10-27T10:17:48Z)`.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 57/57 | [`m3-bios-tcg.log`](evidence/stage1/m3-bios-tcg.log) | `17b3c3c9f765f8c66bf3e008385d1c6bb7cba3302953e96dc25dae24fa9c4698` |
| UEFI64 | TCG | PASS, 57/57 | [`m3-uefi-tcg.log`](evidence/stage1/m3-uefi-tcg.log) | `339729de944528cadd00f284c8c675320114f7d08e3cadd1869c423d723b2845` |
| BIOS | KVM | PASS, 57/57 | [`m3-bios-kvm.log`](evidence/stage1/m3-bios-kvm.log) | `91c3b20e7e3a8e2089c20dfc0efb0cc2eab9a568874ef69865f16c086fa728e4` |
| UEFI64 | KVM | PASS, 57/57 | [`m3-uefi-kvm.log`](evidence/stage1/m3-uefi-kvm.log) | `0ba964cf515b7ecd3a18affec769b393ba10010f9fa6307cf6eb04c07b339bb8` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `10:21:28Z` | QEMU exit 35, panic PASS | [`m3-panic-bios-tcg.log`](evidence/stage1/m3-panic-bios-tcg.log) | `b247f20d1b7b37a3dee6aeb242e333bd03f6bf011327807e0decbdea150263ae` |
| Release idle | `10:21:38Z` | timeout 124 expected, timer running | [`m3-release-idle.log`](evidence/stage1/m3-release-idle.log) | `b81c6b0fa1d153d5cfe7a0e44033add66bdda40951bb44e0e794dedd1375243b` |
| Framebuffer screenshot | release ISO | 1280×800 PNG | [`m3-framebuffer.png`](evidence/stage1/m3-framebuffer.png) | `7db4bac8ae6580ce5d384e8146c7ada8d767c3aa7a4a5690e35aa5e2274c7fd6` |

Artifacts:

```text
self-test  ELF  990,960 bytes  d91a8153a8b433abeefef633ebdcd9f61c3565a9d39e5d13c6fecbd209302272
           ISO  5,306,368 bytes  b02dc2f16f036d64a76d5003e9ae8289eb666e35ca66069b26cc1585be21cbad
panic      ELF  991,096 bytes  33b8793980c5dbe07939660e55c5f96047de0ffb964796bd9414548c0063f8cc
           ISO  5,306,368 bytes  f79c4345bd490fa5bb72999f596c0c7b243eb7f8995f12a1aa9281470e16dfc5
release    ELF  807,480 bytes  dfe9a19b3a9989df602803e1c04caa108ae5128a954846d3e4c158bd4fea3260
           ISO  5,124,096 bytes  9a2835fbbf1ba8a71ad879dbc6a1ea503062a7bb897553f452424c9b392b601b
```

UEFI serial logs contain ANSI positioning escapes from Limine/OVMF before the
kernel banner. They do not affect the marker checks. To read them comfortably:

```bash
sed 's/\x1b\[[0-9;]*[A-Za-z]//g' docs/evidence/stage1/m3-uefi-tcg.log
```

The recorded M3 runs all completed at 57/57. Several earlier M3 UEFI/KVM
attempts stalled inside Limine at `limine: Loading executable ...` before kernel
entry; immediate retries passed, and the frozen matrix above is complete. This
is recorded as an OVMF/QEMU/Limine environment flake, not a kernel result. M1
recorded a similar pre-kernel UEFI/KVM stall.

## Recorded M2 matrix (retained)

This section records the earlier M2 evidence and is retained byte-for-byte in
the evidence directory. It is not the current milestone matrix.

Self-test build: `m2-dev (2026-10-27T09:22:32Z)`.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 47/47 | [`m2-bios-tcg.log`](evidence/stage1/m2-bios-tcg.log) | `6820d5ef0e0af2cccde2d98adea066eeadfebd9471b30d51221a28fad6ff38ca` |
| UEFI64 | TCG | PASS, 47/47 | [`m2-uefi-tcg.log`](evidence/stage1/m2-uefi-tcg.log) | `df327e433d4518c918ed0aeced09a4ebab8e68e5635120372ee1c55315686bd3` |
| BIOS | KVM | PASS, 47/47 | [`m2-bios-kvm.log`](evidence/stage1/m2-bios-kvm.log) | `b430cf4040144b951f44a4a5f79ddc0795a16f7d311ed3b0c38bae07a53925a0` |
| UEFI64 | KVM | PASS, 47/47 | [`m2-uefi-kvm.log`](evidence/stage1/m2-uefi-kvm.log) | `0d930b4a287703c47edfb131b71a3fd251c6591afed8b526e7bf849b3ee4d35f` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `09:22:58Z` | QEMU exit 35, panic PASS | [`m2-panic-bios-tcg.log`](evidence/stage1/m2-panic-bios-tcg.log) | `97d3409635cbc5926a0c53390945ed90f528ba2a208b4e247dcc6d5e7234ac06` |
| Release idle | `09:23:16Z` | timeout 124 expected | [`m2-release-idle.log`](evidence/stage1/m2-release-idle.log) | `0ae720832ba74dd5b65b340c61726aaeb0428cfe70a949b9d66c5ea135a58b08` |
| Framebuffer screenshot | release ISO | 1280×800 PNG | [`m2-framebuffer.png`](evidence/stage1/m2-framebuffer.png) | `eae35e0e0ad7f06d914867937922ee0215b02c93586b46d9f6789285cbfdb9e4` |

Artifacts:

```text
self-test  ELF  881,216 bytes  a5e153c515bf8a86fc116a170c77aff9817033835d9895a0a832d876e89a4418
           ISO  5,197,824 bytes  8c720ce956963e901f81f1874e6cf5c3d6b2f957ca81e342c3b378970832c72c
panic      ELF  881,360 bytes  eb0984b288d52724056f3d50cacc74478e6ce8c0b813f1a0841dfb771b83aac9
           ISO  5,197,824 bytes  ad1e0d5d6d8e5b477de04e5c919590ef0a0c8c9196e4230a2ca146b452ac55e1
release    ELF  740,584 bytes  afdb34efe3dac73ae02aa3260061e2a58cb7b5bbbb7acfa6a87d52ee2229859f
           ISO  5,056,512 bytes  b1f43f3a58782c87faa6f1d3e0762e80de390ac36b34ee34a6d8d5d849d68416
```

UEFI serial logs contain ANSI positioning escapes from Limine/OVMF before the
kernel banner. They do not affect the marker checks. To read them comfortably:

```bash
sed 's/\x1b\[[0-9;]*[A-Za-z]//g' docs/evidence/stage1/m2-uefi-tcg.log
```

The recorded M2 runs all completed at 47/47. The earlier M1 UEFI/KVM boot flake
remains documented in the M1 evidence; it is not a current M2 result.

## Reproducibility notes

- `kernel/build_info.o` is regenerated at link time and `make` relinks every
  invocation, so final ELF/ISO hashes change between links even with identical
  sources. The hashes above identify the recorded evidence only.
- Use one build plus direct `tools/test-qemu.sh` commands when the four normal
  logs must share a build ID.
- The ISO build uses the host's Limine 12.9.4 assets and host `xorriso`; those
  are not vendored. The Limine protocol header and the font are vendored and
  pinned.
- KVM results depend on the host CPU features and kernel; TCG `-cpu max`
  provides a software model independent of the host.
- M3 has only been exercised under QEMU, not physical hardware.
- The recorded M3 evidence was captured from the source tree before the M3
  commit. M0, M1, and M2 evidence files were not modified.
- The allocator is tested with 512 MiB of guest RAM. The 4 GiB bitmap covers the
  full managed window regardless of installed memory, and the logs note physical
  memory above 4 GiB when present.
- UEFI/KVM runs can occasionally stall inside Limine before kernel entry, as
  recorded for M1 and M3. Retry before treating such a stall as a kernel
  failure; the frozen M3 matrix completed on retry.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| `make` fails with a warning error | Fix the warning; the build intentionally uses `-Werror` |
| `Limine does not support the requested base revision` | Use Limine 12.9.4 or newer; verify the ISO contains the current `limine.conf` |
| Build fails in `gen-symbols.py` | The generated table exceeded the fixed 64 KiB `.ksymtab` reservation or the first-pass ELF lacks `__kernel_start`/`__ksymtab_start` |
| `debug.symbols` fails | Verify the two-pass link and that `.ksymtab` was not moved or truncated |
| `debug.unwind` misses a frame | Check `-fno-optimize-sibling-calls`, the test barriers, and that the stack is the main kernel stack |
| `boot.snapshot` or `pmm.reclaim` fails | Check that `boot_snapshot()` runs before allocator/page-table setup and that the live Limine response pointers are cleared after copying |
| `pmm.stats` or `pmm.alloc` fails | Inspect `pmm_report`; check frame 0 and kernel-image reservations and the 4 GiB clamp |
| `pmm.reclaim` fails on the direct map | The reclaimed frame must be covered by the HHDM mapping and the new CR3 must be active before reclamation |
| `paging.wx` or `paging.layout` fails | Check the linker symbols, the 4 KiB image maps, the HHDM huge pages, and the post-switch `__kernel_start` translation |
| `paging.readonly` or `paging.nx` does not fault | Confirm CR0.WP and EFER.NXE are set and the leaf permissions survived `paging_init` |
| `paging.guards` fails | Confirm the stack guard is exactly one page below `kernel_stack_bottom` and both heap guards remain unmapped |
| `heap.exhaustion` reports no failure | The heap must be fixed-size 8 MiB; check that the test actually consumes it with 64 KiB allocations |
| `slab.grow` uses fewer than three slabs | Check the object/alignment calculation and the one-page slab size |
| `acpi.rsdp` or `acpi.tables` fails | Check the RSDP signature/checksums, that tables are below 4 GiB, and that FADT/MADT/HPET headers and lengths are valid |
| `acpi.madt` fails | Check the LAPIC/IO APIC addresses, ISO mapping for ISA IRQ0, and NMI source records |
| `apic.local` fails | Check that firmware did not leave x2APIC enabled, that `IA32_APIC_BASE` is valid, and that the MMIO window maps the LAPIC page |
| `apic.ioapic` fails | M3 requires exactly one I/O APIC; verify the MADT count and that every redirection reads back masked |
| `apic.hpet` fails | Check the HPET address alignment, revision, timer count, counter width, and period |
| `timer.calibration` fails | Check the PM timer port/width, timer access, and that the LVT timer is masked during calibration; the TSC fallback path is not reachable while ACPI requires a PM timer |
| `timer.interrupts` or `timer.monotonic` fails | Confirm vector `0x40` is registered, the timer is started before `sti`, EOI is sent, and dispatch ticks continue |
| UEFI run does not reach the kernel | Check the OVMF path and that the ISO has `/EFI/BOOT/BOOTX64.EFI`; retry a Limine pre-kernel stall |
| BIOS run does not reach the kernel | Verify `limine bios-install` ran and `/boot/limine/limine-bios.sys` exists |
| KVM run exits 77 | `/dev/kvm` is not accessible; use TCG |
| QEMU times out in a self-test run | Inspect the log; the 57 tests should finish well inside 240 seconds |
| Panic mode does not exit 35 | Build with `PANIC_TEST=1`; a normal self-test build exits 35 only on failure |
| No serial output | Confirm `-serial stdio` (or the screenshot command's serial file) and that COM1 is not disabled in QEMU |
| `fb.pixels` or `fb.console` fails | Inspect the reported framebuffer geometry/format; QEMU BIOS/TCG uses 1280×800, 32 bpp here |
| Stale image after switching modes | Paths are per-mode (`build/selftest`, `build/panic-test`, `build/release`); run `make clean` if unsure |
