#ifndef UAPI_SPECPROBE_H
#define UAPI_SPECPROBE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * M41 exploit-regression probe ABI.
 *
 * The probe is an ordinary ring-3 program packed into the initramfs as
 * /bin/specprobe. It never receives a kernel address or a kernel secret: the
 * secret, the victim window, and the side-channel buffer are all in its own
 * address space. This header only defines the result record the probe writes
 * to a root-tmpfs file and the limits both sides agree on. It does not add a
 * syscall or change the syscall ABI.
 */

#define UAPI_SPECPROBE_MAGIC   0x53455031u /* "SEP1" */
#define UAPI_SPECPROBE_VERSION 1u

#define UAPI_SPECPROBE_SIDE_LINES  256u
#define UAPI_SPECPROBE_SIDE_STRIDE 4096u
#define UAPI_SPECPROBE_SIDE_SIZE \
    (UAPI_SPECPROBE_SIDE_LINES * UAPI_SPECPROBE_SIDE_STRIDE)

#define UAPI_SPECPROBE_WINDOW_SIZE   256u
#define UAPI_SPECPROBE_SECRET_OFFSET 0x800u
#define UAPI_SPECPROBE_SECRET_VALUE  0x5Au

#define UAPI_SPECPROBE_MAX_TRIALS     4096u
#define UAPI_SPECPROBE_DEFAULT_TRIALS 256u
#define UAPI_SPECPROBE_MIN_TRIALS     1u

/*
 * The timing harness only trusts a cached/uncached split when the miss median
 * exceeds the hit median by at least this many TSC ticks. QEMU TCG has no
 * cache model, so ordinary TCG cells record `inconclusive` instead of
 * fabricating a signal.
 */
#define UAPI_SPECPROBE_MIN_DELTA 40u
/* Number of assertions performed by UAPI_SPECPROBE_MODE_SPEC. */
#define UAPI_SPECPROBE_SPEC_CHECKS 10u
/*
 * Set in `reserved` alongside the control bits when the root OFF request was
 * denied by the live lockdown level. The ring-3 probe reports the gate it
 * observed rather than assuming a particular boot policy.
 */
#define UAPI_SPECPROBE_SPEC_FLAG_OFF_DENIED 0x80000000u

enum uapi_specprobe_mode {
    UAPI_SPECPROBE_MODE_CONTROL = 1,
    UAPI_SPECPROBE_MODE_V1 = 2,
    UAPI_SPECPROBE_MODE_V2 = 3,
    UAPI_SPECPROBE_MODE_CONTRACT = 4,
    /*
     * M42: ring-3 spec_info/spec_control exercise. The fixed result record
     * reuses its measurement fields:
     *   trials         = UAPI_SPEC_INFO_VERSION
     *   completed      = number of probe assertions
     *   secret         = spec_info.magic
     *   recovered      = final policy (must be AUTO)
     *   leak_hits      = spec_info.abi_max
     *   leak_trials    = spec_info.size
     *   masked_hits    = spec_info.features
     *   masked_trials  = spec_info.vulnerabilities
     *   reserved       = spec_info.controls
     *   hit_cycles     = spec_info.spec_ctrl
     *   miss_cycles    = spec_info.spec_ctrl_writes
     *   threshold      = spec_info.ssbd_writes
     *   target         = address of the probe's spec_info snapshot
     *   unmasked_index = policy from the first spec_info
     *   masked_index   = policy after spec_control(ON)
     *   verdict        = OK on success, ERROR on failure
     */
    UAPI_SPECPROBE_MODE_SPEC = 5,
};

enum uapi_specprobe_verdict {
    UAPI_SPECPROBE_VERDICT_INCONCLUSIVE = 0,
    UAPI_SPECPROBE_VERDICT_LEAK = 1,
    UAPI_SPECPROBE_VERDICT_MASKED = 2,
    UAPI_SPECPROBE_VERDICT_ERROR = 3,
    UAPI_SPECPROBE_VERDICT_OK = 4,
};

enum uapi_specprobe_timing {
    UAPI_SPECPROBE_TIMING_NONE = 0,
    UAPI_SPECPROBE_TIMING_TSC = 1,
};

enum uapi_specprobe_vendor {
    UAPI_SPECPROBE_VENDOR_NONE = 0,
    UAPI_SPECPROBE_VENDOR_KVM = 1,
    UAPI_SPECPROBE_VENDOR_TCG = 2,
    UAPI_SPECPROBE_VENDOR_OTHER = 3,
};

#define UAPI_SPECPROBE_REASON_OK               0u
#define UAPI_SPECPROBE_REASON_INDISTINGUISHABLE 1u
#define UAPI_SPECPROBE_REASON_NO_SIGNAL        2u
#define UAPI_SPECPROBE_REASON_MASK_LEAK        3u
#define UAPI_SPECPROBE_REASON_NO_CLFLUSH       4u
#define UAPI_SPECPROBE_REASON_MODEL            5u
#define UAPI_SPECPROBE_REASON_USAGE            6u
/*
 * QEMU TCG executes instructions without a speculation model. It can show a
 * timing split between cached and evicted reads, but that split says nothing
 * about whether a branch resolves speculatively or whether a cache flush has
 * its architectural effect. v1/v2 report this reason instead of turning an
 * emulator artifact into a leak or a mitigation claim.
 */
#define UAPI_SPECPROBE_REASON_NO_SPECULATION    7u
#define UAPI_SPECPROBE_REASON_SPEC_INFO         8u
#define UAPI_SPECPROBE_REASON_SPEC_CONTROL      9u
#define UAPI_SPECPROBE_REASON_SPEC_INHERIT      10u

#define UAPI_SPECPROBE_EXIT_OK       0
#define UAPI_SPECPROBE_EXIT_USAGE    64
#define UAPI_SPECPROBE_EXIT_IO       65
#define UAPI_SPECPROBE_EXIT_INTERNAL 66

/**
 * struct uapi_specprobe_result - fixed probe result record.
 *
 * `target` is the virtual address of the probe's own side-channel buffer and
 * `unmasked_index`/`masked_index` are the model indices the two Spectre-v1
 * gadget shapes use for the out-of-window request. The kernel validates these
 * as bounded userspace values; none of them is a kernel address.
 */
struct uapi_specprobe_result {
    uint32_t magic;
    uint16_t version;
    uint16_t mode;
    uint32_t pid;
    uint32_t trials;
    uint32_t completed;
    uint32_t timing;
    uint32_t vendor;
    uint32_t secret;
    uint32_t recovered;
    uint32_t leak_hits;
    uint32_t leak_trials;
    uint32_t masked_hits;
    uint32_t masked_trials;
    uint32_t verdict;
    uint32_t reason;
    uint32_t reserved;
    uint64_t hit_cycles;
    uint64_t miss_cycles;
    uint64_t threshold;
    uint64_t target;
    uint64_t target_size;
    uint64_t unmasked_index;
    uint64_t masked_index;
    uint64_t checksum;
} __attribute__((packed));

_Static_assert(sizeof(struct uapi_specprobe_result) == 128u,
               "specprobe result size must stay stable");

/* FNV-1a over every byte before the checksum field. */
static inline uint64_t
uapi_specprobe_checksum(const struct uapi_specprobe_result *result)
{
    const uint8_t *bytes = (const uint8_t *)result;
    uint64_t hash = 0xCBF29CE484222325ull;

    for (size_t i = 0; i < offsetof(struct uapi_specprobe_result, checksum);
         i++) {
        hash ^= bytes[i];
        hash *= 0x100000001B3ull;
    }
    return hash;
}

static inline bool uapi_specprobe_valid(const struct uapi_specprobe_result *r)
{
    return r != NULL && r->magic == UAPI_SPECPROBE_MAGIC &&
           r->version == UAPI_SPECPROBE_VERSION &&
           r->mode >= UAPI_SPECPROBE_MODE_CONTROL &&
           r->mode <= UAPI_SPECPROBE_MODE_SPEC &&
           r->checksum == uapi_specprobe_checksum(r);
}

#endif /* UAPI_SPECPROBE_H */
