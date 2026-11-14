#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/cpu.h>
#include <kernel/gdt.h>
#include <kernel/log.h>
#include <kernel/speculation.h>
#include <kernel/string.h>

static struct speculation_info spec_info;
static struct speculation_stats spec_stats;
static bool spec_initialized;

static void stats_add(uint64_t *counter)
{
    (void)__atomic_fetch_add(counter, 1u, __ATOMIC_RELAXED);
}

const char *speculation_spectre_v2_mode(void)
{
    if (!spec_initialized) {
        speculation_init();
    }
    return spec_info.ibrs_on ? "retpoline+ibrs" : "retpoline";
}

void speculation_init(void)
{
    struct cpuid_result leaf7 = {0u, 0u, 0u, 0u};
    const struct cpu_info *cpu;

    if (spec_initialized) {
        return;
    }

    memset(&spec_info, 0, sizeof(spec_info));
    memset(&spec_stats, 0, sizeof(spec_stats));
    spec_info.retpoline = true;

    cpu = cpu_get_info();
    if (cpu != NULL && cpu->max_basic_leaf >= 7u) {
        leaf7 = cpu_cpuid(7, 0);
    }

    spec_info.has_md_clear = (leaf7.edx & SPEC_CPUID_MD_CLEAR) != 0;
    spec_info.has_ibrs_ibpb = (leaf7.edx & SPEC_CPUID_IBRS_IBPB) != 0;
    spec_info.has_stibp = (leaf7.edx & SPEC_CPUID_STIBP) != 0;
    spec_info.has_l1d_flush = (leaf7.edx & SPEC_CPUID_L1D_FLUSH) != 0;
    spec_info.has_arch_capabilities = (leaf7.edx & SPEC_CPUID_ARCH_CAPS) != 0;
    spec_info.has_ssbd = (leaf7.edx & SPEC_CPUID_SSBD) != 0;
    spec_info.has_rtm = (leaf7.ebx & SPEC_CPUID_RTM) != 0;

    if (spec_info.has_arch_capabilities) {
        spec_info.arch_capabilities =
            cpu_read_msr(MSR_IA32_ARCH_CAPABILITIES);
    }
    spec_info.rdcl_no =
        (spec_info.arch_capabilities & ARCH_CAP_RDCL_NO) != 0;
    spec_info.ibrs_all =
        (spec_info.arch_capabilities & ARCH_CAP_IBRS_ALL) != 0;
    spec_info.ssb_no =
        (spec_info.arch_capabilities & ARCH_CAP_SSB_NO) != 0;
    spec_info.mds_no =
        (spec_info.arch_capabilities & ARCH_CAP_MDS_NO) != 0;
    spec_info.taa_no =
        (spec_info.arch_capabilities & ARCH_CAP_TAA_NO) != 0;
    spec_info.has_tsx_ctrl =
        (spec_info.arch_capabilities & ARCH_CAP_TSX_CTRL) != 0;

    /*
     * Without the architectural capability MSR there is no way to prove that
     * a CPU is unaffected, so the conservative decision is "vulnerable" and
     * the available architectural mitigation is applied.
     */
    spec_info.mds_vulnerable = !spec_info.mds_no;
    spec_info.taa_vulnerable = !spec_info.taa_no && spec_info.has_rtm;
    spec_info.l1tf_vulnerable = !spec_info.rdcl_no;
    spec_info.ssb_vulnerable = !spec_info.ssb_no;

    spec_info.ibpb_on = spec_info.has_ibrs_ibpb;
    spec_info.l1d_flush_on =
        spec_info.l1tf_vulnerable && spec_info.has_l1d_flush;
    /*
     * The TAA fallback depends on whether the TSX disable takes effect; the
     * per-CPU control write below refines this value.
     */
    spec_info.verw_on = spec_info.has_md_clear &&
                        (spec_info.mds_vulnerable || spec_info.taa_vulnerable);

    spec_initialized = true;
}

void speculation_apply_controls(void)
{
    uint64_t ctrl = 0;
    uint64_t readback;

    if (!spec_initialized) {
        speculation_init();
    }

    if (spec_info.has_ibrs_ibpb) {
        ctrl |= SPEC_CTRL_IBRS;
    }
    if (spec_info.has_stibp) {
        ctrl |= SPEC_CTRL_STIBP;
    }
    if (spec_info.has_ssbd && spec_info.ssb_vulnerable) {
        ctrl |= SPEC_CTRL_SSBD;
    }

    if (ctrl != 0) {
        cpu_write_msr(MSR_IA32_SPEC_CTRL, ctrl);
        readback = cpu_read_msr(MSR_IA32_SPEC_CTRL);
        spec_info.spec_ctrl = readback;
        spec_info.ibrs_on =
            spec_info.has_ibrs_ibpb && (readback & SPEC_CTRL_IBRS) != 0;
        spec_info.stibp_on =
            spec_info.has_stibp && (readback & SPEC_CTRL_STIBP) != 0;
        spec_info.ssbd_on =
            spec_info.has_ssbd && spec_info.ssb_vulnerable &&
            (readback & SPEC_CTRL_SSBD) != 0;
        stats_add(&spec_stats.spec_ctrl_writes);
        if (spec_info.ibrs_on) {
            stats_add(&spec_stats.ibrs_writes);
        }
        if (spec_info.stibp_on) {
            stats_add(&spec_stats.stibp_writes);
        }
        if (spec_info.ssbd_on) {
            stats_add(&spec_stats.ssbd_writes);
        }
    }

    if (spec_info.taa_vulnerable && spec_info.has_tsx_ctrl) {
        cpu_write_msr(MSR_IA32_TSX_CTRL,
                      TSX_CTRL_RTM_DISABLE | TSX_CTRL_TSX_CPUID_CLEAR);
        readback = cpu_read_msr(MSR_IA32_TSX_CTRL);
        spec_info.tsx_disabled =
            (readback & TSX_CTRL_RTM_DISABLE) != 0;
        stats_add(&spec_stats.tsx_writes);
    }

    /* VERW is the TAA fallback only when TSX could not be disabled. */
    spec_info.verw_on = spec_info.has_md_clear &&
                        (spec_info.mds_vulnerable ||
                         (spec_info.taa_vulnerable &&
                          !spec_info.tsx_disabled));

    (void)__atomic_fetch_add(&spec_info.cpus_configured, 1u,
                             __ATOMIC_RELAXED);
}

const struct speculation_info *speculation_get_info(void)
{
    if (!spec_initialized) {
        speculation_init();
    }
    return &spec_info;
}

void speculation_snapshot(struct speculation_stats *stats)
{
    if (stats == NULL) {
        return;
    }
    if (!spec_initialized) {
        speculation_init();
    }
    *stats = spec_stats;
}

void speculation_ibpb(void)
{
    if (!spec_initialized) {
        speculation_init();
    }
    if (!spec_info.has_ibrs_ibpb) {
        return;
    }
    cpu_write_msr(MSR_IA32_PRED_CMD, PRED_CMD_IBPB);
    stats_add(&spec_stats.ibpb_requests);
}

void speculation_context_switch(const void *old_process,
                                const void *next_process)
{
    if (!spec_initialized) {
        speculation_init();
    }
    if (next_process == NULL || old_process == next_process) {
        return;
    }
    if (!spec_info.has_ibrs_ibpb) {
        return;
    }
    speculation_ibpb();
    stats_add(&spec_stats.ibpb_context_switches);
}

/*
 * VERW reads a valid data-segment selector from memory. The memory operand is
 * part of the architectural sequence: the microcode uses the segment check to
 * enter the buffer-clearing path. A stack selector copy is enough and keeps
 * the instruction independent of the current GDT layout details.
 */
static void speculation_verw(void)
{
    uint16_t selector = (uint16_t)GDT_KERNEL_DATA_SELECTOR;

    __asm__ volatile("verw %0" : : "m"(selector) : "memory");
}

void speculation_clear_buffers(void)
{
    speculation_verw();
    stats_add(&spec_stats.buffer_clear_calls);
    stats_add(&spec_stats.buffer_clear_verw);
}

void speculation_user_exit(void)
{
    if (!spec_initialized) {
        speculation_init();
    }
    stats_add(&spec_stats.user_exits);
    stats_add(&spec_stats.buffer_clear_calls);
    if (spec_info.verw_on) {
        speculation_verw();
        stats_add(&spec_stats.buffer_clear_verw);
    } else {
        stats_add(&spec_stats.buffer_clear_skips);
    }
}

bool speculation_l1d_flush(void)
{
    if (!spec_initialized) {
        speculation_init();
    }
    if (!spec_info.has_l1d_flush) {
        stats_add(&spec_stats.l1d_flush_skips);
        return false;
    }
    cpu_write_msr(MSR_IA32_FLUSH_CMD, FLUSH_CMD_L1D);
    stats_add(&spec_stats.l1d_flush_requests);
    return true;
}

void speculation_l1tf_vm_entry(void)
{
    if (!spec_initialized) {
        speculation_init();
    }
    if (spec_info.l1tf_vulnerable && spec_info.has_l1d_flush) {
        (void)speculation_l1d_flush();
    } else {
        stats_add(&spec_stats.l1d_flush_skips);
    }
}

void speculation_report(void)
{
    const char *mds;
    const char *taa;
    const char *l1tf;
    const char *ssb;

    if (!spec_initialized) {
        speculation_init();
    }

    if (!spec_info.mds_vulnerable) {
        mds = "not-affected";
    } else if (spec_info.verw_on) {
        mds = "clear";
    } else {
        mds = "unmitigated";
    }

    if (!spec_info.taa_vulnerable) {
        taa = "not-affected";
    } else if (spec_info.tsx_disabled) {
        taa = "tsx-disabled";
    } else if (spec_info.verw_on) {
        taa = "clear";
    } else {
        taa = "unmitigated";
    }

    if (!spec_info.l1tf_vulnerable) {
        l1tf = "not-affected";
    } else if (spec_info.l1d_flush_on) {
        l1tf = "flush";
    } else {
        l1tf = "unmitigated";
    }

    if (!spec_info.ssb_vulnerable) {
        ssb = "not-affected";
    } else if (spec_info.ssbd_on) {
        ssb = "ssbd";
    } else {
        ssb = "unmitigated";
    }

    pr_info("spec: features ibrs_ibpb=%s stibp=%s ssbd=%s md_clear=%s l1d_flush=%s rtm=%s arch_caps=%s",
            cpu_bool_string(spec_info.has_ibrs_ibpb),
            cpu_bool_string(spec_info.has_stibp),
            cpu_bool_string(spec_info.has_ssbd),
            cpu_bool_string(spec_info.has_md_clear),
            cpu_bool_string(spec_info.has_l1d_flush),
            cpu_bool_string(spec_info.has_rtm),
            cpu_bool_string(spec_info.has_arch_capabilities));
    pr_info("spec: caps arch=0x%llx rdcl_no=%s ibrs_all=%s ssb_no=%s mds_no=%s taa_no=%s tsx_ctrl=%s",
            (unsigned long long)spec_info.arch_capabilities,
            cpu_bool_string(spec_info.rdcl_no),
            cpu_bool_string(spec_info.ibrs_all),
            cpu_bool_string(spec_info.ssb_no),
            cpu_bool_string(spec_info.mds_no),
            cpu_bool_string(spec_info.taa_no),
            cpu_bool_string(spec_info.has_tsx_ctrl));
    pr_info("spec: policy spectre_v2=%s mds=%s taa=%s l1tf=%s ssb=%s",
            speculation_spectre_v2_mode(), mds, taa, l1tf, ssb);
    pr_info("spec: controls ibrs=%s stibp=%s ssbd=%s ibpb=%s tsx_disable=%s verw=%s l1d_flush=%s cpus=%u",
            cpu_bool_string(spec_info.ibrs_on),
            cpu_bool_string(spec_info.stibp_on),
            cpu_bool_string(spec_info.ssbd_on),
            cpu_bool_string(spec_info.ibpb_on),
            cpu_bool_string(spec_info.tsx_disabled),
            cpu_bool_string(spec_info.verw_on),
            cpu_bool_string(spec_info.l1d_flush_on),
            (unsigned int)spec_info.cpus_configured);
    pr_info("spec: stats spec_ctrl_writes=%llu ibrs_writes=%llu stibp_writes=%llu ssbd_writes=%llu ibpb_requests=%llu context_ibpb=%llu l1d_flushes=%llu l1d_skips=%llu exits=%llu verw=%llu skips=%llu tsx_writes=%llu",
            (unsigned long long)spec_stats.spec_ctrl_writes,
            (unsigned long long)spec_stats.ibrs_writes,
            (unsigned long long)spec_stats.stibp_writes,
            (unsigned long long)spec_stats.ssbd_writes,
            (unsigned long long)spec_stats.ibpb_requests,
            (unsigned long long)spec_stats.ibpb_context_switches,
            (unsigned long long)spec_stats.l1d_flush_requests,
            (unsigned long long)spec_stats.l1d_flush_skips,
            (unsigned long long)spec_stats.user_exits,
            (unsigned long long)spec_stats.buffer_clear_verw,
            (unsigned long long)spec_stats.buffer_clear_skips,
            (unsigned long long)spec_stats.tsx_writes);
}
