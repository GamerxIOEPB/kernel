#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/ipc.h>
#include <kernel/log.h>
#include <kernel/net.h>
#include <kernel/ns.h>
#include <kernel/string.h>
#include <kernel/user.h>
#include <kernel/vfs.h>

#define NS_POOL_PER_TYPE 12u
#define NS_INITIAL_HOSTNAME "kernel"
#define NS_INITIAL_DOMAIN "localdomain"

static struct user_namespace user_pool[NS_POOL_PER_TYPE];
static struct uts_namespace uts_pool[NS_POOL_PER_TYPE];
static struct pid_namespace pid_pool[NS_POOL_PER_TYPE];
static struct mnt_namespace mnt_pool[NS_POOL_PER_TYPE];
static struct net_namespace net_pool[NS_POOL_PER_TYPE];
static struct ipc_namespace ipc_pool[NS_POOL_PER_TYPE];

static struct user_namespace initial_user;
static struct uts_namespace initial_uts;
static struct pid_namespace initial_pid;
static struct mnt_namespace initial_mnt;
static struct net_namespace initial_net;
static struct ipc_namespace initial_ipc;

static struct nsproxy initial_proxy;
static struct nsproxy proxy_pool[NS_MAX_PROXIES];
static struct ns_common *registry[NS_MAX_OBJECTS];
static struct ns_stats statistics;
static uint32_t next_namespace_id = 1u;
static bool initialized;

static void ns_destroy_common(struct ns_common *ns);

static const struct ns_ops user_ops = {"user", NULL};
static const struct ns_ops uts_ops = {"uts", NULL};
static const struct ns_ops pid_ops = {"pid", NULL};
static const struct ns_ops mnt_ops = {"mnt", ns_destroy_common};
static const struct ns_ops net_ops = {"net", ns_destroy_common};
static const struct ns_ops ipc_ops = {"ipc", ns_destroy_common};

static void ns_destroy_common(struct ns_common *ns)
{
    if (ns == NULL) {
        return;
    }
    switch ((enum ns_type)ns->type) {
    case NS_TYPE_MNT:
        vfs_mount_ns_release((struct mnt_namespace *)ns);
        break;
    case NS_TYPE_NET:
        net_ns_release((struct net_namespace *)ns);
        break;
    case NS_TYPE_IPC:
        ipc_ns_release((struct ipc_namespace *)ns);
        break;
    default:
        break;
    }
}

bool ns_ready(void)
{
    return initialized;
}

const struct ns_stats *ns_get_stats(void)
{
    return &statistics;
}

const char *ns_type_name(enum ns_type type)
{
    static const char *const names[NS_TYPE_COUNT] = {
        "user", "uts", "pid", "mnt", "net", "ipc",
    };

    if ((uint32_t)type >= NS_TYPE_COUNT) {
        return "unknown";
    }
    return names[type];
}

static bool ns_is_initial(const struct ns_common *ns)
{
    return ns == &initial_user.common || ns == &initial_uts.common ||
           ns == &initial_pid.common || ns == &initial_mnt.common ||
           ns == &initial_net.common || ns == &initial_ipc.common;
}

bool ns_common_init(struct ns_common *ns, enum ns_type type,
                    struct ns_common *parent, struct ns_common *owner,
                    const struct ns_ops *ops)
{
    uint32_t slot = NS_MAX_OBJECTS;

    if (ns == NULL || ops == NULL || (uint32_t)type >= NS_TYPE_COUNT ||
        next_namespace_id == 0) {
        return false;
    }
    for (uint32_t i = 0; i < NS_MAX_OBJECTS; i++) {
        if (registry[i] == NULL) {
            slot = i;
            break;
        }
    }
    if (slot == NS_MAX_OBJECTS) {
        return false;
    }
    memset(ns, 0, sizeof(*ns));
    ns->used = true;
    ns->type = (uint8_t)type;
    ns->id = next_namespace_id++;
    if (next_namespace_id == 0) {
        next_namespace_id = 1;
    }
    ns->refcount = 1;
    ns->parent = parent;
    ns->owner = owner;
    ns->ops = ops;
    registry[slot] = ns;
    if (parent != NULL) {
        ns_get(parent);
    }
    if (owner != NULL && owner != parent) {
        ns_get(owner);
    }
    statistics.created++;
    return true;
}

void ns_common_fini(struct ns_common *ns)
{
    struct ns_common *parent;
    struct ns_common *owner;

    if (ns == NULL || !ns->used || ns_is_initial(ns)) {
        return;
    }
    if (ns->ops != NULL && ns->ops->destroy != NULL) {
        ns->ops->destroy(ns);
    }
    for (uint32_t i = 0; i < NS_MAX_OBJECTS; i++) {
        if (registry[i] == ns) {
            registry[i] = NULL;
            break;
        }
    }
    parent = ns->parent;
    owner = ns->owner;
    ns->used = false;
    ns->parent = NULL;
    ns->owner = NULL;
    statistics.destroyed++;
    if (parent != NULL) {
        ns_put(parent);
    }
    if (owner != NULL && owner != parent) {
        ns_put(owner);
    }
}

void ns_get(struct ns_common *ns)
{
    if (ns == NULL || !ns->used || ns_is_initial(ns) ||
        ns->refcount == UINT32_MAX) {
        return;
    }
    ns->refcount++;
}

void ns_put(struct ns_common *ns)
{
    if (ns == NULL || !ns->used || ns_is_initial(ns)) {
        return;
    }
    if (ns->refcount == 0) {
        return;
    }
    ns->refcount--;
    if (ns->refcount == 0) {
        ns_common_fini(ns);
    }
}

struct ns_common *ns_find(uint32_t id)
{
    if (id == 0) {
        return NULL;
    }
    for (uint32_t i = 0; i < NS_MAX_OBJECTS; i++) {
        if (registry[i] != NULL && registry[i]->id == id) {
            return registry[i];
        }
    }
    return NULL;
}

struct nsproxy *nsproxy_initial(void)
{
    return &initial_proxy;
}

struct nsproxy *nsproxy_get(struct nsproxy *proxy)
{
    if (proxy == NULL || !proxy->used) {
        return NULL;
    }
    if (proxy != &initial_proxy && proxy->refcount < UINT32_MAX) {
        proxy->refcount++;
    }
    return proxy;
}

static struct nsproxy *nsproxy_alloc(void)
{
    for (uint32_t i = 0; i < NS_MAX_PROXIES; i++) {
        if (!proxy_pool[i].used) {
            memset(&proxy_pool[i], 0, sizeof(proxy_pool[i]));
            proxy_pool[i].used = true;
            proxy_pool[i].refcount = 1;
            statistics.proxies++;
            return &proxy_pool[i];
        }
    }
    return NULL;
}

void nsproxy_put(struct nsproxy *proxy)
{
    if (proxy == NULL || !proxy->used || proxy == &initial_proxy) {
        return;
    }
    if (proxy->refcount == 0) {
        return;
    }
    proxy->refcount--;
    if (proxy->refcount != 0) {
        return;
    }
    for (uint32_t i = 0; i < NS_TYPE_COUNT; i++) {
        if (proxy->ns[i] != NULL) {
            ns_put(proxy->ns[i]);
            proxy->ns[i] = NULL;
        }
    }
    memset(proxy, 0, sizeof(*proxy));
    statistics.proxy_frees++;
}

struct nsproxy *nsproxy_clone(const struct nsproxy *parent,
                              struct pid_namespace *pid_override)
{
    struct nsproxy *proxy;

    if (parent == NULL) {
        parent = &initial_proxy;
    }
    proxy = nsproxy_alloc();
    if (proxy == NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < NS_TYPE_COUNT; i++) {
        proxy->ns[i] = parent->ns[i];
        ns_get(proxy->ns[i]);
    }
    if (pid_override != NULL) {
        ns_put(proxy->ns[NS_TYPE_PID]);
        proxy->ns[NS_TYPE_PID] = &pid_override->common;
        ns_get(proxy->ns[NS_TYPE_PID]);
    }
    return proxy;
}

static void nsproxy_replace(struct nsproxy *proxy, enum ns_type type,
                            struct ns_common *ns)
{
    if (proxy == NULL || ns == NULL) {
        return;
    }
    ns_get(ns);
    ns_put(proxy->ns[type]);
    proxy->ns[type] = ns;
}

struct user_namespace *user_ns_initial(void)
{
    return &initial_user;
}

struct user_namespace *user_ns_create(struct user_namespace *parent,
                                      uint32_t uid, uint32_t gid,
                                      struct user_namespace *owner)
{
    struct user_namespace *ns = NULL;

    if (parent == NULL || owner != NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < NS_POOL_PER_TYPE; i++) {
        if (!user_pool[i].common.used) {
            ns = &user_pool[i];
            break;
        }
    }
    if (ns == NULL) {
        return NULL;
    }
    memset(ns, 0, sizeof(*ns));
    if (!ns_common_init(&ns->common, NS_TYPE_USER, &parent->common, NULL,
                        &user_ops)) {
        return NULL;
    }
    ns->uid_offset = uid;
    ns->gid_offset = gid;
    ns->uid_count = 1;
    ns->gid_count = 1;
    return ns;
}

bool user_ns_map_uid(const struct user_namespace *ns, uint32_t inside,
                     uint32_t *outside)
{
    if (ns == NULL || outside == NULL) {
        return false;
    }
    if (ns->common.parent == NULL) {
        *outside = inside;
        return true;
    }
    if (ns->uid_count == 0 || inside >= ns->uid_count) {
        return false;
    }
    *outside = ns->uid_offset + inside;
    return true;
}

bool user_ns_map_gid(const struct user_namespace *ns, uint32_t inside,
                     uint32_t *outside)
{
    if (ns == NULL || outside == NULL) {
        return false;
    }
    if (ns->common.parent == NULL) {
        *outside = inside;
        return true;
    }
    if (ns->gid_count == 0 || inside >= ns->gid_count) {
        return false;
    }
    *outside = ns->gid_offset + inside;
    return true;
}

bool user_ns_to_initial_uid(const struct user_namespace *ns, uint32_t inside,
                            uint32_t *outside)
{
    uint32_t id = inside;

    if (ns == NULL || outside == NULL) {
        return false;
    }
    for (uint32_t depth = 0; depth < 16u; depth++) {
        if (!user_ns_map_uid(ns, id, &id)) {
            return false;
        }
        if (ns->common.parent == NULL) {
            *outside = id;
            return true;
        }
        ns = (const struct user_namespace *)ns->common.parent;
    }
    return false;
}

bool user_ns_to_initial_gid(const struct user_namespace *ns, uint32_t inside,
                            uint32_t *outside)
{
    uint32_t id = inside;

    if (ns == NULL || outside == NULL) {
        return false;
    }
    for (uint32_t depth = 0; depth < 16u; depth++) {
        if (!user_ns_map_gid(ns, id, &id)) {
            return false;
        }
        if (ns->common.parent == NULL) {
            *outside = id;
            return true;
        }
        ns = (const struct user_namespace *)ns->common.parent;
    }
    return false;
}

struct uts_namespace *uts_ns_initial(void)
{
    return &initial_uts;
}

struct uts_namespace *uts_ns_create(struct uts_namespace *parent,
                                    struct user_namespace *owner)
{
    struct uts_namespace *ns = NULL;

    if (parent == NULL || owner == NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < NS_POOL_PER_TYPE; i++) {
        if (!uts_pool[i].common.used) {
            ns = &uts_pool[i];
            break;
        }
    }
    if (ns == NULL) {
        return NULL;
    }
    memset(ns, 0, sizeof(*ns));
    if (!ns_common_init(&ns->common, NS_TYPE_UTS, &parent->common,
                        &owner->common, &uts_ops)) {
        return NULL;
    }
    strlcpy(ns->hostname, parent->hostname, sizeof(ns->hostname));
    strlcpy(ns->domainname, parent->domainname, sizeof(ns->domainname));
    return ns;
}

static bool uts_name_valid(const char *name, size_t length)
{
    if (name == NULL || length >= NS_NAME_MAX) {
        return false;
    }
    for (size_t i = 0; i < length; i++) {
        if (name[i] == '\0' || name[i] == '/') {
            return false;
        }
    }
    return true;
}

bool uts_ns_set_hostname(struct uts_namespace *ns, const char *name,
                         size_t length)
{
    if (ns == NULL || !uts_name_valid(name, length)) {
        return false;
    }
    memset(ns->hostname, 0, sizeof(ns->hostname));
    memcpy(ns->hostname, name, length);
    statistics.hostname_sets++;
    return true;
}

bool uts_ns_set_domainname(struct uts_namespace *ns, const char *name,
                           size_t length)
{
    if (ns == NULL || !uts_name_valid(name, length)) {
        return false;
    }
    memset(ns->domainname, 0, sizeof(ns->domainname));
    memcpy(ns->domainname, name, length);
    statistics.domainname_sets++;
    return true;
}

struct pid_namespace *pid_ns_initial(void)
{
    return &initial_pid;
}

struct pid_namespace *pid_ns_create(struct pid_namespace *parent,
                                    struct user_namespace *owner)
{
    struct pid_namespace *ns = NULL;
    const struct ns_common *ancestor;
    uint32_t depth = 1;

    if (parent == NULL || owner == NULL) {
        return NULL;
    }
    for (ancestor = &parent->common; ancestor != NULL;
         ancestor = ancestor->parent) {
        if (ancestor->type != NS_TYPE_PID) {
            break;
        }
        depth++;
    }
    if (depth > NS_MAX_PID_DEPTH) {
        return NULL;
    }
    for (uint32_t i = 0; i < NS_POOL_PER_TYPE; i++) {
        if (!pid_pool[i].common.used) {
            ns = &pid_pool[i];
            break;
        }
    }
    if (ns == NULL) {
        return NULL;
    }
    memset(ns, 0, sizeof(*ns));
    if (!ns_common_init(&ns->common, NS_TYPE_PID, &parent->common,
                        &owner->common, &pid_ops)) {
        return NULL;
    }
    /*
     * The first child created in a namespace becomes PID 1, exactly like the
     * Linux PID-namespace model. The initial namespace's counter is advanced
     * past the init process during bootstrap.
     */
    ns->next_pid = 1u;
    return ns;
}

uint32_t pid_ns_alloc(struct pid_namespace *ns)
{
    uint32_t pid;

    if (ns == NULL || !ns->common.used) {
        return 0;
    }
    pid = ns->next_pid;
    if (pid == 0 || pid == UINT32_MAX) {
        return 0;
    }
    ns->next_pid = pid + 1u;
    return pid;
}

struct mnt_namespace *mnt_ns_initial(void)
{
    return &initial_mnt;
}

struct net_namespace *net_ns_initial(void)
{
    return &initial_net;
}

struct ipc_namespace *ipc_ns_initial(void)
{
    return &initial_ipc;
}

struct mnt_namespace *mnt_ns_create(struct mnt_namespace *parent,
                                    struct user_namespace *owner)
{
    struct mnt_namespace *ns = NULL;

    if (parent == NULL || owner == NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < NS_POOL_PER_TYPE; i++) {
        if (!mnt_pool[i].common.used) {
            ns = &mnt_pool[i];
            break;
        }
    }
    if (ns == NULL) {
        return NULL;
    }
    memset(ns, 0, sizeof(*ns));
    if (!ns_common_init(&ns->common, NS_TYPE_MNT, &parent->common,
                        &owner->common, &mnt_ops)) {
        return NULL;
    }
    return ns;
}

struct net_namespace *net_ns_create(struct net_namespace *parent,
                                    struct user_namespace *owner)
{
    struct net_namespace *ns = NULL;

    if (parent == NULL || owner == NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < NS_POOL_PER_TYPE; i++) {
        if (!net_pool[i].common.used) {
            ns = &net_pool[i];
            break;
        }
    }
    if (ns == NULL) {
        return NULL;
    }
    memset(ns, 0, sizeof(*ns));
    if (!ns_common_init(&ns->common, NS_TYPE_NET, &parent->common,
                        &owner->common, &net_ops)) {
        return NULL;
    }
    if (!net_ns_init(ns)) {
        ns_common_fini(&ns->common);
        return NULL;
    }
    return ns;
}

struct ipc_namespace *ipc_ns_create(struct ipc_namespace *parent,
                                    struct user_namespace *owner)
{
    struct ipc_namespace *ns = NULL;

    if (parent == NULL || owner == NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < NS_POOL_PER_TYPE; i++) {
        if (!ipc_pool[i].common.used) {
            ns = &ipc_pool[i];
            break;
        }
    }
    if (ns == NULL) {
        return NULL;
    }
    memset(ns, 0, sizeof(*ns));
    if (!ns_common_init(&ns->common, NS_TYPE_IPC, &parent->common,
                        &owner->common, &ipc_ops)) {
        return NULL;
    }
    return ns;
}

struct nsproxy *ns_current_proxy(void)
{
    struct user_process *process = user_current_process();

    if (process != NULL && process->nsproxy != NULL) {
        return process->nsproxy;
    }
    return &initial_proxy;
}

struct user_namespace *ns_current_user(void)
{
    return nsproxy_user(ns_current_proxy());
}

struct uts_namespace *ns_current_uts(void)
{
    return nsproxy_uts(ns_current_proxy());
}

struct pid_namespace *ns_current_pid(void)
{
    return nsproxy_pid(ns_current_proxy());
}

struct mnt_namespace *ns_current_mnt(void)
{
    return nsproxy_mnt(ns_current_proxy());
}

struct net_namespace *ns_current_net(void)
{
    return nsproxy_net(ns_current_proxy());
}

struct ipc_namespace *ns_current_ipc(void)
{
    return nsproxy_ipc(ns_current_proxy());
}

bool ns_owner_is_current_user(const struct ns_common *ns)
{
    struct user_namespace *current = ns_current_user();

    if (ns == NULL || current == NULL) {
        return false;
    }
    if (ns->type == NS_TYPE_USER && ns->owner == NULL) {
        return (const struct ns_common *)current == ns;
    }
    if (ns->owner == NULL) {
        return current->common.parent == NULL;
    }
    return ns->owner == &current->common;
}

bool ns_current_is_admin(void)
{
    struct user_process *process = user_current_process();

    if (process == NULL) {
        return false;
    }
    return process->uid == 0 && process->gid == 0;
}

static void ns_unshare_release(struct ns_common *ns)
{
    if (ns != NULL) {
        ns_put(ns);
    }
}

long ns_unshare(uint64_t flags)
{
    struct user_process *process = user_current_process();
    struct nsproxy *old_proxy;
    struct nsproxy *proxy;
    struct user_namespace *new_user = NULL;
    struct uts_namespace *new_uts = NULL;
    struct pid_namespace *new_pid = NULL;
    struct mnt_namespace *new_mnt = NULL;
    struct net_namespace *new_net = NULL;
    struct ipc_namespace *new_ipc = NULL;
    struct pid_namespace *old_pending = NULL;
    bool pending_changed = false;

    if (flags == 0 || (flags & ~UAPI_CLONE_NEWALL) != 0) {
        return -UAPI_EINVAL;
    }
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    old_proxy = process->nsproxy != NULL ? process->nsproxy
                                         : nsproxy_initial();

    if ((flags & UAPI_CLONE_NEWUSER) != 0) {
        new_user = user_ns_create(nsproxy_user(old_proxy), process->uid,
                                  process->gid, NULL);
        if (new_user == NULL) {
            return -UAPI_ENOMEM;
        }
    }
    {
        struct user_namespace *owner =
            new_user != NULL ? new_user : nsproxy_user(old_proxy);

        if ((flags & UAPI_CLONE_NEWUTS) != 0) {
            new_uts = uts_ns_create(nsproxy_uts(old_proxy), owner);
            if (new_uts == NULL) {
                goto fail;
            }
        }
        if ((flags & UAPI_CLONE_NEWPID) != 0) {
            new_pid = pid_ns_create(nsproxy_pid(old_proxy), owner);
            if (new_pid == NULL) {
                goto fail;
            }
        }
        if ((flags & UAPI_CLONE_NEWNS) != 0) {
            new_mnt = mnt_ns_create(nsproxy_mnt(old_proxy), owner);
            if (new_mnt == NULL) {
                goto fail;
            }
            if (!vfs_mount_ns_clone(new_mnt, nsproxy_mnt(old_proxy))) {
                goto fail;
            }
        }
        if ((flags & UAPI_CLONE_NEWNET) != 0) {
            new_net = net_ns_create(nsproxy_net(old_proxy), owner);
            if (new_net == NULL) {
                goto fail;
            }
        }
        if ((flags & UAPI_CLONE_NEWIPC) != 0) {
            new_ipc = ipc_ns_create(nsproxy_ipc(old_proxy), owner);
            if (new_ipc == NULL) {
                goto fail;
            }
        }
    }

    proxy = nsproxy_clone(old_proxy, NULL);
    if (proxy == NULL) {
        goto fail;
    }
    if (new_user != NULL) {
        nsproxy_replace(proxy, NS_TYPE_USER, &new_user->common);
        process->uid = 0;
        process->gid = 0;
    }
    if (new_uts != NULL) {
        nsproxy_replace(proxy, NS_TYPE_UTS, &new_uts->common);
    }
    if (new_mnt != NULL) {
        nsproxy_replace(proxy, NS_TYPE_MNT, &new_mnt->common);
    }
    if (new_net != NULL) {
        nsproxy_replace(proxy, NS_TYPE_NET, &new_net->common);
    }
    if (new_ipc != NULL) {
        nsproxy_replace(proxy, NS_TYPE_IPC, &new_ipc->common);
    }

    if (new_pid != NULL) {
        old_pending = process->pending_pid_ns;
        ns_get(&new_pid->common);
        process->pending_pid_ns = new_pid;
        pending_changed = true;
    }

    nsproxy_put(old_proxy);
    process->nsproxy = proxy;
    statistics.unshares++;

    /*
     * The proxy and pending-slot references above are the durable ones. Drop
     * the creation references held by this function.
     */
    ns_unshare_release(new_user != NULL ? &new_user->common : NULL);
    ns_unshare_release(new_uts != NULL ? &new_uts->common : NULL);
    ns_unshare_release(new_mnt != NULL ? &new_mnt->common : NULL);
    ns_unshare_release(new_net != NULL ? &new_net->common : NULL);
    ns_unshare_release(new_ipc != NULL ? &new_ipc->common : NULL);
    if (new_pid != NULL) {
        ns_unshare_release(&new_pid->common);
    }
    if (pending_changed) {
        if (old_pending != NULL) {
            ns_put(&old_pending->common);
        }
    }
    return 0;

fail:
    if (new_user != NULL) {
        ns_put(&new_user->common);
    }
    if (new_uts != NULL) {
        ns_put(&new_uts->common);
    }
    if (new_pid != NULL) {
        ns_put(&new_pid->common);
    }
    if (new_mnt != NULL) {
        ns_put(&new_mnt->common);
    }
    if (new_net != NULL) {
        ns_put(&new_net->common);
    }
    if (new_ipc != NULL) {
        ns_put(&new_ipc->common);
    }
    return -UAPI_ENOMEM;
}

static void ns_init_common(struct ns_common *ns, enum ns_type type,
                           struct ns_common *parent, struct ns_common *owner,
                           const struct ns_ops *ops)
{
    if (!ns_common_init(ns, type, parent, owner, ops)) {
        return;
    }
}

bool ns_init(void)
{
    if (initialized) {
        return true;
    }
    memset(&statistics, 0, sizeof(statistics));
    memset(registry, 0, sizeof(registry));
    memset(proxy_pool, 0, sizeof(proxy_pool));
    memset(user_pool, 0, sizeof(user_pool));
    memset(uts_pool, 0, sizeof(uts_pool));
    memset(pid_pool, 0, sizeof(pid_pool));
    memset(mnt_pool, 0, sizeof(mnt_pool));
    memset(net_pool, 0, sizeof(net_pool));
    memset(ipc_pool, 0, sizeof(ipc_pool));
    memset(&initial_proxy, 0, sizeof(initial_proxy));
    next_namespace_id = 1u;

    memset(&initial_user, 0, sizeof(initial_user));
    memset(&initial_uts, 0, sizeof(initial_uts));
    memset(&initial_pid, 0, sizeof(initial_pid));
    memset(&initial_mnt, 0, sizeof(initial_mnt));
    memset(&initial_net, 0, sizeof(initial_net));
    memset(&initial_ipc, 0, sizeof(initial_ipc));

    ns_init_common(&initial_user.common, NS_TYPE_USER, NULL, NULL, &user_ops);
    ns_init_common(&initial_uts.common, NS_TYPE_UTS, NULL, NULL, &uts_ops);
    ns_init_common(&initial_pid.common, NS_TYPE_PID, NULL, NULL, &pid_ops);
    ns_init_common(&initial_mnt.common, NS_TYPE_MNT, NULL, NULL, &mnt_ops);
    ns_init_common(&initial_net.common, NS_TYPE_NET, NULL, NULL, &net_ops);
    ns_init_common(&initial_ipc.common, NS_TYPE_IPC, NULL, NULL, &ipc_ops);

    if (!initial_user.common.used || !initial_uts.common.used ||
        !initial_pid.common.used || !initial_mnt.common.used ||
        !initial_net.common.used || !initial_ipc.common.used) {
        return false;
    }
    strlcpy(initial_uts.hostname, NS_INITIAL_HOSTNAME,
            sizeof(initial_uts.hostname));
    strlcpy(initial_uts.domainname, NS_INITIAL_DOMAIN,
            sizeof(initial_uts.domainname));
    initial_pid.next_pid = 1u;

    memset(&initial_proxy, 0, sizeof(initial_proxy));
    initial_proxy.used = true;
    initial_proxy.refcount = 1;
    initial_proxy.ns[NS_TYPE_USER] = &initial_user.common;
    initial_proxy.ns[NS_TYPE_UTS] = &initial_uts.common;
    initial_proxy.ns[NS_TYPE_PID] = &initial_pid.common;
    initial_proxy.ns[NS_TYPE_MNT] = &initial_mnt.common;
    initial_proxy.ns[NS_TYPE_NET] = &initial_net.common;
    initial_proxy.ns[NS_TYPE_IPC] = &initial_ipc.common;

    if (!ipc_init()) {
        return false;
    }
    initialized = true;
    return true;
}

void ns_report(void)
{
    pr_info("ns: ready=%u created=%llu destroyed=%llu unshares=%llu proxies=%llu/%llu",
            initialized ? 1u : 0u,
            (unsigned long long)statistics.created,
            (unsigned long long)statistics.destroyed,
            (unsigned long long)statistics.unshares,
            (unsigned long long)statistics.proxies,
            (unsigned long long)statistics.proxy_frees);
    pr_info("ns: initial user=%u uts=%u pid=%u mnt=%u net=%u ipc=%u hostname=%s",
            (unsigned int)initial_user.common.id,
            (unsigned int)initial_uts.common.id,
            (unsigned int)initial_pid.common.id,
            (unsigned int)initial_mnt.common.id,
            (unsigned int)initial_net.common.id,
            (unsigned int)initial_ipc.common.id, initial_uts.hostname);
}
