#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/e1000.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m11_tests.h>
#include <kernel/module.h>
#include <kernel/net.h>
#include <kernel/net_internal.h>
#include <kernel/net_pbuf.h>
#include <kernel/net_proto.h>
#include <kernel/net_socket.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>

#define M11_USER_WAIT_SECONDS 30u

static struct net_device *m11_find_driver(const char *driver)
{
    for (uint32_t i = 0; i < net_device_count(); i++) {
        struct net_device *device = net_device_at(i);

        if (device != NULL && strcmp(device->driver, driver) == 0) {
            return device;
        }
    }
    return NULL;
}

static void m11_sockaddr4(struct net_addr *address, uint32_t ipv4,
                          uint16_t port)
{
    memset(address, 0, sizeof(*address));
    address->family = NET_AF_INET;
    address->ipv4 = ipv4;
    address->port = port;
}

static void m11_sockaddr6(struct net_addr *address, const uint8_t ipv6[16],
                          uint16_t port)
{
    memset(address, 0, sizeof(*address));
    address->family = NET_AF_INET6;
    memcpy(address->ipv6, ipv6, 16u);
    address->port = port;
}

static bool m11_recv_exact(struct net_socket *socket, uint8_t *buffer,
                           size_t length, uint32_t timeout_ms)
{
    size_t done = 0;

    while (done < length) {
        long result = net_socket_recv(socket, buffer + done, length - done, 0,
                                      timeout_ms);

        if (result <= 0) {
            return false;
        }
        done += (size_t)result;
    }
    return true;
}

static uint32_t m11_xorshift(uint32_t *state)
{
    uint32_t value = *state;

    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    *state = value;
    return value;
}

void m11_test_pbuf(void)
{
    struct net_pbuf *buffers[NET_PBUF_COUNT];
    struct net_pbuf *buffer;
    uint8_t payload[32];

    net_pbuf_init();
    KTEST_ASSERT(net_pbuf_allocated() == 0);
    for (uint32_t i = 0; i < NET_PBUF_COUNT; i++) {
        buffers[i] = net_pbuf_alloc();
        KTEST_ASSERT(buffers[i] != NULL);
    }
    KTEST_ASSERT(net_pbuf_alloc() == NULL);
    KTEST_ASSERT(net_pbuf_allocated() == NET_PBUF_COUNT);
    KTEST_ASSERT(net_pbuf_high_watermark() == NET_PBUF_COUNT);

    for (uint32_t i = 0; i < sizeof(payload); i++) {
        payload[i] = (uint8_t)(i * 11u + 3u);
    }
    buffer = buffers[0];
    KTEST_ASSERT(net_pbuf_put(buffer, payload, sizeof(payload)));
    KTEST_ASSERT(net_pbuf_length(buffer) == sizeof(payload));
    KTEST_ASSERT(memcmp(net_pbuf_data(buffer), payload, sizeof(payload)) == 0);
    KTEST_ASSERT(net_pbuf_push(buffer, payload, 8u));
    KTEST_ASSERT(net_pbuf_length(buffer) == sizeof(payload) + 8u);
    KTEST_ASSERT(net_pbuf_pull(buffer, 8u) != NULL);
    KTEST_ASSERT(net_pbuf_length(buffer) == sizeof(payload));
    KTEST_ASSERT(!net_pbuf_pull(buffer, NET_PBUF_SIZE));

    net_pbuf_ref(buffer);
    net_pbuf_unref(buffer);
    KTEST_ASSERT(buffer->used);
    net_pbuf_unref(buffer);
    KTEST_ASSERT(!buffer->used);
    KTEST_ASSERT(net_pbuf_allocated() == NET_PBUF_COUNT - 1u);
    for (uint32_t i = 1; i < NET_PBUF_COUNT; i++) {
        net_pbuf_unref(buffers[i]);
    }
    KTEST_ASSERT(net_pbuf_allocated() == 0);
    pr_info("m11: pbuf pool=%u high_watermark=%u", NET_PBUF_COUNT,
            (unsigned int)net_pbuf_high_watermark());
}

void m11_test_checksum(void)
{
    uint8_t header[20] = {
        0x45, 0x00, 0x00, 0x3C, 0x12, 0x34, 0x40, 0x00, 0x40, 0x06,
        0x00, 0x00, 0x0A, 0x00, 0x02, 0x0F, 0x0A, 0x00, 0x02, 0x02,
    };
    uint16_t checksum;
    uint32_t sum;

    checksum = net_checksum(header, sizeof(header), 0);
    header[10] = (uint8_t)(checksum >> 8);
    header[11] = (uint8_t)checksum;
    KTEST_ASSERT(net_checksum(header, sizeof(header), 0) == 0);
    KTEST_ASSERT(net_checksum("\0\0", 2u, 0) == 0xFFFFu);

    sum = net_checksum_pseudo4(net_ipv4(10, 0, 2, 15),
                               net_ipv4(10, 0, 2, 2), NET_IPPROTO_UDP, 16u,
                               0);
    sum = net_checksum_add(sum, header, 8u);
    KTEST_ASSERT(net_checksum_finish(sum) != 0xFFFFu);
    pr_info("m11: checksums verified ipv4=0x%04x pseudo=0x%04x",
            (unsigned int)checksum,
            (unsigned int)net_checksum_finish(sum));
}

void m11_test_stack_init(void)
{
    struct net_device *virtio;
    struct net_device *e1000;

    KTEST_ASSERT(net_init());
    KTEST_ASSERT(net_device_count() >= 2);
    KTEST_ASSERT(net_find_device("lo") != NULL);
    virtio = m11_find_driver("virtio-net");
    e1000 = m11_find_driver("e1000");
    KTEST_ASSERT(virtio != NULL);
    KTEST_ASSERT(e1000 != NULL);
    KTEST_ASSERT(e1000_device_count() >= 1);
    KTEST_ASSERT(e1000->mac[0] != 0 || e1000->mac[1] != 0);
    KTEST_ASSERT(net_route_count() >= 2);
    KTEST_ASSERT(net_pbuf_allocated() == 0);
    pr_info("m11: stack devices=%u routes=%u virtio=%s e1000=%s",
            (unsigned int)net_device_count(),
            (unsigned int)net_route_count(), virtio->name, e1000->name);
}

void m11_test_loopback(void)
{
    struct net_socket *udp_a;
    struct net_socket *udp_b;
    struct net_socket *listener;
    struct net_socket *client;
    struct net_socket *accepted;
    struct net_addr address_a;
    struct net_addr address_b;
    struct net_addr source;
    uint32_t rtt = 0;
    uint8_t buffer[64];

    KTEST_ASSERT(net_ping4(NET_IPV4_LOOPBACK, 0x1234u, 7u, 1000u, &rtt) == 0);
    KTEST_ASSERT(rtt > 0);

    udp_a = net_socket_alloc(NET_AF_INET, NET_SOCK_DGRAM, NET_IPPROTO_UDP);
    udp_b = net_socket_alloc(NET_AF_INET, NET_SOCK_DGRAM, NET_IPPROTO_UDP);
    KTEST_ASSERT(udp_a != NULL);
    KTEST_ASSERT(udp_b != NULL);
    m11_sockaddr4(&address_a, NET_IPV4_LOOPBACK, 39200u);
    m11_sockaddr4(&address_b, NET_IPV4_LOOPBACK, 39201u);
    KTEST_ASSERT(net_socket_bind(udp_a, &address_a) == 0);
    KTEST_ASSERT(net_socket_bind(udp_b, &address_b) == 0);
    KTEST_ASSERT(net_socket_sendto(udp_a, "udp-loop", 8u, 0, &address_b,
                                   1000u) == 8);
    memset(buffer, 0, sizeof(buffer));
    memset(&source, 0, sizeof(source));
    KTEST_ASSERT(net_socket_recvfrom(udp_b, buffer, sizeof(buffer), 0,
                                     &source, 1000u) == 8);
    KTEST_ASSERT(memcmp(buffer, "udp-loop", 8u) == 0);
    KTEST_ASSERT(source.port == 39200u);
    KTEST_ASSERT(source.ipv4 == NET_IPV4_LOOPBACK);
    KTEST_ASSERT(net_socket_sendto(udp_b, "udp-reply", 9u, 0, &source,
                                   1000u) == 9);
    KTEST_ASSERT(net_socket_recvfrom(udp_a, buffer, sizeof(buffer), 0, NULL,
                                     1000u) == 9);
    KTEST_ASSERT(memcmp(buffer, "udp-reply", 9u) == 0);
    KTEST_ASSERT(net_socket_close(udp_a) == 0);
    KTEST_ASSERT(net_socket_close(udp_b) == 0);

    listener = net_socket_alloc(NET_AF_INET, NET_SOCK_STREAM, NET_IPPROTO_TCP);
    client = net_socket_alloc(NET_AF_INET, NET_SOCK_STREAM, NET_IPPROTO_TCP);
    KTEST_ASSERT(listener != NULL);
    KTEST_ASSERT(client != NULL);
    m11_sockaddr4(&address_a, NET_IPV4_LOOPBACK, 39202u);
    KTEST_ASSERT(net_socket_bind(listener, &address_a) == 0);
    KTEST_ASSERT(net_socket_listen(listener, 2u) == 0);
    KTEST_ASSERT(net_socket_connect(client, &address_a) == 0);
    accepted = net_socket_accept(listener, 1000u);
    KTEST_ASSERT(accepted != NULL);
    KTEST_ASSERT(net_socket_send(client, "tcp-loop", 8u, 0, 1000u) == 8);
    KTEST_ASSERT(net_socket_recv(accepted, buffer, sizeof(buffer), 0, 1000u) ==
                 8);
    KTEST_ASSERT(memcmp(buffer, "tcp-loop", 8u) == 0);
    KTEST_ASSERT(net_socket_send(accepted, "tcp-reply", 9u, 0, 1000u) == 9);
    KTEST_ASSERT(net_socket_recv(client, buffer, sizeof(buffer), 0, 1000u) ==
                 9);
    KTEST_ASSERT(memcmp(buffer, "tcp-reply", 9u) == 0);
    KTEST_ASSERT(net_socket_close(accepted) == 0);
    KTEST_ASSERT(net_socket_close(client) == 0);
    KTEST_ASSERT(net_socket_close(listener) == 0);
    pr_info("m11: loopback icmp/udp/tcp paths verified");
}

void m11_test_ipv6(void)
{
    static const uint8_t loopback6[16] = {0, 0, 0, 0, 0, 0, 0, 0,
                                          0, 0, 0, 0, 0, 0, 0, 1};
    struct net_socket *udp_a;
    struct net_socket *udp_b;
    struct net_socket *listener;
    struct net_socket *client;
    struct net_socket *accepted;
    struct net_addr address_a;
    struct net_addr address_b;
    struct net_addr source;
    uint32_t rtt = 0;
    uint8_t buffer[64];

    KTEST_ASSERT(net_ping6(loopback6, 0x5678u, 9u, 1000u, &rtt) == 0);
    KTEST_ASSERT(rtt > 0);

    udp_a = net_socket_alloc(NET_AF_INET6, NET_SOCK_DGRAM, NET_IPPROTO_UDP);
    udp_b = net_socket_alloc(NET_AF_INET6, NET_SOCK_DGRAM, NET_IPPROTO_UDP);
    KTEST_ASSERT(udp_a != NULL);
    KTEST_ASSERT(udp_b != NULL);
    m11_sockaddr6(&address_a, loopback6, 39210u);
    m11_sockaddr6(&address_b, loopback6, 39211u);
    KTEST_ASSERT(net_socket_bind(udp_a, &address_a) == 0);
    KTEST_ASSERT(net_socket_bind(udp_b, &address_b) == 0);
    KTEST_ASSERT(net_socket_sendto(udp_a, "udp6-loop", 9u, 0, &address_b,
                                   1000u) == 9);
    memset(buffer, 0, sizeof(buffer));
    memset(&source, 0, sizeof(source));
    KTEST_ASSERT(net_socket_recvfrom(udp_b, buffer, sizeof(buffer), 0,
                                     &source, 1000u) == 9);
    KTEST_ASSERT(memcmp(buffer, "udp6-loop", 9u) == 0);
    KTEST_ASSERT(source.family == NET_AF_INET6);
    KTEST_ASSERT(source.port == 39210u);
    KTEST_ASSERT(memcmp(source.ipv6, loopback6, 16u) == 0);
    KTEST_ASSERT(net_socket_sendto(udp_b, "udp6-reply", 10u, 0, &source,
                                   1000u) == 10);
    KTEST_ASSERT(net_socket_recvfrom(udp_a, buffer, sizeof(buffer), 0, NULL,
                                     1000u) == 10);
    KTEST_ASSERT(memcmp(buffer, "udp6-reply", 10u) == 0);
    KTEST_ASSERT(net_socket_close(udp_a) == 0);
    KTEST_ASSERT(net_socket_close(udp_b) == 0);

    listener = net_socket_alloc(NET_AF_INET6, NET_SOCK_STREAM, NET_IPPROTO_TCP);
    client = net_socket_alloc(NET_AF_INET6, NET_SOCK_STREAM, NET_IPPROTO_TCP);
    KTEST_ASSERT(listener != NULL);
    KTEST_ASSERT(client != NULL);
    m11_sockaddr6(&address_a, loopback6, 39212u);
    KTEST_ASSERT(net_socket_bind(listener, &address_a) == 0);
    KTEST_ASSERT(net_socket_listen(listener, 2u) == 0);
    KTEST_ASSERT(net_socket_connect(client, &address_a) == 0);
    accepted = net_socket_accept(listener, 1000u);
    KTEST_ASSERT(accepted != NULL);
    KTEST_ASSERT(net_socket_send(client, "tcp6-loop", 9u, 0, 1000u) == 9);
    KTEST_ASSERT(net_socket_recv(accepted, buffer, sizeof(buffer), 0, 1000u) ==
                 9);
    KTEST_ASSERT(memcmp(buffer, "tcp6-loop", 9u) == 0);
    KTEST_ASSERT(net_socket_send(accepted, "tcp6-reply", 10u, 0, 1000u) ==
                 10);
    KTEST_ASSERT(net_socket_recv(client, buffer, sizeof(buffer), 0, 1000u) ==
                 10);
    KTEST_ASSERT(memcmp(buffer, "tcp6-reply", 10u) == 0);
    KTEST_ASSERT(net_socket_close(accepted) == 0);
    KTEST_ASSERT(net_socket_close(client) == 0);
    KTEST_ASSERT(net_socket_close(listener) == 0);
    pr_info("m11: ipv6 icmp/udp/tcp loopback paths verified");
}

void m11_test_arp_fuzz(void)
{
    struct net_device *device = m11_find_driver("e1000");
    struct net_stats before = *net_get_stats();
    uint8_t frame[NET_FRAME_MAX];
    uint32_t allocated = net_pbuf_allocated();
    uint32_t sockets = net_socket_count();
    uint32_t seed = 0x13579BDFu;

    KTEST_ASSERT(device != NULL);
    memset(frame, 0, sizeof(frame));
    net_input(device, frame, 8u);
    memcpy(frame, device->mac, 6u);
    frame[12] = 0x08;
    frame[13] = 0x06;
    net_input(device, frame, NET_ETH_HEADER + 10u);
    frame[12] = 0x08;
    frame[13] = 0x00;
    frame[14] = 0x45;
    net_input(device, frame, NET_ETH_HEADER + 10u);
    frame[12] = 0x86;
    frame[13] = 0xDD;
    net_input(device, frame, NET_ETH_HEADER + 10u);
    net_udp_input4(device, 1u, 2u, frame, 4u);
    net_tcp_input4(device, 1u, 2u, frame, 4u);
    net_input(device, frame, NET_FRAME_MAX + 1u);

    /*
     * Deterministic frame fuzzing: random lengths and payloads with a valid
     * destination MAC and rotating EtherTypes. Every parser must reject the
     * garbage without leaking a packet buffer or a socket.
     */
    for (uint32_t iteration = 0; iteration < 256u; iteration++) {
        size_t length = NET_ETH_HEADER +
                        (m11_xorshift(&seed) %
                         (NET_FRAME_MAX - NET_ETH_HEADER + 1u));

        for (size_t i = 0; i < length; i++) {
            frame[i] = (uint8_t)m11_xorshift(&seed);
        }
        memcpy(frame, device->mac, 6u);
        switch (iteration % 5u) {
        case 0:
            frame[12] = 0x08;
            frame[13] = 0x00;
            break;
        case 1:
            frame[12] = 0x86;
            frame[13] = 0xDD;
            break;
        case 2:
            frame[12] = 0x08;
            frame[13] = 0x06;
            break;
        case 3:
            frame[12] = 0x81;
            frame[13] = 0x00;
            break;
        default:
            break;
        }
        net_input(device, frame, length);
    }
    net_arp_cache_flush();

    KTEST_ASSERT(net_get_stats()->rx_packets > before.rx_packets);
    KTEST_ASSERT(net_get_stats()->rx_malformed > before.rx_malformed);
    KTEST_ASSERT(net_get_stats()->arp_drops > before.arp_drops);
    KTEST_ASSERT(net_get_stats()->ipv4_bad > before.ipv4_bad);
    KTEST_ASSERT(net_get_stats()->ipv6_bad > before.ipv6_bad);
    KTEST_ASSERT(net_get_stats()->udp_bad > before.udp_bad);
    KTEST_ASSERT(net_get_stats()->tcp_bad > before.tcp_bad);
    KTEST_ASSERT(net_pbuf_allocated() == allocated);
    KTEST_ASSERT(net_socket_count() == sockets);
    pr_info("m11: fuzz 256 frames rejected malformed=%llu arp_drops=%llu",
            (unsigned long long)net_get_stats()->rx_malformed,
            (unsigned long long)net_get_stats()->arp_drops);
}

void m11_test_dhcp(void)
{
    struct net_device *device = m11_find_driver("e1000");
    uint32_t rtt = 0;

    KTEST_ASSERT(device != NULL);
    net_set_default_device(device);
#if CONFIG_COVERAGE
    /*
     * Trace-pc instrumentation makes the first DISCOVER race the slirp DHCP
     * service startup. The client does not retransmit, so give the coverage
     * cell a bounded set of fresh transactions instead of one 10 s attempt.
     */
    {
        int dhcp_status = -1;

        for (uint32_t attempt = 0; attempt < 5u; attempt++) {
            dhcp_status = net_dhcp_acquire(device, 2000u);
            if (dhcp_status == 0) {
                break;
            }
        }
        KTEST_ASSERT(dhcp_status == 0);
    }
#else
    KTEST_ASSERT(net_dhcp_acquire(device, 10000u) == 0);
#endif
    KTEST_ASSERT(device->configured4);
    KTEST_ASSERT(device->ipv4_address != 0);
    KTEST_ASSERT(device->ipv4_netmask == net_ipv4(255, 255, 255, 0));
    KTEST_ASSERT(device->ipv4_gateway == net_ipv4(10, 0, 2, 2));
    KTEST_ASSERT(net_get_stats()->dhcp_tx >= 2u);
    KTEST_ASSERT(net_get_stats()->dhcp_rx >= 2u);
    KTEST_ASSERT(net_ping4(net_ipv4(10, 0, 2, 2), 0x2201u, 1u, 2000u,
                           &rtt) == 0);
    pr_info("m11: dhcp %s address=%u.%u.%u.%u gateway=%u.%u.%u.%u rtt=%u us",
            device->name,
            (unsigned int)(device->ipv4_address >> 24),
            (unsigned int)((device->ipv4_address >> 16) & 0xFFu),
            (unsigned int)((device->ipv4_address >> 8) & 0xFFu),
            (unsigned int)(device->ipv4_address & 0xFFu),
            (unsigned int)(device->ipv4_gateway >> 24),
            (unsigned int)((device->ipv4_gateway >> 16) & 0xFFu),
            (unsigned int)((device->ipv4_gateway >> 8) & 0xFFu),
            (unsigned int)(device->ipv4_gateway & 0xFFu), (unsigned int)rtt);
}

void m11_test_routing(void)
{
    static const uint8_t loopback6[16] = {0, 0, 0, 0, 0, 0, 0, 0,
                                          0, 0, 0, 0, 0, 0, 0, 1};
    struct net_device *device = m11_find_driver("e1000");
    struct net_device *route = NULL;
    struct net_device *arp_device = NULL;
    uint8_t mac[6];
    uint8_t next_hop6[16];
    uint32_t next_hop = 0;

    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(device->configured4);
    KTEST_ASSERT(net_route_lookup4(net_ipv4(10, 0, 2, 2), &route, &next_hop));
    KTEST_ASSERT(route == device);
    KTEST_ASSERT(next_hop == net_ipv4(10, 0, 2, 2));
    KTEST_ASSERT(net_route_lookup4(net_ipv4(192, 0, 2, 45), &route,
                                   &next_hop));
    KTEST_ASSERT(route == device);
    KTEST_ASSERT(next_hop == net_ipv4(10, 0, 2, 2));

    KTEST_ASSERT(net_route_add4(net_ipv4(192, 0, 2, 0),
                                net_ipv4(255, 255, 255, 0), 0, device));
    KTEST_ASSERT(net_route_lookup4(net_ipv4(192, 0, 2, 45), &route,
                                   &next_hop));
    KTEST_ASSERT(route == device);
    KTEST_ASSERT(next_hop == net_ipv4(192, 0, 2, 45));
    KTEST_ASSERT(net_route_remove4(net_ipv4(192, 0, 2, 0),
                                   net_ipv4(255, 255, 255, 0), device));
    KTEST_ASSERT(net_route_lookup4(net_ipv4(192, 0, 2, 45), &route,
                                   &next_hop));
    KTEST_ASSERT(next_hop == net_ipv4(10, 0, 2, 2));

    KTEST_ASSERT(net_route_lookup6(loopback6, &route, next_hop6));
    KTEST_ASSERT(route == net_find_device("lo"));
    KTEST_ASSERT(memcmp(next_hop6, loopback6, 16u) == 0);

    KTEST_ASSERT(net_arp_cache_count() > 0);
    KTEST_ASSERT(net_arp_cache_lookup(net_ipv4(10, 0, 2, 2), mac,
                                      &arp_device));
    KTEST_ASSERT(arp_device == device);
    KTEST_ASSERT((mac[0] & 1u) == 0);
    net_arp_cache_flush();
    KTEST_ASSERT(net_arp_cache_count() == 0);
    KTEST_ASSERT(net_arp_resolve(device, net_ipv4(10, 0, 2, 2), mac, 2000u));
    KTEST_ASSERT((mac[0] & 1u) == 0);
    KTEST_ASSERT(net_arp_cache_lookup(net_ipv4(10, 0, 2, 2), NULL,
                                      &arp_device));
    KTEST_ASSERT(arp_device == device);
    pr_info("m11: routing longest-prefix and arp cache/resolve verified");
}

void m11_test_live_sockets(void)
{
    struct net_device *device = m11_find_driver("e1000");
    struct net_socket *socket;
    struct net_addr server;
    struct net_addr source;
    uint8_t buffer[64];
    uint64_t udp_rx;
    uint64_t tcp_rx;

    KTEST_ASSERT(device != NULL);
    KTEST_ASSERT(device->configured4);
    net_set_default_device(device);
    udp_rx = net_get_stats()->udp_rx;
    socket = net_socket_alloc(NET_AF_INET, NET_SOCK_DGRAM, NET_IPPROTO_UDP);
    KTEST_ASSERT(socket != NULL);
    m11_sockaddr4(&server, net_ipv4(10, 0, 2, 2), 39002u);
    KTEST_ASSERT(net_socket_sendto(socket, "udp-live-m11", 12u, 0, &server,
                                   3000u) == 12);
    memset(buffer, 0, sizeof(buffer));
    KTEST_ASSERT(net_socket_recvfrom(socket, buffer, sizeof(buffer), 0,
                                     &source, 3000u) == 12);
    KTEST_ASSERT(memcmp(buffer, "udp-live-m11", 12u) == 0);
    KTEST_ASSERT(source.port == 39002u);
    KTEST_ASSERT(source.ipv4 == net_ipv4(10, 0, 2, 2));
    KTEST_ASSERT(net_get_stats()->udp_rx > udp_rx);
    KTEST_ASSERT(net_socket_close(socket) == 0);

    tcp_rx = net_get_stats()->tcp_rx;
    socket = net_socket_alloc(NET_AF_INET, NET_SOCK_STREAM, NET_IPPROTO_TCP);
    KTEST_ASSERT(socket != NULL);
    m11_sockaddr4(&server, net_ipv4(10, 0, 2, 2), 39001u);
    KTEST_ASSERT(net_socket_connect(socket, &server) == 0);
    KTEST_ASSERT(socket->state == NET_SOCK_ESTABLISHED);
    KTEST_ASSERT(net_socket_send(socket, "tcp-live-m11", 12u, 0, 3000u) == 12);
    memset(buffer, 0, sizeof(buffer));
    KTEST_ASSERT(net_socket_recv(socket, buffer, sizeof(buffer), 0, 3000u) ==
                 12);
    KTEST_ASSERT(memcmp(buffer, "tcp-live-m11", 12u) == 0);
    KTEST_ASSERT(net_get_stats()->tcp_rx > tcp_rx);
    KTEST_ASSERT(net_socket_close(socket) == 0);
    pr_info("m11: live udp/tcp echo verified through e1000");
}

void m11_test_dns(void)
{
    static const uint8_t expected6[16] = {0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0,
                                          0, 0, 0, 0, 0, 0, 0, 0x45};
    uint32_t address = 0;
    uint8_t address6[16];

    KTEST_ASSERT(net_dns_resolve4("m11.test", net_ipv4(10, 0, 2, 2), 39003u,
                                  &address, 3000u) == 0);
    KTEST_ASSERT(address == net_ipv4(192, 0, 2, 45));
    KTEST_ASSERT(net_dns_resolve6("m11.test", net_ipv4(10, 0, 2, 2), 39003u,
                                  address6, 3000u) == 0);
    KTEST_ASSERT(memcmp(address6, expected6, 16u) == 0);
    KTEST_ASSERT(net_get_stats()->dns_tx >= 2u);
    KTEST_ASSERT(net_get_stats()->dns_rx >= 2u);
    pr_info("m11: dns A=%u.%u.%u.%u AAAA=2001:db8::45",
            (unsigned int)(address >> 24),
            (unsigned int)((address >> 16) & 0xFFu),
            (unsigned int)((address >> 8) & 0xFFu),
            (unsigned int)(address & 0xFFu));
}

void m11_test_hostfwd(void)
{
    struct net_socket *server;
    struct net_socket *client;
    struct net_addr address;
    struct net_addr source;
    uint8_t buffer[64];

    server = net_socket_alloc(NET_AF_INET, NET_SOCK_STREAM, NET_IPPROTO_TCP);
    KTEST_ASSERT(server != NULL);
    m11_sockaddr4(&address, 0, 39004u);
    KTEST_ASSERT(net_socket_bind(server, &address) == 0);
    KTEST_ASSERT(net_socket_listen(server, 2u) == 0);
    client = net_socket_accept(server, 8000u);
    KTEST_ASSERT(client != NULL);
    memset(buffer, 0, sizeof(buffer));
    KTEST_ASSERT(net_socket_recv(client, buffer, sizeof(buffer), 0, 3000u) ==
                 12);
    KTEST_ASSERT(memcmp(buffer, "host-tcp-m11", 12u) == 0);
    KTEST_ASSERT(net_socket_send(client, "host-tcp-ok!", 12u, 0, 3000u) == 12);
    KTEST_ASSERT(net_socket_close(client) == 0);
    KTEST_ASSERT(net_socket_close(server) == 0);

    server = net_socket_alloc(NET_AF_INET, NET_SOCK_DGRAM, NET_IPPROTO_UDP);
    KTEST_ASSERT(server != NULL);
    m11_sockaddr4(&address, 0, 39005u);
    KTEST_ASSERT(net_socket_bind(server, &address) == 0);
    memset(buffer, 0, sizeof(buffer));
    memset(&source, 0, sizeof(source));
    KTEST_ASSERT(net_socket_recvfrom(server, buffer, sizeof(buffer), 0,
                                     &source, 8000u) == 12);
    KTEST_ASSERT(memcmp(buffer, "host-udp-m11", 12u) == 0);
    KTEST_ASSERT(net_socket_sendto(server, "host-udp-ok!", 12u, 0, &source,
                                   3000u) == 12);
    KTEST_ASSERT(net_socket_close(server) == 0);
    pr_info("m11: host-forwarded tcp/udp server paths verified");
}

void m11_test_stress(void)
{
    struct net_socket *sockets[NET_MAX_SOCKETS];
    struct net_socket *udp_a;
    struct net_socket *udp_b;
    struct net_socket *listener;
    struct net_socket *client;
    struct net_socket *accepted;
    struct net_addr address_a;
    struct net_addr address_b;
    uint8_t buffer[4096];
    uint8_t received[4096];

    KTEST_ASSERT(net_socket_count() == 0);
    for (uint32_t i = 0; i < NET_MAX_SOCKETS; i++) {
        sockets[i] = net_socket_alloc(NET_AF_INET, NET_SOCK_DGRAM,
                                      NET_IPPROTO_UDP);
        KTEST_ASSERT(sockets[i] != NULL);
    }
    KTEST_ASSERT(net_socket_count() == NET_MAX_SOCKETS);
    KTEST_ASSERT(net_socket_alloc(NET_AF_INET, NET_SOCK_DGRAM,
                                  NET_IPPROTO_UDP) == NULL);
    for (uint32_t i = 0; i < NET_MAX_SOCKETS; i++) {
        net_socket_unref(sockets[i]);
    }
    KTEST_ASSERT(net_socket_count() == 0);

    udp_a = net_socket_alloc(NET_AF_INET, NET_SOCK_DGRAM, NET_IPPROTO_UDP);
    udp_b = net_socket_alloc(NET_AF_INET, NET_SOCK_DGRAM, NET_IPPROTO_UDP);
    KTEST_ASSERT(udp_a != NULL);
    KTEST_ASSERT(udp_b != NULL);
    m11_sockaddr4(&address_a, NET_IPV4_LOOPBACK, 39220u);
    m11_sockaddr4(&address_b, NET_IPV4_LOOPBACK, 39221u);
    KTEST_ASSERT(net_socket_bind(udp_a, &address_a) == 0);
    KTEST_ASSERT(net_socket_bind(udp_b, &address_b) == 0);
    for (uint32_t datagram = 0; datagram < 32u; datagram++) {
        for (uint32_t i = 0; i < 64u; i++) {
            buffer[i] = (uint8_t)(datagram * 7u + i);
        }
        KTEST_ASSERT(net_socket_sendto(udp_a, buffer, 64u, 0, &address_b,
                                       1000u) == 64);
        memset(received, 0, sizeof(received));
        KTEST_ASSERT(net_socket_recvfrom(udp_b, received, 64u, 0, NULL,
                                         1000u) == 64);
        KTEST_ASSERT(memcmp(received, buffer, 64u) == 0);
    }
    KTEST_ASSERT(net_socket_close(udp_a) == 0);
    KTEST_ASSERT(net_socket_close(udp_b) == 0);

    listener = net_socket_alloc(NET_AF_INET, NET_SOCK_STREAM, NET_IPPROTO_TCP);
    client = net_socket_alloc(NET_AF_INET, NET_SOCK_STREAM, NET_IPPROTO_TCP);
    KTEST_ASSERT(listener != NULL);
    KTEST_ASSERT(client != NULL);
    m11_sockaddr4(&address_a, NET_IPV4_LOOPBACK, 39222u);
    KTEST_ASSERT(net_socket_bind(listener, &address_a) == 0);
    KTEST_ASSERT(net_socket_listen(listener, 2u) == 0);
    KTEST_ASSERT(net_socket_connect(client, &address_a) == 0);
    accepted = net_socket_accept(listener, 1000u);
    KTEST_ASSERT(accepted != NULL);
    for (uint32_t i = 0; i < sizeof(buffer); i++) {
        buffer[i] = (uint8_t)(i * 13u + 5u);
    }
    KTEST_ASSERT(net_socket_send(client, buffer, sizeof(buffer), 0, 5000u) ==
                 (long)sizeof(buffer));
    KTEST_ASSERT(m11_recv_exact(accepted, received, sizeof(received), 5000u));
    KTEST_ASSERT(memcmp(received, buffer, sizeof(buffer)) == 0);
    KTEST_ASSERT(net_socket_send(accepted, buffer, 2048u, 0, 5000u) == 2048);
    KTEST_ASSERT(m11_recv_exact(client, received, 2048u, 5000u));
    KTEST_ASSERT(memcmp(received, buffer, 2048u) == 0);
    KTEST_ASSERT(net_socket_close(accepted) == 0);
    KTEST_ASSERT(net_socket_close(client) == 0);
    KTEST_ASSERT(net_socket_close(listener) == 0);
    pr_info("m11: socket exhaustion and 4 KiB tcp stream stress verified");
}

void m11_test_syscall_table(void)
{
    KTEST_ASSERT(UAPI_SYSCALL_M11_MAX == UAPI_SYS_RECV);
    KTEST_ASSERT(UAPI_SYSCALL_MAX >= UAPI_SYSCALL_M11_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M7_MAX == UAPI_SYS_UMOUNT);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SOCKET), "socket") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_BIND), "bind") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_CONNECT), "connect") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_LISTEN), "listen") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_ACCEPT), "accept") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SENDTO), "sendto") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_RECVFROM), "recvfrom") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_SEND), "send") == 0);
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_RECV), "recv") == 0);
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(syscall_name(UAPI_SYSCALL_MAX + 1u) == NULL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYSCALL_MAX + 1u, 0, 0, 0, 0, 0, 0) ==
                 -UAPI_ENOSYS);
    pr_info("m11: syscall ABI extended to %u calls", (unsigned int)syscall_count());
}

void m11_test_user_program(void)
{
    const struct kernel_module *module = module_get(4);
    const struct syscall_stats *stats;
    struct syscall_stats before = *syscall_get_stats();
    static struct user_process process;
    const char *error = NULL;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->data != NULL);
    KTEST_ASSERT(module->size != 0);
    KTEST_ASSERT(user_process_load_module_index(&process, 4, "/m11test",
                                                &error));
    KTEST_ASSERT(error == NULL);
    KTEST_ASSERT(user_process_start(&process));
    KTEST_ASSERT(user_process_wait(&process, M11_USER_WAIT_SECONDS));
    KTEST_ASSERT(process.exit_status == 0);
    stats = syscall_get_stats();
    KTEST_ASSERT(stats->sockets > before.sockets);
    KTEST_ASSERT(stats->binds > before.binds);
    KTEST_ASSERT(stats->connects > before.connects);
    KTEST_ASSERT(stats->listens > before.listens);
    KTEST_ASSERT(stats->accepts > before.accepts);
    KTEST_ASSERT(stats->sendtos > before.sendtos);
    KTEST_ASSERT(stats->recvfroms > before.recvfroms);
    KTEST_ASSERT(stats->sends > before.sends);
    KTEST_ASSERT(stats->recvs > before.recvs);
    KTEST_ASSERT(net_socket_count() == 0);
    pr_info("m11: ring-3 socket program pid=%d sockets=%llu sends=%llu recvs=%llu",
            process.pid, (unsigned long long)stats->sockets,
            (unsigned long long)stats->sends,
            (unsigned long long)stats->recvs);
    user_process_destroy(&process);
}
