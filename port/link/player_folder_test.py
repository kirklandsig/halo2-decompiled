#!/usr/bin/env python3
"""port/link/player_folder_test.py checks the folders that player_folder.py makes for players.

Start at main. PARTS names the parts, each a file in folder_tests with the function that main calls.

    python3 port/link/player_folder_test.py [PART ...] [--no-wine]
    python3 port/link/player_folder_test.py game --program FILE --data COPY [--xbe FILE] [--only NAME,NAME]

By default, all parts except game run with stand-ins and made-up game files.
The parts linux, windows and other use first_start_tests/stand_in_game.c in place of the game.
In that folder, common.build and windows.build_windows link it with the port's code
for finding and checking the player's copy, including first_start.c, disc_image.c and data_folder.c.
Only game needs a program built by port/link.py and the player's own files. No test opens a window.
Commands that run different parts can run at the same time.

folders  Check the files, dates, permissions, line endings, license and commit in the folders and archives.
         Two builds must give identical bytes. Check that linux_files and stamped refuse invalid programs.
         Check that the command reports names and paths from the build machine. Try each name in the test
         files in UTF-8 and UTF-16LE.
         Check Linux library requirements and package advice on Debian, Ubuntu, Fedora and Arch.
         Check the build name and settings in the start files and Windows program.
linux    Start play.sh with simulated desktop dialogs and in a terminal. Try disc images, folders, remembered
         paths, maps and drives beside the program, cancellation and a program that cannot start.
windows  Under Wine, start the program directly and through play.cmd. Try dropped paths with special characters,
         an upgrade with existing saves, settings, missing game files and interruptions during the copy check.
update   Under Wine, start update.cmd with stand-ins for curl, tar and certutil and a made-up list of builds. Try each
         answer, faulty downloads, a running game and a stop before each file that it moves.
shells   Run play.sh in each available shell in SHELLS with a script in the game's place. Check settings,
         an environment with only HOME, a read-only folder, logging with and without a reader, two games
         at once, Ctrl+C and the exit status.
pc       Use bubblewrap (bwrap) to hide selected 32-bit libraries. Check the messages and package advice
         from check-pc.sh for each system in SYSTEMS.
other    Run check-pc.sh and launch the menu entry made by play.sh on the installed GNOME and KDE Flatpak
         platforms with their 32-bit libraries. GNOME uses gio and KDE uses its own menu entry parser.
game     Run FILE from a read-only folder with the libraries listed in LACKING missing in turn. Also try
         the desktop menu entries on the available Flatpak platforms. Check the message against LACKS or,
         if the window library needs the missing sound library, NO_SOUND_NO_WINDOW. Outside Flatpak check
         the exit status or continued play. Check for crashes. A game that keeps playing
         gets 45 seconds by default. Use --seconds to change that and --only to select cases.
"""
import argparse
import importlib
import re
import shutil
import signal
import sys
import time
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "port"))
from first_start_tests import common as first  # noqa: E402
from folder_tests.game import GAME_SECONDS, LACKS, OTHERS, check_game  # noqa: E402

OUT = ROOT / "build" / "port" / "player-folder-test"      # (a folder in it for each part)
PARTS = ("folders", "linux", "windows", "update", "shells", "pc", "other")        # each a file in folder_tests, as game is


def main():
    part_names = ", ".join(PARTS)
    game_cases = list(LACKS) + list(OTHERS)
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("parts", nargs="*", metavar="PART", help=part_names + " or game (default: all but game)")
    ap.add_argument("--no-wine", action="store_true", help="leave the parts windows and update out, unless they are named")
    ap.add_argument("--keep", action="store_true", help="leave the made-up files there")
    ap.add_argument("--program", metavar="FILE", help="for game: the game's program, as port/link.py made it")
    ap.add_argument("--data", metavar="COPY", help="for game: the folder that holds the game's maps folder")
    ap.add_argument("--xbe", metavar="FILE", help="for game: your copy of the executable, which is only read")
    ap.add_argument("--only", metavar="NAME,NAME", help="for game: these of " + "; ".join(game_cases))
    ap.add_argument("--seconds", type=int, default=GAME_SECONDS, help="for game: how long one that plays on is left to (default %(default)s)")
    args = ap.parse_args()
    parts = args.parts or [part for part in PARTS if part not in ("windows", "update") or not args.no_wine]
    # Look for each known name in --only. Some names contain a comma, so the text cannot be split at commas.
    # The comparison of lengths below finds text that is none of these names.
    only = [name for name in game_cases if args.only and re.search("(^|,)%s(,|$)" % re.escape(name), args.only)]
    if set(parts) - set(PARTS) - {"game"} or args.only and len(",".join(only)) != len(args.only) or \
            "game" in parts and not (args.program and args.data):
        ap.error("the parts are %s and game; game goes with --program and --data, and --only with its names" % part_names)
    # A background start can inherit an ignored SIGINT, so Ctrl+C would not end the game.
    signal.signal(signal.SIGINT, signal.default_int_handler)
    first.test_settings.own(OUT.parent / "player-folder-root", rootless=("halo2-port.exe", "halo2-port", "play.cmd"))
    wrong = 0
    for part in parts:
        first.OUT = OUT / part
        if part != "game":
            shutil.rmtree(first.OUT, ignore_errors=True)
        (first.OUT / "cases").mkdir(parents=True, exist_ok=True)
        check, began = first.Checks(), time.time()
        if part == "game":
            more = check_game(check, args.program, args.data, args.xbe, only, args.seconds)
        else:
            more = getattr(importlib.import_module("folder_tests." + part), "check_" + part)(check)
        if part != "game" and not args.keep and not check.wrong:
            shutil.rmtree(first.OUT, ignore_errors=True)
        wrong += len(check.wrong)
        print("%s player folder, %s: %d checks, %d failed%s (%.0f s)" % (
            "FAIL" if check.wrong else "ok  ", part, check.count, len(check.wrong), "; " + more if more else "", time.time() - began), flush=True)
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
