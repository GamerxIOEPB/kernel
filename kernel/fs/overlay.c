#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/log.h>
#include <kernel/overlay.h>
#include <kernel/string.h>
#include <kernel/vfs.h>

/*
 * Bounded overlay filesystem.
 *
 * The overlay superblock owns a merged tree of overlay inodes. Each inode is
 * identified by its path relative to the overlay root; layer lookups walk that
 * path through the raw tmpfs/KFS inode operations. Directories merge entries
 * upper-first. Writes copy the target file and any missing parent directories
 * into the upper layer. File whiteouts use ".wh.<name>" and an opaque
 * directory marker is ".wh..wh..opq", matching the documented subset of
 * overlayfs naming.
 *
 * All entry points run under the VFS lock and only call raw inode operations;
 * they never re-enter path resolution.
 */

#define OVERLAY_MAX_MOUNTS 4u
#define OVERLAY_MAX_NODES  VFS_MAX_INODES
#define OVERLAY_WH_PREFIX  ".wh."
#define OVERLAY_WH_PREFIX_LEN 4u
#define OVERLAY_WH_OPAQUE  ".wh..wh..opq"
#define OVERLAY_COPY_CHUNK 4096u
#define OVERLAY_COPY_MAX   (512u * 1024u)

struct overlay_inode_data {
    bool used;
    struct overlay_mount *mount;
    char path[VFS_MAX_PATH];
};

struct overlay_mount {
    bool used;
    struct vfs_superblock *superblock;
    struct vfs_inode *layers[1u + OVERLAY_MAX_LOWER];
    uint32_t layer_count;
    uint64_t next_ino;
};

struct overlay_stack {
    struct vfs_inode *dir[1u + OVERLAY_MAX_LOWER];
    uint32_t layer[1u + OVERLAY_MAX_LOWER];
    uint32_t count;
};

static struct overlay_mount overlay_mounts[OVERLAY_MAX_MOUNTS];
static struct overlay_inode_data overlay_nodes[OVERLAY_MAX_NODES];
static const struct vfs_inode_ops overlay_inode_ops;
static const struct vfs_superblock_ops overlay_superblock_ops;

static struct overlay_mount *overlay_mount_from_superblock(
    struct vfs_superblock *superblock)
{
    return superblock != NULL ? (struct overlay_mount *)superblock->private_data
                              : NULL;
}

static struct overlay_inode_data *overlay_data_from_inode(
    struct vfs_inode *inode)
{
    return inode != NULL ? (struct overlay_inode_data *)inode->private_data
                         : NULL;
}

static struct overlay_inode_data *overlay_node_alloc(
    struct overlay_mount *mount, const char *path)
{
    struct overlay_inode_data *node = NULL;

    if (mount == NULL || path == NULL || strlen(path) >= VFS_MAX_PATH) {
        return NULL;
    }
    for (uint32_t i = 0; i < OVERLAY_MAX_NODES; i++) {
        if (!overlay_nodes[i].used) {
            node = &overlay_nodes[i];
            break;
        }
    }
    if (node == NULL) {
        return NULL;
    }
    memset(node, 0, sizeof(*node));
    node->used = true;
    node->mount = mount;
    strlcpy(node->path, path, sizeof(node->path));
    return node;
}

static void overlay_node_free(struct overlay_inode_data *node)
{
    if (node != NULL) {
        memset(node, 0, sizeof(*node));
    }
}

static bool overlay_path_join(char *result, size_t size, const char *base,
                              const char *name)
{
    size_t base_length;
    size_t name_length;

    if (result == NULL || base == NULL || name == NULL) {
        return false;
    }
    base_length = strlen(base);
    name_length = strlen(name);
    if (base_length == 0) {
        if (name_length + 1u > size) {
            return false;
        }
        memcpy(result, name, name_length + 1u);
        return true;
    }
    if (base_length + 1u + name_length + 1u > size) {
        return false;
    }
    memcpy(result, base, base_length);
    result[base_length] = '/';
    memcpy(result + base_length + 1u, name, name_length + 1u);
    return true;
}

static bool overlay_parent_split(const char *path, char *parent,
                                 size_t parent_size, char *name,
                                 size_t name_size)
{
    size_t length;
    size_t slash = 0;
    bool found = false;

    if (path == NULL || parent == NULL || name == NULL) {
        return false;
    }
    length = strlen(path);
    if (length == 0 || length >= name_size) {
        return false;
    }
    for (size_t i = 0; i < length; i++) {
        if (path[i] == '/') {
            slash = i;
            found = true;
        }
    }
    if (found) {
        if (slash + 1u >= parent_size) {
            return false;
        }
        memcpy(parent, path, slash);
        parent[slash] = '\0';
        memcpy(name, path + slash + 1u, length - slash);
    } else {
        parent[0] = '\0';
        memcpy(name, path, length + 1u);
    }
    return name[0] != '\0';
}

/* Split a relative path component. Returns 1, 0 at end, or a negative error. */
static int overlay_component(const char **cursor, char *component,
                             size_t size)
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

static int overlay_raw_lookup(struct vfs_inode *directory, const char *name,
                              struct vfs_inode **result)
{
    if (directory == NULL || directory->ops == NULL ||
        directory->ops->lookup == NULL || name == NULL || result == NULL) {
        return -UAPI_ENOTDIR;
    }
    return directory->ops->lookup(directory, name, result);
}

static int overlay_walk(struct vfs_inode *root, const char *path,
                        struct vfs_inode **result)
{
    char component[VFS_NAME_MAX + 1u];
    const char *cursor;
    struct vfs_inode *current;
    int status;

    if (root == NULL || path == NULL || result == NULL) {
        return -UAPI_EINVAL;
    }
    vfs_inode_ref_locked(root);
    current = root;
    cursor = path;
    while ((status = overlay_component(&cursor, component,
                                       sizeof(component))) > 0) {
        struct vfs_inode *next = NULL;

        if (!vfs_is_dir(current)) {
            vfs_inode_put_locked(current);
            return -UAPI_ENOTDIR;
        }
        status = overlay_raw_lookup(current, component, &next);
        if (status != 0) {
            vfs_inode_put_locked(current);
            return status;
        }
        vfs_inode_put_locked(current);
        current = next;
    }
    if (status < 0) {
        vfs_inode_put_locked(current);
        return status;
    }
    *result = current;
    return 0;
}

static void overlay_stack_release(struct overlay_stack *stack)
{
    if (stack == NULL) {
        return;
    }
    for (uint32_t i = 0; i < stack->count; i++) {
        vfs_inode_put_locked(stack->dir[i]);
        stack->dir[i] = NULL;
    }
    stack->count = 0;
}

static bool overlay_name_is_reserved(const char *name)
{
    return name != NULL &&
           strncmp(name, OVERLAY_WH_PREFIX, OVERLAY_WH_PREFIX_LEN) == 0;
}

static bool overlay_whiteout_path(char *result, size_t size, const char *name)
{
    size_t length;

    if (result == NULL || name == NULL) {
        return false;
    }
    length = strlen(name);
    if (length == 0 ||
        length + OVERLAY_WH_PREFIX_LEN + 1u > size ||
        length + OVERLAY_WH_PREFIX_LEN > VFS_NAME_MAX) {
        return false;
    }
    memcpy(result, OVERLAY_WH_PREFIX, OVERLAY_WH_PREFIX_LEN);
    memcpy(result + OVERLAY_WH_PREFIX_LEN, name, length + 1u);
    return true;
}

static bool overlay_dir_has_whiteout(struct vfs_inode *directory,
                                     const char *name)
{
    char whiteout[VFS_NAME_MAX + 1u];
    struct vfs_inode *inode = NULL;

    if (!overlay_whiteout_path(whiteout, sizeof(whiteout), name)) {
        return false;
    }
    if (overlay_raw_lookup(directory, whiteout, &inode) != 0) {
        return false;
    }
    vfs_inode_put_locked(inode);
    return true;
}

static bool overlay_dir_has_entry(struct vfs_inode *directory,
                                  const char *name)
{
    struct vfs_inode *inode = NULL;

    if (overlay_raw_lookup(directory, name, &inode) != 0) {
        return false;
    }
    vfs_inode_put_locked(inode);
    return true;
}

static bool overlay_dir_is_opaque(struct vfs_inode *directory)
{
    struct vfs_inode *inode = NULL;

    if (overlay_raw_lookup(directory, OVERLAY_WH_OPAQUE, &inode) != 0) {
        return false;
    }
    vfs_inode_put_locked(inode);
    return true;
}

/*
 * Build the active directory stack for a relative path. Layers are added
 * upper-first; the first opaque marker stops the search so deeper lowers stay
 * hidden.
 */
static int overlay_build_stack(struct overlay_mount *mount, const char *path,
                               struct overlay_stack *stack, bool *found)
{
    if (mount == NULL || path == NULL || stack == NULL) {
        return -UAPI_EINVAL;
    }
    stack->count = 0;
    if (found != NULL) {
        *found = false;
    }
    for (uint32_t i = 0; i < mount->layer_count; i++) {
        struct vfs_inode *directory = NULL;
        int status = overlay_walk(mount->layers[i], path, &directory);

        if (status == -UAPI_ENOENT || status == -UAPI_ENOTDIR) {
            continue;
        }
        if (status != 0) {
            overlay_stack_release(stack);
            return status;
        }
        stack->dir[stack->count] = directory;
        stack->layer[stack->count] = i;
        stack->count++;
        if (overlay_dir_is_opaque(directory)) {
            break;
        }
    }
    if (found != NULL) {
        *found = stack->count != 0;
    }
    return 0;
}

static int overlay_top_source(struct overlay_mount *mount, const char *path,
                              struct vfs_inode **result)
{
    if (mount == NULL || path == NULL || result == NULL) {
        return -UAPI_EINVAL;
    }
    *result = NULL;
    for (uint32_t i = 0; i < mount->layer_count; i++) {
        struct vfs_inode *inode = NULL;
        int status = overlay_walk(mount->layers[i], path, &inode);

        if (status == 0) {
            *result = inode;
            return 0;
        }
        if (status != -UAPI_ENOENT && status != -UAPI_ENOTDIR) {
            return status;
        }
    }
    return -UAPI_ENOENT;
}

static struct vfs_inode *overlay_new_inode(struct overlay_mount *mount,
                                           const char *path,
                                           struct vfs_inode *source)
{
    struct overlay_inode_data *node;
    struct vfs_inode *inode;
    uint32_t mode;

    if (mount == NULL || path == NULL || source == NULL) {
        return NULL;
    }
    node = overlay_node_alloc(mount, path);
    if (node == NULL) {
        return NULL;
    }
    mode = source->mode;
    inode = vfs_inode_alloc_locked(mount->superblock, mount->next_ino++, mode,
                                   &overlay_inode_ops);
    if (inode == NULL) {
        overlay_node_free(node);
        return NULL;
    }
    inode->uid = source->uid;
    inode->gid = source->gid;
    inode->nlink = source->nlink;
    inode->size = source->size;
    inode->blocks = source->blocks;
    inode->atime = source->atime;
    inode->mtime = source->mtime;
    inode->ctime = source->ctime;
    inode->private_data = node;
    return inode;
}

static int overlay_remove_whiteout(struct vfs_inode *directory,
                                   const char *name)
{
    char whiteout[VFS_NAME_MAX + 1u];
    int status;

    if (!overlay_whiteout_path(whiteout, sizeof(whiteout), name)) {
        return 0;
    }
    if (directory->ops == NULL || directory->ops->unlink == NULL) {
        return 0;
    }
    status = directory->ops->unlink(directory, whiteout);
    return status == -UAPI_ENOENT ? 0 : status;
}

static int overlay_create_whiteout(struct vfs_inode *directory,
                                   const char *name)
{
    char whiteout[VFS_NAME_MAX + 1u];
    struct vfs_inode *inode = NULL;
    int status;

    if (!overlay_whiteout_path(whiteout, sizeof(whiteout), name)) {
        return -UAPI_EINVAL;
    }
    status = overlay_raw_lookup(directory, whiteout, &inode);
    if (status == 0) {
        vfs_inode_put_locked(inode);
        return 0;
    }
    if (status != -UAPI_ENOENT) {
        return status;
    }
    if (directory->ops == NULL || directory->ops->create == NULL) {
        return -UAPI_ENOTSUP;
    }
    status = directory->ops->create(directory, whiteout, 0644u, &inode);
    if (status == 0) {
        vfs_inode_put_locked(inode);
    }
    return status;
}

/*
 * Ensure every directory component of path exists in the upper layer,
 * creating missing parents. Returns a referenced upper directory inode.
 */
static int overlay_ensure_upper_dir(struct overlay_mount *mount,
                                    const char *path,
                                    struct vfs_inode **result)
{
    char component[VFS_NAME_MAX + 1u];
    const char *cursor;
    struct vfs_inode *current;
    int status;

    if (mount == NULL || path == NULL || result == NULL) {
        return -UAPI_EINVAL;
    }
    vfs_inode_ref_locked(mount->layers[0]);
    current = mount->layers[0];
    cursor = path;
    while ((status = overlay_component(&cursor, component,
                                       sizeof(component))) > 0) {
        struct vfs_inode *next = NULL;

        if (!vfs_is_dir(current)) {
            vfs_inode_put_locked(current);
            return -UAPI_ENOTDIR;
        }
        status = overlay_raw_lookup(current, component, &next);
        if (status == 0) {
            if (!vfs_is_dir(next)) {
                vfs_inode_put_locked(next);
                vfs_inode_put_locked(current);
                return -UAPI_ENOTDIR;
            }
            vfs_inode_put_locked(current);
            current = next;
            continue;
        }
        if (status != -UAPI_ENOENT) {
            vfs_inode_put_locked(current);
            return status;
        }
        if (current->ops == NULL || current->ops->mkdir == NULL) {
            vfs_inode_put_locked(current);
            return -UAPI_ENOTSUP;
        }
        status = current->ops->mkdir(current, component, 0755u, &next);
        if (status != 0) {
            vfs_inode_put_locked(current);
            return status;
        }
        status = overlay_remove_whiteout(current, component);
        if (status != 0) {
            vfs_inode_put_locked(next);
            vfs_inode_put_locked(current);
            return status;
        }
        vfs_inode_put_locked(current);
        current = next;
    }
    if (status < 0) {
        vfs_inode_put_locked(current);
        return status;
    }
    *result = current;
    return 0;
}

static int overlay_copy_file(struct vfs_inode *source,
                             struct vfs_inode *upper)
{
    uint8_t buffer[OVERLAY_COPY_CHUNK];
    uint64_t offset = 0;

    if (source->size > OVERLAY_COPY_MAX) {
        return -UAPI_ENOSPC;
    }
    while (offset < source->size) {
        size_t chunk = (size_t)(source->size - offset);
        long read;
        long written;

        if (chunk > sizeof(buffer)) {
            chunk = sizeof(buffer);
        }
        if (source->ops == NULL || source->ops->read == NULL ||
            upper->ops == NULL || upper->ops->write == NULL) {
            return -UAPI_ENOTSUP;
        }
        read = source->ops->read(source, offset, buffer, chunk);
        if (read <= 0) {
            return read < 0 ? (int)read : -UAPI_EIO;
        }
        written = upper->ops->write(upper, offset, buffer, (size_t)read);
        if (written != read) {
            return written < 0 ? (int)written : -UAPI_EIO;
        }
        offset += (uint64_t)read;
    }
    if (upper->ops == NULL || upper->ops->truncate == NULL) {
        return -UAPI_ENOTSUP;
    }
    if (upper->size != source->size) {
        int status = upper->ops->truncate(upper, source->size);

        if (status != 0) {
            return status;
        }
        upper->size = source->size;
    }
    upper->mode = (upper->mode & UAPI_S_IFMT) | (source->mode & 07777u);
    upper->uid = source->uid;
    upper->gid = source->gid;
    upper->blocks = source->blocks;
    upper->atime = source->atime;
    upper->mtime = source->mtime;
    upper->ctime = source->ctime;
    if (upper->ops->setattr != NULL) {
        (void)upper->ops->setattr(upper);
    }
    return 0;
}

static int overlay_copy_up_relative(struct overlay_mount *mount,
                                    const char *path)
{
    char parent_path[VFS_MAX_PATH];
    char name[VFS_NAME_MAX + 1u];
    struct vfs_inode *upper = NULL;
    struct vfs_inode *upper_parent = NULL;
    struct vfs_inode *source = NULL;
    struct vfs_inode *created = NULL;
    int status;

    if (mount == NULL || path == NULL) {
        return -UAPI_EINVAL;
    }
    status = overlay_walk(mount->layers[0], path, &upper);
    if (status == 0) {
        vfs_inode_put_locked(upper);
        return 0;
    }
    if (status != -UAPI_ENOENT && status != -UAPI_ENOTDIR) {
        return status;
    }
    status = overlay_top_source(mount, path, &source);
    if (status != 0) {
        return status;
    }
    if (vfs_is_dir(source)) {
        status = overlay_ensure_upper_dir(mount, path, &upper_parent);
        vfs_inode_put_locked(source);
        if (status == 0) {
            vfs_inode_put_locked(upper_parent);
        }
        return status;
    }
    if (!overlay_parent_split(path, parent_path, sizeof(parent_path), name,
                              sizeof(name))) {
        vfs_inode_put_locked(source);
        return -UAPI_EINVAL;
    }
    status = overlay_ensure_upper_dir(mount, parent_path, &upper_parent);
    if (status != 0) {
        vfs_inode_put_locked(source);
        return status;
    }
    status = overlay_remove_whiteout(upper_parent, name);
    if (status != 0) {
        vfs_inode_put_locked(upper_parent);
        vfs_inode_put_locked(source);
        return status;
    }
    status = overlay_raw_lookup(upper_parent, name, &upper);
    if (status == -UAPI_ENOENT) {
        if (upper_parent->ops == NULL ||
            upper_parent->ops->create == NULL) {
            status = -UAPI_ENOTSUP;
        } else {
            status = upper_parent->ops->create(upper_parent, name,
                                               source->mode & 07777u,
                                               &created);
            upper = created;
        }
    }
    if (status != 0) {
        vfs_inode_put_locked(upper_parent);
        vfs_inode_put_locked(source);
        return status;
    }
    status = overlay_copy_file(source, upper);
    vfs_inode_put_locked(upper);
    vfs_inode_put_locked(upper_parent);
    vfs_inode_put_locked(source);
    return status;
}

static int overlay_copy_up_inode(struct vfs_inode *inode)
{
    struct overlay_inode_data *node = overlay_data_from_inode(inode);

    if (node == NULL || node->mount == NULL) {
        return -UAPI_EINVAL;
    }
    if (node->path[0] == '\0') {
        return 0;
    }
    return overlay_copy_up_relative(node->mount, node->path);
}

static int overlay_lookup(struct vfs_inode *directory, const char *name,
                          struct vfs_inode **result)
{
    struct overlay_inode_data *node = overlay_data_from_inode(directory);
    struct overlay_stack stack;
    char path[VFS_MAX_PATH];
    int status;

    if (node == NULL || result == NULL || name == NULL || name[0] == '\0') {
        return -UAPI_EINVAL;
    }
    if (overlay_name_is_reserved(name)) {
        return -UAPI_ENOENT;
    }
    if (!overlay_path_join(path, sizeof(path), node->path, name)) {
        return -UAPI_ENAMETOOLONG;
    }
    status = overlay_build_stack(node->mount, node->path, &stack, NULL);
    if (status != 0) {
        return status;
    }
    for (uint32_t i = 0; i < stack.count; i++) {
        struct vfs_inode *child = NULL;

        if (overlay_dir_has_whiteout(stack.dir[i], name)) {
            overlay_stack_release(&stack);
            return -UAPI_ENOENT;
        }
        status = overlay_raw_lookup(stack.dir[i], name, &child);
        if (status == 0) {
            struct vfs_inode *inode =
                overlay_new_inode(node->mount, path, child);

            vfs_inode_put_locked(child);
            overlay_stack_release(&stack);
            if (inode == NULL) {
                return -UAPI_ENOMEM;
            }
            *result = inode;
            return 0;
        }
        if (status != -UAPI_ENOENT && status != -UAPI_ENOTDIR) {
            overlay_stack_release(&stack);
            return status;
        }
    }
    overlay_stack_release(&stack);
    return -UAPI_ENOENT;
}

static int overlay_create(struct vfs_inode *directory, const char *name,
                          uint32_t mode, struct vfs_inode **result)
{
    struct overlay_inode_data *node = overlay_data_from_inode(directory);
    struct vfs_inode *upper_parent = NULL;
    struct vfs_inode *created = NULL;
    struct vfs_inode *inode;
    char path[VFS_MAX_PATH];
    int status;

    if (node == NULL || result == NULL || name == NULL ||
        overlay_name_is_reserved(name)) {
        return -UAPI_EINVAL;
    }
    if (!overlay_path_join(path, sizeof(path), node->path, name)) {
        return -UAPI_ENAMETOOLONG;
    }
    status = overlay_ensure_upper_dir(node->mount, node->path,
                                      &upper_parent);
    if (status != 0) {
        return status;
    }
    status = overlay_remove_whiteout(upper_parent, name);
    if (status != 0) {
        vfs_inode_put_locked(upper_parent);
        return status;
    }
    if (upper_parent->ops == NULL || upper_parent->ops->create == NULL) {
        vfs_inode_put_locked(upper_parent);
        return -UAPI_ENOTSUP;
    }
    status = upper_parent->ops->create(upper_parent, name, mode, &created);
    vfs_inode_put_locked(upper_parent);
    if (status != 0) {
        return status;
    }
    inode = overlay_new_inode(node->mount, path, created);
    vfs_inode_put_locked(created);
    if (inode == NULL) {
        return -UAPI_ENOMEM;
    }
    *result = inode;
    return 0;
}

static int overlay_mkdir(struct vfs_inode *directory, const char *name,
                         uint32_t mode, struct vfs_inode **result)
{
    struct overlay_inode_data *node = overlay_data_from_inode(directory);
    struct vfs_inode *upper_parent = NULL;
    struct vfs_inode *created = NULL;
    struct vfs_inode *inode;
    char path[VFS_MAX_PATH];
    int status;

    if (node == NULL || result == NULL || name == NULL ||
        overlay_name_is_reserved(name)) {
        return -UAPI_EINVAL;
    }
    if (!overlay_path_join(path, sizeof(path), node->path, name)) {
        return -UAPI_ENAMETOOLONG;
    }
    status = overlay_ensure_upper_dir(node->mount, node->path,
                                      &upper_parent);
    if (status != 0) {
        return status;
    }
    status = overlay_remove_whiteout(upper_parent, name);
    if (status != 0) {
        vfs_inode_put_locked(upper_parent);
        return status;
    }
    if (upper_parent->ops == NULL || upper_parent->ops->mkdir == NULL) {
        vfs_inode_put_locked(upper_parent);
        return -UAPI_ENOTSUP;
    }
    status = upper_parent->ops->mkdir(upper_parent, name, mode, &created);
    vfs_inode_put_locked(upper_parent);
    if (status != 0) {
        return status;
    }
    inode = overlay_new_inode(node->mount, path, created);
    vfs_inode_put_locked(created);
    if (inode == NULL) {
        return -UAPI_ENOMEM;
    }
    *result = inode;
    return 0;
}

/*
 * Locate the first visible layer containing name below the parent directory
 * represented by node. Returns the stack position or -ENOENT.
 */
static int overlay_visible_position(struct overlay_inode_data *node,
                                    const char *name,
                                    struct overlay_stack *stack)
{
    int status;
    struct vfs_inode *child = NULL;

    status = overlay_build_stack(node->mount, node->path, stack, NULL);
    if (status != 0) {
        return status;
    }
    for (uint32_t i = 0; i < stack->count; i++) {
        if (overlay_dir_has_whiteout(stack->dir[i], name)) {
            overlay_stack_release(stack);
            return -UAPI_ENOENT;
        }
        status = overlay_raw_lookup(stack->dir[i], name, &child);
        if (status == 0) {
            vfs_inode_put_locked(child);
            return (int)i;
        }
        if (status != -UAPI_ENOENT && status != -UAPI_ENOTDIR) {
            overlay_stack_release(stack);
            return status;
        }
    }
    overlay_stack_release(stack);
    return -UAPI_ENOENT;
}

static bool overlay_position_has_lower(struct overlay_stack *stack,
                                       uint32_t position, const char *name)
{
    for (uint32_t i = position + 1u; i < stack->count; i++) {
        if (overlay_dir_has_entry(stack->dir[i], name)) {
            return true;
        }
    }
    return false;
}

static int overlay_unlink(struct vfs_inode *directory, const char *name)
{
    struct overlay_inode_data *node = overlay_data_from_inode(directory);
    struct overlay_stack stack;
    struct vfs_inode *upper_parent = NULL;
    int position;
    bool lower_exists;
    int status;

    if (node == NULL || name == NULL ||
        overlay_name_is_reserved(name)) {
        return -UAPI_EINVAL;
    }
    position = overlay_visible_position(node, name, &stack);
    if (position < 0) {
        return position;
    }
    lower_exists = overlay_position_has_lower(&stack, (uint32_t)position,
                                              name);
    if (stack.layer[position] == 0) {
        struct vfs_inode *upper = NULL;

        status = overlay_raw_lookup(stack.dir[position], name, &upper);
        if (status != 0) {
            overlay_stack_release(&stack);
            return status;
        }
        if (vfs_is_dir(upper)) {
            vfs_inode_put_locked(upper);
            overlay_stack_release(&stack);
            return -UAPI_EISDIR;
        }
        vfs_inode_put_locked(upper);
        if (stack.dir[position]->ops == NULL ||
            stack.dir[position]->ops->unlink == NULL) {
            overlay_stack_release(&stack);
            return -UAPI_ENOTSUP;
        }
        status = stack.dir[position]->ops->unlink(stack.dir[position], name);
        if (status != 0) {
            overlay_stack_release(&stack);
            return status;
        }
    }
    overlay_stack_release(&stack);
    if (lower_exists || position > 0) {
        status = overlay_ensure_upper_dir(node->mount, node->path,
                                          &upper_parent);
        if (status != 0) {
            return status;
        }
        status = overlay_create_whiteout(upper_parent, name);
        vfs_inode_put_locked(upper_parent);
        if (status != 0) {
            return status;
        }
    }
    return 0;
}

static int overlay_count_merged_entries(struct overlay_mount *mount,
                                        const char *path, uint32_t *count)
{
    struct overlay_stack stack;
    char name[VFS_NAME_MAX + 1u];
    uint32_t total = 0;
    int status;

    *count = 0;
    status = overlay_build_stack(mount, path, &stack, NULL);
    if (status != 0) {
        return status;
    }
    for (uint32_t i = 0; i < stack.count; i++) {
        for (uint32_t index = 0;; index++) {
            uint64_t ino;
            uint32_t type;
            int result;

            if (stack.dir[i]->ops == NULL ||
                stack.dir[i]->ops->readdir == NULL) {
                break;
            }
            result = stack.dir[i]->ops->readdir(stack.dir[i], index, name,
                                                sizeof(name), &ino, &type);
            if (result <= 0) {
                break;
            }
            if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0 ||
                overlay_name_is_reserved(name)) {
                continue;
            }
            bool hidden = false;

            for (uint32_t j = 0; j < i; j++) {
                if (overlay_dir_has_whiteout(stack.dir[j], name) ||
                    overlay_dir_has_entry(stack.dir[j], name)) {
                    hidden = true;
                    break;
                }
            }
            if (!hidden) {
                total++;
            }
        }
    }
    overlay_stack_release(&stack);
    *count = total;
    return 0;
}

static int overlay_rmdir(struct vfs_inode *directory, const char *name)
{
    struct overlay_inode_data *node = overlay_data_from_inode(directory);
    struct overlay_stack stack;
    struct vfs_inode *child = NULL;
    struct vfs_inode *upper_parent = NULL;
    char path[VFS_MAX_PATH];
    uint32_t entries = 0;
    int position;
    bool lower_exists;
    int status;

    if (node == NULL || name == NULL ||
        overlay_name_is_reserved(name)) {
        return -UAPI_EINVAL;
    }
    position = overlay_visible_position(node, name, &stack);
    if (position < 0) {
        return position;
    }
    status = overlay_raw_lookup(stack.dir[position], name, &child);
    if (status != 0) {
        overlay_stack_release(&stack);
        return status;
    }
    if (!vfs_is_dir(child)) {
        vfs_inode_put_locked(child);
        overlay_stack_release(&stack);
        return -UAPI_ENOTDIR;
    }
    vfs_inode_put_locked(child);
    lower_exists = overlay_position_has_lower(&stack, (uint32_t)position,
                                              name);
    overlay_stack_release(&stack);
    if (!overlay_path_join(path, sizeof(path), node->path, name)) {
        return -UAPI_ENAMETOOLONG;
    }
    status = overlay_count_merged_entries(node->mount, path, &entries);
    if (status != 0) {
        return status;
    }
    if (entries != 0) {
        return -UAPI_ENOTEMPTY;
    }
    status = overlay_ensure_upper_dir(node->mount, node->path,
                                      &upper_parent);
    if (status != 0) {
        return status;
    }
    status = overlay_raw_lookup(upper_parent, name, &child);
    if (status == 0) {
        if (!vfs_is_dir(child)) {
            vfs_inode_put_locked(child);
            vfs_inode_put_locked(upper_parent);
            return -UAPI_ENOTDIR;
        }
        vfs_inode_put_locked(child);
        if (upper_parent->ops == NULL ||
            upper_parent->ops->rmdir == NULL) {
            vfs_inode_put_locked(upper_parent);
            return -UAPI_ENOTSUP;
        }
        status = upper_parent->ops->rmdir(upper_parent, name);
        if (status != 0) {
            vfs_inode_put_locked(upper_parent);
            return status;
        }
    } else if (status != -UAPI_ENOENT) {
        vfs_inode_put_locked(upper_parent);
        return status;
    }
    if (lower_exists || position > 0) {
        status = overlay_create_whiteout(upper_parent, name);
    }
    vfs_inode_put_locked(upper_parent);
    return status;
}

static int overlay_rename(struct vfs_inode *old_directory,
                          const char *old_name,
                          struct vfs_inode *new_directory,
                          const char *new_name)
{
    struct overlay_inode_data *old_node =
        overlay_data_from_inode(old_directory);
    struct overlay_inode_data *new_node =
        overlay_data_from_inode(new_directory);
    struct vfs_inode *old_upper = NULL;
    struct vfs_inode *new_upper = NULL;
    struct vfs_inode *source = NULL;
    char old_path[VFS_MAX_PATH];
    char new_path[VFS_MAX_PATH];
    int status;

    if (old_node == NULL || new_node == NULL ||
        old_node->mount != new_node->mount ||
        overlay_name_is_reserved(old_name) ||
        overlay_name_is_reserved(new_name)) {
        return -UAPI_EINVAL;
    }
    if (!overlay_path_join(old_path, sizeof(old_path), old_node->path,
                           old_name) ||
        !overlay_path_join(new_path, sizeof(new_path), new_node->path,
                           new_name)) {
        return -UAPI_ENAMETOOLONG;
    }
    status = overlay_walk(old_node->mount->layers[0], old_path, &source);
    if (status != 0) {
        status = overlay_top_source(old_node->mount, old_path, &source);
        if (status != 0) {
            return status;
        }
        if (vfs_is_dir(source)) {
            vfs_inode_put_locked(source);
            return -UAPI_EXDEV;
        }
        vfs_inode_put_locked(source);
        status = overlay_copy_up_relative(old_node->mount, old_path);
        if (status != 0) {
            return status;
        }
    } else {
        vfs_inode_put_locked(source);
    }
    status = overlay_ensure_upper_dir(old_node->mount, old_node->path,
                                      &old_upper);
    if (status != 0) {
        return status;
    }
    status = overlay_ensure_upper_dir(new_node->mount, new_node->path,
                                      &new_upper);
    if (status != 0) {
        vfs_inode_put_locked(old_upper);
        return status;
    }
    status = overlay_remove_whiteout(new_upper, new_name);
    if (status == 0) {
        if (old_upper->ops == NULL || old_upper->ops->rename == NULL) {
            status = -UAPI_ENOTSUP;
        } else {
            status = old_upper->ops->rename(old_upper, old_name, new_upper,
                                            new_name);
        }
    }
    vfs_inode_put_locked(new_upper);
    vfs_inode_put_locked(old_upper);
    return status;
}

static long overlay_read(struct vfs_inode *inode, uint64_t offset,
                         void *buffer, size_t length)
{
    struct overlay_inode_data *node = overlay_data_from_inode(inode);
    struct vfs_inode *source = NULL;
    long result;

    if (node == NULL) {
        return -UAPI_EINVAL;
    }
    if (overlay_top_source(node->mount, node->path, &source) != 0) {
        return -UAPI_ENOENT;
    }
    if (vfs_is_dir(source)) {
        vfs_inode_put_locked(source);
        return -UAPI_EISDIR;
    }
    if (source->ops == NULL || source->ops->read == NULL) {
        vfs_inode_put_locked(source);
        return -UAPI_ENOTSUP;
    }
    result = source->ops->read(source, offset, buffer, length);
    vfs_inode_put_locked(source);
    return result;
}

static long overlay_write(struct vfs_inode *inode, uint64_t offset,
                          const void *buffer, size_t length)
{
    struct overlay_inode_data *node = overlay_data_from_inode(inode);
    struct vfs_inode *upper = NULL;
    long result;

    if (node == NULL) {
        return -UAPI_EINVAL;
    }
    if (overlay_copy_up_inode(inode) != 0) {
        return -UAPI_EIO;
    }
    if (overlay_walk(node->mount->layers[0], node->path, &upper) != 0) {
        return -UAPI_EIO;
    }
    if (upper->ops == NULL || upper->ops->write == NULL) {
        vfs_inode_put_locked(upper);
        return -UAPI_ENOTSUP;
    }
    result = upper->ops->write(upper, offset, buffer, length);
    vfs_inode_put_locked(upper);
    return result;
}

static int overlay_truncate(struct vfs_inode *inode, uint64_t size)
{
    struct overlay_inode_data *node = overlay_data_from_inode(inode);
    struct vfs_inode *upper = NULL;
    int status;

    if (node == NULL) {
        return -UAPI_EINVAL;
    }
    status = overlay_copy_up_inode(inode);
    if (status != 0) {
        return status;
    }
    status = overlay_walk(node->mount->layers[0], node->path, &upper);
    if (status != 0) {
        return status;
    }
    if (upper->ops == NULL || upper->ops->truncate == NULL) {
        vfs_inode_put_locked(upper);
        return -UAPI_ENOTSUP;
    }
    status = upper->ops->truncate(upper, size);
    if (status == 0) {
        upper->size = size;
    }
    vfs_inode_put_locked(upper);
    return status;
}

static int overlay_setattr(struct vfs_inode *inode)
{
    struct overlay_inode_data *node = overlay_data_from_inode(inode);
    struct vfs_inode *upper = NULL;
    int status;

    if (node == NULL) {
        return -UAPI_EINVAL;
    }
    status = overlay_copy_up_inode(inode);
    if (status != 0) {
        if (status == -UAPI_ENOENT) {
            return 0;
        }
        return status;
    }
    status = overlay_walk(node->mount->layers[0], node->path, &upper);
    if (status != 0) {
        return status;
    }
    upper->mode = (upper->mode & UAPI_S_IFMT) | (inode->mode & 07777u);
    upper->uid = inode->uid;
    upper->gid = inode->gid;
    status = 0;
    if (upper->ops != NULL && upper->ops->setattr != NULL) {
        status = upper->ops->setattr(upper);
    }
    vfs_inode_put_locked(upper);
    return status;
}

static int overlay_sync(struct vfs_inode *inode)
{
    struct overlay_inode_data *node = overlay_data_from_inode(inode);
    struct vfs_inode *upper = NULL;
    int status;

    if (node == NULL) {
        return -UAPI_EINVAL;
    }
    status = overlay_walk(node->mount->layers[0], node->path, &upper);
    if (status != 0) {
        return 0;
    }
    status = 0;
    if (upper->ops != NULL && upper->ops->sync != NULL) {
        status = upper->ops->sync(upper);
    }
    vfs_inode_put_locked(upper);
    return status;
}

static int overlay_readdir(struct vfs_inode *directory, uint32_t index,
                           char *name, size_t name_size, uint64_t *ino,
                           uint32_t *type)
{
    struct overlay_inode_data *node = overlay_data_from_inode(directory);
    struct overlay_stack stack;
    uint32_t seen = 0;
    uint32_t target;
    int status;

    if (node == NULL || name == NULL || ino == NULL || type == NULL ||
        !vfs_is_dir(directory)) {
        return -UAPI_ENOTDIR;
    }
    if (index == 0) {
        if (name_size < 2u) {
            return -UAPI_ENAMETOOLONG;
        }
        memcpy(name, ".", 2u);
        *ino = 1u;
        *type = UAPI_DT_DIR;
        return 1;
    }
    if (index == 1) {
        if (name_size < 3u) {
            return -UAPI_ENAMETOOLONG;
        }
        memcpy(name, "..", 3u);
        *ino = 1u;
        *type = UAPI_DT_DIR;
        return 1;
    }
    target = index - 2u;
    status = overlay_build_stack(node->mount, node->path, &stack, NULL);
    if (status != 0) {
        return status;
    }
    for (uint32_t i = 0; i < stack.count; i++) {
        for (uint32_t entry = 0;; entry++) {
            char candidate[VFS_NAME_MAX + 1u];
            uint64_t entry_ino;
            uint32_t entry_type;
            int result;

            if (stack.dir[i]->ops == NULL ||
                stack.dir[i]->ops->readdir == NULL) {
                break;
            }
            result = stack.dir[i]->ops->readdir(stack.dir[i], entry,
                                                candidate,
                                                sizeof(candidate),
                                                &entry_ino, &entry_type);
            if (result <= 0) {
                break;
            }
            if (strcmp(candidate, ".") == 0 ||
                strcmp(candidate, "..") == 0 ||
                overlay_name_is_reserved(candidate)) {
                continue;
            }
            bool hidden = false;

            for (uint32_t j = 0; j < i; j++) {
                if (overlay_dir_has_whiteout(stack.dir[j], candidate) ||
                    overlay_dir_has_entry(stack.dir[j], candidate)) {
                    hidden = true;
                    break;
                }
            }
            if (hidden) {
                continue;
            }
            if (seen == target) {
                size_t length = strlen(candidate) + 1u;

                if (length > name_size) {
                    overlay_stack_release(&stack);
                    return -UAPI_ENAMETOOLONG;
                }
                memcpy(name, candidate, length);
                *ino = entry_ino != 0 ? entry_ino : 2u;
                *type = entry_type;
                overlay_stack_release(&stack);
                return 1;
            }
            seen++;
        }
    }
    overlay_stack_release(&stack);
    return 0;
}

static void overlay_destroy(struct vfs_inode *inode)
{
    struct overlay_inode_data *node = overlay_data_from_inode(inode);

    if (node != NULL) {
        node->used = false;
        overlay_node_free(node);
        inode->private_data = NULL;
    }
}

static const struct vfs_inode_ops overlay_inode_ops = {
    .lookup = overlay_lookup,
    .create = overlay_create,
    .mkdir = overlay_mkdir,
    .unlink = overlay_unlink,
    .rmdir = overlay_rmdir,
    .rename = overlay_rename,
    .read = overlay_read,
    .write = overlay_write,
    .truncate = overlay_truncate,
    .readdir = overlay_readdir,
    .setattr = overlay_setattr,
    .sync = overlay_sync,
    .destroy = overlay_destroy,
    .copy_up = overlay_copy_up_inode,
};

static void overlay_release_mount(struct overlay_mount *mount)
{
    if (mount == NULL) {
        return;
    }
    for (uint32_t i = 0; i < mount->layer_count; i++) {
        struct vfs_superblock *superblock =
            mount->layers[i] != NULL ? mount->layers[i]->superblock : NULL;

        if (mount->layers[i] != NULL) {
            vfs_inode_put_locked(mount->layers[i]);
            mount->layers[i] = NULL;
        }
        if (superblock != NULL) {
            vfs_superblock_put_locked(superblock);
        }
    }
    mount->layer_count = 0;
    mount->used = false;
    mount->superblock = NULL;
    mount->next_ino = 0;
}

static int overlay_superblock_sync(struct vfs_superblock *superblock)
{
    struct overlay_mount *mount = overlay_mount_from_superblock(superblock);
    int status = 0;

    if (mount == NULL) {
        return -UAPI_EINVAL;
    }
    for (uint32_t i = 0; i < mount->layer_count; i++) {
        struct vfs_superblock *layer = mount->layers[i]->superblock;

        if (layer != NULL && layer->ops != NULL &&
            layer->ops->sync != NULL) {
            int result = layer->ops->sync(layer);

            if (result != 0 && status == 0) {
                status = result;
            }
        }
    }
    return status;
}

static void overlay_superblock_unmount(struct vfs_superblock *superblock)
{
    struct overlay_mount *mount = overlay_mount_from_superblock(superblock);

    overlay_release_mount(mount);
}

static const struct vfs_superblock_ops overlay_superblock_ops = {
    .sync = overlay_superblock_sync,
    .unmount = overlay_superblock_unmount,
};

static int overlay_copy_text(char *destination, size_t size,
                             const char *source, size_t length)
{
    if (length == 0 || length + 1u > size) {
        return -UAPI_EINVAL;
    }
    memcpy(destination, source, length);
    destination[length] = '\0';
    return 0;
}

int overlay_parse_options(const char *text, struct overlay_options *result)
{
    const char *cursor;
    bool have_lower = false;
    bool have_upper = false;
    bool have_work = false;

    if (text == NULL || result == NULL) {
        return -UAPI_EINVAL;
    }
    memset(result, 0, sizeof(*result));
    cursor = text;
    while (*cursor != '\0') {
        const char *key = cursor;
        const char *equals;
        const char *value;
        const char *end;
        size_t key_length;
        size_t value_length;

        while (*cursor != '\0' && *cursor != ',') {
            cursor++;
        }
        end = cursor;
        if (*cursor == ',') {
            cursor++;
        }
        equals = key;
        while (equals < end && *equals != '=') {
            equals++;
        }
        if (equals == end) {
            return -UAPI_EINVAL;
        }
        key_length = (size_t)(equals - key);
        value = equals + 1;
        value_length = (size_t)(end - value);
        if (key_length == 8u && strncmp(key, "lowerdir", 8u) == 0) {
            const char *part = value;
            const char *part_end = value + value_length;

            if (have_lower) {
                return -UAPI_EINVAL;
            }
            have_lower = true;
            while (part < part_end) {
                const char *separator = part;

                while (separator < part_end && *separator != ':') {
                    separator++;
                }
                if (result->lower_count >= OVERLAY_MAX_LOWER) {
                    return -UAPI_EINVAL;
                }
                if (overlay_copy_text(
                        result->lower[result->lower_count],
                        sizeof(result->lower[result->lower_count]), part,
                        (size_t)(separator - part)) != 0) {
                    return -UAPI_EINVAL;
                }
                result->lower_count++;
                part = separator < part_end ? separator + 1 : part_end;
            }
        } else if (key_length == 8u && strncmp(key, "upperdir", 8u) == 0) {
            if (have_upper ||
                overlay_copy_text(result->upper, sizeof(result->upper),
                                  value, value_length) != 0) {
                return -UAPI_EINVAL;
            }
            have_upper = true;
        } else if (key_length == 7u && strncmp(key, "workdir", 7u) == 0) {
            if (have_work ||
                overlay_copy_text(result->work, sizeof(result->work), value,
                                  value_length) != 0) {
                return -UAPI_EINVAL;
            }
            have_work = true;
        } else {
            return -UAPI_EINVAL;
        }
    }
    if (!have_lower || result->lower_count == 0 || !have_upper || !have_work) {
        return -UAPI_EINVAL;
    }
    if (strcmp(result->upper, result->work) == 0) {
        return -UAPI_EINVAL;
    }
    return 0;
}

struct vfs_superblock *overlay_mount(const struct overlay_layers *layers)
{
    struct overlay_mount *mount = NULL;
    struct vfs_superblock *superblock;
    struct overlay_inode_data *node;
    struct vfs_inode *root;
    struct vfs_dentry *root_dentry;

    if (layers == NULL || layers->upper == NULL ||
        layers->lower_count == 0 ||
        layers->lower_count > OVERLAY_MAX_LOWER) {
        return NULL;
    }
    for (uint32_t i = 0; i < OVERLAY_MAX_MOUNTS; i++) {
        if (!overlay_mounts[i].used) {
            mount = &overlay_mounts[i];
            break;
        }
    }
    if (mount == NULL) {
        return NULL;
    }
    memset(mount, 0, sizeof(*mount));
    superblock = vfs_superblock_alloc_locked("overlay",
                                             &overlay_superblock_ops, NULL);
    if (superblock == NULL) {
        return NULL;
    }
    mount->used = true;
    mount->superblock = superblock;
    mount->next_ino = 2u;
    superblock->private_data = mount;
    mount->layers[0] = layers->upper;
    vfs_inode_ref_locked(layers->upper);
    vfs_superblock_ref_locked(layers->upper->superblock);
    mount->layer_count = 1u;
    for (uint32_t i = 0; i < layers->lower_count; i++) {
        if (layers->lower[i] == NULL) {
            overlay_release_mount(mount);
            vfs_superblock_free_locked(superblock);
            return NULL;
        }
        mount->layers[mount->layer_count] = layers->lower[i];
        vfs_inode_ref_locked(layers->lower[i]);
        vfs_superblock_ref_locked(layers->lower[i]->superblock);
        mount->layer_count++;
    }
    node = overlay_node_alloc(mount, "");
    if (node == NULL) {
        overlay_release_mount(mount);
        vfs_superblock_free_locked(superblock);
        return NULL;
    }
    root = vfs_inode_alloc_locked(superblock, 1u, UAPI_S_IFDIR | 0755u,
                                  &overlay_inode_ops);
    if (root == NULL) {
        overlay_node_free(node);
        overlay_release_mount(mount);
        vfs_superblock_free_locked(superblock);
        return NULL;
    }
    root->private_data = node;
    root->uid = layers->upper->uid;
    root->gid = layers->upper->gid;
    root->mtime = layers->upper->mtime;
    root->ctime = layers->upper->ctime;
    root->atime = layers->upper->atime;
    superblock->root = root;
    root_dentry = vfs_dentry_alloc_locked(NULL, "/", root);
    if (root_dentry == NULL) {
        superblock->root = NULL;
        vfs_inode_put_locked(root);
        overlay_release_mount(mount);
        vfs_superblock_free_locked(superblock);
        return NULL;
    }
    superblock->root_dentry = root_dentry;
    return superblock;
}
