#!/usr/bin/env python3
"""port/winplay/driven.py: the Windows image played by port/play's driver.

port/play/drive.py plays the campaign on the Linux image from inside
port/link.py's sampler. The game is the same on both, so its ways, waits and
fights hold here too; only the reading differs. This file starts the Windows
image under Wine as run.py does (its prefix, its settings, no display), reads
the same values of the running program with port/link.py's reader for Windows
programs (WindowsSampler), and hands each reading to the driver in the form it
has from a Linux run. The driver's lines go into the gamepad script that the
program follows. Nothing is written into the program's memory.

    python3 port/winplay/driven.py --tag T --library ucrtbase --opt menus=new:easy \\
        --data DIR --xbe FILE --seconds 9000 --name sitting
    python3 port/winplay/driven.py --tag T --opt menus=saved --opt resume=cut7 --saves-from top \\
        --data DIR --xbe FILE --seconds 2700 --name onward

Every --record seconds (ten minutes) it writes down what the program holds:
its memory, its addresses below 4 GB, the host's file handles, its threads.

What a run leaves is build/winplay/NAME/: driven.txt (the account), held.tsv
(what the program held), drive.log (the driver's), followed.txt (the pad's
script), stderr.txt and frames/. Python 3, standard library only.
"""

import argparse
import importlib.util
import os
import re
import shutil
import signal
import subprocess
import sys
import time
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(ROOT, "build", "winplay")
DRIVER = os.path.join(ROOT, "port", "play", "drive.py")
SAMPLE = 0.12                   # seconds between two readings: port/play's own for a driven run
WAIT = 0.02                     # and between two looks whether one is due
GRACE = 120                     # seconds after the program's own time limit before this file ends it
RECORD = 600                    # seconds between two rows of held.tsv
RECORD_HEAD = ("second", "resident MB", "private MB", "addresses MB", "largest free piece MB", "host file handles",
               "threads", "mapped pieces", "server file handles")
# screens of an image with the online play in it that an image without it has not, in the form of the
# driver's MENUS: the question whether to sign in, after a profile is chosen, opens on "do not"
ONLINE_MENUS = {0x14: ("the question whether to sign in", "a-button", None)}


def load(name, path):
    """A script as a module; nothing is written beside it."""
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    was, sys.dont_write_bytecode = sys.dont_write_bytecode, True
    try:
        spec.loader.exec_module(module)
    finally:
        sys.dont_write_bytecode = was
    return module


class View:
    """What the driver gets with each reading: the names it uses of the
    object port/link.py's sampler gives it on Linux."""

    def __init__(self, sampler, words, folder):
        self.sampler, self.words, self.folder = sampler, words, folder
        self.pid, self.seconds, self.number = None, 0.0, 0
        self.scripts, self.reads, self.errors, self.output = None, {}, [], []

    def watch(self, *specs):
        return self.sampler.add_watches(specs, self.seconds)

    def take(self, read_mem, seconds, pid, errors):
        """One reading of the running program."""
        s = self.sampler
        s.take(read_mem, seconds, pid)
        self.pid, self.seconds, self.errors, self.number = pid, seconds, errors, self.number + 1
        self.scripts = s.samples[-1][2]
        self.reads = {}
        if s.watched and s.watched[-1][0] == seconds:
            self.reads = dict((w[0], v) for w, v in zip(s.watches, s.watched[-1][1]))
        # the sampler keeps every reading for its tables; a sitting takes some 75,000 and none is read again
        del s.samples[:-2], s.watched[:-2]


def held(pid, read_room):
    """What the program holds now (RECORD_HEAD without the second), None for
    what cannot be read. Wine keeps the program's own handles in its server,
    whose count of host files is the last."""
    def field(name):
        try:
            with open("/proc/%d/smaps_rollup" % pid) as f:
                got = re.search(r"^%s:\s+(\d+) kB" % name, f.read(), re.M)
            return int(got.group(1)) >> 10 if got else None
        except OSError:
            return None

    def count(folder):
        try:
            return len(os.listdir(folder))
        except OSError:
            return None
    try:
        with open("/proc/%d/maps" % pid) as f:
            pieces = sum(1 for _ in f)
    except OSError:
        pieces = None
    room = read_room(pid) or (None, None)
    private = [field(name) for name in ("Private_Dirty", "Private_Clean")]
    server = server_of(pid)
    return (field("Rss"), None if None in private else sum(private), room[0], room[1], count("/proc/%d/fd" % pid),
            count("/proc/%d/task" % pid), pieces, count("/proc/%d/fd" % server) if server else None)


def server_of(pid):
    """The Wine server's process of the program PID: the one whose prefix,
    by its environment, is the program's."""
    def prefix(p):
        try:
            with open("/proc/%s/environ" % p, "rb") as f:
                return next((e for e in f.read().split(b"\0") if e.startswith(b"WINEPREFIX=")), None)
        except OSError:
            return None
    mine = prefix(pid)
    for entry in os.listdir("/proc"):
        if entry.isdigit():
            try:
                with open("/proc/%s/comm" % entry) as f:
                    if not f.read().startswith("wineserver"):
                        continue
            except OSError:
                continue
            if mine and prefix(entry) == mine:
                return int(entry)
    return None


class Record:
    """held.tsv: a row every EVERY seconds, and one as the run ends."""

    def __init__(self, path, every, read_room):
        self.path, self.every, self.read_room = path, every, read_room
        self.rows, self.at = [], None

    def poll(self, pid, second, last=False):
        if not last and self.at is not None and second - self.at < self.every:
            return
        self.at = second
        row = (round(second, 1),) + held(pid, self.read_room)
        if row[1] is None:
            return
        self.rows.append(row)
        with open(self.path, "a") as f:
            if len(self.rows) == 1:
                f.write("\t".join(RECORD_HEAD) + "\n")
            f.write("\t".join("" if v is None else str(v) for v in row) + "\n")


def followed_text(play, driver, script, opts, difficulty):
    """(the gamepad script the program starts with, the lines held for the
    driver, the driver's options) for a script of port/play's folder: its
    menus' presses are left to the driver, which makes each as its screen
    comes, as port/play's own driven runs do."""
    if not script:
        return "# the driver's lines follow\n", [], list(opts)
    with open(script) as f:
        text = f.read()
    opts = list(opts)
    way = getattr(play, "MENU_SCRIPTS", {}).get(os.path.splitext(os.path.basename(script))[0])
    if way:
        text = play.menu_cut(text)[0]
        if not any(o.startswith("menus=") for o in opts):
            opts.append("menus=%s%s" % (way, ":" + difficulty if difficulty else ""))
    first, lines, _ = play.drive_cut(text)
    return first, lines, opts


def with_presses(driver):
    """The presses of ONLINE_MENUS added to the driver's table, and to its
    later levels the flight of flight.py, the look for weapons of arms.py, the
    last fight of boarding.py and the stop for the game's save of checkpoint.py:
    to those of the copy of its file that plays, which it loads again when it
    changes."""
    get = driver.Beside.get
    flight, arms, boarding, checkpoint = (load("driven_" + n, os.path.join(HERE, n + ".py")) for n in ("flight", "arms", "boarding", "checkpoint"))
    driver.WATCHES += [w for w in (arms.TABLE,) + checkpoint.WATCHES if w not in driver.WATCHES]

    def got(self):
        made = get(self)
        if made is not None:
            names = type(made).menus.__globals__
            for number, press in ONLINE_MENUS.items():
                names["MENUS"].setdefault(number, press)
            if names.get("later"):
                flight.add(type(made), names["later"])
                arms.add(type(made), names)
                boarding.add(type(made), names)
                checkpoint.add(type(made), names)
        return made
    driver.Beside.get = got


def play_run(args):
    winplay = load("driven_winplay", os.path.join(HERE, "run.py"))
    link = winplay.load_link(args.link)
    if link is None:
        raise SystemExit("driven.py: %s has no reader for a Windows program" % args.link)
    driver = load("driven_drive", args.driver)
    with_presses(driver)
    play = load("driven_play", os.path.join(os.path.dirname(args.driver), "run.py"))
    script = os.path.join(os.path.dirname(args.driver), "scripts", args.script + ".txt") if args.script else None
    first, lines, opts = followed_text(play, driver, script, args.opt, args.difficulty)
    try:
        driver.parse_opts(opts)
    except ValueError as e:
        raise SystemExit("driven.py: --opt: %s" % e)
    image, map_file, _ = winplay.image_files(winplay.PORT_OUT, args.tag, args.library)
    run_dir = os.path.join(OUT, args.name)
    root, live = os.path.join(run_dir, "root"), os.path.join(run_dir, "live")
    if args.dry_run:
        print("%s\n%s\n%d watches, %d lines held" % (image, " ".join(opts), len(driver.WATCHES), len(lines)))
        return 0
    if not os.path.isfile(image) or not os.path.isfile(map_file):
        raise SystemExit("driven.py: no image %s with its map" % os.path.relpath(image, ROOT))
    if os.path.isdir(run_dir):
        shutil.rmtree(run_dir)
    for d in (root, live, os.path.join(run_dir, "frames")):
        os.makedirs(d)
    if args.saves_from:
        saved = winplay.saves_folder(OUT, args.saves_from)
        if not winplay.copy_saves(saved, root):
            raise SystemExit("driven.py: --saves-from: nothing in %s" % os.path.relpath(saved, ROOT))
    followed, log = os.path.join(run_dir, "followed.txt"), os.path.join(run_dir, "drive.log")
    waiting = os.path.join(run_dir, "held.txt")
    with open(followed, "w") as f:
        f.write(first)
    with open(waiting, "w") as f:
        f.write("".join(line + "\n" for line in lines))
    args.prefix = winplay.default_prefix()
    problem = winplay.prefix_problem(args.prefix)
    problem = problem or winplay.ensure_prefix(args.wine, args.prefix, os.path.join(OUT, "prefix-make.log"))
    if problem:
        raise SystemExit("driven.py: %s" % problem)
    args.wine_debug, args.trace, args.exact_frame, args.frames = "-all", False, False, []
    args.env = ["HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1", "HALO2_PORT_DRAW_FRAMES=%s" % args.draw_frames] + args.env
    frame_file = os.path.join(live, "frame.bmp")
    env = winplay.run_environment(args, args.prefix, root, followed, frame_file)
    os.environ["HALO2_PORT_DRIVE_D"] = args.data        # the driver plans its ways over the player's own maps
    words = ["--script", followed, "--log", log, "--held", waiting]
    for o in opts:
        words += ["--opt", o]
    sampler = link.WindowsSampler(Path(map_file), args.sample, None, list(driver.WATCHES), None, None, None)
    view = View(sampler, words, run_dir)
    keeper = play.FrameKeeper(frame_file, os.path.join(run_dir, "frames"), (), args.every, (), True)
    record = Record(os.path.join(run_dir, "held.tsv"), args.record, winplay.read_room)
    reader = winplay.ErrorReader(os.path.join(run_dir, "stderr.txt"))
    watcher = winplay.Watcher(image, map_file, [])
    ended, begun, seen, second, slow = None, False, 0, 0.0, []

    def stop(signum, frame):
        raise winplay.Stopped()
    before = signal.signal(signal.SIGTERM, stop)
    launched = time.time()
    with open(os.path.join(run_dir, "stdout.txt"), "wb") as out, open(os.path.join(run_dir, "stderr.txt"), "wb") as err:
        proc = subprocess.Popen([args.wine, image], cwd=run_dir, env=env, stdin=subprocess.DEVNULL, stdout=out,
                                stderr=err, start_new_session=True, preexec_fn=winplay.no_randomisation)
        try:
            while proc.poll() is None:
                time.sleep(WAIT)
                reader.poll()
                second = time.time() - (reader.started or launched)
                if second > args.seconds + GRACE:
                    ended = "still there %d s after its time limit: ended from here" % GRACE
                    winplay.stop_group(proc)
                    break
                if reader.started is None:
                    continue
                if watcher.mem is None:
                    if not watcher.find(proc.pid):
                        time.sleep(0.2)
                        continue
                    sampler.at(watcher.base)
                if not begun:
                    driver.begin(view)
                    begun = True
                if not sampler.due(time.monotonic()):
                    continue
                errors = [text for _, text in reader.lines[seen:]]
                seen += len(errors)
                t = time.monotonic()
                view.take(lambda a, n: winplay.Watcher._read(watcher.mem, a, n) if a and a > 0 and n > 0 else None,
                          round(second, 3), watcher.pid, errors)
                driver.sample(view)
                slow.append(time.monotonic() - t)
                kept = len(keeper.kept)
                keeper.poll(second)
                for _, _, picture, _ in keeper.kept[kept:]:     # the small form is enough, a sitting keeps hundreds
                    if os.path.isfile(picture[:-4] + ".png"):
                        os.unlink(picture)
                record.poll(watcher.pid, second)
        except (KeyboardInterrupt, winplay.Stopped):
            ended = "ended by hand"
            if watcher.pid:
                record.poll(watcher.pid, second, True)
            winplay.stop_group(proc)
        finally:
            signal.signal(signal.SIGTERM, before)
            if begun:
                driver.end(view)
            watcher.close()
    reader.poll()
    status = proc.poll()
    if args.keep_saves:
        winplay.copy_saves(root, winplay.saves_folder(OUT, args.keep_saves))
    if not args.keep_root:
        shutil.rmtree(root, ignore_errors=True)
    crashes = [text for _, text in reader.lines if "crash: exception" in text or "a missing function" in text]
    account = ["%s: %s.dll, tag %s, %s" % (args.name, args.library, args.tag, " ".join(opts)),
               "ended at %.0f s: %s" % (second, ended or "status %s%s" % (
                   status, " (the program's own time limit)" if status == 5 else "")),
               "%d readings, a middle of %.3f s each, the longest %.2f s; the newest game tick %s" % (
                   len(slow), sorted(slow)[len(slow) // 2] if slow else 0.0, max(slow or [0.0]),
                   view.scripts[0] if view.scripts else "-")] + ["crash: " + c for c in crashes[:5]]
    if record.rows:
        account += ["held, by " + ", ".join(RECORD_HEAD) + ":"] + ["  " + "  ".join(
            "-" if v is None else str(v) for v in row) for row in record.rows]
    with open(os.path.join(run_dir, "driven.txt"), "w") as f:
        f.write("\n".join(account) + "\n")
    print("\n".join(account))
    return 1 if crashes else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], formatter_class=argparse.RawTextHelpFormatter)
    ap.add_argument("--tag", default="winplay", help="the link's tag: build/port/TAG/windows has the images")
    ap.add_argument("--library", choices=("msvcrt", "ucrtbase"), default="msvcrt")
    ap.add_argument("--driver", default=DRIVER, help="port/play's driver, beside its run.py and scripts/")
    ap.add_argument("--script", default="tutorial", help="the script of port/play the run starts with; '' for none")
    ap.add_argument("--opt", action="append", default=[], metavar="NAME=VALUE", help="an option of the driver")
    ap.add_argument("--difficulty", choices=("easy", "normal", "heroic", "legendary"))
    ap.add_argument("--seconds", type=int, default=1800, help="the program's time limit")
    ap.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D"), help="the folder that holds maps")
    ap.add_argument("--xbe", default=os.environ.get("HALO2_PORT_XBE"), help="the player's own executable")
    ap.add_argument("--graphics", choices=("software", "vulkan"), default="software")
    ap.add_argument("--draw-frames", default="11", help="HALO2_PORT_DRAW_FRAMES")
    ap.add_argument("--sample", type=float, default=SAMPLE, help="seconds between two readings")
    ap.add_argument("--every", type=float, default=20, help="seconds between two kept pictures")
    ap.add_argument("--record", type=float, default=RECORD, help="seconds between two rows of what the program holds")
    ap.add_argument("--saves-from", metavar="NAME", help="begin with the saves kept under this name")
    ap.add_argument("--keep-saves", metavar="NAME", help="keep the player's saves under this name at the run's end")
    ap.add_argument("--keep-root", action="store_true", help="keep the drives: they hold copies of the data")
    ap.add_argument("--env", action="append", default=[], metavar="NAME=VALUE", help="a setting for the program")
    ap.add_argument("--link", default=os.path.join(ROOT, "port", "link.py"), help=argparse.SUPPRESS)
    ap.add_argument("--wine", default="wine")
    ap.add_argument("--name", default="driven", help="the run's folder under build/winplay")
    ap.add_argument("--dry-run", action="store_true", help="the driver's options and the image, no run")
    args = ap.parse_args()
    if not args.data or not args.xbe:
        ap.error("--data and --xbe: a level needs both")
    args.data, args.xbe = os.path.abspath(args.data), os.path.abspath(args.xbe)
    args.driver = os.path.abspath(args.driver)
    return play_run(args)


if __name__ == "__main__":
    sys.exit(main())
