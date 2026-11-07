#include <stdbool.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/atomic.h>
#include <kernel/audit.h>
#include <kernel/lockdown.h>
#include <kernel/log.h>
#include <kernel/string.h>

static volatile uint32_t policy_level = LOCKDOWN_NONE;
static uint64_t transitions;
static uint64_t denials;
static bool boot_parameter_present;
static enum lockdown_level boot_requested;

static bool lockdown_level_from_name(const char *value, size_t length,
                                     enum lockdown_level *level)
{
    if (length == 4u && strncmp(value, "none", 4) == 0) {
        *level = LOCKDOWN_NONE;
        return true;
    }
    if (length == 9u && strncmp(value, "integrity", 9) == 0) {
        *level = LOCKDOWN_INTEGRITY;
        return true;
    }
    if (length == 15u && strncmp(value, "confidentiality", 15) == 0) {
        *level = LOCKDOWN_CONFIDENTIALITY;
        return true;
    }
    if (length == 1u && value[0] >= '0' && value[0] <= '2') {
        *level = (enum lockdown_level)(value[0] - '0');
        return true;
    }
    return false;
}

int lockdown_parse_boot(const char *cmdline, enum lockdown_level *level,
                        bool *present)
{
    size_t position = 0;

    if (cmdline == NULL || level == NULL || present == NULL) {
        return -UAPI_EINVAL;
    }
    *level = LOCKDOWN_NONE;
    *present = false;

    while (cmdline[position] != '\0') {
        size_t start;
        size_t end;
        size_t length;
        enum lockdown_level requested;

        while (cmdline[position] == ' ' || cmdline[position] == '\t' ||
               cmdline[position] == '\n' || cmdline[position] == '\r') {
            position++;
        }
        start = position;
        while (cmdline[position] != '\0' &&
               cmdline[position] != ' ' && cmdline[position] != '\t' &&
               cmdline[position] != '\n' && cmdline[position] != '\r') {
            position++;
        }
        end = position;
        length = end - start;
        if (length < 9u ||
            strncmp(&cmdline[start], "lockdown=", 9) != 0) {
            continue;
        }
        if (!lockdown_level_from_name(&cmdline[start + 9u], length - 9u,
                                      &requested)) {
            return -UAPI_EINVAL;
        }
        *present = true;
        if (requested > *level) {
            *level = requested;
        }
    }
    return 0;
}

int lockdown_apply_boot(const char *cmdline)
{
    enum lockdown_level requested;
    enum lockdown_level previous;
    bool present;
    int status = lockdown_parse_boot(cmdline, &requested, &present);

    if (status != 0) {
        pr_warn("lockdown: ignoring an invalid boot parameter");
        return status;
    }
    if (!present) {
        return 0;
    }

    previous = lockdown_get();
    status = lockdown_set(requested);
    if (status != 0) {
        pr_warn("lockdown: boot policy request rejected (%d)", status);
        return status;
    }

    boot_parameter_present = true;
    boot_requested = requested;
    (void)audit_emit(AUDIT_TYPE_LOCKDOWN_BOOT, 0, (uint64_t)requested,
                     (uint64_t)previous);
    return 0;
}

void lockdown_init(void)
{
    atomic_store_release(&policy_level, LOCKDOWN_NONE);
    transitions = 0;
    denials = 0;
    boot_parameter_present = false;
    boot_requested = LOCKDOWN_NONE;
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

    pr_info("lockdown: level=%s transitions=%llu denials=%llu boot=%s",
            names[(uint32_t)level <= LOCKDOWN_LEVEL_MAX ? (uint32_t)level : 0u],
            (unsigned long long)transitions,
            (unsigned long long)denials,
            boot_parameter_present ?
                names[(uint32_t)boot_requested <= LOCKDOWN_LEVEL_MAX ?
                      (uint32_t)boot_requested : 0u] : "default");
}
