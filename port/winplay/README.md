<!-- port/winplay: the run harness that plays the whole game's Windows image
     under Wine, from start-up through the menus toward the first campaign
     level, how to use it, and how far a run gets with each C library. -->

# Playing the Windows image (`port/winplay/`)

Most players will run the port's Windows build. This folder runs the whole
game's Windows image (port/link.py `--windows`, lane 7's link) under Wine
the way port/play runs the Linux build: on the user's own copy of the
game's data, with port/play's scripted gamepad, from start-up through the
menus to the first campaign level. It drives the image from outside,
through its settings; it adds no code to the port and changes no game
file.

| File | What it is for |
| --- | --- |
| `run.py` | the run harness: builds the Windows image with port/link.py (or uses one built before with the same settings), runs it under Wine in a prefix of its own with no display, keeps the frames asked for, and writes a short run report under `build/winplay/NAME/` |
| `test.py` | checks the harness with no game data, no Windows image and no Wine |

It reads and calls port/play's files and never changes them: the gamepad
scripts by path, and `port/play/run.py`'s script reader, frame keeper,
frame counts and map letters. Map files are named by port/play's letters
(map A is the menus' map, map B the common resources the menus open next,
map C the first campaign level, map D the campaign's common resources);
the key stays under `build/`.

## Running it

From the worktree root, with Python 3, the port's compilers (clang,
lld-link) and Wine:

    python3 port/winplay/run.py --script campaign --script-delay 12 --seconds 420 --every 10 \
        --stand-in g_484b38 --name first          # the menus to the first level
    python3 port/winplay/run.py --library both --script campaign --script-delay 12 --seconds 420 \
        --every 10 --stand-in g_484b38            # one run for each C library, then their frames compared
    python3 port/winplay/run.py --no-data --seconds 20   # start-up and the frame loop only
    python3 port/winplay/run.py --script campaign --dry-run   # the commands and settings, no run
    python3 port/winplay/run.py --compare first build/play/first/report.json   # against a Linux run
    python3 port/winplay/run.py --clean           # delete every kept frame and scratch folder
    python3 port/winplay/test.py                  # the checks (no data, no image, no Wine)

**The image.** `run.py` calls `port/link.py --compiler clang --reuse
--port-opt 3 --windows` with the tag `--tag` names (default `winplay`),
and `--stand-in`, `--define` and `--link-arg` passed on as they are. One
build makes an image for each C library DLL (`msvcrt`, the older system
library, and `ucrtbase`, today's); `--library` chooses which one runs,
`both` runs one after the other. link.py empties the tag's `windows`
folder before each build, so the harness leaves a note of the build's
settings beside the images and builds again only when the settings asked
for differ (or with `--rebuild`). `--image FILE` runs an image built
elsewhere (its map beside it).

**Wine.** Every Wine command the harness starts has `DISPLAY` and
`WAYLAND_DISPLAY` taken out of its environment, so Wine has no display
driver and no window can open. Wine runs in a prefix of the harness's own,
`build/winplay/prefix`; a prefix outside `build/` is refused, so a user's
own prefix is never touched. The first run makes the prefix: Wine sets a
new one up by itself when a program first runs in it (the harness starts
a command that does nothing; it never starts `wineboot` or stops a Wine
server by name, and Wine's first-run downloads and menu entries are
switched off). `WINEDEBUG` is `-all` unless `--wine-debug` or
`--trace-files` asks for a channel.

**The run's settings** are the ones port/play gives the Linux build,
with each host path spelled for Wine's `Z:` drive (the host's root):
`HALO2_PORT_DRIVE_D` the data folder (`--data`, or `HALO2_PORT_DRIVE_D`
from the environment; only read: the harness counts the folder's files,
bytes and newest change time before and after and says whether they are
the same), `HALO2_PORT_ROOT` a fresh scratch folder for the writable
drives (`build/winplay/NAME/root`), `HALO2_PORT_GAMEPAD_SCRIPT` the
script, `HALO2_PORT_GRAPHICS=vulkan` (`--graphics software` leaves it
off), `HALO2_PORT_FRAME_FILE` when frames are asked for, and
`HALO2_PORT_WINDOWS_SECONDS`, the time limit. No other `HALO2_PORT_`
setting of the caller's reaches the run (so no window and no sound
output), unless `--env NAME=VALUE` names it.

**The time limit** is the Windows start-up's own: the program ends itself
(exit status 5). The harness stops only what it started, by its process
group, and only when the program is still there `--grace` seconds (180)
after its limit, or when the harness itself is stopped (SIGTERM, Ctrl-C);
the scratch folders go either way.

**The script's delay (`--script-delay SECONDS`).** A script's presses
come at fixed run seconds, and a press that comes before its screen is
lost. On a busy machine the game's first screens come later than
`campaign.txt` expects (the title screen's first frame between 11 and
17 s of the run, below; the script's first press is over at 11 s). With
`--script-delay` the run reads a copy of the script, in the run's folder,
with every step that many seconds later (lines and comments as they
were); port/play's file is not changed. 12 s puts `campaign.txt`'s first
press on the title screen in every run measured.

**Frames** work as in port/play: `--frames`, `--at`, `--every`, `--png`
and `--exact-frame`, kept in `build/winplay/NAME/frames/` with each
frame's number, run second, size, pixels not black, distinct colours and
checksum in the report. Frames come from the user's data: look at them,
describe them in words, and delete them (`--clean`).

**The file trace (`--trace-files`)** asks Wine for its `file` channel,
which writes a line for each file a program asks the system to open and
one for the answer (names, access and results; nothing a file holds). The
report lists the files in a console drive's folder by game path, map
files by letter. The channel's lines are taken out of the kept
`stderr.txt`. A traced run is slower (about half the frames in the same
time), so use `campaign-slow.txt`.

**The report** (`build/winplay/NAME/report.txt`, and the same in
`report.json`):

- the settings, the image's size and Wine's version;
- what the run reached: the newest frame the device wrote (it writes one
  a second at most) and its run second, and how long Wine and the
  start-up took before the game's main (`progress.tsv` has every frame
  number seen, with its second). The number comes from the device's
  frame file, so a run that asks for no frame counts none;
- where it stopped: at a crash, the start-up's own report read by the
  image's map: the exception, the function, offset and source file, the
  address read or written, and the callers on the faulting thread's stack
  (of the stack's words that point into the image, only those that follow
  a call instruction in the image's own bytes); at the time limit, that;
  at a missing function (an image built with the link's stand-ins), the
  function and its caller;
- each gamepad step with the run second it came and the comment of its
  script line;
- what the port's layers said on the way (the graphics backend, the
  stand-ins);
- the kept frames; with `--trace-files` the files; the writable drives'
  file counts and bytes before they are deleted; whether the data folder
  is unchanged.

`--compare RUN OTHER` puts two runs' kept frames side by side (a run's
name under `build/winplay`, or a `report.json`, port/play's too): the
frames both kept under one number, the pictures both kept under any
number, and the screens both showed, put together by their count of
pixels not black (a screen's panels light the same pixels each time),
with whether a picture of the same checksum is in both. Counts and
checksums only. `--report-only` writes a finished run's report again from
its folder.

## Tests

`python3 port/winplay/test.py` (Python 3, standard library). It needs no
game data, no Windows image and no Wine, and clears every `HALO2_PORT_`
setting first. Stand-ins for port/link.py and for Wine, written into a
scratch folder, write what a build and a run write:

- the harness's copies of the Windows start-up's lines and exit statuses
  are what `port/runtime/windows/start.c` writes, and its crash and
  missing-function patterns and the options it passes are port/link.py's
  (each skipped when the file is not there);
- the dry run's commands and environment: no display, the prefix under
  `build/`, the data only when asked, host paths spelled for `Z:`, no
  window or sound setting of the caller's passed on;
- a prefix outside `build/` is refused before anything runs;
- a whole run to the time limit: the image built once and used again (and
  built anew for other settings), the prefix made in the scratch folder,
  the frames kept, the gamepad's steps with their screens, the drives'
  counts, the scratch folders deleted, the data folder found unchanged,
  no map name and no local path in the report, `--clean`;
- `--script-delay`: every step later, line numbers and comments kept,
  port/play's script untouched;
- a crash read by the image's map (function, offset, source file, the
  access, the stack's words that do not follow a call left out), the
  report written again, a crash before the game's main, a missing
  function;
- both C libraries in one go and their comparison;
- a program that outlives its limit stopped by the harness, and the
  harness stopped from outside: the program and the scratch folders gone;
- the file trace's reader (drive links, an open and its answer with
  another thread's lines between, failed opens, opens for writing) and a
  traced run's table, with the channel's lines out of the kept output;
- the comparison of two runs' frames, a port/play report among them.

## How far a run gets (round 328, 2026-12-15)

Wine 10.0 with no display, the Vulkan backend (through Wine to the host's
software Vulkan driver), the image of `port/link.py --port-opt 3
--windows` on main as it was (1,828 objects, no name missing with either
C library; 8.3 MB each), port/play's `campaign.txt` with `--script-delay
12`. The machine was busy with other work all round (load 70 to 100 on 32
processors), so every time below moves by tens of seconds from run to run.

**Both C libraries' images reach the furthest point the Linux build
reaches, and stop at the same two places for the same causes.** No stop
was found that belongs to the Windows start-up, the Windows runtime, a
Windows-only path of a port folder, or Wine.

| Run (three side by side, the same script) | Furthest point | Where it stops |
| --- | --- | --- |
| Windows, `msvcrt`, `--stand-in g_484b38` | the title, the profile screens, the main menu, the campaign's screens, the first level's load to its end: frame 734, 294.4 s | stop 9: a null read in the physics solver |
| Windows, `ucrtbase`, the same | the same: frame 735, 267.6 s | stop 9, at the same place |
| Linux (port/play), the same | the same: frame 734, 275.4 s | stop 9, at the same place (signal 11) |

Without `--stand-in g_484b38` both images stop one step earlier, at stop
8, as the Linux build does: an access violation writing address 0x10 at
`function_31c100`+0x80 (`src/unknown_31c100.cpp`), frame 734, at 266.4 s
(`msvcrt`) and 308.7 s (`ucrtbase`). Both stops are described in
port/play/README.md and port/link/README.md, with their owners (stop 8
the game source, stop 9 the physics library's start-up values); until
port/library loads those values from the player's own executable on main,
no run setting passes stop 9. In all, 12 of 13 Windows runs with the delayed
script reached the level's load (5 `msvcrt` and 3 `ucrtbase` runs of this
image to stops 8 and 9, 4 of the optimised image below); in the
thirteenth the title's first frame came at 20.6 s, as the delayed first
press began, the press was lost, and the run was one press short, at the
difficulty choice, at its time limit.

**What a run does on the way** (the same for both libraries): Wine and
the start-up take 0.5 s before the game's main (2 to 3 s with other runs
starting beside it); the title screen's first frame, number 137, comes
between 11.0 and 20.6 s of the run (15 runs; the Linux build's between
12.3 and 17.2 s in 4 runs); the seven presses take the run through the
profile choice, the profile name, the main menu and three campaign
screens; the load of the first level starts after the press at 170 s and
reaches its end 81 to 121 s later (102 s on Linux in the side-by-side
runs). The game opens the files the Linux build opens, in the same order
(`--trace-files` against port/play's file trace, which was still in the
load at its time limit): the settings file, the font table and 8 fonts
copied to the cache drive, 6 cache files and 2 save files made on the
writable drives (1.5 GB in all), map A, map B, 3 profile files, map C
and map D; the data folder's 66 files are unchanged after every run.

**The C libraries.** No difference was found between the `msvcrt` and
`ucrtbase` images: the same screens in the same order, the same file
calls on the profile drive in the same order, the same stops at the same
function and offset, and frame rates and times inside the run-to-run
spread (without data, side by side, 54.6 and 53.9 frames a second with a
frame file kept each second).

**Frames against the Linux build's.** Without data the pictures are the
Linux build's, to the byte, at every frame number compared (100, 500 and
1000: 2,798 pixels not black, 3 colours, one checksum). With the data, a
screen that stands still is the same picture to the byte in all three
builds: the black start (frames 1 and 136), the profile choice (58,444
pixels not black, 1,585 colours), the profile name screen (51,756 and
1,312), two campaign screens (258,424 and 4,060; 48,747 and 2,157), a
screen of 194,754 pixels and 5,994 colours, and the load's last frame (11
pixels, 3 colours). A screen with a moving scene behind it has the same
count of pixels not black in both builds and other colours (15 or 16
counts in common between a Windows run and the Linux run beside it, 2 to
6 of them with a picture of the same checksum). The same frame number
does not show the same moment in two runs, of one image or of two: the
title's scene follows the clock (frames 140 and 150 of two runs of one
image differ), so frames are compared by screen, not by number.

**Speed.** Without data the frame loop runs at the Linux build's rate
when no frame file is asked for (frame 1100 by 18.8 s of the run, 58.5
frames a second or more; 58.7 on Linux). With a frame file kept each
second, side by side: 54.6 (`msvcrt`) and 53.9 (`ucrtbase`) against 57.7
on Linux: writing the file costs 1 to 4 frames each time under Wine and 1
on Linux. With the data the menus draw a frame every 2 to 5 s on this
machine's software driver in both builds, and side by side neither build
is the faster one (the table above).

**What does not work yet, and whose it is:**

- *The scripts' fixed press times* (port/play's scripts; the scripted
  gamepad in port/runtime). With `campaign.txt` as it is, the first press
  (8 to 11 s) was lost in each of the 5 Windows runs here, every one of
  them started beside other runs (the frame before the title's first came
  at 10.3 to 12.1 s; in the Linux run that took the press, at 8.4 s), and
  in 2 of the 5 the profile name screen then stayed up through two more
  presses (it draws a frame every 3 to 5 s there, so a 3 s press can fall
  between two reads of the gamepad: likely, not proven). A run that loses
  two presses ends one short, at the difficulty choice. This follows the
  machine's load, not the build: side by side, the Linux run was the last
  to its title. `--script-delay 12` answers the first loss in 12 of 13
  runs; nothing here answers the second.
- *The start-up's crash report* (port/runtime). It lists the first 8
  words on the stack that point into the image; at stop 9, 7 of the 8 are
  not return addresses (they do not follow a call instruction), so the
  report names one caller where the Linux report names twelve. The
  harness leaves the 7 out. At the time limit the start-up cannot say
  where the main thread is.
- *An optimised game build* (`--link-arg=--game-opt --link-arg=2`, 4.5 MB)
  runs the same screens and stops at the level's load, at 256.0 s, with a
  crash report that names no function: an access violation in a system
  library, writing 0xfffd0000. Under Wine's debugger the cause is the one
  port/link/README.md gives for the Linux build, the 6-byte `result` of
  `function_16eff0` (`src/unknown_03d380.cpp`) that `function_11bed0`
  writes 8 bytes of: the low half of `function_16eff0`'s return address
  becomes zero, the return lands inside another function's last
  instructions, and those leave through the frame of Wine's thread start.
  The game source's.

**What is left before the Windows build reaches the first level:** what
is left for the Linux build (port/play/README.md): stop 8 in the game
source (until then `--stand-in g_484b38`) and the physics library's
start-up values (stop 9). Nothing of the Windows start-up, the Windows
runtime or Wine stands in the way.
