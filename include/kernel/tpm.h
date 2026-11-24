#ifndef KERNEL_TPM_H
#define KERNEL_TPM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * M35 measured boot: ACPI TPM2 discovery, a TPM 2.0 CRB transport, PCR
 * read/extend, replay of Limine's TCG2 event log, and a kernel measurement
 * log for PCR 10.
 *
 * The kernel samples the event log through Limine before bootloader memory is
 * reclaimed and copies it into static storage. Every PCR comparison is against
 * a value read back from the TPM; a software-only chain is still recorded when
 * no TPM is present so the fallback remains observable.
 */

#define TPM_EVENT_LOG_CAPACITY (256u * 1024u)
#define TPM_MEASUREMENT_MAX 32u
#define TPM_MEASUREMENT_DATA_MAX 128u
#define TPM_MEASUREMENT_LABEL_MAX 48u
#define TPM_PCR_DIGEST_SIZE 32u
#define TPM_SEALED_BLOB_MAX 768u
#define TPM_AK_PUBLIC_MAX 128u
#define TPM_QUOTE_MAX 512u
#define TPM_SIGNATURE_MAX 128u
#define TPM_QUOTE_NONCE_MAX 64u
#define TPM_QUOTE_PCR_MAX 8u

/*
 * M43 sealing policies. The default binds both the Secure Boot state (PCR 7)
 * and the kernel measurement chain (PCR 10). The narrower PCR 7 policy exists
 * for recovery when a kernel update intentionally changes PCR 10.
 */
enum tpm_seal_policy {
    TPM_SEAL_POLICY_PCR7_10 = 1u,
    TPM_SEAL_POLICY_PCR7 = 2u,
};

enum tpm_policy {
    TPM_POLICY_OFF = 0,
    TPM_POLICY_AUTO = 1,
    TPM_POLICY_REQUIRE = 2,
};

enum tpm_state {
    TPM_STATE_UNSUPPORTED = 0,
    TPM_STATE_READY = 1,
    TPM_STATE_ERROR = 2,
    TPM_STATE_DISABLED = 3,
};

enum tpm_decision {
    TPM_DISABLED = 0,
    TPM_BOOT_MEASURED = 1,
    TPM_BOOT_FALLBACK = 2,
    TPM_BOOT_DENIED = 3,
};

struct tpm_event_log_info {
    bool present;
    bool parsed;
    bool replay_ok;
    bool pcr8_match;
    bool pcr9_match;
    uint32_t format;
    uint32_t records;
    uint32_t pcr8_events;
    uint32_t pcr9_events;
    uint32_t cmdline_events;
    uint32_t path_events;
    uint32_t module_path_events;
    uint32_t bytes;
    uint8_t pcr8[TPM_PCR_DIGEST_SIZE];
    uint8_t pcr9[TPM_PCR_DIGEST_SIZE];
};

struct tpm_measurement {
    char label[TPM_MEASUREMENT_LABEL_MAX];
    uint8_t data[TPM_MEASUREMENT_DATA_MAX];
    uint16_t data_length;
    uint8_t digest[TPM_PCR_DIGEST_SIZE];
    uint8_t chain[TPM_PCR_DIGEST_SIZE];
};

struct tpm_measurement_log {
    uint32_t count;
    uint32_t module_measurements;
    bool tpm_backed;
    bool replayed;
    bool pcr_match;
    uint8_t initial[TPM_PCR_DIGEST_SIZE];
    uint8_t final[TPM_PCR_DIGEST_SIZE];
    struct tpm_measurement entries[TPM_MEASUREMENT_MAX];
};

struct tpm_stats {
    uint64_t probes;
    uint64_t commands;
    uint64_t command_failures;
    uint64_t startups;
    uint64_t selftests;
    uint64_t pcr_reads;
    uint64_t pcr_extends;
    uint64_t policy_checks;
    uint64_t denials;
    uint64_t event_log_bytes;
    uint64_t event_records;
    uint64_t replay_events;
    uint64_t replay_matches;
    uint64_t replay_failures;
    uint64_t seals;
    uint64_t unseals;
    uint64_t seal_failures;
    uint64_t unseal_failures;
    uint64_t random_bytes;
    uint64_t ak_creates;
    uint64_t quotes;
    uint64_t quote_failures;
    uint32_t state;
    uint32_t policy;
    bool acpi_present;
    bool crb_present;
    bool locality;
    bool started;
    bool self_tested;
    bool fallback;
    bool event_log_present;
    bool event_log_parsed;
    bool replay_ok;
    bool measured;
    bool pcr10_match;
};

/*
 * Discover the ACPI TPM2 table and validate the CRB interface. Runs after
 * acpi_init() and timer_init(), before the event log is copied. Idempotent.
 */
void tpm_probe(void);

/*
 * Parse "tpm=off|auto|require", apply the policy, start the TPM, capture and
 * replay Limine's event log, and build the PCR 10 measurement chain. Returns
 * -EINVAL for a malformed token and -EPERM when REQUIRE has no usable TPM;
 * the caller converts the latter into a fail-closed panic.
 */
int tpm_apply_boot(const char *cmdline);

void tpm_report(void);

/* Side-effect-free parser and policy/state classifier used by the boot path. */
int tpm_parse_boot(const char *cmdline, enum tpm_policy *policy, bool *present);
enum tpm_decision tpm_evaluate(enum tpm_policy policy, enum tpm_state state);

enum tpm_state tpm_get_state(void);
enum tpm_policy tpm_get_policy(void);
bool tpm_policy_present(void);
bool tpm_available(void);
uint64_t tpm_acpi_control_address(void);
uint32_t tpm_acpi_start_method(void);
const struct tpm_stats *tpm_get_stats(void);
const struct tpm_event_log_info *tpm_get_event_log_info(void);
const struct tpm_measurement_log *tpm_get_measurement_log(void);

const char *tpm_state_name(enum tpm_state state);
const char *tpm_policy_name(enum tpm_policy policy);
const char *tpm_decision_name(enum tpm_decision decision);

/*
 * PCR access. Commands return 0 on success, -ENODEV when no started TPM is
 * available, and -EIO for a transport or TPM command failure.
 */
int tpm_pcr_read(uint32_t index, uint8_t digest[TPM_PCR_DIGEST_SIZE]);
int tpm_pcr_extend(uint32_t index,
                   const uint8_t digest[TPM_PCR_DIGEST_SIZE]);

/*
 * Compute the TPM policy digest for a sealing policy from the current PCR
 * values. The digest matches a PolicyPCR authorization session for the same
 * selection and values, so callers can record it in a sealed envelope and
 * reject a policy mismatch before issuing an Unseal command.
 */
int tpm_pcr_policy_digest(enum tpm_seal_policy policy,
                          uint8_t digest[TPM_PCR_DIGEST_SIZE]);

/*
 * Seal a small secret (M43 uses a 32-byte data key) to the policy's PCRs and
 * return an opaque blob that can be stored across reboots. The TPM owner
 * hierarchy must be usable; there is no software fallback here.
 */
int tpm_seal_data(enum tpm_seal_policy policy, const uint8_t *data,
                  size_t data_size,
                  uint8_t policy_digest[TPM_PCR_DIGEST_SIZE],
                  uint8_t *blob, size_t blob_capacity, size_t *blob_size);

/*
 * Unseal a blob if the policy digest recorded at seal time still matches the
 * current PCRs. Returns -UAPI_EACCES for a policy mismatch without issuing an
 * Unseal command.
 */
int tpm_unseal_data(enum tpm_seal_policy policy,
                    const uint8_t policy_digest[TPM_PCR_DIGEST_SIZE],
                    const uint8_t *blob, size_t blob_size,
                    uint8_t *data, size_t data_capacity, size_t *data_size);

/* TPM-backed random bytes. Requests are chunked to the TPM2B_DIGEST limit. */
int tpm_random_bytes(uint8_t *buffer, size_t size);

/*
 * M44 remote attestation. Create or reuse an endorsement-hierarchy ECC P-256
 * attestation key, quote the selected PCRs with a caller nonce, and return the
 * AK public area, its SHA-256 fingerprint, the TPMS_ATTEST body, and the
 * TPMT_SIGNATURE body. The nonce is 1..TPM_QUOTE_NONCE_MAX bytes and the PCR
 * mask must select 1..TPM_QUOTE_PCR_MAX PCRs below index 24.
 */
int tpm_attest_quote(const uint8_t *nonce, size_t nonce_size,
                     uint32_t pcr_mask,
                     uint8_t pcr_values[][TPM_PCR_DIGEST_SIZE],
                     size_t *pcr_count, uint8_t *ak_public,
                     size_t ak_capacity, size_t *ak_size,
                     uint8_t ak_fingerprint[TPM_PCR_DIGEST_SIZE],
                     uint8_t *quote, size_t quote_capacity,
                     size_t *quote_size, uint8_t *signature,
                     size_t signature_capacity, size_t *signature_size);

/*
 * Copy bytes from the captured TCG2 event log. `total` is always the captured
 * size; the function returns 0 after copying min(capacity, total - offset).
 */
int tpm_event_log_read(size_t offset, uint8_t *buffer, size_t capacity,
                       size_t *total);

/* Pure SHA-256 PCR extension helper, also exercised by the M35 tests. */
void tpm_sha256_extend(uint8_t pcr[TPM_PCR_DIGEST_SIZE],
                       const uint8_t digest[TPM_PCR_DIGEST_SIZE]);

/* Replay one PCR from the captured TCG2 log. False if the log is unusable. */
bool tpm_replay_pcr(uint32_t index, uint8_t out[TPM_PCR_DIGEST_SIZE]);

/* Emit a TPM_STATE audit checkpoint for the current policy/state. */
void tpm_audit_state(void);

#endif /* KERNEL_TPM_H */
