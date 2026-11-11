#ifndef KERNEL_CPU_H
#define KERNEL_CPU_H

#include <stdbool.h>
#include <stdint.h>

#define MSR_IA32_APIC_BASE 0x0000001Bu
#define MSR_IA32_TSC_AUX   0xC0000103u
#define MSR_IA32_FS_BASE   0xC0000100u
#define MSR_IA32_GS_BASE   0xC0000101u
#define MSR_EFER           0xC0000080u
#define MSR_IA32_STAR      0xC0000081u
#define MSR_IA32_LSTAR     0xC0000082u
#define MSR_IA32_FMASK     0xC0000084u

#define CR0_WP  (1ull << 16)
#define CR4_PGE (1ull << 7)
#define CR4_PCIDE (1ull << 17)
#define CR4_SMEP (1ull << 20)
#define CR4_SMAP (1ull << 21)

#define EFER_SCE (1ull << 0)
#define EFER_LME (1ull << 8)
#define EFER_LMA (1ull << 10)
#define EFER_NXE (1ull << 11)

struct cpuid_result {
    uint32_t eax;
    uint32_t ebx;
    uint32_t ecx;
    uint32_t edx;
};

struct cpu_info {
    char vendor[13];
    char brand[49];
    uint32_t max_basic_leaf;
    uint32_t max_extended_leaf;
    uint32_t family;
    uint32_t model;
    uint32_t stepping;
    bool has_msr;
    bool has_tsc;
    bool has_pse;
    bool has_pge;
    bool has_pcid;
    bool has_invpcid;
    bool has_fsgsbase;
    bool has_la57;
    bool has_rdtscp;
    bool has_apic;
    bool has_x2apic;
    bool has_nx;
    bool has_smep;
    bool has_smap;
    bool has_tsc_deadline;
    uint64_t tsc_frequency;
};

struct cpu_controls {
    bool nx_enabled;
    bool wp_enabled;
    bool pge_enabled;
    bool smep_enabled;
    bool smap_enabled;
};

void cpu_detect(void);
const struct cpu_info *cpu_get_info(void);
struct cpuid_result cpu_cpuid(uint32_t leaf, uint32_t subleaf);
void cpu_apply_controls(void);

/* Serialize instruction fetch after modifying code through an alias. */
static inline void cpu_serialize(void)
{
    struct cpuid_result result = cpu_cpuid(0, 0);

    (void)result;
}
const struct cpu_controls *cpu_get_controls(void);
void cpu_report(void);

static inline uint64_t cpu_read_cr0(void)
{
    uint64_t value;
    __asm__ volatile("mov %%cr0, %0" : "=r"(value));
    return value;
}

static inline void cpu_write_cr0(uint64_t value)
{
    __asm__ volatile("mov %0, %%cr0" : : "r"(value) : "memory");
}

static inline uint64_t cpu_read_cr2(void)
{
    uint64_t value;
    __asm__ volatile("mov %%cr2, %0" : "=r"(value));
    return value;
}

static inline uint64_t cpu_read_cr3(void)
{
    uint64_t value;
    __asm__ volatile("mov %%cr3, %0" : "=r"(value));
    return value;
}

static inline void cpu_write_cr3(uint64_t value)
{
    __asm__ volatile("mov %0, %%cr3" : : "r"(value) : "memory");
}

static inline uint64_t cpu_read_cr4(void)
{
    uint64_t value;
    __asm__ volatile("mov %%cr4, %0" : "=r"(value));
    return value;
}

static inline void cpu_write_cr4(uint64_t value)
{
    __asm__ volatile("mov %0, %%cr4" : : "r"(value) : "memory");
}

static inline uint64_t cpu_read_msr(uint32_t msr)
{
    uint32_t low;
    uint32_t high;
    __asm__ volatile("rdmsr" : "=a"(low), "=d"(high) : "c"(msr));
    return ((uint64_t)high << 32) | low;
}

static inline void cpu_write_msr(uint32_t msr, uint64_t value)
{
    uint32_t low = (uint32_t)value;
    uint32_t high = (uint32_t)(value >> 32);
    __asm__ volatile("wrmsr" : : "c"(msr), "a"(low), "d"(high) : "memory");
}

static inline uint64_t cpu_read_efer(void)
{
    return cpu_read_msr(MSR_EFER);
}

static inline uint64_t cpu_read_tsc(void)
{
    uint32_t low;
    uint32_t high;
    __asm__ volatile("rdtsc" : "=a"(low), "=d"(high));
    return ((uint64_t)high << 32) | low;
}

static inline uint64_t cpu_read_tsc_aux(void)
{
    uint32_t low;
    uint32_t high;
    __asm__ volatile("rdtscp" : "=a"(low), "=d"(high) : : "rcx");
    return ((uint64_t)high << 32) | low;
}

static inline uint64_t cpu_read_rflags(void)
{
    uint64_t value;
    __asm__ volatile("pushfq; pop %0" : "=r"(value) : : "memory");
    return value;
}

static inline uint16_t cpu_read_cs(void)
{
    uint16_t value;
    __asm__ volatile("mov %%cs, %0" : "=r"(value));
    return value;
}

static inline uint16_t cpu_read_ss(void)
{
    uint16_t value;
    __asm__ volatile("mov %%ss, %0" : "=r"(value));
    return value;
}

static inline uint16_t cpu_read_ds(void)
{
    uint16_t value;
    __asm__ volatile("mov %%ds, %0" : "=r"(value));
    return value;
}

static inline uint16_t cpu_read_es(void)
{
    uint16_t value;
    __asm__ volatile("mov %%es, %0" : "=r"(value));
    return value;
}

static inline const char *cpu_bool_string(bool value)
{
    return value ? "yes" : "no";
}

#endif /* KERNEL_CPU_H */
