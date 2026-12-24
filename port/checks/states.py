#!/usr/bin/env python3
"""port/checks/states.py: the same play on two builds of the game, one at
each of two optimisation levels, and where the states they reach part.

    python3 port/checks/states.py --data DIR [--xbe FILE]      # builds, plays, compares
    python3 port/checks/states.py --compare A.tsv B.tsv [AGAIN.tsv]
    python3 port/checks/states.py --fields A.state B.state [AGAIN.state]

A place where the game's source leans on something the language does not
promise is one that a compiler may answer another way when it optimises
more. The checkers (run.py) name such places by the rule that is broken;
this names what comes of them. The game is played three times: twice on the
usual build and once on the other level (--game-opt, 2 unless said
otherwise). Each run writes a line for every tick (host/states.cpp): the random
seed and a sum of each table of the game's state. What differs between the
two runs of one build is the clock's or the machine's doing; what differs
between the two builds and not between those is the compiler's, and the exit
status is then 1.

With --flag the other build has options of the compiler's own as well, or,
with --game-opt 0, those alone. --flag=-ftrivial-auto-var-init=zero clears
every variable that a function makes and does not set: what differs then was
made from whatever the stack held.

The play is the campaign's opening with no button pressed in it, from a new
profile, through port/play/run.py. Every frame runs one tick, whatever the
clock says, and the random seeds are set from a map's options to the end
of its first tick and at each beginning, so the runs draw the same numbers.
What follows "--" goes to port/play/run.py as it is, after this file's own
options for it: another script, more seconds.

With --play PADS that many gamepads play in the level: what each holds on a
tick is worked out from the tick alone (host/states.cpp), so every run has the
same buttons on the same ticks. A gamepad script's own presses are read a
frame earlier or later in every run, so a script is for the menus only.

Each run also writes its whole state once, after the tick --whole names, and
the words in which the two builds' states differ, and the two runs of one
build do not, are named by their table, their record and their place in it.
Where a table parts at an earlier tick, the three runs are played once more
and their states taken there. The copies of the state are deleted: they hold
what the game made of the player's data.

What it leaves, in build/checks/TAG/ (states): first.tsv, again.tsv and
other.tsv, and summary.txt.
"""

import argparse
import collections
import importlib.util
import os
import struct
import subprocess
import sys
from pathlib import Path

CHECKS = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
_spec = importlib.util.spec_from_file_location("port_checks_run", CHECKS / "run.py")
checks = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(checks)

# the game's functions host/states.cpp stands in front of
NAMES = ("?game_state_cache_allocate@@YIPAXJJ@Z", "?main_time_advance_frame@@YIMXZ",
         "?game_options_apply@@YIXPBUs_game_options@@@Z", "?resource_loading_start_requested_waits@@YIXXZ",
         "?game_loop_run_ticks@@YIXJPAM@Z", "?input_update_all@@YIXXZ", "_GetTickCount@0",
         "?object_tick_before_physics@@YG_NJ@Z",
         "?sound_choose_permutation@@YIXJPAUs_sound_permutation_reference@@PA_N@Z")
START = "port/link/start.cpp=port/checks/host/states.cpp"
# the opening alone: nothing pressed in it, and the next level left as it begins
PLAY = ["--script", "campaign", "--drive", "--drive-opt", "skip=0", "--drive-opt", "level2=0", "--no-trace",
        "--graphics", "software", "--difficulty", "normal"]
SECONDS = 300
WHOLE = 5700
RUNS = (("first", False), ("again", False), ("other", True))


# ------------------------------------------------------------- the comparison

def read_states(path):
    """A run's lines: (the columns' names, {tick: the line's words}). A line cut short by the run's end is left out."""
    lines = [line.rstrip("\n").split("\t") for line in open(path)]
    if not lines or lines[0][0] != "tick":
        raise ValueError("%s has no line of names" % path)
    return lines[0], {int(w[0]): w for w in lines[1:] if len(w) == len(lines[0])}


def part(a, b):
    """Where two runs part: (the ticks both have, {column: (the first tick that differs, how many do)})."""
    names, first = a
    if b[0] != names:
        raise ValueError("the two runs have not the same tables")
    second = b[1]
    ticks = sorted(set(first) & set(second))
    found = collections.OrderedDict()
    for i, name in enumerate(names[1:], 1):
        differ = [t for t in ticks if first[t][i] != second[t][i]]
        if differ:
            found[name] = (differ[0], len(differ))
    return ticks, found


def compare(a, b, again=None):
    """The two builds' runs, and the first build's second run: (the summary's lines, {column: first tick} of what is
    the compiler's)."""
    ticks, found = part(a, b)
    if not ticks:
        return ["states: the two runs have no tick in common"], {"tick": 0}
    noise = part(a, again)[1] if again else {}
    own = collections.OrderedDict((n, t[0]) for n, t in sorted(found.items(), key=lambda x: x[1]) if n not in noise)
    lines = ["states: %d ticks in both builds' runs, %d columns: %d the same all through, %d differ between runs of "
             "one build too, %d differ between the builds alone" % (
                 len(ticks), len(a[0]) - 1, len(a[0]) - 1 - len(set(found) | set(noise)), len(noise), len(own))]
    for name in own:
        lines.append("  BUILDS %s: from tick %d, in %d ticks" % ((name,) + found[name]))
    for name, (tick, count) in sorted(noise.items(), key=lambda x: x[1]):
        lines.append("  runs   %s: from tick %d, in %d ticks" % (name, tick, count))
    return lines, own


# ------------------------------------------------- the fields of a whole state

MARK = 0x64407440           # in the head of every table (include/data_array.h), at +0x2c
HEAD = 0x4c


def word(state, at):
    return struct.unpack_from("<I", state, at)[0]


def fields(a, b, again=None, most=60):
    """The lines that name the fields in which two whole states of one tick differ, but for those in which the first
    build's second run differs from its first. The numbers in them are the port's own runs' values."""
    count = min(len(a), len(b), len(again or a)) // 4
    one, two = struct.unpack("<%dI" % count, a[:count * 4]), struct.unpack("<%dI" % count, b[:count * 4])
    three = struct.unpack("<%dI" % count, again[:count * 4]) if again else one
    heads = [i * 4 - 0x2c for i, w in enumerate(one) if w == MARK and i * 4 >= 0x2c and i * 4 + 0x20 <= count * 4]
    # where the state lay in memory: a table's records follow its head, so each table names the same place
    votes = collections.Counter(word(a, h + 0x44) - (h + HEAD) for h in heads)
    base = votes.most_common(1)[0][0] if votes else 0
    owner, objects = {}, None
    for h in heads:
        name = a[h:h + 0x20].split(b"\0")[0].decode("latin1")
        records, size, data = word(a, h + 0x20), word(a, h + 0x24), word(a, h + 0x44) - base
        if not 0 <= data <= data + records * size <= count * 4:
            continue
        if name == "object":
            objects = (records, size, data)
        for at in range(h, h + HEAD, 4):
            owner[at // 4] = (name + "'s head", 0, at - h)
        for at in range(data, data + records * size, 4):
            owner[at // 4] = (name, (at - data) // size, (at - data) % size)
    lines = []
    if objects:
        # the objects themselves lie in a heap: each from its place there to the next one's
        def places(state):
            records, size, data = objects
            found = []
            for k in range(records):
                entry = data + k * size
                at = word(state, entry + 8) - base
                if struct.unpack_from("<H", state, entry)[0] and 0 <= at < count * 4:
                    found.append((at, k, state[entry + 3]))
            return sorted(found)
        mine = places(a)
        if mine != places(b):
            lines.append("  the objects themselves are not the same ones, or do not lie at the same places")
        for i, (at, k, kind) in enumerate(mine):
            end = min(mine[i + 1][0] if i + 1 < len(mine) else at + 0x1000, at + 0x4000, count * 4)
            for w in range(at // 4, end // 4):
                owner.setdefault(w, ("an object of type %d" % kind, k, w * 4 - at))
    groups = collections.OrderedDict()
    for w in range(count):
        if one[w] != two[w] and one[w] == three[w]:
            name, record, at = owner.get(w, ("in no table", 0, w * 4))
            groups.setdefault((name, at), []).append((w, record))
    lines.insert(0, "fields: %d of the state's %d words differ, at %d kinds of place%s" % (
        sum(len(g) for g in groups.values()), count, len(groups), "; %d more differ between runs of one build" %
        sum(1 for w in range(count) if one[w] != three[w]) if again else ""))
    for (name, at), found in list(groups.items())[:most]:
        w, record = found[0]
        lines.append("  %s +0x%x, %d times, first in record %d: %08x and %08x (as floats %.7g and %.7g)" % (
            (name, at, len(found), record, one[w], two[w]) +
            tuple(struct.unpack("<f", struct.pack("<I", v))[0] for v in (one[w], two[w]))))
    return lines


# ------------------------------------------------------------------- the runs

def run_command(args, name, other, rest):
    """One run, of the usual build or of the other one: (port/play/run.py's command, its environment)."""
    game_opt, flags = (args.game_opt, args.flag) if other else ("0", [])
    tag = args.tag + ("-" + args.game_opt if other else "") + ("-flags" if flags else "")
    cmd = [sys.executable, str(checks.PLAY)] + PLAY
    # (a script's presses come at their seconds: on a cache that an earlier play has used the menus open on other entries)
    cache = "%s-%s" % (args.tag, name) if args.play else args.tag
    cmd += ["--seconds", str(SECONDS), "--tag", tag, "--name", "%s-%s" % (args.tag, name), "--jobs", str(args.jobs),
            "--cache", cache, "--link-arg=--source", "--link-arg=" + START]
    if game_opt != "0":
        cmd += ["--link-arg=--game-opt", "--link-arg=" + game_opt]
    cmd += ["--link-arg=--flag=" + flag for flag in flags]
    cmd += ["--data", args.data] if args.data else []
    cmd += ["--xbe", args.xbe] if args.xbe else []
    # (a frame a second is drawn: the states are what is looked at)
    states = checks.OUT / args.tag / (name + ".tsv")
    cmd += ["--env", "HALO2_PORT_CHECKS_STATES=%s" % states, "--env", "HALO2_PORT_DRAW_FRAMES=1s"]
    cmd += ["--env", "HALO2_PORT_CHECKS_STATES_PLAY=%d" % args.play] if args.play else []
    env = dict(os.environ)
    env[checks.OVERRIDE_SETTING] = "# " + " ".join(
        ["+-Wl,--wrap=" + checks.link_name(n) for n in NAMES] + ["+-Wno-unused-command-line-argument"])
    return cmd + list(rest), env


def play(args, name, other, rest, whole):
    cmd, env = run_command(args, name, other, rest)
    cmd += ["--env", "HALO2_PORT_CHECKS_STATES_DUMP=%d" % whole]
    out = checks.OUT / args.tag
    path = out / (name + ".tsv")
    if path.exists():
        path.unlink()
    print("states: the run %s, on the %s build" % (name, "other" if other else "usual"), flush=True)
    with open(out / (name + ".log"), "w") as log:
        subprocess.run(cmd, cwd=checks.ROOT, env=env, stdout=log, stderr=subprocess.STDOUT)
    if not path.exists():
        raise ValueError("the run %s wrote no states: %s says why" % (name, out / (name + ".log")))
    return read_states(path)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 epilog="What follows -- goes to port/play/run.py.")
    ap.add_argument("--compare", nargs="+", metavar="FILE", help="compare the lines of two runs that are there (a "
                    "third: the first build's second run) and play nothing")
    ap.add_argument("--fields", nargs="+", metavar="FILE", help="name the fields two whole states differ in (a third: "
                    "the first build's second run's, whose differences are left out)")
    ap.add_argument("--whole", type=int, default=WHOLE, metavar="TICK", help="the first column's value at which every "
                    "run writes its whole state (%d, near the opening's end)" % WHOLE)
    ap.add_argument("--play", type=int, default=0, choices=range(5), metavar="PADS", help="how many gamepads play in the "
                    "level, 0 to 4, with the same buttons on the same ticks in every run (0: nothing is pressed)")
    ap.add_argument("--game-opt", choices=["0", "1", "2", "3", "s"], default="2",
                    help="the other build's level (2; 0: as the usual build's)")
    ap.add_argument("--flag", action="append", default=[], help="an option of the compiler's for the other build's "
                    "game files (repeatable)")
    ap.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D"), help="the player's game data")
    ap.add_argument("--xbe", default=os.environ.get("HALO2_PORT_XBE"), help="the player's own executable")
    ap.add_argument("--tag", default="states", help="the usual build's folder under build/port (states; the other "
                    "one's has -LEVEL behind it, and -flags), and the runs' under build/checks")
    ap.add_argument("--jobs", type=int, default=6, help="files compiled at once (6)")
    argv = list(sys.argv[1:] if argv is None else argv)
    rest = []
    if "--" in argv:
        rest = argv[argv.index("--") + 1:]
        argv = argv[:argv.index("--")]
    args = ap.parse_args(argv)
    if args.fields:
        if len(args.fields) not in (2, 3):
            ap.error("--fields takes two files, or three")
        print("\n".join(fields(*(Path(p).read_bytes() for p in args.fields))))
        return 0
    if args.compare:
        if len(args.compare) not in (2, 3):
            ap.error("--compare takes two files, or three")
        lines, own = compare(*(read_states(p) for p in args.compare))
        print("\n".join(lines))
        return 1 if own else 0
    out = checks.OUT / args.tag
    out.mkdir(parents=True, exist_ok=True)
    if args.game_opt == "0" and not args.flag:
        ap.error("--game-opt 0 without a --flag is the usual build")
    lines, own, at = [], {}, args.whole
    try:
        while True:
            runs = {name: play(args, name, other, rest, at) for name, other in RUNS}
            now, parts = compare(runs["first"], runs["other"], runs["again"])
            own.update(parts)
            lines += now
            wholes = [out / (name + ".tsv.state") for name in ("first", "other", "again")]
            if all(p.exists() for p in wholes):
                named = fields(*(p.read_bytes() for p in wholes))
                lines += ["the whole state after tick %d:" % at] + named
                if not named[0].startswith("fields: 0 "):
                    own.setdefault("the whole state", at)
            else:
                lines.append("no whole state: a run did not reach tick %d" % at)
            if not parts or min(parts.values()) >= at:
                break
            at = min(parts.values())
    finally:
        for name, _ in RUNS:
            if (out / (name + ".tsv.state")).exists():
                (out / (name + ".tsv.state")).unlink()
    (out / "summary.txt").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))
    return 1 if own else 0


if __name__ == "__main__":
    sys.exit(main())
