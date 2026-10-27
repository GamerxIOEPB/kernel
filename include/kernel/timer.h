#ifndef KERNEL_TIMER_H
#define KERNEL_TIMER_H

#include <stdbool.h>
#include <stdint.h>

#include <kernel/apic.h>

#define TIMER_HZ 100u
#define TIMER_PERIOD_NS (1000000000ull / TIMER_HZ)
#define TIMER_CALIBRATION_MS 50u

struct timer_info {
    bool initialized;
    bool started;
    bool pm_timer_used;
    bool tsc_fallback;
    uint32_t vector;
    uint32_t divide_config;
    uint32_t frequency_hz;
    uint32_t period_ticks;
    uint16_t pm_timer_port;
    bool pm_timer_32bit;
    uint64_t calibration_lapic_ticks;
    uint64_t calibration_reference_ticks;
    uint64_t calibration_reference_hz;
};

bool timer_init(void);
bool timer_start(void);
bool timer_start_ap(uint32_t cpu_index);
void timer_report(void);
const struct timer_info *timer_get_info(void);

uint64_t timer_ticks(void);
uint64_t timer_cpu_ticks(uint32_t cpu_index);
bool timer_cpu_started(uint32_t cpu_index);
uint64_t clock_monotonic_ns(void);

#endif /* KERNEL_TIMER_H */
