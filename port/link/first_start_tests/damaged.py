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
            ("b.map", lambda data: data[:-1], "b.map is cut short: 2055 of its 2056 bytes are there"),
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
