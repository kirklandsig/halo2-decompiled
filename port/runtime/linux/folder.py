#!/usr/bin/env python3
"""port/runtime/linux/folder.py: puts the game for a Linux PC in a folder.

    python3 port/runtime/linux/folder.py FOLDER PROGRAM

PROGRAM is the game's program as port/link.py made it
(build/port/TAG/image-run.elf). FOLDER gets it as halo2-port, with its start
file play.sh, check-pc.sh, which says what a PC lacks, and a text to read
first. Nothing of the game's own files goes in: the player names the folder
of their own copy.
Hand the folder on as a .tar.gz, which keeps the marks of programs.
"""

import pathlib
import re
import shutil
import sys

HERE = pathlib.Path(__file__).resolve().parent
PROGRAM, SCRIPTS, TEXT = "halo2-port", ("play.sh", "check-pc.sh"), "READ ME FIRST.txt"
WORDS = """\
Halo 2 (native port) for Linux

You need your own copy of the game: a folder that has a folder named maps
in it. None of the game's own files are in this folder.

To play

1. Keep this whole folder together, in your home folder. A USB stick or a
   disk shared with Windows may refuse to run programs.
2. Double-click halo2-port. If nothing happens, right-click play.sh and
   choose "Run as a Program" (other desktops say "Run" or "Execute").
3. The first time, a window asks for your copy of the game: choose the
   folder that has the maps folder in it. It is remembered.

If it does not start

Right-click check-pc.sh and choose "Run as a Program". It says in plain
words what your PC is missing, and leaves the same words in pc-check.txt in
this folder, which you can send to whoever helps you.

When it ends with a command to install something:

1. Open the program named Terminal (on some desktops Konsole or Console).
2. Copy one line of the command at a time from the window or pc-check.txt.
   In a terminal, paste is Ctrl+Shift+V, not Ctrl+V. Press Enter.
3. It asks for the password you log in with. Nothing shows while you type
   it, not even dots: type it and press Enter.
4. When it asks whether to go on, answer y and press Enter.
5. Start the game again.

To put the game in the desktop's menu

Open a terminal in this folder (right-click an empty place in it, "Open in
Terminal"), type    sh play.sh --menu    and press Enter. If you move this
folder later, start the game once from its new place, and the menu's entry
starts it there too.

Where things are

Your profile, your saved games and log.txt (what the game said the last
time) are in a hidden folder of your home folder: .local/share/halo2-port.
In the file manager press Ctrl+H to see hidden folders. To play from
another copy of the game, delete data-folder.txt there, and you are asked
again. Deleting this folder removes the game; the saved games stay there.
"""


def library_asked(image):
    """the newest version of the C library a program's bytes ask for, 2.N,
    as N (check-pc.sh reads it the same way)"""
    return max((int(version) for version in re.findall(rb"GLIBC_2\.(\d+)", image)), default=0)


def main():
    if len(sys.argv) != 3 or sys.argv[1].startswith("-"):
        print(__doc__.split("\n\n")[1], file=sys.stderr)
        return 2
    folder, program = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    try:
        image = program.read_bytes()
    except OSError as e:
        print("folder.py: %s: %s" % (program, e.strerror), file=sys.stderr)
        return 1
    if image[:5] != b"\x7fELF\x01" or image[18:20] != b"\x03\x00":
        print("folder.py: %s is no 32-bit x86 program for Linux" % program, file=sys.stderr)
        return 1
    try:
        folder.mkdir(parents=True, exist_ok=True)
        for source, name in [(program, PROGRAM)] + [(HERE / script, script) for script in SCRIPTS]:
            shutil.copyfile(str(source), str(folder / name))
            (folder / name).chmod(0o755)
        (folder / TEXT).write_text(WORDS, encoding="ascii")
    except OSError as e:
        print("folder.py: %s could not be written: %s" % (folder, e), file=sys.stderr)
        return 1
    print("%s is ready: %s" % (folder, ", ".join((PROGRAM,) + SCRIPTS + (TEXT,))))
    print("it starts on a system whose C library is version 2.%d or newer" % library_asked(image))
    return 0


if __name__ == "__main__":
    sys.exit(main())
