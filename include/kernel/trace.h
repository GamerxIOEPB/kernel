#ifndef KERNEL_TRACE_H
#define KERNEL_TRACE_H

#include <stdbool.h>
#include <stdint.h>

#include <uapi/trace.h>

/*
 * Small per-CPU tracing facility. Every CPU writes fixed-size records into an
 * overwrite ring; records never allocate and the disabled path is one acquire
 * load. The API is used by the scheduler, IRQ, syscall, module, and user paths
 * and exposed to ring 3 through tracectl/traceread.
 */
bool trace_init(void);
void trace_report(void);
void trace_set_enabled(bool enabled);
bool trace_is_enabled(void);
bool trace_is_initialized(void);
void trace_clear(void);
void trace_record(uint32_t category, uint32_t event, uint64_t arg0,
                  uint64_t arg1);
void trace_irq_event(uint8_t vector);
uint32_t trace_snapshot(struct uapi_trace_record *records, uint32_t capacity);
bool trace_get_stats(struct uapi_trace_stats *stats);
const char *trace_category_name(uint32_t category);
const char *trace_event_name(uint32_t category, uint32_t event);
void trace_print_records(const struct uapi_trace_record *records,
                         uint32_t count);

#endif /* KERNEL_TRACE_H */
