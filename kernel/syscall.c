#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/block.h>
#include <kernel/boot.h>
#include <kernel/compiler.h>
#include <kernel/console.h>
#include <kernel/cpu.h>
#include <kernel/gdt.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/panic.h>
#include <kernel/percpu.h>
#include <kernel/sched.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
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
static struct syscall_frame *active_frames[KERNEL_MAX_CPUS];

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

    (void)process;
    return cred;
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

static long syscall_write_file(struct user_process *process, int fd,
                               uint64_t buffer, uint64_t count)
{
    struct user_fd *entry = user_fd_get(process, fd);
    uint8_t kernel_buffer[SYSCALL_IO_BUFFER];
    uint64_t written = 0;
    uint64_t offset;

    if (entry == NULL || (entry->file == NULL && entry->vfs_file == NULL)) {
        return -UAPI_EBADF;
    }
    if (count == 0) {
        return 0;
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
            return written != 0 ? (long)written : result;
        }
        written += (uint64_t)result;
        if ((size_t)result != chunk) {
            break;
        }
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
    if (entry == NULL || (entry->file == NULL && entry->vfs_file == NULL)) {
        return -UAPI_EBADF;
    }
    if (count == 0) {
        return 0;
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
            return done != 0 ? (long)done : result;
        }
        if (result == 0) {
            break;
        }
        if (!copy_to_user((void *)(uintptr_t)(buffer + done), kernel_buffer,
                          (size_t)result)) {
            return done != 0 ? (long)done : -UAPI_EFAULT;
        }
        done += (uint64_t)result;
        if ((size_t)result != chunk) {
            break;
        }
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
    return process->pid;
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

    (void)arg1;
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;

    statistics.gettid++;
    if (process == NULL || process->tid <= 0) {
        return -UAPI_EPERM;
    }
    return process->tid;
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
    status = vfs_open(kernel_path, (uint32_t)flags, (uint32_t)mode,
                      syscall_cred(process), &file);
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
    return vfs_mkdir(kernel_path, (uint32_t)mode, syscall_cred(process));
}

static long syscall_rmdir(uint64_t path, uint64_t arg2, uint64_t arg3,
                          uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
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
    return vfs_rmdir(kernel_path, syscall_cred(process));
}

static long syscall_unlink(uint64_t path, uint64_t arg2, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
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
    return vfs_unlink(kernel_path, syscall_cred(process));
}

static long syscall_rename(uint64_t old_path, uint64_t new_path, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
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
    return vfs_rename(kernel_old, kernel_new, syscall_cred(process));
}

static long syscall_truncate(uint64_t path, uint64_t size, uint64_t arg3,
                             uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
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
    return vfs_truncate(kernel_path, size, syscall_cred(process));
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
    status = vfs_stat(kernel_path, &status_buffer, syscall_cred(process));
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
    return vfs_chmod(kernel_path, (uint32_t)mode, syscall_cred(process));
}

static long syscall_mount(uint64_t source, uint64_t target, uint64_t type,
                          uint64_t flags, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    char kernel_source[VFS_MAX_PATH];
    char kernel_target[VFS_MAX_PATH];
    char kernel_type[16];
    bool mounted;

    (void)arg5;
    (void)arg6;
    statistics.mounts++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (flags != 0) {
        return -UAPI_EINVAL;
    }
    if (!syscall_copy_path(kernel_source, source) ||
        !syscall_copy_path(kernel_target, target) ||
        !syscall_copy_string(kernel_type, sizeof(kernel_type), type)) {
        return -UAPI_EFAULT;
    }
    if (strcmp(kernel_type, "tmpfs") == 0) {
        mounted = vfs_mount_tmpfs(kernel_target);
    } else if (strcmp(kernel_type, "kfs") == 0) {
        struct block_device *device = block_find(kernel_source);

        if (device == NULL) {
            return -UAPI_ENODEV;
        }
        mounted = vfs_mount_kfs(kernel_target, device);
    } else {
        return -UAPI_ENODEV;
    }
    return mounted ? 0 : -UAPI_EINVAL;
}

static long syscall_umount(uint64_t target, uint64_t flags, uint64_t arg3,
                           uint64_t arg4, uint64_t arg5, uint64_t arg6)
{
    struct user_process *process = user_current_process();
    char kernel_target[VFS_MAX_PATH];

    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    statistics.umounts++;

    if (process == NULL) {
        return -UAPI_EPERM;
    }
    if (!syscall_copy_path(kernel_target, target)) {
        return -UAPI_EFAULT;
    }
    return vfs_umount(kernel_target, flags != 0) ? 0 : -UAPI_EBUSY;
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
};

static syscall_handler_t syscall_handler(uint64_t number)
{
    if (number > UAPI_SYSCALL_MAX) {
        return NULL;
    }
    return syscall_table[number].handler;
}

static long syscall_invoke_counted(uint64_t number, uint64_t arg1,
                                   uint64_t arg2, uint64_t arg3,
                                   uint64_t arg4, uint64_t arg5,
                                   uint64_t arg6)
{
    syscall_handler_t handler = syscall_handler(number);

    statistics.calls++;
    if (handler == NULL || syscall_table[number].name == NULL) {
        statistics.unknown++;
        return -UAPI_ENOSYS;
    }
    return handler(arg1, arg2, arg3, arg4, arg5, arg6);
}

long syscall_invoke(uint64_t number, uint64_t arg1, uint64_t arg2,
                    uint64_t arg3, uint64_t arg4, uint64_t arg5,
                    uint64_t arg6)
{
    return syscall_invoke_counted(number, arg1, arg2, arg3, arg4, arg5,
                                  arg6);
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
    frame->rax = (uint64_t)syscall_invoke_counted(
        frame->rax, frame->rdi, frame->rsi, frame->rdx, frame->r10, frame->r8,
        frame->r9);
    active_frames[cpu] = previous;
}

bool syscall_init(void)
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

void syscall_report(void)
{
    pr_info("syscall: ABI=%u..%u count=%u entry=0x%llx",
            (unsigned int)UAPI_SYS_WRITE, (unsigned int)UAPI_SYSCALL_MAX,
            (unsigned int)syscall_count(),
            (unsigned long long)(uintptr_t)syscall_entry);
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
