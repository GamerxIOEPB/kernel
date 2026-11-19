#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m39_tests.h>
#include <kernel/microcode.h>
#include <kernel/percpu.h>
#include <kernel/string.h>
#include <kernel/syscall.h>

void m39_test_discovery(void)
{
    const struct microcode_info *info = microcode_get_info();
    const struct cpu_info *cpu = cpu_get_info();
    uint64_t minimum = 0;
    enum microcode_status status = MICROCODE_STATUS_UNKNOWN;
    bool intel = strcmp(cpu->vendor, "GenuineIntel") == 0;
    bool known;

    KTEST_ASSERT(info != NULL);
    KTEST_ASSERT(strcmp(info->vendor, cpu->vendor) == 0);
    KTEST_ASSERT(info->family == cpu->family);
    KTEST_ASSERT(info->model == cpu->model);
    KTEST_ASSERT(info->stepping == cpu->stepping);
    KTEST_ASSERT(info->cpus_checked >= 1u);
    KTEST_ASSERT(info->cpus_checked <= KERNEL_MAX_CPUS);
    KTEST_ASSERT(info->cpus_checked == percpu_online_count());
    KTEST_ASSERT(info->cpus_below_minimum <= info->cpus_checked);
    KTEST_ASSERT(info->cpus_unknown <= info->cpus_checked);

    known = microcode_evaluate(cpu->family, cpu->model, cpu->stepping,
                               info->revision, &minimum, &status);
    if (!intel) {
        KTEST_ASSERT(!info->supported);
        KTEST_ASSERT(!info->model_known);
        KTEST_ASSERT(info->status == MICROCODE_STATUS_UNSUPPORTED);
    } else if (info->revision != 0 || info->override_active) {
        KTEST_ASSERT(info->supported);
        KTEST_ASSERT(known == info->model_known);
        if (known) {
            KTEST_ASSERT(info->minimum == minimum);
            KTEST_ASSERT(info->status == status);
        } else {
            KTEST_ASSERT(info->status == MICROCODE_STATUS_UNKNOWN);
        }
    } else {
        KTEST_ASSERT(!info->supported);
        KTEST_ASSERT(info->status == MICROCODE_STATUS_UNKNOWN);
    }

    KTEST_ASSERT(strlen(microcode_status_name(info->status)) != 0);
    pr_info("m39: microcode discovery vendor=\"%s\" family=%u model=%u stepping=%u revision=0x%llx supported=%s known=%s status=%s cpus=%u",
            info->vendor, (unsigned int)info->family,
            (unsigned int)info->model, (unsigned int)info->stepping,
            (unsigned long long)info->revision,
            cpu_bool_string(info->supported),
            cpu_bool_string(info->model_known),
            microcode_status_name(info->status),
            (unsigned int)info->cpus_checked);
}

void m39_test_policy(void)
{
    enum microcode_policy policy = MICROCODE_POLICY_WARN;
    bool present = true;

    KTEST_ASSERT(microcode_parse_boot("", &policy, &present) == 0);
    KTEST_ASSERT(!present);
    KTEST_ASSERT(policy == MICROCODE_POLICY_WARN);

    KTEST_ASSERT(microcode_parse_boot("microcode=off", &policy, &present) == 0);
    KTEST_ASSERT(present);
    KTEST_ASSERT(policy == MICROCODE_POLICY_OFF);

    KTEST_ASSERT(microcode_parse_boot("console=ttyS0 microcode=warn lockdown=integrity",
                                      &policy, &present) == 0);
    KTEST_ASSERT(present);
    KTEST_ASSERT(policy == MICROCODE_POLICY_WARN);

    KTEST_ASSERT(microcode_parse_boot("microcode=off microcode=require",
                                      &policy, &present) == 0);
    KTEST_ASSERT(present);
    KTEST_ASSERT(policy == MICROCODE_POLICY_REQUIRE);

    KTEST_ASSERT(microcode_parse_boot("microcode=maybe", &policy, &present) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(microcode_parse_boot("microcode=", &policy, &present) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(microcode_parse_boot("microcode=OFF", &policy, &present) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(microcode_parse_boot("microcode=requirex", &policy,
                                      &present) == -UAPI_EINVAL);
    KTEST_ASSERT(microcode_parse_boot(NULL, &policy, &present) ==
                 -UAPI_EINVAL);

    KTEST_ASSERT(strcmp(microcode_policy_name(MICROCODE_POLICY_OFF), "off") ==
                 0);
    KTEST_ASSERT(strcmp(microcode_policy_name(MICROCODE_POLICY_WARN),
                        "warn") == 0);
    KTEST_ASSERT(strcmp(microcode_policy_name(MICROCODE_POLICY_REQUIRE),
                        "require") == 0);
    KTEST_ASSERT(strcmp(microcode_status_name(MICROCODE_STATUS_OK), "ok") ==
                 0);
    KTEST_ASSERT(strcmp(microcode_status_name(
                            MICROCODE_STATUS_BELOW_MINIMUM),
                        "below-minimum") == 0);

    pr_info("m39: microcode policy tokens off/warn/require parsed, malformed rejected");
}

void m39_test_minimum(void)
{
    const struct microcode_info *info = microcode_get_info();
    const struct cpu_info *cpu = cpu_get_info();
    uint64_t minimum = 0;
    enum microcode_status status = MICROCODE_STATUS_UNKNOWN;
    bool intel = strcmp(cpu->vendor, "GenuineIntel") == 0;
    bool override_active = info->override_active;
    uint64_t revision = info->revision;
    bool below = false;
    bool at_floor = false;
    bool restored = false;

    KTEST_ASSERT(microcode_evaluate(6u, 0x8Eu, 9u, 0xF6u, &minimum, &status));
    KTEST_ASSERT(minimum == 0xF6u);
    KTEST_ASSERT(status == MICROCODE_STATUS_OK);

    KTEST_ASSERT(microcode_evaluate(6u, 0x8Eu, 9u, 0xF5u, &minimum, &status));
    KTEST_ASSERT(minimum == 0xF6u);
    KTEST_ASSERT(status == MICROCODE_STATUS_BELOW_MINIMUM);

    KTEST_ASSERT(microcode_evaluate(6u, 0x8Eu, 9u, 0x100u, &minimum,
                                    &status));
    KTEST_ASSERT(status == MICROCODE_STATUS_OK);

    KTEST_ASSERT(microcode_evaluate(6u, 0x8Eu, 0x0Cu, 0xF6u, &minimum,
                                    &status));
    KTEST_ASSERT(minimum == 0x100u);
    KTEST_ASSERT(status == MICROCODE_STATUS_BELOW_MINIMUM);

    KTEST_ASSERT(microcode_evaluate(6u, 0x8Eu, 0x99u, 0xF6u, &minimum,
                                    &status));
    KTEST_ASSERT(minimum == 0xF6u);
    KTEST_ASSERT(status == MICROCODE_STATUS_OK);

    KTEST_ASSERT(microcode_evaluate(6u, 0x9Eu, 0x0Du, 0x104u, &minimum,
                                    &status));
    KTEST_ASSERT(minimum == 0x104u);
    KTEST_ASSERT(status == MICROCODE_STATUS_OK);

    KTEST_ASSERT(!microcode_evaluate(6u, 0x1234u, 0u, 1u, &minimum,
                                     &status));
    KTEST_ASSERT(minimum == 0u);
    KTEST_ASSERT(status == MICROCODE_STATUS_UNKNOWN);

    /*
     * Exercise the override path only when the current model is in the table:
     * an unknown model remains UNKNOWN for every revision by design.
     */
    if (intel && info->model_known) {
        microcode_test_set_revision(true, 0u);
        below = info->override_active &&
                info->status == MICROCODE_STATUS_BELOW_MINIMUM;
        microcode_test_set_revision(true, info->minimum);
        at_floor = info->override_active &&
                   info->status == MICROCODE_STATUS_OK;
        microcode_test_set_revision(false, 0u);
        restored = !info->override_active && info->revision == revision &&
                   info->override_active == override_active;
    } else {
        restored = true;
    }

    KTEST_ASSERT(below || !(intel && info->model_known));
    KTEST_ASSERT(at_floor || !(intel && info->model_known));
    KTEST_ASSERT(restored);

    pr_info("m39: microcode minimum below=%s floor=%s override=restored",
            cpu_bool_string(below), cpu_bool_string(at_floor));
}

void m39_test_report(void)
{
    const struct microcode_info *info = microcode_get_info();
    uint64_t sequence = audit_sequence();
    uint64_t revision = info->revision;
    uint64_t minimum = info->minimum;
    enum microcode_status status = info->status;
    enum microcode_policy policy = info->policy;

    microcode_report();
    microcode_report();

    KTEST_ASSERT(audit_sequence() == sequence);
    KTEST_ASSERT(info->revision == revision);
    KTEST_ASSERT(info->minimum == minimum);
    KTEST_ASSERT(info->status == status);
    KTEST_ASSERT(info->policy == policy);
    KTEST_ASSERT(strcmp(microcode_policy_name(policy),
                        microcode_policy_name(info->policy)) == 0);

    pr_info("m39: microcode report revision=0x%llx status=%s policy=%s cpus=%u audit=%llu",
            (unsigned long long)info->revision,
            microcode_status_name(info->status),
            microcode_policy_name(info->policy),
            (unsigned int)info->cpus_checked,
            (unsigned long long)sequence);
}

void m39_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M42_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M39_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_AUDIT_STREAM));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));

    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0u);
    }

    pr_info("m39: syscall table unchanged count=%u abi=%u",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX);
}
