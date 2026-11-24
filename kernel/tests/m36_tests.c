#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/block.h>
#include <kernel/kfs.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m36_tests.h>
#include <kernel/module.h>
#include <kernel/module_certificate.h>
#include <kernel/module_keyring.h>
#include <kernel/module_loader.h>
#include <kernel/module_signature.h>
#include <kernel/module_signature_key.h>
#include <kernel/sha256.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/vfs.h>

#include "m36_certificates.h"

#define M36_STORE_DIR "/m36"
#define M36_STORE_PATH "/m36/keys.bin"
#define M36_STORE_IMAGE_MAX 4096u
#define M36_MODULE_PATH "/bin/m36module"
#define M36_MODULE_BUFFER (64u * 1024u)
#define M36_STORE_HEADER_SIZE 56u
#define M36_STORE_RECORD_SIZE 352u

static uint8_t m36_module[M36_MODULE_BUFFER];
static uint8_t m36_store_image[M36_STORE_IMAGE_MAX];
static bool m36_store_mounted;

static struct vfs_cred m36_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static uint64_t m36_audit_count(uint64_t since, uint32_t type, int32_t status)
{
    uint64_t latest = audit_sequence();
    uint64_t count = 0;

    for (uint64_t sequence = since + 1u; sequence <= latest; sequence++) {
        struct audit_record record;

        if (audit_read(sequence, &record) && record.type == type &&
            record.status == status) {
            count++;
        }
    }
    return count;
}

static uint64_t m36_audit_subject_count(uint64_t since, uint32_t type,
                                        int32_t status, uint64_t subject)
{
    uint64_t latest = audit_sequence();
    uint64_t count = 0;

    for (uint64_t sequence = since + 1u; sequence <= latest; sequence++) {
        struct audit_record record;

        if (audit_read(sequence, &record) && record.type == type &&
            record.status == status && record.subject == subject) {
            count++;
        }
    }
    return count;
}

static bool m36_find_key(uint32_t id, struct module_key_info *info)
{
    for (uint32_t index = 0; index < MODULE_KEYRING_CAPACITY; index++) {
        if (module_keyring_info(index, info) && info->id == id) {
            return true;
        }
    }
    return false;
}

static int m36_import(const uint8_t *bytes)
{
    struct module_key_certificate certificate;
    const char *error = NULL;

    memcpy(&certificate, bytes, sizeof(certificate));
    return module_keyring_import_certificate(&certificate, &error);
}

static long m36_read_path(const char *path, void *buffer, size_t capacity)
{
    struct vfs_file *file = NULL;
    long length;

    if (vfs_open(path, UAPI_O_RDONLY, 0u, m36_root_cred(), &file) != 0) {
        return -1;
    }
    length = vfs_read(file, 0, buffer, capacity);
    vfs_file_put(file);
    return length;
}

static int m36_write_path(const char *path, const void *data, size_t size)
{
    struct vfs_file *file = NULL;
    long written;
    int status;

    status = vfs_open(path, UAPI_O_CREAT | UAPI_O_TRUNC | UAPI_O_WRONLY,
                      0600u, m36_root_cred(), &file);
    if (status != 0) {
        return status;
    }
    written = vfs_write(file, 0, data, size);
    if (written != (long)size) {
        vfs_file_put(file);
        return -1;
    }
    status = vfs_fsync(file);
    vfs_file_put(file);
    return status;
}

static bool m36_mount_store(void)
{
    struct block_device *device;
    struct uapi_stat status;

    if (m36_store_mounted) {
        return true;
    }
    device = block_find("vda");
    if (device == NULL) {
        device = block_find("ata1");
    }
    if (device == NULL) {
        device = block_find("ram1");
    }
    if (device == NULL) {
        return false;
    }
    if (vfs_mkdir(M36_STORE_DIR, 0755u, m36_root_cred()) != 0 &&
        vfs_stat(M36_STORE_DIR, &status, m36_root_cred()) != 0) {
        return false;
    }
    if (!kfs_format(device)) {
        return false;
    }
    if (!vfs_mount_kfs(M36_STORE_DIR, device)) {
        return false;
    }
    m36_store_mounted = true;
    return true;
}

static long m36_read_module(void)
{
    long length = m36_read_path(M36_MODULE_PATH, m36_module,
                                sizeof(m36_module));

    if (length <= 0 || (size_t)length >= sizeof(m36_module)) {
        return -1;
    }
    return length;
}

static uint32_t m36_store_record_count(const uint8_t *image, size_t size)
{
    struct module_key_store_header header;

    if (size < sizeof(header)) {
        return UINT32_MAX;
    }
    memcpy(&header, image, sizeof(header));
    return header.record_count;
}

static bool m36_store_get_record(const uint8_t *image, size_t size,
                                 uint32_t index,
                                 struct module_key_store_record *record)
{
    size_t offset = M36_STORE_HEADER_SIZE +
                    (size_t)index * M36_STORE_RECORD_SIZE;

    if (offset + M36_STORE_RECORD_SIZE > size) {
        return false;
    }
    memcpy(record, image + offset, M36_STORE_RECORD_SIZE);
    return true;
}

static void m36_store_put_record(uint8_t *image, uint32_t index,
                                 const struct module_key_store_record *record)
{
    size_t offset = M36_STORE_HEADER_SIZE +
                    (size_t)index * M36_STORE_RECORD_SIZE;

    memcpy(image + offset, record, M36_STORE_RECORD_SIZE);
}

static int m36_store_find_id(const uint8_t *image, size_t size, uint32_t id)
{
    uint32_t count = m36_store_record_count(image, size);

    for (uint32_t index = 0; index < count; index++) {
        struct module_key_store_record record;

        if (m36_store_get_record(image, size, index, &record) &&
            record.id == id) {
            return (int)index;
        }
    }
    return -1;
}

static void m36_store_fix_checksum(uint8_t *image, size_t size)
{
    struct module_key_store_header header;
    struct sha256_context context;
    uint8_t digest[SHA256_DIGEST_SIZE];

    memcpy(&header, image, sizeof(header));
    memset(header.checksum, 0, sizeof(header.checksum));
    memcpy(image, &header, sizeof(header));
    sha256_init(&context);
    sha256_update(&context, image, size);
    sha256_final(&context, digest);
    memcpy(image + offsetof(struct module_key_store_header, checksum), digest,
           sizeof(digest));
}

static void m36_write_store_variant(const char *path, uint8_t *image,
                                    size_t size)
{
    m36_store_fix_checksum(image, size);
    KTEST_ASSERT(m36_write_path(path, image, size) == 0);
}

static void m36_expect_denied(const uint8_t *bytes, int status,
                              const char *message)
{
    struct module_key_certificate certificate;
    const char *error = NULL;

    memcpy(&certificate, bytes, sizeof(certificate));
    int result = module_keyring_import_certificate(&certificate, &error);

    if (result != status || error == NULL || strcmp(error, message) != 0) {
        pr_info("m36: certificate denial mismatch expected=%d got=%d message=%s",
                status, result, error != NULL ? error : "(null)");
    }
    KTEST_ASSERT(result == status);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, message) == 0);
}

void m36_test_certificate(void)
{
    struct module_key_certificate certificate;
    struct module_key_certificate mutation;
    struct module_keyring_stats before;
    struct module_keyring_stats after;
    struct module_key_info info;
    uint64_t audit_before;

    module_keyring_test_reset();
    module_keyring_test_set_now(1500u);

    module_keyring_snapshot(&before);
    KTEST_ASSERT(before.capacity == MODULE_KEYRING_CAPACITY);
    KTEST_ASSERT(before.trusted == 1u);
    KTEST_ASSERT(before.provisions == 1u);
    KTEST_ASSERT(before.certificates == 0u);
    KTEST_ASSERT(before.chain_depth == 0u);

    memcpy(&certificate, m36_intermediate_certificate,
           sizeof(certificate));
    KTEST_ASSERT(certificate.magic == MODULE_CERTIFICATE_MAGIC);
    KTEST_ASSERT(certificate.version == MODULE_CERTIFICATE_VERSION);
    KTEST_ASSERT(certificate.body_size == MODULE_CERTIFICATE_BODY_SIZE);
    KTEST_ASSERT(certificate.subject_id == M36_INTERMEDIATE_KEY_ID);
    KTEST_ASSERT(certificate.depth == 1u);

    audit_before = audit_sequence();
    KTEST_ASSERT(m36_import(m36_intermediate_certificate) == 0);
    module_keyring_snapshot(&after);
    KTEST_ASSERT(after.certificates == before.certificates + 1u);
    KTEST_ASSERT(after.provisions == before.provisions + 1u);
    KTEST_ASSERT(after.trusted == before.trusted + 1u);
    KTEST_ASSERT(after.chain_depth == 1u);
    KTEST_ASSERT(m36_find_key(M36_INTERMEDIATE_KEY_ID, &info));
    KTEST_ASSERT(info.state == MODULE_KEY_STATE_TRUSTED);
    KTEST_ASSERT(info.depth == 1u);
    KTEST_ASSERT(info.not_before == 0u);
    KTEST_ASSERT(info.not_after == UINT64_MAX);
    KTEST_ASSERT(memcmp(info.issuer_fingerprint,
                        module_signature_key_fingerprint,
                        MODULE_KEY_FINGERPRINT_BYTES) == 0);
    KTEST_ASSERT(m36_audit_subject_count(audit_before,
                                        AUDIT_TYPE_MODULE_KEY_PROVISION, 0,
                                        M36_INTERMEDIATE_KEY_ID) == 1u);

    KTEST_ASSERT(m36_import(m36_intermediate_certificate) == -UAPI_EEXIST);

    mutation = certificate;
    mutation.magic ^= 1u;
    m36_expect_denied((const uint8_t *)&mutation, -UAPI_EINVAL,
                      "module certificate is invalid");
    mutation = certificate;
    mutation.version++;
    m36_expect_denied((const uint8_t *)&mutation, -UAPI_EINVAL,
                      "module certificate is invalid");
    mutation = certificate;
    mutation.body_size--;
    m36_expect_denied((const uint8_t *)&mutation, -UAPI_EINVAL,
                      "module certificate is invalid");
    mutation = certificate;
    mutation.subject_id = MODULE_KEY_ID_NONE;
    m36_expect_denied((const uint8_t *)&mutation, -UAPI_EINVAL,
                      "module certificate subject id is invalid");
    mutation = certificate;
    mutation.subject_id = 20u;
    mutation.depth = 0u;
    m36_expect_denied((const uint8_t *)&mutation, -UAPI_EINVAL,
                      "module certificate chain depth is invalid");
    mutation = certificate;
    mutation.subject_id = 20u;
    mutation.depth = 2u;
    m36_expect_denied((const uint8_t *)&mutation, -UAPI_EINVAL,
                      "module certificate chain depth is invalid");
    mutation = certificate;
    mutation.subject_id = 20u;
    mutation.subject_fingerprint[0] ^= 1u;
    m36_expect_denied((const uint8_t *)&mutation, -UAPI_EINVAL,
                      "module certificate fingerprint mismatch");
    mutation = certificate;
    mutation.subject_id = 20u;
    mutation.subject_modulus[0] = 0u;
    m36_expect_denied((const uint8_t *)&mutation, -UAPI_EINVAL,
                      "module certificate modulus is invalid");
    mutation = certificate;
    mutation.subject_id = 20u;
    mutation.not_before = 2000u;
    mutation.not_after = 2000u;
    m36_expect_denied((const uint8_t *)&mutation, -UAPI_EINVAL,
                      "module certificate validity window is invalid");
    mutation = certificate;
    mutation.subject_id = 20u;
    memcpy(mutation.issuer_fingerprint, mutation.subject_fingerprint,
           MODULE_KEY_FINGERPRINT_BYTES);
    m36_expect_denied((const uint8_t *)&mutation, -UAPI_EINVAL,
                      "module certificate creates an issuer cycle");
    mutation = certificate;
    mutation.subject_id = 20u;
    mutation.not_before = 2000u;
    mutation.not_after = 3000u;
    m36_expect_denied((const uint8_t *)&mutation, -UAPI_EACCES,
                      "module certificate is not yet valid");
    mutation = certificate;
    mutation.subject_id = 20u;
    mutation.not_before = 1000u;
    mutation.not_after = 1200u;
    m36_expect_denied((const uint8_t *)&mutation, -UAPI_EACCES,
                      "module certificate has expired");
    mutation = certificate;
    mutation.subject_id = 20u;
    memset(mutation.issuer_fingerprint, 0xa5,
           MODULE_KEY_FINGERPRINT_BYTES);
    m36_expect_denied((const uint8_t *)&mutation, -UAPI_EINVAL,
                      "module certificate issuer is not provisioned");
    mutation = certificate;
    mutation.subject_id = 20u;
    memcpy(mutation.subject_modulus, m36_leaf_modulus,
           MODULE_KEY_MODULUS_BYTES);
    memcpy(mutation.subject_fingerprint, m36_leaf_fingerprint,
           MODULE_KEY_FINGERPRINT_BYTES);
    mutation.signature[0] ^= 1u;
    m36_expect_denied((const uint8_t *)&mutation, -UAPI_EACCES,
                      "module certificate signature verification failed");

    KTEST_ASSERT(m36_audit_count(audit_before, AUDIT_TYPE_MODULE_KEY_DENIED,
                                 -UAPI_EINVAL) >= 10u);
    KTEST_ASSERT(m36_audit_count(audit_before, AUDIT_TYPE_MODULE_KEY_DENIED,
                                 -UAPI_EACCES) >= 3u);

    pr_info("m36: certificate import subject=%u depth=%u certificates=%llu denied=14",
            (unsigned int)M36_INTERMEDIATE_KEY_ID,
            (unsigned int)info.depth,
            (unsigned long long)after.certificates);
}

void m36_test_chain(void)
{
    struct module_key_info intermediate;
    struct module_key_info leaf;
    struct module_key_info short_key;
    struct module_keyring_stats before;
    struct module_keyring_stats after;
    struct kmod_signature_info signature;
    const char *error = NULL;
    long length;

    module_keyring_snapshot(&before);
    KTEST_ASSERT(m36_find_key(M36_INTERMEDIATE_KEY_ID, &intermediate));
    KTEST_ASSERT(intermediate.depth == 1u);
    KTEST_ASSERT(m36_import(m36_leaf_certificate) == 0);
    KTEST_ASSERT(m36_import(m36_short_certificate) == 0);

    module_keyring_snapshot(&after);
    KTEST_ASSERT(after.certificates == before.certificates + 2u);
    KTEST_ASSERT(after.trusted == before.trusted + 2u);
    KTEST_ASSERT(after.chain_depth == MODULE_KEY_MAX_CHAIN_DEPTH);
    KTEST_ASSERT(m36_find_key(M36_LEAF_KEY_ID, &leaf));
    KTEST_ASSERT(leaf.depth == 2u);
    KTEST_ASSERT(memcmp(leaf.fingerprint, m36_leaf_fingerprint,
                        MODULE_KEY_FINGERPRINT_BYTES) == 0);
    KTEST_ASSERT(memcmp(leaf.issuer_fingerprint, intermediate.fingerprint,
                        MODULE_KEY_FINGERPRINT_BYTES) == 0);
    KTEST_ASSERT(m36_find_key(M36_SHORT_KEY_ID, &short_key));
    KTEST_ASSERT(short_key.depth == 2u);
    KTEST_ASSERT(short_key.not_before == 1000u);
    KTEST_ASSERT(short_key.not_after == 2000u);

    m36_expect_denied(m36_grandchild_certificate, -UAPI_EACCES,
                      "module certificate chain depth limit reached");

    length = m36_read_module();
    KTEST_ASSERT(length > (long)KMOD_SIGNATURE_TRAILER_SIZE);
    KTEST_ASSERT(kmod_signature_present(m36_module, (size_t)length));
    KTEST_ASSERT(kmod_signature_peek_key_id(m36_module, (size_t)length) ==
                 M36_LEAF_KEY_ID);
    KTEST_ASSERT(kmod_signature_verify(m36_module, (size_t)length, &signature,
                                       &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(signature.key_id == M36_LEAF_KEY_ID);

    KTEST_ASSERT(kmod_load_selftest_verified("m36-leaf", m36_module,
                                             (size_t)length, &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(kmod_is_loaded("m36sample"));
    KTEST_ASSERT(kmod_unload("m36sample") == 0);

    pr_info("m36: certificate chain intermediate=%u leaf=%u short=%u depth=%u grandchild=denied module=loaded",
            (unsigned int)M36_INTERMEDIATE_KEY_ID,
            (unsigned int)M36_LEAF_KEY_ID,
            (unsigned int)M36_SHORT_KEY_ID,
            (unsigned int)after.chain_depth);
}

void m36_test_expiry(void)
{
    struct module_key_certificate mutation;
    struct module_key_material material;
    struct module_key_info info;
    struct module_keyring_stats before;
    struct module_keyring_stats after;
    const char *error = NULL;

    module_keyring_test_set_now(999u);
    module_keyring_snapshot(&before);
    KTEST_ASSERT(module_keyring_acquire(M36_SHORT_KEY_ID, &material, &error) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signing key is not yet valid") == 0);
    module_keyring_snapshot(&after);
    KTEST_ASSERT(after.expired == before.expired);
    KTEST_ASSERT(after.trusted == before.trusted);

    module_keyring_test_set_now(1500u);
    KTEST_ASSERT(module_keyring_acquire(M36_SHORT_KEY_ID, &material, &error) ==
                 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(material.id == M36_SHORT_KEY_ID);
    KTEST_ASSERT(material.depth == 2u);
    KTEST_ASSERT(material.not_before == 1000u);
    KTEST_ASSERT(material.not_after == 2000u);

    module_keyring_test_set_now(2000u);
    module_keyring_snapshot(&before);
    KTEST_ASSERT(module_keyring_acquire(M36_SHORT_KEY_ID, &material, &error) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signing key has expired") == 0);
    module_keyring_snapshot(&after);
    KTEST_ASSERT(after.expired == before.expired + 1u);
    KTEST_ASSERT(after.trusted == before.trusted - 1u);
    KTEST_ASSERT(module_keyring_expired_count() == after.expired);
    KTEST_ASSERT(m36_find_key(M36_SHORT_KEY_ID, &info));
    KTEST_ASSERT(info.state == MODULE_KEY_STATE_EXPIRED);
    KTEST_ASSERT(module_keyring_acquire(M36_SHORT_KEY_ID, &material, &error) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(strcmp(error, "module signing key has expired") == 0);
    KTEST_ASSERT(module_keyring_expired_count() == after.expired);
    KTEST_ASSERT(module_keyring_revoke(M36_SHORT_KEY_ID, &error) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(strcmp(error, "module signing key has expired") == 0);
    KTEST_ASSERT(module_keyring_rotate(M36_SHORT_KEY_ID, MODULE_KEY_ID_BOOT,
                                       &error) == -UAPI_EACCES);
    KTEST_ASSERT(strcmp(error, "module signing key has expired") == 0);
    KTEST_ASSERT(module_keyring_rotate(MODULE_KEY_ID_BOOT, M36_SHORT_KEY_ID,
                                       &error) == -UAPI_EACCES);
    KTEST_ASSERT(strcmp(error, "module signing key has expired") == 0);

    memcpy(&mutation, m36_short_certificate, sizeof(mutation));
    mutation.subject_id = 20u;
    m36_expect_denied((const uint8_t *)&mutation, -UAPI_EACCES,
                      "module certificate has expired");
    module_keyring_test_set_now(999u);
    m36_expect_denied((const uint8_t *)&mutation, -UAPI_EACCES,
                      "module certificate is not yet valid");
    module_keyring_test_set_now(2000u);

    KTEST_ASSERT(m36_find_key(M36_SHORT_KEY_ID, &info));
    KTEST_ASSERT(info.state == MODULE_KEY_STATE_EXPIRED);

    pr_info("m36: key expiry window=[%llu,%llu) now=%llu expired=%u terminal=yes",
            1000ull, 2000ull,
            (unsigned long long)module_keyring_now_seconds(),
            (unsigned int)module_keyring_expired_count());
}

void m36_test_persist(void)
{
    struct module_key_store_header header;
    struct module_key_store_record record;
    struct module_keyring_stats before;
    struct module_keyring_stats after;
    struct module_key_info info;
    struct kmod_signature_info signature;
    const char *error = NULL;
    uint64_t save_count;
    long length;
    long image_length;
    int index;

    KTEST_ASSERT(m36_mount_store());
    module_keyring_test_set_now(1500u);

    KTEST_ASSERT(module_keyring_revoke(M36_LEAF_KEY_ID, &error) == 0);
    KTEST_ASSERT(error == NULL);
    module_keyring_snapshot(&before);
    KTEST_ASSERT(before.trusted == 2u);
    KTEST_ASSERT(before.revoked == 1u);
    KTEST_ASSERT(before.expired == 1u);

    KTEST_ASSERT(module_keyring_store_save(M36_STORE_PATH, &error) == 0);
    KTEST_ASSERT(error == NULL);
    module_keyring_snapshot(&after);
    KTEST_ASSERT(after.store_saves == before.store_saves + 1u);
    KTEST_ASSERT(after.store_errors == before.store_errors);
    save_count = after.store_saves;

    {
        struct vfs_file *temporary = NULL;

        KTEST_ASSERT(vfs_open(M36_STORE_PATH ".tmp", UAPI_O_RDONLY, 0u,
                              m36_root_cred(), &temporary) != 0);
    }

    image_length = m36_read_path(M36_STORE_PATH, m36_store_image,
                                 sizeof(m36_store_image));
    KTEST_ASSERT(image_length ==
                 (long)(M36_STORE_HEADER_SIZE + 4u * M36_STORE_RECORD_SIZE));
    memcpy(&header, m36_store_image, sizeof(header));
    KTEST_ASSERT(header.magic == MODULE_KEY_STORE_MAGIC);
    KTEST_ASSERT(header.version == MODULE_KEY_STORE_VERSION);
    KTEST_ASSERT(header.record_size == M36_STORE_RECORD_SIZE);
    KTEST_ASSERT(header.record_count == 4u);
    KTEST_ASSERT(header.reserved == 0u);

    module_keyring_test_reset();
    module_keyring_test_set_now(1500u);
    KTEST_ASSERT(module_keyring_store_load(M36_STORE_PATH, &error) == 0);
    KTEST_ASSERT(error == NULL);
    module_keyring_snapshot(&after);
    KTEST_ASSERT(after.store_loads == 1u);
    KTEST_ASSERT(after.trusted == 2u);
    KTEST_ASSERT(after.revoked == 1u);
    KTEST_ASSERT(after.expired == 1u);
    KTEST_ASSERT(m36_find_key(M36_LEAF_KEY_ID, &info));
    KTEST_ASSERT(info.state == MODULE_KEY_STATE_REVOKED);
    KTEST_ASSERT(m36_find_key(M36_SHORT_KEY_ID, &info));
    KTEST_ASSERT(info.state == MODULE_KEY_STATE_EXPIRED);

    KTEST_ASSERT(module_keyring_acquire(M36_LEAF_KEY_ID, NULL, &error) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(module_keyring_provision(
                     9u, m36_leaf_modulus, MODULE_KEY_MODULUS_BYTES,
                     m36_leaf_fingerprint, &error) == -UAPI_EEXIST);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error,
                        "module key material is already provisioned") == 0);
    KTEST_ASSERT(m36_import(m36_leaf_certificate) == -UAPI_EEXIST);

    length = m36_read_module();
    KTEST_ASSERT(length > (long)KMOD_SIGNATURE_TRAILER_SIZE);
    KTEST_ASSERT(kmod_signature_verify(m36_module, (size_t)length, &signature,
                                       &error) == -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signing key is revoked") == 0);

    index = m36_store_find_id(m36_store_image, (size_t)image_length,
                              M36_LEAF_KEY_ID);
    KTEST_ASSERT(index >= 0);
    KTEST_ASSERT(m36_store_get_record(m36_store_image, (size_t)image_length,
                                      (uint32_t)index, &record));
    KTEST_ASSERT(record.state == MODULE_KEY_STATE_REVOKED);
    record.state = MODULE_KEY_STATE_TRUSTED;
    m36_store_put_record(m36_store_image, (uint32_t)index, &record);

    index = m36_store_find_id(m36_store_image, (size_t)image_length,
                              M36_SHORT_KEY_ID);
    KTEST_ASSERT(index >= 0);
    KTEST_ASSERT(m36_store_get_record(m36_store_image, (size_t)image_length,
                                      (uint32_t)index, &record));
    KTEST_ASSERT(record.state == MODULE_KEY_STATE_EXPIRED);
    record.state = MODULE_KEY_STATE_TRUSTED;
    m36_store_put_record(m36_store_image, (uint32_t)index, &record);
    m36_write_store_variant(M36_STORE_PATH ".resurrect", m36_store_image,
                            (size_t)image_length);

    KTEST_ASSERT(module_keyring_store_load(M36_STORE_PATH ".resurrect",
                                           &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(m36_find_key(M36_LEAF_KEY_ID, &info));
    KTEST_ASSERT(info.state == MODULE_KEY_STATE_REVOKED);
    KTEST_ASSERT(m36_find_key(M36_SHORT_KEY_ID, &info));
    KTEST_ASSERT(info.state == MODULE_KEY_STATE_EXPIRED);
    module_keyring_snapshot(&after);
    KTEST_ASSERT(after.trusted == 2u);
    KTEST_ASSERT(after.revoked == 1u);
    KTEST_ASSERT(after.expired == 1u);

    pr_info("m36: key store persist records=%u trusted=%u revoked=%u expired=%u saves=%llu loads=%llu tombstones=preserved",
            (unsigned int)header.record_count, after.trusted, after.revoked,
            after.expired, (unsigned long long)save_count,
            (unsigned long long)after.store_loads);
}

void m36_test_store(void)
{
    struct module_key_store_header header;
    struct module_key_store_record record;
    struct module_key_material material;
    struct module_keyring_stats stats;
    const char *error = NULL;
    long length;
    int index;

    KTEST_ASSERT(m36_mount_store());
    module_keyring_test_reset();
    module_keyring_test_set_now(1500u);
    KTEST_ASSERT(m36_import(m36_intermediate_certificate) == 0);
    KTEST_ASSERT(module_keyring_store_save(M36_STORE_PATH ".good",
                                           &error) == 0);
    KTEST_ASSERT(error == NULL);

    length = m36_read_path(M36_STORE_PATH ".good", m36_store_image,
                           sizeof(m36_store_image));
    KTEST_ASSERT(length ==
                 (long)(M36_STORE_HEADER_SIZE + 2u * M36_STORE_RECORD_SIZE));
    memcpy(&header, m36_store_image, sizeof(header));
    KTEST_ASSERT(header.record_count == 2u);

    m36_store_image[offsetof(struct module_key_store_header, checksum)] ^= 1u;
    KTEST_ASSERT(m36_write_path(M36_STORE_PATH ".badsum", m36_store_image,
                                (size_t)length) == 0);
    KTEST_ASSERT(module_keyring_store_load(M36_STORE_PATH ".badsum",
                                           &error) == -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "key store checksum mismatch") == 0);
    module_keyring_snapshot(&stats);
    KTEST_ASSERT(stats.trusted == 2u);
    KTEST_ASSERT(stats.revoked == 0u);
    KTEST_ASSERT(stats.expired == 0u);

    m36_store_image[offsetof(struct module_key_store_header, checksum)] ^= 1u;
    KTEST_ASSERT(m36_write_path(M36_STORE_PATH ".short", m36_store_image,
                                (size_t)length - 1u) == 0);
    KTEST_ASSERT(module_keyring_store_load(M36_STORE_PATH ".short",
                                           &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error,
                        "key store size does not match its records") == 0);

    m36_store_image[0] ^= 1u;
    KTEST_ASSERT(m36_write_path(M36_STORE_PATH ".magic", m36_store_image,
                                (size_t)length) == 0);
    KTEST_ASSERT(module_keyring_store_load(M36_STORE_PATH ".magic",
                                           &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "key store header is invalid") == 0);
    m36_store_image[0] ^= 1u;

    index = m36_store_find_id(m36_store_image, (size_t)length,
                              M36_INTERMEDIATE_KEY_ID);
    KTEST_ASSERT(index >= 0);
    KTEST_ASSERT(m36_store_get_record(m36_store_image, (size_t)length,
                                      (uint32_t)index, &record));
    record.id = MODULE_KEY_ID_BOOT;
    m36_store_put_record(m36_store_image, (uint32_t)index, &record);
    m36_write_store_variant(M36_STORE_PATH ".duplicate", m36_store_image,
                            (size_t)length);
    KTEST_ASSERT(module_keyring_store_load(M36_STORE_PATH ".duplicate",
                                           &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "key store record id is duplicated") == 0);

    KTEST_ASSERT(m36_store_get_record(m36_store_image, (size_t)length,
                                      (uint32_t)index, &record));
    record.id = M36_INTERMEDIATE_KEY_ID;
    record.depth = 1u;
    memcpy(record.issuer_fingerprint, record.fingerprint,
           MODULE_KEY_FINGERPRINT_BYTES);
    m36_store_put_record(m36_store_image, (uint32_t)index, &record);
    m36_write_store_variant(M36_STORE_PATH ".link", m36_store_image,
                            (size_t)length);
    KTEST_ASSERT(module_keyring_store_load(M36_STORE_PATH ".link",
                                           &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error,
                        "key store record linkage is invalid") == 0);

    KTEST_ASSERT(m36_store_get_record(m36_store_image, (size_t)length,
                                      (uint32_t)index, &record));
    memset(record.issuer_fingerprint, 0, MODULE_KEY_FINGERPRINT_BYTES);
    record.depth = 0u;
    record.not_before = 2000u;
    record.not_after = 2000u;
    m36_store_put_record(m36_store_image, (uint32_t)index, &record);
    m36_write_store_variant(M36_STORE_PATH ".window", m36_store_image,
                            (size_t)length);
    KTEST_ASSERT(module_keyring_store_load(M36_STORE_PATH ".window",
                                           &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "key store record is invalid") == 0);

    KTEST_ASSERT(m36_store_get_record(m36_store_image, (size_t)length,
                                      (uint32_t)index, &record));
    record.not_before = 0u;
    record.not_after = UINT64_MAX;
    m36_store_put_record(m36_store_image, (uint32_t)index, &record);
    KTEST_ASSERT(m36_store_get_record(m36_store_image, (size_t)length, 0u,
                                      &record));
    record.id = 7u;
    m36_store_put_record(m36_store_image, 0u, &record);
    m36_write_store_variant(M36_STORE_PATH ".conflict", m36_store_image,
                            (size_t)length);
    KTEST_ASSERT(module_keyring_store_load(M36_STORE_PATH ".conflict",
                                           &error) == -UAPI_EEXIST);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error,
                        "key store record conflicts with the live keyring") ==
                 0);
    module_keyring_snapshot(&stats);
    KTEST_ASSERT(stats.trusted == 2u);
    KTEST_ASSERT(stats.store_errors >= 6u);

    KTEST_ASSERT(module_keyring_store_load(M36_STORE_PATH ".good",
                                           &error) == 0);
    KTEST_ASSERT(error == NULL);
    module_keyring_snapshot(&stats);
    KTEST_ASSERT(stats.trusted == 2u);
    KTEST_ASSERT(stats.store_loads == 1u);

    KTEST_ASSERT(m36_import(m36_leaf_certificate) == 0);
    KTEST_ASSERT(m36_import(m36_short_certificate) == 0);
    module_keyring_test_set_now(2000u);
    KTEST_ASSERT(module_keyring_acquire(M36_SHORT_KEY_ID, &material,
                                        &error) == -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signing key has expired") == 0);
    KTEST_ASSERT(module_keyring_revoke(M36_LEAF_KEY_ID, &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(module_keyring_store_save(M36_STORE_PATH, &error) == 0);
    KTEST_ASSERT(error == NULL);
    module_keyring_snapshot(&stats);
    KTEST_ASSERT(stats.trusted == 2u);
    KTEST_ASSERT(stats.revoked == 1u);
    KTEST_ASSERT(stats.expired == 1u);
    KTEST_ASSERT(stats.certificates == 3u);
    KTEST_ASSERT(stats.chain_depth == MODULE_KEY_MAX_CHAIN_DEPTH);
    KTEST_ASSERT(stats.store_saves == 2u);

    pr_info("m36: keyring final trusted=%u revoked=%u expired=%u certificates=%llu chain_depth=%u store_saves=%llu",
            stats.trusted, stats.revoked, stats.expired,
            (unsigned long long)stats.certificates, stats.chain_depth,
            (unsigned long long)stats.store_saves);
    pr_info("m36: key store validation rejects checksum size header duplicate linkage window conflict good=loaded errors=%llu",
            (unsigned long long)stats.store_errors);
}

void m36_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M44_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M33_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(MODULE_CERTIFICATE_MAGIC == 0x4D333643u);
    KTEST_ASSERT(MODULE_CERTIFICATE_VERSION == 1u);
    KTEST_ASSERT(MODULE_CERTIFICATE_BODY_SIZE == 352u);
    KTEST_ASSERT(MODULE_CERTIFICATE_SIZE == 608u);
    KTEST_ASSERT(MODULE_KEY_MAX_CHAIN_DEPTH == 2u);
    KTEST_ASSERT(MODULE_KEY_STORE_MAGIC == 0x4D4B53544F524531ull);
    KTEST_ASSERT(MODULE_KEY_STATE_EXPIRED == 3u);
    KTEST_ASSERT(AUDIT_TYPE_MODULE_KEY_EXPIRED == 42u);
    KTEST_ASSERT(AUDIT_TYPE_MODULE_KEY_STORE == 43u);

    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0);
    }
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_AUDIT_STREAM),
                        "audit_stream") == 0);

    pr_info("m36: syscall table unchanged count=%u abi=%u certificate=%u store=%u",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX,
            (unsigned int)MODULE_CERTIFICATE_SIZE,
            (unsigned int)M36_STORE_RECORD_SIZE);
}
