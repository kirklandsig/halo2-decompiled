#!/usr/bin/env python3
"""port/online/full_house_plans_test.py: build and run full_house_plans_test.cpp.
It checks the full house test's own planning in a made-up world: whom the host
puts where, what its drivers do, which copies hear of a meeting, whom a copy may
still hear, and whether a crate has ground under it.

    python3 port/online/full_house_plans_test.py                # needs no game data, some seconds
    python3 port/online/full_house_plans_test.py --online DIR   # the full house test's files from DIR

Needs Linux and the port's compiler. Output: build/port/full-house-plans/. Exit status 0 when every check passes."""
import argparse
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.append(os.path.join(ROOT, "port"))
import build_test  # noqa: E402
NAME = "full_house_plans_test"


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--online", default=HERE, metavar="DIR", help="the folder whose files are tested (default: this one)")
    ap.add_argument("--tag", default="full-house-plans", help="output folder under build/port (default: full-house-plans)")
    args = ap.parse_args()
    out = os.path.join(ROOT, "build", "port", args.tag)
    os.makedirs(out, exist_ok=True)
    # Build from a copy in the output folder. The compiler looks for a header beside the source file first,
    # so the headers of this folder would hide those of --online DIR.
    source = shutil.copy(os.path.join(HERE, NAME + ".cpp"), out)
    options = argparse.Namespace(compiler="clang", target="msvc-elf", std="gnu++11", cc="fastcall", host_headers=False)
    command = build_test.compile_command(build_test.load_probe(ROOT), options, source)
    object_file = os.path.join(out, NAME + ".o")
    program = os.path.join(out, NAME)
    # Search DIR first, then this folder for missing headers.
    # Suppress warnings because the test headers define more than these checks use.
    for step in (command[:-1] + ["-iquote", os.path.abspath(args.online), "-iquote", HERE, "-w", command[-1], "-o", object_file],
                 ["clang++", "--target=i686-linux-gnu", "-fuse-ld=bfd", "-no-pie", object_file, "-o", program, "-lm"]):
        p = subprocess.run(step, cwd=ROOT, capture_output=True, text=True)
        if p.returncode:
            print(p.stderr[-3000:])
            return 1
    return subprocess.run([program], timeout=60).returncode


if __name__ == "__main__":
    sys.exit(main())
