#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/atomic.h>
#include <kernel/boot.h>
#include <kernel/compiler.h>
#include <kernel/cpu.h>
#include <kernel/elf.h>
#include <kernel/exceptions.h>
#include <kernel/io.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/module.h>
#include <kernel/paging.h>
#include <kernel/panic.h>
#include <kernel/percpu.h>
#include <kernel/pmm.h>
#include <kernel/sched.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>

#define USER_INIT_PID 1
#define USER_IRQ_FLAG (1ull << 9)

_Static_assert(offsetof(struct percpu, syscall_stack_top) == 8,
               "syscall_stack_top must stay at gs:8");
_Static_assert(offsetof(struct percpu, syscall_user_rsp) == 16,
               "syscall_user_rsp must stay at gs:16");

extern void usermode_enter(uint64_t entry, uint64_t stack_pointer)
    KERNEL_NORETURN;

static struct user_stats statistics;
static struct user_process *active_process;
static struct user_process init_process;
static bool user_initialized;
static bool init_started;

static uint64_t user_tsc_frequency(void)
{
    uint64_t frequency = boot_tsc_frequency();

    if (frequency == 0) {
        const struct cpu_info *info = cpu_get_info();

        if (info != NULL) {
            frequency = info->tsc_frequency;
        }
    }
    if (frequency == 0) {
        frequency = 1000000000ull;
    }
    return frequency;
}

static uint64_t user_deadline(uint32_t seconds)
{
    return cpu_read_tsc() + user_tsc_frequency() * seconds;
}

static bool user_interrupts_enabled(void)
{
    return (cpu_read_rflags() & USER_IRQ_FLAG) != 0;
}

static void user_restore_interrupts(bool enabled)
{
    if (enabled) {
        interrupts_enable();
    } else {
        interrupts_disable();
    }
}

bool user_init(void)
{
    if (user_initialized) {
        return true;
    }
    if (!syscall_init()) {
        pr_error("user: syscall initialization failed");
        return false;
    }

    user_initialized = true;
    syscall_report();
    pr_info("user: ring-3 support ready (user base=0x%llx stack_top=0x%llx)",
            (unsigned long long)USER_IMAGE_BASE,
            (unsigned long long)USER_STACK_TOP);
    return true;
}

const struct user_stats *user_get_stats(void)
{
    return &statistics;
}

struct user_process *user_current_process(void)
{
    return active_process;
}

static bool user_track_page(struct user_process *process,
                            uint64_t virtual_address,
                            uint64_t physical_address)
{
    if (process->page_count >= USER_PROCESS_MAX_PAGES) {
        pr_error("user: page list overflow at 0x%llx",
                 (unsigned long long)virtual_address);
        return false;
    }

    process->pages[process->page_count].virtual_address = virtual_address;
    process->pages[process->page_count].physical_address = physical_address;
    process->page_count++;
    return true;
}

static bool user_map_page(struct user_process *process,
                          uint64_t virtual_address, uint64_t flags)
{
    uint64_t physical = pmm_alloc_frame();

    if (physical == 0) {
        pr_error("user: out of frames mapping 0x%llx",
                 (unsigned long long)virtual_address);
        return false;
    }

    memset(paging_phys_to_virt(physical), 0, KERNEL_PAGE_SIZE);

    if (!user_track_page(process, virtual_address, physical)) {
        pmm_free_frame(physical);
        return false;
    }

    if (!paging_map_page(virtual_address, physical, flags)) {
        process->page_count--;
        pmm_free_frame(physical);
        return false;
    }
    return true;
}

static uint64_t user_segment_page_flags(const struct elf_segment *segment)
{
    uint64_t flags = PAGE_USER;

    if (segment->writable) {
        flags |= PAGE_WRITE;
    }
    if (!segment->executable) {
        flags |= PAGE_NX;
    }
    return flags;
}

static bool user_load_segment(struct user_process *process,
                              const struct elf_segment *segment,
                              const uint8_t *image)
{
    uint64_t page_start = mm_align_down(segment->virtual_address,
                                       ELF_PAGE_SIZE);
    uint64_t page_end = mm_align_up(segment->virtual_address +
                                    segment->memory_size, ELF_PAGE_SIZE);
    uint64_t flags = user_segment_page_flags(segment);

    for (uint64_t page = page_start; page < page_end; page += ELF_PAGE_SIZE) {
        uint64_t page_offset = 0;
        uint64_t copy_start;
        uint64_t segment_file_end = segment->virtual_address +
                                    segment->file_size;

        if (!user_map_page(process, page, flags)) {
            return false;
        }

        if (page < segment->virtual_address) {
            page_offset = segment->virtual_address - page;
        }
        copy_start = page + page_offset;
        if (copy_start < segment_file_end) {
            uint64_t length = segment_file_end - copy_start;
            uint64_t source_offset =
                segment->offset + (copy_start - segment->virtual_address);

            if (length > ELF_PAGE_SIZE - page_offset) {
                length = ELF_PAGE_SIZE - page_offset;
            }
            memcpy((uint8_t *)paging_phys_to_virt(
                       process->pages[process->page_count - 1]
                           .physical_address) + page_offset,
                   image + source_offset, (size_t)length);
        }
    }
    return true;
}

static bool user_build_stack(struct user_process *process, const char *argument0)
{
    uint64_t page = USER_STACK_TOP - USER_STACK_SIZE;
    uint64_t stack_pointer;
    uint64_t argc = 1;
    uint64_t argv0;
    uint64_t null_argument = 0;
    size_t length;

    if (argument0 == NULL) {
        argument0 = "";
    }
    length = strnlen(argument0, USER_ARG_MAX);
    if (length >= USER_ARG_MAX) {
        pr_error("user: argv[0] is too long");
        return false;
    }

    for (uint32_t i = 0; i < USER_STACK_PAGES; i++) {
        if (!user_map_page(process, page + (uint64_t)i * ELF_PAGE_SIZE,
                           PAGE_USER | PAGE_WRITE | PAGE_NX)) {
            return false;
        }
    }

    stack_pointer = USER_STACK_TOP - (length + 1u);
    if (!copy_to_user((void *)(uintptr_t)stack_pointer, argument0,
                      length + 1u)) {
        return false;
    }
    argv0 = stack_pointer;

    stack_pointer = (stack_pointer - 24u) & ~0xFull;
    if (!copy_to_user((void *)(uintptr_t)stack_pointer, &argc, sizeof(argc)) ||
        !copy_to_user((void *)(uintptr_t)(stack_pointer + 8), &argv0,
                      sizeof(argv0)) ||
        !copy_to_user((void *)(uintptr_t)(stack_pointer + 16),
                      &null_argument, sizeof(null_argument))) {
        return false;
    }

    process->initial_rsp = stack_pointer;
    process->stack_bottom = USER_STACK_TOP - USER_STACK_SIZE;
    return true;
}

bool user_process_load(struct user_process *process, const void *elf,
                       size_t size, const char *argument0, const char **error)
{
    struct elf_image image;

    if (error != NULL) {
        *error = NULL;
    }
    if (process == NULL || elf == NULL) {
        if (error != NULL) {
            *error = "invalid user process or ELF image";
        }
        return false;
    }

    memset(process, 0, sizeof(*process));
    process->pid = USER_INIT_PID;
    process->thread_id = -1;

    if (!elf_validate(elf, size, &image, error)) {
        return false;
    }

    if (image.entry < USER_IMAGE_BASE ||
        image.entry >= USER_STACK_TOP - USER_STACK_SIZE) {
        if (error != NULL) {
            *error = "entry point is outside the user image window";
        }
        goto fail;
    }

    for (uint32_t i = 0; i < image.segment_count; i++) {
        const struct elf_segment *segment = &image.segments[i];
        uint64_t end = segment->virtual_address + segment->memory_size;

        if (segment->virtual_address < USER_IMAGE_BASE ||
            end > USER_STACK_TOP - USER_STACK_SIZE) {
            if (error != NULL) {
                *error = "segment is outside the user image window";
            }
            goto fail;
        }
        if (!user_load_segment(process, segment, elf)) {
            if (error != NULL) {
                *error = "failed to map an ELF segment";
            }
            goto fail;
        }
    }

    if (!user_build_stack(process, argument0)) {
        if (error != NULL) {
            *error = "failed to build the user stack";
        }
        goto fail;
    }

    process->entry = image.entry;
    process->loaded = true;
    statistics.loaded++;
    return true;

fail:
    user_process_destroy(process);
    return false;
}

bool user_process_load_module(struct user_process *process, const char **error)
{
    const struct kernel_module *module = module_get(0);
    const char *argument0;

    if (module == NULL) {
        if (error != NULL) {
            *error = "no boot module is available";
        }
        return false;
    }

    argument0 = module->path[0] != '\0' ? module->path : "/init";
    return user_process_load(process, module->data, module->size, argument0,
                             error);
}

static KERNEL_NORETURN void user_enter(struct user_process *process)
{
    struct percpu *cpu = percpu_current();
    uint64_t stack_top = sched_current_stack_top();

    if (stack_top == 0) {
        stack_top = cpu->kernel_stack_top;
    }

    /*
     * The hardware interrupt path uses TSS.rsp0 and the syscall path reads
     * %gs:syscall_stack_top. Both name the current scheduler thread's kernel
     * stack, which is abandoned by the ring-3 entry frame.
     */
    cpu->syscall_stack_top = stack_top;
    cpu->syscall_user_rsp = 0;
    cpu->tss.rsp0 = stack_top;
    statistics.entered++;

    pr_info("user: entering pid=%d tid=%d entry=0x%llx rsp=0x%llx",
            process->pid, process->tid, (unsigned long long)process->entry,
            (unsigned long long)process->initial_rsp);

    usermode_enter(process->entry, process->initial_rsp);
}

static void user_thread_entry(void *argument)
{
    struct user_process *process = argument;

    active_process = process;
    if (process == NULL || !process->loaded) {
        kpanic("user: thread entered without a loaded process");
    }

    user_enter(process);
}

bool user_process_start(struct user_process *process)
{
    int thread_id;
    uint32_t bsp;

    if (process == NULL || !process->loaded || process->started) {
        return false;
    }

    bsp = percpu_bsp()->index;
    process->started = true;
    thread_id = sched_create("user-init", user_thread_entry, process, bsp);
    if (thread_id < 0) {
        process->started = false;
        pr_error("user: no scheduler slot for pid=%d", process->pid);
        return false;
    }

    process->thread_id = thread_id;
    process->tid = thread_id + 1;
    statistics.started++;
    pr_info("user: pid=%d scheduled as thread=%d on cpu[%u]",
            process->pid, thread_id, bsp);
    return true;
}

bool user_process_wait(struct user_process *process, uint32_t timeout_seconds)
{
    bool interrupts_were_enabled;
    uint64_t deadline;
    bool completed = false;

    if (process == NULL || !process->started) {
        return false;
    }

    interrupts_were_enabled = user_interrupts_enabled();
    deadline = user_deadline(timeout_seconds);
    interrupts_enable();

    for (;;) {
        if (atomic_load_acquire(&process->completed) &&
            sched_thread_finished(process->thread_id)) {
            completed = true;
            break;
        }
        if (cpu_read_tsc() >= deadline) {
            break;
        }
        cpu_relax();
    }

    user_restore_interrupts(interrupts_were_enabled);
    return completed;
}

void user_process_destroy(struct user_process *process)
{
    if (process == NULL) {
        return;
    }

    for (uint32_t i = 0; i < process->page_count; i++) {
        struct user_page *page = &process->pages[i];
        struct paging_query query;

        if (paging_query(page->virtual_address, &query) && query.present) {
            if (query.physical != page->physical_address) {
                pr_error("user: page 0x%llx changed owner during teardown",
                         (unsigned long long)page->virtual_address);
            }
            (void)paging_unmap_page(page->virtual_address);
        }
        pmm_free_frame(page->physical_address);
    }

    process->page_count = 0;
    process->loaded = false;
    process->started = false;
    if (active_process == process) {
        active_process = NULL;
    }
}

void user_exit_current(int status)
{
    struct user_process *process = active_process;

    if (process == NULL) {
        kpanic("user: exit syscall without an active process");
    }

    process->exit_status = status;
    process->failed = status != 0;
    atomic_store_release(&process->completed, true);
    statistics.exited++;

    pr_info("user: pid=%d tid=%d exited status=%d", process->pid,
            process->tid, status);
    sched_exit();
}

void user_terminate_from_exception(const struct exception_frame *frame)
{
    struct user_process *process = active_process;

    if (frame == NULL) {
        kpanic("user: exception termination without a frame");
    }
    if (process == NULL) {
        kpanic("user: CPL3 exception without an active process vector=%llu rip=0x%llx",
               (unsigned long long)frame->vector,
               (unsigned long long)frame->rip);
    }

    process->exit_status = 128 + (int)frame->vector;
    process->failed = true;
    atomic_store_release(&process->completed, true);
    statistics.faults++;

    pr_error("user: pid=%d terminated vector=%llu (%s) error=0x%llx rip=0x%llx cr2=0x%llx",
             process->pid, (unsigned long long)frame->vector,
             exception_name(frame->vector),
             (unsigned long long)frame->error_code,
             (unsigned long long)frame->rip,
             (unsigned long long)cpu_read_cr2());
    sched_exit();
}

bool user_start_init(void)
{
    const char *error = NULL;

    if (init_started) {
        return false;
    }
    if (!user_init()) {
        return false;
    }
    if (!user_process_load_module(&init_process, &error)) {
        pr_error("user: cannot load the init module: %s",
                 error != NULL ? error : "unknown error");
        return false;
    }
    if (!user_process_start(&init_process)) {
        user_process_destroy(&init_process);
        return false;
    }

    init_started = true;
    return true;
}

bool user_wait_init(uint32_t timeout_seconds, int *status)
{
    if (!init_started || !user_process_wait(&init_process, timeout_seconds)) {
        return false;
    }
    if (status != NULL) {
        *status = init_process.exit_status;
    }
    return true;
}

void user_destroy_init(void)
{
    if (!init_started || !init_process.completed) {
        return;
    }
    user_process_destroy(&init_process);
    init_started = false;
}

bool user_range_valid(uint64_t address, size_t length, bool write)
{
    uint64_t first;
    uint64_t last;

    if (length == 0) {
        return true;
    }
    if (address >= USER_ADDRESS_LIMIT ||
        (uint64_t)length > USER_ADDRESS_LIMIT - address) {
        statistics.rejected_user_ranges++;
        return false;
    }

    first = mm_align_down(address, KERNEL_PAGE_SIZE);
    last = mm_align_down(address + (uint64_t)length - 1u, KERNEL_PAGE_SIZE);

    for (uint64_t page = first;; page += KERNEL_PAGE_SIZE) {
        struct paging_query query;

        if (!paging_query(page, &query) || !query.present || !query.user ||
            query.huge || (write && !query.writable)) {
            statistics.rejected_user_ranges++;
            return false;
        }
        if (page == last) {
            break;
        }
    }
    return true;
}

static void user_smap_enable(void)
{
    if (cpu_get_controls()->smap_enabled) {
        __asm__ volatile("stac" : : : "memory");
    }
}

static void user_smap_disable(void)
{
    if (cpu_get_controls()->smap_enabled) {
        __asm__ volatile("clac" : : : "memory");
    }
}

bool copy_from_user(void *destination, const void *source, size_t length)
{
    if (!user_range_valid((uint64_t)(uintptr_t)source, length, false)) {
        return false;
    }
    if (length == 0) {
        return true;
    }

    user_smap_enable();
    memcpy(destination, source, length);
    user_smap_disable();
    return true;
}

bool copy_to_user(void *destination, const void *source, size_t length)
{
    if (!user_range_valid((uint64_t)(uintptr_t)destination, length, true)) {
        return false;
    }
    if (length == 0) {
        return true;
    }

    user_smap_enable();
    memcpy(destination, source, length);
    user_smap_disable();
    return true;
}
