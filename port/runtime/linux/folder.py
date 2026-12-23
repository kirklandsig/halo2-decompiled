#!/usr/bin/env python3
"""port/runtime/linux/folder.py: puts the game for a Linux PC in a folder.

    python3 port/runtime/linux/folder.py FOLDER PROGRAM

PROGRAM is the game's program as port/link.py made it
(build/port/TAG/image-run.elf). FOLDER gets it as halo2-port, with its start
file play.sh and check-pc.sh, which says what a PC lacks. Nothing of the
game's own files goes in: the player names the folder of their own copy.
Hand the folder on as a .tar.gz, which keeps the marks of programs.
"""

import pathlib
import shutil
import sys

HERE = pathlib.Path(__file__).resolve().parent
PROGRAM, SCRIPTS = "halo2-port", ("play.sh", "check-pc.sh")


def main():
    if len(sys.argv) != 3 or sys.argv[1].startswith("-"):
        print(__doc__.split("\n\n")[1], file=sys.stderr)
        return 2
    folder, program = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    try:
        head = program.read_bytes()[:20]
    except OSError as e:
        print("folder.py: %s: %s" % (program, e.strerror), file=sys.stderr)
        return 1
    if head[:5] != b"\x7fELF\x01" or head[18:20] != b"\x03\x00":
        print("folder.py: %s is no 32-bit x86 program for Linux" % program, file=sys.stderr)
        return 1
    try:
        folder.mkdir(parents=True, exist_ok=True)
        for source, name in [(program, PROGRAM)] + [(HERE / script, script) for script in SCRIPTS]:
            shutil.copyfile(str(source), str(folder / name))
            (folder / name).chmod(0o755)
    except OSError as e:
        print("folder.py: %s could not be written: %s" % (folder, e), file=sys.stderr)
        return 1
    print("%s is ready: %s" % (folder, ", ".join((PROGRAM,) + SCRIPTS)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
