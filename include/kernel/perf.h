#ifndef KERNEL_PERF_H
#define KERNEL_PERF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * M54 performance probes. The kernel records nanosecond samples derived from
 * the calibrated TSC, reports median/p95/sample count with the firmware and
 * accelerator cell identity, and exposes deterministic budget comparisons.
 * These numbers are regression alarms for the recorded tree and host, not a
 * hardware benchmark or a universal performance guarantee.
 */

#define PERF_SCHEMA 1u
#define PERF_MAX_PROBES 9u
#define PERF_MAX_SAMPLES 64u
#define PERF_NAME_MAX 20u
#define PERF_CELL_MAX 24u
#define PERF_SOURCE_MAX 16u
#define PERF_LINE_MAX 512u

enum perf_probe_id {
    PERF_PROBE_BOOT_TO_IDLE = 0,
    PERF_PROBE_SELFTEST,
    PERF_PROBE_GETPID,
    PERF_PROBE_FORK,
    PERF_PROBE_FUTEX,
    PERF_PROBE_VFS,
    PERF_PROBE_TMPFS,
    PERF_PROBE_TCP,
    PERF_PROBE_BLOCK,
    PERF_PROBE_COUNT
};

struct perf_stats {
    uint32_t samples;
    uint64_t min_ns;
    uint64_t max_ns;
    uint64_t median_ns;
    uint64_t p95_ns;
};

struct perf_budget {
    uint64_t median_ns;
    uint64_t p95_ns;
};

/* Boot and self-test phase timing hooks. */
void perf_boot_start(void);
void perf_boot_idle_report(void);
void perf_selftest_start(void);
void perf_selftest_finish(void);

/* Calibrated TSC conversion and cell identity. */
uint64_t perf_tsc_frequency(void);
const char *perf_tsc_source(void);
uint64_t perf_tsc_to_ns(uint64_t cycles);
void perf_cell_name(char *buffer, size_t size);

/* Probe sample recording and lookup. */
const char *perf_probe_name(enum perf_probe_id id);
bool perf_probe_record(enum perf_probe_id id, uint64_t elapsed_ns);
bool perf_probe_record_tsc(enum perf_probe_id id, uint64_t start_tsc);
void perf_probe_reset(enum perf_probe_id id);
bool perf_probe_available(enum perf_probe_id id);
bool perf_probe_stats(enum perf_probe_id id, struct perf_stats *result);
uint32_t perf_probe_available_count(void);

/* Deterministic synthetic budget evaluation and serial report formatting. */
bool perf_budget_check(const struct perf_stats *stats,
                       const struct perf_budget *budget);
bool perf_report_line(enum perf_probe_id id, char *buffer, size_t size);
bool perf_aggregate_line(char *buffer, size_t size);
void perf_report(void);

#endif /* KERNEL_PERF_H */
