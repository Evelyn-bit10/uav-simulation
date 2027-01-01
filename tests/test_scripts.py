"""守门测试：演示脚本语法正确、入口函数存在、取图参数正确。

运行： python -m unittest discover -s tests -v
"""

import ast
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCRIPTS = ["first_flight.py", "collect_data.py", "inspect_data.py"]


class DemoScriptTest(unittest.TestCase):
    def test_scripts_parse(self):
        for name in SCRIPTS:
            with self.subTest(script=name):
                path = ROOT / name
                self.assertTrue(path.is_file(), f"缺少脚本：{path}")
                ast.parse(path.read_text(encoding="utf-8"))

    def test_scripts_expose_main(self):
        for name in SCRIPTS:
            with self.subTest(script=name):
                tree = ast.parse((ROOT / name).read_text(encoding="utf-8"))
                funcs = [n.name for n in tree.body if isinstance(n, ast.FunctionDef)]
                self.assertIn("main", funcs)

    def test_collect_data_uses_ned_altitude(self):
        tree = ast.parse((ROOT / "collect_data.py").read_text(encoding="utf-8"))
        assigns = [
            n for n in tree.body
            if isinstance(n, ast.Assign)
            and any(getattr(t, "id", "") == "ALTITUDE" for t in n.targets)
        ]
        self.assertTrue(assigns, "缺少 ALTITUDE 常量")
        node = assigns[0].value
        if isinstance(node, ast.UnaryOp) and isinstance(node.op, ast.USub):
            value = -node.operand.value
        elif isinstance(node, ast.Constant):
            value = node.value
        else:
            self.fail("ALTITUDE 不是数值常量")
        self.assertLess(value, 0, "NED 坐标下高度应为负值")

    def test_collect_data_requests_png(self):
        """回归检查：RGB 请求必须 compress=True，否则写出的是原始像素而非 PNG。"""
        text = (ROOT / "collect_data.py").read_text(encoding="utf-8")
        self.assertIn("ImageType.Scene, False, True", text)
        self.assertNotIn("ImageType.Scene, False, False", text)


if __name__ == "__main__":
    unittest.main()
