#!/usr/bin/env python3
"""port/window/test.py: builds the port's window (port/window/*.c) with the
port's clang command for the 32-bit Linux host, builds its test program
(window_test.cpp) the way a game object is built (port/probe.py's
command: the msvc-elf target, the fastcall default, <xtl.h> from
port/platform), links them with the runtime's host code (port/runtime)
and runs one mode of the test a process. Run from the worktree root, with
Python 3 and clang:

    python3 port/window/test.py                      # build, screen, every mode
    python3 port/window/test.py --frame-file FILE    # also show a frame file of the graphics device
    python3 port/window/test.py --wine               # also the Windows backend under Wine, with no display
    python3 port/window/test.py --only keys,screen   # only what these names (and the parts of PARTS) need

No window ever reaches a display: every run has the window library's
off-screen or dummy video driver (both open nothing), DISPLAY and
WAYLAND_DISPLAY taken out of its environment and its runtime folder
(XDG_RUNTIME_DIR) a fresh empty one, so no driver can find a display
server either. The library's other parts are not started (window.c starts
its video part only). The Linux test program is linked with the linker's
wrapping of the host's clock call and its lock call
(window_test_calls.c), which count each call on the calling thread: off,
no-library, no-display and answer check that 1000 answers with no window open make
neither, with nothing timed. The modes:

  off          HALO2_PORT_WINDOW not set: nothing shown, nothing loaded
               (and no state file written)
  no-library   the library's file not there: one line, the run goes on;
               the state file (HALO2_PORT_WINDOW_STATE_FILE)
               holds "none: " and the line's words; one that cannot be
               written gets one line more and the run goes on
  no-display   the library's X11 driver with no DISPLAY: one line, the run
               goes on; the state file "none: " and the same words
  frames       frames presented and read back from the library's surface,
               on the off-screen and on the dummy driver; the window
               hidden (the library's own call: the test's drivers cannot
               minimise one) draws nothing and counts the frames as not
               drawn, its events still answered, and draws the next frame
               when shown again
  input        keys, mouse buttons, motion, wheel and focus through the
               library's event queue, read as the game reads its gamepad
  late-input   the whole game's order (the window first, the game's input
               start after it): every read of the window's port still goes
               through the window's call; a tap shorter than a frame arrives
  script, script-first, script-missing  a gamepad script
               (HALO2_PORT_GAMEPAD_SCRIPT) beside the window: the window
               leaves the script's port (the first) to it, opened before
               the game's input start or after it, and the script's presses
               reach the game through the window's frames; a script that
               cannot be read leaves the first port to the window
  keys, keys-missing  the window's scripted keyboard and mouse
               (HALO2_PORT_WINDOW_KEY_SCRIPT, README.md "A scripted
               keyboard and mouse") beside the runtime's scripted gamepad,
               the same steps on the game's reads through the default
               map: every read of the two ports gives the game the same
               state, on both drivers; then the mouse's speed, the wheel,
               the map's second keys and a press in seconds; a script
               that cannot be read is said once. With --wine also the same
               key script through the system's own calls: each read's
               state the Linux program's
  walk         the walk key (README.md "Your own keys"): the map's own element
               `walk`, left shift in the default map, makes the left
               stick's keys push it part of the way while it is held
               (HALO2_PORT_WINDOW_WALK, half the travel the game sees by
               default). Keys through the library's event queue on both
               drivers; the setting at a quarter, a tenth, nearly the end
               and the end; five values that are refused, each with one
               line; a map that names another walk key (and the mouse's
               motion on it, left out with a line); a map with none. The
               keys mode's twins hold the walk key too, against the
               gamepad script's stick at the same number
  map, map-file  a map from HALO2_PORT_WINDOW_MAP and from a file
  changes      a line of changes to the port's own map, by the keys and
               mouse buttons themselves, and the log's line for a part that
               cannot be used; with --wine the same line under Windows. The
               map's reading with every kind of slip is a program of its
               own, on both systems (window_test_map.c)
  aim, aim-map, aim-off, aim-unknown  aiming with the mouse itself
               (HALO2_PORT_WINDOW_MOUSE_AIM, README.md): made-up motion
               through the library's event queue, the game's read and then
               mouse_look.cpp on made-up records of one player
               (window_test_aim.cpp). The angle turned is the counts' at 30
               and 60 pictures a second, from a slow and a quick hand, zoomed
               and not; when the view may not turn it does not; and with the
               setting off the mouse is the right stick, as in the input mode
  beside       the keyboard's port beside a gamepad of the event-device backend
  cost         the window's own time a frame and a read, by its own account,
               and its showing's parts (the frame's copy, the drawing, the
               hand-over; the numbers are printed and kept in summary.txt)
  identical    every presented picture byte for byte: frames
               of noise with noise in their fourth bytes and their rows'
               room, both formats, at the window's first size, two of the
               player's sizes with bars, the first size again and a frame
               of another size; the whole picture as drawn read back after
               each (the surface's every byte, the fourth opaque; the
               renderer's read-back by its colours), on both drivers, the
               surface at scales 1 to 4 (dummy) and 1 and 2 (off-screen),
               the default renderer at 1 to 3 and the software renderer at
               1 and 2; a checksum of each picture goes to summary.txt, so
               two builds of the window can be held against each other
  rate         the frames a second in the window's lines of counts
               (HALO2_PORT_WINDOW_COUNTS), against the test's own clock and
               against the pause the test leaves between its frames
  summary      the frame's line in the counts: its number, the seconds
               since the window opened, its size, its pixels that are not
               black and the checksum of its colours, against numbers this
               script works out itself for frames made by a rule (black,
               one pixel, a pattern; the fourth bytes and the rows' room
               must not count)
  resize       the player's resizing (the library's own size call, as the
               window system's would be): the picture keeps its shape with
               black bars, every pixel checked; the window follows the
               frames' size until the player gives it another; a change
               of size in a frame's events shows the frame again at once.
               Also with HALO2_PORT_WINDOW_FIT=whole and
               HALO2_PORT_WIDESCREEN=1
  fullscreen   F11 and Alt+Enter switch full screen on and off (the keys
               never reach the game), the picture fitted there; also
               HALO2_PORT_WINDOW_FULLSCREEN=1 (fullscreen-start) and
               HALO2_PORT_WINDOW_FULLSCREEN_KEY=f10 and none (fullscreen-key)
  renderer     the two ways to draw (HALO2_PORT_WINDOW_RENDERER): the
               library's 2-D renderer (its frames read back before their
               hand-over to the display) and the window's surface, at
               scale 4; each setting on both drivers (auto, unset or
               named, takes the off-screen driver's accelerated renderer
               where the host has one, which the test asks the library
               first, apart from the window's code; the surface on the
               dummy driver, which has none; accelerated there says so
               once and draws on the surface; software is the library's
               software renderer on either),
               the frame at scale 4, another format and size, the
               player's sizes with bars, a change of size and the
               renderer's lost device in the events, full screen and
               back, 200 frames more, hidden and shown again. The other
               modes read the picture from the window's surface, so they
               run with HALO2_PORT_WINDOW_RENDERER=surface; cost runs both
               ways on the off-screen driver
  filter       the picture's filter (HALO2_PORT_WINDOW_FILTER, README.md
               "Sharp or smooth pixels"): linear and sharp each drawn by
               the window's surface (both drivers), the off-screen
               driver's accelerated renderer and the library's software
               renderer, sharp also with HALO2_PORT_WIDESCREEN=1;
               nearest by the accelerated renderer; an unknown word.
               Frames of noise at scale 4, in eight of the player's sizes
               (whole and other scales, smaller than the frame), frames
               of other sizes, the renderer's lost device and targets,
               full screen and back; every pixel read back as the window
               draws it and checked against the blend worked out again in
               the test (within 1.5 for the window's own drawing, 4 for
               an accelerated renderer, 10 for the library's software
               renderer, whose weights are coarser); the opening line
               names the filter, and an unknown word is said once
  vsync        the wait for the display's refresh (HALO2_PORT_WINDOW_VSYNC,
               README.md "Waiting for the display's refresh"): the
               library's software renderer on both drivers waits, by its
               own clock at the display's rate (31 frames timed: no faster
               than the refresh, by the test's clock and in the window's
               waiting hand-overs); the off-screen driver's accelerated
               renderer takes the wait (its buffer is never shown, so the
               time is not checked); the window's surface cannot wait and
               says so once; 0 and an unknown word (said once) wait for
               nothing. The opening line names the wait and the rate, the
               counts lines give the waiting hand-overs' time while the
               wait is asked for, a hidden window waits for nothing, and
               the picture is right after it is shown again
  made-up      no window library or system at all (made_up_runs):
               window_test_library.c on a library made up in the test (the
               mouse with and without the focus, the map's mark and files
               without a keyboard line, the lines said once, hours of play,
               each of the library's calls missing or failing, a library
               that cannot be loaded; and three threads under the race
               detector), window_test_system.c on a window system made up
               there (full screen from a maximised window and back, the
               pointer's room, the window held by its title bar), also
               without its placement calls and with them refused, each with
               the window on a thread of its own, on the presenting one and
               with the test's marks (HALO2_PORT_WINDOW_THREAD); and frames
               and the player's messages on the two threads at once under
               the race detector
  title        the game's frame rate in the title
               (HALO2_PORT_WINDOW_TITLE_RATE, README.md "The frame rate in
               the title"): 260 frames 10 ms apart, the last 110 hidden, on
               both drivers: each rate's title in its form, the library's
               own reading of it the same, the frames counted exactly (the
               hidden ones too), about once a second, each rate within a
               quarter of the test's own and none above the pauses'
               limit; unset, 0 and an unknown word (said once) leave the
               title the window's own; the opening line names it
  scale        HALO2_PORT_WINDOW_SCALE=auto: the largest whole scale whose
               window fits the display's free room (160 x 120 and 320 x 240
               frames on the dummy driver, the game's 640 x 480 on the
               off-screen one), and a frame of half the size followed at
               that scale
  close, quit  the window closed: the program ends as at Ctrl+C (the
               interrupt signal's default)
  close-handler, quit-handler  the same in a program with its own
               interrupt handler (on both drivers): the library left it
               in place, it runs once and the program goes on; the window
               hidden at once, the mouse let go, the gamepad plugged in
               with nothing held (what was held before, and what came in
               after the close in the same turn of the queue), no frame
               shown and no event taken after it
  answer       port_window_answer, the window answered within a long frame
               (README.md "Answered within a long frame"), on both drivers:
               with no frame and no read, 50 ms after the last events, an
               answer takes the waiting ones and the game's read has them;
               called again at once nothing; on another thread nothing; a
               frame of 2.5 s with the answer called every 20 ms keeps
               taking the events at most every 50 ms and says in the title
               that the game loads, and the window counts no
               stretch of half a second unanswered in it; 0.7 s with
               nothing taken counted as one such stretch; the
               close taken by an answer ends the window as at a frame; with
               no window (off, no library, no display) it does nothing
  events       the events' time by where they are taken and by part
               (README.md "Where the events' time goes"), on both
               drivers: frames and reads each take the events once, the
               parts lie inside their times, the messages counted by kind
               where they were taken (a read, then a frame), the read's
               answers as in input; in a pause the title's repeated text
               is given without the library's call. With --wine also the
               frames left to the next read in the game's rhythm, a tap
               after such a frame reaching the read, and the system's
               title calls counted by a stand-in
  interrupt, terminate  Ctrl+C's signal and the termination signal sent
               after the library started: each still ends the program
               (the library's own handlers stay off)
  frame-file   (with --frame-file) a frame file of the graphics device
               (HALO2_PORT_FRAME_FILE) shown and read back

Also checked without a build or a run of the game: demo.py's controls
table against the default map, what its dry run would set (the sound on,
but with --no-sound or in a check that shows nothing: the host output and a
queue within the limits the tree's sound takes, or none where the output's own
default is measured for the whole game, the Windows image's too; the link's
stand-in for stop 8, left out
where the game source fills the block itself, read in made-up game
files; no frame rate in the title by default; and where the
physics library's start-up values come from), its refusal in a tree
whose graphics device does not call the window, the lines it picks out
of a run's logs,
and its ways out (an interrupt goes to the running game and the link ends its run as
usual; with no game yet it stops the link), with stand-ins for the link
and the game. Whether the window opens (README.md, "Whether
the window opened"): demo.py's search for the window library's 32-bit
form (made-up library files, so it reads the same on a host without the
library), its dry run's word on it and its refusal to run without it, and
the window's state file read while the run goes, with a stand-in link
whose stand-in game writes it: a window that could not open ends the run
as Ctrl+C does and is said last with what to do (status 4), an open one
is said at once. The frames modes check the state file's "open: " line
too, and with --wine the Windows program's frames and no-display modes
check theirs, written by a Windows path. What draws the game
(README.md, "Which graphics card draws"): the program demo.py lists the
graphics devices with, against a stand-in for the host's Vulkan loader
(window_test_vulkan.c), the device a run takes and what a player without
a card's 32-bit driver is told, all with made-up devices, cards and
drivers.

With --wine the Windows backend on the system's own window calls
(window_system.c) runs too, under Wine and still with no display: the
window's Windows objects and window_test_windows.c are linked with the
runtime's host layer and Windows start-up (lld-link, import libraries made
from the export lists of Wine's DLLs) and run on a desktop of Wine's own
that has no display driver ("explorer /desktop=NAME,SIZE,null"), where a
window opens, takes drawing and gives its pixels back. The program ends
itself (a 90 s watchdog of its own); nothing of Wine is ever stopped, and
it runs only in a prefix that needs no update (port/probe.py's
wine_ready). Its modes: frames, input, close on that desktop, and
no-display on Wine's ordinary desktop, which has no display here. Its
close also checks, in an exit-time function of the test's that the
close's exit runs, that the window was hidden, the mouse let go and the
gamepad's state nothing held.

With --wine the Windows test also resizes the window (the system's own
size call, as the player's drag), switches full screen with F11 and
Alt+Enter, and presses Alt alone (the system's menu must not hold the
window's messages); with HALO2_PORT_WIDESCREEN=1 (wide) checks the wide
picture in the window, in a size of the player's and in full screen; and
with HALO2_PORT_WINDOW_SCALE=auto (scale-auto) checks the scale against the work area and the window's place in it;
fullscreen-display checks that full screen is kept over the display's own
size (README.md, "Full screen and the display's size") and that a
minimised window draws nothing (each frame counted as not drawn), and
during its hold starts a second program of Wine's (the display mode) on another
desktop, the moment the display can read as another program's.
display-fail and display-none hand the backend's five calls for the
display's place and the free room to stand-ins of the test's
(port_window_system_stand_in) that fail one at a time, all at once, or
give a place of the test's, and check each step of the display's rule:
the free room and full screen's place from the step that still gives
one, the last reading that gave a size when none does, full screen
refused while none ever has. cut makes those calls fail and cuts the
window to nothing with the system's own size call, as Wine's system did
while another program of its prefix started: the window must leave it
while the display reads no size, ask for its size again once it reads
one (and say so once), and keep the player's own size. script sets
HALO2_PORT_GAMEPAD_SCRIPT by its Windows path: the window leaves the
first port to the script. filter-linear and filter-sharp run the filter
mode with that word: a frame of noise at scale 2 and in four of the
player's sizes, each pixel read back from the window and checked against
the blend worked out again in the test (the system backend hands the
window's own blended drawing to the window one to one). vsync runs the
frames mode with HALO2_PORT_WINDOW_VSYNC=1: the system's calls add no
wait for the display's refresh, and one line says so. title runs with
HALO2_PORT_WINDOW_TITLE_RATE=1: the system's own reading of the window's
text gives each rate the window set, the minimised window's frames
counted too. The programs of one Wine prefix share the display's size,
which reads as none for a moment while another of them starts; the test
program writes a line each time it does, and a mode with a check that
failed in a run with such a moment is run again (three runs at most, with
a note), while one that failed without stands.

On a host without the window library the modes that need it are reported
as skipped and the rest must pass. Also: the window's C files compile for
Windows with the port's Windows command (port/probe.py's WINDOWS_PORT_CC,
the runtime's host layer headers first, as port/link.py builds them), and
two screens: no object names a window library or system window call as an
import (all are loaded at run time), and every name the window defines
begins with port_window_. Output: build/port/window/ (objects, the
program, each mode's output, summary.txt).
"""

import argparse
import ast
import concurrent.futures
import contextlib
import fcntl
import importlib.util
import io
import json
import os
import pathlib
import pty
import re
import select
import shutil
import signal
import struct
import subprocess
import sys
import termios
import threading
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
WINDOW = ROOT / "port" / "window"
OUT = ROOT / "build" / "port" / "window"
sys.path.append(str(ROOT / "port"))
import test_settings  # noqa: E402  (port/test_settings.py)

# the window's host code: the host's own 32-bit ABI, the stack realigned on
# entry (the game's code keeps it 4-byte aligned, as Microsoft's ABI does),
# floating point in the SSE registers as the port's link builds every port
# C object on Linux (not the x87 stack, clang's default for this target).
# A literal list: the port's link reads it (port/link.py, folder_c_command)
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-g", "-mstackrealign", "-msse2",
              "-mfpmath=sse", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Iport/platform"]
LINK = ["clang", "--target=i686-linux-gnu", "-no-pie"]
GAME_STD = "gnu++11"
LIBRARY = "libSDL2-2.0.so.0"
# the library's video drivers that put nothing on a display
SAFE_DRIVERS = ("offscreen", "dummy")
# a library file that is not there
ABSENT_LIBRARY = "libport-window-absent.so.0"
# the library's names, none of which an object may import: window_library.c
# loads the library where it is there
LOADED_NAME_RE = re.compile(r"^(?:__imp_)?_?(SDL_\w+)(?:@\d+)?$")
# the system's calls that window_system.c looks up while it runs, all of them
# newer than the oldest Windows the program starts on: every other one is
# imported (a name kept as text is what a virus scanner stops at)
LOOKED_UP = {"SetProcessDpiAwarenessContext", "GetDpiForWindow", "GetDpiForSystem", "AdjustWindowRectExForDpi"}
# the ways to hear keys that are another program's, which no file may name
OTHERS_KEYS_RE = re.compile(r"GetAsyncKeyState|SetWindowsHook|RegisterHotKey|GetKeyboardState")
# what the runtime's gamepad backend reads its maps and pads from, and the
# window's own settings: out of every run's environment
CLEARED = ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET", "SDL_VIDEODRIVER", "SDL_VIDEO_DRIVER",
           "SDL_GAMECONTROLLERCONFIG", "SDL_GAMECONTROLLERCONFIG_FILE", "SDL_GAMECONTROLLER_IGNORE_DEVICES",
           "SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "HALO2_PORT_GAMEPAD_MAP", "HALO2_PORT_GAMEPAD_MAP_FILE",
           "HALO2_PORT_GAMEPAD_SCRIPT", "HALO2_PORT_GAMEPAD_SWAP_XY", "HALO2_PORT_GAMEPADS",
           "SDL_VIDEO_ALLOW_SCREENSAVER", "SDL_RENDER_VSYNC")

# --wine: the Windows test program, the C library DLL it links against,
# the system DLLs its objects import from, its modes, and the status of a
# program the system's Ctrl+C ended (the window's close gives the same)
WINDOWS_TEST = "window_test_windows.c"
# the Linux test program's counts of two host calls on the
# calling thread (window_test_calls.c), the calls wrapped by the linker in
# every object of the program
TEST_CALLS = "window_test_calls.c"
TEST_WRAPPED = ("clock_gettime", "pthread_mutex_lock")
# the game's side of the aim mode: made-up records under mouse_look.cpp, and
# the one function of the game's own that it calls there (its file has others,
# which the linker leaves out)
TEST_AIM = ("port/window/window_test_aim.cpp", "src/player_control_view.cpp")
# a stand-in for the host's Vulkan loader, for demo.py's word on
# what will draw the game (demo_cards)
TEST_VULKAN = "window_test_vulkan.c"
# the window library with a renderer that
# can fail for a while (window_test_lost.c), on Linux
TEST_LOST = "window_test_lost.c"
# two programs with everything outside the window's own
# files made up, so they run on any Linux host and a call can fail when a
# check needs it (made_up_runs): the library backend and the common part, on
# a made-up window library and clock; the Windows backend's file, on a
# made-up window system. The calls the first takes from the window's objects
TEST_LIBRARY = "window_test_library.c"
TEST_SYSTEM = "window_test_system.c"
# long random walks of a made-up player over each backend, always from the
# same seeds: the window system's with each way of taking its messages, the
# library's with a renderer and on the window's own surface
TEST_WALK = "window_test_walk.c"
TEST_LIBRARY_WALK = "window_test_library_walk.c"
WALK_STEPS = 1500
WALK_SEEDS = {"walk": (1, 2, 3, 4, 5, 6), "library_walk": (1, 2, 3)}
TEST_LIBRARY_WRAPPED = ("clock_gettime", "dlopen", "dlsym", "dlclose", "dlerror")
# the watch on the program's addresses (window_room.c)
# with a made-up game: a program a case, each with its setting
TEST_ROOM = "window_test_room.c"
ROOM_CASES = (("off", "0"), ("bad", "x"), ("campaign", ""), ("stuck", ""), ("shared", ""), ("shared-end", ""),
              ("menu", ""), ("refused", ""), ("driver", ""), ("driver-room", ""), ("driver-gone", ""), ("sleep", ""),
              # the player's close: in a campaign level it waits for the save
              ("close", ""), ("close-again", ""), ("close-menu", ""), ("close-stuck", ""), ("close-now", ""),
              ("close-off", "0"), ("close-hung", ""), ("close-hung-long", ""),
              # and with other machines in the session until they are told
              ("close-others", ""), ("close-lobby", ""), ("close-alone", ""), ("close-deaf", ""), ("others-room", ""),
              # and the level's time, which taps wait for
              ("ticks", ""))
# the map of keys alone (window_map.c), on both systems
TEST_MAP = "window_test_map.c"
WINE_C_LIBRARY = "msvcrt"
# how often a mode is run in all when a check failed while the
# display Wine's programs share read no size, and the test program's line
# for each time it did (wine_checks)
WINE_TRIES = 3
MOMENT_RE = re.compile(r"^MOMENT display ", re.M)
WINE_SYSTEM_LIBRARIES = ("kernel32", "ntdll", "winmm", "user32", "gdi32", "imm32")
WINE_MODES = ("no-display", "frames", "input", "resize", "wide", "scale-auto", "fullscreen-display", "display-fail",
              "display-none", "cut", "script", "filter-linear", "filter-sharp", "vsync", "title", "close", "answer",
              "events", "keys", "changes", "walk", "walk-quarter", "pc", "pc-old", "pc-refused",
              "session-end", "text-window-front", "text-window-owner", "text-window-key", "text-window-late")
# the window's own thread (README.md, "Held
# by its title bar"). The modes above post a message and look at the next
# frame's or read's answer, so they run with the events taken there: once by
# the presenting thread (HALO2_PORT_WINDOW_THREAD=0), and, named with OWN,
# once by the window's own thread at a mark each taking waits for
# (HALO2_PORT_WINDOW_THREAD=wait). The held modes run that thread as a player
# has it, and once more without it, where the old stop must show
OWN = "+own"
WINE_MODES += tuple(mode + OWN for mode in WINE_MODES if mode not in ("no-display", "answer"))
# what a held mode is started with (None: nothing set, the thread is there)
HELD_MODES = {"held": None, "held-old": "0", "held-pc": "yes", "close-held": None, "close-held-old": "0"}
WINE_MODES += tuple(HELD_MODES)
# the line of the window's own thread and the system's loops, under each
# line of counts
THREAD_RE = re.compile(r"^port window: (the window's own thread|no thread of the window's own): (\d+) messages since the "
                       r"last line, ([\d.]+) ms in them; held by its title bar, a border or its menu (\d+) times so far, "
                       r"([\d.]+) s, (\d+) frames shown meanwhile( \(held now\))?$")
# the pc modes: a map whose bindings show
# the keys two of which share a code, one only European keyboards have,
# the walk key and the wheel
PC_MAP = ("keyboard,pc,a:pause,b:numlock,x:lctrl,y:wheelup,start:key100,dpup:up,"
          "dpdown:key135,dpleft:key104,dpright:key137,back:key115,-lefty:w,+lefty:s,walk:lshift,"
          "rightx:mousex,righty:mousey,lefttrigger:mouseright,righttrigger:mouseleft,platform:Windows,")
WINDOWS_CLOSE_STATUS = 0xC000013A
# the changes mode: a line as a player writes it, with one slip
CHANGES = "lefttrigger:f, White : V, rightstick:mouseright, blak:b"


def changes_check(lines, where):
    """the log's lines of the changes mode"""
    slips = [line for line in lines if ' is left out: ' in line]
    ok = len(slips) == 1 and slips[0].startswith('port window: map: "blak:b" is left out: ') and "a, b, x, y, black" in slips[0] and \
        any('map "default, changed" (33 bindings)' in line for line in lines)
    return ("PASS" if ok else "FAIL", where, "changes: the log names the part that cannot be used and the buttons there are, and "
            "the opening line says that the map was changed")


# the map lines of the map mode: a gamepad's line (left alone), a first
# keyboard line, then the one that rules, with two pairs that bind
# nothing the window knows
MAP_LINES = "\n".join([
    "03000000de2800000112000001000000,Some pad,a:b0,b:b1,platform:Linux,",
    "keyboard,first,a:space,",
    "keyboard,test map,a:k,start:enter,+leftx:right,b:key6,righttrigger:mouse5,righty:mousey~,guide:h,"
    "space,y:nosuchkey,platform:Linux,",
    "keyboard,for Windows,a:w,platform:Windows,"])
# the script modes' gamepad script: start held from 0.3 s to 0.9 s after
# the game's input start
SCRIPT_LINES = "# the window test's gamepad script\n0.3   press start-button 0.6\n"


# the walk key (README.md "Your own keys"): what a held key of the
# left stick gives with the walk key down, for a part of the stick's travel
# as the game sees it: past the game's dead zone (9000 of 32767 on each
# axis, input_gamepads.cpp), cut to a whole number as window.c cuts it; at
# 1 the end, as without the key
def walk_value(part):
    return 32767 if part >= 1 else int(9000 + part * (32767 - 9000))


# the default half as the gamepad script's stick number (-1 to 1 of 32767,
# which that script rounds to the nearest whole number)
WALK_STICK = "%.6f" % (walk_value(0.5) / 32767.0)
# the walk mode's maps: another walk key (caps lock, position 57) with the
# mouse's motion on the element too, which binds nothing; and no walk key
WALK_MAP = "keyboard,walk test,-lefty:w,+lefty:s,-leftx:a,+leftx:d,walk:capslock,walk:mousex,-righty:i,+rightx:l," \
           "a:space,dpup:up,righttrigger:mouseleft,"
WALK_MAP_NONE = "keyboard,no walk,-lefty:w,+lefty:s,-leftx:a,+leftx:d,-righty:i,+rightx:l,a:space,dpup:up," \
                "righttrigger:mouseleft,"
WALK_REFUSED = ("2", "0", "half", "-0.5", "0.5x")
MAP_FILE_LINES = "# a keyboard map: the last keyboard line rules\nkeyboard,early,x:e,\nkeyboard,file map,x:a,\n"
# the keys mode (README.md "A scripted keyboard and mouse"): the
# same steps for the runtime's scripted gamepad (port 0) and for the
# window's scripted keyboard and mouse (port 1), timed on the game's reads:
# (time, the gamepad script's action, the key script's). The key script's
# words are the default map's keys for the gamepad's: every button, both
# ends of every stick axis (each move one key down or up), two at once.
KEYS_TWINS = (
    ("4r", "press start-button 3r", "press escape 3r"),
    ("+5r", "press a-button 4r", "press space 4r"),
    ("+6r", "tap dpad-down", "tap down"),
    ("+2r", "tap dpad-down", "tap down"),
    ("+3r", "tap dpad-up", "tap up"),
    ("+3r", "tap dpad-left", "tap left"),
    ("+3r", "tap dpad-right", "tap right"),
    ("+3r", "press b-button 2r", "press q 2r"),
    ("+4r", "press x-button 2r", "press e 2r"),
    ("+4r", "press y-button 2r", "press 1 2r"),
    ("+4r", "press black-button 2r", "press g 2r"),
    ("+4r", "press white-button 2r", "press f 2r"),
    ("+4r", "press left-trigger 2r", "press mouseright 2r"),
    ("+4r", "press right-trigger 2r", "press mouseleft 2r"),
    ("+4r", "press back-button 2r", "press tab 2r"),
    ("+4r", "press left-thumb 2r", "press lctrl 2r"),
    ("+4r", "press right-thumb 2r", "press mousemiddle 2r"),
    ("+4r", "stick left 0 1", "down w"),
    ("+2r", "stick left -1 1", "down a"),
    ("+2r", "stick left -1 0", "up w"),
    ("+2r", "stick left -1 -1", "down s"),
    ("+2r", "stick left 0 -1", "up a"),
    ("+2r", "stick left 1 -1", "down d"),
    ("+2r", "stick left 1 0", "up s"),
    ("+2r", "stick left 0 0", "up d"),
    ("+2r", "stick right 0 1", "down i"),
    ("+2r", "stick right 1 1", "down l"),
    ("+2r", "stick right 1 0", "up i"),
    ("+2r", "stick right 1 -1", "down k"),
    ("+2r", "stick right 0 -1", "up l"),
    ("+2r", "stick right -1 -1", "down j"),
    ("+2r", "stick right -1 0", "up k"),
    ("+2r", "stick right 0 0", "up j"),
    ("+2r", "down right-trigger", "down mouseleft"),
    ("+1r", "down left-trigger", "down mouseright"),
    ("+2r", "up right-trigger", "up mouseleft"),
    ("+1r", "up left-trigger", "up mouseright"),
    ("+2r", "press a-button 3r", "press space 3r"),
    ("+1r", "stick left 0 1", "down w"),
    ("+3r", "stick left 0 0", "up w"),
) + tuple((t, pad.replace("H", WALK_STICK), keys) for t, pad, keys in (
    # the walk key (README.md "Your own keys"; left shift in the
    # default map): while it is down the left stick's keys push it half the
    # travel the game sees, which the gamepad script gives as the stick's
    # own number H (WALK_STICK); the key alone moves nothing, and let go
    # with D down the stick is at its end again
    ("+2r", "stick left 0 0", "down lshift"),
    ("+1r", "stick left 0 H", "down w"),
    ("+2r", "stick left -H H", "down a"),
    ("+2r", "stick left -H 0", "up w"),
    ("+2r", "stick left -H -H", "down s"),
    ("+2r", "stick left 0 -H", "up a"),
    ("+2r", "stick left H -H", "down d"),
    ("+2r", "stick left H 0", "up s"),
    ("+2r", "stick left 1 0", "up lshift"),
    ("+2r", "stick left H 0", "down lshift"),
    ("+2r", "stick left 0 0", "up d"),
    ("+1r", "stick left 0 0", "up lshift"),
)) + (
    ("+2r", "down x-button", "down e"),
    ("+2r", "release", "release"),
)
# the key script's steps with no twin: the mouse's motion (pixels a second,
# right and down), the wheel, the map's second keys, a press in seconds
KEYS_ALONE = (
    "+6r mouse 500 0", "+10r mouse 0 0", "+4r mouse 0 -250", "+10r mouse 0 0", "+4r wheel up", "+6r wheel down",
    "+6r press enter 2r", "+4r press backspace 2r", "+4r press r 2r", "+4r press c 2r", "+4r press z 2r   # a comment",
    "+0.3 press q 0.2",
)
# and eight lines it cannot read, each left out with a line that says why
KEYS_REFUSED = ("12 jump space", "soon press space", "5 press nokey", "5 mouse 3", "5 press space 0", "2.5r tap up",
                "5 wheel sideways", "7")


def keys_scripts():
    """the keys mode's two scripts: (the gamepad script's text, the key
    script's)"""
    return ("# the keys mode's gamepad script (port 0)\n" + "".join("%s %s\n" % (t, pad) for t, pad, _ in KEYS_TWINS),
            "# the keys mode's key script (the window's port)\n\n" +
            "".join("%s %s\n" % (t, keys) for t, _, keys in KEYS_TWINS) +
            "".join(line + "\n" for line in KEYS_ALONE + KEYS_REFUSED))


# a read's state as the keys mode writes it (both test programs): its
# number, the digital buttons, the eight analog buttons, the four stick axes
STATE_RE = re.compile(r"^STATE (\d+) ([0-9a-f]{4}) ([0-9a-f]{16}) (-?\d+) (-?\d+) (-?\d+) (-?\d+)$", re.M)


def key_states(text):
    """the reads' states of a keys run, in order, up to the last read with
    the right stick pressed (bit 0x80: the last step timed on the game's
    reads; the press after it is timed in seconds), and those after it"""
    states = [(m.group(2), m.group(3)) + tuple(int(m.group(i)) for i in (4, 5, 6, 7)) for m in STATE_RE.finditer(text)]
    last = max([i for i, state in enumerate(states) if int(state[0], 16) & 0x80], default=-1)
    return states[:last + 1], states[last + 1:]


def key_states_differ(ours, theirs):
    """the first read at which two runs of the same key script differ, or
    None: the buttons and the left stick the same at each read. The right
    stick is the mouse's measured speed, the same too, but it may begin or
    end one read earlier or later: a program with a thread of its own for
    the window, on a busy host, has the motion ready before the read it was
    scripted for (6 of 45 such runs, load 90)"""
    if len(ours) != len(theirs):
        return "%d reads against %d" % (len(ours), len(theirs))
    for number, (a, b) in enumerate(zip(ours, theirs), 1):
        if a[:2] != b[:2]:
            return "read %d: buttons %s %s against %s %s" % (number, a[0], a[1], b[0], b[1])
        # (a stick all the way over is a key's, which comes at its read)
        near = ours[max(number - 2, 0):number + 1] if max(map(abs, a[4:] + b[4:])) < 32767 else [a]
        if a[2:4] != b[2:4] or b[4:] not in [state[4:] for state in near]:
            return "read %d: sticks %s against %s" % (number, a[2:], b[2:])
    return None


def key_state_checks():
    """the comparison itself, on made-up runs: what it must let pass and
    what it must not"""
    rest, right, up = ((("0000", "0" * 16, 0, 0) + axes) for axes in ((0, 0), (20883, 0), (0, 14941)))
    key, end = ("0000", "ff" + "0" * 14, 0, 0, 0, 0), ("0000", "0" * 16, 0, 0, 32767, 0)
    ours = [rest] * 3 + [key] * 2 + [rest] * 3 + [end] * 2 + [rest] * 3 + [right] * 5 + [rest] * 3 + [up] * 5 + [rest] * 2
    speed, turn = ours.index(right), ours.index(up)

    def changed(**reads):
        made = list(ours)
        for name, state in reads.items():
            made[int(name[1:])] = state
        return made
    cases = [("the same reads", ours, True),
             ("a speed that begins one read late", changed(**{"r%d" % speed: rest}), True),
             ("one that ends one read late", changed(**{"r%d" % (speed + 5): right}), True),
             ("both speeds one read early", changed(**{"r%d" % (speed - 1): right, "r%d" % (speed + 4): rest,
                                                       "r%d" % (turn - 1): up, "r%d" % (turn + 4): rest}), True),
             ("a speed two reads late", changed(**{"r%d" % speed: rest, "r%d" % (speed + 1): rest}), False),
             ("another speed", changed(**{"r%d" % (speed + 2): ("0000", "0" * 16, 0, 0, 20000, 0)}), False),
             ("a gap in a speed", changed(**{"r%d" % (speed + 2): rest}), False),
             ("a key one read late", changed(r3=rest), False),
             ("a stick's end from a key one read late", changed(r8=rest), False),
             ("one read fewer", ours[:-1], False)]
    wrong = [what for what, theirs, passes in cases if (key_states_differ(ours, theirs) is None) != passes]
    return [("PASS" if not wrong else "FAIL", "keys", "the comparison of two runs' reads lets a mouse's speed begin or end "
             "one read early or late and nothing else (%d made-up pairs; wrong: %s)" % (
                 len(cases), ", ".join(wrong) or "none"))]


# --only NAME: the runs asked for alone. A name takes the run of that name
# and those whose names go on after it with "-" or "+" (keys: keys-dummy,
# keys-offscreen, keys, keys+own); the parts with no run of a name of their
# own go by the names below
ONLY = []
ONLY_USED = set()
PARTS = ("demo", "made-up", "play", "windows-room", "windows-map", "screen")
# a run another run is held against
ONLY_NEEDS = {"keys+own": "keys-dummy", "keys": "keys-dummy"}


def asked_for(name, whole=False):
    """whether the run NAME was asked for; whole: a part of several runs,
    wanted too when one of its runs was named"""
    if not ONLY:
        return True
    used = [only for only in ONLY if name == only or name.startswith((only + "-", only + "+")) or
            whole and only.startswith(name + "-")]
    ONLY_USED.update(used)
    return bool(used) or any(need == name for only, need in ONLY_NEEDS.items() if only in ONLY)


class Checks(list):
    """the checks of the runs asked for: run_mode turns `dropping` on at a
    run that was not, and what is read out of it then counts for nothing"""
    dropping = False

    def append(self, check):
        if not Checks.dropping:
            list.append(self, check)

    def __iadd__(self, checks):
        if not Checks.dropping:
            list.extend(self, checks)
        return self

    def take(self, checks):
        """the checks of a function that left out its own runs' already"""
        Checks.dropping = False
        list.extend(self, checks)


def run(cmd, log, **kw):
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace", **kw)
    log.append("$ " + " ".join(str(c) for c in cmd) + "\n" + p.stdout + p.stderr)
    return p


def literal(path, name):
    """a literal list assigned at a Python file's top level (read, not run)"""
    tree = ast.parse(path.read_text())
    for node in tree.body:
        if isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == name for t in node.targets):
            return ast.literal_eval(node.value)
    return None


def load_probe():
    sys.dont_write_bytecode = True
    spec = importlib.util.spec_from_file_location("port_probe", ROOT / "port" / "probe.py")
    probe = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(probe)
    return probe


def game_cxx(probe):
    """the probe's command for a game object, -fsyntax-only replaced by -O1"""
    settings = argparse.Namespace(compiler="clang", cc="fastcall", std=GAME_STD, target="msvc-elf",
                                  compat="port/compat", platform="port/platform", host_dirs=[], game_build=True)
    cmd = probe.command(settings, "-", OUT)
    return [c for c in cmd[:-1] if c != "-fsyntax-only"] + ["-O1"]


def nm_tool():
    for tool in ("llvm-nm", "llvm-nm-18", "nm"):
        if shutil.which(tool):
            return tool
    sys.exit("test.py: no nm tool found")


def symbols(obj, undefined, weak=True):
    """the names an object needs, or those it defines; weak=False leaves out
    the ones it defines only for a program that has none (window_room.c)"""
    p = subprocess.run([nm_tool(), "-u" if undefined else "--defined-only", "-g", obj], capture_output=True, text=True)
    lines = [line.split() for line in p.stdout.splitlines() if line.strip()]
    return [words[-1] for words in lines if weak or words[-2] not in ("W", "V")]


def window_sources():
    return sorted(p for p in WINDOW.glob("*.c") if "_test" not in p.name)


def window_files(*without):
    """the same for a compiler's command, but for these: a test that has them in a file of its own, or another system's"""
    return ["port/window/" + p.name for p in window_sources() if p.name not in without]


def build(log):
    """the program: (path, list of problems)"""
    probe = load_probe()
    problems = []
    objs = []
    (OUT / "obj").mkdir(parents=True, exist_ok=True)
    runtime_cc = literal(ROOT / "port" / "runtime" / "test.py", "RUNTIME_CC")
    for src in sorted((ROOT / "port" / "runtime").glob("*.c")):
        if "_test" in src.name:
            continue
        obj = OUT / "obj" / ("runtime_" + src.stem + ".o")
        p = run(runtime_cc + ["-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
        if p.returncode != 0:
            problems.append("the runtime's %s did not compile" % src.name)
        objs.append(str(obj))
    compat = ROOT / "port" / "compat" / "msvc_runtime.c"
    if compat.exists():
        obj = OUT / "obj" / "compat_msvc_runtime.o"
        p = run(["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-c", str(compat), "-o", str(obj)], log)
        if p.returncode != 0:
            problems.append("the compiler layer's msvc_runtime.c did not compile")
        objs.append(str(obj))
    window_objs = []
    for src in window_sources():
        obj = OUT / "obj" / ("window_" + src.stem + ".o")
        p = run(RUNTIME_CC + ["-Werror", "-c", str(src.relative_to(ROOT)), "-o", str(obj)], log)
        if p.returncode != 0:
            problems.append("%s did not compile for Linux: %s" % (src.name, p.stderr.strip()[-600:]))
        window_objs.append(str(obj))
    # the test's counts of the host's clock reads and lock
    # takings on the calling thread (window_test_calls.c), through the
    # linker's wrapping of the two calls (TEST_WRAPPED)
    calls_obj = OUT / "obj" / "window_test_calls.o"
    p = run(RUNTIME_CC + ["-Werror", "-c", "port/window/" + TEST_CALLS, "-o", str(calls_obj)], log)
    if p.returncode != 0:
        problems.append("%s did not compile: %s" % (TEST_CALLS, p.stderr.strip()[-600:]))
    test_obj = OUT / "obj" / "window_test.o"
    p = run(game_cxx(probe) + ["-Iport/runtime", "-c", "port/window/window_test.cpp", "-o", str(test_obj)], log)
    if p.returncode != 0:
        problems.append("window_test.cpp did not compile: %s" % p.stderr.strip()[-1500:])
    aim_objs = []
    for src in TEST_AIM:
        aim_objs.append(str(OUT / "obj" / (os.path.basename(src) + ".o")))
        p = run(game_cxx(probe) + ["-ffunction-sections", "-c", src, "-o", aim_objs[-1]], log)
        if p.returncode != 0:
            problems.append("%s did not compile: %s" % (src, p.stderr.strip()[-1500:]))
    exe = OUT / "window_test"
    if not problems:
        wrap = ["-Wl,--wrap=" + name for name in TEST_WRAPPED]
        p = run(LINK + wrap + ["-Wl,--gc-sections", str(test_obj), str(calls_obj)] + aim_objs + window_objs + objs +
                ["-lm", "-lpthread", "-ldl", "-o", str(exe)], log)
        if p.returncode != 0:
            problems.append("the test did not link: %s" % p.stderr.strip()[-1500:])
    return exe, window_objs, problems, probe


def windows_build(probe, log):
    """the window's C files compiled for Windows as port/link.py's Windows
    mode builds the port's other C files: (objects, problems)"""
    cc = getattr(probe, "WINDOWS_PORT_CC", None)
    headers = getattr(probe, "WINDOWS_HOST_HEADERS", "port/runtime/windows")
    if not cc:
        return [], ["port/probe.py names no Windows command (WINDOWS_PORT_CC)"]
    objs, problems = [], []
    (OUT / "windows").mkdir(parents=True, exist_ok=True)
    for src in window_sources():
        obj = OUT / "windows" / (src.stem + ".obj")
        cmd = [c for c in cc if c != "-w"] + ["-I" + headers, "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror",
                                               "-c", str(src.relative_to(ROOT)), "-o", str(obj)]
        p = run(cmd, log)
        if p.returncode != 0:
            problems.append("%s did not compile for Windows: %s" % (src.name, p.stderr.strip()[-600:]))
        objs.append(str(obj))
    return objs, problems


def names_check():
    """the names a player may write in a line of keys: README.md's two tables have each one of window_map.c and no other, and the
    player's page (port/link/player_folder.py) no other"""
    code = (WINDOW / "window_map.c").read_text()
    known = {name for pair in re.findall(r'\{"([^"]+)", "([^"]+)"\}', code) for name in pair} | \
        set(re.findall(r'\{"(\w+)", PORT_WINDOW_\w+, \d+\}', code))
    numbered = re.compile(r"[a-z0-9]|f\d+|kp\d|key(N|\d+)")      # (told as "a to z" and the like)
    guide = (WINDOW / "README.md").read_text()
    guide = guide[guide.index("| Button | The game's |"):guide.index("The key for the full screen can be no button's")]
    told = {name.rstrip("~") for name in re.findall(r"`([^` ]+)`", guide) if not name.startswith("HALO2_")}
    told |= {name.replace("leftstick", "rightstick") for name in told if name.startswith("leftstick")}      # ("the same with rightstick")
    page = (ROOT / "port" / "link" / "player_folder.py").read_text()
    page = page[page.index("    The buttons    a, b,"):page.index("When a key does not do what you wrote")]
    page = {word for word in re.findall(r"\w+", re.sub(r"\([^)]*\)|The (buttons|keys)|the same", "", page)) if word not in ("to", "and", "with")}
    wrong = sorted({name for name in known ^ told if not numbered.fullmatch(name)} | {name for name in page - known if not numbered.fullmatch(name)})
    return ("PASS" if known and page and not wrong else "FAIL", "screen", "the names of the buttons and keys are the same in window_map.c, "
            "in the guide and on the player's page (%d; others: %s)" % (len(known), ", ".join(wrong) or "none"))


def demo_module():
    """demo.py's own functions and names"""
    spec = importlib.util.spec_from_file_location("port_window_demo", WINDOW / "demo.py")
    demo = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(demo)
    return demo


def demo_checks(log, notes):
    """demo.py without a build or a run: its controls table against the
    default map in window_map.c, and what its dry run says it would set"""
    checks = []
    demo = demo_module()
    m = re.search(r'port_window_default_map\[\] =((?:\s*"[^"]*")+);', (WINDOW / "window_map.c").read_text())
    default = [pair for pair in "".join(re.findall(r'"([^"]*)"', m.group(1))).split(",")[2:] if pair] if m else []
    table = [pair for _, pairs, _, _ in demo.CONTROLS for pair in pairs]
    checks.append(("PASS" if default and sorted(default) == sorted(table) else "FAIL", "demo",
                   "demo.py's controls table has the default map's pairs, all %d of them and no other" % len(default)))
    data = OUT / "demo-data"
    (data / "maps").mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    for name in list(env):
        if name in CLEARED or name.startswith("HALO2_PORT"):
            env.pop(name)
    env.update(HALO2_PORT_SOUND_OUTPUT="pulse", HALO2_PORT_GAMEPAD_SCRIPT="presses.txt", LC_ALL="C")
    # demo.py looks for the window library's 32-bit form before
    # it builds; the checks below name a made-up one (an ELF header alone),
    # so they read the same on a host without the library
    made_up_library = OUT / "demo-library" / "made-up-32" / WINDOW_LIBRARY_NAME
    made_up_elf(made_up_library, 32, 3)
    env[WINDOW_LIBRARY_SETTING] = str(made_up_library)
    dry = [sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data)]
    p = run(dry, log, env=env)
    checks.append(("PASS" if p.returncode == 2 and "no display" in p.stderr and not p.stdout else "FAIL", "demo",
                   "demo.py refuses to start where there is no display (exit %d)" % p.returncode))
    p = run(dry + ["--driver", "dummy"], log, env=dict(env, DISPLAY=":port-window-test-no-such-display"))
    lines = p.stdout.splitlines()
    checks.append(("PASS" if "Ctrl+C skips both steps" in p.stdout else "FAIL", "demo",
                   "demo.py warns that Ctrl+C skips the campaign save and session exit"))
    taken = next((line for line in lines if "taken out of the run's environment" in line), "")
    checks.append(("PASS" if p.returncode == 0 and "  HALO2_PORT_WINDOW=1" in lines and
                   "  HALO2_PORT_WINDOW_SCALE=auto" in lines and "  HALO2_PORT_GRAPHICS=vulkan" in lines else "FAIL",
                   "demo", "demo.py's dry run: the window on at the largest scale that fits the display, the faster "
                   "drawing path"))
    p3 = run(dry + ["--driver", "dummy", "--scale", "3"], log, env=env)
    p0 = run(dry + ["--driver", "dummy", "--scale", "0"], log, env=env)
    checks.append(("PASS" if p3.returncode == 0 and "  HALO2_PORT_WINDOW_SCALE=3" in p3.stdout.splitlines() and
                   p0.returncode == 2 and "--scale is auto or a whole number" in p0.stderr else "FAIL", "demo",
                   "demo.py's --scale: a whole number is passed on as it is, 0 refused"))
    checks.append(("PASS" if all(name in taken for name in ("HALO2_PORT_SOUND_OUTPUT", "HALO2_PORT_GAMEPAD_SCRIPT"))
                   else "FAIL", "demo", "demo.py's dry run: the sound's switch and a scripted gamepad are taken out"))
    checks.append(("PASS" if "  SDL_VIDEODRIVER=dummy" in lines and "DISPLAY" in taken else "FAIL", "demo",
                   "demo.py's dry run with --driver dummy: the library's driver set and the display's variable taken out"))
    command = next((line for line in lines if line.startswith("  command: ")), "")
    checks.append(("PASS" if "port/link.py" in command and "--run 3600" in command else "FAIL", "demo",
                   "demo.py's dry run names the one link command it would start (an hour's run with a driver that "
                   "shows nothing)"))
    # a player's own start has no limit of an hour (a game
    # would end there, in the middle of play); a dry run opens nothing
    played = run(dry, log, env=dict(env, DISPLAY=":port-window-test-no-such-display"))
    command = next((line for line in played.stdout.splitlines() if line.startswith("  command: ")), "")
    checks.append(("PASS" if played.returncode == 0 and "--run 86400" in command else "FAIL", "demo",
                   "with a display and no --seconds the run goes on until the player ends it (a day at most)"))
    # how the program is built: the game's files and
    # the port's own optimised, by the link's two options, and neither of
    # them with --unoptimised. A demo.py that has no such choice gets a note
    # that it was not checked
    if hasattr(demo, "build_options"):
        plain = run(dry + ["--driver", "dummy", "--unoptimised"], log, env=env)
        plain_command = next((line for line in plain.stdout.splitlines() if line.startswith("  command: ")), "")
        folders = [run([sys.executable, "port/window/demo.py", "--dry-run", "--windows-folder",
                        str(OUT / "demo-no-such-folder")] + words, log, env=env) for words in ([], ["--unoptimised"])]
        folder_commands = [next((line for line in made.stdout.splitlines() if line.startswith("  command: ")), "")
                           for made in folders]
        checks.append(("PASS" if " --game-opt 2 --port-opt 3 " in command and plain.returncode == 0 and
                       "port/link.py" in plain_command and "-opt" not in plain_command and
                       [made.returncode for made in folders] == [0, 0] and
                       " --game-opt 2 --port-opt 3 " in folder_commands[0] and
                       "port/link.py" in folder_commands[1] and "-opt" not in folder_commands[1] and
                       not (OUT / "demo-no-such-folder").exists() else "FAIL", "demo",
                       "demo.py's dry run asks the link for the optimised build (--game-opt 2 --port-opt 3), and for "
                       "neither with --unoptimised; --windows-folder's dry run the same"))
    else:
        notes.append("demo: this tree's demo.py has no optimised build to ask for: its options for "
                     "the link were not checked")
    checks.append(("PASS" if command and "--flag" not in command else "FAIL", "demo",
                   "demo.py's link command adds no compile flag of its own (port/compat gives the game's min and max)"))
    checks.append(("PASS" if "  HALO2_PORT_WINDOW_FULLSCREEN=1" not in lines and
                   any("F11, Alt+Enter" in line and "full screen" in line for line in lines) else "FAIL", "demo",
                   "demo.py's controls name the full-screen keys; full screen is not set without --fullscreen"))
    p = run(dry + ["--driver", "dummy", "--fullscreen"], log, env=env)
    checks.append(("PASS" if p.returncode == 0 and "  HALO2_PORT_WINDOW_FULLSCREEN=1" in p.stdout.splitlines() else
                   "FAIL", "demo", "demo.py --fullscreen sets HALO2_PORT_WINDOW_FULLSCREEN=1"))
    p = run(dry + ["--driver", "dummy", "--renderer", "surface"], log, env=env)
    pr = run(dry + ["--driver", "dummy", "--renderer", "fastest"], log, env=env)
    checks.append(("PASS" if p.returncode == 0 and "  HALO2_PORT_WINDOW_RENDERER=surface" in p.stdout.splitlines() and
                   not any("HALO2_PORT_WINDOW_RENDERER" in line for line in lines) and pr.returncode == 2 else "FAIL",
                   "demo", "demo.py --renderer surface sets HALO2_PORT_WINDOW_RENDERER=surface; without it nothing is "
                   "set (the window's own auto); another word is refused"))
    p = run(dry + ["--driver", "dummy", "--filter", "sharp"], log, env=env)
    pr = run(dry + ["--driver", "dummy", "--filter", "smooth"], log, env=env)
    checks.append(("PASS" if p.returncode == 0 and "  HALO2_PORT_WINDOW_FILTER=sharp" in p.stdout.splitlines() and
                   not any("HALO2_PORT_WINDOW_FILTER" in line for line in lines) and pr.returncode == 2 else "FAIL",
                   "demo", "demo.py --filter sharp sets HALO2_PORT_WINDOW_FILTER=sharp; without it nothing is set "
                   "(the window's own nearest); another word is refused"))
    p = run(dry + ["--driver", "dummy", "--vsync"], log, env=env)
    pv = run(dry + ["--driver", "dummy", "--vsync=2"], log, env=env)
    checks.append(("PASS" if p.returncode == 0 and "  HALO2_PORT_WINDOW_VSYNC=1" in p.stdout.splitlines() and
                   not any("HALO2_PORT_WINDOW_VSYNC" in line for line in lines) and pv.returncode == 2 else "FAIL",
                   "demo", "demo.py --vsync sets HALO2_PORT_WINDOW_VSYNC=1; without it nothing is set (no wait); it "
                   "takes no value"))
    # the walk key's part of the stick's travel
    p = run(dry + ["--driver", "dummy", "--walk", "0.3"], log, env=env)
    pw = run(dry + ["--driver", "dummy", "--walk", "0"], log, env=env)
    pe = run(dry + ["--driver", "dummy"], log, env=dict(env, HALO2_PORT_WINDOW_WALK="0.7"))
    checks.append(("PASS" if p.returncode == 0 and "  HALO2_PORT_WINDOW_WALK=0.3" in p.stdout.splitlines() and
                   not any("HALO2_PORT_WINDOW_WALK" in line for line in lines) and pw.returncode == 2 and
                   "--walk is a number above 0 and up to 1" in pw.stderr and pe.returncode == 0 and
                   not any("HALO2_PORT_WINDOW_WALK" in line for line in pe.stdout.splitlines()
                           if "taken out" in line) and
                   any("left shift, held" in line and "walk" in line for line in lines) else "FAIL", "demo",
                   "demo.py --walk 0.3 sets HALO2_PORT_WINDOW_WALK=0.3; without it nothing is set (the window's own "
                   "half) and the environment's own value is not taken out; 0 is refused; the controls name the "
                   "walk key"))
    checks.append(("PASS" if "\n".join(demo.FIRST_STEPS + demo.OPENING_SCENE) in "\n".join(lines) else "FAIL", "demo",
                   "demo.py prints the first steps in the game, the way out and how an opening scene is skipped"))
    p = run(dry + ["--driver", "dummy", "--title-rate"], log, env=env)
    pe = run(dry + ["--driver", "dummy"], log, env=dict(env, HALO2_PORT_WINDOW_TITLE_RATE="1"))
    checks.append(("PASS" if "  HALO2_PORT_WINDOW_TITLE_RATE=0" in lines and p.returncode == 0 and
                   "  HALO2_PORT_WINDOW_TITLE_RATE=1" in p.stdout.splitlines() and pe.returncode == 0 and
                   "  HALO2_PORT_WINDOW_TITLE_RATE=1" in pe.stdout.splitlines() else "FAIL", "demo",
                   "demo.py's dry run leaves the game's frame rate out of the title (HALO2_PORT_WINDOW_TITLE_RATE=0); "
                   "--title-rate sets 1, and the environment's own value passes through"))
    checks.append(("PASS" if sum(1 for line in lines if line.startswith("  ") and "  " in line.strip()) >=
                   len(demo.CONTROLS) else "FAIL", "demo", "demo.py prints the controls table"))
    printed = run([sys.executable, "port/window/demo.py", "--controls"], log).stdout
    checks.append(("PASS" if "by their place on a US keyboard" in printed and "marked Z, Q, A and W" in printed and
                   "marked Y" in printed else "FAIL", "demo",
                   "the controls say that the keys go by their place, with a French and a German keyboard's letters"))
    # the tree: demo.py builds in the tree itself, and only where the
    # graphics device calls the window; elsewhere a run is refused
    in_tree = demo.device_hands_frames(ROOT)
    said = next((line for line in lines if line.startswith("port window demo: ")), "")
    checks.append(("PASS" if ("built in this tree" in said) == in_tree and
                   ("not runnable in this tree" in said) == (not in_tree) and
                   in_tree == any("port_window_present(" in f.read_text(errors="replace")
                                  for f in (ROOT / "port" / "graphics").glob("*.c")) else "FAIL", "demo",
                   "demo.py's dry run says whether this tree can run it: %s (the graphics device here %s the window)"
                   % ("built in this tree" if in_tree else "not runnable here", "calls" if in_tree else
                      "does not call")))
    fake = OUT / "demo-fake-tree"
    if fake.exists():
        shutil.rmtree(fake)
    (fake / "port" / "graphics").mkdir(parents=True)
    (fake / "port" / "window").mkdir(parents=True)
    shutil.copy(WINDOW / "demo.py", fake / "port" / "window" / "demo.py")
    (fake / "port" / "graphics" / "graphics_target.c").write_text("void port_target_present(void)\n{\n}\n")
    p = subprocess.run([sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy",
                        "--seconds", "1"], cwd=fake, capture_output=True, text=True, errors="replace", env=env)
    log.append("$ (in %s) demo.py --data ... --driver dummy --seconds 1\n%s%s" % (fake, p.stdout, p.stderr))
    refused = p.returncode == 2 and "does not hand its frames to the window" in p.stderr and not p.stdout and \
        not (fake / "build").exists()
    p = subprocess.run([sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy", "--dry-run"],
                       cwd=fake, capture_output=True, text=True, errors="replace", env=env)
    dry_said = p.returncode == 0 and "not runnable in this tree" in p.stdout
    (fake / "port" / "graphics" / "graphics_target.c").write_text(
        "void port_target_present(void)\n{\n\tport_window_present(0, 0, 0, 0, 0);\n}\n")
    p = subprocess.run([sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy", "--dry-run"],
                       cwd=fake, capture_output=True, text=True, errors="replace", env=env)
    checks.append(("PASS" if refused and dry_said and p.returncode == 0 and
                   "built in this tree" in p.stdout.splitlines()[0] and
                   not demo.device_hands_frames(OUT / "demo-no-such-tree") else "FAIL", "demo",
                   "in a tree whose graphics device does not call the window demo.py refuses to run (exit 2, one "
                   "line, nothing built, no scratch tree) and its dry run says so; with the call it builds in "
                   "that tree; no call is found where there is no device"))
    checks += demo_level(log, demo, env, data, lines, fake)
    checks += demo_end(log, demo, env, data, fake)
    checks += demo_window_opens(log, demo, env, data, fake)
    checks += demo_kept_drives(log, demo, env, data, fake)
    checks += demo_windows_run(log, demo, env, data, fake)
    checks += demo_windows_folder(log, demo, env, fake)
    checks += demo_cards(log, demo, env, data)
    shutil.rmtree(fake)
    shutil.rmtree(data)
    p = run([sys.executable, "port/window/demo.py", "--dry-run", "--data", str(OUT / "demo-data"), "--driver", "dummy"],
            log, env=env)
    checks.append(("PASS" if p.returncode == 2 and "maps folder" in p.stderr else "FAIL", "demo",
                   "demo.py refuses a data folder with no maps folder in it (exit %d)" % p.returncode))
    refused = demo.data_refused(__file__)
    checks.append(("PASS" if "tools/xiso_extract.py" in refused and "test.py" in refused and "--data copy" in refused else "FAIL",
                   "demo", "demo.py tells how to unpack a disc image and use the folder"))
    checks += demo_sound(log, demo, env) + demo_ways_out(log)
    shutil.rmtree(OUT / "demo-library", ignore_errors=True)
    return checks


# demo.py's word on how a run ended is tested with made-up reports in the
# words port/link.py writes (run.txt's first line: the run's notes with
# "; " between them), and end to end with a stand-in for the link in a
# made-up tree: it writes a run's log and report under the tag it is given
# (PORT_WINDOW_TEST_LINK=fault), or nothing at all (a link that failed
# before its run)
DEMO_END_FAULT = "the run stopped at signal 11 in void __cdecl made_up_step(void)+0x63 (src/made_up.cpp): a read at " \
                 "address 0x0 (through a null pointer)"
DEMO_END_HEAD = "image-run.elf linked, 1 bytes; stand-ins for 0 missing functions; 0 missing globals given " \
                "zero-filled stand-ins (globals.tsv), 0 left at address 0; "
DEMO_END_LOADER = "Physics library start-up values were not found. Set HALO2_PORT_XBE."
DEMO_END_LINK = """import os, pathlib, sys
tag = sys.argv[sys.argv.index("--tag") + 1]
out = pathlib.Path("build") / "port" / tag
if os.environ.get("PORT_WINDOW_TEST_LINK") == "fault":
    out.mkdir(parents=True, exist_ok=True)
    (out / "run.log").write_text(%r)
    (out / "run.txt").write_text(%r)
    sys.exit(0)
sys.exit(3)
"""


def demo_end(log, demo, env, data, fake):
    """after a run demo.py says how it ended, last of all: the link's own
    note of it, and what the run's log adds (stop 9's hint, the window's
    close, the time limit); fake: a made-up tree"""
    checks = []
    tail = "; no missing global is at address 0 in this image; code addresses on the stack: made_up_caller+0x47"
    notes = {
        "a fault": (DEMO_END_HEAD + DEMO_END_FAULT + tail + "\nsignal\t11\tmade_up_step\n", DEMO_END_FAULT),
        "a signal": (DEMO_END_HEAD + "the run ended by signal 2 (run.log); what it reached (progress.tsv): frames "
                     "presented 264", "the run ended by signal 2 (run.log)"),
        "Ctrl+C": (DEMO_END_HEAD + "the run was interrupted (Ctrl+C) after 91 s: at the interrupt it was in 0x1 "
                   "(outside the image's code); the main thread was waiting",
                   "the run was interrupted (Ctrl+C) after 91 s"),
        "the time limit": (DEMO_END_HEAD + "the run was still going after 5 s: at the time limit it was in 0x1 "
                           "(outside the image's code); 9 threads (run.txt)", "the run was still going after 5 s"),
        "the time limit with no place": (DEMO_END_HEAD + "the run was still going after 5 s (stopped; run.log); "
                                         "the run-time's own end", "the run was still going after 5 s"),
        "an exit": (DEMO_END_HEAD + "the run ended with exit 0 (run.log)", "the run ended with exit 0 (run.log)"),
        "a missing function": (DEMO_END_HEAD + "the run stopped at the first missing function: made_up (platform), "
                               "called from made_up_caller+0x47",
                               "the run stopped at the first missing function: made_up (platform), called from "
                               "made_up_caller+0x47"),
        "the Windows program": ("status\t5\tstill going after 300 s (the start-up ended it)\t304.2 s\t\ndesktop\tx\n",
                                "the Windows program ended with status 5: still going after 300 s (the start-up "
                                "ended it)"),
        # the link's own row of it: read before
        # the first line's notes, whole, whatever the first line says
        "the ended row": (DEMO_END_HEAD + "stand-ins asked\nthread\t1 (main)\tx\t\t\nended\tfault\t" +
                          DEMO_END_FAULT + "\t\t\n", DEMO_END_FAULT),
        "the ended row's whole note": (DEMO_END_HEAD + "the run ended by signal 6 (run.log); the port runtime "
                                       "refused made_up\nended\tsignal\tthe run ended by signal 6 (run.log); "
                                       "the port runtime refused made_up of 0x1, called from made_up_caller+0x47\t\t\n",
                                       "the run ended by signal 6 (run.log); the port runtime refused made_up of 0x1, "
                                       "called from made_up_caller+0x47"),
        "the time limit and its end row": (DEMO_END_HEAD + "the run was still going after 5 s: at the time limit it "
                                           "was in 0x1 (outside the image's code)\nend\ttime limit\tthen it ended "
                                           "through exit with the exit-time functions (exit 5, 1.1 s after the "
                                           "signal)\t\t\nended\ttime limit\tthe run was still going after 5 s: at "
                                           "the time limit it was in 0x1 (outside the image's code); then it ended "
                                           "through exit\t\t\n",
                                           "the run was still going after 5 s; then it ended through exit with the "
                                           "exit-time functions (exit 5, 1.1 s after the signal)"),
        "the time limit, its ended row first": (DEMO_END_HEAD + "the run was still going after 5 s (stopped; "
                                                "run.log)\nended\ttime limit\tthe run was still going after 5 s "
                                                "(stopped; run.log); then the handler ended it at once\t\t\nend\t"
                                                "time limit\tthen the handler ended it at once, with no exit-time "
                                                "function (exit 3)\t\t\n",
                                                "the run was still going after 5 s; then the handler ended it at once, "
                                                "with no exit-time function (exit 3)"),
        "an empty ended row": (DEMO_END_HEAD + "the run ended with exit 0 (run.log)\nended\texit\t\t\t\n",
                               "the run ended with exit 0 (run.log)"),
        "no run": (DEMO_END_HEAD + "not run", None),
        "nothing": ("", None),
        # only the first line's notes say it: a later row that quotes one does not
        "a later row": ("image-run.elf linked, 1 bytes\nsignal\t11\t" + DEMO_END_FAULT + "\n", None),
        # the first line is the link's notes, never a row
        "a first line made like the row": ("ended\tfault\t" + DEMO_END_FAULT + "\t\t\n", None),
        # a note that only holds the words is not the run's end
        "words inside a note": (DEMO_END_HEAD + "stand-ins asked; where the run stopped at signal 11 is not said", None),
    }
    wrong = [name for name, (text, want) in notes.items() if demo.run_end(text) != want]
    checks.append(("PASS" if not wrong else "FAIL", "demo",
                   "how a run ended, from the link's report: its ended row, whole, before the first line's own "
                   "note (an empty one passed over), for %d kinds of end (%s), a time limit's and an interrupt's "
                   "cut before where the game was with the end row's words after it, the Windows program's status "
                   "row, and none where the report does not say%s" % (
                       sum(1 for _, want in notes.values() if want), ", ".join(
                           name for name, (_, want) in notes.items() if want),
                       "; wrong: " + ", ".join(wrong) if wrong else "")))
    closed = "port window: the window was closed; the program ends as at Ctrl+C (the interrupt signal)"
    with_loader = demo.run_end_lines(DEMO_END_FAULT, "port link: x\n%s\nport window: y\n" % DEMO_END_LOADER)
    alone = demo.run_end_lines(DEMO_END_FAULT, "port window: y\n")
    abort = demo.run_end_lines("the run stopped at signal 6 in made_up: the run stopped itself (abort, signal 6)",
                               DEMO_END_LOADER)
    missing = demo.run_end_lines(notes["a missing function"][1], DEMO_END_LOADER)
    by_close = demo.run_end_lines("the run ended by signal 2 (run.log)", closed + "\n")
    by_signal = demo.run_end_lines("the run ended by signal 2 (run.log)", "port window: y\n")
    other_signal = demo.run_end_lines("the run ended by signal 15 (run.log)", closed + "\n")
    limit = demo.run_end_lines("the run was still going after 5 s", closed + "\n" + DEMO_END_LOADER)
    interrupt = demo.run_end_lines("the run was interrupted (Ctrl+C) after 91 s", DEMO_END_LOADER)
    checks.append(("PASS" if len(with_loader) == 2 and with_loader[0] == DEMO_END_FAULT and
                   "stop 9" in with_loader[1] and "--xbe" in with_loader[1] and
                   alone == [DEMO_END_FAULT] and len(abort) == 1 and len(missing) == 1 and
                   len(by_close) == 2 and "the window was closed" in by_close[1] and len(by_signal) == 1 and
                   len(other_signal) == 1 and len(limit) == 2 and "--seconds" in limit[1] and
                   interrupt == ["the run was interrupted (Ctrl+C) after 91 s"] and
                   demo.run_end_lines(None, DEMO_END_LOADER) == [] else "FAIL", "demo",
                   "what demo.py adds to the link's note: after a memory fault in a run whose loader found no "
                   "start-up values, stop 9 and --xbe (not without the loader's line, not after an abort or a "
                   "missing function); after the interrupt signal in a run whose window was closed, the close (not "
                   "without the window's line, not after another signal); at the time limit, --seconds; nothing "
                   "after Ctrl+C, and nothing where the report does not say how the run ended"))
    # the reports it reads: the run's, and the Windows program's, each only
    # when written since the run began
    out = OUT / "demo-reports"
    shutil.rmtree(out, ignore_errors=True)
    (out / "windows").mkdir(parents=True)
    began = time.time()
    for report in (out / "run.txt", out / "windows" / "run.txt"):
        report.write_text("x\n")
        os.utime(report, (began + 1, began + 1))
    both = demo.run_reports(out, began)
    os.utime(out / "run.txt", (began - 100, began - 100))
    windows_only = demo.run_reports(out, began)
    (out / "windows" / "run.txt").unlink()
    neither = demo.run_reports(out, began)
    shutil.rmtree(out)
    checks.append(("PASS" if both == [out / "run.txt", out / "windows" / "run.txt"] and
                   windows_only == [out / "windows" / "run.txt"] and neither == [] else "FAIL", "demo",
                   "demo.py reads the run's end from the link's report and the Windows program's, each only when "
                   "written since the run began"))
    # end to end: the made-up tree's device calls the window, its link is the
    # stand-in; first a run that ends in a fault with no start-up values,
    # then a link that fails before any run (the first run's files are then
    # old ones)
    (fake / "port" / "graphics" / "graphics_target.c").write_text(
        "void port_target_present(void)\n{\n\tport_window_present(0, 0, 0, 0, 0);\n}\n")
    stand = "port link: stand-in: g_484b38 points at a zero-filled record of 64 bytes (stop 8: the physics solver's " \
            "scratch block)"
    run_log = "\n".join(["port window: 640 x 480 (scale 1), video driver dummy", stand, DEMO_END_LOADER,
                         "port window: 100 frames shown"]) + "\n"
    (fake / "port" / "link.py").write_text(DEMO_END_LINK % (run_log, DEMO_END_HEAD + DEMO_END_FAULT + tail + "\n"))
    command = [sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy", "--seconds", "1",
               "--tag", "made-up"]
    said = {}
    for mode in ("fault", "none"):
        p = subprocess.run(command, cwd=fake, capture_output=True, text=True, errors="replace",
                           env=dict(env, PORT_WINDOW_TEST_LINK=mode))
        log.append("$ (in %s, the stand-in link: %s) %s\n%s%s" % (fake, mode, " ".join(command), p.stdout, p.stderr))
        said[mode] = (p.returncode, p.stdout.splitlines())
        time.sleep(0.05)
    status, lines = said["fault"]
    head = "how the run ended (the link's report, %s):" % (fake / "build" / "port" / "made-up" / "run.txt")
    at = lines.index(head) if head in lines else -1
    level = lines.index("the first level's lines in the run's log:") if \
        "the first level's lines in the run's log:" in lines else -1
    status_none, lines_none = said["none"]
    checks.append(("PASS" if status == 0 and 0 <= level < at == len(lines) - 3 and
                   lines[at + 1] == "  " + DEMO_END_FAULT and "stop 9" in lines[at + 2] and "--xbe" in lines[at + 2] and
                   lines[at + 2].startswith("  ") and
                   status_none == 3 and not any("how the run ended" in line or "the window's own lines" in line
                                                for line in lines_none) else "FAIL", "demo",
                   "after a run that stops in a fault with no start-up values (a stand-in link in a made-up tree) "
                   "demo.py's last three lines say how it ended: the link's note, then stop 9 and --xbe; after a "
                   "link that fails before any run (status %d passed on) it says nothing of an older run's end" %
                   status_none))
    return checks


# whether the window opens (README.md, "Whether the window
# opened"): the window library's name and setting (window_library.c), and a
# stand-in for the link in a made-up tree that starts a "game" (a copy of
# the system's sleep program, with the interrupt ignored, as port/link.py
# does) and writes the window's state file as the
# game's window would at its first frame: "none" (the game would go on 30 s
# with nothing to see), "open" (the game ends by itself after a second) or
# "partial" (a line with no end yet: not taken). At an interrupt the link
# ends the game and writes its report
WINDOW_LIBRARY_NAME = "libSDL2-2.0.so.0"
WINDOW_LIBRARY_SETTING = "HALO2_PORT_WINDOW_LIBRARY"
DEMO_STATE_LINK = '''import os, pathlib, shutil, signal, subprocess, sys
tag = sys.argv[sys.argv.index("--tag") + 1]
out = pathlib.Path("build") / "port" / tag
out.mkdir(parents=True, exist_ok=True)
shutil.copy(os.environ["PORT_WINDOW_TEST_SLEEP"], str(out / "game"))
mode, words = os.environ["PORT_WINDOW_TEST_STATE"], os.environ["PORT_WINDOW_TEST_WORDS"]
before = signal.signal(signal.SIGINT, signal.SIG_IGN)
game = subprocess.Popen([str(out / "game"), "30" if mode == "none" else "1"])
signal.signal(signal.SIGINT, before)
with open(os.environ["HALO2_PORT_WINDOW_STATE_FILE"], "w") as f:
    f.write({"none": "none: %s\\n", "open": "open: %s\\n", "partial": "none: %s"}[mode] % words)
try:
    game.wait()
    note = "the run ended with exit 0 (run.log)"
except KeyboardInterrupt:
    game.send_signal(signal.SIGTERM)
    game.wait()
    note = "the run was interrupted (Ctrl+C) after 1 s (stopped; run.log)"
(out / "run.log").write_text("port window: %s\\n" % ("no window (%s); the run goes on without one" % words
                                                      if mode != "open" else words))
(out / "run.txt").write_text(note + "\\n")
sys.exit(0)
'''
DEMO_STATE_NONE = "the window library %s is not there" % WINDOW_LIBRARY_NAME
DEMO_STATE_OPEN = "640 x 480 (scale 1), the window library 2.30.0, video driver dummy; keyboard and mouse map " \
                  "\"default\" (34 bindings) as a gamepad in port 0"


def made_up_elf(path, bits, machine):
    """a made-up library file: an ELF header's first 20 bytes and padding,
    of the class bits gives (32 or 64), little-endian, and the machine's
    number (3 x86, 62 x86-64, 40 ARM)"""
    path.parent.mkdir(parents=True, exist_ok=True)
    head = b"\x7fELF" + bytes([1 if bits == 32 else 2, 1, 1]) + bytes(9) + (3).to_bytes(2, "little") + \
        machine.to_bytes(2, "little")
    path.write_bytes(head + bytes(44))


def demo_window_opens(log, demo, env, data, fake):
    """demo.py on whether the window opens: before the build, the window
    library's 32-bit form looked for as the system's loader would (made-up
    library files, so the checks read the same on any host), the dry run's
    word on it, and a run refused without it (nothing started); while the
    run goes, the window's state file read at once, with stand-ins for the
    link and the game: a window that could not open ends the run as Ctrl+C
    does, with why and what to do last of all and status 4; an open one is
    said and the run goes on; a line not yet whole is not taken. fake: the
    made-up tree, whose graphics device calls the window"""
    checks = []
    base = OUT / "demo-library-cases"
    name = WINDOW_LIBRARY_NAME
    d32, d64, darm, dtext, dlink, dnone = (base / n for n in ("lib32", "lib64", "libarm", "libtext", "liblink",
                                                             "libnone"))
    made_up_elf(d32 / name, 32, 3)
    made_up_elf(d32 / "libother.so.1", 32, 3)
    made_up_elf(d64 / name, 64, 62)
    made_up_elf(darm / name, 32, 40)
    dtext.mkdir(parents=True, exist_ok=True)
    (dtext / name).write_text("INPUT(libSDL2.so)\n")
    dlink.mkdir(parents=True, exist_ok=True)
    if not (dlink / name).exists():
        os.symlink(str(d64 / name), str(dlink / name))
    dnone.mkdir(parents=True, exist_ok=True)
    kinds = [demo.elf_kind(str(p)) for p in (d32 / name, d64 / name, darm / name, dtext / name, dnone / name)]
    checks.append(("PASS" if kinds == [demo.ELF_32_X86, demo.ELF_64_X86, demo.ELF_OTHER, None, None] else "FAIL",
                   "demo", "demo.py reads a library file's kind from its ELF header: 32-bit x86, 64-bit x86, "
                   "another machine's, and none for a text file or no file (%s)" % kinds))
    plain = {}
    cases = [
        ("the 32-bit file after a 64-bit one in the folders", plain, [], [d64, d32], str(d32 / name), None),
        ("the loader's cache first", plain, [str(d32 / name)], [d64], str(d32 / name), None),
        ("LD_LIBRARY_PATH first", {"LD_LIBRARY_PATH": "%s:%s" % (dnone, d32)}, [str(d64 / name)], [], str(d32 / name),
         None),
        ("only the 64-bit form, named with its path", plain, [str(d64 / name)], [dtext, dlink, d64], None,
         "on this host only in another form (64-bit x86: %s)" % (d64 / name)),
        ("only another machine's", plain, [], [darm], None, "another machine's: %s" % (darm / name)),
        ("none", plain, [], [dnone, dtext], None, "the window library %s is not on this host" % name),
        ("the setting names a 32-bit file", {WINDOW_LIBRARY_SETTING: str(d32 / name)}, [], [], str(d32 / name), None),
        ("the setting names a 64-bit file", {WINDOW_LIBRARY_SETTING: str(d64 / name)}, [], [d32], None,
         "is a 64-bit x86 library"),
        ("the setting names no file", {WINDOW_LIBRARY_SETTING: str(dnone / name)}, [], [d32], None,
         "is not there or is not a library"),
        ("the setting names another name, searched", {WINDOW_LIBRARY_SETTING: "libother.so.1"}, [], [d64, d32],
         str(d32 / "libother.so.1"), None),
        ("the setting asks for Windows's own calls", {WINDOW_LIBRARY_SETTING: "system"}, [], [d32], None,
         "which the Linux image does not have"),
    ]
    wrong = []
    for label, environment, cache, dirs, want, why in cases:
        found, said = demo.window_library(environment, cache=cache, dirs=[str(d) for d in dirs])
        if found != want or (why is None) != (said is None) or (why and why not in said):
            wrong.append("%s: %s, %s" % (label, found, said))
    checks.append(("PASS" if not wrong else "FAIL", "demo",
                   "demo.py finds the window library's 32-bit form as the system's loader would (LD_LIBRARY_PATH, "
                   "the loader's cache, the 32-bit folders; or HALO2_PORT_WINDOW_LIBRARY's file or name), passes "
                   "over a 64-bit one, another machine's and a text file, names a 64-bit one only once when a "
                   "link leads to it, and says why when there is none: %d cases%s" % (
                       len(cases), (" (wrong: " + "; ".join(wrong) + ")") if wrong else "")))
    listed = demo.loader_cache(name)
    checks.append(("PASS" if all(path.endswith("/" + name) for path in listed) else "FAIL", "demo",
                   "the loader's cache as ldconfig lists it on this host: %d files for %s (%s)" % (
                       len(listed), name, ", ".join("%s %s" % (p, demo.elf_kind(p)) for p in listed) or "none")))
    # the state file's line, and what a player is told for each reason
    state = base / "state.txt"
    read = []
    for text in ("none: %s\n" % DEMO_STATE_NONE, "open: %s\n" % DEMO_STATE_OPEN, "none: half a line", "maybe: x\n"):
        state.write_text(text)
        read.append(demo.window_state(state))
    state.unlink()
    read.append(demo.window_state(state))
    checks.append(("PASS" if read == [{"kind": "none", "words": DEMO_STATE_NONE},
                                      {"kind": "open", "words": DEMO_STATE_OPEN}, None, None, None] else "FAIL",
                   "demo", "demo.py reads the window's state file: \"none: \" or \"open: \" and the words, only once "
                   "the line is whole; another word, or no file, is nothing yet"))
    advice = [demo.no_window_advice(words) for words in (
        DEMO_STATE_NONE, "the window library %s lacks a call the window needs" % name,
        "no display: the window library could not start its video (made up)",
        "the window library could not open a window (made up)", "made up")]
    checks.append(("PASS" if any("libsdl2-2.0-0:i386" in line for line in advice[0]) and advice[0] == advice[1] and any("desktop session" in line for line in advice[2]) and
                   any("its own words" in line for line in advice[3]) and advice[4] == [] else "FAIL", "demo",
                   "demo.py's word to a player on a window that did not open: what to install for a library that "
                   "is not there or lacks a call, a desktop session's terminal for no display, the library's own "
                   "words for a refused window, nothing for other words"))
    # the dry run, in this tree: the file found (here, or none: either way
    # the same as demo.py's search gives), and the state file
    dry = [sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy"]
    host = dict(env)
    host.pop(WINDOW_LIBRARY_SETTING, None)
    found, why = demo.window_library(host)
    p = run(dry, log, env=host)
    lines = p.stdout.splitlines()
    said = next((line for line in lines if line.startswith("  the window library: ")), "")
    state_path = ROOT / "build" / "port" / demo.TAG / demo.WINDOW_STATE_FILE
    checks.append(("PASS" if p.returncode == 0 and (
        said == "  the window library: %s (32-bit x86), loaded by the game at its first frame" % found if found else
        said == "  the window library: none found (%s): a run stops here, before the build" % why) and
        "  %s=%s" % (STATE_SETTING, state_path) in lines and
        any(line.startswith("  the window's state: written by the game at its first frame to %s" % state_path)
            for line in lines) else "FAIL", "demo",
                   "demo.py's dry run names the window library it found on this host (%s) and the window's state "
                   "file it would read while the run goes" % (found or "none: " + why)))
    p = run(dry, log, env=dict(env, **{WINDOW_LIBRARY_SETTING: str(d64 / name)}))
    checks.append(("PASS" if p.returncode == 0 and any(
        line.startswith("  the window library: none found (the file %s names, %s, is a 64-bit x86 library" %
                        (WINDOW_LIBRARY_SETTING, d64 / name)) and line.endswith("a run stops here, before the build")
        for line in p.stdout.splitlines()) else "FAIL", "demo",
                   "demo.py's dry run without the library's 32-bit form says a run would stop there (exit 0)"))
    # a run without it: refused before anything is built or started
    fresh = "no-library-%d" % os.getpid()
    p = subprocess.run([sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy", "--seconds",
                        "1", "--tag", fresh], cwd=fake, capture_output=True, text=True, errors="replace",
                       env=dict(env, **{WINDOW_LIBRARY_SETTING: str(dnone / name)}))
    log.append("$ (in %s) demo.py --data ... --driver dummy --tag %s, %s=%s\n%s%s" % (
        fake, fresh, WINDOW_LIBRARY_SETTING, dnone / name, p.stdout, p.stderr))
    checks.append(("PASS" if p.returncode == 2 and not p.stdout and "nothing was built or started" in p.stderr and
                   "libsdl2-2.0-0:i386" in p.stderr and not (fake / "build" / "port" / fresh).exists() else "FAIL",
                   "demo", "demo.py without the window library's 32-bit form refuses to run (exit %d), before the "
                   "link starts, and says what to install" % p.returncode))
    # while the run goes: the stand-in link and game in the made-up tree
    sleeper = shutil.which("sleep")
    if not sleeper:
        shutil.rmtree(base, ignore_errors=True)
        return checks + [("FAIL", "demo", "the window's state while the run goes: no sleep program on this host to "
                                          "stand in for the game")]
    (fake / "port" / "link.py").write_text(DEMO_STATE_LINK)
    said = {}
    for mode, words in (("none", DEMO_STATE_NONE), ("open", DEMO_STATE_OPEN), ("partial", DEMO_STATE_NONE)):
        tag = "state-%s" % mode
        command = [sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy", "--seconds", "1",
                   "--tag", tag]
        began = time.time()
        p = subprocess.run(command, cwd=fake, capture_output=True, text=True, errors="replace", timeout=120,
                           env=dict(env, PORT_WINDOW_TEST_SLEEP=sleeper, PORT_WINDOW_TEST_STATE=mode,
                                    PORT_WINDOW_TEST_WORDS=words))
        log.append("$ (in %s, the stand-in link: %s) %s\n%s%s" % (fake, mode, " ".join(command), p.stdout, p.stderr))
        report = fake / "build" / "port" / tag / "run.txt"
        said[mode] = (p.returncode, p.stdout.splitlines(), time.time() - began,
                      report.read_text() if report.exists() else "")
    status, lines, took, report = said["none"]
    ended = "demo.py: ended the run, as at Ctrl+C, because the window could not open: " + DEMO_STATE_NONE
    at = lines.index(ended) if ended in lines else -1
    checks.append(("PASS" if status == 4 and took < 20 and
                   "demo.py: the window could not open (%s); ending the run, which would go on with nothing to see"
                   % DEMO_STATE_NONE in lines and any("the interrupt goes to the link" in line for line in lines) and
                   report.startswith("the run was interrupted") and 0 <= at and
                   lines[at + 1:] == demo.no_window_advice(DEMO_STATE_NONE) else "FAIL", "demo",
                   "a run whose window could not open (the stand-in game's state file): demo.py says so at once, "
                   "ends the run as Ctrl+C does (the link's report: interrupted; %.1f s of the game's 30), and last "
                   "of all says why with what to install; status %s" % (took, status)))
    status, lines, took, report = said["open"]
    checks.append(("PASS" if status == 0 and "demo.py: the window is open: " + DEMO_STATE_OPEN in lines and
                   not any(line.startswith("demo.py: ") and ("ending the run" in line or "could not open" in line)
                           for line in lines) and
                   report.startswith("the run ended with exit 0") else "FAIL", "demo",
                   "a run whose window opened: demo.py prints the window's opening line at once and the run goes on "
                   "to its own end (status %s)" % status))
    status, lines, took, report = said["partial"]
    checks.append(("PASS" if status == 0 and not any(line.startswith("demo.py: the window") for line in lines) and
                   report.startswith("the run ended with exit 0") else "FAIL", "demo",
                   "a state file whose line has no end yet is not taken: the run goes on (status %s)" % status))
    shutil.rmtree(base, ignore_errors=True)
    return checks


# the Windows program's run (the link's --windows-run after --).
# A stand-in for the link in a made-up tree goes through the programs its
# options name in the link's order, the Windows one first: for each it
# writes the window's state (a program named by PORT_WINDOW_TEST_SILENT
# writes none), and after the Windows one its report. With
# PORT_WINDOW_TEST_HOLD the Windows program goes on until the interrupt
# comes: a child of the link's that maps a file of the image's name in the
# link's windows/ folder, as a Wine process maps the program it runs
DEMO_WINDOWS_LINK = '''import os, pathlib, signal, subprocess, sys, time
args = sys.argv[1:]
out = pathlib.Path("build") / "port" / args[args.index("--tag") + 1]
(out / "windows").mkdir(parents=True, exist_ok=True)
state = pathlib.Path(os.environ["HALO2_PORT_WINDOW_STATE_FILE"])
silent = os.environ.get("PORT_WINDOW_TEST_SILENT", "")
image = out / "windows" / "image-run-msvcrt.exe"
image.write_bytes(bytes(4096))
root = args[args.index("--port-root") + 1] if "--port-root" in args else str(out / "windows" / "run" / "root")
for name in ("windows", "linux"):
    if ("--windows-run" if name == "windows" else "--run") not in args:
        continue
    if name == "windows" and os.environ.get("PORT_WINDOW_TEST_HOLD"):
        game = subprocess.Popen([sys.executable, "-c", os.environ["PORT_WINDOW_TEST_GAME"], str(image)],
                                stdout=subprocess.PIPE)
        game.stdout.readline()
    if name != silent:
        state.write_text("%s: %s's words\\n" % (os.environ.get("PORT_WINDOW_TEST_STATE", "open"), name))
    began = time.time()
    while state.exists() and "--run" in args and time.time() - began < 3:
        time.sleep(0.05)
    if name == "windows":
        if os.environ.get("PORT_WINDOW_TEST_HOLD"):
            try:
                game.wait(30)
                got = "no interrupt"
            except KeyboardInterrupt:
                got = "the interrupt; the program ended with %d" % game.wait(30)
            (out / "windows" / "run.txt").write_text("status\\t0\\t%s\\n" % got)
            break
        (out / "windows" / "run.txt").write_text("status\\t124\\tstill going after 1 s\\n")
        time.sleep(0.5)
sys.exit(0)
'''
# the program that maps the image's file: it says when it does, and ends
# with 7 at the interrupt
DEMO_WINDOWS_GAME = '''import mmap, signal, sys, time
signal.signal(signal.SIGINT, lambda number, frame: sys.exit(7))
with open(sys.argv[1], "rb") as f:
    held = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
print("mapped", flush=True)
time.sleep(30)
'''


def demo_windows_run(log, demo, env, data, fake):
    """demo.py in a run of the Windows program (README.md "The
    Windows program under Wine"): what the dry run says runs and hands the
    link; each window's state read in its turn; an interrupt handed to the
    link and the program; and the console's drives refused while a game
    still runs on them with no demo.py holding them. fake: the made-up
    tree, whose graphics device calls the window"""
    checks = []
    kept = ROOT / "build" / "port" / "window-drives"
    state_path = ROOT / "build" / "port" / demo.TAG / demo.WINDOW_STATE_FILE
    dry = [sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy"]
    without = dict(env, **{WINDOW_LIBRARY_SETTING: str(OUT / "demo-no-such-library.so")})
    alone = run(dry + ["--", "--windows", "--windows-run", "45"], log, env=without)
    both = run(dry + ["--seconds", "5", "--", "--windows", "--windows-run=45"], log, env=env)
    plain = run(dry, log, env=env)
    lines, command = alone.stdout.splitlines(), {}
    for label, p in (("alone", alone), ("both", both), ("plain", plain)):
        command[label] = next((line for line in p.stdout.splitlines() if line.startswith("  command: ")), "")
    checks.append(("PASS" if alone.returncode == 0 and " --run " not in command["alone"] and
                   command["alone"].endswith(" --windows --windows-run 45") and
                   "--port-root %s --keep-run-files" % kept in command["alone"] and
                   "  %s=%s" % (STATE_SETTING, state_path) in lines and
                   "  what runs: the Windows program under Wine, for 45 s; the Linux program is built and not run "
                   "(--seconds N runs it after)" in lines and
                   any(line.startswith("  the window library: the Windows program's own") for line in lines) and
                   any(line.startswith("  what draws the game: the Windows program asks its own system's Vulkan "
                                       "loader") for line in lines) and
                   not any("run folder" in line or "stops here" in line for line in lines) else "FAIL", "demo",
                   "demo.py's dry run with the link's --windows-run after --: the Windows program alone runs (the "
                   "link given no --run), on the kept drives, its window's state watched, with no word on the "
                   "Linux program's window library or graphics device (a host without the library too)"))
    checks.append(("PASS" if both.returncode == 0 and " --run 5 --windows --windows-run=45" in command["both"] and
                   "  what runs: the Windows program under Wine, for 45 s; then the Linux program, for 5 s (--seconds)"
                   in both.stdout.splitlines() and
                   "  note: the two programs use the same drives, one after the other" in both.stdout.splitlines() and
                   plain.returncode == 0 and " --run 3600" in command["plain"] and "what runs:" not in plain.stdout
                   else "FAIL", "demo",
                   "with --seconds the Linux program runs after it on the same drives, and the dry run says so; a run "
                   "with no --windows-run is as before (the Linux program, 3600 s)"))
    seconds = [demo.windows_run_asked(words) for words in (
        [], ["--windows"], ["--windows-run"], ["--windows-run", "90"], ["--windows-run=12.5"],
        ["--windows-run", "--sample", "5"], ["--windows-run-other", "3"])]
    checks.append(("PASS" if seconds == [None, None, 30.0, 90.0, 12.5, 30.0, None] else "FAIL", "demo",
                   "demo.py reads the seconds --windows-run asks for as the link does, its 30 with no number (%s)" %
                   seconds))
    # runs with the stand-in link
    (fake / "port" / "link.py").write_text(DEMO_WINDOWS_LINK)
    fake_kept = fake / "build" / "port" / "window-drives"
    shutil.rmtree(fake_kept, ignore_errors=True)
    base = [sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy"]
    more = dict(env, PORT_WINDOW_TEST_GAME=DEMO_WINDOWS_GAME)
    said = {}
    for label, words, settings in (
            ("both", ["--seconds", "1", "--", "--windows", "--windows-run", "1"], {}),
            ("silent", ["--seconds", "1", "--", "--windows", "--windows-run", "1"],
             {"PORT_WINDOW_TEST_SILENT": "windows"}),
            ("alone", ["--", "--windows", "--windows-run", "1"], {})):
        words = base + ["--tag", "windows-" + label] + words
        p = subprocess.run(words, cwd=fake, capture_output=True, text=True, errors="replace", timeout=120,
                           env=dict(more, **settings))
        log.append("$ (in %s, the stand-in link: %s) %s\n%s%s" % (fake, label, " ".join(words), p.stdout, p.stderr))
        said[label] = (p.returncode, [line for line in p.stdout.splitlines() if line.startswith("demo.py: the ") and
                                      "window" in line and "drives" not in line])
    first = "demo.py: the Windows program's window is open: windows's words"
    second = "demo.py: the window is open: linux's words"
    checks.append(("PASS" if said == {"both": (0, [first, second]), "silent": (0, [second]), "alone": (0, [first])}
                   else "FAIL", "demo",
                   "while the link runs the Windows program and then the Linux one demo.py prints each window's "
                   "opening line in its turn, tells the Linux one's apart when the Windows program's window never "
                   "said (its report is written by then), and prints the Windows one's alone (%s)" % said))
    # Ctrl+C while the Windows program runs
    words = base + ["--tag", "windows-stopped", "--", "--windows", "--windows-run", "30"]
    hold = dict(more, PORT_WINDOW_TEST_HOLD="1")
    child = subprocess.Popen(words, cwd=fake, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                             errors="replace", env=hold)
    began = time.time()
    told = []
    while time.time() - began < 60:
        line = child.stdout.readline()
        told.append(line)
        if not line or line.startswith("demo.py: the Windows program's window is open"):
            break
    child.send_signal(signal.SIGINT)
    out, err = child.communicate(timeout=120)
    log.append("$ (in %s, the stand-in link, interrupted) %s\n%s%s%s" % (fake, " ".join(words), "".join(told), out, err))
    report = fake / "build" / "port" / "windows-stopped" / "windows" / "run.txt"
    checks.append(("PASS" if child.returncode == 0 and "the interrupt goes to the link and the Windows program" in out
                   and "stopping the link" not in out and time.time() - began < 25 and report.exists() and
                   report.read_text() == "status\t0\tthe interrupt; the program ended with 7\n" else "FAIL", "demo",
                   "Ctrl+C while the Windows program runs: the link and the program both get the interrupt, the "
                   "program ends by its own way out and the link writes its report (%.1f s)" % (time.time() - began)))
    words = base + ["--tag", "windows-no-window", "--seconds", "1", "--", "--windows", "--windows-run", "30"]
    p = subprocess.run(words, cwd=fake, capture_output=True, text=True, errors="replace", timeout=120,
                       env=dict(hold, PORT_WINDOW_TEST_STATE="none"))
    log.append("$ (in %s, the stand-in link, no window) %s\n%s%s" % (fake, " ".join(words), p.stdout, p.stderr))
    lines = p.stdout.splitlines()
    checks.append(("PASS" if p.returncode == demo.NO_WINDOW_STATUS and
                   "demo.py: the Windows program's window could not open (windows's words); ending the run, which would "
                   "go on with nothing to see" in lines and "linux's words" not in p.stdout and
                   lines[-1:] == demo.no_window_advice("windows's words", "windows") and
                   "--windows-desktop" in lines[-1] else "FAIL", "demo",
                   "a Windows program whose window could not open: the run ended as at Ctrl+C with the Linux program "
                   "not run, and last of all what its window needs under Wine; status %d" % p.returncode))
    # a game that outlived its demo.py: its settings name the drives and it
    # maps the image's file; found, and a run on its drives refused
    fake_kept.mkdir(parents=True, exist_ok=True)
    image = OUT / "demo-image" / "image-run-msvcrt.exe"
    image.parent.mkdir(parents=True, exist_ok=True)
    image.write_bytes(bytes(4096))
    other = image.with_name("notes.exe")
    other.write_bytes(bytes(4096))
    forms = [("Linux's", image, str(fake_kept)), ("Wine's", image, "Z:" + str(fake_kept).replace("/", "\\")),
             ("another folder's", image, str(fake_kept) + "-other"), ("not a game", other, str(fake_kept))]
    found = []
    refused = held = None
    for label, file, root in forms:
        game = subprocess.Popen([sys.executable, "-c", DEMO_WINDOWS_GAME, str(file)], stdout=subprocess.PIPE,
                                env=dict(env, HALO2_PORT_ROOT=root))
        game.stdout.readline()
        found.append(demo.games_on(fake_kept) == [game.pid])
        if label == "Wine's":
            refused = subprocess.run(base + ["--tag", "windows-refused", "--", "--windows", "--windows-run", "1"],
                                     cwd=fake, capture_output=True, text=True, errors="replace", env=more, timeout=60)
            held = subprocess.run(base + ["--dry-run"], cwd=fake, capture_output=True, text=True, errors="replace",
                                  env=more, timeout=60)
            log.append("$ (in %s, a game on the drives) demo.py ...\n%s%s%s" % (fake, refused.stdout, refused.stderr,
                                                                               held.stdout))
            told = "a game of an earlier run still runs on the console's drives in %s (process %d)" % (fake_kept,
                                                                                                     game.pid)
        game.send_signal(signal.SIGINT)
        game.communicate(timeout=30)
    checks.append(("PASS" if found == [True, True, False, False] and demo.games_on(fake_kept) == [] and
                   refused.returncode == 2 and not refused.stdout and told in refused.stderr and
                   not (fake / "build" / "port" / "windows-refused").exists() and held.returncode == 0 and
                   "in use by another run now, so a run would stop here" in held.stdout else "FAIL", "demo",
                   "a game still running on the kept drives with no demo.py holding them (found by its settings, on "
                   "Linux or as a Wine path, and the image it runs; not one on another folder, nor another program) "
                   "has a new run refused before the link starts (exit 2), and the dry run says so (%s)" % found))
    shutil.rmtree(image.parent, ignore_errors=True)
    shutil.rmtree(fake_kept, ignore_errors=True)
    return checks


# a stand-in for the link that makes the Windows program (or none, where
# PORT_WINDOW_TEST_SILENT says so) and keeps the words it was given
DEMO_FOLDER_LINK = '''import os, pathlib, sys
args = sys.argv[1:]
out = pathlib.Path("build") / "port" / args[args.index("--tag") + 1] / "windows"
out.mkdir(parents=True, exist_ok=True)
(out / "words.txt").write_text(" ".join(args))
if not os.environ.get("PORT_WINDOW_TEST_SILENT"):
    (out / "image-msvcrt.exe").write_bytes(b"made up")
sys.exit(int(os.environ.get("PORT_WINDOW_TEST_STATUS", "0")))
'''
# and the check of the PC in the same tree: its two files, or the status asked for
DEMO_FOLDER_CHECK = '''import os, pathlib, sys
if os.environ.get("PORT_WINDOW_TEST_CHECK"):
    sys.exit(int(os.environ["PORT_WINDOW_TEST_CHECK"]))
for name in ("check-pc.exe", "by-hand.txt"):
    (pathlib.Path(sys.argv[1]) / name).write_text("made up")
'''
# and port/link/player_folder.py's, which makes the folder in a tree that has
# it: it keeps the words it was given
DEMO_FOLDER_MAKER = '''import json, os, pathlib, sys
pathlib.Path("maker.json").write_text(json.dumps(sys.argv[1:]))
sys.exit(int(os.environ.get("PORT_WINDOW_TEST_MAKER", "0")))
'''


def demo_windows_folder(log, demo, env, fake):
    """demo.py --windows-folder (README.md "On a Windows PC"):
    the Windows program the link makes put in the folder with a start file
    and a guide in Windows's line ends, demo.py's options in the start file,
    the folder's other files left alone; nothing put there when the link
    fails or makes no program; options that mean nothing there refused.
    What the start file does is tested under Wine (--wine, play)"""
    checks = []
    (fake / "port" / "link.py").write_text(DEMO_FOLDER_LINK)
    (fake / "port" / "runtime").mkdir(exist_ok=True)
    (fake / "port" / "runtime" / "pc_check.py").write_text(DEMO_FOLDER_CHECK)
    shutil.copy(ROOT / "recomplauncher.json", fake / "recomplauncher.json")
    folder = OUT / "demo-windows-pc"
    shutil.rmtree(folder, ignore_errors=True)
    (folder / "drives").mkdir(parents=True)
    (folder / "drives" / "kept.txt").write_text("a saved game")

    def make(tag, words, settings=()):
        words = [sys.executable, "port/window/demo.py", "--tag", tag] + words
        p = subprocess.run(words, cwd=fake, capture_output=True, text=True, errors="replace",
                           env=dict(env, **dict(settings)), timeout=60)
        log.append("$ (in %s, the stand-in link) %s\n%s%s" % (fake, " ".join(words), p.stdout, p.stderr))
        return p

    dry = make("folder-dry", ["--windows-folder", str(folder / "dry"), "--dry-run"])
    # (the sound's and the title's settings here are for the PC this runs on)
    p = make("folder-made", ["--windows-folder", str(folder), "--walk", "0.4", "--fullscreen", "--card", "50% Card"],
             {"HALO2_PORT_SOUND_OUTPUT": "pulse", "HALO2_PORT_SOUND_QUEUE_MS": "300", "HALO2_PORT_WINDOW_TITLE_RATE": "1"})
    start = (folder / demo.WINDOWS_START).read_bytes() if (folder / demo.WINDOWS_START).exists() else b""
    guide = (folder / demo.WINDOWS_GUIDE).read_bytes() if (folder / demo.WINDOWS_GUIDE).exists() else b""
    made = fake / "build" / "port" / "folder-made" / "windows" / "words.txt"
    words = made.read_text() if made.exists() else ""
    wanted = [b'if not defined %s set "%s=%s"\r\n' % (name, name, value) for name, value in (
        (b"HALO2_PORT_GRAPHICS", b"vulkan"), (b"HALO2_PORT_SOUND_OUTPUT", b"auto"),
        (b"HALO2_PORT_VULKAN_DEVICE", b"50%% Card"), (b"HALO2_PORT_WINDOW_FULLSCREEN", b"1"),
        (b"HALO2_PORT_WINDOW_SCALE", b"auto"), (b"HALO2_PORT_WINDOW_TITLE_RATE", b"0"),
        (b"HALO2_PORT_WINDOW_WALK", b"0.4"))]
    image = folder / demo.WINDOWS_PROGRAM
    checks.append(("PASS" if p.returncode == 0 and image.exists() and image.read_bytes() == b"made up" and
                   all(line in start for line in wanted) and b"HALO2_PORT_SOUND_QUEUE_MS=300" not in start and
                   b"@" not in start.replace(b"@echo off", b"") and b"@" not in guide and all(text.count(b"\n") == text.count(b"\r\n") > 20 for text in (start, guide))
                   and all(word.encode() in guide for keys, _, element, does in demo.CONTROLS for word in
                       (keys, element, does.split(" (--walk")[0])) and
                   "\r\n".join(demo.OPENING_SCENE).encode() in guide and
                   words.endswith("--windows --windows-library msvcrt") and "--run" not in words and
                   (folder / "drives" / "kept.txt").read_text() == "a saved game" and
                   "%s is ready" % folder in p.stdout and dry.returncode == 0 and
                   not (folder / "dry").exists() and not (fake / "build" / "port" / "folder-dry").exists()
                   else "FAIL", "demo",
                   "demo.py --windows-folder: the Windows program with a start file holding the options given, the "
                   "sound on and no frame rate in the title whatever this PC's own settings are, and a "
                   "guide with the controls and how an opening scene is skipped, in Windows's line ends, the drives "
                   "kept there left alone; the dry run "
                   "makes nothing (exit %d)" % p.returncode))
    # what the guide says of the copy's three parts, the films, the sound, a
    # game that was not let start, and where the report goes
    silent = make("folder-silent", ["--windows-folder", str(folder / "silent"), "--no-sound", "--title-rate"])
    quiet, words = [(folder / "silent" / name).read_text() if (folder / "silent" / name).exists() else "" for name in
                    (demo.WINDOWS_START, demo.WINDOWS_GUIDE)]
    said = " ".join(guide.decode("ascii").split())
    told = [part for part in ("maps the folder with", demo.XBE_NAME + " the game's executable", "bink the folder with",
                              "no decoder for the game's films", "The sound is on, as on the console",
                              "type set HALO2_PORT_SOUND_OUTPUT=off in", '"Status 5" means that the game was not allowed to',
                              "allow %s there" % demo.WINDOWS_PROGRAM, "double-click make-report.cmd", demo.HELP_PAGE,
                              "drop report.txt onto the box") if part not in said]
    page = demo.HELP_PAGE in (ROOT / "port" / "README.md").read_text() and ("Where to send it: " + demo.HELP_PAGE).encode() in start
    checks.append(("PASS" if not told and page and silent.returncode == 0 and
                   'if not defined HALO2_PORT_SOUND_OUTPUT set "HALO2_PORT_SOUND_OUTPUT=off"' in quiet and
                   'if not defined HALO2_PORT_WINDOW_TITLE_RATE set "HALO2_PORT_WINDOW_TITLE_RATE=1"' in quiet and
                   "made without the sound" in words and "The sound is on" not in words else "FAIL", "demo",
                   "demo.py --windows-folder: the guide names the three parts of the player's copy, says what plays the "
                   "films, how to be without the sound, what status 5 means and where the report goes, the page that "
                   "port/README.md links; --no-sound makes a silent folder whose guide says so%s" % (
                       " (not there: %s)" % "; ".join(told) if told else "")))
    # RecompLauncher's file: beside the start file, which it starts, with the
    # folder it puts the player's copy in and the drives' folder given in the
    # variables the start file reads; under it nothing waits for a key
    kept = folder / demo.WINDOWS_LAUNCHER.name
    launcher = json.loads(kept.read_text(encoding="utf-8")) if kept.exists() else {}
    begin, game = launcher.get("start", {}), (launcher.get("inputs") or [{}])[0]
    drives = begin.get("env", {}).get("HALO2_PORT_ROOT", "")
    waits = [line for line in start.split(b"\r\n") if re.search(rb"\bpause\b", line) and not line.startswith(b"rem")]
    checks.append(("PASS" if begin.get("program") == [demo.WINDOWS_START] and (folder / demo.WINDOWS_START).exists() and
                   begin["env"].get("HALO2_PORT_DRIVE_D") == "{install}/" + game.get("into", "") and
                   all(b"%" + name.encode() + b"%" in start or b"if not defined " + name.encode() in start
                       for name in begin["env"]) and
                   drives.startswith("{data}/") and launcher.get("saves", [""])[0] == drives + "/u" and
                   all(place.startswith(drives + "/") for place in launcher["saves"]) and
                   len(waits) == 3 and set(waits) == {b"if not defined RECOMPLAUNCHER pause"} else "FAIL", "demo",
                   "demo.py --windows-folder: RecompLauncher's file beside the start file, which reads the folders it "
                   "gives and waits for no key under it"))
    # the check of the PC: beside the start file in every folder,
    # the guide's first step, and a folder without it is a failed one
    unchecked = make("folder-unchecked", ["--windows-folder", str(folder / "unchecked")],
                     {"PORT_WINDOW_TEST_CHECK": "4"})
    first, play = guide.find(b"check-pc.exe"), guide.find(b"play.cmd")
    checks.append(("PASS" if all((folder / name).read_bytes() == b"made up" for name in ("check-pc.exe", "by-hand.txt")
                                 if (folder / name).exists()) and
                   (folder / "check-pc.exe").exists() and (folder / "by-hand.txt").exists() and
                   0 < first < play and p.stdout.find("start check-pc.exe first") > 0 and
                   unchecked.returncode == 1 and "ended with status 4" in unchecked.stderr and
                   (folder / "unchecked" / demo.WINDOWS_START).exists() else "FAIL", "demo",
                   "demo.py --windows-folder: check-pc.exe and by-hand.txt beside the start file, check-pc.exe the "
                   "guide's first step (byte %d, play.cmd at %d); where they cannot be made, status %d and the reason, "
                   "the game's own files there" % (first, play, unchecked.returncode)))
    # the words the start file looks for in the game's log are the ones the
    # game writes there
    there = [(name, file) for name, file, came in PLAY_LOG_WORDS if (ROOT / came).exists()]
    lacking = [name for name, file in there if getattr(demo, name) not in (ROOT / file).read_text(errors="replace") or
               getattr(demo, name).strip().encode() not in start]
    checks.append(("PASS" if not lacking else "FAIL", "demo",
                   "the start file looks in the game's log for words the game writes there: %d of %d looked up%s%s" % (
                       len(there), len(PLAY_LOG_WORDS),
                       "".join(", %s in %s" % one for one in there),
                       "; not there: " + ", ".join(lacking) if lacking else "")))
    failed = make("folder-failed", ["--windows-folder", str(folder / "failed")], {"PORT_WINDOW_TEST_STATUS": "3"})
    none = make("folder-none", ["--windows-folder", str(folder / "none")], {"PORT_WINDOW_TEST_SILENT": "1"})
    refused = [make("folder-refused", words) for words in (
        ["--windows-folder", str(folder / "no"), "--driver", "dummy"], ["--windows-folder", ""],
        ["--windows-folder", str(folder / "no"), "--sound", "pulse"],
        ["--windows-folder", str(folder / "no"), "--card", 'a "card"'],
        ["--windows-folder", str(image)],
        ["--windows-folder", str(folder / "no"), "--", "--windows", "--windows-run", "5"])]
    checks.append(("PASS" if failed.returncode == 3 and "nothing was put in" in failed.stderr and
                   none.returncode == 1 and "made no Windows program" in none.stderr and
                   [p.returncode for p in refused] == [2] * 6 and
                   not any((folder / name).exists() for name in ("failed", "none", "no")) and
                   not (fake / "build" / "port" / "folder-refused").exists() else "FAIL", "demo",
                   "demo.py --windows-folder puts nothing there when the link fails (its status) or makes no Windows "
                   "program (1), and refuses what means nothing there before the build (%s)" % [
                       p.returncode for p in refused]))
    # the films' decoder: its four files, as the build script leaves them,
    # go beside the program when their folder is named; a folder that lacks
    # one, or has two of a library, is refused before the build
    decoder = OUT / "demo-film-decoder"
    shutil.rmtree(decoder, ignore_errors=True)
    decoder.mkdir(parents=True)
    names = ("avcodec-62.dll", "avutil-60.dll") + demo.FILM_DECODER_TEXTS
    for name in names:
        (decoder / name).write_bytes(b"made up: " + name.encode())
    films = make("folder-films", ["--windows-folder", str(folder / "films"), "--film-decoder", str(decoder)])
    carried = all((folder / "films" / name).exists() and
                  (folder / "films" / name).read_bytes() == b"made up: " + name.encode() for name in names)
    (decoder / "avcodec-61.dll").write_bytes(b"another")
    twice = make("folder-refused", ["--windows-folder", str(folder / "no"), "--film-decoder", str(decoder)])
    (decoder / "avcodec-61.dll").unlink()
    (decoder / demo.FILM_DECODER_TEXTS[0]).unlink()
    lacking = make("folder-refused", ["--windows-folder", str(folder / "no"), "--film-decoder", str(decoder)])
    alone = make("folder-refused", ["--film-decoder", str(decoder), "--dry-run"])
    checks.append(("PASS" if films.returncode == 0 and carried and "their decoder goes beside the program" in films.stdout
                   and "passed over on the Windows PC" in p.stdout and "passed over on the Windows PC" in dry.stdout and
                   not any((folder / name).exists() for name in names) and
                   [q.returncode for q in (twice, lacking, alone)] == [2] * 3 and "more than one file" in twice.stderr and
                   demo.FILM_DECODER_TEXTS[0] in lacking.stderr and "--windows-folder" in alone.stderr and
                   not (folder / "no").exists() and not (fake / "build" / "port" / "folder-refused").exists() and
                   b"The films play from the folder bink" in (folder / "films" / demo.WINDOWS_GUIDE).read_bytes()
                   else "FAIL", "demo",
                   "demo.py --windows-folder --film-decoder DIR: the films' decoder (two libraries, their licence text "
                   "and their note) beside the program, and the guide says that they play; without it the folder has "
                   "none and the output says the films are passed over; a folder with two of a library or without a text, and the option without "
                   "--windows-folder, refused before the build (%s)" % [q.returncode for q in (twice, lacking, alone)]))
    (decoder / demo.FILM_DECODER_TEXTS[0]).write_bytes(b"made up")
    # a tree with the maker of the folder to hand on: that one makes it, from
    # the same build, with every setting and the films' decoder named
    maker = fake / "port" / "link" / demo.PLAYER_FOLDER.name
    maker.parent.mkdir(exist_ok=True)
    maker.write_text(DEMO_FOLDER_MAKER)
    runs = []
    for extra, status in ((["--no-sound"], "0"), (["--film-decoder", str(decoder)], "3")):
        q = make("folder-maker", ["--windows-folder", str(folder / "handed")] + extra, {"PORT_WINDOW_TEST_MAKER": status})
        given = json.loads((fake / "maker.json").read_text()) if (fake / "maker.json").exists() else []
        sets = {given[i + 1] for i, word in enumerate(given) if word == "--set"}
        runs.append(given[:4] == ["--built", "folder-maker", "--windows", str(folder / "handed")] and
                    q.returncode == int(status) and "HALO2_PORT_WINDOW_TITLE_RATE=0" in sets and
                    ("HALO2_PORT_SOUND_OUTPUT=off" if status == "0" else "HALO2_PORT_SOUND_OUTPUT=auto") in sets and
                    (given[-2:] == ["--film-decoder", str(decoder)]) == (status == "3") and
                    "--online-native" in (fake / "build" / "port" / "folder-maker" / "windows" / "words.txt").read_text())
        (fake / "maker.json").unlink(missing_ok=True)
    checks.append(("PASS" if runs == [True, True] and not (folder / "handed").exists() else "FAIL", "demo",
                   "demo.py --windows-folder in a tree with port/link/player_folder.py: that one makes the folder from the "
                   "build with networking, is given every setting (silence too) and the films' decoder, and its status is "
                   "demo.py's (%s)" % runs))
    shutil.rmtree(maker.parent, ignore_errors=True)
    shutil.rmtree(decoder, ignore_errors=True)
    shutil.rmtree(folder, ignore_errors=True)
    return checks


def made_up_card(folder, number, kind, maker, driver):
    """a made-up device in a folder of the kernel's list of them: its
    class, its maker's number, and a link to its kernel driver's folder"""
    place = folder / ("0000:00:%02x.0" % number)
    place.mkdir(parents=True)
    (place / "class").write_text(kind + "\n")
    (place / "vendor").write_text(maker + "\n")
    if driver:
        (folder.parent / "drivers" / driver).mkdir(parents=True, exist_ok=True)
        os.symlink(str(folder.parent / "drivers" / driver), str(place / "driver"))


def demo_cards(log, demo, env, data):
    """demo.py on what will draw the game: the program that
    lists the graphics devices, built and run against a stand-in for the
    host's Vulkan loader (window_test_vulkan.c: devices made up by the
    environment, no driver, a driver that faults or never answers), the
    device a run takes, --card, --cards, a run refused for a name no device
    has, and what a player is told when no card draws (made-up lists of the
    host's cards and drivers, so the checks read the same on any host)"""
    checks = []
    base = OUT / "demo-cards"
    shutil.rmtree(base, ignore_errors=True)
    base.mkdir(parents=True)
    p = run(RUNTIME_CC + ["-Werror", "-c", "port/window/host/vulkan_devices.c", "-o", str(base / "devices.o")], log)
    loader = base / "libvulkan.so.1"
    pl = run(RUNTIME_CC + ["-Werror", "-shared", "-fPIC", "port/window/" + TEST_VULKAN, "-Wl,-soname,libvulkan.so.1",
                           "-o", str(loader)], log)
    program, why = demo.card_program()
    checks.append(("PASS" if p.returncode == 0 and pl.returncode == 0 and program and why is None and
                   demo.elf_kind(str(program)) == demo.ELF_32_X86 else "FAIL", "demo",
                   "the program that lists the graphics devices builds with no warning, a 32-bit x86 program as the "
                   "game is (%s)" % (why or os.path.relpath(str(program), str(ROOT)))))
    if not program or pl.returncode:
        return checks
    # (env has no setting of the port's, so that demo.py's own show: the program asked is given the tests' root)
    here = dict(env, LD_LIBRARY_PATH=str(base), **{demo.ROOT_SETTING: os.environ[demo.ROOT_SETTING]})
    own, package, virtual, soft = (2, "Made-up Card 9000"), (1, "Made-up Graphics"), (3, "Made-up Virtual"), \
        (4, "llvmpipe (made up, 256 bits)")

    def asked(devices, **more):
        return dict(here, PORT_WINDOW_TEST_DEVICES=";".join("%d:%s" % device for device in devices), **more)

    listed = [demo.graphics_devices(asked(devices)) for devices in ([own, soft], [soft], [package, own, soft],
                                                                    [(0, "x\ty")], [soft] * 20)]
    checks.append(("PASS" if listed == [([own, soft], None), ([soft], None), ([package, own, soft], None),
                                        ([(0, "x y")], None), ([soft] * 16, None)] else "FAIL", "demo",
                   "demo.py lists the devices a loader gives, in its order, each with its kind and name (a tab in a "
                   "name made a space; the first 16, as the graphics device takes)"))
    none = demo.graphics_devices(asked([]))
    refused = demo.graphics_devices(dict(here, PORT_WINDOW_TEST_LOADER="refuse"))
    absent = demo.graphics_devices(here, loader="libport-window-absent-vulkan.so.1")
    fault = demo.graphics_devices(dict(here, PORT_WINDOW_TEST_LOADER="fault"))
    waits = demo.graphics_devices(dict(here, PORT_WINDOW_TEST_LOADER="wait"), seconds=1)
    checks.append(("PASS" if none[0] == refused[0] == absent[0] == [] and "give no device" in none[1] and
                   "found no driver a 32-bit program can load (its error -9)" in refused[1] and
                   "no Vulkan loader a 32-bit program can load" in absent[1] and fault[0] is None and
                   "signal 11" in fault[1] and waits[0] is None and "did not answer in 1 s" in waits[1] else "FAIL",
                   "demo", "and says why when it gets none: no device, no driver, no loader; and when a driver faults "
                   "or never answers (the program is stopped after its time), that they are not known"))
    # the device a run takes: the graphics device's rule, and a card of its
    # own named over one in the processor's package
    twin = (2, "Made-up Graphics")
    cases = [
        ([own, soft], "", (0, None)), ([soft, own], "", (1, None)), ([soft], "", (0, None)), ([], "", (None, None)),
        ([package, own, soft], "", (1, own[1])), ([virtual, soft], "", (0, None)), ([virtual, own], "", (1, own[1])),
        ([package, soft], "", (0, None)), ([package, twin], "", (0, None)),
        ([package, own, soft], "Graphics", (0, None)), ([package, own, soft], "llvmpipe", (2, None)),
        ([package, own, soft], "no such", (None, None)),
    ]
    wrong = ["%s, %r: %s" % (devices, wanted, demo.device_choice(devices, wanted))
             for devices, wanted, want in cases if demo.device_choice(devices, wanted) != want]
    checks.append(("PASS" if not wrong else "FAIL", "demo",
                   "the device a run takes: the first that is not a software one, else the first (the graphics "
                   "device's own rule), but a card of its own named over one in the processor's package or a virtual "
                   "machine's, when its name leads there; or the first whose name holds the name asked for: %d cases%s"
                   % (len(cases), " (wrong: %s)" % "; ".join(wrong) if wrong else "")))
    # the rule's words in the graphics device, which this copies: a change
    # there must come here too
    # (the function stands in one of two forms, by the graphics device's state)
    forms = {"port_vulkan_pick": ("strstr(properties.deviceName, wanted) != NULL",
                                  "properties.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU", "chosen < 0 && software >= 0"),
             "port_vk_choose": ("strstr(one.name, wanted)", "VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3",
                                "VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2", "VK_PHYSICAL_DEVICE_TYPE_CPU ? 0 : 1",
                                "if (rank > best)")}
    device = (ROOT / "port" / "graphics" / "graphics_vulkan.c").read_text(errors="replace")
    picks = [(name, re.search(r"static int %s\([^;{]*\)\n\{.*?\n\}\n" % name, device, re.S)) for name in forms]
    picks = [(name, found.group(0)) for name, found in picks if found]
    # (where both stand, one calls the other: the one with the setting in it picks)
    whole = [name for name, text in picks if 'getenv("%s")' % demo.CARD_SETTING in text and all(word in text for word in forms[name])]
    checks.append(("PASS" if whole else "FAIL", "demo", "the graphics device still picks by those rules (%s in port/graphics)" %
                   (", ".join(whole) or "no function that does")))
    # the dry run's words, --card, --cards, a refused run
    dry = [sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy"]

    def said(p):
        lines = p.stdout.splitlines()
        at = next((i for i, line in enumerate(lines) if line.startswith("  what draws the game: ")), None)
        return "" if at is None else lines[at][len("  what draws the game: "):]

    p1 = run(dry, log, env=asked([own, soft]))
    p2 = run(dry, log, env=asked([package, own, soft]))
    p3 = run(dry + ["--card", "Graphics"], log, env=asked([package, own, soft]))
    p4 = run(dry, log, env=asked([own, soft], HALO2_PORT_VULKAN_DEVICE="llvmpipe"))
    p5 = run(dry + ["--graphics", "software"], log, env=dict(here, PORT_WINDOW_TEST_LOADER="fault"))
    p6 = run(dry + ["--graphics", "software", "--card", "x"], log, env=here)
    setting = "  %s=" % demo.CARD_SETTING
    checks.append(("PASS" if said(p1) == "Made-up Card 9000 (a graphics card); also here: %s (a software driver: the "
                   "processor draws) (--card NAME takes another)" % soft[1] and setting not in p1.stdout and
                   said(p2).startswith("Made-up Card 9000 (a graphics card), named for the run by demo.py: the game's "
                                       "own choice would be Made-up Graphics; also here: ") and
                   setting + own[1] in p2.stdout.splitlines() and
                   said(p3).startswith("Made-up Graphics (a graphics card in the processor's package), by the name "
                                       "asked for") and setting + "Graphics" in p3.stdout.splitlines() and
                   said(p4).startswith("%s (a software driver: the processor draws), by the name asked for" % soft[1])
                   and said(p5).startswith("the port's own software path") and p6.returncode == 2 and
                   "goes with the default --graphics vulkan" in p6.stderr and
                   all(p.returncode == 0 for p in (p1, p2, p3, p4, p5)) else "FAIL", "demo",
                   "demo.py's dry run says what draws the game and what else is here, names the card of its own for "
                   "the run where the game would take another, takes --card and the environment's name, and asks no "
                   "loader with --graphics software (where --card is refused)"))
    fresh = "no-card-%d" % os.getpid()
    p1 = run(dry + ["--card", "No Such Card"], log, env=asked([own, soft]))
    p2 = run([sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy", "--seconds", "1",
              "--tag", fresh, "--root", str(base / "drives"), "--card", "No Such Card"], log, env=asked([own, soft]))
    checks.append(("PASS" if p1.returncode == 0 and "has the name asked for, No Such Card" in said(p1) and
                   said(p1).endswith("a run stops here, before the build") and p2.returncode == 2 and not p2.stdout and
                   "nothing was built or started" in p2.stderr and "Made-up Card 9000" in p2.stderr and
                   not (ROOT / "build" / "port" / fresh).exists() and not (base / "drives").exists() else "FAIL",
                   "demo", "demo.py --card with a name no device has: a run is refused (exit 2, nothing built), with "
                   "the devices there are; the dry run says so"))
    cards = [sys.executable, "port/window/demo.py", "--cards"]
    p1 = run(cards, log, env=asked([package, own]))
    p2 = run(cards, log, env=dict(here, PORT_WINDOW_TEST_LOADER="refuse"))
    lines = p1.stdout.splitlines()
    checks.append(("PASS" if p1.returncode == 0 and len(lines) == 3 and "<-" not in lines[1] and
                   lines[2] == "  Made-up Card 9000 (a graphics card)  <- a run draws on this one" and
                   p2.returncode == 1 and p2.stdout.startswith("no graphics device for the game here: ") else "FAIL",
                   "demo", "demo.py --cards lists them, marks the one a run takes and stops (0); with none it says why "
                   "(1); no data folder needed"))
    # what a player is told with no card drawing: the host's cards and
    # drivers (made up)
    pci = base / "pci" / "devices"
    made_up_card(pci, 1, "0x060000", "0x8086", "")                  # not a display's
    made_up_card(pci, 2, "0x030000", "0x8086", "i915")
    made_up_card(pci, 3, "0x030200", "0x10de", "nvidia")
    made_up_card(pci, 4, "0x030000", "0x15ad", "vmwgfx")
    found = demo.host_cards(str(pci))
    checks.append(("PASS" if found == [("Intel", "i915"), ("NVIDIA", "nvidia"), (None, "vmwgfx")] and
                   demo.host_cards(str(base / "none")) == [] else "FAIL", "demo",
                   "demo.py reads the host's graphics cards from the kernel's list: maker and kernel driver (%s)"
                   % found))
    manifests, d32, d64 = base / "icd", base / "lib32", base / "lib64"
    manifests.mkdir()
    for name, bits in (("libboth.so", (32, 64)), ("libonly64.so", (64,)), ("libonly32.so", (32,)), ("libgone.so", ())):
        for n in bits:
            made_up_elf((d32 if n == 32 else d64) / name, n, 3 if n == 32 else 62)
        (manifests / (name + ".json")).write_text('{"ICD": {"library_path": "%s"}}' % name)
    # one driver in two manifests, a form each, named by its path
    for n, folder in ((32, d32), (64, d64)):
        made_up_elf(folder / "libpath.so", n, 3 if n == 32 else 62)
        (manifests / ("path%d.json" % n)).write_text('{"ICD": {"library_path": "%s"}}' % (folder / "libpath.so"))
    (manifests / "broken.json").write_text("{")
    (manifests / "other.json").write_text('{"ICD": 3}')
    missing = demo.drivers_only_64([str(manifests), str(base / "none")], cache=lambda name: [],
                                   dirs=[str(d32), str(d64)])
    checks.append(("PASS" if missing == ["libonly64.so"] else "FAIL", "demo",
                   "demo.py finds the Vulkan drivers a host has in their 64-bit form alone, by the loader's manifests "
                   "(a driver in both forms, in one manifest or two, is not one; a broken manifest is passed over): %s"
                   % missing))
    named, plain = demo.windows_texts({}, "test build 5")[0], demo.windows_texts({})[0]
    look = named.find('find.exe" "port build: test build 5" <')
    checks.append(("PASS" if "echo Halo 2, the native port: test build 5." in named and
                   named.find('set "HALO2_PORT_DATA_CHECK=1"') < look < named.find("goto samebuild") and
                   "%s, is not the one of test build 5." % demo.WINDOWS_PROGRAM in named and "port build" not in plain and
                   "goto done" in named[look:named.find(":samebuild\r\n")] and
                   not re.search(r"@[A-Z_]+@", named + plain) else "FAIL", "demo",
                   "the start file of a build with a name says it, and looks for it in the program's first line, so "
                   "that an older program that stayed in the folder is told and not started; one without a name has none "
                   "of it"))
    nvidia = demo.card_advice([("NVIDIA", "nvidia"), (None, "vmwgfx")], ["libGLX_nvidia.so.0"], "550.163.01")
    unknown = demo.card_advice([("NVIDIA", "nvidia")], [])
    mesa = demo.card_advice([("NVIDIA", "nouveau"), ("AMD", "amdgpu")], [])
    nothing = demo.card_advice([(None, "vmwgfx")], [])
    second = demo.second_card_advice([("Intel", "i915"), ("NVIDIA", "nvidia")], ["libGLX_nvidia.so.0"], "550.1")
    checks.append(("PASS" if any("libnvidia-gl-550:i386" in line for line in nvidia) and
                   any("64-bit form alone: libGLX_nvidia.so.0" in line for line in nvidia) and
                   not any("mesa-vulkan-drivers" in line for line in nvidia) and
                   any("libnvidia-gl-NNN:i386" in line and "NNN: the installed" in line for line in unknown) and
                   not any("NNN" in line for line in nvidia + second) and
                   any("mesa-vulkan-drivers:i386" in line for line in mesa) and
                   not any("libnvidia-gl" in line for line in mesa) and len(nothing) == 1 and
                   "nothing to install" in nothing[0] and "vmwgfx" in nothing[0] and
                   any("libnvidia-gl-550:i386" in line for line in second) and
                   demo.second_card_advice([("Intel", "i915")], ["libGLX_nvidia.so.0"]) == [] and
                   demo.second_card_advice([("NVIDIA", "nvidia")], []) == [] else "FAIL", "demo",
                   "what a player is told to install for a card that cannot draw: NVIDIA's driver by its installed "
                   "number, the Mesa drivers for the others (nouveau's card too), nothing on a host with no such "
                   "card; and for an NVIDIA card beside the one that draws, when only its 32-bit form is missing"))
    # after a run: the graphics device's own line from the log
    out = base / "run"
    out.mkdir()
    (out / "run.log").write_text("image-run.elf\n# standard error\ngraphics: Vulkan backend on (Made-up Card 9000), "
                                 "depth buffer: made up\nport window: made up\n")
    printed = io.StringIO()
    with contextlib.redirect_stdout(printed):
        demo.report_run(out, 0.0, {})
    (out / "run.log").write_text("image-run.elf\n# standard error\ngraphics: Vulkan backend off, the headless device "
                                 "goes on: made up\nport window: made up\n")
    printed_off = io.StringIO()
    with contextlib.redirect_stdout(printed_off):
        demo.report_run(out, 0.0, {})
    checks.append(("PASS" if "  graphics: Vulkan backend on (Made-up Card 9000), depth buffer: made up" in
                   printed.getvalue().splitlines() and "software path" not in printed.getvalue() and
                   "  graphics: Vulkan backend off, the headless device goes on: made up" in
                   printed_off.getvalue().splitlines() and "its own software path" in printed_off.getvalue() else
                   "FAIL", "demo",
                   "after a run demo.py prints the graphics device's own line on what drew it, from the run's log, "
                   "and says what it means when no device did"))
    # this host, for the report
    devices, why = demo.graphics_devices(dict(env, **{demo.ROOT_SETTING: os.environ[demo.ROOT_SETTING]}))
    log.append("this host's graphics devices for a 32-bit program: %s" % (devices or why))
    shutil.rmtree(base, ignore_errors=True)
    return checks


# demo.py keeps the console's drives between runs. A stand-in
# for the link in a made-up tree (it takes --port-root and
# --keep-run-files as port/link.py does) writes as the game would: a line
# more in a file of drive z each run, and a sparse file of a megabyte on
# drive u (the cache partitions' kind); it counts the drives' files it
# found before the run in its report, holds the run PORT_WINDOW_TEST_HOLD
# seconds, and empties a folder of its own after the run unless asked to
# keep it
DEMO_DRIVES_LINK = '''import os, pathlib, shutil, sys, time
args = sys.argv[1:]
tag = args[args.index("--tag") + 1]
out = pathlib.Path("build") / "port" / tag
out.mkdir(parents=True, exist_ok=True)
root = pathlib.Path(args[args.index("--port-root") + 1]) if "--port-root" in args else out / "run" / "root"
keep = "--keep-run-files" in args
before = sum(1 for p in root.rglob("*") if p.is_file()) if root.is_dir() else 0
(root / "z").mkdir(parents=True, exist_ok=True)
with open(str(root / "z" / "runs.txt"), "a") as f:
    f.write("a run\\n")
(root / "u").mkdir(parents=True, exist_ok=True)
with open(str(root / "u" / "cache.bin"), "wb") as f:
    f.truncate(1 << 20)
time.sleep(float(os.environ.get("PORT_WINDOW_TEST_HOLD", "0")))
(out / "run.log").write_text("port window: made up\\n")
(out / "run.txt").write_text("the run ended with exit 0 (run.log); %d files on the drives before the run; root %s\\n" %
                             (before, root))
if not keep:
    shutil.rmtree(str(root))
sys.exit(0)
'''


def demo_kept_drives(log, demo, env, data, fake):
    """demo.py keeps the console's drives between runs (README.md
    "Kept between runs"): the link told to use build/port/window-drives and
    keep its files, or --root's folder, or (--fresh) its own fresh folder;
    what the drives hold counted in drives, files and bytes on disk; the
    start's lines and a line after the run say so; a second run on the same
    folder while one goes is refused before anything starts. fake: the
    made-up tree, whose graphics device calls the window"""
    import fcntl
    checks = []
    # what a folder of drives holds, in counts (made-up drives)
    made = OUT / "demo-drives-count"
    shutil.rmtree(made, ignore_errors=True)
    (made / "z" / "deep").mkdir(parents=True)
    (made / "u").mkdir()
    (made / "z" / "a.txt").write_text("x" * 5000)
    (made / "z" / "deep" / "b.txt").write_text("y")
    with open(str(made / "u" / "sparse.bin"), "wb") as f:
        f.truncate(3 << 20)
    (made / "loose.txt").write_text("not a drive")
    os.symlink(str(made / "z"), str(made / "elsewhere"))
    summary = demo.drives_summary(made)
    disk = sum(os.lstat(str(p)).st_blocks * 512 for p in (made / "z" / "a.txt", made / "z" / "deep" / "b.txt",
                                                        made / "u" / "sparse.bin"))
    words = demo.drives_text(summary)
    checks.append(("PASS" if summary == (2, 3, 5001 + (3 << 20), disk) and
                   words.startswith("2 drives, 3 files: ") and "3.0 MB in size" in words and
                   demo.drives_summary(made / "no-such") is None and
                   demo.drives_text(None).startswith("none yet") and
                   demo.drives_text((0, 0, 0, 0)).startswith("none yet") else "FAIL", "demo",
                   "demo.py counts the drives' folders (not a loose file or a link), their files and bytes, and the "
                   "bytes on disk apart (a sparse file of 3 MB holds %d): %s" % (
                       os.lstat(str(made / "u" / "sparse.bin")).st_blocks * 512, words)))
    shutil.rmtree(made, ignore_errors=True)
    # the dry run in this tree: the default folder, --root, --fresh
    kept = ROOT / "build" / "port" / "window-drives"
    dry = [sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy"]
    p = run(dry, log, env=env)
    lines = p.stdout.splitlines()
    command = next((line for line in lines if line.startswith("  command: ")), "")
    said = next((line for line in lines if line.startswith("  the console's drives: ")), "")
    checks.append(("PASS" if p.returncode == 0 and "--port-root %s --keep-run-files" % kept in command and
                   said.startswith("  the console's drives: kept between runs in build/port/window-drives (") and
                   "--fresh for a blank console, --root DIR for another folder" in said and
                   demo.KEPT_DRIVES == kept else "FAIL", "demo",
                   "demo.py's dry run: the console's drives kept between runs in build/port/window-drives (the link "
                   "given --port-root and --keep-run-files), and the line says so"))
    other = OUT / "demo-drives-other"
    pr = run(dry + ["--root", str(other)], log, env=env)
    pf = run(dry + ["--fresh"], log, env=env)
    pb = run(dry + ["--fresh", "--root", str(other)], log, env=env)
    fresh_lines = pf.stdout.splitlines()
    checks.append(("PASS" if pr.returncode == 0 and "--port-root %s --keep-run-files" % other in pr.stdout and
                   "  the console's drives: kept between runs in %s (none yet" % os.path.relpath(str(other), str(ROOT))
                   in pr.stdout and
                   pf.returncode == 0 and "--port-root" not in pf.stdout and "--keep-run-files" not in pf.stdout and
                   "  the console's drives: fresh: a blank console in the link's run folder, emptied after the run "
                   "(--fresh)" in fresh_lines and pb.returncode == 2 and "do not go together" in pb.stderr and
                   not other.exists() else "FAIL", "demo",
                   "demo.py --root DIR keeps the drives there, --fresh gives the link no folder (its own fresh one, "
                   "emptied), the two together are refused; a dry run makes no folder"))
    # runs with the stand-in link in the made-up tree
    (fake / "port" / "link.py").write_text(DEMO_DRIVES_LINK)
    fake_kept = fake / "build" / "port" / "window-drives"
    shutil.rmtree(fake_kept, ignore_errors=True)

    def demo_run(tag, more=(), hold=0, wait=True):
        command = [sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy", "--seconds", "5",
                   "--tag", tag] + list(more)
        child = subprocess.Popen(command, cwd=fake, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                                 errors="replace", env=dict(env, PORT_WINDOW_TEST_HOLD=str(hold)))
        if not wait:
            return child
        out, err = child.communicate(timeout=120)
        log.append("$ (in %s, the stand-in link) %s\n%s%s" % (fake, " ".join(command), out, err))
        report = fake / "build" / "port" / tag / "run.txt"
        return child.returncode, out.splitlines(), err, report.read_text() if report.exists() else ""

    runs = fake_kept / "z" / "runs.txt"
    first = demo_run("drives-1")
    second = demo_run("drives-2")
    after_line = "demo.py: the console's drives, kept for the next run in build/port/window-drives: "
    checks.append(("PASS" if first[0] == 0 and "0 files on the drives before the run; root %s" % fake_kept in first[3]
                   and any(line.startswith("  the console's drives: kept between runs in build/port/window-drives "
                                           "(none yet: a blank console") for line in first[1]) and
                   any(line.startswith(after_line + "2 drives, 2 files: ") for line in first[1]) and
                   second[0] == 0 and "2 files on the drives before the run" in second[3] and
                   any(line.startswith("  the console's drives: kept between runs in build/port/window-drives "
                                       "(2 drives, 2 files: ") for line in second[1]) and
                   runs.exists() and runs.read_text().count("a run") == 2 else "FAIL", "demo",
                   "two runs: the second finds what the first wrote on the drives (the stand-in link: 2 files before "
                   "it, its file of drive z two lines long), the start's line and the line after each run say what "
                   "the folder holds"))
    third = demo_run("drives-3", ["--fresh"])
    checks.append(("PASS" if third[0] == 0 and "0 files on the drives before the run" in third[3] and
                   not any(line.startswith(after_line) for line in third[1]) and
                   runs.read_text().count("a run") == 2 and
                   not (fake / "build" / "port" / "drives-3" / "run" / "root").exists() else "FAIL", "demo",
                   "--fresh: the run starts on blank drives of the link's own, emptied after it, and the kept "
                   "folder is left as it was"))
    # a run on the folder while another holds it: refused before the link
    # starts; first this test's own hold of the lock, then a demo run's
    fd = os.open(str(fake_kept), os.O_RDONLY)
    fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    refused = demo_run("drives-refused")
    dry_held = subprocess.run([sys.executable, "port/window/demo.py", "--data", str(data), "--driver", "dummy",
                               "--dry-run"], cwd=fake, capture_output=True, text=True, errors="replace", env=env)
    os.close(fd)
    holding = demo_run("drives-holding", hold=3, wait=False)
    began = time.time()
    while time.time() - began < 30 and not (fake / "build" / "port" / "drives-holding" / "run.txt").exists() and \
            runs.read_text().count("a run") < 3:
        time.sleep(0.1)
    during = demo_run("drives-during")
    out, err = holding.communicate(timeout=120)
    log.append("$ (in %s, the stand-in link holding 3 s) demo.py ... --tag drives-holding\n%s%s" % (fake, out, err))
    checks.append(("PASS" if refused[0] == 2 and not refused[1] and "in use by another run of demo.py" in refused[2]
                   and not (fake / "build" / "port" / "drives-refused").exists() and dry_held.returncode == 0 and
                   "in use by another run now, so a run would stop here" in dry_held.stdout and
                   during[0] == 2 and "in use by another run of demo.py" in during[2] and
                   not (fake / "build" / "port" / "drives-during").exists() and holding.returncode == 0 and
                   runs.read_text().count("a run") == 3 else "FAIL", "demo",
                   "a run on the kept drives while their lock is held (by this test; by a demo.py run whose game "
                   "goes on 3 s) is refused before the link starts (exit 2, why on the standard error), the dry run "
                   "says a run would stop there, and the run that holds it goes on to its end"))
    shutil.rmtree(fake_kept, ignore_errors=True)
    return checks


def demo_own_answer(log, demo, env, data, fake):
    """demo.py where the game source fills a stand-in's global itself (made-up
    game files in a made-up tree whose link offers the stand-in for
    g_484b38): a start-up registration's record that takes the global's
    address is found, with its place, in src/*.cpp and include/*.h;
    comments, strings, a logical and, a field's address through the global
    and a longer name are not; the dry run then leaves the stand-in out and
    names the place, and a stand-in given after -- is passed as given with
    a note"""
    checks = []
    src = fake / "src"
    include = fake / "include"
    src.mkdir(parents=True, exist_ok=True)
    include.mkdir(parents=True, exist_ok=True)
    (src / "made_up_a.cpp").write_text(
        "// a record { create, 0, &g_484b38 } in a comment\n/* &g_484b38 */\nchar const *text = \"&g_484b38\";\n"
        "void a()\n{\n\tif (b && g_484b38) c();\n\tif (b&&g_484b38) c();\n\tlong *size = &g_484b38->size;\n"
        "\tvoid *other = &g_484b38_other;\n}\n")
    look_alikes = demo.own_answers(fake)
    record = "s_havok_registration g_made_up = { create, 0, (c_sized_reference_base **)&g_484b38 };\n"
    (src / "made_up_b.cpp").write_text("// a made-up registration\n\n" + record)
    found = demo.own_answers(fake)
    (src / "made_up_b.cpp").unlink()
    (include / "made_up.h").write_text("void *made_up = (void *)& ::g_484b38;\n")
    in_header = demo.own_answers(fake)
    (include / "made_up.h").unlink()
    checks.append(("PASS" if look_alikes == {} and found == {"g_484b38": "src/made_up_b.cpp:3"} and
                   in_header == {"g_484b38": "include/made_up.h:1"} and demo.own_answers(OUT / "demo-no-such-tree") ==
                   {} else "FAIL", "demo",
                   "demo.py finds where the game source fills g_484b38 itself: a start-up registration's record that "
                   "takes its address (src/*.cpp and include/*.h, with its file and line), and not in a comment, a "
                   "string, a logical and, a field's address through it or a longer name (look-alikes %r, record "
                   "%r, header %r)" % (look_alikes, found, in_header)))
    dry = [sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy"]

    def dry_run(extra):
        p = subprocess.run(dry + extra, cwd=fake, capture_output=True, text=True, errors="replace", env=env)
        log.append("$ (in %s) demo.py --dry-run --data ... --driver dummy %s\n%s%s" % (fake, " ".join(extra),
                                                                                       p.stdout, p.stderr))
        out = p.stdout.splitlines()
        return (p.returncode, next((x for x in out if x.startswith("  command: ")), ""),
                next((x for x in out if x.startswith("  the first level: ")), ""),
                [x for x in out if x.startswith("  note: ")])

    without = dry_run([])
    (src / "made_up_b.cpp").write_text("// a made-up registration\n\n" + record)
    own = dry_run([])
    given = dry_run(["--", "--stand-in", "g_484b38"])
    shutil.rmtree(src)
    shutil.rmtree(include)
    checks.append(("PASS" if without[0] == 0 and without[1].count("--stand-in g_484b38") == 1 and
                   "the link's stand-in for stop 8" in without[2] and not without[3] and
                   own[0] == 0 and "--stand-in" not in own[1] and
                   own[2] == "  the first level: no stand-in for stop 8, the physics solver's scratch block "
                             "(g_484b38): the game source fills it itself, through a start-up registration "
                             "(src/made_up_b.cpp:3)" and not own[3] and
                   given[0] == 0 and given[1].count("--stand-in g_484b38") == 1 and given[1].count("--stand-in") == 1
                   and "given after --" in given[2] and len(given[3]) == 1 and
                   "src/made_up_b.cpp:3" in given[3][0] and "makes no block of its own" in given[3][0] else "FAIL",
                   "demo", "demo.py's dry run in a made-up tree whose link offers the stand-in for stop 8: passed "
                   "with only look-alikes in the game files; left out where a registration fills the global, with "
                   "the place named (%r); given after -- it is passed once, as given, with one note that the game's "
                   "own block is then not made (%r)" % (own[2], given[3])))
    return checks


def demo_level(log, demo, env, data, lines, fake):
    """demo.py on the way into the first campaign level: the link's
    stand-in for stop 8 while the tree's link offers it, and where the
    physics library's start-up values come from (stop 9); lines: the dry
    run's in this tree with --driver dummy; fake: a made-up tree"""
    checks = []
    dry = [sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy"]
    # the stand-ins the tree's link offers, read by the link itself
    spec = importlib.util.spec_from_file_location("port_window_link", ROOT / "port" / "link.py")
    link = importlib.util.module_from_spec(spec)
    try:
        spec.loader.exec_module(link)
        offered = link.stand_ins_offered(ROOT)
    except Exception as e:              # noqa: BLE001 (any failure of another part's file is reported, not raised)
        offered = None
        log.append("port/link.py could not be read for its stand-ins: %r" % e)
    ours = [name for name, _ in demo.stand_ins(ROOT)]
    # the globals this tree's game source fills itself (there may be none): their stand-ins are left out
    own_here = demo.own_answers(ROOT)
    passed = [name for name in ours if name not in own_here]
    command = next((line for line in lines if line.startswith("  command: ")), "")
    level = next((line for line in lines if line.startswith("  the first level: ")), "")
    wanted = [name for name, _ in demo.STAND_INS if offered is not None and name in offered]
    checks.append(("PASS" if offered is not None and ours == wanted and
                   all(command.count("--stand-in " + name) == 1 for name in passed) and
                   command.count("--stand-in") == len(passed) and
                   all(name in level for name in ours) and
                   all(where in level for where in own_here.values()) and
                   (ours or own_here or "offers none" in level) else "FAIL", "demo",
                   "demo.py passes the link's stand-ins for the first level that the tree's link offers (%s), each "
                   "once, except where the game source fills the global itself (%s), and its dry run names them"
                   % (", ".join(ours) or "none here", ", ".join("%s at %s" % kv for kv in sorted(own_here.items()))
                      or "none here")))
    p_none = run(dry + ["--no-stand-ins"], log, env=env)
    p_given = run(dry + ["--", "--stand-in", "g_484b38"], log, env=env)
    p_given2 = run(dry + ["--", "--stand-in=g_484b38"], log, env=env)
    command_none = next((x for x in p_none.stdout.splitlines() if x.startswith("  command: ")), "")
    command_given = next((x for x in p_given.stdout.splitlines() if x.startswith("  command: ")), "")
    command_given2 = next((x for x in p_given2.stdout.splitlines() if x.startswith("  command: ")), "")
    checks.append(("PASS" if p_none.returncode == 0 and "--stand-in" not in command_none and
                   (not passed or "--no-stand-ins" in p_none.stdout) and
                   p_given.returncode == 0 and command_given.count("--stand-in g_484b38") == 1 and
                   p_given2.returncode == 0 and command_given2.count("g_484b38") == 1 and
                   (not ours or "given after --" in p_given.stdout) else "FAIL", "demo",
                   "demo.py --no-stand-ins leaves the stand-in out; a stand-in given after -- is passed once, as given"))
    # the stand-ins' file of a made-up tree: both forms of the test, another
    # name alone, no file
    stand = fake / "port" / "link" / "stand_ins.cpp"
    stand.parent.mkdir(parents=True, exist_ok=True)
    stand.write_text("#ifdef PORT_LINK_STAND_IN_g_484b38\n#endif\n")
    plain = demo.stand_ins(fake)
    stand.write_text("#if defined(PORT_LINK_STAND_IN_g_484b38)\n#endif\n")
    defined = demo.stand_ins(fake)
    stand.write_text("#ifdef PORT_LINK_STAND_IN_g_other\n#endif\n")
    other = demo.stand_ins(fake)
    stand.write_text("#ifdef PORT_LINK_STAND_IN_g_484b38\n#endif\n")
    checks += demo_own_answer(log, demo, env, data, fake)
    stand.unlink()
    checks.append(("PASS" if [n for n, _ in plain] == [n for n, _ in defined] == ["g_484b38"] and other == [] and
                   demo.stand_ins(fake) == [] else "FAIL", "demo",
                   "demo.py reads the offered stand-ins as the link does (#ifdef and #if defined), and passes none "
                   "the tree's link does not offer or when it has no stand-ins' file"))
    # where the physics library's start-up values come from (made-up files
    # only: an empty file stands for the executable)
    work = OUT / "demo-xbe"
    if work.exists():
        shutil.rmtree(work)
    (work / "data" / "maps").mkdir(parents=True)
    exe = work / "made-up.xbe"
    exe.write_bytes(b"")
    loader = demo.loader_in_tree(ROOT)
    none = demo.start_up_values(None, {}, str(work / "data"), True)
    named = demo.start_up_values(str(exe), {}, str(work / "data"), True)
    relative = demo.start_up_values(os.path.relpath(exe), {}, str(work / "data"), True)
    missing = demo.start_up_values(str(work / "no-such.xbe"), {}, str(work / "data"), True)
    from_env = demo.start_up_values(None, {demo.XBE_SETTING: str(exe)}, str(work / "data"), True)
    no_loader = demo.start_up_values(str(exe), {}, str(work / "data"), False)
    (work / "data" / demo.XBE_NAME).write_bytes(b"")
    beside = demo.start_up_values(None, {}, str(work / "data"), True)
    checks.append(("PASS" if none[0] == {} and "none found" in none[1] and "stop 9" in none[1] and
                   named[0] == relative[0] == {demo.XBE_SETTING: str(exe.resolve())} and isinstance(missing, str) and
                   from_env[0] == {} and "from the environment" in from_env[1] and
                   no_loader[0] == {} and "no loader" in no_loader[1] and
                   beside[0] == {} and beside[1].startswith("from %s at the root of the data folder" % demo.XBE_NAME) and
                   "none found" not in beside[1] else "FAIL", "demo",
                   "the physics library's start-up values: --xbe's file set as %s, a file that is not there "
                   "refused, the environment's passed through, the loader's own find at the data folder's root "
                   "named, none found said (stop 9), a tree with no loader said" % demo.XBE_SETTING))
    p = run(dry + ["--xbe", str(exe)], log, env=env)
    p_bad = run(dry + ["--xbe", str(work / "no-such.xbe")], log, env=env)
    p_quiet = run(dry, log, env=env)
    p_env = run(dry, log, env=dict(env, **{demo.XBE_SETTING: str(exe)}))
    env_lines = p_env.stdout.splitlines()
    env_taken = next((x for x in env_lines if "taken out of the run's environment" in x), "")
    env_said = next((x for x in env_lines if x.startswith("  the physics library's start-up values: ")), "")
    said = next((x for x in p_quiet.stdout.splitlines()
                 if x.startswith("  the physics library's start-up values: ")), "")
    has_lib = (ROOT / "port" / "library").is_dir() and any(
        demo.XBE_SETTING in f.read_text(errors="replace") for f in (ROOT / "port" / "library").glob("*.c"))
    checks.append(("PASS" if loader == has_lib and p.returncode == 0 and
                   (("  %s=%s" % (demo.XBE_SETTING, exe.resolve()) in p.stdout.splitlines()) == loader) and
                   p_bad.returncode == 2 and "--xbe must name" in p_bad.stderr and
                   (("none found" in said) if loader else ("no loader" in said)) and
                   p_env.returncode == 0 and demo.XBE_SETTING not in env_taken and
                   not any(x.startswith("  %s=" % demo.XBE_SETTING) for x in env_lines) and
                   (("from the environment" in env_said) if loader else ("no loader" in env_said)) else "FAIL", "demo",
                   "demo.py's dry run with --xbe: %s; a file that is not there refused; the environment's %s passed "
                   "through as it is; without either, the dry run says %s" % ("%s set (this tree has the loader)" % demo.XBE_SETTING if loader else
                           "nothing set (this tree has no loader)", demo.XBE_SETTING,
                           "none was found" if loader else "there is no loader")))
    shutil.rmtree(work)
    return checks


def demo_sound(log, demo, env):
    """demo.py's sound: on, but with --no-sound or in a check that shows
    nothing (--driver dummy, which every run here has: a run with sound asks
    for it, or names a display that is not there); the host output
    (HALO2_PORT_SOUND_OUTPUT) and its queue, within the limits the tree's
    sound takes (read here from port/sound/host_output.c on its own); the
    sound's lines picked out of a run's log. Dry runs only: nothing plays"""
    checks = []
    data = OUT / "demo-sound-data"
    (data / "maps").mkdir(parents=True, exist_ok=True)
    dry = [sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy"]
    source = (ROOT / "port" / "sound" / "host_output.c").read_text()
    least = re.search(r"least_queue_ms\s*=\s*(\d+)", source)
    most = re.search(r"most_queue_ms\s*=\s*(\d+)", source)
    limits = (int(least.group(1)), int(most.group(1))) if least and most else None
    checks.append(("PASS" if limits and demo.queue_limits(ROOT) == limits else "FAIL", "demo",
                   "demo.py reads the sound's queue limits from the tree's sound: %s ms" % (
                       "%d to %d" % limits if limits else "none found")))
    # the sound device's own clock (port/sound/mixer.c reads its setting):
    # with it demo.py's default queue is at most 1000 ms, without it 2000
    try:
        clock = "HALO2_PORT_SOUND_TICK_MS" in (ROOT / "port" / "sound" / "mixer.c").read_text()
    except OSError:
        clock = False
    most_default = 1000 if clock else 2000
    checks.append(("PASS" if demo.sound_clock(ROOT, {}) == clock and
                   not demo.sound_clock(ROOT, {"HALO2_PORT_SOUND_TICK_MS": "0"}) else "FAIL", "demo",
                   "demo.py reads whether the tree's sound device renders on its own clock (%s here), and takes "
                   "the clock's setting at 0 as off" % ("yes" if clock else "no")))
    default = str(min(limits[1], most_default)) if limits else "?"

    def settings(p):
        return dict(line.strip().split("=", 1) for line in p.stdout.splitlines()
                    if line.startswith("  HALO2_PORT_") and "=" in line)

    def taken(p):
        return next((line for line in p.stdout.splitlines() if "taken out of the run's environment" in line), "")

    loud = dict(env, HALO2_PORT_SOUND_OUTPUT="pulse", HALO2_PORT_SOUND_WAV=str(OUT / "demo-no-such.wav"),
                HALO2_PORT_SOUND_QUEUE_MS="300")
    shown = dict(loud, DISPLAY=":port-window-test-no-such-display")
    runs = [run(words, log, env=given) for words, given in (
        (dry, loud), (dry[:-2] + ["--no-sound"], shown), (dry[:-2], dict(shown, HALO2_PORT_SOUND_OUTPUT="off")))]
    checks.append(("PASS" if all(p.returncode == 0 and not any(name.startswith("HALO2_PORT_SOUND") for name in settings(p)) and
                                 all(name in taken(p) for name in ("HALO2_PORT_SOUND_OUTPUT", "HALO2_PORT_SOUND_WAV",
                                                                    "HALO2_PORT_SOUND_QUEUE_MS")) and
                                 "  the sound: off (%s)" % why in p.stdout.splitlines() for p, why in zip(runs, (
                                     "a run that shows nothing plays nothing; --sound turns it on", "--no-sound",
                                     "HALO2_PORT_SOUND_OUTPUT=off"))) else "FAIL", "demo",
                   "demo.py is silent in a check that shows nothing, with --no-sound and with the environment's word for "
                   "it: the sound's switches, its wave file and its queue taken out of the run's environment, the dry run "
                   "says why"))
    runs = [settings(run(dry[:-2] + words, log, env=dict(given, **more))).get("HALO2_PORT_SOUND_OUTPUT") for words, given, more in (
        ([], {k: v for k, v in shown.items() if "SOUND" not in k}, {}), ([], shown, {}), (["--sound", "alsa"], shown, {}))]
    both = run(dry[:-2] + ["--sound", "--no-sound"], log, env=shown)
    checks.append(("PASS" if runs == ["auto", "pulse", "alsa"] and both.returncode == 2 and not both.stdout else "FAIL", "demo",
                   "demo.py plays the sound unasked: the auto output, or the one the environment names, or --sound's "
                   "before both (%s); --sound and --no-sound together are refused" % ", ".join(map(str, runs))))
    quiet = dict(env)
    for name in list(quiet):
        if name.startswith("HALO2_PORT_SOUND"):
            quiet.pop(name)
    p = run(dry + ["--sound"], log, env=dict(quiet, HALO2_PORT_SOUND_WAV=str(OUT / "demo-no-such.wav")))
    s = settings(p)
    # a tree whose output names its own default measured for the whole
    # game: demo.py sets no queue and the dry run says the output's own
    tree_whole = demo.output_default_queue(ROOT)
    queue_ok = (s.get("HALO2_PORT_SOUND_QUEUE_MS") == default and
                "  the sound: on, through the host's auto output, with a queue of %s ms" % default in
                p.stdout.splitlines()) if tree_whole is None else (
        "HALO2_PORT_SOUND_QUEUE_MS" not in s and
        any(line.startswith("  the sound: on, through the host's auto output, with the output's own default "
                            "queue") for line in p.stdout.splitlines()))
    checks.append(("PASS" if p.returncode == 0 and s.get("HALO2_PORT_SOUND_OUTPUT") == "auto" and
                   queue_ok and "HALO2_PORT_SOUND_WAV" in taken(p) and
                   "HALO2_PORT_SOUND_OUTPUT" not in taken(p) else "FAIL", "demo",
                   "demo.py --sound: the host's auto output with a queue of %s ms (the most the tree's sound takes, "
                   "up to %d %s the device's own clock), the wave file's switch taken out (it would take the sound's "
                   "place)" % (default, most_default, "with" if clock else "without")))
    p = run(dry + ["--sound", "alsa", "--sound-queue", "500", "--", "--press", "a-button@60/1"], log, env=quiet)
    s = settings(p)
    command = next((line for line in p.stdout.splitlines() if line.startswith("  command: ")), "")
    checks.append(("PASS" if p.returncode == 0 and s.get("HALO2_PORT_SOUND_OUTPUT") == "alsa" and
                   s.get("HALO2_PORT_SOUND_QUEUE_MS") == "500" and command.endswith("--press a-button@60/1")
                   else "FAIL", "demo",
                   "demo.py --sound alsa --sound-queue 500: that output and queue; the link's own options after -- "
                   "still reach it"))
    p = run(dry + ["--sound", "pulse"], log, env=dict(quiet, HALO2_PORT_SOUND_QUEUE_MS="300"))
    s = settings(p)
    checks.append(("PASS" if p.returncode == 0 and s.get("HALO2_PORT_SOUND_OUTPUT") == "pulse" and
                   s.get("HALO2_PORT_SOUND_QUEUE_MS") == "300" else "FAIL", "demo",
                   "demo.py --sound pulse: the environment's HALO2_PORT_SOUND_QUEUE_MS kept when --sound-queue "
                   "is not given"))
    refused = []
    for extra, why in ((["--sound", "--sound-queue", str(limits[0] - 1 if limits else 0)], "below the least"),
                       (["--sound", "--sound-queue", str(limits[1] + 1 if limits else 99999)], "above the most"),
                       (["--sound", "--sound-queue", "lots"], "not a number"),
                       (["--sound-queue", "500"], "for a silent run"),
                       (["--sound", "speakers"], "an output the sound does not have")):
        p = run(dry + extra, log, env=quiet)
        if p.returncode != 2 or p.stdout:
            refused.append(why)
    checks.append(("PASS" if not refused else "FAIL", "demo",
                   "demo.py refuses a sound queue below or above the tree's limits or not a number, a queue for a silent "
                   "run and an unknown output%s" % (": not refused: " + ", ".join(refused) if refused else "")))
    p = run(dry + ["--sound", "--sound-queue", str(limits[1] if limits else 2000)], log,
            env=dict(quiet, HALO2_PORT_SOUND_QUEUE_MS="1"))
    checks.append(("PASS" if p.returncode == 0 and settings(p).get("HALO2_PORT_SOUND_QUEUE_MS") ==
                   str(limits[1] if limits else 2000) else "FAIL", "demo",
                   "demo.py's --sound-queue rules over the environment's queue"))
    # another tree's sound: its limits are the ones taken (a queue
    # with a lead takes up to 10000), the default stays at 2000 without the
    # device's clock and 1000 with it; a tree whose limits cannot be read
    # gives demo.py's own
    fake = OUT / "demo-sound-tree"
    shutil.rmtree(fake, ignore_errors=True)
    (fake / "port" / "sound").mkdir(parents=True)
    (fake / "port" / "sound" / "host_output.c").write_text(
        "enum { default_queue_ms = 200, least_queue_ms = 20, most_queue_ms = 10000 };\n")
    wide = demo.queue_limits(fake)
    (fake / "port" / "sound" / "host_output.c").write_text("enum { most_queue_ms = 1500 };\n")
    unread = demo.queue_limits(fake)
    (fake / "port" / "sound" / "host_output.c").write_text(
        "enum { least_queue_ms = 10, most_queue_ms = 1500 };\n")
    narrow = demo.queue_limits(fake)
    missing = demo.queue_limits(fake / "none")
    no_clock = demo.sound_clock(fake, {})
    (fake / "port" / "sound" / "mixer.c").write_text('static const char *tick = "HALO2_PORT_SOUND_TICK_MS";\n')
    ticking = demo.sound_clock(fake, {})
    ticking_off = demo.sound_clock(fake, {"HALO2_PORT_SOUND_TICK_MS": " 0"})
    ticking_on = demo.sound_clock(fake, {"HALO2_PORT_SOUND_TICK_MS": "20"})
    shutil.rmtree(fake)
    checks.append(("PASS" if wide == (20, 10000) and unread == missing == demo.QUEUE_LIMITS and narrow == (10, 1500) and
                   demo.sound_settings("auto", None, {}, wide)["HALO2_PORT_SOUND_QUEUE_MS"] == "2000" and
                   demo.sound_settings("auto", None, {}, narrow)["HALO2_PORT_SOUND_QUEUE_MS"] == "1500" and
                   demo.sound_settings("auto", "8000", {}, wide)["HALO2_PORT_SOUND_QUEUE_MS"] == "8000" and
                   isinstance(demo.sound_settings("auto", "8000", {}, narrow), str) and
                   demo.sound_settings(None, "8000", {}, narrow) == {} else "FAIL", "demo",
                   "demo.py's queue with another tree's sound: its limits taken (%s), the default at most 2000 ms "
                   "(and the tree's most below that), demo.py's own limits %s when the tree's cannot be read" % (
                       wide, demo.QUEUE_LIMITS)))
    def queue(*given):
        # the queue demo.py sets, or its refusal's text
        made = demo.sound_settings(*given)
        return made.get("HALO2_PORT_SOUND_QUEUE_MS") if isinstance(made, dict) else made

    checks.append(("PASS" if not no_clock and ticking and not ticking_off and ticking_on and
                   queue("auto", None, {}, wide, True) == "1000" and
                   queue("auto", None, {}, (10, 800), True) == "800" and
                   queue("auto", None, {}, wide, False) == "2000" and
                   queue("auto", None, {"HALO2_PORT_SOUND_QUEUE_MS": "4000"}, wide, True) == "4000" and
                   queue("auto", "6000", {}, wide, True) == "6000"
                   else "FAIL", "demo",
                   "with the sound device's own clock in another tree's sound (its mixer.c reads the clock's "
                   "setting) the default queue is at most 1000 ms (by measures of the first level on a busy "
                   "host), and the tree's most below that; at 2000 ms without it or with the setting at 0; "
                   "--sound-queue and the environment's queue still rule"))
    # the same through demo.py's own dry run, in a made-up tree whose sound
    # has the clock, and then without it
    tree = OUT / "demo-sound-clock-tree"
    shutil.rmtree(tree, ignore_errors=True)
    (tree / "port" / "window").mkdir(parents=True)
    (tree / "port" / "sound").mkdir(parents=True)
    shutil.copy(WINDOW / "demo.py", tree / "port" / "window" / "demo.py")
    (tree / "port" / "sound" / "host_output.c").write_text("enum { least_queue_ms = 10, most_queue_ms = 10000 };\n")
    (tree / "port" / "sound" / "mixer.c").write_text('static const char *tick = "HALO2_PORT_SOUND_TICK_MS";\n')
    queues = []
    for name, extra in (("clock", {}), ("clock off", {"HALO2_PORT_SOUND_TICK_MS": "0"}), ("no clock", None)):
        if extra is None:
            (tree / "port" / "sound" / "mixer.c").unlink()
            extra = {}
        p = subprocess.run([sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy",
                            "--sound"], cwd=tree, capture_output=True, text=True, errors="replace",
                           env=dict(quiet, **extra))
        log.append("$ (in %s, %s) demo.py --dry-run --sound\n%s%s" % (tree, name, p.stdout, p.stderr))
        queues.append(settings(p).get("HALO2_PORT_SOUND_QUEUE_MS") if p.returncode == 0 else "exit %d" % p.returncode)
    shutil.rmtree(tree)
    checks.append(("PASS" if queues == ["1000", "2000", "2000"] else "FAIL", "demo",
                   "demo.py --sound's dry run in a made-up tree: a queue of 1000 ms where its sound has the clock, "
                   "2000 ms with the clock's setting at 0 and where it has none (%s)" % ", ".join(map(str, queues))))
    # a host output whose own default is measured for
    # the whole game (the name whole_game_queue_ms in its host_output.c).
    # demo.py then leaves the queue unset, for the Windows image too
    # (no dry spell under Wine through the default);
    # this tree's own reading first
    named = re.search(r"\bwhole_game_queue_ms\b", source) is not None
    own = re.search(r"\bdefault_queue_ms\s*=\s*(\d+)", source)
    tree_default = (int(own.group(1)) if own else 0) if named else None
    checks.append(("PASS" if demo.output_default_queue(ROOT) == tree_default else "FAIL", "demo",
                   "demo.py reads whether the tree's host output has a default queue measured for the whole game: "
                   "%s" % ("%d ms" % tree_default if tree_default else "the name, no number" if named else
                           "no (demo.py sets the queue itself)")))
    whole = OUT / "demo-sound-whole-tree"
    shutil.rmtree(whole, ignore_errors=True)
    (whole / "port" / "sound").mkdir(parents=True)
    (whole / "port" / "sound" / "host_output.c").write_text(
        "enum { default_queue_ms = 250, least_queue_ms = 40, most_queue_ms = 10000 };\n"
        "enum { whole_game_queue_ms = default_queue_ms };\n")
    measured = demo.output_default_queue(whole)
    (whole / "port" / "sound" / "host_output.c").write_text(
        "enum { least_queue_ms = 40, most_queue_ms = 10000 };\nenum { whole_game_queue_ms = 200 };\n")
    unnumbered = demo.output_default_queue(whole)
    (whole / "port" / "sound" / "host_output.c").write_text(
        "enum { default_queue_ms = 200, least_queue_ms = 40, most_queue_ms = 10000 };\n"
        "/* not_whole_game_queue_ms */\n")
    lookalike = demo.output_default_queue(whole)
    absent = demo.output_default_queue(whole / "none")
    shutil.rmtree(whole)
    forty = (40, 10000)
    checks.append(("PASS" if measured == 250 and unnumbered == 0 and lookalike is None and absent is None and
                   demo.sound_settings("auto", None, {}, forty, True, 250) == {"HALO2_PORT_SOUND_OUTPUT": "auto"} and
                   demo.sound_settings("pulse", None, {}, forty, False, 0) == {"HALO2_PORT_SOUND_OUTPUT": "pulse"} and
                   demo.sound_settings("windows", None, {}, forty, True, 250) ==
                   {"HALO2_PORT_SOUND_OUTPUT": "windows"} and
                   demo.sound_settings("windows", None, {}, forty, False, 0) ==
                   {"HALO2_PORT_SOUND_OUTPUT": "windows"} and
                   queue("windows", None, {}, forty, True, None) == "1000" and
                   queue("windows", None, {}, forty, False, None) == "2000" and
                   queue("auto", None, {"HALO2_PORT_SOUND_QUEUE_MS": "600"}, forty, True, 250) == "600" and
                   queue("windows", None, {"HALO2_PORT_SOUND_QUEUE_MS": "700"}, forty, True, 250) == "700" and
                   queue("auto", "300", {}, forty, True, 250) == "300" and
                   isinstance(queue("auto", "20", {}, forty, True, 250), str) and
                   queue("auto", None, {}, forty, True, None) == "1000" and
                   not hasattr(demo, "windows_image")
                   else "FAIL", "demo",
                   "with a host output whose default is measured for the whole game (whole_game_queue_ms, read "
                   "only as a whole name, its default_queue_ms read when given) demo.py leaves the queue unset, "
                   "for the windows output as for the others, with or without the clock; "
                   "the environment's queue and --sound-queue still rule and are still held to the limits; a tree "
                   "without the name keeps 1000 ms (2000 without the clock), the windows output too"))
    tree = OUT / "demo-sound-whole-run-tree"
    shutil.rmtree(tree, ignore_errors=True)
    (tree / "port" / "window").mkdir(parents=True)
    (tree / "port" / "sound").mkdir(parents=True)
    shutil.copy(WINDOW / "demo.py", tree / "port" / "window" / "demo.py")
    (tree / "port" / "sound" / "host_output.c").write_text(
        "enum { default_queue_ms = 200, least_queue_ms = 40, most_queue_ms = 10000 };\n"
        "enum { whole_game_queue_ms = default_queue_ms };\n")
    (tree / "port" / "sound" / "mixer.c").write_text('static const char *tick = "HALO2_PORT_SOUND_TICK_MS";\n')
    said = []
    for extra in ([], ["--", "--windows", "--windows-run", "900"], ["--sound-queue", "500"], ["windows"],
                  ["windows", "--", "--windows-run=900"]):
        p = subprocess.run([sys.executable, "port/window/demo.py", "--dry-run", "--data", str(data), "--driver", "dummy",
                            "--sound"] + extra, cwd=tree, capture_output=True, text=True, errors="replace", env=quiet)
        log.append("$ (in %s) demo.py --dry-run --sound %s\n%s%s" % (tree, " ".join(extra), p.stdout, p.stderr))
        line = next((line for line in p.stdout.splitlines() if line.startswith("  the sound: ")), "")
        said.append((p.returncode, settings(p).get("HALO2_PORT_SOUND_QUEUE_MS"), settings(p).get("HALO2_PORT_SOUND_OUTPUT"),
                     line))
    shutil.rmtree(tree)
    own_line = "  the sound: on, through the host's %s output, with the output's own default queue (200 ms, " \
               "measured for the whole game)"
    checks.append(("PASS" if said[0][:3] == (0, None, "auto") and said[0][3] == own_line % "auto" and
                   said[1][:3] == (0, None, "auto") and said[1][3] == own_line % "auto" and
                   said[2][:3] == (0, "500", "auto") and said[2][3].endswith("with a queue of 500 ms") and
                   said[3][:3] == (0, None, "windows") and said[3][3] == own_line % "windows" and
                   said[4][:3] == (0, None, "windows") and said[4][3] == own_line % "windows" else "FAIL", "demo",
                   "demo.py --sound's dry run in a made-up tree whose output names whole_game_queue_ms: no queue set "
                   "and the output's 200 ms said, with the Windows image after -- too, and with --sound windows "
                   "alone and with --windows-run=900 after --; --sound-queue 500 kept (%s)"
                   % ", ".join(str(row[1]) for row in said)))
    made_up = "\n".join(["link: building"] + ["port window: line %d" % i for i in range(12)] +
                        ["sound: auto output: alsa", "port graphics: other", "sound: alsa output: 3 underruns, 0 frames "
                         "dropped", "  sound: not at the start"])
    window, said = demo.run_lines(made_up)
    checks.append(("PASS" if window == ["port window: line %d" % i for i in range(4)] + ["..."] +
                   ["port window: line %d" % i for i in range(8, 12)] and
                   said == ["sound: auto output: alsa", "sound: alsa output: 3 underruns, 0 frames dropped"]
                   else "FAIL", "demo",
                   "after a run demo.py prints the window's first and last four lines of the run's log and every "
                   "line of the sound's (its choice of output, its losses)"))
    # the frames' table: the lines of counts with their frame's own line
    def counts_group(frame, seconds, rate, lit, checksum):
        return ["port window: %d frames shown (%.2f a second over the last 100), 3 events, 0 reads of port 0; the "
                "window's own time: showing 1.000 ms a frame" % (frame, rate),
                "port window: the picture 640 x 480 at 0, 0 in the window's 640 x 480; full-screen switches 0",
                "port window: frame %d, %.2f s after the window opened: 640 x 480, %d of 307200 pixels not black, "
                "checksum %s" % (frame, seconds, lit, checksum)]
    groups = [(100, 2.5, 40.0, 307200, "0000aaaa"), (200, 70.25, 1.48, 62000, "0000bbbb"), (300, 80.0, 10.26, 0, "811c9dc5"),
              (400, 90.0, 10.0, 0, "811c9dc5"), (500, 190.5, 1.0, 230400, "0000cccc"), (600, 200.0, 10.53, 230400, "0000cccc")]
    counted = "\n".join(["port window: 640 x 480 (scale 1), the opening line"] +
                        [line for group in groups for line in counts_group(*group)] +
                        ["port window: frame 700, 1.00 s after the window opened: 640 x 480, 5 of 307200 pixels not "
                         "black, checksum 0000dddd and more",
                         "a note: port window: frame 800, 2.00 s after the window opened: 640 x 480, 5 of 307200 "
                         "pixels not black, checksum 0000ffff", "sound: auto output: alsa"])
    rows = demo.frame_rows(counted)
    table = demo.frame_table(rows)
    window, _ = demo.run_lines(counted)
    checks.append(("PASS" if rows == [(f, t, r, 640, 480, lit, c) for f, t, r, lit, c in groups] and
                   len(table) == 7 and table[0].split() == ["frame", "seconds", "a", "second", "not", "black", "checksum"] and
                   table[1].split() == ["100", "2.50", "40.00", "307200", "of", "307200", "0000aaaa"] and
                   table[3].endswith("811c9dc5  black") and table[4].endswith("811c9dc5  black") and
                   table[5].split()[:3] == ["500", "190.50", "1.00"] and
                   table[6].endswith("0000cccc  the same picture as the row before") and
                   not any("s after the window opened" in line and "checksum" in line and "and more" not in line
                           for line in window) and len(window) == 9 and
                   demo.frame_table([]) == [] and demo.frame_rows(made_up) == [] else "FAIL", "demo",
                   "after a run demo.py prints a table of the frames the window's lines of counts tell: a row for "
                   "each line's frame (the seconds since the window opened, the frames a second of the counts line "
                   "of the same frame, the pixels not black, the checksum), a black frame and a picture seen again "
                   "said so, a line that only looks like a frame's or only holds one left out, and the frames' lines kept out of the "
                   "window's first and last four"))
    many = demo.frame_table([(n * 100, n * 10.0, 5.0, 640, 480, n, "%08x" % n) for n in range(1, 91)])
    lone = demo.frame_table([(100, 2.0, None, 640, 480, 7, "0000eeee")])
    checks.append(("PASS" if len(many) == 1 + demo.FRAME_ROWS_FIRST + 1 + demo.FRAME_ROWS_LAST and
                   many[demo.FRAME_ROWS_FIRST].split()[0] == "2000" and "30 rows left out" in many[demo.FRAME_ROWS_FIRST + 1] and
                   many[demo.FRAME_ROWS_FIRST + 2].split()[0] == "5100" and many[-1].split()[0] == "9000" and
                   lone[1].split() == ["100", "2.00", "-", "7", "of", "307200", "0000eeee"] else "FAIL", "demo",
                   "the frames' table of a long run keeps its first %d and last %d rows and says how many it left "
                   "out; a frame's line with no counts line beside it has no rate, and a frame with a few pixels "
                   "lit is not called black" % (
                       demo.FRAME_ROWS_FIRST, demo.FRAME_ROWS_LAST)))
    # the run's stretches: rows in a row of one kind, the rate over each
    # from the row before it (from the window's opening for the first)
    stretches = demo.frame_stretches(rows)
    lines = demo.stretch_table(rows)
    expect = [("changing pictures", 100, 100, 1, 100 / 2.5, 100.0, 100.0),
              ("changing pictures", 200, 200, 1, 100 / 67.75, 100.0 * 62000 / 307200, 100.0 * 62000 / 307200),
              ("black", 300, 400, 2, 200 / 19.75, 0.0, 0.0),
              ("changing pictures", 500, 500, 1, 100 / 100.5, 75.0, 75.0),
              ("the same picture", 600, 600, 1, 100 / 9.5, 75.0, 75.0)]
    checks.append(("PASS" if len(stretches) == len(expect) and
                   all(got[0] == want[0] and got[1][0] == want[1] and got[2][0] == want[2] and got[3] == want[3] and
                       got[4] is not None and abs(got[4] - want[4]) < 1e-9 and abs(got[5] - want[5]) < 1e-9 and
                       abs(got[6] - want[6]) < 1e-9
                       for got, want in zip(stretches, expect)) and
                   len(lines) == 6 and lines[0].split() == ["frames", "seconds", "rows", "a", "second", "not", "black",
                                                            "what"] and
                   lines[1].split() == ["100", "2.50", "1", "40.00", "100.0", "%", "changing", "pictures"] and
                   lines[2].split() == ["200", "70.25", "1", "1.48", "20.2", "%", "changing", "pictures"] and
                   lines[3].split() == ["300", "to", "400", "80.00", "to", "90.00", "2", "10.13", "0", "%", "black"] and
                   lines[4].split() == ["500", "190.50", "1", "1.00", "75.0", "%", "changing", "pictures"] and
                   lines[5].split() == ["600", "200.00", "1", "10.53", "75.0", "%", "the", "same", "picture"] and
                   demo.frame_stretches([]) == [] and demo.stretch_table([]) == [] else "FAIL", "demo",
                   "after the frames' table demo.py prints the run's stretches: rows in a row that are black, the "
                   "same picture as the row before or changing pictures (a full picture and the load's screen "
                   "apart), each with its frames and seconds, its rows, its frames a second from the row before it "
                   "(from the window's opening for the first) and the least and most share of pixels not black"))
    # changing pictures split where the share lit moves by more than the
    # step from the row before; a slow drift stays one stretch
    def lit_rows(shares):
        return [((i + 1) * 100, (i + 1) * 10.0, 10.0, 640, 480, int(307200 * share / 100), "%08x" % (i + 1))
                for i, share in enumerate(shares)]
    jumps = demo.frame_stretches(lit_rows([100, 95, 80, 85, 75, 74, 90]))
    drift = demo.frame_stretches(lit_rows([100, 92, 84, 76, 68]))
    checks.append(("PASS" if demo.STRETCH_SHARE_STEP == 10.0 and
                   [(st[1][0], st[2][0], st[3], st[5], st[6]) for st in jumps] ==
                   [(100, 200, 2, 95.0, 100.0), (300, 600, 4, 74.0, 85.0), (700, 700, 1, 90.0, 90.0)] and
                   [(st[1][0], st[2][0], st[5], st[6]) for st in drift] == [(100, 500, 68.0, 100.0)] else "FAIL", "demo",
                   "a stretch of changing pictures ends where the share of pixels not black moves by more than %g "
                   "points from the row before, down or up (100, 95 | 80, 85, 75, 74 | 90), and a slow drift by "
                   "less each row stays one stretch (100, 92, 84, 76, 68); each stretch's least and most share are "
                   "its rows' own" % demo.STRETCH_SHARE_STEP))
    few = demo.stretch_table([(100, 1.0, None, 640, 480, 3, "0000aaaa"), (200, 2.0, None, 640, 480, 0, "811c9dc5"),
                              (300, 2.0, None, 640, 480, 0, "811c9dc5")])
    long_run = [(n * 100, n * 10.0, 10.0, 640, 480, 0 if n % 2 else 1000 + n, "%08x" % n) for n in range(1, 51)]
    cut = demo.stretch_table(long_run)
    checks.append(("PASS" if few[1].split()[-4:] == ["<0.1", "%", "changing", "pictures"] and
                   few[2].split() == ["200", "to", "300", "2.00", "to", "2.00", "2", "200.00", "0", "%", "black"] and
                   len(cut) == 1 + demo.STRETCH_ROWS_FIRST + 1 + demo.STRETCH_ROWS_LAST and
                   "10 stretches left out" in cut[1 + demo.STRETCH_ROWS_FIRST] and
                   cut[1].split()[0] == "100" and cut[demo.STRETCH_ROWS_FIRST].split()[0] == "2000" and
                   cut[demo.STRETCH_ROWS_FIRST + 2].split()[0] == "3100" and cut[-1].split()[0] == "5000"
                   else "FAIL", "demo",
                   "a stretch of a few lit pixels is not said to have none (<0.1 %%), a stretch whose rows share one "
                   "time has its rate from the row before, and the stretches of a long run keep their first %d and "
                   "last %d and say how many were left out" % (demo.STRETCH_ROWS_FIRST, demo.STRETCH_ROWS_LAST)))
    text = demo.frames_file_text(rows + [(700, 300.0, None, 640, 480, 5, "0000dddd")])
    file_rows = [line.split("\t") for line in text.splitlines()]
    checks.append(("PASS" if text.endswith("\n") and len(file_rows) == 8 and
                   file_rows[0] == ["frame", "seconds", "a second", "width", "height", "not black", "checksum",
                                    "what"] and
                   file_rows[1] == ["100", "2.50", "40.00", "640", "480", "307200", "0000aaaa", "changing pictures"] and
                   file_rows[3][-1] == file_rows[4][-1] == "black" and file_rows[6][-1] == "the same picture" and
                   file_rows[7] == ["700", "300.00", "", "640", "480", "5", "0000dddd", "changing pictures"]
                   else "FAIL", "demo",
                   "the whole frames' table as a file: a heading and a tab-separated row for every line of counts, "
                   "with what each row shows, an empty rate where the counts line is missing"))
    work = OUT / "demo-frames"
    shutil.rmtree(work, ignore_errors=True)
    (work / "out" / "windows").mkdir(parents=True)
    long_log = "\n".join(["port window: 640 x 480 (scale 1), the opening line"] +
                         [line for n in range(1, 91) for line in counts_group(
                             n * 100, n * 2.0, 50.0, 0 if n in (40, 41) else 1000 + n % 3, "%08x" % (n % 3))])
    (work / "long.log").write_text(long_log)
    (work / "plain.log").write_text("port window: 640 x 480 (scale 1), the opening line\n")
    frames_cmd = [sys.executable, "port/window/demo.py", "--frames"]
    p_long = run(frames_cmd + [str(work / "long.log")], log)
    p_plain = run(frames_cmd + [str(work / "plain.log")], log)
    p_none = run(frames_cmd + [str(work / "no-such.log"), str(work / "long.log")], log)
    out_long = p_long.stdout.splitlines()
    checks.append(("PASS" if p_long.returncode == 0 and "rows left out" not in p_long.stdout and
                   sum(1 for line in out_long if re.match(r"^  +\d+ +[\d.]+ +[\d.]+ +\d+ of 307200 ", line)) == 90 and
                   "its stretches:" in out_long and
                   any(line.split()[:3] == ["4000", "to", "4100"] and line.endswith("black") for line in out_long) and
                   p_plain.returncode == 1 and "none: no line of counts" in p_plain.stdout and
                   p_none.returncode == 2 and "no-such.log" in p_none.stderr and
                   p_none.stdout.count("its stretches:") == 1 else "FAIL", "demo",
                   "demo.py --frames LOG prints an earlier run's whole frames' table (all 90 rows) and its stretches "
                   "without running anything; a log with no lines of counts says so (status 1), one that cannot be "
                   "read too (status 2), and the others are still printed"))
    out = work / "out"
    (out / "run.log").write_text(counted)
    (out / "windows" / "run.log").write_text(long_log)
    (out / "run.txt").write_text("the run was still going after 30.0 s: at the time limit it was in the frame loop\n")
    began = time.time() - 5
    printed = io.StringIO()
    with contextlib.redirect_stdout(printed):
        demo.report_run(out, began, {})
    said = printed.getvalue().splitlines()
    tsv = (out / "frames.tsv").read_text() if (out / "frames.tsv").is_file() else ""
    tsv_windows = (out / "windows" / "frames.tsv").read_text() if (out / "windows" / "frames.tsv").is_file() else ""
    heading = [i for i, line in enumerate(said) if line.startswith("the run's stretches by those rows")]
    checks.append(("PASS" if tsv == demo.frames_file_text(rows) and
                   tsv_windows == demo.frames_file_text(demo.frame_rows(long_log)) and len(heading) == 2 and
                   said[heading[0] + 1].split()[:3] == ["frames", "seconds", "rows"] and
                   said[heading[0] + 2 + len(expect)] == "  the whole table, a row for every line of counts: %s" % (
                       out / "frames.tsv") and
                   "  the whole table, a row for every line of counts: %s" % (out / "windows" / "frames.tsv") in said and
                   said[-3].startswith("how the run ended") and said[-2] == "  the run was still going after 30.0 s" and
                   said[-1] == "  the run's time limit (--seconds) ended it"
                   else "FAIL", "demo",
                   "after a run demo.py prints the run's stretches after the frames' table, writes the whole table "
                   "beside each log (%s, the Windows program's too) and says where, and still ends with how the run "
                   "ended" % demo.FRAMES_FILE))
    shutil.rmtree(work, ignore_errors=True)
    # a long run: the link keeps the last part of each stream in run.log
    # and the whole stream beside it (port/link.py, write_run_log), naming
    # the file in the stream's heading; demo.py reads the stream whole, so
    # the opening line, the first level's lines and every frame are there
    shutil.rmtree(work, ignore_errors=True)
    cut_out = work / "cut"
    cut_out.mkdir(parents=True)
    opening = "port window: 640 x 480 (scale 1), the opening line of a long run"
    loader_line = "Physics library start-up values were not found. Set HALO2_PORT_XBE."
    stderr = "\n".join([opening, loader_line] + [line for n in range(1, 31) for line in counts_group(
        n * 100, n * 3.0, 33.3, 0 if n in (10, 11) else 2000 + n % 4, "%08x" % (n % 4))]) + "\n"
    keep = 1500
    stdout = "port link: stand-in: g_484b38 points at a zero-filled record of 64 bytes (stop 8: the physics " \
             "solver's scratch block)\n"
    cut_log = "image-run.elf: 30 frames\n# standard output\n%s\n# standard error (its last %d characters; the whole of " \
              "it in run-stderr.txt)\n%s" % (stdout, keep, stderr[-keep:])
    (cut_out / "run.log").write_text(cut_log, encoding="latin-1")
    (cut_out / "run-stderr.txt").write_text(stderr, encoding="latin-1")
    (cut_out / "run.txt").write_text("the run stopped at signal 11 (a memory fault) in a function of the physics "
                                     "library\n")
    began = time.time() - 5
    whole_text, read = demo.log_text(cut_out / "run.log", began)
    old_text, old_read = demo.log_text(cut_out / "run.log", time.time() + 60)
    (cut_out / "run-other.log").write_text(cut_log.replace(stderr[-keep:], stderr[-keep:-1] + "?"),
                                           encoding="latin-1")
    odd_text, odd_read = demo.log_text(cut_out / "run-other.log", began)
    (cut_out / "run-other.log").unlink()
    p_cut = run([sys.executable, "port/window/demo.py", "--frames", str(cut_out / "run.log")], log)
    printed = io.StringIO()
    with contextlib.redirect_stdout(printed):
        demo.report_run(cut_out, began, {})
    said = printed.getvalue().splitlines()
    table = (cut_out / "frames.tsv").read_text() if (cut_out / "frames.tsv").is_file() else ""
    checks.append(("PASS" if read == [cut_out / "run-stderr.txt"] and whole_text.endswith(stderr) and
                   len(demo.frame_rows(whole_text)) == 30 and old_read == [] and
                   0 < len(demo.frame_rows(old_text)) < 30 and odd_read == [] and
                   len(table.splitlines()) == 31 and
                   "  (its stream read whole from %s: the log keeps only its last part)" % (
                       cut_out / "run-stderr.txt") in said and
                   "  " + opening in said and "  " + loader_line in said and "  " + stdout.strip() in said and
                   any("stop 9" in line for line in said[-2:]) and p_cut.returncode == 0 and
                   sum(1 for line in p_cut.stdout.splitlines()
                       if re.match(r"^  +\d+ +[\d.]+ +[\d.]+ +\d+ of 307200 ", line)) == 30 and
                   "its stream read whole from" in p_cut.stdout else "FAIL", "demo",
                   "a long run's log whose standard error the link cut (its last part in run.log, the whole in "
                   "run-stderr.txt, named in the stream's heading): demo.py reads the stream whole, so the "
                   "window's opening line, all 30 frames, the loader's line and the stop-9 hint after the fault "
                   "are there (after a run and with --frames), and says it did; a whole file older than the run, or one that does not end with the "
                   "part the log kept, is not read"))
    shutil.rmtree(work, ignore_errors=True)
    # the Windows program's log (port/link.py, windows_run): windows/run.log
    # keeps the last part of each stream under headings that do not say
    # so, and the run's folder beside it keeps the program's streams whole
    # (run/stdout.txt and run/stderr.txt, with the system's carriage
    # returns); demo.py reads the cut stream whole from there
    win_out = work / "wcut"
    win_dir = win_out / "windows"
    (win_dir / "run").mkdir(parents=True)
    win_stdout = "port windows: start-up done; calling main\n"
    win_tail = "\n--- Wine's own standard error\nwine: a line of its own\n"
    win_log = "image-run-msvcrt.exe under Wine on a desktop with no display driver (a desktop, 1920x1080), 30.0 s, " \
              "exit 5\n--- standard output\n%s\n--- standard error\n%s\n%s" % (win_stdout, stderr[-keep:], win_tail)
    (win_dir / "run.log").write_text(win_log, encoding="latin-1")
    (win_dir / "run" / "stderr.txt").write_bytes(stderr.replace("\n", "\r\n").encode("latin-1"))
    (win_dir / "run" / "stdout.txt").write_bytes(win_stdout.replace("\n", "\r\n").encode("latin-1"))
    (win_dir / "run.txt").write_text("image-run-msvcrt.exe under Wine, 30.0 s, exit 5\nended\ttime limit\tthe run was "
                                     "still going after 30.0 s\n")
    began = time.time() - 5
    w_text, w_read = demo.log_text(win_dir / "run.log", began)
    w_old_text, w_old_read = demo.log_text(win_dir / "run.log", time.time() + 60)
    (win_dir / "run-other.log").write_text(win_log.replace(stderr[-keep:], stderr[-keep:-1] + "?"), encoding="latin-1")
    w_odd_text, w_odd_read = demo.log_text(win_dir / "run-other.log", began)
    (win_dir / "run-other.log").unlink()
    (win_dir / "run-plain.log").write_text(win_log.replace("\n%s\n%s" % (stderr[-keep:], win_tail), "\n%s\n" % (
        stderr[-keep:])), encoding="latin-1")
    w_plain_text, w_plain_read = demo.log_text(win_dir / "run-plain.log", began)
    (win_dir / "run-plain.log").unlink()
    printed = io.StringIO()
    with contextlib.redirect_stdout(printed):
        demo.report_run(win_out, began, {})
    said = printed.getvalue().splitlines()
    checks.append(("PASS" if w_read == [win_dir / "run" / "stderr.txt"] and
                   w_text.endswith("\n--- standard error\n%s\n%s" % (stderr, win_tail)) and
                   ("--- standard output\n%s\n" % win_stdout) in w_text and
                   len(demo.frame_rows(w_text)) == 30 and w_old_read == [] and
                   0 < len(demo.frame_rows(w_old_text)) < 30 and w_odd_read == [] and
                   0 < len(demo.frame_rows(w_odd_text)) < 30 and
                   w_plain_read == [win_dir / "run" / "stderr.txt"] and w_plain_text.endswith(stderr + "\n") and
                   "  (its stream read whole from %s: the log keeps only its last part)" % (
                       win_dir / "run" / "stderr.txt") in said and "  " + opening in said and
                   (win_dir / "frames.tsv").is_file() and
                   len((win_dir / "frames.tsv").read_text().splitlines()) == 31 and
                   said[-1] == "  the run's time limit (--seconds) ended it" else "FAIL", "demo",
                   "a long Windows run's log whose standard error the link cut (its last part in windows/run.log "
                   "under a heading that does not say so, the program's whole stream with its carriage returns in "
                   "the run's folder beside it, windows/run/stderr.txt): demo.py reads the stream whole, with or "
                   "without Wine's own stream after it, so the window's opening line and all 30 frames are there, "
                   "and says it did; the standard output, not cut, is left as it is; a whole file older than the "
                   "run, or one that does not end with the part the log kept, is not read"))
    shutil.rmtree(work, ignore_errors=True)
    stand = "port link: stand-in: g_484b38 points at a zero-filled record of 64 bytes (stop 8: the physics solver's " \
            "scratch block)"
    loader = "Physics library start-up values were not found. Set HALO2_PORT_XBE."
    level = demo.level_lines("\n".join(["port link: building", stand, "port window: line 1", loader,
                                        "  port link: stand-in: not at the start", "sound: auto output: alsa"]))
    checks.append(("PASS" if level == [stand, loader] and demo.level_lines(made_up) == [] else "FAIL", "demo",
                   "after a run demo.py prints the first level's lines of the run's log: the link's stand-in and the "
                   "loader's word on the physics library's start-up values, and nothing else"))
    # the logs it reads them from: the run's, and the Windows program's
    # (the link's --windows), each only when written since the run began
    out = OUT / "demo-logs"
    shutil.rmtree(out, ignore_errors=True)
    (out / "windows").mkdir(parents=True)
    began = time.time()
    for log, age in ((out / "run.log", 0), (out / "windows" / "run.log", 0)):
        log.write_text("port window: opened\n")
        os.utime(log, (began + 1 - age, began + 1 - age))
    both = demo.run_logs(out, began)
    os.utime(out / "run.log", (began - 100, began - 100))
    windows_only = demo.run_logs(out, began)
    (out / "windows" / "run.log").unlink()
    neither = demo.run_logs(out, began)
    shutil.rmtree(out)
    checks.append(("PASS" if both == [out / "run.log", out / "windows" / "run.log"] and
                   windows_only == [out / "windows" / "run.log"] and neither == [] else "FAIL", "demo",
                   "demo.py reads those lines from the run's log and the Windows program's (with the link's "
                   "--windows), each only when written since the run began"))
    shutil.rmtree(data)
    return checks


# demo.py's ways out are tested with stand-ins, so nothing is built and no
# game runs: a "link" that starts a "game" from its output folder (a copy of
# the system's sleep program) and waits for it as an older port/link.py did
# (1), or as it does now (2: the game started with the
# interrupt ignored, and the link itself ends the run at an interrupt as at
# its time limit, with the signal the time limit sends), or that only waits
# (the build, 0), and a driver that calls demo.py's run_link
DEMO_LINK = '''import signal, subprocess, sys, time
out, game, result = sys.argv[1:4]
if game == "2":
    before = signal.signal(signal.SIGINT, signal.SIG_IGN)
    child = subprocess.Popen([out + "/game", "30"])
    signal.signal(signal.SIGINT, before)
    open(result + ".started", "w").write("game")
    try:
        status = child.wait()
        open(result, "w").write("the game ended with status %d by itself" % status)
    except KeyboardInterrupt:
        child.send_signal(signal.SIGTERM)
        status = child.wait()
        open(result, "w").write("the link ended the run as at its time limit: the game ended with status %d" % status)
    sys.exit(0)
if game == "1":
    child = subprocess.Popen([out + "/game", "30"])
    open(result + ".started", "w").write("game")
    status = child.wait()
    open(result, "w").write("the game ended with status %d and the link went on" % status)
    sys.exit(0)
try:
    open(result + ".started", "w").write("build")
    time.sleep(30)
except KeyboardInterrupt:
    open(result, "w").write("the link was interrupted")
    sys.exit(7)
'''
DEMO_DRIVER = '''import importlib.util, os, pathlib, sys
window, link, out, game, result = sys.argv[1:6]
spec = importlib.util.spec_from_file_location("port_window_demo", window + "/demo.py")
demo = importlib.util.module_from_spec(spec)
spec.loader.exec_module(demo)
status = demo.run_link([sys.executable, link, out, game, result], window, dict(os.environ), pathlib.Path(out))
print("link status %d" % status)
'''


def demo_ways_out(log):
    """an interrupt to demo.py's process group (as the terminal's Ctrl+C
    reaches it; the link is in a session of its own): with a game running
    it goes to the game and the link ends its run as usual, or, where the
    game ignores the interrupt, to the link, which ends the run itself;
    with no game it stops the link"""
    checks = []
    work = OUT / "demo-ways"
    shutil.rmtree(work, ignore_errors=True)
    out = work / "out"
    out.mkdir(parents=True)
    sleeper = shutil.which("sleep")
    if not sleeper:
        return [("FAIL", "demo", "the ways out: no sleep program on this host to stand in for the game")]
    shutil.copy(sleeper, out / "game")
    (work / "link.py").write_text(DEMO_LINK)
    (work / "drive.py").write_text(DEMO_DRIVER)
    said = {}
    for label, game in (("game", "1"), ("build", "0"), ("link", "2")):
        result = work / (label + ".txt")
        cmd = [sys.executable, str(work / "drive.py"), str(WINDOW), str(work / "link.py"), str(out), game, str(result)]
        driver = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                  stdin=subprocess.DEVNULL, start_new_session=True)
        limit = time.time() + 20
        while not pathlib.Path(str(result) + ".started").exists() and time.time() < limit and driver.poll() is None:
            time.sleep(0.05)
        time.sleep(0.3)
        if driver.poll() is None:
            # to the driver's whole process group, as a terminal's Ctrl+C
            # goes to its foreground group: the link must not be in it
            os.killpg(driver.pid, signal.SIGINT)
        try:
            text = driver.communicate(timeout=40)[0]
        except subprocess.TimeoutExpired:
            os.killpg(driver.pid, signal.SIGKILL)
            text = driver.communicate()[0] + "\n(the driver did not end)"
        log.append("$ " + " ".join(cmd) + "\n" + text)
        said[label] = (text, result.read_text() if result.exists() else "")
    text, result = said["game"]
    checks.append(("PASS" if result == "the game ended with status %d and the link went on" % -signal.SIGINT and
                   "link status 0" in text and "ending the run" in text else "FAIL", "demo",
                   "an interrupt to demo.py goes to the running game alone: the game ends by the interrupt signal and "
                   "the link goes on to its own end"))
    text, result = said["build"]
    checks.append(("PASS" if result == "the link was interrupted" and "link status 7" in text and
                   "stopping the link" in text else "FAIL", "demo",
                   "an interrupt to demo.py with no game running yet stops the link"))
    text, result = said["link"]
    checks.append(("PASS" if result == "the link ended the run as at its time limit: the game ended with status %d" %
                   -signal.SIGTERM and "link status 0" in text and "the interrupt goes to the link" in text else
                   "FAIL", "demo",
                   "with a link that starts the game with the interrupt ignored and ends the run itself (port/link.py's "
                   "way), an interrupt to demo.py goes to the link, which ends the run as at its "
                   "time limit and goes on to its own end"))
    shutil.rmtree(work, ignore_errors=True)
    return checks


def coff_exports(tools, dll):
    p = subprocess.run([tools["readobj"], "--coff-exports", dll], capture_output=True, text=True)
    return re.findall(r"^\s*Name: (\S+)$", p.stdout, re.M)


# the start file of a Windows PC's folder (demo.py --windows-folder) under
# Wine's own command interpreter: (name, the data folder given: "data" as
# its argument, "beside" for the maps folder beside the start file, None or
# "empty" for a folder with no maps, the program's PORT_WINDOW_TEST_PLAY,
# more settings, the status, words its output must have, words it must not)
PLAY_LETTERS = "\u00dcbung \u043a\u0430\u0440\u0442\u044b \u65e5\u672c"
PLAY_PAGE = "850"
PLAY_CASES = [
    ("argument", "data", "own on", {"HALO2_PORT_WINDOW_SCALE": "3"}, 0,
     ["open: a stand-in's window", "graphics: Vulkan backend on (a stand-in)", "The game ended by itself.",
      "At the game's title press Escape (start).", "Close the game's window to end", "not this text window",
      "In a game, press Escape first and leave by the last line of the menu that opens."],
     ["the processor did", "stopped at a fault", "nothing: the game", "no Vulkan loader", "To ask for help", "Where to send"]),
    ("beside", "beside", "closed off", {}, WINDOWS_CLOSE_STATUS,
     ["graphics: Vulkan backend off (a stand-in)", "So no graphics card drew it: the processor did",
      "ended by its window's close or by Ctrl+C"], ["The game ended by itself.", "stopped at a fault"]),
    ("fault", "data", "fault on", {}, 3,
     ["The game stopped at a fault: the end of", "start-up values were not found, which every game needs",
      "named default.xbe, beside the maps folder"], ["The game ended by itself.", "the processor did"]),
    ("other", "data", "limit on", {}, 5, ["The game ended with status 5: the end of", "Where to send it: https://"],
     ["The game ended by itself.", "stopped at a fault", "ended by its window's close", "its time was up", "Nothing is"]),
    # the same status in the two cases it has words for: the time a setting
    # gives the game, and a game that was not let start (no window's line)
    ("time", "data", "limit on", {"HALO2_PORT_WINDOWS_SECONDS": "77"}, 5,
     ["The game ended because its time was up. Nothing is broken:", "\n77. Take the setting away"],
     ["ended with status", "ended the game with", "To ask for help", "held back"]),
    ("held-back", "data", "held on", {}, 5,
     ["Windows ended the game with status 5: Windows or a virus scanner did not let it run.", "Nothing is broken.",
      "allow halo2-port.exe", "Double-click check-pc.exe", "To ask for help", "nothing: the game ended before"],
     ["The game ended with status", "its time was up"]),
    ("again", "data", "again on", {}, 0,
     ["cannot be written: a game started from this folder still runs", "the second start's status 2",
      "open: a stand-in's window", "The game ended by itself."], ["nothing: the game", "ended with status"]),
    ("data-lines", "data", "data on", {}, 0,
     ["What is wrong with the folder of the game's files:", "port link: game data: a stand-in's file is cut short",
      "port link: game data: a stand-in's folder is missing", "The game ended by itself."],
     ["the processor did", "stopped at a fault", "nothing: the game"]),
    # a log and a window's line that name a folder with letters outside
    # ASCII, on a console with another code page
    ("data-page", "data", "data page on", {}, 0,
     ["What is wrong with the folder of the game's files:", "open: a stand-in's window in " + PLAY_LETTERS + "\n",
      'port link: game data: there is no maps folder in "%s", a stand-in\'s\n' % PLAY_LETTERS,
      "port link: game data: a stand-in's folder is missing", "graphics: Vulkan backend on (a stand-in)",
      "The game ended by itself."], ["\ufffd", "nothing: the game"]),
    # a line on the folders the game writes in: the program shows it itself
    # (port/runtime/drives.c), the start file waits before the game
    ("drives", "data", "drives on", {}, 0, ["Read the line above first.", "The game starts", "The game ended by itself."],
     ["stopped at a fault", "nothing: the game"]),
    ("second", "data", "second on", {}, 2, ["The game did not start: another copy of it runs with the same folder."],
     ["Read the line above first.", "ended with status", "The game ended by itself."]),
    # a PC without the decoder of the game's music (port/sound/music.c)
    ("music", "data", "music on", {}, 0, ["What drew the game:", "an N in its name", "The game ended by itself."],
     ["stopped at a fault", "nothing: the game"]),
    ("music-piece", "data", "piece on", {}, 0, ["What drew the game:", "an N in its name", "The game ended by itself."],
     ["stopped at a fault", "nothing: the game"]),
    ("no-data", None, "own on", {}, 2, ["Drag the folder that holds the game's own maps folder"],
     ["The game starts", "ended by itself"]),
    ("no-image", "unpacked", "own on", {}, 2, ["is not beside this file.", "unpack the whole ZIP file into a folder"],
     ["The game starts", "ended by itself", "Drag the folder"]),
    ("a-file", "file", "own on", {}, 2, ["is no folder: give the folder", "A disc image has to be unpacked"],
     ["The game starts", "ended by itself", "There is no maps folder"]),
    ("no-maps", "empty", "own on", {}, 2, ["There is no maps folder in"], ["The game starts", "ended by itself"]),
]
# what the start file says of the data's folder, and only when the game's
# log has a line on it (the data-lines case)
PLAY_DATA_WORDS = "What is wrong with the folder of the game's files"
# and of its music, only when the log says that it was silent
# (the music case)
PLAY_MUSIC_WORDS = "The game's music was silent: this Windows has no decoder for it."
# a cause the start file knows, and its request for the report, which comes
# after it (the fault case)
PLAY_CAUSE_WORDS = "The physics library's start-up values were not found"
PLAY_HELP_WORDS = "To ask for help, double-click make-report.cmd in this folder and send report.txt,"
# what the command interpreter says of a line it cannot read, Wine's and
# Windows's: a bracket in what an "if" echoes, for one
PLAY_COMPLAINTS = ["Syntax error", "unexpected at this time", "is not recognized as an internal"]
# the words of the game's log the start file looks for: (demo.py's name for
# them, the file that writes them, a file that came with them: a tree without
# it does not write them yet)
PLAY_LOG_WORDS = [("DRIVES_LINE", "port/runtime/drives.c", "port/runtime/drives.c"),
                  ("CANNOT_RUN", "port/runtime/memory.c", "port/runtime/places_windows.c"),
                  ("CRASH_LINE", "port/runtime/windows/start.c", "port/runtime/finish_test.cpp"),
                  ("MUSIC_LINE", "port/sound/music.c", "port/sound/music.c")]


def on_terminal(command, env, folder=ROOT, seconds=120):
    """what a command shows on a terminal 240 columns wide, which Wine gives
    the program as its console; without the terminal's own codes (Wine
    writes the letters of the locale, so that must be a UTF-8 one)"""
    ours, theirs = pty.openpty()
    fcntl.ioctl(theirs, termios.TIOCSWINSZ, struct.pack("HHHH", 60, 240, 0, 0))
    p = subprocess.Popen(command, cwd=folder, env=env, stdin=theirs, stdout=theirs, stderr=theirs, start_new_session=True)
    os.close(theirs)
    shown, end = b"", time.monotonic() + seconds
    while time.monotonic() < end:
        if select.select([ours], [], [], 0.5)[0]:
            try:
                more = os.read(ours, 65536)
            except OSError:
                break  # the terminal's last user has gone
            if not more:
                break
            shown += more
        elif p.poll() is not None:
            break
    os.close(ours)
    try:
        p.wait(10)
    except subprocess.TimeoutExpired:
        pass  # nothing here stops a Wine process; its checks fail
    return re.sub(r"\x1b\[[?0-9;]*[A-Za-z]|\r", "", shown.decode("utf-8", "replace"))


# folders with odd names dropped on the start
# file. The Explorer gives a name with a space in quotation marks and any
# other name bare, and the command interpreter reads the signs in it itself:
# (case, the data folder's name, the name of the game's own folder). A name
# that has "&mark" in it would start mark.cmd, which leaves a file
PLAY_FOLDER = "play (1) x86"
PLAY_NAMES = [
    ("plain", "plain", PLAY_FOLDER), ("and", "copy&mark", PLAY_FOLDER), ("and-space", "copy & mark (1)", PLAY_FOLDER),
    ("percent", "100%OS%", PLAY_FOLDER), ("percent-space", "50% %OS% off", PLAY_FOLDER), ("carets", "a^^b^&mark", PLAY_FOLDER),
    ("exclaims", "a !OS! ^b", PLAY_FOLDER), ("round", "a)b(c!", PLAY_FOLDER), ("comma", "a,b;c=d", PLAY_FOLDER),
    ("others", "it's~#@{}[]+$`", PLAY_FOLDER), ("front-space", " front", PLAY_FOLDER),
    ("letters", PLAY_LETTERS.replace(" ", "&"), PLAY_FOLDER), ("long", "L" * 120 + "/" + "M" * 120, PLAY_FOLDER),
    ("own", "data", "play&mark^1!"), ("own-space", "data", "play & mark ^1! (50) " + PLAY_LETTERS),
]


def play_run(wine, command, folder, env):
    """one start of the start file, from its own folder (Wine's messages
    go nowhere)"""
    subprocess.run([wine, "cmd", "/c", command], cwd=folder, env=env, stdin=subprocess.DEVNULL,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def play_text(file):
    return file.read_text(encoding="utf-8", errors="replace").replace("\r", "") if file.exists() else ""


def play_settings(text):
    return dict(line[len("PLAY "):].split("=", 1) for line in text.splitlines() if line.startswith("PLAY "))


def play_case(wine, exe, out, windows_path, base, start, demo, case):
    """one of PLAY_CASES, in folders of its own: (its checks, its log)"""
    name, given, how, settings, want, has, has_not = case
    on_console = name == "data-page"
    top = out / ("play-" + name)
    folder = top / "play (apart) x86"
    data, empty, disc = top / "play data (1)", top / "play empty", top / "play disc (1).iso"
    folder.mkdir(parents=True)
    (folder / demo.WINDOWS_START).write_bytes(start.encode("ascii"))
    if given != "unpacked":
        shutil.copyfile(str(exe), str(folder / demo.WINDOWS_PROGRAM))
    if given == "beside":
        (folder / "maps").mkdir()
    (data / "maps").mkdir(parents=True)
    empty.mkdir()
    disc.write_bytes(b"a stand-in")
    # the case on another code page runs on a console, since what a player
    # reads there depends on the console's page (a file would hold the same
    # bytes with any)
    argument = {"data": data, "empty": empty, "file": disc}.get(given)
    lines = ["@echo off", 'set "PORT_WINDOW_TEST_PLAY=%s"' % how]
    lines += ['set "%s=%s"' % pair for pair in settings.items()]
    if on_console:
        lines += ["chcp %s > nul" % PLAY_PAGE, "chcp > page-before.txt"]
    lines += ['call "%s"%s < nul%s' % (windows_path(folder / demo.WINDOWS_START),
                                       ' "%s"' % windows_path(argument) if argument else "",
                                       "" if on_console else " > screen.txt 2>&1"),
              "echo status %errorlevel% > status.txt"]
    if on_console:
        lines += ["chcp > page-after.txt"]
    (top / "start.cmd").write_text("\r\n".join(lines) + "\r\n")
    if on_console:
        (top / "screen.txt").write_text(on_terminal([wine, "cmd", "/c", windows_path(top / "start.cmd")],
                                                    dict(base, TERM="xterm", LC_ALL="C.UTF-8"), top), encoding="utf-8")
    else:
        play_run(wine, "start.cmd", top, base)
    has_not = has_not + PLAY_COMPLAINTS
    if name not in ("data-lines", "data-page"):
        has_not = has_not + [PLAY_DATA_WORDS]
    if name.startswith("music"):
        has = has + [PLAY_MUSIC_WORDS]
    else:
        has_not = has_not + [PLAY_MUSIC_WORDS]
    screen, output, end = play_text(top / "screen.txt"), play_text(folder / "output.txt"), play_text(top / "status.txt")
    m = re.search(r"status (-?\d+)", end)
    status = int(m.group(1)) & 0xffffffff if m else None
    ran = {} if want == 2 and name != "second" else {
        "HALO2_PORT_DRIVE_D": windows_path(data if given == "data" else folder),
        "HALO2_PORT_ROOT": windows_path(folder / "drives"), "HALO2_PORT_GRAPHICS": "vulkan",
        "HALO2_PORT_WINDOW": "1", "HALO2_PORT_WINDOW_SCALE": settings.get("HALO2_PORT_WINDOW_SCALE", "auto"),
        "HALO2_PORT_WINDOW_TITLE_RATE": "0"}
    got = play_settings(output)
    # (what a second start said is among the first one's output)
    said = screen + output
    lacking = [words for words in has if words not in said] + \
        ["not: " + words for words in has_not if words in said] + \
        ["%s=%s" % (key, got.get(key)) for key in sorted(set(ran) | set(got)) if ran.get(key) != got.get(key)]
    # a cause the start file knows stands before its request for the log: a
    # player who puts it right has nothing to send
    if name == "fault" and not -1 < screen.find(PLAY_CAUSE_WORDS) < screen.find(PLAY_HELP_WORDS):
        lacking.append("the cause before the request for the log")
    checks = [("PASS" if status == want and not lacking else "FAIL", "windows",
               "play %s: the start file of a Windows PC's folder, by Wine's command interpreter: %s, status "
               "%s%s" % (name, "the game given its settings (the data's folder, the drives beside it, a "
                         "setting made before kept) and the player told how it ended" if ran else
                         "the game not started and the player told what to give",
                         "0x%X" % status if status is not None else "none",
                         " (wrong: %s)" % "; ".join(lacking) if lacking else ""))]
    if on_console:
        pages = [(re.findall(r"\d+", play_text(top / ("page-%s.txt" % when))) or ["none"])[0] for when in ("before", "after")]
        checks.append(("PASS" if pages == [PLAY_PAGE] * 2 else "FAIL", "windows",
                       "play data-page: the console's code page is %s before the start file and the same after it "
                       "(%s, %s)" % (PLAY_PAGE, pages[0], pages[1])))
    return checks, "$ (under Wine) play.cmd, %s\n%s%s%s" % (name, screen, output, end)


def play_drop(wine, exe, out, windows_path, base, start, demo, case):
    """one of PLAY_NAMES: the folder dropped on the start file, with the
    command line the Explorer makes. Windows's interpreter keeps that line
    in CMDCMDLINE; Wine's does not, so the test gives it in the environment"""
    name, data_name, own_name = case
    top = out / ("play-drop-" + name)
    folder, data = top / own_name, top / data_name
    folder.mkdir(parents=True)
    (data / "maps").mkdir(parents=True)
    shutil.copyfile(str(exe), str(folder / demo.WINDOWS_PROGRAM))
    (folder / demo.WINDOWS_START).write_bytes(start.encode("ascii"))
    (top / "mark.cmd").write_text("@echo started> mark.txt\r\n")
    (top / "start.cmd").write_text("@setlocal enabledelayedexpansion\r\n@cmd /c !PLAY_LINE! < nul > screen.txt 2>&1\r\n"
                                   "@echo status !errorlevel! > status.txt\r\n")
    given = windows_path(data)
    line = '""%s" %s"' % (windows_path(folder / demo.WINDOWS_START), '"%s"' % given if " " in given else given)
    play_run(wine, "start.cmd", top, dict(base, LC_ALL="C.UTF-8", PORT_WINDOW_TEST_PLAY="own on", PLAY_LINE=line,
                                          CMDCMDLINE="C:\\windows\\system32\\cmd.exe /c " + line))
    screen, output, end = play_text(top / "screen.txt"), play_text(folder / "output.txt"), play_text(top / "status.txt")
    got = play_settings(output)
    wrong = ["%s=%s" % (key, got.get(key)) for key, value in (
        ("HALO2_PORT_DRIVE_D", given), ("HALO2_PORT_ROOT", windows_path(folder / "drives"))) if got.get(key) != value]
    if (top / "mark.txt").exists() or "recognize" in screen:
        wrong.append("what stands behind a sign in the name was started as a command")
    if not re.search(r"status 0\b", end):
        wrong.append(end.strip() or "no status")
    return [("PASS" if not wrong else "FAIL", "windows", "play drop %s: a folder dropped on the start file, its name %s, "
             "%d letters with its path, the game's own folder %s: the game gets both names whole and no part of one is "
             "started as a command%s" % (name, ascii(data_name if len(data_name) < 40 else data_name[:8] + "..."),
                                         len(given), ascii(own_name), " (wrong: %s)" % "; ".join(wrong) if wrong else ""))], \
        "$ (under Wine) a folder dropped on play.cmd, %s\n%s%s%s" % (name, screen, output, end)


def play_checks(wine, exe, out, windows_path, env, log, notes):
    """the start file demo.py --windows-folder writes, run by Wine's command
    interpreter from a folder whose name has a space and parentheses, with
    the Windows test program in the game's place (its play_stand_in): what
    it sets for the game, and what it tells the player; and folders with odd
    names dropped on it. Each case has folders of its own, so they run side
    by side"""
    demo = demo_module()
    cases, names = PLAY_CASES, PLAY_NAMES
    start, _ = demo.windows_texts({"HALO2_PORT_GRAPHICS": "vulkan", "HALO2_PORT_WINDOW_SCALE": "auto",
                                   "HALO2_PORT_WINDOW_TITLE_RATE": "0"})
    if not hasattr(demo, "DATA_LINE"):
        cases = [case for case in cases if case[0] not in ("data-lines", "data-page")]
        notes.append("play data-lines, data-page: this tree's start file says nothing of the data's folder: "
                     "not checked")
    if not hasattr(demo, "DRIVES_LINE"):
        cases = [case for case in cases if case[0] not in ("drives", "second")]
        notes.append("play drives, second: this tree's start file has no words on the folders the game writes in: "
                     "not checked")
    if "goto noimage" not in start:
        cases = [case[:5] + ([words for words in case[5] if "press Escape" not in words],) + case[6:] for case in cases
                 if case[0] not in ("no-image", "a-file")]
        notes.append("play no-image, a-file and the title's keys: this tree's start file has no words on them: "
                     "not checked")
    if "CMDCMDLINE" not in start:
        names = []
        notes.append("play drop: this tree's start file does not read a dropped folder's whole name: "
                     "not checked")
    base = dict((name, value) for name, value in env.items() if not name.startswith("HALO2_PORT_"))
    checks = []
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        runs = [pool.submit(play_case, wine, exe, out, windows_path, base, start, demo, case) for case in cases]
        runs += [pool.submit(play_drop, wine, exe, out, windows_path, base, start, demo, case) for case in names]
        for one in runs:
            result, text = one.result()
            checks += result
            log.append(text)
    return checks


def wine_checks(probe, win_objs, log, linux_done):
    """--wine: the Windows backend on the system's own calls, under Wine
    with no display: (checks, notes, why skipped or None)"""
    wine, why_not = probe.wine_ready()
    tools = probe.windows_tools()
    dll_dir = probe.windows_dll_dir(argparse.Namespace(windows_dlls=None))
    if not wine:
        return [], [], why_not
    if not tools or not dll_dir:
        return [], [], "needs lld-link, llvm-readobj, llvm-dlltool, llvm-nm and Wine's folder of 32-bit DLLs"
    out = OUT / "wine"
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    checks = []
    headers = getattr(probe, "WINDOWS_HOST_HEADERS", "port/runtime/windows")
    host_cc = literal(ROOT / "port" / "runtime" / "test.py", "WINDOWS_CC")
    objects = list(win_objs)
    jobs = [([c for c in probe.WINDOWS_PORT_CC if c != "-w"] + ["-I" + headers, "-Wall", "-Wextra",
                                                                "-Wno-unused-parameter", "-Werror"],
             "port/window/" + WINDOWS_TEST),
            (host_cc, "port/runtime/host_windows.c"),
            (probe.WINDOWS_START_CC, probe.WINDOWS_START),
            (probe.WINDOWS_START_CC, probe.WINDOWS_START_LIBRARY[WINE_C_LIBRARY])]
    for cc, src in jobs:
        obj = out / (pathlib.Path(src).stem + ".obj")
        p = run(cc + ["-c", src, "-o", str(obj)], log)
        if p.returncode != 0:
            return [("FAIL", "windows", "%s did not compile for Windows: %s" % (src, p.stderr.strip()[-800:]))], [], None
        objects.append(str(obj))
    # import libraries from the DLLs' export lists; a name the objects call
    # with its argument bytes (_Name@N) carries them in the library too
    defined = {s for obj in objects for s in symbols(obj, False)}
    wanted = {s for obj in objects for s in symbols(obj, True)} - defined
    libraries = []
    for name in (WINE_C_LIBRARY,) + WINE_SYSTEM_LIBRARIES:
        exports = coff_exports(tools, os.path.join(dll_dir, name + ".dll"))
        sized = {}
        for s in wanted:
            m = re.match(r"^(?:__imp_)?_(\w+)@(\d+)$", s)
            if m and m.group(1) in exports:
                sized[m.group(1)] = m.group(2)
        definition = out / (name + ".def")
        definition.write_text("LIBRARY %s.dll\nEXPORTS\n%s\n" % (
            name, "\n".join("%s@%s" % (e, sized[e]) if e in sized else e for e in exports)))
        library = out / (name + ".lib")
        p = run([tools["dlltool"], "-m", "i386", "-k", "-d", str(definition), "-l", str(library), "-D", name + ".dll"],
                log)
        if p.returncode != 0:
            return [("FAIL", "windows", "no import library for %s.dll" % name)], [], None
        libraries.append(str(library))
    exe = out / "window_test_windows.exe"
    p = run([tools["lld"], "/NOLOGO", "/MACHINE:X86", "/SUBSYSTEM:CONSOLE", "/ENTRY:" + probe.WINDOWS_ENTRY,
             "/NODEFAULTLIB", "/SAFESEH:NO", "/LARGEADDRESSAWARE", "/OUT:" + str(exe)] + objects + libraries, log)
    if p.returncode != 0 or not exe.exists():
        return [("FAIL", "windows", "the Windows test did not link: %s" % (p.stdout + p.stderr).strip()[-1500:])], [], None
    checks.append(("PASS", "windows", "the Windows test links with the window's objects, the runtime's host layer and "
                   "the port's Windows start-up (%s)" % WINE_C_LIBRARY))
    # the programs without a window: the watch on the program's addresses
    # with the system's own calls for them, and the map of keys
    alone = {}
    for test, tested in ((TEST_ROOM, "window_room"), (TEST_MAP, "window_map")):
        obj = out / (pathlib.Path(test).stem + ".obj")
        alone[test] = obj.with_suffix(".exe")
        p = run([c for c in probe.WINDOWS_PORT_CC if c != "-w"] + [
            "-I" + headers, "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror", "-c", "port/window/" + test, "-o",
            str(obj)], log)
        if p.returncode == 0:
            p = run([tools["lld"], "/NOLOGO", "/MACHINE:X86", "/SUBSYSTEM:CONSOLE", "/ENTRY:" + probe.WINDOWS_ENTRY,
                     "/NODEFAULTLIB", "/SAFESEH:NO", "/LARGEADDRESSAWARE", "/OUT:" + str(alone[test]), str(obj)] +
                    [o for o in objects if pathlib.Path(o).stem == tested] + objects[-3:] + libraries, log)
        if p.returncode != 0 or not alone[test].exists():
            checks.append(("FAIL", "windows", "%s did not build for Windows: %s" % (test, (p.stdout + p.stderr).strip()[-800:])))
    room_exe, map_exe = alone[TEST_ROOM], alone[TEST_MAP]

    def windows_path(path):
        return "Z:" + str(path).replace("/", "\\")

    env = dict(os.environ)
    for name in list(env):
        if name in CLEARED or name.startswith("HALO2_PORT_WINDOW"):
            env.pop(name)
    env.update(WINEDEBUG="-all", LC_ALL="C", HALO2_PORT_WINDOW="1", HALO2_PORT_WINDOW_SCALE="2",
               HALO2_PORT_GAMEPADS="0")
    assert "DISPLAY" not in env and "WAYLAND_DISPLAY" not in env
    notes = []
    if room_exe.exists() and asked_for("windows-room"):
        batch = out / "room.bat"
        batch.write_text("@echo off\r\n" + "".join(
            'set "HALO2_PORT_WINDOW_ROOM=%s"\r\nset "HALO2_PORT_WINDOW_CLOSE=%s"\r\n"%s" %s > "%s" 2> "%s"\r\n' % (
                setting, "now" if case == "close-now" else "", windows_path(room_exe), case, windows_path(out / ("room-%s.out" % case)),
                windows_path(out / ("room-%s.err" % case))) for case, setting in ROOM_CASES))
        run([wine, "cmd", "/c", windows_path(batch)], log, env=env)
        for case, _ in ROOM_CASES:
            said = out / ("room-%s.out" % case)
            text = said.read_text(errors="replace") if said.exists() else ""
            log.append("windows room %s:\n%s" % (case, text))
            for state, what in re.findall(r"^(PASS|FAIL) room (.*?)\r?$", text, re.M):
                checks.append((state, "windows", "room %s: %s" % (case, what)))
            checks.append(("PASS" if re.search(r"^done 0\r?$", text, re.M) else "FAIL", "windows",
                           "room %s: the program ends by itself, every check passed" % case))
    if map_exe.exists() and asked_for("windows-map"):
        p = run([wine, windows_path(map_exe), windows_path(out / "map.txt")], log, env=env)
        checks += [(state, "windows", "map: " + what) for state, what in re.findall(r"^(PASS|FAIL) map (.*?)\r?$", p.stdout, re.M)]
        checks.append(("PASS" if re.search(r"^done 0\r?$", p.stdout, re.M) else "FAIL", "windows",
                       "map: the program ends by itself, every check passed"))
    desktop = "port-window-test-%d" % os.getpid()

    def start(mode, where):
        """starts one mode of the Windows test under Wine; the program ends
        itself (its watchdog at the latest), it is waited for, never stopped"""
        given, own = mode, mode.endswith(OWN)
        mode = mode[:-len(OWN)] if own else mode
        result, errors, status_file = out / (given + ".out"), out / (given + ".err"), out / (given + ".status")
        batch = out / (given + ".bat")
        # filter-linear and filter-sharp: the program's filter mode with
        # that word; vsync: its frames mode with the wait asked for
        program_mode = "filter" if mode.startswith("filter-") else \
            "frames" if mode == "vsync" else mode
        more = ""
        if mode.startswith("walk"):
            # the walk key at the default half, and at a quarter
            # by the setting; the value a held key must then give
            program_mode = "walk"
            more = " %d" % walk_value(0.25 if mode == "walk-quarter" else 0.5)
        elif mode.startswith("text-window-"):
            program_mode, more = "text-window", " " + mode[len("text-window-"):]
        elif mode in HELD_MODES:
            program_mode = "close" if mode.startswith("close") else "held"
            more = " pc" if mode == "held-pc" else " held" if program_mode == "close" else ""
        batch.write_text('@echo off\r\n"%s" %s "%s"%s 2> "%s"\r\necho status %%errorlevel%% > "%s"\r\n' % (
            windows_path(exe), program_mode, windows_path(result), more, windows_path(errors),
            windows_path(status_file)))
        cmd = [wine] + where + ["cmd", "/c", windows_path(batch)]
        mode_env = env
        if mode.startswith("filter-"):
            mode_env = dict(env, HALO2_PORT_WINDOW_FILTER=mode[len("filter-"):])
        elif mode == "wide":
            mode_env = dict(env, HALO2_PORT_WIDESCREEN="1", HALO2_PORT_WINDOW_SCALE="3")
        elif mode in ("scale-auto", "display-fail", "display-none"):
            mode_env = dict(env, HALO2_PORT_WINDOW_SCALE="auto")
        elif mode in ("title", "answer"):
            mode_env = dict(env, HALO2_PORT_WINDOW_TITLE_RATE="1")
        elif mode == "events":
            # the title's rate on, a line of counts every 40 frames
            mode_env = dict(env, HALO2_PORT_WINDOW_TITLE_RATE="1", HALO2_PORT_WINDOW_COUNTS="40")
        elif mode == "frames":
            # its 103 frames with a line of counts every 50 (the frame rate
            # by the Windows clock)
            mode_env = dict(env, HALO2_PORT_WINDOW_COUNTS="50")
        elif mode == "vsync":
            mode_env = dict(env, HALO2_PORT_WINDOW_COUNTS="50", HALO2_PORT_WINDOW_VSYNC="1")
        elif mode == "script":
            script = out / "gamepad-script.txt"
            script.write_text(SCRIPT_LINES)
            mode_env = dict(env, HALO2_PORT_GAMEPAD_SCRIPT=windows_path(script))
        elif mode in ("pc", "pc-old", "pc-refused"):
            mode_env = dict(env, HALO2_PORT_WINDOW_MAP=PC_MAP)
        elif mode == "changes":
            mode_env = dict(env, HALO2_PORT_WINDOW_MAP=CHANGES)
        elif mode == "walk-quarter":
            mode_env = dict(env, HALO2_PORT_WINDOW_WALK="0.25")
        elif mode == "keys":
            # the key script the Linux test runs, by its Windows path
            script = out / "keys-key-script.txt"
            script.write_text(keys_scripts()[1])
            mode_env = dict(env, HALO2_PORT_WINDOW_KEY_SCRIPT=windows_path(script))
        if mode in ("frames", "no-display"):
            # the window's state at the first frame, in a file
            # named by its Windows path
            state = out / (mode + ".state")
            if state.exists():
                state.unlink()
            mode_env = dict(mode_env, **{STATE_SETTING: windows_path(state)})
        if mode in HELD_MODES:
            mode_env = dict(env, HALO2_PORT_WINDOW_COUNTS="50")
            if HELD_MODES[mode]:
                mode_env["HALO2_PORT_WINDOW_THREAD"] = HELD_MODES[mode]
        else:
            mode_env = dict(mode_env, HALO2_PORT_WINDOW_THREAD="wait" if own else "0")
        with open(out / (given + ".wine.out"), "wb") as o, open(out / (given + ".wine.err"), "wb") as e:
            process = subprocess.Popen(cmd, cwd=ROOT, env=mode_env, stdin=subprocess.DEVNULL, stdout=o, stderr=e)
        return given, cmd, process, result, errors, status_file

    def finish(started):
        """one mode's checks, under the name it was started with"""
        given, checks_before, notes_before = started[0], len(checks), len(notes)
        if not given.endswith(OWN):
            return finish_mode(started)
        mode = given[:-len(OWN)]
        text = finish_mode((mode,) + started[1:])
        checks[checks_before:] = [(state, part, what.replace(mode + ": ", given + ": ", 1))
                                  for state, part, what in checks[checks_before:]]
        notes[notes_before:] = [what.replace(", %s: " % mode, ", %s: " % given, 1) for what in notes[notes_before:]]
        return text

    def finish_mode(started):
        mode, cmd, process, result, errors, status_file = started
        closes = mode in ("close", "close-held", "close-held-old")
        waited = 0.0
        while not status_file.exists() and waited < 150:
            time.sleep(0.5)
            waited += 0.5
        time.sleep(0.2)
        try:
            process.wait(timeout=60)
        except subprocess.TimeoutExpired:
            notes.append("windows under Wine, %s: Wine's command had not returned 60 s after the program's status "
                         "(left running)" % mode)
        text = result.read_text(errors="replace").replace("\r", "") if result.exists() else ""
        error_text = errors.read_text(errors="replace").replace("\r", "") if errors.exists() else ""
        m = re.search(r"status (-?\d+)", status_file.read_text(errors="replace")) if status_file.exists() else None
        status = int(m.group(1)) & 0xffffffff if m else None
        log.append("$ %s\n%s%s(status %s)" % (" ".join(cmd), text, error_text, status))
        for line in text.splitlines():
            m = re.match(r"^(PASS|FAIL|NOTE) (\S+) (.*)$", line)
            if m and m.group(1) == "NOTE":
                notes.append("windows under Wine, %s: %s" % (mode, m.group(3)))
            elif m and not (closes and "the program ended at the close" in line) and \
                    not (mode == "session-end" and "the program ended before the answer" in line):
                checks.append((m.group(1), "windows", "%s: %s" % (mode, m.group(3))))
        if mode == "session-end":
            # the program's own end, as at the close; its exit-time check
            # must be there
            ended = status == WINDOWS_CLOSE_STATUS and "the program ended before the answer" not in text and \
                "PASS session at the end of the session" in text
            checks.append(("PASS" if ended else "FAIL", "windows",
                           "session-end: the program ends within the message, its exit-time functions run, with the "
                           "close's status (status %s)" % ("0x%X" % status if status is not None else "none")))
        elif closes:
            closed = status == WINDOWS_CLOSE_STATUS and "the program ended at the close" not in text
            checks.append(("PASS" if closed else "FAIL", "windows",
                           "%s: the program ends with the status the system's Ctrl+C gives, 0x%X (status %s)"
                           % (mode, WINDOWS_CLOSE_STATUS, "0x%X" % status if status is not None else "none")))
            said = sum("the window was closed" in line for line in error_text.splitlines())
            checks.append(("PASS" if said == 1 else "FAIL", "windows",
                           "%s: one line says the window was closed" % mode))
            # the test's exit-time checks (the window hidden, the mouse let
            # go, nothing held): made at the exit the close started, so they
            # must all be there
            at_exit = sum(bool(re.match(r"^(PASS|FAIL) close at the exit after the close: ", line))
                          for line in text.splitlines())
            checks.append(("PASS" if at_exit == 3 else "FAIL", "windows",
                           "%s: the test's three checks at the exit the close started were made (%d)" % (mode, at_exit)))
        else:
            checks.append(("PASS" if status == 0 and "\ndone 0" in "\n" + text else "FAIL", "windows",
                           "%s: the program ends by itself, every check passed (status %s)" % (mode, status)))
        if mode == "frames":
            rates = [(int(m.group(1)), float(m.group(2)), int(m.group(3)))
                     for m in map(RATE_RE.match, error_text.splitlines()) if m]
            checks.append(("PASS" if [(total, last) for total, _, last in rates] == [(50, 50), (100, 50)] and
                           all(0 < rate < 1e5 for _, rate, _ in rates) else "FAIL", "windows",
                           "frames: with HALO2_PORT_WINDOW_COUNTS=50 the lines of counts give the frames a second "
                           "over each 50 frames by the Windows clock (%s)" % (
                               ", ".join("%.2f" % rate for _, rate, _ in rates) or "no line")))
            # frames 50 and 100 are the test's 160 x 120 frame of seed 31
            # (window_test_windows.c, make_frame): its numbers worked out here
            lit, total = frame_summary(160, 120, lambda x, y: ((x + 31) & 255, (y * 3 + 31) & 255, (x * 5 + y * 7) & 255))
            frames = frame_lines(error_text.splitlines())
            checks.append(("PASS" if [line[0] for line in frames] == [50, 100] and
                           all(line[2:] == (160, 120, lit, 160 * 120, total) for line in frames) and
                           0 <= frames[0][1] <= frames[1][1] else "FAIL", "windows",
                           "frames: each line of counts tells its frame: the number, the seconds since the window "
                           "opened, 160 x 120, and this script's own count of pixels not black and checksum for "
                           "the test's frame (%s)" % (", ".join(
                               "frame %d at %.2f s: %d not black, %08x" % (line[0], line[1], line[4], line[6])
                               for line in frames) or "no line")))
        if mode in HELD_MODES and not closes:
            # the line of the window's thread and the system's loops under
            # each line of counts; a word that is neither 0 nor 1 said so
            told = [m for m in map(THREAD_RE.match, error_text.splitlines()) if m]
            counts = sum(" frames shown (" in line for line in error_text.splitlines())
            who = "no thread of the window's own" if mode == "held-old" else "the window's own thread"
            loops = 4 if mode == "held-old" else 5
            checks.append(("PASS" if told and (mode == "held-old" or len(told) == counts) and
                           all(m.group(1) == who for m in told) and
                           int(told[-1].group(4)) in (loops - 1, loops) and
                           (sum(int(m.group(2)) for m in told) > 0) == (mode != "held-old") else "FAIL", "windows",
                           "%s: with HALO2_PORT_WINDOW_COUNTS=50 a line under the counts names %s, its messages and the "
                           "times the window was held (%d lines; the last: %s)" % (
                               mode, who, len(told), told[-1].group(0)[len("port window: "):] if told else "none")))
            said = sum("HALO2_PORT_WINDOW_THREAD is not 0 or 1; the window has a thread of its own" in line
                       for line in error_text.splitlines())
            checks.append(("PASS" if said == (mode == "held-pc") else "FAIL", "windows",
                           "%s: %s" % (mode, "HALO2_PORT_WINDOW_THREAD=yes is told in one line" if mode == "held-pc"
                                       else "no line about HALO2_PORT_WINDOW_THREAD")))
        if mode == "no-display":
            lines = [line for line in error_text.splitlines() if line.startswith("port window: ")]
            checks.append(("PASS" if len(lines) == 1 and "no display" in lines[0] else "FAIL", "windows",
                           "no-display: one line on the standard error says so (%d)" % len(lines)))
        if mode in ("frames", "no-display"):
            lines = [line for line in error_text.splitlines() if line.startswith("port window: ")]
            ok, said = state_said(out / (mode + ".state"), lines, "open" if mode == "frames" else "none")
            checks.append(("PASS" if ok else "FAIL", "windows",
                           "%s: the state file (%s, by its Windows path) holds one line, %s (%s)" % (
                               mode, STATE_SETTING, "\"open: \" and the opening line's words" if mode == "frames" else
                               "\"none: \" and the window's own words for why", said.strip()[:90])))
        if mode == "display-none":
            said = sum("full screen cannot be had here" in line for line in error_text.splitlines())
            checks.append(("PASS" if said == 1 and "as the display's free room is not known" in error_text else "FAIL",
                           "windows", "display-none: the opening line says the free room is not known, and one "
                                      "line says full screen cannot be had (%d)" % said))
        if mode == "cut":
            said = sum("the system cut the window's size while the display read no size" in line
                       for line in error_text.splitlines())
            checks.append(("PASS" if said == 1 else "FAIL", "windows",
                           "cut: one line on the standard error says the window asked for its size again (%d)" % said))
        if mode.startswith("filter-"):
            word = mode[len("filter-"):]
            checks.append(("PASS" if sum(("system's own window calls, filter %s;" % word) in line
                                         for line in error_text.splitlines()) == 1 else "FAIL", "windows",
                           "%s: the opening line names the filter" % mode))
        if mode == "vsync":
            # the system's calls add no wait: one line says so, the opening
            # line names none, and the counts give no waiting time
            lines = [line for line in error_text.splitlines() if line.startswith("port window: ")]
            said = [line for line in lines if "the system's own window calls add no wait for the display's refresh"
                    in line]
            opening = [line for line in lines if "keyboard and mouse map" in line]
            counts = [line for line in lines if " frames shown (" in line]
            checks.append(("PASS" if len(said) == 1 and len(opening) == 1 and "refresh" not in opening[0] and
                           len(counts) == 2 and all(line.endswith("; of the showing, the hand-over that waits for "
                                                                  "the display's refresh 0.000 ms a frame")
                                                    for line in counts)
                           else "FAIL", "windows",
                           "vsync: with HALO2_PORT_WINDOW_VSYNC=1 one line says the system's own calls add no wait "
                           "for the display's refresh, the opening line names none, and the two lines of counts "
                           "give no time waiting (%d, %d)" % (len(said), len(counts))))
        if mode == "title":
            # the opening line names the rate in the title, and no line says
            # the system lacks the call that sets it
            lines = [line for line in error_text.splitlines() if line.startswith("port window: ")]
            opening = [line for line in lines if "keyboard and mouse map" in line]
            checks.append(("PASS" if len(opening) == 1 and
                           "the system's own window calls, the game's frame rate in its title; keyboard and mouse "
                           "map" in opening[0] and not any("call to set the window's title" in line for line in lines)
                           else "FAIL", "windows", "title: the opening line names the frame rate in the title, and "
                                                   "no line says the system lacks the call that sets it"))
        if mode == "events":
            # the line of the events by part beside each line of
            # counts, each counting the 40 frames' takings
            counts = [line for line in error_text.splitlines() if " frames shown (" in line]
            parts = [m for m in map(EVENTS_RE.match, error_text.splitlines()) if m]
            checks.append(("PASS" if len(counts) >= 2 and len(parts) == len(counts) and
                           all(int(m.group(1)) + int(m.group(2)) == 40 for m in parts) and
                           int(parts[0].group(2)) > 0 else "FAIL", "windows",
                           "events: with HALO2_PORT_WINDOW_COUNTS=40 a line of the events by part follows each line "
                           "of counts, each counting the 40 frames' takings and those left to the next read, and the "
                           "first, in the game's rhythm, has frames left to the read (%d lines; the first %s)" % (
                               len(parts), "%s and %s" % parts[0].group(1, 2) if parts else "none")))
        if mode == "keys":
            # the Windows program's reads of the key script
            # against the Linux program's (window_test.cpp's keys mode, there
            # equal read for read to the runtime's scripted gamepad)
            steps = len(KEYS_TWINS) + len(KEYS_ALONE)
            lines = [line for line in error_text.splitlines() if line.startswith("port window: key script: ")]
            checks.append(("PASS" if "port window: key script: %d steps read, %d lines left out" % (
                steps, len(KEYS_REFUSED)) in lines and
                           any("the last step is made (%d steps)" % steps in line for line in lines) else "FAIL",
                           "windows", "%s: the window's lines give the script's %d steps, the %d lines left out "
                           "and the last step made" % (mode, steps, len(KEYS_REFUSED))))
            theirs, after = key_states(text)
            linux_done.wait()  # that run is made beside these
            native = OUT / "keys-dummy.out"
            ours = key_states(native.read_text(errors="replace"))[0] if native.exists() else []
            if not ours:
                notes.append("windows under Wine, %s: no Linux run of the keys mode to compare with (no window "
                             "library on this host); the Windows program's %d reads not compared" % (mode, len(theirs)))
            else:
                differ = key_states_differ(ours, theirs)
                checks.append(("PASS" if differ is None and len(theirs) >= 150 else "FAIL", "windows",
                               "%s: the Windows program's reads of the key script, through the system's own calls, "
                               "give the states the Linux program's reads give, read for read, up to the last step "
                               "timed on the reads (%d reads; %s)" % (
                                   mode, len(theirs), differ or "none differs")))
            held = [state for state in after if state[1] != "0" * 16 or state[0] != "0000"]
            checks.append(("PASS" if held and all(state[1] == "00ff000000000000" and state[0] == "0000"
                                                  for state in held) else "FAIL", "windows",
                           "%s: the press timed and held in seconds after them: B, for some reads (%d)" % (
                               mode, len(held))))
        if mode == "changes":
            checks.append(changes_check(error_text.splitlines(), "windows"))
        if mode == "script":
            checks.append(("PASS" if "as a gamepad in port 1 (port 0 left to the gamepad script)" in error_text
                           else "FAIL", "windows", "script: the opening line says the window's port and the one "
                                                   "left to the script"))
        return text

    if asked_for("play"):
        checks += play_checks(wine, exe, out, windows_path, env, log, notes)

    modes = WINE_MODES
    def run_mode_once(mode):
        # the modes with a window: a desktop of Wine's own with no display
        # driver; no-display: Wine's ordinary desktop, which has no display here
        where = [] if mode == "no-display" else ["explorer", "/desktop=%s,800x600,null" % desktop]
        started = start(mode, where)
        if mode.startswith("fullscreen-display"):
            # during its hold, another program of Wine's on another desktop
            # of another size: the moment a program starts in the same
            # prefix is when the display can read as another's (README.md,
            # "Full screen and the display's size")
            result, status_file = started[3], started[5]
            waited = 0.0
            while waited < 150 and not status_file.exists() and not (
                    result.exists() and "hold begins" in result.read_text(errors="replace")):
                time.sleep(0.2)
                waited += 0.2
            other = None
            if result.exists() and "hold begins" in result.read_text(errors="replace"):
                time.sleep(1.5)
                other = start("display", ["explorer", "/desktop=%s-other,1600x900,null" % desktop])
            text = finish(started)
            if other:
                finish(other)
            else:
                checks.append(("FAIL", "windows", "fullscreen-display: the hold began, so the second program could "
                                                  "start during it"))
            return text
        return finish(started)

    # the programs of one Wine prefix share the display's size,
    # and while another of them starts (anybody's on this machine) it reads
    # as none for some 30 to 150 ms, and a window the system places in that
    # moment is cut to nothing (README.md, "Full screen and the display's
    # size"). The test program writes a MOMENT line each time that happens.
    # A mode with a check that failed and such a moment in its run is run
    # again, at most WINE_TRIES times in all, and a note says what failed;
    # one that failed with no such moment stands
    for mode in [mode for mode in modes if asked_for(mode)]:
        for tried in range(1, WINE_TRIES + 1):
            checks_before, notes_before = len(checks), len(notes)
            moments = len(MOMENT_RE.findall(run_mode_once(mode)))
            failed = [what for state, _, what in checks[checks_before:] if state != "PASS"]
            if not failed or not moments or tried == WINE_TRIES:
                break
            del checks[checks_before:], notes[notes_before:]
            notes.append("windows under Wine, %s: run again (run %d of at most %d): %d checks failed in a run in which "
                         "the display Wine's programs share read no size %d time%s; the first: %s" % (
                             mode, tried + 1, WINE_TRIES, len(failed), moments, "" if moments == 1 else "s", failed[0]))
    return checks, notes, None


def environment(mode, extra):
    root = OUT / "root" / mode
    if root.exists():
        shutil.rmtree(root)
    (root / "input").mkdir(parents=True)
    (root / "runtime").mkdir(mode=0o700)
    env = dict(os.environ)
    for name in list(env):
        if name in CLEARED or name.startswith("HALO2_PORT_WINDOW"):
            env.pop(name)
    env.update(HALO2_PORT_ROOT=str(root), HALO2_PORT_INPUT_DIR=str(root / "input"), XDG_RUNTIME_DIR=str(root / "runtime"),
               HALO2_PORT_GAMEPADS="0", LC_ALL="C")
    env.update(extra)
    driver = env.get("HALO2_PORT_WINDOW_DRIVER")
    if env.get("HALO2_PORT_WINDOW") == "1" and env.get("HALO2_PORT_WINDOW_LIBRARY") != ABSENT_LIBRARY:
        # the guard of this test: a window only on a driver that shows
        # nothing, or the X11 driver with no display to reach
        assert driver in SAFE_DRIVERS or (driver == "x11" and "DISPLAY" not in env), driver
        assert env.get("SDL_VIDEODRIVER") == driver
    for name in [n for n, v in env.items() if v is None]:
        env.pop(name)
    return env


def default_signals():
    """once, before the first test program starts: the interrupt and
    termination signals taken by this script, so that each program it starts
    has their default actions (a handler does not outlive the start of
    another program; a signal that is ignored stays so). A test.py started
    in the background of a script inherits the interrupt signal as ignored,
    and the modes that send it would then measure the shell, not the
    window."""
    signal.signal(signal.SIGINT, signal.default_int_handler)
    signal.signal(signal.SIGTERM, signal.SIG_DFL)


def title_runs(exe, driver, log):
    """the title mode's five runs (README.md, "The frame rate in the
    title"): HALO2_PORT_WINDOW_TITLE_RATE=1 on the dummy and the off-screen
    drivers, unset, 0, and a word that is neither, with the window's lines
    of each: (checks, notes). driver(name) gives a run's environment for a
    driver"""
    checks, notes = Checks(), []
    for label, name, value in (("title-dummy", "dummy", "1"), ("title-offscreen", "offscreen", "1"),
                               ("title-off", "dummy", None), ("title-0", "dummy", "0"), ("title-word", "dummy", "yes")):
        extra = dict(driver(name))
        if value is not None:
            extra["HALO2_PORT_WINDOW_TITLE_RATE"] = value
        c, out, err = run_mode(exe, label, ["title"], extra, log)
        checks += [(state, part, "%s: %s" % (label, what)) if part == "title" else (state, part, what)
                   for state, part, what in c]
        notes += ["%s: %s" % (label, line[len("NOTE title: "):]) for line in out.splitlines()
                  if line.startswith("NOTE title: ") and " titles with a rate" in line]
        lines = window_lines(err)
        said = [line for line in lines if "HALO2_PORT_WINDOW_TITLE_RATE is not" in line]
        checks.append(("PASS" if len(said) == (1 if value == "yes" else 0) else "FAIL", "title",
                       "%s: %s" % (label, "one line says the word is not 0 or 1 (and the title shows no rate)"
                                   if value == "yes" else "no line of the setting's")))
        lacking = [line for line in lines if "call to set the window's title" in line]
        checks.append(("PASS" if not lacking else "FAIL", "title",
                       "%s: no line says the library lacks the call that sets the title" % label))
        opening = [line for line in lines if "keyboard and mouse map" in line]
        named = len(opening) == 1 and ", the game's frame rate in its title; keyboard and mouse map" in opening[0]
        checks.append(("PASS" if len(opening) == 1 and named == (value == "1") else "FAIL", "title",
                       "%s: the opening line %s" % (label, "names the frame rate in the title" if value == "1" else
                                                    "names no frame rate in the title")))
    return checks, notes


def vsync_runs(exe, driver, offscreen_auto, accelerates, log):
    """the vsync mode's six runs and the checks of their lines: (checks,
    notes). driver(name) gives a run's environment for a driver"""
    checks, notes = Checks(), []
    # the wait for the display's refresh (README.md, "Waiting for
    # the display's refresh"): the library's software renderer
    # waits by its own clock at the display's rate (timed), the
    # off-screen driver's accelerated renderer takes the wait (its
    # buffer is never shown: not timed), the surface has none (one
    # line), off and an unknown word wait for nothing; the opening
    # line names the wait and the rate the window told, and the
    # counts line gives the waiting hand-overs' time while the wait
    # is asked for, and only then
    for label, name, setting, value, expect, refresh, timed, said in (
            ("vsync-software-dummy", "dummy", "software", "1", "software", "waits", "1", None),
            ("vsync-software-offscreen", "offscreen", "software", "1", "software", "waits", "1", None),
            ("vsync-accelerated", "offscreen", None, "1", offscreen_auto,
             "waits" if accelerates else "none", "0",
             None if accelerates else "the window's surface cannot wait for the display's refresh"),
            ("vsync-surface", "dummy", "surface", "1", "none", "none", "0",
             "the window's surface cannot wait for the display's refresh"),
            ("vsync-off", "dummy", "software", "0", "software", "none", "0", None),
            ("vsync-unknown", "dummy", "software", "yes", "software", "none", "0",
             "HALO2_PORT_WINDOW_VSYNC is not 0 or 1; no wait for the display's refresh")):
        extra = dict(driver(name), HALO2_PORT_WINDOW_SCALE="2", HALO2_PORT_WINDOW_RENDERER=setting,
                     HALO2_PORT_WINDOW_VSYNC=value, HALO2_PORT_WINDOW_COUNTS="10", WINDOW_TEST_RENDERER=expect,
                     WINDOW_TEST_REFRESH=refresh, WINDOW_TEST_REFRESH_TIMED=timed)
        c, out, err = run_mode(exe, label, ["vsync"], extra, log)
        checks += [(state, part, "%s: %s" % (label, what)) if part == "vsync" else (state, part, what)
                   for state, part, what in c]
        notes += ["%s: %s" % (label, line[12:]) for line in out.splitlines() if line.startswith("NOTE vsync: ")]
        lines = window_lines(err)
        opening = [line for line in lines if "keyboard and mouse map" in line]
        rate = re.search(r"waits (\d) at (\d+) Hz", out)
        hertz = int(rate.group(2)) if rate else -1
        words = ", waiting for the display's refresh%s;" % (" (%d Hz)" % hertz if hertz > 0 else "")
        checks.append(("PASS" if len(opening) == 1 and rate and (words in opening[0]) == (refresh == "waits") and
                       ("refresh" in opening[0]) == (refresh == "waits") else "FAIL", "vsync",
                       "%s: the opening line %s" % (label, "names the wait and the rate the window told (%s)" % (
                           "%d Hz" % hertz if hertz > 0 else "none") if refresh == "waits" else
                           "says nothing of a wait")))
        # the wait's own lines: the opening and the counts apart
        own = [line for line in lines if ("refresh" in line or "VSYNC" in line) and line not in opening and
               " frames shown (" not in line]
        checks.append(("PASS" if (len(own) == 1 and said in own[0] if said else not own) else "FAIL", "vsync",
                       "%s: %s" % (label, "one line says so (%s)" % said if said else "no line of the wait's")))
        counts = [line for line in lines if " frames shown (" in line]
        waiting = [re.search(r"showing ([\d.]+) ms a frame[ ,].*; of the showing, the hand-over that waits for the "
                             r"display's refresh ([\d.]+) ms a frame$", line) for line in counts]
        waiting = [(float(m.group(1)), float(m.group(2))) for m in waiting if m]
        checks.append(("PASS" if len(counts) == 3 and len(waiting) == (3 if value == "1" else 0) and
                       all(wait <= show for show, wait in waiting) else "FAIL",
                       "vsync", "%s: the counts lines (3) %s" % (
                           label, "end with the waiting hand-overs' time a frame since the line before, within the "
                                  "showing's (%s)" % ", ".join("%.3f of %.3f ms" % (wait, show)
                                                                for show, wait in waiting)
                           if value == "1" else "say nothing of a wait")))
    return checks, notes


def run_mode(exe, label, args, extra, log, expect_signal=None):
    # (the made-up programs run beside each other: made_up_runs left out its own)
    if not label.startswith("made-up-"):
        Checks.dropping = not asked_for(label)
        if Checks.dropping:
            return [], "", ""
    env = environment(label, extra)
    try:
        p = subprocess.run([str(exe)] + args, cwd=ROOT, env=env, capture_output=True, text=True, errors="replace",
                           timeout=300)
        out, err, status = p.stdout, p.stderr, p.returncode
    except subprocess.TimeoutExpired as e:
        out = e.stdout.decode(errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or "")
        err = e.stderr.decode(errors="replace") if isinstance(e.stderr, bytes) else (e.stderr or "")
        status = "timeout"
    (OUT / (label + ".out")).write_text(out)
    (OUT / (label + ".err")).write_text(err)
    log.append("$ %s %s (%s)\n%s%s" % (exe.name, " ".join(args), label, out, err))
    checks = []
    for line in out.splitlines():
        m = re.match(r"^(PASS|FAIL) (\S+) (.*)$", line)
        if m:
            checks.append((m.group(1), m.group(2), m.group(3)))
    if expect_signal is None:
        checks.append(("PASS" if status == 0 and "\ndone 0" in "\n" + out else "FAIL", "run",
                       "%s: the program ends by itself, every check passed (status %s)" % (label, status)))
    else:
        checks.append(("PASS" if status == -expect_signal else "FAIL", "close",
                       "%s: the program ends by the interrupt signal, as at Ctrl+C (status %s)" % (label, status)))
    return checks, out, err


def window_lines(err):
    return [line for line in err.splitlines() if line.startswith("port window: ")]


# the window's state at the first frame, in the file
# HALO2_PORT_WINDOW_STATE_FILE names (window.c, port_window_state_write;
# demo.py reads it while the run goes)
STATE_SETTING = "HALO2_PORT_WINDOW_STATE_FILE"
NO_WINDOW_RE = re.compile(r"^port window: no window \((.*)\); the run goes on without one$")


def state_file(label):
    """a mode's state file, none there before the run"""
    path = OUT / (label + ".state")
    if path.exists():
        path.unlink()
    return path


def state_said(path, lines, kind):
    """whether the state file holds exactly the state the window's own
    lines give (kind "none": "none: " and the words of the no-window line;
    "open": "open: " and the opening line's words), one line and nothing
    else: (ok, the file's text or "no file")"""
    if not path.exists():
        return False, "no file"
    text = path.read_text(errors="replace").replace("\r", "")
    if kind == "none":
        said = [m.group(1) for m in map(NO_WINDOW_RE.match, lines) if m]
        return len(said) == 1 and text == "none: %s\n" % said[0], text
    opening = [line for line in lines if "keyboard and mouse map" in line]
    return len(opening) == 1 and text == "open: %s\n" % opening[0][len("port window: "):], text


# the line of the events by part that follows each line of
# counts: the takings at the frames and the frames left to the next read,
# then the parts there and at the reads
EVENTS_RE = re.compile(r"^port window: the events by part since the last line: at the frames \((\d+) takings, (\d+) left to "
                       r"the next read\) the queue "
                       r"asked [\d.]+, found empty [\d.]+, messages handled [\d.]+, the window kept [\d.]+, the "
                       r"gamepad state [\d.]+, the title [\d.]+ ms a frame \(messages \d+ input, \d+ window, \d+ "
                       r"other\); at the reads \((\d+) takings\) ")


# the line of the unanswered stretches after it: the longest
# stretch between two takings of the events since the last line and in the
# run, the stretches of half a second or more since the last line and in
# the run, and the answers within frames so far
UNANSWERED_RE = re.compile(r"^port window: unanswered: the longest stretch between two takings of the events ([\d.]+) s "
                           r"since the last line \(([\d.]+) s in the run\); stretches of half a second or more (\d+) "
                           r"since the last line \((\d+) in the run\); (\d+) answers within frames so far "
                           r"\(([\d.]+) s in them\)$")


# the frame rate in the window's lines of counts ("N frames shown (R a
# second over the last K)") and the rate mode's own account of the same
# frames (window_test.cpp, mode_rate)
RATE_RE = re.compile(r"^port window: (\d+) frames shown \(([\d.]+) a second over the last (\d+)\)")
# the identical mode: (driver, scale, HALO2_PORT_WINDOW_RENDERER;
# None the default, which takes the off-screen driver's accelerated
# renderer where the host has one)
IDENTICAL_RUNS = (("dummy", "1", "surface"), ("dummy", "2", "surface"), ("dummy", "3", "surface"),
                  ("dummy", "4", "surface"),
                  ("offscreen", "1", "surface"), ("offscreen", "2", "surface"),
                  ("offscreen", "1", None), ("offscreen", "2", None), ("offscreen", "3", None),
                  ("dummy", "1", "software"), ("dummy", "2", "software"))
RATE_NOTE_RE = re.compile(r"^NOTE rate: frames (\d+) to (\d+) took (\d+) us by the test's clock \(a pause of (\d+) us")
RATE_SLACK = 0.25


# the frame's line in the counts ("frame N, T s after the window opened:
# W x H, L of P pixels not black, checksum C") and the summary mode's own
# account of each frame (window_test.cpp, mode_summary)
FRAME_RE = re.compile(r"^port window: frame (\d+), ([\d.]+) s after the window opened: (\d+) x (\d+), "
                      r"(\d+) of (\d+) pixels not black, checksum ([0-9a-f]{8})$")
SUMMARY_NOTE_RE = re.compile(r"^NOTE summary: frame (\d+) rule (\d+) size (\d+) x (\d+) pause (\d+) us")
SUMMARY_RULES = {
    # each rule's blue, green and red at a pixel (window_test.cpp, summary_frame)
    0: lambda x, y: (0, 0, 0),
    1: lambda x, y: (1 if (x, y) == (5, 7) else 0, 0, 0),
    2: lambda x, y: ((x * 3 + y) & 255, (x ^ y) & 255, (x * y) & 255),
    3: lambda x, y: (1 if (x, y) == (5, 7) else 0, 2 if (x, y) == (6, 7) else 0, 128 if (x, y) == (7, 7) else 0),
}


def frame_summary(width, height, colours):
    """a frame's summary as the window's line gives it, worked out here:
    the pixels whose three colour bytes are not all zero, and the 32-bit
    FNV-1a sum of every pixel's blue, green and red in the order of the
    rows (it starts at 2166136261; each byte is xor-ed in and the sum then
    multiplied by 16777619). colours(x, y) gives a pixel's three bytes"""
    lit, total = 0, 2166136261
    for y in range(height):
        for x in range(width):
            pixel = colours(x, y)
            lit += 1 if any(pixel) else 0
            for byte in pixel:
                total = ((total ^ byte) * 16777619) & 0xffffffff
    return lit, total


def frame_lines(lines):
    """the frame's lines among a run's: [(frame, seconds, width, height,
    pixels not black, pixels, checksum)]"""
    return [(int(m.group(1)), float(m.group(2)), int(m.group(3)), int(m.group(4)), int(m.group(5)), int(m.group(6)),
             int(m.group(7), 16)) for m in map(FRAME_RE.match, lines) if m]


def summary_checks(out, err):
    """the summary mode: six frames made by rules with a line of counts
    at each. The window's line for each frame is held against this
    script's own numbers for the rule; the same picture with other fourth
    bytes, other room after its rows and the other format must give the
    same line; and the seconds since the window opened never go back and
    grow by at least the pause the test leaves after each frame"""
    said = frame_lines(window_lines(err))
    made = [(int(m.group(1)), int(m.group(2)), int(m.group(3)), int(m.group(4)), int(m.group(5)) * 1e-6)
            for m in map(SUMMARY_NOTE_RE.match, out.splitlines()) if m]
    checks = [("PASS" if len(made) == 6 and [line[0] for line in said] == [frame for frame, _, _, _, _ in made] and
               [line[2:4] + line[5:6] for line in said] == [(w, h, w * h) for _, _, w, h, _ in made] else "FAIL",
               "summary", "HALO2_PORT_WINDOW_COUNTS=1 gives a line for each frame with its number, its size and its "
               "pixels (%d lines for %d frames)" % (len(said), len(made)))]
    if len(said) != len(made) or len(made) != 6:
        return checks
    mine = [frame_summary(w, h, SUMMARY_RULES[rule]) for _, rule, w, h, _ in made]
    checks.append(("PASS" if [line[4] for line in said] == [lit for lit, _ in mine] and
                   [lit for lit, _ in mine][:2] == [0, 1] and mine[-1][0] == 3 else "FAIL", "summary",
                   "each line's pixels not black are the frame's: none of a black frame, one of a frame with one "
                   "colour byte at 1, three of a frame with three pixels lit in one colour byte each (the blue, "
                   "the green, the red), and this script's own count of a pattern's (%s against %s)" % (
                       ", ".join(str(line[4]) for line in said), ", ".join(str(lit) for lit, _ in mine))))
    checks.append(("PASS" if [line[6] for line in said] == [total for _, total in mine] else "FAIL", "summary",
                   "each line's checksum is this script's own for the frame's colours (%s against %s)" % (
                       ", ".join("%08x" % line[6] for line in said), ", ".join("%08x" % total for _, total in mine))))
    same = [i for i, (_, rule, w, h, _) in enumerate(made) if (rule, w, h) == (2, 64, 48)]
    kinds = set((rule, w, h) for _, rule, w, h, _ in made)
    checks.append(("PASS" if len(same) == 2 and said[same[0]][2:] == said[same[1]][2:] and
                   len(set(line[6] for line in said)) == len(kinds) else "FAIL", "summary",
                   "the fourth byte of a pixel, the room after a row and the frame's format do not count (the same "
                   "picture twice: the same line), and each other picture has a checksum of its own (%d pictures, %d "
                   "checksums)" % (len(kinds), len(set(line[6] for line in said)))))
    seconds = [line[1] for line in said]
    pause = made[0][4]
    checks.append(("PASS" if 0 <= seconds[0] < 5 and
                   all(later - earlier >= pause * 0.98 for earlier, later in zip(seconds, seconds[1:])) and
                   seconds[-1] < 60 else "FAIL", "summary",
                   "each line's seconds since the window opened: from the first frame's on, each at least the test's "
                   "pause of %.2f s after the one before (%s)" % (pause, ", ".join("%.2f" % t for t in seconds))))
    return checks


def rate_checks(out, err):
    """the rate mode: frames presented a known pause apart with a line of
    counts every 30. Each line's frames a second is held against the
    test's own clock for the same frames (within a quarter: the host may
    be busy between the two clocks' readings), and against what the pause
    allows at most, which no busy host can change: the frames of the line
    over the pauses between them (the first line's frames have one pause
    fewer: its count starts when the window has opened, at the first
    frame)"""
    said = [(int(m.group(1)), float(m.group(2)), int(m.group(3)))
            for m in map(RATE_RE.match, window_lines(err)) if m]
    took = [(int(m.group(1)), int(m.group(2)), int(m.group(3)) * 1e-6, int(m.group(4)) * 1e-6)
            for m in map(RATE_NOTE_RE.match, out.splitlines()) if m]
    checks = [("PASS" if [(total, last) for total, _, last in said] == [(30, 30), (60, 30), (90, 30)] and
               [(first, to) for first, to, _, _ in took] == [(1, 30), (31, 60), (61, 90)] else "FAIL", "rate",
               "HALO2_PORT_WINDOW_COUNTS=30 gives a line every 30 frames with the frames a second over those 30 "
               "(%d lines for 90 frames)" % len(said))]
    if checks[0][0] != "PASS":
        # other lines than the three expected: nothing to hold the rates against
        return checks
    most = [last / ((last - (1 if i == 0 else 0)) * pause) for i, ((_, _, last), (_, _, _, pause))
            in enumerate(zip(said, took))]
    own = [last / seconds if seconds > 0 else 0.0 for (_, _, last), (_, _, seconds, _) in zip(said, took)]
    checks.append(("PASS" if all(0 < rate <= limit * 1.0001 for (_, rate, _), limit in zip(said, most)) else "FAIL",
                   "rate", "no line gives more frames a second than the pause between the frames allows (%s a "
                   "second, against at most %s)" % (", ".join("%.2f" % rate for _, rate, _ in said),
                                                    ", ".join("%.2f" % limit for limit in most))))
    checks.append(("PASS" if all(abs(rate - mine) <= RATE_SLACK * mine for (_, rate, _), mine in zip(said, own))
                   else "FAIL", "rate",
                   "each line's frames a second agrees with the test's own clock for the same frames (%s against "
                   "%s, within %d %%)" % (", ".join("%.2f" % rate for _, rate, _ in said),
                                          ", ".join("%.2f" % mine for mine in own), RATE_SLACK * 100)))
    return checks


def lost_run(exe, driver, log):
    """the renderer's device lost for a while (window_test.cpp's lost mode),
    through the window library behind window_test_lost.c"""
    if not asked_for("lost"):
        return []
    stand_in = OUT / "libwindow_test_lost.so"
    p = run(["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-Wall", "-Wextra", "-Werror", "-shared", "-fPIC",
             "port/window/" + TEST_LOST, "-o", str(stand_in), "-Wl,--no-as-needed", "-l:" + LIBRARY, "-ldl"], log)
    if p.returncode != 0:
        return [("FAIL", "lost", "%s did not build: %s" % (TEST_LOST, p.stderr.strip()[-600:]))]
    c, out, err = run_mode(exe, "lost", ["lost"], dict(driver("offscreen"), HALO2_PORT_WINDOW_LIBRARY=str(stand_in),
                                                       HALO2_PORT_WINDOW_SCALE="2",
                                                       HALO2_PORT_WINDOW_RENDERER="software"), log)
    said = [line for line in window_lines(err) if "the window's surface draws the frames from now on" in line]
    return c + [("PASS" if len(said) == 1 else "FAIL", "lost",
                 "one line says the renderer was given up, and none the frames it left out before (%d)" % len(said))]


def made_up_runs(window_objs, log):
    """the checks on a made-up window library and on a made-up window
    system (the system with each way of
    taking the window's messages), and each one's threads under the
    compiler's race detector (64-bit programs; a note when this host has no
    detector)"""
    # the calls renamed by the compiler for the detector: the linker would
    # hand over the detector's own calls too
    detector = ["clang", "-std=gnu99", "-O1", "-g", "-w", "-fsanitize=thread", "-Iport/platform"]
    builds = {
        "library": RUNTIME_CC + ["-Werror", "-no-pie", "port/window/" + TEST_LIBRARY] + window_objs +
        ["-Wl,--wrap=" + name for name in TEST_LIBRARY_WRAPPED],
        "system": RUNTIME_CC + ["-Werror", "-no-pie", "port/window/" + TEST_SYSTEM],
        "map": RUNTIME_CC + ["-Werror", "-no-pie", "port/window/" + TEST_MAP, "port/window/window_map.c"],
        "room": RUNTIME_CC + ["-Werror", "-no-pie", "port/window/" + TEST_ROOM, "port/window/window_room.c"],
        "walk": RUNTIME_CC + ["-std=gnu99", "-Werror", "-Wno-unused-function", "-no-pie", "port/window/" + TEST_WALK] +
        window_files("window.c", "window_library.c", "window_system.c"),
        "library_walk": RUNTIME_CC + ["-Werror", "-Wno-unused-function", "-no-pie", "port/window/" + TEST_LIBRARY_WALK] +
        window_objs + ["-Wl,--wrap=" + name for name in TEST_LIBRARY_WRAPPED],
        "library_threads": detector + ["port/window/" + TEST_LIBRARY] + window_files("window_system.c") +
        ["-D%s=__wrap_%s" % (name, name) for name in TEST_LIBRARY_WRAPPED],
        "system_threads": detector + ["port/window/" + TEST_SYSTEM]}
    runs = [("made-up-library", "library", []), ("made-up-map", "map", [str(OUT / "map.txt")])]
    for thread in ("1", "0", "wait"):
        runs += [("made-up-system-%s-thread-%s" % (mode, thread), "system", [mode, thread])
                 for mode in ("all", "no-placement", "refused")]
    runs += [("made-up-threads", "library_threads", ["threads"]),
             ("made-up-system-threads", "system_threads", ["busy", "1"]),
             ("made-up-system-threads-wait", "system_threads", ["busy", "wait"])]
    runs += [("made-up-room-" + case, "room", [case, setting]) for case, setting in ROOM_CASES]
    runs += [("made-up-walk-%d-thread-%s" % (seed, thread), "walk", [str(seed), str(WALK_STEPS), thread])
             for seed in WALK_SEEDS["walk"] for thread in ("0", "1")]
    runs += [("made-up-library-walk-%d-%s" % (seed, way), "library_walk", [str(seed), str(WALK_STEPS), way])
             for seed in WALK_SEEDS["library_walk"] for way in ("surface", "renderer")]
    runs = [r for r in runs if asked_for(r[0])]
    builds = {name: command for name, command in builds.items() if any(r[1] == name for r in runs)}
    checks, notes = [], []

    def build(name):
        exe, said = OUT / ("made_up_" + name), []
        exe.unlink(missing_ok=True)
        return name, exe, run(builds[name] + ["-lpthread", "-ldl", "-o", str(exe)], said), said

    def one(label, name, args):
        said, extra = [], {}
        if name == "room":
            extra = dict({"HALO2_PORT_WINDOW_CLOSE": "now"} if args[0] == "close-now" else {},
                         **({"HALO2_PORT_WINDOW_ROOM": args[1]} if args[1] else {}))
            args = args[:1]
        if name == "walk":
            args, extra = args[:2], {"HALO2_PORT_WINDOW_THREAD": args[2]}
        c, out, err = run_mode(exes[name], label, args, extra, said)
        c = [(state, part, "%s: %s" % (label, what)) if part != "run" else (state, part, what)
             for state, part, what in c]
        if name.endswith("_threads"):
            races = err.count("WARNING: ThreadSanitizer: data race")
            c.append(("PASS" if not races else "FAIL", "threads", "%s: the race detector finds no two threads "
                      "at one place of the window's memory (%d)" % (label, races)))
        return c, said

    exes = {}
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        for name, exe, p, said in pool.map(build, builds):
            log += said
            if p.returncode == 0:
                exes[name] = exe
            elif name.endswith("_threads") and "tsan" in p.stderr:
                notes.append("made-up %s: not run (the compiler has no race detector on this host)" %
                             name.replace("_", ", "))
            else:
                checks.append(("FAIL", "made-up", "the made-up %s did not build: %s" % (name, p.stderr.strip()[-600:])))
        for c, said in pool.map(lambda r: one(*r), [r for r in runs if r[1] in exes]):
            checks += c
            log += said
    return checks, notes


def host_library_link():
    """a link to the host's 32-bit window library (as the system's library
    list gives it) in a folder whose path is long, or None"""
    try:
        listing = subprocess.run(["ldconfig", "-p"], capture_output=True, text=True).stdout
    except OSError:
        return None
    path = next((line.split("=>")[-1].strip() for line in listing.splitlines()
                 if line.strip().startswith(LIBRARY + " (") and "64" not in line.split("=>")[0]), None)
    if not path or not os.path.isfile(path):
        return None
    folder = OUT / ("a-folder-whose-name-is-long-enough-to-push-the-rest-of-the-line-out-" * 2)
    folder.mkdir(parents=True, exist_ok=True)
    link = folder / LIBRARY
    if link.is_symlink() or link.exists():
        link.unlink()
    link.symlink_to(path)
    return link


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--frame-file", metavar="FILE", help="a frame file of the graphics device to show and read back")
    ap.add_argument("--scale", type=int, default=1, help="the window's scale for --frame-file (default 1)")
    ap.add_argument("--wine", action="store_true", help="also run the Windows backend (the system's own window "
                                                        "calls) under Wine, on a desktop with no display driver")
    ap.add_argument("--only", metavar="NAME", action="append", default=[], help="run only the runs of this name and "
                    "those whose names go on after it with - or + (keys: keys-dummy, keys-offscreen and, with --wine, "
                    "keys and keys+own), or one of the parts %s; more than once for more" % ", ".join(PARTS))
    args = ap.parse_args()
    test_settings.own(OUT / "root" / "own")
    ONLY.extend(name for given in args.only for name in given.split(",") if name)
    test_settings.own(OUT / "root" / "own")
    default_signals()
    OUT.mkdir(parents=True, exist_ok=True)
    log = []
    checks = Checks()
    exe, window_objs, problems, probe = build(log)
    win_objs, win_problems = windows_build(probe, log)
    for problem in problems + win_problems:
        checks.append(("FAIL", "build", problem))
    if not win_problems:
        checks.append(("PASS", "build", "the window's C files compile for Windows (%d objects)" % len(win_objs)))
    # the screens: nothing of the library imported, the system's calls
    # imported and not looked up, every defined name the window's own
    imported = sorted({s for obj in window_objs + win_objs if os.path.exists(obj) for s in symbols(obj, True)
                       if LOADED_NAME_RE.match(s)})
    checks.append(("PASS" if not imported else "FAIL", "screen",
                   "no object imports a window library's call (%s)" % (", ".join(imported) or "none")))
    texts = {src.name: src.read_text() for src in window_sources()}
    looked_up = set(re.findall(r'dlsym\((?:port_system_user|dlopen\([^()]*\)), "(\w+)"\)', "".join(texts.values())))
    checks.append(("PASS" if looked_up == LOOKED_UP else "FAIL", "screen", "the system's calls looked up by name are the four "
                   "of a newer Windows (others: %s)" % (", ".join(sorted(looked_up ^ LOOKED_UP)) or "none")))
    heard = sorted({"%s in %s" % (m, name) for name, text in texts.items() for m in OTHERS_KEYS_RE.findall(text)})
    checks.append(("PASS" if not heard else "FAIL", "screen",
                   "no file asks the system for keys outside the window (%s)" % (", ".join(heard) or "none")))
    checks.append(names_check())
    foreign = sorted({s.lstrip("_") for obj in window_objs if os.path.exists(obj)
                      for s in symbols(obj, False, weak=False) if not s.lstrip("_").startswith("port_window_")})
    checks.append(("PASS" if not foreign else "FAIL", "screen",
                   "every name the window defines begins with port_window_ (others: %s)" % (", ".join(foreign) or "none")))
    notes = []
    if ONLY and not asked_for("screen"):
        checks[:] = [check for check in checks if check[1] != "screen"]
    if asked_for("demo"):
        checks.take(demo_checks(log, notes))
    skipped = []
    # the programs under Wine run beside
    # the Linux ones (which share neither their folder nor their display),
    # still one after another
    linux_done, wine, wine_log = threading.Event(), None, []
    if args.wine and not win_problems:
        wine = concurrent.futures.ThreadPoolExecutor(1).submit(
            wine_checks, probe, win_objs, wine_log, linux_done)
    if not problems:
        c, n = made_up_runs(window_objs, log) if asked_for("made-up", whole=True) else ([], [])
        checks.take(c)
        notes += n
        p = run([str(exe), "library"], log, env=environment("library", {}))
        has_library = "LIBRARY yes" in p.stdout
        print("window library %s: %s" % (LIBRARY, "found" if has_library else "not on this host"))
        on = {"HALO2_PORT_WINDOW": "1"}

        def driver(name):
            # every mode but renderer reads the picture from the window's
            # surface, so it draws there (renderer: each way)
            return dict(on, HALO2_PORT_WINDOW_DRIVER=name, SDL_VIDEODRIVER=name, HALO2_PORT_WINDOW_RENDERER="surface")

        state = state_file("off")
        c, out, err = run_mode(exe, "off", ["off"], {STATE_SETTING: str(state)}, log)
        checks += c
        checks.append(("PASS" if not window_lines(err) and not state.exists() else "FAIL", "fallback",
                       "off: the window says nothing when it is not asked for, and writes no state file"))
        state = state_file("no-library")
        c, out, err = run_mode(exe, "no-library", ["no-library"], dict(on, HALO2_PORT_WINDOW_LIBRARY=ABSENT_LIBRARY,
                                                                       **{STATE_SETTING: str(state)}), log)
        checks += c
        lines = window_lines(err)
        checks.append(("PASS" if len(lines) == 1 and "is not there" in lines[0] else "FAIL", "fallback",
                       "no-library: one line on the standard error says so (%d)" % len(lines)))
        ok, text = state_said(state, lines, "none")
        checks.append(("PASS" if ok else "FAIL", "state", "no-library: the state file (%s) holds one line, \"none: \" "
                       "and the window's own words for why (%s)" % (STATE_SETTING, text.strip())))
        # a state file that cannot be written: one line more, the run goes on
        c, out, err = run_mode(exe, "no-library-unwritable", ["no-library"], dict(
            on, HALO2_PORT_WINDOW_LIBRARY=ABSENT_LIBRARY, **{STATE_SETTING: str(OUT / "no-such-folder" / "x.state")}),
            log)
        checks += c
        lines = window_lines(err)
        checks.append(("PASS" if len(lines) == 2 and "is not there" in lines[0] and
                       "could not be written" in lines[1] and not (OUT / "no-such-folder").exists() else "FAIL",
                       "state", "a state file that cannot be written: one line more says so, and the run goes on "
                       "(%d lines)" % len(lines)))
        if has_library:
            state = state_file("no-display")
            c, out, err = run_mode(exe, "no-display", ["no-display"], dict(driver("x11"), **{STATE_SETTING: str(state)}),
                                   log)
            checks += c
            lines = window_lines(err)
            checks.append(("PASS" if len(lines) == 1 and "no display" in lines[0] else "FAIL", "fallback",
                           "no-display: one line on the standard error says so (%d)" % len(lines)))
            ok, text = state_said(state, lines, "none")
            checks.append(("PASS" if ok and "no display" in text else "FAIL", "state",
                           "no-display: the state file holds \"none: \" and the window's words (%s)" % text.strip()))
            for name in SAFE_DRIVERS:
                state = state_file("frames-" + name)
                c, out, err = run_mode(exe, "frames-" + name, ["frames"], dict(driver(name), HALO2_PORT_WINDOW_SCALE="2",
                                                                               **{STATE_SETTING: str(state)}), log)
                checks += c
                lines = window_lines(err)
                checks.append(("PASS" if any(("video driver " + name) in line and "as a gamepad in port 0" in line
                                             for line in lines) else "FAIL", "port_window_present",
                               "frames-%s: the opening line names the driver, the map and the port" % name))
                ok, text = state_said(state, lines, "open")
                checks.append(("PASS" if ok else "FAIL", "state",
                               "frames-%s: after the mode's frames the state file holds one line, \"open: \" and the "
                               "opening line's words (%s)" % (name, text.strip()[:90])))
                c, out, err = run_mode(exe, "input-" + name, ["input"], driver(name), log)
                checks += c
            c, out, err = run_mode(exe, "late-input", ["late-input"], driver("offscreen"), log)
            checks += c
            # a gamepad script beside the window: the script keeps the first
            # port (README.md, "A gamepad script beside the window")
            script = OUT / "gamepad-script.txt"
            script.write_text(SCRIPT_LINES)
            for label in ("script", "script-first"):
                c, out, err = run_mode(exe, label, [label], dict(driver("offscreen"),
                                                                 HALO2_PORT_GAMEPAD_SCRIPT=str(script)), log)
                checks += c
                lines = window_lines(err)
                checks.append(("PASS" if any("as a gamepad in port 1 (port 0 left to the gamepad script)" in line
                                             for line in lines) else "FAIL", "script",
                               "%s: the opening line says the window's port and the one left to the script" % label))
                checks.append(("PASS" if "port runtime: gamepad script: " in err and "a gamepad in the first port" in err
                               else "FAIL", "script", "%s: the runtime's script ran in the first port" % label))
            # the scripted keyboard and mouse beside the scripted
            # gamepad, the same steps: every read the same state (README.md,
            # "A scripted keyboard and mouse")
            pad_script = OUT / "keys-gamepad-script.txt"
            pad_script.write_text(keys_scripts()[0])
            key_script = OUT / "keys-key-script.txt"
            key_script.write_text(keys_scripts()[1])
            Checks.dropping = not asked_for("keys-compare")
            checks += key_state_checks()
            for name in ("dummy", "offscreen"):
                label = "keys-%s" % name
                c, out, err = run_mode(exe, label, ["keys", str(len(KEYS_TWINS))],
                                       dict(driver(name), HALO2_PORT_GAMEPAD_SCRIPT=str(pad_script),
                                            HALO2_PORT_WINDOW_KEY_SCRIPT=str(key_script)), log)
                checks += c
                notes += ["%s: %s" % (label, line[11:]) for line in out.splitlines()
                          if line.startswith("NOTE keys: ") and " run " not in line]
                lines = window_lines(err)
                steps = len(KEYS_TWINS) + len(KEYS_ALONE)
                checks.append(("PASS" if "port window: key script: %d steps read, %d lines left out" % (
                    steps, len(KEYS_REFUSED)) in lines and
                               sum(" left out: " in line and "key script: line " in line for line in lines) ==
                               len(KEYS_REFUSED) else "FAIL", "keys",
                               "%s: the window's line gives the script's %d steps, and one line for each of the %d "
                               "lines left out says why" % (label, steps, len(KEYS_REFUSED))))
                made = [line for line in lines if re.match(r"^port window: key script: [\d.]+ s \(line \d+, read \d+\): ",
                                                           line)]
                # each step's own line, a press's release too (17 timed
                # presses among the twins, 6 among the others)
                presses = sum(1 for _, _, keys in KEYS_TWINS if keys.startswith("press ")) + \
                    sum(1 for line in KEYS_ALONE if " press " in line)
                checks.append(("PASS" if len(made) == steps + presses and
                               any("the last step is made (%d steps)" % steps in line for line in lines) else "FAIL",
                               "keys", "%s: a line for each step as it is made and for each press's release (%d of "
                               "%d), and one when the last step is made" % (label, len(made), steps + presses)))
            c, out, err = run_mode(exe, "keys-missing", ["script-missing"],
                                   dict(driver("dummy"), HALO2_PORT_WINDOW_KEY_SCRIPT=str(OUT / "no-such-keys.txt")),
                                   log)
            checks += c
            checks.append(("PASS" if any("key script: the file" in line and "cannot be read; no key is scripted" in line
                                         for line in window_lines(err)) else "FAIL", "keys",
                           "keys-missing: a key script that cannot be read is said once, and the window opens as "
                           "without one"))
            # the walk key (README.md "Your own keys"): the default map's
            # left shift (position 225) at the default half on both drivers,
            # the setting's values, the values it refuses, and two maps
            said = "HALO2_PORT_WINDOW_WALK is not a number above 0 and up to 1"
            walks = [("walk-" + name, driver(name), 0.5, "225") for name in SAFE_DRIVERS] + \
                [("walk-at-" + text, dict(driver("dummy"), HALO2_PORT_WINDOW_WALK=text), float(text), "225")
                 for text in ("0.25", "0.1", "0.999", "1")] + \
                [("walk-refused-%d" % number, dict(driver("dummy"), HALO2_PORT_WINDOW_WALK=text), 0.5, "225")
                 for number, text in enumerate(WALK_REFUSED, 1)] + \
                [("walk-map", dict(driver("dummy"), HALO2_PORT_WINDOW_MAP=WALK_MAP), 0.5, "57"),
                 ("walk-map-none", dict(driver("dummy"), HALO2_PORT_WINDOW_MAP=WALK_MAP_NONE), 1.0, "225")]
            for label, extra, part, key in walks:
                c, out, err = run_mode(exe, label, ["walk", str(walk_value(part)), key], extra, log)
                checks += [(state, group, "%s (a held key gives %d): %s" % (label, walk_value(part), what))
                           if group == "walk" else (state, group, what) for state, group, what in c]
                lines = window_lines(err)
                refused = sum(said in line for line in lines)
                if label.startswith("walk-refused"):
                    checks.append(("PASS" if refused == 1 else "FAIL", "walk",
                                   "%s: HALO2_PORT_WINDOW_WALK=%s is refused with one line, and the walk key pushes "
                                   "the stick half way" % (label, extra["HALO2_PORT_WINDOW_WALK"])))
                else:
                    checks.append(("PASS" if refused == 0 else "FAIL", "walk",
                                   "%s: no line about the setting" % label))
                if label == "walk-map":
                    checks.append(("PASS" if sum('map: "walk:mousex" is left out: ' in line
                                                 for line in lines) == 1 and
                                   any('map "walk test" (10 bindings)' in line for line in lines) else "FAIL", "walk",
                                   "walk-map: the mouse's motion on the walk element is left out with one line, and "
                                   "the opening line names the map's ten bindings"))
            c, out, err = run_mode(exe, "script-missing", ["script-missing"],
                                   dict(driver("offscreen"), HALO2_PORT_GAMEPAD_SCRIPT=str(OUT / "no-such-script.txt")),
                                   log)
            checks += c
            lines = window_lines(err)
            checks.append(("PASS" if any(line.endswith("as a gamepad in port 0") for line in lines) and
                           "cannot be read" in err else "FAIL", "script",
                           "script-missing: the script cannot be read, and the window's line names port 0 and no "
                           "script"))
            c, out, err = run_mode(exe, "changes", ["changes"], dict(driver("offscreen"), HALO2_PORT_WINDOW_MAP=CHANGES), log)
            checks += c
            checks.append(changes_check(err.splitlines(), "map"))
            c, out, err = run_mode(exe, "map", ["map"], dict(driver("offscreen"), HALO2_PORT_WINDOW_MAP=MAP_LINES), log)
            checks += c
            lines = window_lines(err)
            checks.append(("PASS" if [line.split('"')[1] for line in lines if " is left out: " in line] ==
                           ["guide:h", "space", "y:nosuchkey"] else "FAIL", "map",
                           "map: each part of the line that binds nothing is told once (a button the console's pad has not, a "
                           "word with no colon, a key not known)"))
            checks.append(("PASS" if any('map "test map" (6 bindings)' in line for line in lines) else "FAIL", "map",
                           "map: the opening line names the map that rules and its six bindings"))
            # aiming with the mouse itself: asked for, by the player's own
            # measure and map, not asked for, and a word that is neither
            aims = dict(driver("offscreen"), HALO2_PORT_WINDOW_MOUSE_AIM="1")
            for label, words, extra in (("aim", ["aim", "1"], aims),
                                        ("aim-map", ["aim-map"], dict(aims, HALO2_PORT_WINDOW_MOUSE="2.5",
                                                                      HALO2_PORT_WINDOW_MAP="keyboard,round,"
                                                                      "rightx:mousex,righty:mousey~,")),
                                        ("aim-off", ["aim", "0"], driver("offscreen")),
                                        ("aim-unknown", ["aim", "0"], dict(aims, HALO2_PORT_WINDOW_MOUSE_AIM="yes"))):
                c, out, err = run_mode(exe, label, words, extra, log)
                checks += [(state, part, "%s: %s" % (label, what)) for state, part, what in c]
                said = sum("HALO2_PORT_WINDOW_MOUSE_AIM is not 0 or 1" in line for line in window_lines(err))
                checks.append(("PASS" if said == (label == "aim-unknown") else "FAIL", "aim",
                               "%s: only a word that is neither 0 nor 1 gets a line (%d)" % (label, said)))
            map_file = OUT / "keyboard-map.txt"
            map_file.write_text(MAP_FILE_LINES)
            # the library named by a long path (a link to the host's own
            # 32-bit library in a deep folder): the opening line names the
            # file alone, with its version and driver still on the line
            linked = host_library_link()
            extra = dict(driver("offscreen"), HALO2_PORT_WINDOW_MAP_FILE=str(map_file))
            if linked:
                extra["HALO2_PORT_WINDOW_LIBRARY"] = str(linked)
            c, out, err = run_mode(exe, "map-file", ["map-file"], extra, log)
            checks += c
            if linked:
                lines = window_lines(err)
                checks.append(("PASS" if any(("window library %s " % LIBRARY) in line and
                                             "video driver offscreen; " in line and str(linked.parent) not in line
                                             for line in lines) else "FAIL", "fallback",
                               "map-file, the library by a path of %d characters: the opening line names its file "
                               "alone, with its version and video driver" % len(str(linked))))
            else:
                print("map-file: the host's 32-bit window library's path not found (ldconfig): the long path's "
                      "check skipped")
            extra = driver("offscreen")
            extra["HALO2_PORT_GAMEPADS"] = None  # the event-device backend on (an empty folder to search)
            c, out, err = run_mode(exe, "beside", ["beside"], extra, log)
            checks += c
            c, out, err = run_mode(exe, "beside-first", ["beside-first"], dict(extra, HALO2_PORT_WINDOW_PLAYER="first"), log)
            checks += c
            for name, scale, how in (("dummy", "1", "surface"), ("dummy", "2", "surface"),
                                     ("offscreen", "2", "surface"), ("offscreen", "2", None)):
                label = "cost-%s-%s%s" % (name, scale, "" if how else "-auto")
                c, out, err = run_mode(exe, label, ["cost"],
                                       dict(driver(name), HALO2_PORT_WINDOW_SCALE=scale, HALO2_PORT_WINDOW_COUNTS="120",
                                            HALO2_PORT_WINDOW_RENDERER=how), log)
                checks += c
                notes += [line[5:] for line in out.splitlines() if line.startswith("NOTE cost: ")]
                counts = [line for line in window_lines(err) if "the window's own time" in line]
                checks.append(("PASS" if len(counts) == 2 else "FAIL", "cost",
                               "%s: HALO2_PORT_WINDOW_COUNTS=120 prints the window's own time every 120 "
                               "frames (%d lines for 241 frames)" % (label, len(counts))))
            # where the events' time goes, on each driver (the
            # events by part, the takings, the messages by kind; the line of
            # the events by part beside each line of counts)
            for name in ("dummy", "offscreen"):
                label = "events-%s" % name
                c, out, err = run_mode(exe, label, ["events"],
                                       dict(driver(name), HALO2_PORT_WINDOW_COUNTS="40",
                                            HALO2_PORT_WINDOW_TITLE_RATE="1"), log)
                checks += c
                notes += ["%s: %s" % (label, line[13:]) for line in out.splitlines() if line.startswith("NOTE events: ")]
                counts = [line for line in window_lines(err) if "the window's own time" in line]
                parts = [m for m in map(EVENTS_RE.match, window_lines(err)) if m]
                # the line of the unanswered stretches after it
                waits = [m for m in map(UNANSWERED_RE.match, window_lines(err)) if m]
                checks.append(("PASS" if len(waits) == len(counts) == 2 and
                               all(float(m.group(1)) <= float(m.group(2)) and int(m.group(3)) <= int(m.group(4))
                                   for m in waits) else "FAIL",
                               "events", "%s: a line of the unanswered stretches follows each line of counts: the "
                               "longest since the last line no longer than the run's, the stretches of half a second "
                               "or more, and the answers within frames (%s)" % (
                                   label, "; ".join("%s s of %s s, %s of %s, %s answers" % m.group(1, 2, 3, 4, 5)
                                                    for m in waits) or "no line")))
                checks.append(("PASS" if len(counts) == 2 and len(parts) == 2 and
                               [(int(m.group(1)), int(m.group(2))) for m in parts] == [(40, 0), (40, 0)] else "FAIL",
                               "events", "%s: with HALO2_PORT_WINDOW_COUNTS=40 a line of the events by part follows each "
                               "line of counts, each counting 40 takings at the frames and none left to the next read "
                               "(the library's own pump is always made) (%s)" % (
                                   label, ", ".join("%s and %s" % m.group(1, 2) for m in parts) or "no line")))
            # every presented picture byte for byte, each way of
            # drawing on each driver, the surface at scales 1 to 4 (the
            # window's rows written at scale 1, 2, 3 and 4), the renderers at
            # 1 to 3 (the software renderer's clear left out under a
            # covered picture)
            for name, scale, how in IDENTICAL_RUNS:
                label = "identical-%s-%s-%s" % (name, scale, how or "auto")
                c, out, err = run_mode(exe, label, ["identical"],
                                       dict(driver(name), HALO2_PORT_WINDOW_SCALE=scale, HALO2_PORT_WINDOW_RENDERER=how),
                                       log)
                checks += c
                sums = [line for line in out.splitlines() if line.startswith("NOTE identical: ") and " checksum " in line]
                notes += ["%s: %s" % (label, line[16:]) for line in sums]
                checks.append(("PASS" if len(sums) == 7 else "FAIL", "identical",
                               "%s: a checksum of each of the 7 pictures as drawn (%d)" % (label, len(sums))))
            c, out, err = run_mode(exe, "rate", ["rate"], dict(driver("dummy"), HALO2_PORT_WINDOW_COUNTS="30"), log)
            checks += c + rate_checks(out, err)
            notes += [line[5:] for line in out.splitlines() if line.startswith("NOTE rate: ")]
            notes += [line for line in window_lines(err) if RATE_RE.match(line)]
            c, out, err = run_mode(exe, "summary", ["summary"], dict(driver("dummy"), HALO2_PORT_WINDOW_COUNTS="1"), log)
            checks += c + summary_checks(out, err)
            notes += [line for line in window_lines(err) if FRAME_RE.match(line)]
            scaled = {"HALO2_PORT_WINDOW_SCALE": "2"}
            for label, name, extra in (("resize-dummy", "dummy", {}), ("resize-offscreen", "offscreen", {}),
                                       ("resize-whole", "dummy", {"HALO2_PORT_WINDOW_FIT": "whole"}),
                                       ("resize-wide", "dummy", {"HALO2_PORT_WIDESCREEN": "1"})):
                c, out, err = run_mode(exe, label, ["resize"], dict(driver(name), **scaled, **extra), log)
                checks += [(state, part, "%s: %s" % (label, what)) if part == "resize" else (state, part, what)
                           for state, part, what in c]
            for label, name, mode, extra in (
                    ("fullscreen-dummy", "dummy", "fullscreen", {}),
                    ("fullscreen-offscreen", "offscreen", "fullscreen", {}),
                    ("fullscreen-start", "dummy", "fullscreen-start",
                     {"HALO2_PORT_WINDOW_FULLSCREEN": "1", "HALO2_PORT_WINDOW_COUNTS": "1"}),
                    ("fullscreen-key-f10", "dummy", "fullscreen-key", {"HALO2_PORT_WINDOW_FULLSCREEN_KEY": "f10"}),
                    ("fullscreen-key-none", "dummy", "fullscreen-key", {"HALO2_PORT_WINDOW_FULLSCREEN_KEY": "none"})):
                c, out, err = run_mode(exe, label, [mode], dict(driver(name), **scaled, **extra), log)
                checks += [(state, part, "%s: %s" % (label, what)) if part == "fullscreen" else (state, part, what)
                           for state, part, what in c]
                if label == "fullscreen-start":
                    lines = window_lines(err)
                    checks.append(("PASS" if any("full screen next" in line for line in lines) else "FAIL",
                                   "fullscreen", "fullscreen-start: the opening line says the window goes full screen"))
                    pictures = [line for line in lines if line.startswith("port window: the picture ")]
                    checks.append(("PASS" if len(pictures) == 2 and "(full screen); full-screen switches 1," in pictures[0]
                                   and pictures[1].startswith("port window: the picture 640 x 400 at 0, 0 in the "
                                                              "window's 640 x 400; full-screen switches 2,")
                                   and all(line.endswith(", frames not drawn 0") for line in pictures)
                                   else "FAIL", "fullscreen",
                                   "fullscreen-start: with HALO2_PORT_WINDOW_COUNTS=1 the counts give the picture's "
                                   "place, full screen, the switches and the frames not drawn (none) after each frame "
                                   "(%d lines)" % len(pictures)))
            # the two ways to draw (README.md, "Two ways to draw"): each
            # setting on both drivers, the renderer it must give there, and
            # the one line it must say (none: no line of its own). Whether
            # the off-screen driver makes an accelerated renderer on this
            # host (a graphics library through it) is asked first, apart
            # from the window's code; the dummy driver makes none
            p = run([str(exe), "accelerates"], log, env=environment("accelerates", driver("offscreen")))
            accelerates = "ACCELERATES yes" in p.stdout
            print("the window library's off-screen driver %s an accelerated renderer on this host" % (
                "makes" if accelerates else "does not make"))
            notes.append("renderer: the off-screen driver %s an accelerated renderer on this host" % (
                "makes" if accelerates else "does not make"))
            offscreen_auto = "accelerated" if accelerates else "none"
            for label, name, setting, expect, said in (
                    ("renderer-auto-offscreen", "offscreen", None, offscreen_auto, None),
                    ("renderer-accelerated-offscreen", "offscreen", "accelerated", offscreen_auto,
                     None if accelerates else "the window library made no accelerated renderer"),
                    ("renderer-auto-dummy", "dummy", None, "none", None),
                    ("renderer-named-auto", "dummy", "auto", "none", None),
                    ("renderer-accelerated-dummy", "dummy", "accelerated", "none",
                     "the window library made no accelerated renderer"),
                    ("renderer-software-dummy", "dummy", "software", "software", None),
                    ("renderer-software-offscreen", "offscreen", "software", "software", None),
                    ("renderer-surface-offscreen", "offscreen", "surface", "none", None),
                    ("renderer-unknown", "dummy", "fastest", "none",
                     "HALO2_PORT_WINDOW_RENDERER is not auto, accelerated, software or surface; auto")):
                extra = dict(driver(name), HALO2_PORT_WINDOW_SCALE="4", HALO2_PORT_WINDOW_RENDERER=setting,
                             WINDOW_TEST_RENDERER=expect)
                c, out, err = run_mode(exe, label, ["renderer"], extra, log)
                checks += [(state, part, "%s: %s" % (label, what)) if part == "renderer" else (state, part, what)
                           for state, part, what in c]
                notes += ["%s: %s" % (label, line[14:]) for line in out.splitlines()
                          if line.startswith("NOTE renderer: ") and ("; the window: " in line or "came from the other side" in line)]
                own = [line for line in window_lines(err) if "keyboard and mouse map" not in line]
                if said:
                    checks.append(("PASS" if len([line for line in own if said in line]) == 1 else "FAIL", "renderer",
                                   "%s: one line says so (%s)" % (label, said)))
                else:
                    checks.append(("PASS" if not [line for line in own if "render" in line] else "FAIL", "renderer",
                                   "%s: no line of the renderer's" % label))
            checks.take(lost_run(exe, driver, log))
            # the picture's filter (README.md, "Sharp or smooth pixels"):
            # linear and sharp by each way to draw, sharp with another
            # shape, nearest by the renderer, an unknown word; the
            # opening line names the filter (none for nearest), and the
            # unknown word is said once
            for label, name, setting, word, expect, extra in (
                    ("filter-sharp-surface-dummy", "dummy", "surface", "sharp", "none", {}),
                    ("filter-linear-surface-offscreen", "offscreen", "surface", "linear", "none", {}),
                    ("filter-sharp-accelerated", "offscreen", None, "sharp", offscreen_auto, {}),
                    ("filter-linear-accelerated", "offscreen", None, "linear", offscreen_auto, {}),
                    ("filter-sharp-software", "dummy", "software", "sharp", "software", {}),
                    ("filter-linear-software", "offscreen", "software", "linear", "software", {}),
                    ("filter-sharp-wide-surface", "dummy", "surface", "sharp", "none",
                     {"HALO2_PORT_WIDESCREEN": "1"}),
                    ("filter-sharp-wide-accelerated", "offscreen", None, "sharp", offscreen_auto,
                     {"HALO2_PORT_WIDESCREEN": "1"}),
                    ("filter-nearest-accelerated", "offscreen", None, "nearest", offscreen_auto, {}),
                    ("filter-unknown", "dummy", "surface", "smooth", "none", {})):
                extra = dict(driver(name), HALO2_PORT_WINDOW_SCALE="4", HALO2_PORT_WINDOW_RENDERER=setting,
                             HALO2_PORT_WINDOW_FILTER=word, WINDOW_TEST_RENDERER=expect, **extra)
                c, out, err = run_mode(exe, label, ["filter"], extra, log)
                checks += [(state, part, "%s: %s" % (label, what)) if part == "filter" else (state, part, what)
                           for state, part, what in c]
                notes += ["%s: %s" % (label, line[12:]) for line in out.splitlines()
                          if line.startswith("NOTE filter: the largest difference")]
                lines = window_lines(err)
                opening = [line for line in lines if "keyboard and mouse map" in line]
                named = word in ("linear", "sharp")
                checks.append(("PASS" if len(opening) == 1 and (", filter %s;" % word in opening[0]) == named and
                               (", filter " in opening[0]) == named else "FAIL", "filter",
                               "%s: the opening line names the filter %s" % (
                                   label, "(%s)" % word if named else "only when it is not nearest (none here)")))
                said = [line for line in lines if "HALO2_PORT_WINDOW_FILTER is not" in line]
                checks.append(("PASS" if len(said) == (1 if word == "smooth" else 0) else "FAIL", "filter",
                               "%s: %s" % (label, "one line says the word is not a filter's, and the nearest pixel "
                                           "draws" if word == "smooth" else "no line of the filter's")))
            c, n = vsync_runs(exe, driver, offscreen_auto, accelerates, log)
            checks.take(c)
            notes += n
            c, n = title_runs(exe, driver, log)
            checks.take(c)
            notes += n
            for label, name, size in (("scale-auto-tiny", "dummy", ["160", "120"]),
                                      ("scale-auto-small", "dummy", ["320", "240"]),
                                      ("scale-auto-game", "offscreen", ["640", "480"])):
                c, out, err = run_mode(exe, label, ["scale-auto"] + size,
                                       dict(driver(name), HALO2_PORT_WINDOW_SCALE="auto"), log)
                checks += [(state, part, "%s: %s" % (label, what)) if part == "scale" else (state, part, what)
                           for state, part, what in c]
                notes += [line[5:] for line in out.splitlines() if line.startswith("NOTE scale auto: ")]
                room = re.search(r"the display's free room (\d+ x \d+)", out)
                checks.append(("PASS" if room and any("the largest that fits the display's free %s)" % room.group(1)
                                                      in line for line in window_lines(err)) else "FAIL", "scale",
                               "%s: the opening line says the scale is the largest that fits the display's free room, "
                               "the room the test works out (%s)" % (label, room.group(1) if room else "none")))
            for label in ("close", "quit"):
                c, out, err = run_mode(exe, label, [label], driver("offscreen"), log, expect_signal=2)
                checks += c
                checks.append(("PASS" if any("the window was closed" in line for line in window_lines(err)) else "FAIL",
                               "close", "%s: one line says the window was closed" % label))
            # the close in a program with its own interrupt handler: the
            # program ends itself after its checks; one line of the window's
            # and one of the runtime's
            for label, name in (("close-handler", "offscreen"), ("close-handler-dummy", "dummy"),
                                ("quit-handler", "offscreen")):
                c, out, err = run_mode(exe, label, [label.replace("-dummy", "")], driver(name), log)
                checks += [(state, part, "%s: %s" % (label, what)) if part == "close" else (state, part, what)
                           for state, part, what in c]
                said = sum("the window was closed" in line for line in window_lines(err))
                interrupts = sum(line.startswith("port runtime: an interrupt from the program") for line in err.splitlines())
                checks.append(("PASS" if said == 1 and interrupts == 1 else "FAIL", "close",
                               "%s: one line says the window was closed, and one the runtime's interrupt (%d, %d)"
                               % (label, said, interrupts)))
            # the window answered within a long frame (port_window_answer)
            for label, name in (("answer", "offscreen"), ("answer-dummy", "dummy")):
                c, out, err = run_mode(exe, label, ["answer"], dict(driver(name), HALO2_PORT_WINDOW_TITLE_RATE="1"), log)
                checks += [(state, part, "%s: %s" % (label, what)) if part == "answer" else (state, part, what)
                           for state, part, what in c]
                notes += ["%s: %s" % (label, line[12:]) for line in out.splitlines() if line.startswith("NOTE answer: ")]
            for label, number in (("interrupt", 2), ("terminate", 15)):
                c, out, err = run_mode(exe, label, [label], driver("offscreen"), log, expect_signal=number)
                checks += [(state, "signals" if part == "close" else part, what.replace(
                    "the interrupt signal, as at Ctrl+C", "its signal's default action, as before the window"))
                    for state, part, what in c]
            if args.frame_file:
                c, out, err = run_mode(exe, "frame-file", ["frame-file", os.path.abspath(args.frame_file)],
                                       dict(driver("offscreen"), HALO2_PORT_WINDOW_SCALE=str(args.scale)), log)
                checks += c
                for line in out.splitlines():
                    if line.startswith("NOTE frame file"):
                        print(line[5:])
        else:
            skipped = ["no window library on this host: no-display", "frames", "input", "late-input", "script",
                       "script-first", "script-missing", "keys", "keys-missing", "walk", "map", "map-file", "aim",
                       "beside",
                       "cost", "events", "identical", "rate", "summary", "resize", "fullscreen", "renderer", "filter", "vsync",
                       "title", "scale", "close", "quit", "close-handler", "quit-handler", "answer",
                       "interrupt",
                       "terminate"] + \
                (["frame-file"] if args.frame_file else [])
    linux_done.set()
    if wine:
        c, wine_notes, why_not = wine.result()
        log += wine_log
        checks.take(c)
        notes += wine_notes
        if why_not:
            skipped.append("the Windows backend under Wine (%s)" % why_not)
    Checks.dropping = False
    for only in ONLY:
        if only not in ONLY_USED:
            checks.append(("FAIL", "only", "no run or part has the name %s%s" % (
                only, "" if args.wine else " (the Windows ones need --wine)")))
    (OUT / "build.log").write_text("\n".join(log))
    parts = {}
    for state, part, what in checks:
        parts.setdefault(part, [0, 0])[0 if state == "PASS" else 1] += 1
        if state == "FAIL":
            print("FAIL %s %s" % (part, what))
    lines = ["%-24s %3d passing, %d failing" % (part, n[0], n[1]) for part, n in parts.items()]
    passing = sum(n[0] for n in parts.values())
    failing = sum(n[1] for n in parts.values())
    lines.append("%s: %d checks passing, %d failing%s" % (
        "only " + ", ".join(ONLY) if ONLY else "all", passing, failing,
        ("; skipped: " + ", ".join(skipped)) if skipped else ""))
    lines += notes
    (OUT / "summary.txt").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))
    sys.exit(1 if failing else 0)


if __name__ == "__main__":
    main()
