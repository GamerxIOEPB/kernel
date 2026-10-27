#include <stdbool.h>
#include <stdint.h>

#include <kernel/acpi.h>
#include <kernel/apic.h>
#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/io.h>
#include <kernel/irq.h>
#include <kernel/log.h>
#include <kernel/percpu.h>
#include <kernel/sched.h>
#include <kernel/timer.h>

#define ACPI_PM_TIMER_HZ 3579545u
#define TIMER_MIN_FREQUENCY_HZ 100000u
#define TIMER_MAX_FREQUENCY_HZ 1000000000u
#define TIMER_CALIBRATION_ITERATIONS 50000000u

static struct timer_info detected_timer;
static volatile uint64_t tick_count;

static void timer_irq_handler(uint64_t vector, struct exception_frame *frame)
{
    struct percpu *cpu = percpu_current();

    (void)vector;
    (void)frame;

    cpu->timer_ticks++;
    if (cpu->is_bsp) {
        tick_count = tick_count + 1;
    }

    sched_tick();
}

static uint64_t timer_tsc_frequency(void)
{
    uint64_t frequency = boot_tsc_frequency();

    if (frequency == 0) {
        const struct cpu_info *cpu = cpu_get_info();

        if (cpu != NULL) {
            frequency = cpu->tsc_frequency;
        }
    }
    return frequency;
}

static uint32_t timer_pm_mask(const struct acpi_info *acpi)
{
    return acpi->pm_timer_32bit ? 0xFFFFFFFFu : 0xFFFFFFu;
}

static bool timer_measure_pm(const struct acpi_info *acpi,
                             uint64_t *lapic_ticks, uint64_t *reference_ticks)
{
    uint32_t mask = timer_pm_mask(acpi);
    uint32_t target = (uint32_t)((ACPI_PM_TIMER_HZ *
                                  (uint64_t)TIMER_CALIBRATION_MS) / 1000u);
    uint32_t start = inl(acpi->pm_timer_port) & mask;
    uint32_t now = start;
    uint64_t tsc_frequency = timer_tsc_frequency();
    uint64_t tsc_start = cpu_read_tsc();
    uint64_t tsc_limit = tsc_frequency != 0 ? tsc_frequency / 4u : 0;
    uint64_t iterations = 0;

    while (((now - start) & mask) < target) {
        if (++iterations > TIMER_CALIBRATION_ITERATIONS) {
            pr_error("timer: PM timer did not advance during calibration");
            return false;
        }
        if (tsc_limit != 0 &&
            cpu_read_tsc() - tsc_start > tsc_limit) {
            pr_error("timer: PM timer calibration timed out (delta=%u target=%u)",
                     (unsigned int)((now - start) & mask),
                     (unsigned int)target);
            return false;
        }
        now = inl(acpi->pm_timer_port) & mask;
    }

    *reference_ticks = (now - start) & mask;
    *lapic_ticks = 0xFFFFFFFFull -
                   (uint64_t)apic_read_lapic(APIC_REG_TIMER_CURRENT);
    return *reference_ticks != 0;
}

static bool timer_measure_tsc(uint64_t tsc_frequency, uint64_t *lapic_ticks,
                              uint64_t *reference_ticks)
{
    uint64_t target = (tsc_frequency * TIMER_CALIBRATION_MS) / 1000u;
    uint64_t start;
    uint64_t now;
    uint64_t iterations = 0;

    if (target == 0) {
        pr_error("timer: TSC frequency is too low for calibration");
        return false;
    }

    start = cpu_read_tsc();
    now = start;
    while (now - start < target) {
        if (++iterations > TIMER_CALIBRATION_ITERATIONS) {
            pr_error("timer: TSC calibration loop did not advance");
            return false;
        }
        now = cpu_read_tsc();
    }

    *reference_ticks = now - start;
    *lapic_ticks = 0xFFFFFFFFull -
                   (uint64_t)apic_read_lapic(APIC_REG_TIMER_CURRENT);
    return *lapic_ticks != 0;
}

static bool timer_calibrate(struct timer_info *timer)
{
    const struct acpi_info *acpi = acpi_get_info();
    uint64_t lapic_ticks = 0;
    uint64_t reference_ticks = 0;
    uint64_t reference_frequency = 0;
    uint64_t frequency;
    uint64_t period;
    bool pm_timer;

    pm_timer = acpi != NULL && acpi->initialized &&
               acpi->pm_timer_port != 0;
    if (pm_timer) {
        reference_frequency = ACPI_PM_TIMER_HZ;
        timer->pm_timer_port = acpi->pm_timer_port;
        timer->pm_timer_32bit = acpi->pm_timer_32bit;
    } else {
        reference_frequency = timer_tsc_frequency();
        if (reference_frequency == 0) {
            pr_error("timer: no PM timer and no TSC frequency for calibration");
            return false;
        }
        timer->tsc_fallback = true;
    }

    /*
     * Program a one-shot count while the LVT entry is masked. The timer
     * decrements in real time; the reference clock tells us how long it ran.
     */
    apic_write_lapic(APIC_REG_TIMER_DIVIDE, APIC_TIMER_DIVIDE_16);
    apic_write_lapic(APIC_REG_LVT_TIMER,
                     APIC_LVT_MASKED | APIC_TIMER_VECTOR);
    apic_write_lapic(APIC_REG_TIMER_INIT, 0xFFFFFFFFu);

    bool measured = pm_timer
                        ? timer_measure_pm(acpi, &lapic_ticks,
                                           &reference_ticks)
                        : timer_measure_tsc(reference_frequency, &lapic_ticks,
                                            &reference_ticks);

    apic_write_lapic(APIC_REG_TIMER_INIT, 0);
    apic_write_lapic(APIC_REG_LVT_TIMER,
                     APIC_LVT_MASKED | APIC_TIMER_VECTOR);

    if (!measured || lapic_ticks == 0 || reference_ticks == 0) {
        pr_error("timer: LAPIC timer calibration produced no counts");
        return false;
    }
    if (lapic_ticks > UINT64_MAX / reference_frequency) {
        pr_error("timer: calibration frequency overflow");
        return false;
    }

    frequency = (lapic_ticks * reference_frequency +
                 reference_ticks / 2u) /
                reference_ticks;
    if (frequency < TIMER_MIN_FREQUENCY_HZ ||
        frequency > TIMER_MAX_FREQUENCY_HZ) {
        pr_error("timer: calibrated LAPIC frequency %llu Hz is out of range",
                 (unsigned long long)frequency);
        return false;
    }

    period = (frequency + TIMER_HZ / 2u) / TIMER_HZ;
    if (period == 0 || period > UINT32_MAX) {
        pr_error("timer: calibrated period %llu ticks is invalid",
                 (unsigned long long)period);
        return false;
    }

    timer->pm_timer_used = pm_timer;
    timer->vector = APIC_TIMER_VECTOR;
    timer->divide_config = APIC_TIMER_DIVIDE_16;
    timer->frequency_hz = (uint32_t)frequency;
    timer->period_ticks = (uint32_t)period;
    timer->calibration_lapic_ticks = lapic_ticks;
    timer->calibration_reference_ticks = reference_ticks;
    timer->calibration_reference_hz = reference_frequency;
    return true;
}

bool timer_init(void)
{
    const struct apic_info *apic = apic_get_info();

    if (detected_timer.initialized) {
        return true;
    }
    if (apic == NULL || !apic->initialized) {
        pr_error("timer: APIC is not initialized");
        return false;
    }
    if (!irq_register(APIC_TIMER_VECTOR, timer_irq_handler)) {
        pr_error("timer: vector 0x%x is already registered",
                 (unsigned int)APIC_TIMER_VECTOR);
        return false;
    }
    if (!timer_calibrate(&detected_timer)) {
        return false;
    }

    /*
     * Leave the timer counting in periodic mode but masked until timer_start.
     * This keeps tests and CPU-exception probes free of asynchronous IRQs.
     */
    apic_write_lapic(APIC_REG_TIMER_DIVIDE, detected_timer.divide_config);
    apic_write_lapic(APIC_REG_LVT_TIMER,
                     APIC_LVT_MASKED | detected_timer.vector);
    apic_write_lapic(APIC_REG_TIMER_INIT, detected_timer.period_ticks);

    detected_timer.initialized = true;
    return true;
}

bool timer_start(void)
{
    if (!detected_timer.initialized) {
        return false;
    }
    if (detected_timer.started) {
        return true;
    }

    apic_write_lapic(APIC_REG_TIMER_INIT, 0);
    apic_write_lapic(APIC_REG_LVT_TIMER,
                     detected_timer.vector | APIC_LVT_PERIODIC);
    apic_write_lapic(APIC_REG_TIMER_INIT, detected_timer.period_ticks);
    percpu_current()->timer_started = true;
    detected_timer.started = true;

    pr_info("timer: started vector=0x%x period=%u ticks frequency=%u Hz",
            (unsigned int)detected_timer.vector,
            (unsigned int)detected_timer.period_ticks,
            (unsigned int)detected_timer.frequency_hz);
    return true;
}

bool timer_start_ap(uint32_t cpu_index)
{
    struct percpu *cpu = percpu_get(cpu_index);

    if (!detected_timer.initialized || cpu == NULL || cpu->is_bsp) {
        return false;
    }
    if (cpu->timer_started) {
        return true;
    }

    cpu->timer_ticks = 0;
    apic_write_lapic(APIC_REG_TIMER_INIT, 0);
    apic_write_lapic(APIC_REG_TIMER_DIVIDE, detected_timer.divide_config);
    apic_write_lapic(APIC_REG_LVT_TIMER,
                     detected_timer.vector | APIC_LVT_PERIODIC);
    apic_write_lapic(APIC_REG_TIMER_INIT, detected_timer.period_ticks);
    cpu->timer_started = true;
    return true;
}

const struct timer_info *timer_get_info(void)
{
    return &detected_timer;
}

uint64_t timer_ticks(void)
{
    return percpu_current()->timer_ticks;
}

uint64_t timer_cpu_ticks(uint32_t cpu_index)
{
    struct percpu *cpu = percpu_get(cpu_index);

    return cpu != NULL ? cpu->timer_ticks : 0;
}

bool timer_cpu_started(uint32_t cpu_index)
{
    struct percpu *cpu = percpu_get(cpu_index);

    return cpu != NULL && cpu->timer_started;
}

uint64_t clock_monotonic_ns(void)
{
    return tick_count * TIMER_PERIOD_NS;
}

void timer_report(void)
{
    const struct timer_info *timer = &detected_timer;

    if (!timer->initialized) {
        pr_warn("timer: initialization is incomplete");
        return;
    }

    pr_info("timer: source=%s reference=%llu Hz lapic=%u Hz divide=0x%x",
            timer->pm_timer_used ? "ACPI-PM" : "TSC",
            (unsigned long long)timer->calibration_reference_hz,
            (unsigned int)timer->frequency_hz,
            (unsigned int)timer->divide_config);
    pr_info("timer: calibration lapic_ticks=%llu reference_ticks=%llu period=%u ticks started=%u",
            (unsigned long long)timer->calibration_lapic_ticks,
            (unsigned long long)timer->calibration_reference_ticks,
            (unsigned int)timer->period_ticks,
            timer->started ? 1u : 0u);
    if (timer->pm_timer_used) {
        pr_info("timer: PM timer port=0x%x width=%u-bit",
                (unsigned int)timer->pm_timer_port,
                timer->pm_timer_32bit ? 32u : 24u);
    }
}
