#ifndef KERNEL_ATTEST_H
#define KERNEL_ATTEST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/attest.h>

#include <kernel/tpm.h>

/*
 * M44 remote attestation.
 *
 * The real backend creates an endorsement-hierarchy ECC P-256 attestation key
 * inside the TPM and quotes a caller-selected PCR set with a caller nonce.
 * The test backend is compiled only into CONFIG_SELFTEST kernels, is marked in
 * the quote flags, and never claims a TPM signature.
 */
#define ATTEST_AK_PUBLIC_MAX TPM_AK_PUBLIC_MAX
#define ATTEST_QUOTE_MAX TPM_QUOTE_MAX
#define ATTEST_SIGNATURE_MAX TPM_SIGNATURE_MAX
#define ATTEST_QUOTE_BUFFER_MAX \
    (UAPI_ATTEST_QUOTE_HEADER_SIZE + ATTEST_AK_PUBLIC_MAX + \
     UAPI_ATTEST_PCR_MAX * UAPI_ATTEST_PCR_BYTES + ATTEST_QUOTE_MAX + \
     ATTEST_SIGNATURE_MAX)

enum attest_backend {
    ATTEST_BACKEND_TPM = 1,
    ATTEST_BACKEND_TEST = 2,
};

enum attest_log_kind {
    ATTEST_LOG_TCG2 = UAPI_ATTEST_LOG_KIND_TCG2,
    ATTEST_LOG_KERNEL = UAPI_ATTEST_LOG_KIND_KERNEL,
};

struct attest_stats {
    uint64_t quotes;
    uint64_t quote_failures;
    uint64_t log_reads;
    uint64_t log_failures;
    uint64_t denials;
    uint32_t backend;
    bool ak_ready;
    uint8_t ak_fingerprint[UAPI_ATTEST_PCR_BYTES];
};

/*
 * Build a quote into `buffer`. The buffer must hold the complete header and
 * payload. Returns 0 and the written size, or a negative UAPI error. Every
 * failure is recorded as a denial.
 */
int attest_quote(enum attest_backend backend, const uint8_t *nonce,
                 size_t nonce_size, uint32_t pcr_mask, uint8_t *buffer,
                 size_t buffer_size, size_t *written);

/* Total bytes for a log kind, or a negative error. */
int attest_log_total(enum attest_log_kind kind, size_t *total);

/*
 * Copy a bounded chunk: a uapi_attest_log_chunk header followed by data. The
 * capacity must include the header. `written` receives header plus copied data.
 */
int attest_log_read(enum attest_log_kind kind, size_t offset, uint8_t *buffer,
                    size_t capacity, size_t *written);

const struct attest_stats *attest_get_stats(void);
const char *attest_backend_name(enum attest_backend backend);

#if CONFIG_SELFTEST
/* Deterministic PCR values for the test backend and PCR-binding checks. */
void attest_test_set_pcr(uint32_t index,
                         const uint8_t digest[UAPI_ATTEST_PCR_BYTES]);
void attest_test_clear_pcrs(void);

/*
 * Failure injection for the TPM paths that ordinary cells cannot reach:
 * 1 = TPM reported ready but stopped; 2 = malformed/unusable AK.
 */
void attest_test_set_fail_mode(uint32_t mode);
void attest_test_reset(void);
#endif

#endif /* KERNEL_ATTEST_H */
