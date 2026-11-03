#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/e1000.h>
#include <kernel/log.h>
#include <kernel/net.h>
#include <kernel/net_internal.h>
#include <kernel/net_socket.h>
#include <kernel/pci.h>
#include <kernel/printf.h>
#include <kernel/string.h>
#include <kernel/virtio_net.h>

struct virtio_net_context {
    uint32_t index;
    struct net_device *device;
    uint8_t buffer[NET_FRAME_MAX];
};

static struct net_device devices[NET_MAX_DEVICES];
static struct net_route routes[NET_MAX_ROUTES];
static struct net_stats statistics;
static struct virtio_net_context virtio_context[2];
static uint32_t random_state = 0x9E3779B9u;
static bool initialized;

struct net_stats *net_stats_internal(void)
{
    return &statistics;
}

void net_stats_reset(void)
{
    memset(&statistics, 0, sizeof(statistics));
}

static bool net_name_used_in_ns(struct net_namespace *ns, const char *name)
{
    for (uint32_t i = 0; i < NET_MAX_DEVICES; i++) {
        if (devices[i].used && devices[i].ns == ns &&
            strcmp(devices[i].name, name) == 0) {
            return true;
        }
    }
    return false;
}

static void net_make_name_in_ns(struct net_namespace *ns, char *name,
                                size_t size)
{
    for (uint32_t index = 0; index < NET_MAX_DEVICES; index++) {
        char candidate[NET_NAME_MAX];

        ksnprintf(candidate, sizeof(candidate), "eth%u",
                  (unsigned int)index);
        if (!net_name_used_in_ns(ns, candidate)) {
            strlcpy(name, candidate, size);
            return;
        }
    }
    strlcpy(name, "eth", size);
}

struct net_device *net_register_device_in_ns(struct net_namespace *ns,
                                             const char *name,
                                             const char *driver,
                                             const uint8_t mac[6],
                                             uint32_t mtu, uint32_t flags,
                                             void *context,
                                             net_send_frame_t send,
                                             net_poll_device_t poll)
{
    struct net_device *device = NULL;

    if (ns == NULL) {
        ns = ns_current_net();
    }
    for (uint32_t i = 0; i < NET_MAX_DEVICES; i++) {
        if (!devices[i].used) {
            device = &devices[i];
            break;
        }
    }
    if (device == NULL || ns == NULL || mac == NULL || send == NULL) {
        return NULL;
    }
    memset(device, 0, sizeof(*device));
    device->used = true;
    device->ns = ns;
    if (name != NULL && name[0] != '\0') {
        strlcpy(device->name, name, sizeof(device->name));
    } else {
        net_make_name_in_ns(ns, device->name, sizeof(device->name));
    }
    strlcpy(device->driver, driver != NULL ? driver : "unknown",
            sizeof(device->driver));
    memcpy(device->mac, mac, sizeof(device->mac));
    device->mtu = mtu != 0 ? mtu : NET_MTU;
    device->flags = flags | NET_DEVICE_FLAG_UP;
    device->context = context;
    device->send = send;
    device->poll = poll;
    if (ns->default_device == NULL &&
        (flags & NET_DEVICE_FLAG_LOOPBACK) == 0) {
        ns->default_device = device;
    }
    return device;
}

struct net_device *net_register_device(const char *name, const char *driver,
                                       const uint8_t mac[6], uint32_t mtu,
                                       uint32_t flags, void *context,
                                       net_send_frame_t send,
                                       net_poll_device_t poll)
{
    return net_register_device_in_ns(ns_current_net(), name, driver, mac, mtu,
                                     flags, context, send, poll);
}

void net_unregister_device(struct net_device *device)
{
    struct net_namespace *ns;

    if (device == NULL || device < &devices[0] ||
        device >= &devices[NET_MAX_DEVICES]) {
        return;
    }
    if (!device->used) {
        return;
    }
    ns = device->ns;
    net_route_flush(device);
    if (ns != NULL && ns->default_device == device) {
        ns->default_device = NULL;
        for (uint32_t i = 0; i < NET_MAX_DEVICES; i++) {
            if (devices[i].used && devices[i].ns == ns &&
                (devices[i].flags & NET_DEVICE_FLAG_LOOPBACK) == 0) {
                ns->default_device = &devices[i];
                break;
            }
        }
    }
    memset(device, 0, sizeof(*device));
}

uint32_t net_device_count_in_ns(struct net_namespace *ns)
{
    uint32_t count = 0;

    if (ns == NULL) {
        ns = ns_current_net();
    }
    for (uint32_t i = 0; i < NET_MAX_DEVICES; i++) {
        if (devices[i].used && devices[i].ns == ns) {
            count++;
        }
    }
    return count;
}

uint32_t net_device_count(void)
{
    return net_device_count_in_ns(ns_current_net());
}

struct net_device *net_device_at_in_ns(struct net_namespace *ns,
                                       uint32_t index)
{
    uint32_t seen = 0;

    if (ns == NULL) {
        ns = ns_current_net();
    }
    for (uint32_t i = 0; i < NET_MAX_DEVICES; i++) {
        if (!devices[i].used || devices[i].ns != ns) {
            continue;
        }
        if (seen == index) {
            return &devices[i];
        }
        seen++;
    }
    return NULL;
}

struct net_device *net_device_at(uint32_t index)
{
    return net_device_at_in_ns(ns_current_net(), index);
}

struct net_device *net_find_device_in_ns(struct net_namespace *ns,
                                         const char *name)
{
    if (ns == NULL) {
        ns = ns_current_net();
    }
    if (name == NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < NET_MAX_DEVICES; i++) {
        if (devices[i].used && devices[i].ns == ns &&
            strcmp(devices[i].name, name) == 0) {
            return &devices[i];
        }
    }
    return NULL;
}

struct net_device *net_find_device(const char *name)
{
    return net_find_device_in_ns(ns_current_net(), name);
}

struct net_device *net_default_device_in_ns(struct net_namespace *ns)
{
    if (ns == NULL) {
        ns = ns_current_net();
    }
    if (ns == NULL) {
        return NULL;
    }
    if (ns->default_device != NULL && ns->default_device->used &&
        ns->default_device->ns == ns) {
        return ns->default_device;
    }
    for (uint32_t i = 0; i < NET_MAX_DEVICES; i++) {
        if (devices[i].used && devices[i].ns == ns &&
            (devices[i].flags & NET_DEVICE_FLAG_LOOPBACK) == 0) {
            ns->default_device = &devices[i];
            return ns->default_device;
        }
    }
    for (uint32_t i = 0; i < NET_MAX_DEVICES; i++) {
        if (devices[i].used && devices[i].ns == ns) {
            ns->default_device = &devices[i];
            return ns->default_device;
        }
    }
    return NULL;
}

struct net_device *net_default_device(void)
{
    return net_default_device_in_ns(ns_current_net());
}

void net_set_default_device(struct net_device *device)
{
    if (device != NULL && device->used && device->ns != NULL) {
        device->ns->default_device = device;
    }
}

bool net_device_is_up(const struct net_device *device)
{
    return device != NULL && device->used &&
           (device->flags & NET_DEVICE_FLAG_UP) != 0;
}

bool net_device_send(struct net_device *device, const void *frame,
                     size_t length)
{
    bool result;

    if (!net_device_is_up(device) || frame == NULL || length == 0 ||
        length > device->mtu + NET_ETH_HEADER + 4u || device->send == NULL) {
        if (device != NULL) {
            device->tx_errors++;
            statistics.rx_dropped++;
        }
        return false;
    }
    result = device->send(device->context, frame, length);
    if (result) {
        device->tx_packets++;
        device->tx_bytes += length;
        statistics.tx_packets++;
        statistics.tx_bytes += length;
    } else {
        device->tx_errors++;
    }
    return result;
}

void net_poll(void)
{
    for (uint32_t i = 0; i < NET_MAX_DEVICES; i++) {
        struct net_device *device = &devices[i];

        if (device->used && device->poll != NULL) {
            device->poll(device->context);
        }
    }
}

static void net_route_flush_family(struct net_device *device, uint8_t family)
{
    for (uint32_t i = 0; i < NET_MAX_ROUTES; i++) {
        if (routes[i].used && routes[i].family == family &&
            (device == NULL || routes[i].device == device)) {
            memset(&routes[i], 0, sizeof(routes[i]));
        }
    }
}

int net_iface_configure4(struct net_device *device, uint32_t address,
                         uint32_t netmask, uint32_t gateway)
{
    if (device == NULL || !device->used || netmask == 0) {
        return -1;
    }
    device->ipv4_address = address;
    device->ipv4_netmask = netmask;
    device->ipv4_gateway = gateway;
    device->configured4 = true;
    net_route_flush_family(device, NET_AF_INET);
    if (!net_route_add4(address & netmask, netmask, 0, device)) {
        return -1;
    }
    if (gateway != 0 && !net_route_add4(0, 0, gateway, device)) {
        return -1;
    }
    if (device->ns != NULL && device->ns->default_device == device &&
        gateway != 0) {
        net_set_default_device(device);
    }
    return 0;
}

int net_iface_configure6(struct net_device *device, const uint8_t address[16],
                         uint8_t prefix, const uint8_t gateway[16])
{
    uint8_t destination[16] = {0};

    if (device == NULL || !device->used || address == NULL || prefix > 128u) {
        return -1;
    }
    memcpy(device->ipv6_address, address, 16u);
    device->ipv6_prefix = prefix;
    if (gateway != NULL) {
        memcpy(device->ipv6_gateway, gateway, 16u);
    } else {
        memset(device->ipv6_gateway, 0, 16u);
    }
    device->configured6 = true;
    net_route_flush_family(device, NET_AF_INET6);
    if (prefix > 0) {
        memcpy(destination, address, 16u);
        for (uint32_t i = 0; i < 16u; i++) {
            uint8_t bits = prefix > (uint8_t)(i * 8u)
                               ? (uint8_t)(prefix - (uint8_t)(i * 8u))
                               : 0u;

            if (bits >= 8u) {
                continue;
            }
            destination[i] &= bits == 0u ? 0u : (uint8_t)(0xFFu << (8u - bits));
        }
        if (!net_route_add6(destination, prefix, NULL, device)) {
            return -1;
        }
    }
    if (gateway != NULL && !net_route_add6(NULL, 0, gateway, device)) {
        return -1;
    }
    return 0;
}

int net_iface_set_dns4(struct net_device *device, uint32_t dns, uint16_t port)
{
    if (device == NULL || !device->used) {
        return -1;
    }
    device->ipv4_dns = dns;
    device->ipv4_dns_port = port != 0 ? port : 53u;
    return 0;
}

bool net_iface_is_local4(const struct net_device *device, uint32_t address)
{
    return device != NULL && device->used && device->configured4 &&
           device->ipv4_address == address;
}

bool net_route_add4(uint32_t destination, uint32_t netmask, uint32_t gateway,
                    struct net_device *device)
{
    if (device == NULL || !device->used) {
        return false;
    }
    for (uint32_t i = 0; i < NET_MAX_ROUTES; i++) {
        if (routes[i].used && routes[i].ns == device->ns &&
            routes[i].family == NET_AF_INET &&
            routes[i].destination == (destination & netmask) &&
            routes[i].netmask == netmask && routes[i].device == device) {
            routes[i].gateway = gateway;
            return true;
        }
    }
    for (uint32_t i = 0; i < NET_MAX_ROUTES; i++) {
        if (!routes[i].used) {
            memset(&routes[i], 0, sizeof(routes[i]));
            routes[i].used = true;
            routes[i].ns = device->ns;
            routes[i].family = NET_AF_INET;
            routes[i].destination = destination & netmask;
            routes[i].netmask = netmask;
            routes[i].gateway = gateway;
            routes[i].device = device;
            return true;
        }
    }
    return false;
}

bool net_route_add6(const uint8_t destination[16], uint8_t prefix,
                    const uint8_t gateway[16], struct net_device *device)
{
    if (device == NULL || !device->used || prefix > 128u) {
        return false;
    }
    for (uint32_t i = 0; i < NET_MAX_ROUTES; i++) {
        if (!routes[i].used) {
            memset(&routes[i], 0, sizeof(routes[i]));
            routes[i].used = true;
            routes[i].ns = device->ns;
            routes[i].family = NET_AF_INET6;
            routes[i].prefix = prefix;
            if (destination != NULL) {
                memcpy(routes[i].destination6, destination, 16u);
            }
            if (gateway != NULL) {
                memcpy(routes[i].gateway6, gateway, 16u);
            }
            routes[i].device = device;
            return true;
        }
    }
    return false;
}

bool net_route_remove4(uint32_t destination, uint32_t netmask,
                       struct net_device *device)
{
    struct net_namespace *ns = device != NULL ? device->ns
                                               : ns_current_net();

    for (uint32_t i = 0; i < NET_MAX_ROUTES; i++) {
        if (routes[i].used && routes[i].ns == ns &&
            routes[i].family == NET_AF_INET &&
            routes[i].destination == (destination & netmask) &&
            routes[i].netmask == netmask &&
            (device == NULL || routes[i].device == device)) {
            memset(&routes[i], 0, sizeof(routes[i]));
            return true;
        }
    }
    return false;
}

void net_route_flush(struct net_device *device)
{
    for (uint32_t i = 0; i < NET_MAX_ROUTES; i++) {
        if (routes[i].used &&
            (device == NULL || routes[i].device == device)) {
            memset(&routes[i], 0, sizeof(routes[i]));
        }
    }
}

bool net_route_lookup4_in_ns(struct net_namespace *ns, uint32_t destination,
                             struct net_device **device, uint32_t *next_hop)
{
    struct net_route *best = NULL;
    uint32_t best_prefix = 0;
    bool found = false;

    if (ns == NULL) {
        ns = ns_current_net();
    }
    for (uint32_t i = 0; i < NET_MAX_ROUTES; i++) {
        struct net_route *route = &routes[i];
        uint32_t prefix;

        if (!route->used || route->ns != ns ||
            route->family != NET_AF_INET) {
            continue;
        }
        if ((destination & route->netmask) != route->destination) {
            continue;
        }
        prefix = route->netmask;
        if (!found || prefix > best_prefix) {
            best = route;
            best_prefix = prefix;
            found = true;
        }
    }
    if (!found || best == NULL) {
        return false;
    }
    if (device != NULL) {
        *device = best->device;
    }
    if (next_hop != NULL) {
        *next_hop = best->gateway != 0 ? best->gateway : destination;
    }
    return true;
}

bool net_route_lookup4(uint32_t destination, struct net_device **device,
                       uint32_t *next_hop)
{
    return net_route_lookup4_in_ns(ns_current_net(), destination, device,
                                   next_hop);
}

static bool net_ipv6_prefix_equal(const uint8_t first[16],
                                  const uint8_t second[16], uint8_t prefix)
{
    uint8_t whole = (uint8_t)(prefix / 8u);
    uint8_t remainder = (uint8_t)(prefix % 8u);

    if (whole != 0 && memcmp(first, second, whole) != 0) {
        return false;
    }
    if (remainder != 0) {
        uint8_t mask = (uint8_t)(0xFFu << (8u - remainder));

        if ((first[whole] & mask) != (second[whole] & mask)) {
            return false;
        }
    }
    return true;
}

bool net_route_lookup6_in_ns(struct net_namespace *ns,
                             const uint8_t destination[16],
                             struct net_device **device,
                             uint8_t next_hop[16])
{
    struct net_route *best = NULL;
    uint8_t best_prefix = 0;
    bool found = false;

    if (ns == NULL) {
        ns = ns_current_net();
    }
    if (destination == NULL) {
        return false;
    }
    for (uint32_t i = 0; i < NET_MAX_ROUTES; i++) {
        struct net_route *route = &routes[i];

        if (!route->used || route->ns != ns ||
            route->family != NET_AF_INET6) {
            continue;
        }
        if (!net_ipv6_prefix_equal(destination, route->destination6,
                                   route->prefix)) {
            continue;
        }
        if (!found || route->prefix > best_prefix) {
            best = route;
            best_prefix = route->prefix;
            found = true;
        }
    }
    if (!found || best == NULL) {
        return false;
    }
    if (device != NULL) {
        *device = best->device;
    }
    if (next_hop != NULL) {
        memcpy(next_hop, best->gateway6, 16u);
        if (memcmp(best->gateway6, (uint8_t[16]){0}, 16u) == 0) {
            memcpy(next_hop, destination, 16u);
        }
    }
    return true;
}

bool net_route_lookup6(const uint8_t destination[16],
                       struct net_device **device, uint8_t next_hop[16])
{
    return net_route_lookup6_in_ns(ns_current_net(), destination, device,
                                   next_hop);
}

uint32_t net_route_count(void)
{
    struct net_namespace *ns = ns_current_net();
    uint32_t count = 0;

    for (uint32_t i = 0; i < NET_MAX_ROUTES; i++) {
        if (routes[i].used && routes[i].ns == ns) {
            count++;
        }
    }
    return count;
}

const struct net_route *net_route_at(uint32_t index)
{
    struct net_namespace *ns = ns_current_net();
    uint32_t seen = 0;

    for (uint32_t i = 0; i < NET_MAX_ROUTES; i++) {
        if (!routes[i].used || routes[i].ns != ns) {
            continue;
        }
        if (seen == index) {
            return &routes[i];
        }
        seen++;
    }
    return NULL;
}

uint32_t net_now_ms(void)
{
    uint64_t frequency = boot_tsc_frequency();

    if (frequency == 0) {
        frequency = 1000000000ull;
    }
    return (uint32_t)((cpu_read_tsc() * 1000ull) / frequency);
}

void net_seed_random(uint32_t seed)
{
    random_state = seed != 0 ? seed : 0x9E3779B9u;
}

uint32_t net_random(void)
{
    uint32_t value = random_state;

    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    random_state = value;
    return value;
}

static bool net_loopback_send(void *context, const void *frame, size_t length)
{
    net_input((struct net_device *)context, frame, length);
    return true;
}

static bool net_virtio_send(void *context, const void *frame, size_t length)
{
    struct virtio_net_context *virtio = context;

    return virtio_net_send(virtio->index, frame, length);
}

static void net_virtio_poll(void *context)
{
    struct virtio_net_context *virtio = context;
    long length;

    do {
        length = virtio_net_receive(virtio->index, virtio->buffer,
                                    sizeof(virtio->buffer), 1u);
        if (length > 0) {
            net_input(virtio->device, virtio->buffer, (size_t)length);
        }
    } while (length > 0);
}

static bool net_register_virtio(void)
{
    bool registered = false;

    for (uint32_t index = 0; index < ARRAY_SIZE(virtio_context); index++) {
        const uint8_t *mac;
        struct virtio_net_context *context = &virtio_context[index];

        if (index >= virtio_net_count()) {
            break;
        }
        mac = virtio_net_mac(index);
        if (mac == NULL) {
            continue;
        }
        memset(context, 0, sizeof(*context));
        context->index = index;
        context->device = net_register_device(
            NULL, "virtio-net", mac, NET_MTU, NET_DEVICE_FLAG_BROADCAST,
            context, net_virtio_send, net_virtio_poll);
        if (context->device != NULL) {
            registered = true;
        }
    }
    return registered;
}

bool net_ns_init(struct net_namespace *ns)
{
    static const uint8_t loopback_mac[6] = {0x02, 0x00, 0x00, 0x00, 0x00,
                                           0x01};
    static const uint8_t loopback_v6[16] = {0, 0, 0, 0, 0, 0, 0, 0,
                                            0, 0, 0, 0, 0, 0, 0, 1};
    struct net_device *loopback;

    if (ns == NULL) {
        return false;
    }
    loopback = net_register_device_in_ns(
        ns, "lo", "loopback", loopback_mac, NET_MTU,
        NET_DEVICE_FLAG_LOOPBACK | NET_DEVICE_FLAG_BROADCAST, NULL,
        net_loopback_send, NULL);
    if (loopback == NULL) {
        return false;
    }
    loopback->context = loopback;
    if (net_iface_configure4(loopback, NET_IPV4_LOOPBACK,
                             NET_IPV4_LOOPBACK_MASK, 0) != 0 ||
        net_iface_configure6(loopback, loopback_v6, 128u, NULL) != 0) {
        net_unregister_device(loopback);
        return false;
    }
    ns->default_device = loopback;
    return true;
}

void net_ns_release(struct net_namespace *ns)
{
    if (ns == NULL) {
        return;
    }
    net_socket_release_ns(ns);
    for (uint32_t i = 0; i < NET_MAX_DEVICES; i++) {
        if (devices[i].used && devices[i].ns == ns) {
            net_unregister_device(&devices[i]);
        }
    }
    for (uint32_t i = 0; i < NET_MAX_ROUTES; i++) {
        if (routes[i].used && routes[i].ns == ns) {
            memset(&routes[i], 0, sizeof(routes[i]));
        }
    }
    ns->default_device = NULL;
}

bool net_init(void)
{
    struct net_namespace *ns = ns_current_net();
    struct net_device *loopback;
    uint32_t bound;

    if (initialized) {
        return true;
    }
    memset(devices, 0, sizeof(devices));
    memset(routes, 0, sizeof(routes));
    memset(&statistics, 0, sizeof(statistics));
    net_pbuf_init();
    net_seed_random((uint32_t)cpu_read_tsc());
    if (ns != NULL) {
        ns->default_device = NULL;
    }
    if (!net_ns_init(ns)) {
        return false;
    }
    loopback = net_find_device_in_ns(ns, "lo");

    (void)net_register_virtio();

    if (!e1000_init()) {
        pr_warn("net: e1000 driver registration failed");
    }
    bound = pci_bind_all();
    (void)bound;

    if (ns != NULL) {
        ns->default_device = NULL;
        for (uint32_t i = 0; i < NET_MAX_DEVICES; i++) {
            if (devices[i].used && devices[i].ns == ns &&
                (devices[i].flags & NET_DEVICE_FLAG_LOOPBACK) == 0) {
                ns->default_device = &devices[i];
                break;
            }
        }
        if (ns->default_device == NULL) {
            ns->default_device = loopback;
        }
    } else {
        loopback = NULL;
    }
    initialized = true;
    pr_info("net: stack ready interfaces=%u routes=%u default=%s",
            (unsigned int)net_device_count(),
            (unsigned int)net_route_count(),
            ns != NULL && ns->default_device != NULL
                ? ns->default_device->name
                : "none");
    return true;
}

void net_report(void)
{
    for (uint32_t i = 0; i < NET_MAX_DEVICES; i++) {
        struct net_device *device = &devices[i];

        if (!device->used) {
            continue;
        }
        pr_info("net: %s driver=%s mac=%02x:%02x:%02x:%02x:%02x:%02x mtu=%u ipv4=%u.%u.%u.%u rx=%llu tx=%llu drop=%llu",
                device->name, device->driver, device->mac[0], device->mac[1],
                device->mac[2], device->mac[3], device->mac[4], device->mac[5],
                (unsigned int)device->mtu,
                (unsigned int)(device->ipv4_address >> 24),
                (unsigned int)((device->ipv4_address >> 16) & 0xFFu),
                (unsigned int)((device->ipv4_address >> 8) & 0xFFu),
                (unsigned int)(device->ipv4_address & 0xFFu),
                (unsigned long long)device->rx_packets,
                (unsigned long long)device->tx_packets,
                (unsigned long long)device->rx_dropped);
    }
    pr_info("net: stats rx=%llu tx=%llu malformed=%llu arp=%llu/%llu ipv4=%llu/%llu ipv6=%llu/%llu udp=%llu/%llu tcp=%llu/%llu sockets=%llu/%llu",
            (unsigned long long)statistics.rx_packets,
            (unsigned long long)statistics.tx_packets,
            (unsigned long long)statistics.rx_malformed,
            (unsigned long long)statistics.arp_requests,
            (unsigned long long)statistics.arp_replies,
            (unsigned long long)statistics.ipv4_rx,
            (unsigned long long)statistics.ipv4_tx,
            (unsigned long long)statistics.ipv6_rx,
            (unsigned long long)statistics.ipv6_tx,
            (unsigned long long)statistics.udp_rx,
            (unsigned long long)statistics.udp_tx,
            (unsigned long long)statistics.tcp_rx,
            (unsigned long long)statistics.tcp_tx,
            (unsigned long long)statistics.socket_allocations,
            (unsigned long long)statistics.socket_frees);
}

const struct net_stats *net_get_stats(void)
{
    return &statistics;
}
