#ifndef KERNEL_VMX_H
#define KERNEL_VMX_H

#include <stdbool.h>
#include <stdint.h>

#define MSR_IA32_FEATURE_CONTROL     0x0000003Au
#define MSR_IA32_VMX_BASIC           0x00000480u
#define MSR_IA32_VMX_PINBASED_CTLS   0x00000481u
#define MSR_IA32_VMX_PROCBASED_CTLS  0x00000482u
#define MSR_IA32_VMX_EXIT_CTLS       0x00000483u
#define MSR_IA32_VMX_ENTRY_CTLS      0x00000484u
#define MSR_IA32_VMX_MISC            0x00000485u
#define MSR_IA32_VMX_CR0_FIXED0      0x00000486u
#define MSR_IA32_VMX_CR0_FIXED1      0x00000487u
#define MSR_IA32_VMX_CR4_FIXED0      0x00000488u
#define MSR_IA32_VMX_CR4_FIXED1      0x00000489u
#define MSR_IA32_VMX_PROCBASED_CTLS2 0x0000048Bu
#define MSR_IA32_VMX_EPT_VPID_CAP    0x0000048Cu

#define CR4_VMXE (1ull << 13)

#define VMX_FEATURE_CONTROL_LOCKED  (1ull << 0)
#define VMX_FEATURE_CONTROL_VMXON   (1ull << 2)

#define VMX_EPT_CAP_PAGE_WALK_4 (1ull << 6)
#define VMX_EPT_CAP_WB          (1ull << 14)

struct vmx_capabilities {
    bool supported;
    bool locked;
    bool vmxon_outside_smx;
    bool ept_supported;
    bool ept_page_walk_4;
    bool ept_wb;
    bool unrestricted_guest;
    bool hlt_exiting;
    bool load_efer_entry;
    bool load_efer_exit;
    uint32_t vmcs_revision;
    uint32_t ept_capabilities;
};

struct vmx_stats {
    bool enabled;
    uint64_t vmxon_count;
    uint64_t vmxoff_count;
    uint64_t launches;
    uint64_t exits;
    uint64_t hlt_exits;
    uint64_t ept_violations;
    uint64_t vmcall_exits;
    uint64_t failures;
};

#define VMX_GUEST_HLT     0u
#define VMX_GUEST_EPT     1u
#define VMX_GUEST_VMCALL  2u

#define VMX_EXIT_REASON_HLT          12u
#define VMX_EXIT_REASON_VMCALL       18u
#define VMX_EXIT_REASON_EPT_VIOLATION 48u

#define VMX_GUEST_PAGES       8u
#define VMX_GUEST_MARKER      0x4d31384du
#define VMX_GUEST_MARKER_OFF  0x110u
#define VMX_GUEST_VERSION_OFF 0x114u
#define VMX_GUEST_UNMAPPED    0x100000u

struct vmx_guest_result {
    uint32_t exit_reason;
    uint64_t exit_qualification;
    uint64_t guest_physical;
    uint64_t instruction_error;
    uint64_t marker;
    bool completed;
};

bool vmx_init(void);
void vmx_report(void);

const struct vmx_capabilities *vmx_get_capabilities(void);
const struct vmx_stats *vmx_get_stats(void);
bool vmx_available(void);
bool vmx_enabled(void);

long vmx_enable(void);
void vmx_disable(void);
long vmx_run_guest(uint32_t kind, struct vmx_guest_result *result);

#endif /* KERNEL_VMX_H */
