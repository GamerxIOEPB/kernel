#ifndef UAPI_SYSCALL_H
#define UAPI_SYSCALL_H

#include <stdint.h>

/*
 * Stable syscall ABI shared by the kernel and the separate userland build.
 *
 * This is deliberately not the Linux ABI. Syscall numbers, register usage, and
 * error values are this kernel's own contract. Both sides include this file;
 * neither side includes the other's implementation headers.
 *
 * Calling convention (x86-64):
 *   rax = syscall number
 *   rdi, rsi, rdx, r10, r8, r9 = arguments 1-6
 *   rax = return value; negative values are -UAPI_E*
 *   rcx and r11 are clobbered by the syscall instruction
 */

#define UAPI_SYS_WRITE        1u
#define UAPI_SYS_EXIT         2u
#define UAPI_SYS_GETPID       3u
#define UAPI_SYS_YIELD        4u
#define UAPI_SYS_GETTID       5u
#define UAPI_SYS_MMAP         6u
#define UAPI_SYS_MUNMAP       7u
#define UAPI_SYS_MPROTECT     8u
#define UAPI_SYS_FORK         9u
#define UAPI_SYS_WAITPID      10u
#define UAPI_SYS_MEMFD_CREATE 11u
#define UAPI_SYS_READ         12u
#define UAPI_SYS_LSEEK        13u
#define UAPI_SYS_CLOSE        14u

#define UAPI_SYSCALL_MAX UAPI_SYS_CLOSE

/* The M5 ABI ended here. M5 tests keep checking this frozen prefix. */
#define UAPI_SYSCALL_M5_MAX UAPI_SYS_GETTID

#define UAPI_EPERM   1
#define UAPI_ENOENT  2
#define UAPI_EBADF   9
#define UAPI_ECHILD  10
#define UAPI_EAGAIN  11
#define UAPI_ENOMEM  12
#define UAPI_EFAULT  14
#define UAPI_EEXIST  17
#define UAPI_ENODEV  19
#define UAPI_EINVAL  22
#define UAPI_EMFILE  24
#define UAPI_ENOSPC  28
#define UAPI_ERANGE  34
#define UAPI_ENOSYS  38

#define UAPI_STDIN_FILENO  0
#define UAPI_STDOUT_FILENO 1
#define UAPI_STDERR_FILENO 2

/* mmap/mprotect protection bits. x86 has no separate read-enable bit. */
#define UAPI_PROT_NONE  0x0u
#define UAPI_PROT_READ  0x1u
#define UAPI_PROT_WRITE 0x2u
#define UAPI_PROT_EXEC  0x4u

/* mmap flags. Exactly one of SHARED/PRIVATE must be supplied. */
#define UAPI_MAP_SHARED    0x01u
#define UAPI_MAP_PRIVATE   0x02u
#define UAPI_MAP_FIXED     0x10u
#define UAPI_MAP_ANONYMOUS 0x20u

/* lseek whence values. */
#define UAPI_SEEK_SET 0
#define UAPI_SEEK_CUR 1
#define UAPI_SEEK_END 2

#define UAPI_MAP_FAILED ((void *)(uintptr_t)-1)

#endif /* UAPI_SYSCALL_H */
