#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/spec.h>
#include <uapi/specprobe.h>
#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/cpu.h>
#include <kernel/ktest.h>
#include <kernel/lockdown.h>
#include <kernel/log.h>
#include <kernel/m42_tests.h>
#include <kernel/speculation.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>

#define M42_WAIT_SECONDS 30u
#define M42_ELF_BYTES    (128u * 1024u)
#define M42_PATH_SPEC    "/specprobe-spec"

static struct user_process m42_process;
static uint8_t m42_elf[M42_ELF_BYTES];

static struct vfs_cred m42_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static long m42_read_program(void)
{
    struct vfs_file *file = NULL;
    long length;

    if (vfs_open("/bin/specprobe", UAPI_O_RDONLY, 0, m42_root_cred(),
                 &file) != 0) {
        return -1;
    }
    length = vfs_read(file, 0, m42_elf, sizeof(m42_elf));
    vfs_file_put(file);
    if (length <= 0 || (size_t)length >= sizeof(m42_elf)) {
        return -1;
    }
    return length;
}

static bool m42_read_result(const char *path,
                            struct uapi_specprobe_result *out)
{
    struct vfs_file *file = NULL;
    struct uapi_specprobe_result record;
    uint8_t extra = 0u;
    long length;

    if (vfs_open(path, UAPI_O_RDONLY, 0, m42_root_cred(), &file) != 0) {
        return false;
    }
    length = vfs_read(file, 0, &record, sizeof(record));
    if (length != (long)sizeof(record)) {
        vfs_file_put(file);
        return false;
    }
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

static uint32_t m42_expected_features(const struct speculation_info *info)
{
    uint32_t bits = UAPI_SPEC_FEATURE_RETPOLINE;

    if (info->has_ibrs_ibpb) {
        bits |= UAPI_SPEC_FEATURE_IBRS_IBPB;
    }
    if (info->has_stibp) {
        bits |= UAPI_SPEC_FEATURE_STIBP;
    }
    if (info->has_ssbd) {
        bits |= UAPI_SPEC_FEATURE_SSBD;
    }
    if (info->has_l1d_flush) {
        bits |= UAPI_SPEC_FEATURE_L1D_FLUSH;
    }
    if (info->has_md_clear) {
        bits |= UAPI_SPEC_FEATURE_MD_CLEAR;
    }
    if (info->has_arch_capabilities) {
        bits |= UAPI_SPEC_FEATURE_ARCH_CAPS;
    }
    if (info->has_tsx_ctrl) {
        bits |= UAPI_SPEC_FEATURE_TSX_CTRL;
    }
    if (info->has_rtm) {
        bits |= UAPI_SPEC_FEATURE_RTM;
    }
    if (info->has_bhi_ctrl) {
        bits |= UAPI_SPEC_FEATURE_BHI_CTRL;
    }
    return bits;
}

static uint32_t m42_expected_vulnerabilities(
    const struct speculation_info *info)
{
    uint32_t bits = 0u;

    if (info->mds_vulnerable) {
        bits |= UAPI_SPEC_VULN_MDS;
    }
    if (info->taa_vulnerable) {
        bits |= UAPI_SPEC_VULN_TAA;
    }
    if (info->l1tf_vulnerable) {
        bits |= UAPI_SPEC_VULN_L1TF;
    }
    if (info->ssb_vulnerable) {
        bits |= UAPI_SPEC_VULN_SSB;
    }
    if (info->bhi_vulnerable) {
        bits |= UAPI_SPEC_VULN_BHI;
    }
    return bits;
}

static uint32_t m42_expected_controls(const struct speculation_info *info)
{
    uint32_t bits = UAPI_SPEC_CONTROL_RETPOLINE;

    if (info->ibrs_on) {
        bits |= UAPI_SPEC_CONTROL_IBRS;
    }
    if (info->stibp_on) {
        bits |= UAPI_SPEC_CONTROL_STIBP;
    }
    if (info->ssbd_on) {
        bits |= UAPI_SPEC_CONTROL_SSBD;
    }
    if (info->ibpb_on) {
        bits |= UAPI_SPEC_CONTROL_IBPB;
    }
    if (info->tsx_disabled) {
        bits |= UAPI_SPEC_CONTROL_TSX_DISABLED;
    }
    if (info->verw_on) {
        bits |= UAPI_SPEC_CONTROL_VERW;
    }
    if (info->l1d_flush_on) {
        bits |= UAPI_SPEC_CONTROL_L1D_FLUSH;
    }
    if (info->bhi_dis_s_on) {
        bits |= UAPI_SPEC_CONTROL_BHI_DIS_S;
    }
    if (info->rsb_fill_on) {
        bits |= UAPI_SPEC_CONTROL_RSB_FILL;
    }
    return bits;
}

void m42_test_info(void)
{
    const struct speculation_info *source = speculation_get_info();
    struct uapi_spec_info first;
    struct uapi_spec_info second;
    struct uapi_specprobe_result result;
    const char *error = NULL;
    uint64_t faults_before = user_get_stats()->faults;
    long length;
    int pid;
    int status = -1;

    KTEST_ASSERT(sizeof(struct uapi_spec_info) == 192u);
    KTEST_ASSERT(speculation_fill_info(NULL, UAPI_SPEC_SSBD_AUTO) == false);
    KTEST_ASSERT(speculation_fill_info(&first, UAPI_SPEC_SSBD_AUTO));
    KTEST_ASSERT(first.magic == UAPI_SPEC_INFO_MAGIC);
    KTEST_ASSERT(first.version == UAPI_SPEC_INFO_VERSION);
    KTEST_ASSERT(first.size == sizeof(first));
    KTEST_ASSERT(first.abi_max == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(first.abi_max == UAPI_SYSCALL_M48_MAX);
    KTEST_ASSERT(first.policy == UAPI_SPEC_SSBD_AUTO);
    KTEST_ASSERT(first.features == m42_expected_features(source));
    KTEST_ASSERT(first.vulnerabilities ==
                 m42_expected_vulnerabilities(source));
    KTEST_ASSERT(first.controls == m42_expected_controls(source));
    KTEST_ASSERT(first.rsb_policy ==
                 (source->rsb_fill_on ? UAPI_SPEC_RSB_FILL
                                      : UAPI_SPEC_RSB_SKIP));
    KTEST_ASSERT(first.v2_mode ==
                 (source->ibrs_on ? UAPI_SPEC_V2_RETPOLINE_IBRS
                                  : UAPI_SPEC_V2_RETPOLINE));
    KTEST_ASSERT(first.cpus_configured == source->cpus_configured);
    KTEST_ASSERT(first.spec_ctrl == source->spec_ctrl);
    KTEST_ASSERT(first.arch_capabilities == source->arch_capabilities);
    if (!source->bhi_vulnerable) {
        KTEST_ASSERT(first.bhi_state == UAPI_SPEC_BHI_NOT_AFFECTED);
    } else if (source->bhi_dis_s_on) {
        KTEST_ASSERT(first.bhi_state == UAPI_SPEC_BHI_DISABLED);
    } else {
        KTEST_ASSERT(first.bhi_state == UAPI_SPEC_BHI_FAILED ||
                     first.bhi_state == UAPI_SPEC_BHI_UNSUPPORTED);
    }

    /* A different policy changes only the policy field. */
    KTEST_ASSERT(speculation_fill_info(&second, UAPI_SPEC_SSBD_ON));
    KTEST_ASSERT(second.policy == UAPI_SPEC_SSBD_ON);
    KTEST_ASSERT(second.magic == first.magic);
    KTEST_ASSERT(second.version == first.version);
    KTEST_ASSERT(second.size == first.size);
    KTEST_ASSERT(second.abi_max == first.abi_max);
    KTEST_ASSERT(second.features == first.features);
    KTEST_ASSERT(second.vulnerabilities == first.vulnerabilities);
    KTEST_ASSERT(second.controls == first.controls);

    /* The kernel-side syscall rejects a NULL snapshot without a process. */
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_SPEC_INFO, 0u, 0u, 0u, 0u, 0u,
                                0u) == -UAPI_EFAULT);

    (void)vfs_unlink(M42_PATH_SPEC, m42_root_cred());
    length = m42_read_program();
    KTEST_ASSERT(length > 0);
    memset(&m42_process, 0, sizeof(m42_process));
    KTEST_ASSERT(user_process_load(&m42_process, m42_elf, (size_t)length,
                                   "specprobe:spec", &error));
    KTEST_ASSERT(user_process_start(&m42_process));
    KTEST_ASSERT(user_process_wait(&m42_process, M42_WAIT_SECONDS));
    status = m42_process.exit_status;
    pid = m42_process.pid;
    pr_info("m42: spec probe status=%d", status);
    if (!m42_read_result(M42_PATH_SPEC, &result)) {
        pr_error("m42: spec probe result missing or invalid");
        user_process_destroy(&m42_process);
        KTEST_ASSERT(false);
    }
    pr_info("m42: spec probe checks=%u verdict=%u reason=%u",
            (unsigned int)result.completed,
            (unsigned int)result.verdict, (unsigned int)result.reason);
    KTEST_ASSERT(status == UAPI_SPECPROBE_EXIT_OK);
    user_process_destroy(&m42_process);

    KTEST_ASSERT(uapi_specprobe_valid(&result));
    KTEST_ASSERT(result.mode == UAPI_SPECPROBE_MODE_SPEC);
    KTEST_ASSERT(result.pid == (uint32_t)pid);
    KTEST_ASSERT(result.trials == UAPI_SPEC_INFO_VERSION);
    KTEST_ASSERT(result.completed == UAPI_SPECPROBE_SPEC_CHECKS);
    KTEST_ASSERT(result.secret == UAPI_SPEC_INFO_MAGIC);
    KTEST_ASSERT(result.leak_hits == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(result.leak_trials == sizeof(struct uapi_spec_info));
    KTEST_ASSERT(result.masked_hits == first.features);
    KTEST_ASSERT(result.masked_trials == first.vulnerabilities);
    KTEST_ASSERT((result.reserved & ~UAPI_SPECPROBE_SPEC_FLAG_OFF_DENIED) ==
                 first.controls);
    KTEST_ASSERT(((result.reserved & UAPI_SPECPROBE_SPEC_FLAG_OFF_DENIED) !=
                  0u) ==
                 (lockdown_get() >= LOCKDOWN_CONFIDENTIALITY));
    KTEST_ASSERT(result.unmasked_index == UAPI_SPEC_SSBD_AUTO);
    KTEST_ASSERT(result.masked_index == UAPI_SPEC_SSBD_ON);
    KTEST_ASSERT(result.recovered == UAPI_SPEC_SSBD_AUTO);
    KTEST_ASSERT(result.verdict == UAPI_SPECPROBE_VERDICT_OK);
    KTEST_ASSERT(result.reason == UAPI_SPECPROBE_REASON_OK);
    KTEST_ASSERT(result.target >= USER_IMAGE_BASE);
    KTEST_ASSERT(result.target < USER_ADDRESS_LIMIT);
    KTEST_ASSERT(user_get_stats()->faults == faults_before);

    pr_info("m42: info version=%u size=%u abi=%u features=0x%x vuln=0x%x controls=0x%x ring3=%u checks=%u",
            (unsigned int)first.version, (unsigned int)first.size,
            (unsigned int)first.abi_max, (unsigned int)first.features,
            (unsigned int)first.vulnerabilities,
            (unsigned int)first.controls,
            (unsigned int)result.mode, (unsigned int)result.completed);
}

void m42_test_control(void)
{
    static struct user_process probe;
    struct speculation_stats before;
    struct speculation_stats after;
    struct audit_record record;
    uint64_t audit_before = audit_sequence();
    long result;

    speculation_snapshot(&before);
    memset(&probe, 0, sizeof(probe));
    probe.pid = 4242;
    probe.uid = 0;
    probe.ssbd_policy = UAPI_SPEC_SSBD_AUTO;

    result = speculation_process_control(NULL, UAPI_SPEC_SSBD_AUTO);
    KTEST_ASSERT(result == -UAPI_EPERM);

    result = speculation_process_control(&probe, 99u);
    KTEST_ASSERT(result == -UAPI_EINVAL);
    KTEST_ASSERT(probe.ssbd_policy == UAPI_SPEC_SSBD_AUTO);

    result = speculation_process_control(&probe, UAPI_SPEC_SSBD_ON);
    KTEST_ASSERT(result == UAPI_SPEC_SSBD_ON);
    KTEST_ASSERT(probe.ssbd_policy == UAPI_SPEC_SSBD_ON);
    KTEST_ASSERT(audit_sequence() == audit_before + 3u);
    KTEST_ASSERT(audit_read(audit_sequence(), &record));
    KTEST_ASSERT(record.type == AUDIT_TYPE_SPEC_POLICY);
    KTEST_ASSERT(record.status == 0);
    KTEST_ASSERT(record.subject == 4242u);
    KTEST_ASSERT((record.detail & 0xFFFFFFFFu) == UAPI_SPEC_SSBD_ON);

    /*
     * M21 raises lockdown to confidentiality for the rest of the boot, so
     * OFF succeeds only when the live level permits it. Both branches still
     * exercise the stored policy and the audit record.
     */
    result = speculation_process_control(&probe, UAPI_SPEC_SSBD_OFF);
    if (lockdown_get() >= LOCKDOWN_CONFIDENTIALITY) {
        KTEST_ASSERT(result == -UAPI_EPERM);
        KTEST_ASSERT(probe.ssbd_policy == UAPI_SPEC_SSBD_ON);
        KTEST_ASSERT(audit_read(audit_sequence(), &record));
        KTEST_ASSERT(record.type == AUDIT_TYPE_SPEC_DENIED);
        KTEST_ASSERT(record.status == -UAPI_EPERM);
    } else {
        KTEST_ASSERT(result == UAPI_SPEC_SSBD_OFF);
        KTEST_ASSERT(probe.ssbd_policy == UAPI_SPEC_SSBD_OFF);
    }
    KTEST_ASSERT(speculation_process_control(&probe,
                                              UAPI_SPEC_SSBD_AUTO) ==
                 UAPI_SPEC_SSBD_AUTO);

    /* A non-root process can request ON/AUTO but never OFF. */
    probe.uid = 1000u;
    result = speculation_process_control(&probe, UAPI_SPEC_SSBD_OFF);
    KTEST_ASSERT(result == -UAPI_EPERM);
    KTEST_ASSERT(probe.ssbd_policy == UAPI_SPEC_SSBD_AUTO);
    KTEST_ASSERT(audit_read(audit_sequence(), &record));
    KTEST_ASSERT(record.type == AUDIT_TYPE_SPEC_DENIED);
    KTEST_ASSERT(record.status == -UAPI_EPERM);
    result = speculation_process_control(&probe, UAPI_SPEC_SSBD_ON);
    KTEST_ASSERT(result == UAPI_SPEC_SSBD_ON);
    result = speculation_process_control(&probe, UAPI_SPEC_SSBD_AUTO);
    KTEST_ASSERT(result == UAPI_SPEC_SSBD_AUTO);

    /*
     * Lockdown is monotonic, so exercise the pure policy gate instead of
     * raising the live level and losing the rest of the test boot.
     */
    KTEST_ASSERT(speculation_control_check(
                     0u, UAPI_SPEC_SSBD_AUTO, LOCKDOWN_NONE) == 0);
    KTEST_ASSERT(speculation_control_check(
                     0u, UAPI_SPEC_SSBD_ON, LOCKDOWN_CONFIDENTIALITY) == 0);
    KTEST_ASSERT(speculation_control_check(
                     0u, UAPI_SPEC_SSBD_OFF, LOCKDOWN_CONFIDENTIALITY) ==
                 -UAPI_EPERM);
    KTEST_ASSERT(speculation_control_check(
                     1000u, UAPI_SPEC_SSBD_OFF, LOCKDOWN_NONE) ==
                 -UAPI_EPERM);
    KTEST_ASSERT(speculation_control_check(
                     1000u, UAPI_SPEC_SSBD_ON, LOCKDOWN_NONE) == 0);
    KTEST_ASSERT(speculation_control_check(
                     0u, 3u, LOCKDOWN_NONE) == -UAPI_EINVAL);

    speculation_snapshot(&after);
    if (lockdown_get() >= LOCKDOWN_CONFIDENTIALITY) {
        KTEST_ASSERT(after.spec_control_sets ==
                     before.spec_control_sets + 4u);
        KTEST_ASSERT(after.spec_control_denials ==
                     before.spec_control_denials + 4u);
    } else {
        KTEST_ASSERT(after.spec_control_sets ==
                     before.spec_control_sets + 5u);
        KTEST_ASSERT(after.spec_control_denials ==
                     before.spec_control_denials + 3u);
    }
    KTEST_ASSERT(audit_sequence() == audit_before + 8u);
    KTEST_ASSERT(probe.ssbd_policy == UAPI_SPEC_SSBD_AUTO);

    pr_info("m42: control uid0=set/off uid1000=off-denied lockdown=denied invalid=denied sets=%llu denials=%llu policy=%s",
            (unsigned long long)after.spec_control_sets,
            (unsigned long long)after.spec_control_denials,
            speculation_policy_name(probe.ssbd_policy));
}

void m42_test_switch(void)
{
    static struct user_process first;
    static struct user_process second;
    const struct speculation_info *info = speculation_get_info();
    struct speculation_stats before;
    struct speculation_stats after;
    uint32_t default_policy = info->ssbd_on ? UAPI_SPEC_SSBD_ON
                                            : UAPI_SPEC_SSBD_OFF;
    uint64_t control;
    bool current;

    memset(&first, 0, sizeof(first));
    memset(&second, 0, sizeof(second));
    first.pid = 5001;
    second.pid = 5002;

    speculation_snapshot(&before);
    first.ssbd_policy = UAPI_SPEC_SSBD_AUTO;
    second.ssbd_policy = UAPI_SPEC_SSBD_ON;

    if (info->has_ssbd && info->ssb_vulnerable) {
        uint64_t expected_writes = 0u;

        control = cpu_read_msr(MSR_IA32_SPEC_CTRL);
        current = (control & SPEC_CTRL_SSBD) != 0;
        if (!current) {
            expected_writes++;
        }
        speculation_context_switch(&first, &second);
        control = cpu_read_msr(MSR_IA32_SPEC_CTRL);
        KTEST_ASSERT((control & SPEC_CTRL_SSBD) != 0u);

        second.ssbd_policy = UAPI_SPEC_SSBD_OFF;
        expected_writes++;
        speculation_context_switch(&first, &second);
        control = cpu_read_msr(MSR_IA32_SPEC_CTRL);
        KTEST_ASSERT((control & SPEC_CTRL_SSBD) == 0u);

        second.ssbd_policy = UAPI_SPEC_SSBD_AUTO;
        if (info->ssbd_on) {
            expected_writes++;
        }
        speculation_context_switch(&second, &first);
        control = cpu_read_msr(MSR_IA32_SPEC_CTRL);
        KTEST_ASSERT(((control & SPEC_CTRL_SSBD) != 0) == info->ssbd_on);

        /* Leaving the process restores the kernel default. */
        speculation_context_switch(&first, NULL);
        control = cpu_read_msr(MSR_IA32_SPEC_CTRL);
        KTEST_ASSERT(((control & SPEC_CTRL_SSBD) != 0) == info->ssbd_on);

        speculation_snapshot(&after);
        KTEST_ASSERT(after.ssbd_policy_switches ==
                     before.ssbd_policy_switches + 4u);
        KTEST_ASSERT(after.ssbd_policy_writes ==
                     before.ssbd_policy_writes + expected_writes);
        pr_info("m42: switch ssbd=yes applied=%llu released=%llu restored=%llu noops=%llu skips=%llu writes=%llu",
                (unsigned long long)(after.ssbd_policy_applies -
                                     before.ssbd_policy_applies),
                (unsigned long long)(after.ssbd_policy_releases -
                                     before.ssbd_policy_releases),
                (unsigned long long)(after.ssbd_policy_restores -
                                     before.ssbd_policy_restores),
                (unsigned long long)(after.ssbd_policy_noops -
                                     before.ssbd_policy_noops),
                (unsigned long long)(after.ssbd_policy_skips -
                                     before.ssbd_policy_skips),
                (unsigned long long)(after.ssbd_policy_writes -
                                     before.ssbd_policy_writes));
    } else {
        first.ssbd_policy = UAPI_SPEC_SSBD_OFF;
        speculation_context_switch(&first, &second);
        second.ssbd_policy = UAPI_SPEC_SSBD_ON;
        speculation_context_switch(&second, NULL);
        speculation_context_switch(NULL, &first);
        speculation_context_switch(&first, &second);
        speculation_snapshot(&after);
        KTEST_ASSERT(after.ssbd_policy_switches ==
                     before.ssbd_policy_switches + 4u);
        KTEST_ASSERT(after.ssbd_policy_skips ==
                     before.ssbd_policy_skips + 4u);
        pr_info("m42: switch ssbd=no default=%s skips=%llu",
                speculation_policy_name(default_policy),
                (unsigned long long)(after.ssbd_policy_skips -
                                     before.ssbd_policy_skips));
    }

    /* Every policy maps to a stable name for reports and audit consumers. */
    KTEST_ASSERT(strcmp(speculation_policy_name(UAPI_SPEC_SSBD_AUTO),
                        "auto") == 0);
    KTEST_ASSERT(strcmp(speculation_policy_name(UAPI_SPEC_SSBD_ON),
                        "on") == 0);
    KTEST_ASSERT(strcmp(speculation_policy_name(UAPI_SPEC_SSBD_OFF),
                        "off") == 0);
    KTEST_ASSERT(strcmp(speculation_policy_name(9u), "invalid") == 0);
}

void m42_test_report(void)
{
    const struct speculation_info *info = speculation_get_info();
    struct speculation_stats before;
    struct speculation_stats after;
    struct uapi_spec_info snapshot;
    uint64_t sequence = audit_sequence();
    uint32_t cpus = info->cpus_configured;
    uint64_t arch = info->arch_capabilities;
    bool ssbd = info->ssbd_on;

    speculation_snapshot(&before);
    speculation_report();
    speculation_report();
    speculation_snapshot(&after);

    KTEST_ASSERT(audit_sequence() == sequence);
    KTEST_ASSERT(info->cpus_configured == cpus);
    KTEST_ASSERT(info->arch_capabilities == arch);
    KTEST_ASSERT(info->ssbd_on == ssbd);
    KTEST_ASSERT(before.ssbd_policy_writes == after.ssbd_policy_writes);
    KTEST_ASSERT(before.spec_control_sets == after.spec_control_sets);
    KTEST_ASSERT(before.spec_control_denials == after.spec_control_denials);
    KTEST_ASSERT(speculation_fill_info(&snapshot,
                                       UAPI_SPEC_SSBD_POLICY_MAX + 1u));
    KTEST_ASSERT(snapshot.policy == UAPI_SPEC_SSBD_AUTO);

    pr_info("m42: report audit=%llu ssbd=%s policy=%s cpus=%u counters=stable",
            (unsigned long long)sequence, ssbd ? "yes" : "no",
            speculation_policy_name(snapshot.policy),
            (unsigned int)snapshot.cpus_configured);
}

void m42_test_syscall_table(void)
{
    const struct syscall_stats *stats = syscall_get_stats();

    KTEST_ASSERT(UAPI_SYS_SPEC_INFO == 72u);
    KTEST_ASSERT(UAPI_SYS_SPEC_CONTROL == 73u);
    KTEST_ASSERT(UAPI_SYSCALL_M42_MAX == 73u);
    KTEST_ASSERT(UAPI_SYSCALL_M44_MAX == 75u);
    KTEST_ASSERT(UAPI_SYSCALL_M48_MAX == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M41_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M41_MAX == UAPI_SYSCALL_M22_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M24_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M40_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M22_MAX == UAPI_SYS_AUDIT_STREAM);
    KTEST_ASSERT(UAPI_SYS_AUDIT_STREAM == 71u);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_SPEC_INFO));
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_SPEC_CONTROL));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SPEC_INFO), "spec_info") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SPEC_CONTROL),
                        "spec_control") == 0);

    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0u);
    }

    /* Bad pointers and invalid policies fail without a live user process. */
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_SPEC_INFO, 0u, 0u, 0u, 0u, 0u,
                                0u) == -UAPI_EFAULT);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_SPEC_CONTROL, 3u, 0u, 0u, 0u, 0u,
                                0u) == -UAPI_EINVAL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_SPEC_CONTROL, UAPI_SPEC_SSBD_OFF,
                                0u, 0u, 0u, 0u, 0u) == -UAPI_EPERM);
    KTEST_ASSERT(stats->spec_infos >= 2u);
    KTEST_ASSERT(stats->spec_controls >= 2u);

    pr_info("m42: syscall table count=%u abi=%u frozen=%u names=spec_info,spec_control infos=%llu controls=%llu",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX,
            (unsigned int)UAPI_SYSCALL_M41_MAX,
            (unsigned long long)stats->spec_infos,
            (unsigned long long)stats->spec_controls);
}
