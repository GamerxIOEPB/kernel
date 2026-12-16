#ifndef KERNEL_FUZZ_H
#define KERNEL_FUZZ_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/fuzz.h>

#include <kernel/compiler.h>

struct user_process;

#define FUZZ_EDGESET_WORDS 64u
#define FUZZ_EDGESET_BITS (FUZZ_EDGESET_WORDS * 64u)
#define FUZZ_TRIAGE_LINE_MAX 192u
#define FUZZ_DRIVER_PATH "/bin/fuzz"
#define FUZZ_CORPUS_PATH "/etc/fuzz/corpus"
#define FUZZ_DRIVER_WAIT_SECONDS 300u

struct fuzz_corpus_view {
    const uint8_t *data;
    size_t size;
    bool ready;
    uint32_t entry_count;
    uint32_t flags;
    uint64_t seed;
    uint32_t max_inputs;
    uint32_t max_mutations;
    uint32_t max_input_size;
    uint32_t checksum;
};

struct fuzz_corpus_entry_view {
    uint16_t kind;
    uint16_t flags;
    const uint8_t *data;
    uint32_t length;
};

struct fuzz_feedback {
    bool active;
    uint64_t generation;
    uint64_t unique_edges;
    uint64_t bitmap_checksum;
};

struct fuzz_edgeset {
    uint64_t words[FUZZ_EDGESET_WORDS];
    uint32_t count;
};

struct fuzz_watchdog {
    uint64_t start_tsc;
    uint64_t deadline_tsc;
    uint32_t timeout_ms;
    bool armed;
    bool expired;
    uint32_t checks;
};

enum fuzz_crash_kind {
    FUZZ_CRASH_PANIC = 0,
    FUZZ_CRASH_FAULT = 1,
    FUZZ_CRASH_TIMEOUT = 2,
    FUZZ_CRASH_SYNTHETIC = 3,
};

struct fuzz_triage_result {
    uint32_t kind;
    uint32_t original_size;
    uint32_t minimized_size;
    uint64_t checksum;
};

/* Allocate and publish the fixed coverage view. No-op outside FUZZ=1. */
bool fuzz_init(void);

/* Called by the trace-pc collector for every first-seen global edge. */
void fuzz_coverage_note_edge(uint64_t from, uint64_t to, uint32_t mixed);

/* Map the read-only view into one user process. */
bool fuzz_map_view(struct user_process *process);

bool fuzz_view_active(void);
bool fuzz_feedback_snapshot(struct fuzz_feedback *feedback);
bool fuzz_feedback_retain(const struct fuzz_feedback *before,
                          const struct fuzz_feedback *after);

/* Bounded, versioned corpus parsing shared with the host generator. */
bool fuzz_corpus_parse(const void *data, size_t size,
                       struct fuzz_corpus_view *corpus);
bool fuzz_corpus_entry(const struct fuzz_corpus_view *corpus, uint32_t index,
                       struct fuzz_corpus_entry_view *entry);
const char *fuzz_corpus_error(void);

/*
 * Replay a parser seed through the same in-kernel validator the syscall or
 * loader path uses. Returns false only for an unsupported kind or missing
 * subsystem; *accepted records the validator decision.
 */
bool fuzz_parser_probe(uint16_t kind, const uint8_t *data, size_t size,
                       bool *accepted);

/* Deterministic mutation; the host runner implements the same sequence. */
uint64_t fuzz_rng_next(uint64_t *state);
size_t fuzz_mutate(uint64_t *state, const struct fuzz_corpus_view *corpus,
                   uint32_t parent, uint8_t *output, size_t capacity);

/* Software edge set used by the deterministic replay check. */
bool fuzz_edgeset_add(struct fuzz_edgeset *set, uint64_t from, uint64_t to);
uint64_t fuzz_edgeset_checksum(const struct fuzz_edgeset *set);

/* Deadline watchdog for bounded inputs. */
bool fuzz_watchdog_arm(struct fuzz_watchdog *watchdog, uint32_t timeout_ms);
bool fuzz_watchdog_check(struct fuzz_watchdog *watchdog);

/* Crash classification and deterministic minimization. */
const char *fuzz_crash_kind_name(uint32_t kind);
bool fuzz_triage_minimize(const uint8_t *input, size_t size, uint32_t kind,
                          struct fuzz_triage_result *result,
                          uint8_t *minimized, size_t capacity);
bool fuzz_triage_format(const struct fuzz_triage_result *result,
                        const uint8_t *minimized, size_t size, char *line,
                        size_t capacity);

/*
 * Boot protocol: a FUZZ=1 self-test image diverts to /bin/fuzz after the
 * kernel tests pass. A non-FUZZ image rejects an explicit "fuzz=1" token.
 */
bool fuzz_boot_requested(void);
KERNEL_NORETURN void fuzz_boot_user(void);

#endif /* KERNEL_FUZZ_H */
