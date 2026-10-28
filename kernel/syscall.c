#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/compiler.h>
#include <kernel/console.h>
#include <kernel/cpu.h>
#include <kernel/gdt.h>
#include <kernel/log.h>
#include <kernel/panic.h>
#include <kernel/sched.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>

#define SYSCALL_FMASK (0x100ull | 0x200ull | 0x400ull | 0x4000ull | 0x40000ull)
#define SYSCALL_WRITE_BUFFER 256u

typedef long (*syscall_handler_t)(uint64_t arg1, uint64_t arg2,
                                  uint64_t arg3, uint64_t arg4,
                                  uint64_t arg5, uint64_t arg6);

struct syscall_entry {
    const char *name;
    syscall_handler_t handler;
};

extern char syscall_entry[];

static struct syscall_stats statistics;

static long syscall_write(uint64_t fd, uint64_t buffer, uint64_t count,
                          uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    uint8_t kernel_buffer[SYSCALL_WRITE_BUFFER];
    uint64_t written = 0;

    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.writes++;

    if (fd != UAPI_STDOUT_FILENO && fd != UAPI_STDERR_FILENO) {
        return -UAPI_EBADF;
    }
    if (count == 0) {
        return 0;
    }
    if (!user_range_valid(buffer, (size_t)count, false)) {
        return -UAPI_EFAULT;
    }

    while (written < count) {
        size_t chunk = (size_t)(count - written);

        if (chunk > sizeof(kernel_buffer)) {
            chunk = sizeof(kernel_buffer);
        }
        if (!copy_from_user(kernel_buffer,
                            (const void *)(uintptr_t)(buffer + written),
                            chunk)) {
            return written != 0 ? (long)written : -UAPI_EFAULT;
        }
        console_write((const char *)kernel_buffer, chunk);
        written += chunk;
    }

    return (long)written;
}

static long syscall_exit(uint64_t status, uint64_t arg2, uint64_t arg3,
                         uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;

    statistics.exits++;
    user_exit_current((int)status);
    KERNEL_UNREACHABLE();
}

static long syscall_getpid(uint64_t arg1, uint64_t arg2, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();

    (void)arg1;
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;

    statistics.getpid++;
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    return process->pid;
}

static long syscall_yield(uint64_t arg1, uint64_t arg2, uint64_t arg3,
                          uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    (void)arg1;
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;

    statistics.yields++;
    sched_yield();
    return 0;
}

static long syscall_gettid(uint64_t arg1, uint64_t arg2, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();

    (void)arg1;
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;

    statistics.gettid++;
    if (process == NULL || process->tid <= 0) {
        return -UAPI_EPERM;
    }
    return process->tid;
}

static const struct syscall_entry syscall_table[UAPI_SYSCALL_MAX + 1u] = {
    [UAPI_SYS_WRITE] = {"write", syscall_write},
    [UAPI_SYS_EXIT] = {"exit", syscall_exit},
    [UAPI_SYS_GETPID] = {"getpid", syscall_getpid},
    [UAPI_SYS_YIELD] = {"yield", syscall_yield},
    [UAPI_SYS_GETTID] = {"gettid", syscall_gettid},
};

static syscall_handler_t syscall_handler(uint64_t number)
{
    if (number > UAPI_SYSCALL_MAX) {
        return NULL;
    }
    return syscall_table[number].handler;
}

static long syscall_invoke_counted(uint64_t number, uint64_t arg1,
                                   uint64_t arg2, uint64_t arg3,
                                   uint64_t arg4, uint64_t arg5,
                                   uint64_t arg6)
{
    syscall_handler_t handler = syscall_handler(number);

    statistics.calls++;
    if (handler == NULL || syscall_table[number].name == NULL) {
        statistics.unknown++;
        return -UAPI_ENOSYS;
    }
    return handler(arg1, arg2, arg3, arg4, arg5, arg6);
}

long syscall_invoke(uint64_t number, uint64_t arg1, uint64_t arg2,
                    uint64_t arg3, uint64_t arg4, uint64_t arg5,
                    uint64_t arg6)
{
    return syscall_invoke_counted(number, arg1, arg2, arg3, arg4, arg5,
                                  arg6);
}

void syscall_dispatch(struct syscall_frame *frame)
{
    if (frame == NULL) {
        kpanic("syscall: dispatch received a NULL frame");
    }

    frame->rax = (uint64_t)syscall_invoke_counted(
        frame->rax, frame->rdi, frame->rsi, frame->rdx, frame->r10, frame->r8,
        frame->r9);
}

bool syscall_init(void)
{
    uint64_t efer = cpu_read_efer();
    uint64_t star = ((uint64_t)GDT_KERNEL_CODE_SELECTOR << 32) |
                    ((uint64_t)GDT_KERNEL_DATA_SELECTOR << 48);

    if ((efer & EFER_SCE) == 0) {
        cpu_write_msr(MSR_EFER, efer | EFER_SCE);
    }
    cpu_write_msr(MSR_IA32_STAR, star);
    cpu_write_msr(MSR_IA32_LSTAR, (uint64_t)(uintptr_t)syscall_entry);
    cpu_write_msr(MSR_IA32_FMASK, SYSCALL_FMASK);

    if ((cpu_read_efer() & EFER_SCE) == 0 ||
        cpu_read_msr(MSR_IA32_LSTAR) != (uint64_t)(uintptr_t)syscall_entry) {
        pr_error("syscall: failed to program the architectural MSRs");
        return false;
    }
    return true;
}

void syscall_report(void)
{
    pr_info("syscall: ABI=%u..%u count=%u entry=0x%llx",
            (unsigned int)UAPI_SYS_WRITE, (unsigned int)UAPI_SYSCALL_MAX,
            (unsigned int)syscall_count(),
            (unsigned long long)(uintptr_t)syscall_entry);
}

uint32_t syscall_count(void)
{
    uint32_t count = 0;

    for (uint32_t number = 0; number <= UAPI_SYSCALL_MAX; number++) {
        if (syscall_handler(number) != NULL) {
            count++;
        }
    }
    return count;
}

bool syscall_is_valid(uint64_t number)
{
    return syscall_handler(number) != NULL;
}

const char *syscall_name(uint64_t number)
{
    if (!syscall_is_valid(number)) {
        return NULL;
    }
    return syscall_table[number].name;
}

const struct syscall_stats *syscall_get_stats(void)
{
    return &statistics;
}
