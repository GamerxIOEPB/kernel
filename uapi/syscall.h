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

/* M7 VFS and filesystem calls. */
#define UAPI_SYS_OPEN         15u
#define UAPI_SYS_MKDIR        16u
#define UAPI_SYS_RMDIR        17u
#define UAPI_SYS_UNLINK       18u
#define UAPI_SYS_RENAME       19u
#define UAPI_SYS_TRUNCATE     20u
#define UAPI_SYS_FTRUNCATE    21u
#define UAPI_SYS_GETDENTS     22u
#define UAPI_SYS_STAT         23u
#define UAPI_SYS_FSTAT        24u
#define UAPI_SYS_FSYNC        25u
#define UAPI_SYS_CHMOD        26u
#define UAPI_SYS_MOUNT        27u
#define UAPI_SYS_UMOUNT       28u

#define UAPI_SYSCALL_MAX UAPI_SYS_UMOUNT

/* Frozen ABI prefixes. Historical milestone tests check these exact bounds. */
#define UAPI_SYSCALL_M5_MAX UAPI_SYS_GETTID
#define UAPI_SYSCALL_M6_MAX UAPI_SYS_CLOSE

#define UAPI_EPERM        1
#define UAPI_ENOENT       2
#define UAPI_ESRCH        3
#define UAPI_EIO          5
#define UAPI_ENXIO        6
#define UAPI_EBADF        9
#define UAPI_ECHILD       10
#define UAPI_EAGAIN       11
#define UAPI_ENOMEM       12
#define UAPI_EACCES       13
#define UAPI_EFAULT       14
#define UAPI_EBUSY        16
#define UAPI_EEXIST       17
#define UAPI_EXDEV        18
#define UAPI_ENODEV       19
#define UAPI_ENOTDIR      20
#define UAPI_EISDIR       21
#define UAPI_EINVAL       22
#define UAPI_EMFILE       24
#define UAPI_ENOSPC       28
#define UAPI_EROFS        30
#define UAPI_ERANGE       34
#define UAPI_ENAMETOOLONG 36
#define UAPI_ENOSYS       38
#define UAPI_ENOTEMPTY    39
#define UAPI_ELOOP        40
#define UAPI_ENOTSUP      95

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

/* open(2) flags. */
#define UAPI_O_RDONLY    0x0000u
#define UAPI_O_WRONLY    0x0001u
#define UAPI_O_RDWR      0x0002u
#define UAPI_O_ACCMODE   0x0003u
#define UAPI_O_CREAT     0x0040u
#define UAPI_O_EXCL      0x0080u
#define UAPI_O_TRUNC     0x0200u
#define UAPI_O_APPEND    0x0400u
#define UAPI_O_DIRECTORY 0x10000u

/* File mode bits and directory-entry types. */
#define UAPI_S_IFMT  0170000u
#define UAPI_S_IFREG 0100000u
#define UAPI_S_IFDIR 0040000u
#define UAPI_S_IFLNK 0120000u
#define UAPI_S_IRWXU 0000700u
#define UAPI_S_IRUSR 0000400u
#define UAPI_S_IWUSR 0000200u
#define UAPI_S_IXUSR 0000100u
#define UAPI_S_IRWXG 0000070u
#define UAPI_S_IRGRP 0000040u
#define UAPI_S_IWGRP 0000020u
#define UAPI_S_IXGRP 0000010u
#define UAPI_S_IRWXO 0000007u
#define UAPI_S_IROTH 0000004u
#define UAPI_S_IWOTH 0000002u
#define UAPI_S_IXOTH 0000001u

#define UAPI_DT_UNKNOWN 0u
#define UAPI_DT_FILE    1u
#define UAPI_DT_DIR     2u
#define UAPI_DT_SYMLINK 3u

#define UAPI_NAME_MAX 48u

struct uapi_dirent {
    uint64_t ino;
    uint32_t type;
    uint32_t name_len;
    char name[UAPI_NAME_MAX];
};

struct uapi_stat {
    uint64_t ino;
    uint64_t size;
    uint64_t blocks;
    uint32_t mode;
    uint32_t uid;
    uint32_t gid;
    uint32_t nlink;
    uint32_t type;
    uint32_t reserved;
    uint64_t atime;
    uint64_t mtime;
    uint64_t ctime;
};

#define UAPI_MAP_FAILED ((void *)(uintptr_t)-1)

#endif /* UAPI_SYSCALL_H */
