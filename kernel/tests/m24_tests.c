#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/atomic.h>
#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/io.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m24_tests.h>
#include <kernel/mm.h>
#include <kernel/module.h>
#include <kernel/module_loader.h>
#include <kernel/panic.h>
#include <kernel/percpu.h>
#include <kernel/sched.h>
#include <kernel/smp.h>
#include <kernel/stack_protector.h>
#include <kernel/string.h>
#include <kernel/user.h>
#include <kernel/vm.h>

#define M24_IRQ_FLAG 0x200ull
#define M24_WAIT_SECONDS 5u
#define M24_USER_WAIT_SECONDS 30u
#define M24_USER_MODULE_INDEX 15u

struct m24_cpu_sample {
    volatile bool valid;
    volatile uint64_t guard;
    volatile uint64_t fs_base;
    volatile bool bound;
};

static struct m24_cpu_sample m24_cpu_samples[KERNEL_MAX_CPUS];
static volatile uint64_t m24_task_guards[2];
static volatile uint64_t m24_task_current[2];
static volatile bool m24_task_bound[2];
static volatile bool m24_task_done[2];

static uint64_t m24_tsc_frequency(void)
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

static uint64_t m24_deadline(uint32_t seconds)
{
    uint64_t frequency = m24_tsc_frequency();

    if (frequency == 0) {
        frequency = 1000000000ull;
    }
    return cpu_read_tsc() + frequency * seconds;
}

static bool m24_interrupts_were_enabled(void)
{
    return (cpu_read_rflags() & M24_IRQ_FLAG) != 0;
}

static void m24_restore_interrupts(bool enabled)
{
    if (enabled) {
        interrupts_enable();
    } else {
        interrupts_disable();
    }
}

static bool m24_wait_thread(int id)
{
    bool enabled = m24_interrupts_were_enabled();
    uint64_t deadline = m24_deadline(M24_WAIT_SECONDS);
    bool finished;

    interrupts_enable();
    while (!sched_thread_finished(id)) {
        if (cpu_read_tsc() >= deadline) {
            break;
        }
        cpu_relax();
    }
    finished = sched_thread_finished(id);
    m24_restore_interrupts(enabled);
    return finished;
}

static void m24_sample_cpu(void *argument)
{
    uint32_t cpu = (uint32_t)(uintptr_t)argument;
    uint64_t base = cpu_read_msr(MSR_IA32_FS_BASE);
    uint64_t guard = stack_protector_current_guard();
    uint64_t bound = 0;

    if (base != 0 && base <= UINT64_MAX - STACK_GUARD_FS_OFFSET) {
        bound = *(volatile uint64_t *)(uintptr_t)(base + STACK_GUARD_FS_OFFSET);
    }
    m24_cpu_samples[cpu].guard = guard;
    m24_cpu_samples[cpu].fs_base = base;
    m24_cpu_samples[cpu].bound = (bound == guard && guard != 0);
    atomic_store_release(&m24_cpu_samples[cpu].valid, true);
}

static void m24_task_worker(void *argument)
{
    uint32_t index = (uint32_t)(uintptr_t)argument;
    uint64_t guard = stack_protector_current_guard();
    uint64_t current = sched_current_canary();
    uint64_t base = cpu_read_msr(MSR_IA32_FS_BASE);
    uint64_t bound = 0;

    if (base != 0 && base <= UINT64_MAX - STACK_GUARD_FS_OFFSET) {
        bound = *(volatile uint64_t *)(uintptr_t)(base + STACK_GUARD_FS_OFFSET);
    }
    m24_task_guards[index] = guard;
    m24_task_current[index] = current;
    m24_task_bound[index] = (guard == current && bound == guard && guard != 0);
    atomic_store_release(&m24_task_done[index], true);
}

static uint64_t m24_module_probe_expected(uint64_t seed)
{
    uint64_t sum = 0;

    for (uint32_t i = 0; i < 64u; i++) {
        uint8_t value = (uint8_t)(seed + i * 3u);

        sum = sum * 131u + value;
    }
    return sum ^ seed;
}

static bool m24_module_uses_fs_guard(const uint8_t *code, size_t length)
{
    /*
     * Match both GCC forms: mov %fs:0x28,%reg (opcode 8b) and the epilogue
     * comparison sub %fs:0x28,%reg (opcode 2b). Disp32 is 0x28, SIB is the
     * no-base/no-index encoding.
     */
    for (size_t offset = 0; offset + 9u <= length; offset++) {
        uint32_t displacement;

        if (code[offset] != 0x64u || code[offset + 1u] != 0x48u) {
            continue;
        }
        if (code[offset + 2u] != 0x8bu && code[offset + 2u] != 0x2bu) {
            continue;
        }
        if ((code[offset + 3u] & 0xc7u) != 0x04u ||
            code[offset + 4u] != 0x25u) {
            continue;
        }
        memcpy(&displacement, code + offset + 5u, sizeof(displacement));
        if (displacement == STACK_GUARD_FS_OFFSET) {
            return true;
        }
    }
    return false;
}

void m24_test_stack_percpu(void)
{
    uint32_t cpus = smp_cpu_count();
    uint32_t bsp = percpu_bsp()->index;
    uint32_t online = 0;

    KTEST_ASSERT(stack_protector_ready());
    KTEST_ASSERT(cpus != 0);
    KTEST_ASSERT(cpus <= KERNEL_MAX_CPUS);

    for (uint32_t cpu = 0; cpu < cpus; cpu++) {
        struct percpu *state = percpu_get(cpu);
        uint64_t guard = stack_protector_cpu_guard(cpu);
        uint64_t base = stack_protector_cpu_base(cpu);

        KTEST_ASSERT(state != NULL);
        KTEST_ASSERT(guard != 0u);
        KTEST_ASSERT((guard & 0xffu) == 0u);
        KTEST_ASSERT(base == (uint64_t)(uintptr_t)&state->stack_guard -
                                STACK_GUARD_FS_OFFSET);

        m24_cpu_samples[cpu].valid = false;
        if (!percpu_cpu_is_online(cpu)) {
            continue;
        }
        online++;
        KTEST_ASSERT(smp_call_on_cpu(cpu, m24_sample_cpu,
                                     (void *)(uintptr_t)cpu));
        KTEST_ASSERT(atomic_load_acquire(&m24_cpu_samples[cpu].valid));
        KTEST_ASSERT(m24_cpu_samples[cpu].guard != 0u);
        KTEST_ASSERT((m24_cpu_samples[cpu].guard & 0xffu) == 0u);
        KTEST_ASSERT(m24_cpu_samples[cpu].fs_base != 0u);
        KTEST_ASSERT(m24_cpu_samples[cpu].bound);
    }

    KTEST_ASSERT(online == cpus);
    KTEST_ASSERT(stack_protector_cpu_guard(bsp) == __stack_chk_guard);
    KTEST_ASSERT(stack_protector_current_guard() == sched_current_canary());

    pr_info("m24: per-CPU stack guards verified cpus=%u bsp=%u legacy-guard=%s",
            (unsigned int)cpus, (unsigned int)bsp,
            stack_protector_cpu_guard(bsp) == __stack_chk_guard ? "matches"
                                                                : "mismatch");
}

void m24_test_stack_task(void)
{
    uint32_t cpu = percpu_index();
    int first;
    int second;

    m24_task_done[0] = false;
    m24_task_done[1] = false;
    m24_task_guards[0] = 0;
    m24_task_guards[1] = 0;
    m24_task_current[0] = 0;
    m24_task_current[1] = 0;
    m24_task_bound[0] = false;
    m24_task_bound[1] = false;

    first = sched_create("m24-task-a", m24_task_worker,
                         (void *)(uintptr_t)0u, cpu);
    second = sched_create("m24-task-b", m24_task_worker,
                          (void *)(uintptr_t)1u, cpu);
    KTEST_ASSERT(first >= 0);
    KTEST_ASSERT(second >= 0);
    KTEST_ASSERT(m24_wait_thread(first));
    KTEST_ASSERT(m24_wait_thread(second));
    KTEST_ASSERT(atomic_load_acquire(&m24_task_done[0]));
    KTEST_ASSERT(atomic_load_acquire(&m24_task_done[1]));

    KTEST_ASSERT(m24_task_guards[0] != 0u);
    KTEST_ASSERT(m24_task_guards[1] != 0u);
    KTEST_ASSERT((m24_task_guards[0] & 0xffu) == 0u);
    KTEST_ASSERT((m24_task_guards[1] & 0xffu) == 0u);
    KTEST_ASSERT(m24_task_guards[0] == m24_task_current[0]);
    KTEST_ASSERT(m24_task_guards[1] == m24_task_current[1]);
    KTEST_ASSERT(m24_task_guards[0] != m24_task_guards[1]);
    KTEST_ASSERT(m24_task_bound[0]);
    KTEST_ASSERT(m24_task_bound[1]);

    (void)sched_release_thread(first);
    (void)sched_release_thread(second);

    pr_info("m24: per-task stack canaries verified distinct=1 bound=1 active=0x%llx",
            (unsigned long long)stack_protector_current_guard());
}

void m24_test_stack_module(void)
{
    const char *error = NULL;
    const struct kmod_loaded_info *info;
    uint64_t expected;
    uint64_t value = 0;
    uint64_t module_guard;

    if (!kmod_is_loaded("m12sample")) {
        KTEST_ASSERT(kmod_load_boot_selftest("/boot/m12sample.elf",
                                             &error) == 0);
        KTEST_ASSERT(error == NULL);
    }
    info = kmod_get_info(0);
    KTEST_ASSERT(info != NULL);
    KTEST_ASSERT(info->text_start != 0);
    KTEST_ASSERT(info->text_end > info->text_start);
    KTEST_ASSERT(kmod_name_for_address(info->text_start) != NULL);
    KTEST_ASSERT(strcmp(kmod_name_for_address(info->text_start),
                        "m12sample") == 0);
    KTEST_ASSERT(strcmp(kmod_name_for_address(info->text_end),
                        "m12sample") == 0);
    KTEST_ASSERT(kmod_name_for_address(info->text_end + KERNEL_PAGE_SIZE) ==
                 NULL);
    KTEST_ASSERT(m24_module_uses_fs_guard(
        (const uint8_t *)(uintptr_t)info->text_start,
        (size_t)(info->text_end - info->text_start)));

    expected = m24_module_probe_expected(0x1122334455667788ull);
    KTEST_ASSERT(kmod_call("m12sample", "kmod_stack_probe",
                           0x1122334455667788ull, 0, 1, &value) == 0);
    KTEST_ASSERT(value == expected);

    KTEST_ASSERT(kmod_call("m12sample", "kmod_stack_guard", 0, 0, 0,
                           &value) == 0);
    module_guard = value;
    KTEST_ASSERT(module_guard != 0u);
    KTEST_ASSERT((module_guard & 0xffu) == 0u);
    KTEST_ASSERT(module_guard == stack_protector_current_guard());

    KTEST_ASSERT(kmod_unload("m12sample") == 0);
    pr_info("m24: module stack guard verified module=m12sample match=1 fs-instrumented=1");
}

void m24_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M49_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M24_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M22_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(UAPI_USER_STACK_GUARD_ADDRESS == 0x600000ull);
    KTEST_ASSERT(UAPI_USER_STACK_GUARD_FAILURE == 0x5au);

    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0);
    }
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_AUDIT_STREAM),
                        "audit_stream") == 0);

    pr_info("m24: syscall table unchanged count=%u abi=%u",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX);
}

void m24_test_user_program(void)
{
    const struct kernel_module *module = module_get(M24_USER_MODULE_INDEX);
    struct user_stats before = *user_get_stats();
    struct user_stats after;
    static struct user_process process;
    struct vm_area *guard_area;
    const char *error = NULL;
    uint64_t observed = 0;
    int pid;
    int exit_status;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);
    KTEST_ASSERT(module_find("/boot/m20test.elf") == module);

    KTEST_ASSERT(user_process_load_module_index(&process,
                                                M24_USER_MODULE_INDEX,
                                                "/m20test", &error));
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(process.canary != 0u);
    KTEST_ASSERT((process.canary & 0xffu) == 0u);

    guard_area = vm_area_find(&process, UAPI_USER_STACK_GUARD_ADDRESS);
    KTEST_ASSERT(guard_area != NULL);
    KTEST_ASSERT(guard_area->prot == UAPI_PROT_READ);
    KTEST_ASSERT(vm_copy_from_process(&process, &observed,
                                      UAPI_USER_STACK_GUARD_ADDRESS,
                                      sizeof(observed)));
    KTEST_ASSERT(observed == process.canary);

    KTEST_ASSERT(user_process_start(&process));
    KTEST_ASSERT(user_process_wait(&process, M24_USER_WAIT_SECONDS));
    KTEST_ASSERT(process.exit_status == 0);

    after = *user_get_stats();
    KTEST_ASSERT(after.forks >= before.forks + 2u);
    KTEST_ASSERT(after.exited >= before.exited + 3u);

    pid = process.pid;
    exit_status = process.exit_status;
    user_process_destroy(&process);

    pr_info("m24: ring-3 stack canary probe pid=%d exit=%d guard=seeded forks=%llu exits=%llu",
            pid, exit_status,
            (unsigned long long)(after.forks - before.forks),
            (unsigned long long)(after.exited - before.exited));
}

KERNEL_NORETURN void m24_module_canary_panic_probe(void)
{
    const char *error = NULL;
    const struct kernel_module *module =
        module_find("/boot/m12sample.elf");
    uint64_t value = 0;

    pr_info("[TEST] panic.canary_module ... ARMED");
    if (!kmod_is_loaded("m12sample")) {
        /*
         * M31's revocation test deliberately leaves no trusted key at the end
         * of the suite, so the verified loader would correctly reject this
         * fixture before the probe could exercise its canary. This probe tests
         * stack-canary instrumentation, not signature enforcement, and the M31
         * tests already prove revoked keys deny both verification and loading.
         * Use the self-test-only unchecked loader; it is absent from release
         * builds and never exported to modules.
         */
        int status;

        if (module == NULL || module->data == NULL) {
            kpanic("module canary probe could not find m12sample");
        }
        status = kmod_load_selftest_unchecked(
            "/boot/m12sample.elf", module->data, module->size, &error);
        if (status != 0) {
            kpanic("module canary probe could not load m12sample: %s",
                   error != NULL ? error : "unknown error");
        }
    }
    (void)kmod_call("m12sample", "kmod_canary_overflow", 0, 0, 0, &value);
    kpanic("module canary overflow probe did not trip the compiler check");
}
