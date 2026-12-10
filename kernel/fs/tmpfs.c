#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/heap.h>
#include <kernel/log.h>
#include <kernel/string.h>
#include <kernel/timer.h>
#include <kernel/tmpfs.h>
#include <kernel/vfs.h>

#define TMPFS_MAX_MOUNTS 8u
#define TMPFS_MAX_NODES  256u
#define TMPFS_DIRENT_SIZE 64u
#define TMPFS_DIRENT_NAME 56u
#define TMPFS_CHUNK 4096u

struct tmpfs_dirent {
    uint32_t ino;
    uint8_t type;
    uint8_t name_len;
    uint16_t reserved;
    char name[TMPFS_DIRENT_NAME];
};

struct tmpfs_node {
    bool used;
    struct vfs_inode *vfs;
    uint8_t *data;
    uint64_t capacity;
    uint32_t mode;
    uint32_t uid;
    uint32_t gid;
    uint32_t nlink;
    uint64_t size;
    uint64_t blocks;
    uint64_t atime;
    uint64_t mtime;
    uint64_t ctime;
};

struct tmpfs_mount {
    bool used;
    struct vfs_superblock *superblock;
    uint64_t next_ino;
    struct tmpfs_node nodes[TMPFS_MAX_NODES];
};

static struct tmpfs_mount mounts[TMPFS_MAX_MOUNTS];
static const struct vfs_inode_ops tmpfs_inode_ops;

static uint64_t tmpfs_now(void)
{
    return clock_monotonic_ns() / 1000000000ull;
}

static struct tmpfs_mount *tmpfs_mount_from_superblock(
    struct vfs_superblock *superblock)
{
    if (superblock == NULL) {
        return NULL;
    }
    return (struct tmpfs_mount *)superblock->private_data;
}

static struct tmpfs_node *tmpfs_node_from_inode(struct vfs_inode *inode)
{
    if (inode == NULL) {
        return NULL;
    }
    return (struct tmpfs_node *)inode->private_data;
}

static struct tmpfs_node *tmpfs_node_alloc(struct tmpfs_mount *mount)
{
    if (mount == NULL) {
        return NULL;
    }
    for (uint32_t i = 1; i < TMPFS_MAX_NODES; i++) {
        struct tmpfs_node *node = &mount->nodes[i];

        if (!node->used) {
            memset(node, 0, sizeof(*node));
            node->used = true;
            node->mode = UAPI_S_IFREG | 0644u;
            node->nlink = 1;
            mount->next_ino = (uint64_t)i + 1u;
            return node;
        }
    }
    return NULL;
}

static uint32_t tmpfs_node_ino(struct tmpfs_mount *mount,
                               struct tmpfs_node *node)
{
    if (mount == NULL || node == NULL) {
        return 0;
    }
    return (uint32_t)(node - &mount->nodes[0]);
}

static struct vfs_inode *tmpfs_iget(struct tmpfs_mount *mount, uint32_t ino)
{
    struct tmpfs_node *node;
    struct vfs_inode *inode;

    if (mount == NULL || ino == 0 || ino >= TMPFS_MAX_NODES) {
        return NULL;
    }
    node = &mount->nodes[ino];
    if (!node->used) {
        return NULL;
    }
    if (node->vfs != NULL) {
        vfs_inode_ref_locked(node->vfs);
        return node->vfs;
    }

    inode = vfs_inode_alloc_locked(mount->superblock, ino, node->mode,
                                   &tmpfs_inode_ops);
    if (inode == NULL) {
        return NULL;
    }
    inode->uid = node->uid;
    inode->gid = node->gid;
    inode->nlink = node->nlink;
    inode->size = node->size;
    inode->blocks = node->blocks;
    inode->atime = node->atime;
    inode->mtime = node->mtime;
    inode->ctime = node->ctime;
    inode->private_data = node;
    node->vfs = inode;
    return inode;
}

static struct tmpfs_dirent *tmpfs_dirent_at(struct tmpfs_node *node,
                                            uint32_t index)
{
    if (node == NULL || node->data == NULL ||
        (uint64_t)(index + 1u) * TMPFS_DIRENT_SIZE > node->size) {
        return NULL;
    }
    return (struct tmpfs_dirent *)(node->data +
                                   (uint64_t)index * TMPFS_DIRENT_SIZE);
}

static int tmpfs_grow(struct tmpfs_node *node, uint64_t size)
{
    uint64_t capacity;
    uint8_t *data;

    if (node == NULL) {
        return -UAPI_EINVAL;
    }
    if (size <= node->capacity) {
        return 0;
    }
    capacity = (size + TMPFS_CHUNK - 1u) & ~(TMPFS_CHUNK - 1u);
    if (capacity < size) {
        return -UAPI_ENOMEM;
    }
    data = heap_zalloc((size_t)capacity);
    if (data == NULL) {
        return -UAPI_ENOMEM;
    }
    if (node->data != NULL) {
        memcpy(data, node->data, (size_t)node->size);
        heap_free(node->data);
    }
    node->data = data;
    node->capacity = capacity;
    return 0;
}

static int tmpfs_dir_find(struct tmpfs_node *node, const char *name,
                          uint32_t *ino, uint32_t *type)
{
    uint32_t count;

    if (node == NULL || name == NULL) {
        return -UAPI_EINVAL;
    }
    count = (uint32_t)(node->size / TMPFS_DIRENT_SIZE);
    for (uint32_t i = 0; i < count; i++) {
        struct tmpfs_dirent *entry = tmpfs_dirent_at(node, i);

        if (entry == NULL || entry->ino == 0 || entry->name_len == 0 ||
            entry->name_len >= TMPFS_DIRENT_NAME) {
            continue;
        }
        if (strcmp(entry->name, name) == 0) {
            if (ino != NULL) {
                *ino = entry->ino;
            }
            if (type != NULL) {
                *type = entry->type;
            }
            return 0;
        }
    }
    return -UAPI_ENOENT;
}

static int tmpfs_dir_add(struct tmpfs_node *node, const char *name,
                         uint32_t ino, uint32_t type)
{
    uint32_t count;
    uint32_t slot = UINT32_MAX;
    struct tmpfs_dirent *entry;
    int result;
    size_t length;

    if (node == NULL || name == NULL) {
        return -UAPI_EINVAL;
    }
    length = strlen(name);
    if (length == 0 || length >= TMPFS_DIRENT_NAME) {
        return -UAPI_ENAMETOOLONG;
    }
    count = (uint32_t)(node->size / TMPFS_DIRENT_SIZE);
    for (uint32_t i = 0; i < count; i++) {
        entry = tmpfs_dirent_at(node, i);
        if (entry != NULL && entry->ino == 0) {
            slot = i;
            break;
        }
    }
    if (slot == UINT32_MAX) {
        slot = count;
        result = tmpfs_grow(node, ((uint64_t)count + 1u) *
                                      TMPFS_DIRENT_SIZE);
        if (result != 0) {
            return result;
        }
        node->size = ((uint64_t)count + 1u) * TMPFS_DIRENT_SIZE;
    }

    entry = tmpfs_dirent_at(node, slot);
    if (entry == NULL) {
        return -UAPI_EIO;
    }
    memset(entry, 0, sizeof(*entry));
    entry->ino = ino;
    entry->type = (uint8_t)type;
    entry->name_len = (uint8_t)length;
    memcpy(entry->name, name, length + 1u);
    return 0;
}

static int tmpfs_dir_remove(struct tmpfs_node *node, const char *name,
                            uint32_t *removed_ino, uint32_t *removed_type)
{
    uint32_t count;

    if (node == NULL || name == NULL) {
        return -UAPI_EINVAL;
    }
    count = (uint32_t)(node->size / TMPFS_DIRENT_SIZE);
    for (uint32_t i = 0; i < count; i++) {
        struct tmpfs_dirent *entry = tmpfs_dirent_at(node, i);

        if (entry == NULL || entry->ino == 0 || entry->name_len == 0) {
            continue;
        }
        if (strcmp(entry->name, name) == 0) {
            if (removed_ino != NULL) {
                *removed_ino = entry->ino;
            }
            if (removed_type != NULL) {
                *removed_type = entry->type;
            }
            entry->ino = 0;
            entry->name_len = 0;
            entry->name[0] = '\0';
            return 0;
        }
    }
    return -UAPI_ENOENT;
}

static int tmpfs_lookup(struct vfs_inode *directory, const char *name,
                        struct vfs_inode **result)
{
    struct tmpfs_node *node = tmpfs_node_from_inode(directory);
    struct tmpfs_mount *mount;
    uint32_t ino;
    uint32_t type;

    if (node == NULL || result == NULL || !vfs_is_dir(directory)) {
        return -UAPI_ENOTDIR;
    }
    if (tmpfs_dir_find(node, name, &ino, &type) != 0) {
        return -UAPI_ENOENT;
    }
    mount = tmpfs_mount_from_superblock(directory->superblock);
    *result = tmpfs_iget(mount, ino);
    if (*result == NULL) {
        return -UAPI_EIO;
    }
    return 0;
}

static int tmpfs_create(struct vfs_inode *directory, const char *name,
                        uint32_t mode, struct vfs_inode **result)
{
    struct tmpfs_node *parent = tmpfs_node_from_inode(directory);
    struct tmpfs_mount *mount;
    struct tmpfs_node *node;
    struct vfs_inode *inode;
    uint32_t ino;
    int status;

    if (parent == NULL || result == NULL || !vfs_is_dir(directory)) {
        return -UAPI_ENOTDIR;
    }
    if (tmpfs_dir_find(parent, name, NULL, NULL) == 0) {
        return -UAPI_EEXIST;
    }
    mount = tmpfs_mount_from_superblock(directory->superblock);
    node = tmpfs_node_alloc(mount);
    if (node == NULL) {
        return -UAPI_ENOSPC;
    }
    ino = tmpfs_node_ino(mount, node);
    node->mode = UAPI_S_IFREG | (mode & 07777u);
    node->nlink = 1;
    node->atime = tmpfs_now();
    node->mtime = node->atime;
    node->ctime = node->atime;

    status = tmpfs_dir_add(parent, name, ino, UAPI_DT_FILE);
    if (status != 0) {
        node->used = false;
        return status;
    }
    parent->mtime = tmpfs_now();
    directory->mtime = parent->mtime;

    inode = tmpfs_iget(mount, ino);
    if (inode == NULL) {
        (void)tmpfs_dir_remove(parent, name, NULL, NULL);
        node->used = false;
        return -UAPI_EIO;
    }
    *result = inode;
    return 0;
}

static int tmpfs_mkdir(struct vfs_inode *directory, const char *name,
                       uint32_t mode, struct vfs_inode **result)
{
    struct tmpfs_node *parent = tmpfs_node_from_inode(directory);
    struct tmpfs_mount *mount;
    struct tmpfs_node *node;
    struct vfs_inode *inode;
    uint32_t ino;
    uint32_t parent_ino;
    int status;

    if (parent == NULL || result == NULL || !vfs_is_dir(directory)) {
        return -UAPI_ENOTDIR;
    }
    if (tmpfs_dir_find(parent, name, NULL, NULL) == 0) {
        return -UAPI_EEXIST;
    }
    mount = tmpfs_mount_from_superblock(directory->superblock);
    node = tmpfs_node_alloc(mount);
    if (node == NULL) {
        return -UAPI_ENOSPC;
    }
    ino = tmpfs_node_ino(mount, node);
    parent_ino = tmpfs_node_ino(mount, parent);
    node->mode = UAPI_S_IFDIR | (mode & 07777u);
    node->nlink = 2;
    node->atime = tmpfs_now();
    node->mtime = node->atime;
    node->ctime = node->atime;

    status = tmpfs_dir_add(node, ".", ino, UAPI_DT_DIR);
    if (status == 0) {
        status = tmpfs_dir_add(node, "..", parent_ino, UAPI_DT_DIR);
    }
    if (status == 0) {
        status = tmpfs_dir_add(parent, name, ino, UAPI_DT_DIR);
    }
    if (status != 0) {
        node->used = false;
        if (node->data != NULL) {
            heap_free(node->data);
            node->data = NULL;
            node->capacity = 0;
            node->size = 0;
        }
        return status;
    }
    parent->nlink++;
    parent->mtime = tmpfs_now();
    directory->nlink = parent->nlink;
    directory->mtime = parent->mtime;

    inode = tmpfs_iget(mount, ino);
    if (inode == NULL) {
        return -UAPI_EIO;
    }
    *result = inode;
    return 0;
}

static int tmpfs_unlink(struct vfs_inode *directory, const char *name)
{
    struct tmpfs_node *parent = tmpfs_node_from_inode(directory);
    struct tmpfs_mount *mount;
    struct tmpfs_node *node;
    uint32_t ino;
    uint32_t type;
    int status;

    if (parent == NULL || !vfs_is_dir(directory)) {
        return -UAPI_ENOTDIR;
    }
    status = tmpfs_dir_remove(parent, name, &ino, &type);
    if (status != 0) {
        return status;
    }
    if (type == UAPI_DT_DIR) {
        (void)tmpfs_dir_add(parent, name, ino, type);
        return -UAPI_EISDIR;
    }
    mount = tmpfs_mount_from_superblock(directory->superblock);
    if (mount == NULL || ino == 0 || ino >= TMPFS_MAX_NODES) {
        return -UAPI_EIO;
    }
    node = &mount->nodes[ino];
    if (node->nlink != 0) {
        node->nlink--;
    }
    node->ctime = tmpfs_now();
    parent->mtime = node->ctime;
    directory->mtime = parent->mtime;
    return 0;
}

static int tmpfs_rmdir(struct vfs_inode *directory, const char *name)
{
    struct tmpfs_node *parent = tmpfs_node_from_inode(directory);
    struct tmpfs_mount *mount;
    struct tmpfs_node *node;
    uint32_t ino;
    uint32_t type;
    uint32_t count;
    int status;

    if (parent == NULL || !vfs_is_dir(directory)) {
        return -UAPI_ENOTDIR;
    }
    status = tmpfs_dir_remove(parent, name, &ino, &type);
    if (status != 0) {
        return status;
    }
    if (type != UAPI_DT_DIR) {
        (void)tmpfs_dir_add(parent, name, ino, type);
        return -UAPI_ENOTDIR;
    }
    mount = tmpfs_mount_from_superblock(directory->superblock);
    if (mount == NULL || ino == 0 || ino >= TMPFS_MAX_NODES) {
        return -UAPI_EIO;
    }
    node = &mount->nodes[ino];
    count = (uint32_t)(node->size / TMPFS_DIRENT_SIZE);
    for (uint32_t i = 0; i < count; i++) {
        struct tmpfs_dirent *entry = tmpfs_dirent_at(node, i);

        if (entry != NULL && entry->ino != 0 &&
            strcmp(entry->name, ".") != 0 && strcmp(entry->name, "..") != 0) {
            (void)tmpfs_dir_add(parent, name, ino, type);
            return -UAPI_ENOTEMPTY;
        }
    }
    node->nlink = 0;
    node->ctime = tmpfs_now();
    if (parent->nlink > 2) {
        parent->nlink--;
    }
    parent->mtime = node->ctime;
    directory->nlink = parent->nlink;
    directory->mtime = parent->mtime;
    return 0;
}

static int tmpfs_rename(struct vfs_inode *old_directory, const char *old_name,
                        struct vfs_inode *new_directory, const char *new_name)
{
    struct tmpfs_node *old_parent = tmpfs_node_from_inode(old_directory);
    struct tmpfs_node *new_parent = tmpfs_node_from_inode(new_directory);
    struct tmpfs_mount *mount;
    struct tmpfs_node *node;
    uint32_t ino;
    uint32_t type;
    uint32_t old_parent_ino;
    uint32_t new_parent_ino;
    int status;

    if (old_parent == NULL || new_parent == NULL ||
        !vfs_is_dir(old_directory) || !vfs_is_dir(new_directory)) {
        return -UAPI_ENOTDIR;
    }
    if (tmpfs_dir_find(new_parent, new_name, NULL, NULL) == 0) {
        return -UAPI_EEXIST;
    }
    status = tmpfs_dir_remove(old_parent, old_name, &ino, &type);
    if (status != 0) {
        return status;
    }
    status = tmpfs_dir_add(new_parent, new_name, ino, type);
    if (status != 0) {
        (void)tmpfs_dir_add(old_parent, old_name, ino, type);
        return status;
    }

    mount = tmpfs_mount_from_superblock(old_directory->superblock);
    if (mount == NULL || ino == 0 || ino >= TMPFS_MAX_NODES) {
        return -UAPI_EIO;
    }
    node = &mount->nodes[ino];
    old_parent_ino = tmpfs_node_ino(mount, old_parent);
    new_parent_ino = tmpfs_node_ino(mount, new_parent);
    if (type == UAPI_DT_DIR && old_parent != new_parent) {
        (void)tmpfs_dir_remove(node, "..", NULL, NULL);
        (void)tmpfs_dir_add(node, "..", new_parent_ino, UAPI_DT_DIR);
        if (old_parent->nlink > 2) {
            old_parent->nlink--;
        }
        new_parent->nlink++;
        old_directory->nlink = old_parent->nlink;
        new_directory->nlink = new_parent->nlink;
        (void)old_parent_ino;
    }
    old_parent->mtime = tmpfs_now();
    new_parent->mtime = old_parent->mtime;
    old_directory->mtime = old_parent->mtime;
    new_directory->mtime = new_parent->mtime;
    return 0;
}

static long tmpfs_read(struct vfs_inode *inode, uint64_t offset, void *buffer,
                       size_t length)
{
    struct tmpfs_node *node = tmpfs_node_from_inode(inode);

    if (node == NULL || buffer == NULL || vfs_is_dir(inode)) {
        return -UAPI_EISDIR;
    }
    if (offset >= node->size) {
        return 0;
    }
    if (length > node->size - offset) {
        length = (size_t)(node->size - offset);
    }
    memcpy(buffer, node->data + offset, length);
    return (long)length;
}

static long tmpfs_write(struct vfs_inode *inode, uint64_t offset,
                        const void *buffer, size_t length)
{
    struct tmpfs_node *node = tmpfs_node_from_inode(inode);
    uint64_t end;
    int status;

    if (node == NULL || buffer == NULL || vfs_is_dir(inode)) {
        return -UAPI_EISDIR;
    }
    if (length == 0) {
        return 0;
    }
    if (offset > UINT64_MAX - length) {
        return -UAPI_EINVAL;
    }
    end = offset + length;
    status = tmpfs_grow(node, end);
    if (status != 0) {
        return status;
    }
    if (offset > node->size) {
        memset(node->data + node->size, 0, (size_t)(offset - node->size));
    }
    memcpy(node->data + offset, buffer, length);
    if (end > node->size) {
        node->size = end;
        inode->size = end;
    }
    node->mtime = tmpfs_now();
    node->ctime = node->mtime;
    inode->mtime = node->mtime;
    inode->ctime = node->ctime;
    return (long)length;
}

static int tmpfs_truncate(struct vfs_inode *inode, uint64_t size)
{
    struct tmpfs_node *node = tmpfs_node_from_inode(inode);
    int status;

    if (node == NULL || vfs_is_dir(inode)) {
        return -UAPI_EISDIR;
    }
    if (size > node->size) {
        status = tmpfs_grow(node, size);
        if (status != 0) {
            return status;
        }
        memset(node->data + node->size, 0, (size_t)(size - node->size));
    } else if (size < node->size) {
        memset(node->data + size, 0, (size_t)(node->size - size));
    }
    node->size = size;
    node->mtime = tmpfs_now();
    node->ctime = node->mtime;
    inode->size = size;
    inode->mtime = node->mtime;
    inode->ctime = node->ctime;
    return 0;
}

static int tmpfs_readdir(struct vfs_inode *directory, uint32_t index,
                         char *name, size_t name_size, uint64_t *ino,
                         uint32_t *type)
{
    struct tmpfs_node *node = tmpfs_node_from_inode(directory);
    uint32_t count;
    uint32_t seen = 0;

    if (node == NULL || name == NULL || ino == NULL || type == NULL ||
        !vfs_is_dir(directory)) {
        return -UAPI_ENOTDIR;
    }
    count = (uint32_t)(node->size / TMPFS_DIRENT_SIZE);
    for (uint32_t i = 0; i < count; i++) {
        struct tmpfs_dirent *entry = tmpfs_dirent_at(node, i);

        if (entry == NULL || entry->ino == 0 || entry->name_len == 0) {
            continue;
        }
        if (seen == index) {
            if ((size_t)entry->name_len + 1u > name_size) {
                return -UAPI_ENAMETOOLONG;
            }
            memcpy(name, entry->name, (size_t)entry->name_len + 1u);
            *ino = entry->ino;
            *type = entry->type;
            return 1;
        }
        seen++;
    }
    return 0;
}

static int tmpfs_setattr(struct vfs_inode *inode)
{
    struct tmpfs_node *node = tmpfs_node_from_inode(inode);

    if (node == NULL) {
        return -UAPI_EIO;
    }
    node->mode = inode->mode;
    node->uid = inode->uid;
    node->gid = inode->gid;
    node->nlink = inode->nlink;
    node->size = inode->size;
    node->blocks = inode->blocks;
    node->atime = inode->atime;
    node->mtime = inode->mtime;
    node->ctime = inode->ctime;
    return 0;
}

static int tmpfs_sync(struct vfs_inode *inode)
{
    (void)inode;
    return 0;
}

static void tmpfs_destroy(struct vfs_inode *inode)
{
    struct tmpfs_node *node = tmpfs_node_from_inode(inode);

    if (node == NULL) {
        return;
    }
    /*
     * A tmpfs node outlives its VFS inode while a directory entry still
     * links it. Overlay copy-up uses raw inode operations and drops its
     * temporary references immediately; the node (and its data) must
     * remain valid for the later path-based lookups. The next iget
     * recreates a VFS inode from the node.
     */
    node->vfs = NULL;
    if (node->nlink != 0) {
        return;
    }
    if (node->data != NULL) {
        heap_free(node->data);
    }
    memset(node, 0, sizeof(*node));
}

static const struct vfs_inode_ops tmpfs_inode_ops = {
    .lookup = tmpfs_lookup,
    .create = tmpfs_create,
    .mkdir = tmpfs_mkdir,
    .unlink = tmpfs_unlink,
    .rmdir = tmpfs_rmdir,
    .rename = tmpfs_rename,
    .read = tmpfs_read,
    .write = tmpfs_write,
    .truncate = tmpfs_truncate,
    .readdir = tmpfs_readdir,
    .setattr = tmpfs_setattr,
    .sync = tmpfs_sync,
    .destroy = tmpfs_destroy,
};

static int tmpfs_superblock_sync(struct vfs_superblock *superblock)
{
    (void)superblock;
    return 0;
}

static void tmpfs_superblock_unmount(struct vfs_superblock *superblock)
{
    struct tmpfs_mount *mount = tmpfs_mount_from_superblock(superblock);

    if (mount == NULL) {
        return;
    }
    for (uint32_t i = 0; i < TMPFS_MAX_NODES; i++) {
        if (mount->nodes[i].data != NULL) {
            heap_free(mount->nodes[i].data);
        }
    }
    memset(mount, 0, sizeof(*mount));
}

static const struct vfs_superblock_ops tmpfs_superblock_ops = {
    .sync = tmpfs_superblock_sync,
    .unmount = tmpfs_superblock_unmount,
};

struct vfs_superblock *tmpfs_mount(const char *name)
{
    struct tmpfs_mount *mount = NULL;
    struct vfs_superblock *superblock;
    struct vfs_inode *root;
    struct tmpfs_node *node;

    (void)name;
    for (uint32_t i = 0; i < TMPFS_MAX_MOUNTS; i++) {
        if (!mounts[i].used) {
            mount = &mounts[i];
            break;
        }
    }
    if (mount == NULL) {
        return NULL;
    }
    memset(mount, 0, sizeof(*mount));
    mount->used = true;
    mount->next_ino = 2;

    superblock = vfs_superblock_alloc_locked("tmpfs", &tmpfs_superblock_ops,
                                             NULL);
    if (superblock == NULL) {
        mount->used = false;
        return NULL;
    }
    mount->superblock = superblock;
    superblock->private_data = mount;

    node = &mount->nodes[1];
    node->used = true;
    node->mode = UAPI_S_IFDIR | 0755u;
    node->nlink = 2;
    node->atime = tmpfs_now();
    node->mtime = node->atime;
    node->ctime = node->atime;
    (void)tmpfs_dir_add(node, ".", 1, UAPI_DT_DIR);
    (void)tmpfs_dir_add(node, "..", 1, UAPI_DT_DIR);

    root = tmpfs_iget(mount, 1);
    if (root == NULL) {
        tmpfs_superblock_unmount(superblock);
        vfs_superblock_free_locked(superblock);
        return NULL;
    }
    superblock->root = root;
    return superblock;
}

void tmpfs_unmount(struct vfs_superblock *superblock)
{
    struct tmpfs_mount *mount = tmpfs_mount_from_superblock(superblock);

    if (mount == NULL) {
        return;
    }
    tmpfs_superblock_unmount(superblock);
}
