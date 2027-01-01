"""port/winplay/fault_places.py: describe addresses in a fault report.

Look up functions in the game's image map or a host library's symbol table. Also describe memory without a
backing file and addresses outside all mapped ranges. Omit file names under the caller's hidden folders."""

import bisect
import os
import struct

from winplay.elf import LOADED, ElfFile
from winplay.faults import PE_IMAGE_SIZE, PE_OPTIONAL_HEADER
from winplay.image import IMAGE_BASE, image_header

NAMES_MOST = 400000             # maximum entries examined per symbol table
# (the type of the ELF section, its words in the report):
# a library's full table of names, or else the one it gives other files
NAME_TABLES = ((2, "its full table of names"), (11, "the names it gives other files"))


def image_extent(image):
    """How many bytes of memory the image takes once loaded, by its own head; 0 when that cannot be read."""
    at, header = image_header(image) if image else (None, None)
    if header is None:
        return 0
    try:
        with open(image, "rb") as f:
            f.seek(at + PE_OPTIONAL_HEADER + PE_IMAGE_SIZE)
            return struct.unpack("<I", f.read(4))[0]
    except (OSError, struct.error):
        return 0


class HostNames:
    """The functions of the host's libraries, by the libraries' own files; nothing of the process is read."""

    def __init__(self):
        self.tables = {}

    def table(self, path):
        """(the library's loaded parts [(place in the file, address, bytes)], its functions [(address, bytes, name)], which
        table they are from), or None if no loaded parts or named functions are found."""
        if path not in self.tables:
            got = None
            try:
                with open(path, "rb") as f:
                    elf = ElfFile(f)
                    loads = [(at, address, filed) for kind, _, at, address, filed, _ in elf.parts() if kind == LOADED]
                    for wanted, words in NAME_TABLES:
                        names = elf.functions(wanted, NAMES_MOST)
                        if loads and names:
                            got = (loads, names, words)
                            break
            except (OSError, ValueError, struct.error):
                got = None
            self.tables[path] = got
        return self.tables[path]

    def name(self, path, offset):
        """Find the nearest function starting at or below the address for file offset OFFSET.
        Describe the distance from its start or, if past its known end, from its end. Return None if none is found."""
        loads, names, which = self.table(path) or ((), (), "")
        address = next((base + offset - at for at, base, filed in loads if at <= offset < at + filed), None)
        if address is None:
            return None
        i = bisect.bisect_right(names, address, key=lambda entry: entry[0]) - 1
        if i < 0:
            return None
        value, length, word = names[i]
        if length and address - value >= length:
            return "0x%x past the end of %s, the nearest function under it by %s" % (address - value - length, word, which)
        return "%s+0x%x by %s" % (word, address - value, which)


class FaultPlaces:
    """Describe addresses in RECORD using the image map PLACES (faults.Places).
    Use the image's mapping at file offset zero as its load address, falling back to BASE and then IMAGE_BASE.
    HIDE lists folders whose files must remain unnamed."""

    def __init__(self, record, image, places, base=None, hide=()):
        self.record, self.places, self.host = record, places, HostNames()
        self.hide = [os.path.realpath(h) for h in hide if h]
        real = os.path.realpath(image) if image else None
        firsts = [start for start, _, offset, name in record["files"] if name == real and offset == 0]
        self.base = min(firsts) if firsts else base if base is not None else IMAGE_BASE
        self.extent = image_extent(image)
        self.starts = [r.start for r in record["ranges"]]

    def hidden(self, path):
        real = os.path.realpath(path) if path.startswith("/") else path
        return any(real == h or real.startswith(h + os.sep) for h in self.hide)

    def name(self, path):
        if self.hidden(path):
            return "a file of the run's own folders or the user's data (not named)"
        return "the file %s" % os.path.basename(path)

    def range_at(self, address):
        """The mapped range that holds ADDRESS, or None."""
        i = bisect.bisect_right(self.starts, address) - 1
        under = self.record["ranges"][i] if i >= 0 else None
        return under if under and address < under.end else None

    def file_at(self, address):
        """The mapped file that holds ADDRESS, or None."""
        return next((f for f in self.record["files"] if f.start <= address < f.end), None)

    def kind(self, address):
        """Return the category and the matching file or memory range. Image and unmapped addresses get None."""
        if 0 <= address - self.base < self.extent:
            return "image", None
        file = self.file_at(address)
        if file:
            return "file", file
        region = self.range_at(address)
        return ("memory", region) if region else ("none", None)

    def words(self, address):
        """The kind of an address in a few words, for a count of the threads."""
        kind, mapping = self.kind(address)
        if kind == "file":
            return self.name(mapping.name)
        return {"image": "the image", "memory": "memory no file backs", "none": "no mapped range"}[kind]

    def mapped_where(self, address):
        """Describe the mapping containing ADDRESS, or return None for an unmapped value."""
        kind, mapping = self.kind(address)
        if kind == "image":
            at = address - self.base + IMAGE_BASE
            self.places.learn([at])
            return "in the image, %s" % self.places.where(at)["text"]
        if kind == "file":
            name = mapping.name
            first = min(f.start for f in self.record["files"] if f.name == name)
            # Look up the function by file offset. Report the distance from the file's first mapping.
            function = self.host.name(
                name, address - mapping.start + mapping.offset) if name.startswith("/") and not self.hidden(name) else None
            return "in %s, 0x%x above where its first mapped range begins%s" % (
                self.name(name), address - first, "" if function is None else ": %s" % function)
        if kind == "memory":
            flags = "".join(c if mapping.flags & bit else "-" for c, bit in (("r", 4), ("w", 2), ("x", 1)))
            return "in memory no file backs (a range of 0x%x bytes, %s, 0x%x into it)" % (
                mapping.end - mapping.start, flags, address - mapping.start)
        return None

    def where(self, address):
        """Describe the address or, for a gap, its distances to the neighboring ranges."""
        mapped = self.mapped_where(address)
        if mapped:
            return mapped
        i, near = bisect.bisect_right(self.starts, address), []
        if i > 0:
            near.append("0x%x above the end of the range under it" % (address - self.record["ranges"][i - 1].end))
        if i < len(self.starts):
            near.append("0x%x under the start of the range above it" % (self.starts[i] - address))
        return "in no mapped range" + (" (%s)" % ", ".join(near) if near else "")
