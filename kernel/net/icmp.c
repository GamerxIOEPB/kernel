#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/io.h>
#include <kernel/net.h>
#include <kernel/net_internal.h>
#include <kernel/string.h>

static volatile bool ping4_waiting;
static volatile bool ping4_received;
static volatile uint32_t ping4_source;
static volatile uint16_t ping4_identifier;
static volatile uint16_t ping4_sequence;

static volatile bool ping6_waiting;
static volatile bool ping6_received;
static volatile uint8_t ping6_source[16];
static volatile uint16_t ping6_identifier;
static volatile uint16_t ping6_sequence;

static uint32_t net_tsc_microseconds(void)
{
    uint64_t frequency = boot_tsc_frequency();

    if (frequency == 0) {
        frequency = 1000000000ull;
    }
    return (uint32_t)((cpu_read_tsc() * 1000000ull) / frequency);
}

static uint16_t net_icmp_checksum4(const uint8_t *payload, size_t length)
{
    return net_checksum(payload, length, 0);
}

static uint16_t net_icmp_checksum6(const uint8_t source[16],
                                   const uint8_t destination[16],
                                   const uint8_t *payload, size_t length)
{
    uint32_t sum = net_checksum_pseudo6(source, destination,
                                        NET_IPPROTO_ICMPV6,
                                        (uint32_t)length, 0);

    return net_checksum_finish(net_checksum_add(sum, payload, length));
}

void net_icmp_input4(struct net_device *device, uint32_t source,
                     uint32_t destination, const uint8_t *payload,
                     size_t length)
{
    const struct net_icmp_header *header;
    uint8_t reply[NET_MTU];
    struct net_stats *stats = net_stats_internal();

    if (device == NULL || payload == NULL || length < NET_ICMP_HEADER) {
        stats->icmp_rx++;
        stats->rx_malformed++;
        return;
    }
    if (net_icmp_checksum4(payload, length) != 0) {
        stats->rx_malformed++;
        return;
    }
    header = (const struct net_icmp_header *)payload;
    stats->icmp_rx++;
    if (header->type == NET_ICMP_ECHO_REQUEST && header->code == 0) {
        memcpy(reply, payload, length);
        reply[0] = NET_ICMP_ECHO_REPLY;
        reply[1] = 0;
        ((struct net_icmp_header *)reply)->checksum = 0;
        ((struct net_icmp_header *)reply)->checksum =
            net_htons(net_icmp_checksum4(reply, length));
        if (net_ipv4_send(device, destination, source, NET_IPPROTO_ICMP, 64,
                          reply, length)) {
            stats->icmp_tx++;
        }
        return;
    }
    if (header->type == NET_ICMP_ECHO_REPLY && header->code == 0 &&
        ping4_waiting && source == ping4_source) {
        uint32_t rest = net_ntohl(header->rest);

        if ((uint16_t)(rest >> 16) == ping4_identifier &&
            (uint16_t)(rest & 0xFFFFu) == ping4_sequence) {
            ping4_received = true;
        }
    }
}

void net_icmp_input6(struct net_device *device, const uint8_t source[16],
                     const uint8_t destination[16], const uint8_t *payload,
                     size_t length)
{
    const struct net_icmp_header *header;
    uint8_t reply[NET_MTU];
    struct net_stats *stats = net_stats_internal();

    if (device == NULL || payload == NULL || length < NET_ICMP_HEADER) {
        stats->icmpv6_rx++;
        stats->rx_malformed++;
        return;
    }
    if (net_icmp_checksum6(source, destination, payload, length) != 0) {
        stats->rx_malformed++;
        return;
    }
    header = (const struct net_icmp_header *)payload;
    stats->icmpv6_rx++;
    if (header->type == NET_ICMPV6_ECHO_REQUEST && header->code == 0) {
        memcpy(reply, payload, length);
        reply[0] = NET_ICMPV6_ECHO_REPLY;
        reply[1] = 0;
        ((struct net_icmp_header *)reply)->checksum = 0;
        ((struct net_icmp_header *)reply)->checksum =
            net_htons(net_icmp_checksum6(destination, source, reply, length));
        if (net_ipv6_send(device, destination, source, NET_IPPROTO_ICMPV6, 64,
                          reply, length)) {
            stats->icmpv6_tx++;
        }
        return;
    }
    if (header->type == NET_ICMPV6_ECHO_REPLY && header->code == 0 &&
        ping6_waiting &&
        memcmp((const void *)ping6_source, source, 16u) == 0) {
        uint32_t rest = net_ntohl(header->rest);

        if ((uint16_t)(rest >> 16) == ping6_identifier &&
            (uint16_t)(rest & 0xFFFFu) == ping6_sequence) {
            ping6_received = true;
            return;
        }
    }
    if (header->type == NET_ICMPV6_NEIGHBOR_SOLICIT ||
        header->type == NET_ICMPV6_NEIGHBOR_ADVERTISEMENT) {
        net_icmpv6_nd_input(device, source, destination, payload, length);
    }
}

void net_icmpv6_nd_input(struct net_device *device, const uint8_t source[16],
                         const uint8_t destination[16],
                         const uint8_t *payload, size_t length)
{
    (void)device;
    (void)source;
    (void)destination;
    (void)payload;
    (void)length;
    /*
     * Neighbor discovery messages are accepted and validated as ICMPv6, but
     * the M11 data path only uses IPv6 over loopback. Off-link IPv6 routing is
     * deliberately not advertised as supported.
     */
}

int net_ping4(uint32_t destination, uint16_t identifier, uint16_t sequence,
              uint32_t timeout_ms, uint32_t *rtt_microseconds)
{
    uint8_t request[32];
    struct net_icmp_header *header = (struct net_icmp_header *)request;
    struct net_device *device = net_default_device();
    uint32_t deadline;
    uint32_t started;
    bool sent;

    if (device == NULL) {
        return -1;
    }
    memset(request, 0, sizeof(request));
    header->type = NET_ICMP_ECHO_REQUEST;
    header->code = 0;
    header->rest = net_htonl(((uint32_t)identifier << 16) | sequence);
    for (uint32_t i = NET_ICMP_HEADER; i < sizeof(request); i++) {
        request[i] = (uint8_t)(0x40u + i);
    }
    header->checksum = net_htons(net_icmp_checksum4(request, sizeof(request)));

    ping4_source = destination;
    ping4_identifier = identifier;
    ping4_sequence = sequence;
    ping4_received = false;
    ping4_waiting = true;
    started = net_tsc_microseconds();
    sent = net_ipv4_send(device, 0, destination, NET_IPPROTO_ICMP, 64, request,
                         sizeof(request));
    if (!sent) {
        ping4_waiting = false;
        return -1;
    }
    deadline = net_now_ms() + timeout_ms;
    while ((int32_t)(net_now_ms() - deadline) < 0) {
        net_poll();
        if (ping4_received) {
            if (rtt_microseconds != NULL) {
                *rtt_microseconds = net_tsc_microseconds() - started;
            }
            ping4_waiting = false;
            return 0;
        }
        cpu_relax();
    }
    ping4_waiting = false;
    return -1;
}

int net_ping6(const uint8_t destination[16], uint16_t identifier,
              uint16_t sequence, uint32_t timeout_ms,
              uint32_t *rtt_microseconds)
{
    static const uint8_t loopback[16] = {0, 0, 0, 0, 0, 0, 0, 0,
                                         0, 0, 0, 0, 0, 0, 0, 1};
    uint8_t request[32];
    struct net_icmp_header *header = (struct net_icmp_header *)request;
    struct net_device *device = net_find_device("lo");
    uint32_t deadline;
    uint32_t started;
    bool sent;

    if (device == NULL || destination == NULL) {
        return -1;
    }
    memset(request, 0, sizeof(request));
    header->type = NET_ICMPV6_ECHO_REQUEST;
    header->code = 0;
    header->rest = net_htonl(((uint32_t)identifier << 16) | sequence);
    for (uint32_t i = NET_ICMP_HEADER; i < sizeof(request); i++) {
        request[i] = (uint8_t)(0x60u + i);
    }
    header->checksum =
        net_htons(net_icmp_checksum6(loopback, destination, request,
                                     sizeof(request)));

    memcpy((void *)ping6_source, destination, 16u);
    ping6_identifier = identifier;
    ping6_sequence = sequence;
    ping6_received = false;
    ping6_waiting = true;
    started = net_tsc_microseconds();
    sent = net_ipv6_send(device, loopback, destination, NET_IPPROTO_ICMPV6, 64,
                         request, sizeof(request));
    if (!sent) {
        ping6_waiting = false;
        return -1;
    }
    deadline = net_now_ms() + timeout_ms;
    while ((int32_t)(net_now_ms() - deadline) < 0) {
        net_poll();
        if (ping6_received) {
            if (rtt_microseconds != NULL) {
                *rtt_microseconds = net_tsc_microseconds() - started;
            }
            ping6_waiting = false;
            return 0;
        }
        cpu_relax();
    }
    ping6_waiting = false;
    return -1;
}
