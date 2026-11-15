#ifndef KERNEL_SECUREBOOT_H
#define KERNEL_SECUREBOOT_H

#include <stdbool.h>
#include <stdint.h>

/*
 * M34 UEFI Secure Boot discovery and boot policy.
 *
 * The firmware state is sampled once, before paging_init() replaces the
 * firmware page tables. EFI runtime services live at firmware physical
 * addresses and are not guaranteed to remain callable once the kernel owns
 * its direct map, so the kernel keeps the sampled booleans, not a live
 * service pointer.
 */
enum secureboot_state {
    SECUREBOOT_UNSUPPORTED = 0,
    SECUREBOOT_INACTIVE = 1,
    SECUREBOOT_SETUP = 2,
    SECUREBOOT_ACTIVE = 3,
    SECUREBOOT_ERROR = 4,
};

enum secureboot_policy {
    SECUREBOOT_POLICY_OFF = 0,
    SECUREBOOT_POLICY_DETECT = 1,
    SECUREBOOT_POLICY_REQUIRE = 2,
};

enum secureboot_decision {
    SECUREBOOT_DISABLED = 0,
    SECUREBOOT_BOOT_INACTIVE = 1,
    SECUREBOOT_BOOT_ACTIVE = 2,
    SECUREBOOT_BOOT_DENIED = 3,
};

struct secureboot_stats {
    uint64_t probes;
    uint64_t variable_reads;
    uint64_t variable_failures;
    uint64_t policy_checks;
    uint64_t denials;
    uint32_t state;
    uint32_t policy;
    bool system_table;
    bool runtime_services;
    bool variable_access;
    bool secure_boot;
    bool setup_mode;
    bool audit_mode;
    bool deployed_mode;
};

/*
 * Sample the UEFI SecureBoot/SetupMode/AuditMode/DeployedMode variables.
 * Must run while the firmware page tables are still active (after
 * boot_snapshot(), before paging_init()). A non-UEFI boot records
 * SECUREBOOT_UNSUPPORTED without touching firmware.
 */
void secureboot_probe(void);

/* Side-effect-free parser for "secureboot=off|detect|require" tokens. */
int secureboot_parse_boot(const char *cmdline, enum secureboot_policy *policy,
                          bool *present);

/*
 * Pure classification of a policy against an observed state. The boot path
 * uses this so the fail-closed decision is testable without panicking.
 */
enum secureboot_decision secureboot_evaluate(enum secureboot_policy policy,
                                             enum secureboot_state state);

/*
 * Apply the boot policy. Active Secure Boot raises lockdown to integrity.
 * SECUREBOOT_POLICY_REQUIRE returns -EPERM when firmware is not in user mode;
 * the caller converts that into a fail-closed panic. Returns -EINVAL for a
 * malformed policy token.
 */
int secureboot_apply_boot(const char *cmdline);

enum secureboot_state secureboot_get_state(void);
enum secureboot_policy secureboot_get_policy(void);
bool secureboot_policy_present(void);
bool secureboot_is_active(void);
bool secureboot_variable_access(void);
const struct secureboot_stats *secureboot_get_stats(void);

const char *secureboot_state_name(enum secureboot_state state);
const char *secureboot_policy_name(enum secureboot_policy policy);
const char *secureboot_decision_name(enum secureboot_decision decision);

void secureboot_report(void);

#endif /* KERNEL_SECUREBOOT_H */
