#ifndef KERNEL_KFS_H
#define KERNEL_KFS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KFS_BLOCK_SIZE 4096u
#define KFS_SECTORS_PER_BLOCK (KFS_BLOCK_SIZE / 512u)
#define KFS_MAX_BLOCKS 4096u
#define KFS_MAX_INODES 256u
#define KFS_INODE_SIZE 128u
#define KFS_INODES_PER_BLOCK (KFS_BLOCK_SIZE / KFS_INODE_SIZE)
#define KFS_INODE_TABLE_BLOCKS (KFS_MAX_INODES / KFS_INODES_PER_BLOCK)
#define KFS_JOURNAL_START 12u
#define KFS_JOURNAL_BLOCKS 32u
#define KFS_DATA_START (KFS_JOURNAL_START + KFS_JOURNAL_BLOCKS)
#define KFS_MIN_BLOCKS (KFS_DATA_START + 16u)
#define KFS_TXN_MAX 12u

struct block_device;
struct vfs_superblock;

struct kfs_fsck_report {
    uint32_t errors;
    uint32_t fixed;
    uint32_t blocks_fixed;
    uint32_t inodes_fixed;
    uint32_t journal_replayed;
    uint32_t free_blocks;
    uint32_t free_inodes;
};

struct kfs_stats {
    uint64_t formats;
    uint64_t mounts;
    uint64_t umounts;
    uint64_t transactions;
    uint64_t journal_replays;
    uint64_t fsck_runs;
    uint64_t fsck_fixed;
};

bool kfs_is_formatted(struct block_device *device);
bool kfs_format(struct block_device *device);
bool kfs_mount(struct block_device *device,
               struct vfs_superblock **superblock);
void kfs_unmount(struct vfs_superblock *superblock);
bool kfs_fsck(struct block_device *device, struct kfs_fsck_report *report);
bool kfs_superblock_magic(struct block_device *device, char magic[8]);

/*
 * Validate a serialized KFS superblock without a block device. Used by the
 * M53 parser seeds and the FUZZ=1 boot replay.
 */
bool kfs_validate_superblock(const void *data, size_t size);

/* Versions used by the VFS while it already owns the VFS lock. */
bool kfs_is_formatted_locked(struct block_device *device);
bool kfs_format_locked(struct block_device *device);
bool kfs_mount_locked(struct block_device *device,
                      struct vfs_superblock **superblock);
bool kfs_fsck_locked(struct block_device *device,
                     struct kfs_fsck_report *report);

const struct kfs_stats *kfs_get_stats(void);
uint32_t kfs_block_size(void);

/* Executable crash-consistency hooks used by the M7 self-tests. */
void kfs_test_set_crash_after_commit(bool enabled);
bool kfs_test_corrupt_block_bitmap(struct block_device *device);

#endif /* KERNEL_KFS_H */
