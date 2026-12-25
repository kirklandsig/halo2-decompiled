#!/usr/bin/env python3
"""port/menus/set.py: play the whole set of menu paths, or a part of it.

The one command to run after a change to the port or the game's source:

    python3 port/menus/set.py                    # every path of port/menus/scripts
    python3 port/menus/set.py --windows          # the same on the port's Windows program, under Wine
    python3 port/menus/set.py --part menus       # a part: menus, lobbies, games or link-games
    python3 port/menus/set.py settings 'game-team-*'    # some paths, by name or pattern
    python3 port/menus/set.py --resume           # go on where the last set was stopped
    python3 port/menus/set.py --list             # the groups and what each needs; no run

Paths that play one game together run at once (GROUPS), the groups one after
another, with at most three copies of the game running at a time. Every group
is played by port/menus/run.py with --draw-frames 1s, --ready 90, --pace and
--preferences frozen. The paths that start a game share one filled map cache:
the first path fills it, and it is copied for the other two places. A path
that did not go as written is played once more at the end, with its group: on
a busy machine a run can go wrong through no fault of the port's.

At the end comes one table: each path, its result, the seconds its run took
and the first step that went wrong. The status is 0 when every path went as
written, 1 when one did not, 2 when nothing could be played and 130 when the
set was stopped (Ctrl+C or a termination request); --resume goes on from there.
The state is in build/menus/set, with the tables of every run that went
wrong (wrong/). Python 3, standard library only.
"""

import argparse
import fnmatch
import importlib.util
import json
import os
import shutil
import signal
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
SET_OUT = os.path.join(ROOT, "build", "menus", "set")
CACHE_OUT = os.path.join(ROOT, "build", "play", "cache")      # port/play's kept caches

# The paths that play one game together, the hosting copy first. The scripts'
# comments name their partners in words; a script with other copies' port bases
# on its settings line is in one of these, and test.py holds the two together.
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

# The places a copy of the game can have, three: each with a link tag for the
# paths that play alone, one for those whose copies meet on the network (the
# two are linked apart) and a kept cache.
PLACES = 3
TAGS = ("menus", "menus-b", "menus-h")
TAGS_NATIVE = ("menus-c", "menus-d", "menus-e")
CACHES = ("menus-game", "menus-game-c", "menus-game-d")
PART = ".part"      # the end of a cache's name while it is copied
# the path that fills the cache: the shortest that starts a game, on the
# game's own settings, which the frozen preferences then keep
FILLER = "game-split-screen-statistics"
# --pace's default: one copy with no game waits for nothing but its own
# screens; the copies of a game wait for each other, and a game for its level.
# A second run has the longer waits.
PACE_ALONE, PACE_GAME, PACE_AGAIN = 0.1, 0.15, 0.25
READY, DRAW_FRAMES = 90.0, "1s"
TRIES = 2
# so many runs one after another that left no table: nothing can be played
# (no data, no build, a fault of the runner's), and the set ends there
NO_TABLES = 3
LOOK_EVERY = 0.2
PARTS = ("menus", "lobbies", "games", "campaign", "link-games")
GOOD, WRONG, NOT_RUN = "good", "WRONG", "not played"


def load_runner():
    spec = importlib.util.spec_from_file_location("menus_set_runner", os.path.join(HERE, "run.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def part_of(own):
    """The part of the set a path belongs to, by its own settings: whether
    other copies play with it, and whether it starts a game."""
    linked = len(own.get("--online-loopback", [""])[-1].split(",")) > 1
    game = "--game-start" in own
    if "--campaign" in own:
        return "campaign"
    return ("link-games" if game else "lobbies") if linked else "games" if game else "menus"


def all_groups(runner):
    """Every path's group, the ones that need most places first, then the
    longest: {names, part, game, native, seconds}. A script no line of GROUPS
    names is a group of its own. One that plays on kept saves "needs" the
    name of what another "makes" (run.py's --saves and --saves-new), and one
    on saves that no path makes is "given" once they are there. Its "ports"
    are the bases of the network ports its copies use."""
    paths = dict((os.path.splitext(os.path.basename(p))[0], p) for p in runner.script_paths([]))
    named = [n for g in GROUPS for n in g]
    out = []
    for names in [g for g in GROUPS if all(n in paths for n in g)] + [[n] for n in sorted(paths) if n not in named]:
        own = [runner.script_settings(paths[n])[0] for n in names]
        out.append({"names": names, "part": part_of(own[0]), "game": any("--game-start" in o for o in own),
                    "native": "--online-loopback" in own[0],
                    "ports": sorted(set(b for o in own for b in o.get("--online-loopback", [""])[-1].split(",") if b)),
                    "makes": own[0].get("--saves-new", [None])[-1], "needs": own[0].get("--saves", [None])[-1],
                    "given": all("--saves-given" not in o or runner.given_saves(o) for o in own),
                    "seconds": max(float(o.get("--seconds", ["300"])[-1]) for o in own)})
    return sorted(out, key=lambda g: (-len(g["names"]), not g["game"], -g["seconds"]))


def chosen(groups, names, parts):
    """The groups that hold a path of NAMES (patterns) or of PARTS; every
    group with neither, but for those whose saves (--saves-given) nobody has
    laid there. A path is played with its partners, and with the path that
    makes the saves it needs. Raises SystemExit for a name that fits none."""
    for g in groups:
        if not g["given"] and not set(names) & set(g["names"]) and (not (names or parts) or g["part"] in parts or any(
                fnmatch.fnmatch(x, n) for x in g["names"] for n in names)):
            print("menus/set.py: %s is left out: its saves are not there (--saves-given)" % " ".join(g["names"]))
    groups = [g for g in groups if g["given"] or set(names) & set(g["names"])]
    if not names and not parts:
        return groups
    for n in names:
        if not any(fnmatch.fnmatch(x, n) for g in groups for x in g["names"]):
            raise SystemExit("menus/set.py: no path %r in port/menus/scripts" % n)
    out = [g for g in groups if g["part"] in parts or any(fnmatch.fnmatch(x, n) for x in g["names"] for n in names)]
    needs = set(g["needs"] for g in out if g["needs"])
    return [g for g in groups if g in out or g["makes"] in needs]


def first_wrong(runner, table):
    """The first step of a path's TABLE that went wrong, in words ("" when
    none did): its line, the step's own comment and what happened."""
    if not table.get("wrong"):
        return ""
    presses = table.get("presses") or []
    black = runner.black_presses(presses)
    for r in presses:
        why = None
        read = r.get("read") or {}
        if r["as expected"] == "not read":
            why = "the game did not read it"
        elif r["as expected"] in ("no", "no screen read"):
            on = read.get("on") if read.get("on") is not None else r.get("top before")
            why = "read on %s" % ("screen 0x%x" % on if on is not None else "no screen")
        elif r.get("row as expected") in ("no", "no row read"):
            why = "read on %s" % (runner.row_words(*r["row"]) if r.get("row") else "no row")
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
        cmd.append("--windows")
    else:
        cmd += ["--tags", ",".join((TAGS_NATIVE if group["native"] else TAGS)[p] for p in places)]
    if len(names) > 1:
        cmd.append("--parallel")
    if args.pictures:
        cmd += ["--pictures", args.pictures, "--every", "1"]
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
    """The next group to start with FREE places, or None: in the list's
    order, a smaller one passing a larger that does not fit, but not one that
    needs every place (it would never get them). A group that keeps the cache
    waits until it is filled, and one that needs kept saves until the group
    that makes them is over (LIVE: the groups being played). Two that use the
    same network ports are never played at once: the game that comes second
    takes the network for unplugged."""
    taken = set(port for g in live for port in g.get("ports", ()))
    making = set(g.get("makes") for g in list(waiting) + list(live)) - {None}
    for g in waiting:
        if g.get("needs") in making or taken & set(g.get("ports", ())):
            continue
        if g["game"] and not filled:
            if filling or g["names"] != [FILLER]:
                continue
        if len(g["names"]) <= free:
            return g
        if len(g["names"]) == PLACES:
            return None
    return None


class State:
    """What a set has done, one line a fact in a file that only grows, so a
    stopped set loses nothing: the set's options, each path's run, and each
    stretch's seconds."""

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
    """The set's table: the paths that went wrong first."""
    found = {}
    for group in groups:
        for name in group["names"]:
            runs = state.runs_of(name, group)
            good = next((r for r in runs if r["result"] == GOOD), None)
            last = good or (runs[-1] if runs else None)
            result = NOT_RUN if last is None else last["result"] + (
                ", run %d" % (runs.index(last) + 1) if good and runs.index(last) else "")
            why = "" if good and not runs.index(good) else next((r["step"] for r in reversed(runs) if r["step"]), "")
            row = (bool(good), name, result, "" if last is None else "%.0f" % last["seconds"],
                   ("run 1: " if good and why else "") + why)
            # (a path in several groups is as good as in its worst one)
            if name not in found or (row[0], not row[4]) < (found[name][0], not found[name][4]):
                found[name] = row
    rows = sorted(found.values(), key=lambda r: r[:2])
    wide = max([4] + [len(r[1]) for r in rows])
    lines = ["%-*s  %-11s  %7s  %s" % (wide, "path", "result", "seconds", "the first step that went wrong")]
    lines += [("%-*s  %-11s  %7s  %s" % (wide, r[1], r[2], r[3], r[4])).rstrip() for r in rows]
    good = sum(r[0] for r in rows)
    lines.append("%d of %d paths went as written on the %s program, in %.0f minutes%s" % (
        good, len(rows), "Windows" if windows else "Linux", state.seconds / 60.0,
        "" if not state.loads else " (the machine's load %.0f to %.0f)" % (min(state.loads), max(state.loads))))
    return "\n".join(lines) + "\n", good == len(rows)


def cache_folder(place, root=None):
    return os.path.join(root or CACHE_OUT, CACHES[place])


def spread_cache(runner, place, places, root=None):
    """Saves the preferences the filling path left in PLACE's cache for
    every later run, and copies the cache to the other PLACES. A copy has
    its name only once it is whole: one cut short is not taken for a cache."""
    play = runner.load_play_run()
    play.freeze_preferences(cache_folder(place, root))
    for p in places:
        if p != place:
            part = cache_folder(p, root) + PART
            for folder in (cache_folder(p, root), part):
                shutil.rmtree(folder, ignore_errors=True)
            subprocess.run(["cp", "-a", "--sparse=always", cache_folder(place, root), part], check=True)
            os.rename(part, cache_folder(p, root))


def cache_filled(place, root=None):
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
    env = dict(os.environ)
    for name in ("DISPLAY", "WAYLAND_DISPLAY", "HALO2_PORT_WINDOW", "HALO2_PORT_SOUND_OUTPUT",
                 "HALO2_PORT_SOUND_WAV"):
        env.pop(name, None)
    env.setdefault("LP_NUM_THREADS", "4")
    return env


def say(text):
    print("%s %s" % (time.strftime("%H:%M:%S"), text), flush=True)


def play_set(args, runner, groups, state):
    """Plays what is left of the set; returns whether it came to its end."""
    logs = os.path.join(args.state, "logs")
    wrongs = os.path.join(args.state, "wrong", "windows" if args.windows else "linux")
    os.makedirs(logs, exist_ok=True)
    env = environment()
    tables = args.menus_out or (os.path.join(runner.MENUS_OUT, "windows") if args.windows else runner.MENUS_OUT)
    waiting = sorted((dict(g, again=any(state.runs_of(n, g) for n in g["names"])) for g in groups if state.left(g)),
                     key=lambda g: g["again"])
    free, live, filled = list(range(args.copies)), [], all(cache_filled(p, args.cache_out)
                                                               for p in range(args.copies))
    began = time.time()
    if any(g["game"] for g in waiting) and not filled and not any(g["names"] == [FILLER] for g in waiting):
        filler = [g for g in all_groups(runner) if g["names"] == [FILLER]]
        waiting = [dict(filler[0], only="to fill the cache")] + waiting
    if args.windows and waiting and not args.no_relink:
        for native in sorted(set(g["native"] for g in waiting)):
            some = next(g["names"][0] for g in waiting if g["native"] == native)
            say("linking the Windows image%s" % (" for the native network" if native else ""))
            done = subprocess.run([sys.executable, args.runner, some, "--windows", "--ready", "90", "--relink"], env=env)
            if done.returncode:
                raise SystemExit("menus/set.py: no Windows image, so nothing can be played")
    total = sum(len(g["names"]) for g in waiting)
    count = empty = 0
    while (waiting or live) and not STOPPED:
        for job in live[:]:
            if job["proc"].poll() is None:
                continue
            live.remove(job)
            took = time.time() - job["began"]
            group = job["group"]
            free = sorted(free + job["places"])
            words = []
            empty += 1
            for name in group["names"]:
                table = runner.kept_table(os.path.join(tables, name + ".json"))
                if not os.path.exists(os.path.join(tables, name + ".json")) or \
                        os.path.getmtime(os.path.join(tables, name + ".json")) < job["began"]:
                    with open(job["log"], errors="replace") as f:
                        last = [x for x in f.read().splitlines() if x.strip()][-1:] or ["no word in its log"]
                    table = {"wrong": ["it left no table: %s" % last[0][:200]]}
                else:
                    empty = 0
                step = first_wrong(runner, table)
                if step and empty == 0:
                    keep_wrong(os.path.join(tables, name), wrongs, len(state.runs_of(name, group)) + 1)
                if not group.get("only"):
                    state.add({"path": name, "group": " ".join(group["names"]), "result": WRONG if step else GOOD, "seconds": round(took, 1), "step": step,
                               "load": round(os.getloadavg()[0], 1)})
                    count += 1
                words.append("%s %s" % (name, WRONG + " (%s)" % step if step else GOOD))
            say("%d of %d: %s, %.0f s" % (count, total, "; ".join(words), took))
            if empty >= NO_TABLES:
                say("%d runs one after another left no table (%s): nothing can be played" % (
                    empty, os.path.relpath(job["log"], ROOT)))
                STOPPED.append(None)
                continue
            if group["names"] == [FILLER] and not filled:
                if os.path.isdir(cache_folder(job["places"][0], args.cache_out)):
                    spread_cache(runner, job["places"][0], range(args.copies), args.cache_out)
                    filled = True
                else:
                    say("the cache was not filled; each run copies its maps again")
                    filled = True
            if state.left(group) and not group.get("only"):
                waiting.append(dict(group, again=True))     # once more, after all the others
                total += len(group["names"])
        while free and waiting and not STOPPED:
            filling = any(j["group"]["names"] == [FILLER] for j in live)
            group = next_group(waiting, len(free), filled, filling, [j["group"] for j in live])
            if group is None:
                break
            waiting.remove(group)
            places, free = free[:len(group["names"])], free[len(group["names"]):]
            log = os.path.join(logs, "%s%s.log" % (group["names"][0], "-windows" if args.windows else ""))
            with open(log, "w") as f:
                proc = subprocess.Popen(run_command(group, places, args), stdout=f, stderr=subprocess.STDOUT, env=env,
                                        cwd=ROOT, start_new_session=True)
            live.append({"proc": proc, "group": group, "places": places, "began": time.time(), "log": log})
        time.sleep(LOOK_EVERY)
    if STOPPED:
        say("stopping %d run%s" % (len(live), "" if len(live) == 1 else "s"))
        for job in live:
            job["proc"].send_signal(signal.SIGTERM)     # run.py ends its games and their folders go
        for job in live:
            job["proc"].wait()
    state.add({"stretch": round(time.time() - began, 1)})
    return not STOPPED


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], epilog="port/menus/README.md, \"The whole set\"")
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
    ap.add_argument("--pictures", metavar="FOLDER", help="run.py's --pictures: one picture of each screen")
    ap.add_argument("--keep-cache", action="store_true", help="leave the filled map caches for the next set (about "
                    "2 GB; run.py --clean deletes them)")
    ap.add_argument("--no-relink", action="store_true", help="with --windows: the image that is there")
    ap.add_argument("--data", help="the data folder (default: $HALO2_PORT_DRIVE_D)")
    ap.add_argument("--runner", default=os.path.join(HERE, "run.py"), help=argparse.SUPPRESS)
    ap.add_argument("--menus-out", help=argparse.SUPPRESS)
    ap.add_argument("--state", default=SET_OUT, help=argparse.SUPPRESS)
    ap.add_argument("--cache-out", help=argparse.SUPPRESS)
    args = ap.parse_args(argv)
    if not 1 <= args.copies <= PLACES:
        print("menus/set.py: --copies takes 1 to %d" % PLACES)
        return 2
    runner = load_runner()
    state = State(os.path.join(args.state, "%s.jsonl" % ("windows" if args.windows else "linux")))
    asked = {"paths": args.paths, "parts": args.part, "pace": args.pace, "ready": args.ready,
             "draw_frames": args.draw_frames, "pictures": args.pictures}
    if args.resume or args.table:
        if not state.load():
            print("menus/set.py: there is no set to go on with (%s)" % os.path.relpath(state.path, ROOT))
            return 2
        if args.paths or args.part:
            print("menus/set.py: --resume goes on with the last set's own paths; give none")
            return 2
        asked = state.set
        args.pace, args.ready, args.draw_frames, args.pictures = (asked[k] for k in ("pace", "ready", "draw_frames",
                                                                                      "pictures"))
    groups = chosen(all_groups(runner), asked["paths"], asked["parts"])
    if args.list:
        for g in groups:
            print("%-10s %d cop%s%s  %s" % (g["part"], len(g["names"]), "y" if len(g["names"]) == 1 else "ies",
                                            ", a game" if g["game"] else "", " ".join(g["names"])))
        print("%d paths in %d groups" % (len(set(n for g in groups for n in g["names"])), len(groups)))
        return 0
    if args.table:
        text, good = table_text(groups, state, args.windows)
        print(text, end="")
        return 0 if good else 1
    large = [g for g in groups if len(g["names"]) > args.copies]
    if large:
        print("menus/set.py: %s need%s %d copies at once and --copies is %d" % (
            ", ".join(g["names"][0] for g in large), "s" if len(large) == 1 else "", max(len(g["names"]) for g in large),
            args.copies))
        return 2
    if any(g["game"] for g in groups) and not os.environ.get("HALO2_PORT_XBE"):
        print("menus/set.py: a path that starts a game needs the player's own executable, named by HALO2_PORT_XBE "
              "(port/menus/README.md, \"A game start\"); --part menus --part lobbies play without it")
        return 2
    if not (args.data or os.environ.get("HALO2_PORT_DRIVE_D")):
        print("menus/set.py: no data folder: --data, or HALO2_PORT_DRIVE_D")
        return 2
    lock = runner.load_play_run().take_lock(os.path.join(args.state, "lock"), "a set is going already (process %d)")
    try:
        if not args.resume:
            state.begin(asked)
            shutil.rmtree(os.path.join(args.state, "wrong", "windows" if args.windows else "linux"), ignore_errors=True)
        for s in (signal.SIGINT, signal.SIGTERM):
            signal.signal(s, stop)
        whole = play_set(args, runner, groups, state)
        text, good = table_text(groups, state, args.windows)
        print("\n" + text, end="")
        with open(os.path.join(args.state, "table%s.txt" % ("-windows" if args.windows else "")), "w") as f:
            f.write(text)
        if not whole:
            print("menus/set.py: stopped; --resume%s goes on from here" % (" --windows" if args.windows else ""))
            return 2 if None in STOPPED else 130
        if not args.keep_cache:
            drop_caches(args.cache_out)
        for name in set(g["makes"] for g in groups if g["makes"]):
            for harm in [{}] + [{"--saves-harm": [kind]} for kind in sorted(runner.keeping.HARMS)]:
                shutil.rmtree(runner.saves_folder(
                    dict(harm, **{"--saves": [name]}), "-windows" if args.windows else "",
                    args.menus_out or os.path.join(runner.MENUS_OUT, "windows" if args.windows else "")),
                    ignore_errors=True)
        return 0 if good else 1
    finally:
        shutil.rmtree(lock, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
