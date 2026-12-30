"""Makes map packs for the tests of the game's own map packs, from the player's own files.

A pack with one map is what the game reads (multiplayer_map_packages.cpp): a folder with a file `patch.lvl`, which
says what the map is called and shows its picture, and the map's own file. For several maps, write_several puts
one record per map in `patch_v3.lvl` and names an absent map in `patch.lvl`. Players' packs have another `patch_v3.lvl`,
of which only the lengths and two numbers are known (port/docs/map_packs.md). write_reported makes one of these lengths.
The first map gets its record from patch.lvl. The port tries the other maps' own files for their records,
so renumber gives a copy of a map a number of its own there.
The maps are copies of the player's own multiplayer maps under made-up names, so a match on them can be played.
The other files are made up as a whole. Nothing of the game's is printed or kept: whoever makes a pack makes it in a
folder of its own and deletes that at the end (packs.py)."""
import binascii
import os
import struct

# patch.lvl: s_map_package (src/maps/multiplayer_map_packages.cpp)
PATCH_TYPE, NEW_MAP = 2, 1                  # the type of the file and the kind of the package the game takes
PATCH_BYTES, LANGUAGES = 0x2d3fc, 9
SUM_AT, KIND_AT, PATH_AT, ID_AT = 0x4, 0x8, 0xc, 0x10c
NAMES_AT, NAME_BYTES, TEXTS_AT, TEXT_BYTES = 0x114, 0x40, 0x354, 0x100
ORDER_AT, FLAGS_AT, TEAMS_AT, PICTURE_AT = 0xc54, 0xc58, 0xc5c, 0xc6c
MAX_TEAMS, TEAM_LIMIT_COUNT = 8, 16         # one limit per game type
NOBODYS_ID = 79999                          # the map that a pack with several maps names in its patch.lvl
HIDDEN = 1                                  # the flag of a map that the menu hides until the campaign's last level is finished
PICTURE_ROW, PICTURE_ROWS = 0x370, 207      # 220 points of 4 bytes, and the rows

# a map file's header (include/maps/map_tags_and_load_progress.h)
HEADER_BYTES, VERSION_AT, BUILD_AT, BUILD_BYTES, TYPE_AT, MULTIPLAYER = 0x800, 0x4, 0x120, 0x20, 0x140, 1
# File length, timestamps of the map and its shared files, and the checksum of complete eight-byte words after the header
LENGTH_AT, MADE_AT, NEEDED_AT, TIME_BYTES, TOTAL_AT = 0x8, 0x178, 0x180, 8, 0x2d0
# where its data lies. At DATA_AT stand four words: the place of two blocks in the file, the length of each, and that of the
# memory that has the first at its start and the second at its end. The memory begins at TAG_MEMORY, with the address of the
# list of tags and the scenario's number in that list. A tag has TAG_BYTES there, and the address of its data at TAG_ADDRESS_AT
DATA_AT, TAG_MEMORY, TAGS_LIST_AT, TAGS_SCENARIO_AT = 0x10, 0x80061000, 0x8, 0xc
TAG_BYTES, TAG_ADDRESS_AT = 0x10, 0x8
# from the scenario to the map's entry for the menu, each by a list of one: its length and its address
SCENARIO_MENU_AT, MENU_MAPS_AT, ENTRY_ORDER_AT = 0x398, 0x10, 0xc4c

# a patch_v3.lvl as players have it: the number in its first and its third place, the bytes in front of the first entry, and
# the length of an entry, which has four bytes more than a record
LATER_KIND, REPORTED_HEAD, REPORTED_ENTRY = 3, 8, PATCH_BYTES + 4
MADE_UP_SUM = 0x84332211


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


def patch(map_id, file_name, name, order, flags=0, color=0xff3060c0, kind=NEW_MAP, good_sum=True):
    """A patch.lvl's bytes: the map MAP_ID in the file FILE_NAME.map, called NAME in every language, with sort order
    ORDER in the menu's list and a picture of one COLOR."""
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
    data[PICTURE_AT:] = struct.pack("<I", color) * (PICTURE_ROW // 4 * PICTURE_ROWS)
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


def write_reported(folder, patches):
    """The two files of a pack with several maps in the lengths that a player told of: patch.lvl is the first of PATCHES, and
    patch_v3.lvl has them all with another type and kind and four more bytes each, which stand at the end here. The second
    number of that file is made up."""
    entries = []
    for one in patches:
        entry = bytearray(one)
        struct.pack_into("<I", entry, 0, LATER_KIND)
        struct.pack_into("<I", entry, KIND_AT, LATER_KIND)
        entries.append(bytes(entry).ljust(REPORTED_ENTRY, b"\0"))
    write(os.path.join(folder, "patch.lvl"), patches[0])
    write(os.path.join(folder, "patch_v3.lvl"), struct.pack("<II", LATER_KIND, MADE_UP_SUM) + b"".join(entries))


def place_of(header, address):
    """Where in a map's file stands what the game has at ADDRESS once it has loaded the map."""
    first_at, first, second, memory = struct.unpack_from("<4I", header, DATA_AT)
    offset = address - TAG_MEMORY
    assert 0 <= offset < first or memory - second <= offset < memory
    return first_at + (offset if offset < first else first + offset - (memory - second))


def renumber(path, number, order):
    """Change the map number and menu order in PATH in place. The caller must supply a copy of the map.
    The header checksum combines the 32-bit halves of each complete eight-byte word after the header
    by exclusive OR. An odd number of eight-byte words also adds a fixed seed by exclusive OR.
    For each changed word, apply exclusive OR with its old value and then with its new value."""
    with open(path, "r+b") as f:
        header = f.read(HEADER_BYTES)

        def word(place):
            f.seek(place)
            return struct.unpack("<I", f.read(4))[0]

        tags = place_of(header, TAG_MEMORY)
        scenario = place_of(header, word(tags + TAGS_LIST_AT)) + (word(tags + TAGS_SCENARIO_AT) & 0xffff) * TAG_BYTES
        menu = place_of(header, word(place_of(header, word(scenario + TAG_ADDRESS_AT)) + SCENARIO_MENU_AT + 4))
        entry = place_of(header, word(menu + MENU_MAPS_AT + 4))
        total = word(TOTAL_AT)
        for place, value in ((entry, number), (entry + ENTRY_ORDER_AT, order & 0xffffffff)):
            total ^= word(place) ^ value
            f.seek(place)
            f.write(struct.pack("<I", value))
        f.seek(TOTAL_AT)
        f.write(struct.pack("<I", total))


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)
