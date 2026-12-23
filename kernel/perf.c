#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/log.h>
#include <kernel/perf.h>
#include <kernel/printf.h>
#include <kernel/string.h>

struct perf_probe {
    bool present;
    uint32_t count;
    uint64_t samples[PERF_MAX_SAMPLES];
};

static struct perf_probe probes[PERF_PROBE_COUNT];
static uint64_t boot_start_tsc;
static bool boot_started;
static uint64_t selftest_start_tsc;
static bool selftest_started;

static const char *const probe_names[PERF_PROBE_COUNT] = {
    "boot_to_idle",
    "selftest",
    "getpid",
    "fork",
    "futex",
    "vfs",
    "tmpfs",
    "tcp",
    "block",
};

static bool perf_probe_valid(enum perf_probe_id id)
{
    return (uint32_t)id < PERF_PROBE_COUNT;
}

static uint64_t perf_tsc_delta(uint64_t start_tsc)
{
    uint64_t now = cpu_read_tsc();

    if (now < start_tsc) {
        return 0u;
    }
    return now - start_tsc;
}

uint64_t perf_tsc_frequency(void)
{
    uint64_t frequency = boot_tsc_frequency();

    if (frequency != 0u) {
        return frequency;
    }
    frequency = cpu_get_info()->tsc_frequency;
    if (frequency != 0u) {
        return frequency;
    }
    return 1000000000ull;
}

const char *perf_tsc_source(void)
{
    if (boot_tsc_frequency() != 0u) {
        return "limine";
    }
    if (cpu_get_info()->tsc_frequency != 0u) {
        return "cpu";
    }
    return "default";
}

uint64_t perf_tsc_to_ns(uint64_t cycles)
{
    uint64_t frequency = perf_tsc_frequency();
    uint64_t whole;
    uint64_t remainder;
    uint64_t nanoseconds;
    uint64_t fraction;

    if (cycles == 0u) {
        return 0u;
    }
    if (frequency == 0u) {
        return cycles;
    }
    whole = cycles / frequency;
    remainder = cycles % frequency;
    if (whole > (UINT64_MAX - 999999999ull) / 1000000000ull) {
        return UINT64_MAX;
    }
    nanoseconds = whole * 1000000000ull;
    /*
     * Split the fractional scaling when the frequency is unusually high so
     * remainder * 1e9 cannot overflow the 64-bit multiplier.
     */
    if (frequency > 10000000000ull) {
        fraction = ((remainder / 1000u) * 1000000ull) /
                   (frequency / 1000u);
    } else {
        fraction = (remainder * 1000000000ull) / frequency;
    }
    if (nanoseconds > UINT64_MAX - fraction) {
        return UINT64_MAX;
    }
    return nanoseconds + fraction;
}

static const char *perf_firmware_cell(void)
{
    const char *firmware = boot_firmware_name();

    if (strcmp(firmware, "BIOS") == 0) {
        return "bios";
    }
    if (strcmp(firmware, "UEFI32") == 0 ||
        strcmp(firmware, "UEFI64") == 0) {
        return "uefi";
    }
    if (strcmp(firmware, "SBI") == 0) {
        return "sbi";
    }
    return "unknown";
}

void perf_cell_name(char *buffer, size_t size)
{
    if (buffer == NULL || size == 0u) {
        return;
    }
    (void)ksnprintf(buffer, size, "%s-%s", perf_firmware_cell(),
                    cpu_hypervisor_name());
}

void perf_boot_start(void)
{
    boot_start_tsc = cpu_read_tsc();
    boot_started = true;
}

void perf_boot_idle_report(void)
{
    if (!boot_started) {
        return;
    }
    (void)perf_probe_record_tsc(PERF_PROBE_BOOT_TO_IDLE, boot_start_tsc);
    boot_started = false;
    /*
     * The long boot banner before this point may be truncated at the log
     * line-buffer boundary without a trailing newline; start the report on a
     * fresh line so each [PERF] record remains a standalone line.
     */
    kprintf("\n");
    perf_report();
}

void perf_selftest_start(void)
{
    selftest_start_tsc = cpu_read_tsc();
    selftest_started = true;
}

void perf_selftest_finish(void)
{
    if (!selftest_started) {
        return;
    }
    (void)perf_probe_record_tsc(PERF_PROBE_SELFTEST, selftest_start_tsc);
    selftest_started = false;
}

const char *perf_probe_name(enum perf_probe_id id)
{
    if (!perf_probe_valid(id)) {
        return "invalid";
    }
    return probe_names[id];
}

bool perf_probe_record(enum perf_probe_id id, uint64_t elapsed_ns)
{
    struct perf_probe *probe;

    if (!perf_probe_valid(id)) {
        return false;
    }
    probe = &probes[id];
    if (probe->count >= PERF_MAX_SAMPLES) {
        return false;
    }
    probe->samples[probe->count++] = elapsed_ns;
    probe->present = true;
    return true;
}

bool perf_probe_record_tsc(enum perf_probe_id id, uint64_t start_tsc)
{
    return perf_probe_record(id, perf_tsc_to_ns(perf_tsc_delta(start_tsc)));
}

void perf_probe_reset(enum perf_probe_id id)
{
    if (!perf_probe_valid(id)) {
        return;
    }
    memset(&probes[id], 0, sizeof(probes[id]));
}

bool perf_probe_available(enum perf_probe_id id)
{
    if (!perf_probe_valid(id)) {
        return false;
    }
    return probes[id].present && probes[id].count != 0u;
}

static void perf_sort(uint64_t *values, uint32_t count)
{
    for (uint32_t i = 1u; i < count; i++) {
        uint64_t value = values[i];
        uint32_t j = i;

        while (j > 0u && values[j - 1u] > value) {
            values[j] = values[j - 1u];
            j--;
        }
        values[j] = value;
    }
}

bool perf_probe_stats(enum perf_probe_id id, struct perf_stats *result)
{
    uint64_t sorted[PERF_MAX_SAMPLES];
    const struct perf_probe *probe;
    uint32_t count;
    uint32_t p95_index;
    uint64_t median;

    if (result == NULL || !perf_probe_valid(id)) {
        return false;
    }
    probe = &probes[id];
    if (!probe->present || probe->count == 0u) {
        return false;
    }
    count = probe->count;
    memcpy(sorted, probe->samples, (size_t)count * sizeof(sorted[0]));
    perf_sort(sorted, count);
    if ((count & 1u) != 0u) {
        median = sorted[count / 2u];
    } else {
        uint64_t lower = sorted[count / 2u - 1u];
        uint64_t upper = sorted[count / 2u];

        median = lower / 2u + upper / 2u + (lower % 2u + upper % 2u) / 2u;
    }
    p95_index = ((count * 95u) + 99u) / 100u;
    if (p95_index == 0u) {
        p95_index = 1u;
    }
    if (p95_index > count) {
        p95_index = count;
    }
    result->samples = count;
    result->min_ns = sorted[0];
    result->max_ns = sorted[count - 1u];
    result->median_ns = median;
    result->p95_ns = sorted[p95_index - 1u];
    return true;
}

uint32_t perf_probe_available_count(void)
{
    uint32_t count = 0u;

    for (uint32_t id = 0u; id < PERF_PROBE_COUNT; id++) {
        if (perf_probe_available((enum perf_probe_id)id)) {
            count++;
        }
    }
    return count;
}

bool perf_budget_check(const struct perf_stats *stats,
                       const struct perf_budget *budget)
{
    if (stats == NULL || budget == NULL || stats->samples == 0u) {
        return false;
    }
    if (budget->median_ns == 0u || budget->p95_ns == 0u) {
        return false;
    }
    return stats->median_ns <= budget->median_ns &&
           stats->p95_ns <= budget->p95_ns;
}

bool perf_report_line(enum perf_probe_id id, char *buffer, size_t size)
{
    struct perf_stats stats;
    char cell[PERF_CELL_MAX];
    int written;

    if (buffer == NULL || size == 0u || !perf_probe_stats(id, &stats)) {
        return false;
    }
    perf_cell_name(cell, sizeof(cell));
    written = ksnprintf(
        buffer, size,
        "{\"cell\":\"%s\",\"max_ns\":%llu,\"median_ns\":%llu,"
        "\"min_ns\":%llu,\"p95_ns\":%llu,\"probe\":\"%s\","
        "\"samples\":%u,\"schema\":%u,\"source\":\"%s\",\"unit\":\"ns\"}",
        cell, (unsigned long long)stats.max_ns,
        (unsigned long long)stats.median_ns,
        (unsigned long long)stats.min_ns,
        (unsigned long long)stats.p95_ns, perf_probe_name(id),
        (unsigned int)stats.samples, (unsigned int)PERF_SCHEMA,
        perf_tsc_source());
    return written > 0 && (size_t)written < size;
}

bool perf_aggregate_line(char *buffer, size_t size)
{
    struct perf_stats stats;
    char cell[PERF_CELL_MAX];
    uint64_t boot_ns = 0u;
    uint64_t selftest_ns = 0u;
    int written;

    if (buffer == NULL || size == 0u) {
        return false;
    }
    perf_cell_name(cell, sizeof(cell));
    if (perf_probe_stats(PERF_PROBE_BOOT_TO_IDLE, &stats)) {
        boot_ns = stats.median_ns;
    }
    if (perf_probe_stats(PERF_PROBE_SELFTEST, &stats)) {
        selftest_ns = stats.median_ns;
    }
    written = ksnprintf(
        buffer, size,
        "perf: schema=%u cell=%s source=%s freq_hz=%llu probes=%u "
        "boot_to_idle_ns=%llu selftest_ns=%llu",
        (unsigned int)PERF_SCHEMA, cell, perf_tsc_source(),
        (unsigned long long)perf_tsc_frequency(),
        (unsigned int)perf_probe_available_count(),
        (unsigned long long)boot_ns, (unsigned long long)selftest_ns);
    return written > 0 && (size_t)written < size;
}

void perf_report(void)
{
    char line[PERF_LINE_MAX];

    for (uint32_t id = 0u; id < PERF_PROBE_COUNT; id++) {
        if (!perf_probe_available((enum perf_probe_id)id)) {
            continue;
        }
        if (!perf_report_line((enum perf_probe_id)id, line, sizeof(line))) {
            pr_error("perf: failed to format probe %s",
                     perf_probe_name((enum perf_probe_id)id));
            continue;
        }
        kprintf("[PERF] %s\n", line);
    }
    if (!perf_aggregate_line(line, sizeof(line))) {
        pr_error("perf: failed to format aggregate report");
        return;
    }
    kprintf("%s\n", line);
}
