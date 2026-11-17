#include <app.h>
#include <userlib.h>

/*
 * M38 privileged-read probe.
 *
 * The kernel loads this program and waits for a deliberate fault. Reading a
 * supervisor/kernel address from CPL3 must raise a page fault (vector 14),
 * which the kernel turns into exit status 128 + 14 = 142. Reaching the second
 * write means the user address space exposed kernel memory, so the program
 * exits with a distinct failure status instead.
 */

#define M38_KERNEL_PROBE 0xffffffff80000000ull
#define M38_LEAKED_STATUS 64

/*
 * Keep one writable datum so the user linker script emits both PT_LOAD
 * segments. The kernel ELF loader rejects zero-sized PT_LOAD entries.
 */
static volatile uint64_t m38_data_marker = 0x4d333854455354ull;

int user_main(long argc, char **argv)
{
    static const char start[] = "m38test: probing supervisor address\n";
    static const char leaked[] = "m38test: supervisor read succeeded\n";
    volatile uint64_t value;

    (void)argc;
    (void)argv;
    if (m38_data_marker == 0u) {
        return 63;
    }

    (void)user_write(1, start, sizeof(start) - 1u);
    value = *(volatile const uint64_t *)(uintptr_t)M38_KERNEL_PROBE;
    (void)value;

    (void)user_write(1, leaked, sizeof(leaked) - 1u);
    return M38_LEAKED_STATUS;
}
