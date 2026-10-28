#ifndef KERNEL_SCHED_H
#define KERNEL_SCHED_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SCHED_MAX_THREADS 32u
#define SCHED_STACK_SIZE (16u * 1024u)
#define SCHED_QUANTUM_TICKS 2u
#define SCHED_NAME_SIZE 20u

enum thread_state {
    THREAD_UNUSED = 0,
    THREAD_READY,
    THREAD_RUNNING,
    THREAD_BLOCKED,
    THREAD_FINISHED,
};

struct sched_stats {
    uint64_t created;
    uint64_t finished;
    uint64_t switches;
    uint64_t preemptions;
    uint64_t yields;
    uint64_t idle_entries;
};

struct sched_cpu_info {
    bool enabled;
    int current_id;
    char current_name[SCHED_NAME_SIZE];
    uint32_t ready_count;
    uint64_t switches;
    uint64_t preemptions;
    uint64_t ticks;
};

bool sched_init(void);
void sched_start(void);
bool sched_start_all_cpus(void);
void sched_ap_enter(uint32_t cpu_index);

int sched_create(const char *name, void (*entry)(void *), void *argument,
                 uint32_t cpu_index);
int sched_create_user(const char *name, void (*entry)(void *), void *argument,
                      uint32_t cpu_index, void *process, uint64_t cr3);
void sched_release_thread(int id);
bool sched_thread_finished(int id);
bool sched_thread_started(int id);
void sched_yield(void);
void sched_exit(void) __attribute__((noreturn));
void sched_enter_idle(void) __attribute__((noreturn));

void sched_tick(void);
void sched_ipi_reschedule(void);
void sched_irq_exit(void);

const struct sched_stats *sched_get_stats(void);
const struct sched_cpu_info *sched_get_cpu_info(uint32_t cpu_index);
int sched_current_thread_id(void);
void *sched_current_process(void);
uint64_t sched_current_stack_top(void);
void sched_report(void);

#endif /* KERNEL_SCHED_H */
