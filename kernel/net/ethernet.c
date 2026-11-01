#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/cpu.h>
#include <kernel/io.h>
#include <kernel/net.h>
#include <kernel/net_internal.h>
#include <kernel/string.h>

struct net_arp_entry {
    bool used;
    uint32_t address;
    uint8_t mac[6];
    struct net_device *device;
    uint32_t age;
};

static struct net_arp_entry arp_cache[NET_ARP_CACHE_SIZE];
static uint32_t arp_clock;
static bool arp_resolving;

static bool net_mac_is_broadcast(const uint8_t mac[6])
{
    for (uint32_t i = 0; i < 6u; i++) {
        if (mac[i] != 0xFFu) {
            return false;
        }
    }
    return true;
}

static bool net_mac_is_multicast(const uint8_t mac[6])
{
    return (mac[0] & 1u) != 0;
}

static void net_arp_cache_add(struct net_device *device, uint32_t address,
                              const uint8_t mac[6])
{
    struct net_arp_entry *entry = NULL;
    struct net_arp_entry *oldest = &arp_cache[0];

    if (device == NULL || mac == NULL || address == 0) {
        return;
    }
    for (uint32_t i = 0; i < NET_ARP_CACHE_SIZE; i++) {
        if (arp_cache[i].used && arp_cache[i].address == address &&
            arp_cache[i].device == device) {
            entry = &arp_cache[i];
            break;
        }
        if (!arp_cache[i].used && entry == NULL) {
            entry = &arp_cache[i];
        }
        if (arp_cache[i].used && arp_cache[i].age < oldest->age) {
            oldest = &arp_cache[i];
        }
    }
    if (entry == NULL) {
        entry = oldest;
    }
    memset(entry, 0, sizeof(*entry));
    entry->used = true;
    entry->address = address;
    entry->device = device;
    memcpy(entry->mac, mac, 6u);
    entry->age = ++arp_clock;
}

uint32_t net_arp_cache_count(void)
{
    uint32_t count = 0;

    for (uint32_t i = 0; i < NET_ARP_CACHE_SIZE; i++) {
        if (arp_cache[i].used) {
            count++;
        }
    }
    return count;
}

bool net_arp_cache_lookup(uint32_t address, uint8_t mac[6],
                          struct net_device **device)
{
    for (uint32_t i = 0; i < NET_ARP_CACHE_SIZE; i++) {
        if (arp_cache[i].used && arp_cache[i].address == address) {
            if (mac != NULL) {
                memcpy(mac, arp_cache[i].mac, 6u);
            }
            if (device != NULL) {
                *device = arp_cache[i].device;
            }
            return true;
        }
    }
    return false;
}

void net_arp_cache_flush(void)
{
    memset(arp_cache, 0, sizeof(arp_cache));
    arp_clock = 0;
}

static bool net_arp_send(struct net_device *device, uint16_t operation,
                         const uint8_t destination[6], uint32_t sender_ip,
                         const uint8_t target_mac[6], uint32_t target_ip)
{
    uint8_t frame[NET_ETH_HEADER + NET_ARP_HEADER];
    struct net_eth_header *ethernet = (struct net_eth_header *)frame;
    struct net_arp_header *arp =
        (struct net_arp_header *)(frame + NET_ETH_HEADER);

    if (device == NULL || destination == NULL || target_mac == NULL) {
        return false;
    }
    memcpy(ethernet->destination, destination, 6u);
    memcpy(ethernet->source, device->mac, 6u);
    ethernet->ethertype = net_htons(NET_ETHERTYPE_ARP);
    arp->hardware_type = net_htons(1);
    arp->protocol_type = net_htons(NET_ETHERTYPE_IPV4);
    arp->hardware_length = 6u;
    arp->protocol_length = 4u;
    arp->operation = net_htons(operation);
    memcpy(arp->sender_hardware, device->mac, 6u);
    arp->sender_protocol = net_htonl(sender_ip);
    memcpy(arp->target_hardware, target_mac, 6u);
    arp->target_protocol = net_htonl(target_ip);
    return net_device_send(device, frame, sizeof(frame));
}

void net_arp_input(struct net_device *device, const uint8_t *frame,
                   size_t length)
{
    const struct net_arp_header *arp;
    uint16_t operation;
    uint32_t sender_ip;
    uint32_t target_ip;
    struct net_stats *stats = net_stats_internal();

    if (device == NULL || frame == NULL || length < NET_ARP_HEADER) {
        stats->arp_drops++;
        return;
    }
    arp = (const struct net_arp_header *)frame;
    if (net_ntohs(arp->hardware_type) != 1u ||
        net_ntohs(arp->protocol_type) != NET_ETHERTYPE_IPV4 ||
        arp->hardware_length != 6u || arp->protocol_length != 4u) {
        stats->arp_drops++;
        return;
    }
    operation = net_ntohs(arp->operation);
    sender_ip = net_ntohl(arp->sender_protocol);
    target_ip = net_ntohl(arp->target_protocol);
    if (operation != 1u && operation != 2u) {
        stats->arp_drops++;
        return;
    }
    if (sender_ip == 0 || net_mac_is_multicast(arp->sender_hardware)) {
        stats->arp_drops++;
        return;
    }
    net_arp_cache_add(device, sender_ip, arp->sender_hardware);
    if (operation == 1u) {
        stats->arp_requests++;
        if (net_iface_is_local4(device, target_ip)) {
            (void)net_arp_send(device, 2u, arp->sender_hardware, target_ip,
                               arp->sender_hardware, sender_ip);
            stats->arp_replies++;
        }
    } else {
        stats->arp_replies++;
    }
}

bool net_arp_resolve(struct net_device *device, uint32_t address,
                     uint8_t mac[6], uint32_t timeout_ms)
{
    uint8_t request[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    uint8_t cached[6];
    struct net_device *cached_device = NULL;
    uint32_t deadline = net_now_ms() + timeout_ms;

    if (device == NULL || mac == NULL) {
        return false;
    }
    if (address == NET_IPV4_BROADCAST) {
        memcpy(mac, request, 6u);
        return true;
    }
    if ((device->flags & NET_DEVICE_FLAG_LOOPBACK) != 0) {
        memcpy(mac, device->mac, 6u);
        return true;
    }
    if (net_arp_cache_lookup(address, cached, &cached_device) &&
        cached_device == device) {
        memcpy(mac, cached, 6u);
        return true;
    }
    /*
     * Resolution polls the devices, and receive processing can transmit a
     * response (for example a TCP reset) that needs the same unresolved
     * neighbour. Re-entering the resolution loop would recurse until the
     * stack overflows, so nested callers fail immediately and let the
     * outermost resolver finish.
     */
    if (arp_resolving) {
        return false;
    }
    if (!net_arp_send(device, 1u, request, device->ipv4_address, (uint8_t[6]){0},
                      address)) {
        return false;
    }
    arp_resolving = true;
    while ((int32_t)(net_now_ms() - deadline) < 0) {
        net_poll();
        if (net_arp_cache_lookup(address, cached, &cached_device) &&
            cached_device == device) {
            arp_resolving = false;
            memcpy(mac, cached, 6u);
            return true;
        }
        cpu_relax();
    }
    arp_resolving = false;
    return false;
}

void net_arp_announce(struct net_device *device, uint32_t address)
{
    uint8_t broadcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

    if (device == NULL) {
        return;
    }
    (void)net_arp_send(device, 1u, broadcast, address, device->mac, address);
}

void net_input(struct net_device *device, const void *frame, size_t length)
{
    const uint8_t *bytes = frame;
    const struct net_eth_header *ethernet;
    uint16_t ethertype;
    size_t payload_offset = NET_ETH_HEADER;
    struct net_stats *stats = net_stats_internal();

    if (device == NULL || !device->used || frame == NULL ||
        length < NET_ETH_HEADER || length > NET_FRAME_MAX) {
        stats->rx_malformed++;
        if (device != NULL) {
            device->rx_dropped++;
        }
        return;
    }
    ethernet = (const struct net_eth_header *)bytes;
    if (!net_mac_is_broadcast(ethernet->destination) &&
        !net_mac_is_multicast(ethernet->destination) &&
        memcmp(ethernet->destination, device->mac, 6u) != 0) {
        stats->rx_dropped++;
        device->rx_dropped++;
        return;
    }
    ethertype = net_ntohs(ethernet->ethertype);
    if (ethertype == NET_ETHERTYPE_VLAN) {
        if (length < NET_ETH_HEADER + 4u) {
            stats->rx_malformed++;
            device->rx_dropped++;
            return;
        }
        ethertype = (uint16_t)((uint16_t)bytes[16] << 8) | bytes[17];
        payload_offset += 4u;
    }
    device->rx_packets++;
    device->rx_bytes += length;
    stats->rx_packets++;
    stats->rx_bytes += length;

    switch (ethertype) {
    case NET_ETHERTYPE_ARP:
        net_arp_input(device, bytes + payload_offset, length - payload_offset);
        break;
    case NET_ETHERTYPE_IPV4:
        net_ipv4_input(device, bytes + payload_offset,
                       length - payload_offset);
        break;
    case NET_ETHERTYPE_IPV6:
        net_ipv6_input(device, bytes + payload_offset,
                       length - payload_offset);
        break;
    default:
        stats->rx_dropped++;
        break;
    }
}
