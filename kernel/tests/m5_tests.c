#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/elf.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m5_tests.h>
#include <kernel/mm.h>
#include <kernel/module.h>
#include <kernel/paging.h>
#include <kernel/sched.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vm.h>

#define M5_WAIT_SECONDS 30u
#define M5_BAD_POINTER ((const void *)(uintptr_t)0x0000000000dead00ull)
#define M5_KERNEL_ADDRESS 0xffffffff80000000ull

static const struct kernel_module *m5_module(void)
{
    return module_get(0);
}

static const struct elf_segment *m5_program_segment(const struct elf_image *image)
{
    for (uint32_t i = 0; i < image->segment_count; i++) {
        if (image->segments[i].executable) {
            return &image->segments[i];
        }
    }
    return NULL;
}

void m5_test_elf_validate(void)
{
    const struct kernel_module *module = m5_module();
    struct elf_image image;
    const char *error = NULL;
    bool saw_executable = false;
    bool saw_writable = false;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);
    KTEST_ASSERT(module->path[0] != '\0');
    KTEST_ASSERT(elf_validate(module->data, module->size, &image, &error));
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(image.entry == USER_IMAGE_BASE);
    KTEST_ASSERT(image.segment_count >= 2);
    KTEST_ASSERT(image.segment_count <= ELF_MAX_LOAD_SEGMENTS);

    for (uint32_t i = 0; i < image.segment_count; i++) {
        const struct elf_segment *segment = &image.segments[i];

        KTEST_ASSERT(segment->memory_size != 0);
        KTEST_ASSERT(segment->file_size <= segment->memory_size);
        KTEST_ASSERT(!(segment->writable && segment->executable));
        KTEST_ASSERT(segment->virtual_address >= USER_IMAGE_BASE);
        KTEST_ASSERT(segment->virtual_address + segment->memory_size <=
                     USER_STACK_TOP - USER_STACK_SIZE);
        saw_executable = saw_executable || segment->executable;
        saw_writable = saw_writable || segment->writable;
    }
    KTEST_ASSERT(saw_executable);
    KTEST_ASSERT(saw_writable);

    const struct elf_segment *entry_segment = m5_program_segment(&image);

    KTEST_ASSERT(entry_segment != NULL);
    KTEST_ASSERT(image.entry >= entry_segment->virtual_address);
    KTEST_ASSERT(image.entry < entry_segment->virtual_address +
                                  entry_segment->memory_size);

    /*
     * Corrupt copies of the real header prove validation rejects malformed
     * images rather than trusting the boot module unconditionally.
     */
    uint8_t header[512];

    KTEST_ASSERT(module->size >= sizeof(header));
    memcpy(header, module->data, sizeof(header));

    header[0] = 0;
    error = NULL;
    KTEST_ASSERT(!elf_validate(header, sizeof(header), &image, &error));
    KTEST_ASSERT(error != NULL);

    memcpy(header, module->data, sizeof(header));
    header[16] = 1; /* e_type = ET_REL */
    KTEST_ASSERT(!elf_validate(header, sizeof(header), &image, &error));
    KTEST_ASSERT(error != NULL);

    memcpy(header, module->data, sizeof(header));
    header[56] = 0; /* e_phnum = 0 */
    header[57] = 0;
    KTEST_ASSERT(!elf_validate(header, sizeof(header), &image, &error));
    KTEST_ASSERT(error != NULL);

    memcpy(header, module->data, sizeof(header));
    uint64_t program_header_offset;

    memcpy(&program_header_offset, &header[32], sizeof(program_header_offset));
    KTEST_ASSERT(program_header_offset + 56u <= sizeof(header));
    uint32_t write_execute = ELF_PF_R | ELF_PF_W | ELF_PF_X;

    memcpy(&header[program_header_offset + 4u], &write_execute,
           sizeof(write_execute));
    KTEST_ASSERT(!elf_validate(header, sizeof(header), &image, &error));
    KTEST_ASSERT(error != NULL);
}

void m5_test_elf_load(void)
{
    const struct kernel_module *module = m5_module();
    struct elf_image image;
    const char *error = NULL;
    static struct user_process process;
    struct paging_query query;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);
    KTEST_ASSERT(elf_validate(module->data, module->size, &image, &error));
    KTEST_ASSERT(user_process_load(&process, module->data, module->size,
                                   "/init", &error));
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(process.loaded);
    KTEST_ASSERT(!process.started);
    KTEST_ASSERT(!process.completed);
    KTEST_ASSERT(process.root != 0);
    KTEST_ASSERT(process.vma_count != 0);
    KTEST_ASSERT(process.entry == image.entry);
    KTEST_ASSERT(process.initial_rsp >= process.stack_bottom);
    KTEST_ASSERT(process.initial_rsp < USER_STACK_TOP);
    KTEST_ASSERT(process.page_count != 0);
    KTEST_ASSERT(process.page_count <= USER_PROCESS_MAX_PAGES);

    KTEST_ASSERT(paging_query_root(process.root, process.entry, &query));
    KTEST_ASSERT(query.present);
    KTEST_ASSERT(query.user);
    KTEST_ASSERT(query.executable);
    KTEST_ASSERT(!query.writable);
    KTEST_ASSERT(!query.huge);

    for (uint32_t i = 0; i < image.segment_count; i++) {
        const struct elf_segment *segment = &image.segments[i];

        KTEST_ASSERT(paging_query_root(process.root,
                                       segment->virtual_address, &query));
        KTEST_ASSERT(query.present);
        KTEST_ASSERT(query.user);
        KTEST_ASSERT(query.executable == segment->executable);
        KTEST_ASSERT(query.writable == segment->writable);
    }

    KTEST_ASSERT(paging_query_root(process.root,
                                   mm_align_down(process.initial_rsp,
                                                 KERNEL_PAGE_SIZE),
                                   &query));
    KTEST_ASSERT(query.present);
    KTEST_ASSERT(query.user);
    KTEST_ASSERT(query.writable);
    KTEST_ASSERT(!query.executable);

    uint8_t bytes[32];
    const struct elf_segment *segment = m5_program_segment(&image);

    KTEST_ASSERT(segment != NULL);
    KTEST_ASSERT(vm_copy_from_process(&process, bytes, process.entry,
                                      sizeof(bytes)));
    KTEST_ASSERT(memcmp(bytes, module->data + segment->offset +
                                    (process.entry - segment->virtual_address),
                        sizeof(bytes)) == 0);

    uint64_t argc = 0;

    KTEST_ASSERT(vm_copy_from_process(&process, &argc, process.initial_rsp,
                                      sizeof(argc)));
    KTEST_ASSERT(argc == 1);

    user_process_destroy(&process);
    KTEST_ASSERT(!process.loaded);
    KTEST_ASSERT(process.page_count == 0);
    KTEST_ASSERT(process.root == 0);
    KTEST_ASSERT(!paging_query(process.entry, &query));
}

void m5_test_syscall_copy(void)
{
    const struct kernel_module *module = m5_module();
    struct elf_image image;
    const char *error = NULL;
    static struct user_process process;
    uint8_t bytes[32];
    uint8_t readback[32];

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);
    KTEST_ASSERT(elf_validate(module->data, module->size, &image, &error));
    KTEST_ASSERT(user_process_load(&process, module->data, module->size,
                                   "/init", &error));

    const struct elf_segment *segment = m5_program_segment(&image);

    KTEST_ASSERT(segment != NULL);
    KTEST_ASSERT(vm_copy_from_process(&process, bytes, process.entry,
                                      sizeof(bytes)));
    KTEST_ASSERT(memcmp(bytes, module->data + segment->offset +
                                    (process.entry - segment->virtual_address),
                        sizeof(bytes)) == 0);

    KTEST_ASSERT(!vm_copy_from_process(&process, readback,
                                       (uint64_t)(uintptr_t)M5_BAD_POINTER,
                                       sizeof(readback)));
    KTEST_ASSERT(!vm_copy_from_process(&process, readback, M5_KERNEL_ADDRESS,
                                       sizeof(readback)));
    KTEST_ASSERT(!vm_process_range_valid(&process, UINT64_MAX - 3u, 8u,
                                         false));

    memset(readback, 0, sizeof(readback));
    KTEST_ASSERT(!vm_copy_to_process(&process, process.entry, bytes,
                                     sizeof(bytes)));
    KTEST_ASSERT(!vm_copy_to_process(&process,
                                     (uint64_t)(uintptr_t)M5_BAD_POINTER,
                                     bytes, sizeof(bytes)));

    uint64_t stack_address = process.stack_bottom + 0x100u;
    uint64_t value = 0x1122334455667788ull;
    uint64_t observed = 0;

    KTEST_ASSERT(vm_process_range_valid(&process, stack_address,
                                        sizeof(value), true));
    KTEST_ASSERT(vm_process_range_valid(&process, 0, 0, false));
    KTEST_ASSERT(vm_copy_to_process(&process, stack_address, &value,
                                    sizeof(value)));
    KTEST_ASSERT(vm_copy_from_process(&process, &observed, stack_address,
                                      sizeof(observed)));
    KTEST_ASSERT(observed == value);
    KTEST_ASSERT(!vm_process_range_valid(&process, stack_address,
                                         USER_ADDRESS_LIMIT, true));

    user_process_destroy(&process);
}

void m5_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX >= UAPI_SYSCALL_M5_MAX);
    KTEST_ASSERT(syscall_count() >= UAPI_SYSCALL_M5_MAX);

    for (uint64_t number = UAPI_SYS_WRITE; number <= UAPI_SYSCALL_M5_MAX;
         number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0);
    }

    KTEST_ASSERT(!syscall_is_valid(0));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(!syscall_is_valid(UINT64_MAX));
    KTEST_ASSERT(syscall_name(0) == NULL);
    KTEST_ASSERT(syscall_name(UAPI_SYSCALL_MAX + 1u) == NULL);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_WRITE), "write") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_EXIT), "exit") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_GETPID), "getpid") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_YIELD), "yield") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_GETTID), "gettid") == 0);

    KTEST_ASSERT(syscall_invoke(0, 0, 0, 0, 0, 0, 0) == -UAPI_ENOSYS);
    KTEST_ASSERT(syscall_invoke(UAPI_SYSCALL_MAX + 1u, 0, 0, 0, 0, 0, 0) ==
                 -UAPI_ENOSYS);
    KTEST_ASSERT(syscall_invoke(UINT64_MAX, 0, 0, 0, 0, 0, 0) ==
                 -UAPI_ENOSYS);
}

void m5_test_user_init(void)
{
    const struct user_stats *user_stats;
    const struct syscall_stats *syscall_stats;
    int status = -1;

    KTEST_ASSERT(user_init());
    KTEST_ASSERT(user_start_init());
    KTEST_ASSERT(user_wait_init(M5_WAIT_SECONDS, &status));
    KTEST_ASSERT(status == 0);

    user_stats = user_get_stats();
    syscall_stats = syscall_get_stats();

    KTEST_ASSERT(user_stats->loaded >= 3);
    KTEST_ASSERT(user_stats->started >= 1);
    KTEST_ASSERT(user_stats->entered >= 1);
    KTEST_ASSERT(user_stats->exited >= 1);
    KTEST_ASSERT(user_stats->faults == 0);
    KTEST_ASSERT(user_stats->rejected_user_ranges >= 1);

    KTEST_ASSERT(syscall_stats->getpid >= 1000);
    KTEST_ASSERT(syscall_stats->yields >= 10);
    KTEST_ASSERT(syscall_stats->writes >= 3);
    KTEST_ASSERT(syscall_stats->gettid >= 1);
    KTEST_ASSERT(syscall_stats->exits >= 1);

    user_destroy_init();
    KTEST_ASSERT(user_current_process() == NULL);

    pr_info("m5: init exited status=0; syscalls getpid=%llu yield=%llu write=%llu exit=%llu",
            (unsigned long long)syscall_stats->getpid,
            (unsigned long long)syscall_stats->yields,
            (unsigned long long)syscall_stats->writes,
            (unsigned long long)syscall_stats->exits);
}
