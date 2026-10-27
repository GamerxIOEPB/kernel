#ifndef KERNEL_M2_TESTS_H
#define KERNEL_M2_TESTS_H

void m2_test_boot_snapshot(void);
void m2_test_pmm_stats(void);
void m2_test_pmm_alloc(void);
void m2_test_pmm_contiguous(void);
void m2_test_pmm_stress(void);
void m2_test_pmm_exhaustion(void);
void m2_test_pmm_reclaim(void);

void m2_test_paging_layout(void);
void m2_test_paging_wx(void);
void m2_test_paging_map(void);
void m2_test_paging_readonly(void);
void m2_test_paging_nx(void);
void m2_test_paging_guards(void);

void m2_test_heap_basic(void);
void m2_test_heap_aligned(void);
void m2_test_heap_stress(void);
void m2_test_heap_exhaustion(void);

void m2_test_slab_basic(void);
void m2_test_slab_grow(void);

#endif /* KERNEL_M2_TESTS_H */
