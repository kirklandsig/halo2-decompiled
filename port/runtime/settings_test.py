#!/usr/bin/env python3
"""port/runtime/settings_test.py: the port's settings agree with each other:
the table of all of them (settings_table.h), what the code reads, the page
that explains them (port/docs/settings.md), and the player's settings file as each program reads and writes it.

    python3 port/runtime/settings_test.py            # the checks: a second or two
    python3 port/runtime/settings_test.py --write    # the two tables in port/docs/settings.md, made anew from settings_table.h
    python3 port/runtime/settings_test.py --file     # the settings file the game writes at its first start

**What the code reads.** A setting is an environment variable whose name
begins with one of BEGINNINGS. The code reads one where its name stands as a
text of its own in a C file (outside a comment), where a script expands it, or
where a Python program asks the environment for it. What only sets one (a test,
a program that starts the game) does not count, and neither does a test
program's own reading. Each must be in the table or stand in the page,
under a group that names a folder whose code reads it; the tests' own names (TESTS_OWN) need neither. The
other way round, each name in the table must be read by something, and each
name that the page adds by one of the folders its group names.

**What a player may set.** The settings file is for what a PC needs to be told
and the console did not, and for the few choices that settings_table.h names.
PLAYERS has the names that may stand in it, a second time, so that nothing gets
into the player's file by a line put into the wrong group.

**The settings file.** cases() has files as players and editors write them, with
what each has to give. The Python reader (settings.py) and the one in play.sh
and check-pc.sh are held against them here; port/runtime/test.py has the game's
own (settings.c) read the same files, on Linux and as a Windows program, and
holds the file it writes against file_text below.

Begin at check(), which runs all of this but the game's own runs. Those are
started by port/runtime/test.py and windows_tests.py. For them output_checks.py
calls runs(), put_file(), program_for() and run_checks().

Exit status 0 when all of that holds, 1 when not, 2 for an option it does not
know."""

import collections
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import textwrap

PORT = pathlib.Path(__file__).resolve().parent.parent
sys.path[:0] = [str(PORT / "runtime"), str(PORT)]
import settings     # noqa: E402  (this folder's)
import test_programs    # noqa: E402  (port/test_programs.py)
import test_tools       # noqa: E402  (this folder's)

BEGINNINGS = r"(?:HALO2_PORT|PORT_ONLINE|PORT_PC_CHECK)_"
NAME = re.compile(BEGINNINGS + r"[A-Z0-9_]*[A-Z0-9]")
# names for one test program each, explained where they are used
TESTS_OWN = ("HALO2_PORT_TEST_",)
# all a player's settings file may have: the player's files, a window or the full screen, the wide picture (a setting of
# the console's own), how the picture lies in the window, full detail in split screen, simpler models for one player,
# which card, sound device, gamepad and network, the mouse, the keys, aiming by tilting a phone, how many play a
# campaign on one screen, the log. Whatever else changes the picture, the sound or the play is not among them
PLAYERS = {"HALO2_PORT_" + name for name in (
    "DRIVE_D COPY_IMAGE CONTENT XBE ROOT DRIVE_U DRIVE_Z WINDOW_FULLSCREEN WIDESCREEN WINDOW_FIT SPLIT_SCREEN_DETAIL MODEL_DETAIL "
    "GRAPHICS VULKAN_DEVICE VULKAN_LIGHT SOUND_OUTPUT SOUND_ALSA_DEVICE WINDOW_MOUSE WINDOW_MOUSE_ZOOM WINDOW_MOUSE_AIM "
    "WINDOW_FULLSCREEN_KEY LOOK_KEY WINDOW_MAP WINDOW_MAP_FILE WINDOW_MENU_MAP WINDOW_PLAYER GAMEPADS GAMEPAD_SWAP_XY GAMEPAD_KIND "
    "GAMEPAD_MAP GAMEPAD_MAP_FILE TILT_AIM "
    "TILT_AIM_SPEED TILT_AIM_INVERT_HORIZONTAL TILT_AIM_INVERT_VERTICAL CAMPAIGN_PLAYERS LOG LOG_MB").split()} | {
        "PORT_ONLINE_HEADSET", "PORT_ONLINE_HEADSET_MICROPHONE", "PORT_ONLINE_HEADSET_EARPIECE", "PORT_ONLINE_ADDRESS",
        "PORT_ONLINE_BROADCAST"}
# PAGE: the page with every setting, as a path below port/. TABLES: the headings on it that have a table made from
# settings_table.h, each with True for the player's settings and False for the variables
PAGE = pathlib.PurePath("docs/settings.md")
TABLES = (("## The player's settings", True), ("## Variables for work on the port", False))
GROUP = re.compile(r"\| \*\*.*\(((?:`\w+/`(?:, )?)+)\)\*\* \|")      # (a table's row that names the folders of those below it)

# what finds the settings that a file's code reads, by the file's suffix. The end of the Python pattern leaves out
# env["NAME"] = value, which sets one
READS = {
    ".c": re.compile(r'"(%s[A-Z0-9_]+)(?:%%c)?"' % BEGINNINGS),   # not a bare beginning, which code compares names with
    ".sh": re.compile(r"\$\{?(%s[A-Z0-9_]+)" % BEGINNINGS),
    ".py": re.compile(r"""\benv(?:iron)?(?:\.get\(|\[|\.pop\()\s*["'](%s[A-Z0-9_]+)["'](?!\]\s*=[^=])""" % BEGINNINGS),
}
# a Python program that has the name in a constant: the constant, then its use
CONSTANT = re.compile(r"""^([A-Z_]+) = ["'](%s[A-Z0-9_]+)["']""" % BEGINNINGS, re.M)
CONSTANT_READ = re.compile(r"\benv(?:iron)?(?:\.get\(|\[|\.pop\()\s*([A-Z_]+)\b(?!\]\s*=[^=])")
READS[".h"] = READS[".cpp"] = READS[".c"]
# a comment of a C file, or a text in quotes (group 1), so that a // inside a text begins no comment
COMMENT = re.compile(r'//[^\n]*|/\*.*?\*/|("(?:\\.|[^"\\\n])*")', re.S)


def one_name(name):
    """the name as it is, or HALO2_PORT_DRIVE_X for the setting of any drive: paths.c reads them all in one place, with
    the drive's letter put at the end"""
    return re.sub(r"^(HALO2_PORT_DRIVE_)[A-Z]?$", r"\1X", name)


def is_test(path):
    """a test's file, or a helper of one: what it reads is its own"""
    if any(folder in ("test", "tests") or folder.endswith(("_test", "_tests")) for folder in path.parts[:-1]):
        return True
    return re.search(r"(^|_)test(_|\.|s\.)|^strict_system\.", path.name) is not None


def code_of(text):
    """a C file's text without its comments"""
    return COMMENT.sub(lambda m: m.group(1) or " ", text)


def read_names(files):
    """{name: the folders whose code reads it}"""
    names = collections.defaultdict(set)
    for path, text in files:
        if path.suffix not in READS or is_test(path) or path.name == settings.TABLE.name:
            continue
        if path.suffix in (".c", ".h", ".cpp"):
            text = code_of(text)
        found = READS[path.suffix].findall(text)
        if path.suffix == ".py":
            used = set(CONSTANT_READ.findall(text))
            found += [name for constant, name in CONSTANT.findall(text) if constant in used]
        for name in found:
            names[one_name(name)].add(path.parts[0] if len(path.parts) > 1 else "")
    return names


def page_part(page, heading):
    """(where the first table under a heading begins, where it ends); (0, 0) with none before the next heading"""
    at, start, under = 0, None, False
    for line in page.splitlines(True):
        if start is not None and not line.startswith("|"):
            return start, at
        if line.startswith("#"):
            under = line.rstrip("\n") == heading
        elif under and start is None and line.startswith("|"):
            start = at
        at += len(line)
    return (0, 0) if start is None else (start, at)


def page_table(groups, players):
    """a table of the page, from settings_table.h's: the player's settings, or all the others"""
    lines = ["| %s | Values, and what they do | By itself |" % ("Setting" if players else "Variable"), "| --- | --- | --- |"]
    for title, folders, in_file, rows in groups:
        if in_file != players:
            continue
        lines.append("| **%s (%s)** | | |" % (title, ", ".join("`%s/`" % folder for folder in folders.split(", "))))
        for words, row in rows:
            usual = [setting.usual for setting in row]
            if len(set(usual)) == 1:
                usual = usual[:1]
            lines.append("| %s | %s | %s |" % (", ".join("`%s`" % setting.name for setting in row), words, ", ".join(
                "`%s`" % value if value else "-" for value in usual) if any(usual) else ""))
    return "\n".join(lines) + "\n"


def said_by_folder(page):
    """{folder: the names that the page's rows have under a group with that folder}"""
    said, folders = collections.defaultdict(set), ()
    for line in page.splitlines():
        group = GROUP.match(line)
        if group or not line.startswith("|"):
            folders = re.findall(r"`(\w+)/`", group.group(1)) if group else ()
        for folder in folders:
            said[folder].update(one_name(name) for name in NAME.findall(line.split("|")[1]))
    return said


def list_mark(groups):
    """the line that marks the list of settings a file may have. Its number is the 32-bit FNV-1a hash of their names, as
    port_settings_list (settings_written.h) makes it"""
    number = 2166136261
    for name, setting in settings.known(groups).items():
        for letter in (name + " ").encode() if setting.in_file else b"":
            number = (number ^ letter) * 16777619 & 0xffffffff
    return "# (the game's own mark, for a newer version: list %08x)" % number


def put_settings(groups, has=()):
    """the lines of every setting that HAS lacks, with its group and its words"""
    lines = []
    for title, _, in_file, rows in groups:
        named = False
        for words, row in rows if in_file else ():
            row = [setting for setting in row if setting.name not in has]
            if row and not named:
                lines += ["", "", "# ---- %s ----" % title]
                named = True
            if row:
                lines += [""] + remark(words) + ["#%s =%s" % (setting.name, setting.usual and " " + setting.usual) for setting in row]
    return lines


def remark(words):
    """the words as lines of comment, 78 columns wide with the "# ", as port_remark (settings.c) wraps them"""
    return ["# " + line for line in textwrap.wrap(words.replace("`", ""), 76, break_long_words=False, break_on_hyphens=False)]


def file_text(groups):
    """the settings file of a first start: its head as settings_written.h has it, then every setting"""
    source = (PORT / "runtime" / "settings_written.h").read_text()
    head = re.search(r"port_settings_head\[\] = \{\n(.*?)\n\};", source, re.S).group(1)
    lines = []
    for text in re.findall(r'((?:"(?:\\.|[^"\\])*"\s*)+),', head + ","):
        words = "".join(re.findall(r'"((?:\\.|[^"\\])*)"', text))
        lines += remark(words) if words else ["#"]
    return "\n".join(lines + put_settings(groups) + ["", list_mark(groups), ""])


def faults(files, groups, players=PLAYERS):
    """what is wrong, a line each; FILES: (path below port/, text)"""
    files = list(files)
    read, known = read_names(files), settings.known(groups)
    offered = {one_name(name) for name in known}
    page = "".join(text for path, text in files if path == PAGE)
    said = said_by_folder(page)
    found = []
    for name, folders in sorted(read.items()):
        if not name.startswith(TESTS_OWN) and name not in offered and not any(name in said.get(folder, ()) for folder in folders):
            found.append("%s is read in port/%s, and neither settings_table.h has it nor port/%s under that folder" % (
                name, ", port/".join(sorted(folders)), PAGE))
    added = {name: {folder for folder in said if name in said[folder]} for names in said.values() for name in names - offered}
    found += ["%s stands in port/%s and none of the folders its group names reads it" % (name, PAGE)
              for name, folders in sorted(added.items()) if not folders & read.get(name, set())]
    found += ["%s has a line in settings_table.h and nothing reads it" % name for name, setting in sorted(known.items())
              if one_name(name) not in read]
    found += ["%s has the value %s by itself, which is none it takes" % (name, setting.usual) for name, setting in known.items()
              if setting.usual and not settings.takes(setting.takes, setting.usual)]
    found += ["%s stands among the settings of the player's file, which are for what a PC needs alone (PLAYERS)" % name
              for name, setting in known.items() if setting.in_file and name not in players]
    found += ["%s takes %s, a form that the game's reader of the player's file does not know (settings_values.h, port_part_takes)" % (name, form)
              for name, setting in known.items() if setting.in_file for form in setting.takes.split("|")
              if ".." in form and not WHOLE_RANGE.fullmatch(form)]
    kinds = [in_file for _, _, in_file, _ in groups]
    if kinds != sorted(kinds, reverse=True):
        found.append("the groups of the player's file do not come first in settings_table.h")
    for heading, own in TABLES:
        start, end = page_part(page, heading)
        if page[start:end] != page_table(groups, own):
            found.append("the table under \"%s\" in port/%s is not settings_table.h's: settings_test.py --write makes it anew" % (
                heading.strip("# "), PAGE))
    return found


def range_cases(groups):
    """a file for each of the player's settings that takes a range of numbers: both its ends, and what lies past them. One
    file for all of them would have more wrong lines than the program tells of one file"""
    made = []
    for name, setting in known_of_player(groups).items():
        lines, wrong = [], []
        for low, high in WHOLE_RANGE.findall(setting.takes):
            point = "." in low
            for value, good in ((str(float(high) + 1) if point else str(int(high) + 1), False), ("-1", False), ("1,5", False),
                                ("1.5.1", False), (".", False), ("1.5", point), (low, True), (high, True)):
                lines.append("%s = %s" % (name, value))
                wrong += [] if good else [len(lines)]
            made.append(Case("the ends of %s's range, and what lies past them" % name, "\n".join(lines).encode(), {name: high}, wrong))
    return made


def own_check():
    """tries faults() on small made-up trees, one in order and the others with
    a fault put in, to see that the check still looks. Gives the names of the
    trees on which it answers wrong; [] when it finds each fault, by its line,
    and nothing else. The names wanted below stand in the order in which
    faults() looks: what the code reads and nobody explains, what the page adds
    and no folder of its group reads, what the table has and nothing reads, then
    the values, the player's file and the page's tables. One name can have a
    line from several of these"""
    path = pathlib.PurePath
    code = '/* "HALO2_PORT_COMMENT" */ a = port_setting("HALO2_PORT_A"); b = "HALO2_PORT_DRIVE_%%c"; c = getenv("HALO2_PORT_%s"); // "HALO2_PORT_C"'
    more = [(path("x/y_test.c"), 'getenv("HALO2_PORT_OF_A_TEST")'), (path("x/z.c"), 'getenv("HALO2_PORT_TEST_MODE")'),
            (path("x/run.py"), 'S = "HALO2_PORT_SET"\nenv["HALO2_PORT_PUT"] = "1"\nenv[S] = "2"\n')]
    players = {"HALO2_PORT_A", "HALO2_PORT_DRIVE_U"}

    def groups_of(row, takes="0|1", usual="1", kind="GROUP_VARIABLES", first=""):
        return settings.table(first + 'GROUP("g", "x")\nROW("words")\nSETTING("HALO2_PORT_A", "*", "")\nSETTING("HALO2_PORT_DRIVE_U", "folder", "")\n'
                              '%s("h", "x")\nROW("words")\nSETTING("HALO2_PORT_%s", "%s", "%s")\n' % (kind, row, takes, usual))

    def faults_of_tree(row, name, more_of_page="", other=None, **more_of):
        """the first five words of each line that faults() gives for a made-up tree. ROW: the name in its table; NAME: the
        one its code reads, both without HALO2_PORT_; MORE_OF_PAGE: what the page has after its two tables; OTHER: the
        groups the page's tables are made from, where they are not the tree's own; MORE_OF goes to groups_of"""
        groups = groups_of(row, **more_of)
        text = "".join("%s\nwords\n\n%s\nmore\n" % (heading, page_table(other or groups, own)) for heading, own in TABLES) + "## Next\n"
        return [" ".join(line.split()[:5]) for line in faults([(PAGE, text + more_of_page), (path("x/a.c"), code % name),
                                                               (path("x/README.md"), "`HALO2_PORT_%s`" % name)] + more, groups, players)]

    names = lambda found: [line.split()[0] for line in found]
    return [what for what, good in (
        ("a tree in order", faults_of_tree("B", "B") == []),
        ("a name read only in a test folder", not read_names([
            (path("android/app/test/game.c"), '"HALO2_PORT_ONLY_HERE"'),
            (path("x/tests/helpers/run.py"), 'env.get("HALO2_PORT_ONLY_THERE")'),
            (path("x/folder_tests/run.sh"), '$HALO2_PORT_ONLY_IN_SHELL')])),
        ("a name in the page, under its folder",
         names(faults_of_tree("A2", "B", "| **t (`y/`, `x/`)** | |\n| `HALO2_PORT_B` | |\n")) == ["HALO2_PORT_A2"]),
        ("a name in the page, under another folder", names(faults_of_tree("A2", "B", "| **t (`y/`)** | |\n| `HALO2_PORT_B` | |\n")) ==
         ["HALO2_PORT_B", "HALO2_PORT_B", "HALO2_PORT_A2"]),
        ("a name in the page that nothing reads",
         names(faults_of_tree("B", "B", "| **t (`x/`)** | |\n| `HALO2_PORT_GONE` | |\n")) == ["HALO2_PORT_GONE"]),
        ("a name nobody explains", names(faults_of_tree("B", "D")) == ["HALO2_PORT_D", "HALO2_PORT_B"]),
        ("a value by itself that the setting does not take", names(faults_of_tree("B", "B", usual="2")) == ["HALO2_PORT_B"]),
        ("a player's setting whose values the game's reader does not know",
         names(faults_of_tree("DRIVE_Z", "DRIVE_Z", takes="1..", kind="GROUP")) == ["HALO2_PORT_DRIVE_Z"] * 2),
        ("a variable in the player's file", names(faults_of_tree("B", "B", kind="GROUP")) == ["HALO2_PORT_B"]),
        ("a player's group after the others",
         faults_of_tree("B", "B", first='GROUP_VARIABLES("f", "x")\n') == ["the groups of the player's"]),
        ("a page with other tables",
         faults_of_tree("B", "B", other=groups_of("B", usual="0")) == ["the table under \"Variables for"] and
         faults_of_tree("B", "B", other=settings.table(
             'GROUP("g", "x")\nGROUP_VARIABLES("h", "x")\nROW("words")\nSETTING("HALO2_PORT_B", "0|1", "1")\n')) ==
         ["the table under \"The player's"])) if not good]


# ---- the settings file ----

class Case:
    """a settings file and what a program has to make of it. Each case has a folder of its own.

    WHAT    the case in words, for the messages
    DATA    the file's bytes; None: there is no file
    WANT    the values that come from the file; ROOT/ at the start of one is explained at wanted()
    WRONG   the numbers of the lines it cannot use, or [None] where they are more than the 20 that the game says
    GIVEN   the environment
    SEEN    the values that come from the environment
    NAMED   the file's path in the case's folder, where it is not the usual one
    MODE    for a run of the game alone: how it writes the file (settings_file_test.cpp has the modes)
    AFTER   for a run of the game alone: the file it leaves; "same" or None: the one it was given
    TELLS   words of the one line about the whole file, "" for any words; None: there is no such line
    SHUT    "file": nobody may read the file; "folder": nobody may write into its folder; "folder in its place": a folder
            lies where the file should be
    ROOM    how many bytes long a file may grow (for a full disk)
    SAID    true where an earlier start has said the lines that cannot be used, so that this one says none
    BESIDE  the bytes of a settings file beside the program, which then lies in a folder of its own
    MOVES   the folder in the case's own that the file moves the saves to, where no second settings file may appear"""

    def __init__(self, what, data=None, want=None, wrong=(), given=None, seen=None, named=None, mode=None, after=None,
                 tells=None, shut=None, room=None, said=False, beside=None, moves=None):
        self.what, self.data, self.want, self.wrong = what, data, want or {}, list(wrong)
        self.tells, self.shut, self.room, self.said, self.beside = tells, shut, room, said, beside
        self.given, self.seen, self.named = given or {}, seen or {}, named
        self.mode, self.after, self.moves = mode, after, moves


PROGRAM_FOLDER = "program"     # a program's own, in the folder of its case
LETTERS = "\u0418\u0433\u0440\u044b \u4e2d \u00e9 \U0001f3ae"     # Cyrillic, Chinese, an accent, a letter of 32 bits
MIXED = """\
# a player's file
HALO2_PORT_LOG_MB = 3
  HALO2_PORT_WINDOW_FULLSCREEN=1 \t
\tHALO2_PORT_WINDOW_PLAYER\t=\tfirst
HALO2_PORT_WINDOW_MENU_MAP = a:f, b:q
HALO2_PORT_WINDOW_MAP =   two  words = and a # sign  \t
HALO2_PORT_VULKAN_DEVICE = " my card "
HALO2_PORT_SOUND_ALSA_DEVICE = 'plug:"x"'
HALO2_PORT_WINDOW_FULLSCREEN_KEY = "f10
HALO2_PORT_GRAPHICS = vulkan
HALO2_PORT_GRAPHICS = software
HALO2_PORT_GAMEPAD_SWAP_XY = 1
HALO2_PORT_GAMEPAD_SWAP_XY =
#HALO2_PORT_LOG = 0
 # HALO2_PORT_SOUND_OUTPUT = alsa

PORT_ONLINE_HEADSET = 0,1
PORT_ONLINE_HEADSET_MICROPHONE = host
PORT_ONLINE_ADDRESS = 192.0.2.7
PORT_ONLINE_BROADCAST = 192.0.2.11 ,192.0.2.12,\t203.0.113.11"""
MIXED_WANT = {"HALO2_PORT_LOG_MB": "3", "HALO2_PORT_WINDOW_FULLSCREEN": "1", "HALO2_PORT_WINDOW_PLAYER": "first",
              "HALO2_PORT_WINDOW_MENU_MAP": "a:f, b:q",
              "HALO2_PORT_WINDOW_MAP": "two  words = and a # sign", "HALO2_PORT_VULKAN_DEVICE": " my card ",
              "HALO2_PORT_SOUND_ALSA_DEVICE": 'plug:"x"', "HALO2_PORT_WINDOW_FULLSCREEN_KEY": '"f10', "HALO2_PORT_GRAPHICS": "software",
              "PORT_ONLINE_HEADSET": "0,1", "PORT_ONLINE_HEADSET_MICROPHONE": "host", "PORT_ONLINE_ADDRESS": "192.0.2.7",
              "PORT_ONLINE_BROADCAST": "192.0.2.11 ,192.0.2.12,\t203.0.113.11"}
# each line of these but the first and the last is one that cannot be used
UNUSABLE = """\
HALO2_PORT_WINDOW_PLAYER = first
full screen please
HALO2_PORT_LOG_MB = 2001
HALO2_PORT_WINDOW_FULLSCREEN = 2
HALO2_PORT_WINDOWS_FULLSCREEN = 1
HALO2_PORT_GRAPHICS = card
set HALO2_PORT_LOG=0
HALO2_PORT_DATA_CHECK = 1
= 3
HALO2_PORT_LOG_MB = 1,5
HALO2_PORT_LOG_MB = -1
halo2_port_log = 0
HALO2_PORT_WINDOW_FULLSCREEN = 1 # full
HALO2_PORT_WINDOW_SCALE = 2
HALO2_PORT_RASTER_HALF = 1
HALO2_PORT_DRIVE_ = x
HALO2_PORT_LOG_MB = 99999999999999999999
HALO2_PORT_FILE_FIRST = HALO2_PORT_LOG
HALO2_PORT_GRAPHICS = Vulkan
HALO2_PORT_GAMEPAD_SWAP_XY = 1"""
ADDRESSES = """\
PORT_ONLINE_ADDRESS = 192.0.2
PORT_ONLINE_ADDRESS = 192.0.2.256
PORT_ONLINE_ADDRESS = 192.0.2.07
PORT_ONLINE_ADDRESS = 192.0.2.7.1
PORT_ONLINE_ADDRESS = 192.0.2.7:31000
PORT_ONLINE_ADDRESS = my other network
PORT_ONLINE_ADDRESS = 0.0.0.0
PORT_ONLINE_ADDRESS = "192.0.2.7 "
PORT_ONLINE_PORT_BASE = 30000
PORT_ONLINE_BROADCAST = off
PORT_ONLINE_BROADCAST = 192.0.2.11,
PORT_ONLINE_BROADCAST = 192.0.2.11 192.0.2.12
PORT_ONLINE_BROADCAST = 192.0.2.11,,192.0.2.12
PORT_ONLINE_BROADCAST = 192.0.2.11,192.0.2.300
PORT_ONLINE_BROADCAST = @MANY@
PORT_ONLINE_ADDRESS = off
PORT_ONLINE_BROADCAST = @SIXTEEN@"""
for mark, count in (("@MANY@", 17), ("@SIXTEEN@", 16)):
    ADDRESSES = ADDRESSES.replace(mark, ",".join("192.0.2.%d" % n for n in range(1, count + 1)))
UNUSABLE_WANT = {"HALO2_PORT_WINDOW_PLAYER": "first", "HALO2_PORT_GAMEPAD_SWAP_XY": "1"}
PATHS = """\
HALO2_PORT_DRIVE_U = @ROOT@/%s
HALO2_PORT_DRIVE_N = "@ROOT@/the maps"
HALO2_PORT_WINDOW_MAP_FILE = my keys/%s.txt
HALO2_PORT_GAMEPAD_MAP_FILE = "pads.txt"
""" % (LETTERS, LETTERS)
PATHS_WANT = {"HALO2_PORT_DRIVE_U": "ROOT/" + LETTERS, "HALO2_PORT_DRIVE_N": "ROOT/the maps",
              "HALO2_PORT_WINDOW_MAP_FILE": "ROOT/my keys/%s.txt" % LETTERS, "HALO2_PORT_GAMEPAD_MAP_FILE": "ROOT/pads.txt"}
# a file that moves the saves. MOVES_GIVEN says that a start file chose HALO2_PORT_ROOT, the folder the file lies in, as
# play.sh does where a folder named drives is beside it. So the file's line goes before that choice
MOVES = "HALO2_PORT_ROOT = elsewhere\nHALO2_PORT_LOG_MB = 3\n"
MOVES_WANT = {"HALO2_PORT_ROOT": "ROOT/elsewhere", "HALO2_PORT_LOG_MB": "3"}
MOVES_GIVEN = {"HALO2_PORT_FILE_FIRST": "HALO2_PORT_ROOT"}
crlf = lambda text: text.replace("\n", "\r\n")
# a range with both its ends, the one kind the game's reader knows
WHOLE_RANGE = re.compile(r"\b([0-9]+(?:\.[0-9]+)?)\.\.([0-9]+(?:\.[0-9]+)?)(?=\||$)")
# the tests' own programs set this one, so no file's word on it is seen
NOT_SEEN = "HALO2_PORT_GAMEPADS"


def known_of_player(groups):
    return {name: setting for name, setting in settings.known(groups).items() if setting.in_file}


def own_values(groups):
    """each of the player's settings with the value the game has by itself, as the first start writes it, and no # in front"""
    return {name: setting.usual for name, setting in known_of_player(groups).items() if setting.usual and name != NOT_SEEN}


def older_file(text):
    """a file as a version without some of the settings left it, with a line the player changed"""
    text = re.sub(r"# ---- The sound device .*?(?=# ---- )", "", text, flags=re.S)
    text = re.sub(r"\n#HALO2_PORT_WINDOW_FULLSCREEN_KEY.*", "", text).replace("#HALO2_PORT_LOG_MB = 8", "HALO2_PORT_LOG_MB = 4")
    return re.sub(r"list [0-9a-f]{8}\)", "list 00000001)", text)


def added(text, groups, line_end="\n"):
    """an older file's text after a start of this version: the settings it lacks at its end, and the new mark"""
    lacks = {name for name in settings.known(groups) if not re.search(r"\b%s\b" % name, text)}
    more = ["", "# ==== Added by another version of the game ===="] + put_settings(groups, set(settings.known(groups)) - lacks) + [
        "", list_mark(groups), ""]
    return text + ("" if text.endswith(("\r", "\n")) else line_end) + line_end.join(more)


def cases():
    groups = settings.table()
    first = file_text(groups)
    older, stale = older_file(first), first.replace("\n#HALO2_PORT_LOG = 1", "")
    return [
        Case("lines as a player writes them", MIXED.encode(), MIXED_WANT),
        Case("a key to report the middle pixel", b"HALO2_PORT_LOOK_KEY = f9\n", {"HALO2_PORT_LOOK_KEY": "f9"}),
        Case("slower mouse while zoomed", b"HALO2_PORT_WINDOW_MOUSE_ZOOM = 0.5\n", {"HALO2_PORT_WINDOW_MOUSE_ZOOM": "0.5"}),
        Case("simpler models for one player", b"HALO2_PORT_MODEL_DETAIL = three\n", {"HALO2_PORT_MODEL_DETAIL": "three"}),
        Case("the four-player look", b"HALO2_PORT_MODEL_DETAIL = four\n", {"HALO2_PORT_MODEL_DETAIL": "four"}),
        Case("a number instead of a model choice", b"HALO2_PORT_MODEL_DETAIL = 4\n", wrong=[1]),
        Case("a mark at the start and Windows's line ends", b"\xef\xbb\xbf" + crlf(MIXED).encode(), MIXED_WANT),
        Case("a mark right before a setting", b"\xef\xbb\xbfHALO2_PORT_LOG_MB = 3\r\n", {"HALO2_PORT_LOG_MB": "3"}),
        Case("an old Mac's line ends", MIXED.replace("\n", "\r").encode(), MIXED_WANT),
        Case("UTF-16, as some Windows editors save", b"\xff\xfe" + crlf(PATHS).encode("utf-16-le"), PATHS_WANT),
        Case("UTF-16 the other way round", b"\xfe\xff" + PATHS.encode("utf-16-be"), PATHS_WANT),
        Case("folders and files with spaces, marks and letters of other languages", PATHS.encode(), PATHS_WANT),
        Case("lines that cannot be used", UNUSABLE.encode(), UNUSABLE_WANT, range(2, 20)),
        Case("the same lines in a start of the program by itself, which has said them", UNUSABLE.encode(), UNUSABLE_WANT, range(2, 20),
             given={"HALO2_PORT_FILE_FIRST": "said"}, said=True),
        Case("network addresses that are none", ADDRESSES.encode(), {"PORT_ONLINE_ADDRESS": "off", "PORT_ONLINE_BROADCAST": ADDRESSES.split(" = ")[-1]},
             range(1, 16)),
        Case("each setting with the value the game has by itself", re.sub(r"(?m)^#(?=[A-Z0-9_]+ = .)(?!%s )" % NOT_SEEN, "", first).encode(),
             own_values(groups)),
        *range_cases(groups),
        Case("mute the start file's sound", b"HALO2_PORT_SOUND_OUTPUT = off\n", {"HALO2_PORT_SOUND_OUTPUT": "off"},
             given={"HALO2_PORT_SOUND_OUTPUT": "auto", "HALO2_PORT_FILE_FIRST": "HALO2_PORT_SOUND_OUTPUT"}),
        Case("an empty last value leaves the start file in charge", b"HALO2_PORT_SOUND_OUTPUT = off\nHALO2_PORT_SOUND_OUTPUT =",
             given={"HALO2_PORT_SOUND_OUTPUT": "auto", "HALO2_PORT_FILE_FIRST": "HALO2_PORT_SOUND_OUTPUT"},
             seen={"HALO2_PORT_SOUND_OUTPUT": "auto"}),
        Case("tab between names that give the file precedence", b"HALO2_PORT_LOG_MB = 7\n",
             {"HALO2_PORT_LOG_MB": "7"}, given={"HALO2_PORT_LOG_MB": "9", "HALO2_PORT_FILE_FIRST": "HALO2_PORT_LOG\tHALO2_PORT_LOG_MB"},
             seen={"HALO2_PORT_LOG_MB": "7"}),
        Case("quoted space before the first address", b'PORT_ONLINE_BROADCAST = " 192.0.2.1"\n', wrong=[1]),
        Case("an empty file", b""),
        Case("a file that is no text", bytes(range(1, 256)) * 40 + b"\0\n" * 30, wrong=[None]),
        Case("the environment goes first, and the file before a start file's choice",
             b"HALO2_PORT_LOG_MB = 3\nHALO2_PORT_GRAPHICS = software\nHALO2_PORT_WINDOW_PLAYER = first\n",
             {"HALO2_PORT_GRAPHICS": "software", "HALO2_PORT_WINDOW_PLAYER": "first"},
             given={"HALO2_PORT_LOG_MB": "2", "HALO2_PORT_GRAPHICS": "vulkan", "HALO2_PORT_SOUND_OUTPUT": "auto",
                    "HALO2_PORT_FILE_FIRST": "HALO2_PORT_GRAPHICS HALO2_PORT_SOUND_OUTPUT"},
             seen={"HALO2_PORT_LOG_MB": "2", "HALO2_PORT_SOUND_OUTPUT": "auto"}),
        Case("the file's folder of the game goes before a start file that would ask for one", b"HALO2_PORT_DRIVE_D = my copy\n",
             {"HALO2_PORT_DRIVE_D": "ROOT/my copy"}, given={"HALO2_PORT_DRIVE_D": "ask"}),
        Case("a setting that is there and empty is none", b"HALO2_PORT_LOG_MB = 3\n", {"HALO2_PORT_LOG_MB": "3"},
             given={"HALO2_PORT_LOG_MB": ""}),
        Case("another file, in a folder with letters of other languages", PATHS.encode(), PATHS_WANT, named=LETTERS + "/my settings.txt"),
        Case("a line that moves the saves, and not the file with them", b"HALO2_PORT_ROOT = @ROOT@/.\n",
             given={"HALO2_PORT_FILE_FIRST": "HALO2_PORT_ROOT", "HALO2_PORT_ROOT": "ROOT"}),
        Case("no file at all"),
        Case("no file wanted", b"HALO2_PORT_LOG_MB = 3\n", given={"HALO2_PORT_SETTINGS_FILE": "0"}, mode="start", after="same"),
        Case("the first start writes the file", mode="start", after=first),
        Case("and where a setting names it", named="a new folder/another/mine.txt", mode="start", after=first),
        Case("and over an empty one, as a power cut leaves it", b"", mode="start", after=first),
        Case("or one of zeros alone", bytes(300), wrong=[1], mode="start", after=first),
        Case("which a later start leaves alone", first.encode(), mode="start", after="same"),
        Case("and so a line the player took out", stale.encode(), mode="start", after="same"),
        Case("and a file of the player's own", b"HALO2_PORT_LOG_MB = 3", {"HALO2_PORT_LOG_MB": "3"}, mode="start", after="same"),
        Case("another version's gets the new settings at its end", older.encode(), {"HALO2_PORT_LOG_MB": "4"}, mode="start",
             after=added(older, groups)),
        Case("with its line ends, and a last line that has none", crlf(older + "# mine").encode(), {"HALO2_PORT_LOG_MB": "4"},
             mode="start", after=added(crlf(older + "# mine"), groups, "\r\n")),
        Case("and CR alone, without an extra blank line", older.replace("\n", "\r").encode(), {"HALO2_PORT_LOG_MB": "4"},
             mode="start", after=added(older.replace("\n", "\r"), groups, "\r")),
        Case("and in its letters", b"\xff\xfe" + crlf(older).encode("utf-16-le"), {"HALO2_PORT_LOG_MB": "4"}, mode="start",
             after=b"\xff\xfe" + added(crlf(older), groups, "\r\n").encode("utf-16-le")),
        Case("and in the place of the zeros that a power cut left of them", older.encode() + bytes(900), {"HALO2_PORT_LOG_MB": "4"},
             wrong=[older.count("\n") + 1], mode="start", after=added(older, groups)),
        Case("of such zeros in its letters too", b"\xff\xfe" + crlf(older).encode("utf-16-le") + bytes(20000), {"HALO2_PORT_LOG_MB": "4"},
             wrong=[older.count("\n") + 1], mode="start",
             after=b"\xff\xfe" + added(crlf(older), groups, "\r\n").encode("utf-16-le")),
        Case("but not after zeros in the middle, where the game cannot tell what is there", older.encode() + bytes(9) + b"\n",
             {"HALO2_PORT_LOG_MB": "4"}, wrong=[older.count("\n") + 1], mode="start", after="same"),
        Case("nor after half a letter, where nobody could read them", b"\xff\xfe" + crlf(older).encode("utf-16-le") + b"\n",
             {"HALO2_PORT_LOG_MB": "4"}, mode="start", after="same"),
        Case("a folder nobody may write into", named="shut/mine.txt", mode="start", shut="folder", tells="cannot be written"),
        Case("a file nobody may read", b"HALO2_PORT_LOG_MB = 3\n", mode="start", shut="file", tells="cannot be read"),
        Case("a folder where the file should be", mode="start", shut="folder in its place", tells=""),
        Case("a first file refused at flush", mode="flush-refused", tells="cannot be written"),
        Case("a first file refused at close", mode="close-refused", tells="cannot be written"),
        Case("an addition refused at flush", older.encode(), {"HALO2_PORT_LOG_MB": "4"}, mode="flush-refused",
             after="same", tells="could not be added"),
        Case("an addition refused at close", older.encode(), {"HALO2_PORT_LOG_MB": "4"}, mode="close-refused",
             after="same", tells="could not be added"),
        Case("a disk that fills up as the file is written", mode="start", room=1000, tells="cannot be written"),
        Case("and as an older one is added to", older.encode(), {"HALO2_PORT_LOG_MB": "4"}, mode="start", after="same",
             room=len(older) + 300, tells="could not be added"),
        Case("another file beside the program, which does not count", b"HALO2_PORT_LOG_MB = 3\n", {"HALO2_PORT_LOG_MB": "3"},
             beside=b"HALO2_PORT_LOG_MB = 4\n", tells="and not the settings.txt beside its program"),
        Case("the file beside the program, which a setting names", b"HALO2_PORT_LOG_MB = 3\n", {"HALO2_PORT_LOG_MB": "3"},
             named=PROGRAM_FOLDER + "/" + settings.FILE_NAME, beside=b"HALO2_PORT_LOG_MB = 3\n"),
        Case("a file that moves the saves stays where it is", MOVES.encode(), MOVES_WANT, given=MOVES_GIVEN, mode="start", after="same",
             moves="elsewhere"),
        Case("and so it does for the game that this start begins", MOVES.encode(), MOVES_WANT, given=MOVES_GIVEN, mode="start-again",
             after="same", moves="elsewhere"),
    ]


def file_path(case, root):
    return pathlib.Path(root) / (case.named or settings.FILE_NAME)


def make_file(case, root, prefix=""):
    """writes the case's file, if it has one, under the folder ROOT and gives its path. @ROOT@ in its text becomes that
    folder, by the name it has for the program: PREFIX and ROOT. Also makes the folder of MOVES, and does what SHUT says"""
    path = file_path(case, root)
    if case.data is not None or case.shut == "folder":
        path.parent.mkdir(parents=True, exist_ok=True)
    if case.data is not None:
        path.write_bytes(file_data(case, prefix + str(root)))
    if case.moves:
        (pathlib.Path(root) / case.moves).mkdir()
        test_tools.mark_test_root(pathlib.Path(root) / case.moves)
    if case.shut == "folder in its place":
        path.mkdir()
    elif case.shut:
        (path if case.shut == "file" else path.parent).chmod(0 if case.shut == "file" else 0o555)
    return path


def put_file(extra, root, prefix):
    """writes the settings file of a run under ROOT. EXTRA: the run's environment, from runs(); PREFIX: as for make_file.
    Gives a function that the run's process has to call before the program starts, or None where there is nothing to do"""
    case = cases()[int(extra["HALO2_PORT_TEST_CASE"])]
    make_file(case, root, prefix)

    def limit():
        import resource
        import signal
        signal.signal(signal.SIGXFSZ, signal.SIG_IGN)   # the write gives an error, as at a full disk
        resource.setrlimit(resource.RLIMIT_FSIZE, (case.room, case.room))
    return limit if case.room else None


def program_for(extra, root, program):
    """the program of a run: a copy in a folder of its own where the case has a settings file beside it"""
    beside, folder = cases()[int(extra["HALO2_PORT_TEST_CASE"])].beside, pathlib.Path(root) / PROGRAM_FOLDER
    if beside is None:
        return program
    folder.mkdir(exist_ok=True)
    (folder / settings.FILE_NAME).write_bytes(beside)
    for part in (program, pathlib.Path(str(program) + ".arm")):     # (what arm_test.py's program starts)
        if part.exists():
            test_programs.ready_to_start(shutil.copy(part, folder))
    return folder / program.name


def file_data(case, root):
    data = case.data
    for form in ("utf-8", "utf-16-le", "utf-16-be"):
        data = data.replace("@ROOT@".encode(form), root.encode(form))
    return data


def wanted(case, root):
    """the values a program has with this file; ROOT: how the program is told the folder. ROOT/ at the start of a wanted
    value becomes that folder for a drive, since PATHS names the drives by whole paths. For any other name it becomes the
    folder the file is in, which NAMED may put further down"""
    beside = str(pathlib.PurePosixPath(case.named).parent) + "/" if case.named else ""
    return dict({name: (root + "/" + ("" if name.startswith("HALO2_PORT_DRIVE_") else beside) + value[5:]) if value.startswith("ROOT/") else value
                 for name, value in case.want.items()}, **case.seen)


def paths_alike(values):
    """The values as they are. On Windows, which takes both kinds of slash, every path in its own spelling."""
    if os.name != "nt":
        return values
    return {name: os.path.normpath(value) if os.path.isabs(value) else value for name, value in values.items()}


def python_faults():
    """what settings.py gets wrong, a line each: the values and unusable lines of every case, its answer for one setting,
    and ranges of two numbers"""
    found = []
    # Only a two-range setting permits a comma, and the second value is optional.
    for form, accepted in (("1..2", {"1"}), ("1..2,3..4", {"1", "1,3", "2,4"})):
        for value in ("1", "1,3", "2,4", "3,3", "1,2", ",3", "1,", "1,3,4"):
            if settings.takes(form, value) != (value in accepted):
                found.append("settings.takes(%r, %r) disagrees with the range" % (form, value))
    for case in cases():
        # Windows has no file that its owner may not read by chmod.
        if os.name == "nt" and case.shut == "file":
            continue
        with tempfile.TemporaryDirectory(prefix="settings-") as root:
            path = make_file(case, root)
            env = dict(case.given, HALO2_PORT_ROOT=root, HOME=root, **({settings.FILE_SETTING: str(path)} if case.named else {}))
            values = settings.read(env)
            want = {name: value for name, value in wanted(case, root).items() if name not in case.seen}
            for name in case.seen:
                if settings.get(name, env) != case.seen[name]:
                    found.append("%s: settings.get(%s) gives %r" % (case.what, name, settings.get(name, env)))
            if paths_alike({name: value for name, value in values.items() if name not in case.given}) != paths_alike({
                    name: value for name, value in want.items() if name not in case.given}):
                found.append("%s: settings.py reads %r, not %r" % (case.what, values, want))
            if case.data is not None and case.wrong != [None] and not case.shut and env.get(settings.FILE_SETTING) != "0":
                wrong = [number for number, _ in settings.parse(path.read_bytes(), str(path))[1]]
                if wrong != case.wrong:
                    found.append("%s: settings.py cannot use the lines %s, not %s" % (case.what, wrong, case.wrong))
    return found


def shell_part(name):
    """the reader in one of the two scripts"""
    text = (PORT / "runtime" / "linux" / name).read_text()
    return re.search(r"^# ---- the player's settings file.*?^find_settings\(\)\n.*?^\}\n", text, re.M | re.S).group(0)


def shell_faults():
    """what the scripts' reader gets wrong, a line each: every case, for each name the case is about, and ~ for the home
    folder, in dash and in bash. A shell that is not installed is left out, and nothing says so"""
    # The scripts are Linux's, and the bash on a Windows path may be WSL's, which gets none of env.
    if os.name == "nt":
        return []
    parts, found = {shell_part("play.sh"), shell_part("check-pc.sh")}, []
    if len(parts) != 1:
        return ["play.sh and check-pc.sh read the settings file in two ways"]
    script = "home=$HOME\nshares=$HOME\n%s\nfind_settings\nfor name in $NAMES\ndo\n\tprintf '%%s=%%s\\n' \"$name\" \"$(%s \"$name\")\"\ndone\n"
    known = settings.known()
    for shell in [shell for shell in ("dash", "bash") if shutil.which(shell)]:
        for case in cases():
            with tempfile.TemporaryDirectory(prefix="settings-") as root:
                path = make_file(case, root)
                want = {name: value for name, value in wanted(case, root).items() if name not in case.given}
                # the scripts ask setting_path for folders and files alone, and it makes whole paths of them. in_file gives
                # any other value as the file has it
                for ask, names in (("setting_path", [n for n in want if settings.lookup(n, known).takes in ("file", "folder")]),
                                   ("in_file", [n for n in want if settings.lookup(n, known).takes not in ("file", "folder")])):
                    # (a folder for the saves in the environment would go before the one in the file)
                    env = dict(PATH=os.environ["PATH"], HOME=root, NAMES=" ".join(names),
                               **({settings.FILE_SETTING: str(path)} if case.named or case.moves else {}))
                    env.update({} if case.moves else {"HALO2_PORT_ROOT": root})
                    p = subprocess.run([shell, "-c", script % (next(iter(parts)), ask)], env=env, capture_output=True, text=True, errors="surrogateescape")
                    got = dict(line.split("=", 1) for line in p.stdout.splitlines())
                    if got != {name: want[name] for name in names} or p.stderr:
                        found.append("%s: %s's reader in %s gives %r, not %r %s" % (
                            case.what, ask, shell, got, {name: want[name] for name in names}, p.stderr[-200:]))
        with tempfile.TemporaryDirectory(prefix="settings-") as root:
            pathlib.Path(root, settings.FILE_NAME).write_text("HALO2_PORT_DRIVE_D = ~/my copy\nHALO2_PORT_XBE=~\n")
            p = subprocess.run([shell, "-c", script % (next(iter(parts)), "setting_path")], capture_output=True, text=True,
                               env=dict(PATH=os.environ["PATH"], HOME=root, HALO2_PORT_ROOT=root, NAMES="HALO2_PORT_DRIVE_D HALO2_PORT_XBE"))
            read = settings.read({"HALO2_PORT_ROOT": root, "HOME": root})
            if p.stdout != "HALO2_PORT_DRIVE_D=%s/my copy\nHALO2_PORT_XBE=%s\n" % (root, root) or read != {
                    "HALO2_PORT_DRIVE_D": root + "/my copy", "HALO2_PORT_XBE": root}:
                found.append("the home folder's sign: %s gives %r, settings.py %r" % (shell, p.stdout, read))
    return found


# ---- the game's own reader, for port/runtime/test.py ----

def runs(windows):
    """[(what a run of settings_file_test.cpp shows, its extra environment)]; ROOT stands for the run's folder"""
    made = []
    for number, case in enumerate(cases()):
        if windows and case.room:
            continue    # the limit is Linux's, and Wine's own files would have it too
        extra = dict(case.given, HALO2_PORT_TEST_CASE=str(number), LC_ALL="C.UTF-8")
        if case.mode:
            extra["HALO2_PORT_TEST_MODE"] = case.mode
        if case.named:
            extra[settings.FILE_SETTING] = "ROOT/" + (case.named.replace("/", "\\") if windows else case.named)
        made.append((case.what, extra))
    return made


def run_checks(extra, root, prefix, output, errors):
    """what a run said and left, held against its case: [(PASS or FAIL, the call, what)]"""
    case = cases()[int(extra["HALO2_PORT_TEST_CASE"])]
    checks, where = [], prefix + str(root)
    same = lambda text: text.replace("\\", "/")
    values = dict(line[6:].split("=", 1) for line in output.splitlines() if line.startswith("VALUE "))
    origin = dict(line[5:].split(" ", 1) for line in output.splitlines() if line.startswith("FROM "))
    aside = ("HALO2_PORT_ROOT", "HALO2_PORT_INPUT_DIR", "HALO2_PORT_GAMEPADS", "HALO2_PORT_FILE_FIRST", settings.FILE_SETTING)
    got = {name: same(value) for name, value in values.items() if name not in aside}
    want = {name: same(value) for name, value in wanted(case, where).items() if name not in aside}
    checks.append((got == want, "has the file's values", "it has %r and not %r" % (
        {k: v for k, v in got.items() if want.get(k) != v}, {k: v for k, v in want.items() if got.get(k) != v})))
    first = case.given.get("HALO2_PORT_FILE_FIRST", "").split()
    want = {name: "file" if name in case.want else "start file" if name in first else "environment" for name in got}
    checks.append((all(origin.get(name) == word for name, word in want.items()), "knows where each value comes from", repr(origin)))
    lines = [line for line in errors.splitlines() if line.startswith("port runtime: settings: ")]
    numbers = [int(n) for n in re.findall(r"^port runtime: settings: .*?, line (\d+): ", "\n".join(lines), re.M)]
    if case.tells is not None:
        checks.append((len(lines) == 1 and case.tells in lines[0] and not numbers, "one line about a file it cannot use: " + case.what, repr(lines)))
    elif case.wrong == [None]:      # (20 lines, PORT_COMPLAINTS in settings.c, and one that counts the rest)
        checks.append((len(lines) == 21 and lines[-1].endswith("more lines of that file cannot be used"), "no more than 21 lines on one file", repr(lines[-2:])))
    else:
        checks.append((numbers == ([] if case.said else case.wrong) and len(lines) == len(numbers), "one line for each line it cannot use", repr(lines)))
        checks.append(("192.0" not in "".join(lines), "and none says the player's address", repr(lines)))
    path, there = file_path(case, root), None
    if case.mode in ("start", "start-again") and not case.shut and not case.room:
        guide = path.with_name("what is in here.txt")
        if case.given.get(settings.FILE_SETTING) == "0":
            checks.append((not guide.exists(), "disabling the settings file also leaves out the folder guide", guide.name))
        else:
            data = guide.read_bytes() if guide.is_file() else b""
            end = b"\r\n" if prefix else b"\n"
            checks.append((b"HALO2_PORT_DRIVE_U = saved" + end in data and data == end.join(data.splitlines()) + end,
                           "the guide beside the settings file has the system's line ends", repr(data[-120:])))
    if case.moves:
        checks.append((same(values.get("HALO2_PORT_ROOT", "")) == where + "/" + case.moves and
                       not (pathlib.Path(root) / case.moves / settings.FILE_NAME).exists(),
                       "moves the saves, and makes no settings file there", repr(values.get("HALO2_PORT_ROOT"))))
    if case.shut == "file":
        path.chmod(0o600)
    if path.is_file():
        there = path.read_bytes()
    after = case.after
    if after is None:
        checks.append((there == (None if case.data is None else file_data(case, where)), "leaves the file as it was", repr(there)[:200]))
    else:
        if after == "same":
            after = file_data(case, where)
        elif isinstance(after, str):
            # (PREFIX is set for a Windows program: a file it writes anew has Windows's line ends. One it adds to keeps its own)
            written_anew = not (case.data or b"").strip(b"\0")
            after = (crlf(after) if prefix and written_anew else after).encode()
        checks.append((there == after, "the file is as it must be: " + case.what, "" if there is None else first_difference(there, after)))
    return [("PASS" if good else "FAIL", "port_settings_load", "%s%s" % (what, "" if good else " (%s): %s" % (case.what, more[-6000:])))
            for good, what, more in checks]


def first_difference(a, b):
    at = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
    return "at byte %d of %d and %d: %r, not %r" % (at, len(a), len(b), a[max(0, at - 40):at + 60], b[max(0, at - 40):at + 60])


def tree_files():
    for path in sorted(PORT.rglob("*")):
        if (path.suffix in READS or path == PORT / PAGE) and path.is_file():
            yield path.relative_to(PORT), path.read_text(encoding="utf-8", errors="replace")


def check():
    """(the faults found, one line on all of them)"""
    files, groups = list(tree_files()), settings.table()
    found = ["the check itself no longer sees %s" % what for what in own_check()] + faults(files, groups) + python_faults() + shell_faults()
    known = settings.known(groups)
    readers = "two readers (the scripts' own needs Linux)" if os.name == "nt" else "three readers"
    return found, "settings: %d are read, %d have a line in settings_table.h, %d of them in the player's file, %d files read by %s: %s" % (
        len(read_names(files)), len(known), sum(setting.in_file for setting in known.values()), len(cases()), readers,
        "%d faults" % len(found) if found else "all in order")


def write_page():
    path = PORT / PAGE
    text = path.read_text(encoding="utf-8")
    for heading, own in TABLES:
        start, end = page_part(text, heading)
        if not end:
            print("port/%s has no table under \"%s\"" % (PAGE, heading.strip("# ")))
            return 1
        text = text[:start] + page_table(settings.table(), own) + text[end:]
    path.write_text(text, encoding="utf-8")
    return 0


def main():
    if sys.argv[1:] == ["--write"]:
        return write_page()
    if sys.argv[1:] == ["--file"]:
        print(file_text(settings.table()), end="")
        return 0
    if sys.argv[1:]:
        print(__doc__.split("\n\n")[1])
        return 2
    found, line = check()
    for fault in found:
        print("FAIL " + fault)
    print(line)
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
