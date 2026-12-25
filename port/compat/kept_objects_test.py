#!/usr/bin/env python3
"""port/compat/kept_objects_test.py: kept_objects.py's tests.

    python3 port/compat/kept_objects_test.py

A small game file with two headers, compiled over and over in a folder of its own while one thing after another changes. An
object is to come from the kept ones exactly when nothing that it is made of has changed, and is then the same, byte for
byte, as the one a compile makes. Needs clang; no game data. The exit status is 0 when everything agrees."""

import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
import kept_objects

FLAGS = ["--target=i686-pc-windows-msvc-elf", "-fms-extensions", "-w", "-Ifirst", "-Isecond"]
FILES = {"src/thing.cpp": '#include "outer.h"\nfloat f(float a) { return a * NUMBER; }\n',
         "second/outer.h": '#include "inner.h"\n', "second/inner.h": "#define NUMBER 3.0f\n"}


class Trial:
    """A small tree and its kept objects."""

    def __init__(self, folder):
        self.tree, self.kept, self.bad = Path(folder) / "a tree", Path(folder) / "kept", 0
        for name, text in FILES.items():
            self.write(name, text)

    def write(self, name, text, ago=60):
        path = self.tree / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        os.utime(path, (time.time() - ago,) * 2)

    def compile(self, *more, kept=None, tree=None):
        """The object, or None where the compile refuses."""
        made = (tree or self.tree) / "thing.o"
        made.unlink(missing_ok=True)
        env = {name: value for name, value in os.environ.items() if name != "HALO2_PORT_KEPT_OBJECTS"}
        if kept is not False:
            env["HALO2_PORT_KEPT_OBJECTS"] = str(kept or self.kept)
        subprocess.run([sys.executable, "-B", str(HERE / "float_unit.py"), "clang++"] + FLAGS + ["-O2", *more, "-c", "-o",
                       "thing.o", "src/thing.cpp"], cwd=tree or self.tree, env=env, capture_output=True)
        return made.read_bytes() if made.exists() else None

    def objects(self):
        return sorted(self.kept.rglob("*.o"))

    def check(self, what, right):
        self.bad += not right
        print("%s: %s" % ("ok" if right else "FAIL", what))

    def after(self, what, comes_anew, *more, **options):
        """Compiles again. COMES_ANEW: whether a new object has to join the kept ones. The object is right in any case."""
        before = len(self.objects())
        got = self.compile(*more, **options)
        self.check(what, got is not None and got == self.compile(*more, kept=False, tree=options.get("tree")) and
                   len(self.objects()) - before == comes_anew)


def main():
    with tempfile.TemporaryDirectory(prefix="kept-objects-") as folder:
        trial = Trial(folder)
        trial.after("the first compile is kept", 1)
        trial.after("the second is found", 0)
        kept = trial.objects()[0]
        kept.write_bytes(b"from the kept ones")
        trial.check("and comes from there", trial.compile() == b"from the kept ones")
        kept.unlink()
        trial.after("one that is gone is made again", 1)
        trial.write("second/inner.h", "#define NUMBER 5.0f\n", ago=7200)
        trial.after("a header's header with another text, though an older time", 1)
        trial.write("second/inner.h", FILES["second/inner.h"])
        trial.after("and with the first text again", 0)
        trial.write("first/inner.h", "#define NUMBER 7.0f\n")
        trial.after("a new header ahead of it in the search", 1)
        (trial.tree / "first/inner.h").unlink()
        trial.after("and without it again", 0)
        trial.after("another word in the command", 1, "-DNUMBERS=2")
        trial.write("src/thing.cpp", FILES["src/thing.cpp"].replace("a *", "a +"))
        trial.after("another source", 1)
        trial.write("src/thing.cpp", FILES["src/thing.cpp"])
        beside = Path(folder) / "another tree"
        (trial.tree).rename(beside)
        trial.after("the same files in another place", 0, tree=beside)
        beside.rename(trial.tree)
        trial.write("second/inner.h", "#define NUMBER 9.0f\n", ago=-1)
        trial.after("a header that may have changed during the compile is not kept", 0)
        trial.write("second/inner.h", "#define NUMBER nothing\n")
        trial.check("a file that does not compile is refused each time", trial.compile() is None and trial.compile() is None)
        trial.write("second/inner.h", FILES["second/inner.h"])
        second = Path(folder) / "a second"
        trial.compile("-DNUMBERS=4")
        trial.check("two folders: found in the second", trial.compile("-DNUMBERS=4", kept="%s%s%s" % (second, os.pathsep, trial.kept))
                    is not None and not second.exists())
        trial.check("and a new one goes into the first", trial.compile("-DNUMBERS=5", kept="%s%s%s" % (second, os.pathsep, trial.kept))
                    is not None and len(list(second.rglob("*.o"))) == 1)
        no_folder = Path(folder) / "a file"
        no_folder.write_text("")
        trial.check("without a folder it can use it compiles all the same",
                    trial.compile(kept=no_folder) == trial.compile(kept=False))
        left = kept_objects.trim(trial.kept, 3000)
        trial.check("a trim leaves what was used last", left <= 3000 and trial.objects() != [])
        trial.check("and what it took is made again", trial.compile() == trial.compile(kept=False))
        trial.check("nothing is left beside an object", sorted(p.name for p in trial.tree.iterdir()) ==
                    ["first", "second", "src", "thing.o"])
    print("kept objects: %s" % ("everything passes" if not trial.bad else "%d FAIL" % trial.bad))
    return 1 if trial.bad else 0


if __name__ == "__main__":
    sys.exit(main())
