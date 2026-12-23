#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <app.h>
#include <userlib.h>

/*
 * M54 user-mode performance probe.
 *
 * The kernel runs this image as /bin/perfprobe with argv[0] naming the
 * scenario. Each scenario records TSC start/end pairs in a small binary file
 * under the root tmpfs; the kernel validates the samples, converts cycles to
 * nanoseconds with the calibrated TSC frequency, and unlinks the file.
 */

#define M54_PROBE_MAGIC 0x4d353450u
#define M54_PROBE_VERSION 1u
#define M54_PROBE_PATH "/perfprobe.out"

#define M54_MODE_GETPID 1u
#define M54_MODE_FORK 2u
#define M54_MODE_FUTEX 3u

#define M54_GETPID_SAMPLES 32u
#define M54_FORK_SAMPLES 8u
#define M54_FUTEX_SAMPLES 16u
#define M54_MAX_SAMPLES 32u

#define M54_FUTEX_WAIT_NS 500000000ull
#define M54_FUTEX_ATTEMPTS 200u
#define M54_FUTEX_STACK_SIZE (32u * 1024u)

struct m54_probe_header {
    uint32_t magic;
    uint16_t version;
    uint16_t mode;
    uint32_t count;
    uint32_t reserved;
};

struct m54_probe_sample {
    uint64_t start;
    uint64_t end;
};

struct m54_probe_file {
    struct m54_probe_header header;
    struct m54_probe_sample samples[M54_MAX_SAMPLES];
};

static struct m54_probe_file m54_file;
static uint8_t m54_futex_stack[M54_FUTEX_STACK_SIZE] __attribute__((aligned(16)));

static volatile uint32_t m54_futex_word;
static volatile uint32_t m54_futex_ack;
static volatile uint32_t m54_futex_done;
static volatile uint32_t m54_futex_clear;

static int m54_streq(const char *left, const char *right)
{
    if (left == NULL || right == NULL) {
        return 0;
    }
    while (*left != '\0' && *left == *right) {
        left++;
        right++;
    }
    return *left == *right;
}

static uint64_t m54_rdtsc(void)
{
    uint32_t low;
    uint32_t high;

    __asm__ volatile("lfence; rdtsc" : "=a"(low), "=d"(high));
    return ((uint64_t)high << 32) | low;
}

static long m54_write_probe(uint16_t mode, uint32_t count)
{
    long fd;
    long written;
    size_t total = sizeof(struct m54_probe_header) +
                   (size_t)count * sizeof(struct m54_probe_sample);

    m54_file.header.magic = M54_PROBE_MAGIC;
    m54_file.header.version = M54_PROBE_VERSION;
    m54_file.header.mode = mode;
    m54_file.header.count = count;
    m54_file.header.reserved = 0u;

    fd = user_open(M54_PROBE_PATH,
                   UAPI_O_CREAT | UAPI_O_WRONLY | UAPI_O_TRUNC, 0644);
    if (fd < 0) {
        return 10;
    }
    written = user_write((int)fd, &m54_file, total);
    if (user_close((int)fd) != 0) {
        return 11;
    }
    if (written != (long)total) {
        return 12;
    }
    return 0;
}

static int m54_run_getpid(void)
{
    long first_pid = -1;

    for (uint32_t i = 0u; i < M54_GETPID_SAMPLES; i++) {
        uint64_t start = m54_rdtsc();
        long pid = user_getpid();
        uint64_t end = m54_rdtsc();

        if (pid <= 0) {
            return 20;
        }
        if (i == 0u) {
            first_pid = pid;
        } else if (pid != first_pid) {
            return 21;
        }
        m54_file.samples[i].start = start;
        m54_file.samples[i].end = end;
    }
    return m54_write_probe(M54_MODE_GETPID, M54_GETPID_SAMPLES);
}

static int m54_run_fork(void)
{
    for (uint32_t i = 0u; i < M54_FORK_SAMPLES; i++) {
        uint64_t start = m54_rdtsc();
        long pid = user_fork();
        int status = -1;
        long waited;
        uint64_t end;

        if (pid == 0) {
            user_exit(0);
        }
        if (pid < 0) {
            return 30;
        }
        waited = user_waitpid(pid, &status, 0);
        end = m54_rdtsc();
        if (waited != pid || status != 0) {
            return 31;
        }
        m54_file.samples[i].start = start;
        m54_file.samples[i].end = end;
    }
    return m54_write_probe(M54_MODE_FORK, M54_FORK_SAMPLES);
}

__attribute__((naked, noinline, no_stack_protector, used)) static long
m54_clone_raw(unsigned long flags __attribute__((unused)),
              void *stack_top __attribute__((unused)),
              int *child_tid __attribute__((unused)),
              void *tls __attribute__((unused)),
              void (*entry)(void *) __attribute__((unused)),
              void *argument __attribute__((unused)))
{
    __asm__ volatile(
        "mov %rcx, %r10\n\t"
        "mov $83, %eax\n\t"
        "syscall\n\t"
        "test %rax, %rax\n\t"
        "jz 1f\n\t"
        "ret\n\t"
        "1:\n\t"
        "xor %ebp, %ebp\n\t"
        "mov %r9, %rdi\n\t"
        "call *%r8\n\t"
        "mov %eax, %edi\n\t"
        "mov $2, %eax\n\t"
        "syscall\n\t"
        "ud2\n\t");
}

static long m54_wait_at_least(volatile uint32_t *word, uint32_t expected)
{
    for (uint32_t attempt = 0u; attempt < M54_FUTEX_ATTEMPTS; attempt++) {
        uint32_t value = __atomic_load_n(word, __ATOMIC_ACQUIRE);

        if (value >= expected) {
            return 0;
        }
        (void)user_futex((uint32_t *)(uintptr_t)word, UAPI_FUTEX_WAIT,
                         value, M54_FUTEX_WAIT_NS);
    }
    return -1;
}

static long m54_join_clear(volatile uint32_t *word)
{
    for (uint32_t attempt = 0u; attempt < M54_FUTEX_ATTEMPTS; attempt++) {
        uint32_t value = __atomic_load_n(word, __ATOMIC_ACQUIRE);

        if (value == 0u) {
            return 0;
        }
        (void)user_futex((uint32_t *)(uintptr_t)word, UAPI_FUTEX_WAIT,
                         value, M54_FUTEX_WAIT_NS);
    }
    return -1;
}

static void m54_futex_publish(volatile uint32_t *word, uint32_t value)
{
    __atomic_store_n(word, value, __ATOMIC_RELEASE);
    (void)user_futex((uint32_t *)(uintptr_t)word, UAPI_FUTEX_WAKE, 1u, 0u);
}

static void m54_futex_child(void *argument)
{
    (void)argument;
    for (uint32_t i = 1u; i <= M54_FUTEX_SAMPLES; i++) {
        for (;;) {
            uint32_t value = __atomic_load_n(&m54_futex_word,
                                             __ATOMIC_ACQUIRE);

            if (value >= i) {
                break;
            }
            (void)user_futex((uint32_t *)(uintptr_t)&m54_futex_word,
                             UAPI_FUTEX_WAIT, value, M54_FUTEX_WAIT_NS);
        }
        m54_futex_publish(&m54_futex_ack, i);
    }
    m54_futex_publish(&m54_futex_done, 1u);
    user_exit(0);
}

static int m54_run_futex(void)
{
    long tid;

    m54_futex_word = 0u;
    m54_futex_ack = 0u;
    m54_futex_done = 0u;
    m54_futex_clear = 1u;

    tid = m54_clone_raw(
        UAPI_CLONE_THREAD_REQUIRED | UAPI_CLONE_CHILD_CLEARTID,
        m54_futex_stack + M54_FUTEX_STACK_SIZE,
        (int *)(uintptr_t)&m54_futex_clear, NULL, m54_futex_child, NULL);
    if (tid <= 0) {
        return 40;
    }
    for (uint32_t i = 1u; i <= M54_FUTEX_SAMPLES; i++) {
        uint64_t start = m54_rdtsc();
        uint64_t end;

        m54_futex_publish(&m54_futex_word, i);
        if (m54_wait_at_least(&m54_futex_ack, i) != 0) {
            return 41;
        }
        end = m54_rdtsc();
        m54_file.samples[i - 1u].start = start;
        m54_file.samples[i - 1u].end = end;
    }
    if (m54_wait_at_least(&m54_futex_done, 1u) != 0 ||
        m54_join_clear(&m54_futex_clear) != 0) {
        return 42;
    }
    return m54_write_probe(M54_MODE_FUTEX, M54_FUTEX_SAMPLES);
}

int user_main(long argc, char **argv)
{
    const char *mode;

    if (argc == 0 || argv == NULL || argv[0] == NULL) {
        return 1;
    }
    mode = argv[0];
    if (m54_streq(mode, "perf-getpid")) {
        return m54_run_getpid();
    }
    if (m54_streq(mode, "perf-fork")) {
        return m54_run_fork();
    }
    if (m54_streq(mode, "perf-futex")) {
        return m54_run_futex();
    }
    return 2;
}
