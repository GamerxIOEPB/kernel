#include <stdbool.h>
#include <stdint.h>

#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/log.h>
#include <kernel/panic.h>
#include <kernel/speculation.h>
#include <kernel/string.h>

static struct cpu_info detected_cpu;
static struct cpu_controls active_controls;

struct cpuid_result cpu_cpuid(uint32_t leaf, uint32_t subleaf)
{
    struct cpuid_result result;

    __asm__ volatile("cpuid"
                     : "=a"(result.eax), "=b"(result.ebx),
                       "=c"(result.ecx), "=d"(result.edx)
                     : "a"(leaf), "c"(subleaf));

    return result;
}

static void cpu_read_vendor(struct cpu_info *info)
{
    struct cpuid_result result = cpu_cpuid(0, 0);

    memcpy(&info->vendor[0], &result.ebx, 4);
    memcpy(&info->vendor[4], &result.edx, 4);
    memcpy(&info->vendor[8], &result.ecx, 4);
    info->vendor[12] = '\0';
}

static void cpu_read_brand(struct cpu_info *info)
{
    if (info->max_extended_leaf < 0x80000004u) {
        strlcpy(info->brand, "unknown", sizeof(info->brand));
        return;
    }

    for (uint32_t leaf = 0x80000002u; leaf <= 0x80000004u; leaf++) {
        struct cpuid_result result = cpu_cpuid(leaf, 0);
        uint32_t offset = (leaf - 0x80000002u) * 16u;

        memcpy(&info->brand[offset + 0], &result.eax, sizeof(result.eax));
        memcpy(&info->brand[offset + 4], &result.ebx, sizeof(result.ebx));
        memcpy(&info->brand[offset + 8], &result.ecx, sizeof(result.ecx));
        memcpy(&info->brand[offset + 12], &result.edx, sizeof(result.edx));
    }
    info->brand[48] = '\0';
}

void cpu_detect(void)
{
    memset(&detected_cpu, 0, sizeof(detected_cpu));
    memset(&active_controls, 0, sizeof(active_controls));

    struct cpuid_result basic = cpu_cpuid(0, 0);
    detected_cpu.max_basic_leaf = basic.eax;
    cpu_read_vendor(&detected_cpu);

    struct cpuid_result extended = cpu_cpuid(0x80000000u, 0);
    detected_cpu.max_extended_leaf = extended.eax;
    cpu_read_brand(&detected_cpu);

    if (detected_cpu.max_basic_leaf < 1) {
        kpanic("CPUID leaf 1 is unavailable");
    }

    struct cpuid_result leaf1 = cpu_cpuid(1, 0);
    uint32_t base_family = (leaf1.eax >> 8) & 0xFu;
    uint32_t base_model = (leaf1.eax >> 4) & 0xFu;

    detected_cpu.stepping = leaf1.eax & 0xFu;
    detected_cpu.family = base_family;
    if (base_family == 0xFu) {
        detected_cpu.family = base_family + ((leaf1.eax >> 20) & 0xFFu);
    }

    detected_cpu.model = base_model;
    if (base_family == 0x6u || base_family == 0xFu) {
        detected_cpu.model = base_model + (((leaf1.eax >> 16) & 0xFu) << 4);
    }

    detected_cpu.has_msr = (leaf1.edx & (1u << 5)) != 0;
    detected_cpu.has_tsc = (leaf1.edx & (1u << 4)) != 0;
    detected_cpu.has_hypervisor = (leaf1.ecx & (1u << 31)) != 0;
    detected_cpu.has_pse = (leaf1.edx & (1u << 3)) != 0;
    detected_cpu.has_pge = (leaf1.edx & (1u << 13)) != 0;
    detected_cpu.has_apic = (leaf1.edx & (1u << 9)) != 0;
    detected_cpu.has_pcid = (leaf1.ecx & (1u << 17)) != 0;
    detected_cpu.has_x2apic = (leaf1.ecx & (1u << 21)) != 0;
    detected_cpu.has_tsc_deadline = (leaf1.ecx & (1u << 24)) != 0;

    if (detected_cpu.max_basic_leaf >= 7) {
        struct cpuid_result leaf7 = cpu_cpuid(7, 0);

        detected_cpu.has_fsgsbase = (leaf7.ebx & (1u << 0)) != 0;
        detected_cpu.has_smep = (leaf7.ebx & (1u << 7)) != 0;
        detected_cpu.has_invpcid = (leaf7.ebx & (1u << 10)) != 0;
        detected_cpu.has_smap = (leaf7.ebx & (1u << 20)) != 0;
        detected_cpu.has_la57 = (leaf7.ecx & (1u << 16)) != 0;
        detected_cpu.has_cet_ss = (leaf7.ecx & (1u << 7)) != 0;
        detected_cpu.has_cet_ibt = (leaf7.edx & (1u << 20)) != 0;
    }

    if (detected_cpu.max_extended_leaf >= 0x80000001u) {
        struct cpuid_result ext1 = cpu_cpuid(0x80000001u, 0);

        detected_cpu.has_nx = (ext1.edx & (1u << 20)) != 0;
        detected_cpu.has_rdtscp = (ext1.edx & (1u << 27)) != 0;
    }

    detected_cpu.tsc_frequency = boot_tsc_frequency();

    if (detected_cpu.has_hypervisor) {
        struct cpuid_result hypervisor = cpu_cpuid(0x40000000u, 0);

        detected_cpu.hypervisor = CPU_HYPERVISOR_OTHER;
        memcpy(&detected_cpu.hypervisor_vendor[0], &hypervisor.ebx, 4);
        memcpy(&detected_cpu.hypervisor_vendor[4], &hypervisor.ecx, 4);
        memcpy(&detected_cpu.hypervisor_vendor[8], &hypervisor.edx, 4);
        detected_cpu.hypervisor_vendor[12] = '\0';
        if (strncmp(detected_cpu.hypervisor_vendor, "KVMKVMKVM", 9) == 0) {
            detected_cpu.hypervisor = CPU_HYPERVISOR_KVM;
        } else if (strncmp(detected_cpu.hypervisor_vendor, "TCGTCGTCG",
                           9) == 0) {
            detected_cpu.hypervisor = CPU_HYPERVISOR_TCG;
        }
        if (detected_cpu.hypervisor_vendor[0] == '\0') {
            strlcpy(detected_cpu.hypervisor_vendor, "unknown",
                    sizeof(detected_cpu.hypervisor_vendor));
        }
    }

    if (!detected_cpu.has_msr) {
        kpanic("the CPU does not report MSR support");
    }
}

const struct cpu_info *cpu_get_info(void)
{
    return &detected_cpu;
}

const char *cpu_hypervisor_name(void)
{
    switch (detected_cpu.hypervisor) {
    case CPU_HYPERVISOR_KVM:
        return "kvm";
    case CPU_HYPERVISOR_TCG:
        return "tcg";
    case CPU_HYPERVISOR_OTHER:
        return "other";
    case CPU_HYPERVISOR_NONE:
    default:
        return "native";
    }
}

void cpu_apply_controls(void)
{
    const struct cpu_info *info = cpu_get_info();

    uint64_t efer = cpu_read_efer();
    if (info->has_nx) {
        efer |= EFER_NXE;
        cpu_write_msr(MSR_EFER, efer);
    }

    uint64_t cr0 = cpu_read_cr0();
    cr0 |= CR0_WP;
    cpu_write_cr0(cr0);

    uint64_t cr4 = cpu_read_cr4();
    if (info->has_pge) {
        cr4 |= CR4_PGE;
    }
    if (info->has_smep) {
        cr4 |= CR4_SMEP;
    }
    if (info->has_smap) {
        cr4 |= CR4_SMAP;
    }
    if (info->has_cet_ss || info->has_cet_ibt) {
        cr4 |= CR4_CET;
    }
    cpu_write_cr4(cr4);

    /*
     * Enable supervisor IBT only after CR4.CET is set. The whole kernel is
     * compiled with -fcf-protection=branch and assembly indirect targets carry
     * ENDBR64, so an indirect branch to an unmarked target is a fatal #CP.
     * Failure to set either control is fail-closed at boot.
     */
    if ((cpu_read_cr4() & CR4_CET) != 0 && info->has_cet_ibt) {
        cpu_write_msr(MSR_IA32_S_CET, CET_ENDBR_EN);
    }

    active_controls.nx_enabled = info->has_nx &&
                                 (cpu_read_efer() & EFER_NXE) != 0;
    active_controls.wp_enabled = (cpu_read_cr0() & CR0_WP) != 0;
    active_controls.pge_enabled = info->has_pge &&
                                  (cpu_read_cr4() & CR4_PGE) != 0;
    active_controls.smep_enabled = info->has_smep &&
                                   (cpu_read_cr4() & CR4_SMEP) != 0;
    active_controls.smap_enabled = info->has_smap &&
                                   (cpu_read_cr4() & CR4_SMAP) != 0;
    active_controls.cet_enabled = info->has_cet_ss || info->has_cet_ibt;
    if (active_controls.cet_enabled) {
        active_controls.cet_enabled = (cpu_read_cr4() & CR4_CET) != 0;
    }
    active_controls.kernel_ibt_enabled =
        info->has_cet_ibt &&
        (cpu_read_msr(MSR_IA32_S_CET) & CET_ENDBR_EN) != 0;

    if (info->has_nx && !active_controls.nx_enabled) {
        kpanic("failed to enable EFER.NXE");
    }
    if (!active_controls.wp_enabled) {
        kpanic("failed to enable CR0.WP");
    }
    if (info->has_pge && !active_controls.pge_enabled) {
        kpanic("failed to enable CR4.PGE");
    }
    if (info->has_smep && !active_controls.smep_enabled) {
        kpanic("failed to enable CR4.SMEP");
    }
    if (info->has_smap && !active_controls.smap_enabled) {
        kpanic("failed to enable CR4.SMAP");
    }
    if ((info->has_cet_ss || info->has_cet_ibt) &&
        !active_controls.cet_enabled) {
        kpanic("failed to enable CR4.CET");
    }
    if (info->has_cet_ibt && !active_controls.kernel_ibt_enabled) {
        kpanic("failed to enable supervisor CET IBT");
    }

    /*
     * Apply the M32 speculation policy on every CPU. The first call detects
     * the architectural features; later AP calls repeat the per-CPU MSR
     * programming because IA32_SPEC_CTRL and IA32_TSX_CTRL are not guaranteed
     * to be shared across cores.
     */
    speculation_apply_controls();
}

/*
 * Called once ring-3 support is ready. IA32_U_CET is per-thread state, but
 * this kernel uses one CET policy for every user process: SHSTK is enabled and
 * WRSS remains disabled, so user code cannot arbitrarily rewrite its shadow
 * stack. The per-process SSP is installed immediately before every ring-3
 * entry and restored by the scheduler.
 */
void cpu_enable_user_shstk(void)
{
    const struct cpu_info *info = cpu_get_info();

    if (!info->has_cet_ss || !active_controls.cet_enabled) {
        active_controls.user_shstk_enabled = false;
        return;
    }

    cpu_write_msr(MSR_IA32_U_CET, CET_SHSTK_EN);
    active_controls.user_shstk_enabled =
        (cpu_read_msr(MSR_IA32_U_CET) & CET_SHSTK_EN) != 0;
    if (!active_controls.user_shstk_enabled) {
        kpanic("failed to enable user CET shadow stacks");
    }
}

const struct cpu_controls *cpu_get_controls(void)
{
    return &active_controls;
}

void cpu_report(void)
{
    const struct cpu_info *info = cpu_get_info();
    const struct cpu_controls *controls = cpu_get_controls();

    pr_info("cpu: vendor=\"%s\" brand=\"%s\"", info->vendor, info->brand);
    pr_info("cpu: hypervisor=%s vendor=\"%s\"",
            cpu_hypervisor_name(), info->hypervisor_vendor);
    pr_info("cpu: family=%u model=%u stepping=%u max_basic=0x%x max_extended=0x%x",
            (unsigned int)info->family, (unsigned int)info->model,
            (unsigned int)info->stepping, (unsigned int)info->max_basic_leaf,
            (unsigned int)info->max_extended_leaf);
    pr_info("cpu: msr=%s tsc=%s pse=%s pge=%s pcid=%s invpcid=%s fsgsbase=%s",
            cpu_bool_string(info->has_msr), cpu_bool_string(info->has_tsc),
            cpu_bool_string(info->has_pse), cpu_bool_string(info->has_pge),
            cpu_bool_string(info->has_pcid), cpu_bool_string(info->has_invpcid),
            cpu_bool_string(info->has_fsgsbase));
    pr_info("cpu: apic=%s x2apic=%s nx=%s smep=%s smap=%s la57=%s rdtscp=%s tsc_deadline=%s",
            cpu_bool_string(info->has_apic), cpu_bool_string(info->has_x2apic),
            cpu_bool_string(info->has_nx), cpu_bool_string(info->has_smep),
            cpu_bool_string(info->has_smap), cpu_bool_string(info->has_la57),
            cpu_bool_string(info->has_rdtscp), cpu_bool_string(info->has_tsc_deadline));
    pr_info("cpu: cet_ss=%s cet_ibt=%s",
            cpu_bool_string(info->has_cet_ss),
            cpu_bool_string(info->has_cet_ibt));

    if (info->tsc_frequency != 0) {
        pr_info("cpu: tsc_frequency=%llu Hz", (unsigned long long)info->tsc_frequency);
    } else {
        pr_warn("cpu: TSC frequency unavailable");
    }

    pr_info("cpu: controls nx=%s wp=%s pge=%s smep=%s smap=%s cet=%s ibt=%s shstk=%s",
            cpu_bool_string(controls->nx_enabled),
            cpu_bool_string(controls->wp_enabled),
            cpu_bool_string(controls->pge_enabled),
            cpu_bool_string(controls->smep_enabled),
            cpu_bool_string(controls->smap_enabled),
            cpu_bool_string(controls->cet_enabled),
            cpu_bool_string(controls->kernel_ibt_enabled),
            cpu_bool_string(controls->user_shstk_enabled));
    pr_info("cpu: cr0=0x%llx cr2=0x%llx cr3=0x%llx cr4=0x%llx efer=0x%llx",
            (unsigned long long)cpu_read_cr0(),
            (unsigned long long)cpu_read_cr2(),
            (unsigned long long)cpu_read_cr3(),
            (unsigned long long)cpu_read_cr4(),
            (unsigned long long)cpu_read_efer());
}
