#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/cpu.h>
#include <kernel/io.h>
#include <kernel/log.h>
#include <kernel/net.h>
#include <kernel/net_internal.h>
#include <kernel/string.h>

#define DHCP_SERVER_PORT 67u
#define DHCP_CLIENT_PORT 68u
#define DHCP_MAGIC 0x63825363u
#define DHCP_DISCOVER 1u
#define DHCP_OFFER 2u
#define DHCP_REQUEST 3u
#define DHCP_ACK 5u
#define DHCP_NAK 6u

struct dhcp_message {
    uint8_t operation;
    uint8_t hardware_type;
    uint8_t hardware_length;
    uint8_t hops;
    uint32_t transaction;
    uint16_t seconds;
    uint16_t flags;
    uint32_t client_address;
    uint32_t your_address;
    uint32_t server_address;
    uint32_t gateway_address;
    uint8_t client_hardware[16];
    uint8_t server_name[64];
    uint8_t boot_file[128];
    uint32_t magic;
    uint8_t options[312];
} KERNEL_PACKED;

struct net_dhcp_state {
    bool active;
    uint32_t transaction;
    bool offered;
    bool acknowledged;
    bool denied;
    uint32_t offered_address;
    uint32_t server_identifier;
    uint32_t netmask;
    uint32_t gateway;
    uint32_t dns;
};

static struct net_dhcp_state dhcp;

static void dhcp_option(uint8_t *options, size_t *offset, uint8_t code,
                        const void *data, size_t length)
{
    options[*offset] = code;
    options[*offset + 1u] = (uint8_t)length;
    if (length != 0) {
        memcpy(&options[*offset + 2u], data, length);
    }
    *offset += length + 2u;
}

static bool dhcp_send(struct net_device *device, uint8_t type,
                      uint32_t requested, uint32_t server)
{
    uint8_t packet[576];
    struct dhcp_message *message = (struct dhcp_message *)packet;
    size_t offset = 0;
    uint8_t parameters[4] = {1, 3, 6, 15};
    uint8_t requested_bytes[4];
    uint8_t server_bytes[4];

    if (device == NULL || !device->used || device->mac[0] == 0) {
        return false;
    }
    memset(packet, 0, sizeof(packet));
    message->operation = 1;
    message->hardware_type = 1;
    message->hardware_length = 6;
    message->transaction = net_htonl(dhcp.transaction);
    message->flags = net_htons(0x8000u);
    memcpy(message->client_hardware, device->mac, 6u);
    message->magic = net_htonl(DHCP_MAGIC);
    dhcp_option(message->options, &offset, 53u, &type, 1u);
    dhcp_option(message->options, &offset, 55u, parameters,
                sizeof(parameters));
    if (type == DHCP_REQUEST) {
        requested_bytes[0] = (uint8_t)(requested >> 24);
        requested_bytes[1] = (uint8_t)(requested >> 16);
        requested_bytes[2] = (uint8_t)(requested >> 8);
        requested_bytes[3] = (uint8_t)requested;
        server_bytes[0] = (uint8_t)(server >> 24);
        server_bytes[1] = (uint8_t)(server >> 16);
        server_bytes[2] = (uint8_t)(server >> 8);
        server_bytes[3] = (uint8_t)server;
        dhcp_option(message->options, &offset, 50u, requested_bytes, 4u);
        dhcp_option(message->options, &offset, 54u, server_bytes, 4u);
    }
    message->options[offset++] = 255u;
    return net_udp_send4(device, 0, DHCP_CLIENT_PORT, NET_IPV4_BROADCAST,
                         DHCP_SERVER_PORT, packet,
                         offsetof(struct dhcp_message, options) + offset);
}

static uint32_t dhcp_read32(const uint8_t *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
           ((uint32_t)bytes[2] << 8) | (uint32_t)bytes[3];
}

void net_dhcp_input4(struct net_device *device, uint32_t source,
                     uint32_t destination, uint16_t source_port,
                     uint16_t destination_port, const uint8_t *payload,
                     size_t length)
{
    const struct dhcp_message *message;
    size_t offset;
    uint8_t type = 0;
    uint32_t netmask = 0;
    uint32_t gateway = 0;
    uint32_t dns = 0;
    uint32_t server_identifier = 0;

    (void)source;
    (void)destination;
    if (!dhcp.active || device == NULL || payload == NULL ||
        source_port != DHCP_SERVER_PORT ||
        destination_port != DHCP_CLIENT_PORT ||
        length < offsetof(struct dhcp_message, options) ||
        length > sizeof(struct dhcp_message)) {
        return;
    }
    message = (const struct dhcp_message *)payload;
    if (message->operation != 2u ||
        net_ntohl(message->transaction) != dhcp.transaction ||
        net_ntohl(message->magic) != DHCP_MAGIC) {
        return;
    }
    if (memcmp(message->client_hardware, device->mac, 6u) != 0) {
        return;
    }
    offset = offsetof(struct dhcp_message, options);
    while (offset < length) {
        uint8_t code = payload[offset++];
        uint8_t option_length;

        if (code == 0u) {
            continue;
        }
        if (code == 255u) {
            break;
        }
        if (offset >= length) {
            break;
        }
        option_length = payload[offset++];
        if ((size_t)option_length > length - offset) {
            break;
        }
        switch (code) {
        case 53u:
            if (option_length == 1u) {
                type = payload[offset];
            }
            break;
        case 1u:
            if (option_length == 4u) {
                netmask = dhcp_read32(payload + offset);
            }
            break;
        case 3u:
            if (option_length >= 4u) {
                gateway = dhcp_read32(payload + offset);
            }
            break;
        case 6u:
            if (option_length >= 4u) {
                dns = dhcp_read32(payload + offset);
            }
            break;
        case 54u:
            if (option_length == 4u) {
                server_identifier = dhcp_read32(payload + offset);
            }
            break;
        default:
            break;
        }
        offset += option_length;
    }
    if (type == DHCP_OFFER) {
        dhcp.offered = true;
        dhcp.offered_address = net_ntohl(message->your_address);
        dhcp.server_identifier = server_identifier;
        dhcp.netmask = netmask;
        dhcp.gateway = gateway;
        dhcp.dns = dns;
    } else if (type == DHCP_ACK) {
        dhcp.acknowledged = true;
        dhcp.offered_address = net_ntohl(message->your_address);
        if (netmask != 0) {
            dhcp.netmask = netmask;
        }
        if (gateway != 0) {
            dhcp.gateway = gateway;
        }
        if (dns != 0) {
            dhcp.dns = dns;
        }
    } else if (type == DHCP_NAK) {
        dhcp.denied = true;
    }
    net_stats_internal()->dhcp_rx++;
}

int net_dhcp_acquire(struct net_device *device, uint32_t timeout_ms)
{
    uint32_t deadline;
    uint32_t netmask;

    if (device == NULL || !device->used) {
        return -1;
    }
    memset(&dhcp, 0, sizeof(dhcp));
    dhcp.active = true;
    dhcp.transaction = net_random();
    if (!dhcp_send(device, DHCP_DISCOVER, 0, 0)) {
        dhcp.active = false;
        return -2;
    }
    net_stats_internal()->dhcp_tx++;
    deadline = net_now_ms() + timeout_ms;
    while (!dhcp.offered && !dhcp.denied &&
           (int32_t)(net_now_ms() - deadline) < 0) {
        net_poll();
        cpu_relax();
    }
    if (dhcp.denied || !dhcp.offered) {
        dhcp.active = false;
        return -3;
    }
    if (!dhcp_send(device, DHCP_REQUEST, dhcp.offered_address,
                   dhcp.server_identifier)) {
        dhcp.active = false;
        return -4;
    }
    net_stats_internal()->dhcp_tx++;
    deadline = net_now_ms() + timeout_ms;
    while (!dhcp.acknowledged && !dhcp.denied &&
           (int32_t)(net_now_ms() - deadline) < 0) {
        net_poll();
        cpu_relax();
    }
    if (dhcp.denied || !dhcp.acknowledged) {
        dhcp.active = false;
        return -5;
    }
    netmask = dhcp.netmask != 0 ? dhcp.netmask : net_ipv4(255, 255, 255, 0);
    if (net_iface_configure4(device, dhcp.offered_address, netmask,
                             dhcp.gateway) != 0) {
        dhcp.active = false;
        return -6;
    }
    if (dhcp.dns != 0) {
        (void)net_iface_set_dns4(device, dhcp.dns, 53u);
    }
    dhcp.active = false;
    pr_info("dhcp: %s address=%u.%u.%u.%u mask=%u.%u.%u.%u gateway=%u.%u.%u.%u dns=%u.%u.%u.%u",
            device->name,
            (unsigned int)(device->ipv4_address >> 24),
            (unsigned int)((device->ipv4_address >> 16) & 0xFFu),
            (unsigned int)((device->ipv4_address >> 8) & 0xFFu),
            (unsigned int)(device->ipv4_address & 0xFFu),
            (unsigned int)(device->ipv4_netmask >> 24),
            (unsigned int)((device->ipv4_netmask >> 16) & 0xFFu),
            (unsigned int)((device->ipv4_netmask >> 8) & 0xFFu),
            (unsigned int)(device->ipv4_netmask & 0xFFu),
            (unsigned int)(device->ipv4_gateway >> 24),
            (unsigned int)((device->ipv4_gateway >> 16) & 0xFFu),
            (unsigned int)((device->ipv4_gateway >> 8) & 0xFFu),
            (unsigned int)(device->ipv4_gateway & 0xFFu),
            (unsigned int)(device->ipv4_dns >> 24),
            (unsigned int)((device->ipv4_dns >> 16) & 0xFFu),
            (unsigned int)((device->ipv4_dns >> 8) & 0xFFu),
            (unsigned int)(device->ipv4_dns & 0xFFu));
    return 0;
}
