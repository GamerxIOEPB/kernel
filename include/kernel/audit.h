#ifndef KERNEL_AUDIT_H
#define KERNEL_AUDIT_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Fixed in-kernel audit ring. Records are kept in a single overwrite ring so
 * security-relevant events never allocate and cannot fail under pressure.
 * Sequence numbers start at 1 and are monotonic; a reader can detect a gap
 * when the requested sequence has already been overwritten.
 */
#define AUDIT_RING_CAPACITY 32u
#define AUDIT_PERSIST_PATH_MAX 128u

enum audit_event_type {
    AUDIT_TYPE_BOOT = 1u,
    AUDIT_TYPE_LIVEPATCH_REGISTER = 10u,
    AUDIT_TYPE_LIVEPATCH_APPLY = 11u,
    AUDIT_TYPE_LIVEPATCH_ROLLBACK = 12u,
    AUDIT_TYPE_LIVEPATCH_DENIED = 13u,
    AUDIT_TYPE_LOCKDOWN_SET = 20u,
    AUDIT_TYPE_LOCKDOWN_DENIED = 21u,
    AUDIT_TYPE_LOCKDOWN_PRIVILEGE = 22u,
    AUDIT_TYPE_LOCKDOWN_BOOT = 23u,
    AUDIT_TYPE_MODULE_LOAD = 30u,
    AUDIT_TYPE_MODULE_DENIED = 31u,
    AUDIT_TYPE_MODULE_SIGNATURE = 32u,
    AUDIT_TYPE_MODULE_KEY_PROVISION = 33u,
    AUDIT_TYPE_MODULE_KEY_ROTATE = 34u,
    AUDIT_TYPE_MODULE_KEY_REVOKE = 35u,
    AUDIT_TYPE_MODULE_KEY_DENIED = 36u,
    AUDIT_TYPE_CFI_DENIED = 37u,
    AUDIT_TYPE_SECUREBOOT_STATE = 38u,
    AUDIT_TYPE_SECUREBOOT_DENIED = 39u,
    AUDIT_TYPE_TPM_STATE = 40u,
    AUDIT_TYPE_TPM_DENIED = 41u,
    AUDIT_TYPE_MODULE_KEY_EXPIRED = 42u,
    AUDIT_TYPE_MODULE_KEY_STORE = 43u,
    AUDIT_TYPE_MICROCODE_STATE = 44u,
    AUDIT_TYPE_MICROCODE_DENIED = 45u,
    AUDIT_TYPE_SPEC_POLICY = 46u,
    AUDIT_TYPE_SPEC_DENIED = 47u,
    AUDIT_TYPE_KEYSEAL_STATE = 48u,
    AUDIT_TYPE_KEYSEAL_DENIED = 49u,
    AUDIT_TYPE_ATTEST_QUOTE = 50u,
    AUDIT_TYPE_ATTEST_DENIED = 51u,
    AUDIT_TYPE_REVOCATION_APPLIED = 52u,
    AUDIT_TYPE_REVOCATION_DENIED = 53u,
    AUDIT_TYPE_SELFTEST = 100u,
};

/*
 * Persistent audit log layout. The log is an append-only file of fixed-size
 * entries behind a single header. The boot id distinguishes records written
 * by successive boots so sequence-number reuse is unambiguous.
 */
#define AUDIT_LOG_MAGIC 0x4B41554449543130ull /* "KAUDIT10" */
#define AUDIT_LOG_VERSION 1u
#define AUDIT_LOG_MAX_RECORDS 65536u

/*
 * Rotation policy. The active file is rotated to .1 when appending the next
 * retained window would exceed AUDIT_LOG_ROTATE_BYTES; .1 moves to .2, .2 to
 * .3, and the previous .3 is retired. The four files therefore retain at most
 * about 4 * 16 KiB of audit history. The limit is well below the 512 KiB VFS
 * per-file cap, so rotation, not a write failure, bounds the log.
 */
#define AUDIT_LOG_ROTATE_BYTES 16384u
#define AUDIT_LOG_GENERATIONS 3u

#if AUDIT_LOG_GENERATIONS > 9
#error "audit generation suffix assumes a single decimal digit"
#endif

struct audit_log_header {
    uint64_t magic;
    uint32_t version;
    uint32_t entry_size;
    uint64_t boot_id;
    uint64_t records;
    uint64_t reserved;
};

struct audit_log_entry {
    uint64_t boot_id;
    uint64_t sequence;
    uint64_t timestamp;
    uint32_t type;
    int32_t status;
    uint64_t subject;
    uint64_t detail;
};

struct audit_record {
    uint64_t sequence;
    uint64_t timestamp;
    uint32_t type;
    int32_t status;
    uint64_t subject;
    uint64_t detail;
};

struct audit_stats {
    uint32_t capacity;
    uint32_t reserved;
    uint64_t emitted;
    uint64_t overwrites;
};

struct audit_info {
    uint64_t capacity;
    uint64_t latest;
    uint64_t oldest;
    uint64_t overwrites;
};

struct audit_persist_stats {
    uint64_t syncs;
    uint64_t records;
    uint64_t boot_id;
    uint64_t errors;
    uint64_t dropped;
    uint64_t last_sequence;
    uint64_t rotations;
    uint64_t retired;
};

void audit_init(void);
void audit_report(void);
void audit_persist_reset(void);
int audit_persist_set_path(const char *path);
int audit_persist_sync(void);
/* 1 with *entry filled, 0 past the retained end, or a negative error. */
int audit_persist_stream(uint64_t index, struct audit_log_entry *entry);
const struct audit_persist_stats *audit_persist_get_stats(void);
void audit_persist_report(void);

uint64_t audit_emit(uint32_t type, int32_t status, uint64_t subject,
                    uint64_t detail);
uint64_t audit_sequence(void);
uint32_t audit_capacity(void);
bool audit_read(uint64_t sequence, struct audit_record *record);
const struct audit_stats *audit_get_stats(void);
void audit_get_info(struct audit_info *info);

#endif /* KERNEL_AUDIT_H */
