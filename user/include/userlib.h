#ifndef USER_LIB_H
#define USER_LIB_H

#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

static inline long user_syscall6(long number, long arg1, long arg2, long arg3,
                                 long arg4, long arg5, long arg6)
{
    register long r10 __asm__("r10") = arg4;
    register long r8 __asm__("r8") = arg5;
    register long r9 __asm__("r9") = arg6;
    long result;

    __asm__ volatile("syscall"
                     : "=a"(result)
                     : "a"(number), "D"(arg1), "S"(arg2), "d"(arg3),
                       "r"(r10), "r"(r8), "r"(r9)
                     : "rcx", "r11", "memory");
    return result;
}

static inline long user_write(int fd, const void *buffer, size_t length)
{
    return user_syscall6(UAPI_SYS_WRITE, fd, (long)(uintptr_t)buffer,
                         (long)length, 0, 0, 0);
}

static inline long user_getpid(void)
{
    return user_syscall6(UAPI_SYS_GETPID, 0, 0, 0, 0, 0, 0);
}

static inline long user_gettid(void)
{
    return user_syscall6(UAPI_SYS_GETTID, 0, 0, 0, 0, 0, 0);
}

static inline long user_yield(void)
{
    return user_syscall6(UAPI_SYS_YIELD, 0, 0, 0, 0, 0, 0);
}

static inline void *user_mmap(void *address, size_t length, int prot,
                              int flags, int fd, long offset)
{
    long result = user_syscall6(UAPI_SYS_MMAP, (long)(uintptr_t)address,
                                (long)length, prot, flags, fd, offset);

    if (result < 0) {
        return UAPI_MAP_FAILED;
    }
    return (void *)(uintptr_t)result;
}

static inline long user_munmap(void *address, size_t length)
{
    return user_syscall6(UAPI_SYS_MUNMAP, (long)(uintptr_t)address,
                         (long)length, 0, 0, 0, 0);
}

static inline long user_mprotect(void *address, size_t length, int prot)
{
    return user_syscall6(UAPI_SYS_MPROTECT, (long)(uintptr_t)address,
                         (long)length, prot, 0, 0, 0);
}

static inline long user_fork(void)
{
    return user_syscall6(UAPI_SYS_FORK, 0, 0, 0, 0, 0, 0);
}

static inline long user_waitpid(long pid, int *status, int options)
{
    return user_syscall6(UAPI_SYS_WAITPID, pid, (long)(uintptr_t)status,
                         options, 0, 0, 0);
}

static inline long user_memfd_create(const char *name, size_t size)
{
    return user_syscall6(UAPI_SYS_MEMFD_CREATE, (long)(uintptr_t)name,
                         (long)size, 0, 0, 0, 0);
}

static inline long user_read(int fd, void *buffer, size_t length)
{
    return user_syscall6(UAPI_SYS_READ, fd, (long)(uintptr_t)buffer,
                         (long)length, 0, 0, 0);
}

static inline long user_lseek(int fd, long offset, int whence)
{
    return user_syscall6(UAPI_SYS_LSEEK, fd, offset, whence, 0, 0, 0);
}

static inline long user_close(int fd)
{
    return user_syscall6(UAPI_SYS_CLOSE, fd, 0, 0, 0, 0, 0);
}

__attribute__((noreturn)) static inline void user_exit(int status)
{
    (void)user_syscall6(UAPI_SYS_EXIT, status, 0, 0, 0, 0, 0);
    for (;;) {
        __asm__ volatile("ud2");
    }
}

#endif /* USER_LIB_H */
