#ifndef USER_ATTEST_PROBE_H
#define USER_ATTEST_PROBE_H

#include <stdint.h>

/*
 * M44 evidence bundle written by /bin/attestprobe.
 *
 * The probe obtains a quote and both logs through the public syscalls, then
 * writes one self-describing file that a host verifier can extract from a KFS
 * image without knowing the filesystem layout. All fields are native little
 * endian; the embedded quote and logs retain their wire formats.
 */
#define ATTEST_PROBE_BUNDLE_MAGIC   0x4234344Du /* "M44B" */
#define ATTEST_PROBE_BUNDLE_VERSION 1u
#define ATTEST_PROBE_BUNDLE_SIZE    112u

struct attest_probe_bundle {
    uint32_t magic;
    uint16_t version;
    uint16_t header_size;
    uint32_t total_size;
    uint32_t quote_size;
    uint32_t tcg2_size;
    uint32_t measure_size;
    uint32_t nonce_size;
    uint32_t pcr_mask;
    uint32_t quote_flags;
    uint8_t nonce[64];
    uint32_t status;
    uint32_t reserved[2];
};

_Static_assert(sizeof(struct attest_probe_bundle) == ATTEST_PROBE_BUNDLE_SIZE,
               "attest probe bundle header size must stay stable");

#endif /* USER_ATTEST_PROBE_H */
