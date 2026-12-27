"""port/runtime/output_checks.py: what the runtime's tests have to say and leave behind, beside the checks they make
themselves.

Some tests run several times, each with settings of its own: the tables of runs are here, for Linux and for Windows, with
the statuses the programs have to end with. ERROR_CHECKS has for a test the function that reads what a run wrote on its
standard error, FILE_CHECKS the one that looks at the files it left. Each gives a list of (PASS or FAIL, the call, what)."""

import binascii
import concurrent.futures
from itertools import zip_longest
import os
import re
import struct
import subprocess
import time
from typing import NamedTuple

import report_cases
import test_tools as tools

# ---------------------------------------------------------------------------
# sse_fixup_test.cpp

# a line of the fix-up's report of a place (sse_fixup.c)
FIXUP_LINE_RE = re.compile(r"^port runtime: sse fix-up: (0x[0-9a-f]{8}) (mov(?:ap|ntp)[sd]|movdqa|movntdq|(?!mov)[a-z]+[0-9a-z]*), "
                           r"a (?:load from|store to) 0x[0-9a-f]{8} \(xmm[0-7]\), made unaligned; move \d+; callers"
                           r"(?: 0x[0-9a-f]{8})*(?: \(none found\))?$")
# a count line of it, at 1000 moves and each power of ten after: the moves,
# the places, and the word (sse_fixup.c keeps 64 places)
FIXUP_COUNT_RE = re.compile(r"^port runtime: sse fix-up: (\d+) moves made unaligned so far, at (\d+) "
                            r"(place|places|places or more)$")
FIXUP_PLACES_KEPT = 64
# a line of the runtime's report of a stack overflow on Linux
# (sse_fixup.c): the thread, the instruction, the address, the stack pointer,
# the thread's stack kept by port_host_fault_stack and how far below its
# bottom the address lies, and the callers
STACK_OVERFLOW_LINE_RE = re.compile(
    r"^port runtime: stack overflow on thread \d+ \((the main thread|not the main thread)\): at 0x[0-9a-f]{8}, "
    r"address 0x[0-9a-f]{8}, stack pointer 0x[0-9a-f]{8}; the thread's stack 0x[0-9a-f]{8} to 0x[0-9a-f]{8} "
    r"\((\d+) KB\), the address (\d+) bytes below its bottom; callers((?: 0x[0-9a-f]{8})+| \(none found\))$")
STACK_OVERFLOW_REACH = 0x10000
CALLER_LIMIT_BYTES = 0x100  # distance from the start of the calling function


def stack_overflow_checks(output, errors):
    """On Linux: the runtime's report of each stack overflow the test's
    children made (its NOTE line counts them), one whole line each, the
    address within 64 KB below the thread's kept stack, on the main thread
    and on the others as many times as counted."""
    counted = re.search(r"^NOTE stack overflow reports: (\d+) \(main thread (\d+), others (\d+)\)$", output, re.M)
    lines = [line for line in errors.splitlines() if line.startswith("port runtime: stack overflow on thread ")]
    matched = [STACK_OVERFLOW_LINE_RE.match(line) for line in lines]
    whole = [m for m in matched if m and int(m.group(3)) < STACK_OVERFLOW_REACH]
    if not counted:
        return [("FAIL", "port_host_fault_stack", "the test counted the stack overflows it made (no NOTE line)")]
    main = sum(1 for m in whole if m.group(1) == "the main thread")
    callers = sum(1 for m in whole if "none" not in m.group(4))
    return [("PASS" if len(lines) == int(counted.group(1)) and len(whole) == len(lines) else "FAIL",
             "port_host_fault_stack", "each stack overflow is reported in one whole line, its address within 64 KB "
             "below the thread's stack (%d lines, %d whole, %s made)" % (len(lines), len(whole), counted.group(1))),
            ("PASS" if main == int(counted.group(2)) and len(whole) - main == int(counted.group(3)) else "FAIL",
             "port_host_fault_stack", "on the main thread and on the others as made (%d and %d; %s and %s made)"
             % (main, len(whole) - main, counted.group(2), counted.group(3))),
            ("PASS" if whole and callers == len(whole) else "FAIL", "port_host_fault_stack",
             "each names callers from the frame pointer chain (%d of %d)" % (callers, len(whole)))]


def call_to_nowhere_checks(output, errors):
    """A call to address 0 on Windows: the crash report names that address and the function that made the call (its place
    is the test's NOTE line), and not the fix-up's handler."""
    caller = re.search(r"^NOTE the call to nowhere is made in 0x([0-9a-f]{8})$", output, re.M)
    first = re.search(r"^port windows: crash: exception 0xc0000005 at 0x00000000 \(image base 0x[0-9a-f]{8}\); running 0x00000000; "
                      r"stack: 0x([0-9a-f]{8})", errors, re.M)
    last = re.search(r"^port windows: the program crashed: it ran memory that holds no code, at 0x00000000, called from "
                     r"0x([0-9a-f]{8}) in the program itself; in no library, exception 0xc0000005 at 0x00000000 ", errors, re.M)

    def named(found):
        return found and caller and 0 < int(found.group(1), 16) - int(caller.group(1), 16) < CALLER_LIMIT_BYTES
    return [("PASS" if named(first) else "FAIL", "port_sse_fixup_install",
             "a call to address 0 is the crash report's: that address, and the caller first"),
            ("PASS" if named(last) else "FAIL", "port_sse_fixup_install", "and its line in words names both")]


def fixup_report_checks(output, errors, mode):
    """The fix-up's report on the test's standard error: every line of it
    whole, and a line for each place the test counted (its NOTE line; the
    Linux run's child adds one of its own); in the ways that crash, the
    start-up's crash report of the fault the fix-up left; on Linux the
    stack overflows' reports (stack_overflow_checks)."""
    lines = [line for line in errors.replace("\r", "").splitlines() if line.startswith("port runtime: sse fix-up: 0x")]
    matched = [FIXUP_LINE_RE.match(line) for line in lines]
    places = set(m.group(1) for m in matched if m)
    checks = [("PASS" if lines and all(matched) else "FAIL", "port_sse_fixup_install",
               "each place's report on the standard error is whole (%d lines)" % len(lines)),
              ("PASS" if lines and len(places) == len(lines) else "FAIL", "port_sse_fixup_install",
               "each place is reported once (%d lines, %d places)" % (len(lines), len(places)))]
    # the count lines, at 1000 moves and each power of ten after: one place
    # is "place", more "places", a full list "places or more";
    # the test makes 1000 moves at one place and then 9000 at a second
    counts = [line for line in errors.replace("\r", "").splitlines()
              if line.startswith("port runtime: sse fix-up: ") and " moves made unaligned so far" in line]
    count_matched = [FIXUP_COUNT_RE.match(line) for line in counts]
    worded = [m for m in count_matched if m and m.group(3) == (
        "places or more" if int(m.group(2)) == FIXUP_PLACES_KEPT else "place" if int(m.group(2)) == 1 else "places")]
    said = set((m.group(1), m.group(2), m.group(3)) for m in worded)
    checks.append(("PASS" if counts and len(worded) == len(counts) else "FAIL", "port_sse_fixup_count",
                   "each count line is whole, one place said \"place\" and more \"places\" (%d lines, %d worded so)"
                   % (len(counts), len(worded))))
    checks.append(("PASS" if ("1000", "1", "place") in said and ("10000", "2", "places") in said else "FAIL",
                   "port_sse_fixup_count", "the count at 1000 moves says \"at 1 place\" and at 10000 \"at 2 places\""))
    counted = re.search(r"^NOTE moves made: (\d+), at (\d+) places$", output, re.M)
    if counted:
        checks.append(("PASS" if len(places) >= int(counted.group(2)) else "FAIL", "port_sse_fixup_count",
                       "the standard error names every place counted (%d named, %s counted)"
                       % (len(places), counted.group(2))))
    if mode == "crash":
        checks.append(("PASS" if "port windows: crash: exception 0xc0000005 at " in errors else "FAIL",
                       "port_sse_fixup_install", "the fault it left is the crash report's"))
    if mode == "nowhere":
        checks += call_to_nowhere_checks(output, errors.replace("\r", ""))
    if "NOTE stack overflow reports: " in output or "port runtime: stack overflow on thread " in errors:
        checks += stack_overflow_checks(output, errors.replace("\r", ""))
    return checks


# ---------------------------------------------------------------------------
# console_test.cpp

# the line console.c writes when the game asks for the dashboard, with the
# launch data console_test.cpp gives (the online menu's reason, 9)
DASHBOARD_LINE = ("port runtime: the game asked for the dashboard (reason 9, context 1, parameters 2 3): its online "
                  "menu page; the port has no dashboard, so the program ends through exit with status 0")
# and the one for the player, who chose that page
DASHBOARD_PLAYER_LINE = r"port runtime: the game asked for the console's page for online accounts\. .*, and the game has ended\. .+"


def console_line_checks(output, errors, mode):
    """Check the messages on standard error for a failed deletion, the game's notes and a request for the dashboard.
    Each distinct note and each of the two dashboard messages must appear once."""
    lines = errors.replace("\r", "").splitlines()
    deleted = errors.partition("a delete that fails begins")[2].partition("a delete that fails is over")[0]
    return [("PASS" if DRIVES_PREFIX in deleted and "another program holds it" in deleted else "FAIL", "XDeleteSaveGame",
             "that cannot take the save's name away tells the player why"),
            ("PASS" if [line for line in lines if line.startswith("port runtime: the game: ")] ==
             ["port runtime: the game: a %s note of the test's" % n for n in ("first", "second")] else "FAIL", "port_game_note",
             "what the game says of a level or a file is one line each, however often it says it"),
            ("PASS" if lines.count(DASHBOARD_LINE) == 1 else "FAIL", "XLaunchNewImage",
             "NULL (the dashboard) says so on the standard error, with the launch data's reason, context and "
             "parameters and the page the reason names"),
            ("PASS" if sum(re.fullmatch(DASHBOARD_PLAYER_LINE, line) is not None for line in lines) == 1 else "FAIL",
             "XLaunchNewImage", "NULL (the dashboard) tells the player in words why the game has ended")]


# ---------------------------------------------------------------------------
# map_packs_test.cpp

# The log's lines about the packs that the test makes, in the order of their folders. A pack's lines: what its files are
# (FILES, by what they hold), then one for each record in them and for what is no record; {n} is the pack's number.
FILES = {
    "alone": "patch.lvl has 185340 bytes (1 records and 0 bytes), there is no patch_v3.lvl",
    "short": "patch.lvl has 100 bytes (0 records and 100 bytes), there is no patch_v3.lvl",
    "none": "there is no patch.lvl and no patch_v3.lvl in it",
    "later": "patch_v3.lvl has %d bytes (%d records and %d bytes), patch.lvl has 185340 and is passed over",
    "later alone": "patch_v3.lvl has 556020 bytes (3 records and 0 bytes), there is no patch.lvl"}
RECORD = 185340
FACTS = "Its file has 4096 bytes, version 8, this game's build, goes with the shared files here."
LISTED, NO_MATCH = " The menu lists it.", " The menu lists it. No match on it can begin."
HIDDEN = " The menu hides it until the player has reached the campaign's last level."


def patch_v3_file_summary(size):
    return FILES["later"] % (size, size // RECORD, size % RECORD)


def record_line(number, rest=FACTS + LISTED, at=0):
    return "pack {n}, byte %d: type 2, kind 1, sum right, map %d. %s" % (at, number, rest)


def letters_line(letter, at, rest=FACTS + LISTED):
    """the record of a map that the test calls by a letter"""
    return record_line(71000 + ord(letter), rest, at)


def map_files(count):
    return "%d map file%s" % (count, "" if count == 1 else "s")


# what a player reads of a pack with a fault
FAULTS = {
    "too deep": "it lies too many folders deep. Move the folder that has patch.lvl straight into the folder content.",
    "packed": "it is still packed into one file, such as a ZIP. Unpack that file, so that patch.lvl and the maps lie in this folder.",
    "no list": "there is no patch.lvl in it. Copy the pack again, with all its files, or take the folder out if it is none.",
    "bad list": "its patch.lvl or patch_v3.lvl is damaged, or of a kind that this version of the game does not know. Copy the pack "
                "again, with all its files.",
    "no map": "the file of one of its maps is missing. Copy the pack again, with all its files.",
    "bad map": "the file of one of its maps is not whole. Copy the pack again.",
    "version": "one of its maps is for another version of the game than your disc's, and no match on it can begin. Take the pack "
               "out, or play its other maps.",
    "disc": "one of its maps goes with other shared map files than the ones in your maps folder, and no match on it can begin. Take "
            "the pack out, or play its other maps.",
    "no place": "the menu has no place left for all its maps. Take out a pack that you do not play."}
# [(the pack's folder under the test's root, which files it has, its map files, its lines, its fault)]
FIRST_PACKS = [
    ("d/content/Bundle/Inner pack", FILES["alone"], 1, [record_line(70002, FACTS + HIDDEN)], None),
    ("d/content/cut map", FILES["alone"], 1, [record_line(
        70010, "Its file has 2304 bytes and is cut short: it should have 4096, version 8, this game's build, goes with the "
        "shared files here." + NO_MATCH)], "bad map"),
    ("d/content/empty", FILES["none"], 0, [], "no list"),
    ("d/content/no map", FILES["alone"], 0, [record_line(70011, "Its file is not in the folder." + NO_MATCH)], "no map"),
    ("d/content/other build", FILES["alone"], 1, [record_line(
        70012, "Its file has 4096 bytes, version 8, another build of the game, goes with the shared files here." + NO_MATCH)],
     "version"),
    ("d/content/other kind", FILES["alone"], 0, [
        "pack {n}, byte 0: 185340 bytes are no record: type 2, kind 3, sum right."], "bad list"),
    ("d/content/other shared", FILES["alone"], 1, [record_line(
        70014, "Its file has 4096 bytes, version 8, this game's build, needs a shared.map 2 days newer than the one here." +
        NO_MATCH)], "disc"),
    ("d/content/other version", FILES["alone"], 1, [record_line(
        70015, "Its file has 4096 bytes, version 9 where this game takes 8, this game's build, goes with the shared files "
        "here." + NO_MATCH)], "version"),
    ("d/content/Pack 1.0 (new)", FILES["alone"], 1, [record_line(70001)], None),
    ("d/content/short patch", FILES["short"], 0, [
        "pack {n}, byte 0: 100 bytes are no record: type 2, kind 1, too short."], "bad list"),
    ("d/content/too large", FILES["alone"], 1, [record_line(
        70017, "Its file has 4096 bytes and is cut short: it should have 83886081, more than the 83886080 this game takes, "
        "version 8, this game's build, goes with the shared files here." + NO_MATCH)], "bad map"),
    ("d/content/wrong sum", FILES["alone"], 0, [
        "pack {n}, byte 0: 185340 bytes are no record: type 2, kind 1, sum wrong."], "bad list")]
SAME_PACK = [
    ("t/content/again", FILES["alone"], 1, [record_line(70001, FACTS + " Left out: pack 9 has the same map.")], None),
    ("t/content/again, whole", FILES["alone"], 1, [
        record_line(70011, FACTS + " It takes the place of pack 4, which has the same map without its file." + LISTED)], None)]
LATER_PACKS = [
    ("d/content/z1 five maps", patch_v3_file_summary(5 * RECORD), 5,
     [letters_line(letter, i * RECORD) for i, letter in enumerate("abcde")], None),
    ("d/content/z2 one bad record", patch_v3_file_summary(3 * RECORD), 3, [
        letters_line("f", 0), "pack {n}, byte 185340: 185340 bytes are no record: type 2, kind 1, sum wrong.",
        letters_line("h", 2 * RECORD), "pack {n}: no record names 1 of its map files."], "bad list"),
    ("d/content/z3 bytes in front", patch_v3_file_summary(18 + 2 * RECORD), 2, [
        "pack {n}, byte 0: 18 bytes are no record: type 2, kind %d, too short." % int.from_bytes(b"e a ", "little"),
        letters_line("i", 18), letters_line("j", 18 + RECORD)], None),
    ("d/content/z4 cut short", patch_v3_file_summary(RECORD + 100000), 2, [
        letters_line("k", 0), "pack {n}, byte 185340: 100000 bytes are no record: type 2, kind 1, too short.",
        "pack {n}: no record names 1 of its map files."], "bad list"),
    ("d/content/z5 a map missing", patch_v3_file_summary(2 * RECORD), 1, [
        letters_line("m", 0), letters_line("n", RECORD, "Its file is not in the folder. Left out.")], "no map"),
    ("d/content/z6 longer records", patch_v3_file_summary(2 * (RECORD + 320)), 2, [
        "pack {n}, byte 0: 371320 bytes are no record: type 2, kind 1, sum right for 185660 bytes."], "bad list"),
    ("d/content/z7 alone", FILES["later alone"], 3, [
        letters_line("a", 0, FACTS + " Left out: pack 13 has the same map."), letters_line("q", RECORD),
        letters_line("q", 2 * RECORD, FACTS + " Left out: pack {n} has the same map."),
        "pack {n}: no record names 1 of its map files."], None),
    ("d/content/z8 a drive/a/b/pack", FILES["alone"], 1, [letters_line("s", 0)], None),
    ("d/content/z9 too deep", FILES["none"], 0, [], "too deep"),
    ("d/content/zip in a folder", FILES["none"], 0, ["1 packed file, such as a ZIP, beside the packs. The game reads only what is "
                                                     "unpacked."], "packed"),
    ("t/content", FILES["alone"], 1, [letters_line("u", 0)], None)]
# (23 of them come behind the 38 maps that the menu has places for)
MANY_PACKS = [("t/content/many %02d" % i, FILES["alone"], 1, [record_line(80000 + i)], None if i < 17 else "no place") for i in range(40)]

NO_PACKS_LINES = [
    "none found. Each needs a folder of its own in the folder content, with all its files in it: patch.lvl, patch_v3.lvl where it has "
    "one, and its maps.",
    "none found.",
    "fault: there is no pack among these files. Each needs a folder of its own there, with all its files as they are, and not packed "
    "into one. The folder: {root}/t/content"]
HIDES_ONE = " The menu hides 1 until the player has reached the campaign's last level."


def pack_lines(packs):
    """what the log says of so many packs behind its first line: the faults, and what it knows of each pack; {root} is the
    folder the test writes in"""
    faults, facts = [], []
    for number, (folder, files, maps, lines, fault) in enumerate(packs, 1):
        facts += [line.replace("{n}", str(number)) for line in
                  ["pack {n}: %s; %s. The folder: {root}/%s" % (files, map_files(maps), folder)] + lines]
        if fault:
            faults.append("fault: pack %d: %s The folder: {root}/%s" % (number, FAULTS[fault], folder))
    return faults, facts


def all_pack_lines(first, packs):
    faults, facts = pack_lines(packs)
    return [first] + faults + facts


# with an empty folder for packs, with a file in it that is none, with those of the first kind, with those of the second
# too, and with more than the menu has places for: 38, and one of the 62 maps takes the place of one on the test's disc
PACK_LINES = [
    NO_PACKS_LINES,
    all_pack_lines("14 found with 8 maps, 3 of them good." + HIDES_ONE + " Something is wrong with 4 of the packs, and the menu "
                   "says so.", FIRST_PACKS + SAME_PACK),
    all_pack_lines("25 found with 22 maps, 17 of them good." + HIDES_ONE + " Something is wrong with 10 of the packs, and the menu "
                   "says so.", FIRST_PACKS + LATER_PACKS + SAME_PACK)]
MANY_FIRST = re.compile(r"65 found with 62 maps, 57 of them good\." + re.escape(HIDES_ONE) + r" The menu has 38 places for "
                        r"them, and none for 23\. Something is wrong with 10 of the packs, and the menu says so\. (\d+) lines "
                        r"on them are left out here\.")


# the run that only looks, as a player's start and the check of the PC have the program do: its one pack is there before
# it, a good record without its map
PACK_RUNS = [(None, {}), ("the look before the game", {"HALO2_PORT_TEST_MODE": "look", "HALO2_PORT_DATA_CHECK": "1"})]
LOOK_PACK = ("d/content/a pack", FILES["alone"], 0, [record_line(70001, "Its file is not in the folder." + NO_MATCH)], "no map")


def make_pack_folder(root, stem):
    if stem != "map_packs_test":
        return
    record = bytearray(RECORD)
    struct.pack_into("<III", record, 0, 2, 0, 1)        # its type, its sum, its kind
    struct.pack_into("<I", record, 0x10c, 70001)        # the map's number
    struct.pack_into("<I", record, 4, binascii.crc32(record) ^ 0xffffffff)
    folder = root / LOOK_PACK[0]
    folder.mkdir(parents=True)
    (folder / "patch.lvl").write_bytes(record)


def many_pack_lines(lines):
    """whether these are right for more packs than the log has room for: the first line, then the faults and the facts, each
    from its beginning as far as it goes, and in the first line how many are missing"""
    first = MANY_FIRST.fullmatch(lines[0]) if lines else None
    faults, facts = pack_lines(FIRST_PACKS + LATER_PACKS + SAME_PACK + MANY_PACKS)
    fault_count = sum(line.startswith("fault: ") for line in lines)
    return bool(first) and lines[1:] == faults[:fault_count] + facts[:len(lines) - 1 - fault_count] and \
        len(faults) + len(facts) - len(lines) + 1 == int(first[1])


def pack_line_checks(output, errors, mode):
    """the log's lines about the map packs: every fault in the player's words, every fact on each pack, once, and as many as
    there is room for"""
    said = [line.partition("port runtime: map packs: ")[2] for line in errors.replace("\r", "").splitlines()
            if line.startswith("port runtime: map packs: ")]
    # a folder's name is the end of its line: the test's own root stands in front of what is known of it
    said = [re.sub(r"( The folder: ).*[/\\]([dt])[/\\]content(?=[/\\]|$)", r"\1{root}/\2/content", line) for line in said]
    said = [line.replace("\\", "/") if " The folder: " in line else line for line in said]
    if mode == "look":
        wanted = all_pack_lines("1 found with 1 map, 0 of them good.",
                                [LOOK_PACK])
        return [("PASS" if said == wanted else "FAIL", "XFindFirstContent", "the look at the player's files says it too")]
    wanted = [line for lines in PACK_LINES for line in lines]
    known, many = said[:len(wanted)], said[len(wanted):]
    for one, other in zip_longest(known, wanted, fillvalue=""):
        if one != other:
            print("  the log has:    %s\n  instead of:     %s" % (one, other))
            break
    return [("PASS" if known == wanted else "FAIL",
             "XFindFirstContent", "says once in the log what each pack holds and what is wrong with it"),
            ("PASS" if many_pack_lines(many) else "FAIL",
             "XFindFirstContent", "and with too many packs for the log how many lines it leaves out"),
            ("FAIL" if report_cases.without_a_step(FAULTS.values()) else "PASS",
             "XFindFirstContent", "and with each fault what the player can do")]


# ---------------------------------------------------------------------------
# drives_test.cpp and files_test.cpp

# what to do, in the lines of DRIVES_LINES that drives.c writes
DRIVES_NEXT = r"\. (Make room|Give your account|End programs|Plug it in|Close the other)|until it is back: plug it in"
# the lines, by drives_test.cpp's mode and in its order: the
# folder under the test's root, and how the line begins and goes on after the
# folder's name (None: a line the test writes between them). The two sizes
# are the room the copies of the maps may take.
DRIVES_LINES = {
    None: [
        ("full", "the disk of ", " is full: the game could not write its copy of a map, its settings or a level's checkpoint there."),
        ("full", "the disk of ", " is full: the profile or the saved game could not be written, "),
        ("forbidden", "the game may not write in ", ", where it keeps its settings and its copies of the maps."),
        ("forbidden", "the game may not write in ", ", so it can keep no profile and no saved game, "),
        ("held", "a file in ", " could not be opened for writing: another program holds it, "),
        ("unlisted", "a file in ", " could not be opened for reading: another program holds it, or your account has no right to it."),
        ("failing", "", " cannot be read: "),
        (None, "-- the folder is there now", ""),
        ("copy", "the folder of your copy of the game, ", ", is no longer there: its drive was unplugged, "),
        ("stick", "the folder ", " is no longer there: its drive was unplugged, "),
    ],
    "small": [("SMALL", "the disk of ", " has little free, and the game may take 754 MB more there ")],
    "small-both": [("SMALL", "the disk of ", " has little free, and the game may take 1.4 GB more there ")],
    "second": [("z", "another copy of the game runs with ", ": two would write over each other's maps ")],
    "second-saves": [("shared", "another copy of the game runs with ", ": two would write over each other's maps ")],
    "second-maps": [("shared", "another copy of the game runs with ", ": two would write over each other's maps ")],
    "one-folder": [],
    "keep": [],
    "ending": [],
    "look": [("forbidden", "the game may not write in ", ", so it can keep no profile and no saved game, ")],
}
# the last line of the runs in which the game asks for the console's page for
# making room for its saves, by mode; FOLDER is the one of u:
DRIVES_ROOM_LINES = {
    "room": r"the disk of FOLDER is full: the game wants ([0-9.]+) MB for what it saves and ([0-9.]+) MB are free "
            r"there, so ([0-9.]+) MB are missing\. .* so the game has ended\. Make room on that disk \(the 2 profiles and other "
            r"saves in that folder take 0\.3 MB\) and start the game again, or take the page's other choice, .*",
    "room-now": r"the game could not save in FOLDER, and has ended\. There is room now \([0-9.]+ MB free\) and it may write "
                r"there: start it again\.",
    "room-forbidden": r"the game cannot write in FOLDER \([^)]+\), so it can keep no profile and no saved game, and it has "
                      r"ended\. .*",
    "room-many": r"there are as many profiles and other saves in FOLDER as the game can list: 2\. .* so the game has ended\. "
                 r"Start it again and delete those .*",
}
DRIVES_PREFIX = "port runtime: drives: "
# drives_test.cpp's runs on both hosts, as windows_tests.RUNS has them: (what
# the run shows, its extra environment). ROOT stands for the test's root,
# SMALL for a folder made on a small disk (no run where the host has none)
DRIVES_RUNS = [
    (None, {}),
    ("a disk with little room", {"HALO2_PORT_TEST_MODE": "small", "HALO2_PORT_DRIVE_N": "SMALL"}),
    ("a disk with little room for every copy", {"HALO2_PORT_TEST_MODE": "small-both", "HALO2_PORT_DRIVE_N": "SMALL",
                                                "HALO2_PORT_DRIVE_Z": "SMALL"}),
    ("a second copy of the game", {"HALO2_PORT_TEST_MODE": "second"}),
    ("a second copy with the first one's saved games", {"HALO2_PORT_TEST_MODE": "second-saves", "HALO2_PORT_DRIVE_U": "ROOT/shared"}),
    ("a second copy with the first one's maps", {"HALO2_PORT_TEST_MODE": "second-maps", "HALO2_PORT_DRIVE_N": "ROOT/shared"}),
    ("every drive in one folder", {"HALO2_PORT_TEST_MODE": "one-folder", "HALO2_PORT_DRIVE_Z": "ROOT/shared",
                                   "HALO2_PORT_DRIVE_N": "ROOT/shared", "HALO2_PORT_DRIVE_U": "ROOT/shared/."}),
    ("the copies of an earlier start kept", {"HALO2_PORT_TEST_MODE": "keep", "HALO2_PORT_KEEP_COPIES": "1"}),
    ("a second copy while the first is still ending", {"HALO2_PORT_TEST_MODE": "ending"}),
    ("the look before the game", {"HALO2_PORT_TEST_MODE": "look", "HALO2_PORT_DATA_CHECK": "1",
                                  "HALO2_PORT_DRIVE_U": "ROOT/forbidden", "HALO2_PORT_DRIVE_Z": "ROOT/failing"}),
    ("too little room for a save", {"HALO2_PORT_TEST_MODE": "room", "HALO2_PORT_DRIVE_U": "SMALL"}),
    ("room for a save after all", {"HALO2_PORT_TEST_MODE": "room-now", "HALO2_PORT_DRIVE_U": "ROOT/shared"}),
    ("no right to write a save", {"HALO2_PORT_TEST_MODE": "room-forbidden", "HALO2_PORT_DRIVE_U": "ROOT/forbidden"}),
    ("as many saves as the game can list", {"HALO2_PORT_TEST_MODE": "room-many", "HALO2_PORT_DRIVE_U": "ROOT/shared"}),
]
# the second copy's exit status, which a start file may look for
DRIVES_STATUS = {"second": 2, "second-saves": 2, "second-maps": 2}


def make_drives_folders(root, stem):
    """the folders drives_test.cpp reads: files on a full device, a folder
    nobody may write in, a file nobody may open, a folder and a file that
    cannot be read, and saved games"""
    if stem != "drives_test":
        return
    for name in ("full", "forbidden", "held", "shut", "failing"):
        (root / name).mkdir()
    for name in ("cache004.map", "profile"):
        (root / "full" / name).symlink_to("/dev/full")
    # (not by a mark on the file itself, which the runtime takes off)
    (root / "held" / "cache003.map").symlink_to("../shut/cache003.map")
    (root / "shut").chmod(0o444)
    (root / "failing" / "a.map").symlink_to("/proc/self/mem")
    (root / "forbidden").chmod(0o555)
    # (another user's; a folder of the test's own with no right to read it could not be cleared away after the run)
    (root / "unlisted").symlink_to("/proc/1/fd")
    # Make the saves that port_saves_start in save_folders.c finds at startup.
    # The last two digits of each folder name identify the case.
    # 01 and 02 are interrupted saves. 03 is complete. Another program may
    # still be writing 04. 05 is a file with a save folder's name.
    # 06 and 07 may still be arriving from another PC.
    # 08 and 09 have empty profiles. 09 also has a nonempty file named other.
    # Halo is a folder with a name the runtime never gives a save.
    # 0A, 0B and 0C have profiles full of zeros. 0A has no campaign.
    # 0B has a copy of 03's campaign. 0C has a campaign of its own.
    (root / "u").mkdir()
    long_ago, today = time.time() - 2 * 86400, time.time() - 3600
    for name, files, when in (("00000001", ("savename.port",), long_ago), ("00000002", (), long_ago),
                              ("00000003", ("savename.port", "profile"), long_ago),
                              ("00000004", ("savename.port",), time.time() + 3600), ("Halo", ("savename.port",), long_ago),
                              ("00000006", ("savename.port",), today), ("00000007", ("savename.port", "profile="), today),
                              ("00000008", ("savename.port", "SaveImage.xbx", "profile="), long_ago),
                              ("00000009", ("savename.port", "profile=", "other"), long_ago)):
        folder = root / "u" / name
        folder.mkdir()
        for file in files:
            (folder / file.rstrip("=")).write_bytes(b"" if file.endswith("=") else name.encode("utf-16-le"))   # "=": empty
        os.utime(folder, (when, when))
    (root / "u" / "00000005").write_bytes(b"")
    os.utime(root / "u" / "00000005", (long_ago, long_ago))
    (root / "u" / "00000003" / "auxilary.bin").write_bytes(b"campaign" * 8)
    for name, profile, campaign in (("0000000A", b"\0" * 500, b""), ("0000000B", b"\0" * 500, b"campaign" * 8),
                                    ("0000000C", b"\0" * 500, b"another " * 8)):
        folder = root / "u" / name
        folder.mkdir()
        for file, data in (("savename.port", name.encode("utf-16-le")), ("SaveImage.xbx", b"picture"), ("profile", profile),
                           ("auxilary.bin", campaign)):
            if data:
                (folder / file).write_bytes(data)
        os.utime(folder, (long_ago, long_ago))


SAVE_BLOCK_BYTES = 0x4000
REQUEST_TOLERANCE_MB = 0.11
TOTAL_TOLERANCE_MB = 0.01
MIN_SHORTFALL_MB = 1.5


def room_line_checks(output, lines, mode):
    """the last line says which folder it is, and the sizes in it agree with
    each other and with the blocks the test asked for"""
    line = lines[-1] if lines else ""
    m = re.fullmatch(DRIVES_ROOM_LINES[mode].replace("FOLDER", r"(?P<folder>\S.*?)"), line)
    folder = m.group("folder") if m else ""
    ends = {"room-forbidden": "/forbidden", "room-now": "/shared", "room-many": "/shared"}.get(mode)
    good = bool(m) and (folder.endswith(ends) if ends else "port-runtime-test-" in folder)
    if good and mode == "room":
        wants, free, missing = (float(m.group(i)) for i in (2, 3, 4))
        blocks = re.search(r"^BLOCKS (\d+)", output, re.M)
        good = bool(blocks) and abs(wants - int(blocks.group(1)) * SAVE_BLOCK_BYTES / 1e6) < REQUEST_TOLERANCE_MB and \
            abs(free + missing - wants) < TOTAL_TOLERANCE_MB and missing > MIN_SHORTFALL_MB
    return [("PASS" if good else "FAIL", "XLaunchNewImage", "tells the player why the page for making room ended the game%s"
             % ("" if good else " (it says: %s)" % (line or "nothing")))]


def drives_line_checks(output, errors, mode):
    """drives.c says each reason once, in the order the test meets them, with
    the folder's name, apart from warnings about the host's own disk"""
    root = re.search(r"^ROOT (.*)$", output.replace("\r", ""), re.M)
    root = root.group(1).replace("\\", "/") if root else ""
    lines = [line[len(DRIVES_PREFIX):].replace("\\", "/") for line in errors.replace("\r", "").splitlines()
             if line.startswith(DRIVES_PREFIX)]
    if mode in DRIVES_ROOM_LINES:
        return room_line_checks(output, lines, mode)
    # (a Windows program's root begins with a drive's letter: drives_test.cpp has no unlisted folder there)
    want = [row for row in DRIVES_LINES[mode] if row[0] != "unlisted" or root[1:2] != ":"]
    if not (mode or "").startswith("small"):
        # the host's own disk may be too full for the copies of the maps
        lines = [line for line in lines if " free, and the game may take " not in line]
    checks = []
    for i, (folder, begins, goes_on) in enumerate(want):
        line = lines[i] if i < len(lines) else ""
        if folder is None:
            if line != begins:
                checks.append(("FAIL", "port_drive_fault", "says nothing of a folder that was never there (it says: %s)"
                               % line))
            continue
        if folder == "SMALL":
            good = re.match(r"^the disk of \S+ has \d+ MB free" + re.escape(goes_on.replace(" has little free", "")), line)
        else:
            good = line.startswith(begins + root + "/" + folder + goes_on)
            if mode in DRIVES_STATUS:   # and the setting that gives this copy another folder
                good = good and line.endswith("a folder of its own with the setting HALO2_PORT_%s." % {
                    "second": "ROOT", "second-saves": "DRIVE_U", "second-maps": "DRIVE_N"}[mode])
        good = good and bool(re.search(DRIVES_NEXT, line))
        checks.append(("PASS" if good else "FAIL", "port_drive_fault", "says for the folder '%s': %s...%s%s" % (
            folder, begins, goes_on, "" if good else " (it says: %s)" % (line or "nothing"))))
    checks.append(("PASS" if len(lines) == len(want) else "FAIL", "port_drive_fault",
                   "says each reason once: %d lines of %d" % (len(lines), len(want))))
    return checks


def user_folder_line_checks(output, errors, mode):
    """paths.c says once where the saves are for a user Windows names no
    folder for, and nothing where it names one"""
    told = re.findall(r"port runtime: Windows names no folder for this user's files: .* are in [A-Z]:\\.*\\halo2-port \(", errors)
    good = len(told) == (mode == "no-user-folder")
    return [("PASS" if good else "FAIL", "port_root_folder", "says where the saves are only where Windows names no folder "
             "for them (said %d times)" % len(told))]


# ---------------------------------------------------------------------------
# The gamepads and written code

# the first line of the Windows start-up's report of a crash
CRASH_AT = re.compile(r"^port windows: crash: exception 0x[0-9a-f]{8} at (0x[0-9a-f]{8}) ")
# the crash report's line after a stack overflow (windows/start_crash.h, written
# by the filter's own thread): the exception, its address and twelve
# callers (a function that calls itself fills the stack with them)
OVERFLOW_LINE_RE = re.compile(r"^port windows: crash: exception 0xc00000fd at 0x[0-9a-f]{8} \(image base "
                              r"0x[0-9a-f]{8}\); stack: 0x[0-9a-f]{8}(?: 0x[0-9a-f]{8}){11}$")


def overflow_report_checks(output, errors, mode):
    """In the gamepad test's stack overflow ways: one line beginning with
    "port windows: crash: " on the standard error, the exception's with its
    callers, and nothing of the filter's fallback (the filter's own thread
    wrote it and ended the program)."""
    if mode not in ("overflow", "overflow-thread"):
        return []
    lines = [line for line in errors.replace("\r", "").splitlines() if line.startswith("port windows: crash: ")]
    return [("PASS" if len(lines) == 1 and OVERFLOW_LINE_RE.match(lines[0]) else "FAIL", "port_windows_stack_room",
             "the stack overflow's report is one line, the exception's with its callers (%d lines)" % len(lines))]


# the crash report's own line for a crash inside code written at run time
# (windows/start_crash.h; memory_test.cpp's crash way: byte 0x1230 of its block)
WRITTEN_CODE_LINE_RE = re.compile(r"^port windows: the crash is in written code: (0x[0-9a-f]{8}) is byte 0x00001230 of "
                                  r"the block \"port test code\"$")
# the runtime's line where the fixed memory cannot be had for want of
# addresses above 2 GB (memory.c; memory_test.cpp's "low" way)
LOW_MEMORY_WORDS = "port runtime: the game cannot run on this Windows"
LOW_MEMORY_LINE_RE = re.compile("^" + LOW_MEMORY_WORDS + r": it needs a 64-bit one, and this is a 32-bit one\. \(The graphics "
                                r"memory, 0xf314[05]000 to 0xf4000000, lies past the highest address this system gives the "
                                r"program, 0x7ffeffff\.\)$")


def closed_gamepad_checks(output, errors, mode):
    """the Linux backend's line about a gamepad the user may not read: once,
    none about a keyboard, and none beside a program's pad; and the one about
    a backend that could not start"""
    if mode == "no-files":
        told = re.findall(r"^port runtime: gamepads: (.*)", errors, re.M)
        return [("PASS" if len(told) == 1 and re.fullmatch(r"no thread .*; no gamepads", told[0]) else "FAIL", "port_evdev_attach",
                 "says once why no gamepad plays (%s)" % (" / ".join(told) or "nothing"))]
    if mode not in ("unreadable", "taken") or "NOTE unreadable: not tried" in output:
        return []
    told = re.findall(r"^port runtime: gamepads: a gamepad is plugged in \((\w+)\) that your account may not read", errors, re.M)
    if mode == "taken":
        return [("FAIL" if told else "PASS", "port_evdev_attach", "nothing is said of a gamepad that a program has closed and shows")]
    return [("PASS" if told == ["event7"] else "FAIL", "port_evdev_attach",
             "a gamepad the user may not read is named once, a keyboard is not (%s)" % (", ".join(told) or "none"))]


def map_line_checks(output, errors, mode):
    """Check how Linux reports gamepad mappings it cannot use.
    A mapping for another system leaves the pad needing a mapping. With unreadable lines,
    the test also expects a message naming the mapping the pad uses."""
    lines = [line[len("port runtime: gamepads: "):] for line in errors.splitlines() if line.startswith("port runtime: gamepads: ")]
    if mode == "no-line":
        want = [r"HALO2_PORT_GAMEPAD_MAP has lines for another system alone\. Copy .* platform:Linux ",
                r"a gamepad or joystick is plugged in \(7777:0001\) that numbers .* HALO2_PORT_GAMEPAD_MAP, the one with 777700000100 in"]
    elif mode in ("editors", "editors-16"):
        want = [r"HALO2_PORT_GAMEPAD_MAP has no line that can be read\. Copy ", r"the gamepad in port 1 follows the map "]
    else:
        return []
    return [("PASS" if len(lines) == len(want) and all(map(re.match, want, lines)) else "FAIL", "port_evdev_attach",
             "says once why a player's line does nothing, and names a pad that needs one (%s)" % " / ".join(lines))]


def joypad_line_checks(errors):
    """the same on Windows: lines for another way to read pads, and a file with none"""
    lines = re.findall(r"^port runtime: gamepads: (HALO2_PORT_GAMEPAD_MAP\w* has .*)", errors.replace("\r", ""), re.M)
    good = len(lines) == 2 and lines[0].startswith("HALO2_PORT_GAMEPAD_MAP has lines alone that number") and lines[1].startswith(
        "HALO2_PORT_GAMEPAD_MAP_FILE has no line that can be read. Copy")
    return [("PASS" if good else "FAIL", "XGetDeviceChanges", "says once why a player's lines do nothing (%s)" % " / ".join(lines))]


class SwitchCounts(NamedTuple):
    playing: int
    silent: int = 0
    motors_held: int = 0
    total: int = 0


class HalvesCounts(NamedTuple):
    waiting: int
    paired: int
    silent_grip: int = 0
    silent_half: int = 0
    beside_xbox: int = 0
    also_xbox: int = 0
    disconnected: int = 0
    total: int = 0


class PlayStationCounts(NamedTuple):
    playing: int
    beside_xbox: int = 0
    also_xbox: int = 0
    unknown_format: int = 0
    unknown_pad: int = 0
    motors_held: int = 0
    motors_refused: int = 0
    disconnected: int = 0


def gamepad_line_checks(output, errors, mode):
    """Check the Windows gamepad test's messages for the selected mode.
    The controller tests count reports about connections, button mappings and motors.
    Each model the gamepad library does not recognize gets one warning unless another
    gamepad is playing. The stack overflow tests check the crash report."""
    if mode == "joypads-sticks":
        plays = re.findall(r"port runtime: gamepads: a gamepad that .* \((\w+:\w+)\) is in port 1 all the same", errors)
        guessed = re.findall(r"port runtime: gamepads: the list is that of PlayStation pads, .* the one with (\w+) in its first word", errors)
        return [("PASS" if len(plays) == 8 and plays[-1] == "1234:0006" and guessed == ["341200000600"] else "FAIL", "XGetDeviceChanges",
                 "says of the pad that nobody knows, and of no other, that its order is guessed (%d play, guessed: %s)" % (len(plays), guessed))]
    if (mode or "").startswith("switch"):
        said = tuple(len(re.findall(r"port runtime: gamepads: (?:a|the) Switch Pro Controller \(057e:2009\) " + words, errors)) for words in (
            r"plays in port \d", "is plugged in and does not answer", "takes nothing for its motors", ""))
        wanted = {
            "switch": SwitchCounts(playing=4, total=4),
            "switch-open": SwitchCounts(playing=1, total=2),
            "switch-silent": SwitchCounts(playing=6, silent=1, motors_held=1, total=8),
            "switch-end": SwitchCounts(playing=2, total=2),
            "switch-crash": SwitchCounts(playing=2, total=2),
        }[mode]
        return [("PASS" if said == wanted else "FAIL", "port_report_pads_search",
                 "what is said of the pads (it plays: %d, it does not answer: %d, its motors are kept: %d, all lines: %d)" % said)]
    if (mode or "").startswith("halves"):
        said = tuple(len(re.findall("port runtime: gamepads: " + words, errors)) for words in (
            r"the (?:left|right) half of a gamepad is there \(057e:20\w\w\)\. It plays once the (?:left|right) one is there too",
            r"the two halves of a gamepad \(057e:20\w\w and 057e:20\w\w\) play in port \d",
            r"a side of a charging grip \(057e:200e\) does not answer",
            r"a Joy-Con \(057e:2007\) is plugged in and does not answer\. Switch it off",
            r"a Joy-Con \(057e:2006\) is there beside an Xbox pad",
            r"the Joy-Con \(057e:2006\) in port 2 is shown to Windows as an Xbox pad too",
            r"nothing comes from the Joy-Con \(057e:20\w\w\) any more", ""))
        wanted = {
            "halves": HalvesCounts(waiting=14, paired=11, disconnected=3, total=28),
            "halves-together": HalvesCounts(waiting=0, paired=2, total=2),
            "halves-mute": HalvesCounts(waiting=0, paired=1, total=2),
            "halves-grip": HalvesCounts(waiting=2, paired=2, silent_grip=1, silent_half=1, total=6),
            "halves-beside": HalvesCounts(waiting=0, paired=1, beside_xbox=1, also_xbox=1, total=3),
        }[mode]
        return [("PASS" if said == wanted else "FAIL", "port_report_pads_search", "what is said of the halves (one waits: %d, two "
                 "play: %d, a side of the grip is silent: %d, a half is: %d, they may be an Xbox pad: %d, they are one: %d, one fell silent: %d, all lines: %d)"
                 % said)]
    if (mode or "").startswith("playstation"):
        said = [(name, len(re.findall(words, errors.replace("\r", "")))) for name, words in (
            ("it plays", r"a PlayStation gamepad \(054c:0(?:ce6|9cc|ba0)\) plays in port \d"),
            ("it is there beside an Xbox pad", r"a PlayStation gamepad \(054c:0ce6\) is there beside an Xbox pad"),
            ("it is that one", r"the PlayStation gamepad \(054c:0ce6\) in port 1 is shown to Windows as an Xbox pad too"),
            ("its form is its own", r"a PlayStation gamepad \(054c:0ce6\) reports in a form of its own"),
            ("nobody knows it", r"gamepad library does not know"),
            ("its motors are kept", r"the PlayStation gamepad \(054c:09cc\) takes nothing for its motors"),
            ("it refuses them", r"the PlayStation gamepad \(054c:(?:09cc|0ce6)\) refuses what its motors are sent"),
            ("it fell silent", r"nothing comes from the PlayStation gamepad \(054c:0ce6\) any more"))]
        wanted = {
            "playstation": PlayStationCounts(playing=6, motors_held=1, motors_refused=1),
            "playstation-order": PlayStationCounts(playing=3),
            "playstation-beside": PlayStationCounts(playing=5, beside_xbox=3, also_xbox=1),
            "playstation-form": PlayStationCounts(playing=1, unknown_format=1),
            "playstation-wireless": PlayStationCounts(playing=6, disconnected=2),
            "playstation-crash": PlayStationCounts(playing=1),
            "playstation-kept": PlayStationCounts(playing=1),
            "playstation-adapter": PlayStationCounts(playing=3),
            "playstation-busy": PlayStationCounts(playing=4, motors_refused=1, disconnected=1),
        }[mode]
        return [("PASS" if tuple(n for _, n in said) == wanted else "FAIL", "port_report_pads_search",
                 "what is said of the pads (%s)" % ", ".join("%s: %d" % one for one in said))]
    if mode == "others":
        lines = re.findall(r"\((\w+:\w+)\) that its .* the one with (\w+) in its first word\.", errors.replace("\r", ""))
        if lines != [("1234:0003", "341200000300"), ("1234:0004", "341200000400")]:
            return [("FAIL", "port_host_other_gamepads", "says which line such a pad needs (%s)" % lines)]
        if "HALO2_PORT_GAMEPAD_MAP has" in errors:
            return joypad_line_checks(errors)
    if mode not in ("others", "others-playing"):
        return overflow_report_checks(output, errors, mode)
    kept = len(re.findall(r"a PlayStation gamepad \(054c:0ce6\) is plugged in, but another program keeps", errors))
    told = re.findall(r"^port runtime: gamepads: Windows has a gamepad or joystick \((\w+:\w+)\) that its gamepad library does not "
                      r"know and the port has no list of buttons for", errors.replace("\r", ""), re.M)
    if mode == "others":
        return [("PASS" if told == ["1234:0003", "1234:0004"] and kept == 2 else "FAIL", "port_host_other_gamepads",
                 "each pad the game cannot use is named once (%s; %d that another program keeps)" % (", ".join(told) or "none", kept))]
    return [("PASS" if not told and kept == 2 else "FAIL", "port_host_other_gamepads",
             "nothing is said of a pad the library does not know while another plays (%s; %d that another program keeps)" % (
                 ", ".join(told) or "none", kept))]


def written_code_report_checks(output, errors, mode):
    """In the memory test's crash way: the crash report's line (a read of
    address 0x10), and right after it the line that names the block, with
    the same address. In its way without addresses above 2 GB: the line
    that says what the game needs, once; in every other way, no such
    line."""
    if mode == "low":
        said = [line for line in errors.replace("\r", "").splitlines()
                if line.startswith(("port runtime: the game", "port runtime: the graphics memory"))]
        return [("PASS" if len(said) == 1 and LOW_MEMORY_LINE_RE.match(said[0]) else "FAIL", "XPhysicalAlloc",
                 "says once that the system gives the program no such address and that the game needs a 64-bit "
                 "Windows")]
    if mode != "crash":
        # the test asks for the two addresses again while it has them: that
        # is no fault of the host's
        return [("PASS" if "port runtime: the game's memory" not in errors and LOW_MEMORY_WORDS not in errors else "FAIL", "XPhysicalAlloc",
                 "says nothing where the memory can be had"),
                ("PASS" if "port runtime: the graphics memory's" not in errors else "FAIL",
                 "port_host_map_twin", "says nothing of its own block at the second address")]
    lines = errors.replace("\r", "").splitlines()
    at = [i for i, line in enumerate(lines) if CRASH_AT.match(line)]
    named = [WRITTEN_CODE_LINE_RE.match(line) for line in lines[at[0] + 1:at[0] + 2]] if at else []
    return [("PASS" if len(at) == 1 and named and named[0] and "; reading 0x00000010" in lines[at[0]] and
             named[0].group(1) == CRASH_AT.match(lines[at[0]]).group(1) else "FAIL",
             "port_host_code_memory_name", "a crash in written code is reported with the block's name and the "
             "address's place in it, right after the crash's line")]


# ---------------------------------------------------------------------------
# places_test.cpp

# places_test.cpp's runs: (what the run shows, its extra environment).
# PORT_TEST_SITS is where something of the host's sits and in how many of the
# program's first starts. On Linux what sits there in each start stays; on Windows a new process has its places before
# anything else is in it
PLACES_SITS = "the second view's place taken as the program starts"
PLACES_RUNS_LINUX = [
    (None, {}),
    (PLACES_SITS, {"HALO2_PORT_TEST_MODE": "once", "PORT_TEST_SITS": "f3800000 1", "PORT_TEST_AGAIN": "1"}),
    ("the first view's place taken", {"HALO2_PORT_TEST_MODE": "first", "PORT_TEST_SITS": "83800000 1", "PORT_TEST_AGAIN": "1"}),
    ("the game's memory taken", {"HALO2_PORT_TEST_MODE": "game", "PORT_TEST_SITS": "81000000 1", "PORT_TEST_AGAIN": "1"}),
    ("taken in three starts", {"HALO2_PORT_TEST_MODE": "three", "PORT_TEST_SITS": "f3800000 3", "PORT_TEST_AGAIN": "3+"}),
    ("no leave to choose the layout", {"HALO2_PORT_TEST_MODE": "no-leave", "PORT_TEST_SITS": "f3800000 2",
                                       "PORT_TEST_AGAIN": "2+", "PORT_TEST_NO_PERSONALITY": "1"}),
    ("a stack of 200 MB allowed and the layout not random", {"HALO2_PORT_TEST_MODE": "stack", "PORT_TEST_AGAIN": "1"}),
    ("the program's own status", {"HALO2_PORT_TEST_MODE": "status", "PORT_TEST_SITS": "f3800000 1", "PORT_TEST_AGAIN": "1"}),
    ("taken in every start", {"HALO2_PORT_TEST_MODE": "lacking", "PORT_TEST_SITS": "f3800000 1000", "PORT_TEST_AGAIN": "20"}),
    ("no leave to start again", {"HALO2_PORT_TEST_MODE": "no-start", "PORT_TEST_AGAIN": "0", "PORT_TEST_NO_START": "1"}),
    ("the first view's place taken in every start", {
        "HALO2_PORT_TEST_MODE": "lacking-first", "PORT_TEST_SITS": "83800000 1000", "PORT_TEST_AGAIN": "20",
        "PORT_TEST_FIXED_LAYOUT": "1"}),
    ("no memory that two addresses can show", {"HALO2_PORT_TEST_MODE": "refused", "PORT_TEST_NO_SHARED_MEMORY": "1"}),
]
PLACES_RUNS_WINDOWS = [
    (None, {"PORT_TEST_AGAIN": "0"}),
    (PLACES_SITS, {"HALO2_PORT_TEST_MODE": "once", "PORT_TEST_SITS": "f3800000 1000", "PORT_TEST_AGAIN": "1"}),
    ("the first view's place taken", {"HALO2_PORT_TEST_MODE": "first", "PORT_TEST_SITS": "83800000 1000", "PORT_TEST_AGAIN": "1"}),
    ("the game's memory taken", {"HALO2_PORT_TEST_MODE": "game", "PORT_TEST_SITS": "81000000 1000", "PORT_TEST_AGAIN": "1"}),
    ("the program's own status", {"HALO2_PORT_TEST_MODE": "status", "PORT_TEST_SITS": "f3800000 1000", "PORT_TEST_AGAIN": "1"}),
    ("a crash after the new start", {"HALO2_PORT_TEST_MODE": "crash", "PORT_TEST_SITS": "f3800000 1000", "PORT_TEST_AGAIN": "1"}),
    ("Ctrl+C after the new start", {"HALO2_PORT_TEST_MODE": "interrupt", "PORT_TEST_SITS": "f3800000 1000",
                                    "PORT_TEST_AGAIN": "1"}),
    ("the first process ended from outside", {"HALO2_PORT_TEST_MODE": "ended", "PORT_TEST_SITS": "f3800000 1000",
                                              "PORT_TEST_AGAIN": "1"}),
    ("the text window closed, the first process asked first", {
        "HALO2_PORT_TEST_MODE": "closed", "PORT_TEST_SITS": "f3800000 1000", "PORT_TEST_AGAIN": "1"}),
    ("started by a shortcut's key", {"HALO2_PORT_TEST_MODE": "key", "PORT_TEST_SITS": "f3800000 1000", "PORT_TEST_KEY": "1",
                                     "PORT_TEST_AGAIN": "1"}),
    ("on a Windows that knows one job for a process", {"HALO2_PORT_TEST_MODE": "one-job", "PORT_TEST_SITS": "f3800000 1000",
                                                       "PORT_TEST_ONE_JOB": "1", "PORT_TEST_AGAIN": "1"}),
    ("taken in three new processes from their making", {"HALO2_PORT_TEST_MODE": "stopped", "PORT_TEST_SITS": "f3800000 1000",
                                                        "PORT_TEST_STOPPED": "3", "PORT_TEST_AGAIN": "4"}),
    ("taken in every new process", {"HALO2_PORT_TEST_MODE": "lacking", "PORT_TEST_SITS": "f3800000 1000",
                                    "PORT_TEST_STOPPED": "1000", "PORT_TEST_AGAIN": "20"}),
    ("the first view's place taken in every new process", {
        "HALO2_PORT_TEST_MODE": "lacking-first", "PORT_TEST_SITS": "83800000 1000", "PORT_TEST_STOPPED": "1000",
        "PORT_TEST_AGAIN": "20"}),
    ("taken from its first byte on, and all new starts made before", {
        "HALO2_PORT_TEST_MODE": "lacking", "PORT_TEST_SITS": "f3140000 1000", "PORT_TEST_AGAIN": "20",
        "HALO2_PORT_START_AGAIN": "20 other memory of the program sits there"}),
]
# the stack's room a run is given (its soft limit, in bytes), by mode, with
# the host's address randomisation off: the libraries then lie in the second
# view's place every time, until the runtime lowers the limit
PLACES_STACK = {"stack": 200 << 20, "no-start": 200 << 20}
PLACES_STATUS = {"status": 37, "lacking": 2, "lacking-first": 2, "refused": 2, "no-start": 2, "ended": 41, "closed": 42}
# the runs whose standard error is read this many seconds after their end:
# a second process that is still there says so on it
PLACES_LATE = {"ended": 4, "closed": 4}
# the words a test is started with
TEST_WORDS = {"places_test.cpp": ["a word", 'a "quoted\\ one\\', ""]}
PLACES_HOLDER = r"\S.* sits there"
PLACES_AGAIN_RE = re.compile(r"^port runtime: a fixed place of the program was taken as it started \((%s)\), so it started "
                             r"again by itself and has it now \((\d+) more starts?\)$" % PLACES_HOLDER, re.M)
# (by the mode of the run)
PLACES_LACKING_RE = {mode: re.compile(r"^port runtime: %s; the game cannot run without it\. \S.*\.$" % words, re.M) for mode, words in (
    ("lacking", r"the graphics memory's fixed place \(0xf314[05]000 to 0xf4000000\) is taken: %s, after 20 more starts" % PLACES_HOLDER),
    ("lacking-first",
     r"the graphics memory's fixed place \(0x8314[05]000 to 0x84000000\) is taken: %s, after 20 more starts" % PLACES_HOLDER),
    ("no-start", r"the graphics memory's fixed place \(0xf314[05]000 to 0xf4000000\) is taken: %s" % PLACES_HOLDER),
    ("refused", r"the system gave no memory for the graphics \(Operation not permitted\)"))}


def places_line_checks(output, errors, mode):
    """the runtime's words on its fixed places: on Windows one line when the
    program had to start again, on Linux, where a start in some dozen does,
    none; one that says what sits there and that the game cannot run when no
    start helped, or why there is no memory for a place; and nothing else"""
    errors = errors.replace("\r", "")
    said = [line for line in errors.splitlines() if line.startswith("port runtime: ")]
    host = re.search(r"^on (Linux|Windows), (\d+) more starts$", output, re.M)
    lacking = PLACES_LACKING_RE.get(mode)
    told = {name: len(line.findall(errors)) for name, line in PLACES_LACKING_RE.items()}
    new = 1 if host and host.group(1) == "Windows" and host.group(2) != "0" and not lacking else 0
    lines = PLACES_AGAIN_RE.findall(errors)
    checks = [("PASS" if host and len(lines) == new and (not new or lines[0][1] == host.group(2)) else "FAIL",
               "port_host_places_again", "the standard error says so once on Windows, and not on Linux"),
              ("PASS" if (told[mode] == 1 if lacking else not any(told.values())) else "FAIL", "port_host_map_twin",
               "says once what sits in the place when no start helped, or why there is no memory for it, else nothing"),
              ("PASS" if len(said) == new + (1 if lacking else 0) else "FAIL", "port_host_places", "and nothing else is said")]
    if mode == "interrupt":
        checks.append(("PASS" if errors.count("port windows: Ctrl+C; the program ends through exit") == 1 else "FAIL",
                       "port_host_places_again", "one of the two processes answers Ctrl+C"))
    if mode == "ended":
        checks.append(("FAIL" if "the second process still runs" in errors else "PASS",
                       "port_host_places_again", "the second process ends with the first"))
    if mode == "closed":
        checks.append(("PASS" if "the second process goes on" in errors and "the first process did not answer" not in errors
                       and "could not be made" not in errors else "FAIL", "port_host_places_again",
                       "at the text window's closing the second process is not ended with the first"))
    if mode == "crash":
        checks.append(("PASS" if errors.count("port windows: crash: exception 0xc0000005") == 1 else "FAIL",
                       "port_host_places_again", "a crash is reported once"))
    return checks


# ---------------------------------------------------------------------------
# gamepad_first_test.cpp

# who is player one: a run for each way to begin, as the first press comes once in a program
FIRST_RUNS = [(shows, {"HALO2_PORT_TEST_MODE": mode}) for shows, mode in (
    ("a gamepad that comes late, pressed first", "keyboard-first"), ("one that was there, and a key first", "gamepad-first"),
    ("one that was there, pressed first", "same"), ("one pressed for another program", "away"),
    ("one alone, and another long after", "alone"), ("the first one pulled out before any press", "gone"),
    ("one that comes with its button held", "unknown"))]

# ---------------------------------------------------------------------------
# finish_test.cpp

# finish_test.cpp's runs, on both hosts: the program ended in the middle of
# a save, by what (HALO2_PORT_TEST_MODE), and how long the end may wait, in
# milliseconds (files.c: 250 quiet after a save, no new one after 1,000,
# 3,000 at most), with room for a busy host above and for the clocks'
# rounding below
FINISH_RUNS = [
    ("the window closed in the middle of a save", {"HALO2_PORT_TEST_MODE": "window"}),
    ("the program ended in the middle of a save", {"HALO2_PORT_TEST_MODE": "exit"}),
    ("one save after another without end", {"HALO2_PORT_TEST_MODE": "again"}),
    ("a map copied, no save", {"HALO2_PORT_TEST_MODE": "copy"}),
    ("a save nobody goes on with", {"HALO2_PORT_TEST_MODE": "stuck"}),
    ("the first write of all by an exit-time function", {"HALO2_PORT_TEST_MODE": "late"}),
]
FINISH_STATUS = {"window": 0xC000013A, "exit": 38, "again": 38, "copy": 38, "stuck": 38, "late": 38}
FINISH_WAITS = {"exit": (240, 3000), "again": (990, 3000), "copy": (0, 990), "stuck": (2990, 9000)}
FINISH_PIECES, FINISH_WORDS, FINISH_MARK = 16, 64, b"WHOLE SAVE\0"


def finish_save(path):
    """the number of a whole save finish_test.cpp wrote, or what is wrong"""
    data = path.read_bytes()
    body = FINISH_PIECES * FINISH_WORDS * 4
    numbers = sorted({int.from_bytes(data[i:i + 4], "little") for i in range(0, min(len(data), body), 4)})
    if len(data) != body + len(FINISH_MARK) or data[body:] != FINISH_MARK or len(numbers) != 1:
        return "cut: %d bytes, of the saves %s" % (len(data), numbers)
    return numbers[0]


def finish_file_checks(root, output, mode):
    """what the player finds after finish_test.cpp has ended: the save under
    way is whole and the new one, the next has its file if it has its
    folder, and the end waited as long as it had to and no longer"""
    checks = []
    drive = next((d for d in (root / "u", root / "U") if d.is_dir()), root / "u")
    if mode in ("window", "exit", "again"):
        found = finish_save(drive / "profile")
        checks.append(("PASS" if found in (range(2, 10000) if mode == "again" else (2,)) else "FAIL", "WriteFile",
                       "the save under way at the end is whole, and the new one%s" % (
                           "" if isinstance(found, int) else " (%s)" % found)))
    if mode in ("window", "exit"):
        folders = [f for f in drive.iterdir() if f.is_dir() and (f / "SaveMeta.xbx").exists() or
                   f.is_dir() and any(f.iterdir())]
        files = [finish_save(f / "profile") if (f / "profile").exists() else "no file" for f in folders]
        checks.append(("PASS" if files == [3] else "FAIL", "XCreateSaveGame",
                       "a save made at the end has its folder and its whole file%s" % (
                           "" if files == [3] else " (%s)" % files)))
    if mode == "late":
        said = "a save at the end is made" in output
        found = finish_save(drive / "late") if (drive / "late").exists() else "no file"
        checks.append(("PASS" if said and found == 4 else "FAIL", "port_writing_begin",
                       "a file an exit-time function writes is whole, while another thread begins the first of "
                       "all%s" % ("" if said and found == 4 else " (%s)" % found)))
    if mode in FINISH_WAITS:
        least, most = FINISH_WAITS[mode]
        said = re.search(r"^the end waited (\d+) ms$", output, re.M)
        checks.append(("PASS" if said and least <= int(said.group(1)) <= most else "FAIL", "port_files_finish",
                       "the end waits %d to %d ms%s" % (least, most, "" if said and least <= int(said.group(1)) <= most else
                                                       " (%s)" % (said.group(1) if said else "no line"))))
    return checks


# ---------------------------------------------------------------------------
# log_test.cpp

# its runs on both systems, and each one's own
LOG_RUNS = [
    ("past the limit, twice", {"HALO2_PORT_TEST_MODE": "long", "HALO2_PORT_LOG_MB": "1"}),
    ("two threads at once", {"HALO2_PORT_TEST_MODE": "two", "HALO2_PORT_LOG_MB": "1"}),
    ("no setting", {"HALO2_PORT_TEST_MODE": "whole"}),
    ("no limit", {"HALO2_PORT_TEST_MODE": "whole", "HALO2_PORT_LOG_MB": "0"}),
    ("a limit that is no number", {"HALO2_PORT_TEST_MODE": "wrong", "HALO2_PORT_LOG_MB": "1 MB"}),
    ("a crash while the middle is taken out", {"HALO2_PORT_TEST_MODE": "crash", "HALO2_PORT_LOG_MB": "1"}),
    ("the settings of the start", {
        "HALO2_PORT_TEST_MODE": "whole", "HALO2_PORT_LOG_MB": "0", "HALO2_PORT_RASTER_HALF": "1", "HALO2_PORT_DRAW_FRAMES": "10s",
        "HALO2_PORT_WIDESCREEN": "1", "HALO2_PORT_SOUND_OUTPUT": "auto", "HALO2_PORT_VULKAN_PIPELINES": "1024,2.5",
        "HALO2_PORT_VULKAN_DEVICE": "someone", "HALO2_PORT_LANGUAGE": "", "HALO2_PORT_SHAPES": "folder/of/somebody",
        "PORT_ONLINE_ADDRESS": "192.0.2.7",
        # (files too, each by a name that could be a plain word)
        "PORT_ONLINE_MENU_PAD": "somebody", "HALO2_PORT_RASTER_CENSUS": "somebody", "HALO2_PORT_VISIBILITY_LOG": "somebody",
        "HALO2_PORT_PASSED_OVER": "somebody",
        # (any text, a name that no setting has, and a folder where a word belongs)
        "PORT_ONLINE_HEADSET_TALK": "somebody", "HALO2_PORT_VULCAN_CARD": "somebody", "HALO2_PORT_WINDOW_FIT": "/of/somebody"}),
]
LOG_SETTINGS = "port runtime: this game's settings: "
LOG_RUNS_WINDOWS = LOG_RUNS + [
    ("a crash while a cut never ends", {"HALO2_PORT_TEST_MODE": "endless", "HALO2_PORT_LOG_MB": "1"}),
]
LOG_RUNS_LINUX = LOG_RUNS + [
    ("no place for a log", {"HALO2_PORT_TEST_MODE": "memory", "HALO2_PORT_LOG_MB": "1"}),
]
# the first and the last line of the Windows start-up's report of a crash
LOG_CRASH_WINDOWS = re.compile(r"\nport windows: crash: exception 0xc0000005 .*\nport windows: the program crashed: .*\n\Z", re.S)
LOG_LINE = re.compile(r"([ab])(\d{7}) [a-z]{90}\n")
LOG_CUT = re.compile(r"port runtime: the log had grown past 1 MB: (\d+) KB of lines are left out here "
                     r"\(HALO2_PORT_LOG_MB says how long it may get\)\n")


def log_file_checks(root, output, mode):
    """the log log_test.cpp left: its length; whole lines alone; the first
    ones and the last ones, with nothing missing in either part; one line
    between them that says how much is"""
    whole = (root / "log.txt").read_bytes()
    text = whole.replace(b"\r\n", b"\n").decode(errors="replace")
    cuts = list(LOG_CUT.finditer(text))
    begin, end = (text[:cuts[0].start()], text[cuts[0].end():]) if cuts else (text, "")
    numbers = [[(m.group(1), int(m.group(2))) for m in LOG_LINE.finditer(part)] for part in (begin, end)]
    # what is left of a part when its own lines are taken out: the runtime's
    # others, whole
    others = [line for part in (begin, end) for line in LOG_LINE.sub("", part).split("\n") if line]
    strange = [line[:60] for line in others if not line.startswith(("port runtime: ", "port test: ", "port windows: "))]
    follow = [all(b == a + 1 for a, b in zip(row, row[1:]))
              for part in numbers for who in "ab" for row in [[n for w, n in part if w == who]]]
    last = {who: max([n for part in numbers for w, n in part if w == who] or [0]) for who in "ab"}
    if mode == "endless":
        # (the cut's own last part is behind the first by then, and the crash's lines behind that)
        return [("PASS" if LOG_CRASH_WINDOWS.search(text) else "FAIL", "port_log_settle",
                 "a crash's lines are written after two seconds when a cut does not end")]
    checks = [(not strange, "every line of the log is whole" + ("; not: %r" % strange[:3] if strange else "")),
              (all(follow), "no line is missing within a part of it")]
    settings = [line[len(LOG_SETTINGS):] for line in begin.split("\n") if line.startswith(LOG_SETTINGS)]
    given = set(settings[0].split(", ")) if settings else set()
    checks.append((len(settings) == 1 and {"HALO2_PORT_ROOT (given)", "HALO2_PORT_TEST_MODE=" + mode} <= given,
                   "one line says which settings the game was started with"))
    if any(word.startswith("HALO2_PORT_RASTER_HALF") for word in given):
        checks += [({"HALO2_PORT_RASTER_HALF=1", "HALO2_PORT_WIDESCREEN=1", "HALO2_PORT_SOUND_OUTPUT=auto",
                     "HALO2_PORT_VULKAN_PIPELINES=1024,2.5", "HALO2_PORT_DRAW_FRAMES=10s"} <= given,
                    "its numbers and plain words are there"),
                   ({"HALO2_PORT_VULKAN_DEVICE (given)", "HALO2_PORT_SHAPES (given)", "PORT_ONLINE_ADDRESS (given)"} <= given and
                    not re.search(r"someone|somebody|192\.0", text) and "HALO2_PORT_LANGUAGE" not in text,
                    "a name, a folder, a file and an address are not, nor a setting that is empty")]
    if mode in ("whole", "wrong"):
        checks.append((("HALO2_PORT_LOG_MB is no whole number" in text) == (mode == "wrong"),
                       "a setting that is no number is said" if mode == "wrong" else "nothing is said of the setting"))
        checks += [(not cuts and last["a"] == 20000 and numbers[0][0] == ("a", 1), "the whole log is there")]
        return [("PASS" if good else "FAIL", "port_log_watch", what) for good, what in checks]
    want = {"long": 60010, "memory": 60010, "crash": 60000, "two": 30000}[mode]
    bytes_per_line = 101 if b"\r\n" in whole else 100
    written = bytes_per_line * (last["a"] + last["b"])
    kept = bytes_per_line * sum(map(len, numbers))
    said = int(cuts[0].group(1)) * 1024 if cuts else 0
    checks += [
        # (and the ten lines after the last look)
        (len(whole) <= (1 << 20) + 2000, "the log is no longer than its limit (%d bytes)" % len(whole)),
        (len(cuts) == 1, "one line says that some are left out (%d do)" % len(cuts)),
        # of two threads either may write the first line
        (numbers[0][:1] in ([[("a", 1)], [("b", 1)]] if mode == "two" else [[("a", 1)]]) and 2000 < len(numbers[0]) < 2700,
         "its beginning stays (%d lines)" % len(numbers[0])),
        (last["a"] == want and last["b"] == (want if mode == "two" else 0) and len(numbers[1]) > 2000,
         "and its end (%d lines)" % len(numbers[1])),
        (abs(written - kept - said) < 4096, "the line says how much (%d KB; %d are)" % (said >> 10, (written - kept) / 1024))]
    if mode == "crash":
        checks.append((re.search(r"\nport runtime: the game crashed: .*\n\Z", text) is not None or
                       LOG_CRASH_WINDOWS.search(end) is not None, "the crash's lines are there and the last ones"))
    if mode == "memory":
        checks.append((text.endswith("\nport test: the last line\n"), "the lines go from the memory to the log"))
    return [("PASS" if good else "FAIL", "port_log_watch", what) for good, what in checks]


# ---------------------------------------------------------------------------
# time_stamp_test.cpp

def counter_reading_checks(root, output, mode):
    """the processor's counter in the whole of the game's source: each file
    that names the instruction is built. A reading calls port_time_stamp, or
    port_time_stamp_in_place right behind the instruction. For a header that
    names it and is in none of those files, the first file that includes it is
    built too, so that no reading passes unseen"""
    naming = {}
    for base in ("src", "include"):
        for path in (tools.ROOT / base).rglob("*"):
            if path.suffix in (".cpp", ".h") and path.is_file():
                text = re.sub(r"//[^\n]*|/\*.*?\*/", " ", path.read_text(errors="replace"), flags=re.S)
                if re.search(r"\brdtsc\b", text):
                    naming[path] = set(re.findall(r'#include\s*[<"]([^">]+)[">]', text))
    files = sorted(path for path in naming if path.suffix == ".cpp")
    included = set().union(*(naming[path] for path in files))
    wrong = []
    for header in sorted(path.name for path in naming if path.suffix == ".h" and path.name not in included):
        line = re.compile(r'^\s*#include\s*"%s"' % re.escape(header), re.M)
        user = next((path for path in sorted((tools.ROOT / "src").glob("*.cpp"))
                     if line.search(path.read_text(errors="replace"))), None)
        if user is None:
            wrong.append("%s is in no file" % header)
        elif user not in files:
            files.append(user)

    command = tools.game_cxx()

    def readings(path):
        p = subprocess.run(command + ["-S", str(path.relative_to(tools.ROOT)), "-o", "-"], cwd=tools.ROOT, capture_output=True, text=True)
        if p.returncode:
            return 0, 0
        direct = len(re.findall(r"\bcalll?\s+port_time_stamp\b", p.stdout))
        return (direct + len(re.findall(r"\brdtsc\b", p.stdout)),
                direct + len(re.findall(r"\brdtsc\s+calll?\s+port_time_stamp_in_place\b", p.stdout)))

    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        found = list(pool.map(readings, files))
    wrong += ["%s: %d of %d" % (path.name, right, all_of_them) for path, (all_of_them, right) in zip(files, found)
              if not all_of_them or right != all_of_them]
    return [("FAIL" if wrong or not files else "PASS", "port_time_stamp_in_place",
             "every reading is the console's in the %d game files that name the instruction%s" % (
                 len(files), " (%s)" % "; ".join(wrong) if wrong else ""))]


# ---------------------------------------------------------------------------
# settings_file_test.cpp: the runs ask settings_test for the files and what each has to give. Import it here when needed,
# since other folders' tools load these modules without it on their path.

SETTINGS_TEST = "settings_file_test.cpp"


class SettingsRun:
    """one run of the settings file's test: its file is put into the root, and what it said and left is looked at"""

    def __init__(self, extra, root, prefix=""):
        import settings_test
        self.test, self.extra, self.root, self.prefix = settings_test, extra, root, prefix
        self.limit = settings_test.put_file(extra, root, prefix)

    def program(self, program):
        return self.test.program_for(self.extra, self.root, program)

    def checks(self, output, errors):
        return self.test.run_checks(self.extra, self.root, self.prefix, output, errors)


# ---------------------------------------------------------------------------

def runs_of(test, runs, windows=False):
    """a test's runs, by the table for its system: [(what a run shows, its extra environment)]"""
    if test == SETTINGS_TEST:
        import settings_test
        return settings_test.runs(windows)
    return runs.get(test, [(None, {})])


def run_settings(extra, root, small, prefix=""):
    """a run's extra environment with ROOT and SMALL put in"""
    return {name: prefix + small if value == "SMALL" else
            prefix + str(root) + value[4:] if value.startswith("ROOT") else value for name, value in extra.items()}


# after a run: from its folder, its output and its mode
FILE_CHECKS = {"time_stamp_test.cpp": counter_reading_checks,
               "finish_test.cpp": finish_file_checks, "log_test.cpp": log_file_checks}
# from its output, its standard error and its mode
ERROR_CHECKS = {"memory_test.cpp": written_code_report_checks, "places_test.cpp": places_line_checks,
                "sse_fixup_test.cpp": fixup_report_checks, "console_test.cpp": console_line_checks,
                "map_packs_test.cpp": pack_line_checks,
                "drives_test.cpp": drives_line_checks, "files_test.cpp": user_folder_line_checks,
                "gamepad_windows_test.cpp": gamepad_line_checks, "gamepad_test.cpp": closed_gamepad_checks,
                "gamepad_twice_test.cpp": closed_gamepad_checks, "gamepad_map_test.cpp": map_line_checks}
