#!/bin/bash
# 启动 PX4 + Gazebo（试飞区世界，X500 出生在 B 点）
pkill -x px4 2>/dev/null
pkill -f "[g]z sim" 2>/dev/null
sleep 2

cd /root/diancisium-sitl/PX4-Autopilot || exit 1
export PX4_GZ_WORLD=trial_area
export PX4_GZ_MODEL_POSE=42.15,-29.30,-10.645
unset HEADLESS
exec make px4_sitl gz_x500
