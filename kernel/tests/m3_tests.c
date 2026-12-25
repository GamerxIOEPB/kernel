#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/acpi.h>
#include <kernel/apic.h>
#include <kernel/boot.h>
#include <kernel/config.h>
#include <kernel/cpu.h>
#include <kernel/exceptions.h>
#include <kernel/io.h>
#include <kernel/irq.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m3_tests.h>
#include <kernel/mm.h>
#include <kernel/paging.h>
#include <kernel/string.h>
#include <kernel/timer.h>

#define M3_PHYSICAL_LIMIT 0x100000000ull

static unsigned int m3_dummy_calls;

static void m3_dummy_handler(uint64_t vector, struct exception_frame *frame)
{
    (void)vector;
    (void)frame;
    m3_dummy_calls++;
}

static void m3_other_handler(uint64_t vector, struct exception_frame *frame)
{
    (void)vector;
    (void)frame;
}

static bool m3_mapping_matches(uint64_t virtual_address,
                               uint64_t physical_address)
{
    struct paging_query query;

    if (!paging_query(virtual_address, &query)) {
        return false;
    }
    return query.present && query.writable && !query.user &&
           !query.executable && !query.huge &&
           query.physical == physical_address;
}

static uint64_t m3_tsc_frequency(void)
{
    uint64_t frequency = boot_tsc_frequency();

    if (frequency == 0) {
        frequency = cpu_get_info()->tsc_frequency;
    }
    return frequency;
}

static bool m3_wait_ticks(uint64_t count)
{
    uint64_t start = timer_ticks();
    uint64_t frequency = m3_tsc_frequency();
    uint64_t tsc_start;
    uint64_t timeout;

    if (frequency == 0) {
        return false;
    }

    tsc_start = cpu_read_tsc();
    timeout = frequency * 2u;
    while (timer_ticks() - start < count) {
        if (cpu_read_tsc() - tsc_start > timeout) {
            return false;
        }
        cpu_relax();
    }
    return true;
}

void m3_test_acpi_rsdp(void)
{
    const struct acpi_info *info = acpi_get_info();
    const struct limine_rsdp_response *response = boot_rsdp();
    bool rsdt;
    bool xsdt;

    KTEST_ASSERT(info != NULL);
    KTEST_ASSERT(info->initialized);
    KTEST_ASSERT(response != NULL);
    KTEST_ASSERT(response->address != NULL);
    KTEST_ASSERT(info->rsdp == response->address);
    KTEST_ASSERT(acpi_rsdp_validate(info->rsdp));
    KTEST_ASSERT(info->rsdp_physical != 0);
    KTEST_ASSERT(info->rsdp_physical < M3_PHYSICAL_LIMIT);
    KTEST_ASSERT(info->rsdp_physical ==
                 paging_virt_to_phys((uint64_t)(uintptr_t)response->address));
    KTEST_ASSERT(info->root_header != NULL);
    KTEST_ASSERT(info->root_physical != 0);
    KTEST_ASSERT(info->root_physical < M3_PHYSICAL_LIMIT);

    rsdt = memcmp(info->root_header->signature, "RSDT", 4) == 0;
    xsdt = memcmp(info->root_header->signature, "XSDT", 4) == 0;
    KTEST_ASSERT(rsdt || xsdt);
    KTEST_ASSERT(xsdt == info->uses_xsdt);
    KTEST_ASSERT(acpi_checksum(info->root_header, info->root_header->length) == 0);

    if (info->rsdp->revision >= 2 && info->rsdp->xsdt_address != 0) {
        KTEST_ASSERT(info->uses_xsdt);
    } else {
        KTEST_ASSERT(!info->uses_xsdt);
    }

    KTEST_ASSERT(info->table_count > 0);
    KTEST_ASSERT(info->table_count <= ACPI_MAX_TABLES);
    KTEST_ASSERT(info->invalid_tables == 0);
}

void m3_test_acpi_tables(void)
{
    const struct acpi_info *info = acpi_get_info();
    const struct acpi_table_ref *fadt;
    const struct acpi_table_ref *madt;
    const struct acpi_table_ref *hpet;

    KTEST_ASSERT(info->initialized);
    KTEST_ASSERT(info->table_count >= 3);

    for (uint32_t i = 0; i < info->table_count; i++) {
        const struct acpi_table_ref *table = &info->tables[i];

        KTEST_ASSERT(table->header != NULL);
        KTEST_ASSERT(table->physical != 0);
        KTEST_ASSERT(table->physical < M3_PHYSICAL_LIMIT);
        KTEST_ASSERT(table->signature[4] == '\0');
        KTEST_ASSERT(table->header->length >= ACPI_TABLE_HEADER_LENGTH);
        KTEST_ASSERT(table->header->length <= ACPI_MAX_TABLE_LENGTH);
        KTEST_ASSERT(acpi_checksum(table->header, table->header->length) == 0);
        KTEST_ASSERT(table->physical ==
                     paging_virt_to_phys((uint64_t)(uintptr_t)table->header));
    }

    fadt = acpi_find_table("FACP");
    madt = acpi_find_table("APIC");
    hpet = acpi_find_table("HPET");
    KTEST_ASSERT(fadt != NULL);
    KTEST_ASSERT(madt != NULL);
    KTEST_ASSERT(hpet != NULL);
    KTEST_ASSERT(acpi_find_table("NOPE") == NULL);
    KTEST_ASSERT(acpi_find_table(NULL) == NULL);
    KTEST_ASSERT(info->fadt_present && info->madt_present && info->hpet_present);
    KTEST_ASSERT(info->fadt.header == fadt->header);
    KTEST_ASSERT(info->madt.header == madt->header);
    KTEST_ASSERT(info->hpet.header == hpet->header);
    KTEST_ASSERT(memcmp(fadt->header->signature, "FACP", 4) == 0);
    KTEST_ASSERT(memcmp(madt->header->signature, "APIC", 4) == 0);
    KTEST_ASSERT(memcmp(hpet->header->signature, "HPET", 4) == 0);

    KTEST_ASSERT(info->fadt_revision != 0);
    KTEST_ASSERT(info->pm_timer_port != 0);
    KTEST_ASSERT(info->pm_timer_length >= 4);
    KTEST_ASSERT(info->hpet_address != 0);
    KTEST_ASSERT((info->hpet_address & (KERNEL_PAGE_SIZE - 1u)) == 0);
}

void m3_test_acpi_madt(void)
{
    const struct acpi_info *info = acpi_get_info();
    const struct apic_info *apic = apic_get_info();
    const struct boot_mp_info *mp = boot_mp();
    bool found_irq0 = false;
    bool found_nmi = false;
    bool found_bsp = false;

    KTEST_ASSERT(info->madt_present);
    KTEST_ASSERT(info->local_apic_address != 0);
    KTEST_ASSERT((info->local_apic_address & (KERNEL_PAGE_SIZE - 1u)) == 0);
    KTEST_ASSERT(info->lapic_count >= 1);
    KTEST_ASSERT(info->lapic_count <= ACPI_MAX_LAPICS);
    KTEST_ASSERT(info->enabled_lapic_count >= 1);
    KTEST_ASSERT(info->enabled_lapic_count <= info->lapic_count);
    if (mp != NULL && mp->available) {
        /*
         * Every CPU the bootloader released must have an enabled MADT entry.
         * This cross-checks the two independent firmware descriptions.
         */
        KTEST_ASSERT(info->enabled_lapic_count == mp->cpu_count);
    }
    KTEST_ASSERT(info->ioapic_count == 1);
    KTEST_ASSERT(info->ioapics[0].address != 0);
    KTEST_ASSERT((info->ioapics[0].address & (KERNEL_PAGE_SIZE - 1u)) == 0);
    KTEST_ASSERT(info->iso_count >= 1);

    for (uint32_t i = 0; i < info->lapic_count; i++) {
        if ((info->lapics[i].flags & 1u) != 0 &&
            info->lapics[i].apic_id == apic->lapic_id) {
            found_bsp = true;
        }
    }
    KTEST_ASSERT(found_bsp);

    for (uint32_t i = 0; i < info->iso_count; i++) {
        if (info->isos[i].bus == 0 && info->isos[i].source == 0) {
            found_irq0 = true;
            KTEST_ASSERT(info->isos[i].gsi == 2);
        }
    }
    KTEST_ASSERT(found_irq0);

    for (uint32_t i = 0; i < info->nmi_count; i++) {
        if (info->nmis[i].processor_id == 0xFF ||
            info->nmis[i].processor_id == apic->lapic_id) {
            found_nmi = true;
        }
    }
    KTEST_ASSERT(found_nmi);
}

void m3_test_apic_local(void)
{
    const struct acpi_info *acpi = acpi_get_info();
    const struct apic_info *apic = apic_get_info();
    uint32_t cpuid_apic_id = (cpu_cpuid(1, 0).ebx >> 24) & 0xFFu;
    uint32_t lvt_timer;

    KTEST_ASSERT(apic->initialized);
    KTEST_ASSERT(!apic->x2apic);
    KTEST_ASSERT(apic->lapic != NULL);
    KTEST_ASSERT(apic->lapic_physical == acpi->local_apic_address);
    KTEST_ASSERT(m3_mapping_matches((uint64_t)(uintptr_t)apic->lapic,
                                    apic->lapic_physical));
    KTEST_ASSERT(apic->lapic_id == cpuid_apic_id);
    KTEST_ASSERT(apic->bsp_apic_id == cpuid_apic_id);
    KTEST_ASSERT(apic->lapic_version != 0);
    KTEST_ASSERT((apic->lapic_version & 0xFFu) != 0xFFu);
    KTEST_ASSERT((apic_read_lapic(APIC_REG_ID) >> 24) == apic->lapic_id);
    KTEST_ASSERT((apic_read_lapic(APIC_REG_VERSION)) == apic->lapic_version);
    KTEST_ASSERT((apic->svr & 0x100u) != 0);
    KTEST_ASSERT((apic->svr & 0xFFu) == APIC_SPURIOUS_VECTOR);
    KTEST_ASSERT((apic_read_lapic(APIC_REG_SVR) & 0x1FFu) == apic->svr);
    KTEST_ASSERT(apic_read_lapic(APIC_REG_TPR) == 0);
    KTEST_ASSERT(apic_read_lapic(APIC_REG_ESR) == 0);

    lvt_timer = apic_read_lapic(APIC_REG_LVT_TIMER);
    KTEST_ASSERT((lvt_timer & APIC_LVT_MASKED) != 0);
    KTEST_ASSERT((lvt_timer & 0xFFu) == APIC_TIMER_VECTOR);
}

void m3_test_apic_ioapic(void)
{
    const struct acpi_info *acpi = acpi_get_info();
    const struct apic_info *apic = apic_get_info();
    uint32_t version_register;

    KTEST_ASSERT(apic->initialized);
    KTEST_ASSERT(apic->ioapic != NULL);
    KTEST_ASSERT(apic->ioapic_physical == acpi->ioapics[0].address);
    KTEST_ASSERT(m3_mapping_matches((uint64_t)(uintptr_t)apic->ioapic,
                                    apic->ioapic_physical));
    KTEST_ASSERT(apic->ioapic_masked_all);
    KTEST_ASSERT(apic->ioapic_max_redirection >= 15);
    KTEST_ASSERT(apic->ioapic_id ==
                 ((apic_ioapic_read(0x00) >> 24) & 0x0Fu));

    version_register = apic_ioapic_read(0x01);
    KTEST_ASSERT(apic->ioapic_version == (version_register & 0xFFu));
    KTEST_ASSERT(apic->ioapic_max_redirection ==
                 ((version_register >> 16) & 0xFFu));

    for (uint32_t i = 0; i <= apic->ioapic_max_redirection; i++) {
        uint32_t low = apic_ioapic_read((uint8_t)(0x10u + i * 2u));

        KTEST_ASSERT((low & APIC_LVT_MASKED) != 0);
    }
}

void m3_test_apic_hpet(void)
{
    const struct acpi_info *acpi = acpi_get_info();
    const struct apic_info *apic = apic_get_info();
    uint64_t first_counter;
    uint64_t second_counter;

    KTEST_ASSERT(acpi->hpet_present);
    KTEST_ASSERT(apic->hpet_present);
    KTEST_ASSERT(apic->hpet != NULL);
    KTEST_ASSERT(apic->hpet_physical == acpi->hpet_address);
    KTEST_ASSERT(m3_mapping_matches((uint64_t)(uintptr_t)apic->hpet,
                                    apic->hpet_physical));
    KTEST_ASSERT((apic->hpet_capabilities & 0xFFu) != 0);
    KTEST_ASSERT(apic->hpet_timer_count >= 1);
    KTEST_ASSERT(apic->hpet_counter_size_bits == 32 ||
                 apic->hpet_counter_size_bits == 64);
    KTEST_ASSERT(apic->hpet_period_femtoseconds != 0);
    KTEST_ASSERT(apic->hpet_running);
    KTEST_ASSERT((apic->hpet_config & 1u) != 0);
    KTEST_ASSERT(apic->hpet[0] == apic->hpet_capabilities);

    first_counter = apic->hpet[0xF0u / sizeof(uint64_t)];
    for (volatile uint32_t delay = 0; delay < 100000u; delay++) {
        cpu_relax();
    }
    second_counter = apic->hpet[0xF0u / sizeof(uint64_t)];
    KTEST_ASSERT(second_counter != first_counter);
}

void m3_test_irq_registry(void)
{
    struct irq_stats before = *irq_get_stats();
    struct exception_frame frame;

    KTEST_ASSERT(irq_get_stats() != NULL);
    KTEST_ASSERT(irq_handler(APIC_TIMER_VECTOR) != NULL);
    KTEST_ASSERT(!irq_register(IRQ_VECTOR_MIN - 1u, m3_dummy_handler));
    KTEST_ASSERT(!irq_register(APIC_SPURIOUS_VECTOR, m3_dummy_handler));
    KTEST_ASSERT(!irq_register(0x41, NULL));
    KTEST_ASSERT(irq_handler(0x41) == NULL);
    KTEST_ASSERT(irq_register(0x41, m3_dummy_handler));
    KTEST_ASSERT(irq_handler(0x41) == m3_dummy_handler);
    KTEST_ASSERT(!irq_register(0x41, m3_dummy_handler));
    KTEST_ASSERT(!irq_unregister(0x41, m3_other_handler));
    KTEST_ASSERT(!irq_unregister(0x41, NULL));

    memset(&frame, 0, sizeof(frame));
    frame.vector = 0x41;
    irq_dispatch(&frame);
    KTEST_ASSERT(m3_dummy_calls == 1);
    KTEST_ASSERT(irq_get_stats()->handled == before.handled + 1);
    KTEST_ASSERT(irq_get_stats()->dispatched == before.dispatched + 1);
    KTEST_ASSERT(irq_get_stats()->eoi == before.eoi + 1);

    /*
     * The spurious vector must be counted once and must not be EOI'd or
     * dispatched to a handler. This is a dispatch-path unit check; no virtual
     * APIC injection is claimed.
     */
    uint32_t calls = m3_dummy_calls;
    uint64_t dispatched = irq_get_stats()->dispatched;
    uint64_t eoi = irq_get_stats()->eoi;
    uint64_t spurious = irq_get_stats()->spurious;
    frame.vector = APIC_SPURIOUS_VECTOR;
    irq_dispatch(&frame);
    KTEST_ASSERT(m3_dummy_calls == calls);
    KTEST_ASSERT(irq_get_stats()->dispatched == dispatched);
    KTEST_ASSERT(irq_get_stats()->eoi == eoi);
    KTEST_ASSERT(irq_get_stats()->spurious == spurious + 1u);

    KTEST_ASSERT(irq_unregister(0x41, m3_dummy_handler));
    KTEST_ASSERT(irq_handler(0x41) == NULL);
    KTEST_ASSERT(!irq_unregister(0x41, m3_dummy_handler));
}

void m3_test_timer_calibration(void)
{
    const struct acpi_info *acpi = acpi_get_info();
    const struct timer_info *timer = timer_get_info();
    uint32_t first;
    uint32_t second;
    uint32_t mask = acpi->pm_timer_32bit ? 0xFFFFFFFFu : 0xFFFFFFu;

    KTEST_ASSERT(acpi->initialized);
    KTEST_ASSERT(timer->initialized);
    KTEST_ASSERT(!timer->started);
    KTEST_ASSERT(timer->pm_timer_used);
    KTEST_ASSERT(!timer->tsc_fallback);
    KTEST_ASSERT(timer->vector == APIC_TIMER_VECTOR);
    KTEST_ASSERT(timer->divide_config == APIC_TIMER_DIVIDE_16);
    KTEST_ASSERT(timer->frequency_hz >= 100000u);
    KTEST_ASSERT(timer->frequency_hz <= 1000000000u);
    KTEST_ASSERT(timer->period_ticks ==
                 (timer->frequency_hz + TIMER_HZ / 2u) / TIMER_HZ);
    KTEST_ASSERT(timer->calibration_lapic_ticks != 0);
    KTEST_ASSERT(timer->calibration_reference_ticks != 0);
    KTEST_ASSERT(timer->calibration_reference_hz != 0);
    KTEST_ASSERT(timer->pm_timer_port == acpi->pm_timer_port);
    KTEST_ASSERT((apic_read_lapic(APIC_REG_LVT_TIMER) & APIC_LVT_MASKED) != 0);

    first = inl(timer->pm_timer_port) & mask;
    second = first;
    for (uint32_t i = 0; i < 1000000u && second == first; i++) {
        cpu_relax();
        second = inl(timer->pm_timer_port) & mask;
    }
    KTEST_ASSERT(second != first);
}

void m3_test_timer_interrupts(void)
{
    const struct timer_info *timer = timer_get_info();
    struct irq_stats before = *irq_get_stats();
    uint64_t ticks_before = timer_ticks();
    uint64_t ns_before = clock_monotonic_ns();
    uint64_t tsc_before = cpu_read_tsc();
    uint64_t tsc_frequency = m3_tsc_frequency();
    uint64_t elapsed_tsc;
    uint64_t elapsed_ns;
    uint64_t expected_ns;
    uint64_t tick_delta;
    uint64_t dispatch_delta;
    uint64_t isr;

    KTEST_ASSERT(timer->initialized);
    KTEST_ASSERT(!timer->started);
    KTEST_ASSERT(tsc_frequency != 0);
    KTEST_ASSERT(timer_start());
    KTEST_ASSERT(timer->started);

    interrupts_enable();
    bool received = m3_wait_ticks(10);
    interrupts_disable();

    KTEST_ASSERT(received);
    elapsed_tsc = cpu_read_tsc() - tsc_before;
    tick_delta = timer_ticks() - ticks_before;
    dispatch_delta = irq_get_stats()->dispatched - before.dispatched;

    KTEST_ASSERT(tick_delta >= 10);
    KTEST_ASSERT(dispatch_delta >= 10);
    KTEST_ASSERT(irq_get_stats()->handled - before.handled == dispatch_delta);
    KTEST_ASSERT(irq_get_stats()->eoi - before.eoi == dispatch_delta);
    KTEST_ASSERT(irq_get_stats()->unhandled == before.unhandled);
    KTEST_ASSERT(irq_get_stats()->spurious == before.spurious);
    KTEST_ASSERT(clock_monotonic_ns() - ns_before >=
                 10u * TIMER_PERIOD_NS);

    elapsed_ns = (elapsed_tsc * 1000000000ull) / tsc_frequency;
    expected_ns = tick_delta * TIMER_PERIOD_NS;
    pr_info("timer: test observed ticks=%llu dispatch=%llu eoi=%llu elapsed=%llu ns expected=%llu ns",
            (unsigned long long)tick_delta,
            (unsigned long long)dispatch_delta,
            (unsigned long long)(irq_get_stats()->eoi - before.eoi),
            (unsigned long long)elapsed_ns,
            (unsigned long long)expected_ns);
    KTEST_ASSERT(elapsed_ns * 2u >= expected_ns);
#if CONFIG_COVERAGE
    /*
     * Trace-pc instrumentation is deliberately not timing-neutral. Hosted
     * single-threaded TCG coverage/fuzz cells have observed ~10x the nominal
     * tick interval, so keep a wide but still bounded ceiling.
     */
    KTEST_ASSERT(elapsed_ns <= expected_ns * 64u);
#else
    KTEST_ASSERT(elapsed_ns <= expected_ns * 2u);
#endif

    isr = apic_read_lapic(APIC_REG_ISR_BASE +
                          (APIC_TIMER_VECTOR / 32u) * 0x10u);
    KTEST_ASSERT((isr & (1u << (APIC_TIMER_VECTOR % 32u))) == 0);
    KTEST_ASSERT(apic_read_lapic(APIC_REG_TIMER_CURRENT) <=
                 timer->period_ticks);
}

void m3_test_timer_monotonic(void)
{
    const struct timer_info *timer = timer_get_info();
    struct irq_stats before = *irq_get_stats();
    uint64_t ticks_before;
    uint64_t ns_before;

    KTEST_ASSERT(timer->initialized);
    KTEST_ASSERT(timer->started);
    KTEST_ASSERT(timer_ticks() >= 10);
    KTEST_ASSERT(clock_monotonic_ns() ==
                 timer_ticks() * TIMER_PERIOD_NS);

    ticks_before = timer_ticks();
    ns_before = clock_monotonic_ns();
    interrupts_enable();
    bool received = m3_wait_ticks(2);
    interrupts_disable();

    KTEST_ASSERT(received);
    KTEST_ASSERT(timer_ticks() > ticks_before);
    KTEST_ASSERT(clock_monotonic_ns() >= ns_before + 2u * TIMER_PERIOD_NS);
    KTEST_ASSERT(irq_get_stats()->dispatched > before.dispatched);
    KTEST_ASSERT(irq_get_stats()->eoi - before.eoi ==
                 irq_get_stats()->dispatched - before.dispatched);
}
