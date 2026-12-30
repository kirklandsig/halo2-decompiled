"""Check what the program says at its start of the folder with the game's data, on Linux and Windows.

Start with check_data. DataCases makes the folders and names the words each line must hold.
DataProgram starts port/link/data_folder.c in a small program, and data_line_faults compares the lines.
data_names_agree compares the files of LOOKS and map_file.c with the game's source.
check_data_windows starts a Windows program under Wine.

check_player_command and check_player_levels cover port/window/demo.py, the player's one command:
the folders it refuses and the optimization it asks the link for."""

import argparse
import concurrent.futures
import os
import re
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

import source_tree
import test_settings

from linker.common import load_file

from .case import ROOT, fresh, passed, rel, source, verdict


CUT_MAP = "a.map is cut short. Copy it again. (Found 2108 bytes, expected 2148.)"
DATA_HOST = source("data_host_test.c")
# "The look" is the program's check of the player's data before main. It prints a line for each fault. LOOKS are its files.
# READERS read a map's header, and the player's copy, be it a folder or an image.
LOOKS = ["port/link/" + name for name in ("data_folder.c", "data_looks.c", "data_maps.c", "data_fonts.c")]
READERS = ["port/link/map_file.c", "port/runtime/disc_files.c", "port/runtime/disc_image.c"]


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
    """Check that the program's lines on the game's data are printed while the run goes, not at its end.
    A Linux run's come from its pipe, a Windows run's from the file its standard error goes to.
    image is the Linux program. folder is the data folder whose a.map is cut short.
    A shell script stands in for the Windows program. It writes two lines on the data, the second in two parts. It also
    writes text that must not be printed: lines on other things, and a last line with no end.
    Both programs go on for 3 s after their last line, so a line printed in time comes at least 1.5 s before the end.
    The script's two lines are a second apart, and windows_wait reads the file every 0.5 s. So they must be printed at
    least 0.4 s apart. Return a list of what is wrong."""
    wrong = []
    wanted = "port link: game data: " + CUT_MAP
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


def demo_refusals(demo, path, ddir, env):
    """Check which folders demo.py takes after --data, and the reason it gives for each one it refuses.
    demo is the loaded module and path is its file. The caller must have made ddir/data/maps.
    One of the folders it must take has its maps folder named in capitals. Return a list of what is wrong."""
    wrong = []
    for name in ("bare", "disc", "shut", "capitals/MAPS"):
        (ddir / name).mkdir(parents=True)
    (ddir / "disc" / "a.map").write_text("")
    (ddir / "file").write_text("")
    (ddir / "shut").chmod(0)
    must = "must name your disc image, or the folder that holds the game's maps folder"
    cases = [(None, must), ("", must), (ddir / "data", None), (ddir / "capitals", None),
             (ddir / "nowhere", "there is no folder"), (ddir / "file", "is not an image of a console's disc"),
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


DEMO = "port/window/demo.py"          # the player's one command


def levels_asked(line):
    """The last --game-opt and --port-opt of a command line, each None where it has none."""
    found = [re.findall(r" %s[ =](\S+)" % option, line) for option in ("--game-opt", "--port-opt")]
    return tuple(levels[-1] if levels else None for levels in found)


def check_player_levels(out):
    """The player's one command, and the folder it makes for a Windows PC, ask the link for the optimized build, and for the
    plain one with --unoptimized; an option given after -- counts."""
    folder, faults = fresh(out / "player-levels"), []
    (folder / "data" / "maps").mkdir(parents=True)
    kinds = (["--data", str(folder / "data"), "--driver", "dummy", "--graphics", "software"], ["--windows-folder", str(folder / "made")])
    asked = [(kind, words, levels) for kind in kinds
             for words, levels in (([], ("2", "3")), (["--unoptimized"], (None, None)), (["--", "--game-opt", "1"], ("1", "3")),
                                   (["--unoptimized", "--", "--port-opt=2"], (None, "2")))]

    def dry_run(case):
        return subprocess.run([sys.executable, "-B", DEMO, "--dry-run"] + case[0] + case[1], capture_output=True, text=True,
                              env=test_settings.fresh(), cwd=str(ROOT), timeout=120)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        answers = list(pool.map(dry_run, asked))
    for (kind, words, levels), q in zip(asked, answers):
        line = next((x for x in q.stdout.splitlines() if x.startswith("  command: ")), "")
        if q.returncode or not line or levels_asked(line) != levels or ("--windows " in line) != (kind is kinds[1]):
            faults.append("%s: exit %s, levels %s, not %s (%s)" % (" ".join(kind[:1] + words), q.returncode, levels_asked(line),
                                                                  levels, q.stderr[-200:]))
    if (folder / "made").exists():
        faults.append("the dry run made the folder")
    shutil.rmtree(folder)
    return verdict("player levels", faults, "%s and its folder for a Windows PC ask for the optimized build, --unoptimized for the "
                   "plain one, an option after -- counts" % DEMO)


def check_player_command(link, out, compiler):
    """The player's one command, link.py and the program have the same words for a line on the game's data, and the command
    refuses a folder that is no copy of the data."""
    folder, demo = fresh(out / "player"), load_file(ROOT / DEMO, "port_link_test_demo")
    import demo_run     # (demo.py has put its own folder on the path)
    (folder / "data" / "maps").mkdir(parents=True)
    words, faults = link.DATA_LINE_START.decode("ascii"), []
    # Compare the complete prefix after the compiler joins its parts.
    program = folder / "prefix"
    source = '#include "port/link/data_looks.h"\nint main(void) { fputs(PREFIX, stdout); }\n'
    subprocess.run([compiler, "-x", "c", "-", "-o", program], cwd=ROOT, input=source, text=True, check=True)
    if demo_run.DATA_LINE != words or subprocess.check_output([program]) != link.DATA_LINE_START:
        faults.append("the words of a line on the game's data differ")
    faults += demo_refusals(demo, ROOT / DEMO, folder, test_settings.fresh())
    shutil.rmtree(folder, ignore_errors=True)
    return verdict("player", faults, "the three places that name a line on the game's data agree; demo.py refuses a folder that "
                   "is none, a file, shut, the maps folder itself or without one, each with its reason, and takes MAPS")

DATA_BUILD = b"02.09.27.09809"       # the build of the game these sources are (g_game_state_build_version)


def data_map(path, extra=100, cut=None, version=8, head=b"daeh", foot=b"toof", build=DATA_BUILD, kind=0, length=None,
             name=b"level", empty=0):
    """Write a made-up map file: a header the game takes and `extra` bytes after it, the last `empty` of them 0.
    kind is the header's e_map_type: 0 campaign, 1 multiplayer, 2 main menu, 3 shared, 4 campaign shared.
    length is the file's length as the header gives it, when that is not the true one.
    cut keeps only that many bytes from the start of the file."""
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
THE_FOLDER = "Start the game with %s and the folder of your own copy of the game, which has maps in it, and beside maps " \
    "default.xbe and bink, the films' folder (%s), or set HALO2_PORT_DRIVE_D to that folder."

LINUX_FOLDER = THE_FOLDER % ("play.sh", "sh play.sh FOLDER, in a terminal")

WINDOWS_FOLDER = THE_FOLDER % ("halo2-port.exe", "drop that folder on halo2-port.exe")


DATE_TO_COME = 4102444800   # 2100, past what a date of 32 bits can say


def unchanged(maps):
    """A folder left whole."""


class DataCases:
    """The folders of the data check, made in a folder of its own. cases: [(name, the setting or None for none, what each line must
    hold, in any order)]. The setting is the value of HALO2_PORT_DRIVE_D, which names the data folder.
    The program names at most 8 faulty maps and 8 faulty fonts, and counts the others in one more line. It reads at most
    11 names of a font table."""

    def __init__(self, ddir):
        self.ddir, self.cases = ddir, []
        for part in (self.whole, self.not_the_folder, self.the_maps_folder_itself, self.marks_in_the_name, self.missing_maps,
                     self.other_maps, self.maps_not_whole, self.fonts_folder, self.font_files, self.not_allowed):
            part()

    def add(self, name, setting, *wanted):
        self.cases.append((name, setting, list(wanted)))

    def folder(self, name, change, *wanted, setting=None, **words):
        """Make a whole folder, change it and add it as a case. change is called with the path of its maps folder.
        setting is None or a function that gets the folder's path and returns the case's setting. With None the setting
        is the folder's path. wanted: what each line must hold. words: data_folder's."""
        whole, maps = data_folder(self.ddir, name, **words)
        change(maps)
        self.add(name, setting(whole) if setting else whole, *wanted)

    def fonts(self, name, change, *wanted):
        self.folder(name, lambda maps: change(maps / "fonts"), *wanted)

    def map(self, name, *wanted, **words):
        """Add a case: a whole folder whose a.map is written anew. words: data_map's, for that one map."""
        self.folder(name, lambda maps: data_map(maps / "a.map", **words), *wanted)

    def whole(self):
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
        self.folder("whole", unchanged)
        self.folder("a date to come", lambda maps: [os.utime(f, (DATE_TO_COME,) * 2) for f in (maps / "a.map", maps / "fonts" / "one-12")])
        self.folder("upper", unchanged, maps="MAPS")
        self.folder("longer", longer)
        self.folder("a name with spaces ", unchanged)

    def not_the_folder(self):
        ddir = self.ddir
        self.add("no setting", None, "none. " + LINUX_FOLDER)
        self.add("an empty setting", "", "none. " + LINUX_FOLDER)
        self.add("not there", ddir / "nowhere", "there is no folder %s. %s" % (ddir / "nowhere", LINUX_FOLDER))
        (ddir / "file").write_text("no folder")
        self.add("a file", ddir / "file", "%s is a file, not a folder. %s" % (ddir / "file", LINUX_FOLDER))
        (ddir / "bare").mkdir()
        self.add("no maps", ddir / "bare", "there is no maps folder in %s. %s" % (ddir / "bare", LINUX_FOLDER))
        (ddir / "maps-file").mkdir()
        (ddir / "maps-file" / "maps").write_text("a file")
        self.add("maps a file", ddir / "maps-file", "is a file, not the folder of the game's maps")
        deep = ddir / "long"                         # a name of more than 1 KB, in the line whole
        for _ in range(12):
            deep = deep / ("n" * 100)
        deep.mkdir(parents=True)
        self.add("a long name", deep, "there is no maps folder in %s. %s" % (deep, LINUX_FOLDER))

    def the_maps_folder_itself(self):
        itself, no_menus = "is the maps folder itself", lambda maps: (maps / "MainMenu.map").unlink()
        self.folder("the maps folder", unchanged, itself + ". Start the game with play.sh and the folder it is in (sh play.sh "
                    "FOLDER, in a terminal), or set HALO2_PORT_DRIVE_D to that folder.", setting=lambda whole: whole / "maps")
        for name, maps in (("the maps folder, no menus", "MAPS"), ("the maps folder, another name", "disc")):
            self.folder(name, no_menus, itself, setting=lambda whole, maps=maps: whole / maps, maps=maps)
        empty = self.ddir / "empty"
        (empty / "maps").mkdir(parents=True)
        self.add("the maps folder, empty", str(empty / "maps") + "/", itself)
        self.add("empty", empty, "there is no map file in", "the fonts folder is missing from")

    def marks_in_the_name(self):
        mark = "HALO2_PORT_DRIVE_D has a quotation mark or a space at an end of the folder's name: ["
        self.folder("marks", unchanged, mark, setting=lambda whole: '"%s"' % whole)
        self.folder("a mark at the end", unchanged, "Take it off; %s is there." % (self.ddir / "a mark at the end"),
                    setting=lambda whole: '%s"' % whole)
        self.folder("a space", unchanged, mark, setting=lambda whole: "%s " % whole)
        (self.ddir / "both ").mkdir()
        self.folder("both", unchanged, mark, setting=lambda whole: "%s " % whole)
        self.folder("a mark, nothing there", unchanged, "there is no folder ", setting=lambda whole: '"%s-none"' % whole)

    def missing_maps(self):
        no_menus, other_letters = lambda maps: (maps / "MainMenu.map").unlink(), "\u0434\u0430\u043d\u043d\u044b\u0435"
        self.folder("no menus", no_menus, "mainmenu.map is missing from")
        self.folder(other_letters, no_menus, "mainmenu.map is missing from " + str(self.ddir / other_letters))
        self.folder("no level", lambda maps: (maps / "a.map").unlink(), "there is no level's map in ")
        self.folder("a folder named as a map", lambda maps: (maps / "b.map").mkdir(), "b.map is not a regular file. Copy it again.")

    def other_maps(self):
        """Maps of another build of the game, and files that are no map of it.
        A length no map has is over the largest for its kind, or under the 0x800 bytes of the header. The largest is
        0x11800000 for kind 0, 0x5000000 for kind 1 and 0x20800000 for kind 4 (port/link/map_file.c).
        0x80000900 is negative when it is read as a signed number."""
        another, no_map = b"11081.07.04.30.0934.main", ".map has an invalid map header"
        self.folder("another build", unchanged, " and others) are of another build of the game (%s): "
                                                "" % another.decode(), build=another)
        self.map("one of another build", "a.map is of another build of the game (02.01.07.4998): this program loads only the "
                 "maps of build 02.09.27.09809", build=b"02.01.07.4998")
        longest = "1" * 31
        self.map("longest build", "a.map is of another build of the game (%s)" % longest, build=longest.encode())
        self.map("unterminated build", "a" + no_map, build=b"1" * 32)
        self.map("no build", "a" + no_map, build=b"\x07\x08")
        self.map("a build of letters", "a" + no_map, build=b"unknown")
        for name, line, forms in (
                ("missing marks", ".map has no recognizable Halo 2 map header", (dict(foot=b"none"), dict(head=b"none"))),
                ("another kind", no_map, (dict(version=7), dict(kind=9), dict(name=b"x" * 32))),
                ("lengths no map has", no_map, (dict(length=0x7fffffff), dict(length=0x20800200, kind=4),
                                                dict(length=0x5000200, kind=1), dict(length=0x400), dict(length=0x80000900)))):
            letters = "abcde"[:len(forms)]
            def change(maps, forms=forms, letters=letters):
                for letter, words in zip(letters, forms):
                    data_map(maps / (letter + ".map"), **words)
            self.folder(name, change, *(letter + line for letter in letters))

    def maps_not_whole(self):
        def many(maps):
            for name in ["MainMenu.map"] + ["m%02d.map" % i for i in range(40)]:
                data_map(maps / name, cut=0)
        self.map("cut", CUT_MAP, cut=0x800 + 60)
        self.map("short", "a.map has an incomplete map header. Copy it again. (Read 1000 of 2048 bytes.)", cut=1000)
        self.map("its end empty", "a.map ends in empty data. The copy may have stopped early. Copy it again. "
                 "(Last 4096 bytes are zero.)", extra=20000, empty=15000)
        self.map("empty behind its header", "a.map ends in empty data", extra=100, empty=100)
        cut = "has an incomplete map header. Copy it again. (Read 0 of 2048 bytes.)"
        self.folder("many", many, "MainMenu.map " + cut, *[cut] * 7, "and 33 more map files like these")

    def fonts_folder(self):
        def emptied(fonts):
            shutil.rmtree(fonts)
            fonts.mkdir()

        def filed(fonts):
            shutil.rmtree(fonts)
            fonts.write_text("a file")
        self.fonts("no fonts", shutil.rmtree, "the fonts folder is missing from")
        self.fonts("fonts empty", emptied, "is empty: the game has no text without its fonts")
        self.fonts("fonts a file", filed, "is a file, not the folder of the game's fonts")

    def font_files(self):
        def separators(fonts):
            (fonts / "font_table.txt").write_bytes(b" \tone-12\t\r\n two-13\0ignored")

        def tables(fonts):
            for t in range(2):
                (fonts / ("font_table_%d.txt" % t)).write_text("".join("f%d-%d\n" % (t, i) for i in range(12)))
        self.fonts("mixed separators and a zero in the table", separators)
        self.fonts("a font missing", lambda f: (f / "Two-13").unlink(), "the font two-13, which font_table.txt names, is missing")
        self.fonts("a font cut short", lambda f: (f / "Two-13").write_bytes(b"\0" * 100), "the font two-13 in ")
        self.fonts("a font of zeros", lambda f: data_font(f / "one-12", 0), "the font one-12 in ")
        self.fonts("no table", lambda f: (f / "font_table.txt").unlink(), "font_table.txt is missing from")
        self.fonts("an empty table", lambda f: (f / "font_table.txt").write_text(" \r\n"), "font_table.txt names no font in")
        self.fonts("many fonts missing", tables, *["is missing from"] * 8, "and 14 more fonts like these")

    def not_allowed(self):
        """What the account may not read (root may read everything)."""
        right = "may not be opened: your account has no right to read it"
        for name, part, wanted in (
                ("shut", "..", right), ("maps shut", ".", right), ("fonts shut", "fonts", right),
                ("a map shut", "a.map", "a.map cannot be read. Check read permissions. Copy it again. (Permission denied)"),
                ("a font shut", "fonts/Two-13", "the font two-13 in ")) if os.getuid() else ():
            self.folder(name, lambda maps, part=part: Path(os.path.normpath(maps / part)).chmod(0), wanted)


def data_remove(ddir):
    """Deletes the data check's folders, those with no right to them too."""
    for dirpath, names, files in os.walk(ddir) if ddir.exists() else ():
        for n in names:
            os.chmod(os.path.join(dirpath, n), 0o755)
    shutil.rmtree(ddir, ignore_errors=True)


def source_enum(text, name):
    """The values of an enumeration in the game's source, by name; each is one more than the one before or a plain number."""
    body = re.sub(r"/\*.*?\*/", "", re.search(r"enum %s\s*\{(.*?)\};" % name, text, re.S).group(1), flags=re.S)
    values, value = {}, -1
    for member in filter(None, (part.strip() for part in body.split(","))):
        member, _, given = member.partition(" = ")
        value = int(given, 0) if given else value + 1
        values[member] = value
    return values


def data_names_agree():
    """Check that the files of LOOKS and map_file.c agree with the game's source. Compare the build, the largest file of each
    type of map, the header's version, the fonts' version, and the shared files that a map needs, with their places in the
    header. Also check that start.cpp has the game's own test for when it gives a map up. Return a list of what differs."""
    def text(name):
        return (ROOT / source_tree.path_of(name)).read_text(errors="replace")
    wrong = []
    ours = "".join((ROOT / name).read_text(errors="replace") for name in LOOKS + ["port/link/map_file.c"])
    builds = re.search(r"g_version_compatibility_table\[(\d+)\] =\s*\{(.*?)\n\};", text("version_compatibility.cpp"), re.S)
    build = re.search(r'g_game_state_build_version\[\] = "([^"]+)"', text("version_compatibility.cpp"))
    said = re.search(r'game_build\[\] = "([^"]+)"', ours)
    if not builds or builds.group(1) != "1" or "g_game_state_build_version" not in builds.group(2) or not build or not said or \
            said.group(1) != build.group(1) or DATA_BUILD.decode() != build.group(1):
        wrong.append("the builds the game loads")
    header = text("map_tags_and_load_progress.h")
    types = source_enum(text("map_types.h"), "e_map_type")
    size_limits = text("cache_file_size_limits.h")
    unit = re.search(r"k_bytes_per_megabyte = (0x[0-9a-f]+)", size_limits)
    megabyte = int(unit.group(1), 0) if unit else 0
    limits = {k: int(v) * megabyte for k, v in
              re.findall(r"(k_maximum_\w+_map_size) = (\d+) \* k_bytes_per_megabyte\b", size_limits)}
    sizes = {types[k]: limits[v] for k, v in re.findall(r"case (_map_type_\w+):\s*result = (\w+);",
                                                        text("cache_file_size_limits.cpp"))}
    said = re.search(r"largest\[\] = \{([^}]*)\}", ours)
    if not sizes or not said or [int(x, 16) for x in said.group(1).split(",")] != [sizes[k] for k in sorted(sizes)] or \
            sorted(sizes) != list(range(len(sizes))):
        wrong.append("the largest file of each type of map")
    verify = text("map_tags_and_load_progress.cpp")
    if "bool cache_header_verify(" not in verify or "header->version == k_cache_header_version)" not in verify or \
            "k_cache_header_version = 8 " not in header or \
            "cache_header_verify" not in ours or "MAP_VERSION = 8," not in ours:
        wrong.append("the header's check")
    if "k_font_header_version 0xf0000001" not in text("font_loading.cpp") or \
            "FONT_VERSION 0xf0000001ul" not in ours:
        wrong.append("the fonts' version")
    # A map's shared files: their places in the header, and which file each one is. A shared file's e_map_dependency
    # is its e_map_type less 2. Its slot is another number.
    view = text("cache_copy_globals.h")
    places = [re.search(r"\b%s = (0x[0-9a-f]+)" % name, ours) for name in ("NEEDS_PLACE", "MADE_PLACE", "NEEDED_PLACE")]
    needs, made, times = [int(m.group(1), 16) if m else 0 for m in places]
    copies = text("cache_file_slots.cpp")
    slot = source_enum(text("cache_file_slots.h"), "e_cache_file_slot")
    shared = source_enum(text("cache_file_slots.h"), "e_map_dependency")
    slots = [(shared[k], slot[v]) for k, v in re.findall(r"case (_map_dependency_\w+):\s*result = (\w+);", copies)]
    named = re.findall(r'\{"(\w+)\.map", "', ours)
    kinds = {slot[k]: limits[v] for k, v in re.findall(r"\{(\w+), \1, (k_maximum_\w+)\}", copies)}
    if shared["k_map_dependency_count"] != 3 or not re.search(
            r"0x%x - 0x[0-9a-f]+\];\s*bool dependencies_required\[k_map_dependency_count\];\s*byte \w+;\s*"
            r"FILETIME source_time;\s*FILETIME dependency_times\[k_map_dependency_count\];" % needs, view) or \
            (made, times) != (needs + 4, needs + 12) or \
            slots != [(0, 2), (1, 0), (2, 1)] or named != ["mainmenu", "shared", "single_player_shared"] or \
            [kinds.get(place) for _, place in slots] != [sizes.get(kind) for kind in (2, 3, 4)]:
        wrong.append("the shared files a map goes with")
    limit = re.compile(r"\w->failure_count >= k_maximum_map_copy_failures\b")
    start = (ROOT / "port/link/start.cpp").read_text()
    if '#include "cache_copy_requests.h"' not in start or not limit.search(start) or \
            not limit.search(text("cache_copy_requests.cpp")) or \
            not re.search(r"k_maximum_map_copy_failures\s*=\s*\d+", text("cache_copy_requests.h")):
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
    """Check which of the runtime's calls for the player each line goes to.
    With the calls linked, the first line goes to port_host_player_say, the one with the message window. Each other line
    goes to port_host_player_note. Both get the speaker apart from the text.
    Without them (the header there, player.c not linked) the lines go to the standard error whole.
    The program is built in a small tree of its own, since data_looks.c asks for the header.
    Return a list of what is wrong."""
    tree = ddir / "player"
    for folder in ("port/link", "port/runtime"):
        (tree / folder).mkdir(parents=True)
    for file in [*LOOKS, "port/link/data_looks.h", "port/link/map_file.h", "port/runtime/host_paths.h", "port/runtime/host_settings.h",
                 "port/runtime/disc_files.h", "port/runtime/disc_image.h", *READERS]:
        shutil.copy(ROOT / file, tree / file)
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
        q = subprocess.run([f for f in base if f != "-c"] + ["-I.", "-Wl,--wrap=__clock_gettime64", "-o", image.name,
                           *LOOKS, *READERS, "host.c"] + files, cwd=str(tree), capture_output=True, text=True)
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


class DataProgram:
    """The look at the start in a small program (DATA_HOST), whose folders are made up in this one; cases, [(a folder's name,
    the setting that names it, the lines it must get)]."""

    def __init__(self, link, folder, compiler):
        self.link, self.folder, self.image = link, folder, folder / "data.elf"
        data_remove(folder)
        folder.mkdir(parents=True)
        (folder / "data-host.c").write_text(DATA_HOST)
        self.command = link.folder_c_command("port/link") or (
            (["gcc", "-m32"] if compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]) + link.PORT_C_FLAGS)
        q = link.run([f for f in self.command if f != "-c"] + ["-I.", "-Wl,--wrap=__clock_gettime64", "-o", rel(self.image),
                                                              *LOOKS, *READERS, rel(folder / "data-host.c")])
        if q.returncode:
            raise SystemExit("data: the program does not build: %s" % q.stderr[-500:])
        self.settings = dict(test_settings.fresh(), PORT_TEST_ROOT=str(folder / "root"))
        self.cases = DataCases(folder).cases
        self.named = dict((name, setting) for name, setting, _ in self.cases)
        self.wanted = dict((name, wanted) for name, _, wanted in self.cases)

    def started(self, setting, wanted, **more):
        """Return what is wrong with a start on the folder that the setting names, or an empty string."""
        env = dict(self.settings, **more, **({} if setting is None else {"HALO2_PORT_DRIVE_D": str(setting)}))
        ran = subprocess.run([str(self.image)], capture_output=True, env=env, timeout=30, stdin=subprocess.DEVNULL)
        status, words = ran.returncode, ran.stdout
        if "HALO2_PORT_DATA_CHECK" in more:
            # the look alone: main does not run, and the status says whether there was a line
            if words or status != bool(wanted):
                return "with HALO2_PORT_DATA_CHECK: exit %s, %r" % (status, words)
            status, words = 0, b"main ran\n"
        return data_line_faults(self.link, wanted, status, words, ran.stderr)

    def faults(self, what, setting, wanted, **more):
        """[what, with the faults] of a start and of the look alone, or []."""
        found = self.started(setting, wanted, **more) or self.started(setting, wanted, HALO2_PORT_DATA_CHECK="1", **more)
        return ["%s: %s" % (what, found)] if found else []


def slow_folder_faults(program):
    """Check the look at a folder whose files come slowly. Return a list of what is wrong.
    data_folder.c ends the look when more than 20 s have passed and files are left (LOOK_SECONDS).
    At 30 s between two readings of the clock it ends after the first of the four maps. At 6 s only the last map
    passes the 20 s, so there is no line."""
    faults = []
    for seconds, wanted in (("30", ["only 1 of the 4 map files were looked at: they come slowly (30 s so far)"]), ("6", [])):
        found = program.started(program.named["whole"], wanted, PORT_TEST_SLOW=seconds)
        faults += ["%s s for each file: %s" % (seconds, found)] if found else []
    return faults


def executable_faults(program):
    """Check the lines on the game's executable for each answer of its loader. Return a list of what is wrong.
    PORT_TEST_VALUES gives the answer: 1 no file, 2 it cannot be opened, 3 it is not one the loader can read.
    The line also comes beside a fault of the maps. With no maps folder it does not come."""
    stops, faults = "The menus work without it, and the game stops as a level or a match begins.", []
    for answer, folder, named, wanted in (
            ("1", "whole", None, ["default.xbe, is not beside the maps folder. " + stops]),
            ("1", "whole", "/no such/game.xbe", ["there is no file [/no such/game.xbe], which HALO2_PORT_XBE names"]),
            ("1", "whole", "", ["there is no file [], which HALO2_PORT_XBE names"]),
            ("2", "whole", None, ["the game's executable, default.xbe, cannot be opened. " + stops]),
            ("2", "whole", "/shut.xbe", ["the game's executable, /shut.xbe, cannot be opened. "]),
            ("3", "whole", None, ["the game's executable, default.xbe, is not one this program can read"]),
            ("3", "whole", "/other.xbe", ["the game's executable, /other.xbe, is not one this program can read"]),
            ("1", "cut", None, program.wanted["cut"] + ["is not beside the maps folder"]),
            ("1", "no maps", None, program.wanted["no maps"])):
        more = dict(PORT_TEST_VALUES=answer, **({} if named is None else {"HALO2_PORT_XBE": named}))
        faults += program.faults("the executable, answer %s, %s, named %s" % (answer, folder, named), program.named[folder], wanted, **more)
    return faults


def check_data(link, out, compiler):
    """The lines at the start (port/link/data_folder.c), on folders made up here."""
    folder = out / "data"
    program = DataProgram(link, folder, compiler)
    faults = data_names_agree()
    for name, setting, wanted in program.cases:
        faults += program.faults(name, setting, wanted)
    faults += slow_folder_faults(program) + executable_faults(program)
    if (folder / "nowhere").exists():
        faults.append("the folder that is not there was made")
    if not set(LOOKS) <= set(link.port_link_files()):
        faults.append("the link does not take the files")
    faults += data_lines_at_once(link, program.image, program.named["cut"], program.settings, folder)
    faults += data_player(link, program.command, program.cases, program.settings, folder)
    data_remove(folder)
    return verdict("data", faults, "%d folders, each with its lines and main run, and with HALO2_PORT_DATA_CHECK the lines and no "
                   "main; files that come slowly; the game's executable not there, not to be opened, not the right one, beside "
                   "the maps folder or named by its setting; the build, the sizes and the versions as the game's source has them; "
                   "the first line for a message window and the others for the log; printed while the run goes, from the Linux "
                   "run's pipe and a Windows run's file" % len(program.cases))


def windows_path(path):
    """A host path as Wine's drive Z: names it."""
    return "Z:" + str(path).replace("/", "\\")


class WindowsStarts:
    """Starts of a program under Wine, all from one batch file, so that Wine is begun once. Each leaves its output, its errors and
    its status in files of its own."""

    def __init__(self, folder):
        self.folder, self.lines, self.count = folder, ["@echo off"], 0

    def add(self, command, setting=None, look=False):
        """A start with HALO2_PORT_DRIVE_D set as a player types it (None: not set), and with HALO2_PORT_DATA_CHECK for the look
        alone; its number."""
        at = windows_path(self.folder / ("start%d" % self.count))
        self.lines += ["setlocal", "set HALO2_PORT_DRIVE_D=" + setting if setting else "rem"] + ["set HALO2_PORT_DATA_CHECK=1"] * look + [
            '%s > "%s.out" 2> "%s.err" < nul' % (command, at, at), 'echo %%errorlevel%% > "%s.status"' % at, "endlocal"]
        self.count += 1
        return self.count - 1

    def run(self, wine):
        """Runs them all. Wine is waited for, never stopped: every program here ends by itself."""
        batch = self.folder / "starts.bat"
        batch.write_bytes(("\r\n".join(self.lines) + "\r\n").encode("ascii"))
        env = dict((k, v) for k, v in test_settings.fresh(windows=True).items() if k not in ("DISPLAY", "WAYLAND_DISPLAY"))
        env.update(WINEDEBUG="-all", PORT_TEST_ROOT=windows_path(self.folder / "root"))
        subprocess.run([wine, "cmd", "/c", windows_path(batch)], cwd=ROOT, env=env, stdin=subprocess.DEVNULL,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def result(self, number):
        """(status, output, errors) of a start, -1 where it left no status."""
        files = [self.folder / ("start%d%s" % (number, end)) for end in (".status", ".out", ".err")]
        status, output, errors = (f.read_bytes().replace(b"\r", b"") if f.exists() else b"" for f in files)
        return int(status.strip() or b"-1"), output, errors


def windows_data_program(link, probe, tools, dlls, folder):
    """Build the look, data_host_test.c and the runtime's host layer as a Windows program in folder, and return its path.
    It is linked with msvcrt.dll, the older C library. A step that fails raises SystemExit."""
    runtime, host, program = probe.load_runtime_test(), folder / "data-host.c", folder / "data.exe"
    host.write_text(DATA_HOST)

    def run(command):
        return link.run([str(word) for word in command])
    objects = []
    for command, file in [*((probe.WINDOWS_PORT_CC, file) for file in LOOKS + READERS),
                          (probe.WINDOWS_PORT_CC, rel(host))] + \
            [(runtime.WINDOWS_CC, "port/runtime/" + name) for name in runtime.WINDOWS_HOST_LAYER]:
        objects.append(folder / (Path(file).stem + ".obj"))
        p = run(list(command) + ["-w", "-I.", "-c", file, "-o", objects[-1]])
        if p.returncode:
            raise SystemExit("%s does not compile for Windows: %s" % (file, p.stderr[-500:]))
    starts, bad = probe.windows_start_objects(folder, run)
    c_libraries = probe.windows_import_libraries(tools, dlls, folder, run)
    if not starts or "msvcrt" not in c_libraries:
        raise SystemExit("no start-up (%s) or no msvcrt.dll" % bad)
    system = probe.windows_decorated_libraries(tools, dlls, folder, run, objects + list(starts.values()))[0]
    p = run([tools["lld"]] + probe.WINDOWS_LINK_FLAGS + ["/ENTRY:" + runtime.WINDOWS_ENTRY, "/OUT:%s" % program] + objects +
            [starts["start"], starts["msvcrt"], c_libraries["msvcrt"][0]] + list(system))
    if p.returncode or not program.exists():
        raise SystemExit("the program does not link: %s" % (p.stdout + p.stderr)[-500:])
    return program


class WindowsDataFolders:
    """The folders a Windows program is started with."""

    def __init__(self, ddir):
        self.whole, _ = data_folder(ddir, "whole (1)")
        self.other, _ = data_folder(ddir, "other", build=b"02.01.07.4998")
        self.faulty, maps = data_folder(ddir, "faulty")
        (maps / "fonts" / "Two-13").unlink()
        data_map(maps / "a.map", extra=9000, empty=8000)
        disc, maps = data_folder(ddir, "disc", "disc")
        (maps / "MainMenu.map").unlink()
        self.maps_itself, self.bare, self.nowhere = disc / "disc", ddir / "bare", ddir / "nowhere"
        self.bare.mkdir()
        # Nest folders until the Windows name has at least 960 characters. The line that names it is then longer than
        # 1 KB, where fprintf cuts a line on Windows (SAY in data_looks.h).
        self.long = ddir / "long"
        while len(windows_path(self.long)) < 960:
            self.long = self.long / ("n" * min(100, 975 - len(windows_path(self.long))))
        self.long.mkdir(parents=True)

    def cases(self):
        """[(name, the setting as a player types it, what each line must hold, whether for the look alone)]"""
        w, whole = windows_path, windows_path(self.whole)
        both = ["the font two-13, which font_table.txt names, is missing from", "a.map ends in empty data"]
        return [("whole", whole, [], False), ("whole, the look alone", whole, [], True),
                ("none", None, ["none. " + WINDOWS_FOLDER], False),
                ("not there", w(self.nowhere), ["there is no folder %s. %s" % (w(self.nowhere), WINDOWS_FOLDER)], False),
                ("marks", '"%s"' % whole, ["Take it off; %s is there." % whole], False),
                ("a space", whole + " ", ["Take it off; %s is there." % whole], False),
                ("bare", w(self.bare), ["there is no maps folder in %s. " % w(self.bare)], False),
                ("maps itself", w(self.maps_itself),
                 ["is the maps folder itself. Start the game with halo2-port.exe and the folder it is in ("], False),
                ("another build", w(self.other), ["4 of the 4 map files ("], False),
                ("faulty", w(self.faulty), both, False), ("faulty, the look alone", w(self.faulty), both, True),
                ("a long name", w(self.long), ["there is no maps folder in %s. %s" % (w(self.long), WINDOWS_FOLDER)], False)]


def check_data_windows(link, probe, out):
    """The same lines from a Windows program under Wine with no display."""
    tools, dlls = probe.windows_tools(), probe.windows_dll_dir(argparse.Namespace(windows_dlls=None))
    wine, why_not = probe.wine_ready() if tools and dlls else (None, "no tools for a Windows link, or no DLLs")
    if not wine:
        return passed("data windows: skipped (%s)" % why_not)
    ddir = out / "data-windows"
    data_remove(ddir)
    (ddir / "build").mkdir(parents=True)
    program = windows_data_program(link, probe, tools, dlls, ddir / "build")
    folders, starts, faults = WindowsDataFolders(ddir), WindowsStarts(ddir), []
    cases = folders.cases()
    numbers = [starts.add('"%s"' % windows_path(program), setting, look) for _, setting, _, look in cases]
    starts.run(wine)
    for number, (name, setting, wanted, look) in zip(numbers, cases):
        status, output, errors = starts.result(number)
        if look:                    # main does not run: the program says its folder, and the status whether there was a line
            if output.decode() != setting + "\n" or status != bool(wanted):
                faults.append("%s: status %d, %r" % (name, status, output))
            status, output = 0, b"main ran\n"
        wrong = data_line_faults(link, wanted, status, output, errors)
        faults += ["%s: %s" % (name, wrong)] if wrong else []
    data_remove(ddir)
    return verdict("data windows", faults, "%d starts of a Windows program, each with its lines (marks and a space at the name's "
                   "end as a command prompt leaves them, a name of 960 characters in a whole line, the look alone with its "
                   "folder and status)" % len(cases))
