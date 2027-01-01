#!/bin/sh
# 让 PX4 额外把 MAVLink 发到 Windows 宿主，供 QGC 连接。
#
# 注意：PX4 1.16 的 mavlink start 不接受 "-m normal"（会报 invalid mode），
#       默认模式就是 Normal，因此这里不传 -m。
#
# 用法： wsl -d Ubuntu-24.04 -u root -e bash /mnt/d/UAV_simulation/scripts/patch_px4_windows_gcs.sh
set -e

for F in \
    /root/diancisium-sitl/PX4-Autopilot/ROMFS/px4fmu_common/init.d-posix/px4-rc.mavlink \
    /root/diancisium-sitl/PX4-Autopilot/build/px4_sitl_default/etc/init.d-posix/px4-rc.mavlink
do
    [ -f "$F" ] || continue
    # 幂等：先删除旧补丁段
    sed -i '/# QGC on Windows host/,$d' "$F"
    cat >> "$F" <<'EOF'

# QGC on Windows host (WSL NAT): forward MAVLink to the Windows host
GCS_HOST=$(ip route 2>/dev/null | awk '/^default/ {print $3; exit}')
if [ -n "$GCS_HOST" ]; then
    mavlink start -u 14550 -r 4000000 -t $GCS_HOST
fi
EOF
    echo "patched: $F"
done
