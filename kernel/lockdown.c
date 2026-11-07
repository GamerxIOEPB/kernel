#include <stdbool.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/atomic.h>
#include <kernel/audit.h>
#include <kernel/lockdown.h>
#include <kernel/log.h>

static volatile uint32_t policy_level = LOCKDOWN_NONE;
static uint64_t transitions;
static uint64_t denials;

void lockdown_init(void)
{
    atomic_store_release(&policy_level, LOCKDOWN_NONE);
    transitions = 0;
    denials = 0;
    (void)audit_emit(AUDIT_TYPE_LOCKDOWN_SET, 0, LOCKDOWN_NONE,
                     LOCKDOWN_NONE);
}

enum lockdown_level lockdown_get(void)
{
    return (enum lockdown_level)atomic_load_acquire(&policy_level);
}

int lockdown_set(enum lockdown_level level)
{
    uint32_t requested = (uint32_t)level;
    uint32_t current = atomic_load_acquire(&policy_level);

    if (requested > LOCKDOWN_LEVEL_MAX) {
        return -UAPI_EINVAL;
    }
    if (requested == current) {
        return 0;
    }
    if (requested < current) {
        denials++;
        (void)audit_emit(AUDIT_TYPE_LOCKDOWN_DENIED, -UAPI_EPERM, requested,
                         current);
        return -UAPI_EPERM;
    }

    atomic_store_release(&policy_level, requested);
    transitions++;
    (void)audit_emit(AUDIT_TYPE_LOCKDOWN_SET, 0, requested, current);
    return 0;
}

bool lockdown_module_load_permitted(void)
{
    return lockdown_get() < LOCKDOWN_INTEGRITY;
}

bool lockdown_livepatch_permitted(void)
{
    return lockdown_get() < LOCKDOWN_CONFIDENTIALITY;
}

uint64_t lockdown_transitions(void)
{
    return transitions;
}

uint64_t lockdown_denials(void)
{
    return denials;
}

void lockdown_report(void)
{
    static const char *const names[] = {
        "none",
        "integrity",
        "confidentiality",
    };
    enum lockdown_level level = lockdown_get();

    pr_info("lockdown: level=%s transitions=%llu denials=%llu",
            names[(uint32_t)level <= LOCKDOWN_LEVEL_MAX ? (uint32_t)level : 0u],
            (unsigned long long)transitions,
            (unsigned long long)denials);
}
