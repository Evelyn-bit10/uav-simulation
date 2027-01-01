#!/usr/bin/env python3
"""向 px4_bridge.py 发送指令（UDP 127.0.0.1:15501，在 WSL 里运行）。

用法（WSL）：
    python3 send_cmd.py takeoff 2
    python3 send_cmd.py hover
    python3 send_cmd.py goto 500 0 200     # dx 东(cm)  dy(UE的Y=北的负)  dz 上(cm)
    python3 send_cmd.py land
"""

import json
import socket
import sys


def main():
    args = sys.argv[1:]
    if not args:
        print(__doc__)
        return 2

    cmd = args[0]
    msg = {"cmd": cmd}

    if cmd == "takeoff":
        msg["height"] = float(args[1]) if len(args) > 1 else 2.0
    elif cmd == "goto":
        if len(args) < 4:
            print("usage: send_cmd.py goto dx dy dz")
            return 2
        msg["dx"] = float(args[1])
        msg["dy"] = float(args[2])
        msg["dz"] = float(args[3])

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.sendto(json.dumps(msg).encode("utf-8"), ("127.0.0.1", 15501))
    print("sent:", msg)
    return 0


if __name__ == "__main__":
    sys.exit(main())
