#ifndef KERNEL_SPECULATION_H
#define KERNEL_SPECULATION_H

#include <stdbool.h>
#include <stdint.h>

#include <uapi/spec.h>

#include <kernel/lockdown.h>

struct user_process;

/*
 * M32 speculation controls. The kernel compiles all C code with a retpoline
 * thunk for indirect branches and programs the architectural MSRs below when
 * the CPU enumerates them. Nothing here is written unless CPUID advertises
 * the corresponding MSR, so unsupported hosts take the documented fallback.
 */
#define MSR_IA32_SPEC_CTRL        0x00000048u
#define MSR_IA32_PRED_CMD         0x00000049u
#define MSR_IA32_ARCH_CAPABILITIES 0x0000010Au
#define MSR_IA32_FLUSH_CMD        0x0000010Bu
#define MSR_IA32_TSX_CTRL         0x00000122u

#define SPEC_CTRL_IBRS  (1ull << 0)
#define SPEC_CTRL_STIBP (1ull << 1)
#define SPEC_CTRL_SSBD  (1ull << 2)
#define SPEC_CTRL_BHI_DIS_S (1ull << 10)

#define PRED_CMD_IBPB (1ull << 0)
#define FLUSH_CMD_L1D (1ull << 0)

#define TSX_CTRL_RTM_DISABLE    (1ull << 0)
#define TSX_CTRL_TSX_CPUID_CLEAR (1ull << 1)

#define ARCH_CAP_RDCL_NO           (1ull << 0)
#define ARCH_CAP_IBRS_ALL          (1ull << 1)
#define ARCH_CAP_RSBA              (1ull << 2)
#define ARCH_CAP_SKIP_L1DFL_VMENTRY (1ull << 3)
#define ARCH_CAP_SSB_NO            (1ull << 4)
#define ARCH_CAP_MDS_NO            (1ull << 5)
#define ARCH_CAP_IF_PSCHANGE_MC_NO (1ull << 6)
#define ARCH_CAP_TSX_CTRL          (1ull << 7)
#define ARCH_CAP_TAA_NO            (1ull << 8)
#define ARCH_CAP_RRSBA             (1ull << 19)
#define ARCH_CAP_BHI_NO            (1ull << 20)

/* CPUID.(EAX=7,ECX=0):EDX feature bits used by this milestone. */
#define SPEC_CPUID_MD_CLEAR       (1u << 10)
#define SPEC_CPUID_IBRS_IBPB      (1u << 26)
#define SPEC_CPUID_STIBP          (1u << 27)
#define SPEC_CPUID_L1D_FLUSH      (1u << 28)
#define SPEC_CPUID_ARCH_CAPS      (1u << 29)
#define SPEC_CPUID_SSBD           (1u << 31)
#define SPEC_CPUID_RTM            (1u << 11)
#define SPEC_CPUID_BHI_CTRL       (1u << 4)  /* CPUID.7.2:EDX */

struct speculation_info {
    bool has_ibrs_ibpb;
    bool has_stibp;
    bool has_ssbd;
    bool has_l1d_flush;
    bool has_md_clear;
    bool has_arch_capabilities;
    bool has_tsx_ctrl;
    bool has_rtm;
    bool rdcl_no;
    bool ibrs_all;
    bool rsba;
    bool ssb_no;
    bool mds_no;
    bool taa_no;
    bool mds_vulnerable;
    bool taa_vulnerable;
    bool l1tf_vulnerable;
    bool ssb_vulnerable;
    bool has_bhi_ctrl;
    bool bhi_no;
    bool bhi_vulnerable;
    bool bhi_dis_s_on;
    bool rsb_fill_on;
    bool ibrs_on;
    bool stibp_on;
    bool ssbd_on;
    bool ibpb_on;
    bool tsx_disabled;
    bool verw_on;
    bool l1d_flush_on;
    bool retpoline;
    uint64_t arch_capabilities;
    uint64_t spec_ctrl;
    uint32_t cpus_configured;
};

struct speculation_stats {
    uint64_t spec_ctrl_writes;
    uint64_t ibrs_writes;
    uint64_t stibp_writes;
    uint64_t ssbd_writes;
    uint64_t ibpb_requests;
    uint64_t ibpb_context_switches;
    uint64_t tsx_writes;
    uint64_t l1d_flush_requests;
    uint64_t l1d_flush_skips;
    uint64_t buffer_clear_calls;
    uint64_t buffer_clear_verw;
    uint64_t buffer_clear_skips;
    uint64_t user_exits;
    uint64_t rsb_fills;
    uint64_t rsb_skips;
    uint64_t rsb_context_fills;
    uint64_t rsb_user_exit_fills;
    uint64_t rsb_vm_entry_fills;
    uint64_t rsb_context_skips;
    uint64_t rsb_user_exit_skips;
    uint64_t rsb_vm_entry_skips;
    uint64_t bhi_ctrl_writes;
    uint64_t bhi_ctrl_failures;
    uint64_t bhi_ctrl_skips;
    uint64_t ssbd_policy_switches;
    uint64_t ssbd_policy_writes;
    uint64_t ssbd_policy_applies;
    uint64_t ssbd_policy_releases;
    uint64_t ssbd_policy_restores;
    uint64_t ssbd_policy_noops;
    uint64_t ssbd_policy_skips;
    uint64_t spec_control_sets;
    uint64_t spec_control_denials;
};

enum speculation_rsb_reason {
    SPEC_RSB_CONTEXT_SWITCH = 0,
    SPEC_RSB_USER_EXIT,
    SPEC_RSB_VM_ENTRY,
    SPEC_RSB_REASON_COUNT,
};

void speculation_init(void);
void speculation_apply_controls(void);
void speculation_report(void);
const struct speculation_info *speculation_get_info(void);
void speculation_snapshot(struct speculation_stats *stats);

/* Issue IBPB if the CPU enumerates it. */
void speculation_ibpb(void);

/* Scheduler hook: IBPB when the incoming thread has a different process. */
void speculation_context_switch(const void *old_process,
                                const void *next_process);

/* Execute VERW unconditionally and account the explicit request. */
void speculation_clear_buffers(void);

/*
 * M40 RSB fill. The fill is skipped only when enhanced IBRS is active and the
 * CPU does not advertise RSBA; every reason is accounted separately.
 */
bool speculation_rsb_fill_required(bool ibrs_all, bool rsba);
bool speculation_fill_rsb(enum speculation_rsb_reason reason);

/*
 * M40 BHI helpers. The pure decode functions let the self-tests check both
 * capability outcomes without writing an unsupported MSR.
 */
bool speculation_bhi_decode_no(uint64_t arch_capabilities);
bool speculation_bhi_decode_ctrl(uint32_t cpuid_7_2_edx);
bool speculation_bhi_control_available(bool has_bhi_ctrl, bool vulnerable,
                                       bool has_ibrs_ibpb);
const char *speculation_bhi_state_name(void);

/* Ring-3 return hook used by the assembly entry/exit paths. */
void speculation_user_exit(void);

/* L1D flush helpers for the VM-entry path and the self-tests. */
bool speculation_l1d_flush(void);
void speculation_l1tf_vm_entry(void);

const char *speculation_spectre_v2_mode(void);

/*
 * M42 status and control helpers. `speculation_fill_info` snapshots the
 * kernel state and the supplied per-process policy into the fixed UAPI
 * structure. `speculation_control_check` is the pure policy gate used by both
 * the syscall and the self-tests. `speculation_process_control` validates,
 * audits, stores, and immediately applies a policy for one process.
 */
bool speculation_fill_info(struct uapi_spec_info *info, uint32_t policy);
long speculation_control_check(uint32_t uid, uint32_t policy,
                               enum lockdown_level level);
long speculation_process_control(struct user_process *process,
                                 uint32_t policy);
bool speculation_apply_process_policy(const void *process);
const char *speculation_policy_name(uint32_t policy);

#endif /* KERNEL_SPECULATION_H */
