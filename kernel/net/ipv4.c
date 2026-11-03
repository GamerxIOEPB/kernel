#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/net.h>
#include <kernel/net_internal.h>
#include <kernel/string.h>

static struct net_device *net_local_device4(struct net_namespace *ns,
                                            uint32_t address)
{
    for (uint32_t i = 0; i < NET_MAX_DEVICES; i++) {
        struct net_device *device = net_device_at_in_ns(ns, i);

        if (device != NULL && device->configured4 &&
            device->ipv4_address == address) {
            return device;
        }
    }
    return NULL;
}

static bool net_ipv4_accept_destination(struct net_device *device,
                                        uint32_t destination,
                                        uint8_t protocol,
                                        const uint8_t *payload,
                                        size_t length)
{
    if (destination == NET_IPV4_BROADCAST ||
        destination == (device->ipv4_address | ~device->ipv4_netmask)) {
        return true;
    }
    if (device->configured4 && destination == device->ipv4_address) {
        return true;
    }
    if (device->configured4 &&
        (device->flags & NET_DEVICE_FLAG_LOOPBACK) != 0 &&
        (destination & NET_IPV4_LOOPBACK_MASK) == NET_IPV4_LOOPBACK_NET) {
        return true;
    }
    /*
     * A DHCP client must receive the server's unicast ACK before it has
     * installed its address. Accept UDP/68 packets while the interface is
     * still unconfigured; the DHCP parser validates the transaction.
     */
    if (protocol == NET_IPPROTO_UDP && length >= NET_UDP_HEADER) {
        const struct net_udp_header *udp =
            (const struct net_udp_header *)payload;

        if (net_ntohs(udp->destination_port) == 68u) {
            return true;
        }
    }
    return false;
}

void net_ipv4_input(struct net_device *device, const uint8_t *frame,
                    size_t length)
{
    const struct net_ipv4_header *header;
    uint32_t source;
    uint32_t destination;
    uint32_t total_length;
    uint8_t ihl;
    uint16_t flags_fragment;
    const uint8_t *payload;
    size_t payload_length;
    struct net_stats *stats = net_stats_internal();

    if (device == NULL || frame == NULL || length < NET_IPV4_MIN_HEADER) {
        stats->ipv4_bad++;
        stats->rx_malformed++;
        return;
    }
    header = (const struct net_ipv4_header *)frame;
    if ((header->version_ihl >> 4) != 4u) {
        stats->ipv4_bad++;
        return;
    }
    ihl = (uint8_t)((header->version_ihl & 0x0Fu) * 4u);
    if (ihl < NET_IPV4_MIN_HEADER || ihl > length) {
        stats->ipv4_bad++;
        return;
    }
    total_length = net_ntohs(header->total_length);
    if (total_length < ihl || total_length > length) {
        stats->ipv4_bad++;
        return;
    }
    if (net_checksum(frame, ihl, 0) != 0) {
        stats->ipv4_bad++;
        return;
    }
    flags_fragment = net_ntohs(header->flags_fragment);
    if ((flags_fragment & 0x3FFFu) != 0) {
        /* Fragmentation is rejected rather than reassembled in M11. */
        stats->ipv4_bad++;
        return;
    }
    if (header->ttl == 0) {
        stats->ipv4_bad++;
        return;
    }
    source = net_ntohl(header->source);
    destination = net_ntohl(header->destination);
    payload = frame + ihl;
    payload_length = total_length - ihl;
    if (!net_ipv4_accept_destination(device, destination, header->protocol,
                                     payload, payload_length)) {
        stats->rx_dropped++;
        return;
    }
    stats->ipv4_rx++;
    switch (header->protocol) {
    case NET_IPPROTO_ICMP:
        net_icmp_input4(device, source, destination, payload, payload_length);
        break;
    case NET_IPPROTO_UDP:
        net_udp_input4(device, source, destination, payload, payload_length);
        break;
    case NET_IPPROTO_TCP:
        net_tcp_input4(device, source, destination, payload, payload_length);
        break;
    default:
        stats->rx_dropped++;
        break;
    }
}

bool net_ipv4_send(struct net_device *device, uint32_t source,
                   uint32_t destination, uint8_t protocol, uint8_t ttl,
                   const void *payload, size_t length)
{
    uint8_t frame[NET_FRAME_MAX];
    struct net_eth_header *ethernet = (struct net_eth_header *)frame;
    struct net_ipv4_header *header =
        (struct net_ipv4_header *)(frame + NET_ETH_HEADER);
    struct net_device *route_device = device;
    struct net_device *local;
    uint32_t next_hop = destination;
    uint8_t destination_mac[6];
    uint16_t ip_length;
    uint16_t checksum;
    struct net_stats *stats = net_stats_internal();

    if (device == NULL || !device->used || payload == NULL ||
        length > NET_MTU - NET_IPV4_MIN_HEADER ||
        length > UINT16_MAX - NET_IPV4_MIN_HEADER) {
        return false;
    }
    ip_length = (uint16_t)(NET_IPV4_MIN_HEADER + length);
    local = net_local_device4(device->ns, destination);
    if (destination == NET_IPV4_BROADCAST) {
        route_device = device != NULL ? device
                                      : net_default_device_in_ns(device->ns);
        memset(destination_mac, 0xFF, sizeof(destination_mac));
    } else if (local != NULL) {
        route_device = net_find_device_in_ns(device->ns, "lo");
        next_hop = destination;
        if (route_device == NULL) {
            return false;
        }
        memcpy(destination_mac, route_device->mac, 6u);
    } else {
        if (route_device == NULL ||
            !net_route_lookup4_in_ns(device->ns, destination, &route_device,
                                       &next_hop)) {
            return false;
        }
        if (route_device == NULL ||
            !net_arp_resolve(route_device, next_hop, destination_mac, 1000u)) {
            return false;
        }
    }
    if (route_device == NULL || !route_device->used) {
        return false;
    }
    if (source == 0 && destination != NET_IPV4_BROADCAST) {
        if (route_device == net_find_device_in_ns(device->ns, "lo")) {
            source = destination;
        } else if (route_device->configured4) {
            source = route_device->ipv4_address;
        } else {
            return false;
        }
    }
    if (length + NET_IPV4_MIN_HEADER + NET_ETH_HEADER > route_device->mtu +
            NET_ETH_HEADER + 4u) {
        return false;
    }

    memcpy(ethernet->destination, destination_mac, 6u);
    memcpy(ethernet->source, route_device->mac, 6u);
    ethernet->ethertype = net_htons(NET_ETHERTYPE_IPV4);
    header->version_ihl = 0x45u;
    header->dscp_ecn = 0;
    header->total_length = net_htons(ip_length);
    header->identification = net_htons((uint16_t)net_random());
    header->flags_fragment =
        net_htons(destination == NET_IPV4_BROADCAST ? 0u : 0x4000u);
    header->ttl = ttl != 0 ? ttl : 64u;
    header->protocol = protocol;
    header->checksum = 0;
    header->source = net_htonl(source);
    header->destination = net_htonl(destination);
    memcpy(frame + NET_ETH_HEADER + NET_IPV4_MIN_HEADER, payload, length);
    checksum = net_checksum(header, NET_IPV4_MIN_HEADER, 0);
    header->checksum = net_htons(checksum);
    if (!net_device_send(route_device, frame, NET_ETH_HEADER + ip_length)) {
        return false;
    }
    stats->ipv4_tx++;
    return true;
}
