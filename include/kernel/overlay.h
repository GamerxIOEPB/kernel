#ifndef KERNEL_OVERLAY_H
#define KERNEL_OVERLAY_H

#include <stdbool.h>
#include <stdint.h>

#include <kernel/vfs.h>

#define OVERLAY_MAX_LOWER 4u

/*
 * Parsed overlay mount options. lowerdir is the documented colon-separated
 * list; upperdir and workdir name single directories. The parser is
 * deliberately small and rejects unknown, duplicate, or incomplete options
 * instead of guessing.
 */
struct overlay_options {
    char lower[OVERLAY_MAX_LOWER][VFS_MAX_PATH];
    uint32_t lower_count;
    char upper[VFS_MAX_PATH];
    char work[VFS_MAX_PATH];
};

/*
 * Resolved layer roots. upper is layer 0, lowers follow in configured order.
 * The overlay mount takes its own inode and superblock references.
 */
struct overlay_layers {
    struct vfs_inode *upper;
    struct vfs_inode *lower[OVERLAY_MAX_LOWER];
    uint32_t lower_count;
};

int overlay_parse_options(const char *text, struct overlay_options *result);
struct vfs_superblock *overlay_mount(const struct overlay_layers *layers);

#endif /* KERNEL_OVERLAY_H */
