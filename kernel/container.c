#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/container.h>
#include <kernel/log.h>
#include <kernel/ns.h>
#include <kernel/spinlock.h>
#include <kernel/string.h>
#include <kernel/user.h>
#include <kernel/vfs.h>

#define CONTAINER_DEFAULT_NAME "container"
#define CONTAINER_NS_ID(info, index, proxy)                                  \
    do {                                                                     \
        const struct ns_common *common =                                     \
            (proxy) != NULL ? (proxy)->ns[(index)] : NULL;                   \
        (info)->ns_ids[(index)] = common != NULL ? common->id : 0u;          \
    } while (0)

static struct container containers[CONTAINER_MAX_OBJECTS];
static struct container_stats statistics;
static struct spinlock container_lock = SPINLOCK_INITIALIZER;
static uint32_t next_container_id = 1u;
static bool initialized;

static bool container_limit_valid(const struct uapi_container_limits *limits)
{
    if (limits == NULL) {
        return true;
    }
    if (limits->flags != 0) {
        return false;
    }
    if (limits->pid_max > CONTAINER_MAX_PIDS) {
        return false;
    }
    return true;
}

static struct container *container_find_locked(uint32_t id)
{
    if (id == 0) {
        return NULL;
    }
    for (uint32_t i = 0; i < CONTAINER_MAX_OBJECTS; i++) {
        if (containers[i].used && containers[i].ready &&
            containers[i].id == id) {
            return &containers[i];
        }
    }
    return NULL;
}

/*
 * Drop one reference. The namespace proxy and creator namespace are released
 * after the lock is dropped because both can call back into the VFS and
 * namespace allocators.
 */
static void container_put_locked(struct container *container,
                                 struct nsproxy **proxy_out,
                                 struct user_namespace **user_out)
{
    if (proxy_out != NULL) {
        *proxy_out = NULL;
    }
    if (user_out != NULL) {
        *user_out = NULL;
    }
    if (container == NULL || container->refcount == 0) {
        return;
    }
    container->refcount--;
    if (container->refcount != 0) {
        return;
    }
    if (proxy_out != NULL) {
        *proxy_out = container->nsproxy;
    }
    if (user_out != NULL) {
        *user_out = container->creator_user_ns;
    }
    container->nsproxy = NULL;
    container->creator_user_ns = NULL;
    container->used = false;
    container->ready = false;
    container->id = 0;
    container->pids = 0;
    container->rootfs_ready = false;
    container->rootfs_seeding = false;
    memset(container->name, 0, sizeof(container->name));
}

static bool container_access_allowed(const struct container *container)
{
    struct user_process *process = user_current_process();

    if (process == NULL) {
        return true;
    }
    if (container->owner_pid == (uint32_t)process->pid) {
        return true;
    }
    /*
     * Cross-container control requires CAP_SYS_ADMIN in the initial user
     * namespace. A container's own CAP_SYS_ADMIN only covers its subtree.
     */
    return (process->capabilities & UAPI_CAP_SYS_ADMIN) != 0 &&
           ns_current_user() == user_ns_initial();
}

static void container_proxy_replace(struct nsproxy *proxy, enum ns_type type,
                                    struct ns_common *replacement)
{
    ns_get(replacement);
    ns_put(proxy->ns[type]);
    proxy->ns[type] = replacement;
}

static void container_release_proxy(struct nsproxy *proxy)
{
    if (proxy != NULL) {
        nsproxy_put(proxy);
    }
}

bool container_init(void)
{
    if (initialized) {
        return true;
    }
    memset(containers, 0, sizeof(containers));
    memset(&statistics, 0, sizeof(statistics));
    spinlock_init(&container_lock);
    next_container_id = 1u;
    initialized = true;
    return true;
}

bool container_ready(void)
{
    return initialized;
}

const struct container_stats *container_get_stats(void)
{
    return &statistics;
}

void container_report(void)
{
    const struct container_stats *stats = &statistics;

    pr_info("container: ready objects=%u created=%llu destroyed=%llu enters=%llu denials=%llu/%llu/%llu rootfs=%llu/%llu",
            (unsigned int)CONTAINER_MAX_OBJECTS,
            (unsigned long long)stats->created,
            (unsigned long long)stats->destroyed,
            (unsigned long long)stats->enters,
            (unsigned long long)stats->creates_denied,
            (unsigned long long)stats->access_denials,
            (unsigned long long)stats->cap_denials,
            (unsigned long long)stats->rootfs,
            (unsigned long long)stats->rootfs_denials);
}

long container_create(const char *name,
                      const struct uapi_container_limits *limits,
                      uint64_t caps, uint32_t *id_out)
{
    struct user_process *process = user_current_process();
    struct container *container = NULL;
    struct user_namespace *user_ns = NULL;
    struct uts_namespace *uts_ns = NULL;
    struct pid_namespace *pid_ns = NULL;
    struct mnt_namespace *mnt_ns = NULL;
    struct net_namespace *net_ns = NULL;
    struct ipc_namespace *ipc_ns = NULL;
    struct nsproxy *proxy = NULL;
    uint64_t caller_caps;
    uint64_t flags;
    uint32_t id = 0;

    if (!initialized || id_out == NULL || !container_limit_valid(limits)) {
        return -UAPI_EINVAL;
    }
    if ((caps & ~UAPI_CAP_ALL) != 0) {
        return -UAPI_EINVAL;
    }
    caller_caps = process != NULL ? process->capabilities : UAPI_CAP_ALL;
    if ((caps & ~caller_caps) != 0) {
        flags = spinlock_lock_irqsave(&container_lock);
        statistics.creates_denied++;
        statistics.cap_denials++;
        spinlock_unlock_irqrestore(&container_lock, flags);
        return -UAPI_EPERM;
    }
    if (name != NULL && strlen(name) >= UAPI_CONTAINER_NAME_MAX) {
        return -UAPI_EINVAL;
    }

    flags = spinlock_lock_irqsave(&container_lock);
    for (uint32_t i = 0; i < CONTAINER_MAX_OBJECTS; i++) {
        if (!containers[i].used) {
            container = &containers[i];
            break;
        }
    }
    if (container == NULL) {
        statistics.creates_denied++;
        spinlock_unlock_irqrestore(&container_lock, flags);
        return -UAPI_ENOMEM;
    }
    memset(container, 0, sizeof(*container));
    id = next_container_id++;
    if (next_container_id == 0) {
        next_container_id = 1u;
    }
    container->used = true;
    container->id = id;
    container->refcount = 1u;
    container->state = UAPI_CONTAINER_STATE_CREATED;
    container->owner_pid = process != NULL ? (uint32_t)process->pid : 0u;
    container->caps = caps;
    if (limits != NULL) {
        container->limits = *limits;
    }
    strlcpy(container->name, name != NULL ? name : CONTAINER_DEFAULT_NAME,
            sizeof(container->name));
    spinlock_unlock_irqrestore(&container_lock, flags);

    /* Every namespace is created fresh; nothing is cloned from the host. */
    user_ns = user_ns_create(ns_current_user(),
                             process != NULL ? process->uid : 0u,
                             process != NULL ? process->gid : 0u, NULL);
    if (user_ns == NULL) {
        goto fail;
    }
    uts_ns = uts_ns_create(ns_current_uts(), user_ns);
    if (uts_ns == NULL) {
        goto fail;
    }
    pid_ns = pid_ns_create(ns_current_pid(), user_ns);
    if (pid_ns == NULL) {
        goto fail;
    }
    mnt_ns = mnt_ns_create(ns_current_mnt(), user_ns);
    if (mnt_ns == NULL) {
        goto fail;
    }
    /*
     * A container's mount namespace begins with its own tmpfs root. Host
     * mounts are not cloned, so no host path is reachable from inside.
     */
    if (!vfs_mount_ns_root_tmpfs(mnt_ns, "container")) {
        goto fail;
    }
    net_ns = net_ns_create(ns_current_net(), user_ns);
    if (net_ns == NULL) {
        goto fail;
    }
    ipc_ns = ipc_ns_create(ns_current_ipc(), user_ns);
    if (ipc_ns == NULL) {
        goto fail;
    }

    proxy = nsproxy_clone(ns_current_proxy(), NULL);
    if (proxy == NULL) {
        goto fail;
    }
    container_proxy_replace(proxy, NS_TYPE_USER, &user_ns->common);
    container_proxy_replace(proxy, NS_TYPE_UTS, &uts_ns->common);
    container_proxy_replace(proxy, NS_TYPE_PID, &pid_ns->common);
    container_proxy_replace(proxy, NS_TYPE_MNT, &mnt_ns->common);
    container_proxy_replace(proxy, NS_TYPE_NET, &net_ns->common);
    container_proxy_replace(proxy, NS_TYPE_IPC, &ipc_ns->common);

    flags = spinlock_lock_irqsave(&container_lock);
    container->nsproxy = proxy;
    container->creator_user_ns = user_ns;
    container->ready = true;
    ns_get(&user_ns->common);
    statistics.created++;
    spinlock_unlock_irqrestore(&container_lock, flags);

    /* The proxy references above are the durable ones. */
    ns_put(&user_ns->common);
    ns_put(&uts_ns->common);
    ns_put(&pid_ns->common);
    ns_put(&mnt_ns->common);
    ns_put(&net_ns->common);
    ns_put(&ipc_ns->common);
    *id_out = id;
    return 0;

fail:
    if (proxy != NULL) {
        container_release_proxy(proxy);
    }
    if (ipc_ns != NULL) {
        ns_put(&ipc_ns->common);
    }
    if (net_ns != NULL) {
        ns_put(&net_ns->common);
    }
    if (mnt_ns != NULL) {
        ns_put(&mnt_ns->common);
    }
    if (pid_ns != NULL) {
        ns_put(&pid_ns->common);
    }
    if (uts_ns != NULL) {
        ns_put(&uts_ns->common);
    }
    if (user_ns != NULL) {
        ns_put(&user_ns->common);
    }
    flags = spinlock_lock_irqsave(&container_lock);
    memset(container, 0, sizeof(*container));
    spinlock_unlock_irqrestore(&container_lock, flags);
    return -UAPI_ENOMEM;
}

struct container *container_get(uint32_t id)
{
    struct container *container;
    uint64_t flags;

    if (!initialized) {
        return NULL;
    }
    flags = spinlock_lock_irqsave(&container_lock);
    container = container_find_locked(id);
    if (container != NULL && container->refcount < UINT32_MAX) {
        container->refcount++;
    }
    spinlock_unlock_irqrestore(&container_lock, flags);
    return container;
}

void container_put(struct container *container)
{
    struct nsproxy *proxy = NULL;
    struct user_namespace *user_ns = NULL;
    uint64_t flags;

    if (container == NULL) {
        return;
    }
    flags = spinlock_lock_irqsave(&container_lock);
    container_put_locked(container, &proxy, &user_ns);
    spinlock_unlock_irqrestore(&container_lock, flags);

    container_release_proxy(proxy);
    if (user_ns != NULL) {
        ns_put(&user_ns->common);
    }
}

static bool container_attach_locked(struct container *container)
{
    if (container->limits.pid_max != 0 &&
        container->pids >= container->limits.pid_max) {
        container->pid_limit_hits++;
        statistics.pid_limit_hits++;
        return false;
    }
    container->pids++;
    container->refcount++;
    container->state = UAPI_CONTAINER_STATE_ACTIVE;
    return true;
}

bool container_attach(struct user_process *process, struct container *container)
{
    struct nsproxy *proxy;
    uint64_t flags;
    bool allowed;

    if (process == NULL || container == NULL) {
        return false;
    }
    if (process->container != NULL) {
        return process->container == container;
    }
    flags = spinlock_lock_irqsave(&container_lock);
    allowed = container_attach_locked(container);
    if (allowed) {
        process->container = container;
    }
    spinlock_unlock_irqrestore(&container_lock, flags);
    if (!allowed) {
        return false;
    }

    /*
     * Entering switches the process onto the container's composed proxy and
     * reduces its credentials and capabilities to what the container grants.
     */
    proxy = nsproxy_get(container->nsproxy);
    if (proxy == NULL) {
        container_detach(process);
        return false;
    }
    nsproxy_put(process->nsproxy);
    process->nsproxy = proxy;
    process->uid = 0;
    process->gid = 0;
    process->capabilities &= container->caps;
    /*
     * A chroot anchor pins a dentry in the previous mount namespace. The
     * container brings its own mount tree, so an inherited anchor would be
     * meaningless and must not survive the switch.
     */
    if (process->fs_root != NULL) {
        struct vfs_dentry *fs_root = process->fs_root;

        process->fs_root = NULL;
        vfs_dentry_put(fs_root);
    }
    /*
     * A freshly forked child has no global PID yet; user_fork_current()
     * assigns its per-namespace PID after user_alloc_pid(). Reassigning here
     * would consume a second PID in the container namespace.
     */
    if (process->pid > 0) {
        user_pid_map_reassign(process, nsproxy_pid(proxy));
    }
    return true;
}

void container_detach(struct user_process *process)
{
    struct container *container;
    struct nsproxy *proxy = NULL;
    struct user_namespace *user_ns = NULL;
    uint64_t flags;

    if (process == NULL || process->container == NULL) {
        return;
    }
    container = process->container;
    process->container = NULL;
    flags = spinlock_lock_irqsave(&container_lock);
    if (container->pids != 0) {
        container->pids--;
    }
    container_put_locked(container, &proxy, &user_ns);
    spinlock_unlock_irqrestore(&container_lock, flags);
    container_release_proxy(proxy);
    if (user_ns != NULL) {
        ns_put(&user_ns->common);
    }
}

void container_process_exit(struct user_process *process)
{
    container_detach(process);
}

long container_enter(uint32_t id)
{
    struct user_process *process = user_current_process();
    struct container *container;
    long result;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    container = container_get(id);
    if (container == NULL) {
        return -UAPI_ESRCH;
    }
    if (!container_access_allowed(container)) {
        uint64_t flags = spinlock_lock_irqsave(&container_lock);

        statistics.access_denials++;
        spinlock_unlock_irqrestore(&container_lock, flags);
        container_put(container);
        return -UAPI_EPERM;
    }
    if (process->container != NULL && process->container != container) {
        container_put(container);
        return -UAPI_EBUSY;
    }
    result = container_attach(process, container) ? 0 : -UAPI_EAGAIN;
    if (result == 0) {
        uint64_t flags = spinlock_lock_irqsave(&container_lock);

        statistics.enters++;
        spinlock_unlock_irqrestore(&container_lock, flags);
    }
    container_put(container);
    return result;
}

long container_destroy(uint32_t id)
{
    struct container *container;
    struct nsproxy *proxy = NULL;
    struct user_namespace *user_ns = NULL;
    uint64_t flags;
    bool denied = false;

    container = container_get(id);
    if (container == NULL) {
        return -UAPI_ESRCH;
    }
    if (!container_access_allowed(container)) {
        denied = true;
    }
    flags = spinlock_lock_irqsave(&container_lock);
    statistics.destroys++;
    if (denied) {
        statistics.access_denials++;
        spinlock_unlock_irqrestore(&container_lock, flags);
        container_put(container);
        return -UAPI_EPERM;
    }
    /*
     * Remove the object from lookup and drop the creation reference. Attached
     * processes keep their references until they exit.
     */
    container->used = false;
    container->ready = false;
    container_put_locked(container, &proxy, &user_ns);
    statistics.destroyed++;
    spinlock_unlock_irqrestore(&container_lock, flags);

    container_release_proxy(proxy);
    if (user_ns != NULL) {
        ns_put(&user_ns->common);
    }
    container_put(container);
    return 0;
}

/*
 * Seed a container's private tmpfs root from a newc cpio image. The image is
 * validated and unpacked by the VFS under its own lock; the container lock
 * only guards the one-shot state machine. A successful seed is final: the
 * second call reports -EEXIST instead of merging an ambiguous second tree.
 */
long container_rootfs(uint32_t id, const void *image, size_t size)
{
    struct container *container;
    struct nsproxy *proxy = NULL;
    struct mnt_namespace *mnt;
    uint64_t flags;
    long result;

    if (!initialized || image == NULL || size == 0) {
        return -UAPI_EINVAL;
    }
    if (size > UAPI_CONTAINER_ROOTFS_MAX) {
        return -UAPI_E2BIG;
    }
    container = container_get(id);
    if (container == NULL) {
        return -UAPI_ESRCH;
    }
    if (!container_access_allowed(container)) {
        flags = spinlock_lock_irqsave(&container_lock);
        statistics.access_denials++;
        statistics.rootfs_denials++;
        spinlock_unlock_irqrestore(&container_lock, flags);
        container_put(container);
        return -UAPI_EPERM;
    }

    flags = spinlock_lock_irqsave(&container_lock);
    if (container->rootfs_seeding) {
        statistics.rootfs_denials++;
        spinlock_unlock_irqrestore(&container_lock, flags);
        container_put(container);
        return -UAPI_EBUSY;
    }
    if (container->rootfs_ready) {
        statistics.rootfs_denials++;
        spinlock_unlock_irqrestore(&container_lock, flags);
        container_put(container);
        return -UAPI_EEXIST;
    }
    container->rootfs_seeding = true;
    proxy = container->nsproxy;
    if (proxy == NULL) {
        container->rootfs_seeding = false;
        statistics.rootfs_denials++;
        spinlock_unlock_irqrestore(&container_lock, flags);
        container_put(container);
        return -UAPI_ESRCH;
    }
    nsproxy_get(proxy);
    spinlock_unlock_irqrestore(&container_lock, flags);

    mnt = nsproxy_mnt(proxy);
    result = vfs_unpack_cpio_in_ns(mnt, image, size);

    flags = spinlock_lock_irqsave(&container_lock);
    container->rootfs_seeding = false;
    if (result == 0) {
        container->rootfs_ready = true;
        statistics.rootfs++;
    } else {
        statistics.rootfs_denials++;
    }
    spinlock_unlock_irqrestore(&container_lock, flags);

    nsproxy_put(proxy);
    container_put(container);
    return result;
}

long container_set_limits(uint32_t id,
                          const struct uapi_container_limits *limits)
{
    struct container *container;
    uint64_t flags;

    if (limits == NULL || !container_limit_valid(limits)) {
        return -UAPI_EINVAL;
    }
    container = container_get(id);
    if (container == NULL) {
        return -UAPI_ESRCH;
    }
    if (!container_access_allowed(container)) {
        flags = spinlock_lock_irqsave(&container_lock);
        statistics.access_denials++;
        spinlock_unlock_irqrestore(&container_lock, flags);
        container_put(container);
        return -UAPI_EPERM;
    }
    flags = spinlock_lock_irqsave(&container_lock);
    container->limits = *limits;
    container->cpu_expired = false;
    spinlock_unlock_irqrestore(&container_lock, flags);
    container_put(container);
    return 0;
}

long container_info(uint32_t id, struct uapi_container_info *info)
{
    struct container *container;
    const struct nsproxy *proxy;
    uint64_t flags;

    if (info == NULL) {
        return -UAPI_EINVAL;
    }
    container = container_get(id);
    if (container == NULL) {
        return -UAPI_ESRCH;
    }
    memset(info, 0, sizeof(*info));
    flags = spinlock_lock_irqsave(&container_lock);
    info->id = container->id;
    info->state = container->pids != 0 ? UAPI_CONTAINER_STATE_ACTIVE
                                       : UAPI_CONTAINER_STATE_CREATED;
    info->owner_pid = container->owner_pid;
    info->pids = container->pids;
    info->caps = container->caps;
    info->limits = container->limits;
    info->cpu_ns_used = container->cpu_ns_used;
    info->memory_pages_used = container->memory_pages_used;
    info->io_bytes_used = container->io_bytes_used;
    info->cpu_limit_hits = container->cpu_limit_hits;
    info->memory_limit_hits = container->memory_limit_hits;
    info->io_limit_hits = container->io_limit_hits;
    info->pid_limit_hits = container->pid_limit_hits;
    info->seccomp_denials = container->seccomp_denials;
    proxy = container->nsproxy;
    CONTAINER_NS_ID(info, NS_TYPE_USER, proxy);
    CONTAINER_NS_ID(info, NS_TYPE_UTS, proxy);
    CONTAINER_NS_ID(info, NS_TYPE_PID, proxy);
    CONTAINER_NS_ID(info, NS_TYPE_MNT, proxy);
    CONTAINER_NS_ID(info, NS_TYPE_NET, proxy);
    CONTAINER_NS_ID(info, NS_TYPE_IPC, proxy);
    memcpy(info->name, container->name, sizeof(info->name));
    spinlock_unlock_irqrestore(&container_lock, flags);
    container_put(container);
    return 0;
}

uint32_t container_id(const struct container *container)
{
    return container != NULL ? container->id : 0u;
}

bool container_account_cpu(struct container *container, uint64_t ns)
{
    uint64_t flags;
    bool within;

    if (container == NULL || ns == 0) {
        return true;
    }
    flags = spinlock_lock_irqsave(&container_lock);
    container->cpu_ns_used += ns;
    within = container->limits.cpu_ns == 0 ||
             container->cpu_ns_used <= container->limits.cpu_ns;
    /*
     * Count one hit per over-limit episode, not per accounting call. A tick
     * can advance cpu_ns_used past a limit that was lowered since the previous
     * tick, so the transition must be tracked separately from the "before"
     * value; a limit update starts a fresh episode.
     */
    if (within) {
        container->cpu_expired = false;
    } else if (!container->cpu_expired) {
        container->cpu_expired = true;
        container->cpu_limit_hits++;
        statistics.cpu_limit_hits++;
    }
    spinlock_unlock_irqrestore(&container_lock, flags);
    return within;
}

bool container_cpu_tick(struct user_process *process, uint64_t ns)
{
    if (process == NULL || process->container == NULL) {
        return false;
    }
    if (!container_account_cpu(process->container, ns)) {
        process->container_exit = true;
        return true;
    }
    return false;
}

bool container_account_memory(struct container *container, uint64_t pages)
{
    uint64_t flags;
    bool within;

    if (container == NULL || pages == 0) {
        return true;
    }
    flags = spinlock_lock_irqsave(&container_lock);
    within = container->limits.memory_pages == 0 ||
             pages <= container->limits.memory_pages -
                          (container->memory_pages_used <=
                                   container->limits.memory_pages
                               ? container->memory_pages_used
                               : container->limits.memory_pages);
    if (within) {
        container->memory_pages_used += pages;
    } else {
        container->memory_limit_hits++;
        statistics.memory_limit_hits++;
    }
    spinlock_unlock_irqrestore(&container_lock, flags);
    return within;
}

void container_release_memory(struct container *container, uint64_t pages)
{
    uint64_t flags;

    if (container == NULL || pages == 0) {
        return;
    }
    flags = spinlock_lock_irqsave(&container_lock);
    if (pages > container->memory_pages_used) {
        container->memory_pages_used = 0;
    } else {
        container->memory_pages_used -= pages;
    }
    spinlock_unlock_irqrestore(&container_lock, flags);
}

bool container_memory_charge(struct user_process *process, uint64_t pages)
{
    if (process == NULL || process->container == NULL || pages == 0) {
        return true;
    }
    if (!container_account_memory(process->container, pages)) {
        return false;
    }
    process->container_pages_charged += pages;
    return true;
}

void container_memory_uncharge(struct user_process *process, uint64_t pages)
{
    uint64_t charged;

    if (process == NULL || process->container == NULL || pages == 0) {
        return;
    }
    charged = process->container_pages_charged;
    if (pages > charged) {
        pages = charged;
    }
    if (pages == 0) {
        return;
    }
    process->container_pages_charged -= pages;
    container_release_memory(process->container, pages);
}

bool container_account_io(struct container *container, uint64_t bytes)
{
    uint64_t flags;
    bool within;

    if (container == NULL || bytes == 0) {
        return true;
    }
    flags = spinlock_lock_irqsave(&container_lock);
    within = container->limits.io_bytes == 0 ||
             bytes <= container->limits.io_bytes -
                          (container->io_bytes_used <= container->limits.io_bytes
                               ? container->io_bytes_used
                               : container->limits.io_bytes);
    if (within) {
        container->io_bytes_used += bytes;
    } else {
        container->io_limit_hits++;
        statistics.io_limit_hits++;
    }
    spinlock_unlock_irqrestore(&container_lock, flags);
    return within;
}

bool container_io_charge(struct user_process *process, uint64_t bytes)
{
    if (process == NULL || process->container == NULL) {
        return true;
    }
    return container_account_io(process->container, bytes);
}

void container_io_refund(struct user_process *process, uint64_t bytes)
{
    uint64_t flags;

    if (process == NULL || process->container == NULL || bytes == 0) {
        return;
    }
    flags = spinlock_lock_irqsave(&container_lock);
    if (bytes > process->container->io_bytes_used) {
        process->container->io_bytes_used = 0;
    } else {
        process->container->io_bytes_used -= bytes;
    }
    spinlock_unlock_irqrestore(&container_lock, flags);
}

bool container_account_pid(struct container *container)
{
    uint64_t flags;
    bool within;

    if (container == NULL) {
        return false;
    }
    flags = spinlock_lock_irqsave(&container_lock);
    within = container_attach_locked(container);
    spinlock_unlock_irqrestore(&container_lock, flags);
    return within;
}

void container_release_pid(struct container *container)
{
    struct nsproxy *proxy = NULL;
    struct user_namespace *user_ns = NULL;
    uint64_t flags;

    if (container == NULL) {
        return;
    }
    flags = spinlock_lock_irqsave(&container_lock);
    if (container->pids != 0) {
        container->pids--;
    }
    container_put_locked(container, &proxy, &user_ns);
    spinlock_unlock_irqrestore(&container_lock, flags);
    container_release_proxy(proxy);
    if (user_ns != NULL) {
        ns_put(&user_ns->common);
    }
}

bool container_capable_for(struct user_process *process, uint32_t capability)
{
    if (process == NULL) {
        return true;
    }
    return (process->capabilities & capability) != 0;
}

bool container_capable(uint32_t capability)
{
    return container_capable_for(user_current_process(), capability);
}

long container_capget(uint64_t *caps)
{
    struct user_process *process = user_current_process();

    if (caps == NULL) {
        return -UAPI_EINVAL;
    }
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    *caps = process->capabilities;
    return 0;
}

long container_seccomp_install(struct user_process *process,
                               uint64_t allow_low, uint64_t allow_high)
{
    uint64_t requested[UAPI_CONTAINER_SECCOMP_WORDS] = {allow_low, allow_high};

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    /*
     * The filter is monotonic: a never-installed filter is all ones, and a
     * later installation may only clear bits. Widening is rejected.
     */
    for (uint32_t i = 0; i < UAPI_CONTAINER_SECCOMP_WORDS; i++) {
        if ((requested[i] & ~process->seccomp_allow[i]) != 0) {
            return -UAPI_EPERM;
        }
    }
    for (uint32_t i = 0; i < UAPI_CONTAINER_SECCOMP_WORDS; i++) {
        process->seccomp_allow[i] = requested[i];
    }
    process->seccomp_active = true;
    return 0;
}

bool container_syscall_allowed(struct user_process *process, uint64_t number)
{
    uint32_t word;
    uint32_t bit;
    uint64_t flags;

    if (process == NULL) {
        return true;
    }
    /*
     * The two-word filter covers syscall numbers 0-63. Once a filter is
     * installed, numbers outside that range fail closed rather than bypassing
     * the mask. This keeps later ABI additions (M20 starts at 66) inside the
     * containment boundary.
     */
    if (number >= UAPI_CONTAINER_SECCOMP_WORDS * 32u) {
        if (!process->seccomp_active) {
            return true;
        }
    } else {
        word = (uint32_t)number / 32u;
        bit = (uint32_t)number % 32u;
        if ((process->seccomp_allow[word] & (1ull << bit)) != 0) {
            return true;
        }
    }
    flags = spinlock_lock_irqsave(&container_lock);
    statistics.seccomp_denials++;
    if (process->container != NULL) {
        process->container->seccomp_denials++;
    }
    spinlock_unlock_irqrestore(&container_lock, flags);
    return false;
}
