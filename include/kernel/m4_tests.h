#ifndef KERNEL_M4_TESTS_H
#define KERNEL_M4_TESTS_H

void m4_test_smp_online(void);
void m4_test_smp_ping(void);
void m4_test_smp_call(void);
void m4_test_smp_tlb(void);
void m4_test_sched_init(void);
void m4_test_sched_thread(void);
void m4_test_sched_cross_cpu(void);
void m4_test_sched_preempt(void);
void m4_test_sched_spinlock(void);
void m4_test_sched_ticks(void);

#endif /* KERNEL_M4_TESTS_H */
