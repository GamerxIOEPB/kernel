#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/attest.h>
#include <uapi/spec.h>
#include <uapi/syscall.h>

#include <kernel/attest.h>
#include <kernel/audit.h>
#include <kernel/block.h>
#include <kernel/ktest.h>
#include <kernel/kfs.h>
#include <kernel/log.h>
#include <kernel/m44_tests.h>
#include <kernel/sha256.h>
#include <kernel/speculation.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/tpm.h>
#include <kernel/user.h>
#include <kernel/vfs.h>

#define M44_STORE_DIR "/m44"
#define M44_BUNDLE_PATH "/m44/attest.bundle"
#define M44_QUOTE_PATH "/m44/quote.bin"
#define M44_PROGRAM_PATH "/bin/attestprobe"
#define M44_ELF_BYTES (192u * 1024u)
#define M44_LOG_CHUNK 1024u
#define M44_TCG2_MAX (256u * 1024u)
#define M44_MEASURE_LOG_MAX (ATTEST_KERNEL_LOG_MAX_LOCAL)
#define ATTEST_KERNEL_LOG_MAX_LOCAL \
    (sizeof(struct uapi_attest_meas_header) + \
     TPM_MEASUREMENT_MAX * sizeof(struct uapi_attest_meas_entry))

#define M44_BUNDLE_MAGIC 0x4234344Du
#define M44_BUNDLE_VERSION 1u
#define M44_BUNDLE_SIZE 112u
#define M44_PROBE_PCR_MASK 0x700u
#define M44_PROBE_NONCE_SIZE 32u

struct m44_probe_bundle {
    uint32_t magic;
    uint16_t version;
    uint16_t header_size;
    uint32_t total_size;
    uint32_t quote_size;
    uint32_t tcg2_size;
    uint32_t measure_size;
    uint32_t nonce_size;
    uint32_t pcr_mask;
    uint32_t quote_flags;
    uint8_t nonce[UAPI_ATTEST_NONCE_MAX];
    uint32_t status;
    uint32_t reserved[2];
};

static uint8_t m44_quote[ATTEST_QUOTE_BUFFER_MAX + 64u];
static uint8_t m44_quote_second[ATTEST_QUOTE_BUFFER_MAX + 64u];
static uint8_t m44_tcg2_log[M44_TCG2_MAX];
static uint8_t m44_measure_log[M44_MEASURE_LOG_MAX];
static uint8_t m44_elf[M44_ELF_BYTES];
static struct m44_probe_bundle m44_bundle;
static bool m44_probe_ran;
static bool m44_store_mounted;
static struct user_process m44_process;

static struct vfs_cred m44_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static uint16_t m44_read_be16(const uint8_t *data)
{
    return (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
}

static uint32_t m44_read_be32(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) |
           ((uint32_t)data[2] << 8) | data[3];
}

static uint64_t m44_audit_count(uint64_t since, uint32_t type, int32_t status)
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

static bool m44_tpm_ready(void)
{
    return tpm_get_state() == TPM_STATE_READY && tpm_get_stats()->started;
}

static void m44_selection(uint32_t mask, uint8_t select[3])
{
    memset(select, 0, 3u);
    for (uint32_t index = 0u; index < UAPI_ATTEST_PCR_MASK_BITS; index++) {
        if ((mask & (1u << index)) != 0u) {
            select[index / 8u] |= (uint8_t)(1u << (index % 8u));
        }
    }
}

static int m44_generate(enum attest_backend backend, const uint8_t *nonce,
                        size_t nonce_size, uint32_t mask, uint8_t *buffer,
                        size_t capacity, size_t *written)
{
    memset(buffer, 0xa5, capacity);
    return attest_quote(backend, nonce, nonce_size, mask, buffer, capacity,
                        written);
}

static bool m44_header(const uint8_t *buffer, size_t size,
                       struct uapi_attest_quote_header *header)
{
    if (buffer == NULL || header == NULL ||
        size < sizeof(struct uapi_attest_quote_header)) {
        return false;
    }
    memcpy(header, buffer, sizeof(*header));
    return header->magic == UAPI_ATTEST_QUOTE_MAGIC &&
           header->version == UAPI_ATTEST_QUOTE_VERSION &&
           header->size == size &&
           header->ak_public_size <= TPM_AK_PUBLIC_MAX &&
           header->quote_size <= TPM_QUOTE_MAX &&
           header->signature_size <= TPM_SIGNATURE_MAX &&
           header->pcr_count >= 1u &&
           header->pcr_count <= UAPI_ATTEST_PCR_MAX &&
           header->nonce_size >= 1u &&
           header->nonce_size <= UAPI_ATTEST_NONCE_MAX;
}

/*
 * Parse TPMS_ATTEST far enough to compare the nonce, selection, and PCR
 * digest against the user-visible header. Returns the offset where the
 * TPM2B_DIGEST payload begins, or 0 on a malformed quote.
 */
static size_t m44_parse_attest(const uint8_t *quote, size_t size,
                               const struct uapi_attest_quote_header *header)
{
    size_t position = 6u;
    uint16_t field_size;

    if (size < 16u || m44_read_be32(quote) != 0xff544347u ||
        m44_read_be16(quote + 4u) != 0x8018u) {
        return 0u;
    }
    if (position + 2u > size) {
        return 0u;
    }
    field_size = m44_read_be16(quote + position);
    position += 2u + field_size;
    if (position + 2u > size) {
        return 0u;
    }
    field_size = m44_read_be16(quote + position);
    position += 2u;
    if (field_size != header->nonce_size ||
        position + field_size > size ||
        memcmp(quote + position, header->nonce, field_size) != 0) {
        return 0u;
    }
    position += field_size;
    if (position + 17u + 8u + 4u + 2u + 1u + 3u + 2u > size) {
        return 0u;
    }
    position += 17u + 8u;
    if (m44_read_be32(quote + position) != 1u ||
        m44_read_be16(quote + position + 4u) != 0x000bu ||
        quote[position + 6u] != 3u ||
        memcmp(quote + position + 7u, header->pcr_selection, 3u) != 0) {
        return 0u;
    }
    position += 4u + 2u + 1u + 3u;
    field_size = m44_read_be16(quote + position);
    position += 2u;
    if (field_size != UAPI_ATTEST_PCR_BYTES ||
        position + field_size > size ||
        memcmp(quote + position, header->pcr_digest,
               UAPI_ATTEST_PCR_BYTES) != 0) {
        return 0u;
    }
    return position;
}

static bool m44_parse_ak(const uint8_t *ak, size_t size)
{
    size_t position = 0u;
    uint16_t policy_size;
    uint16_t point_size;

    if (size < 20u || m44_read_be16(ak) != 0x0023u ||
        m44_read_be16(ak + 2u) != 0x000bu ||
        (m44_read_be32(ak + 4u) & 0x00050000u) != 0x00050000u) {
        return false;
    }
    position = 8u;
    policy_size = m44_read_be16(ak + position);
    position += 2u + policy_size;
    if (position + 12u > size || m44_read_be16(ak + position) != 0x0010u ||
        m44_read_be16(ak + position + 2u) != 0x0018u ||
        m44_read_be16(ak + position + 4u) != 0x000bu ||
        m44_read_be16(ak + position + 6u) != 0x0003u ||
        m44_read_be16(ak + position + 8u) != 0x0010u) {
        return false;
    }
    position += 10u;
    point_size = m44_read_be16(ak + position);
    position += 2u;
    if (point_size != UAPI_ATTEST_PCR_BYTES ||
        position + point_size + 2u > size) {
        return false;
    }
    position += point_size;
    point_size = m44_read_be16(ak + position);
    position += 2u;
    return point_size == UAPI_ATTEST_PCR_BYTES &&
           position + point_size == size;
}

static bool m44_parse_signature(const uint8_t *signature, size_t size)
{
    uint16_t r_size;
    uint16_t s_size;

    if (size != 72u || m44_read_be16(signature) != 0x0018u ||
        m44_read_be16(signature + 2u) != 0x000bu) {
        return false;
    }
    r_size = m44_read_be16(signature + 4u);
    if (r_size != UAPI_ATTEST_PCR_BYTES) {
        return false;
    }
    s_size = m44_read_be16(signature + 6u + r_size);
    return s_size == UAPI_ATTEST_PCR_BYTES &&
           6u + r_size + 2u + s_size == size;
}

static bool m44_mount_store(void)
{
    struct block_device *device;
    struct uapi_stat status;

    if (m44_store_mounted) {
        return true;
    }
    device = block_find("ata1");
    if (device == NULL) {
        device = block_find("vda");
    }
    if (device == NULL) {
        device = block_find("ram1");
    }
    if (device == NULL) {
        return false;
    }
    if (vfs_mkdir(M44_STORE_DIR, 0755u, m44_root_cred()) != 0 &&
        vfs_stat(M44_STORE_DIR, &status, m44_root_cred()) != 0) {
        return false;
    }
    if (!kfs_format(device) || !vfs_mount_kfs(M44_STORE_DIR, device)) {
        return false;
    }
    m44_store_mounted = true;
    return true;
}

static long m44_read_program(void)
{
    struct vfs_file *file = NULL;
    long length;

    if (vfs_open(M44_PROGRAM_PATH, UAPI_O_RDONLY, 0, m44_root_cred(),
                 &file) != 0) {
        return -1;
    }
    length = vfs_read(file, 0, m44_elf, sizeof(m44_elf));
    vfs_file_put(file);
    if (length <= 0 || (size_t)length >= sizeof(m44_elf)) {
        return -1;
    }
    return length;
}

static bool m44_read_bundle(void)
{
    struct vfs_file *file = NULL;
    uint8_t *bytes = (uint8_t *)&m44_bundle;
    long length;
    size_t file_size;

    if (vfs_open(M44_BUNDLE_PATH, UAPI_O_RDONLY, 0, m44_root_cred(),
                 &file) != 0) {
        return false;
    }
    length = vfs_read(file, 0, bytes, sizeof(m44_bundle));
    if (length != (long)sizeof(m44_bundle)) {
        vfs_file_put(file);
        return false;
    }
    {
        struct uapi_stat status;

        if (vfs_stat(M44_BUNDLE_PATH, &status, m44_root_cred()) != 0) {
            vfs_file_put(file);
            return false;
        }
        file_size = status.size;
    }
    vfs_file_put(file);
    if (m44_bundle.magic != M44_BUNDLE_MAGIC ||
        m44_bundle.version != M44_BUNDLE_VERSION ||
        m44_bundle.header_size != M44_BUNDLE_SIZE ||
        m44_bundle.total_size != file_size ||
        m44_bundle.total_size != M44_BUNDLE_SIZE + m44_bundle.quote_size +
                                     m44_bundle.tcg2_size +
                                     m44_bundle.measure_size ||
        m44_bundle.quote_size == 0u ||
        m44_bundle.measure_size == 0u ||
        m44_bundle.nonce_size != M44_PROBE_NONCE_SIZE ||
        m44_bundle.pcr_mask != M44_PROBE_PCR_MASK ||
        m44_bundle.quote_flags != UAPI_ATTEST_QUOTE_FLAG_TPM) {
        return false;
    }
    return true;
}

static bool m44_read_file_region(const char *path, size_t offset,
                                 uint8_t *buffer, size_t size)
{
    struct vfs_file *file = NULL;
    long result;

    if (vfs_open(path, UAPI_O_RDONLY, 0, m44_root_cred(), &file) != 0) {
        return false;
    }
    result = size == 0u ? 0 : vfs_read(file, (uint64_t)offset, buffer, size);
    vfs_file_put(file);
    return result == (long)size;
}

static bool m44_run_probe(void)
{
    long length;
    const char *error = NULL;

    if (m44_probe_ran) {
        return true;
    }
    if (!m44_mount_store()) {
        return false;
    }
    length = m44_read_program();
    if (length <= 0) {
        return false;
    }
    memset(&m44_process, 0, sizeof(m44_process));
    if (!user_process_load(&m44_process, m44_elf, (size_t)length,
                           "attestprobe:run", &error)) {
        pr_error("m44: attestprobe load failed: %s",
                 error != NULL ? error : "unknown error");
        return false;
    }
    if (!user_process_start(&m44_process)) {
        user_process_destroy(&m44_process);
        return false;
    }
    if (!user_process_wait(&m44_process, 60u)) {
        user_process_destroy(&m44_process);
        return false;
    }
    pr_info("m44: attestprobe status=%d", m44_process.exit_status);
    user_process_destroy(&m44_process);
    if (m44_process.exit_status != 0) {
        return false;
    }
    m44_probe_ran = true;
    return m44_read_bundle();
}

void m44_test_quote_shape(void)
{
    static const uint8_t nonce[16] = {
        0x4du, 0x34u, 0x34u, 0x00u, 0x11u, 0x22u, 0x33u, 0x44u,
        0x55u, 0x66u, 0x77u, 0x88u, 0x99u, 0xaau, 0xbbu, 0xccu,
    };
    const uint32_t mask = (1u << 0) | (1u << 8) | (1u << 10);
    struct uapi_attest_quote_header header;
    uint8_t expected_selection[3];
    uint8_t fingerprint[UAPI_ATTEST_PCR_BYTES];
    uint8_t digest[UAPI_ATTEST_PCR_BYTES];
    const uint8_t *ak;
    const uint8_t *pcrs;
    const uint8_t *quote;
    const uint8_t *signature;
    size_t written = 0u;
    size_t offset;
    int status;
    bool tpm_ready = m44_tpm_ready();

    status = m44_generate(tpm_ready ? ATTEST_BACKEND_TPM : ATTEST_BACKEND_TEST,
                          nonce, sizeof(nonce), mask, m44_quote,
                          sizeof(m44_quote), &written);
    KTEST_ASSERT(status == 0);
    KTEST_ASSERT(written > UAPI_ATTEST_QUOTE_HEADER_SIZE);
    KTEST_ASSERT(written <= ATTEST_QUOTE_BUFFER_MAX);
    KTEST_ASSERT(m44_header(m44_quote, written, &header));
    KTEST_ASSERT(header.nonce_size == sizeof(nonce));
    KTEST_ASSERT(memcmp(header.nonce, nonce, sizeof(nonce)) == 0);
    KTEST_ASSERT(header.pcr_count == 3u);
    KTEST_ASSERT(header.flags ==
                 (tpm_ready ? UAPI_ATTEST_QUOTE_FLAG_TPM
                            : UAPI_ATTEST_QUOTE_FLAG_TEST));
    m44_selection(mask, expected_selection);
    KTEST_ASSERT(memcmp(header.pcr_selection, expected_selection, 3u) == 0);

    offset = UAPI_ATTEST_QUOTE_HEADER_SIZE;
    ak = m44_quote + offset;
    offset += header.ak_public_size;
    pcrs = m44_quote + offset;
    offset += header.pcr_count * UAPI_ATTEST_PCR_BYTES;
    quote = m44_quote + offset;
    offset += header.quote_size;
    signature = m44_quote + offset;
    offset += header.signature_size;
    KTEST_ASSERT(offset == written);

    sha256_hash(ak, header.ak_public_size, fingerprint);
    KTEST_ASSERT(memcmp(fingerprint, header.ak_fingerprint,
                        UAPI_ATTEST_PCR_BYTES) == 0);
    KTEST_ASSERT(m44_parse_ak(ak, header.ak_public_size));
    sha256_hash(pcrs, header.pcr_count * UAPI_ATTEST_PCR_BYTES, digest);
    KTEST_ASSERT(memcmp(digest, header.pcr_digest,
                        UAPI_ATTEST_PCR_BYTES) == 0);
    KTEST_ASSERT(m44_parse_attest(quote, header.quote_size, &header) != 0u);
    KTEST_ASSERT(m44_parse_signature(signature, header.signature_size));
    for (size_t i = written; i < written + 32u; i++) {
        KTEST_ASSERT(m44_quote[i] == 0xa5u);
    }

    if (tpm_ready) {
        uint32_t indices[UAPI_ATTEST_PCR_MAX];
        size_t count = 0u;

        for (uint32_t index = 0u; index < UAPI_ATTEST_PCR_MASK_BITS;
             index++) {
            if ((mask & (1u << index)) != 0u) {
                indices[count++] = index;
            }
        }
        KTEST_ASSERT(count == header.pcr_count);
        for (size_t i = 0u; i < count; i++) {
            KTEST_ASSERT(tpm_pcr_read(indices[i], digest) == 0);
            KTEST_ASSERT(memcmp(digest, pcrs + i * UAPI_ATTEST_PCR_BYTES,
                                UAPI_ATTEST_PCR_BYTES) == 0);
        }
        KTEST_ASSERT(m44_run_probe());
        KTEST_ASSERT(m44_bundle.status == 0u);
        KTEST_ASSERT(m44_read_file_region(M44_QUOTE_PATH, 0u, m44_quote_second,
                                          sizeof(struct uapi_attest_quote_header)));
        KTEST_ASSERT(m44_header(m44_quote_second,
                                m44_bundle.quote_size, &header));
        KTEST_ASSERT(header.flags == UAPI_ATTEST_QUOTE_FLAG_TPM);
    } else {
        KTEST_ASSERT(attest_quote(ATTEST_BACKEND_TPM, nonce, sizeof(nonce),
                                  mask, m44_quote_second,
                                  sizeof(m44_quote_second), &written) ==
                     -UAPI_ENODEV);
    }

    pr_info("m44: quote backend=%s flags=0x%x bytes=%llu pcr_count=%u ak=%u quote=%u sig=%u",
            tpm_ready ? "tpm" : "test", (unsigned int)header.flags,
            (unsigned long long)written, (unsigned int)header.pcr_count,
            (unsigned int)header.ak_public_size,
            (unsigned int)header.quote_size,
            (unsigned int)header.signature_size);
}

void m44_test_pcr_binding(void)
{
    static const uint8_t nonce[8] = {1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
    uint8_t first[UAPI_ATTEST_PCR_BYTES];
    uint8_t second[UAPI_ATTEST_PCR_BYTES];
    struct uapi_attest_quote_header header;
    uint8_t digest[UAPI_ATTEST_PCR_BYTES];
    size_t first_written = 0u;
    size_t second_written = 0u;
    int status;

    memset(first, 0x11, sizeof(first));
    memset(second, 0x22, sizeof(second));

    attest_test_clear_pcrs();
    attest_test_set_pcr(7u, first);
    status = m44_generate(ATTEST_BACKEND_TEST, nonce, sizeof(nonce),
                          1u << 7, m44_quote, sizeof(m44_quote),
                          &first_written);
    KTEST_ASSERT(status == 0);
    KTEST_ASSERT(m44_header(m44_quote, first_written, &header));
    KTEST_ASSERT(memcmp(m44_quote + UAPI_ATTEST_QUOTE_HEADER_SIZE +
                            header.ak_public_size,
                        first, UAPI_ATTEST_PCR_BYTES) == 0);
    sha256_hash(first, sizeof(first), digest);
    KTEST_ASSERT(memcmp(header.pcr_digest, digest,
                        UAPI_ATTEST_PCR_BYTES) == 0);

    status = m44_generate(ATTEST_BACKEND_TEST, nonce, sizeof(nonce),
                          1u << 7, m44_quote_second, sizeof(m44_quote_second),
                          &second_written);
    KTEST_ASSERT(status == 0);
    KTEST_ASSERT(second_written == first_written);
    KTEST_ASSERT(memcmp(m44_quote, m44_quote_second, first_written) == 0);

    attest_test_set_pcr(7u, second);
    status = m44_generate(ATTEST_BACKEND_TEST, nonce, sizeof(nonce),
                          1u << 7, m44_quote_second, sizeof(m44_quote_second),
                          &second_written);
    KTEST_ASSERT(status == 0);
    KTEST_ASSERT(m44_header(m44_quote_second, second_written, &header));
    KTEST_ASSERT(memcmp(m44_quote_second + UAPI_ATTEST_QUOTE_HEADER_SIZE +
                            header.ak_public_size,
                        second, UAPI_ATTEST_PCR_BYTES) == 0);
    sha256_hash(second, sizeof(second), digest);
    KTEST_ASSERT(memcmp(header.pcr_digest, digest,
                        UAPI_ATTEST_PCR_BYTES) == 0);
    KTEST_ASSERT(memcmp(m44_quote, m44_quote_second, first_written) != 0);

    if (m44_tpm_ready()) {
        uint8_t pcr[UAPI_ATTEST_PCR_BYTES];

        KTEST_ASSERT(tpm_pcr_read(7u, pcr) == 0);
        status = m44_generate(ATTEST_BACKEND_TPM, nonce, sizeof(nonce),
                              1u << 7, m44_quote, sizeof(m44_quote),
                              &first_written);
        KTEST_ASSERT(status == 0);
        KTEST_ASSERT(m44_header(m44_quote, first_written, &header));
        KTEST_ASSERT(memcmp(m44_quote + UAPI_ATTEST_QUOTE_HEADER_SIZE +
                                header.ak_public_size,
                            pcr, UAPI_ATTEST_PCR_BYTES) == 0);
    }
    attest_test_clear_pcrs();
    pr_info("m44: pcr binding changed=1 replay_stable=1 tpm=%u",
            m44_tpm_ready() ? 1u : 0u);
}

static bool m44_attest_nonce_matches(const uint8_t *quote, size_t size,
                                     const uint8_t *nonce,
                                     size_t nonce_size)
{
    size_t position = 6u;
    uint16_t field_size;
    uint16_t qualified_size;

    if (size < 8u) {
        return false;
    }
    qualified_size = m44_read_be16(quote + position);
    position += 2u + qualified_size;
    if (position + 2u > size) {
        return false;
    }
    field_size = m44_read_be16(quote + position);
    position += 2u;
    return field_size == nonce_size && position + field_size <= size &&
           memcmp(quote + position, nonce, nonce_size) == 0;
}

void m44_test_nonce(void)
{
    uint8_t nonce[UAPI_ATTEST_NONCE_MAX];
    uint8_t other[UAPI_ATTEST_NONCE_MAX];
    struct uapi_attest_quote_header header;
    size_t written = 0u;
    size_t other_written = 0u;
    size_t offset;
    int status;

    for (size_t i = 0u; i < sizeof(nonce); i++) {
        nonce[i] = (uint8_t)(i * 3u + 1u);
        other[i] = (uint8_t)(i * 5u + 0x80u);
    }

    for (size_t size = 1u; size <= sizeof(nonce); size++) {
        status = m44_generate(ATTEST_BACKEND_TEST, nonce, size, 1u << 7,
                              m44_quote, sizeof(m44_quote), &written);
        if (size == 1u || size == 16u || size == sizeof(nonce)) {
            KTEST_ASSERT(status == 0);
            KTEST_ASSERT(m44_header(m44_quote, written, &header));
            KTEST_ASSERT(header.nonce_size == size);
            KTEST_ASSERT(memcmp(header.nonce, nonce, size) == 0);
            offset = UAPI_ATTEST_QUOTE_HEADER_SIZE + header.ak_public_size +
                     header.pcr_count * UAPI_ATTEST_PCR_BYTES;
            KTEST_ASSERT(m44_attest_nonce_matches(m44_quote + offset,
                                                  header.quote_size, nonce,
                                                  size));
        }
    }

    KTEST_ASSERT(m44_generate(ATTEST_BACKEND_TEST, nonce, 32u, 1u << 7,
                              m44_quote, sizeof(m44_quote),
                              &written) == 0);
    KTEST_ASSERT(m44_generate(ATTEST_BACKEND_TEST, other, 32u, 1u << 7,
                              m44_quote_second, sizeof(m44_quote_second),
                              &other_written) == 0);
    KTEST_ASSERT(m44_header(m44_quote, written, &header));
    offset = UAPI_ATTEST_QUOTE_HEADER_SIZE + header.ak_public_size +
             header.pcr_count * UAPI_ATTEST_PCR_BYTES;
    KTEST_ASSERT(m44_attest_nonce_matches(m44_quote + offset,
                                          header.quote_size, nonce, 32u));
    KTEST_ASSERT(!m44_attest_nonce_matches(m44_quote + offset,
                                           header.quote_size, other, 32u));
    KTEST_ASSERT(m44_header(m44_quote_second, other_written, &header));
    offset = UAPI_ATTEST_QUOTE_HEADER_SIZE + header.ak_public_size +
             header.pcr_count * UAPI_ATTEST_PCR_BYTES;
    KTEST_ASSERT(m44_attest_nonce_matches(m44_quote_second + offset,
                                          header.quote_size, other, 32u));
    KTEST_ASSERT(memcmp(m44_quote, m44_quote_second, written) != 0);

    KTEST_ASSERT(attest_quote(ATTEST_BACKEND_TEST, NULL, 1u, 1u << 7,
                              m44_quote, sizeof(m44_quote), &written) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(attest_quote(ATTEST_BACKEND_TEST, nonce, 0u, 1u << 7,
                              m44_quote, sizeof(m44_quote), &written) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(attest_quote(ATTEST_BACKEND_TEST, nonce,
                              UAPI_ATTEST_NONCE_MAX + 1u, 1u << 7, m44_quote,
                              sizeof(m44_quote), &written) == -UAPI_EINVAL);
    KTEST_ASSERT(attest_quote(ATTEST_BACKEND_TEST, nonce, 32u, 0u, m44_quote,
                              sizeof(m44_quote), &written) == -UAPI_EINVAL);
    KTEST_ASSERT(attest_quote(ATTEST_BACKEND_TEST, nonce, 32u,
                              1u << UAPI_ATTEST_PCR_MASK_BITS, m44_quote,
                              sizeof(m44_quote), &written) == -UAPI_EINVAL);
    KTEST_ASSERT(attest_quote(ATTEST_BACKEND_TEST, nonce, 32u, 0x1ffu,
                              m44_quote, sizeof(m44_quote), &written) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(attest_quote(ATTEST_BACKEND_TEST, nonce, 32u, 1u << 7,
                              m44_quote, 64u, &written) == -UAPI_ENOSPC);

    pr_info("m44: nonce sizes=1..%u replay_rejected=1 truncation_rejected=1",
            (unsigned int)UAPI_ATTEST_NONCE_MAX);
}

void m44_test_log_replay(void)
{
    const struct tpm_measurement_log *measure = tpm_get_measurement_log();
    const struct tpm_event_log_info *tcg2 = tpm_get_event_log_info();
    struct uapi_attest_meas_header header;
    struct uapi_attest_log_chunk chunk;
    uint8_t chain[UAPI_ATTEST_PCR_BYTES];
    size_t total = 0u;
    size_t offset = 0u;
    size_t written = 0u;

    KTEST_ASSERT(attest_log_total((enum attest_log_kind)ATTEST_LOG_KERNEL,
                                  &total) == 0);
    KTEST_ASSERT(total == sizeof(header) +
                          (size_t)measure->count *
                              sizeof(struct uapi_attest_meas_entry));
    KTEST_ASSERT(total <= sizeof(m44_measure_log));
    while (offset < total) {
        size_t expected = total - offset;

        if (expected > M44_LOG_CHUNK) {
            expected = M44_LOG_CHUNK;
        }
        KTEST_ASSERT(attest_log_read((enum attest_log_kind)ATTEST_LOG_KERNEL,
                                     offset, m44_quote, expected +
                                         UAPI_ATTEST_LOG_HEADER_SIZE,
                                     &written) == 0);
        KTEST_ASSERT(written == expected + UAPI_ATTEST_LOG_HEADER_SIZE);
        memcpy(&chunk, m44_quote, sizeof(chunk));
        KTEST_ASSERT(chunk.magic == UAPI_ATTEST_LOG_MAGIC);
        KTEST_ASSERT(chunk.version == UAPI_ATTEST_LOG_VERSION);
        KTEST_ASSERT(chunk.kind == UAPI_ATTEST_LOG_KIND_KERNEL);
        KTEST_ASSERT(chunk.total == total);
        KTEST_ASSERT(chunk.offset == offset);
        KTEST_ASSERT(chunk.size == expected);
        KTEST_ASSERT(chunk.flags ==
                     ((measure->tpm_backed ? UAPI_ATTEST_MEAS_FLAG_TPM_BACKED
                                           : 0u) |
                      (measure->replayed ? UAPI_ATTEST_MEAS_FLAG_REPLAYED
                                         : 0u) |
                      (measure->pcr_match ? UAPI_ATTEST_MEAS_FLAG_PCR_MATCH
                                          : 0u)));
        memcpy(m44_measure_log + offset,
               m44_quote + UAPI_ATTEST_LOG_HEADER_SIZE, expected);
        offset += expected;
    }
    KTEST_ASSERT(offset == total);
    memcpy(&header, m44_measure_log, sizeof(header));
    KTEST_ASSERT(header.magic == UAPI_ATTEST_MEAS_LOG_MAGIC);
    KTEST_ASSERT(header.version == UAPI_ATTEST_MEAS_LOG_VERSION);
    KTEST_ASSERT(header.entry_size == UAPI_ATTEST_MEAS_ENTRY_SIZE);
    KTEST_ASSERT(header.count == measure->count);
    KTEST_ASSERT(header.module_measurements == measure->module_measurements);
    KTEST_ASSERT(memcmp(header.initial, measure->initial,
                        UAPI_ATTEST_PCR_BYTES) == 0);
    KTEST_ASSERT(memcmp(header.final, measure->final,
                        UAPI_ATTEST_PCR_BYTES) == 0);

    memcpy(chain, header.initial, sizeof(chain));
    for (uint32_t i = 0u; i < header.count; i++) {
        struct uapi_attest_meas_entry entry;
        struct sha256_context context;

        memcpy(&entry,
               m44_measure_log + sizeof(header) +
                   (size_t)i * sizeof(entry),
               sizeof(entry));
        KTEST_ASSERT(entry.label_length <= UAPI_ATTEST_MEAS_LABEL_MAX);
        KTEST_ASSERT(entry.data_length <= UAPI_ATTEST_MEAS_DATA_MAX);
        sha256_init(&context);
        sha256_update(&context, chain, sizeof(chain));
        sha256_update(&context, entry.digest, sizeof(entry.digest));
        sha256_final(&context, chain);
        KTEST_ASSERT(memcmp(chain, entry.chain, sizeof(chain)) == 0);
    }
    KTEST_ASSERT(memcmp(chain, header.final, sizeof(chain)) == 0);
    if (measure->pcr_match && m44_tpm_ready()) {
        uint8_t pcr[UAPI_ATTEST_PCR_BYTES];

        KTEST_ASSERT(tpm_pcr_read(10u, pcr) == 0);
        KTEST_ASSERT(memcmp(pcr, header.final, sizeof(pcr)) == 0);
    }

    /* A zero-size tail chunk and an out-of-range offset are both legal edges. */
    KTEST_ASSERT(attest_log_read((enum attest_log_kind)ATTEST_LOG_KERNEL,
                                 total, m44_quote,
                                 UAPI_ATTEST_LOG_HEADER_SIZE, &written) == 0);
    memcpy(&chunk, m44_quote, sizeof(chunk));
    KTEST_ASSERT(chunk.size == 0u && chunk.offset == total);
    KTEST_ASSERT(attest_log_read((enum attest_log_kind)ATTEST_LOG_KERNEL,
                                 total + 1u, m44_quote, 128u, &written) ==
                 -UAPI_EINVAL);

    KTEST_ASSERT(attest_log_total((enum attest_log_kind)ATTEST_LOG_TCG2,
                                  &total) == 0);
    KTEST_ASSERT(total == (tcg2->present ? tcg2->bytes : 0u));
    KTEST_ASSERT(total <= sizeof(m44_tcg2_log));
    offset = 0u;
    while (offset < total) {
        size_t expected = total - offset;
        size_t copied = 0u;

        if (expected > M44_LOG_CHUNK) {
            expected = M44_LOG_CHUNK;
        }
        KTEST_ASSERT(attest_log_read((enum attest_log_kind)ATTEST_LOG_TCG2,
                                     offset, m44_quote, expected +
                                         UAPI_ATTEST_LOG_HEADER_SIZE,
                                     &written) == 0);
        KTEST_ASSERT(written == expected + UAPI_ATTEST_LOG_HEADER_SIZE);
        memcpy(&chunk, m44_quote, sizeof(chunk));
        KTEST_ASSERT(chunk.magic == UAPI_ATTEST_LOG_MAGIC);
        KTEST_ASSERT(chunk.kind == UAPI_ATTEST_LOG_KIND_TCG2);
        KTEST_ASSERT(chunk.total == total && chunk.offset == offset &&
                     chunk.size == expected);
        KTEST_ASSERT(chunk.flags ==
                     ((tcg2->present ? 1u : 0u) |
                      (tcg2->parsed ? 2u : 0u)));
        KTEST_ASSERT(tpm_event_log_read(offset, m44_measure_log, expected,
                                        &copied) == 0);
        KTEST_ASSERT(copied == total);
        KTEST_ASSERT(memcmp(m44_measure_log,
                            m44_quote + UAPI_ATTEST_LOG_HEADER_SIZE,
                            expected) == 0);
        memcpy(m44_tcg2_log + offset,
               m44_quote + UAPI_ATTEST_LOG_HEADER_SIZE, expected);
        offset += expected;
    }
    if (tcg2->present) {
        uint8_t replay[UAPI_ATTEST_PCR_BYTES];
        uint8_t pcr[UAPI_ATTEST_PCR_BYTES];

        KTEST_ASSERT(total > 0u);
        KTEST_ASSERT(tpm_replay_pcr(8u, replay));
        if (m44_tpm_ready() && tpm_pcr_read(8u, pcr) == 0) {
            KTEST_ASSERT(memcmp(replay, pcr, sizeof(replay)) == 0);
        }
        KTEST_ASSERT(tpm_replay_pcr(9u, replay));
        if (m44_tpm_ready() && tpm_pcr_read(9u, pcr) == 0) {
            KTEST_ASSERT(memcmp(replay, pcr, sizeof(replay)) == 0);
        }
    } else {
        KTEST_ASSERT(!tcg2->parsed || tcg2->records == 0u);
    }

    KTEST_ASSERT(attest_log_read((enum attest_log_kind)ATTEST_LOG_KERNEL,
                                 0u, m44_quote, UAPI_ATTEST_LOG_HEADER_SIZE -
                                     1u, &written) == -UAPI_EINVAL);
    KTEST_ASSERT(attest_log_total((enum attest_log_kind)7, &total) ==
                 -UAPI_EINVAL);

    pr_info("m44: log entries=%u modules=%u kernel_bytes=%llu tcg2_bytes=%llu replay=%s",
            (unsigned int)header.count,
            (unsigned int)header.module_measurements,
            (unsigned long long)(sizeof(header) +
                (size_t)header.count * sizeof(struct uapi_attest_meas_entry)),
            (unsigned long long)(tcg2->present ? tcg2->bytes : 0u),
            (measure->replayed ? "ok" : "unavailable"));
}

void m44_test_denial(void)
{
    static const uint8_t nonce[16] = {0};
    const struct attest_stats *stats;
    uint64_t audit_start = audit_sequence();
    uint64_t denials;
    size_t written = 0u;
    int status;

    stats = attest_get_stats();
    KTEST_ASSERT(stats != NULL);

    KTEST_ASSERT(attest_quote(ATTEST_BACKEND_TEST, nonce, sizeof(nonce),
                              0u, m44_quote, sizeof(m44_quote), &written) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(attest_quote(ATTEST_BACKEND_TEST, nonce, sizeof(nonce),
                              1u << 7, NULL, sizeof(m44_quote), &written) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(attest_quote(ATTEST_BACKEND_TEST, nonce, sizeof(nonce),
                              1u << 7, m44_quote, sizeof(m44_quote), NULL) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(attest_quote((enum attest_backend)9, nonce, sizeof(nonce),
                              1u << 7, m44_quote, sizeof(m44_quote),
                              &written) == -UAPI_EINVAL);

#if CONFIG_SELFTEST
    attest_test_set_fail_mode(1u);
    KTEST_ASSERT(attest_quote(ATTEST_BACKEND_TPM, nonce, sizeof(nonce),
                              1u << 7, m44_quote, sizeof(m44_quote),
                              &written) == -UAPI_ENODEV);
    attest_test_set_fail_mode(2u);
    KTEST_ASSERT(attest_quote(ATTEST_BACKEND_TPM, nonce, sizeof(nonce),
                              1u << 7, m44_quote, sizeof(m44_quote),
                              &written) == -UAPI_EIO);
    attest_test_set_fail_mode(0u);
#endif

    if (!m44_tpm_ready()) {
        KTEST_ASSERT(attest_quote(ATTEST_BACKEND_TPM, nonce, sizeof(nonce),
                                  1u << 7, m44_quote, sizeof(m44_quote),
                                  &written) == -UAPI_ENODEV);
    }

    /* The syscall ABI always selects the TPM backend; the test backend is not
     * reachable from ring 3. */
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_ATTEST_QUOTE, 0u, 16u, 1u << 7,
                                0u, 0u, 0u) == -UAPI_EINVAL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_ATTEST_QUOTE, USER_IMAGE_BASE, 0u,
                                1u << 7, USER_IMAGE_BASE, 4096u, 0u) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_ATTEST_QUOTE, USER_IMAGE_BASE, 16u,
                                1u << 7, 0u, 4096u, 0u) == -UAPI_EINVAL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_ATTEST_QUOTE, USER_IMAGE_BASE, 16u,
                                1u << 7, USER_IMAGE_BASE, 4096u, 0u) ==
                 -UAPI_EFAULT);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_ATTEST_QUOTE, USER_IMAGE_BASE, 16u,
                                1u << 7, USER_IMAGE_BASE, 4096u, 1u) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_ATTEST_LOG, 7u, 0u, 0u, 0u, 0u,
                                0u) == -UAPI_EINVAL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_ATTEST_LOG,
                                UAPI_ATTEST_LOG_KIND_KERNEL, 0u, 0u, 0u,
                                4096u, 0u) == -UAPI_EINVAL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_ATTEST_LOG,
                                UAPI_ATTEST_LOG_KIND_KERNEL, 0u,
                                USER_IMAGE_BASE, 4096u, 0u, 0u) ==
                 -UAPI_EFAULT);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_ATTEST_LOG,
                                UAPI_ATTEST_LOG_KIND_KERNEL, 0u, 0u, 0u,
                                1u, 0u) == -UAPI_EINVAL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_ATTEST_LOG,
                                UAPI_ATTEST_LOG_KIND_TCG2, 0u, 0u, 0u, 0u,
                                0u) >= 0);

    status = attest_quote(ATTEST_BACKEND_TEST, nonce, sizeof(nonce),
                          1u << 7, m44_quote, sizeof(m44_quote) - 1u,
                          &written);
    KTEST_ASSERT(status == 0 || status == -UAPI_ENOSPC);
    KTEST_ASSERT(attest_quote(ATTEST_BACKEND_TEST, nonce, sizeof(nonce),
                              1u << 7, m44_quote, 64u, &written) ==
                 -UAPI_ENOSPC);
    denials = m44_audit_count(audit_start, AUDIT_TYPE_ATTEST_DENIED,
                              -UAPI_EACCES);
    KTEST_ASSERT(denials >= 6u);
    KTEST_ASSERT(stats->denials >= denials);
    KTEST_ASSERT(stats->quote_failures >= 1u);

    pr_info("m44: denial no_tpm=%u injected=2 syscall=6 audited=%llu",
            m44_tpm_ready() ? 0u : 1u, (unsigned long long)denials);
}

void m44_test_syscall_table(void)
{
    struct uapi_spec_info info;
    const struct syscall_stats *stats = syscall_get_stats();

    KTEST_ASSERT(UAPI_SYS_ATTEST_QUOTE == 74u);
    KTEST_ASSERT(UAPI_SYS_ATTEST_LOG == 75u);
    KTEST_ASSERT(UAPI_SYSCALL_M44_MAX == 75u);
    KTEST_ASSERT(UAPI_SYSCALL_M45_MAX == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M43_MAX == 73u);
    KTEST_ASSERT(UAPI_SYSCALL_M42_MAX == 73u);
    KTEST_ASSERT(UAPI_SYSCALL_M41_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M24_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M40_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M22_MAX == UAPI_SYS_AUDIT_STREAM);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_ATTEST_QUOTE));
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_ATTEST_LOG));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_ATTEST_QUOTE),
                        "attest_quote") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_ATTEST_LOG),
                        "attest_log") == 0);
    KTEST_ASSERT(syscall_handler_address(UAPI_SYS_ATTEST_QUOTE) != 0u);
    KTEST_ASSERT(syscall_handler_address(UAPI_SYS_ATTEST_LOG) != 0u);
    KTEST_ASSERT(stats != NULL);

    KTEST_ASSERT(UAPI_ATTEST_QUOTE_HEADER_SIZE == 176u);
    KTEST_ASSERT(UAPI_ATTEST_LOG_HEADER_SIZE == 40u);
    KTEST_ASSERT(UAPI_ATTEST_MEAS_ENTRY_SIZE == 248u);
    KTEST_ASSERT(UAPI_ATTEST_NONCE_MAX == 64u);
    KTEST_ASSERT(UAPI_ATTEST_PCR_MAX == 8u);
    KTEST_ASSERT(UAPI_ATTEST_LOG_CHUNK_MAX == 4096u);
    KTEST_ASSERT(AUDIT_TYPE_ATTEST_QUOTE == 50u);
    KTEST_ASSERT(AUDIT_TYPE_ATTEST_DENIED == 51u);
    KTEST_ASSERT(strcmp(attest_backend_name(ATTEST_BACKEND_TPM), "tpm") == 0);
    KTEST_ASSERT(strcmp(attest_backend_name(ATTEST_BACKEND_TEST), "test") ==
                 0u);
    KTEST_ASSERT(speculation_fill_info(&info, UAPI_SPEC_SSBD_AUTO));
    KTEST_ASSERT(info.abi_max == UAPI_SYSCALL_M45_MAX);

    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0u);
    }

    pr_info("m44: syscall table count=%u abi=%u frozen=%u attest=%u/%u audit=%u/%u",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX,
            (unsigned int)UAPI_SYSCALL_M41_MAX,
            (unsigned int)UAPI_SYS_ATTEST_QUOTE,
            (unsigned int)UAPI_SYS_ATTEST_LOG,
            (unsigned int)AUDIT_TYPE_ATTEST_QUOTE,
            (unsigned int)AUDIT_TYPE_ATTEST_DENIED);
}
