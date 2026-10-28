#ifndef KERNEL_M6_TESTS_H
#define KERNEL_M6_TESTS_H

void m6_test_address_space(void);
void m6_test_vma_api(void);
void m6_test_demand_paging(void);
void m6_test_file_mapping(void);
void m6_test_cow_fork(void);
void m6_test_reclaim_swap(void);
void m6_test_pressure_reclaim(void);
void m6_test_swap_device(void);
void m6_test_syscall_table(void);
void m6_test_user_program(void);

#endif /* KERNEL_M6_TESTS_H */
