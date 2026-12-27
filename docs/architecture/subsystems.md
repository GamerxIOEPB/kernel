# Core subsystems

Reference design for logging, CPU state, exceptions, interrupts, timers, SMP, scheduling, tracing, containers, ELF loading, syscalls, init, panic reporting, and the framebuffer console. See the [architecture overview](README.md).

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
exception reports, and tests. It supports integer/string/character/pointer
conversions, width/precision/zero/left/plus/space/alternate flags, and length
modifiers, but not floating point, `%n`, `*` width/precision, wide characters,
or locale; several conversion/narrowing paths are implemented without direct
coverage. `kvsnprintf`/`ksnprintf` follow C truncation semantics: at most
`size - 1` characters are written, the result is NUL-terminated when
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

NX is enabled at the CPU level, and M3–M10 retain the kernel-owned page tables
that apply W^X/NX policy to the kernel image (see
[Kernel page tables](boot-and-memory.md#kernel-page-tables)). SMEP/SMAP are enabled when
available. M5 added user mappings, M6 gives each process its own user page
tables, and M7 routes filesystem syscalls through the same checked copy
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
separately. The user code/data descriptors are used by the M5–M12 ring-3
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

M3–M6 require exactly one I/O APIC; a MADT describing any other count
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
the vector and the saved frame. M51 adds bounded legacy-GSI and MSI/MSI-X
affinity (`irq_set_affinity()`/`irq_set_msi_affinity()`), recording the
selected CPU mask and programming the lowest online CPU; MSI-X affinity is a
device-level update of every table entry, not independent per-entry control.
There is no deferred bottom half, IRQ threading, automatic balancing, or
interrupt-safe allocator.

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
periodic bit, and marks the timer started. M5–M14 inherit the per-CPU timer
startup through `timer_start_ap()`. The release build starts the BSP timer,
adopts the BSP boot context, starts every AP timer as the AP enters the
scheduler, enables interrupts, starts the separate ring-3 init process, waits
for it to exit with status 0, prints the M54 completion banner
(`kernel: M54 boot complete; ...`) summarizing the active capabilities, and
idles in the per-CPU idle threads. The self-test build starts the BSP timer for the M3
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
per-CPU EEVDF run queue, one idle thread per CPU, and per-CPU scheduling
statistics. A thread records its state, CPU, name, entry/argument, saved RSP,
static stack bounds, tick count, switch count, slice state, slice-expiration
count, owning process pointer, CR3, and an embedded `struct eevdf_entity`.
`context_switch()` compares the next thread's CR3 with the current one and
writes CR3 when they differ; kernel threads carry `cr3 = 0` and keep the kernel
root.

Worker stacks are 16 KiB with an unmapped guard page directly below; idle
threads use the per-CPU idle stack, and AP boot threads use the per-CPU boot
stack. The BSP boot thread adopts the main 64 KiB kernel stack in place with
`rsp = 0`.

#### EEVDF policy core

`include/kernel/eevdf.h` and `kernel/eevdf.c` implement a 32-entity EEVDF
policy core. Each entity has:

```text
uint64_t vruntime;    /* weighted virtual runtime in ns */
uint64_t deadline;    /* virtual deadline in ns */
uint64_t slice_ns;    /* requested slice */
uint32_t weight;      /* nice weight */
int      nice;        /* -20..19 */
uint32_t order;       /* FIFO tie-break within equal deadlines */
bool     queued;
```

`eevdf_weight_from_nice()` uses Linux's 40-entry table: nice 0 = 1,024,
−5 = 3,121, +5 = 335, −20 = 88,761, and +19 = 15. Virtual time advances by
`eevdf_scaled_delta(delta_ns, weight) = delta_ns * 1024 / weight`, and
`eevdf_rearm()` sets `deadline = vruntime + slice_ns * 1024 / weight`.

Each CPU owns a `struct eevdf_rq` with a 32-slot `tasks[]` array, a `count`, a
monotonic `min_vruntime`, and a tie-break counter. `eevdf_enqueue()` rejects a
duplicate and clamps a waking entity's `vruntime` up to `min_vruntime`, so sleep
cannot bank virtual time. `eevdf_pick()` scans the queue for the eligible
entity (`vruntime <= min_vruntime`) with the earliest deadline and falls back
to the smallest virtual runtime when none is eligible. `eevdf_preempts()`
compares the running entity's deadline against the best queued candidate.
Because the queue is a fixed array scan, the policy is O(32) rather than a
red-black tree, and `min_vruntime` is monotonic with a wrap guard rather than
Linux's weighted average.

#### Tick accounting and preemption

A timer tick increments the CPU's scheduler tick counter and the current
thread's tick count, charges `TIMER_PERIOD_NS` (10 ms) through
`eevdf_account()`, and updates `min_vruntime` from the running entity's virtual
runtime. It decrements `slice_left`; at zero it re-arms the entity, increments
the per-thread and global slice-expiration counters, and requests a reschedule
when another entity is queued. The reschedule IPI sets the same
`need_resched` flag. Handlers never call the scheduler directly.

`exception_dispatch()` sends the LAPIC EOI before running the handler and
decrements `exception_depth` after it; `sched_irq_exit()` then calls
`sched_schedule(true)` if a request is pending, so the switch happens with no
interrupt frame left on the old stack. Interrupts stay disabled through the
switch and are restored from the resuming thread's saved RFLAGS.

`sched_schedule()` locks the scheduler, consumes `need_resched`, and keeps the
running thread when the queue is empty. When a switch is requested, it
preempts only if the running entity's slice expired, it is no longer eligible,
or a queued entity has an earlier deadline; otherwise the running thread keeps
the CPU and the request is dropped. A running non-idle thread is requeued as
ready; a running idle thread becomes blocked. The scheduler publishes the new
current thread, updates switch/preemption/deadline-preemption statistics,
unlocks, and calls the assembly `context_switch()` on
`old->rsp`/`next->rsp`. A new thread starts through
`thread_entry_trampoline`, which calls its entry function and then
`sched_exit()`. Every selection restarts the entity's requested slice; the
per-thread and global slice-expiration counters record completed slices.

#### Threads, slices, and inspection

`sched_create()` pins a kernel thread to a selected online CPU and rejects
invalid names, entries, CPU indexes, or a full table. `sched_create_user()`
does the same for a process-bound ring-3 thread and records its process/CR3;
`sched_release_thread()` frees that slot after the process is reaped.
`sched_yield()` requeues the current thread; `sched_exit()` marks it finished
and schedules away; `sched_enter_idle()` blocks the current non-idle thread and
enters the idle loop, which enables interrupts and halts. `sched_start()`
adopts the BSP boot context. `sched_start_all_cpus()` starts the BSP timer,
publishes `smp_scheduler_ready`, sends reschedule IPIs to the APs, and waits up
to five seconds for every online CPU to report an enabled scheduler. Each AP
starts its own timer, parks its boot context, and enters the scheduler. The
release path then enables interrupts and idles; the self-test path starts the
same machinery from `sched.init` and creates pinned test workers.

`struct sched_thread_info` and `sched_get_thread_info()` expose thread ID,
pid, state, CPU, name, nice, weight, slice ticks/left/ns, virtual runtime,
deadline, ticks, switches, slice expirations, and queued/running flags.
`sched_set_thread_parameters()` changes nice and slice for the calling thread
only; `sched_set_self_parameters()` is the self-only scheduler wrapper.
Accepted nice values are −20..19 and slices are clamped to 1–100 ms, defaulting
to 20 ms and rounding up to whole 10 ms ticks. `fork` copies the parent's nice
and slice to the child. Global statistics cover created and finished threads,
switches, preemptions, yields, idle entries, slice expirations, and
deadline preemptions; `sched_report()` prints the per-CPU `min_vruntime` and
runnable count.

There is no load balancing, migration after creation, CPU affinity mask,
real-time or deadline scheduling class, bandwidth control, cgroup accounting,
sleep/wakeup queue, blocking wait with timeout, or FPU state. Address-space
context is limited to the per-thread CR3 switch; from M49 user threads are
placed on an online CPU at creation, and they are not migrated afterward. A
blocked thread is simply not runnable; the tests and `waitpid` wait by spinning
with interrupts enabled, not by sleeping. Slices are weighted virtual-time
requests rather than hard timers, and the 100 Hz tick bounds preemption
resolution to 10 ms.

#### User threads on multiple CPUs

There is no load balancing, migration after creation, CPU affinity mask,
real-time or deadline scheduling class, bandwidth control, cgroup accounting,
sleep/wakeup queue, blocking wait with timeout, or FPU state. A blocked thread
is simply not runnable; the tests and `waitpid` wait by spinning with
interrupts enabled, not by sleeping. Slices are weighted virtual-time requests
rather than hard timers, and the 100 Hz tick bounds preemption resolution to
10 ms. M49 schedules user threads on any online CPU, so address-space context
is no longer limited to the BSP: `sched_create_user()` records the owning
process, thread record, CR3, user FS base, and PL3 SSP, and the switch path
restores them. A finished non-leader slot is detached with `auto_release`;
the leader slot remains `THREAD_FINISHED` until `waitpid` reaps the group.
Because the scheduler publishes `current` before the assembly switch, an
`on_cpu` flag is cleared by the incoming thread after the stack switch; slot
retirement and canary rotation wait for that flag rather than for `current`
alone.

An ordinary yield keeps EEVDF's normal pick. A wait-loop yield
(`sched_yield_idle()`) that finds nothing else runnable parks the waiter on
idle and marks it; the next idle-return pick prefers a different runnable
entity over that marked waiter. This prevents a wait loop that yields
immediately from keeping its virtual runtime low and starving the thread it
waits for.

### Thread groups and futexes

`struct user_process` is the M49 thread group. The address-space root and
tagged CR3, VMAs, descriptor table, VFS root, namespaces, uid/gid,
capabilities, seccomp mask, signal dispositions, and group-directed pending set
stay shared. `struct user_thread threads[USER_MAX_THREADS]` holds the
per-thread state: `tid`, scheduler slot, leader flag, FS base, clear-tid
address, blocked mask, thread pending set, signal cookie and active frame, stop
state, shadow-stack window, and startup syscall frame. `USER_MAX_THREADS` is 8,
including the leader; a ninth live thread makes `clone` return `-EAGAIN`.

`user_clone_current()` validates the flags, stack, clear-tid pointer, and TLS
base, allocates a thread record and scheduler slot, copies the caller's syscall
frame with `rax = 0` and `rsp = child_stack`, and publishes the thread. The
child enters `user_clone_thread_entry()`, adopts the per-thread FS base, and
returns to user mode through the same frame-restore path as a syscall. `tid` is
the scheduler slot plus one, so the value is unique while the thread is live
but may be reused after exit. `set_tid_address()` records the same clear-tid
word and returns the caller's tid.

Futex state is a fixed 64-entry global waiter table keyed by
`(user_process *, user address)`. `FUTEX_WAIT` validates a 4-byte aligned
address, copies the 32-bit word, returns `-EAGAIN` on a mismatch, publishes the
waiter under the futex lock, rechecks the word, and then blocks by yielding
until a wake flag, a TSC deadline, or a deliverable signal ends the wait. The
publish-then-recheck order closes the lost-wakeup window. `FUTEX_WAKE` marks up
to the requested number of matching waiters and returns the count. A
`CLONE_CHILD_CLEARTID` or `set_tid_address` exit stores zero to the user word
before waking it, and `user_futex_thread_exit()` removes any remaining waiters
owned by the exiting thread. Timeouts are clamped to 24 hours and the wait
returns `-ETIMEDOUT`; a zero timeout waits until woken or interrupted.

Thread exit is per thread. `user_thread_finish()` records the leader's status,
clears the join word, removes futex waiters, decrements `live_threads`, and
marks the group `completed` only on the last exit. The leader's scheduler slot
is retained until `waitpid`; non-leader slots carry `auto_release` and are
recycled once the scheduler has actually switched away from them. `fork` and
`execve` check `user_group_single_threaded()` and return `-EAGAIN` without
touching the image when more than one thread is live.

### Tracing

`kernel/trace.c` owns the tracing facility. Each online CPU has a fixed
64-record overwrite ring (`UAPI_TRACE_RING_CAPACITY`) and a per-CPU event
counter. Every record contains a global sequence number, a TSC timestamp,
`arg0`, `arg1`, the CPU index, the category, the event, flags, and reserved
space. Sequence numbers are allocated from one global counter, so they are
monotonic across CPUs; a snapshot walks the CPU rings in index order and copies
each retained window oldest-first, up to `UAPI_TRACE_MAX_READ` (256) records.

All public operations take one global spinlock with interrupts saved and
disabled. The disabled fast path performs an acquire load of the enable flag
before taking the lock, so a disabled event is a single read and a branch.
`trace_init()` records one boot-ready event even while tracing is disabled;
that event carries the TSC frequency in `arg0` and the ring capacity in `arg1`.
`trace_set_enabled()`, `trace_clear()`, `trace_get_stats()`, and
`trace_snapshot()` are the control/read API. Clear resets the rings, sequence,
events, overwrites, reads, and category/per-CPU counters, then increments
`clears`; the enable state is unchanged. A snapshot adds the number of copied
records to the persistent read counter.

The six categories are boot, scheduler, IRQ, syscall, module, and user.
Scheduler events are switch, slice, preempt, and yield; scheduler events carry
thread IDs (and slice ticks for slice). IRQ events are external and timer, with
the vector in `arg0`; vector `0x40` is sampled every 16th interrupt and external
IRQs are recorded individually. Syscall events are call and unknown, with the
syscall number in `arg0` and the first argument in `arg1`. Module events are
load and unload with page/relocation or remaining-module counts. User events are
start, exit, and fault with pid/thread, exit status, or vector/RIP arguments.
The stats block aggregates events, overwrites, reads, clears, per-category and
per-CPU counts, enable state, initialization, CPU count, and ring capacity.
`trace_report()` prints the final aggregate report at the end of the self-test
and in the release path.

There is no dynamic filtering, per-event mask, task/cgroup scoping, per-CPU
selection, persistence, nanosecond conversion, or trace file descriptor. The
rings are fixed-size and lossy by design: a burst larger than 64 records per CPU
overwrites the oldest entries, and a snapshot is not an atomic cross-CPU cut.
`tracectl`/`traceread` do not restrict access by privilege.

### Containers

`container_create(name, limits, caps, id_out)` (57) does not require a specific
capability; it copies the optional name and
limits, rejects any capability bit the caller does not hold, composes six fresh
namespaces and a private tmpfs root, records the limits, and writes a container
ID. `container_enter(id)` (58) attaches the caller, switches its namespace
proxy, intersects its capabilities with the container bitmap, sets uid/gid 0 in
the container user namespace, and returns `-EBUSY` if the caller already belongs
to a different container. `container_info` (59) and `container_limits` (60) copy
`struct uapi_container_info` and `struct uapi_container_limits` through the
checked user-copy path. `container_destroy(id)` (61) may be called by the
container owner; any other caller needs `UAPI_CAP_SYS_ADMIN` in the initial
user namespace. Destroy removes the object from lookup and drops the creation
reference; attached processes keep their own references until they exit.
`seccomp(low, high)` (62) installs a monotonic allow mask over
syscalls 0–63; a bit outside the current mask returns `-EPERM`, and a denied
call returns `-EPERM` before dispatch. `capget(buffer)` (63) copies the
caller's capability bitmap and returns `-EFAULT` for a null or unmapped
pointer. Each call increments its counter in the syscall statistics.
The two-word mask covers 0–63. Once a filter is installed, calls numbered 64
and above fail closed because they are outside the mask; with no filter active
they dispatch normally. Numbers above `UAPI_SYSCALL_MAX` (85) return `-ENOSYS`.

`chroot(path)` (64) requires `UAPI_CAP_SYS_CHROOT`. It rejects a null path with
`-EFAULT`, a relative path with `-EINVAL`, and a non-directory with
`-ENOTDIR`; on success it resolves the directory below the caller's current
anchor, takes a dentry reference, swaps it into the process, and releases the
previous anchor. `container_rootfs(id, image, size)` (65) is callable by the
container owner or by a caller with `UAPI_CAP_SYS_ADMIN` in the initial user
namespace. The core rejects a null image or zero size with `-EINVAL` and an
image above `UAPI_CONTAINER_ROOTFS_MAX` (65,536 bytes) with `-E2BIG`; the
syscall layer rejects a null or invalid user pointer with `-EFAULT`, zero size
with `-EINVAL`, and an oversized request with `-E2BIG` before copying. An
unknown container returns `-ESRCH`, and a container whose root has already been
seeded returns `-EEXIST`. The image is copied from the checked user-copy path
before the VFS lock is taken, so a user fault cannot occur while the namespace
is locked. Both calls have syscall statistics counters, and their failures are
counted by the container denial counters where applicable.

The container core in `kernel/container.c` owns a fixed eight-object pool of
`struct container` objects protected by one spinlock, with monotonic IDs,
reference counts, a `ready` publication flag, per-container limit values,
current CPU-tick/page/byte/PID accounting, and per-limit hit counters. A
container reference may be held by any number of processes; `container_get()`
and `container_put()` do not search a partially initialized slot, and the last
reference releases the composed namespace proxy and the private tmpfs mount.
Global statistics track creates, destroys, enters, access denials, and each
quota class.

Creation composes a fresh user namespace with inside uid/gid 0 mapped to the
creator's credentials, a UTS
namespace with the container name as hostname, a PID namespace with an optional
per-container `pid_max` cap (0 means unlimited, maximum 16), a mount namespace
whose root is a new
tmpfs superblock with no host mounts, a network namespace with a private
loopback, and an IPC namespace. The six namespaces come from the existing
static namespace pools. `..` resolution clamps at the container root, so host
paths cannot be reached by traversal.

M17 adds `struct vfs_dentry *fs_root` to `struct user_process`. `fork`
increments the dentry reference and copies the pointer, so parent and child
share the same anchor; `chroot` replaces it; process teardown releases it.
Entering a different container clears any inherited root, while re-entering the
same container is idempotent and retains it. The anchor is process state, not
part of the mount namespace, so it does not affect another process that shares
the namespace. The container's own tmpfs root remains the namespace root; a
chroot can only narrow the view below it. Container destruction drops the
namespace and its mounts, but a process still attached keeps its container
reference until exit.

Limits are CPU ticks, resident 4 KiB user pages, regular-file I/O bytes, and
attached PIDs; a zero field means unlimited. The 100 Hz scheduler tick charges
the running task's container
and terminates the task at IRQ exit when the CPU quota is exhausted, with
`UAPI_CONTAINER_EXIT_CPU` (137) as the recorded status. Page faults and COW
clones charge one page; unmap, teardown, and reclaim uncharge. `read`/`write`
on regular files charge the byte counts and return `-EDQUOT` when the I/O quota
would be exceeded. Attachment enforces the PID cap, and each attached process
holds one container reference until it exits.

Capabilities are one 64-bit bitmap. The full set is `UAPI_CAP_ALL`; the default
container set is `UAPI_CAP_CONTAINER_DEFAULT`, which omits
`UAPI_CAP_SYS_MODULE`, `UAPI_CAP_SYS_RAWIO`,
`UAPI_CAP_SYS_PTRACE`, `UAPI_CAP_SYS_BOOT`, `UAPI_CAP_SYS_TRACE`,
`UAPI_CAP_SYS_TIME`, and `UAPI_CAP_SYS_TTY_CONFIG`; the
kernel context holds every bit.
`container_capable()` checks the current process bitmap when attached and
grants the kernel context full access. All mounts require
`UAPI_CAP_SYS_ADMIN` in the caller's namespace; `tmpfs`, bind, and overlay
mounts are therefore available to a container that holds that capability in its
own namespace, while a block-backed `kfs` mount additionally requires the
initial user namespace plus `UAPI_CAP_SYS_RAWIO`. `chroot` requires
`UAPI_CAP_SYS_CHROOT`, and container rootfs seeding requires the container
owner or initial-namespace `UAPI_CAP_SYS_ADMIN`. The seccomp mask is two words stored per
process (the low 32 bits of each 64-bit word cover syscalls 0–31 and 32–63),
starts all ones, and can only be narrowed. Mask bits use syscall
number 0–31 for word 0 and 32–63 for word 1; numbers at or above 64 are
outside the mask, so when a filter is active every call numbered 64 and above
fails closed, and with no filter installed they dispatch normally. Numbers
above `UAPI_SYSCALL_MAX` (85) follow the normal `-ENOSYS` path.

### Userland module and static arena

The userland is a separate build, not part of the kernel. `user/` contains
`entry.asm` (process entry, aligned stack handoff), `start.c` (calls
`user_main` and then `user_exit`), `init.c` (the M5 ring-3 checks),
`m6test.c` (the M6 VM/fork/file checks), `m7test.c` (the M7 VFS/filesystem
checks), `m11test.c` (the M11 socket checks), `m13test.c` (the M13
namespace/IPC checks), `m14test.c` (the M14 EEVDF scheduler checks),
`m15test.c` (the M15 tracing checks), `m16test.c` (the M16 container checks),
`m17test.c` (the M17 filesystem-view checks), `m20test.c` (the M20–M24
audit/lockdown, audit-sync, audit-stream, and canary-overflow checks),
`m29test.c` (the M29 CET/shadow-stack workload), `m30test.c` (the M30 syscall
and IRQ rotation workloads), `m38test.c` (the M38 privileged-read probe),
`specprobe.c` (the M41 Spectre/exploit-regression probe), `attestprobe.c` (the
M44 nonce-quote and event-log probe), `revocationctl.c` (the M45 revocation
tool), `exectest.c` (M47 `execve` scenarios), `sigtest.c` (M48 signal
scenarios), `threadtest.c` (M49 thread/futex scenarios), `mounttest.c` (M50
bind/overlay/whiteout scenarios), `perfprobe.c` (the M54 user-mode performance
probe), and `fuzz.c` (the M53 in-image syscall fuzzer, built only with
`FUZZ=1`). It also contains `initramfs/` (the staged `/etc/motd`,
`/bin/hello`, and `/mnt`), `user/include/userlib.h` (inline syscall wrappers),
`user/include/app.h`, `user/include/attest_probe.h`, `user.lds`, and its own
`Makefile`.
The ordinary build produces 21 programs (22 with `FUZZ=1`); each links at
`0x400000` with its own `_start`. Shared ABI headers live in `uapi/`: userland
includes `syscall.h`, `trace.h`, `spec.h`, `specprobe.h`, `attest.h`,
`revocation.h`, and `fuzz.h`, while modules include only `kmod.h`.

The top-level build produces `build/<kind>/user/<name>.elf` for each program,
plus `build/<kind>/initramfs.cpio` from `tools/make-initramfs.sh`. The archive
stages `/bin/hello`, `/etc/motd`, and `/mnt`; executable fixtures (`exectest`
and the `exectarget`, `execmutable`, `execnoexec`, `execbad`, `execwx`, and
`/mnt/exectarget` variants); `/bin/sigtest`, `/bin/threadtest`,
`/bin/mounttest`, `/bin/perfprobe`, `/bin/m29test`, `/bin/m30test`,
`/bin/m38test`, `/bin/specprobe`, `/bin/attestprobe`, and
`/bin/revocationctl`; the signed `/bin/m31module`, `/bin/m36module`, and
`/bin/m45module` fixtures plus `/etc/revocations.bundle`; and, with `FUZZ=1`
only, `/bin/fuzz` and `/etc/fuzz/corpus`. It also builds each source in
`modules/` into a `build/<kind>/modules/*.elf` ET_REL object (the five M12
boot modules plus the M31/M36/M45 initramfs fixtures).
`tools/make-iso.sh` installs the ten Limine user modules as `/boot/init.elf`,
`/boot/m6test.elf`, `/boot/m7test.elf`, `/boot/m11test.elf`,
`/boot/m13test.elf`, `/boot/m14test.elf`, `/boot/m15test.elf`,
`/boot/m16test.elf`, `/boot/m17test.elf`, and `/boot/m20test.elf`, the archive
as `/boot/initramfs.cpio`, and the five M12 modules as
`/boot/m12sample.elf`, `/boot/m12fault.elf`, `/boot/m12undef.elf`,
`/boot/m12badver.elf`, and `/boot/m12fail.elf`. `limine.conf` lists all sixteen
module paths. The kernel command line deliberately stays `m4` because the
frozen M2 `boot.snapshot` test asserts that exact string. The milestone is
identified by the build banner and evidence, not by changing the tested command
line.

`kernel/module.c` requests the Limine module response, limits the list to 16
modules and 128-byte paths, rejects images larger than 16 MiB, and copies each
image into a static 2 MiB arena in `.bss` with 16-byte alignment. The copy
happens before `pmm_reclaim_bootloader()`, because Limine owns the original
pages. The arena is deliberately not heap-backed: module initialization runs
before the frozen M2 heap/slab tests, whose exact accounting would otherwise
change. `module_report()` prints the count and arena use. The boot order is
`module_get(0)` init, `module_get(1)` M6 test, `module_get(2)` M7 test,
`module_get(3)` initramfs, `module_get(4)` M11 test, `module_get(5..9)` the five
M12 ET_REL modules in `limine.conf` order, `module_get(10)` the M13
namespace/IPC test, `module_get(11)` the M14 EEVDF test, `module_get(12)`
the M15 tracing test, `module_get(13)` the M16 container test,
`module_get(14)` the M17 filesystem-view test, and `module_get(15)` the M20
audit/lockdown workload.
`kmod_loader_init()` initializes the separate
loadable-module state, and `kmod_load_boot()` finds the kernel-owned copy by
path. No userland bytes, module bytes, or user/module symbols are compiled into
the kernel image.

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
`[0x400000, 0x7ffff00000 - 16 KiB)`, creates a process root and VMAs, then
loads each PT_LOAD segment eagerly into anonymous VMA-backed pages. The loader
allocates a zeroed managed page per segment page (up to
`USER_PROCESS_MAX_PAGES` = 4096), copies the file-backed prefix, and installs
a user PTE with the segment's RX/RW/NX permissions. Eager image loading keeps
the frozen M5 `elf.load` and `user.init` semantics valid while the stack and
ordinary `mmap` regions use demand paging.

The stack is a 16 KiB anonymous VMA ending at `0x7ffff00000`, writable/NX and
demand-paged on first touch. `user_build_stack_vectors()` writes `argc`, the
`argv` and `envp` pointer arrays, the strings, and the NULL terminators near
the top; the init load uses `argv[0]` from the module path (or `/init` for
direct loads) and no environment. The returned RSP is aligned for the SysV
ABI. `user/start.c` publishes the environment pointer as `char **user_envp`
without changing the existing `user_main(argc, argv)` entry signatures.
Teardown walks the process VMAs, unmaps every present page through the process
root, drops managed-page references, frees the page-table hierarchy, closes
descriptors, and unregisters the process.

M47 adds `user_exec_current()` for atomic image replacement. It validates the
new ELF, reads the file into a heap buffer, and stages a complete new root,
VMA set, image pages, stack vectors, and shadow stack in the live process
slot. `user_exec_snapshot()`/`user_exec_restore()` preserve the old VM state
until every allocation and copy succeeds; a failed exec returns its specific
error and leaves the old stack, descriptors, and address space untouched. On
commit the new thread is published first with `sched_update_user_thread()`,
`O_CLOEXEC` descriptors are closed, the old address space is destroyed, the
per-CPU `user_cr3` and `IA32_PL3_SSP` are updated, and the saved syscall frame
is rewritten to the new entry and RSP. Image bytes are copied into private
pages, so truncating or rewriting the backing file after exec cannot change
the running image.

`execve` accepts only regular `ET_EXEC` files. Directories and special files
return `-EACCES`, a mode with no execute bit is denied even for uid 0,
malformed ELF/W^X/`PT_INTERP`/non-`ET_EXEC` images return `-ENOEXEC`, missing
files return `-ENOENT`, and images beyond the loader's capacity return
`-E2BIG`. `kernel/elf.c` rejects `PT_INTERP` explicitly. The syscall copies at
most 16 argv and 16 env pointers, each string at most 128 bytes including the
NUL; over-limit counts or strings return `-E2BIG`, and bad user pointers
return `-EFAULT`. `execve(path, NULL, NULL)` reaches `_start` with argc=0.
`vfs_permission_mode()` supplies the one-execute-bit check without changing
ordinary uid-0 access.

`paging_create_address_space()` and the lower-level table allocation propagate
`PAGE_USER` through every newly created or shared intermediate table, so U/S is
set at P4D/PUD/PD/PT levels for user leaves while kernel mappings stay
supervisor-only. Each process has its own PML4; the kernel half is shared and
the user half is private. Map/unmap/protect use the root-specific API and the
M4 TLB shootdown. Only the BSP executes user code in this milestone.

### Checked user copies

User pointers are never dereferenced directly by kernel C code.
`user_range_valid()` and `vm_process_range_valid()` reject length truncation,
non-canonical addresses, addresses outside the user window, overflow,
unmapped pages, supervisor-only leaves, huge pages, and non-writable
destinations for writes. They walk every page through the target process's
page tables; a zero-length range is valid.

`copy_from_user()` and `copy_to_user()` resolve the current process's root,
translate each page through the HHDM, and wrap the copy in `stac`/`clac` when
SMAP is active. `vm_copy_from_process()`/`vm_copy_to_process()` perform the
same operation for an explicit process, which is what the loader, fork, and
tests use. A validation failure returns false without faulting, which the
syscall layer translates to `-UAPI_EFAULT`. SMEP and SMAP are enabled by
`cpu_apply_controls()` when the CPU advertises them; the checked-copy path is
what makes SMAP safe. The init program deliberately passes `0xdead00` to
`write` and receives `-EFAULT`, proving the rejection path without a kernel
fault.

### Syscall ABI and entry

`uapi/syscall.h` defines a deliberately non-Linux contract. `rax` carries the
syscall number; arguments 1–6 use `rdi`, `rsi`, `rdx`, `r10`, `r8`, `r9`; the
return value is in `rax`, and negative values are `-UAPI_E*`. The frozen M5
prefix is `write=1`, `exit=2`, `getpid=3`, `yield=4`, `gettid=5`; M6 adds
`mmap=6`, `munmap=7`, `mprotect=8`, `fork=9`, `waitpid=10`,
`memfd_create=11`, `read=12`, `lseek=13`, and `close=14`; M7 adds `open=15`,
`mkdir=16`, `rmdir=17`, `unlink=18`, `rename=19`, `truncate=20`,
`ftruncate=21`, `getdents=22`, `stat=23`, `fstat=24`, `fsync=25`, `chmod=26`,
`mount=27`, and `umount=28`. Later milestones extend the table through
`UAPI_SYSCALL_MAX` = `UAPI_SYS_SET_TID_ADDRESS` (85); the M11–M51 extensions
are listed in [syscall and process integration](modules-and-isolation.md#syscall-and-process-integration).
Zero and numbers above 85 return `-UAPI_ENOSYS`, and the frozen
`UAPI_SYSCALL_M5_MAX` and `UAPI_SYSCALL_M6_MAX` prefixes let older tests assert
their original table boundaries.

`write` accepts stdout (1) and stderr (2), copies through a bounded kernel
buffer, and writes with `console_write`; `exit` records the status and never
returns; `getpid` returns the current pid; `gettid` returns the scheduler
thread id + 1; `yield` calls `sched_yield()`. `mmap`/`munmap`/`mprotect`
validate flags and delegate to the VM layer; `fork` clones the current process;
`waitpid` reaps a direct child; `memfd_create` allocates a page-cache file;
`read`/`write` copy through checked buffers at the descriptor offset; `lseek`
updates that offset; `close` drops the descriptor reference. M7 `open` copies
the path and calls `vfs_open`; `mkdir`, `rmdir`, `unlink`, `rename`, `truncate`,
`chmod`, and `mount`/`umount` copy paths and delegate to the VFS;
`ftruncate`, `getdents`, `fstat`, and `fsync` operate on a descriptor;
`stat` resolves a path. `mount` accepts type `tmpfs` (source ignored), `kfs`
(source is a block-device name such as `ata1`), or `overlay` (M50; source is
ignored and the layer/upper/work options come from argument 5). It requires
`UAPI_CAP_SYS_ADMIN`; block-backed `kfs` also requires the initial user
namespace plus `UAPI_CAP_SYS_RAWIO`. The only accepted flags are `MS_RDONLY`,
`MS_BIND`, and `MS_REC` (`MS_REC` requires `MS_BIND`); unknown types return
`-UAPI_ENODEV`, and `tmpfs`/`kfs` reject `MS_RDONLY`. `umount` passes a
nonzero force flag to the VFS. See
[storage and devices](storage-and-devices.md#bind-mounts-and-overlays) for the
M50 bind and overlay behavior. Every handler uses the checked-copy helpers and
returns `-UAPI_EFAULT`, `-UAPI_EBADF`, `-UAPI_EINVAL`, `-UAPI_ENOMEM`, or
`-UAPI_EAGAIN` as appropriate.

`syscall_init()` registers the syscall CFI targets, programs EFER.SCE, STAR
with the kernel CS/SS selectors, LSTAR with `syscall_entry`, and FMASK to clear
IF, TF, DF, AC, and NT. It reads EFER and LSTAR back and fails initialization if
the values did not stick. `syscall_init_cpu()` programs the same MSRs on the
BSP and on every AP from `ap_main()` in `smp.c`, so user threads can enter the
kernel on any online CPU.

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
MSRs. `user_start_init()` loads module 0 through `user_process_load()`, starts
it with `user_process_start()`, and records pid 1. PIDs are assigned at start
time, not at load time, so the M5 test's load-only process does not consume pid
1. In the recorded self-test run init is scheduler thread 18 and tid 19 (the
scheduler slot plus one); in the release run it is thread 8 and tid 9 because
fewer test threads exist.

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
waits up to 30 seconds and panics unless init exits with status 0, prints the
M54 completion banner (`kernel: M54 boot complete; ...`) summarizing the active
capabilities, and enters the idle loop. The
self-test `user.init` uses the same wait, validates the syscall statistics,
then destroys the process and unmaps its pages. The M6 `user.m6_program` test
launches module 1 as pid 2 on the running scheduler; it forks twice, waits
twice, and exits 0 before the test destroys it. The M7 `user.m7_program` test
launches module 2 as pid 5, exercises the VFS/filesystem calls, and exits 0.
The M11 `user.m11_program` test launches module 4 as pid 6 and exercises the
nine socket calls. The M13 `user.m13_program` test launches module 10 as pid 8
and exercises the namespace and IPC calls. The M14 `user.m14_program` test
launches module 11 as pid 10 and exercises `schedset`/`schedget`. The M15
`user.m15_program` test launches module 12 as pid 12 and exercises the tracing
controls, reads, overwrite path, and fork/exit records. The M16
`user.m16_program` test launches module 13 as pid 14, verifies the container
API, private root, capabilities, seccomp, memory/I/O/PID limits, and the final
CPU-quota termination at status 137. The M17 `user.m17_program` test launches
module 14 as pid 18, verifies rootfs seeding and rooted operations, forks a
child that inherits the chroot anchor, and exits 0. The M20 `user.m20_program`
test launches module 15 as pid 21, verifies the audit snapshot/read window, the
lockdown get/set/downgrade/invalid paths, and a new-user-namespace privilege
denial, and exits 0. The M21 `user.m21_program` test relaunches the same module
as pid 23, requires exit 0, and checks that the audit-sync counter advanced and
that the new-user-namespace `audit_sync` probe advanced the audit-denial
counter. The M22 `user.m22_program` test relaunches it again as pid 25 after
mounting a fresh KFS at `/m22u` and replaying a `LOCKDOWN_SET` record plus an
M22 marker; it requires exit 0, probes `audit_stream` with NULL, index 0, and
`UINT64_MAX` from the parent, and requires `-EPERM` from the
`CLONE_NEWUSER` child while the stream and denial counters advance. M24 adds
no user program; its tests reuse the existing images, `m20test.elf` gains a
deliberate userland canary-overflow child, and the module-canary overflow runs
in the separate module-canary build. M25, M26, M27, and M28 also add no user
program or module artifact; M25 signs the five existing modules and adds only
the SHA-256/RSA/trailer/enforcement/ABI kernel tests, M26 adds the
base/relocation/symbol/module-arena/HHDM/ABI kernel tests, M27 adds the
entry-layout/user-root/isolation/transition/HHDM/ABI kernel tests, and M28
adds the feature/allocator/tagged-CR3/transition/invalidation/ABI kernel
tests. M29 adds no Limine module but installs `m29test.elf` in the initramfs
as `/bin/m29test`; its nine tests cover CET CPUID gating, control/MSR setup,
#CP decode, shadow-stack mapping, fork deep-copy, the software vector-21 exit,
the ring-3 workload, IBT target behavior, and the unchanged ABI. M30 adds no
Limine module and installs `m30test.elf` as `/bin/m30test`; its five tests
cover the safe rotation roundtrip, ring-3 syscall rotation, user-origin IRQ
rotation, thread seed/retire/reseed, and the unchanged ABI. M31 adds no Limine
module; it signs `modules/m31sample.c` separately with
`certs/m31-test-key.json`, installs it as `/bin/m31module` inside the
initramfs, and its six tests cover anchor and key-2 provisioning with every
rejection path, two-key verification, tamper denial, atomic rotation,
permanent revocation with reuse denial, and the unchanged ABI. M32 adds no
Limine module, user program, or initramfs artifact; its six tests cover
CPUID/MSR detection and policy consistency, retpoline thunk shape and call
sites, control-bit writability and restoration, IBPB across a real ring-3
process switch, one buffer-clear decision per ring-3 exit plus the VM-entry
L1D flush, and the unchanged ABI, reusing `/bin/m30test` as the ring-3
workload. The M8, M9,
M10, and M12 tests do
not add a userland program; M12 loads separate ET_REL modules through the
kernel loader instead.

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

1. The first link includes a fixed 256 KiB `.ksymtab` reservation before
   `__kernel_end`.
2. The script reads `nm -n --defined-only` output, keeps defined text/data/BSS
   symbols below `__ksymtab_start`, and emits sorted 16-byte records plus a
   zero terminator as NASM `.ksymtab` data.
3. The second link fills the reservation. Because the reservation size is
   fixed, no code or data address moves.

The recorded M32 self-test table is at link-time `0xaff010`, size `0x40000`;
`__kernel_end` is `0xb3f010`. First-pass and final addresses match
for `__kernel_start`, `__kernel_end`, `__ksymtab_start`, `__ksymtab_end`,
`_start`, and `kmain`. The table stores link-time addresses; `symbols_init()`
computes the runtime bias from the relocated `__kernel_start`, and lookup adds
that bias before returning an address. `symbols_init()` validates ordering,
names, and the terminator; lookup is a binary search. The table holds 2,461
runtime symbols in self-test/panic/canary/module-canary builds and 2,012 in
release builds (4,926/4,028 total `nm` symbols respectively). The
exact M1 link values remain in the M1 evidence record.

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
- The linked self-test ELF has five program headers including `PT_DYNAMIC`,
  no undefined symbols, and only `R_X86_64_RELATIVE` runtime relocations.
