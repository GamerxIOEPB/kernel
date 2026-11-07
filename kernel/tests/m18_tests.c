#include <stdbool.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/cpu.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m18_tests.h>
#include <kernel/pmm.h>
#include <kernel/string.h>
#include <kernel/vmx.h>

void m18_test_vmx_detect(void)
{
    const struct vmx_capabilities *caps;
    struct cpuid_result leaf1;
    uint64_t feature_control;
    uint64_t ept_capabilities;

    KTEST_ASSERT(vmx_init());
    caps = vmx_get_capabilities();
    leaf1 = cpu_cpuid(1, 0);
    feature_control = cpu_read_msr(MSR_IA32_FEATURE_CONTROL);
    ept_capabilities = cpu_read_msr(MSR_IA32_VMX_EPT_VPID_CAP);

    if ((leaf1.ecx & (1u << 5)) == 0) {
        KTEST_ASSERT(!caps->supported);
        KTEST_ASSERT(!vmx_available());
        return;
    }
    KTEST_ASSERT(caps->locked);
    KTEST_ASSERT((feature_control & VMX_FEATURE_CONTROL_LOCKED) != 0);
    KTEST_ASSERT(caps->vmxon_outside_smx);
    KTEST_ASSERT((feature_control & VMX_FEATURE_CONTROL_VMXON) != 0);
    KTEST_ASSERT(caps->vmcs_revision != 0);
    KTEST_ASSERT(caps->ept_page_walk_4 ==
                 ((ept_capabilities & VMX_EPT_CAP_PAGE_WALK_4) != 0));
    KTEST_ASSERT(caps->ept_wb ==
                 ((ept_capabilities & VMX_EPT_CAP_WB) != 0));
    KTEST_ASSERT(caps->ept_capabilities == (uint32_t)ept_capabilities);
    KTEST_ASSERT(caps->hlt_exiting);
    KTEST_ASSERT(caps->unrestricted_guest);
    KTEST_ASSERT(vmx_available() == caps->supported);
    KTEST_ASSERT(!vmx_enabled());
}

void m18_test_vmx_enable(void)
{
    const struct vmx_capabilities *caps = vmx_get_capabilities();
    uint64_t cr4_before = cpu_read_cr4();

    if (!caps->supported) {
        KTEST_ASSERT(vmx_enable() == -UAPI_ENODEV);
        KTEST_ASSERT(!vmx_enabled());
        KTEST_ASSERT(cpu_read_cr4() == cr4_before);
        return;
    }
    KTEST_ASSERT(vmx_enable() == 0);
    KTEST_ASSERT(vmx_enabled());
    KTEST_ASSERT((cpu_read_cr4() & CR4_VMXE) != 0);
    KTEST_ASSERT(vmx_enable() == 0);
    KTEST_ASSERT(vmx_get_stats()->vmxon_count >= 1);
    vmx_disable();
    KTEST_ASSERT(!vmx_enabled());
    KTEST_ASSERT(vmx_get_stats()->vmxoff_count >= 1);
    if ((cr4_before & CR4_VMXE) == 0) {
        KTEST_ASSERT((cpu_read_cr4() & CR4_VMXE) == 0);
    }
}

void m18_test_vmx_guest_hlt(void)
{
    struct vmx_guest_result result;
    const struct vmx_stats *stats;
    long status;

    if (!vmx_available()) {
        KTEST_ASSERT(vmx_run_guest(VMX_GUEST_HLT, &result) == -UAPI_ENODEV);
        KTEST_ASSERT(!vmx_enabled());
        return;
    }

    stats = vmx_get_stats();
    status = vmx_run_guest(VMX_GUEST_HLT, &result);
    KTEST_ASSERT(status == 0);
    KTEST_ASSERT(result.completed);
    KTEST_ASSERT(result.exit_reason == VMX_EXIT_REASON_HLT);
    KTEST_ASSERT(result.instruction_error == 0);
    KTEST_ASSERT(result.marker ==
                 (((uint64_t)1 << 32) | VMX_GUEST_MARKER));
    KTEST_ASSERT(stats->hlt_exits >= 1);
    KTEST_ASSERT(stats->launches >= 1);
    KTEST_ASSERT(stats->exits >= 1);
    KTEST_ASSERT(!vmx_enabled());
}

void m18_test_vmx_guest_ept(void)
{
    struct vmx_guest_result result;
    const struct vmx_stats *stats;

    if (!vmx_available()) {
        KTEST_ASSERT(vmx_run_guest(VMX_GUEST_EPT, &result) == -UAPI_ENODEV);
        return;
    }

    stats = vmx_get_stats();
    KTEST_ASSERT(vmx_run_guest(VMX_GUEST_EPT, &result) == 0);
    KTEST_ASSERT(result.completed);
    KTEST_ASSERT(result.exit_reason == VMX_EXIT_REASON_EPT_VIOLATION);
    KTEST_ASSERT(result.instruction_error == 0);
    KTEST_ASSERT(result.marker ==
                 (((uint64_t)2 << 32) | VMX_GUEST_MARKER));
    KTEST_ASSERT((result.exit_qualification & 0x1ull) != 0);
    KTEST_ASSERT((result.exit_qualification & 0x4ull) == 0);
    KTEST_ASSERT(result.guest_physical == VMX_GUEST_UNMAPPED);
    KTEST_ASSERT(stats->ept_violations >= 1);
}

void m18_test_vmx_guest_vmcall(void)
{
    struct vmx_guest_result result;
    const struct vmx_stats *stats;

    if (!vmx_available()) {
        KTEST_ASSERT(vmx_run_guest(VMX_GUEST_VMCALL, &result) ==
                     -UAPI_ENODEV);
        return;
    }

    stats = vmx_get_stats();
    KTEST_ASSERT(vmx_run_guest(VMX_GUEST_VMCALL, &result) == 0);
    KTEST_ASSERT(result.completed);
    KTEST_ASSERT(result.exit_reason == VMX_EXIT_REASON_VMCALL);
    KTEST_ASSERT(result.instruction_error == 0);
    KTEST_ASSERT(result.marker ==
                 (((uint64_t)3 << 32) | VMX_GUEST_MARKER));
    KTEST_ASSERT(stats->vmcall_exits >= 1);
}

void m18_test_vmx_guest_errors(void)
{
    struct vmx_guest_result result;

    if (!vmx_available()) {
        KTEST_ASSERT(vmx_run_guest(VMX_GUEST_HLT, &result) == -UAPI_ENODEV);
        return;
    }
    memset(&result, 0, sizeof(result));
    KTEST_ASSERT(vmx_run_guest(VMX_GUEST_VMCALL + 1u, &result) ==
                 -UAPI_EINVAL);
    KTEST_ASSERT(vmx_run_guest(VMX_GUEST_HLT, NULL) == -UAPI_EINVAL);
    KTEST_ASSERT(result.completed == false);
    KTEST_ASSERT(!vmx_enabled());
}

void m18_test_vmx_guest_reclaim(void)
{
    struct vmx_guest_result result;
    struct pmm_stats before;
    struct pmm_stats after;

    if (!vmx_available()) {
        KTEST_ASSERT(vmx_run_guest(VMX_GUEST_HLT, &result) == -UAPI_ENODEV);
        return;
    }
    before = *pmm_get_stats();
    KTEST_ASSERT(vmx_run_guest(VMX_GUEST_HLT, &result) == 0);
    after = *pmm_get_stats();
    KTEST_ASSERT(after.free_frames == before.free_frames);
    KTEST_ASSERT(after.allocated_frames == before.allocated_frames);
    KTEST_ASSERT(!vmx_enabled());
}
