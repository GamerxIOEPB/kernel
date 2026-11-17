#ifndef KERNEL_M38_TESTS_H
#define KERNEL_M38_TESTS_H

void m38_test_map_isolation(void);
void m38_test_transitions(void);
void m38_test_retpoline(void);
void m38_test_nospec_mask(void);
void m38_test_nospec_dispatch(void);
void m38_test_user_probe(void);
void m38_test_cache_timing(void);

#endif /* KERNEL_M38_TESTS_H */
