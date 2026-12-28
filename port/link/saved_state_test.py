#!/usr/bin/env python3
"""port/link/saved_state_test.py: saved_state.py on made-up saves of made-up programs.

    python3 port/link/saved_state_test.py

The tests construct Linux and Windows programs and saved campaigns directly
from bytes. They need no compiler or game data. check_list reads src/ and
include/ to check the names and explanations in saved_known.tsv.
"""

import contextlib
import io
import re
import struct
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import saved_state  # noqa: E402
import whole  # noqa: E402
from check_results_test import CheckResults  # noqa: E402

SIGNATURE_SIZE = 20
SAVE_SIZE = saved_state.STATE + SIGNATURE_SIZE
BASE = 0x82d47000                   # where the made-up state lay
PROGRAM_BASE = 0x08050000
PROGRAM_SIZE = 0x1000
TABLE_OFFSET = 0x1000
ELF_PROGRAM_HEADER = struct.Struct("<8I")
ELF_GLOBAL_FUNCTION = (whole.ELF_GLOBAL << 4) | whole.STT_FUNC
AGAIN, ONLY_HERE = "firing_position_is_same_key", "made_up_new_one"
AGAIN_ADDRESS = PROGRAM_BASE + 0x10
ONLY_HERE_ADDRESS = PROGRAM_BASE + 0x40
ALLOCATOR_TABLE = PROGRAM_BASE + 0x80
MADE_UP_TABLE = PROGRAM_BASE + 0x100
MADE_UP_PART = PROGRAM_BASE + 0x200
COMPILER_CONSTANT = PROGRAM_BASE + 0x300
NAMES = {AGAIN_ADDRESS: "?%s@@YG_NJJ@Z" % AGAIN, ONLY_HERE_ADDRESS: "?%s@@YGXXZ" % ONLY_HERE,
         ALLOCATOR_TABLE: "??_7c_game_state_allocator@@6B@", MADE_UP_TABLE: "?made_up_table@@3PAJA",
         MADE_UP_PART: "?made_up_part@c_made_up@@QAEXXZ", COMPILER_CONSTANT: "__xmm@00010002000300040005000600070008"}


def linux_program():
    """a 32-bit Linux program of one piece, with '~' in place of '@' in its names"""
    text, symbols = b"\0", bytes(whole.ELF_SYMBOL.size)
    for value, name in NAMES.items():
        symbols += whole.ELF_SYMBOL.pack(len(text), value, 0x10, ELF_GLOBAL_FUNCTION, 0, 1)
        text += name.replace("@", "~").encode() + b"\0"
    piece = ELF_PROGRAM_HEADER.pack(saved_state.ELF_LOAD, 0, PROGRAM_BASE, PROGRAM_BASE, 0, PROGRAM_SIZE, 5, 0x1000)
    at = whole.ELF_HEADER_SIZE + len(piece)
    heads = [(0,) * 10,
             (0, whole.ELF_PROGBITS, whole.ELF_IN_PROGRAM | whole.ELF_CODE, PROGRAM_BASE, 0, 0, 0, 0, 4, 0),
             (0, whole.ELF_SYMBOLS, 0, 0, at, len(symbols), 3, 0, 4, whole.ELF_SYMBOL.size),
             (0, whole.ELF_STRING_TABLE, 0, 0, at + len(symbols), len(text), 0, 0, 1, 0)]
    head = b"\x7fELF\x01\x01\x01" + bytes(9) + struct.pack(
        "<HHIIIIIHHHHHH", 2, whole.ELF_I386, 1, PROGRAM_BASE, whole.ELF_HEADER_SIZE, at + len(symbols) + len(text),
        0, whole.ELF_HEADER_SIZE, ELF_PROGRAM_HEADER.size, 1, whole.ELF_SECTION_HEADER.size, len(heads), 0)
    return head + piece + symbols + text + b"".join(whole.ELF_SECTION_HEADER.pack(*h) for h in heads)


def windows_program(folder):
    """Write game.exe and its symbol map in folder. Return the path to game.exe."""
    pe, optional_size, section_address = 0x40, 0xe0, 0x1000
    coff = pe + len(whole.PE_SIGNATURE)
    optional = coff + whole.COFF_HEADER.size
    first_section = optional + optional_size
    data = bytearray(0x200)
    data[:2] = b"MZ"
    whole.PE_HEADER_POINTER.pack_into(data, whole.PE_HEADER_OFFSET, pe)
    whole.COFF_HEADER.pack_into(data, coff, 0, 1, 0, 0, 0, optional_size, 0)
    struct.pack_into("<I", data, optional + saved_state.PE_IMAGE_BASE_OFFSET, PROGRAM_BASE - section_address)
    whole.COFF_SECTION_HEADER.pack_into(data, first_section, b"", PROGRAM_SIZE, section_address, 0, 0, 0, 0, 0, 0, 0)
    (folder / "game.map").write_text(" game\n\n" + "".join(
        " 0001:%08x       %-26s %016x     made.obj\n" % (a - PROGRAM_BASE, n, a) for a, n in NAMES.items()))
    (folder / "game.exe").write_bytes(data)
    return folder / "game.exe"


def state(words, pool=(4, 0x20), records=0x2000):
    """Return a saved campaign with one table whose header starts at offset 0x1000.
    pool gives the record count and size in bytes. records is the offset of the first record.
    words maps byte offsets in the save to 32-bit values and can override any of these fields."""
    data = bytearray(SAVE_SIZE)
    struct.pack_into("<II", data, 0, 0x1234, BASE)
    name = b"made up things".ljust(saved_state.POOL_NAME_CAPACITY, b"\0")
    data[TABLE_OFFSET:TABLE_OFFSET + len(name)] = name
    struct.pack_into("<II", data, TABLE_OFFSET + saved_state.POOL_MAXIMUM_COUNT_OFFSET, *pool)
    struct.pack_into("<I", data, TABLE_OFFSET + saved_state.POOL_SIGNATURE_OFFSET, saved_state.POOL_MARK)
    struct.pack_into("<I", data, TABLE_OFFSET + saved_state.POOL_DATA_OFFSET, BASE + records)
    # The first object in the save points to the allocator's class table in the program.
    struct.pack_into("<I", data, saved_state.FIRST, ALLOCATOR_TABLE)
    for place, word in words.items():
        struct.pack_into("<I", data, place, word)
    return bytes(data)


check = CheckResults()
KNOWN = {0x500: AGAIN_ADDRESS}       # the save's words whose addresses the list has


class Saves:
    """Keep both test programs in one folder. ask runs saved_state.py on a save using Linux by default."""

    def __init__(self, folder):
        self.folder, self.linux, self.windows = folder, folder / "image-run.elf", windows_program(folder)
        self.linux.write_bytes(linux_program())

    def ask(self, data, program=None):
        """(the status, what it said)"""
        (self.folder / saved_state.FILE).write_bytes(data)
        said = io.StringIO()
        with contextlib.redirect_stdout(said):
            status = saved_state.main([str(self.folder / saved_state.FILE), str(program or self.linux)])
        return status, said.getvalue()


def check_addresses(saves):
    """The program's addresses in a save are found and held to the list, and numbers that only look like one are not."""
    for system, program in (("Linux", saves.linux), ("Windows", saves.windows)):
        got = saves.ask(state(KNOWN), program)
        check("%s: only known addresses" % system, got[0] == 0 and "2 addresses of the program, 2 names (0 words" in got[1] and
              "set again  %s, in no table" % AGAIN in got[1] and
              "set again  c_game_state_allocator's table of functions, in no table" in got[1], got)
        got = saves.ask(state({**KNOWN, 0x2008: ONLY_HERE_ADDRESS, 0x2028: ONLY_HERE_ADDRESS, 0x600: MADE_UP_PART}), program)
        check("%s: two that nobody knows, with their place" % system, got[0] == 1 and
              "NEW        %s, made up things +0x8, in 2 records" % ONLY_HERE in got[1] and
              "NEW        c_made_up::made_up_part, in no table" in got[1] and
              "NOT KNOWN: c_made_up::made_up_part, %s." % ONLY_HERE in got[1], got)
    got = saves.ask(state({0x500: MADE_UP_TABLE + 4, 0x504: PROGRAM_BASE - 4,
                           0x508: PROGRAM_BASE + PROGRAM_SIZE, 0x50c: COMPILER_CONSTANT}))
    check("a number that only looks like an address, two outside, and a compiler's constant", got[0] == 0 and
          "1 names (2 words" in got[1], got)


def check_places(saves):
    """Check that a relocated Windows program is recognised and a different program's save is rejected.
    Check addresses in table headers and ignore record ranges that cannot fit in the save."""
    aligned = 0xf5 * saved_state.MOVED_BY
    misaligned = 0x40
    moved = {place: word + aligned for place, word in {**KNOWN, saved_state.FIRST: ALLOCATOR_TABLE}.items()}
    got = saves.ask(state(moved), saves.windows)
    check("Windows: the program at another place",
          got[0] == 0 and "2 addresses of the program, 2 names (0 words" in got[1], got)

    for what, shift, program in (("Linux: another program's save", aligned, saves.linux),
                                 ("Windows: another program's save", misaligned, saves.windows)):
        got = saves.ask(state({saved_state.FIRST: ALLOCATOR_TABLE + shift}), program)
        check(what, got[0] == 2 and "another program wrote this save" in got[1], got)
    got = saves.ask(state({TABLE_OFFSET + 0x30: ONLY_HERE_ADDRESS}))
    check("an address in a table's head", got[0] == 1 and "made up things, its head +0x30" in got[1], got)
    for what, more in (("of no size", {"pool": (4, 0)}), ("too long", {"pool": (0x7fffffff, 0x7fffffff)}),
                       ("elsewhere", {"records": -0x100000})):
        got = saves.ask(state({0x2008: ONLY_HERE_ADDRESS}, **more))
        check("a table %s" % what, got[0] == 1 and "%s, in no table" % ONLY_HERE in got[1], got)


def check_refused(saves):
    """Expect status 2 for an absent or incomplete campaign, an unreadable or invalid program, or a missing map.
    The last check removes game.map."""
    got = saves.ask(bytes(SAVE_SIZE))
    check("a profile with no campaign", got[0] == 2 and "has no campaign in it" in got[1], got)
    got = saves.ask(state(KNOWN)[:-4096])
    check("a save cut short", got[0] == 2, got)
    got = saves.ask(state(KNOWN), saves.folder / "nowhere")
    check("no program", got[0] == 2 and "cannot be read" in got[1], got)
    got = saves.ask(state(KNOWN), saves.folder / saved_state.FILE)
    check("a program that is none", got[0] == 2 and "is no 32-bit program" in got[1], got)
    (saves.folder / "game.map").unlink()
    got = saves.ask(state(KNOWN), saves.windows)
    check("a Windows program without its names", got[0] == 2 and "game.map" in got[1], got)


def check_list():
    """The rows of saved_known.tsv name what the source has."""
    source = "\n".join(p.read_text(errors="replace") for d in ("src", "include") for p in (ROOT / d).glob("*.*"))
    rows = saved_state.known_rows()
    gone = [n for n in rows if not re.search(r"\b%s\b" % re.escape(n.split("'")[0]), source)]
    check("the known names are the source's (%d)" % len(rows), rows and not gone, gone)
    named = {w for _, why in rows.values() for w in re.findall(r"\b[a-z0-9]+(?:_[a-z0-9]+)+\b", why)}
    gone = [n for n in sorted(named) if not re.search(r"\b%s\b" % n, source)]
    check("and so is what their reasons name (%d)" % len(named), named and not gone, gone)
    check("their kinds", {k for k, _ in rows.values()} <= {saved_state.SET_AGAIN, saved_state.UNUSED}, rows)


def main():
    with tempfile.TemporaryDirectory(prefix="saved-state-") as folder:
        saves = Saves(Path(folder))
        check_addresses(saves)
        check_places(saves)
        check_refused(saves)
    check_list()
    return check.finish()


if __name__ == "__main__":
    sys.exit(main())
