#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <app.h>
#include <userlib.h>

#define M11_LOOPBACK 0x7F000001u
#define M11_PEER 0x0A000202u
#define M11_TCP_ECHO_PORT 39001u
#define M11_UDP_ECHO_PORT 39002u
#define M11_TCP_SERVER_PORT 39004u
#define M11_UDP_SERVER_PORT 39005u
#define M11_LOOP_UDP_A 39200u
#define M11_LOOP_UDP_B 39201u
#define M11_LOOP_TCP 39202u
#define M11_FORK_PORT 39203u

/* Keep a writable .bss segment so the user linker emits its RW PT_LOAD. */
static volatile uint32_t m11_data_anchor;

static uint16_t net16(uint16_t value)
{
    return (uint16_t)((value << 8) | (value >> 8));
}

static uint32_t net32(uint32_t value)
{
    return ((value & 0x000000FFu) << 24) | ((value & 0x0000FF00u) << 8) |
           ((value & 0x00FF0000u) >> 8) | ((value & 0xFF000000u) >> 24);
}

static size_t string_length(const char *text)
{
    size_t length = 0;

    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static long write_string(const char *text)
{
    return user_write(UAPI_STDOUT_FILENO, text, string_length(text));
}

static void make_address(struct uapi_sockaddr_in *address, uint32_t ipv4,
                         uint16_t port)
{
    uint32_t index;

    for (index = 0; index < sizeof(*address); index++) {
        ((uint8_t *)address)[index] = 0;
    }
    address->family = UAPI_AF_INET;
    address->port = net16(port);
    address->address = net32(ipv4);
}

static bool recv_exact(int fd, void *buffer, size_t length)
{
    uint8_t *bytes = buffer;
    size_t done = 0;

    while (done < length) {
        long result = user_recv(fd, bytes + done, length - done, 0);

        if (result <= 0) {
            return false;
        }
        done += (size_t)result;
    }
    return true;
}

static int test_udp_loopback(void)
{
    struct uapi_sockaddr_in address_a;
    struct uapi_sockaddr_in address_b;
    struct uapi_sockaddr_in source;
    uint32_t source_length = sizeof(source);
    uint8_t buffer[32];
    int socket_a;
    int socket_b;
    long result;

    socket_a = user_socket(UAPI_AF_INET, UAPI_SOCK_DGRAM, 0);
    socket_b = user_socket(UAPI_AF_INET, UAPI_SOCK_DGRAM, 0);
    if (socket_a < 0 || socket_b < 0) {
        return 10;
    }
    make_address(&address_a, M11_LOOPBACK, M11_LOOP_UDP_A);
    make_address(&address_b, M11_LOOPBACK, M11_LOOP_UDP_B);
    if (user_bind(socket_a, (const struct uapi_sockaddr *)&address_a,
                  sizeof(address_a)) != 0 ||
        user_bind(socket_b, (const struct uapi_sockaddr *)&address_b,
                  sizeof(address_b)) != 0) {
        return 11;
    }
    result = user_sendto(socket_a, "udp-loop-m11", 12u, 0,
                         (const struct uapi_sockaddr *)&address_b,
                         sizeof(address_b));
    if (result != 12) {
        return 12;
    }
    result = user_recvfrom(socket_b, buffer, sizeof(buffer), 0,
                           (struct uapi_sockaddr *)&source, &source_length);
    if (result != 12 || buffer[0] != 'u' || buffer[11] != '1') {
        return 13;
    }
    if (source.family != UAPI_AF_INET || net16(source.port) != M11_LOOP_UDP_A ||
        net32(source.address) != M11_LOOPBACK) {
        return 14;
    }
    result = user_sendto(socket_b, "udp-reply-m11", 13u, 0,
                         (const struct uapi_sockaddr *)&source, source_length);
    if (result != 13) {
        return 15;
    }
    result = user_recvfrom(socket_a, buffer, sizeof(buffer), 0, NULL, NULL);
    if (result != 13 || buffer[0] != 'u' || buffer[12] != '1') {
        return 16;
    }
    if (user_close(socket_a) != 0 || user_close(socket_b) != 0) {
        return 17;
    }
    return 0;
}

static int test_tcp_loopback(void)
{
    struct uapi_sockaddr_in address;
    uint8_t buffer[32];
    int listener;
    int client;
    int accepted;
    long result;

    listener = user_socket(UAPI_AF_INET, UAPI_SOCK_STREAM, 0);
    client = user_socket(UAPI_AF_INET, UAPI_SOCK_STREAM, 0);
    if (listener < 0 || client < 0) {
        return 20;
    }
    make_address(&address, M11_LOOPBACK, M11_LOOP_TCP);
    if (user_bind(listener, (const struct uapi_sockaddr *)&address,
                  sizeof(address)) != 0 ||
        user_listen(listener, 2) != 0) {
        return 21;
    }
    if (user_connect(client, (const struct uapi_sockaddr *)&address,
                     sizeof(address)) != 0) {
        return 22;
    }
    accepted = user_accept(listener, NULL, NULL);
    if (accepted < 0) {
        return 23;
    }
    result = user_send(client, "tcp-loop-m11", 12u, 0);
    if (result != 12 || !recv_exact(accepted, buffer, 12u) ||
        buffer[0] != 't' || buffer[11] != '1') {
        return 24;
    }
    result = user_send(accepted, "tcp-reply-m11", 13u, 0);
    if (result != 13 || !recv_exact(client, buffer, 13u) ||
        buffer[0] != 't' || buffer[12] != '1') {
        return 25;
    }
    if (user_close(accepted) != 0 || user_close(client) != 0 ||
        user_close(listener) != 0) {
        return 26;
    }
    return 0;
}

static int test_live_udp(void)
{
    struct uapi_sockaddr_in peer;
    struct uapi_sockaddr_in source;
    uint32_t source_length = sizeof(source);
    uint8_t buffer[32];
    int socket;
    long result;

    socket = user_socket(UAPI_AF_INET, UAPI_SOCK_DGRAM, 0);
    if (socket < 0) {
        return 30;
    }
    make_address(&peer, M11_PEER, M11_UDP_ECHO_PORT);
    result = user_sendto(socket, "udp-live-m11", 12u, 0,
                         (const struct uapi_sockaddr *)&peer, sizeof(peer));
    if (result != 12) {
        return 31;
    }
    result = user_recvfrom(socket, buffer, sizeof(buffer), 0,
                           (struct uapi_sockaddr *)&source, &source_length);
    if (result != 12 || buffer[0] != 'u' || buffer[11] != '1' ||
        net16(source.port) != M11_UDP_ECHO_PORT) {
        return 32;
    }
    if (user_close(socket) != 0) {
        return 33;
    }
    return 0;
}

static int test_live_tcp(void)
{
    struct uapi_sockaddr_in peer;
    uint8_t buffer[32];
    int socket;
    long result;

    socket = user_socket(UAPI_AF_INET, UAPI_SOCK_STREAM, 0);
    if (socket < 0) {
        return 40;
    }
    make_address(&peer, M11_PEER, M11_TCP_ECHO_PORT);
    if (user_connect(socket, (const struct uapi_sockaddr *)&peer,
                     sizeof(peer)) != 0) {
        return 41;
    }
    result = user_send(socket, "tcp-live-m11", 12u, 0);
    if (result != 12 || !recv_exact(socket, buffer, 12u) ||
        buffer[0] != 't' || buffer[11] != '1') {
        return 42;
    }
    if (user_close(socket) != 0) {
        return 43;
    }
    return 0;
}

static int test_tcp_server(void)
{
    struct uapi_sockaddr_in address;
    uint8_t buffer[32];
    int listener;
    int client;
    long result;

    listener = user_socket(UAPI_AF_INET, UAPI_SOCK_STREAM, 0);
    if (listener < 0) {
        return 50;
    }
    make_address(&address, 0, M11_TCP_SERVER_PORT);
    if (user_bind(listener, (const struct uapi_sockaddr *)&address,
                  sizeof(address)) != 0 ||
        user_listen(listener, 2) != 0) {
        return 51;
    }
    client = user_accept(listener, NULL, NULL);
    if (client < 0) {
        return 52;
    }
    if (!recv_exact(client, buffer, 12u) || buffer[0] != 'h' ||
        buffer[11] != '1') {
        return 53;
    }
    result = user_send(client, "host-tcp-ok!", 12u, 0);
    if (result != 12) {
        return 54;
    }
    if (user_close(client) != 0 || user_close(listener) != 0) {
        return 55;
    }
    return 0;
}

static int test_udp_server(void)
{
    struct uapi_sockaddr_in address;
    struct uapi_sockaddr_in source;
    uint32_t source_length = sizeof(source);
    uint8_t buffer[32];
    int socket;
    long result;

    socket = user_socket(UAPI_AF_INET, UAPI_SOCK_DGRAM, 0);
    if (socket < 0) {
        return 60;
    }
    make_address(&address, 0, M11_UDP_SERVER_PORT);
    if (user_bind(socket, (const struct uapi_sockaddr *)&address,
                  sizeof(address)) != 0) {
        return 61;
    }
    result = user_recvfrom(socket, buffer, sizeof(buffer), 0,
                           (struct uapi_sockaddr *)&source, &source_length);
    if (result != 12 || buffer[0] != 'h' || buffer[11] != '1') {
        return 62;
    }
    result = user_sendto(socket, "host-udp-ok!", 12u, 0,
                         (const struct uapi_sockaddr *)&source, source_length);
    if (result != 12) {
        return 63;
    }
    if (user_close(socket) != 0) {
        return 64;
    }
    return 0;
}

static int test_fork_socket(void)
{
    struct uapi_sockaddr_in address;
    struct uapi_sockaddr_in sender_address;
    uint8_t buffer[16];
    int socket;
    int sender;
    long result;
    long pid;
    int status = -1;

    socket = user_socket(UAPI_AF_INET, UAPI_SOCK_DGRAM, 0);
    if (socket < 0) {
        return 70;
    }
    make_address(&address, M11_LOOPBACK, M11_FORK_PORT);
    if (user_bind(socket, (const struct uapi_sockaddr *)&address,
                  sizeof(address)) != 0) {
        return 71;
    }
    pid = user_fork();
    if (pid < 0) {
        return 72;
    }
    if (pid == 0) {
        (void)user_close(socket);
        user_exit(0);
    }
    if (user_waitpid(pid, &status, 0) != pid || status != 0) {
        return 73;
    }
    sender = user_socket(UAPI_AF_INET, UAPI_SOCK_DGRAM, 0);
    if (sender < 0) {
        return 74;
    }
    make_address(&sender_address, M11_LOOPBACK, 0);
    result = user_sendto(sender, "fork-socket-m11", 15u, 0,
                         (const struct uapi_sockaddr *)&address,
                         sizeof(address));
    if (result != 15) {
        return 75;
    }
    result = user_recvfrom(socket, buffer, sizeof(buffer), 0, NULL, NULL);
    if (result != 15 || buffer[0] != 'f' || buffer[14] != '1') {
        return 76;
    }
    if (user_close(sender) != 0 || user_close(socket) != 0) {
        return 77;
    }
    return 0;
}

static int test_invalid_calls(void)
{
    struct uapi_sockaddr_in address;

    if (user_socket(99, UAPI_SOCK_DGRAM, 0) != -UAPI_EAFNOSUPPORT) {
        return 80;
    }
    if (user_socket(UAPI_AF_INET, 99, 0) != -UAPI_EPROTONOSUPPORT) {
        return 81;
    }
    if (user_bind(99, NULL, 0) != -UAPI_EBADF) {
        return 82;
    }
    make_address(&address, M11_LOOPBACK, 0);
    if (user_connect(99, (const struct uapi_sockaddr *)&address,
                     sizeof(address)) != -UAPI_EBADF) {
        return 83;
    }
    if (user_listen(99, 1) != -UAPI_EBADF) {
        return 84;
    }
    if (user_accept(99, NULL, NULL) != -UAPI_EBADF) {
        return 85;
    }
    if (user_send(99, "x", 1u, 0) != -UAPI_EBADF) {
        return 86;
    }
    if (user_recv(99, &address, sizeof(address), 0) != -UAPI_EBADF) {
        return 87;
    }
    return 0;
}

int user_main(long argc, char **argv)
{
    int result;

    m11_data_anchor = (uint32_t)argc + 1u;
    (void)argv;
    result = test_udp_loopback();
    if (result == 0) {
        result = test_tcp_loopback();
    }
    if (result == 0) {
        result = test_live_udp();
    }
    if (result == 0) {
        result = test_live_tcp();
    }
    if (result == 0) {
        result = test_tcp_server();
    }
    if (result == 0) {
        result = test_udp_server();
    }
    if (result == 0) {
        result = test_fork_socket();
    }
    if (result == 0) {
        result = test_invalid_calls();
    }
    if (result != 0) {
        return result;
    }
    if (write_string("m11test: ring 3 socket checks passed\n") < 0) {
        return 90;
    }
    return 0;
}
