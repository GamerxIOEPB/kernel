#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/heap.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m31_tests.h>
#include <kernel/module.h>
#include <kernel/module_keyring.h>
#include <kernel/module_loader.h>
#include <kernel/module_signature.h>
#include <kernel/module_signature_key.h>
#include <kernel/sha256.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/vfs.h>

#define M31_MODULE_PATH "/bin/m31module"
#define M31_BOOT_MODULE_PATH "/boot/m12sample.elf"
#define M31_MODULE_BUFFER (64u * 1024u)
#define M31_MARKER 0x314b45594c494645ull

static uint8_t m31_module[M31_MODULE_BUFFER];

static struct vfs_cred m31_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static long m31_read_module(void)
{
    struct vfs_file *file = NULL;
    long length;

    if (vfs_open(M31_MODULE_PATH, UAPI_O_RDONLY, 0, m31_root_cred(), &file) !=
        0) {
        return -1;
    }
    length = vfs_read(file, 0, m31_module, sizeof(m31_module));
    vfs_file_put(file);
    if (length <= 0 || (size_t)length >= sizeof(m31_module)) {
        return -1;
    }
    return length;
}

static uint64_t m31_audit_count(uint64_t since, uint32_t type, int32_t status)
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

static uint64_t m31_audit_subject_count(uint64_t since, uint32_t type,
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

static struct kmod_signature_trailer m31_trailer(const uint8_t *data,
                                                 size_t size)
{
    struct kmod_signature_trailer trailer;

    memcpy(&trailer, data + size - KMOD_SIGNATURE_TRAILER_SIZE,
           sizeof(trailer));
    return trailer;
}

static void m31_store_trailer(uint8_t *data, size_t size,
                              const struct kmod_signature_trailer *trailer)
{
    memcpy(data + size - KMOD_SIGNATURE_TRAILER_SIZE, trailer,
           sizeof(*trailer));
}

void m31_test_key_provision(void)
{
    struct module_keyring_stats before;
    struct module_keyring_stats after;
    struct module_key_material material;
    struct module_key_info info;
    uint8_t zero_modulus[MODULE_KEY_MODULUS_BYTES];
    uint8_t zero_fingerprint[MODULE_KEY_FINGERPRINT_BYTES];
    uint8_t bad_fingerprint[MODULE_KEY_FINGERPRINT_BYTES];
    const char *error = NULL;
    uint64_t audit_before;

    module_keyring_snapshot(&before);
    KTEST_ASSERT(before.capacity == MODULE_KEYRING_CAPACITY);
    KTEST_ASSERT(before.trusted == 1u);
    KTEST_ASSERT(before.revoked == 0u);
    KTEST_ASSERT(before.provisions == 1u);
    KTEST_ASSERT(module_keyring_trusted_count() == 1u);
    KTEST_ASSERT(module_keyring_revoked_count() == 0u);
    KTEST_ASSERT(module_keyring_info(0, &info));
    KTEST_ASSERT(info.id == MODULE_KEY_ID_BOOT);
    KTEST_ASSERT(info.state == MODULE_KEY_STATE_TRUSTED);
    KTEST_ASSERT(memcmp(info.fingerprint, module_signature_key_fingerprint,
                        sizeof(info.fingerprint)) == 0);

    KTEST_ASSERT(module_keyring_acquire(MODULE_KEY_ID_BOOT, &material,
                                        &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(material.id == MODULE_KEY_ID_BOOT);
    KTEST_ASSERT(material.state == MODULE_KEY_STATE_TRUSTED);
    KTEST_ASSERT(memcmp(material.modulus, module_signature_modulus,
                        sizeof(material.modulus)) == 0);

    KTEST_ASSERT(module_keyring_acquire(MODULE_SIGNATURE_M31_KEY_ID, &material,
                                        &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signing key is not provisioned") == 0);

    audit_before = audit_sequence();
    KTEST_ASSERT(module_keyring_provision(
                     MODULE_SIGNATURE_M31_KEY_ID,
                     module_signature_m31_modulus,
                     MODULE_KEY_MODULUS_BYTES,
                     module_signature_m31_key_fingerprint, &error) == 0);
    KTEST_ASSERT(error == NULL);
    module_keyring_snapshot(&after);
    KTEST_ASSERT(after.provisions == before.provisions + 1u);
    KTEST_ASSERT(after.trusted == before.trusted + 1u);
    KTEST_ASSERT(after.revoked == before.revoked);
    KTEST_ASSERT(module_keyring_trusted_count() == 2u);

    KTEST_ASSERT(module_keyring_acquire(MODULE_SIGNATURE_M31_KEY_ID, &material,
                                        &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(material.id == MODULE_SIGNATURE_M31_KEY_ID);
    KTEST_ASSERT(material.state == MODULE_KEY_STATE_TRUSTED);
    KTEST_ASSERT(memcmp(material.modulus, module_signature_m31_modulus,
                        sizeof(material.modulus)) == 0);
    KTEST_ASSERT(memcmp(material.fingerprint,
                        module_signature_m31_key_fingerprint,
                        sizeof(material.fingerprint)) == 0);

    KTEST_ASSERT(module_keyring_provision(
                     MODULE_SIGNATURE_M31_KEY_ID,
                     module_signature_m31_modulus,
                     MODULE_KEY_MODULUS_BYTES,
                     module_signature_m31_key_fingerprint, &error) ==
                 -UAPI_EEXIST);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error,
                        "module signing key id is already provisioned") == 0);

    KTEST_ASSERT(module_keyring_provision(
                     9u, module_signature_m31_modulus,
                     MODULE_KEY_MODULUS_BYTES,
                     module_signature_m31_key_fingerprint, &error) ==
                 -UAPI_EEXIST);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error,
                        "module key material is already provisioned") == 0);

    memcpy(bad_fingerprint, module_signature_m31_key_fingerprint,
           sizeof(bad_fingerprint));
    bad_fingerprint[0] ^= 1u;
    KTEST_ASSERT(module_keyring_provision(
                     9u, module_signature_m31_modulus,
                     MODULE_KEY_MODULUS_BYTES, bad_fingerprint, &error) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module key fingerprint mismatch") == 0);

    memset(zero_modulus, 0, sizeof(zero_modulus));
    sha256_hash(zero_modulus, sizeof(zero_modulus), zero_fingerprint);
    KTEST_ASSERT(module_keyring_provision(9u, zero_modulus,
                                          sizeof(zero_modulus),
                                          zero_fingerprint, &error) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module key material is invalid") == 0);

    KTEST_ASSERT(module_keyring_provision(
                     0u, module_signature_m31_modulus,
                     MODULE_KEY_MODULUS_BYTES,
                     module_signature_m31_key_fingerprint, &error) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module key id is invalid") == 0);

    KTEST_ASSERT(m31_audit_subject_count(
                     audit_before, AUDIT_TYPE_MODULE_KEY_PROVISION, 0,
                     MODULE_SIGNATURE_M31_KEY_ID) == 1u);
    KTEST_ASSERT(m31_audit_count(audit_before, AUDIT_TYPE_MODULE_KEY_DENIED,
                                 -UAPI_EEXIST) >= 2u);
    KTEST_ASSERT(m31_audit_count(audit_before, AUDIT_TYPE_MODULE_KEY_DENIED,
                                 -UAPI_EINVAL) >= 3u);

    pr_info("m31: key provisioning trusted=%u revoked=%u duplicates=2 invalid=3",
            module_keyring_trusted_count(), module_keyring_revoked_count());
}

void m31_test_key_multi(void)
{
    const struct kernel_module *boot_module =
        module_find(M31_BOOT_MODULE_PATH);
    const struct kmod_stats *stats = kmod_get_stats();
    struct module_keyring_stats key_before;
    struct module_keyring_stats key_after;
    struct kmod_signature_info info;
    struct kmod_signature_trailer trailer;
    const char *error = NULL;
    uint8_t *copy;
    uint64_t result = 0;
    long length;
    uint64_t verified_before;
    uint64_t failures_before;
    uint32_t loaded_before;

    KTEST_ASSERT(boot_module != NULL);
    KTEST_ASSERT(boot_module->data != NULL);
    length = m31_read_module();
    KTEST_ASSERT(length > (long)KMOD_SIGNATURE_TRAILER_SIZE);
    KTEST_ASSERT(kmod_signature_present(m31_module, (size_t)length));
    KTEST_ASSERT(kmod_signature_peek_key_id(m31_module, (size_t)length) ==
                 MODULE_SIGNATURE_M31_KEY_ID);

    KTEST_ASSERT(kmod_signature_verify(m31_module, (size_t)length, &info,
                                       &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(info.key_id == MODULE_SIGNATURE_M31_KEY_ID);

    loaded_before = kmod_loaded_count();
    verified_before = stats->signatures_verified;
    failures_before = stats->signature_failures;
    module_keyring_snapshot(&key_before);

    KTEST_ASSERT(kmod_load_selftest_verified(M31_MODULE_PATH, m31_module,
                                             (size_t)length, &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(kmod_is_loaded("m31sample"));
    KTEST_ASSERT(kmod_call("m31sample", "kmod_marker", 0, 0, 0, &result) == 0);
    KTEST_ASSERT(result == M31_MARKER);
    KTEST_ASSERT(kmod_unload("m31sample") == 0);
    KTEST_ASSERT(kmod_loaded_count() == loaded_before);

    KTEST_ASSERT(kmod_signature_verify(boot_module->data, boot_module->size,
                                       &info, &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(info.key_id == MODULE_KEY_ID_BOOT);
    KTEST_ASSERT(kmod_load_selftest_verified(
                     M31_BOOT_MODULE_PATH, boot_module->data,
                     boot_module->size, &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(kmod_is_loaded("m12sample"));
    KTEST_ASSERT(kmod_unload("m12sample") == 0);
    KTEST_ASSERT(kmod_loaded_count() == loaded_before);

    copy = heap_alloc((size_t)length);
    KTEST_ASSERT(copy != NULL);
    memcpy(copy, m31_module, (size_t)length);
    trailer = m31_trailer(copy, (size_t)length);
    trailer.key_id = 3u;
    m31_store_trailer(copy, (size_t)length, &trailer);
    KTEST_ASSERT(kmod_signature_verify(copy, (size_t)length, NULL, &error) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signing key is not provisioned") == 0);
    heap_free(copy);

    module_keyring_snapshot(&key_after);
    KTEST_ASSERT(stats->signatures_verified == verified_before + 2u);
    KTEST_ASSERT(stats->signature_failures == failures_before);
    KTEST_ASSERT(key_after.verifications == key_before.verifications + 3u);
    KTEST_ASSERT(key_after.verification_failures ==
                 key_before.verification_failures + 1u);

    pr_info("m31: multi-key verification key1=1 key2=2 unknown=denied verified=%llu",
            (unsigned long long)key_after.verifications);
}

void m31_test_key_tamper(void)
{
    const struct kmod_stats *stats = kmod_get_stats();
    struct module_keyring_stats key_before;
    struct module_keyring_stats key_after;
    struct kmod_signature_trailer trailer;
    const char *error = NULL;
    uint8_t *copy;
    long length;
    uint64_t audit_before;
    uint64_t failures_before;
    uint32_t loaded_before;

    length = m31_read_module();
    KTEST_ASSERT(length > (long)KMOD_SIGNATURE_TRAILER_SIZE);
    copy = heap_alloc((size_t)length);
    KTEST_ASSERT(copy != NULL);
    memcpy(copy, m31_module, (size_t)length);

    loaded_before = kmod_loaded_count();
    failures_before = stats->signature_failures;
    module_keyring_snapshot(&key_before);
    audit_before = audit_sequence();

    copy[64] ^= 1u;
    KTEST_ASSERT(kmod_signature_verify(copy, (size_t)length, NULL, &error) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signature digest mismatch") == 0);
    KTEST_ASSERT(kmod_load_selftest_verified("m31-payload", copy,
                                             (size_t)length, &error) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signature digest mismatch") == 0);
    KTEST_ASSERT(kmod_loaded_count() == loaded_before);

    memcpy(copy, m31_module, (size_t)length);
    trailer = m31_trailer(copy, (size_t)length);
    trailer.signature[255] ^= 1u;
    m31_store_trailer(copy, (size_t)length, &trailer);
    KTEST_ASSERT(kmod_signature_verify(copy, (size_t)length, NULL, &error) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signature verification failed") == 0);
    KTEST_ASSERT(kmod_load_selftest_verified("m31-signature", copy,
                                             (size_t)length, &error) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signature verification failed") == 0);
    KTEST_ASSERT(kmod_loaded_count() == loaded_before);

    module_keyring_snapshot(&key_after);
    KTEST_ASSERT(stats->signature_failures == failures_before + 2u);
    KTEST_ASSERT(key_after.verifications == key_before.verifications);
    KTEST_ASSERT(key_after.verification_failures ==
                 key_before.verification_failures + 2u);
    KTEST_ASSERT(m31_audit_count(audit_before, AUDIT_TYPE_MODULE_SIGNATURE,
                                 -UAPI_EACCES) >= 2u);

    heap_free(copy);
    pr_info("m31: tampered key-2 module denied payload=1 signature=1");
}

void m31_test_key_rotation(void)
{
    const struct kernel_module *boot_module =
        module_find(M31_BOOT_MODULE_PATH);
    const struct kmod_stats *stats = kmod_get_stats();
    struct module_keyring_stats before;
    struct module_keyring_stats after;
    const char *error = NULL;
    long length;
    uint64_t audit_before;
    uint64_t failures_before;
    uint32_t loaded_before;

    KTEST_ASSERT(boot_module != NULL);
    length = m31_read_module();
    KTEST_ASSERT(length > (long)KMOD_SIGNATURE_TRAILER_SIZE);
    loaded_before = kmod_loaded_count();
    failures_before = stats->signature_failures;
    module_keyring_snapshot(&before);
    KTEST_ASSERT(before.trusted == 2u);
    KTEST_ASSERT(before.revoked == 0u);
    audit_before = audit_sequence();

    KTEST_ASSERT(module_keyring_rotate(MODULE_KEY_ID_BOOT,
                                       MODULE_SIGNATURE_M31_KEY_ID,
                                       &error) == 0);
    KTEST_ASSERT(error == NULL);
    module_keyring_snapshot(&after);
    KTEST_ASSERT(after.rotations == before.rotations + 1u);
    KTEST_ASSERT(after.revocations == before.revocations);
    KTEST_ASSERT(after.trusted == 1u);
    KTEST_ASSERT(after.revoked == 1u);
    KTEST_ASSERT(module_keyring_trusted_count() == 1u);
    KTEST_ASSERT(module_keyring_revoked_count() == 1u);

    KTEST_ASSERT(module_keyring_acquire(MODULE_KEY_ID_BOOT, NULL, &error) ==
                 -UAPI_EINVAL);
    {
        struct module_key_material material;

        KTEST_ASSERT(module_keyring_acquire(MODULE_KEY_ID_BOOT, &material,
                                            &error) == -UAPI_EACCES);
        KTEST_ASSERT(error != NULL);
        KTEST_ASSERT(strcmp(error, "module signing key is revoked") == 0);
    }

    KTEST_ASSERT(kmod_signature_verify(boot_module->data, boot_module->size,
                                       NULL, &error) == -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signing key is revoked") == 0);
    KTEST_ASSERT(kmod_load_selftest_verified(
                     M31_BOOT_MODULE_PATH, boot_module->data,
                     boot_module->size, &error) == -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signing key is revoked") == 0);
    KTEST_ASSERT(kmod_loaded_count() == loaded_before);

    KTEST_ASSERT(kmod_load_selftest_verified(M31_MODULE_PATH, m31_module,
                                             (size_t)length, &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(kmod_is_loaded("m31sample"));
    KTEST_ASSERT(kmod_unload("m31sample") == 0);
    KTEST_ASSERT(kmod_loaded_count() == loaded_before);

    KTEST_ASSERT(module_keyring_rotate(MODULE_KEY_ID_BOOT,
                                       MODULE_SIGNATURE_M31_KEY_ID,
                                       &error) == -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "current module signing key is revoked") == 0);
    KTEST_ASSERT(module_keyring_rotate(MODULE_SIGNATURE_M31_KEY_ID,
                                       MODULE_SIGNATURE_M31_KEY_ID,
                                       &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module key rotation ids are invalid") == 0);
    KTEST_ASSERT(module_keyring_rotate(MODULE_SIGNATURE_M31_KEY_ID,
                                       MODULE_KEY_ID_BOOT,
                                       &error) == -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "next module signing key is revoked") == 0);
    KTEST_ASSERT(module_keyring_rotate(MODULE_SIGNATURE_M31_KEY_ID, 9u,
                                       &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error,
                        "next module signing key is not provisioned") == 0);
    KTEST_ASSERT(module_keyring_revoke(9u, &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signing key is not provisioned") == 0);

    KTEST_ASSERT(stats->signature_failures == failures_before + 1u);
    KTEST_ASSERT(m31_audit_subject_count(audit_before,
                                        AUDIT_TYPE_MODULE_KEY_ROTATE, 0,
                                        MODULE_SIGNATURE_M31_KEY_ID) == 1u);
    KTEST_ASSERT(m31_audit_count(audit_before, AUDIT_TYPE_MODULE_KEY_DENIED,
                                 -UAPI_EACCES) >= 2u);
    KTEST_ASSERT(m31_audit_count(audit_before, AUDIT_TYPE_MODULE_KEY_DENIED,
                                 -UAPI_EINVAL) >= 3u);

    pr_info("m31: key rotation current=1 next=2 trusted=%u revoked=%u old=denied",
            module_keyring_trusted_count(), module_keyring_revoked_count());
}

void m31_test_key_revoke(void)
{
    const struct kmod_stats *stats = kmod_get_stats();
    struct module_keyring_stats before;
    struct module_keyring_stats after;
    const char *error = NULL;
    long length;
    uint64_t audit_before;
    uint64_t failures_before;
    uint32_t loaded_before;

    length = m31_read_module();
    KTEST_ASSERT(length > (long)KMOD_SIGNATURE_TRAILER_SIZE);
    loaded_before = kmod_loaded_count();
    failures_before = stats->signature_failures;
    module_keyring_snapshot(&before);
    KTEST_ASSERT(before.trusted == 1u);
    KTEST_ASSERT(before.revoked == 1u);
    audit_before = audit_sequence();

    KTEST_ASSERT(module_keyring_revoke(MODULE_SIGNATURE_M31_KEY_ID,
                                       &error) == 0);
    KTEST_ASSERT(error == NULL);
    module_keyring_snapshot(&after);
    KTEST_ASSERT(after.revocations == before.revocations + 1u);
    KTEST_ASSERT(after.rotations == before.rotations);
    KTEST_ASSERT(after.trusted == 0u);
    KTEST_ASSERT(after.revoked == 2u);
    KTEST_ASSERT(module_keyring_trusted_count() == 0u);
    KTEST_ASSERT(module_keyring_revoked_count() == 2u);

    KTEST_ASSERT(module_keyring_revoke(MODULE_SIGNATURE_M31_KEY_ID,
                                       &error) == -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signing key is already revoked") == 0);

    KTEST_ASSERT(kmod_signature_verify(m31_module, (size_t)length, NULL,
                                       &error) == -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signing key is revoked") == 0);
    KTEST_ASSERT(kmod_load_selftest_verified(M31_MODULE_PATH, m31_module,
                                             (size_t)length, &error) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signing key is revoked") == 0);
    KTEST_ASSERT(kmod_loaded_count() == loaded_before);
    KTEST_ASSERT(stats->signature_failures == failures_before + 1u);

    KTEST_ASSERT(m31_audit_subject_count(audit_before,
                                        AUDIT_TYPE_MODULE_KEY_REVOKE, 0,
                                        MODULE_SIGNATURE_M31_KEY_ID) == 1u);
    KTEST_ASSERT(m31_audit_subject_count(audit_before,
                                        AUDIT_TYPE_MODULE_KEY_DENIED,
                                        -UAPI_EACCES,
                                        MODULE_SIGNATURE_M31_KEY_ID) >= 1u);

    pr_info("m31: key revocation trusted=%u revoked=%u reuse=denied",
            module_keyring_trusted_count(), module_keyring_revoked_count());
}

void m31_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M48_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M31_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M30_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(MODULE_KEYRING_CAPACITY == 8u);
    KTEST_ASSERT(MODULE_KEY_MODULUS_BYTES == 256u);
    KTEST_ASSERT(MODULE_KEY_FINGERPRINT_BYTES == 32u);
    KTEST_ASSERT(MODULE_KEY_ID_BOOT == 1u);
    KTEST_ASSERT(MODULE_SIGNATURE_M31_KEY_ID == 2u);
    KTEST_ASSERT(kmod_signature_key_id() == MODULE_KEY_ID_BOOT);

    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0);
    }
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_AUDIT_STREAM),
                        "audit_stream") == 0);

    pr_info("m31: syscall table unchanged count=%u abi=%u keyring=%u",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX,
            (unsigned int)MODULE_KEYRING_CAPACITY);
}
