#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/attest.h>
#include <uapi/revocation.h>
#include <uapi/spec.h>
#include <uapi/syscall.h>

#include <kernel/attest.h>
#include <kernel/audit.h>
#include <kernel/block.h>
#include <kernel/boot.h>
#include <kernel/cfi.h>
#include <kernel/compiler.h>
#include <kernel/console.h>
#include <kernel/container.h>
#include <kernel/cpu.h>
#include <kernel/gdt.h>
#include <kernel/heap.h>
#include <kernel/ipc.h>
#include <kernel/lockdown.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/net.h>
#include <kernel/net_socket.h>
#include <kernel/nospec.h>
#include <kernel/ns.h>
#include <kernel/panic.h>
#include <kernel/percpu.h>
#include <kernel/revocation.h>
#include <kernel/sched.h>
#include <kernel/signal.h>
#include <kernel/speculation.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/trace.h>
#include <kernel/user.h>
#include <kernel/vfs.h>
#include <kernel/vm.h>

#define SYSCALL_FMASK (0x100ull | 0x200ull | 0x400ull | 0x4000ull | 0x40000ull)
#define SYSCALL_IO_BUFFER 256u
#define SYSCALL_NAME_MAX 24u

typedef long (*syscall_handler_t)(uint64_t arg1, uint64_t arg2,
                                  uint64_t arg3, uint64_t arg4,
                                  uint64_t arg5, uint64_t arg6);

struct syscall_entry {
    const char *name;
    syscall_handler_t handler;
};

extern char syscall_entry[];

static struct syscall_stats statistics;
static uint64_t nospec_masks;
#if CONFIG_SELFTEST
static bool test_admin_denied;
#endif
static struct syscall_frame *active_frames[KERNEL_MAX_CPUS];
static struct uapi_trace_record
    trace_read_buffer[UAPI_TRACE_MAX_CPUS][UAPI_TRACE_MAX_READ];

/*
 * Global audit and lockdown state is owned by the initial user namespace.
 * Kernel context has no process, so container_capable_for(NULL, ...) is true
 * and ns_current_user() reports the initial namespace.
 */
static bool syscall_initial_admin(void)
{
#if CONFIG_SELFTEST
    if (test_admin_denied) {
        return false;
    }
#endif
    return ns_current_user() == user_ns_initial() &&
           container_capable(UAPI_CAP_SYS_ADMIN);
}

#if CONFIG_SELFTEST
void syscall_test_set_admin_denied(bool denied)
{
    test_admin_denied = denied;
}
#endif

static bool syscall_copy_string(char *destination, size_t size,
                                uint64_t source)
{
    if (size == 0) {
        return false;
    }
    if (source == 0) {
        destination[0] = '\0';
        return true;
    }
    for (size_t i = 0; i + 1u < size; i++) {
        char byte;

        if (!copy_from_user(&byte, (const void *)(uintptr_t)(source + i),
                            1)) {
            return false;
        }
        destination[i] = byte;
        if (byte == '\0') {
            return true;
        }
    }
    destination[size - 1u] = '\0';
    return true;
}

static bool syscall_copy_path(char *destination, uint64_t source)
{
    return syscall_copy_string(destination, VFS_MAX_PATH, source);
}

static struct vfs_cred syscall_cred(struct user_process *process)
{
    struct vfs_cred cred = {0u, 0u};
    uint32_t uid;
    uint32_t gid;

    if (process == NULL) {
        return cred;
    }
    if (user_ns_to_initial_uid(ns_current_user(), process->uid, &uid) &&
        user_ns_to_initial_gid(ns_current_user(), process->gid, &gid)) {
        cred.uid = uid;
        cred.gid = gid;
    }
    return cred;
}

static void syscall_root(struct user_process *process, struct vfs_root *root)
{
    root->ns = process != NULL && process->nsproxy != NULL
                   ? nsproxy_mnt(process->nsproxy)
                   : NULL;
    root->dentry = process != NULL ? process->fs_root : NULL;
}

static uint64_t syscall_align_length(uint64_t length)
{
    if (length == 0 || length > UINT64_MAX - (KERNEL_PAGE_SIZE - 1u)) {
        return 0;
    }
    return mm_align_up(length, KERNEL_PAGE_SIZE);
}

static long syscall_write_console(uint64_t buffer, uint64_t count)
{
    uint8_t kernel_buffer[SYSCALL_IO_BUFFER];
    uint64_t written = 0;

    if (count == 0) {
        return 0;
    }
    if (!user_range_valid(buffer, (size_t)count, false)) {
        return -UAPI_EFAULT;
    }

    while (written < count) {
        size_t chunk = (size_t)(count - written);

        if (chunk > sizeof(kernel_buffer)) {
            chunk = sizeof(kernel_buffer);
        }
        if (!copy_from_user(kernel_buffer,
                            (const void *)(uintptr_t)(buffer + written),
                            chunk)) {
            return written != 0 ? (long)written : -UAPI_EFAULT;
        }
        console_write((const char *)kernel_buffer, chunk);
        written += chunk;
    }
    return (long)written;
}

static bool syscall_sockaddr_from_user(uint64_t address, uint64_t length,
                                       struct net_addr *result)
{
    uint16_t family;

    if (address == 0 || result == NULL || length < sizeof(family) ||
        !user_range_valid(address, sizeof(family), false) ||
        !copy_from_user(&family, (const void *)(uintptr_t)address,
                        sizeof(family))) {
        return false;
    }
    memset(result, 0, sizeof(*result));
    if (family == UAPI_AF_INET) {
        struct uapi_sockaddr_in input;

        if (length < sizeof(input) ||
            !user_range_valid(address, sizeof(input), false) ||
            !copy_from_user(&input, (const void *)(uintptr_t)address,
                            sizeof(input))) {
            return false;
        }
        result->family = NET_AF_INET;
        result->port = net_ntohs(input.port);
        result->ipv4 = net_ntohl(input.address);
        return true;
    }
    if (family == UAPI_AF_INET6) {
        struct uapi_sockaddr_in6 input;

        if (length < sizeof(input) ||
            !user_range_valid(address, sizeof(input), false) ||
            !copy_from_user(&input, (const void *)(uintptr_t)address,
                            sizeof(input))) {
            return false;
        }
        result->family = NET_AF_INET6;
        result->port = net_ntohs(input.port);
        memcpy(result->ipv6, input.address, 16u);
        result->scope_id = input.scope_id;
        return true;
    }
    return false;
}

static bool syscall_sockaddr_to_user(uint64_t address, uint64_t length_address,
                                     const struct net_addr *source)
{
    uint32_t length;
    uint32_t required;

    if (address == 0) {
        return true;
    }
    if (source == NULL || length_address == 0 ||
        !user_range_valid(length_address, sizeof(length), true) ||
        !copy_from_user(&length, (const void *)(uintptr_t)length_address,
                        sizeof(length))) {
        return false;
    }
    required = source->family == NET_AF_INET
                   ? (uint32_t)sizeof(struct uapi_sockaddr_in)
                   : (uint32_t)sizeof(struct uapi_sockaddr_in6);
    if (length < required) {
        return false;
    }
    if (source->family == NET_AF_INET) {
        struct uapi_sockaddr_in output;

        memset(&output, 0, sizeof(output));
        output.family = UAPI_AF_INET;
        output.port = net_htons(source->port);
        output.address = net_htonl(source->ipv4);
        if (!user_range_valid(address, sizeof(output), true) ||
            !copy_to_user((void *)(uintptr_t)address, &output,
                          sizeof(output))) {
            return false;
        }
    } else {
        struct uapi_sockaddr_in6 output;

        memset(&output, 0, sizeof(output));
        output.family = UAPI_AF_INET6;
        output.port = net_htons(source->port);
        memcpy(output.address, source->ipv6, 16u);
        output.scope_id = source->scope_id;
        if (!user_range_valid(address, sizeof(output), true) ||
            !copy_to_user((void *)(uintptr_t)address, &output,
                          sizeof(output))) {
            return false;
        }
    }
    length = required;
    return copy_to_user((void *)(uintptr_t)length_address, &length,
                        sizeof(length));
}

static long syscall_socket_write(struct net_socket *socket, uint64_t buffer,
                                 uint64_t count)
{
    uint8_t kernel_buffer[SYSCALL_IO_BUFFER * 4u];
    uint64_t written = 0;

    if (socket == NULL || !socket->used) {
        return -UAPI_EBADF;
    }
    if (count == 0) {
        return 0;
    }
    if (socket->type == NET_SOCK_DGRAM &&
        count > NET_MTU - NET_UDP_HEADER - NET_IPV4_MIN_HEADER) {
        return -UAPI_EMSGSIZE;
    }
    if (!user_range_valid(buffer, (size_t)count, false)) {
        return -UAPI_EFAULT;
    }
    while (written < count) {
        size_t chunk = (size_t)(count - written);
        long result;

        if (chunk > sizeof(kernel_buffer)) {
            chunk = sizeof(kernel_buffer);
        }
        if (!copy_from_user(kernel_buffer,
                            (const void *)(uintptr_t)(buffer + written),
                            chunk)) {
            return written != 0 ? (long)written : -UAPI_EFAULT;
        }
        result = net_socket_send(socket, kernel_buffer, chunk, 0,
                                 NET_SOCKET_TIMEOUT_MS);
        if (result < 0) {
            return written != 0 ? (long)written : result;
        }
        written += (uint64_t)result;
        if ((size_t)result != chunk) {
            break;
        }
    }
    return (long)written;
}

static long syscall_socket_read(struct net_socket *socket, uint64_t buffer,
                                uint64_t count)
{
    uint8_t kernel_buffer[NET_MTU];
    size_t capacity;
    long result;

    if (socket == NULL || !socket->used) {
        return -UAPI_EBADF;
    }
    if (count == 0) {
        return 0;
    }
    capacity = (size_t)count;
    if (capacity > sizeof(kernel_buffer)) {
        capacity = sizeof(kernel_buffer);
    }
    if (!user_range_valid(buffer, capacity, true)) {
        return -UAPI_EFAULT;
    }
    result = net_socket_recv(socket, kernel_buffer, capacity, 0,
                             NET_SOCKET_TIMEOUT_MS);
    if (result < 0) {
        return result;
    }
    if (result != 0 &&
        !copy_to_user((void *)(uintptr_t)buffer, kernel_buffer,
                      (size_t)result)) {
        return -UAPI_EFAULT;
    }
    return result;
}

static long syscall_write_file(struct user_process *process, int fd,
                               uint64_t buffer, uint64_t count)
{
    struct user_fd *entry = user_fd_get(process, fd);
    uint8_t kernel_buffer[SYSCALL_IO_BUFFER];
    uint64_t written = 0;
    uint64_t offset;
    bool charged = false;

    if (entry == NULL) {
        return -UAPI_EBADF;
    }
    if (entry->socket != NULL) {
        return syscall_socket_write(entry->socket, buffer, count);
    }
    if (entry->file == NULL && entry->vfs_file == NULL) {
        return -UAPI_EBADF;
    }
    if (count == 0) {
        return 0;
    }
    if (entry->vfs_file != NULL) {
        if (!container_io_charge(process, count)) {
            return -UAPI_EDQUOT;
        }
        charged = true;
    }
    offset = entry->offset;
    if (entry->vfs_file != NULL && (entry->flags & UAPI_O_APPEND) != 0) {
        offset = vfs_file_size(entry->vfs_file);
    }

    while (written < count) {
        size_t chunk = (size_t)(count - written);
        long result;

        if (chunk > sizeof(kernel_buffer)) {
            chunk = sizeof(kernel_buffer);
        }
        if (!copy_from_user(kernel_buffer,
                            (const void *)(uintptr_t)(buffer + written),
                            chunk)) {
            if (charged) {
                container_io_refund(process, count - written);
            }
            return written != 0 ? (long)written : -UAPI_EFAULT;
        }
        if (entry->vfs_file != NULL) {
            result = vfs_write(entry->vfs_file, offset + written,
                               kernel_buffer, chunk);
        } else {
            result = vm_file_write(entry->file, offset + written,
                                   kernel_buffer, chunk);
        }
        if (result < 0) {
            if (charged) {
                container_io_refund(process, count - written);
            }
            return written != 0 ? (long)written : result;
        }
        written += (uint64_t)result;
        if ((size_t)result != chunk) {
            break;
        }
    }
    if (charged && written < count) {
        container_io_refund(process, count - written);
    }
    entry->offset = offset + written;
    statistics.file_writes++;
    return (long)written;
}

static long syscall_write(uint64_t fd, uint64_t buffer, uint64_t count,
                          uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();

    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.writes++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (fd == UAPI_STDOUT_FILENO || fd == UAPI_STDERR_FILENO) {
        return syscall_write_console(buffer, count);
    }
    if (fd >= 3 && fd < USER_MAX_FDS) {
        return syscall_write_file(process, (int)fd, buffer, count);
    }
    return -UAPI_EBADF;
}

static long syscall_read(uint64_t fd, uint64_t buffer, uint64_t count,
                         uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct user_fd *entry;
    uint8_t kernel_buffer[SYSCALL_IO_BUFFER];
    uint64_t done = 0;
    bool charged = false;

    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.reads++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (fd < 3 || fd >= USER_MAX_FDS) {
        return -UAPI_EBADF;
    }
    entry = user_fd_get(process, (int)fd);
    if (entry == NULL) {
        return -UAPI_EBADF;
    }
    if (entry->socket != NULL) {
        return syscall_socket_read(entry->socket, buffer, count);
    }
    if (entry->file == NULL && entry->vfs_file == NULL) {
        return -UAPI_EBADF;
    }
    if (count == 0) {
        return 0;
    }
    if (entry->vfs_file != NULL) {
        if (!container_io_charge(process, count)) {
            return -UAPI_EDQUOT;
        }
        charged = true;
    }

    while (done < count) {
        size_t chunk = (size_t)(count - done);
        long result;

        if (chunk > sizeof(kernel_buffer)) {
            chunk = sizeof(kernel_buffer);
        }
        if (entry->vfs_file != NULL) {
            result = vfs_read(entry->vfs_file, entry->offset + done,
                              kernel_buffer, chunk);
        } else {
            result = vm_file_read(entry->file, entry->offset + done,
                                  kernel_buffer, chunk);
        }
        if (result < 0) {
            if (charged) {
                container_io_refund(process, count - done);
            }
            return done != 0 ? (long)done : result;
        }
        if (result == 0) {
            break;
        }
        if (!copy_to_user((void *)(uintptr_t)(buffer + done), kernel_buffer,
                          (size_t)result)) {
            if (charged) {
                container_io_refund(process, count - done);
            }
            return done != 0 ? (long)done : -UAPI_EFAULT;
        }
        done += (uint64_t)result;
        if ((size_t)result != chunk) {
            break;
        }
    }
    if (charged && done < count) {
        container_io_refund(process, count - done);
    }
    entry->offset += done;
    return (long)done;
}

static long syscall_lseek(uint64_t fd, uint64_t offset, uint64_t whence,
                          uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct user_fd *entry;
    int64_t base;
    int64_t delta = (int64_t)offset;
    int64_t result;

    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.seeks++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (fd < 3 || fd >= USER_MAX_FDS) {
        return -UAPI_EBADF;
    }
    entry = user_fd_get(process, (int)fd);
    if (entry == NULL || (entry->file == NULL && entry->vfs_file == NULL)) {
        return -UAPI_EBADF;
    }

    if (whence == UAPI_SEEK_SET) {
        base = 0;
    } else if (whence == UAPI_SEEK_CUR) {
        if (entry->offset > (uint64_t)INT64_MAX) {
            return -UAPI_ERANGE;
        }
        base = (int64_t)entry->offset;
    } else if (whence == UAPI_SEEK_END) {
        uint64_t size = entry->vfs_file != NULL
                            ? vfs_file_size(entry->vfs_file)
                            : vm_file_size(entry->file);

        if (size > (uint64_t)INT64_MAX) {
            return -UAPI_ERANGE;
        }
        base = (int64_t)size;
    } else {
        return -UAPI_EINVAL;
    }

    if ((delta > 0 && base > INT64_MAX - delta) ||
        (delta < 0 && base < INT64_MIN - delta)) {
        return -UAPI_ERANGE;
    }
    result = base + delta;
    if (result < 0) {
        return -UAPI_EINVAL;
    }
    if (entry->vfs_file != NULL) {
        if ((uint64_t)result > (uint64_t)VM_FILE_MAX_PAGES * KERNEL_PAGE_SIZE) {
            return -UAPI_EINVAL;
        }
    } else if ((uint64_t)result > vm_file_capacity(entry->file)) {
        return -UAPI_EINVAL;
    }
    entry->offset = (uint64_t)result;
    return (long)result;
}

static long syscall_close(uint64_t fd, uint64_t arg2, uint64_t arg3,
                          uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();

    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.closes++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (fd < 3 || fd >= USER_MAX_FDS || user_fd_get(process, (int)fd) == NULL) {
        return -UAPI_EBADF;
    }
    user_fd_close(process, (int)fd);
    return 0;
}

static long syscall_exit(uint64_t status, uint64_t arg2, uint64_t arg3,
                         uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;

    statistics.exits++;
    user_exit_current((int)status);
    KERNEL_UNREACHABLE();
}

static long syscall_getpid(uint64_t arg1, uint64_t arg2, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    uint32_t pid;

    (void)arg1;
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;

    statistics.getpid++;
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    pid = user_pid_in_ns(process, ns_current_pid());
    return pid != 0 ? (long)pid : (long)process->pid;
}

static long syscall_getppid(uint64_t arg1, uint64_t arg2, uint64_t arg3,
                            uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    (void)arg1;
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.getppid++;
    return user_getppid_current();
}

static long syscall_unshare(uint64_t flags, uint64_t arg2, uint64_t arg3,
                            uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.unshares++;
    if (!container_capable(UAPI_CAP_SYS_ADMIN)) {
        return -UAPI_EPERM;
    }
    return ns_unshare(flags);
}

static long syscall_getuid(uint64_t arg1, uint64_t arg2, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();

    (void)arg1;
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.getuid++;
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    return (long)process->uid;
}

static long syscall_getgid(uint64_t arg1, uint64_t arg2, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();

    (void)arg1;
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.getgid++;
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    return (long)process->gid;
}

static long syscall_setuid(uint64_t value, uint64_t arg2, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    uint32_t mapped;

    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.setuid++;
    if (!container_capable(UAPI_CAP_SETUID)) {
        return -UAPI_EPERM;
    }
    if (process == NULL || value > UINT32_MAX) {
        return -UAPI_EINVAL;
    }
    if (!ns_current_is_admin() && process->uid != (uint32_t)value) {
        return -UAPI_EPERM;
    }
    if (!user_ns_map_uid(ns_current_user(), (uint32_t)value, &mapped)) {
        return -UAPI_EINVAL;
    }
    process->uid = (uint32_t)value;
    return 0;
}

static long syscall_setgid(uint64_t value, uint64_t arg2, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    uint32_t mapped;

    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.setgid++;
    if (!container_capable(UAPI_CAP_SETGID)) {
        return -UAPI_EPERM;
    }
    if (process == NULL || value > UINT32_MAX) {
        return -UAPI_EINVAL;
    }
    if (!ns_current_is_admin() && process->gid != (uint32_t)value) {
        return -UAPI_EPERM;
    }
    if (!user_ns_map_gid(ns_current_user(), (uint32_t)value, &mapped)) {
        return -UAPI_EINVAL;
    }
    process->gid = (uint32_t)value;
    return 0;
}

static long syscall_sethostname(uint64_t name, uint64_t length,
                                uint64_t arg3, uint64_t arg4, uint64_t arg5,
                                uint64_t arg6)
{
    struct user_process *process = user_current_process();
    char buffer[NS_NAME_MAX];

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.sethostname++;
    if (!container_capable(UAPI_CAP_SYS_ADMIN)) {
        return -UAPI_EPERM;
    }
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (!ns_current_is_admin() ||
        !ns_owner_is_current_user(&ns_current_uts()->common)) {
        return -UAPI_EPERM;
    }
    if (length >= NS_NAME_MAX) {
        return -UAPI_EINVAL;
    }
    if (length != 0 &&
        !copy_from_user(buffer, (const void *)(uintptr_t)name,
                        (size_t)length)) {
        return -UAPI_EFAULT;
    }
    buffer[length] = '\0';
    if (!uts_ns_set_hostname(ns_current_uts(), buffer, (size_t)length)) {
        return -UAPI_EINVAL;
    }
    return 0;
}

static long syscall_getutsname(uint64_t address, uint64_t length,
                               bool domain)
{
    const struct uts_namespace *ns = ns_current_uts();
    const char *name = domain ? ns->domainname : ns->hostname;
    size_t actual = strlen(name);
    size_t copy;

    if (length == 0) {
        return -UAPI_EINVAL;
    }
    if (!user_range_valid(address, (size_t)length, true)) {
        return -UAPI_EFAULT;
    }
    if (actual < (size_t)length) {
        copy = actual + 1u;
    } else {
        copy = (size_t)length;
    }
    if (!copy_to_user((void *)(uintptr_t)address, name, copy)) {
        return -UAPI_EFAULT;
    }
    return 0;
}

static long syscall_gethostname(uint64_t name, uint64_t length,
                                uint64_t arg3, uint64_t arg4, uint64_t arg5,
                                uint64_t arg6)
{
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.gethostname++;
    return syscall_getutsname(name, length, false);
}

static long syscall_setdomainname(uint64_t name, uint64_t length,
                                  uint64_t arg3, uint64_t arg4, uint64_t arg5,
                                  uint64_t arg6)
{
    struct user_process *process = user_current_process();
    char buffer[NS_NAME_MAX];

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.setdomainname++;
    if (!container_capable(UAPI_CAP_SYS_ADMIN)) {
        return -UAPI_EPERM;
    }
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (!ns_current_is_admin() ||
        !ns_owner_is_current_user(&ns_current_uts()->common)) {
        return -UAPI_EPERM;
    }
    if (length >= NS_NAME_MAX) {
        return -UAPI_EINVAL;
    }
    if (length != 0 &&
        !copy_from_user(buffer, (const void *)(uintptr_t)name,
                        (size_t)length)) {
        return -UAPI_EFAULT;
    }
    buffer[length] = '\0';
    if (!uts_ns_set_domainname(ns_current_uts(), buffer,
                               (size_t)length)) {
        return -UAPI_EINVAL;
    }
    return 0;
}

static long syscall_getdomainname(uint64_t name, uint64_t length,
                                  uint64_t arg3, uint64_t arg4, uint64_t arg5,
                                  uint64_t arg6)
{
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.getdomainname++;
    return syscall_getutsname(name, length, true);
}

static long syscall_nsgetid(uint64_t type, uint64_t arg2, uint64_t arg3,
                            uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    const struct ns_common *ns;

    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.nsgetid++;
    switch (type) {
    case UAPI_NS_USER:
        ns = &ns_current_user()->common;
        break;
    case UAPI_NS_UTS:
        ns = &ns_current_uts()->common;
        break;
    case UAPI_NS_PID:
        ns = &ns_current_pid()->common;
        break;
    case UAPI_NS_MNT:
        ns = &ns_current_mnt()->common;
        break;
    case UAPI_NS_NET:
        ns = &ns_current_net()->common;
        break;
    case UAPI_NS_IPC:
        ns = &ns_current_ipc()->common;
        break;
    default:
        return -UAPI_EINVAL;
    }
    return (long)ns->id;
}

static long syscall_msgget(uint64_t key, uint64_t flags, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.msgget++;
    if ((flags & ~(uint64_t)(UAPI_IPC_CREAT | UAPI_IPC_EXCL | 0777u)) != 0) {
        return -UAPI_EINVAL;
    }
    return ipc_msgget((int32_t)key, (uint32_t)flags);
}

static long syscall_msgsnd(uint64_t qid, uint64_t message, uint64_t size,
                           uint64_t flags, uint64_t arg5, uint64_t arg6)
{
    (void)arg5;
    (void)arg6;
    statistics.msgsnd++;
    if (size > UAPI_MSGMAX) {
        return -UAPI_E2BIG;
    }
    if ((flags & ~(uint64_t)UAPI_IPC_NOWAIT) != 0) {
        return -UAPI_EINVAL;
    }
    return ipc_msgsnd((int)qid, (const void *)(uintptr_t)message,
                      (size_t)size, (uint32_t)flags);
}

static long syscall_msgrcv(uint64_t qid, uint64_t message, uint64_t size,
                           uint64_t type, uint64_t flags, uint64_t arg6)
{
    (void)arg6;
    statistics.msgrcv++;
    if (size > UAPI_MSGMAX) {
        return -UAPI_E2BIG;
    }
    if ((flags & ~(uint64_t)(UAPI_IPC_NOWAIT | UAPI_MSG_NOERROR)) != 0) {
        return -UAPI_EINVAL;
    }
    return ipc_msgrcv((int)qid, (void *)(uintptr_t)message, (size_t)size,
                      (int64_t)type, (uint32_t)flags);
}

static long syscall_msgctl(uint64_t qid, uint64_t command, uint64_t buffer,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.msgctl++;
    return ipc_msgctl((int)qid, (uint32_t)command,
                      (void *)(uintptr_t)buffer);
}

static long syscall_schedset(uint64_t nice, uint64_t slice_ns, uint64_t arg3,
                             uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_thread *thread = user_current_thread();
    int64_t requested_nice = (int64_t)nice;

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;

    statistics.schedsets++;
    if (!container_capable(UAPI_CAP_SYS_NICE)) {
        return -UAPI_EPERM;
    }
    if (thread == NULL || thread->sched_id < 0) {
        return -UAPI_EPERM;
    }
    if (requested_nice < UAPI_SCHED_NICE_MIN ||
        requested_nice > UAPI_SCHED_NICE_MAX ||
        slice_ns < UAPI_SCHED_SLICE_MIN_NS ||
        slice_ns > UAPI_SCHED_SLICE_MAX_NS) {
        return -UAPI_EINVAL;
    }
    if (!sched_set_thread_parameters(thread->sched_id,
                                     (int)requested_nice, slice_ns)) {
        return -UAPI_EINVAL;
    }
    return 0;
}

static long syscall_schedget(uint64_t buffer, uint64_t arg2, uint64_t arg3,
                             uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct user_thread *thread = user_current_thread();
    struct sched_thread_info info;
    struct uapi_sched_info output;
    uint32_t visible;

    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;

    statistics.schedgets++;
    if (process == NULL || thread == NULL || thread->sched_id < 0) {
        return -UAPI_EPERM;
    }
    if (buffer == 0 ||
        !sched_get_thread_info(thread->sched_id, &info)) {
        return buffer == 0 ? -UAPI_EFAULT : -UAPI_ESRCH;
    }

    visible = user_pid_in_ns(process, ns_current_pid());
    output.pid = visible != 0 ? (int32_t)visible : (int32_t)process->pid;
    output.tid = thread->tid;
    output.nice = info.nice;
    output.weight = info.weight;
    output.cpu = info.cpu;
    output.state = info.state;
    output.queued = info.queued ? 1u : 0u;
    output.running = info.running ? 1u : 0u;
    output.reserved = 0;
    output.slice_ns = info.slice_ns;
    output.vruntime_ns = info.vruntime_ns;
    output.deadline_ns = info.deadline_ns;
    output.ticks = info.ticks;
    output.switches = info.switches;

    if (!copy_to_user((void *)(uintptr_t)buffer, &output,
                      sizeof(output))) {
        return -UAPI_EFAULT;
    }
    return 0;
}

static long syscall_tracectl(uint64_t command, uint64_t argument,
                             uint64_t arg3, uint64_t arg4, uint64_t arg5,
                             uint64_t arg6)
{
    struct uapi_trace_stats stats;

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;

    statistics.tracectls++;
    if (!container_capable(UAPI_CAP_SYS_TRACE)) {
        return -UAPI_EPERM;
    }
    switch (command) {
    case UAPI_TRACE_CMD_ENABLE:
        trace_set_enabled(true);
        return 0;
    case UAPI_TRACE_CMD_DISABLE:
        trace_set_enabled(false);
        return 0;
    case UAPI_TRACE_CMD_CLEAR:
        trace_clear();
        return 0;
    case UAPI_TRACE_CMD_STATS:
        if (argument == 0 ||
            !user_range_valid(argument, sizeof(stats), true)) {
            return -UAPI_EFAULT;
        }
        if (!trace_get_stats(&stats)) {
            return -UAPI_EINVAL;
        }
        if (!copy_to_user((void *)(uintptr_t)argument, &stats,
                          sizeof(stats))) {
            return -UAPI_EFAULT;
        }
        return 0;
    default:
        return -UAPI_EINVAL;
    }
}

static long syscall_traceread(uint64_t buffer, uint64_t capacity,
                              uint64_t arg3, uint64_t arg4, uint64_t arg5,
                              uint64_t arg6)
{
    struct uapi_trace_record *records;
    size_t bytes;
    uint32_t count;
    uint32_t cpu;

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;

    statistics.tracereads++;
    if (!container_capable(UAPI_CAP_SYS_TRACE)) {
        return -UAPI_EPERM;
    }
    if (capacity == 0) {
        return 0;
    }
    if (buffer == 0) {
        return -UAPI_EFAULT;
    }

    count = capacity > UAPI_TRACE_MAX_READ ? UAPI_TRACE_MAX_READ
                                           : (uint32_t)capacity;
    bytes = (size_t)count * sizeof(struct uapi_trace_record);
    if (!user_range_valid(buffer, bytes, true)) {
        return -UAPI_EFAULT;
    }

    cpu = percpu_index();
    if (cpu >= UAPI_TRACE_MAX_CPUS) {
        return -UAPI_EINVAL;
    }
    records = trace_read_buffer[cpu];
    count = trace_snapshot(records, count);
    if (count != 0 &&
        !copy_to_user((void *)(uintptr_t)buffer, records,
                      (size_t)count * sizeof(struct uapi_trace_record))) {
        return -UAPI_EFAULT;
    }
    return (long)count;
}

static long syscall_yield(uint64_t arg1, uint64_t arg2, uint64_t arg3,
                          uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    (void)arg1;
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;

    statistics.yields++;
    sched_yield();
    return 0;
}

static long syscall_gettid(uint64_t arg1, uint64_t arg2, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct user_thread *thread = user_current_thread();

    (void)arg1;
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;

    statistics.gettid++;
    if (process == NULL || thread == NULL || thread->tid <= 0) {
        return -UAPI_EPERM;
    }
    return thread->tid;
}

static long syscall_mmap(uint64_t address, uint64_t length, uint64_t prot,
                         uint64_t flags, uint64_t fd, uint64_t offset)
{
    struct user_process *process = user_current_process();
    struct vm_file *file = NULL;
    uint64_t aligned;
    uint64_t result;

    statistics.mmaps++;
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    aligned = syscall_align_length(length);
    if (aligned == 0) {
        return -UAPI_EINVAL;
    }
    if ((flags & UAPI_MAP_ANONYMOUS) == 0) {
        struct user_fd *entry;

        if (fd >= USER_MAX_FDS) {
            return -UAPI_EBADF;
        }
        entry = user_fd_get(process, (int)fd);
        if (entry == NULL ||
            (entry->file == NULL && entry->vfs_file == NULL)) {
            return -UAPI_EBADF;
        }
        if (entry->vfs_file != NULL) {
            if ((offset & (KERNEL_PAGE_SIZE - 1u)) != 0 ||
                offset > UINT64_MAX - aligned) {
                return -UAPI_EINVAL;
            }
            if (!vfs_file_reserve(entry->vfs_file, offset + aligned)) {
                return -UAPI_ENOMEM;
            }
            file = vfs_file_cache(entry->vfs_file);
            if (file == NULL) {
                return -UAPI_ENODEV;
            }
        } else {
            file = entry->file;
        }
    }

    if ((flags & UAPI_MAP_FIXED) == 0) {
        address = 0;
    }
    result = address;
    if (!vm_map(process, &result, aligned, prot, flags, file, offset)) {
        return -UAPI_ENOMEM;
    }
    return (long)result;
}

static long syscall_munmap(uint64_t address, uint64_t length, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    uint64_t aligned;

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.munmaps++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    aligned = syscall_align_length(length);
    if (aligned == 0) {
        return -UAPI_EINVAL;
    }
    if (!vm_unmap(process, address, aligned)) {
        return -UAPI_EINVAL;
    }
    return 0;
}

static long syscall_mprotect(uint64_t address, uint64_t length, uint64_t prot,
                             uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    uint64_t aligned;

    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.mprotects++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    aligned = syscall_align_length(length);
    if (aligned == 0) {
        return -UAPI_EINVAL;
    }
    if (!vm_protect(process, address, aligned, prot)) {
        return -UAPI_EINVAL;
    }
    return 0;
}

static long syscall_fork(uint64_t arg1, uint64_t arg2, uint64_t arg3,
                         uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    uint32_t cpu = percpu_index();

    (void)arg1;
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.forks++;

    if (cpu >= KERNEL_MAX_CPUS) {
        return -UAPI_EPERM;
    }
    return user_fork_current(active_frames[cpu]);
}

static long syscall_waitpid(uint64_t pid, uint64_t status, uint64_t options,
                            uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.waits++;
    return user_waitpid_current((int)pid, (int *)(uintptr_t)status,
                                (int)options);
}

static long syscall_memfd_create(uint64_t name, uint64_t size, uint64_t flags,
                                 uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct vm_file *file;
    char kernel_name[SYSCALL_NAME_MAX];
    int fd;

    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.memfds++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (flags != 0) {
        return -UAPI_EINVAL;
    }
    if (!syscall_copy_string(kernel_name, sizeof(kernel_name), name)) {
        return -UAPI_EFAULT;
    }
    file = vm_file_create(kernel_name, size, true);
    if (file == NULL) {
        return -UAPI_ENOMEM;
    }
    fd = user_fd_alloc(process, file);
    if (fd < 0) {
        vm_file_unref(file);
        return fd;
    }
    return fd;
}

static long syscall_open(uint64_t path, uint64_t flags, uint64_t mode,
                        uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct vfs_root root;
    struct vfs_file *file = NULL;
    char kernel_path[VFS_MAX_PATH];
    int fd;
    int status;

    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.opens++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (!syscall_copy_path(kernel_path, path)) {
        return -UAPI_EFAULT;
    }
    if (flags > UINT32_MAX || mode > UINT32_MAX) {
        return -UAPI_EINVAL;
    }
    syscall_root(process, &root);
    status = vfs_open_at(kernel_path, (uint32_t)flags, (uint32_t)mode,
                         syscall_cred(process), &root, &file);
    if (status != 0) {
        return status;
    }
    fd = user_fd_alloc_vfs(process, file);
    if (fd < 0) {
        vfs_file_put(file);
        return fd;
    }
    process->fds[fd].flags = (uint32_t)flags;
    return fd;
}

static long syscall_mkdir(uint64_t path, uint64_t mode, uint64_t arg3,
                          uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct vfs_root root;
    char kernel_path[VFS_MAX_PATH];

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.mkdirs++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (!syscall_copy_path(kernel_path, path)) {
        return -UAPI_EFAULT;
    }
    syscall_root(process, &root);
    return vfs_mkdir_at(kernel_path, (uint32_t)mode, syscall_cred(process),
                        &root);
}

static long syscall_rmdir(uint64_t path, uint64_t arg2, uint64_t arg3,
                          uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct vfs_root root;
    char kernel_path[VFS_MAX_PATH];

    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.rmdirs++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (!syscall_copy_path(kernel_path, path)) {
        return -UAPI_EFAULT;
    }
    syscall_root(process, &root);
    return vfs_rmdir_at(kernel_path, syscall_cred(process), &root);
}

static long syscall_unlink(uint64_t path, uint64_t arg2, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct vfs_root root;
    char kernel_path[VFS_MAX_PATH];

    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.unlinks++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (!syscall_copy_path(kernel_path, path)) {
        return -UAPI_EFAULT;
    }
    syscall_root(process, &root);
    return vfs_unlink_at(kernel_path, syscall_cred(process), &root);
}

static long syscall_rename(uint64_t old_path, uint64_t new_path, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct vfs_root root;
    char kernel_old[VFS_MAX_PATH];
    char kernel_new[VFS_MAX_PATH];

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.renames++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (!syscall_copy_path(kernel_old, old_path) ||
        !syscall_copy_path(kernel_new, new_path)) {
        return -UAPI_EFAULT;
    }
    syscall_root(process, &root);
    return vfs_rename_at(kernel_old, kernel_new, syscall_cred(process), &root);
}

static long syscall_truncate(uint64_t path, uint64_t size, uint64_t arg3,
                             uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct vfs_root root;
    char kernel_path[VFS_MAX_PATH];

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.truncates++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (!syscall_copy_path(kernel_path, path)) {
        return -UAPI_EFAULT;
    }
    syscall_root(process, &root);
    return vfs_truncate_at(kernel_path, size, syscall_cred(process), &root);
}

static long syscall_ftruncate(uint64_t fd, uint64_t size, uint64_t arg3,
                              uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct user_fd *entry;

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.truncates++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (fd >= USER_MAX_FDS) {
        return -UAPI_EBADF;
    }
    entry = user_fd_get(process, (int)fd);
    if (entry == NULL) {
        return -UAPI_EBADF;
    }
    if (entry->vfs_file == NULL) {
        return -UAPI_EINVAL;
    }
    return vfs_file_truncate(entry->vfs_file, size);
}

static long syscall_getdents(uint64_t fd, uint64_t buffer, uint64_t count,
                             uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct user_fd *entry;
    struct uapi_dirent entries[8];
    size_t capacity;
    long result;

    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.getdents++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (fd >= USER_MAX_FDS) {
        return -UAPI_EBADF;
    }
    entry = user_fd_get(process, (int)fd);
    if (entry == NULL || entry->vfs_file == NULL) {
        return -UAPI_EBADF;
    }
    capacity = count < sizeof(entries) ? (size_t)count : sizeof(entries);
    result = vfs_getdents(entry->vfs_file, entries, capacity);
    if (result < 0) {
        return result;
    }
    if (result > 0 &&
        !copy_to_user((void *)(uintptr_t)buffer, entries, (size_t)result)) {
        return -UAPI_EFAULT;
    }
    return result;
}

static long syscall_stat(uint64_t path, uint64_t buffer, uint64_t arg3,
                         uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct vfs_root root;
    struct uapi_stat status_buffer;
    char kernel_path[VFS_MAX_PATH];
    int status;

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.stats++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (buffer == 0) {
        return -UAPI_EFAULT;
    }
    if (!syscall_copy_path(kernel_path, path)) {
        return -UAPI_EFAULT;
    }
    syscall_root(process, &root);
    status = vfs_stat_at(kernel_path, &status_buffer, syscall_cred(process),
                         &root);
    if (status != 0) {
        return status;
    }
    if (!copy_to_user((void *)(uintptr_t)buffer, &status_buffer,
                      sizeof(status_buffer))) {
        return -UAPI_EFAULT;
    }
    return 0;
}

static long syscall_fstat(uint64_t fd, uint64_t buffer, uint64_t arg3,
                          uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct user_fd *entry;
    struct uapi_stat status_buffer;
    int status;

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.stats++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (fd >= USER_MAX_FDS || buffer == 0) {
        return -UAPI_EBADF;
    }
    entry = user_fd_get(process, (int)fd);
    if (entry == NULL || entry->vfs_file == NULL) {
        return -UAPI_EBADF;
    }
    status = vfs_fstat(entry->vfs_file, &status_buffer);
    if (status != 0) {
        return status;
    }
    if (!copy_to_user((void *)(uintptr_t)buffer, &status_buffer,
                      sizeof(status_buffer))) {
        return -UAPI_EFAULT;
    }
    return 0;
}

static long syscall_fsync(uint64_t fd, uint64_t arg2, uint64_t arg3,
                          uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct user_fd *entry;

    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.fsyncs++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (fd >= USER_MAX_FDS) {
        return -UAPI_EBADF;
    }
    entry = user_fd_get(process, (int)fd);
    if (entry == NULL || entry->vfs_file == NULL) {
        return -UAPI_EBADF;
    }
    return vfs_fsync(entry->vfs_file);
}

static long syscall_chmod(uint64_t path, uint64_t mode, uint64_t arg3,
                          uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct vfs_root root;
    char kernel_path[VFS_MAX_PATH];

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.chmods++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (!syscall_copy_path(kernel_path, path)) {
        return -UAPI_EFAULT;
    }
    syscall_root(process, &root);
    return vfs_chmod_at(kernel_path, (uint32_t)mode, syscall_cred(process),
                        &root);
}

static long syscall_mount(uint64_t source, uint64_t target, uint64_t type,
                          uint64_t flags, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct vfs_root root;
    char kernel_source[VFS_MAX_PATH];
    char kernel_target[VFS_MAX_PATH];
    char kernel_type[16];
    char kernel_data[512];
    bool bind;
    bool recursive;
    bool readonly;
    bool mounted;

    (void)arg6;
    statistics.mounts++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (!container_capable(UAPI_CAP_SYS_ADMIN)) {
        return -UAPI_EPERM;
    }
    if ((flags & ~(uint64_t)(UAPI_MS_RDONLY | UAPI_MS_BIND |
                             UAPI_MS_REC)) != 0) {
        return -UAPI_EINVAL;
    }
    bind = (flags & UAPI_MS_BIND) != 0;
    recursive = (flags & UAPI_MS_REC) != 0;
    readonly = (flags & UAPI_MS_RDONLY) != 0;
    if (recursive && !bind) {
        return -UAPI_EINVAL;
    }
    if (!syscall_copy_path(kernel_source, source) ||
        !syscall_copy_path(kernel_target, target) ||
        !syscall_copy_string(kernel_type, sizeof(kernel_type), type)) {
        return -UAPI_EFAULT;
    }
    syscall_root(process, &root);
    if (bind) {
        mounted = vfs_bind_mount_at(kernel_source, kernel_target, recursive,
                                    readonly, &root);
    } else if (strcmp(kernel_type, "overlay") == 0) {
        if (!syscall_copy_string(kernel_data, sizeof(kernel_data), arg5)) {
            return -UAPI_EFAULT;
        }
        mounted = vfs_mount_overlay_at(kernel_source, kernel_target,
                                       kernel_data, &root, readonly);
    } else if (strcmp(kernel_type, "tmpfs") == 0) {
        if (readonly) {
            return -UAPI_EINVAL;
        }
        mounted = vfs_mount_tmpfs_at(kernel_target, &root);
    } else if (strcmp(kernel_type, "kfs") == 0) {
        struct block_device *device;

        /*
         * Block-backed mounts need CAP_SYS_ADMIN in the initial user
         * namespace. A container's own CAP_SYS_ADMIN cannot expose host
         * storage inside its private mount tree.
         */
        if (ns_current_user() != user_ns_initial() ||
            !container_capable(UAPI_CAP_SYS_RAWIO)) {
            return -UAPI_EPERM;
        }
        if (readonly) {
            return -UAPI_EINVAL;
        }
        device = block_find(kernel_source);
        if (device == NULL) {
            return -UAPI_ENODEV;
        }
        mounted = vfs_mount_kfs_at(kernel_target, device, &root);
    } else {
        return -UAPI_ENODEV;
    }
    if (!mounted) {
        return vfs_mount_count() >= VFS_MAX_MOUNTS ? -UAPI_ENOSPC
                                                   : -UAPI_EINVAL;
    }
    return 0;
}

static long syscall_umount(uint64_t target, uint64_t flags, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct vfs_root root;
    char kernel_target[VFS_MAX_PATH];

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.umounts++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (!container_capable(UAPI_CAP_SYS_ADMIN)) {
        return -UAPI_EPERM;
    }
    if (!syscall_copy_path(kernel_target, target)) {
        return -UAPI_EFAULT;
    }
    syscall_root(process, &root);
    return vfs_umount_at(kernel_target, flags != 0, &root) ? 0 : -UAPI_EBUSY;
}

static long syscall_socket(uint64_t domain, uint64_t type, uint64_t protocol,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct net_socket *socket;
    int fd;

    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.sockets++;
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (domain != UAPI_AF_INET && domain != UAPI_AF_INET6) {
        return -UAPI_EAFNOSUPPORT;
    }
    if (type > 255u || protocol > 255u) {
        return -UAPI_EPROTONOSUPPORT;
    }
    socket = net_socket_alloc((uint8_t)domain, (uint8_t)type,
                              (uint8_t)protocol);
    if (socket == NULL) {
        return -UAPI_EPROTONOSUPPORT;
    }
    socket->owner_pid = process->pid;
    fd = user_fd_alloc_socket(process, socket);
    if (fd < 0) {
        net_socket_unref(socket);
        return fd;
    }
    return fd;
}

static long syscall_bind(uint64_t fd, uint64_t address, uint64_t length,
                         uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct user_fd *entry;
    struct net_addr net_address;

    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.binds++;
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    entry = user_fd_get(process, (int)fd);
    if (entry == NULL || entry->socket == NULL) {
        return -UAPI_EBADF;
    }
    if (!syscall_sockaddr_from_user(address, length, &net_address)) {
        return -UAPI_EINVAL;
    }
    return net_socket_bind(entry->socket, &net_address);
}

static long syscall_connect(uint64_t fd, uint64_t address, uint64_t length,
                            uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct user_fd *entry;
    struct net_addr net_address;

    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.connects++;
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    entry = user_fd_get(process, (int)fd);
    if (entry == NULL || entry->socket == NULL) {
        return -UAPI_EBADF;
    }
    if (!syscall_sockaddr_from_user(address, length, &net_address)) {
        return -UAPI_EINVAL;
    }
    return net_socket_connect(entry->socket, &net_address);
}

static long syscall_listen(uint64_t fd, uint64_t backlog, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct user_fd *entry;

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.listens++;
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    entry = user_fd_get(process, (int)fd);
    if (entry == NULL || entry->socket == NULL) {
        return -UAPI_EBADF;
    }
    return net_socket_listen(entry->socket, (uint32_t)backlog);
}

static long syscall_accept(uint64_t fd, uint64_t address,
                           uint64_t length_address, uint64_t arg4,
                           uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct user_fd *entry;
    struct net_socket *child;
    struct net_addr peer;
    int new_fd;

    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.accepts++;
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    entry = user_fd_get(process, (int)fd);
    if (entry == NULL || entry->socket == NULL) {
        return -UAPI_EBADF;
    }
    child = net_socket_accept(entry->socket, NET_ACCEPT_TIMEOUT_MS);
    if (child == NULL) {
        return -UAPI_EAGAIN;
    }
    new_fd = user_fd_alloc_socket(process, child);
    if (new_fd < 0) {
        net_socket_unref(child);
        return new_fd;
    }
    child->owner_pid = process->pid;
    if (address != 0) {
        memset(&peer, 0, sizeof(peer));
        peer.family = child->domain;
        peer.port = child->remote_port;
        peer.ipv4 = child->remote_ipv4;
        memcpy(peer.ipv6, child->remote_ipv6, 16u);
        if (!syscall_sockaddr_to_user(address, length_address, &peer)) {
            user_fd_close(process, new_fd);
            return -UAPI_EFAULT;
        }
    }
    return new_fd;
}

static long syscall_sendto(uint64_t fd, uint64_t buffer, uint64_t count,
                           uint64_t flags, uint64_t address,
                           uint64_t length)
{
    struct user_process *process = user_current_process();
    struct user_fd *entry;
    struct net_addr destination;
    struct net_addr *destination_pointer = NULL;
    uint8_t kernel_buffer[NET_MTU];
    long result;

    statistics.sendtos++;
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    entry = user_fd_get(process, (int)fd);
    if (entry == NULL || entry->socket == NULL) {
        return -UAPI_EBADF;
    }
    if (count == 0) {
        return 0;
    }
    if (count > sizeof(kernel_buffer)) {
        return -UAPI_EMSGSIZE;
    }
    if (!user_range_valid(buffer, (size_t)count, false)) {
        return -UAPI_EFAULT;
    }
    if (!copy_from_user(kernel_buffer, (const void *)(uintptr_t)buffer,
                        (size_t)count)) {
        return -UAPI_EFAULT;
    }
    if (address != 0) {
        if (!syscall_sockaddr_from_user(address, length, &destination)) {
            return -UAPI_EINVAL;
        }
        destination_pointer = &destination;
    }
    result = net_socket_sendto(entry->socket, kernel_buffer, (size_t)count,
                               (uint32_t)flags, destination_pointer,
                               NET_SOCKET_TIMEOUT_MS);
    return result;
}

static long syscall_recvfrom(uint64_t fd, uint64_t buffer, uint64_t count,
                             uint64_t flags, uint64_t address,
                             uint64_t length_address)
{
    struct user_process *process = user_current_process();
    struct user_fd *entry;
    struct net_addr source;
    uint8_t kernel_buffer[NET_MTU];
    size_t capacity;
    long result;

    statistics.recvfroms++;
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    entry = user_fd_get(process, (int)fd);
    if (entry == NULL || entry->socket == NULL) {
        return -UAPI_EBADF;
    }
    if (count == 0) {
        return 0;
    }
    capacity = (size_t)count;
    if (capacity > sizeof(kernel_buffer)) {
        capacity = sizeof(kernel_buffer);
    }
    if (!user_range_valid(buffer, capacity, true)) {
        return -UAPI_EFAULT;
    }
    memset(&source, 0, sizeof(source));
    result = net_socket_recvfrom(entry->socket, kernel_buffer, capacity,
                                 (uint32_t)flags, &source,
                                 NET_SOCKET_TIMEOUT_MS);
    if (result < 0) {
        return result;
    }
    if (address != 0 &&
        !syscall_sockaddr_to_user(address, length_address, &source)) {
        return -UAPI_EFAULT;
    }
    if (result != 0 &&
        !copy_to_user((void *)(uintptr_t)buffer, kernel_buffer,
                      (size_t)result)) {
        return -UAPI_EFAULT;
    }
    return result;
}

static long syscall_send(uint64_t fd, uint64_t buffer, uint64_t count,
                         uint64_t flags, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct user_fd *entry;
    uint8_t kernel_buffer[NET_MTU];
    long result;

    (void)arg5;
    (void)arg6;
    statistics.sends++;
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    entry = user_fd_get(process, (int)fd);
    if (entry == NULL || entry->socket == NULL) {
        return -UAPI_EBADF;
    }
    if (count == 0) {
        return 0;
    }
    if (count > sizeof(kernel_buffer)) {
        return -UAPI_EMSGSIZE;
    }
    if (!user_range_valid(buffer, (size_t)count, false) ||
        !copy_from_user(kernel_buffer, (const void *)(uintptr_t)buffer,
                        (size_t)count)) {
        return -UAPI_EFAULT;
    }
    result = net_socket_send(entry->socket, kernel_buffer, (size_t)count,
                             (uint32_t)flags, NET_SOCKET_TIMEOUT_MS);
    return result;
}

static long syscall_recv(uint64_t fd, uint64_t buffer, uint64_t count,
                         uint64_t flags, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct user_fd *entry;
    uint8_t kernel_buffer[NET_MTU];
    size_t capacity;
    long result;

    (void)arg5;
    (void)arg6;
    statistics.recvs++;
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    entry = user_fd_get(process, (int)fd);
    if (entry == NULL || entry->socket == NULL) {
        return -UAPI_EBADF;
    }
    if (count == 0) {
        return 0;
    }
    capacity = (size_t)count;
    if (capacity > sizeof(kernel_buffer)) {
        capacity = sizeof(kernel_buffer);
    }
    if (!user_range_valid(buffer, capacity, true)) {
        return -UAPI_EFAULT;
    }
    result = net_socket_recv(entry->socket, kernel_buffer, capacity,
                             (uint32_t)flags, NET_SOCKET_TIMEOUT_MS);
    if (result < 0) {
        return result;
    }
    if (result != 0 &&
        !copy_to_user((void *)(uintptr_t)buffer, kernel_buffer,
                      (size_t)result)) {
        return -UAPI_EFAULT;
    }
    return result;
}

static long syscall_container_create(uint64_t name, uint64_t limits_address,
                                     uint64_t caps, uint64_t id_address,
                                     uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct uapi_container_limits limits;
    const struct uapi_container_limits *limits_ptr = NULL;
    char kernel_name[UAPI_CONTAINER_NAME_MAX];
    uint32_t id = 0;
    long result;

    (void)arg5;
    (void)arg6;
    statistics.container_creates++;
    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (id_address == 0 ||
        !user_range_valid(id_address, sizeof(id), true)) {
        return -UAPI_EFAULT;
    }
    if (name != 0) {
        if (!syscall_copy_string(kernel_name, sizeof(kernel_name), name)) {
            return -UAPI_EFAULT;
        }
    } else {
        kernel_name[0] = '\0';
    }
    if (limits_address != 0) {
        if (!user_range_valid(limits_address, sizeof(limits), false) ||
            !copy_from_user(&limits,
                            (const void *)(uintptr_t)limits_address,
                            sizeof(limits))) {
            return -UAPI_EFAULT;
        }
        limits_ptr = &limits;
    }
    result = container_create(name != 0 ? kernel_name : NULL, limits_ptr,
                              caps, &id);
    if (result < 0) {
        return result;
    }
    if (!copy_to_user((void *)(uintptr_t)id_address, &id, sizeof(id))) {
        (void)container_destroy(id);
        return -UAPI_EFAULT;
    }
    return 0;
}

static long syscall_container_enter(uint64_t id, uint64_t arg2,
                                    uint64_t arg3, uint64_t arg4,
                                    uint64_t arg5, uint64_t arg6)
{
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.container_enters++;
    if (id > UINT32_MAX) {
        return -UAPI_EINVAL;
    }
    return container_enter((uint32_t)id);
}

static long syscall_container_info(uint64_t id, uint64_t info_address,
                                   uint64_t arg3, uint64_t arg4,
                                   uint64_t arg5, uint64_t arg6)
{
    struct uapi_container_info info;
    long result;

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.container_infos++;
    if (id > UINT32_MAX) {
        return -UAPI_EINVAL;
    }
    if (info_address == 0 ||
        !user_range_valid(info_address, sizeof(info), true)) {
        return -UAPI_EFAULT;
    }
    result = container_info((uint32_t)id, &info);
    if (result < 0) {
        return result;
    }
    if (!copy_to_user((void *)(uintptr_t)info_address, &info,
                      sizeof(info))) {
        return -UAPI_EFAULT;
    }
    return 0;
}

static long syscall_container_limits(uint64_t id, uint64_t limits_address,
                                     uint64_t arg3, uint64_t arg4,
                                     uint64_t arg5, uint64_t arg6)
{
    struct uapi_container_limits limits;

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.container_limits++;
    if (id > UINT32_MAX) {
        return -UAPI_EINVAL;
    }
    if (limits_address == 0 ||
        !user_range_valid(limits_address, sizeof(limits), false) ||
        !copy_from_user(&limits, (const void *)(uintptr_t)limits_address,
                        sizeof(limits))) {
        return -UAPI_EFAULT;
    }
    return container_set_limits((uint32_t)id, &limits);
}

static long syscall_container_destroy(uint64_t id, uint64_t arg2,
                                      uint64_t arg3, uint64_t arg4,
                                      uint64_t arg5, uint64_t arg6)
{
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.container_destroys++;
    if (id > UINT32_MAX) {
        return -UAPI_EINVAL;
    }
    return container_destroy((uint32_t)id);
}

static long syscall_seccomp(uint64_t allow_low, uint64_t allow_high,
                            uint64_t arg3, uint64_t arg4, uint64_t arg5,
                            uint64_t arg6)
{
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.seccomps++;
    return container_seccomp_install(user_current_process(), allow_low,
                                     allow_high);
}

static long syscall_capget(uint64_t caps_address, uint64_t arg2, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    uint64_t caps;

    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.capgets++;
    if (caps_address == 0 ||
        !user_range_valid(caps_address, sizeof(caps), true)) {
        return -UAPI_EFAULT;
    }
    if (container_capget(&caps) != 0) {
        return -UAPI_EPERM;
    }
    if (!copy_to_user((void *)(uintptr_t)caps_address, &caps,
                      sizeof(caps))) {
        return -UAPI_EFAULT;
    }
    return 0;
}

static long syscall_chroot(uint64_t path, uint64_t arg2, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct vfs_root base;
    struct vfs_dentry *root = NULL;
    char kernel_path[VFS_MAX_PATH];
    long result;

    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.chroots++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (!container_capable(UAPI_CAP_SYS_CHROOT)) {
        return -UAPI_EPERM;
    }
    if (path == 0) {
        return -UAPI_EFAULT;
    }
    if (!syscall_copy_path(kernel_path, path)) {
        return -UAPI_EFAULT;
    }
    base.ns = process->nsproxy != NULL ? nsproxy_mnt(process->nsproxy)
                                       : NULL;
    base.dentry = process->fs_root;
    result = vfs_chroot_at(kernel_path, syscall_cred(process), &base, &root);
    if (result != 0) {
        return result;
    }
    vfs_dentry_put(process->fs_root);
    process->fs_root = root;
    return 0;
}

static long syscall_container_rootfs(uint64_t id, uint64_t image,
                                     uint64_t size, uint64_t arg4,
                                     uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    void *kernel_image;
    long result;

    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.container_rootfs++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (id > UINT32_MAX) {
        return -UAPI_EINVAL;
    }
    if (size == 0) {
        return -UAPI_EINVAL;
    }
    if (size > UAPI_CONTAINER_ROOTFS_MAX) {
        return -UAPI_E2BIG;
    }
    if (image == 0 ||
        !user_range_valid(image, (size_t)size, false)) {
        return -UAPI_EFAULT;
    }
    kernel_image = heap_alloc((size_t)size);
    if (kernel_image == NULL) {
        return -UAPI_ENOMEM;
    }
    if (!copy_from_user(kernel_image, (const void *)(uintptr_t)image,
                        (size_t)size)) {
        heap_free(kernel_image);
        return -UAPI_EFAULT;
    }
    result = container_rootfs((uint32_t)id, kernel_image, (size_t)size);
    heap_free(kernel_image);
    return result;
}

static long syscall_audit_info(uint64_t address, uint64_t arg2,
                               uint64_t arg3, uint64_t arg4,
                               uint64_t arg5, uint64_t arg6)
{
    struct uapi_audit_info info;
    struct audit_info snapshot;

    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.audit_infos++;

    if (!syscall_initial_admin()) {
        statistics.audit_denials++;
        return -UAPI_EPERM;
    }
    if (address == 0 ||
        !user_range_valid(address, sizeof(info), true)) {
        return -UAPI_EFAULT;
    }

    audit_get_info(&snapshot);
    info.capacity = snapshot.capacity;
    info.latest = snapshot.latest;
    info.oldest = snapshot.oldest;
    info.overwrites = snapshot.overwrites;
    if (!copy_to_user((void *)(uintptr_t)address, &info, sizeof(info))) {
        return -UAPI_EFAULT;
    }
    return 0;
}

static long syscall_audit_read(uint64_t sequence, uint64_t address,
                               uint64_t arg3, uint64_t arg4,
                               uint64_t arg5, uint64_t arg6)
{
    struct uapi_audit_record output;
    struct audit_record record;

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.audit_reads++;

    if (!syscall_initial_admin()) {
        statistics.audit_denials++;
        return -UAPI_EPERM;
    }
    if (address == 0 ||
        !user_range_valid(address, sizeof(output), true)) {
        return -UAPI_EFAULT;
    }
    if (!audit_read(sequence, &record)) {
        return 0;
    }

    output.sequence = record.sequence;
    output.timestamp = record.timestamp;
    output.type = record.type;
    output.status = record.status;
    output.subject = record.subject;
    output.detail = record.detail;
    if (!copy_to_user((void *)(uintptr_t)address, &output, sizeof(output))) {
        return -UAPI_EFAULT;
    }
    return 1;
}

static long syscall_audit_sync(uint64_t arg1, uint64_t arg2,
                               uint64_t arg3, uint64_t arg4,
                               uint64_t arg5, uint64_t arg6)
{
    (void)arg1;
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.audit_syncs++;

    if (!syscall_initial_admin()) {
        statistics.audit_denials++;
        return -UAPI_EPERM;
    }
    return audit_persist_sync();
}

static long syscall_audit_stream(uint64_t index, uint64_t address,
                                 uint64_t arg3, uint64_t arg4,
                                 uint64_t arg5, uint64_t arg6)
{
    struct uapi_audit_entry output;
    struct audit_log_entry entry;
    long result;

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.audit_streams++;

    if (!syscall_initial_admin()) {
        statistics.audit_denials++;
        return -UAPI_EPERM;
    }
    if (address == 0 ||
        !user_range_valid(address, sizeof(output), true)) {
        return -UAPI_EFAULT;
    }
    result = audit_persist_stream(index, &entry);
    if (result <= 0) {
        return result;
    }

    output.boot_id = entry.boot_id;
    output.sequence = entry.sequence;
    output.timestamp = entry.timestamp;
    output.type = entry.type;
    output.status = entry.status;
    output.subject = entry.subject;
    output.detail = entry.detail;
    if (!copy_to_user((void *)(uintptr_t)address, &output, sizeof(output))) {
        return -UAPI_EFAULT;
    }
    return 1;
}

static long syscall_spec_info(uint64_t address, uint64_t arg2,
                              uint64_t arg3, uint64_t arg4,
                              uint64_t arg5, uint64_t arg6)
{
    struct uapi_spec_info info;
    struct user_process *process = user_current_process();

    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.spec_infos++;

    if (address == 0 ||
        !user_range_valid(address, sizeof(info), true)) {
        return -UAPI_EFAULT;
    }
    if (!speculation_fill_info(
            &info, process != NULL ? process->ssbd_policy
                                   : (uint32_t)UAPI_SPEC_SSBD_AUTO)) {
        return -UAPI_EINVAL;
    }
    if (!copy_to_user((void *)(uintptr_t)address, &info, sizeof(info))) {
        return -UAPI_EFAULT;
    }
    return 0;
}

static long syscall_spec_control(uint64_t policy, uint64_t arg2,
                                 uint64_t arg3, uint64_t arg4,
                                 uint64_t arg5, uint64_t arg6)
{
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.spec_controls++;

    /*
     * Validate the full 64-bit argument before narrowing so a value such as
     * 0x1_0000_0000 cannot alias AUTO.
     */
    if (policy > UAPI_SPEC_SSBD_POLICY_MAX) {
        return -UAPI_EINVAL;
    }
    return speculation_process_control(user_current_process(),
                                       (uint32_t)policy);
}

static long syscall_lockdown_get(uint64_t arg1, uint64_t arg2,
                                 uint64_t arg3, uint64_t arg4,
                                 uint64_t arg5, uint64_t arg6)
{
    (void)arg1;
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.lockdown_gets++;
    return (long)lockdown_get();
}

static long syscall_lockdown_set(uint64_t level, uint64_t arg2,
                                 uint64_t arg3, uint64_t arg4,
                                 uint64_t arg5, uint64_t arg6)
{
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.lockdown_sets++;

    if (!syscall_initial_admin()) {
        statistics.lockdown_denials++;
        (void)audit_emit(AUDIT_TYPE_LOCKDOWN_PRIVILEGE, -UAPI_EPERM, level,
                         (uint64_t)lockdown_get());
        return -UAPI_EPERM;
    }
    if (level > UAPI_LOCKDOWN_MAX) {
        return -UAPI_EINVAL;
    }
    return lockdown_set((enum lockdown_level)level);
}

static long syscall_attest_quote(uint64_t nonce_address, uint64_t nonce_size,
                                 uint64_t pcr_mask, uint64_t output_address,
                                 uint64_t output_size, uint64_t flags)
{
    uint8_t nonce[UAPI_ATTEST_NONCE_MAX];
    uint8_t *buffer;
    size_t written = 0u;
    int status;

    if (flags != 0u || nonce_address == 0u || nonce_size == 0u ||
        nonce_size > UAPI_ATTEST_NONCE_MAX || output_address == 0u) {
        return -UAPI_EINVAL;
    }
    if (!copy_from_user(nonce, (const void *)(uintptr_t)nonce_address,
                        (size_t)nonce_size)) {
        return -UAPI_EFAULT;
    }
    buffer = heap_alloc(ATTEST_QUOTE_BUFFER_MAX);
    if (buffer == NULL) {
        return -UAPI_ENOMEM;
    }
    status = attest_quote(ATTEST_BACKEND_TPM, nonce, (size_t)nonce_size,
                          (uint32_t)pcr_mask, buffer, ATTEST_QUOTE_BUFFER_MAX,
                          &written);
    if (status == 0 &&
        (written > output_size ||
         !copy_to_user((void *)(uintptr_t)output_address, buffer, written))) {
        status = -UAPI_EFAULT;
    }
    heap_free(buffer);
    return status != 0 ? status : (long)written;
}

static long syscall_attest_log(uint64_t kind, uint64_t offset,
                               uint64_t output_address, uint64_t capacity,
                               uint64_t flags, uint64_t reserved)
{
    uint8_t *buffer;
    size_t total = 0u;
    size_t request;
    size_t written = 0u;
    int status;

    if (flags != 0u || reserved != 0u || kind > UAPI_ATTEST_LOG_KIND_KERNEL) {
        return -UAPI_EINVAL;
    }
    if (output_address == 0u && capacity == 0u) {
        status = attest_log_total((enum attest_log_kind)kind, &total);
        return status != 0 ? status : (long)total;
    }
    if (output_address == 0u ||
        capacity < UAPI_ATTEST_LOG_HEADER_SIZE) {
        return -UAPI_EINVAL;
    }
    request = capacity;
    if (request > UAPI_ATTEST_LOG_CHUNK_MAX) {
        request = UAPI_ATTEST_LOG_CHUNK_MAX;
    }
    if (!user_range_valid(output_address, request, true)) {
        return -UAPI_EFAULT;
    }
    buffer = heap_alloc(request);
    if (buffer == NULL) {
        return -UAPI_ENOMEM;
    }
    status = attest_log_read((enum attest_log_kind)kind, (size_t)offset, buffer,
                             request, &written);
    if (status == 0 &&
        (written > capacity ||
         !copy_to_user((void *)(uintptr_t)output_address, buffer, written))) {
        status = -UAPI_EFAULT;
    }
    heap_free(buffer);
    return status != 0 ? status : (long)written;
}

/*
 * M45: path 0 queries status; any other path applies that signed bundle.
 * An optional status buffer reports the post-call serial. Root in the initial
 * user namespace is required even for a query so the gate is uniform.
 */
static long syscall_revocation_apply(uint64_t path_address,
                                     uint64_t output_address,
                                     uint64_t output_size, uint64_t flags,
                                     uint64_t reserved1,
                                     uint64_t reserved2)
{
    struct uapi_revocation_status status_buffer;
    char path[VFS_MAX_PATH];
    const char *error = NULL;
    int status = 0;

    if (flags != 0u || reserved1 != 0u || reserved2 != 0u) {
        return -UAPI_EINVAL;
    }
    if (output_address != 0u && output_size < sizeof(status_buffer)) {
        return -UAPI_EINVAL;
    }
    if (!syscall_initial_admin()) {
        (void)audit_emit(AUDIT_TYPE_REVOCATION_DENIED, -UAPI_EPERM,
                         path_address, 1u);
        return -UAPI_EPERM;
    }
    if (path_address != 0u) {
        if (!syscall_copy_path(path, path_address)) {
            return -UAPI_EFAULT;
        }
        if (path[0] == '\0') {
            return -UAPI_EINVAL;
        }
        status = revocation_apply_path(path, true, &error);
    }
    if (status != 0) {
        return status;
    }
    if (output_address != 0u) {
        revocation_status_get(&status_buffer);
        if (!copy_to_user((void *)(uintptr_t)output_address, &status_buffer,
                          sizeof(status_buffer))) {
            return -UAPI_EFAULT;
        }
    }
    return 0;
}

/*
 * Copy one exec string and require its terminator inside the slot. Unlike
 * syscall_copy_string(), truncation is an error: exec must not silently
 * change an argv/env value.
 */
static long syscall_copy_exec_string(char *destination, size_t size,
                                     uint64_t source)
{
    for (size_t i = 0; i < size; i++) {
        char byte;

        if (!copy_from_user(&byte, (const void *)(uintptr_t)(source + i), 1)) {
            return -UAPI_EFAULT;
        }
        destination[i] = byte;
        if (byte == '\0') {
            return 0;
        }
    }
    return -UAPI_E2BIG;
}

/*
 * Copy one bounded exec vector (argv or envp). The storage is a contiguous
 * kernel buffer with one UAPI_EXEC_MAX_STRING-byte slot per entry. A NULL
 * vector means an empty vector. An over-limit vector is reported as E2BIG
 * before any image state changes.
 */
static long syscall_copy_exec_vector(uint64_t vector, char *storage,
                                     size_t max_count,
                                     const char **result, size_t *count)
{
    size_t index;

    if (count == NULL || result == NULL) {
        return -UAPI_EINVAL;
    }
    *count = 0;
    if (vector == 0) {
        return 0;
    }

    for (index = 0; index < max_count; index++) {
        uint64_t item = 0;

        if (!copy_from_user(&item,
                            (const void *)(uintptr_t)(vector + index * 8u),
                            sizeof(item))) {
            return -UAPI_EFAULT;
        }
        if (item == 0) {
            *count = index;
            return 0;
        }
        {
            long status = syscall_copy_exec_string(
                storage + index * UAPI_EXEC_MAX_STRING, UAPI_EXEC_MAX_STRING,
                item);

            if (status != 0) {
                return status;
            }
        }
        result[index] = storage + index * UAPI_EXEC_MAX_STRING;
    }

    {
        uint64_t terminator = 0;

        if (!copy_from_user(&terminator,
                            (const void *)(uintptr_t)(vector +
                                                      max_count * 8u),
                            sizeof(terminator))) {
            return -UAPI_EFAULT;
        }
        if (terminator != 0) {
            return -UAPI_E2BIG;
        }
    }
    *count = max_count;
    return 0;
}

static long syscall_execve(uint64_t path, uint64_t argv, uint64_t envp,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    struct syscall_frame *frame = syscall_active_frame();
    struct vfs_root root;
    struct vfs_file *file = NULL;
    struct uapi_stat status;
    struct vfs_cred cred;
    const char *arguments[UAPI_EXEC_MAX_ARGS];
    const char *environment[UAPI_EXEC_MAX_ENV];
    char *vector_storage = NULL;
    uint8_t *image = NULL;
    char kernel_path[VFS_MAX_PATH];
    size_t argument_count = 0;
    size_t environment_count = 0;
    long result;

    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.execs++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (frame == NULL || path == 0) {
        return -UAPI_EFAULT;
    }
    if (!syscall_copy_path(kernel_path, path)) {
        return -UAPI_EFAULT;
    }

    vector_storage = heap_alloc(2u * UAPI_EXEC_MAX_ARGS *
                                UAPI_EXEC_MAX_STRING);
    if (vector_storage == NULL) {
        return -UAPI_ENOMEM;
    }
    result = syscall_copy_exec_vector(argv, vector_storage,
                                      UAPI_EXEC_MAX_ARGS, arguments,
                                      &argument_count);
    if (result == 0) {
        result = syscall_copy_exec_vector(
            envp, vector_storage +
                      UAPI_EXEC_MAX_ARGS * UAPI_EXEC_MAX_STRING,
            UAPI_EXEC_MAX_ENV, environment, &environment_count);
    }
    if (result != 0) {
        heap_free(vector_storage);
        return result;
    }

    syscall_root(process, &root);
    cred = syscall_cred(process);
    result = vfs_open_at(kernel_path, UAPI_O_RDONLY, 0u, cred, &root, &file);
    if (result != 0) {
        heap_free(vector_storage);
        return result;
    }
    result = vfs_fstat(file, &status);
    if (result != 0) {
        goto fail;
    }

    /*
     * M47 executes regular files only. Every execute-bit check is explicit:
     * a mode with no x bit is denied even to the initial uid 0, and a caller
     * without namespace-mapped execute permission is denied by the VFS
     * helper. Directories and special files are rejected as EACCES.
     */
    if ((status.mode & UAPI_S_IFMT) != UAPI_S_IFREG ||
        (status.mode & 0111u) == 0u ||
        !vfs_permission_mode(status.mode, status.uid, status.gid,
                             VFS_MAY_EXEC, cred)) {
        result = -UAPI_EACCES;
        goto fail;
    }
    if (status.size == 0u) {
        result = -UAPI_ENOEXEC;
        goto fail;
    }
    if (status.size > UAPI_EXEC_MAX_IMAGE) {
        result = -UAPI_E2BIG;
        goto fail;
    }

    image = heap_alloc((size_t)status.size);
    if (image == NULL) {
        result = -UAPI_ENOMEM;
        goto fail;
    }
    result = vfs_read(file, 0, image, (size_t)status.size);
    if (result != (long)status.size) {
        result = result < 0 ? result : -UAPI_EIO;
        goto fail;
    }

    result = user_exec_current(frame, image, (size_t)status.size, arguments,
                               argument_count, environment,
                               environment_count);
    if (result != 0) {
        goto fail;
    }

    /*
     * Success never returns to this image, but the syscall must still drop
     * its temporary references before the rewritten frame is resumed.
     */
    heap_free(image);
    vfs_file_put(file);
    heap_free(vector_storage);
    return 0;

fail:
    heap_free(image);
    vfs_file_put(file);
    heap_free(vector_storage);
    return result;
}

static long syscall_sigaction(uint64_t signal, uint64_t action,
                              uint64_t old_action, uint64_t arg4,
                              uint64_t arg5, uint64_t arg6)
{
    (void)arg4;
    (void)arg5;
    (void)arg6;
    if (signal > INT32_MAX) {
        return -UAPI_EINVAL;
    }
    return user_signal_action((int)signal,
                              (const struct uapi_sigaction *)(uintptr_t)action,
                              (struct uapi_sigaction *)(uintptr_t)old_action);
}

static long syscall_sigprocmask(uint64_t how, uint64_t set, uint64_t old_set,
                                uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    (void)arg4;
    (void)arg5;
    (void)arg6;
    if (how > INT32_MAX) {
        return -UAPI_EINVAL;
    }
    return user_signal_mask((int)how, (const uint64_t *)(uintptr_t)set,
                            (uint64_t *)(uintptr_t)old_set);
}

static long syscall_sigpending(uint64_t set, uint64_t arg2, uint64_t arg3,
                               uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    return user_signal_pending((uint64_t *)(uintptr_t)set);
}

static long syscall_kill(uint64_t pid, uint64_t signal, uint64_t arg3,
                         uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    if (pid > INT32_MAX || signal > INT32_MAX) {
        return -UAPI_EINVAL;
    }
    return user_signal_kill((int)pid, (int)signal);
}

static long syscall_sigreturn(uint64_t frame_address, uint64_t arg2,
                              uint64_t arg3, uint64_t arg4, uint64_t arg5,
                              uint64_t arg6)
{
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    return user_signal_return(frame_address);
}

static long syscall_clone(uint64_t flags, uint64_t child_stack,
                          uint64_t child_tid, uint64_t tls, uint64_t arg5,
                          uint64_t arg6)
{
    (void)arg5;
    (void)arg6;
    return user_clone_current(syscall_active_frame(), flags, child_stack,
                              child_tid, tls);
}

static long syscall_futex(uint64_t address, uint64_t operation, uint64_t value,
                          uint64_t timeout_ns, uint64_t arg5, uint64_t arg6)
{
    (void)arg5;
    (void)arg6;
    if (operation > UINT32_MAX || value > UINT32_MAX) {
        return -UAPI_EINVAL;
    }
    return user_futex_current(address, (uint32_t)operation, (uint32_t)value,
                              timeout_ns);
}

static long syscall_set_tid_address(uint64_t address, uint64_t arg2,
                                    uint64_t arg3, uint64_t arg4,
                                    uint64_t arg5, uint64_t arg6)
{
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    return user_set_tid_address((int *)(uintptr_t)address);
}

static const struct syscall_entry syscall_table[UAPI_SYSCALL_MAX + 1u] = {
    [UAPI_SYS_WRITE] = {"write", syscall_write},
    [UAPI_SYS_EXIT] = {"exit", syscall_exit},
    [UAPI_SYS_GETPID] = {"getpid", syscall_getpid},
    [UAPI_SYS_YIELD] = {"yield", syscall_yield},
    [UAPI_SYS_GETTID] = {"gettid", syscall_gettid},
    [UAPI_SYS_MMAP] = {"mmap", syscall_mmap},
    [UAPI_SYS_MUNMAP] = {"munmap", syscall_munmap},
    [UAPI_SYS_MPROTECT] = {"mprotect", syscall_mprotect},
    [UAPI_SYS_FORK] = {"fork", syscall_fork},
    [UAPI_SYS_WAITPID] = {"waitpid", syscall_waitpid},
    [UAPI_SYS_MEMFD_CREATE] = {"memfd_create", syscall_memfd_create},
    [UAPI_SYS_READ] = {"read", syscall_read},
    [UAPI_SYS_LSEEK] = {"lseek", syscall_lseek},
    [UAPI_SYS_CLOSE] = {"close", syscall_close},
    [UAPI_SYS_OPEN] = {"open", syscall_open},
    [UAPI_SYS_MKDIR] = {"mkdir", syscall_mkdir},
    [UAPI_SYS_RMDIR] = {"rmdir", syscall_rmdir},
    [UAPI_SYS_UNLINK] = {"unlink", syscall_unlink},
    [UAPI_SYS_RENAME] = {"rename", syscall_rename},
    [UAPI_SYS_TRUNCATE] = {"truncate", syscall_truncate},
    [UAPI_SYS_FTRUNCATE] = {"ftruncate", syscall_ftruncate},
    [UAPI_SYS_GETDENTS] = {"getdents", syscall_getdents},
    [UAPI_SYS_STAT] = {"stat", syscall_stat},
    [UAPI_SYS_FSTAT] = {"fstat", syscall_fstat},
    [UAPI_SYS_FSYNC] = {"fsync", syscall_fsync},
    [UAPI_SYS_CHMOD] = {"chmod", syscall_chmod},
    [UAPI_SYS_MOUNT] = {"mount", syscall_mount},
    [UAPI_SYS_UMOUNT] = {"umount", syscall_umount},
    [UAPI_SYS_SOCKET] = {"socket", syscall_socket},
    [UAPI_SYS_BIND] = {"bind", syscall_bind},
    [UAPI_SYS_CONNECT] = {"connect", syscall_connect},
    [UAPI_SYS_LISTEN] = {"listen", syscall_listen},
    [UAPI_SYS_ACCEPT] = {"accept", syscall_accept},
    [UAPI_SYS_SENDTO] = {"sendto", syscall_sendto},
    [UAPI_SYS_RECVFROM] = {"recvfrom", syscall_recvfrom},
    [UAPI_SYS_SEND] = {"send", syscall_send},
    [UAPI_SYS_RECV] = {"recv", syscall_recv},
    [UAPI_SYS_UNSHARE] = {"unshare", syscall_unshare},
    [UAPI_SYS_SETHOSTNAME] = {"sethostname", syscall_sethostname},
    [UAPI_SYS_GETHOSTNAME] = {"gethostname", syscall_gethostname},
    [UAPI_SYS_SETDOMAINNAME] = {"setdomainname", syscall_setdomainname},
    [UAPI_SYS_GETDOMAINNAME] = {"getdomainname", syscall_getdomainname},
    [UAPI_SYS_GETUID] = {"getuid", syscall_getuid},
    [UAPI_SYS_GETGID] = {"getgid", syscall_getgid},
    [UAPI_SYS_SETUID] = {"setuid", syscall_setuid},
    [UAPI_SYS_SETGID] = {"setgid", syscall_setgid},
    [UAPI_SYS_GETPPID] = {"getppid", syscall_getppid},
    [UAPI_SYS_NSGETID] = {"nsgetid", syscall_nsgetid},
    [UAPI_SYS_MSGGET] = {"msgget", syscall_msgget},
    [UAPI_SYS_MSGSND] = {"msgsnd", syscall_msgsnd},
    [UAPI_SYS_MSGRCV] = {"msgrcv", syscall_msgrcv},
    [UAPI_SYS_MSGCTL] = {"msgctl", syscall_msgctl},
    [UAPI_SYS_SCHEDSET] = {"schedset", syscall_schedset},
    [UAPI_SYS_SCHEDGET] = {"schedget", syscall_schedget},
    [UAPI_SYS_TRACECTL] = {"tracectl", syscall_tracectl},
    [UAPI_SYS_TRACEREAD] = {"traceread", syscall_traceread},
    [UAPI_SYS_CONTAINER_CREATE] = {"container_create",
                                   syscall_container_create},
    [UAPI_SYS_CONTAINER_ENTER] = {"container_enter", syscall_container_enter},
    [UAPI_SYS_CONTAINER_INFO] = {"container_info", syscall_container_info},
    [UAPI_SYS_CONTAINER_LIMITS] = {"container_limits",
                                   syscall_container_limits},
    [UAPI_SYS_CONTAINER_DESTROY] = {"container_destroy",
                                    syscall_container_destroy},
    [UAPI_SYS_SECCOMP] = {"seccomp", syscall_seccomp},
    [UAPI_SYS_CAPGET] = {"capget", syscall_capget},
    [UAPI_SYS_CHROOT] = {"chroot", syscall_chroot},
    [UAPI_SYS_CONTAINER_ROOTFS] = {"container_rootfs",
                                   syscall_container_rootfs},
    [UAPI_SYS_AUDIT_INFO] = {"audit_info", syscall_audit_info},
    [UAPI_SYS_AUDIT_READ] = {"audit_read", syscall_audit_read},
    [UAPI_SYS_LOCKDOWN_GET] = {"lockdown_get", syscall_lockdown_get},
    [UAPI_SYS_LOCKDOWN_SET] = {"lockdown_set", syscall_lockdown_set},
    [UAPI_SYS_AUDIT_SYNC] = {"audit_sync", syscall_audit_sync},
    [UAPI_SYS_AUDIT_STREAM] = {"audit_stream", syscall_audit_stream},
    [UAPI_SYS_SPEC_INFO] = {"spec_info", syscall_spec_info},
    [UAPI_SYS_SPEC_CONTROL] = {"spec_control", syscall_spec_control},
    [UAPI_SYS_ATTEST_QUOTE] = {"attest_quote", syscall_attest_quote},
    [UAPI_SYS_ATTEST_LOG] = {"attest_log", syscall_attest_log},
    [UAPI_SYS_REVOCATION_APPLY] = {"revocation_apply",
                                   syscall_revocation_apply},
    [UAPI_SYS_EXECVE] = {"execve", syscall_execve},
    [UAPI_SYS_SIGACTION] = {"sigaction", syscall_sigaction},
    [UAPI_SYS_SIGPROCMASK] = {"sigprocmask", syscall_sigprocmask},
    [UAPI_SYS_SIGPENDING] = {"sigpending", syscall_sigpending},
    [UAPI_SYS_KILL] = {"kill", syscall_kill},
    [UAPI_SYS_SIGRETURN] = {"sigreturn", syscall_sigreturn},
    [UAPI_SYS_CLONE] = {"clone", syscall_clone},
    [UAPI_SYS_FUTEX] = {"futex", syscall_futex},
    [UAPI_SYS_SET_TID_ADDRESS] = {"set_tid_address", syscall_set_tid_address},
};

static syscall_handler_t syscall_handler(uint64_t number)
{
    /*
     * M38: mask the index before the table access. An out-of-range number
     * becomes index 0, whose entry is NULL, so the caller still reports
     * ENOSYS; the branchless compare/sbb keeps a speculative index inside
     * the table.
     */
    uint64_t index = nospec_index(number, UAPI_SYSCALL_MAX + 1u);

    nospec_masks++;
    if (number > UAPI_SYSCALL_MAX) {
        return NULL;
    }
    return syscall_table[index].handler;
}

static long syscall_invoke_counted(uint64_t number, uint64_t arg1,
                                   uint64_t arg2, uint64_t arg3,
                                   uint64_t arg4, uint64_t arg5,
                                   uint64_t arg6)
{
    syscall_handler_t handler = syscall_handler(number);
    enum cfi_denial cfi_reason = CFI_OK;

    statistics.calls++;
    if (handler == NULL ||
        syscall_table[nospec_index(number, UAPI_SYSCALL_MAX + 1u)].name ==
            NULL) {
        statistics.unknown++;
        trace_record(UAPI_TRACE_CAT_SYSCALL, UAPI_TRACE_SYSCALL_UNKNOWN,
                     number, 0);
        return -UAPI_ENOSYS;
    }
    if (cfi_check((uint64_t)(uintptr_t)handler, CFI_TYPE_SYSCALL,
                  &cfi_reason) != 0) {
        statistics.cfi_denials++;
        trace_record(UAPI_TRACE_CAT_SYSCALL, UAPI_TRACE_SYSCALL_UNKNOWN,
                     number, (uint64_t)cfi_reason);
        pr_warn("syscall: CFI denied number=%llu reason=%s",
                (unsigned long long)number, cfi_denial_name(cfi_reason));
        return -UAPI_EACCES;
    }
    if (!container_syscall_allowed(user_current_process(), number)) {
        trace_record(UAPI_TRACE_CAT_SYSCALL, UAPI_TRACE_SYSCALL_UNKNOWN,
                     number, 0);
        return -UAPI_EPERM;
    }
    trace_record(UAPI_TRACE_CAT_SYSCALL, UAPI_TRACE_SYSCALL_CALL, number,
                 arg1);
    return handler(arg1, arg2, arg3, arg4, arg5, arg6);
}

long syscall_invoke(uint64_t number, uint64_t arg1, uint64_t arg2,
                    uint64_t arg3, uint64_t arg4, uint64_t arg5,
                    uint64_t arg6)
{
    return syscall_invoke_counted(number, arg1, arg2, arg3, arg4, arg5,
                                  arg6);
}

struct syscall_frame *syscall_active_frame(void)
{
    uint32_t cpu = percpu_index();

    if (cpu >= KERNEL_MAX_CPUS) {
        return NULL;
    }
    return active_frames[cpu];
}

void syscall_dispatch(struct syscall_frame *frame)
{
    struct syscall_frame *previous;
    uint32_t cpu;

    if (frame == NULL) {
        kpanic("syscall: dispatch received a NULL frame");
    }

    cpu = percpu_index();
    if (cpu >= KERNEL_MAX_CPUS) {
        kpanic("syscall: dispatch on an invalid CPU index %u",
               (unsigned int)cpu);
    }
    previous = active_frames[cpu];
    active_frames[cpu] = frame;
    uint64_t number = frame->rax;
    long result = syscall_invoke_counted(
        frame->rax, frame->rdi, frame->rsi, frame->rdx, frame->r10, frame->r8,
        frame->r9);
    /*
     * sigreturn has already published the saved register set, including the
     * interrupted rax. Preserve it on success; only an error becomes the
     * syscall result the restorer observes.
     */
    if (number != UAPI_SYS_SIGRETURN || result != 0) {
        frame->rax = (uint64_t)result;
    }
    active_frames[cpu] = previous;

    /*
     * M48: deliver pending asynchronous signals on the way back to ring 3.
     * sigreturn rewrites the frame itself and must not be intercepted again,
     * otherwise a nested delivery could clobber the restored context.
     */
    if ((frame->cs & 0x3ull) == 0x3ull && number != UAPI_SYS_SIGRETURN) {
        (void)user_signal_deliver_async(frame);
    }
}

/*
 * Program the architectural SYSCALL MSRs on the current CPU. The BSP calls
 * this through syscall_init(); APs call it from ap_main() so a user thread
 * migrated off the BSP can enter the kernel instead of taking #UD.
 */
bool syscall_init_cpu(void)
{
    uint64_t efer = cpu_read_efer();
    uint64_t star = ((uint64_t)GDT_KERNEL_CODE_SELECTOR << 32) |
                    ((uint64_t)GDT_KERNEL_DATA_SELECTOR << 48);

    if ((efer & EFER_SCE) == 0) {
        cpu_write_msr(MSR_EFER, efer | EFER_SCE);
    }
    cpu_write_msr(MSR_IA32_STAR, star);
    cpu_write_msr(MSR_IA32_LSTAR, (uint64_t)(uintptr_t)syscall_entry);
    cpu_write_msr(MSR_IA32_FMASK, SYSCALL_FMASK);

    if ((cpu_read_efer() & EFER_SCE) == 0 ||
        cpu_read_msr(MSR_IA32_LSTAR) != (uint64_t)(uintptr_t)syscall_entry) {
        pr_error("syscall: failed to program the architectural MSRs");
        return false;
    }
    return true;
}

bool syscall_init(void)
{
    if (!cfi_init()) {
        pr_error("syscall: CFI registry initialization failed");
        return false;
    }
    for (uint32_t number = 0; number <= UAPI_SYSCALL_MAX; number++) {
        syscall_handler_t handler = syscall_table[number].handler;

        if (handler != NULL &&
            cfi_register((uint64_t)(uintptr_t)handler, CFI_TYPE_SYSCALL,
                         syscall_table[number].name) != 0) {
            pr_error("syscall: CFI registration failed for %s",
                     syscall_table[number].name);
            return false;
        }
    }

    return syscall_init_cpu();
}

void syscall_report(void)
{
    pr_info("syscall: ABI=%u..%u count=%u entry=0x%llx nospec_masks=%llu",
            (unsigned int)UAPI_SYS_WRITE, (unsigned int)UAPI_SYSCALL_MAX,
            (unsigned int)syscall_count(),
            (unsigned long long)(uintptr_t)syscall_entry,
            (unsigned long long)nospec_masks);
}

uint64_t syscall_nospec_masks(void)
{
    return nospec_masks;
}

uint32_t syscall_count(void)
{
    uint32_t count = 0;

    for (uint32_t number = 0; number <= UAPI_SYSCALL_MAX; number++) {
        if (syscall_handler(number) != NULL) {
            count++;
        }
    }
    return count;
}

bool syscall_is_valid(uint64_t number)
{
    return syscall_handler(number) != NULL;
}

uint64_t syscall_handler_address(uint64_t number)
{
    return (uint64_t)(uintptr_t)syscall_handler(number);
}

const char *syscall_name(uint64_t number)
{
    if (!syscall_is_valid(number)) {
        return NULL;
    }
    return syscall_table[number].name;
}

const struct syscall_stats *syscall_get_stats(void)
{
    return &statistics;
}
