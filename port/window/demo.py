#!/usr/bin/env python3
"""port/window/demo.py: one command that builds the whole game with the
port's link (port/link.py) and runs it in the port's window: the window at
the largest whole scale that fits the display, the keyboard and mouse
plugged in as a gamepad with the default map, the sound on (--no-sound for
none). For a person at a real display. Run from the
worktree root, with Python 3 and clang, and your own copy of the game's
data files:

    python3 port/window/demo.py --data /path/to/copy

--data names the folder that holds the game's own `maps` folder (the run's
d: drive, HALO2_PORT_DRIVE_D; the variable itself works too), with the
disc's folder of films, `bink`, beside `maps`. Closing the
window, or Ctrl+C in the terminal, ends the run. The window can be resized
by its edges and switched to full screen with F11 or Alt+Enter
(--fullscreen starts it so); the picture keeps its shape with black bars.
The first start compiles the game (some minutes); later starts reuse the
objects. The game's files and the port's own are built optimised (the
link's --game-opt 2 and --port-opt 3); --unoptimised builds them as the
link does without those options.

The ways out. The link runs in a session of its own, so the terminal's
Ctrl+C reaches this script alone, which hands it on the way the link
takes it: port/link.py starts the game with the
interrupt ignored and ends the run itself at one, as at its time limit,
so the interrupt goes to the link (a second one ends the run at once);
with an older link it goes to the running game (which ends as it does
when the window is closed). Either way the link then writes its report
as after any run. While the game is
still being built, or at a further Ctrl+C, the link itself is stopped.
A hang-up or termination signal is treated the same. (demo.py reads which
way from the game's ignored signals.)

What it sets for the run, and nothing else of the port's switches:

    HALO2_PORT_WINDOW=1, HALO2_PORT_WINDOW_SCALE=auto (the largest whole
        scale whose window fits the display's free room; --scale N for
        another),
        HALO2_PORT_WINDOW_FULLSCREEN=1 with --fullscreen,
        HALO2_PORT_WINDOW_RENDERER with --renderer (auto, the window's
        default: the library's accelerated 2-D renderer where it makes
        one, else the window's surface; README.md, "Two ways to draw"),
        HALO2_PORT_WINDOW_FILTER with --filter (nearest, the window's
        default, linear or sharp; README.md, "Sharp or smooth pixels"),
        HALO2_PORT_WINDOW_VSYNC=1 with --vsync (the renderer's hand-over
        waits for the display's refresh; README.md, "Waiting for the
        display's refresh")
    HALO2_PORT_WINDOW_TITLE_RATE=0 (the title is the program's name;
        --title-rate sets 1, the game's frame rate in it once a second:
        README.md, "The frame rate in the title"; the environment's own
        value passes through)
    HALO2_PORT_WINDOW_COUNTS=100 (a line of counts every 100 frames, kept
        in the run's log: the frames a second since the line before and
        the window's own time a frame; the menus present two to three
        frames a second, so a short run still gets a line)
    HALO2_PORT_GRAPHICS=vulkan (--graphics software for the software path)
    HALO2_PORT_DRIVE_D (--data)
    HALO2_PORT_SOUND_OUTPUT (auto: the sound server, then the kernel's
        sound library, on Windows the system's wave output; --sound NAME or
        the environment's own value for one of them), as the console was
        never silent, and HALO2_PORT_SOUND_QUEUE_MS (--sound-queue; by
        default the largest queue the tree's sound takes, at most 1000 ms
        where the sound device renders on its own clock, as measures
        of the first level on a busy host advise, else at most
        2000 ms: without the clock the game hands its sound over in bursts
        while its frames are slow, and a smaller queue loses most of it;
        port/sound/README.md, "From the mixer to the sound card"). Where the
        tree's host output says its own default is measured for the whole game
        (the name whole_game_queue_ms in port/sound/host_output.c), the queue
        is left unset and the output takes its default, on Linux and in a run
        of the Windows image alike (the link's --windows or --windows-run
        after --, or --sound windows: the Windows image runs under Wine
        through the default with no dry spell). Its wave file switch taken
        out (the file would take the sound's place)
    with --no-sound, or a --driver that shows nothing and no --sound: the
        sound's switches taken out, so the game is silent
    HALO2_PORT_XBE with --xbe (below; else the environment's passes through)
    a scripted gamepad and the frame file taken out of the environment:
        nothing presses buttons

and to the link, --stand-in g_484b38 (below; --no-stand-ins leaves it out;
left out too where the game source fills it itself).

A keyboard and mouse map of your own (HALO2_PORT_WINDOW_MAP or
HALO2_PORT_WINDOW_MAP_FILE, --map-file), the mouse's sensitivity
(HALO2_PORT_WINDOW_MOUSE, --mouse), how far the walk key lets the left
stick's keys push it (HALO2_PORT_WINDOW_WALK, --walk) and the picture's settings
(HALO2_PORT_WIDESCREEN, HALO2_PORT_WINDOW_FIT,
HALO2_PORT_WINDOW_FULLSCREEN_KEY, HALO2_PORT_WINDOW_RENDERER without
--renderer, HALO2_PORT_WINDOW_FILTER without --filter,
HALO2_PORT_WINDOW_VSYNC without --vsync) pass through;
without a map the default
one applies, which --controls prints. So do the sound's choice of library
and device (HALO2_PORT_SOUND_PULSE_LIBRARY, HALO2_PORT_SOUND_ALSA_LIBRARY,
HALO2_PORT_SOUND_ALSA_DEVICE, HALO2_PORT_SOUND_WINDOWS_LIBRARY), which
only count while the sound is on.

Never run it where the window must not appear: it opens a real window on
the display it finds. --driver dummy (or offscreen) is for a check with no
display: the window library then shows nothing anywhere, and the display's
variables are taken out of the run's environment.

The first campaign level needs two things the game source does not give
yet (port/link/README.md, "Where the run stops"): stop 8, the physics
solver's scratch block, which nothing in the source sets, is passed with
the link's stand-in for it (--stand-in g_484b38, added while the tree's
port/link/stand_ins.cpp offers it; --no-stand-ins leaves it out). Where
the tree's game source fills the block itself (a start-up registration
whose record holds the global's address: the address taken in a game
file), the stand-in is left out and the dry run names the place: the
registration makes the block only into an empty global, and the
stand-in, set before the game's main runs, would take its place; one
given after -- is passed as given, with a note saying so. And
stop 9, the physics library's start-up values, which port/library's
loader reads from your own copy of the game's executable: --xbe FILE
names it (HALO2_PORT_XBE), or the loader finds it as default.xbe at the
root of the data folder. Without them the menus play and the first
level's load ends at its first physics step: the window shows the load's
screen to its end, a fade to black, and goes away with the game.

After a run demo.py prints the window's own lines of the run's log, a
table of the frames its lines of counts tell (each line's frame: the
seconds since the window opened, the frames a second since the line
before, the pixels that are not black and a checksum of the colours, so
the load's screen, a black frame, a still picture and a moving one can be
told apart, and two runs compared, without a picture kept), the run's
stretches by those rows (black, the same picture, changing pictures, each
with its frames a second: a long level run in a few lines), with the
whole table written beside the log as frames.tsv (--frames LOG prints a
kept log's again), the
first level's (the stand-in, the loader's word), the sound's while it is on,
and last how the run ended: the link's own note of it (port/link.py's
run.txt: a fault and where, a signal, the time limit, Ctrl+C, an exit
status; its "ended" row where the link writes one, else the note in its
first line; after the time limit or Ctrl+C, its "end" row's words on how
the game then ended) and what the run's log adds to it (stop 9 and --xbe after a memory
fault with no start-up values; the window's close; the time limit). The
link keeps only the last part of a long stream in run.log and the whole
of it beside it (run-stderr.txt; for the Windows program, its run folder's
stderr.txt and stdout.txt beside windows/run.log); demo.py reads it whole
from there.

The graphics device hands each presented frame to the window itself
(port/graphics/graphics_target.c). In a tree whose device does not (no
call of port_window_present in port/graphics), there is nothing to show:
demo.py then refuses to run, and its dry run says so.

Whether the window opens (README.md, "Whether the window
opened"). The game is a 32-bit x86 program, so its window needs the host
window library's 32-bit form, which many 64-bit desktops lack. Before the
build demo.py looks for it the way the system's loader would (the folders
of LD_LIBRARY_PATH, the loader's cache as ldconfig lists it, the usual
32-bit library folders; or the file HALO2_PORT_WINDOW_LIBRARY names) and
reads each file's header for its kind. With none of the 32-bit kind it
refuses to start (exit 2, nothing built) and says what to install; its
dry run names the file found, or says a run would stop there. While the
game runs, the window writes its state at the game's first frame to a
file (HALO2_PORT_WINDOW_STATE_FILE, set to build/port/TAG/window-state.txt;
the game's own output goes to the link's log, which is read only after
the run), and demo.py prints it at once: the window's opening line, or why
there is no window. With no window, demo.py ends the run the way Ctrl+C
does (the game would go on with nothing to see), and says why last of all,
with what to do; it then ends with status 4. The Windows program's window
(the link's --windows-run after --) is read the same way, before the Linux
program's where both run.

The console kept between runs (README.md, "Kept between
runs"). The console's writable drives (HALO2_PORT_ROOT: the game's cache
partitions, the player's profile and settings, saved games) are kept in
build/port/window-drives, so the next run starts where the last one left
off: the game's first-start work (its cache filled from the data) is not
done again, and the profile, settings and campaign's saves are there.
--root DIR keeps them in another folder; --fresh starts a blank console
in the link's own run folder and empties it after the run. While a run goes it holds the system's advisory
lock on the folder, and a second run on the same folder is refused before
anything is built (exit 2). The start's lines and the dry run say what
the folder holds (drives, files, bytes on disk), and so does a line after
the run. A game that still runs on the folder with no demo.py holding it
(one that outlived its demo.py) is found by its settings, and a new run is
refused the same way. The Windows program's run uses the same folder.

The Windows program. With the link's --windows --windows-run N
after --, the Windows program runs under Wine for N seconds, and the Linux
one, built all the same, runs after it only when --seconds is given
(README.md, "The Windows program under Wine"). --windows-folder DIR runs
nothing: it builds the Windows program and puts it in DIR with a start file
(play.cmd) that sets what demo.py would, and a guide, to copy to a Windows
PC, where the data's folder is dragged onto the start file (README.md, "On
a Windows PC").

What draws the game (README.md, "Which graphics card draws").
The game is a 32-bit x86 program, so it can draw on a graphics card only
through the 32-bit form of the card's Vulkan driver, which many 64-bit
desktops lack; without it the game runs all the same, drawn by the
processor and many times slower, and says so only in its log. Before the
build demo.py builds a small program of the same kind
(port/window/host/vulkan_devices.c, into build/port/window-check) and
runs it in the run's own environment to list the devices the game would
get. It says which one draws; with only a software one, or none, it says
which graphics cards the host has, which drivers it has in their 64-bit
form alone, and what to install, and the run goes on. The game takes the
first device that is not a software one; where that is not a card of its
own and a later one is (a laptop with two), demo.py names the later one
for the run (HALO2_PORT_VULKAN_DEVICE). --card NAME, or that setting in
the environment, names another by a part of its name, and a run that names
none of the devices is refused (exit 2), since the game would fall back to
its slowest path. --cards lists the devices and stops. After the run the
game's own line on it is printed from the log.

What is wrong with the data's folder. The
game looks at the folder as it starts and writes a line for each thing
that is wrong with it (port/link/data_folder.c: a map file missing or cut
short, no fonts), "port link: game data: ...". The link prints them in
this terminal as they come, so a player with a black picture sees why, and
demo.py says them again after the run. On a Windows PC the start file has
the program look at the folder and end (HALO2_PORT_DATA_CHECK), and prints
its lines before it starts the game; it prints them again after
the game, with the graphics device's line. A folder that is none, may not
be opened, is the maps folder itself or has no maps folder in it is refused
here, before anything is built, with the reason.
"""

import argparse
import json
import os
import pathlib
import re
import shlex
import shutil
import signal
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "build" / "port" / "window"
TAG = "window-demo"
# how the link builds the program: the game's files and the port's own
# optimised, unless --unoptimised (the game's own code
# then takes about two thirds of its time in the first level;
# port/link/README.md, "What the optimised game is worth"). The link's own
# options after -- come last, so one of these given there counts
OPTIMISED = ["--game-opt", "2", "--port-opt", "3"]

# the default map (window_map.c, port_window_default_map) for a person: what to
# press, the map's own pairs, the gamepad's element they drive (the game's own
# screens and hints name that one) and what it does in the game's own layout.
# test.py checks that these pairs are the default map's, all of them
CONTROLS = [
    ("W, A, S, D", ["-lefty:w", "-leftx:a", "+lefty:s", "+leftx:d"], "left stick", "move"),
    ("left shift, held", ["walk:lshift"], "left stick, half way", "walk with W, A, S, D (--walk for another part)"),
    ("mouse", ["rightx:mousex", "righty:mousey"], "right stick", "look"),
    ("I, J, K, L", ["-righty:i", "-rightx:j", "+righty:k", "+rightx:l"], "right stick", "look, without a mouse"),
    ("left mouse button", ["righttrigger:mouseleft"], "right trigger", "fire"),
    ("right mouse button", ["lefttrigger:mouseright"], "left trigger", "throw a grenade; fire the left hand's weapon"),
    ("space, enter", ["a:space", "a:enter"], "A", "jump; choose in a menu"),
    ("Q, backspace", ["b:q", "b:backspace"], "B", "strike; go back in a menu"),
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

# taken out of the run's environment: the sound's switches (set again for a
# run with sound; its wave file always, since it
# would take the host output's place), a scripted gamepad (nothing else
# presses buttons), the frame file, and the window's own switches this
# script sets itself
REMOVED = ("HALO2_PORT_SOUND_WAV", "HALO2_PORT_SOUND_OUTPUT", "HALO2_PORT_SOUND_QUEUE_MS", "HALO2_PORT_GAMEPAD_SCRIPT",
           "HALO2_PORT_FRAME_FILE", "HALO2_PORT_FRAME_NUMBER", "HALO2_PORT_WINDOW",
           "HALO2_PORT_WINDOW_SCALE", "HALO2_PORT_WINDOW_DRIVER", "HALO2_PORT_WINDOW_STATE_FILE")
# the host's window library (window_library.c loads it at run time by this
# name, or the file or name HALO2_PORT_WINDOW_LIBRARY gives). The game is a
# 32-bit x86 program, so only the library's 32-bit x86 form can be loaded
# into it. demo.py looks for it before the build as the system's loader
# would: the folders of LD_LIBRARY_PATH, the loader's cache (ldconfig's
# list), then the usual folders of 32-bit libraries on the common systems
# (each file's ELF header read for its kind, so a 64-bit file in one of
# them is told apart)
WINDOW_LIBRARY_NAME = "libSDL2-2.0.so.0"
WINDOW_LIBRARY_SETTING = "HALO2_PORT_WINDOW_LIBRARY"
LIBRARY_DIRS = ("/lib/i386-linux-gnu", "/usr/lib/i386-linux-gnu", "/lib32", "/usr/lib32", "/lib", "/usr/lib",
                "/usr/local/lib", "/usr/lib/i686-linux-gnu")
LDCONFIG_PLACES = ("/sbin/ldconfig", "/usr/sbin/ldconfig")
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
# the window's state at the game's first frame (window.c,
# port_window_state_write): the file HALO2_PORT_WINDOW_STATE_FILE names
# gets one line, "open: " and the window's opening line, or "none: " and
# why there is no window; demo.py names it in the link's output folder and
# reads it while the run goes. A run the window could not open is ended
# (the game would go on with nothing to see), and demo.py then ends with
# this status
WINDOW_STATE_SETTING = "HALO2_PORT_WINDOW_STATE_FILE"
WINDOW_STATE_FILE = "window-state.txt"
WINDOW_STATE_RE = re.compile(r"^(open|none): (.*)$")
NO_WINDOW_STATUS = 4
# the link's options that run the Windows program under Wine (it runs before
# the Linux one; the link hands it the
# window's files and the console's drives as it hands them to the Linux
# program, port/link.py's WINDOWS_PATH_SETTINGS and run_root), the seconds
# it goes without a number, and whether it goes on a desktop of Wine's own
# with no display
WINDOWS_RUN_OPTION = "--windows-run"
WINDOWS_RUN_SECONDS = 30.0
WINDOWS_DESKTOP_OPTION = "--windows-desktop"
# README.md, "Kept between runs": the console's writable drives
# (the runtime's HALO2_PORT_ROOT: a folder for each drive the game writes,
# with its cache partitions, the player's profile and settings, and saved
# games) kept between runs, in this folder of the tree's build folder
# unless --root names another, or --fresh asks for a blank console (the
# link's own fresh folder, emptied after the run). A blank console costs a player the game's first-start work again
# (its cache filled from the data), their profile and settings, and the
# campaign's progress. Two runs on one folder at once would write the same
# files, so a run holds the system's advisory lock on the folder itself
# while it goes, and a second run that finds it held is refused before
# anything is built (exit 2). A game that outlived its demo.py (which was killed, or a
# Windows program on a desktop of Wine's own, which no interrupt reaches)
# holds no lock but still writes there: it is found by its settings
# (games_on), and a new run is refused the same way
KEPT_DRIVES = ROOT / "build" / "port" / "window-drives"
ROOT_SETTING = "HALO2_PORT_ROOT"
GAME_IMAGE_RE = re.compile(r"^image(?:-[\w-]+)?\.(?:elf|exe)$")
# README.md, "On a Windows PC": demo.py --windows-folder DIR
# builds the port's Windows program and puts it in DIR with a start file,
# which a player copies to a Windows PC and starts there with the folder of
# their data. The start file (a batch file: nothing to install) sets what
# demo.py sets for a run here, leaves a setting the PC's own environment
# has as it is, keeps the console's drives beside it, and says before the
# game when the PC lacks the 32-bit form of the graphics cards' Vulkan
# loader, and after it what the window and the graphics device said and how
# the game ended. Its lines set no value inside parentheses, so a folder's
# name with parentheses in it does not end a block early
WINDOWS_LIBRARY = "msvcrt"
WINDOWS_IMAGE = "image-%s.exe" % WINDOWS_LIBRARY    # as the link names it
WINDOWS_PROGRAM = "halo2-port.exe"                   # as the player's folder does
WINDOWS_START, WINDOWS_GUIDE = "play.cmd", "how-to-play.txt"
# the check a player starts first on the PC, put into the folder,
# with the list of what to look at by eye, by the program that makes it
WINDOWS_CHECK = ROOT / "port" / "runtime" / "pc_check.py"
WINDOWS_CHECK_PROGRAM = "check-pc.exe"
# the maker of the folder a player gets, from the programs that were built
PLAYER_FOLDER = ROOT / "port" / "link" / "player_folder.py"
# RecompLauncher's file about the port (where the player's copy goes, what to
# start, which folders are saves): it reads the one beside the start file, and
# starts that with RECOMPLAUNCHER set, where nobody can press a key
WINDOWS_LAUNCHER = ROOT / "recomplauncher.json"
# the films' decoder for Windows, as port/library/film_decoder_build.sh leaves
# it: the two libraries, each under the one name the program looks for, and
# the licence text and the note that have to go wherever the two go
FILM_DECODER_LIBRARIES = ("avcodec-*.dll", "avutil-*.dll")
FILM_DECODER_TEXTS = ("film-decoder-licence.txt", "film-decoder.txt")
WINDOWS_START_TEXT = '''@echo off
rem The game in its window on this PC: made by port/window/demo.py --windows-folder.
rem Drag the folder that holds the game's own maps folder (your copy of the game's
rem files, with default.xbe and the folder bink beside maps) onto this file, or in a
rem command prompt: play.cmd C:\\path\\to\\copy
rem Without one it takes HALO2_PORT_DRIVE_D's folder, else the folder this file is
rem in, when the maps folder is there. A setting made before this file is started
rem is left as it is.
setlocal DisableDelayedExpansion
set "PAGE="
for /f "delims=" %%I in ("%~dp0.") do set "HERE=%%~fI"
@BUILD_SAID@
if not exist "%HERE%\\@IMAGE@" goto noimage
set "DATA=%~1"
rem A folder dropped on this file comes without quotation marks when its name has no
rem space, and the command interpreter then reads the signs ^& ^^ %% , ; = in the name
rem itself. The line it was started with, CMDCMDLINE, has the name whole: what stands
rem there behind this file's own name, without the quotation mark at the end; ? stands
rem for a quotation mark here (no name has one)
set "DROPPED="
setlocal EnableDelayedExpansion
set "LINE=!CMDCMDLINE!"
set "REST="
if defined LINE set "REST=!LINE:*%~nx0" =!"
if "!REST!"=="!LINE!" set "REST="
if defined REST set "REST=!REST:~0,-1!"
if defined REST set "REST=!REST:"=?!"
if not defined REST goto typed
if "!REST:~0,1!"=="?" goto quoted
for /f "tokens=1" %%A in ("!REST!") do endlocal & set "DATA=%%A" & set "DROPPED=1"
goto given
:quoted
for /f "tokens=1 delims=?" %%A in ("!REST!") do endlocal & set "DATA=%%A" & set "DROPPED=1"
goto given
:typed
endlocal
:given
if not defined DATA set "DATA=%HALO2_PORT_DRIVE_D%"
if not defined DATA if exist "%HERE%\\maps" set "DATA=%HERE%"
if not defined DATA goto nodata
rem a setting typed with quotation marks has them in it
set "DATA=%DATA:"=%"
if not defined DATA goto nodata
rem the command interpreter's own calls end at about 250 letters and the game's do
rem not: a longer name goes to the game as it is, whose look at the folder comes below
if not "%DATA:~0,240%"=="%DATA%" goto folder
for /f "delims=" %%I in ("%DATA%") do set "DATA=%%~fI"
if not exist "%DATA%\\*" goto nofolder
if not exist "%DATA%\\maps" if exist "%DATA%\\*.map" goto itself
if not exist "%DATA%\\maps" goto nomaps
:folder
set "HALO2_PORT_DRIVE_D=%DATA%"
set "HALO2_PORT_WINDOW=1"
set "HALO2_PORT_WINDOW_STATE_FILE=%HERE%\\window.txt"
if not defined HALO2_PORT_ROOT set "HALO2_PORT_ROOT=%HERE%\\drives"
@SETTINGS@
rem the log of a game that still runs from this folder cannot be opened again;
rem that game's own window.txt stays
2>nul (>>"%HERE%\\log.txt" echo off) || goto busy
if exist "%HERE%\\window.txt" del "%HERE%\\window.txt"
rem the last game's log is kept beside the new one: a player whose game crashed
rem starts it again first and looks for the reason afterwards. A log of a start
rem that ended before the game (nothing in it, or the look at the folder alone)
rem does not take its place
set "KEEP="
for %%I in ("%HERE%\\log.txt") do if not "%%~zI"=="0" set "KEEP=1"
if exist "%HERE%\\log-look.txt" set "KEEP="
if defined KEEP move /y "%HERE%\\log.txt" "%HERE%\\log-before.txt" > nul
if exist "%HERE%\\log-look.txt" del "%HERE%\\log-look.txt"
set "SYSTEM32=%SystemRoot%\\SysWOW64"
if not exist "%SYSTEM32%" set "SYSTEM32=%SystemRoot%\\System32"
if /i not "%HALO2_PORT_GRAPHICS%"=="vulkan" goto start
if exist "%SYSTEM32%\\vulkan-1.dll" goto start
echo This PC has no Vulkan loader for 32-bit programs, so no graphics card can draw
echo the game: the processor will, many times slower. The graphics card's current
echo driver, from the card's maker, brings the loader.
echo.
:start
rem What is wrong with the folder of the game's files is said before the game
rem starts: with this setting the program looks at the folder and ends. Its
rem lines are UTF-8 (a folder's name may have any letters), so the console reads
rem them so; the page it had is put back after them
echo Looking at your copy of the game's files; this takes a few seconds.
for /f "tokens=2 delims=:." %%P in ('chcp') do set "PAGE=%%P"
set "HALO2_PORT_DATA_CHECK=1"
echo log.txt holds the look at the folder, not a game> "%HERE%\\log-look.txt"
"%HERE%\\@IMAGE@" > nul 2> "%HERE%\\log.txt" < nul
set "HALO2_PORT_DATA_CHECK="
@BUILD_LOOK@
"%SystemRoot%\\System32\\find.exe" "@DATA_LINE@" < "%HERE%\\log.txt" > nul
if errorlevel 1 goto drives
chcp 65001 > nul
echo What is wrong with the folder of the game's files:
"%SystemRoot%\\System32\\find.exe" "@DATA_LINE@" < "%HERE%\\log.txt"
if defined PAGE chcp %PAGE% > nul
echo.
echo The game starts all the same when you press a key, but it stays black or stops
echo where it needs what is missing. To put it right first, close this window.
if not defined RECOMPLAUNCHER pause
echo.
goto play
:drives
rem What is wrong with the folders the game writes in (no room, no right to write,
rem another copy of the game that has them) the program has said in this window
"%SystemRoot%\\System32\\find.exe" "@DRIVES_LINE@" < "%HERE%\\log.txt" > nul
if errorlevel 1 goto play
echo.
echo Read the line above first. To put that right before the game starts, close this
echo window.
if not defined RECOMPLAUNCHER pause
echo.
:play
if exist "%HERE%\\log-look.txt" del "%HERE%\\log-look.txt"
rem What is wrong with the folder has been said above, so the program shows no message
rem window for it; and with no window to open it says why and ends, with status 4
set "HALO2_PORT_DATA_SAID=1"
if not defined HALO2_PORT_WINDOW_NEEDED set "HALO2_PORT_WINDOW_NEEDED=1"
echo The game starts; its window opens in a moment. Close the game's window to end
echo it, not this text window, which belongs to the game and would end it at once.
echo In a game, press Escape first and leave by the last line of the menu that opens.
echo If no window has opened after a minute, press Ctrl+C here; if Windows then asks
echo whether to end the batch job, answer N, to read here what the game said.
echo At the game's title press Escape (start). Then the arrow keys move, Enter chooses,
echo Backspace goes back. A new profile's name is picked on the screen's own keyboard:
echo Escape there takes the name offered. @GUIDE@ has all the controls.
echo.
"%HERE%\\@IMAGE@" > "%HERE%\\output.txt" 2> "%HERE%\\log.txt"
set "STATUS=%errorlevel%"
chcp 65001 > nul
echo What the window said when it opened:
if exist "%HERE%\\window.txt" type "%HERE%\\window.txt"
if not exist "%HERE%\\window.txt" echo nothing: the game ended before its first frame.
"%SystemRoot%\\System32\\find.exe" "@DATA_LINE@" < "%HERE%\\log.txt" > nul
if errorlevel 1 goto drew
echo What is wrong with the folder of the game's files:
"%SystemRoot%\\System32\\find.exe" "@DATA_LINE@" < "%HERE%\\log.txt"
:drew
echo What drew the game:
"%SystemRoot%\\System32\\find.exe" "graphics: Vulkan backend" < "%HERE%\\log.txt"
if errorlevel 1 echo the port's own drawing, on the processor.
"%SystemRoot%\\System32\\find.exe" "graphics: Vulkan backend off" < "%HERE%\\log.txt" > nul
if not errorlevel 1 echo So no graphics card drew it: the processor did, many times slower. The graphics card's current driver, from the card's maker, brings its 32-bit Vulkan driver.
"%SystemRoot%\\System32\\find.exe" "@MUSIC_LINE@" < "%HERE%\\log.txt" > nul
if not errorlevel 1 echo The game's music was silent: this Windows has no decoder for it. An edition sold without the media player, with an N in its name, gets it with the Media Feature Pack, one of the optional features in Windows's settings.
if "%STATUS%"=="0" echo The game ended by itself.
if "%STATUS%"=="@CLOSED@" echo The game was ended by its window's close or by Ctrl+C.
set "WHY="
if "%STATUS%"=="2" "%SystemRoot%\\System32\\find.exe" "@CANNOT_RUN@" < "%HERE%\\log.txt" > nul
if "%STATUS%"=="2" if not errorlevel 1 set "WHY=1"
if defined WHY echo The game cannot run on this PC as it is now:
if defined WHY "%SystemRoot%\\System32\\find.exe" "@CANNOT_RUN@" < "%HERE%\\log.txt"
if "%STATUS%"=="2" if not defined WHY echo The game did not start: another copy of it runs with the same folder. Close that one first.
if "%STATUS%"=="2" if not defined WHY goto done
if "%STATUS%"=="4" echo The game's window could not be opened, so the game ended. The reason stands above.
if "%STATUS%"=="3" echo The game stopped at a fault: the end of "%HERE%\\log.txt" says where.
if "%STATUS%"=="3" "%SystemRoot%\\System32\\find.exe" "@CRASH_LINE@" < "%HERE%\\log.txt"
set "WORDS="
if "%STATUS%"=="-1073741515" set "WORDS=a library of Windows that it needs is missing"
if "%STATUS%"=="-1073741511" set "WORDS=this Windows is older than the game's program needs"
if "%STATUS%"=="-1073741502" set "WORDS=a library it needs could not start"
if "%STATUS%"=="-1073741790" set "WORDS=Windows or a virus scanner did not let it run"
if "%STATUS%"=="-1073741819" set "WORDS=it stopped at a fault that its own report did not catch"
if "%STATUS%"=="-1073740940" set "WORDS=its memory was damaged, by itself or by a program that puts parts of its own into others"
if "%STATUS%"=="-1073740791" set "WORDS=a library it uses, often the graphics card's driver, found a fault and stopped it"
rem 5 is Windows's word for access denied, and the program's own when the time that
rem HALO2_PORT_WINDOWS_SECONDS gives it is up
if "%STATUS%"=="5" if defined HALO2_PORT_WINDOWS_SECONDS goto timeup
if "%STATUS%"=="5" if not exist "%HERE%\\window.txt" set "WORDS=Windows or a virus scanner did not let it run"
if defined WORDS echo Windows ended the game with status %STATUS%: %WORDS%.
set "HELD="
if "%STATUS%"=="-1073741790" set "HELD=1"
if "%STATUS%"=="5" if defined WORDS set "HELD=1"
if defined HELD echo Nothing is broken. Look at the list of what the scanner held back, allow @IMAGE@
if defined HELD echo there, and start this file again. Windows's own scanner has that list in Windows
if defined HELD echo Security, Virus and threat protection, Protection history.
if defined WORDS echo Double-click check-pc.exe in this folder: it looks for the cause and says what to do.
if not defined WORDS if not defined WHY if not "%STATUS%"=="0" if not "%STATUS%"=="@CLOSED@" if not "%STATUS%"=="3" if not "%STATUS%"=="4" echo The game ended with status %STATUS%: the end of "%HERE%\\log.txt" may say why.
if not "%STATUS%"=="3" goto help
"%SystemRoot%\\System32\\find.exe" "@NOT_FOUND@" < "%HERE%\\log.txt" > nul
if errorlevel 1 goto help
echo The physics library's start-up values were not found, which every game needs:
echo put your copy of the game's executable, named @XBE@, beside the maps folder.
:help
if not "%STATUS%"=="0" if not "%STATUS%"=="@CLOSED@" echo To ask for help, double-click make-report.cmd in this folder and send report.txt,
if not "%STATUS%"=="0" if not "%STATUS%"=="@CLOSED@" echo which it makes. Do it before you play twice more; you can read the file first.
if not "%STATUS%"=="0" if not "%STATUS%"=="@CLOSED@" echo Where to send it: @HELP_PAGE@
goto done
:timeup
echo The game ended because its time was up. Nothing is broken: the setting
echo HALO2_PORT_WINDOWS_SECONDS on this PC ends every game after that many seconds, here
echo %HALO2_PORT_WINDOWS_SECONDS%. Take the setting away to play without an end.
goto done
:nodata
echo Drag the folder that holds the game's own maps folder (your copy of the game's
echo files) onto this file, or start it in a command prompt with that folder:
echo     play.cmd C:\\path\\to\\copy
set "STATUS=2"
goto done
:noimage
echo The game's program, @IMAGE@, is not beside this file.
echo If you opened this file inside a ZIP file, unpack the whole ZIP file into a folder
echo first, and start it there. If the program was here before, a virus scanner may have
echo taken it away: leave the scanner on, and look at 31 in by-hand.txt, which says what
echo to compare before you take the file back.
set "STATUS=2"
goto done
:nofolder
echo "%DATA%" is no folder: give the folder that holds the game's own maps folder.
echo A disc image has to be unpacked into a folder first. In a command prompt a name with
echo a space or one of the signs ^& ^^ , ; = stands in quotation marks.
set "STATUS=2"
goto done
:nomaps
echo There is no maps folder in "%DATA%": give the folder that holds it.
set "STATUS=2"
goto done
:itself
echo "%DATA%" is the maps folder itself: give the folder it is in.
set "STATUS=2"
goto done
:busy
echo "%HERE%\\log.txt" cannot be written: a game started from this folder still runs,
echo or the folder cannot be written to (copy it to a place of your own).
set "STATUS=2"
:done
if defined PAGE chcp %PAGE% > nul
echo.
if not defined RECOMPLAUNCHER pause
rem what stands behind a sign ^& in a dropped folder's name would be started as a
rem command after this file; this ends the command interpreter with it
if defined DROPPED exit %STATUS%
exit /b %STATUS%
'''
# what the start file does when the program beside it does not say the build's
# name (port/link/data_folder.c, PORT_BUILD_NAME)
WINDOWS_BUILD_LOOK = '''"%SystemRoot%\\System32\\find.exe" "port build: @BUILD@" < "%HERE%\\log.txt" > nul
if not errorlevel 1 goto samebuild
echo The game's program in this folder, @IMAGE@, is not the one of @BUILD@.
echo An older one may have stayed here: a virus scanner may have taken the new one away
echo while the files were unpacked (31 in by-hand.txt says what to do then). Unpack the
echo ZIP file into a new folder, and see that @IMAGE@ is in it. Your
echo profile and saves are in the folder "drives": move it there.
echo The game was not started.
set "STATUS=2"
goto done
:samebuild
'''
# the status of a Windows program ended by its window's close or Ctrl+C
# (0xC000013A, the system's own for Ctrl+C) as a batch file reads it
WINDOWS_CLOSED = 0xC000013A - (1 << 32)
# where a player's report goes (port/README.md links the same page)
HELP_PAGE = "https://github.com/kirklandsig/halo2-decompiled/issues/2316"
# what a player must know of a level's opening scene (the times are measured):
# it is in the Windows guide, and a run prints it under the controls
OPENING_SCENE = [
    "A level of the campaign begins with an opening scene. The space bar or Enter (A)",
    "skips it, Escape (start) does not, and only once the game has copied the next level",
    "into its cache: that takes from under a minute to three and a half minutes at the",
    "first start. Later starts have the copy already."]
# the first steps in the game and the way out of it, printed above that (the
# Windows guide has its own, longer)
FIRST_STEPS = [
    "At the game's title press Escape (start). Then the arrow keys move, Enter chooses and",
    "Backspace goes back. A new profile's name is picked on the screen's own keyboard, not",
    "typed; Escape there takes the name offered. To leave a game press Escape and take the",
    "last line of the menu that opens. The main menu has no line that ends the program:",
    "close the window there."]
WINDOWS_GUIDE_TEXT = '''The game in a window on this PC
==============================

This folder was made by the port's port/window/demo.py. It holds none of the
game's data: you need your own copy of the game's files, one folder with these
three from your disc side by side:

    maps          the folder with the game's maps and its fonts, whole
    @XBE@   the game's executable
    bink          the folder with the game's films

The game only reads them.

1. Start check-pc.exe first, with a double click. It says in about half a minute
what this PC lacks for the game and what to do about it, and leaves the same in
pc-check.txt beside it, the one file it leaves. It begins no game: it starts the
game's program only to see that this PC lets it start. Drag the folder of your
copy (the one the maps folder is in) onto it, and it looks at that too.

If this folder came as a ZIP file, unpack the whole file into a folder of your
own before that; nothing here runs from inside it. A folder that is not synced to
the net is best (the game writes up to 1.5 GB beside play.cmd). If Windows asks
before a first start, "More info" and "Run anyway" start the program.

If a virus scanner takes the program away: this is a new program that few PCs
have, so a scanner may guess. Leave the scanner on. Before you take anything back
from its list, compare the ZIP file with the release page. In a command prompt

    certutil -hashfile "%USERPROFILE%\\Downloads\\NAME.zip" SHA256

shows its checksum (give the file's own name and place). If the release page has
another one, or none, delete the ZIP file and this folder. If it is the same, the
file is the one that was put there; that is no promise that it is safe, and the
choice is yours. The list is in Windows Security, under Protection history.

2. To play: drag the folder of your copy onto play.cmd. (Or put these files
beside the maps folder and start play.cmd with a double click; or, in a command
prompt, play.cmd C:\\path\\to\\copy.) A text window opens first and looks at your
copy for a few seconds, then the game's. At the game's title press Escape
(start); then the arrow keys move, Enter chooses and Backspace goes back. A new
profile's name is picked on the screen's own keyboard, not typed; Escape there
takes the name offered.

@OPENING@

3. To leave: in a game press Escape, go down to the last line of the menu that
opens and press Enter. The game asks once more, with the way back chosen: up,
then Enter. After a game on a split screen its results come first, then its
lobby: Backspace goes back from each until the main menu is there. That menu has
no line that ends the program: close the game's own window there. Do not close
the text window while the game runs: it belongs to the game, which would end at
once, wherever it is.

Without @XBE@ the menus work, and the game stops as a level begins, in the
campaign and on a split screen.

@FILMS@

The game's profile, settings, saved games and its cache of the maps are kept
in the folder "drives" beside play.cmd (up to about 1.5 GB). Delete that
folder to start from nothing. You can move this whole folder elsewhere, and the
game goes on as it was. If you unpack a newer version of the port into another
folder, move "drives" from here beside the new play.cmd first: without it the
new one has no profile and no saved games.

The picture: the port is a 32-bit program and draws with the graphics card
through its Vulkan driver, which the card's current driver from its maker
brings. play.cmd says before the game when there is none, and after it which
card drew. Without one the processor draws, many times slower.

@SOUND@

The game's music needs a decoder that comes with Windows. The editions sold
without the media player (an N in their name) lack it, and the music is silent
there, the other sounds are not: add the Media Feature Pack, one of the optional
features in Windows's settings. play.cmd says so after the game.

The controls (the keyboard and mouse stand for player one's gamepad; the first
gamepad plugged into the PC is player two's, and a fourth gamepad is player
one's, with the keyboard):

@CONTROLS@

play.cmd looks at your copy of the game's files first and says in the text
window what is wrong with it, when something is (a file missing, one a copy
left half done, the files of another build of the game). It says so again
when the game has ended. It also says when the game cannot write beside
play.cmd, or when the disk has too little room.

After the game the text window says how it ended, and what to do when something
went wrong. "Status 5" means that the game was not allowed to start: Windows or a
virus scanner held it back. Nothing is broken. Look at the list of what the
scanner held back (Windows's own has it in Windows Security, Virus and threat
protection, Protection history), allow @IMAGE@ there, and start play.cmd
again. (Only on a PC where HALO2_PORT_WINDOWS_SECONDS is set does it mean
something else: the time that setting gives the game was up.)

Settings: this is the original game as it was, so its own settings are in its own
menus, as on the console. What only a PC needs is in settings.txt, which the
first game makes in the folder "drives" beside play.cmd: a window or the full
screen, which graphics card draws, which sound device plays, the headset, the
gamepads and keys, and the log. Open it in a text editor; it says what each line
does. It counts from the next start. The game speaks the language Windows does,
where it has it.

If something goes wrong, double-click make-report.cmd. In about half a minute it
makes report.txt beside play.cmd, the one file to send when you ask for help:
which build this is, the settings you changed, what the last two games said and
what check-pc.exe finds. Your name, the PC's name, your own folders, network
addresses and serial numbers are taken out of it, and nothing in it comes from
the game's files. Open it and read it before you send it.

To send it, open the testers' page,

    @HELP_PAGE@

write in a few words what you did and what happened, and drop report.txt onto the
box you write in. You need an account there, which is free, and everybody can
read what you send. Make the report before you play twice more: it holds what the
last two games said.

What the game said is in log.txt beside play.cmd, and what the game before it
said in log-before.txt. Those two can hold the names of folders on this PC. One
line there looks like a fault and is none: "a fixed place of the program was
taken as it started". Something else had put itself where the game needs its
memory, so the game started again by itself and got it.
'''
# README.md, "Which graphics card draws": the program that
# lists the graphics devices a 32-bit program gets, how it is built (the
# port's clang command for the 32-bit Linux host), where, how long it may
# take (it loads the host's drivers), and the graphics device's own setting
# that names a device by a part of its name
# (port/graphics/graphics_vulkan.c, port_vulkan_pick)
CARD_SOURCES = ("port/window/host/vulkan_devices.c", "port/graphics/vulkan_api.h")
CARD_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-msse2", "-mfpmath=sse", "-w"]
CARD_FOLDER = ROOT / "build" / "port" / "window-check"
CARD_SECONDS = 30
CARD_SETTING = "HALO2_PORT_VULKAN_DEVICE"
CARD_OWN, CARD_SOFTWARE = 2, 4
CARD_KINDS = {1: "a graphics card in the processor's package", CARD_OWN: "a graphics card",
              3: "a virtual machine's graphics card", CARD_SOFTWARE: "a software driver: the processor draws"}
# the host's graphics cards as its kernel lists them: the makers with a
# Vulkan driver of their own, and which driver (the open-source Mesa
# drivers, or NVIDIA's own)
PCI_DEVICES = "/sys/bus/pci/devices"
CARD_MAKERS = {"0x10de": "NVIDIA", "0x1002": "AMD", "0x8086": "Intel"}
NVIDIA_VERSION = "/sys/module/nvidia/version"
NVIDIA_LIBRARY = "libGLX_nvidia.so.0"
# the drivers' manifests, which the Vulkan loader reads: a JSON file each,
# naming the driver's library
DRIVER_FOLDERS = ("/etc/vulkan/icd.d", "/usr/local/etc/vulkan/icd.d", "/usr/local/share/vulkan/icd.d",
                  "/usr/share/vulkan/icd.d")
# what a player does without the driver's 32-bit form (one for each of the
# two families of drivers, and one for a host with no loader)
CARD_ADVICE = {
    "mesa": [
        "  on Debian and Ubuntu: sudo dpkg --add-architecture i386; sudo apt update; sudo apt install "
        "mesa-vulkan-drivers:i386 libvulkan1:i386",
        "  on Fedora: sudo dnf install mesa-vulkan-drivers.i686 vulkan-loader.i686",
        "  on Arch (its multilib packages): lib32-vulkan-icd-loader with lib32-vulkan-radeon (AMD) or "
        "lib32-vulkan-intel (Intel)",
        "  elsewhere: the 32-bit (i386 or i686) package of the Mesa Vulkan drivers and of the Vulkan loader"],
    "nvidia": [
        "  on Ubuntu: sudo dpkg --add-architecture i386; sudo apt update; sudo apt install libnvidia-gl-NNN:i386 "
        "libvulkan1:i386 (NNN: the installed driver's number)",
        "  on Debian: sudo dpkg --add-architecture i386; sudo apt update; sudo apt install nvidia-vulkan-icd:i386 "
        "libvulkan1:i386",
        "  on Fedora: sudo dnf install libGLX_nvidia.so.0 vulkan-loader.i686 (a library's file name alone names its "
        "32-bit package there)",
        "  on Arch (its multilib packages): lib32-nvidia-utils lib32-vulkan-icd-loader",
        "  elsewhere: the 32-bit form of the NVIDIA driver's libraries, of the same version as the driver"],
}
# the graphics device's own line on it, in a run's log
CARD_LINE_RE = re.compile(r"^graphics: Vulkan backend (on|off)\b.*$", re.M)
# the game's own lines on what is wrong with the data's folder, in a run's
# log (port/link/data_folder.c); the start file of a Windows PC looks for
# the same words
DATA_LINE = "port link: game data: "
# the last line of a crash's report, its reason in words
# (port/runtime/windows/start.c), and the words of each line that says the
# game's fixed places in memory cannot be had on this PC
# (port/runtime/memory.c; exit status 2)
CRASH_LINE = "port windows: the program crashed"
CANNOT_RUN = "the game cannot run"
# the game's own lines on its music when this PC has no decoder for it, or
# one that does not take it (port/sound/music.c: "the game's music is
# silent: ..." and "..., the music is silent")
MUSIC_LINE = "music is silent"
# the game's own lines on what is wrong with the folders it writes in, or
# with a disk that fails while it runs (port/runtime/drives.c)
DRIVES_LINE = "port runtime: drives: "
# the sound's host outputs (port/sound/output.c's table, and auto: the
# first of them that opens); pulse and alsa on Linux, windows in the
# Windows image
SOUND_OUTPUTS = ("auto", "pulse", "alsa", "windows")
# the word for no sound in HALO2_PORT_SOUND_OUTPUT, where unset would not do: a
# Windows PC's start file, which turns the sound on where the setting is unset
SOUND_OFF = "off"
# the sound's queue in milliseconds when the tree's own limits cannot be
# read (port/sound/host_output.c), and the most demo.py asks for by default
QUEUE_LIMITS = (10, 2000)
QUEUE_DEFAULT_MOST = 2000
# the sound device's own clock (port/sound/mixer.c):
# while a host output plays, the device renders every 10 ms whatever the
# game's frame time, so the queue need only cover the host's own hold-ups;
# the first level on a busy host went through 1000 ms with no
# gap (200 ms: 246 short ones). Without the clock the game hands its sound
# over once a frame, and the queue must outlast its longest frame: 2000 ms.
# The setting at 0 turns the clock off
SOUND_CLOCK_SETTING = "HALO2_PORT_SOUND_TICK_MS"
QUEUE_DEFAULT_CLOCK = 1000
# the host output's own default queue measured for the whole game: where port/sound/host_output.c names it, a run leaves
# HALO2_PORT_SOUND_QUEUE_MS unset and the output takes its default (200 ms
# there: on Linux 1,500 s and twice 1,800 s of the first level with no dry
# spell). The Windows image takes it too: its one dry spell of a
# millisecond or two in 1,500 s under Wine came from the test's stand-in
# device running fast, and with that fixed it ran
# the level 1,500 s through the default with none
WHOLE_GAME_QUEUE_RE = re.compile(r"\bwhole_game_queue_ms\b")
WHOLE_GAME_DEFAULT_RE = re.compile(r"\bdefault_queue_ms\s*=\s*(\d+)")
# the window's ways to draw (window_library.c, HALO2_PORT_WINDOW_RENDERER)
RENDERERS = ("auto", "accelerated", "software", "surface")
# the picture's filters (window_draw.c, HALO2_PORT_WINDOW_FILTER)
FILTERS = ("nearest", "linear", "sharp")
# the window library's video drivers that show nothing anywhere
SILENT_DRIVERS = ("dummy", "offscreen")
# how long a run goes on without --seconds: a game that is played until its
# player ends it (the link asks for a number, so a day); one that nobody
# sees an hour, so that a forgotten one ends
PLAYED_SECONDS, UNSEEN_SECONDS = 86400.0, 3600.0
DISPLAY_NAMES = ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET")
# the window's own keys, after the gamepad's (they never reach the game)
WINDOW_KEYS = [
    ("F11, Alt+Enter", "none", "full screen on and off (drag the window's edges to resize it)"),
]

# the link's stand-ins for the game source's open questions on the way into
# the first campaign level (port/link/stand_ins.cpp, one block a name),
# passed with --stand-in while the tree's file offers them: the name and
# what it stands in for
STAND_INS = [("g_484b38", "stop 8, the physics solver's scratch block")]
STAND_INS_FILE = "port/link/stand_ins.cpp"
STAND_IN_RE = re.compile(r"^\s*#\s*if(?:def\s+|\s+defined\s*\(?\s*)PORT_LINK_STAND_IN_(\w+)", re.M)
# the game source's own answer to a stand-in's question: a start-up
# registration whose record holds the global's address (the kind
# src/havok_service_registration.cpp links into the physics library's list of services:
# a create function, the next record, the global the made object is kept
# in), found by the global's address taken in a game file (src/*.cpp,
# include/*.h), comments and strings left out. The registration makes its
# object only into an empty global, and the link's stand-in fills the
# global before the game's main runs, so with both the stand-in would take
# the place of the game's own block: demo.py then leaves the stand-in out.
GAME_SOURCE = (("src", "*.cpp"), ("include", "*.h"))
SOURCE_TOKENS_RE = re.compile(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|//[^\n]*|/\*.*?\*/', re.S)
# the physics library's start-up values: the loader in port/library reads
# them from the player's executable, named by HALO2_PORT_XBE or found at
# the root of the data folder under this name
XBE_NAME = "default.xbe"
XBE_SETTING = "HALO2_PORT_XBE"
# how a run ended, in the link's own words: the first line of its run.txt
# holds the run's notes with "; " between them, and one of them says it
# (port/link.py: a fault or a missing function, a signal, the time limit,
# Ctrl+C, an exit status)
RUN_END_RE = re.compile(r"^the run (?:stopped|ended|was interrupted|was still going)\b")
# a time limit's or an interrupt's note goes on with where the game was at
# that moment ("...: at the time limit it was in ...") or with "(stopped;
# run.log)": the words before that are kept
RUN_STILL_RE = re.compile(r"^the run was (?:still going|interrupted \(Ctrl\+C\)) after [\d.]+ s")
RUN_FAULT_RE = re.compile(r"^the run stopped at signal %d\b" % signal.SIGSEGV)
# a link that writes it says the same in a row of run.txt of its own,
# whatever the kind: "ended", the kind (a fault, a missing function, a
# signal, the time limit, an interrupt, an exit) and the note's words; and
# after the time limit or Ctrl+C an "end" row: how the game ended after
# the signal (through its exit-time functions, at once, or killed)
ENDED_ROW, AFTER_ROW = "ended", "end"
# the lines of a run's log that go with its end: the loader's when it did
# not find the start-up values (port/library), the window's when it was
# closed (window.c)
VALUES_NOT_FOUND = "start-up values were not found"
WINDOW_CLOSED = "port window: the window was closed"
# the window's lines of counts (window_counts.c): the totals
# with the frames a second since the line before, and the frame's own line
COUNTS_RE = re.compile(r"^port window: (\d+) frames shown \(([\d.]+) a second over the last (\d+)\)")
FRAME_RE = re.compile(r"^port window: frame (\d+), ([\d.]+) s after the window opened: (\d+) x (\d+), "
                      r"(\d+) of (\d+) pixels not black, checksum ([0-9a-f]{8})$")
# the most rows of the frames' table: the first and the last of a longer run
FRAME_ROWS_FIRST, FRAME_ROWS_LAST = 20, 40
# the link keeps the last characters of each of a run's streams in
# run.log, and writes a longer stream whole beside it, naming the file in
# that stream's heading (port/link.py, write_run_log): "(its last N
# characters; the whole of it in run-stderr.txt)". A long run's window
# lines, its opening line and the first level's lines are then only whole
# there
WHOLE_STREAM_RE = re.compile(r"its last (\d+) characters; the whole of it in (run-std(?:out|err)\.txt)")
# the Windows program's log (port/link.py, windows_run): windows/run.log
# keeps the last characters of each of the program's streams under
# headings that do not say so, and the run's folder beside it keeps each
# stream whole as the program wrote it (with the system's carriage
# returns, which reading it as text turns into plain line ends, as the
# link's own reading of it does). Each stream: its heading in the log,
# what follows its kept part there, and its file in the run's folder
WINDOWS_RUN_FOLDER = "run"
WINDOWS_STREAMS = (("--- standard output\n", "\n--- standard error\n", "stdout.txt"),
                   ("\n--- standard error\n", "\n\n--- Wine's own standard error\n", "stderr.txt"))
# a run's stretches: rows in a row that are black, the same picture as the
# row before, or changing pictures (the most listed: the first and the last
# of a longer run); and the file beside the run's log that keeps the whole
# table, a row for every line of counts
STRETCH_BLACK, STRETCH_SAME, STRETCH_CHANGING = "black", "the same picture", "changing pictures"
STRETCH_ROWS_FIRST, STRETCH_ROWS_LAST = 20, 20
# a stretch of changing pictures ends where the share of pixels not black
# moves by more than this many points from the row before: the menus'
# full picture, the load's screen and the opening's letterbox are then
# stretches of their own
STRETCH_SHARE_STEP = 10.0
FRAMES_FILE = "frames.tsv"


def queue_limits(root):
    """the least and the most milliseconds the tree's sound takes for its
    queue (HALO2_PORT_SOUND_QUEUE_MS; port/sound/host_output.c clamps
    other values to them), or QUEUE_LIMITS when the file cannot be read"""
    try:
        text = (root / "port" / "sound" / "host_output.c").read_text(errors="replace")
    except OSError:
        return QUEUE_LIMITS
    least = re.search(r"\bleast_queue_ms\s*=\s*(\d+)", text)
    most = re.search(r"\bmost_queue_ms\s*=\s*(\d+)", text)
    if not least or not most or int(least.group(1)) > int(most.group(1)):
        return QUEUE_LIMITS
    return int(least.group(1)), int(most.group(1))


def output_default_queue(root):
    """the host output's own default queue where the tree's sound says it
    is measured for the whole game (WHOLE_GAME_QUEUE_RE in
    port/sound/host_output.c): its milliseconds (default_queue_ms), 0 when
    the name is there but the number cannot be read; None in a tree whose
    sound does not name it (demo.py then sets the queue itself)"""
    try:
        text = (root / "port" / "sound" / "host_output.c").read_text(errors="replace")
    except OSError:
        return None
    if not WHOLE_GAME_QUEUE_RE.search(text):
        return None
    number = WHOLE_GAME_DEFAULT_RE.search(text)
    return int(number.group(1)) if number else 0


def sound_clock(root, environment):
    """whether the tree's sound device renders on its own clock while a
    host output plays (port/sound/mixer.c reads SOUND_CLOCK_SETTING), and
    the environment does not turn it off (the setting at 0)"""
    try:
        text = (root / "port" / "sound" / "mixer.c").read_text(errors="replace")
    except OSError:
        return False
    return SOUND_CLOCK_SETTING in text and environment.get(SOUND_CLOCK_SETTING, "").strip() != "0"


def sound_asked(args, environment):
    """the sound's output for the run, or None for a silent one: --sound's;
    none with --no-sound, nor in a check that shows nothing; else the
    environment's own, but for a folder for another PC; else auto, since the
    console was never silent"""
    if args.sound or args.no_sound or args.driver in SILENT_DRIVERS:
        return args.sound
    wanted = "" if args.windows_folder is not None else environment.get("HALO2_PORT_SOUND_OUTPUT", "").strip()
    return None if wanted == SOUND_OFF else wanted or "auto"


def sound_settings(output, queue, environment, limits, clock=False, whole_game=None):
    """the sound's settings for the run, or an error's text: off (output
    None) sets nothing; else the output named and the queue (--sound-queue,
    else the environment's HALO2_PORT_SOUND_QUEUE_MS, else none where the
    tree's output has a default measured for the whole game (whole_game,
    output_default_queue's reading, not None), for every output and for
    the Windows image as for the Linux one, else the most the tree takes
    up to QUEUE_DEFAULT_CLOCK with the device's own clock, up to
    QUEUE_DEFAULT_MOST without it)"""
    if output is None:
        return {}
    if queue is None and not environment.get("HALO2_PORT_SOUND_QUEUE_MS") and whole_game is not None:
        return {"HALO2_PORT_SOUND_OUTPUT": output}
    if queue is None:
        queue = environment.get("HALO2_PORT_SOUND_QUEUE_MS") or \
            str(min(limits[1], QUEUE_DEFAULT_CLOCK if clock else QUEUE_DEFAULT_MOST))
    if not queue.isdigit() or not limits[0] <= int(queue) <= limits[1]:
        return "the sound's queue (--sound-queue, or HALO2_PORT_SOUND_QUEUE_MS) is a whole number of milliseconds " \
               "from %d to %d (this tree's sound, port/sound/host_output.c), not %s" % (limits[0], limits[1], queue)
    return {"HALO2_PORT_SOUND_OUTPUT": output, "HALO2_PORT_SOUND_QUEUE_MS": str(int(queue))}


def log_text(log, began=0.0):
    """a run's log for demo.py's reading: (its text, the files read
    whole). The link's run.log, with each stream it cut put back whole from
    the file its heading names (WHOLE_STREAM_RE), when that file was
    written since the run began; a stream whose file is older, missing or
    does not end with the part run.log kept stays cut. The Windows
    program's log the same way, each stream from its file in the run's
    folder beside the log (WINDOWS_STREAMS), when that is longer than the
    part the log kept and ends with it. Read as single bytes, as the link
    writes them"""
    text = log.read_text(encoding="latin-1")
    read = []
    for keep, name in WHOLE_STREAM_RE.findall(text):
        whole_file = log.with_name(name)
        try:
            if whole_file.stat().st_mtime < began:
                continue
            whole = whole_file.read_text(encoding="latin-1")
        except OSError:
            continue
        tail = whole[-int(keep):]
        if len(whole) > int(keep) and tail and text.count(tail) == 1:
            text = text.replace(tail, whole, 1)
            read.append(whole_file)
    folder = log.with_name(WINDOWS_RUN_FOLDER)
    for heading, after, name in WINDOWS_STREAMS if folder.is_dir() else ():
        start = text.find(heading)
        if start < 0:
            continue
        start += len(heading)
        end = text.find(after, start)
        if end < 0:
            if heading != WINDOWS_STREAMS[-1][0]:
                continue
            # the last stream: the log's own last line ends it
            end = len(text) - 1 if text.endswith("\n") else len(text)
        kept = text[start:end]
        whole_file = folder / name
        try:
            if whole_file.stat().st_mtime < began:
                continue
            whole = whole_file.read_text(encoding="latin-1")
        except OSError:
            continue
        if kept and len(whole) > len(kept) and whole.endswith(kept):
            text = text[:start] + whole + text[end:]
            read.append(whole_file)
    return text, read


def run_lines(text):
    """the window's lines and the sound's in a run's log: the window's
    first four and last four (the frames' own lines apart: frame_rows
    takes those), and every line of the sound's"""
    lines = text.splitlines()
    window = [line for line in lines if line.startswith("port window: ") and not FRAME_RE.match(line)]
    sound = [line for line in lines if line.startswith("sound: ")]
    return window[:4] + (["..."] if len(window) > 8 else []) + window[4:][-4:], sound


def frame_rows(text):
    """the frames the window's lines of counts tell, in a run's log:
    [(frame, seconds since the window opened, frames a second since the
    line before or None, width, height, pixels not black, checksum)]; the
    rate comes from the counts line of the same frame"""
    rates, rows = {}, []
    for line in text.splitlines():
        counts = COUNTS_RE.match(line)
        if counts:
            rates[int(counts.group(1))] = float(counts.group(2))
            continue
        frame = FRAME_RE.match(line)
        if frame:
            number = int(frame.group(1))
            rows.append((number, float(frame.group(2)), rates.get(number), int(frame.group(3)), int(frame.group(4)),
                         int(frame.group(5)), frame.group(7)))
    return rows


def frame_table(rows, whole=False):
    """the frames' table for a person: a heading and a row a frame, the
    first FRAME_ROWS_FIRST and the last FRAME_ROWS_LAST of a longer run
    (every row when whole).
    A row says when the frame is black, and when it is the same picture
    as the row before (the same checksum: nothing moved, or the game
    stood still)"""
    if not rows:
        return []
    lines = ["%7s  %9s  %9s  %-17s  %s" % ("frame", "seconds", "a second", "not black", "checksum")]
    before = None
    made = []
    for number, seconds, rate, width, height, lit, checksum in rows:
        note = "  black" if lit == 0 else "  the same picture as the row before" if checksum == before else ""
        made.append("%7d  %9.2f  %9s  %-17s  %s%s" % (
            number, seconds, "%.2f" % rate if rate is not None else "-", "%d of %d" % (lit, width * height),
            checksum, note))
        before = checksum
    if not whole and len(made) > FRAME_ROWS_FIRST + FRAME_ROWS_LAST:
        made = made[:FRAME_ROWS_FIRST] + ["  ... (%d rows left out)" % (len(made) - FRAME_ROWS_FIRST - FRAME_ROWS_LAST)] + \
            made[-FRAME_ROWS_LAST:]
    return lines + made


def row_kind(row, before):
    """what a row of the frames' table shows: black (no pixel lit), the
    same picture as the row before (its checksum), or a changing picture"""
    if row[5] == 0:
        return STRETCH_BLACK
    if before is not None and before[6] == row[6]:
        return STRETCH_SAME
    return STRETCH_CHANGING


def row_share(row):
    """a row's share of pixels not black, in percent"""
    return 100.0 * row[5] / (row[3] * row[4]) if row[3] * row[4] else 0.0


def frame_stretches(rows):
    """a run's stretches by the rows of its frames' table: rows in a row of
    one kind (row_kind), a stretch of changing pictures also ending where
    the share of pixels not black moves by more than STRETCH_SHARE_STEP
    points from the row before. [(kind, the first row, the last row, how
    many rows, the frames a second over the stretch, the least and the
    most share of its frames' pixels not black in percent)]; the rate runs
    from the row before the stretch (for the first, from the window's
    opening: frame 0 at 0 s) to the stretch's last row, None over no
    time"""
    runs = []
    for i, row in enumerate(rows):
        kind = row_kind(row, rows[i - 1] if i else None)
        if runs and runs[-1][0] == kind and not (
                kind == STRETCH_CHANGING and abs(row_share(row) - row_share(rows[i - 1])) > STRETCH_SHARE_STEP):
            runs[-1][2] = i
        else:
            runs.append([kind, i, i])
    stretches = []
    for kind, first, last in runs:
        frame, seconds = (rows[first - 1][0], rows[first - 1][1]) if first else (0, 0.0)
        span = rows[last][1] - seconds
        rate = (rows[last][0] - frame) / span if span > 0 else None
        shares = [row_share(row) for row in rows[first:last + 1]]
        stretches.append((kind, rows[first], rows[last], last - first + 1, rate, min(shares), max(shares)))
    return stretches


def share_text(share):
    """a share of pixels not black, in percent, to a tenth: "0" for none,
    and a share that rounds to none but is not, "<0.1" (a few pixels)"""
    return "0" if share == 0 else "<0.1" if share < 0.05 else "%.1f" % share


def stretch_table(rows):
    """the stretches' table for a person: a heading and a line a stretch
    (its frames and seconds, first to last, its rows, its frames a second,
    the share of pixels not black, what it shows), the first
    STRETCH_ROWS_FIRST and the last STRETCH_ROWS_LAST of a longer run"""
    stretches = frame_stretches(rows)
    if not stretches:
        return []
    lines = ["%-19s  %-21s  %5s  %8s  %-16s  %s" % ("frames", "seconds", "rows", "a second", "not black", "what")]
    made = []
    for kind, first, last, count, rate, least, most in stretches:
        frames = "%d" % first[0] if count == 1 else "%d to %d" % (first[0], last[0])
        seconds = "%.2f" % first[1] if count == 1 else "%.2f to %.2f" % (first[1], last[1])
        share = "%s %%" % share_text(least) if share_text(least) == share_text(most) else \
            "%s to %s %%" % (share_text(least), share_text(most))
        made.append("%-19s  %-21s  %5d  %8s  %-16s  %s" % (frames, seconds, count,
                                                          "%.2f" % rate if rate is not None else "-", share, kind))
    if len(made) > STRETCH_ROWS_FIRST + STRETCH_ROWS_LAST:
        made = made[:STRETCH_ROWS_FIRST] + ["  ... (%d stretches left out)" % (
            len(made) - STRETCH_ROWS_FIRST - STRETCH_ROWS_LAST)] + made[-STRETCH_ROWS_LAST:]
    return lines + made


def frames_file_text(rows):
    """the whole frames' table as tab-separated text, a heading and a row
    for every line of counts: the frame, the seconds since the window
    opened, the frames a second since the line before (empty when the
    counts line is missing), the frame's width and height, its pixels not
    black, its checksum and what it shows (row_kind)"""
    lines = ["frame\tseconds\ta second\twidth\theight\tnot black\tchecksum\twhat"]
    for i, row in enumerate(rows):
        number, seconds, rate, width, height, lit, checksum = row
        lines.append("%d\t%.2f\t%s\t%d\t%d\t%d\t%s\t%s" % (
            number, seconds, "%.2f" % rate if rate is not None else "", width, height, lit, checksum,
            row_kind(row, rows[i - 1] if i else None)))
    return "\n".join(lines) + "\n"


def level_lines(text):
    """the first level's lines in a run's log: each stand-in the link gave
    (port/link/stand_ins.cpp's "port link: stand-in: " lines) and the
    loader's word on the physics library's start-up values (it says when
    they were not found)"""
    return [line for line in text.splitlines()
            if line.startswith("port link: stand-in: ") or "start-up values" in line.lower()]


def run_logs(out, began):
    """the logs of this run in the link's output folder: the run's own
    (run.log) and, with the link's --windows, the Windows program's
    (windows/run.log); a log older than the run's start is an earlier
    run's and left out"""
    logs = [out / "run.log", out / "windows" / "run.log"]
    return [log for log in logs if log.is_file() and log.stat().st_mtime >= began]


def run_reports(out, began):
    """the link's reports of this run in its output folder: the run's own
    (run.txt) and, with the link's --windows, the Windows program's
    (windows/run.txt), each only when written since the run began"""
    reports = [out / "run.txt", out / "windows" / "run.txt"]
    return [report for report in reports if report.is_file() and report.stat().st_mtime >= began]


def run_end(text):
    """how the run ended, from the link's run.txt: its "ended" row's note
    where it has one (the whole note: a refusal of the runtime's after a
    signal, say), else the note of its first line that says it; a time
    limit's or an interrupt's cut before where the game was at that
    moment, with the "end" row's words on how the game then ended. From
    the Windows program's run.txt, its status row. None when the file
    does not say"""
    lines = text.splitlines()
    rows = [line.split("\t") for line in lines[1:]]
    notes = [fields[2] for fields in rows if fields[0] == ENDED_ROW and len(fields) >= 3 and fields[1] and
             fields[2].strip()]
    notes += [note for note in (lines[0].split("; ") if lines else []) if RUN_END_RE.match(note)]
    if notes:
        note = notes[0]
        still = RUN_STILL_RE.match(note)
        if not still:
            return note
        after = [fields[2] for fields in rows if fields[0] == AFTER_ROW and len(fields) >= 3 and fields[2].strip()]
        return still.group(0) + ("; " + after[0] if after else "")
    for line in lines:
        fields = line.split("\t")
        if fields[0] == "status" and len(fields) >= 3 and fields[1]:
            return "the Windows program ended with status %s: %s" % (fields[1], fields[2])
    return None


def run_end_lines(end, log):
    """what demo.py says of a run's end: the link's note (run_end), and
    what the run's log adds to it. A memory fault after the loader's word
    that the physics library's start-up values were not found: the first
    level's first physics step ends a run so (stop 9), and --xbe answers
    it (said as a condition: the fault's place is the link's to name).
    The interrupt signal after the window's word that it was closed: that
    is the close's own end. The time limit: --seconds sets it"""
    if not end:
        return []
    lines = [end]
    if RUN_FAULT_RE.match(end) and VALUES_NOT_FOUND in log.lower():
        lines.append("the physics library's start-up values were not found in this run. If the stop came as the "
                     "first level began (a read through a null pointer in the physics solver), it is the level's "
                     "first physics step, which needs them (stop 9): --xbe FILE names your copy of the game's "
                     "executable, from which the port reads them")
    elif end.startswith("the run ended by signal %d " % signal.SIGINT) and WINDOW_CLOSED in log:
        lines.append("the window was closed: the close ends the game by the interrupt signal")
    elif end.startswith("the run was still going"):
        lines.append("the run's time limit (--seconds) ended it")
    return lines


def print_frames(logs):
    """--frames: the frames' table, every row, and the stretches of each
    earlier run's log named. 0 when each log could be read and had lines
    of counts; 1 when one had none; 2 when one could not be read"""
    status = 0
    for name in logs:
        try:
            text, read = log_text(pathlib.Path(name))
        except OSError as e:
            print("demo.py: %s: %s" % (name, e.strerror), file=sys.stderr)
            status = 2
            continue
        rows = frame_rows(text)
        print("the frames of %s:" % name)
        for whole in read:
            print("  (its stream read whole from %s: the log keeps only its last part)" % whole)
        if not rows:
            print("  none: no line of counts with its frame's line (the window's HALO2_PORT_WINDOW_COUNTS)")
            status = max(status, 1)
            continue
        print("\n".join("  " + line for line in frame_table(rows, whole=True)))
        print("its stretches:")
        print("\n".join("  " + line for line in stretch_table(rows)))
    return status


# what the game's own words on the screen are about: it knows only a gamepad
HINTS_BY_BUTTON = ["(The game's hints show the gamepad's buttons: to hold X, hold E; to hold Y, hold 1. With",
                   "a weapon in each hand, 1 pressed for a moment puts the left one down.)"]
# the letters above are a US keyboard's, and the window goes by a key's place
KEYS_BY_PLACE = ["(The keys go by their place on a US keyboard, whatever yours has printed on them: on a",
                 "French one W, A, Q and Z are the keys marked Z, Q, A and W; on a German one Z is the",
                 "key marked Y.)"]


def controls_table():
    rows = [CONTROLS_HEAD] + [(keys, element, does) for keys, _, element, does in CONTROLS] + WINDOW_KEYS
    wide = [max(len(row[column]) for row in rows) for column in (0, 1)]
    lines = ["%-*s  %-*s  %s" % (wide[0], keys, wide[1], element, does) for keys, element, does in rows]
    return lines + HINTS_BY_BUTTON + KEYS_BY_PLACE


def device_hands_frames(root):
    """whether the graphics device in this tree calls the window itself"""
    return any("port_window_present" in p.read_text(errors="replace")
               for p in sorted((root / "port" / "graphics").glob("*.c")))


def stand_ins(root):
    """the stand-ins of STAND_INS that the tree's port/link/stand_ins.cpp
    offers, [(name, what it stands in for)]; none when the file is not
    there (the link would refuse a name it does not offer)"""
    try:
        offered = STAND_IN_RE.findall((root / STAND_INS_FILE).read_text(errors="replace"))
    except OSError:
        return []
    return [(name, why) for name, why in STAND_INS if name in offered]


def code_only(text):
    """the text with its comments and its string and character literals
    blanked (each newline kept, so line numbers stay)"""
    return SOURCE_TOKENS_RE.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)


def own_answers(root):
    """the globals of STAND_INS that the tree's game source fills itself,
    {name: "file:line" of the first place it takes the global's address}:
    a start-up registration holds the address (&g_name, not &&, nor the
    address of a field reached through it, &g_name->field)"""
    names = [name for name, _ in STAND_INS]
    pattern = re.compile(r"(?<![&\w])&\s*(?:::\s*)?(%s)\b(?!\s*(?:->|\.|\[|\())" % "|".join(map(re.escape, names)))
    found = {}
    for folder, glob in GAME_SOURCE:
        for path in sorted((root / folder).glob(glob)):
            try:
                data = path.read_bytes()
            except OSError:
                continue
            if not any(name.encode() in data for name in names):
                continue
            text = code_only(data.decode("latin-1"))
            for m in pattern.finditer(text):
                found.setdefault(m.group(1), "%s/%s:%d" % (folder, path.name, text.count("\n", 0, m.start()) + 1))
    return found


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
    if args.graphics == "vulkan":
        settings["HALO2_PORT_GRAPHICS"] = "vulkan"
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
    """the link's options for how the program is built: optimised
    (OPTIMISED), or none with --unoptimised"""
    return [] if args.unoptimised else list(OPTIMISED)


def players_options(args):
    """the link's options for a player's start (port/link.py): a
    compile for each processor, no list of the loops after the run (10 to
    20 s at a first start), and short lines with the report's place in
    place of the report. An option given after -- counts instead, and
    whoever gives one is shown the whole report"""
    given = [word.split("=", 1)[0] for word in args.link]
    return ["--jobs", "0"] + ([] if "--loops" in given else ["--no-loops"]) + ([] if given else ["--short"])


def build_said(args):
    """the same in words, for the start's lines; an option of the two
    given after -- is named, since it is the one that counts"""
    given = [word for word in args.link if word.split("=", 1)[0] in OPTIMISED[::2]]
    return ("unoptimised (--unoptimised)" if args.unoptimised else
            "optimised, the game's files and the port's own (--unoptimised for the other)") + \
        ("; %s given after -- counts" % ", ".join(given) if given else "")


def windows_texts(settings, build=None, films=False):
    """the start file's and the guide's text for a Windows PC, with the
    settings given (each set only where the PC's environment has none), the
    lines' ends as Windows writes them; BUILD is the build's name, which the
    start file says and looks for in the program's first lines. films: the
    films' decoder is in the folder"""
    # a name this file chose, and not the player, goes behind the player's
    # settings file (port/runtime/settings.c reads the list)
    lines = ["if not defined %s set \"HALO2_PORT_FILE_FIRST=%%HALO2_PORT_FILE_FIRST%% %s\"\n"
             "if not defined %s set \"%s=%s\"" % (name, name, name, name, settings[name].replace("%", "%%"))
             for name in sorted(settings)]
    start = WINDOWS_START_TEXT.replace("@SETTINGS@", "\n".join(lines)).replace("@IMAGE@", WINDOWS_PROGRAM)
    start = start.replace("@BUILD_SAID@\n", "echo Halo 2, the native port: %s.\n" % build if build else "")
    start = start.replace("@BUILD_LOOK@\n", WINDOWS_BUILD_LOOK.replace("@BUILD@", build).replace("@IMAGE@", WINDOWS_PROGRAM)
                          if build else "")
    start = start.replace("@GUIDE@", WINDOWS_GUIDE)
    start = start.replace("@CLOSED@", str(WINDOWS_CLOSED)).replace("@NOT_FOUND@", VALUES_NOT_FOUND)
    start = start.replace("@DATA_LINE@", DATA_LINE.strip())
    start = start.replace("@CRASH_LINE@", CRASH_LINE).replace("@CANNOT_RUN@", CANNOT_RUN)
    start = start.replace("@DRIVES_LINE@", DRIVES_LINE.strip()).replace("@MUSIC_LINE@", MUSIC_LINE)
    sound = "The sound is on, as on the console, and plays on the device Windows plays on. To\nplay without it, " \
        "type set HALO2_PORT_SOUND_OUTPUT=off in a command prompt and start\nplay.cmd there." \
        if settings.get("HALO2_PORT_SOUND_OUTPUT", SOUND_OFF) != SOUND_OFF else \
        "This folder was made without the sound. To turn it on, type\nset HALO2_PORT_SOUND_OUTPUT=auto in a command " \
        "prompt and start play.cmd there."
    films = "The films play from the folder bink, with their sound. The game begins with one, about\n19 seconds long; " \
        "a press ends it. Without bink the game plays and leaves them out." if films else \
        "This folder has no decoder for the game's films, so the game leaves them out and\nplays on."
    guide = WINDOWS_GUIDE_TEXT.replace("@SOUND@", sound).replace("@FILMS@", films).replace("@IMAGE@", WINDOWS_PROGRAM)
    guide = guide.replace("@OPENING@", "\n".join(OPENING_SCENE))
    guide = guide.replace("@CONTROLS@", "\n".join("    " + line for line in controls_table()).replace(
        "(--walk for", "(HALO2_PORT_WINDOW_WALK for"))
    return tuple(text.replace("@XBE@", XBE_NAME).replace("@HELP_PAGE@", HELP_PAGE).replace("\n", "\r\n")
                 for text in (start, guide))


def data_refused(data):
    """why no run starts with this folder of the game's data (a line for the
    player), or None when it has a maps folder; letters' case does not
    matter in the name, as in the program (port/link/data_folder.c, which
    looks at what is in it)"""
    must = "--data (or HALO2_PORT_DRIVE_D) must name the folder that holds the game's maps folder"
    if not data:
        return must
    try:
        names = os.listdir(data)
    except PermissionError:
        return "%s may not be opened: your account has no right to read it; %s" % (data, must)
    except NotADirectoryError:
        image = shlex.quote(os.path.abspath(data))
        return (f"{must}. To unpack a disc image, run python3 tools/xiso_extract.py {image} copy "
                "and try again with --data copy.")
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


def make_windows_folder(args, sound):
    """demo.py --windows-folder: the Windows program built by the link and
    put in the folder with its start file and guide. sound: the sound's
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
        print("demo.py: %s for the Windows PC's start file is plain text without a quotation mark" % ", ".join(wrong),
              file=sys.stderr)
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
        print("demo.py: --build-name is up to 40 letters, digits, spaces, points and hyphens", file=sys.stderr)
        return 2
    maker = PLAYER_FOLDER.is_file()
    if not maker:
        start, guide = windows_texts(settings, name, bool(films))
    out = ROOT / "build" / "port" / args.tag
    image = out / "windows" / WINDOWS_IMAGE
    command = [sys.executable, "port/link.py", "--compiler", "clang", "--tag", args.tag, "--reuse"] + \
        build_options(args) + players_options(args) + (["--online-native"] if PLAYER_FOLDER.is_file() else []) + \
        ["--windows", "--windows-library", WINDOWS_LIBRARY] + \
        (['--define', 'PORT_BUILD_NAME="%s"' % name] if name else []) + args.link
    print("port window demo: the game in a folder for a Windows PC, %s" % folder)
    print("  its start file sets, where the PC's environment does not: " + ", ".join(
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
        return status if status > 0 else 128 - status
    if not image.is_file() or image.stat().st_mtime < began - 1:
        print("demo.py: the link made no Windows program (%s), so nothing was put in %s" % (image, folder),
              file=sys.stderr)
        return 1
    if maker:
        # the folder to hand on: it asks for the player's copy of the game by
        # itself, and has its page, the licence, the commit and a ZIP file
        return subprocess.run([sys.executable, str(PLAYER_FOLDER), "--built", args.tag, "--windows", str(folder)] + [
            word for name in sorted(settings) for word in ("--set", "%s=%s" % (name, settings[name]))] + (
                ["--film-decoder", os.path.abspath(args.film_decoder)] if films else []) + (
                ["--build-name", name] if name else []), cwd=str(ROOT)).returncode
    try:
        folder.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(str(image), str(folder / WINDOWS_PROGRAM))
        (folder / WINDOWS_START).write_bytes(start.encode("ascii"))
        (folder / WINDOWS_GUIDE).write_bytes(guide.encode("ascii"))
        shutil.copyfile(str(WINDOWS_LAUNCHER), str(folder / WINDOWS_LAUNCHER.name))
        for file in films:
            shutil.copyfile(str(file), str(folder / file.name))
    except OSError as e:
        print("demo.py: %s could not be written: %s" % (folder, e), file=sys.stderr)
        return 1
    print("demo.py: %s is ready: %s (%s), %s and %s" % (folder, WINDOWS_PROGRAM, size_text(image.stat().st_size),
                                                       WINDOWS_START, WINDOWS_GUIDE))
    # the check of the PC, which the guide names first, and the list for the
    # eye: always beside the start file, or this step has failed
    sys.stdout.flush()
    status = subprocess.run([sys.executable, str(WINDOWS_CHECK), str(folder)], cwd=str(ROOT)).returncode
    if status:
        print("demo.py: the check of the PC was not put in %s (%s ended with status %d); the game's own files are "
              "there" % (folder, WINDOWS_CHECK.name, status), file=sys.stderr)
        return 1
    print("  copy the folder to the PC; there start %s first, then drag the folder that holds the game's own maps "
          "folder (your copy of the game's files, with default.xbe and bink beside maps) onto %s. %s has the controls "
          "and the rest" % (
              WINDOWS_CHECK_PROGRAM, WINDOWS_START, WINDOWS_GUIDE))
    return 0


def loader_in_tree(root):
    """whether the tree's port/library has the loader of the physics
    library's start-up values (it reads XBE_SETTING)"""
    return any(XBE_SETTING in p.read_text(errors="replace") for p in sorted((root / "port" / "library").glob("*.c")))


def start_up_values(xbe, environment, data, loader):
    """where the physics library's start-up values come from: (settings,
    the dry run's words), or an error's text. xbe: --xbe's file; else the
    environment's XBE_SETTING passes through; else the loader's own look
    at the data folder's root. loader: whether the tree has the loader."""
    if xbe and not os.path.isfile(xbe):
        return "--xbe must name your copy of the game's executable (a file), not %s" % xbe
    if not loader:
        return {}, "this tree has no loader for them (port/library): the first level stops at its first physics " \
                   "step (stop 9)"
    if xbe:
        return {XBE_SETTING: os.path.abspath(xbe)}, "from the executable --xbe names"
    if environment.get(XBE_SETTING):
        return {}, "from the executable %s names (from the environment)" % XBE_SETTING
    if os.path.isfile(os.path.join(data, XBE_NAME)):
        return {}, "from %s at the root of the data folder (the loader finds it there)" % XBE_NAME
    return {}, "none found: the first level stops at its first physics step (stop 9); --xbe FILE names your " \
               "copy of the game's executable (or put it at the root of the data folder as %s)" % XBE_NAME


def elf_kind(path):
    """a library file's kind by its ELF header: ELF_32_X86, ELF_64_X86,
    ELF_OTHER (another machine's or class), or None when it is not there,
    cannot be read or is not an ELF file"""
    try:
        with open(path, "rb") as f:
            head = f.read(20)
    except OSError:
        return None
    if len(head) < 20 or head[:4] != b"\x7fELF" or head[5] not in (1, 2):
        return None
    machine = int.from_bytes(head[18:20], "little" if head[5] == 1 else "big")
    if head[4] == 1 and machine == 3:
        return ELF_32_X86
    if head[4] == 2 and machine == 62:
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


def window_library(environment, cache=None, dirs=LIBRARY_DIRS):
    """where the run's window library would be loaded from: (its file,
    None) for the first file of the 32-bit x86 kind, or (None, why) when
    there is none. HALO2_PORT_WINDOW_LIBRARY names another file (a path) or
    name (searched as the default name is); "system" (Windows's own calls)
    has nothing on Linux. A name is searched in the folders of
    LD_LIBRARY_PATH, then the loader's cache (cache: its files for the
    name; None reads ldconfig's), then dirs"""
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
    candidates = [os.path.join(d, name) for d in environment.get("LD_LIBRARY_PATH", "").split(":") if d]
    candidates += loader_cache(name) if cache is None else list(cache)
    candidates += [os.path.join(d, name) for d in dirs]
    others = []
    for path in candidates:
        kind = elf_kind(path)
        if kind == ELF_32_X86:
            return path, None
        real = os.path.realpath(path)
        if kind and real not in [os.path.realpath(p) for p, _ in others]:
            others.append((path, kind))
    if others:
        return None, "the window library %s is on this host only in another form (%s), which the port, a 32-bit " \
            "x86 program, cannot load" % (name, "; ".join("%s: %s" % (kind, path) for path, kind in others))
    return None, "the window library %s is not on this host" % name


def card_program():
    """the program that lists the graphics devices (CARD_SOURCES), built
    when it is not there or older than its sources: (its file, None), or
    (None, why)"""
    sources = [ROOT / name for name in CARD_SOURCES]
    if not all(source.is_file() for source in sources):
        return None, "this tree does not have the program that lists the graphics devices"
    program = CARD_FOLDER / "vulkan_devices"
    try:
        if program.is_file() and program.stat().st_mtime > max(s.stat().st_mtime for s in sources):
            return program, None
        CARD_FOLDER.mkdir(parents=True, exist_ok=True)
        # built beside it and put in place whole, so two runs at once each
        # find a whole program
        made = CARD_FOLDER / ("vulkan_devices.%d" % os.getpid())
        p = subprocess.run(CARD_CC + [str(sources[0]), "-o", str(made), "-ldl"], cwd=str(ROOT), capture_output=True,
                           text=True, errors="replace", timeout=300, stdin=subprocess.DEVNULL)
        if p.returncode or not made.is_file():
            return None, "the program that lists the graphics devices could not be built (%s)" % (
                (p.stderr.strip().splitlines() or ["no word why"])[0])
        os.replace(str(made), str(program))
    except (OSError, subprocess.SubprocessError) as e:
        return None, "the program that lists the graphics devices could not be built (%s)" % e
    return program, None


def graphics_devices(environment, seconds=CARD_SECONDS, loader=None):
    """the graphics devices the host's Vulkan loader gives the game, in the
    loader's order: ([(kind, name)], None); ([], why) when it gives none;
    (None, why) when it could not be asked. environment: the run's own (the
    loader reads its settings there). loader: another library's name than
    the usual loader's"""
    program, why = card_program()
    if program is None:
        return None, why
    try:
        p = subprocess.run([str(program)] + ([loader] if loader else []), env=environment, capture_output=True,
                           text=True, errors="replace", timeout=seconds, stdin=subprocess.DEVNULL)
    except subprocess.TimeoutExpired:
        return None, "the host's Vulkan drivers did not answer in %g s; the game may wait on them too" % seconds
    except OSError as e:
        return None, "the program that lists the graphics devices did not start (%s)" % e.strerror
    if p.returncode:
        return None, "a Vulkan driver of the host's %s while the devices were listed; the game may meet the same" % (
            "stopped the program that asked (signal %d)" % -p.returncode if p.returncode < 0 else
            "ended the program that asked (exit %d)" % p.returncode)
    devices = []
    for line in p.stdout.splitlines():
        parts = line.split("\t")
        if parts[0] == "none" and len(parts) == 2:
            return [], parts[1]
        if parts[0] == "device" and len(parts) == 4 and parts[2].isdigit():
            devices.append((int(parts[2]), parts[3]))
    return (devices, None) if devices else (None, "the program that lists the graphics devices said nothing")


def device_taken(devices, wanted):
    """the place of the device the game takes (the rule of
    port/graphics/graphics_vulkan.c, port_vulkan_pick): the first whose name
    contains wanted, or None; with nothing wanted, the first that is not a
    software one, else the first"""
    if wanted:
        return next((i for i, (_, name) in enumerate(devices) if wanted in name), None)
    return next((i for i, (kind, _) in enumerate(devices) if kind != CARD_SOFTWARE), 0 if devices else None)


def device_choice(devices, wanted):
    """(the place of the device that draws, or None; the name demo.py sets
    for it, or None where the game's own choice is that one, or it was
    named). The game's own choice stands, but where it is no card of its
    own and a later device is (a laptop's two cards), the later one is
    named for the run, when its name leads the game to it"""
    taken = device_taken(devices, wanted)
    if wanted or taken is None or devices[taken][0] in (CARD_OWN, CARD_SOFTWARE):
        return taken, None
    for i, (kind, name) in enumerate(devices):
        if kind == CARD_OWN and device_taken(devices, name) == i:
            return i, name
    return taken, None


def device_words(device):
    """a device in words: its name and what it is"""
    kind, name = device
    return "%s (%s)" % (name, CARD_KINDS.get(kind, "a device of another kind"))


def host_cards(folder=PCI_DEVICES):
    """the host's graphics cards as its kernel lists them: [(maker, or None
    for one with no Vulkan driver of its own, kernel driver or "")]"""
    cards = []
    try:
        entries = sorted(pathlib.Path(folder).iterdir())
    except OSError:
        return cards
    for entry in entries:
        try:
            if not (entry / "class").read_text().strip().startswith("0x03"):      # a display controller
                continue
            maker = CARD_MAKERS.get((entry / "vendor").read_text().strip())
        except OSError:
            continue
        driver = entry / "driver"
        cards.append((maker, os.path.basename(os.readlink(str(driver))) if driver.is_symlink() else ""))
    return cards


def drivers_only_64(folders=None, cache=loader_cache, dirs=LIBRARY_DIRS):
    """the host's Vulkan drivers, by their manifests, whose library is here
    in its 64-bit form and not in its 32-bit one: [library's name]. cache:
    the loader's cache for a name (a stand-in in the tests)"""
    if folders is None:
        home = os.environ.get("XDG_DATA_HOME") or os.path.join(os.path.expanduser("~"), ".local", "share")
        folders = DRIVER_FOLDERS + (os.path.join(home, "vulkan", "icd.d"),)
    kinds = {}
    for folder in folders:
        try:
            files = sorted(pathlib.Path(folder).glob("*.json"))
        except OSError:
            continue
        for file in files:
            try:
                library = json.loads(file.read_text(errors="replace"))["ICD"]["library_path"]
            except (OSError, ValueError, KeyError, TypeError):
                continue
            if not isinstance(library, str) or not library:
                continue
            name = os.path.basename(library)
            places = [library if library.startswith("/") else str(file.parent / library)] if "/" in library else []
            places += cache(name) + [os.path.join(d, name) for d in dirs]
            kinds.setdefault(name, set()).update(elf_kind(place) for place in places)
    return sorted(name for name, found in kinds.items() if ELF_64_X86 in found and ELF_32_X86 not in found)


def card_advice(cards, only_64, version=None):
    """what a player is told when no graphics card draws: the host's cards,
    the drivers it has in their 64-bit form alone, and what to install for
    each maker's card. version: NVIDIA's installed driver's, when known"""
    named = [(maker, driver) for maker, driver in cards if maker]
    if not named:
        return ["This host shows no graphics card of a maker whose Vulkan driver the port knows of%s, so there is "
                "nothing to install." % (" (its display's kernel driver: %s)" % ", ".join(
                    sorted(set(driver or "none" for _, driver in cards))) if cards else "")]
    lines = ["The port is a 32-bit x86 program, so it draws on a graphics card only through the 32-bit form of the "
             "card's Vulkan driver, and found none here. This host's graphics card%s: %s." % (
                 "" if len(named) == 1 else "s", ", ".join("%s's (kernel driver %s)" % (maker, driver or "none")
                                                          for maker, driver in named))]
    if only_64:
        lines.append("Vulkan drivers here in their 64-bit form alone: %s." % ", ".join(only_64))
    families = []
    for maker, driver in named:
        family = "nvidia" if maker == "NVIDIA" and driver != "nouveau" else "mesa"
        if family not in families:
            families.append(family)
    for family in families:
        lines.append("Install the 32-bit form of %s:" % ("NVIDIA's driver" if family == "nvidia" else
                                                       "the Mesa Vulkan drivers (AMD's, Intel's and nouveau's cards)"))
        number = (version or "").split(".")[0]
        lines += [line.replace("-NNN:", "-%s:" % number).replace(" (NNN: the installed driver's number)", "")
                  if number.isdigit() else line for line in CARD_ADVICE[family]]
    return lines


def second_card_advice(cards, only_64, version=None):
    """what a player is told when the game draws on the card in the
    processor's package while the host has an NVIDIA card too, whose own
    driver is here in its 64-bit form alone (a laptop's two cards); [] when
    that is not so"""
    if NVIDIA_LIBRARY not in only_64 or not any(maker == "NVIDIA" and driver == "nvidia" for maker, driver in cards):
        return []
    return ["This host has an NVIDIA card too, whose Vulkan driver is here in its 64-bit form alone. With its 32-bit "
            "form the game would draw on that card:"] + card_advice([("NVIDIA", "nvidia")], [], version)[2:]


def nvidia_version():
    """the version of NVIDIA's kernel driver, or None"""
    try:
        return pathlib.Path(NVIDIA_VERSION).read_text().strip()
    except OSError:
        return None


def window_state(path):
    """the window's state from the file the game's window writes at its
    first frame: {"kind": "open" or "none", "words": the rest of the
    line}, or None while the file is not there or its line not whole"""
    try:
        with open(path, "r", errors="replace") as f:
            text = f.read()
    except OSError:
        return None
    if not text.endswith("\n"):
        return None
    m = WINDOW_STATE_RE.match(text.splitlines()[0]) if text.splitlines() else None
    return {"kind": m.group(1), "words": m.group(2)} if m else None


def no_window_advice(words, program="linux"):
    """what a player can do about a window that did not open, by the
    window's own words for it (window_library.c); for the Windows program
    under Wine (program "windows"), whose words name both its ways to a
    window, only the display can be the matter"""
    if program == "windows":
        return ["Under Wine the Windows program's window needs a display, or a desktop of Wine's own with none (%s "
                "after --), where it opens and nothing shows." % WINDOWS_DESKTOP_OPTION]
    if "is not there" in words or "lacks a call" in words:
        return ["The window library could not be loaded into the game (its 32-bit form is not there, or a library "
                "it needs in turn is not), or the file is not the library."] + WINDOW_LIBRARY_ADVICE
    if "no display" in words:
        return ["The window library found no display to open the window on. Run demo.py in a terminal of your "
                "desktop session (where DISPLAY or WAYLAND_DISPLAY is set); if SDL_VIDEODRIVER is set in your "
                "environment, it names the library's display driver (x11 or wayland), so check it."]
    if "could not open a window" in words:
        return ["The display did not give the window library a window; its own words for why are above."]
    return []


def drives_summary(path):
    """what the console's drives in path hold: (drives, files, size in
    bytes, bytes on disk), each drive a folder of path (the cache
    partitions are sparse files, so their bytes on disk are fewer than
    their size); None when path is not a folder"""
    try:
        entries = sorted(pathlib.Path(path).iterdir())
    except OSError:
        return None
    drives = files = size = disk = 0
    for entry in entries:
        if entry.is_symlink() or not entry.is_dir():
            continue
        drives += 1
        for folder, _, names in os.walk(str(entry)):
            for name in names:
                try:
                    st = os.lstat(os.path.join(folder, name))
                except OSError:
                    continue
                files += 1
                size += st.st_size
                disk += getattr(st, "st_blocks", 0) * 512
    return drives, files, size, disk


def size_text(count):
    """a count of bytes in a person's words"""
    for unit, size in (("GB", 1 << 30), ("MB", 1 << 20), ("KB", 1 << 10)):
        if count >= size:
            return "%.1f %s" % (count / size, unit)
    return "%d bytes" % count


def drives_text(summary):
    """the drives' summary (drives_summary) in words"""
    if summary is None or not summary[1]:
        return "none yet: a blank console, which this run fills"
    drives, files, size, disk = summary
    return "%d drive%s, %d file%s: %s on disk (%s in size; the game's cache partitions are sparse)" % (
        drives, "" if drives == 1 else "s", files, "" if files == 1 else "s", size_text(disk), size_text(size))


def processes_text(pids):
    """process ids in words"""
    return "process%s %s" % ("" if len(pids) == 1 else "es", ", ".join(str(pid) for pid in pids))


def hold_drives(path):
    """the lock on the kept drives' folder for a run (the system's advisory
    lock on the folder itself, let go when demo.py ends): the folder's open
    descriptor, held; None when another run holds it; -1 on a host with no
    such lock"""
    try:
        import fcntl
    except ImportError:
        return -1
    fd = os.open(str(path), os.O_RDONLY)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        os.close(fd)
        return None
    return fd


def drives_in_use(path):
    """whether another run holds the lock on the folder now, or a game still
    runs on it (for the dry run: the lock taken and let go at once)"""
    if not os.path.isdir(str(path)):
        return False
    fd = hold_drives(path)
    if fd is None:
        return True
    if fd >= 0:
        os.close(fd)
    return bool(games_on(path))


def games_on(path):
    """the games that run now with the console's drives in path, [process
    id]: each process of this user's whose settings name the folder
    (ROOT_SETTING; a Windows program under Wine is given it on Wine's drive
    Z:) and which runs, or under Wine maps, one of the link's programs
    (GAME_IMAGE_RE). Wine's own processes started beside a game inherit its
    settings and outlive it, so the settings alone do not tell"""
    real = os.path.realpath(str(path))
    prefix = os.fsencode(ROOT_SETTING + "=")
    found = []
    try:
        entries = [int(name) for name in os.listdir("/proc") if name.isdigit()]
    except OSError:
        return found
    for pid in sorted(entries):
        try:
            with open("/proc/%d/environ" % pid, "rb") as f:
                values = [word[len(prefix):] for word in f.read().split(b"\0") if word.startswith(prefix)]
            if not values:
                continue
            value = os.fsdecode(values[0])
            if value[:2].upper() == "Z:":
                value = value[2:].replace("\\", "/")
            if not value.startswith("/") or os.path.realpath(value) != real:
                continue
            files = [os.readlink("/proc/%d/exe" % pid)]
            with open("/proc/%d/maps" % pid) as f:
                files += [line.split(None, 5)[5].rstrip("\n") for line in f if len(line.split(None, 5)) == 6]
        except (OSError, ValueError):
            continue
        if any(GAME_IMAGE_RE.match(os.path.basename(name)) for name in files):
            found.append(pid)
    return found


def windows_run_asked(link):
    """the seconds the link's --windows-run after -- asks the Windows
    program to run (WINDOWS_RUN_SECONDS where it names no number), or None
    when it is not among the options"""
    seconds = None
    for i, word in enumerate(link):
        if word == WINDOWS_RUN_OPTION or word.startswith(WINDOWS_RUN_OPTION + "="):
            text = word[len(WINDOWS_RUN_OPTION) + 1:] if "=" in word else link[i + 1] if i + 1 < len(link) else ""
            try:
                seconds = float(text)
            except ValueError:
                seconds = WINDOWS_RUN_SECONDS
    return seconds


def windows_game(out):
    """the Windows program the link runs under Wine, by the image's file its
    memory maps (in the link's output folder's windows/), wherever Wine
    started it: its process id, or None"""
    folder = str(out / "windows") + os.sep
    try:
        entries = [name for name in os.listdir("/proc") if name.isdigit()]
    except OSError:
        return None
    for name in entries:
        try:
            with open("/proc/%s/maps" % name) as f:
                if any(folder in line and line.rstrip("\n").endswith(".exe") for line in f):
                    return int(name)
        except (OSError, ValueError):
            continue
    return None


def running_game(link_pid, out):
    """the game the link has started, among the link's descendants: the
    process whose program lies in the link's output folder (its process
    id), or None while the build still goes"""
    todo, seen = [link_pid], set()
    while todo:
        pid = todo.pop()
        if pid in seen:
            continue
        seen.add(pid)
        try:
            program = os.readlink("/proc/%d/exe" % pid)
        except OSError:
            program = ""
        if pid != link_pid and program.startswith(str(out) + os.sep):
            return pid
        try:
            for task in os.listdir("/proc/%d/task" % pid):
                with open("/proc/%d/task/%s/children" % (pid, task)) as f:
                    todo += [int(word) for word in f.read().split()]
        except (OSError, ValueError):
            pass
    return None


def ignores_interrupt(pid):
    """whether the process ignores the interrupt signal (the ignored
    signals' mask in /proc/PID/status): port/link.py
    starts the game so and ends the run itself at an interrupt"""
    try:
        with open("/proc/%d/status" % pid) as f:
            for line in f:
                if line.startswith("SigIgn:"):
                    return bool(int(line.split()[1], 16) & (1 << (signal.SIGINT - 1)))
    except (OSError, ValueError, IndexError):
        pass
    return False


def run_link(command, tree, env, out, state=None, window=None, images=("linux",)):
    """runs the link in a session of its own and waits for it. An
    interrupt, hang-up or termination signal to this script ends the
    running game the way the link takes it: where the game ignores the
    interrupt (the link's own way), it goes to
    the link, which ends the run as at its time limit, and at a second
    signal ends it at once (the report is written either way); where the
    game does not, it goes to the game as an interrupt (the end the
    window's close gives; the link then ends its run as usual). While the
    Windows program runs under Wine, it goes to the link's whole session,
    which the program is in too: the link expects both to get it, waits for
    the program and reports; a second one does the same (the program's
    start-up then ends it at once). With no game yet, or at a later signal,
    it goes to the link's whole session.
    state: the file the game's window writes its state to at the first
    frame (WINDOW_STATE_SETTING), read while the link goes; its line is
    printed at once, put in window (a dict: window_state's, and the
    program, as images names it), and a window
    that could not open ends the run as a first interrupt would. images:
    the programs the link runs, in its order ("windows", "linux"): each
    window's state is read in its turn, the file taken away between them.
    Returns the link's exit status."""
    asked = []
    names = [signal.SIGINT, signal.SIGTERM] + ([signal.SIGHUP] if hasattr(signal, "SIGHUP") else [])
    before = dict((number, signal.signal(number, lambda number, frame: asked.append(number))) for number in names)
    began = time.time()
    link = subprocess.Popen(command, cwd=tree, env=env, start_new_session=True)
    handled = 0
    to_link = False             # the link ends the run itself at an interrupt
    to_session = False          # the Windows program runs: the link and it both get the interrupt
    waiting = list(images)      # the programs whose windows' states are still to come
    if window is None:
        window = {}
    try:
        while True:
            try:
                return link.wait(timeout=0.2)
            except subprocess.TimeoutExpired:
                pass
            said = window_state(state) if state is not None and waiting else None
            if said:
                if len(waiting) > 1 and run_reports(out, began):
                    # the Windows program's run is over (its report is
                    # written) and its window never said: this is the next
                    waiting.pop(0)
                program = waiting.pop(0)
                whose = "the Windows program's" if program == "windows" else "the"
                window.clear()
                window.update(said, program=program)
                if waiting:
                    try:
                        state.unlink()
                    except OSError:
                        pass
                if said["kind"] == "open":
                    print("demo.py: %s window is open: %s" % (whose, said["words"]))
                else:
                    # nothing to see: the run ends here, as at Ctrl+C
                    print("demo.py: %s window could not open (%s); ending the run, which would go on with nothing "
                          "to see" % (whose, said["words"]))
                    asked.append("no window")
                sys.stdout.flush()
            if len(asked) == handled:
                continue
            handled = len(asked)
            game = running_game(link.pid, out) if handled == 1 else None
            if game and ignores_interrupt(game):
                to_link = True
            elif handled == 1 and not game and "windows" in images and windows_game(out):
                to_session = True
            try:
                if to_link and handled <= 2:
                    print("demo.py: ending the run (the interrupt goes to the link, which ends the run as at its time "
                          "limit and writes its report)" if handled == 1 else
                          "demo.py: ending the run at once (a second interrupt to the link; it still writes its report)")
                    sys.stdout.flush()
                    os.kill(link.pid, signal.SIGINT)
                elif to_session and handled <= 2:
                    desktop = any(word == WINDOWS_DESKTOP_OPTION or word.startswith(WINDOWS_DESKTOP_OPTION + "=")
                                  for word in command)
                    print("demo.py: ending the run at once (a second interrupt to the link and the Windows program)"
                          if handled == 2 else
                          "demo.py: ending the run (the interrupt goes to the link; the Windows program, on a desktop of "
                          "Wine's own, gets none: the link waits for it a little, writes its report, and the program "
                          "goes on to its own time limit)" if desktop else
                          "demo.py: ending the run (the interrupt goes to the link and the Windows program, which ends "
                          "as at Ctrl+C in its console; the link then writes its report)")
                    sys.stdout.flush()
                    os.killpg(link.pid, signal.SIGINT)
                elif game:
                    print("demo.py: ending the run (the interrupt goes to the game; the link then writes its report)")
                    sys.stdout.flush()
                    os.kill(game, signal.SIGINT)
                else:
                    print("demo.py: stopping the link" + (" (no game is running yet)" if handled == 1 else ""))
                    sys.stdout.flush()
                    os.killpg(link.pid, signal.SIGINT if handled == 1 else signal.SIGTERM)
            except OSError:
                pass
    finally:
        for number, handler in before.items():
            signal.signal(number, handler)


def report_run(out, began, sound):
    """what demo.py prints after a run, from the link's output folder out
    (the logs and reports written since began): the window's own lines, the
    frames' table and the run's stretches (the whole table written beside
    the log, FRAMES_FILE), the first level's lines, the sound's lines when
    the sound was on, and last how the run ended"""
    for log in run_logs(out, began):
        text, read = log_text(log, began)
        window, said = run_lines(text)
        print("the window's own lines in the run's log (%s):" % log)
        for whole in read:
            print("  (its stream read whole from %s: the log keeps only its last part)" % whole)
        print("\n".join("  " + line for line in window) or "  none: the window did not open")
        rows = frame_rows(text)
        if rows:
            # what the window showed over the run, by its lines of counts:
            # the rows, the stretches, and the whole table in a file
            # beside the log
            print("the frames the window's lines of counts tell (seconds since the window opened; frames a second "
                  "since the line before):")
            print("\n".join("  " + line for line in frame_table(rows)))
            print("the run's stretches by those rows (black, the same picture as the row before, changing "
                  "pictures; frames a second over the stretch):")
            print("\n".join("  " + line for line in stretch_table(rows)))
            table_file = log.with_name(FRAMES_FILE)
            try:
                table_file.write_text(frames_file_text(rows))
                print("  the whole table, a row for every line of counts: %s" % table_file)
            except OSError as e:
                print("  the whole table could not be written to %s: %s" % (table_file, e.strerror))
        drawn = CARD_LINE_RE.search(text)
        if drawn:
            # the graphics device's own word on what drew the frames
            print("what drew the game (the graphics device's line in the run's log):")
            print("  " + drawn.group(0))
            if drawn.group(1) == "off":
                print("  so no graphics device drew it: the game drew with its own software path, on the processor, "
                      "its slowest (--cards lists the devices here)")
        data = [line for line in text.splitlines() if line.startswith(DATA_LINE)]
        if data:
            # the game's own words on its data's folder: a missing map
            # file's black picture has no other sign
            print("what is wrong with the folder of the game's data (the game's own lines in the run's log):")
            # the log is read as single bytes; a folder's name is UTF-8
            print("\n".join("  " + line[len(DATA_LINE):].encode("latin-1", "replace").decode("utf-8", "replace")
                            for line in data))
        drives = [line for line in text.splitlines() if line.startswith(DRIVES_LINE)]
        if drives:
            # a full disk, a folder that may not be written to, a second
            # copy: the game's own screens give other reasons for them
            print("what is wrong with the folders the game's drives are on (the game's own lines in the run's log):")
            print("\n".join("  " + line[len(DRIVES_LINE):].encode("latin-1", "replace").decode("utf-8", "replace")
                            for line in drives))
        level = level_lines(text)
        if level:
            # the stand-in's line, and the loader's when the start-up values
            # were not found (the first level then stops at stop 9)
            print("the first level's lines in the run's log:")
            print("\n".join("  " + line for line in level))
        if sound:
            # the output's choice or its failure, and its losses at the end
            # (a run stopped at its time limit prints no end-of-run line)
            print("the sound's lines in the run's log:")
            print("\n".join("  " + line for line in said) or "  none (the sound device was not made, or a host "
                                                              "output named on its own opened without a word)")
    for report in run_reports(out, began):
        # the last thing said: why the window went away (the link's own
        # note of the run's end, and what the run's log adds to it)
        log = report.with_name("run.log")
        ended = run_end_lines(run_end(report.read_text(errors="replace")),
                              log_text(log, began)[0] if log.is_file() else "")
        if ended:
            print("how the run ended (the link's report, %s):" % report)
            print("\n".join("  " + line for line in ended))


def print_cards(wanted):
    """demo.py --cards: the graphics devices the game can draw on, the one
    a run would take marked; exit 1 where there is none, or they could not
    be listed"""
    devices, why = graphics_devices(dict(os.environ))
    if not devices:
        print("no graphics device for the game here: %s" % why)
        print("\n".join(card_advice(host_cards(), drivers_only_64(), nvidia_version())))
        return 1
    taken, _ = device_choice(devices, wanted)
    print("the graphics devices the host's Vulkan loader gives a 32-bit program, in its order:")
    for i, device in enumerate(devices):
        print("  %s%s" % (device_words(device), "  <- a run draws on this one" if i == taken else ""))
    if taken is None:
        print("none of them has the name asked for (%s)" % wanted)
    elif devices[taken][0] == CARD_SOFTWARE and not wanted:
        print("\n".join(card_advice(host_cards(), drivers_only_64(), nvidia_version())))
    return 0


def graphics_said(devices, why, taken, named, wanted):
    """demo.py's words on what will draw the game: (the line's words, the
    notes after it, whether a run stops before the build)"""
    if devices is None:
        return "not known (%s); the run goes on, and its log says what drew it" % why, [], False
    if wanted and taken is None:
        return "no graphics device here has the name asked for, %s (%s)" % (
            wanted, "; ".join(device_words(device) for device in devices) or why), [], True
    if not devices:
        return "no graphics device (%s): the game draws with its own software path, on the processor, its slowest" \
            % why, card_advice(host_cards(), drivers_only_64(), nvidia_version()), False
    others = [device_words(device) for i, device in enumerate(devices) if i != taken]
    line = device_words(devices[taken])
    if named:
        line += ", named for the run by demo.py: the game's own choice would be %s" % \
            devices[device_taken(devices, "")][1]
    elif wanted:
        line += ", by the name asked for"
    if others:
        line += "; also here: %s (--card NAME takes another)" % ", ".join(others)
    if devices[taken][0] not in (CARD_OWN, CARD_SOFTWARE) and not wanted:
        return line, second_card_advice(host_cards(), drivers_only_64(), nvidia_version()), False
    if devices[taken][0] != CARD_SOFTWARE or wanted:
        return line, [], False
    return line + ", many times slower than a graphics card", \
        card_advice(host_cards(), drivers_only_64(), nvidia_version()), False


class Refused(Exception):
    """Why demo.py builds and starts nothing, in the words for its user."""


def command_line():
    ap = argparse.ArgumentParser(description="builds the whole game with the port's link and runs it in the port's "
                                             "window (the largest scale that fits the display, sound on, "
                                             "keyboard and mouse as a gamepad)")
    ap.add_argument("--data", metavar="DIR", help="the folder that holds the game's own maps folder (your copy of the "
                                                  "game's files); default: HALO2_PORT_DRIVE_D")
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
                    "lists them; default: a graphics card before any other; README.md, \"Which graphics card "
                    "draws\")")
    ap.add_argument("--cards", action="store_true", help="list the graphics devices the game can draw on here, and "
                                                         "stop")
    ap.add_argument("--mouse", type=float, default=None, metavar="S", help="the mouse's sensitivity (default 1)")
    ap.add_argument("--walk", type=float, default=None, metavar="PART", help="how far W, A, S, D push the left stick "
                    "while the walk key (left shift) is held: the part of the stick's travel the game sees, above 0 "
                    "and up to 1 (default 0.5)")
    ap.add_argument("--fullscreen", action="store_true", help="start in full screen (F11 or Alt+Enter switches)")
    ap.add_argument("--renderer", choices=RENDERERS, help="how the window draws: auto (the default: the window "
                    "library's accelerated 2-D renderer where it makes one, else the window's surface), accelerated, "
                    "software or surface (README.md, \"Two ways to draw\")")
    ap.add_argument("--filter", choices=FILTERS, help="the picture's filter where it is not a whole multiple of the "
                    "frame (full screen, a resized window): nearest (the default: square pixels of uneven sizes), "
                    "linear (blended, soft) or sharp (whole multiples, then blended only at the seams; README.md, "
                    "\"Sharp or smooth pixels\")")
    ap.add_argument("--vsync", action="store_true", help="each drawn frame waits for the display's refresh as it is "
                    "handed over, against tearing; the library's 2-D renderer only (README.md, \"Waiting for the "
                    "display's refresh\"; default: no wait)")
    ap.add_argument("--title-rate", action="store_true", help="the game's frame rate in the window's title, once a "
                    "second (default: the title is the program's name; README.md, \"The frame rate in the title\")")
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
    ap.add_argument("--no-stand-ins", action="store_true", help="leave out the link's stand-in for stop 8 (the "
                                                                "physics solver's scratch block), which the first "
                                                                "level needs while the game source does not set it")
    ap.add_argument("--map-file", metavar="FILE", help="a file of your own keys (README.md, \"Your own keys\" and \"The map\")")
    ap.add_argument("--driver", metavar="NAME", help="the window library's video driver; dummy and offscreen show "
                                                     "nothing anywhere (a check with no display)")
    ap.add_argument("--root", metavar="DIR", help="the folder for the console's writable drives, kept between runs "
                                                  "(default: %s)" % os.path.relpath(KEPT_DRIVES, ROOT))
    ap.add_argument("--fresh", action="store_true", help="a blank console: the drives in a fresh folder of the link's, "
                                                         "emptied after the run (no profile, settings or saved games "
                                                         "kept; the game fills its cache again)")
    ap.add_argument("--windows-folder", metavar="DIR", help="build the port's Windows program and put it in DIR with a "
                    "start file and a guide, to copy to a Windows PC, and stop (the other options here go into the "
                    "start file; README.md, \"On a Windows PC\")")
    ap.add_argument("--build-name", metavar="TEXT", help="with --windows-folder: this build's name (such as \"test "
                    "build 5\"): the window's title and the log's first line say it, and the start file says when the "
                    "program beside it is another build's")
    ap.add_argument("--film-decoder", metavar="DIR", help="with --windows-folder: the folder that "
                    "port/library/film_decoder_build.sh made for Windows; its two libraries, their licence text and "
                    "their note go beside the program, so the game's films play on the Windows PC (without them it "
                    "passes the films over)")
    ap.add_argument("--unoptimised", action="store_true", help="build the program as the link does without its "
                    "options for an optimised one, for a debugger (default: optimised, %s; a change of this compiles "
                    "every file again, unless --tag names another folder)" % " ".join(OPTIMISED))
    ap.add_argument("--tag", default=TAG, help="the link's output folder under build/port (default %s)" % TAG)
    ap.add_argument("--controls", action="store_true", help="print the default controls and stop")
    ap.add_argument("--frames", nargs="+", metavar="LOG", help="print the frames' table, every row, and the "
                                                                "stretches of an earlier run's log (the link's "
                                                                "run.log), and stop")
    ap.add_argument("--dry-run", action="store_true", help="print what would run, and its settings, and stop")
    ap.add_argument("link", nargs="*", metavar="LINK-OPTION", help="after --: more options for port/link.py")
    return ap


def check_options(args):
    """What cannot go together, or has no such value."""
    if args.card is not None and (not args.card or args.graphics != "vulkan"):
        raise Refused("--card takes a part of a graphics device's name, and goes with the default --graphics vulkan "
                      "(the software path draws on no device)")
    if args.film_decoder is not None and args.windows_folder is None:
        raise Refused("--film-decoder goes with --windows-folder: on Linux the films' decoder is the system's")
    if args.windows_folder is not None and (
            not args.windows_folder or args.data or args.driver or args.map_file or args.root or args.fresh or args.xbe
            or args.sound in ("pulse", "alsa") or windows_run_asked(args.link) is not None):
        raise Refused("--windows-folder names a folder to make for a Windows PC, and goes with the picture's, the "
                      "controls' and the sound's options alone (not --data, --driver, --map-file, --root, --fresh, "
                      "--xbe, a Linux sound output or a run): the start file there is given the data's folder")


def check_values(args, output):
    """The options' own values; OUTPUT is the way the sound takes, None for a silent run."""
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


def answer(value):
    """A step's answer; the steps that give a text in its place refuse with it."""
    if isinstance(value, str):
        raise Refused(value)
    return value


def level_stand_ins(args):
    """The link's stand-ins that the first level needs: (those to ask for, the words on them, the notes)."""
    given = [word.split("=", 1)[1] if word.startswith("--stand-in=") else args.link[i + 1]
             for i, word in enumerate(args.link)
             if word.startswith("--stand-in=") or (word == "--stand-in" and i + 1 < len(args.link))]
    own = own_answers(ROOT)
    standing = [] if args.no_stand_ins else [(name, why) for name, why in stand_ins(ROOT)
                                             if name not in given and name not in own]
    said = ["the link's stand-in for %s (%s)" % (why, name) for name, why in standing]
    said += ["no stand-in for %s (%s): the game source fills it itself, through a start-up registration (%s)"
             % (why, name, own[name]) for name, why in STAND_INS if name in own and name not in given]
    if not said:
        said = ["no stand-in of demo.py's (%s)" % ("--no-stand-ins" if args.no_stand_ins else
                                                   "given after --" if given else
                                                   "the tree's link offers none it adds")]
    # one given after -- for a global the game source fills itself is passed as given, with a word on what it does
    notes = ["the stand-in given after -- fills %s before the game's main runs, so the game's own start-up "
             "registration (%s) finds it filled and makes no block of its own" % (name, own[name])
             for name in given if name in own]
    return [name for name, _ in standing], said, notes


def run_settings(args, data, sound, values):
    """The game's settings for this run: (the environment they go into, the settings, what was taken out of it)."""
    env = {name: value for name, value in os.environ.items() if name not in REMOVED}
    settings = {"HALO2_PORT_WINDOW": "1", "HALO2_PORT_DRIVE_D": os.path.abspath(data)}
    settings.update(window_choices(args, env))
    if args.graphics != "vulkan":
        env.pop("HALO2_PORT_GRAPHICS", None)
    if args.map_file:
        settings["HALO2_PORT_WINDOW_MAP_FILE"] = os.path.abspath(args.map_file)
    settings.update(sound)
    settings.update(values)
    removed = [name for name in REMOVED if name in os.environ and name not in settings]
    if args.driver:
        settings["HALO2_PORT_WINDOW_DRIVER"] = args.driver
    if args.driver in SILENT_DRIVERS:
        # a check with no display: the library's own variable names the same driver and no display can be reached
        settings["SDL_VIDEODRIVER"] = args.driver
        removed += [name for name in DISPLAY_NAMES if env.pop(name, None) is not None]
    return env, settings, removed


def check_display(args, env, linux_runs):
    wine_desktop = any(word == WINDOWS_DESKTOP_OPTION or word.startswith(WINDOWS_DESKTOP_OPTION + "=") for word in args.link)
    if not args.driver and not any(env.get(name) for name in DISPLAY_NAMES) and (linux_runs or not wine_desktop):
        raise Refused("no display in this environment (DISPLAY, WAYLAND_DISPLAY): the window could not open. Run it "
                      "in a desktop session's terminal (or, for a check that shows nothing, with --driver dummy)")


def choose_card(args, env, settings, linux_runs):
    """What will draw the game, asked of the host's Vulkan loader before anything is built, and the device named in
    SETTINGS where the game is not to choose: (the words on it, the notes)."""
    if args.graphics != "vulkan":
        return "the port's own software path, on the processor (--graphics software)", []
    if args.card:
        settings[CARD_SETTING] = args.card
    if not linux_runs:
        return "the Windows program asks its own system's Vulkan loader, which is not asked here%s; its own line on it " \
            "is printed after the run" % (", for a device named %s" % args.card if args.card else ""), []
    wanted = settings.get(CARD_SETTING, env.get(CARD_SETTING, ""))
    devices, why = graphics_devices(dict(env, **settings))
    taken, named = device_choice(devices, wanted) if devices else (None, None)
    if named:
        settings[CARD_SETTING] = named
    line, notes, stops = graphics_said(devices, why, taken, named, wanted)
    if stops and not args.dry_run:
        raise Refused("%s, so nothing was built or started: the game would fall back to its own software path, its "
                      "slowest. Give --card another name, or leave it (and %s) out" % (line, CARD_SETTING))
    return line + (": a run stops here, before the build" if stops else ""), notes


def take_drives(drives):
    """The kept drives, held for the run, so that a second run on them is refused before anything is built."""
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


def link_command(args, drives, standing, linux_seconds):
    command = [sys.executable, "port/link.py", "--compiler", "clang", "--tag", args.tag, "--reuse"]
    command += build_options(args) + players_options(args)
    if drives is not None:
        command += ["--port-root", str(drives), "--keep-run-files"]
    for name in standing:
        command += ["--stand-in", name]
    if linux_seconds is not None:
        command += ["--run", "%g" % linux_seconds]
    return command + args.link


def sound_said(args, sound):
    if not sound:
        return "off (%s)" % ("--no-sound" if args.no_sound else
                             "a run that shows nothing plays nothing; --sound turns it on" if args.driver in SILENT_DRIVERS
                             else "HALO2_PORT_SOUND_OUTPUT=%s" % SOUND_OFF)
    line = "on, through the host's %s output, with " % sound["HALO2_PORT_SOUND_OUTPUT"]
    if "HALO2_PORT_SOUND_QUEUE_MS" in sound:
        return line + "a queue of %s ms" % sound["HALO2_PORT_SOUND_QUEUE_MS"]
    whole_game = output_default_queue(ROOT)
    return line + "the output's own default queue (%s, measured for the whole game)" % (
        "%d ms" % whole_game if whole_game else "its number unread")


def programs_said(windows_seconds, linux_seconds):
    return "the Windows program under Wine, for %g s" % windows_seconds + (
        "; then the Linux program, for %g s (--seconds)" % linux_seconds if linux_seconds is not None else
        "; the Linux program is built and not run (--seconds N runs it after)")


def library_said(library, why):
    if library:
        return "%s (%s), loaded by the game at its first frame" % (library, ELF_32_X86)
    if why:
        return "none found (%s): a run stops here, before the build" % why
    return "the Windows program's own: the library's DLL where its system finds one, else the system's own window calls"


def drives_shown(drives):
    """The drives' folder as demo.py names it: from the tree's top, where it lies in the tree."""
    return os.path.relpath(str(drives), str(ROOT)) if str(drives).startswith(str(ROOT) + os.sep) else str(drives)


def drives_said(args, drives, before):
    """BEFORE: what the drives held as the run was asked for."""
    if drives is None:
        return "fresh: a blank console in the link's run folder, emptied after the run (--fresh)"
    return "kept between runs in %s (%s)%s: the profile, settings, saved games and the game's cache stay for the next " \
        "run (--fresh for a blank console%s)" % (
            drives_shown(drives), drives_text(before),
            "; in use by another run now, so a run would stop here" if args.dry_run and drives_in_use(drives) else "",
            "" if args.root else ", --root DIR for another folder")


def main():
    args = command_line().parse_args()
    if args.controls:
        print("\n".join(controls_table()))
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


def build_and_run(args):
    """The folder for a Windows PC, or a run here: the exit status."""
    check_options(args)
    to_folder = args.windows_folder is not None
    data = None if to_folder else args.data or os.environ.get("HALO2_PORT_DRIVE_D")
    refused = None if to_folder else data_refused(data)
    if refused:
        raise Refused(refused)
    output = sound_asked(args, os.environ)
    check_values(args, output)
    in_tree = device_hands_frames(ROOT)
    if not in_tree and not args.dry_run:
        raise Refused("the graphics device in this tree does not hand its frames to the window (no call of "
                      "port_window_present in port/graphics), so there would be nothing to show; run it in a tree whose "
                      "device does (main since the port's window call landed)")
    sound = answer(sound_settings(output, args.sound_queue, {} if to_folder else os.environ, queue_limits(ROOT),
                                  sound_clock(ROOT, os.environ), output_default_queue(ROOT)))
    if to_folder:
        return make_windows_folder(args, sound)
    values, values_said = answer(start_up_values(args.xbe, os.environ, data, loader_in_tree(ROOT)))

    # what runs: the Windows program under Wine when the link is asked for it, then the Linux one (alone by default;
    # after the Windows one only with --seconds)
    windows_seconds = windows_run_asked(args.link)
    longest = UNSEEN_SECONDS if args.driver in SILENT_DRIVERS else PLAYED_SECONDS
    linux_seconds = args.seconds if args.seconds is not None else longest if windows_seconds is None else None
    linux_runs = linux_seconds is not None
    images = (["windows"] if windows_seconds is not None else []) + (["linux"] if linux_runs else [])
    # the console's drives: kept between runs, or a blank console
    drives = None if args.fresh else pathlib.Path(os.path.abspath(args.root)) if args.root else KEPT_DRIVES

    standing, level_said, level_notes = level_stand_ins(args)
    env, settings, removed = run_settings(args, data, sound, values)
    check_display(args, env, linux_runs)
    # the window library's 32-bit form (the Windows program uses its system's own calls where it has none)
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
    command = link_command(args, drives, standing, linux_seconds)

    print("port window demo: the whole game in a window, %s" % (
        "built in this tree" if in_tree else
        "not runnable in this tree: its graphics device does not hand its frames to the window (no call of "
        "port_window_present in port/graphics)"))
    print("  the build: " + build_said(args))
    for name in sorted(settings):
        print("  %s=%s" % (name, settings[name]))
    if removed:
        print("  taken out of the run's environment: " + ", ".join(sorted(removed)))
    print("  the sound: " + sound_said(args, sound))
    print("  what draws the game: " + card_line)
    for note in card_notes:
        print("    " + note)
    if len(images) > 1 and args.graphics == "vulkan":
        print("  note: that is the Linux program's; the Windows program asks its own system's Vulkan loader, which is "
              "not asked here")
    print("  the first level: " + "; ".join(level_said))
    for note in level_notes:
        print("  note: " + note)
    print("  the physics library's start-up values: " + values_said)
    if windows_seconds is not None:
        print("  what runs: " + programs_said(windows_seconds, linux_seconds))
    print("  the window library: " + library_said(library, library_why))
    print("  the window's state: written by the game at its first frame to %s; demo.py prints it at once, and ends the "
          "run there if the window could not open" % state)
    print("  the console's drives: " + drives_said(args, drives, before))
    if len(images) > 1:
        print("  note: %s" % ("the two programs use the same drives, one after the other" if drives is not None else
                              "each of the two programs has a blank console of its own"))
    print("  command: " + " ".join(command))
    print("Close the game window once to save a solo checkpoint or leave System Link. Ctrl+C skips both steps.")
    print("Default controls")
    print("\n".join("  " + line for line in controls_table()))
    print("\n".join(FIRST_STEPS + OPENING_SCENE))
    if args.dry_run:
        return 0
    sys.stdout.flush()
    return run_and_report(command, env, out, state, images, drives, held, sound)


def run_and_report(command, env, out, state, images, drives, held, sound):
    """The build and the run, and what is told of them; HELD: the lock on the drives."""
    try:
        state.unlink()
    except OSError:
        pass
    window = {}
    began = time.time()
    status = run_link(command, ROOT, env, out, state, window, images)
    if status < 0:
        status = 128 - status       # the link ended by a signal: the shell's number for it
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
