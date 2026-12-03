import ctypes
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]


def frame(data):
    crc = 0xFFFF
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ (0xA001 if crc & 1 else 0)
    return data + struct.pack("<H", crc)


class ProtocolTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        lib = Path(cls.temp.name) / ("protocol.dll" if os.name == "nt" else "protocol.so")
        compiler = os.environ.get("CC", "gcc")
        include = ROOT / "User/Common/Inc"
        vendor = ROOT / "Middlewares/Third_Party/FreeModbus"
        source = ROOT / "User/Common/Src/modbus_rtu.c"
        if Path(compiler).stem.lower() == "cl":
            command = [compiler, "/nologo", "/LD", "/std:c11", f"/I{include}", f"/I{vendor}", str(source),
                       str(vendor / "mbfuncholding.c"),
                       "/link", "/EXPORT:Modbus_Reply", f"/OUT:{lib}"]
        else:
            command = [compiler, "-shared", "-fPIC", "-std=c11", "-I", str(include), "-I", str(vendor),
                       str(source), str(vendor / "mbfuncholding.c"),
                       "-o", str(lib)]
        subprocess.run(command, cwd=cls.temp.name, check=True)
        cls.library = ctypes.CDLL(str(lib))
        cls.reply = cls.library.Modbus_Reply
        cls.reply.argtypes = (ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p, ctypes.c_uint16)
        cls.reply.restype = ctypes.c_size_t

    @classmethod
    def tearDownClass(cls):
        if sys.platform == "win32":
            import _ctypes
            _ctypes.FreeLibrary(cls.library._handle)
        cls.temp.cleanup()

    def exchange(self, request):
        buffer = ctypes.create_string_buffer(32)
        size = self.reply(request, len(request), buffer, 3300)
        return buffer.raw[:size]

    def test_transactions(self):
        for _ in range(1000):
            self.assertEqual(self.exchange(frame(bytes.fromhex("01 10 0001 0002 04 000A 0014"))),
                             frame(bytes.fromhex("01 10 0001 0002")))
            self.assertEqual(self.exchange(frame(bytes.fromhex("01 03 0000 0003"))),
                             frame(bytes.fromhex("01 03 06 0CE4 000A 0014")))
        for request, expected in [
            ("01 06 0001 1234", "01 06 0001 1234"),
            ("01 06 0000 2222", "01 86 02"),
            ("01 10 0002 0002 04 1234 0000", "01 90 03"),
            ("01 03 0002 0001", "01 03 02 0014"),
            ("01 04 0000 0001", "01 84 01"),
            ("01 03 0000 0000", "01 83 03"),
            ("01 06 0003 0002", "01 06 0003 0002"),
            ("02 03 0003 0001", "02 03 02 0002"),
        ]:
            self.assertEqual(self.exchange(frame(bytes.fromhex(request))), frame(bytes.fromhex(expected)))
        self.assertEqual(self.exchange(frame(bytes.fromhex("01 03 0000 0001"))), b"")
        self.assertEqual(self.exchange(bytes.fromhex("02 03 0000 0001 FFFF")), b"")


if __name__ == "__main__":
    unittest.main()
