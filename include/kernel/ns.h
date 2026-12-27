#ifndef KERNEL_NS_H
#define KERNEL_NS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#define NS_MAX_OBJECTS 64u
#define NS_MAX_PROXIES 16u
#define NS_MAX_PID_DEPTH 4u
#define NS_NAME_MAX 65u

enum ns_type {
    NS_TYPE_USER = 0,
    NS_TYPE_UTS,
    NS_TYPE_PID,
    NS_TYPE_MNT,
    NS_TYPE_NET,
    NS_TYPE_IPC,
    NS_TYPE_COUNT
};

#define NS_TYPE_MASK(type) (1u << (uint32_t)(type))
#define NS_ALL_TYPES ((1u << NS_TYPE_COUNT) - 1u)

struct ns_common;
struct user_process;
struct net_device;
struct user_namespace;
struct uts_namespace;
struct pid_namespace;
struct mnt_namespace;
struct net_namespace;
struct ipc_namespace;

struct ns_ops {
    const char *name;
    void (*destroy)(struct ns_common *ns);
};

struct ns_common {
    bool used;
    uint8_t type;
    uint8_t reserved[2];
    uint32_t id;
    uint32_t refcount;
    struct ns_common *parent;
    struct ns_common *owner;
    const struct ns_ops *ops;
};

struct nsproxy {
    bool used;
    uint32_t refcount;
    struct ns_common *ns[NS_TYPE_COUNT];
};

struct uts_namespace {
    struct ns_common common;
    char hostname[NS_NAME_MAX];
    char domainname[NS_NAME_MAX];
};

struct pid_namespace {
    struct ns_common common;
    uint32_t next_pid;
};

/*
 * The initial user namespace is the identity mapping. Every other user
 * namespace maps a single id (usually 0) to one id in its parent. This is the
 * subset of Linux's uid_map model that M13 implements; see the current limits
 * in docs/status/limitations.md.
 */
struct user_namespace {
    struct ns_common common;
    uint32_t uid_offset;
    uint32_t gid_offset;
    uint32_t uid_count;
    uint32_t gid_count;
};

/*
 * Mount, network, and IPC namespaces keep their subsystem state in the VFS,
 * network, and IPC pools respectively. The namespace object itself only
 * carries the common identity and lifetime fields.
 */
struct mnt_namespace {
    struct ns_common common;
};

struct net_namespace {
    struct ns_common common;
    struct net_device *default_device;
};

struct ipc_namespace {
    struct ns_common common;
};

struct pid_mapping {
    struct pid_namespace *ns;
    uint32_t pid;
};

struct ns_stats {
    uint64_t created;
    uint64_t destroyed;
    uint64_t unshares;
    uint64_t hostname_sets;
    uint64_t domainname_sets;
    uint64_t proxies;
    uint64_t proxy_frees;
};

bool ns_init(void);
bool ns_ready(void);
const struct ns_stats *ns_get_stats(void);
void ns_report(void);

bool ns_common_init(struct ns_common *ns, enum ns_type type,
                    struct ns_common *parent, struct ns_common *owner,
                    const struct ns_ops *ops);
void ns_common_fini(struct ns_common *ns);
void ns_get(struct ns_common *ns);
void ns_put(struct ns_common *ns);
struct ns_common *ns_find(uint32_t id);
const char *ns_type_name(enum ns_type type);

struct nsproxy *nsproxy_initial(void);
struct nsproxy *nsproxy_get(struct nsproxy *proxy);
void nsproxy_put(struct nsproxy *proxy);
struct nsproxy *nsproxy_clone(const struct nsproxy *parent,
                              struct pid_namespace *pid_override);

static inline struct user_namespace *
nsproxy_user(const struct nsproxy *proxy)
{
    return (struct user_namespace *)proxy->ns[NS_TYPE_USER];
}

static inline struct uts_namespace *
nsproxy_uts(const struct nsproxy *proxy)
{
    return (struct uts_namespace *)proxy->ns[NS_TYPE_UTS];
}

static inline struct pid_namespace *
nsproxy_pid(const struct nsproxy *proxy)
{
    return (struct pid_namespace *)proxy->ns[NS_TYPE_PID];
}

static inline struct mnt_namespace *
nsproxy_mnt(const struct nsproxy *proxy)
{
    return (struct mnt_namespace *)proxy->ns[NS_TYPE_MNT];
}

static inline struct net_namespace *
nsproxy_net(const struct nsproxy *proxy)
{
    return (struct net_namespace *)proxy->ns[NS_TYPE_NET];
}

static inline struct ipc_namespace *
nsproxy_ipc(const struct nsproxy *proxy)
{
    return (struct ipc_namespace *)proxy->ns[NS_TYPE_IPC];
}

struct user_namespace *user_ns_initial(void);
struct user_namespace *user_ns_create(struct user_namespace *parent,
                                      uint32_t uid, uint32_t gid,
                                      struct user_namespace *owner);
bool user_ns_map_uid(const struct user_namespace *ns, uint32_t inside,
                     uint32_t *outside);
bool user_ns_map_gid(const struct user_namespace *ns, uint32_t inside,
                     uint32_t *outside);
bool user_ns_to_initial_uid(const struct user_namespace *ns, uint32_t inside,
                            uint32_t *outside);
bool user_ns_to_initial_gid(const struct user_namespace *ns, uint32_t inside,
                            uint32_t *outside);

struct uts_namespace *uts_ns_initial(void);
struct uts_namespace *uts_ns_create(struct uts_namespace *parent,
                                    struct user_namespace *owner);
bool uts_ns_set_hostname(struct uts_namespace *ns, const char *name,
                         size_t length);
bool uts_ns_set_domainname(struct uts_namespace *ns, const char *name,
                           size_t length);

struct pid_namespace *pid_ns_initial(void);
struct pid_namespace *pid_ns_create(struct pid_namespace *parent,
                                    struct user_namespace *owner);
uint32_t pid_ns_alloc(struct pid_namespace *ns);

/* Subsystem initial namespaces are created by ns_init(). */
struct mnt_namespace *mnt_ns_initial(void);
struct net_namespace *net_ns_initial(void);
struct ipc_namespace *ipc_ns_initial(void);
struct mnt_namespace *mnt_ns_create(struct mnt_namespace *parent,
                                    struct user_namespace *owner);
struct net_namespace *net_ns_create(struct net_namespace *parent,
                                    struct user_namespace *owner);
struct ipc_namespace *ipc_ns_create(struct ipc_namespace *parent,
                                    struct user_namespace *owner);

/* Current-process namespace helpers, with the initial namespace as fallback. */
struct user_namespace *ns_current_user(void);
struct uts_namespace *ns_current_uts(void);
struct pid_namespace *ns_current_pid(void);
struct mnt_namespace *ns_current_mnt(void);
struct net_namespace *ns_current_net(void);
struct ipc_namespace *ns_current_ipc(void);
struct nsproxy *ns_current_proxy(void);

long ns_unshare(uint64_t flags);
bool ns_current_is_admin(void);
bool ns_owner_is_current_user(const struct ns_common *ns);

#endif /* KERNEL_NS_H */
