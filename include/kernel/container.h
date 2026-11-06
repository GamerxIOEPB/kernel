#ifndef KERNEL_CONTAINER_H
#define KERNEL_CONTAINER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#define CONTAINER_MAX_OBJECTS 8u
#define CONTAINER_MAX_PIDS 16u

struct user_process;
struct user_namespace;
struct nsproxy;

/*
 * A container is a lifetime object that owns one composed namespace proxy.
 * The private mount namespace always starts with a fresh tmpfs root, so the
 * host mount tree is not part of the container's filesystem view.
 */
struct container {
    bool used;
    bool ready;
    uint32_t id;
    uint32_t refcount;
    uint32_t state;
    uint32_t owner_pid;
    struct user_namespace *creator_user_ns;
    struct nsproxy *nsproxy;
    uint64_t caps;
    struct uapi_container_limits limits;
    uint64_t cpu_ns_used;
    uint64_t memory_pages_used;
    uint64_t io_bytes_used;
    uint32_t pids;
    bool cpu_expired;
    bool rootfs_ready;
    bool rootfs_seeding;
    uint64_t cpu_limit_hits;
    uint64_t memory_limit_hits;
    uint64_t io_limit_hits;
    uint64_t pid_limit_hits;
    uint64_t seccomp_denials;
    char name[UAPI_CONTAINER_NAME_MAX];
};

struct container_stats {
    uint64_t created;
    uint64_t destroyed;
    uint64_t enters;
    uint64_t creates_denied;
    uint64_t destroys;
    uint64_t access_denials;
    uint64_t cap_denials;
    uint64_t cpu_limit_hits;
    uint64_t memory_limit_hits;
    uint64_t io_limit_hits;
    uint64_t pid_limit_hits;
    uint64_t seccomp_denials;
    uint64_t rootfs;
    uint64_t rootfs_denials;
};

bool container_init(void);
bool container_ready(void);
const struct container_stats *container_get_stats(void);
void container_report(void);

/*
 * Lifecycle API. The kernel-context forms are also used by the in-kernel
 * tests; the syscall layer wraps them with user-copy and capability checks.
 */
long container_create(const char *name,
                      const struct uapi_container_limits *limits,
                      uint64_t caps, uint32_t *id_out);
long container_enter(uint32_t id);
long container_destroy(uint32_t id);
long container_rootfs(uint32_t id, const void *image, size_t size);
long container_set_limits(uint32_t id,
                          const struct uapi_container_limits *limits);
long container_info(uint32_t id, struct uapi_container_info *info);
struct container *container_get(uint32_t id);
void container_put(struct container *container);
uint32_t container_id(const struct container *container);

/* Per-process attachment and accounting. */
bool container_attach(struct user_process *process, struct container *container);
void container_detach(struct user_process *process);
void container_process_exit(struct user_process *process);
bool container_cpu_tick(struct user_process *process, uint64_t ns);
bool container_memory_charge(struct user_process *process, uint64_t pages);
void container_memory_uncharge(struct user_process *process, uint64_t pages);
bool container_io_charge(struct user_process *process, uint64_t bytes);
void container_io_refund(struct user_process *process, uint64_t bytes);

/* Direct object accounting, used by the limit tests. */
bool container_account_cpu(struct container *container, uint64_t ns);
bool container_account_memory(struct container *container, uint64_t pages);
void container_release_memory(struct container *container, uint64_t pages);
bool container_account_io(struct container *container, uint64_t bytes);
bool container_account_pid(struct container *container);
void container_release_pid(struct container *container);

/* Capabilities and the monotonic seccomp-style syscall filter. */
bool container_capable(uint32_t capability);
bool container_capable_for(struct user_process *process, uint32_t capability);
long container_capget(uint64_t *caps);
long container_seccomp_install(struct user_process *process,
                               uint64_t allow_low, uint64_t allow_high);
bool container_syscall_allowed(struct user_process *process,
                               uint64_t number);

#endif /* KERNEL_CONTAINER_H */
