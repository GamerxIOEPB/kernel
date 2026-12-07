#ifndef KERNEL_SCHED_H
#define KERNEL_SCHED_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SCHED_MAX_THREADS 32u
#define SCHED_STACK_SIZE (16u * 1024u)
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
    uint64_t slice_expirations;
    uint64_t deadline_preemptions;
};

struct sched_thread_info {
    int id;
    uint32_t state;
    bool is_idle;
    bool queued;
    bool running;
    uint32_t cpu;
    int nice;
    uint32_t weight;
    uint32_t slice_ticks;
    uint32_t slice_left;
    uint64_t slice_ns;
    uint64_t vruntime_ns;
    uint64_t deadline_ns;
    uint64_t ticks;
    uint64_t switches;
    uint64_t slice_expirations;
    char name[SCHED_NAME_SIZE];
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
                      uint32_t cpu_index, void *process, void *user_thread,
                      uint64_t cr3, uint64_t user_ssp, uint64_t user_fs_base,
                      bool auto_release);
void sched_release_thread(int id);
bool sched_thread_finished(int id);
bool sched_thread_unused(int id);
bool sched_thread_started(int id);
/* Publish a new user CR3, shadow-stack top, and FS base for a live thread. */
bool sched_update_user_thread(int id, uint64_t cr3, uint64_t user_ssp,
                              uint64_t user_fs_base);
uint64_t sched_stack_guard(uint32_t index);
uint64_t sched_stack_bottom(uint32_t index);
uint64_t sched_stack_top(uint32_t index);
void sched_yield(void);
/*
 * Yield, but park on the per-CPU idle thread if the caller is the only
 * runnable entity. Polling waiters use this so a single-threaded TCG host can
 * run a thread on another vCPU instead of spinning in the same context.
 */
void sched_yield_idle(void);
void sched_exit(void) __attribute__((noreturn));
void sched_enter_idle(void) __attribute__((noreturn));

void sched_tick(void);
void sched_ipi_reschedule(void);
void sched_irq_exit(void);

const struct sched_stats *sched_get_stats(void);
const struct sched_cpu_info *sched_get_cpu_info(uint32_t cpu_index);
int sched_current_thread_id(void);
void *sched_current_process(void);
void *sched_current_user_thread(void);
uint64_t sched_current_stack_top(void);
bool sched_thread_canary(int id, uint64_t *canary);
uint64_t sched_current_canary(void);
void sched_report(void);

/*
 * EEVDF inspection and control. These are used by the in-kernel scheduler
 * tests and by the ring-3 schedget/schedset syscalls. Setting parameters only
 * changes deadlines and weights; it never migrates a thread.
 */
bool sched_get_thread_info(int id, struct sched_thread_info *info);
bool sched_set_thread_parameters(int id, int nice, uint64_t slice_ns);
const char *sched_thread_state_name(uint32_t state);
uint64_t sched_cpu_min_vruntime(uint32_t cpu_index);
uint32_t sched_cpu_runqueue_count(uint32_t cpu_index);

#endif /* KERNEL_SCHED_H */
