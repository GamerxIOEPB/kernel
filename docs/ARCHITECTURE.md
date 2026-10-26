# Architecture — Stage 1, M0

## Scope

M0 proves that a freestanding x86-64 kernel can be loaded by Limine under both
BIOS and UEFI, take ownership of a small execution environment, report the
platform state, and terminate QEMU with a machine-checkable test result.

M0 deliberately does **not** own interrupts, page tables, physical memory, or
application processors yet. Those boundaries are stated explicitly so that
passing M0 is not mistaken for a general-purpose kernel.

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
                          +-- entry.asm: cli, cld, switch to kernel stack
                          +-- kmain:
                                serial_init
                                print build banner
                                validate Limine base revision 6
                                cpu_detect + cpu_report
                                boot_report (requests, memmap, RSDP, paging)
                                M0 self-tests -> QEMU exit
                                  or release idle loop
```

The Limine configuration uses `timeout: 0`, so the sole entry is selected
immediately. The configuration still permits interactive menu use when booted
manually.

## Linker and runtime layout

The kernel is linked as a non-PIE ELF64 executable in the topmost 2 GiB, as
required by the Limine protocol. The recorded M0 build has this layout:

| Virtual address | Section | Size | Permissions | Purpose |
| --- | --- | ---: | --- | --- |
| `0xffffffff80000000` | `.limine_requests` | `0x2a0` | RW | Base revision, markers, nine requests |
| `0xffffffff80001000` | `.text` | `0x37c7` | RX | Entry stub and kernel code |
| `0xffffffff80005000` | `.rodata` | `0x14a0` | R | Strings and constant data |
| `0xffffffff80007000` | `.bss` | `0x10090` | RW, NOBITS | Zeroed state and 64 KiB stack |
| `0xffffffff80017090` | `__kernel_end` | — | — | End of loaded image |

`__kernel_start` is exactly `0xffffffff80000000`, and the ELF entry point is
`_start` at `0xffffffff800047b0` (the exact value shifts as code changes). The
physical load address is chosen by Limine; observed values include
`0x1ff1c000` under BIOS and `0x1bfd3000` under UEFI with 512 MiB of guest RAM.

The four program headers intentionally separate the request block (writable,
because Limine stores response pointers there), executable text, read-only
data, and writable data/BSS. `.bss` is the final mapped allocation so the
on-disk image does not contain the 64 KiB stack.

### Entry stack

Limine enters the kernel on a bootloader-owned stack in
bootloader-reclaimable memory. That stack's lifetime and size are not part of
the kernel's long-term memory plan, so `entry.asm` immediately switches `rsp` to
`kernel_stack_top`, the end of a 64 KiB `.bss` array:

- `cli` and `cld` make no assumptions about inherited interrupt or direction
  flags.
- `rsp` is 16-byte aligned before `call kmain`, so the C function observes the
  SysV ABI-required `rsp % 16 == 8` at entry.
- There is no guard page below this stack in M0. A stack overflow will not be
  detected by hardware.

The Limine-provided stack is abandoned, not reclaimed. No memory is reclaimed
in M0.

## Limine requests

All requests are `volatile` objects in `.limine_requests`, enclosed by the
protocol start/end markers and kept by the linker script. Limine reported nine
requests, matching the nine structures:

| Request | Use |
| --- | --- |
| `limine_bootloader_info_request` | Loader name/version |
| `limine_firmware_type_request` | BIOS vs UEFI32/64 |
| `limine_executable_cmdline_request` | Kernel command line |
| `limine_hhdm_request` | Higher-half direct-map offset |
| `limine_paging_mode_request` | Force and verify 4-level paging |
| `limine_memmap_request` | Physical memory map |
| `limine_executable_address_request` | Kernel physical/virtual base |
| `limine_rsdp_request` | ACPI RSDP address |
| `limine_tsc_frequency_request` | Best-effort TSC frequency |

The base revision tag (`LIMINE_BASE_REVISION(6)`) is also present. The kernel
refuses to continue unless Limine writes zero to the tag's third word, which
means revision 6 was accepted. Both firmware paths report loaded revision 6.

All pointers returned by Limine already include the HHDM offset. The kernel
reads them directly; M0 has no identity-map assumptions.

## Subsystems

### Serial and logging

`kernel/arch/x86_64/serial.c` initializes COM1 to 115200 8N1 with FIFOs and
polling transmit. `kernel/debug/log.c` prepends `[DEBUG]`, `[INFO]`, `[WARN]`,
`[ERROR]`, or `[FATAL]`, formats into a 1 KiB buffer, and emits CRLF. The
serial driver has no interrupt path and no input path.

### Formatter

`kernel/lib/printf.c` is a freestanding formatter shared by logging, panic, and
tests. It supports the conversions and flags listed in `KERNEL_STATUS.md`.
`kvsnprintf`/`ksnprintf` follow C truncation semantics: at most `size - 1`
characters are written, the result is NUL-terminated when `size > 0`, and the
return value is the length the full output would have required.

### CPU identification

`kernel/arch/x86_64/cpu.c` executes CPUID leaves 0, 1, 7, `0x80000000`, and
`0x80000001`, plus leaves `0x80000002`–`0x80000004` for the brand string.
Extended family/model fields are decoded according to the standard Intel/AMD
rules. The brand string is copied with `memcpy` to avoid unaligned 32-bit
stores. CR0/CR3/CR4/EFER are read directly for diagnostic output.

### Boot report

`kernel/boot.c` owns every Limine request and exposes narrow accessors. The
report validates the base revision, HHDM, executable address, paging mode, and
memory map. Missing critical responses panic instead of being silently ignored.
The memory map is only inspected; no ownership is established.

### ACPI

`kernel/acpi.c` validates the RSDP signature and both checksums (legacy 20-byte
and revision-2 extended length). It reports the RSDT or XSDT physical address.
No other ACPI table is parsed.

### Panic and QEMU exit

`kpanic` disables interrupts, reinitializes serial, prints a fixed banner with
the build ID/date and formatted reason, then exits QEMU in a self-test build or
halts forever in a release build. `qemu_debug_exit` writes to port `0x501`;
QEMU's `isa-debug-exit` reports `(value << 1) | 1`, so `0x10` becomes exit 33
(pass) and `0x11` becomes exit 35 (failure).

There is no IDT. A CPU exception before or outside the panic path can
triple-fault and reset the guest; M0 does not claim fault diagnostics. This is
the first M1 item.

## Compilation model

The build uses GCC in freestanding mode with:

- `-mcmodel=kernel`, because the kernel lives in the top 2 GiB;
- `-mno-red-zone`, because interrupts will eventually use the same stack;
- `-mno-sse -mno-mmx -mno-80387`, so the kernel does not depend on FPU state
  that Limine does not define;
- `-fno-pic -fno-pie -fno-stack-protector`, no runtime relocation or stack
  canary machinery;
- `-fno-asynchronous-unwind-tables -fno-unwind-tables`, no unwinder tables;
- `-ffreestanding`, no hosted C library assumptions.

No `libgcc` or host `libc` is linked. `nm -u` on the final ELF is empty and
`readelf -r` reports no relocations.

## Source map

| Path | Responsibility |
| --- | --- |
| `kernel/arch/x86_64/entry.asm` | Stack switch and C entry |
| `kernel/arch/x86_64/serial.c` | COM1 polling driver |
| `kernel/arch/x86_64/cpu.c` | CPUID/CR reporting |
| `kernel/arch/x86_64/qemu_exit.c` | `isa-debug-exit` protocol |
| `kernel/boot.c` | Limine requests, boot report, memmap/RSDP diagnostics |
| `kernel/acpi.c` | RSDP validation |
| `kernel/lib/string.c` | Freestanding memory/string routines |
| `kernel/lib/printf.c` | Formatter |
| `kernel/debug/log.c` | Log-level prefixing |
| `kernel/debug/panic.c` | Panic and halt/exit |
| `kernel/tests/ktest.c` | Test registration, reporting, exit |
| `kernel/tests/m0_tests.c` | Thirteen M0 tests |
| `kernel/main.c` | Boot orchestration |
| `kernel/linker.lds` | High-half layout and program headers |
| `include/` | Kernel headers and freestanding C headers |
| `third_party/limine/limine.h` | Pinned 0BSD Limine protocol header |

## Ownership boundary after M0

Limine still owns the page tables, the HHDM, bootloader-reclaimable memory, the
GDT, and the original boot stack. The kernel owns only its loaded image, its
`.bss` stack, COM1 output, and the CPU state it explicitly changes (none beyond
entry flags). M1 starts the transition to kernel-owned CPU and memory state.
