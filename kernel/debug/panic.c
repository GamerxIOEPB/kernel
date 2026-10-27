#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/build_info.h>
#include <kernel/config.h>
#include <kernel/console.h>
#include <kernel/cpu.h>
#include <kernel/exceptions.h>
#include <kernel/io.h>
#include <kernel/panic.h>
#include <kernel/printf.h>
#include <kernel/qemu.h>
#include <kernel/serial.h>
#include <kernel/string.h>
#include <kernel/unwind.h>

static volatile bool panic_active;

bool panic_in_progress(void)
{
    return panic_active;
}

static void panic_write(const char *text)
{
    console_write_string(text);
}

static void panic_printf(const char *format, ...)
{
    char buffer[1024];
    va_list arguments;

    va_start(arguments, format);
    kvsnprintf(buffer, sizeof(buffer), format, arguments);
    va_end(arguments);
    console_write(buffer, strlen(buffer));
}

static void panic_begin(const char *reason)
{
    panic_active = true;
    interrupts_disable();
    serial_init();

    panic_write("\n*** KERNEL PANIC ***\n");
    panic_printf("build: %s (%s)\n", kernel_build_id(), kernel_build_date());
    panic_printf("reason: %s\n", reason);
}

static KERNEL_NORETURN void panic_finish(void)
{
    panic_write("*** SYSTEM HALTED ***\n");

#if CONFIG_SELFTEST
    qemu_debug_exit(QEMU_EXIT_FAIL);
#endif

    for (;;) {
        halt();
    }
}

static void panic_trace_current(void)
{
    uint64_t frame_pointer;

    __asm__ volatile("mov %%rbp, %0" : "=r"(frame_pointer));
    unwind_print(frame_pointer, 0, "current stack");
}

KERNEL_NORETURN void kpanic(const char *format, ...)
{
    char message[1024];
    va_list arguments;

    if (panic_active) {
        panic_write("*** NESTED KERNEL PANIC ***\n");
        panic_finish();
    }

    panic_begin("kernel panic");

    va_start(arguments, format);
    kvsnprintf(message, sizeof(message), format, arguments);
    va_end(arguments);
    panic_printf("detail: %s\n", message);

    panic_trace_current();
    panic_finish();
}

KERNEL_NORETURN void kpanic_exception(const struct exception_frame *frame,
                                      const char *reason)
{
    if (panic_active) {
        panic_write("*** NESTED EXCEPTION PANIC ***\n");
        panic_finish();
    }

    panic_begin(reason);

    if (frame == NULL) {
        panic_write("exception frame: unavailable\n");
        panic_trace_current();
        panic_finish();
    }

    panic_printf("[EXC] fatal vector=%llu (%s) error=0x%llx rip=0x%llx\n",
                 (unsigned long long)frame->vector,
                 exception_name(frame->vector),
                 (unsigned long long)frame->error_code,
                 (unsigned long long)frame->rip);
    panic_printf("state: cs=0x%llx rflags=0x%llx rsp=0x%llx ss=0x%llx\n",
                 (unsigned long long)frame->cs,
                 (unsigned long long)frame->rflags,
                 (unsigned long long)frame->rsp,
                 (unsigned long long)frame->ss);
    panic_printf("fault: cr2=0x%llx cr3=0x%llx cr0=0x%llx cr4=0x%llx efer=0x%llx\n",
                 (unsigned long long)cpu_read_cr2(),
                 (unsigned long long)cpu_read_cr3(),
                 (unsigned long long)cpu_read_cr0(),
                 (unsigned long long)cpu_read_cr4(),
                 (unsigned long long)cpu_read_efer());

    if (frame->vector == EXC_PAGE_FAULT) {
        char flags[256];
        page_fault_format(frame->error_code, flags, sizeof(flags));
        panic_printf("page-fault flags: %s\n", flags);
    }

    panic_printf("registers: rax=0x%llx rbx=0x%llx rcx=0x%llx rdx=0x%llx\n",
                 (unsigned long long)frame->rax,
                 (unsigned long long)frame->rbx,
                 (unsigned long long)frame->rcx,
                 (unsigned long long)frame->rdx);
    panic_printf("registers: rsi=0x%llx rdi=0x%llx rbp=0x%llx\n",
                 (unsigned long long)frame->rsi,
                 (unsigned long long)frame->rdi,
                 (unsigned long long)frame->rbp);
    panic_printf("registers: r8=0x%llx r9=0x%llx r10=0x%llx r11=0x%llx\n",
                 (unsigned long long)frame->r8,
                 (unsigned long long)frame->r9,
                 (unsigned long long)frame->r10,
                 (unsigned long long)frame->r11);
    panic_printf("registers: r12=0x%llx r13=0x%llx r14=0x%llx r15=0x%llx\n",
                 (unsigned long long)frame->r12,
                 (unsigned long long)frame->r13,
                 (unsigned long long)frame->r14,
                 (unsigned long long)frame->r15);

    unwind_print(frame->rbp, frame->rip, "exception stack");
    panic_finish();
}
