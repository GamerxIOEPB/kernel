#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <app.h>
#include <userlib.h>

#define INIT_EXPECTED_ARGC 1
#define INIT_BAD_POINTER ((const void *)(uintptr_t)0x0000000000dead00ull)
#define INIT_STRESS_ITERATIONS 1000
#define INIT_YIELD_ITERATIONS 10
#define INIT_DATA_MAGIC 0x494e49544d354441ull

/* A file-backed writable global proves the ELF loader mapped a RW segment. */
static volatile uint64_t init_data_marker = INIT_DATA_MAGIC;

static size_t string_length(const char *text)
{
    size_t length = 0;

    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static long write_string(const char *text)
{
    return user_write(UAPI_STDOUT_FILENO, text, string_length(text));
}

int user_main(long argc, char **argv)
{
    if (argc != INIT_EXPECTED_ARGC || argv == NULL || argv[0] == NULL) {
        return 10;
    }
    if (init_data_marker != INIT_DATA_MAGIC) {
        return 11;
    }

    init_data_marker = (uint64_t)(uintptr_t)argv[0];
    if (init_data_marker == 0) {
        return 12;
    }

    if (write_string("init: hello from ring 3\n") < 0) {
        return 12;
    }

    if (user_getpid() != 1) {
        return 13;
    }

    /*
     * The kernel must reject this range without touching it: the address is
     * inside the user canonical range but has no user mapping.
     */
    if (user_write(UAPI_STDOUT_FILENO, INIT_BAD_POINTER, 8) != -UAPI_EFAULT) {
        return 14;
    }
    if (write_string("init: invalid user pointer rejected\n") < 0) {
        return 15;
    }

    for (int i = 0; i < INIT_STRESS_ITERATIONS; i++) {
        if (user_getpid() != 1) {
            return 16;
        }
    }

    for (int i = 0; i < INIT_YIELD_ITERATIONS; i++) {
        if (user_yield() != 0) {
            return 17;
        }
    }

    if (user_gettid() <= 0) {
        return 18;
    }

    if (write_string("init: ring 3 syscall checks passed\n") < 0) {
        return 19;
    }

    return 0;
}
