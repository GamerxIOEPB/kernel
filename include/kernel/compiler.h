#ifndef KERNEL_COMPILER_H
#define KERNEL_COMPILER_H

#define KERNEL_NORETURN      __attribute__((noreturn))
#define KERNEL_USED          __attribute__((used))
#define KERNEL_UNUSED        __attribute__((unused))
#define KERNEL_PACKED        __attribute__((packed))
#define KERNEL_ALIGNED(n)    __attribute__((aligned(n)))
#define KERNEL_SECTION(s)    __attribute__((section(s)))
#define KERNEL_PRINTF(a, b)  __attribute__((format(printf, a, b)))
#define KERNEL_FALLTHROUGH   __attribute__((fallthrough))
#define KERNEL_UNREACHABLE() __builtin_unreachable()

#define KERNEL_ALWAYS_INLINE static inline __attribute__((always_inline))
#define KERNEL_NOINLINE      __attribute__((noinline))
#define KERNEL_NO_STACK_PROTECTOR __attribute__((no_stack_protector))
#define KERNEL_NO_INSTRUMENT __attribute__((no_instrument_function))

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

#define container_of(ptr, type, member) \
    ((type *)((char *)(ptr) - offsetof(type, member)))

#define KERNEL_MIN(a, b) ((a) < (b) ? (a) : (b))
#define KERNEL_MAX(a, b) ((a) > (b) ? (a) : (b))

#endif /* KERNEL_COMPILER_H */
