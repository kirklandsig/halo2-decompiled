"""port/runtime/map_pack_form_checks.py: what the log has to say in the runs of map_pack_forms_test.cpp.

Start at form_line_checks. For each run in FORM_RUNS it compares the log with the expected lines in order
and returns a list of (PASS or FAIL, call, description). The tables below describe each test pack, where
each map gets its record and why some maps get none."""

import re

from map_pack_checks import (
    FAULTS, LISTED, PATCH_MAP_ID, PATCH_MAP_PATH, RECORD, map_files, pack_lines_said, show_first_difference
)

FORM_RUNS = [(None, {})] + [(what, {"HALO2_PORT_TEST_MODE": mode}) for mode, what in (
    ("entries", "maps without a picture of their own"), ("left out", "maps that get no record"),
    ("wrong maps", "maps that say something wrong of themselves"))]

# The forms of patch_v3.lvl (enum list_form in map_pack_forms_test.cpp): how long an entry is, and where the path of its map
# begins in it. An entry has four bytes more than a record. "front" has them in front, "end" at the end, and "behind" behind
# the entry's own header, its type and its sum. With "one" no entry has such a header. In these four forms a header of
# FILE_HEADER bytes stands in front of the first entry. "game": the game's own form, with a wrong sum and no header for the
# file; "none": the file is empty.
FILE_HEADER, REPORTED_ENTRY = 8, 185344
FORMS = {"front": (REPORTED_ENTRY, 16), "end": (REPORTED_ENTRY, 12), "behind": (REPORTED_ENTRY, 16), "one": (REPORTED_ENTRY, 4),
         "game": (RECORD, 12), "none": (0, None)}
# Byte offsets in a record (map_pack_layout.h).
PATCH_NAMES, PATCH_PICTURE = 0x114, 0xc6c
NUMBER_BEHIND_PATH = PATCH_MAP_ID - PATCH_MAP_PATH
FROM_NAME = RECORD - PATCH_NAMES
WORDS = PATCH_PICTURE - PATCH_NAMES
# map_number in map_pack_forms_test.cpp gives each test pack ten consecutive numbers.
FIRST_TEST_MAP, PACK_NUMBER_STEP = 72000, 10
# In the default run this pack's entries have the words of the maps' own files. In all other packs with entries
# the first letter of the name is different.
SAME_WORDS = "c behind the header"
FACTS = " Its file has 192640 bytes, version 8, this game's build, goes with the shared files here."
NO_RECORD = "pack {n}, map file %d: no record names it."
OWN = " What it says of itself makes the record of map %d."
NO_OWN = " What it says of itself makes no record: %s."
NO_ENTRY = " Nor does patch_v3.lvl: %s."
LEFT_OUT = " Left out."
NO_PICTURE = "it has no picture"
SILENT = "its scenario has no entry for the menu"
FIRST_NUMBERS = "3, 2217943569, 3, "    # the file's header and its first entry's first number

# One pack each: (its folder, the form of patch_v3.lvl, its length if that is not the form's, patch.lvl: "right", "wrong" (its
# sum), "kind" (another one) or None, for each map where its record comes from: "p" patch.lvl, "m" the map's file, "e" its entry,
# or else why the entry makes none (None: the list is damaged, and the log gives no reason for the entry), what is wrong with
# the pack)
OWN_WORDS = [
    ("a in front", "front", None, "right", "pm", None),
    ("b at the end", "end", None, "right", "pmmmm", None),
    ("c behind the header", "behind", None, "wrong", "mm", None),
    ("d one header", "one", None, None, "mm", None),
    ("e damaged", "game", None, "right", "pm", None),
    ("f no bytes", "none", None, "wrong", "mm", None)]
ENTRIES = [
    ("a in front", "front", None, "wrong", "eeeee", None),
    ("b at the end", "end", None, "right", "pe", None),
    ("c behind the header", "behind", None, "wrong", "ee", None),
    ("d one header", "one", None, None, "ee", None),
    ("e one map", "end", None, None, "e", None)]
NOT_EVEN = "its paths do not stand as far apart as records are long"
NO_ENTRY_PATH = "no path there leads to the map's file"
NOT_SAID = "the map's file does not say its number"
NUMBER_AWAY = "the map's own number does not stand right behind its path"
NOT_IN_MENU = "left out"
LEFT_OUT_PACKS = [
    ("a uneven", "end", 556044, "right", ["p", NOT_EVEN, NOT_EVEN], NOT_IN_MENU),
    ("b longer", "end", 370896, "right", ["p", NOT_EVEN], NOT_IN_MENU),
    ("c other numbers", "front", None, "right", ["p", NUMBER_AWAY], NOT_IN_MENU),
    ("d cut short", "end", 300000, "right", ["p", "it is not made of whole entries of one length"], "bad list"),
    ("e name at the end", "end", 200000, "right", ["p", NO_ENTRY_PATH], NOT_IN_MENU),
    ("f words", "behind", None, "right", ["p", "a name or a description there has no end"], NOT_IN_MENU),
    ("g damaged", "game", None, "right", ["p", None], "bad list"),
    ("h silent", "end", None, None, [NOT_SAID, NOT_SAID], "no list"),
    ("i other kind", "end", None, "kind", [NOT_SAID, NOT_SAID], "unknown list")]

# Reasons in the order of wrong_maps in map_pack_forms_test.cpp, grouped by the map file suffix.
NO_SCENARIO = "it has no scenario"
WRONG_MAPS = (
    [NO_SCENARIO] +                                                               # 00
    ["its header does not say where its data is"] * 2 +                           # 01-02
    [NO_SCENARIO] * 3 +                                                           # 03-05
    ["its scenario is not a multiplayer map's"] * 3 +                             # 06-08
    [SILENT] * 3 +                                                                # 09-11
    ["the map has no number there", "the map has no name there"] +                # 12-13
    ["the flags there are not the game's", "a limit of teams there is above 8"] + # 14-15
    [NO_PICTURE] * 2 +                                                            # 16-17
    ["its picture has not the size that the menu's have"] * 2 +                   # 18-19
    ["its picture is not whole"] +                                                # 20
    ["its picture is in a shared map file that it does not name"] * 2             # 21-22
)
# The first thirteen files fail before the port can read a valid map number.
WITHOUT_NUMBER = 13
# test_wrong_maps adds a short file, a name with a dot and a valid map with a shared picture.
WRONG_MAP_FILES = len(WRONG_MAPS) + 3
FROM_THE_MENU = 72990

# Path offsets for packs that depart from the usual layout. None means no path leads to that map.
PLACES = {"a uneven": [20, 185364, 370712], "b longer": [20, 185464], "e name at the end": [None, None],
          "wrong maps": [None] * WRONG_MAP_FILES}


def header_bytes(form):
    """so many bytes stand in front of the first entry"""
    return FILE_HEADER if FORMS[form][0] == REPORTED_ENTRY else 0


def list_length(form, length, maps):
    return FORMS[form][0] * maps + header_bytes(form) if length is None else length


def path_places(folder, form, maps):
    entry, path = FORMS[form]
    return PLACES.get(folder) or [header_bytes(form) + i * entry + path for i in range(maps)]


def list_lines(folder, form, length, patch, maps):
    """what the log says of the pack's two files; {n} is the pack's number, {number} that of its first map"""
    kind = "type 2, kind 1" if form == "game" else "type 3, kind 3"
    has = "patch.lvl has 185340" if patch else "there is no patch.lvl"
    lines = ["pack {n}: patch_v3.lvl has %d bytes (%d records and %d bytes), %s; %s. The folder: {root}/d/content/%s" % (
        length, length // RECORD, length % RECORD, has, map_files(maps), folder)]
    if length:
        lines.append("pack {n}, byte 0: %d bytes are no record: %s, sum wrong." % (length, kind))
    if patch:
        lines.append("pack {n}: patch_v3.lvl gives no map that can be used: patch.lvl has 185340 bytes (1 records and 0 bytes).")
        lines.append({"right": "pack {n}, patch.lvl, byte 0: type 2, kind 1, sum right, map {number}." + FACTS + LISTED,
                      "wrong": "pack {n}, patch.lvl, byte 0: 185340 bytes are no record: type 2, kind 1, sum wrong.",
                      "kind": "pack {n}, patch.lvl, byte 0: 185340 bytes are no record: type 2, kind 2, sum right."}[patch])
    return lines


def number_words(place, record, other_numbers):
    """what the log says of a map's number in patch_v3.lvl, where its path begins at PLACE (None: no path leads to the map).
    OTHER_NUMBERS: the pack's entries have the numbers of each other's maps"""
    if record == NOT_SAID:
        return ", and its own file does not say its number"
    if place is None:
        return ""
    return ", its number is not near it" if other_numbers else ", its number stands %d bytes behind that" % NUMBER_BEHIND_PATH


def place_lines(folder, form, records):
    """where the log says that the maps' paths and numbers stand in patch_v3.lvl"""
    if form == "none":
        return []
    lines = ["pack {n}, patch_v3.lvl: its first numbers are {first}."]
    for i, place in enumerate(path_places(folder, form, len(records)), 1):
        where = "no path in patch_v3.lvl leads to it" if place is None else "its path begins at byte %d of patch_v3.lvl" % place
        lines.append("pack {n}, map file %d: %s%s." % (i, where, number_words(place, records[i - 1], NUMBER_AWAY in records)))
    return lines


def record_lines(folder, form, records, first_number):
    """what the log says of each map that patch.lvl does not name"""
    lines = []
    for i, record in enumerate(records):
        says = NO_RECORD % (i + 1) + FACTS
        if record == "m":
            same = "" if form == "none" else " From its name on, %d of %d bytes are the same in patch_v3.lvl." % (
                WORDS if folder == SAME_WORDS else 0, FROM_NAME)
            lines.append(says + OWN % (first_number + i) + same + LISTED)
        elif record == "e":
            lines.append(says + NO_OWN % NO_PICTURE + " Its part of patch_v3.lvl makes that of map %d." % (first_number + i) + LISTED)
        elif record != "p":
            own = SILENT if record == NOT_SAID else NO_PICTURE
            lines.append(says + NO_OWN % own + (NO_ENTRY % record if record else "") + LEFT_OUT)
    return lines


def group_lines(packs):
    """the whole log of one run: its first line, the faults and what is known of each pack"""
    faults, facts, maps, refused = [], [], 0, 0
    for index, (folder, form, length, patch, records, fault) in enumerate(packs):
        n, first_number = str(index + 1), FIRST_TEST_MAP + index * PACK_NUMBER_STEP
        lines = list_lines(folder, form, list_length(form, length, len(records)), patch, len(records)) + \
            place_lines(folder, form, records) + record_lines(folder, form, records, first_number)
        facts += [line.replace("{n}", n).replace("{number}", str(first_number)) for line in lines]
        maps += sum(record in ("p", "m", "e") for record in records)
        if fault:
            faults.append("fault: pack %s: %s The folder: {root}/d/content/%s" % (n, FAULTS[fault], folder))
            refused += fault != NOT_IN_MENU
    first = "%d found with %d maps, %d of them good." % (len(packs), maps, maps)
    if refused:
        first += " Something is wrong with %d of the packs, and the menu says so." % refused
    return [first] + faults + facts


def wrong_map_lines():
    """Build the log for the single pack made by test_wrong_maps, in map file order."""
    lines = [
        "1 found with 1 map, 1 of them good.",
        "fault: pack 1: %s The folder: {root}/d/content/wrong maps" % FAULTS["bad map"]]
    # The list has one entry, for a map outside this pack.
    records = [NOT_SAID] * WITHOUT_NUMBER + [None] * (WRONG_MAP_FILES - WITHOUT_NUMBER)
    lines += list_lines("wrong maps", "end", FILE_HEADER + REPORTED_ENTRY, None, WRONG_MAP_FILES)
    lines += place_lines("wrong maps", "end", records)

    # The short file fails before the checks that supply a reason for the other maps.
    reasons = WRONG_MAPS + [None, "the name of its file has a dot in it"]
    for i, reason in enumerate(reasons, 1):
        if reason is None:
            detail = (" Its file has 192639 bytes and is cut short: it should have 192640, "
                      "version 8, this game's build, goes with the shared files here.")
        else:
            detail = FACTS + NO_OWN % reason + NO_ENTRY % NO_ENTRY_PATH
        lines.append(NO_RECORD % i + detail + LEFT_OUT)
    lines.append(NO_RECORD % WRONG_MAP_FILES + FACTS + OWN % FROM_THE_MENU + LISTED)
    return [line.replace("{n}", "1") for line in lines]


def form_line_checks(output, errors, mode):
    """Hold the log's lines on map packs in one run to what the packs of that run are."""
    said = pack_lines_said(errors)
    said = [re.sub(r"( The folder: ).*[/\\]d[/\\]content[/\\]", r"\1{root}/d/content/", line) for line in said]
    # Replace the first four values with one marker if they fit an expected form.
    # They can include the first entry's checksum, which varies with the record.
    # The sum covers the record with its four checksum bytes set to zero. Some forms put another
    # number or four printable bytes in the fourth position.
    said = [re.sub(r"(its first numbers are )(?:2, \d+, 1, letters|%s(?:\d+|letters))\.$" % FIRST_NUMBERS, r"\1{first}.", line)
            for line in said]
    wanted = wrong_map_lines() if mode == "wrong maps" else group_lines(
        {None: OWN_WORDS, "entries": ENTRIES, "left out": LEFT_OUT_PACKS}[mode])
    show_first_difference(said, wanted)
    return [("PASS" if said == wanted else "FAIL", "XFindFirstContent", {
        None: "says where the paths of the maps stand in a list of another form, and that their own files make their records",
        "entries": "says of each map that its entry in the list makes its record",
        "left out": "says which check failed for each map that is left out, and to the player what can help",
        "wrong maps": "says of each wrong map what is wrong with it"}[mode])]
