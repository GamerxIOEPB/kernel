#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/module_keyring.h>
#include <kernel/module_signature.h>
#include <kernel/module_signature_key.h>
#include <kernel/rsa.h>
#include <kernel/sha256.h>
#include <kernel/string.h>

static const uint8_t kmod_signature_magic[8] = {
    'K', 'M', 'O', 'D', 'S', 'I', 'G', '1',
};

static int kmod_signature_error(const char **error, const char *message,
                                int status)
{
    if (error != NULL) {
        *error = message;
    }
    return status;
}

bool kmod_signature_present(const void *data, size_t size)
{
    if (data == NULL || size < KMOD_SIGNATURE_TRAILER_SIZE) {
        return false;
    }
    return memcmp((const uint8_t *)data + size - KMOD_SIGNATURE_TRAILER_SIZE,
                  kmod_signature_magic, sizeof(kmod_signature_magic)) == 0;
}

uint32_t kmod_signature_peek_key_id(const void *data, size_t size)
{
    struct kmod_signature_trailer trailer;

    if (!kmod_signature_present(data, size)) {
        return 0;
    }
    memcpy(&trailer,
           (const uint8_t *)data + size - KMOD_SIGNATURE_TRAILER_SIZE,
           sizeof(trailer));
    return trailer.key_id;
}

int kmod_signature_verify(const void *data, size_t size,
                          struct kmod_signature_info *info,
                          const char **error)
{
    const uint8_t *payload = (const uint8_t *)data;
    struct kmod_signature_trailer trailer;
    struct module_key_material material;
    struct rsa2048_public_key key;
    struct kmod_signature_info local_info;
    uint8_t digest[32];
    int status;

    if (error != NULL) {
        *error = NULL;
    }
    if (data == NULL || size < KMOD_SIGNATURE_TRAILER_SIZE) {
        return kmod_signature_error(error, "module is not signed",
                                    -UAPI_EACCES);
    }
    memcpy(&trailer,
           payload + size - KMOD_SIGNATURE_TRAILER_SIZE,
           sizeof(trailer));
    if (memcmp(trailer.magic, kmod_signature_magic,
               sizeof(kmod_signature_magic)) != 0) {
        return kmod_signature_error(error, "module is not signed",
                                    -UAPI_EACCES);
    }
    if (trailer.version != KMOD_SIGNATURE_VERSION ||
        trailer.algorithm != KMOD_SIGNATURE_ALGORITHM_RSA2048_SHA256 ||
        trailer.reserved != 0 ||
        trailer.signed_size != (uint64_t)(size - KMOD_SIGNATURE_TRAILER_SIZE)) {
        return kmod_signature_error(error,
                                    "module signature header is invalid",
                                    -UAPI_EINVAL);
    }

    sha256_hash(payload, (size_t)trailer.signed_size, digest);
    if (memcmp(digest, trailer.digest, sizeof(digest)) != 0) {
        return kmod_signature_error(error,
                                    "module signature digest mismatch",
                                    -UAPI_EACCES);
    }

    status = module_keyring_acquire(trailer.key_id, &material, error);
    if (status != 0) {
        module_keyring_record_verification(false);
        return status;
    }

    key.modulus = material.modulus;
    key.exponent = 65537u;
    if (!rsa2048_verify_pkcs1_sha256(&key, digest, trailer.signature)) {
        module_keyring_record_verification(false);
        return kmod_signature_error(error,
                                    "module signature verification failed",
                                    -UAPI_EACCES);
    }
    module_keyring_record_verification(true);

    local_info.version = trailer.version;
    local_info.algorithm = trailer.algorithm;
    local_info.key_id = trailer.key_id;
    local_info.signed_size = trailer.signed_size;
    memcpy(local_info.digest, digest, sizeof(local_info.digest));
    if (info != NULL) {
        *info = local_info;
    }
    return 0;
}

const uint8_t *kmod_signature_modulus(size_t *length)
{
    if (length != NULL) {
        *length = sizeof(module_signature_modulus);
    }
    return module_signature_modulus;
}

const uint8_t *kmod_signature_key_fingerprint(size_t *length)
{
    if (length != NULL) {
        *length = sizeof(module_signature_key_fingerprint);
    }
    return module_signature_key_fingerprint;
}

uint32_t kmod_signature_key_id(void)
{
    return MODULE_SIGNATURE_KEY_ID;
}
