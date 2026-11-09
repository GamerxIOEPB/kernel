#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/compiler.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m23_tests.h>
#include <kernel/panic.h>
#include <kernel/stack_protector.h>
#include <kernel/string.h>

/*
 * Both probes deliberately use automatic arrays so -fstack-protector-strong
 * instruments them. The safe probe is called by the tests; the overflow probe
 * is called only by the canary-specific panic build.
 */
KERNEL_NOINLINE static uint32_t m23_canary_probe(uint32_t count)
{
    volatile uint8_t buffer[32];

    for (uint32_t index = 0; index < count; index++) {
        buffer[index] = 0x5au;
    }
    __asm__ volatile("" : : "r"(buffer) : "memory");
    return (uint32_t)buffer[0] + (uint32_t)buffer[31] + count;
}

KERNEL_NOINLINE static void m23_canary_overflow_probe(uint32_t count)
{
    volatile uint8_t buffer[32];
    uintptr_t base = (uintptr_t)buffer;

    /*
     * The 40-byte write covers the 32-byte buffer plus the 8-byte compiler
     * canary slot, while leaving the saved frame pointer and return address
     * intact for the panic trace.
     */
    for (uint32_t index = 0; index < count; index++) {
        *(volatile uint8_t *)(base + index) = 0xaau;
    }
    __asm__ volatile("" : : "r"(buffer) : "memory");
}

static bool m23_has_canary_fail_call(const uint8_t *code, size_t length)
{
    uintptr_t target = (uintptr_t)__stack_chk_fail;

    for (size_t offset = 0; offset + 5u <= length; offset++) {
        int32_t displacement;
        uintptr_t destination;

        if (code[offset] != 0xe8u) {
            continue;
        }
        memcpy(&displacement, code + offset + 1u, sizeof(displacement));
        destination = (uintptr_t)(code + offset + 5u) +
                      (intptr_t)displacement;
        if (destination == target) {
            return true;
        }
    }
    return false;
}

void m23_test_stack_canary(void)
{
    uint64_t guard = stack_protector_guard();
    uint64_t guard_after;
    const char *source = stack_protector_source();
    uint32_t value;

    KTEST_ASSERT(stack_protector_ready());
    KTEST_ASSERT(guard != 0u);
    KTEST_ASSERT((guard & 0xffu) == 0u);
    /*
     * M24 moved instrumentation to the per-thread %fs:0x28 guard. The legacy
     * global remains defined for older modules but is no longer the value an
     * instrumented kernel frame verifies against.
     */
    KTEST_ASSERT(__stack_chk_guard != 0u);
    KTEST_ASSERT(stack_protector_check(guard));
    KTEST_ASSERT(!stack_protector_check(guard ^ 1u));
    KTEST_ASSERT(stack_protector_fail_count() == 0u);
    KTEST_ASSERT(source != NULL);
    KTEST_ASSERT(strcmp(source, "rdrand") == 0 ||
                 strcmp(source, "tsc") == 0);

    /*
     * Initialization is one-shot. A second call must not replace the guard
     * while instrumented frames are active.
     */
    stack_protector_init();
    KTEST_ASSERT(stack_protector_guard() == guard);

    value = m23_canary_probe(32u);
    KTEST_ASSERT(value == (uint32_t)(0x5au + 0x5au + 32u));
    guard_after = stack_protector_guard();
    KTEST_ASSERT(guard_after == guard);
    KTEST_ASSERT(stack_protector_fail_count() == 0u);

    pr_info("m23: stack canary verified guard=armed low-byte=0 source=%s probe=ok",
            source);
}

void m23_test_stack_instrumentation(void)
{
    uintptr_t probe = (uintptr_t)m23_canary_probe;
    uintptr_t fail = (uintptr_t)__stack_chk_fail;
    uint64_t guard = stack_protector_guard();
    uint32_t value;

    KTEST_ASSERT(probe != 0u);
    KTEST_ASSERT(fail != 0u);
    KTEST_ASSERT(probe != fail);
    KTEST_ASSERT(m23_has_canary_fail_call((const uint8_t *)probe, 256u));

    value = m23_canary_probe(32u);
    KTEST_ASSERT(value == (uint32_t)(0x5au + 0x5au + 32u));
    KTEST_ASSERT(stack_protector_guard() == guard);
    KTEST_ASSERT(stack_protector_fail_count() == 0u);

    pr_info("m23: stack canary instrumentation verified probe=0x%llx fail=0x%llx",
            (unsigned long long)probe, (unsigned long long)fail);
}

KERNEL_NORETURN void m23_canary_panic_probe(void)
{
    pr_info("[TEST] panic.canary ... ARMED");
    m23_canary_overflow_probe(40u);
    kpanic("canary overflow probe did not trip the compiler check");
}
