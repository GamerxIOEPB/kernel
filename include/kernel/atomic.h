#ifndef KERNEL_ATOMIC_H
#define KERNEL_ATOMIC_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Small wrappers around the compiler's atomic builtins. Every wrapper states
 * the memory ordering it provides so call sites do not have to repeat the
 * builtin spelling. The kernel only targets x86-64, where naturally aligned
 * 32-bit and 64-bit operations are atomic.
 */
#define atomic_load_acquire(pointer) \
    __atomic_load_n((pointer), __ATOMIC_ACQUIRE)
#define atomic_load_relaxed(pointer) \
    __atomic_load_n((pointer), __ATOMIC_RELAXED)
#define atomic_store_release(pointer, value) \
    __atomic_store_n((pointer), (value), __ATOMIC_RELEASE)
#define atomic_store_relaxed(pointer, value) \
    __atomic_store_n((pointer), (value), __ATOMIC_RELAXED)
#define atomic_exchange_acquire(pointer, value) \
    __atomic_exchange_n((pointer), (value), __ATOMIC_ACQUIRE)
#define atomic_fetch_add(pointer, value) \
    __atomic_fetch_add((pointer), (value), __ATOMIC_SEQ_CST)
#define atomic_fetch_sub(pointer, value) \
    __atomic_fetch_sub((pointer), (value), __ATOMIC_SEQ_CST)
#define atomic_add(pointer, value) \
    __atomic_add_fetch((pointer), (value), __ATOMIC_SEQ_CST)
#define atomic_sub(pointer, value) \
    __atomic_sub_fetch((pointer), (value), __ATOMIC_SEQ_CST)
#define atomic_compare_exchange(pointer, expected, desired) \
    __atomic_compare_exchange_n((pointer), (expected), (desired), false, \
                                __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)
#define atomic_fetch_or(pointer, value) \
    __atomic_fetch_or((pointer), (value), __ATOMIC_SEQ_CST)
#define atomic_fetch_and(pointer, value) \
    __atomic_fetch_and((pointer), (value), __ATOMIC_SEQ_CST)
#define atomic_thread_fence_release() \
    __atomic_thread_fence(__ATOMIC_RELEASE)
#define atomic_thread_fence_acquire() \
    __atomic_thread_fence(__ATOMIC_ACQUIRE)
#define atomic_thread_fence_full() \
    __atomic_thread_fence(__ATOMIC_SEQ_CST)

#endif /* KERNEL_ATOMIC_H */
