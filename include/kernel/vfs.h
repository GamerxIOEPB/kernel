#ifndef KERNEL_VFS_H
#define KERNEL_VFS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#define VFS_MAX_INODES     256u
#define VFS_MAX_DENTRIES   512u
#define VFS_MAX_FILES      64u
#define VFS_MAX_SUPERBLOCKS 8u
#define VFS_MAX_MOUNTS     32u
#define VFS_MAX_PATH       256u
#define VFS_NAME_MAX       UAPI_NAME_MAX
#define VFS_MAX_SYMLINKS   8u

#define VFS_MAY_EXEC  0x1u
#define VFS_MAY_WRITE 0x2u
#define VFS_MAY_READ  0x4u

struct block_device;
struct vfs_inode;
struct vfs_dentry;
struct vfs_superblock;
struct vfs_file;
struct mnt_namespace;

struct vfs_inode_ops {
    int (*lookup)(struct vfs_inode *directory, const char *name,
                  struct vfs_inode **result);
    int (*create)(struct vfs_inode *directory, const char *name,
                  uint32_t mode, struct vfs_inode **result);
    int (*mkdir)(struct vfs_inode *directory, const char *name,
                 uint32_t mode, struct vfs_inode **result);
    int (*unlink)(struct vfs_inode *directory, const char *name);
    int (*rmdir)(struct vfs_inode *directory, const char *name);
    int (*rename)(struct vfs_inode *old_directory, const char *old_name,
                  struct vfs_inode *new_directory, const char *new_name);
    long (*read)(struct vfs_inode *inode, uint64_t offset, void *buffer,
                 size_t length);
    long (*write)(struct vfs_inode *inode, uint64_t offset,
                  const void *buffer, size_t length);
    int (*truncate)(struct vfs_inode *inode, uint64_t size);
    int (*readdir)(struct vfs_inode *directory, uint32_t index, char *name,
                   size_t name_size, uint64_t *ino, uint32_t *type);
    int (*setattr)(struct vfs_inode *inode);
    int (*sync)(struct vfs_inode *inode);
    void (*destroy)(struct vfs_inode *inode);
    /*
     * Optional write-open hook. Overlay filesystems use this to copy the
     * file (and any missing parents) into the upper layer before the first
     * writable descriptor is created.
     */
    int (*copy_up)(struct vfs_inode *inode);
};

struct vfs_superblock_ops {
    int (*sync)(struct vfs_superblock *superblock);
    void (*unmount)(struct vfs_superblock *superblock);
};

struct vfs_inode {
    bool used;
    struct vfs_superblock *superblock;
    uint64_t ino;
    uint32_t mode;
    uint32_t uid;
    uint32_t gid;
    uint32_t nlink;
    uint64_t size;
    uint64_t blocks;
    uint64_t atime;
    uint64_t mtime;
    uint64_t ctime;
    uint32_t refcount;
    const struct vfs_inode_ops *ops;
    void *private_data;
};

struct vfs_dentry {
    bool used;
    bool dead;
    char name[VFS_NAME_MAX + 1u];
    struct vfs_dentry *parent;
    struct vfs_dentry *children;
    struct vfs_dentry *next_sibling;
    struct vfs_inode *inode;
    uint32_t refcount;
};

struct vfs_superblock {
    bool used;
    char type[16];
    struct vfs_inode *root;
    struct vfs_dentry *root_dentry;
    const struct vfs_superblock_ops *ops;
    void *private_data;
    struct block_device *device;
    uint32_t refcount;
    uint32_t flags;
};

struct vfs_file {
    bool used;
    struct vfs_dentry *dentry;
    struct vfs_inode *inode;
    struct vm_file *cache;
    uint32_t flags;
    uint32_t refcount;
    uint32_t dir_index;
};

struct vfs_cred {
    uint32_t uid;
    uint32_t gid;
};

/*
 * A path-resolution anchor. A NULL ns selects the caller's mount namespace
 * and a NULL dentry selects that namespace's root. A non-NULL dentry pins a
 * chroot-style view: resolution starts there and parent traversal cannot rise
 * above it. All dentries in this structure are caller-owned references.
 */
struct vfs_root {
    struct mnt_namespace *ns;
    struct vfs_dentry *dentry;
};

struct vfs_ref_stats {
    uint32_t mounts_used;
    uint32_t superblocks_used;
    uint32_t inodes_used;
    uint32_t dentries_used;
    uint32_t files_used;
    uint64_t superblock_refs;
    uint64_t inode_refs;
    uint64_t dentry_refs;
    uint64_t file_refs;
};

struct vfs_stats {
    uint64_t lookups;
    uint64_t creates;
    uint64_t mkdirs;
    uint64_t unlinks;
    uint64_t renames;
    uint64_t opens;
    uint64_t closes;
    uint64_t mounts;
    uint64_t umounts;
    uint64_t reads;
    uint64_t writes;
    uint64_t syncs;
    uint64_t getdents;
    uint64_t stats;
    uint64_t chmods;
    uint64_t permission_denials;
};

bool vfs_init(void);
bool vfs_boot_init(void);
bool vfs_ready(void);
void vfs_report(void);
const struct vfs_stats *vfs_get_stats(void);

bool vfs_mount_root_tmpfs(void);
bool vfs_mount_tmpfs(const char *path);
bool vfs_mount_kfs(const char *path, struct block_device *device);
bool vfs_umount(const char *path, bool force);
bool vfs_unpack_initramfs(const void *data, size_t size);

/*
 * M50 mount extensions. The bind form resolves source in the caller's mount
 * namespace and references the source superblock/dentry tree; recursive bind
 * exposes the source subtree, including nested source mounts, through one
 * shared-tree view. The overlay form
 * parses the layer options string (lowerdir=...[,upperdir=...][,workdir=...])
 * and validates the layer superblocks before publishing the mount.
 */
bool vfs_bind_mount_at(const char *source, const char *target, bool recursive,
                       bool readonly, const struct vfs_root *root);
bool vfs_mount_overlay_at(const char *source, const char *target,
                          const char *options, const struct vfs_root *root,
                          bool readonly);
bool vfs_mount_namespace_has_cycle(struct mnt_namespace *ns);
void vfs_get_ref_stats(struct vfs_ref_stats *result);

/* Mount-namespace management and testable namespace-specific operations. */
bool vfs_mount_ns_clone(struct mnt_namespace *destination,
                        struct mnt_namespace *source);
void vfs_mount_ns_release(struct mnt_namespace *ns);
bool vfs_mount_ns_root_tmpfs(struct mnt_namespace *ns, const char *type);
bool vfs_mount_tmpfs_in_ns(const char *path, struct mnt_namespace *ns);
bool vfs_umount_in_ns(const char *path, bool force, struct mnt_namespace *ns);
int vfs_stat_in_ns(const char *path, struct uapi_stat *result,
                   struct vfs_cred cred, struct mnt_namespace *ns);
int vfs_open_in_ns(const char *path, uint32_t flags, uint32_t mode,
                   struct vfs_cred cred, struct mnt_namespace *ns,
                   struct vfs_file **result);
uint32_t vfs_mount_count(void);

/*
 * Rooted forms used by the syscall layer to enforce a process's chroot view.
 * They behave like their unrooted counterparts with the resolution anchor
 * taken from *root (NULL means the current mount-namespace root).
 */
int vfs_open_at(const char *path, uint32_t flags, uint32_t mode,
                struct vfs_cred cred, const struct vfs_root *root,
                struct vfs_file **result);
int vfs_mkdir_at(const char *path, uint32_t mode, struct vfs_cred cred,
                 const struct vfs_root *root);
int vfs_rmdir_at(const char *path, struct vfs_cred cred,
                 const struct vfs_root *root);
int vfs_unlink_at(const char *path, struct vfs_cred cred,
                  const struct vfs_root *root);
int vfs_rename_at(const char *old_path, const char *new_path,
                  struct vfs_cred cred, const struct vfs_root *root);
int vfs_truncate_at(const char *path, uint64_t size, struct vfs_cred cred,
                    const struct vfs_root *root);
int vfs_stat_at(const char *path, struct uapi_stat *result,
                struct vfs_cred cred, const struct vfs_root *root);
int vfs_chmod_at(const char *path, uint32_t mode, struct vfs_cred cred,
                 const struct vfs_root *root);
bool vfs_mount_tmpfs_at(const char *path, const struct vfs_root *root);
bool vfs_mount_kfs_at(const char *path, struct block_device *device,
                      const struct vfs_root *root);
bool vfs_umount_at(const char *path, bool force, const struct vfs_root *root);

/*
 * Resolve path to a pinned directory dentry suitable for use as a chroot
 * root. On success the caller owns one dentry reference and must release it
 * with vfs_dentry_put().
 */
int vfs_chroot_at(const char *path, struct vfs_cred cred,
                  const struct vfs_root *base, struct vfs_dentry **result);
void vfs_dentry_ref(struct vfs_dentry *dentry);
void vfs_dentry_put(struct vfs_dentry *dentry);

/* Unpack a newc cpio image into ns's root, returning 0 or a negative error. */
int vfs_unpack_cpio_in_ns(struct mnt_namespace *ns, const void *data,
                          size_t size);

/* Validate a newc cpio image without creating files. */
bool vfs_cpio_validate(const void *data, size_t size);

int vfs_open(const char *path, uint32_t flags, uint32_t mode,
             struct vfs_cred cred, struct vfs_file **result);
void vfs_file_ref(struct vfs_file *file);
void vfs_file_put(struct vfs_file *file);
long vfs_read(struct vfs_file *file, uint64_t offset, void *buffer,
              size_t length);
long vfs_write(struct vfs_file *file, uint64_t offset, const void *buffer,
               size_t length);
uint64_t vfs_file_size(struct vfs_file *file);
uint64_t vfs_file_capacity(struct vfs_file *file);
struct vm_file *vfs_file_cache(struct vfs_file *file);
bool vfs_file_reserve(struct vfs_file *file, uint64_t size);
int vfs_file_truncate(struct vfs_file *file, uint64_t size);
int vfs_fsync(struct vfs_file *file);
int vfs_getdents(struct vfs_file *file, void *buffer, size_t length);

int vfs_mkdir(const char *path, uint32_t mode, struct vfs_cred cred);
int vfs_rmdir(const char *path, struct vfs_cred cred);
int vfs_unlink(const char *path, struct vfs_cred cred);
int vfs_rename(const char *old_path, const char *new_path,
               struct vfs_cred cred);
int vfs_truncate(const char *path, uint64_t size, struct vfs_cred cred);
int vfs_stat(const char *path, struct uapi_stat *result,
             struct vfs_cred cred);
int vfs_fstat(struct vfs_file *file, struct uapi_stat *result);
int vfs_chmod(const char *path, uint32_t mode, struct vfs_cred cred);

bool vfs_permission(const struct vfs_inode *inode, uint32_t mask,
                    struct vfs_cred cred);
/*
 * Mode-only permission check for callers that already hold a stat result
 * rather than an inode reference (M47 execve uses it to enforce the execute
 * bit before reading an image).
 */
bool vfs_permission_mode(uint32_t mode, uint32_t owner, uint32_t group,
                         uint32_t mask, struct vfs_cred cred);

/* FS implementations run under the VFS lock and use these helpers. */
uint64_t vfs_lock_irqsave(void);
void vfs_unlock_irqrestore(uint64_t flags);
struct vfs_superblock *vfs_superblock_alloc_locked(const char *type,
                                                   const struct vfs_superblock_ops *ops,
                                                   struct block_device *device);
void vfs_superblock_free_locked(struct vfs_superblock *superblock);
void vfs_superblock_ref_locked(struct vfs_superblock *superblock);
void vfs_superblock_put_locked(struct vfs_superblock *superblock);
struct vfs_inode *vfs_inode_alloc_locked(struct vfs_superblock *superblock,
                                         uint64_t ino, uint32_t mode,
                                         const struct vfs_inode_ops *ops);
void vfs_inode_ref_locked(struct vfs_inode *inode);
void vfs_inode_put_locked(struct vfs_inode *inode);
struct vfs_dentry *vfs_dentry_alloc_locked(struct vfs_dentry *parent,
                                           const char *name,
                                           struct vfs_inode *inode);
void vfs_dentry_put_locked(struct vfs_dentry *dentry);
int vfs_mount_superblock_locked(struct vfs_superblock *superblock,
                                const char *path);

static inline bool vfs_is_dir(const struct vfs_inode *inode)
{
    return inode != NULL && (inode->mode & UAPI_S_IFMT) == UAPI_S_IFDIR;
}

static inline bool vfs_is_file(const struct vfs_inode *inode)
{
    return inode != NULL && (inode->mode & UAPI_S_IFMT) == UAPI_S_IFREG;
}

#endif /* KERNEL_VFS_H */
