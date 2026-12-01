#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/aes_gcm.h>
#include <kernel/audit.h>
#include <kernel/block.h>
#include <kernel/keyseal.h>
#include <kernel/kfs.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m43_tests.h>
#include <kernel/module.h>
#include <kernel/module_keyring.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/tpm.h>
#include <kernel/vfs.h>

#define M43_STORE_DIR "/m43"
#define M43_SEALED_PATH "/m43/keys.sealed"
#define M43_PLAINTEXT_PATH "/m43/keys.store"
#define M43_STORE_MAX 4096u

static uint8_t m43_plaintext[KEYSEAL_PLAINTEXT_MAX];
static uint8_t m43_recovered[KEYSEAL_PLAINTEXT_MAX];
static uint8_t m43_envelope[KEYSEAL_ENVELOPE_MAX];
static uint8_t m43_store[M43_STORE_MAX];
static bool m43_mounted;

static struct vfs_cred m43_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static uint64_t m43_audit_count(uint64_t since, uint32_t type, int32_t status)
{
    uint64_t latest = audit_sequence();
    uint64_t count = 0u;

    for (uint64_t sequence = since + 1u; sequence <= latest; sequence++) {
        struct audit_record record;

        if (audit_read(sequence, &record) && record.type == type &&
            record.status == status) {
            count++;
        }
    }
    return count;
}

static int m43_write_path(const char *path, const void *data, size_t size)
{
    struct vfs_file *file = NULL;
    long written;
    int status;

    status = vfs_open(path, UAPI_O_CREAT | UAPI_O_TRUNC | UAPI_O_WRONLY,
                      0600u, m43_root_cred(), &file);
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

static bool m43_path_exists(const char *path)
{
    struct vfs_file *file = NULL;
    int status = vfs_open(path, UAPI_O_RDONLY, 0u, m43_root_cred(), &file);

    if (status == 0) {
        vfs_file_put(file);
        return true;
    }
    return false;
}

static bool m43_mount_store(void)
{
    struct block_device *device;
    struct uapi_stat status;

    if (m43_mounted) {
        return true;
    }
    device = block_find("ram1");
    if (device == NULL) {
        return false;
    }
    if (vfs_mkdir(M43_STORE_DIR, 0755u, m43_root_cred()) != 0 &&
        vfs_stat(M43_STORE_DIR, &status, m43_root_cred()) != 0) {
        return false;
    }
    if (!kfs_format(device)) {
        return false;
    }
    if (!vfs_mount_kfs(M43_STORE_DIR, device)) {
        return false;
    }
    m43_mounted = true;
    return true;
}

static void m43_fill_plaintext(size_t size)
{
    for (size_t i = 0; i < size; i++) {
        m43_plaintext[i] = (uint8_t)(i * 37u + 11u);
    }
}

static void m43_aes_gcm_vectors(void)
{
    static const uint8_t zero_key[AES256_KEY_SIZE] = {0};
    static const uint8_t zero_nonce[KEYSEAL_NONCE_SIZE] = {0};
    static const uint8_t zero_plaintext[AES_GCM_BLOCK_SIZE] = {0};
    static const uint8_t expected_zero_ciphertext[AES_GCM_BLOCK_SIZE] = {
        0xceu, 0xa7u, 0x40u, 0x3du, 0x4du, 0x60u, 0x6bu, 0x6eu,
        0x07u, 0x4eu, 0xc5u, 0xd3u, 0xbau, 0xf3u, 0x9du, 0x18u};
    static const uint8_t expected_zero_tag[AES_GCM_TAG_SIZE] = {
        0xd0u, 0xd1u, 0xc8u, 0xa7u, 0x99u, 0x99u, 0x6bu, 0xf0u,
        0x26u, 0x5bu, 0x98u, 0xb5u, 0xd4u, 0x8au, 0xb9u, 0x19u};
    static const uint8_t range_key[AES256_KEY_SIZE] = {
        0x00u, 0x01u, 0x02u, 0x03u, 0x04u, 0x05u, 0x06u, 0x07u,
        0x08u, 0x09u, 0x0au, 0x0bu, 0x0cu, 0x0du, 0x0eu, 0x0fu,
        0x10u, 0x11u, 0x12u, 0x13u, 0x14u, 0x15u, 0x16u, 0x17u,
        0x18u, 0x19u, 0x1au, 0x1bu, 0x1cu, 0x1du, 0x1eu, 0x1fu};
    static const uint8_t range_nonce[KEYSEAL_NONCE_SIZE] = {
        0x00u, 0x01u, 0x02u, 0x03u, 0x04u, 0x05u,
        0x06u, 0x07u, 0x08u, 0x09u, 0x0au, 0x0bu};
    static const uint8_t range_aad[16] = {
        0x6bu, 0x65u, 0x79u, 0x73u, 0x65u, 0x61u, 0x6cu, 0x2du,
        0x61u, 0x61u, 0x64u, 0x2du, 0x30u, 0x30u, 0x30u, 0x31u};
    static const uint8_t range_plaintext[34] = {
        0x4du, 0x34u, 0x33u, 0x20u, 0x73u, 0x65u, 0x61u, 0x6cu,
        0x65u, 0x64u, 0x20u, 0x6bu, 0x65u, 0x79u, 0x20u, 0x73u,
        0x74u, 0x6fu, 0x72u, 0x65u, 0x20u, 0x74u, 0x65u, 0x73u,
        0x74u, 0x20u, 0x70u, 0x61u, 0x79u, 0x6cu, 0x6fu, 0x61u,
        0x64u, 0x21u};
    static const uint8_t range_ciphertext[34] = {
        0x0au, 0x36u, 0xe5u, 0x3bu, 0xb6u, 0x80u, 0xa3u, 0x77u,
        0xe8u, 0x25u, 0xb7u, 0xe0u, 0xd4u, 0x90u, 0x58u, 0x1eu,
        0xf7u, 0xb9u, 0xf5u, 0x51u, 0xd0u, 0x0fu, 0x3au, 0x0fu,
        0x4cu, 0x47u, 0x95u, 0xe4u, 0x64u, 0x05u, 0x6fu, 0xd3u,
        0x65u, 0x31u};
    static const uint8_t range_tag[AES_GCM_TAG_SIZE] = {
        0xe7u, 0x69u, 0x54u, 0x9du, 0xbcu, 0xfdu, 0x81u, 0xb8u,
        0x3bu, 0x2fu, 0x30u, 0x1bu, 0xe6u, 0x0bu, 0x47u, 0xeeu};
    uint8_t ciphertext[64];
    uint8_t tag[AES_GCM_TAG_SIZE];
    uint8_t recovered[64];

    KTEST_ASSERT(aes256_gcm_encrypt(zero_key, zero_nonce, sizeof(zero_nonce),
                                    NULL, 0u, zero_plaintext,
                                    sizeof(zero_plaintext), ciphertext, tag));
    KTEST_ASSERT(memcmp(ciphertext, expected_zero_ciphertext,
                        sizeof(expected_zero_ciphertext)) == 0);
    KTEST_ASSERT(memcmp(tag, expected_zero_tag, sizeof(expected_zero_tag)) ==
                 0);
    memset(recovered, 0xAA, sizeof(recovered));
    KTEST_ASSERT(aes256_gcm_decrypt(zero_key, zero_nonce, sizeof(zero_nonce),
                                    NULL, 0u, ciphertext,
                                    sizeof(zero_plaintext), tag, recovered));
    KTEST_ASSERT(memcmp(recovered, zero_plaintext,
                        sizeof(zero_plaintext)) == 0);
    tag[0] ^= 0x01u;
    memset(recovered, 0xAA, sizeof(recovered));
    KTEST_ASSERT(!aes256_gcm_decrypt(zero_key, zero_nonce, sizeof(zero_nonce),
                                     NULL, 0u, ciphertext,
                                     sizeof(zero_plaintext), tag, recovered));
    KTEST_ASSERT(recovered[0] == 0xAAu);

    KTEST_ASSERT(aes256_gcm_encrypt(
        range_key, range_nonce, sizeof(range_nonce), range_aad,
        sizeof(range_aad), range_plaintext, sizeof(range_plaintext),
        ciphertext, tag));
    KTEST_ASSERT(memcmp(ciphertext, range_ciphertext,
                        sizeof(range_ciphertext)) == 0);
    KTEST_ASSERT(memcmp(tag, range_tag, sizeof(range_tag)) == 0);
    KTEST_ASSERT(aes256_gcm_decrypt(
        range_key, range_nonce, sizeof(range_nonce), range_aad,
        sizeof(range_aad), ciphertext, sizeof(range_ciphertext), tag,
        recovered));
    KTEST_ASSERT(memcmp(recovered, range_plaintext,
                        sizeof(range_plaintext)) == 0);

    ciphertext[17] ^= 0x80u;
    KTEST_ASSERT(!aes256_gcm_decrypt(
        range_key, range_nonce, sizeof(range_nonce), range_aad,
        sizeof(range_aad), ciphertext, sizeof(range_ciphertext), tag,
        recovered));
    ciphertext[17] ^= 0x80u;
    KTEST_ASSERT(aes256_tag_equal(tag, tag, sizeof(tag)));
    tag[15] ^= 0x80u;
    KTEST_ASSERT(!aes256_tag_equal(tag, range_tag, sizeof(tag)));
}

void m43_test_roundtrip(void)
{
    struct module_key_store_header header;
    struct module_keyring_stats before;
    struct module_keyring_stats after;
    struct keyseal_envelope_header envelope_header;
    const char *error = NULL;
    size_t store_size = 0u;
    size_t envelope_size = 0u;
    size_t recovered_size = 0u;
    uint32_t generation = 0u;

    m43_aes_gcm_vectors();

    keyseal_test_reset();
    keyseal_test_clear_pcr_digest();
    module_keyring_snapshot(&before);
    KTEST_ASSERT(module_keyring_store_export(m43_store, sizeof(m43_store),
                                             &store_size, &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(store_size > sizeof(header));
    memcpy(&header, m43_store, sizeof(header));
    KTEST_ASSERT(header.magic == MODULE_KEY_STORE_MAGIC);
    KTEST_ASSERT(header.version == MODULE_KEY_STORE_VERSION);
    KTEST_ASSERT(header.record_size ==
                 sizeof(struct module_key_store_record));
    KTEST_ASSERT(header.record_count <= MODULE_KEYRING_CAPACITY);
    KTEST_ASSERT(header.record_count > 0u);
    KTEST_ASSERT(store_size == sizeof(header) +
                                   (size_t)header.record_count *
                                       sizeof(struct module_key_store_record));

    KTEST_ASSERT(keyseal_seal_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, 7u, m43_store,
                                     store_size, m43_envelope,
                                     sizeof(m43_envelope), &envelope_size,
                                     &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(envelope_size ==
                 KEYSEAL_HEADER_SIZE + 32u + store_size + AES_GCM_TAG_SIZE);
    memcpy(&envelope_header, m43_envelope, sizeof(envelope_header));
    KTEST_ASSERT(envelope_header.magic == KEYSEAL_MAGIC);
    KTEST_ASSERT(envelope_header.version == KEYSEAL_VERSION);
    KTEST_ASSERT((envelope_header.flags & KEYSEAL_FLAG_SEALED) != 0u);
    KTEST_ASSERT((envelope_header.flags & KEYSEAL_FLAG_TPM) == 0u);
    KTEST_ASSERT(envelope_header.generation == 7u);
    KTEST_ASSERT(envelope_header.policy == TPM_SEAL_POLICY_PCR7_10);
    KTEST_ASSERT(envelope_header.sealed_size == 32u);
    KTEST_ASSERT(envelope_header.ciphertext_size == store_size);

    /*
     * Simulate the next boot: discard the live keyring, reopen the sealed
     * envelope, and import the recovered store. Every record and tombstone
     * must return without a plaintext file or TPM.
     */
    module_keyring_test_reset();
    memset(m43_recovered, 0, sizeof(m43_recovered));
    KTEST_ASSERT(keyseal_open_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, m43_envelope,
                                     envelope_size, m43_recovered,
                                     sizeof(m43_recovered), &recovered_size,
                                     &generation, &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(recovered_size == store_size);
    KTEST_ASSERT(generation == 7u);
    KTEST_ASSERT(memcmp(m43_recovered, m43_store, store_size) == 0);
    KTEST_ASSERT(module_keyring_store_import(m43_recovered, recovered_size,
                                             &error) == 0);
    KTEST_ASSERT(error == NULL);
    module_keyring_snapshot(&after);
    KTEST_ASSERT(after.trusted == before.trusted);
    KTEST_ASSERT(after.revoked == before.revoked);
    KTEST_ASSERT(after.expired == before.expired);
    KTEST_ASSERT(after.store_loads == 1u);
    size_t roundtrip_plaintext = recovered_size;
    size_t roundtrip_sealed = envelope_size;

    KTEST_ASSERT(keyseal_open_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7, m43_envelope,
                                     envelope_size, m43_recovered,
                                     sizeof(m43_recovered), &recovered_size,
                                     &generation, &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error,
                        "keyseal: envelope policy does not match") == 0);
    KTEST_ASSERT(keyseal_open_buffer(KEYSEAL_BACKEND_TPM,
                                     TPM_SEAL_POLICY_PCR7_10, m43_envelope,
                                     envelope_size, m43_recovered,
                                     sizeof(m43_recovered), &recovered_size,
                                     &generation, &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error,
                        "keyseal: envelope backend does not match") == 0);
    KTEST_ASSERT(keyseal_open_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, m43_envelope,
                                     envelope_size - 1u, m43_recovered,
                                     sizeof(m43_recovered), &recovered_size,
                                     &generation, &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "keyseal: envelope header is invalid") == 0);
    KTEST_ASSERT(keyseal_open_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, m43_envelope,
                                     envelope_size, m43_recovered, 16u,
                                     &recovered_size, &generation,
                                     &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "keyseal: output buffer is too small") == 0);
    KTEST_ASSERT(keyseal_seal_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, 1u,
                                     m43_store, KEYSEAL_PLAINTEXT_MAX + 1u,
                                     m43_envelope, sizeof(m43_envelope),
                                     &envelope_size, &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "keyseal: plaintext is too large") == 0);
    KTEST_ASSERT(keyseal_seal_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, 1u, m43_store,
                                     store_size, m43_envelope, 200u,
                                     &envelope_size, &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "keyseal: output buffer is too small") == 0);
    KTEST_ASSERT(keyseal_seal_buffer((enum keyseal_backend)99,
                                     TPM_SEAL_POLICY_PCR7_10, 1u, m43_store,
                                     store_size, m43_envelope,
                                     sizeof(m43_envelope), &envelope_size,
                                     &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "keyseal: backend is invalid") == 0);

    KTEST_ASSERT(module_keyring_store_export(NULL, sizeof(m43_store), &store_size,
                                             &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "key store buffer is invalid") == 0);
    KTEST_ASSERT(module_keyring_store_import(NULL, sizeof(m43_store),
                                             &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "key store buffer is invalid") == 0);

    pr_info("m43: keyseal roundtrip aes_vectors=2 records=%u trusted=%u revoked=%u expired=%u generation=%u plaintext_bytes=%llu sealed_bytes=%llu tpm=simulated",
            (unsigned int)header.record_count, after.trusted, after.revoked,
            after.expired, (unsigned int)generation,
            (unsigned long long)roundtrip_plaintext,
            (unsigned long long)roundtrip_sealed);
}

void m43_test_policy(void)
{
    enum keyseal_mode mode;
    enum tpm_seal_policy policy;
    bool present;

    KTEST_ASSERT(keyseal_parse_boot(NULL, &mode, &policy, &present) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(keyseal_parse_boot("", &mode, &policy, &present) == 0);
    KTEST_ASSERT(mode == KEYSEAL_MODE_AUTO);
    KTEST_ASSERT(policy == TPM_SEAL_POLICY_PCR7_10);
    KTEST_ASSERT(!present);
    KTEST_ASSERT(keyseal_parse_boot("quiet splash", &mode, &policy,
                                    &present) == 0);
    KTEST_ASSERT(!present);

    KTEST_ASSERT(keyseal_parse_boot("keyseal=off", &mode, &policy,
                                    &present) == 0);
    KTEST_ASSERT(mode == KEYSEAL_MODE_OFF);
    KTEST_ASSERT(present);
    KTEST_ASSERT(keyseal_parse_boot("keyseal=auto", &mode, &policy,
                                    &present) == 0);
    KTEST_ASSERT(mode == KEYSEAL_MODE_AUTO);
    KTEST_ASSERT(keyseal_parse_boot("keyseal=require", &mode, &policy,
                                    &present) == 0);
    KTEST_ASSERT(mode == KEYSEAL_MODE_REQUIRE);

    KTEST_ASSERT(keyseal_parse_boot("keyseal=auto keyseal=require", &mode,
                                    &policy, &present) == 0);
    KTEST_ASSERT(mode == KEYSEAL_MODE_REQUIRE);
    KTEST_ASSERT(keyseal_parse_boot("keyseal=require keyseal=off", &mode,
                                    &policy, &present) == 0);
    KTEST_ASSERT(mode == KEYSEAL_MODE_REQUIRE);

    KTEST_ASSERT(keyseal_parse_boot("keyseal=bad", &mode, &policy,
                                    &present) == -UAPI_EINVAL);
    KTEST_ASSERT(keyseal_parse_boot("keyseal", &mode, &policy, &present) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(keyseal_parse_boot("keysealfoo", &mode, &policy,
                                    &present) == -UAPI_EINVAL);
    KTEST_ASSERT(keyseal_parse_boot("keyseal=", &mode, &policy, &present) ==
                 -UAPI_EINVAL);

    KTEST_ASSERT(keyseal_parse_boot("keyseal-pcr=pcr7", &mode, &policy,
                                    &present) == 0);
    KTEST_ASSERT(policy == TPM_SEAL_POLICY_PCR7);
    KTEST_ASSERT(present);
    KTEST_ASSERT(keyseal_parse_boot("keyseal-pcr=pcr7_10", &mode, &policy,
                                    &present) == 0);
    KTEST_ASSERT(policy == TPM_SEAL_POLICY_PCR7_10);
    KTEST_ASSERT(keyseal_parse_boot(
                     "keyseal-pcr=pcr7 keyseal-pcr=pcr7 keyseal=require",
                     &mode, &policy, &present) == 0);
    KTEST_ASSERT(mode == KEYSEAL_MODE_REQUIRE);
    KTEST_ASSERT(policy == TPM_SEAL_POLICY_PCR7);
    KTEST_ASSERT(keyseal_parse_boot("keyseal-pcr=pcr7 keyseal-pcr=pcr7_10",
                                    &mode, &policy, &present) == -UAPI_EINVAL);
    KTEST_ASSERT(keyseal_parse_boot("keyseal-pcr=pcr0", &mode, &policy,
                                    &present) == -UAPI_EINVAL);
    KTEST_ASSERT(keyseal_parse_boot("keyseal-pcr", &mode, &policy,
                                    &present) == -UAPI_EINVAL);

    KTEST_ASSERT(strcmp(keyseal_mode_name(KEYSEAL_MODE_OFF), "off") == 0);
    KTEST_ASSERT(strcmp(keyseal_mode_name(KEYSEAL_MODE_AUTO), "auto") == 0);
    KTEST_ASSERT(strcmp(keyseal_mode_name(KEYSEAL_MODE_REQUIRE), "require") ==
                 0);
    KTEST_ASSERT(strcmp(keyseal_state_name(KEYSEAL_STATE_DISABLED),
                        "disabled") == 0);
    KTEST_ASSERT(strcmp(keyseal_state_name(KEYSEAL_STATE_ACTIVE), "sealed") ==
                 0);
    KTEST_ASSERT(strcmp(keyseal_state_name(KEYSEAL_STATE_UNSEALED),
                        "unsealed") == 0);
    KTEST_ASSERT(strcmp(keyseal_state_name(KEYSEAL_STATE_DENIED), "denied") ==
                 0);

    KTEST_ASSERT(keyseal_evaluate(KEYSEAL_MODE_OFF, true, true) ==
                 KEYSEAL_STATE_DISABLED);
    KTEST_ASSERT(keyseal_evaluate(KEYSEAL_MODE_AUTO, true, true) ==
                 KEYSEAL_STATE_ACTIVE);
    KTEST_ASSERT(keyseal_evaluate(KEYSEAL_MODE_REQUIRE, true, true) ==
                 KEYSEAL_STATE_ACTIVE);
    KTEST_ASSERT(keyseal_evaluate(KEYSEAL_MODE_AUTO, false, false) ==
                 KEYSEAL_STATE_UNSEALED);
    KTEST_ASSERT(keyseal_evaluate(KEYSEAL_MODE_AUTO, true, false) ==
                 KEYSEAL_STATE_UNSEALED);
    KTEST_ASSERT(keyseal_evaluate(KEYSEAL_MODE_REQUIRE, false, false) ==
                 KEYSEAL_STATE_DENIED);
    KTEST_ASSERT(keyseal_evaluate(KEYSEAL_MODE_REQUIRE, true, false) ==
                 KEYSEAL_STATE_DENIED);

    pr_info("m43: keyseal policy modes=3 policies=2 strictest=require defaults=auto/pcr7_10 matrix=ok");
}

void m43_test_tamper(void)
{
    static const uint8_t mismatch[TPM_PCR_DIGEST_SIZE] = {0x5A};
    struct keyseal_envelope_header header;
    const char *error = NULL;
    size_t envelope_size = 0u;
    size_t sealed_offset;
    size_t ciphertext_offset;
    size_t recovered_size = 0u;
    uint32_t generation = 0u;
    uint64_t failures;
    uint8_t saved;

    keyseal_test_reset();
    keyseal_test_clear_pcr_digest();
    m43_fill_plaintext(128u);
    KTEST_ASSERT(keyseal_seal_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, 9u,
                                     m43_plaintext, 128u, m43_envelope,
                                     sizeof(m43_envelope), &envelope_size,
                                     &error) == 0);
    memcpy(&header, m43_envelope, sizeof(header));
    sealed_offset = KEYSEAL_HEADER_SIZE;
    ciphertext_offset = sealed_offset + header.sealed_size;
    failures = keyseal_get_stats()->open_failures;

    keyseal_test_set_pcr_digest(TPM_SEAL_POLICY_PCR7_10, mismatch);
    memset(m43_recovered, 0xAA, sizeof(m43_recovered));
    KTEST_ASSERT(keyseal_open_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, m43_envelope,
                                     envelope_size, m43_recovered,
                                     sizeof(m43_recovered), &recovered_size,
                                     &generation, &error) == -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "keyseal: policy digest mismatch") == 0);
    for (size_t i = 0; i < sizeof(m43_recovered); i++) {
        KTEST_ASSERT(m43_recovered[i] == 0xAAu);
    }
    keyseal_test_clear_pcr_digest();
    KTEST_ASSERT(keyseal_open_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, m43_envelope,
                                     envelope_size, m43_recovered,
                                     sizeof(m43_recovered), &recovered_size,
                                     &generation, &error) == 0);
    KTEST_ASSERT(memcmp(m43_recovered, m43_plaintext, 128u) == 0);

    saved = m43_envelope[0];
    m43_envelope[0] ^= 0x01u;
    KTEST_ASSERT(keyseal_open_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, m43_envelope,
                                     envelope_size, m43_recovered,
                                     sizeof(m43_recovered), &recovered_size,
                                     &generation, &error) == -UAPI_EINVAL);
    KTEST_ASSERT(strcmp(error, "keyseal: envelope header is invalid") == 0);
    m43_envelope[0] = saved;

    saved = m43_envelope[sealed_offset + 5u];
    m43_envelope[sealed_offset + 5u] ^= 0x01u;
    KTEST_ASSERT(keyseal_open_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, m43_envelope,
                                     envelope_size, m43_recovered,
                                     sizeof(m43_recovered), &recovered_size,
                                     &generation, &error) == -UAPI_EACCES);
    KTEST_ASSERT(strcmp(error,
                        "keyseal: envelope authentication failed") == 0);
    m43_envelope[sealed_offset + 5u] = saved;

    saved = m43_envelope[ciphertext_offset + 3u];
    m43_envelope[ciphertext_offset + 3u] ^= 0x80u;
    KTEST_ASSERT(keyseal_open_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, m43_envelope,
                                     envelope_size, m43_recovered,
                                     sizeof(m43_recovered), &recovered_size,
                                     &generation, &error) == -UAPI_EACCES);
    KTEST_ASSERT(strcmp(error,
                        "keyseal: envelope authentication failed") == 0);
    m43_envelope[ciphertext_offset + 3u] = saved;

    saved = m43_envelope[envelope_size - 1u];
    m43_envelope[envelope_size - 1u] ^= 0x01u;
    KTEST_ASSERT(keyseal_open_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, m43_envelope,
                                     envelope_size, m43_recovered,
                                     sizeof(m43_recovered), &recovered_size,
                                     &generation, &error) == -UAPI_EACCES);
    KTEST_ASSERT(strcmp(error,
                        "keyseal: envelope authentication failed") == 0);
    m43_envelope[envelope_size - 1u] = saved;

    saved = m43_envelope[offsetof(struct keyseal_envelope_header, nonce) +
                         4u];
    m43_envelope[offsetof(struct keyseal_envelope_header, nonce) + 4u] ^= 1u;
    KTEST_ASSERT(keyseal_open_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, m43_envelope,
                                     envelope_size, m43_recovered,
                                     sizeof(m43_recovered), &recovered_size,
                                     &generation, &error) == -UAPI_EACCES);
    KTEST_ASSERT(strcmp(error,
                        "keyseal: envelope authentication failed") == 0);
    m43_envelope[offsetof(struct keyseal_envelope_header, nonce) + 4u] =
        saved;

    saved = m43_envelope[offsetof(struct keyseal_envelope_header,
                                  generation)];
    m43_envelope[offsetof(struct keyseal_envelope_header, generation)] ^= 1u;
    KTEST_ASSERT(keyseal_open_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, m43_envelope,
                                     envelope_size, m43_recovered,
                                     sizeof(m43_recovered), &recovered_size,
                                     &generation, &error) == -UAPI_EACCES);
    KTEST_ASSERT(strcmp(error,
                        "keyseal: envelope authentication failed") == 0);
    m43_envelope[offsetof(struct keyseal_envelope_header, generation)] = saved;

    KTEST_ASSERT(keyseal_open_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, m43_envelope,
                                     envelope_size, m43_recovered,
                                     sizeof(m43_recovered), &recovered_size,
                                     &generation, &error) == 0);
    KTEST_ASSERT(generation == 9u);
    KTEST_ASSERT(keyseal_get_stats()->open_failures >= failures + 6u);
    KTEST_ASSERT(keyseal_get_stats()->denials >= 1u);

    pr_info("m43: keyseal tamper header=rejected sealed=rejected ciphertext=rejected tag=rejected nonce=rejected generation=rejected policy_mismatch=denied");
}

void m43_test_pcr_mismatch(void)
{
    static const uint8_t mismatch[TPM_PCR_DIGEST_SIZE] = {0x5A};
    struct module_keyring_stats before;
    struct module_keyring_stats after;
    const char *error = NULL;
    size_t envelope_size = 0u;
    size_t recovered_size = 0u;
    uint32_t generation = 0u;

    keyseal_test_reset();
    keyseal_test_clear_pcr_digest();
    module_keyring_snapshot(&before);
    m43_fill_plaintext(96u);
    KTEST_ASSERT(keyseal_seal_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, 4u,
                                     m43_plaintext, 96u, m43_envelope,
                                     sizeof(m43_envelope), &envelope_size,
                                     &error) == 0);
    keyseal_test_set_pcr_digest(TPM_SEAL_POLICY_PCR7_10, mismatch);
    memset(m43_recovered, 0xCC, sizeof(m43_recovered));
    KTEST_ASSERT(keyseal_open_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, m43_envelope,
                                     envelope_size, m43_recovered,
                                     sizeof(m43_recovered), &recovered_size,
                                     &generation, &error) == -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "keyseal: policy digest mismatch") == 0);
    KTEST_ASSERT(recovered_size == 0u);
    for (size_t i = 0; i < sizeof(m43_recovered); i++) {
        KTEST_ASSERT(m43_recovered[i] == 0xCCu);
    }
    module_keyring_snapshot(&after);
    KTEST_ASSERT(after.trusted == before.trusted);
    KTEST_ASSERT(after.revoked == before.revoked);
    KTEST_ASSERT(after.expired == before.expired);
    KTEST_ASSERT(after.store_loads == before.store_loads);

    KTEST_ASSERT(keyseal_evaluate(KEYSEAL_MODE_AUTO, true, false) ==
                 KEYSEAL_STATE_UNSEALED);
    KTEST_ASSERT(keyseal_evaluate(KEYSEAL_MODE_REQUIRE, true, false) ==
                 KEYSEAL_STATE_DENIED);
    keyseal_test_clear_pcr_digest();
    KTEST_ASSERT(keyseal_open_buffer(KEYSEAL_BACKEND_TEST,
                                     TPM_SEAL_POLICY_PCR7_10, m43_envelope,
                                     envelope_size, m43_recovered,
                                     sizeof(m43_recovered), &recovered_size,
                                     &generation, &error) == 0);
    KTEST_ASSERT(recovered_size == 96u);
    KTEST_ASSERT(memcmp(m43_recovered, m43_plaintext, 96u) == 0);

    pr_info("m43: keyseal pcr_mismatch denied=1 live_keyring=unchanged auto=unsealed require=denied recovery=ok");
}

void m43_test_require(void)
{
    enum keyseal_mode mode;
    enum tpm_seal_policy policy;
    bool present;
    bool tpm_ready;
    uint64_t audit_start;
    uint64_t state_events;
    uint64_t denied_events;
    struct module_keyring_stats before;
    struct module_keyring_stats after;
    struct keyseal_stats stats;
    const char *error = NULL;
    size_t store_size = 0u;

    KTEST_ASSERT(m43_mount_store());
    keyseal_test_reset();
    keyseal_test_clear_pcr_digest();
    tpm_ready = tpm_get_state() == TPM_STATE_READY;
    module_keyring_snapshot(&before);

    KTEST_ASSERT(module_keyring_store_export(m43_store, sizeof(m43_store),
                                             &store_size, &error) == 0);
    KTEST_ASSERT(m43_write_path(M43_PLAINTEXT_PATH, m43_store, store_size) ==
                 0);
    (void)vfs_unlink(M43_SEALED_PATH, m43_root_cred());

    audit_start = audit_sequence();
    KTEST_ASSERT(keyseal_parse_boot("keyseal=off", &mode, &policy,
                                    &present) == 0);
    KTEST_ASSERT(keyseal_test_apply_paths(M43_SEALED_PATH, M43_PLAINTEXT_PATH,
                                          mode, policy) == 0);
    stats = *keyseal_get_stats();
    KTEST_ASSERT(stats.state == KEYSEAL_STATE_DISABLED);
    KTEST_ASSERT(stats.mode == KEYSEAL_MODE_OFF);
    KTEST_ASSERT(!stats.tpm_backed);
    KTEST_ASSERT(m43_path_exists(M43_PLAINTEXT_PATH));
    KTEST_ASSERT(!m43_path_exists(M43_SEALED_PATH));

    KTEST_ASSERT(keyseal_parse_boot("keyseal=auto", &mode, &policy,
                                    &present) == 0);
    KTEST_ASSERT(keyseal_test_apply_paths(M43_SEALED_PATH, M43_PLAINTEXT_PATH,
                                          mode, policy) == 0);
    stats = *keyseal_get_stats();
    if (tpm_ready) {
        KTEST_ASSERT(stats.state == KEYSEAL_STATE_ACTIVE);
        KTEST_ASSERT(stats.tpm_backed);
        KTEST_ASSERT(stats.seals == 1u);
        KTEST_ASSERT(stats.backend == KEYSEAL_BACKEND_TPM);
        KTEST_ASSERT(!m43_path_exists(M43_PLAINTEXT_PATH));
        KTEST_ASSERT(m43_path_exists(M43_SEALED_PATH));

        KTEST_ASSERT(keyseal_parse_boot("keyseal=require", &mode, &policy,
                                        &present) == 0);
        KTEST_ASSERT(keyseal_test_apply_paths(M43_SEALED_PATH,
                                              M43_PLAINTEXT_PATH, mode,
                                              policy) == 0);
        stats = *keyseal_get_stats();
        KTEST_ASSERT(stats.state == KEYSEAL_STATE_ACTIVE);
        KTEST_ASSERT(stats.unseals >= 1u);
        KTEST_ASSERT(stats.tpm_backed);

        /*
         * A policy change is not silently resealed: the envelope is bound to
         * its PCR selection, so require must deny instead of widening it.
         */
        KTEST_ASSERT(keyseal_parse_boot("keyseal=require keyseal-pcr=pcr7",
                                        &mode, &policy, &present) == 0);
        KTEST_ASSERT(keyseal_test_apply_paths(M43_SEALED_PATH,
                                              M43_PLAINTEXT_PATH, mode,
                                              policy) == -UAPI_EPERM);
        stats = *keyseal_get_stats();
        KTEST_ASSERT(stats.state == KEYSEAL_STATE_DENIED);
        KTEST_ASSERT(stats.denials >= 1u);
    } else {
        KTEST_ASSERT(stats.state == KEYSEAL_STATE_UNSEALED);
        KTEST_ASSERT(!stats.tpm_backed);
        KTEST_ASSERT(stats.fallbacks == 1u);
        KTEST_ASSERT(m43_path_exists(M43_PLAINTEXT_PATH));
        KTEST_ASSERT(!m43_path_exists(M43_SEALED_PATH));

        KTEST_ASSERT(keyseal_parse_boot("keyseal=require", &mode, &policy,
                                        &present) == 0);
        KTEST_ASSERT(keyseal_test_apply_paths(M43_SEALED_PATH,
                                              M43_PLAINTEXT_PATH, mode,
                                              policy) == -UAPI_EPERM);
        stats = *keyseal_get_stats();
        KTEST_ASSERT(stats.state == KEYSEAL_STATE_DENIED);
        KTEST_ASSERT(stats.denials >= 1u);
        KTEST_ASSERT(!stats.tpm_backed);
        KTEST_ASSERT(m43_path_exists(M43_PLAINTEXT_PATH));

        KTEST_ASSERT(vfs_unlink(M43_PLAINTEXT_PATH, m43_root_cred()) == 0);
        KTEST_ASSERT(keyseal_test_apply_paths(M43_SEALED_PATH,
                                              M43_PLAINTEXT_PATH, mode,
                                              policy) == -UAPI_EPERM);
        stats = *keyseal_get_stats();
        KTEST_ASSERT(stats.state == KEYSEAL_STATE_DENIED);
    }
    module_keyring_snapshot(&after);
    KTEST_ASSERT(after.trusted == before.trusted);
    KTEST_ASSERT(after.revoked == before.revoked);
    KTEST_ASSERT(after.expired == before.expired);
    state_events = m43_audit_count(audit_start, AUDIT_TYPE_KEYSEAL_STATE, 0);
    denied_events = m43_audit_count(audit_start, AUDIT_TYPE_KEYSEAL_DENIED,
                                    -UAPI_EPERM);
    if (tpm_ready) {
        KTEST_ASSERT(state_events >= 3u);
        KTEST_ASSERT(denied_events >= 1u);
    } else {
        KTEST_ASSERT(state_events >= 2u);
        KTEST_ASSERT(denied_events >= 2u);
    }

    pr_info("m43: keyseal require tpm=%u auto=%s off=disabled state_events=%llu denied_events=%llu live_keyring=unchanged",
            tpm_ready ? 1u : 0u,
            tpm_ready ? "sealed" : "unsealed",
            (unsigned long long)state_events,
            (unsigned long long)denied_events);
}

void m43_test_syscall_table(void)
{
    const struct syscall_stats *stats = syscall_get_stats();

    KTEST_ASSERT(UAPI_SYSCALL_M43_MAX == 73u);
    KTEST_ASSERT(UAPI_SYSCALL_M42_MAX == 73u);
    KTEST_ASSERT(UAPI_SYSCALL_M44_MAX == 75u);
    KTEST_ASSERT(UAPI_SYSCALL_M47_MAX == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M41_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M24_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M40_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M22_MAX == UAPI_SYS_AUDIT_STREAM);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(module_count() == KERNEL_MODULE_MAX);
    KTEST_ASSERT(KERNEL_MODULE_MAX == 16u);
    KTEST_ASSERT(KEYSEAL_HEADER_SIZE == 80u);
    KTEST_ASSERT(KEYSEAL_NONCE_SIZE == 12u);
    KTEST_ASSERT(KEYSEAL_DATA_KEY_SIZE == 32u);
    KTEST_ASSERT(KEYSEAL_ENVELOPE_MAX ==
                 KEYSEAL_HEADER_SIZE + TPM_SEALED_BLOB_MAX +
                     KEYSEAL_PLAINTEXT_MAX + AES_GCM_TAG_SIZE);
    KTEST_ASSERT(AUDIT_TYPE_KEYSEAL_STATE == 48u);
    KTEST_ASSERT(AUDIT_TYPE_KEYSEAL_DENIED == 49u);
    KTEST_ASSERT(TPM_SEAL_POLICY_PCR7_10 == 1u);
    KTEST_ASSERT(TPM_SEAL_POLICY_PCR7 == 2u);

    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0u);
    }
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SPEC_INFO), "spec_info") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SPEC_CONTROL),
                        "spec_control") == 0);
    KTEST_ASSERT(stats != NULL);

    pr_info("m43: syscall table count=%u abi=%u frozen=%u modules=%u sealing_constants=ok",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX,
            (unsigned int)UAPI_SYSCALL_M41_MAX,
            (unsigned int)module_count());
}
