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
game builds. For the port's C files, even at -O0, it checks only initial
values.

Offsets added through pointers or indices need not appear in a relocation.
port/link/reach.py follows fixed offsets through calls. See "Past a
variable's end" in port/link/docs/checks.md for the limits of both checks.
"""

import collections
import concurrent.futures
import struct

import object_files
import whole

# A reference outside a variable: the object and section it stands in, the variable's name and size
# in bytes, and the byte offset from the variable's start that it leads to (at).
Place = collections.namedtuple("Place", "object section name size at")

ABSOLUTE, RELATIVE, BASED = 1, 2, 9          # the relocations that name a place in memory: by its address, from
                                             # the instruction, from the global offset table (a Linux object's)


def read(data):
    """Read a 32-bit ELF object from bytes and return (sizes, references).
    sizes maps externally visible variable names to their sizes in bytes.
    Each reference gives (section, symbol name, signed byte offset, is code)."""
    _, strings, heads = object_files.read_elf_sections(data)

    def text(table, at):
        return whole.elf_string(data, heads[table], at).decode("latin-1")

    table = next((h for h in heads if h.kind == whole.ELF_SYMBOLS), None)
    if table is None:
        return {}, []
    symbols = list(whole.read_elf_symbols(data, table))

    # Collect sizes from definitions. A reference can name a variable
    # whose definition is in another object.
    sizes, places = {}, []
    for symbol in symbols:
        if symbol.type == whole.STT_OBJECT and symbol.binding and symbol.section and symbol.size:
            sizes[text(table.link, symbol.title)] = symbol.size

    # Each relocation points into the section to patch. The four bytes
    # there hold the offset to add to the symbol's address.
    for h in heads:
        if h.kind != whole.ELF_REFERENCES:
            continue
        target = heads[h.of]
        if not target.flags & whole.ELF_IN_PROGRAM or target.kind == whole.ELF_NO_BYTES:
            continue
        where = None
        for at, info in whole.ELF_REL.iter_unpack(data[h.start:h.start + h.length]):
            kind, symbol = info & 255, symbols[info >> 8]
            if kind not in (ABSOLUTE, RELATIVE, BASED) or not symbol.binding:
                continue
            if symbol.type in (whole.STT_FUNC, whole.ELF_SECTION):
                continue
            distance, = struct.unpack_from("<i", data, target.start + at)
            if kind == RELATIVE:
                distance += 4                # from the end of the four bytes, as a call has it
            if where is None:
                where = text(strings, target.title)
            places.append((where, text(table.link, symbol.title), distance, bool(target.flags & whole.ELF_CODE)))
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
