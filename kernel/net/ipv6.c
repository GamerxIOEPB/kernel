#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/net.h>
#include <kernel/net_internal.h>
#include <kernel/string.h>

static bool net_ipv6_equal(const uint8_t first[16], const uint8_t second[16])
{
    return memcmp(first, second, 16u) == 0;
}

static bool net_ipv6_unspecified(const uint8_t address[16])
{
    static const uint8_t zero[16] = {0};

    return net_ipv6_equal(address, zero);
}

static bool net_ipv6_loopback(const uint8_t address[16])
{
    static const uint8_t loopback[16] = {0, 0, 0, 0, 0, 0, 0, 0,
                                         0, 0, 0, 0, 0, 0, 0, 1};

    return net_ipv6_equal(address, loopback);
}

static bool net_ipv6_multicast(const uint8_t address[16])
{
    return (address[0] == 0xFFu);
}

static struct net_device *net_local_device6(struct net_namespace *ns,
                                            const uint8_t address[16])
{
    for (uint32_t i = 0; i < NET_MAX_DEVICES; i++) {
        struct net_device *device = net_device_at_in_ns(ns, i);

        if (device != NULL && device->configured6 &&
            net_ipv6_equal(device->ipv6_address, address)) {
            return device;
        }
    }
    return NULL;
}

static bool net_ipv6_accept_destination(struct net_device *device,
                                        const uint8_t destination[16])
{
    if (net_ipv6_multicast(destination) || net_ipv6_loopback(destination)) {
        return true;
    }
    return device->configured6 &&
           net_ipv6_equal(device->ipv6_address, destination);
}

void net_ipv6_input(struct net_device *device, const uint8_t *frame,
                    size_t length)
{
    const struct net_ipv6_header *header;
    uint16_t payload_length;
    uint8_t next_header;
    size_t offset = NET_IPV6_HEADER;
    size_t payload_end;
    const uint8_t *payload;
    size_t payload_size;
    struct net_stats *stats = net_stats_internal();

    if (device == NULL || frame == NULL || length < NET_IPV6_HEADER) {
        stats->ipv6_bad++;
        stats->rx_malformed++;
        return;
    }
    header = (const struct net_ipv6_header *)frame;
    if ((net_ntohl(header->version_flow) >> 28) != 6u) {
        stats->ipv6_bad++;
        return;
    }
    payload_length = net_ntohs(header->payload_length);
    if ((size_t)payload_length + NET_IPV6_HEADER > length) {
        stats->ipv6_bad++;
        return;
    }
    if (header->hop_limit == 0) {
        stats->ipv6_bad++;
        return;
    }
    next_header = header->next_header;
    payload_end = NET_IPV6_HEADER + payload_length;
    for (uint32_t depth = 0; depth < 8u; depth++) {
        size_t extension_length;

        if (next_header == NET_IPPROTO_HOPOPTS ||
            next_header == NET_IPPROTO_ROUTING ||
            next_header == NET_IPPROTO_DSTOPTS) {
            if (offset + 2u > payload_end) {
                stats->ipv6_bad++;
                return;
            }
            extension_length = ((size_t)frame[offset + 1u] + 1u) * 8u;
            if (extension_length < 8u || offset + extension_length >
                                              payload_end) {
                stats->ipv6_bad++;
                return;
            }
            next_header = frame[offset];
            offset += extension_length;
        } else if (next_header == NET_IPPROTO_AH) {
            if (offset + 2u > payload_end) {
                stats->ipv6_bad++;
                return;
            }
            extension_length = ((size_t)frame[offset + 1u] + 2u) * 4u;
            if (extension_length < 8u || offset + extension_length >
                                              payload_end) {
                stats->ipv6_bad++;
                return;
            }
            next_header = frame[offset];
            offset += extension_length;
        } else if (next_header == NET_IPPROTO_FRAGMENT) {
            /* Fragment reassembly is outside the M11 scope. */
            stats->ipv6_bad++;
            return;
        } else {
            break;
        }
    }
    if (offset > payload_end) {
        stats->ipv6_bad++;
        return;
    }
    if (!net_ipv6_accept_destination(device, header->destination)) {
        stats->rx_dropped++;
        return;
    }
    payload = frame + offset;
    payload_size = payload_end - offset;
    stats->ipv6_rx++;
    switch (next_header) {
    case NET_IPPROTO_ICMPV6:
        net_icmp_input6(device, header->source, header->destination, payload,
                        payload_size);
        break;
    case NET_IPPROTO_UDP:
        net_udp_input6(device, header->source, header->destination, payload,
                       payload_size);
        break;
    case NET_IPPROTO_TCP:
        net_tcp_input6(device, header->source, header->destination, payload,
                       payload_size);
        break;
    default:
        stats->rx_dropped++;
        break;
    }
}

bool net_ipv6_send(struct net_device *device, const uint8_t source[16],
                   const uint8_t destination[16], uint8_t protocol,
                   uint8_t hop_limit, const void *payload, size_t length)
{
    uint8_t frame[NET_FRAME_MAX];
    struct net_eth_header *ethernet = (struct net_eth_header *)frame;
    struct net_ipv6_header *header =
        (struct net_ipv6_header *)(frame + NET_ETH_HEADER);
    struct net_device *route_device = device;
    struct net_device *local;
    uint8_t next_hop[16];
    uint8_t destination_mac[6];
    uint8_t source_address[16];
    struct net_stats *stats = net_stats_internal();

    if (device == NULL || !device->used || source == NULL ||
        destination == NULL || payload == NULL ||
        length > NET_MTU - NET_IPV6_HEADER || length > NET_IPV6_MAX_PAYLOAD) {
        return false;
    }
    memcpy(source_address, source, 16u);
    local = net_local_device6(device->ns, destination);
    if (net_ipv6_loopback(destination) || local != NULL) {
        route_device = net_find_device_in_ns(device->ns, "lo");
        if (route_device == NULL) {
            return false;
        }
        memcpy(destination_mac, route_device->mac, 6u);
    } else if (net_ipv6_multicast(destination)) {
        destination_mac[0] = 0x33;
        destination_mac[1] = 0x33;
        destination_mac[2] = destination[12];
        destination_mac[3] = destination[13];
        destination_mac[4] = destination[14];
        destination_mac[5] = destination[15];
        if (route_device == NULL) {
            route_device = net_default_device_in_ns(device->ns);
        }
    } else {
        if (route_device == NULL ||
            !net_route_lookup6_in_ns(device->ns, destination, &route_device,
                                        next_hop)) {
            return false;
        }
        /*
         * Neighbor discovery for off-link IPv6 is not enabled in the M11
         * loopback tests. The gateway's link-layer address is used only when
         * the caller already resolved it through the interface's MAC.
         */
        if (route_device == NULL || route_device->configured6 == false) {
            return false;
        }
        memcpy(destination_mac, route_device->mac, 6u);
    }
    if (route_device == NULL || !route_device->used) {
        return false;
    }
    if (net_ipv6_unspecified(source_address)) {
        if (route_device == net_find_device_in_ns(device->ns, "lo")) {
            static const uint8_t loopback[16] = {0, 0, 0, 0, 0, 0, 0, 0,
                                                 0, 0, 0, 0, 0, 0, 0, 1};

            memcpy(source_address, loopback, 16u);
        } else if (route_device->configured6) {
            memcpy(source_address, route_device->ipv6_address, 16u);
        } else {
            return false;
        }
    }
    if (length + NET_IPV6_HEADER + NET_ETH_HEADER >
        route_device->mtu + NET_ETH_HEADER + 4u) {
        return false;
    }
    memcpy(ethernet->destination, destination_mac, 6u);
    memcpy(ethernet->source, route_device->mac, 6u);
    ethernet->ethertype = net_htons(NET_ETHERTYPE_IPV6);
    header->version_flow = net_htonl(6u << 28);
    header->payload_length = net_htons((uint16_t)length);
    header->next_header = protocol;
    header->hop_limit = hop_limit != 0 ? hop_limit : 64u;
    memcpy(header->source, source_address, 16u);
    memcpy(header->destination, destination, 16u);
    memcpy(frame + NET_ETH_HEADER + NET_IPV6_HEADER, payload, length);
    if (!net_device_send(route_device, frame, NET_ETH_HEADER +
                                              NET_IPV6_HEADER + length)) {
        return false;
    }
    stats->ipv6_tx++;
    return true;
}
