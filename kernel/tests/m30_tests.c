#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/atomic.h>
#include <kernel/boot.h>
#include <kernel/compiler.h>
#include <kernel/cpu.h>
#include <kernel/io.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m30_tests.h>
#include <kernel/percpu.h>
#include <kernel/sched.h>
#include <kernel/stack_protector.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>

#define M30_SYSCALL_COUNT 8u
#define M30_USER_WAIT_SECONDS 30u
#define M30_THREAD_WAIT_SECONDS 5u
#define M30_IRQ_MINIMUM 2u
#define M30_ROTATION_BITS 0xffu

static struct user_process m30_process;
static uint8_t m30_elf[64u * 1024u];
static volatile bool m30_worker_done;
static volatile uint64_t m30_worker_guard;
static volatile uint64_t m30_worker_sched;
static volatile uint32_t m30_worker_bits;

static struct vfs_cred m30_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static long m30_read_program(void)
{
    struct vfs_file *file = NULL;
    long length;

    if (vfs_open("/bin/m30test", UAPI_O_RDONLY, 0, m30_root_cred(), &file) !=
        0) {
        return -1;
    }
    length = vfs_read(file, 0, m30_elf, sizeof(m30_elf));
    vfs_file_put(file);
    if (length <= 0 || (size_t)length >= sizeof(m30_elf)) {
        return -1;
    }
    return length;
}

static bool m30_load_program(const char *argument0)
{
    const char *error = NULL;
    long length = m30_read_program();

    if (length <= 0) {
        return false;
    }
    memset(&m30_process, 0, sizeof(m30_process));
    if (!user_process_load(&m30_process, m30_elf, (size_t)length, argument0,
                           &error)) {
        pr_error("m30: user load failed: %s",
                 error != NULL ? error : "unknown error");
        return false;
    }
    return true;
}

static uint64_t m30_tsc_frequency(void)
{
    uint64_t frequency = boot_tsc_frequency();

    if (frequency == 0) {
        const struct cpu_info *cpu = cpu_get_info();

        if (cpu != NULL) {
            frequency = cpu->tsc_frequency;
        }
    }
    return frequency;
}

static bool m30_interrupts_were_enabled(void)
{
    return (cpu_read_rflags() & 0x200ull) != 0;
}

static void m30_restore_interrupts(bool enabled)
{
    if (enabled) {
        interrupts_enable();
    } else {
        interrupts_disable();
    }
}

static bool m30_wait_thread(int id)
{
    bool enabled = m30_interrupts_were_enabled();
    uint64_t frequency = m30_tsc_frequency();
    uint64_t deadline;
    bool finished;

    if (frequency == 0) {
        frequency = 1000000000ull;
    }
    deadline = cpu_read_tsc() + frequency * M30_THREAD_WAIT_SECONDS;

    interrupts_enable();
    while (!sched_thread_finished(id)) {
        if (cpu_read_tsc() >= deadline) {
            break;
        }
        cpu_relax();
    }
    finished = sched_thread_finished(id);
    m30_restore_interrupts(enabled);
    return finished;
}

/*
 * This probe has an automatic array so -fstack-protector-strong emits the
 * canary epilogue. It is called while the test has installed a fresh guard;
 * a successful return proves the new value, not the old one, is active.
 */
KERNEL_NOINLINE static uint64_t m30_guard_probe(void)
{
    volatile uint8_t buffer[16];
    uint64_t guard;

    for (uint32_t i = 0; i < sizeof(buffer); i++) {
        buffer[i] = 0xa5u;
    }
    guard = stack_protector_current_guard();
    return guard ^ (uint64_t)(buffer[0] | buffer[15]);
}

/*
 * Rotate and restore from a no-canary frame. The caller keeps its old saved
 * canary on the stack; restoration before return keeps that frame valid.
 */
KERNEL_NOINLINE KERNEL_NO_STACK_PROTECTOR
static uint32_t m30_rotation_roundtrip(void)
{
    struct stack_rotation_stats start;
    struct stack_rotation_stats end;
    uint64_t before;
    uint64_t after;
    uint32_t bits = 0;

    before = stack_protector_current_guard();
    stack_protector_rotation_snapshot(&start);
    after = stack_protector_rotate_current(STACK_ROTATE_TEST);

    if (before != 0u && (before & 0xffu) == 0u) {
        bits |= 1u;
    }
    if (after != before && (after & 0xffu) == 0u) {
        bits |= 2u;
    }
    if (stack_protector_current_guard() == after) {
        bits |= 4u;
    }
    if (sched_current_canary() == after) {
        bits |= 8u;
    }
    if (m30_guard_probe() == (after ^ 0xa5u)) {
        bits |= 16u;
    }

    stack_protector_set_current_guard(before);
    if (stack_protector_current_guard() == before) {
        bits |= 32u;
    }
    if (sched_current_canary() == before) {
        bits |= 64u;
    }

    stack_protector_rotation_snapshot(&end);
    if (end.reasons[STACK_ROTATE_TEST] ==
        start.reasons[STACK_ROTATE_TEST] + 1u) {
        bits |= 128u;
    }
    return bits;
}

static void m30_lifecycle_worker(void *argument)
{
    (void)argument;

    m30_worker_guard = stack_protector_current_guard();
    m30_worker_sched = sched_current_canary();
    m30_worker_bits = m30_rotation_roundtrip();
    atomic_store_release(&m30_worker_done, true);
}

void m30_test_canary_rotate(void)
{
    struct stack_rotation_stats before;
    struct stack_rotation_stats after;
    uint64_t failures = stack_protector_fail_count();
    uint64_t guard = stack_protector_current_guard();
    uint32_t bits;

    stack_protector_rotation_snapshot(&before);
    bits = m30_rotation_roundtrip();
    stack_protector_rotation_snapshot(&after);

    KTEST_ASSERT(bits == M30_ROTATION_BITS);
    KTEST_ASSERT(after.total == before.total + 1u);
    KTEST_ASSERT(after.reasons[STACK_ROTATE_TEST] ==
                 before.reasons[STACK_ROTATE_TEST] + 1u);
    KTEST_ASSERT(stack_protector_fail_count() == failures);
    KTEST_ASSERT(stack_protector_current_guard() == guard);
    KTEST_ASSERT(guard != 0u);
    KTEST_ASSERT((guard & 0xffu) == 0u);

    pr_info("m30: safe rotation probe changed=1 bound=1 restored=1 low-byte=0");
}

void m30_test_canary_user_syscalls(void)
{
    struct stack_rotation_stats before;
    struct stack_rotation_stats after;
    uint64_t failures = stack_protector_fail_count();
    uint64_t entry_delta;
    uint64_t exit_delta;
    uint64_t initial_delta;
    uint64_t canary = 0;

    KTEST_ASSERT(m30_load_program("m30test"));
    stack_protector_rotation_snapshot(&before);
    KTEST_ASSERT(user_process_start(&m30_process));
    KTEST_ASSERT(user_process_wait(&m30_process, M30_USER_WAIT_SECONDS));
    KTEST_ASSERT(m30_process.exit_status == 0);
    KTEST_ASSERT(!m30_process.failed);
    stack_protector_rotation_snapshot(&after);

    entry_delta = after.reasons[STACK_ROTATE_SYSCALL_ENTRY] -
                  before.reasons[STACK_ROTATE_SYSCALL_ENTRY];
    exit_delta = after.reasons[STACK_ROTATE_SYSCALL_EXIT] -
                 before.reasons[STACK_ROTATE_SYSCALL_EXIT];
    initial_delta = after.reasons[STACK_ROTATE_INITIAL_ENTRY] -
                    before.reasons[STACK_ROTATE_INITIAL_ENTRY];

    KTEST_ASSERT(entry_delta == M30_SYSCALL_COUNT + 1u);
    KTEST_ASSERT(exit_delta == M30_SYSCALL_COUNT);
    KTEST_ASSERT(initial_delta == 1u);
    KTEST_ASSERT(stack_protector_fail_count() == failures);
    KTEST_ASSERT(sched_thread_canary(m30_process.thread_id, &canary));
    KTEST_ASSERT(canary != 0u);
    KTEST_ASSERT((canary & 0xffu) == 0u);

    pr_info("m30: ring-3 syscall rotation entries=%llu exits=%llu initial=%llu status=%d",
            (unsigned long long)entry_delta,
            (unsigned long long)exit_delta,
            (unsigned long long)initial_delta, m30_process.exit_status);

    user_process_destroy(&m30_process);
}

void m30_test_canary_user_irq(void)
{
    struct stack_rotation_stats before;
    struct stack_rotation_stats after;
    uint64_t failures = stack_protector_fail_count();
    uint64_t entry_delta;
    uint64_t exit_delta;

    KTEST_ASSERT(m30_load_program("m30test-irq"));
    stack_protector_rotation_snapshot(&before);
    KTEST_ASSERT(user_process_start(&m30_process));
    KTEST_ASSERT(user_process_wait(&m30_process, M30_USER_WAIT_SECONDS));
    KTEST_ASSERT(m30_process.exit_status == 0);
    KTEST_ASSERT(!m30_process.failed);
    stack_protector_rotation_snapshot(&after);

    entry_delta = after.reasons[STACK_ROTATE_IRQ_ENTRY] -
                  before.reasons[STACK_ROTATE_IRQ_ENTRY];
    exit_delta = after.reasons[STACK_ROTATE_IRQ_EXIT] -
                 before.reasons[STACK_ROTATE_IRQ_EXIT];

    KTEST_ASSERT(entry_delta >= M30_IRQ_MINIMUM);
    KTEST_ASSERT(exit_delta == entry_delta);
    KTEST_ASSERT(stack_protector_fail_count() == failures);

    pr_info("m30: ring-3 IRQ rotation entries=%llu exits=%llu status=%d",
            (unsigned long long)entry_delta,
            (unsigned long long)exit_delta, m30_process.exit_status);

    user_process_destroy(&m30_process);
}

void m30_test_canary_thread_lifecycle(void)
{
    struct stack_rotation_stats before;
    struct stack_rotation_stats after;
    uint64_t first_guard = 0;
    uint64_t second_guard = 0;
    uint64_t slot_guard = 0;
    uint64_t first_seeds;
    uint64_t second_seeds;
    uint32_t cpu = percpu_index();
    int first;
    int second;

    m30_worker_done = false;
    m30_worker_guard = 0;
    m30_worker_sched = 0;
    m30_worker_bits = 0;

    stack_protector_rotation_snapshot(&before);
    first = sched_create("m30-lifecycle-a", m30_lifecycle_worker, NULL, cpu);
    KTEST_ASSERT(first >= 0);
    KTEST_ASSERT(m30_wait_thread(first));
    KTEST_ASSERT(atomic_load_acquire(&m30_worker_done));
    stack_protector_rotation_snapshot(&after);
    first_seeds = after.seeds - before.seeds;

    first_guard = m30_worker_guard;
    KTEST_ASSERT(first_seeds == 1u);
    KTEST_ASSERT(first_guard != 0u);
    KTEST_ASSERT((first_guard & 0xffu) == 0u);
    KTEST_ASSERT(m30_worker_sched == first_guard);
    KTEST_ASSERT(m30_worker_bits == M30_ROTATION_BITS);
    KTEST_ASSERT(sched_thread_canary(first, &slot_guard));
    KTEST_ASSERT(slot_guard == first_guard);

    stack_protector_rotation_snapshot(&before);
    sched_release_thread(first);
    stack_protector_rotation_snapshot(&after);
    KTEST_ASSERT(after.retires == before.retires + 1u);
    KTEST_ASSERT(!sched_thread_canary(first, &slot_guard));

    m30_worker_done = false;
    m30_worker_guard = 0;
    m30_worker_sched = 0;
    m30_worker_bits = 0;

    stack_protector_rotation_snapshot(&before);
    second = sched_create("m30-lifecycle-b", m30_lifecycle_worker, NULL, cpu);
    KTEST_ASSERT(second >= 0);
    KTEST_ASSERT(m30_wait_thread(second));
    KTEST_ASSERT(atomic_load_acquire(&m30_worker_done));
    stack_protector_rotation_snapshot(&after);
    second_seeds = after.seeds - before.seeds;

    second_guard = m30_worker_guard;
    KTEST_ASSERT(second_seeds == 1u);
    KTEST_ASSERT(second_guard != 0u);
    KTEST_ASSERT((second_guard & 0xffu) == 0u);
    KTEST_ASSERT(second_guard != first_guard);
    KTEST_ASSERT(m30_worker_sched == second_guard);
    KTEST_ASSERT(m30_worker_bits == M30_ROTATION_BITS);

    stack_protector_rotation_snapshot(&before);
    sched_release_thread(second);
    stack_protector_rotation_snapshot(&after);
    KTEST_ASSERT(after.retires == before.retires + 1u);

    pr_info("m30: thread canary lifecycle seeds=2 retires=2 distinct=1");
}

void m30_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M44_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M30_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M29_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(STACK_ROTATE_REASON_COUNT == 7);

    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0);
    }
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_AUDIT_STREAM),
                        "audit_stream") == 0);

    pr_info("m30: syscall table unchanged count=%u abi=%u rotation_reasons=%u",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX,
            (unsigned int)STACK_ROTATE_REASON_COUNT);
}
