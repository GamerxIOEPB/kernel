#ifndef KERNEL_RSA_H
#define KERNEL_RSA_H

#include <stdbool.h>
#include <stdint.h>

#define RSA2048_BYTES 256u
#define RSA2048_LIMBS 32u

struct rsa2048_public_key {
    const uint8_t *modulus;
    uint32_t exponent;
};

/*
 * Compute signature^exponent mod modulus into output. Returns false when the
 * signature is not a canonical value below the modulus or the arguments are
 * malformed. This is public-key arithmetic only; the kernel never performs a
 * private-key operation.
 */
bool rsa2048_public_op(const struct rsa2048_public_key *key,
                       const uint8_t signature[RSA2048_BYTES],
                       uint8_t output[RSA2048_BYTES]);

/*
 * Verify an RSASSA-PKCS1-v1_5 signature with SHA-256. The whole encoded
 * block is rebuilt and compared, so non-canonical padding is rejected.
 */
bool rsa2048_verify_pkcs1_sha256(const struct rsa2048_public_key *key,
                                 const uint8_t digest[32],
                                 const uint8_t signature[RSA2048_BYTES]);

#endif /* KERNEL_RSA_H */
