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

enum audit_event_type {
    AUDIT_TYPE_BOOT = 1u,
    AUDIT_TYPE_LIVEPATCH_REGISTER = 10u,
    AUDIT_TYPE_LIVEPATCH_APPLY = 11u,
    AUDIT_TYPE_LIVEPATCH_ROLLBACK = 12u,
    AUDIT_TYPE_LIVEPATCH_DENIED = 13u,
    AUDIT_TYPE_LOCKDOWN_SET = 20u,
    AUDIT_TYPE_LOCKDOWN_DENIED = 21u,
    AUDIT_TYPE_LOCKDOWN_PRIVILEGE = 22u,
    AUDIT_TYPE_MODULE_LOAD = 30u,
    AUDIT_TYPE_MODULE_DENIED = 31u,
    AUDIT_TYPE_SELFTEST = 100u,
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

void audit_init(void);
void audit_report(void);

uint64_t audit_emit(uint32_t type, int32_t status, uint64_t subject,
                    uint64_t detail);
uint64_t audit_sequence(void);
uint32_t audit_capacity(void);
bool audit_read(uint64_t sequence, struct audit_record *record);
const struct audit_stats *audit_get_stats(void);
void audit_get_info(struct audit_info *info);

#endif /* KERNEL_AUDIT_H */
