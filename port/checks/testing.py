"""port/checks/testing.py: what the tests of this folder share: a line for each check, the commands that build their small
programs as the port builds the game's files and its own, and where their files go."""

import argparse
import importlib.util
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402  (tools/source_tree.py; command_test.py and pools_test.py take it from here)
CHECKS = ROOT / "port" / "checks"
OUT = ROOT / "build" / "checks" / "test"

# the command port/link.py gives this folder's C files, and the link of its Linux programs
HOST_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-w", "-mstackrealign", "-Iport/platform", "-msse2",
           "-mfpmath=sse", "-fno-pic"]
HOST_LINK = ["clang++", "--target=i686-linux-gnu", "-fuse-ld=bfd", "-no-pie", "-pthread"]

failed = []


def check(ok, what, detail=""):
    print("%s  %s%s" % ("ok  " if ok else "FAIL", what, "" if ok or not detail else ": " + detail))
    if not ok:
        failed.append(what)
    return ok


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def run(command, log, env=None, timeout=300):
    args = [str(c) for c in command]
    p = subprocess.run(args, cwd=ROOT, capture_output=True, text=True, errors="replace", timeout=timeout,
                       env=dict(os.environ, **(env or {})))
    log.write(" ".join(args) + "\n" + p.stdout + p.stderr + "\n")
    return p


def must(command, log, env=None):
    p = run(command, log, env)
    if p.returncode:
        raise RuntimeError("%s: exit %d\n%s" % (" ".join(str(c) for c in command[:3]), p.returncode,
                                                (p.stdout + p.stderr)[-2000:]))
    return p.stdout


def game_command(probe):
    """The compiler's command for a game file, as port/probe.py has it for the Linux build. The caller adds the source, and
    -c with -o or -fsyntax-only."""
    args = argparse.Namespace(compiler="clang", cc="fastcall", std="gnu++11", target="msvc-elf",
                              compat=str(ROOT / "port" / "compat"), platform=str(ROOT / "port" / "platform"),
                              host_dirs=[], game_build=True)
    cmd = probe.command(args, "-", OUT)
    return [c for c in cmd[:-1] if c != "-fsyntax-only"]


def checked_words(found):
    """Turns what run.py's settings() gives into the words for a small test program. Returns three lists: the driver's for
    every compiler call, the driver's that the link alone reads, and the game files' own. A --source is left out."""
    words = [w[1:] for w in (found["override"] or "#").split()[1:]]
    game, args, i = [], found["link_args"], 0
    while i < len(args):
        if args[i] == "--game-opt":
            game.append("-O" + args[i + 1])
            i += 1
        elif args[i].startswith("--flag="):
            game.append(args[i][len("--flag="):])
        elif args[i] == "--define":
            game.append("-D" + args[i + 1])
            i += 1
        elif args[i] == "--source":
            i += 1
        i += 1
    return [w for w in words if not w.startswith("-Wl,")], [w for w in words if w.startswith("-Wl,")], game


def link_copy(obj, log):
    """An object as port/link.py's copies are: every at sign of a name a tilde
    (the linker keeps the at sign for versions of a name)."""
    names = {line.split()[-1] for line in must(["nm", obj], log).splitlines() if line.split()}
    table = obj.with_suffix(".names")
    table.write_text("".join("%s %s\n" % (n, n.replace("@", "~")) for n in sorted(names) if "@" in n))
    copy = obj.with_name("link_" + obj.name)
    must(["objcopy", "--redefine-syms=" + str(table), obj, copy], log)
    return copy
