"""Test the PC checklist, incomplete logs and saves, and name changes interrupted by a power cut.

Run with python3 -B port/runtime/output_checks_test.py from the repository root.
"""

from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import map_pack_checks
import output_checks as checks
import pc_check
import power_cut


class OutputChecks(unittest.TestCase):
    def setUp(self):
        Path("build").mkdir(exist_ok=True)
        folder = tempfile.TemporaryDirectory(dir="build")
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)

    def test_checklist_section(self):
        page = self.root / "checks.md"
        section = "\n" + pc_check.README_HEADING + "\n- **1. First.** Try it.\n"
        with patch.object(pc_check, "README", page.resolve()):
            for end in ("", "\n## Next\n", "\n### Details\n"):
                with self.subTest(end=end):
                    page.write_text(section + (end + "- **2. Other.** Skip it.\n" if end else ""))
                    self.assertEqual(pc_check.by_hand_items(), [("1", "First", "Try it.")])
            page.write_text("## Another section\n")
            with self.assertRaises(ValueError):
                pc_check.by_hand_items()

    def test_missing_pack_line(self):
        first, second = map_pack_checks.PACK_LINES[0][:2]
        report = StringIO()
        with redirect_stdout(report):
            result = map_pack_checks.pack_line_checks("", "port runtime: map packs: " + first, "")
        self.assertEqual(result[0][0], "FAIL")
        self.assertEqual(report.getvalue(), "  the log has:    \n  instead of:     %s\n" % second)

    def test_unfinished_save(self):
        drive = self.root / "u"
        complete, extra = drive / "complete", drive / "extra"
        complete.mkdir(parents=True)
        extra.mkdir()
        for folder, number in ((drive, 2), (complete, 3)):
            words = number.to_bytes(4, "little") * (checks.FINISH_PIECES * checks.FINISH_WORDS)
            (folder / "profile").write_bytes(words + checks.FINISH_MARK)

        def save_result():
            _, (status, call, _) = checks.finish_file_checks(self.root, "", "window")
            self.assertEqual(call, "XCreateSaveGame")
            return status

        self.assertEqual(save_result(), "PASS")
        for name in ("SaveMeta.xbx", "partial"):
            with self.subTest(name=name):
                (extra / name).touch()
                self.assertEqual(save_result(), "FAIL")
                (extra / name).unlink()
        # A searchable directory can allow access to a known name but deny a listing.
        (extra / "SaveMeta.xbx").touch()
        extra.chmod(0o111)
        try:
            self.assertEqual(save_result(), "FAIL")
        finally:
            extra.chmod(0o700)

    def test_omitted_log_bytes(self):
        written, kept_at_each_end = 60010, 2100

        def lines(first):
            return "".join("a%07d %s\n" % (i, "a" * 90) for i in range(first, first + kept_at_each_end))

        first, last = lines(1), lines(written - kept_at_each_end + 1)
        settings = checks.LOG_SETTINGS + "HALO2_PORT_ROOT (given), HALO2_PORT_TEST_MODE=long\n"
        for ending in ("\n", "\r\n"):
            with self.subTest(ending=ending):
                line_bytes = len(first.replace("\n", ending)) // kept_at_each_end
                missing_kb = (written - 2 * kept_at_each_end) * line_bytes // 1024
                cut = ("port runtime: the log had grown past 1 MB: %d KB of lines are left out here "
                       "(HALO2_PORT_LOG_MB says how long it may get)\n" % missing_kb)
                text = settings + first + cut + last
                (self.root / "log.txt").write_bytes(text.replace("\n", ending).encode())
                for status, _, message in checks.log_file_checks(self.root, "", "long"):
                    self.assertEqual(status, "PASS", message)


class PowerCut(unittest.TestCase):
    def setUp(self):
        self.disk = power_cut.Disk()

    def take(self, call, *, handle=0, path="", destination="", data=b""):
        self.disk.take(call, handle, 0, len(data), path, destination, data)

    def test_unflushed_files(self):
        self.take("open", handle=1, path="a")
        self.take("write", handle=1, data=b"abc")
        self.take("flush", handle=1)
        self.take("write", handle=1, data=b"12345")
        self.take("open", handle=2, path="b")
        self.take("write", handle=2, data=b"x")
        for model in power_cut.KINDS:
            with self.subTest(model=model):
                # Disk.disks pairs the files' outcomes by position.
                # With both names present, a has four distinct outcomes and
                # b has three, so b repeats its last outcome in the fourth image.
                images = [image for image in self.disk.disks(model) if "b" in image]
                self.assertEqual(images, [{"a": b"abc", "b": b""},
                                          {"a": b"abc\0\0", "b": b"\0"},
                                          {"a": b"12\0\0\0", "b": b"x"},
                                          {"a": b"12345", "b": b"x"}])

    def test_rename_and_remove(self):
        disk = self.disk
        self.take("mkdir", path="save")
        self.take("open", handle=1, path="save/old")
        original = disk.find("save/old")
        self.take("rename", path="save/old", destination="save/new")
        self.assertIs(disk.find("save/new"), original)
        self.assertNotIn("old", disk.entries[disk.find("save")])
        self.take("unlink", path="save/new")
        self.assertEqual(disk.entries[disk.find("save")], {})
        for model in power_cut.KINDS:
            with self.subTest(model=model):
                names = {tuple(sorted(image)) for image in disk.disks(model)}
                self.assertEqual(names, {(), ("save",), ("save", "save/old"), ("save", "save/new")})
        # Once both directories are flushed, only the empty save folder can survive.
        for folder in ("", "save"):
            self.take("open", handle=2, path=folder)
            self.take("flush", handle=2)
            self.take("close", handle=2)
        for model in power_cut.KINDS:
            with self.subTest(model=model):
                for image in disk.disks(model):
                    self.assertEqual(image, {"save": None})


if __name__ == "__main__":
    unittest.main()
