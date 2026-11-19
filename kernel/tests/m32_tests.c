#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/compiler.h>
#include <kernel/cpu.h>
#include <kernel/io.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m32_tests.h>
#include <kernel/percpu.h>
#include <kernel/speculation.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>
#include <kernel/vmx.h>

#define M32_USER_WAIT_SECONDS 30u
#define M32_TEXT_SCAN_LIMIT  (1024u * 1024u)

#define M32_PROBE_WRITABLE   (1u << 0)
#define M32_PROBE_HARDWIRED  (1u << 1)
#define M32_PROBE_RESTORED   (1u << 2)

struct m32_thunk {
    const char *name;
    const uint8_t *code;
};

extern uint8_t __text_start[];
extern uint8_t __text_end[];

extern const uint8_t __x86_indirect_thunk_rax[];
extern const uint8_t __x86_indirect_thunk_rbx[];
extern const uint8_t __x86_indirect_thunk_rcx[];
extern const uint8_t __x86_indirect_thunk_rdx[];
extern const uint8_t __x86_indirect_thunk_rsi[];
extern const uint8_t __x86_indirect_thunk_rdi[];
extern const uint8_t __x86_indirect_thunk_rbp[];
extern const uint8_t __x86_indirect_thunk_r8[];
extern const uint8_t __x86_indirect_thunk_r9[];
extern const uint8_t __x86_indirect_thunk_r10[];
extern const uint8_t __x86_indirect_thunk_r11[];
extern const uint8_t __x86_indirect_thunk_r12[];
extern const uint8_t __x86_indirect_thunk_r13[];
extern const uint8_t __x86_indirect_thunk_r14[];
extern const uint8_t __x86_indirect_thunk_r15[];

/*
 * This table is writable data on purpose. Storing function addresses in a
 * const object would leave R_X86_64_64 relocations in .rodata, and the static
 * PIE link would then need DT_TEXTREL. A .data-resident table keeps the text
 * segment free of dynamic relocations.
 */
static struct m32_thunk m32_thunks[] = {
    {"rax", __x86_indirect_thunk_rax},
    {"rbx", __x86_indirect_thunk_rbx},
    {"rcx", __x86_indirect_thunk_rcx},
    {"rdx", __x86_indirect_thunk_rdx},
    {"rsi", __x86_indirect_thunk_rsi},
    {"rdi", __x86_indirect_thunk_rdi},
    {"rbp", __x86_indirect_thunk_rbp},
    {"r8", __x86_indirect_thunk_r8},
    {"r9", __x86_indirect_thunk_r9},
    {"r10", __x86_indirect_thunk_r10},
    {"r11", __x86_indirect_thunk_r11},
    {"r12", __x86_indirect_thunk_r12},
    {"r13", __x86_indirect_thunk_r13},
    {"r14", __x86_indirect_thunk_r14},
    {"r15", __x86_indirect_thunk_r15},
};

typedef uint64_t (*m32_binary_fn)(uint64_t, uint64_t);

static m32_binary_fn volatile m32_binary_target;
static struct user_process m32_process;
static uint8_t m32_elf[64u * 1024u];

static struct vfs_cred m32_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static bool m32_thunk_shape(const uint8_t *code)
{
    bool lfence = false;
    bool ret = false;

    if (code[0] != 0xe8u) {
        return false;
    }
    for (uint32_t i = 0; i + 2u < 32u; i++) {
        if (code[i] == 0x0fu && code[i + 1u] == 0xaeu &&
            code[i + 2u] == 0xe8u) {
            lfence = true;
        }
        if (code[i] == 0xc3u) {
            ret = true;
            break;
        }
    }
    return lfence && ret;
}

static uint32_t m32_count_thunk_calls(void)
{
    const uint8_t *text = __text_start;
    uintptr_t text_address = (uintptr_t)__text_start;
    size_t length = (size_t)(__text_end - __text_start);
    uint32_t calls = 0;

    if (length > M32_TEXT_SCAN_LIMIT) {
        length = M32_TEXT_SCAN_LIMIT;
    }
    for (size_t i = 0; i + 5u <= length; i++) {
        int32_t displacement;
        uintptr_t target;

        if (text[i] != 0xe8u) {
            continue;
        }
        memcpy(&displacement, &text[i + 1u], sizeof(displacement));
        target = (uintptr_t)(text_address + i + 5u) +
                 (uintptr_t)(intptr_t)displacement;
        for (size_t t = 0; t < sizeof(m32_thunks) / sizeof(m32_thunks[0]);
             t++) {
            if (target == (uintptr_t)m32_thunks[t].code) {
                calls++;
                break;
            }
        }
    }
    return calls;
}

KERNEL_NOINLINE static uint64_t m32_add_values(uint64_t left, uint64_t right)
{
    return left + right;
}

KERNEL_NOINLINE static uint64_t m32_call_binary(m32_binary_fn function,
                                                uint64_t left,
                                                uint64_t right)
{
    return function(left, right);
}

static long m32_read_program(void)
{
    struct vfs_file *file = NULL;
    long length;

    if (vfs_open("/bin/m30test", UAPI_O_RDONLY, 0, m32_root_cred(), &file) !=
        0) {
        return -1;
    }
    length = vfs_read(file, 0, m32_elf, sizeof(m32_elf));
    vfs_file_put(file);
    if (length <= 0 || (size_t)length >= sizeof(m32_elf)) {
        return -1;
    }
    return length;
}

static bool m32_run_user_program(void)
{
    const char *error = NULL;
    long length = m32_read_program();
    bool ok;

    if (length <= 0) {
        return false;
    }
    memset(&m32_process, 0, sizeof(m32_process));
    if (!user_process_load(&m32_process, m32_elf, (size_t)length, "m32test",
                           &error)) {
        pr_error("m32: user load failed: %s",
                 error != NULL ? error : "unknown error");
        return false;
    }
    if (!user_process_start(&m32_process)) {
        user_process_destroy(&m32_process);
        return false;
    }
    if (!user_process_wait(&m32_process, M32_USER_WAIT_SECONDS)) {
        user_process_destroy(&m32_process);
        return false;
    }
    ok = m32_process.exit_status == 0 && !m32_process.failed;
    user_process_destroy(&m32_process);
    return ok;
}

static uint32_t m32_probe_ctrl_bit(uint64_t bit)
{
    uint64_t original = cpu_read_msr(MSR_IA32_SPEC_CTRL);
    uint64_t cleared;
    uint64_t restored;
    uint32_t result = 0;

    cpu_write_msr(MSR_IA32_SPEC_CTRL, original & ~bit);
    cleared = cpu_read_msr(MSR_IA32_SPEC_CTRL);
    cpu_write_msr(MSR_IA32_SPEC_CTRL, original);
    restored = cpu_read_msr(MSR_IA32_SPEC_CTRL);

    result |= (cleared & bit) == 0u ? M32_PROBE_WRITABLE
                                    : M32_PROBE_HARDWIRED;
    if ((restored & bit) == (original & bit)) {
        result |= M32_PROBE_RESTORED;
    }
    return result;
}

void m32_test_detection(void)
{
    const struct speculation_info *info = speculation_get_info();
    struct cpuid_result leaf7 = cpu_cpuid(7, 0);
    uint64_t caps;

    KTEST_ASSERT(info->retpoline);
    KTEST_ASSERT(cpu_get_info()->max_basic_leaf >= 7u);
    KTEST_ASSERT(info->has_md_clear ==
                 ((leaf7.edx & SPEC_CPUID_MD_CLEAR) != 0u));
    KTEST_ASSERT(info->has_ibrs_ibpb ==
                 ((leaf7.edx & SPEC_CPUID_IBRS_IBPB) != 0u));
    KTEST_ASSERT(info->has_stibp ==
                 ((leaf7.edx & SPEC_CPUID_STIBP) != 0u));
    KTEST_ASSERT(info->has_l1d_flush ==
                 ((leaf7.edx & SPEC_CPUID_L1D_FLUSH) != 0u));
    KTEST_ASSERT(info->has_arch_capabilities ==
                 ((leaf7.edx & SPEC_CPUID_ARCH_CAPS) != 0u));
    KTEST_ASSERT(info->has_ssbd ==
                 ((leaf7.edx & SPEC_CPUID_SSBD) != 0u));
    KTEST_ASSERT(info->has_rtm ==
                 ((leaf7.ebx & SPEC_CPUID_RTM) != 0u));

    caps = info->has_arch_capabilities
               ? cpu_read_msr(MSR_IA32_ARCH_CAPABILITIES)
               : 0u;
    KTEST_ASSERT(info->arch_capabilities == caps);
    KTEST_ASSERT(info->rdcl_no == ((caps & ARCH_CAP_RDCL_NO) != 0u));
    KTEST_ASSERT(info->ibrs_all == ((caps & ARCH_CAP_IBRS_ALL) != 0u));
    KTEST_ASSERT(info->ssb_no == ((caps & ARCH_CAP_SSB_NO) != 0u));
    KTEST_ASSERT(info->mds_no == ((caps & ARCH_CAP_MDS_NO) != 0u));
    KTEST_ASSERT(info->taa_no == ((caps & ARCH_CAP_TAA_NO) != 0u));
    KTEST_ASSERT(info->has_tsx_ctrl ==
                 ((caps & ARCH_CAP_TSX_CTRL) != 0u));

    KTEST_ASSERT(info->mds_vulnerable == !info->mds_no);
    KTEST_ASSERT(info->taa_vulnerable ==
                 (!info->taa_no && info->has_rtm));
    KTEST_ASSERT(info->l1tf_vulnerable == !info->rdcl_no);
    KTEST_ASSERT(info->ssb_vulnerable == !info->ssb_no);
    KTEST_ASSERT(info->ibpb_on == info->has_ibrs_ibpb);
    KTEST_ASSERT(info->l1d_flush_on ==
                 (info->l1tf_vulnerable && info->has_l1d_flush));
    KTEST_ASSERT(info->verw_on ==
                 (info->has_md_clear &&
                  (info->mds_vulnerable ||
                   (info->taa_vulnerable && !info->tsx_disabled))));
    KTEST_ASSERT(info->cpus_configured == percpu_online_count());

    pr_info("m32: detection ibrs_ibpb=%s stibp=%s ssbd=%s md_clear=%s l1d_flush=%s arch_caps=%s tsx_ctrl=%s mds=%s taa=%s l1tf=%s ssb=%s",
            cpu_bool_string(info->has_ibrs_ibpb),
            cpu_bool_string(info->has_stibp),
            cpu_bool_string(info->has_ssbd),
            cpu_bool_string(info->has_md_clear),
            cpu_bool_string(info->has_l1d_flush),
            cpu_bool_string(info->has_arch_capabilities),
            cpu_bool_string(info->has_tsx_ctrl),
            info->mds_vulnerable ? "vulnerable" : "not-affected",
            info->taa_vulnerable ? "vulnerable" : "not-affected",
            info->l1tf_vulnerable ? "vulnerable" : "not-affected",
            info->ssb_vulnerable ? "vulnerable" : "not-affected");
}

void m32_test_retpoline(void)
{
    uint32_t valid = 0;
    uint32_t calls;
    m32_binary_fn function;

    for (size_t i = 0; i < sizeof(m32_thunks) / sizeof(m32_thunks[0]); i++) {
        if (m32_thunk_shape(m32_thunks[i].code)) {
            valid++;
        }
    }
    KTEST_ASSERT(valid == sizeof(m32_thunks) / sizeof(m32_thunks[0]));

    m32_binary_target = m32_add_values;
    function = m32_binary_target;
    KTEST_ASSERT(function != NULL);
    KTEST_ASSERT(m32_call_binary(function, 20u, 22u) == 42u);
    KTEST_ASSERT(m32_call_binary(m32_add_values, 1u, 2u) == 3u);

    calls = m32_count_thunk_calls();
    KTEST_ASSERT(calls > 0u);

    pr_info("m32: retpoline thunks=%u call_sites=%u indirect=1",
            (unsigned int)valid, (unsigned int)calls);
}

void m32_test_controls(void)
{
    const struct speculation_info *info = speculation_get_info();
    uint64_t ctrl = 0;
    uint32_t writable = 0;
    uint32_t hardwired = 0;
    uint32_t probes = 0;
    uint64_t flags = cpu_read_rflags();
    bool interrupts = (flags & 0x200u) != 0;

    if (info->has_ibrs_ibpb || info->has_stibp || info->has_ssbd) {
        ctrl = cpu_read_msr(MSR_IA32_SPEC_CTRL);
    }
    KTEST_ASSERT(info->ibrs_on ==
                 (info->has_ibrs_ibpb && (ctrl & SPEC_CTRL_IBRS) != 0u));
    KTEST_ASSERT(info->stibp_on ==
                 (info->has_stibp && (ctrl & SPEC_CTRL_STIBP) != 0u));
    KTEST_ASSERT(info->ssbd_on ==
                 (info->has_ssbd && info->ssb_vulnerable &&
                  (ctrl & SPEC_CTRL_SSBD) != 0u));

    if (interrupts) {
        interrupts_disable();
    }
    if (info->has_ibrs_ibpb && (ctrl & SPEC_CTRL_IBRS) != 0u) {
        uint32_t probe = m32_probe_ctrl_bit(SPEC_CTRL_IBRS);

        probes++;
        KTEST_ASSERT((probe & M32_PROBE_RESTORED) != 0u);
        writable += (probe & M32_PROBE_WRITABLE) != 0u ? 1u : 0u;
        hardwired += (probe & M32_PROBE_HARDWIRED) != 0u ? 1u : 0u;
    }
    if (info->has_stibp && (ctrl & SPEC_CTRL_STIBP) != 0u) {
        uint32_t probe = m32_probe_ctrl_bit(SPEC_CTRL_STIBP);

        probes++;
        KTEST_ASSERT((probe & M32_PROBE_RESTORED) != 0u);
        writable += (probe & M32_PROBE_WRITABLE) != 0u ? 1u : 0u;
        hardwired += (probe & M32_PROBE_HARDWIRED) != 0u ? 1u : 0u;
    }
    if (info->has_ssbd && info->ssb_vulnerable &&
        (ctrl & SPEC_CTRL_SSBD) != 0u) {
        uint32_t probe = m32_probe_ctrl_bit(SPEC_CTRL_SSBD);

        probes++;
        KTEST_ASSERT((probe & M32_PROBE_RESTORED) != 0u);
        writable += (probe & M32_PROBE_WRITABLE) != 0u ? 1u : 0u;
        hardwired += (probe & M32_PROBE_HARDWIRED) != 0u ? 1u : 0u;
    }
    if (interrupts) {
        interrupts_enable();
    }

    KTEST_ASSERT(writable + hardwired == probes);
    if (ctrl != 0u) {
        KTEST_ASSERT(cpu_read_msr(MSR_IA32_SPEC_CTRL) == ctrl);
    }

    if (info->taa_vulnerable && info->has_tsx_ctrl) {
        uint64_t tsx = cpu_read_msr(MSR_IA32_TSX_CTRL);

        KTEST_ASSERT(info->tsx_disabled ==
                     ((tsx & TSX_CTRL_RTM_DISABLE) != 0u));
    }

    pr_info("m32: controls ibrs=%s stibp=%s ssbd=%s probes=%u writable=%u hardwired=%u tsx=%s",
            cpu_bool_string(info->ibrs_on),
            cpu_bool_string(info->stibp_on),
            cpu_bool_string(info->ssbd_on),
            (unsigned int)probes, (unsigned int)writable,
            (unsigned int)hardwired,
            cpu_bool_string(info->tsx_disabled));
}

void m32_test_ibpb(void)
{
    const struct speculation_info *info = speculation_get_info();
    struct speculation_stats before;
    struct speculation_stats after;
    uint64_t context_before;
    uint64_t requests_before;
    bool ran;

    speculation_snapshot(&before);
    requests_before = before.ibpb_requests;
    if (info->has_ibrs_ibpb) {
        speculation_ibpb();
        speculation_ibpb();
        speculation_snapshot(&before);
        KTEST_ASSERT(before.ibpb_requests >= requests_before + 2u);
    }
    context_before = before.ibpb_context_switches;

    ran = m32_run_user_program();
    KTEST_ASSERT(ran);

    speculation_snapshot(&after);
    if (info->has_ibrs_ibpb) {
        KTEST_ASSERT(after.ibpb_context_switches > context_before);
    } else {
        KTEST_ASSERT(after.ibpb_context_switches == context_before);
    }

    pr_info("m32: ibpb supported=%s requests=%llu context=%llu status=%s",
            cpu_bool_string(info->has_ibrs_ibpb),
            (unsigned long long)after.ibpb_requests,
            (unsigned long long)after.ibpb_context_switches,
            ran ? "0" : "failed");
}

void m32_test_buffer_clear(void)
{
    const struct speculation_info *info = speculation_get_info();
    struct speculation_stats before;
    struct speculation_stats after;
    struct speculation_stats start;
    struct speculation_stats end;
    uint64_t exits;
    uint64_t flushed;
    uint64_t skipped;
    bool l1d_flushed;

    speculation_snapshot(&before);
    speculation_clear_buffers();
    speculation_snapshot(&after);
    KTEST_ASSERT(after.buffer_clear_calls == before.buffer_clear_calls + 1u);
    KTEST_ASSERT(after.buffer_clear_verw == before.buffer_clear_verw + 1u);

    speculation_snapshot(&start);
    KTEST_ASSERT(m32_run_user_program());
    speculation_snapshot(&end);
    exits = end.user_exits - start.user_exits;
    flushed = end.buffer_clear_verw - start.buffer_clear_verw;
    skipped = end.buffer_clear_skips - start.buffer_clear_skips;
    KTEST_ASSERT(exits > 0u);
    if (info->verw_on) {
        KTEST_ASSERT(flushed == exits);
    } else {
        KTEST_ASSERT(skipped == exits);
    }

    speculation_snapshot(&before);
    l1d_flushed = speculation_l1d_flush();
    speculation_snapshot(&after);
    KTEST_ASSERT(l1d_flushed == info->has_l1d_flush);
    if (info->has_l1d_flush) {
        KTEST_ASSERT(after.l1d_flush_requests ==
                     before.l1d_flush_requests + 1u);
    } else {
        KTEST_ASSERT(after.l1d_flush_skips == before.l1d_flush_skips + 1u);
    }

    if (vmx_available()) {
        struct vmx_guest_result result;
        struct speculation_stats vmx_before;
        struct speculation_stats vmx_after;
        uint64_t expected = (info->l1tf_vulnerable &&
                             info->has_l1d_flush) ? 1u : 0u;

        memset(&result, 0, sizeof(result));
        speculation_snapshot(&vmx_before);
        KTEST_ASSERT(vmx_run_guest(VMX_GUEST_HLT, &result) == 0);
        KTEST_ASSERT(result.exit_reason == VMX_EXIT_REASON_HLT);
        speculation_snapshot(&vmx_after);
        KTEST_ASSERT(vmx_after.l1d_flush_requests -
                     vmx_before.l1d_flush_requests == expected);
        pr_info("m32: vm-entry l1d_flush=%llu expected=%llu exit_reason=%u",
                (unsigned long long)(vmx_after.l1d_flush_requests -
                                     vmx_before.l1d_flush_requests),
                (unsigned long long)expected, result.exit_reason);
    }

    pr_info("m32: buffers verw=%s user_exits=%llu flushed=%llu skipped=%llu l1tf=%s l1d=%s",
            cpu_bool_string(info->verw_on),
            (unsigned long long)exits,
            (unsigned long long)flushed,
            (unsigned long long)skipped,
            info->l1tf_vulnerable ? "vulnerable" : "not-affected",
            cpu_bool_string(info->has_l1d_flush));
}

void m32_test_syscall_table(void)
{
    const struct speculation_info *info = speculation_get_info();

    KTEST_ASSERT(UAPI_SYSCALL_M32_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M42_MAX);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
    }
    KTEST_ASSERT(info->retpoline);

    pr_info("m32: syscall table unchanged count=%u abi=%u retpoline=1",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX);
}
