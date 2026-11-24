#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <app.h>
#include <attest_probe.h>
#include <userlib.h>

#include <uapi/attest.h>

#define PROBE_QUOTE_MAX  4096u
#define PROBE_TCG2_MAX   (256u * 1024u)
#define PROBE_MEAS_MAX   (16u * 1024u)
#define PROBE_PCR_MASK   ((1u << 8) | (1u << 9) | (1u << 10))
#define PROBE_NONCE_SIZE 32u

static uint8_t probe_quote[PROBE_QUOTE_MAX];
static uint8_t probe_tcg2[PROBE_TCG2_MAX];
static uint8_t probe_measure[PROBE_MEAS_MAX];
static uint8_t probe_chunk[UAPI_ATTEST_LOG_CHUNK_MAX];
static struct attest_probe_bundle probe_bundle;

static size_t probe_strlen(const char *text)
{
    size_t length = 0u;

    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static long probe_print(const char *text)
{
    return user_write(UAPI_STDOUT_FILENO, text, probe_strlen(text));
}

static bool probe_write_all(int fd, const void *data, size_t size)
{
    const uint8_t *bytes = (const uint8_t *)data;
    size_t offset = 0u;

    while (offset < size) {
        long written = user_write(fd, bytes + offset, size - offset);

        if (written <= 0) {
            return false;
        }
        offset += (size_t)written;
    }
    return true;
}

static bool probe_write_file(const char *path, const void *data, size_t size)
{
    long fd = user_open(path, UAPI_O_CREAT | UAPI_O_TRUNC | UAPI_O_WRONLY,
                        0644);
    bool ok;

    if (fd < 0) {
        return false;
    }
    ok = probe_write_all((int)fd, data, size);
    if (ok && user_fsync((int)fd) != 0) {
        ok = false;
    }
    if (user_close((int)fd) != 0) {
        ok = false;
    }
    return ok;
}

static void probe_decimal(char *buffer, size_t *length, uint64_t value)
{
    char digits[24];
    size_t count = 0u;

    if (value == 0u) {
        buffer[(*length)++] = '0';
        return;
    }
    while (value != 0u && count < sizeof(digits)) {
        digits[count++] = (char)('0' + (value % 10u));
        value /= 10u;
    }
    while (count != 0u) {
        buffer[(*length)++] = digits[--count];
    }
}

static bool probe_write_report(long quote_result, long tcg2_total,
                               long measure_total, bool ok)
{
    char report[256];
    size_t length = 0u;

    static const char prefix[] = "attestprobe";
    static const char ok_text[] = " status=ok quote=";
    static const char fail_text[] = " status=fail quote=";
    static const char tcg2_text[] = " tcg2=";
    static const char measure_text[] = " measure=";
    static const char newline[] = "\n";
    const char *text = ok ? ok_text : fail_text;

    for (size_t i = 0u; i < sizeof(prefix) - 1u; i++) {
        report[length++] = prefix[i];
    }
    for (size_t i = 0u; i < probe_strlen(text); i++) {
        report[length++] = text[i];
    }
    probe_decimal(report, &length, quote_result < 0 ? 0u :
                  (uint64_t)quote_result);
    for (size_t i = 0u; i < sizeof(tcg2_text) - 1u; i++) {
        report[length++] = tcg2_text[i];
    }
    probe_decimal(report, &length, tcg2_total < 0 ? 0u :
                  (uint64_t)tcg2_total);
    for (size_t i = 0u; i < sizeof(measure_text) - 1u; i++) {
        report[length++] = measure_text[i];
    }
    probe_decimal(report, &length, measure_total < 0 ? 0u :
                  (uint64_t)measure_total);
    for (size_t i = 0u; i < sizeof(newline) - 1u; i++) {
        report[length++] = newline[i];
    }
    return probe_write_file("/m44/attest-report.txt", report, length);
}

static bool probe_read_chunk(uint32_t kind, uint64_t offset, uint8_t *output,
                             size_t *written)
{
    long result = user_attest_log(kind, offset, probe_chunk,
                                  sizeof(probe_chunk), 0u);
    struct uapi_attest_log_chunk chunk;

    if (result < (long)UAPI_ATTEST_LOG_HEADER_SIZE ||
        (size_t)result > sizeof(probe_chunk)) {
        return false;
    }
    for (size_t i = 0u; i < sizeof(chunk); i++) {
        ((uint8_t *)&chunk)[i] = probe_chunk[i];
    }
    if (chunk.magic != UAPI_ATTEST_LOG_MAGIC ||
        chunk.version != UAPI_ATTEST_LOG_VERSION || chunk.kind != kind ||
        chunk.offset != offset ||
        (size_t)result != UAPI_ATTEST_LOG_HEADER_SIZE + chunk.size) {
        return false;
    }
    for (size_t i = 0u; i < chunk.size; i++) {
        output[i] = probe_chunk[UAPI_ATTEST_LOG_HEADER_SIZE + i];
    }
    *written = chunk.size;
    return true;
}

static bool probe_read_log(uint32_t kind, uint8_t *buffer, size_t capacity,
                           size_t *total)
{
    long result = user_attest_log(kind, 0u, NULL, 0u, 0u);
    size_t offset = 0u;

    if (result < 0 || (size_t)result > capacity) {
        return false;
    }
    *total = (size_t)result;
    while (offset < *total) {
        size_t available = *total - offset;
        size_t written = 0u;

        if (available > UAPI_ATTEST_LOG_CHUNK_MAX -
                            UAPI_ATTEST_LOG_HEADER_SIZE) {
            available = UAPI_ATTEST_LOG_CHUNK_MAX -
                        UAPI_ATTEST_LOG_HEADER_SIZE;
        }
        if (!probe_read_chunk(kind, offset, buffer + offset, &written) ||
            written != available) {
            return false;
        }
        offset += written;
    }
    return true;
}

static void probe_make_nonce(uint8_t nonce[PROBE_NONCE_SIZE])
{
    uint32_t pid = (uint32_t)user_getpid();
    uint32_t tid = (uint32_t)user_gettid();

    for (uint32_t i = 0u; i < PROBE_NONCE_SIZE; i++) {
        nonce[i] = (uint8_t)(0xa5u + i * 37u + pid * 13u + tid * 7u +
                             (i << 1));
    }
    nonce[0] ^= 0x5au;
    nonce[PROBE_NONCE_SIZE - 1u] ^= (uint8_t)pid;
}

int user_main(long argc, char **argv)
{
    struct uapi_attest_quote_header header;
    size_t tcg2_total = 0u;
    size_t measure_total = 0u;
    size_t quote_total;
    long quote_result;
    bool ok;

    (void)argc;
    (void)argv;

    probe_print("attestprobe: requesting TPM quote and logs\n");
    probe_make_nonce(probe_bundle.nonce);
    probe_bundle.nonce_size = PROBE_NONCE_SIZE;
    probe_bundle.pcr_mask = PROBE_PCR_MASK;

    quote_result = user_attest_quote(probe_bundle.nonce,
                                     probe_bundle.nonce_size,
                                     probe_bundle.pcr_mask, probe_quote,
                                     sizeof(probe_quote), 0u);
    if (quote_result < (long)sizeof(header) ||
        (size_t)quote_result > sizeof(probe_quote)) {
        probe_print("attestprobe: quote syscall failed\n");
        (void)probe_write_report(quote_result, -1, -1, false);
        return 1;
    }
    quote_total = (size_t)quote_result;
    for (size_t i = 0u; i < sizeof(header); i++) {
        ((uint8_t *)&header)[i] = probe_quote[i];
    }
    if (header.magic != UAPI_ATTEST_QUOTE_MAGIC ||
        header.version != UAPI_ATTEST_QUOTE_VERSION ||
        header.size != quote_total || header.nonce_size != PROBE_NONCE_SIZE ||
        header.pcr_count == 0u ||
        header.pcr_count > UAPI_ATTEST_PCR_MAX) {
        probe_print("attestprobe: quote header invalid\n");
        (void)probe_write_report(quote_result, -1, -1, false);
        return 1;
    }

    ok = probe_read_log(UAPI_ATTEST_LOG_KIND_TCG2, probe_tcg2,
                        sizeof(probe_tcg2), &tcg2_total);
    if (!ok) {
        tcg2_total = 0u;
    }
    ok = probe_read_log(UAPI_ATTEST_LOG_KIND_KERNEL, probe_measure,
                        sizeof(probe_measure), &measure_total) && ok;
    if (measure_total == 0u) {
        ok = false;
    }

    probe_bundle.magic = ATTEST_PROBE_BUNDLE_MAGIC;
    probe_bundle.version = ATTEST_PROBE_BUNDLE_VERSION;
    probe_bundle.header_size = ATTEST_PROBE_BUNDLE_SIZE;
    probe_bundle.quote_size = (uint32_t)quote_total;
    probe_bundle.tcg2_size = (uint32_t)tcg2_total;
    probe_bundle.measure_size = (uint32_t)measure_total;
    probe_bundle.quote_flags = header.flags;
    probe_bundle.total_size = ATTEST_PROBE_BUNDLE_SIZE +
                               probe_bundle.quote_size +
                               probe_bundle.tcg2_size +
                               probe_bundle.measure_size;
    probe_bundle.status = ok ? 0u : 1u;

    if (!probe_write_file("/m44/quote.bin", probe_quote, quote_total) ||
        !probe_write_file("/m44/attest.bundle", &probe_bundle,
                          sizeof(probe_bundle))) {
        probe_print("attestprobe: bundle header write failed\n");
        return 1;
    }
    {
        long fd = user_open("/m44/attest.bundle", UAPI_O_WRONLY, 0);

        if (fd < 0) {
            return 1;
        }
        if (user_lseek((int)fd, (long)ATTEST_PROBE_BUNDLE_SIZE,
                       UAPI_SEEK_SET) != (long)ATTEST_PROBE_BUNDLE_SIZE ||
            !probe_write_all((int)fd, probe_quote, quote_total) ||
            (tcg2_total != 0u &&
             !probe_write_all((int)fd, probe_tcg2, tcg2_total)) ||
            (measure_total != 0u &&
             !probe_write_all((int)fd, probe_measure, measure_total)) ||
            user_fsync((int)fd) != 0 || user_close((int)fd) != 0) {
            probe_print("attestprobe: bundle data write failed\n");
            return 1;
        }
    }

    if (!probe_write_report((long)quote_total, (long)tcg2_total,
                            (long)measure_total, ok)) {
        return 1;
    }
    if (!ok) {
        probe_print("attestprobe: log retrieval failed\n");
        return 1;
    }
    probe_print("attestprobe: bundle written\n");
    return 0;
}
