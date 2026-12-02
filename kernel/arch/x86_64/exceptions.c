#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/apic.h>
#include <kernel/cet.h>
#include <kernel/compiler.h>
#include <kernel/config.h>
#include <kernel/console.h>
#include <kernel/cpu.h>
#include <kernel/exceptions.h>
#include <kernel/io.h>
#include <kernel/irq.h>
#include <kernel/log.h>
#include <kernel/module_loader.h>
#include <kernel/panic.h>
#include <kernel/percpu.h>
#include <kernel/printf.h>
#include <kernel/qemu.h>
#include <kernel/sched.h>
#include <kernel/signal.h>
#include <kernel/string.h>
#include <kernel/user.h>
#include <kernel/vm.h>

struct exception_probe {
    bool armed;
    uint64_t expected_vector;
    struct exception_record *record;
};

_Static_assert(sizeof(struct exception_frame) == 22 * sizeof(uint64_t),
               "exception_frame must match the assembly push order");
_Static_assert(offsetof(struct exception_frame, vector) == 15 * sizeof(uint64_t),
               "vector must follow the fifteen saved GPRs");
_Static_assert(offsetof(struct exception_frame, rip) == 17 * sizeof(uint64_t),
               "rip must follow vector and error code");

static struct exception_probe active_probe;

static const char *const exception_names[32] = {
    "divide error",
    "debug",
    "NMI",
    "breakpoint",
    "overflow",
    "bound range",
    "invalid opcode",
    "device not available",
    "double fault",
    "coprocessor segment overrun",
    "invalid TSS",
    "segment not present",
    "stack-segment fault",
    "general protection",
    "page fault",
    "reserved",
    "x87 floating-point",
    "alignment check",
    "machine check",
    "SIMD floating-point",
    "virtualization",
    "control protection",
    "reserved",
    "reserved",
    "reserved",
    "reserved",
    "reserved",
    "reserved",
    "hypervisor injection",
    "VMM communication",
    "security",
    "reserved",
};

const char *exception_name(uint64_t vector)
{
    if (vector < 32) {
        return exception_names[vector];
    }

    return "external or reserved interrupt";
}

bool exception_has_error_code(uint64_t vector)
{
    switch (vector) {
    case 8:
    case 10:
    case 11:
    case 12:
    case 13:
    case 14:
    case 17:
    case 21:
    case 29:
    case 30:
        return true;
    default:
        return false;
    }
}

bool page_fault_decode(uint64_t error_code, struct page_fault_error *decoded)
{
    if (decoded == NULL) {
        return false;
    }

    decoded->raw = error_code;
    decoded->present = (error_code & (1ull << 0)) != 0;
    decoded->write = (error_code & (1ull << 1)) != 0;
    decoded->user = (error_code & (1ull << 2)) != 0;
    decoded->reserved = (error_code & (1ull << 3)) != 0;
    decoded->instruction = (error_code & (1ull << 4)) != 0;
    decoded->protection_key = (error_code & (1ull << 5)) != 0;
    decoded->shadow_stack = (error_code & (1ull << 6)) != 0;
    decoded->sgx = (error_code & (1ull << 7)) != 0;
    return true;
}

void page_fault_format(uint64_t error_code, char *buffer, size_t size)
{
    struct page_fault_error decoded;

    if (buffer == NULL || size == 0) {
        return;
    }

    if (!page_fault_decode(error_code, &decoded)) {
        buffer[0] = '\0';
        return;
    }

    ksnprintf(buffer, size,
              "present=%u write=%u user=%u reserved=%u instruction=%u pk=%u shadow_stack=%u sgx=%u",
              decoded.present ? 1u : 0u, decoded.write ? 1u : 0u,
              decoded.user ? 1u : 0u, decoded.reserved ? 1u : 0u,
              decoded.instruction ? 1u : 0u, decoded.protection_key ? 1u : 0u,
              decoded.shadow_stack ? 1u : 0u, decoded.sgx ? 1u : 0u);
}

static void exception_print(const char *format, ...)
{
    char buffer[512];
    va_list arguments;

    va_start(arguments, format);
    kvsnprintf(buffer, sizeof(buffer), format, arguments);
    va_end(arguments);

    console_write(buffer, strlen(buffer));
}

static void exception_emergency_halt(const struct exception_frame *frame)
{
    interrupts_disable();

    exception_print("\n*** NESTED EXCEPTION / PANIC FAILURE ***\n");
    exception_print("vector=%llu (%s) error=0x%llx rip=0x%llx cr2=0x%llx\n",
                    (unsigned long long)frame->vector,
                    exception_name(frame->vector),
                    (unsigned long long)frame->error_code,
                    (unsigned long long)frame->rip,
                    (unsigned long long)cpu_read_cr2());

#if CONFIG_SELFTEST
    qemu_debug_exit(QEMU_EXIT_FAIL);
#endif

    for (;;) {
        halt();
    }
}

static bool exception_uses_ist(uint64_t vector)
{
    return vector == EXC_DOUBLE_FAULT || vector == EXC_NMI ||
           vector == EXC_MACHINE_CHECK;
}

/*
 * The CPU pushes SS:RSP only when an exception changes privilege or switches
 * to an IST stack. For a ring-0 exception on the current stack, the frame's
 * RSP/SS slots are live caller stack words and must not be overwritten. Keep
 * the hardware frame intact for iretq and fill a reporting copy instead.
 */
static void exception_normalize_frame(const struct exception_frame *frame,
                                      struct exception_frame *normalized)
{
    *normalized = *frame;

    if ((frame->cs & 3u) == 0 && !exception_uses_ist(frame->vector)) {
        normalized->rsp = (uint64_t)(uintptr_t)&frame->rsp;
        normalized->ss = cpu_read_ss();
    }
}

static void exception_probe_report(const struct exception_frame *frame)
{
    exception_print("[EXC] probe vector=%llu (%s) error=0x%llx rip=0x%llx cs=0x%llx rflags=0x%llx\n",
                    (unsigned long long)frame->vector,
                    exception_name(frame->vector),
                    (unsigned long long)frame->error_code,
                    (unsigned long long)frame->rip,
                    (unsigned long long)frame->cs,
                    (unsigned long long)frame->rflags);
    exception_print("[EXC] state rsp=0x%llx ss=0x%llx cr2=0x%llx cr3=0x%llx\n",
                    (unsigned long long)frame->rsp,
                    (unsigned long long)frame->ss,
                    (unsigned long long)cpu_read_cr2(),
                    (unsigned long long)cpu_read_cr3());

    exception_print("[EXC] registers rax=0x%llx rbx=0x%llx rcx=0x%llx rdx=0x%llx rsi=0x%llx rdi=0x%llx rbp=0x%llx r15=0x%llx\n",
                    (unsigned long long)frame->rax,
                    (unsigned long long)frame->rbx,
                    (unsigned long long)frame->rcx,
                    (unsigned long long)frame->rdx,
                    (unsigned long long)frame->rsi,
                    (unsigned long long)frame->rdi,
                    (unsigned long long)frame->rbp,
                    (unsigned long long)frame->r15);

    if (frame->vector == EXC_PAGE_FAULT) {
        char flags[192];
        page_fault_format(frame->error_code, flags, sizeof(flags));
        exception_print("[EXC] page-fault flags=%s\n", flags);
    }
}

void exception_probe_arm(uint64_t expected_vector, struct exception_record *record)
{
    if (active_probe.armed) {
        kpanic("exception probe armed twice");
    }
    if (record == NULL) {
        kpanic("exception probe record is NULL");
    }
    if (expected_vector >= 32) {
        kpanic("exception probe vector %llu is not a CPU exception",
               (unsigned long long)expected_vector);
    }

    memset(record, 0, sizeof(*record));
    active_probe.expected_vector = expected_vector;
    active_probe.record = record;
    active_probe.armed = true;
}

void exception_probe_disarm(void)
{
    active_probe.armed = false;
    active_probe.record = NULL;
}

void exception_dispatch(struct exception_frame *frame)
{
    struct exception_frame normalized;
    struct percpu *cpu = percpu_current_or_bsp();

    if (frame == NULL) {
        kpanic("exception dispatch received a NULL frame");
    }

    exception_normalize_frame(frame, &normalized);

    /*
     * Vectors 32-255 are external interrupts delivered by the Local APIC or
     * I/O APIC. They are handled before the nested-exception check: during a
     * panic, other CPUs keep receiving timer interrupts and must not be
     * mistaken for a panic failure. They also must not schedule.
     */
    if (frame->vector >= 32) {
        if (cpu->exception_depth != 0) {
            exception_emergency_halt(&normalized);
        }
        if (panic_in_progress()) {
            apic_send_eoi();
            return;
        }

        cpu->exception_depth++;
        irq_dispatch(frame);
        cpu->exception_depth--;

        /*
         * Preemption only happens here, never inside a handler. The nesting
         * depth is zero again, so a timer or IPI delivered to whatever thread
         * is selected next cannot be mistaken for a nested exception.
         */
        sched_irq_exit();

        /*
         * M48: asynchronous signals are delivered on the way back to ring 3.
         * When this interrupt preempted user code, the frame is the user
         * context that will be resumed by iretq, so delivery may rewrite it.
         * Interrupts taken in ring 0 are delivered at syscall return instead.
         */
        if ((frame->cs & 3u) != 0 && frame->vector >= 32) {
            (void)user_signal_deliver_async((struct syscall_frame *)frame);
        }
        return;
    }

    if (cpu->exception_depth != 0 || panic_in_progress()) {
        exception_emergency_halt(&normalized);
    }

    /*
     * A fault raised while CPL3 was active belongs to the user process. A
     * page fault is first offered to the VM layer, which can resolve demand,
     * COW, file-backed, and swap faults and return to the faulting
     * instruction. Anything else terminates that process rather than
     * panicking the kernel. This check runs before exception_depth is
     * incremented because the abandoned frame never returns to decrement it;
     * a nonzero depth would turn the next timer interrupt on this CPU into a
     * false nested-exception panic.
     */
    if ((frame->cs & 3u) != 0) {
        if (frame->vector == EXC_CONTROL_PROTECTION) {
            uint64_t user_ssp = 0;

            if (cpu_get_controls()->user_shstk_enabled) {
                user_ssp = cpu_read_msr(MSR_IA32_PL3_SSP);
            }
            cet_record_user_cp(frame->error_code);
            pr_error("cet: user #CP reason=%s error=0x%llx rip=0x%llx ssp=0x%llx",
                     cet_cp_reason(frame->error_code),
                     (unsigned long long)frame->error_code,
                     (unsigned long long)frame->rip,
                     (unsigned long long)user_ssp);
        }
        if (frame->vector == EXC_PAGE_FAULT) {
            struct page_fault_error fault;
            struct user_process *process = user_current_process();
            bool decoded = page_fault_decode(frame->error_code, &fault);

            if (decoded && fault.shadow_stack) {
                cet_record_shadow_stack_fault();
            }
            if (decoded && process != NULL && !fault.reserved &&
                vm_handle_fault(process, cpu_read_cr2(), fault.write,
                                fault.instruction)) {
                return;
            }
        }

        /*
         * M48: offer a synchronous fault to an installed user handler before
         * applying the default terminate action. frame is the hardware frame;
         * normalized is only a reporting copy.
         */
        {
            int signal = user_signal_from_exception(frame->vector);

            if (signal != 0 && user_signal_deliver_fault(frame, signal)) {
                return;
            }
        }
        user_terminate_from_exception(&normalized);
    }

    /*
     * A ring-0 fault raised while the module loader has armed a guarded call
     * belongs to that module. The loader rewrites the frame to resume at a
     * controlled return point, records the fault, and unloads the module
     * instead of panicking the kernel.
     */
    if (kmod_recovery_handle(frame)) {
        return;
    }

    cpu->exception_depth++;

    if (active_probe.armed) {
        if (frame->vector != active_probe.expected_vector) {
            kpanic("exception probe expected vector %llu, received %llu (%s)",
                   (unsigned long long)active_probe.expected_vector,
                   (unsigned long long)frame->vector,
                   exception_name(frame->vector));
        }
        if (frame->vector == EXC_NMI ||
            frame->vector == EXC_DOUBLE_FAULT ||
            frame->vector == EXC_MACHINE_CHECK) {
            kpanic("fatal exception vector %llu cannot be probed",
                   (unsigned long long)frame->vector);
        }
        if (active_probe.record == NULL) {
            kpanic("exception probe lost its record");
        }

        struct exception_record *record = active_probe.record;
        record->valid = true;
        record->vector = normalized.vector;
        record->error_code = normalized.error_code;
        record->rip = normalized.rip;
        record->cs = normalized.cs;
        record->rflags = normalized.rflags;
        record->rsp = normalized.rsp;
        record->ss = normalized.ss;
        record->cr2 = cpu_read_cr2();
        record->cr3 = cpu_read_cr3();
        record->rax = normalized.rax;
        record->rbx = normalized.rbx;
        record->rcx = normalized.rcx;
        record->rdx = normalized.rdx;

        exception_probe_report(&normalized);

        frame->rip = (uint64_t)(uintptr_t)exc_probe_resume;
        cpu->exception_depth--;
        return;
    }

    kpanic_exception(&normalized, "unhandled CPU exception");
}
