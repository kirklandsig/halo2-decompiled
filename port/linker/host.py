"""The PC's own side of a Linux link: its 32-bit C and C++ libraries and the names they define."""

import os
import shutil
import subprocess

from .common import environment
from .objects import STRONG_TYPES, WEAK_TYPES


# The 32-bit files a link with the PC's libraries needs: the C library's and the compiler's start-up objects, and the C, math,
# C++ and compiler support libraries. On Debian and Ubuntu all come with g++-multilib.
HOST_SHARED = ("libc.so.6", "libm.so.6", "libstdc++.so.6", "libgcc_s.so.1")
HOST_LINK_FILES = ("crt1.o", "crtbegin.o") + HOST_SHARED
HOST_LINK_PACKAGE = "g++-multilib"


def host_link_files(args):
    """List required 32-bit files that g++ -m32 cannot find.
    Return an empty list if the host link is disabled or g++ itself is missing. link_tools reports a missing g++."""
    if getattr(args, "no_host_link", False) or not shutil.which("g++"):
        return []
    return [name for name in HOST_LINK_FILES if not host_file(name)]


def host_file(name):
    """Return the path g++ -m32 finds for name, or None if it echoes the name or gives no existing path."""
    p = subprocess.run(["g++", "-m32", "-print-file-name=" + name], capture_output=True,
                       text=True, env=environment())
    out = p.stdout.strip()
    return out if out and out != name and os.path.exists(out) else None


HOST_CODE_TYPES = "TWi"  # nm letters for text, weak functions and indirect functions
HOST_DEFINITION_TYPES = STRONG_TYPES | WEAK_TYPES


def host_symbols(libraries, *options):
    """Yield the library, symbol type and name for each definition nm reports."""
    for library in libraries:
        path = host_file(library)
        if not path:
            continue
        result = subprocess.run(["nm", *options, "--defined-only", path], capture_output=True,
                                text=True, env=environment())
        for line in result.stdout.splitlines():
            parts = line.split()
            if len(parts) >= 3:
                yield library, parts[1], parts[2]


class Host:
    """The names that the PC's 32-bit files define. runtime holds those of the shared libraries. helper holds those of
    the compiler's support files, which are static libraries and start-up objects."""

    SHARED = HOST_SHARED
    STATIC = ("libgcc.a", "libgcc_eh.a", "libc_nonshared.a", "crt1.o", "crti.o",
              "crtn.o", "crtbegin.o", "crtend.o")

    def __init__(self):
        self.runtime = {}       # symbol -> library file name
        self.helper = {}        # symbol -> support file name
        self.code = set()       # the symbols of either that are code (functions)
        for library, kind, versioned in host_symbols(self.SHARED, "-D"):
            self.add_definition(self.runtime, library, kind, versioned.split("@", 1)[0])
        for library, kind, name in host_symbols(self.STATIC):
            if kind in HOST_DEFINITION_TYPES:
                self.add_definition(self.helper, library, kind, name)
        # undefined.Grouping uses C names to recognise declarations with C++ linkage.
        self.runtime_names = {name for name in self.runtime if not name.startswith("_Z")}

    def add_definition(self, definitions, library, kind, name):
        """Keep the first library defining each name and mark functions from any library."""
        definitions.setdefault(name, library)
        if kind in HOST_CODE_TYPES:
            self.code.add(name)
