#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <app.h>
#include <userlib.h>

/*
 * M49 thread probe.
 *
 * The kernel runs this image as /bin/threadtest with argv[0] naming the
 * scenario. Every scenario returns zero unless its contract fails; the
 * smp-run scenario returns the number of distinct CPUs its workers observed
 * so the kernel test can compare it with the online CPU count.
 *
 * The raw clone trampoline is deliberately small: clone() returns twice with
 * a different stack, so a normal C call frame cannot be reused in the child.
 */

#define M49_MAX_WORKERS 4u
#define M49_STACK_SIZE (32u * 1024u)
#define M49_TLS_SIZE 256u
#define M49_PING_PONG 128u
#define M49_TLB_PHASES 64u
#define M49_TLB_ADDRESS 0x0000005000000000ull
#define M49_TLB_MAGIC 0x4d3439544c420000ull
#define M49_TLS_MAGIC 0x4d3439544c534d31ull
#define M49_WAIT_SLICE_NS 500000000ull
#define M49_WAIT_ATTEMPTS 200u

static uint8_t m49_stacks[M49_MAX_WORKERS][M49_STACK_SIZE]
    __attribute__((aligned(16)));
static uint8_t m49_tls[M49_MAX_WORKERS][M49_TLS_SIZE]
    __attribute__((aligned(16)));

/* thread.clone */
static volatile uint32_t m49_clone_ready;
static volatile uint32_t m49_clone_clear;
static volatile uint32_t m49_clone_second_clear;
static volatile uint32_t m49_clone_second_ready;
static volatile long m49_clone_tid;
static volatile long m49_clone_pid;
static volatile long m49_clone_settid;
static volatile uint64_t m49_clone_tls;
static volatile uintptr_t m49_clone_stack;
static volatile uint64_t m49_clone_arg;

/* thread.shared_vm */
static volatile uint32_t m49_shared_ready;
static volatile uint32_t m49_shared_clear;
static volatile uint64_t m49_shared_global;
static volatile uintptr_t m49_shared_child_stack;
static volatile uint64_t m49_shared_mapping_value;

/* thread.futex */
static volatile uint32_t m49_ping;
static volatile uint32_t m49_pong;
static volatile uint32_t m49_pong_armed;
static volatile uint32_t m49_futex_done;
static volatile uint32_t m49_futex_clear;
static volatile uint32_t m49_futex_second_clear;
static volatile long m49_futex_result;
static volatile uint32_t m49_timeout_word;
static volatile long m49_timeout_result;
static volatile uint32_t m49_futex_sleepers;
static volatile uint32_t m49_cleanup_word;
static volatile uint32_t m49_cleanup_clear;
static volatile uint32_t m49_cleanup_sleepers;

/* thread.exit */
static volatile uint32_t m49_exit_go;
static volatile uint32_t m49_exit_ready;
static volatile uint32_t m49_exit_clear;
static volatile uint32_t m49_exit_second_clear;
static volatile uint64_t m49_exit_value;
static volatile uint32_t m49_image_magic;

/* smp.user_run */
static volatile uint32_t m49_smp_cpu[M49_MAX_WORKERS];
static volatile uint32_t m49_smp_arrived;
static volatile uint32_t m49_smp_go;
static volatile uint32_t m49_smp_done;
static volatile uint32_t m49_smp_clear[M49_MAX_WORKERS];

/* smp.tlb */
static volatile uint32_t m49_tlb_go;
static volatile uint32_t m49_tlb_waiting;
static volatile uint32_t m49_tlb_seen;
static volatile uint32_t m49_tlb_ok;
static volatile uint32_t m49_tlb_clear;

static int m49_streq(const char *left, const char *right)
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

static uint64_t m49_read_fs0(void)
{
    uint64_t value;

    __asm__ volatile("movq %%fs:0, %0" : "=r"(value));
    return value;
}

/*
 * long m49_clone_raw(flags, stack_top, child_tid, tls, entry, argument)
 *
 * The child resumes after the syscall with RSP already switched to stack_top
 * and RAX zero. r8 (entry) and r9 (argument) survive the syscall frame
 * restore, so the child can call the requested function on its new stack and
 * then exit. stack_top is 16-byte aligned; the call makes the entry RSP
 * 8 mod 16 as the SysV ABI requires.
 */
__attribute__((naked, noinline, no_stack_protector, used)) static long
m49_clone_raw(unsigned long flags __attribute__((unused)),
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

static long m49_wait_value(volatile uint32_t *word, uint32_t expected)
{
    for (uint32_t attempt = 0; attempt < M49_WAIT_ATTEMPTS; attempt++) {
        uint32_t value = __atomic_load_n(word, __ATOMIC_ACQUIRE);

        if (value == expected) {
            return 0;
        }
        (void)user_futex((uint32_t *)(uintptr_t)word, UAPI_FUTEX_WAIT, value,
                         M49_WAIT_SLICE_NS);
    }
    return -1;
}

static long m49_wait_nonzero(volatile uint32_t *word)
{
    for (uint32_t attempt = 0; attempt < M49_WAIT_ATTEMPTS; attempt++) {
        uint32_t value = __atomic_load_n(word, __ATOMIC_ACQUIRE);

        if (value != 0u) {
            return 0;
        }
        (void)user_futex((uint32_t *)(uintptr_t)word, UAPI_FUTEX_WAIT, 0u,
                         M49_WAIT_SLICE_NS);
    }
    return -1;
}

static long m49_join_clear(volatile uint32_t *word)
{
    for (uint32_t attempt = 0; attempt < M49_WAIT_ATTEMPTS; attempt++) {
        uint32_t value = __atomic_load_n(word, __ATOMIC_ACQUIRE);

        if (value == 0u) {
            return 0;
        }
        (void)user_futex((uint32_t *)(uintptr_t)word, UAPI_FUTEX_WAIT, value,
                         M49_WAIT_SLICE_NS);
    }
    return -1;
}

static void m49_publish(volatile uint32_t *word, uint32_t value)
{
    __atomic_store_n(word, value, __ATOMIC_RELEASE);
    (void)user_futex((uint32_t *)(uintptr_t)word, UAPI_FUTEX_WAKE,
                     M49_MAX_WORKERS, 0u);
}

static void m49_clone_child(void *argument)
{
    volatile uint64_t local = 0x4d34395443484c44ull;

    (void)argument;
    m49_clone_tid = user_gettid();
    m49_clone_pid = user_getpid();
    m49_clone_stack = (uintptr_t)&local;
    m49_clone_tls = m49_read_fs0();
    m49_clone_settid = user_set_tid_address((int *)(uintptr_t)&m49_clone_clear);
    m49_publish(&m49_clone_ready, 1u);
    user_exit(0);
}

static void m49_clone_second_child(void *argument)
{
    (void)argument;
    m49_clone_arg = (uint64_t)user_gettid();
    m49_publish(&m49_clone_second_ready, 1u);
    user_exit(0);
}

static int m49_test_clone(void)
{
    const long parent_tid = user_gettid();
    const long parent_pid = user_getpid();
    volatile uint64_t parent_local = 0x504152454e544c4full;
    long tid;
    long tid2;

    m49_clone_ready = 0;
    m49_clone_clear = 1;
    m49_clone_second_ready = 0;
    m49_clone_second_clear = 1;
    *(uint64_t *)(uintptr_t)m49_tls[0] = M49_TLS_MAGIC;

    tid = m49_clone_raw(
        UAPI_CLONE_THREAD_REQUIRED | UAPI_CLONE_SETTLS,
        m49_stacks[0] + M49_STACK_SIZE, NULL, m49_tls[0], m49_clone_child,
        NULL);
    if (tid <= 0 || tid == parent_tid) {
        return 10;
    }
    if (m49_wait_nonzero(&m49_clone_ready) != 0) {
        return 11;
    }
    if (m49_clone_tid != tid || m49_clone_pid != parent_pid ||
        m49_clone_settid != tid) {
        return 12;
    }
    if (m49_clone_tls != M49_TLS_MAGIC) {
        return 13;
    }
    if (m49_clone_stack < (uintptr_t)m49_stacks[0] ||
        m49_clone_stack >= (uintptr_t)(m49_stacks[0] + M49_STACK_SIZE)) {
        return 14;
    }
    if ((uintptr_t)&parent_local >= (uintptr_t)m49_stacks[0] &&
        (uintptr_t)&parent_local <
            (uintptr_t)(m49_stacks[0] + M49_STACK_SIZE)) {
        return 15;
    }
    if (m49_join_clear(&m49_clone_clear) != 0) {
        return 16;
    }

    tid2 = m49_clone_raw(
        UAPI_CLONE_THREAD_REQUIRED | UAPI_CLONE_CHILD_CLEARTID,
        m49_stacks[1] + M49_STACK_SIZE,
        (int *)(uintptr_t)&m49_clone_second_clear, NULL,
        m49_clone_second_child, NULL);
    /*
     * The first thread has already exited, so the scheduler may recycle its
     * slot and report the same tid again. Only the parent's live tid must
     * differ; tid reuse after exit is allowed.
     */
    if (tid2 <= 0 || tid2 == parent_tid) {
        return 17;
    }
    if (m49_wait_nonzero(&m49_clone_second_ready) != 0) {
        return 18;
    }
    if (m49_clone_arg != (uint64_t)tid2) {
        return 19;
    }
    if (m49_join_clear(&m49_clone_second_clear) != 0) {
        return 20;
    }
    return 0;
}

static void m49_shared_child(void *argument)
{
    volatile uint64_t local = 0x5348415245445354ull;
    volatile uint64_t *mapping = (volatile uint64_t *)argument;

    m49_shared_child_stack = (uintptr_t)&local;
    m49_shared_global = 0x534841524544474cull;
    mapping[0] = 0x5348415245444d50ull;
    m49_publish(&m49_shared_ready, 1u);
    user_exit(0);
}

static int m49_test_shared_vm(void)
{
    volatile uint64_t local = 0x504152454e545356ull;
    volatile uint64_t *mapping;
    long tid;
    int fd;

    m49_shared_ready = 0;
    m49_shared_clear = 1;
    m49_shared_global = 0;
    m49_shared_mapping_value = 0;
    fd = (int)user_memfd_create("m49shared", 4096u);
    if (fd < 0) {
        return 10;
    }
    mapping = user_mmap(NULL, 4096u, UAPI_PROT_READ | UAPI_PROT_WRITE,
                        UAPI_MAP_SHARED, fd, 0);
    if (mapping == UAPI_MAP_FAILED) {
        user_close(fd);
        return 11;
    }
    mapping[0] = 0x494e495449414c31ull;

    tid = m49_clone_raw(
        UAPI_CLONE_THREAD_REQUIRED | UAPI_CLONE_CHILD_CLEARTID,
        m49_stacks[0] + M49_STACK_SIZE,
        (int *)(uintptr_t)&m49_shared_clear, NULL, m49_shared_child,
        (void *)mapping);
    if (tid <= 0) {
        user_munmap((void *)mapping, 4096u);
        user_close(fd);
        return 12;
    }
    if (m49_wait_nonzero(&m49_shared_ready) != 0 ||
        m49_join_clear(&m49_shared_clear) != 0) {
        user_munmap((void *)mapping, 4096u);
        user_close(fd);
        return 13;
    }
    m49_shared_mapping_value = mapping[0];
    if (m49_shared_mapping_value != 0x5348415245444d50ull ||
        m49_shared_global != 0x534841524544474cull) {
        user_munmap((void *)mapping, 4096u);
        user_close(fd);
        return 14;
    }
    if (m49_shared_child_stack >= (uintptr_t)&local - 4096u &&
        m49_shared_child_stack <= (uintptr_t)&local + 4096u) {
        user_munmap((void *)mapping, 4096u);
        user_close(fd);
        return 15;
    }
    if (local != 0x504152454e545356ull) {
        user_munmap((void *)mapping, 4096u);
        user_close(fd);
        return 16;
    }
    if (user_munmap((void *)mapping, 4096u) != 0 || user_close(fd) != 0) {
        return 17;
    }
    return 0;
}

static void m49_pong_child(void *argument)
{
    (void)argument;
    for (uint32_t i = 1; i <= M49_PING_PONG; i++) {
        for (;;) {
            uint32_t value = __atomic_load_n(&m49_ping, __ATOMIC_ACQUIRE);

            if (value >= i) {
                break;
            }
            (void)user_futex((uint32_t *)(uintptr_t)&m49_ping,
                             UAPI_FUTEX_WAIT, value, M49_WAIT_SLICE_NS);
        }
        /*
         * Reply only after the parent has armed the round. The parent arms
         * immediately before its own futex wait, so this keeps the wake from
         * overtaking the waiter. A reply that still wins the race is safe:
         * the parent rechecks the word and sees the new value.
         */
        for (;;) {
            uint32_t armed =
                __atomic_load_n(&m49_pong_armed, __ATOMIC_ACQUIRE);

            if (armed >= i) {
                break;
            }
            (void)user_futex((uint32_t *)(uintptr_t)&m49_pong_armed,
                             UAPI_FUTEX_WAIT, armed, M49_WAIT_SLICE_NS);
        }
        __atomic_store_n(&m49_pong, i, __ATOMIC_RELEASE);
        (void)user_futex((uint32_t *)(uintptr_t)&m49_pong, UAPI_FUTEX_WAKE,
                         1u, 0u);
    }
    __atomic_store_n(&m49_futex_done, 1u, __ATOMIC_RELEASE);
    (void)user_futex((uint32_t *)(uintptr_t)&m49_futex_done, UAPI_FUTEX_WAKE,
                     1u, 0u);
    user_exit(0);
}

static void m49_timeout_child(void *argument)
{
    (void)argument;
    m49_timeout_result =
        user_futex((uint32_t *)(uintptr_t)&m49_timeout_word, UAPI_FUTEX_WAIT,
                   0u, 20000000ull);
    user_exit(0);
}

static void m49_cleanup_child(void *argument)
{
    (void)argument;
    __atomic_store_n(&m49_cleanup_sleepers, 1u, __ATOMIC_RELEASE);
    (void)user_futex((uint32_t *)(uintptr_t)&m49_cleanup_word, UAPI_FUTEX_WAIT,
                     0u, 0u);
    user_exit(1);
}

static int m49_test_futex(void)
{
    long tid;
    long tid2;
    long tid3;

    m49_ping = 0;
    m49_pong = 0;
    m49_pong_armed = 0;
    m49_futex_done = 0;
    m49_futex_clear = 1;
    m49_futex_second_clear = 1;
    m49_futex_result = 0;
    m49_timeout_word = 0;
    m49_timeout_result = 1;
    m49_futex_sleepers = 0;

    tid = m49_clone_raw(
        UAPI_CLONE_THREAD_REQUIRED | UAPI_CLONE_CHILD_CLEARTID,
        m49_stacks[0] + M49_STACK_SIZE,
        (int *)(uintptr_t)&m49_futex_clear, NULL, m49_pong_child, NULL);
    if (tid <= 0) {
        return 10;
    }
    for (uint32_t i = 1; i <= M49_PING_PONG; i++) {
        __atomic_store_n(&m49_ping, i, __ATOMIC_RELEASE);
        (void)user_futex((uint32_t *)(uintptr_t)&m49_ping, UAPI_FUTEX_WAKE,
                         1u, 0u);
        __atomic_store_n(&m49_pong_armed, i, __ATOMIC_RELEASE);
        (void)user_futex((uint32_t *)(uintptr_t)&m49_pong_armed,
                         UAPI_FUTEX_WAKE, 1u, 0u);
        for (;;) {
            uint32_t value = __atomic_load_n(&m49_pong, __ATOMIC_ACQUIRE);

            if (value >= i) {
                break;
            }
            (void)user_futex((uint32_t *)(uintptr_t)&m49_pong,
                             UAPI_FUTEX_WAIT, value, M49_WAIT_SLICE_NS);
        }
    }
    if (m49_wait_value(&m49_futex_done, 1u) != 0 ||
        m49_join_clear(&m49_futex_clear) != 0) {
        return 11;
    }

    tid2 = m49_clone_raw(
        UAPI_CLONE_THREAD_REQUIRED | UAPI_CLONE_CHILD_CLEARTID,
        m49_stacks[1] + M49_STACK_SIZE,
        (int *)(uintptr_t)&m49_futex_second_clear, NULL, m49_timeout_child,
        NULL);
    if (tid2 <= 0) {
        return 12;
    }
    if (m49_join_clear(&m49_futex_second_clear) != 0) {
        return 13;
    }
    if (m49_timeout_result != -(long)UAPI_ETIMEDOUT) {
        return 14;
    }

    /*
     * A wake with no waiters and a value mismatch are both non-blocking and
     * must leave the word untouched.
     */
    if (user_futex((uint32_t *)(uintptr_t)&m49_timeout_word, UAPI_FUTEX_WAKE,
                   1u, 0u) != 0) {
        return 15;
    }
    if (user_futex((uint32_t *)(uintptr_t)&m49_timeout_word, UAPI_FUTEX_WAIT,
                   7u, 0u) != -(long)UAPI_EAGAIN) {
        return 16;
    }

    /*
     * Leave one waiter asleep and kill the group. The kernel must remove the
     * waiter during group teardown; the kernel-side test checks the global
     * active-waiter count after this image is reaped.
     */
    m49_cleanup_word = 0;
    m49_cleanup_clear = 1;
    m49_cleanup_sleepers = 0;
    tid3 = m49_clone_raw(
        UAPI_CLONE_THREAD_REQUIRED | UAPI_CLONE_CHILD_CLEARTID,
        m49_stacks[2] + M49_STACK_SIZE,
        (int *)(uintptr_t)&m49_cleanup_clear, NULL, m49_cleanup_child, NULL);
    if (tid3 <= 0) {
        return 17;
    }
    if (m49_wait_value(&m49_cleanup_sleepers, 1u) != 0) {
        return 18;
    }
    for (uint32_t i = 0; i < 256u; i++) {
        (void)user_yield();
    }
    (void)user_kill(user_getpid(), UAPI_SIGKILL);
    return 19;
}

static void m49_exit_child(void *argument)
{
    (void)argument;
    m49_publish(&m49_exit_ready, 1u);
    if (m49_wait_value(&m49_exit_go, 1u) != 0) {
        user_exit(2);
    }
    m49_exit_value = 0x4d34394558495456ull;
    user_exit(9);
}

static int m49_test_exit(void)
{
    const volatile uint32_t magic = 0x45584947u;
    const char *const exec_argv[] = {"m49-noop", NULL};
    const char *const exec_envp[] = {NULL};
    long pid = user_getpid();
    long tid = user_gettid();
    long tid_child;
    long fork_result;
    long exec_result;

    m49_exit_go = 0;
    m49_exit_ready = 0;
    m49_exit_clear = 1;
    m49_exit_value = 0;
    m49_image_magic = magic;

    tid_child = m49_clone_raw(
        UAPI_CLONE_THREAD_REQUIRED | UAPI_CLONE_CHILD_CLEARTID,
        m49_stacks[0] + M49_STACK_SIZE,
        (int *)(uintptr_t)&m49_exit_clear, NULL, m49_exit_child, NULL);
    if (tid_child <= 0) {
        return 10;
    }
    if (m49_wait_nonzero(&m49_exit_ready) != 0) {
        return 11;
    }

    fork_result = user_fork();
    if (fork_result != -(long)UAPI_EAGAIN) {
        return 12;
    }
    exec_result = user_execve("/bin/threadtest", exec_argv, exec_envp);
    if (exec_result != -(long)UAPI_EAGAIN) {
        return 13;
    }
    if (m49_image_magic != magic || user_getpid() != pid ||
        user_gettid() != tid) {
        return 14;
    }

    m49_publish(&m49_exit_go, 1u);
    if (m49_join_clear(&m49_exit_clear) != 0) {
        return 15;
    }
    if (m49_exit_value != 0x4d34394558495456ull) {
        return 16;
    }
    user_exit(42);
}

static int m49_test_exit_leader(void)
{
    long tid_child;

    m49_exit_go = 0;
    m49_exit_ready = 0;
    m49_exit_clear = 1;
    m49_exit_value = 0;
    tid_child = m49_clone_raw(
        UAPI_CLONE_THREAD_REQUIRED | UAPI_CLONE_CHILD_CLEARTID,
        m49_stacks[0] + M49_STACK_SIZE,
        (int *)(uintptr_t)&m49_exit_clear, NULL, m49_exit_child, NULL);
    if (tid_child <= 0) {
        return 10;
    }
    if (m49_wait_nonzero(&m49_exit_ready) != 0) {
        return 11;
    }
    m49_publish(&m49_exit_go, 1u);
    /*
     * The leader leaves first. The child completes the group; waitpid must
     * still report the leader's status rather than the child's ignored one.
     */
    user_exit(43);
}

static void m49_smp_worker(void *argument)
{
    uint32_t index = (uint32_t)(uintptr_t)argument;
    struct uapi_sched_info info;

    __atomic_fetch_add(&m49_smp_arrived, 1u, __ATOMIC_RELEASE);
    (void)user_futex((uint32_t *)(uintptr_t)&m49_smp_arrived, UAPI_FUTEX_WAKE,
                     M49_MAX_WORKERS, 0u);
    while (__atomic_load_n(&m49_smp_go, __ATOMIC_ACQUIRE) == 0u) {
        (void)user_futex((uint32_t *)(uintptr_t)&m49_smp_go, UAPI_FUTEX_WAIT,
                         0u, M49_WAIT_SLICE_NS);
    }
    if (user_schedget(&info) == 0) {
        __atomic_store_n(&m49_smp_cpu[index], info.cpu, __ATOMIC_RELEASE);
    }
    __atomic_fetch_add(&m49_smp_done, 1u, __ATOMIC_RELEASE);
    (void)user_futex((uint32_t *)(uintptr_t)&m49_smp_done, UAPI_FUTEX_WAKE,
                     M49_MAX_WORKERS, 0u);
    user_exit(0);
}

static int m49_test_smp_run(void)
{
    const uint32_t workers = 3u;
    uint32_t distinct = 0;
    bool seen[M49_MAX_WORKERS] = {false, false, false, false};

    m49_smp_arrived = 0;
    m49_smp_go = 0;
    m49_smp_done = 0;
    for (uint32_t i = 0; i < workers; i++) {
        long tid;

        m49_smp_clear[i] = 1;
        m49_smp_cpu[i] = UINT32_MAX;
        tid = m49_clone_raw(
            UAPI_CLONE_THREAD_REQUIRED | UAPI_CLONE_CHILD_CLEARTID,
            m49_stacks[i] + M49_STACK_SIZE,
            (int *)(uintptr_t)&m49_smp_clear[i], NULL, m49_smp_worker,
            (void *)(uintptr_t)i);
        if (tid <= 0) {
            return 10;
        }
    }
    if (m49_wait_value(&m49_smp_arrived, workers) != 0) {
        return 11;
    }
    m49_publish(&m49_smp_go, 1u);
    if (m49_wait_value(&m49_smp_done, workers) != 0) {
        return 12;
    }
    for (uint32_t i = 0; i < workers; i++) {
        if (m49_join_clear(&m49_smp_clear[i]) != 0) {
            return 13;
        }
        if (m49_smp_cpu[i] < M49_MAX_WORKERS) {
            if (!seen[m49_smp_cpu[i]]) {
                seen[m49_smp_cpu[i]] = true;
                distinct++;
            }
        }
    }
    if (distinct == 0u) {
        return 14;
    }
    return (int)distinct;
}

static void m49_tlb_worker(void *argument)
{
    (void)argument;
    for (uint32_t phase = 1; phase <= M49_TLB_PHASES; phase++) {
        __atomic_store_n(&m49_tlb_waiting, phase, __ATOMIC_RELEASE);
        (void)user_futex((uint32_t *)(uintptr_t)&m49_tlb_waiting,
                         UAPI_FUTEX_WAKE, 1u, 0u);
        for (;;) {
            uint32_t value = __atomic_load_n(&m49_tlb_go, __ATOMIC_ACQUIRE);

            if (value == phase) {
                break;
            }
            (void)user_futex((uint32_t *)(uintptr_t)&m49_tlb_go,
                             UAPI_FUTEX_WAIT, value, M49_WAIT_SLICE_NS);
        }
        {
            volatile uint64_t *page =
                (volatile uint64_t *)(uintptr_t)M49_TLB_ADDRESS;
            uint64_t expected = M49_TLB_MAGIC + phase;

            if (page[0] != expected) {
                __atomic_store_n(&m49_tlb_ok, 0u, __ATOMIC_RELEASE);
            }
        }
        __atomic_store_n(&m49_tlb_seen, phase, __ATOMIC_RELEASE);
        (void)user_futex((uint32_t *)(uintptr_t)&m49_tlb_seen,
                         UAPI_FUTEX_WAKE, 1u, 0u);
    }
    user_exit(0);
}

static int m49_test_tlb(void)
{
    volatile uint64_t *page;
    long tid;

    m49_tlb_go = 0;
    m49_tlb_waiting = 0;
    m49_tlb_seen = 0;
    m49_tlb_ok = 1;
    m49_tlb_clear = 1;

    page = user_mmap((void *)(uintptr_t)M49_TLB_ADDRESS, 4096u,
                     UAPI_PROT_READ | UAPI_PROT_WRITE,
                     UAPI_MAP_FIXED | UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS,
                     -1, 0);
    if (page == UAPI_MAP_FAILED) {
        return 10;
    }
    page[0] = M49_TLB_MAGIC + 1u;

    tid = m49_clone_raw(
        UAPI_CLONE_THREAD_REQUIRED | UAPI_CLONE_CHILD_CLEARTID,
        m49_stacks[0] + M49_STACK_SIZE,
        (int *)(uintptr_t)&m49_tlb_clear, NULL, m49_tlb_worker, NULL);
    if (tid <= 0) {
        (void)user_munmap((void *)(uintptr_t)M49_TLB_ADDRESS, 4096u);
        return 11;
    }

    for (uint32_t phase = 1; phase <= M49_TLB_PHASES; phase++) {
        if (m49_wait_value(&m49_tlb_waiting, phase) != 0) {
            return 12;
        }
        if (phase > 1u) {
            if (user_munmap((void *)(uintptr_t)M49_TLB_ADDRESS, 4096u) != 0) {
                return 13;
            }
            page = user_mmap(
                (void *)(uintptr_t)M49_TLB_ADDRESS, 4096u,
                UAPI_PROT_READ | UAPI_PROT_WRITE,
                UAPI_MAP_FIXED | UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS, -1, 0);
            if (page == UAPI_MAP_FAILED) {
                return 14;
            }
            page[0] = M49_TLB_MAGIC + phase;
        }
        __atomic_store_n(&m49_tlb_go, phase, __ATOMIC_RELEASE);
        (void)user_futex((uint32_t *)(uintptr_t)&m49_tlb_go, UAPI_FUTEX_WAKE,
                         1u, 0u);
        if (m49_wait_value(&m49_tlb_seen, phase) != 0) {
            return 15;
        }
    }

    if (m49_join_clear(&m49_tlb_clear) != 0) {
        return 16;
    }
    if (__atomic_load_n(&m49_tlb_ok, __ATOMIC_ACQUIRE) == 0u) {
        return 17;
    }
    if (user_munmap((void *)(uintptr_t)M49_TLB_ADDRESS, 4096u) != 0) {
        return 18;
    }
    return 0;
}

int user_main(long argc, char **argv)
{
    const char *mode;

    if (argc == 0 || argv == NULL || argv[0] == NULL) {
        return 1;
    }
    mode = argv[0];
    if (m49_streq(mode, "m49-clone")) {
        return m49_test_clone();
    }
    if (m49_streq(mode, "m49-shared-vm")) {
        return m49_test_shared_vm();
    }
    if (m49_streq(mode, "m49-futex")) {
        return m49_test_futex();
    }
    if (m49_streq(mode, "m49-exit")) {
        return m49_test_exit();
    }
    if (m49_streq(mode, "m49-exit-leader")) {
        return m49_test_exit_leader();
    }
    if (m49_streq(mode, "m49-smp-run")) {
        return m49_test_smp_run();
    }
    if (m49_streq(mode, "m49-tlb")) {
        return m49_test_tlb();
    }
    return 2;
}
