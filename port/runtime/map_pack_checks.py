"""port/runtime/map_pack_checks.py: what the log has to say in the runs of map_packs_test.cpp.

PACK_RUNS has the runs, and make_pack_folder makes the pack that is there before one begins. pack_line_checks holds the
log's lines about map packs (map_packs.c, map_pack_records.c, map_pack_maps.c, map_pack_entries.c) against the packs that the
test makes: what a player reads of each fault, and what a helper reads of each pack. It gives a list of (PASS or FAIL,
the call, what)."""

import binascii
from itertools import zip_longest
import os
import re
import struct

import report_cases

# The log's lines about the packs that the test makes, in the order of their folders. A pack's lines: what its files are
# (FILES, by what they hold), then one for each record in them and for what is no record; {n} is the pack's number.
FILES = {
    "alone": "patch.lvl has 185340 bytes (1 records and 0 bytes), there is no patch_v3.lvl",
    "short": "patch.lvl has 100 bytes (0 records and 100 bytes), there is no patch_v3.lvl",
    "none": "there is no patch.lvl and no patch_v3.lvl in it",
    "later": "patch_v3.lvl has %d bytes (%d records and %d bytes), patch.lvl has 185340",
    "later alone": "patch_v3.lvl has 556020 bytes (3 records and 0 bytes), there is no patch.lvl"}
# The length of a record, and byte offsets in it and in a map's header (map_pack_layout.h).
RECORD = 185340
PATCH_SUM, PATCH_KIND, PATCH_MAP_PATH, PATCH_MAP_ID = 0x4, 0x8, 0xc, 0x10c
MAP_VERSION, MAP_LENGTH, MAP_BUILD, MAP_NEEDS, MAP_FOOTER = 0x4, 0x8, 0x120, 0x174, 0x7fc
SHARED_MAP = 1  # second in the header's list of shared files
FACTS = "Its file has 4096 bytes, version 8, this game's build, goes with the shared files here."
LISTED, NO_MATCH = " The menu lists it.", " The menu lists it. No match on it can begin."
UNTIL_FINISHED = " until the player has finished the campaign's last level."
HIDDEN = " The menu hides it" + UNTIL_FINISHED


def patch_v3_file_summary(size):
    return FILES["later"] % (size, size // RECORD, size % RECORD)


def record_line(number, rest=FACTS + LISTED, at=0):
    return "pack {n}, byte %d: type 2, kind 1, sum right, map %d. %s" % (at, number, rest)


def letters_line(letter, at, rest=FACTS + LISTED):
    """the record of a map that the test calls by a letter"""
    return record_line(71000 + ord(letter), rest, at)


def silent_map_line(number, more=""):
    """the line of a map that is left out: no record names its file, and the file has nothing for the menu. NUMBER is the
    file's number in the pack, and MORE is what the log says of patch_v3.lvl"""
    return "pack {n}, map file %d: no record names it. %s What it says of itself makes no record: it has no scenario.%s " \
        "Left out." % (number, FACTS, more)


def map_files(count):
    return "%d map file%s" % (count, "" if count == 1 else "s")


# what a player reads of a pack with a fault
FAULTS = {
    "too deep": "it lies too many folders deep. Move the folder that has patch.lvl straight into the folder content.",
    "packed": "it is still packed into one file, such as a ZIP. Unpack that file, so that patch.lvl and the maps lie in this folder.",
    "no list": "there is no patch.lvl in it. Copy the pack again, with all its files, or take the folder out if it is none.",
    "bad list": "its patch.lvl or patch_v3.lvl is damaged. Copy the pack again, with all its files.",
    "unknown list": "its patch.lvl or patch_v3.lvl is of a kind that this version of the game does not know, and its maps do not say "
                    "enough of themselves. Copying the pack again will hardly help. Take the pack out, and please send a report: "
                    "its numbers can help.",
    "no map": "the file of one of its maps is missing. Copy the pack again, with all its files.",
    "bad map": "the file of one of its maps is not whole. Copy the pack again.",
    "version": "one of its maps is for another version of the game than your disc's, and no match on it can begin. Take the pack "
               "out, or play its other maps.",
    "disc": "one of its maps goes with other shared map files than the ones in your maps folder, and no match on it can begin. Take "
            "the pack out, or play its other maps.",
    "left out": "one of its maps is not in the menu: no file of the pack says in a form that the port knows what the menu has to "
                "show for it. Copying the pack again will hardly help. You can play its other maps. Please send a report: its numbers "
                "can help.",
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
        "pack {n}, byte 0: 185340 bytes are no record: type 2, kind 3, sum right."], "unknown list"),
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
    ("d/content/z1 five.map", patch_v3_file_summary(5 * RECORD), 5,
     [letters_line(letter, i * RECORD) for i, letter in enumerate("abcde")], None),
    ("d/content/z2 one bad record", patch_v3_file_summary(3 * RECORD), 3, [
        letters_line("f", 0), "pack {n}, byte 185340: 185340 bytes are no record: type 2, kind 1, sum wrong.",
        letters_line("h", 2 * RECORD), silent_map_line(2)], "bad list"),
    ("d/content/z3 bytes in front", patch_v3_file_summary(18 + 2 * RECORD), 2, [
        "pack {n}, byte 0: 18 bytes are no record: type 2, kind %d, too short." % int.from_bytes(b"e a ", "little"),
        letters_line("i", 18), letters_line("j", 18 + RECORD)], None),
    ("d/content/z4 cut short", patch_v3_file_summary(RECORD + 100000), 2, [
        letters_line("k", 0), "pack {n}, byte 185340: 100000 bytes are no record: type 2, kind 1, too short.",
        silent_map_line(2)], "bad list"),
    ("d/content/z5 a map missing", patch_v3_file_summary(2 * RECORD), 1, [
        letters_line("m", 0), letters_line("n", RECORD, "Its file is not in the folder. Left out.")], "no map"),
    ("d/content/z6 longer records", patch_v3_file_summary(2 * (RECORD + 320)), 2, [
        "pack {n}, byte 0: 371320 bytes are no record: type 2, kind 1, sum right for 185660 bytes.",
        "pack {n}: patch_v3.lvl gives no map that can be used: patch.lvl has 185340 bytes (1 records and 0 bytes).",
        letters_line("o", 0).replace("{n}, ", "{n}, patch.lvl, "),
        "pack {n}, patch_v3.lvl: its first numbers are 2, a sum, 1, letters.",
        "pack {n}, map file 1: its path begins at byte 12 of patch_v3.lvl, and its own file does not say its number.",
        "pack {n}, map file 2: its path begins at byte 185672 of patch_v3.lvl, and its own file does not say its number.",
        silent_map_line(2, " Nor does patch_v3.lvl: the map's file does not say its number.")], "left out"),
    ("d/content/z7 alone", FILES["later alone"], 3, [
        letters_line("a", 0, FACTS + " Left out: pack 13 has the same map."), letters_line("q", RECORD),
        letters_line("q", 2 * RECORD, FACTS + " Left out: pack {n} has the same map."),
        "pack {n}: no record names 1 of its map files."], None),
    ("d/content/z8 a drive.zip/a/b/pack", FILES["alone"], 1, [letters_line("s", 0)], None),
    ("d/content/z9 too deep", FILES["none"], 0, [], "too deep"),
    ("d/content/zip in a folder", FILES["none"], 0, ["1 packed file, such as a ZIP, beside the packs. The game reads only what is "
                                                     "unpacked."], "packed"),
    ("t/content", FILES["alone"], 1, [letters_line("u", 0)], None)]
# One of the first 23 maps replaces a disc map, so only 22 use a new place.
REMAINING_PLACES = 38 - 22
MANY_PACKS = [("t/content/many %02d" % i, FILES["alone"], 1, [record_line(80000 + i)],
               None if i < REMAINING_PLACES else "no place") for i in range(40)]

NO_PACKS_LINES = [
    "none found. Each needs a folder of its own in the folder content, with all its files in it: patch.lvl, patch_v3.lvl where it has "
    "one, and its maps.",
    "none found.",
    "fault: there is no pack among these files. Each needs a folder of its own there, with all its files as they are, and not packed "
    "into one. The folder: {root}/t/content"]
HIDES_ONE = " The menu hides 1" + UNTIL_FINISHED


def pack_lines(packs):
    """Return the lines after the first line of the log, grouped into faults and details about each pack.
    {root} stands for the folder the test writes in."""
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


# PACK_LINES holds the complete logs for an empty folder, a folder with an unrelated file,
# packs with patch.lvl alone, and those packs together with packs that use patch_v3.lvl.
# The last search fills the log. MANY_FIRST checks its summary and many_pack_lines checks
# the lines that fit. One of the 63 maps replaces a disc map, leaving 38 places for the other 62.
PACK_LINES = [
    NO_PACKS_LINES,
    all_pack_lines("14 found with 8 maps, 3 of them good." + HIDES_ONE + " Something is wrong with 4 of the packs, and the menu "
                   "says so.", FIRST_PACKS + SAME_PACK),
    all_pack_lines("25 found with 23 maps, 18 of them good." + HIDES_ONE + " Something is wrong with 9 of the packs, and the menu "
                   "says so.", FIRST_PACKS + LATER_PACKS + SAME_PACK)]
MANY_FIRST = re.compile(r"65 found with 63 maps, 58 of them good\." + re.escape(HIDES_ONE) + r" The menu has 38 places for "
                        r"them, and none for 24\. Something is wrong with 9 of the packs, and the menu says so\. (\d+) lines "
                        r"on them are left out here\.")


# PACK_RUNS starts with the ordinary test run. The other runs check the player's files at startup.
# Four runs put one pack in the right place or in a "content" folder the game does not read.
# Its map needs a missing shared file. ELSEWHERE gives the words the log uses for each wrong place.
# The last run puts a ZIP file in the maps folder and has no "content" folder.
# The path to the game copy is LONG_PATH characters long, so the path to a "content" folder
# inside its maps folder does not fit.
IN_PLACE, IN_LONG_PATH, LONG_PATH = "in its place", "in a long path", 1013
ELSEWHERE = {"beside the program": "beside its program", "with the saves": "with your saves", "in maps": "inside the maps folder"}
PACK_RUNS = [(None, {})] + [("the look before the game, a pack %s" % mode, {"HALO2_PORT_TEST_MODE": mode, "HALO2_PORT_DATA_CHECK": "1"})
                            for mode in (IN_PLACE, *ELSEWHERE)] + [
    ("the look before the game, a ZIP file %s" % IN_LONG_PATH,
     {"HALO2_PORT_TEST_MODE": IN_LONG_PATH, "HALO2_PORT_DATA_CHECK": "1", "HALO2_PORT_DRIVE_D": "LONG"})]
LOOK_PACK = ("d/content/a pack", FILES["alone"], 1, [record_line(
    70001, "Its file has 4096 bytes, version 8, this game's build, needs shared.map, which cannot be read." + NO_MATCH)], "disc")
ELSEWHERE_LINES = [
    "none found.",
    "fault: the game does not read the folder content %s. Its place is beside the maps folder of your copy of the game: move it "
    "there. The folder: {root}/d/content"]


def long_folder(root):
    """a folder in ROOT whose path has as many letters as LONG_PATH"""
    path = root + "/d"
    while len(path) < LONG_PATH:
        path += "/" + "x" * min(200, LONG_PATH - len(path) - 1)
    return path


def make_pack_folder(program, root, mode, prefix=""):
    """Create the pack or ZIP file for a check of the player's files and return the program path to run.
    For a pack beside the program, link the program into ROOT and return that path.
    PREFIX is the part the program sees before the host path. Other tests keep their original program path."""
    if program.stem != "map_packs_test" or not mode:
        return program
    if mode == IN_LONG_PATH:
        maps = long_folder(prefix + str(root))[len(prefix):] + "/maps"
        os.makedirs(maps)
        with open(maps + "/a pack.zip", "wb") as file:
            file.write(b"PK")
        return program
    # (the folder's name in another case where the port has to find it itself)
    folder = {IN_PLACE: root / LOOK_PACK[0], "beside the program": root / "program" / "Content" / "a pack",
              "with the saves": root / "CONTENT" / "a pack", "in maps": root / "d" / "maps" / "content" / "a pack"}[mode]
    make_look_pack(folder)
    if mode != "beside the program":
        return program
    beside = root / "program" / program.name
    in_emulator = program.with_name(program.name + ".arm")
    if in_emulator.exists():        # PROGRAM is a script then, which starts the file beside it with this name (arm_test.py)
        os.link(in_emulator, beside.with_name(in_emulator.name))
    os.link(program, beside)
    return beside


def make_look_pack(folder, number=0):
    """the pack of such a run: a patch.lvl with one record, and its map, whose number is this much above the usual one"""
    record = bytearray(RECORD)
    struct.pack_into("<I", record, 0, 2)  # file type
    struct.pack_into("<I", record, PATCH_KIND, 1)
    struct.pack_into("5s", record, PATCH_MAP_PATH, b"a_map")
    struct.pack_into("<I", record, PATCH_MAP_ID, 70001 + number)
    struct.pack_into("<I", record, PATCH_SUM, binascii.crc32(record) ^ 0xffffffff)
    map_bytes = bytearray(4096)
    struct.pack_into("4s", map_bytes, 0, b"daeh")
    struct.pack_into("<I", map_bytes, MAP_VERSION, 8)
    struct.pack_into("<I", map_bytes, MAP_LENGTH, len(map_bytes))
    struct.pack_into("14s", map_bytes, MAP_BUILD, b"02.09.27.09809")
    map_bytes[MAP_NEEDS + SHARED_MAP] = 1  # requires shared.map with timestamp zero
    struct.pack_into("4s", map_bytes, MAP_FOOTER, b"toof")
    folder.mkdir(parents=True)
    (folder / "patch.lvl").write_bytes(record)
    (folder / "a_map.map").write_bytes(map_bytes)


def pack_lines_said(errors):
    """the lines on map packs among a run's errors, without what stands in front of each"""
    prefix = "port runtime: map packs: "
    return [line[len(prefix):] for line in errors.replace("\r", "").splitlines() if line.startswith(prefix)]


def show_first_difference(said, wanted):
    """Prints the first line that the log has and should not have, or the other way round."""
    for one, other in zip_longest(said, wanted, fillvalue=""):
        if one != other:
            print("  the log has:    %s\n  instead of:     %s" % (one, other))
            return


def many_pack_lines(lines):
    """Return True if the summary, the lines that fit and the count of omitted lines agree.
    The fault lines and the facts about the packs each have their own space in the log.
    Each group must match the beginning of its expected list. The summary counts omissions from both groups."""
    first = MANY_FIRST.fullmatch(lines[0]) if lines else None
    faults, facts = pack_lines(FIRST_PACKS + LATER_PACKS + SAME_PACK + MANY_PACKS)
    fault_count = sum(line.startswith("fault: ") for line in lines)
    return bool(first) and lines[1:] == faults[:fault_count] + facts[:len(lines) - 1 - fault_count] and \
        len(faults) + len(facts) - len(lines) + 1 == int(first[1])


def pack_line_checks(output, errors, mode):
    """Check the map pack lines on standard error and return a list of (PASS or FAIL, call, description) tuples.
    A startup mode checks the report for one location. The ordinary run checks that the log gives each fault
    and each pack's details once, counts lines that do not fit and tells the player what to do about each fault."""
    said = pack_lines_said(errors)
    # a folder's name is the end of its line: the test's own root stands in front of what is known of it
    said = [re.sub(r"( The folder: ).*[/\\]([dt])[/\\]content(?=[/\\]|$)", r"\1{root}/\2/content", line) for line in said]
    said = [line.replace("\\", "/") if " The folder: " in line else line for line in said]
    said = [re.sub(r"(first numbers are 2, )\d+,", r"\1a sum,", line) for line in said]
    if mode == IN_LONG_PATH:
        return [("PASS" if not said else "FAIL", "XFindFirstContent", "a ZIP file in the maps folder is no folder content there")]
    if mode:
        wanted = [line % ELSEWHERE[mode] if "%s" in line else line for line in ELSEWHERE_LINES] if mode in ELSEWHERE else \
            all_pack_lines("1 found with 1 map, 0 of them good.", [LOOK_PACK])
        return [("PASS" if said == wanted else "FAIL", "XFindFirstContent", "the look at the player's files says it too")]
    wanted = [line for lines in PACK_LINES for line in lines]
    known, many = said[:len(wanted)], said[len(wanted):]
    show_first_difference(known, wanted)
    return [("PASS" if known == wanted else "FAIL",
             "XFindFirstContent", "says once in the log what each pack holds and what is wrong with it"),
            ("PASS" if many_pack_lines(many) else "FAIL",
             "XFindFirstContent", "and with too many packs for the log how many lines it leaves out"),
            ("FAIL" if report_cases.without_a_step(FAULTS.values()) else "PASS",
             "XFindFirstContent", "and with each fault what the player can do")]
