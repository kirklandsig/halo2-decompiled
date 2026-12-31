"""Name addresses in Windows fault and SSE reports without a Windows build."""
from pathlib import Path
import tempfile
import unittest

import code_addresses


# The linker lists public symbols before static ones. Each file has its own step.
MAP = """ Preferred load address is 00400000
 0001:00000000 00000040H .text CODE
 0002:00000000 00000010H .data DATA

 0001:00000010 _run 00401010 f first.obj
 0002:00000000 _count 00402000 second.obj
 Static symbols
 0001:00000000 _step 00401000 f first.obj
 0001:00000030 _step 00401030 f second.obj
"""


class WindowsReports(unittest.TestCase):
    def setUp(self):
        build = Path(__file__).resolve().parents[2] / "build"
        build.mkdir(exist_ok=True)
        folder = tempfile.TemporaryDirectory(dir=build)
        self.addCleanup(folder.cleanup)
        self.image = str(Path(folder.name) / "sample.exe")
        Path(self.image).with_suffix(".map").write_text(MAP)

    def test_map(self):
        rows, base = code_addresses.image_symbols(self.image)
        self.assertEqual(base, 0x400000)
        self.assertEqual(rows, [(0x401000, "T", "step"), (0x401010, "T", "run"),
                                (0x401030, "T", "step"), (0x402000, "D", "count")])

    def test_relocated_fault(self):
        # Beyond the last function, keep counting from its start, even past data.
        report = """fault: exception 0xc0000005 at 0x0070100a, address 0x00000000
fault: image base 0x00700000
fault: stack +0x00000 0x00701010
no address here
fault: stack +0x00004 0x00700fff
fault: stack +0x00008 0x00701032
fault: stack +0x0000c 0x00702004
"""
        self.assertEqual(code_addresses.symbolize(self.image, report), """0x0070100a _step +0xa
0x00701010 _run +0x0
0x00700fff ? +0x0
0x00701032 _step +0x2
0x00702004 _step +0xfd4
""")

    def test_fixups(self):
        load = "movaps, a load from 0x00123456 (xmm0), made unaligned; move 1"
        report = f"""port runtime: sse fix-up: 0x00601031 {load}; callers 0x00601012 0x00601000
port runtime: sse fix-up: 0x00601007 movaps; callers (none found)
sse fix-up: 2 aligned moves made unaligned, at 2 places
port windows: crash: exception 0xc0000005 at 0x00601020 (image base 0x00600000)
"""
        self.assertEqual(code_addresses.symbolize_fixups(self.image, report), f"""place 0x00601031 _step +0x1 ({load})
    called from 0x00601012 _run +0x2
    called from 0x00601000 _step +0x0
place 0x00601007 _step +0x7 (movaps)
2 aligned moves made unaligned, at 2 places
""")

    def test_no_address(self):
        text = "port runtime: sse fix-up: 1000 moves made unaligned so far, at 2 places"
        self.assertIsNone(code_addresses.image_base(text))
        self.assertEqual(code_addresses.symbolize(self.image, text), "")
        self.assertEqual(code_addresses.symbolize_fixups(self.image, text), "")


if __name__ == "__main__":
    unittest.main()
