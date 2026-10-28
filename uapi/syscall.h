#ifndef UAPI_SYSCALL_H
#define UAPI_SYSCALL_H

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

#define UAPI_SYS_WRITE  1u
#define UAPI_SYS_EXIT   2u
#define UAPI_SYS_GETPID 3u
#define UAPI_SYS_YIELD  4u
#define UAPI_SYS_GETTID 5u

#define UAPI_SYSCALL_MAX UAPI_SYS_GETTID

#define UAPI_EPERM   1
#define UAPI_ENOENT  2
#define UAPI_EBADF   9
#define UAPI_EAGAIN 11
#define UAPI_EFAULT 14
#define UAPI_EINVAL 22
#define UAPI_ENOSYS 38

#define UAPI_STDIN_FILENO  0
#define UAPI_STDOUT_FILENO 1
#define UAPI_STDERR_FILENO 2

#endif /* UAPI_SYSCALL_H */
