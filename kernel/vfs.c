#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/block.h>
#include <kernel/kfs.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/module.h>
#include <kernel/ns.h>
#include <kernel/spinlock.h>
#include <kernel/string.h>
#include <kernel/timer.h>
#include <kernel/tmpfs.h>
#include <kernel/vfs.h>
#include <kernel/vm.h>

#define VFS_INITRAMFS_MODULE 3u
#define VFS_FILE_MAX_BYTES (VM_FILE_MAX_PAGES * KERNEL_PAGE_SIZE)

struct vfs_mount {
    bool used;
    struct mnt_namespace *ns;
    struct vfs_dentry *mountpoint;
    struct vfs_superblock *superblock;
};

static struct vfs_inode inodes[VFS_MAX_INODES];
static struct vfs_dentry dentries[VFS_MAX_DENTRIES];
static struct vfs_file files[VFS_MAX_FILES];
static struct vfs_superblock superblocks[VFS_MAX_SUPERBLOCKS];
static struct vfs_mount mounts[VFS_MAX_MOUNTS];
static struct spinlock vfs_lock = SPINLOCK_INITIALIZER;
static struct vfs_stats statistics;
static uint32_t mount_count;
static bool vfs_initialized;
static bool vfs_booted;

static int vfs_mount_superblock_in_ns_locked(
    struct vfs_superblock *superblock, const char *path,
    struct mnt_namespace *ns, struct vfs_dentry *anchor);
static bool vfs_mount_kfs_anchored_locked(const char *path,
                                          struct block_device *device,
                                          struct mnt_namespace *ns,
                                          struct vfs_dentry *anchor);

static const struct vfs_cred vfs_root_cred = {0u, 0u};

static uint64_t vfs_now(void)
{
    return clock_monotonic_ns() / 1000000000ull;
}

static uint32_t vfs_hex(const char *text, size_t length)
{
    uint32_t value = 0;

    for (size_t i = 0; i < length; i++) {
        char character = text[i];

        value <<= 4;
        if (character >= '0' && character <= '9') {
            value |= (uint32_t)(character - '0');
        } else if (character >= 'a' && character <= 'f') {
            value |= (uint32_t)(character - 'a' + 10);
        } else if (character >= 'A' && character <= 'F') {
            value |= (uint32_t)(character - 'A' + 10);
        } else {
            break;
        }
    }
    return value;
}

uint64_t vfs_lock_irqsave(void)
{
    return spinlock_lock_irqsave(&vfs_lock);
}

void vfs_unlock_irqrestore(uint64_t flags)
{
    spinlock_unlock_irqrestore(&vfs_lock, flags);
}

static void vfs_dentry_ref_locked(struct vfs_dentry *dentry)
{
    if (dentry != NULL) {
        dentry->refcount++;
    }
}

static struct vfs_mount *vfs_mount_find_locked(struct mnt_namespace *ns,
                                               struct vfs_dentry *mountpoint)
{
    if (ns == NULL || mountpoint == NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (mounts[i].used && mounts[i].ns == ns &&
            mounts[i].mountpoint == mountpoint) {
            return &mounts[i];
        }
    }
    return NULL;
}

static struct vfs_mount *vfs_mount_root_locked(struct mnt_namespace *ns)
{
    if (ns == NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (mounts[i].used && mounts[i].ns == ns &&
            mounts[i].mountpoint == NULL) {
            return &mounts[i];
        }
    }
    return NULL;
}

static struct vfs_mount *vfs_mount_for_superblock_locked(
    struct mnt_namespace *ns, struct vfs_superblock *superblock)
{
    if (ns == NULL || superblock == NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (mounts[i].used && mounts[i].ns == ns &&
            mounts[i].superblock == superblock &&
            mounts[i].mountpoint != NULL) {
            return &mounts[i];
        }
    }
    return NULL;
}

static struct vfs_dentry *vfs_effective_locked(struct mnt_namespace *ns,
                                               struct vfs_dentry *dentry)
{
    for (uint32_t depth = 0; depth < VFS_MAX_SYMLINKS + 1u; depth++) {
        struct vfs_mount *mount = vfs_mount_find_locked(ns, dentry);

        if (mount == NULL || mount->superblock == NULL ||
            mount->superblock->root_dentry == NULL) {
            break;
        }
        dentry = mount->superblock->root_dentry;
    }
    return dentry;
}

static void vfs_superblock_finalize_locked(struct vfs_superblock *superblock)
{
    struct vfs_dentry *root;
    struct vfs_inode *root_inode;

    if (superblock == NULL || !superblock->used) {
        return;
    }
    root = superblock->root_dentry;
    superblock->root_dentry = NULL;
    if (root != NULL) {
        vfs_dentry_put_locked(root);
    }
    root_inode = superblock->root;
    superblock->root = NULL;
    if (root_inode != NULL) {
        vfs_inode_put_locked(root_inode);
    }
    if (superblock->ops != NULL && superblock->ops->unmount != NULL) {
        superblock->ops->unmount(superblock);
    }
    vfs_superblock_free_locked(superblock);
}

static struct vfs_mount *vfs_mount_alloc_locked(
    struct mnt_namespace *ns, struct vfs_dentry *mountpoint,
    struct vfs_superblock *superblock)
{
    struct vfs_mount *mount = NULL;

    if (ns == NULL || superblock == NULL ||
        superblock->root_dentry == NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (!mounts[i].used) {
            mount = &mounts[i];
            break;
        }
    }
    if (mount == NULL) {
        return NULL;
    }
    if (mountpoint != NULL) {
        if (vfs_mount_find_locked(ns, mountpoint) != NULL) {
            return NULL;
        }
        vfs_dentry_ref_locked(mountpoint);
    }
    memset(mount, 0, sizeof(*mount));
    mount->used = true;
    mount->ns = ns;
    mount->mountpoint = mountpoint;
    mount->superblock = superblock;
    superblock->refcount++;
    mount_count++;
    return mount;
}

static void vfs_mount_remove_locked(struct vfs_mount *mount)
{
    struct vfs_superblock *superblock;

    if (mount == NULL || !mount->used) {
        return;
    }
    superblock = mount->superblock;
    if (mount->mountpoint != NULL) {
        vfs_dentry_put_locked(mount->mountpoint);
    }
    memset(mount, 0, sizeof(*mount));
    if (mount_count > 0) {
        mount_count--;
    }
    if (superblock != NULL && superblock->refcount > 0) {
        superblock->refcount--;
        if (superblock->refcount == 1) {
            vfs_superblock_finalize_locked(superblock);
        }
    }
}

static int vfs_component(const char **cursor, char *component, size_t size)
{
    const char *position = *cursor;
    size_t length = 0;

    while (*position == '/') {
        position++;
    }
    if (*position == '\0') {
        *cursor = position;
        return 0;
    }
    while (*position != '\0' && *position != '/') {
        if (length + 1u >= size) {
            return -UAPI_ENAMETOOLONG;
        }
        component[length++] = *position++;
    }
    component[length] = '\0';
    *cursor = position;
    return 1;
}

static struct vfs_dentry *vfs_dentry_find_locked(struct vfs_dentry *parent,
                                                 const char *name)
{
    if (parent == NULL || name == NULL) {
        return NULL;
    }
    for (struct vfs_dentry *child = parent->children; child != NULL;
         child = child->next_sibling) {
        if (!child->dead && strcmp(child->name, name) == 0) {
            return child;
        }
    }
    return NULL;
}

struct vfs_superblock *vfs_superblock_alloc_locked(
    const char *type, const struct vfs_superblock_ops *ops,
    struct block_device *device)
{
    for (uint32_t i = 0; i < VFS_MAX_SUPERBLOCKS; i++) {
        struct vfs_superblock *superblock = &superblocks[i];

        if (superblock->used) {
            continue;
        }
        memset(superblock, 0, sizeof(*superblock));
        superblock->used = true;
        superblock->ops = ops;
        superblock->device = device;
        superblock->refcount = 1;
        if (type != NULL) {
            strlcpy(superblock->type, type, sizeof(superblock->type));
        }
        return superblock;
    }
    return NULL;
}

void vfs_superblock_free_locked(struct vfs_superblock *superblock)
{
    if (superblock != NULL) {
        memset(superblock, 0, sizeof(*superblock));
    }
}

struct vfs_inode *vfs_inode_alloc_locked(
    struct vfs_superblock *superblock, uint64_t ino, uint32_t mode,
    const struct vfs_inode_ops *ops)
{
    if (superblock == NULL || ops == NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < VFS_MAX_INODES; i++) {
        struct vfs_inode *inode = &inodes[i];

        if (inode->used) {
            continue;
        }
        memset(inode, 0, sizeof(*inode));
        inode->used = true;
        inode->superblock = superblock;
        inode->ino = ino;
        inode->mode = mode;
        inode->nlink = 1;
        inode->ops = ops;
        inode->refcount = 1;
        return inode;
    }
    return NULL;
}

void vfs_inode_ref_locked(struct vfs_inode *inode)
{
    if (inode != NULL) {
        inode->refcount++;
    }
}

void vfs_inode_put_locked(struct vfs_inode *inode)
{
    if (inode == NULL || !inode->used || inode->refcount == 0) {
        return;
    }
    inode->refcount--;
    if (inode->refcount != 0) {
        return;
    }
    if (inode->ops != NULL && inode->ops->destroy != NULL) {
        inode->ops->destroy(inode);
    }
    memset(inode, 0, sizeof(*inode));
}

struct vfs_dentry *vfs_dentry_alloc_locked(struct vfs_dentry *parent,
                                           const char *name,
                                           struct vfs_inode *inode)
{
    size_t length;

    if (name == NULL || inode == NULL) {
        return NULL;
    }
    length = strlen(name);
    if (length == 0 || length > VFS_NAME_MAX) {
        return NULL;
    }
    for (uint32_t i = 0; i < VFS_MAX_DENTRIES; i++) {
        struct vfs_dentry *dentry = &dentries[i];

        if (dentry->used) {
            continue;
        }
        memset(dentry, 0, sizeof(*dentry));
        dentry->used = true;
        memcpy(dentry->name, name, length + 1u);
        dentry->parent = parent;
        dentry->inode = inode;
        vfs_inode_ref_locked(inode);
        dentry->refcount = 1;
        if (parent != NULL) {
            dentry->next_sibling = parent->children;
            parent->children = dentry;
        }
        return dentry;
    }
    return NULL;
}

void vfs_dentry_put_locked(struct vfs_dentry *dentry)
{
    if (dentry == NULL || !dentry->used || dentry->refcount == 0) {
        return;
    }
    dentry->refcount--;
    if (dentry->refcount != 0) {
        return;
    }
    while (dentry->children != NULL) {
        struct vfs_dentry *child = dentry->children;

        dentry->children = child->next_sibling;
        child->next_sibling = NULL;
        child->parent = NULL;
        vfs_dentry_put_locked(child);
    }
    if (dentry->parent != NULL) {
        struct vfs_dentry **link = &dentry->parent->children;

        while (*link != NULL && *link != dentry) {
            link = &(*link)->next_sibling;
        }
        if (*link == dentry) {
            *link = dentry->next_sibling;
        }
    }
    if (dentry->inode != NULL) {
        vfs_inode_put_locked(dentry->inode);
    }
    memset(dentry, 0, sizeof(*dentry));
}

static void vfs_dentry_detach_locked(struct vfs_dentry *dentry)
{
    if (dentry == NULL) {
        return;
    }
    if (dentry->parent != NULL) {
        struct vfs_dentry **link = &dentry->parent->children;

        while (*link != NULL && *link != dentry) {
            link = &(*link)->next_sibling;
        }
        if (*link == dentry) {
            *link = dentry->next_sibling;
        }
    }
    dentry->parent = NULL;
    dentry->next_sibling = NULL;
    dentry->dead = true;
}

bool vfs_permission_mode(uint32_t mode, uint32_t owner, uint32_t group,
                         uint32_t mask, struct vfs_cred cred)
{
    uint32_t bits;
    uint32_t needed = 0;
    bool allowed;

    if (cred.uid == 0) {
        return true;
    }
    if (cred.uid == owner) {
        bits = (mode >> 6) & 7u;
    } else if (cred.gid == group) {
        bits = (mode >> 3) & 7u;
    } else {
        bits = mode & 7u;
    }
    if ((mask & VFS_MAY_READ) != 0) {
        needed |= 4u;
    }
    if ((mask & VFS_MAY_WRITE) != 0) {
        needed |= 2u;
    }
    if ((mask & VFS_MAY_EXEC) != 0) {
        needed |= 1u;
    }
    allowed = (bits & needed) == needed;
    if (!allowed) {
        statistics.permission_denials++;
    }
    return allowed;
}

bool vfs_permission(const struct vfs_inode *inode, uint32_t mask,
                    struct vfs_cred cred)
{
    if (inode == NULL) {
        return false;
    }
    return vfs_permission_mode(inode->mode, inode->uid, inode->gid, mask,
                               cred);
}

static int vfs_lookup_child_locked(struct vfs_dentry *parent,
                                   const char *name,
                                   struct vfs_dentry **result)
{
    struct vfs_inode *inode = NULL;
    struct vfs_dentry *child;
    int status;

    if (parent == NULL || parent->inode == NULL || result == NULL) {
        return -UAPI_EINVAL;
    }
    if (!vfs_is_dir(parent->inode)) {
        return -UAPI_ENOTDIR;
    }
    child = vfs_dentry_find_locked(parent, name);
    if (child != NULL) {
        *result = child;
        return 0;
    }
    if (parent->inode->ops == NULL || parent->inode->ops->lookup == NULL) {
        return -UAPI_ENOTSUP;
    }
    status = parent->inode->ops->lookup(parent->inode, name, &inode);
    if (status != 0) {
        return status;
    }
    child = vfs_dentry_alloc_locked(parent, name, inode);
    vfs_inode_put_locked(inode);
    if (child == NULL) {
        return -UAPI_ENOMEM;
    }
    *result = child;
    return 0;
}

static int vfs_resolve_locked(struct mnt_namespace *ns,
                              struct vfs_dentry *anchor, const char *path,
                              struct vfs_cred cred, bool follow_final,
                              struct vfs_dentry **result_dentry,
                              struct vfs_inode **result_inode)
{
    char component[VFS_NAME_MAX + 1u];
    const char *cursor;
    struct vfs_dentry *current;
    struct vfs_mount *mount_root;
    uint64_t depth = 0;
    int status;

    if (result_dentry != NULL) {
        *result_dentry = NULL;
    }
    if (result_inode != NULL) {
        *result_inode = NULL;
    }
    if (ns == NULL) {
        ns = ns_current_mnt();
    }
    mount_root = vfs_mount_root_locked(ns);
    if (!vfs_initialized || mount_root == NULL ||
        mount_root->superblock == NULL ||
        mount_root->superblock->root_dentry == NULL || path == NULL) {
        return -UAPI_ENOENT;
    }
    if (path[0] != '/') {
        return -UAPI_EINVAL;
    }
    current = anchor != NULL ? anchor
                             : mount_root->superblock->root_dentry;
    cursor = path;
    status = vfs_component(&cursor, component, sizeof(component));
    if (status < 0) {
        return status;
    }
    if (status == 0) {
        current = vfs_effective_locked(ns, current);
        if (current == NULL || current->inode == NULL) {
            return -UAPI_EIO;
        }
        vfs_dentry_ref_locked(current);
        vfs_inode_ref_locked(current->inode);
        *result_dentry = current;
        *result_inode = current->inode;
        return 0;
    }

    while (status > 0) {
        current = vfs_effective_locked(ns, current);
        if (current == NULL || current->inode == NULL) {
            return -UAPI_EIO;
        }
        if (!vfs_permission(current->inode, VFS_MAY_EXEC, cred)) {
            return -UAPI_EACCES;
        }
        if (strcmp(component, ".") == 0) {
            /* Stay in the current directory. */
        } else if (strcmp(component, "..") == 0) {
            if (anchor != NULL && depth == 0) {
                /*
                 * The chroot root is the highest visible point. This also
                 * covers a mount placed directly on the root dentry, where
                 * following the mountpoint parent would otherwise escape.
                 */
                current = anchor;
            } else {
                if (current->parent != NULL) {
                    current = current->parent;
                } else if (current->inode->superblock != NULL) {
                    struct vfs_mount *mount =
                        vfs_mount_for_superblock_locked(
                            ns, current->inode->superblock);

                    if (mount != NULL && mount->mountpoint != NULL) {
                        struct vfs_dentry *mountpoint = mount->mountpoint;

                        current = mountpoint->parent != NULL
                                      ? mountpoint->parent
                                      : mountpoint;
                    }
                }
                if (depth > 0) {
                    depth--;
                }
            }
        } else {
            struct vfs_dentry *child = NULL;

            if (!vfs_is_dir(current->inode)) {
                return -UAPI_ENOTDIR;
            }
            status = vfs_lookup_child_locked(current, component, &child);
            if (status != 0) {
                return status;
            }
            current = child;
            depth++;
        }
        status = vfs_component(&cursor, component, sizeof(component));
        if (status < 0) {
            return status;
        }
        if (status == 0) {
            if (follow_final) {
                current = vfs_effective_locked(ns, current);
            }
            break;
        }
    }
    if (current == NULL || current->inode == NULL) {
        return -UAPI_EIO;
    }
    vfs_dentry_ref_locked(current);
    vfs_inode_ref_locked(current->inode);
    *result_dentry = current;
    *result_inode = current->inode;
    return 0;
}

static int vfs_resolve_parent_locked(struct mnt_namespace *ns,
                                     struct vfs_dentry *anchor,
                                     const char *path, struct vfs_cred cred,
                                     struct vfs_dentry **result,
                                     char *name, size_t name_size)
{
    char buffer[VFS_MAX_PATH];
    size_t length;
    size_t base;
    struct vfs_dentry *parent;
    struct vfs_inode *inode;
    int status;

    if (path == NULL || result == NULL || name == NULL || path[0] != '/') {
        return -UAPI_EINVAL;
    }
    length = strlen(path);
    if (length == 0 || length >= sizeof(buffer)) {
        return -UAPI_ENAMETOOLONG;
    }
    memcpy(buffer, path, length + 1u);
    while (length > 1 && buffer[length - 1u] == '/') {
        buffer[--length] = '\0';
    }
    if (strcmp(buffer, "/") == 0) {
        return -UAPI_EEXIST;
    }
    base = length;
    while (base > 0 && buffer[base - 1u] != '/') {
        base--;
    }
    if (base == 0 || base >= length) {
        return -UAPI_EINVAL;
    }
    if (length - base + 1u > name_size) {
        return -UAPI_ENAMETOOLONG;
    }
    memcpy(name, buffer + base, length - base + 1u);
    if (base == 1) {
        buffer[1] = '\0';
    } else {
        buffer[base - 1u] = '\0';
    }
    status = vfs_resolve_locked(ns, anchor, buffer, cred, true, &parent,
                                &inode);
    if (status != 0) {
        return status;
    }
    vfs_inode_put_locked(inode);
    if (!vfs_is_dir(parent->inode)) {
        vfs_dentry_put_locked(parent);
        return -UAPI_ENOTDIR;
    }
    if (!vfs_permission(parent->inode, VFS_MAY_WRITE | VFS_MAY_EXEC,
                        cred)) {
        vfs_dentry_put_locked(parent);
        return -UAPI_EACCES;
    }
    *result = parent;
    return 0;
}

static void vfs_fill_stat(const struct vfs_inode *inode,
                          struct uapi_stat *result)
{
    memset(result, 0, sizeof(*result));
    result->ino = inode->ino;
    result->size = inode->size;
    result->blocks = inode->blocks;
    result->mode = inode->mode;
    result->uid = inode->uid;
    result->gid = inode->gid;
    result->nlink = inode->nlink;
    result->type = vfs_is_dir(inode) ? UAPI_DT_DIR : UAPI_DT_FILE;
    result->atime = inode->atime;
    result->mtime = inode->mtime;
    result->ctime = inode->ctime;
}

static bool vfs_file_reserve_locked(struct vfs_file *file, uint64_t size)
{
    uint64_t capacity;

    if (file == NULL || !file->used || file->cache == NULL) {
        return false;
    }
    if (size > VFS_FILE_MAX_BYTES) {
        return false;
    }
    capacity = mm_align_up(size, KERNEL_PAGE_SIZE);
    if (capacity == 0) {
        capacity = KERNEL_PAGE_SIZE;
    }
    if (capacity > VFS_FILE_MAX_BYTES) {
        return false;
    }
    if (capacity <= file->cache->capacity) {
        return true;
    }
    return vm_file_resize(file->cache, capacity);
}

static int vfs_file_refresh_locked(struct vfs_file *file)
{
    struct vm_file *cache;
    uint64_t missing;
    long result;

    if (file == NULL || !file->used || file->inode == NULL ||
        file->cache == NULL) {
        return -UAPI_EINVAL;
    }
    cache = file->cache;
    if (file->inode->size > cache->size) {
        if (!vfs_file_reserve_locked(file, file->inode->size)) {
            return -UAPI_ENOMEM;
        }
        missing = file->inode->size - cache->size;
        result = file->inode->ops->read(file->inode, cache->size,
                                        cache->data + cache->size,
                                        (size_t)missing);
        if (result < 0) {
            return (int)result;
        }
        if ((uint64_t)result < missing) {
            memset(cache->data + cache->size + result, 0,
                   (size_t)(missing - (uint64_t)result));
        }
        cache->size = file->inode->size;
    } else if (file->inode->size < cache->size) {
        if (!vm_file_truncate(cache, file->inode->size)) {
            return -UAPI_EIO;
        }
    }
    return 0;
}

static int vfs_file_create_locked(struct vfs_dentry *dentry, uint32_t flags,
                                  struct vfs_file **result)
{
    struct vfs_file *file = NULL;
    struct vfs_inode *inode = dentry->inode;
    uint32_t access = flags & UAPI_O_ACCMODE;
    bool writable = access != UAPI_O_RDONLY;
    uint64_t capacity;

    if (inode == NULL) {
        return -UAPI_EIO;
    }
    for (uint32_t i = 0; i < VFS_MAX_FILES; i++) {
        if (!files[i].used) {
            file = &files[i];
            break;
        }
    }
    if (file == NULL) {
        return -UAPI_EMFILE;
    }
    memset(file, 0, sizeof(*file));
    file->used = true;
    file->flags = flags;
    file->refcount = 1;
    file->dentry = dentry;
    file->inode = inode;
    vfs_dentry_ref_locked(dentry);
    vfs_inode_ref_locked(inode);

    if (!vfs_is_dir(inode)) {
        capacity = inode->size > 0 ? inode->size : KERNEL_PAGE_SIZE;
        if (capacity > VFS_FILE_MAX_BYTES) {
            memset(file, 0, sizeof(*file));
            return -UAPI_ENOMEM;
        }
        file->cache = vm_file_create(dentry->name, capacity, writable);
        if (file->cache == NULL) {
            vfs_dentry_put_locked(dentry);
            vfs_inode_put_locked(inode);
            memset(file, 0, sizeof(*file));
            return -UAPI_ENOMEM;
        }
        if (inode->size > 0) {
            long read = inode->ops->read(inode, 0, file->cache->data,
                                         (size_t)inode->size);

            if (read < 0) {
                vm_file_unref(file->cache);
                vfs_dentry_put_locked(dentry);
                vfs_inode_put_locked(inode);
                memset(file, 0, sizeof(*file));
                return (int)read;
            }
            if ((uint64_t)read < inode->size) {
                memset(file->cache->data + read, 0,
                       (size_t)(inode->size - (uint64_t)read));
            }
            file->cache->size = inode->size;
        }
    }
    statistics.opens++;
    *result = file;
    return 0;
}

static int vfs_open_locked(struct mnt_namespace *ns,
                           struct vfs_dentry *anchor, const char *path,
                           uint32_t flags, uint32_t mode,
                           struct vfs_cred cred, struct vfs_file **result)
{
    struct vfs_dentry *dentry = NULL;
    struct vfs_inode *inode = NULL;
    struct vfs_file *file = NULL;
    uint32_t access = flags & UAPI_O_ACCMODE;
    uint32_t mask;
    int status;

    if (path == NULL || result == NULL) {
        return -UAPI_EINVAL;
    }
    if (access > UAPI_O_RDWR) {
        return -UAPI_EINVAL;
    }
    status = vfs_resolve_locked(ns, anchor, path, cred, true, &dentry,
                                &inode);
    if (status == -UAPI_ENOENT && (flags & UAPI_O_CREAT) != 0) {
        struct vfs_dentry *parent = NULL;
        struct vfs_inode *created = NULL;
        char name[VFS_NAME_MAX + 1u];

        status = vfs_resolve_parent_locked(ns, anchor, path, cred, &parent,
                                           name, sizeof(name));
        if (status != 0) {
            return status;
        }
        if (vfs_dentry_find_locked(parent, name) != NULL) {
            vfs_dentry_put_locked(parent);
            return -UAPI_EEXIST;
        }
        if (parent->inode->ops == NULL ||
            parent->inode->ops->create == NULL) {
            vfs_dentry_put_locked(parent);
            return -UAPI_ENOTSUP;
        }
        status = parent->inode->ops->create(parent->inode, name, mode,
                                            &created);
        if (status != 0) {
            vfs_dentry_put_locked(parent);
            return status;
        }
        dentry = vfs_dentry_alloc_locked(parent, name, created);
        vfs_inode_put_locked(created);
        vfs_dentry_put_locked(parent);
        if (dentry == NULL) {
            return -UAPI_ENOMEM;
        }
        inode = dentry->inode;
        vfs_dentry_ref_locked(dentry);
        vfs_inode_ref_locked(inode);
        statistics.creates++;
    } else if (status != 0) {
        return status;
    } else if ((flags & (UAPI_O_CREAT | UAPI_O_EXCL)) ==
               (UAPI_O_CREAT | UAPI_O_EXCL)) {
        vfs_dentry_put_locked(dentry);
        vfs_inode_put_locked(inode);
        return -UAPI_EEXIST;
    }

    if (vfs_is_dir(inode)) {
        if (access != UAPI_O_RDONLY || (flags & UAPI_O_TRUNC) != 0) {
            vfs_dentry_put_locked(dentry);
            vfs_inode_put_locked(inode);
            return -UAPI_EISDIR;
        }
    } else {
        if ((flags & UAPI_O_DIRECTORY) != 0) {
            vfs_dentry_put_locked(dentry);
            vfs_inode_put_locked(inode);
            return -UAPI_ENOTDIR;
        }
        if ((flags & UAPI_O_TRUNC) != 0) {
            if (access == UAPI_O_RDONLY) {
                vfs_dentry_put_locked(dentry);
                vfs_inode_put_locked(inode);
                return -UAPI_EACCES;
            }
            if (!vfs_permission(inode, VFS_MAY_WRITE, cred)) {
                vfs_dentry_put_locked(dentry);
                vfs_inode_put_locked(inode);
                return -UAPI_EACCES;
            }
            status = inode->ops->truncate(inode, 0);
            if (status != 0) {
                vfs_dentry_put_locked(dentry);
                vfs_inode_put_locked(inode);
                return status;
            }
            inode->size = 0;
            inode->mtime = vfs_now();
            inode->ctime = inode->mtime;
        }
    }

    if (access == UAPI_O_RDONLY) {
        mask = VFS_MAY_READ;
    } else if (access == UAPI_O_WRONLY) {
        mask = VFS_MAY_WRITE;
    } else {
        mask = VFS_MAY_READ | VFS_MAY_WRITE;
    }
    if (!vfs_permission(inode, mask, cred)) {
        vfs_dentry_put_locked(dentry);
        vfs_inode_put_locked(inode);
        return -UAPI_EACCES;
    }

    status = vfs_file_create_locked(dentry, flags, &file);
    vfs_dentry_put_locked(dentry);
    vfs_inode_put_locked(inode);
    if (status != 0) {
        return status;
    }
    *result = file;
    return 0;
}

static int vfs_mkdir_locked(struct mnt_namespace *ns,
                            struct vfs_dentry *anchor, const char *path,
                            uint32_t mode, struct vfs_cred cred)
{
    struct vfs_dentry *parent = NULL;
    struct vfs_inode *created = NULL;
    struct vfs_dentry *dentry;
    char name[VFS_NAME_MAX + 1u];
    int status;

    status = vfs_resolve_parent_locked(ns, anchor, path, cred, &parent, name,
                                       sizeof(name));
    if (status != 0) {
        return status;
    }
    if (vfs_dentry_find_locked(parent, name) != NULL) {
        vfs_dentry_put_locked(parent);
        return -UAPI_EEXIST;
    }
    if (parent->inode->ops == NULL || parent->inode->ops->mkdir == NULL) {
        vfs_dentry_put_locked(parent);
        return -UAPI_ENOTSUP;
    }
    status = parent->inode->ops->mkdir(parent->inode, name, mode, &created);
    if (status != 0) {
        vfs_dentry_put_locked(parent);
        return status;
    }
    dentry = vfs_dentry_alloc_locked(parent, name, created);
    vfs_inode_put_locked(created);
    vfs_dentry_put_locked(parent);
    if (dentry == NULL) {
        return -UAPI_ENOMEM;
    }
    statistics.mkdirs++;
    return 0;
}

static int vfs_unlink_locked(struct mnt_namespace *ns,
                             struct vfs_dentry *anchor, const char *path,
                             struct vfs_cred cred)
{
    struct vfs_dentry *parent = NULL;
    struct vfs_dentry *dentry = NULL;
    char name[VFS_NAME_MAX + 1u];
    int status;

    status = vfs_resolve_parent_locked(ns, anchor, path, cred, &parent, name,
                                       sizeof(name));
    if (status != 0) {
        return status;
    }
    status = vfs_lookup_child_locked(parent, name, &dentry);
    if (status != 0) {
        vfs_dentry_put_locked(parent);
        return status;
    }
    if (vfs_mount_find_locked(ns, dentry) != NULL) {
        vfs_dentry_put_locked(parent);
        return -UAPI_EBUSY;
    }
    if (vfs_is_dir(dentry->inode)) {
        vfs_dentry_put_locked(parent);
        return -UAPI_EISDIR;
    }
    status = parent->inode->ops->unlink(parent->inode, name);
    if (status == 0) {
        vfs_dentry_detach_locked(dentry);
        vfs_dentry_put_locked(dentry);
        statistics.unlinks++;
    }
    vfs_dentry_put_locked(parent);
    return status;
}

static int vfs_rmdir_locked(struct mnt_namespace *ns,
                            struct vfs_dentry *anchor, const char *path,
                            struct vfs_cred cred)
{
    struct vfs_dentry *parent = NULL;
    struct vfs_dentry *dentry = NULL;
    char name[VFS_NAME_MAX + 1u];
    int status;

    status = vfs_resolve_parent_locked(ns, anchor, path, cred, &parent, name,
                                       sizeof(name));
    if (status != 0) {
        return status;
    }
    status = vfs_lookup_child_locked(parent, name, &dentry);
    if (status != 0) {
        vfs_dentry_put_locked(parent);
        return status;
    }
    if (vfs_mount_find_locked(ns, dentry) != NULL) {
        vfs_dentry_put_locked(parent);
        return -UAPI_EBUSY;
    }
    if (!vfs_is_dir(dentry->inode)) {
        vfs_dentry_put_locked(parent);
        return -UAPI_ENOTDIR;
    }
    status = parent->inode->ops->rmdir(parent->inode, name);
    if (status == 0) {
        vfs_dentry_detach_locked(dentry);
        vfs_dentry_put_locked(dentry);
        statistics.unlinks++;
    }
    vfs_dentry_put_locked(parent);
    return status;
}

static int vfs_rename_locked(struct mnt_namespace *ns,
                             struct vfs_dentry *anchor,
                             const char *old_path,
                             const char *new_path, struct vfs_cred cred)
{
    struct vfs_dentry *old_parent = NULL;
    struct vfs_dentry *new_parent = NULL;
    struct vfs_dentry *dentry = NULL;
    char old_name[VFS_NAME_MAX + 1u];
    char new_name[VFS_NAME_MAX + 1u];
    int status;

    if (old_path == NULL || new_path == NULL) {
        return -UAPI_EINVAL;
    }
    status = vfs_resolve_parent_locked(ns, anchor, old_path, cred,
                                       &old_parent, old_name,
                                       sizeof(old_name));
    if (status != 0) {
        return status;
    }
    status = vfs_resolve_parent_locked(ns, anchor, new_path, cred,
                                       &new_parent, new_name,
                                       sizeof(new_name));
    if (status != 0) {
        vfs_dentry_put_locked(old_parent);
        return status;
    }
    if (old_parent->inode->superblock != new_parent->inode->superblock) {
        vfs_dentry_put_locked(old_parent);
        vfs_dentry_put_locked(new_parent);
        return -UAPI_EXDEV;
    }
    if (old_parent == new_parent && strcmp(old_name, new_name) == 0) {
        vfs_dentry_put_locked(old_parent);
        vfs_dentry_put_locked(new_parent);
        return 0;
    }
    status = vfs_lookup_child_locked(old_parent, old_name, &dentry);
    if (status != 0) {
        vfs_dentry_put_locked(old_parent);
        vfs_dentry_put_locked(new_parent);
        return status;
    }
    if (vfs_mount_find_locked(ns, dentry) != NULL) {
        vfs_dentry_put_locked(old_parent);
        vfs_dentry_put_locked(new_parent);
        return -UAPI_EBUSY;
    }
    if (vfs_dentry_find_locked(new_parent, new_name) != NULL) {
        vfs_dentry_put_locked(old_parent);
        vfs_dentry_put_locked(new_parent);
        return -UAPI_EEXIST;
    }
    status = old_parent->inode->ops->rename(old_parent->inode, old_name,
                                            new_parent->inode, new_name);
    if (status == 0) {
        vfs_dentry_detach_locked(dentry);
        memcpy(dentry->name, new_name, strlen(new_name) + 1u);
        dentry->parent = new_parent;
        dentry->dead = false;
        dentry->next_sibling = new_parent->children;
        new_parent->children = dentry;
        statistics.renames++;
    }
    vfs_dentry_put_locked(old_parent);
    vfs_dentry_put_locked(new_parent);
    return status;
}

static int vfs_truncate_locked(struct mnt_namespace *ns,
                               struct vfs_dentry *anchor, const char *path,
                               uint64_t size, struct vfs_cred cred)
{
    struct vfs_dentry *dentry = NULL;
    struct vfs_inode *inode = NULL;
    int status;

    status = vfs_resolve_locked(ns, anchor, path, cred, true, &dentry,
                                &inode);
    if (status != 0) {
        return status;
    }
    if (vfs_is_dir(inode)) {
        vfs_dentry_put_locked(dentry);
        vfs_inode_put_locked(inode);
        return -UAPI_EISDIR;
    }
    if (!vfs_permission(inode, VFS_MAY_WRITE, cred)) {
        vfs_dentry_put_locked(dentry);
        vfs_inode_put_locked(inode);
        return -UAPI_EACCES;
    }
    status = inode->ops->truncate(inode, size);
    if (status == 0) {
        inode->size = size;
        inode->mtime = vfs_now();
        inode->ctime = inode->mtime;
        for (uint32_t i = 0; i < VFS_MAX_FILES; i++) {
            struct vfs_file *file = &files[i];

            if (!file->used || file->inode != inode ||
                file->cache == NULL) {
                continue;
            }
            if (size > file->cache->capacity) {
                (void)vfs_file_reserve_locked(file, size);
            }
            (void)vm_file_truncate(file->cache, size);
        }
    }
    vfs_dentry_put_locked(dentry);
    vfs_inode_put_locked(inode);
    return status;
}

static int vfs_stat_locked(struct mnt_namespace *ns,
                           struct vfs_dentry *anchor, const char *path,
                           struct uapi_stat *result, struct vfs_cred cred)
{
    struct vfs_dentry *dentry = NULL;
    struct vfs_inode *inode = NULL;
    int status;

    if (result == NULL) {
        return -UAPI_EINVAL;
    }
    status = vfs_resolve_locked(ns, anchor, path, cred, true, &dentry,
                                &inode);
    if (status != 0) {
        return status;
    }
    vfs_fill_stat(inode, result);
    vfs_dentry_put_locked(dentry);
    vfs_inode_put_locked(inode);
    statistics.stats++;
    return 0;
}

static int vfs_chmod_locked(struct mnt_namespace *ns,
                            struct vfs_dentry *anchor, const char *path,
                            uint32_t mode, struct vfs_cred cred)
{
    struct vfs_dentry *dentry = NULL;
    struct vfs_inode *inode = NULL;
    int status;

    status = vfs_resolve_locked(ns, anchor, path, cred, true, &dentry,
                                &inode);
    if (status != 0) {
        return status;
    }
    if (cred.uid != 0 && cred.uid != inode->uid) {
        vfs_dentry_put_locked(dentry);
        vfs_inode_put_locked(inode);
        return -UAPI_EPERM;
    }
    inode->mode = (inode->mode & UAPI_S_IFMT) | (mode & 07777u);
    inode->ctime = vfs_now();
    if (inode->ops != NULL && inode->ops->setattr != NULL) {
        status = inode->ops->setattr(inode);
    }
    if (status == 0) {
        statistics.chmods++;
    }
    vfs_dentry_put_locked(dentry);
    vfs_inode_put_locked(inode);
    return status;
}

static int vfs_fsync_locked(struct vfs_file *file)
{
    struct vfs_inode *inode;

    if (file == NULL || !file->used || file->inode == NULL) {
        return -UAPI_EINVAL;
    }
    inode = file->inode;
    if (file->cache != NULL && file->cache->writable) {
        if (!vm_file_writeback(file->cache)) {
            return -UAPI_EIO;
        }
        if (file->cache->size > 0) {
            long written = inode->ops->write(inode, 0, file->cache->data,
                                             (size_t)file->cache->size);

            if (written < 0) {
                return (int)written;
            }
        }
        if (inode->size != file->cache->size) {
            int status = inode->ops->truncate(inode, file->cache->size);

            if (status != 0) {
                return status;
            }
            inode->size = file->cache->size;
        }
    }
    if (inode->ops != NULL && inode->ops->sync != NULL) {
        int status = inode->ops->sync(inode);

        if (status != 0) {
            return status;
        }
    }
    statistics.syncs++;
    return 0;
}

static void vfs_file_put_locked(struct vfs_file *file)
{
    if (file == NULL || !file->used || file->refcount == 0) {
        return;
    }
    file->refcount--;
    if (file->refcount != 0) {
        return;
    }
    if (file->cache != NULL) {
        if (file->cache->writable) {
            (void)vfs_fsync_locked(file);
        }
        vm_file_unref(file->cache);
    }
    if (file->dentry != NULL) {
        vfs_dentry_put_locked(file->dentry);
    }
    if (file->inode != NULL) {
        vfs_inode_put_locked(file->inode);
    }
    memset(file, 0, sizeof(*file));
    statistics.closes++;
}

static int vfs_read_locked(struct vfs_file *file, uint64_t offset,
                           void *buffer, size_t length)
{
    int status;

    if (file == NULL || !file->used || file->inode == NULL) {
        return -UAPI_EINVAL;
    }
    if (vfs_is_dir(file->inode)) {
        return -UAPI_EISDIR;
    }
    if ((file->flags & UAPI_O_ACCMODE) == UAPI_O_WRONLY) {
        return -UAPI_EBADF;
    }
    status = vfs_file_refresh_locked(file);
    if (status != 0) {
        return status;
    }
    long result = vm_file_read(file->cache, offset, buffer, length);

    if (result > 0) {
        statistics.reads++;
    }
    return (int)result;
}

static int vfs_write_locked(struct vfs_file *file, uint64_t offset,
                            const void *buffer, size_t length)
{
    struct vfs_inode *inode;
    long written;
    long persisted;

    if (file == NULL || !file->used || file->inode == NULL) {
        return -UAPI_EINVAL;
    }
    inode = file->inode;
    if (vfs_is_dir(inode)) {
        return -UAPI_EISDIR;
    }
    if ((file->flags & UAPI_O_ACCMODE) == UAPI_O_RDONLY) {
        return -UAPI_EBADF;
    }
    if (length == 0) {
        return 0;
    }
    if ((file->flags & UAPI_O_APPEND) != 0) {
        offset = inode->size;
    }
    if (offset > VFS_FILE_MAX_BYTES ||
        length > VFS_FILE_MAX_BYTES - offset) {
        return -UAPI_ENOSPC;
    }
    if (offset > file->cache->size) {
        if (!vfs_file_reserve_locked(file, offset) ||
            !vm_file_truncate(file->cache, offset)) {
            return -UAPI_ENOSPC;
        }
    }
    if (!vfs_file_reserve_locked(file, offset + length)) {
        return -UAPI_ENOSPC;
    }
    written = vm_file_write(file->cache, offset, buffer, length);
    if (written <= 0) {
        return written < 0 ? (int)written : -UAPI_EIO;
    }
    if (offset + (uint64_t)written > inode->size) {
        inode->size = offset + (uint64_t)written;
    }
    inode->mtime = vfs_now();
    inode->ctime = inode->mtime;
    persisted = inode->ops->write(inode, offset, buffer, (size_t)written);
    if (persisted < 0) {
        return (int)persisted;
    }
    statistics.writes++;
    return (int)written;
}

static int vfs_getdents_locked(struct vfs_file *file, void *buffer,
                               size_t length)
{
    struct uapi_dirent *entries = buffer;
    size_t capacity;
    size_t count = 0;

    if (file == NULL || !file->used || file->inode == NULL ||
        buffer == NULL) {
        return -UAPI_EINVAL;
    }
    if (!vfs_is_dir(file->inode)) {
        return -UAPI_ENOTDIR;
    }
    capacity = length / sizeof(struct uapi_dirent);
    if (capacity == 0) {
        return -UAPI_EINVAL;
    }
    while (count < capacity) {
        char name[VFS_NAME_MAX + 1u];
        uint64_t ino = 0;
        uint32_t type = 0;
        int result = file->inode->ops->readdir(file->inode, file->dir_index,
                                               name, sizeof(name), &ino,
                                               &type);

        if (result < 0) {
            return result;
        }
        if (result == 0) {
            break;
        }
        size_t name_length = strlen(name);
        if (name_length >= UAPI_NAME_MAX) {
            return -UAPI_ENAMETOOLONG;
        }
        memset(&entries[count], 0, sizeof(entries[count]));
        entries[count].ino = ino;
        entries[count].type = type;
        entries[count].name_len = (uint32_t)name_length;
        memcpy(entries[count].name, name, name_length + 1u);
        file->dir_index++;
        count++;
    }
    statistics.getdents++;
    return (int)(count * sizeof(struct uapi_dirent));
}

static int vfs_make_parents_locked(struct mnt_namespace *ns,
                                   struct vfs_dentry *anchor,
                                   const char *path, struct vfs_cred cred)
{
    char buffer[VFS_MAX_PATH];
    size_t length;

    if (path == NULL || path[0] != '/') {
        return -UAPI_EINVAL;
    }
    length = strlen(path);
    if (length >= sizeof(buffer)) {
        return -UAPI_ENAMETOOLONG;
    }
    memcpy(buffer, path, length + 1u);
    for (size_t i = 1; i < length; i++) {
        if (buffer[i] != '/') {
            continue;
        }
        buffer[i] = '\0';
        int status = vfs_mkdir_locked(ns, anchor, buffer, 0755u, cred);

        buffer[i] = '/';
        if (status != 0 && status != -UAPI_EEXIST) {
            return status;
        }
    }
    return 0;
}

static int vfs_create_file_locked(struct mnt_namespace *ns,
                                  struct vfs_dentry *anchor, const char *path,
                                  uint32_t mode, struct vfs_cred cred,
                                  struct vfs_inode **result)
{
    struct vfs_dentry *parent = NULL;
    struct vfs_dentry *dentry;
    struct vfs_inode *inode = NULL;
    char name[VFS_NAME_MAX + 1u];
    int status;

    status = vfs_make_parents_locked(ns, anchor, path, cred);
    if (status != 0) {
        return status;
    }
    status = vfs_resolve_parent_locked(ns, anchor, path, cred, &parent, name,
                                       sizeof(name));
    if (status != 0) {
        return status;
    }
    dentry = vfs_dentry_find_locked(parent, name);
    if (dentry != NULL) {
        if (!vfs_is_file(dentry->inode)) {
            vfs_dentry_put_locked(parent);
            return -UAPI_EISDIR;
        }
        if (dentry->inode->size != 0) {
            status = dentry->inode->ops->truncate(dentry->inode, 0);
            if (status != 0) {
                vfs_dentry_put_locked(parent);
                return status;
            }
            dentry->inode->size = 0;
        }
        vfs_inode_ref_locked(dentry->inode);
        if (result != NULL) {
            *result = dentry->inode;
        } else {
            vfs_inode_put_locked(dentry->inode);
        }
        vfs_dentry_put_locked(parent);
        return 0;
    }
    if (parent->inode->ops == NULL || parent->inode->ops->create == NULL) {
        vfs_dentry_put_locked(parent);
        return -UAPI_ENOTSUP;
    }
    status = parent->inode->ops->create(parent->inode, name, mode, &inode);
    if (status != 0) {
        vfs_dentry_put_locked(parent);
        return status;
    }
    dentry = vfs_dentry_alloc_locked(parent, name, inode);
    if (dentry == NULL) {
        vfs_inode_put_locked(inode);
        vfs_dentry_put_locked(parent);
        return -UAPI_ENOMEM;
    }
    if (result != NULL) {
        vfs_inode_ref_locked(inode);
        *result = inode;
    }
    vfs_inode_put_locked(inode);
    vfs_dentry_put_locked(parent);
    return 0;
}

/*
 * Cpio archives are user-supplied for container roots. Strip-relative names
 * are accepted, but a ".." component is never legitimate and must not become
 * a traversal attempt.
 */
static bool vfs_archive_path_safe(const char *path)
{
    const char *cursor = path;

    while (*cursor != '\0') {
        const char *start;
        size_t length;

        while (*cursor == '/') {
            cursor++;
        }
        if (*cursor == '\0') {
            break;
        }
        start = cursor;
        while (*cursor != '\0' && *cursor != '/') {
            cursor++;
        }
        length = (size_t)(cursor - start);
        if (length == 2u && start[0] == '.' && start[1] == '.') {
            return false;
        }
    }
    return true;
}

static int vfs_unpack_cpio_locked(struct mnt_namespace *ns, const void *data,
                                  size_t size)
{
    const uint8_t *bytes = data;
    size_t offset = 0;
    bool trailer = false;
    int result = 0;

    if (ns == NULL || data == NULL || size < 110u) {
        return -UAPI_EINVAL;
    }
    while (offset + 110u <= size) {
        const uint8_t *header = bytes + offset;
        char magic[7];
        char name[VFS_MAX_PATH];
        uint32_t mode;
        uint32_t filesize;
        uint32_t namesize;
        size_t name_offset;
        size_t data_offset;
        size_t next_offset;
        size_t name_length;

        memcpy(magic, header, 6);
        magic[6] = '\0';
        if (strcmp(magic, "070701") != 0 && strcmp(magic, "070702") != 0) {
            result = -UAPI_EINVAL;
            break;
        }
        mode = (uint32_t)vfs_hex((const char *)header + 14, 8);
        filesize = (uint32_t)vfs_hex((const char *)header + 54, 8);
        namesize = (uint32_t)vfs_hex((const char *)header + 94, 8);
        name_offset = offset + 110u;
        if (namesize == 0 || namesize > size - name_offset ||
            namesize >= sizeof(name)) {
            result = -UAPI_EINVAL;
            break;
        }
        memcpy(name, bytes + name_offset, namesize);
        for (size_t i = 0; i + 1u < namesize; i++) {
            if (name[i] == '\0') {
                result = -UAPI_EINVAL;
                break;
            }
        }
        if (result != 0) {
            break;
        }
        name[namesize - 1u] = '\0';
        data_offset = (name_offset + namesize + 3u) & ~(size_t)3u;
        if (data_offset > size || filesize > size - data_offset) {
            result = -UAPI_EINVAL;
            break;
        }
        next_offset = (data_offset + filesize + 3u) & ~(size_t)3u;
        if (next_offset <= offset || next_offset > size) {
            result = -UAPI_EINVAL;
            break;
        }
        if (strcmp(name, "TRAILER!!!") == 0) {
            trailer = true;
            break;
        }
        while (name[0] == '.' && name[1] == '/') {
            memmove(name, name + 2, strlen(name + 2) + 1u);
        }
        while (name[0] == '/') {
            memmove(name, name + 1, strlen(name + 1) + 1u);
        }
        if (name[0] == '\0' || strcmp(name, ".") == 0) {
            offset = next_offset;
            continue;
        }
        if (!vfs_archive_path_safe(name)) {
            result = -UAPI_EINVAL;
            break;
        }
        name_length = strlen(name);
        char full_path[VFS_MAX_PATH];
        if (name_length + 2u > sizeof(full_path)) {
            result = -UAPI_ENAMETOOLONG;
            break;
        }
        full_path[0] = '/';
        memcpy(full_path + 1, name, name_length + 1u);
        if ((mode & UAPI_S_IFMT) == UAPI_S_IFDIR) {
            int status = vfs_mkdir_locked(ns, NULL, full_path,
                                          mode & 07777u, vfs_root_cred);

            if (status != 0 && status != -UAPI_EEXIST) {
                result = status;
                break;
            }
        } else if ((mode & UAPI_S_IFMT) == UAPI_S_IFREG) {
            struct vfs_inode *inode = NULL;
            int status = vfs_create_file_locked(ns, NULL, full_path,
                                                mode & 07777u,
                                                vfs_root_cred, &inode);

            if (status != 0) {
                result = status;
                break;
            }
            if (filesize > 0) {
                long written;

                if (inode->ops == NULL || inode->ops->write == NULL) {
                    vfs_inode_put_locked(inode);
                    result = -UAPI_EINVAL;
                    break;
                }
                written = inode->ops->write(inode, 0, bytes + data_offset,
                                            filesize);
                if (written != (long)filesize) {
                    vfs_inode_put_locked(inode);
                    result = written < 0 ? (int)written : -UAPI_EIO;
                    break;
                }
                inode->size = filesize;
            }
            vfs_inode_put_locked(inode);
        } else {
            /* Symlinks, devices, fifos, and sockets are not supported. */
            result = -UAPI_EINVAL;
            break;
        }
        offset = next_offset;
    }
    if (result == 0 && !trailer) {
        result = -UAPI_EINVAL;
    }
    return result;
}

bool vfs_init(void)
{
    if (vfs_initialized) {
        return true;
    }
    memset(inodes, 0, sizeof(inodes));
    memset(dentries, 0, sizeof(dentries));
    memset(files, 0, sizeof(files));
    memset(superblocks, 0, sizeof(superblocks));
    memset(mounts, 0, sizeof(mounts));
    memset(&statistics, 0, sizeof(statistics));
    spinlock_init(&vfs_lock);
    mount_count = 0;
    vfs_booted = false;
    vfs_initialized = true;
    return true;
}

static bool vfs_mount_root_tmpfs_for_ns_locked(struct mnt_namespace *ns,
                                               const char *type)
{
    struct vfs_superblock *superblock;
    struct vfs_dentry *root;

    if (ns == NULL || type == NULL ||
        vfs_mount_root_locked(ns) != NULL) {
        return false;
    }
    superblock = tmpfs_mount(type);
    if (superblock == NULL || superblock->root == NULL) {
        return false;
    }
    root = vfs_dentry_alloc_locked(NULL, "/", superblock->root);
    if (root == NULL) {
        vfs_inode_put_locked(superblock->root);
        superblock->root = NULL;
        tmpfs_unmount(superblock);
        vfs_superblock_free_locked(superblock);
        return false;
    }
    superblock->root_dentry = root;
    if (vfs_mount_alloc_locked(ns, NULL, superblock) == NULL) {
        superblock->root_dentry = NULL;
        vfs_dentry_put_locked(root);
        vfs_inode_put_locked(superblock->root);
        superblock->root = NULL;
        tmpfs_unmount(superblock);
        vfs_superblock_free_locked(superblock);
        return false;
    }
    statistics.mounts++;
    return true;
}

static bool vfs_mount_root_tmpfs_locked(void)
{
    struct mnt_namespace *ns = ns_current_mnt();

    if (vfs_mount_root_locked(ns) != NULL) {
        return true;
    }
    return vfs_mount_root_tmpfs_for_ns_locked(ns, "root");
}

bool vfs_mount_ns_root_tmpfs(struct mnt_namespace *ns, const char *type)
{
    uint64_t flags;
    bool result;

    if (!vfs_init() || ns == NULL || type == NULL) {
        return false;
    }
    flags = vfs_lock_irqsave();
    result = vfs_mount_root_tmpfs_for_ns_locked(ns, type);
    vfs_unlock_irqrestore(flags);
    return result;
}

bool vfs_mount_root_tmpfs(void)
{
    uint64_t flags;
    bool result;

    if (!vfs_init()) {
        return false;
    }
    flags = vfs_lock_irqsave();
    result = vfs_mount_root_tmpfs_locked();
    vfs_unlock_irqrestore(flags);
    return result;
}

bool vfs_boot_init(void)
{
    const struct kernel_module *initramfs;
    bool result = true;

    if (vfs_booted) {
        return true;
    }
    if (!vfs_init()) {
        return false;
    }
    uint64_t flags = vfs_lock_irqsave();

    if (!vfs_mount_root_tmpfs_locked()) {
        result = false;
    }
    vfs_unlock_irqrestore(flags);
    if (!result) {
        return false;
    }
    initramfs = module_get(VFS_INITRAMFS_MODULE);
    if (initramfs != NULL && initramfs->data != NULL && initramfs->size > 0) {
        if (!vfs_unpack_initramfs(initramfs->data, initramfs->size)) {
            pr_warn("vfs: initramfs unpack failed");
            result = false;
        }
    }
    if (result) {
        vfs_booted = true;
    }
    return result;
}

bool vfs_ready(void)
{
    return vfs_booted;
}

static bool vfs_mount_tmpfs_anchored_locked(const char *path,
                                            struct mnt_namespace *ns,
                                            struct vfs_dentry *anchor)
{
    struct vfs_superblock *superblock;
    int status;

    superblock = tmpfs_mount("tmpfs");
    if (superblock == NULL) {
        return false;
    }
    status = vfs_mount_superblock_in_ns_locked(superblock, path, ns, anchor);
    if (status != 0) {
        vfs_inode_put_locked(superblock->root);
        superblock->root = NULL;
        tmpfs_unmount(superblock);
        vfs_superblock_free_locked(superblock);
    }
    return status == 0;
}

bool vfs_mount_tmpfs_in_ns(const char *path, struct mnt_namespace *ns)
{
    uint64_t flags;
    bool result;

    if (!vfs_init() || path == NULL) {
        return false;
    }
    flags = vfs_lock_irqsave();
    result = vfs_mount_tmpfs_anchored_locked(path, ns, NULL);
    vfs_unlock_irqrestore(flags);
    return result;
}

bool vfs_mount_tmpfs(const char *path)
{
    return vfs_mount_tmpfs_in_ns(path, ns_current_mnt());
}

bool vfs_mount_kfs(const char *path, struct block_device *device)
{
    uint64_t flags;
    bool result;

    if (!vfs_init() || path == NULL || device == NULL) {
        return false;
    }
    flags = vfs_lock_irqsave();
    result = vfs_mount_kfs_anchored_locked(path, device, ns_current_mnt(),
                                           NULL);
    vfs_unlock_irqrestore(flags);
    return result;
}

static int vfs_mount_superblock_in_ns_locked(
    struct vfs_superblock *superblock, const char *path,
    struct mnt_namespace *ns, struct vfs_dentry *anchor)
{
    struct vfs_dentry *mountpoint = NULL;
    struct vfs_inode *inode = NULL;
    bool created_root = false;
    int status;

    if (superblock == NULL || superblock->root == NULL || path == NULL) {
        return -UAPI_EINVAL;
    }
    if (ns == NULL) {
        ns = ns_current_mnt();
    }
    if (ns == NULL || strcmp(path, "/") == 0) {
        return -UAPI_EBUSY;
    }
    status = vfs_resolve_locked(ns, anchor, path, vfs_root_cred, false,
                                &mountpoint, &inode);
    if (status != 0) {
        return status;
    }
    vfs_inode_put_locked(inode);
    if (!vfs_is_dir(mountpoint->inode)) {
        vfs_dentry_put_locked(mountpoint);
        return -UAPI_ENOTDIR;
    }
    if (vfs_mount_find_locked(ns, mountpoint) != NULL) {
        vfs_dentry_put_locked(mountpoint);
        return -UAPI_EBUSY;
    }
    if (superblock->root_dentry == NULL) {
        struct vfs_dentry *root =
            vfs_dentry_alloc_locked(NULL, "/", superblock->root);

        if (root == NULL) {
            vfs_dentry_put_locked(mountpoint);
            return -UAPI_ENOMEM;
        }
        superblock->root_dentry = root;
        created_root = true;
    }
    if (vfs_mount_alloc_locked(ns, mountpoint, superblock) == NULL) {
        if (created_root) {
            struct vfs_dentry *root = superblock->root_dentry;

            superblock->root_dentry = NULL;
            vfs_dentry_put_locked(root);
        }
        vfs_dentry_put_locked(mountpoint);
        return -UAPI_ENOSPC;
    }
    statistics.mounts++;
    vfs_dentry_put_locked(mountpoint);
    return 0;
}

int vfs_mount_superblock_locked(struct vfs_superblock *superblock,
                                const char *path)
{
    return vfs_mount_superblock_in_ns_locked(superblock, path,
                                             ns_current_mnt(), NULL);
}

static bool vfs_mount_kfs_anchored_locked(const char *path,
                                          struct block_device *device,
                                          struct mnt_namespace *ns,
                                          struct vfs_dentry *anchor)
{
    struct vfs_superblock *superblock = NULL;
    int status;

    if (path == NULL || device == NULL) {
        return false;
    }
    if (!kfs_is_formatted_locked(device) ||
        !kfs_mount_locked(device, &superblock)) {
        return false;
    }
    status = vfs_mount_superblock_in_ns_locked(superblock, path, ns, anchor);
    if (status != 0) {
        vfs_inode_put_locked(superblock->root);
        superblock->root = NULL;
        if (superblock->ops != NULL && superblock->ops->unmount != NULL) {
            superblock->ops->unmount(superblock);
        }
        vfs_superblock_free_locked(superblock);
    }
    return status == 0;
}

static bool vfs_umount_in_ns_locked(struct mnt_namespace *ns,
                                    const char *path, bool force,
                                    struct vfs_dentry *anchor)
{
    struct vfs_dentry *mountpoint = NULL;
    struct vfs_inode *inode = NULL;
    struct vfs_mount *mount;
    struct vfs_superblock *superblock;
    int status;

    (void)force;
    if (ns == NULL) {
        ns = ns_current_mnt();
    }
    if (path == NULL || ns == NULL) {
        return false;
    }
    status = vfs_resolve_locked(ns, anchor, path, vfs_root_cred, false,
                                &mountpoint, &inode);
    if (status != 0) {
        return false;
    }
    vfs_inode_put_locked(inode);
    mount = vfs_mount_find_locked(ns, mountpoint);
    if (mount == NULL || mount->mountpoint == NULL) {
        vfs_dentry_put_locked(mountpoint);
        return false;
    }
    superblock = mount->superblock;
    for (uint32_t i = 0; i < VFS_MAX_FILES; i++) {
        if (files[i].used && files[i].inode != NULL &&
            files[i].inode->superblock == superblock) {
            vfs_dentry_put_locked(mountpoint);
            return false;
        }
    }
    statistics.umounts++;
    vfs_mount_remove_locked(mount);
    vfs_dentry_put_locked(mountpoint);
    return true;
}

bool vfs_umount(const char *path, bool force)
{
    uint64_t flags;
    bool result;

    if (!vfs_initialized || path == NULL) {
        return false;
    }
    flags = vfs_lock_irqsave();
    result = vfs_umount_in_ns_locked(ns_current_mnt(), path, force, NULL);
    vfs_unlock_irqrestore(flags);
    return result;
}

bool vfs_umount_in_ns(const char *path, bool force, struct mnt_namespace *ns)
{
    uint64_t flags;
    bool result;

    if (!vfs_initialized || path == NULL) {
        return false;
    }
    flags = vfs_lock_irqsave();
    result = vfs_umount_in_ns_locked(ns, path, force, NULL);
    vfs_unlock_irqrestore(flags);
    return result;
}

bool vfs_mount_ns_clone(struct mnt_namespace *destination,
                        struct mnt_namespace *source)
{
    uint64_t flags;
    uint32_t created = 0;

    if (!vfs_initialized || destination == NULL || source == NULL ||
        destination == source) {
        return false;
    }
    flags = vfs_lock_irqsave();
    if (vfs_mount_root_locked(destination) != NULL) {
        vfs_unlock_irqrestore(flags);
        return false;
    }
    for (uint32_t i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (!mounts[i].used || mounts[i].ns != source) {
            continue;
        }
        if (vfs_mount_alloc_locked(destination, mounts[i].mountpoint,
                                   mounts[i].superblock) == NULL) {
            for (uint32_t j = 0; j < VFS_MAX_MOUNTS; j++) {
                if (mounts[j].used && mounts[j].ns == destination) {
                    vfs_mount_remove_locked(&mounts[j]);
                }
            }
            vfs_unlock_irqrestore(flags);
            return false;
        }
        created++;
    }
    vfs_unlock_irqrestore(flags);
    return created != 0;
}

void vfs_mount_ns_release(struct mnt_namespace *ns)
{
    uint64_t flags;

    if (!vfs_initialized || ns == NULL) {
        return;
    }
    flags = vfs_lock_irqsave();
    for (uint32_t i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (mounts[i].used && mounts[i].ns == ns) {
            vfs_mount_remove_locked(&mounts[i]);
        }
    }
    vfs_unlock_irqrestore(flags);
}

uint32_t vfs_mount_count(void)
{
    return mount_count;
}

int vfs_unpack_cpio_in_ns(struct mnt_namespace *ns, const void *data,
                          size_t size)
{
    uint64_t flags;
    int result;

    if (!vfs_initialized || ns == NULL) {
        return -UAPI_EINVAL;
    }
    flags = vfs_lock_irqsave();
    result = vfs_unpack_cpio_locked(ns, data, size);
    vfs_unlock_irqrestore(flags);
    return result;
}

bool vfs_unpack_initramfs(const void *data, size_t size)
{
    return vfs_unpack_cpio_in_ns(ns_current_mnt(), data, size) == 0;
}

int vfs_open(const char *path, uint32_t flags, uint32_t mode,
             struct vfs_cred cred, struct vfs_file **result)
{
    uint64_t lock_flags;
    int status;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    lock_flags = vfs_lock_irqsave();
    status = vfs_open_locked(ns_current_mnt(), NULL, path, flags, mode, cred,
                             result);
    vfs_unlock_irqrestore(lock_flags);
    return status;
}

int vfs_open_in_ns(const char *path, uint32_t flags, uint32_t mode,
                   struct vfs_cred cred, struct mnt_namespace *ns,
                   struct vfs_file **result)
{
    uint64_t lock_flags;
    int status;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    lock_flags = vfs_lock_irqsave();
    status = vfs_open_locked(ns != NULL ? ns : ns_current_mnt(), NULL, path,
                             flags, mode, cred, result);
    vfs_unlock_irqrestore(lock_flags);
    return status;
}

void vfs_file_ref(struct vfs_file *file)
{
    uint64_t flags;

    if (file == NULL) {
        return;
    }
    flags = vfs_lock_irqsave();
    if (file->used && file->refcount != 0) {
        file->refcount++;
    }
    vfs_unlock_irqrestore(flags);
}

void vfs_file_put(struct vfs_file *file)
{
    uint64_t flags;

    if (file == NULL) {
        return;
    }
    flags = vfs_lock_irqsave();
    vfs_file_put_locked(file);
    vfs_unlock_irqrestore(flags);
}

long vfs_read(struct vfs_file *file, uint64_t offset, void *buffer,
              size_t length)
{
    uint64_t flags;
    long result;

    if (file == NULL) {
        return -UAPI_EINVAL;
    }
    flags = vfs_lock_irqsave();
    result = vfs_read_locked(file, offset, buffer, length);
    vfs_unlock_irqrestore(flags);
    return result;
}

long vfs_write(struct vfs_file *file, uint64_t offset, const void *buffer,
               size_t length)
{
    uint64_t flags;
    long result;

    if (file == NULL) {
        return -UAPI_EINVAL;
    }
    flags = vfs_lock_irqsave();
    result = vfs_write_locked(file, offset, buffer, length);
    vfs_unlock_irqrestore(flags);
    return result;
}

uint64_t vfs_file_size(struct vfs_file *file)
{
    return file != NULL && file->used && file->inode != NULL
               ? file->inode->size
               : 0;
}

uint64_t vfs_file_capacity(struct vfs_file *file)
{
    return file != NULL && file->used && file->cache != NULL
               ? file->cache->capacity
               : 0;
}

struct vm_file *vfs_file_cache(struct vfs_file *file)
{
    return file != NULL && file->used ? file->cache : NULL;
}

bool vfs_file_reserve(struct vfs_file *file, uint64_t size)
{
    uint64_t flags;
    bool result;

    if (file == NULL) {
        return false;
    }
    flags = vfs_lock_irqsave();
    result = vfs_file_reserve_locked(file, size);
    vfs_unlock_irqrestore(flags);
    return result;
}

int vfs_file_truncate(struct vfs_file *file, uint64_t size)
{
    uint64_t flags;
    int result;

    if (file == NULL) {
        return -UAPI_EINVAL;
    }
    flags = vfs_lock_irqsave();
    if (!file->used || file->inode == NULL || vfs_is_dir(file->inode)) {
        result = -UAPI_EISDIR;
    } else if ((file->flags & UAPI_O_ACCMODE) == UAPI_O_RDONLY) {
        result = -UAPI_EBADF;
    } else if (size > VFS_FILE_MAX_BYTES) {
        result = -UAPI_ENOSPC;
    } else {
        if (size > file->cache->capacity &&
            !vfs_file_reserve_locked(file, size)) {
            result = -UAPI_ENOSPC;
        } else if (!vm_file_truncate(file->cache, size)) {
            result = -UAPI_EIO;
        } else {
            result = file->inode->ops->truncate(file->inode, size);
            if (result == 0) {
                file->inode->size = size;
                file->inode->mtime = vfs_now();
                file->inode->ctime = file->inode->mtime;
            }
        }
    }
    vfs_unlock_irqrestore(flags);
    return result;
}

int vfs_fsync(struct vfs_file *file)
{
    uint64_t flags;
    int result;

    if (file == NULL) {
        return -UAPI_EINVAL;
    }
    flags = vfs_lock_irqsave();
    result = vfs_fsync_locked(file);
    vfs_unlock_irqrestore(flags);
    return result;
}

int vfs_getdents(struct vfs_file *file, void *buffer, size_t length)
{
    uint64_t flags;
    int result;

    if (file == NULL) {
        return -UAPI_EINVAL;
    }
    flags = vfs_lock_irqsave();
    result = vfs_getdents_locked(file, buffer, length);
    vfs_unlock_irqrestore(flags);
    return result;
}

int vfs_mkdir(const char *path, uint32_t mode, struct vfs_cred cred)
{
    uint64_t flags;
    int result;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    flags = vfs_lock_irqsave();
    result = vfs_mkdir_locked(ns_current_mnt(), NULL, path, mode, cred);
    vfs_unlock_irqrestore(flags);
    return result;
}

int vfs_rmdir(const char *path, struct vfs_cred cred)
{
    uint64_t flags;
    int result;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    flags = vfs_lock_irqsave();
    result = vfs_rmdir_locked(ns_current_mnt(), NULL, path, cred);
    vfs_unlock_irqrestore(flags);
    return result;
}

int vfs_unlink(const char *path, struct vfs_cred cred)
{
    uint64_t flags;
    int result;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    flags = vfs_lock_irqsave();
    result = vfs_unlink_locked(ns_current_mnt(), NULL, path, cred);
    vfs_unlock_irqrestore(flags);
    return result;
}

int vfs_rename(const char *old_path, const char *new_path,
               struct vfs_cred cred)
{
    uint64_t flags;
    int result;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    flags = vfs_lock_irqsave();
    result = vfs_rename_locked(ns_current_mnt(), NULL, old_path, new_path,
                               cred);
    vfs_unlock_irqrestore(flags);
    return result;
}

int vfs_truncate(const char *path, uint64_t size, struct vfs_cred cred)
{
    uint64_t flags;
    int result;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    flags = vfs_lock_irqsave();
    result = vfs_truncate_locked(ns_current_mnt(), NULL, path, size, cred);
    vfs_unlock_irqrestore(flags);
    return result;
}

int vfs_stat(const char *path, struct uapi_stat *result,
             struct vfs_cred cred)
{
    uint64_t flags;
    int status;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    flags = vfs_lock_irqsave();
    status = vfs_stat_locked(ns_current_mnt(), NULL, path, result, cred);
    vfs_unlock_irqrestore(flags);
    return status;
}

int vfs_stat_in_ns(const char *path, struct uapi_stat *result,
                   struct vfs_cred cred, struct mnt_namespace *ns)
{
    uint64_t flags;
    int status;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    flags = vfs_lock_irqsave();
    status = vfs_stat_locked(ns != NULL ? ns : ns_current_mnt(), NULL, path,
                             result, cred);
    vfs_unlock_irqrestore(flags);
    return status;
}

int vfs_fstat(struct vfs_file *file, struct uapi_stat *result)
{
    uint64_t flags;
    int status = 0;

    if (file == NULL || result == NULL) {
        return -UAPI_EINVAL;
    }
    flags = vfs_lock_irqsave();
    if (!file->used || file->inode == NULL) {
        status = -UAPI_EBADF;
    } else {
        vfs_fill_stat(file->inode, result);
        statistics.stats++;
    }
    vfs_unlock_irqrestore(flags);
    return status;
}

int vfs_chmod(const char *path, uint32_t mode, struct vfs_cred cred)
{
    uint64_t flags;
    int result;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    flags = vfs_lock_irqsave();
    result = vfs_chmod_locked(ns_current_mnt(), NULL, path, mode, cred);
    vfs_unlock_irqrestore(flags);
    return result;
}

const struct vfs_stats *vfs_get_stats(void)
{
    return &statistics;
}

static struct mnt_namespace *vfs_root_namespace(const struct vfs_root *root)
{
    if (root != NULL && root->ns != NULL) {
        return root->ns;
    }
    return ns_current_mnt();
}

static struct vfs_dentry *vfs_root_anchor(const struct vfs_root *root)
{
    return root != NULL ? root->dentry : NULL;
}

int vfs_open_at(const char *path, uint32_t flags, uint32_t mode,
                struct vfs_cred cred, const struct vfs_root *root,
                struct vfs_file **result)
{
    uint64_t lock_flags;
    int status;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    lock_flags = vfs_lock_irqsave();
    status = vfs_open_locked(vfs_root_namespace(root), vfs_root_anchor(root),
                             path, flags, mode, cred, result);
    vfs_unlock_irqrestore(lock_flags);
    return status;
}

int vfs_mkdir_at(const char *path, uint32_t mode, struct vfs_cred cred,
                 const struct vfs_root *root)
{
    uint64_t flags;
    int result;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    flags = vfs_lock_irqsave();
    result = vfs_mkdir_locked(vfs_root_namespace(root),
                              vfs_root_anchor(root), path, mode, cred);
    vfs_unlock_irqrestore(flags);
    return result;
}

int vfs_rmdir_at(const char *path, struct vfs_cred cred,
                 const struct vfs_root *root)
{
    uint64_t flags;
    int result;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    flags = vfs_lock_irqsave();
    result = vfs_rmdir_locked(vfs_root_namespace(root),
                              vfs_root_anchor(root), path, cred);
    vfs_unlock_irqrestore(flags);
    return result;
}

int vfs_unlink_at(const char *path, struct vfs_cred cred,
                  const struct vfs_root *root)
{
    uint64_t flags;
    int result;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    flags = vfs_lock_irqsave();
    result = vfs_unlink_locked(vfs_root_namespace(root),
                               vfs_root_anchor(root), path, cred);
    vfs_unlock_irqrestore(flags);
    return result;
}

int vfs_rename_at(const char *old_path, const char *new_path,
                  struct vfs_cred cred, const struct vfs_root *root)
{
    uint64_t flags;
    int result;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    flags = vfs_lock_irqsave();
    result = vfs_rename_locked(vfs_root_namespace(root),
                               vfs_root_anchor(root), old_path, new_path,
                               cred);
    vfs_unlock_irqrestore(flags);
    return result;
}

int vfs_truncate_at(const char *path, uint64_t size, struct vfs_cred cred,
                    const struct vfs_root *root)
{
    uint64_t flags;
    int result;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    flags = vfs_lock_irqsave();
    result = vfs_truncate_locked(vfs_root_namespace(root),
                                 vfs_root_anchor(root), path, size, cred);
    vfs_unlock_irqrestore(flags);
    return result;
}

int vfs_stat_at(const char *path, struct uapi_stat *result,
                struct vfs_cred cred, const struct vfs_root *root)
{
    uint64_t flags;
    int status;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    flags = vfs_lock_irqsave();
    status = vfs_stat_locked(vfs_root_namespace(root),
                             vfs_root_anchor(root), path, result, cred);
    vfs_unlock_irqrestore(flags);
    return status;
}

int vfs_chmod_at(const char *path, uint32_t mode, struct vfs_cred cred,
                 const struct vfs_root *root)
{
    uint64_t flags;
    int result;

    if (!vfs_initialized) {
        return -UAPI_ENOENT;
    }
    flags = vfs_lock_irqsave();
    result = vfs_chmod_locked(vfs_root_namespace(root),
                              vfs_root_anchor(root), path, mode, cred);
    vfs_unlock_irqrestore(flags);
    return result;
}

bool vfs_mount_tmpfs_at(const char *path, const struct vfs_root *root)
{
    uint64_t flags;
    bool result;

    if (!vfs_init() || path == NULL) {
        return false;
    }
    flags = vfs_lock_irqsave();
    result = vfs_mount_tmpfs_anchored_locked(path, vfs_root_namespace(root),
                                             vfs_root_anchor(root));
    vfs_unlock_irqrestore(flags);
    return result;
}

bool vfs_mount_kfs_at(const char *path, struct block_device *device,
                      const struct vfs_root *root)
{
    uint64_t flags;
    bool result;

    if (!vfs_init() || path == NULL || device == NULL) {
        return false;
    }
    flags = vfs_lock_irqsave();
    result = vfs_mount_kfs_anchored_locked(path, device,
                                           vfs_root_namespace(root),
                                           vfs_root_anchor(root));
    vfs_unlock_irqrestore(flags);
    return result;
}

bool vfs_umount_at(const char *path, bool force, const struct vfs_root *root)
{
    uint64_t flags;
    bool result;

    if (!vfs_initialized || path == NULL) {
        return false;
    }
    flags = vfs_lock_irqsave();
    result = vfs_umount_in_ns_locked(vfs_root_namespace(root), path, force,
                                     vfs_root_anchor(root));
    vfs_unlock_irqrestore(flags);
    return result;
}

int vfs_chroot_at(const char *path, struct vfs_cred cred,
                  const struct vfs_root *base, struct vfs_dentry **result)
{
    struct mnt_namespace *ns;
    struct vfs_dentry *dentry = NULL;
    struct vfs_inode *inode = NULL;
    uint64_t flags;
    int status;

    if (!vfs_initialized || path == NULL || result == NULL) {
        return -UAPI_EINVAL;
    }
    *result = NULL;
    ns = vfs_root_namespace(base);
    if (ns == NULL) {
        return -UAPI_ENOENT;
    }
    flags = vfs_lock_irqsave();
    status = vfs_resolve_locked(ns, vfs_root_anchor(base), path, cred, true,
                                &dentry, &inode);
    if (status != 0) {
        vfs_unlock_irqrestore(flags);
        return status;
    }
    if (!vfs_is_dir(inode)) {
        vfs_dentry_put_locked(dentry);
        vfs_inode_put_locked(inode);
        status = -UAPI_ENOTDIR;
    } else {
        /*
         * The dentry pins its inode; the extra inode reference returned by
         * path resolution is no longer needed.
         */
        vfs_inode_put_locked(inode);
        *result = dentry;
    }
    vfs_unlock_irqrestore(flags);
    return status;
}

void vfs_dentry_ref(struct vfs_dentry *dentry)
{
    uint64_t flags;

    if (dentry == NULL) {
        return;
    }
    flags = vfs_lock_irqsave();
    vfs_dentry_ref_locked(dentry);
    vfs_unlock_irqrestore(flags);
}

void vfs_dentry_put(struct vfs_dentry *dentry)
{
    uint64_t flags;

    if (dentry == NULL) {
        return;
    }
    flags = vfs_lock_irqsave();
    vfs_dentry_put_locked(dentry);
    vfs_unlock_irqrestore(flags);
}

void vfs_report(void)
{
    uint32_t used_inodes = 0;
    uint32_t used_dentries = 0;
    uint32_t used_files = 0;
    uint32_t used_superblocks = 0;

    for (uint32_t i = 0; i < VFS_MAX_INODES; i++) {
        used_inodes += inodes[i].used ? 1u : 0u;
    }
    for (uint32_t i = 0; i < VFS_MAX_DENTRIES; i++) {
        used_dentries += dentries[i].used ? 1u : 0u;
    }
    for (uint32_t i = 0; i < VFS_MAX_FILES; i++) {
        used_files += files[i].used ? 1u : 0u;
    }
    for (uint32_t i = 0; i < VFS_MAX_SUPERBLOCKS; i++) {
        used_superblocks += superblocks[i].used ? 1u : 0u;
    }
    pr_info("vfs: ready=%u mounts=%u inodes=%u dentries=%u files=%u superblocks=%u",
            vfs_booted ? 1u : 0u, mount_count, used_inodes, used_dentries,
            used_files, used_superblocks);
    pr_info("vfs: lookups=%llu opens=%llu reads=%llu writes=%llu syncs=%llu mounts=%llu umounts=%llu denials=%llu",
            (unsigned long long)statistics.lookups,
            (unsigned long long)statistics.opens,
            (unsigned long long)statistics.reads,
            (unsigned long long)statistics.writes,
            (unsigned long long)statistics.syncs,
            (unsigned long long)statistics.mounts,
            (unsigned long long)statistics.umounts,
            (unsigned long long)statistics.permission_denials);
}
