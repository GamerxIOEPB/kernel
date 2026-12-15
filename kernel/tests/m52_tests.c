#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/build_info.h>
#include <kernel/compiler.h>
#include <kernel/config.h>
#include <kernel/coverage.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m52_tests.h>
#include <kernel/module.h>
#include <kernel/module_loader.h>
#include <kernel/string.h>
#include <kernel/syscall.h>

#define M52_MODULE_PATH "/boot/m12sample.elf"
#define M52_MODULE_NAME "m12sample"

extern char __kernel_start[];
extern char __kernel_end[];

static KERNEL_NOINLINE uint64_t m52_hot_target(uint64_t seed)
{
    volatile uint64_t value = seed ^ 0x4d3532434f564552ull;

    value += 0x123456789abcdef0ull;
    value ^= value >> 31;
    if ((value & 1u) != 0u) {
        value += 0x55u;
    } else {
        value ^= 0xaaull;
    }
    return value;
}

void m52_test_collect(void)
{
#if CONFIG_COVERAGE
    uint64_t pc_before = coverage_pc_count();
    uint64_t edge_before = coverage_edge_count();
    uint64_t unique_before = coverage_unique_edge_count();
    uint64_t first = m52_hot_target(1u);
    uint32_t cpu = 0;
    uint64_t suppressed_before = 0;
    uint64_t suppressed_after = 0;
    struct coverage_stats stats;

    KTEST_ASSERT(coverage_active());
    KTEST_ASSERT(first != 0u);
    KTEST_ASSERT(m52_hot_target(1u) == first);
    KTEST_ASSERT(coverage_pc_count() > pc_before);
    KTEST_ASSERT(coverage_edge_count() > edge_before);
    KTEST_ASSERT(coverage_unique_edge_count() > unique_before);

    KTEST_ASSERT(coverage_recursion_probe(&cpu, &suppressed_before,
                                          &suppressed_after));
    KTEST_ASSERT(cpu < KERNEL_MAX_CPUS);
    KTEST_ASSERT(suppressed_after == suppressed_before + 1u);

    coverage_stats_get(&stats);
    KTEST_ASSERT(stats.active);
    KTEST_ASSERT(stats.hits != 0u);
    KTEST_ASSERT(stats.pcs != 0u);
    KTEST_ASSERT(stats.edges != 0u);
    KTEST_ASSERT(stats.unique_edges != 0u);
    KTEST_ASSERT(stats.unique_edges <= stats.edges);
    KTEST_ASSERT(stats.runtime_base ==
                 (uint64_t)(uintptr_t)__kernel_start);
    KTEST_ASSERT(stats.ranges != 0u);

    pr_info("m52: collect active=1 cpus=%u hits=%llu pc=%llu/%llu edge=%llu/%llu unique=%llu suppressed=%llu",
            (unsigned int)stats.cpus,
            (unsigned long long)stats.hits,
            (unsigned long long)stats.pcs,
            (unsigned long long)coverage_pc_count(),
            (unsigned long long)stats.edges,
            (unsigned long long)coverage_edge_count(),
            (unsigned long long)stats.unique_edges,
            (unsigned long long)stats.suppressed);
#else
    KTEST_ASSERT(!coverage_active());
    KTEST_ASSERT(coverage_pc_count() == 0u);
    KTEST_ASSERT(coverage_edge_count() == 0u);
    KTEST_ASSERT(!coverage_dump_info(NULL));
    pr_info("m52: collect active=0 build=%s instrumentation=disabled",
            kernel_build_id());
#endif
}

void m52_test_edge_unique(void)
{
#if CONFIG_COVERAGE
    uint64_t to = coverage_key(0u, 0x0f000100ull);
    uint64_t from = 0;
    uint64_t unique_start = coverage_unique_edge_count();
    uint64_t unique_after = 0;
    bool found = false;

    KTEST_ASSERT(coverage_active());

    for (uint32_t attempt = 0; attempt < 64u; attempt++) {
        from = coverage_key(0u, 0x0f000000ull + attempt * 0x100ull);
        if (coverage_test_record_edge(from, to)) {
            found = true;
            break;
        }
    }
    KTEST_ASSERT(found);
    KTEST_ASSERT(coverage_edge_hits(from, to) == 1u);
    unique_after = coverage_unique_edge_count();
    KTEST_ASSERT(unique_after > unique_start);

    KTEST_ASSERT(!coverage_test_record_edge(from, to));
    KTEST_ASSERT(coverage_edge_hits(from, to) == 2u);
    KTEST_ASSERT(coverage_unique_edge_count() >= unique_after);

    uint64_t other = coverage_key(0u, 0x0f000200ull);
    KTEST_ASSERT(coverage_test_record_edge(from, other));
    KTEST_ASSERT(coverage_edge_hits(from, other) == 1u);
    KTEST_ASSERT(coverage_edge_hits(from, to) == 2u);
    KTEST_ASSERT(coverage_unique_edge_count() >= unique_after);

    pr_info("m52: edge unique from=%016llx to=%016llx repeat=%llu distinct=%llu unique=%llu->%llu",
            (unsigned long long)from,
            (unsigned long long)to,
            (unsigned long long)coverage_edge_hits(from, to),
            (unsigned long long)coverage_edge_hits(from, other),
            (unsigned long long)unique_start,
            (unsigned long long)coverage_unique_edge_count());
#else
    uint64_t key = coverage_key(0u, 0x1000u);

    KTEST_ASSERT(!coverage_active());
    KTEST_ASSERT(key != 0u);
    KTEST_ASSERT(!coverage_test_record_edge(key, key + 1u));
    KTEST_ASSERT(coverage_edge_hits(key, key + 1u) == 0u);
    pr_info("m52: edge unique active=0 repeat=0 distinct=0");
#endif
}

void m52_test_dump(void)
{
#if CONFIG_COVERAGE
    struct coverage_dump_info info;
    struct coverage_stats stats;

    KTEST_ASSERT(coverage_active());

    /*
     * Snapshot the collector losses before emitting the block. The dump and
     * the assertion path are instrumented too, so a later snapshot can
     * legitimately observe additional evictions that the completed dump
     * could not have recorded.
     */
    coverage_stats_get(&stats);
    coverage_dump();
    KTEST_ASSERT(coverage_dump_info(&info));
    KTEST_ASSERT(info.valid);
    KTEST_ASSERT(info.magic == COVERAGE_DUMP_MAGIC);
    KTEST_ASSERT(info.version == COVERAGE_DUMP_VERSION);
    KTEST_ASSERT(strcmp(info.build_id, kernel_build_id()) == 0);
    KTEST_ASSERT(info.runtime_base == (uint64_t)(uintptr_t)__kernel_start);
    KTEST_ASSERT(info.ranges != 0u);
    KTEST_ASSERT(info.pcs != 0u);
    KTEST_ASSERT(info.pcs <= COVERAGE_DUMP_PC_CAPACITY);
    KTEST_ASSERT(info.edges != 0u);
    KTEST_ASSERT(info.edges <= COVERAGE_DUMP_EDGE_CAPACITY);
    KTEST_ASSERT(info.chunks != 0u);
    KTEST_ASSERT(info.checksum != 0u);

    KTEST_ASSERT(info.lost_pcs >= stats.lost_pcs);
    KTEST_ASSERT(info.lost_edges >= stats.lost_edges);

    pr_info("m52: dump magic=0x%016llx version=%u build=%s base=0x%llx ranges=%llu pcs=%llu edges=%llu chunks=%llu checksum=0x%016llx lost=%llu/%llu",
            (unsigned long long)info.magic,
            info.version,
            info.build_id,
            (unsigned long long)info.runtime_base,
            (unsigned long long)info.ranges,
            (unsigned long long)info.pcs,
            (unsigned long long)info.edges,
            (unsigned long long)info.chunks,
            (unsigned long long)info.checksum,
            (unsigned long long)info.lost_pcs,
            (unsigned long long)info.lost_edges);
#else
    struct coverage_dump_info info;

    KTEST_ASSERT(!coverage_active());
    KTEST_ASSERT(!coverage_dump_info(&info));
    KTEST_ASSERT(!info.valid);
    pr_info("m52: dump active=0 version=%u", COVERAGE_DUMP_VERSION);
#endif
}

void m52_test_module(void)
{
#if CONFIG_COVERAGE
    const struct kernel_module *module = module_find(M52_MODULE_PATH);
    const struct kmod_loaded_info *loaded;
    struct coverage_range_info range;
    const char *error = NULL;
    uint32_t modules_before = coverage_module_count();
    uint64_t hits_before;
    uint64_t value = 0;

    KTEST_ASSERT(module != NULL);
    if (kmod_is_loaded(M52_MODULE_NAME)) {
        KTEST_ASSERT(kmod_unload(M52_MODULE_NAME) == 0);
    }
    KTEST_ASSERT(kmod_loaded_count() == 0u);
    KTEST_ASSERT(kmod_load_boot_selftest(M52_MODULE_PATH, &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(kmod_is_loaded(M52_MODULE_NAME));
    KTEST_ASSERT(coverage_module_count() == modules_before + 1u);

    loaded = kmod_get_info(0);
    KTEST_ASSERT(loaded != NULL);
    KTEST_ASSERT(strcmp(loaded->name, M52_MODULE_NAME) == 0);
    KTEST_ASSERT(coverage_module_stats(M52_MODULE_NAME, &range));
    KTEST_ASSERT(range.active);
    KTEST_ASSERT(range.start == loaded->text_start);
    KTEST_ASSERT(range.end == loaded->text_end);
    KTEST_ASSERT(coverage_normalize_address(range.start) ==
                 coverage_key(range.id, 0u));
    KTEST_ASSERT(coverage_normalize_address(range.end - 1u) ==
                 coverage_key(range.id, range.end - range.start - 1u));
    KTEST_ASSERT(range.pcs != 0u);
    KTEST_ASSERT(range.edges != 0u);
    hits_before = range.hits;

    KTEST_ASSERT(kmod_call(M52_MODULE_NAME, "kmod_add", 1u, 2u, 2u,
                           &value) == 0);
    KTEST_ASSERT(value == 0x112233445566778bull);
    KTEST_ASSERT(coverage_module_stats(M52_MODULE_NAME, &range));
    KTEST_ASSERT(range.hits > hits_before);

    KTEST_ASSERT(kmod_unload(M52_MODULE_NAME) == 0);
    KTEST_ASSERT(!kmod_is_loaded(M52_MODULE_NAME));
    KTEST_ASSERT(kmod_loaded_count() == 0u);
    KTEST_ASSERT(coverage_module_count() == modules_before);
    KTEST_ASSERT(!coverage_module_stats(M52_MODULE_NAME, &range));

    pr_info("m52: module coverage name=%s range=%u start=0x%llx end=0x%llx pcs=%llu edges=%llu hits=%llu unregister=1",
            M52_MODULE_NAME, (unsigned int)range.id,
            (unsigned long long)loaded->text_start,
            (unsigned long long)loaded->text_end,
            (unsigned long long)range.pcs,
            (unsigned long long)range.edges,
            (unsigned long long)range.hits);
#else
    KTEST_ASSERT(!coverage_active());
    KTEST_ASSERT(coverage_module_count() == 0u);
    KTEST_ASSERT(!coverage_module_stats(M52_MODULE_NAME, NULL));
    pr_info("m52: module coverage active=0 unregister=0");
#endif
}

void m52_test_normalize(void)
{
#if CONFIG_COVERAGE
    uintptr_t kernel_base = (uintptr_t)__kernel_start;
    uintptr_t address = (uintptr_t)m52_hot_target;
    uintptr_t other_base = kernel_base + 0x00400000u;
    uintptr_t offset = address - kernel_base;
    uint64_t key = coverage_normalize_address(address);
    uint64_t key_original;
    uint64_t key_rebased;

    KTEST_ASSERT(key != 0u);
    KTEST_ASSERT(address >= kernel_base);
    KTEST_ASSERT(address < (uintptr_t)__kernel_end);
    key_original = coverage_normalize_for_base(kernel_base + offset,
                                               kernel_base);
    key_rebased = coverage_normalize_for_base(other_base + offset,
                                              other_base);
    KTEST_ASSERT(key_original == key);
    KTEST_ASSERT(key_rebased == key);
    KTEST_ASSERT(coverage_rebase_key(key, kernel_base) == address);
    KTEST_ASSERT(coverage_rebase_key(key_rebased, other_base) ==
                 other_base + offset);

    pr_info("m52: normalize base=0x%llx other=0x%llx key=%016llx stable=1 rebased=0x%llx",
            (unsigned long long)kernel_base,
            (unsigned long long)other_base,
            (unsigned long long)key,
            (unsigned long long)coverage_rebase_key(key_rebased, other_base));
#else
    KTEST_ASSERT(coverage_normalize_address((uintptr_t)m52_hot_target) == 0u);
    KTEST_ASSERT(coverage_normalize_for_base(0x2000u, 0x1000u) != 0u);
    KTEST_ASSERT(coverage_rebase_key(0u, 0x1000u) == 0u);
    pr_info("m52: normalize active=0 stable=1");
#endif
}

void m52_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M52_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M51_MAX == UAPI_SYSCALL_M50_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M49_MAX == UAPI_SYS_SET_TID_ADDRESS);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_is_valid(UAPI_SYSCALL_MAX));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SET_TID_ADDRESS),
                        "set_tid_address") == 0);

    pr_info("m52: syscall table count=%u abi=%u coverage_build=%u",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX,
            (unsigned int)CONFIG_COVERAGE);
}
