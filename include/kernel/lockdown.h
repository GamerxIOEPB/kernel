#ifndef KERNEL_LOCKDOWN_H
#define KERNEL_LOCKDOWN_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Lockdown is monotonic: a running kernel may tighten the policy but can never
 * relax it. The boot default is LOCKDOWN_NONE so the normal test and release
 * paths are unchanged until a policy transition is explicitly requested.
 */
enum lockdown_level {
    LOCKDOWN_NONE = 0,
    LOCKDOWN_INTEGRITY = 1,
    LOCKDOWN_CONFIDENTIALITY = 2,
    LOCKDOWN_LEVEL_MAX = LOCKDOWN_CONFIDENTIALITY,
};

void lockdown_init(void);
void lockdown_report(void);

/*
 * Boot policy parsing is side-effect free. A valid "lockdown=<level>" token
 * sets *present and *level to the highest level named by any token; zero
 * returns mean the command line was syntactically valid. lockdown_apply_boot
 * applies the requested level monotonically and audits the boot decision.
 */
int lockdown_parse_boot(const char *cmdline, enum lockdown_level *level,
                        bool *present);
int lockdown_apply_boot(const char *cmdline);

enum lockdown_level lockdown_get(void);
int lockdown_set(enum lockdown_level level);

bool lockdown_module_load_permitted(void);
bool lockdown_livepatch_permitted(void);

uint64_t lockdown_transitions(void);
uint64_t lockdown_denials(void);

#endif /* KERNEL_LOCKDOWN_H */
