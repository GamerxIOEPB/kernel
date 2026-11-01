#ifndef KERNEL_NET_PROTO_H
#define KERNEL_NET_PROTO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/compiler.h>

#define NET_ETHERTYPE_IPV4 0x0800u
#define NET_ETHERTYPE_ARP  0x0806u
#define NET_ETHERTYPE_IPV6 0x86DDu
#define NET_ETHERTYPE_VLAN 0x8100u

#define NET_IPPROTO_ICMP   1u
#define NET_IPPROTO_TCP    6u
#define NET_IPPROTO_UDP    17u
#define NET_IPPROTO_ICMPV6 58u
#define NET_IPPROTO_HOPOPTS 0u
#define NET_IPPROTO_ROUTING 43u
#define NET_IPPROTO_FRAGMENT 44u
#define NET_IPPROTO_AH     51u
#define NET_IPPROTO_DSTOPTS 60u

#define NET_IPV4_MIN_HEADER 20u
#define NET_IPV6_HEADER 40u
#define NET_ETH_HEADER 14u
#define NET_ARP_HEADER 28u
#define NET_ICMP_HEADER 8u
#define NET_UDP_HEADER 8u
#define NET_TCP_HEADER 20u
#define NET_IPV4_MAX_PAYLOAD 65535u
#define NET_IPV6_MAX_PAYLOAD 65535u

#define NET_TCP_FIN 0x001u
#define NET_TCP_SYN 0x002u
#define NET_TCP_RST 0x004u
#define NET_TCP_PSH 0x008u
#define NET_TCP_ACK 0x010u
#define NET_TCP_URG 0x020u

#define NET_ICMP_ECHO_REPLY 0u
#define NET_ICMP_ECHO_REQUEST 8u
#define NET_ICMPV6_ECHO_REQUEST 128u
#define NET_ICMPV6_ECHO_REPLY 129u
#define NET_ICMPV6_NEIGHBOR_SOLICIT 135u
#define NET_ICMPV6_NEIGHBOR_ADVERTISEMENT 136u

#define NET_IPV4_BROADCAST 0xFFFFFFFFu
#define NET_IPV4_ANY 0u
#define NET_IPV4_LOOPBACK 0x7F000001u
#define NET_IPV4_LOOPBACK_NET 0x7F000000u
#define NET_IPV4_LOOPBACK_MASK 0xFF000000u
#define NET_IPV4_LINKLOCAL_NET 0xA9FE0000u
#define NET_IPV4_LINKLOCAL_MASK 0xFFFF0000u

struct net_eth_header {
    uint8_t destination[6];
    uint8_t source[6];
    uint16_t ethertype;
} KERNEL_PACKED;

struct net_arp_header {
    uint16_t hardware_type;
    uint16_t protocol_type;
    uint8_t hardware_length;
    uint8_t protocol_length;
    uint16_t operation;
    uint8_t sender_hardware[6];
    uint32_t sender_protocol;
    uint8_t target_hardware[6];
    uint32_t target_protocol;
} KERNEL_PACKED;

struct net_ipv4_header {
    uint8_t version_ihl;
    uint8_t dscp_ecn;
    uint16_t total_length;
    uint16_t identification;
    uint16_t flags_fragment;
    uint8_t ttl;
    uint8_t protocol;
    uint16_t checksum;
    uint32_t source;
    uint32_t destination;
} KERNEL_PACKED;

struct net_ipv6_header {
    uint32_t version_flow;
    uint16_t payload_length;
    uint8_t next_header;
    uint8_t hop_limit;
    uint8_t source[16];
    uint8_t destination[16];
} KERNEL_PACKED;

struct net_icmp_header {
    uint8_t type;
    uint8_t code;
    uint16_t checksum;
    uint32_t rest;
} KERNEL_PACKED;

struct net_udp_header {
    uint16_t source_port;
    uint16_t destination_port;
    uint16_t length;
    uint16_t checksum;
} KERNEL_PACKED;

struct net_tcp_header {
    uint16_t source_port;
    uint16_t destination_port;
    uint32_t sequence;
    uint32_t acknowledgement;
    uint8_t data_offset;
    uint8_t flags;
    uint16_t window;
    uint16_t checksum;
    uint16_t urgent;
} KERNEL_PACKED;

static inline uint16_t net_htons(uint16_t value)
{
    return (uint16_t)((value << 8) | (value >> 8));
}

static inline uint16_t net_ntohs(uint16_t value)
{
    return net_htons(value);
}

static inline uint32_t net_htonl(uint32_t value)
{
    return ((value & 0x000000FFu) << 24) |
           ((value & 0x0000FF00u) << 8) |
           ((value & 0x00FF0000u) >> 8) |
           ((value & 0xFF000000u) >> 24);
}

static inline uint32_t net_ntohl(uint32_t value)
{
    return net_htonl(value);
}

static inline uint32_t net_ipv4(uint8_t a, uint8_t b, uint8_t c, uint8_t d)
{
    return ((uint32_t)a << 24) | ((uint32_t)b << 16) |
           ((uint32_t)c << 8) | (uint32_t)d;
}

uint32_t net_checksum_add(uint32_t sum, const void *data, size_t length);
uint16_t net_checksum_finish(uint32_t sum);
uint16_t net_checksum(const void *data, size_t length, uint32_t seed);
uint32_t net_checksum_pseudo4(uint32_t source, uint32_t destination,
                              uint8_t protocol, uint16_t length,
                              uint32_t seed);
uint32_t net_checksum_pseudo6(const uint8_t source[16],
                              const uint8_t destination[16],
                              uint8_t protocol, uint32_t length,
                              uint32_t seed);

#endif /* KERNEL_NET_PROTO_H */
