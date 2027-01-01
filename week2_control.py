#!/usr/bin/env python3
"""第二周：用 MAVSDK 命令行控制 X500（起飞 / 悬停 / 前飞 / 降落）。

用法（在 WSL 里，先启动 Gazebo+PX4）：
    /root/diancisium-sitl/flight-env/bin/python week2_control.py

交互命令：
    takeoff [高度]    起飞，默认 2 米
    hover [秒数]      悬停并打印高度变化，默认 5 秒
    forward [米数]    前飞，默认 5 米（Offboard 速度控制）
    status            打印当前位姿与飞行模式
    land              降落
    quit              退出

验收要点：修改 takeoff 的高度参数，从 hover 打印的实际位姿看出差别。
"""

import asyncio
import sys

from mavsdk import System
from mavsdk.offboard import OffboardError, VelocityBodyYawspeed

ADDRESS = "udpin://127.0.0.1:14540"
FORWARD_SPEED = 1.0  # m/s


async def read_position(drone):
    async for pv in drone.telemetry.position_velocity_ned():
        return pv.position


async def read_mode(drone):
    async for mode in drone.telemetry.flight_mode():
        return mode


async def print_status(drone):
    pos = await read_position(drone)
    mode = await read_mode(drone)
    print(f"  mode={mode}  N={pos.north_m:+.2f}m  E={pos.east_m:+.2f}m  D={pos.down_m:+.2f}m  "
          f"(height {(-pos.down_m):.2f}m)")
    return pos


async def wait_connected(drone, timeout=30):
    print("connecting to PX4 ...")
    for _ in range(timeout):
        async for health in drone.telemetry.health():
            if health.is_global_position_ok and health.is_home_position_ok:
                print("  connected, position estimate ready")
                return True
            break
        await asyncio.sleep(1)
    print("  timeout: PX4 not ready (is Gazebo/PX4 running?)")
    return False


async def cmd_takeoff(drone, height):
    print(f"takeoff to {height} m ...")
    ground = await read_position(drone)
    await drone.action.set_takeoff_altitude(height)
    await drone.action.arm()
    await drone.action.takeoff()

    for _ in range(40):
        await asyncio.sleep(0.5)
        pos = await read_position(drone)
        alt = -pos.down_m
        if alt >= height * 0.9:
            print(f"  reached {alt:.2f} m (above ground {alt - (-ground.down_m):.2f} m)")
            return
    print("  takeoff did not reach target within 20s")


async def cmd_hover(drone, seconds):
    print(f"hovering {seconds} s, watching height:")
    start = await read_position(drone)
    for i in range(int(seconds)):
        await asyncio.sleep(1)
        pos = await read_position(drone)
        drift = ((pos.north_m - start.north_m) ** 2 + (pos.east_m - start.east_m) ** 2) ** 0.5
        print(f"  t={i + 1}s  height={-pos.down_m:.2f}m  drift={drift:.3f}m")
    print("  hover done")


async def cmd_forward(drone, distance):
    duration = distance / FORWARD_SPEED
    print(f"forward {distance} m (speed {FORWARD_SPEED} m/s, {duration:.1f} s) ...")
    start = await read_position(drone)

    await drone.offboard.set_velocity_body(VelocityBodyYawspeed(FORWARD_SPEED, 0.0, 0.0, 0.0))
    try:
        await drone.offboard.start()
    except OffboardError as err:
        print(f"  offboard start failed: {err._result}")
        return

    try:
        for _ in range(int(duration * 2)):
            await asyncio.sleep(0.5)
            pos = await read_position(drone)
            travelled = ((pos.north_m - start.north_m) ** 2 + (pos.east_m - start.east_m) ** 2) ** 0.5
            print(f"  travelled {travelled:.2f}m  height={-pos.down_m:.2f}m")
    finally:
        await drone.offboard.stop()
    print("  forward done, back to hold")


async def cmd_land(drone):
    print("landing ...")
    await drone.action.land()
    for _ in range(40):
        await asyncio.sleep(0.5)
        pos = await read_position(drone)
        if -pos.down_m < 0.15:
            print("  landed")
            return
    print("  landing timeout")


def parse(cmd, args):
    """解析命令与数值参数；格式错误抛 ValueError 由主循环提示。"""
    def number(default):
        if not args:
            return default
        text = args[0].strip("[]() ")
        return float(text)

    if cmd in ("takeoff", "t"):
        return cmd, number(2.0)
    if cmd in ("hover", "h"):
        return cmd, number(5.0)
    if cmd in ("forward", "f"):
        return cmd, number(5.0)
    return cmd, None


async def main():
    drone = System()
    await drone.connect(system_address=ADDRESS)
    if not await wait_connected(drone):
        return 1

    print("\ncommands: takeoff [h] | hover [s] | forward [m] | status | land | quit\n")
    await print_status(drone)

    while True:
        try:
            line = await asyncio.to_thread(input, "> ")
        except (EOFError, KeyboardInterrupt):
            break
        parts = line.strip().split()
        if not parts:
            continue
        try:
            cmd, arg = parse(parts[0].lower(), parts[1:])
        except ValueError:
            print("  bad argument, example: takeoff 2")
            continue

        try:
            if cmd in ("takeoff", "t"):
                await cmd_takeoff(drone, arg)
            elif cmd in ("hover", "h"):
                await cmd_hover(drone, arg)
            elif cmd in ("forward", "f"):
                await cmd_forward(drone, arg)
            elif cmd == "status":
                await print_status(drone)
            elif cmd in ("land", "l"):
                await cmd_land(drone)
            elif cmd in ("quit", "exit", "q"):
                break
            else:
                print("  unknown command")
        except Exception as err:  # noqa: BLE001
            print(f"  error: {err}")

        await print_status(drone)

    print("bye")
    return 0


if __name__ == "__main__":
    sys.exit(asyncio.run(main()))
