#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/attest.h>
#include <uapi/syscall.h>

#include <kernel/attest.h>
#include <kernel/audit.h>
#include <kernel/config.h>
#include <kernel/sha256.h>
#include <kernel/spinlock.h>
#include <kernel/string.h>
#include <kernel/tpm.h>

#define ATTEST_TEST_AK_SIZE 88u
#define ATTEST_TEST_SIGNATURE_SIZE 72u
#define ATTEST_KERNEL_LOG_MAX \
    (sizeof(struct uapi_attest_meas_header) + \
     TPM_MEASUREMENT_MAX * sizeof(struct uapi_attest_meas_entry))

#define ATTEST_TCG2_FLAG_PRESENT 0x00000001u
#define ATTEST_TCG2_FLAG_PARSED  0x00000002u

enum attest_test_fail_mode {
    ATTEST_TEST_FAIL_NONE = 0,
    ATTEST_TEST_FAIL_STOPPED = 1,
    ATTEST_TEST_FAIL_AK = 2,
};

static struct spinlock attest_lock = SPINLOCK_INITIALIZER;
static struct spinlock attest_log_lock = SPINLOCK_INITIALIZER;
static struct attest_stats statistics;

#if CONFIG_SELFTEST
static uint8_t test_pcr[UAPI_ATTEST_PCR_MASK_BITS][UAPI_ATTEST_PCR_BYTES];
static bool test_pcr_set[UAPI_ATTEST_PCR_MASK_BITS];
static uint32_t test_fail_mode;

static void write_be16(uint8_t *out, uint16_t value)
{
    out[0] = (uint8_t)(value >> 8);
    out[1] = (uint8_t)value;
}

static void write_be32(uint8_t *out, uint32_t value)
{
    out[0] = (uint8_t)(value >> 24);
    out[1] = (uint8_t)(value >> 16);
    out[2] = (uint8_t)(value >> 8);
    out[3] = (uint8_t)value;
}
#endif

static bool attest_mask_indices(uint32_t mask,
                                uint32_t indices[UAPI_ATTEST_PCR_MAX],
                                size_t *count)
{
    size_t found = 0u;

    if (mask == 0u || (mask >> UAPI_ATTEST_PCR_MASK_BITS) != 0u) {
        return false;
    }
    for (uint32_t index = 0u; index < UAPI_ATTEST_PCR_MASK_BITS; index++) {
        if ((mask & (1u << index)) == 0u) {
            continue;
        }
        if (found >= UAPI_ATTEST_PCR_MAX) {
            return false;
        }
        indices[found] = index;
        found++;
    }
    *count = found;
    return found != 0u;
}

static uint64_t attest_deny(uint32_t detail)
{
    statistics.denials++;
    (void)audit_emit(AUDIT_TYPE_ATTEST_DENIED, -UAPI_EACCES, 0u, detail);
    return detail;
}

#if CONFIG_SELFTEST
static void attest_test_pcr_value(uint32_t index,
                                  uint8_t digest[UAPI_ATTEST_PCR_BYTES])
{
    char label[32];
    size_t length = 0u;
    uint32_t value = index;

    label[length++] = 'a';
    label[length++] = 't';
    label[length++] = 't';
    label[length++] = 'e';
    label[length++] = 's';
    label[length++] = 't';
    label[length++] = ':';
    label[length++] = 'p';
    label[length++] = 'c';
    label[length++] = 'r';
    label[length++] = ':';
    if (value >= 10u) {
        label[length++] = (char)('0' + value / 10u);
    }
    label[length++] = (char)('0' + value % 10u);
    if (index < UAPI_ATTEST_PCR_MASK_BITS && test_pcr_set[index]) {
        memcpy(digest, test_pcr[index], UAPI_ATTEST_PCR_BYTES);
        return;
    }
    sha256_hash(label, length, digest);
}

static size_t attest_build_test_ak(uint8_t *public_area)
{
    uint8_t material[UAPI_ATTEST_PCR_BYTES];
    size_t position = 0u;

    write_be16(public_area + position, 0x0023u); /* ECC */
    position += 2u;
    write_be16(public_area + position, 0x000bu); /* SHA-256 */
    position += 2u;
    write_be32(public_area + position, 0x00050072u);
    position += 4u;
    write_be16(public_area + position, 0u); /* empty authPolicy */
    position += 2u;
    write_be16(public_area + position, 0x0010u); /* symmetric NULL */
    position += 2u;
    write_be16(public_area + position, 0x0018u); /* ECDSA */
    position += 2u;
    write_be16(public_area + position, 0x000bu); /* SHA-256 */
    position += 2u;
    write_be16(public_area + position, 0x0003u); /* NIST P-256 */
    position += 2u;
    write_be16(public_area + position, 0x0010u); /* kdf NULL */
    position += 2u;

    sha256_hash("attest:test-ak:x", 16u, material);
    write_be16(public_area + position, UAPI_ATTEST_PCR_BYTES);
    position += 2u;
    memcpy(public_area + position, material, UAPI_ATTEST_PCR_BYTES);
    position += UAPI_ATTEST_PCR_BYTES;
    sha256_hash("attest:test-ak:y", 16u, material);
    write_be16(public_area + position, UAPI_ATTEST_PCR_BYTES);
    position += 2u;
    memcpy(public_area + position, material, UAPI_ATTEST_PCR_BYTES);
    position += UAPI_ATTEST_PCR_BYTES;
    return position;
}

static void attest_build_test_signature(const uint8_t *attest, size_t size,
                                        uint8_t *signature, size_t *out_size)
{
    struct sha256_context context;
    uint8_t value[UAPI_ATTEST_PCR_BYTES];
    size_t position = 0u;

    write_be16(signature + position, 0x0018u); /* ECDSA */
    position += 2u;
    write_be16(signature + position, 0x000bu); /* SHA-256 */
    position += 2u;

    sha256_init(&context);
    sha256_update(&context, attest, size);
    sha256_update(&context, "r", 1u);
    sha256_final(&context, value);
    write_be16(signature + position, UAPI_ATTEST_PCR_BYTES);
    position += 2u;
    memcpy(signature + position, value, UAPI_ATTEST_PCR_BYTES);
    position += UAPI_ATTEST_PCR_BYTES;

    sha256_init(&context);
    sha256_update(&context, attest, size);
    sha256_update(&context, "s", 1u);
    sha256_final(&context, value);
    write_be16(signature + position, UAPI_ATTEST_PCR_BYTES);
    position += 2u;
    memcpy(signature + position, value, UAPI_ATTEST_PCR_BYTES);
    position += UAPI_ATTEST_PCR_BYTES;
    *out_size = position;
}

static size_t attest_build_test_attest(
    const uint8_t *nonce, size_t nonce_size,
    const uint8_t selection[3], const uint8_t pcr_digest[UAPI_ATTEST_PCR_BYTES],
    uint8_t *attest)
{
    size_t position = 0u;

    write_be32(attest + position, 0xff544347u); /* TPM_GENERATED_VALUE */
    position += 4u;
    write_be16(attest + position, 0x8018u); /* TPM_ST_ATTEST_QUOTE */
    position += 2u;
    write_be16(attest + position, 0u); /* qualifiedSigner */
    position += 2u;
    write_be16(attest + position, (uint16_t)nonce_size);
    position += 2u;
    memcpy(attest + position, nonce, nonce_size);
    position += nonce_size;
    memset(attest + position, 0, 17u); /* clockInfo */
    attest[position + 16u] = 1u;       /* safe */
    position += 17u;
    memset(attest + position, 0, 8u); /* firmwareVersion */
    position += 8u;
    write_be32(attest + position, 1u); /* one PCR selection */
    position += 4u;
    write_be16(attest + position, 0x000bu);
    position += 2u;
    attest[position++] = 3u;
    memcpy(attest + position, selection, 3u);
    position += 3u;
    write_be16(attest + position, UAPI_ATTEST_PCR_BYTES);
    position += 2u;
    memcpy(attest + position, pcr_digest, UAPI_ATTEST_PCR_BYTES);
    position += UAPI_ATTEST_PCR_BYTES;
    return position;
}
#endif /* CONFIG_SELFTEST */

static int attest_generate(enum attest_backend backend, const uint8_t *nonce,
                           size_t nonce_size, uint32_t pcr_mask,
                           uint8_t *ak_public, size_t *ak_size,
                           uint8_t pcr_values[][UAPI_ATTEST_PCR_BYTES],
                           size_t *pcr_count, uint8_t *quote,
                           size_t *quote_size, uint8_t *signature,
                           size_t *signature_size, uint16_t *flags)
{
    uint8_t selection[3];
    uint8_t pcr_digest[UAPI_ATTEST_PCR_BYTES];
    uint32_t indices[UAPI_ATTEST_PCR_MAX];
    size_t count;

    if (!attest_mask_indices(pcr_mask, indices, &count)) {
        return -UAPI_EINVAL;
    }
    memset(selection, 0, sizeof(selection));
    for (size_t i = 0u; i < count; i++) {
        selection[indices[i] / 8u] |=
            (uint8_t)(1u << (indices[i] % 8u));
    }

    if (backend == ATTEST_BACKEND_TPM) {
#if CONFIG_SELFTEST
        if (test_fail_mode == ATTEST_TEST_FAIL_STOPPED) {
            return -UAPI_ENODEV;
        }
        if (test_fail_mode == ATTEST_TEST_FAIL_AK) {
            return -UAPI_EIO;
        }
#endif
        *flags = UAPI_ATTEST_QUOTE_FLAG_TPM;
        return tpm_attest_quote(nonce, nonce_size, pcr_mask, pcr_values,
                                pcr_count, ak_public, ATTEST_AK_PUBLIC_MAX,
                                ak_size, statistics.ak_fingerprint, quote,
                                ATTEST_QUOTE_MAX, quote_size, signature,
                                ATTEST_SIGNATURE_MAX, signature_size);
    }
#if CONFIG_SELFTEST
    if (backend == ATTEST_BACKEND_TEST) {
        *flags = UAPI_ATTEST_QUOTE_FLAG_TEST;
        for (size_t i = 0u; i < count; i++) {
            attest_test_pcr_value(indices[i], pcr_values[i]);
        }
        *pcr_count = count;
        sha256_hash(pcr_values, count * UAPI_ATTEST_PCR_BYTES, pcr_digest);

        *ak_size = attest_build_test_ak(ak_public);
        *quote_size = attest_build_test_attest(nonce, nonce_size, selection,
                                               pcr_digest, quote);
        attest_build_test_signature(quote, *quote_size, signature,
                                    signature_size);
        sha256_hash(ak_public, *ak_size, statistics.ak_fingerprint);
        return 0;
    }
#endif
    (void)selection;
    (void)pcr_digest;
    return -UAPI_EINVAL;
}

int attest_quote(enum attest_backend backend, const uint8_t *nonce,
                 size_t nonce_size, uint32_t pcr_mask, uint8_t *buffer,
                 size_t buffer_size, size_t *written)
{
    static uint8_t ak_public[ATTEST_AK_PUBLIC_MAX];
    static uint8_t pcr_values[UAPI_ATTEST_PCR_MAX][UAPI_ATTEST_PCR_BYTES];
    static uint8_t quote[ATTEST_QUOTE_MAX];
    static uint8_t signature[ATTEST_SIGNATURE_MAX];
    struct uapi_attest_quote_header *header;
    uint8_t pcr_digest[UAPI_ATTEST_PCR_BYTES];
    size_t ak_size = 0u;
    size_t quote_size = 0u;
    size_t signature_size = 0u;
    size_t pcr_count = 0u;
    size_t total;
    size_t position;
    uint16_t flags = 0u;
    uint64_t irq_flags;
    int status;

    if (nonce == NULL || nonce_size == 0u ||
        nonce_size > UAPI_ATTEST_NONCE_MAX || buffer == NULL ||
        written == NULL) {
        (void)attest_deny(1u);
        return -UAPI_EINVAL;
    }

    irq_flags = spinlock_lock_irqsave(&attest_lock);
    status = attest_generate(backend, nonce, nonce_size, pcr_mask, ak_public,
                             &ak_size, pcr_values, &pcr_count, quote,
                             &quote_size, signature, &signature_size, &flags);
    if (status != 0) {
        spinlock_unlock_irqrestore(&attest_lock, irq_flags);
        statistics.quote_failures++;
        (void)attest_deny((uint32_t)-status);
        return status;
    }

    total = UAPI_ATTEST_QUOTE_HEADER_SIZE + ak_size +
            pcr_count * UAPI_ATTEST_PCR_BYTES + quote_size + signature_size;
    if (total > buffer_size || total > ATTEST_QUOTE_BUFFER_MAX) {
        spinlock_unlock_irqrestore(&attest_lock, irq_flags);
        statistics.quote_failures++;
        (void)attest_deny(2u);
        return -UAPI_ENOSPC;
    }

    header = (struct uapi_attest_quote_header *)buffer;
    memset(header, 0, sizeof(*header));
    header->magic = UAPI_ATTEST_QUOTE_MAGIC;
    header->version = UAPI_ATTEST_QUOTE_VERSION;
    header->flags = flags;
    header->size = (uint32_t)total;
    header->nonce_size = (uint32_t)nonce_size;
    header->pcr_count = (uint32_t)pcr_count;
    header->quote_size = (uint32_t)quote_size;
    header->signature_size = (uint32_t)signature_size;
    header->ak_public_size = (uint32_t)ak_size;
    memcpy(header->ak_fingerprint, statistics.ak_fingerprint,
           UAPI_ATTEST_PCR_BYTES);
    memcpy(header->nonce, nonce, nonce_size);
    {
        uint32_t indices[UAPI_ATTEST_PCR_MAX];
        size_t count = 0u;

        (void)attest_mask_indices(pcr_mask, indices, &count);
        for (size_t i = 0u; i < count; i++) {
            header->pcr_selection[indices[i] / 8u] |=
                (uint8_t)(1u << (indices[i] % 8u));
        }
    }
    sha256_hash(pcr_values, pcr_count * UAPI_ATTEST_PCR_BYTES, pcr_digest);
    memcpy(header->pcr_digest, pcr_digest, UAPI_ATTEST_PCR_BYTES);

    position = UAPI_ATTEST_QUOTE_HEADER_SIZE;
    memcpy(buffer + position, ak_public, ak_size);
    position += ak_size;
    memcpy(buffer + position, pcr_values,
           pcr_count * UAPI_ATTEST_PCR_BYTES);
    position += pcr_count * UAPI_ATTEST_PCR_BYTES;
    memcpy(buffer + position, quote, quote_size);
    position += quote_size;
    memcpy(buffer + position, signature, signature_size);
    position += signature_size;
    *written = position;
    statistics.quotes++;
    statistics.backend = (uint32_t)backend;
    statistics.ak_ready = true;
    spinlock_unlock_irqrestore(&attest_lock, irq_flags);
    (void)audit_emit(AUDIT_TYPE_ATTEST_QUOTE, 0, flags, total);
    return 0;
}

static size_t attest_build_kernel_log(uint8_t *buffer, size_t capacity)
{
    const struct tpm_measurement_log *log = tpm_get_measurement_log();
    struct uapi_attest_meas_header header;
    size_t position = sizeof(header);

    if (capacity < sizeof(header) ||
        log->count > TPM_MEASUREMENT_MAX) {
        return 0u;
    }
    memset(&header, 0, sizeof(header));
    header.magic = UAPI_ATTEST_MEAS_LOG_MAGIC;
    header.version = UAPI_ATTEST_MEAS_LOG_VERSION;
    header.entry_size = UAPI_ATTEST_MEAS_ENTRY_SIZE;
    header.count = log->count;
    header.module_measurements = log->module_measurements;
    if (log->tpm_backed) {
        header.flags |= UAPI_ATTEST_MEAS_FLAG_TPM_BACKED;
    }
    if (log->replayed) {
        header.flags |= UAPI_ATTEST_MEAS_FLAG_REPLAYED;
    }
    if (log->pcr_match) {
        header.flags |= UAPI_ATTEST_MEAS_FLAG_PCR_MATCH;
    }
    memcpy(header.initial, log->initial, UAPI_ATTEST_PCR_BYTES);
    memcpy(header.final, log->final, UAPI_ATTEST_PCR_BYTES);
    memcpy(buffer, &header, sizeof(header));

    for (uint32_t i = 0u; i < log->count; i++) {
        const struct tpm_measurement *source = &log->entries[i];
        struct uapi_attest_meas_entry entry;
        size_t label_length = strnlen(source->label,
                                      TPM_MEASUREMENT_LABEL_MAX);

        if (position + sizeof(entry) > capacity) {
            return 0u;
        }
        memset(&entry, 0, sizeof(entry));
        entry.label_length = (uint16_t)label_length;
        entry.data_length = source->data_length;
        if (entry.data_length > TPM_MEASUREMENT_DATA_MAX) {
            entry.data_length = TPM_MEASUREMENT_DATA_MAX;
        }
        memcpy(entry.digest, source->digest, UAPI_ATTEST_PCR_BYTES);
        memcpy(entry.chain, source->chain, UAPI_ATTEST_PCR_BYTES);
        memcpy(entry.label, source->label, label_length);
        memcpy(entry.data, source->data, entry.data_length);
        memcpy(buffer + position, &entry, sizeof(entry));
        position += sizeof(entry);
    }
    return position;
}

int attest_log_total(enum attest_log_kind kind, size_t *total)
{
    if (total == NULL) {
        return -UAPI_EINVAL;
    }
    if (kind == ATTEST_LOG_TCG2) {
        return tpm_event_log_read(0u, NULL, 0u, total);
    }
    if (kind == ATTEST_LOG_KERNEL) {
        const struct tpm_measurement_log *log = tpm_get_measurement_log();

        if (log->count > TPM_MEASUREMENT_MAX) {
            return -UAPI_EIO;
        }
        *total = sizeof(struct uapi_attest_meas_header) +
                 (size_t)log->count * sizeof(struct uapi_attest_meas_entry);
        return 0;
    }
    return -UAPI_EINVAL;
}

int attest_log_read(enum attest_log_kind kind, size_t offset, uint8_t *buffer,
                    size_t capacity, size_t *written)
{
    static uint8_t kernel_log[ATTEST_KERNEL_LOG_MAX];
    struct uapi_attest_log_chunk *chunk;
    size_t total;
    size_t chunk_size;
    int status;

    if (buffer == NULL || written == NULL ||
        capacity < UAPI_ATTEST_LOG_HEADER_SIZE) {
        statistics.log_failures++;
        (void)attest_deny(3u);
        return -UAPI_EINVAL;
    }
    status = attest_log_total(kind, &total);
    if (status != 0 || offset > total) {
        statistics.log_failures++;
        (void)attest_deny(4u);
        return status != 0 ? status : -UAPI_EINVAL;
    }
    chunk_size = total - offset;
    if (chunk_size > capacity - UAPI_ATTEST_LOG_HEADER_SIZE) {
        chunk_size = capacity - UAPI_ATTEST_LOG_HEADER_SIZE;
    }

    chunk = (struct uapi_attest_log_chunk *)buffer;
    memset(chunk, 0, sizeof(*chunk));
    chunk->magic = UAPI_ATTEST_LOG_MAGIC;
    chunk->version = UAPI_ATTEST_LOG_VERSION;
    chunk->kind = (uint16_t)kind;
    chunk->total = total;
    chunk->offset = offset;
    chunk->size = (uint32_t)chunk_size;

    if (kind == ATTEST_LOG_TCG2) {
        const struct tpm_event_log_info *info = tpm_get_event_log_info();
        size_t copied = 0u;

        if (info->present) {
            chunk->flags |= ATTEST_TCG2_FLAG_PRESENT;
        }
        if (info->parsed) {
            chunk->flags |= ATTEST_TCG2_FLAG_PARSED;
        }
        status = tpm_event_log_read(offset, buffer + UAPI_ATTEST_LOG_HEADER_SIZE,
                                    chunk_size, &copied);
        if (status != 0 || copied != total) {
            statistics.log_failures++;
            (void)attest_deny(5u);
            return status != 0 ? status : -UAPI_EIO;
        }
    } else if (kind == ATTEST_LOG_KERNEL) {
        uint64_t log_irq_flags = spinlock_lock_irqsave(&attest_log_lock);
        size_t built = attest_build_kernel_log(kernel_log, sizeof(kernel_log));

        if (built != total || offset + chunk_size > built) {
            spinlock_unlock_irqrestore(&attest_log_lock, log_irq_flags);
            statistics.log_failures++;
            (void)attest_deny(6u);
            return -UAPI_EIO;
        }
        memcpy(buffer + UAPI_ATTEST_LOG_HEADER_SIZE, kernel_log + offset,
               chunk_size);
        chunk->flags = 0u;
        if (built >= sizeof(struct uapi_attest_meas_header)) {
            const struct uapi_attest_meas_header *header =
                (const struct uapi_attest_meas_header *)kernel_log;

            chunk->flags = header->flags;
        }
        spinlock_unlock_irqrestore(&attest_log_lock, log_irq_flags);
    } else {
        statistics.log_failures++;
        (void)attest_deny(7u);
        return -UAPI_EINVAL;
    }

    *written = UAPI_ATTEST_LOG_HEADER_SIZE + chunk_size;
    statistics.log_reads++;
    return 0;
}

const struct attest_stats *attest_get_stats(void)
{
    return &statistics;
}

const char *attest_backend_name(enum attest_backend backend)
{
    switch (backend) {
    case ATTEST_BACKEND_TPM:
        return "tpm";
    case ATTEST_BACKEND_TEST:
        return "test";
    default:
        return "unknown";
    }
}

#if CONFIG_SELFTEST
void attest_test_set_pcr(uint32_t index,
                         const uint8_t digest[UAPI_ATTEST_PCR_BYTES])
{
    if (index >= UAPI_ATTEST_PCR_MASK_BITS || digest == NULL) {
        return;
    }
    memcpy(test_pcr[index], digest, UAPI_ATTEST_PCR_BYTES);
    test_pcr_set[index] = true;
}

void attest_test_clear_pcrs(void)
{
    memset(test_pcr, 0, sizeof(test_pcr));
    memset(test_pcr_set, 0, sizeof(test_pcr_set));
}

void attest_test_set_fail_mode(uint32_t mode)
{
    test_fail_mode = mode;
}

void attest_test_reset(void)
{
    memset(&statistics, 0, sizeof(statistics));
    attest_test_clear_pcrs();
    test_fail_mode = ATTEST_TEST_FAIL_NONE;
}
#endif
