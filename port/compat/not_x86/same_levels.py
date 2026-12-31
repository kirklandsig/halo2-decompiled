#!/usr/bin/env python3
"""port/compat/not_x86/same_levels.py: the same play on a PC and on ARM, and the game's state compared after every tick.

    python3 port/compat/not_x86/same_levels.py --data DIR --xbe FILE                  # the 15 levels of the campaign
    python3 port/compat/not_x86/same_levels.py --data DIR --xbe FILE --split-screen   # four players, a game of each type
    python3 port/compat/not_x86/same_levels.py --data DIR --xbe FILE --target arm     # on 32-bit ARM

port/checks/states.py does this for two PC programs, and its page (port/checks/docs/two_builds.md) says what a play is, what is
held still in it and what the summary's lines mean. The gamepads play by the tick, each level is won and each game over after
--ticks, and port/checks/host/states.cpp writes the state's sums. Here one program is the player's Linux program and the other
the ARM one in an emulator. The PC's plays twice: what differs between these two runs is the clock's doing.

DIR is the folder with the game's maps folder, FILE the player's default.xbe; both are only read. The programs are built in
build/port/same-levels and same-levels-TARGET, and a later call builds only what has changed (--keep-game: none of ARM's game
files). build/port/same-levels/play has each run's lines, its log and summary.txt; the drives of a run are deleted.

Needs what README.md beside this file names. The exit status is 1 when a table differs between the PC and ARM alone."""

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.dont_write_bytecode = True
sys.path[:0] = [str(ROOT / "port" / "checks"), str(ROOT / "port" / "compat" / "not_x86")]
import states                                   # noqa: E402
import states_compare                           # noqa: E402
from same_answers import KINDS                  # noqa: E402

PC = "same-levels"                  # the PC program's folder in build/port
OUT = ROOT / "build" / "port" / PC / "play"
# Both links take the recorder of the game's state in place of the file that starts the game. It includes that file.
START_FILE, RECORDER = states.states_windows.START, states.SOURCE
# The one system call among the functions that the recorder stands in front of (states.NAMES). An ARM object calls it by
# its plain name, GetTickCount.
CLOCK = "_GetTickCount@0"
RUNS = ("pc", "pc-again", "arm")
# Tables that change only when a picture is drawn, besides those of states_compare.SEEN. The emulator draws fewer pictures
# than the PC.
DRAWN = {"antenna", "liquid"}
# The recorder's function that writes a line, and the same for ARM, where the game's code passes a variable list of values
# as one address (docs/arm64.md).
FORMAT = re.compile(r"^int __cdecl states_format\(.*$", re.M)
FORMAT_ON_ARM = """int __cdecl _vsnprintf(char *out, unsigned int size, const char *format, __builtin_va_list values);
static int __cdecl states_format(char *out, unsigned int size, const char *format, ...)
{
	__builtin_va_list values;
	__builtin_va_start(values, format);
	int length = _vsnprintf(out, size, format, values);
	__builtin_va_end(values);
	return length;
}"""


# --------------------------------------------------------------- the programs

def on_arm(name):
    """Return the text with the game's names as an ARM object has them. The letter after @@Y says how a function is called:
    G for the stack and I for registers on a PC, A for the one way that ARM has."""
    return re.sub(r"@@Y[IG]", "@@YA", name.replace(CLOCK, CLOCK.strip("_").split("@")[0]))


def recorder_on_arm():
    """Write the recorder's source for the ARM program into the build's folder and return its path. The copy includes the
    same files as the original."""
    text, count = FORMAT.subn(lambda m: FORMAT_ON_ARM, on_arm((ROOT / RECORDER).read_text()))
    if count != 1:
        sys.exit("same_levels.py: %s has another way to write its lines than this program knows" % RECORDER)
    folder = ROOT / "build" / "port" / PC
    path = folder / "states_on_arm.cpp"
    path.write_text(re.sub(r'#include "((?:\.\./)*[\w./]*\.(?:cpp|h))"', lambda m: include_from(m, folder), text))
    return path


def include_from(include, folder):
    """Return an #include line whose path counts from the recorder with the same file's path from folder. A line that names
    no such file stays as it is."""
    path = (ROOT / RECORDER).parent / include.group(1)
    return '#include "%s"' % os.path.relpath(path, folder) if path.exists() else include.group(0)


def built(words, name, **options):
    """Run one of the port's two link scripts and keep its report in the play's folder. End the program if it fails."""
    log = OUT / ("link-%s.txt" % name)
    print("same_levels: links the program for %s" % name, flush=True)
    with open(log, "w") as file:
        status = subprocess.run([sys.executable] + words, cwd=ROOT, stdout=file, stderr=subprocess.STDOUT, **options).returncode
    if status:
        sys.exit("same_levels.py: the link ends with %d; %s says why" % (status, log.relative_to(ROOT)))


def build(args):
    """Build both programs. Return {run: the command that starts it}."""
    jobs = ["--jobs", str(args.jobs)]
    built(["port/link.py", "--compiler", "clang", "--tag", PC, "--game-opt", "2", "--port-opt", "3", "--reuse", "--source",
           "%s=%s" % (START_FILE, RECORDER)] + jobs, "pc", env=states.environment())
    tag = "%s-%s" % (PC, args.target)
    words = ["port/compat/not_x86/link_arm.py", "--pc", PC, "--tag", tag, "--source",
             "%s=%s" % (START_FILE, recorder_on_arm().relative_to(ROOT))] + jobs
    words += ["--arm64"] * (args.target != "arm") + ["--keep-game"] * args.keep_game
    # In an ARM link the names of an object have ~ for @.
    words += ["--link-flag=-Wl,--wrap=" + on_arm(name).replace("@", "~") for name in states.NAMES]
    built(words, args.target)
    folder = ROOT / "build" / "port"
    pc = [str(folder / PC / "image-run.elf")]
    *_, emulator = KINDS[args.target]
    return {"pc": pc, "pc-again": pc, "arm": emulator + [str(folder / tag / "game-arm.elf")]}


# ------------------------------------------------------------------- the play

def settings(args, name, drives):
    """Return a run's whole environment. Only PATH comes from this process."""
    script = ROOT / "port/play/scripts/campaign.txt"
    if args.split_screen:
        script = OUT / "menus.txt"
        script.write_text(states.menus_script(4, split_screen=True))
    # PLAY is the number of gamepads that play, GAMES the number of matches after which the program ends.
    play = {"PLAY": 4, "GAMES": len(states.MAPS)} if args.split_screen else {"PLAY": 1}
    told = {"HALO2_PORT_CHECKS_STATES_" + key: str(value) for key, value in dict(play, LEVEL=args.ticks).items()}
    return dict(told, PATH=os.environ["PATH"], HOME=str(drives), HALO2_PORT_ROOT=str(drives / "root"),
                HALO2_PORT_INPUT_DIR=str(drives / "input"), HALO2_PORT_FRAME_FILE=str(drives / "frame.bmp"),
                HALO2_PORT_DRIVE_D=str(args.data.resolve()), HALO2_PORT_XBE=str(args.xbe.resolve()),
                HALO2_PORT_GAMEPAD_SCRIPT=str(script), HALO2_PORT_CHECKS_STATES=str(OUT / (name + ".tsv")),
                HALO2_PORT_WINDOW="0", SDL_VIDEODRIVER="dummy", PORT_ONLINE_ADDRESS="off",
                # Few pictures, drawn by the processor. Both take one table of reciprocals, where a PC has its own.
                HALO2_PORT_GRAPHICS="software", HALO2_PORT_DRAW_FRAMES="20s", HALO2_PORT_RASTER_THREADS="2",
                HALO2_PORT_RECIPROCAL="table")


def play(args, programs):
    """Play the three runs side by side until each has ended by itself or --seconds are over. Return {run: its lines}."""
    going = {}
    try:
        for name in RUNS:
            drives = OUT / ("drives-" + name)
            shutil.rmtree(drives, ignore_errors=True)
            for folder in ("root", "input"):
                (drives / folder).mkdir(parents=True)
            (OUT / (name + ".tsv")).unlink(missing_ok=True)
            with open(OUT / (name + ".log"), "w") as log:
                going[name] = subprocess.Popen(["timeout", "-k", "20", str(args.seconds)] + programs[name], cwd=ROOT, stdout=log,
                                               stderr=subprocess.STDOUT, env=settings(args, name, drives))
        for name, run in going.items():
            print("same_levels: %s ended with %d" % (name, run.wait()), flush=True)
    finally:
        for name, run in going.items():
            if run.poll() is None:
                run.terminate()
                run.wait()
            shutil.rmtree(OUT / ("drives-" + name), ignore_errors=True)   # has copies of the player's maps
    return {name: states_compare.read_states(OUT / (name + ".tsv")) for name in RUNS}


def summary(runs):
    """Print how the runs compare and keep it in summary.txt. Return 1 if a table differs between the PC and ARM alone."""
    states_compare.SEEN |= DRAWN
    lines, apart = states_compare.compare(runs["pc"], runs["arm"], runs["pc-again"])
    print("\n".join(lines))
    (OUT / "summary.txt").write_text("\n".join(lines) + "\n")
    return 1 if apart else 0


def command_line():
    """Read this program's options."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--data", type=Path, required=True, metavar="DIR", help="the folder that holds the player's maps folder")
    ap.add_argument("--xbe", type=Path, required=True, metavar="FILE", help="the player's own default.xbe")
    ap.add_argument("--target", choices=("arm64-32", "arm"), default="arm64-32", help="64-bit ARM with 4-byte addresses, or "
                    "32-bit ARM (default: arm64-32)")
    ap.add_argument("--split-screen", action="store_true", help="a game of each of the seven types for four players on one "
                    "screen, each on another map, in the campaign's place")
    ap.add_argument("--ticks", type=int, default=400, help="how long each level or game is (default: 400)")
    ap.add_argument("--seconds", type=int, default=2700, help="the longest that a run may take (default: 2700)")
    ap.add_argument("--jobs", type=int, default=8, help="files compiled at once (default: 8)")
    ap.add_argument("--keep-game", action="store_true", help="take the ARM objects of the game's files as the last call left them")
    return ap.parse_args()


def main():
    args = command_line()
    OUT.mkdir(parents=True, exist_ok=True)
    return summary(play(args, build(args)))


if __name__ == "__main__":
    sys.exit(main())
