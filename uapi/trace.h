#ifndef UAPI_TRACE_H
#define UAPI_TRACE_H

#include <stdint.h>

/*
 * Per-CPU tracing ABI.
 *
 * Each CPU owns a 64-record overwrite ring. Records are copied out in CPU
 * order, oldest first. Sequence numbers are global and monotonic across CPUs;
 * a reader that sees record N may see record N+1 later from another CPU.
 */
#define UAPI_TRACE_RING_CAPACITY 64u
#define UAPI_TRACE_MAX_CPUS 8u
#define UAPI_TRACE_MAX_READ 256u

enum uapi_trace_category {
    UAPI_TRACE_CAT_BOOT = 0,
    UAPI_TRACE_CAT_SCHED = 1,
    UAPI_TRACE_CAT_IRQ = 2,
    UAPI_TRACE_CAT_SYSCALL = 3,
    UAPI_TRACE_CAT_KMOD = 4,
    UAPI_TRACE_CAT_USER = 5,
    UAPI_TRACE_CAT_COUNT = 6
};

enum uapi_trace_boot_event {
    UAPI_TRACE_BOOT_READY = 1
};

enum uapi_trace_sched_event {
    UAPI_TRACE_SCHED_SWITCH = 1,
    UAPI_TRACE_SCHED_SLICE = 2,
    UAPI_TRACE_SCHED_PREEMPT = 3,
    UAPI_TRACE_SCHED_YIELD = 4
};

enum uapi_trace_irq_event {
    UAPI_TRACE_IRQ_EXTERNAL = 1,
    UAPI_TRACE_IRQ_TIMER = 2
};

enum uapi_trace_syscall_event {
    UAPI_TRACE_SYSCALL_CALL = 1,
    UAPI_TRACE_SYSCALL_UNKNOWN = 2
};

enum uapi_trace_kmod_event {
    UAPI_TRACE_KMOD_LOAD = 1,
    UAPI_TRACE_KMOD_UNLOAD = 2
};

enum uapi_trace_user_event {
    UAPI_TRACE_USER_START = 1,
    UAPI_TRACE_USER_EXIT = 2,
    UAPI_TRACE_USER_FAULT = 3
};

/* tracectl(2) commands. */
#define UAPI_TRACE_CMD_ENABLE 1u
#define UAPI_TRACE_CMD_DISABLE 2u
#define UAPI_TRACE_CMD_CLEAR 3u
#define UAPI_TRACE_CMD_STATS 4u

struct uapi_trace_record {
    uint64_t sequence;
    uint64_t tsc;
    uint64_t arg0;
    uint64_t arg1;
    uint32_t cpu;
    uint16_t category;
    uint16_t event;
    uint32_t flags;
    uint32_t reserved;
};

struct uapi_trace_stats {
    uint64_t events;
    uint64_t overwritten;
    uint64_t reads;
    uint64_t clears;
    uint64_t tsc_frequency;
    uint64_t category_counts[UAPI_TRACE_CAT_COUNT];
    uint64_t cpu_events[UAPI_TRACE_MAX_CPUS];
    uint32_t cpu_ring_count[UAPI_TRACE_MAX_CPUS];
    uint32_t enabled;
    uint32_t initialized;
    uint32_t cpu_count;
    uint32_t ring_capacity;
};

#endif /* UAPI_TRACE_H */
