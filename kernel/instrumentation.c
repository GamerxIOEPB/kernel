#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/cpu.h>
#include <kernel/instrumentation.h>
#include <kernel/io.h>
#include <kernel/log.h>
#include <kernel/percpu.h>
#include <kernel/spinlock.h>
#include <kernel/string.h>
#include <kernel/symbols.h>

#define KFncov_MAGIC 0x4D3337464E435631ull

struct kfncov_header {
    uint64_t magic;
    uint64_t link_base;
    uint64_t count;
    uint64_t addresses[];
};

struct instrumentation_cpu {
    uint64_t entries;
    uint64_t exits;
    uint64_t new_functions;
    uint64_t suppressed;
    uintptr_t cache_address[INSTRUMENTATION_CACHE_SIZE];
    uint32_t cache_index[INSTRUMENTATION_CACHE_SIZE];
    uint8_t in_callback;
};

struct instrumentation_module {
    bool used;
    bool active;
    char name[INSTRUMENTATION_MODULE_NAME_MAX];
    uintptr_t start;
    uintptr_t end;
    uint64_t entries;
    uint64_t covered;
    uint64_t bits[INSTRUMENTATION_MODULE_BITS / 64u];
};

extern char __kfncov_start[];
extern char __kfncov_end[];
extern char __kernel_start[];

/*
 * These two helpers are externally visible so the host audit can treat them
 * as indirect-branch targets and verify they carry ENDBR64. They are not part
 * of the public instrumentation API and are not exported to modules.
 */
uint32_t instrumentation_function_lookup(uintptr_t address)
    KERNEL_NO_INSTRUMENT;
void instrumentation_record_enter(uintptr_t address)
    KERNEL_NO_INSTRUMENT KERNEL_NO_STACK_PROTECTOR;

static uintptr_t function_keys[INSTRUMENTATION_HASH_CAPACITY];
static uint32_t function_values[INSTRUMENTATION_HASH_CAPACITY];
static uint64_t coverage_bits[INSTRUMENTATION_MAX_FUNCTIONS / 64u];
static uint64_t cpu_coverage_bits[KERNEL_MAX_CPUS]
                                 [INSTRUMENTATION_MAX_FUNCTIONS / 64u];
static struct instrumentation_cpu cpu_state[KERNEL_MAX_CPUS];
static struct instrumentation_module modules[INSTRUMENTATION_MAX_MODULES];
static struct spinlock module_lock = SPINLOCK_INITIALIZER;
static uint64_t function_count;
static uint64_t covered_total;
static uint32_t initialized_cpus;
static bool instrumentation_ready;

static inline __attribute__((always_inline, no_instrument_function,
                              no_stack_protector))
uint32_t callback_cpu(void)
{
    struct percpu *self;

    __asm__ volatile("movq %%gs:0, %0" : "=r"(self));
    if (self != NULL && self->index < KERNEL_MAX_CPUS) {
        return self->index;
    }
    return 0;
}

static inline __attribute__((no_instrument_function))
uint32_t function_hash(uintptr_t address)
{
    uint64_t mixed = (uint64_t)(address >> 4) * 0x9E3779B97F4A7C15ull;

    return (uint32_t)mixed & (INSTRUMENTATION_HASH_CAPACITY - 1u);
}

uint32_t instrumentation_function_lookup(uintptr_t address)
{
    uint32_t slot = function_hash(address);

    for (uint32_t probe = 0; probe < INSTRUMENTATION_HASH_CAPACITY; probe++) {
        uintptr_t key = __atomic_load_n(&function_keys[slot], __ATOMIC_ACQUIRE);

        if (key == 0u) {
            return UINT32_MAX;
        }
        if (key == address) {
            return function_values[slot];
        }
        slot = (slot + 1u) & (INSTRUMENTATION_HASH_CAPACITY - 1u);
    }
    return UINT32_MAX;
}

static __attribute__((no_instrument_function))
bool mark_function(uint32_t cpu, uint32_t index)
{
    uint64_t mask = 1ull << (index & 63u);
    uint32_t word = index >> 6;
    uint64_t old_cpu =
        __atomic_fetch_or(&cpu_coverage_bits[cpu][word], mask, __ATOMIC_RELAXED);
    uint64_t old_global =
        __atomic_fetch_or(&coverage_bits[word], mask, __ATOMIC_RELAXED);

    if ((old_cpu & mask) == 0u) {
        __atomic_add_fetch(&cpu_state[cpu].new_functions, 1u, __ATOMIC_RELAXED);
    }
    if ((old_global & mask) == 0u) {
        __atomic_add_fetch(&covered_total, 1u, __ATOMIC_RELAXED);
        return true;
    }
    return false;
}

static __attribute__((no_instrument_function))
void record_kernel_function(uint32_t cpu, uintptr_t address)
{
    uint32_t cache_slot =
        (uint32_t)((address >> 4) & (INSTRUMENTATION_CACHE_SIZE - 1u));
    uint32_t index = UINT32_MAX;

    if (cpu_state[cpu].cache_address[cache_slot] == address) {
        index = cpu_state[cpu].cache_index[cache_slot];
    } else {
        index = instrumentation_function_lookup(address);
        if (index != UINT32_MAX) {
            cpu_state[cpu].cache_address[cache_slot] = address;
            cpu_state[cpu].cache_index[cache_slot] = index;
        }
    }
    if (index != UINT32_MAX && index < function_count) {
        (void)mark_function(cpu, index);
    }
}

static __attribute__((no_instrument_function))
void record_module_function(uint32_t cpu, uintptr_t address)
{
    (void)cpu;
    for (uint32_t i = 0; i < INSTRUMENTATION_MAX_MODULES; i++) {
        struct instrumentation_module *module = &modules[i];

        if (!__atomic_load_n(&module->active, __ATOMIC_ACQUIRE)) {
            continue;
        }
        if (address < module->start || address >= module->end) {
            continue;
        }
        uint32_t bit =
            (uint32_t)((address >> 4) & (INSTRUMENTATION_MODULE_BITS - 1u));
        uint64_t mask = 1ull << (bit & 63u);
        uint64_t old =
            __atomic_fetch_or(&module->bits[bit >> 6], mask, __ATOMIC_RELAXED);

        __atomic_add_fetch(&module->entries, 1u, __ATOMIC_RELAXED);
        if ((old & mask) == 0u) {
            __atomic_add_fetch(&module->covered, 1u, __ATOMIC_RELAXED);
        }
        return;
    }
}

void instrumentation_record_enter(uintptr_t address)
{
    if (!__atomic_load_n(&instrumentation_ready, __ATOMIC_RELAXED)) {
        return;
    }

    uint32_t cpu = callback_cpu();
    struct instrumentation_cpu *state = &cpu_state[cpu];

    if (state->in_callback != 0u) {
        __atomic_add_fetch(&state->suppressed, 1u, __ATOMIC_RELAXED);
        return;
    }

    state->in_callback = 1u;
    __atomic_add_fetch(&state->entries, 1u, __ATOMIC_RELAXED);
    record_kernel_function(cpu, address);
    record_module_function(cpu, address);
    state->in_callback = 0u;
}

void instrumentation_callback_enter(void *this_fn, void *call_site)
{
    (void)call_site;
    instrumentation_record_enter((uintptr_t)this_fn);
}

void instrumentation_callback_exit(void *this_fn, void *call_site)
{
    (void)this_fn;
    (void)call_site;
    if (!__atomic_load_n(&instrumentation_ready, __ATOMIC_RELAXED)) {
        return;
    }
    uint32_t cpu = callback_cpu();

    __atomic_add_fetch(&cpu_state[cpu].exits, 1u, __ATOMIC_RELAXED);
}

bool instrumentation_init(void)
{
    const struct kfncov_header *header =
        (const struct kfncov_header *)__kfncov_start;
    size_t region_size = (size_t)(__kfncov_end - __kfncov_start);

    instrumentation_ready = false;
    if (region_size < sizeof(struct kfncov_header) ||
        header->magic != KFncov_MAGIC ||
        header->count == 0u ||
        header->count > INSTRUMENTATION_MAX_FUNCTIONS ||
        header->count >
            (region_size - sizeof(struct kfncov_header)) / sizeof(uint64_t)) {
        return false;
    }

    uintptr_t runtime_start = (uintptr_t)__kernel_start;
    intptr_t bias = (intptr_t)(runtime_start - (uintptr_t)header->link_base);

    function_count = header->count;
    covered_total = 0;
    memset(function_keys, 0, sizeof(function_keys));
    memset(function_values, 0, sizeof(function_values));
    memset(coverage_bits, 0, sizeof(coverage_bits));
    memset(cpu_coverage_bits, 0, sizeof(cpu_coverage_bits));
    memset(cpu_state, 0, sizeof(cpu_state));

    uint64_t inserted = 0;

    for (uint64_t i = 0; i < function_count; i++) {
        uintptr_t address = (uintptr_t)(header->addresses[i] + (uint64_t)bias);
        uint32_t slot = function_hash(address);

        for (uint32_t probe = 0; probe < INSTRUMENTATION_HASH_CAPACITY;
             probe++) {
            if (function_keys[slot] == 0u) {
                function_keys[slot] = address;
                function_values[slot] = (uint32_t)i;
                inserted++;
                break;
            }
            if (function_keys[slot] == address) {
                break;
            }
            slot = (slot + 1u) & (INSTRUMENTATION_HASH_CAPACITY - 1u);
        }
    }
    if (inserted == 0u) {
        return false;
    }
    function_count = inserted;

    initialized_cpus = percpu_cpu_count();
    if (initialized_cpus == 0u || initialized_cpus > KERNEL_MAX_CPUS) {
        return false;
    }

    __atomic_store_n(&instrumentation_ready, true, __ATOMIC_RELEASE);
    return true;
}

void instrumentation_report(void)
{
    uint64_t entries = 0;
    uint64_t exits = 0;

    for (uint32_t cpu = 0; cpu < initialized_cpus; cpu++) {
        entries += __atomic_load_n(&cpu_state[cpu].entries, __ATOMIC_RELAXED);
        exits += __atomic_load_n(&cpu_state[cpu].exits, __ATOMIC_RELAXED);
    }
    pr_info("instrumentation: functions=%llu covered=%llu modules=%u cpus=%u entries=%llu",
            (unsigned long long)function_count,
            (unsigned long long)__atomic_load_n(&covered_total,
                                                __ATOMIC_RELAXED),
            (unsigned int)instrumentation_module_count(),
            (unsigned int)initialized_cpus,
            (unsigned long long)entries + exits);
}

uint64_t instrumentation_function_count(void)
{
    return function_count;
}

uint64_t instrumentation_covered_total(void)
{
    return __atomic_load_n(&covered_total, __ATOMIC_RELAXED);
}

bool instrumentation_function_covered(uintptr_t address)
{
    uint32_t index = instrumentation_function_lookup(address);

    if (index == UINT32_MAX || index >= function_count) {
        return false;
    }
    return (__atomic_load_n(&coverage_bits[index >> 6], __ATOMIC_RELAXED) &
            (1ull << (index & 63u))) != 0u;
}

bool instrumentation_symbol_covered(const char *name)
{
    uint64_t address;

    if (name == NULL || !symbols_find(name, &address)) {
        return false;
    }
    return instrumentation_function_covered((uintptr_t)address);
}

uint32_t instrumentation_module_count(void)
{
    uint32_t count = 0;

    for (uint32_t i = 0; i < INSTRUMENTATION_MAX_MODULES; i++) {
        if (__atomic_load_n(&modules[i].active, __ATOMIC_ACQUIRE)) {
            count++;
        }
    }
    return count;
}

bool instrumentation_module_stats(const char *name,
                                  struct instrumentation_module_stats *stats)
{
    if (name == NULL || stats == NULL) {
        return false;
    }
    for (uint32_t i = 0; i < INSTRUMENTATION_MAX_MODULES; i++) {
        struct instrumentation_module *module = &modules[i];

        if (!__atomic_load_n(&module->active, __ATOMIC_ACQUIRE)) {
            continue;
        }
        if (strcmp(module->name, name) != 0) {
            continue;
        }
        stats->registered = true;
        strlcpy(stats->name, module->name, sizeof(stats->name));
        stats->covered =
            __atomic_load_n(&module->covered, __ATOMIC_RELAXED);
        stats->entries = __atomic_load_n(&module->entries, __ATOMIC_RELAXED);
        stats->text_start = module->start;
        stats->text_end = module->end;
        return true;
    }
    return false;
}

static inline __attribute__((no_instrument_function))
uint32_t popcount64(uint64_t value)
{
    value = value - ((value >> 1) & 0x5555555555555555ull);
    value = (value & 0x3333333333333333ull) +
            ((value >> 2) & 0x3333333333333333ull);
    value = (value + (value >> 4)) & 0x0f0f0f0f0f0f0f0full;
    return (uint32_t)((value * 0x0101010101010101ull) >> 56);
}

bool instrumentation_cpu_stats(uint32_t cpu,
                               struct instrumentation_cpu_stats *stats)
{
    if (stats == NULL || cpu >= initialized_cpus) {
        return false;
    }

    stats->entries = __atomic_load_n(&cpu_state[cpu].entries, __ATOMIC_RELAXED);
    stats->exits = __atomic_load_n(&cpu_state[cpu].exits, __ATOMIC_RELAXED);
    stats->new_functions =
        __atomic_load_n(&cpu_state[cpu].new_functions, __ATOMIC_RELAXED);
    stats->suppressed =
        __atomic_load_n(&cpu_state[cpu].suppressed, __ATOMIC_RELAXED);
    stats->covered = 0;
    for (uint32_t i = 0; i < INSTRUMENTATION_MAX_FUNCTIONS / 64u; i++) {
        stats->covered += popcount64(cpu_coverage_bits[cpu][i]);
    }
    return true;
}

uint32_t instrumentation_initialized_cpus(void)
{
    return initialized_cpus;
}

bool instrumentation_prologue(uintptr_t address, bool *endbr, bool *canary)
{
    const uint8_t *bytes = (const uint8_t *)address;

    if (bytes == NULL) {
        return false;
    }
    if (endbr != NULL) {
        *endbr = bytes[0] == 0xf3u && bytes[1] == 0x0fu &&
                 bytes[2] == 0x1eu && bytes[3] == 0xfau;
    }
    if (canary != NULL) {
        bool found = false;

        /*
         * Match the TLS load `mov %fs:0x28, %reg` in any destination
         * register. GCC encodes the absolute TLS address with a SIB byte:
         * 64 [REX] 8b <modrm mod=00 rm=100> 25 28 00 00 00.
         */
        for (uint32_t i = 0; i + 7u < 64u; i++) {
            uint32_t j = i + 1u;

            if (bytes[i] == 0xc3u || bytes[i] == 0xccu) {
                break;
            }
            if (bytes[i] != 0x64u) {
                continue;
            }
            if (bytes[j] >= 0x40u && bytes[j] <= 0x4fu) {
                j++;
            }
            if (bytes[j] != 0x8bu || (bytes[j + 1u] & 0xc7u) != 0x04u ||
                bytes[j + 2u] != 0x25u) {
                continue;
            }
            if (bytes[j + 3u] == 0x28u && bytes[j + 4u] == 0x00u &&
                bytes[j + 5u] == 0x00u && bytes[j + 6u] == 0x00u) {
                found = true;
                break;
            }
        }
        *canary = found;
    }
    return true;
}

bool instrumentation_recursion_probe(uint32_t *cpu, uint64_t *suppressed_before,
                                     uint64_t *suppressed_after)
{
    uint32_t index = 0;
    struct percpu *self = percpu_current_or_bsp();

    if (self != NULL && self->index < KERNEL_MAX_CPUS) {
        index = self->index;
    }
    if (index >= initialized_cpus) {
        return false;
    }

    /*
     * The probe holds in_callback set across an explicit entry callback. Keep
     * an interrupt from running instrumented handlers in that window, which
     * would add unrelated suppressions and make the probe timing-dependent.
     */
    uint64_t flags = cpu_read_rflags();

    interrupts_disable();
    uint64_t before =
        __atomic_load_n(&cpu_state[index].suppressed, __ATOMIC_RELAXED);
    cpu_state[index].in_callback = 1u;
    instrumentation_callback_enter((void *)(uintptr_t)instrumentation_callback_enter, NULL);
    cpu_state[index].in_callback = 0u;
    uint64_t after =
        __atomic_load_n(&cpu_state[index].suppressed, __ATOMIC_RELAXED);
    if ((flags & (1ull << 9)) != 0) {
        interrupts_enable();
    }

    if (cpu != NULL) {
        *cpu = index;
    }
    if (suppressed_before != NULL) {
        *suppressed_before = before;
    }
    if (suppressed_after != NULL) {
        *suppressed_after = after;
    }
    return after == before + 1u;
}

void instrumentation_register_module(const char *name, uintptr_t start,
                                     uintptr_t end)
{
    if (name == NULL || start >= end) {
        return;
    }

    spinlock_lock(&module_lock);
    struct instrumentation_module *target = NULL;

    for (uint32_t i = 0; i < INSTRUMENTATION_MAX_MODULES; i++) {
        if (!modules[i].used) {
            if (target == NULL) {
                target = &modules[i];
            }
            continue;
        }
        if (strcmp(modules[i].name, name) == 0) {
            target = &modules[i];
            break;
        }
    }
    if (target == NULL) {
        spinlock_unlock(&module_lock);
        return;
    }

    target->active = false;
    target->used = true;
    target->start = start;
    target->end = end;
    target->entries = 0;
    target->covered = 0;
    memset(target->bits, 0, sizeof(target->bits));
    strlcpy(target->name, name, sizeof(target->name));
    __atomic_store_n(&target->active, true, __ATOMIC_RELEASE);
    spinlock_unlock(&module_lock);
}

void instrumentation_unregister_module(const char *name)
{
    if (name == NULL) {
        return;
    }

    spinlock_lock(&module_lock);
    for (uint32_t i = 0; i < INSTRUMENTATION_MAX_MODULES; i++) {
        if (modules[i].used && strcmp(modules[i].name, name) == 0) {
            __atomic_store_n(&modules[i].active, false, __ATOMIC_RELEASE);
            modules[i].used = false;
            break;
        }
    }
    spinlock_unlock(&module_lock);
}
