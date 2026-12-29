"""port/test_discs.py: made-up copies of the game for tests, as a folder or as the image of a disc.

The files are small and have the headers that the port reads. Nothing in them is the game's.
make_image writes an image from {name: bytes}, or from files on the disk where a test wants one of a real size
(a pathlib.Path in the place of the bytes).

It needs nothing else of the port, as test_programs.py beside it.
Python 3's standard library only.
"""
import pathlib
import random
import shutil
import struct

ENTRY_HEADER = struct.Struct("<HHIIBB")  # a directory entry before its name:
# the left and the right entry in units of 4 bytes, the sector, the size, 0x10 for a folder or 0x80 for a file, and the
# length of the name
SECTOR, MARK = 2048, b"MICROSOFT*XBOX*MEDIA"
FILM_MARK_SECTOR, ROOT_INFO_SECTOR, FIRST_DATA_SECTOR = 16, 32, 40
# WHOLE_DISC is the byte offset of the game partition. FAR adds 3,200,000 empty sectors before the files.
WHOLE_DISC, FAR = 0x18300000, 3200000
BUILD = b"02.09.27.09809"               # the build of the game these sources are (src/saves/version_compatibility.cpp)
FONT_VERSION_OFFSET, FONT_VERSION = 0x200, 0xf0000001
MAP_VERSION = 8
MAP_LENGTH_OFFSET = 8
MAP_BUILD_OFFSET, MAP_BUILD_BYTES = 0x120, 0x20
MAP_SHARED_FLAG_OFFSET, MAP_SHARED_TIME_OFFSET = 0x175, 0x188
MAP_NAME_OFFSET, MAP_NAME_BYTES = 0x198, 0x20
MAP_CHECKSUM_OFFSET, MAP_FOOTER_OFFSET = 0x2d0, 0x7fc


def checksum(data):
    """the game's checksum of a map's contents (checksum_mmx.cpp), worked out another way than port/link/map_file.c"""
    count = len(data) // 8
    total = 0x8040201008040201 if count & 1 else 0
    whole = int.from_bytes(data[:count * 8], "little")
    # the exclusive-or of all 8-byte words, by halving
    words = 1
    while words < max(count, 1):
        words *= 2
    while words > 1:
        words //= 2
        whole = (whole >> (64 * words)) ^ (whole & ((1 << (64 * words)) - 1))
    total ^= whole
    return (total ^ (total >> 32)) & 0xffffffff


def made_map(extra=100, kind=0, build=BUILD, head=b"daeh", seed=1):
    """A made-up map file: a header of SECTOR bytes, then extra random bytes, the last one never 0.
    The header has the build's name, the checksum of those bytes and the map's type, kind: 0 campaign, 1 multiplayer,
    2 main menu, 3 shared, 4 shared by the campaign (include/maps/map_types.h)."""
    body = random.Random(seed).randbytes(extra - 1) + b"\1"
    data = head + struct.pack("<iI", MAP_VERSION, SECTOR + extra)
    data = data.ljust(MAP_BUILD_OFFSET, b"\0") + build.ljust(MAP_BUILD_BYTES, b"\0") + struct.pack("<h", kind)
    data = data.ljust(MAP_NAME_OFFSET, b"\0") + b"level".ljust(MAP_NAME_BYTES, b"\0")
    data = data.ljust(MAP_CHECKSUM_OFFSET, b"\0") + struct.pack("<I", checksum(body))
    return data.ljust(MAP_FOOTER_OFFSET, b"\0") + b"toof" + body


def game_files():
    """the files of a made-up disc: {name: bytes}"""
    font = b"\0" * FONT_VERSION_OFFSET + struct.pack("<I", FONT_VERSION) + b"\1" * 60
    return {"default.xbe": b"XBEH" + b"\2" * 5000, "maps/mainmenu.map": made_map(3 * SECTOR, 2, seed=2),
            "maps/shared.map": made_map(2500001, 3, seed=3), "maps/single_player_shared.map": made_map(1048584, 4, seed=4),
            "maps/a.map": made_map(70000, 0, seed=5), "maps/b.map": made_map(8, 1, seed=6),
            "maps/fonts/font_table.txt": b"one-12\r\n", "maps/fonts/one-12": font,
            "bink/intro.bik": b"\4" * 300001, "bink/end.bik": b"\5" * 7,
            "extras/title.bik": b"\3" * 3000, "r\xe9ad me?.txt": b"not taken"}


def tree_of(entries, change=None):
    """Return the bytes of a balanced directory tree of (name, sector, size, is_folder) entries, in whole sectors.
    The caller sorts the entries by uppercase name. change(table, places), if given, returns the table to use instead.
    places gives the offset in the table of each entry, by its row number in entries."""
    order, places, at = [], {}, 0

    def visit(low, high):
        if low >= high:
            return None
        middle = (low + high) // 2
        order.append(middle)
        return middle, visit(low, middle), visit(middle + 1, high)
    top = visit(0, len(entries))
    for i in order:
        size = (ENTRY_HEADER.size + len(entries[i][0]) + 3) // 4 * 4
        if at // SECTOR != (at + size - 1) // SECTOR:
            at = (at // SECTOR + 1) * SECTOR
        places[i] = at
        at += size
    table = bytearray(b"\xff" * ((at + SECTOR - 1) // SECTOR * SECTOR))

    def write(node):
        if node is None:
            return 0
        i, left, right = node
        name, sector, size, folder = entries[i]
        data = ENTRY_HEADER.pack(write(left), write(right), sector, size, 0x10 if folder else 0x80, len(name)) + \
            name.encode("latin-1")
        table[places[i]:places[i] + len(data)] = data
        return places[i] // 4
    write(top)
    return bytes(change(table, places) if change else table)


def length_of(data):
    """The length of a made-up file: its bytes, or a file on the disk that has them."""
    return data.stat().st_size if isinstance(data, pathlib.Path) else len(data)


def write_data(to, data):
    """Write a made-up file's bytes, from memory or from the disk."""
    if isinstance(data, pathlib.Path):
        with open(data, "rb") as source:
            shutil.copyfileobj(source, to, 1 << 20)
    else:
        to.write(data)


def make_image(path, files, base=0, change=None, tables=None, last=False, far=0):
    """Write a disc image and return {file: byte offset in the image}.

    The game partition starts at byte base. Its sector 32 says where the root table is, and the tables and files begin
    at sector 40. Directory tables precede the files unless last is true.
    Leave a gap of far sectors before the first file. Write the film partition marker if base is nonzero.

    change(folder, table, offsets) returns the table to use, first for sizing, then for writing.
    Entry offsets are relative to that table.
    If supplied, tables receives {folder: (byte offset in the image, size in bytes)}.
    """
    folders, sector, sectors = {}, FIRST_DATA_SECTOR, {}
    for name in files:
        parts = name.split("/")
        for i in range(len(parts)):
            folders.setdefault("/".join(parts[:i]), set()).add(parts[i])

    def table(folder):
        rows = []
        for part in sorted(folders[folder], key=str.upper):
            whole = (folder + "/" if folder else "") + part
            size = sizes.get(whole, 0) if whole in folders else length_of(files[whole])
            rows.append((part, sectors.get(whole, 0), size, whole in folders))

        def change_entries(table_bytes, offsets_by_row):
            """Give the caller the offset of each entry by name."""
            offsets = {rows[i][0]: offset for i, offset in offsets_by_row.items()}
            return change(folder, table_bytes, offsets)

        return tree_of(rows, change_entries if change else None)

    def byte_offset(name):
        """Return the start of this file or directory table in the image."""
        return base + sectors[name] * SECTOR

    # The first pass measures each table with zeroes for the sizes and sectors of its subfolders.
    sizes = {}
    sizes = {folder: len(table(folder)) for folder in folders}
    for name in sorted(files) + sorted(folders) if last else sorted(folders) + sorted(files):
        if far and name in files:
            sector, far = sector + far, 0
        sectors[name] = sector
        sector += ((length_of(files[name]) if name in files else sizes[name]) + SECTOR - 1) // SECTOR + 1
    with open(path, "wb") as f:
        for name, data in list(files.items()) + [(folder, table(folder)) for folder in folders]:
            f.seek(byte_offset(name))
            write_data(f, data)
        head = (MARK + struct.pack("<II", sectors[""], sizes[""])).ljust(SECTOR - len(MARK), b"\0") + MARK
        f.seek(base + ROOT_INFO_SECTOR * SECTOR)
        f.write(head)
        if base:
            f.seek(FILM_MARK_SECTOR * SECTOR)
            f.write(b"\1CD001\1")
        f.truncate(base + sector * SECTOR)
    if tables is not None:
        tables.update({folder: (byte_offset(folder), sizes[folder]) for folder in folders})
    return {name: byte_offset(name) for name in files}


def make_folder(path, files):
    for name, data in files.items():
        (path / name).parent.mkdir(parents=True, exist_ok=True)
        (path / name).write_bytes(data)
    return path


def taken(files):
    """what the game has of these files: what a copy of their image holds, and what drive d: shows of it"""
    return {name: data for name, data in files.items() if name.lower() == "default.xbe" or
            name.lower().startswith(("maps/", "bink/"))}
