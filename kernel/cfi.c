#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/cfi.h>
#include <kernel/compiler.h>
#include <kernel/log.h>
#include <kernel/spinlock.h>
#include <kernel/string.h>

#define CFI_KERNEL_TOP 0xffff800000000000ull

struct cfi_target {
    uint64_t address;
    uint32_t type;
    uint16_t flags;
    uint16_t reserved;
    char name[CFI_NAME_MAX];
};

struct cfi_range {
    uint64_t start;
    uint64_t end;
    bool used;
    bool permanent;
};

extern char __text_start[];
extern char __text_end[];

static struct cfi_target targets[CFI_REGISTRY_CAPACITY];
static struct cfi_range ranges[CFI_TEXT_RANGES];
static struct cfi_stats statistics;
static struct spinlock cfi_lock = SPINLOCK_INITIALIZER;
static bool initialized;

static bool cfi_canonical(uint64_t address)
{
    return address >= CFI_KERNEL_TOP;
}

static bool cfi_endbr64_present(uint64_t address)
{
    const volatile uint8_t *bytes = (const volatile uint8_t *)(uintptr_t)address;

    return bytes[0] == 0xf3u && bytes[1] == 0x0fu &&
           bytes[2] == 0x1eu && bytes[3] == 0xfau;
}

static bool cfi_range_contains_locked(uint64_t address)
{
    for (uint32_t i = 0; i < CFI_TEXT_RANGES; i++) {
        if (ranges[i].used && address >= ranges[i].start &&
            address < ranges[i].end) {
            return true;
        }
    }
    return false;
}

static struct cfi_target *cfi_find_locked(uint64_t address, uint32_t type)
{
    for (uint32_t i = 0; i < CFI_REGISTRY_CAPACITY; i++) {
        if (targets[i].address == address && targets[i].type == type) {
            return &targets[i];
        }
    }
    return NULL;
}

static struct cfi_target *cfi_first_type_locked(uint64_t address)
{
    for (uint32_t i = 0; i < CFI_REGISTRY_CAPACITY; i++) {
        if (targets[i].address == address) {
            return &targets[i];
        }
    }
    return NULL;
}

static void cfi_count_denial_locked(enum cfi_denial reason)
{
    statistics.denied++;
    if ((uint32_t)reason <= CFI_DENY_FULL) {
        statistics.denials[reason]++;
    }
}

bool cfi_init(void)
{
    uint64_t flags;

    flags = spinlock_lock_irqsave(&cfi_lock);
    if (initialized) {
        spinlock_unlock_irqrestore(&cfi_lock, flags);
        return true;
    }
    memset(targets, 0, sizeof(targets));
    memset(ranges, 0, sizeof(ranges));
    memset(&statistics, 0, sizeof(statistics));
    ranges[0].start = (uint64_t)(uintptr_t)__text_start;
    ranges[0].end = (uint64_t)(uintptr_t)__text_end;
    ranges[0].used = true;
    ranges[0].permanent = true;
    statistics.ranges = 1u;
    initialized = true;
    spinlock_unlock_irqrestore(&cfi_lock, flags);
    return true;
}

bool cfi_register_range(uint64_t start, uint64_t end)
{
    uint64_t flags;
    bool ok = false;

    if (!cfi_canonical(start) || start >= end) {
        return false;
    }
    flags = spinlock_lock_irqsave(&cfi_lock);
    for (uint32_t i = 0; i < CFI_TEXT_RANGES; i++) {
        if (ranges[i].used && start == ranges[i].start &&
            end == ranges[i].end) {
            ok = true;
            break;
        }
    }
    if (!ok) {
        for (uint32_t i = 0; i < CFI_TEXT_RANGES; i++) {
            if (!ranges[i].used) {
                ranges[i].start = start;
                ranges[i].end = end;
                ranges[i].used = true;
                ranges[i].permanent = false;
                statistics.ranges++;
                ok = true;
                break;
            }
        }
    }
    spinlock_unlock_irqrestore(&cfi_lock, flags);
    return ok;
}

bool cfi_unregister_range(uint64_t start, uint64_t end)
{
    uint64_t flags;
    bool removed = false;

    flags = spinlock_lock_irqsave(&cfi_lock);
    for (uint32_t i = 0; i < CFI_TEXT_RANGES; i++) {
        if (ranges[i].used && !ranges[i].permanent &&
            ranges[i].start == start && ranges[i].end == end) {
            memset(&ranges[i], 0, sizeof(ranges[i]));
            if (statistics.ranges > 0u) {
                statistics.ranges--;
            }
            removed = true;
            break;
        }
    }
    spinlock_unlock_irqrestore(&cfi_lock, flags);
    return removed;
}

int cfi_register(uint64_t target, uint32_t type, const char *name)
{
    uint64_t flags;
    int status = 0;

    if (target == 0u || type == CFI_TYPE_NONE || name == NULL ||
        name[0] == '\0' || !cfi_canonical(target)) {
        return -UAPI_EINVAL;
    }

    flags = spinlock_lock_irqsave(&cfi_lock);
    if (!cfi_range_contains_locked(target)) {
        status = -UAPI_EFAULT;
        goto unlock;
    }
    if (cfi_find_locked(target, type) != NULL) {
        goto unlock;
    }
    if (!cfi_endbr64_present(target)) {
        status = -UAPI_EACCES;
        goto unlock;
    }
    for (uint32_t i = 0; i < CFI_REGISTRY_CAPACITY; i++) {
        if (targets[i].address == 0u) {
            targets[i].address = target;
            targets[i].type = type;
            strlcpy(targets[i].name, name, sizeof(targets[i].name));
            statistics.targets++;
            statistics.registrations++;
            goto unlock;
        }
    }
    status = -UAPI_ENOSPC;

unlock:
    spinlock_unlock_irqrestore(&cfi_lock, flags);
    return status;
}

int cfi_check(uint64_t target, uint32_t type, enum cfi_denial *reason)
{
    uint64_t flags;
    enum cfi_denial denial = CFI_OK;
    bool allowed = false;

    __atomic_add_fetch(&statistics.checks, 1u, __ATOMIC_RELAXED);

    if (target == 0u || type == CFI_TYPE_NONE || !cfi_canonical(target)) {
        denial = CFI_DENY_ARGUMENT;
    } else {
        flags = spinlock_lock_irqsave(&cfi_lock);
        if (!cfi_range_contains_locked(target)) {
            denial = CFI_DENY_RANGE;
        } else if (cfi_find_locked(target, type) != NULL) {
            if (cfi_endbr64_present(target)) {
                allowed = true;
            } else {
                denial = CFI_DENY_ENDBR;
            }
        } else if (cfi_first_type_locked(target) != NULL) {
            denial = CFI_DENY_TYPE;
        } else {
            denial = CFI_DENY_UNREGISTERED;
        }
        if (!allowed) {
            cfi_count_denial_locked(denial);
        }
        spinlock_unlock_irqrestore(&cfi_lock, flags);
    }

    if (allowed) {
        __atomic_add_fetch(&statistics.allowed, 1u, __ATOMIC_RELAXED);
    } else {
        if (!cfi_canonical(target) || target == 0u ||
            type == CFI_TYPE_NONE) {
            __atomic_add_fetch(&statistics.denied, 1u, __ATOMIC_RELAXED);
            __atomic_add_fetch(&statistics.denials[CFI_DENY_ARGUMENT], 1u,
                               __ATOMIC_RELAXED);
        }
        (void)audit_emit(AUDIT_TYPE_CFI_DENIED, -(int32_t)denial, target,
                         type);
    }
    if (reason != NULL) {
        *reason = denial;
    }
    return allowed ? 0 : -UAPI_EACCES;
}

uint32_t cfi_unregister_targets(uint64_t start, uint64_t end)
{
    uint64_t flags;
    uint32_t removed = 0;

    flags = spinlock_lock_irqsave(&cfi_lock);
    for (uint32_t i = 0; i < CFI_REGISTRY_CAPACITY; i++) {
        if (targets[i].address >= start && targets[i].address < end) {
            memset(&targets[i], 0, sizeof(targets[i]));
            removed++;
            if (statistics.targets > 0u) {
                statistics.targets--;
            }
        }
    }
    spinlock_unlock_irqrestore(&cfi_lock, flags);
    return removed;
}

bool cfi_is_registered(uint64_t target, uint32_t type)
{
    uint64_t flags = spinlock_lock_irqsave(&cfi_lock);
    bool found = cfi_find_locked(target, type) != NULL;

    spinlock_unlock_irqrestore(&cfi_lock, flags);
    return found;
}

uint32_t cfi_target_type(uint64_t target)
{
    uint64_t flags = spinlock_lock_irqsave(&cfi_lock);
    struct cfi_target *entry = cfi_first_type_locked(target);
    uint32_t type = entry != NULL ? entry->type : CFI_TYPE_NONE;

    spinlock_unlock_irqrestore(&cfi_lock, flags);
    return type;
}

const char *cfi_denial_name(enum cfi_denial reason)
{
    switch (reason) {
    case CFI_OK:
        return "ok";
    case CFI_DENY_ARGUMENT:
        return "invalid-argument";
    case CFI_DENY_UNREGISTERED:
        return "unregistered-target";
    case CFI_DENY_TYPE:
        return "type-mismatch";
    case CFI_DENY_RANGE:
        return "outside-text";
    case CFI_DENY_ENDBR:
        return "missing-endbr";
    case CFI_DENY_FULL:
        return "registry-full";
    default:
        return "unknown";
    }
}

void cfi_snapshot(struct cfi_stats *stats)
{
    uint64_t flags;

    if (stats == NULL) {
        return;
    }
    flags = spinlock_lock_irqsave(&cfi_lock);
    *stats = statistics;
    spinlock_unlock_irqrestore(&cfi_lock, flags);
}

bool cfi_get_target(uint32_t index, struct cfi_target_info *info)
{
    uint64_t flags;
    bool found = false;

    if (info == NULL || index >= CFI_REGISTRY_CAPACITY) {
        return false;
    }
    flags = spinlock_lock_irqsave(&cfi_lock);
    if (targets[index].address != 0u) {
        info->address = targets[index].address;
        info->type = targets[index].type;
        info->flags = targets[index].flags;
        info->reserved = targets[index].reserved;
        memcpy(info->name, targets[index].name, sizeof(info->name));
        found = true;
    }
    spinlock_unlock_irqrestore(&cfi_lock, flags);
    return found;
}

void cfi_report(void)
{
    struct cfi_stats snapshot;

    cfi_snapshot(&snapshot);
    pr_info("cfi: targets=%u ranges=%u checks=%llu allowed=%llu denied=%llu unregistered=%llu type=%llu range=%llu endbr=%llu",
            snapshot.targets, snapshot.ranges,
            (unsigned long long)snapshot.checks,
            (unsigned long long)snapshot.allowed,
            (unsigned long long)snapshot.denied,
            (unsigned long long)snapshot.denials[CFI_DENY_UNREGISTERED],
            (unsigned long long)snapshot.denials[CFI_DENY_TYPE],
            (unsigned long long)snapshot.denials[CFI_DENY_RANGE],
            (unsigned long long)snapshot.denials[CFI_DENY_ENDBR]);
}
