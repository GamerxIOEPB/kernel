#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/atomic.h>
#include <kernel/boot.h>
#include <kernel/cet.h>
#include <kernel/compiler.h>
#include <kernel/container.h>
#include <kernel/cpu.h>
#include <kernel/elf.h>
#include <kernel/exceptions.h>
#include <kernel/io.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/module.h>
#include <kernel/net_socket.h>
#include <kernel/paging.h>
#include <kernel/panic.h>
#include <kernel/percpu.h>
#include <kernel/pmm.h>
#include <kernel/sched.h>
#include <kernel/stack_protector.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/trace.h>
#include <kernel/user.h>
#include <kernel/vfs.h>
#include <kernel/vm.h>

#define USER_INIT_PID 1
#define USER_IRQ_FLAG (1ull << 9)

_Static_assert(offsetof(struct percpu, syscall_stack_top) == 8,
               "syscall_stack_top must stay at gs:8");
_Static_assert(offsetof(struct percpu, syscall_user_rsp) == 16,
               "syscall_user_rsp must stay at gs:16");

extern void usermode_enter(uint64_t entry, uint64_t stack_pointer)
    KERNEL_NORETURN;
extern void usermode_resume(const struct syscall_frame *frame)
    KERNEL_NORETURN;

static struct user_stats statistics;
static struct user_process init_process;
static struct user_process process_pool[VM_MAX_PROCESSES];
static bool user_initialized;
static bool init_started;
static int next_pid = USER_INIT_PID;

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

static int user_alloc_pid(void)
{
    return next_pid++;
}

/*
 * Record the process's PID in its active PID namespace and in every ancestor
 * PID namespace. The global PID stays stable across namespaces and is used as
 * the ancestor-visible PID, which keeps waitpid()/getppid() coherent without a
 * full per-namespace PID table.
 */
static void user_pid_map_assign(struct user_process *process,
                                struct pid_namespace *active,
                                uint32_t global_pid)
{
    struct ns_common *ancestor;
    uint32_t active_pid;

    if (process == NULL) {
        return;
    }
    process->pid_map_count = 0;
    if (active == NULL) {
        active = pid_ns_initial();
    }
    if (active == pid_ns_initial()) {
        active_pid = global_pid;
    } else {
        active_pid = pid_ns_alloc(active);
        if (active_pid == 0) {
            active_pid = global_pid;
        }
    }
    process->pid_map[0].ns = active;
    process->pid_map[0].pid = active_pid;
    process->pid_map_count = 1;

    ancestor = active->common.parent;
    while (ancestor != NULL && ancestor->type == NS_TYPE_PID &&
           process->pid_map_count < NS_MAX_PID_DEPTH) {
        process->pid_map[process->pid_map_count].ns =
            (struct pid_namespace *)ancestor;
        process->pid_map[process->pid_map_count].pid = global_pid;
        process->pid_map_count++;
        ancestor = ancestor->parent;
    }
}

uint32_t user_pid_in_ns(const struct user_process *process,
                        struct pid_namespace *ns)
{
    if (process == NULL || ns == NULL) {
        return 0;
    }
    for (uint32_t i = 0; i < process->pid_map_count; i++) {
        if (process->pid_map[i].ns == ns) {
            return process->pid_map[i].pid;
        }
    }
    if (ns == pid_ns_initial() && process->pid > 0) {
        return (uint32_t)process->pid;
    }
    return 0;
}

void user_pid_map_reassign(struct user_process *process,
                           struct pid_namespace *ns)
{
    if (process == NULL || ns == NULL) {
        return;
    }
    user_pid_map_assign(process, ns, (uint32_t)process->pid);
}

long user_getppid_current(void)
{
    struct user_process *process = user_current_process();

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (process->parent_pid <= 0) {
        return 0;
    }
    for (uint32_t i = 0; i < VM_MAX_PROCESSES; i++) {
        struct user_process *parent = &process_pool[i];

        if (parent->used && parent->pid == process->parent_pid) {
            return (long)user_pid_in_ns(parent, ns_current_pid());
        }
    }
    return 0;
}

static void user_process_release_rootfs(struct user_process *process)
{
    if (process == NULL || process->fs_root == NULL) {
        return;
    }
    vfs_dentry_put(process->fs_root);
    process->fs_root = NULL;
}

static void user_process_release_namespaces(struct user_process *process)
{
    if (process == NULL) {
        return;
    }
    if (process->nsproxy != NULL) {
        nsproxy_put(process->nsproxy);
        process->nsproxy = NULL;
    }
    if (process->pending_pid_ns != NULL) {
        ns_put(&process->pending_pid_ns->common);
        process->pending_pid_ns = NULL;
    }
    process->pid_map_count = 0;
    process->uid = 0;
    process->gid = 0;
    process->ssbd_policy = UAPI_SPEC_SSBD_AUTO;
}

static struct user_process *user_process_alloc(void)
{
    for (uint32_t i = 0; i < VM_MAX_PROCESSES; i++) {
        if (!process_pool[i].used) {
            memset(&process_pool[i], 0, sizeof(process_pool[i]));
            process_pool[i].used = true;
            process_pool[i].thread_id = -1;
            return &process_pool[i];
        }
    }
    return NULL;
}

static bool user_process_is_pooled(const struct user_process *process)
{
    return process >= &process_pool[0] &&
           process < &process_pool[VM_MAX_PROCESSES];
}

static void user_process_free(struct user_process *process)
{
    if (process == NULL || !user_process_is_pooled(process)) {
        return;
    }
    memset(process, 0, sizeof(*process));
}

/*
 * Allocate the private user root and reserve a PCID for it when the CPU
 * supports the PCID/INVPCID pair. user_cr3 is the value the entry/return
 * assembly installs; root remains the table address used by paging and VM
 * helpers.
 */
static bool user_process_address_space_create(struct user_process *process)
{
    process->root = paging_create_address_space();
    if (process->root == 0) {
        return false;
    }

    process->pcid = paging_pcid_alloc();
    if (paging_pcid_supported() && process->pcid == 0) {
        paging_destroy_address_space(process->root);
        process->root = 0;
        return false;
    }
    process->user_cr3 = paging_user_cr3(process->root, process->pcid);
    return true;
}

static void user_process_address_space_destroy(struct user_process *process)
{
    if (process->pcid != 0) {
        paging_pcid_release(process->pcid);
    }
    if (process->root != 0) {
        paging_destroy_address_space(process->root);
    }
    process->root = 0;
    process->user_cr3 = 0;
    process->pcid = 0;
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

    /*
     * The policy is uniform for every ring-3 process: SHSTK enabled and WRSS
     * disabled. Each AP repeats this in ap_main() because U_CET is a
     * per-logical-processor MSR.
     */
    cpu_enable_user_shstk();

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
    return (struct user_process *)sched_current_process();
}

int user_fd_alloc(struct user_process *process, struct vm_file *file)
{
    if (process == NULL || file == NULL) {
        return -UAPI_EINVAL;
    }
    for (int fd = 3; fd < (int)USER_MAX_FDS; fd++) {
        if (!process->fds[fd].used) {
            process->fds[fd].used = true;
            process->fds[fd].file = file;
            process->fds[fd].vfs_file = NULL;
            process->fds[fd].socket = NULL;
            process->fds[fd].offset = 0;
            process->fds[fd].flags = 0;
            return fd;
        }
    }
    return -UAPI_EMFILE;
}

int user_fd_alloc_vfs(struct user_process *process, struct vfs_file *file)
{
    if (process == NULL || file == NULL) {
        return -UAPI_EINVAL;
    }
    for (int fd = 3; fd < (int)USER_MAX_FDS; fd++) {
        if (!process->fds[fd].used) {
            process->fds[fd].used = true;
            process->fds[fd].file = NULL;
            process->fds[fd].vfs_file = file;
            process->fds[fd].socket = NULL;
            process->fds[fd].offset = 0;
            process->fds[fd].flags = 0;
            return fd;
        }
    }
    return -UAPI_EMFILE;
}

int user_fd_alloc_socket(struct user_process *process,
                         struct net_socket *socket)
{
    if (process == NULL || socket == NULL) {
        return -UAPI_EINVAL;
    }
    for (int fd = 3; fd < (int)USER_MAX_FDS; fd++) {
        if (!process->fds[fd].used) {
            process->fds[fd].used = true;
            process->fds[fd].file = NULL;
            process->fds[fd].vfs_file = NULL;
            process->fds[fd].socket = socket;
            process->fds[fd].offset = 0;
            process->fds[fd].flags = 0;
            return fd;
        }
    }
    return -UAPI_EMFILE;
}

struct user_fd *user_fd_get(struct user_process *process, int fd)
{
    if (process == NULL || fd < 3 || fd >= (int)USER_MAX_FDS ||
        !process->fds[fd].used) {
        return NULL;
    }
    return &process->fds[fd];
}

void user_fd_close(struct user_process *process, int fd)
{
    struct user_fd *entry = user_fd_get(process, fd);

    if (entry == NULL) {
        return;
    }
    if (entry->vfs_file != NULL) {
        vfs_file_put(entry->vfs_file);
    } else if (entry->file != NULL) {
        vm_file_unref(entry->file);
    } else if (entry->socket != NULL) {
        (void)net_socket_close(entry->socket);
    }
    memset(entry, 0, sizeof(*entry));
}

static void user_close_all_fds(struct user_process *process)
{
    if (process == NULL) {
        return;
    }
    for (int fd = 3; fd < (int)USER_MAX_FDS; fd++) {
        user_fd_close(process, fd);
    }
}

static bool user_image_segment_prot(const struct elf_segment *segment,
                                    uint64_t *prot)
{
    uint64_t value = UAPI_PROT_READ;

    if (segment->writable) {
        value |= UAPI_PROT_WRITE;
    }
    if (segment->executable) {
        value |= UAPI_PROT_EXEC;
    }
    *prot = value;
    return true;
}

static bool user_load_segment(struct user_process *process,
                              const struct elf_segment *segment,
                              const uint8_t *image)
{
    uint64_t page_start = mm_align_down(segment->virtual_address,
                                       KERNEL_PAGE_SIZE);
    uint64_t page_end = mm_align_up(segment->virtual_address +
                                    segment->memory_size, KERNEL_PAGE_SIZE);
    uint64_t segment_file_end = segment->virtual_address +
                                segment->file_size;
    uint64_t prot;

    (void)user_image_segment_prot(segment, &prot);
    if (!vm_area_add(process, page_start, page_end, prot,
                     UAPI_MAP_PRIVATE, VM_AREA_IMAGE, NULL, 0)) {
        return false;
    }

    for (uint64_t page = page_start; page < page_end;
         page += KERNEL_PAGE_SIZE) {
        uint64_t page_offset = 0;
        uint64_t copy_start;
        struct paging_query query;

        if (!vm_ensure_page(process, page, segment->writable)) {
            return false;
        }
        if (!paging_query_root(process->root, page, &query) ||
            !query.present) {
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

            if (length > KERNEL_PAGE_SIZE - page_offset) {
                length = KERNEL_PAGE_SIZE - page_offset;
            }
            memcpy((uint8_t *)paging_phys_to_virt(query.physical) +
                       page_offset,
                   image + source_offset, (size_t)length);
        }
    }
    return true;
}

static bool user_build_stack(struct user_process *process, const char *argument0)
{
    uint64_t stack_bottom = USER_STACK_TOP - USER_STACK_SIZE;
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

    if (!vm_area_add(process, stack_bottom, USER_STACK_TOP,
                     UAPI_PROT_READ | UAPI_PROT_WRITE, UAPI_MAP_PRIVATE,
                     VM_AREA_STACK, NULL, 0)) {
        return false;
    }

    stack_pointer = USER_STACK_TOP - (length + 1u);
    if (!vm_copy_to_process(process, stack_pointer, argument0,
                            length + 1u)) {
        return false;
    }
    argv0 = stack_pointer;

    stack_pointer = (stack_pointer - 24u) & ~0xFull;
    if (!vm_copy_to_process(process, stack_pointer, &argc, sizeof(argc)) ||
        !vm_copy_to_process(process, stack_pointer + 8, &argv0,
                            sizeof(argv0)) ||
        !vm_copy_to_process(process, stack_pointer + 16, &null_argument,
                            sizeof(null_argument))) {
        return false;
    }

    process->initial_rsp = stack_pointer;
    process->stack_bottom = stack_bottom;
    return true;
}

/*
 * User images reference __stack_chk_guard at this fixed address. Seed one
 * read-only page per process before ring 3 starts. Fork inherits the value
 * through the copied page and child->canary; only a fresh load reseeds it.
 */
static bool user_build_stack_guard(struct user_process *process)
{
    uint64_t address = UAPI_USER_STACK_GUARD_ADDRESS;
    uint64_t canary;

    if (!vm_area_add(process, address, address + KERNEL_PAGE_SIZE,
                     UAPI_PROT_READ | UAPI_PROT_WRITE, UAPI_MAP_PRIVATE,
                     VM_AREA_ANON, NULL, 0)) {
        return false;
    }
    if (!vm_ensure_page(process, address, true)) {
        return false;
    }

    canary = stack_protector_next_canary();
    if (!vm_copy_to_process(process, address, &canary, sizeof(canary))) {
        return false;
    }
    process->canary = canary;
    return vm_protect(process, address, KERNEL_PAGE_SIZE, UAPI_PROT_READ);
}

static bool user_build_shadow_stack(struct user_process *process)
{
    const struct cpu_controls *controls = cpu_get_controls();

    process->shadow_stack_base = 0;
    process->shadow_stack_top = 0;

    if (!controls->user_shstk_enabled) {
        return true;
    }
    if (!vm_shadow_stack_create(process, UAPI_USER_SHADOW_STACK_BASE,
                                UAPI_USER_SHADOW_STACK_SIZE)) {
        return false;
    }

    process->shadow_stack_base = UAPI_USER_SHADOW_STACK_BASE;
    process->shadow_stack_top = UAPI_USER_SHADOW_STACK_TOP;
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
    process->thread_id = -1;
    process->used = true;
    process->capabilities = UAPI_CAP_ALL;
    for (uint32_t i = 0; i < UAPI_CONTAINER_SECCOMP_WORDS; i++) {
        process->seccomp_allow[i] = UINT64_MAX;
    }
    process->nsproxy = nsproxy_get(ns_current_proxy());
    if (process->nsproxy == NULL) {
        process->used = false;
        if (error != NULL) {
            *error = "namespace initialization is not available";
        }
        return false;
    }
    if (!user_process_address_space_create(process)) {
        user_process_release_namespaces(process);
        if (error != NULL) {
            *error = "failed to create a process address space";
        }
        return false;
    }
    if (!vm_register_process(process)) {
        if (error != NULL) {
            *error = "process table is full";
        }
        user_process_address_space_destroy(process);
        user_process_release_namespaces(process);
        return false;
    }

    /*
     * Mark the process loaded before populating image pages: vm_ensure_page()
     * resolves through the normal fault path, which refuses to service a
     * process that is not yet loaded.
     */
    process->loaded = true;

    if (!elf_validate(elf, size, &image, error)) {
        goto fail;
    }

    if (image.entry < USER_IMAGE_BASE ||
        image.entry >= USER_STACK_TOP - USER_STACK_SIZE) {
        if (error != NULL) {
            *error = "entry point is outside the user image window";
        }
        goto fail;
    }

    uint64_t guard_start = UAPI_USER_STACK_GUARD_ADDRESS;
    uint64_t guard_end = guard_start + KERNEL_PAGE_SIZE;
    if (image.entry >= guard_start && image.entry < guard_end) {
        if (error != NULL) {
            *error = "entry point overlaps the user stack guard page";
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
        if (segment->virtual_address < guard_end && end > guard_start) {
            if (error != NULL) {
                *error = "segment overlaps the user stack guard page";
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

    if (!user_build_stack_guard(process)) {
        if (error != NULL) {
            *error = "failed to seed the user stack guard";
        }
        goto fail;
    }

    if (!user_build_shadow_stack(process)) {
        if (error != NULL) {
            *error = "failed to create the user shadow stack";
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

bool user_process_load_module_index(struct user_process *process,
                                    uint32_t module_index,
                                    const char *argument0,
                                    const char **error)
{
    const struct kernel_module *module = module_get(module_index);
    const char *argument;

    if (module == NULL) {
        if (error != NULL) {
            *error = "no boot module is available";
        }
        return false;
    }

    if (argument0 != NULL) {
        argument = argument0;
    } else {
        argument = module->path[0] != '\0' ? module->path : "/init";
    }
    return user_process_load(process, module->data, module->size, argument,
                             error);
}

bool user_process_load_module(struct user_process *process, const char **error)
{
    return user_process_load_module_index(process, 0, NULL, error);
}

static void user_prepare_ring3(struct user_process *process)
{
    struct percpu *cpu = percpu_current();
    uint64_t stack_top = sched_current_stack_top();

    if (stack_top == 0) {
        stack_top = cpu->kernel_stack_top;
    }

    /*
     * The hardware interrupt path uses TSS.rsp0 and the syscall path reads
     * %gs:syscall_stack_top. Both name the current scheduler thread's kernel
     * stack, which is abandoned by the ring-3 entry frame. Publish the
     * process root for the iretq path; the kernel root stays active while
     * any C code runs.
     */
    cpu->syscall_stack_top = stack_top;
    cpu->syscall_user_rsp = 0;
    cpu->tss.rsp0 = stack_top;
    cpu->user_cr3 = process->user_cr3 != 0 ? process->user_cr3
                                           : process->root;
}

static KERNEL_NORETURN void user_enter(struct user_process *process)
{
    user_prepare_ring3(process);
    statistics.entered++;

    pr_info("user: entering pid=%d tid=%d entry=0x%llx rsp=0x%llx",
            process->pid, process->tid, (unsigned long long)process->entry,
            (unsigned long long)process->initial_rsp);

    usermode_enter(process->entry, process->initial_rsp);
}

static void user_thread_entry(void *argument)
{
    struct user_process *process = argument;

    if (process == NULL || !process->loaded) {
        kpanic("user: thread entered without a loaded process");
    }
    user_enter(process);
}

static void user_fork_thread_entry(void *argument)
{
    struct user_process *process = argument;

    if (process == NULL || !process->loaded) {
        kpanic("user: fork thread entered without a loaded process");
    }
    user_prepare_ring3(process);
    statistics.entered++;
    pr_info("user: resuming pid=%d tid=%d entry=0x%llx rsp=0x%llx",
            process->pid, process->tid, (unsigned long long)process->entry,
            (unsigned long long)process->initial_rsp);
    usermode_resume(&process->fork_frame);
}

bool user_process_start(struct user_process *process)
{
    int thread_id;
    uint32_t bsp;

    if (process == NULL || !process->loaded || process->started ||
        process->root == 0) {
        return false;
    }

    if (process->pid == 0) {
        process->pid = user_alloc_pid();
    }
    if (process->pid_map_count == 0) {
        user_pid_map_assign(process, nsproxy_pid(process->nsproxy),
                            (uint32_t)process->pid);
    }
    bsp = percpu_bsp()->index;
    process->started = true;
    thread_id = sched_create_user("user-proc", user_thread_entry, process, bsp,
                                  process,
                                  process->user_cr3 != 0 ? process->user_cr3
                                                         : process->root,
                                  process->shadow_stack_top);
    if (thread_id < 0) {
        process->started = false;
        pr_error("user: no scheduler slot for pid=%d", process->pid);
        return false;
    }

    process->thread_id = thread_id;
    process->tid = thread_id + 1;
    statistics.started++;
    trace_record(UAPI_TRACE_CAT_USER, UAPI_TRACE_USER_START,
                 (uint64_t)(int64_t)process->pid,
                 (uint64_t)(int64_t)thread_id);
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

    if (process->thread_id >= 0) {
        sched_release_thread(process->thread_id);
    }
    if (process->root != 0) {
        vm_process_destroy(process);
        vm_unregister_process(process);
        user_process_address_space_destroy(process);
    }
    user_close_all_fds(process);
    user_process_release_namespaces(process);
    user_process_release_rootfs(process);
    container_process_exit(process);

    process->vma_count = 0;
    process->page_count = 0;
    process->loaded = false;
    process->started = false;
    process->thread_id = -1;
    process->tid = 0;
    process->pid = 0;
    process->parent_pid = 0;
    process->exit_status = 0;
    process->used = false;
    memset(&process->fork_frame, 0, sizeof(process->fork_frame));
}

long user_fork_current(struct syscall_frame *frame)
{
    struct user_process *parent = user_current_process();
    struct user_process *child;
    uint64_t child_ssp = 0;
    int thread_id;

    if (frame == NULL) {
        return -UAPI_EINVAL;
    }
    if (parent == NULL) {
        return -UAPI_EPERM;
    }

    child = user_process_alloc();
    if (child == NULL) {
        return -UAPI_EAGAIN;
    }
    child->parent_pid = parent->pid;
    child->uid = parent->uid;
    child->gid = parent->gid;
    child->ssbd_policy = parent->ssbd_policy;
    child->nsproxy = nsproxy_clone(parent->nsproxy, parent->pending_pid_ns);
    if (child->nsproxy == NULL) {
        user_process_free(child);
        return -UAPI_ENOMEM;
    }
    if (!user_process_address_space_create(child)) {
        user_process_release_namespaces(child);
        user_process_free(child);
        return -UAPI_ENOMEM;
    }
    if (!vm_register_process(child)) {
        user_process_address_space_destroy(child);
        user_process_release_namespaces(child);
        user_process_free(child);
        return -UAPI_EAGAIN;
    }

    child->capabilities = parent->capabilities;
    child->seccomp_active = parent->seccomp_active;
    for (uint32_t i = 0; i < UAPI_CONTAINER_SECCOMP_WORDS; i++) {
        child->seccomp_allow[i] = parent->seccomp_allow[i];
    }
    if (parent->container != NULL &&
        !container_attach(child, parent->container)) {
        user_process_destroy(child);
        user_process_free(child);
        return -UAPI_EAGAIN;
    }

    /*
     * A chroot is per-process state. The child stays in the same mount
     * namespace, so it inherits the pinned anchor and releases its own
     * reference when it exits.
     */
    if (parent->fs_root != NULL) {
        vfs_dentry_ref(parent->fs_root);
        child->fs_root = parent->fs_root;
    }

    for (int fd = 3; fd < (int)USER_MAX_FDS; fd++) {
        if (parent->fds[fd].used) {
            if (parent->fds[fd].vfs_file != NULL) {
                vfs_file_ref(parent->fds[fd].vfs_file);
            } else if (parent->fds[fd].file != NULL) {
                vm_file_ref(parent->fds[fd].file);
            } else if (parent->fds[fd].socket != NULL) {
                net_socket_ref(parent->fds[fd].socket);
            }
            child->fds[fd] = parent->fds[fd];
        }
    }

    if (!vm_clone(parent, child)) {
        user_process_destroy(child);
        user_process_free(child);
        return -UAPI_ENOMEM;
    }

    child->loaded = true;
    child->entry = parent->entry;
    child->initial_rsp = parent->initial_rsp;
    child->stack_bottom = parent->stack_bottom;
    child->canary = parent->canary;
    child->shadow_stack_base = parent->shadow_stack_base;
    child->shadow_stack_top = parent->shadow_stack_top;
    if (child->shadow_stack_top != 0) {
        /*
         * vm_clone() deep-copied the shadow-stack pages. The syscall entry
         * already saved the parent's live SSP in IA32_PL3_SSP; resume the
         * child at the same frame depth in its private copy.
         */
        child_ssp = cpu_read_msr(MSR_IA32_PL3_SSP);
        cet_record_shadow_stack_fork();
    }
    child->fork_frame = *frame;
    child->fork_frame.rax = 0;
    child->pid = user_alloc_pid();
    user_pid_map_assign(child, nsproxy_pid(child->nsproxy),
                        (uint32_t)child->pid);
    child->started = true;

    thread_id = sched_create_user("user-fork", user_fork_thread_entry, child,
                                  percpu_index(), child,
                                  child->user_cr3 != 0 ? child->user_cr3
                                                       : child->root,
                                  child_ssp);
    if (thread_id < 0) {
        child->started = false;
        user_process_destroy(child);
        user_process_free(child);
        return -UAPI_EAGAIN;
    }

    child->thread_id = thread_id;
    child->tid = thread_id + 1;

    /*
     * Scheduling parameters are inherited across fork. The child is queued on
     * the same CPU, so the syscall path applies this before the child can run.
     */
    {
        struct sched_thread_info parent_info;

        if (sched_get_thread_info(sched_current_thread_id(), &parent_info)) {
            (void)sched_set_thread_parameters(thread_id, parent_info.nice,
                                              parent_info.slice_ns);
        }
    }

    statistics.started++;
    statistics.forks++;
    trace_record(UAPI_TRACE_CAT_USER, UAPI_TRACE_USER_START,
                 (uint64_t)(int64_t)child->pid,
                 (uint64_t)(int64_t)thread_id);
    pr_info("user: fork parent=%d child=%d tid=%d", parent->pid, child->pid,
            child->tid);
    {
        uint32_t visible = user_pid_in_ns(child,
                                           nsproxy_pid(parent->nsproxy));

        return visible != 0 ? (long)visible : (long)child->pid;
    }
}

long user_waitpid_current(int pid, int *status, int options)
{
    struct user_process *parent = user_current_process();

    if (parent == NULL) {
        return -UAPI_EPERM;
    }
    if (options != 0 || (pid != -1 && pid <= 0)) {
        return -UAPI_EINVAL;
    }
    if (status != NULL &&
        !user_range_valid((uint64_t)(uintptr_t)status, sizeof(*status),
                          true)) {
        return -UAPI_EFAULT;
    }

    for (;;) {
        struct user_process *child = NULL;

        for (uint32_t i = 0; i < VM_MAX_PROCESSES; i++) {
            struct user_process *candidate = &process_pool[i];

            if (!candidate->used || !candidate->started ||
                candidate->parent_pid != parent->pid) {
                continue;
            }
            if (pid != -1 &&
                user_pid_in_ns(candidate, ns_current_pid()) !=
                    (uint32_t)pid) {
                continue;
            }
            child = candidate;
            break;
        }
        if (child == NULL) {
            return -UAPI_ECHILD;
        }

        if (atomic_load_acquire(&child->completed) &&
            sched_thread_finished(child->thread_id)) {
            uint32_t visible = user_pid_in_ns(child, ns_current_pid());
            int child_pid = visible != 0 ? (int)visible : child->pid;
            int exit_status = child->exit_status;

            if (status != NULL &&
                !copy_to_user(status, &exit_status, sizeof(exit_status))) {
                return -UAPI_EFAULT;
            }
            statistics.waits++;
            statistics.reaps++;
            user_process_destroy(child);
            user_process_free(child);
            return child_pid;
        }
        sched_yield();
    }
}

void user_exit_current(int status)
{
    struct user_process *process = user_current_process();

    if (process == NULL) {
        kpanic("user: exit syscall without an active process");
    }

    process->exit_status = status;
    process->failed = status != 0;
    atomic_store_release(&process->completed, true);
    statistics.exited++;
    trace_record(UAPI_TRACE_CAT_USER, UAPI_TRACE_USER_EXIT,
                 (uint64_t)(int64_t)process->pid,
                 (uint64_t)(int64_t)status);

    pr_info("user: pid=%d tid=%d exited status=%d", process->pid,
            process->tid, status);
    sched_exit();
}

void user_terminate_from_exception(const struct exception_frame *frame)
{
    struct user_process *process = user_current_process();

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
    trace_record(UAPI_TRACE_CAT_USER, UAPI_TRACE_USER_FAULT, frame->vector,
                 frame->rip);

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
    struct user_process *process = user_current_process();

    if (length == 0) {
        return true;
    }
    if (process == NULL ||
        !vm_process_range_valid(process, address, length, write)) {
        statistics.rejected_user_ranges++;
        return false;
    }
    return true;
}

bool copy_from_user(void *destination, const void *source, size_t length)
{
    struct user_process *process = user_current_process();

    if (length == 0) {
        return true;
    }
    if (process == NULL ||
        !user_range_valid((uint64_t)(uintptr_t)source, length, false)) {
        return false;
    }
    return vm_copy_from_process(process, destination,
                                (uint64_t)(uintptr_t)source, length);
}

bool copy_to_user(void *destination, const void *source, size_t length)
{
    struct user_process *process = user_current_process();

    if (length == 0) {
        return true;
    }
    if (process == NULL ||
        !user_range_valid((uint64_t)(uintptr_t)destination, length, true)) {
        return false;
    }
    return vm_copy_to_process(process, (uint64_t)(uintptr_t)destination,
                              source, length);
}
