#!/usr/bin/env python3
"""port/window/demo.py: one command that builds the whole game with port/link.py and runs it in the port's window, for a
person at a real display. Run it from the top of the tree, with Python 3, clang and your own copy of the game's files:

    python3 port/window/demo.py --data "/path/to/Halo 2.iso"

--data names the image of your disc, or the folder that holds the game's own maps folder (HALO2_PORT_DRIVE_D works
too). Closing the window, or
Ctrl+C in the terminal, ends the run. docs/demo.md, "One command: the game in a window", has every option, and --dry-run
prints what would run with which settings.

It opens a real window on the display it finds: never run it where that must not happen. --driver dummy (or offscreen)
is for a check that shows nothing anywhere.

What can stop a run is looked for before anything is built, and each of these ends with status 2: a folder without the
game's maps, no display, no 32-bit form of the window library, a graphics device's name that none has, kept drives that
another run uses. A run whose window could not open ends with status 4, any other with the link's own.

Of the port's settings it sets those of its options. It takes out of the environment a scripted gamepad, the frame file,
the sound's wave file and a window driver (--driver names one). In a silent run it also takes out the sound's output and
queue, and with --graphics software the drawing path. Every other one passes through.

With --windows-folder it starts no game. It builds the Windows program and makes a folder of it to copy to a Windows PC.

Start reading at build_and_run: it looks for what can stop a run, gathers the settings, prints them and starts the link.
make_windows_folder does the work of --windows-folder.

What it does by subject is in the files beside it: demo_library.py (the window library), demo_cards.py (the graphics
device), demo_sound.py, demo_drives.py (the console's drives), demo_run.py (the link's run) and demo_log.py (what the
run's log tells)."""

import argparse
import collections
import os
import pathlib
import re
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "port" / "window"), str(ROOT / "tools")]
from demo_cards import CARD_SETTING, device_taken, graphics_devices, graphics_said, print_cards  # noqa: E402
from demo_drives import (
    KEPT_DRIVES, drives_said, drives_shown, drives_summary, drives_text, games_on, hold_drives, processes_text)  # noqa: E402
from demo_library import SILENT_DRIVERS, WINDOW_LIBRARY_ADVICE, library_said, opengl_note, window_library  # noqa: E402
from demo_log import print_frames  # noqa: E402
from demo_run import (
    NO_WINDOW_STATUS, WINDOWS_RUN_OPTION, WINDOW_STATE_FILE, WINDOW_STATE_SETTING,
    no_window_advice, report_run, run_link, windows_desktop_asked, windows_run_asked)  # noqa: E402
from demo_sound import (
    QUEUE_DEFAULT_CLOCK, QUEUE_DEFAULT_MOST, SOUND_OFF, SOUND_OUTPUTS, output_default_queue, queue_limits,
    sound_asked, sound_clock, sound_said, sound_settings)  # noqa: E402

from xiso_extract import HEADER_OFFSET, MAGIC, PARTITION_OFFSETS  # noqa: E402

TAG = "window-demo"
# both the game's files and the port's own (port/link/docs/program.md). An option after
# -- comes later on the link's command line, so it counts
OPTIMIZED = ["--game-opt", "2", "--port-opt", "3"]
# the default map (window_map.c) for a person: what to press, the map's own pairs, the part of the gamepad they drive, and
# what that does in the game's own layout. demo_test.py checks the pairs against the map
CONTROLS = [
    ("W, A, S, D", ["-lefty:w", "-leftx:a", "+lefty:s", "+leftx:d"], "left stick", "move"),
    ("left shift, held", ["walk:lshift"], "left stick, half way", "walk with W, A, S, D (--walk for another part)"),
    ("mouse", ["rightx:mousex", "righty:mousey"], "right stick", "look"),
    ("I, J, K, L", ["-righty:i", "-rightx:j", "+righty:k", "+rightx:l"], "right stick", "look, without a mouse"),
    ("left mouse button", ["righttrigger:mouseleft"], "right trigger", "fire"),
    ("right mouse button", ["lefttrigger:mouseright"], "left trigger", "throw a grenade; fire the left hand's weapon"),
    ("space, enter", ["a:space", "a:enter"], "A", "jump"),
    ("Q, backspace", ["b:q", "b:backspace"], "B", "strike"),
    ("E, R", ["x:e", "x:r"], "X", "reload; held, take a weapon, get in, use"),
    ("1, mouse wheel", ["y:1", "y:wheelup", "y:wheeldown"], "Y", "the other weapon; 1 held, one for the left hand"),
    ("G", ["rightshoulder:g"], "black", "the other kind of grenade"),
    ("F", ["leftshoulder:f"], "white", "the light, in the campaign"),
    ("left control, C", ["leftstick:lctrl", "leftstick:c"], "left stick pressed", "crouch, while held"),
    ("middle mouse button, Z", ["rightstick:mousemiddle", "rightstick:z"], "right stick pressed", "zoom, and back"),
    ("arrow keys", ["dpup:up", "dpdown:down", "dpleft:left", "dpright:right"], "directions", "move in a menu"),
    ("escape", ["start:escape"], "start", "the pause screen, and the way out"),
    ("tab", ["back:tab"], "back", "the scores, while held (shared games)"),
]
CONTROLS_HEAD = ("press", "the gamepad's", "in the game")
# taken out of the run's environment, as demo.py sets them itself or a player's run must not have them: a scripted
# gamepad presses buttons, and the sound's wave file and the frame file take the place of what is heard and seen
REMOVED = ("HALO2_PORT_SOUND_WAV", "HALO2_PORT_SOUND_OUTPUT", "HALO2_PORT_SOUND_QUEUE_MS", "HALO2_PORT_GAMEPAD_SCRIPT",
           "HALO2_PORT_FRAME_FILE", "HALO2_PORT_FRAME_NUMBER", "HALO2_PORT_WINDOW",
           "HALO2_PORT_WINDOW_SCALE", "HALO2_PORT_WINDOW_DRIVER", "HALO2_PORT_WINDOW_STATE_FILE")
# the program for a Windows PC (--windows-folder): the C library it is linked with, and its name in the link's folder
WINDOWS_LIBRARY = "msvcrt"
WINDOWS_IMAGE = "image-%s.exe" % WINDOWS_LIBRARY    # as the link names it
# makes the folder that a player gets of the programs that were built
PLAYER_FOLDER = ROOT / "port" / "link" / "player_folder.py"
# the films' decoder for Windows as port/library/film_decoder_build.sh leaves it: two libraries, and the license text and
# the note that have to go wherever they go
FILM_DECODER_LIBRARIES = ("avcodec-*.dll", "avutil-*.dll")
FILM_DECODER_TEXTS = ("film-decoder-licence.txt", "film-decoder.txt")
# printed under the controls, and in the player's page (port/link/player_page.py). The times are measured
OPENING_SCENE = [
    "A level of the campaign begins with an opening scene. The space bar or Enter (A)",
    "skips it, Escape (start) does not, and only once the game has copied the next level",
    "into its cache: that takes from under a minute to three and a half minutes at the",
    "first start. Later starts have the copy already."]
# printed above that; the player's page has its own, longer
MENU_KEYS = [
    "At the title press Escape. In menus use W, A, S, D or the arrows to move, Space, Enter",
    "or a left click to choose, Escape, Backspace or B to go back. Tab or Y presses Y,",
    "X presses X, Q presses white and E presses black."]
FIRST_STEPS = MENU_KEYS + [
    "Pick letters on the screen's keyboard and press Escape to accept the name.",
    "To leave a game press Escape and take the last line of the menu that opens.",
    "The main menu has no line that ends the program. Close the window there."]
# the window's ways to draw (window_library_draw.c, HALO2_PORT_WINDOW_RENDERER)
RENDERERS = ("auto", "accelerated", "software", "surface")
# the picture's filters (window_draw.c, HALO2_PORT_WINDOW_FILTER)
FILTERS = ("nearest", "linear", "sharp")
# how long a run goes on without --seconds, as the link asks for a number: one that somebody plays, and one that shows
# nothing, which may have been forgotten
PLAYED_SECONDS, UNSEEN_SECONDS = 86400.0, 3600.0
DISPLAY_NAMES = ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET")
# the window's own keys, after the gamepad's (they never reach the game)
WINDOW_KEYS = [
    ("F11, Alt+Enter", "none", "full screen on and off (drag the window's edges to resize it)"),
]
# the player's executable: its name at the root of the data folder, and the setting that names another. The game's physics
# library needs start-up values that are in no source file and are read from this one (port/library/README.md, "Physics
# start-up"). Without them the first level stops at its first physics step
XBE_NAME = "default.xbe"
XBE_SETTING = "HALO2_PORT_XBE"
# what the game's own words on the screen are about: it knows only a gamepad
HINTS_BY_BUTTON = ["(The game's hints show the gamepad's buttons: to hold X, hold E; to hold Y, hold 1. With",
                   "a weapon in each hand, 1 pressed for a moment puts the left one down.)"]
# the letters above are a US keyboard's, and the window goes by a key's place
KEYS_BY_PLACE = ["(The keys go by their place on a US keyboard, whatever yours has printed on them: on a",
                 "French one W, A, Q and Z are the keys marked Z, Q, A and W; on a German one Z is the",
                 "key marked Y.)"]
# What runs: the seconds of the Windows program under Wine and of the Linux one, None for a program that does not run, and
# the names of those that do, in their order, for run_link
Programs = collections.namedtuple("Programs", "windows_seconds linux_seconds names")


def controls_table():
    rows = [CONTROLS_HEAD] + [(keys, element, does) for keys, _, element, does in CONTROLS] + WINDOW_KEYS
    wide = [max(len(row[column]) for row in rows) for column in (0, 1)]
    lines = ["%-*s  %-*s  %s" % (wide[0], keys, wide[1], element, does) for keys, element, does in rows]
    return lines + HINTS_BY_BUTTON + KEYS_BY_PLACE


def window_choices(args, environment):
    """the settings of demo.py's own options for the window's picture and
    controls and the drawing path: {name: value}. environment: where a
    choice not made here may stand already"""
    settings = {"HALO2_PORT_WINDOW_SCALE": args.scale,
                "HALO2_PORT_WINDOW_COUNTS": environment.get("HALO2_PORT_WINDOW_COUNTS", "100"),
                # the console showed no frame rate: none in the title, unless
                # --title-rate or the environment asks for it
                "HALO2_PORT_WINDOW_TITLE_RATE": "1" if args.title_rate else
                environment.get("HALO2_PORT_WINDOW_TITLE_RATE", "0")}
    # (said also for the software path, and silence below: the player's settings file may hold another choice)
    settings["HALO2_PORT_GRAPHICS"] = args.graphics
    if args.mouse is not None:
        settings["HALO2_PORT_WINDOW_MOUSE"] = "%g" % args.mouse
    if args.walk is not None:
        settings["HALO2_PORT_WINDOW_WALK"] = "%g" % args.walk
    if args.fullscreen:
        settings["HALO2_PORT_WINDOW_FULLSCREEN"] = "1"
    if args.renderer:
        settings["HALO2_PORT_WINDOW_RENDERER"] = args.renderer
    if args.filter:
        settings["HALO2_PORT_WINDOW_FILTER"] = args.filter
    if args.vsync:
        settings["HALO2_PORT_WINDOW_VSYNC"] = "1"
    return settings


def build_options(args):
    """the link's options for how the program is built: optimized
    (OPTIMIZED), or none with --unoptimized"""
    return [] if args.unoptimized else list(OPTIMIZED)


def players_options(args):
    """the link's options for a player's start (port/link.py): a
    compile for each processor, no list of the loops after the run (10 to
    20 s at a first start), and short lines with the report's place in
    place of the report. An option given after -- counts instead, and
    whoever gives one is shown the whole report"""
    given = [word.split("=", 1)[0] for word in args.link]
    return ["--jobs", "0"] + ([] if "--loops" in given else ["--no-loops"]) + ([] if given else ["--short"])


def build_said(args):
    """Say in words how the program is built (build_options), for the lines printed at the start.
    A --game-opt or --port-opt given after -- is named, since it is the one that counts."""
    given = [word for word in args.link if word.split("=", 1)[0] in OPTIMIZED[::2]]
    return ("unoptimized (--unoptimized)" if args.unoptimized else
            "optimized, the game's files and the port's own (--unoptimized for the other)") + \
        ("; %s given after -- counts" % ", ".join(given) if given else "")


def is_disc_image(path):
    """whether the file is the image of a console's disc, whole or the game's
    part alone: MAGIC is where the header of the game's part begins (DESCRIPTOR
    in port/runtime/disc_image.c). The program itself looks at what is on it
    (port/link/first_start.c)"""
    with open(path, "rb") as image:
        for start in PARTITION_OFFSETS:
            image.seek(start + HEADER_OFFSET)
            if image.read(len(MAGIC)) == MAGIC:
                return True
    return False


def data_refused(data):
    """why no run starts with this folder or disc image of the game's data (a
    line for the player), or None when it is an image or has a maps folder;
    letters' case does not matter in the name, as in the program
    (port/link/data_folder.c, which looks at what is in it)"""
    must = "--data (or HALO2_PORT_DRIVE_D) must name your disc image, or the folder that holds the game's maps folder"
    if not data:
        return must
    try:
        names = os.listdir(data)
    except PermissionError:
        return "%s may not be opened: your account has no right to read it; %s" % (data, must)
    except NotADirectoryError:
        try:
            return None if is_disc_image(data) else "%s is not an image of a console's disc; %s" % (data, must)
        except OSError as fault:
            return "%s cannot be read (%s); %s" % (data, fault.strerror, must)
    except OSError:
        bare = data.strip(" \t\r\n\"'")
        if bare != data and os.path.isdir(bare):
            return "the folder's name has a quotation mark or a space at an end ([%s]): take it off, %s is there" % (
                data, bare)
        return "there is no folder %s; %s" % (data, must)
    if any(name.lower() == "maps" for name in names):
        return None
    if os.path.basename(os.path.abspath(data)).lower() == "maps" or \
            any(name.lower().endswith(".map") for name in names):
        return "%s is the maps folder itself; %s" % (data, must)
    return "there is no maps folder in %s; %s" % (data, must)


def film_decoder_files(folder):
    """--film-decoder: (the files of the films' decoder in the folder, None),
    or (None, what is wrong with it): one file of each library and both
    texts, as the build script leaves them"""
    folder = pathlib.Path(os.path.abspath(folder))
    if not folder.is_dir():
        return None, "%s is not a folder" % folder
    files = []
    for pattern in FILM_DECODER_LIBRARIES:
        found = sorted(folder.glob(pattern))
        if len(found) != 1:
            return None, "%s has %s named %s" % (folder, "no file" if not found else "more than one file", pattern)
        files += found
    for name in FILM_DECODER_TEXTS:
        if not (folder / name).is_file():
            return None, "%s has no %s" % (folder, name)
        files.append(folder / name)
    return files, None


def shell_status(status):
    """A finished program's exit status as the shell tells it: 128 and the signal's number for one that a signal ended,
    which Python gives as that number below 0."""
    return status if status >= 0 else 128 - status


def link_base(args):
    """The words that every link of demo.py's begins with: the link's script, the build's folder and how it is built."""
    return [sys.executable, "port/link.py", "--compiler", "clang", "--tag", args.tag, "--reuse"] + \
        build_options(args) + players_options(args)


def make_windows_folder(args, sound):
    """demo.py --windows-folder: the Windows program built by the link, and the
    folder made of it by port/link/player_folder.py. sound: the sound's
    settings. The exit status"""
    folder = pathlib.Path(os.path.abspath(args.windows_folder))
    if folder.exists() and not folder.is_dir():
        print("demo.py: --windows-folder: %s is not a folder" % folder, file=sys.stderr)
        return 2
    settings = window_choices(args, {})
    # (silence is said, and not left out: the folder has the sound on)
    settings.update(sound or {"HALO2_PORT_SOUND_OUTPUT": SOUND_OFF})
    if args.card:
        settings[CARD_SETTING] = args.card
    wrong = [name for name, value in settings.items() if '"' in value or not value.isascii() or not value.isprintable()]
    if wrong:
        print("demo.py: %s for the Windows PC is plain text without a quotation mark" % ", ".join(wrong), file=sys.stderr)
        return 2
    films = []
    if args.film_decoder is not None:
        films, wrong = film_decoder_files(args.film_decoder)
        if wrong:
            print("demo.py: --film-decoder names the folder port/library/film_decoder_build.sh made for Windows: " +
                  wrong, file=sys.stderr)
            return 2
    name = args.build_name
    if name is not None and not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9 .()-]{0,39}", name):
        print("demo.py: --build-name is up to 40 letters, digits, spaces, points, hyphens and round brackets, the first a "
              "letter or a digit", file=sys.stderr)
        return 2
    out = ROOT / "build" / "port" / args.tag
    image = out / "windows" / WINDOWS_IMAGE
    command = link_base(args) + ["--online-native", "--windows", "--windows-library", WINDOWS_LIBRARY] + \
        (['--define', 'PORT_BUILD_NAME="%s"' % name] if name else []) + args.link
    print("port window demo: the game in a folder for a Windows PC, %s" % folder)
    print("  its start sets, where the player does not: " + ", ".join(
        "%s=%s" % (name, settings[name]) for name in sorted(settings)))
    print("  the build: " + build_said(args))
    print("  the game's films: " + ("their decoder goes beside the program (%s)" % ", ".join(f.name for f in films)
                                    if films else "passed over on the Windows PC, which has no decoder for them "
                                    "(--film-decoder DIR puts one beside the program)"))
    print("  command: " + " ".join(command))
    if args.dry_run:
        return 0
    sys.stdout.flush()
    began = time.time()
    status = run_link(command, ROOT, dict(os.environ), out, images=())
    if status:
        print("demo.py: the link ended with status %d, so nothing was put in %s" % (status, folder), file=sys.stderr)
        return shell_status(status)
    if not image.is_file() or image.stat().st_mtime < began - 1:
        print("demo.py: the link made no Windows program (%s), so nothing was put in %s" % (image, folder),
              file=sys.stderr)
        return 1
    return subprocess.run([sys.executable, str(PLAYER_FOLDER), "--built", args.tag, "--windows", str(folder)] + [
        word for name in sorted(settings) for word in ("--set", "%s=%s" % (name, settings[name]))] + (
            ["--film-decoder", os.path.abspath(args.film_decoder)] if films else []) + (
            ["--build-name", name] if name else []), cwd=str(ROOT)).returncode


def start_up_values(xbe, environment, data):
    """where the physics library's start-up values come from: (settings,
    the words printed on them), or an error's text. xbe: --xbe's file; else the
    environment's XBE_SETTING passes through; else the loader's own look
    at the data folder's root (the loader: port/library)."""
    if xbe and not os.path.isfile(xbe):
        return "--xbe must name your copy of the game's executable (a file), not %s" % xbe
    if xbe:
        return {XBE_SETTING: os.path.abspath(xbe)}, "from the executable --xbe names"
    if environment.get(XBE_SETTING):
        return {}, "from the executable %s names (from the environment)" % XBE_SETTING
    if os.path.isfile(data):
        return {}, "from %s on the disc image (the loader finds it there)" % XBE_NAME
    if os.path.isfile(os.path.join(data, XBE_NAME)):
        return {}, "from %s at the root of the data folder (the loader finds it there)" % XBE_NAME
    return {}, "none found: the first level stops at its first physics step; --xbe FILE names your " \
               "copy of the game's executable (or put it at the root of the data folder as %s)" % XBE_NAME


class Refused(Exception):
    """Why demo.py builds and starts nothing, in the words for its user."""


def command_line():
    ap = argparse.ArgumentParser(description="builds the whole game with the port's link and runs it in the port's "
                                             "window (the largest scale that fits the display, sound on, "
                                             "keyboard and mouse as a gamepad)")
    ap.add_argument("--data", metavar="GAME", help="the image of your disc, or the folder that holds the game's own maps "
                                                   "folder (your copy of the game's files); default: HALO2_PORT_DRIVE_D")
    ap.add_argument("--scale", default="auto", metavar="N",
                    help="the window is the frame's size times N, a whole number from 1 to 16 (default auto: the "
                         "largest that fits the display's free room)")
    ap.add_argument("--seconds", type=float, default=None, help="the run is stopped after this long (default: a "
                    "day, so until you end it; an hour with a --driver that shows nothing; with the link's %s after "
                    "--, which runs the Windows program under Wine for its own time, the Linux program is built but "
                    "run only when --seconds is given, after the Windows one)" % WINDOWS_RUN_OPTION)
    ap.add_argument("--graphics", choices=("vulkan", "software"), default="vulkan",
                    help="the graphics device's drawing path (default vulkan, the faster one)")
    ap.add_argument("--card", metavar="NAME", help="the graphics device to draw on, by a part of its name (--cards "
                    "lists them; default: a graphics card before any other; port/window/docs/demo.md, "
                    "\"Which graphics card draws\")")
    ap.add_argument("--cards", action="store_true", help="list the graphics devices the game can draw on here, and "
                                                         "stop")
    ap.add_argument("--mouse", type=float, default=None, metavar="S", help="the mouse's sensitivity (default 1)")
    ap.add_argument("--walk", type=float, default=None, metavar="PART", help="how far W, A, S, D push the left stick "
                    "while the walk key (left shift) is held: the part of the stick's travel the game sees, above 0 "
                    "and up to 1 (default 0.5)")
    ap.add_argument("--fullscreen", action="store_true", help="start in full screen (F11 or Alt+Enter switches)")
    ap.add_argument("--renderer", choices=RENDERERS, help="how the window draws: auto (the default: the window "
                    "library's accelerated 2-D renderer where it makes one, else the window's surface), accelerated, "
                    "software or surface (port/window/docs/picture.md, \"Two ways to draw\")")
    ap.add_argument("--filter", choices=FILTERS, help="the picture's filter where it is not a whole multiple of the "
                    "frame (full screen, a resized window): nearest (the default: square pixels of uneven sizes), "
                    "linear (blended, soft) or sharp (whole multiples, then blended only at the seams; "
                    "port/window/docs/picture.md, \"Sharp or smooth pixels\")")
    ap.add_argument("--vsync", action="store_true", help="each drawn frame waits for the display's refresh as it is "
                    "handed over, against tearing; the library's 2-D renderer only (default: no wait; port/window/docs/picture.md, "
                    "\"Waiting for the display's refresh\")")
    ap.add_argument("--title-rate", action="store_true", help="the game's frame rate in the window's title, once a "
                    "second (default: the title is the program's name; port/window/docs/picture.md, \"The frame rate "
                    "in the title\")")
    heard = ap.add_mutually_exclusive_group()
    heard.add_argument("--sound", nargs="?", const="auto", choices=SOUND_OUTPUTS, metavar="OUTPUT",
                       help="which way the game's sound takes to the speakers: auto (the default: the sound server, "
                            "then the kernel's sound library; the system's wave output in the Windows image), pulse, "
                            "alsa or windows. The sound is on without this option too, but with a --driver that shows "
                            "nothing")
    heard.add_argument("--no-sound", action="store_true", help="the game is silent")
    ap.add_argument("--sound-queue", metavar="MS", help="the sound's queue in milliseconds (default: "
                                                        "the output's own where the tree's sound says it is "
                                                        "measured for the whole game, the Windows image's too; "
                                                        "else the largest the tree's sound takes, at most %d "
                                                        "where the sound device renders on its own clock, else at "
                                                        "most %d)" % (QUEUE_DEFAULT_CLOCK, QUEUE_DEFAULT_MOST))
    ap.add_argument("--xbe", metavar="FILE", help="your copy of the game's executable, from which the port reads the "
                                                  "physics library's start-up values, which the first level needs "
                                                  "(default: HALO2_PORT_XBE, else %s at the root of the data folder)"
                                                  % XBE_NAME)
    ap.add_argument("--map-file", metavar="FILE", help="a file of your own keys (port/window/docs/controls.md, "
                    "\"Your own keys\" and \"The map\")")
    ap.add_argument("--driver", metavar="NAME", help="the window library's video driver; dummy and offscreen show "
                                                     "nothing anywhere (a check with no display)")
    ap.add_argument("--root", metavar="DIR", help="the folder for the console's writable drives, kept between runs "
                                                  "(default: %s)" % os.path.relpath(KEPT_DRIVES, ROOT))
    ap.add_argument("--fresh", action="store_true", help="a blank console: the drives in a fresh folder of the link's, "
                                                         "emptied after the run (no profile, settings or saved games "
                                                         "kept; the game fills its cache again)")
    ap.add_argument("--windows-folder", metavar="DIR", help="build the port's Windows program and make a player's "
                    "folder of it in DIR, to copy to a Windows PC, and stop (the other options here become the game's "
                    "settings there; port/window/docs/demo.md, \"On a Windows PC\")")
    ap.add_argument("--build-name", metavar="TEXT", help="with --windows-folder: this build's name (such as \"test "
                    "build 5\"): the window's title and the log's first line say it, and play.cmd says when the "
                    "program beside it is another build's")
    ap.add_argument("--film-decoder", metavar="DIR", help="with --windows-folder: the folder that "
                    "port/library/film_decoder_build.sh made for Windows; its two libraries, their license text and "
                    "their note go beside the program, so the game's films play on the Windows PC (without them it "
                    "passes the films over)")
    ap.add_argument("--unoptimized", action="store_true", help="build the program as the link does without its "
                    "options for an optimized one, for a debugger (default: optimized, %s; a change of this compiles "
                    "every file again, unless --tag names another folder)" % " ".join(OPTIMIZED))
    ap.add_argument("--tag", default=TAG, help="the link's output folder under build/port (default %s)" % TAG)
    ap.add_argument("--controls", action="store_true", help="print the default controls and stop")
    ap.add_argument("--frames", nargs="+", metavar="LOG", help="print the frames' table, every row, and the "
                                                                "stretches of an earlier run's log (the link's "
                                                                "run.log), and stop")
    ap.add_argument("--dry-run", action="store_true", help="print what would run, and its settings, and stop")
    ap.add_argument("link", nargs="*", metavar="LINK-OPTION", help="after --: more options for port/link.py")
    return ap


def check_options(args):
    """Raise Refused for an empty --card or --windows-folder, and where one of them or --film-decoder does not go with
    the other options."""
    if args.card is not None and (not args.card or args.graphics != "vulkan"):
        raise Refused("--card takes a part of a graphics device's name, and goes with the default --graphics vulkan "
                      "(the software path draws on no device)")
    if args.film_decoder is not None and args.windows_folder is None:
        raise Refused("--film-decoder goes with --windows-folder: on Linux the program finds the films' decoder by itself")
    if args.windows_folder is not None and (
            not args.windows_folder or args.data or args.driver or args.map_file or args.root or args.fresh or args.xbe
            or args.sound in ("pulse", "alsa") or windows_run_asked(args.link) is not None):
        raise Refused("--windows-folder names a folder to make for a Windows PC, and goes with the picture's, the "
                      "controls' and the sound's options alone (not --data, --driver, --map-file, --root, --fresh, "
                      "--xbe, a Linux sound output or a run): the game there asks for the player's copy")


def check_values(args, output):
    """Raise Refused for a --scale or --walk out of its range, for --sound-queue in a silent run and for --fresh with
    --root. OUTPUT is the way the sound takes, None for a silent run."""
    if args.scale != "auto" and not (args.scale.isdigit() and 1 <= int(args.scale) <= 16):
        raise Refused("--scale is auto or a whole number from 1 to 16")
    if args.walk is not None and not 0.0 < args.walk <= 1.0:
        raise Refused("--walk is a number above 0 and up to 1")
    if args.sound_queue is not None and output is None:
        raise Refused("--sound-queue is for a run with sound, and this one has none (--no-sound, "
                      "HALO2_PORT_SOUND_OUTPUT=%s, or a --driver that shows nothing without --sound)" % SOUND_OFF)
    if args.fresh and args.root:
        raise Refused("--fresh and --root do not go together (--root keeps the drives in a folder, --fresh asks for "
                      "a blank console)")


def or_refuse(value):
    """Return value, or raise Refused with it if it is a text.
    sound_settings and start_up_values give an error's text in place of their result."""
    if isinstance(value, str):
        raise Refused(value)
    return value


def run_settings(args, data, sound, physics_settings):
    """The game's settings for this run: (the environment they go into, the settings, what was taken out of it).
    SOUND and PHYSICS_SETTINGS are settings that go in as they are: the sound's, and those for the physics library's
    start-up values (start_up_values)."""
    env = {name: value for name, value in os.environ.items() if name not in REMOVED}
    settings = {"HALO2_PORT_WINDOW": "1", "HALO2_PORT_DRIVE_D": os.path.abspath(data)}
    settings.update(window_choices(args, env))
    if args.map_file:
        settings["HALO2_PORT_WINDOW_MAP_FILE"] = os.path.abspath(args.map_file)
    settings.update(sound or {"HALO2_PORT_SOUND_OUTPUT": SOUND_OFF})
    settings.update(physics_settings)
    removed = [name for name in REMOVED if name in os.environ and name not in settings]
    if args.driver:
        settings["HALO2_PORT_WINDOW_DRIVER"] = args.driver
    if args.driver in SILENT_DRIVERS:
        # a check with no display: the library's own variable names the same driver and no display can be reached
        settings["SDL_VIDEODRIVER"] = args.driver
        removed += [name for name in DISPLAY_NAMES if env.pop(name, None) is not None]
    return env, settings, removed


def check_display(args, env, linux_runs):
    if not args.driver and not any(env.get(name) for name in DISPLAY_NAMES) and (
            linux_runs or not windows_desktop_asked(args.link)):
        raise Refused("no display in this environment (DISPLAY, WAYLAND_DISPLAY): the window could not open. Run it "
                      "in a desktop session's terminal (or, for a check that shows nothing, with --driver dummy)")


def choose_card(args, env, settings, linux_runs):
    """What will draw the game, asked of the host's Vulkan loader before anything is built: (the words on it, the notes).
    --card is put into SETTINGS. Without it the game chooses, and goes on with another card where the first fails."""
    if args.graphics != "vulkan":
        return "the port's own software path, on the processor (--graphics software)", []
    if args.card:
        settings[CARD_SETTING] = args.card
    if not linux_runs:
        return "the Windows program asks its own system's Vulkan loader, which is not asked here%s; its own line on it " \
            "is printed after the run" % (", for a device named %s" % args.card if args.card else ""), []
    wanted = settings.get(CARD_SETTING, env.get(CARD_SETTING, ""))
    devices, why = graphics_devices(dict(env, **settings))
    taken = device_taken(devices, wanted) if devices else None
    line, notes, stops = graphics_said(devices, why, taken, wanted)
    if stops and not args.dry_run:
        raise Refused("%s, so nothing was built or started: the game would fall back to its own software path, its "
                      "slowest. Give --card another name, or leave it (and %s) out" % (line, CARD_SETTING))
    return line + (": a run stops here, before the build" if stops else ""), notes


def take_drives(drives):
    """Lock the kept drives for the run and return the lock's file descriptor, or -1 where there is no fcntl.
    The caller keeps the descriptor open for the run and closes it afterwards. Raise Refused if the folder cannot be used,
    or if another run or a game still uses it, so that a second run is refused before anything is built."""
    try:
        drives.mkdir(parents=True, exist_ok=True)
        held = hold_drives(drives)
    except OSError as e:
        raise Refused("the console's drives cannot be kept in %s: %s; give --root DIR for another folder, or "
                      "--fresh for a blank console" % (drives, e.strerror))
    if held is None:
        raise Refused("the console's drives in %s are in use by another run of demo.py (it holds their lock), so "
                      "nothing was built or started; wait for that run to end, or give --root DIR for another folder, "
                      "or --fresh for a blank console" % drives)
    still = games_on(drives)
    if still:
        raise Refused("a game of an earlier run still runs on the console's drives in %s (%s), so nothing was "
                      "built or started: two games would write the same files. Close its window (without one it ends at "
                      "its run's time limit), or give --root DIR for another folder, or --fresh for a blank console" % (
                          drives, processes_text(still)))
    return held


def link_command(args, drives, linux_seconds):
    command = link_base(args)
    if drives is not None:
        command += ["--port-root", str(drives), "--keep-run-files"]
    if linux_seconds is not None:
        command += ["--run", "%g" % linux_seconds]
    return command + args.link


def programs_said(windows_seconds, linux_seconds):
    return "the Windows program under Wine, for %g s" % windows_seconds + (
        "; then the Linux program, for %g s (--seconds)" % linux_seconds if linux_seconds is not None else
        "; the Linux program is built and not run (--seconds N runs it after)")


def main():
    args = command_line().parse_args()
    if args.controls:
        print("\n".join(controls_table() + [""] + MENU_KEYS))
        return 0
    if args.frames:
        return print_frames(args.frames)
    if args.cards:
        return print_cards(args.card or os.environ.get(CARD_SETTING, ""))
    try:
        return build_and_run(args)
    except Refused as why:
        print("demo.py: %s" % why, file=sys.stderr)
        return 2


def choose_programs(args):
    """What runs, as Programs: the Windows program under Wine when the link is asked for it, then the Linux one (alone by
    default; after the Windows one only with --seconds)."""
    windows_seconds = windows_run_asked(args.link)
    longest = UNSEEN_SECONDS if args.driver in SILENT_DRIVERS else PLAYED_SECONDS
    linux_seconds = args.seconds if args.seconds is not None else longest if windows_seconds is None else None
    names = (["windows"] if windows_seconds is not None else []) + (["linux"] if linux_seconds is not None else [])
    return Programs(windows_seconds, linux_seconds, names)


def print_plan(args, programs, settings, removed, command, said):
    """Print what runs with which settings, then the controls and the first steps in the game. REMOVED: what was taken out
    of the environment; COMMAND: the link's; SAID: the words on each part of the run, by its name (build_and_run)."""
    print("port window demo: the whole game in a window, built in this tree")
    print("  the build: " + build_said(args))
    for name in sorted(settings):
        print("  %s=%s" % (name, settings[name]))
    if removed:
        print("  taken out of the run's environment: " + ", ".join(sorted(removed)))
    print("  the sound: " + said["sound"])
    print("  what draws the game: " + said["card"])
    for note in said["card notes"]:
        print("    " + note)
    if len(programs.names) > 1 and args.graphics == "vulkan":
        print("  note: that is the Linux program's; the Windows program asks its own system's Vulkan loader, which is "
              "not asked here")
    print("  the physics library's start-up values: " + said["start-up values"])
    if programs.windows_seconds is not None:
        print("  what runs: " + programs_said(programs.windows_seconds, programs.linux_seconds))
    print("  the window library: " + said["library"])
    if said["no OpenGL"]:
        print("  note: " + said["no OpenGL"])
    print("  the window's state: written by the game at its first frame to %s; demo.py prints it at once, and ends the "
          "run there if the window could not open" % settings[WINDOW_STATE_SETTING])
    print("  the console's drives: " + said["drives"])
    if len(programs.names) > 1:
        print("  note: %s" % ("each of the two programs has a blank console of its own" if args.fresh else
                              "the two programs use the same drives, one after the other"))
    print("  command: " + " ".join(command))
    print("Close the game window once to save a solo checkpoint or leave System Link. "
          "Ctrl+C also leaves System Link, but skips the save.")
    print("Default controls")
    print("\n".join("  " + line for line in controls_table()))
    print("\n".join(FIRST_STEPS + OPENING_SCENE))


def build_and_run(args):
    """Make the folder for a Windows PC (--windows-folder), or build the game and run it here. Return the exit status.
    Raise Refused, before anything is built, for what would stop the run."""
    check_options(args)
    to_folder = args.windows_folder is not None
    data = None if to_folder else args.data or os.environ.get("HALO2_PORT_DRIVE_D")
    refused = None if to_folder else data_refused(data)
    if refused:
        raise Refused(refused)
    output = sound_asked(args, os.environ)
    check_values(args, output)
    sound = or_refuse(sound_settings(output, args.sound_queue, {} if to_folder else os.environ, queue_limits(ROOT),
                                     sound_clock(ROOT, os.environ), output_default_queue(ROOT)))
    if to_folder:
        return make_windows_folder(args, sound)
    physics_settings, physics_said = or_refuse(start_up_values(args.xbe, os.environ, data))

    programs = choose_programs(args)
    linux_runs = programs.linux_seconds is not None
    # the console's drives: kept between runs, or a blank console
    drives = None if args.fresh else pathlib.Path(os.path.abspath(args.root)) if args.root else KEPT_DRIVES

    env, settings, removed = run_settings(args, data, sound, physics_settings)
    check_display(args, env, linux_runs)
    # the window library's 32-bit form (the Windows program uses its system's own calls)
    library, library_why = window_library(env) if linux_runs else (None, None)
    if library_why is not None and not args.dry_run:
        raise Refused("the window could not open in this run, so nothing was built or started: %s.\n%s" % (
            library_why, "\n".join(WINDOW_LIBRARY_ADVICE)))
    card_line, card_notes = choose_card(args, env, settings, linux_runs)
    held = take_drives(drives) if drives is not None and not args.dry_run else None
    before = drives_summary(drives) if drives is not None else None
    # the window's state at the first frame, read while the run goes (the link gives the Windows program the same file
    # as a path of Wine's)
    out = ROOT / "build" / "port" / args.tag
    state = out / WINDOW_STATE_FILE
    settings[WINDOW_STATE_SETTING] = str(state)
    env.update(settings)
    command = link_command(args, drives, programs.linux_seconds)
    print_plan(args, programs, settings, removed, command, {
        "sound": sound_said(args, sound), "card": card_line, "card notes": card_notes, "start-up values": physics_said,
        "library": library_said(library, library_why), "no OpenGL": opengl_note(env) if linux_runs else None,
        "drives": drives_said(args, drives, before)})
    if args.dry_run:
        return 0
    sys.stdout.flush()
    return run_and_report(command, env, out, state, programs.names, drives, held, sound)


def run_and_report(command, env, out, state, program_names, drives, held, sound):
    """The build and the run, and what is told of them; HELD: the lock on the drives."""
    try:
        state.unlink()
    except OSError:
        pass
    window = {}
    began = time.time()
    status = shell_status(run_link(command, ROOT, env, out, state, window, program_names))
    if drives is not None:
        print("demo.py: the console's drives, kept for the next run in %s: %s" % (
            drives_shown(drives), drives_text(drives_summary(drives))))
        still = games_on(drives)
        if still:
            # a Windows program on a desktop of Wine's own gets no interrupt
            print("demo.py: the game still runs on them (%s) and ends by itself at its run's time limit; until then a "
                  "new run on them is refused" % processes_text(still))
    if held is not None and held >= 0:
        os.close(held)
    report_run(out, began, sound)
    if window.get("kind") == "none":
        # last of all: why the run ended early, and what to do about it
        print("demo.py: ended the run, as at Ctrl+C, because the window could not open: " + window["words"])
        print("\n".join(no_window_advice(window["words"], window["program"])))
        return NO_WINDOW_STATUS
    return status


if __name__ == "__main__":
    sys.exit(main())
