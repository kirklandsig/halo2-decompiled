"""What the player is told about a bad font table or a map the game gives up reading."""

import os

from test_discs import BUILD, MAP_CHECKSUM_OFFSET, MAP_SHARED_FLAG_OFFSET, MAP_SHARED_TIME_OFFSET, WHOLE_DISC, game_files, make_folder, make_image

from .common import Place


def replace_field(data, offset, value):
    """Return a copy of a map's bytes that has value in the place of those at offset."""
    return data[:offset] + value + data[offset + len(value):]


def hole(data):
    """Put zeros in the place of 64 bytes near the middle of a map, from an 8-byte boundary on."""
    middle = len(data) // 2 & ~7
    return replace_field(data, middle, b"\0" * 64)


def change_shared_time(data):
    """Mark the map as needing shared.map and give it a different time for that dependency."""
    data = replace_field(data, MAP_SHARED_FLAG_OFFSET, b"\1")
    return replace_field(data, MAP_SHARED_TIME_OFFSET, b"another")


# Each entry gives the map name, how to damage it, and the words expected when the program ends.
# None means the file is missing.
GIVEN_UP = [("shared.map", hole, "shared.map is damaged: its contents do not agree with the checksum in it"),
            ("a.map", lambda data: replace_field(data, MAP_CHECKSUM_OFFSET, b"\1\2\3\4"), "a.map is damaged: "),
            ("b.map", lambda data: data[:-1], "b.map is cut short."),
            ("mainmenu.map", lambda data: hole(data).replace(BUILD, b"02.01.07.4998".ljust(len(BUILD), b"\0")),
             "mainmenu.map is of build 02.01.07.4998 of the game, and this program loads 02.09.27.09809 alone"),
            ("d.map", change_shared_time,
             "d.map and shared.map are of two different discs"),
            ("c.map", None, "there is no c.map in ")]


def check_given_up(check, name, said):
    """Check that the program explains why the game gave up reading each bad map.
    said(file) returns the END lines for that map. An intact map should produce none."""
    for file, _, words in GIVEN_UP:
        reported = said(file)
        lines = [line for line in reported if words in line]
        check("%s: a map the game gave up, %s" % (name, file), len(lines) == 1 and lines[0].startswith("END|port link: game data: ") and
              ("dirty or damaged disc" in lines[0] or "cut short" in lines[0]) and "copy " in lines[0].lower(), file, reported)
    reported = said("single_player_shared.map")
    check("%s: a whole map, and one of another drive" % name, reported == [], reported)


def spoiled(path):
    """Make a copy of the game at path with the damage that GIVEN_UP lists, and return its folder.
    game_files has no d.map, so that one is made from single_player_shared.map."""
    files = game_files()
    for file, change, _ in GIVEN_UP:
        if change:
            files["maps/" + file] = change(files.get("maps/" + file) or files["maps/single_player_shared.map"])
    return make_folder(path, files)


# A drive that fails, or is away while its names can still be read: what each case is called, the map the game gives up,
# the test program's settings (stand_in_game.c), how often the game is to try the map again, and the words of the one line
# for the player, None for no line.
CONTENTS = "2048"   # the place where a map's contents begin
WHILE_IT_RUNS = {"PORT_TEST_RUNS": "1"}
FAILING_DRIVES = [
    ("its header cannot be read for a while", "a.map",
     dict(WHILE_IT_RUNS, PORT_TEST_UNREAD="0 2", PORT_TEST_PASSES="4"), 1, None),
    ("its contents cannot be read for a while", "a.map",
     dict(WHILE_IT_RUNS, PORT_TEST_UNREAD=CONTENTS + " 2", PORT_TEST_PASSES="4"), 1, None),
    ("a place that stays bad has its line once", "a.map",
     dict(WHILE_IT_RUNS, PORT_TEST_UNREAD=CONTENTS + " 99", PORT_TEST_PASSES="30"), 0, "a.map cannot be read to its end: "),
    ("a place that was bad for long can be read", "a.map",
     dict(WHILE_IT_RUNS, PORT_TEST_UNREAD=CONTENTS + " 11", PORT_TEST_PASSES="13"), 1, "a.map cannot be read to its end: "),
    ("it failed before, and the map is whole: not for ever", "a.map",
     dict(WHILE_IT_RUNS, PORT_TEST_READ_FAILED="1", PORT_TEST_PASSES="14"), 10, None),
    ("it failed before, and the map is damaged", "shared.map",
     dict(WHILE_IT_RUNS, PORT_TEST_READ_FAILED="1", PORT_TEST_PASSES="3"), 0, "shared.map is damaged: "),
    ("as the program ends, the header", "a.map", {"PORT_TEST_UNREAD": "0 1"}, 0, "a.map cannot be read. Copy it again. ("),
    ("as the program ends, the header once", "a.map", {"PORT_TEST_UNREAD": "0 1 1"}, 0, "a.map cannot be read. Copy it again. ("),
    ("as the program ends, the contents", "a.map", {"PORT_TEST_UNREAD": CONTENTS + " 1"}, 0,
     "a.map cannot be read to its end: ")]


def check_failing_drives(check, name, start):
    """Check what the program makes of each case in FAILING_DRIVES. start(what, file, settings) returns the case's status,
    standard output and standard error. The look at the start may have told of other maps."""
    for what, file, settings, tries, words in FAILING_DRIVES:
        got = start(what, file, settings)
        lines = [line for line in got[2].splitlines() if "game data: " + file in line]
        check("%s: a drive that fails: %s" % (name, what), got[0] == 0 and got[1].count("to be tried again: ") == tries and
              got[2].count("drive d is back") == tries and len(lines) == (words is not None) and
              all(words in line for line in lines), got)


def check_font_table(check, image):
    """Distinguish an empty table from one that cannot be read as a file."""
    p = Place("font table", image)
    folder = make_folder(p.base / "game", game_files())
    table = folder / "maps/fonts/font_table.txt"
    table.write_bytes(b" \n")
    got = p.start(folder)
    check("Linux: an empty font table", got[0] == 0 and "font_table.txt names no font" in got[2], got)
    table.unlink()
    table.mkdir()
    got = p.start(folder)
    check("Linux: an unreadable font table", got[0] == 0 and "SAY|port link: game data: font_table.txt cannot be read" in got[2]
          and "names no font" not in got[2], got)


def check_damaged(check, image):
    p = Place("given up", image)
    folder = spoiled(p.base / "my game")

    def said(*files):
        got = p.start(folder, PORT_TEST_GIVEN_UP="|".join("d:\\maps\\" + f for f in files) + "|t:\\maps\\a.map")
        return [line for line in got[2].splitlines() if line.startswith("END|")]
    check_given_up(check, "Linux", said)
    # The checksum of a.map takes one block. At the eight-second limit the reader still checks it.
    got = p.start(folder, PORT_TEST_GIVEN_UP=r"d:\maps\a.map", PORT_TEST_MAP_SECONDS="8")
    check("Linux: checksum at the time limit", got[0] == 0 and "END|port link: game data: a.map is damaged" in got[2], got)
    got = p.start(folder, PORT_TEST_GIVEN_UP="d:\\maps\\shared.map|d:\\maps\\a.map")
    lines = got[2].splitlines()[-2:]
    check("Linux: two maps, one window", lines[0].startswith("END|port link: game data: shared.map is damaged") and
          lines[1].startswith("port link: game data: a.map is damaged"), got)
    got = p.start(folder, PORT_TEST_GIVEN_UP="d:\\maps\\shared.map|d:\\maps\\a.map|d:\\maps\\shared.map", PORT_TEST_RUNS="1")
    lines = got[2].splitlines()[-2:]
    check("Linux: while the game runs, a window for each file, once", got[2].count("shared.map is damaged") == 1 and
          [line.startswith("SAY|port link: game data: ") for line in lines] == [True, True], got)
    files = game_files()
    damaged = p.base / "damaged.iso"
    make_image(damaged, dict(files, **{"maps/shared.map": hole(files["maps/shared.map"])}), WHOLE_DISC)
    got = p.start(damaged, PORT_TEST_GIVEN_UP="d:\\maps\\shared.map|d:\\maps\\a.map|d:\\maps\\none.map")
    lines = got[2].splitlines()[1:]
    check("Linux: a damaged map in an image", len(lines) == 2 and lines[0].startswith("END|port link: game data: shared.map is damaged") and
          "there is no none.map in %s/maps" % damaged in lines[1] and
          all(line.endswith("Copy the image of your disc again, or make it again from your disc.") for line in lines), got)
    whole = make_folder(p.base / "whole", files)
    got = p.start(whole, PORT_TEST_GIVEN_UP="|".join("d:\\maps\\" + f for f, _, _ in GIVEN_UP if "maps/" + f in files))
    check("Linux: a whole copy, given up for the disk's sake", got[0] == 0 and got[2] == "", got)
    for copy, advice in ((whole, "Copy the file again, to a disk of this PC."),
                         (damaged, "Copy the image of your disc to a disk of this PC.")):
        got = p.start(copy, PORT_TEST_GIVEN_UP=r"d:\maps\a.map", PORT_TEST_MAP_SECONDS="9")
        check("Linux: slow checksum in %s" % copy.name, got[0] == 0 and got[2].splitlines()[-1:] == [
            "END|port link: game data: the game could not use a.map, and the file is read too slowly to say why. "
            "The game's own words for it are a dirty or damaged disc. " + advice], got)
    for what, copy in (("the image", damaged), ("the folder", whole)):
        got = p.start(copy, PORT_TEST_GIVEN_UP="d:\\maps\\shared.map|d:\\maps\\a.map", PORT_TEST_UNPLUGGED="%s unplugged" % copy)
        check("Linux: %s is gone with its drive: the runtime says so, and no line here" % what, got[0] == 0 and
              not copy.exists() and "game data" not in got[2], got)
    os.rename("%s unplugged" % damaged, damaged)
    got = p.start(damaged, PORT_TEST_GIVEN_UP="d:\\maps\\shared.map|d:\\maps\\a.map", PORT_TEST_UNPLUGGED="%s unplugged" % damaged,
                  PORT_TEST_RUNS="1")
    lines = got[2].splitlines()[-3:]
    check("Linux: a drive that is back: the game tries both maps again, and a damaged one gets its line then", got[0] == 0 and
          got[1].count("to be tried again: ") == 2 and lines[:2] == ["drive d is back"] * 2 and
          lines[2].startswith("SAY|port link: game data: shared.map is damaged"), got)
    drive = make_folder(p.base / "failing drive", dict(files, **{
        "maps/shared.map": hole(files["maps/shared.map"]), "content/pack/a.map": files["maps/a.map"]}))
    check_failing_drives(check, "Linux", lambda what, file, settings: p.start(
        drive, PORT_TEST_GIVEN_UP="d:\\maps\\" + file, **settings))
    failed = {"PORT_TEST_READ_FAILED": "1", "PORT_TEST_PASSES": "14"}
    for what, file in (("another whole one", "b.map"), ("a damaged one", "shared.map")):
        got = p.start(drive, PORT_TEST_GIVEN_UP="d:\\maps\\a.map|d:\\maps\\" + file, **dict(WHILE_IT_RUNS, **failed))
        tries = {name: got[1].count("to be tried again: d:\\maps\\" + name) for name in ("a.map", file)}
        check("Linux: a drive that failed before: a whole map beside %s is not tried for ever" % what, got[0] == 0 and
              tries == {"a.map": 10, file: 10 if file == "b.map" else 0}, tries, got)
    for what, more, tries in (("as the program ends", {}, 0), ("once it is tried no more", dict(WHILE_IT_RUNS, **failed), 10)):
        got = p.start(drive, PORT_TEST_GIVEN_UP="d:\\maps\\a.map", PORT_TEST_MAP_SECONDS="9", **dict(failed, **more))
        check("Linux: a drive that failed before and is slow has its line, " + what, got[0] == 0 and
              got[1].count("to be tried again: ") == tries and got[2].count("a.map, and the file is read too slowly") == 1, got)
    pack = {"PORT_TEST_GIVEN_UP": "t:\\content\\pack\\a.map", "PORT_TEST_RUNS": "1"}
    got = p.start(drive, **dict(pack, PORT_TEST_GIVEN_UP="t:\\content\\none\\a.map"))
    check("Linux: a map pack that the player does not have", got[0] == 0 and "to be tried again" not in got[1] and
          got[2].startswith("SAY|port link: game data: the map of a map pack is missing"), got)
    got = p.start(drive, PORT_TEST_UNPLUGGED="%s unplugged" % drive, PORT_TEST_READ_FAILED="1", **pack)
    check("Linux: the drive of a map pack is back: the game tries its map again", got[0] == 0 and
          got[1].count("to be tried again: ") == 2 and got[2].splitlines() == ["drive t is back"] * 2, got)
