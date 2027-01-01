"""最小首飞脚本：连接 AirSim -> 解锁 -> 起飞 -> 平移 -> 打印位姿 -> 降落。

用法（务必先在 UE 里点 Play）：
    .venv\\Scripts\\python.exe first_flight.py

坐标是 AirSim 的 NED（北-东-地）：
    x 正 = 向北, y 正 = 向东, z 负 = 向上
"""

import cosysairsim as airsim


def main():
    print("connecting to AirSim (127.0.0.1:41451) ...")
    client = airsim.MultirotorClient()
    client.confirmConnection()
    print("connected")

    client.enableApiControl(True)
    client.armDisarm(True)

    print("takeoff ...")
    client.takeoffAsync().join()

    print("moving: north 5 m, up 3 m ...")
    client.moveToPositionAsync(5, 0, -3, 3).join()

    pos = client.getMultirotorState().kinematics_estimated.position
    print(f"position: x={pos.x_val:.2f}  y={pos.y_val:.2f}  z={pos.z_val:.2f}")

    print("landing ...")
    client.landAsync().join()
    client.armDisarm(False)
    print("done")


if __name__ == "__main__":
    main()
