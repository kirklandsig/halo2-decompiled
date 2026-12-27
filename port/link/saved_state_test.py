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

SIGNATURE_SIZE = 20
SAVE_SIZE = saved_state.STATE + SIGNATURE_SIZE
BASE = 0x82d47000                   # where the made-up state lay
FIRST = 0x08050000                  # where the made-up programs lie, 0x1000 bytes
AGAIN, ONLY_HERE = "firing_position_is_same_key", "made_up_new_one"
NAMES = {FIRST + 0x10: "?%s@@YG_NJJ@Z" % AGAIN, FIRST + 0x40: "?%s@@YGXXZ" % ONLY_HERE,
         FIRST + 0x80: "??_7c_game_state_allocator@@6B@", FIRST + 0x100: "?made_up_table@@3PAJA",
         FIRST + 0x200: "?made_up_part@c_made_up@@QAEXXZ", FIRST + 0x300: "__xmm@00010002000300040005000600070008"}


def linux_program():
    """a 32-bit Linux program of one piece, with '~' in place of '@' in its names"""
    text, symbols = b"\0", b"\0" * 16
    for value, name in NAMES.items():
        symbols += struct.pack("<IIIBBH", len(text), value, 0x10, 0x12, 0, 1)
        text += name.replace("@", "~").encode() + b"\0"
    piece = struct.pack("<8I", 1, 0, FIRST, FIRST, 0, 0x1000, 5, 0x1000)
    at = 52 + len(piece)
    heads = [(0,) * 10, (0, 1, 6, FIRST, 0, 0, 0, 0, 4, 0), (0, 2, 0, 0, at, len(symbols), 3, 0, 4, 16),
             (0, 3, 0, 0, at + len(symbols), len(text), 0, 0, 1, 0)]
    head = b"\x7fELF\x01\x01\x01" + b"\0" * 9 + struct.pack("<HHIIIIIHHHHHH", 2, 3, 1, FIRST, 52, at + len(symbols) + len(text),
                                                            0, 52, 32, 1, 40, len(heads), 0)
    return head + piece + symbols + text + b"".join(struct.pack("<10I", *h) for h in heads)


def windows_program(folder):
    """Write game.exe and its symbol map in folder. Return the path to game.exe."""
    header, optional_size = 0x40, 0xe0
    first_section = header + 24 + optional_size
    data = bytearray(0x200)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 60, header)
    struct.pack_into("<H", data, header + 6, 1)
    struct.pack_into("<H", data, header + 20, optional_size)
    struct.pack_into("<I", data, header + 52, FIRST - 0x1000)
    struct.pack_into("<II", data, first_section + 8, 0x1000, 0x1000)
    (folder / "game.map").write_text(" game\n\n" + "".join(
        " 0001:%08x       %-26s %016x     made.obj\n" % (a - FIRST, n, a) for a, n in NAMES.items()))
    (folder / "game.exe").write_bytes(data)
    return folder / "game.exe"


def state(words, pool=(4, 0x20), records=0x2000):
    """Return a saved campaign with one table whose header starts at offset 0x1000.
    pool gives the record count and size in bytes. records is the offset of the first record.
    words maps byte offsets in the save to 32-bit values and can override any of these fields."""
    data = bytearray(SAVE_SIZE)
    struct.pack_into("<II", data, 0, 0x1234, BASE)
    data[0x1000:0x1000 + 32] = b"made up things".ljust(32, b"\0")
    struct.pack_into("<II", data, 0x1020, *pool)
    struct.pack_into("<I", data, 0x102c, saved_state.POOL_MARK)
    struct.pack_into("<I", data, 0x1044, BASE + records)
    # The first object in the save points to the allocator's class table in the program.
    struct.pack_into("<I", data, saved_state.FIRST, FIRST + 0x80)
    for place, word in words.items():
        struct.pack_into("<I", data, place, word)
    return bytes(data)


fails = []


def check(name, good, *seen):
    print("%s %s%s" % ("ok  " if good else "FAIL", name, "" if good else ": %s" % (seen,)))
    fails.extend([] if good else [name])


KNOWN = {0x500: FIRST + 0x10}       # the save's words whose addresses the list has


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
        got = saves.ask(state({**KNOWN, 0x2008: FIRST + 0x40, 0x2028: FIRST + 0x40, 0x600: FIRST + 0x200}), program)
        check("%s: two that nobody knows, with their place" % system, got[0] == 1 and
              "NEW        %s, made up things +0x8, in 2 records" % ONLY_HERE in got[1] and
              "NEW        c_made_up::made_up_part, in no table" in got[1] and
              "NOT KNOWN: c_made_up::made_up_part, %s." % ONLY_HERE in got[1], got)
    got = saves.ask(state({0x500: FIRST + 0x104, 0x504: FIRST - 4, 0x508: FIRST + 0x1000, 0x50c: FIRST + 0x300}))
    check("a number that only looks like an address, two outside, and a compiler's constant", got[0] == 0 and
          "1 names (2 words" in got[1], got)


def check_places(saves):
    """Check that a relocated Windows program is recognised and a different program's save is rejected.
    Check addresses in table headers and ignore record ranges that cannot fit in the save."""
    aligned = 0xf5 * saved_state.MOVED_BY
    misaligned = 0x40
    moved = {place: word + aligned for place, word in {**KNOWN, saved_state.FIRST: FIRST + 0x80}.items()}
    got = saves.ask(state(moved), saves.windows)
    check("Windows: the program at another place",
          got[0] == 0 and "2 addresses of the program, 2 names (0 words" in got[1], got)

    for what, shift, program in (("Linux: another program's save", aligned, saves.linux),
                                 ("Windows: another program's save", misaligned, saves.windows)):
        got = saves.ask(state({saved_state.FIRST: FIRST + 0x80 + shift}), program)
        check(what, got[0] == 2 and "another program wrote this save" in got[1], got)
    got = saves.ask(state({0x1030: FIRST + 0x40}))
    check("an address in a table's head", got[0] == 1 and "made up things, its head +0x30" in got[1], got)
    for what, more in (("of no size", {"pool": (4, 0)}), ("too long", {"pool": (0x7fffffff, 0x7fffffff)}),
                       ("elsewhere", {"records": -0x100000})):
        got = saves.ask(state({0x2008: FIRST + 0x40}, **more))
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
    print("%s" % ("FAILED: %d" % len(fails) if fails else "all checks passed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
