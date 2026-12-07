#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/cfi.h>
#include <kernel/ktest.h>
#include <kernel/livepatch.h>
#include <kernel/log.h>
#include <kernel/m33_tests.h>
#include <kernel/module.h>
#include <kernel/module_loader.h>
#include <kernel/string.h>
#include <kernel/syscall.h>

#define M33_MODULE_PATH "/boot/m12sample.elf"
#define M33_MODULE_MAX_TARGETS 32u

extern uint64_t m33_unmarked_target(uint64_t value);

/*
 * Ordinary kernel text functions used as positive CFI targets. Their address
 * is taken, so they are emitted with the same ENDBR64 prologue as every other
 * indirectly reachable kernel function.
 */
static uint64_t m33_target_a(uint64_t value)
{
    return value + 0x33u;
}

static uint64_t m33_target_b(uint64_t value)
{
    return value + 0x44u;
}

static uint64_t m33_target_c(uint64_t value)
{
    return value + 0x55u;
}

static const uint8_t m33_data_target[32] = {
    0x33u, 0x43u, 0x46u, 0x49u, 0x00u, 0x11u, 0x22u, 0x33u,
};

static uint64_t m33_audit_status_count(uint64_t since, int32_t status,
                                       uint64_t subject)
{
    uint64_t latest = audit_sequence();
    uint64_t count = 0;

    for (uint64_t sequence = since + 1u; sequence <= latest; sequence++) {
        struct audit_record record;

        if (audit_read(sequence, &record) &&
            record.type == AUDIT_TYPE_CFI_DENIED &&
            record.status == status && record.subject == subject) {
            count++;
        }
    }
    return count;
}

static uint32_t m33_collect_module_targets(uint64_t start, uint64_t end,
                                           struct cfi_target_info *targets,
                                           uint32_t capacity)
{
    uint32_t count = 0;

    for (uint32_t index = 0; index < CFI_REGISTRY_CAPACITY; index++) {
        struct cfi_target_info info;

        if (!cfi_get_target(index, &info)) {
            continue;
        }
        if (info.address < start || info.address >= end) {
            continue;
        }
        if (count < capacity) {
            targets[count] = info;
        }
        count++;
    }
    return count;
}

void m33_test_targets(void)
{
    struct cfi_stats before;
    struct cfi_stats after;
    enum cfi_denial reason = CFI_DENY_FULL;
    uint64_t since = audit_sequence();
    uint64_t target_a = (uint64_t)(uintptr_t)m33_target_a;
    uint64_t target_b = (uint64_t)(uintptr_t)m33_target_b;
    uint64_t target_c = (uint64_t)(uintptr_t)m33_target_c;
    uint64_t unmarked = (uint64_t)(uintptr_t)m33_unmarked_target;
    uint64_t data = (uint64_t)(uintptr_t)m33_data_target;

    cfi_snapshot(&before);

    KTEST_ASSERT(cfi_register(0u, CFI_TYPE_TEST, "m33-null") == -UAPI_EINVAL);
    KTEST_ASSERT(cfi_register(target_a, CFI_TYPE_NONE, "m33-none") ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(cfi_register(target_a, CFI_TYPE_TEST, NULL) == -UAPI_EINVAL);
    KTEST_ASSERT(cfi_register(target_a, CFI_TYPE_TEST, "") == -UAPI_EINVAL);
    KTEST_ASSERT(cfi_register(data, CFI_TYPE_TEST, "m33-data") == -UAPI_EFAULT);
    KTEST_ASSERT(cfi_register(unmarked, CFI_TYPE_TEST, "m33-unmarked") ==
                 -UAPI_EACCES);

    KTEST_ASSERT(cfi_register(target_a, CFI_TYPE_TEST, "m33-target-a") == 0);
    KTEST_ASSERT(cfi_register(target_a, CFI_TYPE_TEST, "m33-target-a") == 0);
    KTEST_ASSERT(cfi_register(target_b, CFI_TYPE_TEST_OTHER,
                              "m33-target-b") == 0);
    KTEST_ASSERT(cfi_is_registered(target_a, CFI_TYPE_TEST));
    KTEST_ASSERT(!cfi_is_registered(target_a, CFI_TYPE_TEST_OTHER));
    KTEST_ASSERT(cfi_target_type(target_a) == CFI_TYPE_TEST);
    KTEST_ASSERT(cfi_target_type(target_c) == CFI_TYPE_NONE);

    reason = CFI_DENY_FULL;
    KTEST_ASSERT(cfi_check(target_a, CFI_TYPE_TEST, &reason) == 0);
    KTEST_ASSERT(reason == CFI_OK);
    KTEST_ASSERT(cfi_check(target_a, CFI_TYPE_TEST_OTHER, &reason) != 0);
    KTEST_ASSERT(reason == CFI_DENY_TYPE);
    KTEST_ASSERT(cfi_check(target_b, CFI_TYPE_TEST, &reason) != 0);
    KTEST_ASSERT(reason == CFI_DENY_TYPE);
    KTEST_ASSERT(cfi_check(target_c, CFI_TYPE_TEST, &reason) != 0);
    KTEST_ASSERT(reason == CFI_DENY_UNREGISTERED);
    KTEST_ASSERT(cfi_check(data, CFI_TYPE_TEST, &reason) != 0);
    KTEST_ASSERT(reason == CFI_DENY_RANGE);
    KTEST_ASSERT(cfi_check(target_a, CFI_TYPE_NONE, &reason) != 0);
    KTEST_ASSERT(reason == CFI_DENY_ARGUMENT);
    KTEST_ASSERT(cfi_check(0u, CFI_TYPE_TEST, &reason) != 0);
    KTEST_ASSERT(reason == CFI_DENY_ARGUMENT);

    cfi_snapshot(&after);
    KTEST_ASSERT(after.checks == before.checks + 7u);
    KTEST_ASSERT(after.allowed == before.allowed + 1u);
    KTEST_ASSERT(after.denied == before.denied + 6u);
    KTEST_ASSERT(after.denials[CFI_DENY_ARGUMENT] ==
                 before.denials[CFI_DENY_ARGUMENT] + 2u);
    KTEST_ASSERT(after.denials[CFI_DENY_UNREGISTERED] ==
                 before.denials[CFI_DENY_UNREGISTERED] + 1u);
    KTEST_ASSERT(after.denials[CFI_DENY_TYPE] ==
                 before.denials[CFI_DENY_TYPE] + 2u);
    KTEST_ASSERT(after.denials[CFI_DENY_RANGE] ==
                 before.denials[CFI_DENY_RANGE] + 1u);

    KTEST_ASSERT(m33_audit_status_count(since, -(int32_t)CFI_DENY_TYPE,
                                        target_a) == 1u);
    KTEST_ASSERT(m33_audit_status_count(since, -(int32_t)CFI_DENY_TYPE,
                                        target_b) == 1u);
    KTEST_ASSERT(m33_audit_status_count(since,
                                        -(int32_t)CFI_DENY_UNREGISTERED,
                                        target_c) == 1u);
    KTEST_ASSERT(m33_audit_status_count(since, -(int32_t)CFI_DENY_RANGE,
                                        data) == 1u);

    KTEST_ASSERT(cfi_unregister_targets(target_a, target_a + 1u) == 1u);
    KTEST_ASSERT(cfi_unregister_targets(target_b, target_b + 1u) == 1u);
    KTEST_ASSERT(!cfi_is_registered(target_a, CFI_TYPE_TEST));
    KTEST_ASSERT(!cfi_is_registered(target_b, CFI_TYPE_TEST_OTHER));

    pr_info("m33: typed targets valid=1 type-denials=2 unregistered=1 range=1 endbr-registration-denied=1");
}

void m33_test_syscall_targets(void)
{
    struct cfi_stats before;
    struct cfi_stats after;
    uint32_t checked = 0;

    cfi_snapshot(&before);
    KTEST_ASSERT(UAPI_SYSCALL_M33_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M49_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_handler_address(0u) == 0u);
    KTEST_ASSERT(syscall_handler_address(UAPI_SYSCALL_MAX + 1u) == 0u);

    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        uint64_t handler = syscall_handler_address(number);
        enum cfi_denial reason = CFI_DENY_FULL;

        KTEST_ASSERT(handler != 0u);
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(cfi_is_registered(handler, CFI_TYPE_SYSCALL));
        KTEST_ASSERT(cfi_target_type(handler) == CFI_TYPE_SYSCALL);
        KTEST_ASSERT(cfi_check(handler, CFI_TYPE_SYSCALL, &reason) == 0);
        KTEST_ASSERT(reason == CFI_OK);
        KTEST_ASSERT(cfi_check(handler, CFI_TYPE_MODULE_EXPORT, &reason) != 0);
        KTEST_ASSERT(reason == CFI_DENY_TYPE);
        checked++;
    }

    cfi_snapshot(&after);
    KTEST_ASSERT(checked == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(after.checks == before.checks + 2u * UAPI_SYSCALL_MAX);
    KTEST_ASSERT(after.allowed == before.allowed + UAPI_SYSCALL_MAX);
    KTEST_ASSERT(after.denied == before.denied + UAPI_SYSCALL_MAX);
    KTEST_ASSERT(after.denials[CFI_DENY_TYPE] ==
                 before.denials[CFI_DENY_TYPE] + UAPI_SYSCALL_MAX);

    pr_info("m33: syscall targets typed=%u wrong-type-denied=%u",
            (unsigned int)UAPI_SYSCALL_MAX, (unsigned int)UAPI_SYSCALL_MAX);
}

void m33_test_livepatch(void)
{
    uint32_t registered = 0;

    for (uint32_t id = 0; id < LIVEPATCH_MAX_SITES; id++) {
        struct livepatch_info info;
        enum cfi_denial reason = CFI_DENY_FULL;

        if (!livepatch_get_info(id, &info) || !info.registered) {
            continue;
        }
        KTEST_ASSERT(info.replacement != 0u);
        KTEST_ASSERT(cfi_is_registered(info.replacement,
                                       CFI_TYPE_LIVEPATCH));
        KTEST_ASSERT(cfi_target_type(info.replacement) ==
                     CFI_TYPE_LIVEPATCH);
        KTEST_ASSERT(cfi_check(info.replacement, CFI_TYPE_LIVEPATCH,
                               &reason) == 0);
        KTEST_ASSERT(reason == CFI_OK);
        KTEST_ASSERT(cfi_check(info.replacement, CFI_TYPE_SYSCALL,
                               &reason) != 0);
        KTEST_ASSERT(reason == CFI_DENY_TYPE);
        KTEST_ASSERT(!cfi_is_registered(info.target, CFI_TYPE_LIVEPATCH));
        registered++;
    }

    KTEST_ASSERT(registered >= 2u);
    pr_info("m33: livepatch replacements typed=%u",
            (unsigned int)registered);
}

void m33_test_module(void)
{
    const struct kernel_module *module = module_find(M33_MODULE_PATH);
    const struct kmod_stats *stats = kmod_get_stats();
    struct cfi_target_info targets[M33_MODULE_MAX_TARGETS];
    const char *error = NULL;
    uint64_t registrations_before = stats->cfi_registrations;
    uint64_t denials_before = stats->cfi_denials;
    uint64_t value = 0;
    uint64_t start;
    uint64_t end;
    uint32_t count;
    uint32_t export_count = 0;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(kmod_loaded_count() == 0u);

    KTEST_ASSERT(kmod_load_selftest_unchecked("m33-cfi", module->data,
                                              module->size, &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(kmod_is_loaded("m12sample"));

    {
        const struct kmod_loaded_info *info = kmod_get_info(0);

        KTEST_ASSERT(info != NULL);
        start = info->base;
        end = info->base + info->page_count * 4096u;
    }

    count = m33_collect_module_targets(start, end, targets,
                                       M33_MODULE_MAX_TARGETS);
    KTEST_ASSERT(count >= 3u);
    KTEST_ASSERT(count <= M33_MODULE_MAX_TARGETS);
    for (uint32_t index = 0; index < count; index++) {
        enum cfi_denial reason = CFI_DENY_FULL;

        KTEST_ASSERT(targets[index].address >= start);
        KTEST_ASSERT(targets[index].address < end);
        KTEST_ASSERT(targets[index].name[0] != '\0');
        if (targets[index].type == CFI_TYPE_MODULE_EXPORT) {
            export_count++;
        } else {
            KTEST_ASSERT(targets[index].type == CFI_TYPE_MODULE_ENTRY);
        }
        KTEST_ASSERT(cfi_check(targets[index].address,
                               targets[index].type, &reason) == 0);
        KTEST_ASSERT(reason == CFI_OK);
        KTEST_ASSERT(cfi_check(targets[index].address,
                               targets[index].type == CFI_TYPE_MODULE_ENTRY
                                   ? CFI_TYPE_MODULE_EXPORT
                                   : CFI_TYPE_MODULE_ENTRY,
                               &reason) != 0);
        KTEST_ASSERT(reason == CFI_DENY_TYPE);
    }
    KTEST_ASSERT(export_count >= 1u);
    KTEST_ASSERT(stats->cfi_registrations >= registrations_before + count);
    KTEST_ASSERT(stats->cfi_denials == denials_before);

    KTEST_ASSERT(kmod_call("m12sample", "kmod_add", 1u, 2u, 2u, &value) == 0);
    KTEST_ASSERT(value == 0x112233445566778bull);

    KTEST_ASSERT(kmod_unload("m12sample") == 0);
    KTEST_ASSERT(kmod_loaded_count() == 0u);
    KTEST_ASSERT(m33_collect_module_targets(start, end, targets,
                                            M33_MODULE_MAX_TARGETS) == 0u);
    {
        enum cfi_denial reason = CFI_DENY_FULL;

        KTEST_ASSERT(cfi_check(targets[0].address, targets[0].type,
                               &reason) != 0);
        KTEST_ASSERT(reason == CFI_DENY_RANGE);
    }

    pr_info("m33: module targets typed=%u exports=%u unload-unregistered=1",
            (unsigned int)count, (unsigned int)export_count);
}

void m33_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_M33_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M49_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_get_stats()->cfi_denials == 0u);

    pr_info("m33: syscall table unchanged count=%u abi=%u cfi-denials=0",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX);
}
