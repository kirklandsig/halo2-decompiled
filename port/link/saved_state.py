#!/usr/bin/env python3
"""port/link/saved_state.py: which addresses of the program a saved campaign holds.

    python3 port/link/saved_state.py SAVE PROGRAM

The game saves a campaign as its state lies in memory, 0x3fe000 bytes at one address,
and reads it back the same way. The console has one program for ever, so an
address in the state stayed right there. The port's program is another one in
each version, on each system, and on Windows at another place after each start
of the PC. So a function or a variable whose address the state holds is not
there any more when the save is loaded, and the game has to set it again, or
never use it, before something calls it. A machine that joins a running game
is sent the host's state in the same way.

SAVE is a saved campaign, or a folder that has some below it, such as the folder
of the console's drive u: with the saves. Of several the newest is taken.
PROGRAM is the one that wrote it: link.py's image-run.elf, or a Windows image
with its .map beside it. The state's first object begins with the address of its
class table, the compiler's table of the class's virtual functions, which lies
in the program. This can rule out a program and says how far Windows may have
moved it.

The report lists words that match the start of a function, variable or class
table in the program. It gives each name, its location in the state's tables
and the number of matches. It checks the names against saved_known.tsv,
which explains why each known address does no harm.

The summary also gives the state's size and base address. It counts other
words that fall in the program's loaded address ranges without printing
their values.

The exit status is 0 if all names are known, 1 if any name is new and 2 if
there is nothing to read or the class table does not fit the program.
The script uses only the standard library.

Start at main. It reads the save with saved and the executable with program.
Then moved uses the first object's class table to adjust the program's
addresses. Finally, addresses counts matches and main checks their names
against saved_known.tsv.
"""

import argparse
import collections
import re
import struct
import sys
from pathlib import Path

import whole

HERE = Path(__file__).resolve().parent
KNOWN = HERE / "saved_known.tsv"
FILE = "auxilary.bin"               # a campaign's file in its save's folder (port/runtime/save_files.h)
STATE = 0x3fe000                    # the state's bytes (game_state_profile_file.cpp); the signature comes after them
STATE_BASE_OFFSET = 4
# s_record_pool in include/base/data_array.h
POOL_MARK, POOL_HEAD = 0x64407440, 0x4c
POOL_NAME_CAPACITY = 32
POOL_MAXIMUM_COUNT_OFFSET = 0x20
POOL_SIGNATURE_OFFSET = 0x2c
POOL_DATA_OFFSET = 0x44
# the state's first object, behind its header (game_state_allocate_storage), and its class table
FIRST, FIRST_TABLE = 0x1288, "??_7c_game_state_allocator@@6B@"
MOVE_STEP = 0x10000                 # Windows moves a program by whole pieces of this size
SET_AGAIN, UNUSED = "set again", "not used"


class Unusable(Exception):
    """why there is nothing to look at, a sentence for the one who asked"""


# ---- the program ----

ELF_PROGRAM_TABLE_OFFSET = 28
ELF_PROGRAM_STRIDE_OFFSET = 42
ELF_LOAD = 1
PE_IMAGE_BASE_OFFSET = 28       # from the start of the 32-bit optional header
COFF_VIRTUAL_SIZE_OFFSET = 8   # virtual size and address follow the section name


def elf_program(data):
    """([(start, end)] of what it loads, {address: name}) of a 32-bit Linux program"""
    place, = struct.unpack_from("<I", data, ELF_PROGRAM_TABLE_OFFSET)
    size, count = struct.unpack_from("<HH", data, ELF_PROGRAM_STRIDE_OFFSET)
    loads, names = [], {}
    for i in range(count):
        kind, _, start, _, _, length = struct.unpack_from("<6I", data, place + i * size)
        if kind == ELF_LOAD:
            loads.append((start, start + length))
    # Read every ordinary symbol table. whole.Elf reads only the first and also looks up section names.
    sections = whole.elf_sections(data)
    for table in sections:
        if table.kind != whole.ELF_SYMBOLS:
            continue
        strings = sections[table.link]
        for symbol in whole.read_elf_symbols(data, table):
            if symbol.section and symbol.type in (whole.STT_NOTYPE, whole.STT_OBJECT, whole.STT_FUNC):
                name = whole.elf_string(data, strings, symbol.title)
                names.setdefault(symbol.value, name.decode("ascii", "replace").replace("~", "@"))
    return loads, names


def windows_program(data, path):
    """Return the loaded address ranges and a map from addresses to names.
    Read the ranges from the Windows executable and the names from the
    linker's map. Adjust the names if the two files give different load addresses."""
    try:
        text = path.with_suffix(".map").read_text(errors="replace")
    except OSError:
        raise Unusable("%s has no %s beside it, which has the names" % (path, path.with_suffix(".map").name))
    pe, = whole.PE_HEADER_POINTER.unpack_from(data, whole.PE_HEADER_OFFSET)
    coff = pe + len(whole.PE_SIGNATURE)
    _, count, _, _, _, optional_size, _ = whole.COFF_HEADER.unpack_from(data, coff)
    optional = coff + whole.COFF_HEADER.size
    base, = struct.unpack_from("<I", data, optional + PE_IMAGE_BASE_OFFSET)
    sections = optional + optional_size
    loads, names = [], {}
    for i in range(count):
        # Read the virtual size and address alone. The rest of a header is not needed and may lie past the end of data.
        section = sections + i * whole.COFF_SECTION_HEADER.size
        length, start = struct.unpack_from("<II", data, section + COFF_VIRTUAL_SIZE_OFFSET)
        loads.append((base + start, base + start + length))
    preferred = re.search(r"^ Preferred load address is ([0-9a-f]+)", text, re.M)
    by = base - int(preferred.group(1), 16) if preferred else 0
    for m in re.finditer(r"^ [0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{16})\s", text, re.M):
        names.setdefault(int(m.group(2), 16) + by, m.group(1))
    return loads, names


def program(path):
    try:
        data = path.read_bytes()
    except OSError as e:
        raise Unusable("%s cannot be read (%s)" % (path, e.strerror))
    if data[:5] == b"\x7fELF\x01":
        loads, names = elf_program(data)
    elif data[:2] == b"MZ":
        loads, names = windows_program(data, path)
    else:
        raise Unusable("%s is no 32-bit program" % path)
    # the compiler's own constants are no variables: nothing keeps the address of one
    names = {a: n for a, n in names.items() if not n.startswith(("__xmm@", "__real@", "__ymm@"))}
    if not names:
        raise Unusable("%s names none of its functions" % path)
    return loads, names


def plain(name):
    """a Microsoft name as the source has it: the function or variable, or whose table of functions it is"""
    table = re.match(r"\?\?_7(\w+)@", name)
    if table:
        return table.group(1) + "'s table of functions"
    member = re.match(r"\?(\w+)@(\w+)@@", name)
    if member:
        return "%s::%s" % (member.group(2), member.group(1))
    return re.sub(r"^\?(\w+)@@.*", r"\1", name)


# ---- the save ----

def state_base(state):
    """Read the address at which the game stored this state, or zero for an empty campaign."""
    return struct.unpack_from("<I", state, STATE_BASE_OFFSET)[0]


def saved(path):
    """Return the state bytes of a saved campaign.
    For a folder, choose the newest auxilary.bin below it, even if it is empty.
    Raise Unusable if the chosen file has no campaign. Do not try an older file."""
    if path.is_dir():
        found = sorted(path.rglob(FILE), key=lambda p: p.stat().st_mtime)
        if not found:
            raise Unusable("no campaign is saved in %s" % path)
        path = found[-1]
    try:
        state = path.read_bytes()[:STATE]
    except OSError as e:
        raise Unusable("%s cannot be read (%s)" % (path, e.strerror))
    if len(state) < STATE or not state_base(state):
        raise Unusable("%s has no campaign in it: the game keeps its room there from a profile's first game on" % path)
    return state


def tables(state, base):
    """Find the tables in the saved state by their header signatures.
    Return a list of (start, end, name, record size). The bounds are byte
    offsets from the start of the state. The end is just past the last byte.
    Give each header its own entry as a single record. Use base to turn
    the saved address of the records into an offset. Include the records
    only if their size is nonzero and their range fits in the state."""
    got = []
    for mark in re.finditer(re.escape(struct.pack("<I", POOL_MARK)), state):
        head = mark.start() - POOL_SIGNATURE_OFFSET
        if head < 0 or head % 4:
            continue
        capacity, record_size = struct.unpack_from("<II", state, head + POOL_MAXIMUM_COUNT_OFFSET)
        records = struct.unpack_from("<I", state, head + POOL_DATA_OFFSET)[0] - base
        name = state[head:head + POOL_NAME_CAPACITY].split(b"\0")[0].decode("ascii", "replace")
        got.append((head, head + POOL_HEAD, name + ", its head", POOL_HEAD))
        end = records + capacity * record_size
        if 0 <= records and record_size and end <= len(state):
            got.append((records, end, name, record_size))
    return got


def moved(state, loads, names, moves):
    """Return the program's loaded ranges and address-to-name map at the addresses used in the save.
    The first object's class table gives the displacement. If moves is false,
    it must be zero. Otherwise it must be a multiple of MOVE_STEP.
    Raise Unusable if the program lacks the table or the displacement does not fit."""
    here = next((a for a, n in names.items() if n == FIRST_TABLE), None)
    if here is None:
        raise Unusable("the program has no %s: it is not the whole game" % plain(FIRST_TABLE))
    by = struct.unpack_from("<I", state, FIRST)[0] - here
    if by % MOVE_STEP or by and not moves:
        raise Unusable("another program wrote this save, or saved it last")
    return [(start + by, end + by) for start, end in loads], {a + by: n for a, n in names.items()}


def addresses(state, loads, names):
    """{(name, place): how often} of the program's names in the state, and how many other words fall in its loaded ranges:
    numbers, as far as anyone has seen"""
    base = state_base(state)
    state_tables = tables(state, base)
    found, inside = collections.Counter(), 0
    low = min(start for start, _ in loads)
    high = max(end for _, end in loads)
    for i, (word,) in enumerate(struct.iter_unpack("<I", state)):
        if not low <= word < high:
            continue
        if word not in names:
            inside += any(start <= word < end for start, end in loads)
            continue
        at = i * 4
        places = [(end - start, start, name, size) for start, end, name, size in state_tables if start <= at < end]
        if places:
            _, start, name, size = min(places)
            place = "%s +0x%x" % (name, (at - start) % size)
        else:
            place = "in no table"
        found[plain(names[word]), place] += 1
    return found, inside


def known_rows(path=KNOWN):
    """Map each saved name to its kind and reason.
    Unlike whole.read_known, skip the heading and leave validation of the kinds to saved_state_test.check_list."""
    rows = {}
    for line in path.read_text().splitlines():
        if line and not line.startswith("#"):
            name, kind, why = line.split("\t")
            if name != "name":
                rows[name] = (kind, why)
    return rows


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("save", type=Path, metavar="SAVE", help="a saved campaign, or a folder with some below it")
    ap.add_argument("program", type=Path, metavar="PROGRAM", help="the program that wrote it")
    args = ap.parse_args(argv)
    try:
        state = saved(args.save)
        loads, names = program(args.program)
        loads, names = moved(state, loads, names, args.program.suffix.lower() == ".exe")
        found, inside = addresses(state, loads, names)
    except Unusable as e:
        print("saved_state.py: %s" % e)
        return 2
    rows, new = known_rows(), []
    print("the campaign's state, %d bytes for 0x%08x: %d addresses of the program, %d names (%d words more only look "
          "like one)" % (len(state), state_base(state), sum(found.values()),
                         len({n for n, _ in found}), inside))
    for (name, place), count in sorted(found.items()):
        kind = rows.get(name, ("NEW",))[0]
        if kind == "NEW" and name not in new:
            new.append(name)
        print("  %-10s %s, %s%s" % (kind, name, place, ", in %d records" % count if count > 1 else ""))
    if new:
        print("NOT KNOWN: %s. After a load by another build the state holds the old program's address: read who uses it, "
              "then have the source set it again after a load, or add a row to saved_known.tsv. (Or it is a number that "
              "happens to be like one, as small ones are in a Windows program, which lies low in memory: then a save of the "
              "Linux program has not got it)" % ", ".join(new))
    return 1 if new else 0


if __name__ == "__main__":
    sys.exit(main())
