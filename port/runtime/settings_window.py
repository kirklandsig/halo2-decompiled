#!/usr/bin/env python3
"""port/runtime/settings_window.py: makes halo2-settings.exe, the window for a
player's settings.txt on Windows.

    python3 port/runtime/settings_window.py FOLDER

builds port/runtime/windows/settings_window.c with the pages (settings_pages.c),
the list of graphics cards (settings_cards.c) and the changes to the file
(settings_change.c), and puts the program into FOLDER. The keys that a player
presses (settings_keys.c) and the pages of keys (settings_key_lists.c,
settings_key_page.c) go by the game's window_map.c. The linker pulls in only
the runtime files the program needs. The game's own code finds, reads and
checks the file (paths.c and settings.c), with saves_folder.c for a "drives"
folder beside the program. No game memory is reserved.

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
PARTS = ("window", "pages", "cards", "keys", "key_lists", "key_page", "change")
SOURCES = ["port/runtime/windows/settings_%s.c" % part for part in PARTS] + \
    ["port/runtime/windows/saves_folder.c", "port/window/window_map.c"]
# The include path gives window_map.c the port's Windows versions of <stdio.h>, <stdlib.h> and <string.h>.
FLAGS = ["-Iport/runtime/windows"]
# the libraries of Windows's own windows, controls and questions, beside those of every program of the port's
LIBRARIES = ("user32", "gdi32", "comctl32", "comdlg32", "shell32", "ole32")


class Builder(pc_check.Builder):
    def import_libraries(self, objects):
        """Build and return the import libraries needed to link objects.
        Include the C and system libraries from pc_check.Builder, then every DLL in LIBRARIES.
        Raise RuntimeError if an import library cannot be built."""
        bytes_of = self.runtime_tests.call_sizes(objects, False, "__imp__", require_letter=False)
        libraries = super().import_libraries(objects)
        for name in LIBRARIES:
            library, _ = self.runtime_tests.import_library(self.tools, self.dll_dir, name, bytes_of, self.out, self.log)
            if not library:
                raise RuntimeError("no import library for %s.dll" % name)
            libraries.append(library)
        return libraries

    def program(self):
        """Compile and link halo2-settings.exe and return its path.
        Pack the runtime objects into runtime.lib so the linker takes only the files that something calls.
        Save the startup objects and runtime archive on self for later link_with_runtime calls."""
        start, library_start = self.runtime_tests.WINDOWS_START, self.runtime_tests.WINDOWS_START_LIBRARY[self.library]
        runtime = ["port/runtime/" + name for name in self.runtime_tests.WINDOWS_RUNTIME]
        with concurrent.futures.ThreadPoolExecutor(self.jobs) as pool:
            own = list(pool.map(lambda source: self.compile(source, FLAGS), SOURCES))
            others = list(pool.map(self.compile, runtime))
        if self.library == "ucrtbase":
            # The host layer needs _vsnprintf, which ucrtbase lacks. The compiler runtime supplies it.
            print_object = self.out / "compat_msvc_runtime.obj"
            self.quiet(self.probe.windows_runtime_command(self.probe.settings(), print_object), warnings=False)
            others.append(print_object)
        # Add a cog to the icon. PORT_START_CONTROLS requests modern controls and tells Windows
        # the program handles display scaling itself (windows/start_image.h).
        self.start = [self.compile("port/runtime/" + start, ["-DPORT_START_CONTROLS", *app_icon.start_words(self.out, app_icon.cog)]),
                      self.compile("port/runtime/" + library_start)]
        self.archive = self.out / "runtime.lib"
        self.archive.unlink(missing_ok=True)
        self.quiet([self.tools["lld"], "/LIB", "/NOLOGO", "/OUT:" + str(self.archive)] + others)
        self.archived = others
        return self.link_with_runtime(PROGRAM, own, "WINDOWS")

    def link_with_runtime(self, name, objects, subsystem="CONSOLE"):
        """Link the objects with startup code and the runtime calls they need. Return the path to NAME.
        Call program() first to build the startup objects and runtime archive."""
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
