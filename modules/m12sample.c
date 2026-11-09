#include <stddef.h>
#include <stdint.h>

#include <uapi/kmod.h>

#include "module_info.h"
#include "module_api.h"

#define SAMPLE_COUNTER64 0x1122334455667788ull
#define SAMPLE_COUNTER32 0x12345678u
#define SAMPLE_COUNTER16 0xabcdu
#define SAMPLE_COUNTER8 0x5au

static volatile uint64_t counter64 = SAMPLE_COUNTER64;
static volatile uint32_t counter32 = SAMPLE_COUNTER32;
static volatile uint16_t counter16 = SAMPLE_COUNTER16;
static volatile uint8_t counter8 = SAMPLE_COUNTER8;
static const char message[] = "m12 sample init";
static const char *const greeting = message;
static volatile uint64_t init_ticks;
static volatile uint64_t init_syscalls;
static volatile uint64_t exit_called;

M12_MODULE_INFO(kmod_info, "m12sample", "1.0",
                "M12 loadable module relocation and lifecycle sample");

int kmod_init(void)
{
    void *allocation;

    kmod_print(message);
    allocation = kmod_alloc(128);
    if (allocation == NULL) {
        return -1;
    }
    kmod_free(allocation);
    init_ticks = kmod_ticks() + 1;
    init_syscalls = kmod_syscalls();
    return 0;
}

void kmod_exit(void)
{
    exit_called = 1;
    kmod_print("m12 sample exit");
}

uint64_t kmod_add(uint64_t left, uint64_t right)
{
    return left + right + counter64;
}

uint64_t kmod_globals(void)
{
    return counter64 ^ ((uint64_t)counter32 << 32) ^
           ((uint64_t)counter16 << 16) ^ counter8;
}

const char *kmod_greeting(void)
{
    return greeting;
}

uint64_t kmod_init_ticks(void)
{
    return init_ticks;
}

uint64_t kmod_init_syscalls(void)
{
    return init_syscalls;
}

uint64_t kmod_exit_called(void)
{
    return exit_called;
}

uint64_t kmod_alloc_roundtrip(void)
{
    uint8_t *buffer = kmod_alloc(128);

    if (buffer == NULL) {
        return 0;
    }
    for (uint32_t i = 0; i < 128; i++) {
        buffer[i] = (uint8_t)(i ^ 0x5au);
    }
    for (uint32_t i = 0; i < 128; i++) {
        if (buffer[i] != (uint8_t)(i ^ 0x5au)) {
            kmod_free(buffer);
            return 0;
        }
    }
    kmod_free(buffer);
    return 0x128u;
}

/*
 * M24 module canary probes. The module objects are built with the same TLS
 * stack-protector flags as the kernel, so these functions read and verify the
 * running thread's guard through %fs:0x28.
 */
uint64_t kmod_stack_probe(uint64_t seed)
{
    volatile uint8_t buffer[64];
    uint64_t sum = 0;

    for (uint32_t i = 0; i < 64; i++) {
        buffer[i] = (uint8_t)(seed + i * 3u);
    }
    for (uint32_t i = 0; i < 64; i++) {
        sum = sum * 131u + buffer[i];
    }
    return sum ^ seed;
}

uint64_t kmod_stack_guard(void)
{
    uint64_t guard;

    __asm__ volatile("movq %%fs:0x28, %0" : "=r"(guard));
    return guard;
}

/*
 * Deliberately corrupt the active canary and return so the compiler's own
 * epilogue triggers __stack_chk_fail. Writing the guard slot is deterministic
 * across compiler layouts, unlike guessing the saved-canary offset. The
 * volatile local array guarantees this function is instrumented.
 */
__attribute__((noinline)) uint64_t kmod_canary_overflow(void)
{
    volatile uint8_t buffer[32];

    buffer[0] = 0x5au;
    __asm__ volatile("movq $0, %%fs:0x28" ::: "memory");
    return buffer[0];
}
