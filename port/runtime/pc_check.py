#!/usr/bin/env python3
"""port/runtime/pc_check.py: makes the program a player starts first on a
Windows PC.

    python3 port/runtime/pc_check.py FOLDER

builds port/runtime/windows/pc_check.c with its parts (pc_check_*.c) as check-pc.exe and puts it into
FOLDER with by-hand.txt, the list of what only a person can see (the items
under "What a person looks at" in port/docs/windows_by_hand.md), make-report.cmd, which
starts it to make the one file to send to a helper (windows/report.c), and
version.txt. FOLDER is best a player's folder (port/link/player_folder.py, which
has this one's files in it already): the check then looks at the game's program
beside it too. The player starts check-pc.exe with a double
click, or drags the folder that holds the game's maps folder onto it, and
sends pc-check.txt, which it writes beside itself if possible. Otherwise
it tries the temporary folder.

pc_check_test.py is its test. The build needs clang, the LLVM tools and
32-bit Windows DLLs (Wine's by default). Running the test also needs Wine
and a ready Wine prefix. Output: build/port/pc-check/.
"""

import argparse
import concurrent.futures
import os
import pathlib
import re
import shutil
import sys

sys.dont_write_bytecode = True
ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "port/runtime"), str(ROOT / "port"), str(ROOT / "port/link")]
import build_version
import version_resource
from linker.common import load_file

OUT = ROOT / "build" / "port" / "pc-check"
PROGRAM, REPORT, LIST = "check-pc.exe", "pc-check.txt", "by-hand.txt"
PURPOSE = "Checks whether this PC has what the native port of Halo 2 needs"
# the program, what all its parts need, and the parts
SOURCES = ["port/runtime/windows/pc_check%s.c" % part for part in ("", "_base", "_pc", "_game", "_devices", "_network")] + \
    ["port/runtime/windows/saves_folder.c"]
# Only the device enumeration is used here. Let the linker discard the settings window's pipe and process code.
CARDS = "port/runtime/windows/settings_cards.c"
REPORT_SOURCE = "port/runtime/windows/report.c"
# the network's host part, the port's own (its shared part needs the voice's
# files too, and pc_check_network.c has the few calls this check needs of it)
NETWORK = "port/online/online_host_windows.c"
# the search for the music's decoder, by the game's own code
MUSIC = ("port/runtime/windows/pc_check_music.c", "port/sound/music_windows.c")
MUSIC_FLAGS = ["-Iport/runtime/windows", "-fms-extensions"]
FLAGS = ["-DPORT_ONLINE_NATIVE", "-Iport/runtime/windows"]
LIBRARIES = ("msvcrt", "ucrtbase")
README, README_HEADING = "port/docs/windows_by_hand.md", "## What a person looks at"
ITEM_RE = re.compile(r"^- \*\*(\d+)\. (.+?)\.\*\* (.+)$")

LIST_TEXT = """What a person looks at on this PC
=================================

check-pc.exe looks at what a program can see by itself. These need you: each
says what to do, then what should happen. Try the ones you can, write what you
saw after "Seen:", and send this file with pc-check.txt.
"""


def load(name, path):
    """Load a build tool by its path from the repository root."""
    return load_file(ROOT / path, name)


def by_hand_items():
    """Returns the checks a person makes from windows_by_hand.md, as (number, title, text) for each item."""
    text = (ROOT / README).read_text()
    heading = "\n" + README_HEADING + "\n"
    part = text[text.index(heading) + len(heading):]
    lines = re.split(r"\n##+ ", part, maxsplit=1)[0]
    return [m.groups() for m in map(ITEM_RE.match, lines.splitlines()) if m]


def by_hand_text():
    out = [LIST_TEXT]
    for number, title, text in by_hand_items():
        line, rows = "%3s. %s." % (number, title), []
        for word in text.replace("`", "").split():
            if len(line) + 1 + len(word) > 78:
                rows.append(line)
                line = "    "
            line += " " + word
        out.append("\n".join(rows + [line, "     Seen:", ""]))
    return "\n".join(out)


class Builder:
    """the programs for one Windows C library"""

    extra_libraries = ()

    def __init__(self, library, folder, windows_dlls=None, jobs=8, build_name=None):
        self.runtime_tests = load("port_runtime_test", "port/runtime/test.py")
        self.probe = self.runtime_tests.load_probe()
        self.library, self.out, self.log, self.jobs, self.build_name = library, folder, [], jobs, build_name
        self.tools = self.probe.windows_tools()
        self.dll_dir = self.probe.windows_dll_dir(self.probe.settings(windows_dlls=windows_dlls))
        if not self.tools or not self.dll_dir:
            raise RuntimeError("needs lld-link, llvm-readobj, llvm-dlltool, llvm-nm and a folder of 32-bit Windows DLLs "
                               "(--windows-dlls)")
        folder.mkdir(parents=True, exist_ok=True)

    def quiet(self, command, warnings=True):
        p = self.runtime_tests.run([str(c) for c in command], self.log)
        if p.returncode or (warnings and p.stderr.strip()):
            raise RuntimeError("%s\n%s" % (" ".join(map(str, command)), (p.stdout + p.stderr).strip()[-4000:]))
        return p

    def compile(self, source, extra=(), name=None):
        obj = self.out / ((name or pathlib.Path(source).stem) + ".obj")
        self.quiet(self.runtime_tests.WINDOWS_CC + list(extra) + ["-c", source, "-o", obj])
        return obj

    def import_libraries(self, objects):
        """Build and return import libraries for the C library, system DLLs and extra_libraries.
        Raise RuntimeError if any import library cannot be built.
        On 32-bit Windows a stdcall symbol ends in @ and the number of bytes
        the called function removes from the stack for its arguments."""
        bytes_of = self.runtime_tests.call_sizes(objects, False, "__imp__", require_letter=False)
        libraries = []
        for name in (self.library, *self.runtime_tests.WINDOWS_SYSTEM, *self.extra_libraries):
            sizes = {} if name == self.library else bytes_of
            lib, _ = self.runtime_tests.import_library(self.tools, self.dll_dir, name, sizes, self.out, self.log)
            if not lib:
                raise RuntimeError("no import library for %s.dll" % name)
            libraries.append(lib)
        return libraries

    def add_runtime_compatibility(self, objects):
        """For ucrtbase, build and append the object that supplies the host layer's _vsnprintf."""
        if self.library == "ucrtbase":
            obj = self.out / "compat_msvc_runtime.obj"
            self.quiet(self.probe.windows_runtime_command(self.probe.settings(), obj), warnings=False)
            objects.append(obj)

    def program(self):
        """check-pc.exe: the check, the whole runtime (so it tries to reserve
        the game's memory before main as in the game), the network's host part
        and the start-up"""
        own = SOURCES + [REPORT_SOURCE, NETWORK]
        files = [(n, FLAGS) for n in own] + [(n, MUSIC_FLAGS) for n in MUSIC]
        files.append((CARDS, ["-ffunction-sections", "-fdata-sections"]))
        start = (self.runtime_tests.WINDOWS_START, self.runtime_tests.WINDOWS_START_LIBRARY[self.library])
        files += [("port/runtime/" + n, ()) for n in (*self.runtime_tests.WINDOWS_RUNTIME, start[1])]
        files.append(("port/runtime/" + start[0], version_resource.start_words(self.out, self.build_name, PROGRAM, PURPOSE)))
        with concurrent.futures.ThreadPoolExecutor(self.jobs) as pool:
            objects = list(pool.map(lambda f: self.compile(*f), files))
        self.add_runtime_compatibility(objects)
        self.host_layer = [self.out / name.replace(".c", ".obj") for name in self.runtime_tests.WINDOWS_HOST_LAYER]
        self.libraries = self.import_libraries(objects)
        self.objects = objects
        beside = [pathlib.Path(source).stem for source in (*own, *MUSIC, CARDS)]
        self.runtime_objects = [obj for obj in objects if obj.stem not in beside]
        return self.link(PROGRAM, objects)

    def link(self, name, objects):
        image = self.out / name
        self.quiet([self.tools["lld"]] + self.probe.WINDOWS_LINK_FLAGS + ["/ENTRY:" + self.probe.WINDOWS_ENTRY,
                   "/OUT:" + str(image)] + objects + self.libraries)
        return image

    def stand_in(self, name, exports, objects):
        libraries = self.import_libraries(objects)
        self.quiet([self.tools["lld"], "/NOLOGO", "/MACHINE:X86", "/DLL", "/NOENTRY", "/NODEFAULTLIB", "/SAFESEH:NO",
                    "/OUT:" + str(self.out / name)] + ["/EXPORT:%s=%s" % pair for pair in sorted(exports.items())] +
                   objects + libraries)
        return self.out / name


# a double click that makes the file to send (windows/report.c). Its window
# stays open; the start with the folder's own name in quotes holds for every
# folder a batch file can name
MAKE_REPORT, REPORT_WHOLE = "make-report.cmd", "report.txt"
MAKE_REPORT_TEXT = """@echo off
rem Makes report.txt, the one file to send when you ask for help.
if not exist "%~dp0check-pc.exe" goto alone
"%~dp0check-pc.exe" --report
rem (with --report the program ends with 0 if it writes the file, 2 if it cannot)
if not "%errorlevel%"=="0" goto none
echo.
pause
exit /b 0
:alone
echo check-pc.exe is not beside this file. Unpack the whole ZIP file into a
echo folder first, and start make-report.cmd there.
pause
exit /b 1
:none
echo The file was not made. Copy the game's folder to a place of your own, such as
echo Documents, and start make-report.cmd there again.
pause
exit /b 1
"""


def put_report_files(folder):
    """make-report.cmd and version.txt"""
    (folder / MAKE_REPORT).write_bytes(MAKE_REPORT_TEXT.replace("\n", "\r\n").encode("ascii"))
    build_version.write(folder, "\r\n")


def make_folder(folder, windows_dlls=None, jobs=8, build_name=None):
    """check-pc.exe, by-hand.txt, make-report.cmd and version.txt into the
    player's folder"""
    if folder.exists() and not folder.is_dir():
        print("pc_check.py: %s is not a folder" % folder, file=sys.stderr)
        return 2
    image = Builder("msvcrt", OUT / "msvcrt", windows_dlls, jobs, build_name).program()
    folder.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(image, folder / PROGRAM)
    (folder / LIST).write_bytes(by_hand_text().replace("\n", "\r\n").encode("ascii"))
    put_report_files(folder)
    print("pc_check.py: %s has %s (%d KB) and %s (%d items)" % (folder, PROGRAM, image.stat().st_size // 1024, LIST,
                                                               len(by_hand_items())))
    print("  on the PC start %s first, with a double click, or drag the folder that holds the game's maps folder onto it; "
          "%s, which it leaves beside itself, is the file to send" % (PROGRAM, REPORT))
    print("  %s makes %s, the file to send when something went wrong: the logs, the settings, the build and the check, "
          "without a name of the player's" % (MAKE_REPORT, REPORT_WHOLE))
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("folder", help="the folder check-pc.exe and by-hand.txt are put into")
    ap.add_argument("--windows-dlls", help="the folder of 32-bit Windows DLLs whose export lists make the import "
                                           "libraries (default: Wine's)")
    ap.add_argument("--jobs", type=int, default=8, help="compiles at once (default: 8)")
    ap.add_argument("--build-name", help="this build's name, for the program's details in Windows")
    args = ap.parse_args()
    try:
        return make_folder(pathlib.Path(os.path.abspath(args.folder)), args.windows_dlls, args.jobs, args.build_name)
    except RuntimeError as e:
        print("pc_check.py: %s" % e, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
