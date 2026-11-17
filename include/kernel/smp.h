#ifndef KERNEL_SMP_H
#define KERNEL_SMP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SMP_IPI_RESCHEDULE 0xE0u
#define SMP_IPI_TLB        0xE1u
#define SMP_IPI_CALL       0xE2u
#define SMP_IPI_PING       0xE3u

struct ap_bootstrap {
    uint64_t stack_top;   /* offset 0, consumed by AP entry assembly */
    uint64_t cr3;         /* offset 8 */
    uint32_t cpu_index;   /* offset 16 */
    uint32_t lapic_id;    /* offset 20 */
    uint64_t fs_base;     /* offset 24, per-CPU stack-guard base */
    uint64_t gs_base;     /* offset 32, per-CPU self pointer */
};

bool smp_init(void);
void smp_report(void);
void smp_tlb_shootdown(void);

uint32_t smp_cpu_count(void);
uint32_t smp_online_count(void);
uint32_t smp_current_cpu(void);
bool smp_cpu_is_online(uint32_t cpu_index);
uint32_t smp_cpu_lapic_id(uint32_t cpu_index);

typedef void (*smp_call_function_t)(void *argument);
bool smp_call_async(uint32_t cpu_index, smp_call_function_t function,
                    void *argument);
bool smp_call_wait(uint32_t cpu_index);
bool smp_call_on_cpu(uint32_t cpu_index, smp_call_function_t function,
                     void *argument);

bool smp_ping_cpu(uint32_t cpu_index, uint64_t *deliveries);
uint64_t smp_cpu_ipi_count(uint32_t cpu_index);

extern volatile bool smp_scheduler_ready;

#endif /* KERNEL_SMP_H */
