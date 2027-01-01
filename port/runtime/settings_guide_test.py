"""Check the guide in the saves folder on 64-bit Linux without starting the game.

    python3 port/runtime/settings_guide_test.py
"""

import os
from pathlib import Path
import resource
import signal
import subprocess
import tempfile
import unittest


GUIDE = "what is in here.txt"
START = """#include "runtime.h"
#include <stdlib.h>
#include <string.h>
#ifdef TEST_HELPER
const char *port_settings_place(void) { return 0; }
#endif
int main(int argc, char **argv)
{
    port_settings_load();
    port_settings_start();
    const char *root = getenv("HALO2_PORT_ROOT");
    return argc != 2 || !root || strcmp(root, argv[1]);
}
"""


def marked_guide(edition=0, end=b"\n"):
    """A different build's guide, with the mark of port_guide_mark: the FNV-1a sum of the edition and the text."""
    body = b"u   Your profiles and saves." + end
    number = 2166136261 ^ edition
    for byte in body:
        number = (number ^ byte) * 16777619 & 0xffffffff
    return body + b"Halo 2 folder guide %d (%08x)" % (edition, number) + end


def full_disk():
    signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
    resource.setrlimit(resource.RLIMIT_FSIZE, (32, 32))


class FolderGuide(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        Path("build").mkdir(exist_ok=True)
        scratch = tempfile.TemporaryDirectory(dir="build")
        cls.addClassCleanup(scratch.cleanup)
        cls.folder = Path(scratch.name).resolve()
        for name, flags in (("pc", []), ("app", ["-DPORT_APP", "-D__ANDROID__"]), ("mac", ["-D__APPLE__"]),
                            ("helper", ["-DTEST_HELPER"])):
            subprocess.run(["clang", "-std=c99", "-Wno-ignored-attributes", "-Iport/runtime", "-Iport/platform",
                            "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections", *flags,
                            "port/runtime/settings.c", "port/runtime/paths.c", "-x", "c", "-", "-o", cls.folder / name],
                           check=True, text=True, input=START)

    def setUp(self):
        self.root = Path(tempfile.mkdtemp(dir=self.folder))
        self.guide = self.root / GUIDE
        self.settings = self.root / "settings.txt"

    def start(self, program="pc", before=None, expected_root=None, **settings):
        result = subprocess.run([self.folder / program, expected_root or self.root], cwd=self.root, capture_output=True,
                                check=True, env=dict(settings, HALO2_PORT_ROOT=str(self.root)), preexec_fn=before)
        self.assertEqual(result.stderr, b"")
        self.assertEqual(result.stdout, b"")

    def test_first_and_second_start(self):
        self.start()
        self.assertTrue(self.settings.is_file())
        text = self.guide.read_bytes()
        self.assertNotIn(b"\r", text)
        for name in (b"cache000.map", b"cache001.map", b"cache002.map", b"cache005.map", b"settings.txt",
                     b"log.txt", b"data-folder.txt", b"shapes.bin", b"driver-code.bin", b"HALO2_PORT_DRIVE_U = saved"):
            self.assertIn(name, text)
        os.utime(self.guide, (1, 1))
        self.start()
        self.assertEqual(self.guide.stat().st_mtime, 1)
        self.assertEqual(self.guide.read_bytes(), text)

    def test_update(self):
        self.start()
        current = self.guide.read_bytes()
        for end in (b"\n", b"\r\n"):
            self.guide.write_bytes(marked_guide(end=end))
            self.start()
            self.assertEqual(self.guide.read_bytes(), current)

    def test_player_edits_and_newer_guide(self):
        old = marked_guide()
        for data in (b"", b"My notes\n", old.replace(b"Your", b"your"), old + b"\0notes", marked_guide(999)):
            self.guide.write_bytes(data)
            self.start()
            self.assertEqual(self.guide.read_bytes(), data)

    def test_moved_saves(self):
        self.settings.write_text("HALO2_PORT_ROOT = elsewhere\n")
        self.start(expected_root=self.root / "elsewhere", HALO2_PORT_FILE_FIRST="HALO2_PORT_ROOT")
        self.assertTrue(self.guide.is_file())
        self.assertFalse((self.root / "elsewhere" / GUIDE).exists())

    def test_no_guide(self):
        self.start("app")
        self.start("mac")
        self.start("helper")
        self.start(HALO2_PORT_DATA_CHECK="settings")
        self.start(HALO2_PORT_SETTINGS_FILE="0")
        self.assertFalse(self.guide.exists())

    def test_interrupted_start(self):
        part = self.root / (GUIDE + ".part0")
        part.write_bytes(b"unfinished")
        self.start()
        self.assertTrue(self.guide.is_file())
        self.assertEqual(part.read_bytes(), b"unfinished")

    def test_update_too_big_to_read(self):
        old = b"HALO2_PORT_LOG_MB = 3\n# (the game's own mark, for a newer version: list 00000001)\n"
        self.settings.write_bytes(old.ljust(1024 * 1024, b"#"))
        result = subprocess.run([self.folder / "pc", self.root], cwd=self.root, capture_output=True,
                                check=True, env={"HALO2_PORT_ROOT": str(self.root)})
        self.assertIn(b"could not be added", result.stderr)
        self.assertEqual(self.settings.read_bytes(), old.ljust(1024 * 1024, b"#"))

    def test_no_room(self):
        self.settings.write_text("# Keep my settings\n")
        self.guide.write_bytes(marked_guide())
        self.start(before=full_disk)
        self.assertEqual(self.guide.read_bytes(), marked_guide())
        self.assertFalse(list(self.root.glob(GUIDE + ".part*")))

    @unittest.skipIf(os.geteuid() == 0, "root can write in a read-only directory")
    def test_read_only(self):
        self.settings.write_text("# Keep my settings\n")
        self.root.chmod(0o555)
        self.addCleanup(self.root.chmod, 0o755)
        self.start()
        self.assertFalse(self.guide.exists())


if __name__ == "__main__":
    unittest.main()
