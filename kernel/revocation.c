#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/audit.h>
#include <kernel/config.h>
#include <kernel/heap.h>
#include <kernel/keyseal.h>
#include <kernel/log.h>
#include <kernel/module_keyring.h>
#include <kernel/printf.h>
#include <kernel/revocation.h>
#include <kernel/rsa.h>
#include <kernel/sha256.h>
#include <kernel/string.h>
#include <kernel/vfs.h>

#include <uapi/syscall.h>

#include "m45_revocation_key.h"

static const uint8_t revocation_bundle_magic[8] = {
    'K', 'R', 'E', 'V', 'B', '0', '0', '1',
};

static const struct vfs_cred revocation_root_cred = {0u, 0u};
static const struct rsa2048_public_key revocation_public_key = {
    m45_revocation_modulus,
    M45_REVOCATION_PUBLIC_EXPONENT,
};

static struct revocation_stats revocation_statistics;
static uint8_t revocation_fingerprint[32];
static bool revocation_fingerprint_ready;
static bool revocation_persist_attempted;

static void revocation_key_init(void)
{
    if (revocation_fingerprint_ready) {
        return;
    }
    sha256_hash(m45_revocation_modulus, sizeof(m45_revocation_modulus),
                revocation_fingerprint);
    revocation_fingerprint_ready = true;
}

static bool revocation_fingerprint_zero(const uint8_t *fingerprint)
{
    for (uint32_t i = 0; i < 32u; i++) {
        if (fingerprint[i] != 0u) {
            return false;
        }
    }
    return true;
}

static bool revocation_boot_token(const char *cmdline)
{
    static const char token[] = REVOCATION_BUNDLE_BOOT_TOKEN;
    size_t position = 0u;

    if (cmdline == NULL) {
        return false;
    }
    while (cmdline[position] != '\0') {
        size_t start;
        size_t length;

        while (cmdline[position] == ' ' || cmdline[position] == '\t' ||
               cmdline[position] == '\n' || cmdline[position] == '\r') {
            position++;
        }
        start = position;
        while (cmdline[position] != '\0' && cmdline[position] != ' ' &&
               cmdline[position] != '\t' && cmdline[position] != '\n' &&
               cmdline[position] != '\r') {
            position++;
        }
        length = position - start;
        if (length == sizeof(token) - 1u &&
            strncmp(&cmdline[start], token, sizeof(token) - 1u) == 0) {
            return true;
        }
    }
    return false;
}

static int revocation_persist_callback(const char **error)
{
    revocation_persist_attempted = true;
    return keyseal_persist_store(error);
}

static int revocation_read_file(const char *path, uint8_t **buffer,
                                size_t *size, const char **error)
{
    struct vfs_file *file = NULL;
    uint64_t file_size;
    uint8_t *data;
    int status;

    if (buffer != NULL) {
        *buffer = NULL;
    }
    if (size != NULL) {
        *size = 0u;
    }
    if (path == NULL || buffer == NULL || size == NULL) {
        if (error != NULL) {
            *error = "revocation bundle path is invalid";
        }
        return -UAPI_EINVAL;
    }
    status = vfs_open(path, UAPI_O_RDONLY, 0u, revocation_root_cred, &file);
    if (status != 0) {
        if (error != NULL) {
            *error = "revocation bundle open failed";
        }
        return status;
    }
    file_size = vfs_file_size(file);
    if (file_size == 0u || file_size > REVOCATION_BUNDLE_MAX_BYTES) {
        vfs_file_put(file);
        if (error != NULL) {
            *error = "revocation bundle size is invalid";
        }
        return -UAPI_EINVAL;
    }
    data = heap_alloc((size_t)file_size);
    if (data == NULL) {
        vfs_file_put(file);
        if (error != NULL) {
            *error = "revocation bundle allocation failed";
        }
        return -UAPI_ENOMEM;
    }
    if (vfs_read(file, 0, data, (size_t)file_size) != (long)file_size) {
        heap_free(data);
        vfs_file_put(file);
        if (error != NULL) {
            *error = "revocation bundle read failed";
        }
        return -UAPI_EIO;
    }
    vfs_file_put(file);
    *buffer = data;
    *size = (size_t)file_size;
    return 0;
}

static int revocation_write_seed(const uint8_t *data, size_t size,
                                 const char **error)
{
    struct vfs_file *file = NULL;
    int status;

    status = vfs_open(REVOCATION_BUNDLE_PATH,
                      UAPI_O_CREAT | UAPI_O_TRUNC | UAPI_O_WRONLY, 0600u,
                      revocation_root_cred, &file);
    if (status != 0) {
        if (error != NULL) {
            *error = "revocation seed destination open failed";
        }
        return status;
    }
    if (vfs_write(file, 0, data, size) != (long)size) {
        vfs_file_put(file);
        (void)vfs_unlink(REVOCATION_BUNDLE_PATH, revocation_root_cred);
        if (error != NULL) {
            *error = "revocation seed write failed";
        }
        return -UAPI_EIO;
    }
    status = vfs_fsync(file);
    vfs_file_put(file);
    if (status != 0) {
        (void)vfs_unlink(REVOCATION_BUNDLE_PATH, revocation_root_cred);
        if (error != NULL) {
            *error = "revocation seed fsync failed";
        }
        return status;
    }
    return 0;
}

static int revocation_seed_bundle(const char **error)
{
    uint8_t *data = NULL;
    size_t size = 0u;
    struct uapi_stat status_buffer;
    int status;

    status = vfs_stat(REVOCATION_BUNDLE_PATH, &status_buffer,
                      revocation_root_cred);
    if (status == 0) {
        return 0;
    }
    if (status != -UAPI_ENOENT) {
        if (error != NULL) {
            *error = "revocation seed destination is inaccessible";
        }
        return status;
    }
    status = revocation_read_file(REVOCATION_BUNDLE_SEED_PATH, &data, &size,
                                  error);
    if (status != 0) {
        if (status == -UAPI_ENOENT && error != NULL) {
            *error = "revocation seed is not present";
        }
        return status;
    }
    status = revocation_write_seed(data, size, error);
    heap_free(data);
    if (status == 0) {
        revocation_statistics.seeds++;
        pr_info("revocation: seeded %s from %s bytes=%llu",
                REVOCATION_BUNDLE_PATH, REVOCATION_BUNDLE_SEED_PATH,
                (unsigned long long)size);
    }
    return status;
}

static int revocation_validate_bundle(
    const uint8_t *bundle, size_t size,
    struct module_key_revocation_entry *entries, uint64_t *serial,
    uint32_t *reason, const char **error)
{
    struct revocation_bundle_header header;
    uint8_t digest[32];
    size_t expected;

    *serial = 0u;
    *reason = REVOCATION_REASON_FORMAT;
    if (bundle == NULL ||
        size < REVOCATION_BUNDLE_HEADER_SIZE +
                   REVOCATION_BUNDLE_SIGNATURE_SIZE) {
        if (error != NULL) {
            *error = "revocation bundle size is invalid";
        }
        return -UAPI_EINVAL;
    }
    memcpy(&header, bundle, sizeof(header));
    if (memcmp(header.magic, revocation_bundle_magic,
               sizeof(revocation_bundle_magic)) != 0) {
        if (error != NULL) {
            *error = "revocation bundle magic is invalid";
        }
        return -UAPI_EINVAL;
    }
    *serial = header.serial;
    if (header.version != REVOCATION_BUNDLE_VERSION ||
        header.header_size != REVOCATION_BUNDLE_HEADER_SIZE ||
        header.signature_algorithm !=
            REVOCATION_BUNDLE_SIGNATURE_ALGORITHM ||
        header.flags != 0u || header.entry_count == 0u ||
        header.entry_count > REVOCATION_BUNDLE_MAX_ENTRIES ||
        header.serial == 0u ||
        revocation_fingerprint_zero(header.issuer_fingerprint)) {
        if (error != NULL) {
            *error = "revocation bundle header is invalid";
        }
        return -UAPI_EINVAL;
    }
    expected = REVOCATION_BUNDLE_HEADER_SIZE +
               (size_t)header.entry_count * REVOCATION_BUNDLE_ENTRY_SIZE +
               REVOCATION_BUNDLE_SIGNATURE_SIZE;
    if (size != expected) {
        if (error != NULL) {
            *error = "revocation bundle size is invalid";
        }
        return -UAPI_EINVAL;
    }
    for (uint32_t i = 0; i < header.entry_count; i++) {
        struct revocation_bundle_entry entry;

        memcpy(&entry,
               bundle + REVOCATION_BUNDLE_HEADER_SIZE +
                   (size_t)i * REVOCATION_BUNDLE_ENTRY_SIZE,
               sizeof(entry));
        if (entry.key_id == MODULE_KEY_ID_NONE || entry.flags != 0u ||
            revocation_fingerprint_zero(entry.fingerprint)) {
            *reason = REVOCATION_REASON_ENTRY;
            if (error != NULL) {
                *error = "revocation bundle entries are invalid";
            }
            return -UAPI_EINVAL;
        }
        entries[i].id = entry.key_id;
        entries[i].reserved = 0u;
        memcpy(entries[i].fingerprint, entry.fingerprint,
               sizeof(entries[i].fingerprint));
    }

    sha256_hash(bundle, size - REVOCATION_BUNDLE_SIGNATURE_SIZE, digest);
    if (!rsa2048_verify_pkcs1_sha256(
            &revocation_public_key, digest,
            bundle + size - REVOCATION_BUNDLE_SIGNATURE_SIZE)) {
        *reason = REVOCATION_REASON_SIGNATURE;
        if (error != NULL) {
            *error = "revocation bundle signature is invalid";
        }
        return -UAPI_EACCES;
    }
    if (memcmp(header.issuer_fingerprint, revocation_fingerprint,
               sizeof(revocation_fingerprint)) != 0) {
        *reason = REVOCATION_REASON_ISSUER;
        if (error != NULL) {
            *error = "revocation bundle issuer is not provisioned";
        }
        return -UAPI_EACCES;
    }
    for (uint32_t i = 0; i < header.entry_count; i++) {
        if (memcmp(entries[i].fingerprint, revocation_fingerprint,
                   sizeof(revocation_fingerprint)) == 0) {
            *reason = REVOCATION_REASON_ENTRY;
            if (error != NULL) {
                *error =
                    "revocation bundle names the current revocation key";
            }
            return -UAPI_EACCES;
        }
    }
    return 0;
}

int revocation_apply_buffer(const void *bundle, size_t size, bool persist,
                            const char **error)
{
    struct module_key_revocation_entry entries[REVOCATION_BUNDLE_MAX_ENTRIES];
    struct revocation_bundle_header header;
    uint64_t serial = 0u;
    uint32_t reason = REVOCATION_REASON_FORMAT;
    const char *local_error = NULL;
    int status;

    if (error != NULL) {
        *error = NULL;
    }
    revocation_key_init();
    status = revocation_validate_bundle(bundle, size, entries, &serial,
                                        &reason, &local_error);
    if (status == 0) {
        if (size >= sizeof(header)) {
            memcpy(&header, bundle, sizeof(header));
        }
        if (header.serial <= module_keyring_revocation_serial()) {
            reason = REVOCATION_REASON_SERIAL;
            status = -UAPI_EACCES;
            local_error = "revocation bundle serial is stale";
        }
    }
    if (status == 0) {
        revocation_persist_attempted = false;
        status = module_keyring_revocation_apply(
            header.serial, entries, header.entry_count,
            persist ? revocation_persist_callback : NULL, &local_error);
        if (status != 0 && reason == REVOCATION_REASON_FORMAT) {
            reason = revocation_persist_attempted ? REVOCATION_REASON_PERSIST
                                                  : REVOCATION_REASON_ENTRY;
        }
    }
    if (status == 0) {
        revocation_statistics.applied++;
        revocation_statistics.entries += header.entry_count;
        (void)audit_emit(AUDIT_TYPE_REVOCATION_APPLIED, 0, header.serial,
                         header.entry_count);
    } else {
        revocation_statistics.denied++;
        revocation_statistics.last_error = status;
        (void)audit_emit(AUDIT_TYPE_REVOCATION_DENIED, status, serial,
                         reason);
    }
    if (error != NULL) {
        *error = local_error;
    }
    return status;
}

int revocation_apply_path(const char *path, bool persist, const char **error)
{
    uint8_t *bundle = NULL;
    size_t size = 0u;
    int status;

    status = revocation_read_file(path, &bundle, &size, error);
    if (status != 0) {
        return status;
    }
    status = revocation_apply_buffer(bundle, size, persist, error);
    heap_free(bundle);
    return status;
}

int revocation_boot(const char *cmdline)
{
    uint8_t *bundle = NULL;
    size_t size = 0u;
    const char *error = NULL;
    int status;

    revocation_key_init();
    if (revocation_boot_token(cmdline)) {
        status = revocation_seed_bundle(&error);
        if (status != 0 && status != -UAPI_ENOENT) {
            pr_warn("revocation: seed failed: %s",
                    error != NULL ? error : "unknown error");
        }
    }
    status = revocation_read_file(REVOCATION_BUNDLE_PATH, &bundle, &size,
                                  &error);
    if (status == -UAPI_ENOENT) {
        pr_info("revocation: no bundle path=%s serial=%llu",
                REVOCATION_BUNDLE_PATH,
                (unsigned long long)module_keyring_revocation_serial());
        return 0;
    }
    if (status != 0) {
        pr_warn("revocation: bundle read failed: %s",
                error != NULL ? error : "unknown error");
        return status;
    }
    status = revocation_apply_buffer(bundle, size, true, &error);
    heap_free(bundle);
    if (status != 0) {
        pr_warn("revocation: boot bundle denied: %s",
                error != NULL ? error : "unknown error");
        revocation_report();
        return status;
    }
    revocation_report();
    return 0;
}

void revocation_status_get(struct uapi_revocation_status *status)
{
    if (status == NULL) {
        return;
    }
    revocation_key_init();
    memset(status, 0, sizeof(*status));
    status->serial = module_keyring_revocation_serial();
    status->applied = revocation_statistics.applied;
    status->denied = revocation_statistics.denied;
    status->entries = revocation_statistics.entries;
    status->format_version = REVOCATION_BUNDLE_VERSION;
    status->last_error = revocation_statistics.last_error;
    memcpy(status->key_fingerprint, revocation_fingerprint,
           sizeof(status->key_fingerprint));
}

const uint8_t *revocation_key_fingerprint(void)
{
    revocation_key_init();
    return revocation_fingerprint;
}

uint64_t revocation_serial(void)
{
    return module_keyring_revocation_serial();
}

static void revocation_format_fingerprint(const uint8_t *fingerprint,
                                          char *buffer)
{
    static const char hex[] = "0123456789abcdef";

    for (uint32_t i = 0; i < 32u; i++) {
        buffer[i * 2u] = hex[fingerprint[i] >> 4];
        buffer[i * 2u + 1u] = hex[fingerprint[i] & 0x0fu];
    }
    buffer[64] = '\0';
}

void revocation_report(void)
{
    char fingerprint[65];

    revocation_key_init();
    revocation_format_fingerprint(revocation_fingerprint, fingerprint);
    pr_info("revocation: serial=%llu applied=%llu denied=%llu entries=%llu seeds=%llu version=%u",
            (unsigned long long)module_keyring_revocation_serial(),
            (unsigned long long)revocation_statistics.applied,
            (unsigned long long)revocation_statistics.denied,
            (unsigned long long)revocation_statistics.entries,
            (unsigned long long)revocation_statistics.seeds,
            REVOCATION_BUNDLE_VERSION);
    pr_info("revocation: public key sha256=%s", fingerprint);
}

#if CONFIG_SELFTEST
void revocation_test_reset(void)
{
    memset(&revocation_statistics, 0, sizeof(revocation_statistics));
    revocation_persist_attempted = false;
}
#endif
