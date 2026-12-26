#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/boot.h>
#include <kernel/heap.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m50_tests.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>
#include <kernel/vm.h>

#define M50_ELF_CAPACITY (256u * 1024u)
#if CONFIG_COVERAGE
/*
 * Instrumented TCG boots run user scenarios far slower than native KVM.
 * user_process_wait() bounds wall-clock TSC time, so give the mount and
 * overlay scenarios a wider budget to finish under coverage TCG.
 */
#define M50_USER_WAIT_SECONDS 240u
#else
#define M50_USER_WAIT_SECONDS 60u
#endif

static uint8_t m50_elf[M50_ELF_CAPACITY];
static struct user_process m50_process;
static bool m50_process_live;

struct m50_leak_snapshot {
    bool valid;
    struct vfs_ref_stats refs;
    uint64_t mapped_pages;
    uint64_t unmapped_pages;
    uint64_t page_allocations;
    uint64_t page_frees;
    uint64_t opens;
    uint64_t closes;
    uint64_t mounts;
    uint64_t umounts;
};

static struct m50_leak_snapshot m50_before;

static void m50_capture_baseline(void)
{
    struct vfs_cred cred = {0u, 0u};
    const struct vm_stats *vm;
    const struct vfs_stats *vfs;
    int status;

    if (m50_before.valid) {
        return;
    }
    /*
     * All scenarios mount a fresh tmpfs here, so their files, dentries, and
     * inodes disappear with the tmpfs. Create the rootfs mountpoint before
     * the snapshot so the reference baseline is stable.
     */
    status = vfs_mkdir("/m50-run", 0755u, cred);
    (void)status;
    vfs_get_ref_stats(&m50_before.refs);
    vm = vm_get_stats();
    vfs = vfs_get_stats();
    m50_before.mapped_pages = vm->mapped_pages;
    m50_before.unmapped_pages = vm->unmapped_pages;
    m50_before.page_allocations = vm->page_allocations;
    m50_before.page_frees = vm->page_frees;
    m50_before.opens = vfs->opens;
    m50_before.closes = vfs->closes;
    m50_before.mounts = vfs->mounts;
    m50_before.umounts = vfs->umounts;
    m50_before.valid = true;
}

static long m50_read_program(const char *path)
{
    struct vfs_file *file = NULL;
    struct vfs_cred cred = {0u, 0u};
    struct uapi_stat status_buffer;
    int status;
    long length;

    status = vfs_stat(path, &status_buffer, cred);
    if (status != 0) {
        pr_error("m50: stat %s failed status=%d", path, status);
        return -1;
    }
    status = vfs_open(path, UAPI_O_RDONLY, 0, cred, &file);
    if (status != 0) {
        pr_error("m50: open %s failed status=%d size=%llu", path, status,
                 (unsigned long long)status_buffer.size);
        return -1;
    }
    length = vfs_read(file, 0, m50_elf, sizeof(m50_elf));
    vfs_file_put(file);
    if (length <= 0 || (size_t)length >= sizeof(m50_elf)) {
        pr_error("m50: read %s length=%ld size=%llu", path, length,
                 (unsigned long long)status_buffer.size);
        return -1;
    }
    return length;
}

static bool m50_run(const char *mode)
{
    const char *error = NULL;
    long length;

    m50_capture_baseline();
    if (m50_process_live) {
        pr_error("m50: previous user scenario is still live; skipping %s",
                 mode);
        return false;
    }
    length = m50_read_program("/bin/mounttest");
    if (length <= 0) {
        pr_error("m50: cannot read /bin/mounttest");
        return false;
    }
    memset(&m50_process, 0, sizeof(m50_process));
    if (!user_process_load(&m50_process, m50_elf, (size_t)length, mode,
                           &error)) {
        pr_error("m50: user load failed: %s",
                 error != NULL ? error : "unknown error");
        return false;
    }
    if (!user_process_start(&m50_process)) {
        user_process_destroy(&m50_process);
        return false;
    }
    if (!user_process_wait(&m50_process, M50_USER_WAIT_SECONDS)) {
        pr_error("m50: %s timed out", mode);
        if (m50_process.completed) {
            user_process_destroy(&m50_process);
        } else {
            /*
             * The scheduler thread is still live. Unmapping its address
             * space or releasing its slot here would free state out from
             * under it; leave it intact and fail subsequent scenarios so the
             * run still reaches the test summary.
             */
            m50_process_live = true;
        }
        return false;
    }
    if (m50_process.exit_status != 0 || m50_process.exit_signal != 0) {
        pr_error("m50: %s status=%d signal=%d", mode,
                 m50_process.exit_status, m50_process.exit_signal);
        user_process_destroy(&m50_process);
        return false;
    }
    user_process_destroy(&m50_process);
    return true;
}

void m50_test_bind_dir(void)
{
    KTEST_ASSERT(m50_run("m50-bind-dir"));
}

void m50_test_bind_file(void)
{
    KTEST_ASSERT(m50_run("m50-bind-file"));
}

void m50_test_bind_ns(void)
{
    KTEST_ASSERT(m50_run("m50-bind-ns"));
}

void m50_test_overlay_read(void)
{
    KTEST_ASSERT(m50_run("m50-overlay-read"));
}

void m50_test_overlay_copyup(void)
{
    KTEST_ASSERT(m50_run("m50-overlay-copyup"));
}

void m50_test_overlay_whiteout(void)
{
    KTEST_ASSERT(m50_run("m50-overlay-whiteout"));
}

void m50_test_syscall_table(void)
{
    struct vfs_ref_stats refs;
    const struct vfs_stats *vfs = vfs_get_stats();
    const struct vm_stats *vm = vm_get_stats();
    int64_t inode_delta;
    int64_t dentry_delta;

    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M50_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M50_MAX == 85u);
    KTEST_ASSERT(UAPI_SYSCALL_M49_MAX == 85u);
    KTEST_ASSERT(UAPI_SYSCALL_M48_MAX == 82u);
    KTEST_ASSERT(UAPI_SYSCALL_M47_MAX == 77u);
    KTEST_ASSERT(UAPI_SYSCALL_M46_MAX == 76u);
    KTEST_ASSERT(UAPI_SYSCALL_M45_MAX == 76u);
    KTEST_ASSERT(UAPI_SYSCALL_M44_MAX == 75u);
    KTEST_ASSERT(UAPI_SYSCALL_M41_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M24_MAX == 71u);
    KTEST_ASSERT(UAPI_SYS_MOUNT == 27u);
    KTEST_ASSERT(UAPI_SYS_UMOUNT == 28u);
    KTEST_ASSERT(UAPI_MS_RDONLY == 1u);
    KTEST_ASSERT(UAPI_MS_BIND == 4096u);
    KTEST_ASSERT(UAPI_MS_REC == 16384u);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_MOUNT));
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_UMOUNT));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(syscall_handler_address(UAPI_SYS_MOUNT) != 0u);
    KTEST_ASSERT(syscall_handler_address(UAPI_SYS_UMOUNT) != 0u);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_MOUNT), "mount") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_UMOUNT), "umount") == 0);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_MOUNT, 0u, 0u, 0u, 0u, 0u, 0u) ==
                 -UAPI_EPERM);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_UMOUNT, 0u, 0u, 0u, 0u, 0u, 0u) ==
                 -UAPI_EPERM);

    KTEST_ASSERT(m50_before.valid);
    vfs_get_ref_stats(&refs);
    inode_delta = (int64_t)refs.inodes_used -
                  (int64_t)m50_before.refs.inodes_used;
    dentry_delta = (int64_t)refs.dentries_used -
                   (int64_t)m50_before.refs.dentries_used;
    pr_info("m50: refs mounts=%u superblocks=%u inodes=%u dentries=%u "
            "files=%u sb_refs=%llu inode_refs=%llu dentry_refs=%llu "
            "file_refs=%llu",
            refs.mounts_used, refs.superblocks_used, refs.inodes_used,
            refs.dentries_used, refs.files_used,
            (unsigned long long)refs.superblock_refs,
            (unsigned long long)refs.inode_refs,
            (unsigned long long)refs.dentry_refs,
            (unsigned long long)refs.file_refs);
    pr_info("m50: leak deltas mounts=%lld superblocks=%lld inodes=%lld "
            "dentries=%lld files=%lld opens=%llu closes=%llu mounts=%llu "
            "umounts=%llu pages_alloc=%lld pages_free=%lld",
            (long long)refs.mounts_used -
                (long long)m50_before.refs.mounts_used,
            (long long)refs.superblocks_used -
                (long long)m50_before.refs.superblocks_used,
            (long long)inode_delta, (long long)dentry_delta,
            (long long)refs.files_used -
                (long long)m50_before.refs.files_used,
            (unsigned long long)(vfs->opens - m50_before.opens),
            (unsigned long long)(vfs->closes - m50_before.closes),
            (unsigned long long)(vfs->mounts - m50_before.mounts),
            (unsigned long long)(vfs->umounts - m50_before.umounts),
            (long long)(vm->page_allocations - m50_before.page_allocations),
            (long long)(vm->page_frees - m50_before.page_frees));
    pr_info("m50: syscall table count=85 abi=85 mount=27 umount=28 "
            "flags=%u/%u/%u",
            (unsigned int)UAPI_MS_RDONLY, (unsigned int)UAPI_MS_BIND,
            (unsigned int)UAPI_MS_REC);
    KTEST_ASSERT(refs.mounts_used == m50_before.refs.mounts_used);
    KTEST_ASSERT(refs.superblocks_used == m50_before.refs.superblocks_used);
    KTEST_ASSERT(refs.files_used == m50_before.refs.files_used);
    KTEST_ASSERT(refs.file_refs == m50_before.refs.file_refs);
    KTEST_ASSERT(refs.superblock_refs == m50_before.refs.superblock_refs);
    KTEST_ASSERT(inode_delta == 0);
    KTEST_ASSERT(dentry_delta == 0);
    KTEST_ASSERT(refs.inode_refs == m50_before.refs.inode_refs);
    KTEST_ASSERT(refs.dentry_refs == m50_before.refs.dentry_refs);
    KTEST_ASSERT(vfs->opens - m50_before.opens ==
                 vfs->closes - m50_before.closes);
    KTEST_ASSERT(vfs->mounts - m50_before.mounts ==
                 vfs->umounts - m50_before.umounts);
    KTEST_ASSERT(vm->mapped_pages >= m50_before.mapped_pages);
    KTEST_ASSERT(vm->unmapped_pages >= m50_before.unmapped_pages);
    KTEST_ASSERT(vm->page_allocations >= m50_before.page_allocations);
    KTEST_ASSERT(vm->page_frees >= m50_before.page_frees);
    KTEST_ASSERT(vm->mapped_pages - m50_before.mapped_pages ==
                 vm->unmapped_pages - m50_before.unmapped_pages);
    KTEST_ASSERT(vm->page_allocations - m50_before.page_allocations ==
                 vm->page_frees - m50_before.page_frees);
}
