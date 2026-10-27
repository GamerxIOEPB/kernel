#ifndef KERNEL_APIC_H
#define KERNEL_APIC_H

#include <stdbool.h>
#include <stdint.h>

#define APIC_SPURIOUS_VECTOR 0xFFu
#define APIC_TIMER_VECTOR    0x40u

#define APIC_MMIO_WINDOW_BASE 0xffffe00000000000ull
#define APIC_MMIO_WINDOW_SIZE 0x3000ull

#define APIC_REG_ID            0x020u
#define APIC_REG_VERSION       0x030u
#define APIC_REG_TPR           0x080u
#define APIC_REG_EOI           0x0B0u
#define APIC_REG_SVR           0x0F0u
#define APIC_REG_ISR_BASE      0x100u
#define APIC_REG_ESR           0x280u
#define APIC_REG_ICR_LOW       0x300u
#define APIC_REG_ICR_HIGH      0x310u
#define APIC_REG_LVT_TIMER     0x320u
#define APIC_REG_LVT_THERMAL   0x330u
#define APIC_REG_LVT_PERF      0x340u
#define APIC_REG_LVT_LINT0     0x350u
#define APIC_REG_LVT_LINT1     0x360u
#define APIC_REG_LVT_ERROR     0x370u
#define APIC_REG_TIMER_INIT    0x380u
#define APIC_REG_TIMER_CURRENT 0x390u
#define APIC_REG_TIMER_DIVIDE  0x3E0u

#define APIC_LVT_MASKED     (1u << 16)
#define APIC_LVT_PERIODIC   (1u << 17)
#define APIC_TIMER_DIVIDE_16 0x3u

#define APIC_ICR_DELIVERY_PENDING (1u << 12)
#define APIC_ICR_LEVEL_ASSERT     (1u << 14)
#define APIC_ICR_ALL_BUT_SELF     (0x3u << 18)

#define APIC_MAX_IPI_POLLS 1000000u

struct apic_info {
    bool initialized;
    bool x2apic;
    uint64_t lapic_physical;
    volatile uint32_t *lapic;
    uint32_t lapic_id;
    uint32_t lapic_version;
    uint32_t svr;
    uint32_t bsp_apic_id;

    uint64_t ioapic_physical;
    volatile uint32_t *ioapic;
    uint32_t ioapic_id;
    uint32_t ioapic_version;
    uint32_t ioapic_max_redirection;
    bool ioapic_masked_all;

    bool hpet_present;
    uint64_t hpet_physical;
    volatile uint64_t *hpet;
    uint64_t hpet_capabilities;
    uint64_t hpet_config;
    uint64_t hpet_period_femtoseconds;
    uint32_t hpet_timer_count;
    uint32_t hpet_counter_size_bits;
    bool hpet_running;
};

bool apic_init(void);
bool apic_init_ap(uint32_t expected_lapic_id);
void apic_report(void);
const struct apic_info *apic_get_info(void);

uint32_t apic_read_lapic(uint32_t offset);
void apic_write_lapic(uint32_t offset, uint32_t value);
uint32_t apic_ioapic_read(uint8_t reg);
void apic_ioapic_write(uint8_t reg, uint32_t value);
void apic_send_eoi(void);
uint32_t apic_local_id(void);
bool apic_send_ipi(uint32_t lapic_id, uint8_t vector);
bool apic_send_ipi_all_but_self(uint8_t vector);

#endif /* KERNEL_APIC_H */
