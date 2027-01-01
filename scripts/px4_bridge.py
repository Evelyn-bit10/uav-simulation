#!/usr/bin/env python3
"""PX4 -> UE 位姿桥接（在 WSL 里运行）。

读取 PX4 遥测（MAVSDK），转成相对起飞点的 UE 场景厘米坐标，
以 25 Hz 通过 UDP 发给 Windows（供 UE 插件接收）。
同时监听 Windows 发来的 JSON 指令（takeoff / land / hover / goto），
通过 MAVSDK 执行到 PX4。

用法（WSL，用 flight-env）：
    /root/diancisium-sitl/flight-env/bin/python px4_bridge.py
    # 可选参数
    --host 172.25.64.1 --pose-port 15500 --cmd-port 15501

帧格式（JSON, UTF-8）：
  位姿帧 WSL->UE，25Hz：
    {"t": 12.3, "seq": 5, "dx": 120.0, "dy": -30.0, "dz": 200.0,
     "yaw": 8.0, "mode": "HOLD", "battery": 85}
    dx/dy/dz：UE 场景厘米，相对起飞点；yaw：PX4 航向（度，0=北，顺时针）
  指令帧 UE->WSL：
    {"cmd": "takeoff", "height": 2.0}
    {"cmd": "land"}
    {"cmd": "hover"}
    {"cmd": "goto", "dx": 100, "dy": 0, "dz": 200}
"""

import argparse
import asyncio
import json
import socket
import time

from mavsdk import System
from mavsdk.offboard import PositionNedYaw, VelocityBodyYawspeed

PX4_ADDRESS = "udpin://127.0.0.1:14540"
RATE_HZ = 25


class State:
    def __init__(self):
        self.position = None
        self.yaw = 0.0
        self.mode = "UNKNOWN"
        self.battery = None
        self.base = None  # 第一次读到的位置，作为 UE 原点
        self.offboard_active = False
        self.route_task = None


def nd_to_ue_cm(pos, base):
    """NED(米) -> UE 场景(cm)：X=100E, Y=-100N, Z=-100D。"""
    e = pos.east_m - base.east_m
    n = pos.north_m - base.north_m
    d = pos.down_m - base.down_m
    return 100.0 * e, -100.0 * n, -100.0 * d


async def telemetry_task(drone, state):
    async for pv in drone.telemetry.position_velocity_ned():
        state.position = pv.position
        if state.base is None:
            state.base = pv.position


async def euler_task(drone, state):
    async for e in drone.telemetry.attitude_euler():
        state.yaw = e.yaw_deg


async def mode_task(drone, state):
    async for mode in drone.telemetry.flight_mode():
        state.mode = str(mode).split(".")[-1]


async def battery_task(drone, state):
    async for b in drone.telemetry.battery():
        p = b.remaining_percent
        state.battery = round(p * 100) if p is not None and p <= 1.0 else round(p or 0)


async def send_loop(state, host, port):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    seq = 0
    while True:
        if state.position is not None and state.base is not None:
            dx, dy, dz = nd_to_ue_cm(state.position, state.base)
            frame = {
                "t": round(time.time(), 3),
                "seq": seq,
                "dx": round(dx, 1),
                "dy": round(dy, 1),
                "dz": round(dz, 1),
                "yaw": round(state.yaw, 1),
                "mode": state.mode,
                "battery": state.battery,
            }
            try:
                sock.sendto(json.dumps(frame, ensure_ascii=False).encode("utf-8"), (host, port))
            except OSError:
                pass
            seq += 1
        await asyncio.sleep(1.0 / RATE_HZ)


async def fly_route(drone, state, points):
    """逐点执行 Offboard 位置目标：points = [[dx,dy,dz], ...]（UE cm，相对起飞点）。"""
    print(f"[route] start, {len(points)} points", flush=True)
    try:
        for i, p in enumerate(points):
            dx, dy, dz = float(p[0]), float(p[1]), float(p[2])
            n = state.base.north_m - dy / 100.0
            e = state.base.east_m + dx / 100.0
            d = state.base.down_m - dz / 100.0
            print(f"[route] {i + 1}/{len(points)} -> N={n:.2f} E={e:.2f} D={d:.2f}", flush=True)
            await drone.offboard.set_position_ned(PositionNedYaw(n, e, d, state.yaw))
            if not state.offboard_active:
                await drone.offboard.start()
                state.offboard_active = True
            for _ in range(300):
                await asyncio.sleep(0.1)
                pos = state.position
                if pos is None:
                    continue
                dist = ((pos.north_m - n) ** 2 + (pos.east_m - e) ** 2 + (pos.down_m - d) ** 2) ** 0.5
                if dist < 0.3:
                    break
            else:
                print(f"[route] timeout at point {i + 1}", flush=True)
        print("[route] done, holding", flush=True)
    except asyncio.CancelledError:
        print("[route] cancelled", flush=True)
        raise
    except Exception as err:  # noqa: BLE001
        print(f"[route] failed: {err}", flush=True)
    finally:
        try:
            await drone.offboard.stop()
        except Exception:
            pass
        state.offboard_active = False


async def handle_command(drone, state, msg):
    cmd = msg.get("cmd")
    print(f"[cmd] {msg}", flush=True)
    try:
        if cmd == "takeoff":
            height = float(msg.get("height", 2.0))
            await drone.action.set_takeoff_altitude(height)
            await drone.action.arm()
            await drone.action.takeoff()
        elif cmd == "land":
            await drone.action.land()
        elif cmd == "hover":
            # Hold 模式下什么都不做就是悬停；若在 Offboard 则退出回去
            try:
                await drone.offboard.stop()
            except Exception:
                pass
        elif cmd == "goto":
            if state.base is None or state.position is None:
                print("[cmd] goto ignored: no position yet", flush=True)
                return
            # UE(cm) -> NED(m)：north = -dy/100, east = dx/100, down = -dz/100
            target_n = state.base.north_m - float(msg["dy"]) / 100.0
            target_e = state.base.east_m + float(msg["dx"]) / 100.0
            target_d = state.base.down_m - float(msg["dz"]) / 100.0
            yaw = float(msg.get("yaw", state.yaw))
            await drone.offboard.set_position_ned(PositionNedYaw(target_n, target_e, target_d, yaw))
            await drone.offboard.start()
        elif cmd == "move":
            if state.position is None:
                print("[cmd] move ignored: no position yet", flush=True)
                return
            cur = state.position
            # 相对当前位置移动：dx 东、dy = -北、dz 上（UE cm）
            target_n = cur.north_m - float(msg["dy"]) / 100.0
            target_e = cur.east_m + float(msg["dx"]) / 100.0
            target_d = cur.down_m - float(msg["dz"]) / 100.0
            yaw = float(msg.get("yaw", state.yaw))
            await drone.offboard.set_position_ned(PositionNedYaw(target_n, target_e, target_d, yaw))
            await drone.offboard.start()
        elif cmd == "vel":
            # 连续速度控制（手动摇杆）：f 前向 m/s, r 右 m/s, d 下 m/s, y 偏航 deg/s
            f = float(msg.get("f", 0.0))
            r = float(msg.get("r", 0.0))
            d = float(msg.get("d", 0.0))
            y = float(msg.get("y", 0.0))
            await drone.offboard.set_velocity_body(VelocityBodyYawspeed(f, r, d, y))
            if not state.offboard_active:
                await drone.offboard.start()
                state.offboard_active = True
        elif cmd == "vel_stop":
            try:
                await drone.offboard.stop()
            except Exception:
                pass
            state.offboard_active = False
        elif cmd == "route":
            pts = msg.get("points") or []
            if not pts or state.base is None:
                print("[cmd] route ignored: no points or no position", flush=True)
                return
            if state.route_task and not state.route_task.done():
                state.route_task.cancel()
            state.route_task = asyncio.create_task(fly_route(drone, state, pts))
        elif cmd == "route_stop":
            if state.route_task and not state.route_task.done():
                state.route_task.cancel()
            try:
                await drone.offboard.stop()
            except Exception:
                pass
            state.offboard_active = False
        else:
            print(f"[cmd] unknown: {cmd}", flush=True)
    except Exception as err:  # noqa: BLE001
        print(f"[cmd] failed: {err}", flush=True)


class CmdProtocol(asyncio.DatagramProtocol):
    def __init__(self, handler):
        self.handler = handler

    def datagram_received(self, data, addr):
        try:
            msg = json.loads(data.decode("utf-8"))
        except Exception:
            print(f"[cmd] bad json from {addr}", flush=True)
            return
        asyncio.create_task(self.handler(msg))


def parse_args():
    p = argparse.ArgumentParser()
    p.add_argument("--host", default="172.25.64.1", help="Windows host IP (WSL default gateway)")
    p.add_argument("--pose-port", type=int, default=15500)
    p.add_argument("--cmd-port", type=int, default=15501)
    return p.parse_args()


async def main():
    args = parse_args()
    drone = System()
    print(f"connecting PX4 {PX4_ADDRESS} ...", flush=True)
    await drone.connect(system_address=PX4_ADDRESS)

    state = State()
    async for health in drone.telemetry.health():
        if health.is_local_position_ok and health.is_home_position_ok:
            print("PX4 ready", flush=True)
            break

    tasks = [
        asyncio.create_task(telemetry_task(drone, state)),
        asyncio.create_task(euler_task(drone, state)),
        asyncio.create_task(mode_task(drone, state)),
        asyncio.create_task(battery_task(drone, state)),
    ]

    loop = asyncio.get_running_loop()
    await loop.create_datagram_endpoint(
        lambda: CmdProtocol(lambda m: handle_command(drone, state, m)),
        local_addr=("0.0.0.0", args.cmd_port),
    )

    print(f"pose -> udp://{args.host}:{args.pose_port} @ {RATE_HZ}Hz", flush=True)
    print(f"cmd  <- udp://0.0.0.0:{args.cmd_port}", flush=True)

    try:
        await send_loop(state, args.host, args.pose_port)
    finally:
        for t in tasks:
            t.cancel()


if __name__ == "__main__":
    asyncio.run(main())
