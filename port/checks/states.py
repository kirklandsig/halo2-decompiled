#!/usr/bin/env python3
"""port/checks/states.py: the same play on two builds of the game, one at
each of two optimisation levels, and where the states they reach part.

    python3 port/checks/states.py --data DIR [--xbe FILE]      # builds, plays, compares
    python3 port/checks/states.py --windows --play 2 --levels 3000 --data DIR --xbe FILE -- --seconds 1500
    python3 port/checks/states.py --checked --split-screen --levels 900 --data DIR --xbe FILE -- --seconds 1500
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

The step that rounds an optimised file's floats where the console does
(port/compat/float_unit.py) works on what the optimiser leaves, so two
levels round in different places, and that would hide the rest: the other
build goes without it. --rounded asks about that step itself: both builds
are optimised and have it, the usual one at the player's level (2) and the
other at 1 or the level given.

With --windows the other build is the player's Windows program under Wine,
and the usual one the player's Linux program: both at level 2 with the
console's roundings. The Windows linker cannot put a function in front of a
C++ one, so there the game's own functions get another name in their
objects, and those of host/states.cpp take theirs (windows_image).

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
frame earlier or later in every run, so a script is for the menus only: one of
the campaign for as many players (host/menus.txt), each press made as its
screen comes. Three and four play it by the port's experimental setting.
--difficulty chooses another difficulty than normal for two and more.

With --levels TICKS each level of the campaign is won after so many ticks, by
the game's own function, and the next one begins, so one run goes through them
all; after the last the program ends. It needs more time than a run has
otherwise: -- --seconds 1500 for 3,000 ticks a level. --map NUMBER gives them
to the level of one map alone, and the levels before it 30 ticks each.

With --split-screen four gamepads play games of several players on one screen
in the campaign's place, one of each of the seven types, each on another map
and over after --levels TICKS.

With --checked nothing is compared: the same is played once, on a build with
both checkers of run.py, and their reports are sorted as run.py does. With
--windows that is the Windows program, with the undefined-behaviour checker
in its smallest form (undefined.c).

Each run also writes its whole state once, after the tick --whole names, and
the words in which the two builds' states differ, and the two runs of one
build do not, are named by their table, their record and their place in it.
Where a table parts at an earlier tick, the three runs are played once more
and their states taken there. The copies of the state are deleted: they hold
what the game made of the player's data.

What it leaves, in build/checks/TAG/ (states): first.tsv, again.tsv and
other.tsv, and summary.txt; and in TAG-checked/ or TAG-checked-windows/ the
reports, findings.tsv and summary.txt.
"""

import argparse
import collections
import importlib.util
import os
import re
import shlex
import shutil
import struct
import subprocess
import sys
from pathlib import Path

CHECKS = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
_spec = importlib.util.spec_from_file_location("port_checks_run", CHECKS / "run.py")
checks = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(checks)
sys.path.append(str(checks.ROOT / "port"))
from winplay import wine  # noqa: E402

# the game's functions that host/states.cpp stands in front of, by their names in it
NAMES = tuple(dict.fromkeys(re.findall(r'(?:"__wrap_|STATES_OWN_SEED\([^"]*")([^"]*@[^"]*)"',
                                       (CHECKS / "host" / "states.cpp").read_text())))
START = "port/link/start.cpp=port/checks/host/states.cpp"
# the opening alone: nothing pressed in it, and the next level left as it begins
PLAY = ["--script", "campaign", "--drive", "--drive-opt", "skip=0", "--drive-opt", "level2=0", "--no-trace",
        "--graphics", "software", "--difficulty", "normal"]
# with several gamepads that play: only the menus are pressed, by a script made of this file's parts
MENUS = CHECKS / "host" / "menus.txt"
# --difficulty: the campaign's difficulties, as their screen lists them; the lobby has the second unless one is chosen
DIFFICULTIES = ("easy", "normal", "heroic", "legendary")
# --split-screen: for each of the seven types of game the row of the map it is played on, across the list
MAPS = (1, 2, 4, 6, 8, 10, 11)
SECONDS = 300
WHOLE = 5700
RUNS = (("first", False), ("again", False), ("other", True))
PLAYERS = "2"                       # the level of a player's program (port/link/player_folder.py)
PLAIN_FLOATS = "-DPORT_PLAIN_FLOATS"    # port/compat/float_unit.py leaves a file with this word to clang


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


BEGINNING = 100000          # the first column: a level's beginnings, or its returns to a checkpoint, and the tick


def by_level(a, b):
    """For each level that both runs played: (its map's number, the ticks both have, and for the random seed and for the
    objects' places the first of them that differs, counted from the level's start, and how many do, or None)."""
    names, first = a
    second = b[1]
    if not {"map", "seed", "places"} <= set(names):
        return []
    at = {name: names.index(name) for name in ("map", "seed", "places")}
    found = collections.OrderedDict()
    for t in sorted(set(first) & set(second)):
        row = found.setdefault(first[t][at["map"]], [0, None, None])
        for i, name in enumerate(("seed", "places"), 1):
            if first[t][at[name]] != second[t][at[name]]:
                row[i] = (row[i][0], row[i][1] + 1) if row[i] else (row[0] + 1, 1)
        row[0] += 1
    return [(level,) + tuple(row) for level, row in found.items()]


# the tables of what is only seen and heard: every picture and every sound writes them, so no two runs agree in them, and
# a pair that does by chance would lay a difference at the compiler's door
SEEN = {"lights", "decals", "decal_vertex_cache", "cached_object_render_states", "particles", "particle_system",
        "particle_emitter", "particle_location", "effect", "effect_location", "contrail", "contrail_point",
        "cloth", "cluster_light_reference", "light_cluster_reference", "object_looping_sounds", "vocalization_records"}


def compare(a, b, again=None):
    """The two builds' runs, and the first build's second run: (the summary's lines, {column: first tick} of what is
    the compiler's)."""
    ticks, found = part(a, b)
    if not ticks:
        return ["states: the two runs have no tick in common"], {"tick": 0}
    noise = dict(part(a, again)[1] if again else {})
    seen = {name: found.pop(name) for name in SEEN & set(found)}
    seen.update({name: noise.pop(name) for name in SEEN & set(noise)})
    own = collections.OrderedDict((n, t[0]) for n, t in sorted(found.items(), key=lambda x: x[1]) if n not in noise)
    lines = ["states: %d ticks in both builds' runs, %d columns: %d the same all through, %d of what is only seen and heard "
             "differ, %d others differ between runs of one build too, %d differ between the builds alone" % (
                 len(ticks), len(a[0]) - 1, len(a[0]) - 1 - len(set(found) | set(noise) | set(seen)), len(seen), len(noise),
                 len(own))]
    for name in own:
        lines.append("  BUILDS %s: from tick %d, in %d ticks" % ((name,) + found[name]))
    for name, (tick, count) in sorted(noise.items(), key=lambda x: x[1]):
        lines.append("  runs   %s: from tick %d, in %d ticks" % (name, tick, count))
    if seen:
        lines.append("  seen   " + ", ".join(sorted(seen)))
    own_runs = {row[0]: row[2:] for row in by_level(a, again)} if again else {}
    for level, count, seed, places in by_level(a, b):
        words = ["%s from its tick %d, in %d ticks" % ((what,) + where)
                 for what, where in (("the random seed", seed), ("the objects' places", places)) if where]
        lines.append("  level %s: %d ticks in both builds' runs: %s%s" % (
            level, count, "; ".join(words) or "the same random seed and objects' places",
            " (one build's two runs part there too)" if any(own_runs.get(level, ())) else ""))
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

def menus_script(players, split_screen=False, difficulty=None):
    """The presses that take so many players into the campaign, or through one game of each type on one screen."""
    found = re.split(r"^== (.+)\n", MENUS.read_text(), flags=re.M)
    parts = dict(zip(found[1::2], found[2::2]))
    script = parts["start"] + parts["split screen" if split_screen else "campaign"]
    script += "".join(parts["another player"].replace("PAD", str(pad)) for pad in range(2, players + 1)) + parts["lobby"]
    if difficulty:
        script += parts["difficulty"].replace("DIFFICULTY", str(DIFFICULTIES.index(difficulty) + 1))
    if not split_screen:
        return script + parts["level"]
    return script + "".join(parts["game"].replace("MAP", str(row)).replace("TYPE", str(kind)) for kind, row in enumerate(MAPS, 1))


def menus(args):
    """The script of the menus' presses for a play by so many gamepads, written into the runs' folder where there are
    several; what follows -- can name another."""
    if args.play < 2:
        return "campaign"
    path = checks.OUT / args.tag / "menus.txt"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(menus_script(args.play, args.split_screen, args.difficulty))
    return str(path)


def play_settings(args):
    """What the game is told of the play: the settings of host/states.cpp that are set, and how many a campaign takes where
    that is more than the original's two."""
    named = {"PLAY": args.play, "LEVEL": args.levels, "MAP": args.map, "GAMES": len(MAPS) if args.split_screen else 0}
    told = {"HALO2_PORT_CHECKS_STATES_" + name: str(value) for name, value in named.items() if value}
    if args.play > 2 and not args.split_screen:
        told["HALO2_PORT_CAMPAIGN_PLAYERS"] = str(args.play)
    return told


def play_words(args, name, rest):
    """What port/play/run.py is told of one play, whichever build it is played on."""
    words = ["--script", menus(args), "--no-trace", "--graphics", "software"] if args.play else list(PLAY)
    # (a script's presses come at their seconds: on a cache that an earlier play has used the menus open on other entries)
    cache = "%s-%s" % (args.tag, name) if args.play else args.tag
    words += ["--seconds", str(SECONDS), "--cache", cache, "--link-arg=--source", "--link-arg=" + START]
    words += ["--data", args.data] if args.data else []
    words += ["--xbe", args.xbe] if args.xbe else []
    # (a frame a second is drawn: the states are what is looked at)
    states = checks.OUT / args.tag / (name + ".tsv")
    words += ["--env", "HALO2_PORT_CHECKS_STATES=%s" % states, "--env", "HALO2_PORT_DRAW_FRAMES=1s"]
    words += [word for setting in play_settings(args).items() for word in ("--env", "%s=%s" % setting)]
    return words + list(rest)


def environment(override="# +-Wno-unused-command-line-argument"):
    """The environment of a build whose linker puts the functions of host/states.cpp in front of the game's."""
    wraps = ["+-Wl,--wrap=" + checks.link_name(n) for n in NAMES]
    return dict(os.environ, **{checks.OVERRIDE_SETTING: " ".join([override] + wraps)})


def run_command(args, name, other, rest):
    """One run, of the usual build or of the other one: (port/play/run.py's command, its environment)."""
    game_opt, flags = (args.game_opt, list(args.flag)) if other else (PLAYERS if args.rounded else "0", [])
    tag = args.tag + ("-" + game_opt if other or args.rounded else "") + ("-flags" if flags else "") + (
        "-rounded" if args.rounded else "")
    if game_opt != "0" and not args.rounded:
        flags.append(PLAIN_FLOATS)
    cmd = [sys.executable, str(checks.PLAY), "--tag", tag, "--name", "%s-%s" % (args.tag, name), "--jobs", str(args.jobs)]
    if game_opt != "0":
        cmd += ["--link-arg=--game-opt", "--link-arg=" + game_opt]
    cmd += ["--link-arg=--flag=" + flag for flag in flags]
    return cmd + play_words(args, name, rest), environment()


WINDOWS_LIBRARY = "ucrtbase"        # the C library DLL of today's Windows


def llvm(name):
    """One of LLVM's tools, of the same version as clang where there are several."""
    path = subprocess.run(["clang++", "-print-prog-name=" + name], capture_output=True, text=True).stdout.strip()
    found = shutil.which(path) or shutil.which(name)
    if not found:
        raise ValueError("--windows needs %s" % name)
    return found


def said(cmd, **options):
    done = subprocess.run([str(w) for w in cmd], capture_output=True, text=True, cwd=checks.ROOT, **options)
    if done.returncode:
        raise ValueError("%s ends with %d: %s" % (Path(str(cmd[0])).name, done.returncode, (done.stdout + done.stderr)[-800:]))
    return done.stdout


def in_front(objects, before, folder, names=NAMES):
    """What --wrap does for a Linux link: every call of a game's function in names from another object reaches the one
    that the object before has as __wrap_NAME, which knows the game's as __real_NAME. {object: its changed copy in folder}"""
    where = collections.defaultdict(list)
    for i in range(0, len(objects), 300):
        for line in said([llvm("llvm-nm"), "-A", "--defined-only"] + objects[i:i + 300]).splitlines():
            m = re.match(r"(.*?): ?\S+ [Tt] (\S+)$", line)
            if m and m.group(2) in names:
                where[m.group(1)].append(m.group(2))
    lacking = set(names) - {n for found in where.values() for n in found}
    if lacking:
        raise ValueError("no object of the Windows program has " + ", ".join(sorted(lacking)))
    swap = {}
    for obj, found in where.items():
        swap[obj] = str(folder / Path(obj).name)
        said([llvm("llvm-objcopy")] + [w for n in found for w in ("--redefine-sym", "%s=__real_%s" % (n, n))] + [obj, swap[obj]])
    said([llvm("llvm-objcopy")] + [w for n in names for w in ("--redefine-sym", "__wrap_%s=%s" % (n, n))] + [before])
    return swap


def windows_image(args, tag, options=("--game-opt", PLAYERS), env=None, link_words=()):
    """The Windows program with host/states.cpp in it, the player's or the one these options and this environment make:
    linked once more from the objects of port/link.py's link and by the commands in its log, with these words for the
    linker besides. The program's path; its map lies beside it."""
    folder = checks.ROOT / "build" / "port" / tag / "windows"
    said([sys.executable, checks.ROOT / "port" / "link.py", "--compiler", "clang", "--tag", tag, "--jobs", args.jobs, "--reuse",
          "--port-opt", "3", *options, "--windows", "--windows-library", WINDOWS_LIBRARY], env=env)
    out = folder / "states"
    out.mkdir(exist_ok=True)
    commands = [line[2:] for line in (folder / "link.log").read_text().splitlines() if line.startswith("$ ")]
    start, image = "port/link/start.cpp", folder / ("image-%s.exe" % WINDOWS_LIBRARY)
    compiled = shlex.split([c for c in commands if " -c %s " % start in c][0])
    before, made = str(out / "states.obj"), compiled[compiled.index("-o") + 1]
    compiled[compiled.index(start)], compiled[compiled.index("-o") + 1] = START.partition("=")[2], before
    said(compiled, env=env)
    objects = [line.strip().strip('"') for line in open(image.with_suffix(".rsp")) if line.strip()]
    swap = in_front(objects, before, out)
    swap[made] = before
    (out / "image.rsp").write_text("".join('"%s"\n' % swap.get(o, o) for o in objects))
    changed = {"/MAP:": out / "image.map", "/OUT:": out / "image.exe", "@": out / "image.rsp"}
    linked = shlex.split([c for c in commands if "/OUT:%s" % image in c][0])
    said([next((k + str(v) for k, v in changed.items() if w.startswith(k)), w) for w in linked] + list(link_words))
    return out / "image.exe"


def windows_settings(args, name, script, seconds, folder):
    """The Windows program's settings, a host path spelled for Wine's drive Z:."""
    on = lambda path: "Z:" + str(Path(path).resolve())
    got = {"HALO2_PORT_CHECKS_STATES": on(checks.OUT / args.tag) + "/%s.tsv" % name, "HALO2_PORT_DRAW_FRAMES": "1s",
           "HALO2_PORT_ROOT": on(folder / "root"), "HALO2_PORT_DRIVE_Z": on(folder / "z"), "HALO2_PORT_DRIVE_N": on(folder / "n"),
           "HALO2_PORT_GAMEPAD_SCRIPT": on(script), "HALO2_PORT_GAMEPADS": "0", "HALO2_PORT_WINDOWS_SECONDS": str(seconds),
           "PORT_ONLINE_ADDRESS": "off"}
    got.update({"HALO2_PORT_DRIVE_D": on(args.data)} if args.data else {})
    got.update({"HALO2_PORT_XBE": on(args.xbe)} if args.xbe else {})
    got.update(play_settings(args))
    got.update({"HALO2_PORT_CHECKS_REPORTS": on(checked_folder(args) / "log.windows")} if args.checked else {})
    return got


def windows_run(args, name, rest, whole, image, log):
    """The Windows program under Wine, with no display and in port/winplay's own prefix. (Its harness goes by seconds, and
    these scripts by the screens.) The program ends itself, after the last level or at its time limit: nothing of Wine's is
    ever stopped from here. Its exit status. whole: the tick its whole state is written at, or None."""
    asked = argparse.ArgumentParser(prog="states.py --windows: what follows --")
    asked.add_argument("--script", default=menus(args))
    asked.add_argument("--seconds", type=int, default=SECONDS)
    asked = asked.parse_args(rest)
    script = asked.script if os.path.isfile(asked.script) else checks.PLAY.parent / "scripts" / (asked.script + ".txt")
    prefix = wine.default_prefix()
    problem = wine.prefix_problem(prefix) or wine.ensure_prefix("wine", prefix, str(checks.OUT / args.tag / "prefix.log"))
    if problem:
        raise ValueError("--windows: " + problem)
    folder = checks.OUT / args.tag / (name + "-drives")
    shutil.rmtree(folder, ignore_errors=True)
    for drive in ("root", "z", "n"):
        (folder / drive).mkdir(parents=True)
    env = wine.wine_environment(prefix)
    env.update(windows_settings(args, name, script, asked.seconds, folder))
    if whole is not None:
        env["HALO2_PORT_CHECKS_STATES_DUMP"] = str(whole)
    if args.checked:
        env["WINEDEBUG"] = "warn+heap"      # marked bytes behind each block, which undefined.c has looked at
    if "HALO2_PORT_RASTER_THREADS" in os.environ:
        env["HALO2_PORT_RASTER_THREADS"] = os.environ["HALO2_PORT_RASTER_THREADS"]
    try:
        return subprocess.run(["wine", str(image)], cwd=folder, env=env, stdin=subprocess.DEVNULL, stdout=log,
                              stderr=subprocess.STDOUT, preexec_fn=wine.no_randomisation).returncode
    finally:
        shutil.rmtree(folder, ignore_errors=True)       # copies of the player's maps, and saves


def checked_folder(args):
    """Where --checked leaves its reports; the build's folder under build/port has the same name."""
    return checks.OUT / (args.tag + "-checked" + ("-windows" if args.windows else ""))


def checked_command(args, rest):
    """The one run of --checked on Linux, on a build with both checkers: (the command, its environment)."""
    found = checks.settings(address=True, undefined=checks.UNDEFINED_DEFAULT)
    folder = checked_folder(args)
    build = argparse.Namespace(tag=folder.name, name=folder.name, jobs=args.jobs)
    cmd, _ = checks.play_command(build, found, folder, play_words(args, "checked", rest))
    return cmd, environment(found["override"])


def checked_windows_image(args):
    """The Windows program with the undefined-behaviour checker in its smallest form."""
    words = checks.minimal_words() + ["-Wno-unused-command-line-argument"]
    options = ["--game-opt", checks.CHECKED_GAME_OPT, "--define", checks.MINIMAL_DEFINE]
    options += ["--flag=" + flag for flag in checks.CHECKED_GAME_FLAGS + ["-fno-wrapv"]]
    env = dict(os.environ, **{checks.OVERRIDE_SETTING: "# " + " ".join("+" + w for w in words)})
    # (the source has one function in two files, once marked inline; with nothing put into its callers both are there)
    return windows_image(args, checked_folder(args).name, options, env, ["/FORCE:MULTIPLE"])


def checked(args, rest):
    """Plays once under the checkers; the status is run.py's: 1 when a finding is new."""
    folder, program_map = checked_folder(args), None
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.glob("log.*"):
        old.unlink()
    if args.windows:
        image = checked_windows_image(args)
        program_map = image.with_suffix(".map")
        with open(folder / "run.log", "w") as log:
            status = windows_run(args, "checked-windows", rest, None, image, log)
    else:
        cmd, env = checked_command(args, rest)
        status = subprocess.run(cmd, cwd=checks.ROOT, env=env).returncode
    new = checks.report(folder, sorted(folder.glob("log.*")), program_map=program_map)
    return status or min(1, new)


def play(args, name, other, rest, whole):
    windows = other and args.windows
    image = windows_image(args, args.tag + "-windows") if windows else None
    cmd, env = run_command(args, name, other, rest)
    cmd += ["--env", "HALO2_PORT_CHECKS_STATES_DUMP=%d" % whole]
    out = checks.OUT / args.tag
    path = out / (name + ".tsv")
    if path.exists():
        path.unlink()
    print("states: the run %s, on the %s" % (name, "usual build" if not other else "Windows program" if windows else
                                             "other build"), flush=True)
    with open(out / (name + ".log"), "w") as log:
        if windows:
            windows_run(args, name, rest, whole, image, log)
        else:
            subprocess.run(cmd, cwd=checks.ROOT, env=env, stdout=log, stderr=subprocess.STDOUT)
    if not path.exists():
        raise ValueError("the run %s wrote no states: %s says why" % (name, out / (name + ".log")))
    return read_states(path)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], epilog="What follows -- goes to port/play/run.py; "
                                 "with --windows it is --script and --seconds alone, for both programs.")
    ap.add_argument("--compare", nargs="+", metavar="FILE", help="compare the lines of two runs that are there (a "
                    "third: the first build's second run) and play nothing")
    ap.add_argument("--fields", nargs="+", metavar="FILE", help="name the fields two whole states differ in (a third: "
                    "the first build's second run's, whose differences are left out)")
    ap.add_argument("--whole", type=int, default=WHOLE, metavar="TICK", help="the first column's value at which every "
                    "run writes its whole state (%d, near the opening's end)" % WHOLE)
    ap.add_argument("--play", type=int, default=0, choices=range(5), metavar="PADS", help="how many gamepads play in the "
                    "level, 0 to 4, with the same buttons on the same ticks in every run (0: nothing is pressed)")
    ap.add_argument("--levels", type=int, default=0, metavar="TICKS", help="each level of the campaign is won after so "
                    "many ticks, by the game's own function, and the next begins (0: only as the play wins it)")
    ap.add_argument("--map", type=int, default=0, metavar="NUMBER", help="with --levels: only the level of this map (its "
                    "number in the summary's lines) has them, those before it are won after 30 ticks")
    ap.add_argument("--difficulty", choices=DIFFICULTIES, help="with --play 2 to 4: the campaign's difficulty (normal)")
    ap.add_argument("--split-screen", action="store_true", help="games of four players on one screen in the campaign's "
                    "place: one of each of the seven types, each on another map and ended after --levels TICKS")
    ap.add_argument("--game-opt", choices=["0", "1", "2", "3", "s"], default=None,
                    help="the other build's level (2, with --rounded 1; 0: as the usual build's)")
    ap.add_argument("--rounded", action="store_true", help="both builds optimised and with the console's roundings "
                    "(port/compat/float_unit.py), the usual one at the player's level")
    ap.add_argument("--windows", action="store_true", help="the other build is the player's Windows program, played under "
                    "Wine, and the usual one the player's Linux program (as with --rounded, both at level 2)")
    ap.add_argument("--checked", action="store_true", help="compare nothing: the play once, on a build with the address and "
                    "the undefined-behaviour checker, whose reports are sorted as run.py sorts them; with --windows on the "
                    "Windows program with the second checker alone, in a smaller form")
    ap.add_argument("--flag", action="append", default=[], help="an option of the compiler's for the other build's "
                    "game files (repeatable)")
    ap.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D"), help="the player's game data")
    ap.add_argument("--xbe", default=os.environ.get("HALO2_PORT_XBE"), help="the player's own executable")
    ap.add_argument("--tag", default="states", help="the usual build's folder under build/port (states; the other "
                    "one's has -LEVEL behind it, and -flags, and with --rounded both have), and the runs' under build/checks")
    ap.add_argument("--jobs", type=int, default=6, help="files compiled at once (6)")
    argv = list(sys.argv[1:] if argv is None else argv)
    rest = []
    if "--" in argv:
        rest = argv[argv.index("--") + 1:]
        argv = argv[:argv.index("--")]
    args = ap.parse_args(argv)
    if args.windows and (args.game_opt or args.flag):
        ap.error("--windows: both programs are the player's, at one level and with no --flag")
    if args.checked and (args.rounded or args.game_opt or args.flag):
        ap.error("--checked: one build is played, and it is run.py's")
    args.rounded = args.rounded or args.windows
    if args.map and not args.levels:
        ap.error("--map: --levels says how many ticks that level gets")
    if args.split_screen and (args.map or not args.levels):
        ap.error("--split-screen: --levels says how many ticks a game gets, and --map is for the campaign")
    if args.difficulty and (args.split_screen or args.play < 2):
        ap.error("--difficulty: for the campaign with --play 2 to 4")
    args.play = args.play or (4 if args.split_screen else 0)
    args.game_opt = args.game_opt or (PLAYERS if args.windows else "1" if args.rounded else "2")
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
    if args.checked:
        try:
            return checked(args, rest)
        except ValueError as error:
            ap.error(str(error))
    if args.game_opt == (PLAYERS if args.rounded else "0") and not args.flag and not args.windows:
        ap.error("--game-opt %s without a --flag is the usual build" % args.game_opt)
    if args.rounded and args.game_opt == "0":
        ap.error("--rounded: a build without optimisation has no roundings of the console's")
    lines, own, at = [], {}, args.whole
    try:
        while True:
            runs = {name: play(args, name, other, rest, at) for name, other in RUNS}
            now, parts = compare(runs["first"], runs["other"], runs["again"])
            own.update(parts)
            lines += now
            wholes = [out / (name + ".tsv.state") for name in ("first", "other", "again")]
            if all(p.exists() for p in wholes):
                # (for a person to read: a state holds addresses of code too, which are others in any two builds)
                lines += ["the whole state after tick %d:" % at] + fields(*(p.read_bytes() for p in wholes))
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
