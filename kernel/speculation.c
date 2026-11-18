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

extern void __rsb_fill(void);

static void stats_add(uint64_t *counter)
{
    (void)__atomic_fetch_add(counter, 1u, __ATOMIC_RELAXED);
}

bool speculation_rsb_fill_required(bool ibrs_all, bool rsba)
{
    /*
     * Enhanced IBRS covers the kernel's own returns, so the RSB only needs
     * filling if the CPU still predicts returns through alternative
     * predictors (RSBA). Without enhanced IBRS the fill always runs.
     */
    return !(ibrs_all && !rsba);
}

bool speculation_bhi_decode_no(uint64_t arch_capabilities)
{
    return (arch_capabilities & ARCH_CAP_BHI_NO) != 0;
}

bool speculation_bhi_decode_ctrl(uint32_t cpuid_7_2_edx)
{
    return (cpuid_7_2_edx & SPEC_CPUID_BHI_CTRL) != 0;
}

bool speculation_bhi_control_available(bool has_bhi_ctrl, bool vulnerable,
                                       bool has_ibrs_ibpb)
{
    return has_bhi_ctrl && vulnerable && has_ibrs_ibpb;
}

bool speculation_fill_rsb(enum speculation_rsb_reason reason)
{
    if (!spec_initialized) {
        speculation_init();
    }
    if (reason >= SPEC_RSB_REASON_COUNT) {
        return false;
    }
    if (!spec_info.rsb_fill_on) {
        stats_add(&spec_stats.rsb_skips);
        if (reason == SPEC_RSB_CONTEXT_SWITCH) {
            stats_add(&spec_stats.rsb_context_skips);
        } else if (reason == SPEC_RSB_USER_EXIT) {
            stats_add(&spec_stats.rsb_user_exit_skips);
        } else {
            stats_add(&spec_stats.rsb_vm_entry_skips);
        }
        return false;
    }

    __rsb_fill();
    stats_add(&spec_stats.rsb_fills);
    if (reason == SPEC_RSB_CONTEXT_SWITCH) {
        stats_add(&spec_stats.rsb_context_fills);
    } else if (reason == SPEC_RSB_USER_EXIT) {
        stats_add(&spec_stats.rsb_user_exit_fills);
    } else {
        stats_add(&spec_stats.rsb_vm_entry_fills);
    }
    return true;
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
    if (cpu != NULL && strcmp(cpu->vendor, "GenuineIntel") == 0 &&
        leaf7.eax >= 2u) {
        struct cpuid_result bhi = cpu_cpuid(7, 2);

        spec_info.has_bhi_ctrl =
            speculation_bhi_decode_ctrl(bhi.edx);
    }

    if (spec_info.has_arch_capabilities) {
        spec_info.arch_capabilities =
            cpu_read_msr(MSR_IA32_ARCH_CAPABILITIES);
    }
    spec_info.rdcl_no =
        (spec_info.arch_capabilities & ARCH_CAP_RDCL_NO) != 0;
    spec_info.ibrs_all =
        (spec_info.arch_capabilities & ARCH_CAP_IBRS_ALL) != 0;
    spec_info.rsba =
        (spec_info.arch_capabilities & ARCH_CAP_RSBA) != 0;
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
    spec_info.bhi_no =
        speculation_bhi_decode_no(spec_info.arch_capabilities);
    spec_info.bhi_vulnerable =
        cpu != NULL && strcmp(cpu->vendor, "GenuineIntel") == 0 &&
        !spec_info.bhi_no;
    spec_info.rsb_fill_on =
        speculation_rsb_fill_required(spec_info.ibrs_all, spec_info.rsba);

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

    /*
     * Add BHI_DIS_S only when CPUID enumerates the control. Set the bit,
     * require it to survive readback, and restore the previous value if it
     * does not. On hosts without the control the RSB fill remains the
     * mitigation and the report says so.
     */
    if (speculation_bhi_control_available(spec_info.has_bhi_ctrl,
                                          spec_info.bhi_vulnerable,
                                          spec_info.has_ibrs_ibpb)) {
        uint64_t previous = spec_info.spec_ctrl;
        uint64_t with_bhi = previous | SPEC_CTRL_BHI_DIS_S;

        cpu_write_msr(MSR_IA32_SPEC_CTRL, with_bhi);
        readback = cpu_read_msr(MSR_IA32_SPEC_CTRL);
        stats_add(&spec_stats.bhi_ctrl_writes);
        if ((readback & SPEC_CTRL_BHI_DIS_S) != 0) {
            spec_info.bhi_dis_s_on = true;
            spec_info.spec_ctrl = readback;
        } else {
            spec_info.bhi_dis_s_on = false;
            stats_add(&spec_stats.bhi_ctrl_failures);
            cpu_write_msr(MSR_IA32_SPEC_CTRL, previous);
            spec_info.spec_ctrl = cpu_read_msr(MSR_IA32_SPEC_CTRL);
        }
    } else {
        stats_add(&spec_stats.bhi_ctrl_skips);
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
    (void)speculation_fill_rsb(SPEC_RSB_CONTEXT_SWITCH);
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
    (void)speculation_fill_rsb(SPEC_RSB_USER_EXIT);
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
    (void)speculation_fill_rsb(SPEC_RSB_VM_ENTRY);
    if (spec_info.l1tf_vulnerable && spec_info.has_l1d_flush) {
        (void)speculation_l1d_flush();
    } else {
        stats_add(&spec_stats.l1d_flush_skips);
    }
}

const char *speculation_bhi_state_name(void)
{
    if (!spec_initialized) {
        speculation_init();
    }
    if (!spec_info.bhi_vulnerable) {
        return "not-affected";
    }
    if (spec_info.bhi_dis_s_on) {
        return "disabled";
    }
    if (spec_stats.bhi_ctrl_failures != 0) {
        return "failed";
    }
    return "unsupported";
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
    pr_info("spec: rsb policy=%s fills=%llu skips=%llu context=%llu user_exit=%llu vm_entry=%llu",
            spec_info.rsb_fill_on ? "fill" : "skip-ibrs-all",
            (unsigned long long)spec_stats.rsb_fills,
            (unsigned long long)spec_stats.rsb_skips,
            (unsigned long long)spec_stats.rsb_context_fills,
            (unsigned long long)spec_stats.rsb_user_exit_fills,
            (unsigned long long)spec_stats.rsb_vm_entry_fills);
    pr_info("spec: bhi state=%s bhi_no=%s ctrl=%s vulnerable=%s writes=%llu failures=%llu skips=%llu",
            speculation_bhi_state_name(),
            cpu_bool_string(spec_info.bhi_no),
            cpu_bool_string(spec_info.has_bhi_ctrl),
            cpu_bool_string(spec_info.bhi_vulnerable),
            (unsigned long long)spec_stats.bhi_ctrl_writes,
            (unsigned long long)spec_stats.bhi_ctrl_failures,
            (unsigned long long)spec_stats.bhi_ctrl_skips);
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
