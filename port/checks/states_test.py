"""port/checks/states_test.py: tests states.py: its comparison of two runs' lines and of two whole states, on made-up ones;
what it gives the two builds and each play; what it does to the objects of a Windows program; and the gamepads that play and
the second random seed, both by the tick (states_play_test.cpp).

Each test_ function has a subject of its own, and test.py calls them. Start at test_compared for the comparison, at
test_builds and test_play_told for the commands, at test_windows for the Windows program, and at test_ended_early for the exit
status of a checked play."""

import argparse
import re
import shutil
import struct
import sys
from pathlib import Path

from testing import A_LOG, CHECKS, OUT, ROOT, check, game_command, lines_without_room, load, must, play_nothing, run

# states.py with a stand-in for the play: the shell runs the words after the -- in its place
STATES_ON_PLAY = """import sys
sys.path.insert(0, %r)
import states
states.checked_command = lambda args, rest: (["sh", "-c"] + rest, None)
states.checks.play = lambda cmd, env, ends_itself: (states.subprocess.run(cmd).returncode, "", None)
sys.exit(states.main(sys.argv[1:]))
"""

WINDOWS_GAME = """
extern "C" int printed(int);
int __fastcall asked(int x);                    // a function of the game's that the state writer goes in front of
__declspec(noinline) int __fastcall asked(int x) { return x + 1; }
int __fastcall beside(int x) { return asked(x) * 2; }
"""
WINDOWS_CALLER = """
int __fastcall asked(int x);
int __fastcall caller(int x) { return asked(x) * 3; }
"""
WINDOWS_BEFORE = """
int __fastcall real_asked(int x) __asm__("__real_?asked@@YIHH@Z");
int __fastcall our_asked(int x) __asm__("__wrap_?asked@@YIHH@Z");
int __fastcall our_asked(int x) { return real_asked(x) + 100; }
"""


def states_options(**given):
    """What states.py's command line comes to, with these options given."""
    options = dict(tag="states", jobs=6, data=None, xbe=None, game_opt="2", flag=[], play=0, levels=0, map=0, tour=0,
                   difficulty=None, rounded=False, windows=False, split_screen=False, checked=False, threads=False)
    return argparse.Namespace(**dict(options, **given))


def both_builds(states, **given):
    """The commands that play the usual build and the other one, with these options given."""
    return [states.run_command(states_options(**given), "first", other, [])[0] for other in (False, True)]


def following(command, option):
    """The word after an option of a command."""
    return command[command.index(option) + 1]


def test_windows(states, windows, log):
    """What --windows does to the Windows program's objects, on three small ones; the run it asks for; and the Windows name of
    each function of the host's that states.cpp calls."""
    folder = OUT / "windows"
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir()
    name = "?asked@@YIHH@Z"
    for stem, text in (("game", WINDOWS_GAME), ("caller", WINDOWS_CALLER), ("before", WINDOWS_BEFORE)):
        (folder / (stem + ".cpp")).write_text(text)
        must(["clang++", "--target=i686-pc-windows-msvc", "-O2", "-c", "-o", folder / (stem + ".obj"),
              folder / (stem + ".cpp")], log)
    (folder / "changed").mkdir()
    objects = [str(folder / "game.obj"), str(folder / "caller.obj")]
    swap = windows.in_front(objects, str(folder / "before.obj"), folder / "changed", (name,))

    # (nm's letters: T for a function that the object has, U for one that it takes from another object)
    def names(obj):
        return {l.split()[-1]: l.split()[-2] for l in windows.run_tool([windows.llvm("llvm-nm"), obj]).splitlines() if l.strip()}
    game, before, caller = (names(o) for o in (swap[objects[0]], folder / "before.obj", objects[1]))
    check(list(swap) == objects[:1] and game.get("__real_" + name) == "T" and name not in game and before.get(name) == "T" and
          before.get("__real_" + name) == "U" and caller.get(name) == "U",
          "states: in a Windows program the state writer's function stands in front of the game's, whose own file still calls "
          "its own", "%s %s %s" % (game, before, caller))
    try:
        windows.in_front(objects[1:], str(folder / "before.obj"), folder / "changed", (name,))
        told = "nothing"
    except ValueError as error:
        told = str(error)
    check(name in told, "states: a function that no object of the Windows program has is named, and nothing is linked", told)
    args = states_options(data="DATA", xbe="XBE", play=3, levels=900, map=801, rounded=True, windows=True)
    linux = states.run_command(args, "first", False, ["--seconds", "9"])[0]
    told = states.windows_settings(args, "other", ["--seconds", "9"], folder)
    settings = [{w for w in cmd if w.startswith("HALO2_PORT_") and "STATES=" not in w}
                for cmd in (linux, ["%s=%s" % w for w in told.items()])]
    check("HALO2_PORT_CAMPAIGN_PLAYERS=3" in settings[0] and settings[0] <= settings[1] and
          told["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + following(linux, "--script") and
          told["HALO2_PORT_CHECKS_STATES"].startswith("Z:/") and told["HALO2_PORT_WINDOWS_SECONDS"] == "9" and
          told["HALO2_PORT_DRIVE_Z"] != told["HALO2_PORT_DRIVE_N"],
          "states: the Windows program plays with the settings of the Linux one, and ends itself", "%s %s" % tuple(settings))
    source = (CHECKS / "host" / "states.cpp").read_text()
    pairs = re.findall(r'STATES_HOST\("(\w+)", "([\w@]+)"\)', source)
    # (10: the STATES_HOST declarations that states.cpp has)
    check(len(pairs) == 10 and all(w.startswith("_") for _, w in pairs) and
          len(re.findall(r'__asm__\("(?!__real_|__wrap_)', source)) == 0,
          "states: every function of the host's that states.cpp calls has its Windows name too", str(pairs))


def test_play(log):
    """Builds and runs states_play_test.cpp, and checks its answers: on the gamepads that play by the tick in states.py's
    runs, and on the second random seed."""
    program = OUT / "states_play_test"
    must(["clang", "-O1", "-Wall", "-Werror", "-o", program, CHECKS / "states_play_test.cpp"], log)
    p = run([program], log, timeout=60)
    seed = [l for l in p.stdout.splitlines() if "second seed" in l]
    lines = [l for l in p.stdout.splitlines() if l not in seed]
    check(len(seed) == 1 and seed[0].startswith("right "),
          "states: the seed that pictures draw from too is a tick's own when the tick begins", "; ".join(seed))
    check(len(lines) == 6 and all(l.startswith("right ") for l in lines),
          "states: the gamepads that play hold the same on a tick in every run, press no list open and let go of every button",
          "exit %d, %s" % (p.returncode, "; ".join(l for l in lines if not l.startswith("right "))))


def test_writer(probe, log):
    """Has the compiler check host/states.cpp, the state writer, without making an object. It reads the game's records by the
    names of their fields, which the source may change."""
    p = run(game_command(probe) + ["-fsyntax-only", CHECKS / "host" / "states.cpp"], log, timeout=120)
    check(p.returncode == 0, "states: the state writer knows the game's records by the names the source has", p.stderr[-600:])


def test_compared(compare):
    """Where two runs part, and what is a run's own. Made-up lines: no game."""
    names = "tick\tseed\tplaces\tprops\n"
    files = {"first": "1\ta\tb\tc\n2\ta\tb\tc\n3\ta\tb\tc\n100001\ta\tb\tc\n100002\ta\tb",
             "again": "1\ta\tb\tc\n2\ta\tb\td\n3\ta\tb\td\n100001\ta\tb\tc\n",
             "other": "1\ta\tb\te\n2\ta\tb\tc\n3\ta\tx\tc\n100001\ta\tx\tc\n100002\ta\tb\tc\n"}
    paths = {}
    for name, text in files.items():
        paths[name] = OUT / ("states-%s.tsv" % name)
        paths[name].write_text(names + text)
    runs = {name: compare.read_states(path) for name, path in paths.items()}
    check(sorted(runs["first"][1]) == [1, 2, 3, 100001], "states: a line cut short by the run's end is left out",
          str(sorted(runs["first"][1])))
    lines, own = compare.compare(runs["first"], runs["other"], runs["again"])
    check(dict(own) == {"places": 3} and "4 ticks" in lines[0] and "1 differ between the builds alone" in lines[0],
          "states: a table that differs between the builds is named with its first tick, one that differs between "
          "two runs of one build is not", "\n".join(lines))
    check(compare.compare(runs["first"], runs["other"])[1] == {"props": 1, "places": 3},
          "states: without a second run of the first build every table that differs is named")
    check(not compare.compare(runs["first"], runs["first"], runs["again"])[1], "states: equal runs differ in nothing")
    lit = [(["tick", "seed", "lights"], {t: [str(t), "a", light] for t in (1, 2)}) for light in "bc"]
    lines, own = compare.compare(*lit)
    check(not own and "1 of what is only seen and heard differ" in lines[0] and "  seen   lights" in lines,
          "states: a table of what is only seen and heard is named and never the compiler's", "\n".join(lines))


def test_levels(compare):
    """The summary's lines for each level. Three levels of two ticks, the second set back to a checkpoint once:
    the other build parts in the second and the third."""
    head = "tick\tmap\tseed\tplaces\n"
    rows = [(1, 301), (2, 301), (100001, 305), (100002, 305), (200002, 305), (300001, 401), (300002, 401)]
    parted = {(200002, "seed"), (100002, "places"), (300001, "places"), (300002, "places")}
    levels = {}
    for name in ("first", "other"):
        path = OUT / ("states-%s.tsv" % name)
        path.write_text(head + "".join("%d\t%d\t%s\t%s\n" % (
            t, m, *("x" if name == "other" and (t, c) in parted else "a" for c in ("seed", "places"))) for t, m in rows))
        levels[name] = compare.read_states(path)
    check(compare.by_level(levels["first"], levels["other"]) == [
        ("301", 2, None, None), ("305", 3, (3, 1), (2, 1)), ("401", 2, None, (1, 2))],
          "states: each level says how many ticks both runs have and at which of its own ticks they part",
          str(compare.by_level(levels["first"], levels["other"])))
    text = "\n".join(compare.compare(levels["first"], levels["other"], levels["first"])[0])
    check("level 301: 2 ticks in both builds' runs: the same random seed and objects' places" in text and
          "level 305: 3 ticks in both builds' runs: the random seed from its tick 3, in 1 ticks; the objects' places "
          "from its tick 2, in 1 ticks" in text and
          "two runs part there" not in text, "states: the summary has a line for each level", text)


def test_fields(compare):
    """The names of a whole state's fields. A made-up state with one table of four records of 16 bytes, 0x40 bytes
    into it, at an address of its own."""
    base, at, size = 0x82D47000, 0x40, 16
    whole = bytearray(0x200)
    whole[at:at + 5] = b"props"
    for offset, value in ((0x20, 4), (0x24, size), (0x2C, compare.MARK), (0x44, base + at + compare.HEAD)):
        struct.pack_into("<I", whole, at + offset, value)
    changed = bytearray(whole)
    struct.pack_into("<f", changed, at + compare.HEAD + 2 * size + 8, 1.0)
    struct.pack_into("<I", changed, 0x1F4, 7)
    lines = compare.fields(bytes(whole), bytes(changed))
    check("2 of the state's 128 words" in lines[0] and
          any("props +0x8, 1 times, first in record 2" in l and "1)" in l for l in lines) and
          any("in no table +0x1f4" in l for l in lines),
          "states: a field that differs is named by its table, its record and its place in it", "\n".join(lines))
    short = compare.fields(bytes(whole), bytes(changed), most=1)
    check(len(short) == 3 and "props +0x8" in short[1] and "1 more kinds" in short[2],
          "states: a list that is cut short begins with the play's tables, and says how much it leaves out", "\n".join(short))
    again = bytearray(whole)
    struct.pack_into("<I", again, 0x1F4, 9)
    lines = compare.fields(bytes(whole), bytes(changed), bytes(again))
    check("1 of the state's 128 words" in lines[0] and "1 more differ" in lines[0] and
          not any("+0x1f4" in l for l in lines),
          "states: a word that differs between two runs of one build is left out", "\n".join(lines))
    check(compare.fields(bytes(whole), bytes(whole)) == ["fields: 0 of the state's 128 words differ, at 0 kinds of place"],
          "states: two equal states differ in no field")


def test_wrapped(states):
    """The functions of states.cpp in front of the game's, in the program compared, in the checked one and in the one with the
    race detector. Also the C and C++ files of port/checks itself, which port/link.py puts into every program: states.cpp is
    none of them, since it lies one folder deeper."""
    _, env = states.run_command(states_options(), "first", False, [])
    source = (CHECKS / "host" / "states.cpp").read_text()
    # (one STATES_OWN_SEED( less: the macro's own definition. One name more: _GetTickCount@0, which has no "?")
    link_name = states.checks.link_name
    check(link_name("?a@b@@Z") == "?a~b~~Z" and len(states.NAMES) > 15 and all(n.startswith("?") or n == "_GetTickCount@0" for n in states.NAMES) and
          source.count("STATES_OWN_SEED(") - 1 + source.count('"__wrap_?') + 1 == len(states.NAMES) and
          all("--wrap=" + link_name(n) in env["CCC_OVERRIDE_OPTIONS"] for n in states.NAMES),
          "states: the command has the linker put states.cpp's functions before the game's", " ".join(states.NAMES))
    linked = sorted(f.name for f in CHECKS.iterdir() if f.suffix in (".c", ".cpp") and "_test" not in f.name)
    check(linked == sorted([path.name for path in states.checks.MARKS] + ["promises.c", "races.c", "undefined.c"]) and
          states.START.endswith("=port/checks/host/states.cpp"),
          "states: states.cpp lies deeper than the files every program is linked from", " ".join(linked))
    several = states_options(play=4, levels=900, split_screen=True, checked=True)
    cmd, both = states.checked_command(several, [])
    found = states.checks.settings(address=True, undefined=states.checks.UNDEFINED_DEFAULT)
    wrapped = [w for w in both["CCC_OVERRIDE_OPTIONS"].split() if "--wrap=" in w]
    check(both["CCC_OVERRIDE_OPTIONS"].startswith(found["override"]) and len(wrapped) == len(set(wrapped)) and
          len(wrapped) == len(states.NAMES) + len(states.checks.marked_names()) and
          sum(a in ("--source", "--link-arg=--source") for a in cmd) == 2 and
          {"HALO2_PORT_CHECKS_STATES_PLAY=4", "HALO2_PORT_DRAW_FRAMES=10s"} <= set(cmd) and
          any(w.startswith("ASAN_OPTIONS=") and w.endswith("log_path=%s/log" % states.checked_folder(several)) for w in cmd),
          "states: --checked puts the state writer and both checkers into one program, no function of the game's twice")
    threads = states_options(play=2, levels=900, checked=True, threads=True)
    cmd, detector = states.checked_command(threads, [])
    check("-fsanitize=thread" in detector["CCC_OVERRIDE_OPTIONS"] and "-fsanitize=address" not in detector["CCC_OVERRIDE_OPTIONS"] and
          all("--wrap=" + link_name(n) in detector["CCC_OVERRIDE_OPTIONS"] for n in states.NAMES) and
          "RACES_LOG=%s/log" % states.checked_folder(threads) in cmd and
          states.checked_folder(threads) != states.checked_folder(several),
          "states: --threads puts the race detector in their place, and its reports into a folder of their own")


def test_nobody_checked(states, log):
    """The exit status of a play whose program did not have the race detector in it. That program writes no log, and a play in
    which nothing was looked at is no clean one. The other checkers write none either when they find nothing."""
    tag, status, said = "test/states-played", {}, {}
    a_log = states.checked_folder(states_options(tag=tag, threads=True)) / "log.1"
    for name, option, play in (("no log", "--threads", "true"), ("no log, and it failed", "--threads", "exit 7"),
                               ("a log", "--threads", "echo races of a-program > %s" % a_log), ("no findings", "--checked", "true")):
        p = run([sys.executable, "-c", STATES_ON_PLAY % str(CHECKS), option, "--tag", tag, "--", play], log, timeout=60)
        status[name], said[name] = p.returncode, "nothing was looked at" in p.stdout
    check(status == {"no log": 1, "no log, and it failed": 7, "a log": 0, "no findings": 0} and
          [name for name in said if said[name]] == ["no log", "no log, and it failed"],
          "states: a play with --threads whose program has no race detector in it does not pass for a clean one",
          "%s %s" % (status, said))


# states.py --windows with a stand-in for the program under Wine, which writes the words after the first argument into its log
STATES_ON_WINE = """import sys
sys.path.insert(0, %r)
import states
def play(args, name, rest, image, log):
    (states.checked_folder(args) / "log.1").write_text(sys.argv[2])
    return int(sys.argv[1])
states.checked_windows_image = lambda args: states.Path("a-program.exe")
states.windows_play = play
sys.exit(states.main(sys.argv[3:]))
"""


def test_ended_early(states, log):
    """A checked play is no clean one when its game ended before its seconds were over, or when the race detector had no room for
    something, on either system. After the last of --levels the game ends itself, and that is the play's end."""
    room, tag = A_LOG + lines_without_room(states.checks)[0], ["--tag", "states"]
    levels, got, told = ["--play", "2", "--levels", "900"], {}, {}
    for name, words, ends, says in (
            ("the detector ends it", ["--threads", *levels], "15.2 3", room),
            ("it crashes", ["--checked", *levels], "15.2 -11", ""),
            ("it is quit", ["--threads"], "15.2 0", A_LOG), ("after the last level", ["--threads", *levels], "15.2 0", A_LOG),
            ("at its limit", ["--threads"], "300 limit", A_LOG)):
        p = play_nothing("states", words + tag, 300, ends, says, log)
        got[name] = p.returncode
        told[name] = "no clean run: the game was played for 15.2 of the 300 seconds it was asked for" in p.stdout
    check(got == {"the detector ends it": 1, "it crashes": 1, "it is quit": 1, "after the last level": 0, "at its limit": 0} and
          all(told[name] == bool(got[name]) for name in got),
          "states: a checked play that ended before its time does not pass for a clean one", "%s %s" % (got, told))
    got, tag = [], ["--tag", "test/states-wine"]
    for status, says, words in (("3", room, levels), ("0", room, levels), ("0", A_LOG, []), ("0", A_LOG, levels),
                                ("5", A_LOG, levels)):
        p = run([sys.executable, "-c", STATES_ON_WINE % str(CHECKS), status, says, "--threads", "--windows", *words, *tag, "--",
                 "--seconds", "300"], log, timeout=60)
        got.append((p.returncode, p.stdout.count(" of the 300 seconds it was asked for")))
    check(got == [(3, 1), (1, 1), (1, 1), (0, 0), (5, 0)], "states: nor does one of the Windows program, whose own status says "
          "that the detector ended it", str(got))


def test_menus(states):
    """Which presses take the gamepads from the title screen into the play. The screens' numbers are those of
    host/menus.txt: 0x26 a new profile, 0xc the difficulties, 0xce the maps, 0xcf the types of game."""
    usual, alone, two = (both_builds(states, play=pads)[0] for pads in range(3))
    lines = [line.partition("#")[0] for line in Path(following(two, "--script")).read_text().splitlines()]
    steps = [line.split() for line in lines if line.strip()]
    check("--drive" not in two and following(alone, "--script") == "campaign" and "--drive" in usual and
          len(steps) > 9 and all(re.match(r"(?:screen|maybe):0x[0-9a-f]+(?::\d+)?$|\+\d+$", w[0]) for w in steps),
          "states: with --play the menus' presses wait for their screens, and no driver presses beside them")
    ways = {players: states.menus_script(players) for players in (2, 3, 4)}
    signed = {players: re.findall(r"^screen:0x26 +pad (\d) ", way, re.M) for players, way in ways.items()}
    told = {players: [w for w in both_builds(states, play=players)[0] if "CAMPAIGN_PLAYERS" in w] for players in ways}
    check(signed == {2: ["2"], 3: ["2", "3"], 4: ["2", "3", "4"]} and
          told == {2: [], 3: ["HALO2_PORT_CAMPAIGN_PLAYERS=3"], 4: ["HALO2_PORT_CAMPAIGN_PLAYERS=4"]},
          "states: as many players sign in for the campaign as --play says, and the game takes more than two of them only then",
          "%s %s" % (signed, told))
    hardest = Path(following(both_builds(states, play=2, difficulty="legendary")[0], "--script")).read_text()
    chosen = re.findall(r"^screen:0xc(?::4)? +(?:focus 4|tap a-button)", hardest, re.M)
    check(len(chosen) == 2 and "screen:0xc " not in ways[2], "states: --difficulty is chosen in the lobby, and nothing "
          "is without it", str(chosen))
    cmd = both_builds(states, play=4, levels=900, split_screen=True)[0]
    script = Path(following(cmd, "--script")).read_text()
    rows = [re.findall(r"^screen:%s:(\d+) +tap a-button" % screen, script, re.M) for screen in ("0xce", "0xcf")]
    check([len(set(row)) for row in rows] == [7, 7] and len(re.findall(r"^level mark", script, re.M)) == 7 and
          "HALO2_PORT_CHECKS_STATES_GAMES=7" in cmd and "HALO2_PORT_CHECKS_STATES_LEVEL=900" in cmd and
          not any("STATES_GAMES" in w or "CAMPAIGN_PLAYERS" in w for w in two + [w for w in cmd if "GAMES=7" not in w]),
          "states: --split-screen plays each type of game once, each on another map, and says how many there are", str(rows))
    check(not re.search(r"\b(?:PAD|MAP|TYPE|DIFFICULTY)\b", re.sub("#.*", "", script + ways[4] + hardest)),
          "states: every word in capitals of a menu's part has its number in the script")


def test_play_told(states):
    """What each play is told, whichever build it is played on."""
    usual = both_builds(states)[0]
    check(not any("STATES_PLAY" in w for w in usual), "states: nothing is pressed in a level unless --play asks for it")
    check(all("HALO2_PORT_CHECKS_STATES_PLAY=2" in cmd for cmd in both_builds(states, play=2)),
          "states: --play gives both builds the same gamepads")
    played = [states.run_command(states_options(play=2), name, name == "other", [])[0] for name, _ in states.RUNS]
    check(len({following(cmd, "--cache") for cmd in played}) == 3 and "--cache states" in " ".join(usual),
          "states: with --play each play has a map cache of its own, which a script's timed presses need")
    lengths = both_builds(states, levels=900)
    check(all("HALO2_PORT_CHECKS_STATES_LEVEL=900" in cmd for cmd in lengths) and not any("STATES_LEVEL" in w for w in usual),
          "states: --levels ends each level after the same ticks in both builds, and no level without it")
    check(all("HALO2_PORT_CHECKS_STATES_MAP=801" in cmd for cmd in both_builds(states, levels=900, map=801)) and
          not any("STATES_MAP" in w for cmd in lengths for w in cmd),
          "states: --map gives one level the ticks in both builds")
    check(all("HALO2_PORT_CHECKS_STATES_TOUR=20" in cmd for cmd in both_builds(states, levels=900, tour=20)) and
          not any("STATES_TOUR" in w for cmd in lengths for w in cmd),
          "states: --tour puts the player into the same trigger volumes in both builds, and nobody anywhere without it")


def test_builds(states):
    """What the two builds are made with."""
    usual, _ = states.run_command(states_options(), "first", False, ["--seconds", "9"])
    other, _ = states.run_command(states_options(), "other", True, [])
    check("--link-arg=--game-opt" not in usual and "--link-arg=--game-opt" in other and
          following(usual, "--tag") != following(other, "--tag") and usual[-2:] == ["--seconds", "9"],
          "states: the two builds have a folder each, and what is asked for the play comes last")
    check("--link-arg=--flag=-DPORT_PLAIN_FLOATS" in other and "--link-arg=--flag=-DPORT_PLAIN_FLOATS" not in usual and
          states.PLAIN_FLOATS == load("port_compat_float_unit", ROOT / "port" / "compat" / "float_unit.py").PLAIN_FLOATS,
          "states: an optimised build goes without the console's roundings, by the word that float_unit.py knows")
    rounded = both_builds(states, game_opt="1", rounded=True)
    check([following(cmd, "--link-arg=--game-opt") for cmd in rounded] == ["--link-arg=2", "--link-arg=1"] and
          not any("PLAIN_FLOATS" in w for cmd in rounded for w in cmd) and
          len({following(cmd, "--tag") for cmd in rounded + [usual, other]}) == 4,
          "states: with --rounded both builds are optimised and keep the console's roundings, in folders of their own")
    usual, other = both_builds(states, game_opt="0", flag=["-fsomething"])
    check("--link-arg=--flag=-fsomething" in other and "--link-arg=--game-opt" not in other and
          "--link-arg=--flag=-fsomething" not in usual,
          "states: a compiler's option goes to the other build alone, which --game-opt 0 leaves at the usual level")
