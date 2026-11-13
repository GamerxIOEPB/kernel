#ifndef KERNEL_MODULE_SIGNATURE_H
#define KERNEL_MODULE_SIGNATURE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/compiler.h>

#define KMOD_SIGNATURE_TRAILER_SIZE 320u
#define KMOD_SIGNATURE_VERSION 1u
#define KMOD_SIGNATURE_ALGORITHM_RSA2048_SHA256 1u

/*
 * The trailer is appended after the complete ELF file. It covers every byte
 * before it, including the ELF section table, so verification and parsing see
 * the same payload. A module without this trailer is unsigned and is denied by
 * the normal loader.
 */
struct kmod_signature_trailer {
    uint8_t magic[8];
    uint32_t version;
    uint32_t algorithm;
    uint32_t key_id;
    uint32_t reserved;
    uint64_t signed_size;
    uint8_t digest[32];
    uint8_t signature[256];
} KERNEL_PACKED;

_Static_assert(sizeof(struct kmod_signature_trailer) ==
                   KMOD_SIGNATURE_TRAILER_SIZE,
               "module signature trailer size mismatch");

struct kmod_signature_info {
    uint32_t version;
    uint32_t algorithm;
    uint32_t key_id;
    uint64_t signed_size;
    uint8_t digest[32];
};

bool kmod_signature_present(const void *data, size_t size);

/* Best-effort key id from the trailer, or 0 when no trailer is present. */
uint32_t kmod_signature_peek_key_id(const void *data, size_t size);

/*
 * Verify a signed module. Returns 0 on success. An absent trailer, malformed
 * header, digest mismatch, or RSA failure returns a negative UAPI error and
 * sets *error to a static description.
 */
int kmod_signature_verify(const void *data, size_t size,
                          struct kmod_signature_info *info,
                          const char **error);

/* Static test trust anchor; see certs/README.md. */
const uint8_t *kmod_signature_modulus(size_t *length);
const uint8_t *kmod_signature_key_fingerprint(size_t *length);
uint32_t kmod_signature_key_id(void);

#endif /* KERNEL_MODULE_SIGNATURE_H */
