#!/usr/bin/env python3
"""Check that a link knows when the tree has changed since (made_of.py), and that the tests and the app's builder then
refuse it."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.dont_write_bytecode = True
import link_arm
import made_of

ROOT = made_of.ROOT
# each program's command without its last word, and what that word is: the TAG of the link to refuse, or the LIBRARY in its
# folder. OUT stands for an empty folder.
PROGRAMS = [
    (["port/compat/not_x86/family_test.py", "--app", "--tag"], "TAG"),
    (["port/compat/not_x86/family_test.py", "qos", "--tag"], "TAG"),
    (["port/android/test.py", "no-ndk", "--tag"], "TAG"),
    (["port/android/build_app.py", "OUT", "--sdk", "no-sdk", "--jdk", "no-jdk", "--library"], "LIBRARY"),
]


class ListTest(unittest.TestCase):
    """The list on a small tree of its own."""

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.root = Path(self.folder.name)
        for path, text in {
            "src/game.cpp": '#include "game.h"\n', "include/game.h": "#  include <deep/inner.h>\n", "include/deep/inner.h": "one\n",
            "port/host/part.c": '#include "../other/records.h"\n#include <stdio.h>\n', "port/other/records.h": "two\n",
            "port/other/part_test.h": "a test's own\n", "port/third/inner.h": "another of that name\n",
        }.items():
            (self.root / path).parent.mkdir(parents=True, exist_ok=True)
            (self.root / path).write_text(text)
        self.made = made_of.Tree(self.root).read_files(["src/game.cpp", "port/host/part.c"])
        self.out = self.root / "build"
        self.out.mkdir()
        made_of.write(self.out, self.made)

    def test_files(self):
        """The list has the sources and what they include, however deep, and nothing else."""
        self.assertEqual(sorted(self.made), ["include/deep/inner.h", "include/game.h", "port/host/part.c",
                                             "port/other/records.h", "src/game.cpp"])
        self.assertEqual(made_of.read(self.out), self.made)

    def test_whole_path(self):
        """A file whose #include line has a header's whole path counts that header."""
        source = self.root / "tried.c"
        source.write_text('#include "%s/port/other/records.h"\n' % self.root)
        self.assertEqual(sorted(made_of.Tree(self.root).read_files([source])), sorted([str(source), "port/other/records.h"]))

    def test_unchanged(self):
        """The same contents pass, also written anew, and so does a change of a file that the link does not read."""
        (self.root / "port/other/records.h").write_text("two\n")
        (self.root / "port/other/part_test.h").write_text("another\n")
        made_of.require_current(self.out, "", self.root)

    def test_changed(self):
        """A changed header of a header and a file that is gone are named."""
        (self.root / "include/deep/inner.h").write_text("three\n")
        (self.root / "port/host/part.c").unlink()
        with self.assertRaises(SystemExit) as ended:
            made_of.require_current(self.out, "link it so", self.root)
        for word in ("include/deep/inner.h", "port/host/part.c", "link it so"):
            self.assertIn(word, str(ended.exception))
        self.assertNotIn("records.h", str(ended.exception))

    def test_no_list(self):
        """A link without a list, as one that failed, is refused."""
        made_of.forget(self.out)
        with self.assertRaises(SystemExit):
            made_of.require_current(self.out, "", self.root)


class TreeTest(unittest.TestCase):
    """The list and the programs on this tree."""

    def test_records_of_the_app(self):
        """The app's library is made of the header with its records, and each file that is always counted is there."""
        made = made_of.Tree().read_files(["port/compat/not_x86/app_image.c", *link_arm.OWN_HEADERS])
        for path in ("port/compat/not_x86/app_internal.h", "port/compat/not_x86/app.h", *link_arm.OWN_HEADERS, *made_of.ALWAYS):
            self.assertIn(path, made)

    def test_programs_refuse(self):
        """A library with an older header is refused by both suites and the builder, before they build anything."""
        (ROOT / "build/port").mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=ROOT / "build/port") as folder, tempfile.TemporaryDirectory() as out:
            (Path(folder) / "objects.rsp").write_text("")
            made_of.write(folder, {"port/compat/not_x86/app_internal.h": "0" * 40})
            for words, kind in PROGRAMS:
                last = Path(folder).name if kind == "TAG" else folder + "/libgame.so"
                command = [out if word == "OUT" else word for word in words] + [last]
                done = subprocess.run([sys.executable, "-B", *command], cwd=ROOT, capture_output=True, text=True, timeout=60)
                with self.subTest(program=words[0]):
                    self.assertEqual(done.returncode, 1)
                    self.assertIn("changed since then: port/compat/not_x86/app_internal.h", done.stderr)
                    self.assertIn("link_arm.py --arm64", done.stderr)
                    self.assertIn("--tag " + Path(folder).name, done.stderr)

    def test_kept_objects_of_the_game(self):
        """--keep-game refuses objects of the game that were made of other files."""
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
            (Path(folder) / "old-game/obj").mkdir(parents=True)
            made_of.write(Path(folder) / "old-game", {"src/main.cpp": "0" * 40})
            link = link_arm.ArmLink.__new__(link_arm.ArmLink)
            link.sources, link.out = made_of, Path(folder) / "new"          # (link_arm.py loads the module so)
            link.args = unittest.mock.Mock(keep_game="old", tag="new", android=None)
            with patch.object(subprocess, "run") as run, self.assertRaises(SystemExit) as ended:
                link.make_game_objects()
            run.assert_not_called()
            self.assertIn("leave out --keep-game", str(ended.exception))


if __name__ == "__main__":
    unittest.main()
