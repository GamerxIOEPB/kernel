#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/ata.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m6_tests.h>
#include <kernel/mm.h>
#include <kernel/module.h>
#include <kernel/paging.h>
#include <kernel/string.h>
#include <kernel/swap.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vm.h>

#define M6_BASE_ISOLATION 0x0000003000000000ull
#define M6_BASE_VMA       0x0000003100000000ull
#define M6_BASE_DEMAND    0x0000003200000000ull
#define M6_BASE_FILE      0x0000003300000000ull
#define M6_BASE_COW       0x0000003400000000ull
#define M6_BASE_SWAP      0x0000003500000000ull
#define M6_WAIT_SECONDS 60u

static bool m6_process_create(struct user_process *process)
{
    memset(process, 0, sizeof(*process));
    process->thread_id = -1;
    process->used = true;
    process->root = paging_create_address_space();
    if (process->root == 0) {
        return false;
    }
    if (!vm_register_process(process)) {
        paging_destroy_address_space(process->root);
        process->root = 0;
        return false;
    }
    process->loaded = true;
    return true;
}

static void m6_fill(uint8_t *buffer, size_t length, uint8_t value)
{
    for (size_t i = 0; i < length; i++) {
        buffer[i] = value;
    }
}

void m6_test_address_space(void)
{
    static struct user_process first;
    static struct user_process second;
    struct paging_query first_query;
    struct paging_query second_query;
    uint64_t address;
    uint64_t first_value = 0x1111222233334444ull;
    uint64_t second_value = 0x5555666677778888ull;

    KTEST_ASSERT(m6_process_create(&first));
    KTEST_ASSERT(m6_process_create(&second));

    address = M6_BASE_ISOLATION;
    KTEST_ASSERT(vm_map(&first, &address, KERNEL_PAGE_SIZE,
                        UAPI_PROT_READ | UAPI_PROT_WRITE,
                        UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS |
                            UAPI_MAP_FIXED,
                        NULL, 0));
    address = M6_BASE_ISOLATION;
    KTEST_ASSERT(vm_map(&second, &address, KERNEL_PAGE_SIZE,
                        UAPI_PROT_READ | UAPI_PROT_WRITE,
                        UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS |
                            UAPI_MAP_FIXED,
                        NULL, 0));

    KTEST_ASSERT(vm_copy_to_process(&first, M6_BASE_ISOLATION, &first_value,
                                    sizeof(first_value)));
    KTEST_ASSERT(vm_copy_to_process(&second, M6_BASE_ISOLATION, &second_value,
                                    sizeof(second_value)));

    KTEST_ASSERT(paging_query_root(first.root, M6_BASE_ISOLATION,
                                   &first_query));
    KTEST_ASSERT(paging_query_root(second.root, M6_BASE_ISOLATION,
                                   &second_query));
    KTEST_ASSERT(first_query.present);
    KTEST_ASSERT(second_query.present);
    KTEST_ASSERT(first_query.user);
    KTEST_ASSERT(second_query.user);
    KTEST_ASSERT(first_query.physical != second_query.physical);

    uint64_t observed = 0;

    KTEST_ASSERT(vm_copy_from_process(&first, &observed, M6_BASE_ISOLATION,
                                      sizeof(observed)));
    KTEST_ASSERT(observed == first_value);
    KTEST_ASSERT(vm_copy_from_process(&second, &observed, M6_BASE_ISOLATION,
                                      sizeof(observed)));
    KTEST_ASSERT(observed == second_value);

    KTEST_ASSERT(!paging_query_root(first.root,
                                    M6_BASE_ISOLATION + KERNEL_PAGE_SIZE,
                                    &first_query));
    KTEST_ASSERT(paging_current_root() == paging_pml4_physical());

    user_process_destroy(&first);
    user_process_destroy(&second);
}

void m6_test_vma_api(void)
{
    static struct user_process process;
    struct vm_area *area;
    const struct vm_stats *stats = vm_get_stats();
    uint64_t address;
    uint64_t auto_address = 0;
    uint64_t splits;

    KTEST_ASSERT(m6_process_create(&process));

    address = M6_BASE_VMA;
    KTEST_ASSERT(vm_map(&process, &address, 3u * KERNEL_PAGE_SIZE,
                        UAPI_PROT_READ | UAPI_PROT_WRITE,
                        UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS |
                            UAPI_MAP_FIXED,
                        NULL, 0));
    KTEST_ASSERT(vm_process_vma_count(&process) == 1);
    area = vm_area_find(&process, M6_BASE_VMA + KERNEL_PAGE_SIZE);
    KTEST_ASSERT(area != NULL);
    KTEST_ASSERT(area->prot == (UAPI_PROT_READ | UAPI_PROT_WRITE));

    splits = stats->vma_splits;
    KTEST_ASSERT(vm_protect(&process, M6_BASE_VMA + KERNEL_PAGE_SIZE,
                            KERNEL_PAGE_SIZE, UAPI_PROT_READ));
    KTEST_ASSERT(vm_process_vma_count(&process) == 3);
    KTEST_ASSERT(stats->vma_splits >= splits + 2u);

    area = vm_area_find(&process, M6_BASE_VMA);
    KTEST_ASSERT(area != NULL);
    KTEST_ASSERT(area->prot == (UAPI_PROT_READ | UAPI_PROT_WRITE));
    area = vm_area_find(&process, M6_BASE_VMA + KERNEL_PAGE_SIZE);
    KTEST_ASSERT(area != NULL);
    KTEST_ASSERT(area->prot == UAPI_PROT_READ);
    area = vm_area_find(&process, M6_BASE_VMA + 2u * KERNEL_PAGE_SIZE);
    KTEST_ASSERT(area != NULL);
    KTEST_ASSERT(area->prot == (UAPI_PROT_READ | UAPI_PROT_WRITE));

    KTEST_ASSERT(vm_process_range_valid(&process, M6_BASE_VMA,
                                        KERNEL_PAGE_SIZE, true));
    KTEST_ASSERT(!vm_process_range_valid(&process,
                                         M6_BASE_VMA + KERNEL_PAGE_SIZE,
                                         KERNEL_PAGE_SIZE, true));
    KTEST_ASSERT(vm_process_range_valid(&process,
                                        M6_BASE_VMA + KERNEL_PAGE_SIZE,
                                        KERNEL_PAGE_SIZE, false));

    KTEST_ASSERT(vm_unmap(&process, M6_BASE_VMA + KERNEL_PAGE_SIZE,
                          KERNEL_PAGE_SIZE));
    KTEST_ASSERT(vm_area_find(&process,
                              M6_BASE_VMA + KERNEL_PAGE_SIZE) == NULL);
    KTEST_ASSERT(vm_process_vma_count(&process) == 2);
    KTEST_ASSERT(vm_unmap(&process, M6_BASE_VMA, KERNEL_PAGE_SIZE));
    KTEST_ASSERT(vm_unmap(&process, M6_BASE_VMA + 2u * KERNEL_PAGE_SIZE,
                          KERNEL_PAGE_SIZE));
    KTEST_ASSERT(vm_process_vma_count(&process) == 0);

    KTEST_ASSERT(vm_map(&process, &auto_address, KERNEL_PAGE_SIZE,
                        UAPI_PROT_READ | UAPI_PROT_WRITE,
                        UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS, NULL, 0));
    KTEST_ASSERT(auto_address >= VM_MMAP_BASE);
    KTEST_ASSERT((auto_address & (KERNEL_PAGE_SIZE - 1u)) == 0);
    KTEST_ASSERT(vm_unmap(&process, auto_address, KERNEL_PAGE_SIZE));

    user_process_destroy(&process);
}

void m6_test_demand_paging(void)
{
    static struct user_process process;
    struct paging_query query;
    const struct vm_stats *stats = vm_get_stats();
    uint64_t address;
    uint64_t value = 0x0123456789ABCDEFull;
    uint64_t observed = 0;
    uint64_t faults;

    KTEST_ASSERT(m6_process_create(&process));
    address = M6_BASE_DEMAND;
    KTEST_ASSERT(vm_map(&process, &address, 2u * KERNEL_PAGE_SIZE,
                        UAPI_PROT_READ | UAPI_PROT_WRITE,
                        UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS |
                            UAPI_MAP_FIXED,
                        NULL, 0));

    KTEST_ASSERT(!paging_query_root(process.root, M6_BASE_DEMAND, &query));
    faults = stats->demand_faults;
    KTEST_ASSERT(vm_copy_to_process(&process, M6_BASE_DEMAND, &value,
                                    sizeof(value)));
    KTEST_ASSERT(stats->demand_faults > faults);
    KTEST_ASSERT(paging_query_root(process.root, M6_BASE_DEMAND, &query));
    KTEST_ASSERT(query.present);
    KTEST_ASSERT(query.user);
    KTEST_ASSERT(query.writable);
    KTEST_ASSERT(!query.executable);

    KTEST_ASSERT(vm_copy_from_process(&process, &observed, M6_BASE_DEMAND,
                                      sizeof(observed)));
    KTEST_ASSERT(observed == value);

    KTEST_ASSERT(vm_protect(&process, M6_BASE_DEMAND, KERNEL_PAGE_SIZE,
                            UAPI_PROT_READ));
    KTEST_ASSERT(!vm_process_range_valid(&process, M6_BASE_DEMAND,
                                         KERNEL_PAGE_SIZE, true));
    KTEST_ASSERT(vm_process_range_valid(&process, M6_BASE_DEMAND,
                                        KERNEL_PAGE_SIZE, false));
    KTEST_ASSERT(vm_protect(&process, M6_BASE_DEMAND, KERNEL_PAGE_SIZE,
                            UAPI_PROT_READ | UAPI_PROT_WRITE));
    KTEST_ASSERT(vm_process_range_valid(&process, M6_BASE_DEMAND,
                                        KERNEL_PAGE_SIZE, true));

    user_process_destroy(&process);
}

void m6_test_file_mapping(void)
{
    static struct user_process process;
    struct vm_file *file;
    const struct vm_stats *stats = vm_get_stats();
    uint8_t pattern[2u * KERNEL_PAGE_SIZE];
    uint8_t buffer[64];
    uint8_t update[16];
    uint8_t readback[16];
    uint8_t byte;
    uint64_t address;
    uint64_t faults;

    for (size_t i = 0; i < sizeof(pattern); i++) {
        pattern[i] = (uint8_t)(i * 13u + 7u);
    }

    file = vm_file_create("m6-file", 2u * KERNEL_PAGE_SIZE, true);
    KTEST_ASSERT(file != NULL);
    KTEST_ASSERT(vm_file_write(file, 0, pattern, sizeof(pattern)) ==
                 (long)sizeof(pattern));
    KTEST_ASSERT(vm_file_size(file) == sizeof(pattern));

    KTEST_ASSERT(m6_process_create(&process));
    address = M6_BASE_FILE;
    KTEST_ASSERT(vm_map(&process, &address, 2u * KERNEL_PAGE_SIZE,
                        UAPI_PROT_READ | UAPI_PROT_WRITE,
                        UAPI_MAP_SHARED | UAPI_MAP_FIXED, file, 0));
    faults = stats->file_faults;
    KTEST_ASSERT(vm_process_range_valid(&process, M6_BASE_FILE,
                                        sizeof(buffer), false));
    KTEST_ASSERT(stats->file_faults > faults);
    KTEST_ASSERT(vm_copy_from_process(&process, buffer, M6_BASE_FILE,
                                      sizeof(buffer)));
    KTEST_ASSERT(memcmp(buffer, pattern, sizeof(buffer)) == 0);

    m6_fill(update, sizeof(update), 0xEE);
    KTEST_ASSERT(vm_copy_to_process(&process,
                                    M6_BASE_FILE + KERNEL_PAGE_SIZE, update,
                                    sizeof(update)));
    KTEST_ASSERT(vm_file_writeback(file));
    KTEST_ASSERT(vm_file_read(file, KERNEL_PAGE_SIZE, readback,
                              sizeof(readback)) == (long)sizeof(readback));
    KTEST_ASSERT(memcmp(readback, update, sizeof(update)) == 0);
    KTEST_ASSERT(vm_unmap(&process, M6_BASE_FILE, 2u * KERNEL_PAGE_SIZE));
    user_process_destroy(&process);

    KTEST_ASSERT(vm_file_write(file, 0, pattern, sizeof(pattern)) ==
                 (long)sizeof(pattern));
    KTEST_ASSERT(m6_process_create(&process));
    address = M6_BASE_FILE + 0x100000;
    KTEST_ASSERT(vm_map(&process, &address, KERNEL_PAGE_SIZE,
                        UAPI_PROT_READ | UAPI_PROT_WRITE,
                        UAPI_MAP_PRIVATE | UAPI_MAP_FIXED, file, 0));
    byte = pattern[0];
    KTEST_ASSERT(vm_process_range_valid(&process, address, 1, false));
    byte = 0x7F;
    KTEST_ASSERT(vm_copy_to_process(&process, address, &byte, 1));
    KTEST_ASSERT(vm_file_writeback(file));
    KTEST_ASSERT(vm_file_read(file, 0, &byte, 1) == 1);
    KTEST_ASSERT(byte == pattern[0]);
    KTEST_ASSERT(vm_copy_from_process(&process, &byte, address, 1));
    KTEST_ASSERT(byte == 0x7F);
    KTEST_ASSERT(vm_unmap(&process, address, KERNEL_PAGE_SIZE));
    user_process_destroy(&process);
    vm_file_unref(file);
}

void m6_test_cow_fork(void)
{
    static struct user_process parent;
    static struct user_process child;
    const struct vm_stats *stats = vm_get_stats();
    uint64_t address;
    uint64_t parent_entry;
    uint64_t child_entry;
    uint64_t parent_physical;
    uint64_t value = 0xA1A2A3A4A5A6A7A8ull;
    uint64_t observed = 0;
    uint64_t cow_faults;

    KTEST_ASSERT(m6_process_create(&parent));
    KTEST_ASSERT(m6_process_create(&child));
    address = M6_BASE_COW;
    KTEST_ASSERT(vm_map(&parent, &address, 2u * KERNEL_PAGE_SIZE,
                        UAPI_PROT_READ | UAPI_PROT_WRITE,
                        UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS |
                            UAPI_MAP_FIXED,
                        NULL, 0));
    KTEST_ASSERT(vm_copy_to_process(&parent, M6_BASE_COW, &value,
                                    sizeof(value)));
    value = 0xB1B2B3B4B5B6B7B8ull;
    KTEST_ASSERT(vm_copy_to_process(&parent,
                                    M6_BASE_COW + KERNEL_PAGE_SIZE, &value,
                                    sizeof(value)));

    cow_faults = stats->cow_faults;
    KTEST_ASSERT(vm_clone(&parent, &child));
    KTEST_ASSERT(child.page_count == parent.page_count);
    KTEST_ASSERT(paging_query_entry_root(parent.root, M6_BASE_COW,
                                         &parent_entry));
    KTEST_ASSERT(paging_query_entry_root(child.root, M6_BASE_COW,
                                         &child_entry));
    KTEST_ASSERT((parent_entry & PAGE_PRESENT) != 0);
    KTEST_ASSERT((child_entry & PAGE_PRESENT) != 0);
    KTEST_ASSERT((parent_entry & PAGE_COW) != 0);
    KTEST_ASSERT((child_entry & PAGE_COW) != 0);
    KTEST_ASSERT((parent_entry & PAGE_WRITE) == 0);
    KTEST_ASSERT((child_entry & PAGE_WRITE) == 0);
    parent_physical = parent_entry & PAGE_ADDRESS_MASK;
    KTEST_ASSERT(parent_physical == (child_entry & PAGE_ADDRESS_MASK));

    value = 0xC1C2C3C4C5C6C7C8ull;
    KTEST_ASSERT(vm_copy_to_process(&parent, M6_BASE_COW, &value,
                                    sizeof(value)));
    KTEST_ASSERT(stats->cow_faults > cow_faults);
    KTEST_ASSERT(paging_query_entry_root(parent.root, M6_BASE_COW,
                                         &parent_entry));
    KTEST_ASSERT((parent_entry & PAGE_WRITE) != 0);
    KTEST_ASSERT((parent_entry & PAGE_ADDRESS_MASK) != parent_physical);
    KTEST_ASSERT(paging_query_entry_root(child.root, M6_BASE_COW,
                                         &child_entry));
    KTEST_ASSERT((child_entry & PAGE_ADDRESS_MASK) == parent_physical);

    KTEST_ASSERT(vm_copy_from_process(&child, &observed, M6_BASE_COW,
                                      sizeof(observed)));
    KTEST_ASSERT(observed == 0xA1A2A3A4A5A6A7A8ull);
    KTEST_ASSERT(vm_copy_from_process(&parent, &observed, M6_BASE_COW,
                                      sizeof(observed)));
    KTEST_ASSERT(observed == value);

    value = 0xD1D2D3D4D5D6D7D8ull;
    KTEST_ASSERT(vm_copy_to_process(&child, M6_BASE_COW, &value,
                                    sizeof(value)));
    KTEST_ASSERT(vm_copy_from_process(&parent, &observed, M6_BASE_COW,
                                      sizeof(observed)));
    KTEST_ASSERT(observed == 0xC1C2C3C4C5C6C7C8ull);
    KTEST_ASSERT(vm_copy_from_process(&child, &observed, M6_BASE_COW,
                                      sizeof(observed)));
    KTEST_ASSERT(observed == value);

    user_process_destroy(&child);
    user_process_destroy(&parent);
}

void m6_test_reclaim_swap(void)
{
    static struct user_process process;
    const struct vm_stats *stats = vm_get_stats();
    uint64_t address;
    uint32_t reclaimed = 0;
    uint32_t swap_entries = 0;
    uint64_t swap_outs;

    KTEST_ASSERT(m6_process_create(&process));
    address = M6_BASE_SWAP;
    KTEST_ASSERT(vm_map(&process, &address, 8u * KERNEL_PAGE_SIZE,
                        UAPI_PROT_READ | UAPI_PROT_WRITE,
                        UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS |
                            UAPI_MAP_FIXED,
                        NULL, 0));
    for (uint32_t page = 0; page < 8u; page++) {
        uint64_t value = 0x9000000000000000ull + page;

        KTEST_ASSERT(vm_copy_to_process(&process,
                                        M6_BASE_SWAP +
                                            (uint64_t)page * KERNEL_PAGE_SIZE,
                                        &value, sizeof(value)));
    }

    swap_outs = stats->swap_outs;
    for (uint32_t attempt = 0; attempt < 4u; attempt++) {
        reclaimed += vm_reclaim_pages(8);
    }
    KTEST_ASSERT(reclaimed >= 1);
    KTEST_ASSERT(stats->swap_outs > swap_outs);

    for (uint32_t page = 0; page < 8u; page++) {
        uint64_t entry;

        if (paging_query_entry_root(process.root,
                                    M6_BASE_SWAP +
                                        (uint64_t)page * KERNEL_PAGE_SIZE,
                                    &entry) &&
            (entry & PAGE_PRESENT) == 0 && (entry & PAGE_SWAP) != 0) {
            swap_entries++;
        }
    }
    KTEST_ASSERT(swap_entries >= 1);
    KTEST_ASSERT(swap_used_slots() >= swap_entries);

    for (uint32_t page = 0; page < 8u; page++) {
        uint64_t observed = 0;

        KTEST_ASSERT(vm_copy_from_process(&process, &observed,
                                          M6_BASE_SWAP +
                                              (uint64_t)page *
                                                  KERNEL_PAGE_SIZE,
                                          sizeof(observed)));
        KTEST_ASSERT(observed == 0x9000000000000000ull + page);
    }
    KTEST_ASSERT(swap_used_slots() == 0);
    KTEST_ASSERT(stats->swap_ins >= swap_entries);

    user_process_destroy(&process);
}

void m6_test_pressure_reclaim(void)
{
    static struct user_process process;
    const struct vm_stats *stats = vm_get_stats();
    uint64_t address;
    uint64_t low_watermark;
    uint64_t pressure_before;
    uint64_t reclaims_before;
    uint64_t value;
    bool faulted;

    KTEST_ASSERT(m6_process_create(&process));
    address = M6_BASE_SWAP + 0x100000;
    KTEST_ASSERT(vm_map(&process, &address, 4u * KERNEL_PAGE_SIZE,
                        UAPI_PROT_READ | UAPI_PROT_WRITE,
                        UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS |
                            UAPI_MAP_FIXED,
                        NULL, 0));
    for (uint32_t page = 0; page < 3u; page++) {
        value = 0xA000000000000000ull + page;
        KTEST_ASSERT(vm_copy_to_process(&process,
                                        address +
                                            (uint64_t)page * KERNEL_PAGE_SIZE,
                                        &value, sizeof(value)));
    }

    low_watermark = vm_low_watermark();
    pressure_before = stats->pressure_reclaims;
    reclaims_before = stats->reclaims;
    vm_set_low_watermark(UINT64_MAX);
    value = 0xA000000000000003ull;
    faulted = vm_copy_to_process(&process,
                                 address + 3u * KERNEL_PAGE_SIZE, &value,
                                 sizeof(value));
    vm_set_low_watermark(low_watermark);

    KTEST_ASSERT(faulted);
    KTEST_ASSERT(stats->pressure_reclaims > pressure_before);
    KTEST_ASSERT(stats->reclaims > reclaims_before);
    for (uint32_t page = 0; page < 4u; page++) {
        uint64_t observed = 0;

        KTEST_ASSERT(vm_copy_from_process(&process, &observed,
                                          address +
                                              (uint64_t)page *
                                                  KERNEL_PAGE_SIZE,
                                          sizeof(observed)));
        KTEST_ASSERT(observed == 0xA000000000000000ull + page);
    }

    user_process_destroy(&process);
}

void m6_test_swap_device(void)
{
    KTEST_ASSERT(swap_available());
    KTEST_ASSERT(swap_slot_count() >= 256);
    KTEST_ASSERT(ata_present());
    KTEST_ASSERT(swap_get_stats()->device);
    KTEST_ASSERT(swap_slot_count() > 256);
    KTEST_ASSERT(vm_swap_roundtrip_test());
}

void m6_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX >= UAPI_SYSCALL_M6_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M5_MAX < UAPI_SYSCALL_M6_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M6_MAX == UAPI_SYS_CLOSE);

    for (uint64_t number = UAPI_SYS_WRITE;
         number <= UAPI_SYSCALL_M6_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0);
    }

    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_MMAP), "mmap") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_MUNMAP), "munmap") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_MPROTECT), "mprotect") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_FORK), "fork") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_WAITPID), "waitpid") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_MEMFD_CREATE),
                        "memfd_create") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_READ), "read") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_LSEEK), "lseek") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_CLOSE), "close") == 0);

    KTEST_ASSERT(!syscall_is_valid(0));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(!syscall_is_valid(UINT64_MAX));
    KTEST_ASSERT(syscall_name(0) == NULL);
    KTEST_ASSERT(syscall_name(UAPI_SYSCALL_MAX + 1u) == NULL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYSCALL_MAX + 1u, 0, 0, 0, 0, 0, 0) ==
                 -UAPI_ENOSYS);
}

void m6_test_user_program(void)
{
    const struct kernel_module *module = module_get(1);
    const struct user_stats *user_stats;
    const struct syscall_stats *syscall_stats;
    static struct user_process process;
    const char *error = NULL;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);
    KTEST_ASSERT(user_process_load_module_index(&process, 1, "/m6test",
                                                &error));
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(process.loaded);
    KTEST_ASSERT(process.pid == 0);
    KTEST_ASSERT(user_process_start(&process));
    KTEST_ASSERT(user_process_wait(&process, M6_WAIT_SECONDS));
    KTEST_ASSERT(process.exit_status == 0);

    user_stats = user_get_stats();
    syscall_stats = syscall_get_stats();
    KTEST_ASSERT(user_stats->forks >= 2);
    KTEST_ASSERT(user_stats->waits >= 2);
    KTEST_ASSERT(user_stats->reaps >= 2);
    KTEST_ASSERT(syscall_stats->mmaps >= 1);
    KTEST_ASSERT(syscall_stats->munmaps >= 1);
    KTEST_ASSERT(syscall_stats->mprotects >= 1);
    KTEST_ASSERT(syscall_stats->forks >= 2);
    KTEST_ASSERT(syscall_stats->waits >= 2);
    KTEST_ASSERT(syscall_stats->memfds >= 2);
    KTEST_ASSERT(syscall_stats->reads >= 1);
    KTEST_ASSERT(syscall_stats->seeks >= 1);
    KTEST_ASSERT(syscall_stats->closes >= 1);
    KTEST_ASSERT(syscall_stats->file_writes >= 1);

    pr_info("m6: ring-3 program pid=%d forks=%llu mmaps=%llu memfds=%llu",
            process.pid, (unsigned long long)user_stats->forks,
            (unsigned long long)syscall_stats->mmaps,
            (unsigned long long)syscall_stats->memfds);

    user_process_destroy(&process);
}
