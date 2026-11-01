#ifndef KERNEL_M11_TESTS_H
#define KERNEL_M11_TESTS_H

void m11_test_pbuf(void);
void m11_test_checksum(void);
void m11_test_stack_init(void);
void m11_test_loopback(void);
void m11_test_ipv6(void);
void m11_test_arp_fuzz(void);
void m11_test_dhcp(void);
void m11_test_routing(void);
void m11_test_live_sockets(void);
void m11_test_dns(void);
void m11_test_hostfwd(void);
void m11_test_stress(void);
void m11_test_syscall_table(void);
void m11_test_user_program(void);

#endif /* KERNEL_M11_TESTS_H */
