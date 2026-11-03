#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/cpu.h>
#include <kernel/io.h>
#include <kernel/net.h>
#include <kernel/net_internal.h>
#include <kernel/net_socket.h>
#include <kernel/string.h>

static bool net_tcp_match4(const struct net_socket *socket, uint32_t source,
                           uint32_t destination, uint16_t source_port,
                           uint16_t destination_port)
{
    if (socket == NULL || !socket->used || socket->domain != NET_AF_INET ||
        socket->local_port != destination_port) {
        return false;
    }
    if (socket->local_ipv4 != 0 && socket->local_ipv4 != destination) {
        return false;
    }
    if (socket->listening) {
        return true;
    }
    return socket->remote_port == source_port &&
           socket->remote_ipv4 == source;
}

static bool net_tcp_match6(const struct net_socket *socket,
                           const uint8_t source[16],
                           const uint8_t destination[16],
                           uint16_t source_port, uint16_t destination_port)
{
    static const uint8_t zero[16] = {0};

    if (socket == NULL || !socket->used || socket->domain != NET_AF_INET6 ||
        socket->local_port != destination_port) {
        return false;
    }
    if (memcmp(socket->local_ipv6, zero, 16u) != 0 &&
        memcmp(socket->local_ipv6, destination, 16u) != 0) {
        return false;
    }
    if (socket->listening) {
        return true;
    }
    return socket->remote_port == source_port &&
           memcmp(socket->remote_ipv6, source, 16u) == 0;
}

static struct net_socket *net_tcp_find4(struct net_namespace *ns,
                                        uint32_t source, uint32_t destination,
                                        uint16_t source_port,
                                        uint16_t destination_port)
{
    for (uint32_t i = 0; i < NET_MAX_SOCKETS; i++) {
        struct net_socket *socket = net_socket_at(i);

        if (socket != NULL && socket->ns == ns &&
            socket->type == NET_SOCK_STREAM && !socket->listening &&
            net_tcp_match4(socket, source, destination, source_port,
                           destination_port)) {
            return socket;
        }
    }
    for (uint32_t i = 0; i < NET_MAX_SOCKETS; i++) {
        struct net_socket *socket = net_socket_at(i);

        if (socket != NULL && socket->ns == ns &&
            socket->type == NET_SOCK_STREAM && socket->listening &&
            net_tcp_match4(socket, source, destination, source_port,
                           destination_port)) {
            return socket;
        }
    }
    return NULL;
}

static struct net_socket *net_tcp_find6(struct net_namespace *ns,
                                        const uint8_t source[16],
                                        const uint8_t destination[16],
                                        uint16_t source_port,
                                        uint16_t destination_port)
{
    for (uint32_t i = 0; i < NET_MAX_SOCKETS; i++) {
        struct net_socket *socket = net_socket_at(i);

        if (socket != NULL && socket->ns == ns &&
            socket->type == NET_SOCK_STREAM && !socket->listening &&
            net_tcp_match6(socket, source, destination, source_port,
                           destination_port)) {
            return socket;
        }
    }
    for (uint32_t i = 0; i < NET_MAX_SOCKETS; i++) {
        struct net_socket *socket = net_socket_at(i);

        if (socket != NULL && socket->ns == ns &&
            socket->type == NET_SOCK_STREAM && socket->listening &&
            net_tcp_match6(socket, source, destination, source_port,
                           destination_port)) {
            return socket;
        }
    }
    return NULL;
}

static bool net_tcp_source4(struct net_socket *socket, uint32_t destination,
                            struct net_device **device, uint32_t *source)
{
    struct net_device *route = NULL;
    uint32_t next_hop = 0;

    if (socket->local_ipv4 != 0) {
        *source = socket->local_ipv4;
        *device = socket->device != NULL ? socket->device
                                         : net_default_device_in_ns(socket->ns);
        return *device != NULL;
    }
    if ((destination & NET_IPV4_LOOPBACK_MASK) == NET_IPV4_LOOPBACK_NET) {
        *device = net_find_device_in_ns(socket->ns, "lo");
        *source = NET_IPV4_LOOPBACK;
        return *device != NULL;
    }
    if (!net_route_lookup4_in_ns(socket->ns, destination, &route, &next_hop) ||
        route == NULL ||
        !route->configured4 || route->ipv4_address == 0) {
        return false;
    }
    *device = route;
    *source = route->ipv4_address;
    return true;
}

static bool net_tcp_source6(struct net_socket *socket,
                            const uint8_t destination[16],
                            struct net_device **device, uint8_t source[16])
{
    static const uint8_t zero[16] = {0};
    static const uint8_t loopback[16] = {0, 0, 0, 0, 0, 0, 0, 0,
                                         0, 0, 0, 0, 0, 0, 0, 1};
    struct net_device *route = NULL;
    uint8_t next_hop[16];

    if (memcmp(socket->local_ipv6, zero, 16u) != 0) {
        memcpy(source, socket->local_ipv6, 16u);
        *device = socket->device != NULL ? socket->device
                                         : net_default_device_in_ns(socket->ns);
        return *device != NULL;
    }
    if (memcmp(destination, loopback, 16u) == 0) {
        *device = net_find_device_in_ns(socket->ns, "lo");
        memcpy(source, loopback, 16u);
        return *device != NULL;
    }
    if (!net_route_lookup6_in_ns(socket->ns, destination, &route, next_hop) ||
        route == NULL ||
        !route->configured6) {
        return false;
    }
    *device = route;
    memcpy(source, route->ipv6_address, 16u);
    return true;
}

bool net_tcp_send_segment(struct net_socket *socket, uint8_t flags,
                          uint32_t sequence, uint32_t acknowledgement,
                          const void *payload, size_t length)
{
    uint8_t segment[NET_MTU];
    struct net_tcp_header *header = (struct net_tcp_header *)segment;
    uint32_t window;
    uint32_t sum;
    uint16_t checksum;
    bool sent;

    if (socket == NULL || !socket->used || socket->type != NET_SOCK_STREAM ||
        length > NET_TCP_MSS || length > NET_MTU - NET_TCP_HEADER) {
        return false;
    }
    window = NET_TCP_WINDOW - socket->tcp_rx_length;
    if (window > 0xFFFFu) {
        window = 0xFFFFu;
    }
    memset(segment, 0, NET_TCP_HEADER);
    header->source_port = net_htons(socket->local_port);
    header->destination_port = net_htons(socket->remote_port);
    header->sequence = net_htonl(sequence);
    header->acknowledgement = net_htonl(acknowledgement);
    header->data_offset = (uint8_t)((NET_TCP_HEADER / 4u) << 4);
    header->flags = flags;
    header->window = net_htons((uint16_t)window);
    header->urgent = 0;
    if (length != 0) {
        memcpy(segment + NET_TCP_HEADER, payload, length);
    }

    if (socket->domain == NET_AF_INET) {
        struct net_device *device = NULL;
        uint32_t source = 0;

        if (!net_tcp_source4(socket, socket->remote_ipv4, &device, &source)) {
            return false;
        }
        sum = net_checksum_pseudo4(source, socket->remote_ipv4,
                                   NET_IPPROTO_TCP,
                                   (uint16_t)(NET_TCP_HEADER + length), 0);
        sum = net_checksum_add(sum, segment, NET_TCP_HEADER + length);
        checksum = net_checksum_finish(sum);
        header->checksum = net_htons(checksum);
        socket->device = device;
        sent = net_ipv4_send(device, source, socket->remote_ipv4,
                             NET_IPPROTO_TCP, 64, segment,
                             NET_TCP_HEADER + length);
    } else {
        struct net_device *device = NULL;
        uint8_t source[16];

        if (!net_tcp_source6(socket, socket->remote_ipv6, &device, source)) {
            return false;
        }
        sum = net_checksum_pseudo6(source, socket->remote_ipv6,
                                   NET_IPPROTO_TCP,
                                   (uint32_t)(NET_TCP_HEADER + length), 0);
        sum = net_checksum_add(sum, segment, NET_TCP_HEADER + length);
        checksum = net_checksum_finish(sum);
        header->checksum = net_htons(checksum);
        socket->device = device;
        sent = net_ipv6_send(device, source, socket->remote_ipv6,
                             NET_IPPROTO_TCP, 64, segment,
                             NET_TCP_HEADER + length);
    }
    if (!sent) {
        return false;
    }
    if ((flags & (NET_TCP_SYN | NET_TCP_FIN)) != 0 || length != 0) {
        socket->tcp.last_sequence = sequence;
        socket->tcp.last_length = (uint16_t)length;
        socket->tcp.last_flags = flags;
        socket->tcp.last_tx_ms = net_now_ms();
        if (length != 0) {
            memcpy(socket->tcp.last_segment, payload, length);
        }
    }
    return true;
}

static void net_tcp_send_reset4(struct net_device *device, uint32_t source,
                                uint32_t destination, uint16_t source_port,
                                uint16_t destination_port, uint32_t sequence,
                                uint32_t acknowledgement)
{
    uint8_t segment[NET_TCP_HEADER];
    struct net_tcp_header *header = (struct net_tcp_header *)segment;
    uint32_t sum;
    uint16_t checksum;

    memset(segment, 0, sizeof(segment));
    header->source_port = net_htons(destination_port);
    header->destination_port = net_htons(source_port);
    header->sequence = net_htonl(acknowledgement);
    header->acknowledgement = net_htonl(sequence);
    header->data_offset = (uint8_t)((NET_TCP_HEADER / 4u) << 4);
    header->flags = NET_TCP_RST | NET_TCP_ACK;
    header->window = 0;
    sum = net_checksum_pseudo4(destination, source, NET_IPPROTO_TCP,
                               NET_TCP_HEADER, 0);
    sum = net_checksum_add(sum, segment, NET_TCP_HEADER);
    checksum = net_checksum_finish(sum);
    header->checksum = net_htons(checksum);
    (void)net_ipv4_send(device, destination, source, NET_IPPROTO_TCP, 64,
                        segment, NET_TCP_HEADER);
}

static void net_tcp_ack(struct net_socket *socket)
{
    (void)net_tcp_send_segment(socket, NET_TCP_ACK, socket->tcp.send_next,
                               socket->tcp.receive_next, NULL, 0);
}

static struct net_socket *net_tcp_child(struct net_socket *listener,
                                        struct net_device *device,
                                        uint32_t remote_ipv4,
                                        const uint8_t remote_ipv6[16],
                                        uint16_t remote_port,
                                        uint32_t local_ipv4,
                                        const uint8_t local_ipv6[16],
                                        uint32_t sequence)
{
    struct net_socket *child;
    struct net_socket *tail;

    if (listener->accept_count >= listener->backlog) {
        return NULL;
    }
    child = net_socket_alloc(listener->domain, NET_SOCK_STREAM,
                             NET_IPPROTO_TCP);
    if (child == NULL) {
        return NULL;
    }
    child->bound = true;
    child->connected = true;
    child->local_port = listener->local_port;
    child->local_ipv4 = local_ipv4;
    if (local_ipv6 != NULL) {
        memcpy(child->local_ipv6, local_ipv6, 16u);
    }
    child->remote_port = remote_port;
    child->remote_ipv4 = remote_ipv4;
    if (remote_ipv6 != NULL) {
        memcpy(child->remote_ipv6, remote_ipv6, 16u);
    }
    child->device = device;
    child->listener = listener;
    child->tcp.initial_receive = sequence;
    child->tcp.receive_next = sequence;
    child->tcp.initial_send = net_random();
    child->tcp.send_unacked = child->tcp.initial_send;
    /*
     * Advance past the SYN before transmitting it. Loopback delivery is
     * synchronous, so the peer's ACK can arrive while net_tcp_send_segment()
     * is still running and must already see the expected sequence number.
     */
    child->tcp.send_next = child->tcp.initial_send + 1u;
    child->tcp.send_window = NET_TCP_WINDOW;
    child->state = NET_SOCK_SYN_RECEIVED;
    if (!net_tcp_send_segment(child, NET_TCP_SYN | NET_TCP_ACK,
                              child->tcp.initial_send,
                              child->tcp.receive_next, NULL, 0)) {
        net_socket_unref(child);
        return NULL;
    }
    child->accept_next = NULL;
    if (listener->accept_next == NULL) {
        listener->accept_next = child;
    } else {
        tail = listener->accept_next;
        while (tail->accept_next != NULL) {
            tail = tail->accept_next;
        }
        tail->accept_next = child;
    }
    listener->accept_count++;
    return child;
}

static void net_tcp_handle_ack(struct net_socket *socket, uint32_t ack)
{
    if (ack > socket->tcp.send_unacked && ack <= socket->tcp.send_next) {
        socket->tcp.send_unacked = ack;
        socket->tcp.retries = 0;
        if (socket->tcp.fin_sent && ack == socket->tcp.send_next) {
            socket->tcp.fin_acked = true;
        }
    }
    if (socket->state == NET_SOCK_FIN_WAIT_1 && socket->tcp.fin_acked) {
        socket->state = socket->tcp.fin_received ? NET_SOCK_TIME_WAIT
                                                 : NET_SOCK_FIN_WAIT_2;
    } else if (socket->state == NET_SOCK_LAST_ACK &&
               socket->tcp.fin_acked) {
        socket->state = NET_SOCK_CLOSED;
    }
}

static void net_tcp_receive_fin(struct net_socket *socket)
{
    socket->tcp.fin_received = true;
    socket->peer_closed = true;
    socket->tcp.receive_next++;
    net_tcp_ack(socket);
    switch (socket->state) {
    case NET_SOCK_ESTABLISHED:
        socket->state = NET_SOCK_CLOSE_WAIT;
        break;
    case NET_SOCK_FIN_WAIT_1:
    case NET_SOCK_FIN_WAIT_2:
        socket->state = NET_SOCK_TIME_WAIT;
        break;
    default:
        break;
    }
}

static void net_tcp_input_common(struct net_socket *socket,
                                 struct net_device *device, uint8_t flags,
                                 uint32_t sequence, uint32_t acknowledgement,
                                 const uint8_t *data, size_t length)
{
    uint32_t available;
    size_t copy;

    socket->device = device;
    if ((flags & NET_TCP_RST) != 0) {
        socket->peer_closed = true;
        socket->state = NET_SOCK_CLOSED;
        return;
    }
    if (socket->state == NET_SOCK_SYN_SENT) {
        if ((flags & NET_TCP_SYN) != 0 && (flags & NET_TCP_ACK) != 0) {
            socket->tcp.initial_receive = sequence + 1u;
            socket->tcp.receive_next = sequence + 1u;
            if (acknowledgement > socket->tcp.send_unacked &&
                acknowledgement <= socket->tcp.send_next) {
                socket->tcp.send_unacked = acknowledgement;
            }
            socket->state = NET_SOCK_ESTABLISHED;
            socket->connected = true;
            net_tcp_ack(socket);
        } else if ((flags & NET_TCP_SYN) != 0) {
            uint32_t syn_sequence = socket->tcp.send_next;

            socket->tcp.initial_receive = sequence + 1u;
            socket->tcp.receive_next = sequence + 1u;
            socket->state = NET_SOCK_SYN_RECEIVED;
            socket->tcp.send_next++;
            (void)net_tcp_send_segment(socket, NET_TCP_SYN | NET_TCP_ACK,
                                       syn_sequence,
                                       socket->tcp.receive_next, NULL, 0);
        }
        return;
    }
    if (socket->state == NET_SOCK_SYN_RECEIVED) {
        if ((flags & NET_TCP_ACK) == 0 ||
            acknowledgement != socket->tcp.send_next) {
            return;
        }
        socket->tcp.send_unacked = acknowledgement;
        socket->state = NET_SOCK_ESTABLISHED;
    }
    if ((flags & NET_TCP_ACK) != 0) {
        net_tcp_handle_ack(socket, acknowledgement);
    }
    if (length != 0) {
        if (sequence == socket->tcp.receive_next) {
            available = NET_SOCKET_TCP_RX - socket->tcp_rx_length;
            copy = length < available ? length : available;
            if (copy != 0) {
                uint32_t tail = (socket->tcp_rx_head +
                                 socket->tcp_rx_length) % NET_SOCKET_TCP_RX;
                size_t first = NET_SOCKET_TCP_RX - tail;

                if (first > copy) {
                    first = copy;
                }
                memcpy(&socket->tcp_rx[tail], data, first);
                if (copy > first) {
                    memcpy(socket->tcp_rx, data + first, copy - first);
                }
                socket->tcp_rx_length += (uint32_t)copy;
                socket->tcp.receive_next += (uint32_t)copy;
            }
        }
        net_tcp_ack(socket);
    }
    if ((flags & NET_TCP_FIN) != 0) {
        if (sequence + (uint32_t)length == socket->tcp.receive_next) {
            net_tcp_receive_fin(socket);
        }
    }
}

void net_tcp_input4(struct net_device *device, uint32_t source,
                    uint32_t destination, const uint8_t *payload,
                    size_t length)
{
    const struct net_tcp_header *header;
    struct net_socket *socket;
    uint8_t flags;
    uint8_t data_offset;
    uint16_t source_port;
    uint16_t destination_port;
    uint32_t sequence;
    uint32_t acknowledgement;
    uint32_t sum;
    struct net_stats *stats = net_stats_internal();

    if (device == NULL || payload == NULL || length < NET_TCP_HEADER) {
        stats->tcp_bad++;
        stats->rx_malformed++;
        return;
    }
    header = (const struct net_tcp_header *)payload;
    data_offset = (uint8_t)((header->data_offset >> 4) * 4u);
    if (data_offset < NET_TCP_HEADER || data_offset > length) {
        stats->tcp_bad++;
        return;
    }
    sum = net_checksum_pseudo4(source, destination, NET_IPPROTO_TCP,
                               (uint16_t)length, 0);
    sum = net_checksum_add(sum, payload, length);
    if (net_checksum_finish(sum) != 0) {
        stats->tcp_bad++;
        return;
    }
    source_port = net_ntohs(header->source_port);
    destination_port = net_ntohs(header->destination_port);
    sequence = net_ntohl(header->sequence);
    acknowledgement = net_ntohl(header->acknowledgement);
    flags = header->flags;
    stats->tcp_rx++;

    socket = net_tcp_find4(device->ns, source, destination, source_port,
                           destination_port);
    if (socket == NULL) {
        if ((flags & NET_TCP_RST) == 0) {
            net_tcp_send_reset4(device, source, destination, source_port,
                                destination_port, sequence, acknowledgement);
        }
        stats->tcp_bad++;
        return;
    }
    if (socket->listening) {
        if ((flags & NET_TCP_SYN) != 0 && (flags & NET_TCP_ACK) == 0) {
            struct net_socket *child = socket->accept_next;
            bool duplicate = false;

            while (child != NULL) {
                if (child->remote_port == source_port &&
                    child->remote_ipv4 == source) {
                    duplicate = true;
                    (void)net_tcp_send_segment(
                        child, NET_TCP_SYN | NET_TCP_ACK,
                        child->tcp.initial_send,
                        child->tcp.receive_next, NULL, 0);
                    break;
                }
                child = child->accept_next;
            }
            if (!duplicate) {
                (void)net_tcp_child(socket, device, source, NULL,
                                    source_port, destination, NULL,
                                    sequence + 1u);
            }
        }
        return;
    }
    net_tcp_input_common(socket, device, flags, sequence, acknowledgement,
                         payload + data_offset, length - data_offset);
}

void net_tcp_input6(struct net_device *device, const uint8_t source[16],
                    const uint8_t destination[16], const uint8_t *payload,
                    size_t length)
{
    const struct net_tcp_header *header;
    struct net_socket *socket;
    uint8_t flags;
    uint8_t data_offset;
    uint16_t source_port;
    uint16_t destination_port;
    uint32_t sequence;
    uint32_t acknowledgement;
    uint32_t sum;
    struct net_stats *stats = net_stats_internal();

    if (device == NULL || source == NULL || destination == NULL ||
        payload == NULL || length < NET_TCP_HEADER) {
        stats->tcp_bad++;
        stats->rx_malformed++;
        return;
    }
    header = (const struct net_tcp_header *)payload;
    data_offset = (uint8_t)((header->data_offset >> 4) * 4u);
    if (data_offset < NET_TCP_HEADER || data_offset > length) {
        stats->tcp_bad++;
        return;
    }
    sum = net_checksum_pseudo6(source, destination, NET_IPPROTO_TCP,
                               (uint32_t)length, 0);
    sum = net_checksum_add(sum, payload, length);
    if (net_checksum_finish(sum) != 0) {
        stats->tcp_bad++;
        return;
    }
    source_port = net_ntohs(header->source_port);
    destination_port = net_ntohs(header->destination_port);
    sequence = net_ntohl(header->sequence);
    acknowledgement = net_ntohl(header->acknowledgement);
    flags = header->flags;
    stats->tcp_rx++;

    socket = net_tcp_find6(device->ns, source, destination, source_port,
                           destination_port);
    if (socket == NULL) {
        stats->tcp_bad++;
        return;
    }
    if (socket->listening) {
        if ((flags & NET_TCP_SYN) != 0 && (flags & NET_TCP_ACK) == 0) {
            struct net_socket *child = socket->accept_next;
            bool duplicate = false;

            while (child != NULL) {
                if (child->remote_port == source_port &&
                    memcmp(child->remote_ipv6, source, 16u) == 0) {
                    duplicate = true;
                    (void)net_tcp_send_segment(
                        child, NET_TCP_SYN | NET_TCP_ACK,
                        child->tcp.initial_send,
                        child->tcp.receive_next, NULL, 0);
                    break;
                }
                child = child->accept_next;
            }
            if (!duplicate) {
                (void)net_tcp_child(socket, device, 0, source, source_port, 0,
                                    destination, sequence + 1u);
            }
        }
        return;
    }
    net_tcp_input_common(socket, device, flags, sequence, acknowledgement,
                         payload + data_offset, length - data_offset);
}

int net_tcp_connect(struct net_socket *socket, uint32_t timeout_ms)
{
    uint32_t deadline;
    uint32_t syn_sequence;

    if (socket == NULL || !socket->used || socket->type != NET_SOCK_STREAM) {
        return -1;
    }
    socket->tcp.initial_send = net_random();
    socket->tcp.send_unacked = socket->tcp.initial_send;
    syn_sequence = socket->tcp.initial_send;
    socket->tcp.send_next = syn_sequence + 1u;
    socket->tcp.send_window = NET_TCP_WINDOW;
    socket->tcp.retries = 0;
    socket->state = NET_SOCK_SYN_SENT;
    if (!net_tcp_send_segment(socket, NET_TCP_SYN, syn_sequence, 0, NULL,
                              0)) {
        socket->state = NET_SOCK_CLOSED;
        return -2;
    }
    deadline = net_now_ms() + timeout_ms;
    while ((int32_t)(net_now_ms() - deadline) < 0) {
        net_poll();
        if (socket->state == NET_SOCK_ESTABLISHED) {
            return 0;
        }
        if (socket->state == NET_SOCK_CLOSED) {
            return -3;
        }
        net_tcp_poll_socket(socket, net_now_ms());
        cpu_relax();
    }
    socket->state = NET_SOCK_CLOSED;
    return -4;
}

long net_tcp_send_data(struct net_socket *socket, const void *data,
                       size_t length, uint32_t timeout_ms)
{
    const uint8_t *bytes = data;
    size_t sent = 0;
    uint32_t deadline;

    if (socket == NULL || !socket->used || data == NULL) {
        return -1;
    }
    if (socket->state != NET_SOCK_ESTABLISHED &&
        socket->state != NET_SOCK_CLOSE_WAIT) {
        return -2;
    }
    deadline = net_now_ms() + timeout_ms;
    while (sent < length) {
        size_t chunk = length - sent;
        uint32_t sequence;
        uint32_t target;

        if (chunk > NET_TCP_MSS) {
            chunk = NET_TCP_MSS;
        }
        if (socket->tcp.send_next - socket->tcp.send_unacked + chunk >
            socket->tcp.send_window) {
            net_poll();
            net_tcp_poll_socket(socket, net_now_ms());
            if ((int32_t)(net_now_ms() - deadline) >= 0 ||
                socket->state == NET_SOCK_CLOSED) {
                return sent != 0 ? (long)sent : -3;
            }
            cpu_relax();
            continue;
        }
        sequence = socket->tcp.send_next;
        socket->tcp.send_next += (uint32_t)chunk;
        target = socket->tcp.send_next;
        if (!net_tcp_send_segment(socket, NET_TCP_PSH | NET_TCP_ACK,
                                  sequence, socket->tcp.receive_next,
                                  bytes + sent, chunk)) {
            socket->tcp.send_next = sequence;
            return sent != 0 ? (long)sent : -4;
        }
        while (socket->tcp.send_unacked != target) {
            net_poll();
            if (socket->state == NET_SOCK_CLOSED) {
                return sent != 0 ? (long)sent : -5;
            }
            if ((int32_t)(net_now_ms() - deadline) >= 0) {
                return sent != 0 ? (long)sent : -6;
            }
            net_tcp_poll_socket(socket, net_now_ms());
            cpu_relax();
        }
        sent += chunk;
        socket->tx_bytes += chunk;
    }
    return (long)sent;
}

int net_tcp_close_socket(struct net_socket *socket, uint32_t timeout_ms)
{
    uint32_t deadline;

    if (socket == NULL || !socket->used) {
        return -1;
    }
    if (socket->state == NET_SOCK_CLOSED || socket->state == NET_SOCK_TIME_WAIT) {
        return 0;
    }
    if (socket->state == NET_SOCK_SYN_SENT ||
        socket->state == NET_SOCK_SYN_RECEIVED) {
        socket->state = NET_SOCK_CLOSED;
        return 0;
    }
    if (socket->tcp.fin_sent) {
        deadline = net_now_ms() + timeout_ms;
        while (socket->state != NET_SOCK_CLOSED &&
               socket->state != NET_SOCK_TIME_WAIT &&
               (int32_t)(net_now_ms() - deadline) < 0) {
            net_poll();
            net_tcp_poll_socket(socket, net_now_ms());
            cpu_relax();
        }
        return 0;
    }
    if (socket->state == NET_SOCK_ESTABLISHED) {
        socket->state = NET_SOCK_FIN_WAIT_1;
    } else if (socket->state == NET_SOCK_CLOSE_WAIT) {
        socket->state = NET_SOCK_LAST_ACK;
    } else {
        socket->state = NET_SOCK_CLOSED;
        return 0;
    }
    socket->tcp.fin_sent = true;
    {
        uint32_t fin_sequence = socket->tcp.send_next;

        socket->tcp.send_next++;
        if (!net_tcp_send_segment(socket, NET_TCP_FIN | NET_TCP_ACK,
                                  fin_sequence,
                                  socket->tcp.receive_next, NULL, 0)) {
            socket->tcp.send_next = fin_sequence;
            socket->state = NET_SOCK_CLOSED;
            return -2;
        }
    }
    deadline = net_now_ms() + timeout_ms;
    while (socket->state != NET_SOCK_CLOSED &&
           socket->state != NET_SOCK_TIME_WAIT &&
           (int32_t)(net_now_ms() - deadline) < 0) {
        net_poll();
        net_tcp_poll_socket(socket, net_now_ms());
        cpu_relax();
    }
    if (socket->state == NET_SOCK_TIME_WAIT) {
        socket->state = NET_SOCK_CLOSED;
    }
    return 0;
}

void net_tcp_poll_socket(struct net_socket *socket, uint32_t now_ms)
{
    if (socket == NULL || !socket->used ||
        socket->tcp.send_unacked == socket->tcp.send_next ||
        socket->tcp.last_tx_ms == 0) {
        return;
    }
    if ((int32_t)(now_ms - socket->tcp.last_tx_ms) < 500) {
        return;
    }
    if (socket->tcp.retries >= 5u) {
        net_tcp_abort(socket);
        return;
    }
    socket->tcp.retries++;
    (void)net_tcp_send_segment(socket, socket->tcp.last_flags,
                               socket->tcp.last_sequence,
                               socket->tcp.receive_next,
                               socket->tcp.last_segment,
                               socket->tcp.last_length);
    socket->tcp.last_tx_ms = now_ms;
}

void net_tcp_abort(struct net_socket *socket)
{
    if (socket == NULL || !socket->used) {
        return;
    }
    socket->peer_closed = true;
    socket->state = NET_SOCK_CLOSED;
    socket->tcp.fin_sent = true;
    socket->tcp.fin_acked = true;
}

void net_tcp_cleanup_socket(struct net_socket *socket)
{
    if (socket == NULL) {
        return;
    }
    socket->state = NET_SOCK_CLOSED;
    socket->connected = false;
    socket->listening = false;
    socket->peer_closed = false;
    socket->tcp_rx_head = 0;
    socket->tcp_rx_length = 0;
    socket->tcp.send_unacked = 0;
    socket->tcp.send_next = 0;
    socket->tcp.receive_next = 0;
    socket->tcp.fin_sent = false;
    socket->tcp.fin_received = false;
    socket->tcp.fin_acked = false;
    socket->tcp.retries = 0;
    socket->tcp.last_length = 0;
    socket->tcp.last_tx_ms = 0;
}
