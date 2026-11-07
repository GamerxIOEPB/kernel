#ifndef KERNEL_M19_TESTS_H
#define KERNEL_M19_TESTS_H

/* Assembly targets that begin with a five-byte NOP sled. */
long m19_livepatch_target_a(long value);
long m19_livepatch_target_b(long value);

void m19_test_livepatch_register(void);
void m19_test_livepatch_activate(void);
void m19_test_livepatch_quiesce(void);
void m19_test_livepatch_safety(void);
void m19_test_audit_ring(void);
void m19_test_lockdown_transitions(void);
void m19_test_lockdown_module_gate(void);
void m19_test_lockdown_livepatch_gate(void);
void m19_test_hardening_image_policy(void);

#endif /* KERNEL_M19_TESTS_H */
