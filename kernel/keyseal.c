#include <kernel/aes_gcm.h>
#include <kernel/audit.h>
#include <kernel/config.h>
#include <kernel/heap.h>
#include <kernel/keyseal.h>
#include <kernel/log.h>
#include <kernel/module_keyring.h>
#include <kernel/printf.h>
#include <kernel/sha256.h>
#include <kernel/string.h>
#include <kernel/timer.h>
#include <kernel/vfs.h>

#include <uapi/syscall.h>

#include <stddef.h>

_Static_assert(sizeof(struct keyseal_envelope_header) == KEYSEAL_HEADER_SIZE,
               "keyseal envelope header layout changed");
_Static_assert(KEYSEAL_ENVELOPE_MAX >=
                   KEYSEAL_HEADER_SIZE + TPM_SEALED_BLOB_MAX +
                       KEYSEAL_PLAINTEXT_MAX + AES_GCM_TAG_SIZE,
               "keyseal envelope bound is too small");

#define KEYSEAL_TEST_POLICY_LABEL "keyseal-test-policy"
#define KEYSEAL_TEST_WRAP_LABEL "keyseal-test-wrap"
#define KEYSEAL_TEST_SEALED_SIZE AES256_KEY_SIZE

static const struct vfs_cred keyseal_root_cred = {0u, 0u};
static struct keyseal_stats statistics;
static char active_sealed_path[KEYSEAL_PATH_MAX];
static char active_plaintext_path[KEYSEAL_PATH_MAX];
static bool active_paths_valid;
static enum keyseal_mode active_mode;
static enum tpm_seal_policy active_policy;
static uint32_t active_generation;

#if CONFIG_SELFTEST
static uint8_t test_pcr_digest[3][TPM_PCR_DIGEST_SIZE];
static bool test_pcr_digest_set[3];
static uint64_t test_random_counter;
#endif

static int keyseal_error(const char **error, const char *message)
{
    if (error != NULL) {
        *error = message;
    }
    return -UAPI_EINVAL;
}

static int keyseal_error_status(const char **error, const char *message,
                                int status)
{
    if (error != NULL) {
        *error = message;
    }
    return status;
}

#if CONFIG_SELFTEST
static void keyseal_write_be32(uint8_t *buffer, uint32_t value)
{
    buffer[0] = (uint8_t)(value >> 24);
    buffer[1] = (uint8_t)(value >> 16);
    buffer[2] = (uint8_t)(value >> 8);
    buffer[3] = (uint8_t)value;
}

static void keyseal_write_be64(uint8_t *buffer, uint64_t value)
{
    for (uint32_t i = 0; i < 8u; i++) {
        buffer[i] = (uint8_t)(value >> (56u - i * 8u));
    }
}
#endif

static bool keyseal_policy_valid(enum tpm_seal_policy policy)
{
    return policy == TPM_SEAL_POLICY_PCR7_10 || policy == TPM_SEAL_POLICY_PCR7;
}

static bool keyseal_mode_valid(enum keyseal_mode mode)
{
    return mode == KEYSEAL_MODE_OFF || mode == KEYSEAL_MODE_AUTO ||
           mode == KEYSEAL_MODE_REQUIRE;
}

#if CONFIG_SELFTEST
static int keyseal_test_random(uint8_t *buffer, size_t size)
{
    uint64_t seed = clock_monotonic_ns() ^ (++test_random_counter << 32);
    uint8_t block[SHA256_DIGEST_SIZE];
    uint8_t input[16];
    size_t offset = 0u;

    keyseal_write_be64(input, seed);
    while (offset < size) {
        size_t chunk = size - offset;

        keyseal_write_be64(input + 8, (uint64_t)offset);
        sha256_hash(input, sizeof(input), block);
        if (chunk > sizeof(block)) {
            chunk = sizeof(block);
        }
        memcpy(buffer + offset, block, chunk);
        offset += chunk;
    }
    return 0;
}

static void keyseal_test_digest(enum tpm_seal_policy policy,
                                uint8_t digest[TPM_PCR_DIGEST_SIZE])
{
    uint8_t input[sizeof(KEYSEAL_TEST_POLICY_LABEL) + 1u];

    if (keyseal_policy_valid(policy) && test_pcr_digest_set[policy]) {
        memcpy(digest, test_pcr_digest[policy], TPM_PCR_DIGEST_SIZE);
        return;
    }
    memcpy(input, KEYSEAL_TEST_POLICY_LABEL, sizeof(KEYSEAL_TEST_POLICY_LABEL));
    input[sizeof(KEYSEAL_TEST_POLICY_LABEL)] = (uint8_t)policy;
    sha256_hash(input, sizeof(input), digest);
}
#endif

static int keyseal_random(enum keyseal_backend backend, uint8_t *buffer,
                          size_t size, const char **error)
{
    if (backend == KEYSEAL_BACKEND_TPM) {
        int status = tpm_random_bytes(buffer, size);

        if (status != 0) {
            return keyseal_error_status(error, "keyseal: random source failed",
                                        status);
        }
        return 0;
    }
#if CONFIG_SELFTEST
    if (backend == KEYSEAL_BACKEND_TEST) {
        (void)keyseal_test_random(buffer, size);
        return 0;
    }
#endif
    return keyseal_error(error, "keyseal: backend is unavailable");
}

static int keyseal_policy_digest(enum keyseal_backend backend,
                                 enum tpm_seal_policy policy,
                                 uint8_t digest[TPM_PCR_DIGEST_SIZE],
                                 const char **error)
{
    if (!keyseal_policy_valid(policy)) {
        return keyseal_error(error, "keyseal: sealing policy is invalid");
    }
    if (backend == KEYSEAL_BACKEND_TPM) {
        int status = tpm_pcr_policy_digest(policy, digest);

        if (status != 0) {
            return keyseal_error_status(
                error, "keyseal: policy digest is unavailable", status);
        }
        return 0;
    }
#if CONFIG_SELFTEST
    if (backend == KEYSEAL_BACKEND_TEST) {
        keyseal_test_digest(policy, digest);
        return 0;
    }
#endif
    return keyseal_error(error, "keyseal: backend is unavailable");
}

static int keyseal_seal_key(enum keyseal_backend backend,
                            enum tpm_seal_policy policy, uint32_t generation,
                            const uint8_t data_key[AES256_KEY_SIZE],
                            uint8_t policy_digest[TPM_PCR_DIGEST_SIZE],
                            uint8_t *blob, size_t blob_capacity,
                            size_t *blob_size, const char **error)
{
    (void)generation;
    if (backend == KEYSEAL_BACKEND_TPM) {
        int status = tpm_seal_data(policy, data_key, AES256_KEY_SIZE,
                                   policy_digest, blob, blob_capacity,
                                   blob_size);

        if (status != 0) {
            return keyseal_error_status(error, "keyseal: TPM seal failed",
                                        status);
        }
        return 0;
    }
#if CONFIG_SELFTEST
    if (backend == KEYSEAL_BACKEND_TEST) {
        uint8_t input[sizeof(KEYSEAL_TEST_WRAP_LABEL) + 8u +
                      TPM_PCR_DIGEST_SIZE];
        uint8_t mask[SHA256_DIGEST_SIZE];

        if (blob_capacity < KEYSEAL_TEST_SEALED_SIZE) {
            return keyseal_error(error, "keyseal: output buffer is too small");
        }
        keyseal_test_digest(policy, policy_digest);
        memcpy(input, KEYSEAL_TEST_WRAP_LABEL, sizeof(KEYSEAL_TEST_WRAP_LABEL));
        keyseal_write_be32(input + sizeof(KEYSEAL_TEST_WRAP_LABEL), generation);
        keyseal_write_be32(input + sizeof(KEYSEAL_TEST_WRAP_LABEL) + 4u,
                           (uint32_t)policy);
        memcpy(input + sizeof(KEYSEAL_TEST_WRAP_LABEL) + 8u, policy_digest,
               TPM_PCR_DIGEST_SIZE);
        sha256_hash(input, sizeof(input), mask);
        for (uint32_t i = 0; i < AES256_KEY_SIZE; i++) {
            blob[i] = data_key[i] ^ mask[i];
        }
        *blob_size = KEYSEAL_TEST_SEALED_SIZE;
        return 0;
    }
#endif
    return keyseal_error(error, "keyseal: backend is unavailable");
}

static int keyseal_unseal_key(enum keyseal_backend backend,
                              enum tpm_seal_policy policy, uint32_t generation,
                              const uint8_t policy_digest[TPM_PCR_DIGEST_SIZE],
                              const uint8_t *blob, size_t blob_size,
                              uint8_t data_key[AES256_KEY_SIZE],
                              const char **error)
{
    (void)generation;
    if (backend == KEYSEAL_BACKEND_TPM) {
        size_t data_size = 0u;
        int status;

        status = tpm_unseal_data(policy, policy_digest, blob, blob_size,
                                 data_key, AES256_KEY_SIZE, &data_size);
        if (status != 0) {
            return keyseal_error_status(error, "keyseal: TPM unseal failed",
                                        status);
        }
        if (data_size != AES256_KEY_SIZE) {
            return keyseal_error(error, "keyseal: sealed key is invalid");
        }
        return 0;
    }
#if CONFIG_SELFTEST
    if (backend == KEYSEAL_BACKEND_TEST) {
        uint8_t input[sizeof(KEYSEAL_TEST_WRAP_LABEL) + 8u +
                      TPM_PCR_DIGEST_SIZE];
        uint8_t mask[SHA256_DIGEST_SIZE];

        if (blob_size != KEYSEAL_TEST_SEALED_SIZE) {
            return keyseal_error(error, "keyseal: sealed key is invalid");
        }
        memcpy(input, KEYSEAL_TEST_WRAP_LABEL, sizeof(KEYSEAL_TEST_WRAP_LABEL));
        keyseal_write_be32(input + sizeof(KEYSEAL_TEST_WRAP_LABEL), generation);
        keyseal_write_be32(input + sizeof(KEYSEAL_TEST_WRAP_LABEL) + 4u,
                           (uint32_t)policy);
        memcpy(input + sizeof(KEYSEAL_TEST_WRAP_LABEL) + 8u, policy_digest,
               TPM_PCR_DIGEST_SIZE);
        sha256_hash(input, sizeof(input), mask);
        for (uint32_t i = 0; i < AES256_KEY_SIZE; i++) {
            data_key[i] = blob[i] ^ mask[i];
        }
        return 0;
    }
#endif
    return keyseal_error(error, "keyseal: backend is unavailable");
}

static bool keyseal_header_decode(const uint8_t *envelope, size_t envelope_size,
                                  struct keyseal_envelope_header *header)
{
    if (envelope_size < KEYSEAL_HEADER_SIZE) {
        return false;
    }
    memcpy(header, envelope, sizeof(*header));
    if (header->magic != KEYSEAL_MAGIC ||
        header->version != KEYSEAL_VERSION ||
        (header->flags &
         (uint16_t)~(KEYSEAL_FLAG_TPM | KEYSEAL_FLAG_SEALED)) != 0u ||
        (header->flags & KEYSEAL_FLAG_SEALED) == 0u ||
        !keyseal_policy_valid((enum tpm_seal_policy)header->policy) ||
        header->sealed_size == 0u ||
        header->sealed_size > TPM_SEALED_BLOB_MAX ||
        header->ciphertext_size == 0u ||
        header->ciphertext_size > KEYSEAL_PLAINTEXT_MAX) {
        return false;
    }
    for (uint32_t i = 0; i < sizeof(header->reserved); i++) {
        if (header->reserved[i] != 0u) {
            return false;
        }
    }
    return KEYSEAL_HEADER_SIZE + (size_t)header->sealed_size +
               (size_t)header->ciphertext_size + AES_GCM_TAG_SIZE ==
           envelope_size;
}

int keyseal_seal_buffer(enum keyseal_backend backend,
                        enum tpm_seal_policy policy, uint32_t generation,
                        const uint8_t *plaintext, size_t plaintext_size,
                        uint8_t *envelope, size_t envelope_capacity,
                        size_t *envelope_size, const char **error)
{
    struct keyseal_envelope_header header;
    uint8_t data_key[AES256_KEY_SIZE];
    uint8_t policy_digest[TPM_PCR_DIGEST_SIZE];
    size_t sealed_size = 0u;
    size_t total;
    int status;

    if (error != NULL) {
        *error = NULL;
    }
    if (envelope_size != NULL) {
        *envelope_size = 0u;
    }
    if (plaintext == NULL || plaintext_size == 0u || envelope == NULL ||
        envelope_size == NULL) {
        statistics.seal_failures++;
        return keyseal_error(error, "keyseal: seal arguments are invalid");
    }
    if (plaintext_size > KEYSEAL_PLAINTEXT_MAX) {
        statistics.seal_failures++;
        return keyseal_error(error, "keyseal: plaintext is too large");
    }
    if (backend != KEYSEAL_BACKEND_TPM && backend != KEYSEAL_BACKEND_TEST) {
        statistics.seal_failures++;
        return keyseal_error(error, "keyseal: backend is invalid");
    }
#if !CONFIG_SELFTEST
    if (backend == KEYSEAL_BACKEND_TEST) {
        statistics.seal_failures++;
        return keyseal_error(error, "keyseal: backend is unavailable");
    }
#endif
    if (!keyseal_policy_valid(policy)) {
        statistics.seal_failures++;
        return keyseal_error(error, "keyseal: sealing policy is invalid");
    }

    status = keyseal_random(backend, data_key, sizeof(data_key), error);
    if (status != 0) {
        statistics.seal_failures++;
        return status;
    }
    status = keyseal_seal_key(backend, policy, generation, data_key,
                              policy_digest, envelope + KEYSEAL_HEADER_SIZE,
                              envelope_capacity > KEYSEAL_HEADER_SIZE
                                  ? envelope_capacity - KEYSEAL_HEADER_SIZE
                                  : 0u,
                              &sealed_size, error);
    if (status != 0) {
        statistics.seal_failures++;
        return status;
    }
    total = KEYSEAL_HEADER_SIZE + sealed_size + plaintext_size +
            AES_GCM_TAG_SIZE;
    if (total > envelope_capacity) {
        statistics.seal_failures++;
        return keyseal_error(error, "keyseal: output buffer is too small");
    }

    memset(&header, 0, sizeof(header));
    header.magic = KEYSEAL_MAGIC;
    header.version = KEYSEAL_VERSION;
    header.flags = KEYSEAL_FLAG_SEALED;
    if (backend == KEYSEAL_BACKEND_TPM) {
        header.flags |= KEYSEAL_FLAG_TPM;
    }
    header.generation = generation;
    header.policy = (uint32_t)policy;
    header.sealed_size = (uint32_t)sealed_size;
    header.ciphertext_size = (uint32_t)plaintext_size;
    memcpy(header.policy_digest, policy_digest, sizeof(policy_digest));
    status = keyseal_random(backend, header.nonce, sizeof(header.nonce),
                            error);
    if (status != 0) {
        statistics.seal_failures++;
        return status;
    }
    memcpy(envelope, &header, sizeof(header));
    if (!aes256_gcm_encrypt(data_key, header.nonce, sizeof(header.nonce),
                            envelope, KEYSEAL_HEADER_SIZE + sealed_size,
                            plaintext, plaintext_size,
                            envelope + KEYSEAL_HEADER_SIZE + sealed_size,
                            envelope + total - AES_GCM_TAG_SIZE)) {
        statistics.seal_failures++;
        return keyseal_error(error, "keyseal: encryption failed");
    }
    *envelope_size = total;
    statistics.seals++;
    statistics.sealed_bytes = (uint32_t)total;
    statistics.plaintext_bytes = (uint32_t)plaintext_size;
    statistics.generation = generation;
    statistics.policy = (uint32_t)policy;
    statistics.backend = (uint32_t)backend;
    statistics.tpm_backed = backend == KEYSEAL_BACKEND_TPM;
    return 0;
}

int keyseal_open_buffer(enum keyseal_backend backend,
                        enum tpm_seal_policy policy, const uint8_t *envelope,
                        size_t envelope_size, uint8_t *plaintext,
                        size_t plaintext_capacity, size_t *plaintext_size,
                        uint32_t *generation, const char **error)
{
    struct keyseal_envelope_header header;
    uint8_t data_key[AES256_KEY_SIZE];
    uint8_t policy_digest[TPM_PCR_DIGEST_SIZE];
    const uint8_t *sealed_blob;
    const uint8_t *ciphertext;
    const uint8_t *tag;
    int status;

    if (error != NULL) {
        *error = NULL;
    }
    if (plaintext_size != NULL) {
        *plaintext_size = 0u;
    }
    if (envelope == NULL || plaintext == NULL || plaintext_size == NULL ||
        generation == NULL) {
        statistics.open_failures++;
        return keyseal_error(error, "keyseal: open arguments are invalid");
    }
    if (backend != KEYSEAL_BACKEND_TPM && backend != KEYSEAL_BACKEND_TEST) {
        statistics.open_failures++;
        return keyseal_error(error, "keyseal: backend is invalid");
    }
#if !CONFIG_SELFTEST
    if (backend == KEYSEAL_BACKEND_TEST) {
        statistics.open_failures++;
        return keyseal_error(error, "keyseal: backend is unavailable");
    }
#endif
    if (!keyseal_policy_valid(policy)) {
        statistics.open_failures++;
        return keyseal_error(error, "keyseal: sealing policy is invalid");
    }
    if (!keyseal_header_decode(envelope, envelope_size, &header)) {
        statistics.open_failures++;
        return keyseal_error(error, "keyseal: envelope header is invalid");
    }
    if (backend == KEYSEAL_BACKEND_TPM &&
        (header.flags & KEYSEAL_FLAG_TPM) == 0u) {
        statistics.open_failures++;
        return keyseal_error(error, "keyseal: envelope backend does not match");
    }
    if (backend == KEYSEAL_BACKEND_TEST &&
        (header.flags & KEYSEAL_FLAG_TPM) != 0u) {
        statistics.open_failures++;
        return keyseal_error(error, "keyseal: envelope backend does not match");
    }
    if (header.policy != (uint32_t)policy) {
        statistics.open_failures++;
        return keyseal_error(error, "keyseal: envelope policy does not match");
    }
    if (header.ciphertext_size > plaintext_capacity) {
        statistics.open_failures++;
        return keyseal_error(error, "keyseal: output buffer is too small");
    }

    sealed_blob = envelope + KEYSEAL_HEADER_SIZE;
    ciphertext = sealed_blob + header.sealed_size;
    tag = ciphertext + header.ciphertext_size;
    status = keyseal_policy_digest(backend, policy, policy_digest, error);
    if (status != 0) {
        statistics.open_failures++;
        return status;
    }
    if (memcmp(policy_digest, header.policy_digest, TPM_PCR_DIGEST_SIZE) !=
        0) {
        statistics.open_failures++;
        statistics.denials++;
        return keyseal_error_status(error,
                                    "keyseal: policy digest mismatch",
                                    -UAPI_EACCES);
    }
    status = keyseal_unseal_key(backend, policy, header.generation,
                                header.policy_digest, sealed_blob,
                                header.sealed_size, data_key, error);
    if (status != 0) {
        statistics.open_failures++;
        return status;
    }
    if (!aes256_gcm_decrypt(data_key, header.nonce, sizeof(header.nonce),
                            envelope,
                            KEYSEAL_HEADER_SIZE + header.sealed_size,
                            ciphertext, header.ciphertext_size, tag,
                            plaintext)) {
        statistics.open_failures++;
        return keyseal_error_status(error,
                                    "keyseal: envelope authentication failed",
                                    -UAPI_EACCES);
    }
    *plaintext_size = header.ciphertext_size;
    *generation = header.generation;
    statistics.unseals++;
    statistics.plaintext_bytes = header.ciphertext_size;
    statistics.sealed_bytes = (uint32_t)envelope_size;
    statistics.generation = header.generation;
    statistics.policy = header.policy;
    statistics.backend = (uint32_t)backend;
    statistics.tpm_backed = backend == KEYSEAL_BACKEND_TPM;
    return 0;
}

static int keyseal_read_file(const char *path, uint8_t **buffer, size_t *size,
                             const char **error)
{
    struct vfs_file *file = NULL;
    uint8_t *image;
    uint64_t file_size;
    int status;

    *buffer = NULL;
    *size = 0u;
    status = vfs_open(path, UAPI_O_RDONLY, 0u, keyseal_root_cred, &file);
    if (status != 0) {
        return status;
    }
    file_size = vfs_file_size(file);
    if (file_size < KEYSEAL_HEADER_SIZE ||
        file_size > KEYSEAL_ENVELOPE_MAX) {
        vfs_file_put(file);
        statistics.envelope_reads++;
        return keyseal_error(error, "keyseal: envelope size is invalid");
    }
    image = heap_alloc((size_t)file_size);
    if (image == NULL) {
        vfs_file_put(file);
        return keyseal_error_status(error, "keyseal: allocation failed",
                                    -UAPI_ENOMEM);
    }
    if (vfs_read(file, 0, image, (size_t)file_size) != (long)file_size) {
        heap_free(image);
        vfs_file_put(file);
        statistics.envelope_reads++;
        return keyseal_error(error, "keyseal: envelope read failed");
    }
    vfs_file_put(file);
    statistics.envelope_reads++;
    *buffer = image;
    *size = (size_t)file_size;
    return 0;
}

static int keyseal_write_file(const char *path, const uint8_t *image,
                              size_t size, const char **error)
{
    struct vfs_file *file = NULL;
    char temporary[KEYSEAL_PATH_MAX];
    size_t length = strlen(path);
    int status;

    if (length == 0u || length + 5u >= sizeof(temporary)) {
        return keyseal_error_status(error, "keyseal: envelope path is invalid",
                                    -UAPI_ENAMETOOLONG);
    }
    memcpy(temporary, path, length);
    memcpy(temporary + length, ".tmp", 5u);

    status = vfs_open(temporary,
                      UAPI_O_CREAT | UAPI_O_TRUNC | UAPI_O_WRONLY, 0600u,
                      keyseal_root_cred, &file);
    if (status != 0) {
        return keyseal_error_status(error, "keyseal: envelope open failed",
                                    status);
    }
    if (vfs_write(file, 0, image, size) != (long)size) {
        vfs_file_put(file);
        (void)vfs_unlink(temporary, keyseal_root_cred);
        return keyseal_error_status(error, "keyseal: envelope write failed",
                                    -UAPI_EIO);
    }
    status = vfs_fsync(file);
    vfs_file_put(file);
    if (status != 0) {
        (void)vfs_unlink(temporary, keyseal_root_cred);
        return keyseal_error_status(error, "keyseal: envelope fsync failed",
                                    status);
    }
    status = vfs_rename(temporary, path, keyseal_root_cred);
    if (status == -UAPI_EEXIST) {
        status = vfs_unlink(path, keyseal_root_cred);
        if (status == 0) {
            status = vfs_rename(temporary, path, keyseal_root_cred);
        }
    }
    if (status != 0) {
        (void)vfs_unlink(temporary, keyseal_root_cred);
        return keyseal_error_status(error, "keyseal: envelope rename failed",
                                    status);
    }
    statistics.envelope_writes++;
    return 0;
}

static void keyseal_remove_plaintext(const char *path)
{
    if (path != NULL && vfs_unlink(path, keyseal_root_cred) == 0) {
        pr_info("keyseal: removed plaintext key store %s", path);
    }
}

static int keyseal_load_plaintext(const char *path, const char **error)
{
    int status = module_keyring_store_load(path, error);

    if (status == 0) {
        return 0;
    }
    if (status == -UAPI_ENOENT) {
        return 0;
    }
    statistics.open_failures++;
    return status;
}

static int keyseal_set_active_paths(enum keyseal_mode mode,
                                    enum tpm_seal_policy policy,
                                    const char *sealed_path,
                                    const char *plaintext_path)
{
    size_t sealed_length;
    size_t plaintext_length;

    if (sealed_path == NULL || plaintext_path == NULL) {
        return -UAPI_EINVAL;
    }
    sealed_length = strlen(sealed_path);
    plaintext_length = strlen(plaintext_path);
    if (sealed_length == 0u ||
        sealed_length >= sizeof(active_sealed_path) ||
        plaintext_length == 0u ||
        plaintext_length >= sizeof(active_plaintext_path)) {
        return -UAPI_ENAMETOOLONG;
    }
    memcpy(active_sealed_path, sealed_path, sealed_length + 1u);
    memcpy(active_plaintext_path, plaintext_path, plaintext_length + 1u);
    active_mode = mode;
    active_policy = policy;
    active_generation = 0u;
    active_paths_valid = true;
    return 0;
}

static int keyseal_apply_paths(enum keyseal_mode mode,
                               enum tpm_seal_policy policy,
                               const char *sealed_path,
                               const char *plaintext_path)
{
    const char *error = NULL;
    uint8_t *envelope = NULL;
    size_t envelope_size = 0u;
    bool tpm_ready;
    bool sealed_present = false;
    int status;

    statistics.mode = (uint32_t)mode;
    statistics.policy = (uint32_t)policy;
    statistics.backend = 0u;
    statistics.tpm_backed = false;
    statistics.envelope_digest_valid = false;
    memset(statistics.envelope_digest, 0, sizeof(statistics.envelope_digest));
    if (!keyseal_mode_valid(mode) || !keyseal_policy_valid(policy) ||
        sealed_path == NULL || plaintext_path == NULL) {
        statistics.state = (uint32_t)KEYSEAL_STATE_ERROR;
        (void)audit_emit(AUDIT_TYPE_KEYSEAL_STATE, -UAPI_EINVAL,
                         (uint64_t)mode, (uint64_t)policy);
        return -UAPI_EINVAL;
    }
    status = keyseal_set_active_paths(mode, policy, sealed_path,
                                      plaintext_path);
    if (status != 0) {
        statistics.state = (uint32_t)KEYSEAL_STATE_ERROR;
        (void)audit_emit(AUDIT_TYPE_KEYSEAL_STATE, status, (uint64_t)mode,
                         (uint64_t)policy);
        return status;
    }
    if (mode == KEYSEAL_MODE_OFF) {
        statistics.state = (uint32_t)KEYSEAL_STATE_DISABLED;
        (void)audit_emit(AUDIT_TYPE_KEYSEAL_STATE, 0, (uint64_t)mode,
                         (uint64_t)policy);
        return 0;
    }

    tpm_ready = tpm_get_state() == TPM_STATE_READY;
    if (tpm_ready) {
        status = keyseal_read_file(sealed_path, &envelope, &envelope_size,
                                   &error);
        if (status == 0) {
            uint8_t *plaintext = NULL;
            size_t plaintext_size = 0u;
            uint32_t generation = 0u;

            sealed_present = true;
            plaintext = heap_alloc(KEYSEAL_PLAINTEXT_MAX);
            if (plaintext == NULL) {
                status = -UAPI_ENOMEM;
            } else {
                status = keyseal_open_buffer(
                    KEYSEAL_BACKEND_TPM, policy, envelope, envelope_size,
                    plaintext, KEYSEAL_PLAINTEXT_MAX, &plaintext_size,
                    &generation, &error);
            }
            if (status == 0) {
                status = module_keyring_store_import(plaintext, plaintext_size,
                                                     &error);
            }
            heap_free(plaintext);
            if (status == 0) {
                statistics.state = (uint32_t)KEYSEAL_STATE_ACTIVE;
                statistics.tpm_backed = true;
                statistics.backend = (uint32_t)KEYSEAL_BACKEND_TPM;
                statistics.generation = generation;
                active_generation = generation;
                sha256_hash(envelope, envelope_size,
                            statistics.envelope_digest);
                statistics.envelope_digest_valid = true;
                keyseal_remove_plaintext(plaintext_path);
                (void)audit_emit(AUDIT_TYPE_KEYSEAL_STATE, 0,
                                 (uint64_t)KEYSEAL_STATE_ACTIVE, generation);
                heap_free(envelope);
                return 0;
            }
            statistics.open_failures++;
            pr_warn("keyseal: sealed store rejected: %s",
                    error != NULL ? error : "unknown error");
        } else if (status != -UAPI_ENOENT) {
            statistics.open_failures++;
            pr_warn("keyseal: could not read sealed store (%d)", status);
        }
        heap_free(envelope);
        envelope = NULL;
        envelope_size = 0u;
        if (!sealed_present) {
            uint8_t *store = NULL;
            size_t store_size = 0u;

            /*
             * First boot with a usable TPM: migrate an existing plaintext
             * store if one is present, then seal the keyring and remove the
             * plaintext copy. A missing plaintext store seals an empty
             * keyring, which is the normal release-boot case.
             */
            (void)keyseal_load_plaintext(plaintext_path, &error);
            store = heap_alloc(MODULE_KEY_STORE_MAX_BYTES);
            if (store == NULL) {
                status = -UAPI_ENOMEM;
            } else {
                status = module_keyring_store_export(
                    store, MODULE_KEY_STORE_MAX_BYTES, &store_size, &error);
            }
            envelope = heap_alloc(KEYSEAL_ENVELOPE_MAX);
            if (status == 0 && envelope == NULL) {
                status = -UAPI_ENOMEM;
            }
            if (status == 0) {
                status = keyseal_seal_buffer(
                    KEYSEAL_BACKEND_TPM, policy, 1u, store, store_size,
                    envelope, KEYSEAL_ENVELOPE_MAX, &envelope_size, &error);
            }
            if (status == 0) {
                status = keyseal_write_file(sealed_path, envelope,
                                            envelope_size, &error);
            }
            if (status == 0) {
                sha256_hash(envelope, envelope_size,
                            statistics.envelope_digest);
            }
            heap_free(envelope);
            heap_free(store);
            if (status == 0) {
                statistics.state = (uint32_t)KEYSEAL_STATE_ACTIVE;
                statistics.tpm_backed = true;
                statistics.backend = (uint32_t)KEYSEAL_BACKEND_TPM;
                statistics.envelope_digest_valid = true;
                active_generation = 1u;
                keyseal_remove_plaintext(plaintext_path);
                (void)audit_emit(AUDIT_TYPE_KEYSEAL_STATE, 0,
                                 (uint64_t)KEYSEAL_STATE_ACTIVE, 1u);
                return 0;
            }
            pr_warn("keyseal: sealing failed: %s",
                    error != NULL ? error : "unknown error");
        }
    }

    if (keyseal_evaluate(mode, tpm_ready, false) == KEYSEAL_STATE_DENIED) {
        pr_error("keyseal: denied mode=%s policy=%s state=denied tpm=%s",
                 keyseal_mode_name(mode),
                 policy == TPM_SEAL_POLICY_PCR7 ? "pcr7" : "pcr7_10",
                 tpm_ready ? "rejected" : "unavailable");
        statistics.state = (uint32_t)KEYSEAL_STATE_DENIED;
        statistics.denials++;
        (void)audit_emit(AUDIT_TYPE_KEYSEAL_DENIED, -UAPI_EPERM,
                         (uint64_t)mode, (uint64_t)policy);
        return -UAPI_EPERM;
    }

    /*
     * AUTO keeps the M36 plaintext store usable when the TPM is missing or a
     * sealed envelope cannot be authenticated. This state is always reported
     * as unsealed so callers can distinguish it from TPM-backed operation.
     */
    error = NULL;
    (void)keyseal_load_plaintext(plaintext_path, &error);
    statistics.fallbacks++;
    statistics.state = (uint32_t)KEYSEAL_STATE_UNSEALED;
    statistics.backend = 0u;
    statistics.tpm_backed = false;
    (void)audit_emit(AUDIT_TYPE_KEYSEAL_STATE, 0,
                     (uint64_t)KEYSEAL_STATE_UNSEALED, (uint64_t)mode);
    return 0;
}

int keyseal_persist_store(const char **error)
{
    uint8_t *store = NULL;
    uint8_t *envelope = NULL;
    size_t store_size = 0u;
    size_t envelope_size = 0u;
    uint32_t generation;
    int status;

    if (error != NULL) {
        *error = NULL;
    }
    if (!active_paths_valid) {
        return keyseal_error_status(
            error, "keyseal: store persistence is not configured",
            -UAPI_ENODEV);
    }
    if (active_mode == KEYSEAL_MODE_OFF ||
        statistics.state == (uint32_t)KEYSEAL_STATE_UNSEALED) {
        return module_keyring_store_save(active_plaintext_path, error);
    }
    if (statistics.state != (uint32_t)KEYSEAL_STATE_ACTIVE ||
        statistics.backend != (uint32_t)KEYSEAL_BACKEND_TPM) {
        return keyseal_error_status(
            error, "keyseal: store persistence is unavailable",
            -UAPI_EPERM);
    }

    store = heap_alloc(MODULE_KEY_STORE_MAX_BYTES);
    if (store == NULL) {
        return keyseal_error_status(error,
                                    "keyseal: store allocation failed",
                                    -UAPI_ENOMEM);
    }
    status = module_keyring_store_export(store, MODULE_KEY_STORE_MAX_BYTES,
                                         &store_size, error);
    if (status != 0) {
        heap_free(store);
        return status;
    }
    envelope = heap_alloc(KEYSEAL_ENVELOPE_MAX);
    if (envelope == NULL) {
        heap_free(store);
        return keyseal_error_status(error,
                                    "keyseal: envelope allocation failed",
                                    -UAPI_ENOMEM);
    }
    generation = active_generation + 1u;
    if (generation == 0u) {
        generation = 1u;
    }
    status = keyseal_seal_buffer(KEYSEAL_BACKEND_TPM, active_policy,
                                 generation, store, store_size, envelope,
                                 KEYSEAL_ENVELOPE_MAX, &envelope_size, error);
    if (status == 0) {
        status = keyseal_write_file(active_sealed_path, envelope,
                                    envelope_size, error);
    }
    if (status == 0) {
        active_generation = generation;
        statistics.generation = generation;
        statistics.seals++;
        statistics.envelope_digest_valid = true;
        sha256_hash(envelope, envelope_size, statistics.envelope_digest);
        keyseal_remove_plaintext(active_plaintext_path);
    }
    heap_free(envelope);
    heap_free(store);
    return status;
}

int keyseal_parse_boot(const char *cmdline, enum keyseal_mode *mode,
                       enum tpm_seal_policy *policy, bool *present)
{
    static const char mode_prefix[] = "keyseal=";
    static const char pcr_prefix[] = "keyseal-pcr=";
    size_t position = 0u;
    bool mode_found = false;
    bool policy_found = false;
    bool any = false;

    if (cmdline == NULL || mode == NULL || policy == NULL || present == NULL) {
        return -UAPI_EINVAL;
    }
    *mode = KEYSEAL_MODE_AUTO;
    *policy = TPM_SEAL_POLICY_PCR7_10;
    *present = false;

    while (cmdline[position] != '\0') {
        size_t start;
        size_t length;
        const char *token;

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
        token = &cmdline[start];
        length = position - start;

        if (length >= sizeof(pcr_prefix) - 1u &&
            strncmp(token, pcr_prefix, sizeof(pcr_prefix) - 1u) == 0) {
            const char *value = token + sizeof(pcr_prefix) - 1u;
            size_t value_length = length - (sizeof(pcr_prefix) - 1u);
            enum tpm_seal_policy requested;

            if (value_length == 4u && strncmp(value, "pcr7", 4u) == 0) {
                requested = TPM_SEAL_POLICY_PCR7;
            } else if (value_length == 7u &&
                       strncmp(value, "pcr7_10", 7u) == 0) {
                requested = TPM_SEAL_POLICY_PCR7_10;
            } else {
                return -UAPI_EINVAL;
            }
            if (policy_found && *policy != requested) {
                return -UAPI_EINVAL;
            }
            *policy = requested;
            policy_found = true;
            any = true;
            continue;
        }
        if (length >= sizeof(mode_prefix) - 1u &&
            strncmp(token, mode_prefix, sizeof(mode_prefix) - 1u) == 0) {
            const char *value = token + sizeof(mode_prefix) - 1u;
            size_t value_length = length - (sizeof(mode_prefix) - 1u);
            enum keyseal_mode requested;

            if (value_length == 3u && strncmp(value, "off", 3u) == 0) {
                requested = KEYSEAL_MODE_OFF;
            } else if (value_length == 4u && strncmp(value, "auto", 4u) == 0) {
                requested = KEYSEAL_MODE_AUTO;
            } else if (value_length == 7u &&
                       strncmp(value, "require", 7u) == 0) {
                requested = KEYSEAL_MODE_REQUIRE;
            } else {
                return -UAPI_EINVAL;
            }
            if (!mode_found || requested > *mode) {
                *mode = requested;
            }
            mode_found = true;
            any = true;
            continue;
        }
        if (length >= 7u && strncmp(token, "keyseal", 7u) == 0) {
            return -UAPI_EINVAL;
        }
    }
    *present = any;
    return 0;
}

enum keyseal_state keyseal_evaluate(enum keyseal_mode mode, bool tpm_ready,
                                    bool protection_ok)
{
    if (mode == KEYSEAL_MODE_OFF) {
        return KEYSEAL_STATE_DISABLED;
    }
    if (mode != KEYSEAL_MODE_AUTO && mode != KEYSEAL_MODE_REQUIRE) {
        return KEYSEAL_STATE_ERROR;
    }
    if (tpm_ready && protection_ok) {
        return KEYSEAL_STATE_ACTIVE;
    }
    if (mode == KEYSEAL_MODE_REQUIRE) {
        return KEYSEAL_STATE_DENIED;
    }
    return KEYSEAL_STATE_UNSEALED;
}

int keyseal_apply_boot(const char *cmdline)
{
    enum keyseal_mode mode;
    enum tpm_seal_policy policy;
    bool present;
    int status;

    status = keyseal_parse_boot(cmdline, &mode, &policy, &present);
    if (status != 0) {
        statistics.state = (uint32_t)KEYSEAL_STATE_ERROR;
        (void)audit_emit(AUDIT_TYPE_KEYSEAL_STATE, status, 0u, 0u);
        return status;
    }
    (void)present;
    return keyseal_apply_paths(mode, policy, KEYSEAL_DEFAULT_SEALED_PATH,
                               KEYSEAL_DEFAULT_PLAINTEXT_PATH);
}

void keyseal_report(void)
{
    char digest_hex[TPM_PCR_DIGEST_SIZE * 2u + 1u];

    pr_info("keyseal: mode=%s state=%s policy=%s backend=%s generation=%u plaintext=%u sealed=%u tpm=%s",
            keyseal_mode_name((enum keyseal_mode)statistics.mode),
            keyseal_state_name((enum keyseal_state)statistics.state),
            statistics.policy == TPM_SEAL_POLICY_PCR7 ? "pcr7" : "pcr7_10",
            statistics.backend == KEYSEAL_BACKEND_TPM
                ? "tpm"
                : (statistics.backend == KEYSEAL_BACKEND_TEST ? "test"
                                                              : "none"),
            statistics.generation, statistics.plaintext_bytes,
            statistics.sealed_bytes, statistics.tpm_backed ? "sealed" : "none");
    if (statistics.envelope_digest_valid) {
        for (uint32_t i = 0; i < TPM_PCR_DIGEST_SIZE; i++) {
            (void)ksnprintf(digest_hex + i * 2u, 3u, "%02x",
                            statistics.envelope_digest[i]);
        }
        digest_hex[TPM_PCR_DIGEST_SIZE * 2u] = '\0';
        pr_info("keyseal: envelope sha256=%s bytes=%u", digest_hex,
                statistics.sealed_bytes);
    }
    pr_info("keyseal: stats seals=%llu unseals=%llu seal_failures=%llu open_failures=%llu envelope_reads=%llu envelope_writes=%llu fallbacks=%llu denials=%llu",
            (unsigned long long)statistics.seals,
            (unsigned long long)statistics.unseals,
            (unsigned long long)statistics.seal_failures,
            (unsigned long long)statistics.open_failures,
            (unsigned long long)statistics.envelope_reads,
            (unsigned long long)statistics.envelope_writes,
            (unsigned long long)statistics.fallbacks,
            (unsigned long long)statistics.denials);
}

const struct keyseal_stats *keyseal_get_stats(void)
{
    return &statistics;
}

const char *keyseal_mode_name(enum keyseal_mode mode)
{
    switch (mode) {
    case KEYSEAL_MODE_OFF:
        return "off";
    case KEYSEAL_MODE_AUTO:
        return "auto";
    case KEYSEAL_MODE_REQUIRE:
        return "require";
    default:
        return "invalid";
    }
}

const char *keyseal_state_name(enum keyseal_state state)
{
    switch (state) {
    case KEYSEAL_STATE_DISABLED:
        return "disabled";
    case KEYSEAL_STATE_ACTIVE:
        return "sealed";
    case KEYSEAL_STATE_UNSEALED:
        return "unsealed";
    case KEYSEAL_STATE_DENIED:
        return "denied";
    case KEYSEAL_STATE_ERROR:
        return "error";
    default:
        return "invalid";
    }
}

const char *keyseal_backend_name(enum keyseal_backend backend)
{
    switch (backend) {
    case KEYSEAL_BACKEND_TPM:
        return "tpm";
    case KEYSEAL_BACKEND_TEST:
        return "test";
    default:
        return "none";
    }
}

#if CONFIG_SELFTEST
void keyseal_test_set_pcr_digest(enum tpm_seal_policy policy,
                                 const uint8_t digest[TPM_PCR_DIGEST_SIZE])
{
    if (!keyseal_policy_valid(policy) || digest == NULL) {
        return;
    }
    memcpy(test_pcr_digest[policy], digest, TPM_PCR_DIGEST_SIZE);
    test_pcr_digest_set[policy] = true;
}

void keyseal_test_clear_pcr_digest(void)
{
    memset(test_pcr_digest, 0, sizeof(test_pcr_digest));
    memset(test_pcr_digest_set, 0, sizeof(test_pcr_digest_set));
}

int keyseal_test_apply_paths(const char *sealed_path,
                             const char *plaintext_path,
                             enum keyseal_mode mode,
                             enum tpm_seal_policy policy)
{
    return keyseal_apply_paths(mode, policy, sealed_path, plaintext_path);
}

void keyseal_test_reset(void)
{
    memset(&statistics, 0, sizeof(statistics));
    memset(active_sealed_path, 0, sizeof(active_sealed_path));
    memset(active_plaintext_path, 0, sizeof(active_plaintext_path));
    active_paths_valid = false;
    active_mode = KEYSEAL_MODE_OFF;
    active_policy = TPM_SEAL_POLICY_PCR7_10;
    active_generation = 0u;
    test_random_counter = 0u;
}
#endif
