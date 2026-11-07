#ifndef KERNEL_LIVEPATCH_H
#define KERNEL_LIVEPATCH_H

#include <stdbool.h>
#include <stdint.h>

#define LIVEPATCH_MAX_SITES 4u
#define LIVEPATCH_NAME_MAX 32u
#define LIVEPATCH_PATCH_SIZE 5u

/*
 * A live-patch site is a function entry that begins with the five-byte
 * architectural NOP (0f 1f 44 00 00). Applying a site replaces those bytes
 * with a relative JMP to the registered replacement; rolling back restores
 * the captured NOP sled byte-for-byte.
 */
struct livepatch_info {
    char name[LIVEPATCH_NAME_MAX];
    uint64_t target;
    uint64_t replacement;
    uint8_t original[LIVEPATCH_PATCH_SIZE];
    uint8_t current[LIVEPATCH_PATCH_SIZE];
    bool registered;
    bool applied;
    uint64_t applies;
    uint64_t rollbacks;
};

struct livepatch_stats {
    uint64_t registrations;
    uint64_t applies;
    uint64_t rollbacks;
    uint64_t failures;
    uint64_t denials;
    uint64_t quiesce_calls;
    uint64_t quiesced_cpus;
    uint32_t sites;
    uint32_t applied;
};

void livepatch_init(void);
void livepatch_report(void);

long livepatch_register(const char *name, void *target, void *replacement);
long livepatch_apply(uint32_t id);
long livepatch_rollback(uint32_t id);
bool livepatch_get_info(uint32_t id, struct livepatch_info *info);
const struct livepatch_stats *livepatch_get_stats(void);

#endif /* KERNEL_LIVEPATCH_H */
