"""数据采集 demo：矩形轨迹 + RGB/深度图 + 位姿 CSV。

跑之前务必先在 UE 里点 Play。

用法：
    .venv\\Scripts\\python.exe collect_data.py

产物在 data/<时间戳>/ 下：
    rgb_*.png     RGB 截图（Scene 视图）
    depth_*.npy   深度图（float32，单位米，用 numpy.load 读取）
    pose.csv      位姿时间序列（x,y,z 单位米，NED 坐标）
"""

import csv
import os
import time
from datetime import datetime

import numpy as np

import cosysairsim as airsim

OUT_ROOT = "data"
ALTITUDE = -5.0                                  # NED：z 负 = 向上
WAYPOINTS = [(0, 0), (10, 0), (10, 10), (0, 10), (0, 0)]
SPEED = 3.0
SHOTS_PER_POINT = 3


def grab_samples(client, folder, tag):
    """取一帧 RGB + 深度并落盘，返回图像尺寸。"""
    responses = client.simGetImages(
        [
            # 最后一个参数 compress=True：返回 PNG 编码字节，可直接写盘
            airsim.ImageRequest("0", airsim.ImageType.Scene, False, True),
            airsim.ImageRequest("0", airsim.ImageType.DepthPlanar, True),
        ]
    )
    rgb, depth = responses[0], responses[1]

    if rgb.width and rgb.height and len(rgb.image_data_uint8) > 0:
        airsim.write_file(os.path.join(folder, f"rgb_{tag}.png"), rgb.image_data_uint8)

    if depth.width and depth.height and len(depth.image_data_float) > 0:
        arr = airsim.list_to_2d_float_array(
            depth.image_data_float, depth.width, depth.height
        )
        np.save(os.path.join(folder, f"depth_{tag}.npy"), arr)

    return rgb.width, rgb.height


def main():
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    folder = os.path.join(OUT_ROOT, stamp)
    os.makedirs(folder, exist_ok=True)

    client = airsim.MultirotorClient()
    print("connecting ... (UE must be in Play mode)")
    client.confirmConnection()
    client.enableApiControl(True)
    client.armDisarm(True)

    print("takeoff ...")
    client.takeoffAsync().join()
    client.moveToZAsync(ALTITUDE, 2).join()

    csv_path = os.path.join(folder, "pose.csv")
    t0 = time.time()
    shots = 0
    size = (0, 0)

    with open(csv_path, "w", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        writer.writerow(["t", "x", "y", "z"])

        for i, (x, y) in enumerate(WAYPOINTS):
            print(f"waypoint {i + 1}/{len(WAYPOINTS)} -> ({x}, {y}, {ALTITUDE})")
            client.moveToPositionAsync(x, y, ALTITUDE, SPEED).join()

            for k in range(SHOTS_PER_POINT):
                pos = client.getMultirotorState().kinematics_estimated.position
                writer.writerow(
                    [round(time.time() - t0, 3), pos.x_val, pos.y_val, pos.z_val]
                )
                size = grab_samples(client, folder, f"wp{i:02d}_{k}")
                shots += 1
                time.sleep(0.5)

    print("landing ...")
    client.landAsync().join()
    client.armDisarm(False)

    print("-" * 46)
    print(f"output : {os.path.abspath(folder)}")
    print(f"images : {shots} shots, {size[0]}x{size[1]}")
    print(f"flight : {time.time() - t0:.1f} s")
    print("done")


if __name__ == "__main__":
    main()
