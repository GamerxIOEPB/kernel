#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/acpi.h>
#include <kernel/apic.h>
#include <kernel/cpu.h>
#include <kernel/io.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/paging.h>
#include <kernel/percpu.h>
#include <kernel/spinlock.h>

#define APIC_BASE_ADDRESS_MASK 0x000FFFFFFFFFF000ull
#define APIC_BASE_ENABLE       (1ull << 11)
#define APIC_BASE_X2APIC       (1ull << 10)
#define APIC_PHYSICAL_LIMIT    0x100000000ull
#define APIC_MMIO_FLAGS        (PAGE_WRITE | PAGE_PCD | PAGE_PWT | PAGE_NX | \
                                PAGE_GLOBAL)
#define APIC_IOAPIC_MAX_REDIRECTION 0x77u

static struct apic_info detected_apic;
static struct spinlock ipi_lock = SPINLOCK_INITIALIZER;

static inline void apic_barrier(void)
{
    __asm__ volatile("" : : : "memory");
}

uint32_t apic_read_lapic(uint32_t offset)
{
    if (detected_apic.lapic == NULL) {
        return 0;
    }
    return detected_apic.lapic[offset / sizeof(uint32_t)];
}

void apic_write_lapic(uint32_t offset, uint32_t value)
{
    if (detected_apic.lapic == NULL) {
        return;
    }
    detected_apic.lapic[offset / sizeof(uint32_t)] = value;
    apic_barrier();
}

uint32_t apic_ioapic_read(uint8_t reg)
{
    if (detected_apic.ioapic == NULL) {
        return 0;
    }
    detected_apic.ioapic[0] = reg;
    apic_barrier();
    return detected_apic.ioapic[4];
}

void apic_ioapic_write(uint8_t reg, uint32_t value)
{
    if (detected_apic.ioapic == NULL) {
        return;
    }
    detected_apic.ioapic[0] = reg;
    apic_barrier();
    detected_apic.ioapic[4] = value;
    apic_barrier();
}

void apic_send_eoi(void)
{
    apic_write_lapic(APIC_REG_EOI, 0);
}

const struct apic_info *apic_get_info(void)
{
    return &detected_apic;
}

static bool apic_map_page(uint64_t virtual_address, uint64_t physical_address)
{
    if ((physical_address & (KERNEL_PAGE_SIZE - 1u)) != 0) {
        return false;
    }
    return paging_map_page(virtual_address, physical_address, APIC_MMIO_FLAGS);
}

static bool apic_init_lapic(uint64_t lapic_physical)
{
    uint32_t cpuid_apic_id = (cpu_cpuid(1, 0).ebx >> 24) & 0xFFu;
    uint64_t apic_base_msr;
    uint32_t version;

    apic_base_msr = cpu_read_msr(MSR_IA32_APIC_BASE);
    detected_apic.x2apic = (apic_base_msr & APIC_BASE_X2APIC) != 0;
    if (detected_apic.x2apic) {
        pr_error("apic: firmware left x2APIC mode enabled; xAPIC MMIO is unavailable");
        return false;
    }

    apic_base_msr = (apic_base_msr & ~APIC_BASE_ADDRESS_MASK) |
                    lapic_physical | APIC_BASE_ENABLE;
    cpu_write_msr(MSR_IA32_APIC_BASE, apic_base_msr);

    if ((cpu_read_msr(MSR_IA32_APIC_BASE) & APIC_BASE_ENABLE) == 0) {
        pr_error("apic: failed to enable the Local APIC");
        return false;
    }

    if (!apic_map_page(APIC_MMIO_WINDOW_BASE, lapic_physical)) {
        pr_error("apic: failed to map the Local APIC at 0x%llx",
                 (unsigned long long)lapic_physical);
        return false;
    }

    detected_apic.lapic_physical = lapic_physical;
    detected_apic.lapic =
        (volatile uint32_t *)(uintptr_t)APIC_MMIO_WINDOW_BASE;

    detected_apic.lapic_id = apic_read_lapic(APIC_REG_ID) >> 24;
    version = apic_read_lapic(APIC_REG_VERSION);
    detected_apic.lapic_version = version;
    if ((version & 0xFFu) == 0 || (version & 0xFFu) == 0xFFu) {
        pr_error("apic: Local APIC version 0x%x looks invalid",
                 (unsigned int)version);
        return false;
    }

    detected_apic.bsp_apic_id = cpuid_apic_id;
    if (detected_apic.lapic_id != cpuid_apic_id) {
        pr_warn("apic: LAPIC id %u does not match CPUID id %u",
                (unsigned int)detected_apic.lapic_id,
                (unsigned int)cpuid_apic_id);
    }

    /* Mask every local vector before enabling the interrupt path. */
    apic_write_lapic(APIC_REG_LVT_TIMER, APIC_LVT_MASKED | APIC_TIMER_VECTOR);
    apic_write_lapic(APIC_REG_LVT_THERMAL, APIC_LVT_MASKED);
    apic_write_lapic(APIC_REG_LVT_PERF, APIC_LVT_MASKED);
    apic_write_lapic(APIC_REG_LVT_LINT0, APIC_LVT_MASKED);
    apic_write_lapic(APIC_REG_LVT_LINT1, APIC_LVT_MASKED);
    apic_write_lapic(APIC_REG_LVT_ERROR, APIC_LVT_MASKED);
    apic_write_lapic(APIC_REG_TPR, 0);

    /* Writing the spurious vector also enables the Local APIC. */
    detected_apic.svr = APIC_SPURIOUS_VECTOR | (1u << 8);
    apic_write_lapic(APIC_REG_SVR, detected_apic.svr);

    apic_write_lapic(APIC_REG_ESR, 0);
    (void)apic_read_lapic(APIC_REG_ESR);
    (void)apic_read_lapic(APIC_REG_ESR);

    return true;
}

bool apic_init_ap(uint32_t expected_lapic_id)
{
    uint64_t apic_base_msr;
    uint64_t lapic_physical;
    uint32_t cpuid_apic_id;
    uint32_t lapic_id;
    uint32_t version;

    if (!detected_apic.initialized || detected_apic.lapic == NULL) {
        pr_error("apic: AP init before the BSP LAPIC was mapped");
        return false;
    }

    apic_base_msr = cpu_read_msr(MSR_IA32_APIC_BASE);
    if ((apic_base_msr & APIC_BASE_X2APIC) != 0) {
        pr_error("apic: AP %u is in x2APIC mode", expected_lapic_id);
        return false;
    }

    lapic_physical = apic_base_msr & APIC_BASE_ADDRESS_MASK;
    if (lapic_physical != detected_apic.lapic_physical) {
        pr_error("apic: AP %u LAPIC base 0x%llx differs from BSP 0x%llx",
                 expected_lapic_id, (unsigned long long)lapic_physical,
                 (unsigned long long)detected_apic.lapic_physical);
        return false;
    }

    apic_base_msr = (apic_base_msr & ~APIC_BASE_ADDRESS_MASK) |
                    lapic_physical | APIC_BASE_ENABLE;
    cpu_write_msr(MSR_IA32_APIC_BASE, apic_base_msr);

    lapic_id = apic_read_lapic(APIC_REG_ID) >> 24;
    if (lapic_id != expected_lapic_id) {
        pr_error("apic: AP expected LAPIC id %u, found %u",
                 expected_lapic_id, lapic_id);
        return false;
    }
    cpuid_apic_id = (cpu_cpuid(1, 0).ebx >> 24) & 0xFFu;
    if (cpuid_apic_id != expected_lapic_id) {
        pr_error("apic: AP CPUID id %u does not match expected %u",
                 cpuid_apic_id, expected_lapic_id);
        return false;
    }

    version = apic_read_lapic(APIC_REG_VERSION);
    if ((version & 0xFFu) == 0 || (version & 0xFFu) == 0xFFu) {
        pr_error("apic: AP %u has invalid LAPIC version 0x%x",
                 expected_lapic_id, (unsigned int)version);
        return false;
    }
    struct percpu *cpu = percpu_current();
    cpu->apic_version = version;

    apic_write_lapic(APIC_REG_LVT_TIMER, APIC_LVT_MASKED | APIC_TIMER_VECTOR);
    apic_write_lapic(APIC_REG_LVT_THERMAL, APIC_LVT_MASKED);
    apic_write_lapic(APIC_REG_LVT_PERF, APIC_LVT_MASKED);
    apic_write_lapic(APIC_REG_LVT_LINT0, APIC_LVT_MASKED);
    apic_write_lapic(APIC_REG_LVT_LINT1, APIC_LVT_MASKED);
    apic_write_lapic(APIC_REG_LVT_ERROR, APIC_LVT_MASKED);
    apic_write_lapic(APIC_REG_TPR, 0);
    apic_write_lapic(APIC_REG_SVR, APIC_SPURIOUS_VECTOR | (1u << 8));
    apic_write_lapic(APIC_REG_ESR, 0);
    (void)apic_read_lapic(APIC_REG_ESR);
    (void)apic_read_lapic(APIC_REG_ESR);

    if ((apic_read_lapic(APIC_REG_ID) >> 24) != expected_lapic_id ||
        (apic_read_lapic(APIC_REG_SVR) & 0x1FFu) !=
            (APIC_SPURIOUS_VECTOR | (1u << 8))) {
        pr_error("apic: AP %u LAPIC did not enter xAPIC mode",
                 expected_lapic_id);
        return false;
    }
    return true;
}

uint32_t apic_local_id(void)
{
    return apic_read_lapic(APIC_REG_ID) >> 24;
}

static bool apic_wait_for_icr(void)
{
    for (uint32_t spins = 0; spins < APIC_MAX_IPI_POLLS; spins++) {
        if ((apic_read_lapic(APIC_REG_ICR_LOW) &
             APIC_ICR_DELIVERY_PENDING) == 0) {
            return true;
        }
        cpu_relax();
    }
    return false;
}

bool apic_send_ipi(uint32_t lapic_id, uint8_t vector)
{
    if (!detected_apic.initialized || lapic_id > 0xFFu) {
        return false;
    }

    /*
     * The ICR is a single per-CPU register pair. Interrupts are disabled while
     * it is programmed so preemption cannot let another thread on this CPU
     * interleave a second destination/command between the high and low writes.
     */
    uint64_t flags = spinlock_lock_irqsave(&ipi_lock);
    bool sent = apic_wait_for_icr();

    if (sent) {
        apic_write_lapic(APIC_REG_ICR_HIGH, lapic_id << 24);
        apic_write_lapic(APIC_REG_ICR_LOW,
                         (uint32_t)vector | APIC_ICR_LEVEL_ASSERT);
        sent = apic_wait_for_icr();
    }

    spinlock_unlock_irqrestore(&ipi_lock, flags);
    return sent;
}

bool apic_send_ipi_all_but_self(uint8_t vector)
{
    if (!detected_apic.initialized) {
        return false;
    }

    uint64_t flags = spinlock_lock_irqsave(&ipi_lock);
    bool sent = apic_wait_for_icr();

    if (sent) {
        apic_write_lapic(APIC_REG_ICR_HIGH, 0);
        apic_write_lapic(APIC_REG_ICR_LOW,
                         (uint32_t)vector | APIC_ICR_LEVEL_ASSERT |
                             APIC_ICR_ALL_BUT_SELF);
        sent = apic_wait_for_icr();
    }

    spinlock_unlock_irqrestore(&ipi_lock, flags);
    return sent;
}

static bool apic_init_ioapic(uint32_t ioapic_physical)
{
    uint32_t id_register;
    uint32_t version_register;
    uint32_t max_redirection;

    if (ioapic_physical == 0 ||
        (ioapic_physical & (KERNEL_PAGE_SIZE - 1u)) != 0) {
        pr_error("apic: invalid I/O APIC address 0x%x",
                 (unsigned int)ioapic_physical);
        return false;
    }
    if (!apic_map_page(APIC_MMIO_WINDOW_BASE + KERNEL_PAGE_SIZE,
                       ioapic_physical)) {
        pr_error("apic: failed to map the I/O APIC at 0x%x",
                 (unsigned int)ioapic_physical);
        return false;
    }

    detected_apic.ioapic_physical = ioapic_physical;
    detected_apic.ioapic =
        (volatile uint32_t *)(uintptr_t)(APIC_MMIO_WINDOW_BASE +
                                         KERNEL_PAGE_SIZE);

    id_register = apic_ioapic_read(0x00);
    version_register = apic_ioapic_read(0x01);
    detected_apic.ioapic_id = (id_register >> 24) & 0x0Fu;
    detected_apic.ioapic_version = version_register & 0xFFu;
    max_redirection = (version_register >> 16) & 0xFFu;

    if (detected_apic.ioapic_version == 0 ||
        detected_apic.ioapic_version == 0xFFu ||
        max_redirection > APIC_IOAPIC_MAX_REDIRECTION) {
        pr_error("apic: I/O APIC id/version register 0x%x is invalid",
                 (unsigned int)version_register);
        return false;
    }

    detected_apic.ioapic_max_redirection = max_redirection;
    for (uint32_t i = 0; i <= max_redirection; i++) {
        apic_ioapic_write((uint8_t)(0x10u + i * 2u), APIC_LVT_MASKED);
    }

    for (uint32_t i = 0; i <= max_redirection; i++) {
        uint32_t low = apic_ioapic_read((uint8_t)(0x10u + i * 2u));

        if ((low & APIC_LVT_MASKED) == 0) {
            pr_error("apic: I/O APIC redirection %u did not mask",
                     (unsigned int)i);
            return false;
        }
    }
    detected_apic.ioapic_masked_all = true;
    return true;
}

static bool apic_init_hpet(uint64_t hpet_physical)
{
    uint64_t capabilities;
    uint64_t config;
    uint64_t period;
    uint32_t timer_count;
    uint32_t counter_size;

    if (hpet_physical == 0 ||
        (hpet_physical & (KERNEL_PAGE_SIZE - 1u)) != 0) {
        pr_error("apic: invalid HPET address 0x%llx",
                 (unsigned long long)hpet_physical);
        return false;
    }
    if (!apic_map_page(APIC_MMIO_WINDOW_BASE + 2u * KERNEL_PAGE_SIZE,
                       hpet_physical)) {
        pr_error("apic: failed to map the HPET at 0x%llx",
                 (unsigned long long)hpet_physical);
        return false;
    }

    detected_apic.hpet_present = true;
    detected_apic.hpet_physical = hpet_physical;
    detected_apic.hpet =
        (volatile uint64_t *)(uintptr_t)(APIC_MMIO_WINDOW_BASE +
                                         2u * KERNEL_PAGE_SIZE);

    capabilities = detected_apic.hpet[0];
    detected_apic.hpet_capabilities = capabilities;
    if ((capabilities & 0xFFu) == 0) {
        pr_error("apic: HPET revision is zero");
        return false;
    }

    timer_count = ((uint32_t)(capabilities >> 8) & 0x1Fu) + 1u;
    counter_size = ((uint32_t)(capabilities >> 13) & 0x3u);
    period = capabilities >> 32;
    if (counter_size > 1u || period == 0) {
        pr_error("apic: HPET capabilities 0x%llx are invalid",
                 (unsigned long long)capabilities);
        return false;
    }

    detected_apic.hpet_timer_count = timer_count;
    detected_apic.hpet_counter_size_bits = counter_size == 0 ? 32u : 64u;
    detected_apic.hpet_period_femtoseconds = period;

    config = detected_apic.hpet[0x10u / sizeof(uint64_t)];
    if ((config & 1u) == 0) {
        detected_apic.hpet[0x10u / sizeof(uint64_t)] = config | 1u;
        apic_barrier();
        config = detected_apic.hpet[0x10u / sizeof(uint64_t)];
    }
    detected_apic.hpet_config = config;
    detected_apic.hpet_running = (config & 1u) != 0;
    (void)detected_apic.hpet[0xF0u / sizeof(uint64_t)];
    return true;
}

bool apic_init(void)
{
    const struct acpi_info *acpi = acpi_get_info();
    const struct cpu_info *cpu = cpu_get_info();
    uint64_t apic_base_msr;
    uint64_t lapic_physical;
    uint32_t bsp_apic_id;

    if (detected_apic.initialized) {
        return true;
    }
    if (acpi == NULL || !acpi->initialized) {
        pr_error("apic: ACPI discovery is not initialized");
        return false;
    }
    if (cpu == NULL || !cpu->has_apic) {
        pr_error("apic: CPU reports no Local APIC");
        return false;
    }

    apic_base_msr = cpu_read_msr(MSR_IA32_APIC_BASE);
    lapic_physical = apic_base_msr & APIC_BASE_ADDRESS_MASK;
    if (lapic_physical == 0) {
        lapic_physical = acpi->local_apic_address;
    }
    if (lapic_physical == 0 || lapic_physical >= APIC_PHYSICAL_LIMIT ||
        (lapic_physical & (KERNEL_PAGE_SIZE - 1u)) != 0) {
        pr_error("apic: Local APIC base 0x%llx is invalid",
                 (unsigned long long)lapic_physical);
        return false;
    }

    if (!apic_init_lapic(lapic_physical)) {
        return false;
    }

    /*
     * M3 supports the single legacy I/O APIC only. Rejecting additional
     * controllers is safer than ignoring them, because an unmasked
     * redirection on a controller we never mapped could still deliver an
     * interrupt. The LAPIC timer remains the only enabled interrupt source.
     */
    if (acpi->ioapic_count != 1) {
        pr_error("apic: M3 requires exactly one I/O APIC, MADT reports %u",
                 (unsigned int)acpi->ioapic_count);
        return false;
    }
    if (!apic_init_ioapic(acpi->ioapics[0].address)) {
        return false;
    }

    if (!acpi->hpet_present) {
        pr_error("apic: ACPI did not describe an HPET");
        return false;
    }
    if (!apic_init_hpet(acpi->hpet_address)) {
        return false;
    }

    bsp_apic_id = detected_apic.lapic_id;
    detected_apic.bsp_apic_id = bsp_apic_id;
    detected_apic.initialized = true;
    return true;
}

void apic_report(void)
{
    const struct apic_info *info = &detected_apic;

    if (!info->initialized) {
        pr_warn("apic: initialization is incomplete");
        return;
    }

    pr_info("apic: LAPIC id=%u version=0x%x base=0x%llx svr=0x%x bsp_id=%u x2apic=%u",
            (unsigned int)info->lapic_id,
            (unsigned int)info->lapic_version,
            (unsigned long long)info->lapic_physical,
            (unsigned int)info->svr,
            (unsigned int)info->bsp_apic_id,
            info->x2apic ? 1u : 0u);
    pr_info("apic: IOAPIC id=%u version=0x%x redirections=%u base=0x%llx masked=%u",
            (unsigned int)info->ioapic_id,
            (unsigned int)info->ioapic_version,
            (unsigned int)(info->ioapic_max_redirection + 1u),
            (unsigned long long)info->ioapic_physical,
            info->ioapic_masked_all ? 1u : 0u);
    pr_info("apic: HPET base=0x%llx caps=0x%llx timers=%u counter=%u-bit period=%llu fs running=%u",
            (unsigned long long)info->hpet_physical,
            (unsigned long long)info->hpet_capabilities,
            (unsigned int)info->hpet_timer_count,
            (unsigned int)info->hpet_counter_size_bits,
            (unsigned long long)info->hpet_period_femtoseconds,
            info->hpet_running ? 1u : 0u);
}
