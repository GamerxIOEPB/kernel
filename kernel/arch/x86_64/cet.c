#include <stdbool.h>
#include <stdint.h>

#include <kernel/cet.h>
#include <kernel/cpu.h>
#include <kernel/log.h>

static struct cet_stats statistics;

const struct cet_stats *cet_get_stats(void)
{
    return &statistics;
}

const char *cet_cp_reason(uint64_t error_code)
{
    switch (error_code & CET_CP_EC_MASK) {
    case CET_CP_NEAR_RET:
        return "near ret";
    case CET_CP_FAR_IRET:
        return "far/iret";
    case CET_CP_ENDBR:
        return "endbranch";
    case CET_CP_RSTORSSP:
        return "rstorssp";
    case CET_CP_SETSSBSY:
        return "setssbsy";
    default:
        return "unknown";
    }
}

void cet_record_shadow_stack_map(uint64_t pages)
{
    statistics.shadow_stack_maps++;
    statistics.shadow_stack_pages += pages;
}

void cet_record_shadow_stack_fork(void)
{
    statistics.shadow_stack_forks++;
}

void cet_record_shadow_stack_fault(void)
{
    statistics.shadow_stack_faults++;
}

void cet_record_user_cp(uint64_t error_code)
{
    statistics.user_cp_faults++;

    switch (error_code & CET_CP_EC_MASK) {
    case CET_CP_NEAR_RET:
        statistics.user_ret_faults++;
        break;
    case CET_CP_FAR_IRET:
        statistics.user_iret_faults++;
        break;
    case CET_CP_ENDBR:
        statistics.user_endbr_faults++;
        break;
    default:
        statistics.user_cp_other++;
        break;
    }
}

void cet_report(void)
{
    const struct cpu_controls *controls = cpu_get_controls();
    const struct cpu_info *info = cpu_get_info();

    pr_info("cet: ss=%s ibt=%s cr4_cet=%s kernel_ibt=%s user_shstk=%s",
            info->has_cet_ss ? "yes" : "no",
            info->has_cet_ibt ? "yes" : "no",
            controls->cet_enabled ? "yes" : "no",
            controls->kernel_ibt_enabled ? "yes" : "no",
            controls->user_shstk_enabled ? "yes" : "no");
    pr_info("cet: maps=%llu pages=%llu forks=%llu ss_faults=%llu user_cp=%llu ret=%llu iret=%llu endbr=%llu other=%llu",
            (unsigned long long)statistics.shadow_stack_maps,
            (unsigned long long)statistics.shadow_stack_pages,
            (unsigned long long)statistics.shadow_stack_forks,
            (unsigned long long)statistics.shadow_stack_faults,
            (unsigned long long)statistics.user_cp_faults,
            (unsigned long long)statistics.user_ret_faults,
            (unsigned long long)statistics.user_iret_faults,
            (unsigned long long)statistics.user_endbr_faults,
            (unsigned long long)statistics.user_cp_other);
}
