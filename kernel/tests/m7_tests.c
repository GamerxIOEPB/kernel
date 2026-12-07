#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/block.h>
#include <kernel/kfs.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m7_tests.h>
#include <kernel/mm.h>
#include <kernel/module.h>
#include <kernel/paging.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>
#include <kernel/vm.h>

#define M7_BASE_FILE 0x0000004000000000ull
#define M7_WAIT_SECONDS 60u
#define M7_PATTERN_BYTES 8192u
#define M7_DIRENT_BYTES 512u

static uint8_t m7_buffer[M7_PATTERN_BYTES];
static uint8_t m7_pattern[M7_PATTERN_BYTES];
static uint8_t m7_entries[M7_DIRENT_BYTES];

static struct vfs_cred m7_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static void m7_fill(uint8_t *buffer, size_t length, uint8_t value)
{
    for (size_t i = 0; i < length; i++) {
        buffer[i] = value;
    }
}

static bool m7_process_create(struct user_process *process)
{
    memset(process, 0, sizeof(*process));
    process->thread_id = -1;
    process->used = true;
    process->root = paging_create_address_space();
    if (process->root == 0) {
        return false;
    }
    if (!vm_register_process(process)) {
        paging_destroy_address_space(process->root);
        process->root = 0;
        return false;
    }
    process->loaded = true;
    return true;
}

static bool m7_write_path(const char *path, const void *data, size_t length)
{
    struct vfs_file *file = NULL;
    long written;

    if (vfs_open(path, UAPI_O_CREAT | UAPI_O_RDWR | UAPI_O_TRUNC, 0644u,
                 m7_root_cred(), &file) != 0) {
        return false;
    }
    written = length == 0 ? 0 : vfs_write(file, 0, data, length);
    if (written != (long)length) {
        vfs_file_put(file);
        return false;
    }
    if (vfs_fsync(file) != 0) {
        vfs_file_put(file);
        return false;
    }
    vfs_file_put(file);
    return true;
}

static long m7_read_path(const char *path, void *buffer, size_t length)
{
    struct vfs_file *file = NULL;
    long result;

    if (vfs_open(path, UAPI_O_RDONLY, 0, m7_root_cred(), &file) != 0) {
        return -UAPI_ENOENT;
    }
    result = vfs_read(file, 0, buffer, length);
    vfs_file_put(file);
    return result;
}

void m7_test_block_device(void)
{
    struct block_device *ram;
    struct block_device *ata;
    uint8_t sector[512];

    block_init();
    KTEST_ASSERT(block_count() >= 3);
    KTEST_ASSERT(block_find("ram0") != NULL);
    ram = block_find("ram1");
    KTEST_ASSERT(ram != NULL);
    KTEST_ASSERT(ram->sectors >= 1024);
    KTEST_ASSERT(ram->sector_size == 512);

    m7_fill(sector, sizeof(sector), 0x5Au);
    sector[0] = 0xA5u;
    KTEST_ASSERT(block_write(ram, 7, 1, sector));
    memset(m7_buffer, 0, sizeof(sector));
    KTEST_ASSERT(block_read(ram, 7, 1, m7_buffer));
    KTEST_ASSERT(memcmp(m7_buffer, sector, sizeof(sector)) == 0);

    KTEST_ASSERT(!block_read(ram, ram->sectors, 1, m7_buffer));
    KTEST_ASSERT(!block_write(ram, ram->sectors, 1, sector));

    ata = block_find("ata1");
    if (ata != NULL) {
        KTEST_ASSERT(block_read(ata, 0, 1, sector));
        pr_info("m7: block devices=%u ata1_sectors=%llu",
                (unsigned int)block_count(),
                (unsigned long long)ata->sectors);
    }
}

void m7_test_vfs_root(void)
{
    struct vfs_file *file = NULL;
    struct uapi_stat status;
    long length;

    KTEST_ASSERT(vfs_boot_init());
    KTEST_ASSERT(vfs_ready());
    KTEST_ASSERT(vfs_open("/etc/motd", UAPI_O_RDONLY, 0, m7_root_cred(),
                          &file) == 0);
    length = vfs_read(file, 0, m7_buffer, sizeof(m7_buffer) - 1u);
    KTEST_ASSERT(length > 0);
    m7_buffer[length] = '\0';
    KTEST_ASSERT(strcmp((const char *)m7_buffer,
                        "M7 initramfs ready\n") == 0);
    KTEST_ASSERT(vfs_fstat(file, &status) == 0);
    KTEST_ASSERT((status.mode & UAPI_S_IFMT) == UAPI_S_IFREG);
    KTEST_ASSERT(status.size == (uint64_t)length);
    vfs_file_put(file);

    KTEST_ASSERT(vfs_stat("/etc", &status, m7_root_cred()) == 0);
    KTEST_ASSERT((status.mode & UAPI_S_IFMT) == UAPI_S_IFDIR);
    KTEST_ASSERT(vfs_stat("/bin/hello", &status, m7_root_cred()) == 0);
    KTEST_ASSERT(vfs_open("/missing", UAPI_O_RDONLY, 0, m7_root_cred(),
                          &file) == -UAPI_ENOENT);
}

void m7_test_path_resolution(void)
{
    struct vfs_file *file = NULL;
    long length;

    KTEST_ASSERT(vfs_mkdir("/a", 0755u, m7_root_cred()) == 0);
    KTEST_ASSERT(vfs_mkdir("/a/b", 0755u, m7_root_cred()) == 0);
    KTEST_ASSERT(vfs_mkdir("/a/b/c", 0755u, m7_root_cred()) == 0);
    KTEST_ASSERT(m7_write_path("/a/b/c/file", "nested", 6));

    length = m7_read_path("/a/../a/b/./c/file", m7_buffer,
                          sizeof(m7_buffer));
    KTEST_ASSERT(length == 6);
    KTEST_ASSERT(memcmp(m7_buffer, "nested", 6) == 0);

    KTEST_ASSERT(vfs_open("/a//b///c/file", UAPI_O_RDONLY, 0,
                          m7_root_cred(), &file) == 0);
    vfs_file_put(file);
    KTEST_ASSERT(vfs_open("/etc/motd/child", UAPI_O_RDONLY, 0,
                          m7_root_cred(), &file) == -UAPI_ENOTDIR);
    KTEST_ASSERT(vfs_open("relative", UAPI_O_RDONLY, 0, m7_root_cred(),
                          &file) == -UAPI_EINVAL);
    KTEST_ASSERT(vfs_mkdir("/a", 0755u, m7_root_cred()) == -UAPI_EEXIST);
}

void m7_test_file_io(void)
{
    static const char text[] = "hello m7!!";
    struct vfs_file *file = NULL;
    struct vfs_file *directory = NULL;
    struct uapi_stat status;
    bool found = false;
    long result;

    KTEST_ASSERT(vfs_open("/io", UAPI_O_CREAT | UAPI_O_RDWR | UAPI_O_TRUNC,
                          0644u, m7_root_cred(), &file) == 0);
    KTEST_ASSERT(vfs_write(file, 0, text, sizeof(text) - 1u) ==
                 (long)(sizeof(text) - 1u));
    KTEST_ASSERT(vfs_read(file, 6, m7_buffer, 2) == 2);
    KTEST_ASSERT(memcmp(m7_buffer, "m7", 2) == 0);
    KTEST_ASSERT(vfs_fsync(file) == 0);
    KTEST_ASSERT(vfs_fstat(file, &status) == 0);
    KTEST_ASSERT(status.size == sizeof(text) - 1u);

    KTEST_ASSERT(vfs_file_truncate(file, 4) == 0);
    KTEST_ASSERT(vfs_read(file, 0, m7_buffer, 4) == 4);
    KTEST_ASSERT(memcmp(m7_buffer, "hell", 4) == 0);
    KTEST_ASSERT(vfs_read(file, 4, m7_buffer, 4) == 0);
    KTEST_ASSERT(vfs_file_truncate(file, 8) == 0);
    memset(m7_buffer, 0xAA, 4);
    KTEST_ASSERT(vfs_read(file, 4, m7_buffer, 4) == 4);
    KTEST_ASSERT(m7_buffer[0] == 0 && m7_buffer[3] == 0);
    vfs_file_put(file);

    KTEST_ASSERT(vfs_stat("/io", &status, m7_root_cred()) == 0);
    KTEST_ASSERT(status.size == 8);

    KTEST_ASSERT(vfs_open("/", UAPI_O_RDONLY | UAPI_O_DIRECTORY, 0,
                          m7_root_cred(), &directory) == 0);
    for (;;) {
        result = vfs_getdents(directory, m7_entries, sizeof(m7_entries));
        KTEST_ASSERT(result >= 0);
        if (result == 0) {
            break;
        }
        size_t count = (size_t)result / sizeof(struct uapi_dirent);
        struct uapi_dirent *entries = (struct uapi_dirent *)m7_entries;

        for (size_t i = 0; i < count; i++) {
            if (strcmp(entries[i].name, "io") == 0) {
                found = true;
            }
        }
    }
    KTEST_ASSERT(found);
    vfs_file_put(directory);
}

void m7_test_rename_unlink(void)
{
    struct uapi_stat status;
    long length;

    KTEST_ASSERT(m7_write_path("/rename-src", "rename", 6));
    KTEST_ASSERT(vfs_rename("/rename-src", "/rename-dst",
                            m7_root_cred()) == 0);
    KTEST_ASSERT(vfs_stat("/rename-src", &status, m7_root_cred()) ==
                 -UAPI_ENOENT);
    length = m7_read_path("/rename-dst", m7_buffer, sizeof(m7_buffer));
    KTEST_ASSERT(length == 6);
    KTEST_ASSERT(memcmp(m7_buffer, "rename", 6) == 0);
    KTEST_ASSERT(vfs_unlink("/rename-dst", m7_root_cred()) == 0);
    KTEST_ASSERT(vfs_stat("/rename-dst", &status, m7_root_cred()) ==
                 -UAPI_ENOENT);
    KTEST_ASSERT(vfs_unlink("/rename-dst", m7_root_cred()) == -UAPI_ENOENT);

    KTEST_ASSERT(vfs_mkdir("/dir", 0755u, m7_root_cred()) == 0);
    KTEST_ASSERT(m7_write_path("/dir/file", "x", 1));
    KTEST_ASSERT(vfs_rmdir("/dir", m7_root_cred()) == -UAPI_ENOTEMPTY);
    KTEST_ASSERT(vfs_unlink("/dir", m7_root_cred()) == -UAPI_EISDIR);
    KTEST_ASSERT(vfs_unlink("/dir/file", m7_root_cred()) == 0);
    KTEST_ASSERT(vfs_rmdir("/dir", m7_root_cred()) == 0);
    KTEST_ASSERT(vfs_rmdir("/dir", m7_root_cred()) == -UAPI_ENOENT);
}

void m7_test_permissions(void)
{
    struct vfs_cred user = {1000u, 1000u};
    struct vfs_file *file = NULL;
    struct uapi_stat status;

    KTEST_ASSERT(vfs_open("/perm", UAPI_O_CREAT | UAPI_O_RDWR | UAPI_O_TRUNC,
                          0600u, m7_root_cred(), &file) == 0);
    KTEST_ASSERT(vfs_write(file, 0, "secret", 6) == 6);
    vfs_file_put(file);

    KTEST_ASSERT(vfs_open("/perm", UAPI_O_RDONLY, 0, user, &file) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(vfs_chmod("/perm", 0644u, user) == -UAPI_EPERM);
    KTEST_ASSERT(vfs_chmod("/perm", 0644u, m7_root_cred()) == 0);
    KTEST_ASSERT(vfs_stat("/perm", &status, user) == 0);
    KTEST_ASSERT((status.mode & 0777u) == 0644u);
    KTEST_ASSERT(vfs_open("/perm", UAPI_O_RDONLY, 0, user, &file) == 0);
    vfs_file_put(file);
    KTEST_ASSERT(vfs_open("/perm", UAPI_O_WRONLY, 0, user, &file) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(vfs_open("/perm", UAPI_O_WRONLY, 0, m7_root_cred(),
                          &file) == 0);
    vfs_file_put(file);
}

void m7_test_mount_unmount(void)
{
    struct uapi_stat status;

    KTEST_ASSERT(vfs_mkdir("/mnt-a", 0755u, m7_root_cred()) == 0);
    KTEST_ASSERT(vfs_mount_tmpfs("/mnt-a"));
    KTEST_ASSERT(m7_write_path("/mnt-a/file", "mounted", 7));
    KTEST_ASSERT(vfs_stat("/mnt-a/file", &status, m7_root_cred()) == 0);
    KTEST_ASSERT(status.size == 7);
    KTEST_ASSERT(vfs_umount("/mnt-a", false));
    KTEST_ASSERT(vfs_stat("/mnt-a/file", &status, m7_root_cred()) ==
                 -UAPI_ENOENT);

    KTEST_ASSERT(vfs_mount_tmpfs("/mnt-a"));
    KTEST_ASSERT(vfs_stat("/mnt-a/file", &status, m7_root_cred()) ==
                 -UAPI_ENOENT);
    KTEST_ASSERT(vfs_mkdir("/mnt-a/sub", 0755u, m7_root_cred()) == 0);
    KTEST_ASSERT(m7_write_path("/mnt-a/outer", "outer", 5));
    KTEST_ASSERT(vfs_mount_tmpfs("/mnt-a/sub"));
    KTEST_ASSERT(m7_write_path("/mnt-a/sub/inner", "inner", 5));
    KTEST_ASSERT(vfs_stat("/mnt-a/outer", &status, m7_root_cred()) == 0);
    KTEST_ASSERT(status.size == 5);
    KTEST_ASSERT(vfs_stat("/mnt-a/sub/inner", &status, m7_root_cred()) == 0);
    KTEST_ASSERT(status.size == 5);
    KTEST_ASSERT(vfs_umount("/mnt-a/sub", false));
    KTEST_ASSERT(vfs_stat("/mnt-a/sub/inner", &status, m7_root_cred()) ==
                 -UAPI_ENOENT);
    KTEST_ASSERT(vfs_stat("/mnt-a/outer", &status, m7_root_cred()) == 0);
    KTEST_ASSERT(vfs_umount("/mnt-a", false));
    KTEST_ASSERT(!vfs_umount("/mnt-a", false));
}

void m7_test_page_cache(void)
{
    struct vfs_file *file = NULL;
    struct vm_file *cache;
    static struct user_process process;
    uint64_t address = M7_BASE_FILE;

    for (size_t i = 0; i < sizeof(m7_pattern); i++) {
        m7_pattern[i] = (uint8_t)(i * 31u + 11u);
    }
    KTEST_ASSERT(m7_write_path("/cache", m7_pattern, sizeof(m7_pattern)));
    KTEST_ASSERT(vfs_open("/cache", UAPI_O_RDWR, 0, m7_root_cred(),
                          &file) == 0);
    KTEST_ASSERT(vfs_file_reserve(file, sizeof(m7_pattern)));
    cache = vfs_file_cache(file);
    KTEST_ASSERT(cache != NULL);
    KTEST_ASSERT(vfs_fsync(file) == 0);

    KTEST_ASSERT(m7_process_create(&process));
    KTEST_ASSERT(vm_map(&process, &address, sizeof(m7_pattern),
                        UAPI_PROT_READ | UAPI_PROT_WRITE,
                        UAPI_MAP_SHARED | UAPI_MAP_FIXED, cache, 0));
    KTEST_ASSERT(vm_process_range_valid(&process, address,
                                        sizeof(m7_pattern), false));
    KTEST_ASSERT(vm_copy_from_process(&process, m7_buffer, address,
                                      sizeof(m7_pattern)));
    KTEST_ASSERT(memcmp(m7_buffer, m7_pattern, sizeof(m7_pattern)) == 0);
    m7_fill(m7_buffer, 16, 0xEEu);
    KTEST_ASSERT(vm_copy_to_process(&process, address + KERNEL_PAGE_SIZE,
                                    m7_buffer, 16));
    KTEST_ASSERT(vm_unmap(&process, address, sizeof(m7_pattern)));
    user_process_destroy(&process);

    KTEST_ASSERT(vfs_fsync(file) == 0);
    memset(m7_buffer, 0, 16);
    KTEST_ASSERT(vfs_read(file, KERNEL_PAGE_SIZE, m7_buffer, 16) == 16);
    KTEST_ASSERT(m7_buffer[0] == 0xEEu && m7_buffer[15] == 0xEEu);
    vfs_file_put(file);
}

void m7_test_kfs_format(void)
{
    struct block_device *device = block_find("ram1");
    struct kfs_fsck_report report;
    struct uapi_stat status;
    char magic[8];

    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(kfs_format(device));
    KTEST_ASSERT(kfs_is_formatted(device));
    KTEST_ASSERT(kfs_superblock_magic(device, magic));
    KTEST_ASSERT(memcmp(magic, "KFS1M7", 6) == 0);
    KTEST_ASSERT(kfs_block_size() == KFS_BLOCK_SIZE);
    KTEST_ASSERT(kfs_fsck(device, &report));
    pr_info("m7: fresh kfs fsck errors=%u fixed=%u blocks=%u inodes=%u free_blocks=%u free_inodes=%u",
            report.errors, report.fixed, report.blocks_fixed,
            report.inodes_fixed, report.free_blocks, report.free_inodes);
    KTEST_ASSERT(report.errors == 0);
    KTEST_ASSERT(report.free_blocks > 0);
    KTEST_ASSERT(report.free_inodes > 0);

    KTEST_ASSERT(vfs_mkdir("/kfs", 0755u, m7_root_cred()) == 0);
    KTEST_ASSERT(vfs_mount_kfs("/kfs", device));
    KTEST_ASSERT(vfs_stat("/kfs", &status, m7_root_cred()) == 0);
    KTEST_ASSERT((status.mode & UAPI_S_IFMT) == UAPI_S_IFDIR);
    KTEST_ASSERT(vfs_umount("/kfs", false));
}

void m7_test_kfs_persistence(void)
{
    struct block_device *device = block_find("ram1");
    struct kfs_fsck_report report;
    long length;

    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(vfs_mount_kfs("/kfs", device));
    KTEST_ASSERT(m7_write_path("/kfs/data", "persist-data", 12));
    KTEST_ASSERT(vfs_umount("/kfs", false));

    KTEST_ASSERT(kfs_fsck(device, &report));
    KTEST_ASSERT(report.errors == 0);

    KTEST_ASSERT(vfs_mount_kfs("/kfs", device));
    length = m7_read_path("/kfs/data", m7_buffer, sizeof(m7_buffer));
    KTEST_ASSERT(length == 12);
    KTEST_ASSERT(memcmp(m7_buffer, "persist-data", 12) == 0);
    KTEST_ASSERT(vfs_umount("/kfs", false));
}

void m7_test_kfs_recovery(void)
{
    struct block_device *device = block_find("ram1");
    struct vfs_file *file = NULL;
    uint64_t replays;
    long length;

    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(vfs_mount_kfs("/kfs", device));
    replays = kfs_get_stats()->journal_replays;
    kfs_test_set_crash_after_commit(true);
    KTEST_ASSERT(vfs_open("/kfs/crash", UAPI_O_CREAT | UAPI_O_RDWR, 0644u,
                          m7_root_cred(), &file) == 0);
    vfs_file_put(file);
    KTEST_ASSERT(vfs_umount("/kfs", true));

    KTEST_ASSERT(vfs_mount_kfs("/kfs", device));
    KTEST_ASSERT(kfs_get_stats()->journal_replays > replays);
    KTEST_ASSERT(vfs_open("/kfs/crash", UAPI_O_RDWR, 0, m7_root_cred(),
                          &file) == 0);
    KTEST_ASSERT(vfs_write(file, 0, "recovered", 9) == 9);
    KTEST_ASSERT(vfs_fsync(file) == 0);
    vfs_file_put(file);
    KTEST_ASSERT(vfs_umount("/kfs", false));

    KTEST_ASSERT(vfs_mount_kfs("/kfs", device));
    length = m7_read_path("/kfs/crash", m7_buffer, sizeof(m7_buffer));
    KTEST_ASSERT(length == 9);
    KTEST_ASSERT(memcmp(m7_buffer, "recovered", 9) == 0);
    KTEST_ASSERT(vfs_umount("/kfs", false));
}

void m7_test_kfs_fsck(void)
{
    struct block_device *device = block_find("ram1");
    struct kfs_fsck_report report;
    long length;

    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(kfs_test_corrupt_block_bitmap(device));
    KTEST_ASSERT(kfs_fsck(device, &report));
    KTEST_ASSERT(report.errors > 0);
    KTEST_ASSERT(report.fixed > 0);
    KTEST_ASSERT(report.blocks_fixed > 0);
    KTEST_ASSERT(kfs_fsck(device, &report));
    KTEST_ASSERT(report.errors == 0);

    KTEST_ASSERT(vfs_mount_kfs("/kfs", device));
    length = m7_read_path("/kfs/data", m7_buffer, sizeof(m7_buffer));
    KTEST_ASSERT(length == 12);
    KTEST_ASSERT(memcmp(m7_buffer, "persist-data", 12) == 0);
    KTEST_ASSERT(vfs_umount("/kfs", false));
}

void m7_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_M7_MAX == UAPI_SYS_UMOUNT);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M6_MAX < UAPI_SYSCALL_M7_MAX);

    for (uint64_t number = UAPI_SYS_OPEN; number <= UAPI_SYSCALL_MAX;
         number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0);
    }
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_OPEN), "open") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_MKDIR), "mkdir") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_RMDIR), "rmdir") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_UNLINK), "unlink") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_RENAME), "rename") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_TRUNCATE), "truncate") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_FTRUNCATE), "ftruncate") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_GETDENTS), "getdents") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_STAT), "stat") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_FSTAT), "fstat") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_FSYNC), "fsync") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_CHMOD), "chmod") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_MOUNT), "mount") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_UMOUNT), "umount") == 0);

    KTEST_ASSERT(!syscall_is_valid(0));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(syscall_name(0) == NULL);
    KTEST_ASSERT(syscall_name(UAPI_SYSCALL_MAX + 1u) == NULL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYSCALL_MAX + 1u, 0, 0, 0, 0, 0, 0) ==
                 -UAPI_ENOSYS);
}

void m7_test_user_program(void)
{
    const struct kernel_module *module = module_get(2);
    const struct user_stats *user_stats;
    const struct syscall_stats *syscall_stats;
    struct syscall_stats before;
    static struct user_process process;
    const char *error = NULL;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);
    before = *syscall_get_stats();
    KTEST_ASSERT(user_process_load_module_index(&process, 2, "/m7test",
                                                &error));
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(process.loaded);
    KTEST_ASSERT(user_process_start(&process));
    KTEST_ASSERT(user_process_wait(&process, M7_WAIT_SECONDS));
    KTEST_ASSERT(process.exit_status == 0);

    user_stats = user_get_stats();
    syscall_stats = syscall_get_stats();
    KTEST_ASSERT(syscall_stats->opens > before.opens);
    KTEST_ASSERT(syscall_stats->mkdirs > before.mkdirs);
    KTEST_ASSERT(syscall_stats->rmdirs > before.rmdirs);
    KTEST_ASSERT(syscall_stats->unlinks > before.unlinks);
    KTEST_ASSERT(syscall_stats->renames > before.renames);
    KTEST_ASSERT(syscall_stats->truncates > before.truncates);
    KTEST_ASSERT(syscall_stats->getdents > before.getdents);
    KTEST_ASSERT(syscall_stats->stats > before.stats);
    KTEST_ASSERT(syscall_stats->fsyncs > before.fsyncs);
    KTEST_ASSERT(syscall_stats->chmods > before.chmods);
    KTEST_ASSERT(syscall_stats->mounts > before.mounts);
    KTEST_ASSERT(syscall_stats->umounts > before.umounts);
    KTEST_ASSERT(syscall_stats->file_writes > before.file_writes);
    KTEST_ASSERT(syscall_stats->reads > before.reads);
    KTEST_ASSERT(syscall_stats->seeks > before.seeks);
    KTEST_ASSERT(syscall_stats->closes > before.closes);
    KTEST_ASSERT(user_stats->exited > 0);

    pr_info("m7: ring-3 program pid=%d opens=%llu mounts=%llu getdents=%llu",
            process.pid, (unsigned long long)syscall_stats->opens,
            (unsigned long long)syscall_stats->mounts,
            (unsigned long long)syscall_stats->getdents);

    user_process_destroy(&process);
}
