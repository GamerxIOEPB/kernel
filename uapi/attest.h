#ifndef UAPI_ATTEST_H
#define UAPI_ATTEST_H

#include <stdint.h>

/*
 * M44 remote-attestation ABI.
 *
 * attest_quote (74) returns a self-describing record containing the AK public
 * area and fingerprint, the selected PCR values, a TPM2 quote (TPMS_ATTEST),
 * and the TPMT_SIGNATURE over it. All multi-byte integers in the header and
 * the log chunk are native little endian; the embedded TPM structures retain
 * their big-endian TPM wire encoding.
 *
 * attest_log (75) pages through the captured TCG2 event log and the kernel
 * measurement log. A zero output pointer with zero capacity queries the total
 * length, so a caller can size its buffer before reading bounded chunks.
 */

#define UAPI_ATTEST_QUOTE_MAGIC   0x51545441u /* "ATTQ" */
#define UAPI_ATTEST_QUOTE_VERSION 1u
#define UAPI_ATTEST_NONCE_MAX     64u
#define UAPI_ATTEST_PCR_MAX       8u
#define UAPI_ATTEST_PCR_BYTES     32u
#define UAPI_ATTEST_PCR_MASK_BITS 24u
#define UAPI_ATTEST_QUOTE_HEADER_SIZE 176u

#define UAPI_ATTEST_QUOTE_FLAG_TPM  0x0001u
#define UAPI_ATTEST_QUOTE_FLAG_TEST 0x0002u

struct uapi_attest_quote_header {
    uint32_t magic;
    uint16_t version;
    uint16_t flags;
    uint32_t size;
    uint32_t nonce_size;
    uint32_t pcr_count;
    uint32_t quote_size;
    uint32_t signature_size;
    uint32_t ak_public_size;
    uint8_t ak_fingerprint[32];
    uint8_t nonce[UAPI_ATTEST_NONCE_MAX];
    uint8_t pcr_selection[3];
    uint8_t pcr_reserved[5];
    uint8_t pcr_digest[UAPI_ATTEST_PCR_BYTES];
    uint8_t reserved[8];
};

_Static_assert(sizeof(struct uapi_attest_quote_header) ==
                   UAPI_ATTEST_QUOTE_HEADER_SIZE,
               "attest quote header size must stay stable");

/*
 * Quote payload layout, immediately after the header:
 *   ak_public[ak_public_size]
 *   pcr_values[pcr_count][32]
 *   quote[quote_size]          (TPMS_ATTEST body)
 *   signature[signature_size]  (TPMT_SIGNATURE)
 */

#define UAPI_ATTEST_LOG_MAGIC   0x474C5441u /* "ATLG" */
#define UAPI_ATTEST_LOG_VERSION 1u
#define UAPI_ATTEST_LOG_HEADER_SIZE 40u

#define UAPI_ATTEST_LOG_KIND_TCG2   0u
#define UAPI_ATTEST_LOG_KIND_KERNEL 1u
#define UAPI_ATTEST_LOG_CHUNK_MAX   4096u

struct uapi_attest_log_chunk {
    uint32_t magic;
    uint16_t version;
    uint16_t kind;
    uint64_t total;
    uint64_t offset;
    uint32_t size;
    uint32_t flags;
    uint64_t reserved;
};

_Static_assert(sizeof(struct uapi_attest_log_chunk) ==
                   UAPI_ATTEST_LOG_HEADER_SIZE,
               "attest log chunk header size must stay stable");

/*
 * Serialized kernel measurement log (UAPI_ATTEST_LOG_KIND_KERNEL). Each entry
 * records the digest that was extended into PCR 10 and the resulting chain
 * value, so a verifier can replay the chain without kernel internals.
 */
#define UAPI_ATTEST_MEAS_LOG_MAGIC   0x314C4D41u /* "AML1" */
#define UAPI_ATTEST_MEAS_LOG_VERSION 1u
#define UAPI_ATTEST_MEAS_ENTRY_SIZE  248u
#define UAPI_ATTEST_MEAS_LABEL_MAX   48u
#define UAPI_ATTEST_MEAS_DATA_MAX    128u

#define UAPI_ATTEST_MEAS_FLAG_TPM_BACKED 0x00000001u
#define UAPI_ATTEST_MEAS_FLAG_REPLAYED   0x00000002u
#define UAPI_ATTEST_MEAS_FLAG_PCR_MATCH  0x00000004u

struct uapi_attest_meas_header {
    uint32_t magic;
    uint16_t version;
    uint16_t entry_size;
    uint32_t count;
    uint32_t module_measurements;
    uint32_t flags;
    uint8_t initial[UAPI_ATTEST_PCR_BYTES];
    uint8_t final[UAPI_ATTEST_PCR_BYTES];
    uint8_t reserved[12];
};

_Static_assert(sizeof(struct uapi_attest_meas_header) == 96u,
               "attest measurement header size must stay stable");

struct uapi_attest_meas_entry {
    uint16_t label_length;
    uint16_t data_length;
    uint32_t reserved;
    uint8_t digest[UAPI_ATTEST_PCR_BYTES];
    uint8_t chain[UAPI_ATTEST_PCR_BYTES];
    char label[UAPI_ATTEST_MEAS_LABEL_MAX];
    uint8_t data[UAPI_ATTEST_MEAS_DATA_MAX];
};

_Static_assert(sizeof(struct uapi_attest_meas_entry) ==
                   UAPI_ATTEST_MEAS_ENTRY_SIZE,
               "attest measurement entry size must stay stable");

#endif /* UAPI_ATTEST_H */
