"""Windows 侧测试监听器：收桥接脚本发的位姿帧，打印前几帧。

用法：
    .venv\\Scripts\\python.exe scripts\\ue_pose_listener.py
"""

import json
import socket
import sys

PORT = 15500


def main():
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    sock.bind(("0.0.0.0", PORT))
    sock.settimeout(20)
    print(f"listening on udp {PORT} ...", flush=True)

    n = 0
    while n < 5:
        try:
            data, addr = sock.recvfrom(4096)
        except socket.timeout:
            print("TIMEOUT waiting for pose", flush=True)
            return 1
        frame = json.loads(data.decode("utf-8"))
        print(f"{n}: from {addr[0]}  {frame}", flush=True)
        n += 1

    print("ok", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
