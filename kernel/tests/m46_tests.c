#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/boot.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m46_tests.h>
#include <kernel/module_keyring.h>
#include <kernel/module_loader.h>
#include <kernel/secureboot.h>
#include <kernel/string.h>
#include <kernel/syscall.h>

#include "secureboot_anchor.h"

static bool m46_contains(const char *text, const char *needle)
{
    size_t needle_length = strlen(needle);

    if (needle_length == 0u) {
        return true;
    }
    for (size_t index = 0u; text[index] != '\0'; index++) {
        if (strncmp(&text[index], needle, needle_length) == 0) {
            return true;
        }
    }
    return false;
}

static bool m46_contains_ci(const char *text, const char *needle)
{
    size_t needle_length = strlen(needle);

    for (size_t index = 0u; text[index] != '\0'; index++) {
        size_t match = 0u;

        while (match < needle_length &&
               text[index + match] != '\0') {
            char left = text[index + match];
            char right = needle[match];

            if (left >= 'A' && left <= 'Z') {
                left = (char)(left - 'A' + 'a');
            }
            if (right >= 'A' && right <= 'Z') {
                right = (char)(right - 'A' + 'a');
            }
            if (left != right) {
                break;
            }
            match++;
        }
        if (match == needle_length) {
            return true;
        }
    }
    return false;
}

static bool m46_hex_string(const char *text)
{
    if (strlen(text) != 64u) {
        return false;
    }
    for (size_t index = 0u; index < 64u; index++) {
        char value = text[index];

        if (!((value >= '0' && value <= '9') ||
              (value >= 'a' && value <= 'f') ||
              (value >= 'A' && value <= 'F'))) {
            return false;
        }
    }
    return true;
}

void m46_test_prod_anchor(void)
{
    const struct secureboot_stats *stats = secureboot_get_stats();
    enum secureboot_anchor kind = secureboot_anchor_kind();
    enum secureboot_state state = secureboot_get_state();
    enum secureboot_anchor observed = secureboot_get_anchor();
    const uint8_t *fingerprint;
    size_t length = 0u;
    bool nonzero = false;

    KTEST_ASSERT(kind == SECUREBOOT_ANCHOR_TEST ||
                 kind == SECUREBOOT_ANCHOR_PRODUCTION);
    KTEST_ASSERT(stats->anchor_kind == (uint32_t)kind);
    KTEST_ASSERT(stats->anchor == (uint32_t)observed);
    KTEST_ASSERT(secureboot_anchor_subject() != NULL);
    KTEST_ASSERT(secureboot_anchor_subject()[0] != '\0');

    fingerprint = secureboot_anchor_fingerprint(&length);
    KTEST_ASSERT(fingerprint != NULL);
    KTEST_ASSERT(length == 32u);
    for (size_t index = 0u; index < length; index++) {
        if (fingerprint[index] != 0u) {
            nonzero = true;
        }
    }
    KTEST_ASSERT(nonzero);

    KTEST_ASSERT(secureboot_classify_anchor(false, true) ==
                 SECUREBOOT_ANCHOR_UNKNOWN);
    KTEST_ASSERT(secureboot_classify_anchor(true, false) ==
                 SECUREBOOT_ANCHOR_UNKNOWN);
    KTEST_ASSERT(secureboot_classify_anchor(true, true) == kind);
    if (state == SECUREBOOT_ACTIVE) {
        KTEST_ASSERT(stats->db_access);
        KTEST_ASSERT(observed == kind);
    } else {
        KTEST_ASSERT(observed == SECUREBOOT_ANCHOR_UNKNOWN);
    }

    if (kind == SECUREBOOT_ANCHOR_PRODUCTION) {
        KTEST_ASSERT(!m46_contains_ci(secureboot_anchor_subject(), "test"));
    }

    pr_info("m46: prod anchor observed=%s kind=%s fingerprint=%s db=%u entries=%llu",
            secureboot_anchor_name(observed),
            secureboot_anchor_name(kind),
            SECUREBOOT_ANCHOR_FINGERPRINT_HEX,
            stats->db_access ? 1u : 0u,
            (unsigned long long)stats->db_entries);
}

void m46_test_test_reject(void)
{
    enum secureboot_policy policy;
    enum secureboot_policy original = secureboot_get_policy();
    enum secureboot_anchor kind = secureboot_anchor_kind();
    bool present = false;
    int status;

    KTEST_ASSERT(secureboot_parse_boot("secureboot=production", &policy,
                                       &present) == 0);
    KTEST_ASSERT(present);
    KTEST_ASSERT(policy == SECUREBOOT_POLICY_PRODUCTION);
    KTEST_ASSERT(secureboot_parse_boot("secureboot=production=1", &policy,
                                       &present) == -UAPI_EINVAL);

    KTEST_ASSERT(secureboot_evaluate_anchor(SECUREBOOT_POLICY_PRODUCTION,
                                            SECUREBOOT_ACTIVE,
                                            SECUREBOOT_ANCHOR_TEST) ==
                 SECUREBOOT_BOOT_DENIED);
    KTEST_ASSERT(secureboot_evaluate_anchor(SECUREBOOT_POLICY_PRODUCTION,
                                            SECUREBOOT_INACTIVE,
                                            SECUREBOOT_ANCHOR_PRODUCTION) ==
                 SECUREBOOT_BOOT_DENIED);
    if (kind == SECUREBOOT_ANCHOR_PRODUCTION) {
        KTEST_ASSERT(secureboot_evaluate_anchor(
                         SECUREBOOT_POLICY_PRODUCTION, SECUREBOOT_ACTIVE,
                         SECUREBOOT_ANCHOR_PRODUCTION) ==
                     SECUREBOOT_BOOT_ACTIVE);
    } else {
        KTEST_ASSERT(secureboot_evaluate_anchor(
                         SECUREBOOT_POLICY_PRODUCTION, SECUREBOOT_ACTIVE,
                         SECUREBOOT_ANCHOR_PRODUCTION) ==
                     SECUREBOOT_BOOT_DENIED);
    }
    KTEST_ASSERT(secureboot_evaluate_anchor(SECUREBOOT_POLICY_REQUIRE,
                                            SECUREBOOT_ACTIVE,
                                            SECUREBOOT_ANCHOR_TEST) ==
                 SECUREBOOT_BOOT_ACTIVE);
    KTEST_ASSERT(secureboot_evaluate_anchor(SECUREBOOT_POLICY_DETECT,
                                            SECUREBOOT_ACTIVE,
                                            SECUREBOOT_ANCHOR_UNKNOWN) ==
                 SECUREBOOT_BOOT_ACTIVE);
    KTEST_ASSERT(secureboot_evaluate_anchor(SECUREBOOT_POLICY_OFF,
                                            SECUREBOOT_INACTIVE,
                                            SECUREBOOT_ANCHOR_UNKNOWN) ==
                 SECUREBOOT_DISABLED);

    status = secureboot_apply_boot("secureboot=production");
    if (secureboot_get_state() == SECUREBOOT_ACTIVE &&
        kind == SECUREBOOT_ANCHOR_PRODUCTION &&
        secureboot_get_anchor() == SECUREBOOT_ANCHOR_PRODUCTION) {
        KTEST_ASSERT(status == 0);
    } else {
        KTEST_ASSERT(status == -UAPI_EPERM);
        KTEST_ASSERT(secureboot_denial_reason()[0] != '\0');
    }
    KTEST_ASSERT(secureboot_apply_boot(boot_cmdline()) == 0);
    KTEST_ASSERT(secureboot_get_policy() == original);

    pr_info("m46: test reject production-policy denials=%llu anchor=%s",
            (unsigned long long)secureboot_get_stats()->denials,
            secureboot_anchor_name(secureboot_get_anchor()));
}

void m46_test_rotation(void)
{
    enum secureboot_anchor kind = secureboot_anchor_kind();
    const uint8_t *fingerprint;
    const uint8_t *again;
    uint8_t zero[32] = {0};
    size_t length = 0u;
    size_t again_length = 0u;

    KTEST_ASSERT(secureboot_classify_anchor(true, true) == kind);
    KTEST_ASSERT(secureboot_classify_anchor(true, false) ==
                 SECUREBOOT_ANCHOR_UNKNOWN);
    if (kind == SECUREBOOT_ANCHOR_PRODUCTION) {
        KTEST_ASSERT(secureboot_evaluate_anchor(
                         SECUREBOOT_POLICY_PRODUCTION, SECUREBOOT_ACTIVE,
                         SECUREBOOT_ANCHOR_PRODUCTION) ==
                     SECUREBOOT_BOOT_ACTIVE);
    } else {
        KTEST_ASSERT(secureboot_evaluate_anchor(
                         SECUREBOOT_POLICY_PRODUCTION, SECUREBOOT_ACTIVE,
                         SECUREBOOT_ANCHOR_PRODUCTION) ==
                     SECUREBOOT_BOOT_DENIED);
    }
    KTEST_ASSERT(secureboot_evaluate_anchor(SECUREBOOT_POLICY_REQUIRE,
                                            SECUREBOOT_ACTIVE,
                                            SECUREBOOT_ANCHOR_UNKNOWN) ==
                 SECUREBOOT_BOOT_ACTIVE);

    fingerprint = secureboot_anchor_fingerprint(&length);
    again = secureboot_anchor_fingerprint(&again_length);
    KTEST_ASSERT(fingerprint != NULL && again != NULL);
    KTEST_ASSERT(length == 32u && again_length == 32u);
    KTEST_ASSERT(fingerprint == again);
    KTEST_ASSERT(memcmp(fingerprint, zero, sizeof(zero)) != 0);

    pr_info("m46: rotation anchor=%s next-anchor=%s fingerprint=%s",
            secureboot_anchor_name(secureboot_get_anchor()),
            secureboot_anchor_name(kind),
            SECUREBOOT_ANCHOR_FINGERPRINT_HEX);
}

void m46_test_key_policy(void)
{
    enum secureboot_anchor kind = secureboot_anchor_kind();
    const char *subject = secureboot_anchor_subject();
    const uint8_t *fingerprint;
    size_t length = 0u;

    KTEST_ASSERT(SECUREBOOT_ANCHOR_IS_PRODUCTION ==
                 (kind == SECUREBOOT_ANCHOR_PRODUCTION ? 1u : 0u));
    KTEST_ASSERT(m46_hex_string(SECUREBOOT_ANCHOR_FINGERPRINT_HEX));
    fingerprint = secureboot_anchor_fingerprint(&length);
    KTEST_ASSERT(fingerprint != NULL && length == 32u);
    KTEST_ASSERT(subject != NULL && subject[0] != '\0');
    KTEST_ASSERT(!m46_contains(subject, ".pem"));
    KTEST_ASSERT(!m46_contains(subject, "SECUREBOOT_KEY_DIR"));
    KTEST_ASSERT(!m46_contains(subject, "build/"));
    KTEST_ASSERT(!m46_contains(subject, "/"));
    if (kind == SECUREBOOT_ANCHOR_PRODUCTION) {
        KTEST_ASSERT(!m46_contains_ci(subject, "test"));
    }

    pr_info("m46: key policy anchor=%s production=%u fingerprint=%s private_path=0",
            secureboot_anchor_name(kind),
            SECUREBOOT_ANCHOR_IS_PRODUCTION,
            SECUREBOOT_ANCHOR_FINGERPRINT_HEX);
}

void m46_test_syscall_table(void)
{
    struct module_keyring_stats keyring;
    uint32_t modules = kmod_loaded_count();
    uint64_t serial = module_keyring_revocation_serial();

    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M49_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M46_MAX == 76u);
    KTEST_ASSERT(UAPI_SYSCALL_M45_MAX == 76u);
    KTEST_ASSERT(UAPI_SYSCALL_M44_MAX == 75u);
    KTEST_ASSERT(UAPI_SYSCALL_M41_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M24_MAX == 71u);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_REVOCATION_APPLY));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(syscall_handler_address(UAPI_SYS_REVOCATION_APPLY) != 0u);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_REVOCATION_APPLY),
                        "revocation_apply") == 0);

    KTEST_ASSERT(syscall_invoke(UAPI_SYS_REVOCATION_APPLY, 0u, 0u, 0u, 0u,
                                0u, 0u) == 0);
    KTEST_ASSERT(kmod_loaded_count() == modules);
    module_keyring_snapshot(&keyring);
    KTEST_ASSERT(keyring.revocation_serial == serial);

    pr_info("m46: syscall table count=76 abi=76 frozen=71 modules=%u revocation=%llu",
            (unsigned int)modules,
            (unsigned long long)keyring.revocation_serial);
}
