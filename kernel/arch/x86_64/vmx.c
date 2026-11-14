#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/cpu.h>
#include <kernel/gdt.h>
#include <kernel/io.h>
#include <kernel/log.h>
#include <kernel/paging.h>
#include <kernel/percpu.h>
#include <kernel/pmm.h>
#include <kernel/speculation.h>
#include <kernel/string.h>
#include <kernel/vmx.h>

#define VMX_REGION_SIZE 4096u
#define VMX_GUEST_PAGE_SIZE 4096u
#define VMX_TRACKED_REGIONS 16u

#define VMX_GPML4 2u
#define VMX_GPDPT 3u
#define VMX_GPD 4u
#define VMX_GPT 5u
#define VMX_GPML4_GPA 0x2000ull
#define VMX_GPDPT_GPA 0x3000ull
#define VMX_GPD_GPA 0x4000ull
#define VMX_GPT_GPA 0x5000ull

#define VMX_EPT_LEAF_FLAGS 0x37ull
#define VMX_EPTP_FLAGS (0x6ull | (3ull << 3))

#define VMCS_GUEST_ES_SELECTOR 0x0800u
#define VMCS_GUEST_CS_SELECTOR 0x0802u
#define VMCS_GUEST_SS_SELECTOR 0x0804u
#define VMCS_GUEST_DS_SELECTOR 0x0806u
#define VMCS_GUEST_FS_SELECTOR 0x0808u
#define VMCS_GUEST_GS_SELECTOR 0x080Au
#define VMCS_GUEST_LDTR_SELECTOR 0x080Cu
#define VMCS_GUEST_TR_SELECTOR 0x080Eu
#define VMCS_HOST_ES_SELECTOR 0x0C00u
#define VMCS_HOST_CS_SELECTOR 0x0C02u
#define VMCS_HOST_SS_SELECTOR 0x0C04u
#define VMCS_HOST_DS_SELECTOR 0x0C06u
#define VMCS_HOST_FS_SELECTOR 0x0C08u
#define VMCS_HOST_GS_SELECTOR 0x0C0Au
#define VMCS_HOST_TR_SELECTOR 0x0C0Cu
#define VMCS_TSC_OFFSET 0x2010u
#define VMCS_EPT_POINTER 0x201Au
#define VMCS_GUEST_PHYSICAL 0x2400u
#define VMCS_GUEST_LINK 0x2800u
#define VMCS_GUEST_DEBUGCTL 0x2802u
#define VMCS_GUEST_EFER 0x2806u
#define VMCS_HOST_EFER 0x2C02u
#define VMCS_PIN_BASED 0x4000u
#define VMCS_PROC_BASED 0x4002u
#define VMCS_EXCEPTION_BITMAP 0x4004u
#define VMCS_PF_ERROR_MASK 0x4006u
#define VMCS_PF_ERROR_MATCH 0x4008u
#define VMCS_CR3_TARGET_COUNT 0x400Au
#define VMCS_EXIT_CONTROLS 0x400Cu
#define VMCS_EXIT_MSR_STORE_COUNT 0x400Eu
#define VMCS_EXIT_MSR_LOAD_COUNT 0x4010u
#define VMCS_ENTRY_CONTROLS 0x4012u
#define VMCS_ENTRY_MSR_LOAD_COUNT 0x4014u
#define VMCS_ENTRY_INTR_INFO 0x4016u
#define VMCS_ENTRY_EXC_ERROR 0x4018u
#define VMCS_ENTRY_INSN_LEN 0x401Au
#define VMCS_TPR_THRESHOLD 0x401Cu
#define VMCS_PROC_BASED2 0x401Eu
#define VMCS_EXIT_REASON 0x4402u
#define VMCS_EXIT_QUALIFICATION 0x6400u
#define VMCS_GUEST_ES_LIMIT 0x4800u
#define VMCS_GUEST_CS_LIMIT 0x4802u
#define VMCS_GUEST_SS_LIMIT 0x4804u
#define VMCS_GUEST_DS_LIMIT 0x4806u
#define VMCS_GUEST_FS_LIMIT 0x4808u
#define VMCS_GUEST_GS_LIMIT 0x480Au
#define VMCS_GUEST_LDTR_LIMIT 0x480Cu
#define VMCS_GUEST_TR_LIMIT 0x480Eu
#define VMCS_GUEST_GDTR_LIMIT 0x4810u
#define VMCS_GUEST_IDTR_LIMIT 0x4812u
#define VMCS_GUEST_ES_AR 0x4814u
#define VMCS_GUEST_CS_AR 0x4816u
#define VMCS_GUEST_SS_AR 0x4818u
#define VMCS_GUEST_DS_AR 0x481Au
#define VMCS_GUEST_FS_AR 0x481Cu
#define VMCS_GUEST_GS_AR 0x481Eu
#define VMCS_GUEST_LDTR_AR 0x4820u
#define VMCS_GUEST_TR_AR 0x4822u
#define VMCS_GUEST_INTERRUPTIBILITY 0x4824u
#define VMCS_GUEST_ACTIVITY 0x4826u
#define VMCS_GUEST_SMBASE 0x4828u
#define VMCS_CR0_MASK 0x6000u
#define VMCS_CR4_MASK 0x6002u
#define VMCS_CR0_SHADOW 0x6004u
#define VMCS_CR4_SHADOW 0x6006u
#define VMCS_GUEST_CR0 0x6800u
#define VMCS_GUEST_CR3 0x6802u
#define VMCS_GUEST_CR4 0x6804u
#define VMCS_GUEST_ES_BASE 0x6806u
#define VMCS_GUEST_CS_BASE 0x6808u
#define VMCS_GUEST_SS_BASE 0x680Au
#define VMCS_GUEST_DS_BASE 0x680Cu
#define VMCS_GUEST_FS_BASE 0x680Eu
#define VMCS_GUEST_GS_BASE 0x6810u
#define VMCS_GUEST_LDTR_BASE 0x6812u
#define VMCS_GUEST_TR_BASE 0x6814u
#define VMCS_GUEST_GDTR_BASE 0x6816u
#define VMCS_GUEST_IDTR_BASE 0x6818u
#define VMCS_GUEST_DR7 0x681Au
#define VMCS_GUEST_RSP 0x681Cu
#define VMCS_GUEST_RIP 0x681Eu
#define VMCS_GUEST_RFLAGS 0x6820u
#define VMCS_GUEST_SYSENTER_ESP 0x6824u
#define VMCS_GUEST_SYSENTER_EIP 0x6826u
#define VMCS_GUEST_PENDING_DBG 0x6822u
#define VMCS_HOST_CR0 0x6C00u
#define VMCS_HOST_CR3 0x6C02u
#define VMCS_HOST_CR4 0x6C04u
#define VMCS_HOST_FS_BASE 0x6C06u
#define VMCS_HOST_GS_BASE 0x6C08u
#define VMCS_HOST_TR_BASE 0x6C0Au
#define VMCS_HOST_GDTR_BASE 0x6C0Cu
#define VMCS_HOST_IDTR_BASE 0x6C0Eu
#define VMCS_HOST_SYSENTER_ESP 0x6C10u
#define VMCS_HOST_SYSENTER_EIP 0x6C12u
#define VMCS_HOST_RSP 0x6C14u
#define VMCS_HOST_RIP 0x6C16u
#define VMCS_HOST_SYSENTER_CS 0x4C00u

#define VMCS_PROC_HLT_EXITING (1ull << 7)
#define VMCS_PROC_SECONDARY (1ull << 31)
#define VMCS_PROC2_ENABLE_EPT (1ull << 1)
#define VMCS_PROC2_UNRESTRICTED (1ull << 7)
#define VMCS_EXIT_HOST_ADDRESS_SPACE (1ull << 9)
#define VMCS_EXIT_LOAD_EFER (1ull << 21)
#define VMCS_ENTRY_IA32E_GUEST (1ull << 9)
#define VMCS_ENTRY_LOAD_EFER (1ull << 15)

#define MSR_IA32_FS_BASE 0xC0000100u
#define MSR_IA32_SYSENTER_CS 0x00000174u
#define MSR_IA32_SYSENTER_ESP 0x00000175u
#define MSR_IA32_SYSENTER_EIP 0x00000176u

#define VMX_GUEST_CS_ACCESS 0x209Bull
#define VMX_GUEST_DATA_ACCESS 0xC093ull
#define VMX_GUEST_LDTR_ACCESS 0x10000ull
#define VMX_GUEST_TR_ACCESS 0x8Bull

struct vmx_launch_context {
    uint64_t exit_reason;
    uint64_t exit_qualification;
    uint64_t guest_physical;
    uint64_t instruction_error;
    uint64_t rflags;
};

struct vmx_descriptor_pointer {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

extern long vmx_launch(struct vmx_launch_context *context);
extern const uint8_t vmx_guest_hlt_start[];
extern const uint8_t vmx_guest_hlt_end[];
extern const uint8_t vmx_guest_ept_start[];
extern const uint8_t vmx_guest_ept_end[];
extern const uint8_t vmx_guest_vmcall_start[];
extern const uint8_t vmx_guest_vmcall_end[];

static struct vmx_capabilities capabilities;
static struct vmx_stats statistics;
static uint64_t vmxon_physical;
static uint64_t vmx_cr0_fixed0;
static uint64_t vmx_cr0_fixed1;
static uint64_t vmx_cr4_fixed0;
static uint64_t vmx_cr4_fixed1;
static uint64_t saved_cr0;
static uint64_t saved_cr4;
static uint64_t tracked_regions[VMX_TRACKED_REGIONS];
static size_t tracked_count;
static bool boot_cr_saved;
static bool initialized;
static bool run_busy;

static bool vmxon_instruction(uint64_t region)
{
    uint8_t failed;

    __asm__ volatile("vmxon %1; setc %0"
                     : "=r"(failed)
                     : "m"(region)
                     : "cc", "memory");
    return failed == 0;
}

static bool vmxoff_instruction(void)
{
    uint8_t failed;

    __asm__ volatile("vmxoff; setc %0" : "=r"(failed) : : "cc", "memory");
    return failed == 0;
}

static void vmx_capabilities_reset(struct vmx_capabilities *caps)
{
    memset(caps, 0, sizeof(*caps));
}

bool vmx_init(void)
{
    struct cpuid_result leaf1;
    uint64_t feature_control;
    uint64_t basic;
    uint64_t primary;
    uint64_t secondary;
    uint64_t ept_capabilities;
    uint64_t entry_controls;
    uint64_t exit_controls;
    uint64_t allowed;

    if (initialized) {
        return true;
    }
    vmx_capabilities_reset(&capabilities);
    memset(&statistics, 0, sizeof(statistics));
    vmxon_physical = 0;

    leaf1 = cpu_cpuid(1, 0);
    if ((leaf1.ecx & (1u << 5)) == 0) {
        initialized = true;
        return true;
    }

    feature_control = cpu_read_msr(MSR_IA32_FEATURE_CONTROL);
    capabilities.locked =
        (feature_control & VMX_FEATURE_CONTROL_LOCKED) != 0;
    capabilities.vmxon_outside_smx =
        (feature_control & VMX_FEATURE_CONTROL_VMXON) != 0;
    if (!capabilities.locked) {
        feature_control |= VMX_FEATURE_CONTROL_LOCKED |
                           VMX_FEATURE_CONTROL_VMXON;
        cpu_write_msr(MSR_IA32_FEATURE_CONTROL, feature_control);
        feature_control = cpu_read_msr(MSR_IA32_FEATURE_CONTROL);
        capabilities.locked =
            (feature_control & VMX_FEATURE_CONTROL_LOCKED) != 0;
        capabilities.vmxon_outside_smx =
            (feature_control & VMX_FEATURE_CONTROL_VMXON) != 0;
    }

    basic = cpu_read_msr(MSR_IA32_VMX_BASIC);
    capabilities.vmcs_revision = (uint32_t)(basic & 0x7fffffffu);
    vmx_cr0_fixed0 = cpu_read_msr(MSR_IA32_VMX_CR0_FIXED0);
    vmx_cr0_fixed1 = cpu_read_msr(MSR_IA32_VMX_CR0_FIXED1);
    vmx_cr4_fixed0 = cpu_read_msr(MSR_IA32_VMX_CR4_FIXED0);
    vmx_cr4_fixed1 = cpu_read_msr(MSR_IA32_VMX_CR4_FIXED1);

    primary = cpu_read_msr(MSR_IA32_VMX_PROCBASED_CTLS);
    allowed = primary >> 32;
    capabilities.hlt_exiting = (allowed & (1ull << 7)) != 0;

    secondary = cpu_read_msr(MSR_IA32_VMX_PROCBASED_CTLS2);
    allowed = secondary >> 32;
    capabilities.ept_supported = (allowed & (1ull << 1)) != 0;
    capabilities.unrestricted_guest = (allowed & (1ull << 7)) != 0;

    ept_capabilities = cpu_read_msr(MSR_IA32_VMX_EPT_VPID_CAP);
    capabilities.ept_capabilities = (uint32_t)ept_capabilities;
    capabilities.ept_page_walk_4 =
        (ept_capabilities & VMX_EPT_CAP_PAGE_WALK_4) != 0;
    capabilities.ept_wb = (ept_capabilities & VMX_EPT_CAP_WB) != 0;

    entry_controls = cpu_read_msr(MSR_IA32_VMX_ENTRY_CTLS);
    allowed = entry_controls >> 32;
    capabilities.load_efer_entry = (allowed & (1ull << 15)) != 0;

    exit_controls = cpu_read_msr(MSR_IA32_VMX_EXIT_CTLS);
    allowed = exit_controls >> 32;
    capabilities.load_efer_exit = (allowed & (1ull << 21)) != 0;

    capabilities.supported =
        capabilities.locked && capabilities.vmxon_outside_smx &&
        capabilities.ept_supported && capabilities.ept_page_walk_4 &&
        capabilities.ept_wb && capabilities.unrestricted_guest &&
        capabilities.hlt_exiting && capabilities.load_efer_entry &&
        capabilities.load_efer_exit;
    initialized = true;
    return true;
}

void vmx_report(void)
{
    if (!initialized) {
        return;
    }
    if (capabilities.supported) {
        pr_info("vmx: supported revision=0x%x ept=1 unrestricted=1 hlt=1 efer=1/1 vmcs=%u",
                (unsigned int)capabilities.vmcs_revision,
                (unsigned int)VMX_REGION_SIZE);
        pr_info("vmx: cr0 fixed=0x%llx/0x%llx cr4 fixed=0x%llx/0x%llx",
                (unsigned long long)vmx_cr0_fixed0,
                (unsigned long long)vmx_cr0_fixed1,
                (unsigned long long)vmx_cr4_fixed0,
                (unsigned long long)vmx_cr4_fixed1);
    } else {
        pr_info("vmx: unsupported cpuid=%u locked=%u vmxon=%u ept=%u/4=%u/wb=%u unrestricted=%u hlt=%u efer=%u/%u",
                (unsigned int)((cpu_cpuid(1, 0).ecx >> 5) & 1u),
                (unsigned int)capabilities.locked,
                (unsigned int)capabilities.vmxon_outside_smx,
                (unsigned int)capabilities.ept_supported,
                (unsigned int)capabilities.ept_page_walk_4,
                (unsigned int)capabilities.ept_wb,
                (unsigned int)capabilities.unrestricted_guest,
                (unsigned int)capabilities.hlt_exiting,
                (unsigned int)capabilities.load_efer_entry,
                (unsigned int)capabilities.load_efer_exit);
    }
}

const struct vmx_capabilities *vmx_get_capabilities(void)
{
    return &capabilities;
}

const struct vmx_stats *vmx_get_stats(void)
{
    return &statistics;
}

bool vmx_available(void)
{
    return initialized && capabilities.supported;
}

bool vmx_enabled(void)
{
    return statistics.enabled;
}

long vmx_enable(void)
{
    uint64_t cr0;
    uint64_t cr4;
    uint64_t frame;
    uint32_t *region;

    if (!initialized && !vmx_init()) {
        return -UAPI_EIO;
    }
    if (!capabilities.supported) {
        return -UAPI_ENODEV;
    }
    if (statistics.enabled) {
        return 0;
    }
    cr0 = cpu_read_cr0();
    cr4 = cpu_read_cr4();
    saved_cr0 = cr0;
    saved_cr4 = cr4;
    boot_cr_saved = true;
    cr0 = (cr0 | vmx_cr0_fixed0) & vmx_cr0_fixed1;
    cr4 = (cr4 | vmx_cr4_fixed0) & vmx_cr4_fixed1;
    cr4 |= CR4_VMXE;
    if (cr0 != cpu_read_cr0()) {
        cpu_write_cr0(cr0);
    }
    if (cr4 != cpu_read_cr4()) {
        cpu_write_cr4(cr4);
    }
    frame = pmm_alloc_frame();
    if (frame == 0) {
        cpu_write_cr4(saved_cr4);
        cpu_write_cr0(saved_cr0);
        boot_cr_saved = false;
        return -UAPI_ENOMEM;
    }
    region = paging_phys_to_virt(frame);
    memset(region, 0, VMX_REGION_SIZE);
    region[0] = capabilities.vmcs_revision;
    if (!vmxon_instruction(frame)) {
        pmm_free_frame(frame);
        cpu_write_cr4(saved_cr4);
        cpu_write_cr0(saved_cr0);
        boot_cr_saved = false;
        statistics.failures++;
        return -UAPI_EIO;
    }
    vmxon_physical = frame;
    statistics.enabled = true;
    statistics.vmxon_count++;
    return 0;
}

void vmx_disable(void)
{
    if (!statistics.enabled) {
        return;
    }
    if (!vmxoff_instruction()) {
        statistics.failures++;
        return;
    }
    statistics.enabled = false;
    statistics.vmxoff_count++;
    if (vmxon_physical != 0) {
        pmm_free_frame(vmxon_physical);
        vmxon_physical = 0;
    }
    if (boot_cr_saved) {
        cpu_write_cr4(saved_cr4);
        cpu_write_cr0(saved_cr0);
        boot_cr_saved = false;
    }
}

static bool vmclear_instruction(uint64_t region)
{
    uint8_t failed;

    __asm__ volatile("vmclear %1; setc %0"
                     : "=r"(failed)
                     : "m"(region)
                     : "cc", "memory");
    return failed == 0;
}

static bool vmptrld_instruction(uint64_t region)
{
    uint8_t failed;

    __asm__ volatile("vmptrld %1; setc %0"
                     : "=r"(failed)
                     : "m"(region)
                     : "cc", "memory");
    return failed == 0;
}

static bool vmwrite_field(uint64_t field, uint64_t value)
{
    uint8_t failed;

    __asm__ volatile("vmwrite %2, %1; setc %0"
                     : "=r"(failed)
                     : "r"(field), "r"(value)
                     : "cc", "memory");
    return failed == 0;
}

static bool vmx_control(uint32_t msr, uint64_t desired, uint64_t *result)
{
    uint64_t allowed = cpu_read_msr(msr);
    uint64_t value;

    value = (desired | (allowed & 0xffffffffu)) & (allowed >> 32);
    if ((value & desired) != desired) {
        return false;
    }
    *result = value;
    return true;
}

static uint64_t vmx_track_frame(void)
{
    uint64_t frame;

    if (tracked_count >= VMX_TRACKED_REGIONS) {
        return 0;
    }
    frame = pmm_alloc_frame();
    if (frame == 0) {
        return 0;
    }
    tracked_regions[tracked_count++] = frame;
    memset(paging_phys_to_virt(frame), 0, VMX_GUEST_PAGE_SIZE);
    return frame;
}

static void vmx_release_frames(void)
{
    while (tracked_count > 0) {
        tracked_count--;
        pmm_free_frame(tracked_regions[tracked_count]);
        tracked_regions[tracked_count] = 0;
    }
}

static void vmx_build_ept(uint64_t pml4, uint64_t pdpt, uint64_t pd,
                          uint64_t pt, const uint64_t *guest)
{
    uint64_t *pml4_table = paging_phys_to_virt(pml4);
    uint64_t *pdpt_table = paging_phys_to_virt(pdpt);
    uint64_t *pd_table = paging_phys_to_virt(pd);
    uint64_t *pt_table = paging_phys_to_virt(pt);

    pml4_table[0] = pdpt | 0x7ull;
    pdpt_table[0] = pd | 0x7ull;
    pd_table[0] = pt | 0x7ull;
    for (uint32_t index = 0; index < VMX_GUEST_PAGES; index++) {
        pt_table[index] = guest[index] | VMX_EPT_LEAF_FLAGS;
    }
}

static void vmx_build_guest_tables(const uint64_t *guest)
{
    uint64_t *pml4 = paging_phys_to_virt(guest[VMX_GPML4]);
    uint64_t *pdpt = paging_phys_to_virt(guest[VMX_GPDPT]);
    uint64_t *pd = paging_phys_to_virt(guest[VMX_GPD]);
    uint64_t *pt = paging_phys_to_virt(guest[VMX_GPT]);

    pml4[0] = VMX_GPDPT_GPA | 0x3ull;
    pdpt[0] = VMX_GPD_GPA | 0x3ull;
    pd[0] = VMX_GPT_GPA | 0x3ull;
    pt[0] = 0x0000ull | 0x3ull;
    pt[1] = 0x1000ull | 0x3ull;
    /*
     * The isolation guest reads linear 0x100000. Guest paging maps it to the
     * same guest physical address; the EPT deliberately does not.
     */
    pt[VMX_GUEST_UNMAPPED >> 12] = (uint64_t)VMX_GUEST_UNMAPPED | 0x3ull;
}

#define VMX_WRITE(field, value)                                              \
    do {                                                                     \
        if (!vmwrite_field((field), (uint64_t)(value))) {                    \
            pr_error("vmx: vmwrite field 0x%llx failed",                     \
                     (unsigned long long)(field));                            \
            return false;                                                    \
        }                                                                    \
    } while (0)

static bool vmx_write_controls(void)
{
    uint64_t pin;
    uint64_t proc;
    uint64_t proc2;
    uint64_t exit_controls;
    uint64_t entry_controls;

    if (!vmx_control(MSR_IA32_VMX_PINBASED_CTLS, 0, &pin) ||
        !vmx_control(MSR_IA32_VMX_PROCBASED_CTLS,
                     VMCS_PROC_HLT_EXITING | VMCS_PROC_SECONDARY, &proc) ||
        !vmx_control(MSR_IA32_VMX_PROCBASED_CTLS2,
                     VMCS_PROC2_ENABLE_EPT | VMCS_PROC2_UNRESTRICTED,
                     &proc2) ||
        !vmx_control(MSR_IA32_VMX_EXIT_CTLS,
                     VMCS_EXIT_HOST_ADDRESS_SPACE | VMCS_EXIT_LOAD_EFER,
                     &exit_controls) ||
        !vmx_control(MSR_IA32_VMX_ENTRY_CTLS,
                     VMCS_ENTRY_IA32E_GUEST | VMCS_ENTRY_LOAD_EFER,
                     &entry_controls)) {
        return false;
    }
    VMX_WRITE(VMCS_PIN_BASED, pin);
    VMX_WRITE(VMCS_PROC_BASED, proc);
    VMX_WRITE(VMCS_PROC_BASED2, proc2);
    VMX_WRITE(VMCS_EXIT_CONTROLS, exit_controls);
    VMX_WRITE(VMCS_ENTRY_CONTROLS, entry_controls);
    VMX_WRITE(VMCS_EXCEPTION_BITMAP, 0);
    VMX_WRITE(VMCS_PF_ERROR_MASK, 0);
    VMX_WRITE(VMCS_PF_ERROR_MATCH, 0);
    VMX_WRITE(VMCS_CR3_TARGET_COUNT, 0);
    VMX_WRITE(VMCS_EXIT_MSR_STORE_COUNT, 0);
    VMX_WRITE(VMCS_EXIT_MSR_LOAD_COUNT, 0);
    VMX_WRITE(VMCS_ENTRY_MSR_LOAD_COUNT, 0);
    VMX_WRITE(VMCS_ENTRY_INTR_INFO, 0);
    VMX_WRITE(VMCS_ENTRY_EXC_ERROR, 0);
    VMX_WRITE(VMCS_ENTRY_INSN_LEN, 0);
    VMX_WRITE(VMCS_TPR_THRESHOLD, 0);
    VMX_WRITE(VMCS_TSC_OFFSET, 0);
    return true;
}

static bool vmx_write_guest_state(void)
{
    uint64_t cr0;
    uint64_t cr4;

    cr0 = (0x80000011ull | vmx_cr0_fixed0) & vmx_cr0_fixed1;
    cr4 = (0x20ull | vmx_cr4_fixed0) & vmx_cr4_fixed1;

    VMX_WRITE(VMCS_GUEST_ES_SELECTOR, 0x10);
    VMX_WRITE(VMCS_GUEST_CS_SELECTOR, 0x08);
    VMX_WRITE(VMCS_GUEST_SS_SELECTOR, 0x10);
    VMX_WRITE(VMCS_GUEST_DS_SELECTOR, 0x10);
    VMX_WRITE(VMCS_GUEST_FS_SELECTOR, 0x10);
    VMX_WRITE(VMCS_GUEST_GS_SELECTOR, 0x10);
    VMX_WRITE(VMCS_GUEST_LDTR_SELECTOR, 0);
    VMX_WRITE(VMCS_GUEST_TR_SELECTOR, 0x18);

    VMX_WRITE(VMCS_GUEST_ES_LIMIT, 0xFFFFF);
    VMX_WRITE(VMCS_GUEST_CS_LIMIT, 0xFFFFF);
    VMX_WRITE(VMCS_GUEST_SS_LIMIT, 0xFFFFF);
    VMX_WRITE(VMCS_GUEST_DS_LIMIT, 0xFFFFF);
    VMX_WRITE(VMCS_GUEST_FS_LIMIT, 0xFFFFF);
    VMX_WRITE(VMCS_GUEST_GS_LIMIT, 0xFFFFF);
    VMX_WRITE(VMCS_GUEST_LDTR_LIMIT, 0xFFFF);
    VMX_WRITE(VMCS_GUEST_TR_LIMIT, 0xFFFFF);
    VMX_WRITE(VMCS_GUEST_GDTR_LIMIT, 0xFFFF);
    VMX_WRITE(VMCS_GUEST_IDTR_LIMIT, 0xFFFF);

    VMX_WRITE(VMCS_GUEST_ES_AR, VMX_GUEST_DATA_ACCESS);
    VMX_WRITE(VMCS_GUEST_CS_AR, VMX_GUEST_CS_ACCESS);
    VMX_WRITE(VMCS_GUEST_SS_AR, VMX_GUEST_DATA_ACCESS);
    VMX_WRITE(VMCS_GUEST_DS_AR, VMX_GUEST_DATA_ACCESS);
    VMX_WRITE(VMCS_GUEST_FS_AR, VMX_GUEST_DATA_ACCESS);
    VMX_WRITE(VMCS_GUEST_GS_AR, VMX_GUEST_DATA_ACCESS);
    VMX_WRITE(VMCS_GUEST_LDTR_AR, VMX_GUEST_LDTR_ACCESS);
    VMX_WRITE(VMCS_GUEST_TR_AR, VMX_GUEST_TR_ACCESS);

    VMX_WRITE(VMCS_GUEST_ES_BASE, 0);
    VMX_WRITE(VMCS_GUEST_CS_BASE, 0);
    VMX_WRITE(VMCS_GUEST_SS_BASE, 0);
    VMX_WRITE(VMCS_GUEST_DS_BASE, 0);
    VMX_WRITE(VMCS_GUEST_FS_BASE, 0);
    VMX_WRITE(VMCS_GUEST_GS_BASE, 0);
    VMX_WRITE(VMCS_GUEST_LDTR_BASE, 0);
    VMX_WRITE(VMCS_GUEST_TR_BASE, 0);
    VMX_WRITE(VMCS_GUEST_GDTR_BASE, 0);
    VMX_WRITE(VMCS_GUEST_IDTR_BASE, 0);

    VMX_WRITE(VMCS_GUEST_CR0, cr0);
    VMX_WRITE(VMCS_GUEST_CR3, VMX_GPML4_GPA);
    VMX_WRITE(VMCS_GUEST_CR4, cr4);
    VMX_WRITE(VMCS_CR0_MASK, 0);
    VMX_WRITE(VMCS_CR4_MASK, 0);
    VMX_WRITE(VMCS_CR0_SHADOW, cr0);
    VMX_WRITE(VMCS_CR4_SHADOW, cr4);

    VMX_WRITE(VMCS_GUEST_DR7, 0x400);
    VMX_WRITE(VMCS_GUEST_RSP, 0x1FF0);
    VMX_WRITE(VMCS_GUEST_RIP, 0);
    VMX_WRITE(VMCS_GUEST_RFLAGS, 0x2);
    VMX_WRITE(VMCS_GUEST_SYSENTER_ESP, 0);
    VMX_WRITE(VMCS_GUEST_SYSENTER_EIP, 0);
    VMX_WRITE(VMCS_GUEST_PENDING_DBG, 0);
    VMX_WRITE(VMCS_GUEST_DEBUGCTL, 0);
    /*
     * IA-32e mode requires EFER.LMA to match the entry control and, with
     * CR0.PG set, EFER.LME must match as well. Both bits are required.
     */
    VMX_WRITE(VMCS_GUEST_EFER, 0x500ull);
    VMX_WRITE(VMCS_GUEST_LINK, 0xFFFFFFFFFFFFFFFFull);
    VMX_WRITE(VMCS_GUEST_INTERRUPTIBILITY, 0);
    VMX_WRITE(VMCS_GUEST_ACTIVITY, 0);
    VMX_WRITE(VMCS_GUEST_SMBASE, 0);
    return true;
}

static bool vmx_write_host_state(void)
{
    struct gdt_pointer gdtr;
    struct vmx_descriptor_pointer idtr;
    uint16_t cs;
    uint16_t ss;
    uint16_t tr;

    gdt_read_pointer(&gdtr);
    __asm__ volatile("sidt %0" : "=m"(idtr));
    __asm__ volatile("mov %%cs, %0" : "=r"(cs));
    __asm__ volatile("mov %%ss, %0" : "=r"(ss));
    tr = gdt_read_task_register();

    /*
     * A syscall entry can leave the user data selector (RPL 3) in DS/ES.
     * VM entry requires every host selector to be zero or to have RPL 0,
     * and only CS/SS/TR matter to the restored kernel state in long mode.
     * The segment bases are loaded from their separate VMCS fields, so
     * publish the kernel data selector for ES/DS and clear FS/GS.
     */
    VMX_WRITE(VMCS_HOST_ES_SELECTOR, GDT_KERNEL_DATA_SELECTOR);
    VMX_WRITE(VMCS_HOST_CS_SELECTOR, cs);
    VMX_WRITE(VMCS_HOST_SS_SELECTOR, ss);
    VMX_WRITE(VMCS_HOST_DS_SELECTOR, GDT_KERNEL_DATA_SELECTOR);
    VMX_WRITE(VMCS_HOST_FS_SELECTOR, 0);
    VMX_WRITE(VMCS_HOST_GS_SELECTOR, 0);
    VMX_WRITE(VMCS_HOST_TR_SELECTOR, tr);

    VMX_WRITE(VMCS_HOST_CR0, cpu_read_cr0());
    VMX_WRITE(VMCS_HOST_CR3, cpu_read_cr3());
    VMX_WRITE(VMCS_HOST_CR4, cpu_read_cr4());
    VMX_WRITE(VMCS_HOST_FS_BASE, cpu_read_msr(MSR_IA32_FS_BASE));
    VMX_WRITE(VMCS_HOST_GS_BASE, cpu_read_msr(MSR_IA32_GS_BASE));
    VMX_WRITE(VMCS_HOST_TR_BASE, (uint64_t)(uintptr_t)gdt_get_tss());
    VMX_WRITE(VMCS_HOST_GDTR_BASE, gdtr.base);
    VMX_WRITE(VMCS_HOST_IDTR_BASE, idtr.base);
    VMX_WRITE(VMCS_HOST_SYSENTER_CS, cpu_read_msr(MSR_IA32_SYSENTER_CS));
    VMX_WRITE(VMCS_HOST_SYSENTER_ESP, cpu_read_msr(MSR_IA32_SYSENTER_ESP));
    VMX_WRITE(VMCS_HOST_SYSENTER_EIP, cpu_read_msr(MSR_IA32_SYSENTER_EIP));
    VMX_WRITE(VMCS_HOST_EFER, cpu_read_msr(MSR_EFER));
    return true;
}

static bool vmx_setup_vmcs(uint32_t kind, const uint64_t *guest)
{
    uint64_t ept_pml4 = tracked_regions[1];
    uint64_t ept_pdpt = tracked_regions[2];
    uint64_t ept_pd = tracked_regions[3];
    uint64_t ept_pt = tracked_regions[4];
    uint64_t guest_cr0;
    uint64_t guest_cr4;
    const uint8_t *start;
    const uint8_t *end;

    switch (kind) {
    case VMX_GUEST_HLT:
        start = vmx_guest_hlt_start;
        end = vmx_guest_hlt_end;
        break;
    case VMX_GUEST_EPT:
        start = vmx_guest_ept_start;
        end = vmx_guest_ept_end;
        break;
    case VMX_GUEST_VMCALL:
        start = vmx_guest_vmcall_start;
        end = vmx_guest_vmcall_end;
        break;
    default:
        return false;
    }
    if ((size_t)(end - start) >= VMX_GUEST_PAGE_SIZE) {
        return false;
    }
    memcpy(paging_phys_to_virt(guest[0]), start, (size_t)(end - start));
    vmx_build_guest_tables(guest);
    vmx_build_ept(ept_pml4, ept_pdpt, ept_pd, ept_pt, guest);
    ((uint32_t *)paging_phys_to_virt(tracked_regions[0]))[0] =
        capabilities.vmcs_revision;

    if (!vmclear_instruction(tracked_regions[0]) ||
        !vmptrld_instruction(tracked_regions[0])) {
        pr_error("vmx: vmclear/vmptrld failed");
        return false;
    }
    if (!vmx_write_controls() || !vmx_write_guest_state() ||
        !vmx_write_host_state()) {
        return false;
    }
    guest_cr0 = (0x80000011ull | vmx_cr0_fixed0) & vmx_cr0_fixed1;
    guest_cr4 = (0x20ull | vmx_cr4_fixed0) & vmx_cr4_fixed1;
    VMX_WRITE(VMCS_CR0_SHADOW, guest_cr0);
    VMX_WRITE(VMCS_CR4_SHADOW, guest_cr4);
    VMX_WRITE(VMCS_EPT_POINTER, ept_pml4 | VMX_EPTP_FLAGS);
    return true;
}

long vmx_run_guest(uint32_t kind, struct vmx_guest_result *result)
{
    struct vmx_launch_context context;
    const uint64_t *guest;
    uint64_t rflags_before;
    bool was_enabled;
    long status;
    long launch_failed;
    uint32_t marker;
    uint32_t version;

    if (!initialized) {
        vmx_init();
    }
    if (!capabilities.supported) {
        return -UAPI_ENODEV;
    }
    if (result == NULL || kind > VMX_GUEST_VMCALL) {
        return -UAPI_EINVAL;
    }
    if (run_busy) {
        return -UAPI_EBUSY;
    }
    run_busy = true;
    memset(result, 0, sizeof(*result));
    memset(&context, 0, sizeof(context));

    was_enabled = statistics.enabled;
    status = vmx_enable();
    if (status != 0) {
        statistics.failures++;
        run_busy = false;
        return status;
    }
    for (uint32_t index = 0; index < 13u; index++) {
        if (vmx_track_frame() == 0) {
            statistics.failures++;
            status = -UAPI_ENOMEM;
            goto cleanup;
        }
    }
    guest = tracked_regions + 5;
    if (!vmx_setup_vmcs(kind, guest)) {
        statistics.failures++;
        status = -UAPI_EIO;
        goto cleanup;
    }

    /*
     * Keep the VM-entry/exit traversal free of external interrupts and
     * restore the caller's interrupt state afterwards.
     */
    rflags_before = cpu_read_rflags();
    interrupts_disable();
    speculation_l1tf_vm_entry();
    (void)vmx_launch(&context);
    if ((rflags_before & 0x200ull) != 0) {
        interrupts_enable();
    }
    /*
     * A successful VM entry either runs the guest and returns through a VM
     * exit (exit reason populated) or is visible as an immediate invalid
     * state VM exit. A VM-instruction failure leaves the exit reason clear
     * and reports either a VM-instruction error (VMfailValid) or CF
     * (VMfailInvalid). Neither condition can be tested from C: the flags
     * sampled by the trampoline are the only reliable source for the latter.
     */
    launch_failed = context.exit_reason == 0 &&
                    (context.instruction_error != 0 ||
                     (context.rflags & 0x1ull) != 0);
    if (launch_failed != 0) {
        result->exit_reason = 0;
        result->instruction_error = context.instruction_error;
        statistics.failures++;
        status = -UAPI_EIO;
        goto cleanup;
    }

    result->exit_reason = (uint32_t)context.exit_reason;
    result->exit_qualification = context.exit_qualification;
    result->guest_physical = context.guest_physical;
    /* VM_INSTRUCTION_ERROR is only defined after a VMfailValid. */
    memcpy(&marker,
           (uint8_t *)paging_phys_to_virt(guest[0]) + VMX_GUEST_MARKER_OFF,
           sizeof(marker));
    memcpy(&version,
           (uint8_t *)paging_phys_to_virt(guest[0]) + VMX_GUEST_VERSION_OFF,
           sizeof(version));
    result->marker = (uint64_t)marker | ((uint64_t)version << 32);
    result->completed = true;
    statistics.launches++;
    statistics.exits++;
    switch (result->exit_reason) {
    case VMX_EXIT_REASON_HLT:
        statistics.hlt_exits++;
        break;
    case VMX_EXIT_REASON_VMCALL:
        statistics.vmcall_exits++;
        break;
    case VMX_EXIT_REASON_EPT_VIOLATION:
        statistics.ept_violations++;
        break;
    default:
        break;
    }
    status = 0;

cleanup:
    if (!was_enabled) {
        vmx_disable();
    }
    vmx_release_frames();
    run_busy = false;
    return status;
}
