#!/usr/bin/env python3
"""port/runtime/settings_window.py: makes halo2-settings.exe, the window for a
player's settings.txt on Windows.

    python3 port/runtime/settings_window.py FOLDER

builds port/runtime/windows/settings_window.c with the pages (settings_pages.c),
the list of graphics cards (settings_cards.c) and the changes to the file
(settings_change.c), and puts the program into FOLDER. The keys that a player
presses (settings_keys.c) get their names from the game's window_map.c. It
takes from the port's runtime what it calls alone: how the file is read,
checked and found is the game's own code (settings.c, paths.c, and
saves_folder.c for a folder "drives" beside the program), and none of the game's
memory is reserved.

settings_window_test.py is its test. The build needs what pc_check.py needs.
Output: build/port/settings-window/.
"""

import argparse
import concurrent.futures
import os
import pathlib
import shutil
import sys

sys.dont_write_bytecode = True
sys.path[:0] = [str(pathlib.Path(__file__).resolve().parent), str(pathlib.Path(__file__).resolve().parents[1] / "link")]
import app_icon
import pc_check

ROOT = pc_check.ROOT
OUT = ROOT / "build" / "port" / "settings-window"
PROGRAM = "halo2-settings.exe"
SOURCES = ["port/runtime/windows/settings_%s.c" % part for part in ("window", "pages", "cards", "change")] + \
    ["port/runtime/windows/saves_folder.c"]
# the player's keys, and the game's names for them, whose files include the C library's headers by name
KEY_SOURCES, KEY_FLAGS = ["port/runtime/windows/settings_keys.c", "port/window/window_map.c"], ["-Iport/runtime/windows"]
# the libraries of Windows's own windows, controls and questions, beside those of every program of the port's
LIBRARIES = ("user32", "gdi32", "comctl32", "comdlg32", "shell32", "ole32")


class Builder(pc_check.Builder):
    def import_libraries(self, objects):
        """Those of every program, and LIBRARIES"""
        bytes_of = self.runtime_tests.call_sizes(objects, False, "__imp__", require_letter=False)
        libraries = super().import_libraries(objects)
        for name in LIBRARIES:
            library, _ = self.runtime_tests.import_library(self.tools, self.dll_dir, name, bytes_of, self.out, self.log)
            if not library:
                raise RuntimeError("no import library for %s.dll" % name)
            libraries.append(library)
        return libraries

    def program(self):
        """halo2-settings.exe. The runtime goes in as an archive, of which the linker takes the files that something calls"""
        start, library_start = self.runtime_tests.WINDOWS_START, self.runtime_tests.WINDOWS_START_LIBRARY[self.library]
        runtime = ["port/runtime/" + name for name in self.runtime_tests.WINDOWS_RUNTIME]
        with concurrent.futures.ThreadPoolExecutor(self.jobs) as pool:
            own = list(pool.map(self.compile, SOURCES)) + [self.compile(source, KEY_FLAGS) for source in KEY_SOURCES]
            others = list(pool.map(self.compile, runtime))
        if self.library == "ucrtbase":
            # a call of the host layer's print that this DLL lacks (pc_check.py)
            print_object = self.out / "compat_msvc_runtime.obj"
            self.quiet(self.probe.windows_runtime_command(self.probe.settings(), print_object), warnings=False)
            others.append(print_object)
        # what every program begins with; here with a cog in the port's icon
        self.start = [self.compile("port/runtime/" + start, ["-DPORT_START_CONTROLS", *app_icon.start_words(self.out, app_icon.cog)]),
                      self.compile("port/runtime/" + library_start)]
        self.archive = self.out / "runtime.lib"
        self.archive.unlink(missing_ok=True)
        self.quiet([self.tools["lld"], "/LIB", "/NOLOGO", "/OUT:" + str(self.archive)] + others)
        self.archived = others
        return self.whole(PROGRAM, own, "WINDOWS")

    def whole(self, name, objects, subsystem="CONSOLE"):
        """a program of these objects, the start and what they call of the runtime"""
        objects = objects + self.start
        self.libraries = [self.archive] + self.import_libraries(objects + self.archived)
        return self.link(name, objects, subsystem)

    def link(self, name, objects, subsystem):
        image = self.out / name
        flags = [flag for flag in self.probe.WINDOWS_LINK_FLAGS if not flag.startswith("/SUBSYSTEM:")]
        self.quiet([self.tools["lld"]] + flags + ["/SUBSYSTEM:" + subsystem, "/OPT:REF", "/ENTRY:" + self.probe.WINDOWS_ENTRY,
                                                  "/OUT:" + str(image)] + objects + self.libraries)
        return image


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("folder", help="the folder %s is put into" % PROGRAM)
    ap.add_argument("--windows-dlls", help="the folder of 32-bit Windows DLLs whose export lists make the import "
                                           "libraries (default: Wine's)")
    ap.add_argument("--jobs", type=int, default=8, help="compiles at once (default: 8)")
    args = ap.parse_args()
    folder = pathlib.Path(os.path.abspath(args.folder))
    if folder.exists() and not folder.is_dir():
        print("settings_window.py: %s is not a folder" % folder, file=sys.stderr)
        return 2
    try:
        image = Builder("msvcrt", OUT / "msvcrt", args.windows_dlls, args.jobs).program()
    except RuntimeError as e:
        print("settings_window.py: %s" % e, file=sys.stderr)
        return 1
    folder.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(image, folder / PROGRAM)
    print("settings_window.py: %s has %s (%d KB)" % (folder, PROGRAM, image.stat().st_size // 1024))
    return 0


if __name__ == "__main__":
    sys.exit(main())
