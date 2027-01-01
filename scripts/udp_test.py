"""极简 UDP 探针：验证 Windows 与 WSL2 之间的双向通信。

用法：
    收： python udp_test.py recv <port>
    发： python udp_test.py send <host> <port> <message>
"""

import socket
import sys


def recv(port: int) -> int:
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    sock.bind(("0.0.0.0", port))
    sock.settimeout(20)
    print(f"listening on udp {port} ...", flush=True)
    try:
        data, addr = sock.recvfrom(2048)
    except socket.timeout:
        print("TIMEOUT: no packet received", flush=True)
        return 1
    print(f"RECEIVED {data.decode(errors='replace')!r} from {addr[0]}:{addr[1]}", flush=True)
    sock.sendto(b"pong:" + data, addr)
    print("sent reply", flush=True)
    return 0


def send(host: str, port: int, message: str) -> int:
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.settimeout(10)
    try:
        sock.sendto(message.encode(), (host, port))
    except OSError as err:
        print(f"SEND FAILED: {err}")
        return 1
    print(f"sent {message!r} to {host}:{port}", flush=True)
    try:
        data, addr = sock.recvfrom(2048)
        print(f"REPLY {data.decode(errors='replace')!r} from {addr[0]}:{addr[1]}", flush=True)
        return 0
    except socket.timeout:
        print("NO REPLY (one-way only, or blocked)", flush=True)
        return 2


if __name__ == "__main__":
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(2)
    mode = sys.argv[1]
    if mode == "recv":
        sys.exit(recv(int(sys.argv[2])))
    if mode == "send":
        sys.exit(send(sys.argv[2], int(sys.argv[3]), sys.argv[4]))
    print("unknown mode")
    sys.exit(2)
