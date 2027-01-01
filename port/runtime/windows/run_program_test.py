"""Test how run_program.py finds its processes in /proc and decides that a run is over.

The tests run on Linux without starting Wine.
"""

from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import run_program as runner


class RunnerTest(unittest.TestCase):
    def setUp(self):
        build = Path(__file__).resolve().parents[3] / "build"
        build.mkdir(exist_ok=True)
        temporary = tempfile.TemporaryDirectory(dir=build)
        self.addCleanup(temporary.cleanup)
        self.folder = Path(temporary.name)
        self.program = self.folder / "check.exe"
        self.program.touch()
        self.game = SimpleNamespace(id=1, name=self.program.name, files={str(self.program)})

    def test_mapped_paths(self):
        """Ignore mappings without a name and keep spaces in the mapped file name.

        The temporary folder stands in for /proc/0: every Path() call returns it.
        """
        (self.folder / "environ").write_bytes(b"PORT_RUN_MARK=test\0")
        (self.folder / "cmdline").write_bytes(b"check.exe\0")
        (self.folder / "maps").write_text(
            "a-b r-xp 0 00:00 0\n"
            "b-c r-xp 0 00:01 1 /a folder/check.exe\n"
            "c-d r--p 1 00:01 1 /a folder/check.exe\n")
        with patch.object(runner.os, "listdir", return_value=["0"]), patch.object(runner.pathlib, "Path", return_value=self.folder):
            self.assertEqual(runner.processes("test"), [runner.Process(0, "check.exe", {"/a folder/check.exe"})])

    def test_launcher_game_and_helpers(self):
        """Check that a helper can start before the game and keep running after
        the game exits and the status file appears.
        """
        helper = SimpleNamespace(files=set())
        snapshots = [[], [helper], [self.game, helper], [helper], []]
        poll = 0

        def advance(seconds):
            nonlocal poll
            poll += 1
            if poll == 2:
                (self.folder / "status.txt").write_text("-1")

        with patch.object(runner.subprocess, "Popen") as launch, patch.object(runner, "finish") as finish, \
                patch.object(runner.time, "monotonic", lambda: poll * 0.1), patch.object(runner.time, "sleep", advance), \
                patch.object(runner, "processes", side_effect=lambda mark: snapshots[poll]) as scans:
            launch.return_value.poll.side_effect = lambda: None if poll == 0 else 0
            result = runner.run([self.program], 10, self.folder)
        finish.assert_not_called()
        self.assertEqual((result.how, result.status, result.left), ("itself", 0xffffffff, []))
        # Four polls, then two checks for helpers still leaving.
        self.assertEqual(scans.call_count, 6)

    def test_process_gone_before_its_interrupt(self):
        """A process that ends just before its Ctrl+C keeps none of the others from getting theirs."""
        asked = []

        def kill(number, _):
            asked.append(number)
            if number == 1:
                raise ProcessLookupError
        found = [self.game, SimpleNamespace(id=2, name=self.game.name, files=self.game.files)]
        with patch.object(runner, "processes", return_value=found), patch.object(runner.subprocess, "run"), \
                patch.object(runner, "PATIENCE", 0), patch.object(runner.os, "kill", kill):
            how = runner.finish([], {}, "test", {str(self.program)}, lambda limit: bool(asked), 0, self.folder, None)
        self.assertEqual((how, asked), ("interrupt", [1, 2]))

    def test_zero_limit(self):
        """At the deadline, a program still running needs an exit request."""
        for found in ([], [self.game]):
            with self.subTest(found=found), patch.object(runner.subprocess, "Popen") as launch, \
                    patch.object(runner, "processes", return_value=found), \
                    patch.object(runner, "finish", return_value="left") as finish:
                launch.return_value.poll.return_value = 0
                result = runner.run([self.program], 0, self.folder)
                self.assertEqual(finish.call_count, int(bool(found)))
                self.assertEqual(result.how, "left" if found else "itself")
                self.assertIsNone(result.status)


if __name__ == "__main__":
    unittest.main()
