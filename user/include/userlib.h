#ifndef USER_LIB_H
#define USER_LIB_H

#include <stddef.h>
#include <stdint.h>

#include <uapi/revocation.h>
#include <uapi/spec.h>
#include <uapi/syscall.h>
#include <uapi/trace.h>

/* envp from the SysV process stack, published by start.c. */
extern char **user_envp;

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

static inline long user_schedset(int nice, uint64_t slice_ns)
{
    return user_syscall6(UAPI_SYS_SCHEDSET, nice, (long)slice_ns, 0, 0, 0, 0);
}

static inline long user_schedget(struct uapi_sched_info *info)
{
    return user_syscall6(UAPI_SYS_SCHEDGET, (long)(uintptr_t)info, 0, 0, 0, 0,
                         0);
}

static inline long user_tracectl(uint32_t command, void *argument)
{
    return user_syscall6(UAPI_SYS_TRACECTL, (long)command,
                         (long)(uintptr_t)argument, 0, 0, 0, 0);
}

static inline long user_traceread(struct uapi_trace_record *records,
                                  uint32_t capacity)
{
    return user_syscall6(UAPI_SYS_TRACEREAD, (long)(uintptr_t)records,
                         (long)capacity, 0, 0, 0, 0);
}

static inline long user_audit_info(struct uapi_audit_info *info)
{
    return user_syscall6(UAPI_SYS_AUDIT_INFO, (long)(uintptr_t)info, 0, 0, 0,
                         0, 0);
}

static inline long user_audit_read(uint64_t sequence,
                                   struct uapi_audit_record *record)
{
    return user_syscall6(UAPI_SYS_AUDIT_READ, (long)sequence,
                         (long)(uintptr_t)record, 0, 0, 0, 0);
}

static inline long user_audit_sync(void)
{
    return user_syscall6(UAPI_SYS_AUDIT_SYNC, 0, 0, 0, 0, 0, 0);
}

static inline long user_audit_stream(uint64_t index,
                                     struct uapi_audit_entry *entry)
{
    return user_syscall6(UAPI_SYS_AUDIT_STREAM, index,
                         (uint64_t)(uintptr_t)entry, 0, 0, 0, 0);
}

static inline long user_lockdown_get(void)
{
    return user_syscall6(UAPI_SYS_LOCKDOWN_GET, 0, 0, 0, 0, 0, 0);
}

static inline long user_lockdown_set(unsigned int level)
{
    return user_syscall6(UAPI_SYS_LOCKDOWN_SET, (long)level, 0, 0, 0, 0, 0);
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

static inline long user_execve(const char *path, const char *const argv[],
                               const char *const envp[])
{
    return user_syscall6(UAPI_SYS_EXECVE, (long)(uintptr_t)path,
                         (long)(uintptr_t)argv, (long)(uintptr_t)envp, 0, 0,
                         0);
}

static inline long user_clone(unsigned long flags, void *child_stack,
                              int *child_tid, void *tls)
{
    return user_syscall6(UAPI_SYS_CLONE, (long)flags,
                         (long)(uintptr_t)child_stack,
                         (long)(uintptr_t)child_tid, (long)(uintptr_t)tls, 0,
                         0);
}

static inline long user_futex(uint32_t *address, uint32_t operation,
                              uint32_t value, uint64_t timeout_ns)
{
    return user_syscall6(UAPI_SYS_FUTEX, (long)(uintptr_t)address,
                         (long)operation, (long)value, (long)timeout_ns, 0, 0);
}

static inline long user_set_tid_address(int *tid_address)
{
    return user_syscall6(UAPI_SYS_SET_TID_ADDRESS,
                         (long)(uintptr_t)tid_address, 0, 0, 0, 0, 0);
}

static inline long user_sigaction(int signal,
                                  const struct uapi_sigaction *action,
                                  struct uapi_sigaction *old_action)
{
    return user_syscall6(UAPI_SYS_SIGACTION, signal,
                         (long)(uintptr_t)action,
                         (long)(uintptr_t)old_action, 0, 0, 0);
}

static inline long user_sigprocmask(int how, const uint64_t *set,
                                    uint64_t *old_set)
{
    return user_syscall6(UAPI_SYS_SIGPROCMASK, how, (long)(uintptr_t)set,
                         (long)(uintptr_t)old_set, 0, 0, 0);
}

static inline long user_sigpending(uint64_t *set)
{
    return user_syscall6(UAPI_SYS_SIGPENDING, (long)(uintptr_t)set, 0, 0, 0,
                         0, 0);
}

static inline long user_kill(long pid, int signal)
{
    return user_syscall6(UAPI_SYS_KILL, pid, signal, 0, 0, 0, 0);
}

static inline long user_sigreturn(void *frame)
{
    return user_syscall6(UAPI_SYS_SIGRETURN, (long)(uintptr_t)frame, 0, 0, 0,
                         0, 0);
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

static inline long user_attest_quote(const void *nonce, size_t nonce_size,
                                     uint32_t pcr_mask, void *output,
                                     size_t capacity, uint32_t flags)
{
    return user_syscall6(UAPI_SYS_ATTEST_QUOTE, (long)(uintptr_t)nonce,
                         (long)nonce_size, (long)pcr_mask,
                         (long)(uintptr_t)output, (long)capacity, (long)flags);
}

static inline long user_attest_log(uint32_t kind, uint64_t offset,
                                   void *output, size_t capacity,
                                   uint32_t flags)
{
    return user_syscall6(UAPI_SYS_ATTEST_LOG, (long)kind, (long)offset,
                         (long)(uintptr_t)output, (long)capacity, (long)flags,
                         0);
}

static inline long user_revocation_apply(
    const char *path, struct uapi_revocation_status *status)
{
    return user_syscall6(UAPI_SYS_REVOCATION_APPLY, (long)(uintptr_t)path,
                         (long)(uintptr_t)status,
                         status != NULL ? (long)sizeof(*status) : 0, 0, 0, 0);
}

static inline long user_open(const char *path, int flags, int mode)
{
    return user_syscall6(UAPI_SYS_OPEN, (long)(uintptr_t)path, flags, mode, 0,
                         0, 0);
}

static inline long user_mkdir(const char *path, int mode)
{
    return user_syscall6(UAPI_SYS_MKDIR, (long)(uintptr_t)path, mode, 0, 0,
                         0, 0);
}

static inline long user_rmdir(const char *path)
{
    return user_syscall6(UAPI_SYS_RMDIR, (long)(uintptr_t)path, 0, 0, 0, 0,
                         0);
}

static inline long user_unlink(const char *path)
{
    return user_syscall6(UAPI_SYS_UNLINK, (long)(uintptr_t)path, 0, 0, 0, 0,
                         0);
}

static inline long user_rename(const char *old_path, const char *new_path)
{
    return user_syscall6(UAPI_SYS_RENAME, (long)(uintptr_t)old_path,
                         (long)(uintptr_t)new_path, 0, 0, 0, 0);
}

static inline long user_truncate(const char *path, long size)
{
    return user_syscall6(UAPI_SYS_TRUNCATE, (long)(uintptr_t)path, size, 0, 0,
                         0, 0);
}

static inline long user_ftruncate(int fd, long size)
{
    return user_syscall6(UAPI_SYS_FTRUNCATE, fd, size, 0, 0, 0, 0);
}

static inline long user_getdents(int fd, void *buffer, size_t length)
{
    return user_syscall6(UAPI_SYS_GETDENTS, fd, (long)(uintptr_t)buffer,
                         (long)length, 0, 0, 0);
}

static inline long user_stat(const char *path, struct uapi_stat *status)
{
    return user_syscall6(UAPI_SYS_STAT, (long)(uintptr_t)path,
                         (long)(uintptr_t)status, 0, 0, 0, 0);
}

static inline long user_fstat(int fd, struct uapi_stat *status)
{
    return user_syscall6(UAPI_SYS_FSTAT, fd, (long)(uintptr_t)status, 0, 0,
                         0, 0);
}

static inline long user_fsync(int fd)
{
    return user_syscall6(UAPI_SYS_FSYNC, fd, 0, 0, 0, 0, 0);
}

static inline long user_chmod(const char *path, int mode)
{
    return user_syscall6(UAPI_SYS_CHMOD, (long)(uintptr_t)path, mode, 0, 0,
                         0, 0);
}

static inline long user_mount(const char *source, const char *target,
                              const char *type, int flags)
{
    return user_syscall6(UAPI_SYS_MOUNT, (long)(uintptr_t)source,
                         (long)(uintptr_t)target, (long)(uintptr_t)type,
                         flags, 0, 0);
}

static inline long user_mount_opts(const char *source, const char *target,
                                   const char *type, int flags,
                                   const char *options)
{
    return user_syscall6(UAPI_SYS_MOUNT, (long)(uintptr_t)source,
                         (long)(uintptr_t)target, (long)(uintptr_t)type,
                         flags, (long)(uintptr_t)options, 0);
}

static inline long user_umount(const char *target, int flags)
{
    return user_syscall6(UAPI_SYS_UMOUNT, (long)(uintptr_t)target, flags, 0,
                         0, 0, 0);
}

static inline int user_socket(int domain, int type, int protocol)
{
    return (int)user_syscall6(UAPI_SYS_SOCKET, domain, type, protocol, 0, 0,
                              0);
}

static inline int user_bind(int fd, const struct uapi_sockaddr *address,
                            uint32_t length)
{
    return (int)user_syscall6(UAPI_SYS_BIND, fd, (long)(uintptr_t)address,
                              length, 0, 0, 0);
}

static inline int user_connect(int fd, const struct uapi_sockaddr *address,
                               uint32_t length)
{
    return (int)user_syscall6(UAPI_SYS_CONNECT, fd,
                              (long)(uintptr_t)address, length, 0, 0, 0);
}

static inline int user_listen(int fd, int backlog)
{
    return (int)user_syscall6(UAPI_SYS_LISTEN, fd, backlog, 0, 0, 0, 0);
}

static inline int user_accept(int fd, struct uapi_sockaddr *address,
                              uint32_t *length)
{
    return (int)user_syscall6(UAPI_SYS_ACCEPT, fd,
                              (long)(uintptr_t)address,
                              (long)(uintptr_t)length, 0, 0, 0);
}

static inline long user_sendto(int fd, const void *buffer, size_t length,
                               int flags,
                               const struct uapi_sockaddr *address,
                               uint32_t address_length)
{
    return user_syscall6(UAPI_SYS_SENDTO, fd, (long)(uintptr_t)buffer,
                         (long)length, flags, (long)(uintptr_t)address,
                         address_length);
}

static inline long user_recvfrom(int fd, void *buffer, size_t length,
                                 int flags, struct uapi_sockaddr *address,
                                 uint32_t *address_length)
{
    return user_syscall6(UAPI_SYS_RECVFROM, fd, (long)(uintptr_t)buffer,
                         (long)length, flags, (long)(uintptr_t)address,
                         (long)(uintptr_t)address_length);
}

static inline long user_send(int fd, const void *buffer, size_t length,
                             int flags)
{
    return user_syscall6(UAPI_SYS_SEND, fd, (long)(uintptr_t)buffer,
                         (long)length, flags, 0, 0);
}

static inline long user_recv(int fd, void *buffer, size_t length, int flags)
{
    return user_syscall6(UAPI_SYS_RECV, fd, (long)(uintptr_t)buffer,
                         (long)length, flags, 0, 0);
}

static inline long user_unshare(unsigned long flags)
{
    return user_syscall6(UAPI_SYS_UNSHARE, (long)flags, 0, 0, 0, 0, 0);
}

static inline long user_sethostname(const char *name, size_t length)
{
    return user_syscall6(UAPI_SYS_SETHOSTNAME, (long)(uintptr_t)name,
                         (long)length, 0, 0, 0, 0);
}

static inline long user_gethostname(char *name, size_t length)
{
    return user_syscall6(UAPI_SYS_GETHOSTNAME, (long)(uintptr_t)name,
                         (long)length, 0, 0, 0, 0);
}

static inline long user_setdomainname(const char *name, size_t length)
{
    return user_syscall6(UAPI_SYS_SETDOMAINNAME, (long)(uintptr_t)name,
                         (long)length, 0, 0, 0, 0);
}

static inline long user_getdomainname(char *name, size_t length)
{
    return user_syscall6(UAPI_SYS_GETDOMAINNAME, (long)(uintptr_t)name,
                         (long)length, 0, 0, 0, 0);
}

static inline long user_getuid(void)
{
    return user_syscall6(UAPI_SYS_GETUID, 0, 0, 0, 0, 0, 0);
}

static inline long user_getgid(void)
{
    return user_syscall6(UAPI_SYS_GETGID, 0, 0, 0, 0, 0, 0);
}

static inline long user_setuid(unsigned int uid)
{
    return user_syscall6(UAPI_SYS_SETUID, (long)uid, 0, 0, 0, 0, 0);
}

static inline long user_setgid(unsigned int gid)
{
    return user_syscall6(UAPI_SYS_SETGID, (long)gid, 0, 0, 0, 0, 0);
}

static inline long user_getppid(void)
{
    return user_syscall6(UAPI_SYS_GETPPID, 0, 0, 0, 0, 0, 0);
}

static inline long user_nsgetid(long type)
{
    return user_syscall6(UAPI_SYS_NSGETID, type, 0, 0, 0, 0, 0);
}

static inline int user_msgget(int key, int flags)
{
    return (int)user_syscall6(UAPI_SYS_MSGGET, key, flags, 0, 0, 0, 0);
}

static inline long user_msgsnd(int qid, const void *message, size_t size,
                               int flags)
{
    return user_syscall6(UAPI_SYS_MSGSND, qid, (long)(uintptr_t)message,
                         (long)size, flags, 0, 0);
}

static inline long user_msgrcv(int qid, void *message, size_t size, long type,
                               int flags)
{
    return user_syscall6(UAPI_SYS_MSGRCV, qid, (long)(uintptr_t)message,
                         (long)size, type, flags, 0);
}

static inline long user_msgctl(int qid, int command, void *buffer)
{
    return user_syscall6(UAPI_SYS_MSGCTL, qid, command,
                         (long)(uintptr_t)buffer, 0, 0, 0);
}

static inline long user_container_create(const char *name,
                                         const struct uapi_container_limits *limits,
                                         uint64_t caps, uint32_t *id)
{
    return user_syscall6(UAPI_SYS_CONTAINER_CREATE, (long)(uintptr_t)name,
                         (long)(uintptr_t)limits, (long)caps,
                         (long)(uintptr_t)id, 0, 0);
}

static inline long user_container_enter(uint32_t id)
{
    return user_syscall6(UAPI_SYS_CONTAINER_ENTER, (long)id, 0, 0, 0, 0, 0);
}

static inline long user_container_info(uint32_t id,
                                       struct uapi_container_info *info)
{
    return user_syscall6(UAPI_SYS_CONTAINER_INFO, (long)id,
                         (long)(uintptr_t)info, 0, 0, 0, 0);
}

static inline long user_container_limits(
    uint32_t id, const struct uapi_container_limits *limits)
{
    return user_syscall6(UAPI_SYS_CONTAINER_LIMITS, (long)id,
                         (long)(uintptr_t)limits, 0, 0, 0, 0);
}

static inline long user_container_destroy(uint32_t id)
{
    return user_syscall6(UAPI_SYS_CONTAINER_DESTROY, (long)id, 0, 0, 0, 0, 0);
}

static inline long user_container_rootfs(uint32_t id, const void *image,
                                         size_t size)
{
    return user_syscall6(UAPI_SYS_CONTAINER_ROOTFS, (long)id,
                         (long)(uintptr_t)image, (long)size, 0, 0, 0);
}

static inline long user_chroot(const char *path)
{
    return user_syscall6(UAPI_SYS_CHROOT, (long)(uintptr_t)path, 0, 0, 0, 0,
                         0);
}

static inline long user_seccomp(uint64_t allow_low, uint64_t allow_high)
{
    return user_syscall6(UAPI_SYS_SECCOMP, (long)allow_low, (long)allow_high,
                         0, 0, 0, 0);
}

static inline long user_capget(uint64_t *caps)
{
    return user_syscall6(UAPI_SYS_CAPGET, (long)(uintptr_t)caps, 0, 0, 0, 0,
                         0);
}

static inline long user_spec_info(struct uapi_spec_info *info)
{
    return user_syscall6(UAPI_SYS_SPEC_INFO, (long)(uintptr_t)info, 0, 0, 0,
                         0, 0);
}

static inline long user_spec_control(uint32_t policy)
{
    return user_syscall6(UAPI_SYS_SPEC_CONTROL, (long)policy, 0, 0, 0, 0, 0);
}

__attribute__((noreturn)) static inline void user_exit(int status)
{
    (void)user_syscall6(UAPI_SYS_EXIT, status, 0, 0, 0, 0, 0);
    for (;;) {
        __asm__ volatile("ud2");
    }
}

#endif /* USER_LIB_H */
