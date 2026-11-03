#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/net.h>
#include <kernel/net_internal.h>
#include <kernel/net_socket.h>
#include <kernel/string.h>

static bool net_udp_checksum4(uint32_t source, uint32_t destination,
                              const uint8_t *packet, size_t length)
{
    uint32_t sum;

    sum = net_checksum_pseudo4(source, destination, NET_IPPROTO_UDP,
                               (uint16_t)length, 0);
    sum = net_checksum_add(sum, packet, length);
    return net_checksum_finish(sum) == 0;
}

static bool net_udp_checksum6(const uint8_t source[16],
                              const uint8_t destination[16],
                              const uint8_t *packet, size_t length)
{
    uint32_t sum;

    sum = net_checksum_pseudo6(source, destination, NET_IPPROTO_UDP,
                               (uint32_t)length, 0);
    sum = net_checksum_add(sum, packet, length);
    return net_checksum_finish(sum) == 0;
}

void net_udp_input4(struct net_device *device, uint32_t source,
                    uint32_t destination, const uint8_t *payload,
                    size_t length)
{
    const struct net_udp_header *header;
    uint16_t source_port;
    uint16_t destination_port;
    uint16_t udp_length;
    const uint8_t *data;
    size_t data_length;
    struct net_stats *stats = net_stats_internal();

    if (device == NULL || payload == NULL || length < NET_UDP_HEADER) {
        stats->udp_bad++;
        stats->rx_malformed++;
        return;
    }
    header = (const struct net_udp_header *)payload;
    udp_length = net_ntohs(header->length);
    if (udp_length < NET_UDP_HEADER || udp_length > length) {
        stats->udp_bad++;
        return;
    }
    if (header->checksum != 0 &&
        !net_udp_checksum4(source, destination, payload, udp_length)) {
        stats->udp_bad++;
        return;
    }
    source_port = net_ntohs(header->source_port);
    destination_port = net_ntohs(header->destination_port);
    data = payload + NET_UDP_HEADER;
    data_length = udp_length - NET_UDP_HEADER;
    stats->udp_rx++;

    if (destination_port == 68u) {
        net_dhcp_input4(device, source, destination, source_port,
                        destination_port, data, data_length);
    }
    net_dns_input4(device, source, destination, source_port, destination_port,
                   data, data_length);
    net_socket_deliver4(device, source, destination, source_port,
                        destination_port, data, data_length);
}

void net_udp_input6(struct net_device *device, const uint8_t source[16],
                    const uint8_t destination[16], const uint8_t *payload,
                    size_t length)
{
    const struct net_udp_header *header;
    uint16_t source_port;
    uint16_t destination_port;
    uint16_t udp_length;
    const uint8_t *data;
    size_t data_length;
    struct net_stats *stats = net_stats_internal();

    if (device == NULL || source == NULL || destination == NULL ||
        payload == NULL || length < NET_UDP_HEADER) {
        stats->udp_bad++;
        stats->rx_malformed++;
        return;
    }
    header = (const struct net_udp_header *)payload;
    udp_length = net_ntohs(header->length);
    if (udp_length < NET_UDP_HEADER || udp_length > length ||
        header->checksum == 0) {
        stats->udp_bad++;
        return;
    }
    if (!net_udp_checksum6(source, destination, payload, udp_length)) {
        stats->udp_bad++;
        return;
    }
    source_port = net_ntohs(header->source_port);
    destination_port = net_ntohs(header->destination_port);
    data = payload + NET_UDP_HEADER;
    data_length = udp_length - NET_UDP_HEADER;
    stats->udp_rx++;

    net_socket_deliver6(device, source, destination, source_port,
                        destination_port, data, data_length);
}

static uint32_t net_udp_source4(struct net_device *device,
                                uint32_t destination, uint32_t source)
{
    struct net_device *route = NULL;
    uint32_t next_hop = 0;

    if (source != 0) {
        return source;
    }
    if (destination == NET_IPV4_BROADCAST) {
        return device != NULL && device->configured4 ? device->ipv4_address
                                                     : 0;
    }
    if ((destination & NET_IPV4_LOOPBACK_MASK) == NET_IPV4_LOOPBACK_NET) {
        return NET_IPV4_LOOPBACK;
    }
    if (device != NULL &&
        net_route_lookup4_in_ns(device->ns, destination, &route, &next_hop) &&
        route != NULL &&
        route->configured4) {
        return route->ipv4_address;
    }
    return device != NULL && device->configured4 ? device->ipv4_address : 0;
}

static bool net_udp_source6(struct net_device *device,
                            const uint8_t destination[16],
                            uint8_t source[16])
{
    static const uint8_t zero[16] = {0};
    static const uint8_t loopback[16] = {0, 0, 0, 0, 0, 0, 0, 0,
                                         0, 0, 0, 0, 0, 0, 0, 1};
    struct net_device *route = NULL;
    uint8_t next_hop[16];

    if (memcmp(source, zero, 16u) != 0) {
        return true;
    }
    if (memcmp(destination, loopback, 16u) == 0) {
        memcpy(source, loopback, 16u);
        return true;
    }
    if (device != NULL &&
        net_route_lookup6_in_ns(device->ns, destination, &route, next_hop) &&
        route != NULL &&
        route->configured6) {
        memcpy(source, route->ipv6_address, 16u);
        return true;
    }
    if (device != NULL && device->configured6) {
        memcpy(source, device->ipv6_address, 16u);
        return true;
    }
    return false;
}

bool net_udp_send4(struct net_device *device, uint32_t source,
                   uint16_t source_port, uint32_t destination,
                   uint16_t destination_port, const void *payload,
                   size_t length)
{
    uint8_t packet[NET_MTU];
    struct net_udp_header *header = (struct net_udp_header *)packet;
    uint16_t udp_length;
    uint16_t checksum;
    uint32_t sum;

    if (device == NULL || !device->used || payload == NULL ||
        length > NET_MTU - NET_UDP_HEADER ||
        length > UINT16_MAX - NET_UDP_HEADER) {
        return false;
    }
    source = net_udp_source4(device, destination, source);
    udp_length = (uint16_t)(NET_UDP_HEADER + length);
    memset(packet, 0, NET_UDP_HEADER);
    header->source_port = net_htons(source_port);
    header->destination_port = net_htons(destination_port);
    header->length = net_htons(udp_length);
    header->checksum = 0;
    memcpy(packet + NET_UDP_HEADER, payload, length);
    sum = net_checksum_pseudo4(source, destination, NET_IPPROTO_UDP,
                               udp_length, 0);
    sum = net_checksum_add(sum, packet, udp_length);
    checksum = net_checksum_finish(sum);
    if (checksum == 0) {
        checksum = 0xFFFFu;
    }
    header->checksum = net_htons(checksum);
    return net_ipv4_send(device, source, destination, NET_IPPROTO_UDP, 64,
                         packet, udp_length);
}

bool net_udp_send6(struct net_device *device, const uint8_t source[16],
                   uint16_t source_port, const uint8_t destination[16],
                   uint16_t destination_port, const void *payload,
                   size_t length)
{
    uint8_t packet[NET_MTU];
    uint8_t selected[16];
    struct net_udp_header *header = (struct net_udp_header *)packet;
    uint16_t udp_length;
    uint16_t checksum;
    uint32_t sum;

    if (device == NULL || !device->used || source == NULL ||
        destination == NULL || payload == NULL ||
        length > NET_MTU - NET_UDP_HEADER ||
        length > UINT16_MAX - NET_UDP_HEADER) {
        return false;
    }
    memcpy(selected, source, 16u);
    if (!net_udp_source6(device, destination, selected)) {
        return false;
    }
    udp_length = (uint16_t)(NET_UDP_HEADER + length);
    memset(packet, 0, NET_UDP_HEADER);
    header->source_port = net_htons(source_port);
    header->destination_port = net_htons(destination_port);
    header->length = net_htons(udp_length);
    header->checksum = 0;
    memcpy(packet + NET_UDP_HEADER, payload, length);
    sum = net_checksum_pseudo6(selected, destination, NET_IPPROTO_UDP,
                               udp_length, 0);
    sum = net_checksum_add(sum, packet, udp_length);
    checksum = net_checksum_finish(sum);
    if (checksum == 0) {
        checksum = 0xFFFFu;
    }
    header->checksum = net_htons(checksum);
    return net_ipv6_send(device, selected, destination, NET_IPPROTO_UDP, 64,
                         packet, udp_length);
}
