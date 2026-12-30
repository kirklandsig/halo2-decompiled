"""Check suite.py on a stand-in for run.py, the lists of paths and screens in docs/paths.md, and test.py itself.
Start with the_set_plays_every_path_three_copies_at_most. It plays a whole set through play_stand_in_set, in which
SET_RUNNER takes the place of run.py and starts no game."""
import collections
import glob
import json
import os
import re
import signal
import subprocess
import sys
import tempfile
import textwrap

import suite
from runner import MENUS, ROOT, SCRIPTS
from runner.screen_names import screen_names
from runner.scripts import expected_screen, script_settings
from tests.common import check, read_file, scratch_root, scripts, steps_of, wait_for, written


@check
def the_set_has_every_path_with_its_partners():
    """suite.py's groups: every script is in one, each group's copies name each other's port bases and no other's, a
    script that names other copies' bases is never alone, and the parts share the paths out among them."""
    groups = suite.all_groups()
    names = sorted(os.path.splitext(os.path.basename(p))[0] for p in scripts())
    assert sorted(set(n for g in groups for n in g["names"])) == names
    for g in groups:
        assert len(g["names"]) <= suite.PLACES, g
        own = [script_settings(os.path.join(SCRIPTS, n + ".txt"))[0] for n in g["names"]]
        bases = [o.get("--online-loopback", [""])[-1].split(",") for o in own]
        if len(g["names"]) == 1:
            assert len(bases[0]) == 1, "%s has partners and no group" % g["names"][0]
        else:
            firsts = [b[0] for b in bases]
            assert len(set(firsts)) == len(firsts), g
            for b in bases:
                assert set(b) <= set(firsts), (g, b)
        said = {}
        for n in g["names"]:
            said[n] = read_file(os.path.join(SCRIPTS, n + ".txt"))
        for n in g["names"]:
            # (a host that waits for more than one guest in turn does not name each)
            assert len(g["names"]) == 1 or any(x in said[n] or n in said[x] for x in g["names"] if x != n), (n, g)
    parts = dict((part, suite.chosen(groups, [], [part])) for part in suite.PARTS)
    assert (sum(g["part"] == part for part, v in parts.items() for g in v) == len(groups)
            and all(parts.values())), parts
    # a path on kept saves brings the one that makes them, from any part
    for g in (g for g in groups if g["needs"]):
        maker = [x for x in groups if x["makes"] == g["needs"]]
        assert len(maker) == 1 and maker[0] in suite.chosen(groups, g["names"], []), (g, maker)
    # a path by its name brings its partners, a pattern all it fits
    assert [g["names"] for g in suite.chosen(groups, ["game-link-guest"], [])] == [
            ["game-link-host", "game-link-guest"]]
    assert len(suite.chosen(groups, ["game-team-*"], [])) == 4 and suite.chosen(groups, [], []) == groups
    for wrong in ("no-such-path", "game-teem-*"):
        try:
            suite.chosen(groups, [wrong], [])
        except SystemExit as e:
            assert wrong in str(e), e
        else:
            raise AssertionError("%s was taken" % wrong)


# A stand-in for run.py as suite.py starts it. It writes each path's table as the path's plan asks and notes the start and
# the end of each run (set_log reads the notes). A plan has a letter for each run, and its last letter stands for all
# later runs: g good, w a press read on another screen, n no table at all, s waits until it is stopped. A path without a
# plan is good.
SET_RUNNER = textwrap.dedent("""\
    import argparse, json, os, signal, sys, time
    ap = argparse.ArgumentParser()
    ap.add_argument("names", nargs="*")
    for o in ("--ready", "--draw-frames", "--pace", "--preferences", "--caches", "--tags", "--menus-out"):
        ap.add_argument(o)
    for o in ("--parallel", "--windows", "--relink"):
        ap.add_argument(o, action="store_true")
    a = ap.parse_args()
    d, suite = os.environ["MENUS_TEST_SET"], os.getppid()
    with open("/proc/self/stat") as f:
        began = int(f.read().rsplit(")", 1)[1].split()[19])     # the kernel's own start time of this run
    def note(what):
        with open(os.path.join(d, "log"), "a") as f:
            f.write(json.dumps([what, time.time(), a.names, a.caches, a.tags, a.pace, a.windows, began]) + "\\n")
    if a.relink:
        note("relink")
        sys.exit(0)
    signal.signal(signal.SIGTERM, lambda *x: (note("stopped"), sys.exit(1)))
    note("start")
    plans = json.load(open(os.path.join(d, "plans")))
    time.sleep(0.15)
    if a.names == ["game-split-screen-statistics"]:
        z = os.path.join(d, "cache", a.caches, "z")
        os.makedirs(z, exist_ok=True)
        with open(os.path.join(z, "preferences.dat"), "w") as f:
            f.write("as left")
    for n in a.names:
        runs = os.path.join(d, n + ".runs")
        k = os.path.getsize(runs) if os.path.exists(runs) else 0
        open(runs, "a").write("x")
        how = plans.get(n, "g")[min(k, len(plans.get(n, "g")) - 1)]
        while how == "s" and os.getppid() == suite:     # (until it is stopped)
            time.sleep(0.05)
        if how == "n":
            print("the stand-in says no")
            continue
        press = {"line": 7, "note": "main menu [0x6 1/5]: up", "as expected": "yes" if how == "g" else "no",
                 "read": {"on": 9}, "row as expected": "-"}
        with open(os.path.join(a.menus_out, n + ".json"), "w") as f:
            json.dump({"name": n, "presses": [press], "wrong": [] if how == "g" else ["1 press"]}, f)
    note("end")
    sys.exit(0)
""")


def play_stand_in_set(d, plans, *extra, wait=True, env=None):
    """suite.py on SET_RUNNER with its state, tables and caches in D; the finished process, or the running one."""
    for name in ("menus", "cache"):
        os.makedirs(os.path.join(d, name), exist_ok=True)
    runner = os.path.join(d, "runner.py")
    for name, text in ((runner, SET_RUNNER), (os.path.join(d, "plans"), json.dumps(plans))):
        written(name, text)
    cmd = [sys.executable, os.path.join(MENUS, "suite.py")] + list(extra) + [
        "--runner", runner, "--state", os.path.join(d, "set"), "--menus-out", os.path.join(d, "menus"),
        "--cache-out", os.path.join(d, "cache")]
    env = dict(dict(os.environ, MENUS_TEST_SET=d, HALO2_PORT_DRIVE_D=d, HALO2_PORT_XBE="none"), **(env or {}))
    if not wait:
        return subprocess.Popen(cmd, cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    return subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True, timeout=900)


# One note of SET_RUNNER's. what is "start", "end", "stopped" or "relink", and second the time of the note. names, caches,
# tags, pace and windows are the options of the run. began is the kernel's own start time of the run.
Note = collections.namedtuple("Note", "what second names caches tags pace windows began")


def set_log(d):
    """The notes that SET_RUNNER made in D, in their order."""
    with open(os.path.join(d, "log")) as f:
        return [Note(*json.loads(line)) for line in f]


@check
def the_set_plays_every_path_three_copies_at_most():
    """The whole set on a stand-in runner: every group once and its copies in one run, never more than three copies at a
    time, each place's cache and link tag in one run at a time, the path that fills the cache before any other that
    starts a game and its cache copied for the other places; a path that went wrong once is played again with its
    partners, after all the others and at the longer waits, and is good; one that goes wrong twice is WRONG in the first
    row of the table, with its first wrong step, and the status is 1. The caches go at the end."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        p = play_stand_in_set(d, {"settings": "wg", "game-link-guest": "ww", "online": "wg"})
        assert p.returncode == 1, p.stdout[-3000:] + p.stderr
        log = set_log(d)
        groups = suite.all_groups()
        starts = [e for e in log if e.what == "start"]
        want = sorted([g["names"] for g in groups] + [["settings"], ["online"], ["game-link-host", "game-link-guest"]])
        assert sorted(e.names for e in starts) == want, len(starts)
        live, most = {}, 0
        for e in log:
            if e.what == "end":
                del live[tuple(e.names)]
                continue
            places = e.caches.split(",") + e.tags.split(",")
            assert len(places) == 2 * len(e.names), (e.names, places)
            for other in live.values():
                assert not set(places) & set(other), (e.names, places, other)
            live[tuple(e.names)] = places
            most = max(most, sum(len(n) for n in live))
        assert most == suite.PLACES and not live, (most, live)
        games = [g["names"] for g in groups if g["game"]]
        ended = next(e.second for e in log if e.what == "end" and e.names == [suite.FILLER])
        assert all(e.second >= ended or e.names == [suite.FILLER] for e in starts if e.names in games)
        again = [e for i, e in enumerate(starts) if e.names in [x.names for x in starts[:i]]]
        assert sorted(e.names for e in again) == [["game-link-host", "game-link-guest"], ["online"], ["settings"]], again
        # (by the kernel's times: a run notes its start once its own Python is up, later on a busy machine)
        assert min(e.began for e in again) >= max(e.began for e in starts if e not in again), (again, starts)
        assert set(e.pace for e in again) == {"%g" % suite.PACE_AGAIN}, again
        table = p.stdout[p.stdout.index("\npath "):].strip().splitlines()
        assert table[1].split()[:2] == ["game-link-guest", "WRONG"], table[:3]
        assert table[1].endswith("line 7, main menu [0x6 1/5]: up: read on screen 0x9"), table[1]
        paths = len(set(n for g in groups for n in g["names"]))
        assert (len(table) == 2 + paths and table[-1].startswith("%d of %d paths went as written on the Linux program" %
                                                                 (paths - 1, paths))), table[-1]
        settings = next(t for t in table if t.startswith("settings "))
        assert "good, run 2" in settings and "run 1: line 7" in settings, settings
        # (a second run writes over the first one's table: those that went wrong are kept)
        kept = os.listdir(os.path.join(d, "set", "wrong", "linux"))
        assert sorted(kept) == ["game-link-guest-run-1.json", "game-link-guest-run-2.json", "online-run-1.json",
                                "settings-run-1.json"], kept
        assert os.listdir(os.path.join(d, "cache")) == [], os.listdir(os.path.join(d, "cache"))
        # a path on kept saves starts when the one that makes them is over
        for g in (g for g in groups if g["needs"]):
            maker = next(x["names"] for x in groups if x["makes"] == g["needs"])
            over = next(i for i, e in enumerate(log) if e.what == "end" and e.names == maker)
            assert over < next(i for i, e in enumerate(log) if e.what == "start" and e.names == g["names"]), g


@check
def a_stopped_set_goes_on_where_it_was():
    """A termination request ends the runs that are going, writes the table so far and gives status 130; --resume plays
    only what was not finished, with the set's own paths and options; the cache filled before the stop is not filled
    again. With nothing to go on with, and with paths of its own, --resume is refused. A set all good ends with status
    0."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        none = play_stand_in_set(d, {}, "--resume")
        assert none.returncode == 2 and "no set to go on with" in none.stdout, none.stdout
        # (the filling path, two others, and one that takes for ever at first)
        chosen = ["game-split-screen", "game-split-screen-statistics", "settings", "online"]
        p = play_stand_in_set(d, {"game-split-screen": "sg"}, "--pace", "0.2", *chosen, wait=False)

        def three_are_over():
            """whether the set has written down three results, and the path that takes for ever has counted its run"""
            state = os.path.join(d, "set", "linux.jsonl")
            return os.path.exists(state) and read_file(state).count('"result"') == 3 and os.path.exists(
                os.path.join(d, "game-split-screen.runs"))
        assert wait_for(three_are_over), read_file(os.path.join(d, "log"))
        p.send_signal(signal.SIGTERM)
        said = p.communicate(timeout=300)[0]
        assert p.returncode == 130 and "--resume goes on from here" in said, said
        assert "3 of 4 paths went as written" in said and "not played" in said, said
        assert set_log(d)[-1].what == "stopped", set_log(d)[-1]
        before = len(set_log(d))
        refused = play_stand_in_set(d, {}, "--resume", "settings")
        assert refused.returncode == 2 and "give none" in refused.stdout, refused.stdout
        p = play_stand_in_set(d, {"game-split-screen": "sg"}, "--resume")
        assert p.returncode == 0 and "4 of 4 paths went as written" in p.stdout, p.stdout + p.stderr
        after = [e for e in set_log(d)[before:] if e.what == "start"]
        assert [e.names for e in after] == [["game-split-screen"]] and after[0].pace == "0.2", after


@check
def a_set_that_cannot_play_says_so():
    """Three runs one after another that leave no table end the set (no data, a fault of the runner's) with what the
    last of them said, and not with a failure for each path; without the player's executable the paths that start a game
    are refused and the others are played; the Windows set links its images first, gives no link tags and has a state of
    its own."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        log_file = os.path.join(d, "log")
        menus_only = [g["names"][0] for g in suite.chosen(suite.all_groups(), [], ["menus"])]
        p = play_stand_in_set(d, dict((n, "n") for n in menus_only), "--part", "menus")
        assert p.returncode == 2 and "nothing can be played" in p.stdout, p.stdout
        assert "it left no table: the stand-in says no" in p.stdout, p.stdout[-800:]
        # (PLACES runs begin at once. Each of the NO_TABLES runs that end the set but the last makes room for one more)
        most = suite.PLACES + suite.NO_TABLES - 1
        assert sum(e.what == "start" for e in set_log(d)) <= most, len(set_log(d))
        for part, status, words in (("games", 2, "HALO2_PORT_XBE"), ("lobbies", 0, "went as written")):
            if os.path.exists(log_file):
                os.unlink(log_file)
            p = play_stand_in_set(d, {}, "--part", part, env={"HALO2_PORT_XBE": ""})
            assert p.returncode == status and words in p.stdout, (part, p.stdout + p.stderr)
        os.unlink(log_file)
        p = play_stand_in_set(d, {}, "--windows", "settings", "online-native")
        assert p.returncode == 0 and "on the Windows program" in p.stdout, p.stdout + p.stderr
        log = set_log(d)
        assert log[0].what == "relink" and [e.what for e in log].count("relink") == 1, log
        assert all(e.windows and e.tags is None for e in log if e.what == "start"), log
        assert sorted(n for n in os.listdir(os.path.join(d, "set")) if n.endswith("jsonl")) == [
            "linux.jsonl", "windows.jsonl"]


@check
def every_path_is_in_the_table_of_paths():
    """The table of paths in docs/paths.md names each script once at least, and no script that is not there. A name that
    begins with a hyphen takes the place of the last word of the name before it, and the table of the games of two and
    three copies leaves out the beginning all its names share."""
    text = read_file(os.path.join(MENUS, "docs", "paths.md"))
    named, shared, before = set(), "", None
    for line in text[text.index("\n## The scripts\n"):text.index("\n## The screens no path opens\n")].split("\n"):
        m = re.match(r"\| Scripts? \(`([a-z-]+)` before each\)", line)
        shared = m.group(1) if m else "" if line.startswith("### ") else shared
        for name in re.findall(r"`([a-z0-9-]+)`", line.split("|")[1]) if line.startswith("| `") else ():
            before = before.rsplit("-", 1)[0] + name if name.startswith("-") else name
            named.add(shared + before)
    there = set(os.path.splitext(os.path.basename(p))[0] for p in glob.glob(os.path.join(SCRIPTS, "*.txt")))
    assert named == there, (sorted(there - named), sorted(named - there))


@check
def every_screen_is_named_or_accounted_for():
    """Every screen the game's source names is on some script's way, or in docs/paths.md's list of the screens no path
    opens."""
    text = read_file(os.path.join(MENUS, "docs", "paths.md"))
    section = text[text.index("## The screens no path opens"):].split("\n## ")[0]
    listed = set(int(x, 16) for x in re.findall(r"\b0x[0-9a-f]+\b", section))
    opened = set(expected_screen(s["note"]) for path in scripts() for s in steps_of(path))
    names = screen_names()
    assert len(names) >= 75, "the source names %d screens" % len(names)
    missing = sorted(set(names) - opened - listed)
    assert not missing, "no path opens, and docs/paths.md does not list: %s" % " ".join(
        "0x%x (%s)" % (i, names[i]) for i in missing)
    both = sorted(opened & listed)
    assert not both, "listed as not opened, and opened: %s" % " ".join("0x%x" % i for i in both)
    counts = re.search(r"The source gives (\d+) screen ids a name; the scripts name (\d+) of them", section)
    assert [int(x) for x in counts.groups()] == [len(names), len(opened & set(names))], (
        counts.groups(), len(names), len(opened & set(names)))


@check
def the_checks_are_forked_by_one_thread():
    """test.py forks each check's process while it has no second thread itself. Two checks run one after the other, and
    Python gives no warning. Python 3.12 and later warn of a fork beside another thread, after which the new process can
    wait for good for a lock that the thread held."""
    p = subprocess.run([sys.executable, "-W", "always::DeprecationWarning", os.path.join(MENUS, "test.py"), "-k", "scripts_start",
                        "-j", "1"], capture_output=True, text=True, timeout=120)
    assert p.returncode == 0 and p.stdout.endswith("2 passed, 0 failed, 0 skipped\n"), p.stdout + p.stderr
    assert [line.split()[-1] for line in p.stdout.splitlines() if line.startswith("ok ")] == [
        "scripts_start_a_lobby_game_only_when_allowed", "scripts_start_with_the_presses_to_the_main_menu"], p.stdout
    assert "multi-threaded" not in p.stderr, p.stderr
