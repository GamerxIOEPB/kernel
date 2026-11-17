#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/boot.h>
#include <kernel/compiler.h>
#include <kernel/cpu.h>
#include <kernel/io.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m38_tests.h>
#include <kernel/mm.h>
#include <kernel/module.h>
#include <kernel/module_loader.h>
#include <kernel/nospec.h>
#include <kernel/paging.h>
#include <kernel/percpu.h>
#include <kernel/speculation.h>
#include <kernel/stack_protector.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>

#define M38_USER_WAIT_SECONDS 30u
#define M38_TEXT_SCAN_LIMIT  (1024u * 1024u)
#define M38_TIMING_SAMPLES   64u
#define M38_TIMING_STRIDE    64u
#define M38_MODULE_PATH      "/boot/m12sample.elf"
#define M38_MODULE_NAME      "m12sample"
#define M38_PAGE_FAULT_EXIT  (128 + 14)

struct m38_thunk {
    const char *name;
    const uint8_t *code;
};

extern char __kernel_start[];
extern char __text_start[];
extern char __text_end[];
extern char __rodata_start[];
extern char __data_start[];
extern char __bss_start[];
extern char __entry_text_start[];
extern char __entry_text_end[];

extern const uint8_t __x86_indirect_thunk_rax[];
extern const uint8_t __x86_indirect_thunk_rbx[];
extern const uint8_t __x86_indirect_thunk_rcx[];
extern const uint8_t __x86_indirect_thunk_rdx[];
extern const uint8_t __x86_indirect_thunk_rsi[];
extern const uint8_t __x86_indirect_thunk_rdi[];
extern const uint8_t __x86_indirect_thunk_rbp[];
extern const uint8_t __x86_indirect_thunk_r8[];
extern const uint8_t __x86_indirect_thunk_r9[];
extern const uint8_t __x86_indirect_thunk_r10[];
extern const uint8_t __x86_indirect_thunk_r11[];
extern const uint8_t __x86_indirect_thunk_r12[];
extern const uint8_t __x86_indirect_thunk_r13[];
extern const uint8_t __x86_indirect_thunk_r14[];
extern const uint8_t __x86_indirect_thunk_r15[];

static struct m38_thunk m38_thunks[] = {
    {"rax", __x86_indirect_thunk_rax},
    {"rbx", __x86_indirect_thunk_rbx},
    {"rcx", __x86_indirect_thunk_rcx},
    {"rdx", __x86_indirect_thunk_rdx},
    {"rsi", __x86_indirect_thunk_rsi},
    {"rdi", __x86_indirect_thunk_rdi},
    {"rbp", __x86_indirect_thunk_rbp},
    {"r8", __x86_indirect_thunk_r8},
    {"r9", __x86_indirect_thunk_r9},
    {"r10", __x86_indirect_thunk_r10},
    {"r11", __x86_indirect_thunk_r11},
    {"r12", __x86_indirect_thunk_r12},
    {"r13", __x86_indirect_thunk_r13},
    {"r14", __x86_indirect_thunk_r14},
    {"r15", __x86_indirect_thunk_r15},
};

static struct user_process m38_process;
static uint8_t m38_elf[64u * 1024u];
static volatile uint8_t m38_timing_buffer[M38_TIMING_STRIDE *
                                           M38_TIMING_SAMPLES]
    __attribute__((aligned(64)));

static struct vfs_cred m38_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static long m38_read_program(const char *path)
{
    struct vfs_file *file = NULL;
    long length;

    if (vfs_open(path, UAPI_O_RDONLY, 0, m38_root_cred(), &file) != 0) {
        return -1;
    }
    length = vfs_read(file, 0, m38_elf, sizeof(m38_elf));
    vfs_file_put(file);
    if (length <= 0 || (size_t)length >= sizeof(m38_elf)) {
        return -1;
    }
    return length;
}

static bool m38_load_program(const char *path, const char *name)
{
    const char *error = NULL;
    long length = m38_read_program(path);

    if (length <= 0) {
        return false;
    }
    memset(&m38_process, 0, sizeof(m38_process));
    if (!user_process_load(&m38_process, m38_elf, (size_t)length, name,
                           &error)) {
        pr_error("m38: user load failed: %s",
                 error != NULL ? error : "unknown error");
        return false;
    }
    return true;
}

static bool m38_run_program(const char *path, const char *name, int status)
{
    bool ok;

    if (!m38_load_program(path, name)) {
        return false;
    }
    if (!user_process_start(&m38_process)) {
        user_process_destroy(&m38_process);
        return false;
    }
    if (!user_process_wait(&m38_process, M38_USER_WAIT_SECONDS)) {
        user_process_destroy(&m38_process);
        return false;
    }
    ok = m38_process.exit_status == status;
    user_process_destroy(&m38_process);
    return ok;
}

static bool m38_thunk_shape(const uint8_t *code)
{
    bool lfence = false;
    bool ret = false;

    if (code[0] != 0xe8u) {
        return false;
    }
    for (uint32_t i = 0; i + 2u < 32u; i++) {
        if (code[i] == 0x0fu && code[i + 1u] == 0xaeu &&
            code[i + 2u] == 0xe8u) {
            lfence = true;
        }
        if (code[i] == 0xc3u) {
            ret = true;
            break;
        }
    }
    return lfence && ret;
}

static uint32_t m38_count_thunk_calls(void)
{
    const uint8_t *text = (const uint8_t *)__text_start;
    uintptr_t text_address = (uintptr_t)__text_start;
    size_t length = (size_t)(__text_end - __text_start);
    uint32_t calls = 0;

    if (length > M38_TEXT_SCAN_LIMIT) {
        length = M38_TEXT_SCAN_LIMIT;
    }
    for (size_t i = 0; i + 5u <= length; i++) {
        int32_t displacement;
        uintptr_t target;

        if (text[i] != 0xe8u) {
            continue;
        }
        memcpy(&displacement, &text[i + 1u], sizeof(displacement));
        target = (uintptr_t)(text_address + i + 5u) +
                 (uintptr_t)(intptr_t)displacement;
        for (size_t t = 0; t < sizeof(m38_thunks) / sizeof(m38_thunks[0]);
             t++) {
            if (target == (uintptr_t)m38_thunks[t].code) {
                calls++;
                break;
            }
        }
    }
    return calls;
}

void m38_test_map_isolation(void)
{
    uint64_t base = boot_kernel_virtual_base();
    uint64_t root;
    uint64_t entry = (uint64_t)(uintptr_t)__entry_text_start;
    struct paging_query query;

    root = paging_create_address_space();
    KTEST_ASSERT(root != 0);
    KTEST_ASSERT(root != paging_pml4_physical());

    /*
     * The user root must not contain the ordinary kernel image. Only the
     * page-aligned entry text, IDT, per-CPU metadata, IST stacks, and
     * scheduler stacks are supervisor mappings in a user address space.
     */
    KTEST_ASSERT(!paging_query_root(root,
                                    (uint64_t)(uintptr_t)__text_start +
                                        (uint64_t)(uintptr_t)(__entry_text_end -
                                                              __entry_text_start),
                                    &query));
    KTEST_ASSERT(!paging_query_root(root, (uint64_t)(uintptr_t)__rodata_start,
                                    &query));
    KTEST_ASSERT(!paging_query_root(root, (uint64_t)(uintptr_t)__data_start,
                                    &query));
    KTEST_ASSERT(!paging_query_root(root, (uint64_t)(uintptr_t)__bss_start,
                                    &query));
    KTEST_ASSERT(!paging_query_root(root, boot_hhdm_offset(), &query));
    KTEST_ASSERT(!paging_query_root(root,
                                    boot_hhdm_offset() + KERNEL_TWO_MIB,
                                    &query));

    KTEST_ASSERT(paging_query_root(root, entry, &query));
    KTEST_ASSERT(query.present);
    KTEST_ASSERT(!query.user);
    KTEST_ASSERT(query.executable);

    /* KASLR must place the image in the canonical top 2 GiB, page aligned. */
    KTEST_ASSERT(base >= 0xffffffff80000000ull);
    KTEST_ASSERT((base & (KERNEL_PAGE_SIZE - 1ull)) == 0u);
    KTEST_ASSERT(base == (uint64_t)(uintptr_t)__kernel_start);
    KTEST_ASSERT(base <= (uint64_t)(uintptr_t)__text_start);

    paging_destroy_address_space(root);
    pr_info("m38: map isolation kernel=0x%llx entry=0x%llx text/rodata/data/bss=absent",
            (unsigned long long)base, (unsigned long long)entry);
}

void m38_test_transitions(void)
{
    const struct speculation_info *info = speculation_get_info();
    const struct cpu_info *cpu = cpu_get_info();
    struct kpti_stats kpti_before;
    struct kpti_stats kpti_after;
    struct stack_rotation_stats rotations_before;
    struct stack_rotation_stats rotations_after;
    struct speculation_stats before;
    struct speculation_stats after;
    struct speculation_stats flush_before;
    struct speculation_stats flush_after;
    uint64_t exit_delta;
    uint64_t flushed;
    uint64_t skipped;
    bool expected_pcid;

    /* PCID is enabled only when both features are present, and ring 0 uses 0. */
    expected_pcid = cpu->has_pcid && cpu->has_invpcid;
    KTEST_ASSERT(paging_pcid_supported() == expected_pcid);
    KTEST_ASSERT(paging_pcid_enabled() == expected_pcid);
    KTEST_ASSERT(paging_cr3_pcid(cpu_read_cr3()) == PAGING_PCID_KERNEL);
    KTEST_ASSERT(paging_cr3_root(cpu_read_cr3()) == paging_pml4_physical());

    paging_get_kpti_stats(&kpti_before);
    stack_protector_rotation_snapshot(&rotations_before);
    speculation_snapshot(&before);

    KTEST_ASSERT(m38_run_program("/bin/m30test", "m38test", 0));

    paging_get_kpti_stats(&kpti_after);
    stack_protector_rotation_snapshot(&rotations_after);
    speculation_snapshot(&after);

    KTEST_ASSERT(kpti_after.user_entries > kpti_before.user_entries);
    KTEST_ASSERT(kpti_after.user_returns > kpti_before.user_returns);
    KTEST_ASSERT(rotations_after.reasons[STACK_ROTATE_SYSCALL_ENTRY] >
                 rotations_before.reasons[STACK_ROTATE_SYSCALL_ENTRY]);
    KTEST_ASSERT(rotations_after.reasons[STACK_ROTATE_SYSCALL_EXIT] >
                 rotations_before.reasons[STACK_ROTATE_SYSCALL_EXIT]);
    KTEST_ASSERT(rotations_after.reasons[STACK_ROTATE_INITIAL_ENTRY] ==
                 rotations_before.reasons[STACK_ROTATE_INITIAL_ENTRY] + 1u);
    KTEST_ASSERT(stack_protector_fail_count() == 0u);

    if (info->has_ibrs_ibpb) {
        KTEST_ASSERT(after.ibpb_context_switches >
                     before.ibpb_context_switches);
    } else {
        KTEST_ASSERT(after.ibpb_context_switches ==
                     before.ibpb_context_switches);
    }

    exit_delta = after.user_exits - before.user_exits;
    flushed = after.buffer_clear_verw - before.buffer_clear_verw;
    skipped = after.buffer_clear_skips - before.buffer_clear_skips;
    KTEST_ASSERT(exit_delta > 0u);
    if (info->verw_on) {
        KTEST_ASSERT(flushed == exit_delta);
    } else {
        KTEST_ASSERT(skipped == exit_delta);
    }

    speculation_snapshot(&flush_before);
    speculation_l1tf_vm_entry();
    speculation_snapshot(&flush_after);
    if (info->l1tf_vulnerable && info->has_l1d_flush) {
        KTEST_ASSERT(flush_after.l1d_flush_requests ==
                     flush_before.l1d_flush_requests + 1u);
        KTEST_ASSERT(flush_after.l1d_flush_skips ==
                     flush_before.l1d_flush_skips);
    } else {
        KTEST_ASSERT(flush_after.l1d_flush_requests ==
                     flush_before.l1d_flush_requests);
        KTEST_ASSERT(flush_after.l1d_flush_skips ==
                     flush_before.l1d_flush_skips + 1u);
    }

    pr_info("m38: transitions entries=%llu returns=%llu syscall_rot=%llu ibpb=%llu verw=%llu l1d=%s pcid=%s",
            (unsigned long long)(kpti_after.user_entries -
                                 kpti_before.user_entries),
            (unsigned long long)(kpti_after.user_returns -
                                 kpti_before.user_returns),
            (unsigned long long)
                (rotations_after.reasons[STACK_ROTATE_SYSCALL_ENTRY] -
                 rotations_before.reasons[STACK_ROTATE_SYSCALL_ENTRY]),
            (unsigned long long)(after.ibpb_context_switches -
                                 before.ibpb_context_switches),
            (unsigned long long)flushed,
            info->l1d_flush_on ? "flush" : "skip",
            paging_pcid_enabled() ? "on" : "fallback");
}

void m38_test_retpoline(void)
{
    const struct speculation_info *info = speculation_get_info();
    uint32_t valid = 0;
    uint32_t calls;
    const char *mode = speculation_spectre_v2_mode();

    for (size_t i = 0; i < sizeof(m38_thunks) / sizeof(m38_thunks[0]); i++) {
        if (m38_thunk_shape(m38_thunks[i].code)) {
            valid++;
        }
    }
    KTEST_ASSERT(valid == sizeof(m38_thunks) / sizeof(m38_thunks[0]));
    KTEST_ASSERT(info->retpoline);
    KTEST_ASSERT(mode != NULL);
    KTEST_ASSERT(strncmp(mode, "retpoline", 9u) == 0);

    calls = m38_count_thunk_calls();
    KTEST_ASSERT(calls > 0u);

    pr_info("m38: retpoline thunks=%u call_sites=%u mode=%s",
            (unsigned int)valid, (unsigned int)calls, mode);
}

void m38_test_nospec_mask(void)
{
    static const uint64_t limits[] = {1u, 2u, 3u, 7u, 8u, 63u, 64u, 65u,
                                      255u, 256u, 4095u, 4096u};
    uint64_t masks = 0;

    for (size_t l = 0; l < sizeof(limits) / sizeof(limits[0]); l++) {
        uint64_t limit = limits[l];

        for (uint64_t i = 0; i < limit + 2u; i++) {
            volatile uint64_t index = i;
            volatile uint64_t bound = limit;
            uint64_t mask = nospec_mask(index, bound);
            uint64_t masked = nospec_index(index, bound);

            KTEST_ASSERT(mask == (i < limit ? ~0ull : 0ull));
            if (i < limit) {
                KTEST_ASSERT(masked == i);
            } else {
                KTEST_ASSERT(masked == 0u);
            }
            masks++;
        }
    }

    {
        volatile uint64_t zero = 0u;
        volatile uint64_t max = ~0ull;

        KTEST_ASSERT(nospec_mask(0u, zero) == 0u);
        KTEST_ASSERT(nospec_mask(max, max) == 0u);
        KTEST_ASSERT(nospec_mask(max - 1u, max) == ~0ull);
        KTEST_ASSERT(nospec_mask(0u, max) == ~0ull);
        masks += 4u;
    }

    KTEST_ASSERT(nospec_mask(0u, 0u) == 0u);
    pr_info("m38: nospec masks cases=%llu allowed_mask=0x%llx denied_mask=0x%llx",
            (unsigned long long)masks, (unsigned long long)~0ull, 0ull);
}

void m38_test_nospec_dispatch(void)
{
    static const uint64_t invalid[] = {
        UAPI_SYSCALL_MAX + 1u, UAPI_SYSCALL_MAX + 2u, 128u, 255u,
        4096u, 0x100000000ull, ~0ull - 1u, ~0ull,
    };
    const struct syscall_stats *stats = syscall_get_stats();
    uint64_t unknown_before = stats->unknown;
    uint64_t masks_before = syscall_nospec_masks();
    uint64_t module_masks;
    uint64_t module_masks_after;
    uint64_t value = 0;
    const char *error = NULL;

    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        long result = syscall_invoke(invalid[i], 0, 0, 0, 0, 0, 0);

        KTEST_ASSERT(result == -UAPI_ENOSYS);
    }
    KTEST_ASSERT(stats->unknown ==
                 unknown_before + sizeof(invalid) / sizeof(invalid[0]));
    KTEST_ASSERT(syscall_nospec_masks() ==
                 masks_before + sizeof(invalid) / sizeof(invalid[0]));

    KTEST_ASSERT(kmod_load_boot_selftest(M38_MODULE_PATH, &error) == 0);
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(kmod_is_loaded(M38_MODULE_NAME));

    module_masks = kmod_nospec_masks();
    KTEST_ASSERT(kmod_call(M38_MODULE_NAME, "no_such_export", 0, 0, 0,
                           &value) == -UAPI_ENOENT);
    module_masks_after = kmod_nospec_masks();
    KTEST_ASSERT(module_masks_after > module_masks);

    KTEST_ASSERT(kmod_unload(M38_MODULE_NAME) == 0);
    KTEST_ASSERT(!kmod_is_loaded(M38_MODULE_NAME));

    pr_info("m38: nospec dispatch invalid=%llu masks=%llu module_masks=%llu",
            (unsigned long long)(sizeof(invalid) / sizeof(invalid[0])),
            (unsigned long long)(syscall_nospec_masks() - masks_before),
            (unsigned long long)(module_masks_after - module_masks));
}

void m38_test_user_probe(void)
{
    const struct user_stats *before = user_get_stats();
    uint64_t faults_before = before->faults;
    uint64_t entries_before = before->entered;
    bool loaded;
    bool started = false;
    bool waited = false;

    loaded = m38_load_program("/bin/m38test", "m38test-probe");
    if (loaded) {
        started = user_process_start(&m38_process);
        if (started) {
            waited = user_process_wait(&m38_process, M38_USER_WAIT_SECONDS);
        }
    }

    KTEST_ASSERT(loaded);
    KTEST_ASSERT(started);
    KTEST_ASSERT(waited);
    KTEST_ASSERT(m38_process.exit_status == M38_PAGE_FAULT_EXIT);
    KTEST_ASSERT(m38_process.failed);
    KTEST_ASSERT(user_get_stats()->faults == faults_before + 1u);
    KTEST_ASSERT(user_get_stats()->entered > entries_before);

    pr_info("m38: user probe kernel-read faulted status=%d vector=14 faults=1",
            m38_process.exit_status);

    user_process_destroy(&m38_process);
}

static uint64_t m38_median(uint64_t *values, uint32_t count)
{
    for (uint32_t i = 1; i < count; i++) {
        uint64_t value = values[i];
        uint32_t j = i;

        while (j > 0u && values[j - 1u] > value) {
            values[j] = values[j - 1u];
            j--;
        }
        values[j] = value;
    }
    return values[count / 2u];
}

static bool m38_clflush_supported(void)
{
    struct cpuid_result leaf = cpu_cpuid(1u, 0u);

    return (leaf.edx & (1u << 19)) != 0u;
}

static inline void m38_clflush(const volatile void *address)
{
    __asm__ volatile("clflush (%0)" : : "r"(address) : "memory");
}

static uint64_t m38_time_read(volatile const uint8_t *address)
{
    uint64_t start;
    uint64_t end;

    __asm__ volatile("lfence" ::: "memory");
    start = cpu_read_tsc();
    (void)*address;
    __asm__ volatile("lfence" ::: "memory");
    end = cpu_read_tsc();
    return end - start;
}

void m38_test_cache_timing(void)
{
    uint64_t cold[M38_TIMING_SAMPLES];
    uint64_t warm[M38_TIMING_SAMPLES];
    uint64_t cold_median;
    uint64_t warm_median;
    uint64_t flags = cpu_read_rflags();
    bool clflush = m38_clflush_supported();
    bool distinguishable;
    uint32_t samples = 0;

    interrupts_disable();
    for (uint32_t i = 0; i < M38_TIMING_SAMPLES; i++) {
        volatile const uint8_t *line =
            &m38_timing_buffer[i * M38_TIMING_STRIDE];

        if (clflush) {
            m38_clflush(line);
        }
        cold[i] = m38_time_read(line);
        warm[i] = m38_time_read(line);
        samples++;
    }
    if ((flags & 0x200ull) != 0u) {
        interrupts_enable();
    }

    cold_median = m38_median(cold, M38_TIMING_SAMPLES);
    warm_median = m38_median(warm, M38_TIMING_SAMPLES);
    distinguishable = cold_median > warm_median + 1u;

    KTEST_ASSERT(samples == M38_TIMING_SAMPLES);
    KTEST_ASSERT(cold_median > 0u);
    KTEST_ASSERT(warm_median > 0u);
    KTEST_ASSERT(m38_timing_buffer[0] == 0u);

    pr_info("m38: cache timing samples=%u cold_median=%llu warm_median=%llu clflush=%s distinguishable=%s",
            (unsigned int)samples, (unsigned long long)cold_median,
            (unsigned long long)warm_median,
            cpu_bool_string(clflush),
            distinguishable ? "yes" : "no");
}
