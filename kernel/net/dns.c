#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/cpu.h>
#include <kernel/io.h>
#include <kernel/net.h>
#include <kernel/net_internal.h>
#include <kernel/string.h>

#define DNS_TYPE_A 1u
#define DNS_TYPE_CNAME 5u
#define DNS_TYPE_AAAA 28u
#define DNS_CLASS_IN 1u

struct net_dns_pending {
    bool active;
    uint16_t identifier;
    uint8_t family;
    uint32_t server;
    uint16_t port;
    bool complete;
    uint8_t address4[4];
    uint8_t address6[16];
};

static struct net_dns_pending dns;

static bool dns_encode_name(uint8_t *buffer, size_t capacity, size_t *offset,
                            const char *name)
{
    size_t position = 0;

    if (name == NULL || name[0] == '\0') {
        return false;
    }
    while (name[position] != '\0') {
        size_t label = 0;

        while (name[position + label] != '\0' &&
               name[position + label] != '.') {
            label++;
        }
        if (label == 0 || label > 63u || *offset + label + 1u >= capacity) {
            return false;
        }
        buffer[(*offset)++] = (uint8_t)label;
        memcpy(buffer + *offset, name + position, label);
        *offset += label;
        position += label;
        if (name[position] == '.') {
            position++;
            if (name[position] == '\0') {
                break;
            }
        }
    }
    if (*offset >= capacity) {
        return false;
    }
    buffer[(*offset)++] = 0;
    return true;
}

static bool dns_skip_name(const uint8_t *packet, size_t length, size_t *offset)
{
    size_t position = *offset;
    uint32_t guard = 0;

    while (position < length && guard++ < 128u) {
        uint8_t label = packet[position];

        if (label == 0u) {
            *offset = position + 1u;
            return true;
        }
        if ((label & 0xC0u) == 0xC0u) {
            if (position + 1u >= length) {
                return false;
            }
            *offset = position + 2u;
            return true;
        }
        if ((label & 0xC0u) != 0u || position + 1u + label > length) {
            return false;
        }
        position += 1u + label;
    }
    return false;
}

void net_dns_input4(struct net_device *device, uint32_t source,
                    uint32_t destination, uint16_t source_port,
                    uint16_t destination_port, const uint8_t *payload,
                    size_t length)
{
    const uint8_t *packet = payload;
    uint16_t identifier;
    uint16_t flags;
    uint16_t questions;
    uint16_t answers;
    size_t offset;
    uint32_t index;
    struct net_stats *stats = net_stats_internal();

    (void)device;
    (void)destination;
    (void)destination_port;
    if (!dns.active || packet == NULL || length < 12u ||
        source != dns.server || source_port != dns.port) {
        return;
    }
    identifier = (uint16_t)(((uint16_t)packet[0] << 8) | packet[1]);
    if (identifier != dns.identifier) {
        return;
    }
    flags = (uint16_t)(((uint16_t)packet[2] << 8) | packet[3]);
    if ((flags & 0x8000u) == 0 || (flags & 0x000Fu) != 0) {
        return;
    }
    questions = (uint16_t)(((uint16_t)packet[4] << 8) | packet[5]);
    answers = (uint16_t)(((uint16_t)packet[6] << 8) | packet[7]);
    stats->dns_rx++;
    offset = 12u;
    for (index = 0; index < questions; index++) {
        if (!dns_skip_name(packet, length, &offset) || offset + 4u > length) {
            return;
        }
        offset += 4u;
    }
    for (index = 0; index < answers; index++) {
        uint16_t type;
        uint16_t class_code;
        uint16_t data_length;

        if (!dns_skip_name(packet, length, &offset) || offset + 10u > length) {
            return;
        }
        type = (uint16_t)(((uint16_t)packet[offset] << 8) |
                          packet[offset + 1u]);
        class_code = (uint16_t)(((uint16_t)packet[offset + 2u] << 8) |
                                packet[offset + 3u]);
        data_length = (uint16_t)(((uint16_t)packet[offset + 8u] << 8) |
                                 packet[offset + 9u]);
        offset += 10u;
        if (data_length > length - offset) {
            return;
        }
        if (class_code == DNS_CLASS_IN && type == DNS_TYPE_A &&
            data_length == 4u && dns.family == 4u) {
            memcpy(dns.address4, packet + offset, 4u);
            dns.complete = true;
            return;
        }
        if (class_code == DNS_CLASS_IN && type == DNS_TYPE_AAAA &&
            data_length == 16u && dns.family == 6u) {
            memcpy(dns.address6, packet + offset, 16u);
            dns.complete = true;
            return;
        }
        offset += data_length;
    }
}

static int dns_query(uint8_t family, const char *name, uint32_t server,
                     uint16_t port, uint32_t timeout_ms)
{
    uint8_t query[512];
    struct net_device *device = net_default_device();
    uint16_t source_port;
    size_t offset = 12u;
    uint16_t type = family == 6u ? DNS_TYPE_AAAA : DNS_TYPE_A;
    uint32_t deadline;

    if (device == NULL || !device->configured4 || name == NULL) {
        return -1;
    }
    if (server == 0) {
        server = device->ipv4_dns;
    }
    if (server == 0) {
        return -2;
    }
    if (port == 0) {
        port = device->ipv4_dns_port != 0 ? device->ipv4_dns_port : 53u;
    }
    memset(query, 0, sizeof(query));
    memset(&dns, 0, sizeof(dns));
    dns.identifier = (uint16_t)net_random();
    dns.family = family;
    dns.server = server;
    dns.port = port;
    query[0] = (uint8_t)(dns.identifier >> 8);
    query[1] = (uint8_t)dns.identifier;
    query[2] = 0x01u;
    query[3] = 0x00u;
    query[4] = 0x00u;
    query[5] = 0x01u;
    if (!dns_encode_name(query, sizeof(query), &offset, name) ||
        offset + 4u > sizeof(query)) {
        return -3;
    }
    query[offset++] = (uint8_t)(type >> 8);
    query[offset++] = (uint8_t)type;
    query[offset++] = 0x00u;
    query[offset++] = (uint8_t)DNS_CLASS_IN;
    source_port = (uint16_t)(40000u + (net_random() % 10000u));
    dns.active = true;
    if (!net_udp_send4(device, device->ipv4_address, source_port, server,
                       port, query, offset)) {
        dns.active = false;
        return -4;
    }
    net_stats_internal()->dns_tx++;
    deadline = net_now_ms() + timeout_ms;
    while (!dns.complete && (int32_t)(net_now_ms() - deadline) < 0) {
        net_poll();
        cpu_relax();
    }
    dns.active = false;
    return dns.complete ? 0 : -5;
}

int net_dns_resolve4(const char *name, uint32_t server, uint16_t port,
                     uint32_t *address, uint32_t timeout_ms)
{
    int result;

    if (address == NULL) {
        return -1;
    }
    result = dns_query(4u, name, server, port, timeout_ms);
    if (result != 0) {
        return result;
    }
    *address = ((uint32_t)dns.address4[0] << 24) |
               ((uint32_t)dns.address4[1] << 16) |
               ((uint32_t)dns.address4[2] << 8) | (uint32_t)dns.address4[3];
    return 0;
}

int net_dns_resolve6(const char *name, uint32_t server, uint16_t port,
                     uint8_t address[16], uint32_t timeout_ms)
{
    int result;

    if (address == NULL) {
        return -1;
    }
    result = dns_query(6u, name, server, port, timeout_ms);
    if (result != 0) {
        return result;
    }
    memcpy(address, dns.address6, 16u);
    return 0;
}
