#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/boot.h>
#include <kernel/config.h>
#include <kernel/cpu.h>
#include <kernel/log.h>
#include <kernel/microcode.h>
#include <kernel/panic.h>
#include <kernel/percpu.h>
#include <kernel/string.h>

#define MICROCODE_TOKEN_PREFIX "microcode="
#define MICROCODE_TOKEN_PREFIX_LENGTH 10u
#define MICROCODE_TEST_TOKEN_PREFIX "microcode_test_revision="
#define MICROCODE_TEST_TOKEN_PREFIX_LENGTH 24u

struct microcode_model {
    uint32_t family;
    uint32_t model;
    uint32_t stepping;
    uint64_t minimum;
    const char *name;
};

/*
 * Recorded revision floors for the Intel families this project can boot on.
 * The values are derived from the intel-ucode package present on the recording
 * host (revision field at offset 4 of each 06-<model>-<stepping> blob) and are
 * a project floor, not an Intel support statement. The 0xff stepping entries
 * are conservative fallbacks for steppings not listed explicitly.
 */
static const struct microcode_model microcode_models[] = {
    {6u, 0x4Eu, 0xFFu, 0xF0u, "Skylake-U/Y"},
    {6u, 0x5Eu, 0xFFu, 0xF0u, "Skylake-S/H"},
    {6u, 0x8Eu, 0x09u, 0xF6u, "Kaby Lake"},
    {6u, 0x8Eu, 0x0Au, 0xF6u, "Kaby Lake"},
    {6u, 0x8Eu, 0x0Bu, 0xF6u, "Kaby Lake"},
    {6u, 0x8Eu, 0x0Cu, 0x100u, "Kaby Lake"},
    {6u, 0x8Eu, 0xFFu, 0xF6u, "Kaby Lake"},
    {6u, 0x9Eu, 0x09u, 0xF8u, "Coffee Lake"},
    {6u, 0x9Eu, 0x0Au, 0xFAu, "Coffee Lake"},
    {6u, 0x9Eu, 0x0Bu, 0xF6u, "Coffee Lake"},
    {6u, 0x9Eu, 0x0Cu, 0xF8u, "Coffee Lake"},
    {6u, 0x9Eu, 0x0Du, 0x104u, "Coffee Lake"},
    {6u, 0x9Eu, 0xFFu, 0xF6u, "Coffee Lake"},
    {6u, 0xA6u, 0x00u, 0x102u, "Comet Lake"},
    {6u, 0xA6u, 0x01u, 0x100u, "Comet Lake"},
    {6u, 0xA6u, 0xFFu, 0x100u, "Comet Lake"},
};

struct microcode_cpu_record {
    uint64_t revision;
    enum microcode_status status;
    bool valid;
};

static const struct microcode_model *microcode_model_lookup(
    uint32_t family, uint32_t model, uint32_t stepping)
{
    const struct microcode_model *fallback = NULL;

    for (size_t i = 0;
         i < sizeof(microcode_models) / sizeof(microcode_models[0]); i++) {
        const struct microcode_model *entry = &microcode_models[i];

        if (entry->family != family || entry->model != model) {
            continue;
        }
        if (entry->stepping == stepping) {
            return entry;
        }
        if (entry->stepping == 0xFFu) {
            fallback = entry;
        }
    }
    return fallback;
}

static bool microcode_vendor_supported(void)
{
    const struct cpu_info *cpu = cpu_get_info();

    return cpu != NULL && strcmp(cpu->vendor, "GenuineIntel") == 0;
}

#if CONFIG_SELFTEST
static bool microcode_parse_hex(const char *text, size_t length,
                                uint64_t *value)
{
    uint64_t result = 0;
    size_t position = 0;

    if (text == NULL || value == NULL || length == 0u) {
        return false;
    }
    if (length > 2u && text[0] == '0' &&
        (text[1] == 'x' || text[1] == 'X')) {
        position = 2u;
    }
    if (position == length) {
        return false;
    }
    for (; position < length; position++) {
        uint32_t digit;
        char character = text[position];

        if (character >= '0' && character <= '9') {
            digit = (uint32_t)(character - '0');
        } else if (character >= 'a' && character <= 'f') {
            digit = 10u + (uint32_t)(character - 'a');
        } else if (character >= 'A' && character <= 'F') {
            digit = 10u + (uint32_t)(character - 'A');
        } else {
            return false;
        }
        if (result > (UINT64_MAX >> 4)) {
            return false;
        }
        result = (result << 4) | digit;
    }
    *value = result;
    return true;
}
#endif /* CONFIG_SELFTEST */

static bool microcode_parse_policy_value(const char *text, size_t length,
                                         enum microcode_policy *policy)
{
    if (length == 3u && strncmp(text, "off", 3u) == 0) {
        *policy = MICROCODE_POLICY_OFF;
        return true;
    }
    if (length == 4u && strncmp(text, "warn", 4u) == 0) {
        *policy = MICROCODE_POLICY_WARN;
        return true;
    }
    if (length == 7u && strncmp(text, "require", 7u) == 0) {
        *policy = MICROCODE_POLICY_REQUIRE;
        return true;
    }
    return false;
}

#if CONFIG_SELFTEST
static bool microcode_parse_test_revision(const char *cmdline, bool *present,
                                          uint64_t *revision)
{
    size_t position = 0;

    *present = false;
    *revision = 0;
    if (cmdline == NULL) {
        return true;
    }
    while (cmdline[position] != '\0') {
        size_t start;
        size_t end;

        while (cmdline[position] == ' ' || cmdline[position] == '\t' ||
               cmdline[position] == '\n' || cmdline[position] == '\r') {
            position++;
        }
        start = position;
        while (cmdline[position] != '\0' && cmdline[position] != ' ' &&
               cmdline[position] != '\t' && cmdline[position] != '\n' &&
               cmdline[position] != '\r') {
            position++;
        }
        end = position;
        if (end - start < MICROCODE_TEST_TOKEN_PREFIX_LENGTH ||
            strncmp(&cmdline[start], MICROCODE_TEST_TOKEN_PREFIX,
                    MICROCODE_TEST_TOKEN_PREFIX_LENGTH) != 0) {
            continue;
        }
        if (!microcode_parse_hex(
                &cmdline[start + MICROCODE_TEST_TOKEN_PREFIX_LENGTH],
                end - start - MICROCODE_TEST_TOKEN_PREFIX_LENGTH, revision)) {
            return false;
        }
        *present = true;
    }
    return true;
}
#endif /* CONFIG_SELFTEST */

int microcode_parse_boot(const char *cmdline, enum microcode_policy *policy,
                         bool *present)
{
    size_t position = 0;

    if (cmdline == NULL || policy == NULL || present == NULL) {
        return -UAPI_EINVAL;
    }
    *policy = MICROCODE_POLICY_WARN;
    *present = false;

    while (cmdline[position] != '\0') {
        size_t start;
        size_t end;
        size_t length;

        while (cmdline[position] == ' ' || cmdline[position] == '\t' ||
               cmdline[position] == '\n' || cmdline[position] == '\r') {
            position++;
        }
        start = position;
        while (cmdline[position] != '\0' && cmdline[position] != ' ' &&
               cmdline[position] != '\t' && cmdline[position] != '\n' &&
               cmdline[position] != '\r') {
            position++;
        }
        end = position;
        length = end - start;
        if (length < MICROCODE_TOKEN_PREFIX_LENGTH ||
            strncmp(&cmdline[start], MICROCODE_TOKEN_PREFIX,
                    MICROCODE_TOKEN_PREFIX_LENGTH) != 0) {
            continue;
        }
        if (!microcode_parse_policy_value(
                &cmdline[start + MICROCODE_TOKEN_PREFIX_LENGTH],
                length - MICROCODE_TOKEN_PREFIX_LENGTH, policy)) {
            return -UAPI_EINVAL;
        }
        *present = true;
    }
    return 0;
}

uint64_t microcode_read_revision(void)
{
    if (!microcode_vendor_supported()) {
        return 0;
    }

    /*
     * Intel's documented detection sequence: clear the signature MSR, execute
     * CPUID.1, then read the revision the platform loaded. It does not load
     * microcode; an unreadable or zero value remains unknown.
     */
    cpu_write_msr(MSR_IA32_BIOS_SIGN_ID, 0);
    cpu_serialize();
    (void)cpu_cpuid(1u, 0u);
    /*
     * Intel reports the loaded revision in bits 63:32 of the signature MSR.
     * Bits 31:0 are not the revision and must not be reported or compared.
     */
    return cpu_read_msr(MSR_IA32_BIOS_SIGN_ID) >> 32;
}

bool microcode_evaluate(uint32_t family, uint32_t model, uint32_t stepping,
                        uint64_t revision, uint64_t *minimum,
                        enum microcode_status *status)
{
    const struct microcode_model *entry =
        microcode_model_lookup(family, model, stepping);

    if (entry == NULL) {
        if (minimum != NULL) {
            *minimum = 0;
        }
        if (status != NULL) {
            *status = MICROCODE_STATUS_UNKNOWN;
        }
        return false;
    }
    if (minimum != NULL) {
        *minimum = entry->minimum;
    }
    if (status != NULL) {
        *status = revision >= entry->minimum ?
                  MICROCODE_STATUS_OK : MICROCODE_STATUS_BELOW_MINIMUM;
    }
    return true;
}

const char *microcode_policy_name(enum microcode_policy policy)
{
    switch (policy) {
    case MICROCODE_POLICY_OFF:
        return "off";
    case MICROCODE_POLICY_WARN:
        return "warn";
    case MICROCODE_POLICY_REQUIRE:
        return "require";
    default:
        return "invalid";
    }
}

const char *microcode_status_name(enum microcode_status status)
{
    switch (status) {
    case MICROCODE_STATUS_OK:
        return "ok";
    case MICROCODE_STATUS_BELOW_MINIMUM:
        return "below-minimum";
    case MICROCODE_STATUS_UNSUPPORTED:
        return "unsupported";
    case MICROCODE_STATUS_UNKNOWN:
    default:
        return "unknown";
    }
}

static struct microcode_info detected;
static struct microcode_cpu_record cpu_records[KERNEL_MAX_CPUS];
static enum microcode_policy boot_policy = MICROCODE_POLICY_WARN;
static uint32_t bsp_index;
static uint32_t cpus_bad;
static bool initialized;
static bool test_override_present;
static uint64_t test_override_revision;

static uint64_t microcode_detail(void)
{
    uint64_t mismatch = (uint64_t)(detected.revision_mismatches & 0xFFu);
    uint64_t unknown = (uint64_t)(detected.cpus_unknown & 0xFFu);
    uint64_t below = (uint64_t)(detected.cpus_below_minimum & 0xFFu);

    return ((uint64_t)boot_policy << 32) | (mismatch << 24) |
           (unknown << 16) | (below << 8) | (uint32_t)detected.status;
}

static void microcode_record_cpu(uint32_t index, uint64_t revision,
                                 enum microcode_status status)
{
    if (index >= KERNEL_MAX_CPUS) {
        return;
    }
    cpu_records[index].revision = revision;
    cpu_records[index].status = status;
    cpu_records[index].valid = true;
}

static void microcode_recount(void)
{
    uint32_t checked = 0;
    uint32_t below = 0;
    uint32_t unknown = 0;
    uint32_t mismatches = 0;
    uint32_t bad = 0;
    uint64_t reference = 0;

    if (bsp_index < KERNEL_MAX_CPUS && cpu_records[bsp_index].valid) {
        reference = cpu_records[bsp_index].revision;
    }

    for (uint32_t i = 0; i < KERNEL_MAX_CPUS; i++) {
        if (!cpu_records[i].valid) {
            continue;
        }
        checked++;
        if (cpu_records[i].status == MICROCODE_STATUS_BELOW_MINIMUM) {
            below++;
        } else if (cpu_records[i].status == MICROCODE_STATUS_UNKNOWN) {
            unknown++;
        }
        if (cpu_records[i].status != MICROCODE_STATUS_OK) {
            bad++;
        }
        if (i != bsp_index && cpu_records[i].revision != reference) {
            mismatches++;
        }
    }

    detected.cpus_checked = checked;
    detected.cpus_below_minimum = below;
    detected.cpus_unknown = unknown;
    detected.revision_mismatches = mismatches;
    cpus_bad = bad;
}

static void microcode_refresh_bsp(void)
{
    const struct cpu_info *cpu = cpu_get_info();
    uint64_t revision = 0;
    uint64_t minimum = 0;
    enum microcode_status status = MICROCODE_STATUS_UNKNOWN;
    bool model_known = false;
    bool supported = false;

    memset(&detected, 0, sizeof(detected));
    detected.family = cpu->family;
    detected.model = cpu->model;
    detected.stepping = cpu->stepping;
    strlcpy(detected.vendor, cpu->vendor, sizeof(detected.vendor));
    detected.policy = boot_policy;
    detected.override_active = test_override_present;

    if (!microcode_vendor_supported()) {
        status = MICROCODE_STATUS_UNSUPPORTED;
        microcode_record_cpu(bsp_index, 0, status);
        detected.status = status;
        microcode_recount();
        return;
    }

    revision = test_override_present ? test_override_revision :
               microcode_read_revision();
    model_known = microcode_evaluate(detected.family, detected.model,
                                     detected.stepping, revision,
                                     &minimum, &status);
    if (revision == 0 && !test_override_present) {
        status = MICROCODE_STATUS_UNKNOWN;
        supported = false;
    } else {
        supported = true;
    }

    detected.revision = revision;
    detected.minimum = minimum;
    detected.model_known = model_known;
    detected.supported = supported;
    detected.status = status;
    microcode_record_cpu(bsp_index, revision, status);
    microcode_recount();
}

void microcode_init(void)
{
    bool present = false;
    uint64_t revision = 0;

    memset(&detected, 0, sizeof(detected));
    memset(cpu_records, 0, sizeof(cpu_records));
    boot_policy = MICROCODE_POLICY_WARN;
    bsp_index = percpu_index();
    if (bsp_index >= KERNEL_MAX_CPUS) {
        bsp_index = 0;
    }
    cpus_bad = 0;
    test_override_present = false;
    test_override_revision = 0;
    initialized = true;

#if CONFIG_SELFTEST
    if (!microcode_parse_test_revision(boot_cmdline(), &present, &revision)) {
        pr_warn("microcode: ignoring an invalid test revision token");
    } else if (present) {
        test_override_present = true;
        test_override_revision = revision;
        pr_warn("microcode: self-test revision override active");
    }
#else
    (void)present;
    (void)revision;
#endif

    microcode_refresh_bsp();
}

void microcode_observe_cpu(uint32_t index)
{
    const struct cpu_info *cpu;
    uint64_t revision;
    uint64_t minimum = 0;
    enum microcode_status status = MICROCODE_STATUS_UNKNOWN;
    bool model_known;

    if (!initialized || index >= KERNEL_MAX_CPUS ||
        cpu_records[index].valid) {
        return;
    }
    cpu = cpu_get_info();

    if (!microcode_vendor_supported()) {
        microcode_record_cpu(index, 0, MICROCODE_STATUS_UNSUPPORTED);
        microcode_recount();
        return;
    }

    revision = test_override_present ? test_override_revision :
               microcode_read_revision();
    model_known = microcode_evaluate(cpu->family, cpu->model, cpu->stepping,
                                     revision, &minimum, &status);
    (void)model_known;
    if (revision == 0 && !test_override_present) {
        status = MICROCODE_STATUS_UNKNOWN;
    }
    microcode_record_cpu(index, revision, status);
    microcode_recount();
    if (status != MICROCODE_STATUS_OK) {
        /*
         * A bad AP must leave an audit trail even when the BSP is healthy;
         * the record carries the CPU index as the subject.
         */
        (void)audit_emit(AUDIT_TYPE_MICROCODE_STATE, (int32_t)status, index,
                         microcode_detail());
    }
}

void microcode_verify_all(void)
{
    if (!initialized) {
        return;
    }

    if (boot_policy == MICROCODE_POLICY_REQUIRE) {
        if (detected.cpus_checked == 0 ||
            detected.cpus_checked < percpu_online_count()) {
            kpanic("microcode: require policy but not every CPU reported a revision");
        }
        if (cpus_bad != 0) {
            kpanic("microcode: require policy but %u of %u CPUs are unknown or below the recorded floor",
                   (unsigned int)cpus_bad,
                   (unsigned int)detected.cpus_checked);
        }
        if (detected.revision_mismatches != 0) {
            kpanic("microcode: require policy but CPUs report mismatched revisions");
        }
    } else if (boot_policy == MICROCODE_POLICY_WARN && cpus_bad != 0) {
        pr_warn("microcode: %u of %u CPUs are unknown or below the recorded floor",
                (unsigned int)cpus_bad,
                (unsigned int)detected.cpus_checked);
    }

    (void)audit_emit(AUDIT_TYPE_MICROCODE_STATE, 0, detected.revision,
                     microcode_detail());
}

int microcode_apply_boot(const char *cmdline)
{
    enum microcode_policy requested;
    bool present;
    int status = microcode_parse_boot(cmdline, &requested, &present);

    if (status != 0) {
        pr_warn("microcode: ignoring an invalid boot parameter");
        return status;
    }
    if (present) {
        boot_policy = requested;
    }
    detected.policy = boot_policy;

    if (boot_policy == MICROCODE_POLICY_REQUIRE &&
        detected.status != MICROCODE_STATUS_OK) {
        (void)audit_emit(AUDIT_TYPE_MICROCODE_DENIED, -UAPI_EPERM,
                         detected.revision, microcode_detail());
        pr_error("microcode: require policy denied revision=0x%llx status=%s",
                 (unsigned long long)detected.revision,
                 microcode_status_name(detected.status));
        return -UAPI_EPERM;
    }

    if (boot_policy == MICROCODE_POLICY_WARN &&
        detected.status != MICROCODE_STATUS_OK) {
        pr_warn("microcode: revision=0x%llx status=%s; continuing under warn policy",
                (unsigned long long)detected.revision,
                microcode_status_name(detected.status));
    }

    (void)audit_emit(AUDIT_TYPE_MICROCODE_STATE, 0, detected.revision,
                     microcode_detail());
    return 0;
}

void microcode_test_set_revision(bool present, uint64_t revision)
{
    test_override_present = present;
    test_override_revision = revision;
    if (initialized) {
        microcode_refresh_bsp();
    }
}

const struct microcode_info *microcode_get_info(void)
{
    return &detected;
}

void microcode_report(void)
{
    pr_info("microcode: vendor=\"%s\" family=%u model=%u stepping=%u revision=0x%llx minimum=0x%llx",
            detected.vendor, (unsigned int)detected.family,
            (unsigned int)detected.model, (unsigned int)detected.stepping,
            (unsigned long long)detected.revision,
            (unsigned long long)detected.minimum);
    pr_info("microcode: supported=%s model_known=%s status=%s policy=%s cpus=%u below=%u unknown=%u mismatches=%u override=%s",
            cpu_bool_string(detected.supported),
            cpu_bool_string(detected.model_known),
            microcode_status_name(detected.status),
            microcode_policy_name(detected.policy),
            (unsigned int)detected.cpus_checked,
            (unsigned int)detected.cpus_below_minimum,
            (unsigned int)detected.cpus_unknown,
            (unsigned int)detected.revision_mismatches,
            cpu_bool_string(detected.override_active));
}
