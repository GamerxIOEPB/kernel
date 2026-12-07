#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/eevdf.h>

/*
 * Linux's nice-to-weight table. Nice 0 is 1024; each nice level changes the
 * CPU share by roughly 1.25x. Keeping the familiar values makes the exposed
 * nice numbers behave predictably; the exact values are not an ABI guarantee.
 */
static const uint32_t eevdf_weights[EEVDF_NICE_MAX - EEVDF_NICE_MIN + 1] = {
    88761, 71755, 56483, 46273, 36291,
    29154, 23254, 18705, 14949, 11916,
     9548,  7620,  6100,  4904,  3906,
     3121,  2501,  1991,  1586,  1277,
     1024,   820,   655,   526,   423,
      335,   272,   215,   172,   137,
      110,    87,    70,    56,    45,
       36,    29,    23,    18,    15,
};

bool eevdf_nice_valid(int nice)
{
    return nice >= EEVDF_NICE_MIN && nice <= EEVDF_NICE_MAX;
}

uint32_t eevdf_weight_from_nice(int nice)
{
    if (nice < EEVDF_NICE_MIN) {
        nice = EEVDF_NICE_MIN;
    } else if (nice > EEVDF_NICE_MAX) {
        nice = EEVDF_NICE_MAX;
    }
    return eevdf_weights[nice - EEVDF_NICE_MIN];
}

uint64_t eevdf_scaled_delta(uint64_t delta_ns, uint32_t weight)
{
    uint64_t limit;

    if (weight == 0) {
        return 0;
    }

    /*
     * Avoid the 128-bit division helper: clamp the input so the
     * multiplication cannot wrap, then divide by the weight.
     */
    limit = UINT64_MAX / EEVDF_WEIGHT_NICE0;
    if (delta_ns > limit) {
        delta_ns = limit;
    }
    return (delta_ns * EEVDF_WEIGHT_NICE0) / weight;
}

void eevdf_rq_init(struct eevdf_rq *rq)
{
    if (rq == NULL) {
        return;
    }
    rq->count = 0;
    rq->min_vruntime = 0;
    rq->next_order = 0;
    for (uint32_t i = 0; i < EEVDF_MAX_ENTITIES; i++) {
        rq->tasks[i] = NULL;
    }
}

void eevdf_entity_init(struct eevdf_entity *entity, int nice,
                       uint64_t slice_ns)
{
    if (entity == NULL) {
        return;
    }
    if (!eevdf_nice_valid(nice)) {
        nice = nice < EEVDF_NICE_MIN ? EEVDF_NICE_MIN : EEVDF_NICE_MAX;
    }
    if (slice_ns < EEVDF_MIN_SLICE_NS) {
        slice_ns = EEVDF_MIN_SLICE_NS;
    } else if (slice_ns > EEVDF_MAX_SLICE_NS) {
        slice_ns = EEVDF_MAX_SLICE_NS;
    }

    entity->vruntime = 0;
    entity->deadline = 0;
    entity->slice_ns = slice_ns;
    entity->weight = eevdf_weight_from_nice(nice);
    entity->nice = nice;
    entity->order = 0;
    entity->queued = false;
}

void eevdf_account(struct eevdf_entity *entity, uint64_t delta_ns)
{
    uint64_t delta;

    if (entity == NULL) {
        return;
    }
    delta = eevdf_scaled_delta(delta_ns, entity->weight);
    if (UINT64_MAX - entity->vruntime < delta) {
        entity->vruntime = UINT64_MAX;
    } else {
        entity->vruntime += delta;
    }
}

void eevdf_rearm(struct eevdf_entity *entity)
{
    if (entity == NULL) {
        return;
    }
    entity->deadline = entity->vruntime +
                       eevdf_scaled_delta(entity->slice_ns, entity->weight);
}

bool eevdf_set_parameters(struct eevdf_entity *entity, int nice,
                          uint64_t slice_ns)
{
    if (entity == NULL || !eevdf_nice_valid(nice) ||
        slice_ns < EEVDF_MIN_SLICE_NS || slice_ns > EEVDF_MAX_SLICE_NS) {
        return false;
    }

    entity->nice = nice;
    entity->weight = eevdf_weight_from_nice(nice);
    entity->slice_ns = slice_ns;
    eevdf_rearm(entity);
    return true;
}

bool eevdf_enqueue(struct eevdf_rq *rq, struct eevdf_entity *entity)
{
    if (rq == NULL || entity == NULL || entity->queued ||
        rq->count >= EEVDF_MAX_ENTITIES) {
        return false;
    }

    /*
     * A waking entity cannot claim virtual time it did not receive while it
     * was not runnable. Clamping to min_vruntime bounds its lag.
     */
    if (entity->vruntime < rq->min_vruntime) {
        entity->vruntime = rq->min_vruntime;
    }
    entity->order = rq->next_order++;
    eevdf_rearm(entity);
    rq->tasks[rq->count++] = entity;
    entity->queued = true;
    return true;
}

bool eevdf_dequeue(struct eevdf_rq *rq, struct eevdf_entity *entity)
{
    uint32_t index;

    if (rq == NULL || entity == NULL || rq->count == 0) {
        return false;
    }

    for (index = 0; index < rq->count; index++) {
        if (rq->tasks[index] == entity) {
            for (uint32_t i = index; i + 1u < rq->count; i++) {
                rq->tasks[i] = rq->tasks[i + 1u];
            }
            rq->count--;
            rq->tasks[rq->count] = NULL;
            entity->queued = false;
            return true;
        }
    }
    return false;
}

void eevdf_update_min_vruntime(struct eevdf_rq *rq,
                               const struct eevdf_entity *running)
{
    uint64_t minimum = UINT64_MAX;
    bool found = false;

    if (rq == NULL) {
        return;
    }

    for (uint32_t i = 0; i < rq->count; i++) {
        const struct eevdf_entity *entity = rq->tasks[i];

        if (entity != NULL && entity->vruntime < minimum) {
            minimum = entity->vruntime;
            found = true;
        }
    }
    if (running != NULL && running->vruntime < minimum) {
        minimum = running->vruntime;
        found = true;
    }
    if (found && minimum > rq->min_vruntime) {
        rq->min_vruntime = minimum;
    }
}

bool eevdf_entity_eligible(const struct eevdf_rq *rq,
                           const struct eevdf_entity *entity)
{
    if (rq == NULL || entity == NULL) {
        return false;
    }
    return entity->vruntime <= rq->min_vruntime;
}

static bool eevdf_better_eligible(const struct eevdf_entity *candidate,
                                  const struct eevdf_entity *best)
{
    if (candidate->deadline != best->deadline) {
        return candidate->deadline < best->deadline;
    }
    if (candidate->vruntime != best->vruntime) {
        return candidate->vruntime < best->vruntime;
    }
    return candidate->order < best->order;
}

static bool eevdf_better_any(const struct eevdf_entity *candidate,
                             const struct eevdf_entity *best)
{
    if (candidate->vruntime != best->vruntime) {
        return candidate->vruntime < best->vruntime;
    }
    if (candidate->deadline != best->deadline) {
        return candidate->deadline < best->deadline;
    }
    return candidate->order < best->order;
}

static struct eevdf_entity *eevdf_pick_skip(struct eevdf_rq *rq,
                                            const struct eevdf_entity *skip)
{
    struct eevdf_entity *best_eligible = NULL;
    struct eevdf_entity *best_any = NULL;

    if (rq == NULL) {
        return NULL;
    }

    for (uint32_t i = 0; i < rq->count; i++) {
        struct eevdf_entity *entity = rq->tasks[i];

        if (entity == NULL || entity == skip) {
            continue;
        }
        if (best_any == NULL || eevdf_better_any(entity, best_any)) {
            best_any = entity;
        }
        if (eevdf_entity_eligible(rq, entity) &&
            (best_eligible == NULL ||
             eevdf_better_eligible(entity, best_eligible))) {
            best_eligible = entity;
        }
    }

    return best_eligible != NULL ? best_eligible : best_any;
}

struct eevdf_entity *eevdf_pick(struct eevdf_rq *rq)
{
    return eevdf_pick_skip(rq, NULL);
}

struct eevdf_entity *eevdf_pick_except(struct eevdf_rq *rq,
                                       const struct eevdf_entity *skip)
{
    return eevdf_pick_skip(rq, skip);
}

bool eevdf_preempts(struct eevdf_rq *rq, const struct eevdf_entity *running)
{
    struct eevdf_entity *candidate;

    if (rq == NULL || running == NULL) {
        return false;
    }
    candidate = eevdf_pick(rq);
    if (candidate == NULL) {
        return false;
    }
    if (!eevdf_entity_eligible(rq, running)) {
        return true;
    }
    return candidate->deadline < running->deadline;
}
