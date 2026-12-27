"""Makes map packs for the tests of the game's own map packs, from the player's own files.

A pack with one map is what the game reads (src/multiplayer_map_packages.cpp): a folder with a file `patch.lvl`, which
says what the map is called and shows its picture, and the map's own file. For several maps, write_several puts
one record per map in `patch_v3.lvl` and names an absent map in `patch.lvl`. The size of a real `patch_v3.lvl`
suggests that it holds consecutive `patch.lvl` records, but the layout is unconfirmed (port/docs/map_packs.md).
The maps are copies of the player's own multiplayer maps under made-up names, so a match on them can be played.
The other files are made up as a whole. Nothing of the game's is printed or kept: whoever makes a pack makes it in a
folder of its own and deletes that at the end (packs.py)."""
import binascii
import os
import struct

# patch.lvl: s_map_package (src/multiplayer_map_packages.cpp)
PATCH_TYPE, NEW_MAP = 2, 1                  # the type of the file and the kind of the package the game takes
PATCH_BYTES, LANGUAGES = 0x2d3fc, 9
SUM_AT, KIND_AT, PATH_AT, ID_AT = 0x4, 0x8, 0xc, 0x10c
NAMES_AT, NAME_BYTES, TEXTS_AT, TEXT_BYTES = 0x114, 0x40, 0x354, 0x100
ORDER_AT, FLAGS_AT, TEAMS_AT, PICTURE_AT = 0xc54, 0xc58, 0xc5c, 0xc6c
MAX_TEAMS, TEAM_LIMIT_COUNT = 8, 16         # one limit per game type
NOBODYS_ID = 79999                          # the map that a pack with several maps names in its patch.lvl
HIDDEN = 1                                  # the flag of a map that the menu hides until the campaign's last level
PICTURE_ROW, PICTURE_ROWS = 0x370, 207      # 220 points of 4 bytes, and the rows

# a map file's header (include/map_tags_and_load_progress.h)
HEADER_BYTES, VERSION_AT, BUILD_AT, BUILD_BYTES, TYPE_AT, MULTIPLAYER = 0x800, 0x4, 0x120, 0x20, 0x140, 1
# its length; when it was made, and when each of the shared files was that it goes with
LENGTH_AT, MADE_AT, NEEDED_AT, TIME_BYTES = 0x8, 0x178, 0x180, 8


def multiplayer_maps(maps):
    """The player's own multiplayer maps in the folder MAPS, by their files' names."""
    found = []
    for name in sorted(os.listdir(maps)):
        if name.lower().endswith(".map"):
            with open(os.path.join(maps, name), "rb") as f:
                header = f.read(HEADER_BYTES)
            if len(header) == HEADER_BYTES and struct.unpack_from("<H", header, TYPE_AT)[0] == MULTIPLAYER:
                found.append(os.path.join(maps, name))
    return found


def identity(header):
    """What tells one map from another by its header: its length and when it was made."""
    return header[LENGTH_AT:LENGTH_AT + 4], header[MADE_AT:MADE_AT + TIME_BYTES]


def patch(map_id, file_name, name, order, flags=0, colour=0xff3060c0, kind=NEW_MAP, good_sum=True):
    """A patch.lvl's bytes: the map MAP_ID in the file FILE_NAME.map, called NAME in every language, with sort order
    ORDER in the menu's list and a picture of one COLOUR."""
    data = bytearray(PATCH_BYTES)
    struct.pack_into("<I", data, 0, PATCH_TYPE)
    struct.pack_into("<I", data, KIND_AT, kind)
    path = ("scenarios\\multi\\made_up\\" + file_name).encode("ascii")
    data[PATH_AT:PATH_AT + len(path)] = path
    struct.pack_into("<i", data, ID_AT, map_id)
    for language in range(LANGUAGES):
        for at, room, words in ((NAMES_AT, NAME_BYTES, name), (TEXTS_AT, TEXT_BYTES, "Made for a test: " + name)):
            text = words.encode("utf-16-le")[:room - 2]
            data[at + language * room:at + language * room + len(text)] = text
    struct.pack_into("<i", data, ORDER_AT, order)
    data[FLAGS_AT] = flags
    data[TEAMS_AT:TEAMS_AT + TEAM_LIMIT_COUNT] = bytes([MAX_TEAMS]) * TEAM_LIMIT_COUNT
    data[PICTURE_AT:] = struct.pack("<I", colour) * (PICTURE_ROW // 4 * PICTURE_ROWS)
    # The game computes CRC-32 over the file with the checksum field set to zero.
    # Undo the final bit inversion that binascii.crc32 applies.
    total = binascii.crc32(data) ^ 0xffffffff
    struct.pack_into("<I", data, SUM_AT, total if good_sum else total ^ 1)
    return bytes(data)


def write_several(folder, patches, front=b"", cut=0):
    """Write the supporting files for a pack with several maps. The caller supplies the map files.
    PATCHES contains one patch.lvl record per map. Join the records to make patch_v3.lvl.
    Add FRONT before the first record and remove CUT bytes from the end."""
    data = front + b"".join(patches)
    write(os.path.join(folder, "patch_v3.lvl"), data[:len(data) - cut])
    write(os.path.join(folder, "patch.lvl"), patch(NOBODYS_ID, "nobodys_map", "Nobody's map", -1000))
    for name in ("ContentImage.xbx", "contentmeta.xbx"):
        write(os.path.join(folder, name), b"the console's own page has these, and the game never reads them")


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)
