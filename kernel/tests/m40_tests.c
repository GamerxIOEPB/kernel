#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/cpu.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m40_tests.h>
#include <kernel/speculation.h>
#include <kernel/string.h>
#include <kernel/syscall.h>

/* Assembly labels from kernel/arch/x86_64/rsb.asm. */
extern const uint8_t __rsb_fill[];
extern const uint8_t __rsb_fill_end[];

static bool rsb_pattern_at(const uint8_t *sequence, size_t offset,
                           const uint8_t *pattern, size_t length)
{
    for (size_t i = 0; i < length; i++) {
        if (sequence[offset + i] != pattern[i]) {
            return false;
        }
    }
    return true;
}

static size_t rsb_find(const uint8_t *sequence, size_t length,
                       const uint8_t *pattern, size_t pattern_length)
{
    if (length < pattern_length) {
        return length;
    }
    for (size_t i = 0; i <= length - pattern_length; i++) {
        if (rsb_pattern_at(sequence, i, pattern, pattern_length)) {
            return i;
        }
    }
    return length;
}

static bool rsb_delta_ok(const struct speculation_stats *before,
                         const struct speculation_stats *after,
                         enum speculation_rsb_reason reason, bool fill)
{
    uint64_t reason_fills;
    uint64_t reason_skips;

    if (fill) {
        if (after->rsb_fills != before->rsb_fills + 1u ||
            after->rsb_skips != before->rsb_skips) {
            return false;
        }
    } else {
        if (after->rsb_skips != before->rsb_skips + 1u ||
            after->rsb_fills != before->rsb_fills) {
            return false;
        }
    }

    if (reason == SPEC_RSB_CONTEXT_SWITCH) {
        reason_fills = after->rsb_context_fills - before->rsb_context_fills;
        reason_skips = after->rsb_context_skips - before->rsb_context_skips;
    } else if (reason == SPEC_RSB_USER_EXIT) {
        reason_fills = after->rsb_user_exit_fills -
                       before->rsb_user_exit_fills;
        reason_skips = after->rsb_user_exit_skips -
                       before->rsb_user_exit_skips;
    } else {
        reason_fills = after->rsb_vm_entry_fills - before->rsb_vm_entry_fills;
        reason_skips = after->rsb_vm_entry_skips - before->rsb_vm_entry_skips;
    }

    return fill ? (reason_fills == 1u && reason_skips == 0u) :
                  (reason_fills == 0u && reason_skips == 1u);
}

void m40_test_rsb_shape(void)
{
    static const uint8_t pause_pattern[] = {0xF3u, 0x90u};
    static const uint8_t lfence_pattern[] = {0x0Fu, 0xAEu, 0xE8u};
    static const uint8_t adjust_pattern[] =
        {0x48u, 0x81u, 0xC4u, 0x00u, 0x01u, 0x00u, 0x00u};
    const uint8_t *sequence = __rsb_fill;
    size_t length = (size_t)(__rsb_fill_end - __rsb_fill);
    size_t call = rsb_find(sequence, length,
                           (const uint8_t[]){0xE8u}, 1u);
    size_t pause = rsb_find(sequence, length, pause_pattern,
                            sizeof(pause_pattern));
    size_t lfence = rsb_find(sequence, length, lfence_pattern,
                             sizeof(lfence_pattern));
    size_t adjust = rsb_find(sequence, length, adjust_pattern,
                             sizeof(adjust_pattern));
    size_t ret = rsb_find(sequence, length, (const uint8_t[]){0xC3u}, 1u);

    KTEST_ASSERT(length >= 20u && length <= 48u);
    KTEST_ASSERT(sequence[0] == 0xB9u);
    KTEST_ASSERT(call < length);
    KTEST_ASSERT(pause < length);
    KTEST_ASSERT(lfence < length);
    KTEST_ASSERT(adjust < length);
    KTEST_ASSERT(ret < length);
    KTEST_ASSERT(call < pause);
    KTEST_ASSERT(pause < lfence);
    KTEST_ASSERT(lfence < adjust);
    KTEST_ASSERT(adjust < ret);
    KTEST_ASSERT(sequence[length - 1u] == 0xC3u);
    KTEST_ASSERT(rsb_find(&sequence[ret + 1u], length - ret - 1u,
                          (const uint8_t[]){0xC3u}, 1u) ==
                 length - ret - 1u);

    pr_info("m40: rsb shape length=%u mov-call-pause-lfence-adjust-ret=yes",
            (unsigned int)length);
}

void m40_test_rsb_accounting(void)
{
    const struct speculation_info *info = speculation_get_info();
    struct speculation_stats before;
    struct speculation_stats after;
    int anchor_a = 0;
    int anchor_b = 0;
    bool fill = speculation_rsb_fill_required(info->ibrs_all, info->rsba);

    KTEST_ASSERT(info->rsb_fill_on == fill);
    KTEST_ASSERT(fill == !(info->ibrs_all && !info->rsba));

    speculation_snapshot(&before);
    speculation_context_switch(&anchor_a, &anchor_b);
    speculation_snapshot(&after);
    KTEST_ASSERT(rsb_delta_ok(&before, &after, SPEC_RSB_CONTEXT_SWITCH, fill));

    speculation_snapshot(&before);
    speculation_context_switch(&anchor_a, &anchor_a);
    speculation_snapshot(&after);
    KTEST_ASSERT(rsb_delta_ok(&before, &after, SPEC_RSB_CONTEXT_SWITCH, fill));

    speculation_snapshot(&before);
    speculation_user_exit();
    speculation_snapshot(&after);
    KTEST_ASSERT(rsb_delta_ok(&before, &after, SPEC_RSB_USER_EXIT, fill));

    speculation_snapshot(&before);
    speculation_l1tf_vm_entry();
    speculation_snapshot(&after);
    KTEST_ASSERT(rsb_delta_ok(&before, &after, SPEC_RSB_VM_ENTRY, fill));

    pr_info("m40: rsb accounting fills=%llu skips=%llu context=%llu user_exit=%llu vm_entry=%llu policy=%s",
            (unsigned long long)after.rsb_fills,
            (unsigned long long)after.rsb_skips,
            (unsigned long long)after.rsb_context_fills,
            (unsigned long long)after.rsb_user_exit_fills,
            (unsigned long long)after.rsb_vm_entry_fills,
            info->rsb_fill_on ? "fill" : "skip-ibrs-all");
}

void m40_test_bhi_decode(void)
{
    const struct speculation_info *info = speculation_get_info();
    const struct cpu_info *cpu = cpu_get_info();
    struct cpuid_result leaf7 = {0u, 0u, 0u, 0u};
    struct cpuid_result bhi = {0u, 0u, 0u, 0u};
    bool intel = strcmp(cpu->vendor, "GenuineIntel") == 0;

    KTEST_ASSERT(!speculation_bhi_decode_no(0u));
    KTEST_ASSERT(speculation_bhi_decode_no(ARCH_CAP_BHI_NO));
    KTEST_ASSERT(!speculation_bhi_decode_ctrl(0u));
    KTEST_ASSERT(speculation_bhi_decode_ctrl(SPEC_CPUID_BHI_CTRL));

    KTEST_ASSERT(info->bhi_no ==
                 speculation_bhi_decode_no(info->arch_capabilities));
    KTEST_ASSERT(info->bhi_vulnerable == (intel && !info->bhi_no));

    if (intel && cpu->max_basic_leaf >= 7u) {
        leaf7 = cpu_cpuid(7, 0);
        if (leaf7.eax >= 2u) {
            bhi = cpu_cpuid(7, 2);
        }
    }
    KTEST_ASSERT(info->has_bhi_ctrl ==
                 speculation_bhi_decode_ctrl(bhi.edx));

    pr_info("m40: bhi decode no=%s ctrl=%s vulnerable=%s",
            cpu_bool_string(info->bhi_no),
            cpu_bool_string(info->has_bhi_ctrl),
            cpu_bool_string(info->bhi_vulnerable));
}

void m40_test_bhi_controls(void)
{
    const struct speculation_info *info = speculation_get_info();
    struct speculation_stats stats;
    bool attempt = speculation_bhi_control_available(
        info->has_bhi_ctrl, info->bhi_vulnerable, info->has_ibrs_ibpb);
    const char *state;

    speculation_snapshot(&stats);
    KTEST_ASSERT(!speculation_bhi_control_available(false, true, true));
    KTEST_ASSERT(!speculation_bhi_control_available(true, false, true));
    KTEST_ASSERT(!speculation_bhi_control_available(true, true, false));
    KTEST_ASSERT(speculation_bhi_control_available(true, true, true));

    if (attempt) {
        KTEST_ASSERT(stats.bhi_ctrl_writes >= info->cpus_configured);
        KTEST_ASSERT(info->bhi_dis_s_on || stats.bhi_ctrl_failures != 0u);
    } else {
        KTEST_ASSERT(stats.bhi_ctrl_writes == 0u);
        KTEST_ASSERT(stats.bhi_ctrl_skips != 0u);
        KTEST_ASSERT(!info->bhi_dis_s_on);
    }

    state = speculation_bhi_state_name();
    KTEST_ASSERT(strlen(state) != 0u);
    if (!info->bhi_vulnerable) {
        KTEST_ASSERT(strcmp(state, "not-affected") == 0);
    } else if (info->bhi_dis_s_on) {
        KTEST_ASSERT(strcmp(state, "disabled") == 0);
    } else if (stats.bhi_ctrl_failures != 0u) {
        KTEST_ASSERT(strcmp(state, "failed") == 0);
    } else {
        KTEST_ASSERT(strcmp(state, "unsupported") == 0);
    }

    pr_info("m40: bhi controls state=%s attempt=%s writes=%llu failures=%llu skips=%llu",
            state, cpu_bool_string(attempt),
            (unsigned long long)stats.bhi_ctrl_writes,
            (unsigned long long)stats.bhi_ctrl_failures,
            (unsigned long long)stats.bhi_ctrl_skips);
}

void m40_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M47_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M40_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_AUDIT_STREAM));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));

    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0u);
    }

    pr_info("m40: syscall table unchanged count=%u abi=%u",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX);
}
