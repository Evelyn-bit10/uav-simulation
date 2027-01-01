#!/bin/bash
# 启动 PX4 <-> UE 桥接脚本
pkill -f "[p]x4_bridge.py" 2>/dev/null
sleep 1
exec /root/diancisium-sitl/flight-env/bin/python /mnt/d/UAV_simulation/scripts/px4_bridge.py
