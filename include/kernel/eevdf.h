#ifndef KERNEL_EEVDF_H
#define KERNEL_EEVDF_H

#include <stdbool.h>
#include <stdint.h>

/*
 * EEVDF (Earliest Eligible Virtual Deadline First) policy core.
 *
 * The scheduler keeps one run queue per CPU. Each runnable entity carries a
 * weighted virtual runtime and a virtual deadline:
 *
 *   lag      = min_vruntime - vruntime
 *   eligible = vruntime <= min_vruntime
 *   deadline = vruntime + slice * NICE_0_WEIGHT / weight
 *
 * The entity with the earliest deadline among eligible entities is selected.
 * When no entity is eligible (for example after a long sleep) the smallest
 * virtual runtime wins so the run queue always makes progress.
 *
 * This is a deliberately small implementation of the EEVDF model. It uses a
 * monotonic per-CPU min_vruntime instead of Linux's weighted average virtual
 * time, and it rescans a fixed array instead of using a red-black tree.
 */

#define EEVDF_MAX_ENTITIES 32u
#define EEVDF_WEIGHT_NICE0 1024u

#define EEVDF_NICE_MIN (-20)
#define EEVDF_NICE_MAX 19

#define EEVDF_DEFAULT_SLICE_NS 20000000ull
#define EEVDF_MIN_SLICE_NS 1000000ull
#define EEVDF_MAX_SLICE_NS 100000000ull

struct eevdf_entity {
    uint64_t vruntime;
    uint64_t deadline;
    uint64_t slice_ns;
    uint32_t weight;
    int nice;
    uint32_t order;
    bool queued;
};

struct eevdf_rq {
    struct eevdf_entity *tasks[EEVDF_MAX_ENTITIES];
    uint32_t count;
    uint64_t min_vruntime;
    uint32_t next_order;
};

void eevdf_rq_init(struct eevdf_rq *rq);
void eevdf_entity_init(struct eevdf_entity *entity, int nice,
                       uint64_t slice_ns);

bool eevdf_nice_valid(int nice);
uint32_t eevdf_weight_from_nice(int nice);
uint64_t eevdf_scaled_delta(uint64_t delta_ns, uint32_t weight);

bool eevdf_enqueue(struct eevdf_rq *rq, struct eevdf_entity *entity);
bool eevdf_dequeue(struct eevdf_rq *rq, struct eevdf_entity *entity);
void eevdf_account(struct eevdf_entity *entity, uint64_t delta_ns);
void eevdf_rearm(struct eevdf_entity *entity);
bool eevdf_set_parameters(struct eevdf_entity *entity, int nice,
                          uint64_t slice_ns);
void eevdf_update_min_vruntime(struct eevdf_rq *rq,
                               const struct eevdf_entity *running);

bool eevdf_entity_eligible(const struct eevdf_rq *rq,
                           const struct eevdf_entity *entity);
struct eevdf_entity *eevdf_pick(struct eevdf_rq *rq);
struct eevdf_entity *eevdf_pick_except(struct eevdf_rq *rq,
                                       const struct eevdf_entity *skip);
bool eevdf_preempts(struct eevdf_rq *rq,
                    const struct eevdf_entity *running);

#endif /* KERNEL_EEVDF_H */
