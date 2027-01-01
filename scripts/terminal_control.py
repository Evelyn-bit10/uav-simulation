#!/usr/bin/env python3
"""终端命令行控制 PX4 —— 通过 px4_bridge.py 的 UDP 15501（和 UE 按钮同一条路）。

用法（在 WSL 里运行，需要 px4_bridge.py 和 PX4 已在跑）：
    /root/diancisium-sitl/flight-env/bin/python /mnt/d/UAV_simulation/scripts/terminal_control.py
    也可以一次性：terminal_control.py takeoff 2

命令：
    takeoff [高度]     起飞，默认 2 m
    hover              悬停（退出 Offboard）
    land               降落
    forward [m] / back [m] / left [m] / right [m] / up [m] / down [m]
                       相对当前位置平移（前 = 北 / UE 的 -Y），默认 5 m
    vel f r d y        连续速度：前(m/s) 右(m/s) 下(m/s) 偏航(deg/s)
    stop               停止速度控制（悬停）
    help               显示说明
    quit               退出
"""

import json
import socket
import sys

BRIDGE_ADDR = ("127.0.0.1", 15501)


def send(msg):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.sendto(json.dumps(msg).encode("utf-8"), BRIDGE_ADDR)
    sock.close()
    print("  ->", json.dumps(msg))


def usage():
    print(__doc__)


def handle(cmd, args):
    """返回 True 表示退出。"""
    try:
        if cmd == "takeoff":
            send({"cmd": "takeoff", "height": float(args[0]) if args else 2.0})
        elif cmd == "hover":
            send({"cmd": "hover"})
        elif cmd == "land":
            send({"cmd": "land"})
        elif cmd in ("forward", "back", "left", "right", "up", "down"):
            d = float(args[0]) if args else 5.0
            dx = {"left": -d, "right": d}.get(cmd, 0.0) * 100.0
            dy = {"forward": -d, "back": d}.get(cmd, 0.0) * 100.0
            dz = {"up": d, "down": -d}.get(cmd, 0.0) * 100.0
            send({"cmd": "move", "dx": dx, "dy": dy, "dz": dz})
        elif cmd == "vel":
            if len(args) < 4:
                print("  用法: vel f r d y")
                return False
            f, r, d, y = map(float, args[:4])
            send({"cmd": "vel", "f": f, "r": r, "d": d, "y": y})
        elif cmd == "stop":
            send({"cmd": "vel_stop"})
        elif cmd in ("quit", "exit", "q"):
            return True
        elif cmd in ("help", "?"):
            usage()
        else:
            print("  未知命令，输入 help 查看说明")
    except ValueError:
        print("  参数错误：需要数字")
    return False


def main():
    if len(sys.argv) > 1:
        handle(sys.argv[1].lower(), sys.argv[2:])
        return 0
    usage()
    print("输入命令，quit 退出")
    while True:
        try:
            line = input("px4> ").strip()
        except (EOFError, KeyboardInterrupt):
            print()
            break
        if not line:
            continue
        parts = line.split()
        if handle(parts[0].lower(), parts[1:]):
            break
    return 0


if __name__ == "__main__":
    sys.exit(main())
