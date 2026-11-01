#!/usr/bin/env python3
"""M11 network peer for the QEMU user-mode networking tests.

The guest reaches this process through QEMU slirp at 10.0.2.2.  The peer
provides a TCP echo endpoint, a UDP echo endpoint, and a minimal DNS server.
It also repeatedly probes the guest-forwarded TCP/UDP ports so the guest can
exercise accept()/recvfrom() on a listening socket.
"""

import argparse
import socket
import struct
import threading
import time

TCP_ECHO_PORT = 39001
UDP_ECHO_PORT = 39002
DNS_PORT = 39003
TCP_GUEST_PORT = 39004
UDP_GUEST_PORT = 39005


def log(message: str) -> None:
    print(f"m11-peer: {message}", flush=True)


def tcp_echo_server(stop: threading.Event, port: int) -> None:
    server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind(("127.0.0.1", port))
    server.listen(8)
    server.settimeout(0.5)
    log(f"tcp echo listening on {port}")
    while not stop.is_set():
        try:
            connection, address = server.accept()
        except socket.timeout:
            continue
        except OSError:
            break
        with connection:
            connection.settimeout(2.0)
            log(f"tcp echo connection from {address[0]}:{address[1]}")
            try:
                while True:
                    data = connection.recv(4096)
                    if not data:
                        break
                    connection.sendall(data)
            except OSError:
                pass
    server.close()


def udp_echo_server(stop: threading.Event, port: int) -> None:
    server = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind(("127.0.0.1", port))
    server.settimeout(0.5)
    log(f"udp echo listening on {port}")
    while not stop.is_set():
        try:
            data, address = server.recvfrom(4096)
        except socket.timeout:
            continue
        except OSError:
            break
        log(f"udp echo datagram from {address[0]}:{address[1]} ({len(data)} bytes)")
        try:
            server.sendto(data, address)
        except OSError:
            pass
    server.close()


def dns_skip_name(packet: bytes, offset: int) -> int:
    while offset < len(packet):
        label = packet[offset]
        if label == 0:
            return offset + 1
        if label & 0xC0 == 0xC0:
            return offset + 2
        offset += 1 + label
    raise ValueError("truncated DNS name")


def dns_response(packet: bytes) -> bytes:
    if len(packet) < 12:
        raise ValueError("short DNS packet")
    identifier, flags, questions, _answers, _authority, _additional = (
        struct.unpack("!HHHHHH", packet[:12])
    )
    if questions != 1:
        raise ValueError("unexpected question count")
    offset = dns_skip_name(packet, 12)
    if offset + 4 > len(packet):
        raise ValueError("truncated DNS question")
    query_type, query_class = struct.unpack("!HH", packet[offset : offset + 4])
    question = packet[12 : offset + 4]
    if query_class != 1:
        raise ValueError("unexpected DNS class")
    if query_type == 1:
        answer = bytes((192, 0, 2, 45))
    elif query_type == 28:
        answer = socket.inet_pton(socket.AF_INET6, "2001:db8::45")
    else:
        raise ValueError("unsupported DNS type")
    header = struct.pack("!HHHHHH", identifier, 0x8180, 1, 1, 0, 0)
    record = b"\xc0\x0c" + struct.pack("!HHIH", query_type, 1, 60, len(answer))
    return header + question + record + answer


def dns_server(stop: threading.Event, port: int) -> None:
    server = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind(("127.0.0.1", port))
    server.settimeout(0.5)
    log(f"dns listening on {port}")
    while not stop.is_set():
        try:
            packet, address = server.recvfrom(2048)
        except socket.timeout:
            continue
        except OSError:
            break
        try:
            reply = dns_response(packet)
        except (ValueError, struct.error) as error:
            log(f"dns ignored malformed query: {error}")
            continue
        log(f"dns query from {address[0]}:{address[1]} answered")
        try:
            server.sendto(reply, address)
        except OSError:
            pass
    server.close()


def host_tcp_probe(stop: threading.Event, port: int) -> None:
    while not stop.is_set():
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=0.5) as connection:
                connection.settimeout(1.0)
                connection.sendall(b"host-tcp-m11")
                reply = b""
                while len(reply) < 12:
                    chunk = connection.recv(12 - len(reply))
                    if not chunk:
                        break
                    reply += chunk
                if reply == b"host-tcp-ok!":
                    log("host tcp probe echoed successfully")
        except OSError:
            pass
        stop.wait(0.75)


def host_udp_probe(stop: threading.Event, port: int) -> None:
    probe = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    probe.settimeout(0.75)
    while not stop.is_set():
        try:
            probe.sendto(b"host-udp-m11", ("127.0.0.1", port))
            reply, _address = probe.recvfrom(2048)
            if reply == b"host-udp-ok!":
                log("host udp probe echoed successfully")
        except OSError:
            pass
        stop.wait(0.75)
    probe.close()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--duration", type=float, default=120.0)
    parser.add_argument("--tcp-echo-port", type=int, default=TCP_ECHO_PORT)
    parser.add_argument("--udp-echo-port", type=int, default=UDP_ECHO_PORT)
    parser.add_argument("--dns-port", type=int, default=DNS_PORT)
    parser.add_argument("--tcp-guest-port", type=int, default=TCP_GUEST_PORT)
    parser.add_argument("--udp-guest-port", type=int, default=UDP_GUEST_PORT)
    args = parser.parse_args()

    stop = threading.Event()
    threads = [
        threading.Thread(target=tcp_echo_server, args=(stop, args.tcp_echo_port), daemon=True),
        threading.Thread(target=udp_echo_server, args=(stop, args.udp_echo_port), daemon=True),
        threading.Thread(target=dns_server, args=(stop, args.dns_port), daemon=True),
        threading.Thread(target=host_tcp_probe, args=(stop, args.tcp_guest_port), daemon=True),
        threading.Thread(target=host_udp_probe, args=(stop, args.udp_guest_port), daemon=True),
    ]
    for thread in threads:
        thread.start()
    log("ready")
    deadline = time.monotonic() + args.duration
    try:
        while time.monotonic() < deadline:
            time.sleep(0.2)
    except KeyboardInterrupt:
        pass
    stop.set()
    for thread in threads:
        thread.join(timeout=2.0)
    log("stopped")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
