"""port/checks/testing.py: what the tests of this folder share: a line for each check, the commands that build their small
programs as the port builds the game's files and its own, a play with no game in it, and where their files go."""

import argparse
import importlib.util
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402  (tools/source_tree.py; command_test.py and pools_test.py take it from here)
from run import link_name  # noqa: E402  (port/checks/run.py)
CHECKS = ROOT / "port" / "checks"
OUT = ROOT / "build" / "checks" / "test"

# the command port/link.py gives this folder's C files, and the link of its Linux programs
HOST_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-w", "-mstackrealign", "-Iport/platform", "-msse2",
           "-mfpmath=sse", "-fno-pic"]
HOST_LINK = ["clang++", "--target=i686-linux-gnu", "-fuse-ld=bfd", "-no-pie", "-pthread"]

# Takes the place of port/link.py for port/play/run.py (its --link) and plays nothing. It leaves the files of a run that ended
# as ENDS says, "SECONDS STATUS", with "limit" for the status at the time limit, and in the race detector's log what SAYS has.
# The words for the end are the linker's own
STAND_IN_LINK = """import os, sys
from pathlib import Path
from types import SimpleNamespace as Made
sys.path.insert(0, %r)
from linker.run_report import Report
folder = Path(__file__).parent / "port-out" / sys.argv[sys.argv.index("--tag") + 1]
(folder / "run").mkdir(parents=True, exist_ok=True)
seconds, status = os.environ["ENDS"].split()
(folder / "progress.tsv").write_text("seconds\\tframes presented\\n0.10\\t1\\n%%s\\t9\\n" %% seconds)
if os.environ["SAYS"]:
    Path(os.environ["RACES_LOG"] + ".1").write_text(os.environ["SAYS"])
at_limit = status == "limit"
link = Made(args=Made(run=float(seconds), run_through=False), run_note="", out=folder, functions=())
game = Made(status=None if at_limit else int(status), err="",
            ended=dict(status=5, seconds=0.4, killed=False) if at_limit else {})
report = Report(link, game, folder, (None, None, ""))
report.where = str
report.say_end()
report.write()
"""
# run.py or states.py with the tests' own folder for its reports
ON_STAND_IN = """import pathlib, sys
sys.path.insert(0, %r)
import run
run.OUT = pathlib.Path(%r)
sys.exit(__import__(sys.argv[1]).main(sys.argv[2:]))
"""
A_LOG = "races of a-program\n"      # what the race detector writes in every program that it is in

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


def lines_without_room(checks):
    """The lines that races.c writes when it has no room for something. The one after which it ends the program comes first."""
    calls = re.findall(r'^\t+RACES_SAY_FULL\(((?:"[^"]*"\s*)+)\)', checks.RACES.read_text(), re.M)
    lines = ["".join(re.findall('"([^"]*)"', call)) + "\n" for call in calls]
    return sorted(lines, key=lambda line: "the program ends here" not in line)


def play_nothing(command, words, seconds, ends, says, log):
    """Runs run.py or states.py (command) with these words on the real port/play/run.py, for so many seconds, and with
    STAND_IN_LINK in the place of the game."""
    folder = OUT / "ended"
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "link.py").write_text(STAND_IN_LINK % str(ROOT / "port"))
    play = ["--no-data", "--seconds", seconds, "--link", folder / "link.py", "--port-out", folder / "port-out", "--out",
            folder / "play", "--env", "ENDS=" + ends, "--env", "SAYS=" + says]
    return run([sys.executable, "-c", ON_STAND_IN % (str(CHECKS), str(folder)), command, *words, "--", *play], log, timeout=60)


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
    game, args = [], iter(found["link_args"])
    for arg in args:
        if arg == "--game-opt":
            game.append("-O" + next(args))
        elif arg.startswith("--flag="):
            game.append(arg[len("--flag="):])
        elif arg == "--define":
            game.append("-D" + next(args))
        elif arg == "--source":
            next(args)
    return [w for w in words if not w.startswith("-Wl,")], [w for w in words if w.startswith("-Wl,")], game


def link_copy(obj, log):
    """An object as port/link.py's copies are: every at sign of a name a tilde
    (the linker keeps the at sign for versions of a name)."""
    names = {line.split()[-1] for line in must(["nm", obj], log).splitlines() if line.split()}
    table = obj.with_suffix(".names")
    table.write_text("".join("%s %s\n" % (n, link_name(n)) for n in sorted(names) if "@" in n))
    copy = obj.with_name("link_" + obj.name)
    must(["objcopy", "--redefine-syms=" + str(table), obj, copy], log)
    return copy
