# Testing — Stage 4, M6

## Tested environment

| Component | Tested version |
| --- | --- |
| Host | Arch Linux, x86-64, Intel Core i5-7200U, 4 threads, VT-x |
| Kernel host | Linux 7.2.11-arch1-1 |
| Compiler | GCC 16.2.1 |
| Linker | GNU ld 2.47 |
| Assembler | NASM 3.02 |
| Emulator | QEMU 11.1.2 |
| Bootloader | Limine 12.9.6 (`/usr/bin/limine`, assets in `/usr/share/limine`) |
| ISO tool | xorriso 1.5.8.pl02 |
| UEFI firmware | `/usr/share/edk2/x64/OVMF.4m.fd` |

The exact artifact, log, screenshot, toolchain, and host-asset hashes for M6 are
in [`evidence/stage1/m6-environment.txt`](evidence/stage1/m6-environment.txt).
The M5 record remains at
[`evidence/stage1/m5-environment.txt`](evidence/stage1/m5-environment.txt).
The M0–M4 environment records remain at
[`evidence/stage1/environment.txt`](evidence/stage1/environment.txt),
[`evidence/stage1/m1-environment.txt`](evidence/stage1/m1-environment.txt),
[`evidence/stage1/m2-environment.txt`](evidence/stage1/m2-environment.txt),
[`evidence/stage1/m3-environment.txt`](evidence/stage1/m3-environment.txt), and
[`evidence/stage1/m4-environment.txt`](evidence/stage1/m4-environment.txt).

## Build

```bash
make                     # self-test kernel: build/selftest/kernel.elf
make iso                 # hybrid ISO (also builds user/init.elf and
                         #   user/m6test.elf): build/selftest/kernel.iso
make PANIC_TEST=1 iso    # deliberate page-fault build: build/panic-test/
make SELFTEST=0 iso      # release/idle kernel: build/release/
```

The build is strict: all warnings are errors. Self-test, panic-test, and release
builds use separate object directories and ISO paths, so switching modes cannot
reuse a stale image.

`make iso` builds the separate userland first. `user/Makefile` produces
`build/<kind>/user/init.elf` and `build/<kind>/user/m6test.elf` from `user/`
and `uapi/syscall.h`; no user object is linked into `kernel.elf`.
`tools/make-iso.sh` installs them as `/boot/init.elf` and `/boot/m6test.elf`,
and `limine.conf` lists both module paths. The kernel command line intentionally
remains `m4` because the frozen M2 `boot.snapshot` test asserts that exact
string.

`make inspect` prints the ELF header, program headers, Limine request bytes,
key kernel symbols, and size. A healthy self-test build has:

- entry point `_start` in the high half;
- four `PT_LOAD` program headers (RW requests, RX text, R rodata, RW data/BSS);
- no undefined symbols (`nm -u` empty);
- no runtime relocations (`readelf -r` empty);
- no SSE/x87 instructions;
- a fixed 128 KiB `.ksymtab` ending at `__kernel_end`;
- separate `user/init.elf` and `user/m6test.elf` images at `0x400000` with two
  PT_LOAD segments each, and no `user_main`/`user_start_c`/`init_data_marker`
  symbol in `kernel.elf`.

The symbol table is produced by two links. `tools/gen-symbols.py` reads the
first-pass `nm` output and generates assembly for the reserved `.ksymtab`
region. If the table exceeds 128 KiB, the build fails rather than silently
truncating symbols. `debug.symbols` checks lookup and formatting at runtime. The
recorded M6 self-test/panic links carry 1,913 symbols and the release link
carries 1,661.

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
-M q35 -m 512M -smp 4 -display none -monitor none -serial stdio
-no-reboot -device isa-debug-exit,iobase=0x501,iosize=4
-device piix3-ide,id=ide
-drive id=swap,if=none,format=raw,file=<swap image>
-device ide-hd,drive=swap,bus=ide.0,unit=0
-cdrom <iso> -boot order=d -net none
```

The M6 harness defaults to four CPUs; `SMP_CPUS` overrides the count. TCG uses
`-accel tcg,thread=single -cpu max`. KVM uses `-accel kvm -cpu host` and is
skipped with exit 77 if `/dev/kvm` is not readable and writable. Each run
creates a fresh 16 MiB raw swap image under `build/<kind>/logs/` (or the
harness temp directory), so parallel matrix runs do not share swap state.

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
[INFO] selftest: starting M4 SMP/scheduler tests
[TEST] smp.online ... PASS
...
[TEST] sched.ticks ... PASS
[INFO] selftest: starting M5 ELF/ring-3/syscall tests
[TEST] elf.validate ... PASS
[TEST] elf.load ... PASS
[TEST] syscall.copy ... PASS
[TEST] syscall.table ... PASS
[TEST] user.init ... PASS
[INFO] selftest: starting M6 VM/paging/fork/swap tests
[TEST] vm.address_space ... PASS
[TEST] vm.vma ... PASS
[TEST] vm.demand ... PASS
[TEST] vm.file_mapping ... PASS
[TEST] vm.cow_fork ... PASS
[TEST] vm.reclaim_swap ... PASS
[TEST] vm.pressure ... PASS
[TEST] swap.device ... PASS
[TEST] syscall.m6_table ... PASS
[TEST] user.m6_program ... PASS
[TEST] summary: 82 passed, 0 failed
[TEST] exit: PASS
```

The M6 tests run after the M5 tests and the scheduler are active. Their log
includes the two-module snapshot, the ring-3 init lines,
`m5: init pid=1 exited status=0; syscalls ...`, the `m6test` ring-3 lines,
`user: pid=2 ... exited status=0`, and
`m6: ring-3 program pid=2 forks=2 mmaps=6 memfds=2` before the summary.

The normal logs also contain expected negative-path warnings: PMM rejection of
zero, free+1, and max+1 frame requests; heap rejection of zero size, invalid
alignment, size overflow, and exhaustion; a note that physical memory above
4 GiB is outside the allocator; and the init program's intentional invalid-user
pointer `-EFAULT`. These are test inputs, not regressions.

## ISO layout

```text
/EFI/BOOT/BOOTX64.EFI
/boot/kernel.elf
/boot/init.elf
/boot/m6test.elf
/boot/limine/limine.conf
/boot/limine/limine-bios.sys
/boot/limine/limine-bios-cd.bin
/boot/limine/limine-uefi-cd.bin
```

`tools/make-iso.sh` creates the directory tree, runs `xorriso` with both El
Torito boot images, then runs `limine bios-install` on the resulting image. The
image has a protective MBR and a GPT. The recorded M6 self-test ISO is
13,449,216 bytes, contains two El Torito boot images (BIOS and UEFI), and
includes the separate `/boot/init.elf` and `/boot/m6test.elf` modules
alongside the kernel.

## M0 test cases

The M0 tests remain in the suite. `boot.cmdline` expects the current command
line `m4`, which is intentionally unchanged since M2.

| # | Name | Main assertions |
| ---: | --- | --- |
| 1 | `boot.protocol` | Limine supports the requested base revision; requested and loaded revisions are both 6 |
| 2 | `boot.loader` | Loader name and version responses exist and are non-empty |
| 3 | `boot.cmdline` | Executable command line is exactly `m4` |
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
| 29 | `boot.snapshot` | Memory-map response, entry array, and every entry lie inside the kernel image; entry count is 1–512; command line is exactly `m4` and kernel-owned; loader name/version are non-empty and kernel-owned; RSDP response and address exist and the response is kernel-owned; framebuffer descriptor and address exist and the descriptor is kernel-owned |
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

## M4 test cases

| # | Name | Main assertions |
| ---: | --- | --- |
| 58 | `smp.online` | MP response is available and x2APIC is off; CPU count is 1–8 with a valid BSP index; `smp_cpu_count()`/`smp_online_count()` equal the MP count; the BSP's `percpu` is current and every CPU has a matching self pointer, index, and LAPIC ID; every CPU is online; the BSP timer is running and every AP timer is still masked before scheduler start; a cross-CPU call records each CPU's own `percpu`; invalid CPU indexes fail |
| 59 | `smp.ping` | A ping IPI to every online CPU increments that CPU's delivery count by exactly one, including the local-CPU path |
| 60 | `smp.call` | Synchronous calls execute on every CPU with the correct per-CPU pointer; `smp_call_async()` plus `smp_call_wait()` executes on a remote CPU and increments its counter a second time |
| 61 | `smp.tlb` | A page mapped with magic A is observed as A on every CPU; after unmap and remap to a different frame with magic B, every CPU observes B, proving the all-but-self TLB shootdown invalidated stale translations; the final unmap leaves the address unmapped and the frames are freed |
| 62 | `sched.init` | `sched_init()`, BSP adoption, per-CPU start, and AP scheduler entry succeed; every CPU reports enabled with a current thread and nonempty name; every CPU reports its timer started; the switch counter does not go backwards |
| 63 | `sched.thread` | A 5,000-iteration worker created on the BSP starts, runs to completion entirely on the BSP, increments its counter exactly 5,000 times, and reports finished |
| 64 | `sched.cross_cpu` | One 10,000-iteration worker per AP is created pinned to that AP; each starts, reports the expected CPU, increments its own counter exactly 10,000 times, and finishes |
| 65 | `sched.preempt` | Two CPU-bound threads created on the BSP both make progress while interrupts are enabled; the scheduler records additional preemptions and switches under the two-tick round-robin quantum; both finish |
| 66 | `sched.spinlock` | One 2,000-iteration locked-increment thread per CPU runs concurrently; the shared counter ends at exactly `cpus * 2,000` with no lost updates; all threads finish |
| 67 | `sched.ticks` | With interrupts enabled, every CPU's per-CPU timer count and scheduler tick count advance by at least two within the test deadline, proving per-CPU timer delivery and scheduler accounting on all four CPUs |

## M5 test cases

| # | Name | Main assertions |
| ---: | --- | --- |
| 68 | `elf.validate` | The boot module parses as ELF64 `ET_EXEC`/`EM_X86_64` with entry `0x400000`, at least two PT_LOAD segments, at least one RX and one RW segment, no W+X, in-window ranges, and an entry inside an executable segment; corrupted magic, `ET_REL`, zero program-header count, and W+X copies are rejected with non-NULL diagnostics |
| 69 | `elf.load` | A user process loads without starting: entry and data mappings are present, user, RX or RW/NX as appropriate; the 16 KiB stack is writable/NX; `argv[0]`/argc are readable; code bytes match the module; page count is bounded; teardown unmaps every page and frees every frame |
| 70 | `syscall.copy` | Code bytes round-trip through `copy_from_user`; unmapped, kernel-space, overflowing, and non-writable destinations are rejected without faulting; a writable stack range round-trips a 64-bit value; zero-length validation succeeds |
| 71 | `syscall.table` | Exactly five syscall numbers are valid; names are nonempty and match `write`/`exit`/`getpid`/`yield`/`gettid`; 0, 6, and `UINT64_MAX` are invalid and return `-ENOSYS`; invalid names are NULL |
| 72 | `user.init` | The separate init module enters ring 3 at `0x400000`, prints three lines, receives pid 1, gets `-EFAULT` for an unmapped pointer, survives 1,000 `getpid` calls and 10 yields, gets a positive tid, exits 0, and leaves `loaded>=3`, `started>=1`, `entered>=1`, `exited>=1`, `faults==0`, `rejected_user_ranges>=2`, and syscall stats `getpid>=1000`, `yields>=10`, `writes>=3`, `gettid>=1`, `exits>=1` |

## M6 test cases

| # | Name | Main assertions |
| ---: | --- | --- |
| 73 | `vm.address_space` | Two processes map the same virtual address to distinct physical frames, each reads back only its own value, no mapping exists past the page, and the current root is the kernel root when no process is active |
| 74 | `vm.vma` | A three-page `mmap` creates one VMA; `mprotect` splits it into three with the requested protections; range validation distinguishes read-only from writable; `munmap` removes and merges areas; automatic placement is page-aligned inside the mmap window |
| 75 | `vm.demand` | A fresh anonymous page has no present PTE; the first write raises `demand_faults` and installs a present user/writable/NX PTE; data round-trips; `mprotect` toggles write access |
| 76 | `vm.file_mapping` | A shared file mapping faults from the page cache and a shared write reaches the file after writeback; a private writable mapping starts read-only/COW and its write stays private; the file remains unchanged |
| 77 | `vm.cow_fork` | `vm_clone` shares physical frames with `PAGE_COW` and read-only PTEs; a parent write allocates a new frame and raises `cow_faults` while the child keeps the old value; a child write remains private |
| 78 | `vm.reclaim_swap` | Eight anonymous pages are written; clock reclaim swaps at least one out; the PTE carries `PAGE_SWAP` and a used slot; all eight values fault back in unchanged and all slots are freed |
| 79 | `vm.pressure` | Setting the low watermark to `UINT64_MAX` forces the next fault through pressure reclaim, increments `pressure_reclaims` and `reclaims`, and preserves all four page values |
| 80 | `swap.device` | The harness ATA disk is present; swap is available with more than the 256-page RAM fallback; the device flag is set; `vm_swap_roundtrip_test()` succeeds |
| 81 | `syscall.m6_table` | The ABI ends at `close=14`; exactly 14 calls are valid; the frozen M5 prefix is shorter; every name matches; invalid numbers return `-ENOSYS` |
| 82 | `user.m6_program` | The separate `m6test.elf` runs in ring 3 as pid 2, performs mmap/mprotect/munmap, demand, shared/private `memfd`, two COW forks, and `waitpid` checks, exits 0, and updates the user/syscall statistics |

## M6 gate verification

| Gate item | Result | Evidence |
| --- | --- | --- |
| Separate userland build | **PASS** | `user/` builds `init.elf` and `m6test.elf`; `kernel.elf` contains no user object or user symbol |
| Two-module snapshot before reclamation | **PASS** | All four logs show `module: copied=2`, `/boot/init.elf` (20,016 bytes), `/boot/m6test.elf` (40,216 bytes), and `arena=60240/2097152 bytes` before `pmm: released ...` |
| Per-process address spaces and CR3 switching | **PASS** | `vm.address_space`; same virtual address maps to different frames in two processes; scheduler threads carry process/CR3 and the context switch loads CR3 on a change |
| VMA lifecycle and permissions | **PASS** | `vm.vma`; `mmap`/`mprotect`/`munmap` split, merge, validate, and place mappings in the mmap window |
| Demand paging | **PASS** | `vm.demand`; absent PTE, fault, present user/writable/NX PTE, round-trip, and protection toggle |
| File-backed page cache and private COW | **PASS** | `vm.file_mapping`; shared cache read/writeback, private read-only/COW start, private write isolation |
| COW fork and waitpid | **PASS** | `vm.cow_fork`; shared frames with `PAGE_COW`, parent/child write isolation; `user.m6_program` performs two forks and two waits |
| Reclaim and swap round-trip | **PASS** | `vm.reclaim_swap`; swap-out, `PAGE_SWAP` slot, swap-in, value preservation, slot release |
| Pressure reclaim | **PASS** | `vm.pressure`; forced low watermark triggers pressure reclaim and preserves data |
| ATA swap device | **PASS** | `swap.device`; `swap: device=ata slots=4095`, `ata_present()`, and `vm_swap_roundtrip_test()` |
| M6 syscall table | **PASS** | `syscall.m6_table`; 14 valid calls, frozen M5 prefix shorter, names match, invalid numbers return `-ENOSYS` |
| Ring-3 M6 program | **PASS** | `user.m6_program`; all four logs show `m6test: all ring 3 VM checks passed`, `user: pid=2 ... exited status=0`, and `m6: ring-3 program pid=2 forks=2 mmaps=6 memfds=2` |
| Full matrix | **PASS** | 82/82 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m6-panic-bios-tcg.log`](evidence/stage1/m6-panic-bios-tcg.log); all 82 pass, real `#PF`, resolved trace, exit 35 |
| Release build runs ring-3 init | **PASS** | [`m6-release-idle.log`](evidence/stage1/m6-release-idle.log); init exits 0, then the M6 idle banner; timeout 124 is expected |

All four positive M6 logs report `-smp 4`, `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`, `module: copied=2`,
`swap: device=ata slots=4095`, the three `init:` lines,
`user: pid=1 ... exited status=0`, the `m6test` lines,
`user: pid=2 ... exited status=0`, and 82 passing tests. The M6 tests run after
`pmm_reclaim_bootloader()`, so both module images must have been copied into
the static arena before reclamation. User processes remain pinned to the BSP;
the other CPUs run kernel threads and the scheduler.

## M5 gate verification (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Separate userland build | **PASS** | `user/` is built by its own Makefile; `kernel.elf` contains no user object and no `user_main`/`user_start_c`/`init_data_marker` symbol |
| Module snapshot before reclamation | **PASS** | All four logs show `module: copied=1 ... path="/boot/init.elf" size=20008` and `arena=20016/2097152 bytes` before `pmm: released ...` |
| ELF64 validation and malformed rejection | **PASS** | `elf.validate`; the real module has entry `0x400000` and two PT_LOAD segments; bad magic, `ET_REL`, zero phnum, and W+X are rejected |
| ELF loading, W^X/NX, stack, and teardown | **PASS** | `elf.load`; entry is user/RX, data is RW/NX, stack is RW/NX, argv is readable, and every tracked page/frame is released |
| Checked copies and EFAULT | **PASS** | `syscall.copy`; round-trip succeeds; unmapped, kernel, overflow, and read-only destinations are rejected without faulting |
| Syscall table and error convention | **PASS** | `syscall.table`; five valid numbers, names match, invalid numbers return `-ENOSYS`, invalid names are NULL |
| Ring-3 init and syscall stress | **PASS** | `user.init`; all four logs show `init: hello from ring 3`, the rejected pointer, the passed checks, `exited status=0`, and `getpid=1001 yield=10 write=4 exit=1` |
| Full matrix | **PASS** | 72/72 on BIOS/UEFI64 with TCG/KVM from one frozen self-test build |
| Deliberate panic after all tests | **PASS** | [`m5-panic-bios-tcg.log`](evidence/stage1/m5-panic-bios-tcg.log); all 72 pass, real `#PF`, resolved trace, exit 35 |
| Release build runs ring-3 init | **PASS** | [`m5-release-idle.log`](evidence/stage1/m5-release-idle.log); init exits 0, then the M5 idle banner; timeout 124 is expected |
| CPL3 fault terminates only the process | **PASS** | supplementary [`m5-user-fault-sanity.log`](evidence/stage1/m5-user-fault-sanity.log); intentional user `#PF` at `0xdead00`, no nested panic, 71/72 with only the expected `user.init` failure |

All four positive M5 logs report `-smp 4`, `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`, the module snapshot, the three `init:`
lines, `user: pid=1 tid=19 exited status=0`, and 72 passing tests. The M5 tests
run after `pmm_reclaim_bootloader()`, so the module snapshot must have copied
the init ELF into the static arena before reclamation. The init thread is pinned
to the BSP; the other CPUs remain in the scheduler but do not execute user code.

The supplementary fault run is **not** part of the 72-test gate. It builds a
throwaway init outside the tree with an intentional read of `0xdead00`, installs
it around the frozen self-test kernel, and expects `user.init` to be the only
failure (71 passed, 1 failed, exit 35). Its purpose is to exercise the CPL3
fault path and the `exception_depth` ordering that the positive gate cannot
exercise.

## M4 gate verification (retained)

| Gate item | Result | Evidence |
| --- | --- | --- |
| Limine MP response and all APs online | **PASS** | `smp.online`; `smp: detected=4 online=4 bsp_index=0 bsp_lapic=0 max_cpus=8`, x2APIC off, MP records detached after startup |
| Per-CPU state and `%gs` self pointer | **PASS** | `smp.online`; every `percpu` self pointer matches its index, LAPIC IDs agree, and each CPU reports its timer/state |
| IPI ping delivery | **PASS** | `smp.ping`; each target's IPI count advances by exactly one |
| Synchronous and asynchronous cross-CPU calls | **PASS** | `smp.call`; functions run on every target with that CPU's `percpu`; `smp_call_wait()` observes completion |
| TLB shootdown on remote CPUs | **PASS** | `smp.tlb`; remote reads observe the remapped page contents after map/unmap, proving the shootdown completed |
| Scheduler startup on every CPU | **PASS** | `sched.init`; every CPU has an enabled current thread; BSP adopts its boot context; APs park theirs and enter the scheduler |
| Pinned thread execution and completion | **PASS** | `sched.thread`, `sched.cross_cpu`; BSP and AP workers run on the requested CPU and reach the expected counts |
| Preemption at IRQ exit | **PASS** | `sched.preempt`; two CPU-bound threads both run and the kernel records additional preemptions/switches under quantum 2 |
| SMP spinlock stress | **PASS** | `sched.spinlock`; four CPUs perform 2,000 locked increments each with no lost updates (final count 8,000) |
| Per-CPU timer and scheduler ticks | **PASS** | `sched.ticks`; every CPU's timer and scheduler tick counts advance by at least two |
| Release build reaches SMP idle | **PASS** | [`m4-release-idle.log`](evidence/stage1/m4-release-idle.log); `M4 boot complete; SMP scheduler active on 4 CPUs, idling`, expected timeout 124 |
| Deliberate panic after all tests | **PASS** | [`m4-panic-bios-tcg.log`](evidence/stage1/m4-panic-bios-tcg.log); all 67 tests pass, real `#PF`, resolved trace, exit 35 |

All four positive M4 logs report `-smp 4`, `smp: detected=4 online=4`,
`sched: scheduler active on 4 CPUs`, and 67 passing tests. AP startup and
scheduler initialization run before `pmm_reclaim_bootloader()`.
`boot_mp_detach()` drops the live Limine records before reclamation, and no AP
allocates a PMM frame. Limine's MP trampoline adds reclaimable low memory under
UEFI, so the first reclaimed frame is `0x1000` in every M4 configuration; the
M2 `pmm.reclaim` contract still passes.

## M3 gate verification (retained)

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

M3 initialization was ordered deliberately. `irq_init`, ACPI discovery,
APIC/HPET setup, and timer calibration run before `pmm_reclaim_bootloader()`.
Those paths allocate three page-table frames and three MMIO leaf mappings, so
reclamation sees the post-setup allocator state. M3's recorded `pmm.reclaim`
contract held with the first reclaimed frame at `0x1000` under BIOS and
`0x87000` under UEFI, and all 57 M3 tests ran after bootloader memory had been
released. M4 starts the APs before reclamation as well; the MP trampoline adds
reclaimable low memory under UEFI, so the M4 first reclaimed frame is `0x1000`
in every configuration. See the M4 gate above.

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

## M6 panic procedure

The panic build runs all 82 tests and, only if they pass, arms the deliberate
unmapped read at `0xffffffffc0000000`.

```bash
make PANIC_TEST=1 -j"$(nproc)" iso
BUILD_DIR=build/panic-test ISO=build/panic-test/kernel.iso TIMEOUT=240 \
    tools/test-qemu.sh bios tcg panic
```

The recorded panic build is `m6-dev (2026-10-28T10:44:11Z)`. The harness accepts
it only with QEMU exit 35 and the markers listed under
[Result contract](#result-contract). Selected output:

```text
[TEST] user.m6_program ... PASS
[TEST] panic.injection ... ARMED (deliberate page fault)

*** KERNEL PANIC ***
build: m6-dev (2026-10-28T10:44:11Z)
reason: unhandled CPU exception
[EXC] fatal vector=14 (page fault) error=0x0 rip=0xffffffff800178d0
state: cs=0x8 rflags=0x10046 rsp=0xffffffff807c2f90 ss=0x10
fault: cr2=0xffffffffc0000000 cr3=0x7f000 cr0=0x80010011 cr4=0x3000a0 efer=0xd01
page-fault flags: present=0 write=0 user=0 reserved=0 instruction=0 pk=0 shadow_stack=0 sgx=0
[TRACE] exception stack
[TRACE] #0 0xffffffff800178d0 panic_fault_leaf+0x0
[TRACE] #1 0xffffffff8001956e m1_panic_injection+0x1e
[TRACE] #2 0xffffffff80026b9d kernel_selftests_run+0x6ad
[TRACE] #3 0xffffffff8000ab5e kmain+0x2be
[TRACE] #4 0xffffffff80026c43 _start.hang+0x0
*** SYSTEM HALTED ***
```

CR3 is the kernel PML4 physical address (`0x7f000` in this run), not a
Limine-owned table. The panic occurs with all four CPUs online, the scheduler
started by the M4 tests, and the M6 VM/swap layer initialized; the stack is the
main kernel stack, which is what the frame-pointer unwinder supports. IST-stack
tracing is not implemented. Evidence:
[`m6-panic-bios-tcg.log`](evidence/stage1/m6-panic-bios-tcg.log), SHA-256
`edeafe40be05823b3f2f47224818fda8f5d402f2ad00c3b3b6e49950a4762316`.

The earlier M4 panic run (`m4-panic-bios-tcg.log`, build `11:52:54Z`, 67
tests) remains byte-for-byte unchanged as historical evidence.

## Release/idle verification

`make SELFTEST=0 iso` builds a kernel with no test objects linked. A BIOS/TCG
run with `-smp 4` and the harness ATA swap disk timed out as expected (exit
124) after launching the separate init module and printing:

```text
[INFO] swap: device=ata slots=4095 page_size=4096
[INFO] swap: slots=4095 used=0 high=0 outs=0 ins=0 reads=0 writes=0 failures=0
[INFO] module: copied=2 capacity=8 arena=60240/2097152 bytes
[INFO] module: [0] path="/boot/init.elf" size=20016
[INFO] module: [1] path="/boot/m6test.elf" size=40216
[INFO] syscall: ABI=1..14 count=14 entry=0xffffffff80017660
[INFO] smp: detected=4 online=4 bsp_index=0 bsp_lapic=0 max_cpus=8
[INFO] timer: started vector=0x40 period=626465 ticks frequency=62646468 Hz
[INFO] sched: scheduler active on 4 CPUs
[INFO] user: pid=1 scheduled as thread=8 on cpu[0]
[INFO] user: entering pid=1 tid=9 entry=0x400000 rsp=0x7fffefffd0
init: hello from ring 3
init: invalid user pointer rejected
init: ring 3 syscall checks passed
[INFO] user: pid=1 tid=9 exited status=0
[INFO] kernel: M6 boot complete; ring-3 init exited status=0; VM/swap active; SMP scheduler active on 4 CPUs, idling
```

Timeout is the expected outcome for this run; the kernel is intentionally
idling in its per-CPU idle threads with interrupts enabled and the LAPIC timers
running. The release build does not run the M6 ring-3 program; it records the
VM/swap initialization and the two-module snapshot, then runs init. The frame
counts differ from the self-test build because the release image is smaller and
its physical reservations differ. Evidence:
[`m6-release-idle.log`](evidence/stage1/m6-release-idle.log), SHA-256
`ee8289a5153665a917f6fb0ce373c7e62c8b2d6e75be5dce0985779e76563444`.

## Framebuffer screenshot

The framebuffer gate is the in-kernel `fb.pixels` and `fb.console` readback
tests. A screenshot is supplementary visual evidence captured from the release
build with QEMU's QMP `screendump` command.

```bash
rm -f /tmp/opencode/m6-qmp.sock /tmp/opencode/m6-fb.ppm \
      /tmp/opencode/m6-fb.png /tmp/opencode/m6-fb-serial.log \
      /tmp/opencode/m6-swap.img
truncate -s 16M /tmp/opencode/m6-swap.img
qemu-system-x86_64 \
    -accel tcg,thread=single -cpu max -M q35 -m 512M -smp 4 \
    -display none -monitor none \
    -serial file:/tmp/opencode/m6-fb-serial.log -no-reboot \
    -device isa-debug-exit,iobase=0x501,iosize=4 \
    -device piix3-ide,id=ide \
    -drive id=swap,if=none,format=raw,file=/tmp/opencode/m6-swap.img \
    -device ide-hd,drive=swap,bus=ide.0,unit=0 \
    -cdrom build/release/kernel.iso -boot order=d -net none \
    -qmp unix:/tmp/opencode/m6-qmp.sock,server=on,wait=off &
qpid=$!

for i in $(seq 1 240); do
    if grep -q 'M6 boot complete' \
        /tmp/opencode/m6-fb-serial.log 2>/dev/null; then
        break
    fi
    sleep 0.25
done
grep -q 'M6 boot complete' \
    /tmp/opencode/m6-fb-serial.log

python3 - /tmp/opencode/m6-qmp.sock /tmp/opencode/m6-fb.ppm <<'PY'
import json, socket, sys, time

sock_path, output = sys.argv[1], sys.argv[2]
sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
for _ in range(80):
    try:
        sock.connect(sock_path)
        break
    except OSError:
        time.sleep(0.25)
else:
    raise SystemExit("QMP connect failed")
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
ffmpeg -y -loglevel error -i /tmp/opencode/m6-fb.ppm /tmp/opencode/m6-fb.png
sha256sum /tmp/opencode/m6-fb.png
```

The recorded image is
[`m6-framebuffer.png`](evidence/stage1/m6-framebuffer.png), 1280×800, SHA-256
`da94a9e87c83abb565275934b14b77d9390ffd106c9fbee2a222e6d6bb3b326c`. Its release
serial log reported `fb: 1280x800 pitch=5120 bpp=32 scale=2 console=80x50`,
`swap: device=ata slots=4095`, `module: copied=2`,
`smp: detected=4 online=4`, `sched: scheduler active on 4 CPUs`, the three
ring-3 `init:` lines, and the M6 idle banner. The screenshot is captured under
QEMU BIOS/TCG. The matching serial capture is
[`m6-framebuffer-serial.log`](evidence/stage1/m6-framebuffer-serial.log),
SHA-256 `66980b989494e11150fef713b509ff16a6f8cb34a7b171645583e6aa74aaf141`.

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
compiled only under `CONFIG_PANIC_TEST` and is reached only after all 82 tests
pass. It is the panic-mode test, not a hidden self-test failure.

### M1 panic mode

The M1 panic evidence remains in
[`m1-panic-bios-tcg.log`](evidence/stage1/m1-panic-bios-tcg.log). That run was
captured from the M1 build and is not replaced by the M6 panic log.

## Recorded M6 matrix

Self-test build: `m6-dev (2026-10-28T10:37:35Z)`. Every boot used `-smp 4` and
the harness ATA swap disk.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 82/82 | [`m6-bios-tcg.log`](evidence/stage1/m6-bios-tcg.log) | `9cb601172afa864b8e5c0321671f51077ca42cccaaa96b9e3a4e65513df2ee5c` |
| UEFI64 | TCG | PASS, 82/82 | [`m6-uefi-tcg.log`](evidence/stage1/m6-uefi-tcg.log) | `4c3299b9de0b0dc1cf84c4eccec2b62725e757e2aa2f9bfc03790747e207e179` |
| BIOS | KVM | PASS, 82/82 | [`m6-bios-kvm.log`](evidence/stage1/m6-bios-kvm.log) | `8b852d240fda6e70fb11a021baf72f75edaa7cbb3bc1ced68e72f160aab32948` |
| UEFI64 | KVM | PASS, 82/82 | [`m6-uefi-kvm.log`](evidence/stage1/m6-uefi-kvm.log) | `6301e3f73e10b1e6bea150c9ebe065b35e14b638e84f8cd18f683da881f08b0f` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `10:44:11Z` | all 82 pass, QEMU exit 35, panic PASS | [`m6-panic-bios-tcg.log`](evidence/stage1/m6-panic-bios-tcg.log) | `edeafe40be05823b3f2f47224818fda8f5d402f2ad00c3b3b6e49950a4762316` |
| Release idle | `10:44:26Z` | timeout 124 expected, init status 0, VM/swap and scheduler idle | [`m6-release-idle.log`](evidence/stage1/m6-release-idle.log) | `ee8289a5153665a917f6fb0ce373c7e62c8b2d6e75be5dce0985779e76563444` |
| Framebuffer screenshot | release ISO | 1280×800 PNG | [`m6-framebuffer.png`](evidence/stage1/m6-framebuffer.png) | `da94a9e87c83abb565275934b14b77d9390ffd106c9fbee2a222e6d6bb3b326c` |
| Framebuffer serial | release ISO | M6 idle banner present | [`m6-framebuffer-serial.log`](evidence/stage1/m6-framebuffer-serial.log) | `66980b989494e11150fef713b509ff16a6f8cb34a7b171645583e6aa74aaf141` |

Artifacts:

```text
self-test  ELF  9,061,312 bytes  445db4ecc6b9144d86451f056c848251e987f93aaa96fc6e12ba83ba05c3284e
           ISO 13,449,216 bytes  0b531f8a55eb4e1db7e9f2025df57c70e8cb8a0f894f47f74e7fb071610531a8
init       ELF     20,016 bytes  c02f197d4348a8aecbdfcae6c8e5281f42e0ade75257c3ee9ce8475c15359900
m6test     ELF     40,216 bytes  3eb98cd1b88794b492bf424555e14aa23ceb35b255a8d2ca076a6e1e92659122
panic      ELF  9,061,464 bytes  253346004fdf5d3d4264c67d815e54cdbbbc5251741dc1cb89d663d5d6150a2e
           ISO 13,449,216 bytes  6f2a2ffcd56b5fac9ff7ab2a56c5dc3a69cc799154c92b740a73d169e18c541e
release    ELF  8,738,784 bytes  2c276d05feb893ee7408198a6f7aee7af0741d74f533a606c4901644b92def1a
           ISO 13,125,632 bytes  12f47c6db178e1471638418c97f981d2a1e757a04797005a1eac53efc54c1dae
```

UEFI serial logs contain ANSI positioning escapes from Limine/OVMF before the
kernel banner. They do not affect the marker checks. To read them comfortably:

```bash
sed 's/\x1b\[[0-9;]*[A-Za-z]//g' docs/evidence/stage1/m6-uefi-tcg.log
```

The recorded M6 runs all completed at 82/82. The first two UEFI/KVM attempts
stalled inside Limine before kernel entry; the third passed, and the frozen
matrix above is complete. This is recorded as an OVMF/QEMU/Limine environment
flake, not a kernel result. M1, M3, M4, and M5 recorded similar pre-kernel
UEFI/KVM stalls.

## Recorded M5 matrix (retained)

Self-test build: `m5-dev (2026-10-27T12:37:08Z)`. Every boot used `-smp 4`.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 72/72 | [`m5-bios-tcg.log`](evidence/stage1/m5-bios-tcg.log) | `4819cf67bdb655dfb54b9e2f957c1ca46aa53ecf597f4acbbac90eaffab3c5b9` |
| UEFI64 | TCG | PASS, 72/72 | [`m5-uefi-tcg.log`](evidence/stage1/m5-uefi-tcg.log) | `ace254de3f0349daf2ed2648c1cd667685c96398849917147f1cb6b85a592116` |
| BIOS | KVM | PASS, 72/72 | [`m5-bios-kvm.log`](evidence/stage1/m5-bios-kvm.log) | `e0401b5aafd405fa16a6fbccfb01cf5a66084f9f300dca6f297426f7a4c0e385` |
| UEFI64 | KVM | PASS, 72/72 | [`m5-uefi-kvm.log`](evidence/stage1/m5-uefi-kvm.log) | `e9a9ff2c758e1aa4325cb5a0679c9ddccaa625d768c37ea1a832a2ba9c429c73` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `12:42:02Z` | all 72 pass, QEMU exit 35, panic PASS | [`m5-panic-bios-tcg.log`](evidence/stage1/m5-panic-bios-tcg.log) | `b7e771b0e10696adce54ac8c58073ad0c80c241bd9cc11fa11039f1208aa1e22` |
| Release idle | `12:42:17Z` | timeout 124 expected, init status 0, scheduler idle | [`m5-release-idle.log`](evidence/stage1/m5-release-idle.log) | `9b913cb188e1acd09325ae6a2dab1441398eb702b3d9f2adc01ded723cfdb971` |
| Framebuffer screenshot | release ISO | 1280×800 PNG | [`m5-framebuffer.png`](evidence/stage1/m5-framebuffer.png) | `4437e995957d2eaf9ac9750eb593c1aa8f1c43975d55bebf04ef670eb1b9d8b8` |
| Framebuffer serial | release ISO | M5 idle banner present | [`m5-framebuffer-serial.log`](evidence/stage1/m5-framebuffer-serial.log) | `55c5a995e41440b3c74df7fb73a15e9c0714a0d3194663a6255257021bac4be7` |
| CPL3 fault sanity | frozen self-test kernel + throwaway init | 71/72, only `user.init` fails as expected, exit 35 | [`m5-user-fault-sanity.log`](evidence/stage1/m5-user-fault-sanity.log) | `ee680a2328533db13ffa84c05a943284fe818ebd57f58c9bbe6d07c62f04aa11` |

Artifacts:

```text
self-test  ELF  5,149,056 bytes  1efb168e99825264850a8f4eab01eec7457596c7a5e21ed524d5dea87526d5e8
           ISO  9,486,336 bytes  e211ebc53e0d1d728cc5159beb7a8c2bc2ddb7a8bb362c9840205e0f443c482a
user       ELF     20,008 bytes  0aaf04f169a10559c485ef1acbbb25080fe664e25ba765019130c090f0d2784b
panic      ELF  5,149,200 bytes  42ba94019a7e2532a2559b3342df924490203ee50471bb8346bc430a8bb045f9
           ISO  9,486,336 bytes  7f52bf1cba47b6792b7c54d144b5d96284cdb121d7dce635296f645663188555
release    ELF  4,889,784 bytes  d9a5b37920d150b611bd012354a79c2e8c229b1972335c16f9643162de1cee0e
           ISO  9,226,240 bytes  b4e1f4d0d3678bb830166e91657bf4704ce736b76bcf0c0a036e3e718be6c3dc
```

UEFI serial logs contain ANSI positioning escapes from Limine/OVMF before the
kernel banner. They do not affect the marker checks. To read them comfortably:

```bash
sed 's/\x1b\[[0-9;]*[A-Za-z]//g' docs/evidence/stage1/m5-uefi-tcg.log
```

The recorded M5 runs all completed at 72/72. The first UEFI/KVM attempt stalled
inside Limine at `limine: Loading executable ...` before kernel entry; the
immediate retry passed, and the frozen matrix above is complete. This is
recorded as an OVMF/QEMU/Limine environment flake, not a kernel result. M1, M3,
and M4 recorded similar pre-kernel UEFI/KVM stalls.

## Recorded M4 matrix (retained)

Self-test build: `m4-dev (2026-10-27T11:51:31Z)`. Every boot used `-smp 4`.

| Firmware | Acceleration | Result | Log | SHA-256 |
| --- | --- | --- | --- | --- |
| BIOS | TCG | PASS, 67/67 | [`m4-bios-tcg.log`](evidence/stage1/m4-bios-tcg.log) | `b11a124e048a520562e1ef03a5fa31ffc5146fa36552be24000d56252635b494` |
| UEFI64 | TCG | PASS, 67/67 | [`m4-uefi-tcg.log`](evidence/stage1/m4-uefi-tcg.log) | `9bc2cbe46a82612c84c04b1fec60babc682e0517197c9f4d7aed86955b2c7ce4` |
| BIOS | KVM | PASS, 67/67 | [`m4-bios-kvm.log`](evidence/stage1/m4-bios-kvm.log) | `efbe23904c102d57b74840e11f7aecee27acae81097d48cfd2cce371a7793e28` |
| UEFI64 | KVM | PASS, 67/67 | [`m4-uefi-kvm.log`](evidence/stage1/m4-uefi-kvm.log) | `6388c8a472738fd7aa73df9f41da3ef13eb9ea399878c9ce81f079afbbe9c49e` |

Supplementary runs:

| Kind | Build | Result | Log/image | SHA-256 |
| --- | --- | --- | --- | --- |
| Deliberate `#PF` panic | `11:52:54Z` | QEMU exit 35, panic PASS | [`m4-panic-bios-tcg.log`](evidence/stage1/m4-panic-bios-tcg.log) | `a1cabfd28789a1709c5d4aa0b5a7384d79dcb83a9d9500015d1a2179daeda079` |
| Release idle | `11:53:12Z` | timeout 124 expected, scheduler idle | [`m4-release-idle.log`](evidence/stage1/m4-release-idle.log) | `cd9f66f683c9706c1d94cac3d3a35eb71a40cf4e9aa177cc7870e0a67ab5ebe1` |
| Framebuffer screenshot | release ISO | 1280×800 PNG | [`m4-framebuffer.png`](evidence/stage1/m4-framebuffer.png) | `55f9626834096326cd758d0ca835d49f56cdfc3f3b1d80d717b2b2526308b98b` |
| Framebuffer serial | release ISO | idle banner present | [`m4-framebuffer-serial.log`](evidence/stage1/m4-framebuffer-serial.log) | `e8e8782b45064d802952c0a9e187bd493a1fc39f4e285e490d407c77bf8388f4` |

Artifacts:

```text
self-test  ELF  2,881,784 bytes  611944ed7d315bf5c8968d6902f2cbe0c5f6e191cb7a708729e1aab3a2f05c51
           ISO  7,198,720 bytes  021795e3d23850357c2257715b43f34a12a14bcfb39ed0f28a004da20074f061
panic      ELF  2,886,016 bytes  8bed7de58b2f88161bb6edd46eb4ec75326f2f37eedfe02b1ef71dbb7a568a05
           ISO  7,202,816 bytes  5acb0ef04b173dbbe0502774de2826979cf15892fde4bd31456d3eda5d85fd57
release    ELF  2,649,752 bytes  352675850f2baa58d01bcf91e4107bb61be7f4ab362fdb6d4ab5d27d1ad5f070
           ISO  6,965,248 bytes  c9e0ba06ab4e1f4aae40c7d14f790971f3a6def5881230b5c82d6b9d0eb12e70
```

UEFI serial logs contain ANSI positioning escapes from Limine/OVMF before the
kernel banner. They do not affect the marker checks. To read them comfortably:

```bash
sed 's/\x1b\[[0-9;]*[A-Za-z]//g' docs/evidence/stage1/m4-uefi-tcg.log
```

The recorded M4 runs all completed at 67/67. Two earlier UEFI/KVM attempts
stalled inside Limine at `limine: Loading executable ...` before kernel entry;
the third passed, and the frozen matrix above is complete. This is recorded as
an OVMF/QEMU/Limine environment flake, not a kernel result. M1 and M3 recorded
similar pre-kernel UEFI/KVM stalls.

## Recorded M3 matrix (retained)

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
- The ISO build uses the host's Limine 12.9.6 assets and host `xorriso`; those
  are not vendored. The Limine protocol header and the font are vendored and
  pinned.
- KVM results depend on the host CPU features and kernel; TCG `-cpu max`
  provides a software model independent of the host.
- M6 has only been exercised under QEMU, not physical hardware. The recorded
  matrix uses four emulated CPUs; the static limit is eight.
- The recorded M6 evidence was captured from the source tree before the M6
  commit. M0–M5 evidence files were not modified. The frozen self-test logs
  record `/boot/init.elf` at 20,016 bytes, `/boot/m6test.elf` at 40,216 bytes,
  and their SHA-256 values; a change to either userland program requires
  rebuilding and re-running the matrix.
- The allocator is tested with 512 MiB of guest RAM. The 4 GiB bitmap covers the
  full managed window regardless of installed memory, and the logs note physical
  memory above 4 GiB when present.
- Each normal M6 run attaches a fresh 16 MiB raw swap image. Do not reuse an
  image between concurrent runs; the harness creates one per configuration.
- UEFI/KVM runs can occasionally stall inside Limine before kernel entry, as
  recorded for M1, M3, M4, M5, and M6. Retry before treating such a stall as a
  kernel failure; the frozen M6 matrix passed on the third attempt.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| `make` fails with a warning error | Fix the warning; the build intentionally uses `-Werror` |
| `Limine does not support the requested base revision` | Use Limine 12.9.6 or newer; verify the ISO contains the current `limine.conf` |
| Build fails in `gen-symbols.py` | The generated table exceeded the fixed 128 KiB `.ksymtab` reservation or the first-pass ELF lacks `__kernel_start`/`__ksymtab_start` |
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
| `apic.ioapic` fails | M3–M6 require exactly one I/O APIC; verify the MADT count and that every redirection reads back masked |
| `acpi.madt` fails | Check the LAPIC/IO APIC addresses, ISO mapping for ISA IRQ0, and NMI source records |
| `apic.local` fails | Check that firmware did not leave x2APIC enabled, that `IA32_APIC_BASE` is valid, and that the MMIO window maps the LAPIC page |
| `apic.hpet` fails | Check the HPET address alignment, revision, timer count, counter width, and period |
| `timer.calibration` fails | Check the PM timer port/width, timer access, and that the LVT timer is masked during calibration; the TSC fallback path is not reachable while ACPI requires a PM timer |
| `timer.interrupts` or `timer.monotonic` fails | Confirm vector `0x40` is registered, the timer is started before `sti`, EOI is sent, and dispatch ticks continue |
| `smp.online` fails | Check the Limine MP response, x2APIC flag, CPU count ≤ 8, BSP LAPIC match, per-CPU `%gs` base, and that every AP reported online |
| `smp.ping` or `smp.call` fails | Check IPI vector registration, `ipi_lock` serialization, LAPIC delivery, the target's `ipi_count`, and call-slot timeouts |
| `smp.tlb` fails | Confirm `paging_map_page`/`unmap`/`protect` call `smp_tlb_shootdown()` after the local flush and that all online CPUs acknowledge |
| `sched.init` fails | Check that `smp_init()` ran before reclamation, every CPU has a timer, idle stacks and guards are mapped correctly, and `smp_scheduler_ready` was published |
| `sched.thread`, `sched.cross_cpu`, or `sched.preempt` fails | Check thread pinning, quantum 2, IRQ-exit preemption, and that interrupts are enabled while waiting |
| `sched.spinlock` loses updates | Check the atomic exchange/release path and that all four CPU workers ran; the final count must be `cpus * 2,000` |
| `sched.ticks` does not advance | Confirm each AP started its LAPIC timer in `sched_ap_enter()` and `sched_tick()` sees an enabled CPU |
| `elf.validate` or `elf.load` fails | Check the module snapshot, ELF64 header/PT_LOAD constraints, the user window, and that `/boot/init.elf` is the separately built userland |
| `syscall.copy` fails | Confirm `vm_process_range_valid` checks U/S and writable bits page by page through the target root and that SMAP `stac`/`clac` are balanced |
| `syscall.table` or `syscall.m6_table` fails | Check the 14-number ABI in `uapi/syscall.h` and the syscall name table |
| `user.init` fails | Inspect the module snapshot, ring-3 entry line, the three `init:` lines, the syscall statistics, and the exit status; verify the syscall frame push order and `swapgs` path |
| `vm.address_space` fails | Check `paging_create_address_space()` shares PML4 entries 256–511 and that each process root owns its user half |
| `vm.vma`, `vm.demand`, or `vm.file_mapping` fails | Inspect VMA splitting/merging, the mmap window, PTE flags, page-cache refs, and writeback; verify `vm_handle_fault()` dispatch order |
| `vm.cow_fork` fails | Check `PAGE_COW` on both parent and child PTEs, mapcount updates, and that a COW write allocates a private frame without changing the peer |
| `vm.reclaim_swap` or `vm.pressure` fails | Check the clock reference bits, reverse lookup, swap slot bitmap, low watermark, and that reclaim drops the VM lock before TLB shootdown |
| `swap.device` fails | Verify the QEMU harness attaches the ATA disk (`-device piix3-ide`, `ide-hd`) and that the image is at least 16 MiB; without it the RAM fallback reports 256 slots |
| `user.m6_program` fails | Inspect the `m6test` ring-3 lines, the two forks/waits, memfd descriptors, and `m6: ring-3 program ...` statistics; confirm module 1 is `/boot/m6test.elf` |
| User fault panics or triggers a nested-exception panic | Confirm CPL3 fault routing runs before `exception_depth++` and terminates only the process |
| UEFI run does not reach the kernel | Check the OVMF path and that the ISO has `/EFI/BOOT/BOOTX64.EFI`; retry a Limine pre-kernel stall |
| BIOS run does not reach the kernel | Verify `limine bios-install` ran and `/boot/limine/limine-bios.sys` exists |
| KVM run exits 77 | `/dev/kvm` is not accessible; use TCG |
| QEMU times out in a self-test run | Inspect the log; the 82 tests should finish well inside 240 seconds |
| Panic mode does not exit 35 | Build with `PANIC_TEST=1`; a normal self-test build exits 35 only on failure |
| No serial output | Confirm `-serial stdio` (or the screenshot command's serial file) and that COM1 is not disabled in QEMU |
| `fb.pixels` or `fb.console` fails | Inspect the reported framebuffer geometry/format; QEMU BIOS/TCG uses 1280×800, 32 bpp here |
| Stale image after switching modes | Paths are per-mode (`build/selftest`, `build/panic-test`, `build/release`); run `make clean` if unsure |
