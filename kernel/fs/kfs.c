#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/block.h>
#include <kernel/kfs.h>
#include <kernel/log.h>
#include <kernel/string.h>
#include <kernel/timer.h>
#include <kernel/vfs.h>

#define KFS_MAGIC "KFS1M7"
#define KFS_MAGIC_SIZE 8u
#define KFS_MAGIC_BYTES 6u
static const char kfs_magic[KFS_MAGIC_SIZE] = {'K', 'F', 'S', '1',
                                               'M', '7', 0,   0};
#define KFS_VERSION 1u
#define KFS_BLOCK_BITMAP_BLOCK 2u
#define KFS_INODE_BITMAP_BLOCK 3u
#define KFS_INODE_TABLE_BLOCK 4u
#define KFS_ROOT_INO 1u
#define KFS_INODE_MAGIC 0x4B465349u
#define KFS_DIRENT_SIZE 64u
#define KFS_DIRENT_NAME 56u
#define KFS_BITMAP_BYTES (KFS_MAX_BLOCKS / 8u)
#define KFS_INODE_BITMAP_BYTES (KFS_MAX_INODES / 8u)
#define KFS_MAX_MOUNTS 4u
#define KFS_DIRECT_BLOCKS 12u
#define KFS_INDIRECT_ENTRIES (KFS_BLOCK_SIZE / 4u)
#define KFS_MAX_FILE_BLOCKS (KFS_DIRECT_BLOCKS + KFS_INDIRECT_ENTRIES)
#define KFS_JOURNAL_MAGIC "KFSJDSC1"
#define KFS_COMMIT_MAGIC "KFSJCMT1"

struct kfs_disk_superblock {
    char magic[8];
    uint32_t version;
    uint32_t block_size;
    uint32_t total_blocks;
    uint32_t data_start;
    uint32_t inode_count;
    uint32_t inode_table_block;
    uint32_t block_bitmap_block;
    uint32_t inode_bitmap_block;
    uint32_t journal_start;
    uint32_t journal_blocks;
    uint32_t root_inode;
    uint64_t generation;
    uint32_t flags;
    uint32_t checksum;
    uint8_t reserved[64];
};

struct kfs_disk_inode {
    uint32_t magic;
    uint16_t mode;
    uint16_t uid;
    uint16_t gid;
    uint16_t nlink;
    uint64_t size;
    uint32_t atime;
    uint32_t mtime;
    uint32_t ctime;
    uint32_t flags;
    uint32_t direct[KFS_DIRECT_BLOCKS];
    uint32_t indirect;
    uint32_t double_indirect;
    uint32_t generation;
    uint32_t blocks;
    uint32_t checksum;
    uint8_t reserved[24];
} __attribute__((packed));

struct kfs_disk_dirent {
    uint32_t ino;
    uint8_t type;
    uint8_t name_len;
    uint16_t reserved;
    char name[KFS_DIRENT_NAME];
};

struct kfs_journal_descriptor {
    char magic[8];
    uint64_t sequence;
    uint32_t count;
    uint32_t checksum;
    uint32_t target[KFS_TXN_MAX];
    uint32_t data_checksum[KFS_TXN_MAX];
};

struct kfs_journal_commit {
    char magic[8];
    uint64_t sequence;
    uint32_t count;
    uint32_t checksum;
};

struct kfs_inode_info {
    bool used;
    struct vfs_inode *vfs;
    uint32_t ino;
    uint32_t nlink;
    uint64_t size;
    uint32_t mtime;
    uint32_t ctime;
    uint32_t direct[KFS_DIRECT_BLOCKS];
    uint32_t indirect;
    uint32_t double_indirect;
    uint32_t flags;
    uint32_t generation;
    uint32_t blocks;
};

struct kfs_mount {
    bool used;
    struct block_device *device;
    struct vfs_superblock *superblock;
    struct kfs_disk_superblock super;
    uint8_t block_bitmap[KFS_BITMAP_BYTES];
    uint8_t inode_bitmap[KFS_INODE_BITMAP_BYTES];
    uint64_t sequence;
    bool crash_pending;
    struct kfs_inode_info inodes[KFS_MAX_INODES];
};

struct kfs_transaction {
    bool active;
    uint32_t count;
    uint32_t block[KFS_TXN_MAX];
    uint8_t data[KFS_TXN_MAX][KFS_BLOCK_SIZE];
};

_Static_assert(sizeof(struct kfs_disk_inode) == KFS_INODE_SIZE,
               "KFS inode must stay 128 bytes");
_Static_assert(sizeof(struct kfs_disk_dirent) == KFS_DIRENT_SIZE,
               "KFS directory entry must stay 64 bytes");
_Static_assert(sizeof(struct kfs_journal_descriptor) <= KFS_BLOCK_SIZE,
               "KFS journal descriptor must fit a block");
_Static_assert(sizeof(struct kfs_journal_commit) <= KFS_BLOCK_SIZE,
               "KFS journal commit must fit a block");

static struct kfs_mount mounts[KFS_MAX_MOUNTS];
static struct kfs_transaction transaction;
static struct kfs_stats statistics;
static uint8_t scratch_a[KFS_BLOCK_SIZE];
static uint8_t scratch_b[KFS_BLOCK_SIZE];
static uint8_t scratch_c[KFS_BLOCK_SIZE];
static uint8_t zero_block[KFS_BLOCK_SIZE];
static uint8_t fsck_block_used[KFS_BITMAP_BYTES];
static uint8_t fsck_inode_used[KFS_INODE_BITMAP_BYTES];
static uint16_t fsck_links[KFS_MAX_INODES];
static bool crash_after_commit;
static const struct vfs_inode_ops kfs_inode_ops;
static const struct vfs_superblock_ops kfs_superblock_ops;
static bool kfs_txn_commit(struct kfs_mount *mount);

static uint64_t kfs_now(void)
{
    return clock_monotonic_ns() / 1000000000ull;
}

static uint32_t kfs_checksum(const void *data, size_t length)
{
    const uint8_t *bytes = data;
    uint32_t hash = 2166136261u;

    for (size_t i = 0; i < length; i++) {
        hash ^= bytes[i];
        hash *= 16777619u;
    }
    return hash;
}

static bool kfs_read_block(struct kfs_mount *mount, uint32_t block,
                           void *buffer)
{
    if (mount == NULL || mount->device == NULL ||
        block >= mount->super.total_blocks) {
        return false;
    }
    return block_read(mount->device,
                      (uint64_t)block * KFS_SECTORS_PER_BLOCK,
                      KFS_SECTORS_PER_BLOCK, buffer);
}

static bool kfs_write_block(struct kfs_mount *mount, uint32_t block,
                            const void *buffer)
{
    if (mount == NULL || mount->device == NULL ||
        block >= mount->super.total_blocks) {
        return false;
    }
    return block_write(mount->device,
                       (uint64_t)block * KFS_SECTORS_PER_BLOCK,
                       KFS_SECTORS_PER_BLOCK, buffer);
}

static bool kfs_write_zero(struct kfs_mount *mount, uint32_t block)
{
    return kfs_write_block(mount, block, zero_block);
}

static bool kfs_superblock_valid(const struct kfs_disk_superblock *superblock,
                                 uint64_t device_blocks)
{
    struct kfs_disk_superblock copy;
    uint32_t checksum;

    if (superblock == NULL) {
        return false;
    }
    copy = *superblock;
    checksum = copy.checksum;
    copy.checksum = 0;
    if (checksum != kfs_checksum(&copy, sizeof(copy))) {
        return false;
    }
    if (memcmp(superblock->magic, kfs_magic, KFS_MAGIC_SIZE) != 0) {
        return false;
    }
    if (superblock->version != KFS_VERSION ||
        superblock->block_size != KFS_BLOCK_SIZE) {
        return false;
    }
    if (superblock->total_blocks < KFS_MIN_BLOCKS ||
        superblock->total_blocks > KFS_MAX_BLOCKS ||
        superblock->total_blocks > device_blocks) {
        return false;
    }
    if (superblock->data_start != KFS_DATA_START ||
        superblock->inode_count != KFS_MAX_INODES ||
        superblock->inode_table_block != KFS_INODE_TABLE_BLOCK ||
        superblock->block_bitmap_block != KFS_BLOCK_BITMAP_BLOCK ||
        superblock->inode_bitmap_block != KFS_INODE_BITMAP_BLOCK ||
        superblock->journal_start != KFS_JOURNAL_START ||
        superblock->journal_blocks != KFS_JOURNAL_BLOCKS ||
        superblock->root_inode != KFS_ROOT_INO) {
        return false;
    }
    return true;
}

bool kfs_validate_superblock(const void *data, size_t size)
{
    struct kfs_disk_superblock superblock;

    if (data == NULL || size < sizeof(superblock)) {
        return false;
    }
    memcpy(&superblock, data, sizeof(superblock));
    return kfs_superblock_valid(&superblock, KFS_MAX_BLOCKS);
}

static bool kfs_read_superblock(struct block_device *device,
                                struct kfs_disk_superblock *superblock)
{
    struct kfs_mount temporary;
    uint64_t device_blocks;

    if (device == NULL || superblock == NULL || device->sectors == 0) {
        return false;
    }
    device_blocks = device->sectors / KFS_SECTORS_PER_BLOCK;
    memset(&temporary, 0, sizeof(temporary));
    temporary.device = device;
    temporary.super.total_blocks = (uint32_t)(device_blocks > KFS_MAX_BLOCKS
                                                  ? KFS_MAX_BLOCKS
                                                  : device_blocks);
    if (!kfs_read_block(&temporary, 0, scratch_c)) {
        return false;
    }
    memcpy(superblock, scratch_c, sizeof(*superblock));
    if (kfs_superblock_valid(superblock, device_blocks)) {
        return true;
    }
    if (!kfs_read_block(&temporary, 1, scratch_c)) {
        return false;
    }
    memcpy(superblock, scratch_c, sizeof(*superblock));
    return kfs_superblock_valid(superblock, device_blocks);
}

static bool kfs_inode_valid(const struct kfs_disk_inode *raw)
{
    struct kfs_disk_inode copy;
    uint32_t checksum;

    if (raw == NULL || raw->magic != KFS_INODE_MAGIC) {
        return false;
    }
    copy = *raw;
    checksum = copy.checksum;
    copy.checksum = 0;
    if (checksum != kfs_checksum(&copy, sizeof(copy))) {
        return false;
    }
    uint32_t type = raw->mode & UAPI_S_IFMT;

    return type == UAPI_S_IFREG || type == UAPI_S_IFDIR;
}

static void kfs_inode_seal(struct kfs_disk_inode *raw)
{
    raw->checksum = 0;
    raw->checksum = kfs_checksum(raw, sizeof(*raw));
}

static uint32_t kfs_inode_block(uint32_t ino)
{
    return KFS_INODE_TABLE_BLOCK +
           (ino * KFS_INODE_SIZE) / KFS_BLOCK_SIZE;
}

static uint32_t kfs_inode_offset(uint32_t ino)
{
    return (ino * KFS_INODE_SIZE) % KFS_BLOCK_SIZE;
}

static bool kfs_read_inode_disk(struct kfs_mount *mount, uint32_t ino,
                                struct kfs_disk_inode *raw)
{
    if (mount == NULL || raw == NULL || ino == 0 ||
        ino >= mount->super.inode_count) {
        return false;
    }
    if (!kfs_read_block(mount, kfs_inode_block(ino), scratch_c)) {
        return false;
    }
    memcpy(raw, scratch_c + kfs_inode_offset(ino), sizeof(*raw));
    return true;
}

static bool kfs_write_inode_disk(struct kfs_mount *mount, uint32_t ino,
                                 const struct kfs_disk_inode *raw)
{
    if (mount == NULL || raw == NULL || ino == 0 ||
        ino >= mount->super.inode_count) {
        return false;
    }
    if (!kfs_read_block(mount, kfs_inode_block(ino), scratch_c)) {
        return false;
    }
    memcpy(scratch_c + kfs_inode_offset(ino), raw, sizeof(*raw));
    return kfs_write_block(mount, kfs_inode_block(ino), scratch_c);
}

static bool kfs_block_used(const struct kfs_mount *mount, uint32_t block)
{
    if (mount == NULL || block >= mount->super.total_blocks) {
        return false;
    }
    return (mount->block_bitmap[block / 8u] &
            (uint8_t)(1u << (block % 8u))) != 0;
}

static void kfs_block_set(struct kfs_mount *mount, uint32_t block, bool used)
{
    if (mount == NULL || block >= mount->super.total_blocks) {
        return;
    }
    if (used) {
        mount->block_bitmap[block / 8u] |=
            (uint8_t)(1u << (block % 8u));
    } else {
        mount->block_bitmap[block / 8u] &=
            (uint8_t)~(1u << (block % 8u));
    }
}

static bool kfs_inode_used(const struct kfs_mount *mount, uint32_t ino)
{
    if (mount == NULL || ino == 0 || ino >= mount->super.inode_count) {
        return false;
    }
    return (mount->inode_bitmap[ino / 8u] &
            (uint8_t)(1u << (ino % 8u))) != 0;
}

static void kfs_inode_set(struct kfs_mount *mount, uint32_t ino, bool used)
{
    if (mount == NULL || ino == 0 || ino >= mount->super.inode_count) {
        return;
    }
    if (used) {
        mount->inode_bitmap[ino / 8u] |=
            (uint8_t)(1u << (ino % 8u));
    } else {
        mount->inode_bitmap[ino / 8u] &=
            (uint8_t)~(1u << (ino % 8u));
    }
}

static void kfs_txn_begin(void)
{
    transaction.active = true;
    transaction.count = 0;
}

static void kfs_txn_abort(void)
{
    transaction.active = false;
    transaction.count = 0;
}

static uint8_t *kfs_txn_get(struct kfs_mount *mount, uint32_t block)
{
    if (!transaction.active || mount == NULL ||
        block >= mount->super.total_blocks) {
        return NULL;
    }
    for (uint32_t i = 0; i < transaction.count; i++) {
        if (transaction.block[i] == block) {
            return transaction.data[i];
        }
    }
    if (transaction.count >= KFS_TXN_MAX) {
        return NULL;
    }
    uint32_t index = transaction.count;

    if (!kfs_read_block(mount, block, transaction.data[index])) {
        return NULL;
    }
    transaction.block[index] = block;
    transaction.count++;
    return transaction.data[index];
}

static bool kfs_stage_bitmaps(struct kfs_mount *mount)
{
    uint8_t *buffer = kfs_txn_get(mount, KFS_BLOCK_BITMAP_BLOCK);

    if (buffer == NULL) {
        return false;
    }
    memset(buffer, 0, KFS_BLOCK_SIZE);
    memcpy(buffer, mount->block_bitmap, KFS_BITMAP_BYTES);

    buffer = kfs_txn_get(mount, KFS_INODE_BITMAP_BLOCK);
    if (buffer == NULL) {
        return false;
    }
    memset(buffer, 0, KFS_BLOCK_SIZE);
    memcpy(buffer, mount->inode_bitmap, KFS_INODE_BITMAP_BYTES);
    return true;
}

static bool kfs_stage_inode_raw(struct kfs_mount *mount, uint32_t ino,
                                const struct kfs_disk_inode *raw)
{
    uint8_t *buffer = kfs_txn_get(mount, kfs_inode_block(ino));

    if (buffer == NULL) {
        return false;
    }
    memcpy(buffer + kfs_inode_offset(ino), raw, sizeof(*raw));
    return true;
}

static void kfs_encode_inode(struct vfs_inode *inode,
                             struct kfs_disk_inode *raw)
{
    struct kfs_inode_info *info = inode->private_data;

    memset(raw, 0, sizeof(*raw));
    raw->magic = KFS_INODE_MAGIC;
    raw->mode = (uint16_t)inode->mode;
    raw->uid = (uint16_t)inode->uid;
    raw->gid = (uint16_t)inode->gid;
    raw->nlink = (uint16_t)inode->nlink;
    raw->size = inode->size;
    raw->atime = (uint32_t)inode->atime;
    raw->mtime = (uint32_t)inode->mtime;
    raw->ctime = (uint32_t)inode->ctime;
    raw->blocks = (uint32_t)inode->blocks;
    if (info != NULL) {
        raw->flags = info->flags;
        raw->generation = info->generation;
        raw->indirect = info->indirect;
        raw->double_indirect = info->double_indirect;
        memcpy(raw->direct, info->direct, sizeof(raw->direct));
    }
    kfs_inode_seal(raw);
}

static bool kfs_stage_inode(struct kfs_mount *mount, struct vfs_inode *inode)
{
    struct kfs_disk_inode raw;

    kfs_encode_inode(inode, &raw);
    return kfs_stage_inode_raw(mount, (uint32_t)inode->ino, &raw);
}

static uint32_t kfs_alloc_block(struct kfs_mount *mount)
{
    for (uint32_t block = mount->super.data_start;
         block < mount->super.total_blocks; block++) {
        if (kfs_block_used(mount, block)) {
            continue;
        }
        kfs_block_set(mount, block, true);
        if (!kfs_write_zero(mount, block)) {
            kfs_block_set(mount, block, false);
            return 0;
        }
        return block;
    }
    return 0;
}

static void kfs_free_block(struct kfs_mount *mount, uint32_t block)
{
    if (block >= mount->super.data_start) {
        kfs_block_set(mount, block, false);
    }
}

static uint32_t kfs_alloc_inode(struct kfs_mount *mount)
{
    for (uint32_t ino = 1; ino < mount->super.inode_count; ino++) {
        if (!kfs_inode_used(mount, ino)) {
            kfs_inode_set(mount, ino, true);
            return ino;
        }
    }
    return 0;
}

static void kfs_free_inode(struct kfs_mount *mount, uint32_t ino)
{
    kfs_inode_set(mount, ino, false);
}

static uint32_t kfs_get_block_read(struct kfs_mount *mount,
                                   const struct kfs_inode_info *info,
                                   uint32_t index)
{
    uint32_t indirect_index;

    if (info == NULL) {
        return 0;
    }
    if (index < KFS_DIRECT_BLOCKS) {
        return info->direct[index];
    }
    indirect_index = index - KFS_DIRECT_BLOCKS;
    if (indirect_index >= KFS_INDIRECT_ENTRIES || info->indirect == 0) {
        return 0;
    }
    if (!kfs_read_block(mount, info->indirect, scratch_b)) {
        return 0;
    }
    const uint32_t *entries = (const uint32_t *)scratch_b;

    return entries[indirect_index];
}

static uint32_t kfs_get_block_write(struct kfs_mount *mount,
                                    struct kfs_inode_info *info,
                                    uint32_t index, bool *is_new)
{
    uint32_t indirect_index;

    if (is_new != NULL) {
        *is_new = false;
    }
    if (info == NULL) {
        return 0;
    }
    if (index < KFS_DIRECT_BLOCKS) {
        if (info->direct[index] == 0) {
            uint32_t block = kfs_alloc_block(mount);

            if (block == 0) {
                return 0;
            }
            info->direct[index] = block;
            if (is_new != NULL) {
                *is_new = true;
            }
        }
        return info->direct[index];
    }
    indirect_index = index - KFS_DIRECT_BLOCKS;
    if (indirect_index >= KFS_INDIRECT_ENTRIES) {
        return 0;
    }
    if (info->indirect == 0) {
        uint32_t block = kfs_alloc_block(mount);

        if (block == 0) {
            return 0;
        }
        info->indirect = block;
    }
    uint8_t *buffer = kfs_txn_get(mount, info->indirect);

    if (buffer == NULL) {
        return 0;
    }
    uint32_t *entries = (uint32_t *)buffer;

    if (entries[indirect_index] == 0) {
        uint32_t block = kfs_alloc_block(mount);

        if (block == 0) {
            return 0;
        }
        entries[indirect_index] = block;
        if (is_new != NULL) {
            *is_new = true;
        }
    }
    return entries[indirect_index];
}

static uint32_t kfs_raw_get_block(struct kfs_mount *mount,
                                  const struct kfs_disk_inode *raw,
                                  uint32_t index)
{
    uint32_t indirect_index;

    if (index < KFS_DIRECT_BLOCKS) {
        return raw->direct[index];
    }
    indirect_index = index - KFS_DIRECT_BLOCKS;
    if (indirect_index >= KFS_INDIRECT_ENTRIES || raw->indirect == 0) {
        return 0;
    }
    if (!kfs_read_block(mount, raw->indirect, scratch_b)) {
        return 0;
    }
    const uint32_t *entries = (const uint32_t *)scratch_b;

    return entries[indirect_index];
}

static uint32_t kfs_block_count_for_size(uint64_t size)
{
    return (uint32_t)((size + KFS_BLOCK_SIZE - 1u) / KFS_BLOCK_SIZE);
}

static void kfs_free_inode_data(struct kfs_mount *mount,
                                struct kfs_inode_info *info)
{
    uint32_t count = kfs_block_count_for_size(info->size);

    for (uint32_t index = 0; index < count; index++) {
        uint32_t block = kfs_get_block_read(mount, info, index);

        if (block != 0) {
            kfs_free_block(mount, block);
        }
    }
    if (info->indirect != 0) {
        if (kfs_read_block(mount, info->indirect, scratch_b)) {
            const uint32_t *entries = (const uint32_t *)scratch_b;

            for (uint32_t i = 0; i < KFS_INDIRECT_ENTRIES; i++) {
                if (entries[i] != 0) {
                    kfs_free_block(mount, entries[i]);
                }
            }
        }
        kfs_free_block(mount, info->indirect);
        info->indirect = 0;
    }
    memset(info->direct, 0, sizeof(info->direct));
    info->double_indirect = 0;
    info->blocks = 0;
    info->size = 0;
}

static void kfs_shrink_blocks(struct kfs_mount *mount,
                              struct kfs_inode_info *info,
                              uint64_t new_size)
{
    uint32_t old_count = kfs_block_count_for_size(info->size);
    uint32_t new_count = kfs_block_count_for_size(new_size);

    for (uint32_t index = new_count; index < old_count; index++) {
        uint32_t block = kfs_get_block_read(mount, info, index);

        if (block != 0) {
            kfs_free_block(mount, block);
        }
    }
    if (info->indirect != 0) {
        uint32_t keep = new_count > KFS_DIRECT_BLOCKS
                            ? new_count - KFS_DIRECT_BLOCKS
                            : 0;

        if (keep > KFS_INDIRECT_ENTRIES) {
            keep = KFS_INDIRECT_ENTRIES;
        }
        if (kfs_read_block(mount, info->indirect, scratch_b)) {
            const uint32_t *entries = (const uint32_t *)scratch_b;

            for (uint32_t i = keep; i < KFS_INDIRECT_ENTRIES; i++) {
                if (entries[i] != 0) {
                    kfs_free_block(mount, entries[i]);
                }
            }
        }
        if (keep == 0) {
            kfs_free_block(mount, info->indirect);
            info->indirect = 0;
        } else {
            uint8_t *buffer = kfs_txn_get(mount, info->indirect);

            if (buffer != NULL) {
                uint32_t *entries = (uint32_t *)buffer;

                for (uint32_t i = keep; i < KFS_INDIRECT_ENTRIES; i++) {
                    entries[i] = 0;
                }
            }
        }
    }
    if (new_size != 0 && (new_size % KFS_BLOCK_SIZE) != 0) {
        uint32_t index = (uint32_t)(new_size / KFS_BLOCK_SIZE);
        uint32_t block = kfs_get_block_read(mount, info, index);

        if (block != 0 &&
            kfs_read_block(mount, block, scratch_a)) {
            memset(scratch_a + (new_size % KFS_BLOCK_SIZE), 0,
                   (size_t)(KFS_BLOCK_SIZE - (new_size % KFS_BLOCK_SIZE)));
            (void)kfs_write_block(mount, block, scratch_a);
        }
    }
    info->size = new_size;
    info->blocks = new_count + (info->indirect != 0 ? 1u : 0u);
}

static int kfs_dir_find(struct kfs_mount *mount,
                        struct kfs_inode_info *directory, const char *name,
                        uint32_t *ino, uint32_t *type)
{
    uint32_t blocks = kfs_block_count_for_size(directory->size);

    for (uint32_t index = 0; index < blocks; index++) {
        uint32_t block = kfs_get_block_read(mount, directory, index);

        if (block == 0 || !kfs_read_block(mount, block, scratch_a)) {
            continue;
        }
        for (uint32_t slot = 0; slot < KFS_BLOCK_SIZE / KFS_DIRENT_SIZE;
             slot++) {
            const struct kfs_disk_dirent *entry =
                (const struct kfs_disk_dirent *)(scratch_a +
                                                 slot * KFS_DIRENT_SIZE);

            if (entry->ino == 0 || entry->name_len == 0 ||
                entry->name_len >= KFS_DIRENT_NAME) {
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
    }
    return -UAPI_ENOENT;
}

static int kfs_dir_add(struct kfs_mount *mount, struct vfs_inode *directory,
                       struct kfs_inode_info *info, const char *name,
                       uint32_t ino, uint32_t type)
{
    size_t length = strlen(name);
    uint32_t blocks = kfs_block_count_for_size(info->size);

    if (length == 0 || length >= KFS_DIRENT_NAME) {
        return -UAPI_ENAMETOOLONG;
    }
    for (uint32_t index = 0; index < blocks; index++) {
        uint32_t block = kfs_get_block_read(mount, info, index);
        uint8_t *buffer;

        if (block == 0) {
            continue;
        }
        buffer = kfs_txn_get(mount, block);
        if (buffer == NULL) {
            return -UAPI_ENOMEM;
        }
        for (uint32_t slot = 0; slot < KFS_BLOCK_SIZE / KFS_DIRENT_SIZE;
             slot++) {
            struct kfs_disk_dirent *entry =
                (struct kfs_disk_dirent *)(buffer + slot * KFS_DIRENT_SIZE);

            if (entry->ino != 0) {
                continue;
            }
            memset(entry, 0, sizeof(*entry));
            entry->ino = ino;
            entry->type = (uint8_t)type;
            entry->name_len = (uint8_t)length;
            memcpy(entry->name, name, length + 1u);
            directory->mtime = kfs_now();
            directory->ctime = directory->mtime;
            info->mtime = directory->mtime;
            return 0;
        }
    }

    uint32_t block = kfs_alloc_block(mount);
    uint8_t *buffer;

    if (block == 0) {
        return -UAPI_ENOSPC;
    }
    buffer = kfs_txn_get(mount, block);
    if (buffer == NULL) {
        return -UAPI_ENOMEM;
    }
    memset(buffer, 0, KFS_BLOCK_SIZE);
    struct kfs_disk_dirent *entry = (struct kfs_disk_dirent *)buffer;

    entry->ino = ino;
    entry->type = (uint8_t)type;
    entry->name_len = (uint8_t)length;
    memcpy(entry->name, name, length + 1u);
    info->size += KFS_BLOCK_SIZE;
    info->blocks++;
    directory->size = info->size;
    directory->blocks = info->blocks;
    directory->mtime = kfs_now();
    directory->ctime = directory->mtime;
    info->mtime = directory->mtime;
    return 0;
}

static int kfs_dir_remove(struct kfs_mount *mount,
                          struct vfs_inode *directory,
                          struct kfs_inode_info *info, const char *name)
{
    uint32_t blocks = kfs_block_count_for_size(info->size);

    for (uint32_t index = 0; index < blocks; index++) {
        uint32_t block = kfs_get_block_read(mount, info, index);
        uint8_t *buffer;

        if (block == 0) {
            continue;
        }
        buffer = kfs_txn_get(mount, block);
        if (buffer == NULL) {
            return -UAPI_ENOMEM;
        }
        for (uint32_t slot = 0; slot < KFS_BLOCK_SIZE / KFS_DIRENT_SIZE;
             slot++) {
            struct kfs_disk_dirent *entry =
                (struct kfs_disk_dirent *)(buffer + slot * KFS_DIRENT_SIZE);

            if (entry->ino == 0 || entry->name_len == 0) {
                continue;
            }
            if (strcmp(entry->name, name) == 0) {
                entry->ino = 0;
                entry->name_len = 0;
                entry->name[0] = '\0';
                directory->mtime = kfs_now();
                directory->ctime = directory->mtime;
                info->mtime = directory->mtime;
                return 0;
            }
        }
    }
    return -UAPI_ENOENT;
}

static bool kfs_dir_empty(struct kfs_mount *mount,
                          struct kfs_inode_info *info)
{
    uint32_t blocks = kfs_block_count_for_size(info->size);

    for (uint32_t index = 0; index < blocks; index++) {
        uint32_t block = kfs_get_block_read(mount, info, index);

        if (block == 0 || !kfs_read_block(mount, block, scratch_a)) {
            continue;
        }
        for (uint32_t slot = 0; slot < KFS_BLOCK_SIZE / KFS_DIRENT_SIZE;
             slot++) {
            const struct kfs_disk_dirent *entry =
                (const struct kfs_disk_dirent *)(scratch_a +
                                                 slot * KFS_DIRENT_SIZE);

            if (entry->ino == 0 || entry->name_len == 0) {
                continue;
            }
            if (strcmp(entry->name, ".") != 0 &&
                strcmp(entry->name, "..") != 0) {
                return false;
            }
        }
    }
    return true;
}

static int kfs_dir_update_dotdot(struct kfs_mount *mount,
                                 struct kfs_inode_info *info,
                                 uint32_t parent_ino)
{
    uint32_t blocks = kfs_block_count_for_size(info->size);

    for (uint32_t index = 0; index < blocks; index++) {
        uint32_t block = kfs_get_block_read(mount, info, index);
        uint8_t *buffer;

        if (block == 0) {
            continue;
        }
        buffer = kfs_txn_get(mount, block);
        if (buffer == NULL) {
            return -UAPI_ENOMEM;
        }
        for (uint32_t slot = 0; slot < KFS_BLOCK_SIZE / KFS_DIRENT_SIZE;
             slot++) {
            struct kfs_disk_dirent *entry =
                (struct kfs_disk_dirent *)(buffer + slot * KFS_DIRENT_SIZE);

            if (entry->ino != 0 && entry->name_len != 0 &&
                strcmp(entry->name, "..") == 0) {
                entry->ino = parent_ino;
                return 0;
            }
        }
    }
    return -UAPI_ENOENT;
}

static struct vfs_inode *kfs_iget_from_raw(struct kfs_mount *mount,
                                           uint32_t ino,
                                           const struct kfs_disk_inode *raw)
{
    struct kfs_inode_info *info;
    struct vfs_inode *inode;

    if (mount == NULL || raw == NULL || !kfs_inode_valid(raw) ||
        ino == 0 || ino >= mount->super.inode_count) {
        return NULL;
    }
    info = &mount->inodes[ino];
    if (info->used && info->vfs != NULL) {
        vfs_inode_ref_locked(info->vfs);
        return info->vfs;
    }
    inode = vfs_inode_alloc_locked(mount->superblock, ino, raw->mode,
                                   &kfs_inode_ops);
    if (inode == NULL) {
        return NULL;
    }
    inode->uid = raw->uid;
    inode->gid = raw->gid;
    inode->nlink = raw->nlink;
    inode->size = raw->size;
    inode->blocks = raw->blocks;
    inode->atime = raw->atime;
    inode->mtime = raw->mtime;
    inode->ctime = raw->ctime;
    inode->private_data = info;

    info->used = true;
    info->vfs = inode;
    info->ino = ino;
    info->nlink = raw->nlink;
    info->size = raw->size;
    info->mtime = raw->mtime;
    info->ctime = raw->ctime;
    info->flags = raw->flags;
    info->generation = raw->generation;
    info->indirect = raw->indirect;
    info->double_indirect = raw->double_indirect;
    info->blocks = raw->blocks;
    memcpy(info->direct, raw->direct, sizeof(info->direct));
    return inode;
}

static struct vfs_inode *kfs_iget(struct kfs_mount *mount, uint32_t ino)
{
    struct kfs_disk_inode raw;

    if (!kfs_read_inode_disk(mount, ino, &raw)) {
        return NULL;
    }
    return kfs_iget_from_raw(mount, ino, &raw);
}

static int kfs_lookup(struct vfs_inode *directory, const char *name,
                      struct vfs_inode **result)
{
    struct kfs_mount *mount;
    struct kfs_inode_info *info = directory->private_data;
    uint32_t ino;
    uint32_t type;

    if (info == NULL || result == NULL || !vfs_is_dir(directory)) {
        return -UAPI_ENOTDIR;
    }
    mount = directory->superblock->private_data;
    if (kfs_dir_find(mount, info, name, &ino, &type) != 0) {
        return -UAPI_ENOENT;
    }
    *result = kfs_iget(mount, ino);
    return *result != NULL ? 0 : -UAPI_EIO;
}

static int kfs_create(struct vfs_inode *directory, const char *name,
                      uint32_t mode, struct vfs_inode **result)
{
    struct kfs_mount *mount;
    struct kfs_inode_info *parent = directory->private_data;
    struct kfs_disk_inode raw;
    uint32_t ino;
    int status;

    if (parent == NULL || result == NULL || !vfs_is_dir(directory)) {
        return -UAPI_ENOTDIR;
    }
    mount = directory->superblock->private_data;
    if (kfs_dir_find(mount, parent, name, NULL, NULL) == 0) {
        return -UAPI_EEXIST;
    }
    kfs_txn_begin();
    ino = kfs_alloc_inode(mount);
    if (ino == 0) {
        kfs_txn_abort();
        return -UAPI_ENOSPC;
    }
    memset(&raw, 0, sizeof(raw));
    raw.magic = KFS_INODE_MAGIC;
    raw.mode = (uint16_t)(UAPI_S_IFREG | (mode & 07777u));
    raw.nlink = 1;
    raw.atime = (uint32_t)kfs_now();
    raw.mtime = raw.atime;
    raw.ctime = raw.atime;
    kfs_inode_seal(&raw);

    status = kfs_dir_add(mount, directory, parent, name, ino, UAPI_DT_FILE);
    if (status == 0 && !kfs_stage_inode_raw(mount, ino, &raw)) {
        status = -UAPI_EIO;
    }
    if (status == 0 && !kfs_stage_inode(mount, directory)) {
        status = -UAPI_EIO;
    }
    if (status == 0 && !kfs_stage_bitmaps(mount)) {
        status = -UAPI_EIO;
    }
    if (status == 0 && !kfs_txn_commit(mount)) {
        status = -UAPI_EIO;
    }
    if (status != 0) {
        kfs_txn_abort();
        kfs_free_inode(mount, ino);
        return status;
    }
    *result = kfs_iget_from_raw(mount, ino, &raw);
    return *result != NULL ? 0 : -UAPI_EIO;
}

static int kfs_mkdir(struct vfs_inode *directory, const char *name,
                     uint32_t mode, struct vfs_inode **result)
{
    struct kfs_mount *mount;
    struct kfs_inode_info *parent = directory->private_data;
    struct kfs_disk_inode raw;
    uint32_t ino;
    uint32_t block;
    int status;

    if (parent == NULL || result == NULL || !vfs_is_dir(directory)) {
        return -UAPI_ENOTDIR;
    }
    mount = directory->superblock->private_data;
    if (kfs_dir_find(mount, parent, name, NULL, NULL) == 0) {
        return -UAPI_EEXIST;
    }
    kfs_txn_begin();
    ino = kfs_alloc_inode(mount);
    block = kfs_alloc_block(mount);
    if (ino == 0 || block == 0) {
        kfs_txn_abort();
        return -UAPI_ENOSPC;
    }
    uint8_t *buffer = kfs_txn_get(mount, block);

    if (buffer == NULL) {
        kfs_txn_abort();
        return -UAPI_EIO;
    }
    memset(buffer, 0, KFS_BLOCK_SIZE);
    struct kfs_disk_dirent *entry = (struct kfs_disk_dirent *)buffer;

    entry->ino = ino;
    entry->type = UAPI_DT_DIR;
    entry->name_len = 1;
    entry->name[0] = '.';
    entry = (struct kfs_disk_dirent *)(buffer + KFS_DIRENT_SIZE);
    entry->ino = (uint32_t)directory->ino;
    entry->type = UAPI_DT_DIR;
    entry->name_len = 2;
    entry->name[0] = '.';
    entry->name[1] = '.';

    memset(&raw, 0, sizeof(raw));
    raw.magic = KFS_INODE_MAGIC;
    raw.mode = (uint16_t)(UAPI_S_IFDIR | (mode & 07777u));
    raw.nlink = 2;
    raw.size = KFS_BLOCK_SIZE;
    raw.blocks = 1;
    raw.direct[0] = block;
    raw.atime = (uint32_t)kfs_now();
    raw.mtime = raw.atime;
    raw.ctime = raw.atime;
    kfs_inode_seal(&raw);

    status = kfs_dir_add(mount, directory, parent, name, ino, UAPI_DT_DIR);
    if (status == 0) {
        parent->nlink++;
        directory->nlink = parent->nlink;
    }
    if (status == 0 && !kfs_stage_inode_raw(mount, ino, &raw)) {
        status = -UAPI_EIO;
    }
    if (status == 0 && !kfs_stage_inode(mount, directory)) {
        status = -UAPI_EIO;
    }
    if (status == 0 && !kfs_stage_bitmaps(mount)) {
        status = -UAPI_EIO;
    }
    if (status == 0 && !kfs_txn_commit(mount)) {
        status = -UAPI_EIO;
    }
    if (status != 0) {
        kfs_txn_abort();
        kfs_free_inode(mount, ino);
        kfs_free_block(mount, block);
        return status;
    }
    *result = kfs_iget_from_raw(mount, ino, &raw);
    return *result != NULL ? 0 : -UAPI_EIO;
}

static int kfs_unlink(struct vfs_inode *directory, const char *name)
{
    struct kfs_mount *mount;
    struct kfs_inode_info *parent = directory->private_data;
    struct kfs_inode_info temporary;
    struct kfs_disk_inode raw;
    uint32_t ino;
    uint32_t type;
    int status;

    if (parent == NULL || !vfs_is_dir(directory)) {
        return -UAPI_ENOTDIR;
    }
    mount = directory->superblock->private_data;
    status = kfs_dir_find(mount, parent, name, &ino, &type);
    if (status != 0) {
        return status;
    }
    if (type == UAPI_DT_DIR) {
        return -UAPI_EISDIR;
    }
    kfs_txn_begin();
    status = kfs_dir_remove(mount, directory, parent, name);
    if (status != 0) {
        kfs_txn_abort();
        return status;
    }
    if (!kfs_read_inode_disk(mount, ino, &raw)) {
        kfs_txn_abort();
        return -UAPI_EIO;
    }
    if (raw.nlink > 0) {
        raw.nlink--;
    }
    if (raw.nlink == 0) {
        memset(&temporary, 0, sizeof(temporary));
        temporary.size = raw.size;
        temporary.indirect = raw.indirect;
        temporary.blocks = raw.blocks;
        memcpy(temporary.direct, raw.direct, sizeof(temporary.direct));
        kfs_free_inode_data(mount, &temporary);
        kfs_free_inode(mount, ino);
        memset(&raw, 0, sizeof(raw));
    } else {
        kfs_inode_seal(&raw);
    }
    struct kfs_inode_info *child = &mount->inodes[ino];

    if (child->used && child->vfs != NULL) {
        if (child->vfs->nlink > 0) {
            child->vfs->nlink--;
        }
        if (child->vfs->nlink == 0) {
            child->vfs->size = 0;
            child->vfs->blocks = 0;
            child->indirect = 0;
            memset(child->direct, 0, sizeof(child->direct));
        }
    }
    if (!kfs_stage_inode_raw(mount, ino, &raw) ||
        !kfs_stage_inode(mount, directory) ||
        !kfs_stage_bitmaps(mount) || !kfs_txn_commit(mount)) {
        kfs_txn_abort();
        return -UAPI_EIO;
    }
    return 0;
}

static int kfs_rmdir(struct vfs_inode *directory, const char *name)
{
    struct kfs_mount *mount;
    struct kfs_inode_info *parent = directory->private_data;
    struct kfs_inode_info temporary;
    struct kfs_disk_inode raw;
    uint32_t ino;
    uint32_t type;
    int status;

    if (parent == NULL || !vfs_is_dir(directory)) {
        return -UAPI_ENOTDIR;
    }
    mount = directory->superblock->private_data;
    status = kfs_dir_find(mount, parent, name, &ino, &type);
    if (status != 0) {
        return status;
    }
    if (type != UAPI_DT_DIR) {
        return -UAPI_ENOTDIR;
    }
    if (!kfs_read_inode_disk(mount, ino, &raw)) {
        return -UAPI_EIO;
    }
    memset(&temporary, 0, sizeof(temporary));
    temporary.size = raw.size;
    temporary.indirect = raw.indirect;
    temporary.blocks = raw.blocks;
    memcpy(temporary.direct, raw.direct, sizeof(temporary.direct));
    if (!kfs_dir_empty(mount, &temporary)) {
        return -UAPI_ENOTEMPTY;
    }
    kfs_txn_begin();
    status = kfs_dir_remove(mount, directory, parent, name);
    if (status != 0) {
        kfs_txn_abort();
        return status;
    }
    kfs_free_inode_data(mount, &temporary);
    kfs_free_inode(mount, ino);
    memset(&raw, 0, sizeof(raw));
    if (parent->nlink > 2) {
        parent->nlink--;
        directory->nlink = parent->nlink;
    }
    if (!kfs_stage_inode_raw(mount, ino, &raw) ||
        !kfs_stage_inode(mount, directory) ||
        !kfs_stage_bitmaps(mount) || !kfs_txn_commit(mount)) {
        kfs_txn_abort();
        return -UAPI_EIO;
    }
    struct kfs_inode_info *child = &mount->inodes[ino];

    if (child->used && child->vfs != NULL) {
        child->vfs->nlink = 0;
        child->vfs->size = 0;
        child->vfs->blocks = 0;
    }
    return 0;
}

static int kfs_rename(struct vfs_inode *old_directory, const char *old_name,
                      struct vfs_inode *new_directory, const char *new_name)
{
    struct kfs_mount *mount;
    struct kfs_inode_info *old_parent = old_directory->private_data;
    struct kfs_inode_info *new_parent = new_directory->private_data;
    uint32_t ino;
    uint32_t type;
    uint32_t new_parent_ino;
    int status;

    if (old_parent == NULL || new_parent == NULL ||
        !vfs_is_dir(old_directory) || !vfs_is_dir(new_directory)) {
        return -UAPI_ENOTDIR;
    }
    mount = old_directory->superblock->private_data;
    status = kfs_dir_find(mount, old_parent, old_name, &ino, &type);
    if (status != 0) {
        return status;
    }
    if (kfs_dir_find(mount, new_parent, new_name, NULL, NULL) == 0) {
        return -UAPI_EEXIST;
    }
    kfs_txn_begin();
    status = kfs_dir_remove(mount, old_directory, old_parent, old_name);
    if (status == 0) {
        status = kfs_dir_add(mount, new_directory, new_parent, new_name, ino,
                             type);
    }
    if (status != 0) {
        kfs_txn_abort();
        return status;
    }
    if (type == UAPI_DT_DIR && old_directory != new_directory) {
        struct vfs_inode *child = kfs_iget(mount, ino);

        if (child == NULL) {
            kfs_txn_abort();
            return -UAPI_EIO;
        }
        struct kfs_inode_info *child_info = child->private_data;

        new_parent_ino = (uint32_t)new_directory->ino;
        status = kfs_dir_update_dotdot(mount, child_info, new_parent_ino);
        if (status == 0) {
            if (old_parent->nlink > 2) {
                old_parent->nlink--;
            }
            new_parent->nlink++;
            old_directory->nlink = old_parent->nlink;
            new_directory->nlink = new_parent->nlink;
            if (!kfs_stage_inode(mount, child)) {
                status = -UAPI_EIO;
            }
        }
        vfs_inode_put_locked(child);
    }
    if (status == 0 && (!kfs_stage_inode(mount, old_directory) ||
                        !kfs_stage_inode(mount, new_directory))) {
        status = -UAPI_EIO;
    }
    if (status == 0 && !kfs_stage_bitmaps(mount)) {
        status = -UAPI_EIO;
    }
    if (status == 0 && !kfs_txn_commit(mount)) {
        status = -UAPI_EIO;
    }
    if (status != 0) {
        kfs_txn_abort();
    }
    return status;
}

static long kfs_read(struct vfs_inode *inode, uint64_t offset, void *buffer,
                     size_t length)
{
    struct kfs_inode_info *info = inode->private_data;
    struct kfs_mount *mount;
    uint8_t *output = buffer;
    size_t done = 0;

    if (info == NULL || buffer == NULL || vfs_is_dir(inode)) {
        return -UAPI_EISDIR;
    }
    if (offset >= inode->size) {
        return 0;
    }
    if (length > inode->size - offset) {
        length = (size_t)(inode->size - offset);
    }
    mount = inode->superblock->private_data;
    while (done < length) {
        uint64_t position = offset + done;
        uint32_t index = (uint32_t)(position / KFS_BLOCK_SIZE);
        uint32_t page_offset = (uint32_t)(position % KFS_BLOCK_SIZE);
        size_t chunk = KFS_BLOCK_SIZE - page_offset;
        uint32_t block;

        if (chunk > length - done) {
            chunk = length - done;
        }
        block = kfs_get_block_read(mount, info, index);
        if (block == 0) {
            memset(output + done, 0, chunk);
        } else {
            if (!kfs_read_block(mount, block, scratch_a)) {
                return done != 0 ? (long)done : -UAPI_EIO;
            }
            memcpy(output + done, scratch_a + page_offset, chunk);
        }
        done += chunk;
    }
    return (long)done;
}

static long kfs_write(struct vfs_inode *inode, uint64_t offset,
                      const void *buffer, size_t length)
{
    struct kfs_inode_info *info = inode->private_data;
    struct kfs_mount *mount;
    const uint8_t *input = buffer;
    uint64_t end;
    size_t done = 0;

    if (info == NULL || buffer == NULL || vfs_is_dir(inode)) {
        return -UAPI_EISDIR;
    }
    if (length == 0) {
        return 0;
    }
    if (offset > UINT64_MAX - length) {
        return -UAPI_EINVAL;
    }
    end = offset + length;
    if (end > (uint64_t)KFS_MAX_FILE_BLOCKS * KFS_BLOCK_SIZE) {
        return -UAPI_ENOSPC;
    }
    mount = inode->superblock->private_data;
    kfs_txn_begin();
    /*
     * A write only replaces the bytes it covers. It must not truncate the
     * tail: callers such as the persistent audit log rewrite a fixed-size
     * header at offset zero after appending entries, and shrinking here
     * would free those entries' blocks. Explicit truncation goes through
     * kfs_truncate().
     */
    while (done < length) {
        uint64_t position = offset + done;
        uint32_t index = (uint32_t)(position / KFS_BLOCK_SIZE);
        uint32_t page_offset = (uint32_t)(position % KFS_BLOCK_SIZE);
        size_t chunk = KFS_BLOCK_SIZE - page_offset;
        bool is_new = false;
        uint32_t block;

        if (chunk > length - done) {
            chunk = length - done;
        }
        block = kfs_get_block_write(mount, info, index, &is_new);
        if (block == 0) {
            kfs_txn_abort();
            return -UAPI_ENOSPC;
        }
        if (!is_new && !kfs_read_block(mount, block, scratch_a)) {
            kfs_txn_abort();
            return -UAPI_EIO;
        }
        if (is_new) {
            memset(scratch_a, 0, KFS_BLOCK_SIZE);
        }
        memcpy(scratch_a + page_offset, input + done, chunk);
        if (!kfs_write_block(mount, block, scratch_a)) {
            kfs_txn_abort();
            return -UAPI_EIO;
        }
        done += chunk;
    }
    if (end > inode->size) {
        inode->size = end;
    }
    info->size = inode->size;
    info->blocks = kfs_block_count_for_size(inode->size) +
                   (info->indirect != 0 ? 1u : 0u);
    inode->blocks = info->blocks;
    if (!kfs_stage_inode(mount, inode) ||
        !kfs_stage_bitmaps(mount) || !kfs_txn_commit(mount)) {
        kfs_txn_abort();
        return -UAPI_EIO;
    }
    return (long)length;
}

static int kfs_truncate(struct vfs_inode *inode, uint64_t size)
{
    struct kfs_inode_info *info = inode->private_data;
    struct kfs_mount *mount;

    if (info == NULL || vfs_is_dir(inode)) {
        return -UAPI_EISDIR;
    }
    if (size > (uint64_t)KFS_MAX_FILE_BLOCKS * KFS_BLOCK_SIZE) {
        return -UAPI_ENOSPC;
    }
    mount = inode->superblock->private_data;
    kfs_txn_begin();
    if (size < inode->size) {
        kfs_shrink_blocks(mount, info, size);
    } else if (size > inode->size) {
        if ((inode->size % KFS_BLOCK_SIZE) != 0) {
            uint32_t index = (uint32_t)(inode->size / KFS_BLOCK_SIZE);
            uint32_t block = kfs_get_block_read(mount, info, index);

            if (block != 0 && kfs_read_block(mount, block, scratch_a)) {
                memset(scratch_a + (inode->size % KFS_BLOCK_SIZE), 0,
                       (size_t)(KFS_BLOCK_SIZE -
                                (inode->size % KFS_BLOCK_SIZE)));
                (void)kfs_write_block(mount, block, scratch_a);
            }
        }
        info->size = size;
    }
    inode->size = size;
    info->size = size;
    info->blocks = kfs_block_count_for_size(size) +
                   (info->indirect != 0 ? 1u : 0u);
    inode->blocks = info->blocks;
    inode->mtime = kfs_now();
    inode->ctime = inode->mtime;
    info->mtime = inode->mtime;
    if (!kfs_stage_inode(mount, inode) ||
        !kfs_stage_bitmaps(mount) || !kfs_txn_commit(mount)) {
        kfs_txn_abort();
        return -UAPI_EIO;
    }
    return 0;
}

static int kfs_readdir(struct vfs_inode *directory, uint32_t index,
                       char *name, size_t name_size, uint64_t *ino,
                       uint32_t *type)
{
    struct kfs_inode_info *info = directory->private_data;
    struct kfs_mount *mount;
    uint32_t blocks;
    uint32_t seen = 0;

    if (info == NULL || name == NULL || ino == NULL || type == NULL ||
        !vfs_is_dir(directory)) {
        return -UAPI_ENOTDIR;
    }
    mount = directory->superblock->private_data;
    blocks = kfs_block_count_for_size(info->size);
    for (uint32_t block_index = 0; block_index < blocks; block_index++) {
        uint32_t block = kfs_get_block_read(mount, info, block_index);

        if (block == 0 || !kfs_read_block(mount, block, scratch_a)) {
            continue;
        }
        for (uint32_t slot = 0; slot < KFS_BLOCK_SIZE / KFS_DIRENT_SIZE;
             slot++) {
            const struct kfs_disk_dirent *entry =
                (const struct kfs_disk_dirent *)(scratch_a +
                                                 slot * KFS_DIRENT_SIZE);

            if (entry->ino == 0 || entry->name_len == 0) {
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
    }
    return 0;
}

static int kfs_setattr(struct vfs_inode *inode)
{
    struct kfs_mount *mount = inode->superblock->private_data;

    kfs_txn_begin();
    if (!kfs_stage_inode(mount, inode) || !kfs_txn_commit(mount)) {
        kfs_txn_abort();
        return -UAPI_EIO;
    }
    return 0;
}

static int kfs_sync(struct vfs_inode *inode)
{
    (void)inode;
    return 0;
}

static void kfs_destroy(struct vfs_inode *inode)
{
    struct kfs_inode_info *info = inode->private_data;

    if (info != NULL) {
        memset(info, 0, sizeof(*info));
    }
}

static const struct vfs_inode_ops kfs_inode_ops = {
    .lookup = kfs_lookup,
    .create = kfs_create,
    .mkdir = kfs_mkdir,
    .unlink = kfs_unlink,
    .rmdir = kfs_rmdir,
    .rename = kfs_rename,
    .read = kfs_read,
    .write = kfs_write,
    .truncate = kfs_truncate,
    .readdir = kfs_readdir,
    .setattr = kfs_setattr,
    .sync = kfs_sync,
    .destroy = kfs_destroy,
};

static bool kfs_txn_commit(struct kfs_mount *mount)
{
    struct kfs_journal_descriptor descriptor;
    struct kfs_journal_commit commit;
    uint32_t sequence;

    if (!transaction.active) {
        return false;
    }
    if (transaction.count == 0) {
        kfs_txn_abort();
        return true;
    }
    sequence = (uint32_t)(++mount->sequence);
    memset(&descriptor, 0, sizeof(descriptor));
    memcpy(descriptor.magic, KFS_JOURNAL_MAGIC,
           sizeof(descriptor.magic));
    descriptor.sequence = sequence;
    descriptor.count = transaction.count;
    for (uint32_t i = 0; i < transaction.count; i++) {
        descriptor.target[i] = transaction.block[i];
        descriptor.data_checksum[i] =
            kfs_checksum(transaction.data[i], KFS_BLOCK_SIZE);
    }
    descriptor.checksum = 0;
    descriptor.checksum = kfs_checksum(&descriptor, sizeof(descriptor));

    memset(scratch_c, 0, KFS_BLOCK_SIZE);
    memcpy(scratch_c, &descriptor, sizeof(descriptor));
    if (!kfs_write_block(mount, mount->super.journal_start, scratch_c)) {
        return false;
    }
    for (uint32_t i = 0; i < transaction.count; i++) {
        if (!kfs_write_block(mount, mount->super.journal_start + 1u + i,
                             transaction.data[i])) {
            return false;
        }
    }
    memset(&commit, 0, sizeof(commit));
    memcpy(commit.magic, KFS_COMMIT_MAGIC, sizeof(commit.magic));
    commit.sequence = sequence;
    commit.count = transaction.count;
    commit.checksum = 0;
    commit.checksum = kfs_checksum(&commit, sizeof(commit));
    memset(scratch_c, 0, KFS_BLOCK_SIZE);
    memcpy(scratch_c, &commit, sizeof(commit));
    if (!kfs_write_block(mount,
                         mount->super.journal_start + 1u +
                             transaction.count,
                         scratch_c)) {
        return false;
    }
    statistics.transactions++;

    if (crash_after_commit) {
        crash_after_commit = false;
        mount->crash_pending = true;
        kfs_txn_abort();
        return true;
    }
    for (uint32_t i = 0; i < transaction.count; i++) {
        if (!kfs_write_block(mount, transaction.block[i],
                             transaction.data[i])) {
            return false;
        }
    }
    (void)kfs_write_zero(mount, mount->super.journal_start);
    (void)kfs_write_zero(mount,
                         mount->super.journal_start + 1u +
                             transaction.count);
    kfs_txn_abort();
    return true;
}

static uint32_t kfs_replay_journal(struct kfs_mount *mount)
{
    uint32_t replayed = 0;
    uint32_t slot = 0;

    while (slot < mount->super.journal_blocks) {
        if (!kfs_read_block(mount, mount->super.journal_start + slot,
                            scratch_a)) {
            break;
        }
        const struct kfs_journal_descriptor *descriptor =
            (const struct kfs_journal_descriptor *)scratch_a;

        if (memcmp(descriptor->magic, KFS_JOURNAL_MAGIC,
                   sizeof(descriptor->magic)) != 0) {
            slot++;
            continue;
        }
        struct kfs_journal_descriptor copy = *descriptor;
        uint32_t checksum = copy.checksum;

        copy.checksum = 0;
        if (descriptor->count == 0 || descriptor->count > KFS_TXN_MAX ||
            slot + descriptor->count + 1u >= mount->super.journal_blocks ||
            checksum != kfs_checksum(&copy, sizeof(copy))) {
            (void)kfs_write_zero(mount, mount->super.journal_start + slot);
            slot++;
            continue;
        }
        uint32_t commit_slot = slot + descriptor->count + 1u;

        if (!kfs_read_block(mount, mount->super.journal_start + commit_slot,
                            scratch_c)) {
            break;
        }
        const struct kfs_journal_commit *commit =
            (const struct kfs_journal_commit *)scratch_c;

        if (memcmp(commit->magic, KFS_COMMIT_MAGIC,
                   sizeof(commit->magic)) != 0 ||
            commit->sequence != descriptor->sequence ||
            commit->count != descriptor->count) {
            (void)kfs_write_zero(mount, mount->super.journal_start + slot);
            slot++;
            continue;
        }
        bool valid = true;

        for (uint32_t i = 0; i < descriptor->count; i++) {
            if (!kfs_read_block(mount, mount->super.journal_start + 1u + slot +
                                           i, scratch_b) ||
                descriptor->data_checksum[i] !=
                    kfs_checksum(scratch_b, KFS_BLOCK_SIZE)) {
                valid = false;
                break;
            }
        }
        if (valid) {
            for (uint32_t i = 0; i < descriptor->count; i++) {
                if (!kfs_read_block(mount, mount->super.journal_start + 1u +
                                               slot + i, scratch_b) ||
                    !kfs_write_block(mount, descriptor->target[i],
                                     scratch_b)) {
                    valid = false;
                    break;
                }
            }
        }
        if (valid) {
            replayed++;
            statistics.journal_replays++;
            mount->sequence = descriptor->sequence;
        }
        (void)kfs_write_zero(mount, mount->super.journal_start + slot);
        (void)kfs_write_zero(mount,
                             mount->super.journal_start + commit_slot);
        slot += descriptor->count + 2u;
    }
    return replayed;
}

bool kfs_format_locked(struct block_device *device)
{
    struct kfs_disk_superblock superblock;
    struct kfs_disk_inode root;
    struct kfs_mount temporary;
    uint64_t device_blocks;
    uint32_t total_blocks;

    if (device == NULL || device->sectors == 0) {
        return false;
    }
    device_blocks = device->sectors / KFS_SECTORS_PER_BLOCK;
    total_blocks = (uint32_t)(device_blocks > KFS_MAX_BLOCKS
                                  ? KFS_MAX_BLOCKS
                                  : device_blocks);
    if (total_blocks < KFS_MIN_BLOCKS) {
        return false;
    }
    memset(&temporary, 0, sizeof(temporary));
    temporary.device = device;
    temporary.super.total_blocks = total_blocks;
    temporary.super.inode_count = KFS_MAX_INODES;
    for (uint32_t block = 0; block < KFS_DATA_START; block++) {
        if (!kfs_write_zero(&temporary, block)) {
            return false;
        }
    }
    memset(temporary.block_bitmap, 0, sizeof(temporary.block_bitmap));
    for (uint32_t block = 0; block < KFS_DATA_START; block++) {
        kfs_block_set(&temporary, block, true);
    }
    kfs_block_set(&temporary, KFS_DATA_START, true);
    memset(temporary.inode_bitmap, 0, sizeof(temporary.inode_bitmap));
    kfs_inode_set(&temporary, KFS_ROOT_INO, true);

    memset(scratch_a, 0, KFS_BLOCK_SIZE);
    memcpy(scratch_a, temporary.block_bitmap, KFS_BITMAP_BYTES);
    if (!kfs_write_block(&temporary, KFS_BLOCK_BITMAP_BLOCK, scratch_a)) {
        return false;
    }
    memset(scratch_a, 0, KFS_BLOCK_SIZE);
    memcpy(scratch_a, temporary.inode_bitmap, KFS_INODE_BITMAP_BYTES);
    if (!kfs_write_block(&temporary, KFS_INODE_BITMAP_BLOCK, scratch_a)) {
        return false;
    }

    memset(&root, 0, sizeof(root));
    root.magic = KFS_INODE_MAGIC;
    root.mode = UAPI_S_IFDIR | 0755u;
    root.nlink = 2;
    root.size = KFS_BLOCK_SIZE;
    root.blocks = 1;
    root.direct[0] = KFS_DATA_START;
    root.atime = (uint32_t)kfs_now();
    root.mtime = root.atime;
    root.ctime = root.atime;
    kfs_inode_seal(&root);
    memset(scratch_a, 0, KFS_BLOCK_SIZE);
    memcpy(scratch_a + kfs_inode_offset(KFS_ROOT_INO), &root, sizeof(root));
    if (!kfs_write_block(&temporary, KFS_INODE_TABLE_BLOCK, scratch_a)) {
        return false;
    }

    memset(scratch_a, 0, KFS_BLOCK_SIZE);
    struct kfs_disk_dirent *entry = (struct kfs_disk_dirent *)scratch_a;

    entry->ino = KFS_ROOT_INO;
    entry->type = UAPI_DT_DIR;
    entry->name_len = 1;
    entry->name[0] = '.';
    entry = (struct kfs_disk_dirent *)(scratch_a + KFS_DIRENT_SIZE);
    entry->ino = KFS_ROOT_INO;
    entry->type = UAPI_DT_DIR;
    entry->name_len = 2;
    entry->name[0] = '.';
    entry->name[1] = '.';
    if (!kfs_write_block(&temporary, KFS_DATA_START, scratch_a)) {
        return false;
    }

    memset(&superblock, 0, sizeof(superblock));
    memset(superblock.magic, 0, KFS_MAGIC_SIZE);
    memcpy(superblock.magic, KFS_MAGIC, KFS_MAGIC_BYTES);
    superblock.version = KFS_VERSION;
    superblock.block_size = KFS_BLOCK_SIZE;
    superblock.total_blocks = total_blocks;
    superblock.data_start = KFS_DATA_START;
    superblock.inode_count = KFS_MAX_INODES;
    superblock.inode_table_block = KFS_INODE_TABLE_BLOCK;
    superblock.block_bitmap_block = KFS_BLOCK_BITMAP_BLOCK;
    superblock.inode_bitmap_block = KFS_INODE_BITMAP_BLOCK;
    superblock.journal_start = KFS_JOURNAL_START;
    superblock.journal_blocks = KFS_JOURNAL_BLOCKS;
    superblock.root_inode = KFS_ROOT_INO;
    superblock.generation = 1;
    superblock.checksum = 0;
    superblock.checksum = kfs_checksum(&superblock, sizeof(superblock));
    memset(scratch_a, 0, KFS_BLOCK_SIZE);
    memcpy(scratch_a, &superblock, sizeof(superblock));
    if (!kfs_write_block(&temporary, 0, scratch_a) ||
        !kfs_write_block(&temporary, 1, scratch_a)) {
        return false;
    }
    statistics.formats++;
    return true;
}

bool kfs_is_formatted_locked(struct block_device *device)
{
    struct kfs_disk_superblock superblock;

    return kfs_read_superblock(device, &superblock);
}

bool kfs_is_formatted(struct block_device *device)
{
    uint64_t flags = vfs_lock_irqsave();
    bool result = kfs_is_formatted_locked(device);

    vfs_unlock_irqrestore(flags);
    return result;
}

bool kfs_format(struct block_device *device)
{
    uint64_t flags = vfs_lock_irqsave();
    bool result = kfs_format_locked(device);

    vfs_unlock_irqrestore(flags);
    return result;
}

bool kfs_mount_locked(struct block_device *device,
                             struct vfs_superblock **superblock)
{
    struct kfs_mount *mount = NULL;
    struct kfs_disk_superblock disk_superblock;
    struct vfs_superblock *vfs_superblock;
    struct vfs_inode *root;

    if (device == NULL || superblock == NULL ||
        !kfs_read_superblock(device, &disk_superblock)) {
        return false;
    }
    for (uint32_t i = 0; i < KFS_MAX_MOUNTS; i++) {
        if (!mounts[i].used) {
            mount = &mounts[i];
            break;
        }
    }
    if (mount == NULL) {
        return false;
    }
    memset(mount, 0, sizeof(*mount));
    mount->used = true;
    mount->device = device;
    mount->super = disk_superblock;
    if (!kfs_read_block(mount, KFS_BLOCK_BITMAP_BLOCK, scratch_a) ||
        !kfs_read_block(mount, KFS_INODE_BITMAP_BLOCK, scratch_b)) {
        mount->used = false;
        return false;
    }
    memcpy(mount->block_bitmap, scratch_a, KFS_BITMAP_BYTES);
    memcpy(mount->inode_bitmap, scratch_b, KFS_INODE_BITMAP_BYTES);
    if (kfs_replay_journal(mount) > 0) {
        if (!kfs_read_block(mount, KFS_BLOCK_BITMAP_BLOCK, scratch_a) ||
            !kfs_read_block(mount, KFS_INODE_BITMAP_BLOCK, scratch_b)) {
            mount->used = false;
            return false;
        }
        memcpy(mount->block_bitmap, scratch_a, KFS_BITMAP_BYTES);
        memcpy(mount->inode_bitmap, scratch_b, KFS_INODE_BITMAP_BYTES);
    }

    vfs_superblock = vfs_superblock_alloc_locked(
        "kfs", &kfs_superblock_ops, device);
    if (vfs_superblock == NULL) {
        mount->used = false;
        return false;
    }
    mount->superblock = vfs_superblock;
    vfs_superblock->private_data = mount;
    root = kfs_iget(mount, KFS_ROOT_INO);
    if (root == NULL || !vfs_is_dir(root)) {
        if (root != NULL) {
            vfs_inode_put_locked(root);
        }
        vfs_superblock_free_locked(vfs_superblock);
        mount->used = false;
        return false;
    }
    vfs_superblock->root = root;
    statistics.mounts++;
    *superblock = vfs_superblock;
    return true;
}

bool kfs_mount(struct block_device *device, struct vfs_superblock **superblock)
{
    uint64_t flags = vfs_lock_irqsave();
    bool result = kfs_mount_locked(device, superblock);

    vfs_unlock_irqrestore(flags);
    return result;
}

static int kfs_superblock_sync(struct vfs_superblock *superblock)
{
    (void)superblock;
    return 0;
}

static void kfs_superblock_unmount(struct vfs_superblock *superblock)
{
    struct kfs_mount *mount = superblock->private_data;

    if (mount == NULL) {
        return;
    }
    statistics.umounts++;
    memset(mount, 0, sizeof(*mount));
    superblock->private_data = NULL;
}

static const struct vfs_superblock_ops kfs_superblock_ops = {
    .sync = kfs_superblock_sync,
    .unmount = kfs_superblock_unmount,
};

void kfs_unmount(struct vfs_superblock *superblock)
{
    if (superblock != NULL && superblock->ops != NULL &&
        superblock->ops->unmount != NULL) {
        superblock->ops->unmount(superblock);
    }
}

bool kfs_fsck_locked(struct block_device *device,
                            struct kfs_fsck_report *report)
{
    struct kfs_mount context;
    struct kfs_disk_superblock disk_superblock;
    uint32_t errors = 0;
    uint32_t fixed = 0;
    uint32_t blocks_fixed = 0;
    uint32_t inodes_fixed = 0;

    if (report != NULL) {
        memset(report, 0, sizeof(*report));
    }
    if (device == NULL ||
        !kfs_read_superblock(device, &disk_superblock)) {
        return false;
    }
    memset(&context, 0, sizeof(context));
    context.device = device;
    context.super = disk_superblock;
    if (!kfs_read_block(&context, KFS_BLOCK_BITMAP_BLOCK, scratch_a) ||
        !kfs_read_block(&context, KFS_INODE_BITMAP_BLOCK, scratch_b)) {
        return false;
    }
    memcpy(context.block_bitmap, scratch_a, KFS_BITMAP_BYTES);
    memcpy(context.inode_bitmap, scratch_b, KFS_INODE_BITMAP_BYTES);
    memset(fsck_block_used, 0, sizeof(fsck_block_used));
    memset(fsck_inode_used, 0, sizeof(fsck_inode_used));
    memset(fsck_links, 0, sizeof(fsck_links));
    for (uint32_t block = 0; block < KFS_DATA_START; block++) {
        fsck_block_used[block / 8u] |= (uint8_t)(1u << (block % 8u));
    }

    for (uint32_t ino = 1; ino < context.super.inode_count; ino++) {
        struct kfs_disk_inode raw;
        bool bitmap_used = kfs_inode_used(&context, ino);

        if (!kfs_read_inode_disk(&context, ino, &raw)) {
            errors++;
            continue;
        }
        if (bitmap_used && !kfs_inode_valid(&raw)) {
            errors++;
            kfs_inode_set(&context, ino, false);
            inodes_fixed++;
            continue;
        }
        if (!bitmap_used && kfs_inode_valid(&raw)) {
            errors++;
            memset(&raw, 0, sizeof(raw));
            (void)kfs_write_inode_disk(&context, ino, &raw);
            inodes_fixed++;
            continue;
        }
        if (!bitmap_used) {
            continue;
        }
        fsck_inode_used[ino / 8u] |= (uint8_t)(1u << (ino % 8u));
        uint32_t count = kfs_block_count_for_size(raw.size);

        for (uint32_t index = 0; index < count; index++) {
            uint32_t block = kfs_raw_get_block(&context, &raw, index);

            if (block == 0) {
                continue;
            }
            if (block < context.super.data_start ||
                block >= context.super.total_blocks) {
                errors++;
                continue;
            }
            if ((fsck_block_used[block / 8u] &
                 (uint8_t)(1u << (block % 8u))) != 0) {
                errors++;
                continue;
            }
            fsck_block_used[block / 8u] |=
                (uint8_t)(1u << (block % 8u));
        }
        if (raw.indirect != 0) {
            if (raw.indirect < context.super.data_start ||
                raw.indirect >= context.super.total_blocks) {
                errors++;
            } else {
                fsck_block_used[raw.indirect / 8u] |=
                    (uint8_t)(1u << (raw.indirect % 8u));
                if (kfs_read_block(&context, raw.indirect, scratch_b)) {
                    const uint32_t *entries =
                        (const uint32_t *)scratch_b;

                    for (uint32_t i = 0; i < KFS_INDIRECT_ENTRIES; i++) {
                        if (entries[i] == 0) {
                            continue;
                        }
                        if (entries[i] < context.super.data_start ||
                            entries[i] >= context.super.total_blocks) {
                            errors++;
                            continue;
                        }
                        fsck_block_used[entries[i] / 8u] |=
                            (uint8_t)(1u << (entries[i] % 8u));
                    }
                }
            }
        }
        if (raw.nlink == 0) {
            errors++;
            kfs_inode_set(&context, ino, false);
            inodes_fixed++;
        }
    }

    for (uint32_t ino = 1; ino < context.super.inode_count; ino++) {
        struct kfs_disk_inode raw;

        if ((fsck_inode_used[ino / 8u] &
             (uint8_t)(1u << (ino % 8u))) == 0) {
            continue;
        }
        if (!kfs_read_inode_disk(&context, ino, &raw)) {
            continue;
        }
        if ((raw.mode & UAPI_S_IFMT) != UAPI_S_IFDIR) {
            continue;
        }
        uint32_t count = kfs_block_count_for_size(raw.size);

        for (uint32_t index = 0; index < count; index++) {
            uint32_t block = kfs_raw_get_block(&context, &raw, index);
            uint8_t *buffer;

            if (block == 0 ||
                !kfs_read_block(&context, block, scratch_a)) {
                continue;
            }
            buffer = scratch_a;
            bool changed = false;

            for (uint32_t slot = 0; slot < KFS_BLOCK_SIZE / KFS_DIRENT_SIZE;
                 slot++) {
                struct kfs_disk_dirent *entry =
                    (struct kfs_disk_dirent *)(buffer +
                                               slot * KFS_DIRENT_SIZE);

                if (entry->ino == 0 || entry->name_len == 0) {
                    continue;
                }
                if (entry->ino >= context.super.inode_count ||
                    (fsck_inode_used[entry->ino / 8u] &
                     (uint8_t)(1u << (entry->ino % 8u))) == 0) {
                    errors++;
                    entry->ino = 0;
                    entry->name_len = 0;
                    entry->name[0] = '\0';
                    changed = true;
                    inodes_fixed++;
                    continue;
                }
                fsck_links[entry->ino]++;
            }
            if (changed) {
                (void)kfs_write_block(&context, block, buffer);
            }
        }
    }

    for (uint32_t ino = 1; ino < context.super.inode_count; ino++) {
        struct kfs_disk_inode raw;

        if ((fsck_inode_used[ino / 8u] &
             (uint8_t)(1u << (ino % 8u))) == 0) {
            continue;
        }
        if (!kfs_read_inode_disk(&context, ino, &raw)) {
            continue;
        }
        if (raw.nlink != fsck_links[ino]) {
            errors++;
            raw.nlink = fsck_links[ino];
            kfs_inode_seal(&raw);
            (void)kfs_write_inode_disk(&context, ino, &raw);
            inodes_fixed++;
        }
    }

    for (uint32_t block = 0; block < context.super.total_blocks; block++) {
        bool expected = (fsck_block_used[block / 8u] &
                         (uint8_t)(1u << (block % 8u))) != 0;
        bool actual = kfs_block_used(&context, block);

        if (expected != actual) {
            errors++;
            blocks_fixed++;
        }
        kfs_block_set(&context, block, expected);
    }
    for (uint32_t ino = 0; ino < context.super.inode_count; ino++) {
        bool expected = (fsck_inode_used[ino / 8u] &
                         (uint8_t)(1u << (ino % 8u))) != 0;
        bool actual = kfs_inode_used(&context, ino);

        if (expected != actual) {
            errors++;
            inodes_fixed++;
        }
        kfs_inode_set(&context, ino, expected);
    }
    memset(scratch_a, 0, KFS_BLOCK_SIZE);
    memcpy(scratch_a, context.block_bitmap, KFS_BITMAP_BYTES);
    (void)kfs_write_block(&context, KFS_BLOCK_BITMAP_BLOCK, scratch_a);
    memset(scratch_a, 0, KFS_BLOCK_SIZE);
    memcpy(scratch_a, context.inode_bitmap, KFS_INODE_BITMAP_BYTES);
    (void)kfs_write_block(&context, KFS_INODE_BITMAP_BLOCK, scratch_a);

    for (uint32_t i = 0; i < KFS_MAX_MOUNTS; i++) {
        if (mounts[i].used && mounts[i].device == device) {
            memcpy(mounts[i].block_bitmap, context.block_bitmap,
                   KFS_BITMAP_BYTES);
            memcpy(mounts[i].inode_bitmap, context.inode_bitmap,
                   KFS_INODE_BITMAP_BYTES);
        }
    }
    fixed = blocks_fixed + inodes_fixed;
    statistics.fsck_runs++;
    statistics.fsck_fixed += fixed;
    if (report != NULL) {
        report->errors = errors;
        report->fixed = fixed;
        report->blocks_fixed = blocks_fixed;
        report->inodes_fixed = inodes_fixed;
        report->journal_replayed = 0;
        for (uint32_t block = 0; block < context.super.total_blocks;
             block++) {
            if (!kfs_block_used(&context, block)) {
                report->free_blocks++;
            }
        }
        for (uint32_t ino = 0; ino < context.super.inode_count; ino++) {
            if (!kfs_inode_used(&context, ino)) {
                report->free_inodes++;
            }
        }
    }
    return true;
}

bool kfs_fsck(struct block_device *device, struct kfs_fsck_report *report)
{
    uint64_t flags = vfs_lock_irqsave();
    bool result = kfs_fsck_locked(device, report);

    vfs_unlock_irqrestore(flags);
    return result;
}

bool kfs_superblock_magic(struct block_device *device, char magic[8])
{
    struct kfs_disk_superblock superblock;

    if (magic == NULL) {
        return false;
    }
    uint64_t flags = vfs_lock_irqsave();
    bool result = kfs_read_superblock(device, &superblock);

    if (result) {
        memcpy(magic, superblock.magic, 8);
    }
    vfs_unlock_irqrestore(flags);
    return result;
}

const struct kfs_stats *kfs_get_stats(void)
{
    return &statistics;
}

uint32_t kfs_block_size(void)
{
    return KFS_BLOCK_SIZE;
}

void kfs_test_set_crash_after_commit(bool enabled)
{
    crash_after_commit = enabled;
}

bool kfs_test_corrupt_block_bitmap(struct block_device *device)
{
    struct kfs_disk_superblock superblock;
    struct kfs_mount context;
    uint64_t flags = vfs_lock_irqsave();
    bool result = false;

    if (device == NULL || !kfs_read_superblock(device, &superblock)) {
        vfs_unlock_irqrestore(flags);
        return false;
    }
    memset(&context, 0, sizeof(context));
    context.device = device;
    context.super = superblock;
    if (!kfs_read_block(&context, KFS_BLOCK_BITMAP_BLOCK, scratch_a)) {
        vfs_unlock_irqrestore(flags);
        return false;
    }
    for (uint32_t block = superblock.data_start;
         block < superblock.total_blocks; block++) {
        if ((scratch_a[block / 8u] & (uint8_t)(1u << (block % 8u))) != 0) {
            scratch_a[block / 8u] &= (uint8_t)~(1u << (block % 8u));
            result = kfs_write_block(&context, KFS_BLOCK_BITMAP_BLOCK,
                                     scratch_a);
            break;
        }
    }
    vfs_unlock_irqrestore(flags);
    return result;
}
