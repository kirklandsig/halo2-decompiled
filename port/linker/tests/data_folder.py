"""What the program says of the folder with the game's data at its start, on both systems."""

import argparse
import concurrent.futures
import importlib.util
import os
import re
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

import test_settings

from .case import ROOT, failed, passed, rel, source


DATA_HOST = source("data_host_test.c")


class TimedOutput(object):
    """Standard output for a while: each text written, and when."""

    encoding = "utf-8"

    def __init__(self):
        self.said = []

    def write(self, text):
        if text.strip():
            self.said.append((time.monotonic(), text))
        return len(text)

    def flush(self):
        pass


def said_while(call):
    """(what call returned, [(seconds before its end, text)] of what it printed)."""
    before, sys.stdout = sys.stdout, TimedOutput()
    try:
        got = call()
        said, end = sys.stdout.said, time.monotonic()
    finally:
        sys.stdout = before
    return got, [(end - at, text) for at, text in said]


def data_lines_at_once(link, image, folder, env, ddir):
    """The program's lines on the game's data, printed while the run goes: the Linux run's from its pipe, a Windows run's from
    the file its standard error goes to. [what is wrong]."""
    wrong = []
    wanted = "port link: game data: a.map is cut short: 2108 of its 2148 bytes are there. Copy it again."
    run_env = dict(env, HALO2_PORT_DRIVE_D=str(folder), PORT_TEST_WAIT="1")
    run, said = said_while(link.Run(image, ddir, 30, env=run_env).go)
    if run.status != 0 or [text for _, text in said] != [wanted] or said[0][0] < 1.5 or wanted not in run.err:
        wrong.append("the run's line as it comes: exit %s, printed (seconds before the end) %s" % (run.status, said))
    errors = ddir / "windows-stderr.txt"
    script = "printf 'port runtime: x\\nport link: game data: first \\320\\264.\\r\\nport link: game da' >&2; sleep 1; " \
        "printf 'ta: second.\\r\\nport link: pad: y\\nport link: game data: no end' >&2; sleep 3; exit 4"
    with open(errors, "wb") as f:
        got, said = said_while(lambda: link.windows_wait(
            ["sh", "-c", script], str(ddir), dict(os.environ), subprocess.DEVNULL, f, None,
            link.FileLines(errors, link.say_data_line)))
    if got != (4, None) or [text for _, text in said] != ["port link: game data: first \u0434.",
                                                          "port link: game data: second."] or \
            said[1][0] < 1.5 or said[0][0] - said[1][0] < 0.4:
        wrong.append("a Windows run's lines as they come: %s, printed (seconds before the end) %s" % (got, said))
    return wrong


PLAY_PAGE = """for /f "tokens=2 delims=:." %%P in ('chcp') do set "PAGE=%%P\""""


def demo_refusals(demo, path, ddir, env):
    """demo.py --data on folders no run starts with, and on one whose maps folder is named in capitals. [what is wrong]."""
    wrong = []
    for name in ("bare", "disc", "shut", "capitals/MAPS"):
        (ddir / name).mkdir(parents=True)
    (ddir / "disc" / "a.map").write_text("")
    (ddir / "file").write_text("")
    (ddir / "shut").chmod(0)
    must = "must name the folder that holds the game's maps folder"
    cases = [(None, must), ("", must), (ddir / "data", None), (ddir / "capitals", None),
             (ddir / "nowhere", "there is no folder"), (ddir / "file", "is a file, not a folder"),
             (ddir / "bare", "there is no maps folder in"), (ddir / "data" / "maps", "is the maps folder itself"),
             (ddir / "disc", "is the maps folder itself"),
             ('"%s"' % (ddir / "data"), "has a quotation mark or a space")]
    if os.getuid():
        cases.append((ddir / "shut", "may not be opened"))
    for data, wanted in cases:
        said = demo.data_refused(None if data is None else str(data))
        if (said is None) != (wanted is None) or wanted and wanted not in said:
            wrong.append("demo.py on %s: %r" % (data, said))
    (ddir / "shut").chmod(0o755)
    for data, status, wanted in ((ddir / "capitals", 0, ""), (ddir / "disc", 2, "is the maps folder itself")):
        q = subprocess.run([sys.executable, str(path), "--dry-run", "--driver", "dummy", "--data", str(data)],
                           capture_output=True, text=True, env=env)
        if q.returncode != status or wanted not in q.stderr:
            wrong.append("demo.py --data %s: exit %d, %r" % (data, q.returncode, q.stderr[-200:]))
    return wrong


def check_player_command(link, out):
    """port/window/demo.py, the player's one command: it asks the link for the optimised build, and for the plain one with
    --unoptimised, an option given after -- being the last; and it, the start file it writes for a Windows PC, link.py and the
    program have the same words for a line on the game's data; and the start file shows the program's lines in the letters
    they are written in."""
    path = ROOT / "port" / "window" / "demo.py"
    ddir = out / "player"
    shutil.rmtree(ddir, ignore_errors=True)
    (ddir / "data" / "maps").mkdir(parents=True)
    env = test_settings.fresh()
    wrong = []
    here = ["--data", str(ddir / "data"), "--driver", "dummy", "--graphics", "software"]
    asked = [(kind, words, levels) for kind in (here, ["--windows-folder", str(ddir / "folder")])
             for words, levels in (([], ("2", "3")), (["--unoptimised"], (None, None)),
                                   (["--", "--game-opt", "1"], ("1", "3")),
                                   (["--unoptimised", "--", "--port-opt=2"], (None, "2")))]

    def dry_run(case):
        return subprocess.run([sys.executable, "-B", str(path), "--dry-run"] + case[0] + case[1], capture_output=True,
                              text=True, env=env, cwd=str(ROOT), timeout=120)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        answers = list(pool.map(dry_run, asked))
    for (kind, words, levels), q in zip(asked, answers):
        line = next((x for x in q.stdout.splitlines() if x.startswith("  command: ")), "")
        got = []
        for option in ("--game-opt", "--port-opt"):
            found = re.findall(r" %s[ =](\S+)" % option, line)
            got.append(found[-1] if found else None)
        if q.returncode != 0 or not line or tuple(got) != levels or ("--windows " in line) != (kind is not here):
            wrong.append("%s: exit %s, levels %s, not %s (%s)" % (" ".join(kind[:1] + words), q.returncode, got,
                                                                 list(levels), q.stderr[-200:]))
    if (ddir / "folder").exists():
        wrong.append("the dry run made the folder")
    spec = importlib.util.spec_from_file_location("port_link_test_demo", path)
    demo = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(demo)
    start, guide = demo.windows_texts({})
    words = link.DATA_LINE_START.decode("ascii")
    source = (ROOT / "port" / "link" / "data_folder.c").read_text()
    if demo.DATA_LINE != words or '#define PREFIX "%s"\n' % words not in source or \
            start.count('find.exe" "%s" < "%%HERE%%\\log.txt"' % words.strip()) != 4 or "@" in \
            start.replace("@echo off", "") or "@" in guide:
        wrong.append("the words of a line on the game's data differ")
    # the program's lines are UTF-8, a folder's name among them with any letters: the console reads them so wherever one is
    # shown, and has its own page again after them
    lines = start.replace("\r\n", "\n").split("\n")
    shown = [i for i, line in enumerate(lines) if ("find.exe" in line and "> nul" not in line) or " type " in line]
    page = lines.index(PLAY_PAGE) if lines.count(PLAY_PAGE) == 1 else len(lines)
    on = [i for i, line in enumerate(lines) if line == "chcp 65001 > nul"]
    off = [i for i, line in enumerate(lines) if line == "if defined PAGE chcp %PAGE% > nul"]
    if not shown or not on or len(on) != len(off) or page > on[0] or \
            any(not any(a < i < b for a, b in zip(on, off)) for i in shown) or off[-1] != lines.index(":done") + 1:
        wrong.append("the start file does not have the console read the program's lines as UTF-8 and take its own page "
                     "again after them")
    # what is wrong with the data is said before the game starts
    image = [i for i, line in enumerate(lines) if line.startswith('"%HERE%\\' + demo.WINDOWS_PROGRAM)]
    order = [lines.index(line) if lines.count(line) == 1 else -1
             for line in ('set "HALO2_PORT_DATA_CHECK=1"', 'set "HALO2_PORT_DATA_CHECK="')]
    starts = [i for i, line in enumerate(lines) if line.startswith("echo The game starts;")]
    if len(image) != 2 or len(starts) != 1 or not order[0] < image[0] < order[1] < shown[0] < starts[0] < image[1] or \
            order[0] < 0:
        wrong.append("the start file does not say what is wrong with the data before it starts the game")
    wrong += demo_refusals(demo, path, ddir, env)
    shutil.rmtree(ddir, ignore_errors=True)
    if wrong:
        return failed("player: %s" % "; ".join(wrong))
    return passed("player: port/window/demo.py's command and its folder for a Windows PC ask for the optimised build, "
                  "--unoptimised for the plain one, an option after -- counts; the four places that name a line on the game's "
                  "data agree; the start file has the console read the program's lines as UTF-8, then its own page again, and "
                  "says what is wrong with the data before the game starts; demo.py refuses a folder that is none, a file, "
                  "shut, the maps folder itself or without one, each with its reason, and takes MAPS")


DATA_BUILD = b"02.09.27.09809"       # the build of the game these sources are (g_game_state_build_version)


def data_map(path, extra=100, cut=None, version=8, head=b"daeh", foot=b"toof", build=DATA_BUILD, kind=0, length=None,
             name=b"level", empty=0):
    """A made-up map file: a header the game takes and extra bytes after it, the last empty of them 0; length: the header's
    own word for the file's length, when it is another."""
    data = head + struct.pack("<iI", version, 0x800 + extra if length is None else length)
    data = data.ljust(0x120, b"\0") + build.ljust(0x20, b"\0") + struct.pack("<h", kind)
    data = data.ljust(0x198, b"\0") + name.ljust(0x20, b"\0")
    data = data.ljust(0x7fc, b"\0") + foot + b"\1" * (extra - empty) + b"\0" * empty
    path.write_bytes(data if cut is None else data[:cut])


def data_font(path, version=0xf0000001):
    """A made-up font file: its version where the game reads it."""
    path.write_bytes(b"\0" * 0x200 + struct.pack("<I", version) + b"\1" * 60)


def data_folder(ddir, name, maps="maps", **words):
    """A whole made-up folder of the game's data in ddir: (it, its maps folder). words: data_map's, for every map."""
    maps = ddir / name / maps
    (maps / "fonts").mkdir(parents=True)
    for n, kind in (("MainMenu.map", 2), ("shared.map", 3), ("single_player_shared.map", 4), ("a.map", 1)):
        data_map(maps / n, kind=kind, **words)
    (maps / "fonts" / "font_table.txt").write_bytes(b"one-12\r\ntwo-13\r\none-12\r\n")
    (maps / "fonts" / "font_table_kor.txt").write_bytes(b"one-12\nkor_Three-9")
    for n in ("one-12", "Two-13", "kor_three-9"):
        data_font(maps / "fonts" / n)
    return ddir / name, maps


# what a line about the folder itself says to do, on each system: the player's start first, then the setting
THE_FOLDER = "Start the game with %s and the folder of your own copy of the game, which has maps in it, and beside maps default.xbe " \
    "and bink, the films' folder (%s), or set HALO2_PORT_DRIVE_D to that folder."

LINUX_FOLDER = THE_FOLDER % ("play.sh", "sh play.sh FOLDER, in a terminal")

WINDOWS_FOLDER = THE_FOLDER % ("halo2-port.exe", "drop that folder on halo2-port.exe")


def data_cases(ddir):
    """The folders of the data check, made in ddir: [(name, the setting (None: none), what each line must hold, in any
    order)]."""
    def one(name, change, wanted, setting=None, **words):
        whole, maps = data_folder(ddir, name, **words)
        change(maps)
        cases.append((name, setting(whole) if setting else whole, wanted))

    def fonts(name, change, wanted):
        one(name, lambda maps: change(maps / "fonts"), wanted)

    def bad_map(name, wanted, **words):
        one(name, lambda maps: data_map(maps / "a.map", **words), wanted)
    cases = []
    nothing = lambda maps: None
    # nothing wrong with these
    one("whole", nothing, [])
    one("upper", nothing, [], maps="MAPS")

    def longer(maps):
        with open(maps / "a.map", "ab") as f:
            f.write(b"\0" * 5000)
        (maps / "notes.txt").write_text("no map")
        (maps / "._a.map").write_text("a hidden file beside it")
        (maps / "fonts" / "notes.txt").write_text("no-such-font")
        (maps / "fonts" / "font_table.old").write_text("no-such-font")
        data_map(maps / "ends-in-3000-zeros.map", 9000, empty=3000)
        data_map(maps / "header-alone.map", 0)
        data_map(maps / "campaign.map", 100, kind=0)
    one("longer", longer, [])
    one("a name with spaces ", nothing, [])
    # the folder itself
    cases.append(("no setting", None, ["none. " + LINUX_FOLDER]))
    cases.append(("an empty setting", "", ["none. " + LINUX_FOLDER]))
    cases.append(("not there", ddir / "nowhere", ["there is no folder %s. %s" % (ddir / "nowhere", LINUX_FOLDER)]))
    (ddir / "file").write_text("no folder")
    cases.append(("a file", ddir / "file", ["%s is a file, not a folder. %s" % (ddir / "file", LINUX_FOLDER)]))
    (ddir / "bare").mkdir()
    cases.append(("no maps", ddir / "bare", ["there is no maps folder in %s. %s" % (ddir / "bare", LINUX_FOLDER)]))
    one("the maps folder", nothing, ["is the maps folder itself. Start the game with play.sh and the folder it is in (sh play.sh "
                                     "FOLDER, in a terminal), or set HALO2_PORT_DRIVE_D to that folder."],
        lambda whole: whole / "maps")
    one("the maps folder, no menus", lambda maps: (maps / "MainMenu.map").unlink(), ["is the maps folder itself"],
        lambda whole: whole / "MAPS", maps="MAPS")
    one("the maps folder, another name", lambda maps: (maps / "MainMenu.map").unlink(), ["is the maps folder itself"],
        lambda whole: whole / "disc", maps="disc")
    (ddir / "empty" / "maps").mkdir(parents=True)
    cases.append(("the maps folder, empty", str(ddir / "empty" / "maps") + "/", ["is the maps folder itself"]))
    cases.append(("empty", ddir / "empty", ["there is no map file in", "the fonts folder is missing from"]))
    (ddir / "maps-file").mkdir()
    (ddir / "maps-file" / "maps").write_text("a file")
    cases.append(("maps a file", ddir / "maps-file", ["is a file, not the folder of the game's maps"]))
    mark = "HALO2_PORT_DRIVE_D has a quotation mark or a space at an end of the folder's name: ["
    one("marks", nothing, [mark], lambda whole: '"%s"' % whole)
    one("a mark at the end", nothing, ["Take it off; %s is there." % (ddir / "a mark at the end")],
        lambda whole: '%s"' % whole)
    one("a space", nothing, [mark], lambda whole: "%s " % whole)
    (ddir / "both ").mkdir()
    one("both", nothing, [mark], lambda whole: "%s " % whole)
    one("a mark, nothing there", nothing, ["there is no folder "], lambda whole: '"%s-none"' % whole)
    # what is missing
    one("no menus", lambda maps: (maps / "MainMenu.map").unlink(), ["mainmenu.map is missing from"])
    one("\u0434\u0430\u043d\u043d\u044b\u0435", lambda maps: (maps / "MainMenu.map").unlink(),
        ["mainmenu.map is missing from " + str(ddir / "\u0434\u0430\u043d\u043d\u044b\u0435")])
    one("no level", lambda maps: (maps / "a.map").unlink(), ["there is no level's map in "])
    # the maps
    another = b"11081.07.04.30.0934.main"
    one("another build", nothing, [" and others) are of another build of the game (%s): " % another.decode()],
        build=another)
    bad_map("one of another build", ["a.map is of another build of the game (02.01.07.4998): this program loads only "
                                     "the maps of build 02.09.27.09809"], build=b"02.01.07.4998")
    bad_map("no build", ["a.map is no map file of this game, or a damaged one"], build=b"\x07\x08")
    bad_map("a build of letters", ["a.map is no map file of this game, or a damaged one"], build=b"unknown")
    bad_map("cut", ["a.map is cut short: 2108 of its 2148 bytes are there. Copy it again."], cut=0x800 + 60)
    bad_map("short", ["a.map is cut short: it has only 1000 bytes"], cut=1000)
    bad_map("its end empty", ["a.map is not whole: it has its length, but its end is empty"], extra=20000, empty=15000)
    bad_map("empty behind its header", ["a.map is not whole"], extra=100, empty=100)

    def kinds(maps):
        data_map(maps / "a.map", version=7)
        data_map(maps / "b.map", foot=b"none")
        data_map(maps / "c.map", head=b"none")
        data_map(maps / "d.map", kind=9)
        data_map(maps / "e.map", name=b"x" * 32)
    one("another kind", kinds, ["%s.map is no map file of this game" % n for n in "abcde"])

    def lengths(maps):
        data_map(maps / "a.map", length=0x7fffffff)
        data_map(maps / "b.map", length=0x20800200, kind=4)
        data_map(maps / "c.map", length=0x5000200, kind=1)
        data_map(maps / "d.map", length=0x400)
        data_map(maps / "e.map", length=0x80000900)
    one("lengths no map has", lengths, ["%s.map is no map file of this game, or a damaged one" % n for n in "abcde"])

    def many(maps):
        for name in ["MainMenu.map"] + ["m%02d.map" % i for i in range(40)]:
            data_map(maps / name, cut=0)
    one("many", many, ["MainMenu.map is cut short: it has only 0 bytes"] + ["is cut short: it has only 0 bytes"] * 7 +
        ["and 33 more map files like these"])
    one("a folder named as a map", lambda maps: (maps / "b.map").mkdir(), ["b.map is no file. Copy it again."])
    # the fonts
    one("no fonts", lambda maps: shutil.rmtree(maps / "fonts"), ["the fonts folder is missing from"])

    def emptied(f):
        shutil.rmtree(f)
        f.mkdir()
    fonts("fonts empty", emptied, ["is empty: the game has no text without its fonts"])

    def filed(f):
        shutil.rmtree(f)
        f.write_text("a file")
    fonts("fonts a file", filed, ["is a file, not the folder of the game's fonts"])
    fonts("a font missing", lambda f: (f / "Two-13").unlink(),
          ["the font two-13, which font_table.txt names, is missing"])
    fonts("a font cut short", lambda f: (f / "Two-13").write_bytes(b"\0" * 100), ["the font two-13 in "])
    fonts("a font of zeros", lambda f: data_font(f / "one-12", 0), ["the font one-12 in "])
    fonts("no table", lambda f: (f / "font_table.txt").unlink(), ["font_table.txt is missing from"])
    fonts("an empty table", lambda f: (f / "font_table.txt").write_text(" \r\n"), ["font_table.txt names no font in"])

    def tables(f):
        for t in range(2):
            (f / ("font_table_%d.txt" % t)).write_text("".join("f%d-%d\n" % (t, i) for i in range(12)))
    fonts("many fonts missing", tables, ["is missing from"] * 8 + ["and 14 more fonts like these"])
    # a name of more than 1 KB, in the line whole
    deep = ddir / "long"
    for i in range(12):
        deep = deep / ("n" * 100)
    deep.mkdir(parents=True)
    cases.append(("a long name", deep, ["there is no maps folder in %s. %s" % (deep, LINUX_FOLDER)]))
    # what the account may not read (root may read everything)
    if os.getuid():
        right = "may not be opened: your account has no right to read it"
        shut = [("shut", lambda maps: maps.parent, [right]), ("maps shut", lambda maps: maps, [right]),
                ("fonts shut", lambda maps: maps / "fonts", [right]),
                ("a map shut", lambda maps: maps / "a.map", ["a.map cannot be read: Permission denied. Copy it"]),
                ("a font shut", lambda maps: maps / "fonts" / "Two-13", ["the font two-13 in "])]
        for name, which, wanted in shut:
            one(name, lambda maps: which(maps).chmod(0), wanted)
    return cases


def data_remove(ddir):
    """Deletes the data check's folders, those with no right to them too."""
    for dirpath, names, files in os.walk(ddir) if ddir.exists() else ():
        for n in names:
            os.chmod(os.path.join(dirpath, n), 0o755)
    shutil.rmtree(ddir, ignore_errors=True)


def data_names_agree(source):
    """What data_folder.c says of the game that the game's source says too: the build, the largest file of each type of map,
    the header's places, the fonts' version, and when the game gives a map up. [what differs]."""
    def text(name):
        return (ROOT / name).read_text(errors="replace")
    wrong = []
    ours = source.read_text()
    builds = re.search(r"g_version_compatibility_table\[(\d+)\] =\s*\{(.*?)\n\};", text("src/version_compatibility.cpp"), re.S)
    build = re.search(r'g_game_state_build_version\[\] = "([^"]+)"', text("src/version_compatibility.cpp"))
    said = re.search(r'game_build\[\] = "([^"]+)"', ours)
    if not builds or builds.group(1) != "1" or "g_game_state_build_version" not in builds.group(2) or not build or not said or \
            said.group(1) != build.group(1) or DATA_BUILD.decode() != build.group(1):
        wrong.append("the builds the game loads")
    sizes = dict((int(k), int(v, 16)) for k, v in re.findall(r"case (\d+):\s*result = (0x[0-9a-f]+);",
                                                             text("src/cache_file_size_limits.cpp")))
    said = re.search(r"largest\[\] = \{([^}]*)\}", ours)
    if not sizes or not said or [int(x, 16) for x in said.group(1).split(",")] != [sizes[k] for k in sorted(sizes)] or \
            sorted(sizes) != list(range(len(sizes))):
        wrong.append("the largest file of each type of map")
    verify = text("src/map_tags_and_load_progress.cpp")
    if "bool cache_header_verify(" not in verify or "header->version == 8)" not in verify or \
            "cache_header_verify" not in ours or "MAP_VERSION = 8," not in ours:
        wrong.append("the header's check")
    if "k_font_header_version 0xf0000001" not in text("src/font_loading.cpp") or \
            "FONT_VERSION 0xf0000001ul" not in ours:
        wrong.append("the fonts' version")
    # a map's shared files: their places in the header, and which file each one is (its slot is its type of map less 2)
    view = text("include/cache_copy_globals.h")
    places = [re.search(r"\b%s = (0x[0-9a-f]+)" % name, ours) for name in ("NEEDS_PLACE", "MADE_PLACE", "NEEDED_PLACE")]
    needs, made, times = [int(m.group(1), 16) if m else 0 for m in places]
    slots = re.findall(r"case (\d):\s*result = (\d);", text("src/cache_file_slots.cpp").split("cache_file_from_type")[0])
    named = re.findall(r'\{"(\w+)\.map", "', ours)
    kinds = dict(re.findall(r"\{(\d), \1, (0x[0-9a-f]+)\}", text("src/cache_file_slots.cpp")))
    if not re.search(r"0x%x - 0x[0-9a-f]+\];\s*bool dependencies_required\[3\];\s*byte \w+;\s*FILETIME source_time;\s*FILETIME "
                     r"dependency_times\[3\];" % needs, view) or (made, times) != (needs + 4, needs + 12) or \
            slots != [("0", "2"), ("1", "0"), ("2", "1")] or named != ["mainmenu", "shared", "single_player_shared"] or \
            [int(kinds.get(slot, "0"), 16) for _, slot in slots] != [sizes.get(kind) for kind in (2, 3, 4)]:
        wrong.append("the shared files a map goes with")
    tried = re.search(r"COPIES_TRIED (\d+)", text("port/link/start.cpp"))
    if not tried or "copy->failure_count >= %s)" % tried.group(1) not in text("src/cache_copy_requests.cpp"):
        wrong.append("when the game gives a map up")
    return ["not as in the game's source: " + x for x in wrong]


def data_line_faults(link, wanted, status, stdout, stderr):
    """What is wrong with one start's lines: "" when each of wanted is in a line of its own, there is no other line, main ran
    and link.py's report has the words."""
    rows, words = link.data_words(stderr.decode("latin-1"))
    said = [row[2] for row in rows]
    left = list(said)
    for w in wanted:
        hit = next((x for x in left if w in x), None)
        if hit is not None:
            left.remove(hit)
        else:
            left.append("(not said: %s)" % w)
    if status != 0 or stdout.replace(b"\r", b"") != b"main ran\n" or left or \
            len(said) != stderr.count(b"\n") or any(row[0] != "data" or len(row) != 5 for row in rows) or \
            (words != "the game's data: " + " ".join(said) if said else words):
        return "exit %s, %s" % (status, left or stderr[-300:])
    return ""


# the runtime's calls for a line the player must see, stood in for: each says which it was
DATA_PLAYER = """\
/* generated by port/link/link_test.py: port/runtime/host_player.h's two calls */
#include <stdio.h>
#include "port/runtime/host_paths.h"
#include "port/runtime/host_player.h"
void PORT_HOST_CALL port_host_player_say(const char *prefix, const char *text)
{ fprintf(stderr, "SAY|%s|%s\\n", prefix, text); }
void PORT_HOST_CALL port_host_player_note(const char *prefix, const char *text)
{ fprintf(stderr, "NOTE|%s|%s\\n", prefix, text); }
"""

# the header's two declarations, for a tree without the runtime's file
DATA_PLAYER_HEADER = """\
/* generated by port/link/link_test.py */
void PORT_HOST_CALL port_host_player_say(const char *prefix, const char *text);
void PORT_HOST_CALL port_host_player_note(const char *prefix, const char *text);
"""


def data_player(link, base, cases, env, ddir):
    """data_folder.c beside the runtime's calls for the player, in a small tree of its own, since it asks for the header: with
    the calls the first line goes to the one with the message window, each other one to the one without, all with the speaker
    apart from the text; without them (the header there, player.c not linked) the lines go to the standard error whole. [what
    is wrong]."""
    tree = ddir / "player"
    for folder in ("port/link", "port/runtime"):
        (tree / folder).mkdir(parents=True)
    shutil.copy(ROOT / "port" / "link" / "data_folder.c", tree / "port" / "link")
    shutil.copy(ROOT / "port" / "runtime" / "host_paths.h", tree / "port" / "runtime")
    header = ROOT / "port" / "runtime" / "host_player.h"
    if header.exists():
        shutil.copy(header, tree / "port" / "runtime")
    else:
        (tree / "port" / "runtime" / "host_player.h").write_text(DATA_PLAYER_HEADER)
    (tree / "host.c").write_text(DATA_HOST)
    (tree / "player.c").write_text(DATA_PLAYER)
    wrong, several = [], 0
    for name, files in (("with", ["player.c"]), ("without", [])):
        image = tree / (name + ".elf")
        q = subprocess.run([f for f in base if f != "-c"] + ["-I.", "-Wl,--wrap=clock_gettime", "-o", image.name,
                           "port/link/data_folder.c", "host.c"] + files, cwd=str(tree), capture_output=True, text=True)
        if q.returncode != 0:
            return ["%s the calls for the player: %s" % (name, q.stderr[-400:])]
        for case, setting, wanted in cases:
            e = dict(env)
            if setting is not None:
                e["HALO2_PORT_DRIVE_D"] = str(setting)
            r = subprocess.run([str(image)], capture_output=True, env=e, timeout=30, stdin=subprocess.DEVNULL)
            text, lines = r.stderr, r.stderr.splitlines()
            if name == "with":
                parts = [line.split(b"|", 2) for line in lines]
                if any(len(p) != 3 or p[0] != (b"NOTE" if i else b"SAY") or p[1] != b"port link: "
                       for i, p in enumerate(parts)):
                    wrong.append("%s: %r" % (case, lines[:2]))
                    continue
                several += len(parts) > 1
                text = b"".join(p[1] + p[2] + b"\n" for p in parts)
            faults = data_line_faults(link, wanted, r.returncode, r.stdout, text)
            if faults:
                wrong.append("%s the calls for the player, %s: %s" % (name, case, faults))
    return wrong + ([] if several > 1 else ["only %d of the folders had several lines" % several])


def check_data(link, out, compiler):
    """port/link/data_folder.c's lines at the start, on folders made up here."""
    source = ROOT / "port" / "link" / "data_folder.c"
    ddir = out / "data"
    data_remove(ddir)
    ddir.mkdir(parents=True)
    host, image = ddir / "data-host.c", ddir / "data.elf"
    host.write_text(DATA_HOST)
    base = link.folder_c_command("port/link") or (
        (["gcc", "-m32"] if compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]) + link.PORT_C_FLAGS)
    q = link.run([f for f in base if f != "-c"] + ["-I.", "-Wl,--wrap=clock_gettime", "-o", rel(image),
                                                  rel(source), rel(host)])
    if q.returncode != 0:
        return failed("data: the program does not build: %s" % q.stderr[-500:])
    env = test_settings.fresh()
    env["PORT_TEST_ROOT"] = str(ddir / "root")
    wrong = data_names_agree(source)

    def start(setting, wanted, **more):
        e = dict(env, **more)
        if setting is not None:
            e["HALO2_PORT_DRIVE_D"] = str(setting)
        r = subprocess.run([str(image)], capture_output=True, env=e, timeout=30, stdin=subprocess.DEVNULL)
        if "HALO2_PORT_DATA_CHECK" in more:
            # the look alone: main does not run, and the status says whether there was a line
            if r.stdout or r.returncode != bool(wanted):
                return "with HALO2_PORT_DATA_CHECK: exit %s, %r" % (r.returncode, r.stdout)
            r.returncode, r.stdout = 0, b"main ran\n"
        return data_line_faults(link, wanted, r.returncode, r.stdout, r.stderr)
    cases = data_cases(ddir)
    folders = dict((name, setting) for name, setting, wanted in cases)
    for name, setting, wanted in cases:
        faults = start(setting, wanted) or start(setting, wanted, HALO2_PORT_DATA_CHECK="1")
        if faults:
            wrong.append("%s: %s" % (name, faults))
    # a folder whose files come slowly: 30 s between two readings of the clock, then 6 (past the 20 s with the last)
    for seconds, wanted in (("30", ["only 1 of the 4 map files were looked at: they come slowly (30 s so far)"]),
                            ("6", [])):
        faults = start(folders["whole"], wanted, PORT_TEST_SLOW=seconds)
        if faults:
            wrong.append("%s s for each file: %s" % (seconds, faults))
    # the game's executable, by the loader's answer; beside a fault of the maps, and with no maps folder
    stops = "The menus work without it, and the game stops as a level or a match begins."
    cut = next(wanted for name, setting, wanted in cases if name == "cut")
    bare = next(wanted for name, setting, wanted in cases if name == "no maps")
    for why, folder, named, wanted in (
            ("1", "whole", None, ["default.xbe, is not beside the maps folder. " + stops]),
            ("1", "whole", "/no such/game.xbe", ["there is no file [/no such/game.xbe], which HALO2_PORT_XBE names"]),
            ("1", "whole", "", ["there is no file [], which HALO2_PORT_XBE names"]),
            ("2", "whole", None, ["the game's executable, default.xbe, cannot be opened. " + stops]),
            ("2", "whole", "/shut.xbe", ["the game's executable, /shut.xbe, cannot be opened. "]),
            ("3", "whole", None, ["the game's executable, default.xbe, is not one this program can read"]),
            ("3", "whole", "/other.xbe", ["the game's executable, /other.xbe, is not one this program can read"]),
            ("1", "cut", None, cut + ["is not beside the maps folder"]),
            ("1", "no maps", None, bare)):
        more = dict(PORT_TEST_VALUES=why, **({} if named is None else {"HALO2_PORT_XBE": named}))
        faults = start(folders[folder], wanted, **more) or \
            start(folders[folder], wanted, HALO2_PORT_DATA_CHECK="1", **more)
        if faults:
            wrong.append("the executable, answer %s, %s, named %s: %s" % (why, folder, named, faults))
    if (ddir / "nowhere").exists():
        wrong.append("the folder that is not there was made")
    taken = link.port_link_files()
    if "port/link/data_folder.c" not in taken:
        wrong.append("the link does not take the file")
    wrong += data_lines_at_once(link, image, folders["cut"], env, ddir)
    wrong += data_player(link, base, cases, env, ddir)
    data_remove(ddir)
    if wrong:
        return failed("data: %d: %s" % (len(wrong), "; ".join(wrong)))
    return passed("data: %d folders, each with its lines and main run, and with HALO2_PORT_DATA_CHECK the lines and no "
          "main: nothing said of 4 whole ones; the folder not given, not there (and not made), a file, shut, the maps "
          "folder itself, a mark or a space at its name's end; no map, no menus, no level; maps of another build, cut "
          "short, with an empty end, of a length no map has, of another kind, 41 at once (8 named, the menus' map "
          "first); the fonts missing, empty, a file, one lacking or not whole; a name of over 1 KB whole; files that "
          "come slowly; the game's executable not there, not to be opened, not the right one, beside the maps folder or "
          "named by its setting; the build, the sizes and the versions as the game's source has them; the first line for a "
          "message window and the others for the log, where the runtime has the calls for that; printed while the run goes, "
          "from the Linux run's pipe and a Windows run's file" % len(cases))


def windows_path(path):
    """A host path as Wine's drive Z: names it."""
    return "Z:" + str(path).replace("/", "\\")


def check_data_windows(link, probe, out):
    """The same lines from a Windows program: data_folder.c and the runtime's host layer, linked with the older C library,
    under Wine with no display; and the start file demo.py writes for a Windows PC, with that program in the game's place. The
    number of failures (0 or 1)."""
    rt = probe.load_runtime_test()
    tools = probe.windows_tools() if rt else None
    dll_dir = probe.windows_dll_dir(argparse.Namespace(windows_dlls=None)) if rt else None
    wine, why_not = probe.wine_ready() if tools and dll_dir else (None, "no Windows recipe, tools or DLLs")
    if not wine:
        return passed("windata: skipped (%s)" % why_not)
    ddir = out / "data-windows"
    data_remove(ddir)
    (ddir / "build").mkdir(parents=True)
    build, host, exe = ddir / "build", ddir / "build" / "data-host.c", ddir / "build" / "data.exe"
    host.write_text(DATA_HOST)

    def run(cmd):
        return link.run([str(c) for c in cmd])
    objects, wrong = [], []
    for cc, src in ((probe.WINDOWS_PORT_CC, "port/link/data_folder.c"),
                    (probe.WINDOWS_PORT_CC, os.path.relpath(host, ROOT)),
                    (rt.WINDOWS_CC, "port/runtime/host_windows.c")):
        objects.append(build / (Path(src).stem + ".obj"))
        q = run(list(cc) + ["-w", "-I.", "-c", src, "-o", objects[-1]])
        if q.returncode != 0:
            return failed("windata: %s does not compile for Windows: %s" % (src, q.stderr[-500:]))
    starts, bad = probe.windows_start_objects(build, run)
    c_libraries = probe.windows_import_libraries(tools, dll_dir, build, run)
    if not starts or "msvcrt" not in c_libraries:
        return failed("windata: no start-up (%s) or no msvcrt.dll" % bad)
    system = probe.windows_decorated_libraries(tools, dll_dir, build, run, objects + list(starts.values()))[0]
    q = run([tools["lld"]] + probe.WINDOWS_LINK_FLAGS + ["/ENTRY:" + rt.WINDOWS_ENTRY, "/OUT:" + str(exe)] +
            objects + [starts["start"], starts["msvcrt"], c_libraries["msvcrt"][0]] + list(system))
    if q.returncode != 0 or not exe.exists():
        return failed("windata: the program does not link: %s" % (q.stdout + q.stderr)[-500:])
    whole, _ = data_folder(ddir, "whole (1)")
    other, _ = data_folder(ddir, "other", build=b"02.01.07.4998")
    faulty, maps = data_folder(ddir, "faulty")
    (maps / "fonts" / "Two-13").unlink()
    data_map(maps / "a.map", extra=9000, empty=8000)
    disc, maps = data_folder(ddir, "disc", "disc")
    (maps / "MainMenu.map").unlink()
    (ddir / "bare").mkdir()
    deep = ddir / "long"
    while len(windows_path(deep)) < 960:
        deep = deep / ("n" * min(100, 975 - len(windows_path(deep))))
    deep.mkdir(parents=True)
    w = windows_path
    both = ["the font two-13, which font_table.txt names, is missing from", "a.map is not whole"]
    cases = [                    # name, the setting as a player types it, what each line must hold, the look alone
        ("whole", w(whole), [], False), ("whole, the look alone", w(whole), [], True),
        ("none", None, ["none. " + WINDOWS_FOLDER], False),
        ("not there", w(ddir / "nowhere"), ["there is no folder %s. %s" % (w(ddir / "nowhere"), WINDOWS_FOLDER)], False),
        ("marks", '"%s"' % w(whole), ["Take it off; %s is there." % w(whole)], False),
        ("a space", w(whole) + " ", ["Take it off; %s is there." % w(whole)], False),
        ("bare", w(ddir / "bare"), ["there is no maps folder in %s. " % w(ddir / "bare")], False),
        ("maps itself", w(disc / "disc"), ["is the maps folder itself. Start the game with halo2-port.exe and the folder it is in ("], False),
        ("another build", w(other), ["4 of the 4 map files ("], False),
        ("faulty", w(faulty), both, False), ("faulty, the look alone", w(faulty), both, True),
        ("a long name", w(deep), ["there is no maps folder in %s. %s" % (w(deep), WINDOWS_FOLDER)], False)]
    # the start file, with this program in the game's place: name, its argument, the setting, its status, the words
    # its output has in this order, those it has not
    spec = importlib.util.spec_from_file_location("port_link_test_demo_w", ROOT / "port" / "window" / "demo.py")
    demo = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(demo)
    play = ddir / "play (x86)"
    play.mkdir()
    shutil.copyfile(exe, play / demo.WINDOWS_PROGRAM)
    (play / demo.WINDOWS_START).write_bytes(demo.windows_texts({})[0].encode("ascii"))
    wrong_with = "What is wrong with the folder of the game's files:"
    ended = "The game ended by itself."
    plays = [("faulty", faulty, None, 0, [wrong_with, "is missing from", "The game starts;", wrong_with, ended], []),
             ("whole", whole, None, 0, ["The game starts;", ended], [wrong_with]),
             ("a setting with marks", None, '"%s"' % w(whole), 0, ["The game starts;", ended], [wrong_with]),
             ("maps itself", disc / "disc", None, 2, ["is the maps folder itself: give the folder it is in."],
              ["The game starts", "There is no maps folder"])]
    batch = ["@echo off"]
    for i, (name, setting, wanted, look) in enumerate(cases):
        batch += ["setlocal", "set HALO2_PORT_DRIVE_D=" + setting if setting else "rem"]
        batch += ["set HALO2_PORT_DATA_CHECK=1"] if look else []
        at = w(ddir / ("case%d" % i))
        batch += ['"%s" > "%s.out" 2> "%s.err" < nul' % (w(exe), at, at), 'echo %%errorlevel%% > "%s.status"' % at,
                  "endlocal"]
    for i, (name, given, setting, status, has, has_not) in enumerate(plays):
        at = w(ddir / ("play%d" % i))
        batch += ["setlocal", "set HALO2_PORT_DRIVE_D=" + setting if setting else "rem",
                  'call "%s"%s > "%s.out" 2>&1 < nul' % (w(play / demo.WINDOWS_START),
                                                         ' "%s"' % w(given) if given else "", at),
                  'echo %%errorlevel%% > "%s.status"' % at, "endlocal"]
    (ddir / "cases.bat").write_bytes(("\r\n".join(batch) + "\r\n").encode("ascii"))
    env = dict((k, v) for k, v in test_settings.fresh(windows=True).items() if
               k not in ("DISPLAY", "WAYLAND_DISPLAY"))
    env.update(WINEDEBUG="-all", PORT_TEST_ROOT=w(ddir / "root"))
    # Wine is waited for, never stopped: every program here ends by itself
    subprocess.run([wine, "cmd", "/c", w(ddir / "cases.bat")], cwd=ROOT, env=env, stdin=subprocess.DEVNULL,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def result(which, end):
        file = ddir / (which + end)
        return file.read_bytes().replace(b"\r", b"") if file.exists() else b""
    for i, (name, setting, wanted, look) in enumerate(cases):
        status, stdout = result("case%d" % i, ".status").strip(), result("case%d" % i, ".out")
        if look:
            if stdout or status != (b"1" if wanted else b"0"):
                wrong.append("%s: status %r, %r" % (name, status, stdout))
            status, stdout = b"0", b"main ran\n"
        faults = data_line_faults(link, wanted, int(status or b"-1"), stdout, result("case%d" % i, ".err"))
        if faults:
            wrong.append("%s: %s" % (name, faults))
    for i, (name, given, setting, status, has, has_not) in enumerate(plays):
        said, place = result("play%d" % i, ".out").decode("utf-8", "replace"), 0
        for words in has:
            found = said.find(words, place)
            if found < 0:
                wrong.append("the start file, %s: not said in its place: %s" % (name, words))
                break
            place = found + len(words)
        if any(words in said for words in has_not) or result("play%d" % i, ".status").strip() != b"%d" % status:
            wrong.append("the start file, %s: status %r, %r" % (name, result("play%d" % i, ".status"), said[-600:]))
    data_remove(ddir)
    if wrong:
        return failed("windata: %d: %s" % (len(wrong), "; ".join(wrong)))
    return passed("windata: the Windows program under Wine: %d starts, each with its lines (marks and a space at the "
                  "name's end as a command prompt leaves them, a name of 960 characters in a whole line, the look alone with "
                  "its status); the start file of a Windows PC's folder %d times: what is wrong said before the game starts "
                  "and after it, nothing said of a whole folder, a setting with marks taken, the maps folder itself refused" % (
                      len(cases), len(plays)))
