#ifndef KERNEL_TMPFS_H
#define KERNEL_TMPFS_H

#include <stdbool.h>

struct vfs_superblock;

struct vfs_superblock *tmpfs_mount(const char *name);
void tmpfs_unmount(struct vfs_superblock *superblock);

#endif /* KERNEL_TMPFS_H */
