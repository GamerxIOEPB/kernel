#ifndef KERNEL_MODULE_KEYRING_H
#define KERNEL_MODULE_KEYRING_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/rsa.h>

/*
 * M31 module-signing keyring.
 *
 * The keyring holds a small fixed set of RSA-2048 public keys. A key is
 * provisioned once, can be rotated out, and can be revoked. Revocation is
 * permanent for the lifetime of the boot: a revoked id or fingerprint cannot
 * be re-provisioned, so withdrawing a key cannot be undone by reloading the
 * same material under the same or a different id. Key state is volatile and
 * rebuilt on every boot from the compiled-in boot anchor.
 */
#define MODULE_KEYRING_CAPACITY 8u
#define MODULE_KEY_MODULUS_BYTES RSA2048_BYTES
#define MODULE_KEY_FINGERPRINT_BYTES 32u
#define MODULE_KEY_ID_NONE 0u
#define MODULE_KEY_ID_BOOT 1u

enum module_key_state {
    MODULE_KEY_STATE_EMPTY = 0u,
    MODULE_KEY_STATE_TRUSTED = 1u,
    MODULE_KEY_STATE_REVOKED = 2u,
};

/* A copied key snapshot, safe to use after the keyring is unlocked. */
struct module_key_material {
    uint32_t id;
    uint32_t state;
    uint8_t modulus[MODULE_KEY_MODULUS_BYTES];
    uint8_t fingerprint[MODULE_KEY_FINGERPRINT_BYTES];
};

struct module_key_info {
    uint32_t id;
    uint32_t state;
    uint8_t fingerprint[MODULE_KEY_FINGERPRINT_BYTES];
};

struct module_keyring_stats {
    uint64_t provisions;
    uint64_t rotations;
    uint64_t revocations;
    uint64_t verifications;
    uint64_t verification_failures;
    uint32_t trusted;
    uint32_t revoked;
    uint32_t capacity;
    uint32_t reserved;
};

/* Initialize an empty keyring and provision the compiled-in boot anchor. */
void module_keyring_init(void);

/*
 * Provision a trusted key. The caller supplies the full 256-byte modulus and
 * its SHA-256 fingerprint. A duplicate id, duplicate fingerprint, malformed
 * modulus, or mismatched fingerprint is rejected. Returns 0 on success.
 */
int module_keyring_provision(uint32_t id, const uint8_t *modulus,
                             size_t length, const uint8_t *fingerprint,
                             const char **error);

/*
 * Rotate from a trusted key to another trusted key. The old key becomes
 * revoked atomically and remains unusable, including for re-provisioning.
 */
int module_keyring_rotate(uint32_t current_id, uint32_t next_id,
                          const char **error);

/* Revoke a trusted key. The id and its material stay reserved. */
int module_keyring_revoke(uint32_t id, const char **error);

/*
 * Copy the material for a usable key. Returns -UAPI_EINVAL for an unknown id
 * and -UAPI_EACCES for a revoked key.
 */
int module_keyring_acquire(uint32_t id, struct module_key_material *material,
                           const char **error);

/* Signature verification accounting, called by the module verifier. */
void module_keyring_record_verification(bool success);

bool module_keyring_info(uint32_t index, struct module_key_info *info);
uint32_t module_keyring_trusted_count(void);
uint32_t module_keyring_revoked_count(void);
void module_keyring_snapshot(struct module_keyring_stats *stats);
void module_keyring_report(void);

#endif /* KERNEL_MODULE_KEYRING_H */
