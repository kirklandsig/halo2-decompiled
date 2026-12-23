#!/usr/bin/env python3
"""Places past a variable's end that the objects themselves name, for
port/link.py.

The game's own compiler put its variables one behind the other, and a file
may lean on that: it declares an array of 256 words and writes the 300th, or
clears three neighbours through the address of the first. A link has its own
order, and what lies there is some other variable. This module reads every
relocation of the compiled objects, code and start values, and lists each one
whose place lies before the variable it names or at or past the end the
largest definition in the link declares.

An unoptimised object says such a place as the source does: the variable's
name and the distance. An optimised one also has names of places outside that
are never read (a loop that counts up to zero starts from the end; an index
that starts at 12 is added to the place 8 bytes before the table), so
port/link.py asks only for the unoptimised build of the game, and names the
port's C files, which are always optimised, as such: of those only the start
values are held to the variables. A place reached through a
pointer or an index is not in a relocation at all: port/link/reach.py follows
the fixed ones through the calls, and port/link/README.md ("Past a variable's
end") says what neither sees.
"""

import collections
import concurrent.futures
import struct

Place = collections.namedtuple("Place", "object section name size at")

ABSOLUTE, RELATIVE, BASED = 1, 2, 9          # the relocations that name a place in memory: by its address, from
                                             # the instruction, from the image's own base (a Linux object's)
ALLOCATED, CODE = 2, 4                       # a section the program has in memory; one it runs


def read(data):
    """({variable: its declared bytes}, [(section, name, distance, whether
    it is code)]) of a 32-bit ELF object's bytes: every variable it defines
    under a name the link sees, and every place it names by one."""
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
    sizes, places = {}, []
    for name, value, size, info, other, section in symbols:
        if info & 15 == 1 and info >> 4 and section and size:
            sizes[text(table[6], name)] = size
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
    """(the Places outside the variables they name, how many places name a
    variable, the objects not read) of a link's objects. A variable no object
    defines has no size here, and its places are not judged; nor are those the
    code of an optimised object names (optimised: some of the paths)."""
    paths, optimised = list(paths), set(optimised)
    if jobs > 1 and len(paths) > 100:
        with concurrent.futures.ProcessPoolExecutor(jobs) as pool:
            read_ = list(pool.map(read_file, [str(p) for p in paths], chunksize=16))
    else:
        read_ = [read_file(p) for p in paths]
    size, total, unread = {}, 0, []
    for path, got in zip(paths, read_):
        if got is None:
            unread.append(path)
            continue
        for name, bytes_ in got[0].items():
            size[name] = max(size.get(name, 0), bytes_)
    found = set()
    for path, got in zip(paths, read_):
        for section, name, at, code in (got[1] if got else ()):
            if code and path in optimised:
                continue
            total += name in size
            if name in size and not 0 <= at < size[name]:
                found.add(Place(path, section, name, size[name], at))
    return sorted(found, key=lambda p: (p.name, p.at, str(p.object), p.section)), total, unread
