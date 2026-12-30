"""port/runtime/map_pack_form_checks.py: what the log has to say in the runs of map_pack_forms_test.cpp.

Start at form_line_checks. For each run in FORM_RUNS it compares the log with the expected lines in order
and returns a list of (PASS or FAIL, call, description). The tables below describe each test pack, where
each map gets its record and why some maps get none."""

import re

from map_pack_checks import (
    LEFT_OUT, LISTED, NOT_SAID, NO_ENTRY, NO_OWN, NO_RECORD, RECORD, fault_line, map_files, map_position,
    pack_lines_said, patch_v3_file_summary, record_line, show_first_difference, skipped
)
from report_cases import FALLBACK

FORM_RUNS = [(None, {})] + [(what, {"HALO2_PORT_TEST_MODE": mode}) for mode, what in (
    ("entries", "maps without a picture of their own"), ("left out", "maps that get no record"),
    ("wrong maps", "maps that say something wrong of themselves"))]

# The forms of patch_v3.lvl (enum list_form in map_pack_forms_test.cpp): how long an entry is, and where the path of its map
# begins in it. The four extra bytes go at the start ("front"), at the end ("end") or just after the entry header
# with its type and checksum ("after_header"). With "one" no entry has such a header. In these four forms a header of
# FILE_HEADER bytes stands in front of the first entry. "game": the game's own form, with a wrong sum and no header for the
# file; "none": the file is empty.
FILE_HEADER, REPORTED_ENTRY = 8, 185344
FORMS = {"front": (REPORTED_ENTRY, 16), "end": (REPORTED_ENTRY, 12), "after_header": (REPORTED_ENTRY, 16), "one": (REPORTED_ENTRY, 4),
         "game": (RECORD, 12), "none": (0, None)}
# Byte offsets in a record (map_pack_layout.h).
PATCH_NAMES, PATCH_PICTURE = 0x114, 0xc6c
FROM_NAME = RECORD - PATCH_NAMES
WORDS = PATCH_PICTURE - PATCH_NAMES
# map_number in map_pack_forms_test.cpp gives each test pack ten consecutive numbers.
FIRST_TEST_MAP, PACK_NUMBER_STEP = 72000, 10
# In the default run this pack's entries have the words of the maps' own files. In all other packs with entries
# the first letter of the name is different.
SAME_WORDS = "c after the header"
FACTS = " File size 192640 bytes. Map version 8. Game build matches. Shared files match."
OWN = " Used the map file for the menu entry (map %d)."
NO_PICTURE = "the menu picture is missing or unreadable"
SILENT = "the scenario has no usable menu entry"
FIRST_NUMBERS = "3, 2217943569, 3, "    # the file's header and its first entry's first number

# One pack each: (its folder, the form of patch_v3.lvl, its length if that is not the form's, patch.lvl: "right", "wrong" (its
# sum), "kind" (another one) or None, for each map where its record comes from: "p" patch.lvl, "m" the map's file, "e" its entry,
# or else why the entry makes none (None: the list is damaged, and the log gives no reason for the entry), what is wrong with
# the pack)
OWN_WORDS = [
    ("a in front", "front", None, "right", "pm", None),
    ("b at the end", "end", None, "right", "pmmmm", None),
    (SAME_WORDS, "after_header", None, "wrong", "mm", None),
    ("d one header", "one", None, None, "mm", None),
    ("e damaged", "game", None, "right", "pm", None),
    ("f no bytes", "none", None, "wrong", "mm", None)]
ENTRIES = [
    ("a in front", "front", None, "wrong", "eeeee", None),
    ("b at the end", "end", None, "right", "pe", None),
    (SAME_WORDS, "after_header", None, "wrong", "ee", None),
    ("d one header", "one", None, None, "ee", None),
    ("e one map", "end", None, None, "e", None)]
NOT_EVEN = "the map entries have an unexpected size or spacing"
NO_ENTRY_PATH = "no entry matches the file name"
NUMBER_AWAY = "the map number is missing or in the wrong place"
NOT_IN_MENU = "left out"
LEFT_OUT_PACKS = [
    ("a uneven", "end", 556044, "right", ["p", NOT_EVEN, NOT_EVEN], NOT_IN_MENU),
    ("b longer", "end", 370896, "right", ["p", NOT_EVEN], NOT_IN_MENU),
    ("c other numbers", "front", None, "right", ["p", NUMBER_AWAY], NOT_IN_MENU),
    ("d cut short", "end", 300000, "right", ["p", "the list ends partway through this map's entry"], "bad list"),
    ("e name at the end", "end", 200000, "right", ["p", NO_ENTRY_PATH], NOT_IN_MENU),
    ("f words", "after_header", None, "right", ["p", "a name or description has no end marker"], NOT_IN_MENU),
    ("g damaged", "game", None, "right", ["p", None], "bad list"),
    ("h silent", "end", None, None, [NOT_SAID, NOT_SAID], "unknown list"),
    ("i other kind", "end", None, "kind", [NOT_SAID, NOT_SAID], "unknown list")]

# Reasons in the order of wrong_maps in map_pack_forms_test.cpp, grouped by the map file suffix.
NO_SCENARIO = "the scenario is missing or unreadable"
WRONG_MAPS = (
    [NO_SCENARIO] +                                                                   # 00
    ["the map header is unreadable or invalid"] * 2 +                                 # 01-02
    [NO_SCENARIO] * 3 +                                                               # 03-05
    ["the scenario does not identify a multiplayer map"] * 3 +                        # 06-08
    [SILENT] * 3 +                                                                    # 09-11
    ["the map number is missing or invalid", "the map name is missing or invalid"] +  # 12-13
    ["the game does not recognize the map flags", "the team limit exceeds 8"] +       # 14-15
    [NO_PICTURE] * 2 +                                                                # 16-17
    ["the menu picture has the wrong size or format"] * 2 +                           # 18-19
    ["the game could not read the entire menu picture"] +                             # 20
    ["the shared file for the menu picture is unavailable"] * 2                       # 21-22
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
    lines = ["pack {n}: %s; %s. The folder: {root}/d/content/%s" % (
        patch_v3_file_summary(length, patch), map_files(maps), folder)]
    if length:
        lines.append(skipped(length, kind=kind))
    if patch:
        lines.append("pack {n}: " + FALLBACK)
        lines.append({"right": record_line("{number}", FACTS.strip() + LISTED),
                      "wrong": skipped(RECORD, source="patch.lvl"),
                      "kind": skipped(RECORD, match=RECORD, kind="type 2, kind 2", source="patch.lvl")}[patch])
    return lines


def place_lines(folder, form, records):
    """Where the log places each file name and map number in patch_v3.lvl."""
    if form == "none":
        return []
    lines = ["pack {n}, patch_v3.lvl: first numbers: {first}."]
    for i, place in enumerate(path_places(folder, form, len(records))):
        lines.append(map_position(i + 1, place, records[i] == NOT_SAID, NUMBER_AWAY in records))
    return lines


def record_lines(folder, form, records, first_number):
    """what the log says of each map that patch.lvl does not name"""
    lines = []
    for i, record in enumerate(records):
        says = NO_RECORD % (i + 1) + FACTS
        if record == "m":
            same = "" if form == "none" else " Compared menu data with patch_v3.lvl (%d of %d bytes match from the start)." % (
                WORDS if folder == SAME_WORDS else 0, FROM_NAME)
            lines.append(says + OWN % (first_number + i) + same + LISTED)
        elif record == "e":
            lines.append(says + NO_OWN % NO_PICTURE + " Used patch_v3.lvl for the menu entry (map %d)." % (first_number + i) + LISTED)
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
            faults.append(fault_line(n, "d/content/" + folder, fault))
            refused += fault != NOT_IN_MENU
    first = "%d found with %d maps, %d of them good." % (len(packs), maps, maps)
    if refused:
        first += " Something is wrong with %d of the packs, and the menu says so." % refused
    return [first] + faults + facts


def wrong_map_lines():
    """Build the log for the single pack made by test_wrong_maps, in map file order."""
    lines = [
        "1 found with 1 map, 1 of them good.",
        fault_line(1, "d/content/wrong maps", "bad map")]
    # The list has one entry, for a map outside this pack.
    records = [NOT_SAID] * WITHOUT_NUMBER + [None] * (WRONG_MAP_FILES - WITHOUT_NUMBER)
    lines += list_lines("wrong maps", "end", list_length("end", None, 1), None, WRONG_MAP_FILES)
    lines += place_lines("wrong maps", "end", records)

    # The short file fails before the checks that supply a reason for the other maps.
    reasons = WRONG_MAPS + [None, "the file name has an extra dot before .map"]
    for i, reason in enumerate(reasons, 1):
        if reason is None:
            detail = (" File size 192639 bytes (incomplete, expected 192640). "
                      "Map version 8. Game build matches. Shared files match.")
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
    said = [re.sub(r"(first numbers: )(?:2, \d+, 1, letters|%s(?:\d+|letters))\.$" % FIRST_NUMBERS, r"\1{first}.", line)
            for line in said]
    wanted = wrong_map_lines() if mode == "wrong maps" else group_lines(
        {None: OWN_WORDS, "entries": ENTRIES, "left out": LEFT_OUT_PACKS}[mode])
    show_first_difference(said, wanted)
    return [("PASS" if said == wanted else "FAIL", "XFindFirstContent", {
        None: "says where the paths of the maps stand in a list of another form, and that their own files make their records",
        "entries": "says which maps get records from their entries when patch.lvl has none for them",
        "left out": "says which check failed for each map that is left out, and to the player what can help",
        "wrong maps": "says of each wrong map what is wrong with it"}[mode])]
