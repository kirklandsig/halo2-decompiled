#!/usr/bin/env python3
"""Check when the compiler reuses cached objects and when it builds new ones.

    python3 port/compat/kept_objects_test.py

Compile a small source file with two headers in a temporary folder. Change one input at a time
and compare the result byte for byte with a fresh compile. Check how many objects enter the cache.
Requires clang and no game data. Exits with 0 if all checks pass."""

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
        """Write the file, creating its parent directories as needed.
        Set its time to ago seconds in the past. A negative value puts it in the future."""
        path = self.tree / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        os.utime(path, (time.time() - ago,) * 2)

    def compile(self, *more, kept=None, tree=None):
        """Return the object bytes, or None if no object is produced.
        Use the trial's cache by default, a supplied cache path, or kept=False to bypass the cache."""
        made = (tree or self.tree) / "thing.o"
        made.unlink(missing_ok=True)
        env = {name: value for name, value in os.environ.items() if name != "HALO2_PORT_KEPT_OBJECTS"}
        if kept is not False:
            env["HALO2_PORT_KEPT_OBJECTS"] = str(kept or self.kept)
        subprocess.run([sys.executable, "-B", str(HERE / "float_unit.py"), "clang++"] + FLAGS +
                       ["-O2", *more, "-c", "-o", "thing.o", "src/thing.cpp"],
                       cwd=tree or self.tree, env=env, capture_output=True)
        return made.read_bytes() if made.exists() else None

    def objects(self):
        return sorted(self.kept.rglob("*.o"))

    def check(self, what, right):
        self.bad += not right
        print("%s: %s" % ("ok" if right else "FAIL", what))

    def after(self, what, expected_new_objects, *more, **options):
        """Compare the result with a fresh compile and check the expected increase in cached objects."""
        before = len(self.objects())
        got = self.compile(*more, **options)
        self.check(what, got is not None and got == self.compile(*more, kept=False, tree=options.get("tree")) and
                   len(self.objects()) - before == expected_new_objects)


def check_finding(trial):
    """The same compile takes the kept object, and makes it again once that is gone."""
    trial.after("the first compile is kept", 1)
    trial.after("the second is found", 0)
    kept = trial.objects()[0]
    kept.write_bytes(b"from the kept ones")
    trial.check("and comes from there", trial.compile() == b"from the kept ones")
    kept.unlink()
    trial.after("one that is gone is made again", 1)


def check_changes(trial):
    """Another text in any file that is read, or another command, needs an object of its own."""
    trial.write("second/inner.h", "#define NUMBER 5.0f\n", ago=7200)
    trial.after("a header's header with another text, though an older time", 1)
    trial.write("second/inner.h", FILES["second/inner.h"])
    trial.after("and with the first text again", 0)
    # Adding a header in an earlier -I directory changes the cache key.
    # The quoted include in second/outer.h still finds second/inner.h beside it.
    trial.write("first/inner.h", "#define NUMBER 7.0f\n")
    trial.after("a new header ahead of it in the search", 1)
    (trial.tree / "first/inner.h").unlink()
    trial.after("and without it again", 0)
    trial.after("another word in the command", 1, "-DNUMBERS=2")
    trial.write("src/thing.cpp", FILES["src/thing.cpp"].replace("a *", "a +"))
    trial.after("another source", 1)
    trial.write("src/thing.cpp", FILES["src/thing.cpp"])


def check_another_tree(trial):
    """The place of the tree does not count: moved elsewhere, it takes the kept object all the same."""
    beside = trial.tree.with_name("another tree")
    trial.tree.rename(beside)
    trial.after("the same files in another place", 0, tree=beside)
    beside.rename(trial.tree)


def check_what_is_not_kept(trial):
    """Nothing is kept of a compile that failed or whose files may have changed on the way."""
    trial.write("second/inner.h", "#define NUMBER 9.0f\n", ago=-1)
    trial.after("a header that may have changed during the compile is not kept", 0)
    trial.write("second/inner.h", "#define NUMBER nothing\n")
    trial.check("a file that does not compile is refused each time",
                trial.compile() is None and trial.compile() is None)
    trial.write("second/inner.h", FILES["second/inner.h"])


def check_folders(trial):
    """Check that the compiler finds an object in the trial's cache and puts a new one in the first folder.
    The variable first_cache names the first folder in the search list.
    Check that it can also compile without a usable cache folder."""
    first_cache = trial.kept.with_name("first cache")
    both = "%s%s%s" % (first_cache, os.pathsep, trial.kept)
    trial.compile("-DNUMBERS=4")
    trial.check("two folders: found in the second",
                trial.compile("-DNUMBERS=4", kept=both) is not None and not first_cache.exists())
    trial.check("and a new one goes into the first",
                trial.compile("-DNUMBERS=5", kept=both) is not None and len(list(first_cache.rglob("*.o"))) == 1)
    no_folder = trial.kept.with_name("a file")
    no_folder.write_text("")
    trial.check("without a folder it can use it compiles all the same",
                trial.compile(kept=no_folder) == trial.compile(kept=False))


def check_trim(trial):
    """Trimming deletes kept objects down to a size, and the next compile still gives the right one."""
    left = kept_objects.trim(trial.kept, 3000)
    trial.check("a trim keeps to its size and leaves an object", left <= 3000 and trial.objects() != [])
    trial.check("and a compile after it gives the same object", trial.compile() == trial.compile(kept=False))
    trial.check("nothing is left beside an object", sorted(p.name for p in trial.tree.iterdir()) ==
                ["first", "second", "src", "thing.o"])


def main():
    with tempfile.TemporaryDirectory(prefix="kept-objects-") as folder:
        trial = Trial(folder)
        # Each check uses the objects that those before it kept, and puts the source and the headers back as it found them.
        for check in (check_finding, check_changes, check_another_tree, check_what_is_not_kept, check_folders, check_trim):
            check(trial)
    print("kept objects: %s" % ("everything passes" if not trial.bad else "%d FAIL" % trial.bad))
    return 1 if trial.bad else 0


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    sys.exit(main())
