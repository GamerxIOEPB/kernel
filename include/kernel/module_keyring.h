#ifndef KERNEL_MODULE_KEYRING_H
#define KERNEL_MODULE_KEYRING_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/rsa.h>

/*
 * M31/M36 module-signing keyring.
 *
 * The keyring holds a small fixed set of RSA-2048 public keys. A key is
 * provisioned once, can be rotated out, and can be revoked. Revocation is
 * permanent for the lifetime of the boot: a revoked id or fingerprint cannot
 * be re-provisioned, so withdrawing a key cannot be undone by reloading the
 * same material under the same or a different id.
 *
 * M36 adds validity windows, issuer/subject linkage, bounded chain depth, an
 * EXPIRED tombstone state, and a checksummed persistent KFS store. Validity
 * windows are expressed in monotonic seconds since kernel boot because the
 * kernel has no wall-clock source. A window is half-open:
 * not_before <= now < not_after.
 */
#define MODULE_KEYRING_CAPACITY 8u
#define MODULE_KEY_MODULUS_BYTES RSA2048_BYTES
#define MODULE_KEY_FINGERPRINT_BYTES 32u
#define MODULE_KEY_ID_NONE 0u
#define MODULE_KEY_ID_BOOT 1u
#define MODULE_KEY_MAX_CHAIN_DEPTH 2u

#define MODULE_KEY_STORE_MAGIC 0x4D4B53544F524531ull /* "MKSTORE1" */
#define MODULE_KEY_STORE_VERSION 1u
#define MODULE_KEY_STORE_PATH_MAX 128u
#define MODULE_KEY_STORE_HEADER_SIZE 56u
#define MODULE_KEY_STORE_RECORD_SIZE 352u

/*
 * M45 revocation state is an optional trailer after the M36 records. A store
 * written before any revocation bundle has no trailer and keeps the exact M36
 * byte layout. Once a bundle is applied, export appends this trailer so the
 * revocation serial and tombstones travel together through the M43 sealed
 * envelope. The trailer checksum covers the complete preceding store.
 */
#define MODULE_KEY_STORE_TRAILER_MAGIC 0x3130305645524B4Dull /* "MKREV001" */
#define MODULE_KEY_STORE_TRAILER_VERSION 1u
#define MODULE_KEY_STORE_TRAILER_SIZE 56u
#define MODULE_KEY_STORE_MAX_BYTES \
    (MODULE_KEY_STORE_HEADER_SIZE + \
     MODULE_KEYRING_CAPACITY * MODULE_KEY_STORE_RECORD_SIZE + \
     MODULE_KEY_STORE_TRAILER_SIZE)

enum module_key_state {
    MODULE_KEY_STATE_EMPTY = 0u,
    MODULE_KEY_STATE_TRUSTED = 1u,
    MODULE_KEY_STATE_REVOKED = 2u,
    MODULE_KEY_STATE_EXPIRED = 3u,
};

/* A copied key snapshot, safe to use after the keyring is unlocked. */
struct module_key_material {
    uint32_t id;
    uint32_t state;
    uint32_t depth;
    uint8_t modulus[MODULE_KEY_MODULUS_BYTES];
    uint8_t fingerprint[MODULE_KEY_FINGERPRINT_BYTES];
    uint8_t issuer_fingerprint[MODULE_KEY_FINGERPRINT_BYTES];
    uint64_t not_before;
    uint64_t not_after;
};

struct module_key_info {
    uint32_t id;
    uint32_t state;
    uint32_t depth;
    uint8_t fingerprint[MODULE_KEY_FINGERPRINT_BYTES];
    uint8_t issuer_fingerprint[MODULE_KEY_FINGERPRINT_BYTES];
    uint64_t not_before;
    uint64_t not_after;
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
    uint64_t certificates;
    uint64_t store_saves;
    uint64_t store_loads;
    uint64_t store_errors;
    uint32_t expired;
    uint32_t chain_depth;
    uint64_t revocation_serial;
    uint64_t revocation_applies;
};

/* Persistent key-store layout. All fields are little-endian host values. */
struct module_key_store_header {
    uint64_t magic;
    uint32_t version;
    uint32_t record_size;
    uint32_t record_count;
    uint32_t reserved;
    uint8_t checksum[32];
};

struct module_key_store_record {
    uint32_t id;
    uint32_t state;
    uint32_t depth;
    uint32_t reserved;
    uint64_t not_before;
    uint64_t not_after;
    uint8_t issuer_fingerprint[MODULE_KEY_FINGERPRINT_BYTES];
    uint8_t modulus[MODULE_KEY_MODULUS_BYTES];
    uint8_t fingerprint[MODULE_KEY_FINGERPRINT_BYTES];
};

struct module_key_store_trailer {
    uint64_t magic;
    uint32_t version;
    uint32_t reserved;
    uint64_t revocation_serial;
    uint8_t checksum[32];
};

/* One authenticated revocation-bundle entry, keyed by id and fingerprint. */
struct module_key_revocation_entry {
    uint32_t id;
    uint32_t reserved;
    uint8_t fingerprint[MODULE_KEY_FINGERPRINT_BYTES];
};

/*
 * Persistence callback invoked after an in-memory revocation commit. The
 * keyring stays changed while the callback writes the store; a failure rolls
 * every changed slot and the serial back before returning to the caller.
 */
typedef int (*module_keyring_persist_fn)(const char **error);

/* Initialize an empty keyring and provision the compiled-in boot anchor. */
void module_keyring_init(void);

/*
 * Provision a trusted key. The caller supplies the full 256-byte modulus and
 * its SHA-256 fingerprint. A duplicate id, duplicate fingerprint, malformed
 * modulus, or mismatched fingerprint is rejected. This legacy path assigns an
 * unbounded validity window and chain depth zero. Returns 0 on success.
 */
int module_keyring_provision(uint32_t id, const uint8_t *modulus,
                             size_t length, const uint8_t *fingerprint,
                             const char **error);

/*
 * Rotate from a trusted key to another trusted key. The old key becomes
 * revoked atomically and remains unusable, including for re-provisioning.
 * Expired or not-yet-valid keys cannot be rotated from or to.
 */
int module_keyring_rotate(uint32_t current_id, uint32_t next_id,
                          const char **error);

/* Revoke a trusted key. The id and its material stay reserved. */
int module_keyring_revoke(uint32_t id, const char **error);

/*
 * Apply a signed-bundle revocation set atomically. Every entry must name a
 * provisioned key and match its fingerprint; a stale serial, duplicate entry,
 * unknown key, or persistence failure leaves the keyring and serial unchanged.
 * Already-revoked entries are accepted so a newer bundle can repeat them.
 */
int module_keyring_revocation_apply(
    uint64_t serial, const struct module_key_revocation_entry *entries,
    uint32_t count, module_keyring_persist_fn persist, const char **error);

/* Last successfully applied revocation serial (0 when none). */
uint64_t module_keyring_revocation_serial(void);

/*
 * Copy the material for a usable key. Returns -UAPI_EINVAL for an unknown id,
 * -UAPI_EACCES for a revoked or expired key, and -UAPI_EACCES with a
 * not-yet-valid message outside the lower window boundary.
 */
int module_keyring_acquire(uint32_t id, struct module_key_material *material,
                           const char **error);

/* Signature verification accounting, called by the module verifier. */
void module_keyring_record_verification(bool success);

bool module_keyring_info(uint32_t index, struct module_key_info *info);
uint32_t module_keyring_trusted_count(void);
uint32_t module_keyring_revoked_count(void);
uint32_t module_keyring_expired_count(void);
void module_keyring_snapshot(struct module_keyring_stats *stats);
void module_keyring_report(void);

/*
 * Persistent store. Save writes a header plus one record per occupied slot to
 * a temporary file, fsyncs it, renames it over the destination, and fsyncs the
 * result. Load validates the header, exact file size, SHA-256 checksum, every
 * record's modulus/fingerprint/state/window/linkage, and conflicts with the
 * live keyring before applying anything. Tombstones are preserved.
 */
int module_keyring_store_save(const char *path, const char **error);
int module_keyring_store_load(const char *path, const char **error);

/*
 * Buffer form of the M36 key-store format. Export serializes the live keyring
 * (including tombstones) with the same header/checksum used on disk. Import
 * performs the full header, checksum, record, capacity, and conflict
 * validation before it changes the live keyring, so a failed import is
 * atomic from the caller's perspective.
 */
int module_keyring_store_export(uint8_t *buffer, size_t capacity, size_t *size,
                                const char **error);
int module_keyring_store_import(const uint8_t *buffer, size_t size,
                                const char **error);

/* Monotonic seconds used for validity checks. */
uint64_t module_keyring_now_seconds(void);

/* Test-only deterministic clock and keyring reset hooks. */
void module_keyring_test_set_now(uint64_t seconds);
void module_keyring_test_clear_now(void);
void module_keyring_test_reset(void);

#endif /* KERNEL_MODULE_KEYRING_H */
