"""The PC's own side of a Linux link: its 32-bit C and C++ libraries and the names they define."""

import os
import shutil
import subprocess

from .common import environment
from .objects import STRONG_TYPES, WEAK_TYPES


# The 32-bit files a link with the PC's libraries needs: the C library's and the compiler's start-up objects, and the C, math,
# C++ and compiler support libraries. On Debian and Ubuntu all come with g++-multilib.
HOST_LINK_FILES = ("crt1.o", "crtbegin.o", "libc.so.6", "libm.so.6", "libstdc++.so.6", "libgcc_s.so.1")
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


class Host:
    """Names the host's 32-bit runtime (shared libraries) and the compiler's support files (static libraries, start-up
    objects) define."""

    SHARED = ("libc.so.6", "libm.so.6", "libstdc++.so.6", "libgcc_s.so.1")
    STATIC = ("libgcc.a", "libgcc_eh.a", "libc_nonshared.a", "crt1.o", "crti.o",
              "crtn.o", "crtbegin.o", "crtend.o")

    def __init__(self):
        self.runtime = {}       # symbol -> library file name
        self.helper = {}        # symbol -> support file name
        self.code = set()       # the symbols of either that are code (functions)
        self.runtime_names = set()   # C names used by undefined.Grouping to recognise declarations with C++ linkage
        for name in self.SHARED:
            path = host_file(name)
            if not path:
                continue
            p = subprocess.run(["nm", "-D", "--defined-only", path], capture_output=True,
                               text=True, env=environment())
            for line in p.stdout.splitlines():
                parts = line.split()
                if len(parts) >= 3:
                    sym = parts[2].split("@")[0]
                    self.runtime.setdefault(sym, name)
                    if parts[1] in HOST_CODE_TYPES:
                        self.code.add(sym)
        for name in self.STATIC:
            path = host_file(name)
            if not path:
                continue
            p = subprocess.run(["nm", "--defined-only", path], capture_output=True,
                               text=True, env=environment())
            for line in p.stdout.splitlines():
                parts = line.split()
                if len(parts) >= 3 and parts[1] in HOST_DEFINITION_TYPES:
                    self.helper.setdefault(parts[2], name)
                    if parts[1] in HOST_CODE_TYPES:
                        self.code.add(parts[2])
        self.runtime_names = set(s for s in self.runtime if not s.startswith("_Z"))
