#include <app.h>
#include <userlib.h>

/*
 * M30 canary-rotation workload.
 *
 * "m30test" makes a fixed number of getpid syscalls so the kernel test can
 * account each ring-3 entry and exit rotation exactly. "m30test-irq" spends
 * enough time in user mode without syscalls for timer interrupts to cross the
 * user boundary, exercising the interrupt-entry/exit rotation points.
 */

#define M30_SYSCALL_COUNT 8u
#define M30_IRQ_SPIN 60000000ull

/*
 * Keep one writable datum so the user linker script emits both PT_LOAD
 * segments. The kernel ELF loader rejects zero-sized PT_LOAD entries.
 */
static volatile uint64_t m30_data_marker = 0x4d333054455354ull;

static int m30_streq(const char *a, const char *b)
{
    if (a == NULL || b == NULL) {
        return 0;
    }
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static int m30_syscall_workload(void)
{
    for (uint32_t i = 0; i < M30_SYSCALL_COUNT; i++) {
        long pid = user_getpid();

        if (pid <= 0) {
            return 60 + (int)i;
        }
    }
    return 0;
}

static int m30_irq_workload(void)
{
    volatile uint64_t accumulator = 0;

    for (uint64_t i = 0; i < M30_IRQ_SPIN; i++) {
        accumulator += i ^ (i << 1);
    }

    /* The volatile accumulator is deliberately not part of the result. */
    return accumulator == 0x5a5a5a5a5a5a5a5aull ? 61 : 0;
}

int user_main(long argc, char **argv)
{
    if (m30_data_marker == 0) {
        return 62;
    }

    if (argc > 0 && m30_streq(argv[0], "m30test-irq")) {
        return m30_irq_workload();
    }
    return m30_syscall_workload();
}
