#ifndef KERNEL_MODULE_CERTIFICATE_H
#define KERNEL_MODULE_CERTIFICATE_H

#include <stdint.h>

#include <kernel/module_keyring.h>

/*
 * M36 compact canonical RSA-2048/SHA-256 key certificate.
 *
 * The certificate is a fixed 608-byte structure. The first 352 bytes are the
 * signed body; the trailing 256 bytes are an RSASSA-PKCS1-v1_5 SHA-256
 * signature over those body bytes computed by the issuer key. All integer
 * fields are little-endian, matching the x86-64 target and the build-time
 * fixture generator.
 *
 * A chain is imported in issuer-first order. The issuer must already be
 * trusted; depth is recomputed from the issuer rather than trusted from the
 * certificate, and is bounded by MODULE_KEY_MAX_CHAIN_DEPTH. The subject
 * fingerprint must equal SHA-256(subject modulus), and an issuer fingerprint
 * equal to the subject fingerprint is rejected as a cycle.
 */
#define MODULE_CERTIFICATE_MAGIC 0x4D333643u /* "M36C" */
#define MODULE_CERTIFICATE_VERSION 1u
#define MODULE_CERTIFICATE_BODY_SIZE 352u
#define MODULE_CERTIFICATE_SIZE 608u

struct module_key_certificate {
    uint32_t magic;
    uint16_t version;
    uint16_t body_size;
    uint32_t subject_id;
    uint32_t depth;
    uint64_t not_before;
    uint64_t not_after;
    uint8_t issuer_fingerprint[MODULE_KEY_FINGERPRINT_BYTES];
    uint8_t subject_modulus[MODULE_KEY_MODULUS_BYTES];
    uint8_t subject_fingerprint[MODULE_KEY_FINGERPRINT_BYTES];
    uint8_t signature[RSA2048_BYTES];
} __attribute__((packed));

/*
 * Validate and import one certificate. The issuer must be a currently trusted
 * key, the certificate body must be inside its validity window, the signature
 * must verify, and the subject id/fingerprint must not already be reserved.
 * Returns 0 on success; denials are audited with AUDIT_TYPE_MODULE_KEY_DENIED
 * and success with AUDIT_TYPE_MODULE_KEY_PROVISION.
 */
int module_keyring_import_certificate(
    const struct module_key_certificate *certificate, const char **error);

#endif /* KERNEL_MODULE_CERTIFICATE_H */
