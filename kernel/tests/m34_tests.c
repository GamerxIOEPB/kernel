#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <limine.h>
#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/boot.h>
#include <kernel/ktest.h>
#include <kernel/lockdown.h>
#include <kernel/log.h>
#include <kernel/m34_tests.h>
#include <kernel/secureboot.h>
#include <kernel/string.h>
#include <kernel/syscall.h>

static bool m34_find_audit(uint64_t since, uint32_t type, int32_t status,
                           struct audit_record *record)
{
    uint64_t latest = audit_sequence();

    for (uint64_t sequence = since + 1u; sequence <= latest; sequence++) {
        if (audit_read(sequence, record) && record->type == type &&
            record->status == status) {
            return true;
        }
    }
    return false;
}

void m34_test_parse(void)
{
    enum secureboot_policy policy;
    bool present;

    KTEST_ASSERT(secureboot_parse_boot(NULL, &policy, &present) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(secureboot_parse_boot("m4", NULL, &present) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(secureboot_parse_boot("m4", &policy, NULL) ==
                 -UAPI_EINVAL);

    KTEST_ASSERT(secureboot_parse_boot("m4", &policy, &present) == 0);
    KTEST_ASSERT(policy == SECUREBOOT_POLICY_DETECT);
    KTEST_ASSERT(!present);

    KTEST_ASSERT(secureboot_parse_boot("secureboot=off", &policy, &present) ==
                 0);
    KTEST_ASSERT(policy == SECUREBOOT_POLICY_OFF);
    KTEST_ASSERT(present);

    KTEST_ASSERT(secureboot_parse_boot("secureboot=detect", &policy,
                                       &present) == 0);
    KTEST_ASSERT(policy == SECUREBOOT_POLICY_DETECT);
    KTEST_ASSERT(present);

    KTEST_ASSERT(secureboot_parse_boot("secureboot=require", &policy,
                                       &present) == 0);
    KTEST_ASSERT(policy == SECUREBOOT_POLICY_REQUIRE);
    KTEST_ASSERT(present);

    KTEST_ASSERT(secureboot_parse_boot("  secureboot=off\n"
                                       "secureboot=require\t",
                                       &policy, &present) == 0);
    KTEST_ASSERT(policy == SECUREBOOT_POLICY_REQUIRE);
    KTEST_ASSERT(present);

    KTEST_ASSERT(secureboot_parse_boot("xsecureboot=require", &policy,
                                       &present) == 0);
    KTEST_ASSERT(policy == SECUREBOOT_POLICY_DETECT);
    KTEST_ASSERT(!present);

    KTEST_ASSERT(secureboot_parse_boot("secureboot", &policy, &present) == 0);
    KTEST_ASSERT(!present);

    KTEST_ASSERT(secureboot_parse_boot("secureboot=bogus", &policy,
                                       &present) == -UAPI_EINVAL);
    KTEST_ASSERT(secureboot_parse_boot("secureboot=", &policy, &present) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(secureboot_parse_boot("secureboot=REQUIRE", &policy,
                                       &present) == -UAPI_EINVAL);
    KTEST_ASSERT(secureboot_parse_boot("secureboot=require=1", &policy,
                                       &present) == -UAPI_EINVAL);

    pr_info("m34: policy tokens off/detect/require parsed, malformed rejected");
}

void m34_test_evaluate(void)
{
    static const enum secureboot_policy policies[] = {
        SECUREBOOT_POLICY_OFF,
        SECUREBOOT_POLICY_DETECT,
        SECUREBOOT_POLICY_REQUIRE,
    };
    static const enum secureboot_state states[] = {
        SECUREBOOT_UNSUPPORTED,
        SECUREBOOT_INACTIVE,
        SECUREBOOT_SETUP,
        SECUREBOOT_ACTIVE,
        SECUREBOOT_ERROR,
    };
    const struct secureboot_stats *stats = secureboot_get_stats();
    uint64_t checks = stats->policy_checks;
    uint64_t denials = stats->denials;
    uint64_t evaluated = 0;

    for (size_t policy_index = 0;
         policy_index < sizeof(policies) / sizeof(policies[0]);
         policy_index++) {
        for (size_t state_index = 0;
             state_index < sizeof(states) / sizeof(states[0]);
             state_index++) {
            enum secureboot_decision decision =
                secureboot_evaluate(policies[policy_index],
                                    states[state_index]);

            if (policies[policy_index] == SECUREBOOT_POLICY_OFF) {
                KTEST_ASSERT(decision == SECUREBOOT_DISABLED);
            } else if (states[state_index] == SECUREBOOT_ACTIVE) {
                KTEST_ASSERT(decision == SECUREBOOT_BOOT_ACTIVE);
            } else if (policies[policy_index] ==
                       SECUREBOOT_POLICY_REQUIRE) {
                KTEST_ASSERT(decision == SECUREBOOT_BOOT_DENIED);
            } else {
                KTEST_ASSERT(decision == SECUREBOOT_BOOT_INACTIVE);
            }
            evaluated++;
        }
    }

    KTEST_ASSERT(evaluated == 15u);
    KTEST_ASSERT(stats->policy_checks == checks + evaluated);
    /* One require denial for each of the four non-active states. */
    KTEST_ASSERT(stats->denials == denials + 4u);

    pr_info("m34: policy matrix evaluations=%llu required-denials=4",
            (unsigned long long)evaluated);
}

void m34_test_state(void)
{
    const struct secureboot_stats *stats = secureboot_get_stats();
    enum secureboot_state state = secureboot_get_state();
    enum secureboot_policy parsed_policy;
    bool parsed_present;
    bool uefi = boot_firmware_type() == LIMINE_FIRMWARE_TYPE_EFI64 ||
                boot_firmware_type() == LIMINE_FIRMWARE_TYPE_EFI32;

    KTEST_ASSERT(stats->probes == 1u);
    KTEST_ASSERT(stats->state == (uint32_t)state);
    KTEST_ASSERT(stats->policy == (uint32_t)secureboot_get_policy());
    KTEST_ASSERT(secureboot_parse_boot(boot_cmdline(), &parsed_policy,
                                       &parsed_present) == 0);
    KTEST_ASSERT(parsed_present == secureboot_policy_present());
    if (!parsed_present) {
        KTEST_ASSERT(secureboot_get_policy() == SECUREBOOT_POLICY_DETECT);
    }

    if (!uefi) {
        KTEST_ASSERT(state == SECUREBOOT_UNSUPPORTED);
        KTEST_ASSERT(!stats->system_table);
        KTEST_ASSERT(!stats->variable_access);
        KTEST_ASSERT(!secureboot_is_active());
    } else {
        KTEST_ASSERT(stats->system_table);
        KTEST_ASSERT(stats->runtime_services);
        if (state != SECUREBOOT_ERROR) {
            KTEST_ASSERT(stats->variable_access);
        }
        if (state == SECUREBOOT_ACTIVE) {
            KTEST_ASSERT(stats->secure_boot);
            KTEST_ASSERT(!stats->setup_mode);
            KTEST_ASSERT(secureboot_is_active());
            KTEST_ASSERT(secureboot_variable_access());
        } else {
            KTEST_ASSERT(!stats->secure_boot || state == SECUREBOOT_ERROR);
            KTEST_ASSERT(!secureboot_is_active());
        }
        if (state == SECUREBOOT_SETUP) {
            KTEST_ASSERT(stats->setup_mode);
            KTEST_ASSERT(!stats->secure_boot);
        }
    }

    KTEST_ASSERT(secureboot_state_name(SECUREBOOT_UNSUPPORTED) != NULL);
    KTEST_ASSERT(strcmp(secureboot_state_name(SECUREBOOT_ACTIVE),
                        "active") == 0);
    KTEST_ASSERT(strcmp(secureboot_policy_name(SECUREBOOT_POLICY_REQUIRE),
                        "require") == 0);
    KTEST_ASSERT(strcmp(secureboot_decision_name(SECUREBOOT_BOOT_DENIED),
                        "denied") == 0);

    pr_info("m34: firmware=%s state=%s variables=%u policy=%s",
            boot_firmware_name(), secureboot_state_name(state),
            stats->variable_access ? 1u : 0u,
            secureboot_policy_name(secureboot_get_policy()));
}

void m34_test_audit(void)
{
    enum secureboot_policy original = secureboot_get_policy();
    enum secureboot_state state = secureboot_get_state();
    const struct secureboot_stats *stats = secureboot_get_stats();
    struct audit_record record;
    uint64_t sequence;
    uint64_t denials;

    sequence = audit_sequence();
    KTEST_ASSERT(secureboot_apply_boot(boot_cmdline()) == 0);
    KTEST_ASSERT(m34_find_audit(sequence, AUDIT_TYPE_SECUREBOOT_STATE, 0,
                                &record));
    KTEST_ASSERT(record.detail == (uint64_t)original);
    KTEST_ASSERT(((record.subject >> 16) & 0xffffu) ==
                 (uint64_t)original);

    sequence = audit_sequence();
    KTEST_ASSERT(secureboot_apply_boot("secureboot=bogus") == -UAPI_EINVAL);
    KTEST_ASSERT(audit_sequence() == sequence);
    KTEST_ASSERT(secureboot_get_policy() == original);

    if (state != SECUREBOOT_ACTIVE) {
        denials = stats->denials;
        sequence = audit_sequence();
        KTEST_ASSERT(secureboot_apply_boot("secureboot=require") ==
                     -UAPI_EPERM);
        KTEST_ASSERT(stats->denials == denials + 1u);
        KTEST_ASSERT(m34_find_audit(sequence, AUDIT_TYPE_SECUREBOOT_DENIED,
                                    -UAPI_EPERM, &record));
        KTEST_ASSERT(secureboot_get_policy() == SECUREBOOT_POLICY_REQUIRE);
        KTEST_ASSERT(secureboot_apply_boot(boot_cmdline()) == 0);
    } else {
        KTEST_ASSERT(secureboot_apply_boot("secureboot=require") == 0);
        KTEST_ASSERT(secureboot_apply_boot(boot_cmdline()) == 0);
    }
    KTEST_ASSERT(secureboot_get_policy() == original);

    pr_info("m34: secureboot state audited; require fail-closed path exercised");
}

void m34_test_lockdown(void)
{
    enum secureboot_state state = secureboot_get_state();

    if (state == SECUREBOOT_ACTIVE) {
        KTEST_ASSERT(lockdown_get() >= LOCKDOWN_INTEGRITY);
        KTEST_ASSERT(!lockdown_module_load_permitted());
        pr_info("m34: active Secure Boot raised lockdown to %d",
                (int)lockdown_get());
    } else {
        KTEST_ASSERT(!secureboot_is_active());
        pr_info("m34: Secure Boot not active; no integrity lockdown asserted");
    }
}

void m34_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M49_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_get_stats()->cfi_denials == 0u);

    pr_info("m34: syscall table unchanged count=%u abi=%u cfi-denials=0",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX);
}
