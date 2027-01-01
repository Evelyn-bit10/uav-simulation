"""守门测试：Blocks 工程的 settings.json 必须是可用的无人机配置。

支持两种阶段：
  - 阶段一/二：SimpleFlight（AirSim 内置飞控）
  - 阶段三：PX4Multirotor（真实 PX4 飞控，走 TCP 4560 + LockStep）

运行： python -m unittest discover -s tests -v
"""

import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CONFIG = ROOT / "Blocks" / "settings.json"

KNOWN_TYPES = {"SimpleFlight", "PX4Multirotor"}


class BlocksSettingsTest(unittest.TestCase):
    def setUp(self):
        self.assertTrue(CONFIG.is_file(), f"缺少配置文件：{CONFIG}")
        self.cfg = json.loads(CONFIG.read_text(encoding="utf-8"))

    def test_sim_mode_is_multirotor(self):
        self.assertEqual(self.cfg.get("SimMode"), "Multirotor")

    def test_has_known_vehicle_type(self):
        vehicles = self.cfg.get("Vehicles", {})
        self.assertTrue(vehicles, "Vehicles 不能为空")
        types = {v.get("VehicleType") for v in vehicles.values()}
        self.assertTrue(
            types & KNOWN_TYPES,
            f"未找到已知机型，实际为 {sorted(types)}",
        )

    def test_settings_version_present(self):
        self.assertIn("SettingsVersion", self.cfg)

    def test_px4_connection_params(self):
        """切到 PX4 后，TCP 端口、LockStep、监听地址都必须写对。"""
        px4 = [
            v for v in self.cfg.get("Vehicles", {}).values()
            if v.get("VehicleType") == "PX4Multirotor"
        ]
        if not px4:
            self.skipTest("当前配置不是 PX4 阶段")

        vehicle = px4[0]
        self.assertTrue(vehicle.get("UseTcp"), "UseTcp 必须为 true")
        self.assertEqual(vehicle.get("TcpPort"), 4560)
        self.assertTrue(vehicle.get("LockStep"), "LockStep 建议开启")
        self.assertIn("LocalHostIp", vehicle, "NAT 模式下需要 LocalHostIp")
        self.assertEqual(vehicle.get("ControlIp"), "remote")


if __name__ == "__main__":
    unittest.main()
