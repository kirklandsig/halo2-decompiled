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
usual build, whose game files are not optimized, and once on the other level
(--game-opt, 2 unless said otherwise). Each run writes a line for every tick
(host/states.cpp): the random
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
console's roundings (states_windows.py makes and plays it).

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
to the level of one map alone, and the levels before it 30 ticks each. With
--tour TICKS beside it the first player is put into one of the level's trigger
volumes after another, so that its scripts run without a way to them.

With --split-screen four gamepads play games of several players on one screen
in the campaign's place, one of each of the seven types, each on another map
and over after --levels TICKS.

With --checked nothing is compared: the same is played once, on a build with
both checkers of run.py, and their reports are sorted as run.py does. With
--windows that is the Windows program, with the undefined-behaviour checker
in its smallest form (undefined.c). --threads does it with the race detector,
on either system's program. As with run.py the exit status is not 0 when
something was not looked at: no program wrote that it has the detector in it,
the detector had no room for something, or the game ended before its seconds
were over and not after the last of --levels.

Each run also writes its whole state once, after the tick --whole names, and
the words in which the two builds' states differ, and the two runs of one
build do not, are named by their table, their record and their place in it.
Where a table parts at an earlier tick, the three runs are played again and
their states taken there, until no table parts before that tick. The copies
of the state are deleted: they hold
what the game made of the player's data.

What it leaves, in build/checks/TAG/ (states): first.tsv, again.tsv and
other.tsv, and summary.txt; and in TAG-checked/, or TAG-threads/ with
--threads, the reports, findings.tsv and summary.txt. For the Windows program
that folder's name ends in -windows.

Start reading at compared(), which makes the three runs and compares them, or
at checked(), which makes the one run of --checked. play() makes a single run
of the comparison.
"""

import argparse
import os
import re
import subprocess
import sys
import time
from pathlib import Path

CHECKS = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
if str(CHECKS) not in sys.path:
    sys.path.append(str(CHECKS))
import run as checks  # noqa: E402
import states_compare  # noqa: E402
import states_windows  # noqa: E402

# the game's functions that host/states.cpp stands in front of, by their names in it
NAMES = tuple(dict.fromkeys(re.findall(r'(?:"__wrap_|STATES_OWN_SEED\([^"]*")([^"]*@[^"]*)"',
                                       (CHECKS / "host" / "states.cpp").read_text())))
SOURCE = "port/checks/host/states.cpp"
START = states_windows.START + "=" + SOURCE
# the opening alone: nothing pressed in it, and the next level left as it begins
PLAY = ["--script", "campaign", "--drive", "--drive-opt", "skip=0", "--drive-opt", "level2=0", "--no-trace",
        "--graphics", "software", "--difficulty", "normal"]
# with several gamepads that play: only the menus are pressed, by a script made of this file's parts
MENUS = CHECKS / "host" / "menus.txt"
# --difficulty: the campaign's difficulties, as their screen lists them; the lobby has the second unless one is chosen
DIFFICULTIES = ("easy", "normal", "heroic", "legendary")
# --split-screen: for each of the seven types of game the row of the map it is played on, across the list
MAPS = (1, 2, 4, 6, 8, 10, 11)
SECONDS = 300       # how long a run may last, unless --seconds after the -- says otherwise
WHOLE = 5700        # the tick after which a run writes its whole state, unless --whole says otherwise
RUNS = (("first", False), ("again", False), ("other", True))    # each run's name, and whether it is on the other build
PLAYERS_GAME_OPT = "2"              # the level of a player's program (port/link/player_folder.py)
PLAIN_FLOATS = "-DPORT_PLAIN_FLOATS"    # port/compat/float_unit.py leaves a file with this word to clang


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
    return script + "".join(parts["game"].replace("MAP", str(row)).replace("TYPE", str(kind))
                            for kind, row in enumerate(MAPS, 1))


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
    named = {"PLAY": args.play, "LEVEL": args.levels, "MAP": args.map, "TOUR": args.tour,
             "GAMES": len(MAPS) if args.split_screen else 0}
    told = {"HALO2_PORT_CHECKS_STATES_" + name: str(value) for name, value in named.items() if value}
    if args.play > 2 and not args.split_screen:
        told["HALO2_PORT_CAMPAIGN_PLAYERS"] = str(args.play)
    return told


def states_file(args, name):
    """The file that the run of this name writes its lines to."""
    return checks.OUT / args.tag / (name + ".tsv")


def play_words(args, name, rest):
    """What port/play/run.py is told of one play, whichever build it is played on."""
    words = ["--script", menus(args), "--no-trace", "--graphics", "software"] if args.play else list(PLAY)
    # (a script's presses come at their seconds: on a cache that an earlier play has used the menus open on other entries)
    cache = "%s-%s" % (args.tag, name) if args.play else args.tag
    words += ["--seconds", str(SECONDS), "--cache", cache, "--link-arg=--source", "--link-arg=" + START]
    words += ["--data", args.data] if args.data else []
    words += ["--xbe", args.xbe] if args.xbe else []
    # (Few frames are drawn: the states are what is looked at. Under both checkers a busy PC may need longer than a second for
    # one, and with one due each second every tick would be drawn)
    words += ["--env", "HALO2_PORT_CHECKS_STATES=%s" % states_file(args, name)]
    words += ["--env", "HALO2_PORT_DRAW_FRAMES=%s" % ("10s" if args.checked else "1s")]
    words += [word for setting in play_settings(args).items() for word in ("--env", "%s=%s" % setting)]
    return words + list(rest)


def environment(override="# +-Wno-unused-command-line-argument"):
    """The environment of a build whose linker puts the functions of host/states.cpp in front of the game's. override: the
    other words for the compiler's driver, in the form that run.py's settings() gives them."""
    wraps = ["+-Wl,--wrap=" + checks.link_name(n) for n in NAMES]
    return dict(os.environ, **{checks.OVERRIDE_SETTING: " ".join([override] + wraps)})


def run_command(args, name, other, rest):
    """One run, of the usual build or of the other one: (port/play/run.py's command, its environment)."""
    game_opt, flags = (args.game_opt, list(args.flag)) if other else (PLAYERS_GAME_OPT if args.rounded else "0", [])
    tag = args.tag + ("-" + game_opt if other or args.rounded else "") + ("-flags" if flags else "") + (
        "-rounded" if args.rounded else "")
    if game_opt != "0" and not args.rounded:
        flags.append(PLAIN_FLOATS)
    cmd = [sys.executable, str(checks.PLAY), "--tag", tag, "--name", "%s-%s" % (args.tag, name), "--jobs", str(args.jobs)]
    if game_opt != "0":
        cmd += ["--link-arg=--game-opt", "--link-arg=" + game_opt]
    cmd += ["--link-arg=--flag=" + flag for flag in flags]
    return cmd + play_words(args, name, rest), environment()


def checked_folder(args):
    """Where --checked leaves its reports; the build's folder under build/port has the same name."""
    return checks.OUT / (args.tag + ("-threads" if args.threads else "-checked") + ("-windows" if args.windows else ""))


def windows_image(args, tag):
    """The player's Windows program with host/states.cpp in it."""
    return states_windows.program(tag, SOURCE, NAMES, ["--jobs", args.jobs, "--game-opt", PLAYERS_GAME_OPT])


def checked_windows_image(args):
    """A Windows program with host/states.cpp and a checker in it: the undefined-behavior checker in its smallest form, or
    the race detector with --threads."""
    options, env = checks.windows_link(args.threads)
    # (the source has one function in two files, once marked inline; with nothing put into its callers both are there)
    return states_windows.program(checked_folder(args).name, SOURCE, NAMES, ["--jobs", args.jobs] + options, env,
                                  ["/FORCE:MULTIPLE"])


def windows_asked(args, rest):
    """The words after the -- for a Windows program, which can only be another script and its seconds."""
    asked = argparse.ArgumentParser(prog="states.py --windows: what follows --")
    asked.add_argument("--script", default=menus(args))
    asked.add_argument("--seconds", type=int, default=SECONDS)
    return asked.parse_args(rest)


def windows_settings(args, name, rest, drives, whole=None):
    """What the Windows program is told of one play: the same as port/play/run.py of a Linux one. whole: the tick its whole
    state is written at."""
    asked = windows_asked(args, rest)
    script = asked.script if os.path.isfile(asked.script) else checks.PLAY.parent / "scripts" / (asked.script + ".txt")
    told = states_windows.settings(script, asked.seconds, drives, args.data, args.xbe)
    told.update(play_settings(args), HALO2_PORT_DRAW_FRAMES="1s")
    told["HALO2_PORT_CHECKS_STATES"] = states_windows.wine_path(states_file(args, name))
    if whole is not None:
        told["HALO2_PORT_CHECKS_STATES_DUMP"] = str(whole)
    if args.threads:
        told[checks.RACES_SETTING] = states_windows.wine_path(checked_folder(args) / "log")
    elif args.checked:
        told["HALO2_PORT_CHECKS_REPORTS"] = states_windows.wine_path(checked_folder(args) / "log.windows")
        told["WINEDEBUG"] = "warn+heap"     # marked bytes after each block, which undefined.c has looked at
    return told


def windows_play(args, name, rest, image, log, whole=None):
    drives = checks.OUT / args.tag / (name + "-drives")
    return states_windows.play(image, drives, windows_settings(args, name, rest, drives, whole), log)


def checked_command(args, rest):
    """The one run of --checked on Linux, on a build with both checkers or with the race detector: (the command, its
    environment)."""
    found = checks.settings(threads=True) if args.threads else checks.settings(address=True, undefined=checks.UNDEFINED_DEFAULT)
    folder = checked_folder(args)
    build = argparse.Namespace(tag=folder.name, name=folder.name, jobs=args.jobs)
    cmd = checks.play_command(build, found, folder, play_words(args, "checked", rest))
    return cmd, environment(found["override"])


def checked(args, rest):
    """Plays once under the checkers and has their reports sorted. Returns the play's own status when that is not 0, else 1
    when a finding is new or something was not looked at, and 0 otherwise."""
    folder, program_map = checked_folder(args), None
    folder.mkdir(parents=True, exist_ok=True)
    checks.clear_reports(folder)
    if args.windows:
        image = checked_windows_image(args)
        program_map = None if args.threads else image.with_suffix(".map")    # (races.c's log names its program)
        with open(folder / "run.log", "w") as log:
            began = time.monotonic()
            status = windows_play(args, "checked-windows", rest, image, log)
        came, ended = states_windows.how_it_ended(status, time.monotonic() - began, windows_asked(args, rest).seconds,
                                                  bool(args.levels))
    else:
        cmd, env = checked_command(args, rest)
        status, came, ended = checks.play(cmd, env, bool(args.levels))
    logs = sorted(folder.glob("log.*"))
    new = checks.reports.report(folder, logs, program_map=program_map)
    # (races.c begins a log in each program that it is in; the other checkers write one only where they find something)
    if args.threads and not logs:
        print(checks.NOT_LOOKED_AT)
        return status or 1
    not_clean = checks.say_not_clean(logs, came, ended)
    return status or (1 if new or not_clean else 0)


def play(args, name, other, rest, whole):
    """One run of the comparison, on the usual build or on the other one: its lines."""
    out, windows = checks.OUT / args.tag, other and args.windows
    path = states_file(args, name)
    path.unlink(missing_ok=True)
    image = windows_image(args, args.tag + "-windows") if windows else None
    print("states: the run %s, on the %s" % (name, "usual build" if not other else "Windows program" if windows else
                                             "other build"), flush=True)
    with open(out / (name + ".log"), "w") as log:
        if windows:
            windows_play(args, name, rest, image, log, whole)
        else:
            cmd, env = run_command(args, name, other, rest)
            cmd += ["--env", "HALO2_PORT_CHECKS_STATES_DUMP=%d" % whole]
            subprocess.run(cmd, cwd=checks.ROOT, env=env, stdout=log, stderr=subprocess.STDOUT)
    if not path.exists():
        raise ValueError("the run %s wrote no states: %s says why" % (name, out / (name + ".log")))
    return states_compare.read_states(path)


def compared(args, rest):
    """Plays the two builds and compares them; the status is 1 when a table differs between the builds alone. Where one
    parts before the tick at which the whole states are written, all are played again with the states of that tick,
    until none parts before it."""
    out, at = checks.OUT / args.tag, args.whole
    wholes = [out / (name + ".tsv.state") for name in ("first", "other", "again")]
    lines, own = [], {}
    try:
        while True:
            runs = {name: play(args, name, other, rest, at) for name, other in RUNS}
            now, parts = states_compare.compare(runs["first"], runs["other"], runs["again"])
            own.update(parts)
            lines += now
            if all(p.exists() for p in wholes):
                # (for a person to read: a state holds addresses of code too, which are others in any two builds)
                lines += ["the whole state after tick %d:" % at] + states_compare.fields(*(p.read_bytes() for p in wholes))
            else:
                lines.append("no whole state: a run did not reach tick %d" % at)
            if not parts or min(parts.values()) >= at:
                break
            at = min(parts.values())
    finally:
        for path in wholes:
            path.unlink(missing_ok=True)
    (out / "summary.txt").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))
    return 1 if own else 0


# ------------------------------------------------------------ the command line

def command_line():
    """The options and what each says of itself."""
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
    ap.add_argument("--tour", type=int, default=0, metavar="TICKS", help="with --levels: every so many ticks the first "
                    "player is put into the level's next trigger volume (the game's log names each; 0: nobody is put anywhere)")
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
    ap.add_argument("--threads", action="store_true", help="as --checked, on a build with the race detector in the place of "
                    "those two (run.py --threads)")
    ap.add_argument("--flag", action="append", default=[], help="an option of the compiler's for the other build's "
                    "game files (repeatable)")
    ap.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D"), help="the player's game data")
    ap.add_argument("--xbe", default=os.environ.get("HALO2_PORT_XBE"), help="the player's own executable")
    ap.add_argument("--tag", default="states", help="folder name under build/port and build/checks (default states). "
                    "The other build adds -LEVEL and, with --flag, -flags. With --rounded both builds add "
                    "their level and end in -rounded")
    ap.add_argument("--jobs", type=int, default=6, help="files compiled at once (6)")
    return ap


def settled(ap, args):
    """The options with what follows from them; ends the program with a word on two that do not go together."""
    args.checked = args.checked or args.threads
    if args.windows and (args.game_opt or args.flag):
        ap.error("--windows: both programs are the player's, at one level and with no --flag")
    if args.checked and (args.rounded or args.game_opt or args.flag):
        ap.error("--checked: one build is played, and it is run.py's")
    if args.map and not args.levels:
        ap.error("--map: --levels says how many ticks that level gets")
    if args.tour and not args.levels:
        ap.error("--tour: --levels says how many ticks a level gets for it")
    if args.split_screen and (args.map or args.tour or not args.levels):
        ap.error("--split-screen: --levels says how many ticks a game gets, and --map and --tour are for the campaign")
    if args.difficulty and (args.split_screen or args.play < 2):
        ap.error("--difficulty: for the campaign with --play 2 to 4")
    for option, files in (("--compare", args.compare), ("--fields", args.fields)):
        if files and len(files) not in (2, 3):
            ap.error("%s takes two files, or three" % option)
    args.rounded = args.rounded or args.windows
    args.play = args.play or (4 if args.split_screen else 0)
    args.game_opt = args.game_opt or (PLAYERS_GAME_OPT if args.windows else "1" if args.rounded else "2")
    if args.game_opt == (PLAYERS_GAME_OPT if args.rounded else "0") and not args.flag and not args.windows and not args.checked:
        ap.error("--game-opt %s without a --flag is the usual build" % args.game_opt)
    if args.rounded and args.game_opt == "0":
        ap.error("--rounded: a build without optimisation has no roundings of the console's")
    return args


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    end = argv.index("--") if "--" in argv else len(argv)
    ap, rest = command_line(), argv[end + 1:]
    args = settled(ap, ap.parse_args(argv[:end]))
    if args.fields:
        print("\n".join(states_compare.fields(*(Path(p).read_bytes() for p in args.fields))))
        return 0
    if args.compare:
        lines, own = states_compare.compare(*(states_compare.read_states(p) for p in args.compare))
        print("\n".join(lines))
        return 1 if own else 0
    (checks.OUT / args.tag).mkdir(parents=True, exist_ok=True)
    try:
        return (checked if args.checked else compared)(args, rest)
    except ValueError as error:
        ap.error(str(error))


if __name__ == "__main__":
    sys.exit(main())
