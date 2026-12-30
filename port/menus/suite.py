#!/usr/bin/env python3
"""port/menus/suite.py: play the whole set of menu paths, or a part of it.

The one command to run after a change to the port or the game's source:

    python3 port/menus/suite.py                    # every path of port/menus/scripts
    python3 port/menus/suite.py --windows          # the same on the port's Windows program, under Wine
    python3 port/menus/suite.py --part menus       # a part: menus, lobbies, games, campaign or link-games
    python3 port/menus/suite.py settings 'game-team-*'    # some paths, by name or pattern
    python3 port/menus/suite.py --resume           # go on where the last set was stopped
    python3 port/menus/suite.py --list             # the groups and what each needs; no run

Paths that play one game together are a group and run at once (GROUPS). Groups
run side by side too, with at most three copies of the game running at a time.
Every group is played by port/menus/run.py with --draw-frames 1s, --ready 90,
--pace and --preferences frozen. Each of the three copies has a map cache of its
own, which keeps the game's own copies of its maps. One path (FILLER) fills the
first cache before any other path starts a game, and the filled cache is then
copied for the other two. A path that did not go as written is played once more
at the end, with its group: on a busy machine a run can go wrong through no
fault of the port's.

At the end comes one table: each path, its result, the seconds its run took
and the first step that went wrong. The status is 0 when every path went as
written, 1 when one did not, 2 when the set is refused or run after run leaves
no table, and 130 when the set was stopped (Ctrl+C or a termination request);
--resume goes on from there. It is 1 too for a path name that fits none, for a
set that is going already and for a Windows image that does not link.
The state is in build/menus/set, with the tables of every run that went
wrong (wrong/). Python 3, standard library only.

To read the code begin at SetRun.play, the loop that starts and ends the runs.
next_group picks what is played next, and State keeps what came of it.
"""

import argparse
import collections
import fnmatch
import json
import os
import shutil
import signal
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
from runner import MENUS_OUT, PLAY_OUT, ROOT  # noqa: E402
from runner.loading import load_play_run  # noqa: E402
from runner.presses import black_presses  # noqa: E402
from runner.processes import environment_without_display  # noqa: E402
from runner.saves_folders import saves_folder  # noqa: E402
from runner.screens import row_words  # noqa: E402
from runner.scripts import script_paths, script_settings  # noqa: E402
from runner.tables import kept_table  # noqa: E402
from saves import HARMS  # noqa: E402

SET_OUT = os.path.join(MENUS_OUT, "set")
CACHE_OUT = os.path.join(PLAY_OUT, "cache")      # port/play's kept caches

# The paths that play one game together, the hosting copy first. The scripts'
# comments name their partners in words. A script's --online-loopback setting
# gives the base of its own network ports and then those of the other copies.
# A script that names other copies' bases is in one of these groups, and test.py
# checks the groups against those settings.
# (join-host-waits hosts three guests in turn, each a group of its own.)
GROUPS = [g.split() for g in """
end-link-three-host end-link-three-guest end-link-three-third
end-link-three-lobby-host end-link-three-lobby-guest end-link-three-lobby-third
end-link-three-results-host end-link-three-results-guest end-link-three-results-third
end-link-rules-host end-link-rules-guest
end-link-two-host end-link-two-guest
end-link-lead-host end-link-lead-guest
end-link-lobby-host end-link-lobby-guest
end-link-results-host end-link-results-guest
end-link-guest-lobby-host end-link-guest-lobby-guest
end-link-guest-results-host end-link-guest-results-guest
game-link-rehost-host game-link-rehost-guest game-link-rehost-third
game-link-lead-on-host game-link-lead-on-guest game-link-lead-on-third
game-link-leader-two-quits-host game-link-leader-two-quits-guest game-link-leader-two-quits-third
game-link-lead-two-host game-link-lead-two-guest game-link-lead-two-third
game-link-three-host game-link-three-guest game-link-three-third
game-link-three-quit-host game-link-three-quit-guest game-link-three-quit-third
game-link-lead-host game-link-lead-guest game-link-lead-third
game-link-leader-quits-host game-link-leader-quits-guest game-link-leader-quits-third
join-host-squad join-guest-two join-guest-third
game-link-back-host game-link-back-guest
game-link-type-host game-link-type-guest
game-link-two-player-host game-link-two-player-guest
game-link-late-host game-link-late-guest
game-link-again-host game-link-again-guest
game-link-host-two-quits game-link-host-two-guest
game-link-team-host game-link-team-guest
game-link-host game-link-guest
game-link-host-ends game-link-guest-stays
game-link-host-quits game-link-guest-takes-over
join-host-waits join-guest-four
join-host-waits join-guest-join-in
join-host-waits join-guest-pick-saved
join-host join-guest
join-host-leaves join-guest-stays
""".strip().splitlines()]

# The places a copy of the game can have, three. Each has a link tag of its own,
# which names the folder of the program it runs, and a kept cache of its own,
# which holds the game's map copies from run to run.
PLACES = 3
TAGS = ("menus", "menus-b", "menus-c")
CACHES = ("menus-game", "menus-game-b", "menus-game-c")
PART = ".part"      # the end of a cache's name while it is copied
# the path that fills the cache: the shortest that starts a game, on the
# game's own settings, which the frozen preferences then keep
FILLER = "game-split-screen-statistics"
# --pace's defaults, each a factor on every wait and hold of a script. One copy
# with no game has the shortest waits, since it waits for nothing but its own
# screens. The copies of a game wait for each other, and a game for its level.
# A second run has the longest waits.
PACE_ALONE, PACE_GAME, PACE_AGAIN = 0.1, 0.15, 0.25
READY, DRAW_FRAMES = 90.0, "1s"
TRIES = 2
# so many runs one after another that left no table: nothing can be played
# (no data, no build, a fault of the runner's), and the set ends there
NO_TABLES = 3
LOOK_EVERY = 0.2    # seconds between two looks at which runs are over
PARTS = ("menus", "lobbies", "games", "campaign", "link-games")
GOOD, WRONG, NOT_RUN = "good", "WRONG", "not played"
# A path's row in the set's table: whether it went as written (good), and the
# texts of its columns. step is the first step that went wrong, or "".
Row = collections.namedtuple("Row", "good name result seconds step")


def part_of(own):
    """The part of the set a path belongs to, one of PARTS, by its own
    settings: "campaign" where they have --campaign, else by whether other
    copies play with it and whether it starts a game."""
    linked = len(own.get("--online-loopback", [""])[-1].split(",")) > 1
    game = "--game-start" in own
    if "--campaign" in own:
        return "campaign"
    return ("link-games" if game else "lobbies") if linked else "games" if game else "menus"


def all_groups():
    """Every path's group: {names, part, game, makes, needs, seconds}. The
    groups that need most places come first, among equals those that start a
    game, then the longest. A script no line of GROUPS names is a group of its
    own. One that plays on kept saves "needs" the name of what another "makes"
    (run.py's --saves and --saves-new)."""
    paths = dict((os.path.splitext(os.path.basename(p))[0], p) for p in script_paths([]))
    named = [n for g in GROUPS for n in g]
    out = []
    for names in [g for g in GROUPS if all(n in paths for n in g)] + [[n] for n in sorted(paths) if n not in named]:
        own = [script_settings(paths[n])[0] for n in names]
        out.append({"names": names, "part": part_of(own[0]), "game": any("--game-start" in o for o in own),
                    "makes": own[0].get("--saves-new", [None])[-1], "needs": own[0].get("--saves", [None])[-1],
                    "seconds": max(float(o.get("--seconds", ["300"])[-1]) for o in own)})
    return sorted(out, key=lambda g: (-len(g["names"]), not g["game"], -g["seconds"]))


def chosen(groups, names, parts):
    """Those of `groups` (from all_groups) that hold a path of `names`
    (patterns) or of `parts`, or all of them when both are empty. A path is
    played with its partners, and with the path that makes the saves it needs.
    Raises SystemExit for a name that fits none."""
    if not names and not parts:
        return groups
    for n in names:
        if not any(fnmatch.fnmatch(x, n) for g in groups for x in g["names"]):
            raise SystemExit("menus/suite.py: no path %r in port/menus/scripts" % n)
    out = [g for g in groups if g["part"] in parts or any(fnmatch.fnmatch(x, n) for x in g["names"] for n in names)]
    needs = set(g["needs"] for g in out if g["needs"])
    return [g for g in groups if g in out or g["makes"] in needs]


def first_wrong(table):
    """The first step of a path's TABLE that went wrong, in words ("" when
    none did): its line, the step's own comment and what happened."""
    if not table.get("wrong"):
        return ""
    presses = table.get("presses") or []
    black = black_presses(presses)
    for r in presses:
        why = None
        read = r.get("read") or {}
        if r["as expected"] == "not read":
            why = "the game did not read it"
        elif r["as expected"] in ("no", "no screen read"):
            on = read.get("on") if read.get("on") is not None else r.get("top before")
            why = "read on %s" % ("screen 0x%x" % on if on is not None else "no screen")
        elif r.get("row as expected") in ("no", "no row read"):
            why = "read on %s" % (row_words(*r["row"]) if r.get("row") else "no row")
        elif read.get("moves", 1) > 1:
            why = "moved %d times" % read["moves"]
        elif r in black:
            why = "left a black picture"
        if why:
            return "line %s, %s: %s" % (r["line"], r["note"], why)
    missed = table.get("not made") or []
    if missed:
        return "line %s, %s: never made; %s" % (missed[0]["line"], missed[0]["note"], table.get("stop", "")[:160])
    return table["wrong"][0][:240]


def run_command(group, places, args):
    """port/menus/run.py's command for GROUP on PLACES (their numbers)."""
    names = group["names"]
    cmd = [sys.executable, args.runner] + names + ["--ready", "%g" % args.ready, "--draw-frames", args.draw_frames,
                                                  "--pace", "%g" % pace_of(group, args), "--preferences", "frozen",
                                                  "--caches", ",".join(CACHES[p] for p in places)]
    if args.windows:
        cmd += ["--windows"] + (["--film-decoder", args.film_decoder] if args.film_decoder else [])
    else:
        cmd += ["--tags", ",".join(TAGS[p] for p in places)]
    if len(names) > 1:
        cmd.append("--parallel")
    if args.pictures:
        cmd += ["--pictures", args.pictures]
    if args.data:
        cmd += ["--data", args.data]
    if args.menus_out:
        cmd += ["--menus-out", args.menus_out]
    return cmd


def pace_of(group, args):
    if args.pace is not None:
        return args.pace
    if group.get("again"):
        return PACE_AGAIN
    return PACE_GAME if group["game"] or len(group["names"]) > 1 else PACE_ALONE


def next_group(waiting, free, filled, filling, live=()):
    """The next group to start with FREE places, or None: the first of WAITING
    that fits and may go. A smaller group may pass a larger one that does not
    fit, but not one of PLACES copies, which would never get its places.
    FILLED says whether the map cache is filled, FILLING whether the path that
    fills it is being played. Until it is filled, every other group that starts
    a game waits. A group that needs kept saves waits until the group that makes
    them is over (LIVE: the groups being played)."""
    making = set(g.get("makes") for g in list(waiting) + list(live)) - {None}
    for g in waiting:
        if g.get("needs") in making:
            continue
        if g["game"] and not filled:
            if filling or g["names"] != [FILLER]:
                continue
        if len(g["names"]) <= free:
            return g
        if len(g["names"]) == PLACES:
            return None
    return None


class Refused(Exception):
    """The set cannot be played as asked; the words say why."""


class State:
    """What a set has done: its options, each path's run, and the seconds of
    each stretch, the time from a start or a --resume to the end or the stop.
    Each fact is one line in a file that only grows until the next set begins,
    so a stopped set loses nothing."""

    def __init__(self, path):
        self.path, self.set, self.runs, self.seconds, self.loads = path, None, {}, 0.0, []

    def begin(self, options):
        os.makedirs(os.path.dirname(self.path), exist_ok=True)
        with open(self.path, "w"):
            pass
        self.add({"set": options})

    def load(self):
        try:
            with open(self.path) as f:
                for line in f:
                    try:
                        self.take(json.loads(line))
                    except ValueError:
                        continue        # a line cut short as the set was stopped
        except OSError:
            pass
        return self.set is not None

    def add(self, fact):
        with open(self.path, "a") as f:
            f.write(json.dumps(fact, sort_keys=True) + "\n")
        self.take(fact)

    def take(self, fact):
        if "set" in fact:
            self.set = fact["set"]
        elif "path" in fact:
            self.runs.setdefault((fact["path"], fact["group"]), []).append(fact)
            self.loads.append(fact.get("load", 0.0))
        elif "stretch" in fact:
            self.seconds += fact["stretch"]

    def runs_of(self, name, group):
        """A path's runs in GROUP, in their order."""
        return self.runs.get((name, " ".join(group["names"])), [])

    def left(self, group):
        """Whether GROUP has a run to come: never played, or gone wrong
        fewer than TRIES times."""
        return any(len(runs) < TRIES and not any(r["result"] == GOOD for r in runs)
                   for runs in (self.runs_of(n, group) for n in group["names"]))


def table_text(groups, state, windows):
    """The set's table as text, and whether every path went as written. The
    paths that did not are at the top."""
    found = {}
    for group in groups:
        for name in group["names"]:
            runs = state.runs_of(name, group)
            good = next((r for r in runs if r["result"] == GOOD), None)
            last = good or (runs[-1] if runs else None)
            result = NOT_RUN if last is None else last["result"] + (
                ", run %d" % (runs.index(last) + 1) if good and runs.index(last) else "")
            why = "" if good and not runs.index(good) else next((r["step"] for r in reversed(runs) if r["step"]), "")
            row = Row(bool(good), name, result, "" if last is None else "%.0f" % last["seconds"],
                      ("run 1: " if good and why else "") + why)
            # (a path in several groups gets the row of its worst one: a path that did not go as written before one that
            # did, and one with a wrong step before one without)
            if name not in found or (row.good, not row.step) < (found[name].good, not found[name].step):
                found[name] = row
    rows = sorted(found.values(), key=lambda r: (r.good, r.name))
    wide = max([4] + [len(r.name) for r in rows])
    lines = ["%-*s  %-11s  %7s  %s" % (wide, "path", "result", "seconds", "the first step that went wrong")]
    lines += [("%-*s  %-11s  %7s  %s" % (wide, r.name, r.result, r.seconds, r.step)).rstrip() for r in rows]
    good = sum(r.good for r in rows)
    lines.append("%d of %d paths went as written on the %s program, in %.0f minutes%s" % (
        good, len(rows), "Windows" if windows else "Linux", state.seconds / 60.0,
        "" if not state.loads else " (the machine's load %.0f to %.0f)" % (min(state.loads), max(state.loads))))
    return "\n".join(lines) + "\n", good == len(rows)


def cache_folder(place, root=None):
    return os.path.join(root or CACHE_OUT, CACHES[place])


def spread_cache(place, places, root=None):
    """Saves the preferences the filling path left in PLACE's cache for
    every later run, and copies the cache to the others of `places`, the
    numbers of the places in use. A copy has its name only once it is whole:
    one cut short is not taken for a cache."""
    play = load_play_run()
    play.freeze_preferences(cache_folder(place, root))
    for p in places:
        if p != place:
            part = cache_folder(p, root) + PART
            for folder in (cache_folder(p, root), part):
                shutil.rmtree(folder, ignore_errors=True)
            subprocess.run(["cp", "-a", "--sparse=always", cache_folder(place, root), part], check=True)
            os.rename(part, cache_folder(p, root))


def cache_filled(place, root=None):
    """Whether PLACE's map cache is filled. The sign is the file of saved preferences: spread_cache has it written when
    the filling path is over, and each copy of the cache has it too."""
    return os.path.isfile(os.path.join(cache_folder(place, root), "preferences.kept"))


def drop_caches(root=None):
    for p in range(PLACES):
        for end in ("", PART):
            shutil.rmtree(cache_folder(p, root) + end, ignore_errors=True)


def keep_wrong(table, folder, run):
    """Copies a path's TABLE files into FOLDER, named for the RUN that went
    wrong: the next run writes over them."""
    os.makedirs(folder, exist_ok=True)
    for end in (".txt", ".json"):
        if os.path.exists(table + end):
            shutil.copy(table + end, os.path.join(folder, "%s-run-%d%s" % (os.path.basename(table), run, end)))


# the signals that asked the set to end; None for its own stop, when nothing
# can be played
STOPPED = []


def stop(signum, frame):
    STOPPED.append(signum)


def environment():
    """The runs' environment: no display, no window, no sound, and the
    software renderer's threads held to a few, since three copies share the
    machine."""
    env = environment_without_display("HALO2_PORT_SOUND_OUTPUT", "HALO2_PORT_SOUND_WAV")
    env.setdefault("LP_NUM_THREADS", "4")
    return env


def tables_folder(args):
    """The folder where run.py leaves the paths' tables for the program that is played."""
    return args.menus_out or os.path.join(MENUS_OUT, "windows" if args.windows else "")


def wrong_folder(args):
    """The folder where the set keeps the tables of the runs that went wrong."""
    return os.path.join(args.state, "wrong", "windows" if args.windows else "linux")


def say(text):
    print("%s %s" % (time.strftime("%H:%M:%S"), text), flush=True)


class SetRun:
    """What is left of a set, as it is played: the groups that wait, those that are going, and the places that are
    free. A group here can have two keys more than all_groups gives it. "again" is true when one of its paths was run
    before. "only" is there when the group is played just to fill the cache: its result is not noted."""

    def __init__(self, args, groups, state):
        self.args, self.state = args, state
        self.logs, self.wrongs, self.tables = os.path.join(args.state, "logs"), wrong_folder(args), tables_folder(args)
        self.environment = environment()
        left = [dict(g, again=any(state.runs_of(n, g) for n in g["names"])) for g in groups if state.left(g)]
        self.waiting, self.live, self.free = sorted(left, key=lambda g: g["again"]), [], list(range(args.copies))
        self.filled = all(cache_filled(place, args.cache_out) for place in self.free)
        if (any(g["game"] for g in self.waiting) and not self.filled
                and not any(g["names"] == [FILLER] for g in self.waiting)):
            filler, = [g for g in all_groups() if g["names"] == [FILLER]]
            self.waiting.insert(0, dict(filler, only="to fill the cache"))
        self.count, self.total = 0, sum(len(g["names"]) for g in self.waiting)
        self.empty = 0              # the runs one after another that left no table

    def play(self):
        """Plays the set; whether it came to its end."""
        began = time.time()
        os.makedirs(self.logs, exist_ok=True)
        if self.args.windows and self.waiting and not self.args.no_relink:
            self.link_windows()
        while (self.waiting or self.live) and not STOPPED:
            for job in [job for job in self.live if job["proc"].poll() is not None]:
                self.take(job)
            while self.free and self.waiting and not STOPPED and self.start_next():
                pass
            time.sleep(LOOK_EVERY)
        if STOPPED:
            say("stopping %d run%s" % (len(self.live), "" if len(self.live) == 1 else "s"))
            for job in self.live:
                job["proc"].send_signal(signal.SIGTERM)     # (run.py ends its games, and their folders go)
            for job in self.live:
                job["proc"].wait()
        self.state.add({"stretch": round(time.time() - began, 1)})
        return not STOPPED

    def link_windows(self):
        """Links the image, which every run then finds built."""
        say("linking the Windows image")
        if subprocess.run([sys.executable, self.args.runner, self.waiting[0]["names"][0], "--windows", "--ready", "90",
                           "--relink"], env=self.environment).returncode:
            raise SystemExit("menus/suite.py: no Windows image, so nothing can be played")

    def start_next(self):
        """Starts the next group that can go now; whether there was one."""
        filling = any(job["group"]["names"] == [FILLER] for job in self.live)
        group = next_group(self.waiting, len(self.free), self.filled, filling, [job["group"] for job in self.live])
        if group is None:
            return False
        self.waiting.remove(group)
        count = len(group["names"])
        places, self.free = self.free[:count], self.free[count:]
        log = os.path.join(self.logs, "%s%s.log" % (group["names"][0], "-windows" if self.args.windows else ""))
        with open(log, "w") as f:
            proc = subprocess.Popen(run_command(group, places, self.args), stdout=f, stderr=subprocess.STDOUT,
                                    env=self.environment, cwd=ROOT, start_new_session=True)
        self.live.append({"proc": proc, "group": group, "places": places, "began": time.time(), "log": log})
        return True

    def take(self, job):
        """Takes in a JOB that is over: frees its places, notes each path's result and says it. A group with a path that
        went wrong is played once more, after all the others. The run that fills the cache has it copied to the other
        places. NO_TABLES runs one after another without a table end the set."""
        group, took = job["group"], time.time() - job["began"]
        self.live.remove(job)
        self.free = sorted(self.free + job["places"])
        self.empty += 1
        words = []
        for name in group["names"]:
            step = self.take_table(name, job)
            if not group.get("only"):
                self.state.add({"path": name, "group": " ".join(group["names"]), "result": WRONG if step else GOOD,
                                "step": step, "seconds": round(took, 1), "load": round(os.getloadavg()[0], 1)})
                self.count += 1
            words.append("%s %s" % (name, WRONG + " (%s)" % step if step else GOOD))
        say("%d of %d: %s, %.0f s" % (self.count, self.total, "; ".join(words), took))
        if self.empty >= NO_TABLES:
            say("%d runs one after another left no table (%s): nothing can be played" %
                (self.empty, os.path.relpath(job["log"], ROOT)))
            STOPPED.append(None)
            return
        if group["names"] == [FILLER] and not self.filled:
            self.filled = True
            if os.path.isdir(cache_folder(job["places"][0], self.args.cache_out)):
                spread_cache(job["places"][0], range(self.args.copies), self.args.cache_out)
            else:
                say("the cache was not filled; each run copies its maps again")
        if self.state.left(group) and not group.get("only"):
            self.waiting.append(dict(group, again=True))
            self.total += len(group["names"])

    def take_table(self, name, job):
        """Reads the table that JOB left of the path and returns the first step that went wrong, "" for a good path. Without
        a table it returns the last line of the job's log. A table sets the count of runs without one back to 0
        (self.empty), and a table with a wrong step is copied to the folder of those."""
        path = os.path.join(self.tables, name)
        if not os.path.exists(path + ".json") or os.path.getmtime(path + ".json") < job["began"]:
            with open(job["log"], errors="replace") as f:
                last = [line for line in f.read().splitlines() if line.strip()][-1:] or ["no word in its log"]
            return "it left no table: %s" % last[0][:200]
        self.empty = 0
        step = first_wrong(kept_table(path + ".json"))
        if step:
            keep_wrong(path, self.wrongs, len(self.state.runs_of(name, job["group"])) + 1)
        return step


def arguments(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], epilog="port/menus/docs/paths.md, \"The whole set\"")
    ap.add_argument("paths", nargs="*", help="paths by name or pattern ('game-team-*'); each is played with its "
                    "partners (default: every path)")
    ap.add_argument("--part", action="append", default=[], choices=PARTS, help="a part of the set (repeatable): menus "
                    "(one copy, no game), lobbies (copies on system link, no game), games (one copy that starts a "
                    "game), campaign (its menus), link-games")
    ap.add_argument("--windows", action="store_true", help="on the port's Windows program, under Wine")
    ap.add_argument("--resume", action="store_true", help="go on with the last set, with its paths and options")
    ap.add_argument("--list", action="store_true", help="the groups in the order they are tried; no run")
    ap.add_argument("--table", action="store_true", help="the last set's table as far as it went; no run")
    ap.add_argument("--copies", type=int, default=PLACES, help="copies of the game at once, 1 to %d (default %d); a "
                    "group of more is not played" % (PLACES, PLACES))
    ap.add_argument("--pace", type=float, help="run.py's --pace (default: %g for one copy with no game, %g for the "
                    "others)" % (PACE_ALONE, PACE_GAME))
    ap.add_argument("--ready", type=float, default=READY, help="run.py's --ready (default %g)" % READY)
    ap.add_argument("--draw-frames", default=DRAW_FRAMES, help="run.py's --draw-frames (default %s)" % DRAW_FRAMES)
    ap.add_argument("--pictures", metavar="FOLDER", help="run.py's --pictures: one picture for each press")
    ap.add_argument("--keep-cache", action="store_true", help="leave the filled map caches for the next set (about "
                    "2 GB; run.py --clean deletes them)")
    ap.add_argument("--no-relink", action="store_true", help="with --windows: the image that is there")
    ap.add_argument("--film-decoder", metavar="FOLDER", help="run.py's --film-decoder, for --windows")
    ap.add_argument("--data", help="the data folder (default: $HALO2_PORT_DRIVE_D)")
    ap.add_argument("--runner", default=os.path.join(HERE, "run.py"), help=argparse.SUPPRESS)
    ap.add_argument("--menus-out", help=argparse.SUPPRESS)
    ap.add_argument("--state", default=SET_OUT, help=argparse.SUPPRESS)
    ap.add_argument("--cache-out", help=argparse.SUPPRESS)
    return ap.parse_args(argv)


def what_was_asked(args, state):
    """The options of the set to play: those of ARGS, or the last set's own, which --resume and --table go on with.
    The last set's pace, ready, draw_frames and pictures are then put into ARGS too. Raises Refused where there is no
    last set, or where ARGS names paths or parts beside it."""
    if not (args.resume or args.table):
        return {"paths": args.paths, "parts": args.part, "pace": args.pace, "ready": args.ready,
                "draw_frames": args.draw_frames, "pictures": args.pictures}
    if not state.load():
        raise Refused("there is no set to go on with (%s)" % os.path.relpath(state.path, ROOT))
    if args.paths or args.part:
        raise Refused("--resume goes on with the last set's own paths; give none")
    args.pace, args.ready, args.draw_frames, args.pictures = (state.set[k]
                                                              for k in ("pace", "ready", "draw_frames", "pictures"))
    return state.set


def check_playable(args, groups):
    """Raises Refused where GROUPS cannot be played: too few copies, no executable, no data."""
    large = [g for g in groups if len(g["names"]) > args.copies]
    if large:
        raise Refused("%s need%s %d copies at once and --copies is %d" %
                      (", ".join(g["names"][0] for g in large), "s" if len(large) == 1 else "",
                       max(len(g["names"]) for g in large), args.copies))
    if any(g["game"] for g in groups) and not os.environ.get("HALO2_PORT_XBE"):
        raise Refused("a path that starts a game needs the player's own executable, named by HALO2_PORT_XBE "
                      "(port/menus/docs/options.md); --part menus --part lobbies play without it")
    if args.film_decoder and not args.windows:
        raise Refused("--film-decoder goes with --windows: on Linux the program finds the films' decoder by itself")
    if not (args.data or os.environ.get("HALO2_PORT_DRIVE_D")):
        raise Refused("no data folder: --data, or HALO2_PORT_DRIVE_D")


def list_text(groups):
    lines = ["%-10s %d cop%s%s  %s" % (g["part"], len(g["names"]), "y" if len(g["names"]) == 1 else "ies",
                                       ", a game" if g["game"] else "", " ".join(g["names"]))
             for g in groups]
    return "\n".join(lines + ["%d paths in %d groups" % (len(set(n for g in groups for n in g["names"])), len(groups))])


def drop_saves(args, groups):
    """Deletes the saves that this set's paths made for one another."""
    out = tables_folder(args)
    for name in set(g["makes"] for g in groups if g["makes"]):
        for harm in [{}] + [{"--saves-harm": [kind]} for kind in sorted(HARMS)]:
            shutil.rmtree(saves_folder(dict(harm, **{"--saves": [name]}), "-windows" if args.windows else "", out),
                          ignore_errors=True)


def play(args, asked, groups, state):
    """Plays the set and writes its table; the exit status."""
    lock = load_play_run().take_lock(os.path.join(args.state, "lock"), "a set is going already (process %d)")
    try:
        if not args.resume:
            state.begin(asked)
            shutil.rmtree(wrong_folder(args), ignore_errors=True)
        for s in (signal.SIGINT, signal.SIGTERM):
            signal.signal(s, stop)
        whole = SetRun(args, groups, state).play()
        text, good = table_text(groups, state, args.windows)
        print("\n" + text, end="")
        with open(os.path.join(args.state, "table%s.txt" % ("-windows" if args.windows else "")), "w") as f:
            f.write(text)
        if not whole:
            print("menus/suite.py: stopped; --resume%s goes on from here" % (" --windows" if args.windows else ""))
            return 2 if None in STOPPED else 130
        if not args.keep_cache:
            drop_caches(args.cache_out)
        drop_saves(args, groups)
        return 0 if good else 1
    finally:
        shutil.rmtree(lock, ignore_errors=True)


def main(argv=None):
    args = arguments(argv)
    try:
        if not 1 <= args.copies <= PLACES:
            raise Refused("--copies takes 1 to %d" % PLACES)
        state = State(os.path.join(args.state, "%s.jsonl" % ("windows" if args.windows else "linux")))
        asked = what_was_asked(args, state)
        groups = chosen(all_groups(), asked["paths"], asked["parts"])
        if args.list:
            print(list_text(groups))
            return 0
        if args.table:
            text, good = table_text(groups, state, args.windows)
            print(text, end="")
            return 0 if good else 1
        check_playable(args, groups)
        return play(args, asked, groups, state)
    except Refused as why:
        print("menus/suite.py: %s" % why)
        return 2


if __name__ == "__main__":
    sys.exit(main())
