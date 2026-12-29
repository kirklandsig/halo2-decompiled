"""Find a 32-bit x86 SDL 2 library for the Linux game before the build.
A 64-bit desktop may have only the 64-bit library (docs/demo.md, "Whether the window opened").
On Wayland, also check for 32-bit libEGL. If it is missing, warn about possible mouse trouble under X."""

import os
import shutil
import subprocess

# what window_library_calls.c loads, and the setting that gives it another file or name
WINDOW_LIBRARY_NAME = "libSDL2-2.0.so.0"
WINDOW_LIBRARY_SETTING = "HALO2_PORT_WINDOW_LIBRARY"
# where 32-bit libraries usually are. A 64-bit file may lie there too, so each file's header is read for its kind
LIBRARY_DIRS = ("/lib/i386-linux-gnu", "/usr/lib/i386-linux-gnu", "/lib32", "/usr/lib32", "/lib", "/usr/lib",
                "/usr/local/lib", "/usr/lib/i686-linux-gnu")
LDCONFIG_PLACES = ("/sbin/ldconfig", "/usr/sbin/ldconfig")
# ELF identification bytes and the two-byte e_machine field.
EI_CLASS, EI_DATA = 4, 5
ELFCLASS32, ELFCLASS64 = 1, 2
ELF_BYTE_ORDER = {1: "little", 2: "big"}
ELF_MACHINE_OFFSET = 18
ELF_MACHINE_END = ELF_MACHINE_OFFSET + 2
EM_386, EM_X86_64 = 3, 62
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
# what the window library draws by on a Wayland desktop
OPENGL_LIBRARY_NAME = "libEGL.so.1"
# the window library's video drivers that show nothing anywhere
SILENT_DRIVERS = ("dummy", "offscreen")


def elf_kind(path):
    """a library file's kind by its ELF header: ELF_32_X86, ELF_64_X86,
    ELF_OTHER (another machine's or class), or None when it is not there,
    cannot be read or is not an ELF file"""
    try:
        with open(path, "rb") as f:
            head = f.read(ELF_MACHINE_END)
    except OSError:
        return None
    if len(head) < ELF_MACHINE_END or head[:4] != b"\x7fELF" or head[EI_DATA] not in ELF_BYTE_ORDER:
        return None
    machine = int.from_bytes(head[ELF_MACHINE_OFFSET:], ELF_BYTE_ORDER[head[EI_DATA]])
    if head[EI_CLASS] == ELFCLASS32 and machine == EM_386:
        return ELF_32_X86
    if head[EI_CLASS] == ELFCLASS64 and machine == EM_X86_64:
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


def find_32_bit(name, environment, cache=None, dirs=LIBRARY_DIRS):
    """Return (path, []) for the first 32-bit x86 library of that name, or (None, others) with the path and the kind of
    each other file of it. Search LD_LIBRARY_PATH, the loader cache, then dirs. Pass cache as a list of paths to
    substitute for ldconfig's list."""
    candidates = [os.path.join(d, name) for d in environment.get("LD_LIBRARY_PATH", "").split(":") if d]
    candidates += loader_cache(name) if cache is None else list(cache)
    candidates += [os.path.join(d, name) for d in dirs]
    others = []
    resolved = set()
    for path in candidates:
        kind = elf_kind(path)
        if kind == ELF_32_X86:
            return path, []
        if not kind:
            continue
        real = os.path.realpath(path)
        if real not in resolved:
            resolved.add(real)
            others.append((path, kind))
    return None, others


def window_library(environment, cache=None, dirs=LIBRARY_DIRS):
    """Return (path, None) for the first 32-bit x86 library or (None, why).

    HALO2_PORT_WINDOW_LIBRARY overrides the default name. A path is checked
    directly, a name is searched for (find_32_bit). The special value
    "system" is Windows-only."""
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
    path, others = find_32_bit(name, environment, cache, dirs)
    if path:
        return path, None
    if others:
        return None, "the window library %s is on this host only in another form (%s), which the port, a 32-bit " \
            "x86 program, cannot load" % (name, "; ".join("%s: %s" % (kind, path) for path, kind in others))
    return None, "the window library %s is not on this host" % name


def opengl_note(environment, cache=None, dirs=LIBRARY_DIRS):
    """what a player on a Wayland desktop is told who has no 32-bit OpenGL; None where there is nothing to tell"""
    if not environment.get("WAYLAND_DISPLAY") or find_32_bit(OPENGL_LIBRARY_NAME, environment, cache, dirs)[0]:
        return None
    return "OpenGL is not on this host in its 32-bit form (%s). The game opens an X server's window instead of a " \
        "Wayland one, and the mouse can stop turning the view there after full screen. To install it: on Debian and " \
        "Ubuntu sudo apt install libegl1:i386, on Fedora sudo dnf install %s" % (
            OPENGL_LIBRARY_NAME, OPENGL_LIBRARY_NAME)


def library_said(library, why):
    """Describe the result of window_library. Two empty arguments select
    the Windows description."""
    if library:
        return "%s (%s), loaded by the game at its first frame" % (library, ELF_32_X86)
    if why:
        return "none found (%s): a run stops here, before the build" % why
    return "none for the Windows program: its window is made with the system's own calls"
