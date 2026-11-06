#ifndef KERNEL_M17_TESTS_H
#define KERNEL_M17_TESTS_H

void m17_test_syscall_table(void);
void m17_test_container_rootfs(void);
void m17_test_container_rootfs_reject(void);
void m17_test_vfs_chroot(void);
void m17_test_vfs_chroot_ops(void);
void m17_test_user_program(void);

#endif /* KERNEL_M17_TESTS_H */
