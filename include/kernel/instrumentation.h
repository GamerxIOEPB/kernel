#ifndef KERNEL_INSTRUMENTATION_H
#define KERNEL_INSTRUMENTATION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/boot.h>
#include <kernel/compiler.h>

/*
 * M37 function-entry coverage. Every kernel and module C translation unit is
 * built with -finstrument-functions. The generated .kfncov table names every
 * C function in the first-pass link, so coverage is tracked by exact function
 * index rather than by a probabilistic hash bucket.
 */
#define INSTRUMENTATION_MAX_FUNCTIONS 8448u
#define INSTRUMENTATION_HASH_CAPACITY 16384u
#define INSTRUMENTATION_CACHE_SIZE 64u
#define INSTRUMENTATION_MAX_MODULES 16u
#define INSTRUMENTATION_MODULE_BITS 2048u
#define INSTRUMENTATION_MODULE_NAME_MAX 32u

struct instrumentation_cpu_stats {
    uint64_t entries;
    uint64_t exits;
    uint64_t covered;
    uint64_t new_functions;
    uint64_t suppressed;
};

struct instrumentation_module_stats {
    bool registered;
    char name[INSTRUMENTATION_MODULE_NAME_MAX];
    uint64_t covered;
    uint64_t entries;
    uint64_t text_start;
    uint64_t text_end;
};

bool instrumentation_init(void);
void instrumentation_report(void);

uint64_t instrumentation_function_count(void);
uint64_t instrumentation_covered_total(void);
bool instrumentation_function_covered(uintptr_t address);
bool instrumentation_symbol_covered(const char *name);
bool instrumentation_module_stats(const char *name,
                                  struct instrumentation_module_stats *stats);
uint32_t instrumentation_module_count(void);

bool instrumentation_cpu_stats(uint32_t cpu,
                               struct instrumentation_cpu_stats *stats);
uint32_t instrumentation_initialized_cpus(void);

bool instrumentation_prologue(uintptr_t address, bool *endbr, bool *canary);
bool instrumentation_recursion_probe(uint32_t *cpu, uint64_t *suppressed_before,
                                     uint64_t *suppressed_after);

void instrumentation_register_module(const char *name, uintptr_t start,
                                     uintptr_t end);
void instrumentation_unregister_module(const char *name);

/*
 * The compiler-generated entry hooks are assembly stubs that carry ENDBR64
 * and tail-call these C bodies. The bodies must never call another instrumented
 * function and must not read %fs:0x28 before stack_protector_init() has
 * installed the bootstrap guard.
 */
void instrumentation_callback_enter(void *this_fn, void *call_site)
    KERNEL_NO_INSTRUMENT KERNEL_NO_STACK_PROTECTOR;
void instrumentation_callback_exit(void *this_fn, void *call_site)
    KERNEL_NO_INSTRUMENT KERNEL_NO_STACK_PROTECTOR;

#endif /* KERNEL_INSTRUMENTATION_H */
