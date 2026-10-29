#ifndef KERNEL_M7_TESTS_H
#define KERNEL_M7_TESTS_H

void m7_test_block_device(void);
void m7_test_vfs_root(void);
void m7_test_path_resolution(void);
void m7_test_file_io(void);
void m7_test_rename_unlink(void);
void m7_test_permissions(void);
void m7_test_mount_unmount(void);
void m7_test_page_cache(void);
void m7_test_kfs_format(void);
void m7_test_kfs_persistence(void);
void m7_test_kfs_recovery(void);
void m7_test_kfs_fsck(void);
void m7_test_syscall_table(void);
void m7_test_user_program(void);

#endif /* KERNEL_M7_TESTS_H */
