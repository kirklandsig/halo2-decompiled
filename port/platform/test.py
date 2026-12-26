#!/usr/bin/env python3
"""Checks the platform layer's record layouts (layout_test.c) in every form
the port's builds read the headers in. The checks are made by the compiler,
so nothing is run and no game data is needed:

    python3 port/platform/test.py

The game's own forms take the probe's flags (port/probe.py), so a flag that
moves a field there is seen here. Exits 1 when a form fails."""
import importlib.util
import os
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
    """(name, command) for each way the headers are read."""
    probe = load_probe()
    includes = ["-iquote", "port/platform"] + probe.INCLUDES
    out = []
    for target in ("msvc-elf", "msvc", "linux"):
        out.append(("the game's C++, %s target" % target,
                    ["clang"] + probe.CLANG_TARGETS[target] + probe.CLANG_COMMON + includes + ["-x", "c++", SOURCE]))
    out.append(("the game's C++, GCC", ["g++"] + probe.GCC_FLAGS + includes + ["-x", "c++", SOURCE]))
    out.append(("the host's C", ["clang", "--target=i686-linux-gnu", "-std=c99", "-fms-extensions", "-fsyntax-only",
                                 "-Iport/platform", "-x", "c", SOURCE]))
    return out


def main():
    failed = 0
    for name, command in forms():
        p = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, timeout=120)
        print("%-7s %s" % ("ok" if p.returncode == 0 else "FAILED", name))
        if p.returncode:
            failed += 1
            print("        " + "\n        ".join((p.stdout + p.stderr).splitlines()[:20]))
    with open(os.path.join(ROOT, SOURCE)) as f:
        lines = f.read().splitlines()
    print("%d sizes and places in each form; %d of %d forms failed" % (
        sum(line.startswith(("SIZE(", "PLACE(")) for line in lines), failed, len(forms())))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
