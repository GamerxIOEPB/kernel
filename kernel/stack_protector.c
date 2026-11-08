#include <stdbool.h>
#include <stdint.h>

#include <kernel/compiler.h>
#include <kernel/cpu.h>
#include <kernel/log.h>
#include <kernel/panic.h>
#include <kernel/stack_protector.h>

/*
 * -fstack-protector-strong plus -mstack-protector-guard=global makes every
 * vulnerable function load and verify this symbol. It must be a real global
 * definition so the compiler can emit a direct RIP-relative reference.
 */
uintptr_t __stack_chk_guard;

static volatile bool canary_ready;
static volatile uint64_t canary_failures;
static const char *canary_source = "uninitialized";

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
    struct cpuid_result result = cpu_cpuid(1u, 0u);

    return (result.ecx & (1u << 30)) != 0;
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

KERNEL_NO_STACK_PROTECTOR void stack_protector_init(void)
{
    uint64_t value = 0;
    const char *source = "tsc";

    if (canary_ready) {
        return;
    }

    if (canary_cpu_has_rdrand() && canary_read_rdrand(&value)) {
        source = "rdrand";
    } else {
        value = cpu_read_tsc();
        value ^= (uint64_t)(uintptr_t)&value << 17;
        value ^= (uint64_t)(uintptr_t)__stack_chk_guard << 33;
        value ^= 0x9e3779b97f4a7c15ull;
    }

    value = canary_mix(value ^ cpu_read_tsc());
    /* A zero low byte terminates string overflows early, like Linux's canary. */
    value &= ~(uint64_t)0xffu;
    if (value == 0) {
        value = 0x9e3779b97f4a7c00ull;
    }

    __stack_chk_guard = value;
    canary_source = source;
    __atomic_store_n(&canary_ready, true, __ATOMIC_RELEASE);
}

void stack_protector_report(void)
{
    pr_info("stack: canary %s source=%s low-byte=zero failures=%llu",
            stack_protector_ready() ? "armed" : "uninitialized",
            canary_source,
            (unsigned long long)stack_protector_fail_count());
}

bool stack_protector_ready(void)
{
    return __atomic_load_n(&canary_ready, __ATOMIC_ACQUIRE);
}

uint64_t stack_protector_guard(void)
{
    return (uint64_t)__stack_chk_guard;
}

const char *stack_protector_source(void)
{
    return canary_source;
}

bool stack_protector_check(uint64_t value)
{
    return value == (uint64_t)__stack_chk_guard;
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

    kpanic("stack canary corrupted (return=0x%llx failures=%llu)",
           (unsigned long long)caller, (unsigned long long)failures);
}

KERNEL_NORETURN KERNEL_NO_STACK_PROTECTOR void __stack_chk_fail(void)
{
    stack_protector_fail();
}
