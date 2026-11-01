#ifndef KERNEL_NET_INTERNAL_H
#define KERNEL_NET_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/net.h>

struct net_socket;

struct net_stats *net_stats_internal(void);
void net_arp_input(struct net_device *device, const uint8_t *frame,
                   size_t length);
bool net_arp_resolve(struct net_device *device, uint32_t address,
                     uint8_t mac[6], uint32_t timeout_ms);
void net_arp_announce(struct net_device *device, uint32_t address);

void net_ipv4_input(struct net_device *device, const uint8_t *frame,
                    size_t length);
void net_ipv6_input(struct net_device *device, const uint8_t *frame,
                    size_t length);
bool net_ipv4_send(struct net_device *device, uint32_t source,
                   uint32_t destination, uint8_t protocol, uint8_t ttl,
                   const void *payload, size_t length);
bool net_ipv6_send(struct net_device *device, const uint8_t source[16],
                   const uint8_t destination[16], uint8_t protocol,
                   uint8_t hop_limit, const void *payload, size_t length);

void net_icmp_input4(struct net_device *device, uint32_t source,
                     uint32_t destination, const uint8_t *payload,
                     size_t length);
void net_icmp_input6(struct net_device *device, const uint8_t source[16],
                     const uint8_t destination[16], const uint8_t *payload,
                     size_t length);
void net_icmpv6_nd_input(struct net_device *device, const uint8_t source[16],
                         const uint8_t destination[16],
                         const uint8_t *payload, size_t length);

void net_udp_input4(struct net_device *device, uint32_t source,
                    uint32_t destination, const uint8_t *payload,
                    size_t length);
void net_udp_input6(struct net_device *device, const uint8_t source[16],
                    const uint8_t destination[16], const uint8_t *payload,
                    size_t length);
bool net_udp_send4(struct net_device *device, uint32_t source,
                   uint16_t source_port, uint32_t destination,
                   uint16_t destination_port, const void *payload,
                   size_t length);
bool net_udp_send6(struct net_device *device, const uint8_t source[16],
                   uint16_t source_port, const uint8_t destination[16],
                   uint16_t destination_port, const void *payload,
                   size_t length);

void net_tcp_input4(struct net_device *device, uint32_t source,
                    uint32_t destination, const uint8_t *payload,
                    size_t length);
void net_tcp_input6(struct net_device *device, const uint8_t source[16],
                    const uint8_t destination[16], const uint8_t *payload,
                    size_t length);
bool net_tcp_send_segment(struct net_socket *socket, uint8_t flags,
                          uint32_t sequence, uint32_t acknowledgement,
                          const void *payload, size_t length);
void net_tcp_poll_socket(struct net_socket *socket, uint32_t now_ms);
void net_tcp_abort(struct net_socket *socket);
int net_tcp_connect(struct net_socket *socket, uint32_t timeout_ms);
long net_tcp_send_data(struct net_socket *socket, const void *data,
                       size_t length, uint32_t timeout_ms);
int net_tcp_close_socket(struct net_socket *socket, uint32_t timeout_ms);
void net_tcp_cleanup_socket(struct net_socket *socket);
bool net_tcp_attach_listener(struct net_device *device, uint32_t destination,
                             const uint8_t destination6[16],
                             const uint8_t *payload, size_t length);

void net_dhcp_input4(struct net_device *device, uint32_t source,
                     uint32_t destination, uint16_t source_port,
                     uint16_t destination_port, const uint8_t *payload,
                     size_t length);
void net_dns_input4(struct net_device *device, uint32_t source,
                    uint32_t destination, uint16_t source_port,
                    uint16_t destination_port, const uint8_t *payload,
                    size_t length);

bool net_socket_matches4(const struct net_socket *socket, uint32_t address,
                         uint16_t port);
bool net_socket_matches6(const struct net_socket *socket,
                         const uint8_t address[16], uint16_t port);
void net_socket_deliver4(struct net_device *device, uint32_t source,
                         uint32_t destination, uint16_t source_port,
                         uint16_t destination_port, const uint8_t *payload,
                         size_t length);
void net_socket_deliver6(struct net_device *device, const uint8_t source[16],
                         const uint8_t destination[16], uint16_t source_port,
                         uint16_t destination_port, const uint8_t *payload,
                         size_t length);

#endif /* KERNEL_NET_INTERNAL_H */
