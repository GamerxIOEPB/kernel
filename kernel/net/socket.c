#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/cpu.h>
#include <kernel/io.h>
#include <kernel/net.h>
#include <kernel/net_internal.h>
#include <kernel/net_socket.h>
#include <kernel/string.h>

static struct net_socket sockets[NET_MAX_SOCKETS];
static uint16_t ephemeral_next;

static bool net_socket_address_valid(const struct net_socket *socket,
                                     const struct net_addr *address)
{
    if (address == NULL || address->family != socket->domain) {
        return false;
    }
    if (address->port == 0) {
        return false;
    }
    return true;
}

static bool net_socket_port_in_use(const struct net_socket *candidate,
                                   uint16_t port)
{
    for (uint32_t i = 0; i < NET_MAX_SOCKETS; i++) {
        const struct net_socket *socket = &sockets[i];

        if (!socket->used || socket == candidate ||
            socket->domain != candidate->domain ||
            socket->type != candidate->type ||
            socket->local_port != port || socket->remote_port != 0 ||
            socket->listener != NULL) {
            continue;
        }
        if (socket->local_ipv4 == 0 ||
            candidate->local_ipv4 == 0 ||
            socket->local_ipv4 == candidate->local_ipv4) {
            return true;
        }
    }
    return false;
}

static uint16_t net_socket_choose_port(struct net_socket *socket)
{
    uint16_t span = NET_EPHEMERAL_LAST - NET_EPHEMERAL_FIRST + 1u;

    if (ephemeral_next < NET_EPHEMERAL_FIRST) {
        ephemeral_next = (uint16_t)(NET_EPHEMERAL_FIRST +
                                    (net_random() % span));
    }
    for (uint32_t i = 0; i < span; i++) {
        uint16_t port = ephemeral_next;

        ephemeral_next++;
        if (ephemeral_next < NET_EPHEMERAL_FIRST) {
            ephemeral_next = NET_EPHEMERAL_FIRST;
        }
        if (!net_socket_port_in_use(socket, port)) {
            return port;
        }
    }
    return 0;
}

struct net_socket *net_socket_alloc(uint8_t domain, uint8_t type,
                                    uint8_t protocol)
{
    struct net_socket *socket = NULL;

    if (domain != NET_AF_INET && domain != NET_AF_INET6) {
        return NULL;
    }
    if (type != NET_SOCK_STREAM && type != NET_SOCK_DGRAM) {
        return NULL;
    }
    if (protocol == 0) {
        protocol = type == NET_SOCK_STREAM ? NET_IPPROTO_TCP
                                           : NET_IPPROTO_UDP;
    }
    if ((type == NET_SOCK_STREAM && protocol != NET_IPPROTO_TCP) ||
        (type == NET_SOCK_DGRAM && protocol != NET_IPPROTO_UDP)) {
        return NULL;
    }
    for (uint32_t i = 0; i < NET_MAX_SOCKETS; i++) {
        if (!sockets[i].used) {
            socket = &sockets[i];
            break;
        }
    }
    if (socket == NULL) {
        return NULL;
    }
    memset(socket, 0, sizeof(*socket));
    socket->used = true;
    socket->ns = ns_current_net();
    if (socket->ns != NULL) {
        ns_get(&socket->ns->common);
    }
    socket->domain = domain;
    socket->type = type;
    socket->protocol = protocol;
    socket->state = NET_SOCK_CLOSED;
    socket->refcount = 1;
    socket->owner_pid = -1;
    socket->backlog = 4;
    net_stats_internal()->socket_allocations++;
    return socket;
}

void net_socket_ref(struct net_socket *socket)
{
    if (socket != NULL && socket->used && socket->refcount < INT32_MAX) {
        socket->refcount++;
    }
}

static void net_socket_destroy(struct net_socket *socket)
{
    struct net_namespace *ns;

    if (socket == NULL || !socket->used) {
        return;
    }
    ns = socket->ns;
    while (socket->accept_next != NULL) {
        struct net_socket *child = socket->accept_next;

        socket->accept_next = child->accept_next;
        child->accept_next = NULL;
        net_tcp_cleanup_socket(child);
        net_socket_unref(child);
    }
    net_tcp_cleanup_socket(socket);
    memset(socket, 0, sizeof(*socket));
    net_stats_internal()->socket_frees++;
    if (ns != NULL) {
        ns_put(&ns->common);
    }
}

void net_socket_unref(struct net_socket *socket)
{
    if (socket == NULL || !socket->used) {
        return;
    }
    if (socket->refcount > 1) {
        socket->refcount--;
        return;
    }
    net_socket_destroy(socket);
}

int net_socket_close(struct net_socket *socket)
{
    if (socket == NULL || !socket->used) {
        return -UAPI_EINVAL;
    }
    if (socket->refcount > 1) {
        socket->refcount--;
        return 0;
    }
    if (socket->type == NET_SOCK_STREAM && socket->state == NET_SOCK_ESTABLISHED) {
        (void)net_tcp_close_socket(socket, 2000u);
    }
    net_socket_destroy(socket);
    return 0;
}

int net_socket_bind(struct net_socket *socket, const struct net_addr *address)
{
    uint16_t port;

    if (socket == NULL || !socket->used || address == NULL ||
        address->family != socket->domain) {
        return -UAPI_EINVAL;
    }
    if (socket->bound) {
        return -UAPI_EINVAL;
    }
    if (socket->domain == NET_AF_INET && address->ipv4 != 0 &&
        address->ipv4 != NET_IPV4_BROADCAST &&
        !net_iface_is_local4(net_default_device_in_ns(socket->ns),
                             address->ipv4)) {
        struct net_device *local = NULL;

        for (uint32_t i = 0; i < NET_MAX_DEVICES; i++) {
            struct net_device *device = net_device_at_in_ns(socket->ns, i);

            if (device != NULL && device->configured4 &&
                device->ipv4_address == address->ipv4) {
                local = device;
                break;
            }
        }
        if (local == NULL) {
            return -UAPI_EADDRNOTAVAIL;
        }
    }
    port = address->port;
    if (port == 0) {
        port = net_socket_choose_port(socket);
        if (port == 0) {
            return -UAPI_EADDRINUSE;
        }
    } else if (net_socket_port_in_use(socket, port)) {
        return -UAPI_EADDRINUSE;
    }
    socket->bound = true;
    socket->local_port = port;
    socket->local_ipv4 = address->ipv4;
    memcpy(socket->local_ipv6, address->ipv6, 16u);
    socket->state = NET_SOCK_BOUND;
    return 0;
}

static int net_socket_bind_any(struct net_socket *socket)
{
    struct net_addr address;

    if (socket->bound) {
        return 0;
    }
    memset(&address, 0, sizeof(address));
    address.family = socket->domain;
    address.port = 0;
    return net_socket_bind(socket, &address);
}

int net_socket_connect(struct net_socket *socket,
                       const struct net_addr *address)
{
    int status;

    if (socket == NULL || !socket->used ||
        !net_socket_address_valid(socket, address) ||
        socket->listening) {
        return -UAPI_EINVAL;
    }
    if (socket->type == NET_SOCK_DGRAM) {
        status = net_socket_bind_any(socket);
        if (status != 0) {
            return status;
        }
        socket->remote_port = address->port;
        socket->remote_ipv4 = address->ipv4;
        memcpy(socket->remote_ipv6, address->ipv6, 16u);
        socket->connected = true;
        socket->state = NET_SOCK_ESTABLISHED;
        return 0;
    }
    status = net_socket_bind_any(socket);
    if (status != 0) {
        return status;
    }
    socket->remote_port = address->port;
    socket->remote_ipv4 = address->ipv4;
    memcpy(socket->remote_ipv6, address->ipv6, 16u);
    return net_tcp_connect(socket, NET_SOCKET_TIMEOUT_MS);
}

int net_socket_listen(struct net_socket *socket, uint32_t backlog)
{
    int status;

    if (socket == NULL || !socket->used ||
        socket->type != NET_SOCK_STREAM || socket->connected) {
        return -UAPI_EINVAL;
    }
    status = net_socket_bind_any(socket);
    if (status != 0) {
        return status;
    }
    if (backlog == 0) {
        backlog = 1;
    }
    if (backlog > 8u) {
        backlog = 8u;
    }
    socket->backlog = backlog;
    socket->listening = true;
    socket->state = NET_SOCK_LISTENING;
    return 0;
}

struct net_socket *net_socket_accept(struct net_socket *socket,
                                     uint32_t timeout_ms)
{
    uint32_t deadline;

    if (socket == NULL || !socket->used || !socket->listening) {
        return NULL;
    }
    deadline = net_now_ms() + timeout_ms;
    for (;;) {
        while (socket->accept_next != NULL) {
            struct net_socket *child = socket->accept_next;

            if (child->state == NET_SOCK_ESTABLISHED ||
                child->state == NET_SOCK_CLOSE_WAIT ||
                child->peer_closed) {
                socket->accept_next = child->accept_next;
                child->accept_next = NULL;
                if (socket->accept_count > 0) {
                    socket->accept_count--;
                }
                return child;
            }
            if (child->state == NET_SOCK_CLOSED) {
                socket->accept_next = child->accept_next;
                child->accept_next = NULL;
                net_socket_unref(child);
                continue;
            }
            break;
        }
        if (timeout_ms == 0 || (int32_t)(net_now_ms() - deadline) >= 0) {
            return NULL;
        }
        net_poll();
        cpu_relax();
    }
}

long net_socket_sendto(struct net_socket *socket, const void *data,
                       size_t length, uint32_t flags,
                       const struct net_addr *destination,
                       uint32_t timeout_ms)
{
    uint32_t destination_ipv4;
    uint16_t destination_port;
    uint8_t destination_ipv6[16];
    bool sent;

    (void)flags;
    (void)timeout_ms;
    if (socket == NULL || !socket->used || data == NULL || length == 0) {
        return -UAPI_EINVAL;
    }
    if (socket->type == NET_SOCK_STREAM) {
        return net_socket_send(socket, data, length, flags, timeout_ms);
    }
    if (destination != NULL) {
        if (destination->family != socket->domain) {
            return -UAPI_EAFNOSUPPORT;
        }
        destination_ipv4 = destination->ipv4;
        destination_port = destination->port;
        memcpy(destination_ipv6, destination->ipv6, 16u);
    } else if (socket->connected) {
        destination_ipv4 = socket->remote_ipv4;
        destination_port = socket->remote_port;
        memcpy(destination_ipv6, socket->remote_ipv6, 16u);
    } else {
        return -UAPI_ENOTCONN;
    }
    if (destination_port == 0) {
        return -UAPI_EINVAL;
    }
    if (length > NET_MTU - NET_UDP_HEADER - NET_IPV4_MIN_HEADER) {
        return -UAPI_EMSGSIZE;
    }
    if (net_socket_bind_any(socket) != 0) {
        return -UAPI_EADDRINUSE;
    }
    if (socket->domain == NET_AF_INET) {
        sent = net_udp_send4(net_default_device_in_ns(socket->ns),
                             socket->local_ipv4,
                             socket->local_port, destination_ipv4,
                             destination_port, data, length);
    } else {
        sent = net_udp_send6(net_default_device_in_ns(socket->ns),
                             socket->local_ipv6,
                             socket->local_port, destination_ipv6,
                             destination_port, data, length);
    }
    if (!sent) {
        return -UAPI_ENETUNREACH;
    }
    socket->tx_bytes += length;
    return (long)length;
}

long net_socket_recvfrom(struct net_socket *socket, void *buffer,
                         size_t capacity, uint32_t flags,
                         struct net_addr *source, uint32_t timeout_ms)
{
    uint32_t deadline;
    bool nonblocking = (flags & NET_MSG_DONTWAIT) != 0;

    if (socket == NULL || !socket->used || buffer == NULL) {
        return -UAPI_EINVAL;
    }
    if (socket->type == NET_SOCK_STREAM) {
        return net_socket_recv(socket, buffer, capacity, flags, timeout_ms);
    }
    deadline = net_now_ms() + timeout_ms;
    for (;;) {
        if (socket->rx_count != 0) {
            struct net_datagram *datagram = &socket->rx[socket->rx_head];
            size_t copy = datagram->length < capacity ? datagram->length
                                                      : capacity;

            if (source != NULL) {
                memset(source, 0, sizeof(*source));
                source->family = socket->domain;
                source->port = datagram->source_port;
                source->ipv4 = datagram->source_ipv4;
                memcpy(source->ipv6, datagram->source_ipv6, 16u);
            }
            if (copy != 0) {
                memcpy(buffer, datagram->data, copy);
            }
            socket->rx_head = (uint16_t)((socket->rx_head + 1u) %
                                         NET_SOCKET_RX_DATAGRAMS);
            socket->rx_count--;
            socket->rx_bytes += copy;
            return (long)copy;
        }
        if (nonblocking || timeout_ms == 0 ||
            (int32_t)(net_now_ms() - deadline) >= 0) {
            return -UAPI_EAGAIN;
        }
        net_poll();
        cpu_relax();
    }
}

long net_socket_send(struct net_socket *socket, const void *data,
                     size_t length, uint32_t flags, uint32_t timeout_ms)
{
    struct net_addr destination;

    if (socket == NULL || !socket->used || data == NULL || length == 0) {
        return -UAPI_EINVAL;
    }
    if (socket->type == NET_SOCK_STREAM) {
        return net_tcp_send_data(socket, data, length, timeout_ms);
    }
    if (!socket->connected) {
        return -UAPI_ENOTCONN;
    }
    memset(&destination, 0, sizeof(destination));
    destination.family = socket->domain;
    destination.port = socket->remote_port;
    destination.ipv4 = socket->remote_ipv4;
    memcpy(destination.ipv6, socket->remote_ipv6, 16u);
    return net_socket_sendto(socket, data, length, flags, &destination,
                             timeout_ms);
}

long net_socket_recv(struct net_socket *socket, void *buffer, size_t capacity,
                     uint32_t flags, uint32_t timeout_ms)
{
    uint32_t deadline;
    bool nonblocking = (flags & NET_MSG_DONTWAIT) != 0;

    if (socket == NULL || !socket->used || buffer == NULL) {
        return -UAPI_EINVAL;
    }
    if (socket->type != NET_SOCK_STREAM) {
        return net_socket_recvfrom(socket, buffer, capacity, flags, NULL,
                                   timeout_ms);
    }
    deadline = net_now_ms() + timeout_ms;
    for (;;) {
        if (socket->tcp_rx_length != 0) {
            size_t copy = socket->tcp_rx_length < capacity
                              ? socket->tcp_rx_length
                              : capacity;
            size_t first = NET_SOCKET_TCP_RX - socket->tcp_rx_head;

            if (first > copy) {
                first = copy;
            }
            memcpy(buffer, &socket->tcp_rx[socket->tcp_rx_head], first);
            if (copy > first) {
                memcpy((uint8_t *)buffer + first, socket->tcp_rx,
                       copy - first);
            }
            socket->tcp_rx_head =
                (socket->tcp_rx_head + (uint32_t)copy) % NET_SOCKET_TCP_RX;
            socket->tcp_rx_length -= (uint32_t)copy;
            socket->rx_bytes += copy;
            return (long)copy;
        }
        if (socket->peer_closed) {
            return 0;
        }
        if (nonblocking || timeout_ms == 0 ||
            (int32_t)(net_now_ms() - deadline) >= 0) {
            return -UAPI_EAGAIN;
        }
        net_poll();
        cpu_relax();
    }
}

bool net_socket_matches4(const struct net_socket *socket, uint32_t address,
                         uint16_t port)
{
    if (socket == NULL || !socket->used || socket->domain != NET_AF_INET ||
        socket->local_port != port) {
        return false;
    }
    return socket->local_ipv4 == 0 || socket->local_ipv4 == address;
}

bool net_socket_matches6(const struct net_socket *socket,
                         const uint8_t address[16], uint16_t port)
{
    static const uint8_t zero[16] = {0};

    if (socket == NULL || !socket->used || socket->domain != NET_AF_INET6 ||
        socket->local_port != port) {
        return false;
    }
    return memcmp(socket->local_ipv6, zero, 16u) == 0 ||
           memcmp(socket->local_ipv6, address, 16u) == 0;
}

void net_socket_deliver4(struct net_device *device, uint32_t source,
                         uint32_t destination, uint16_t source_port,
                         uint16_t destination_port, const uint8_t *payload,
                         size_t length)
{
    for (uint32_t i = 0; i < NET_MAX_SOCKETS; i++) {
        struct net_socket *socket = &sockets[i];
        struct net_datagram *datagram;

        if (!socket->used || socket->ns != device->ns ||
            socket->type != NET_SOCK_DGRAM ||
            socket->domain != NET_AF_INET ||
            !net_socket_matches4(socket, destination, destination_port)) {
            continue;
        }
        if (socket->connected &&
            (socket->remote_ipv4 != source ||
             socket->remote_port != source_port)) {
            continue;
        }
        if (socket->rx_count >= NET_SOCKET_RX_DATAGRAMS ||
            length > NET_MTU) {
            continue;
        }
        datagram = &socket->rx[(socket->rx_head + socket->rx_count) %
                               NET_SOCKET_RX_DATAGRAMS];
        memset(datagram, 0, sizeof(*datagram));
        datagram->length = (uint16_t)length;
        datagram->source_ipv4 = source;
        datagram->source_port = source_port;
        memcpy(datagram->data, payload, length);
        socket->rx_count++;
        socket->device = device;
        return;
    }
}

void net_socket_deliver6(struct net_device *device, const uint8_t source[16],
                         const uint8_t destination[16], uint16_t source_port,
                         uint16_t destination_port, const uint8_t *payload,
                         size_t length)
{
    for (uint32_t i = 0; i < NET_MAX_SOCKETS; i++) {
        struct net_socket *socket = &sockets[i];
        struct net_datagram *datagram;

        if (!socket->used || socket->ns != device->ns ||
            socket->type != NET_SOCK_DGRAM ||
            socket->domain != NET_AF_INET6 ||
            !net_socket_matches6(socket, destination, destination_port)) {
            continue;
        }
        if (socket->connected &&
            (memcmp(socket->remote_ipv6, source, 16u) != 0 ||
             socket->remote_port != source_port)) {
            continue;
        }
        if (socket->rx_count >= NET_SOCKET_RX_DATAGRAMS ||
            length > NET_MTU) {
            continue;
        }
        datagram = &socket->rx[(socket->rx_head + socket->rx_count) %
                               NET_SOCKET_RX_DATAGRAMS];
        memset(datagram, 0, sizeof(*datagram));
        datagram->length = (uint16_t)length;
        datagram->source_port = source_port;
        memcpy(datagram->source_ipv6, source, 16u);
        memcpy(datagram->data, payload, length);
        socket->rx_count++;
        socket->device = device;
        return;
    }
}

uint32_t net_socket_count_in_ns(struct net_namespace *ns)
{
    uint32_t count = 0;

    if (ns == NULL) {
        ns = ns_current_net();
    }
    for (uint32_t i = 0; i < NET_MAX_SOCKETS; i++) {
        if (sockets[i].used && sockets[i].ns == ns) {
            count++;
        }
    }
    return count;
}

uint32_t net_socket_count(void)
{
    return net_socket_count_in_ns(ns_current_net());
}

struct net_socket *net_socket_at(uint32_t index)
{
    uint32_t seen = 0;

    if (index >= NET_MAX_SOCKETS) {
        return NULL;
    }
    for (uint32_t i = 0; i < NET_MAX_SOCKETS; i++) {
        if (!sockets[i].used) {
            continue;
        }
        if (seen == index) {
            return &sockets[i];
        }
        seen++;
    }
    return NULL;
}

struct net_socket *net_socket_at_in_ns(struct net_namespace *ns,
                                       uint32_t index)
{
    uint32_t seen = 0;

    if (ns == NULL) {
        ns = ns_current_net();
    }
    for (uint32_t i = 0; i < NET_MAX_SOCKETS; i++) {
        if (!sockets[i].used || sockets[i].ns != ns) {
            continue;
        }
        if (seen == index) {
            return &sockets[i];
        }
        seen++;
    }
    return NULL;
}

void net_socket_release_ns(struct net_namespace *ns)
{
    if (ns == NULL) {
        return;
    }
    for (uint32_t i = 0; i < NET_MAX_SOCKETS; i++) {
        if (sockets[i].used && sockets[i].ns == ns) {
            net_socket_destroy(&sockets[i]);
        }
    }
}

const char *net_socket_state_name(uint8_t state)
{
    switch (state) {
    case NET_SOCK_CLOSED:
        return "closed";
    case NET_SOCK_BOUND:
        return "bound";
    case NET_SOCK_LISTENING:
        return "listen";
    case NET_SOCK_SYN_SENT:
        return "syn-sent";
    case NET_SOCK_SYN_RECEIVED:
        return "syn-received";
    case NET_SOCK_ESTABLISHED:
        return "established";
    case NET_SOCK_FIN_WAIT_1:
        return "fin-wait-1";
    case NET_SOCK_FIN_WAIT_2:
        return "fin-wait-2";
    case NET_SOCK_CLOSE_WAIT:
        return "close-wait";
    case NET_SOCK_LAST_ACK:
        return "last-ack";
    case NET_SOCK_TIME_WAIT:
        return "time-wait";
    default:
        return "unknown";
    }
}
