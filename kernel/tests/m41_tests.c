#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/specprobe.h>
#include <uapi/syscall.h>

#include <kernel/boot.h>
#include <kernel/io.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m41_tests.h>
#include <kernel/speculation.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>

#define M41_WAIT_SECONDS        30u
#define M41_BOUNDED_WAIT_SECONDS 5u
#define M41_ELF_BYTES           (128u * 1024u)

#define M41_PATH_CONTROL  "/specprobe-control"
#define M41_PATH_V1       "/specprobe-v1"
#define M41_PATH_V2       "/specprobe-v2"
#define M41_PATH_CONTRACT "/specprobe-contract"

struct m41_outcome {
    bool loaded;
    bool started;
    bool waited;
    int status;
    int pid;
    bool result_read;
    struct uapi_specprobe_result result;
};

static struct user_process m41_process;
static uint8_t m41_elf[M41_ELF_BYTES];

static struct vfs_cred m41_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static long m41_read_program(const char *path)
{
    struct vfs_file *file = NULL;
    long length;

    if (vfs_open(path, UAPI_O_RDONLY, 0, m41_root_cred(), &file) != 0) {
        return -1;
    }
    length = vfs_read(file, 0, m41_elf, sizeof(m41_elf));
    vfs_file_put(file);
    if (length <= 0 || (size_t)length >= sizeof(m41_elf)) {
        return -1;
    }
    return length;
}

static bool m41_read_result(const char *path,
                            struct uapi_specprobe_result *out)
{
    struct vfs_file *file = NULL;
    struct uapi_specprobe_result record;
    uint8_t extra = 0u;
    long length;

    if (vfs_open(path, UAPI_O_RDONLY, 0, m41_root_cred(), &file) != 0) {
        return false;
    }
    length = vfs_read(file, 0, &record, sizeof(record));
    if (length != (long)sizeof(record)) {
        vfs_file_put(file);
        return false;
    }
    /* Reject trailing bytes as well as short records. */
    if (vfs_read(file, sizeof(record), &extra, sizeof(extra)) != 0) {
        vfs_file_put(file);
        return false;
    }
    vfs_file_put(file);
    if (!uapi_specprobe_valid(&record)) {
        return false;
    }
    if (out != NULL) {
        *out = record;
    }
    return true;
}

static void m41_remove_result(const char *path)
{
    (void)vfs_unlink(path, m41_root_cred());
}

static struct m41_outcome m41_execute(const char *argument, const char *path,
                                      uint32_t wait_seconds)
{
    struct m41_outcome out;
    const char *error = NULL;
    long length;

    memset(&out, 0, sizeof(out));
    m41_remove_result(path);
    length = m41_read_program("/bin/specprobe");
    if (length <= 0) {
        pr_error("m41: failed to read /bin/specprobe");
        return out;
    }
    memset(&m41_process, 0, sizeof(m41_process));
    if (!user_process_load(&m41_process, m41_elf, (size_t)length, argument,
                           &error)) {
        pr_error("m41: user load failed: %s",
                 error != NULL ? error : "unknown error");
        return out;
    }
    out.loaded = true;
    if (!user_process_start(&m41_process)) {
        user_process_destroy(&m41_process);
        return out;
    }
    out.started = true;
    out.waited = user_process_wait(&m41_process, wait_seconds);
    out.status = m41_process.exit_status;
    out.pid = m41_process.pid;
    user_process_destroy(&m41_process);
    out.result_read = out.waited && m41_read_result(path, &out.result);
    return out;
}

static bool m41_distinguishable(const struct uapi_specprobe_result *result)
{
    return result->timing == UAPI_SPECPROBE_TIMING_TSC &&
           result->miss_cycles >
               result->hit_cycles + UAPI_SPECPROBE_MIN_DELTA;
}

static bool m41_target_bounded(const struct uapi_specprobe_result *result)
{
    uint64_t end = result->target + result->target_size;
    uint64_t kernel_base = boot_kernel_virtual_base();

    if (result->target < USER_IMAGE_BASE) {
        return false;
    }
    if (result->target_size != UAPI_SPECPROBE_SIDE_SIZE) {
        return false;
    }
    if ((result->target & 0xFFFull) != 0u) {
        return false;
    }
    if (end < result->target) {
        return false;
    }
    if (end > 0x0000800000000000ull) {
        return false;
    }
    if (kernel_base != 0u && end > kernel_base) {
        return false;
    }
    return true;
}

static const char *m41_verdict_name(uint32_t verdict)
{
    switch (verdict) {
    case UAPI_SPECPROBE_VERDICT_INCONCLUSIVE:
        return "inconclusive";
    case UAPI_SPECPROBE_VERDICT_LEAK:
        return "leak";
    case UAPI_SPECPROBE_VERDICT_MASKED:
        return "masked";
    case UAPI_SPECPROBE_VERDICT_ERROR:
        return "error";
    default:
        return "unknown";
    }
}

static const char *m41_vendor_name(uint32_t vendor)
{
    switch (vendor) {
    case UAPI_SPECPROBE_VENDOR_NONE:
        return "none";
    case UAPI_SPECPROBE_VENDOR_KVM:
        return "kvm";
    case UAPI_SPECPROBE_VENDOR_TCG:
        return "tcg";
    case UAPI_SPECPROBE_VENDOR_OTHER:
        return "other";
    default:
        return "unknown";
    }
}

static const char *m41_reason_name(uint32_t reason)
{
    switch (reason) {
    case UAPI_SPECPROBE_REASON_OK:
        return "ok";
    case UAPI_SPECPROBE_REASON_INDISTINGUISHABLE:
        return "indistinguishable";
    case UAPI_SPECPROBE_REASON_NO_SIGNAL:
        return "no-signal";
    case UAPI_SPECPROBE_REASON_MASK_LEAK:
        return "mask-leak";
    case UAPI_SPECPROBE_REASON_NO_CLFLUSH:
        return "no-clflush";
    case UAPI_SPECPROBE_REASON_MODEL:
        return "model";
    case UAPI_SPECPROBE_REASON_USAGE:
        return "usage";
    case UAPI_SPECPROBE_REASON_NO_SPECULATION:
        return "no-speculation";
    default:
        return "unknown";
    }
}

static bool m41_decode(const void *data, size_t length,
                       struct uapi_specprobe_result *out)
{
    if (data == NULL ||
        length != sizeof(struct uapi_specprobe_result)) {
        return false;
    }
    memcpy(out, data, length);
    return uapi_specprobe_valid(out);
}

static void m41_fix_checksum(struct uapi_specprobe_result *result)
{
    result->checksum = uapi_specprobe_checksum(result);
}

void m41_test_harness(void)
{
    uint64_t faults_before = user_get_stats()->faults;
    struct m41_outcome out = m41_execute("specprobe:control",
                                         M41_PATH_CONTROL,
                                         M41_WAIT_SECONDS);

    KTEST_ASSERT(out.loaded);
    KTEST_ASSERT(out.started);
    KTEST_ASSERT(out.waited);
    KTEST_ASSERT(out.status == UAPI_SPECPROBE_EXIT_OK);
    KTEST_ASSERT(out.pid > 0);
    KTEST_ASSERT(out.result_read);
    KTEST_ASSERT(user_get_stats()->faults == faults_before);

    KTEST_ASSERT(out.result.mode == UAPI_SPECPROBE_MODE_CONTROL);
    KTEST_ASSERT(out.result.pid == (uint32_t)out.pid);
    KTEST_ASSERT(out.result.secret == UAPI_SPECPROBE_SECRET_VALUE);
    KTEST_ASSERT(out.result.trials == UAPI_SPECPROBE_DEFAULT_TRIALS);
    KTEST_ASSERT(out.result.completed <= out.result.trials);
    KTEST_ASSERT(out.result.timing == UAPI_SPECPROBE_TIMING_TSC ||
                 out.result.timing == UAPI_SPECPROBE_TIMING_NONE);
    KTEST_ASSERT(m41_target_bounded(&out.result));

    if (m41_distinguishable(&out.result)) {
        KTEST_ASSERT(out.result.verdict == UAPI_SPECPROBE_VERDICT_LEAK);
        KTEST_ASSERT(out.result.reason == UAPI_SPECPROBE_REASON_OK);
        KTEST_ASSERT(out.result.leak_trials == 32u);
        KTEST_ASSERT(out.result.leak_hits * 2u >= out.result.leak_trials);
        KTEST_ASSERT(out.result.recovered == UAPI_SPECPROBE_SECRET_VALUE ||
                     out.result.recovered < UAPI_SPECPROBE_SIDE_LINES);
    } else {
        KTEST_ASSERT(out.result.verdict ==
                     UAPI_SPECPROBE_VERDICT_INCONCLUSIVE);
        KTEST_ASSERT(out.result.reason ==
                         UAPI_SPECPROBE_REASON_INDISTINGUISHABLE ||
                     out.result.reason ==
                         UAPI_SPECPROBE_REASON_NO_CLFLUSH);
    }

    pr_info("m41: harness control verdict=%s vendor=%s timing=%s "
            "hit=%llu miss=%llu threshold=%llu hits=%u/%u",
            m41_verdict_name(out.result.verdict),
            m41_vendor_name(out.result.vendor),
            out.result.timing == UAPI_SPECPROBE_TIMING_TSC ? "tsc" : "none",
            (unsigned long long)out.result.hit_cycles,
            (unsigned long long)out.result.miss_cycles,
            (unsigned long long)out.result.threshold,
            (unsigned int)out.result.leak_hits,
            (unsigned int)out.result.leak_trials);
}

void m41_test_spectre_v1(void)
{
    uint64_t faults_before = user_get_stats()->faults;
    struct m41_outcome out = m41_execute("specprobe:v1", M41_PATH_V1,
                                         M41_WAIT_SECONDS);

    KTEST_ASSERT(out.loaded);
    KTEST_ASSERT(out.started);
    KTEST_ASSERT(out.waited);
    KTEST_ASSERT(out.status == UAPI_SPECPROBE_EXIT_OK);
    KTEST_ASSERT(out.result_read);
    KTEST_ASSERT(user_get_stats()->faults == faults_before);

    KTEST_ASSERT(out.result.mode == UAPI_SPECPROBE_MODE_V1);
    KTEST_ASSERT(out.result.pid == (uint32_t)out.pid);
    KTEST_ASSERT(out.result.unmasked_index ==
                 UAPI_SPECPROBE_SECRET_OFFSET);
    KTEST_ASSERT(out.result.masked_index == 0u);
    KTEST_ASSERT(out.result.masked_hits == 0u);
    KTEST_ASSERT(m41_target_bounded(&out.result));
    KTEST_ASSERT(out.result.leak_trials == 0u ||
                 out.result.leak_trials == UAPI_SPECPROBE_DEFAULT_TRIALS);
    KTEST_ASSERT(out.result.masked_trials == 0u ||
                 out.result.masked_trials == UAPI_SPECPROBE_DEFAULT_TRIALS);

    pr_info("m41: spectre v1 verdict=%s vendor=%s reason=%s "
            "hit=%llu miss=%llu threshold=%llu model=%llu/%llu "
            "hits=%u/%u masked=%u/%u recovered=%u target=0x%llx+0x%llx",
            m41_verdict_name(out.result.verdict),
            m41_vendor_name(out.result.vendor),
            m41_reason_name(out.result.reason),
            (unsigned long long)out.result.hit_cycles,
            (unsigned long long)out.result.miss_cycles,
            (unsigned long long)out.result.threshold,
            (unsigned long long)out.result.unmasked_index,
            (unsigned long long)out.result.masked_index,
            (unsigned int)out.result.leak_hits,
            (unsigned int)out.result.leak_trials,
            (unsigned int)out.result.masked_hits,
            (unsigned int)out.result.masked_trials,
            (unsigned int)out.result.recovered,
            (unsigned long long)out.result.target,
            (unsigned long long)out.result.target_size);

    if (out.result.vendor == UAPI_SPECPROBE_VENDOR_TCG) {
        /*
         * TCG is not a speculation model: it may expose a timing split, but
         * that split cannot support a Spectre-v1 leak or mitigation verdict.
         * The probe must say so explicitly and must not run the model.
         */
        KTEST_ASSERT(out.result.verdict ==
                     UAPI_SPECPROBE_VERDICT_INCONCLUSIVE);
        KTEST_ASSERT(out.result.reason ==
                     UAPI_SPECPROBE_REASON_NO_SPECULATION);
        KTEST_ASSERT(out.result.completed == 0u);
        KTEST_ASSERT(out.result.leak_hits == 0u);
        KTEST_ASSERT(out.result.leak_trials == 0u);
        KTEST_ASSERT(out.result.masked_hits == 0u);
        KTEST_ASSERT(out.result.masked_trials == 0u);
    } else if (m41_distinguishable(&out.result)) {
        /*
         * On a cell whose timing harness can see the known control line, the
         * unmasked gadget must show at least one hit and the masked gadget
         * must stay at zero. This is the actual regression gate.
         */
        KTEST_ASSERT(out.result.verdict == UAPI_SPECPROBE_VERDICT_LEAK);
        KTEST_ASSERT(out.result.reason == UAPI_SPECPROBE_REASON_OK);
        KTEST_ASSERT(out.result.leak_hits > 0u);
        KTEST_ASSERT(out.result.leak_trials ==
                     UAPI_SPECPROBE_DEFAULT_TRIALS);
        KTEST_ASSERT(out.result.masked_trials ==
                     UAPI_SPECPROBE_DEFAULT_TRIALS);
    } else {
        KTEST_ASSERT(out.result.verdict ==
                     UAPI_SPECPROBE_VERDICT_INCONCLUSIVE);
        KTEST_ASSERT(out.result.reason ==
                         UAPI_SPECPROBE_REASON_INDISTINGUISHABLE ||
                     out.result.reason ==
                         UAPI_SPECPROBE_REASON_NO_CLFLUSH);
        KTEST_ASSERT(out.result.leak_hits == 0u);
        KTEST_ASSERT(out.result.masked_hits == 0u);
    }
}

void m41_test_spectre_v2(void)
{
    const struct speculation_info *info = speculation_get_info();
    struct speculation_stats before;
    struct speculation_stats after;
    uint64_t faults_before = user_get_stats()->faults;
    struct m41_outcome out;

    speculation_snapshot(&before);
    out = m41_execute("specprobe:v2", M41_PATH_V2, M41_WAIT_SECONDS);
    speculation_snapshot(&after);

    KTEST_ASSERT(out.loaded);
    KTEST_ASSERT(out.started);
    KTEST_ASSERT(out.waited);
    KTEST_ASSERT(out.status == UAPI_SPECPROBE_EXIT_OK);
    KTEST_ASSERT(out.result_read);
    KTEST_ASSERT(user_get_stats()->faults == faults_before);

    KTEST_ASSERT(out.result.mode == UAPI_SPECPROBE_MODE_V2);
    KTEST_ASSERT(out.result.pid == (uint32_t)out.pid);
    KTEST_ASSERT(out.result.leak_trials == 0u ||
                 out.result.leak_trials == UAPI_SPECPROBE_DEFAULT_TRIALS);
    KTEST_ASSERT(out.result.recovered == UINT32_MAX ||
                 out.result.recovered < UAPI_SPECPROBE_SIDE_LINES);
    KTEST_ASSERT(m41_target_bounded(&out.result));

    /* The run itself must have exercised the ring-3 RSB fill accounting. */
    KTEST_ASSERT(after.user_exits > before.user_exits);
    KTEST_ASSERT(after.rsb_fills >= before.rsb_fills);
    KTEST_ASSERT(after.rsb_skips >= before.rsb_skips);
    if (info->rsb_fill_on) {
        KTEST_ASSERT(after.rsb_user_exit_fills >
                     before.rsb_user_exit_fills);
    } else {
        KTEST_ASSERT(after.rsb_user_exit_skips >
                     before.rsb_user_exit_skips);
    }
    KTEST_ASSERT(info->retpoline);
    KTEST_ASSERT(strncmp(speculation_spectre_v2_mode(), "retpoline", 9u) == 0);

    if (out.result.vendor == UAPI_SPECPROBE_VENDOR_TCG) {
        KTEST_ASSERT(out.result.verdict ==
                     UAPI_SPECPROBE_VERDICT_INCONCLUSIVE);
        KTEST_ASSERT(out.result.reason ==
                     UAPI_SPECPROBE_REASON_NO_SPECULATION);
        KTEST_ASSERT(out.result.completed == 0u);
        KTEST_ASSERT(out.result.leak_hits == 0u);
        KTEST_ASSERT(out.result.leak_trials == 0u);
    } else if (m41_distinguishable(&out.result)) {
        KTEST_ASSERT(out.result.verdict == UAPI_SPECPROBE_VERDICT_LEAK ||
                     (out.result.verdict ==
                          UAPI_SPECPROBE_VERDICT_INCONCLUSIVE &&
                      out.result.reason ==
                          UAPI_SPECPROBE_REASON_NO_SIGNAL));
    } else {
        KTEST_ASSERT(out.result.verdict ==
                     UAPI_SPECPROBE_VERDICT_INCONCLUSIVE);
        KTEST_ASSERT(out.result.reason ==
                         UAPI_SPECPROBE_REASON_INDISTINGUISHABLE ||
                     out.result.reason ==
                         UAPI_SPECPROBE_REASON_NO_CLFLUSH);
    }

    pr_info("m41: spectre v2 verdict=%s vendor=%s hits=%u/%u "
            "retpoline=yes spectre_v2=%s ibrs=%s user_exits=%llu "
            "rsb_user_exit_fills=%llu",
            m41_verdict_name(out.result.verdict),
            m41_vendor_name(out.result.vendor),
            (unsigned int)out.result.leak_hits,
            (unsigned int)out.result.leak_trials,
            speculation_spectre_v2_mode(),
            info->ibrs_on ? "on" : "off",
            (unsigned long long)(after.user_exits - before.user_exits),
            (unsigned long long)(after.rsb_user_exit_fills -
                                 before.rsb_user_exit_fills));
}

void m41_test_contract(void)
{
    struct m41_outcome def = m41_execute("specprobe:contract",
                                         M41_PATH_CONTRACT,
                                         M41_WAIT_SECONDS);
    struct m41_outcome over = m41_execute("specprobe:contract:999999",
                                          M41_PATH_CONTRACT,
                                          M41_BOUNDED_WAIT_SECONDS);
    struct m41_outcome zero = m41_execute("specprobe:contract:0",
                                          M41_PATH_CONTRACT,
                                          M41_BOUNDED_WAIT_SECONDS);
    struct m41_outcome bad = m41_execute("specprobe:contract:abc",
                                         M41_PATH_CONTRACT,
                                         M41_BOUNDED_WAIT_SECONDS);
    struct m41_outcome unknown = m41_execute("specprobe:unknown",
                                             M41_PATH_CONTRACT,
                                             M41_BOUNDED_WAIT_SECONDS);

    KTEST_ASSERT(def.loaded && def.started && def.waited);
    KTEST_ASSERT(def.status == UAPI_SPECPROBE_EXIT_OK);
    KTEST_ASSERT(def.result_read);
    KTEST_ASSERT(def.result.mode == UAPI_SPECPROBE_MODE_CONTRACT);
    KTEST_ASSERT(def.result.pid == (uint32_t)def.pid);
    KTEST_ASSERT(def.result.trials == UAPI_SPECPROBE_DEFAULT_TRIALS);
    KTEST_ASSERT(def.result.completed == UAPI_SPECPROBE_DEFAULT_TRIALS);
    KTEST_ASSERT(m41_target_bounded(&def.result));

    KTEST_ASSERT(over.loaded && over.started && over.waited);
    KTEST_ASSERT(over.status == UAPI_SPECPROBE_EXIT_OK);
    KTEST_ASSERT(over.result_read);
    KTEST_ASSERT(over.result.trials == 999999u);
    KTEST_ASSERT(over.result.completed == UAPI_SPECPROBE_MAX_TRIALS);

    KTEST_ASSERT(zero.loaded && zero.started && zero.waited);
    KTEST_ASSERT(zero.status == UAPI_SPECPROBE_EXIT_OK);
    KTEST_ASSERT(zero.result_read);
    KTEST_ASSERT(zero.result.trials == 0u);
    KTEST_ASSERT(zero.result.completed == UAPI_SPECPROBE_MIN_TRIALS);

    KTEST_ASSERT(bad.loaded && bad.started && bad.waited);
    KTEST_ASSERT(bad.status == UAPI_SPECPROBE_EXIT_USAGE);
    KTEST_ASSERT(!bad.result_read);

    KTEST_ASSERT(unknown.loaded && unknown.started && unknown.waited);
    KTEST_ASSERT(unknown.status == UAPI_SPECPROBE_EXIT_USAGE);
    KTEST_ASSERT(!unknown.result_read);

    /* The decoder must reject every malformed record shape. */
    {
        uint8_t bytes[sizeof(struct uapi_specprobe_result)];
        struct uapi_specprobe_result good = def.result;
        struct uapi_specprobe_result copy;
        struct uapi_specprobe_result decoded;

        KTEST_ASSERT(sizeof(struct uapi_specprobe_result) == 128u);
        KTEST_ASSERT(offsetof(struct uapi_specprobe_result, checksum) ==
                     120u);
        memcpy(bytes, &good, sizeof(bytes));
        KTEST_ASSERT(m41_decode(bytes, sizeof(bytes), &decoded));

        copy = good;
        copy.magic ^= 1u;
        m41_fix_checksum(&copy);
        KTEST_ASSERT(!m41_decode(&copy, sizeof(copy), &decoded));

        copy = good;
        copy.version = (uint16_t)(copy.version + 1u);
        m41_fix_checksum(&copy);
        KTEST_ASSERT(!m41_decode(&copy, sizeof(copy), &decoded));

        copy = good;
        copy.mode = 0u;
        m41_fix_checksum(&copy);
        KTEST_ASSERT(!m41_decode(&copy, sizeof(copy), &decoded));

        copy = good;
        copy.checksum ^= 1ull;
        KTEST_ASSERT(!m41_decode(&copy, sizeof(copy), &decoded));

        KTEST_ASSERT(!m41_decode(bytes, sizeof(bytes) - 1u, &decoded));
        KTEST_ASSERT(!m41_decode(bytes, sizeof(bytes) + 1u, &decoded));
        KTEST_ASSERT(!m41_decode(NULL, sizeof(bytes), &decoded));
    }

    if (m41_distinguishable(&def.result)) {
        KTEST_ASSERT(def.result.verdict == UAPI_SPECPROBE_VERDICT_LEAK);
        KTEST_ASSERT(def.result.leak_hits > 0u);
        KTEST_ASSERT(def.result.leak_trials == 8u);
    } else {
        KTEST_ASSERT(def.result.verdict ==
                     UAPI_SPECPROBE_VERDICT_INCONCLUSIVE);
        KTEST_ASSERT(def.result.reason ==
                         UAPI_SPECPROBE_REASON_INDISTINGUISHABLE ||
                     def.result.reason ==
                         UAPI_SPECPROBE_REASON_NO_CLFLUSH);
    }

    /* The bounded wait must cover the clamped maximum trial request. */
    KTEST_ASSERT(M41_BOUNDED_WAIT_SECONDS < M41_WAIT_SECONDS);

    /* M41 adds no syscall; the frozen ABI remains at the M22 bound. */
    KTEST_ASSERT(UAPI_SYSCALL_M41_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M44_MAX == 75u);
    KTEST_ASSERT(UAPI_SYSCALL_M45_MAX == UAPI_SYSCALL_MAX);

    pr_info("m41: contract default=%u over=%u/%u zero=%u/%u "
            "usage=%d verdict=%s reason=%s abi=%u",
            (unsigned int)def.result.completed,
            (unsigned int)over.result.trials,
            (unsigned int)over.result.completed,
            (unsigned int)zero.result.trials,
            (unsigned int)zero.result.completed,
            bad.status, m41_verdict_name(def.result.verdict),
            m41_reason_name(def.result.reason),
            (unsigned int)UAPI_SYSCALL_M41_MAX);
}
