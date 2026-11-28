#ifndef KERNEL_KEYSEAL_H
#define KERNEL_KEYSEAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/config.h>
#include <kernel/tpm.h>

/*
 * M43 TPM-sealed key store.
 *
 * The M36 key-store image is encrypted with a random 256-bit data key under
 * AES-256-GCM. The data key is sealed to a TPM PCR policy; the envelope stores
 * the policy digest, generation, nonce, sealed key blob, ciphertext, and tag.
 * A policy mismatch, a modified envelope, or a missing TPM cannot produce a
 * plaintext store under keyseal=require.
 */
#define KEYSEAL_DEFAULT_SEALED_PATH "/mnt/keys.sealed"
#define KEYSEAL_DEFAULT_PLAINTEXT_PATH "/mnt/keys.store"
#define KEYSEAL_PATH_MAX 128u
#define KEYSEAL_PLAINTEXT_MAX 4096u
#define KEYSEAL_NONCE_SIZE 12u
#define KEYSEAL_DATA_KEY_SIZE 32u
#define KEYSEAL_HEADER_SIZE 80u
#define KEYSEAL_ENVELOPE_MAX \
    (KEYSEAL_HEADER_SIZE + TPM_SEALED_BLOB_MAX + KEYSEAL_PLAINTEXT_MAX + 16u)
#define KEYSEAL_MAGIC 0x3130304C4145534Bull /* "KSEAL001" */
#define KEYSEAL_VERSION 1u
#define KEYSEAL_FLAG_TPM 0x0001u
#define KEYSEAL_FLAG_SEALED 0x0002u

enum keyseal_mode {
    KEYSEAL_MODE_OFF = 0,
    KEYSEAL_MODE_AUTO = 1,
    KEYSEAL_MODE_REQUIRE = 2,
};

enum keyseal_state {
    KEYSEAL_STATE_DISABLED = 0,
    KEYSEAL_STATE_ACTIVE = 1,
    KEYSEAL_STATE_UNSEALED = 2,
    KEYSEAL_STATE_DENIED = 3,
    KEYSEAL_STATE_ERROR = 4,
};

enum keyseal_backend {
    KEYSEAL_BACKEND_TPM = 1,
    KEYSEAL_BACKEND_TEST = 2,
};

struct keyseal_envelope_header {
    uint64_t magic;
    uint16_t version;
    uint16_t flags;
    uint32_t generation;
    uint32_t policy;
    uint32_t sealed_size;
    uint32_t ciphertext_size;
    uint8_t nonce[KEYSEAL_NONCE_SIZE];
    uint8_t policy_digest[TPM_PCR_DIGEST_SIZE];
    uint8_t reserved[8];
};

struct keyseal_stats {
    uint64_t seals;
    uint64_t unseals;
    uint64_t seal_failures;
    uint64_t open_failures;
    uint64_t envelope_writes;
    uint64_t envelope_reads;
    uint64_t fallbacks;
    uint64_t denials;
    uint32_t mode;
    uint32_t state;
    uint32_t policy;
    uint32_t generation;
    uint32_t backend;
    uint32_t plaintext_bytes;
    uint32_t sealed_bytes;
    bool tpm_backed;
    bool envelope_digest_valid;
    uint8_t envelope_digest[TPM_PCR_DIGEST_SIZE];
};

/*
 * Parse "keyseal=off|auto|require" and "keyseal-pcr=pcr7|pcr7_10". Repeated
 * mode tokens select the strictest mode; conflicting PCR policies are
 * rejected. The defaults are auto and pcr7_10.
 */
int keyseal_parse_boot(const char *cmdline, enum keyseal_mode *mode,
                       enum tpm_seal_policy *policy, bool *present);

/* Pure policy classifier used by the boot path and tests. */
enum keyseal_state keyseal_evaluate(enum keyseal_mode mode, bool tpm_ready,
                                    bool protection_ok);

/*
 * Apply the boot policy after /mnt is mounted. Returns -UAPI_EPERM under
 * REQUIRE when the TPM is missing, the PCR policy does not match, or the
 * envelope cannot be authenticated. AUTO may fall back to the plaintext store
 * and always reports that state as unsealed.
 */
int keyseal_apply_boot(const char *cmdline);

/*
 * Persist the live keyring after a runtime change (M45 revocation). When the
 * booted mode produced a TPM-sealed envelope, the current store is re-sealed
 * with the next generation; otherwise the plaintext store is rewritten. A
 * failure leaves the on-disk generation untouched so the caller can roll back.
 */
int keyseal_persist_store(const char **error);

void keyseal_report(void);
const struct keyseal_stats *keyseal_get_stats(void);

/*
 * In-memory envelope operations. TPM sealing uses the policy PCRs and fails
 * when no started TPM is available. The test backend is compiled only into
 * CONFIG_SELFTEST kernels and is identified in the envelope flags, so a
 * production kernel cannot open a test-sealed envelope.
 */
int keyseal_seal_buffer(enum keyseal_backend backend,
                        enum tpm_seal_policy policy, uint32_t generation,
                        const uint8_t *plaintext, size_t plaintext_size,
                        uint8_t *envelope, size_t envelope_capacity,
                        size_t *envelope_size, const char **error);
int keyseal_open_buffer(enum keyseal_backend backend,
                        enum tpm_seal_policy policy, const uint8_t *envelope,
                        size_t envelope_size, uint8_t *plaintext,
                        size_t plaintext_capacity, size_t *plaintext_size,
                        uint32_t *generation, const char **error);

const char *keyseal_mode_name(enum keyseal_mode mode);
const char *keyseal_state_name(enum keyseal_state state);
const char *keyseal_backend_name(enum keyseal_backend backend);

#if CONFIG_SELFTEST
/* Test-only policy digest override for the test backend mismatch cases. */
void keyseal_test_set_pcr_digest(enum tpm_seal_policy policy,
                                 const uint8_t digest[TPM_PCR_DIGEST_SIZE]);
void keyseal_test_clear_pcr_digest(void);

/* Drive the boot policy against test paths instead of the /mnt defaults. */
int keyseal_test_apply_paths(const char *sealed_path,
                             const char *plaintext_path,
                             enum keyseal_mode mode,
                             enum tpm_seal_policy policy);
void keyseal_test_reset(void);
#endif

#endif /* KERNEL_KEYSEAL_H */
