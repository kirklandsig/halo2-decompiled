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

Needs what README.md beside this file names. The exit status is 1 when a table differs between the PC and ARM alone, and when
a run stopped early: a fault that both programs have shows no difference."""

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

PC = "same-levels"
OUT = ROOT / "build" / "port" / PC / "play"
START, RECORDER = states.states_windows.START, states.SOURCE
CLOCK = "_GetTickCount@0"           # the one function in front of a system call, which has no letters on ARM
RUNS = ("pc", "pc-again", "arm")
# tables that only a drawn picture moves, beside those of states_compare.SEEN: the emulator draws fewer pictures than the PC
DRAWN = {"antenna", "liquid"}
# tables that hold copies of a place on a path, whose last two bytes nobody sets or reads: every run of one program has there
# what its stack held, and the other program has something else. What an actor does shows in the objects' places
HALF_SET = {"actor", "dynamic_firing_points", "prop", "tracking"}
# an ARM program hands its game code's open lists of values over as one address (docs/arm64.md)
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
    """The text with the game's names as an ARM object has them: there is one way to call a function."""
    return re.sub(r"@@Y[IG]", "@@YA", name.replace(CLOCK, CLOCK.strip("_").split("@")[0]))


def recorder_on_arm():
    """The recorder's source as the ARM program gets it: a copy in the build's folder, which includes the original's neighbours."""
    text, count = FORMAT.subn(lambda m: FORMAT_ON_ARM, on_arm((ROOT / RECORDER).read_text()))
    if count != 1:
        sys.exit("same_levels.py: %s has another way to write its lines than this program knows" % RECORDER)
    folder = ROOT / "build" / "port" / PC
    path = folder / "states_on_arm.cpp"
    path.write_text(re.sub(r'#include "((?:\.\./)*[\w./]*\.(?:cpp|h))"', lambda m: neighbour(m, folder), text))
    return path


def neighbour(include, folder):
    """An include of a file by its way from the recorder, now with the way from the copy's folder; another stays as it is."""
    path = (ROOT / RECORDER).parent / include.group(1)
    return '#include "%s"' % os.path.relpath(path, folder) if path.exists() else include.group(0)


def built(words, name, **options):
    """Runs one of the port's two links; its report is in the play's folder. Ends the program where the link fails."""
    log = OUT / ("link-%s.txt" % name)
    print("same_levels: links the program for %s" % name, flush=True)
    with open(log, "w") as file:
        status = subprocess.run([sys.executable] + words, cwd=ROOT, stdout=file, stderr=subprocess.STDOUT, **options).returncode
    if status:
        sys.exit("same_levels.py: the link ends with %d; %s says why" % (status, log.relative_to(ROOT)))


def build(args):
    """Both programs: {run: the words that start it}"""
    jobs = ["--jobs", str(args.jobs)]
    built(["port/link.py", "--compiler", "clang", "--tag", PC, "--game-opt", "2", "--port-opt", "3", "--reuse", "--source",
           "%s=%s" % (START, RECORDER)] + jobs, "pc", env=states.environment())
    tag = "%s-%s" % (PC, args.target)
    words = ["port/compat/not_x86/link_arm.py", "--pc", PC, "--tag", tag, "--source",
             "%s=%s" % (START, recorder_on_arm().relative_to(ROOT))] + jobs
    words += ["--arm64"] * (args.target != "arm") + ["--keep-game"] * args.keep_game
    # (an object's names have ~ for @ in an ARM link)
    words += ["--link-flag=-Wl,--wrap=" + on_arm(name).replace("@", "~") for name in states.NAMES]
    built(words, args.target)
    folder = ROOT / "build" / "port"
    pc = [str(folder / PC / "image-run.elf")]
    return {"pc": pc, "pc-again": pc, "arm": KINDS[args.target][3] + [str(folder / tag / "game-arm.elf")]}


# ------------------------------------------------------------------- the play

def settings(args, name, drives):
    """All that a run is told: nothing of this process's environment but the way to the programs."""
    script = ROOT / "port/play/scripts/campaign.txt"
    if args.split_screen:
        script = OUT / "menus.txt"
        script.write_text(states.menus_script(4, split_screen=True))
    play = {"PLAY": 4, "GAMES": len(states.MAPS)} if args.split_screen else {"PLAY": 1}
    told = {"HALO2_PORT_CHECKS_STATES_" + key: str(value) for key, value in dict(play, LEVEL=args.ticks).items()}
    return dict(told, PATH=os.environ["PATH"], HOME=str(drives), HALO2_PORT_ROOT=str(drives / "root"),
                HALO2_PORT_INPUT_DIR=str(drives / "input"), HALO2_PORT_FRAME_FILE=str(drives / "frame.bmp"),
                HALO2_PORT_DRIVE_D=str(args.data.resolve()), HALO2_PORT_XBE=str(args.xbe.resolve()),
                HALO2_PORT_GAMEPAD_SCRIPT=str(script), HALO2_PORT_CHECKS_STATES=str(OUT / (name + ".tsv")),
                HALO2_PORT_WINDOW="0", SDL_VIDEODRIVER="dummy", PORT_ONLINE_ADDRESS="off",
                # few pictures, by the processor; and one table of reciprocals for both, where a PC has its own
                HALO2_PORT_GRAPHICS="software", HALO2_PORT_DRAW_FRAMES="20s", HALO2_PORT_RASTER_THREADS="2",
                HALO2_PORT_RECIPROCAL="table")


def play(args, programs):
    """The three runs side by side, until each has ended itself or --seconds are over: ({run: its lines}, whether all came to
    the last tick by themselves)"""
    going, whole = {}, True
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
            whole = whole and run.returncode == 0
    finally:
        for name, run in going.items():
            if run.poll() is None:
                run.terminate()
                run.wait()
            shutil.rmtree(OUT / ("drives-" + name), ignore_errors=True)     # copies of the player's maps, and saves
    return {name: states_compare.read_states(OUT / (name + ".tsv")) for name in RUNS}, whole


def summary(runs):
    """Prints what the runs have to say of each other, and keeps it; 1 when a table parts between the PC and ARM alone, but for
    those of states_compare.SEEN and the two sets above, which the summary names in one line."""
    states_compare.SEEN |= DRAWN | HALF_SET
    lines, apart = states_compare.compare(runs["pc"], runs["arm"], runs["pc-again"])
    print("\n".join(lines))
    (OUT / "summary.txt").write_text("\n".join(lines) + "\n")
    return 1 if apart else 0


def command_line():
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
    runs, whole = play(args, build(args))
    status = summary(runs)
    if not whole:
        print("same_levels: a run stopped before its last tick; its log in %s says why" % OUT.relative_to(ROOT))
    return status if whole else 1


if __name__ == "__main__":
    sys.exit(main())
