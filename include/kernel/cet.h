#ifndef KERNEL_CET_H
#define KERNEL_CET_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Control-flow Enforcement Technology accounting. The kernel enables
 * supervisor IBT when CPUID reports it and user shadow stacks when SHSTK is
 * available. Faults are always attributed to the privilege level that raised
 * them: a ring-3 #CP terminates the process, while a ring-0 #CP is a fatal
 * kernel bug handled by the normal panic path.
 */
struct cet_stats {
    uint64_t shadow_stack_maps;
    uint64_t shadow_stack_pages;
    uint64_t shadow_stack_forks;
    uint64_t shadow_stack_faults;
    uint64_t user_cp_faults;
    uint64_t user_ret_faults;
    uint64_t user_iret_faults;
    uint64_t user_endbr_faults;
    uint64_t user_cp_other;
};

const struct cet_stats *cet_get_stats(void);

/* Human-readable name for the #CP error-code cause field. */
const char *cet_cp_reason(uint64_t error_code);

void cet_record_shadow_stack_map(uint64_t pages);
void cet_record_shadow_stack_fork(void);
void cet_record_shadow_stack_fault(void);
void cet_record_user_cp(uint64_t error_code);
void cet_report(void);

#endif /* KERNEL_CET_H */
