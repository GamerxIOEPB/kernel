#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/heap.h>
#include <kernel/log.h>
#include <kernel/module_certificate.h>
#include <kernel/module_keyring.h>
#include <kernel/module_signature_key.h>
#include <kernel/panic.h>
#include <kernel/rsa.h>
#include <kernel/sha256.h>
#include <kernel/spinlock.h>
#include <kernel/string.h>
#include <kernel/timer.h>
#include <kernel/vfs.h>

struct module_key {
    uint32_t id;
    uint32_t state;
    uint32_t depth;
    uint8_t modulus[MODULE_KEY_MODULUS_BYTES];
    uint8_t fingerprint[MODULE_KEY_FINGERPRINT_BYTES];
    uint8_t issuer_fingerprint[MODULE_KEY_FINGERPRINT_BYTES];
    uint64_t not_before;
    uint64_t not_after;
};

_Static_assert(sizeof(struct module_key_certificate) ==
                   MODULE_CERTIFICATE_SIZE,
               "module certificate layout changed");
_Static_assert(offsetof(struct module_key_certificate, signature) ==
                   MODULE_CERTIFICATE_BODY_SIZE,
               "module certificate body layout changed");
_Static_assert(sizeof(struct module_key_store_header) == 56u,
               "module key store header layout changed");
_Static_assert(sizeof(struct module_key_store_record) == 352u,
               "module key store record layout changed");
_Static_assert(sizeof(struct module_key_store_trailer) == 56u,
               "module key store trailer layout changed");

static struct module_key keys[MODULE_KEYRING_CAPACITY];
static struct module_keyring_stats stats;
static struct spinlock keyring_lock = SPINLOCK_INITIALIZER;
static bool keyring_initialized;
static bool test_time_override;
static uint64_t test_time_seconds;
static uint64_t revocation_serial;

static const struct vfs_cred keyring_root_cred = {0u, 0u};

static int keyring_error(const char **error, const char *message, int status)
{
    if (error != NULL) {
        *error = message;
    }
    return status;
}

uint64_t module_keyring_now_seconds(void)
{
    if (test_time_override) {
        return test_time_seconds;
    }
    return clock_monotonic_ns() / 1000000000ull;
}

void module_keyring_test_set_now(uint64_t seconds)
{
    test_time_override = true;
    test_time_seconds = seconds;
}

void module_keyring_test_clear_now(void)
{
    test_time_override = false;
    test_time_seconds = 0;
}

static bool keyring_window_valid(const struct module_key *key, uint64_t now)
{
    return now >= key->not_before && now < key->not_after;
}

static bool keyring_window_starts_later(const struct module_key *key,
                                        uint64_t now)
{
    return now < key->not_before;
}

static struct module_key *keyring_find_locked(uint32_t id)
{
    for (uint32_t i = 0; i < MODULE_KEYRING_CAPACITY; i++) {
        if (keys[i].state != MODULE_KEY_STATE_EMPTY && keys[i].id == id) {
            return &keys[i];
        }
    }
    return NULL;
}

static struct module_key *keyring_find_fingerprint_locked(
    const uint8_t fingerprint[MODULE_KEY_FINGERPRINT_BYTES])
{
    for (uint32_t i = 0; i < MODULE_KEYRING_CAPACITY; i++) {
        if (keys[i].state != MODULE_KEY_STATE_EMPTY &&
            memcmp(keys[i].fingerprint, fingerprint,
                   MODULE_KEY_FINGERPRINT_BYTES) == 0) {
            return &keys[i];
        }
    }
    return NULL;
}

static bool keyring_canonical_modulus(const uint8_t *modulus)
{
    if (modulus == NULL || (modulus[0] & 0x80u) == 0u ||
        (modulus[MODULE_KEY_MODULUS_BYTES - 1u] & 1u) == 0u) {
        return false;
    }
    for (uint32_t i = 0; i < MODULE_KEY_MODULUS_BYTES; i++) {
        if (modulus[i] != 0u) {
            return true;
        }
    }
    return false;
}

static bool keyring_expire_locked(struct module_key *key)
{
    if (key->state != MODULE_KEY_STATE_TRUSTED) {
        return false;
    }
    key->state = MODULE_KEY_STATE_EXPIRED;
    if (stats.trusted > 0u) {
        stats.trusted--;
    }
    stats.expired++;
    return true;
}

/*
 * Check whether a key may authorize a new operation now. Expiry transitions
 * are reported through *expired so the caller can release the spinlock before
 * emitting the audit record.
 */
static int keyring_check_usable_locked(struct module_key *key, uint64_t now,
                                       const char **error, bool *expired)
{
    if (key->state == MODULE_KEY_STATE_REVOKED) {
        return keyring_error(error, "module signing key is revoked",
                             -UAPI_EACCES);
    }
    if (key->state == MODULE_KEY_STATE_EXPIRED) {
        return keyring_error(error, "module signing key has expired",
                             -UAPI_EACCES);
    }
    if (key->state != MODULE_KEY_STATE_TRUSTED) {
        return keyring_error(error, "module signing key is not provisioned",
                             -UAPI_EINVAL);
    }
    if (keyring_window_starts_later(key, now)) {
        return keyring_error(error, "module signing key is not yet valid",
                             -UAPI_EACCES);
    }
    if (!keyring_window_valid(key, now)) {
        if (expired != NULL && keyring_expire_locked(key)) {
            *expired = true;
        }
        return keyring_error(error, "module signing key has expired",
                             -UAPI_EACCES);
    }
    return 0;
}

static void keyring_reset_locked(void)
{
    memset(keys, 0, sizeof(keys));
    memset(&stats, 0, sizeof(stats));
    stats.capacity = MODULE_KEYRING_CAPACITY;
    revocation_serial = 0u;
}

static int keyring_provision_locked(uint32_t id, const uint8_t *modulus,
                                    const uint8_t *fingerprint,
                                    const char **error)
{
    struct module_key *slot = NULL;

    if (id == MODULE_KEY_ID_NONE) {
        return keyring_error(error, "module key id is invalid", -UAPI_EINVAL);
    }
    if (!keyring_canonical_modulus(modulus) || fingerprint == NULL) {
        return keyring_error(error, "module key material is invalid",
                             -UAPI_EINVAL);
    }
    for (uint32_t i = 0; i < MODULE_KEYRING_CAPACITY; i++) {
        if (keys[i].state == MODULE_KEY_STATE_EMPTY) {
            if (slot == NULL) {
                slot = &keys[i];
            }
            continue;
        }
        if (keys[i].id == id) {
            return keyring_error(error,
                                 "module signing key id is already provisioned",
                                 -UAPI_EEXIST);
        }
        if (memcmp(keys[i].fingerprint, fingerprint,
                   MODULE_KEY_FINGERPRINT_BYTES) == 0) {
            return keyring_error(error,
                                 "module key material is already provisioned",
                                 -UAPI_EEXIST);
        }
    }
    if (slot == NULL) {
        return keyring_error(error, "module keyring is full", -UAPI_ENOMEM);
    }

    slot->id = id;
    slot->state = MODULE_KEY_STATE_TRUSTED;
    slot->depth = 0u;
    memcpy(slot->modulus, modulus, MODULE_KEY_MODULUS_BYTES);
    memcpy(slot->fingerprint, fingerprint, MODULE_KEY_FINGERPRINT_BYTES);
    memset(slot->issuer_fingerprint, 0, MODULE_KEY_FINGERPRINT_BYTES);
    slot->not_before = 0u;
    slot->not_after = UINT64_MAX;
    stats.provisions++;
    stats.trusted++;
    return 0;
}

void module_keyring_init(void)
{
    uint64_t flags;
    const char *error = NULL;

    flags = spinlock_lock_irqsave(&keyring_lock);
    if (keyring_initialized) {
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        return;
    }
    keyring_reset_locked();
    keyring_initialized = true;
    if (keyring_provision_locked(MODULE_KEY_ID_BOOT,
                                 module_signature_modulus,
                                 module_signature_key_fingerprint,
                                 &error) != 0) {
        error = error != NULL ? error : "boot module key is invalid";
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        kpanic("module keyring bootstrap failed: %s", error);
    }
    spinlock_unlock_irqrestore(&keyring_lock, flags);

    module_keyring_report();
}

void module_keyring_test_reset(void)
{
    uint64_t flags;
    const char *error = NULL;

    flags = spinlock_lock_irqsave(&keyring_lock);
    keyring_reset_locked();
    keyring_initialized = true;
    if (keyring_provision_locked(MODULE_KEY_ID_BOOT,
                                 module_signature_modulus,
                                 module_signature_key_fingerprint,
                                 &error) != 0) {
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        kpanic("module keyring test reset failed: %s",
               error != NULL ? error : "unknown error");
    }
    spinlock_unlock_irqrestore(&keyring_lock, flags);
}

int module_keyring_provision(uint32_t id, const uint8_t *modulus,
                             size_t length, const uint8_t *fingerprint,
                             const char **error)
{
    uint8_t computed[MODULE_KEY_FINGERPRINT_BYTES];
    uint64_t flags;
    int status;

    if (error != NULL) {
        *error = NULL;
    }
    if (length != MODULE_KEY_MODULUS_BYTES || modulus == NULL ||
        fingerprint == NULL) {
        status = keyring_error(error, "module key material is invalid",
                               -UAPI_EINVAL);
    } else {
        sha256_hash(modulus, length, computed);
        if (memcmp(computed, fingerprint, sizeof(computed)) != 0) {
            status = keyring_error(error,
                                   "module key fingerprint mismatch",
                                   -UAPI_EINVAL);
        } else {
            flags = spinlock_lock_irqsave(&keyring_lock);
            status = keyring_provision_locked(id, modulus, fingerprint, error);
            spinlock_unlock_irqrestore(&keyring_lock, flags);
        }
    }
    if (status == 0) {
        (void)audit_emit(AUDIT_TYPE_MODULE_KEY_PROVISION, 0, id, 0);
    } else {
        (void)audit_emit(AUDIT_TYPE_MODULE_KEY_DENIED, status, id, 0);
    }
    return status;
}

int module_keyring_rotate(uint32_t current_id, uint32_t next_id,
                          const char **error)
{
    struct module_key *current;
    struct module_key *next;
    uint64_t now = module_keyring_now_seconds();
    uint32_t expired_id = MODULE_KEY_ID_NONE;
    uint64_t flags;
    int status = 0;
    bool expired = false;

    if (error != NULL) {
        *error = NULL;
    }
    if (current_id == next_id || current_id == MODULE_KEY_ID_NONE ||
        next_id == MODULE_KEY_ID_NONE) {
        status = keyring_error(error, "module key rotation ids are invalid",
                               -UAPI_EINVAL);
        goto denied;
    }

    flags = spinlock_lock_irqsave(&keyring_lock);
    current = keyring_find_locked(current_id);
    if (current == NULL) {
        status = keyring_error(error,
                               "current module signing key is not provisioned",
                               -UAPI_EINVAL);
        goto unlock_denied;
    }
    if (current->state == MODULE_KEY_STATE_REVOKED) {
        status = keyring_error(error, "current module signing key is revoked",
                               -UAPI_EACCES);
        goto unlock_denied;
    }
    status = keyring_check_usable_locked(current, now, error, &expired);
    if (status != 0) {
        if (expired) {
            expired_id = current_id;
        }
        goto unlock_denied;
    }
    next = keyring_find_locked(next_id);
    if (next == NULL) {
        status = keyring_error(error,
                               "next module signing key is not provisioned",
                               -UAPI_EINVAL);
        goto unlock_denied;
    }
    if (next->state == MODULE_KEY_STATE_REVOKED) {
        status = keyring_error(error, "next module signing key is revoked",
                               -UAPI_EACCES);
        goto unlock_denied;
    }
    status = keyring_check_usable_locked(next, now, error, &expired);
    if (status != 0) {
        if (expired) {
            expired_id = next_id;
        }
        goto unlock_denied;
    }

    current->state = MODULE_KEY_STATE_REVOKED;
    stats.rotations++;
    stats.trusted--;
    stats.revoked++;
    spinlock_unlock_irqrestore(&keyring_lock, flags);
    if (expired_id != MODULE_KEY_ID_NONE) {
        (void)audit_emit(AUDIT_TYPE_MODULE_KEY_EXPIRED, 0, expired_id, now);
    }
    (void)audit_emit(AUDIT_TYPE_MODULE_KEY_ROTATE, 0, next_id, current_id);
    return 0;

unlock_denied:
    spinlock_unlock_irqrestore(&keyring_lock, flags);
    if (expired_id != MODULE_KEY_ID_NONE) {
        (void)audit_emit(AUDIT_TYPE_MODULE_KEY_EXPIRED, 0, expired_id, now);
    }
denied:
    (void)audit_emit(AUDIT_TYPE_MODULE_KEY_DENIED, status, next_id,
                     current_id);
    return status;
}

int module_keyring_revoke(uint32_t id, const char **error)
{
    struct module_key *key;
    uint64_t now = module_keyring_now_seconds();
    uint64_t flags;
    int status = 0;
    bool expired = false;

    if (error != NULL) {
        *error = NULL;
    }
    if (id == MODULE_KEY_ID_NONE) {
        status = keyring_error(error, "module key id is invalid", -UAPI_EINVAL);
        goto denied;
    }

    flags = spinlock_lock_irqsave(&keyring_lock);
    key = keyring_find_locked(id);
    if (key == NULL) {
        status = keyring_error(error, "module signing key is not provisioned",
                               -UAPI_EINVAL);
        goto unlock_denied;
    }
    if (key->state == MODULE_KEY_STATE_REVOKED) {
        status = keyring_error(error, "module signing key is already revoked",
                               -UAPI_EACCES);
        goto unlock_denied;
    }
    status = keyring_check_usable_locked(key, now, error, &expired);
    if (status != 0) {
        goto unlock_denied;
    }
    key->state = MODULE_KEY_STATE_REVOKED;
    stats.revocations++;
    stats.trusted--;
    stats.revoked++;
    spinlock_unlock_irqrestore(&keyring_lock, flags);
    (void)audit_emit(AUDIT_TYPE_MODULE_KEY_REVOKE, 0, id, 0);
    return 0;

unlock_denied:
    spinlock_unlock_irqrestore(&keyring_lock, flags);
    if (expired) {
        (void)audit_emit(AUDIT_TYPE_MODULE_KEY_EXPIRED, 0, id, now);
    }
denied:
    (void)audit_emit(AUDIT_TYPE_MODULE_KEY_DENIED, status, id, 0);
    return status;
}

static bool keyring_fingerprint_zero(
    const uint8_t fingerprint[MODULE_KEY_FINGERPRINT_BYTES])
{
    for (uint32_t i = 0; i < MODULE_KEY_FINGERPRINT_BYTES; i++) {
        if (fingerprint[i] != 0u) {
            return false;
        }
    }
    return true;
}

uint64_t module_keyring_revocation_serial(void)
{
    uint64_t serial;
    uint64_t flags = spinlock_lock_irqsave(&keyring_lock);

    serial = revocation_serial;
    spinlock_unlock_irqrestore(&keyring_lock, flags);
    return serial;
}

int module_keyring_revocation_apply(
    uint64_t serial, const struct module_key_revocation_entry *entries,
    uint32_t count, module_keyring_persist_fn persist, const char **error)
{
    struct module_key *targets[MODULE_KEYRING_CAPACITY];
    uint32_t previous_states[MODULE_KEYRING_CAPACITY];
    struct module_keyring_stats previous_stats;
    uint64_t previous_serial;
    uint64_t flags;
    uint32_t target_count = 0u;
    int status = 0;

    if (error != NULL) {
        *error = NULL;
    }
    if (entries == NULL || count == 0u || count > MODULE_KEYRING_CAPACITY ||
        serial == 0u) {
        return keyring_error(error, "revocation bundle entries are invalid",
                             -UAPI_EINVAL);
    }

    flags = spinlock_lock_irqsave(&keyring_lock);
    if (serial <= revocation_serial) {
        status = keyring_error(error, "revocation bundle serial is stale",
                               -UAPI_EACCES);
        goto unlock;
    }
    for (uint32_t i = 0; i < count; i++) {
        struct module_key *key;

        if (entries[i].id == MODULE_KEY_ID_NONE ||
            entries[i].reserved != 0u ||
            keyring_fingerprint_zero(entries[i].fingerprint)) {
            status = keyring_error(error,
                                   "revocation bundle entries are invalid",
                                   -UAPI_EINVAL);
            goto unlock;
        }
        for (uint32_t j = 0; j < i; j++) {
            if (entries[j].id == entries[i].id) {
                if (memcmp(entries[j].fingerprint, entries[i].fingerprint,
                           MODULE_KEY_FINGERPRINT_BYTES) != 0) {
                    status = keyring_error(
                        error, "revocation bundle entries conflict",
                        -UAPI_EINVAL);
                } else {
                    status = keyring_error(
                        error, "revocation bundle entries are duplicated",
                        -UAPI_EINVAL);
                }
                goto unlock;
            }
            if (memcmp(entries[j].fingerprint, entries[i].fingerprint,
                       MODULE_KEY_FINGERPRINT_BYTES) == 0) {
                status = keyring_error(error,
                                       "revocation bundle entries conflict",
                                       -UAPI_EINVAL);
                goto unlock;
            }
        }
        key = keyring_find_locked(entries[i].id);
        if (key == NULL) {
            status = keyring_error(
                error, "revocation bundle names an unknown key",
                -UAPI_EINVAL);
            goto unlock;
        }
        if (memcmp(key->fingerprint, entries[i].fingerprint,
                   MODULE_KEY_FINGERPRINT_BYTES) != 0) {
            status = keyring_error(
                error, "revocation bundle entry does not match the key",
                -UAPI_EINVAL);
            goto unlock;
        }
        targets[target_count] = key;
        target_count++;
    }

    previous_stats = stats;
    previous_serial = revocation_serial;
    for (uint32_t i = 0; i < target_count; i++) {
        previous_states[i] = targets[i]->state;
        if (targets[i]->state == MODULE_KEY_STATE_REVOKED) {
            continue;
        }
        if (targets[i]->state == MODULE_KEY_STATE_TRUSTED) {
            stats.trusted--;
        } else if (targets[i]->state == MODULE_KEY_STATE_EXPIRED) {
            stats.expired--;
        }
        targets[i]->state = MODULE_KEY_STATE_REVOKED;
        stats.revoked++;
        stats.revocations++;
    }
    revocation_serial = serial;
    stats.revocation_serial = serial;
    stats.revocation_applies++;
    spinlock_unlock_irqrestore(&keyring_lock, flags);

    if (persist != NULL) {
        status = persist(error);
        if (status != 0) {
            if (error != NULL && *error == NULL) {
                *error = "revocation bundle persistence failed";
            }
            flags = spinlock_lock_irqsave(&keyring_lock);
            for (uint32_t i = 0; i < target_count; i++) {
                targets[i]->state = previous_states[i];
            }
            stats = previous_stats;
            revocation_serial = previous_serial;
            spinlock_unlock_irqrestore(&keyring_lock, flags);
            return status;
        }
    }
    return 0;

unlock:
    spinlock_unlock_irqrestore(&keyring_lock, flags);
    return status;
}

int module_keyring_acquire(uint32_t id, struct module_key_material *material,
                           const char **error)
{
    struct module_key *key;
    uint64_t now = module_keyring_now_seconds();
    uint64_t flags;
    int status;
    bool expired = false;

    if (error != NULL) {
        *error = NULL;
    }
    if (material == NULL) {
        return keyring_error(error, "module key destination is invalid",
                             -UAPI_EINVAL);
    }

    flags = spinlock_lock_irqsave(&keyring_lock);
    key = keyring_find_locked(id);
    if (key == NULL) {
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        return keyring_error(error, "module signing key is not provisioned",
                             -UAPI_EINVAL);
    }
    status = keyring_check_usable_locked(key, now, error, &expired);
    if (status != 0) {
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        if (expired) {
            (void)audit_emit(AUDIT_TYPE_MODULE_KEY_EXPIRED, 0, id, now);
        }
        return status;
    }
    material->id = key->id;
    material->state = key->state;
    material->depth = key->depth;
    material->not_before = key->not_before;
    material->not_after = key->not_after;
    memcpy(material->modulus, key->modulus, MODULE_KEY_MODULUS_BYTES);
    memcpy(material->fingerprint, key->fingerprint,
           MODULE_KEY_FINGERPRINT_BYTES);
    memcpy(material->issuer_fingerprint, key->issuer_fingerprint,
           MODULE_KEY_FINGERPRINT_BYTES);
    spinlock_unlock_irqrestore(&keyring_lock, flags);
    return 0;
}

int module_keyring_import_certificate(
    const struct module_key_certificate *certificate, const char **error)
{
    struct module_key_certificate cert;
    struct module_key *issuer;
    struct module_key *existing_id;
    struct module_key *existing_fingerprint;
    struct module_key *slot = NULL;
    struct rsa2048_public_key issuer_key;
    uint8_t issuer_modulus[MODULE_KEY_MODULUS_BYTES];
    uint8_t computed[MODULE_KEY_FINGERPRINT_BYTES];
    uint8_t body_digest[SHA256_DIGEST_SIZE];
    uint64_t now = module_keyring_now_seconds();
    uint32_t expected_depth;
    uint64_t flags;
    int status;

    if (error != NULL) {
        *error = NULL;
    }
    if (certificate == NULL) {
        return keyring_error(error, "module certificate is invalid",
                             -UAPI_EINVAL);
    }
    memcpy(&cert, certificate, sizeof(cert));

    if (cert.magic != MODULE_CERTIFICATE_MAGIC ||
        cert.version != MODULE_CERTIFICATE_VERSION ||
        cert.body_size != MODULE_CERTIFICATE_BODY_SIZE) {
        status = keyring_error(error, "module certificate is invalid",
                               -UAPI_EINVAL);
        goto denied;
    }
    if (cert.subject_id == MODULE_KEY_ID_NONE) {
        status = keyring_error(error,
                               "module certificate subject id is invalid",
                               -UAPI_EINVAL);
        goto denied;
    }
    if (cert.depth == 0u) {
        status = keyring_error(error,
                               "module certificate chain depth is invalid",
                               -UAPI_EINVAL);
        goto denied;
    }
    if (!keyring_canonical_modulus(cert.subject_modulus)) {
        status = keyring_error(error, "module certificate modulus is invalid",
                               -UAPI_EINVAL);
        goto denied;
    }
    sha256_hash(cert.subject_modulus, MODULE_KEY_MODULUS_BYTES, computed);
    if (memcmp(computed, cert.subject_fingerprint, sizeof(computed)) != 0) {
        status = keyring_error(error,
                               "module certificate fingerprint mismatch",
                               -UAPI_EINVAL);
        goto denied;
    }
    if (cert.not_before >= cert.not_after) {
        status = keyring_error(error,
                               "module certificate validity window is invalid",
                               -UAPI_EINVAL);
        goto denied;
    }
    if (memcmp(cert.issuer_fingerprint, cert.subject_fingerprint,
               MODULE_KEY_FINGERPRINT_BYTES) == 0) {
        status = keyring_error(error,
                               "module certificate creates an issuer cycle",
                               -UAPI_EINVAL);
        goto denied;
    }
    if (now < cert.not_before) {
        status = keyring_error(error, "module certificate is not yet valid",
                               -UAPI_EACCES);
        goto denied;
    }
    if (now >= cert.not_after) {
        status = keyring_error(error, "module certificate has expired",
                               -UAPI_EACCES);
        goto denied;
    }

    flags = spinlock_lock_irqsave(&keyring_lock);
    issuer = keyring_find_fingerprint_locked(cert.issuer_fingerprint);
    if (issuer == NULL) {
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        status = keyring_error(error,
                               "module certificate issuer is not provisioned",
                               -UAPI_EINVAL);
        goto denied;
    }
    if (issuer->state != MODULE_KEY_STATE_TRUSTED) {
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        status = keyring_error(error,
                               "module certificate issuer is not trusted",
                               -UAPI_EACCES);
        goto denied;
    }
    if (now < issuer->not_before) {
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        status = keyring_error(error,
                               "module certificate issuer is not yet valid",
                               -UAPI_EACCES);
        goto denied;
    }
    if (now >= issuer->not_after) {
        uint32_t issuer_id = issuer->id;
        bool expired = keyring_expire_locked(issuer);

        spinlock_unlock_irqrestore(&keyring_lock, flags);
        if (expired) {
            (void)audit_emit(AUDIT_TYPE_MODULE_KEY_EXPIRED, 0, issuer_id,
                             now);
        }
        status = keyring_error(error, "module certificate issuer has expired",
                               -UAPI_EACCES);
        goto denied;
    }
    expected_depth = issuer->depth + 1u;
    if (cert.depth != expected_depth) {
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        status = keyring_error(error,
                               "module certificate chain depth is invalid",
                               -UAPI_EINVAL);
        goto denied;
    }
    if (expected_depth > MODULE_KEY_MAX_CHAIN_DEPTH) {
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        status = keyring_error(error,
                               "module certificate chain depth limit reached",
                               -UAPI_EACCES);
        goto denied;
    }
    existing_id = keyring_find_locked(cert.subject_id);
    existing_fingerprint =
        keyring_find_fingerprint_locked(cert.subject_fingerprint);
    if (existing_id != NULL || existing_fingerprint != NULL) {
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        status = keyring_error(
            error,
            existing_id != NULL ?
                "module certificate subject id is already provisioned" :
                "module certificate subject is already provisioned",
            -UAPI_EEXIST);
        goto denied;
    }
    memcpy(issuer_modulus, issuer->modulus, MODULE_KEY_MODULUS_BYTES);
    spinlock_unlock_irqrestore(&keyring_lock, flags);

    issuer_key.modulus = issuer_modulus;
    issuer_key.exponent = 65537u;
    sha256_hash(&cert, MODULE_CERTIFICATE_BODY_SIZE, body_digest);
    if (!rsa2048_verify_pkcs1_sha256(&issuer_key, body_digest,
                                     cert.signature)) {
        status = keyring_error(
            error,
            "module certificate signature verification failed",
            -UAPI_EACCES);
        goto denied;
    }

    flags = spinlock_lock_irqsave(&keyring_lock);
    issuer = keyring_find_fingerprint_locked(cert.issuer_fingerprint);
    if (issuer == NULL || issuer->state != MODULE_KEY_STATE_TRUSTED ||
        issuer->depth + 1u != expected_depth ||
        !keyring_window_valid(issuer, now)) {
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        status = keyring_error(error,
                               "module certificate issuer is not trusted",
                               -UAPI_EACCES);
        goto denied;
    }
    existing_id = keyring_find_locked(cert.subject_id);
    existing_fingerprint =
        keyring_find_fingerprint_locked(cert.subject_fingerprint);
    if (existing_id != NULL || existing_fingerprint != NULL) {
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        status = keyring_error(
            error,
            existing_id != NULL ?
                "module certificate subject id is already provisioned" :
                "module certificate subject is already provisioned",
            -UAPI_EEXIST);
        goto denied;
    }
    for (uint32_t i = 0; i < MODULE_KEYRING_CAPACITY; i++) {
        if (keys[i].state == MODULE_KEY_STATE_EMPTY) {
            slot = &keys[i];
            break;
        }
    }
    if (slot == NULL) {
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        status = keyring_error(error, "module keyring is full", -UAPI_ENOMEM);
        goto denied;
    }
    slot->id = cert.subject_id;
    slot->state = MODULE_KEY_STATE_TRUSTED;
    slot->depth = expected_depth;
    slot->not_before = cert.not_before;
    slot->not_after = cert.not_after;
    memcpy(slot->modulus, cert.subject_modulus,
           MODULE_KEY_MODULUS_BYTES);
    memcpy(slot->fingerprint, cert.subject_fingerprint,
           MODULE_KEY_FINGERPRINT_BYTES);
    memcpy(slot->issuer_fingerprint, cert.issuer_fingerprint,
           MODULE_KEY_FINGERPRINT_BYTES);
    stats.certificates++;
    stats.provisions++;
    stats.trusted++;
    if (expected_depth > stats.chain_depth) {
        stats.chain_depth = expected_depth;
    }
    spinlock_unlock_irqrestore(&keyring_lock, flags);

    (void)audit_emit(AUDIT_TYPE_MODULE_KEY_PROVISION, 0, cert.subject_id,
                     expected_depth);
    return 0;

denied:
    (void)audit_emit(AUDIT_TYPE_MODULE_KEY_DENIED, status,
                     certificate != NULL ? cert.subject_id : 0u, 0);
    return status;
}

void module_keyring_record_verification(bool success)
{
    if (success) {
        __atomic_add_fetch(&stats.verifications, 1u, __ATOMIC_RELAXED);
    } else {
        __atomic_add_fetch(&stats.verification_failures, 1u,
                           __ATOMIC_RELAXED);
    }
}

bool module_keyring_info(uint32_t index, struct module_key_info *info)
{
    uint64_t flags;
    bool found = false;

    if (info == NULL || index >= MODULE_KEYRING_CAPACITY) {
        return false;
    }
    flags = spinlock_lock_irqsave(&keyring_lock);
    if (keys[index].state != MODULE_KEY_STATE_EMPTY) {
        info->id = keys[index].id;
        info->state = keys[index].state;
        info->depth = keys[index].depth;
        info->not_before = keys[index].not_before;
        info->not_after = keys[index].not_after;
        memcpy(info->fingerprint, keys[index].fingerprint,
               MODULE_KEY_FINGERPRINT_BYTES);
        memcpy(info->issuer_fingerprint, keys[index].issuer_fingerprint,
               MODULE_KEY_FINGERPRINT_BYTES);
        found = true;
    }
    spinlock_unlock_irqrestore(&keyring_lock, flags);
    return found;
}

uint32_t module_keyring_trusted_count(void)
{
    uint64_t flags = spinlock_lock_irqsave(&keyring_lock);
    uint32_t count = stats.trusted;

    spinlock_unlock_irqrestore(&keyring_lock, flags);
    return count;
}

uint32_t module_keyring_revoked_count(void)
{
    uint64_t flags = spinlock_lock_irqsave(&keyring_lock);
    uint32_t count = stats.revoked;

    spinlock_unlock_irqrestore(&keyring_lock, flags);
    return count;
}

uint32_t module_keyring_expired_count(void)
{
    uint64_t flags = spinlock_lock_irqsave(&keyring_lock);
    uint32_t count = stats.expired;

    spinlock_unlock_irqrestore(&keyring_lock, flags);
    return count;
}

void module_keyring_snapshot(struct module_keyring_stats *snapshot)
{
    uint64_t flags;

    if (snapshot == NULL) {
        return;
    }
    flags = spinlock_lock_irqsave(&keyring_lock);
    *snapshot = stats;
    spinlock_unlock_irqrestore(&keyring_lock, flags);
}

static bool keyring_store_state_valid(uint32_t state)
{
    return state == MODULE_KEY_STATE_TRUSTED ||
           state == MODULE_KEY_STATE_REVOKED ||
           state == MODULE_KEY_STATE_EXPIRED;
}

static const struct module_key_store_record *keyring_store_find(
    const struct module_key_store_record *records, uint32_t count,
    const uint8_t fingerprint[MODULE_KEY_FINGERPRINT_BYTES])
{
    for (uint32_t i = 0; i < count; i++) {
        if (memcmp(records[i].fingerprint, fingerprint,
                   MODULE_KEY_FINGERPRINT_BYTES) == 0) {
            return &records[i];
        }
    }
    return NULL;
}

static int keyring_store_validate_records(
    const struct module_key_store_record *records, uint32_t count,
    const char **error)
{
    for (uint32_t i = 0; i < count; i++) {
        const struct module_key_store_record *record = &records[i];
        uint8_t computed[MODULE_KEY_FINGERPRINT_BYTES];
        bool issuer_zero = true;

        if (record->id == MODULE_KEY_ID_NONE ||
            record->reserved != 0u ||
            !keyring_store_state_valid(record->state) ||
            record->depth > MODULE_KEY_MAX_CHAIN_DEPTH) {
            return keyring_error(error, "key store record is invalid",
                                 -UAPI_EINVAL);
        }
        if (!keyring_canonical_modulus(record->modulus) ||
            record->not_before >= record->not_after) {
            return keyring_error(error, "key store record is invalid",
                                 -UAPI_EINVAL);
        }
        sha256_hash(record->modulus, MODULE_KEY_MODULUS_BYTES, computed);
        if (memcmp(computed, record->fingerprint, sizeof(computed)) != 0) {
            return keyring_error(error,
                                 "key store record fingerprint mismatch",
                                 -UAPI_EINVAL);
        }
        for (uint32_t j = 0; j < MODULE_KEY_FINGERPRINT_BYTES; j++) {
            if (record->issuer_fingerprint[j] != 0u) {
                issuer_zero = false;
                break;
            }
        }
        if (record->depth == 0u) {
            if (!issuer_zero) {
                return keyring_error(error,
                                     "key store record linkage is invalid",
                                     -UAPI_EINVAL);
            }
        } else {
            const struct module_key_store_record *issuer;

            if (issuer_zero) {
                return keyring_error(error,
                                     "key store record linkage is invalid",
                                     -UAPI_EINVAL);
            }
            issuer = keyring_store_find(records, count,
                                        record->issuer_fingerprint);
            if (issuer == NULL || issuer == record ||
                issuer->id == record->id ||
                issuer->depth + 1u != record->depth) {
                return keyring_error(error,
                                     "key store record linkage is invalid",
                                     -UAPI_EINVAL);
            }
        }
        for (uint32_t j = i + 1u; j < count; j++) {
            if (records[j].id == record->id) {
                return keyring_error(error,
                                     "key store record id is duplicated",
                                     -UAPI_EINVAL);
            }
            if (memcmp(records[j].fingerprint, record->fingerprint,
                       MODULE_KEY_FINGERPRINT_BYTES) == 0) {
                return keyring_error(error,
                                     "key store record material is duplicated",
                                     -UAPI_EINVAL);
            }
        }
    }
    return 0;
}

static int keyring_store_check_conflicts_locked(
    const struct module_key_store_record *record, const char **error)
{
    struct module_key *existing_id = keyring_find_locked(record->id);
    struct module_key *existing_fingerprint =
        keyring_find_fingerprint_locked(record->fingerprint);

    if (existing_id != NULL) {
        if (memcmp(existing_id->modulus, record->modulus,
                   MODULE_KEY_MODULUS_BYTES) != 0 ||
            memcmp(existing_id->fingerprint, record->fingerprint,
                   MODULE_KEY_FINGERPRINT_BYTES) != 0 ||
            existing_id->depth != record->depth ||
            memcmp(existing_id->issuer_fingerprint,
                   record->issuer_fingerprint,
                   MODULE_KEY_FINGERPRINT_BYTES) != 0) {
            return keyring_error(
                error, "key store record conflicts with the live keyring",
                -UAPI_EEXIST);
        }
    }
    if (existing_fingerprint != NULL &&
        existing_fingerprint->id != record->id) {
        return keyring_error(
            error, "key store record conflicts with the live keyring",
            -UAPI_EEXIST);
    }
    return 0;
}

static int keyring_store_check_capacity_locked(
    const struct module_key_store_record *records, uint32_t count,
    const char **error)
{
    uint32_t free_slots = 0;
    uint32_t additions = 0;

    for (uint32_t i = 0; i < MODULE_KEYRING_CAPACITY; i++) {
        if (keys[i].state == MODULE_KEY_STATE_EMPTY) {
            free_slots++;
        }
    }
    for (uint32_t i = 0; i < count; i++) {
        if (keyring_find_locked(records[i].id) == NULL) {
            additions++;
        }
    }
    if (additions > free_slots) {
        return keyring_error(error, "key store does not fit the live keyring",
                             -UAPI_ENOMEM);
    }
    return 0;
}

static void keyring_store_apply_locked(
    const struct module_key_store_record *record, uint64_t now){
    struct module_key *existing = keyring_find_locked(record->id);
    uint32_t state = record->state;

    if (state == MODULE_KEY_STATE_TRUSTED &&
        now >= record->not_after) {
        state = MODULE_KEY_STATE_EXPIRED;
    }
    if (existing == NULL) {
        for (uint32_t i = 0; i < MODULE_KEYRING_CAPACITY; i++) {
            if (keys[i].state != MODULE_KEY_STATE_EMPTY) {
                continue;
            }
            keys[i].id = record->id;
            keys[i].state = state;
            keys[i].depth = record->depth;
            keys[i].not_before = record->not_before;
            keys[i].not_after = record->not_after;
            memcpy(keys[i].modulus, record->modulus,
                   MODULE_KEY_MODULUS_BYTES);
            memcpy(keys[i].fingerprint, record->fingerprint,
                   MODULE_KEY_FINGERPRINT_BYTES);
            memcpy(keys[i].issuer_fingerprint, record->issuer_fingerprint,
                   MODULE_KEY_FINGERPRINT_BYTES);
            if (state == MODULE_KEY_STATE_TRUSTED) {
                stats.trusted++;
            } else if (state == MODULE_KEY_STATE_REVOKED) {
                stats.revoked++;
            } else {
                stats.expired++;
            }
            if (record->depth > stats.chain_depth) {
                stats.chain_depth = record->depth;
            }
            return;
        }
        return;
    }

    if (existing->state == MODULE_KEY_STATE_REVOKED) {
        return;
    }
    if (existing->state == MODULE_KEY_STATE_EXPIRED) {
        if (state == MODULE_KEY_STATE_REVOKED) {
            existing->state = MODULE_KEY_STATE_REVOKED;
            stats.expired--;
            stats.revoked++;
        }
        return;
    }
    if (state == MODULE_KEY_STATE_REVOKED) {
        existing->state = MODULE_KEY_STATE_REVOKED;
        stats.trusted--;
        stats.revoked++;
        return;
    }
    if (state == MODULE_KEY_STATE_EXPIRED) {
        existing->state = MODULE_KEY_STATE_EXPIRED;
        stats.trusted--;
        stats.expired++;
        return;
    }
    existing->not_before = record->not_before;
    existing->not_after = record->not_after;
    if (existing->depth > stats.chain_depth) {
        stats.chain_depth = existing->depth;
    }
}

int module_keyring_store_export(uint8_t *buffer, size_t capacity, size_t *size,
                                const char **error)
{
    struct module_key_store_header header;
    struct module_key_store_record *records;
    struct module_key_store_trailer trailer;
    struct sha256_context context;
    uint64_t flags;
    uint64_t serial;
    size_t records_size;
    size_t store_size;
    size_t needed;
    uint32_t count = 0u;

    if (error != NULL) {
        *error = NULL;
    }
    if (size != NULL) {
        *size = 0u;
    }
    if (buffer == NULL || size == NULL) {
        return keyring_error(error, "key store buffer is invalid",
                             -UAPI_EINVAL);
    }

    records = heap_alloc(MODULE_KEYRING_CAPACITY * sizeof(*records));
    if (records == NULL) {
        return keyring_error(error, "key store allocation failed",
                             -UAPI_ENOMEM);
    }

    flags = spinlock_lock_irqsave(&keyring_lock);
    for (uint32_t i = 0; i < MODULE_KEYRING_CAPACITY; i++) {
        if (keys[i].state == MODULE_KEY_STATE_EMPTY) {
            continue;
        }
        records[count].id = keys[i].id;
        records[count].state = keys[i].state;
        records[count].depth = keys[i].depth;
        records[count].reserved = 0u;
        records[count].not_before = keys[i].not_before;
        records[count].not_after = keys[i].not_after;
        memcpy(records[count].issuer_fingerprint,
               keys[i].issuer_fingerprint, MODULE_KEY_FINGERPRINT_BYTES);
        memcpy(records[count].modulus, keys[i].modulus,
               MODULE_KEY_MODULUS_BYTES);
        memcpy(records[count].fingerprint, keys[i].fingerprint,
               MODULE_KEY_FINGERPRINT_BYTES);
        count++;
    }
    serial = revocation_serial;
    spinlock_unlock_irqrestore(&keyring_lock, flags);

    memset(&header, 0, sizeof(header));
    header.magic = MODULE_KEY_STORE_MAGIC;
    header.version = MODULE_KEY_STORE_VERSION;
    header.record_size = sizeof(*records);
    header.record_count = count;
    records_size = (size_t)count * sizeof(*records);
    store_size = sizeof(header) + records_size;
    needed = store_size;
    if (serial != 0u) {
        needed += sizeof(trailer);
    }

    sha256_init(&context);
    sha256_update(&context, &header, sizeof(header));
    if (records_size != 0u) {
        sha256_update(&context, records, records_size);
    }
    sha256_final(&context, header.checksum);

    if (needed > capacity) {
        heap_free(records);
        return keyring_error(error, "key store buffer is too small",
                             -UAPI_ENOMEM);
    }
    memcpy(buffer, &header, sizeof(header));
    if (records_size != 0u) {
        memcpy(buffer + sizeof(header), records, records_size);
    }
    if (serial != 0u) {
        memset(&trailer, 0, sizeof(trailer));
        trailer.magic = MODULE_KEY_STORE_TRAILER_MAGIC;
        trailer.version = MODULE_KEY_STORE_TRAILER_VERSION;
        trailer.revocation_serial = serial;
        sha256_init(&context);
        sha256_update(&context, buffer, store_size);
        sha256_update(&context, &trailer, sizeof(trailer));
        sha256_final(&context, trailer.checksum);
        memcpy(buffer + store_size, &trailer, sizeof(trailer));
    }
    heap_free(records);
    *size = needed;
    return 0;
}

int module_keyring_store_import(const uint8_t *buffer, size_t size,
                                const char **error)
{
    struct module_key_store_header header;
    struct module_key_store_header hashed_header;
    struct module_key_store_record *records = NULL;
    struct module_key_store_trailer trailer;
    struct module_key_store_trailer hashed_trailer;
    struct sha256_context context;
    uint64_t base_size;
    uint64_t expected_size;
    uint64_t new_serial = 0u;
    uint64_t now;
    uint64_t flags;
    uint8_t digest[SHA256_DIGEST_SIZE];
    bool trailer_present = false;
    size_t records_size;
    int status = 0;

    if (error != NULL) {
        *error = NULL;
    }
    if (buffer == NULL) {
        status = keyring_error(error, "key store buffer is invalid",
                               -UAPI_EINVAL);
        goto out;
    }
    if (size < sizeof(header)) {
        status = keyring_error(error, "key store header is invalid",
                               -UAPI_EINVAL);
        goto out;
    }
    memcpy(&header, buffer, sizeof(header));
    if (header.magic != MODULE_KEY_STORE_MAGIC ||
        header.version != MODULE_KEY_STORE_VERSION ||
        header.record_size != sizeof(struct module_key_store_record) ||
        header.reserved != 0u ||
        header.record_count > MODULE_KEYRING_CAPACITY) {
        status = keyring_error(error, "key store header is invalid",
                               -UAPI_EINVAL);
        goto out;
    }
    records_size = (size_t)header.record_count *
                   sizeof(struct module_key_store_record);
    base_size = sizeof(header) + records_size;
    expected_size = base_size;
    if (size == base_size + sizeof(trailer)) {
        trailer_present = true;
        expected_size += sizeof(trailer);
    }
    if (size != expected_size) {
        status = keyring_error(
            error, "key store size does not match its records",
            -UAPI_EINVAL);
        goto out;
    }
    if (trailer_present) {
        memcpy(&trailer, buffer + base_size, sizeof(trailer));
        if (trailer.magic != MODULE_KEY_STORE_TRAILER_MAGIC ||
            trailer.version != MODULE_KEY_STORE_TRAILER_VERSION ||
            trailer.reserved != 0u ||
            trailer.revocation_serial == 0u) {
            status = keyring_error(error,
                                   "key store revocation state is invalid",
                                   -UAPI_EINVAL);
            goto out;
        }
        new_serial = trailer.revocation_serial;
    }
    if (records_size != 0u) {
        records = heap_alloc(records_size);
        if (records == NULL) {
            status = keyring_error(error, "key store allocation failed",
                                   -UAPI_ENOMEM);
            goto out;
        }
        memcpy(records, buffer + sizeof(header), records_size);
    }

    memcpy(&hashed_header, &header, sizeof(hashed_header));
    memset(hashed_header.checksum, 0, sizeof(hashed_header.checksum));
    sha256_init(&context);
    sha256_update(&context, &hashed_header, sizeof(hashed_header));
    if (records_size != 0u) {
        sha256_update(&context, records, records_size);
    }
    sha256_final(&context, digest);
    if (memcmp(digest, header.checksum, sizeof(digest)) != 0) {
        status = keyring_error(error, "key store checksum mismatch",
                               -UAPI_EACCES);
        goto out;
    }
    if (trailer_present) {
        memcpy(&hashed_trailer, &trailer, sizeof(hashed_trailer));
        memset(hashed_trailer.checksum, 0,
               sizeof(hashed_trailer.checksum));
        sha256_init(&context);
        sha256_update(&context, buffer, (size_t)base_size);
        sha256_update(&context, &hashed_trailer, sizeof(hashed_trailer));
        sha256_final(&context, digest);
        if (memcmp(digest, trailer.checksum, sizeof(digest)) != 0) {
            status = keyring_error(
                error, "key store revocation checksum mismatch",
                -UAPI_EACCES);
            goto out;
        }
    }
    status = keyring_store_validate_records(records, header.record_count,
                                            error);
    if (status != 0) {
        goto out;
    }

    now = module_keyring_now_seconds();
    flags = spinlock_lock_irqsave(&keyring_lock);
    if (new_serial < revocation_serial) {
        status = keyring_error(
            error, "key store revocation serial is stale", -UAPI_EACCES);
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        goto out;
    }
    if (!trailer_present && revocation_serial != 0u) {
        status = keyring_error(
            error, "key store revocation state is missing", -UAPI_EACCES);
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        goto out;
    }
    status = keyring_store_check_capacity_locked(records,
                                                 header.record_count, error);
    if (status != 0) {
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        goto out;
    }
    for (uint32_t i = 0; i < header.record_count; i++) {
        status = keyring_store_check_conflicts_locked(&records[i], error);
        if (status != 0) {
            spinlock_unlock_irqrestore(&keyring_lock, flags);
            goto out;
        }
    }
    for (uint32_t i = 0; i < header.record_count; i++) {
        keyring_store_apply_locked(&records[i], now);
    }
    revocation_serial = new_serial;
    stats.revocation_serial = new_serial;
    stats.store_loads++;
    spinlock_unlock_irqrestore(&keyring_lock, flags);

    (void)audit_emit(AUDIT_TYPE_MODULE_KEY_STORE, 0, header.record_count, 2);

out:
    heap_free(records);
    if (status != 0) {
        flags = spinlock_lock_irqsave(&keyring_lock);
        stats.store_errors++;
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        (void)audit_emit(AUDIT_TYPE_MODULE_KEY_STORE, status, 0, 2);
    }
    return status;
}

int module_keyring_store_save(const char *path, const char **error)
{
    struct vfs_file *file = NULL;
    uint8_t *image = NULL;
    char temporary[MODULE_KEY_STORE_PATH_MAX];
    size_t path_length;
    size_t image_size = 0u;
    uint32_t record_count = 0u;
    uint64_t flags;
    int status = 0;
    bool temporary_created = false;

    if (error != NULL) {
        *error = NULL;
    }
    if (path == NULL) {
        return keyring_error(error, "key store path is invalid",
                             -UAPI_EINVAL);
    }
    path_length = strlen(path);
    if (path_length == 0u || path_length + 5u >= sizeof(temporary)) {
        return keyring_error(error, "key store path is invalid",
                             -UAPI_ENAMETOOLONG);
    }
    memcpy(temporary, path, path_length);
    memcpy(temporary + path_length, ".tmp", 5u);

    image = heap_alloc(MODULE_KEY_STORE_MAX_BYTES);
    if (image == NULL) {
        status = keyring_error(error, "key store allocation failed",
                               -UAPI_ENOMEM);
        goto out;
    }
    status = module_keyring_store_export(image, MODULE_KEY_STORE_MAX_BYTES,
                                         &image_size, error);
    if (status != 0) {
        goto out;
    }
    memcpy(&record_count, image + offsetof(struct module_key_store_header,
                                           record_count),
           sizeof(record_count));

    status = vfs_open(temporary,
                      UAPI_O_CREAT | UAPI_O_TRUNC | UAPI_O_WRONLY,
                      0600u, keyring_root_cred, &file);
    if (status != 0) {
        goto out;
    }
    temporary_created = true;
    if (vfs_write(file, 0, image, image_size) != (long)image_size) {
        status = keyring_error(error, "key store write failed", -UAPI_EIO);
        goto out;
    }
    status = vfs_fsync(file);
    if (status != 0) {
        keyring_error(error, "key store fsync failed", status);
        goto out;
    }
    vfs_file_put(file);
    file = NULL;
    status = vfs_rename(temporary, path, keyring_root_cred);
    if (status == -UAPI_EEXIST) {
        /*
         * The VFS rename primitive refuses to replace an existing directory
         * entry. Remove the old store and retry so a save over a previous
         * generation still uses the fsynced temporary file as its source.
         */
        status = vfs_unlink(path, keyring_root_cred);
        if (status == 0) {
            status = vfs_rename(temporary, path, keyring_root_cred);
        }
    }
    if (status != 0) {
        keyring_error(error, "key store rename failed", status);
        goto out;
    }
    temporary_created = false;

    flags = spinlock_lock_irqsave(&keyring_lock);
    stats.store_saves++;
    spinlock_unlock_irqrestore(&keyring_lock, flags);
    (void)audit_emit(AUDIT_TYPE_MODULE_KEY_STORE, 0, record_count, 1);

out:
    if (file != NULL) {
        vfs_file_put(file);
    }
    if (temporary_created) {
        (void)vfs_unlink(temporary, keyring_root_cred);
    }
    heap_free(image);
    if (status != 0) {
        flags = spinlock_lock_irqsave(&keyring_lock);
        stats.store_errors++;
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        (void)audit_emit(AUDIT_TYPE_MODULE_KEY_STORE, status, 0, 1);
    }
    return status;
}

int module_keyring_store_load(const char *path, const char **error)
{
    struct vfs_file *file = NULL;
    uint8_t *image = NULL;
    uint64_t file_size;
    uint64_t flags;
    int status = 0;

    if (error != NULL) {
        *error = NULL;
    }
    if (path == NULL) {
        return keyring_error(error, "key store path is invalid",
                             -UAPI_EINVAL);
    }
    status = vfs_open(path, UAPI_O_RDONLY, 0u, keyring_root_cred, &file);
    if (status != 0) {
        keyring_error(error, "key store open failed", status);
        goto file_error;
    }
    file_size = vfs_file_size(file);
    if (file_size < sizeof(struct module_key_store_header) ||
        file_size > MODULE_KEY_STORE_MAX_BYTES) {
        status = keyring_error(
            error, "key store size does not match its records",
            -UAPI_EINVAL);
        goto file_error;
    }
    image = heap_alloc((size_t)file_size);
    if (image == NULL) {
        status = keyring_error(error, "key store allocation failed",
                               -UAPI_ENOMEM);
        goto file_error;
    }
    if (vfs_read(file, 0, image, (size_t)file_size) != (long)file_size) {
        status = keyring_error(error, "key store records are invalid",
                               -UAPI_EINVAL);
        goto file_error;
    }
    status = module_keyring_store_import(image, (size_t)file_size, error);
    goto out;

file_error:
    flags = spinlock_lock_irqsave(&keyring_lock);
    stats.store_errors++;
    spinlock_unlock_irqrestore(&keyring_lock, flags);
    (void)audit_emit(AUDIT_TYPE_MODULE_KEY_STORE, status, 0, 2);

out:
    if (file != NULL) {
        vfs_file_put(file);
    }
    heap_free(image);
    return status;
}

static void keyring_format_fingerprint(const uint8_t *fingerprint,
                                       char *buffer)
{
    static const char hex[] = "0123456789abcdef";

    for (uint32_t i = 0; i < MODULE_KEY_FINGERPRINT_BYTES; i++) {
        buffer[i * 2u] = hex[fingerprint[i] >> 4];
        buffer[i * 2u + 1u] = hex[fingerprint[i] & 0x0fu];
    }
    buffer[MODULE_KEY_FINGERPRINT_BYTES * 2u] = '\0';
}

void module_keyring_report(void)
{
    struct module_keyring_stats snapshot;
    uint64_t flags;

    flags = spinlock_lock_irqsave(&keyring_lock);
    snapshot = stats;
    spinlock_unlock_irqrestore(&keyring_lock, flags);

    pr_info("module-key: keyring capacity=%u trusted=%u revoked=%u provisions=%llu rotations=%llu revocations=%llu verifications=%llu failures=%llu certificates=%llu expired=%u chain_depth=%u store_saves=%llu store_loads=%llu store_errors=%llu revocation_serial=%llu revocation_applies=%llu",
            snapshot.capacity, snapshot.trusted, snapshot.revoked,
            (unsigned long long)snapshot.provisions,
            (unsigned long long)snapshot.rotations,
            (unsigned long long)snapshot.revocations,
            (unsigned long long)snapshot.verifications,
            (unsigned long long)snapshot.verification_failures,
            (unsigned long long)snapshot.certificates, snapshot.expired,
            snapshot.chain_depth,
            (unsigned long long)snapshot.store_saves,
            (unsigned long long)snapshot.store_loads,
            (unsigned long long)snapshot.store_errors,
            (unsigned long long)snapshot.revocation_serial,
            (unsigned long long)snapshot.revocation_applies);

    for (uint32_t i = 0; i < MODULE_KEYRING_CAPACITY; i++) {
        struct module_key_info info;
        char fingerprint[MODULE_KEY_FINGERPRINT_BYTES * 2u + 1u];
        const char *state;

        if (!module_keyring_info(i, &info)) {
            continue;
        }
        state = info.state == MODULE_KEY_STATE_TRUSTED ? "trusted" :
                info.state == MODULE_KEY_STATE_REVOKED ? "revoked" :
                "expired";
        keyring_format_fingerprint(info.fingerprint, fingerprint);
        pr_info("module-key: [%u] id=%u state=%s depth=%u not-before=%llu not-after=%llu fingerprint=%s",
                i, info.id, state, info.depth,
                (unsigned long long)info.not_before,
                (unsigned long long)info.not_after, fingerprint);
    }
}
