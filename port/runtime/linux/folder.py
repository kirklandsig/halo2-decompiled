#!/usr/bin/env python3
USAGE = "    python3 port/runtime/linux/folder.py FOLDER PROGRAM"

__doc__ = f"""port/runtime/linux/folder.py: puts the game for a Linux PC in a folder.

This script packages an existing program for the tests in
port/runtime/linux/test.py. It copies the scripts from this folder and
puts the program's build name in play.sh if it has one.
port/link/player_folder.py builds the program itself for distribution.

{USAGE}

PROGRAM is the game's program as port/link.py made it
(build/port/TAG/image-run.elf). FOLDER gets it as halo2-port, with its start
file play.sh, check-pc.sh, which says what a PC lacks, make-report.sh, which
makes the one file to send to a helper, version.txt and a text to read first.
Nothing of the game's own files goes in: the player names the folder
of their own copy. A program whose build has a name gives it to play.sh, which
starts no program of another build.
If you hand the folder on, pack it as a .tar.gz, which keeps the files'
permission to run as programs.
"""

import pathlib
import re
import shutil
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import build_version
PROGRAM, SCRIPTS, TEXT = "halo2-port", ("play.sh", "check-pc.sh", "make-report.sh"), "READ ME FIRST.txt"
ELF_CLASS, ELF_MACHINE = slice(4, 5), slice(18, 20)
ELF_CLASS_32, ELF_MACHINE_386 = b"\x01", b"\x03\x00"
WORDS = """\
Halo 2 (native port) for Linux

You need your own copy of the game: the image of your disc, one file whose
name mostly ends in .iso, or a folder that has a folder named maps in it. The
films' folder, named bink, lies beside maps, as on the disc: the
game plays without it, and leaves the films out. None of the game's own files
are in this folder.

To play

1. Keep this whole folder together, in your home folder. A USB stick or a
   disk shared with Windows may refuse to run programs.
2. Double-click halo2-port. If nothing happens, right-click play.sh and
   choose "Run as a Program" (other desktops say "Run" or "Execute").
3. The first time, a window asks for your copy of the game: choose the image
   of your disc, or the file default.xbe in the folder that has the maps
   folder in it. It is remembered. The game plays straight from an image,
   which then has to stay where it is, or copies its files if you say so.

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

To ask for help

Right-click make-report.sh and choose "Run as a Program". It checks the PC
once more and makes one file, report.txt, in this folder: which build this
is, the settings you changed, what the last two games said, and the check's
answer. Your name, your folders, this PC's name, network addresses and serial
numbers are left out of it, and so is everything of the game's own files. Open
it and read it, if you like, before you send it: that is the file to send. Make
it before you play twice more, as the game keeps the words of two games only.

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
Two games at once on one PC need a place each: make an empty folder named
drives beside play.sh, and that copy of the game keeps everything in it.

settings.txt in the same hidden folder is for what your PC has to be told:
where your copy of the game is, a window or the full screen, which graphics
card, sound device, gamepad and network, the keys, the log. A line above each
setting says what it does. The first start writes the file. Open it with any text
editor, change a line as its first lines say, and start the game again. The
game's own settings are in its menus, as on the console.
"""


def library_asked(image, default=0):
    """Return N for the newest glibc 2.N in the program, or default if none is found."""
    return max((int(version) for version in re.findall(rb"GLIBC_2\.(\d+)", image)), default=default)


def build_name(image):
    """the name in a program's "port build: " line, or None"""
    found = re.search(rb"port build: ([A-Za-z0-9][A-Za-z0-9 .()-]*)\n", image)
    return found and found.group(1).decode("ascii")


def start_file(name):
    """play.sh's text, with the name of the build it starts"""
    text = (HERE / "play.sh").read_text(encoding="utf-8")
    if name and text.count("\nbuild=\n") != 1:
        raise OSError("port/runtime/linux/play.sh has no line for the build's name")
    return text.replace("\nbuild=\n", "\nbuild='%s'\n" % name) if name else text


def write_launcher(target, build):
    """Write play.sh with the build name, keeping copyfile's checks for aliases and named pipes."""
    source = HERE / "play.sh"
    if target.exists() and source.samefile(target):
        raise shutil.SameFileError("%r and %r are the same file" % (str(source), str(target)))
    for path in (source, target):
        if path.is_fifo():
            raise shutil.SpecialFileError("`%s` is a named pipe" % path)
    target.write_text(start_file(build), encoding="utf-8")


def main():
    if len(sys.argv) != 3 or sys.argv[1].startswith("-"):
        print(USAGE, file=sys.stderr)
        return 2
    folder, program = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    try:
        image = program.read_bytes()
    except OSError as e:
        print("folder.py: %s: %s" % (program, e.strerror), file=sys.stderr)
        return 1
    # Slices also reject a header cut short in either field.
    if image[:4] != b"\x7fELF" or image[ELF_CLASS] != ELF_CLASS_32 or image[ELF_MACHINE] != ELF_MACHINE_386:
        print("folder.py: %s is no 32-bit x86 program for Linux" % program, file=sys.stderr)
        return 1
    try:
        folder.mkdir(parents=True, exist_ok=True)
        build = build_name(image)
        for source, name in [(program, PROGRAM)] + [(HERE / script, script) for script in SCRIPTS]:
            target = folder / name
            if name == "play.sh":
                write_launcher(target, build)
            else:
                shutil.copyfile(str(source), str(target))
            target.chmod(0o755)
        (folder / TEXT).write_text(WORDS, encoding="ascii")
        build_version.write(folder)
    except OSError as e:
        print("folder.py: %s could not be written: %s" % (folder, e), file=sys.stderr)
        return 1
    print("%s is ready: %s%s" % (
        folder, ", ".join((PROGRAM,) + SCRIPTS + (build_version.NAME, TEXT)),
        ", of " + build if build else ""))
    print("it starts on a system whose C library is version 2.%d or newer" % library_asked(image))
    return 0


if __name__ == "__main__":
    sys.exit(main())
