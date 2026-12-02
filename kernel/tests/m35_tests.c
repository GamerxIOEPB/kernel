#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/boot.h>
#include <kernel/build_info.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m35_tests.h>
#include <kernel/module.h>
#include <kernel/module_signature.h>
#include <kernel/printf.h>
#include <kernel/secureboot.h>
#include <kernel/sha256.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/tpm.h>

static const char *m35_basename(const char *path)
{
    const char *base = path;

    for (const char *cursor = path; *cursor != '\0'; cursor++) {
        if (*cursor == '/') {
            base = cursor + 1;
        }
    }
    return base;
}

static bool m35_find_audit(uint64_t since, uint32_t type, int32_t status,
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

static bool m35_measurement_present(const struct tpm_measurement_log *log,
                                    const char *label)
{
    for (uint32_t i = 0; i < log->count; i++) {
        if (strcmp(log->entries[i].label, label) == 0) {
            return true;
        }
    }
    return false;
}

void m35_test_acpi(void)
{
    const struct tpm_stats *stats = tpm_get_stats();
    const struct tpm_event_log_info *log = tpm_get_event_log_info();

    KTEST_ASSERT(stats != NULL);
    KTEST_ASSERT(log != NULL);
    KTEST_ASSERT(tpm_get_policy() <= TPM_POLICY_REQUIRE);
    KTEST_ASSERT(tpm_get_state() <= TPM_STATE_DISABLED);
    KTEST_ASSERT(stats->probes >= 1u);
    KTEST_ASSERT(tpm_available() == stats->crb_present);
    KTEST_ASSERT(strcmp(tpm_policy_name(tpm_get_policy()), "unknown") != 0);
    KTEST_ASSERT(strcmp(tpm_state_name(tpm_get_state()), "unknown") != 0);

    if (stats->acpi_present) {
        KTEST_ASSERT(tpm_acpi_control_address() != 0u);
        KTEST_ASSERT(tpm_acpi_start_method() != 0u);
        if (stats->crb_present) {
            /* The CRB tail starts 0x40 bytes after the head page base. */
            KTEST_ASSERT(tpm_acpi_start_method() == 7u);
            KTEST_ASSERT(tpm_acpi_control_address() >= 0x40u);
            KTEST_ASSERT(tpm_acpi_control_address() < 0x100000000ull);
            KTEST_ASSERT(tpm_get_state() == TPM_STATE_READY ||
                         tpm_get_state() == TPM_STATE_DISABLED);
        }
    } else {
        KTEST_ASSERT(tpm_acpi_control_address() == 0u);
        KTEST_ASSERT(tpm_acpi_start_method() == 0u);
        KTEST_ASSERT(!stats->crb_present);
        KTEST_ASSERT(!stats->started);
        KTEST_ASSERT(tpm_get_state() == TPM_STATE_UNSUPPORTED ||
                     tpm_get_state() == TPM_STATE_DISABLED);
    }

    pr_info("m35: acpi=%u crb=%u state=%s policy=%s control=0x%llx method=%u",
            stats->acpi_present ? 1u : 0u,
            stats->crb_present ? 1u : 0u,
            tpm_state_name(tpm_get_state()),
            tpm_policy_name(tpm_get_policy()),
            (unsigned long long)tpm_acpi_control_address(),
            (unsigned int)tpm_acpi_start_method());
}

void m35_test_startup(void)
{
    const struct tpm_stats *stats = tpm_get_stats();
    uint8_t digest[TPM_PCR_DIGEST_SIZE];

    memset(digest, 0, sizeof(digest));
    if (tpm_get_state() == TPM_STATE_READY) {
        KTEST_ASSERT(stats->started);
        KTEST_ASSERT(stats->self_tested);
        KTEST_ASSERT(stats->startups >= 1u);
        KTEST_ASSERT(stats->selftests >= 1u);
        KTEST_ASSERT(tpm_pcr_read(0u, digest) == 0);
        KTEST_ASSERT(tpm_pcr_read(24u, digest) == -UAPI_EINVAL);
        KTEST_ASSERT(tpm_pcr_read(0u, NULL) == -UAPI_EINVAL);
        KTEST_ASSERT(tpm_pcr_extend(24u, digest) == -UAPI_EINVAL);
        KTEST_ASSERT(tpm_pcr_extend(0u, NULL) == -UAPI_EINVAL);
    } else {
        KTEST_ASSERT(!stats->started || tpm_get_state() == TPM_STATE_DISABLED);
        KTEST_ASSERT(stats->startups == 0u || tpm_get_state() == TPM_STATE_ERROR);
        KTEST_ASSERT(tpm_pcr_read(0u, digest) == -UAPI_ENODEV);
        KTEST_ASSERT(tpm_pcr_extend(0u, digest) == -UAPI_ENODEV);
    }

    pr_info("m35: startup state=%s started=%u selftest=%u commands=%llu failures=%llu",
            tpm_state_name(tpm_get_state()),
            stats->started ? 1u : 0u,
            stats->self_tested ? 1u : 0u,
            (unsigned long long)stats->commands,
            (unsigned long long)stats->command_failures);
}

void m35_test_pcr(void)
{
    const struct tpm_stats *stats = tpm_get_stats();
    const struct tpm_event_log_info *log = tpm_get_event_log_info();
    uint8_t replay[TPM_PCR_DIGEST_SIZE];
    uint8_t digest[TPM_PCR_DIGEST_SIZE];

    memset(replay, 0, sizeof(replay));
    memset(digest, 0, sizeof(digest));

    KTEST_ASSERT(!tpm_replay_pcr(24u, replay));
    KTEST_ASSERT(!tpm_replay_pcr(8u, NULL));

    if (tpm_get_state() == TPM_STATE_READY) {
        KTEST_ASSERT(log->present);
        KTEST_ASSERT(log->parsed);
        KTEST_ASSERT(log->format == 2u);
        KTEST_ASSERT(log->bytes > 0u);
        KTEST_ASSERT(log->records > 0u);
        KTEST_ASSERT(stats->event_log_bytes == log->bytes);
        KTEST_ASSERT(stats->event_records == log->records);
        KTEST_ASSERT(log->cmdline_events == 1u);
        KTEST_ASSERT(log->path_events == 2u);
        /* Each module path is measured into PCR 8 and its bytes into PCR 9. */
        KTEST_ASSERT(log->module_path_events == module_count() * 2u);
        KTEST_ASSERT(log->pcr8_events >= 2u);
        KTEST_ASSERT(log->pcr9_events >= 2u);
        KTEST_ASSERT(log->pcr8_match);
        KTEST_ASSERT(log->pcr9_match);
        KTEST_ASSERT(log->replay_ok);
        KTEST_ASSERT(stats->replay_ok);
        KTEST_ASSERT(stats->replay_matches >= 2u);

        KTEST_ASSERT(tpm_replay_pcr(8u, replay));
        KTEST_ASSERT(memcmp(replay, log->pcr8, sizeof(replay)) == 0);
        KTEST_ASSERT(tpm_replay_pcr(9u, replay));
        KTEST_ASSERT(memcmp(replay, log->pcr9, sizeof(replay)) == 0);
    } else {
        KTEST_ASSERT(!log->present);
        KTEST_ASSERT(!log->parsed);
        KTEST_ASSERT(!log->replay_ok);
        KTEST_ASSERT(stats->event_log_bytes == 0u);
        KTEST_ASSERT(stats->event_records == 0u);
        KTEST_ASSERT(!tpm_replay_pcr(8u, replay));
        KTEST_ASSERT(tpm_pcr_read(8u, digest) == -UAPI_ENODEV);
    }

    pr_info("m35: pcr events=%u pcr8=%u pcr9=%u cmdline=%u path=%u module_path=%u pcr8_match=%u pcr9_match=%u",
            log->records, log->pcr8_events, log->pcr9_events,
            log->cmdline_events, log->path_events,
            log->module_path_events,
            log->pcr8_match ? 1u : 0u, log->pcr9_match ? 1u : 0u);
}

void m35_test_measure(void)
{
    const struct tpm_measurement_log *log = tpm_get_measurement_log();
    const struct tpm_stats *stats = tpm_get_stats();
    const char *build = kernel_build_id();
    uint8_t digest[TPM_PCR_DIGEST_SIZE];
    uint8_t chain[TPM_PCR_DIGEST_SIZE];
    uint32_t signed_modules = 0;
    bool saw_build = false;
    bool saw_cmdline = false;
    bool saw_secureboot = false;

    KTEST_ASSERT(log != NULL);
    KTEST_ASSERT(log->replayed);
    KTEST_ASSERT(log->count >= 3u);
    KTEST_ASSERT(log->count <= TPM_MEASUREMENT_MAX);
    KTEST_ASSERT(log->module_measurements >= 1u);
    KTEST_ASSERT(m35_measurement_present(log, "kernel-build"));
    KTEST_ASSERT(m35_measurement_present(log, "cmdline"));
    KTEST_ASSERT(m35_measurement_present(log, "secureboot"));

    for (uint32_t i = 0; i < module_count(); i++) {
        const struct kernel_module *module = module_get(i);

        if (module != NULL &&
            kmod_signature_present(module->data, module->size)) {
            char label[TPM_MEASUREMENT_LABEL_MAX];

            signed_modules++;
            (void)ksnprintf(label, sizeof(label), "module:%s",
                            m35_basename(module->path));
            KTEST_ASSERT(m35_measurement_present(log, label));
        }
    }
    KTEST_ASSERT(log->module_measurements == signed_modules);

    memcpy(chain, log->initial, sizeof(chain));
    for (uint32_t i = 0; i < log->count; i++) {
        const struct tpm_measurement *entry = &log->entries[i];

        KTEST_ASSERT(entry->label[0] != '\0');
        KTEST_ASSERT(entry->data_length <= TPM_MEASUREMENT_DATA_MAX);
        sha256_hash(entry->data, entry->data_length, digest);
        KTEST_ASSERT(memcmp(digest, entry->digest, sizeof(digest)) == 0);
        tpm_sha256_extend(chain, entry->digest);
        KTEST_ASSERT(memcmp(chain, entry->chain, sizeof(chain)) == 0);

        if (strcmp(entry->label, "kernel-build") == 0) {
            KTEST_ASSERT(strncmp((const char *)entry->data, build,
                                 strlen(build)) == 0);
            saw_build = true;
        } else if (strcmp(entry->label, "cmdline") == 0) {
            KTEST_ASSERT(entry->data_length == strlen(boot_cmdline()));
            KTEST_ASSERT(memcmp(entry->data, boot_cmdline(),
                                entry->data_length) == 0);
            saw_cmdline = true;
        } else if (strcmp(entry->label, "secureboot") == 0) {
            const char *name = secureboot_state_name(secureboot_get_state());

            KTEST_ASSERT(strcmp((const char *)entry->data, name) == 0);
            saw_secureboot = true;
        }
    }
    KTEST_ASSERT(saw_build);
    KTEST_ASSERT(saw_cmdline);
    KTEST_ASSERT(saw_secureboot);
    KTEST_ASSERT(memcmp(chain, log->final, sizeof(chain)) == 0);

    if (tpm_get_state() == TPM_STATE_READY && stats->started) {
        KTEST_ASSERT(log->tpm_backed);
        KTEST_ASSERT(log->pcr_match);
        KTEST_ASSERT(stats->pcr10_match);
        KTEST_ASSERT(stats->pcr_extends >= log->count);
        KTEST_ASSERT(stats->pcr_reads >= 3u);
    } else {
        KTEST_ASSERT(!log->tpm_backed);
        KTEST_ASSERT(!log->pcr_match);
        KTEST_ASSERT(!stats->pcr10_match);
    }

    pr_info("m35: measurements=%u modules=%u tpm=%u pcr10_match=%u final=%02x%02x%02x%02x",
            log->count, log->module_measurements,
            log->tpm_backed ? 1u : 0u, log->pcr_match ? 1u : 0u,
            log->final[0], log->final[1], log->final[2], log->final[3]);
}

void m35_test_extend(void)
{
    const struct tpm_stats *stats = tpm_get_stats();
    uint8_t pcr[TPM_PCR_DIGEST_SIZE];
    uint8_t first[TPM_PCR_DIGEST_SIZE];
    uint8_t second[TPM_PCR_DIGEST_SIZE];
    uint8_t digest1[TPM_PCR_DIGEST_SIZE];
    uint8_t digest2[TPM_PCR_DIGEST_SIZE];
    uint8_t expected[TPM_PCR_DIGEST_SIZE * 2u];
    uint8_t predicted[TPM_PCR_DIGEST_SIZE];
    uint8_t hardware[TPM_PCR_DIGEST_SIZE];
    uint8_t hardware_first[TPM_PCR_DIGEST_SIZE];

    memset(pcr, 0, sizeof(pcr));
    memset(digest1, 0x11, sizeof(digest1));
    memset(digest2, 0x22, sizeof(digest2));

    /* A PCR extend is SHA-256(old || digest), never a replacement. */
    memset(expected, 0, TPM_PCR_DIGEST_SIZE);
    memcpy(expected + TPM_PCR_DIGEST_SIZE, digest1, TPM_PCR_DIGEST_SIZE);
    sha256_hash(expected, sizeof(expected), predicted);
    tpm_sha256_extend(pcr, digest1);
    KTEST_ASSERT(memcmp(pcr, predicted, sizeof(pcr)) == 0);

    memcpy(first, pcr, sizeof(first));
    memset(expected, 0, TPM_PCR_DIGEST_SIZE);
    memcpy(expected, first, TPM_PCR_DIGEST_SIZE);
    memcpy(expected + TPM_PCR_DIGEST_SIZE, digest1, TPM_PCR_DIGEST_SIZE);
    sha256_hash(expected, sizeof(expected), predicted);
    tpm_sha256_extend(pcr, digest1);
    KTEST_ASSERT(memcmp(pcr, predicted, sizeof(pcr)) == 0);
    KTEST_ASSERT(memcmp(pcr, first, sizeof(pcr)) != 0);

    memcpy(second, pcr, sizeof(second));
    memset(expected, 0, TPM_PCR_DIGEST_SIZE);
    memcpy(expected, second, TPM_PCR_DIGEST_SIZE);
    memcpy(expected + TPM_PCR_DIGEST_SIZE, digest2, TPM_PCR_DIGEST_SIZE);
    sha256_hash(expected, sizeof(expected), predicted);
    tpm_sha256_extend(pcr, digest2);
    KTEST_ASSERT(memcmp(pcr, predicted, sizeof(pcr)) == 0);
    KTEST_ASSERT(memcmp(pcr, second, sizeof(pcr)) != 0);

    if (tpm_get_state() == TPM_STATE_READY && stats->started) {
        uint64_t extends = stats->pcr_extends;

        KTEST_ASSERT(tpm_pcr_read(16u, hardware) == 0);
        KTEST_ASSERT(tpm_pcr_extend(16u, digest1) == 0);
        KTEST_ASSERT(tpm_pcr_read(16u, hardware_first) == 0);
        memcpy(expected, hardware, TPM_PCR_DIGEST_SIZE);
        memcpy(expected + TPM_PCR_DIGEST_SIZE, digest1,
               TPM_PCR_DIGEST_SIZE);
        sha256_hash(expected, sizeof(expected), predicted);
        KTEST_ASSERT(memcmp(hardware_first, predicted,
                            sizeof(hardware_first)) == 0);

        KTEST_ASSERT(tpm_pcr_extend(16u, digest2) == 0);
        KTEST_ASSERT(tpm_pcr_read(16u, hardware) == 0);
        memcpy(expected, hardware_first, TPM_PCR_DIGEST_SIZE);
        memcpy(expected + TPM_PCR_DIGEST_SIZE, digest2,
               TPM_PCR_DIGEST_SIZE);
        sha256_hash(expected, sizeof(expected), predicted);
        KTEST_ASSERT(memcmp(hardware, predicted, sizeof(hardware)) == 0);
        KTEST_ASSERT(memcmp(hardware, hardware_first,
                            sizeof(hardware)) != 0);
        KTEST_ASSERT(stats->pcr_extends == extends + 2u);
    }

    pr_info("m35: extend software=deterministic-non-idempotent hardware=%s",
            (tpm_get_state() == TPM_STATE_READY && stats->started) ?
                "checked" : "unavailable");
}

void m35_test_policy(void)
{
    const struct tpm_stats *stats = tpm_get_stats();
    enum tpm_policy policy;
    bool present;
    uint64_t checks = stats->policy_checks;
    uint64_t denials = stats->denials;
    uint64_t sequence;
    struct audit_record record;

    KTEST_ASSERT(tpm_parse_boot(NULL, &policy, &present) == -UAPI_EINVAL);
    KTEST_ASSERT(tpm_parse_boot("m4", NULL, &present) == -UAPI_EINVAL);
    KTEST_ASSERT(tpm_parse_boot("m4", &policy, NULL) == -UAPI_EINVAL);

    KTEST_ASSERT(tpm_parse_boot("", &policy, &present) == 0);
    KTEST_ASSERT(policy == TPM_POLICY_AUTO);
    KTEST_ASSERT(!present);

    KTEST_ASSERT(tpm_parse_boot("m4", &policy, &present) == 0);
    KTEST_ASSERT(policy == TPM_POLICY_AUTO);
    KTEST_ASSERT(!present);

    KTEST_ASSERT(tpm_parse_boot("m4 tpm=off", &policy, &present) == 0);
    KTEST_ASSERT(policy == TPM_POLICY_OFF);
    KTEST_ASSERT(present);

    KTEST_ASSERT(tpm_parse_boot("tpm=auto", &policy, &present) == 0);
    KTEST_ASSERT(policy == TPM_POLICY_AUTO);
    KTEST_ASSERT(present);

    KTEST_ASSERT(tpm_parse_boot("tpm=require", &policy, &present) == 0);
    KTEST_ASSERT(policy == TPM_POLICY_REQUIRE);
    KTEST_ASSERT(present);

    KTEST_ASSERT(tpm_parse_boot("tpm=off tpm=require", &policy, &present) == 0);
    KTEST_ASSERT(policy == TPM_POLICY_REQUIRE);

    KTEST_ASSERT(tpm_parse_boot("tpm=require tpm=auto", &policy, &present) == 0);
    KTEST_ASSERT(policy == TPM_POLICY_REQUIRE);

    KTEST_ASSERT(tpm_parse_boot("tpm", &policy, &present) == -UAPI_EINVAL);
    KTEST_ASSERT(tpm_parse_boot("tpm=", &policy, &present) == -UAPI_EINVAL);
    KTEST_ASSERT(tpm_parse_boot("tpm=on", &policy, &present) == -UAPI_EINVAL);
    KTEST_ASSERT(tpm_parse_boot("m4 tpm=requirex", &policy, &present) ==
                 -UAPI_EINVAL);

    KTEST_ASSERT(tpm_evaluate(TPM_POLICY_OFF, TPM_STATE_READY) == TPM_DISABLED);
    KTEST_ASSERT(tpm_evaluate(TPM_POLICY_OFF, TPM_STATE_UNSUPPORTED) ==
                 TPM_DISABLED);
    KTEST_ASSERT(tpm_evaluate(TPM_POLICY_AUTO, TPM_STATE_READY) ==
                 TPM_BOOT_MEASURED);
    KTEST_ASSERT(tpm_evaluate(TPM_POLICY_AUTO, TPM_STATE_UNSUPPORTED) ==
                 TPM_BOOT_FALLBACK);
    KTEST_ASSERT(tpm_evaluate(TPM_POLICY_AUTO, TPM_STATE_ERROR) ==
                 TPM_BOOT_FALLBACK);
    KTEST_ASSERT(tpm_evaluate(TPM_POLICY_REQUIRE, TPM_STATE_READY) ==
                 TPM_BOOT_MEASURED);
    KTEST_ASSERT(tpm_evaluate(TPM_POLICY_REQUIRE, TPM_STATE_UNSUPPORTED) ==
                 TPM_BOOT_DENIED);
    KTEST_ASSERT(tpm_evaluate(TPM_POLICY_REQUIRE, TPM_STATE_ERROR) ==
                 TPM_BOOT_DENIED);
    KTEST_ASSERT(tpm_evaluate(TPM_POLICY_REQUIRE, TPM_STATE_DISABLED) ==
                 TPM_BOOT_DENIED);
    KTEST_ASSERT(stats->policy_checks == checks + 9u);
    KTEST_ASSERT(stats->denials == denials + 3u);
    KTEST_ASSERT(strcmp(tpm_decision_name(TPM_BOOT_FALLBACK),
                        "fallback") == 0);
    KTEST_ASSERT(strcmp(tpm_decision_name(TPM_BOOT_DENIED), "denied") == 0);

    sequence = audit_sequence();
    tpm_audit_state();
    KTEST_ASSERT(m35_find_audit(sequence, AUDIT_TYPE_TPM_STATE,
                                tpm_get_state() == TPM_STATE_READY ?
                                    0 : -UAPI_ENODEV,
                                &record));
    KTEST_ASSERT(record.detail == (uint64_t)tpm_get_policy());
    KTEST_ASSERT((record.subject & 0xffu) == (uint64_t)tpm_get_state());
    KTEST_ASSERT(((record.subject >> 16) & 0xffffu) ==
                 (uint64_t)tpm_get_policy());

    pr_info("m35: policy parse=4-cases matrix=9 fallback=tested denials=%llu",
            (unsigned long long)stats->denials);
}

void m35_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M48_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_get_stats()->cfi_denials == 0u);

    pr_info("m35: syscall table unchanged count=%u abi=%u cfi-denials=0",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX);
}
