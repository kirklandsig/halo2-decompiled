"""The order of events around the opening film: starts the game a few times on one
folder and says whether the menu, its fade and its music wait for the film.

    python3 port/menus/opening.py --image build/port/TAG/image-run.elf --root FOLDER --data COPY
    python3 port/menus/opening.py --image .../image-msvcrt.exe --windows --root FOLDER --data COPY --press 8

COPY is the folder that holds the game's `maps` and `bink`; FOLDER gets the game's
drives and is kept, so every start after the first finds what the one before left.
The game is read from outside, a hundred times a second. Nothing is shown, and nothing
is heard unless HALO2_PORT_SOUND_OUTPUT is set here: the program gets that setting.
Where the program starts itself again, the process it goes on in is read.
The console's order: while the film is shown the menu's map does not run, its title's
screen is not open and its music is not asked for. After the film all three come, and
the picture is still black and then fades in (docs/films.md, The opening film).
Start at main: start plays one start and collects what was read, verdict and judge
hold it to that order.
Exit status: 0 when every start had the console's order, 1 when one had not, 2 when
one could not be judged (no film to show, or a file of the program's is missing).
Python 3, standard library only.
"""

import argparse
import collections
import ctypes
import os
import signal
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import films  # noqa: E402
from measures.idle import MUSIC  # noqa: E402
from runner import ROOT  # noqa: E402
from runner.facts import GAME_OPTIONS  # noqa: E402
from runner.gamepads import INPUT  # noqa: E402
from runner.linux_program import symbol_address  # noqa: E402
from runner.memory import read_word  # noqa: E402
from runner.processes import descendants, environment_without_display  # noqa: E402
from runner.screens import MANAGER  # noqa: E402
from runner.windows_program import NETWORK_OFF, NETWORK_SETTINGS  # noqa: E402
from winplay import image as winplay_image  # noqa: E402
from winplay.memory import Watcher, mapped_bases  # noqa: E402
from winplay.paths import wine_path  # noqa: E402
from winplay.wine import default_prefix, wine_environment  # noqa: E402

# places in the window manager (include/menus_and_screens/window_channels.h): the menus' clock and its reading as the map was opened, both
# in milliseconds, and the shared window's screen. The music asked for is there too: MUSIC (measures/idle.py).
TIME, OPENED, TITLE = 0x20, 0x28, 0x19c
RUNNING, STATE, MENU = 0x1120, 8, 3     # in the game's options: whether a map runs, the game mode, and the main menu's mode
BLACK, FADED = 3000, 4000           # ms after the map opens: the black's end, the fade's end (window_manager_render)
EVERY = 0.01                        # seconds between two looks
AFTER, LONGEST = 1.0, 30.0          # how long the menu is watched past its fade; and past the film at the most
PARENT_OF_ORPHANS = 36              # prctl's PR_SET_CHILD_SUBREAPER
# what the program says on its standard error: that it started itself again (port/runtime/places_windows.c), and that one
# film cannot be shown (port/library/movie.c and film_report.h)
AGAIN = "a fixed place of the program was taken as it started"
FILM_LINE, NO_FILE = "film: ", "the file is not there"
# The process in which the game runs: its number, its memory as an open file, and {a variable's name: its address there}.
Opened = collections.namedtuple("Opened", "pid mem at")


def look(mem, at):
    """What the game shows and plays now, or None where it cannot be read: whether a film plays ("film"), the menu's map
    runs ("menu"), its title screen is open ("title") and its music has been asked for ("music"), and the milliseconds
    since that map was opened ("since", 0 without the menu)."""
    plays = read_word(mem, at[films.FILM], 1) and read_word(mem, at[films.FILM] + films.FILM_PLAYS, 4)
    options, manager = read_word(mem, at[GAME_OPTIONS], 4), at[MANAGER]
    if plays is None or options is None:
        return None
    menu = bool(options and read_word(mem, options + RUNNING, 1) and read_word(mem, options + STATE, 4) == MENU)
    now, opened = read_word(mem, manager + TIME, 4), read_word(mem, manager + OPENED, 4)
    return {"film": bool(plays), "menu": menu, "title": bool(menu and read_word(mem, manager + TITLE, 4)),
            "music": bool(menu and read_word(mem, manager + MUSIC, 4)),
            "since": (now - opened) & 0xffffffff if menu and now is not None and opened is not None else 0}


def judge(samples):
    """The faults of one start, from its samples in order: (second, look)."""
    shown = [t for t, s in samples if s["film"]]
    if not shown:
        return ["no film was shown"]
    faults, closed = [], shown[-1]
    for what, words in (("menu", "the menu's map ran"), ("title", "the title's screen was open"),
                        ("music", "the menu's music had been asked for")):
        under = [t for t, s in samples if s["film"] and s[what]]
        if under:
            faults.append("%s while the film was shown, from %.2f s to %.2f s" % (words, under[0], under[-1]))
    after = [(t, s) for t, s in samples if t > closed and s["menu"]]
    if not after:
        return faults + ["the menu did not come after the film"]
    if after[0][1]["since"] >= BLACK:
        faults.append("the menu was not black after the film: its black and its fade had begun %.1f s before"
                      % (after[0][1]["since"] / 1000.0))
    for what, words in (("title", "the title's screen"), ("music", "the menu's music")):
        if not any(s[what] for _, s in after):
            faults.append("%s did not come after the film" % words)
    if after[-1][1]["since"] < FADED:
        faults.append("the menu's fade was not over at the end of the run")
    return faults


def story(samples):
    """The start in one line: when the film came and went, and the menu after it."""
    def first(want):
        return next(("%.2f s" % t for t, s in samples if want(s)), "never")
    shown = [t for t, s in samples if s["film"]]
    return "film %s; menu's map runs %s, title %s, music %s, fade begins %s, over %s" % (
        "%.2f to %.2f s" % (shown[0], shown[-1]) if shown else "never", first(lambda s: s["menu"]),
        first(lambda s: s["title"]), first(lambda s: s["music"]), first(lambda s: s["since"] > BLACK),
        first(lambda s: s["since"] > FADED))


class Missing(Exception):
    """A file of the program's that the reading needs is not there."""


def lacking(lines):
    """Why the program had no film to show, from the lines it wrote, or None when it does not say."""
    for line in lines:
        if line.startswith(films.NO_FILMS):
            return "the films' decoder is missing: " + line[len(films.NO_FILMS):]
    for line in lines:
        if line.startswith(FILM_LINE):
            why = line.split(": ", 2)[-1]           # (after the film's name)
            if why == NO_FILE:
                return ("the data has no films: the folder `bink`, beside its `maps`, or the opening film in it is "
                        "not there")
            return "the opening film cannot be shown: " + why
    return None


def verdict(samples, lines):
    """(0, 1 or 2 as the exit status has them, the words) for one start: its samples and the lines the program wrote."""
    if not samples:
        return 2, "cannot be judged: the program ended, or its time was over, before the game read its gamepads"
    if not any(s["film"] for _, s in samples):
        why = lacking(lines)
        if why:
            return 2, "cannot be judged, no film was shown: " + why
    faults = judge(samples)
    return (1, "; ".join(faults)) if faults else (0, "as on the console")


class Linux:
    """The Linux program's process and its memory."""

    def __init__(self, image):
        self.image, self.command = os.path.abspath(image), [os.path.abspath(image)]
        self.at = {name: symbol_address(image, name) for name in (films.FILM, MANAGER, GAME_OPTIONS)}
        if None in self.at.values():
            raise Missing("%s is not there, or does not name the game's variables: give the program as port/link.py "
                          "linked it (image-run.elf)" % image)

    def settings(self, env, paths, most):
        env.update(paths)
        return env

    def open(self, process):
        """The program as Opened once it runs in PROCESS, or None before that."""
        try:
            if os.path.realpath("/proc/%d/exe" % process.pid) == os.path.realpath(self.image):
                return Opened(process.pid, open("/proc/%d/mem" % process.pid, "rb", buffering=0), self.at)
        except OSError:
            pass
        return None


class Windows:
    """The Windows program under Wine: the process that holds its image and in which the game has begun. Where the
    program starts itself again, the first process holds the image too and only waits, and the second is one that Wine
    left without a parent."""

    def __init__(self, image):
        self.image, self.command = os.path.abspath(image), ["wine", os.path.abspath(image)]
        names = os.path.splitext(self.image)[0] + ".map"
        if not os.path.isfile(names):
            raise Missing("the program's map file, %s, is not beside it: port/link.py writes it there, and without it "
                          "nothing says where the game's variables are" % os.path.basename(names))
        table = winplay_image.read_map(names)[0]
        self.at = {name: winplay_image.symbol_address(table, name)
                   for name in (films.FILM, MANAGER, GAME_OPTIONS, INPUT)}
        if None in self.at.values():
            raise Missing("%s does not name the game's variables: it is not this program's map file" %
                          os.path.basename(names))
        self.watcher = Watcher(self.image, names, [])

    def settings(self, env, paths, most):
        own = wine_environment(default_prefix())
        own.update({name: value for name, value in env.items() if name.startswith(("HALO2_PORT_", NETWORK_SETTINGS))},
                   HALO2_PORT_WINDOWS_SECONDS=str(int(most) + 10))
        own.update({name: wine_path(value) for name, value in paths.items()})
        return own

    def open(self, process):
        """The program as Opened once a process that holds the image reads its gamepads, or None before that.
        main makes a process that lost its parent a child of this script, which may only read the memory of processes below
        it."""
        for pid in descendants(os.getpid()):
            for base in mapped_bases(pid, self.image) + [winplay_image.IMAGE_BASE]:
                try:
                    mem = open("/proc/%d/mem" % pid, "rb", buffering=0)
                except OSError:
                    break
                moved = base - winplay_image.IMAGE_BASE
                header = self.watcher._read(mem, base + self.watcher.header_at, len(self.watcher.header))
                # (once the program reads its gamepads the game has begun)
                if header == self.watcher.header and read_word(mem, self.at[INPUT] + moved, 1) == 1:
                    return Opened(pid, mem, {name: place + moved for name, place in self.at.items()})
                mem.close()
        return None


def quiet_environment():
    """This program's environment for a start that shows nothing on a display, and has no network unless one is set."""
    env = environment_without_display()
    # (several go side by side, and none has a reason to send anything)
    if not any(name.startswith(NETWORK_SETTINGS) for name in env):
        env.update([NETWORK_OFF.split("=")])
    return env


def start_paths(folder, root, data, press):
    """The settings of a start that name a file or a folder. Writes its gamepad script into FOLDER: one press at the
    second PRESS, or none."""
    paths = {"HALO2_PORT_ROOT": root}
    if data:
        paths["HALO2_PORT_DRIVE_D"] = os.path.abspath(data)
    if os.environ.get("HALO2_PORT_XBE"):
        paths["HALO2_PORT_XBE"] = os.environ["HALO2_PORT_XBE"]
    script = os.path.join(folder, "press.txt")
    with open(script, "w") as f:
        f.write("%g press %s 0.1\n" % (press, films.BUTTON) if press is not None else "# no press\n")
    paths["HALO2_PORT_GAMEPAD_SCRIPT"] = script
    return paths


def end_start(process, opened):
    """End the program that PROCESS started, and wait until it is over. OPENED is the process in which the game runs
    (Opened), or None. It can be another than PROCESS, and is then the one that is asked to end."""
    if opened:
        opened.mem.close()
    if process.poll() is None:
        os.kill(opened.pid if opened else process.pid, signal.SIGINT)
        try:
            process.wait(20)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()


def start(program, folder, root, data, press, most):
    """Plays one start and returns (its samples, the lines the program wrote). It ends the program AFTER seconds past the
    menu's fade, LONGEST seconds after the menu has come with no film in front, or after MOST seconds in all. In the loop
    menu_since is the second since which the menu runs with no film in front, and fade_over_since the one since which its
    fade is over too. Each is None as long as that is not so."""
    os.makedirs(folder, exist_ok=True)
    os.makedirs(root, exist_ok=True)
    settings = program.settings(quiet_environment(), start_paths(folder, root, data, press), most)
    samples, opened, menu_since, fade_over_since = [], None, None, None
    began = time.monotonic()
    with open(os.path.join(folder, "stderr.txt"), "w") as err:
        process = subprocess.Popen(program.command, cwd=folder, env=settings,
                                   stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=err,
                                   start_new_session=True)
    try:
        while process.poll() is None and time.monotonic() - began < most:
            time.sleep(EVERY)
            opened = opened or program.open(process)
            seen = look(opened.mem, opened.at) if opened else None
            if seen is None:
                # (the program has ended, or has put itself in its own place: Linux, port/runtime/places_linux.c)
                if opened:
                    opened.mem.close()
                    opened = None
                continue
            now = time.monotonic() - began
            samples.append((now, seen))
            if seen["film"] or not seen["menu"]:
                menu_since = None
            elif menu_since is None:
                menu_since = now
            if menu_since is None or seen["since"] < FADED:
                fade_over_since = None
            elif fade_over_since is None:
                fade_over_since = now
            if menu_since is not None and now - menu_since > LONGEST or \
                    fade_over_since is not None and now - fade_over_since > AFTER:
                break
    finally:
        end_start(process, opened)
    with open(os.path.join(folder, "stderr.txt"), errors="replace") as said:
        return samples, said.read().splitlines()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--image", required=True, help="the program to start (image-run.elf, or the .exe with --windows)")
    ap.add_argument("--windows", action="store_true", help="the Windows program, under Wine")
    ap.add_argument("--root", required=True, help="the folder for the game's drives; it is kept")
    ap.add_argument("--data", help="the folder with the game's maps and films (default: HALO2_PORT_DRIVE_D)")
    ap.add_argument("--starts", type=int, default=2,
                    help="how many starts, one after another (2: a first one and a later one)")
    ap.add_argument("--press", type=float, metavar="SECOND", help="press a button at this second, to end the film")
    ap.add_argument("--most", type=float, default=60.0, help="the longest one start may take, in seconds (60)")
    args = ap.parse_args(argv)
    data = args.data or os.environ.get("HALO2_PORT_DRIVE_D")
    try:
        program = (Windows if args.windows else Linux)(args.image)
    except Missing as e:
        print("opening.py: %s" % e, file=sys.stderr)
        return 2
    # a process that Wine leaves without a parent becomes this one's child, whose memory it may read
    ctypes.CDLL(None).prctl(PARENT_OF_ORPHANS, 1, 0, 0, 0)
    results = []
    for n in range(1, args.starts + 1):
        folder = os.path.join(ROOT, "build", "menus", "opening",
                              "%s-%d" % (os.path.basename(os.path.abspath(args.root)), n))
        samples, lines = start(program, folder, os.path.abspath(args.root), data, args.press, args.most)
        result, words = verdict(samples, lines)
        results.append(result)
        print("start %d: %s\n  %s%s" % (n, words, "in a second process, which the program started for itself; " if any(
            AGAIN in line for line in lines) else "", story(samples)), flush=True)
    return 1 if 1 in results else max(results, default=0)


if __name__ == "__main__":
    sys.exit(main())
