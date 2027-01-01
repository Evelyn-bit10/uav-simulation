#!/bin/bash
# 启动 PX4 SITL 并连接到 Windows 上的 AirSim。
# 用法（在 WSL 的 Ubuntu 里）：
#     bash /mnt/d/UAV_simulation/scripts/run_px4.sh
#
# 前提：UE 编辑器已经点了 Play（AirSim 在 TCP 4560 上等待）。
# 退出：在这个终端按 Ctrl+C。

set -e

cd /root/PX4-Autopilot || {
    echo "PX4 源码目录不存在：/root/PX4-Autopilot" >&2
    exit 1
}

# WSL(NAT) 模式下，默认网关就是 Windows 宿主机的地址
HOST_IP=$(ip route | awk '/^default/ {print $3; exit}')
if [ -z "$HOST_IP" ]; then
    echo "取不到默认网关，请手动设置 PX4_SIM_HOSTNAME" >&2
    exit 1
fi

export PX4_SIM_HOSTNAME="$HOST_IP"
echo "Windows host (AirSim): $HOST_IP"
echo "starting PX4 SITL ..."

exec make px4_sitl_default none_iris
