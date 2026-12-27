#ifndef FUZZPROTO_H
#define FUZZPROTO_H

#include <stddef.h>
#include <stdint.h>

/*
 * Shared protocol between the supervisor (PID 1), the per-batch runner child,
 * and the host orchestrator that parses the serial log.
 *
 * Determinism contract: an operation is a pure function of (seed, index). The
 * supervisor never consumes random state sequentially, so the host can ask for
 * any [start, start+count) window and get exactly the operations that a full
 * campaign would have executed at those indices. Bisection relies on this.
 */

/*
 * Batches are capped by fork cost, not by syscall cost: one supervisor fork
 * plus reap costs about 0.25 s while a syscall costs microseconds. A 256-op
 * batch keeps panic windows small enough to bisect in ~8 boots.
 */
#define FZ_BATCH_MAX 256u

/* Per-syscall accounting slots (one per syscall number we track). */
#define FZ_SYS_SLOTS 96u
#define FZ_COUNT_DEFAULT 2000ull
#define FZ_SEED_DEFAULT 1ull

/*
 * Fixed user virtual addresses so findings print canonical constants.
 * They must fall inside the kernel's user mmap window
 * [VM_MMAP_BASE 0x1000000000, VM_MMAP_LIMIT 0x7000000000), otherwise a fixed
 * mapping is refused. The shared status page is the first mmap and lands at
 * VM_MMAP_BASE itself, so the arena starts 2 GiB higher.
 */
#define FZ_ARENA_BASE 0x0000001080000000ull
#define FZ_ARENA_SIZE 4096ull
#define FZ_SANDBOX_BASE 0x0000001080001000ull
#define FZ_SANDBOX_SIZE 0x40000ull

/* Classic poison addresses: mapped RO, unmapped, and non-canonical. */
#define FZ_GUARD_ADDR 0x600000ull
#define FZ_UNMAPPED_TIB 0x0000100000000000ull
#define FZ_UNMAPPED_4G 0x0000000100000000ull
#define FZ_NONCANONICAL 0x0000800000000000ull

#define FZ_STRING_SLOTS 24u
#define FZ_STRING_BYTES 1024u
#define FZ_STRUCT_OFFSET 2048u
#define FZ_SOCKADDR_OFFSET 2560u

/*
 * M49 shared-thread fixtures. The futex word starts zeroed so a FUTEX_WAIT
 * with value 0 takes the wait path and returns after the short timeout; the
 * join word is the CLONE_CHILD_CLEARTID target; the tid word is the
 * set_tid_address target.
 */
#define FZ_FUTEX_OFFSET 3072u
#define FZ_JOIN_OFFSET 3076u
#define FZ_TID_OFFSET 3080u
#define FZ_SIGMASK_OFFSET 3088u

/*
 * Clone stacks live above the mprotect and munmap sandbox ranges so a
 * destructive operation cannot unmap the stack a later clone needs.
 */
#define FZ_CLONE_STACK_OFFSET 0x30000ull
#define FZ_CLONE_STACK_SIZE 0x8000ull

/*
 * kill() needs the caller's pid to exercise delivery without risking PID 1.
 * The generator emits this sentinel; the runner substitutes getpid() before
 * the syscall. It is deliberately outside the valid positive-pid range.
 */
#define FZ_KILL_SELF 0x46555a5aull

struct fuzz_config {
    uint64_t seed;
    uint64_t start;
    uint64_t count;
    uint32_t batch;
    uint32_t aggressive;
};

struct fuzz_op {
    uint32_t nr;
    uint32_t pad;
    uint64_t args[6];
};

/* One page, writable, must be small enough to survive as a single mapping. */
struct fuzz_shared {
    uint64_t magic;
    uint64_t base;      /* first absolute op index of the current batch */
    uint64_t count;     /* number of ops in the current batch */
    uint64_t progress;  /* ops entered so far in this batch */
    uint64_t op_index;  /* absolute index of the op in flight */
    uint64_t op_nr;     /* syscall number of the op in flight */
    uint64_t op_args[6];
    int64_t op_ret;     /* return value once the op returned */
    uint64_t runner_pid;
    /* Per-syscall cost accounting, so a slow campaign can be explained. */
    uint64_t calls[FZ_SYS_SLOTS];
    uint64_t cycles[FZ_SYS_SLOTS];
};

#define FZ_SHARED_MAGIC 0x46555a5a53484152ull /* "FUZZSHAR" */

struct fz_arena {
    uintptr_t arena;
    uintptr_t sandbox;
};

/* splitmix64 finalizer: identical inputs always produce identical outputs. */
static inline uint64_t fz_mix(uint64_t value)
{
    value ^= value >> 30;
    value *= 0xbf58476d1ce4e5b9ull;
    value ^= value >> 27;
    value *= 0x94d049bb133111ebull;
    value ^= value >> 31;
    return value;
}

/* Eight independent draws for one absolute op index. */
static inline void fz_rand_block(uint64_t seed, uint64_t index, uint64_t out[8])
{
    uint64_t state = seed ^ (index * 0x9e3779b97f4a7c15ull);

    for (uint32_t i = 0; i < 8u; i++) {
        state += 0x9e3779b97f4a7c15ull;
        out[i] = fz_mix(state);
    }
}

/* Implemented by fuzzops.c: turns (seed, index) into a concrete syscall. */
void fuzz_shape(uint64_t seed, uint64_t index, const struct fz_arena *arena,
                uint32_t aggressive, struct fuzz_op *op);

/* Fills the fixed arena with string and buffer fixtures. */
void fuzz_arena_init(const struct fz_arena *arena);

/*
 * Empty signal handler installed by the supervisor before the first batch.
 * Fuzzed kill() calls that target the runner therefore exercise delivery
 * without ending the batch; fuzzed sigaction() can still replace it.
 */
void fuzz_signal_handler(int signal);

#endif /* FUZZPROTO_H */
