#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/idt.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m27_tests.h>
#include <kernel/mm.h>
#include <kernel/module.h>
#include <kernel/paging.h>
#include <kernel/percpu.h>
#include <kernel/pmm.h>
#include <kernel/sched.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>

#define M27_PAGE_TABLE_ENTRIES 512u
#define M27_PML4_INDEX(virtual_address) \
    (((virtual_address) >> 39) & (M27_PAGE_TABLE_ENTRIES - 1u))
#define M27_PDPT_INDEX(virtual_address) \
    (((virtual_address) >> 30) & (M27_PAGE_TABLE_ENTRIES - 1u))
#define M27_PD_INDEX(virtual_address) \
    (((virtual_address) >> 21) & (M27_PAGE_TABLE_ENTRIES - 1u))
#define M27_PT_INDEX(virtual_address) \
    (((virtual_address) >> 12) & (M27_PAGE_TABLE_ENTRIES - 1u))
#define M27_USER_MODULE_INDEX 1u
#define M27_WAIT_SECONDS 30u

extern char __kernel_start[];
extern char __kernel_end[];
extern char __text_start[];
extern char __text_end[];
extern char __entry_text_start[];
extern char __entry_text_end[];
extern char __rodata_start[];
extern char __data_start[];
extern char __bss_start[];
extern const uintptr_t isr_stub_table[IDT_ENTRY_COUNT];
extern void kmain(void);
extern void syscall_entry(void);
extern void usermode_enter(uint64_t entry, uint64_t stack_pointer);
extern void usermode_resume(const struct syscall_frame *frame);

struct m27_walk {
    uint64_t entries[4];
    bool huge;
};

/*
 * Walk the four paging levels for one address. The test-only helper keeps the
 * raw U/S and GLOBAL bits visible; paging_query_root() reports only the leaf.
 */
static bool m27_walk_root(uint64_t root_physical, uint64_t virtual_address,
                          struct m27_walk *walk)
{
    uint64_t *table;
    uint64_t indexes[4];

    if (root_physical == 0 || walk == NULL) {
        return false;
    }

    memset(walk, 0, sizeof(*walk));
    indexes[0] = M27_PML4_INDEX(virtual_address);
    indexes[1] = M27_PDPT_INDEX(virtual_address);
    indexes[2] = M27_PD_INDEX(virtual_address);
    indexes[3] = M27_PT_INDEX(virtual_address);
    table = paging_phys_to_virt(root_physical);

    for (uint32_t level = 0; level < 4; level++) {
        uint64_t entry = table[indexes[level]];

        walk->entries[level] = entry;
        if ((entry & PAGE_PRESENT) == 0) {
            return false;
        }
        if ((entry & PAGE_HUGE) != 0) {
            walk->huge = true;
            return level == 2;
        }
        if (level < 3) {
            table = paging_phys_to_virt(entry & PAGE_ADDRESS_MASK);
        }
    }
    return true;
}

static void m27_destroy_test_root(uint64_t root, uint64_t leaf_frame)
{
    if (root != 0) {
        paging_destroy_address_space(root);
    }
    if (leaf_frame != 0) {
        pmm_free_frame(leaf_frame);
    }
}

void m27_test_entry_layout(void)
{
    uint64_t entry_start = (uint64_t)(uintptr_t)__entry_text_start;
    uint64_t entry_end = (uint64_t)(uintptr_t)__entry_text_end;
    uint64_t text_start = (uint64_t)(uintptr_t)__text_start;
    uint64_t text_end = (uint64_t)(uintptr_t)__text_end;
    uint64_t idt = idt_table_address();
    uint64_t kernel_root = paging_pml4_physical();
    uint32_t handlers = 0;

    KTEST_ASSERT(entry_start == text_start);
    KTEST_ASSERT(entry_end > entry_start);
    KTEST_ASSERT((entry_start & (KERNEL_PAGE_SIZE - 1ull)) == 0);
    KTEST_ASSERT((entry_end & (KERNEL_PAGE_SIZE - 1ull)) == 0);
    KTEST_ASSERT(entry_end <= text_end);
    KTEST_ASSERT(entry_start >= (uint64_t)(uintptr_t)__kernel_start);
    KTEST_ASSERT(entry_end <= (uint64_t)(uintptr_t)__kernel_end);

    KTEST_ASSERT(idt != 0);
    KTEST_ASSERT((idt & (KERNEL_PAGE_SIZE - 1ull)) == 0);
    KTEST_ASSERT(idt_table_size() == KERNEL_PAGE_SIZE);

    for (uint32_t vector = 0; vector < IDT_ENTRY_COUNT; vector++) {
        uint64_t handler = isr_stub_table[vector];

        KTEST_ASSERT(handler >= entry_start);
        KTEST_ASSERT(handler < entry_end);
        handlers++;
    }

    KTEST_ASSERT((uint64_t)(uintptr_t)syscall_entry >= entry_start);
    KTEST_ASSERT((uint64_t)(uintptr_t)syscall_entry < entry_end);
    KTEST_ASSERT((uint64_t)(uintptr_t)usermode_enter >= entry_start);
    KTEST_ASSERT((uint64_t)(uintptr_t)usermode_enter < entry_end);
    KTEST_ASSERT((uint64_t)(uintptr_t)usermode_resume >= entry_start);
    KTEST_ASSERT((uint64_t)(uintptr_t)usermode_resume < entry_end);

    KTEST_ASSERT(cpu_read_cr3() == kernel_root);
    for (uint32_t index = 0; index < KERNEL_MAX_CPUS; index++) {
        struct percpu *cpu = percpu_get(index);

        KTEST_ASSERT(cpu != NULL);
        if (percpu_cpu_is_online(index)) {
            KTEST_ASSERT(cpu->kernel_cr3 == kernel_root);
        }
    }

    KTEST_ASSERT(handlers == IDT_ENTRY_COUNT);
    pr_info("m27: KPTI entry layout entry_text=0x%llx-0x%llx pages=%llu idt=0x%llx handlers=%u kernel_cr3=0x%llx",
            (unsigned long long)entry_start, (unsigned long long)entry_end,
            (unsigned long long)((entry_end - entry_start) / KERNEL_PAGE_SIZE),
            (unsigned long long)idt, (unsigned int)handlers,
            (unsigned long long)kernel_root);
}

void m27_test_user_root(void)
{
    struct kpti_stats before;
    struct kpti_stats created;
    struct kpti_stats destroyed;
    struct paging_query query;
    uint64_t kernel_root = paging_pml4_physical();
    uint64_t entry_start = (uint64_t)(uintptr_t)__entry_text_start;
    uint64_t idt = idt_table_address();
    uint64_t percpu_address = (uint64_t)(uintptr_t)percpu_get(0);
    uint64_t ist_bottom =
        percpu_stack_bottom(0, PERCPU_STACK_DOUBLE_FAULT);
    uint64_t sched_bottom = sched_stack_bottom(0);
    uint64_t leaf_frame;
    uint64_t root;
    uint64_t *root_table;
    uint64_t *kernel_table;

    paging_get_kpti_stats(&before);
    root = paging_create_address_space();
    KTEST_ASSERT(root != 0);
    KTEST_ASSERT(root != kernel_root);
    paging_get_kpti_stats(&created);
    KTEST_ASSERT(created.roots_created == before.roots_created + 1u);
    KTEST_ASSERT(created.supervisor_pages > before.supervisor_pages);

    KTEST_ASSERT(paging_query_root(root, entry_start, &query));
    KTEST_ASSERT(query.present && !query.writable && query.executable &&
                 !query.user && !query.huge);
    KTEST_ASSERT(paging_query_root(root, idt, &query));
    KTEST_ASSERT(query.present && !query.writable && !query.executable &&
                 !query.user && !query.huge);
    KTEST_ASSERT(paging_query_root(root, percpu_address, &query));
    KTEST_ASSERT(query.present && query.writable && !query.executable &&
                 !query.user && !query.huge);
    KTEST_ASSERT(query.physical == paging_virt_to_phys(percpu_address));
    KTEST_ASSERT(paging_query_root(root, ist_bottom, &query));
    KTEST_ASSERT(query.present && query.writable && !query.executable &&
                 !query.user);
    KTEST_ASSERT(paging_query_root(root, sched_bottom, &query));
    KTEST_ASSERT(query.present && query.writable && !query.executable &&
                 !query.user);

    leaf_frame = pmm_alloc_frame();
    KTEST_ASSERT(leaf_frame != 0);
    memset(paging_phys_to_virt(leaf_frame), 0, KERNEL_PAGE_SIZE);
    KTEST_ASSERT(paging_map_page_root_noflush(root, USER_IMAGE_BASE, leaf_frame,
                                              PAGE_USER | PAGE_WRITE |
                                                  PAGE_NX));
    KTEST_ASSERT(paging_query_root(root, USER_IMAGE_BASE, &query));
    KTEST_ASSERT(query.present && query.writable && !query.executable &&
                 query.user && !query.huge);
    KTEST_ASSERT(query.physical == leaf_frame);

    root_table = paging_phys_to_virt(root);
    kernel_table = paging_phys_to_virt(kernel_root);
    uint32_t kernel_index =
        M27_PML4_INDEX((uint64_t)(uintptr_t)__text_start);

    KTEST_ASSERT((root_table[M27_PML4_INDEX(USER_IMAGE_BASE)] &
                  PAGE_PRESENT) != 0);
    KTEST_ASSERT((kernel_table[M27_PML4_INDEX(USER_IMAGE_BASE)] &
                  PAGE_PRESENT) == 0);
    KTEST_ASSERT((root_table[kernel_index] & PAGE_PRESENT) != 0);
    KTEST_ASSERT((kernel_table[kernel_index] & PAGE_PRESENT) != 0);
    KTEST_ASSERT((root_table[kernel_index] & PAGE_ADDRESS_MASK) !=
                 (kernel_table[kernel_index] & PAGE_ADDRESS_MASK));

    m27_destroy_test_root(root, leaf_frame);
    paging_get_kpti_stats(&destroyed);
    KTEST_ASSERT(destroyed.roots_destroyed == created.roots_destroyed + 1u);

    pr_info("m27: user root=0x%llx supervisor_pages=%llu user_pages=%llu private_tables=1",
            (unsigned long long)root,
            (unsigned long long)(created.supervisor_pages -
                                 before.supervisor_pages),
            (unsigned long long)(created.user_pages - before.user_pages));
}

void m27_test_isolation(void)
{
    struct paging_query query;
    struct m27_walk walk;
    uint64_t root = paging_create_address_space();
    uint64_t kernel_root = paging_pml4_physical();
    uint64_t entry_start = (uint64_t)(uintptr_t)__entry_text_start;
    uint64_t entry_end = (uint64_t)(uintptr_t)__entry_text_end;
    uint64_t idt = idt_table_address();
    uint64_t hidden[] = {
        (uint64_t)(uintptr_t)__text_start + (entry_end - entry_start),
        (uint64_t)(uintptr_t)__rodata_start,
        (uint64_t)(uintptr_t)__data_start,
        (uint64_t)(uintptr_t)__bss_start,
        (uint64_t)(uintptr_t)&kmain,
        (uint64_t)(uintptr_t)m27_test_isolation,
        boot_hhdm_offset(),
        boot_hhdm_offset() + KERNEL_TWO_MIB,
    };

    KTEST_ASSERT(root != 0);
    for (uint32_t index = 0; index < sizeof(hidden) / sizeof(hidden[0]);
         index++) {
        KTEST_ASSERT(!paging_query_root(root, hidden[index], &query) ||
                     !query.present);
    }

    /*
     * Supervisor mappings must have U/S clear at every level, not only in the
     * leaf entry. This is what makes the entry text and IDT unusable from
     * CPL3 even though their addresses are present in the process root.
     */
    KTEST_ASSERT(m27_walk_root(root, entry_start, &walk));
    for (uint32_t level = 0; level < 4; level++) {
        KTEST_ASSERT((walk.entries[level] & PAGE_PRESENT) != 0);
        KTEST_ASSERT((walk.entries[level] & PAGE_USER) == 0);
    }
    KTEST_ASSERT(paging_query_root(root, entry_start, &query));
    KTEST_ASSERT(query.executable && !query.writable && !query.user);

    KTEST_ASSERT(m27_walk_root(root, idt, &walk));
    for (uint32_t level = 0; level < 4; level++) {
        KTEST_ASSERT((walk.entries[level] & PAGE_PRESENT) != 0);
        KTEST_ASSERT((walk.entries[level] & PAGE_USER) == 0);
    }
    KTEST_ASSERT(paging_query_root(root, idt, &query));
    KTEST_ASSERT(!query.executable && !query.writable && !query.user);

    /* The kernel root remains the complete direct-map/kernel root. */
    KTEST_ASSERT(paging_query_root(kernel_root, entry_start, &query));
    KTEST_ASSERT(query.present && !query.user);
    KTEST_ASSERT(paging_query_root(kernel_root, boot_hhdm_offset(), &query));
    KTEST_ASSERT(query.present && query.huge && !query.user);

    paging_destroy_address_space(root);
    pr_info("m27: user/kernel isolation kernel_text=absent rodata=absent data=absent hhdm=absent us=supervisor");
}

void m27_test_transitions(void)
{
    const struct kernel_module *module = module_get(M27_USER_MODULE_INDEX);
    const char *error = NULL;
    static struct user_process process;
    struct kpti_stats before;
    struct kpti_stats running;
    struct kpti_stats destroyed;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);

    paging_get_kpti_stats(&before);
    KTEST_ASSERT(user_process_load_module_index(&process, M27_USER_MODULE_INDEX,
                                                "/m6test", &error));
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(process.loaded);
    KTEST_ASSERT(user_process_start(&process));
    KTEST_ASSERT(user_process_wait(&process, M27_WAIT_SECONDS));
    KTEST_ASSERT(process.exit_status == 0);

    paging_get_kpti_stats(&running);
    KTEST_ASSERT(running.roots_created > before.roots_created);
    KTEST_ASSERT(running.user_entries > before.user_entries);
    KTEST_ASSERT(running.user_returns > before.user_returns);
    KTEST_ASSERT(running.user_entries - before.user_entries >= 2u);

    user_process_destroy(&process);
    paging_get_kpti_stats(&destroyed);
    KTEST_ASSERT(destroyed.roots_destroyed > before.roots_destroyed);
    KTEST_ASSERT(destroyed.user_entries >= running.user_entries);
    KTEST_ASSERT(destroyed.user_returns >= running.user_returns);

    pr_info("m27: user transitions entries=%llu returns=%llu roots_created=%llu roots_destroyed=%llu",
            (unsigned long long)(running.user_entries - before.user_entries),
            (unsigned long long)(running.user_returns - before.user_returns),
            (unsigned long long)(running.roots_created - before.roots_created),
            (unsigned long long)(destroyed.roots_destroyed -
                                 before.roots_destroyed));
}

void m27_test_hhdm_non_global(void)
{
    uint64_t kernel_root = paging_pml4_physical();
    uint64_t hhdm = boot_hhdm_offset();
    uint64_t addresses[] = {
        hhdm,
        hhdm + KERNEL_TWO_MIB,
        hhdm + 0x100000000ull - KERNEL_TWO_MIB,
    };
    uint64_t user_root;

    KTEST_ASSERT(hhdm != 0);
    KTEST_ASSERT((hhdm & (KERNEL_TWO_MIB - 1ull)) == 0);

    for (uint32_t index = 0; index < sizeof(addresses) / sizeof(addresses[0]);
         index++) {
        struct m27_walk walk;

        KTEST_ASSERT(m27_walk_root(kernel_root, addresses[index], &walk));
        KTEST_ASSERT(walk.huge);
        KTEST_ASSERT((walk.entries[2] & PAGE_PRESENT) != 0);
        KTEST_ASSERT((walk.entries[2] & PAGE_HUGE) != 0);
        KTEST_ASSERT((walk.entries[2] & PAGE_WRITE) != 0);
        KTEST_ASSERT((walk.entries[2] & PAGE_NX) != 0);
        KTEST_ASSERT((walk.entries[2] & PAGE_GLOBAL) == 0);
    }

    user_root = paging_create_address_space();
    KTEST_ASSERT(user_root != 0);
    for (uint32_t index = 0; index < sizeof(addresses) / sizeof(addresses[0]);
         index++) {
        struct paging_query query;

        KTEST_ASSERT(!paging_query_root(user_root, addresses[index], &query) ||
                     !query.present);
    }
    paging_destroy_address_space(user_root);

    pr_info("m27: HHDM mappings non-global entries=%u offset=0x%llx user_root_absent=1",
            (unsigned int)(sizeof(addresses) / sizeof(addresses[0])),
            (unsigned long long)hhdm);
}

void m27_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M49_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M27_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M26_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M25_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);

    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0);
    }
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_AUDIT_STREAM),
                        "audit_stream") == 0);

    pr_info("m27: syscall table unchanged count=%u abi=%u kpti=1",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX);
}
