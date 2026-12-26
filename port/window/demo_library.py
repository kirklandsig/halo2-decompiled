"""port/window/demo_library.py: the window library in the form that the game needs. The game is a 32-bit x86 program, and
many 64-bit desktops have the library in the 64-bit form alone. demo.py looks for it as the system's loader would,
before anything is built (README.md, "Whether the window opened")."""

import os
import shutil
import subprocess

# what window_library.c loads, and the setting that gives it another file or name
WINDOW_LIBRARY_NAME = "libSDL2-2.0.so.0"
WINDOW_LIBRARY_SETTING = "HALO2_PORT_WINDOW_LIBRARY"
# where 32-bit libraries usually are. A 64-bit file may lie there too, so each file's header is read for its kind
LIBRARY_DIRS = ("/lib/i386-linux-gnu", "/usr/lib/i386-linux-gnu", "/lib32", "/usr/lib32", "/lib", "/usr/lib",
                "/usr/local/lib", "/usr/lib/i686-linux-gnu")
LDCONFIG_PLACES = ("/sbin/ldconfig", "/usr/sbin/ldconfig")
ELF_32_X86, ELF_64_X86, ELF_OTHER = "32-bit x86", "64-bit x86", "another machine's"
# what a player does without the library's 32-bit form
WINDOW_LIBRARY_ADVICE = [
    "The port is a 32-bit x86 program, so it loads the 32-bit form of the window library (version 2 of the open-source "
    "SDL library). Install your system's 32-bit package of it:",
    "  on Debian and Ubuntu: sudo dpkg --add-architecture i386; sudo apt update; sudo apt install libsdl2-2.0-0:i386",
    "  on Fedora: sudo dnf install %s (a library's file name alone names its 32-bit package there)" %
    WINDOW_LIBRARY_NAME,
    "  elsewhere: the 32-bit (i386 or i686) package of the SDL 2 library;",
    "or name a 32-bit copy of the library's file with %s=/path/to/%s." % (WINDOW_LIBRARY_SETTING, WINDOW_LIBRARY_NAME),
]
# the window library's video drivers that show nothing anywhere
SILENT_DRIVERS = ("dummy", "offscreen")


def elf_kind(path):
    """a library file's kind by its ELF header: ELF_32_X86, ELF_64_X86,
    ELF_OTHER (another machine's or class), or None when it is not there,
    cannot be read or is not an ELF file"""
    try:
        with open(path, "rb") as f:
            head = f.read(20)
    except OSError:
        return None
    if len(head) < 20 or head[:4] != b"\x7fELF" or head[5] not in (1, 2):
        return None
    machine = int.from_bytes(head[18:20], "little" if head[5] == 1 else "big")
    if head[4] == 1 and machine == 3:
        return ELF_32_X86
    if head[4] == 2 and machine == 62:
        return ELF_64_X86
    return ELF_OTHER


def loader_cache(name):
    """the files the system loader's cache lists for a library's name
    (ldconfig -p: a line "NAME (flags) => PATH" for each), in its order;
    [] where there is no ldconfig or it gives nothing"""
    tool = shutil.which("ldconfig") or next((p for p in LDCONFIG_PLACES if os.access(p, os.X_OK)), None)
    if not tool:
        return []
    try:
        p = subprocess.run([tool, "-p"], capture_output=True, text=True, errors="replace", timeout=30,
                           stdin=subprocess.DEVNULL)
    except (OSError, subprocess.SubprocessError):
        return []
    paths = []
    for line in p.stdout.splitlines():
        line = line.strip()
        if line.startswith(name + " (") and " => " in line:
            paths.append(line.split(" => ", 1)[1].strip())
    return paths


def window_library(environment, cache=None, dirs=LIBRARY_DIRS):
    """where the run's window library would be loaded from: (its file,
    None) for the first file of the 32-bit x86 kind, or (None, why) when
    there is none. HALO2_PORT_WINDOW_LIBRARY names another file (a path) or
    name (searched as the default name is); "system" (Windows's own calls)
    has nothing on Linux. A name is searched in the folders of
    LD_LIBRARY_PATH, then the loader's cache (cache: its files for the
    name; None reads ldconfig's), then dirs"""
    setting = environment.get(WINDOW_LIBRARY_SETTING, "")
    if setting == "system":
        return None, "%s=system asks for Windows's own window calls, which the Linux image does not have" % \
            WINDOW_LIBRARY_SETTING
    name = setting or WINDOW_LIBRARY_NAME
    if "/" in name:
        kind = elf_kind(name)
        if kind == ELF_32_X86:
            return name, None
        return None, "the file %s names, %s, %s" % (
            WINDOW_LIBRARY_SETTING, name, "is not there or is not a library" if kind is None else
            "is a %s library, which the port, a 32-bit x86 program, cannot load" % kind)
    candidates = [os.path.join(d, name) for d in environment.get("LD_LIBRARY_PATH", "").split(":") if d]
    candidates += loader_cache(name) if cache is None else list(cache)
    candidates += [os.path.join(d, name) for d in dirs]
    others = []
    for path in candidates:
        kind = elf_kind(path)
        if kind == ELF_32_X86:
            return path, None
        real = os.path.realpath(path)
        if kind and real not in [os.path.realpath(p) for p, _ in others]:
            others.append((path, kind))
    if others:
        return None, "the window library %s is on this host only in another form (%s), which the port, a 32-bit " \
            "x86 program, cannot load" % (name, "; ".join("%s: %s" % (kind, path) for path, kind in others))
    return None, "the window library %s is not on this host" % name


def library_said(library, why):
    if library:
        return "%s (%s), loaded by the game at its first frame" % (library, ELF_32_X86)
    if why:
        return "none found (%s): a run stops here, before the build" % why
    return "the Windows program's own: the library's DLL where its system finds one, else the system's own window calls"
