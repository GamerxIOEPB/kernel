#ifndef KERNEL_COVERAGE_H
#define KERNEL_COVERAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/boot.h>
#include <kernel/compiler.h>
#include <kernel/config.h>

/*
 * M52 basic-block coverage. COVERAGE=1 builds compile every C translation unit
 * with GCC's -fsanitize-coverage=trace-pc instrumentation. The collector keeps
 * normalized (range, offset) keys so a report is identical across KASLR
 * slides. Each CPU owns a bounded probe table; the serial dump merges those
 * tables, sorts the records, and checksums the emitted payload.
 */
/*
 * Every collector entry point is exempt from both function-entry and trace-pc
 * instrumentation. The collector must not observe itself, and the callback can
 * run before the bootstrap per-CPU guard exists.
 */
#define COVERAGE_API \
    __attribute__((no_sanitize_coverage)) KERNEL_NO_INSTRUMENT

#define COVERAGE_DUMP_MAGIC   0x4D3532434F564552ull /* "M52COVER" */
#define COVERAGE_DUMP_VERSION 1u

#define COVERAGE_MAX_MODULES        16u
#define COVERAGE_RANGE_NAME_MAX     32u
#if CONFIG_COVERAGE
#define COVERAGE_PC_CAPACITY        65536u
#define COVERAGE_EDGE_CAPACITY      65536u
#define COVERAGE_DUMP_PC_CAPACITY   65536u
#define COVERAGE_DUMP_EDGE_CAPACITY 131072u
#define COVERAGE_GLOBAL_EDGE_BITS   262144u
#else
/*
 * The collector is inactive outside COVERAGE=1. Keep its compiled tables
 * minimal so the ordinary self-test and release images do not grow by the
 * multi-megabyte collector budget.
 */
#define COVERAGE_PC_CAPACITY        4u
#define COVERAGE_EDGE_CAPACITY      4u
#define COVERAGE_DUMP_PC_CAPACITY   4u
#define COVERAGE_DUMP_EDGE_CAPACITY 4u
#define COVERAGE_GLOBAL_EDGE_BITS   64u
#endif
#define COVERAGE_DUMP_PCS_PER_LINE  12u
#define COVERAGE_DUMP_EDGES_PER_LINE 8u
#define COVERAGE_RANGE_SHIFT        56u
#define COVERAGE_OFFSET_MASK        ((1ull << COVERAGE_RANGE_SHIFT) - 1ull)

struct coverage_stats {
    bool active;
    uint32_t cpus;
    uint32_t ranges;
    uint64_t runtime_base;
    uint64_t hits;
    uint64_t pcs;
    uint64_t edges;
    uint64_t unique_edges;
    uint64_t lost_pcs;
    uint64_t lost_edges;
    uint64_t suppressed;
};

struct coverage_range_info {
    bool active;
    uint32_t id;
    char name[COVERAGE_RANGE_NAME_MAX];
    uint64_t start;
    uint64_t end;
    uint64_t pcs;
    uint64_t edges;
    uint64_t hits;
};

struct coverage_dump_info {
    bool valid;
    uint64_t magic;
    uint32_t version;
    char build_id[32];
    uint64_t runtime_base;
    uint64_t ranges;
    uint64_t pcs;
    uint64_t edges;
    uint64_t chunks;
    uint64_t lost_pcs;
    uint64_t lost_edges;
    uint64_t checksum;
};

COVERAGE_API bool coverage_init(void);
COVERAGE_API void coverage_report(void);
COVERAGE_API void coverage_dump(void);

COVERAGE_API bool coverage_active(void);
COVERAGE_API void coverage_stats_get(struct coverage_stats *stats);
COVERAGE_API uint64_t coverage_pc_count(void);
COVERAGE_API uint64_t coverage_edge_count(void);
COVERAGE_API uint64_t coverage_unique_edge_count(void);
COVERAGE_API uint32_t coverage_range_count(void);
COVERAGE_API uint32_t coverage_module_count(void);
COVERAGE_API bool coverage_range_info(uint32_t id, struct coverage_range_info *info);
COVERAGE_API bool coverage_module_stats(const char *name, struct coverage_range_info *info);
COVERAGE_API bool coverage_dump_info(struct coverage_dump_info *info);

COVERAGE_API uint64_t coverage_key(uint32_t range, uint64_t offset);
COVERAGE_API uint64_t coverage_normalize_address(uintptr_t address);
COVERAGE_API uint64_t coverage_normalize_for_base(uintptr_t address, uintptr_t runtime_base);
COVERAGE_API uintptr_t coverage_rebase_key(uint64_t key, uintptr_t runtime_base);
COVERAGE_API uint64_t coverage_edge_hits(uint64_t from, uint64_t to);
COVERAGE_API bool coverage_test_record_edge(uint64_t from, uint64_t to);
COVERAGE_API bool coverage_recursion_probe(uint32_t *cpu, uint64_t *before, uint64_t *after);

COVERAGE_API void coverage_register_module(const char *name, uintptr_t start, uintptr_t end);
COVERAGE_API void coverage_unregister_module(const char *name);

/*
 * GCC calls this at every instrumented basic block. It must never be compiled
 * with sanitizer coverage, function-entry instrumentation, or a stack canary:
 * the first calls happen before the bootstrap %fs guard exists.
 */
void __sanitizer_cov_trace_pc(void)
    KERNEL_NOINLINE KERNEL_NO_INSTRUMENT KERNEL_NO_STACK_PROTECTOR
    __attribute__((no_sanitize_coverage));

#endif /* KERNEL_COVERAGE_H */
