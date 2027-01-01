#!/usr/bin/env python3
"""Check how the program finds the player's copy of the game on its first start.

Start at main to see which checks run. They lie in first_start_tests/, a file for each kind, and its common.py has what they
share. Place runs one Linux case in its own folder. WindowsStarts collects cases and runs them together under Wine.

This script makes disc images and game folders from small files with the headers the program reads.
It uses no game data. A small program links first_start.c, ask_player.c, disc_copy.c, map_file.c and the data_*.c files with
the runtime's disc_image.c and disc_files.c. It prints what drive d: is, a folder or an image. On request it lists
each file it opens with the CRC-32 checksum of the bytes it reads.

The checks cover:

- playing from a disc image where it lies, remembering it for the next start, and telling the player then when it is gone or
  is another one;
- copying just the game files from a disc image and remembering the folder for the next start;
- putting them beside the program or with the saves, by the player's answer, the settings and the room on each disk;
- refusing incomplete, damaged or unsuitable images and telling the player what to do;
- changing random bytes in directory tables with the compiler's address checks enabled;
- resuming an interrupted copy and handling a full disk or a folder that cannot be written to;
- choosing a copy through a desktop dialog or a terminal, or starting with nobody to ask;
- reporting damaged maps that the game gives up reading;
- finding an older version's saves on Windows.

Scripts stand in for zenity and kdialog. Under Wine a test library stands in for the Windows dialogs.
Six further starts use the system dialogs on a hidden Wine desktop, with player.exe answering them.

    python3 port/link/first_start_test.py                  # all, about a minute
    python3 port/link/first_start_test.py --no-wine        # Linux alone
    python3 port/link/first_start_test.py --port FOLDER    # the files from another copy of port/

Products go under build/port/first-start-test/. Exit status is 0 when every check passes and 1 when a check fails.
Compiler and linker errors normally give status 2. Failure to compile a Windows startup file or to build
the Windows msvcrt import library gives status 1.
"""
import argparse
import concurrent.futures
import shutil
import sys
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "port"))
import test_settings  # noqa: E402  (port/test_settings.py)
from first_start_tests import asking, common, damaged, images, in_place, places, windows  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--port", default=str(ROOT / "port"), help="the copy of port/ whose files are tested")
    ap.add_argument("--no-wine", action="store_true", help="leave the Windows program out")
    ap.add_argument("--keep", action="store_true", help="leave the made-up files there")
    args = ap.parse_args()
    # Some starts have no HALO2_PORT_ROOT: their saves lie in a LOCALAPPDATA of the test's own (windows.py, places.py).
    test_settings.own(common.OUT.parent / "first-start-root", rootless=("first.exe", "halo2-port"))
    shutil.rmtree(common.OUT, ignore_errors=True)
    (common.OUT / "cases").mkdir(parents=True)
    port, check = Path(args.port).resolve(), common.Checks()
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        plain, checked = pool.map(lambda c: common.build(port, c), (False, True))
        jobs = [pool.submit(in_place.check_in_place, check, plain),
                pool.submit(images.check_images, check, plain), pool.submit(images.check_wrong, check, plain),
                pool.submit(images.check_stopped, check, plain), pool.submit(asking.check_asking, check, plain),
                pool.submit(asking.check_terminal, check, plain), pool.submit(damaged.check_font_table, check, plain),
                pool.submit(damaged.check_damaged, check, plain), pool.submit(places.check_places, check, plain)]
        reads, rounds = images.check_random(check, checked)
        starts = "left out" if args.no_wine else windows.check_windows(check, port)
        for job in jobs:
            job.result()
    if not args.keep and not check.wrong:
        shutil.rmtree(common.OUT, ignore_errors=True)
    print("%s first start: %d checks, %d failed; %d lists of files changed at random (%d still read); Windows: %s" % (
        "FAIL" if check.wrong else "ok  ", check.count, len(check.wrong), rounds, reads, starts))
    return 1 if check.wrong else 0


if __name__ == "__main__":
    sys.exit(main())
