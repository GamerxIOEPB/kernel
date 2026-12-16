#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/build_info.h>
#include <kernel/coverage.h>
#include <kernel/fb.h>
#include <kernel/fuzz.h>
#include <kernel/log.h>
#include <kernel/percpu.h>
#include <kernel/printf.h>
#include <kernel/string.h>

#if CONFIG_COVERAGE
#define COVERAGE_PC_INDEX_SIZE      131072u
#define COVERAGE_EDGE_INDEX_SIZE    262144u
#else
#define COVERAGE_PC_INDEX_SIZE      1u
#define COVERAGE_EDGE_INDEX_SIZE    1u
#endif
#define COVERAGE_PC_WAYS            4u
#define COVERAGE_EDGE_WAYS          4u
#define COVERAGE_PC_SETS            (COVERAGE_PC_CAPACITY / COVERAGE_PC_WAYS)
#define COVERAGE_EDGE_SETS          (COVERAGE_EDGE_CAPACITY / COVERAGE_EDGE_WAYS)
#define COVERAGE_LINE_SIZE          512u
#define COVERAGE_FNV_OFFSET      0xcbf29ce484222325ull
#define COVERAGE_FNV_PRIME       0x100000001b3ull

struct coverage_pc_record {
    uint64_t key;
    uint64_t hits;
};

struct coverage_edge_record {
    uint64_t from;
    uint64_t to;
    uint64_t hits;
    uint64_t reserved;
};

struct coverage_cpu {
    uint64_t hits;
    uint64_t suppressed;
    uint64_t lost_pcs;
    uint64_t lost_edges;
    uint64_t last_key;
    uint32_t last_range;
    uint32_t pc_cursor;
    uint32_t edge_cursor;
    uint8_t last_valid;
    uint8_t in_callback;
    uint8_t reserved[2];
    struct coverage_pc_record pcs[COVERAGE_PC_CAPACITY];
    struct coverage_edge_record edges[COVERAGE_EDGE_CAPACITY];
};

struct coverage_range {
    bool active;
    uint32_t id;
    uint64_t start;
    uint64_t end;
    char name[COVERAGE_RANGE_NAME_MAX];
};

static struct coverage_cpu cpu_state[KERNEL_MAX_CPUS];
static struct coverage_range ranges[1u + COVERAGE_MAX_MODULES];
static uint64_t global_edge_bits[COVERAGE_GLOBAL_EDGE_BITS / 64u];
static uint64_t global_unique_edges;
static uintptr_t kernel_start_address;
static uintptr_t kernel_end_address;
static uint32_t initialized_cpus;
static bool coverage_initialized;
static volatile bool coverage_ready;

static struct coverage_pc_record dump_pcs[COVERAGE_DUMP_PC_CAPACITY];
static struct coverage_edge_record dump_edges[COVERAGE_DUMP_EDGE_CAPACITY];
static uint32_t dump_pc_index[COVERAGE_PC_INDEX_SIZE];
static uint32_t dump_edge_index[COVERAGE_EDGE_INDEX_SIZE];
static struct coverage_dump_info last_dump;

extern char __kernel_start[];
extern char __kernel_end[];

#define COVERAGE_NO_TRACE COVERAGE_API

KERNEL_ALWAYS_INLINE COVERAGE_NO_TRACE uint32_t coverage_hash(uint64_t value)
{
    return (uint32_t)((value * 0x9e3779b97f4a7c15ull) >> 32);
}

KERNEL_ALWAYS_INLINE COVERAGE_NO_TRACE uint32_t coverage_callback_cpu(void)
{
    struct percpu *self;

    __asm__ volatile("movq %%gs:0, %0" : "=r"(self));
    if (self != NULL && self->index < KERNEL_MAX_CPUS) {
        return self->index;
    }
    return 0;
}

KERNEL_ALWAYS_INLINE COVERAGE_NO_TRACE
uint64_t coverage_make_key(uint32_t range, uint64_t offset)
{
    if (range >= 1u + COVERAGE_MAX_MODULES ||
        offset >= COVERAGE_OFFSET_MASK) {
        return 0;
    }
    return ((uint64_t)(range & 0xffu) << COVERAGE_RANGE_SHIFT) |
           ((offset + 1u) & COVERAGE_OFFSET_MASK);
}

KERNEL_ALWAYS_INLINE COVERAGE_NO_TRACE
bool coverage_decode_key(uint64_t key, uint32_t *range, uint64_t *offset)
{
    uint64_t encoded_offset = key & COVERAGE_OFFSET_MASK;

    if (key == 0u || encoded_offset == 0u) {
        return false;
    }
    if (range != NULL) {
        *range = (uint32_t)(key >> COVERAGE_RANGE_SHIFT);
    }
    if (offset != NULL) {
        *offset = encoded_offset - 1u;
    }
    return true;
}

KERNEL_ALWAYS_INLINE COVERAGE_NO_TRACE
uint64_t coverage_key_for_address(uintptr_t address)
{
    if (address >= kernel_start_address && address < kernel_end_address) {
        return coverage_make_key(0u,
                                 (uint64_t)(address - kernel_start_address));
    }

    for (uint32_t i = 1u; i < 1u + COVERAGE_MAX_MODULES; i++) {
        struct coverage_range *range = &ranges[i];

        if (!__atomic_load_n(&range->active, __ATOMIC_ACQUIRE)) {
            continue;
        }
        if (address >= range->start && address < range->end) {
            return coverage_make_key(i, (uint64_t)(address - range->start));
        }
    }
    return 0;
}

KERNEL_ALWAYS_INLINE COVERAGE_NO_TRACE
void coverage_record_pc(struct coverage_cpu *cpu, uint64_t key)
{
    uint32_t base =
        (coverage_hash(key) & (COVERAGE_PC_SETS - 1u)) * COVERAGE_PC_WAYS;

    for (uint32_t way = 0; way < COVERAGE_PC_WAYS; way++) {
        struct coverage_pc_record *record = &cpu->pcs[base + way];

        if (record->key == key) {
            record->hits++;
            return;
        }
    }
    for (uint32_t way = 0; way < COVERAGE_PC_WAYS; way++) {
        struct coverage_pc_record *record = &cpu->pcs[base + way];

        if (record->key == 0u) {
            record->key = key;
            record->hits = 1u;
            return;
        }
    }

    /*
     * The set is full: replace one way in round-robin order. The collector is
     * intentionally lossy under pressure, and the eviction is counted so the
     * dump never implies completeness.
     */
    struct coverage_pc_record *record =
        &cpu->pcs[base + (cpu->pc_cursor++ & (COVERAGE_PC_WAYS - 1u))];

    record->key = key;
    record->hits = 1u;
    cpu->lost_pcs++;
}

KERNEL_ALWAYS_INLINE COVERAGE_NO_TRACE
bool coverage_record_edge(struct coverage_cpu *cpu, uint64_t from, uint64_t to)
{
    uint64_t mixed = (uint64_t)coverage_hash(from ^ (to << 1));
    uint32_t base =
        ((uint32_t)mixed & (COVERAGE_EDGE_SETS - 1u)) * COVERAGE_EDGE_WAYS;

    for (uint32_t way = 0; way < COVERAGE_EDGE_WAYS; way++) {
        struct coverage_edge_record *record = &cpu->edges[base + way];

        if (record->from == from && record->to == to) {
            record->hits++;
            return false;
        }
    }

    /*
     * Only a newly inserted edge pays for the shared unique-edge bitmap.
     * Hot loops keep hitting their existing per-CPU record and avoid the
     * atomic read-modify-write entirely.
     */
    uint32_t bit = (uint32_t)mixed & (COVERAGE_GLOBAL_EDGE_BITS - 1u);
    uint64_t mask = 1ull << (bit & 63u);
    uint64_t word = bit >> 6;
    uint64_t old = __atomic_load_n(&global_edge_bits[word], __ATOMIC_RELAXED);
    bool is_new = false;

    if ((old & mask) == 0u) {
        old = __atomic_fetch_or(&global_edge_bits[word], mask,
                                __ATOMIC_RELAXED);
        if ((old & mask) == 0u) {
            is_new = true;
            __atomic_add_fetch(&global_unique_edges, 1u, __ATOMIC_RELAXED);
            fuzz_coverage_note_edge(from, to, (uint32_t)mixed);
        }
    }

    for (uint32_t way = 0; way < COVERAGE_EDGE_WAYS; way++) {
        struct coverage_edge_record *record = &cpu->edges[base + way];

        if (record->from == 0u) {
            record->from = from;
            record->to = to;
            record->hits = 1u;
            return is_new;
        }
    }

    struct coverage_edge_record *record =
        &cpu->edges[base + (cpu->edge_cursor++ & (COVERAGE_EDGE_WAYS - 1u))];

    record->from = from;
    record->to = to;
    record->hits = 1u;
    cpu->lost_edges++;
    return is_new;
}

void __sanitizer_cov_trace_pc(void)
{
    if (!__atomic_load_n(&coverage_ready, __ATOMIC_RELAXED)) {
        return;
    }

    uint32_t index = coverage_callback_cpu();
    struct coverage_cpu *cpu = &cpu_state[index];

    if (cpu->in_callback != 0u) {
        cpu->suppressed++;
        return;
    }

    cpu->in_callback = 1u;
    cpu->hits++;

    uintptr_t address = (uintptr_t)__builtin_return_address(0);
    uint64_t key = coverage_key_for_address(address);

    if (key != 0u) {
        uint32_t range = (uint32_t)(key >> COVERAGE_RANGE_SHIFT);

        coverage_record_pc(cpu, key);
        if (cpu->last_valid != 0u && cpu->last_key != key) {
            coverage_record_edge(cpu, cpu->last_key, key);
        }
        cpu->last_key = key;
        cpu->last_range = range;
        cpu->last_valid = 1u;
    }
    cpu->in_callback = 0u;
}

bool coverage_init(void)
{
#if !CONFIG_COVERAGE
    return true;
#else
    __atomic_store_n(&coverage_ready, false, __ATOMIC_RELEASE);
    kernel_start_address = (uintptr_t)__kernel_start;
    kernel_end_address = (uintptr_t)__kernel_end;

    if (kernel_end_address <= kernel_start_address) {
        return false;
    }

    memset(ranges, 0, sizeof(ranges));
    ranges[0].active = true;
    ranges[0].id = 0u;
    ranges[0].start = kernel_start_address;
    ranges[0].end = kernel_end_address;
    strlcpy(ranges[0].name, "kernel", sizeof(ranges[0].name));

    initialized_cpus = percpu_cpu_count();
    if (initialized_cpus == 0u || initialized_cpus > KERNEL_MAX_CPUS) {
        return false;
    }

    coverage_initialized = true;
    __atomic_store_n(&coverage_ready, true, __ATOMIC_RELEASE);
    return true;
#endif
}

bool coverage_active(void)
{
    return __atomic_load_n(&coverage_ready, __ATOMIC_RELAXED);
}

static void coverage_suspend(void)
{
    __atomic_store_n(&coverage_ready, false, __ATOMIC_RELEASE);
}

static void coverage_resume(void)
{
    if (coverage_initialized) {
        __atomic_store_n(&coverage_ready, true, __ATOMIC_RELEASE);
    }
}

void coverage_stats_get(struct coverage_stats *stats)
{
    if (stats == NULL) {
        return;
    }
    memset(stats, 0, sizeof(*stats));
    stats->active = coverage_active();
    stats->runtime_base = (uint64_t)kernel_start_address;
    stats->cpus = initialized_cpus;

    bool was_active = stats->active;

    if (was_active) {
        coverage_suspend();
    }
    for (uint32_t cpu = 0; cpu < initialized_cpus; cpu++) {
        struct coverage_cpu *state = &cpu_state[cpu];

        stats->hits += state->hits;
        stats->lost_pcs += state->lost_pcs;
        stats->lost_edges += state->lost_edges;
        stats->suppressed += state->suppressed;
        for (uint32_t i = 0; i < COVERAGE_PC_CAPACITY; i++) {
            if (state->pcs[i].key != 0u) {
                stats->pcs++;
            }
        }
        for (uint32_t i = 0; i < COVERAGE_EDGE_CAPACITY; i++) {
            if (state->edges[i].from != 0u) {
                stats->edges++;
            }
        }
    }
    stats->unique_edges =
        __atomic_load_n(&global_unique_edges, __ATOMIC_RELAXED);
    for (uint32_t i = 0; i < 1u + COVERAGE_MAX_MODULES; i++) {
        if (__atomic_load_n(&ranges[i].active, __ATOMIC_ACQUIRE)) {
            stats->ranges++;
        }
    }
    if (was_active) {
        coverage_resume();
    }
}

uint64_t coverage_pc_count(void)
{
    struct coverage_stats stats;

    coverage_stats_get(&stats);
    return stats.pcs;
}

uint64_t coverage_edge_count(void)
{
    struct coverage_stats stats;

    coverage_stats_get(&stats);
    return stats.edges;
}

uint64_t coverage_unique_edge_count(void)
{
    return __atomic_load_n(&global_unique_edges, __ATOMIC_RELAXED);
}

uint32_t coverage_range_count(void)
{
    uint32_t count = 0;

    for (uint32_t i = 0; i < 1u + COVERAGE_MAX_MODULES; i++) {
        if (__atomic_load_n(&ranges[i].active, __ATOMIC_ACQUIRE)) {
            count++;
        }
    }
    return count;
}

uint32_t coverage_module_count(void)
{
    uint32_t count = 0;

    for (uint32_t i = 1u; i < 1u + COVERAGE_MAX_MODULES; i++) {
        if (__atomic_load_n(&ranges[i].active, __ATOMIC_ACQUIRE)) {
            count++;
        }
    }
    return count;
}

static void coverage_range_stats(uint32_t id, struct coverage_range_info *info)
{
    memset(info, 0, sizeof(*info));
    info->id = id;
    strlcpy(info->name, ranges[id].name, sizeof(info->name));
    info->start = ranges[id].start;
    info->end = ranges[id].end;

    for (uint32_t cpu = 0; cpu < initialized_cpus; cpu++) {
        struct coverage_cpu *state = &cpu_state[cpu];

        for (uint32_t i = 0; i < COVERAGE_PC_CAPACITY; i++) {
            uint64_t key = state->pcs[i].key;

            if (key != 0u &&
                (uint32_t)(key >> COVERAGE_RANGE_SHIFT) == id) {
                info->pcs++;
                info->hits += state->pcs[i].hits;
            }
        }
        for (uint32_t i = 0; i < COVERAGE_EDGE_CAPACITY; i++) {
            uint64_t key = state->edges[i].from;

            if (key != 0u &&
                (uint32_t)(key >> COVERAGE_RANGE_SHIFT) == id) {
                info->edges++;
                info->hits += state->edges[i].hits;
            }
        }
    }
}

bool coverage_range_info(uint32_t id, struct coverage_range_info *info)
{
    if (info == NULL || id >= 1u + COVERAGE_MAX_MODULES ||
        !__atomic_load_n(&ranges[id].active, __ATOMIC_ACQUIRE)) {
        return false;
    }
    coverage_range_stats(id, info);
    info->active = true;
    return true;
}

bool coverage_module_stats(const char *name, struct coverage_range_info *info)
{
    if (name == NULL || info == NULL) {
        return false;
    }
    for (uint32_t i = 1u; i < 1u + COVERAGE_MAX_MODULES; i++) {
        if (!__atomic_load_n(&ranges[i].active, __ATOMIC_ACQUIRE)) {
            continue;
        }
        if (strcmp(ranges[i].name, name) == 0) {
            coverage_range_stats(i, info);
            info->active = true;
            return true;
        }
    }
    return false;
}

uint64_t coverage_key(uint32_t range, uint64_t offset)
{
    return coverage_make_key(range, offset);
}

uint64_t coverage_normalize_address(uintptr_t address)
{
    return coverage_key_for_address(address);
}

uint64_t coverage_normalize_for_base(uintptr_t address, uintptr_t runtime_base)
{
    if (address < runtime_base) {
        return 0;
    }
    return coverage_make_key(0u, (uint64_t)(address - runtime_base));
}

uintptr_t coverage_rebase_key(uint64_t key, uintptr_t runtime_base)
{
    uint32_t range = 0;
    uint64_t offset = 0;

    if (!coverage_decode_key(key, &range, &offset)) {
        return 0;
    }
    if (range == 0u) {
        return runtime_base + (uintptr_t)offset;
    }
    if (range >= 1u + COVERAGE_MAX_MODULES ||
        !__atomic_load_n(&ranges[range].active, __ATOMIC_ACQUIRE)) {
        return 0;
    }
    return (uintptr_t)(ranges[range].start + offset);
}

uint64_t coverage_edge_hits(uint64_t from, uint64_t to)
{
    uint64_t hits = 0;
    uint64_t mixed = coverage_hash(from ^ (to << 1));
    uint32_t base =
        ((uint32_t)mixed & (COVERAGE_EDGE_SETS - 1u)) * COVERAGE_EDGE_WAYS;

    for (uint32_t cpu = 0; cpu < initialized_cpus; cpu++) {
        struct coverage_cpu *state = &cpu_state[cpu];

        for (uint32_t way = 0; way < COVERAGE_EDGE_WAYS; way++) {
            struct coverage_edge_record *record = &state->edges[base + way];

            if (record->from == from && record->to == to) {
                hits += record->hits;
                break;
            }
        }
    }
    return hits;
}

bool coverage_test_record_edge(uint64_t from, uint64_t to)
{
    if (!coverage_active() || from == 0u || to == 0u) {
        return false;
    }
    struct coverage_cpu *cpu = &cpu_state[coverage_callback_cpu()];

    return coverage_record_edge(cpu, from, to);
}

bool coverage_recursion_probe(uint32_t *cpu, uint64_t *before, uint64_t *after)
{
    if (!coverage_active()) {
        return false;
    }

    uint32_t index = coverage_callback_cpu();
    uint64_t first = cpu_state[index].suppressed;

    cpu_state[index].in_callback = 1u;
    __sanitizer_cov_trace_pc();
    cpu_state[index].in_callback = 0u;
    uint64_t second = cpu_state[index].suppressed;

    if (cpu != NULL) {
        *cpu = index;
    }
    if (before != NULL) {
        *before = first;
    }
    if (after != NULL) {
        *after = second;
    }
    return second == first + 1u;
}

void coverage_register_module(const char *name, uintptr_t start, uintptr_t end)
{
    struct coverage_range *target = NULL;

    if (name == NULL || start >= end) {
        return;
    }
    for (uint32_t i = 1u; i < 1u + COVERAGE_MAX_MODULES; i++) {
        struct coverage_range *range = &ranges[i];

        if (__atomic_load_n(&range->active, __ATOMIC_ACQUIRE) &&
            strcmp(range->name, name) == 0) {
            target = range;
            break;
        }
    }
    if (target == NULL) {
        for (uint32_t i = 1u; i < 1u + COVERAGE_MAX_MODULES; i++) {
            if (!__atomic_load_n(&ranges[i].active, __ATOMIC_ACQUIRE)) {
                target = &ranges[i];
                break;
            }
        }
    }
    if (target == NULL) {
        return;
    }

    __atomic_store_n(&target->active, false, __ATOMIC_RELEASE);
    target->id = (uint32_t)(target - ranges);
    target->start = (uint64_t)start;
    target->end = (uint64_t)end;
    strlcpy(target->name, name, sizeof(target->name));
    __atomic_store_n(&target->active, true, __ATOMIC_RELEASE);
}

void coverage_unregister_module(const char *name)
{
    if (name == NULL) {
        return;
    }
    for (uint32_t i = 1u; i < 1u + COVERAGE_MAX_MODULES; i++) {
        struct coverage_range *range = &ranges[i];

        if (__atomic_load_n(&range->active, __ATOMIC_ACQUIRE) &&
            strcmp(range->name, name) == 0) {
            __atomic_store_n(&range->active, false, __ATOMIC_RELEASE);
            return;
        }
    }
}

static void coverage_append_pc(uint64_t key, uint64_t hits)
{
    uint32_t slot = coverage_hash(key) & (COVERAGE_PC_INDEX_SIZE - 1u);

    for (uint32_t probe = 0; probe < COVERAGE_PC_INDEX_SIZE; probe++) {
        uint32_t value = dump_pc_index[slot];

        if (value == 0u) {
            if (last_dump.pcs >= COVERAGE_DUMP_PC_CAPACITY) {
                last_dump.lost_pcs++;
                return;
            }
            dump_pcs[last_dump.pcs].key = key;
            dump_pcs[last_dump.pcs].hits = hits;
            last_dump.pcs++;
            dump_pc_index[slot] = (uint32_t)last_dump.pcs;
            return;
        }
        struct coverage_pc_record *record = &dump_pcs[value - 1u];

        if (record->key == key) {
            record->hits += hits;
            return;
        }
        slot = (slot + 1u) & (COVERAGE_PC_INDEX_SIZE - 1u);
    }
    last_dump.lost_pcs++;
}

static void coverage_append_edge(uint64_t from, uint64_t to, uint64_t hits)
{
    uint64_t mixed = coverage_hash(from ^ (to << 1));
    uint32_t slot = (uint32_t)mixed & (COVERAGE_EDGE_INDEX_SIZE - 1u);

    for (uint32_t probe = 0; probe < COVERAGE_EDGE_INDEX_SIZE; probe++) {
        uint32_t value = dump_edge_index[slot];

        if (value == 0u) {
            if (last_dump.edges >= COVERAGE_DUMP_EDGE_CAPACITY) {
                last_dump.lost_edges++;
                return;
            }
            dump_edges[last_dump.edges].from = from;
            dump_edges[last_dump.edges].to = to;
            dump_edges[last_dump.edges].hits = hits;
            last_dump.edges++;
            dump_edge_index[slot] = (uint32_t)last_dump.edges;
            return;
        }
        struct coverage_edge_record *record = &dump_edges[value - 1u];

        if (record->from == from && record->to == to) {
            record->hits += hits;
            return;
        }
        slot = (slot + 1u) & (COVERAGE_EDGE_INDEX_SIZE - 1u);
    }
    last_dump.lost_edges++;
}

static void coverage_collect_dump_records(void)
{
    memset(dump_pc_index, 0, sizeof(dump_pc_index));
    memset(dump_edge_index, 0, sizeof(dump_edge_index));
    memset(&last_dump, 0, sizeof(last_dump));
    last_dump.magic = COVERAGE_DUMP_MAGIC;
    last_dump.version = COVERAGE_DUMP_VERSION;
    last_dump.runtime_base = (uint64_t)kernel_start_address;
    strlcpy(last_dump.build_id, kernel_build_id(),
            sizeof(last_dump.build_id));
    last_dump.ranges = coverage_range_count();

    for (uint32_t cpu = 0; cpu < initialized_cpus; cpu++) {
        struct coverage_cpu *state = &cpu_state[cpu];

        last_dump.lost_pcs += state->lost_pcs;
        last_dump.lost_edges += state->lost_edges;

        for (uint32_t i = 0; i < COVERAGE_PC_CAPACITY; i++) {
            if (state->pcs[i].key != 0u) {
                coverage_append_pc(state->pcs[i].key, state->pcs[i].hits);
            }
        }
        for (uint32_t i = 0; i < COVERAGE_EDGE_CAPACITY; i++) {
            if (state->edges[i].from != 0u) {
                coverage_append_edge(state->edges[i].from,
                                     state->edges[i].to,
                                     state->edges[i].hits);
            }
        }
    }
}

static bool coverage_pc_less(const struct coverage_pc_record *left,
                             const struct coverage_pc_record *right)
{
    return left->key < right->key;
}

static bool coverage_edge_less(const struct coverage_edge_record *left,
                               const struct coverage_edge_record *right)
{
    if (left->from != right->from) {
        return left->from < right->from;
    }
    return left->to < right->to;
}

static void coverage_swap_pc(uint32_t a, uint32_t b)
{
    struct coverage_pc_record temporary = dump_pcs[a];

    dump_pcs[a] = dump_pcs[b];
    dump_pcs[b] = temporary;
}

static void coverage_swap_edge(uint32_t a, uint32_t b)
{
    struct coverage_edge_record temporary = dump_edges[a];

    dump_edges[a] = dump_edges[b];
    dump_edges[b] = temporary;
}

static void coverage_sift_pc(uint32_t start, uint32_t count)
{
    uint32_t root = start;

    while (root * 2u + 1u < count) {
        uint32_t child = root * 2u + 1u;

        if (child + 1u < count &&
            coverage_pc_less(&dump_pcs[child], &dump_pcs[child + 1u])) {
            child++;
        }
        if (!coverage_pc_less(&dump_pcs[root], &dump_pcs[child])) {
            return;
        }
        coverage_swap_pc(root, child);
        root = child;
    }
}

static void coverage_sort_pcs(void)
{
    for (uint32_t i = (uint32_t)last_dump.pcs / 2u; i > 0u; i--) {
        coverage_sift_pc(i - 1u, (uint32_t)last_dump.pcs);
    }
    for (uint32_t end = (uint32_t)last_dump.pcs; end > 1u; end--) {
        coverage_swap_pc(0u, end - 1u);
        coverage_sift_pc(0u, end - 1u);
    }
}

static void coverage_sift_edge(uint32_t start, uint32_t count)
{
    uint32_t root = start;

    while (root * 2u + 1u < count) {
        uint32_t child = root * 2u + 1u;

        if (child + 1u < count &&
            coverage_edge_less(&dump_edges[child], &dump_edges[child + 1u])) {
            child++;
        }
        if (!coverage_edge_less(&dump_edges[root], &dump_edges[child])) {
            return;
        }
        coverage_swap_edge(root, child);
        root = child;
    }
}

static void coverage_sort_edges(void)
{
    for (uint32_t i = (uint32_t)last_dump.edges / 2u; i > 0u; i--) {
        coverage_sift_edge(i - 1u, (uint32_t)last_dump.edges);
    }
    for (uint32_t end = (uint32_t)last_dump.edges; end > 1u; end--) {
        coverage_swap_edge(0u, end - 1u);
        coverage_sift_edge(0u, end - 1u);
    }
}

static uint64_t coverage_checksum_update(uint64_t checksum, const char *text)
{
    while (*text != '\0') {
        checksum ^= (uint8_t)*text++;
        checksum *= COVERAGE_FNV_PRIME;
    }
    checksum ^= (uint8_t)'\n';
    checksum *= COVERAGE_FNV_PRIME;
    return checksum;
}

static void coverage_emit_payload(const char *line, uint64_t *checksum)
{
    *checksum = coverage_checksum_update(*checksum, line);
    kprintf("%s\n", line);
}

static void coverage_emit_record_lines(uint64_t *checksum)
{
    char line[COVERAGE_LINE_SIZE];
    uint32_t seq = 0;

    for (uint32_t i = 0; i < last_dump.pcs;
         i += COVERAGE_DUMP_PCS_PER_LINE) {
        int length = ksnprintf(line, sizeof(line),
                               "[COVERAGE] P seq=%u", seq++);

        for (uint32_t j = i;
             j < last_dump.pcs && j < i + COVERAGE_DUMP_PCS_PER_LINE; j++) {
            length += ksnprintf(line + length, sizeof(line) - (size_t)length,
                                " %016llx:%llu",
                                (unsigned long long)dump_pcs[j].key,
                                (unsigned long long)dump_pcs[j].hits);
        }
        coverage_emit_payload(line, checksum);
        last_dump.chunks++;
    }

    for (uint32_t i = 0; i < last_dump.edges;
         i += COVERAGE_DUMP_EDGES_PER_LINE) {
        int length = ksnprintf(line, sizeof(line),
                               "[COVERAGE] E seq=%u", seq++);

        for (uint32_t j = i;
             j < last_dump.edges && j < i + COVERAGE_DUMP_EDGES_PER_LINE;
             j++) {
            length += ksnprintf(line + length, sizeof(line) - (size_t)length,
                                " %016llx:%016llx:%llu",
                                (unsigned long long)dump_edges[j].from,
                                (unsigned long long)dump_edges[j].to,
                                (unsigned long long)dump_edges[j].hits);
        }
        coverage_emit_payload(line, checksum);
        last_dump.chunks++;
    }
}

void coverage_dump(void)
{
    char line[COVERAGE_LINE_SIZE];
    uint64_t checksum = COVERAGE_FNV_OFFSET;

    if (!coverage_active()) {
        return;
    }
    coverage_suspend();
    coverage_collect_dump_records();
    coverage_sort_pcs();
    coverage_sort_edges();
    fb_console_suspend();

    kprintf("[COVERAGE] BEGIN version=%u magic=0x%016llx build=%s base=0x%llx ranges=%llu pcs=%llu edges=%llu lost_pcs=%llu lost_edges=%llu\n",
            COVERAGE_DUMP_VERSION,
            (unsigned long long)COVERAGE_DUMP_MAGIC,
            kernel_build_id(),
            (unsigned long long)last_dump.runtime_base,
            (unsigned long long)last_dump.ranges,
            (unsigned long long)last_dump.pcs,
            (unsigned long long)last_dump.edges,
            (unsigned long long)last_dump.lost_pcs,
            (unsigned long long)last_dump.lost_edges);

    for (uint32_t id = 0; id < 1u + COVERAGE_MAX_MODULES; id++) {
        struct coverage_range_info info;

        if (!coverage_range_info(id, &info)) {
            continue;
        }
        ksnprintf(line, sizeof(line),
                  "[COVERAGE] R id=%u name=%s start=0x%llx end=0x%llx pcs=%llu edges=%llu hits=%llu",
                  info.id, info.name,
                  (unsigned long long)info.start,
                  (unsigned long long)info.end,
                  (unsigned long long)info.pcs,
                  (unsigned long long)info.edges,
                  (unsigned long long)info.hits);
        coverage_emit_payload(line, &checksum);
    }

    coverage_emit_record_lines(&checksum);

    ksnprintf(line, sizeof(line),
              "[COVERAGE] END version=%u magic=0x%016llx chunks=%llu checksum=0x%016llx",
              COVERAGE_DUMP_VERSION,
              (unsigned long long)COVERAGE_DUMP_MAGIC,
              (unsigned long long)last_dump.chunks,
              (unsigned long long)checksum);
    kprintf("%s\n", line);
    fb_console_resume();

    last_dump.checksum = checksum;
    last_dump.valid = true;
    coverage_resume();
}

void coverage_report(void)
{
    struct coverage_stats stats;

    coverage_stats_get(&stats);
    if (!stats.active) {
        pr_info("coverage: instrumentation=off build=%s (COVERAGE=1 enables trace-pc)",
                kernel_build_id());
        return;
    }

    pr_info("coverage: instrumentation=on version=%u build=%s base=0x%llx cpus=%u ranges=%u hits=%llu pcs=%llu edges=%llu unique_edges=%llu lost=%llu/%llu",
            COVERAGE_DUMP_VERSION, kernel_build_id(),
            (unsigned long long)stats.runtime_base,
            (unsigned int)stats.cpus,
            (unsigned int)stats.ranges,
            (unsigned long long)stats.hits,
            (unsigned long long)stats.pcs,
            (unsigned long long)stats.edges,
            (unsigned long long)stats.unique_edges,
            (unsigned long long)stats.lost_pcs,
            (unsigned long long)stats.lost_edges);
    coverage_dump();
}

bool coverage_dump_info(struct coverage_dump_info *info)
{
    if (info == NULL || !last_dump.valid) {
        return false;
    }
    *info = last_dump;
    return true;
}
