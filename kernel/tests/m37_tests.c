#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/compiler.h>
#include <kernel/instrumentation.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/module.h>
#include <kernel/module_loader.h>
#include <kernel/m37_tests.h>
#include <kernel/percpu.h>
#include <kernel/string.h>
#include <kernel/symbols.h>
#include <kernel/syscall.h>

#define M37_MODULE_PATH "/boot/m12sample.elf"
#define M37_MODULE_NAME "m12sample"
#define M37_GROWTH_SEED 0x4d3337524f575448ull

/*
 * A source-level leaf: arithmetic only, no calls of its own. -finstrument-
 * functions still adds the canonical entry hook, and -fstack-protector-all
 * must give it a canary even though it has no arrays. The volatile access
 * keeps a real stack frame in every optimization mode.
 */
static KERNEL_NOINLINE uint64_t m37_growth_target(uint64_t seed)
{
    volatile uint64_t value = seed ^ 0x9e3779b97f4a7c15ull;

    value += 0x123456789abcdef0ull;
    value ^= value >> 29;
    return value;
}

void m37_test_leaf_canaries(void)
{
    uintptr_t leaf = (uintptr_t)m37_growth_target;
    uintptr_t strlen_address = 0;
    uintptr_t kmain_address = 0;
    uintptr_t callback_address = 0;
    bool endbr = false;
    bool canary = false;

    KTEST_ASSERT(instrumentation_prologue(leaf, &endbr, &canary));
    KTEST_ASSERT(endbr);
    KTEST_ASSERT(canary);

    KTEST_ASSERT(symbols_find("strlen", &strlen_address));
    KTEST_ASSERT(instrumentation_prologue(strlen_address, &endbr, &canary));
    KTEST_ASSERT(endbr);
    KTEST_ASSERT(canary);

    /*
     * The bootstrap-only functions are explicit audit exceptions for the
     * canary, but they must remain valid indirect-branch targets.
     */
    KTEST_ASSERT(symbols_find("kmain", &kmain_address));
    KTEST_ASSERT(instrumentation_prologue(kmain_address, &endbr, &canary));
    KTEST_ASSERT(endbr);
    KTEST_ASSERT(!canary);

    KTEST_ASSERT(symbols_find("instrumentation_callback_enter",
                              &callback_address));
    KTEST_ASSERT(instrumentation_prologue(callback_address, &endbr, &canary));
    KTEST_ASSERT(endbr);
    KTEST_ASSERT(!canary);

    pr_info("m37: leaf canaries leaf=1 strlen=1 bootstrap-exception=1");
    (void)leaf;
}

void m37_test_growth(void)
{
    uintptr_t target = (uintptr_t)m37_growth_target;
    uint64_t covered_before = instrumentation_covered_total();
    uint64_t covered_after;
    uint64_t result;

    KTEST_ASSERT(!instrumentation_function_covered(target));
    result = m37_growth_target(M37_GROWTH_SEED);
    KTEST_ASSERT(result != 0u);
    KTEST_ASSERT(instrumentation_function_covered(target));

    covered_after = instrumentation_covered_total();
    KTEST_ASSERT(covered_after > covered_before);

    /*
     * Re-entering an already-covered function must keep the target covered.
     * The global total can keep growing on other CPUs, so the exact-count
     * check is intentionally target-specific.
     */
    KTEST_ASSERT(m37_growth_target(M37_GROWTH_SEED) == result);
    KTEST_ASSERT(instrumentation_function_covered(target));
    KTEST_ASSERT(instrumentation_covered_total() >= covered_after);

    pr_info("m37: coverage growth functions=%llu covered=%llu delta=%llu repeat=0",
            (unsigned long long)instrumentation_function_count(),
            (unsigned long long)covered_after,
            (unsigned long long)(covered_after - covered_before));
}

void m37_test_key_subsystem(void)
{
    static const char *const names[] = {
        "module_keyring_init",
        "module_keyring_provision",
        "module_keyring_record_verification",
        "module_keyring_report",
    };
    uint64_t functions = instrumentation_function_count();
    uint64_t covered = instrumentation_covered_total();
    uint32_t found = 0;

    KTEST_ASSERT(functions != 0u);
    KTEST_ASSERT(covered != 0u);
    KTEST_ASSERT(covered <= functions);

    for (size_t i = 0; i < ARRAY_SIZE(names); i++) {
        KTEST_ASSERT(instrumentation_symbol_covered(names[i]));
        found++;
    }

    /*
     * The whole suite has exercised boot, memory, scheduling, modules, and the
     * key store by this point. Require meaningful coverage, not a fixed ratio
     * that would make the test depend on unrelated code changes.
     */
    KTEST_ASSERT(covered >= functions / 2u);

    pr_info("m37: key subsystem covered=%u/%u total=%llu/%llu ratio=%llu%%",
            (unsigned int)found, (unsigned int)ARRAY_SIZE(names),
            (unsigned long long)covered, (unsigned long long)functions,
            (unsigned long long)((covered * 100u) / functions));
}

void m37_test_recursion(void)
{
    uint32_t cpu = 0;
    uint32_t current = percpu_index();
    uint64_t before = 0;
    uint64_t after = 0;
    uint64_t second_before = 0;
    uint64_t second_after = 0;
    struct instrumentation_cpu_stats stats;

    KTEST_ASSERT(instrumentation_recursion_probe(&cpu, &before, &after));
    KTEST_ASSERT(cpu == current);
    KTEST_ASSERT(after == before + 1u);

    /*
     * A second probe proves the suppression counter is restored after each
     * nested entry rather than left latched.
     */
    KTEST_ASSERT(instrumentation_recursion_probe(&cpu, &second_before,
                                                 &second_after));
    KTEST_ASSERT(second_before == after);
    KTEST_ASSERT(second_after == second_before + 1u);

    KTEST_ASSERT(instrumentation_cpu_stats(cpu, &stats));
    KTEST_ASSERT(stats.suppressed == second_after);
    KTEST_ASSERT(stats.entries != 0u);
    KTEST_ASSERT(stats.exits != 0u);

    pr_info("m37: recursion cpu=%u suppressed=%llu nested-delta=1 entries=%llu",
            (unsigned int)cpu, (unsigned long long)second_after,
            (unsigned long long)stats.entries);
}

void m37_test_per_cpu(void)
{
    uint32_t cpus = instrumentation_initialized_cpus();
    uint32_t current = percpu_index();
    uint64_t functions = instrumentation_function_count();
    uint64_t total_entries = 0;
    uint64_t total_exits = 0;
    struct instrumentation_cpu_stats stats;

    KTEST_ASSERT(cpus >= 1u);
    KTEST_ASSERT(cpus <= KERNEL_MAX_CPUS);
    KTEST_ASSERT(cpus == percpu_cpu_count());
    KTEST_ASSERT(current < cpus);

    for (uint32_t cpu = 0; cpu < cpus; cpu++) {
        KTEST_ASSERT(instrumentation_cpu_stats(cpu, &stats));
        KTEST_ASSERT(stats.covered <= functions);
        KTEST_ASSERT(stats.new_functions <= stats.covered);
        total_entries += stats.entries;
        total_exits += stats.exits;
    }
    KTEST_ASSERT(total_entries != 0u);
    KTEST_ASSERT(total_exits != 0u);

    KTEST_ASSERT(instrumentation_cpu_stats(current, &stats));
    KTEST_ASSERT(stats.entries != 0u);
    KTEST_ASSERT(stats.exits != 0u);
    KTEST_ASSERT(stats.covered != 0u);

    pr_info("m37: per-cpu cpus=%u current=%u covered=%llu entries=%llu exits=%llu",
            (unsigned int)cpus, (unsigned int)current,
            (unsigned long long)stats.covered,
            (unsigned long long)total_entries,
            (unsigned long long)total_exits);
}

void m37_test_module(void)
{
    const struct kernel_module *module = module_find(M37_MODULE_PATH);
    const struct kmod_loaded_info *info;
    struct instrumentation_module_stats stats;
    const char *error = NULL;
    uint32_t modules_before = instrumentation_module_count();
    uint64_t entries_before;
    uint64_t entries_after;
    uint64_t covered;
    uint64_t value = 0;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    if (kmod_is_loaded(M37_MODULE_NAME)) {
        KTEST_ASSERT(kmod_unload(M37_MODULE_NAME) == 0);
    }
    KTEST_ASSERT(kmod_loaded_count() == 0u);

    KTEST_ASSERT(kmod_load_boot_selftest(M37_MODULE_PATH, &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(kmod_is_loaded(M37_MODULE_NAME));
    KTEST_ASSERT(instrumentation_module_count() == modules_before + 1u);

    info = kmod_get_info(0);
    KTEST_ASSERT(info != NULL);
    KTEST_ASSERT(strcmp(info->name, M37_MODULE_NAME) == 0);
    KTEST_ASSERT(instrumentation_module_stats(M37_MODULE_NAME, &stats));
    KTEST_ASSERT(stats.registered);
    KTEST_ASSERT(strcmp(stats.name, M37_MODULE_NAME) == 0);
    KTEST_ASSERT(stats.text_start == info->text_start);
    KTEST_ASSERT(stats.text_end == info->text_end);
    KTEST_ASSERT(stats.entries != 0u);
    KTEST_ASSERT(stats.covered != 0u);

    entries_before = stats.entries;
    covered = stats.covered;
    KTEST_ASSERT(kmod_call(M37_MODULE_NAME, "kmod_add", 1u, 2u, 2u,
                           &value) == 0);
    KTEST_ASSERT(value == 0x112233445566778bull);
    KTEST_ASSERT(instrumentation_module_stats(M37_MODULE_NAME, &stats));
    KTEST_ASSERT(stats.entries > entries_before);
    entries_after = stats.entries;

    KTEST_ASSERT(kmod_unload(M37_MODULE_NAME) == 0);
    KTEST_ASSERT(!kmod_is_loaded(M37_MODULE_NAME));
    KTEST_ASSERT(kmod_loaded_count() == 0u);
    KTEST_ASSERT(instrumentation_module_count() == modules_before);
    KTEST_ASSERT(!instrumentation_module_stats(M37_MODULE_NAME, &stats));

    pr_info("m37: module coverage name=%s entries=%llu covered=%llu unregister=1",
            M37_MODULE_NAME, (unsigned long long)entries_after,
            (unsigned long long)covered);
}

void m37_test_syscall_table(void)
{
    uint64_t functions = instrumentation_function_count();

    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M47_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M33_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(INSTRUMENTATION_MAX_FUNCTIONS == 8448u);
    KTEST_ASSERT(INSTRUMENTATION_HASH_CAPACITY == 16384u);
    KTEST_ASSERT(INSTRUMENTATION_CACHE_SIZE == 64u);
    KTEST_ASSERT(INSTRUMENTATION_MAX_MODULES == 16u);
    KTEST_ASSERT(INSTRUMENTATION_MODULE_BITS == 2048u);
    KTEST_ASSERT(functions != 0u);
    KTEST_ASSERT(functions <= INSTRUMENTATION_MAX_FUNCTIONS);
    KTEST_ASSERT(functions > 1024u);

    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0);
    }
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_AUDIT_STREAM),
                        "audit_stream") == 0);

    pr_info("m37: syscall table unchanged count=%u abi=%u functions=%llu",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX,
            (unsigned long long)functions);

    /* Record the end-of-suite coverage counters in the boot evidence. */
    instrumentation_report();
}
