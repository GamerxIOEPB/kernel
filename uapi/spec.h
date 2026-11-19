#ifndef UAPI_SPEC_H
#define UAPI_SPEC_H

#include <stdint.h>

/*
 * M42 speculation status and control ABI.
 *
 * spec_info (72) returns this fixed, versioned snapshot to any process.
 * spec_control (73) changes only the calling process's SSBD policy; it never
 * changes another process's policy or the kernel-wide default.
 */

#define UAPI_SPEC_INFO_MAGIC   0x53504543u /* "SPEC" */
#define UAPI_SPEC_INFO_VERSION 1u

enum uapi_spec_ssbd_policy {
    UAPI_SPEC_SSBD_AUTO = 0,
    UAPI_SPEC_SSBD_ON = 1,
    UAPI_SPEC_SSBD_OFF = 2,
    UAPI_SPEC_SSBD_POLICY_MAX = UAPI_SPEC_SSBD_OFF,
};

/* Feature bits: the CPU enumerates or the kernel implements the mechanism. */
#define UAPI_SPEC_FEATURE_IBRS_IBPB  (1u << 0)
#define UAPI_SPEC_FEATURE_STIBP      (1u << 1)
#define UAPI_SPEC_FEATURE_SSBD       (1u << 2)
#define UAPI_SPEC_FEATURE_L1D_FLUSH  (1u << 3)
#define UAPI_SPEC_FEATURE_MD_CLEAR   (1u << 4)
#define UAPI_SPEC_FEATURE_ARCH_CAPS  (1u << 5)
#define UAPI_SPEC_FEATURE_TSX_CTRL   (1u << 6)
#define UAPI_SPEC_FEATURE_RTM        (1u << 7)
#define UAPI_SPEC_FEATURE_BHI_CTRL   (1u << 8)
#define UAPI_SPEC_FEATURE_RETPOLINE  (1u << 9)

/* Vulnerability bits: conservative kernel state, not a hardware attestation. */
#define UAPI_SPEC_VULN_MDS  (1u << 0)
#define UAPI_SPEC_VULN_TAA  (1u << 1)
#define UAPI_SPEC_VULN_L1TF (1u << 2)
#define UAPI_SPEC_VULN_SSB  (1u << 3)
#define UAPI_SPEC_VULN_BHI  (1u << 4)

/* Active control bits: what the kernel reports as currently applied. */
#define UAPI_SPEC_CONTROL_IBRS          (1u << 0)
#define UAPI_SPEC_CONTROL_STIBP         (1u << 1)
#define UAPI_SPEC_CONTROL_SSBD          (1u << 2)
#define UAPI_SPEC_CONTROL_IBPB          (1u << 3)
#define UAPI_SPEC_CONTROL_TSX_DISABLED  (1u << 4)
#define UAPI_SPEC_CONTROL_VERW          (1u << 5)
#define UAPI_SPEC_CONTROL_L1D_FLUSH     (1u << 6)
#define UAPI_SPEC_CONTROL_RETPOLINE     (1u << 7)
#define UAPI_SPEC_CONTROL_BHI_DIS_S     (1u << 8)
#define UAPI_SPEC_CONTROL_RSB_FILL      (1u << 9)

enum uapi_spec_rsb_policy {
    UAPI_SPEC_RSB_SKIP = 0,
    UAPI_SPEC_RSB_FILL = 1,
};

enum uapi_spec_bhi_state {
    UAPI_SPEC_BHI_NOT_AFFECTED = 0,
    UAPI_SPEC_BHI_DISABLED = 1,
    UAPI_SPEC_BHI_FAILED = 2,
    UAPI_SPEC_BHI_UNSUPPORTED = 3,
};

enum uapi_spec_v2_mode {
    UAPI_SPEC_V2_RETPOLINE = 0,
    UAPI_SPEC_V2_RETPOLINE_IBRS = 1,
};

/**
 * struct uapi_spec_info - fixed speculation snapshot.
 *
 * `policy` is the calling process's SSBD policy; a kernel-thread or
 * otherwise stateless caller reports AUTO. The control bits describe the
 * kernel-wide default, not a transient per-process override. All counters
 * are monotonic snapshots.
 */
struct uapi_spec_info {
    uint32_t magic;
    uint16_t version;
    uint16_t size;
    uint32_t abi_max;
    uint32_t policy;
    uint32_t features;
    uint32_t vulnerabilities;
    uint32_t controls;
    uint32_t rsb_policy;
    uint32_t bhi_state;
    uint32_t v2_mode;
    uint32_t reserved;
    uint64_t arch_capabilities;
    uint64_t spec_ctrl;
    uint64_t spec_ctrl_writes;
    uint64_t ssbd_writes;
    uint64_t ibpb_requests;
    uint64_t context_ibpb;
    uint64_t user_exits;
    uint64_t rsb_fills;
    uint64_t rsb_skips;
    uint64_t bhi_ctrl_writes;
    uint64_t bhi_ctrl_failures;
    uint64_t bhi_ctrl_skips;
    uint64_t policy_switches;
    uint64_t policy_writes;
    uint64_t policy_restores;
    uint64_t policy_skips;
    uint64_t policy_denials;
    uint64_t cpus_configured;
};

_Static_assert(sizeof(struct uapi_spec_info) == 192u,
               "spec_info size must stay stable");

#endif /* UAPI_SPEC_H */
