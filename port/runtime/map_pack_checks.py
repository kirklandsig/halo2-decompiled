"""port/runtime/map_pack_checks.py: the packs for the startup check and the log of map_packs_test.cpp.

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
    "alone": report_cases.PATCH_SIZE + ", there is no patch_v3.lvl",
    "short": "patch.lvl has 100 bytes (space for 0 records and 100 extra bytes), there is no patch_v3.lvl",
    "none": "no patch.lvl or patch_v3.lvl found"}
# The length of a record, and byte offsets in it and in a map's header (map_pack_layout.h).
RECORD = 185340
PATCH_SUM, PATCH_KIND, PATCH_MAP_PATH, PATCH_MAP_ID = 0x4, 0x8, 0xc, 0x10c
MAP_VERSION, MAP_LENGTH, MAP_BUILD, MAP_NEEDS, MAP_FOOTER = 0x4, 0x8, 0x120, 0x174, 0x7fc
SHARED_MAP = 1  # second in the header's list of shared files
FACTS = "File size 4096 bytes. Map version 8. Game build matches. Shared files match."
LISTED, NO_MATCH = " The menu lists it.", " The menu lists it. You cannot start a match on this map."
UNTIL_FINISHED = " until the player has finished the campaign's last level."
HIDDEN = " The menu hides it" + UNTIL_FINISHED


NO_RECORD = "pack {n}, map file %d: no standard record lists this file."
NO_OWN = " Cannot use the map file for the menu entry because %s."
NO_ENTRY = " Cannot use patch_v3.lvl: %s."
NOT_SAID = "no map number to verify the entry"
MISSING = "The listed map file is missing from this folder."
LEFT_OUT = " Left out."


def patch_v3_file_summary(size, patch=True):
    records, extra = divmod(size, RECORD)
    other = "patch.lvl has 185340 bytes" if patch else "there is no patch.lvl"
    return "patch_v3.lvl has %d bytes (space for %d record%s and %d extra bytes), %s" % (
        size, records, "" if records == 1 else "s", extra, other)


def record_line(number, rest=FACTS + LISTED, at=0, file=1, source="patch.lvl"):
    prefix = "pack {n}, %s: valid record (byte %d, type 2, kind 1, map %s)." % (source, at, number)
    return prefix + (" Map file %d." % file if file else "") + " " + rest


def skipped(size, reason="No matching checksum", at=0, kind="type 2, kind 1", source="patch_v3.lvl", match=0):
    if match:
        reason = "Checksum matches"
        kind += ", start byte %d, length %d bytes" % (at, match)
    return "pack {n}, %s: skipped data outside standard records (byte %d, %d bytes). %s (%s)." % (
        source, at, size, reason, kind)


def letters_line(letter, at, rest=FACTS + LISTED, file=None):
    """The later list usually has one record per file, in file order."""
    return record_line(71000 + ord(letter), rest, at, at // RECORD + 1 if file is None else file, "patch_v3.lvl")


def map_position(file, place, no_number=False, other_number=False):
    prefix = "pack {n}, map file %d, patch_v3.lvl: " % file
    if place is None:
        text = "no matching file name"
    elif no_number:
        text = "found the file name"
    elif other_number:
        text = "no matching map number near the path"
    else:
        offset = PATCH_MAP_ID - PATCH_MAP_PATH
        return prefix + report_cases.MATCHED_MAP % (place, place + offset, offset) + "."
    if no_number:
        text += ". Cannot read a map number from the map file"
    if place is not None:
        text += " (path at byte %d)" % place
    return prefix + text + "."


def silent_map_line(number, more=""):
    """the line of a map that is left out: no record names its file, and the file has nothing for the menu. NUMBER is the
    file's number in the pack, and MORE is what the log says of patch_v3.lvl"""
    return NO_RECORD % number + " " + FACTS + NO_OWN % "the scenario is missing or unreadable" + more + LEFT_OUT


def map_files(count):
    return "%d map file%s" % (count, "" if count == 1 else "s")


# what a player reads of a pack with a fault
FAULTS = {
    "too deep": "the pack is too many folders deep. Move the folder containing patch.lvl or patch_v3.lvl directly into content.",
    "packed": "the pack is still in an archive. Unpack it into its own folder under content.",
    "no list": "both map lists are missing. Copy the whole pack, including patch.lvl or patch_v3.lvl, "
               "or move this folder out of content.",
    "bad list": "the map list is empty, incomplete or damaged. Copy the whole pack again.",
    "unknown list": "the game does not recognize the map list format. Move the pack out of content and send a report.",
    "no map": "a map file listed in the pack is missing. Copy all the pack's map files into the folder with the list.",
    "bad map": report_cases.BAD_MAP,
    "version": "a map needs a different version of the game. Choose another map or move the pack out of content.",
    "disc": "a map needs shared files that are missing, unreadable or from a different disc. "
            "Choose another map or restore the shared files from your disc.",
    "left out": "the game cannot read a map's menu entry from the list or the map file. Choose another map and send a report.",
    "no place": "the map menu is full. Move an unused pack out of content."}


def fault_line(number, folder, fault, source="patch_v3.lvl"):
    prefix = source + ": " if fault in ("bad list", "unknown list") else ""
    return "fault: pack %s: %s%s The folder: {root}/%s" % (number, prefix, FAULTS[fault], folder)


# [(the pack's folder under the test's root, which files it has, its map files, its lines, its fault)]
FIRST_PACKS = [
    ("d/content/Bundle/Inner pack", FILES["alone"], 1, [record_line(70002, FACTS + HIDDEN)], None),
    ("d/content/cut map", FILES["alone"], 1, [record_line(
        70010, "File size 2304 bytes (incomplete, expected 4096). Map version 8. Game build matches. "
        "Shared files match." + NO_MATCH)], "bad map"),
    ("d/content/empty", FILES["none"], 0, [], "no list"),
    ("d/content/no map", FILES["alone"], 0, [record_line(70011, MISSING + NO_MATCH, file=0)], "no map"),
    ("d/content/other build", FILES["alone"], 1, [record_line(
        70012, "File size 4096 bytes. Map version 8. Made for a different build of the game. Shared files match." + NO_MATCH)],
     "version"),
    ("d/content/other kind", FILES["alone"], 0, [
        skipped(RECORD, match=RECORD, kind="type 2, kind 3", source="patch.lvl")], "unknown list"),
    ("d/content/other shared", FILES["alone"], 1, [record_line(
        70014, "File size 4096 bytes. Map version 8. Game build matches. The required shared.map is 2 days newer than your copy." +
        NO_MATCH)], "disc"),
    ("d/content/other version", FILES["alone"], 1, [record_line(
        70015, "File size 4096 bytes. Map version 9 (expected 8). Game build matches. Shared files match." + NO_MATCH)], "version"),
    ("d/content/Pack 1.0 (new)", FILES["alone"], 1, [record_line(70001)], None),
    ("d/content/short patch", FILES["short"], 0, [
        skipped(100, "Too short for a record", source="patch.lvl")], "bad list"),
    ("d/content/too large", FILES["alone"], 1, [record_line(
        70017, "File size 4096 bytes (incomplete, expected 83886081). "
        "The map exceeds the limit of 83886080 bytes. "
        "Map version 8. Game build matches. Shared files match." + NO_MATCH)], "bad map"),
    ("d/content/wrong sum", FILES["alone"], 0, [
        skipped(RECORD, source="patch.lvl")], "bad list")]
SAME_PACK = [
    ("t/content/again", FILES["alone"], 1, [record_line(70001, FACTS + " Skipped duplicate map number already in pack 9.")], None),
    ("t/content/again, whole", FILES["alone"], 1, [
        record_line(70011, FACTS + " Replaces the missing map in pack 4." + LISTED)], None)]
LATER_PACKS = [
    ("d/content/z1 five.map", patch_v3_file_summary(5 * RECORD), 5,
     [letters_line(letter, i * RECORD) for i, letter in enumerate("abcde")], None),
    ("d/content/z2 one bad record", patch_v3_file_summary(3 * RECORD), 3, [
        letters_line("f", 0), skipped(RECORD, at=RECORD),
        letters_line("h", 2 * RECORD), silent_map_line(2)], "bad list"),
    ("d/content/z3 bytes in front", patch_v3_file_summary(18 + 2 * RECORD), 2, [
        skipped(18, "Too short for a record", kind="type 2, kind %d" % int.from_bytes(b"e a ", "little")),
        letters_line("i", 18), letters_line("j", 18 + RECORD)], None),
    ("d/content/z4 cut short", patch_v3_file_summary(RECORD + 100000), 2, [
        letters_line("k", 0), skipped(100000, "Too short for a record", RECORD),
        silent_map_line(2)], "bad list"),
    ("d/content/z5 a map missing", patch_v3_file_summary(2 * RECORD), 1, [
        letters_line("m", 0), letters_line("n", RECORD, MISSING + LEFT_OUT, file=0)], "no map"),
    ("d/content/z6 longer records", patch_v3_file_summary(2 * (RECORD + 320)), 2, [
        skipped(371320, match=185660),
        "pack {n}: " + report_cases.FALLBACK,
        record_line(71000 + ord("o")),
        "pack {n}, patch_v3.lvl: first numbers: 2, a sum, 1, letters.",
        map_position(1, 12, no_number=True), map_position(2, 185672, no_number=True),
        silent_map_line(2, NO_ENTRY % NOT_SAID)], "left out"),
    ("d/content/z7 alone", patch_v3_file_summary(3 * RECORD, False), 3, [
        letters_line("a", 0, FACTS + " Skipped duplicate map number already in pack 13."), letters_line("q", RECORD),
        letters_line("q", 2 * RECORD, FACTS + " Skipped duplicate map number already in pack {n}.", file=2),
        "pack {n}: the list omits some map files. Check that all files belong to this pack (1 omitted)."], None),
    ("d/content/z8 a drive.zip/a/b/pack", FILES["alone"], 1, [record_line(71000 + ord("s"))], None),
    ("d/content/z9 too deep", FILES["none"], 0, [], "too deep"),
    ("d/content/zip in a folder", FILES["none"], 0, ["1 packed file, such as a ZIP, beside the packs. The game reads only what is "
                                                     "unpacked."], "packed"),
    ("t/content", FILES["alone"], 1, [record_line(71000 + ord("u"))], None)]
# One of the first 23 maps replaces a disc map, so only 22 use a new place.
REMAINING_PLACES = 38 - 22
MANY_PACKS = [("t/content/many %02d" % i, FILES["alone"], 1, [record_line(80000 + i)],
               None if i < REMAINING_PLACES else "no place") for i in range(40)]

NO_PACKS_LINES = [
    "none found. Put each pack in its own folder under content. Include the map files and at least one list "
    "(patch.lvl or patch_v3.lvl).",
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
            faults.append(fault_line(number, folder, fault, "patch_v3.lvl" if files.startswith("patch_v3") else "patch.lvl"))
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
    70001, "File size 4096 bytes. Map version 8. Game build matches. Cannot read the required file shared.map." + NO_MATCH)], "disc")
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
    if program.stem == "map_pack_forms_test" and mode in FOUR_PACK_RUNS:
        make_four_packs(root / "d" / "content", missing=mode == "one missing")
        return program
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


def patch_record(number, name):
    """One standard record with the given map number and file name."""
    record = bytearray(RECORD)
    struct.pack_into("<I", record, 0, 2)  # file type
    struct.pack_into("<I", record, PATCH_KIND, 1)
    record[PATCH_MAP_PATH:PATCH_MAP_PATH + len(name)] = name
    struct.pack_into("<I", record, PATCH_MAP_ID, number)
    struct.pack_into("<I", record, PATCH_SUM, binascii.crc32(record) ^ 0xffffffff)
    return record


def empty_map(size):
    """A map of the right version with room for its data after the header."""
    map_bytes = bytearray(size)
    struct.pack_into("4s", map_bytes, 0, b"daeh")
    struct.pack_into("<I", map_bytes, MAP_VERSION, 8)
    struct.pack_into("<I", map_bytes, MAP_LENGTH, len(map_bytes))
    struct.pack_into("14s", map_bytes, MAP_BUILD, b"02.09.27.09809")
    struct.pack_into("4s", map_bytes, MAP_FOOTER, b"toof")
    return map_bytes


def make_look_pack(folder, number=0):
    """A pack with one record and a map whose number is this much above the usual one."""
    record = patch_record(70001 + number, b"a_map")
    map_bytes = empty_map(4096)
    map_bytes[MAP_NEEDS + SHARED_MAP] = 1  # requires shared.map with timestamp zero
    folder.mkdir(parents=True)
    (folder / "patch.lvl").write_bytes(record)
    (folder / "a_map.map").write_bytes(map_bytes)


# The startup check runs before main. Give it the same four packs the game will see afterwards.
FOUR_PACK_RUNS = ("four packs", "one missing")
FOUR_PACK_SIZES = (2, 5, 2, 2)
DISC_MAP = 50


def map_with_picture(number):
    """A scenario, menu entry and picture as in put_map in map_pack_forms_test.cpp.
    No shared files are needed. The game test compares the resulting record byte for byte."""
    tags, scenario, picture = 0x800, 0xa00, 0x1c00
    rows, bytes_a_row, stride = 207, 880, 896
    data = empty_map(picture + rows * stride)
    # Two consecutive blocks. The first lists the scenario and bitmap tags.
    base = 0x80061000
    struct.pack_into("<4I", data, 0x10, tags, scenario - tags, picture - scenario, picture - tags)
    struct.pack_into("<II8xI", data, tags + 8, base + 32, 0, 2)
    struct.pack_into("4s", data, tags + 28, b"sgat")
    address = base + scenario - tags
    struct.pack_into("<4sII", data, tags + 32, b"rncs", 0, address)
    struct.pack_into("<4sII", data, tags + 48, b"mtib", 1, address + 0x1030)

    # The second block begins with the scenario. Its menu lists one map.
    data[scenario + 0x10] = 1  # multiplayer
    struct.pack_into("<II", data, scenario + 0x398, 1, address + 0x3a0)
    struct.pack_into("<II", data, scenario + 0x3b0, 1, address + 0x3c0)
    entry = scenario + 0x3c0
    struct.pack_into("<III", data, entry, number, 0, 1)
    for language in range(9):
        text = ("O%d" % (language + 1)).encode("utf-16le")
        struct.pack_into("4s", data, entry + 12 + language * 64, text)
        struct.pack_into("6s", data, entry + 0x24c + language * 256, text + b".")
    struct.pack_into("<II16B", data, entry + 0xc4c, 500, 0, *([8] * 16))

    # The picture follows the two blocks. Mark each row as put_rows does.
    struct.pack_into("<II", data, scenario + 0x1030 + 0x44, 1, address + 0x1080)
    bitmap = scenario + 0x1080
    struct.pack_into("<5H", data, bitmap + 4, bytes_a_row // 4, rows, 1, 0, 11)
    struct.pack_into("<I", data, bitmap + 0x1c, picture)
    struct.pack_into("<I", data, bitmap + 0x34, len(data) - picture)
    for row in range(rows):
        start = picture + row * stride
        data[start:start + bytes_a_row] = bytes([row]) + b"0" * (bytes_a_row - 1)
    return data


def make_four_packs(content, missing):
    """Keep the last entry in the later list even when its map file is absent."""
    for pack, count in enumerate(FOUR_PACK_SIZES):
        folder = content / ("pack %d" % pack)
        folder.mkdir(parents=True)
        (folder / "patch.lvl").write_bytes(patch_record(DISC_MAP, b"old"))
        later = bytearray(struct.pack("<II", 3, 0x84332211))
        for index in range(count):
            name = "form_%d%d" % (pack, index)
            number = 72000 + 10 * pack + index
            record = patch_record(number, name.encode())
            record[0] = record[PATCH_KIND] = 3
            later += record + bytes(4)
            if not (missing and pack == 3 and index == count - 1):
                (folder / (name + ".map")).write_bytes(map_with_picture(number))
        (folder / "patch_v3.lvl").write_bytes(later)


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
    said = [re.sub(r"(first numbers: 2, )\d+,", r"\1a sum,", line) for line in said]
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
