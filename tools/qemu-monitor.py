#!/usr/bin/env python3
"""Small QEMU HMP monitor client used by the cross-platform test harness.

Subcommands:
  free-port
      Bind an ephemeral loopback TCP port and print it.
  command <endpoint> <command...>
      Connect to `unix:/path` or `tcp:host:port`, retrying while QEMU starts
      the monitor, send one human-monitor command, and wait briefly for the
      prompt/response. Exits 0 once the command was sent to a live monitor.
"""

import socket
import sys
import time

CONNECT_TIMEOUT = 15.0
READ_TIMEOUT = 2.0


def parse_endpoint(endpoint):
    if endpoint.startswith("unix:"):
        path = endpoint[len("unix:"):]
        if not path:
            raise ValueError("missing unix socket path")
        return "unix", path
    if endpoint.startswith("tcp:"):
        rest = endpoint[len("tcp:"):]
        host, separator, port_text = rest.rpartition(":")
        if not separator or not port_text:
            raise ValueError(f"invalid tcp endpoint: {endpoint}")
        host = host or "127.0.0.1"
        return "tcp", (host, int(port_text))
    raise ValueError(f"unsupported monitor endpoint: {endpoint}")


def connect(endpoint, timeout=CONNECT_TIMEOUT):
    kind, target = parse_endpoint(endpoint)
    deadline = time.monotonic() + timeout
    last_error = None
    while True:
        sock = None
        try:
            if kind == "unix":
                if not hasattr(socket, "AF_UNIX"):
                    raise OSError("unix sockets are unavailable on this host")
                sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                sock.settimeout(1.0)
                sock.connect(target)
            else:
                host, port = target
                sock = socket.create_connection((host, port), timeout=1.0)
            sock.settimeout(READ_TIMEOUT)
            return sock
        except OSError as error:
            last_error = error
            if sock is not None:
                try:
                    sock.close()
                except OSError:
                    pass
            if time.monotonic() >= deadline:
                raise OSError(f"monitor connection failed: {last_error}") from error
            time.sleep(0.05)


def drain_initial(sock):
    sock.settimeout(0.05)
    try:
        sock.recv(4096)
    except (socket.timeout, OSError):
        pass


def send_command(sock, command):
    payload = (command + "\n").encode("utf-8")
    sock.sendall(payload)
    received = bytearray()
    deadline = time.monotonic() + READ_TIMEOUT
    while time.monotonic() < deadline:
        remaining = max(0.01, deadline - time.monotonic())
        sock.settimeout(min(remaining, 0.2))
        try:
            chunk = sock.recv(4096)
        except socket.timeout:
            continue
        except OSError:
            break
        if not chunk:
            break
        received.extend(chunk)
        if received.endswith(b"(qemu) "):
            break
    return bytes(received).decode("utf-8", errors="replace")


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def main(argv):
    if len(argv) < 2:
        print(
            "usage: qemu-monitor.py free-port | command <endpoint> <command...>",
            file=sys.stderr,
        )
        return 2
    if argv[1] == "free-port" and len(argv) == 2:
        print(free_port())
        return 0
    if argv[1] == "command" and len(argv) >= 4:
        endpoint = argv[2]
        command = " ".join(argv[3:])
        try:
            sock = connect(endpoint)
        except OSError as error:
            print(f"qemu-monitor: {error}", file=sys.stderr)
            return 1
        try:
            drain_initial(sock)
            response = send_command(sock, command)
            if response:
                sys.stdout.write(response)
        except OSError as error:
            print(f"qemu-monitor: {error}", file=sys.stderr)
            return 1
        finally:
            sock.close()
        return 0
    print(
        "usage: qemu-monitor.py free-port | command <endpoint> <command...>",
        file=sys.stderr,
    )
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
