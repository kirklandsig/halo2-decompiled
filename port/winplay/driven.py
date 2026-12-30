#!/usr/bin/env python3
"""port/winplay/driven.py: the Windows image played by port/play's driver.

port/play/drive.py plays the campaign on the Linux image from inside port/link.py's sampler. The game is the same on both, so
its ways, waits and fights hold here too; only the reading differs. This file starts the Windows image under Wine as run.py
does, reads the same values of the running program with port/link.py's reader for Windows programs, and hands each reading to
the driver in the form it has from a Linux run. The driver's lines go into the gamepad script that the program follows.
Nothing is written into the program's memory.
Start with Sitting.go(), which runs the program to its end. one_look() hands the driver each reading, and account() says
what became of the run.

    python3 port/winplay/driven.py --tag T --library ucrtbase --opt menus=new:easy \\
        --data DIR --xbe FILE --seconds 9000 --name sitting
    python3 port/winplay/driven.py --tag T --opt menus=saved --opt resume=cut7 --saves-from top \\
        --data DIR --xbe FILE --seconds 2700 --name onward

What a run leaves is build/winplay/NAME/: driven.txt (the account), held.tsv (what the program held of memory, addresses,
file handles and threads, a row every --record seconds), drive.log (the driver's), followed.txt (the pad's script),
held.txt (lines of the first script that the driver adds to the pad's script later; not related to held.tsv), stdout.txt,
stderr.txt and frames/. Python 3, standard library only."""

import argparse
import os
import re
import shutil
import signal
import subprocess
import sys
import time
from pathlib import Path

PORT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if PORT not in sys.path:
    sys.path.append(PORT)

from winplay.driver_rules import with_rules  # noqa: E402
from winplay.driver_rules.armoured import Armored   # noqa: E402
from winplay.driver_rules.arms import Arms  # noqa: E402
from winplay.driver_rules.boarding import Boarding  # noqa: E402
from winplay.driver_rules.checkpoint import Checkpoint  # noqa: E402
from winplay.driver_rules.last_fight import LastFight  # noqa: E402
from winplay.driver_rules.stretches import Stretches  # noqa: E402
from winplay.drives import saves_folder  # noqa: E402
from winplay.faults import TIME_STATUS, ErrorReader, stop_lines  # noqa: E402
from winplay.follow_pad import FOLLOW_SETTING  # noqa: E402
from winplay.image import Stopped, image_files, load_link, stop_group, stop_signal  # noqa: E402
from winplay.memory import Watcher  # noqa: E402
from winplay.paths import OUT, PLAY, PORT_OUT, ROOT, load_script  # noqa: E402
from winplay.room import read_room  # noqa: E402
from winplay.wine import default_prefix, ensure_prefix, no_randomisation, prefix_problem, run_environment  # noqa: E402

DRIVER = os.path.join(PLAY, "drive.py")
SAMPLE = 0.12                   # seconds between two readings: port/play's own for a driven run
WAIT = 0.02                     # and between two looks whether one is due
GRACE = 120                     # seconds after the program's own time limit before this file ends it
RECORD = 600                    # seconds between two rows of held.tsv
DAMAGE_FLAGS, INVULNERABLE = "0x10a:2", 0x80    # in the unit's record: s_damage_object_flags in src/weapons/damage.cpp
LONG_LOOK = 900                 # ticks between two readings from which on another life or level lies between them
RECORD_HEAD = ("second", "resident MB", "private MB", "addresses MB", "largest free piece MB", "host file handles",
               "threads", "mapped pieces", "server file handles")
# in the order with_rules() adds them: the last one gets the first call
RULES = (LastFight, Arms, Armored, Boarding, Stretches, Checkpoint)


class View:
    """What the driver gets with each reading. It stands in for the SampleView that port/link.py's sampler gives on Linux,
    and has the fields of it that the driver uses. port/linker/samples.py describes them. scripts is (the game's tick, the
    script threads), or None."""

    def __init__(self, sampler, words):
        self.sampler, self.words = sampler, words
        self.pid, self.seconds = None, 0.0
        self.scripts, self.reads, self.errors = None, {}, []

    @property
    def tick(self):
        """The game's tick at the last reading, or None."""
        return next(iter(self.scripts or ()), None)

    def watch(self, *specs):
        return self.sampler.add_watches(specs, self.seconds)

    def take(self, read_mem, seconds, pid, errors):
        """One reading of the running program."""
        s = self.sampler
        s.take(read_mem, seconds, pid)
        self.pid, self.seconds, self.errors = pid, seconds, errors
        _, _, self.scripts, *_ = s.samples[-1]
        self.reads = {}
        read_at, values = s.watched[-1] if s.watched else (None, ())
        if read_at == seconds:
            self.reads = dict((spec, v) for (spec, *_), v in zip(s.watches, values))
        # the sampler keeps every reading for its tables; a sitting takes some 75,000 and none is read again
        del s.samples[:-2], s.watched[:-2]


def held(pid):
    """What the program holds now (RECORD_HEAD without the second), None for what cannot be read. Wine keeps the program's
    own handles in its server, whose count of host files is the last."""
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
    """The Wine server's process of the program PID: the one whose prefix, by its environment, is the program's."""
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
    """The table of what the program held: a row every EVERY seconds. With LAST, poll() adds a row at once. go() asks for
    that when the run is ended by hand."""

    def __init__(self, path, every):
        self.path, self.every = path, every
        self.rows, self.at = [], None

    def poll(self, pid, second, last=False):
        if not last and self.at is not None and second - self.at < self.every:
            return
        self.at = second
        row = (round(second, 1),) + held(pid)
        if row[1] is None:
            return
        self.rows.append(row)
        with open(self.path, "a") as f:
            if len(self.rows) == 1:
                f.write("\t".join(RECORD_HEAD) + "\n")
            f.write("\t".join("" if v is None else str(v) for v in row) + "\n")


class Harm:
    """Counts the ticks of play, and those of them in which nothing could hurt the player's unit. The game keeps that mark
    in its checkpoints, so a save made by a run that had set it brings it into the next run, whose wins then prove nothing."""

    def __init__(self, watches):
        self.flags, self.scene = watches.UNIT + DAMAGE_FLAGS, watches.SCENE
        self.ticks, self.unhurt, self.last = 0, 0, None

    def look(self, reads, tick):
        """Count the ticks since the last reading, unless a scene plays or there is no unit."""
        flags, last = reads.get(self.flags), self.last
        self.last = tick if isinstance(flags, int) and not reads.get(self.scene) else None
        if None in (self.last, last) or not 0 < tick - last < LONG_LOOK:
            return
        self.ticks += tick - last
        self.unhurt += tick - last if flags & INVULNERABLE else 0

    def words(self):
        if self.unhurt:
            return "nothing could hurt the unit in %d of its %d ticks: what it won then proves nothing" % (
                self.unhurt, self.ticks)
        return "the unit could be hurt in all of its %d ticks" % self.ticks


def followed_text(play, script, opts, difficulty, kept=False):
    """(the gamepad script the program starts with, the lines held for the driver, the driver's options) for a script of
    port/play's folder. Its menus' presses are left to the driver, which makes each as its screen comes. KEPT: whether the run
    begins with saves, so that two players have their profiles already."""
    if not script:
        return "# the driver's lines follow\n", [], list(opts)
    with open(script) as f:
        text = f.read()
    opts = list(opts)
    way = play.MENU_SCRIPTS.get(os.path.splitext(os.path.basename(script))[0])
    if way:
        text = play.menu_cut(text)[0]
        if not any(o.startswith("menus=") for o in opts):
            way += "-kept" if way == "shared" and kept else ""
            opts.append("menus=%s%s" % (way, ":" + difficulty if difficulty else ""))
    first, lines, _ = play.drive_cut(text)
    return first, lines, opts


def with_our_rules(driver):
    """Make every copy of itself that the driver loads play with the rules of driver_rules/. The driver loads itself again
    when one of its files changes. The places in memory that the rules need are added to the driver's WATCHES. The driver's
    log names the rules that play and those left out."""
    load = driver.Beside.load
    driver.WATCHES += [w for rule in RULES for w in rule.WATCHES if w not in driver.WATCHES]

    def loaded(beside):
        made = load(beside)
        # (its package, port/play/driver, as this copy has just loaded it)
        made.__class__ = with_rules(type(made), sys.modules["driver"], RULES)
        for words, there in (("plays with", True), ("lacks what these go by, left out:", False)):
            names = [rule.__name__ for rule in RULES if isinstance(made, rule) == there]
            if names:
                beside.log.write("driven.py: the driver %s %s\n" % (words, ", ".join(names)))
        return made
    driver.Beside.load = loaded


def fail(text):
    raise SystemExit("driven.py: " + text)


class Sitting:
    """One run of the program with the driver at its gamepad."""

    def __init__(self, args):
        self.args = args
        self.link = load_link(args.link)
        if self.link is None:
            fail("%s has no reader for a Windows program" % args.link)
        play_folder = os.path.dirname(args.driver)
        self.driver = load_script("driven_drive", args.driver)
        self.play = load_script("driven_play", os.path.join(play_folder, "run.py"))
        with_our_rules(self.driver)
        self.harm = Harm(self.driver.watches)
        self.driver.WATCHES.append(self.harm.flags)
        script = os.path.join(play_folder, "scripts", args.script + ".txt") if args.script else None
        self.start_script, self.held_lines, self.opts = followed_text(self.play, script, args.opt, args.difficulty,
                                                                      bool(args.saves_from))
        try:
            players = self.driver.parse_opts(self.opts)["players"]
        except ValueError as e:
            fail("--opt: %s" % e)
        if players > 2:
            args.env.insert(0, "HALO2_PORT_CAMPAIGN_PLAYERS=%d" % players)      # (without it a campaign takes two)
        self.image, self.map_file, _ = image_files(PORT_OUT, args.tag, args.library)
        self.dir = os.path.join(OUT, args.name)
        self.root, self.live = self.path("root"), self.path("live")
        self.reader, self.launched, self.proc = None, None, None    # the program's lines, when it was started, its process
        self.view, self.watcher = None, None
        self.keeper, self.record = None, None
        self.begun = False          # whether the driver plays
        self.errors_given = 0       # how many of the program's lines the driver was given
        self.second = 0.0           # the run's second, from the start-up's line on
        self.ended = None           # why the run was ended from here
        self.took = []              # the seconds each reading took

    def path(self, name):
        return os.path.join(self.dir, name)

    def prepare(self):
        """Make the run's folders, its script, the saves it begins with and Wine's prefix.
        Return the environment the program starts with. End the command if something is missing.
        run_environment() (wine.py) also reads options of run.py that this command does not have. They are put into ARGS
        here: no debug channel of Wine's, no file trace, no line for each new thread and no frame asked for by its number."""
        args = self.args
        if not os.path.isfile(self.image) or not os.path.isfile(self.map_file):
            fail("no image %s with its map" % os.path.relpath(self.image, ROOT))
        if os.path.isdir(self.dir):
            shutil.rmtree(self.dir)
        for d in (self.root, self.live, self.path("frames")):
            os.makedirs(d)
        if args.saves_from:
            saved = saves_folder(OUT, args.saves_from)
            if not self.play.copy_saves(saved, self.root):
                fail("--saves-from: nothing in %s" % os.path.relpath(saved, ROOT))
        for name, text in (("followed.txt", self.start_script), ("held.txt", "".join(line + "\n" for line in self.held_lines))):
            with open(self.path(name), "w") as f:
                f.write(text)
        args.prefix = default_prefix()
        problem = prefix_problem(args.prefix) or ensure_prefix(args.wine, args.prefix, os.path.join(OUT, "prefix-make.log"))
        if problem:
            fail(problem)
        args.wine_debug, args.trace, args.new_threads, args.exact_frame, args.frames = "-all", False, False, False, []
        args.env = [FOLLOW_SETTING + "=1", "HALO2_PORT_DRAW_FRAMES=%s" % args.draw_frames] + args.env
        return run_environment(args, args.prefix, self.root, self.path("followed.txt"), os.path.join(self.live, "frame.bmp"))

    def readers(self):
        """What reads the running program."""
        args, words = self.args, ["--script", self.path("followed.txt"), "--log", self.path("drive.log"),
                                  "--held", self.path("held.txt")]
        for o in self.opts:
            words += ["--opt", o]
        self.view = View(self.link.WindowsSampler(Path(self.map_file), args.sample, watch=list(self.driver.WATCHES)), words)
        self.keeper = self.play.FrameKeeper(os.path.join(self.live, "frame.bmp"), self.path("frames"), every=args.every, png=True)
        self.record = Record(self.path("held.tsv"), args.record)
        self.reader = ErrorReader(self.path("stderr.txt"))
        self.watcher = Watcher(self.image, self.map_file, [])

    def go(self):
        """The program played to its end; its exit status."""
        env = self.prepare()
        os.environ["HALO2_PORT_DRIVE_D"] = self.args.data       # (the driver plans its ways over the player's own maps)
        self.readers()
        self.launched = time.time()
        with open(self.path("stdout.txt"), "wb") as out, open(self.path("stderr.txt"), "wb") as err:
            self.proc = subprocess.Popen([self.args.wine, self.image], cwd=self.dir, env=env, stdin=subprocess.DEVNULL, stdout=out,
                                         stderr=err, start_new_session=True, preexec_fn=no_randomisation)
            before = signal.signal(signal.SIGTERM, stop_signal)
            try:
                while self.proc.poll() is None:
                    time.sleep(WAIT)
                    self.one_look()
                    if self.ended:
                        stop_group(self.proc)
            except (KeyboardInterrupt, Stopped):
                self.ended = "ended by hand"
                if self.watcher.pid:
                    self.record.poll(self.watcher.pid, self.second, True)
                stop_group(self.proc)
            finally:
                signal.signal(signal.SIGTERM, before)
                if self.begun:
                    self.driver.end(self.view)
                self.watcher.close()
        self.reader.poll()
        if self.args.keep_saves:
            self.play.copy_saves(self.root, saves_folder(OUT, self.args.keep_saves))
        if not self.args.keep_root:
            shutil.rmtree(self.root, ignore_errors=True)
        return self.proc.poll()

    def one_look(self):
        """One look at the program; a reading for the driver when one is due."""
        self.reader.poll()
        self.second = time.time() - (self.reader.started or self.launched)
        if self.second > self.args.seconds + GRACE:
            self.ended = "still there %d s after its time limit: ended from here" % GRACE
        if self.ended or self.reader.started is None:
            return
        sampler, watcher = self.view.sampler, self.watcher
        if watcher.mem is None:
            if not watcher.find(self.proc.pid):
                time.sleep(0.2)
                return
            sampler.move_base(watcher.base)
        if not self.begun:
            self.driver.begin(self.view)
            self.begun = True
        if not sampler.due(time.monotonic()):
            return
        errors = [text for _, text in self.reader.lines[self.errors_given:]]
        self.errors_given += len(errors)
        began = time.monotonic()
        self.view.take(lambda address, size: watcher.read_at(address, size) if address and address > 0 and size > 0 else None,
                       round(self.second, 3), watcher.pid, errors)
        self.driver.sample(self.view)
        self.harm.look(self.view.reads, self.view.tick)
        self.took.append(time.monotonic() - began)
        kept = len(self.keeper.kept)
        self.keeper.poll(self.second)
        for _, _, picture, _ in self.keeper.kept[kept:]:        # (a sitting keeps hundreds: the small form is enough)
            if os.path.isfile(picture[:-4] + ".png"):
                os.unlink(picture)
        self.record.poll(watcher.pid, self.second)

    def account(self, status):
        """What became of the run: (its lines, whether the program crashed)."""
        args, took, tick = self.args, sorted(self.took), "-" if self.view.tick is None else self.view.tick
        crashes = stop_lines(text for _, text in self.reader.lines)
        how = self.ended or "status %s%s" % (status, " (the program's own time limit)" if status == TIME_STATUS else "")
        lines = ["%s: %s.dll, tag %s, %s" % (args.name, args.library, args.tag, " ".join(self.opts)),
                 "ended at %.0f s: %s" % (self.second, how),
                 "%d readings, a middle of %.3f s each, the longest %.2f s; the newest game tick %s" % (
                     len(took), took[len(took) // 2] if took else 0.0, took[-1] if took else 0.0, tick),
                 self.harm.words()]
        lines += ["crash: " + c for c in crashes[:5]]
        if self.record.rows:
            lines.append("held, by " + ", ".join(RECORD_HEAD) + ":")
            lines += ["  " + "  ".join("-" if v is None else str(v) for v in row) for row in self.record.rows]
        return lines, bool(crashes)


def play_run(args):
    run = Sitting(args)
    if args.dry_run:
        print("%s\n%s\n%d watches, %d lines held%s" % (run.image, " ".join(run.opts), len(run.driver.WATCHES), len(run.held_lines),
                                                      "".join("\n" + e for e in args.env)))
        return 0
    lines, crashed = run.account(run.go())
    with open(run.path("driven.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")
    print("\n".join(lines))
    return 1 if crashed else 0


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
