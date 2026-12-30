#!/usr/bin/env python3
"""Checks the platform layer's record layouts (layout_test.c) in five forms.
A form is one compiler, language and 32-bit x86 target: the game's C++ with
clang for three targets and with GCC, and the host's C with clang. The checks
are made by the compiler, so nothing is run and no game data is needed:

    python3 port/platform/test.py

The C++ forms take their flags from port/probe.py, which compiles the game's
own files. So a flag that moves a field there is seen here. Exits 1 when a
form fails."""
import importlib.util
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
SOURCE = os.path.join("port", "platform", "layout_test.c")


def load_probe():
    """Load port/probe.py so the layout checks use the game's compiler flags."""
    sys.dont_write_bytecode = True
    spec = importlib.util.spec_from_file_location("platform_probe", os.path.join(ROOT, "port", "probe.py"))
    probe = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(probe)
    return probe


def forms():
    """(name, command) for each form the layout test checks."""
    probe = load_probe()
    includes = ["-iquote", "port/platform"] + probe.includes(probe.settings())
    out = []
    for target in ("msvc-elf", "msvc", "linux"):
        out.append(("the game's C++, %s target" % target,
                    ["clang"] + probe.CLANG_TARGETS[target] + probe.CLANG_COMMON + includes + ["-x", "c++", SOURCE]))
    out.append(("the game's C++, GCC", ["g++"] + probe.GCC_FLAGS + includes + ["-x", "c++", SOURCE]))
    out.append(("the host's C", ["clang", "--target=i686-linux-gnu", "-std=c99", "-fms-extensions", "-fsyntax-only",
                                 "-Iport/platform", "-x", "c", SOURCE]))
    return out


def run(command):
    """Run the compiler from the repository root and capture its output and diagnostics."""
    return subprocess.run(command, cwd=ROOT, capture_output=True, text=True, timeout=120)


def checks_of(command):
    """How many of layout_test.c's checks are in this form of it: each declares a type with a name of its own."""
    p = run([word for word in command if word != "-fsyntax-only"] + ["-E", "-P"])
    return len(re.findall(r"\btypedef char (?:size|place)_line_\d+\[", p.stdout))


def main():
    failed = 0
    layouts = forms()
    for name, command in layouts:
        p = run(command)
        print("%-7s %s: %d sizes and places" % ("ok" if p.returncode == 0 else "FAILED", name, checks_of(command)))
        if p.returncode:
            failed += 1
            print("        " + "\n        ".join((p.stdout + p.stderr).splitlines()[:20]))
    print("%d of %d forms failed" % (failed, len(layouts)))
    return 1 if failed else 0


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    sys.exit(main())
