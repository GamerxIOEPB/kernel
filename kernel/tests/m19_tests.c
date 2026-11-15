#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/exceptions.h>
#include <kernel/ktest.h>
#include <kernel/livepatch.h>
#include <kernel/lockdown.h>
#include <kernel/m19_tests.h>
#include <kernel/mm.h>
#include <kernel/module_loader.h>
#include <kernel/paging.h>
#include <kernel/percpu.h>
#include <kernel/sched.h>
#include <kernel/smp.h>
#include <kernel/string.h>

#define M19_NOP_BYTE_0 0x0Fu
#define M19_NOP_BYTE_1 0x1Fu
#define M19_NOP_BYTE_2 0x44u
#define M19_NOP_BYTE_3 0x00u
#define M19_NOP_BYTE_4 0x00u

extern char __text_start[];
extern char __text_end[];
extern char __rodata_start[];
extern char __rodata_end[];
extern char __data_start[];
extern char __bss_end[];
extern char kernel_stack_guard[];

static volatile uint64_t replacement_a_calls;
static volatile uint64_t replacement_b_calls;
static int site_a = -1;
static int site_b = -1;

static __attribute__((noinline)) long m19_replacement_a(long value)
{
    replacement_a_calls++;
    return value + 100;
}

static __attribute__((noinline)) long m19_replacement_b(long value)
{
    replacement_b_calls++;
    return value + 200;
}

static bool m19_ensure_sites(void)
{
    if (site_a < 0) {
        site_a = (int)livepatch_register("target-a",
                                         (void *)(uintptr_t)m19_livepatch_target_a,
                                         (void *)(uintptr_t)m19_replacement_a);
    }
    if (site_b < 0) {
        site_b = (int)livepatch_register("target-b",
                                         (void *)(uintptr_t)m19_livepatch_target_b,
                                         (void *)(uintptr_t)m19_replacement_b);
    }
    return site_a >= 0 && site_b >= 0;
}

static bool m19_find_audit(uint32_t type, uint64_t subject, int32_t status,
                           struct audit_record *result)
{
    uint64_t latest = audit_sequence();

    for (uint32_t index = 0; index < audit_capacity() && index < latest;
         index++) {
        struct audit_record record;

        if (!audit_read(latest - index, &record)) {
            continue;
        }
        if (record.type == type && record.subject == subject &&
            record.status == status) {
            if (result != NULL) {
                *result = record;
            }
            return true;
        }
    }
    return false;
}

static uint32_t m19_count_audit_since(uint64_t first, uint32_t type,
                                      uint64_t subject, int32_t status)
{
    uint64_t latest = audit_sequence();
    uint32_t count = 0;

    for (uint64_t sequence = first; sequence <= latest; sequence++) {
        struct audit_record record;

        if (!audit_read(sequence, &record)) {
            continue;
        }
        if (record.type == type && record.subject == subject &&
            record.status == status) {
            count++;
        }
    }
    return count;
}

void m19_test_livepatch_register(void)
{
    struct livepatch_info info;
    uint8_t expected[LIVEPATCH_PATCH_SIZE] = {
        M19_NOP_BYTE_0, M19_NOP_BYTE_1, M19_NOP_BYTE_2,
        M19_NOP_BYTE_3, M19_NOP_BYTE_4,
    };

    KTEST_ASSERT(livepatch_register(NULL, (void *)(uintptr_t)m19_livepatch_target_a,
                                    (void *)(uintptr_t)m19_replacement_a) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(livepatch_register("", (void *)(uintptr_t)m19_livepatch_target_a,
                                    (void *)(uintptr_t)m19_replacement_a) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(livepatch_register("bad-target",
                                    (void *)(uintptr_t)__data_start,
                                    (void *)(uintptr_t)m19_replacement_a) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(livepatch_register("bad-replacement",
                                    (void *)(uintptr_t)m19_livepatch_target_a,
                                    (void *)(uintptr_t)__rodata_start) ==
                 -UAPI_EINVAL);

    KTEST_ASSERT(m19_ensure_sites());
    KTEST_ASSERT(livepatch_get_info((uint32_t)site_a, &info));
    KTEST_ASSERT(strcmp(info.name, "target-a") == 0);
    KTEST_ASSERT(info.target == (uint64_t)(uintptr_t)m19_livepatch_target_a);
    KTEST_ASSERT(info.replacement ==
                 (uint64_t)(uintptr_t)m19_replacement_a);
    KTEST_ASSERT(info.registered);
    KTEST_ASSERT(!info.applied);
    KTEST_ASSERT(memcmp(info.original, expected, sizeof(expected)) == 0);
    KTEST_ASSERT(memcmp(info.current, expected, sizeof(expected)) == 0);

    KTEST_ASSERT(livepatch_register("duplicate",
                                    (void *)(uintptr_t)m19_livepatch_target_a,
                                    (void *)(uintptr_t)m19_replacement_a) ==
                 -UAPI_EEXIST);
    KTEST_ASSERT(livepatch_get_info(LIVEPATCH_MAX_SITES, &info) == false);
    KTEST_ASSERT(livepatch_get_info((uint32_t)site_a, NULL) == false);
    KTEST_ASSERT(livepatch_apply(LIVEPATCH_MAX_SITES) == -UAPI_EINVAL);
    KTEST_ASSERT(livepatch_rollback(LIVEPATCH_MAX_SITES) == -UAPI_EINVAL);
}

void m19_test_livepatch_activate(void)
{
    const struct livepatch_stats *stats;
    struct livepatch_info info;
    struct audit_record record;
    struct livepatch_stats before;
    uint8_t expected[LIVEPATCH_PATCH_SIZE] = {
        M19_NOP_BYTE_0, M19_NOP_BYTE_1, M19_NOP_BYTE_2,
        M19_NOP_BYTE_3, M19_NOP_BYTE_4,
    };

    KTEST_ASSERT(m19_ensure_sites());
    KTEST_ASSERT(livepatch_get_info((uint32_t)site_a, &info));
    if (info.applied) {
        KTEST_ASSERT(livepatch_rollback((uint32_t)site_a) == 0);
    }
    KTEST_ASSERT(m19_livepatch_target_a(41) == 42);

    stats = livepatch_get_stats();
    before = *stats;
    KTEST_ASSERT(livepatch_apply((uint32_t)site_a) == 0);
    KTEST_ASSERT(livepatch_get_info((uint32_t)site_a, &info));
    KTEST_ASSERT(info.applied);
    KTEST_ASSERT(info.applies >= 1);
    KTEST_ASSERT(info.current[0] == 0xE9u);
    KTEST_ASSERT(m19_livepatch_target_a(41) == 141);
    KTEST_ASSERT(replacement_a_calls >= 1);
    KTEST_ASSERT(stats->applies == before.applies + 1);
    KTEST_ASSERT(stats->applied >= 1);
    KTEST_ASSERT(m19_find_audit(AUDIT_TYPE_LIVEPATCH_APPLY,
                                (uint64_t)site_a, 0, &record));
    KTEST_ASSERT(record.detail == info.target);

    {
        struct paging_query query;

        KTEST_ASSERT(paging_query(info.target, &query));
        KTEST_ASSERT(query.present);
        KTEST_ASSERT(query.executable);
        KTEST_ASSERT(!query.writable);
    }

    KTEST_ASSERT(livepatch_apply((uint32_t)site_a) == -UAPI_EBUSY);
    KTEST_ASSERT(stats->failures > before.failures);

    KTEST_ASSERT(livepatch_rollback((uint32_t)site_a) == 0);
    KTEST_ASSERT(livepatch_get_info((uint32_t)site_a, &info));
    KTEST_ASSERT(!info.applied);
    KTEST_ASSERT(info.rollbacks >= 1);
    KTEST_ASSERT(memcmp(info.current, expected, sizeof(expected)) == 0);
    KTEST_ASSERT(m19_livepatch_target_a(41) == 42);
    KTEST_ASSERT(stats->rollbacks >= before.rollbacks + 1);
    KTEST_ASSERT(m19_find_audit(AUDIT_TYPE_LIVEPATCH_ROLLBACK,
                                (uint64_t)site_a, 0, &record));
    KTEST_ASSERT(livepatch_rollback((uint32_t)site_a) == -UAPI_EINVAL);

    KTEST_ASSERT(livepatch_apply((uint32_t)site_a) == 0);
    KTEST_ASSERT(m19_livepatch_target_a(41) == 141);
    KTEST_ASSERT(livepatch_rollback((uint32_t)site_a) == 0);
    KTEST_ASSERT(m19_livepatch_target_a(41) == 42);
}

void m19_test_livepatch_quiesce(void)
{
    struct livepatch_info info;
    const struct livepatch_stats *stats = livepatch_get_stats();
    struct livepatch_stats before;
    uint32_t online = smp_online_count();
    uint64_t quiesce_calls;
    uint64_t quiesced_cpus;

    KTEST_ASSERT(m19_ensure_sites());
    KTEST_ASSERT(livepatch_get_info((uint32_t)site_a, &info));
    if (info.applied) {
        KTEST_ASSERT(livepatch_rollback((uint32_t)site_a) == 0);
    }

    before = *stats;
    KTEST_ASSERT(livepatch_apply((uint32_t)site_a) == 0);
    KTEST_ASSERT(livepatch_rollback((uint32_t)site_a) == 0);

    quiesce_calls = stats->quiesce_calls - before.quiesce_calls;
    quiesced_cpus = stats->quiesced_cpus - before.quiesced_cpus;
    if (online > 1u) {
        KTEST_ASSERT(quiesce_calls == 2u);
        KTEST_ASSERT(quiesced_cpus == 2u * (uint64_t)(online - 1u));
    } else {
        KTEST_ASSERT(quiesce_calls == 0u);
        KTEST_ASSERT(quiesced_cpus == 0u);
    }
}

void m19_test_livepatch_safety(void)
{
    struct livepatch_info info;
    uint64_t physical;
    volatile uint8_t *alias;
    uint8_t saved;
    struct audit_record record;

    KTEST_ASSERT(m19_ensure_sites());
    KTEST_ASSERT(livepatch_get_info((uint32_t)site_b, &info));
    if (info.applied) {
        KTEST_ASSERT(livepatch_rollback((uint32_t)site_b) == 0);
    }
    KTEST_ASSERT(m19_livepatch_target_b(10) == 12);

    physical = paging_virt_to_phys(info.target);
    KTEST_ASSERT(physical != 0);
    alias = paging_phys_to_virt(physical);
    KTEST_ASSERT(alias != NULL);

    /* A changed patch site must be rejected instead of blindly overwritten. */
    saved = alias[1];
    alias[1] = 0x90u;
    cpu_serialize();
    KTEST_ASSERT(livepatch_apply((uint32_t)site_b) == -UAPI_EIO);
    KTEST_ASSERT(livepatch_get_info((uint32_t)site_b, &info));
    KTEST_ASSERT(!info.applied);
    KTEST_ASSERT(m19_find_audit(AUDIT_TYPE_LIVEPATCH_APPLY,
                                (uint64_t)site_b, -UAPI_EIO, &record));
    alias[1] = saved;
    cpu_serialize();
    KTEST_ASSERT(m19_livepatch_target_b(10) == 12);

    KTEST_ASSERT(livepatch_apply((uint32_t)site_b) == 0);
    KTEST_ASSERT(m19_livepatch_target_b(10) == 210);
    KTEST_ASSERT(replacement_b_calls >= 1);

    /* Corrupt the installed jump; rollback must refuse to guess. */
    alias[0] = 0x90u;
    cpu_serialize();
    KTEST_ASSERT(livepatch_rollback((uint32_t)site_b) == -UAPI_EIO);
    KTEST_ASSERT(livepatch_get_info((uint32_t)site_b, &info));
    KTEST_ASSERT(info.applied);
    KTEST_ASSERT(m19_find_audit(AUDIT_TYPE_LIVEPATCH_ROLLBACK,
                                (uint64_t)site_b, -UAPI_EIO, &record));
    alias[0] = 0xE9u;
    cpu_serialize();
    KTEST_ASSERT(livepatch_rollback((uint32_t)site_b) == 0);
    KTEST_ASSERT(m19_livepatch_target_b(10) == 12);
}

void m19_test_audit_ring(void)
{
    const uint64_t marker = 0x4D31394C49464500ull;
    uint32_t capacity = audit_capacity();
    uint64_t before = audit_sequence();
    uint64_t overwrites_before = audit_get_stats()->overwrites;
    uint64_t expected_overwrites;
    uint64_t latest;
    struct audit_record record;
    uint32_t emitted = capacity + 8u;

    expected_overwrites = before + emitted > capacity ?
                          before + emitted - capacity : 0u;
    if (before > capacity) {
        expected_overwrites -= before - capacity;
    }

    for (uint32_t index = 0; index < emitted; index++) {
        uint64_t sequence = audit_emit(AUDIT_TYPE_SELFTEST, (int32_t)index,
                                       marker | index, index);

        KTEST_ASSERT(sequence == before + index + 1u);
    }

    latest = audit_sequence();
    KTEST_ASSERT(latest == before + emitted);
    KTEST_ASSERT(audit_get_stats()->overwrites ==
                 overwrites_before + expected_overwrites);
    /*
     * Once the ring is already full every emit overwrites exactly one record;
     * before it fills, only the excess beyond the free slots overwrites.
     */
    KTEST_ASSERT(expected_overwrites ==
                 (before < capacity ? emitted - (capacity - before) : emitted));
    KTEST_ASSERT(!audit_read(before + 1u, &record));
    KTEST_ASSERT(!audit_read(latest - capacity, &record));
    KTEST_ASSERT(audit_read(latest - capacity + 1u, &record));
    KTEST_ASSERT(record.sequence == latest - capacity + 1u);
    KTEST_ASSERT(record.type == AUDIT_TYPE_SELFTEST);
    KTEST_ASSERT(record.subject == (marker | 8u));
    KTEST_ASSERT(record.detail == 8u);
    KTEST_ASSERT(audit_read(latest, &record));
    KTEST_ASSERT(record.subject == (marker | (emitted - 1u)));
    KTEST_ASSERT(record.detail == emitted - 1u);
    KTEST_ASSERT(!audit_read(latest + 1u, &record));
    KTEST_ASSERT(!audit_read(0, &record));
    KTEST_ASSERT(!audit_read(latest, NULL));
}

void m19_test_lockdown_transitions(void)
{
    uint64_t transitions = lockdown_transitions();
    uint64_t denials = lockdown_denials();
    enum lockdown_level initial = lockdown_get();
    uint64_t sequence;
    struct audit_record record;

    /*
     * UEFI Secure Boot raises lockdown to integrity before the self-tests
     * run. Accept either boot state; the rest of the test still proves that
     * transitions are monotonic and audited.
     */
    KTEST_ASSERT(initial == LOCKDOWN_NONE || initial == LOCKDOWN_INTEGRITY);
    KTEST_ASSERT(lockdown_module_load_permitted() ==
                 (initial < LOCKDOWN_INTEGRITY));
    KTEST_ASSERT(lockdown_livepatch_permitted());

    KTEST_ASSERT(lockdown_set(LOCKDOWN_INTEGRITY) == 0);
    KTEST_ASSERT(lockdown_get() == LOCKDOWN_INTEGRITY);
    KTEST_ASSERT(lockdown_transitions() ==
                 transitions + (initial < LOCKDOWN_INTEGRITY ? 1u : 0u));
    KTEST_ASSERT(!lockdown_module_load_permitted());
    KTEST_ASSERT(lockdown_livepatch_permitted());
    if (initial < LOCKDOWN_INTEGRITY) {
        KTEST_ASSERT(m19_find_audit(AUDIT_TYPE_LOCKDOWN_SET,
                                    LOCKDOWN_INTEGRITY, 0, &record));
    }

    sequence = audit_sequence();
    KTEST_ASSERT(lockdown_set(LOCKDOWN_INTEGRITY) == 0);
    KTEST_ASSERT(audit_sequence() == sequence);
    KTEST_ASSERT(lockdown_transitions() ==
                 transitions + (initial < LOCKDOWN_INTEGRITY ? 1u : 0u));

    KTEST_ASSERT(lockdown_set(LOCKDOWN_NONE) == -UAPI_EPERM);
    KTEST_ASSERT(lockdown_get() == LOCKDOWN_INTEGRITY);
    KTEST_ASSERT(lockdown_denials() == denials + 1u);
    KTEST_ASSERT(m19_find_audit(AUDIT_TYPE_LOCKDOWN_DENIED,
                                LOCKDOWN_NONE, -UAPI_EPERM, &record));
    KTEST_ASSERT(lockdown_set((enum lockdown_level)(LOCKDOWN_LEVEL_MAX + 1u)) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(lockdown_denials() == denials + 1u);
}

void m19_test_lockdown_module_gate(void)
{
    const struct kmod_stats *stats = kmod_get_stats();
    uint64_t loads = stats->loads;
    uint32_t active = stats->active;
    uint64_t sequence = audit_sequence();
    const char *error = NULL;

    KTEST_ASSERT(lockdown_get() == LOCKDOWN_INTEGRITY);
    KTEST_ASSERT(!lockdown_module_load_permitted());

    KTEST_ASSERT(kmod_load_boot("/boot/m12sample.elf", &error) ==
                 -UAPI_EPERM);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "lockdown denies module loading") == 0);
    KTEST_ASSERT(stats->loads == loads);
    KTEST_ASSERT(stats->active == active);

    error = NULL;
    KTEST_ASSERT(kmod_load("m19-denied", (const void *)(uintptr_t)0x1000,
                           16u, &error) == -UAPI_EPERM);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(strcmp(error, "lockdown denies module loading") == 0);
    KTEST_ASSERT(stats->loads == loads);
    KTEST_ASSERT(stats->active == active);
    KTEST_ASSERT(m19_count_audit_since(sequence, AUDIT_TYPE_MODULE_DENIED,
                                       0, -UAPI_EPERM) >= 1u);
}

void m19_test_lockdown_livepatch_gate(void)
{
    struct livepatch_info info;
    const struct livepatch_stats *stats = livepatch_get_stats();
    struct livepatch_stats before;
    uint64_t sequence;
    struct audit_record record;

    KTEST_ASSERT(lockdown_get() == LOCKDOWN_INTEGRITY);
    KTEST_ASSERT(m19_ensure_sites());
    KTEST_ASSERT(livepatch_get_info((uint32_t)site_b, &info));
    if (info.applied) {
        KTEST_ASSERT(livepatch_rollback((uint32_t)site_b) == 0);
    }

    KTEST_ASSERT(lockdown_set(LOCKDOWN_CONFIDENTIALITY) == 0);
    KTEST_ASSERT(lockdown_get() == LOCKDOWN_CONFIDENTIALITY);
    KTEST_ASSERT(!lockdown_livepatch_permitted());
    KTEST_ASSERT(!lockdown_module_load_permitted());

    before = *stats;
    sequence = audit_sequence();
    KTEST_ASSERT(livepatch_apply((uint32_t)site_b) == -UAPI_EPERM);
    KTEST_ASSERT(stats->denials == before.denials + 1u);
    KTEST_ASSERT(stats->failures == before.failures + 1u);
    KTEST_ASSERT(livepatch_get_info((uint32_t)site_b, &info));
    KTEST_ASSERT(!info.applied);
    KTEST_ASSERT(m19_find_audit(AUDIT_TYPE_LIVEPATCH_DENIED,
                                (uint64_t)site_b, -UAPI_EPERM, &record));
    KTEST_ASSERT(record.detail == 0u);
    KTEST_ASSERT(m19_count_audit_since(sequence, AUDIT_TYPE_LIVEPATCH_DENIED,
                                       (uint64_t)site_b, -UAPI_EPERM) == 1u);

    KTEST_ASSERT(kmod_load_boot("/boot/m12sample.elf", NULL) == -UAPI_EPERM);
    KTEST_ASSERT(lockdown_set(LOCKDOWN_INTEGRITY) == -UAPI_EPERM);
    KTEST_ASSERT(lockdown_get() == LOCKDOWN_CONFIDENTIALITY);
    KTEST_ASSERT(lockdown_set((enum lockdown_level)(LOCKDOWN_LEVEL_MAX + 1u)) ==
                 -UAPI_EINVAL);
}

static bool m19_is_guard_page(uint64_t address)
{
    if (address == (uint64_t)(uintptr_t)kernel_stack_guard) {
        return true;
    }
    for (uint32_t cpu = 0; cpu < KERNEL_MAX_CPUS; cpu++) {
        for (unsigned int stack = 0; stack < PERCPU_STACK_COUNT; stack++) {
            if (address == percpu_stack_guard(cpu, stack)) {
                return true;
            }
        }
    }
    for (uint32_t thread = 0; thread < SCHED_MAX_THREADS; thread++) {
        if (address == sched_stack_guard(thread)) {
            return true;
        }
    }
    return false;
}

static bool m19_pages_conform(uint64_t start, uint64_t end, bool writable,
                              bool executable)
{
    for (uint64_t address = start; address < end;
         address += KERNEL_PAGE_SIZE) {
        struct paging_query query;

        /* Stack guards are intentionally unmapped pages inside data/bss. */
        if (m19_is_guard_page(address)) {
            continue;
        }
        if (!paging_query(address, &query)) {
            return false;
        }
        if (!query.present || query.user || query.huge ||
            query.writable != writable || query.executable != executable) {
            return false;
        }
        if (query.writable && query.executable) {
            return false;
        }
    }
    return true;
}

void m19_test_hardening_image_policy(void)
{
    const struct cpu_info *cpu = cpu_get_info();
    const struct cpu_controls *controls = cpu_get_controls();
    struct paging_query query;
    struct exception_record record;
    struct page_fault_error decoded;
    volatile uint64_t *text = (volatile uint64_t *)(uintptr_t)__text_start;
    uint64_t text_before = text[0];
    uint64_t text_after;

    KTEST_ASSERT(m19_pages_conform((uint64_t)(uintptr_t)__text_start,
                                   (uint64_t)(uintptr_t)__text_end,
                                   false, true));
    KTEST_ASSERT(m19_pages_conform((uint64_t)(uintptr_t)__rodata_start,
                                   (uint64_t)(uintptr_t)__rodata_end,
                                   false, false));
    KTEST_ASSERT(m19_pages_conform((uint64_t)(uintptr_t)__data_start,
                                   (uint64_t)(uintptr_t)__bss_end,
                                   true, false));
    KTEST_ASSERT(!paging_query((uint64_t)(uintptr_t)kernel_stack_guard,
                               &query));
    for (uint32_t index = 0; index < KERNEL_MAX_CPUS; index++) {
        for (unsigned int stack = 0; stack < PERCPU_STACK_COUNT; stack++) {
            uint64_t guard = percpu_stack_guard(index, stack);

            KTEST_ASSERT(guard != 0);
            KTEST_ASSERT(!paging_query(guard, &query));
        }
    }
    for (uint32_t thread = 0; thread < SCHED_MAX_THREADS; thread++) {
        uint64_t guard = sched_stack_guard(thread);

        KTEST_ASSERT(guard != 0);
        KTEST_ASSERT(!paging_query(guard, &query));
    }
    KTEST_ASSERT(controls->wp_enabled);
    if (cpu->has_nx) {
        KTEST_ASSERT(controls->nx_enabled);
    }
    if (cpu->has_smep) {
        KTEST_ASSERT(controls->smep_enabled);
    }
    if (cpu->has_smap) {
        KTEST_ASSERT(controls->smap_enabled);
    }

    /*
     * A direct store to executable kernel text must raise a write-protection
     * page fault, and no byte may change. A branch into read-only data must
     * raise an instruction-fetch fault because the mapping is NX.
     */
    exception_probe_arm(EXC_PAGE_FAULT, &record);
    exc_probe_write((volatile void *)(uintptr_t)__text_start, text_before);
    exception_probe_disarm();
    text_after = text[0];
    KTEST_ASSERT(record.valid);
    KTEST_ASSERT(record.vector == EXC_PAGE_FAULT);
    KTEST_ASSERT(page_fault_decode(record.error_code, &decoded));
    KTEST_ASSERT(decoded.present);
    KTEST_ASSERT(decoded.write);
    KTEST_ASSERT(!decoded.user);
    KTEST_ASSERT(!decoded.instruction);
    KTEST_ASSERT(text_after == text_before);

    exception_probe_arm(EXC_PAGE_FAULT, &record);
    exc_probe_execute((void *)(uintptr_t)__rodata_start);
    exception_probe_disarm();
    KTEST_ASSERT(record.valid);
    KTEST_ASSERT(record.vector == EXC_PAGE_FAULT);
    KTEST_ASSERT(page_fault_decode(record.error_code, &decoded));
    KTEST_ASSERT(decoded.present);
    KTEST_ASSERT(!decoded.write);
    KTEST_ASSERT(!decoded.user);
    KTEST_ASSERT(decoded.instruction);
}
