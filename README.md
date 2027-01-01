# UAV Simulation — UE 5.8 + PX4 / Gazebo 无人机仿真

无人机仿真项目：**PX4** 做飞控，**Gazebo Harmonic** 算物理运动，**Unreal Engine 5.8** 实时显示与控制。

## 目录结构

| 路径 | 内容 |
| --- | --- |
| `start_uav_sim.bat` | 一键启动：PX4 + Gazebo（试飞区）→ 桥接 → UE |
| `start_px4_cli.bat` | 命令行控制终端（通过桥接 UDP 15501） |
| `scripts/px4_bridge.py` | PX4 ↔ UE 桥接：MAVSDK 读位姿 → UDP 25 Hz；收 UE 指令 → PX4 |
| `scripts/terminal_control.py` | 终端交互控制（takeoff / hover / land / forward / …） |
| `scripts/send_cmd.py` | 发送单条指令到桥接（UDP 15501） |
| `scripts/start_trial_sitl.sh` / `start_ue_bridge.sh` | 启动脚本（WSL） |
| `scripts/export_trial_area.py` | 从原场景 `reconstructed.zip` 导出试飞区碰撞网格 OBJ |
| `plugin_patch/` | UE 插件 RFPreview 的修改源码（PX4 桥接、按钮、手动控制、飞路线、地面贴合） |
| `trial_area_world/` | Gazebo 试飞区模型与 world（`model.sdf`、`trial_area.sdf`、碰撞网格 OBJ） |
| `week2_control.py` | 第 2 周 MAVSDK 命令行控制（直连 PX4 14540） |
| `first_flight.py` / `collect_data.py` / `inspect_data.py` | 早期 AirSim Blocks 的试飞、采集与查看脚本 |
| `docs/`、`tests/` | 文档与单元测试 |

## 功能已实现

- UE 按钮：PX4 起飞 / 降落 / 悬停 / 前进 5m / 后退 5m
- 键盘手动控制：W/S 前后、A/D 左右、Q/E 转向、R/F 升降
- 规划路线 → **PX4 飞路线**（Offboard 逐点飞行）
- 穿墙航段在起飞前标出「路线在标记处受阻」
- UE 与 Gazebo 坐标对齐（起降点一致）
- Gazebo 试飞区碰撞网格扩大（约 43×44 m）+ 300×300 m 兜底地面
- 终端命令行控制（与 UE 同一桥接口）

## 运行环境

- Windows 11 + WSL2 Ubuntu 24.04
- PX4 v1.16 SITL + Gazebo Harmonic（WSL）
- Unreal Engine 5.8（DianCiSium 工程）
- Python 3.12（WSL，MAVSDK）

## 快速开始

1. 双击 `start_uav_sim.bat`（脚本内路径需按本机修改：UE 引擎、工程目录）
2. UE 中点「运行」→ 室外重建场景 → 结果分析 → 路线记录
3. 用面板按钮或 `start_px4_cli.bat` 命令行控制

## 说明

仓库只包含代码、脚本、文档和试飞区配置；6 GB 的 UE Blocks 工程、安装包、虚拟环境、采集数据未上传（见 `.gitignore`）。
