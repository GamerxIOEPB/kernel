#include <app.h>
#include <userlib.h>

/*
 * M29 user CET shadow-stack workload.
 *
 * The program first proves that normal call/ret traffic and fork work with a
 * hardware-maintained shadow stack. The final step deliberately mismatches
 * the normal return address and the shadow-stack copy:
 *
 *   - CET-SS active: the ret raises #CP (vector 21) and the kernel terminates
 *     this process with status 128 + 21 = 149.
 *   - No CET-SS: the forged return address enters m29_fallback(), which exits
 *     with status 42 so the kernel test can prove the probe really executes
 *     the mismatched return when the hardware check is absent.
 */

#define M29_RECURSION_DEPTH 24u
#define M29_FORK_DEPTH 8u
#define M29_FALLBACK_STATUS 42

/*
 * Keep one writable datum so the user linker script emits both PT_LOAD
 * segments. The kernel ELF loader rejects zero-sized PT_LOAD entries, and a
 * program with no .data/.bss would otherwise produce an empty RW segment.
 */
static volatile uint64_t m29_data_marker = 0x4d323954455354ull;

/* 1 (base case) + 1 + ... + 24. */
#define M29_RECURSION_SUM 301u
/* 1 (base case) + 1 + ... + 8. */
#define M29_FORK_SUM 37u

/* This symbol is named only by the inline assembly in m29_ret_mismatch(). */
static void m29_fallback(void) __attribute__((noreturn, used));

static void m29_fallback(void)
{
    user_exit(M29_FALLBACK_STATUS);
}

/* Referenced only from the inline assembly below, not from C. */
static void m29_ret_mismatch(void) __attribute__((naked, noreturn, noinline));

static void m29_ret_mismatch(void)
{
    __asm__ volatile(
        "lea m29_fallback(%rip), %rax\n\t"
        "movq %rax, (%rsp)\n\t"
        "ret\n\t");
}

static __attribute__((noinline)) uint64_t m29_recurse(uint64_t depth)
{
    volatile uint64_t frame[4];
    uint64_t inner;

    frame[0] = depth;
    frame[1] = depth ^ 0x5a5a5a5a5a5a5a5aull;
    frame[2] = ~depth;
    frame[3] = depth + 7u;

    if (depth == 0) {
        return 1;
    }

    inner = m29_recurse(depth - 1u);

    /*
     * Read every volatile slot back after the nested call. With CET-SS the
     * call/ret pair must update both stacks consistently; a corrupted shadow
     * stack would fault here instead of silently returning.
     */
    return inner + frame[0] + (frame[1] ^ (depth ^ 0x5a5a5a5a5a5a5a5aull)) +
           (frame[2] ^ ~depth) + (frame[3] - (depth + 7u));
}

/*
 * Overwrite the normal-stack return address with m29_fallback and return.
 * The shadow stack still holds the real caller address, so CET-SS reports a
 * near-ret control-protection fault. Without CET-SS the CPU follows the
 * forged address.
 */

static int m29_streq(const char *a, const char *b)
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

/*
 * Software vector-21 probe. The kernel test temporarily installs a CPL3
 * vector-21 gate whose stub supplies a synthetic #CP error code, then runs
 * this program with the "m29test-int21" argument. This exercises the real
 * user-exception termination path and its 128+vector exit convention without
 * requiring CET hardware.
 */
static void m29_raise_control_protection(void)
{
    __asm__ volatile("int $21");
    user_exit(57);
}

int user_main(long argc, char **argv)
{
    uint64_t value;
    int pid;
    int status = -1;

    if (argc > 0 && m29_streq(argv[0], "m29test-int21")) {
        m29_raise_control_protection();
    }

    if (m29_data_marker == 0) {
        return 49;
    }

    value = m29_recurse(M29_RECURSION_DEPTH);
    if (value != M29_RECURSION_SUM) {
        return 50;
    }

    pid = user_fork();
    if (pid < 0) {
        return 51;
    }
    if (pid == 0) {
        if (m29_recurse(M29_FORK_DEPTH) != M29_FORK_SUM) {
            user_exit(52);
        }
        user_exit(0);
    }

    if (user_waitpid(pid, &status, 0) < 0) {
        return 53;
    }
    if (status != 0) {
        return 54;
    }

    value = m29_recurse(M29_RECURSION_DEPTH);
    if (value != M29_RECURSION_SUM) {
        return 55;
    }

    m29_ret_mismatch();

    return 56;
}
