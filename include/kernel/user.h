#ifndef KERNEL_USER_H
#define KERNEL_USER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/spec.h>

#include <kernel/compiler.h>
#include <kernel/elf.h>
#include <kernel/ns.h>
#include <kernel/syscall.h>
#include <kernel/vm.h>

struct exception_frame;
struct vfs_file;
struct vfs_dentry;
struct net_socket;
struct container;

#define USER_IMAGE_BASE 0x400000ull
#define USER_ADDRESS_LIMIT 0x0000800000000000ull
#define USER_STACK_TOP 0x7ffff00000ull
#define USER_STACK_SIZE (16u * 1024u)
#define USER_STACK_PAGES (USER_STACK_SIZE / 4096u)
#define USER_PROCESS_MAX_PAGES 4096u
#define USER_ARG_MAX 256u
#define USER_MAX_FDS 16u

struct user_fd {
    bool used;
    struct vm_file *file;
    struct vfs_file *vfs_file;
    struct net_socket *socket;
    uint64_t offset;
    uint32_t flags;
};

struct user_process {
    int pid;
    int tid;
    int thread_id;
    int parent_pid;

    uint32_t uid;
    uint32_t gid;
    /*
     * M42 per-process SSBD policy (UAPI_SPEC_SSBD_*). AUTO follows the
     * kernel-wide default; ON/OFF request a per-thread override that the
     * scheduler applies on every switch into this process. Inherited by
     * fork and reset when the process slot is released.
     */
    uint32_t ssbd_policy;
    uint64_t capabilities;
    uint64_t seccomp_allow[UAPI_CONTAINER_SECCOMP_WORDS];
    bool seccomp_active;
    volatile bool container_exit;
    struct container *container;
    uint64_t container_pages_charged;
    struct nsproxy *nsproxy;
    struct pid_namespace *pending_pid_ns;
    struct pid_mapping pid_map[NS_MAX_PID_DEPTH];
    uint32_t pid_map_count;

    /*
     * Pinned chroot root for this process, or NULL to use the mount-namespace
     * root. Inherited across fork and released at process teardown.
     */
    struct vfs_dentry *fs_root;

    bool used;
    bool loaded;
    bool started;
    volatile bool completed;
    volatile bool failed;
    bool reaped;
    int exit_status;

    uint64_t root;
    uint64_t user_cr3;
    uint16_t pcid;
    struct vm_area vmas[VM_MAX_AREAS];
    uint32_t vma_count;
    uint32_t page_count;

    uint64_t entry;
    uint64_t initial_rsp;
    uint64_t stack_bottom;
    uint64_t canary;

    /*
     * CET user shadow stack, or zero when the CPU does not support SHSTK.
     * Every process gets its own private mapping; fork deep-copies the pages
     * and resumes the child at the parent's captured PL3 SSP.
     */
    uint64_t shadow_stack_base;
    uint64_t shadow_stack_top;

    /*
     * M48 process signal state. Dispositions, masks, and pending sets are
     * per process in this milestone; M49 moves the mask and pending set per
     * thread while keeping dispositions shared. SIGKILL and SIGSTOP are
     * never stored in signal_blocked.
     */
    uint64_t signal_handlers[UAPI_SIGNAL_MAX + 1u];
    uint64_t signal_action_mask[UAPI_SIGNAL_MAX + 1u];
    uint64_t signal_blocked;
    uint64_t signal_pending;
    uint64_t signal_cookie;
    uint64_t signal_active_frame;
    volatile bool signal_stopped;
    int exit_signal;

    struct user_fd fds[USER_MAX_FDS];
    struct syscall_frame fork_frame;
};

struct user_stats {
    uint64_t loaded;
    uint64_t started;
    uint64_t entered;
    uint64_t exited;
    uint64_t faults;
    uint64_t rejected_user_ranges;
    uint64_t forks;
    uint64_t waits;
    uint64_t reaps;
    uint64_t execs;
};

bool user_init(void);
const struct user_stats *user_get_stats(void);

bool user_process_load(struct user_process *process, const void *elf,
                       size_t size, const char *argument0, const char **error);
bool user_process_load_module(struct user_process *process,
                              const char **error);
bool user_process_load_module_index(struct user_process *process,
                                    uint32_t module_index,
                                    const char *argument0,
                                    const char **error);
bool user_process_start(struct user_process *process);
bool user_process_wait(struct user_process *process, uint32_t timeout_seconds);
void user_process_destroy(struct user_process *process);

bool user_start_init(void);
bool user_wait_init(uint32_t timeout_seconds, int *status);
void user_destroy_init(void);

struct user_process *user_current_process(void);
/* Resolve a PID visible in the caller's active PID namespace. */
struct user_process *user_process_find_pid(int pid);
uint32_t user_pid_in_ns(const struct user_process *process,
                        struct pid_namespace *ns);
void user_pid_map_reassign(struct user_process *process,
                           struct pid_namespace *ns);
long user_getppid_current(void);
void user_exit_current(int status) KERNEL_NORETURN;
void user_exit_from_signal(int signal) KERNEL_NORETURN;
void user_terminate_from_exception(const struct exception_frame *frame)
    KERNEL_NORETURN;

/* Fork/waitpid and descriptor-table helpers used by the syscall layer. */
long user_fork_current(struct syscall_frame *frame);
long user_waitpid_current(int pid, int *status, int options);
/*
 * Replace the current image from an already-snapshotted ELF buffer. The new
 * address space is built and validated in full before the old one is
 * destroyed; on failure the old image and frame are untouched. On success the
 * syscall frame is rewritten to enter the new image with the same pid, fds
 * (minus close-on-exec entries), namespaces, root, uid, and gid.
 */
long user_exec_current(struct syscall_frame *frame, const void *elf,
                       size_t size, const char *const *argv, size_t argc,
                       const char *const *envp, size_t envc);
int user_fd_alloc(struct user_process *process, struct vm_file *file);
int user_fd_alloc_vfs(struct user_process *process, struct vfs_file *file);
int user_fd_alloc_socket(struct user_process *process,
                         struct net_socket *socket);
struct user_fd *user_fd_get(struct user_process *process, int fd);
void user_fd_close(struct user_process *process, int fd);

/*
 * User pointers must never be dereferenced directly. These helpers validate
 * every page through the process page tables and copy through the HHDM
 * physical mapping. They return false without faulting on bad ranges.
 */
bool user_range_valid(uint64_t address, size_t length, bool write);
bool copy_from_user(void *destination, const void *source, size_t length);
bool copy_to_user(void *destination, const void *source, size_t length);

#endif /* KERNEL_USER_H */
