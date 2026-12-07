#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/cet.h>
#include <kernel/cpu.h>
#include <kernel/exceptions.h>
#include <kernel/idt.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m29_tests.h>
#include <kernel/mm.h>
#include <kernel/paging.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>
#include <kernel/vm.h>
#define M29_WAIT_SECONDS 30u
#define M29_FALLBACK_STATUS 42
#define M29_SHADOW_PAGES (UAPI_USER_SHADOW_STACK_SIZE / KERNEL_PAGE_SIZE)

extern uint64_t m29_ibt_target_valid(uint64_t value);
extern uint64_t m29_ibt_target_invalid(uint64_t value);
extern uint64_t m29_ibt_dispatch(void *target, uint64_t argument);
extern void isr_test_cp(void);

static struct user_process m29_process;
static struct user_process m29_child;
static uint8_t m29_elf[64u * 1024u];

static struct vfs_cred m29_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static long m29_read_program(void)
{
    struct vfs_file *file = NULL;
    long length;

    if (vfs_open("/bin/m29test", UAPI_O_RDONLY, 0, m29_root_cred(), &file) !=
        0) {
        return -1;
    }
    length = vfs_read(file, 0, m29_elf, sizeof(m29_elf));
    vfs_file_put(file);
    if (length <= 0 || (size_t)length >= sizeof(m29_elf)) {
        return -1;
    }
    return length;
}

static bool m29_load_program(const char *argument0)
{
    const char *error = NULL;
    long length = m29_read_program();

    if (length <= 0) {
        return false;
    }
    memset(&m29_process, 0, sizeof(m29_process));
    if (!user_process_load(&m29_process, m29_elf, (size_t)length, argument0,
                           &error)) {
        pr_error("m29: user load failed: %s",
                 error != NULL ? error : "unknown error");
        return false;
    }
    return true;
}

static struct vm_area *m29_shadow_area(struct user_process *process)
{
    for (uint32_t i = 0; i < process->vma_count; i++) {
        if (process->vmas[i].type == VM_AREA_SHADOW_STACK) {
            return &process->vmas[i];
        }
    }
    return NULL;
}

void m29_test_cet_cpuid(void)
{
    const struct cpu_info *info = cpu_get_info();

    KTEST_ASSERT(info != NULL);

    /*
     * CPUID.7.0:ECX[7] is CET-SS and CPUID.7.0:EDX[20] is CET-IBT. Either
     * feature requires CR4.CET; each control is claimed only when its own
     * capability bit is present.
     */
    if (info->has_cet_ss || info->has_cet_ibt) {
        KTEST_ASSERT(cpu_get_controls()->cet_enabled);
    } else {
        KTEST_ASSERT(!cpu_get_controls()->cet_enabled);
    }
    if (info->has_cet_ss) {
        KTEST_ASSERT(cpu_get_controls()->user_shstk_enabled);
    } else {
        KTEST_ASSERT(!cpu_get_controls()->user_shstk_enabled);
    }
    if (info->has_cet_ibt) {
        KTEST_ASSERT(cpu_get_controls()->kernel_ibt_enabled);
    } else {
        KTEST_ASSERT(!cpu_get_controls()->kernel_ibt_enabled);
    }

    pr_info("m29: CET CPUID ss=%s ibt=%s",
            info->has_cet_ss ? "yes" : "no",
            info->has_cet_ibt ? "yes" : "no");
}

void m29_test_cet_controls(void)
{
    const struct cpu_info *info = cpu_get_info();
    const struct cpu_controls *controls = cpu_get_controls();
    uint64_t cr4 = cpu_read_cr4();

    KTEST_ASSERT(info != NULL);
    KTEST_ASSERT(controls != NULL);
    KTEST_ASSERT(((cr4 & CR4_CET) != 0) == controls->cet_enabled);

    if (info->has_cet_ibt) {
        uint64_t s_cet = cpu_read_msr(MSR_IA32_S_CET);

        KTEST_ASSERT((s_cet & CET_ENDBR_EN) != 0);
        KTEST_ASSERT((s_cet & CET_SHSTK_EN) == 0);
    }
    if (info->has_cet_ss) {
        uint64_t u_cet = cpu_read_msr(MSR_IA32_U_CET);

        KTEST_ASSERT((u_cet & CET_SHSTK_EN) != 0);
        KTEST_ASSERT((u_cet & CET_WRSS_EN) == 0);
        KTEST_ASSERT((u_cet & CET_ENDBR_EN) == 0);
    }

    pr_info("m29: CET controls cr4=0x%llx cet=%s ibt=%s shstk=%s kernel_shstk=disabled wrss=disabled",
            (unsigned long long)cr4,
            controls->cet_enabled ? "yes" : "no",
            controls->kernel_ibt_enabled ? "yes" : "no",
            controls->user_shstk_enabled ? "yes" : "no");
}

static bool m29_synthetic_process(struct user_process *process)
{
    memset(process, 0, sizeof(*process));
    process->thread_id = -1;
    process->used = true;
    process->loaded = true;
    process->root = paging_create_address_space();
    if (process->root == 0) {
        return false;
    }
    if (!vm_register_process(process)) {
        paging_destroy_address_space(process->root);
        process->root = 0;
        return false;
    }
    return true;
}

static void m29_verify_shadow_stack_pages(struct user_process *process)
{
    struct vm_area *area = m29_shadow_area(process);
    uint64_t entry;

    KTEST_ASSERT(area != NULL);
    KTEST_ASSERT(area->start == UAPI_USER_SHADOW_STACK_BASE);
    KTEST_ASSERT(area->end == UAPI_USER_SHADOW_STACK_TOP);
    KTEST_ASSERT(area->type == VM_AREA_SHADOW_STACK);
    KTEST_ASSERT((area->prot & UAPI_PROT_WRITE) == 0);

    for (uint64_t page = UAPI_USER_SHADOW_STACK_BASE;
         page < UAPI_USER_SHADOW_STACK_TOP; page += KERNEL_PAGE_SIZE) {
        KTEST_ASSERT(paging_query_entry_root(process->root, page, &entry));
        KTEST_ASSERT((entry & PAGE_PRESENT) != 0);
        KTEST_ASSERT((entry & PAGE_USER) != 0);
        KTEST_ASSERT((entry & PAGE_WRITE) == 0);
        KTEST_ASSERT((entry & PAGE_DIRTY) != 0);
        KTEST_ASSERT((entry & PAGE_NX) != 0);
        KTEST_ASSERT((entry & PAGE_COW) == 0);
    }

    /*
     * The architectural Write=0,Dirty=1 encoding must be protected from
     * ordinary address-space operations: ring 3 cannot mprotect or unmap its
     * own shadow stack, and MMAP_FIXED cannot replace it.
     */
    KTEST_ASSERT(!vm_protect(process, UAPI_USER_SHADOW_STACK_BASE,
                             UAPI_USER_SHADOW_STACK_SIZE,
                             UAPI_PROT_READ | UAPI_PROT_WRITE));
    KTEST_ASSERT(!vm_unmap(process, UAPI_USER_SHADOW_STACK_BASE,
                           UAPI_USER_SHADOW_STACK_SIZE));
    KTEST_ASSERT(!vm_area_add(process, UAPI_USER_SHADOW_STACK_BASE,
                              UAPI_USER_SHADOW_STACK_TOP,
                              UAPI_PROT_READ | UAPI_PROT_WRITE,
                              UAPI_MAP_PRIVATE, VM_AREA_ANON, NULL, 0));
    KTEST_ASSERT(paging_query_entry_root(process->root,
                                         UAPI_USER_SHADOW_STACK_BASE,
                                         &entry));
    KTEST_ASSERT((entry & PAGE_WRITE) == 0);
    KTEST_ASSERT((entry & PAGE_DIRTY) != 0);
}

void m29_test_cet_decode(void)
{
    struct cet_stats before = *cet_get_stats();
    struct cet_stats after;

    KTEST_ASSERT(strcmp(cet_cp_reason(CET_CP_NEAR_RET), "near ret") == 0);
    KTEST_ASSERT(strcmp(cet_cp_reason(CET_CP_FAR_IRET), "far/iret") == 0);
    KTEST_ASSERT(strcmp(cet_cp_reason(CET_CP_ENDBR), "endbranch") == 0);
    KTEST_ASSERT(strcmp(cet_cp_reason(CET_CP_RSTORSSP), "rstorssp") == 0);
    KTEST_ASSERT(strcmp(cet_cp_reason(CET_CP_SETSSBSY), "setssbsy") == 0);
    KTEST_ASSERT(strcmp(cet_cp_reason(CET_CP_UNKNOWN), "unknown") == 0);
    KTEST_ASSERT(strcmp(cet_cp_reason(CET_CP_NEAR_RET | CET_CP_ENCL),
                        "near ret") == 0);

    /*
     * Exercise the accounting helpers with synthetic error codes. This is the
     * platform-independent half of #CP handling; the hardware half only runs
     * on a CET-capable CPU.
     */
    cet_record_shadow_stack_map(3);
    cet_record_shadow_stack_fork();
    cet_record_shadow_stack_fault();
    cet_record_user_cp(CET_CP_NEAR_RET);
    cet_record_user_cp(CET_CP_FAR_IRET);
    cet_record_user_cp(CET_CP_ENDBR);
    cet_record_user_cp(CET_CP_RSTORSSP);
    cet_record_user_cp(CET_CP_SETSSBSY);

    after = *cet_get_stats();
    KTEST_ASSERT(after.shadow_stack_maps == before.shadow_stack_maps + 1u);
    KTEST_ASSERT(after.shadow_stack_pages == before.shadow_stack_pages + 3u);
    KTEST_ASSERT(after.shadow_stack_forks == before.shadow_stack_forks + 1u);
    KTEST_ASSERT(after.shadow_stack_faults == before.shadow_stack_faults + 1u);
    KTEST_ASSERT(after.user_cp_faults == before.user_cp_faults + 5u);
    KTEST_ASSERT(after.user_ret_faults == before.user_ret_faults + 1u);
    KTEST_ASSERT(after.user_iret_faults == before.user_iret_faults + 1u);
    KTEST_ASSERT(after.user_endbr_faults == before.user_endbr_faults + 1u);
    KTEST_ASSERT(after.user_cp_other == before.user_cp_other + 2u);

    pr_info("m29: #CP decode near-ret/far-iret/endbr/rstorssp/setssbsy accounted");
}

void m29_test_shadow_stack_map(void)
{
    const struct cpu_controls *controls = cpu_get_controls();
    struct vm_stats vm_before = *vm_get_stats();
    struct cet_stats cet_before = *cet_get_stats();

    KTEST_ASSERT(m29_load_program("m29test"));

    if (!controls->user_shstk_enabled) {
        KTEST_ASSERT(m29_shadow_area(&m29_process) == NULL);
        KTEST_ASSERT(m29_process.shadow_stack_base == 0);
        KTEST_ASSERT(m29_process.shadow_stack_top == 0);
        KTEST_ASSERT(!vm_protect(&m29_process, UAPI_USER_SHADOW_STACK_BASE,
                                 UAPI_USER_SHADOW_STACK_SIZE,
                                 UAPI_PROT_READ));
        user_process_destroy(&m29_process);
        pr_info("m29: loaded process has no shadow stack (SHSTK unavailable)");
    } else {
        KTEST_ASSERT(m29_shadow_area(&m29_process) != NULL);
        KTEST_ASSERT(m29_process.shadow_stack_base ==
                     UAPI_USER_SHADOW_STACK_BASE);
        KTEST_ASSERT(m29_process.shadow_stack_top ==
                     UAPI_USER_SHADOW_STACK_TOP);
        KTEST_ASSERT(vm_get_stats()->shadow_stack_maps ==
                     vm_before.shadow_stack_maps + 1u);
        KTEST_ASSERT(vm_get_stats()->shadow_stack_pages ==
                     vm_before.shadow_stack_pages + M29_SHADOW_PAGES);
        KTEST_ASSERT(cet_get_stats()->shadow_stack_maps ==
                     cet_before.shadow_stack_maps + 1u);
        KTEST_ASSERT(cet_get_stats()->shadow_stack_pages ==
                     cet_before.shadow_stack_pages + M29_SHADOW_PAGES);
        m29_verify_shadow_stack_pages(&m29_process);
        user_process_destroy(&m29_process);
        pr_info("m29: loaded process shadow stack base=0x%llx top=0x%llx pages=%u",
                (unsigned long long)UAPI_USER_SHADOW_STACK_BASE,
                (unsigned long long)UAPI_USER_SHADOW_STACK_TOP,
                (unsigned int)M29_SHADOW_PAGES);
    }

    /*
     * The mapping primitive is hardware-independent. Exercise it on every
     * CPU so the PTE encoding, statistics, and address-space guards remain
     * testable even when the host cannot execute CET shadow stacks.
     */
    vm_before = *vm_get_stats();
    cet_before = *cet_get_stats();
    KTEST_ASSERT(m29_synthetic_process(&m29_process));
    KTEST_ASSERT(vm_shadow_stack_create(&m29_process,
                                        UAPI_USER_SHADOW_STACK_BASE,
                                        UAPI_USER_SHADOW_STACK_SIZE));
    KTEST_ASSERT(vm_get_stats()->shadow_stack_maps ==
                 vm_before.shadow_stack_maps + 1u);
    KTEST_ASSERT(vm_get_stats()->shadow_stack_pages ==
                 vm_before.shadow_stack_pages + M29_SHADOW_PAGES);
    KTEST_ASSERT(cet_get_stats()->shadow_stack_maps ==
                 cet_before.shadow_stack_maps + 1u);
    KTEST_ASSERT(cet_get_stats()->shadow_stack_pages ==
                 cet_before.shadow_stack_pages + M29_SHADOW_PAGES);
    m29_verify_shadow_stack_pages(&m29_process);
    user_process_destroy(&m29_process);
    pr_info("m29: shadow-stack mapping primitive base=0x%llx pages=%u write=0 dirty=1 nx=1",
            (unsigned long long)UAPI_USER_SHADOW_STACK_BASE,
            (unsigned int)M29_SHADOW_PAGES);
}

void m29_test_shadow_stack_fork_copy(void)
{
    uint64_t pages_before;

    KTEST_ASSERT(m29_synthetic_process(&m29_process));
    KTEST_ASSERT(vm_shadow_stack_create(&m29_process,
                                        UAPI_USER_SHADOW_STACK_BASE,
                                        UAPI_USER_SHADOW_STACK_SIZE));

    /* Seed every page with a unique byte, as a live shadow stack would be. */
    for (uint64_t page = UAPI_USER_SHADOW_STACK_BASE;
         page < UAPI_USER_SHADOW_STACK_TOP; page += KERNEL_PAGE_SIZE) {
        uint64_t entry;

        KTEST_ASSERT(paging_query_entry_root(m29_process.root, page, &entry));
        ((volatile uint8_t *)paging_phys_to_virt(entry & PAGE_ADDRESS_MASK))[0] =
            (uint8_t)((page - UAPI_USER_SHADOW_STACK_BASE) / KERNEL_PAGE_SIZE);
    }

    memset(&m29_child, 0, sizeof(m29_child));
    m29_child.thread_id = -1;
    m29_child.used = true;
    m29_child.loaded = true;
    m29_child.root = paging_create_address_space();
    KTEST_ASSERT(m29_child.root != 0);
    KTEST_ASSERT(vm_register_process(&m29_child));

    pages_before = vm_get_stats()->shadow_stack_pages;
    KTEST_ASSERT(vm_clone(&m29_process, &m29_child));
    KTEST_ASSERT(vm_get_stats()->shadow_stack_pages ==
                 pages_before + M29_SHADOW_PAGES);

    for (uint64_t page = UAPI_USER_SHADOW_STACK_BASE;
         page < UAPI_USER_SHADOW_STACK_TOP; page += KERNEL_PAGE_SIZE) {
        uint64_t parent_entry;
        uint64_t child_entry;

        KTEST_ASSERT(paging_query_entry_root(m29_process.root, page,
                                             &parent_entry));
        KTEST_ASSERT(paging_query_entry_root(m29_child.root, page,
                                             &child_entry));
        KTEST_ASSERT((parent_entry & PAGE_PRESENT) != 0);
        KTEST_ASSERT((child_entry & PAGE_PRESENT) != 0);
        KTEST_ASSERT((parent_entry & PAGE_WRITE) == 0);
        KTEST_ASSERT((parent_entry & PAGE_COW) == 0);
        KTEST_ASSERT((child_entry & PAGE_WRITE) == 0);
        KTEST_ASSERT((child_entry & PAGE_COW) == 0);
        KTEST_ASSERT((child_entry & PAGE_DIRTY) != 0);
        KTEST_ASSERT((child_entry & PAGE_NX) != 0);
        KTEST_ASSERT((parent_entry & PAGE_ADDRESS_MASK) !=
                     (child_entry & PAGE_ADDRESS_MASK));
        KTEST_ASSERT(((const uint8_t *)paging_phys_to_virt(
                          parent_entry & PAGE_ADDRESS_MASK))[0] ==
                     (uint8_t)((page - UAPI_USER_SHADOW_STACK_BASE) /
                               KERNEL_PAGE_SIZE));
        KTEST_ASSERT(((const uint8_t *)paging_phys_to_virt(
                          child_entry & PAGE_ADDRESS_MASK))[0] ==
                     (uint8_t)((page - UAPI_USER_SHADOW_STACK_BASE) /
                               KERNEL_PAGE_SIZE));
    }

    /* The child's copy is still a protected shadow stack. */
    KTEST_ASSERT(!vm_unmap(&m29_child, UAPI_USER_SHADOW_STACK_BASE,
                           UAPI_USER_SHADOW_STACK_SIZE));
    KTEST_ASSERT(!vm_protect(&m29_child, UAPI_USER_SHADOW_STACK_BASE,
                             UAPI_USER_SHADOW_STACK_SIZE,
                             UAPI_PROT_READ | UAPI_PROT_WRITE));

    user_process_destroy(&m29_child);
    user_process_destroy(&m29_process);
    pr_info("m29: shadow stack fork deep-copied pages=%u parent_cow=0 child_cow=0 contents=equal",
            (unsigned int)M29_SHADOW_PAGES);
}

void m29_test_user_vector21(void)
{
    struct cet_stats before = *cet_get_stats();
    bool loaded;
    bool started = false;
    bool waited = false;

    loaded = m29_load_program("m29test-int21");
    if (loaded) {
        /*
         * "int n" does not push an error code, so point vector 21 at a stub
         * that supplies a synthetic one. The C handler, accounting, process
         * termination, and 128+vector exit convention are the real paths;
         * only the hardware-generated error code is replaced.
         */
        idt_install_user_vector(EXC_CONTROL_PROTECTION,
                                (uint64_t)(uintptr_t)isr_test_cp);
        started = user_process_start(&m29_process);
        if (started) {
            waited = user_process_wait(&m29_process, M29_WAIT_SECONDS);
        }
        idt_restore_vector(EXC_CONTROL_PROTECTION);
    }

    KTEST_ASSERT(loaded);
    KTEST_ASSERT(started);
    KTEST_ASSERT(waited);
    KTEST_ASSERT(m29_process.exit_status ==
                 UAPI_USER_CET_CONTROL_PROTECTION_EXIT);
    KTEST_ASSERT(m29_process.failed);
    KTEST_ASSERT(cet_get_stats()->user_cp_faults ==
                 before.user_cp_faults + 1u);
    KTEST_ASSERT(cet_get_stats()->user_cp_other ==
                 before.user_cp_other + 1u);

    user_process_destroy(&m29_process);
    pr_info("m29: software vector 21 terminated status=%d user_cp_delta=%llu",
            UAPI_USER_CET_CONTROL_PROTECTION_EXIT,
            (unsigned long long)(cet_get_stats()->user_cp_faults -
                                 before.user_cp_faults));
}

void m29_test_shadow_stack_user(void)
{
    const struct cpu_controls *controls = cpu_get_controls();
    struct cet_stats before = *cet_get_stats();
    struct user_stats user_before = *user_get_stats();
    bool active = controls->user_shstk_enabled;
    int expected = active ? UAPI_USER_CET_CONTROL_PROTECTION_EXIT
                          : M29_FALLBACK_STATUS;

    KTEST_ASSERT(m29_load_program("m29test"));
    KTEST_ASSERT(user_process_start(&m29_process));
    KTEST_ASSERT(user_process_wait(&m29_process, M29_WAIT_SECONDS));
    KTEST_ASSERT(m29_process.exit_status == expected);
    KTEST_ASSERT(m29_process.failed);

    const struct cet_stats *after = cet_get_stats();

    KTEST_ASSERT(user_get_stats()->forks == user_before.forks + 1u);
    if (active) {
        KTEST_ASSERT(after->shadow_stack_maps ==
                     before.shadow_stack_maps + 1u);
        KTEST_ASSERT(after->shadow_stack_pages ==
                     before.shadow_stack_pages + M29_SHADOW_PAGES);
        KTEST_ASSERT(after->shadow_stack_forks ==
                     before.shadow_stack_forks + 1u);
        KTEST_ASSERT(after->user_cp_faults == before.user_cp_faults + 1u);
        KTEST_ASSERT(after->user_ret_faults == before.user_ret_faults + 1u);
    } else {
        KTEST_ASSERT(after->shadow_stack_maps == before.shadow_stack_maps);
        KTEST_ASSERT(after->shadow_stack_pages == before.shadow_stack_pages);
        KTEST_ASSERT(after->shadow_stack_forks == before.shadow_stack_forks);
        KTEST_ASSERT(after->user_cp_faults == before.user_cp_faults);
    }

    user_process_destroy(&m29_process);
    pr_info("m29: user shadow-stack workload active=%s status=%d fork_ok=yes cp=%llu",
            active ? "yes" : "no", expected,
            (unsigned long long)(after->user_cp_faults -
                                 before.user_cp_faults));
}

static uint64_t m29_c_endbr_target(uint64_t value)
{
    return value + 1u;
}

void m29_test_ibt(void)
{
    const struct cpu_controls *controls = cpu_get_controls();
    const uint8_t *asm_entry = (const uint8_t *)(uintptr_t)m29_ibt_target_valid;
    const uint8_t *c_entry = (const uint8_t *)(uintptr_t)m29_c_endbr_target;

    /* ENDBR64 = F3 0F 1E FA. */
    KTEST_ASSERT(asm_entry[0] == 0xF3u);
    KTEST_ASSERT(asm_entry[1] == 0x0Fu);
    KTEST_ASSERT(asm_entry[2] == 0x1Eu);
    KTEST_ASSERT(asm_entry[3] == 0xFAu);
    KTEST_ASSERT(c_entry[0] == 0xF3u);
    KTEST_ASSERT(c_entry[1] == 0x0Fu);
    KTEST_ASSERT(c_entry[2] == 0x1Eu);
    KTEST_ASSERT(c_entry[3] == 0xFAu);

    KTEST_ASSERT(m29_ibt_target_valid(41u) == 42u);
    KTEST_ASSERT(m29_ibt_dispatch((void *)(uintptr_t)m29_c_endbr_target,
                                  41u) == 42u);

    if (controls->kernel_ibt_enabled) {
        struct exception_record record;

        memset(&record, 0, sizeof(record));
        exception_probe_arm(EXC_CONTROL_PROTECTION, &record);
        (void)m29_ibt_dispatch((void *)(uintptr_t)m29_ibt_target_invalid,
                               41u);
        exception_probe_disarm();

        KTEST_ASSERT(record.valid);
        KTEST_ASSERT(record.vector == EXC_CONTROL_PROTECTION);
        KTEST_ASSERT((record.error_code & CET_CP_EC_MASK) == CET_CP_ENDBR);
        KTEST_ASSERT(strcmp(cet_cp_reason(record.error_code), "endbranch") ==
                     0);
        pr_info("m29: IBT rejected non-ENDBR target error=0x%llx reason=%s",
                (unsigned long long)record.error_code,
                cet_cp_reason(record.error_code));
    } else {
        KTEST_ASSERT(m29_ibt_dispatch((void *)(uintptr_t)m29_ibt_target_invalid,
                                      41u) == 43u);
        pr_info("m29: IBT unavailable; indirect target executed unmarked");
    }
}

void m29_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M49_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M29_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M28_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);

    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0);
    }
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_AUDIT_STREAM),
                        "audit_stream") == 0);

    pr_info("m29: syscall table unchanged count=%u abi=%u shadow_stack_top=0x%llx",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX,
            (unsigned long long)UAPI_USER_SHADOW_STACK_TOP);
}
