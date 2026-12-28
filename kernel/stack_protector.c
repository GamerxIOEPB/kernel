#include <stdbool.h>
#include <stdint.h>

#include <kernel/boot.h>
#include <kernel/compiler.h>
#include <kernel/cpu.h>
#include <kernel/log.h>
#include <kernel/module_loader.h>
#include <kernel/panic.h>
#include <kernel/percpu.h>
#include <kernel/stack_protector.h>
#include <kernel/symbols.h>

/*
 * The bootstrap CPU uses this dedicated guard until boot_snapshot() identifies
 * the real BSP index. stack_protector_rebind_bsp() then installs the same
 * value in that CPU's struct percpu slot and moves %fs there. Keeping the
 * value unchanged means the rebind cannot invalidate an active frame.
 */
static uint64_t boot_guard;

/*
 * The legacy global remains a real definition because older module objects
 * were linked against -mstack-protector-guard=global. New kernel and module
 * builds read %fs:0x28 and never use this value.
 */
uintptr_t __stack_chk_guard;

static volatile bool canary_ready;
static volatile uint64_t canary_failures;
static uint64_t canary_sequence;
static const char *canary_source = "uninitialized";

/*
 * Rotation accounting. Only the TLS guard is rotated; the legacy global stays
 * at the bootstrap value for older global-guard modules. Rotation happens at
 * ring-3 boundaries or on a thread that is no longer runnable, never under a
 * live instrumented frame.
 */
static uint64_t canary_rotations;
static uint64_t canary_seeds;
static uint64_t canary_retires;
static uint64_t canary_reason_counts[STACK_ROTATE_REASON_COUNT];

static KERNEL_NO_STACK_PROTECTOR uint64_t canary_mix(uint64_t value)
{
    value ^= value >> 30;
    value *= 0xbf58476d1ce4e5b9ull;
    value ^= value >> 27;
    value *= 0x94d049bb133111ebull;
    value ^= value >> 31;
    return value;
}

static KERNEL_NO_STACK_PROTECTOR bool canary_cpu_has_rdrand(void)
{
    uint32_t eax = 1u;
    uint32_t ebx = 0;
    uint32_t ecx = 0;
    uint32_t edx = 0;

    /*
     * Do not call cpu_cpuid() here: this runs before %fs is installed, and an
     * instrumented callee would try to read the previous (zero) FS base.
     */
    __asm__ volatile("cpuid"
                     : "+a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx));
    return (ecx & (1u << 30)) != 0;
}

static KERNEL_NO_STACK_PROTECTOR bool canary_read_rdrand(uint64_t *value)
{
    for (uint32_t attempt = 0; attempt < 10u; attempt++) {
        uint64_t sample;
        unsigned char ok;

        __asm__ volatile("rdrand %0; setc %1"
                         : "=r"(sample), "=qm"(ok));
        if (ok != 0) {
            *value = sample;
            return true;
        }
    }
    return false;
}

static KERNEL_NO_STACK_PROTECTOR uint64_t canary_generate(void)
{
    uint64_t value = 0;
    uint64_t sequence = __atomic_add_fetch(
        &canary_sequence, 0x9e3779b97f4a7c15ull, __ATOMIC_RELAXED);

    if (canary_cpu_has_rdrand() && canary_read_rdrand(&value)) {
        canary_source = "rdrand";
    } else {
        value = cpu_read_tsc();
        value ^= (uint64_t)(uintptr_t)&value << 17;
        value ^= (uint64_t)(uintptr_t)&boot_guard << 33;
        value ^= sequence;
        canary_source = "tsc";
    }

    value = canary_mix(value ^ cpu_read_tsc() ^ sequence);
    /* A zero low byte terminates string overflows early, like Linux's canary. */
    value &= ~(uint64_t)0xffu;
    if (value == 0) {
        value = 0x9e3779b97f4a7c00ull;
    }
    return value;
}

KERNEL_NOINLINE KERNEL_NO_STACK_PROTECTOR
void stack_protector_bind_guard(uint64_t *guard_address)
{
    cpu_write_msr(MSR_IA32_FS_BASE,
                  (uint64_t)(uintptr_t)guard_address - STACK_GUARD_FS_OFFSET);
}

KERNEL_NO_STACK_PROTECTOR void stack_protector_init(void)
{
    if (canary_ready) {
        return;
    }

    boot_guard = canary_generate();

    /*
     * Install a usable FS base before calling percpu_get(), which may itself
     * be compiled with a stack canary. Until this point only functions marked
     * KERNEL_NO_STACK_PROTECTOR have run.
     */
    stack_protector_bind_guard(&boot_guard);
    __stack_chk_guard = (uintptr_t)boot_guard;
    __atomic_store_n(&canary_ready, true, __ATOMIC_RELEASE);

    /*
     * Seed a distinct boot guard for every possible CPU. AP entry assembly
     * loads the matching base before entering C code, and scheduler boot
     * threads inherit the guard their CPU was already using.
     */
    for (uint32_t cpu = 0; cpu < KERNEL_MAX_CPUS; cpu++) {
        struct percpu *state = percpu_get(cpu);

        if (state != NULL) {
            state->stack_guard = canary_generate();
        }
    }
}

KERNEL_NO_STACK_PROTECTOR void stack_protector_rebind_bsp(void)
{
    const struct boot_mp_info *mp = boot_mp();
    uint32_t bsp_index = 0;
    struct percpu *bsp;

    if (mp != NULL && mp->available && mp->bsp_index < KERNEL_MAX_CPUS) {
        bsp_index = mp->bsp_index;
    }

    bsp = percpu_get(bsp_index);
    if (bsp == NULL) {
        kpanic("stack: no per-CPU guard slot for BSP %u", bsp_index);
    }

    /*
     * boot_snapshot() has resolved the real BSP index. Keep the same guard
     * value used by every frame already on this stack and only move it into
     * the per-CPU slot so the later boot-thread adoption sees one value.
     */
    bsp->stack_guard = boot_guard;
    stack_protector_bind_guard(&bsp->stack_guard);
    bsp->kernel_fs_base = stack_protector_cpu_base(bsp_index);
    bsp->user_fs_base = 0;
}

void stack_protector_report(void)
{
    pr_info("stack: canary armed source=%s low-byte=zero failures=%llu",
            stack_protector_ready() ? canary_source : "uninitialized",
            (unsigned long long)stack_protector_fail_count());
}

void stack_protector_topology_report(void)
{
    pr_info("stack: guards tls=fs:0x28 per-cpu=%u per-thread=1 active=%s",
            (unsigned int)percpu_cpu_count(),
            stack_protector_ready() ? "yes" : "no");
}

void stack_protector_rotation_report(void)
{
    struct stack_rotation_stats stats;

    stack_protector_rotation_snapshot(&stats);
    pr_info("stack: canary rotations=%llu seeds=%llu retires=%llu "
            "syscall_entry=%llu syscall_exit=%llu irq_entry=%llu "
            "irq_exit=%llu initial=%llu test=%llu failures=%llu",
            (unsigned long long)stats.total,
            (unsigned long long)stats.seeds,
            (unsigned long long)stats.retires,
            (unsigned long long)stats.reasons[STACK_ROTATE_SYSCALL_ENTRY],
            (unsigned long long)stats.reasons[STACK_ROTATE_SYSCALL_EXIT],
            (unsigned long long)stats.reasons[STACK_ROTATE_IRQ_ENTRY],
            (unsigned long long)stats.reasons[STACK_ROTATE_IRQ_EXIT],
            (unsigned long long)stats.reasons[STACK_ROTATE_INITIAL_ENTRY],
            (unsigned long long)stats.reasons[STACK_ROTATE_TEST],
            (unsigned long long)stack_protector_fail_count());
}

bool stack_protector_ready(void)
{
    return __atomic_load_n(&canary_ready, __ATOMIC_ACQUIRE);
}

uint64_t stack_protector_current_guard(void)
{
    uint64_t value;

    __asm__ volatile("movq %%fs:0x28, %0" : "=r"(value));
    return value;
}

uint64_t stack_protector_guard(void)
{
    return stack_protector_current_guard();
}

const char *stack_protector_source(void)
{
    return canary_source;
}

bool stack_protector_check(uint64_t value)
{
    return value == stack_protector_current_guard();
}

uint64_t stack_protector_cpu_guard(uint32_t cpu)
{
    struct percpu *state = percpu_get(cpu);

    return state != NULL ? state->stack_guard : 0;
}

uint64_t stack_protector_cpu_base(uint32_t cpu)
{
    struct percpu *state = percpu_get(cpu);

    if (state == NULL) {
        return 0;
    }
    return (uint64_t)(uintptr_t)&state->stack_guard - STACK_GUARD_FS_OFFSET;
}

uint64_t stack_protector_next_canary(void)
{
    __atomic_add_fetch(&canary_seeds, 1u, __ATOMIC_RELAXED);
    return canary_generate();
}

KERNEL_NOINLINE KERNEL_NO_STACK_PROTECTOR
uint64_t stack_protector_rotate_current(uint32_t reason)
{
    uint64_t value = canary_generate();

    /*
     * The TLS slot is the thread's own scheduler canary. Writing through
     * %fs:0x28 updates both the active guard and, for a scheduled thread,
     * the value the scheduler will rebind on the next switch. A ring-3
     * boundary has no live instrumented kernel frame, so no saved canary
     * can still be checked against the old value.
     */
    __asm__ volatile("movq %0, %%fs:0x28" : : "r"(value) : "memory");

    if (reason >= STACK_ROTATE_REASON_COUNT) {
        reason = 0;
    }
    __atomic_add_fetch(&canary_rotations, 1u, __ATOMIC_RELAXED);
    __atomic_add_fetch(&canary_reason_counts[reason], 1u, __ATOMIC_RELAXED);
    return value;
}

KERNEL_NOINLINE KERNEL_NO_STACK_PROTECTOR
void stack_protector_set_current_guard(uint64_t value)
{
    __asm__ volatile("movq %0, %%fs:0x28" : : "r"(value) : "memory");
}

KERNEL_NOINLINE KERNEL_NO_STACK_PROTECTOR
void stack_protector_retire_guard(uint64_t *guard_address)
{
    uint64_t value;

    if (guard_address == NULL) {
        return;
    }

    value = canary_generate();
    __atomic_store_n(guard_address, value, __ATOMIC_RELEASE);
    __atomic_add_fetch(&canary_retires, 1u, __ATOMIC_RELAXED);
}

void stack_protector_rotation_snapshot(struct stack_rotation_stats *stats)
{
    if (stats == NULL) {
        return;
    }

    stats->total = __atomic_load_n(&canary_rotations, __ATOMIC_RELAXED);
    stats->seeds = __atomic_load_n(&canary_seeds, __ATOMIC_RELAXED);
    stats->retires = __atomic_load_n(&canary_retires, __ATOMIC_RELAXED);
    for (uint32_t reason = 0; reason < STACK_ROTATE_REASON_COUNT; reason++) {
        stats->reasons[reason] =
            __atomic_load_n(&canary_reason_counts[reason], __ATOMIC_RELAXED);
    }
}

uint64_t stack_protector_fail_count(void)
{
    return __atomic_load_n(&canary_failures, __ATOMIC_RELAXED);
}

KERNEL_NORETURN KERNEL_NO_STACK_PROTECTOR void stack_protector_fail(void)
{
    uint64_t failures =
        __atomic_add_fetch(&canary_failures, 1u, __ATOMIC_RELAXED);
    uint64_t caller = (uint64_t)(uintptr_t)__builtin_return_address(0);
    const char *module = kmod_name_for_address(caller);
    char symbol[96];

    symbols_format(caller, symbol, sizeof(symbol));
    if (module != NULL) {
        kpanic("stack canary corrupted (return=0x%llx %s module=%s failures=%llu)",
               (unsigned long long)caller, symbol, module,
               (unsigned long long)failures);
    }

    kpanic("stack canary corrupted (return=0x%llx %s failures=%llu)",
           (unsigned long long)caller, symbol, (unsigned long long)failures);
}
