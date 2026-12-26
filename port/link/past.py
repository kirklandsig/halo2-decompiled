#!/usr/bin/env python3
"""Find references before the start or at or beyond the end of a variable
in the object files passed to port/link.py.

Some game code relies on the order of neighbouring variables. For example,
it may declare an array of 256 words and write the 300th. A different link
can put another variable there.

A relocation gives a symbol and a byte offset. We check offsets in code
and initial values against the largest definition of each variable in the
link.

Optimised code can form an address outside a variable without using it
there. For example, an index starting at 12 can be added to an address
8 bytes before a table. port/link.py runs this check only for unoptimised
game builds. For the port's C files, which are always optimised, it checks
only initial values.

Offsets added through pointers or indices need not appear in a relocation.
port/link/reach.py follows fixed offsets through calls. See "Past a
variable's end" in port/link/docs/checks.md for the limits of both checks.
"""

import collections
import concurrent.futures
import struct

Place = collections.namedtuple("Place", "object section name size at")

ABSOLUTE, RELATIVE, BASED = 1, 2, 9          # the relocations that name a place in memory: by its address, from
                                             # the instruction, from the image's own base (a Linux object's)
ALLOCATED, CODE = 2, 4                       # a section the program has in memory; one it runs


def read(data):
    """Read a 32-bit ELF object from bytes and return (sizes, references).
    sizes maps externally visible variable names to their sizes in bytes.
    Each reference gives (section, symbol name, signed byte offset, is code)."""
    if data[:7] != b"\x7fELF\x01\x01\x01":
        raise ValueError("not a 32-bit ELF object")
    shoff, = struct.unpack_from("<I", data, 32)
    width, count, strings = struct.unpack_from("<HHH", data, 46)
    if width != 40 or not count:
        raise ValueError("no section table this can read")
    heads = [struct.unpack_from("<10I", data, shoff + 40 * i) for i in range(count)]

    def text(table, at):
        at += heads[table][4]
        return data[at:data.index(b"\0", at)].decode("latin-1")
    table = next((h for h in heads if h[1] == 2), None)
    if table is None:
        return {}, []
    symbols = list(struct.iter_unpack("<IIIBBH", data[table[4]:table[4] + table[5]]))

    # Collect sizes from definitions. A reference can name a variable
    # whose definition is in another object.
    sizes, places = {}, []
    for name, value, size, info, other, section in symbols:
        if info & 15 == 1 and info >> 4 and section and size:
            sizes[text(table[6], name)] = size

    # For each relocation section, h[7] identifies the section to patch.
    # Its bytes hold the offset to add to the symbol's address.
    for h in heads:
        if h[1] != 9 or not heads[h[7]][2] & ALLOCATED or heads[h[7]][1] == 8:
            continue
        where = None
        for at, info in struct.iter_unpack("<II", data[h[4]:h[4] + h[5]]):
            kind, symbol = info & 255, symbols[info >> 8]
            if kind not in (ABSOLUTE, RELATIVE, BASED) or symbol[3] & 15 in (2, 3) or not symbol[3] >> 4:
                continue
            distance, = struct.unpack_from("<i", data, heads[h[7]][4] + at)
            if kind == RELATIVE:
                distance += 4                # from the end of the four bytes, as a call has it
            if where is None:
                where = text(strings, heads[h[7]][0])
            places.append((where, text(table[6], symbol[0]), distance, bool(heads[h[7]][2] & CODE)))
    return sizes, places


def read_file(path):
    """read() of a file; None for one it cannot read."""
    try:
        with open(path, "rb") as f:
            return read(f.read())
    except (OSError, ValueError, IndexError, struct.error):
        return None


def outside(paths, jobs=1, optimised=()):
    """Return (distinct out-of-bounds Places, references checked, unread paths).
    Skip references to variables of unknown size. For paths in optimised,
    skip references from code but still check initial values."""
    paths, optimised = list(paths), set(optimised)
    if jobs > 1 and len(paths) > 100:
        with concurrent.futures.ProcessPoolExecutor(jobs) as pool:
            results = list(pool.map(read_file, [str(p) for p in paths], chunksize=16))
    else:
        results = [read_file(p) for p in paths]

    # Find the largest definition across all objects before checking any reference.
    size, total, unread = {}, 0, []
    for path, got in zip(paths, results):
        if got is None:
            unread.append(path)
            continue
        for name, bytes_ in got[0].items():
            size[name] = max(size.get(name, 0), bytes_)

    found = set()
    for path, got in zip(paths, results):
        for section, name, at, code in (got[1] if got else ()):
            if code and path in optimised:
                continue
            total += name in size
            if name in size and not 0 <= at < size[name]:
                found.add(Place(path, section, name, size[name], at))
    return sorted(found, key=lambda p: (p.name, p.at, str(p.object), p.section)), total, unread
