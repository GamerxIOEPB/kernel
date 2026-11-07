#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/atomic.h>
#include <kernel/audit.h>
#include <kernel/log.h>
#include <kernel/spinlock.h>
#include <kernel/string.h>
#include <kernel/timer.h>
#include <kernel/vfs.h>

static struct audit_record records[AUDIT_RING_CAPACITY];
static struct spinlock audit_lock = SPINLOCK_INITIALIZER;
static struct audit_stats stats;
static bool initialized;

static struct spinlock persist_lock = SPINLOCK_INITIALIZER;
static char persist_path[AUDIT_PERSIST_PATH_MAX] = "/mnt/audit.log";
static struct audit_persist_stats persist_stats;
static uint64_t persist_last_sequence;
static uint64_t persist_boot_id;
static uint32_t persist_guard;

void audit_init(void)
{
    uint64_t flags;

    if (initialized) {
        return;
    }

    flags = spinlock_lock_irqsave(&audit_lock);
    memset(records, 0, sizeof(records));
    stats.capacity = AUDIT_RING_CAPACITY;
    stats.reserved = 0;
    stats.emitted = 0;
    stats.overwrites = 0;
    initialized = true;
    spinlock_unlock_irqrestore(&audit_lock, flags);

    /* The boot marker also proves that the ring was initialized explicitly. */
    (void)audit_emit(AUDIT_TYPE_BOOT, 0, AUDIT_RING_CAPACITY, 0);
}

uint64_t audit_emit(uint32_t type, int32_t status, uint64_t subject,
                    uint64_t detail)
{
    struct audit_record *record;
    uint64_t sequence;
    uint64_t flags;

    if (!initialized) {
        audit_init();
    }

    flags = spinlock_lock_irqsave(&audit_lock);
    sequence = stats.emitted + 1u;
    record = &records[(sequence - 1u) % AUDIT_RING_CAPACITY];
    if (sequence > AUDIT_RING_CAPACITY) {
        stats.overwrites++;
    }
    stats.emitted = sequence;

    record->sequence = sequence;
    record->timestamp = timer_ticks();
    record->type = type;
    record->status = status;
    record->subject = subject;
    record->detail = detail;

    spinlock_unlock_irqrestore(&audit_lock, flags);
    return sequence;
}

uint64_t audit_sequence(void)
{
    return atomic_load_acquire(&stats.emitted);
}

uint32_t audit_capacity(void)
{
    return AUDIT_RING_CAPACITY;
}

bool audit_read(uint64_t sequence, struct audit_record *record)
{
    const struct audit_record *source;
    uint64_t latest;
    uint64_t flags;

    if (record == NULL || sequence == 0) {
        return false;
    }

    flags = spinlock_lock_irqsave(&audit_lock);
    latest = stats.emitted;
    if (sequence > latest || latest - sequence >= AUDIT_RING_CAPACITY) {
        spinlock_unlock_irqrestore(&audit_lock, flags);
        return false;
    }
    source = &records[(sequence - 1u) % AUDIT_RING_CAPACITY];
    if (source->sequence != sequence) {
        spinlock_unlock_irqrestore(&audit_lock, flags);
        return false;
    }
    *record = *source;
    spinlock_unlock_irqrestore(&audit_lock, flags);
    return true;
}

void audit_get_info(struct audit_info *info)
{
    uint64_t flags;
    uint64_t latest;

    if (info == NULL) {
        return;
    }

    flags = spinlock_lock_irqsave(&audit_lock);
    latest = stats.emitted;
    info->capacity = AUDIT_RING_CAPACITY;
    info->latest = latest;
    info->oldest = latest == 0 ? 0 :
                   (latest > AUDIT_RING_CAPACITY ?
                    latest - AUDIT_RING_CAPACITY + 1u : 1u);
    info->overwrites = stats.overwrites;
    spinlock_unlock_irqrestore(&audit_lock, flags);
}

const struct audit_stats *audit_get_stats(void)
{
    return &stats;
}

void audit_report(void)
{
    const struct audit_stats *current = audit_get_stats();

    pr_info("audit: capacity=%u sequence=%llu overwrites=%llu",
            (unsigned int)current->capacity,
            (unsigned long long)current->emitted,
            (unsigned long long)current->overwrites);
}

void audit_persist_reset(void)
{
    uint64_t flags = spinlock_lock_irqsave(&persist_lock);

    memset(&persist_stats, 0, sizeof(persist_stats));
    persist_last_sequence = 0;
    persist_boot_id = 0;
    spinlock_unlock_irqrestore(&persist_lock, flags);
}

int audit_persist_set_path(const char *path)
{
    size_t length;
    uint64_t flags;

    if (path == NULL || path[0] == '\0') {
        return -UAPI_EINVAL;
    }
    length = strlen(path);
    if (length >= AUDIT_PERSIST_PATH_MAX) {
        return -UAPI_ENAMETOOLONG;
    }

    flags = spinlock_lock_irqsave(&persist_lock);
    memcpy(persist_path, path, length + 1u);
    spinlock_unlock_irqrestore(&persist_lock, flags);
    return 0;
}

static bool audit_log_header_valid(const struct audit_log_header *header)
{
    return header->magic == AUDIT_LOG_MAGIC &&
           header->version == AUDIT_LOG_VERSION &&
           header->entry_size == sizeof(struct audit_log_entry) &&
           header->records < AUDIT_LOG_MAX_RECORDS;
}

int audit_persist_sync(void)
{
    struct audit_log_header header;
    struct vfs_file *file = NULL;
    struct vfs_cred cred = {0u, 0u};
    char path[AUDIT_PERSIST_PATH_MAX];
    uint64_t latest;
    uint64_t first;
    uint64_t oldest;
    uint64_t written = 0;
    uint64_t dropped = 0;
    uint64_t flags;
    uint32_t expected = 0;
    int status;

    if (!vfs_ready()) {
        return -UAPI_ENODEV;
    }
    if (!atomic_compare_exchange(&persist_guard, &expected, 1u)) {
        return -UAPI_EBUSY;
    }

    flags = spinlock_lock_irqsave(&persist_lock);
    memcpy(path, persist_path, sizeof(path));
    latest = audit_sequence();
    if (latest <= persist_last_sequence) {
        persist_stats.syncs++;
        persist_stats.last_sequence = persist_last_sequence;
        spinlock_unlock_irqrestore(&persist_lock, flags);
        atomic_store_release(&persist_guard, 0);
        return 0;
    }
    spinlock_unlock_irqrestore(&persist_lock, flags);

    oldest = latest > AUDIT_RING_CAPACITY ?
             latest - AUDIT_RING_CAPACITY + 1u : 1u;
    first = persist_last_sequence + 1u;
    if (first < oldest) {
        dropped = oldest - first;
        first = oldest;
    }

    status = vfs_open(path, UAPI_O_CREAT | UAPI_O_RDWR, 0644u, cred, &file);
    if (status != 0) {
        goto out;
    }

    memset(&header, 0, sizeof(header));
    if (vfs_file_size(file) >= sizeof(header) &&
        vfs_read(file, 0, &header, sizeof(header)) ==
            (long)sizeof(header) &&
        audit_log_header_valid(&header)) {
        if (persist_boot_id == 0) {
            persist_boot_id = header.boot_id + 1u;
        }
    } else {
        if (vfs_file_truncate(file, sizeof(header)) != 0) {
            status = -UAPI_EIO;
            goto out;
        }
        header.magic = AUDIT_LOG_MAGIC;
        header.version = AUDIT_LOG_VERSION;
        header.entry_size = sizeof(struct audit_log_entry);
        header.boot_id = persist_boot_id != 0 ? persist_boot_id : 1u;
        persist_boot_id = header.boot_id;
        header.records = 0;
        if (vfs_write(file, 0, &header, sizeof(header)) !=
            (long)sizeof(header)) {
            status = -UAPI_EIO;
            goto out;
        }
    }
    header.boot_id = persist_boot_id;

    for (uint64_t sequence = first; sequence <= latest; sequence++) {
        struct audit_log_entry entry;
        struct audit_record record;
        uint64_t offset;

        if (!audit_read(sequence, &record)) {
            dropped++;
            continue;
        }
        entry.boot_id = persist_boot_id;
        entry.sequence = record.sequence;
        entry.timestamp = record.timestamp;
        entry.type = record.type;
        entry.status = record.status;
        entry.subject = record.subject;
        entry.detail = record.detail;
        offset = sizeof(header) +
                 header.records * sizeof(struct audit_log_entry);
        if (vfs_write(file, offset, &entry, sizeof(entry)) !=
            (long)sizeof(entry)) {
            status = -UAPI_EIO;
            goto out;
        }
        header.records++;
        written++;
    }

    if (vfs_write(file, 0, &header, sizeof(header)) != (long)sizeof(header) ||
        vfs_fsync(file) != 0) {
        status = -UAPI_EIO;
        goto out;
    }

    flags = spinlock_lock_irqsave(&persist_lock);
    persist_last_sequence = latest;
    persist_stats.syncs++;
    persist_stats.records += written;
    persist_stats.dropped += dropped;
    persist_stats.boot_id = persist_boot_id;
    persist_stats.last_sequence = latest;
    spinlock_unlock_irqrestore(&persist_lock, flags);
    status = 0;

out:
    if (file != NULL) {
        vfs_file_put(file);
    }
    if (status != 0) {
        flags = spinlock_lock_irqsave(&persist_lock);
        persist_stats.errors++;
        spinlock_unlock_irqrestore(&persist_lock, flags);
    }
    atomic_store_release(&persist_guard, 0);
    return status;
}

const struct audit_persist_stats *audit_persist_get_stats(void)
{
    return &persist_stats;
}

void audit_persist_report(void)
{
    struct audit_persist_stats current;
    char path[AUDIT_PERSIST_PATH_MAX];
    uint64_t flags = spinlock_lock_irqsave(&persist_lock);

    current = persist_stats;
    memcpy(path, persist_path, sizeof(path));
    spinlock_unlock_irqrestore(&persist_lock, flags);

    pr_info("audit: persist path=%s boot=%llu records=%llu syncs=%llu errors=%llu dropped=%llu last=%llu",
            path,
            (unsigned long long)current.boot_id,
            (unsigned long long)current.records,
            (unsigned long long)current.syncs,
            (unsigned long long)current.errors,
            (unsigned long long)current.dropped,
            (unsigned long long)current.last_sequence);
}
