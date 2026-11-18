#ifndef KERNEL_MICROCODE_H
#define KERNEL_MICROCODE_H

#include <stdbool.h>
#include <stdint.h>

#define MSR_IA32_BIOS_SIGN_ID 0x0000008Bu

enum microcode_policy {
    MICROCODE_POLICY_OFF = 0,
    MICROCODE_POLICY_WARN,
    MICROCODE_POLICY_REQUIRE,
};

enum microcode_status {
    MICROCODE_STATUS_UNKNOWN = 0,
    MICROCODE_STATUS_UNSUPPORTED,
    MICROCODE_STATUS_BELOW_MINIMUM,
    MICROCODE_STATUS_OK,
};

/*
 * M39 records the revision the platform reports and compares it with a small
 * model table. It never loads microcode and never treats an unknown model as
 * patched: MICROCODE_STATUS_UNKNOWN is a distinct, fail-closed state when the
 * boot policy is "require".
 */
struct microcode_info {
    char vendor[13];
    uint32_t family;
    uint32_t model;
    uint32_t stepping;
    uint64_t revision;
    uint64_t minimum;
    bool supported;
    bool model_known;
    bool override_active;
    enum microcode_status status;
    enum microcode_policy policy;
    uint32_t cpus_checked;
    uint32_t cpus_below_minimum;
    uint32_t cpus_unknown;
    uint32_t revision_mismatches;
};

void microcode_init(void);
int microcode_parse_boot(const char *cmdline, enum microcode_policy *policy,
                         bool *present);
int microcode_apply_boot(const char *cmdline);
void microcode_observe_cpu(uint32_t index);
void microcode_verify_all(void);
void microcode_report(void);
const struct microcode_info *microcode_get_info(void);
uint64_t microcode_read_revision(void);
const char *microcode_policy_name(enum microcode_policy policy);
const char *microcode_status_name(enum microcode_status status);

/*
 * Pure table evaluation, used by the policy path and the M39 self-tests.
 * Returns true when the family/model/stepping matches the table; *status is
 * still set for unknown models so callers can report the fallback.
 */
bool microcode_evaluate(uint32_t family, uint32_t model, uint32_t stepping,
                        uint64_t revision, uint64_t *minimum,
                        enum microcode_status *status);

/* Self-test helper: replace the BSP revision without touching hardware. */
void microcode_test_set_revision(bool present, uint64_t revision);

#endif /* KERNEL_MICROCODE_H */
