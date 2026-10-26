#ifndef _STDDEF_H
#define _STDDEF_H

typedef __SIZE_TYPE__ size_t;
typedef __PTRDIFF_TYPE__ ptrdiff_t;
typedef __WCHAR_TYPE__ wchar_t;

#ifndef NULL
#define NULL ((void *)0)
#endif

#define offsetof(type, member) __builtin_offsetof(type, member)

/*
 * The largest scalar alignment available to the kernel. The kernel does not
 * rely on max_align_t for allocation alignment; kmalloc alignment is defined
 * separately by the heap implementation.
 */
typedef struct {
    long long __ll;
    double __d;
} max_align_t;

#endif /* _STDDEF_H */
