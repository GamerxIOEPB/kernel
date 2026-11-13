#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/log.h>
#include <kernel/module_keyring.h>
#include <kernel/module_signature_key.h>
#include <kernel/panic.h>
#include <kernel/sha256.h>
#include <kernel/spinlock.h>
#include <kernel/string.h>

struct module_key {
    uint32_t id;
    uint32_t state;
    uint8_t modulus[MODULE_KEY_MODULUS_BYTES];
    uint8_t fingerprint[MODULE_KEY_FINGERPRINT_BYTES];
};

static struct module_key keys[MODULE_KEYRING_CAPACITY];
static struct module_keyring_stats stats;
static struct spinlock keyring_lock = SPINLOCK_INITIALIZER;
static bool keyring_initialized;

static int keyring_error(const char **error, const char *message, int status)
{
    if (error != NULL) {
        *error = message;
    }
    return status;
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
    memcpy(slot->modulus, modulus, MODULE_KEY_MODULUS_BYTES);
    memcpy(slot->fingerprint, fingerprint, MODULE_KEY_FINGERPRINT_BYTES);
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
    memset(keys, 0, sizeof(keys));
    memset(&stats, 0, sizeof(stats));
    stats.capacity = MODULE_KEYRING_CAPACITY;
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
    uint64_t flags;
    int status = 0;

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
    if (current->state != MODULE_KEY_STATE_TRUSTED) {
        status = keyring_error(error,
                               "current module signing key is revoked",
                               -UAPI_EACCES);
        goto unlock_denied;
    }
    next = keyring_find_locked(next_id);
    if (next == NULL) {
        status = keyring_error(error,
                               "next module signing key is not provisioned",
                               -UAPI_EINVAL);
        goto unlock_denied;
    }
    if (next->state != MODULE_KEY_STATE_TRUSTED) {
        status = keyring_error(error, "next module signing key is revoked",
                               -UAPI_EACCES);
        goto unlock_denied;
    }

    current->state = MODULE_KEY_STATE_REVOKED;
    stats.rotations++;
    stats.trusted--;
    stats.revoked++;
    spinlock_unlock_irqrestore(&keyring_lock, flags);
    (void)audit_emit(AUDIT_TYPE_MODULE_KEY_ROTATE, 0, next_id, current_id);
    return 0;

unlock_denied:
    spinlock_unlock_irqrestore(&keyring_lock, flags);
denied:
    (void)audit_emit(AUDIT_TYPE_MODULE_KEY_DENIED, status, next_id,
                     current_id);
    return status;
}

int module_keyring_revoke(uint32_t id, const char **error)
{
    struct module_key *key;
    uint64_t flags;
    int status = 0;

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
    if (key->state != MODULE_KEY_STATE_TRUSTED) {
        status = keyring_error(error, "module signing key is already revoked",
                               -UAPI_EACCES);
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
denied:
    (void)audit_emit(AUDIT_TYPE_MODULE_KEY_DENIED, status, id, 0);
    return status;
}

int module_keyring_acquire(uint32_t id, struct module_key_material *material,
                           const char **error)
{
    struct module_key *key;
    uint64_t flags;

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
    if (key->state != MODULE_KEY_STATE_TRUSTED) {
        spinlock_unlock_irqrestore(&keyring_lock, flags);
        return keyring_error(error, "module signing key is revoked",
                             -UAPI_EACCES);
    }
    material->id = key->id;
    material->state = key->state;
    memcpy(material->modulus, key->modulus, MODULE_KEY_MODULUS_BYTES);
    memcpy(material->fingerprint, key->fingerprint,
           MODULE_KEY_FINGERPRINT_BYTES);
    spinlock_unlock_irqrestore(&keyring_lock, flags);
    return 0;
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
        memcpy(info->fingerprint, keys[index].fingerprint,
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

    pr_info("module-key: keyring capacity=%u trusted=%u revoked=%u provisions=%llu rotations=%llu revocations=%llu verifications=%llu failures=%llu",
            snapshot.capacity, snapshot.trusted, snapshot.revoked,
            (unsigned long long)snapshot.provisions,
            (unsigned long long)snapshot.rotations,
            (unsigned long long)snapshot.revocations,
            (unsigned long long)snapshot.verifications,
            (unsigned long long)snapshot.verification_failures);

    for (uint32_t i = 0; i < MODULE_KEYRING_CAPACITY; i++) {
        struct module_key_info info;
        char fingerprint[MODULE_KEY_FINGERPRINT_BYTES * 2u + 1u];
        const char *state;

        if (!module_keyring_info(i, &info)) {
            continue;
        }
        state = info.state == MODULE_KEY_STATE_TRUSTED ? "trusted" : "revoked";
        keyring_format_fingerprint(info.fingerprint, fingerprint);
        pr_info("module-key: [%u] id=%u state=%s fingerprint=%s", i,
                info.id, state, fingerprint);
    }
}
