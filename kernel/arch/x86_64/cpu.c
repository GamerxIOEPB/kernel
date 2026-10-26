#include <stdbool.h>
#include <stdint.h>

#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/log.h>
#include <kernel/string.h>

struct cpuid_registers {
    uint32_t eax;
    uint32_t ebx;
    uint32_t ecx;
    uint32_t edx;
};

static struct cpu_info detected_cpu;

static struct cpuid_registers cpuid(uint32_t leaf, uint32_t subleaf)
{
    struct cpuid_registers registers;

    __asm__ volatile("cpuid"
                     : "=a"(registers.eax), "=b"(registers.ebx),
                       "=c"(registers.ecx), "=d"(registers.edx)
                     : "a"(leaf), "c"(subleaf));

    return registers;
}

static void cpu_read_vendor(struct cpu_info *info)
{
    struct cpuid_registers registers = cpuid(0, 0);

    memcpy(&info->vendor[0], &registers.ebx, 4);
    memcpy(&info->vendor[4], &registers.edx, 4);
    memcpy(&info->vendor[8], &registers.ecx, 4);
    info->vendor[12] = '\0';
}

static void cpu_read_brand(struct cpu_info *info)
{
    if (info->max_extended_leaf < 0x80000004u) {
        strlcpy(info->brand, "unknown", sizeof(info->brand));
        return;
    }

    for (uint32_t leaf = 0x80000002u; leaf <= 0x80000004u; leaf++) {
        struct cpuid_registers registers = cpuid(leaf, 0);
        uint32_t offset = (leaf - 0x80000002u) * 16u;

        memcpy(&info->brand[offset + 0], &registers.eax, sizeof(registers.eax));
        memcpy(&info->brand[offset + 4], &registers.ebx, sizeof(registers.ebx));
        memcpy(&info->brand[offset + 8], &registers.ecx, sizeof(registers.ecx));
        memcpy(&info->brand[offset + 12], &registers.edx, sizeof(registers.edx));
    }
    info->brand[48] = '\0';
}

void cpu_detect(void)
{
    memset(&detected_cpu, 0, sizeof(detected_cpu));

    struct cpuid_registers basic = cpuid(0, 0);
    detected_cpu.max_basic_leaf = basic.eax;
    cpu_read_vendor(&detected_cpu);

    struct cpuid_registers extended = cpuid(0x80000000u, 0);
    detected_cpu.max_extended_leaf = extended.eax;
    cpu_read_brand(&detected_cpu);

    if (detected_cpu.max_basic_leaf >= 1) {
        struct cpuid_registers leaf1 = cpuid(1, 0);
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

        detected_cpu.has_apic = (leaf1.edx & (1u << 9)) != 0;
        detected_cpu.has_x2apic = (leaf1.ecx & (1u << 21)) != 0;
        detected_cpu.has_tsc_deadline = (leaf1.ecx & (1u << 24)) != 0;
    }

    if (detected_cpu.max_extended_leaf >= 0x80000001u) {
        struct cpuid_registers ext1 = cpuid(0x80000001u, 0);
        detected_cpu.has_nx = (ext1.edx & (1u << 20)) != 0;
    }

    if (detected_cpu.max_basic_leaf >= 7) {
        struct cpuid_registers leaf7 = cpuid(7, 0);
        detected_cpu.has_smep = (leaf7.ebx & (1u << 7)) != 0;
        detected_cpu.has_smap = (leaf7.ebx & (1u << 20)) != 0;
    }

    detected_cpu.tsc_frequency = boot_tsc_frequency();
}

const struct cpu_info *cpu_get_info(void)
{
    return &detected_cpu;
}

void cpu_report(void)
{
    const struct cpu_info *info = cpu_get_info();

    pr_info("cpu: vendor=\"%s\" brand=\"%s\"", info->vendor, info->brand);
    pr_info("cpu: family=%u model=%u stepping=%u max_basic=0x%x max_extended=0x%x",
            (unsigned int)info->family, (unsigned int)info->model,
            (unsigned int)info->stepping, (unsigned int)info->max_basic_leaf,
            (unsigned int)info->max_extended_leaf);
    pr_info("cpu: apic=%s x2apic=%s nx=%s smep=%s smap=%s tsc_deadline=%s",
            cpu_bool_string(info->has_apic), cpu_bool_string(info->has_x2apic),
            cpu_bool_string(info->has_nx), cpu_bool_string(info->has_smep),
            cpu_bool_string(info->has_smap), cpu_bool_string(info->has_tsc_deadline));

    if (info->tsc_frequency != 0) {
        pr_info("cpu: tsc_frequency=%llu Hz", (unsigned long long)info->tsc_frequency);
    } else {
        pr_warn("cpu: TSC frequency unavailable");
    }

    pr_info("cpu: cr0=0x%llx cr3=0x%llx cr4=0x%llx efer=0x%llx",
            (unsigned long long)cpu_read_cr0(), (unsigned long long)cpu_read_cr3(),
            (unsigned long long)cpu_read_cr4(), (unsigned long long)cpu_read_efer());
}
