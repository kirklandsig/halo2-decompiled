"""Test the PC checklist and port retries, incomplete logs and saves, and name changes interrupted by a power cut.

Run with python3 -B port/runtime/output_checks_test.py from the repository root.
"""

from contextlib import redirect_stdout
from io import StringIO
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock, patch

import disc_checks
import map_pack_checks
import output_checks as checks
import pc_check
import pc_check_test as pc
import player_checks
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

    def test_excluded_messages(self):
        for name, _, _, unwanted in pc.CASES:
            self.assertFalse(set(unwanted) - pc.GOOD.keys(), name)

    def test_passing_lines(self):
        passed = "  passed         Gamepads\n" + " " * pc.REPORT_LABEL_WIDTH + "found: 1.\n"
        missing = 'no line "passed: Gamepads found: 1."'
        extra = "a line that should not come: Gamepads found: 1."
        with patch.object(pc, "GOOD", {"pad": "Gamepads found: 1."}):
            for line, unwanted, problems in ((passed, [], []), ("", [], [missing]),
                                             (passed, ["pad"], [extra]), ("", ["pad"], [])):
                with self.subTest(line=line, unwanted=unwanted):
                    run = pc.CaseRun(("pad", {}, [], unwanted), self.root, pc.FIRST_PORT)
                    run.text = line + "In short: %d passed, 0 did not pass, 0 to know, 0 not checked." % bool(line)
                    run.check_lines(0)
                    self.assertEqual(run.problems, problems)

    def test_report_folder(self):
        for changes in ({}, {"temp": "around"}):
            run = pc.CaseRun(("test", changes, [], []), self.root, pc.FIRST_PORT)
            self.assertEqual(run.temporary, run.folder)
            self.assertEqual(run.report, run.made.own / pc.REPORT)
        run = pc.CaseRun(("test", {"temp": "own"}, [], []), self.root, pc.FIRST_PORT)
        self.assertEqual(run.temporary, run.folder / "temp")
        self.assertEqual(run.report, run.temporary / pc.REPORT)

    def test_image_only_when_requested(self):
        made = pc.MadeFolders(self.root / "case", {})
        with patch.object(made, "put_programs"), patch.object(made, "image") as image:
            self.assertEqual(made.make([], {}), made.data)
            self.assertIsNone(made.make([], {"data": None}))
            image.assert_not_called()
            self.assertIs(made.make([], {"data": "an image"}), image.return_value)
            image.assert_called_once_with()

    def test_port_ranges(self):
        # Cases using alternate ranges can run alongside those that deliberately hold a port.
        held = {changes["hold port"] for _, changes, _, _ in pc.CASES if "hold port" in changes}
        for first in pc.Suite({}, None, 1).free:
            self.assertTrue(held.isdisjoint(range(first, pc.last_port(first) + 1)), first)

    def test_port_retries(self):
        # When the game finds another range the report gives advice, so the
        # runner may see only the missing pass for the original range.
        case = next(case for case in pc.CASES if not case[1])
        suite = pc.Suite({}, None, 1)
        conflict = pc.CaseRun(case, self.root, pc.FIRST_PORT)
        passed = pc.CaseRun(case, self.root, pc.FIRST_PORT)
        free = pc.free_ports_line(pc.FIRST_PORT)
        held = "failed too: 1 of the 7 ports the game uses"
        for problem in ('no line "passed: %s"' % free, 'no line "to know: 1 of the 7 ports the game takes first"', held):
            conflict.problems = [problem]
            with self.subTest(problem=problem), patch.object(pc, "ports_free", return_value=True), \
                    patch.object(suite, "one", side_effect=[conflict, passed]):
                self.assertIs(suite.one_with_the_games_ports("msvcrt", case), passed)
        conflict.problems = [held]
        with patch.object(pc, "ports_free", return_value=True), patch.object(suite, "one", return_value=conflict) as run:
            self.assertIs(suite.one_with_the_games_ports("msvcrt", case), conflict)
            self.assertEqual(run.call_count, 4)
        self.assertEqual(suite.unchecked, [])
        with patch.object(pc, "ports_free", return_value=False), patch.object(pc, "wait_for_ports", return_value=True), \
                patch.object(suite, "one", return_value=conflict):
            self.assertIsNone(suite.one_with_the_games_ports("msvcrt", case))
        self.assertEqual(suite.unchecked, ["msvcrt, " + case[0]])

    def test_disc_changes(self):
        """Detect a replacement of equal size and time, a changed timestamp alone and a missing image."""
        def result():
            return disc_checks.image_file_checks(self.root, "", "")[0][0]

        with patch.object(disc_checks, "IMAGES", {"disc.iso": 0, "other.iso": 0}):
            disc_checks.make_disc_folder(self.root, disc_checks.STEM)
            self.assertEqual(result(), "PASS")
            image, other = self.root / "disc.iso", self.root / "other.iso"
            self.assertEqual(image.stat().st_size, other.stat().st_size)
            os.utime(image, (disc_checks.WHEN + 1,) * 2)
            self.assertEqual(result(), "FAIL")
            image.write_bytes(other.read_bytes())
            os.utime(image, (disc_checks.WHEN,) * 2)
            self.assertEqual(result(), "FAIL")
            image.unlink()
            self.assertEqual(result(), "FAIL")

    def test_missing_pack_line(self):
        first, second = map_pack_checks.PACK_LINES[0][:2]
        report = StringIO()
        with redirect_stdout(report):
            result = map_pack_checks.pack_line_checks("", "port runtime: map packs: " + first, "")
        self.assertEqual(result[0][0], "FAIL")
        self.assertEqual(report.getvalue(), "  the log has:    \n  instead of:     %s\n" % second)

    def test_current_log(self):
        run = player_checks.PlayerRun(None, self.root, {})
        (run.root / "log-before.txt").write_text("old")
        self.assertEqual(run.full_log(), "")
        (run.root / "log.txt").write_bytes(b"port runtime: bad byte \xff\n")
        self.assertEqual(run.full_log(), "port runtime: bad byte \ufffd\n")

    def simulated_run(self, status, written):
        """Let the desktop checks read a finished run without launching the game."""
        ways = player_checks.Ways(None, self.root, {})
        run = ways.new("player")
        run.status, run.written = status, written
        ways.new = Mock(return_value=run)
        run.start = Mock(return_value=run)
        run.end = Mock(return_value=run)
        return ways, run

    def test_message_without_log(self):
        ways, run = self.simulated_run(0, b"")
        for suffix, expected in (("", "PASS"), ("\n\nThe game's log: ", "FAIL")):
            run.shown.write_text("zenity\n--text=Message%s\nEND\n" % suffix)
            (status, _, _), _ = next(ways.no_place())
            self.assertEqual(status, expected)

    def test_short_crash_report(self):
        ways, _ = self.simulated_run(player_checks.HANDLER_EXIT_STATUS, b"only the last line\n")
        (status, call, _), _ = next(ways.reported())
        self.assertEqual((status, call), ("FAIL", "port_fault_last_words"))

    def test_crash_report_help(self):
        ways, run = self.simulated_run(player_checks.HANDLER_EXIT_STATUS, b"")
        ways.with_report_maker = Mock(return_value=run)
        crash = "port runtime: the game crashed: a bad address"
        last = ('port runtime: the game has ended at a fault. The line further up that begins '
                '"port runtime: the game crashed" says at which')
        run.shown.write_text("start make-report.sh, beside the game's program, before you play twice more\nreport.txt\nEND\n")
        for ending, expected in ((player_checks.REPORT_HELP_SUFFIX, "PASS"), ("", "FAIL")):
            (run.root / "log.txt").write_text(crash + ending + "\n")
            (status, _, _), _ = next(ways.named())
            self.assertEqual(status, expected)
            run.written = ("\n" + last + ending + "\n").encode()
            help_lines = [status for (status, _, what), _ in ways.reported()
                          if what.startswith("the last line names the file to send")]
            self.assertEqual(help_lines, [expected])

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
        # In long mode log_test.cpp numbers 60010 lines with a letter, seven digits, a space and 90 letters.
        # log_file_checks accepts more than 2000 and fewer than 2700 of them before the cut, and more than 2000 after it.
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

    def test_distinct_disks_with_the_same_hash(self):
        class Contents(bytes):
            def __hash__(self):
                return 1

        record = Mock()
        record.read_bytes.return_value = b"open|1|1|0|old|\nrename|-1|0|0|old|new\nprofile|-1|1|0||\n"
        images = [{"new": Contents(b"a")}, {"new": Contents(b"b")}]
        with patch.object(power_cut.Disk, "disks", side_effect=[[], images, images]):
            cuts = power_cut.cuts(record, "journal")
        self.assertEqual([(disk, call) for disk, call, _ in cuts], [(image, "2, rename new") for image in images])
        for _, _, reports in cuts:
            self.assertEqual([report["profile"] for report in reports], [(0, 0), (1, 0)])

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

    def test_shortened_file(self):
        file = power_cut.File()
        file.safe = b"abcde"
        file.live = b"123"
        self.assertEqual(power_cut.left(file), [b"abcde", b"abc", b"1\0\0", b"123"])
        file.live = b""
        self.assertEqual(power_cut.left(file), [b"abcde", b""])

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
