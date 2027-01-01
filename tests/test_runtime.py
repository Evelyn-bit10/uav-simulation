"""验证 Python 客户端及其依赖能正常导入（不连接仿真器）。

运行： python -m unittest tests.test_runtime -v
"""

import unittest


class RuntimeDepsTest(unittest.TestCase):
    def test_import_cosysairsim(self):
        import cosysairsim

        self.assertTrue(hasattr(cosysairsim, "MultirotorClient"))
        self.assertTrue(hasattr(cosysairsim, "MultirotorState"))

    def test_import_rpc_backend(self):
        import msgpackrpc
        import tornado

        self.assertTrue(hasattr(msgpackrpc, "Client") or hasattr(msgpackrpc, "client"))
        self.assertTrue(tornado.version_info >= (6, 1))

    def test_import_numpy_msgpack(self):
        import msgpack
        import numpy

        self.assertGreaterEqual(int(numpy.__version__.split(".")[0]), 1)
        self.assertTrue(hasattr(msgpack, "packb"))
