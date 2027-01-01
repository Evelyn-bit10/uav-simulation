"""守门测试：保证 docs/00-方案总览.md 结构完整、示例配置是合法 JSON。

运行： python -m unittest discover -s tests -v
"""

import json
import re
import unittest
from pathlib import Path

DOC = Path(__file__).resolve().parent.parent / "docs" / "00-方案总览.md"

REQUIRED_SECTIONS = [
    "## 0. 一句话理解三层分工",
    "## 1. 本机现状体检（已实测）",
    "## 2. 三个必须先知道的事实（决定路线）",
    "## 3. 路线怎么选",
    "## 4. 分阶段执行计划",
    "## 5. 关键配置（可直接抄）",
    "## 6. 已知坑清单（按出现频率排）",
    "## 7. 工作量与里程碑",
]


class DocTest(unittest.TestCase):
    def setUp(self):
        self.text = DOC.read_text(encoding="utf-8")

    def test_doc_exists_and_has_sections(self):
        self.assertTrue(DOC.is_file(), f"缺少文档：{DOC}")
        for section in REQUIRED_SECTIONS:
            self.assertIn(section, self.text)

    def test_code_fences_are_balanced(self):
        fences = self.text.count("```")
        self.assertEqual(fences % 2, 0, f"``` 数量为奇数（{fences}），代码块未闭合")

    def test_stages_are_all_present(self):
        for stage in ["阶段 0", "阶段 1", "阶段 2", "阶段 3", "阶段 4"]:
            self.assertIn(stage, self.text)

    def test_json_examples_are_valid(self):
        blocks = re.findall(r"```json\n(.*?)```", self.text, re.S)
        self.assertGreaterEqual(len(blocks), 2, "应至少包含 simple_flight 与 PX4 两份配置")
        for i, block in enumerate(blocks, 1):
            with self.subTest(block=i):
                json.loads(block)

    def test_px4_block_has_required_keys(self):
        blocks = re.findall(r"```json\n(.*?)```", self.text, re.S)
        px4 = [b for b in blocks if "PX4Multirotor" in b]
        self.assertTrue(px4, "缺少 PX4Multirotor 配置示例")
        cfg = json.loads(px4[0])
        vehicle = cfg["Vehicles"]["PX4"]
        for key in ("UseTcp", "TcpPort", "LockStep", "ControlIp"):
            self.assertIn(key, vehicle)
        self.assertEqual(vehicle["TcpPort"], 4560)


if __name__ == "__main__":
    unittest.main()
