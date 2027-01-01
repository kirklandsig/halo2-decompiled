"""Names for the speed reports' code addresses, from the program's functions and source lines
and the functions of the libraries it loaded."""
import bisect
import collections
import os
import re
import shutil
import struct
import subprocess

from measure import stages
from measure.folders import ROOT

ELF_TYPE_OFFSET = 16
ELF_TYPE = struct.Struct("<H")  # e_type in a little-endian ELF header
NM_FUNCTION_TYPES = "tTwWiI"    # nm lists text (t/T), weak (w/W) and indirect (i/I) symbols.
EXECUTABLE = 2                  # a program at a fixed place, by the type in its ELF header
NAME_MOST = 90                  # characters of a function's name in a table


def output_of(command, text=None):
    """Return the tool's standard output regardless of its exit status. Discard standard error."""
    return subprocess.run(command, input=text, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                          universal_newlines=True).stdout


def elf_type(path):
    """Return the ELF type or None for an unreadable file or missing signature.
    If the signature is present but the type field is incomplete or missing, raise struct.error."""
    try:
        with open(path, "rb") as f:
            head = f.read(ELF_TYPE_OFFSET + ELF_TYPE.size)
    except OSError:
        return None
    return ELF_TYPE.unpack_from(head, ELF_TYPE_OFFSET)[0] if head[:4] == b"\x7fELF" else None


# ---- a program and the file of its names

def with_lines(path):
    """Use the separate NAME.debug file for source lines if present, otherwise the program itself."""
    return path + ".debug" if os.path.exists(path + ".debug") else path


def copy_program(source, to):
    """A program copied to TO, with the file of its source lines. Make TO executable even when copying nothing."""
    if os.path.abspath(source) != os.path.abspath(to):
        shutil.copyfile(source, to)
        if os.path.exists(source + ".debug"):
            shutil.copyfile(source + ".debug", to + ".debug")
    os.chmod(to, 0o755)


def addresses_of(program, wanted):
    """{name: address} of the symbols WANTED, a file's own ones too; a ValueError names those a program has not."""
    out = {}
    for path in (program, program + ".debug"):
        if os.path.exists(path):
            for line in output_of(["nm", path]).splitlines():
                words = line.split()
                if len(words) == 3 and words[2] in wanted:
                    out[words[2]] = int(words[0], 16)
    missing = sorted(set(wanted) - set(out))
    if missing:
        raise ValueError("%s has no %s" % (os.path.basename(program), ", ".join(missing)))
    return out


def source_lines(program, addresses):
    """addr2line's output lines for ADDRESSES in their order. A line number can have a discriminator after it."""
    return output_of(["addr2line", "-e", with_lines(program)], "".join("0x%x\n" % a for a in addresses)).splitlines()


class Symbols:
    """A file's functions by address. DYNAMIC: only those a library names for others."""

    def __init__(self, path, dynamic=False):
        self.path = path
        self.addresses, self.names, self.ends = [], [], []
        for line in output_of(["nm", "-n", "-S", "--defined-only"] + (["-D"] if dynamic else []) + [path]).splitlines():
            words, size = line.split(), 0
            if len(words) >= 4 and re.match(r"^[0-9a-f]+$", words[1]):
                size = int(words.pop(1), 16)
            if len(words) >= 3 and words[1] in NM_FUNCTION_TYPES:
                try:
                    address = int(words[0], 16)
                except ValueError:
                    continue
                self.addresses.append(address)
                self.names.append(words[2])
                self.ends.append(address + size if dynamic and size else None)
        self.files = {}

    def function(self, address):
        """Return (start, name) for the last symbol at or before address, or (None, None) before the first.
        Dynamic symbols can leave gaps. Past a known end, keep the start and use a "(no name in ...)" label."""
        i = bisect.bisect_right(self.addresses, address) - 1
        if i < 0:
            return None, None
        if self.ends[i] is not None and address >= self.ends[i]:
            return self.addresses[i], "(no name in %s)" % os.path.basename(self.path)
        return self.addresses[i], self.names[i]

    def find_files(self, starts):
        """Cache the source path for each function start in self.files, using "??" for unknown paths."""
        todo = [a for a in starts if a not in self.files]
        if todo:
            self.files.update((a, "??") for a in todo)
            self.files.update((a, line.rsplit(":", 1)[0]) for a, line in zip(todo, source_lines(self.path, todo)))


def readable(names):
    """Map each name to its C++ spelling where possible.
    Keep the original name if c++filt is unavailable or gives no replacement."""
    mangled = sorted(set(n for n in names if n.startswith("_Z")))
    out = dict((n, n) for n in names)
    if mangled and shutil.which("c++filt"):
        out.update(zip(mangled, output_of(["c++filt"], "\n".join(mangled) + "\n").splitlines()))
    return out


class Namer:
    """Resolve addresses using the run's executable mappings from run_files.read_maps.
    Use the saved PROGRAM for matching filenames because the original path can point to a different build."""

    def __init__(self, maps, program=None):
        if program:
            maps = [(start, end, offset, program if os.path.basename(path) == os.path.basename(program) else path)
                    for start, end, offset, path in maps]
        self.maps = maps
        self.starts = [m[0] for m in maps]
        self.program = os.path.realpath(program) if program else None
        self.symbols = {}
        self.bases = {}                 # Subtract each file's load base to get the address its symbols use.
        for start, _, offset, path in maps:
            if path and path not in self.bases:
                self.bases[path] = 0 if elf_type(path) == EXECUTABLE else start - offset

    def is_program(self, path):
        return self.program is not None and os.path.realpath(path) == self.program

    def symbols_of(self, path):
        if path not in self.symbols:
            found = Symbols(path)
            if not found.addresses and not self.is_program(path):
                found = Symbols(path, dynamic=True)
            self.symbols[path] = found
        return self.symbols[path]

    def mapping(self, address):
        i = bisect.bisect_right(self.starts, address) - 1
        return self.maps[i] if i >= 0 and address < self.maps[i][1] else None

    def name_all(self, addresses):
        """Map each address to (stage, function, file). The file is a source path for the program,
        "??" for an unknown source path, or a library name even in a gap after a dynamic symbol.
        The file is empty when no symbol start is found."""
        out, by_file = {}, collections.defaultdict(list)        # path -> [(runtime address, symbol address)]
        for address in set(addresses):
            mapping = self.mapping(address)
            path = mapping[3] if mapping else ""
            if not mapping and self.program and not self.maps:
                by_file[self.program].append((address, address))
            elif not mapping:
                out[address] = ("unknown code", "?", "")
            elif not path or path.startswith("["):
                out[address] = stages.stage_of_map(path) + ("",)
            else:
                by_file[path].append((address, address - self.bases[path]))
        for path, pairs in by_file.items():
            out.update(self.name_in_program(path, pairs) if self.is_program(path)
                       else self.name_in_library(path, pairs))
        return out

    def name_in_library(self, path, pairs):
        stage, symbols = stages.stage_of_library(path), self.symbols_of(path)
        out = {}
        for address, local in pairs:
            _, name = symbols.function(local)
            out[address] = (stage, "?", "") if name is None else (stage, name, os.path.basename(path))
        return out

    def name_in_program(self, path, pairs):
        symbols = self.symbols_of(path)
        found = {address: symbols.function(local) for address, local in pairs}
        symbols.find_files(set(start for start, _ in found.values() if start is not None))
        out = {}
        for address, (start, name) in found.items():
            if name is None:
                out[address] = ("image, no symbol", "?", "")
                continue
            source = symbols.files[start]
            unknown = "image, no source line" if source.startswith("??") else "image, other source"
            out[address] = (stages.stage_of_file(source) or unknown, name, source.replace(ROOT + os.sep, ""))
        return out
