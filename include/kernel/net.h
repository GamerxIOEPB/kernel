#ifndef KERNEL_NET_H
#define KERNEL_NET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/net_pbuf.h>
#include <kernel/net_proto.h>
#include <kernel/ns.h>

#define NET_MAX_DEVICES 16u
#define NET_NAME_MAX 8u
#define NET_DRIVER_NAME_MAX 16u
#define NET_MAX_ROUTES 48u
#define NET_MTU 1500u
#define NET_FRAME_MAX (NET_MTU + 18u)
#define NET_ARP_CACHE_SIZE 16u

#define NET_DEVICE_FLAG_LOOPBACK (1u << 0)
#define NET_DEVICE_FLAG_UP       (1u << 1)
#define NET_DEVICE_FLAG_BROADCAST (1u << 2)

#define NET_AF_INET 2u
#define NET_AF_INET6 10u
#define NET_SOCK_STREAM 1u
#define NET_SOCK_DGRAM 2u
#define NET_IPPROTO_IP 0u

#define NET_SOCKET_TIMEOUT_MS 5000u
#define NET_ACCEPT_TIMEOUT_MS 5000u

struct net_device;

typedef bool (*net_send_frame_t)(void *context, const void *frame,
                                 size_t length);
typedef void (*net_poll_device_t)(void *context);

struct net_device {
    bool used;
    struct net_namespace *ns;
    char name[NET_NAME_MAX];
    char driver[NET_DRIVER_NAME_MAX];
    uint8_t mac[6];
    uint32_t mtu;
    uint32_t flags;

    bool configured4;
    uint32_t ipv4_address;
    uint32_t ipv4_netmask;
    uint32_t ipv4_gateway;
    uint32_t ipv4_dns;
    uint16_t ipv4_dns_port;

    bool configured6;
    uint8_t ipv6_address[16];
    uint8_t ipv6_prefix;
    uint8_t ipv6_gateway[16];

    void *context;
    net_send_frame_t send;
    net_poll_device_t poll;

    uint64_t tx_packets;
    uint64_t rx_packets;
    uint64_t tx_bytes;
    uint64_t rx_bytes;
    uint64_t tx_errors;
    uint64_t rx_dropped;
    uint64_t irq_count;
};

struct net_route {
    bool used;
    struct net_namespace *ns;
    uint8_t family;
    uint8_t prefix;
    uint32_t destination;
    uint32_t netmask;
    uint32_t gateway;
    uint8_t destination6[16];
    uint8_t gateway6[16];
    struct net_device *device;
};

struct net_stats {
    uint64_t rx_packets;
    uint64_t tx_packets;
    uint64_t rx_bytes;
    uint64_t tx_bytes;
    uint64_t rx_dropped;
    uint64_t rx_malformed;
    uint64_t arp_requests;
    uint64_t arp_replies;
    uint64_t arp_drops;
    uint64_t ipv4_rx;
    uint64_t ipv4_tx;
    uint64_t ipv4_bad;
    uint64_t ipv6_rx;
    uint64_t ipv6_tx;
    uint64_t ipv6_bad;
    uint64_t icmp_rx;
    uint64_t icmp_tx;
    uint64_t icmpv6_rx;
    uint64_t icmpv6_tx;
    uint64_t udp_rx;
    uint64_t udp_tx;
    uint64_t udp_bad;
    uint64_t tcp_rx;
    uint64_t tcp_tx;
    uint64_t tcp_bad;
    uint64_t dhcp_rx;
    uint64_t dhcp_tx;
    uint64_t dns_rx;
    uint64_t dns_tx;
    uint64_t fuzz_drops;
    uint64_t socket_allocations;
    uint64_t socket_frees;
};

struct net_addr {
    uint8_t family;
    uint16_t port;
    uint32_t ipv4;
    uint8_t ipv6[16];
    uint32_t scope_id;
};

bool net_init(void);
void net_poll(void);
void net_report(void);
const struct net_stats *net_get_stats(void);
void net_stats_reset(void);

/* Network-namespace lifecycle. The initial namespace is created by ns_init(). */
bool net_ns_init(struct net_namespace *ns);
void net_ns_release(struct net_namespace *ns);

struct net_device *net_register_device(const char *name, const char *driver,
                                       const uint8_t mac[6], uint32_t mtu,
                                       uint32_t flags, void *context,
                                       net_send_frame_t send,
                                       net_poll_device_t poll);
struct net_device *net_register_device_in_ns(struct net_namespace *ns,
                                             const char *name,
                                             const char *driver,
                                             const uint8_t mac[6],
                                             uint32_t mtu, uint32_t flags,
                                             void *context,
                                             net_send_frame_t send,
                                             net_poll_device_t poll);
void net_unregister_device(struct net_device *device);
uint32_t net_device_count(void);
uint32_t net_device_count_in_ns(struct net_namespace *ns);
struct net_device *net_device_at(uint32_t index);
struct net_device *net_device_at_in_ns(struct net_namespace *ns,
                                       uint32_t index);
struct net_device *net_find_device(const char *name);
struct net_device *net_find_device_in_ns(struct net_namespace *ns,
                                         const char *name);
struct net_device *net_default_device(void);
struct net_device *net_default_device_in_ns(struct net_namespace *ns);
void net_set_default_device(struct net_device *device);
bool net_device_is_up(const struct net_device *device);
bool net_device_send(struct net_device *device, const void *frame,
                     size_t length);
void net_input(struct net_device *device, const void *frame, size_t length);

int net_iface_configure4(struct net_device *device, uint32_t address,
                         uint32_t netmask, uint32_t gateway);
int net_iface_configure6(struct net_device *device, const uint8_t address[16],
                         uint8_t prefix, const uint8_t gateway[16]);
int net_iface_set_dns4(struct net_device *device, uint32_t dns,
                       uint16_t port);
bool net_iface_is_local4(const struct net_device *device, uint32_t address);

bool net_route_add4(uint32_t destination, uint32_t netmask, uint32_t gateway,
                    struct net_device *device);
bool net_route_add6(const uint8_t destination[16], uint8_t prefix,
                    const uint8_t gateway[16], struct net_device *device);
bool net_route_remove4(uint32_t destination, uint32_t netmask,
                       struct net_device *device);
bool net_route_lookup4_in_ns(struct net_namespace *ns, uint32_t destination,
                             struct net_device **device, uint32_t *next_hop);
bool net_route_lookup6_in_ns(struct net_namespace *ns,
                             const uint8_t destination[16],
                             struct net_device **device,
                             uint8_t next_hop[16]);
void net_route_flush(struct net_device *device);
bool net_route_lookup4(uint32_t destination, struct net_device **device,
                       uint32_t *next_hop);
bool net_route_lookup6(const uint8_t destination[16],
                       struct net_device **device, uint8_t next_hop[16]);
uint32_t net_route_count(void);
const struct net_route *net_route_at(uint32_t index);

uint32_t net_arp_cache_count(void);
bool net_arp_cache_lookup(uint32_t address, uint8_t mac[6],
                          struct net_device **device);
void net_arp_cache_flush(void);

int net_dhcp_acquire(struct net_device *device, uint32_t timeout_ms);
int net_dns_resolve4(const char *name, uint32_t server, uint16_t port,
                     uint32_t *address, uint32_t timeout_ms);
int net_dns_resolve6(const char *name, uint32_t server, uint16_t port,
                     uint8_t address[16], uint32_t timeout_ms);
int net_ping4(uint32_t destination, uint16_t identifier, uint16_t sequence,
              uint32_t timeout_ms, uint32_t *rtt_microseconds);
int net_ping6(const uint8_t destination[16], uint16_t identifier,
              uint16_t sequence, uint32_t timeout_ms,
              uint32_t *rtt_microseconds);

uint32_t net_now_ms(void);
uint32_t net_random(void);
void net_seed_random(uint32_t seed);

#endif /* KERNEL_NET_H */
