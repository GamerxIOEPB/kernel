#ifndef KERNEL_NET_SOCKET_H
#define KERNEL_NET_SOCKET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/net.h>

#define NET_MAX_SOCKETS 32u
#define NET_SOCKET_RX_DATAGRAMS 4u
#define NET_SOCKET_TCP_RX 8192u
#define NET_TCP_MSS 1400u
#define NET_TCP_WINDOW 8192u
#define NET_EPHEMERAL_FIRST 49152u
#define NET_EPHEMERAL_LAST 65535u

#define NET_MSG_DONTWAIT 0x40u

enum net_socket_state {
    NET_SOCK_CLOSED = 0,
    NET_SOCK_BOUND,
    NET_SOCK_LISTENING,
    NET_SOCK_SYN_SENT,
    NET_SOCK_SYN_RECEIVED,
    NET_SOCK_ESTABLISHED,
    NET_SOCK_FIN_WAIT_1,
    NET_SOCK_FIN_WAIT_2,
    NET_SOCK_CLOSE_WAIT,
    NET_SOCK_LAST_ACK,
    NET_SOCK_TIME_WAIT
};

struct net_datagram {
    uint16_t length;
    uint16_t reserved;
    uint32_t source_ipv4;
    uint16_t source_port;
    uint16_t reserved2;
    uint8_t source_ipv6[16];
    uint8_t data[NET_MTU];
};

struct net_tcp_state {
    uint32_t send_unacked;
    uint32_t send_next;
    uint32_t send_window;
    uint32_t receive_next;
    uint32_t initial_send;
    uint32_t initial_receive;
    uint16_t remote_port;
    uint32_t remote_ipv4;
    uint8_t remote_ipv6[16];
    uint8_t last_flags;
    uint8_t retries;
    bool fin_sent;
    bool fin_received;
    bool fin_acked;
    uint32_t last_sequence;
    uint16_t last_length;
    uint8_t last_segment[NET_MTU];
    uint32_t last_tx_ms;
};

struct net_socket {
    bool used;
    struct net_namespace *ns;
    uint8_t domain;
    uint8_t type;
    uint8_t protocol;
    uint8_t state;
    int refcount;
    int owner_pid;

    bool bound;
    bool connected;
    bool listening;
    bool peer_closed;
    bool nonblocking;
    bool closed;

    uint16_t local_port;
    uint32_t local_ipv4;
    uint8_t local_ipv6[16];
    uint16_t remote_port;
    uint32_t remote_ipv4;
    uint8_t remote_ipv6[16];

    struct net_device *device;
    struct net_socket *listener;
    struct net_socket *accept_next;
    uint32_t backlog;
    uint32_t accept_count;

    uint16_t rx_head;
    uint16_t rx_tail;
    uint16_t rx_count;
    struct net_datagram rx[NET_SOCKET_RX_DATAGRAMS];

    uint8_t tcp_rx[NET_SOCKET_TCP_RX];
    uint32_t tcp_rx_head;
    uint32_t tcp_rx_length;
    struct net_tcp_state tcp;

    uint64_t tx_bytes;
    uint64_t rx_bytes;
};

struct net_socket *net_socket_alloc(uint8_t domain, uint8_t type,
                                    uint8_t protocol);
void net_socket_ref(struct net_socket *socket);
void net_socket_unref(struct net_socket *socket);
int net_socket_bind(struct net_socket *socket, const struct net_addr *address);
int net_socket_connect(struct net_socket *socket,
                       const struct net_addr *address);
int net_socket_listen(struct net_socket *socket, uint32_t backlog);
struct net_socket *net_socket_accept(struct net_socket *socket,
                                     uint32_t timeout_ms);
long net_socket_sendto(struct net_socket *socket, const void *data,
                       size_t length, uint32_t flags,
                       const struct net_addr *destination,
                       uint32_t timeout_ms);
long net_socket_recvfrom(struct net_socket *socket, void *buffer,
                         size_t capacity, uint32_t flags,
                         struct net_addr *source, uint32_t timeout_ms);
long net_socket_send(struct net_socket *socket, const void *data,
                     size_t length, uint32_t flags, uint32_t timeout_ms);
long net_socket_recv(struct net_socket *socket, void *buffer, size_t capacity,
                     uint32_t flags, uint32_t timeout_ms);
int net_socket_close(struct net_socket *socket);
uint32_t net_socket_count(void);
struct net_socket *net_socket_at(uint32_t index);
uint32_t net_socket_count_in_ns(struct net_namespace *ns);
struct net_socket *net_socket_at_in_ns(struct net_namespace *ns,
                                       uint32_t index);
void net_socket_release_ns(struct net_namespace *ns);
const char *net_socket_state_name(uint8_t state);

#endif /* KERNEL_NET_SOCKET_H */
