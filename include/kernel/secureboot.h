#ifndef KERNEL_SECUREBOOT_H
#define KERNEL_SECUREBOOT_H

#include <stdbool.h>
#include <stddef.h>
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
    SECUREBOOT_POLICY_PRODUCTION = 3,
};

enum secureboot_decision {
    SECUREBOOT_DISABLED = 0,
    SECUREBOOT_BOOT_INACTIVE = 1,
    SECUREBOOT_BOOT_ACTIVE = 2,
    SECUREBOOT_BOOT_DENIED = 3,
};

/*
 * M46 production key handling. The build compiles exactly one expected UEFI
 * anchor certificate fingerprint. At boot the kernel compares it with the
 * X.509 certificates enrolled in the firmware db; a production-only policy
 * additionally requires the build itself to be a production build.
 */
enum secureboot_anchor {
    SECUREBOOT_ANCHOR_UNKNOWN = 0,
    SECUREBOOT_ANCHOR_TEST = 1,
    SECUREBOOT_ANCHOR_PRODUCTION = 2,
};

struct secureboot_stats {
    uint64_t probes;
    uint64_t variable_reads;
    uint64_t variable_failures;
    uint64_t policy_checks;
    uint64_t denials;
    uint64_t db_reads;
    uint64_t db_entries;
    uint32_t state;
    uint32_t policy;
    uint32_t anchor;
    uint32_t anchor_kind;
    bool system_table;
    bool runtime_services;
    bool variable_access;
    bool secure_boot;
    bool setup_mode;
    bool audit_mode;
    bool deployed_mode;
    bool db_access;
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
 * SECUREBOOT_POLICY_PRODUCTION additionally requires an active platform whose
 * db contains the compiled production anchor. The caller converts either
 * denial into a fail-closed panic. Returns -EINVAL for a malformed token.
 */
int secureboot_apply_boot(const char *cmdline);

/*
 * Pure anchor classification used by the probe and by the self-tests. The
 * observed anchor is only meaningful when Secure Boot is active and the
 * compiled fingerprint was found in db.
 */
enum secureboot_anchor secureboot_classify_anchor(bool active, bool matched);
enum secureboot_decision secureboot_evaluate_anchor(
    enum secureboot_policy policy, enum secureboot_state state,
    enum secureboot_anchor anchor);

enum secureboot_state secureboot_get_state(void);
enum secureboot_policy secureboot_get_policy(void);
enum secureboot_anchor secureboot_get_anchor(void);
enum secureboot_anchor secureboot_anchor_kind(void);
const uint8_t *secureboot_anchor_fingerprint(size_t *length);
const char *secureboot_anchor_subject(void);
const char *secureboot_denial_reason(void);
bool secureboot_policy_present(void);
bool secureboot_is_active(void);
bool secureboot_variable_access(void);
const struct secureboot_stats *secureboot_get_stats(void);

const char *secureboot_state_name(enum secureboot_state state);
const char *secureboot_policy_name(enum secureboot_policy policy);
const char *secureboot_anchor_name(enum secureboot_anchor anchor);
const char *secureboot_decision_name(enum secureboot_decision decision);

void secureboot_report(void);

#endif /* KERNEL_SECUREBOOT_H */
