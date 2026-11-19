#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/heap.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m25_tests.h>
#include <kernel/module.h>
#include <kernel/module_loader.h>
#include <kernel/module_signature.h>
#include <kernel/rsa.h>
#include <kernel/sha256.h>
#include <kernel/string.h>
#include <kernel/syscall.h>

#define M25_MODULE_PATH "/boot/m12sample.elf"
#define M25_TRAILER_OFFSET(size) ((size) - KMOD_SIGNATURE_TRAILER_SIZE)

static const uint8_t m25_sha256_empty[32] = {
    0xe3, 0xb0, 0xc4, 0x42, 0x98, 0xfc, 0x1c, 0x14, 0x9a, 0xfb, 0xf4, 0xc8,
    0x99, 0x6f, 0xb9, 0x24, 0x27, 0xae, 0x41, 0xe4, 0x64, 0x9b, 0x93, 0x4c,
    0xa4, 0x95, 0x99, 0x1b, 0x78, 0x52, 0xb8, 0x55,
};

static const uint8_t m25_sha256_abc[32] = {
    0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40, 0xde,
    0x5d, 0xae, 0x22, 0x23, 0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17, 0x7a, 0x9c,
    0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad,
};

static const uint8_t m25_sha256_long[32] = {
    0x24, 0x8d, 0x6a, 0x61, 0xd2, 0x06, 0x38, 0xb8, 0xe5, 0xc0, 0x26, 0x93,
    0x0c, 0x3e, 0x60, 0x39, 0xa3, 0x3c, 0xe4, 0x59, 0x64, 0xff, 0x21, 0x67,
    0xf6, 0xec, 0xed, 0xd4, 0x19, 0xdb, 0x06, 0xc1,
};

static const uint8_t m25_sha256_million_a[32] = {
    0xcd, 0xc7, 0x6e, 0x5c, 0x99, 0x14, 0xfb, 0x92, 0x81, 0xa1, 0xc7, 0xe2,
    0x84, 0xd7, 0x3e, 0x67, 0xf1, 0x80, 0x9a, 0x48, 0xa4, 0x97, 0x20, 0x0e,
    0x04, 0x6d, 0x39, 0xcc, 0xc7, 0x11, 0x2c, 0xd0,
};

static const uint8_t m25_key_fingerprint[32] = {
    0xf7, 0x9e, 0x1d, 0x4f, 0x43, 0x8d, 0xe3, 0x64, 0x4c, 0x86, 0x31, 0xc5,
    0x82, 0xb3, 0xb3, 0xae, 0x34, 0x96, 0xf3, 0x09, 0xb1, 0xde, 0x5d, 0xb5,
    0xb4, 0x6e, 0x10, 0x32, 0x57, 0xaa, 0x81, 0xf5,
};

static const uint8_t m25_rsa_kat_digest[32] = {
    0x7d, 0x14, 0x32, 0xc0, 0xe0, 0x26, 0x30, 0xc8, 0x7b, 0x18, 0xf4, 0x29,
    0x40, 0xbf, 0x21, 0x9d, 0xe7, 0x55, 0x0a, 0x1f, 0xa9, 0x4b, 0xfc, 0x33,
    0x4f, 0x0d, 0xb8, 0xc6, 0xd1, 0x24, 0x17, 0x87,
};

static const uint8_t m25_rsa_kat_signature[256] = {
    0x75, 0xda, 0x4f, 0xd6, 0x19, 0xcf, 0xa0, 0x90, 0xb9, 0x38, 0x2c, 0x10,
    0x4f, 0xae, 0x25, 0x79, 0x1e, 0x4d, 0xc9, 0x0f, 0xb7, 0xf6, 0x69, 0x92,
    0x3c, 0x7d, 0xe8, 0x70, 0x12, 0x86, 0x27, 0x3f, 0xfe, 0xc8, 0xd8, 0xcd,
    0x0f, 0x90, 0xdf, 0x15, 0x6d, 0x69, 0x83, 0xd7, 0x06, 0xb0, 0x34, 0x07,
    0xa4, 0x6c, 0x77, 0xcb, 0xdd, 0x21, 0xb6, 0xea, 0xb8, 0xbb, 0x49, 0xa1,
    0xab, 0xee, 0x3d, 0x59, 0xe6, 0x1a, 0x5e, 0x1f, 0x71, 0xe5, 0x78, 0xb0,
    0x78, 0x4a, 0xd9, 0x02, 0xea, 0x5e, 0xd4, 0xa6, 0xa7, 0x4e, 0x8d, 0xcb,
    0x4b, 0x84, 0x4e, 0x9c, 0xc1, 0xec, 0x48, 0xa2, 0x78, 0x37, 0xd1, 0xc0,
    0x19, 0xc8, 0x24, 0x69, 0xf0, 0x53, 0x73, 0x6d, 0xc7, 0xc3, 0x97, 0xbb,
    0x1a, 0x8f, 0x15, 0xe2, 0x79, 0xb2, 0xe1, 0x6a, 0x88, 0xa6, 0x39, 0x4b,
    0xd8, 0x93, 0xb5, 0x70, 0x3f, 0x6d, 0x8f, 0xc2, 0x16, 0x34, 0xc2, 0xbf,
    0x03, 0xa3, 0x2d, 0x07, 0xe0, 0xcb, 0x57, 0x20, 0xee, 0xdb, 0x4c, 0xe0,
    0x9c, 0xbe, 0x10, 0xbc, 0xed, 0x6e, 0x8f, 0xb9, 0x76, 0x70, 0x06, 0x61,
    0xd0, 0xa2, 0xe9, 0x51, 0xee, 0x3f, 0xe6, 0x2e, 0x58, 0x4a, 0xea, 0xfd,
    0x17, 0x81, 0x89, 0x51, 0xf0, 0x2e, 0xc2, 0x30, 0xc6, 0x29, 0x95, 0x4c,
    0x48, 0x9c, 0x53, 0x33, 0xe0, 0xf3, 0xf4, 0xa0, 0xb2, 0x94, 0x83, 0xe8,
    0x60, 0xbb, 0x1e, 0x9c, 0x9c, 0x9c, 0xe6, 0x04, 0x7c, 0x12, 0x07, 0xc3,
    0x0b, 0x2e, 0xac, 0x8e, 0x51, 0x2b, 0x8d, 0x4e, 0x17, 0xca, 0x43, 0x0b,
    0xed, 0xde, 0xa6, 0x61, 0x6c, 0x6b, 0x68, 0x1c, 0xcd, 0x12, 0xca, 0x01,
    0x98, 0x06, 0x4c, 0x38, 0xb9, 0xbe, 0x5d, 0xc5, 0x90, 0x5f, 0x6f, 0xb6,
    0xc9, 0xfc, 0x98, 0x87, 0xa5, 0x09, 0xb7, 0x92, 0xea, 0x0b, 0xce, 0x17,
    0x8c, 0xeb, 0xce, 0x9a,
};

static const char *const m25_module_paths[] = {
    "/boot/m12sample.elf",
    "/boot/m12fault.elf",
    "/boot/m12undef.elf",
    "/boot/m12badver.elf",
    "/boot/m12fail.elf",
};

static uint64_t m25_audit_count(uint64_t since, uint32_t type, int32_t status)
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

static struct kmod_signature_trailer m25_get_trailer(const uint8_t *data,
                                                     size_t size)
{
    struct kmod_signature_trailer trailer;

    memcpy(&trailer, data + M25_TRAILER_OFFSET(size), sizeof(trailer));
    return trailer;
}

static void m25_set_trailer(uint8_t *data, size_t size,
                            const struct kmod_signature_trailer *trailer)
{
    memcpy(data + M25_TRAILER_OFFSET(size), trailer, sizeof(*trailer));
}

void m25_test_sha256(void)
{
    static const uint8_t long_message[] =
        "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    struct sha256_context context;
    uint8_t digest[32];
    uint8_t block[1000];

    sha256_hash("", 0, digest);
    KTEST_ASSERT(memcmp(digest, m25_sha256_empty, sizeof(digest)) == 0);

    sha256_hash("abc", 3, digest);
    KTEST_ASSERT(memcmp(digest, m25_sha256_abc, sizeof(digest)) == 0);

    sha256_hash(long_message, sizeof(long_message) - 1u, digest);
    KTEST_ASSERT(memcmp(digest, m25_sha256_long, sizeof(digest)) == 0);

    sha256_init(&context);
    sha256_update(&context, "a", 1);
    sha256_update(&context, "b", 1);
    sha256_update(&context, "c", 1);
    sha256_final(&context, digest);
    KTEST_ASSERT(memcmp(digest, m25_sha256_abc, sizeof(digest)) == 0);

    memset(block, 'a', sizeof(block));
    sha256_init(&context);
    for (uint32_t i = 0; i < 1000u; i++) {
        sha256_update(&context, block, sizeof(block));
    }
    sha256_final(&context, digest);
    KTEST_ASSERT(memcmp(digest, m25_sha256_million_a, sizeof(digest)) == 0);

    pr_info("m25: SHA-256 vectors verified empty=1 abc=1 long=1 million-a=1 streaming=1");
}

void m25_test_rsa(void)
{
    struct rsa2048_public_key key;
    const uint8_t *modulus;
    const uint8_t *fingerprint;
    const uint8_t *boot_module_fingerprint;
    uint8_t message_digest[32];
    uint8_t computed_fingerprint[32];
    uint8_t mutated_digest[32];
    uint8_t mutated_signature[256];
    uint8_t modulus_signature[256];
    size_t modulus_size = 0;
    size_t fingerprint_size = 0;
    size_t boot_fingerprint_size = 0;

    modulus = kmod_signature_modulus(&modulus_size);
    fingerprint = kmod_signature_key_fingerprint(&fingerprint_size);
    boot_module_fingerprint =
        kmod_signature_key_fingerprint(&boot_fingerprint_size);
    KTEST_ASSERT(modulus != NULL);
    KTEST_ASSERT(modulus_size == 256u);
    KTEST_ASSERT(fingerprint != NULL);
    KTEST_ASSERT(fingerprint_size == 32u);
    KTEST_ASSERT(boot_module_fingerprint == fingerprint);
    KTEST_ASSERT(boot_fingerprint_size == 32u);
    KTEST_ASSERT(kmod_signature_key_id() == 1u);

    sha256_hash(modulus, modulus_size, computed_fingerprint);
    KTEST_ASSERT(memcmp(computed_fingerprint, m25_key_fingerprint,
                        sizeof(computed_fingerprint)) == 0);
    KTEST_ASSERT(memcmp(fingerprint, m25_key_fingerprint,
                        sizeof(m25_key_fingerprint)) == 0);

    key.modulus = modulus;
    key.exponent = 65537u;

    sha256_hash("M25 module signature known-answer test", 38u,
                message_digest);
    KTEST_ASSERT(memcmp(message_digest, m25_rsa_kat_digest,
                        sizeof(message_digest)) == 0);
    KTEST_ASSERT(rsa2048_verify_pkcs1_sha256(&key, message_digest,
                                             m25_rsa_kat_signature));

    memcpy(mutated_digest, message_digest, sizeof(mutated_digest));
    mutated_digest[0] ^= 1u;
    KTEST_ASSERT(!rsa2048_verify_pkcs1_sha256(&key, mutated_digest,
                                              m25_rsa_kat_signature));

    memcpy(mutated_signature, m25_rsa_kat_signature,
           sizeof(mutated_signature));
    mutated_signature[255] ^= 1u;
    KTEST_ASSERT(!rsa2048_verify_pkcs1_sha256(&key, message_digest,
                                              mutated_signature));

    memset(mutated_signature, 0, sizeof(mutated_signature));
    KTEST_ASSERT(!rsa2048_verify_pkcs1_sha256(&key, message_digest,
                                              mutated_signature));

    memcpy(modulus_signature, modulus, sizeof(modulus_signature));
    KTEST_ASSERT(!rsa2048_verify_pkcs1_sha256(&key, message_digest,
                                              modulus_signature));

    pr_info("m25: RSA-2048 PKCS#1 v1.5 SHA-256 known-answer verified key=%u",
            kmod_signature_key_id());
}

void m25_test_module_signature(void)
{
    const struct kernel_module *module = module_find(M25_MODULE_PATH);
    struct kmod_signature_info info;
    struct kmod_signature_trailer trailer;
    const char *error = NULL;
    uint8_t *copy;
    size_t size;
    uint8_t payload_digest[32];
    uint32_t index;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size > KMOD_SIGNATURE_TRAILER_SIZE);
    KTEST_ASSERT(kmod_signature_present(module->data, module->size));
    KTEST_ASSERT(!kmod_signature_present(module->data,
                                         module->size -
                                             KMOD_SIGNATURE_TRAILER_SIZE));

    KTEST_ASSERT(kmod_signature_verify(module->data, module->size, &info,
                                       &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(info.version == KMOD_SIGNATURE_VERSION);
    KTEST_ASSERT(info.algorithm == KMOD_SIGNATURE_ALGORITHM_RSA2048_SHA256);
    KTEST_ASSERT(info.key_id == 1u);
    KTEST_ASSERT(info.signed_size ==
                 module->size - KMOD_SIGNATURE_TRAILER_SIZE);
    sha256_hash(module->data, (size_t)info.signed_size, payload_digest);
    KTEST_ASSERT(memcmp(info.digest, payload_digest,
                        sizeof(payload_digest)) == 0);

    for (index = 0; index < sizeof(m25_module_paths) /
                                   sizeof(m25_module_paths[0]);
         index++) {
        const struct kernel_module *signed_module =
            module_find(m25_module_paths[index]);
        struct kmod_signature_info signed_info;

        KTEST_ASSERT(signed_module != NULL);
        KTEST_ASSERT(kmod_signature_present(signed_module->data,
                                            signed_module->size));
        KTEST_ASSERT(kmod_signature_verify(signed_module->data,
                                           signed_module->size, &signed_info,
                                           &error) == 0);
        KTEST_ASSERT(error == NULL);
        KTEST_ASSERT(signed_info.key_id == 1u);
    }

    copy = heap_alloc(module->size);
    KTEST_ASSERT(copy != NULL);
    memcpy(copy, module->data, module->size);
    size = module->size;

    KTEST_ASSERT(kmod_signature_verify(copy, size, NULL, &error) == 0);
    copy[size - KMOD_SIGNATURE_TRAILER_SIZE - 1u] ^= 1u;
    KTEST_ASSERT(kmod_signature_verify(copy, size, NULL, &error) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signature digest mismatch") == 0);
    copy[size - KMOD_SIGNATURE_TRAILER_SIZE - 1u] ^= 1u;

    trailer = m25_get_trailer(copy, size);
    trailer.digest[0] ^= 1u;
    m25_set_trailer(copy, size, &trailer);
    KTEST_ASSERT(kmod_signature_verify(copy, size, NULL, &error) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signature digest mismatch") == 0);

    trailer = m25_get_trailer(module->data, module->size);
    trailer.signature[255] ^= 1u;
    m25_set_trailer(copy, size, &trailer);
    KTEST_ASSERT(kmod_signature_verify(copy, size, NULL, &error) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signature verification failed") == 0);

    trailer = m25_get_trailer(module->data, module->size);
    trailer.version++;
    m25_set_trailer(copy, size, &trailer);
    KTEST_ASSERT(kmod_signature_verify(copy, size, NULL, &error) ==
                 -UAPI_EINVAL);

    trailer = m25_get_trailer(module->data, module->size);
    trailer.algorithm++;
    m25_set_trailer(copy, size, &trailer);
    KTEST_ASSERT(kmod_signature_verify(copy, size, NULL, &error) ==
                 -UAPI_EINVAL);

    trailer = m25_get_trailer(module->data, module->size);
    trailer.key_id++;
    m25_set_trailer(copy, size, &trailer);
    KTEST_ASSERT(kmod_signature_verify(copy, size, NULL, &error) ==
                 -UAPI_EINVAL);

    trailer = m25_get_trailer(module->data, module->size);
    trailer.reserved = 1u;
    m25_set_trailer(copy, size, &trailer);
    KTEST_ASSERT(kmod_signature_verify(copy, size, NULL, &error) ==
                 -UAPI_EINVAL);

    trailer = m25_get_trailer(module->data, module->size);
    trailer.signed_size--;
    m25_set_trailer(copy, size, &trailer);
    KTEST_ASSERT(kmod_signature_verify(copy, size, NULL, &error) ==
                 -UAPI_EINVAL);

    trailer = m25_get_trailer(module->data, module->size);
    trailer.magic[0] ^= 1u;
    m25_set_trailer(copy, size, &trailer);
    KTEST_ASSERT(kmod_signature_verify(copy, size, NULL, &error) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module is not signed") == 0);

    KTEST_ASSERT(kmod_signature_verify(copy,
                                       size - KMOD_SIGNATURE_TRAILER_SIZE,
                                       NULL, &error) == -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module is not signed") == 0);

    heap_free(copy);
    pr_info("m25: signature trailer verified modules=%u key=1 trailer=%u",
            (unsigned int)(sizeof(m25_module_paths) /
                           sizeof(m25_module_paths[0])),
            (unsigned int)KMOD_SIGNATURE_TRAILER_SIZE);
}

void m25_test_module_enforce(void)
{
    const struct kernel_module *module = module_find(M25_MODULE_PATH);
    const struct kmod_stats *stats = kmod_get_stats();
    struct kmod_signature_trailer trailer;
    const char *error = NULL;
    uint8_t *copy;
    uint64_t audit_before;
    uint64_t verified_before;
    uint64_t failures_before;
    uint32_t loaded_before;
    size_t size;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size > KMOD_SIGNATURE_TRAILER_SIZE);
    loaded_before = kmod_loaded_count();
    verified_before = stats->signatures_verified;
    failures_before = stats->signature_failures;
    audit_before = audit_sequence();

    KTEST_ASSERT(kmod_load_selftest_verified(M25_MODULE_PATH, module->data,
                                             module->size, &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(kmod_is_loaded("m12sample"));
    KTEST_ASSERT(kmod_unload("m12sample") == 0);
    KTEST_ASSERT(kmod_loaded_count() == loaded_before);

    KTEST_ASSERT(kmod_load_boot_selftest(M25_MODULE_PATH, &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(kmod_is_loaded("m12sample"));
    KTEST_ASSERT(kmod_unload("m12sample") == 0);
    KTEST_ASSERT(kmod_loaded_count() == loaded_before);

    error = NULL;
    KTEST_ASSERT(kmod_load_selftest_verified(
                     "unsigned", module->data,
                     module->size - KMOD_SIGNATURE_TRAILER_SIZE,
                     &error) == -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module is not signed") == 0);
    KTEST_ASSERT(kmod_loaded_count() == loaded_before);

    copy = heap_alloc(module->size);
    KTEST_ASSERT(copy != NULL);
    memcpy(copy, module->data, module->size);
    size = module->size;
    copy[64] ^= 1u;
    error = NULL;
    KTEST_ASSERT(kmod_load_selftest_verified("tampered", copy, size,
                                             &error) == -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(kmod_loaded_count() == loaded_before);

    memcpy(copy, module->data, module->size);
    trailer = m25_get_trailer(copy, size);
    trailer.version++;
    m25_set_trailer(copy, size, &trailer);
    error = NULL;
    KTEST_ASSERT(kmod_load_selftest_verified("malformed", copy, size,
                                             &error) == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(kmod_loaded_count() == loaded_before);

    memcpy(copy, module->data, module->size);
    trailer = m25_get_trailer(copy, size);
    trailer.signature[255] ^= 1u;
    m25_set_trailer(copy, size, &trailer);
    error = NULL;
    KTEST_ASSERT(kmod_load_selftest_verified("bad-signature", copy, size,
                                             &error) == -UAPI_EACCES);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "module signature verification failed") == 0);
    KTEST_ASSERT(kmod_loaded_count() == loaded_before);

    KTEST_ASSERT(stats->signatures_verified == verified_before + 2u);
    KTEST_ASSERT(stats->signature_failures == failures_before + 4u);
    KTEST_ASSERT(m25_audit_count(audit_before, AUDIT_TYPE_MODULE_SIGNATURE,
                                 -UAPI_EACCES) >= 3u);
    KTEST_ASSERT(m25_audit_count(audit_before, AUDIT_TYPE_MODULE_SIGNATURE,
                                 -UAPI_EINVAL) >= 1u);

    heap_free(copy);
    pr_info("m25: signature enforcement verified unsigned=denied tampered=denied malformed=denied verified=%llu rejected=%llu",
            (unsigned long long)stats->signatures_verified,
            (unsigned long long)stats->signature_failures);
}

void m25_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M42_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M25_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M24_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(KMOD_SIGNATURE_TRAILER_SIZE == 320u);
    KTEST_ASSERT(KMOD_SIGNATURE_VERSION == 1u);
    KTEST_ASSERT(KMOD_SIGNATURE_ALGORITHM_RSA2048_SHA256 == 1u);
    KTEST_ASSERT(kmod_signature_key_id() == 1u);

    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0);
    }
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_AUDIT_STREAM),
                        "audit_stream") == 0);

    pr_info("m25: syscall table unchanged count=%u abi=%u signatures=mandatory",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX);
}
