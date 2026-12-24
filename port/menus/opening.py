"""The order of events around the opening film: starts the game a few times on one
folder and says whether the menu, its fade and its music wait for the film.

    python3 port/menus/opening.py --image build/port/TAG/image-run.elf --root FOLDER --data COPY
    python3 port/menus/opening.py --image .../image-msvcrt.exe --windows --root FOLDER --data COPY --press 8

COPY is the folder that holds the game's `maps` and `bink`; FOLDER gets the game's
drives and is kept, so every start after the first finds what the one before left.
The game is read from outside, a hundred times a second, and nothing is shown or
heard. Exit status: 0 when every start had the console's order, 1 when one had not.
Python 3, standard library only.
"""

import argparse
import importlib.util
import os
import signal
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import films  # noqa: E402  (port/menus/films.py)

# the window manager (include/window_channels.h): the interface's own time, its
# time as the map was opened, the shared window's screen, the music asked for
MANAGER = "g_window_manager"
TIME, OPENED, TITLE, MUSIC = 0x20, 0x28, 0x19c, 0x1248
OPTIONS, RUNNING, STATE, MENU = "g_current_game_options", 0x1120, 8, 3     # the map that runs, and the menu's kind
INPUT = "g_input_globals"                  # its first byte is 1 once the game reads its gamepads
BLACK, FADED = 3000, 4000           # window_manager_render: black so long from the map's opening, then a second's fade
EVERY = 0.01                        # seconds between two looks
AFTER, LONGEST = 1.0, 30.0          # how long the menu is watched past its fade; and past the film at the most


def look(mem, at):
    """What the game shows and plays now, or None where it cannot be read."""
    read = films.read
    plays = read(mem, at[films.FILM], 1) and read(mem, at[films.FILM] + films.FILM_PLAYS, 4)
    options, manager = read(mem, at[OPTIONS], 4), at[MANAGER]
    if plays is None or options is None:
        return None
    menu = bool(options and read(mem, options + RUNNING, 1) and read(mem, options + STATE, 4) == MENU)
    now, opened = read(mem, manager + TIME, 4), read(mem, manager + OPENED, 4)
    return {"film": bool(plays), "menu": menu, "title": bool(menu and read(mem, manager + TITLE, 4)),
            "music": bool(menu and read(mem, manager + MUSIC, 4)),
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
        "%.2f to %.2f s" % (shown[0], shown[-1]) if shown else "never", first(lambda s: s["menu"]), first(lambda s: s["title"]),
        first(lambda s: s["music"]), first(lambda s: s["since"] > BLACK), first(lambda s: s["since"] > FADED))


def module(name, *path):
    spec = importlib.util.spec_from_file_location(name, os.path.join(ROOT, *path))
    found = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(found)
    return found


class Linux:
    """The Linux program's process and its memory."""

    def __init__(self, image):
        import run
        self.image, self.command = os.path.abspath(image), [os.path.abspath(image)]
        self.at = {name: run.symbol_address(image, name) for name in (films.FILM, MANAGER, OPTIONS, INPUT)}

    def settings(self, env, paths, most):
        env.update(paths)
        return env

    def open(self, process):
        """(its process, its memory, the names' places) once it runs, or None."""
        try:
            if os.path.realpath("/proc/%d/exe" % process.pid) == os.path.realpath(self.image):
                return process.pid, open("/proc/%d/mem" % process.pid, "rb", buffering=0), self.at
        except OSError:
            pass
        return None


class Windows:
    """The Windows program under Wine, found as port/winplay finds it."""

    def __init__(self, image):
        self.play = module("winplay", "port", "winplay", "run.py")
        self.image, self.command = os.path.abspath(image), ["wine", os.path.abspath(image)]
        table = self.play.read_map(self.image[:-3] + "map")[0]
        self.at = {name: self.play.symbol_address(table, name) for name in (films.FILM, MANAGER, OPTIONS, INPUT)}
        self.watcher = self.play.Watcher(self.image, self.image[:-3] + "map", [])

    def settings(self, env, paths, most):
        own = self.play.wine_environment(self.play.default_prefix())
        own.update({name: value for name, value in env.items() if name.startswith("HALO2_PORT_")},
                   PORT_ONLINE_PORT_BASE=str(self.play.port_base()), HALO2_PORT_WINDOWS_SECONDS=str(int(most) + 10))
        own.update({name: self.play.wine_path(value) for name, value in paths.items()})
        return own

    def open(self, process):
        for pid in self.play.session_processes(process.pid):
            for base in self.play.mapped_bases(pid, self.image) + [self.play.IMAGE_BASE]:
                try:
                    mem = open("/proc/%d/mem" % pid, "rb", buffering=0)
                except OSError:
                    break
                moved = base - self.play.IMAGE_BASE
                if self.watcher._read(mem, base + self.watcher.header_at, len(self.watcher.header)) == self.watcher.header and \
                        films.read(mem, self.at[INPUT] + moved, 1) == 1:
                    return pid, mem, {name: place + moved for name, place in self.at.items()}
                mem.close()
        return None


def start(program, folder, root, data, press, most):
    """One start, ended once the menu after its film has faded in: its samples."""
    os.makedirs(folder, exist_ok=True)
    os.makedirs(root, exist_ok=True)
    env = {name: value for name, value in os.environ.items() if name not in ("DISPLAY", "WAYLAND_DISPLAY", "HALO2_PORT_WINDOW")}
    paths = {"HALO2_PORT_ROOT": root}
    if data:
        paths["HALO2_PORT_DRIVE_D"] = os.path.abspath(data)
    if os.environ.get("HALO2_PORT_XBE"):
        paths["HALO2_PORT_XBE"] = os.environ["HALO2_PORT_XBE"]
    script = os.path.join(folder, "press.txt")
    with open(script, "w") as f:
        f.write("%g press %s 0.1\n" % (press, films.BUTTON) if press is not None else "# no press\n")
    paths["HALO2_PORT_GAMEPAD_SCRIPT"] = script
    samples, opened, over, faded = [], None, None, None
    began = time.monotonic()
    with open(os.path.join(folder, "stderr.txt"), "w") as err:
        process = subprocess.Popen(program.command, cwd=folder, env=program.settings(env, paths, most), stdin=subprocess.DEVNULL,
                                   stdout=subprocess.DEVNULL, stderr=err, start_new_session=True)
    try:
        while process.poll() is None and time.monotonic() - began < most:
            time.sleep(EVERY)
            opened = opened or program.open(process)
            seen = look(opened[1], opened[2]) if opened else None
            if seen is None:
                continue
            now = time.monotonic() - began
            samples.append((now, seen))
            over = None if seen["film"] or not seen["menu"] else over or now
            faded = None if not over or seen["since"] < FADED else faded or now
            if over and (now - over > LONGEST or faded and now - max(over, faded) > AFTER):
                break
    finally:
        if opened:
            opened[1].close()
        if process.poll() is None:
            os.kill(opened[0] if opened else process.pid, signal.SIGINT)
            try:
                process.wait(20)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
    return samples


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--image", required=True, help="the program to start (image-run.elf, or the .exe with --windows)")
    ap.add_argument("--windows", action="store_true", help="the Windows program, under Wine")
    ap.add_argument("--root", required=True, help="the folder for the game's drives; it is kept")
    ap.add_argument("--data", help="the folder with the game's maps and films (default: HALO2_PORT_DRIVE_D)")
    ap.add_argument("--starts", type=int, default=2, help="how many starts, one after another (2: a first one and a later one)")
    ap.add_argument("--press", type=float, metavar="SECOND", help="press a button at this second, to end the film")
    ap.add_argument("--most", type=float, default=60.0, help="the longest one start may take, in seconds (60)")
    args = ap.parse_args(argv)
    data = args.data or os.environ.get("HALO2_PORT_DRIVE_D")
    program = (Windows if args.windows else Linux)(args.image)
    bad = 0
    for n in range(1, args.starts + 1):
        folder = os.path.join(ROOT, "build", "menus", "opening", "%s-%d" % (os.path.basename(os.path.abspath(args.root)), n))
        samples = start(program, folder, os.path.abspath(args.root), data, args.press, args.most)
        faults = judge(samples)
        bad += bool(faults)
        print("start %d: %s\n  %s" % (n, "as on the console" if not faults else "; ".join(faults), story(samples)), flush=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
