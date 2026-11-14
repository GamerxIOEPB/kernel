#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/atomic.h>
#include <kernel/audit.h>
#include <kernel/cfi.h>
#include <kernel/cpu.h>
#include <kernel/livepatch.h>
#include <kernel/lockdown.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/paging.h>
#include <kernel/smp.h>
#include <kernel/spinlock.h>
#include <kernel/string.h>

#define LIVEPATCH_QUIESCE_TIMEOUT_SECONDS 2u

struct livepatch_site {
    char name[LIVEPATCH_NAME_MAX];
    uint64_t target;
    uint64_t replacement;
    uint8_t original[LIVEPATCH_PATCH_SIZE];
    bool registered;
    bool applied;
    uint64_t applies;
    uint64_t rollbacks;
};

struct livepatch_quiesce_state {
    volatile uint32_t entered;
    volatile uint32_t released;
    uint32_t expected;
    uint32_t sent_mask;
};

extern char __text_start[];
extern char __text_end[];

static const uint8_t livepatch_nop[LIVEPATCH_PATCH_SIZE] = {
    0x0Fu, 0x1Fu, 0x44u, 0x00u, 0x00u,
};

static struct livepatch_site sites[LIVEPATCH_MAX_SITES];
static struct livepatch_stats statistics;
static struct livepatch_quiesce_state quiesce;
static struct spinlock livepatch_lock = SPINLOCK_INITIALIZER;
static bool initialized;

static bool livepatch_in_text(uint64_t address, size_t length)
{
    uint64_t start = (uint64_t)(uintptr_t)__text_start;
    uint64_t end = (uint64_t)(uintptr_t)__text_end;

    return address >= start && address < end &&
           length <= (size_t)(end - address);
}

static bool livepatch_read_bytes(uint64_t address, uint8_t *bytes)
{
    if (!livepatch_in_text(address, LIVEPATCH_PATCH_SIZE)) {
        return false;
    }
    memcpy(bytes, (const void *)(uintptr_t)address, LIVEPATCH_PATCH_SIZE);
    return true;
}

static bool livepatch_write_bytes(uint64_t address, const uint8_t *bytes)
{
    uint64_t physical;
    uint8_t *alias;

    physical = paging_virt_to_phys(address);
    if (physical == 0) {
        return false;
    }
    alias = paging_phys_to_virt(physical);
    if (alias == NULL) {
        return false;
    }
    memcpy(alias, bytes, LIVEPATCH_PATCH_SIZE);
    cpu_serialize();
    return true;
}

static bool livepatch_bytes_equal(uint64_t address, const uint8_t *expected)
{
    uint8_t current[LIVEPATCH_PATCH_SIZE];

    if (!livepatch_read_bytes(address, current)) {
        return false;
    }
    return memcmp(current, expected, LIVEPATCH_PATCH_SIZE) == 0;
}

static void livepatch_build_jump(uint64_t target, uint64_t replacement,
                                 uint8_t jump[LIVEPATCH_PATCH_SIZE])
{
    int64_t displacement = (int64_t)(replacement - (target +
                                                    LIVEPATCH_PATCH_SIZE));
    int32_t relative = (int32_t)displacement;

    jump[0] = 0xE9u;
    memcpy(&jump[1], &relative, sizeof(relative));
}

static uint64_t livepatch_quiesce_deadline(void)
{
    const struct cpu_info *cpu = cpu_get_info();
    uint64_t frequency = 1000000000ull;

    if (cpu != NULL && cpu->tsc_frequency != 0) {
        frequency = cpu->tsc_frequency;
    }
    return cpu_read_tsc() +
           frequency * LIVEPATCH_QUIESCE_TIMEOUT_SECONDS;
}

static bool livepatch_quiesce_expired(uint64_t deadline)
{
    return cpu_read_tsc() >= deadline;
}

static void livepatch_quiesce_callback(void *argument)
{
    struct livepatch_quiesce_state *state = argument;

    atomic_fetch_add(&state->entered, 1u);
    while (!atomic_load_acquire(&state->released)) {
        cpu_relax();
    }
}

static bool livepatch_quiesce_begin(void)
{
    uint32_t current = smp_current_cpu();
    uint32_t cpus = smp_cpu_count();
    uint64_t deadline;

    if (smp_online_count() <= 1u) {
        return true;
    }

    memset(&quiesce, 0, sizeof(quiesce));
    for (uint32_t index = 0; index < cpus; index++) {
        if (index == current || !smp_cpu_is_online(index)) {
            continue;
        }
        if (!smp_call_async(index, livepatch_quiesce_callback, &quiesce)) {
            atomic_store_release(&quiesce.released, 1u);
            for (uint32_t wait = 0; wait < cpus; wait++) {
                if ((quiesce.sent_mask & (1u << wait)) != 0) {
                    (void)smp_call_wait(wait);
                }
            }
            return false;
        }
        quiesce.sent_mask |= 1u << index;
        quiesce.expected++;
    }

    deadline = livepatch_quiesce_deadline();
    while (atomic_load_acquire(&quiesce.entered) < quiesce.expected) {
        if (livepatch_quiesce_expired(deadline)) {
            atomic_store_release(&quiesce.released, 1u);
            for (uint32_t wait = 0; wait < cpus; wait++) {
                if ((quiesce.sent_mask & (1u << wait)) != 0) {
                    (void)smp_call_wait(wait);
                }
            }
            return false;
        }
        cpu_relax();
    }

    statistics.quiesce_calls++;
    statistics.quiesced_cpus += quiesce.expected;
    return true;
}

static void livepatch_quiesce_end(void)
{
    uint32_t current = smp_current_cpu();
    uint32_t cpus = smp_cpu_count();

    atomic_store_release(&quiesce.released, 1u);
    for (uint32_t index = 0; index < cpus; index++) {
        if (index == current ||
            (quiesce.sent_mask & (1u << index)) == 0) {
            continue;
        }
        (void)smp_call_wait(index);
    }
}

static uint32_t livepatch_site_count(void)
{
    uint32_t count = 0;

    for (uint32_t index = 0; index < LIVEPATCH_MAX_SITES; index++) {
        if (sites[index].registered) {
            count++;
        }
    }
    return count;
}

static uint32_t livepatch_applied_count(void)
{
    uint32_t count = 0;

    for (uint32_t index = 0; index < LIVEPATCH_MAX_SITES; index++) {
        if (sites[index].registered && sites[index].applied) {
            count++;
        }
    }
    return count;
}

void livepatch_init(void)
{
    if (initialized) {
        return;
    }
    memset(sites, 0, sizeof(sites));
    memset(&statistics, 0, sizeof(statistics));
    memset(&quiesce, 0, sizeof(quiesce));
    initialized = true;
}

long livepatch_register(const char *name, void *target, void *replacement)
{
    uint64_t target_address;
    uint64_t replacement_address;
    uint8_t original[LIVEPATCH_PATCH_SIZE];
    uint32_t slot = LIVEPATCH_MAX_SITES;
    uint64_t flags;
    long result = -UAPI_ENOSPC;

    if (!initialized) {
        livepatch_init();
    }
    if (name == NULL || name[0] == '\0' || target == NULL ||
        replacement == NULL) {
        return -UAPI_EINVAL;
    }
    if (strlen(name) >= LIVEPATCH_NAME_MAX) {
        return -UAPI_EINVAL;
    }

    target_address = (uint64_t)(uintptr_t)target;
    replacement_address = (uint64_t)(uintptr_t)replacement;
    if (!livepatch_in_text(target_address, LIVEPATCH_PATCH_SIZE) ||
        !livepatch_in_text(replacement_address, 1u)) {
        return -UAPI_EINVAL;
    }
    if ((target_address & (KERNEL_PAGE_SIZE - 1ull)) >
        KERNEL_PAGE_SIZE - LIVEPATCH_PATCH_SIZE) {
        return -UAPI_EINVAL;
    }
    if (replacement_address == target_address) {
        return -UAPI_EINVAL;
    }
    {
        int64_t displacement = (int64_t)(replacement_address -
                                          (target_address +
                                           LIVEPATCH_PATCH_SIZE));
        if (displacement < INT32_MIN || displacement > INT32_MAX) {
            return -UAPI_EINVAL;
        }
    }
    if (!livepatch_read_bytes(target_address, original) ||
        memcmp(original, livepatch_nop, LIVEPATCH_PATCH_SIZE) != 0) {
        return -UAPI_EINVAL;
    }

    flags = spinlock_lock_irqsave(&livepatch_lock);
    for (uint32_t index = 0; index < LIVEPATCH_MAX_SITES; index++) {
        if (!sites[index].registered) {
            slot = index;
            break;
        }
        if (sites[index].target == target_address) {
            spinlock_unlock_irqrestore(&livepatch_lock, flags);
            return -UAPI_EEXIST;
        }
    }
    if (slot == LIVEPATCH_MAX_SITES) {
        statistics.failures++;
        spinlock_unlock_irqrestore(&livepatch_lock, flags);
        return result;
    }
    if (cfi_register(replacement_address, CFI_TYPE_LIVEPATCH, name) != 0) {
        statistics.failures++;
        spinlock_unlock_irqrestore(&livepatch_lock, flags);
        return -UAPI_EACCES;
    }

    memset(&sites[slot], 0, sizeof(sites[slot]));
    strlcpy(sites[slot].name, name, sizeof(sites[slot].name));
    sites[slot].target = target_address;
    sites[slot].replacement = replacement_address;
    memcpy(sites[slot].original, original, LIVEPATCH_PATCH_SIZE);
    sites[slot].registered = true;
    statistics.registrations++;
    statistics.sites = livepatch_site_count();
    (void)audit_emit(AUDIT_TYPE_LIVEPATCH_REGISTER, 0, (uint64_t)slot,
                     target_address);
    spinlock_unlock_irqrestore(&livepatch_lock, flags);
    return (long)slot;
}

long livepatch_apply(uint32_t id)
{
    struct livepatch_site *site;
    uint8_t jump[LIVEPATCH_PATCH_SIZE];
    bool written;
    uint64_t flags;
    enum cfi_denial cfi_reason = CFI_OK;

    if (id >= LIVEPATCH_MAX_SITES) {
        return -UAPI_EINVAL;
    }

    flags = spinlock_lock_irqsave(&livepatch_lock);
    site = &sites[id];
    if (!site->registered) {
        spinlock_unlock_irqrestore(&livepatch_lock, flags);
        return -UAPI_EINVAL;
    }
    if (!lockdown_livepatch_permitted()) {
        statistics.denials++;
        statistics.failures++;
        (void)audit_emit(AUDIT_TYPE_LIVEPATCH_DENIED, -UAPI_EPERM,
                         (uint64_t)id, 0);
        spinlock_unlock_irqrestore(&livepatch_lock, flags);
        return -UAPI_EPERM;
    }
    if (site->applied) {
        statistics.failures++;
        spinlock_unlock_irqrestore(&livepatch_lock, flags);
        return -UAPI_EBUSY;
    }
    if (cfi_check(site->replacement, CFI_TYPE_LIVEPATCH, &cfi_reason) != 0) {
        statistics.denials++;
        statistics.failures++;
        (void)audit_emit(AUDIT_TYPE_LIVEPATCH_DENIED, -UAPI_EACCES,
                         (uint64_t)id, site->replacement);
        pr_warn("livepatch: CFI denied replacement=0x%llx reason=%s",
                (unsigned long long)site->replacement,
                cfi_denial_name(cfi_reason));
        spinlock_unlock_irqrestore(&livepatch_lock, flags);
        return -UAPI_EACCES;
    }
    if (!livepatch_bytes_equal(site->target, site->original)) {
        statistics.failures++;
        (void)audit_emit(AUDIT_TYPE_LIVEPATCH_APPLY, -UAPI_EIO,
                         (uint64_t)id, site->target);
        spinlock_unlock_irqrestore(&livepatch_lock, flags);
        return -UAPI_EIO;
    }

    livepatch_build_jump(site->target, site->replacement, jump);
    if (!livepatch_quiesce_begin()) {
        statistics.failures++;
        (void)audit_emit(AUDIT_TYPE_LIVEPATCH_APPLY, -UAPI_EIO,
                         (uint64_t)id, site->target);
        spinlock_unlock_irqrestore(&livepatch_lock, flags);
        return -UAPI_EIO;
    }
    written = livepatch_write_bytes(site->target, jump);
    if (written) {
        written = livepatch_bytes_equal(site->target, jump);
    }
    livepatch_quiesce_end();
    if (!written) {
        if (!livepatch_bytes_equal(site->target, site->original)) {
            (void)livepatch_write_bytes(site->target, site->original);
        }
        statistics.failures++;
        (void)audit_emit(AUDIT_TYPE_LIVEPATCH_APPLY, -UAPI_EIO,
                         (uint64_t)id, site->target);
        spinlock_unlock_irqrestore(&livepatch_lock, flags);
        return -UAPI_EIO;
    }

    site->applied = true;
    site->applies++;
    statistics.applies++;
    statistics.applied = livepatch_applied_count();
    (void)audit_emit(AUDIT_TYPE_LIVEPATCH_APPLY, 0, (uint64_t)id, site->target);
    spinlock_unlock_irqrestore(&livepatch_lock, flags);
    return 0;
}

long livepatch_rollback(uint32_t id)
{
    struct livepatch_site *site;
    uint8_t jump[LIVEPATCH_PATCH_SIZE];
    uint64_t flags;
    bool restored;

    if (id >= LIVEPATCH_MAX_SITES) {
        return -UAPI_EINVAL;
    }

    flags = spinlock_lock_irqsave(&livepatch_lock);
    site = &sites[id];
    if (!site->registered || !site->applied) {
        spinlock_unlock_irqrestore(&livepatch_lock, flags);
        return -UAPI_EINVAL;
    }

    livepatch_build_jump(site->target, site->replacement, jump);
    if (!livepatch_bytes_equal(site->target, jump)) {
        statistics.failures++;
        (void)audit_emit(AUDIT_TYPE_LIVEPATCH_ROLLBACK, -UAPI_EIO,
                         (uint64_t)id, site->target);
        spinlock_unlock_irqrestore(&livepatch_lock, flags);
        return -UAPI_EIO;
    }

    if (!livepatch_quiesce_begin()) {
        statistics.failures++;
        (void)audit_emit(AUDIT_TYPE_LIVEPATCH_ROLLBACK, -UAPI_EIO,
                         (uint64_t)id, site->target);
        spinlock_unlock_irqrestore(&livepatch_lock, flags);
        return -UAPI_EIO;
    }
    restored = livepatch_write_bytes(site->target, site->original);
    if (restored) {
        restored = livepatch_bytes_equal(site->target, site->original);
    }
    livepatch_quiesce_end();
    if (!restored) {
        statistics.failures++;
        (void)audit_emit(AUDIT_TYPE_LIVEPATCH_ROLLBACK, -UAPI_EIO,
                         (uint64_t)id, site->target);
        spinlock_unlock_irqrestore(&livepatch_lock, flags);
        return -UAPI_EIO;
    }

    site->applied = false;
    site->rollbacks++;
    statistics.rollbacks++;
    statistics.applied = livepatch_applied_count();
    (void)audit_emit(AUDIT_TYPE_LIVEPATCH_ROLLBACK, 0, (uint64_t)id,
                     site->target);
    spinlock_unlock_irqrestore(&livepatch_lock, flags);
    return 0;
}

bool livepatch_get_info(uint32_t id, struct livepatch_info *info)
{
    const struct livepatch_site *site;
    uint64_t flags;

    if (info == NULL || id >= LIVEPATCH_MAX_SITES) {
        return false;
    }

    flags = spinlock_lock_irqsave(&livepatch_lock);
    site = &sites[id];
    if (!site->registered) {
        spinlock_unlock_irqrestore(&livepatch_lock, flags);
        return false;
    }
    memset(info, 0, sizeof(*info));
    strlcpy(info->name, site->name, sizeof(info->name));
    info->target = site->target;
    info->replacement = site->replacement;
    memcpy(info->original, site->original, LIVEPATCH_PATCH_SIZE);
    if (!livepatch_read_bytes(site->target, info->current)) {
        memcpy(info->current, site->original, LIVEPATCH_PATCH_SIZE);
    }
    info->registered = site->registered;
    info->applied = site->applied;
    info->applies = site->applies;
    info->rollbacks = site->rollbacks;
    spinlock_unlock_irqrestore(&livepatch_lock, flags);
    return true;
}

const struct livepatch_stats *livepatch_get_stats(void)
{
    return &statistics;
}

void livepatch_report(void)
{
    pr_info("livepatch: sites=%u applied=%u capacity=%u text=0x%llx-0x%llx",
            (unsigned int)livepatch_site_count(),
            (unsigned int)livepatch_applied_count(),
            (unsigned int)LIVEPATCH_MAX_SITES,
            (unsigned long long)(uintptr_t)__text_start,
            (unsigned long long)(uintptr_t)__text_end);
}
