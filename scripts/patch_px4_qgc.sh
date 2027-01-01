#!/bin/sh
# 给 PX4 增加一条发往 Windows 宿主的 MAVLink 链路，供 QGroundControl 使用。
#
# 为什么用 PX4_SIM_HOSTNAME 而不是 `ip route`：
#   PX4 的启动脚本执行时 PATH/网络环境受限，`ip route` 可能返回空，
#   导致 mavlink 参数错位（日志表现为 "invalid mode"）。
#   PX4_SIM_HOSTNAME 由 run_px4.sh 注入，是可靠的。
#
# 用法： wsl -d Ubuntu-22.04 -u root -e bash /mnt/d/UAV_simulation/scripts/patch_px4_qgc.sh

set -e

S=/root/PX4-Autopilot/ROMFS/px4fmu_common/init.d-posix/px4-rc.mavlink
B=/root/PX4-Autopilot/build/px4_sitl_default/etc/init.d-posix/px4-rc.mavlink

if [ ! -f "$S" ]; then
    echo "not found: $S" >&2
    exit 1
fi

# 幂等：先删掉旧的补丁段（从标记行到文件末尾）
sed -i '/# QGC on Windows host/,$d' "$S"

cat >> "$S" <<'EOF'

# QGC on Windows host (WSL NAT): PX4_SIM_HOSTNAME is the Windows host IP
if [ -n "$PX4_SIM_HOSTNAME" ] && [ "$PX4_SIM_HOSTNAME" != "localhost" ]; then
    mavlink start -u 14550 -r 4000000 -t $PX4_SIM_HOSTNAME
fi
EOF

# 同步到编译输出目录（PX4 运行时读的是这一份）
if [ -d "$(dirname "$B")" ]; then
    cp -f "$S" "$B"
    echo "synced: $B"
fi

echo "patched: $S"
tail -6 "$S"
