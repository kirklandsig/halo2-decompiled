<!-- port/window: notes for the port's window: what it does, how a player
     turns it on (with the sound, through demo.py), whether the window
     opened (the library's 32-bit form, the state file), which graphics
     card draws (the driver's 32-bit form), the console kept between
     runs, the game in a folder for a Windows PC, the Windows program
     under Wine, the picture in a resized or full-screen window, full
     screen and the display's size, the two ways to draw, the picture's
     filter (sharp or smooth pixels), the wait for the display's refresh,
     the window answered within a long frame, the window held by its
     title bar on Windows (its own thread), the close,
     the keyboard and mouse map with its walk key, playing with the
     keyboard and mouse, the scripted keyboard and mouse, its
     calls, how it is tested, the checklist for a person at a real
     display, and what it needs from the other port lanes. -->

# The port's window

`port/window/` puts the game's frames in a window on the host's display
and takes the keyboard and mouse as a gamepad. It is **off by default**:
without `HALO2_PORT_WINDOW=1` nothing of it is loaded and the port runs
as before (frames only to the frame file, `port/graphics/README.md`).

| File | What it is |
| --- | --- |
| `window.h` | the calls for the graphics device and other host code (below) |
| `window.c` | the part both hosts share: the settings, the keyboard and mouse map, the gamepad, the scripted keyboard and mouse, the close, the picture's fit and its drawing on the processor (each filter: "Sharp or smooth pixels") |
| `window_library.c` | the window through the host's window library, loaded at run time: the open-source SDL library, version 2 (`libSDL2-2.0.so.0` on Linux, `SDL2.dll` on Windows); the frames drawn by its 2-D renderer on the graphics card or into its surface of the window ("Two ways to draw") |
| `window_system.c` | Windows only: the window through Windows's own window calls, loaded at run time, when no library DLL is there |
| `window_backend.h` | what the common part and the two backends share |
| `window_test.cpp`, `window_test_windows.c`, `test.py` | the test (below): the Linux test program, the Windows one, the script that builds and runs both |
| `window_test_calls.c` | for the Linux test program only: counts the host's clock reads and lock takings on the calling thread (the linker wraps the two calls in that program), so a check can tell a call did neither without timing it (round 346) |
| `window_test_lost.c` | for `test.py` only, on Linux: the window library with a renderer that can be told to fail for a while (round 301 of the runtime's lane) |
| `window_test_library.c` | for `test.py` only, on Linux: the common part and the library's backend with the window library and the clock made up by the test, so that any call can be missing or fail when a check needs it (lane 1's round 273); the close in a level and a PC that sleeps (round 355 of lane 8) |
| `window_test_system.c` | for `test.py` only, on Linux: `window_system.c` on a made-up window system with a message queue, for what no test under Wine can show (the same round, and the window's own thread since round 306 of the runtime's lane) |
| `window_room.c` | a word and a clean end when the program runs out of addresses ("When the addresses run out") |
| `window_test_room.c` | for `test.py` only: `window_room.c` with a made-up game, a program a case, its addresses really taken to the last piece (round 354 of lane 8), and the player's close (round 355) |
| `window_test_vulkan.c` | for `test.py` only: a stand-in for the host's Vulkan loader, whose devices the environment makes up, for the checks of `demo.py`'s word on what draws the game (round 347) |
| `host/vulkan_devices.c` | a small 32-bit program of `demo.py`'s that lists the graphics devices the host's Vulkan loader gives a 32-bit program ("Which graphics card draws"); not part of the game (the link takes no file of a folder within a folder) |
| `demo.py` | one command that builds the whole game and runs it in the window (below), or puts its Windows program in a folder for a Windows PC ("On a Windows PC") |

## One command: the game in a window

    python3 port/window/demo.py --data /path/to/copy

from the worktree root, in a terminal of a desktop session, with your own
copy of the game's data files (`--data` names the folder that holds the
game's `maps` folder; `HALO2_PORT_DRIVE_D` works too). It builds the whole
game with lane 7's link (the first start compiles for some minutes, later
ones reuse the objects; the game's files and the port's own optimised,
since lane 7's round 347: `--unoptimised` builds them as the link does by
itself) and runs it for up to an hour (`--seconds N`) in
a window at the largest whole scale that fits the display (`--scale N`
for another), with the keyboard and mouse plugged in as a gamepad and
the sound off unless `--sound` asks for it (below). For a Windows PC,
`demo.py --windows-folder DIR` makes a folder to copy there, with a start
file ("On a Windows PC"). Before it builds it
checks that the host has the window library's 32-bit form, and refuses
with what to install when it does not; once the game is up it prints the
window's opening line, or why there is no window, at once, and ends a
run whose window could not open ("Whether the window opened"). What the
game finds wrong with the copy of its data as it starts (a map file
missing or cut short, no fonts: a black picture otherwise) is printed in
the terminal at once, and again after the run (`port/link/README.md`,
"What the program says of the game's data"). The window can be resized by its
edges, and F11 or Alt+Enter switch it to full screen and back
(`--fullscreen` starts it so); the picture keeps its shape, with black
bars where the window's shape differs ("The picture"). The window draws
with the window library's accelerated 2-D renderer where the library
makes one, scaling on the graphics card (`--renderer surface` draws each
pixel on the processor instead, as before round 334: "Two ways to
draw"). In full screen or a resized window the picture is not a whole
multiple of the frame, and its pixels are then of two sizes;
`--filter sharp` keeps them sharp and blends only the seams between
them, `--filter linear` blends the whole picture ("Sharp or smooth
pixels"; the default is the nearest pixel, as before round 335). If the
picture tears (a line across it while the view turns), `--vsync` has
the renderer wait for the display's refresh at each frame ("Waiting for
the display's refresh"; off by default). Closing the
window, or Ctrl+C in the terminal, ends the run. `demo.py --controls` prints the controls,
`--dry-run` what it would set and start. It draws with the Vulkan backend
(`--graphics software` for the software path) and says before the build
which graphics device that will be, and what to install where it is only
the processor (`--card NAME` takes another device, `--cards` lists them:
"Which graphics card draws"), keeps the console's
writable drives between runs in `build/port/window-drives`, so the
profile, settings, saved games and the game's cache are there at the next
start (`--root DIR` keeps them in DIR, `--fresh` starts a blank console
that is emptied after the run; "Kept between runs"), and takes a
scripted gamepad and the frame file out of the run's environment (the
sound's switches too, without `--sound`). Either way out
ends the run cleanly: the link runs in a session of its own, so Ctrl+C
reaches `demo.py` alone, which hands it on the way the link takes it.
Lane 7's link (since its round 322) starts the game with the interrupt
ignored and ends the run itself at one, as at its time limit, so
`demo.py` hands the interrupt to the link (a second Ctrl+C ends the run
at once); with an older link it hands it to the game (the same end as
the window's close). `demo.py` tells the two apart by the game's ignored
signals. The window's close ends the game by the interrupt signal
either way (the runtime's `port_host_interrupt`, which the close calls,
sets an ignored signal back to its default first). The link
then writes its report (and, with `--fresh`, empties the run's drives); `demo.py` ends
with the link's status (130 after Ctrl+C with lane 7's link, the
shell's number for an interrupt; 0 after the window's close). Ctrl+C
while the game is still being built, or once more after those, stops
the link itself. After the run
it prints the window's own lines from the run's log: the opening line,
and every 100 frames the counts, with the frames a second since the
line before, and the window's own time a frame (and,
with `--sound`, the sound's lines); then a table of the frames those
lines tell, a row for each line of counts: the frame's number, the
seconds since the window opened, the frames a second since the line
before, how many of the frame's pixels are not black and a checksum of
its colours, with "black" beside a black frame and "the same picture as
the row before" beside a checksum seen again (the first 20 and the last
40 rows of a longer run), so the log alone shows which screen the game
was at and when; then the run's stretches by those rows (rows in a row
that are black, the same picture as the row before, or changing
pictures, a stretch of changing pictures also ending where the share of
pixels not black moves by more than 10 points from the row before, so
the menus' full picture, the load's screen and the opening's letterbox
are stretches of their own: each stretch's frames and seconds, its
rows, its frames a second, and the least and most share of its pixels
not black, the first 20 and the last 20 stretches of a longer run),
which tell a long level run's load screen, fades, opening and play
apart in a few lines (with a row every 100 frames a short fade can fall
between two rows; `HALO2_PORT_WINDOW_COUNTS=20` gives finer rows); and
the whole table, every row, in `frames.tsv` beside the run's log
(`build/port/window-demo/frames.tsv`, the Windows program's in
`windows/`). `demo.py --frames LOG` prints the whole table and the
stretches of a kept log again without running anything. The link keeps
only the last 20,000 characters of each of the run's streams in
`run.log` and writes a longer one whole beside it (`run-stderr.txt`,
named in the stream's heading), which a run of more than about 3,000
frames needs for its window lines; `demo.py` reads such a stream whole,
when the file is the run's own, and says so, so the opening line, the
first level's lines and every frame's row come from the whole run. The
Windows program's log (`windows/run.log`) keeps the last 20,000
characters of each stream too, under headings that do not say so; the
link keeps the program's streams whole in the run's folder beside it
(`windows/run/stdout.txt` and `stderr.txt`, kept after the run), and
`demo.py` reads a stream whole from there in the same way, when the file
was written since the run began, is longer than the part the log kept
and ends with it. Then the first level's: the link's
stand-in, and the loader's line when it did not find the start-up
values. Last of all it says how the run ended, since the window goes
away without a word: the link's own note of it from its report (a fault
and where, a signal, the time limit, Ctrl+C, an exit status: the
report's `ended` row where the link writes one, lane 7's round 325, else
the note in its first line), after the time limit or Ctrl+C the words
of its `end` row on how the game then ended (through its exit-time
functions, at once, or killed), and what the run's log adds. After a memory fault in a run whose loader found no
start-up values: that the first level's first physics step ends a run so
(stop 9), and that `--xbe` answers it. After the interrupt signal in a
run whose window was closed: that this is the close's own end. At the
time limit: `--seconds`.

**The sound** is off by default, as it is in every port run. `--sound`
plays it through the port's sound device and lane 11's host outputs
(`port/sound/README.md`): `demo.py` sets `HALO2_PORT_SOUND_OUTPUT=auto`
(on Linux the sound server's library, else the kernel's sound library,
else silence; in the Windows image the system's wave output), or the
output named (`--sound pulse`, `alsa`, `windows`), and takes the sound's
wave-file switch out of the run (a wave file would take the speakers'
place). The sound's queue (`HALO2_PORT_SOUND_QUEUE_MS`, `--sound-queue
MS`) is by default the largest the tree's sound takes, at most 1000 ms
where the sound device renders on its own clock, and at most 2000 ms
where it does not. With the clock (lane 11's round 254, in
`port/sound/mixer.c`, which `demo.py` reads for the clock's setting
`HALO2_PORT_SOUND_TICK_MS`) the device renders every 10 ms while a host
output plays, whatever the game's frame time, so the queue need only
cover the host's own hold-ups: lane 11 measured the first level on a
busy host (load 69 to 149) with no gap through 1000 ms in 1,200 s and
246 short ones through the output's own 200 ms, and asks for 1000 ms in
level runs on a busy machine. The queue plays half of itself behind the
game, so 1000 ms puts the sound half a second behind the picture. The
clock's setting at 0 turns it off, and then the 2000 ms default comes
back. Without the clock (main before the port's pull request that brings
lane 11's rounds 254 and 255) the game hands its sound over once a
frame, in bursts, while it presents few frames a second, and lane 11
measured that a 200 ms queue then loses most of it (13 of 59 s heard)
where 2000 ms loses almost none (58 of 59 s). Lane 11 has since
measured its output's own default (200 ms) through the whole first
level (on Linux 1,500 s and twice 1,800 s with no dry spell), and marks
that in `port/sound/host_output.c` with the name `whole_game_queue_ms`
(lane 11's round 260, on its branch until the next port pull request).
Where the tree's file has that name, `demo.py --sound` leaves the queue
unset and the output takes its own default (the dry run says so, with
its number), and so does a run of the Windows image (the link's
`--windows` or `--windows-run` after `--`, or `--sound windows`) since
round 338: the Windows image's one dry spell of a millisecond or two in
1,500 s under Wine came from the test's stand-in device running 15 to
20 parts in a million fast, and with that fixed (lane 11's round 261)
it ran the level 1,500 s through the default with none. A tree without
the name keeps the 1000 ms above, the Windows image too. `demo.py`
reads the queue's limits from `port/sound/host_output.c` (the least and
the most it names; they differ between trees) and refuses other values;
the environment's queue is kept when `--sound-queue` is not given. The sound's library and device
settings (`HALO2_PORT_SOUND_ALSA_DEVICE` and the library names) pass
through. After the run `demo.py` prints the sound's lines from the run's
log: auto's choice (`sound: auto output: pulse`), an output that could
not open, and the losses at the end (none when the run was stopped at its
time limit, which ends without the exit-time calls).

| Press | The gamepad's |
| --- | --- |
| W, A, S, D | left stick (move) |
| left shift, held | the walk key: W, A, S, D push the left stick half way (the window's own; the gamepad has no such control) |
| mouse | right stick (look) |
| I, J, K, L | right stick, by keys |
| left mouse button | right trigger |
| right mouse button | left trigger |
| space, enter | A |
| Q, backspace | B |
| E, R | X |
| 1, mouse wheel | Y |
| G | black |
| F | white |
| left control, C | left stick pressed |
| middle mouse button, Z | right stick pressed |
| arrow keys | the pad's four directions |
| escape | start |
| tab | back |
| F11, Alt+Enter | full screen on and off (the window's own: never the game's) |

**Playing with the keyboard and mouse.** The game knows only its
gamepad, so each key stands for one of the gamepad's controls, and does
whatever the game gives that control: the game's own settings screen
shows its button layout, and a layout changed there moves the keys with
the buttons. With the game's default layout:

| To | Press |
| --- | --- |
| move the menu's focus | the arrow keys (the pad's directions); W, A, S, D work too (the left stick) |
| choose in a menu | Enter or space (A) |
| go back in a menu | Backspace or Q (B) |
| start from the title screen; in a level, open and close the pause menu | Escape (start); in the pause menu Backspace or Q also closes it |
| move | W, A, S, D (the left stick at its end: the game's full speed) |
| move slowly | hold left Shift with W, A, S, D (the walk key: the left stick half way) |
| look | the mouse (the right stick; faster motion turns faster, up to the stick's end at 1,000 pixels a second), or I, J, K, L |
| jump | space (A) |
| the action button | E or R (X) |
| fire | the left mouse button (the right trigger) |
| throw a grenade | the right mouse button (the left trigger) |
| the melee hit | Q (B) |
| Y | 1, or a notch of the mouse wheel |
| black and white | G and F |
| press the left stick, press the right stick | left Control or C; the middle mouse button or Z |
| back | Tab |

(Jump, melee, the action button, fire and the grenade are the names the
other port lanes' level notes use for A, B, X and the triggers; what Y,
black, white, back and the stick presses do is the game's to say, on its
settings screen.)

Two keys at once are two controls at once (W with A moves at an angle,
both mouse buttons are both triggers). A key is down or up, so W, A, S
and D alone always push the left stick to its end; holding **left
Shift** (the walk key, round 344) makes them push it half way, for as
long as it is held, so the game moves the player at the pace of a stick
held half way. `demo.py --walk 0.3` (or `HALO2_PORT_WINDOW_WALK=0.3`)
sets another part, above 0 and up to 1: the part of the stick's travel
the game sees ("The map", the walk key). The look's keys I, J, K, L are
not changed by it (the mouse gives the right stick its part pushes). To
change a key, give a map line
("The map"); to make the mouse turn faster or slower, set
`HALO2_PORT_WINDOW_MOUSE` (below), and the game's own look sensitivity
applies on top. Round 343 pressed every one of these through the window
in the whole game with nobody at the keyboard ("A scripted keyboard and
mouse"): the keys alone went from the title into the first level, and
each control arrived in the game's own input state.

The mouse is captured while the window has the focus; another window
taking the focus (Alt+Tab) frees it, and a click in the game's window
takes it again. The window answers its events once a frame, so while the
game presents few frames a second everything follows a frame late; a key
tapped between two frames still counts as pressed. Should the game stall
with the mouse captured: Alt+Tab to the terminal and Ctrl+C there ends
the run, and the display gives the pointer back when the program ends.

**It opens a real window on the display it finds**, so it is for a
person at that display; it refuses to start where there is no display.
For a check that shows nothing anywhere, `--driver dummy` (or
`offscreen`) names one of the window library's drivers without a display
and takes the display's variables out of the run's environment.

**The first campaign level** needed two things the game source did not
give (`port/link/README.md`, "Where the run stops"). Stop 8, the
physics solver's scratch block: main's game source makes it itself
since 2026-12-16 (the start-up registration in `src/unknown_2d7540.cpp`),
so on main `demo.py` passes no stand-in and its dry run says why;
round 340 ran the first level on main that way ("Measured with the
whole game", nineteenth round). In a tree whose source does not make
the block, `demo.py` passes the link's stand-in for it (`--stand-in
g_484b38`) while the tree's `port/link/stand_ins.cpp` offers it, and
its dry run says so (`--no-stand-ins` leaves it out). Where the tree's
game source fills the block itself (a start-up registration whose record holds the
block's global, `&g_484b38` in a game file; comments, strings and a
field's address through it do not count), `demo.py` leaves the stand-in
out and its dry run names the file and line: the registration makes
the block only into an empty global, and the stand-in, set before the
game's main runs, would take the place of the game's own 16 KB block.
A stand-in given after `--` is passed as given, with a note saying so.
Round 337 ran the game with such a record in a scratch tree ("Measured
with the whole game", sixteenth round). Stop 9, the physics library's
start-up values, which `port/library`'s loader reads from your own copy
of the game's executable: `--xbe FILE` names it (`HALO2_PORT_XBE`), or
the loader finds it as `default.xbe` at the root of the `--data` folder
(beside `maps`); the dry run says which, or that none was found. Without
it the menus play as before and the first level's load ends at its
first physics step: the window shows the whole of the load's screen
(from 9 s to nearly two minutes here: the game's logo on a dark, moving
picture, then a light that fills the picture, then a fade to black) and
goes away with the game a moment after its first black frame, and
`demo.py`'s last lines say why ("Measured with the whole game", eighth
round). With it the run goes on: after the fade the level's opening in
a letterbox (215 to 270 frames at 1.1 to 1.5 a second here), a still
screen for some hundreds of frames, then a letterbox again and the next
level's own picture, which the keyboard and the mouse move (ninth
round). The level does not start after a time but when the game's own
copy of the map files to its cache drive (`z:`) is done, and that copy
moves one step each presented frame: about two frames a MiB. From a
fresh root the level started about 740 frames into the run when it was
picked early (before the copy reached the largest file) and about 1,590
when it was picked later, whatever the seconds; so a faster frame rate
shortens the load directly, and a time to the level means little
without its frame count. `--root DIR` keeps the console's drives in DIR
between runs: with the cache drive kept, the large files are not copied
again and the level started about 320 frames after it was picked; with
the saves kept too, a later run went from the menus into the next level
without the first's opening. Delete DIR when done: it holds the game's
copies of your data. The executable is only read. The Windows image
builds the loader too since lane 7's round 324 (on main since the port's
pull request #2163), and goes on into the next level under Wine with it
("Measured with the whole game", tenth to twelfth rounds). `--xbe` serves
both programs: the link turns its path into one of Wine's for the Windows
one (lane 7's round 326).

The graphics device hands each presented frame to the window itself
(lane 4's call in `port/graphics/graphics_target.c`, `port_window_frame`:
the headless path's back buffer as it is, the Vulkan path's copy a frame
behind). `demo.py` builds in the tree itself. In a tree whose device
does not call the window (no `port_window_present` in `port/graphics`,
as on main before the port's pull request that brought the call) there
is nothing to show: `demo.py` refuses to run with one line, and its dry
run says "not runnable in this tree". The link needs no compile flag of
`demo.py`'s: the compiler layer gives the game's files `min` and `max`
(`port/compat/msvc.h`).

## Turning it on by hand

The window opens at the first frame the graphics device hands it (lane
4's call, on main with the port's pull request that brought it: "Requests"
below). For a run of lane 7's link:

    HALO2_PORT_WINDOW=1 HALO2_PORT_WINDOW_SCALE=2 HALO2_PORT_DRIVE_D=/path/to/copy \
        python3 port/link.py --compiler clang --run 600

| Setting | Meaning |
| --- | --- |
| `HALO2_PORT_WINDOW=1` | a window; anything else, or unset, none |
| `HALO2_PORT_WINDOW_SCALE=N` | the window is the frame's size times N, a whole number from 1 to 16 (default 1; lowered when the window would pass 8192 pixels); `auto`: the largest whole scale up to 16 whose window fits the display's free room ("The picture"; `demo.py`'s default) |
| `HALO2_PORT_WINDOW_MOUSE=S` | the mouse's sensitivity, 0 to 100 (default 1: 1,000 pixels a second is the right stick's end) |
| `HALO2_PORT_WINDOW_WALK=P` | how far the left stick's keys push it while the map's walk key (left shift by default) is held: the part of the stick's travel the game sees, above 0 and up to 1 (default 0.5, half way; 1: the end, as without the key). Another value gets one line and the half ("The map") |
| `HALO2_PORT_WINDOW_CAPTURE=0` | never capture the mouse (default: captured while the window has the focus) |
| `HALO2_PORT_WINDOW_MAP`, `HALO2_PORT_WINDOW_MAP_FILE` | the keyboard and mouse map (below) |
| `HALO2_PORT_WINDOW_PLAYER=first` | the keyboard and mouse belong to the first gamepad's player, whichever of the two came first: the game reads both from the first port. When that gamepad is pulled out the game asks for it, and a key answers. Default: the keyboard is a player of its own, in the lowest free port; the window opens before the game asks for its gamepads, so that is the first port, and the first gamepad is player two, whether it was plugged in before the start or later |
| `HALO2_PORT_WINDOW_KEY_SCRIPT=FILE` | for a run with nobody at the keyboard: a file of timed key and mouse steps that the window plays through its own map and port ("A scripted keyboard and mouse"); default none |
| `HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW=1` | that file is read on while the game runs: steps written to its end are played as they come (the same place) |
| `HALO2_PORT_WINDOW_CLOSE=now` | a window closed in a campaign level ends the game at once; default: the level is left first, which saves it ("Closed in a campaign level") |
| `HALO2_PORT_WINDOW_LIBRARY` | the window library's file in place of the default; on Windows `system` takes Windows's own calls |
| `HALO2_PORT_WINDOW_DRIVER` | the library's video driver (its own name for it); unset, `wayland` on a Wayland desktop with a library from version 2.30 on ("A player's first hour"), else the library picks one |
| `HALO2_PORT_WINDOW_COUNTS=N` | three lines on the standard error every N frames shown: frames, with the frames a second since the last line (before the first, since the window opened: the rate the game presents at), events, the game's reads of the window's port, and the window's own time since the last line ("The window's own cost"); then the last picture's size and place in the window's inside, whether the window is full screen, the full-screen switches, the frames shown again, the times full screen was put over its display again and the frames not drawn (the window hidden or minimised); then the frame itself: its number, the seconds since the window opened, its size, how many of its pixels are not black (a pixel whose blue, green and red are all 0 is black) and a checksum of its colours (the 32-bit FNV-1a sum of every pixel's blue, green and red in the order of the rows: two frames with the same sum are the same picture). The frame's line is worked out only when a line of counts is due, outside the window's own time (default none) |
| `HALO2_PORT_WINDOW_FULLSCREEN=1` | full screen from the first frame (F11 or Alt+Enter still switch; default: a window) |
| `HALO2_PORT_WINDOW_FULLSCREEN_KEY=K` | the key that switches full screen, a key's name as in the map (`f10`, `key70`, ...), or `none`; default `f11`. Alt+Enter switches whatever this is |
| `HALO2_PORT_WINDOW_FIT=whole` | the picture only at whole multiples of the frame (sharp pixels, wider bars); default `any`: as large as the window holds |
| `HALO2_PORT_WINDOW_ASPECT=W:H` | the shape the picture is shown at, two whole numbers from 1 to 100 (`16:9`, `4:3`); default the frame's own (square pixels). For frames meant for a wide screen ("The picture") |
| `HALO2_PORT_WINDOW_RENDERER` | how the window library's window draws ("Two ways to draw"): `auto` (default) the library's accelerated 2-D renderer, scaling on the graphics card, when the library makes one, else the window's surface; `accelerated` or `software` that renderer (else the surface, with one line); `surface` the window's surface, each pixel by the window's code (the only way before round 334). Windows's own calls ignore it |
| `HALO2_PORT_WINDOW_FILTER` | the picture's filter where it is not a whole multiple of the frame ("Sharp or smooth pixels"): `nearest` (default) each picture pixel the frame's nearest, so the frame's pixels come out in two sizes; `linear` blended from the four frame pixels round each picture pixel's centre (soft); `sharp` the frame first made larger by the largest whole factor that fits, then blended to the picture's size (sharp pixels of one size, blended only at their seams). Every way to draw takes it; another word gets one line and the nearest pixel |
| `HALO2_PORT_WINDOW_VSYNC=1` | each drawn frame waits for the display's refresh as it is handed over ("Waiting for the display's refresh"): only the library's 2-D renderer has the wait (the window's surface and Windows's own calls say so once and show the frames as they come); default `0`, no wait. Another word gets one line and no wait |
| `HALO2_PORT_WINDOW_THREAD` | Windows's own window calls only: `1` or unset, the window has a thread of its own, so the game goes on while the window is held by its title bar ("Held by its title bar"); `0`, the game's thread opens the window and takes its events, as before round 302 of the runtime's lane. Another word gets one line and the thread. (`wait` is for the window's own test: each taking of the events waits until that thread has taken what there is) |
| `HALO2_PORT_WINDOW_TITLE_RATE=1` | the game's frame rate in the window's title, once a second ("The frame rate in the title"): `Halo 2 (native port), 2.4 frames a second`; the opening line says so. Default `0`, the title alone (`demo.py` sets `1`; `--no-title-rate` sets `0`). Another word gets one line and no rate |
| `HALO2_PORT_WINDOW_STATE_FILE=FILE` | at the game's first frame the window writes its state to FILE, one line: `open: ` and the opening line's words, or `none: ` and why there is no window ("Whether the window opened"; `demo.py` sets it and reads it while the run goes). A file that cannot be written gets one line. Default none |

Without the library, or with no display to open a window on, one line
on the standard error says so (`port window: no window (...); the run
goes on without one`) and the run goes on as it does without the switch.
A player's run ends there instead, with a message that says why (since round
314 of lane 12; "No window to open" in the runtime's README). So does one whose
window nobody can see: with no display the library falls back to a driver that
draws into memory, and says that the window opened. A setting that asks for
such a driver (`SDL_VIDEODRIVER`, `HALO2_PORT_WINDOW_DRIVER`) has it.
When the window opens, one line gives its size, the library and its video
driver, the map and the gamepad port. With `HALO2_PORT_WINDOW_STATE_FILE`
the same words go to that file as well ("Whether the window opened").

## Whether the window opened

A player meets this before anything else: does a window come up at all?
The port is a 32-bit x86 program, so its window needs the 32-bit form of
the host's window library (the open-source SDL library, version 2:
`libSDL2-2.0.so.0` for 32-bit x86). Many 64-bit Linux desktops have only
the 64-bit form, and a 64-bit file cannot be loaded into a 32-bit program.
Before round 345 such a player waited through the build (some minutes),
then the game ran for up to an hour with no window and nothing in the
terminal: the window's one line on why goes to the game's standard error,
which the link keeps in its log, and `demo.py` printed it only after the
run had ended.

`demo.py` now tells the player at once, in two steps:

1. **Before the build** it looks for the library's 32-bit form as the
   system's loader would: in the folders of `LD_LIBRARY_PATH`, in the
   loader's cache (the list the system's `ldconfig -p` gives), then in the
   usual folders of 32-bit libraries (`/lib/i386-linux-gnu`,
   `/usr/lib/i386-linux-gnu`, `/lib32`, `/usr/lib32`, `/lib`, `/usr/lib`,
   `/usr/local/lib`); or it takes the file `HALO2_PORT_WINDOW_LIBRARY`
   names. It reads each file's header for its kind (32-bit x86, 64-bit x86,
   another machine's), so a 64-bit copy is passed over and named. With no
   32-bit copy it refuses to start, before anything is built (exit 2), and
   says what to install:

       demo.py: the window could not open in this run, so nothing was built or started: the window library libSDL2-2.0.so.0 is on this host only in another form (64-bit x86: /usr/lib/x86_64-linux-gnu/libSDL2-2.0.so.0), which the port, a 32-bit x86 program, cannot load.
       The port is a 32-bit x86 program, so it loads the 32-bit form of the window library (version 2 of the open-source SDL library). Install your system's 32-bit package of it:
         on Debian and Ubuntu: sudo dpkg --add-architecture i386; sudo apt update; sudo apt install libsdl2-2.0-0:i386
         on Fedora: sudo dnf install libSDL2-2.0.so.0 (a library's file name alone names its 32-bit package there)
         elsewhere: the 32-bit (i386 or i686) package of the SDL 2 library;
       or name a 32-bit copy of the library's file with HALO2_PORT_WINDOW_LIBRARY=/path/to/libSDL2-2.0.so.0.

   The dry run names the file it found (`the window library:
   /lib/i386-linux-gnu/libSDL2-2.0.so.0 (32-bit x86), loaded by the game
   at its first frame`), or says that a run would stop there.
2. **While the game runs** the window writes its state at the game's
   first frame to the file `HALO2_PORT_WINDOW_STATE_FILE` names
   (`window.c`, `port_window_state_write`): one line, `open: ` and the
   opening line's words, or `none: ` and the window's own words for why
   there is no window. `demo.py` names the file in the link's output
   folder (`build/port/window-demo/window-state.txt`), deletes an old
   one before the run, and reads it five times a second while the link
   goes. An open window is said at once (`demo.py: the window is open:
   1280 x 960 (scale 2, ...`), so the terminal shows that the build is
   over and the game has come up. A window that could not open is said
   at once too, and `demo.py` ends the run the way Ctrl+C does (the link
   then writes its report, which calls it an interrupt), since the game
   would go on with nothing to see. Last of all it says why and what to
   do (for a library that is not there or lacks a call, what to install;
   for no display, a terminal of the desktop session and the library's
   own driver setting; for a window the display refused, the library's
   own words) and ends with status 4. This catches what the first step
   cannot see: a 32-bit library that still does not load (a library it
   needs in turn is missing), a desktop session the library cannot reach,
   a display that refuses the window.

The line says what is wrong with a library that does not load (lane 1's
round 273): one that is there but needs another library that is not is
told with the loader's own words, which name that other one. (Before, the
line said that the window library itself was not there.) On Linux
`HALO2_PORT_WINDOW_LIBRARY=system`, Windows's own window calls, opens no
window, and the line says that the setting is for Windows alone.

In a run of the Windows program (the link's `--windows-run` after `--`)
the same file is read the same way since round 348: the link hands the
Windows program its path on Wine's drive (lane 7's round 339). Where the
link runs both programs, `demo.py` reads each window's state in its turn
and says whose it is ("The Windows program under Wine").

A game started from the file manager, on Linux, has nobody who reads any of
these lines, and with no window no way to end it. So where the runtime says
that nobody reads the standard error (`port_host_player_unread`, its lane's
round 311), the player gets the reason in a message window and the game ends
with status 4 (round 354 of lane 8; the part `loading` of `made-up`).

## Which graphics card draws

The port is a 32-bit x86 program, so it draws on a graphics card only
through the 32-bit form of the card's Vulkan driver. Many 64-bit desktops
have the driver in its 64-bit form alone, as with the window library
("Whether the window opened"), and then the port runs all the same, but
the processor draws every frame: through a software Vulkan driver where
the host has one in 32-bit form, else on the port's own software path, the
slowest. Before round 347 nothing told the player: the graphics device's
one line on it goes to the game's standard error, which the link keeps in
its log, and `demo.py` did not print it, so what a player saw was a game
that crawls.

`demo.py` now asks before the build. Only a 32-bit program can ask for
what the game will get, so it builds one (`host/vulkan_devices.c`, with
the port's clang command, into `build/port/window-check`; again only when
its source changes) and runs it in the run's own environment. The program
loads the host's Vulkan loader as the graphics device does and prints each
device's kind and name; it draws nothing and opens no window. The start's
lines (and the dry run's) then say:

- **What draws the game**: the device's name and what it is (a graphics
  card; one in the processor's package; a virtual machine's; a software
  driver: the processor draws), and the other devices there are.
- **With only a software driver, or no device at all**, what a player can
  do: the host's graphics cards as its kernel lists them (the maker and
  the kernel driver), the Vulkan drivers the host has in their 64-bit form
  alone (from the drivers' manifests the loader reads and each library's
  header), and the 32-bit packages to install for that maker's card
  (NVIDIA's by the installed driver's number). On a host with no such card
  it says there is nothing to install. The run goes on.
- **With two cards** (a laptop's: one in the processor's package and one
  of its own). The graphics device takes the first that is not a software
  one, which may be the slower. Where a card of its own comes later in the
  loader's list, `demo.py` names it for the run
  (`HALO2_PORT_VULKAN_DEVICE`) and says so. When the second card is an
  NVIDIA one whose driver is here in its 64-bit form alone, it says what
  to install to have the game draw on it.

`--card NAME`, or `HALO2_PORT_VULKAN_DEVICE` in the environment, names
the device by a part of its name. With a name no device has, the game
would fall back to its software path without a word at the terminal, so
`demo.py` refuses the run before the build (exit 2) and lists the devices
there are. `demo.py --cards` prints the list, marks the device a run would
take, and stops (exit 1 when there is none). When the devices cannot be
listed (a driver that faults or does not answer in 30 s, no program built)
the line says why and the run goes on. After the run `demo.py` prints the
graphics device's own line from the log, on what in fact drew the game,
and when it says the Vulkan backend turned itself off, what that means.

The rule for the device is a copy of the graphics device's
(`port/graphics/graphics_vulkan.c`, `port_vulkan_pick`); `test.py` checks
that the words it was copied from are still there. The check is of the
Linux program: the Windows program asks its own system's loader, and the
start's lines say so. On a Windows PC the start file of `demo.py
--windows-folder` tells the player ("On a Windows PC").

**Measured with the whole game (round 347)**, the Linux image in a
scratch tree, the dummy driver, UTC 04:26 to 04:35 on 2026-12-21, load 30
to 37 from other work:

| The host's Vulkan devices | `demo.py`'s word before the build | The game's own |
| --- | --- | --- |
| made up (a stand-in loader): a card in the processor's package, a card of its own, a software one | the card of its own, named for the run; the game's own choice would be the first | asked for a device on the card of its own |
| the same, `--card Graphics` | the card in the processor's package, by the name asked for | asked for a device on that card |
| this host's own (100 s) | llvmpipe, a software driver; no graphics card of a known maker here, nothing to install | `Vulkan backend on (llvmpipe ...)`; 1,100 frames, 16.0 a second over the last 100 |

The stand-in loader refuses the device in the end (it draws nothing), so
those two runs then drew on the software path, and `demo.py` said so after
them. No host here has a graphics card, so a run on a real card and the
install lines are for a person (checklist, item 21).

## Kept between runs

A player plays over many sittings: closes the window and comes back
another day. Until round 346 every `demo.py` run started from a blank
console: the link gave the console's writable drives (the runtime's
`HALO2_PORT_ROOT`: the game's cache partitions, the player's profile and
settings, saved games) a fresh folder of the run's own and emptied it
after the run. So every start made the player create a profile again,
lost the settings and the campaign's progress, and had the game copy its
cache from the data again before and while the menus played (below: 435
to 562 MB written in the game's first 165 s, on this busy host).

`demo.py` now keeps the drives between runs in `build/port/window-drives`
(the link's `--port-root` with `--keep-run-files`):

- `--root DIR` keeps them in DIR instead; `--fresh` starts a blank console
  in the link's own run folder and empties it after the run (as every run
  did before); the two together are refused.
- While a run goes, `demo.py` holds the system's advisory lock on the
  folder itself, so a second `demo.py` on the same folder at the same time
  (two runs would write the same files) is refused before anything is
  built: exit 2, with what to do (wait, `--root`, `--fresh`). Since round
  348 a run is refused the same way while a game still runs on the folder
  with no `demo.py` holding it: one whose `demo.py` was killed, one started
  through the link alone with `--port-root`, or a Windows program under
  Wine that no interrupt reached. It is found by its settings and the
  image it runs, and the line names its process.
- The start's lines (and the dry run) say what the folder holds, and so
  does a line after the run: `demo.py: the console's drives, kept for the
  next run in build/port/window-drives: 4 drives, 21 files: 822.0 MB on
  disk (1.4 GB in size; the game's cache partitions are sparse)`. The
  dry run also says when another run holds the folder now.
- A run of the Windows program (the link's `--windows-run` after `--`)
  uses the same folder since round 348 (lane 7's round 340 gave the link's
  Windows run `--port-root` and `--keep-run-files`); a run of both
  programs, one after the other, too. Measured below.
- To start again from nothing, delete the folder (or run once with
  `--fresh`, which leaves it as it is).

**What the game keeps, and when.** The game writes its global
preferences (each gamepad's last profile, and the record of which maps
its cache's slots hold) only once a main-menu item has been chosen (lane
14's round 264, `port/online/README.md`, "When the game writes its
preferences"). A run that ends at the title or the main menu leaves the
preferences the game wrote at its start, and the next start copies the
cache again (run B below). A player who chose anything (the campaign) in
a run starts the next one with the cache, the profile and the settings
in place (run D).

**Measured with the whole game (round 346).** Four runs of `demo.py` on
the Linux image (the dummy driver, the Vulkan path, scale 1, no sound),
in a scratch tree, at a load of 20 to 90 from other work on this host,
the game's own reads and writes counted once a second from the system's
account of its process (bytes to and from the disk), and the kept
folder's size on disk:

| Run | The drives at its start | Input | The game's first 165 s: written, read | After the run |
| --- | --- | --- | --- | --- |
| A | blank (the kept folder, new) | none: the title and its attract | 562 MB, 604 MB (the cache copied from the data; its writing over 205 s into the game) | 4 drives, 18 files, 644 MB on disk |
| B | A's | none | 352 MB, 395 MB: the same files made again (their times new), the cache copied again | not counted (the folder was deleted under the run by mistake, 200 s into it; everything above is from before) |
| C | blank | the window's key script, round 344's timed presses into the first level (a main-menu item chosen on the way), with the player's executable read in place | 435 MB, 482 MB | 4 drives, 21 files (3 on drive u: the profile), 822 MB on disk; 910 MB written and 1.1 GB read in the run |
| D | C's | the same key script | **0 MB**, 60 MB: no file of drives z and u (the cache, the profile) written; the game wrote only to drive n, from the level on (about 0.5 MB a second, as C did in the level) | the same 21 files, 944 MB on disk; 229 MB written and 321 MB read in the run |

In run D the same timed presses showed the level's opening (the
letterboxed picture) 157 s after the window opened, against 243 s in run
C, and the level's full picture from 191 s, against 458 s. The presses
are timed from the window's opening, and with a kept profile the title
takes it with no name screen, so they land on other screens in run D
(some may have cut the opening short): the difference is not the start's
time alone. What the counts show is that run D spent nothing on the copy
that took run C's first minutes, and kept its profile (no file of drive
u written).

**The Windows program on kept drives (round 348).** Two runs of the
Windows program under Wine, 300 s each, on a desktop of Wine's own with no
display (`demo.py --driver dummy --scale 1 --xbe FILE -- --windows
--windows-library msvcrt --windows-run 300 --windows-desktop`), the same
key script as runs C and D, in a scratch tree; UTC 21:52 to 22:06 on
2026-12-21, load 17 to 144 from other work:

| Run | The drives at its start | The game's first 165 s: written, read by its calls | The whole 300 s | After the run |
| --- | --- | --- | --- | --- |
| E | blank | 427 MB, 500 MB | 810 MB, 959 MB | 4 drives, 21 files, 772 MB on disk |
| F | E's | **4.6 MB**, 99 MB | 31 MB, 189 MB | the same 21 files, 781 MB on disk; no file of drives z and u (the cache, the profile) written, 3 of drive n's |

So the Windows program keeps its console as the Linux one does (run D). The
reading is counted by the program's calls, not from the disk as in the
table above: this host still held the data in memory.

## On a Windows PC

    python3 port/window/demo.py --windows-folder DIR

builds the port's Windows program on Linux (lane 7's link, optimised
unless `--unoptimised` is given, a few minutes from nothing, with the
tools `port/link/README.md` lists
under "On Windows") and puts it in DIR with four more files:

| File | What it is |
| --- | --- |
| `image-msvcrt.exe` | the game as a Windows program, built from the game's source and `port/`; it needs only what every Windows has |
| `play.cmd` | the start file: starts the game in its window |
| `how-to-play.txt` | the guide: the data, the drives, the picture, the sound, the controls, how to leave |
| `check-pc.exe` | started first: what this PC lacks for the game (`port/README.md`, "What only a Windows PC can show") |
| `by-hand.txt` | what to look at by eye, a line for each |

Copy DIR to the PC. There, drag the folder that holds the game's own
`maps` folder (your copy of the game's data) onto `play.cmd`; or put
these files beside the `maps` folder and start `play.cmd` with a double
click; or `play.cmd C:\path\to\copy` in a command prompt. DIR holds none of
the game's data. Every game, a campaign level or one on a split screen, also
needs your copy of the game's executable as `default.xbe` beside the `maps`
folder, which the port only reads.

Before round 348 a player on Windows had to copy the program out of the
link's folder and set the window, the picture, the graphics and the data
by hand in a command prompt, and nothing there said that the window is
off by default or what drew the game. `play.cmd`:

- sets what `demo.py` sets for a run here: the window on at the largest
  scale that fits, the frame rate in its title, the Vulkan drawing, and
  the options given beside `--windows-folder` (`--scale`, `--fullscreen`,
  `--renderer`, `--filter`, `--vsync`, `--mouse`, `--walk`, `--card`,
  `--graphics software`, `--sound`, ...). Each is set only where the PC's
  environment has none, so `set HALO2_PORT_WINDOW_FULLSCREEN=1` before it
  counts. The sound is off unless `--sound` was given, as everywhere.
- keeps the console's drives in `drives` beside itself (the profile, the
  settings, the saved games, the game's cache: up to about 1.5 GB), so
  they are there at the next start; delete `drives` to start from nothing.
- says before the game when the PC has no Vulkan loader for 32-bit
  programs, so no graphics card can draw the game, and what brings it (the
  card's current driver). After the game it prints what the window said
  when it opened, what the game found wrong with the copy of its data
  (nothing when that is whole; since lane 7's round 347), the graphics
  device's own line on what drew the game
  (and, when the Vulkan drawing turned itself off, what that means), and
  how the game ended: by itself, by the window's close or Ctrl+C, at a
  fault, with the missing start-up values named when that is why, or with
  another status, which it names.
- keeps the game's words in `log.txt` (and `output.txt`) beside itself, and
  those of the game before in `log-before.txt` (lane 12's round 310): a player
  whose game crashed starts it again first and looks for the reason afterwards.
  A start that ended at its look at the folder does not take that log's place.
  After an end that was not the player's it says which file to send, after the
  cause where it knows one: a missing `default.xbe` is put right, not sent.
- tells the game's window from its own text window, whose closing ends the
  game at once, and says that a game is left by the last line of its own menu
  first (lane 7's round 354).
- says, where the log has it, that the game's music was silent since this
  Windows has no decoder for it, and what brings one; and that the game cannot
  run on this PC, with the game's own line on why (a fixed place in memory that
  no start could get).
- refuses to start a second game on the same folder while one runs there
  (that game's log, which it holds open, cannot be opened again); the
  running game and its files are left alone.
- has the game's program look at the data's folder before the game starts
  (lane 7's round 349), prints what is wrong with it and waits for a key,
  so a player can close the window and put it right, or go on without what
  is missing; it says the same again after the game. The maps folder
  itself, given instead of the folder it is in, is refused with the reason.
- takes a folder with any name (round 307, in the start file with lane 7's
  round 351; see below).

**Names the command interpreter reads.** A folder dropped on `play.cmd`
arrives in quotation marks only when its name has a space. Without them the
interpreter reads `&`, `^`, `,`, `;` and `=` in the name itself: a folder
`Halo&2` arrived as `Halo`, and Windows was asked to start a program `2`.
`play.cmd` therefore takes the name out of the line it was started with,
which has it whole, and ends its text window's interpreter at its end, so
nothing behind the sign is started. `test.py --wine` drops 15 names on it:
with `&`, `%`, `^`, `!`, `(`, `)`, `,`, `;`, `=`, `'`, a space at the
front and in the middle, two signs together, other letters and more than 240
letters. Typed at a prompt such a name needs quotation marks, and the
refusal says so. A name longer than about 250 letters goes to the program
as it is, since the interpreter's own calls end there and the program's do
not (331 letters were read right). A drive's root (`Z:\`) is read right
too. Not reached: a share of another PC (no such share here; its name
arrives whole), and one fault that is the interpreter's own: when
`play.cmd` itself lies in a folder whose name has a variable's name between
two percent signs, Windows cannot start it.

**How long a start takes** (round 307; the whole game under Wine, no
display, the processor drawing with four threads, machine load 104 to 119,
each run alone; seconds from the drop on `play.cmd`):

| C library | Drives | "The game starts" | The window opens | The first picture |
| --- | --- | --- | --- | --- |
| `msvcrt` | none yet | 5.1 | 6.7 | 7.7 |
| `msvcrt` | kept from a start | 4.5 | 6.2 | 7.1 |
| `ucrtbase` | none yet | 4.3 | 5.5 | 6.4 |
| `ucrtbase` | kept from a start | 2.8 | 3.6 | 4.5 |

Most of it is the look at the data's folder. The program itself takes 0.8
to 1.7 s to its window, with or without a cache from an earlier start. The
player sees a line that says the files are being looked at, the lines of
`play.cmd`, a black window for about a second, the game's loading picture,
the title after about 20 to 26 s and its "press start" line after about 37
s (a graphics card should be faster at the last two). These were one run
each, with the game's files probably in the machine's memory already; from
a slow disk the look at the files can take longer.

`--windows-folder` makes the folder and stops; it starts nothing. Its dry
run prints the settings and the link's command. It refuses what means
nothing there (`--data`, `--xbe`, `--driver`, `--map-file`, `--root`,
`--fresh`, a Linux sound output, a run after `--`), leaves the folder's
other files alone, and puts nothing in it when the link fails.

Tested by Wine's own command interpreter (`test.py --wine`, "play") and
with the whole game under Wine ("Measured with the whole game",
twenty-seventh round), **not on Windows**: this host has none (checklist,
"Windows").

## The Windows program under Wine

For the port's developers: `demo.py` runs the Windows program under Wine
when the link's `--windows --windows-run SECONDS` is given after `--`
(with `--windows-desktop`, on a desktop of Wine's own with no display).
Since round 348 the Linux program is then built and not run, unless
`--seconds N` asks for it: it runs after the Windows one, on the same
drives. (Before, the Linux program followed for an hour unless `--seconds`
said less.) With the Windows program alone `demo.py` asks for neither the
host's window library nor its graphics devices, since it uses neither.

The window's state is read while it runs, as for the Linux program:
`demo.py: the Windows program's window is open: ...`, and a window that
could not open ends the run ("Whether the window opened"). Ctrl+C goes to
the link and the Windows program, which are in one session, as lane 7's
link expects; the program ends by its own Ctrl+C handler. On a desktop of
Wine's own no interrupt reaches the program (Wine starts it in a session
of its own, and nothing here stops a Wine process): the link waits 30 s
for it and writes its report, and the program goes on to its time limit.
`demo.py` then says that the game still runs on the kept drives, and
refuses a new run on them until it has ended.

## What it does

- **Frames.** Each presented frame (the device's linear 32-bit colour
  formats, 0x12 and 0x1e: blue, green, red and a fourth byte, the form
  the frame file is written from) is copied into the window, each pixel
  N x N at the window's first size, fitted into any other ("The
  picture"), and shown. A frame of another size resizes the window
  while it still has the size the frames gave it. With the window
  library the frame goes at its own size into a texture of the library's
  2-D renderer, which the graphics card scales into the window (where
  the library makes an accelerated renderer; "Two ways to draw"), or
  each pixel is written into the library's own pixel surface of the
  window (its 32-bit formats directly, any other through the library's
  conversion), which needs no graphics device; the picture's filter
  (`HALO2_PORT_WINDOW_FILTER`) is the renderer's scaling or the window's
  own drawing ("Sharp or smooth pixels"); the frame's pace is the
  device's (the game's own frame interval): by default nothing waits
  for the display's refresh (`HALO2_PORT_WINDOW_VSYNC=1` has the
  renderer wait for it: "Waiting for the display's refresh").
- **Hidden or minimised.** While the window is minimised (or hidden) it
  draws nothing: none of it is seen, and the drawing's work (in full
  screen on the surface, 8 MB a frame at 1920 x 1080) is saved. Its
  events are still answered at each frame, so the window comes back at
  the player's click, and the first frame after it comes back is drawn
  whole. Such frames are not counted as shown; the counts' picture line
  and `port_window_read_status` (`undrawn`) count them as not drawn (also
  a drawing that failed). The library's window tells it by its flags,
  Windows's own window by its inside's empty size (as before).
- **The frame rate in the title** (`HALO2_PORT_WINDOW_TITLE_RATE=1`,
  which `demo.py` sets): once a second the title gives the game's frames
  a second since the last change, the hidden window's frames too ("The
  frame rate in the title").
- **The keyboard and mouse as a gamepad.** When the window opens it plugs
  one gamepad into the lowest free port (`port_gamepad_claim`,
  `port/runtime/host_input.h`) and fills it from the keyboard and mouse
  (`port_gamepad_set_state`): just before each of the game's reads of
  that port (the runtime's call before a read of one port,
  `port_gamepad_port_calls`, given the window's port alone; on the
  presenting thread the waiting events are taken first), and after each
  frame's events. The window opens before the game asks for its gamepads,
  so the lowest free port is the first one: the keyboard is player one,
  and the first gamepad plugged into the computer is player two, whether
  it was there before the start or comes later (seen in the whole game in
  round 353). A gamepad of the runtime's own backends (Linux event
  devices, Windows's gamepad library, the scripted gamepad) keeps its own
  port beside it, and its backend keeps its own call before a read; a
  gamepad script keeps the first port ("A gamepad script beside the
  window").
- **Focus and capture.** While the window has the focus the mouse is
  captured (hidden, held in the window, its motion relative); when the
  focus goes it is let go, and every key and button reads as up (a key
  let go in another window never comes back up here). A click in the
  focused window asks for the capture again. The mouse counts only while
  the window has the focus (lane 1's round 273): the pointer merely
  crossing the window while the player is in another program no longer
  turns the view, and its wheel and buttons there press nothing. What a
  key script does counts always ("A scripted keyboard and mouse").
- **Closing the window** ends the run the way Ctrl+C does, through the
  runtime's own call for it (`port_host_interrupt`,
  `port/runtime/host_faults.h`): on Linux the interrupt signal with its
  default action (an ignored signal is set back to the default first;
  the port sets no handler for it; the process ends by the signal and
  runs no exit-time function), on Windows the start-up's own way for
  Ctrl+C (a thread of the program's own calls `exit` with the status the
  system's Ctrl+C gives, 0xC000013A). One line of the window's says so
  first, and the runtime's own line after it. The library's own handlers of the interrupt and
  termination signals are turned off before it starts, so Ctrl+C and the
  port's own signals (lane 7's time limit) keep their meaning, and a
  handler the program sets for the interrupt (lane 7's Linux start-up
  has none yet) stays its own: the close then runs that handler, as
  Ctrl+C would, and the run ends by that handler's way.
- **The window done with at the close** (since round 339). The program
  may go on for a while after the close: on Windows the exit-time
  functions run (the sound's output drains and closes, the gamepads'
  motors stop) while the game's threads go on, and on Linux a handler of
  the program's own runs instead of the signal's default. So, before it
  ends the run, the close lets the mouse go (the capture ends: the
  pointer is shown and free again), hides the window at once (it leaves
  the display, rather than standing there unanswered until the process
  ends), and leaves its gamepad plugged in with nothing held: every key,
  button, wheel notch and the mouse's motion let go, and the state
  handed to the runtime at once, so the game sees no gamepad go and
  nothing pressed. After the close no frame is shown or counted, no
  event is taken (the keys, buttons, focus and full-screen key that
  come in the same turn of the queue after it change nothing), and the
  title is not set again; a second close does nothing.
  `port_window_read_status` says the window was hidden
  (`hidden_at_close`).
- **The display kept on and sharp.** While the window is open the
  display does not go to its screen saver or sleep for want of the
  user's input (a gamepad's does not count as the user's there): the
  library keeps the screen saver off while its video is started (its
  own default; `SDL_VIDEO_ALLOW_SCREENSAVER=1` turns it round), and on
  Windows the system's own backend sets the execution state of the
  thread that opened the window (from now on, the display required). On Windows the
  process is marked aware of the display's density when the window opens
  (the system's own backend by the system's call, the library by its
  density setting), so on a display scaled to 125 % or more the window's
  sizes are the display's own pixels and the system does not enlarge and
  soften the picture; `HALO2_PORT_WINDOW_SCALE=auto` then counts the
  display's own pixels too. Since round 301 of the runtime's lane it is
  aware of each display's own density where the system can be (Windows 10
  from 2017 on).
- **What a real Windows PC does** and Wine does not show (round 301 of the
  runtime's lane; Windows's own window calls):
  - *Displays.* A window moved to a display of another density takes the
    place the system suggests, which keeps its size to the eye. When the
    display of a full-screen window is unplugged, the way back puts the
    window in the middle of a display that is there.
  - *Keys.* A key with no scan code (a keyboard on the screen, a remote
    desktop) is known by its virtual key. Pause and Num Lock, which share a
    code, are told apart, and the key between the left shift and Z of
    European keyboards is `key100` in a map. The left control key the
    system makes up before the right alt key of many layouts is left out.
    Of two shift keys held at once, the first let go is noticed, though
    the system sends no message for it.
  - *The mouse.* A mouse that reports places and not motion (a remote
    desktop, a virtual machine) turns the view by the way between them.
    The parts of a notch that a fine wheel gives add up. A button let go
    outside the window is not lost.
  - *The pointer.* When another program takes the pointer's hold off, it
    is put back within about a second. A window made active by its title
    bar leaves the pointer to the player until the button is up. A window
    with no inside (minimised, or made so small that only its frame is
    left) leaves the pointer free, so that the player can reach the frame
    and make it larger again; it was held in no room at all (lane 1's
    round 273).
  - *The title bar, a border or the system menu held* no longer stops the
    game ("Held by its title bar").
  - *Answering.* The system's queue is asked at least once a second even
    when it says it is empty, and the system is asked to put no "not
    responding" picture over the window while a level loads. The screen
    saver and the display's rest are refused. The input method editor is
    off for the window's thread.
  - *The end of the session* (a shutdown, a log off) closes the window as
    the player's close does, and the answer to the system waits up to 4 s
    for the program's exit-time functions.
- **A renderer that fails for a while** (with the window library, on both
  hosts; the same round). A graphics card's device is lost while the
  screen is locked or after the PC slept. The frames the renderer fails
  are left out (counted as not drawn) and the next one is tried. Only one
  that fails for three seconds while the window has the focus is given up
  for the window's surface, as every failure was before. A renderer that
  can no longer tell its size fails like any other (lane 1's round 273; it
  left the window without a picture for good, with nothing said).
- **A window library of the wrong kind.** When `SDL2.dll` is there but is
  no library a 32-bit program can load (the 64-bit file of the same
  name), one line says so, and Windows's own window calls open the window.

The library's video part only is started: its joystick and game
controller parts stay off, so a real gamepad is read once, by the
runtime; its text input (on by default on a desktop) is turned off, as
the map reads keys by position. The window answers its events at each
frame the device presents, so a stretch with no frame (none is known
yet: the loading screens present frames too) would leave it unanswered.
With Windows's own window calls a thread of the window's own answers them
as they come ("Held by its title bar").

## A gamepad script beside the window

The runtime's scripted gamepad (`HALO2_PORT_GAMEPAD_SCRIPT`,
`port/runtime/gamepad_script.c`; `port/link.py --press` writes such a
script for a run) plugs into the first port (port 0) at the game's input
start and replays its presses there. In a whole-game run the game's
first frame comes before its input start, so the window, which plugs its
gamepad in at the first frame, took port 0 first; the script's own
plug-in then found the port plugged and wrote its presses into it, and
the window's state, given after every frame and before every read,
covered them at once. A window run with a script never left the title
menus (found by the graphics lane, round 350).

Now, when a script is set and its file can be read (the script's own
test: a file that cannot be read plugs nothing in), the window plugs
port 0 in for the script as it opens and takes the lowest free port
after it (port 1 with nothing else plugged in). The script's plug-in
later finds port 0 plugged and keeps it; the game sees both gamepads come
at its first look at the ports, and none go. The opening line says so
("... as a gamepad in port 1 (port 0 left to the gamepad script)"), and
`port_window_read_status` gives the port in `script_port` (-1 with no
script). With a script whose file cannot be read the window takes port 0
as before. The ports are the same when the game's input starts before
the first frame (the script plugged in first). The link's own scripted
pad (`HALO2_PORT_LINK_PAD`, `port/link/pad.c`) takes the lowest free port
itself and needs nothing of this. The window asks the runtime's
`port_gamepad_script_port` (`port/runtime/host_input.h`, lane 12's round
281) for the script's port, so the rule is kept in one place, the
runtime's.

Tested by `script`, `script-first` and `script-missing` (Linux, the
runtime's own script running beside the window) and by `script` under
Wine (the script's file named by its Windows path, as `port/link.py`'s
Windows runs name it); the whole game in "Measured with the whole game".

## A scripted keyboard and mouse

For a run with nobody at the keyboard (a headless run, a test) whose
input must still come the keyboard's way, `HALO2_PORT_WINDOW_KEY_SCRIPT`
names a plain-text file of timed key and mouse steps (round 343). It has
the form of the runtime's gamepad script (`port/runtime/README.md`, "A
scripted gamepad") with the map's key and mouse names in the buttons'
place, and the window plays it into itself: each step goes through the
calls a backend makes for a real key, button, motion or wheel notch, so
the map, the taps, the mouse's speed and the window's own port are all
in the path, on every backend. (The gamepad script writes the gamepad's
state straight into the runtime and passes the window by.) One step a
line; `#` starts a comment:

    # seconds after the window opened
    30    press escape 8        # down at 30 s, up 8 s later (default 0.5)
    +25   press enter           # 25 s after the step before
    100   down w                # held from 100 s
    105   up w
    110   tap down              # down and up at once: one read of the game's
    +2r   tap down              # 2 of the game's reads after the step before
    600r  press space 4r        # after the 600th read, down for exactly 4 reads
    120   mouse 400 0           # the mouse moving right at 400 pixels a second
    125   mouse 0 -300          # now up at 300 (x right, y down), until told again
    130   mouse 0 0
    135   wheel up              # a notch of the wheel (wheel down: the other way)
    140   release               # every key and button up, the mouse still
    150   close                 # the window closed, as by its title bar

- **Names** are the map's: the keys (`w`, `space`, `escape`, `up`,
  `lctrl`, `f11`, `key57`, ...) and the mouse's buttons (`mouseleft`,
  `mousemiddle`, `mouseright`, `mouse4`, `mouse5`).
- **Times** are seconds after the window opened, or after the step
  before with a `+`. With an `r` after a whole number they count the
  game's reads of the window's port: `600r` is made just before the read
  that follows the 600th, so that read sees it first; `+3r` is three
  reads after the step before. A hold takes either (`press space 4r` is
  down for exactly four reads).
- **Order.** The steps are made in the file's order, each when its time
  has come and the step before it is made. (The gamepad script sorts its
  steps by time; a press's release is not a step here, so presses may
  overlap.)
- **A tap** is the key down and up within one taking of the events,
  which the window's own tap rule ("The map") shows to exactly one read.
  A tap waits until the tap before it has been read and let go (two
  reads), so two taps are two presses.
- **The mouse** moves at the speed given until the next `mouse` step:
  the script adds its motion at each taking of the events, parts of a
  pixel too, and up to the very instant the window samples the speed
  at, so the window measures the script's own speed at every read, the
  first and the last of a motion too, however busy the host is. (The
  first form took the script's time and the sample's time apart: the
  last read of a motion came out a little low, 5 and 8 in 14941 in the
  Linux runs and, once, 522 in the Windows program on a host at load
  42, which failed the comparison below. With the one instant, 48 copies of the
  test at once gave the same 20883 and 14941 at every read of every
  copy.)
- **Where the steps are made:** on the presenting thread, at each taking
  of the window's events (a frame's, a read's, an answer's), after the
  backend's own events. After the player's close nothing more is made.
- **What it writes:** a line when the file is read (`port window: key
  script: 71 steps read, 0 lines left out`), a line for each line it
  cannot read with the reason (the line is left out), a line for each
  step as it is made and for each press's release (`port window: key
  script: 30.00 s (line 3, read 149): escape down`), and one when the
  last step is made. A file that cannot be read is said once and the
  window opens as without one. `port_window_read_status` gives the steps
  read, made and left out (`key_script_steps`, `key_script_made`,
  `key_script_refused`).

**A script written while the game runs** (round 355).
`HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW=1` keeps the file open and looks for
new lines twenty times a second, so a program that watches the game can
press the next key when the screen it waits for is there. A line counts once
its end is written. The steps made are forgotten, so the 2,048 a script may
hold are those still to come; "the last step is made" is not said, since
there may always be another. `port/longrun/trouble.py` closes the window
that way on every screen of the game.

The setting passes through `demo.py` and the link's run from the
environment, and works in the Windows image (the file named by a path
the Windows program can open).

**The same answers as the gamepad script.** The `keys` test runs the
runtime's scripted gamepad in port 0 and the window's scripted keyboard
and mouse in port 1 with the same 54 steps on the game's reads: every
button of the gamepad through the default map's key for it, the pad's
four directions as taps, both ends of every stick axis, both triggers at
once, A while the left stick is up, and (round 344) the walk key: left
shift held while W, A, S and D go round the left stick, which the
gamepad script's twin gives as the stick at 0.637318 of its range on
each axis (20883 of 32767: the game's dead zone of 9000 and half the
travel past it), left shift let go with D still down (the stick's end)
and pressed again (half way again). Each of the 140 reads of the two
ports gave the game the same state, on both of the library's drivers.
The one difference allowed for: a stick's low end is -32768 from a key
and -32767 from the gamepad script. The game's own dead zone
(`unknown_1248b0.cpp`) takes -32768 as the axis's end, so the key gives
the game its full -32768 where the gamepad script's value comes out at
-32766. Then the steps a gamepad script has no twin for:

| Step | The game reads |
| --- | --- |
| the mouse at 500 pixels a second to the right, 10 reads | the right stick's x at 20883 (the dead zone's 9000 and half the travel past it), which the game's dead zone makes half the stick's travel |
| the mouse at 250 pixels a second up | the right stick's y at 14941, a quarter of the travel |
| a notch of the wheel up, one down | Y for two reads each |
| Enter, Backspace, R, C, Z (the map's second keys) | A, B, X, the left stick pressed, the right stick pressed, two reads each |
| a press timed and held in seconds | B, about 0.2 s of reads |

Under Wine the Windows program runs the same key script through the
system's own calls, and its reads give the same states as the Linux
program's, read for read ("Tests"): 201 reads up to the last step timed
on the reads (179 before the walk key's steps), every one the same on
the two hosts and on both of the library's drivers, the mouse's measured
speed and the walk key's half way too. (The mouse's speed may begin or end
one read earlier or later there: on a busy host the window's own thread has
the motion ready before the read it was scripted for, in 6 of 45 runs at a
load of 90. The keys and buttons may not.)

**In the whole game** (round 343, "Measured with the whole game",
twenty-second round): with no gamepad script and no gamepad, a key
script alone took the game from the title into the first level with the
ten presses the gamepad timeline uses, as Escape (start) and Enter or
space (A). The run's frames show the same screens at the same rows as
the run beside it that pressed the gamepad's buttons (the same count of
pixels not black at each of rows 300 to 1,400), and the level's own
picture from the same row. In the level the script then held every
control in turn for 14 s while the link read the game's own input state
(the game's gamepad record after its dead zone: `g_4e61b8`) every 5 s:

| Held | The game's own state showed |
| --- | --- |
| W with I, S with K, A with J, D with L | the left and the right stick together at each end in turn: up (32767), down (-32768), left (-32768), right (32767) |
| the mouse at 400 pixels a second right, then 300 up | the right stick's x at 13105 of 32767 (0.400 of its travel), then its y at 9829 (0.300) |
| both mouse buttons | both triggers at 255 |
| E with 1; G with F; space with Q | X and Y; black and white; A and B, at 255 |
| left Control with the middle button; C with Z | both stick presses, counted as held frame after frame |
| up with left, down with right | the pad's up and left, then down and right |
| Tab; R | back; X |
| Escape | start, and the game's time stood still (the pause menu: the same tick at three readings 5 s apart, and one still picture) |
| Backspace | B, and the game's time went on again (the pause menu closed) |

The picture changed with the first key held (until then every row of the
level had one black pixel; from the first key none), so the keys moved
the view, and the gamepad run beside it, which pressed nothing in the
level, kept its picture to the end.

Round 344 ran the whole game by the keyboard once more for the walk key
("Measured with the whole game", twenty-third round): in the first
level, W, A, S and D with left shift held gave the game's own state the
left stick at 16382 of 32767, half its range, on each axis and both at
once; with left shift up again, 32767.

**No gap was found in the default map:** every control the menu and
level scripts of this tree press (all sixteen buttons, both sticks) has
a key, and reaches the game as the gamepad script's press does. What a
key could not give in round 343 was a stick pushed part of the way: the
left stick was always at its end from W, A, S, D (two keys held are the
corner, both axes at their ends), while the right stick has part pushes
from the mouse's speed. Round 344 closed that with the walk key ("The
map"): left shift held makes W, A, S, D push the left stick half way,
or the part `HALO2_PORT_WINDOW_WALK` names.

## The picture: resizing and full screen

The window opens at the frame's size times `HALO2_PORT_WINDOW_SCALE`
(with `HALO2_PORT_WINDOW_ASPECT`, the frame's height times the scale and
the shape's width). With `HALO2_PORT_WINDOW_SCALE=auto` the scale is the
largest whole one up to 16 whose window fits the display's free room, 1
when none does or the room is not known; the opening line says which.
The free room is the largest inside a window can have there: with the
window library, the first display's usable area (the desktop less its
panels, the library's own figure) less 16 x 64 pixels left for the
window's frame, which the library tells only once the window is there;
with Windows's own calls, the main display's work area (the desktop
less the task bar) less the window's frame, the window then centred in
the work area. A number is taken as asked: a window larger than the
display is the window system's to cut down (Wine's desktop gives a
1280 x 960 window a 1028 x 746 inside), and the picture is then fitted
to what it got. The scale chosen stays for the run: a frame of another
size later gets a window of its size times the same scale. The player
may then resize it by its edges (or
maximise it), and switch full screen with F11 (`HALO2_PORT_WINDOW_FULLSCREEN_KEY`)
or Alt+Enter; `HALO2_PORT_WINDOW_FULLSCREEN=1` starts in full screen.
Full screen is the whole display the window is on in the desktop's own
mode (the display's mode is never changed), kept over the display's own
size ("Full screen and the display's size"); leaving it gives the window
its size and place back. With Windows's own calls a window that was
maximised is maximised again, and its restore button still gives the size
and place from before (lane 1's round 273; on Linux the window library and
the desktop see to it). The full-screen keys are the window's own: they
never reach the game, nor does Enter while an Alt key is held.

In a window of any size the frame keeps its shape. The rule (the tests
work it out again from these words):

- The shape is the frame's own, width : height (square pixels), or the
  one `HALO2_PORT_WINDOW_ASPECT=W:H` names.
- The picture is as large as the window's inside holds at that shape:
  when the inside is narrower than the shape (inside width x shape height
  <= inside height x shape width), the picture is the inside's width and
  that width x shape height / shape width high (to the nearest pixel,
  halves up), with bars above and below; otherwise the inside's height
  and the matching width, with bars at the sides. With
  `HALO2_PORT_WINDOW_FIT=whole`, the picture is the frame's height times
  the largest whole factor whose picture fits (and the matching width),
  when one does; a window smaller than the frame falls back to the rule
  above.
- The picture is centred: half the spare width (rounded down) to its
  left, half the spare height above it; the rest of the inside is black.
- Each picture pixel shows the frame's pixel nearest its centre: picture
  column x (from the picture's left) shows frame column
  floor((2x + 1) x frame width / (2 x picture width)), and the same for
  rows. At a whole factor that is each frame pixel N x N. That is the
  default filter; `HALO2_PORT_WINDOW_FILTER=linear` or `sharp` blends
  the frame's pixels instead ("Sharp or smooth pixels"), in the same
  place and size.

A frame of another size resizes the window while the window still has
the size the frames gave it (the frame's size times the scale); once the
player gave it another size, or in full screen, the window keeps its size
and the picture is fitted again. A change of the window's size, or a part
of it uncovered, that the window learns of in a frame's events shows that
frame again at once, so the window does not wait for the next frame (the
game may present only two or three a second at the menus); a change
between frames shows at the next frame.

A size cut while the display reads no size (Windows's own calls): under
Wine the programs of one prefix share the display, which can read 0 x 0
for a moment while another of them starts (round 332 caught it there: a
window resized in that moment was cut to the smallest a window can be,
119 x 34 with no inside, so nothing was shown again, and the window took
the cut for the player's own size). The window keeps the inside it
should have: the one it last asked for (at its opening, at its own
resize, on its way back from full screen) or the player's last resizing.
When the system gives it less while the display reads no size, or while
the display has room for it, the window asks for it again at a later
frame's events once the display reads a size (its place kept; three
times at most for one size) and says so once on the standard error ("the
system cut the window's size while the display read no size ..."); the
frame after that is shown whole. A size message that is not the
window's own, while the display reads a size, is the player's, and that
size is kept from then on. The window library's backend leaves this to
the library.

Wide frames: the game's own video settings have a `wide` flag (bit 0x10 of
`HALO2_PORT_VIDEO_FLAGS`, which the runtime hands to the game; the game
keeps it as its wide-screen byte). If such frames stay 640 x 480 and are
meant to be seen at 16:9, `HALO2_PORT_WINDOW_ASPECT=16:9` shows them so.
The window does not follow the flag by itself: what the game draws with
it in the port has not been measured.

Not in the window: a change of the display's mode, a picture stretched out
of its shape. Smoothing between pixels is the filter's, off by default
("Sharp or smooth pixels").

## Full screen and the display's size

Full screen covers the display the window is on, at the display's own
size. With the window library that is the library's own full-screen mode
on the desktop's mode. With Windows's own calls (`window_system.c`) the
display's place and size are read this way, first that gives one:

1. the display the system names for the window (the nearest one, by the
   system's monitor calls);
2. the desktop window's rectangle (the main display);
3. the screen's width and height from the system's metrics;
4. when none of them gives a size, the last reading that gave one (a
   reading is taken when the window opens). Under Wine every call above
   failed at once for one reading while another program started (the
   test's hold read "0 x 0" in three runs); a switch in that moment would
   otherwise be refused.

The window is then **kept over that display**: after each frame's events,
while full screen and not minimised, the window's place and size are
compared with the display's read again. When they differ and the display
has read the same for a quarter of a second (250 ms), the window is put
over the display again; when the system tells of a change of the
display's settings (its display-change message), at once. A display's
size that lasts (a change of resolution, the window moved to another
display) is followed; one that reads otherwise only for a moment is not.
Each time counts in `port_window_read_status`'s `refits` and in the
counts' picture line ("full screen fitted to its display again N"). The
free room for `HALO2_PORT_WINDOW_SCALE=auto` comes from the work area, or
from steps 2 and 3 when the work area is empty.

Why, from measurements on this host (2026-12-15, Wine 10.0, desktops of
Wine's own with no display driver, all in one prefix):

- The size of "the display" is one figure that all the programs of a
  Wine prefix share, not the desktop's: 1024 x 768 whatever size the
  desktop is asked at.
- In small programs of mine (no C library) the screen's width metric
  read 0 at about half of all readings (every 100 to 300 ms it changed
  between 0 and 1024), the height never; in the window's test program
  it read 0 at 0 to 2 of 150 readings in a 6 s hold. The desktop window's
  rectangle read 1024 x 768 every time in both; the system named no
  display for a window, and the display-mode and main-display calls
  failed.
- When another Wine program started in the same prefix (on another
  desktop, at another size), every one of those calls in a running
  program read 1920 x 826, a size none of the test's programs asked for:
  in most runs for one reading (less than 200 ms), then 1024 x 768 again;
  in one run of two programs on desktops asked at 1920 x 1080 and
  800 x 600, from then to the end of both (15 s more in the longer one),
  every source agreeing and the width metric steady. No display-change
  message came either way. A full-screen switch that fell in such a
  moment took 1920 x 826 (round 324's one run with that inside); it now
  goes back to the display's size a quarter of a second after the
  moment. A size that holds is the display's for every one of the
  system's calls, and full screen follows it.

**The moments, measured (round 347).** A small trace under Wine (the
display's readings and a window placed at 640 x 480 inside about every 15
ms for 9 s) saw what each start of another program in the prefix does: the
desktop window's rectangle and both metrics read 0 for some 30 to 150 ms,
and a window placed in that moment is cut to nothing (111 x 0 inside).
With four programs started during the 9 s, 21 of 480 placings were cut,
none of them while the display read 1024 x 768 after it; with three
streams of programs starting one after another, 116 of 1,873 were, 8 of
them although the display had read a size just before. With none started
by the trace, none of 559 was. So a window that asks for its size again
once the display reads one (at most three times) is cut again about once
in 200 asks, and the window's code is as it was.

That was the cause of the `cut` mode's fails at the end of round 346 (and,
by its notes, of `fullscreen-display`'s at that round's start): the test
hands the backend the system's own readings back and gives it two frames,
a few milliseconds, to put the window right, and a moment of Wine's lasts
longer. With programs starting one after another beside it, round 346's
`cut` passed 7 of 12 runs and its `fullscreen-display` 8 of 10; with none,
`cut` passed 6 of 6. The test program now reads the display every 5 ms on
a thread of its own and writes a line each time it stops giving a size,
and `test.py` runs a mode again (three runs at most) when a check failed
**and** its run had such a moment, with a note that names the first check
that failed. A mode that failed with no such moment stands: a window built
to never ask for its size again failed `cut` in 3 of 3 turns, with no
second run. With three streams of programs starting, `cut`,
`display-none` and `fullscreen-display` passed 10 turns of 10, one `cut`
of them by a second run.

A program that begins in such a moment writes its line only once the
display reads a size. One whose window then did not open ended before that,
so its fail stood without a second run (`display-none` and `pc`, seen in round
301 of the runtime's lane). After a check that failed, the test program now
waits up to a second for the display before it ends. The parts of `pc`
that move the window are done again from their beginning when an answer is
wrong, five times at most.

`test.py --wine` checks it (`fullscreen-display`): six switches, each
over the display's own size; the window left 100 x 60 larger than the
display (as the moment above leaves it) is not put back at once but is
after the quarter second, counted once, the frame shown fitted; the
display-change message puts it back at the next frame; a minimised
window is left minimised; then a hold of 6 s in full screen while
`test.py` starts another program of Wine's on another desktop, after
which the window is over the display's own size. The hold reports how
many readings were not the display's size (one or two in each run
here) and how many times the window was put back (none: the moments
were shorter than the quarter second).

**Each reading made to fail** (`display-fail`, `display-none`, also with
`--wine`). The backend's five calls for the display's place and the free
room (the display named for the window, that display's place, a
window's rectangle, the screen's metrics, the system's parameters) can
be handed to a test's stand-ins (`port_window_system_stand_in`,
`window_backend.h`, Windows only; it refuses any other name). The
stand-ins answer as the system does, fail, or give a place of the
test's, and the test checks every step above in turn on one window
(opened with `HALO2_PORT_WINDOW_SCALE=auto` and a 320 x 240 frame):

- at the opening the work area and the desktop window's rectangle fail
  and the metrics give 900 x 700: the free room is the metrics' less the
  window's frame (scale 2, where the desktop's 1024 x 768 would give 3);
- a display named for the window (800 x 600 at 40, 20): full screen over
  it;
- that display's place failing, or no display named: over the desktop
  window's rectangle, not the metrics' 900 x 700 (the step round 325's
  tests could not tell from the metrics, which read the same there);
- no display named and the desktop window's rectangle failing: over the
  metrics' 900 x 700;
- every reading failing: full screen all the same, over the last reading
  that gave a size, and kept there for three times the settle time (not
  put anywhere else, nothing counted);
- the readings back: over the display's own size once it has held for
  the settle time (310 ms after the first frame that saw it), counted
  once; full screen off: the window back as before.

`display-none` opens with every reading failing: scale 1 (the free room
not known), full screen refused with one line ("full screen cannot be
had here; the window stays as it is"), the window unmoved; once the
metrics give a size, full screen goes over it. Its stand-ins keep the
display unread from the opening on, so a cut of Wine's own at the
opening (a moment while another program of the prefix starts: "The
picture: resizing and full screen") cannot be asked for again there, and
the first frame is lost: the mode missed its first frame so in one full
`--wine` run of round 332 and one of round 333 (loads of 136 and 174),
and passed run alone (3 of 3 in round 332, 8 of 8 in round 333). When
its opening or its way back from full screen misses, a note gives the
window's inside, outer rectangle and the desktop's size, as the
`frames` mode's does.

## Two ways to draw

With the window library, the frame reaches the window one of two ways,
chosen when the window opens (`HALO2_PORT_WINDOW_RENDERER`):

- **The library's 2-D renderer** (`auto`, the default, where the library
  makes an accelerated one; `accelerated`; `software`): the frame goes
  at its own size (the game's 640 x 480) into a texture of the renderer,
  in the device's own byte order and with its rows' room skipped, and
  the renderer clears the window's inside black (the bars) and draws
  the texture at the picture's place, scaled by the nearest texel (the
  library's software renderer leaves the clear out when the picture
  covers the whole inside: round 341, "A frame's hand-off to the
  window"). The
  window's own work a frame is the copy into the texture, whatever the
  window's size; the scaling is the graphics card's. The renderer is
  the library's own choice for the display (its OpenGL one on Linux,
  the system's own graphics interface on Windows; the library's own setting for its render
  driver names another), made without a wait for the display's
  refresh, so the game's pace stands.
- **The window's surface** (`surface`, and `auto` where the library
  makes no accelerated renderer: no graphics library, or its dummy
  driver): the window's own code writes each pixel of the inside into
  the library's pixel surface of the window ("The picture"), which the
  library hands to the display; the only way before round 334. Its work
  a frame grows with the window: four bytes for each of the inside's
  pixels, 8 MB a frame in full screen at 1920 x 1080 and 33 MB at
  3840 x 2160, all of it written by the processor and handed over.

`auto` says nothing when it takes the surface. `accelerated` and
`software` say so in one line when the library makes no such renderer
(`port window: the window library made no accelerated renderer (...);
the window's surface draws the frames`), and the run goes on with the
surface; a word that is none of the four says so and counts as `auto`.
Should the renderer fail during the run (a texture it cannot make, a
frame it cannot take, a drawing it cannot do), that frame is left out and
the next one tried; when it has failed for three seconds while the window
has the focus, or before it ever drew, one line says so and the surface
draws from then on. The renderer's own events are followed: its
device lost (a graphics card's reset) makes the frame's texture again
and shows the frame again at once, and its drawing targets lost shows
the frame again. A surface that takes no frame for a second gets one line
too, with the library's reason; the frames are tried on, and the window
shows them again when it can (lane 1's round 273). The opening line names the renderer after the video
driver (`video driver x11, renderer opengl`), and none while the
surface draws. Windows's own calls (no library DLL beside the program)
draw as before: the system scales the frame into the window
(`window_system.c`).

The picture is the same both ways, by the rule of "The picture" (its
place, its size, the black bars), with one difference the tests allow:
where a picture pixel's centre lies on the edge between two frame
pixels (within a sixteenth of a frame pixel of it), the renderer may take
the frame pixel on the edge's other side; that is a tie of the rule's
nearest pixel, rounded the other way. At a whole scale (up to 8) no
centre lies on an edge, and the two ways give the same picture, pixel
for pixel (the tests check it).

Measured on this host, which has no graphics card: the off-screen
driver's accelerated renderer is the library's OpenGL one on Mesa's
llvmpipe, which draws on the processor (its own threads), so the
renderer's numbers below include the scaling a card would do; a 640 x
480 frame shown in insides of four sizes (the player's size), 40 frames
each, the window's own account a frame and the process's processor
time a frame (all its threads), in ms, at a load of about 178 (scratch
bench, round 334):

| The window's inside | Surface, own account | Surface, processor | Renderer, own account | Renderer, processor |
| --- | --- | --- | --- | --- |
| 640 x 480 | 9.6 | 5.0 | 13.1 | 4.6 |
| 1280 x 960 | 21.9 | 8.2 | 10.5 | 4.2 |
| 1920 x 1080 (a picture of 1440 x 1080) | 28.9 | 10.8 | 9.3 | 3.4 |
| 3840 x 2160 (2880 x 2160) | 104.6 | 30.6 | 9.3 | 2.5 |

On the dummy driver, whose surface goes nowhere (the window's copy
alone): 1.3, 1.4, 3.3 and 10.1 ms by the account, 0.3, 0.5, 1.3 and 5.0
ms of the processor. The surface's cost grows with the inside's pixels;
the renderer's stays that of the frame. What a display's own hand-over
adds (the library's surface sent to the display's server, or the
renderer's swap) is not reached here; the supervised run's counts lines
show it (item 16 of the checklist).

The tests' off-screen driver keeps its accelerated renderer's drawing
buffer at the size the window had when the renderer was made (on a
display the buffer follows the window), so the `renderer` mode keeps
every later size within its first window's 1280 x 960; the surface has
no such limit there.

## Sharp or smooth pixels

The game draws 640 x 480 frames. A window at a whole scale shows each
frame pixel as a square of N x N, but full screen and a resized window
rarely are a whole multiple: a 1920 x 1080 display holds a picture of
1440 x 1080, 2.25 times the frame. By the nearest pixel (the default)
the frame's pixels then come out in two sizes (here three columns of
the display for every fourth frame pixel, two for the others), which
shows as uneven lines and a shimmer when the view turns.
`HALO2_PORT_WINDOW_FILTER` (`demo.py --filter`) picks the picture's
filter:

| Filter | What the picture is | At a whole scale |
| --- | --- | --- |
| `nearest` (default) | each picture pixel the frame's pixel nearest its centre ("The picture") | each frame pixel N x N |
| `linear` | each picture pixel blended from the four frame pixels round its centre, by its distance from each: soft, with no uneven pixels | blended too (a soft picture) |
| `sharp` | the frame first made larger by the largest whole factor that fits the picture, each way (each frame pixel repeated), then blended (as `linear`) from that to the picture's size: sharp pixels of one size, blended only along the seams where two of them meet | each frame pixel N x N, as `nearest` |

So at 1440 x 1080 `sharp` makes the frame 1280 x 960 (twice) and blends
that up by 1.125: each frame pixel is two or three display pixels wide,
the third a blend of it and its neighbour. Where the picture is smaller
than twice the frame (a 1024 x 768 display, a small window) `sharp` is
the same as `linear`; at the frame's own size `linear` is the nearest
pixel too; where the picture is smaller than the frame both blend it
down. The place and size of the picture and its bars are those of "The
picture" whatever the filter.

The rule, which the tests work out again from these words: along each
axis the picture's n pixels come from the frame's m pixels made k times
larger (`sharp`: k the picture's size along that axis divided by the
frame's, rounded down, at least 1; `linear`: k = 1). Picture pixel i
has its centre at (i + 1/2) x k x m / n in the larger frame, whose
pixels have their centres at j + 1/2; it is blended from the two larger
pixels whose centres lie either side of it, by its distance from each
(before the first centre and after the last, the edge pixel alone), and
larger pixel j is frame pixel floor(j / k). Across and down together:
the four frame pixels round the centre, each colour byte blended, the
fourth byte left out. The window's own drawing (the surface, and
Windows's own calls) places each centre to the nearest 256th of a
larger pixel (halves up), blends in 256ths and rounds to the nearest
byte (halves up): its picture is within half a step of the rule's at
that place, as the tests check.

Where it is done:

- **The library's 2-D renderer** ("Two ways to draw"): the frame's
  texture is scaled by the nearest texel or linear (the library's own
  scaling setting for the texture); for `sharp` the renderer first
  draws the frame's texture, by the nearest texel, into a second texture
  at the whole factors' size (1280 x 960 above), which is then drawn
  linear into the picture: on a graphics card both are small draws. A
  renderer that cannot draw into a texture (none of the library's own
  renderers here) makes `sharp` linear, with one line; a second texture
  it cannot make does the same from then on.
- **The window's surface** and **Windows's own calls**: the window's own
  drawing on the processor (`window.c`): each frame row the picture
  needs is blended across once, and each picture row is blended from
  two of those; the system's backend hands the blended picture to the
  window at one to one (the system's own stretch is the nearest pixel).

Measured on this host (round 335, scratch bench, 640 x 480 frames, ms a
frame by the window's own account, load 50 to 95; the dummy driver for
the surface, whose hand-over does nothing, so these are the window's
drawing alone; the off-screen driver's OpenGL renderer on Mesa's
llvmpipe for the renderer, which draws on the processor here, its
drawing buffer 3840 x 2880 throughout):

| Inside (picture) | Surface: nearest | Surface: linear | Surface: sharp | Renderer: nearest | Renderer: linear | Renderer: sharp |
| --- | --- | --- | --- | --- | --- | --- |
| 1280 x 960 (whole, 2 times) | 0.4 | 6.5 to 6.8 | 0.4 | 10.8 to 12.8 | 12.1 | 10.0 to 12.8 |
| 1920 x 1080 (1440 x 1080) | 1.4 | 7.5 | 6.3 to 6.7 | 11.6 to 12.1 | 12.8 to 13.1 | 23.1 to 26.4 |
| 2560 x 1440 (1920 x 1440, whole, 3 times) | 1.9 to 2.6 | 10.3 to 10.8 | 1.7 | | | |
| 3840 x 2160 (2880 x 2160) | 5.9 to 6.3 | 26.8 to 27.3 | 17.3 to 17.6 | 14.1 to 17.2 | 19.2 to 19.9 | 41.5 to 43.0 |

On the processor a blended picture costs about 3 to 5 ms a frame for
each million of its pixels here, where the nearest pixel costs about
one; a whole scale costs nothing more with `sharp`. On llvmpipe
the renderer's `sharp` pays for its second drawing on the processor
too; on a graphics card the two draws are the card's, and the
supervised run's counts lines will show what they cost there (item 17).
So with Windows's own calls (no library DLL beside the program) `sharp`
in full screen at 1920 x 1080 adds about 6 ms a frame of the
processor's; with the library's DLL the graphics card does it.

## Waiting for the display's refresh

The game paces itself: the graphics device gives it a blank 60 times a
second by its own clock (`port/graphics/graphics_device.c`), and the
window hands each frame to the display as soon as the device presents
it. A display refreshes on its own clock, so where nothing composes the
desktop's windows first (an X11 desktop without a compositor, or one
that lets a full-screen window past it) a frame can change while the
display is still sending the one before: a tear, a line across the
picture where the two meet, which moves while the view turns. Wayland
desktops, X11 desktops with a compositor that keeps it on in full screen,
and Windows (whose desktop compositor is always on since Windows 8)
show each window's picture whole, and need nothing here.

`HALO2_PORT_WINDOW_VSYNC=1` (`demo.py --vsync`) asks the window to wait
for the display's refresh as it hands each drawn frame over:

- **The library's 2-D renderer** ("Two ways to draw") takes the wait by
  the library's call that sets it for a renderer (versions of the
  library from 2.0.18; an older one is asked for it as the renderer is
  made). On a graphics card its hand-over then waits for the display's
  next refresh; the library's software renderer waits by its own clock
  at the display's rate. The opening line says so, with the display's
  rate where the library knows it (`, waiting for the display's refresh
  (60 Hz)`); a renderer that does not take the wait says so in one line
  and shows the frames as they come.
- **The window's surface** cannot wait (the library has no wait for it):
  one line says so (`the window's surface cannot wait for the display's
  refresh ...`), and the frames are shown as they come. With
  `HALO2_PORT_WINDOW_RENDERER=auto` that is where the library makes no
  accelerated renderer; `software` gives the wait by the software
  renderer's clock, which paces but cannot stop a tear.
- **Windows's own calls** add no wait (one line says so): the desktop's
  compositor shows their picture whole.

What it costs: the wait is in the hand-over, on the thread that
presents, which is the game's. On a graphics card the hand-over then
waits for the display's next refresh whatever the game's frame rate:
where the game keeps up, that only moves its frames onto the display's
clock; where its frames are slower than the refresh, each one is late
by the rest of a refresh as well (up to 16.7 ms at 60 Hz). The library's
software renderer keeps to its own clock at the display's rate and
waits only for frames that come sooner than one refresh after the one
before. A hidden or minimised window draws nothing and so waits for
nothing. The hand-overs' time while the wait is on is counted apart, as
a part of the showing's: the wait, and whatever drawing the renderer
leaves to its hand-over (the library's renderers do their drawing
there). It is in `port_window_read_status` (`wait_microseconds`, with
`refresh_wait` and `refresh_hertz`) and, while the wait is asked for,
at the end of the first line of counts (`; of the showing, the
hand-over that waits for the display's refresh N ms a frame`). Leave it
off unless the picture tears; the supervised run's item 19 is the check.

Measured here (round 336):

- **The `vsync` test mode** (30 frames of 320 x 240 at scale 2
  presented one after another): the library's software renderer on the
  dummy driver (a display of 60 Hz by the library's account) took 498
  to 514 ms by the test's clock, 491 to 505 ms of it in the hand-overs,
  15 to 19 ms a frame; without the wait the same 30 frames took 19 to
  26 ms. The off-screen driver's accelerated renderer (OpenGL on Mesa's
  llvmpipe) takes the wait, but its drawing buffer is never shown, so
  its hand-overs did not wait (about 0.1 ms a frame), and that driver
  tells no refresh rate.
- **The whole game** (two runs of 300 s with the software renderer on
  the off-screen driver, without and with `--vsync`; "Measured with the
  whole game", fifteenth round): the window's own time came to 13.7 ms
  a frame in both; with the wait, 9.7 to 14.2 ms a frame of it was the
  hand-over (mostly the software renderer's own drawing, which it does
  there). At the game's 2 to 10 frames a second here no frame came
  sooner than a refresh after the one before, so the wait itself cost
  nothing measurable.

## The frame rate in the title

With `HALO2_PORT_WINDOW_TITLE_RATE=1` (which `demo.py` sets) the window's
title gives the game's frame rate while it runs, so a player, or the
person at the supervised run, reads it without the run's log:

    Halo 2 (native port), 2.4 frames a second

- **What is counted.** Once at least a second has gone by the window's
  clock since the title last had a rate (or since the window opened),
  the frames the graphics device handed to the window since then (the
  frame being shown too), over that time, with one decimal. These are
  the game's own presented frames: those that come while the window is
  hidden or minimised count as well, though they are not drawn ("What it
  does"), so the rate in the taskbar's entry stays the game's.
- **When.** At a frame, after its events: the title changes only when
  frames come, so in a stall of the game it keeps its last rate until
  the next frame. At the menus' two or three frames a second it changes
  at most once a second; at 60 frames a second once a second too.
- **How.** The window library's call that sets a window's title, or on
  Windows the system's call that sets a window's text, from the thread
  that presents the frames (the one that made the window). Where the
  library has no such call (the library here has it, so this line is
  not seen in the tests), one line says so and the title stays as it
  is.
- **What it costs.** One short text a second handed to the window's
  system; it falls in the window's own time for the frame's events
  ("The window's own cost"), once a second rather than at every frame.
  Timed in round 342 ("Where the events' time goes"): on the library's
  drivers about a microsecond a frame in the level; under Wine, whose own
  desktop draws the window's caption again at each call, about 0.4 ms a
  call when the machine is quiet and 8 to 20 ms in the level on a busy
  one, so 1.4 to 2.0 ms of each frame there. A rate whose text the title
  already reads is not handed to the system again (counted in
  `title_same`): in a pause of the game, where the title stays at `0.0
  frames a second`, that is every call after the first.
- **The status** (`port_window_read_status`): `title_rate` (the setting
  on), `title_updates`, and the last rate's `title_frames` and
  `title_microseconds` (its frames and their time by the window's
  clock), and `title`, the title as the window last set it.

The rate in the title is the same count the lines of counts give every N
frames (`HALO2_PORT_WINDOW_COUNTS`), only over one second rather than N
frames; the counts stay the record of a run.

## When the addresses run out

The game is a 32-bit program: 4 GB of addresses for all of it, the graphics
driver in its process too. Where the processor draws in place of a graphics
card, the driver's textures, shaders and buffers all come out of them, and
a long session on many maps can use them up. A driver that finds none left
may fault on a thread of its own: the game is gone without a word, and with
it the campaign since the last quit. `window_room.c` ends such a session
before that, from the game's own thread, at a presented frame:

1. It holds a piece of 48 MB back from the window's opening on.
2. Once a second it asks whether another 48 MB would fit in one piece: of
   the host's system, and, where the graphics device has handed it a call
   for that (`port_window_room_driver`), of the driver, whose memory under
   Wine does not come out of the part the Windows program is given.
3. When it would not, or a part of the port says an allocation was refused
   (`port_window_room_refused`, from any thread), it gives the held piece
   back, which is what the next seconds are played with, and ends the game
   where nothing is lost:

| what is played | what happens |
| --- | --- |
| a campaign level | it is left as the pause screen's "save and quit" leaves it (the same byte of the main loop's requests), so the profile keeps the last checkpoint; the menus then stand for 6 seconds while the save is written, and the game closes. A level that has not ended after a minute: it closes without saying anything was saved |
| a split screen game | it goes on, in the piece given back, until it is over or not even 13 MB fit any more; then the game closes |
| the menus | it closes at once |

The driver's own answer needs care. The software Vulkan driver counts a
piece's bytes when it is allocated and finds its addresses when it is first
mapped. With no hole of that size left, a small 32-bit program gets success
from both calls and an address of all bits set, and so does the game: the
next write there is the fault that ended the long evenings. So the device's
call has to map the piece and look at the address. Tried in the whole game
with the addresses used up on purpose (round 354): without the watch it
ended with that fault at that address, the player told nothing.

The player reads why, by the runtime's line for the player where it has one
(a message window on Windows, `port_host_player_say`), on the standard
error otherwise. The close is the window's own (`port_window_end`), so
the program ends as when the window is closed.

`HALO2_PORT_WINDOW_ROOM=FITS[,HELD]` sets both pieces in MB (48,48); a large
first number ends a session early, to try it; `0` turns it off. Without a
window nothing of it runs.

The game's two places it reads and writes (what is played, the request to
quit) are named by the game's symbols and defined weakly in the file, as the
runtime's gamepad script names the game's time, so a program without the
game has nothing to save.

The minute and the six seconds are the game's, not the clock's: each frame
counts for one second at the most. A PC that slept in the middle of them, or
a program that was stopped, finds as much left of them as before.

## Closed in a campaign level

The game keeps a level's checkpoints in memory. They reach the player's
profile only when the level is left by the pause screen's "save and quit" or
ends. The console had no other way out but its power button; a window has
one, and until round 355 a player who closed it an hour into a level found
the campaign where they had last left it.

Now the first close in a campaign level (the title bar's cross, Alt and F4,
the desktop's menu) leaves the level as the pause screen does, through the
same byte of the main loop's requests as above. The title says "saving your
campaign, then closing", the menus stand for 6 seconds while the save is
written, and the program ends. It goes on at the last checkpoint. What
happens otherwise:

| when | what the close does |
| --- | --- |
| the menus, a loading screen before its level is there, a split screen game, the statistics | ends at once: there is nothing to save |
| closed a second time, more than half a second after the first | ends at once, without the save |
| the level is not left within 30 seconds | ends without the save, with one line that says so |
| the user signs out, or Windows shuts down | ends at once: Windows gives a program a few seconds there |
| Ctrl+C where the game was started | ends at once, as before (the runtime's, not the window's) |
| `HALO2_PORT_WINDOW_CLOSE=now` | ends at once everywhere |

It does not need the watch on the addresses: `HALO2_PORT_WINDOW_ROOM=0`
leaves it on.

## The map

A map line has the form of the gamepad map lines of lane 12's backend
(`port/runtime/README.md`, "Maps for pads with another layout"): fields
separated by commas, an id, a name, then `element:binding` pairs, and an
optional `platform:Linux` or `platform:Windows`. The id is the word
`keyboard` (in the GUID's place), so a file can hold gamepad lines and
keyboard lines; each side reads its own. The elements are the gamepad
lines' names; an element may be named more than once (several keys for
one button). The bindings are keys and the mouse's inputs:

| Binding | Input |
| --- | --- |
| `a` to `z`, `0` to `9`, `f1` to `f12` | the keys of those names (by their place on a US keyboard: the key, not the letter it types) |
| `space`, `enter`, `escape`, `backspace`, `tab`, `up`, `down`, `left`, `right`, `lshift`, `rshift`, `lctrl`, `rctrl`, `lalt`, `ralt`, `lgui`, `rgui`, `minus`, `equals`, `leftbracket`, `rightbracket`, `backslash`, `semicolon`, `apostrophe`, `grave`, `comma`, `period`, `slash`, `capslock`, `insert`, `delete`, `home`, `end`, `pageup`, `pagedown`, `kp0` to `kp9`, `kp_enter`, `kp_plus`, `kp_minus`, `kp_multiply`, `kp_divide`, `kp_period`, `numlock`, `scrolllock`, `printscreen`, `pause` | those keys |
| `keyN` | the key whose USB HID keyboard usage is N (0 to 511) |
| `mouseleft`, `mousemiddle`, `mouseright`, `mouse4`, `mouse5` | the mouse's buttons |
| `wheelup`, `wheeldown` | a notch of the wheel: the button down for two of the game's reads, then up for one |
| `mousex`, `mousey` (`mousex~`, `mousey~` turned round) | the mouse's motion, on a whole stick axis only |

| Element | The game's |
| --- | --- |
| `a`, `b`, `x`, `y` | A, B, X, Y (analog buttons 0 to 3, at 255 while held) |
| `rightshoulder`, `leftshoulder` | black, white (analog 4, 5; as lane 12's lines) |
| `lefttrigger`, `righttrigger` | the triggers (analog 6, 7) |
| `dpup`, `dpdown`, `dpleft`, `dpright`, `start`, `back`, `leftstick`, `rightstick` | the digital bits 0x01 to 0x80 |
| `+leftx`, `-leftx`, `+lefty`, `-lefty`, `+rightx`, `-rightx`, `+righty`, `-righty` | a stick's half at its end while a key or button is held (y down positive, as in the gamepad lines; the game's y is up) |
| `leftx`, `lefty`, `rightx`, `righty` | a whole axis, for the mouse's motion |
| `walk` | (round 344) the window's own element, which a gamepad line has not: while its key or button is held, the left stick's halves push the stick only part of the way ("The walk key", below) |

A key or button pressed and let go again before the state is next
handed to the runtime (a tap) still reaches one read of the game's, so
a tap shorter than a frame is not lost when the game presents few frames
a second: at the hand-over before a read it is shown and is over; at a
hand-over after a frame's events it is shown and kept until the game has
read it. (Until lane 12's round 313 the next hand-over ended it. In a
frame of more than half a second the events are taken every 50 ms, "Answered
within a long frame", so a tap early in such a frame was over before the
game read again.) Two taps between two reads are two presses since its round
314, with a read between them that has the key let go; a key let go and
pressed again between two reads is let go for one read; a held key is down at
every read ("A quick tap between two reads" in the runtime's README has the
whole rule, which `port_window_pressed` and `port_window_shown` follow). A
release of less than 33 ms counts as none only where the system says when each
message was sent (Windows's own window calls do): by the moment the window
handles them a release and the next press can be one, on a busy PC or in the
key script. A notch of the wheel waits for the reads in the same
way, so two notches in one long frame are two presses. The motion of the
mouse within a long frame counts whole at the next read, as the speed
over the time since the last sample.

A key on a whole axis, the mouse's motion on a button or on `walk`, and
the elements the console's pad has not (`guide`, `paddle1` and the rest)
are reported once each on the standard error and left out. A held half wins over the
mouse on the same axis; both halves held is the middle.

**Where lines come from:** `HALO2_PORT_WINDOW_MAP_FILE` (a file), then
`HALO2_PORT_WINDOW_MAP` (lines); `#` starts a comment line. The last
`keyboard` line for this host is the whole map. The mark that some editors
put at the start of a file (UTF-8's) is skipped, and a file or a setting
that has no keyboard line for this host gets one line saying so (both
since lane 1's round 273; a word mistyped at a line's start went by in
silence). With none, the default:

    keyboard,default,a:space,a:enter,b:q,b:backspace,x:e,x:r,y:1,y:wheelup,y:wheeldown,
    rightshoulder:g,leftshoulder:f,lefttrigger:mouseright,righttrigger:mouseleft,
    dpup:up,dpdown:down,dpleft:left,dpright:right,start:escape,back:tab,
    leftstick:lctrl,leftstick:c,rightstick:mousemiddle,rightstick:z,
    -lefty:w,+lefty:s,-leftx:a,+leftx:d,walk:lshift,
    rightx:mousex,righty:mousey,-righty:i,+righty:k,-rightx:j,+rightx:l,

(one line in the file; broken here). So: W A S D move (the left stick;
with left shift held, only half way),
the mouse looks (the right stick; I J K L too), the left button fires
(the right trigger), the right button the left trigger, space jumps (A),
Q is B, E and R are X, 1 and the wheel are Y, G black, F white, left
control and C press the left stick, the middle button and Z the right
stick, escape is start, tab back, and the arrows are the pad; enter is A
too, and backspace B, for the menus. These are the port's choices.

**The walk key** (round 344). A key is down or up, so a key on a stick's
half can only put the stick at its end, and the game then moves the
player at its full speed. The element `walk` gives the keys a part push:
while a key or button bound to it is held (left shift in the default
map; any key or mouse button in a map of your own, more than one if you
like), every held half of the **left** stick pushes it only
`HALO2_PORT_WINDOW_WALK` of the way, 0.5 by default. The part is the
part of the stick's travel the game sees: the window places the stick
past the game's own dead zone, as it places the mouse's speed (below),
at 9000 + part x 23767 of 32767 on each axis (20883 at the half), which
the game's dead zone turns into that part of its own range (16382 of
32767 at the half). So 0.5 is the pace of a gamepad's stick held half
way, and two keys held are the corner at that part on both axes. The
setting takes a number above 0 and up to 1 (1 is the stick's end, as
without the key); another value gets one line and the half. The key
alone moves nothing; let go while a move key stays down, the stick is
at its end again at the next read; tapped between two reads it counts
for that read, as any key does; the focus lost lets go of it with the
rest. The right stick's keys, the buttons and the mouse are not changed
by it. A map with no `walk` pair has no walk key. Checked against the
runtime's gamepad script with the stick at the same number, read for
read ("A scripted keyboard and mouse"), through the library's event
queue at five settings, and through Windows's own key messages under
Wine ("Tests").

**The mouse as a stick.** The mouse's speed is measured over at least
8 ms at a time (after each frame's events): S x speed / 1,000 pixels a
second is the stick's travel, held to its end. A moving mouse starts the
stick just past the game's own dead zone (9000 on each axis:
`unknown_1248b0.cpp`, `input_thumbstick_dead_zone`), which the game takes
off again, so the game sees the speed in a straight line from 0 and the
slowest motion already turns; a still mouse is the stick's middle. The
game's own look sensitivity applies on top.

## The window's own cost

So that a frame rate measurement can leave the window out, the window
adds up the time it spends inside its own calls (the wall clock), by
part: the opening (once), each frame's showing (the copy into the
window's surface, each pixel N x N, and the library's hand-over of the
surface to the display), each frame's events (the event queue, the
mouse's speed, the gamepad state), and the call before each of the
game's reads of the keyboard's port. `port_window_read_status` gives the
sums in microseconds; `HALO2_PORT_WINDOW_COUNTS=N` prints, every N
frames, the showing and the events in milliseconds a frame and the reads
in microseconds a read since the last line, the longest single frame,
and the sum of it all in seconds. The first two parts are inside
`port_window_present`, so they are inside the frame; the reads' part is
inside the game's own read of the port. The status's sums are 32 bits
wide, so a sum of microseconds goes round after 71 minutes of its part:
the difference of two readings less than that apart is right either way
(until lane 1's round 273 a sum stood still from there on).

Since round 341 the showing is also split into its parts, in the status
(`copy_microseconds`, `draw_microseconds`, `handover_microseconds`) and
in the line (`showing S ms a frame (the frame's copy C, drawing D,
hand-over H)`): the frame's copy is its pixels read into memory of the
window's or the library's (the window's surface drawn, the renderer's
texture taken, the system's stretch from the frame), the drawing is the
picture made from there (the library's conversion into a surface of
another format, the renderer's clear and copy, the bars), the hand-over
is the picture given to the display (the surface's update, the
renderer's present, the system's device context let go). The parts are
most of the showing; the picture's fit and the backend's own questions
are the rest. "A frame's hand-off to the window" has them measured in
the first level.

Since round 342 the events are split too, by where they are taken (at
the frames, at the reads, in answers) and by part (the queue's asks that
gave a message and those that found it empty, the messages' handling,
the backend's own checks, the gamepad state, the title), with the
messages counted by kind and the frames whose events were left to the
game's next read: in the status (`event_part_microseconds`, `takings`,
`messages`, `left_to_read`) and in a second line after each counts line
("Where the events' time goes", which has them measured alone and in
the first level).

The same line gives the frame rate itself: `N frames shown (R a second
over the last K)`, the K frames since the line before over the wall
clock between the two lines (for the first line, since the window
opened at the first frame). That is the rate the game presents at, the
device's wait between frames and everything else included, so a
person's log of a run holds the frame rate of each stretch without a
stopwatch; the window's own share of it is the showing and the events
beside it.

Not in the account: what the graphics device does to have the frame
ready for the window. On the software path that is nothing (the back
buffer's own memory is handed over); on the Vulkan path lane 4's code
has the present's own commands copy the image into host memory, which
the window gets a frame behind while presents go without a wait (or the
image read back, as the frame file does, where there was no copy); that
belongs to the device's time and is spent only while a window is
wanted.

Measured on this host (2026-12-15, a busy machine; the library's dummy
driver, whose hand-over does nothing, so these are the window's own
copy and events; a real display adds the library's hand-over to the
display server, which no test here can reach and the counts line of a
supervised run will show):

| Where | A frame's showing | A frame's events | A read |
| --- | --- | --- | --- |
| `test.py`'s `cost` mode, 640 x 480, scale 1 | 0.29 to 0.37 ms in the middle | 0.001 ms | 0.5 to 1.3 us |
| the same, scale 2 | 0.36 to 0.38 ms in the middle | 0.001 ms | 0.5 us |
| the whole game, software path, scale 2 (150 frames in 60 s; round 323) | 1.6 to 2.0 ms | 0.008 ms | (no read came through the window's call) |
| the whole game, Vulkan path, scale 2 (1,187 frames in 10 minutes) | 1.7 to 2.9 ms | 0.007 to 0.046 ms | (the same) |
| the whole game for Windows under Wine, the system's calls, scale 2 cut by the system to a 1028 x 746 inside | 2.7 to 5.7 ms | 0.3 to 1.5 ms (5.3 to 5.7 ms in the 10 frames of a full-screen switch) | 2 to 4 ms in those 10 frames (the system's messages of the switch) |

With the renderer ("Two ways to draw") the showing is the frame's copy
into the renderer's texture and the renderer's own drawing and hand-over
(on a graphics card the drawing is the card's). `test.py`'s cost mode on
the off-screen driver at scale 2 (round 334, load about 175), the same
240 frames both ways: the surface 20.6 ms a frame in the middle (the
presenting thread's own processor time 4.1 ms a frame), the default
`auto`, which took the off-screen driver's OpenGL renderer on Mesa's
llvmpipe, 10.1 ms (1.0 ms of the presenting thread; llvmpipe's own
threads drew the picture); the renderer's opening, 0.23 s, includes
starting OpenGL. The scratch bench of "Two ways to draw" gives larger
insides.

The surface's fitted drawing (the picture fitted with bars, each pixel
the frame's nearest by its centre, a row that repeats copied whole) was
timed, when it came,
against round 323's plain N x N copy in alternating runs of the cost
mode on the dummy driver: about 0.29 against 0.40 ms a frame at scale 1
and 0.45 against 0.73 ms at scale 2 (the middle of each run).

In the whole game the window took 0.30 s (software path) and 0.35 s
(Vulkan path) of a 60 s run, opening included: about half a percent,
while the game presented two to three frames a second. The copy is
slower in the game than alone (the frame is not in the processor's
cache, and the drawing threads are busy). The library's off-screen
driver costs several times the dummy driver's time for the same frames
(its own hand-over); it is the tests' second driver and not a measure
of a display.

## A frame's hand-off to the window

Round 341 followed a finished frame from the graphics device's picture
to the window's present in the first level, on both of the library's
drivers here and on both of the device's paths, and cut the copies and
conversions of the window's own that a direct write could skip. Every
presented picture stayed byte for byte what it was.

The way a frame goes:

- **The software path:** the frame the window gets is the device's back
  buffer itself (the game's 640 x 480, four bytes a pixel, the fourth
  not a colour, room after each row); the device copies nothing for the
  window.
- **The Vulkan path:** the present's own commands copy the finished
  image into memory the host can read (lane 4's code, recorded only
  while a window is wanted), and the window takes that copy a frame
  later, waiting for the device only when the copy is not done yet. On
  this host's software Vulkan driver the copy took 4.8 to 5.9 ms a
  frame of the device's time (the device's own clock: timestamps
  written round the copy's command), on the device's threads, not the
  game's.
- **The window, the same for both paths.** With the window's surface
  (the dummy driver's choice under `auto`): one pass writes each of the
  frame's pixels N x N into the library's surface with the fourth byte
  made opaque (the frame's copy), and the library hands the surface on
  (nothing on the dummy driver; the off-screen driver copies the
  surface into a texture of its own and draws it, 3.4 to 4.9 ms a frame
  in the cost mode, its own hand-over). With the renderer (the
  off-screen driver's choice under `auto`, its OpenGL one on Mesa's
  llvmpipe here): the library copies the frame's rows into its texture
  as they are (the frame's copy: on OpenGL the upload), the window
  clears and draws the texture at the picture's place (the drawing),
  and the library presents (the hand-over). Under Windows the system's
  stretch reads the frame itself into the window (one call, the frame's
  copy).

Measured in the first level: the whole game at `--port-opt 3` through
`demo.py` (the window at scale 2, the gamepad script pressing into the
level, no sound, no display variable, the executable read in place;
the drives emptied by the link, nothing left; no picture kept), with
scratch timers in copies of the port (never in it): the device's
timestamps round its copy, the wall clock round the window's fetch of
the Vulkan copy and round its present, the window's own counts every
100 frames. The level's stretch (from about 440 s of a 780 s run:
1,000 frames on the software path, 1,100 to 1,200 on the Vulkan path),
UTC 09:10 to 09:46 on 2026-12-17, loads of 36 to 89 with four runs
side by side; the window's code as it was before the cuts below, with
the parts timed (the cuts change the dummy driver's surface rows):

| Path, driver, the window's way | Frames a second | The device's copy (its own clock) | The window's fetch of it (its waits) | The window's showing: the frame's copy, drawing, hand-over |
| --- | --- | --- | --- | --- |
| software, dummy, surface | 2.69 | none | none | 0.97 ms: 0.955, 0.005, 0.005 |
| software, off-screen, OpenGL renderer | 2.74 | none | none | 5.53 ms: 5.40, 0.006, 0.12 |
| Vulkan, dummy, surface | 3.62 | 4.75 ms | 44.0 ms a frame (598 waits in 1,100 frames) | 1.30 ms: 1.29, 0.001, 0.010 |
| Vulkan, off-screen, OpenGL renderer | 3.63 | 5.87 ms | 42.1 ms a frame (653 waits in 1,200 frames) | 8.82 ms: 8.42, 0.011, 0.57 |

What it says. The window's own work is small beside a frame of 130 to
370 ms: about 1 ms a frame on the dummy driver, the frame's copy nearly
all of it (the frame read from memory the device's threads have just
written, so not in this processor's cache: the same copy takes 0.2 to
0.4 ms in the cost mode). The OpenGL renderer's upload, 5 to 9 ms, is
mostly the upload waiting for llvmpipe to finish drawing the frame
before (the off-screen driver's buffer swap does not make it start;
the library's software renderer on the same driver copies the same
frame in 0.2 ms); a graphics card does the drawing itself. On the
Vulkan path the window's fetch waits for the device's copy of the frame
before in about half the frames, 26 to 80 ms each time with the load:
the software driver's queue is the slowest part of the frame here (the
device's own frame times in those runs: 285 to 300 ms a frame, of which
186 to 190 ms its waits for the driver), so whatever waits first waits
for it, and the device would wait for the same frame a little later.

Two pairs of runs side by side (UTC 09:56 to 10:12, loads of 24 to 68,
the same presses; the level's stretch from 460 s to 775 s of each)
give what the hand-off costs the frame rate as a whole: the Vulkan path
with the window and with none (the link's run with no window asked
for), and the software path with this round's window and with the one
before the cuts:

| | Frames in the level (a second) | The device's frame | Of it, the device's waits | The window's present |
| --- | --- | --- | --- | --- |
| Vulkan path, the window on (dummy driver, scale 2) | 2,387 (7.58) | 132.0 ms | 76.1 ms | 1.03 ms |
| the same, no window | 2,475 (7.86) | 127.2 ms | 73.0 ms | none |
| software path, this round's window | 954 (3.03) | 330.4 ms | none | 0.83 ms |
| the same, the window before the cuts | 945 (3.00) | 333.5 ms | none | 0.96 ms |

So on the Vulkan path the whole hand-off (the device's copy, the
window's fetch and its showing) cost 3.6% of the level's frames here,
4.8 ms a frame: the window's own present 1.0 ms, and the device's waits
3 ms longer (in that run the device's copy took 1.7 ms of its time, and
the window's fetch waited in 1,309 of 2,400 frames, 14.2 ms a frame).
On the software path the cuts took the window's showing in the level
from 0.95 to 0.82 ms a frame (the frame's copy from 0.94 to 0.81); the
frame rate is the same within what two runs differ by. Under Wine the
Windows image's showing at scale 1 (the system's stretch) took 0.71 ms
a frame in the level (the stretch 0.68), its events 5.6 ms (Wine's
server; 900 s from UTC 09:40, load about 70).

The cuts (each a few lines of `window.c` or `window_library.c`):

- **The pixel as one word:** the window read each pixel's blue, green
  and red as three bytes and put them together with shifts; it now
  reads the four bytes as one 32-bit word and sets the fourth byte
  opaque with one bit-or, the same bytes on a little-endian host (a
  big-endian build keeps the byte way). A row at scale 1 is then a
  plain copy with one or a pixel, which the compiler does several
  pixels at a time. The cost mode on the dummy driver, the window built
  at `-O3`, the old and the new built side by side and run in turn
  three times each (UTC 09:15 to 09:25, loads 45 to 55): the frame's
  copy 188 to 197 us against 115 to 142 us at scale 1, 380 to 444 us
  against 263 to 385 us at scale 2, and 248 to 301 us against 119 to
  188 us on the off-screen driver at scale 1.
- **Scales 3 and 4 written out:** as scale 2 already was (each pixel's
  word stored N times, a repeated row copied whole), not by the general
  loop: 1,528 to 1,916 us against 911 to 1,268 us at scale 3 and 2,796
  to 3,648 us against 2,101 to 2,466 us at scale 4 (the same bench).
  These are a 1440p and a 4K display's whole scales for the game's
  frame.
- **The software renderer's clear:** where the library's renderer draws
  on the processor and the picture covers the whole inside (no bars),
  the window no longer clears the inside black before the copy that
  writes every pixel of it anyway. The same bench on the dummy driver's
  software renderer: the showing 489 to 654 us against 323 to 435 us a
  frame (the present 362 to 555 us against 173 to 243 us). An
  accelerated renderer keeps the clear: on a graphics card it is next
  to free, and a card that draws in tiles reloads the old picture
  without it.

Not cut, and why:

- The surface's one write is the direct one: the library's surface is
  the library's memory, so the frame has to be written into it once,
  and at scale N that write is the scaling itself. A twin-row write
  (each pixel's word stored into both rows of a scale-2 pair in one
  pass, in place of a row written and then copied) was tried and was
  slower: 658 to 1,124 us against 337 to 467 us at scale 2.
- The renderer's texture copy is the direct one: the library takes the
  frame's rows as they are (its texture's format leaves the fourth byte
  out, the rows' room is skipped by their length), so there is nothing
  to convert. Writing into the texture's own memory in place of handing
  the rows over saves nothing on the software renderer (one copy either
  way) and adds one on OpenGL (the library keeps its own copy to upload
  from).
- The off-screen driver's copy of the window's surface into a texture
  of its own is the library's hand-over, not the window's; the renderer
  is the direct way on that driver, and `auto` takes it.
- The Vulkan copy into host memory is lane 4's, and the window reads
  that memory itself, with no copy between ("Requests": where the
  memory could be quicker to read on a graphics card).

Held byte for byte:

- `test.py`'s new `identical` mode reads every presented picture whole
  (the surface's every byte, the renderer's picture by its colours)
  after frames of noise in both formats, at the player's sizes with
  bars, back at the first size and at another frame size; on the
  dummy driver's surface at scales 1 to 4, the off-screen driver's at 1
  and 2, the default renderer at 1 to 3 and the software renderer at 1
  and 2 (77 pictures). The window's files of the round before and of
  this round, each built at `-O1` and at `-O3` from the same test
  program: all 77 checksums the same in all four builds.
- In the game, a scratch check in copies of the port drew every frame
  the old way beside the new and compared the two: the surface's whole
  picture against the old drawing's (software path at scale 2, 3,200
  frames; Vulkan path at scale 3, 3,700 frames), and the software
  renderer without the clear against the old way's clear and copy over
  a picture filled with another colour first (Vulkan path at scale 2,
  3,800 frames): none differed, the first level in each. With a fault
  planted the same check found every frame different (200 of 200).
- Faults planted in scratch copies of the window, each run through
  `test.py`'s modes: the opaque byte left out (the `identical` mode, 8
  of its 8 checks failing at scale 1 and at 2), a pixel off at scale 3
  or at scale 4 (6 of 8 each), the clear left out where there are bars
  (the `renderer` mode on both drivers, 2 of 24: bars where the frame
  before had its picture are black again; `identical` does not see
  that one), the frame's copy's part not told (the `cost` mode, 2 of
  9: the parts); with no fault, every check passed.

## Answered within a long frame

The window takes its events at each frame the device presents and at
each of the game's reads of its gamepad on the presenting thread, so a
frame that takes seconds leaves it unanswered that long: the close
button, a drag of its edges and the full-screen key wait, and a desktop
calls a window that does not answer for some seconds (about five on
Windows and on the common Linux desktops) not responding and offers to
end it. On this machine's processor-drawn graphics such frames come in a
level: the link's progress tables of the first level's whole-game runs
(rounds 337 and 338; a row about every 0.1 s, so to a tenth of a second)
show waits for a new frame of up to 5.6 s in a 360 s Linux run (over 2 s
21 times, over 5 s once), 5.0 s in another, and 3.2 s in the Windows
image's 960 s run under Wine; the menus' longest was 2.4 s. The link's
samples of the main thread place most of such a frame inside the
graphics device's drawing, which here is the processor's work on the
presenting thread itself: in round 339's first-level runs (below) the
window, counting from the last frame or read, went more than half a
second unanswered 91 times in the run's last 110 s, in the level (18 of them over a
second, the longest 2.3 s), and as often (96 times) with the device's
waits for its finished work answered in 20 ms steps: those waits are
not where the time goes. A real graphics card makes such frames far
shorter, but a load or a slow machine can still make one.

`port_window_answer()` (`window.h`) is for those frames: the graphics
device calls it on the presenting thread at each of the game's draws
(lane 4's two calls, on main since its round 363: "On main since round
343" below; before that, with the two calls in scratch copies
of its files, round 339's run had no stretch of the level unanswered
for half a second, while its frames still took up to 2.9 s; round 340
measured the two calls alone on main: three stretches of the whole
600 s run went half a second unanswered, the longest 0.52 s and none
in the level, against 119 without them, the longest 1.78 s; "Measured
with the whole game", eighteenth and nineteenth rounds), and the
window takes its waiting
events as a frame's are (keys, buttons, the mouse, the focus, the
full-screen key, the player's resizing and the close, which then ends
the run as at a frame), and gives the title's rate again once a second,
so the title then shows the game's frames a second falling (to `0.0
frames a second` in a wait of two seconds or more). Nothing is drawn: a
window resized during the wait gets the next frame at its new size. It
takes them at most every 50 ms (since they were last taken by a frame,
a read or an answer), so a caller may call it as often as it likes:
anything sooner returns at once (a lock and a clock read), as does a
call on another thread. With no window open (off, failed or closed) it
reads one flag of the window's and returns: no clock read and no lock
(round 346, lane 4's round 365 asked for it; the `off`, `no-library`,
`no-display` and `answer` modes count the calls the host saw on the
calling thread over 1000 answers: none). Lane 4's device already makes
the call only while a window is wanted, so this matters for a run whose
window failed to open or was closed, and for any later caller. In round 339's level run the calls at each draw had taken
the events 1,696 times by 181 s (against 608 frames and 477 reads by
then); in round 340's on main, 3,511 times by 582 s (3,031 frames,
2,902 reads), 50 ms in them all. The cost: in the `answer`
test 41 answers of a 2.5 s wait took 0.5 to 0.8 ms in all on Linux;
under Wine one answer takes several milliseconds of Wine's server (35
or 36 answers, 0.25 to 0.30 s in all, at a load of about 140), which
the 50 ms keeps under a tenth of the waiting thread's time.
`port_window_read_status` counts them (`answers`,
`answer_microseconds`).

**On main since round 343.** Lane 4's round 363 put the two calls in
(`port/graphics/graphics_target.c`, `port_target_draw_on`, and
`port/graphics/graphics_draw.c`, `port_push_run`), and the window now
counts how long it goes unanswered itself: each stretch between two
takings of its events (a frame's, a read's or an answer's; a frame left
to the read is not a taking). `port_window_read_status` gives the
longest stretch and the stretches of half a second or more
(`unanswered_longest_microseconds`, `unanswered_half_seconds`), and with
`HALO2_PORT_WINDOW_COUNTS` a line after each line of the events by part
gives both since the last line and in the run, and the answers so far:

    port window: unanswered: the longest stretch between two takings of the events 0.303 s since the last line (0.385 s in the run); stretches of half a second or more 0 since the last line (0 in the run); 4059 answers within frames so far (0.057 s in them)

Round 343's runs on main, into the first level, each pair side by side
(the second of each pair a scratch copy with lane 4's two calls taken
out; "Measured with the whole game", twenty-second round):

| Run | Frames | Stretches of half a second or more | The longest stretch | Answers, and their time (by the last line of counts) |
| --- | --- | --- | --- | --- |
| Linux image, 660 s, main | 4,343 | 0 | 0.385 s | 4,059, 0.057 s |
| Linux image, 660 s, the calls taken out | 4,391 | 53 (2 in the menus, 51 in the level's load and opening; none in the level) | 1.597 s | none |
| Windows image under Wine, 900 s, main | 7,116 | 0 | 0.377 s | 4,971, 3.9 s (0.8 ms each) |
| Windows image under Wine, 900 s, the calls taken out | 7,246 | 25 (5 in the menus, 20 in the load and opening; none in the level) | 1.031 s | none |

So on main a long frame no longer leaves the window unanswered for half
a second, on either host, while the frames themselves still wait: the
longest wait for a new frame was 1.2 s in the Linux run and 1.4 s in the
Windows one (the link's progress tables). The runs with the calls
presented 1 to 2 in 100 fewer frames than the runs beside them (one pair
each, so within what two runs of one build differ by). Under Wine the
answers took 3.9 s of the 900, and the frames' and reads' own events
took less with them, as in round 340's scratch runs: the window's other
time was 6.1 s with the calls against 9.3 s without, so 10.0 s against
9.3 s with the answers counted. What the longest stretch left (about
0.38 s) is was not measured; a part of a frame with no draw in it would
give it.

Tested by `answer` on both drivers and under Wine (with no frame and no
read: an answer 50 ms after the last events takes a key and a button
waiting and the next read has them; 100 calls back to back take nothing;
a call on another thread takes nothing; an answer at once after a frame,
or after a read, takes nothing, since they took the events themselves; a 2.5 s wait with the call every
20 ms takes the events at most every 50 ms and gives the title's rate
again at 0.0 frames a second, its first rate there counting only the
frames handed before it (on Linux); on Linux the close taken by an answer ends
the window, after which an answer does nothing; since round 343 the
window's own count of its unanswered stretches: none of half a second in
the answered 2.5 s, and 0.7 s with no frame, read or answer counted as
one, the longest stretch then at least that long), and by the fallback
modes (no window: nothing). `events` checks the line of the unanswered
stretches after each line of counts.

## A player's first hour (lane 1's round 278)

The window as a player of keyboard and mouse meets it, on a private
desktop with no display (GNOME 46 on Wayland, its own X server, window
library 2.30, a keyboard and a mouse made by the desktop's own input calls,
and a small program in the game's place that writes down what its gamepad
gets). Loads of 54 to 94 on 32 processors.

Nothing wrong there: W held while full screen goes on stays held; a key held
as the focus goes is let go in the game at once; a tap or a click of 20 ms
is not lost at 4 frames a second; a mouse of 125 to 8,000 reports a second
loses none of 3,626 motions; keys go by their place on French, German and
Japanese keyboards; full screen covers the display the window is on, of two.

What was wrong is below, each with its mend.

- *The window's place after full screen.* With the library's X window each
  way back from full screen put the window 36 pixels lower, the height of
  its title bar: 409, 445, 481, 517. The place from before is kept, and a
  shift no larger than 100 pixels is undone once the window has its old
  size: 12 of 12 returns at the same place, none of 12 before. A larger
  one is another place, chosen by the desktop, and stays. Check: the
  made-up library's `place`.

- *A mouse that comes late.* A Wayland desktop holds the pointer in the
  window only for a mouse that is there when the window takes it. With one
  plugged in, or awake, only later, the pointer walked out of the window:
  the view stopped turning at the window's edge and a click there went to
  another window, until the focus was lost and won again. The first motion
  after a second without one now takes the mouse again: 3 motions of 3
  after it, 1 before. It costs a motion or so of a player who rests the
  mouse (197 of 200 over four pauses). With the library's Wayland driver a
  mouse taken out and put in a second time is still not followed, which is
  the library's. Check: `late-mouse`.

- *The click that comes back to the window* fired a shot with the library's
  Wayland driver, and by Windows's own calls the system gives that press on
  too (with the library's X window it never did). With the library a press
  within 50 ms of the focus coming back is left out (one with the window's
  first focus is not); on Windows the system is told to
  drop the press that makes the window the active one. Checks:
  `return-click`, and `pc` under Wine (the system's question and the
  answer; not yet seen on a real Windows PC).

- *Keys past F12.* Windows's own calls knew no key past scan code 0x59, so
  a map could not use F13 to F24 or the extra keys of Japanese, Brazilian
  and Korean keyboards, while the library knew them. They now have the
  library's numbers in a map: `key104` to `key115` for F13 to F24, `key135`
  for the key by the right shift, `key136` katakana and hiragana, `key137`
  yen, `key138` henkan, `key139` muhenkan, `key133` the keypad's comma.
  Check: `pc`.

- *The controls' letters* are a US keyboard's, and nothing in the printed
  table or the Windows guide said so: a player with a French keyboard was
  told W, A, S, D for the keys marked Z, Q, S, D. Three lines under the
  table say it now. Check: `demo`.

- *A dead mouse after full screen.* With the library's X window on a Wayland
  desktop the pointer was left outside the window in 14 of 16 returns from
  full screen, and still in 5 of 16 with the window's place kept. The game
  then got no motion and no click until the player had moved it back over
  the window. Moving it there by the library's calls before full screen
  ends did not cure it. By the library's Wayland driver the mouse was alive
  in 16 returns of 16, and the window kept its place. So on a
  Wayland desktop a library from version 2.30 on is asked for that driver
  first, and where it does not start for its own choice.
  `HALO2_PORT_WINDOW_DRIVER=x11` or `SDL_VIDEODRIVER` goes back. What it
  costs: the window has the focus 0.3 to 2.4 s after the start (0.3 to 0.9 s
  by X), and a key held through Alt+Tab and back has to be pressed again (by X the
  key's repeat brings it back after half a second). Only GNOME was tried.
  Check: `wayland`.

## Held by its title bar

On Windows, while a player holds a window by its title bar or a border, or
has its system menu open, the system keeps the messages of the window's
thread in a loop of its own until the button is up. Until round 302 of the
runtime's lane that thread was the game's, so the whole game stood still
that long. Measured with the whole game under Wine, whose own loops do the
same (a second program held the window; the machine's load 40 to 110):

| Held | The game's thread takes the events (before) | A thread of the window's own (now) |
| --- | --- | --- |
| the title bar, 8 s, in the menus | no frame for 8.1 s | the longest wait for a frame 0.4 s, as in the rest of the run |
| the system menu, 8 s | no frame for 8.2 s | the same |
| the sound meanwhile, in a map | runs dry after about 2 s, then silence until the button is up | goes on |
| the host of a system link game, 8 s | its world 7 to 8 s behind for good; the client plays on alone and is put back | goes on |
| the host, 30 s | the game splits: the client stands still for about 25 s, then each copy goes on alone, and they do not meet again | goes on, both copies in one game to its end |
| a client, 30 s | dropped after about 20 s, and it does not come back | goes on, both copies in one game to its end |
| both, 22 s, from before the countdown until after the level's load | not measured | the load ends in time on both, and they play one game to its end |

So the window has a thread of its own there (`window_system.c`). It opens
the window, takes its messages and does nothing else. The game's thread
draws each frame straight into the window, as before, so a frame is shown
no later than it was: nothing is handed over. The keys and the mouse reach
the window's common part as they come and not at the game's next read, so
they are never later than before, and the game's thread no longer spends
time asking the system's queue. What the game's side asks of the window (a
new size, full screen, the mouse taken or let go) goes to the window's
thread as a message, which the system's loops hand on too; the title is
left with it and not waited for. The window's thread never waits for the
game's.

- **The last frame** is kept, and the window's thread draws it again when
  the window is uncovered or changes its size and no frame has come for a
  tenth of a second, as while a level loads. The copy is made after the
  frame is in the window. It costs a copy of 1.2 MB a frame at 640 x 480:
  0.55 ms a frame in the whole game (three runs of 20 s each way in turn,
  under Wine, load 86 to 94).
- **The keys and buttons.** The loop takes the release of the button that
  began it, and on a PC of any key let go meanwhile, so the game would see
  them held afterwards. Everything is let go as the loop begins, and what
  is pressed or moved within it is the loop's, not the game's. That holds
  with `HALO2_PORT_WINDOW_THREAD=0` too. A key still down at the end counts
  from its next press.
- **The pointer** is the player's while the loop runs, and held again by
  the game after it.
- **The full-screen key** and the close are answered at once, whatever the
  game does.
- **A press on the title bar with the mouse still** makes the system wait
  half a second before its loop begins. Only the window's thread waits.
- **Not answering.** The system calls a program not responding when a
  window's thread takes no message for about five seconds. That can no
  longer come from a long frame or a load, so the unanswered stretches
  ("Answered within a long frame") are not counted with this thread.

`HALO2_PORT_WINDOW_COUNTS` adds a line after the others when there is such
a thread, or once the window was held:

    port window: the window's own thread: 14 messages since the last line, 0.628 ms in them; held by its title bar, a border or its menu 1 times so far, 3.003 s, 297 frames shown meanwhile

`port_window_read_status` gives the same (`own_thread`, `thread_messages`,
`thread_microseconds`, `looping`, `loops`, `loop_microseconds`,
`loop_frames`). With `HALO2_PORT_WINDOW_THREAD=0`, or where no thread can
be started (one line says so), the game's thread does it all as before.

**The other two ways.** The smaller one was tried in a scratch copy: a
timer in the system's loop that shows the last frame again and makes the
calls the game makes for its network while a level loads. The network game
then holds together for 30 s, but the host's world and sound still stand
still, its clock stays 38 s behind the client's for the rest of the game,
and the game's network code runs from within whatever call was showing the
frame. Moving the window without the system's loop would lose what the
system does at the display's edges, and leaves the menu as it was.

**Where it does not apply.** The window library, on Linux and with its DLL
on Windows, wants its window and its drawing on one thread, so nothing
changes there: on Linux the desktop moves a window by itself and the
program goes on, and on Windows with `SDL2.dll` beside the game a hold
still stops it (delete the DLL, or `HALO2_PORT_WINDOW_LIBRARY=system`).

Tested under Wine by `held`, `held-pc`, `held-old`, `close-held` and
`close-held-old`, and by every other Windows mode with the events taken by
that thread ("Tests"). Not seen on a PC yet: "What only a Windows PC can
show" in `../README.md` says what to look at.

## Where the events' time goes

Round 341's first-level run of the Windows image under Wine counted the
frames' events at 5.6 ms a frame against a showing of 0.71 ms. Round
342 split the events into their parts, measured each part alone and in
the level, and cut what the window can leave out without changing what
the game reads.

**What is counted.** Where the events are taken (at a frame, at a read
of the window's port, in an answer within a long frame), and at each, by
part:

- *the queue asked*: the call that gives the next waiting message (the
  system's own, or the library's poll), each time it gave one;
- *found empty*: the same call when it found none (the last ask of each
  taking), and, at a frame, the question whether anything waits (below);
- *messages handled*: the window's own handling of each message (the
  system's dispatch into the window's procedure, or the library's event
  turned into the window's calls);
- *the window kept*: the system backend's own checks after the queue
  (full screen kept over its display, the cut size asked again);
- *the gamepad state*: the mouse's speed sampled and the keys and buttons
  handed to the runtime through the map;
- *the title*: the frame rate set in the title ("The frame rate in the
  title"), at a frame or an answer.

The messages are counted by kind: input (keys, the mouse's buttons,
motion, the wheel), the window's own (its size, place, a repaint, the
focus, the close, a change of the display) and any other. With
`HALO2_PORT_WINDOW_COUNTS=N` a second line follows each counts line:

    port window: the events by part since the last line: at the frames (T takings, L left to the next read) the queue asked A, found empty E, messages handled H, the window kept K, the gamepad state G, the title I ms a frame (messages ...); at the reads (T takings) the queue asked ... us a read (messages ...)

`port_window_read_status` gives the same sums (`event_part_microseconds`,
`takings`, `messages`, `left_to_read`, `title_same`; "The calls").

**The calls alone under Wine** (a scratch copy of the Windows test on
Wine's own desktop with no display driver, the window open at 640 x 480,
2026-12-17, loads of 5 to 55):

| Call | Back to back | After the thread's own work (a pause of 2 to 30 ms) |
| --- | --- | --- |
| the queue asked, nothing there | 1.3 us | median 6 to 34 us, but a mean of 0.4 to 1.2 ms: one ask in ten waits 1.5 to 4 ms, the longest 5 to 10 ms |
| the queue asked, a message there | 15 to 18 us (a private message or a key) | a mean of 0.4 ms, as above |
| the same with the flag that asks the system not to yield | the same | the same (0.6 to 1.1 ms mean) |
| a wait for messages of no time | median 18 us; a mean of 48 us, and 257 us at a load of 55 | |
| the system's status of the queue (which kinds wait) | 0.4 us | 5 to 9 us mean |
| the system's call that sets the window's text | median 330 to 390 us, mean 0.8 to 1.1 ms, up to 7 to 16 ms | 8 to 20 ms within frames at a load of 55 |
| the same text again | median 370 us (Wine draws the caption again) | |

So under Wine a taking of the events costs about one wait of Wine's
own, the first ask after the thread did something else, whether it
finds a message or not; the messages themselves are about 15 us each.
What a frame's events cost under Wine is how many times they are taken,
and the title.

**In the level, before the cuts** (round 342, the Windows image under
Wine for 900 s, the first level from about 440 to 460 s; the counts from
460 s to the end, about 3,400 frames; a scratch copy of the window
posted keys, the mouse's buttons and the wheel to the window from 520 s
on a fixed schedule of the game's reads, 760 messages for the reads and
360 for the frames): the frames' events 3.84 ms a frame, of which the
title 1.98, the asks that took the posted messages 1.53 and the empty
asks 0.32; the reads' 2.23 ms a read, of which the asks with messages
1.86 ms and the empty asks 0.28 ms; the messages' own handling 1 us. In
a run without the posts for the frames (at a load of 72): the frames'
events 1.75 ms a frame, the title 1.44 of it and the empty asks 0.30.
The game read the window's port once every frame.

**The cuts:**

- **A frame's events left to the game's next read** (the system's own
  calls). When a read of the window's port took the events since the
  last frame (the game reads every frame) and the system's status of the
  queue says no message of any kind waits, the frame does not ask the
  queue: that ask would take nothing, and the read's own taking comes
  before the game reads anything. The mouse's speed is sampled at the
  frame as before, so every read's answer is the one it was. A message
  that comes after the frame is taken by the read, as it was before
  (the frame's ask was already past); a frame that finds a message
  waiting takes it, and a frame with no read since the last one takes
  the events as before. `left_to_read` counts the frames.
- **A title whose text is the same is not set again.** The rate's text
  is formatted and compared with the title as the window last set it;
  the same text is counted as given (`title_updates`, `title_same`)
  without the system's call. In a pause of the game, where the title
  reads `0.0 frames a second` for as long as it lasts, that is every
  second's call; in the level, where the rate's one decimal changes
  from second to second, few.

**In the level, after the cuts** (the same run, the same posts, beside
the run before; 3,400 frames in the same stretch, 7.56 against 7.59
frames a second): 3,080 of the 3,400 frames left their events to the
read (the 320 others found the posted messages waiting); the frames'
empty asks 0.12 ms a frame against 0.32; the frames' events 3.41 ms a
frame against 3.84; the window's events in all 42.8 ms of each second
of the level against 46.1. The reads are as they were (2.24 ms a read
against 2.23). A third run with the cuts and nothing posted, on a
quieter machine (loads of 4 to 33, 11.95 frames a second in the level):
all 3,600 frames of the level left their events to the read; the
frames' events 0.87 ms a frame, 0.86 of it the title and 0.010 the
question of the queue; the reads 33 us a read (29 of it the empty
ask).

**The same answers.** The tests' answers are the same with the cuts on
both drivers and under Wine (`events`, `input`, `answer`, `title`,
`frames` and every other mode: "Tests"), and the game reads the same
input in the level: the scratch copy wrote every one of 1,600 reads'
states (buttons, the eight analog values and the four stick axes) from
520 s, and the two runs, before and after, wrote the same 1,600 lines.

**Not cut:**

- *The read's own taking.* It is where the game's input comes from, and
  its last, empty ask is the one moment a frame where the thread is idle
  for Wine. Asking only the queue's status at the read was not tried:
  nothing here can show what Wine on a real display does when the
  thread's asks stop.
- *The title's changing text.* Once a second, 1.4 to 2.0 ms of each
  frame in the level under Wine (about 10 to 15 ms of each second, one
  call a second at 8 to 20 ms): Wine draws its own desktop's window
  caption again. Setting the title less often when the call is slow was
  tried and left out: under load the `answer` test's 2.5 s wait then
  went without its `0.0 frames a second`. The title can be left out
  altogether with `demo.py --no-title-rate`
  (`HALO2_PORT_WINDOW_TITLE_RATE=0`).
- *The flag that asks the system not to yield*, and *a wait for messages
  of no time* in place of the status: no gain, and slower than the
  status.
- *The library's pump on Linux*: it is how the library reads the
  display's events, so it is made at every frame and read, and costs
  about 1 us when nothing waits.

**The Linux backends beside it** (the same level, 780 s runs on the
Vulkan path at scale 1, nothing posted, loads of 17 to 58; the counts
from 460 s):

| Backend | Showing | Frames' events | Of them: empty asks, title | Reads | Of them: empty asks, gamepad state |
| --- | --- | --- | --- | --- | --- |
| the library's dummy driver | 0.26 to 0.31 ms | 0.010 ms | 0.006 to 0.008, 0.001 to 0.002 ms | 2.7 to 3.5 us | 0.9, 1.2 to 1.3 us |
| the library's off-screen driver | 4.6 to 5.0 ms | 0.007 to 0.014 ms | 0.005 to 0.010, 0.001 ms | 2.7 to 3.7 us | 0.8 to 1.2, 1.5 to 2.2 us |
| the system's own calls under Wine, before the cuts | 0.51 ms | 3.84 ms | 0.32, 1.98 ms | 2,226 us | 284 us (and 1,857 for the asks that took messages) |
| the same after the cuts | 0.51 ms | 3.41 ms | 0.12, 1.85 ms | 2,242 us | 328 us (1,835) |

The `events` test gives the same side by side with messages: on the
library's drivers a frame's events 4.7 to 18 us and a read's 1.4 to
2.2 us; under Wine before the cuts 0.91 to 1.0 ms a frame (the empty
asks 0.52 to 0.65), after them 0.016 ms a frame with every frame left
to the read, and 0.25 ms where the title was set.

**When the read comes.** A frame left to the read has its events taken
at the game's next read of the window's port, which comes early in the
game's next frame. A timer in a scratch copy of the window, from a
frame's events to the first read after it, in the level (from 460 s):
on Linux (the dummy driver, 2,000 reads) a mean of 0.19 ms, 98% within
0.5 ms, the longest 8.1 ms; in the Windows image under Wine (3,600
reads) a mean of 1.0 ms, 91% within 0.5 ms, the longest 26 ms; every
frame of the level had a read before the next. Before the level, 133
frames in 2,999 on Linux and 132 in 3,099 under Wine had no read before
the next frame (loading, the menus' pauses): those took their own events
as before. Should Wine on a real display show a window's drawing only at
the thread's next empty ask (nothing here can show it), that ask is now
the read's, about a millisecond after the frame's in the level.

**Read in nanoseconds (round 346).** `port_window_read_status` gives
the parts in whole microseconds cut from the window's running sums
(`event_part_microseconds`), so one taking's part of under a microsecond
can leave them unchanged: the `events` mode's check that a read's asks
and handling of six waiting events took time failed so in 1 of 25 runs
of round 344's build and 4 of 25 of round 345's (the library's
off-screen driver; once in a `--wine` run's native part at the end of
round 345). The status now also gives the same sums in whole
nanoseconds (`event_part_nanoseconds`, kept modulo 2 to the 32nd, so a
difference over less than 4.29 s of a part is exact in unsigned
arithmetic; whole numbers, not a double, since the game's objects, which
read the status too, align a double otherwise than the window's own code
does). Both tests read their parts from it, and one check more holds the
two within a microsecond of each other.

The same round's repeats of the `events` mode (40 runs of round 345's
build and 40 of this round's, taken in turn, the library's off-screen
driver, ended at UTC 20:36) failed that check in neither build, but
another one in 2 of round 345's runs: in the pause with answers, "the
rates of 0.0 frames a second after the first are the title's text
already". Most likely (the repeats kept no NOTE line, so this is read
from the code): the pause's first rate counts the frames presented since
the title's last rate; when those took about a rate's second, it can
read as the title already does (the same rate to a tenth, twice), so the
loop stopped on it, a rate that was not 0.0. The test now waits for the
pause's first rate of 0.0 and then for one more, in both test programs
(the Windows one counts the system's title calls over the whole pause,
as before), and the native NOTE line says how many rates came before the
first of 0.0 and how many of those were the title's text already.

## The calls (`window.h`)

C calling convention, no platform type, so host code and a game object
can both include the header.

| Call | What it does | Tested by |
| --- | --- | --- |
| `port_window_present(pixels, width, height, pitch, format)` | shows one presented frame (rows top first, `pitch` bytes apart; format 0x12 or 0x1e), fitted into the window as it is now ("The picture"); the first opens the window and plugs the gamepad in; takes the window's events (and shows the frame again when they changed the window's size). 1 when shown; 0 with no window, or a format it does not show, or a pitch shorter than a row, or while the window is hidden or minimised (nothing drawn: "What it does"). Call it on the presenting thread, once a frame. | `frames` (both drivers), `frame-file`, `resize`, `fullscreen`, every mode |
| `port_window_wanted()` | 1 while a window is asked for and has not failed: a caller that must read the frame back first (the Vulkan backend's image) can skip that when it is 0 | `frames`, `off`, `no-library`, `no-display` |
| `port_window_answer()` | the window answered within a long frame ("Answered within a long frame"): on the presenting thread, while the window is open and at least 50 ms since its events were last taken (by a frame, a read or an answer), takes the waiting events as a frame's are and gives the title's rate again once a second; draws nothing. 0 at once otherwise (another thread, no window, closed, too soon); 1 when it took them. The graphics device calls it at each of the game's draws (lane 4's round 363) | `answer` (both drivers), `answer` (`--wine`), `off`, `no-library`, `no-display` |
| `port_window_room()` | where the watch on the addresses stands: `PORT_WINDOW_ROOM_ENOUGH`, `_SHORT` (the held piece is given back and the game is being ended), `_ENDED` ("When the addresses run out") | `made-up-room` |
| `port_window_room_refused()` | a part's allocation was refused, said on any thread: the next frame counts it as no room | `made-up-room` (`refused`) |
| `port_window_room_driver(call)` | the graphics device's own answer: `call(PORT_WINDOW_ROOM_FITS, MB)` 1 when a piece fits, `_HOLD` holds one back, `_LET_GO` gives it back; `NULL` takes the call away (a device that goes) | `made-up-room` (`driver`) |
| `port_window_system_stand_in(name, call)` | (`window_backend.h`, Windows only, for tests) one of the system backend's five calls for the display's place and the free room, or its call that sets the window's text (round 342), or one of the calls through which a real PC does what Wine does not (round 301 of the runtime's lane), handed to a stand-in from now on (and at a later opening); `NULL` gives the system's own back, `PORT_WINDOW_SYSTEM_LACKS` says the system has no such call; 1 when the name is one of the table's | `display-fail`, `display-none`, `cut`, `events`, `pc`, `pc-old`, `pc-refused`, `session-end` (`--wine`) |
| `port_window_on_event_part(part, seconds)`, `port_window_on_message(kind)` | (`window_backend.h`, round 342) a backend's pump times each ask of its queue (`PORT_WINDOW_EVENT_ASK` when it gave a message, `PORT_WINDOW_EVENT_EMPTY` when not), each message's handling (`PORT_WINDOW_EVENT_HANDLE`) and its own checks after the queue (`PORT_WINDOW_EVENT_KEEP`), and counts each message by kind (`PORT_WINDOW_MESSAGE_...`), added where the events are being taken; and the backend's `waiting` call, 0 when its queue holds nothing now (the system's own calls; the library has none and is always pumped: "Where the events' time goes") | `events` (both drivers, and `--wine`) |
| `port_window_on_thread()`, `port_window_on_thread_message(kind, seconds)`, `port_window_on_switch()`, `port_window_on_loop(begins)` | (`window_backend.h`, round 302 of the runtime's lane) a backend whose window has a thread of its own says so once it is open, then counts each message that thread took and its handling's time, and has the full-screen key answered by the calling thread; and, with or without that thread, the system's own loop begins or ends: every key and button is let go ("Held by its title bar") | `held`, `held-pc`, `held-old` (`--wine`) |
| `port_window_system_asked_again()` | (`window_backend.h`, Windows only, for tests) how many times the system backend asked again for a size the system cut while the display read no size | `cut` (`--wine`) |
| `port_window_library_renderer()` | (`window_backend.h`) the name of the library's 2-D renderer while it draws the frames, `NULL` while the window's surface does ("Two ways to draw") | `renderer` |
| `port_window_library_keep_drawn(on)`, `port_window_library_drawn(width, height)` | (`window_backend.h`, for tests) from now on each frame the renderer draws is read back before its hand-over to the display; the last one's pixels and size, `NULL` when none was read | `renderer` |
| `port_window_smoothing(frame_width, frame_height, picture_width, picture_height, factor_x, factor_y)`, `port_window_filter_name()` | (`window_backend.h`) what a picture of a given size needs by the filter: the nearest pixel (the nearest filter, linear at the frame's own size, sharp at a whole multiple both ways), linear from the frame, or sharp with the whole factors of its first step; and the filter's name for the opening line ("Sharp or smooth pixels") | `filter`, and `filter-linear`, `filter-sharp` (`--wine`) |
| `port_window_refresh_wanted()`, `port_window_on_refresh_wait(waits, hertz)`, `port_window_on_waited(seconds)`, `port_window_clock()` | (`window_backend.h`) the wait for the display's refresh between `window.c` and a backend: asked for (`HALO2_PORT_WINDOW_VSYNC=1`); the backend's drawing waits from now on, at the rate it knows (0: not known), or no longer; a waiting hand-over's seconds, timed by the window's steady clock ("Waiting for the display's refresh") | `vsync` (six runs), `vsync` (`--wine`) |
| `port_window_read_status(status)` | what the window is doing: off, open, failed or closed, its inside's size and the scale, the last frame's size, the picture's place and size, full screen, whether the player gave the window its size, the full-screen switches, the frames shown again and the times full screen was put over its display again ("Full screen and the display's size"), the gamepad port and the port left to a gamepad script ("A gamepad script beside the window"), focus and capture, frames, events and reads counted, the library's number for the window, the library and driver, the window's own time by part ("The window's own cost"), the showing's parts (`copy_microseconds`, `draw_microseconds`, `handover_microseconds`: "The window's own cost"), the frames not drawn (`undrawn`: the window hidden or minimised), and the wait for the display's refresh (`refresh_wait`, `refresh_hertz`, and `wait_microseconds`, the hand-overs' time while the wait is on: "Waiting for the display's refresh"), and the frame rate in the title (`title_rate`, `title_updates`, the last rate's `title_frames` and `title_microseconds`, and the `title` as the window last set it: "The frame rate in the title"), whether the player's close hid the window (`hidden_at_close`), and the answers within frames and their time (`answers`, `answer_microseconds`: "Answered within a long frame"), and the events by where they were taken and by part (`event_part_microseconds`, `takings`, `messages`, the frames left to the game's next read `left_to_read`, and of the title's rates those whose text the title already read, `title_same`: "Where the events' time goes"), how long the window went unanswered (`unanswered_longest_microseconds`, `unanswered_half_seconds`: "Answered within a long frame"; round 343), and the scripted keyboard and mouse's steps read, made and left out (`key_script_steps`, `key_script_made`, `key_script_refused`: "A scripted keyboard and mouse"; round 343) | every mode; `resize`, `fullscreen`, `cost`, `vsync`, `title`, `close-handler`, `answer`, `events`, `keys` |

## Tests

    python3 port/window/test.py
    python3 port/window/test.py --frame-file run/frame.bmp --scale 2
    python3 port/window/test.py --wine
    python3 port/window/test.py --only keys,made-up-room      # these alone, with what they need

`--only` takes the names below and the parts `screen`, `made-up`, `play`,
`demo` and `windows-room`, several with commas or one after another; a name
that nothing has is a failure, so a word misspelled does not pass. The last
line then says that it was not the whole test.

`test.py` (Python 3, standard library only, from the worktree root)
builds the window's C files with the port's clang command for the 32-bit
Linux host (its `RUNTIME_CC`, which `port/link.py` also reads), the test
as a game object (`port/probe.py`'s command, `<xtl.h>`), links them with
the runtime's host code and runs one mode a process. **No window ever
reaches a display:** each run has the library's off-screen or dummy video
driver, no `DISPLAY` or `WAYLAND_DISPLAY`, and an empty runtime folder,
and `test.py` refuses any other driver. The test presents frames as the
graphics device would and reads them back from the library's surface of
the window (every mode but `renderer` and `filter` draws there:
`HALO2_PORT_WINDOW_RENDERER=surface`), or, in the `renderer` and
`filter` modes when a renderer draws, from the renderer's drawing just
before its hand-over to the display; it puts keyboard, mouse and window events in the library's
own event queue and reads the gamepad through the same four input calls
the game makes (start the devices, poll for changes, open a port, read
its state).

| Mode | What it checks |
| --- | --- |
| `off` | without the switch: no frame shown, no gamepad, the library never loaded (the process's memory map), nothing said |
| `no-library` | the library's file not there: no window, no gamepad, one line, the run goes on. Since round 345 also the state file (`HALO2_PORT_WINDOW_STATE_FILE`): one line, `none: ` and the line's words; and once more with a state file that cannot be written (a folder that is not there): one line more says so, nothing is made, the run goes on. `off` writes no state file, and `frames` (both drivers) writes `open: ` and the opening line's words once, after all its frames ("Whether the window opened") |
| `no-display` | the library's X11 driver with no display: the same, the line says "no display"; the state file `none: ` and the same words |
| `frames` | (off-screen and dummy drivers, scale 2) the window's size, every pixel of three frames read back (a pitch with room after the rows, both formats, a smaller frame resizing the window), a format not shown and a short pitch refused, 300 more frames; the display's screen saver held off while the window is open; the window hidden by the library's own call (the test's drivers cannot minimise a window, and hidden is the same to the window): 10 frames, none drawn and each counted as not drawn, the surface left as it was, a key's press still taken; shown again, the next frame drawn whole |
| `input` | (both drivers) the gamepad's port and insertion, every default key and button, keys reaching the read with no frame between, both halves held, a key and a button tapped between two reads held at the next one and let go at the one after, the mouse's motion past the dead zone, slower motion smaller, a still mouse centred, the wheel's press over two hand-overs, the focus lost letting go of everything (a key that went down just before it too) and the capture, the focus back |
| `script`, `script-first`, `script-missing` | a gamepad script (the runtime's own, holding start from 0.3 s to 0.9 s) beside the window: the window takes port 1 and leaves port 0 to the script, when it opens before the game's input start (the whole game's order) and after it; the game sees both gamepads come and none go; over 1.5 s of frames every 10 ms the script's start reaches the game in port 0 and is let go again while the window's port stays at rest, and a key reaches the window's port and not the script's; the opening line names both ports. A script whose file is not there: the window takes port 0, only its gamepad comes |
| `keys`, `keys-missing` | (round 343, both drivers; "A scripted keyboard and mouse") the window's scripted keyboard and mouse in port 1 beside the runtime's scripted gamepad in port 0, `test.py` writing both scripts from one list of 42 steps on the game's reads (each gamepad press and the default map's key for it): the window reads its script (54 steps, 8 lines it cannot read each left out with a line that says why); a frame every 10 ms and after each a read of both ports: every read gives the game the same state in both (a stick's low end -32768 from a key and -32767 from the gamepad script allowed), the keys reach all eight digital buttons, all eight analog buttons at 255, both ends of each stick axis, both triggers at once and A with the left stick up; then the steps with no twin, by runs of reads: the mouse at 500 pixels a second right (the right stick's x at 20883 at every one of the ten reads, the first and the last too) and at 250 up (14941 at every read), a wheel notch up and one down (Y for two reads each), the map's second keys (two reads each), a press timed and held in seconds; the gamepad script's port at rest meanwhile; a line for each step as it is made, for each press's release and for the last step. `keys-missing`: a key script that cannot be read is said once and the window opens as without one |
| `walk` | (round 344; "The map", the walk key) keys through the library's event queue, read as the game reads its gamepad: the walk key alone holds nothing; with W the left stick is up at the value the setting gives (9000 + part x 23767, cut to a whole number, worked out by `test.py`), at the next read too; with W and D, and with S and A, both axes at that part; W with S centres the axis; the walk key let go with S and A down puts the stick at its end, the right shift is no walk key, and the walk key down again gives the part again; with it down the right stick's keys keep the stick's end and the buttons, the pad's directions and the triggers are as without it; tapped between two reads while W is down it counts for exactly that read; the focus lost with it down lets go of everything, and W alone after the focus is back is the stick's end. Runs: the default map and half on both drivers (20883); `HALO2_PORT_WINDOW_WALK` at 0.25 (14941), 0.1 (11376), 0.999 (32743) and 1 (32767, the end); five values it refuses (`2`, `0`, `half`, `-0.5`, `0.5x`), each with one line and the half; a map whose walk key is caps lock, with the mouse's motion on `walk` left out with one line; a map with no walk key (left shift does nothing: the end). The `keys` mode's twins hold the walk key against the gamepad script's stick at the same number |
| `late-input` | the whole game's order: the window opens at the first frame and the game starts its input after it, so another backend's start takes the runtime's own call before a read; the window's call is kept for its port alone (`port_gamepad_port_calls`), so both reads of that port go through it. A held key reaches the game's read after the frame's events and stays until the next frame's; a key and a button tapped within one frame read as held for that frame and let go after the next; a wheel notch is held for two frames |
| `map`, `map-file` | the last keyboard line rules over an earlier one and a gamepad line, keys and buttons it does not bind do nothing, `keyN`, `mouse5`, a turned-round axis, two pairs reported; a map file's line; with the library named by a long path (`map-file`'s run loads it through a link to the host's own 32-bit library, found in the system's library list, in a deep folder), the opening line names its file alone and keeps the version and the video driver |
| `beside` | a gamepad of the event-device backend (a pipe, `port_evdev_attach`) beside the keyboard's port: each reads its own |
| `beside-first` | the same with `HALO2_PORT_WINDOW_PLAYER=first` (round 353): the gamepad gets the keyboard's port and the game reads both from it; a key let go leaves the gamepad's button held; a notch of the wheel is two reads long while the gamepad's own buttons change between the reads; the gamepad pulled out empties the port, and the next key plugs it in again |
| `cost` | (dummy driver at scale 1 and 2, off-screen at 2, and off-screen at 2 with the default `auto`, which takes its accelerated renderer where the host has one) 240 frames of the game's size and 2,000 reads, timed from outside the calls and by the window's own account: the account lies inside the calls' time and is most of it, the opening is counted apart, every frame and read is counted, `HALO2_PORT_WINDOW_COUNTS` prints its line; the numbers are printed and kept in `summary.txt` (the checks are of the account, not of the speed); since round 341 also the showing's parts: they lie inside the showing and the frame's copy is never nothing, and a line gives each part a frame |
| `identical` | (round 341; the dummy driver's surface at scales 1 to 4, the off-screen driver's at 1 and 2, the default renderer at 1 to 3, which is the off-screen driver's accelerated one here, and the library's software renderer at 1 and 2) every presented picture byte for byte: frames of noise, their fourth bytes and their rows' room noise too, both formats, at the window's first size, at two of the player's sizes with bars (above and below, at the sides), at the first size again (no bars where bars were drawn) and a frame of another size the window follows; after each one the whole picture as drawn is read: the surface's every byte (the picture's pixels the frame's nearest with the fourth byte opaque, the bars black and opaque) or the renderer's read-back by its colours (a tie on an edge between two frame pixels allowed off whole scales). A checksum of each picture's bytes goes to `summary.txt`, so two builds of the window can be held against each other on the same frames ("A frame's hand-off to the window") |
| `rate` | (dummy driver) 90 frames a pause of 10 ms apart with `HALO2_PORT_WINDOW_COUNTS=30`: a line every 30 frames, each with the frames a second over its own 30; no line gives more than the pause allows (the first line's 30 frames have 29 pauses, the others 30, which no busy host can change), and each agrees with the test's own clock for the same frames within a quarter |
| `summary` | (dummy driver) six frames made by rules with `HALO2_PORT_WINDOW_COUNTS=1`: a black frame, a frame with one colour byte at 1, a pattern of the pixel's place twice (with other fourth bytes, other room after the rows and the other format the second time), the pattern at another size, and a frame with three pixels lit in one colour byte each (the blue, the green, the red). Each frame's line is held against numbers `test.py` works out itself in Python from the rule: the frame's number and size, the pixels not black (0, 1, 3, and its own count of the pattern's), the checksum; the same picture gives the same line whatever its fourth bytes, row room and format, and each other picture a checksum of its own; the seconds since the window opened start at the first frame and grow by at least the test's pause after each frame |
| `resize` | (dummy and off-screen drivers, scale 2; and on the dummy driver with `HALO2_PORT_WINDOW_FIT=whole` and with `HALO2_PORT_WINDOW_ASPECT=16:9`) the window opens at its natural size and follows a frame of another size; the player's sizes (made through the library's own size call, as the window system's would be): 1000 x 500, 400 x 700, 200 x 150 (smaller than the frame), 1001 x 777, every pixel of the picture and the bars checked against the rule of "The picture", a frame of another shape fitted again, the player's resize just before a frame of another size kept; a change of size or an uncovered part in a frame's events shows the frame again at once (and nothing else does); the frames' size given back by the player: the window follows them again |
| `fullscreen` | (both drivers, and `fullscreen-start`, `fullscreen-key` on the dummy driver) F11: full screen at the display's size, the picture fitted with bars, every pixel; F11 and its release never reach the game; a frame of another size there fitted again; F11 again: the window's own size back; Alt+Enter both ways with Enter not reaching the game, the right Alt with the keypad's Enter, Enter alone A again; two presses between frames leave it as it was; the focus lost with the key down. `HALO2_PORT_WINDOW_FULLSCREEN=1`: full screen from the first frame (and the opening line says so; with `HALO2_PORT_WINDOW_COUNTS=1` the picture lines give the place, full screen and the switches after each frame); `HALO2_PORT_WINDOW_FULLSCREEN_KEY=f10` and `none` |
| `renderer` | the two ways to draw ("Two ways to draw"), at scale 4, each picture read back as the window draws it (the renderer's before its hand-over, the surface's from the surface) and checked pixel for pixel against the rule of "The picture", a renderer's ties on the edges between frame pixels allowed (counted, none at a whole scale): first, apart from the window's code, whether the library's off-screen driver makes an accelerated renderer on this host (it does here: OpenGL on Mesa's llvmpipe); then `auto` unset and by name, `accelerated`, `software`, `surface` and an unknown word on the drivers where each means something: the way to draw is the one expected (the off-screen driver's accelerated renderer for `auto` and `accelerated` where the host has one; the surface on the dummy driver, which has none, with one line for `accelerated` and none for `auto`; the library's software renderer for `software` on both drivers; one line for the unknown word, then `auto`), the window's line names the renderer while one draws and none while the surface does; the frame with room after its rows and its fourth byte set, the other format, a frame of half the size (the window follows it, the texture made again) and back, the player's sizes (1000 x 500, bars where the frame before had its picture black again, 400 x 700, 200 x 150, 1001 x 777), a change of size in the events and the renderer's lost device and lost targets (each shows the frame again at once, right), full screen by F11 and a frame of another size there, the way back, 200 frames more and the drawing still right with the renderer still drawing; hidden, a frame not drawn; shown again, the next drawn right |
| `lost` | (round 301 of the runtime's lane) the library's software renderer behind `window_test_lost.c`, which makes it fail: five frames it fails are left out, counted as not drawn, and the next is drawn by it, right; it fails for four seconds without the focus, as behind a locked screen, and draws again; it fails for three seconds with the focus and is given up, with one line, and the surface draws the picture right |
| `made-up` | nothing outside the window's own files is real (lane 1's round 273), so these run on a host with no window library too. `window_test_library.c`: the mouse with and without the focus and scripted, a map file with an editor's mark or without a keyboard line, 40 different lines each said once, hours of play, every call of the library missing or failing in turn, a renderer that tells no size, a surface that takes no frame, a library that cannot be loaded and why. `window_test_system.c`: full screen from a maximised window and back, from a display that has gone, the pointer's room when the window has no inside, and the window held by its title bar or its menu meanwhile; with the placement calls there, missing and refused, each with the window on a thread of its own, on the presenting thread, and with the test's marks (`HALO2_PORT_WINDOW_THREAD` = `1`, `0`, `wait`). Round 355, `window_test_library.c` with the game's options and requests made up: a key script written on while it is played (half a line, a line that cannot be read, steps by the hundred); the window closed in a campaign level by the library's event and by the script, told twice by one library, closed again, in the menus, in a split screen game, in a loading screen (whose level then comes) and in the opening films; and a PC that sleeps eight hours with a key held, the mouse moving and a close on its way |
| `made-up-room` | `window_room.c` with a made-up game, a clock of the test's own and the program's addresses really taken (`window_test_room.c`; with `--wine` the Windows program too): off, a setting that cannot be read, a campaign level left and closed after its save, one that does not leave, a split screen game played on and ended, the menus, a refused allocation, a driver's own answer, eight hours' sleep in the middle of the wait; and the player's close: the level left and saved first, a second close, the menus, a level that does not leave, `HALO2_PORT_WINDOW_CLOSE=now`, the watch off |
| `made-up-threads` | the same two programs built as 64-bit ones with the compiler's race detector: three threads that draw, read and ask while the window opens and after; and frames, titles and full-screen switches on one thread while the window's own takes the player's messages. A note instead when the compiler has no detector on this host |
| `filter` | the picture's filter ("Sharp or smooth pixels"), each run at scale 4 with frames of noise (each colour byte of each pixel from a hash of its place, so a blend of the wrong pixels or at a place half a pixel out is tens of steps from the rule): `linear` and `sharp` drawn by the window's surface (the dummy and the off-screen driver), the off-screen driver's accelerated renderer and the library's software renderer; `sharp` with `HALO2_PORT_WINDOW_ASPECT=16:9` on the surface and the accelerated renderer; `nearest` by the accelerated renderer (the `renderer` mode's rule); an unknown word (one line, then the nearest pixel). Each: the way to draw the one expected; the frame at scale 4, the player's 1000 x 500, 720 x 540, 960 x 720, 400 x 700, 200 x 150, 1001 x 777, 1280 x 400 and 641 x 960 (whole and other factors, `sharp`'s factor 1 to 3, smaller than the frame, a pixel over twice the frame), frames of 640 x 480 and 160 x 120 in the player's 1000 x 750, the renderer's lost device and lost targets, full screen by F11 and back: every pixel read back as the window draws it against the blend worked out again by the test from "Sharp or smooth pixels" (the window's own drawing within half a step of the rule at its place rounded to a 256th; an accelerated renderer within 4 of the exact blend, 1.6 on llvmpipe here; the library's software renderer within 10, 8 here in about one pixel of a hundred, from its coarser weights), the bars black; the renderer drew to the end; the opening line names the filter (`, filter sharp`) and names none for `nearest` |
| `vsync` | the wait for the display's refresh ("Waiting for the display's refresh"), at scale 2 with a line of counts every 10 frames, 31 frames of 320 x 240 one after another: `HALO2_PORT_WINDOW_VSYNC=1` with the library's software renderer on the dummy and the off-screen driver (the wait taken, the rate the library tells said, and timed: the 30 frames after the first come no faster than the display's refresh by the test's clock, and nine tenths of that in the window's hand-overs), with the off-screen driver's accelerated renderer (the wait taken; its buffer is never shown, so the time is not checked) and with the window's surface (no wait, one line says the surface cannot wait); `0` and an unknown word with the software renderer (no wait; the word said once). Each: the way to draw the one expected, the rate told the one the library gives for the window's display (asked apart from the window's code), the hand-overs' time counted apart within the showing's and none without the wait, the opening line names the wait and the rate only while the drawing waits, the three lines of counts end with the hand-overs' time a frame since the line before (within the line's showing) only while the wait is asked for; hidden, five frames not drawn and no wait; shown again, drawn right and the wait as before |
| `title` | the game's frame rate in the title ("The frame rate in the title"), 260 frames of 640 x 480 a pause of 10 ms apart, the last 110 with the window hidden: `HALO2_PORT_WINDOW_TITLE_RATE=1` on the dummy and the off-screen driver (each time the status says the title had a new rate: the title reads `Halo 2 (native port), R frames a second` with R the window's frames over its seconds to one decimal, the library's own reading of the window's title is the same, the rate counts exactly the frames the test handed over since the one before (the first: since the window opened, its first frame too), the hidden window's frames as well; at least two rates in the 2.6 s, the first not before about a second, none within 0.9 s of another, none more than 2 s apart by the test's clock; no rate after the first above one frame a pause, each within a quarter of the test's own count over its clock), unset, `0` and an unknown word (the title the window's own all along, as the library reads it; the word said once). Each: every frame handed over, the hidden ones not drawn; the opening line names the rate in the title only when it is on; no line says the library lacks the call |
| `scale` | `HALO2_PORT_WINDOW_SCALE=auto` (160 x 120 and 320 x 240 frames on the dummy driver, the game's 640 x 480 on the off-screen one; both drivers give a usable area of 1024 x 768, so 1008 x 704 of free room): the scale is the largest whole one whose window fits the room, worked out again by the test from the library's usable area (5, 2 and 1 here: for 320 x 240, scale 3 at 720 high would fit only without the frame's allowance), the window that size and the picture in it, the opening line says so with the same room; a frame of half the size later: the window follows it at the same scale |
| `close`, `quit` | the window's close and the library's quit: one line, then the program ends by the interrupt signal |
| `answer` | `port_window_answer` ("Answered within a long frame"), on both drivers with `HALO2_PORT_WINDOW_TITLE_RATE=1`: with no frame and no read, 50 ms after the last events, an answer takes a key and a button waiting (the events counted, no read) and the game's next read has them; 100 calls back to back take nothing (at most 5 allowed for a call the host held up); a call on another thread takes nothing; an answer at once after a frame, or after a read, takes nothing; a 2.5 s wait with the call every 20 ms: 25 to 50 answers, the first rate given within it counting just the frames handed before it, and the title given again at `0.0 frames a second` with no frame counted; the keys let go within it read as let go; W, Q and the left button each pressed and let go, two notches of the wheel and a motion of the mouse, all early in a frame of 1.2 s answered every 20 ms (lane 12's round 313): the next read has the three held and the view turning, the one after it the three let go, and the notches are two presses of two reads each; the close taken by an answer (the program's own interrupt handler set): the handler runs once, the window closed and hidden; an answer after it does nothing, and (round 346) 1000 answers after it read no clock and take no lock. `off`, `no-library` and `no-display` check that it does nothing with no window; since round 346 `off`, `no-library` and `no-display` also check that 1000 such answers read no clock and take no lock: the Linux test program is linked with the linker's wrapping of the host's clock call and its lock call (`window_test_calls.c`), which count each call on the calling thread, so no time is measured; first a read of the window's status shows the counts move ("Answered within a long frame") |
| `events` | (round 342, both drivers, with `HALO2_PORT_WINDOW_TITLE_RATE=1` and a line of counts every 40 frames; "Where the events' time goes") 80 frames each followed by a read, 15 ms apart: every frame and every read took the events once, the parts lie inside the frames' and the reads' times, the empty asks and the gamepad state took time, the title was set within the frames' events; W, D, the left button, a motion, a repaint of the window and an event of no kind the window knows put in the queue, then a read: it takes 4 input, 1 of the window's own and 1 other, and gives the left stick up and right and the right trigger as the `input` mode does; their releases, then a frame: it takes the 3 input and the next read holds nothing; a pause with an answer every 20 ms: the rates of `0.0 frames a second` after the first are the title's text already, given without the library's call, and the library keeps that title (since round 346 the test waits for the pause's first rate of 0.0 and then one more: "Read in nanoseconds"); `test.py` reads the two lines of counts and the two of the events by part (40 frames each, none left to the read). Since round 346 the parts are read in nanoseconds (`event_part_nanoseconds`), and one check more holds them within a microsecond of the whole microseconds: the read's asks and handling of the six events can take under a microsecond together, which the whole microseconds, cut from running sums, could lose ("Where the events' time goes") |
| `close-handler`, `quit-handler` | the same in a program that sets its own handler of the interrupt signal before the window opens (as a start-up may), the close on the off-screen and the dummy driver, the quit on the off-screen one: the library leaves the handler in place when it starts; with the window focused and W, the left button, a wheel notch and the mouse's motion all reaching the game's read, the close (followed, in the same turn of the queue, by D, the right button, the full-screen key and the focus back): the handler runs once and the call comes back to the program; the window closed and hidden (the library's own flags, and `hidden_at_close`), the mouse let go and not asked for again, no full-screen switch, the game's read nothing held; a frame after it not shown nor counted, no event taken, `port_window_wanted` 0, nothing held at later reads, no second interrupt at a second close, the gamepad still plugged in; one line of the window's and one of the runtime's; the program then ends by itself |
| `frame-file` | (`--frame-file`) a frame file of the graphics device shown pixel for pixel |
| `demo` | (no build, no run) `demo.py`'s controls table holds the default map's pairs, all of them, and names the full-screen keys; its dry run sets the window on at the largest scale that fits the display (`auto`), passes `--scale 3` on as it is and refuses `--scale 0`, adds no compile flag to the link, sets full screen only with `--fullscreen`, `HALO2_PORT_WINDOW_RENDERER` only with `--renderer` (and refuses a word that is not one of its four), takes the sound's switch and a scripted gamepad out, refuses to start with no display, and with `--driver dummy` takes the display's variable out; the tree: it builds in the tree itself when the graphics device calls the window, and where it does not (a made-up tree) a run is refused with one line and nothing built while the dry run says so; the first level: the link's stand-in for stop 8 passed once while the tree's link offers it (read with the link's own reader, and both forms of the file's test), left out with `--no-stand-ins`, not doubled when given after `--`; where the game source fills the block itself (made-up game files in a made-up tree whose link offers the stand-in): a registration's record that takes `&g_484b38` found with its file and line, in `src/*.cpp` and in `include/*.h`, and not in a comment, a string, a logical and, a field's address through it or a longer name; the dry run then leaves the stand-in out and names the place, passes it with only the look-alikes, and passes one given after `--` once, as given, with one note that the game's own block is then not made; the physics library's start-up values: `--xbe`'s file set as `HALO2_PORT_XBE`, a file that is not there refused, the environment's passed through, the loader's own find at the data folder's root named, none found said (stop 9), a tree with no loader said (made-up empty files only); the sound: off without `--sound` (its switch, its wave file and its queue taken out), `--sound` sets the auto output with the largest queue the tree's sound takes up to 1000 ms where the tree's sound device has its own clock and 2000 ms where it does not (the limits read from `port/sound/host_output.c` and the clock from `port/sound/mixer.c`, each checked against the test's own reading; in made-up trees: 1000 with the clock, the tree's most below that, 2000 without it or with the clock's setting at 0) and takes the wave file out, an output and a queue named are passed on, the environment's queue kept unless `--sound-queue` is given, a queue outside the limits or not a number, a queue without `--sound` and an unknown output refused; another tree's limits (lane 11's queue up to 10000 ms) taken, its own when the file cannot be read; where the tree's host output marks its own default as measured for the whole game (`whole_game_queue_ms` in `port/sound/host_output.c`; this tree's reading checked against the test's own, then made-up trees: the name and its number read, a look-alike name not), no queue set and the output's own default named in the dry run's sound line, for the Windows image after `--` (`--windows`, `--windows-run=N`) and `--sound windows` as on Linux, the environment's queue and `--sound-queue` still ruling, and a tree without the name keeping 1000 ms (2000 without the clock) for the windows output too; the window's and the sound's lines and the first level's (the link's stand-in, the loader's word on the start-up values) picked out of a made-up run log, from the run's log and the Windows program's, each only when written since the run began; how a run ended: the link's own note picked out of made-up reports in the link's words (a fault, a signal, Ctrl+C, the time limit in both its forms, an exit, a missing function, the Windows program's status row; none from a report that does not say, from a later row or from a note that only holds the words), and the link's `ended` row read whole before the first line's note (a signal's note with the runtime's refusal after it; an empty row passed over), with the `end` row's words after a time limit's, what `demo.py` adds to it (stop 9 and `--xbe` only after a memory fault in a run whose loader found no start-up values; the close only after the interrupt signal in a run whose window said it was closed; `--seconds` at the time limit), the reports read only when written since the run began, and end to end with a stand-in link in a made-up tree: after a run that stops in a fault `demo.py`'s last three lines are the heading, the link's note and the hint, and after a link that fails before any run nothing is said of an older run's end; its ways out, with stand-ins for the link and the game: an interrupt sent to its process group reaches the game alone and the link goes on to its own end; with a link that starts the game with the interrupt ignored and ends the run itself (lane 7's since its round 322) it reaches the link, which ends the game as at its time limit and goes on to its own end; and with no game yet it stops the link; the frames table: one row for each frame line of the window's counts with the frames a second since the row before (none in the first row), a black frame and the same picture twice told by their columns, a line that only looks like a frame line left out, the frame lines kept out of the window's first and last four lines; a table of 90 rows cut to its first 20 and last 40 with a line that says 30 rows were left out; the run's stretches: rows in a row that are black, the same picture or changing pictures (split where the share lit moves by more than 10 points from the row before, and not by a slow drift of less each row), each with its frames, seconds, rows, frames a second from the row before it (from the window's opening for the first, worked out again by the test) and its least and most share of pixels not black (a few lit pixels said as under a tenth of a percent, not none), 50 stretches cut to their first and last 20 with a line that says 10 were left out; the whole table as tab-separated text, a row for each line of counts with what it shows; `--frames LOG` on made-up logs (the whole table of 90 rows and its stretches; a log with no lines of counts status 1, one that cannot be read status 2, the others still printed); and after a made-up run (a run's log and a Windows program's beside the link's report) the stretches after the table, the whole table written beside each log and named, and the run's end still said last; a made-up long run whose standard error the link cut (its last part in `run.log`, the whole in `run-stderr.txt`, named in the stream's heading): the stream read whole after the run and with `--frames` and said so, the opening line, all 30 frames, the loader's line and the stop-9 hint after a fault there, and a whole file older than the run or not ending with the kept part not read; the same for a made-up long Windows run (its last part in `windows/run.log` under a heading that does not say so, the program's whole stream with its carriage returns in `windows/run/stderr.txt`, with and without Wine's own stream after it in the log): the stream read whole, all 30 frames and the opening line, the standard output that was not cut left as it is, and a whole file older than the run or not ending with the kept part not read; whether the window opens (round 345, "Whether the window opened"; made-up library files, an ELF header alone each, so it reads the same on any host): a file's kind from its header (32-bit x86, 64-bit x86, another machine's; none for a text file or no file), the search for the library's 32-bit form in 11 cases (a 32-bit file after a 64-bit one in the folders, the loader's cache first, `LD_LIBRARY_PATH` first, only the 64-bit form named once though a link leads to it too, only another machine's, none, `HALO2_PORT_WINDOW_LIBRARY` naming a 32-bit file, a 64-bit one, no file, another name searched, and `system`), this host's loader cache as `ldconfig -p` lists it, the state file's line (taken only once whole; another word or no file is nothing yet), the word to a player for each reason the window gives, the dry run's line on the library found on this host (or none: the same as the search gives) and on the state file, its line without the library (a run would stop there, exit 0), no state file with `--windows-run` after `--`; a run without the library refused before the link starts (exit 2, what to install); and end to end with a stand-in link in a made-up tree whose stand-in game writes the state file: a window that could not open said at once, the run ended as Ctrl+C ends it (the link's report: interrupted, well before the game's 30 s), why and what to install last of all, status 4; an open window's line printed and the run left to its own end; a line with no end yet not taken. The console kept between runs (round 346, "Kept between runs"): what a folder of made-up drives holds (its drive folders, not a loose file or a link; their files, bytes, and bytes on disk apart: a sparse file of 3 MB holds none); the dry run's line and the link's `--port-root build/port/window-drives --keep-run-files`; `--root DIR` there instead, `--fresh` with no folder given to the link, the two together refused, no folder made by a dry run; the note for `--windows-run` after `--`; and with a stand-in link in a made-up tree (it writes a line more on drive z and a sparse file on drive u each run, and counts the drives' files before it): a second run finds the first's files, both runs' lines say what the folder holds, `--fresh` leaves the folder as it was and its own drives are emptied, and a run while the folder's lock is held (by the test; by a running `demo.py` whose stand-in game goes on 3 s) is refused before the link starts (exit 2) while the holder goes on to its end; the dry run says a run would stop there. Since round 347 also what draws the game ("Which graphics card draws"), against a stand-in for the host's Vulkan loader whose devices the environment makes up (`window_test_vulkan.c`): the program that lists the devices builds with no warning as a 32-bit one; the devices in the loader's order, the first 16; why there are none (no loader, no driver, no device) and that they are not known when a driver faults or never answers; the device a run takes in 12 cases, and the graphics device's own rule still in its words; the dry run's line, `--card`, the environment's name, `--cards`, a run refused for a name no device has; the host's cards from a made-up kernel list and its drivers from made-up manifests; what to install for each maker; and the graphics device's line after a run; (round 348) the Windows program's run: with `--windows-run` after `--` the link given no `--run`, the kept drives and the state file, no word on the Linux program's library or graphics device, both programs with `--seconds`; with a stand-in link each window's state read and printed in its turn (the Linux one's told apart when the Windows program's never came), a Windows window that could not open told in the system's own terms and not the Linux library's, and Ctrl+C reaching the link and the Windows program (a stand-in that maps a file of the image's name); a game still running on the kept drives with no `demo.py` found by its settings (a Linux path or Wine's) and its image, not one on another folder nor another program, and a new run refused; `--windows-folder` with a stand-in link: the program, the start file with the options given and the guide with every control, in Windows's line ends, the folder's other files left alone, nothing made by the dry run, by a link that fails or by one that makes no program, and what means nothing there refused |
| `windows` | (`--wine`) the Windows backend on the system's own calls, under Wine with no display (below) |

Also: the window's C files compile for Windows with the port's Windows
command (as `port/link.py`'s Windows mode builds them, over the runtime's
host layer headers), no object imports a library or system window call
(all are loaded by name), and every name the window defines begins with
`port_window_`. On a host without the library the modes that need it
are reported as skipped and the rest pass. The off-screen driver probes
the host's EGL when it starts and may write two lines of its own on the
standard error; it shows nothing.

**The Windows backend under Wine, with no display (`--wine`).** Wine's
ordinary desktop has no display driver on a host without a display, and
the system refuses every window there. A desktop of Wine's own that is
asked for with no display driver (`explorer /desktop=NAME,SIZE,null`)
does open windows: they take drawing, give their pixels back and get the
messages posted to them, and nothing reaches any display. `test.py
--wine` links the window's Windows objects and `window_test_windows.c`
(plain C over the runtime's host layer, the runtime's four gamepad calls
as stand-ins that keep the state the window hands over) with the
runtime's `host_windows.c` and the port's Windows start-up, against
import libraries made from the export lists of Wine's DLLs. First "play"
(round 348): the start file of `demo.py --windows-folder`, by Wine's own
command interpreter, from folders whose names have spaces and
parentheses, with the test program in the game's place (it writes the
settings it was given and ends as asked): the data's folder given as the
start file's argument, or the `maps` folder beside it; the settings the
game gets (the data's folder, `drives` beside the start file, a setting
made before kept as it was); what the start file says after an end of the
game's own, a close with the Vulkan drawing off, a fault without the
start-up values and an end with another status, each with the status
passed on; a second start while the game runs refused, and the first
one's words after it whole; and with no folder, or one without `maps`,
the game not started and what to give said. One case more (round 306) has
a window's line and a log that name a folder with letters of three
languages, on a console with another code page (850): every letter must
read right there, and the console's page be 850 again after. What a
console shows depends on its page and a file does not, so that case alone
runs on a terminal, which Wine takes for the program's console, and the
test reads the terminal. It and the case with lines on the data's folder
are left out, with a note, where the start file has no such lines yet
(lane 7's round 347). Then
twenty-five modes: `no-display` on the ordinary desktop (the system refuses the
window: one line, the run goes on, no gamepad plugged in; the line names
both backends, the library's DLL first), and on the desktop without a
driver `frames` (the system backend opens after the library's DLL is not
found, the window's inside is the frame's size times the scale, every
pixel of three frames read back from the window, a resize, a format and
a pitch refused, 100 more frames; with a line of counts every 50
frames, the frame lines of frames 50 and 100 give the frame's size and
the count of pixels not black and the checksum that `test.py` works out
itself for the frame the program made; the process marked aware of the
display's density when the window opens and not before, the display
kept on by the opening thread's execution state; when the window's
first frame or its size, or the resize, fails a check, a note gives what
the system says of the window then: its inside, its outer rectangle,
whether it is minimised, and the desktop's size), `input` (keys by their scan codes,
also the extended ones, a repeat left out, the three buttons, the wheel,
the focus lost and back with the capture held and let go), `resize` (the
window has a frame the player can drag; it follows a frame of another
size; the player's size made with the system's own size call, every
pixel of the picture and its bars read back; F11 and Alt+Enter, sent as
the system sends them, switch full screen (the window without its frame
over the whole display) and back to the window's frame, size and place,
the keys never reaching the game; Alt pressed and let go alone does not
hold the window's messages in the system menu's loop), `scale-auto`
(`HALO2_PORT_WINDOW_SCALE=auto` with a 320 x 248 frame: the scale is the
largest whole one whose window and frame fit the work area, worked out
again by the test from the system's work area and frame size; 2 there,
in a work area of 1024 x 768 with a frame of 8 x 34, where 3 would fit
only without the frame; the window lies inside the work area, centred), `fullscreen-display`
(full screen kept over the display's own size, "Full screen and the
display's size"; a minimised window draws nothing, each frame counted as
not drawn; its hold starts a second program, the `display` mode, on
another desktop), `display-fail` and `display-none` (each display reading
made to fail, the same section), `filter-linear` and `filter-sharp` (the
`filter` mode with that word: a 160 x 120 frame of noise at scale 2 and
in the player's 360 x 270, 500 x 360, 333 x 250 and 130 x 100, every
pixel read back from the window and held within half a step of the
blend worked out again by the test; the opening line names the filter),
`vsync` (the `frames` mode with `HALO2_PORT_WINDOW_VSYNC=1`: one line
says the system's own calls add no wait for the display's refresh, the
opening line names none, and the two lines of counts end with no time
waiting), `title` (`HALO2_PORT_WINDOW_TITLE_RATE=1`: 160 frames 10 ms
apart, the last 50 with the window minimised; each new rate's title in
its form, the system's own reading of the window's text the same, the
frames counted exactly as the test handed them over, the minimised
window's too; the opening line names the rate in the title), `cut` (every display reading made to
fail and the window cut to nothing by the system's own size call, as
Wine's system cut it: nothing shown and nothing asked while the display
reads no size; once it reads one, the window asks for its size again at
the frame's events, once, says so in one line, and the next frame is
shown whole; the player's own size is kept, and a later cut goes back
to it; "The picture: resizing and full screen"), `script` (a gamepad script's file by
its Windows path: port 0 plugged in for it, the window in port 1, no
state of the window's given to port 0) and `close` (with the window
focused, the mouse captured and W and the left button held: one line,
then the program's status is the one the system's Ctrl+C gives,
0xC000013A; the start-up's exit, which the close starts on a thread of
its own, runs the test's own exit-time function, which finds the window
hidden (its style; `hidden_at_close`), the mouse let go (the pointer's
hold ended, where the hold took effect on that desktop: the window's last
call for the pointer a release that worked, and the pointer's room no
longer the window's, and larger; "The pointer's room under Wine") and
nothing held at the game's read), and `answer` (`port_window_answer` on the system's own calls:
the waiting messages taken with no frame and no read, nothing taken
back to back, on another thread or at once after a frame or a read, a 2.5 s wait answered at most every
50 ms with the title, as the system reads it, at `0.0 frames a
second`; "Answered within a long frame"), and `events` (round 342,
"Where the events' time goes": in the game's rhythm, a frame, 2 ms, a
read and 30 ms of the game's work, every read takes the events and at
least three frames in four leave theirs to the read; a read takes 3
input, the window's repaint and 1 other message; a frame takes 3 input
messages that wait; after a frame left to the read, a tap of Q and the
right button pressed after the frame come through the read (B and the
left trigger held) and are let go at the read after; in a pause
the title's repeated text is given without the system's call (the calls
a counting stand-in sees are the rates less those) and the system reads
the same title; frames again give rates, each one the title's text
already or one call; `test.py` checks that each line of the events by
part counts its 40 frames as takings and frames left to the read, and
the first leaves some to the read), and `keys` (round 343: the key
script of the Linux `keys` mode, named by its Windows path, played
through the system's own calls in the game's rhythm, a frame and then a
read: the window reads its 54 steps and leaves the 8 other lines out,
makes every step, and each read's state is the one the Linux program's
read of the same number gave, the mouse's measured speed too, up to the
last step timed on the reads;
then the press timed in seconds, B for some reads), `walk` and
`walk-quarter` (round 344: the walk key by left shift's scan code in the
system's key messages, at the default half and with
`HALO2_PORT_WINDOW_WALK=0.25`: the checks of the Linux `walk` mode with
the same values, 20883 and 14941, a repeated key message of the held
shift changing nothing, and the right shift, which has another scan
code, no walk key), `pc`, `pc-old` and `pc-refused` (round 301 of the
runtime's lane: "What a real Windows PC does", above, with the system's
calls handed to stand-ins that do it: on a Windows of today, on one
without the newer calls and with others missing, and on one whose newer
calls refuse), `session-end` (the end of the session: the program ends
within the system's message, its exit-time functions run),
`wrong-library` (a 64-bit file in the window library's place, in a folder
with a long path, which the line must not cut short). All of these run
with `HALO2_PORT_WINDOW_THREAD=0`, and all but `no-display`,
`wrong-library` and `answer` once more, named with `+own`, with the events
taken by the window's own thread (round 302 of the runtime's lane): each
mode's own checks, unchanged. "Held by its title bar" has five modes more.
`held` (the thread as a player has it) opens the system's real loops under
Wine while a second thread of the test plays the player and the first goes
on with a frame and a read each turn: the title bar held 3 s with W and
the left button down, W let go, D and F pressed and the mouse moved
meanwhile; the system menu 2 s; the title bar while the game's frame
changes its size; while the game loads for 2.5 s with no frame and no
read, the window made smaller, uncovered and made larger; and while it is
dragged to a display of another scale whose settings change. Less than a
second between any two frames each time, nothing held in the loop or after
it, the pointer the player's and then the window's again, the last frame
drawn again pixel for pixel, and the full-screen key answered both ways
with no frame coming. `held-pc` does the same with a stand-in for the
system's loop as a PC has it (half a second first in which the thread
takes nothing, and every key's and button's message kept by the loop), and
with a word that is neither 0 nor 1 as the setting. `held-old` (with `0`)
shows the old stop, and that nothing stays held there either.
`close-held` and `close-held-old` close the window in the middle of a
hold: the program ends as at any close. `answer` also
checks the window's count of its unanswered stretches (0.7 s with
nothing taken is one stretch of half a second or more); `no-display` also checks that an
answer does nothing there. The checks that expect full
screen wait for it up to a second (frames every 40 ms), so a switch that
falls in a moment the display reads as another's still passes once the
window is over the display's own size; the expected size is read by the
same rule as the backend's. The checks of the way back from full screen
in the `fullscreen-display`, `display-fail` and `display-none` modes wait
the same way, up to a second, for the window to be back as before (its
frame, size and place): a way back that the system cut in such a moment
is asked for again at a later frame's events ("The picture: resizing and
full screen"), and a note says when it took more than the switch's own
frame. The program ends itself (a watchdog of its own after
90 s), nothing of Wine is ever stopped, and the run happens only in a
prefix that needs no update. Two runs of this suite in one prefix at the
same time disturb each other: 13 to 24 checks failed in each of three such
runs, on code that passes alone (lane 12's round 313). Name each run a
prefix of its own with `WINEPREFIX`, a copy of one that needs no update:
two at once then both passed. Not reached this way: the mouse's raw
motion (that desktop is not the one the system's input goes to, so
motion cannot be made there; the buttons and the wheel are posted
messages), and the window library's DLL on Windows: this host has no
Windows build of the library and the tree holds none, so the library's
backend has not run on Windows yet. `test.py --wine --windows-library
FILE` (round 344) is the check for it, with your own copy of the
library's DLL for 32-bit Windows as FILE: the `keys` mode then runs once
more as `keys-library`, the window opened through that DLL in place of
the system's calls (the opening line must name the library, its version
and its video driver), the key script played through it, and each read
compared with the Linux program's as for `keys`. Without the option a
note says the run was not made. On this host only the option's failing
side was run, with a system DLL that is not the library named as FILE:
the window then opens through the system's calls and the first check
fails and says so.

Not tested here: a real display (the tests never open one), the
capture's effect (both of the library's drivers refuse it and Wine's
desktop without a driver has no pointer to hold; the tests check that it
is asked for and let go), the mouse's raw motion on Windows, the
library's backend on Windows, and Windows itself (the Windows runs are
Wine's); a drag of the window's edges by a person (the tests resize
through the library's or the system's own size call, which is what a
drag ends in, but not the stream of sizes during one), full screen on a
second display, and the free room on a real desktop (the test drivers
and Wine's desktop have no panels, so the room there is the display
less the frame's allowance or the window's frame). The display's
density and the display kept on are checked as the calls made (the
process's density mark, the thread's execution state, the library's
screen-saver state), not as what a real display then does; a real change
of the display's resolution is not made (the system's message for it
is posted instead). The renderer is tested on the library's off-screen
driver through OpenGL on the processor (Mesa's llvmpipe) and as the
library's software renderer, not on a graphics card or on Windows
(the system's graphics interface, with the library's DLL); nor whether a display's server
tears or holds the renderer's frames. The filter: a renderer that
cannot draw into a texture, and a second texture the renderer cannot
make (both make `sharp` linear, with one line), are not reached (the
library's own renderers here all draw into textures, and the second
texture is never larger than the window); nor what the renderer's
`sharp` costs on a graphics card. A minimised window of the library's:
the test's drivers cannot minimise one, so the window hidden stands in
(the same test of the library's flags; Windows's own minimised window is
tested under Wine). The wait for the display's refresh: a real wait on a
graphics card (the off-screen driver's accelerated renderer takes it, but
its buffer is never shown; the software renderer's wait is the library's
own clock), whether it stops a tear, and a version of the library without
its call that sets the wait (the renderer then made with it) or a
renderer that refuses it (one line) are not reached.
Whether the window opened (round 345): the install lines `demo.py` gives
are not run here (no package is installed), so whether each system's
package brings the library's 32-bit form is for a person on such a
system; a 32-bit library that is there but does not load (a library it
needs in turn missing) is stood in for by a made-up file with a 32-bit
header alone, which the game's load refuses the same way; a host without
`ldconfig` is stood in for by the search's cases with an empty cache.
Kept between runs (round 346): tested with a stand-in link and in four
whole-game runs ("Kept between runs"), not over a player's days of
sittings; a run that ends by a fault or a kill in the middle of the
game's writes is not tried here (the game's own checks of its cache and
preferences then decide; `--fresh`, or deleting the folder, starts from
nothing); the lock is the system's advisory lock, so another tool given
`--port-root` on the same folder is not kept out by it (`demo.py` finds
such a game before it starts one of its own, not the other way round).
On a Windows PC (round 348): the start file and the program were run under
Wine only. Not reached here: Windows's own command interpreter, a folder
dragged onto the file with a mouse (the line the desktop starts it with is
made by the test, round 307), a PC with no 32-bit Vulkan loader (Wine
always has one), a path with letters outside the PC's code page, and what
Windows says of a program copied from another computer.
Which graphics card draws (round 347): tested with a stand-in loader and
made-up lists of cards and drivers, and in the whole game with the same
stand-in ("Which graphics card draws"); no host here has a graphics card,
so a real card's driver, and what the install lines bring, are for a
person on such a host. The line on a second card's missing driver knows
NVIDIA's own driver alone.

**The pointer's room under Wine** (round 305 of the runtime's lane). The
check that the mouse is let go at the close failed once: held in
192,157-832,637 before the close, in 0,0-0,0 at the exit. In 100 runs with
every hold call, its result and the desktop's size written down (loads of
about 80 to 110), 7 failed: none of 30 quiet ones, 6 of 40 while other
programs of the same Wine prefix started, 1 of 30 under processor load. No
read failed, and in every run the window had made its release and the
system had answered that it worked. What came between is Wine's: while
another program starts, its display reads no size for a few milliseconds,
and at that moment it cuts the pointer's room to nothing and does not give
it back when the size returns. So the window leaves nothing undone and is
as it was; the check changed. It now asks for the window's own last call
(counted through a stand-in that passes each call on): a release, and one
that worked. A failed read of the room is said to be one and fails; a room
that reads empty after a release that worked is written as a `MOMENT`, and
`test.py` runs the mode again, as for the window's size. A copy of the
window that never lets go fails it 6 times of 6, where the old check would
have passed it (Wine frees the pointer itself when the window is hidden);
a read made to fail is told as one; 55 runs with other programs starting
passed.

## Checklist for the supervised run (a person at a real display)

No test here opens a window on a display: everything above ran on the
window library's dummy or off-screen driver, or on a desktop of Wine's
without a display driver. These are the things only a person at a real
display can check. Start it in a desktop session's terminal:

    python3 port/window/demo.py --data /path/to/copy --xbe /path/to/executable 2>&1 | tee window-demo.log

and keep the log: the window's lines are printed at the end (the opening
line, and every 100 frames the counts, with the frames a second since
the line before, and the window's own time a frame, which on a real
display include the hand-over to the display's server), and last of all
how the run ended. Main has what it needs since the port's pull request
of 2026-12-16 (#2151: lane 4's window call, lane 7's link, lane 11's
queue lead and the start-up values' loader); `demo.py --dry-run` must
say "built in this tree" and where the start-up values come from.
`--xbe` names your copy of the game's executable, which only item 13
needs; without it the first level's load ends at its first physics step
(what the window shows then: item 13).

**The first supervised run** (the coordinator's, on main after that pull
request, at a real display, 2026-12-16): the window opened at 640 x 480
and showed 1,300 frames in 15 minutes with no fault; no executable was
named. That is 1.4 frames a second, the rate of this lane's off-screen
runs at the menus on the same drawing path the same day (1.44 and 1.46
a second, "Measured with the whole game", eighth round), so the real
display's hand-over did not slow the game by anything those numbers
show. It settles the first half of item 1 (the window opens, at scale 1
on that display); every other item is still open, and the counts lines
of the next run will carry each stretch's frame rate themselves.

1. **The window opens** within a second of the game's first frame: titled
   "Halo 2 (native port)", and about a second later the game's frame
   rate after it (`Halo 2 (native port), 2.4 frames a second`, changing
   once a second: `demo.py` sets it, "The frame rate in the title"; note
   whether the title bar and the taskbar show it), at the largest whole scale that fits the
   display (the opening line gives the scale and the display's free room
   it was chosen from; on a 1920 x 1080 display with a panel, 1280 x 960
   at scale 2; on a 1366 x 768 one, 640 x 480 at scale 1), centred, all
   of it on the display with its title bar reachable, the game's picture
   in it. The colours are right (no red and blue swapped), no
   stripes or a slanted picture (a row pitch read wrong), no flicker.
   In the terminal, `demo.py: the window is open: ...` must come within a
   second or two of the window ("Whether the window opened", round 345);
   note the time from the command to it on a first start (the build)
   and on a later one. Before the run the dry run's `the window library:`
   line must name a 32-bit file; on a desktop without one, the refusal's
   advice is the thing to check: did its install line bring the window?
2. **Resizing.** Drag an edge and a corner: at the next frame (the menus
   present two or three a second) the picture fills the window at its
   own shape with black bars on two sides; it is never stretched. Maximise
   the window: the same. Make it very small (64 x 48 is the least): the
   picture shrinks, the game goes on. Note how the window looks while
   dragging (the display's server may show black or a stretched old
   picture until the next frame).
3. **Full screen.** F11: the display is covered (no frame, no panel), the
   picture centred with bars at the sides on a wide display. F11 again:
   the window back at its size and place. The same with Alt+Enter, and
   check that Enter did not also act in the menu. With two displays: on
   the display the window was on. `--fullscreen` starts so.
4. **The mouse.** Click in the window: the pointer is hidden and held
   (captured); moving the mouse turns the view (in the game, past the
   menus) or moves nothing at the menus. Alt+Tab to another window: the
   pointer is free and keys no longer reach the game; click back: held
   again. The same in full screen. Note the feel at the default
   sensitivity (`--mouse S` to try others).
5. **The keys.** At the title and menus: Enter or space (A), Q or
   Backspace (B), the arrow keys (the pad's directions), Escape (start),
   Tab (back). A short tap must count. On a keyboard of another layout
   the keys are by place (the key where W is on a US keyboard).
   No input-method window should appear while typing. In the level, the
   table of "Playing with the keyboard and mouse": every control was
   pressed through the window headless in round 343 and arrived in the
   game's own state, so what is left for a person is the feel (the
   mouse's speed against `HALO2_PORT_WINDOW_MOUSE`; the pace with left
   Shift held, the walk key, against `--walk`: half the stick by
   default, and whether a real keyboard still sends W, A, S or D while
   Shift and another of them are down) and a real keyboard's and mouse's
   own events.
6. **A real gamepad** plugged in beside: it works in its own port, the
   keyboard in its own.
7. **The ways out.** The window's close button: one line ("the window was
   closed"), the window goes from the screen at once and the pointer is
   free again, the run ends, the link writes its report ("the run ended
   by signal 2"), `demo.py` ends. In the Windows image the window also
   goes at once, while the program still takes its moment to end. Ctrl+C in the terminal: `demo.py` says
   "the interrupt goes to the link", the link's report says "the run was
   interrupted (Ctrl+C)" and `demo.py` ends with 130. Alt+F4: the same as
   the close button. No game process is left after any of them.
8. **The session's kind.** On a Wayland desktop a library from version
   2.30 on opens the window by Wayland itself (the capture there needs the
   desktop's pointer-locking support); `HALO2_PORT_WINDOW_DRIVER=x11` takes
   the X server inside it. Note which one was used: the opening line names
   the driver.
9. **A high-density display** (scaled 150 % or 200 %): the window's size
   and the picture's sharpness, and whether the scale chosen fits (the
   free room is in the library's or the system's units, which such a
   display may scale on Linux; on Windows the process is marked aware of
   the display's density, so the sizes there are the display's own pixels
   and the picture should be as sharp as on an unscaled display: check
   that it is, and that the window is not twice the expected size).
10. **The display stays on.** Play with a real gamepad alone (no key or
   mouse touched) for longer than the display's own idle time (its
   screen saver or its sleep, often 5 or 10 minutes): the display must
   stay on. Then leave the game (close the window) and check that the
   display's idle time works again.
11. **Full screen fills the display exactly.** In full screen the counts'
   picture line gives the window's inside: it must be the display's own
   resolution (on Windows with a scaled display too), and "full screen
   fitted to its display again" must stay 0 unless the display's
   resolution was changed during the run (change it once, in the
   desktop's settings, while in full screen: the window must cover the
   display at the new resolution within a second, the count one more).
12. **The sound** (`--sound`, a second run): at the title the game's
   music and the menu's sounds come from the speakers, without crackle
   or gaps once they have started (a gap at the start is the queue
   filling), and the end of the run's output names the output auto chose
   (`sound: auto output: pulse` on most desktops). Note the time from a
   key press in the menu to its sound (half the queue: 0.1 s where the
   tree's output takes its own whole-game default of 200 ms, the dry
   run's "the output's own default queue"; 0.5 s with the sound
   device's own clock at 1000 ms; 1 s without it, at 2000 ms;
   `--sound-queue 500` sets it and a short one may break the sound up)
   and any `sound: ... underruns` line after a close of the window.
   Without `--sound` nothing must sound. In the level (item 13) the
   sound must stay whole at its default queue: lane 11's runs on a busy
   host had no gap through 1000 ms with the clock, nor through the
   output's own 200 ms on Linux and in the Windows image under Wine.
13. **The first level** (a run with `--xbe FILE` naming your copy of the
   game's executable, or with it at the root of the data folder as
   `default.xbe`; the dry run must say where the physics library's
   start-up values come from, not "none found"). With the keys alone:
   through the title, the profile, the main menu and the campaign's
   screens into the first level (Enter or space for A, the arrows for
   the pad's directions); its load (the game's logo on a dark, moving
   picture at 11 to 12 frames a second, then a light that fills the
   picture for about 17 s, then a fade to black; from 9 s to nearly two
   minutes in the off-screen runs here, since the level starts when the
   game's copy of the map files to its cache drive is done, which moves
   one step a presented frame: note the frame count of the counts line
   nearest the load's end) and its opening; then the next level under
   your control (off-screen, keys alone took the game there and the
   mouse's motion and W changed nearly every frame, "Measured with the
   whole game", ninth round): W, A, S, D (the left stick) move, the mouse
   (the right stick, captured) looks, the mouse buttons are the
   triggers, space is A.
   Note: the frame rate in the level (the counts lines); whether the
   look follows the mouse smoothly or a frame late, and the sensitivity
   (`--mouse S`); any key that does nothing; F11 and Escape (start) in
   the level. Before the run, on main, the dry run's "the first level"
   line must say there is no stand-in for stop 8 (the game source fills
   the block itself; a tree without the record names the link's
   stand-in there and in "the first level's lines" after the run), and
   after it "the first level's lines" must not hold the loader's line
   that the start-up values were not found; with it, the level's first
   physics step ends the run
   (stop 9). A run without the executable shows that end: the window
   plays the whole load, its fade leaves one or two black frames, and
   the window goes away with the game within a third of a second of
   the first of them; `demo.py`'s last lines are then "how the run ended",
   the link's note of a read through a null pointer, and the hint that
   names stop 9 and `--xbe`. Note there whether the window went away
   cleanly: no frozen picture left behind, the pointer free again, and
   from full screen the display as it was.
14. **Record:** the counts' `unanswered` lines (round 343): on a real
    display with a graphics card they should stay at no stretch of half
    a second or more, and the title bar should never read "not
    responding"; and the opening line; the frame rate the title gives in each
   stretch (the menus, the load, the level: read while it runs, it is
   the number the graphics card's frame rate question needs); counts
   lines from each stretch of the
   run (each gives the frames a second since the line before: the menus,
   the load, the level; and the window's own time a frame on a real
   display, against the dummy driver's 0.6 to 1.7 ms in the whole game)
   and the picture lines after them (the picture's place and size,
   "(full screen)" while it is, the switches, the times full screen was
   put over its display again); `demo.py`'s frames table (a row every
   100 frames: when, the frames a second, the pixels not black and the
   checksum, so the screen the game was at can be told without a
   picture) and the stretches after it (the load's screen, the fades'
   black, the opening and the level, each with its frames a second);
   the whole table it wrote, `build/port/window-demo/frames.tsv`
   (`demo.py --frames build/port/window-demo/run.log` prints it again);
   `demo.py`'s last lines (how the run ended); anything above that did
   not hold.
15. **The drawing path** (a second run with `--graphics software`): the
   frame rate at the same menus against the default path's. On this
   lane's host, whose Vulkan device is itself a software one, the
   default path presented about three times the software path's frames
   at the menus (1.4 against 0.5 a second, side by side); a display's
   machine with a graphics card should be further apart. Lane 2's pixel
   span switch (`HALO2_PORT_PIXEL_SPAN=0`, once its round 238 is on main)
   passes through `demo.py`'s environment and counts only on the
   software path, and little there ("Measured with the whole game",
   eighth round).
16. **The two ways to draw** ("Two ways to draw"; round 334). The
   opening line names the renderer the window draws with (`renderer
   opengl` on most Linux desktops, the system's own renderer or another on Windows with
   the library's DLL); with none named the window draws on its surface.
   Check the picture as in items 1 to 3 (colours, no stripes, bars black,
   sharp pixels at a whole scale) in a window and in full screen. Then a
   second run with `--renderer surface`, in full screen both times:
   record the counts lines' frames a second and the window's own time a
   frame (showing) in the menus for each. The renderer's showing should
   stay near its time in a small window, where the surface's grows with
   the display's pixels; on a large display (2560 x 1440 or more) the
   difference should show in the frames a second too. Note any tearing
   (a picture split across, which the renderer's no-wait hand-over may
   show), a black or frozen window after a resize or full-screen switch,
   or a line saying the renderer failed.
17. **Sharp or smooth pixels** ("Sharp or smooth pixels"; round 335). In
   full screen on a display whose height is not a whole multiple of 480
   (1080, 1440, 2160), three runs (or one each, switching with the
   setting between them): `--filter nearest` (the default), `--filter
   linear` and `--filter sharp`. With `nearest`, the frame's pixels in
   two sizes (uneven lines, a shimmer as the view turns); with `linear`,
   a soft picture with none of that; with `sharp`, square pixels of one
   size with soft seams only. Note which looks best to you, whether the
   opening line names the filter (`, filter sharp`), and the counts
   lines' showing a frame with each (the renderer's `sharp` draws twice
   on the graphics card; with Windows's own calls, `sharp` and `linear`
   are the processor's, about 6 to 8 ms a frame at 1440 x 1080 here).
   In a window at the scale it opened at, `sharp` must look exactly as
   `nearest` does.
18. **Minimised** ("What it does"; round 335). With
   `HALO2_PORT_WINDOW_COUNTS=100`, in the menus, minimise the window for
   about a minute (in full screen, switch out of it first or use the
   desktop's own key), then bring it back. While minimised the counts'
   lines stop (no frame is shown) and the processor's use of the game
   should fall by the window's share (the surface's most, in full
   screen); the line after the window comes back gives `frames not
   drawn` near the game's frames a second times the seconds minimised,
   and the picture is back at once, whole and right. The sound and the
   game go on meanwhile.
19. **Tearing and the wait for the display's refresh** ("Waiting for the
   display's refresh"; round 336). In full screen, in the level (or a
   menu with movement), turn the view steadily left and right with the
   mouse and look for tears: a line across the picture where the top and
   bottom are of two frames, moving. Then a second run with `--vsync`:
   the opening line says `waiting for the display's refresh (N Hz)` (N
   your display's rate), the tears should be gone, and the counts lines
   end with the hand-over's time a frame. Record both runs' counts lines in
   the same place (frames a second, showing, longest frame) and whether
   the game's motion felt as smooth, or the mouse later, with the wait.
   On Wayland, or with a compositor on in full screen, there should be no
   tear in either run (and the wait is then not needed).
20. **Kept between runs** ("Kept between runs"; round 346). In a first
   run make a profile, choose the campaign, play to a checkpoint and close
   the window; the line after the run names `build/port/window-drives`
   and what it holds. Start again with the same command: the start's
   line gives the same drives and files, the title's list offers your
   profile and takes it with no name screen, the campaign's saved
   progress and your settings (the look's sensitivity, inverted look) are
   there, and the menus come up without the first start's copy (with
   `HALO2_PORT_WINDOW_COUNTS=100` the frames a second at the menus, which
   the copy held down, are worth recording for both starts). A second
   `demo.py` started in another terminal while the first runs must say
   the drives are in use and start nothing.
21. **The graphics card** ("Which graphics card draws"; round 347). Before
   the run, `demo.py --cards`: your card must be in the list and marked as
   the one a run draws on. If only a software driver is there (or
   nothing), read what it says to install, install it, and ask again: note
   the system, the line that worked and whether the card then came up. In
   the run the start's `what draws the game` line and, after it, the
   graphics device's own line must name the same card. On a laptop with
   two cards, the line should name the card of its own; compare the frame
   rate in the title with a second run on the other (`--card` and a part
   of its name).

Windows (on a real Windows machine, not tested yet): the same list with
the folder `demo.py --windows-folder` makes ("On a Windows PC"; item 13
needs `default.xbe` beside the `maps` folder there too). First the folder
itself: the data's folder dragged onto `play.cmd`, and once with the three
files beside `maps` and a double click; from a folder whose name has a
space and parentheses; with the data in a folder named `Halo&2`, and on a
share of another PC; `play.cmd`'s last lines name the graphics card and
how the game ended (once by the close, once by Ctrl+C in the text window);
a second start finds the profile and the settings; a second `play.cmd`
while the first runs is refused. Then with and without the window
library's DLL beside the program
(without it the system's own window calls are used); also that Alt alone
or F10 does not freeze the picture (the system menu's keyboard entry is
turned off) and that the mouse's motion arrives (the system's raw input,
not reachable under Wine here); what the system's own shortcuts on Shift
do to the walk key (Shift pressed five times in a row, or held for eight
seconds, brings up the system's accessibility prompts unless they are
turned off in its settings; if they get in the way, a map line moves the
walk key, `walk:capslock` for one: "The map"); the window held by its title
bar for half a minute, and its system menu left open (the picture and the
sound go on, and nothing stays held afterwards); with two displays of
different density scales, the window dragged from one to the other (it
keeps its size to the eye and its sharpness) and full screen on each; and
the rest of "What a real Windows PC does", above.

## Measured with the whole game (2026-12-15)

With the user's data files on `d:` and lane 7's link, in scratch images
only (nothing below is in the tree): the link built the window's three
files among the port's sources (window off: the run is as before), and a
second image had a scratch copy of `graphics_target.c` with the call
requested from lane 4 ("Requests"). One game file,
`src/unknown_01cf50.cpp`, needed lane 14's game-files-only `min` flag
to compile ("Requests", lane 12).

- The window opened at the game's first presented frame (0.1 s), 640 x
  480, and in 45 s showed 150 frames, all the device presented, on the
  library's dummy driver. Frame 60 as the window held it (the driver's
  own copy of each frame it shows) and frame 60 of the device's frame
  file: 0 of 307,200 pixels apart. A frame file from a 90 s run, shown
  through `test.py --frame-file`: the window's surface held it pixel for
  pixel at scale 2.
- A key press reaches the game: a stand-in for the library that forwards
  every call to the real one and adds one key to its event queue (escape,
  the default map's start, at 45 s for 6 s). Up to the press the frames
  followed the title screen's pattern in both that run and a control run
  without the key (counts of the frame file sampled every 5 s); after it
  the control run kept the pattern and the run with the key moved to
  another screen's.
- The runtime's call before a read was the event-device backend's again
  by then (0 reads went through the window's call): the game's input
  start-up runs after the first frame, and that backend's start fills the
  runtime's one slot. The keyboard's state reached the game after each
  frame's events instead ("Requests", lane 12).

**Second round (2026-12-15, later), through `demo.py`.** The demo
command itself, on the library's dummy driver with no display, software
path, 75 s: the scratch tree built (1,828 game files, the port's 62
sources, 0 names missing), the window opened at the first frame as a
gamepad in port 0 and showed the device's frames (165 in the 75 s).
Frame 60 as the window held it against frame 60 of the device's frame
file: 0 of 307,200 pixels apart, on the software path and, in a second
run of the same image, on the Vulkan path (the next frame differs from it
in 1,376 pixels, so the comparison tells frames apart). The window's own
time in these runs is in "The window's own cost". The runtime's call
before a read still went to the event-device backend (0 reads through
the window's call), as before. The command with nothing but `--data`
and `--driver dummy` (its defaults: the Vulkan path, scale 2), 60 s: the
window opened 1280 x 960 as a gamepad in port 0, the device presented
181 frames, and the counts line after 100 of them gave 1.7 ms a frame
for the showing, 0.02 ms for the events and 0.19 s in all up to there. Its two ways
out, each 25 s into such a run: an interrupt to `demo.py` (as Ctrl+C in
its terminal), and the window's close (the stand-in for the library
adding the quit event); both times the game ended by the interrupt
signal, the link wrote its report (148 and 146 frames presented) and
emptied the run's folder, `demo.py` printed the window's lines (after
the close also "the window was closed") and ended with status 0, and no
process was left.

- **A tap.** The same stand-in for the library, adding a key's press and
  its release in one turn of the event queue (the start key, at 47 s):
  the image of the round before stayed on the title screen's pattern to
  the run's end (96 s); the image with the taps kept ("The map") moved
  to the next screen's.
- **The Windows image under Wine, with no display.** `demo.py ... --
  --windows --windows-library msvcrt --windows-run 20` linked the Windows
  program with the window's three files among 61 of the port's 62 sources
  (0 stand-ins). On Wine's ordinary desktop, where no window can open,
  it said its one line (the library's DLL is not there; no display: the
  system could not open a window) and ran on without one. The same
  program started by hand on a desktop of Wine's without a display
  driver opened the window through the system's own calls (1280 x 960 at
  scale 2, as a gamepad in port 0) and showed the game's frames; the
  window's own time there was 3.6 to 5.2 ms a frame for the showing and
  1.1 to 2.4 ms for the events (Wine's server, shared with other work).
  A helper program on that desktop posted the start key to the window:
  held for 3 s, and in a second run tapped for 50 ms, and both times the
  frames left the title screen's pattern for the next screen's. With no
  gamepad backend loaded there the game's reads did go through the
  window's call (about one read a frame); the first form of the taps
  lost the 50 ms tap exactly there (a frame's hand-over used the tap up
  just before the read), which the test's `input` mode now covers on
  both hosts.

**Third round (round 324): the picture, full screen and the scale.** In
a scratch tree with a copy of lane 4's work in progress (the call to the
window is in it), through `demo.py` on the library's dummy driver, Vulkan
path: the tree built the 1,828 game files with no compile flag of
`demo.py`'s own (`port/compat` now gives the game's `min` and `max`) and
68 of 68 port sources, 0 names missing.

- At scale 2 (150 s): 359 frames presented, the window 1280 x 960;
  showing 2.9 to 3.9 ms a frame with round 323's copy. With this round's
  drawing, a 10-minute run: 1,187 frames, showing 1.7 to 2.9 ms a frame;
  Ctrl+C (the interrupt sent to the game) ended it and the link emptied
  the run's folder.
- Full screen from the start with `HALO2_PORT_WINDOW_ASPECT=16:9`
  (`--fullscreen`, 90 s): the opening line said "1707 x 960 (scale 2,
  full screen next)", 290 frames presented. A run with the device's
  frame file: frame 60 as the full-screen window held it (1024 x 768,
  the picture 1024 x 576 at 0, 96, 196,608 bar pixels black) against
  frame 60 of the device's frame file fitted by the rule of "The
  picture": 0 of 786,432 pixels apart (the frames before and after it:
  437 and 2,636 apart).
- `HALO2_PORT_WINDOW_SCALE=auto` (60 s): "640 x 480 (scale 1, the
  largest that fits the display's free 1008 x 704)", 230 frames,
  showing about 1.1 ms a frame.
- **Windows under Wine**, the system's own calls, on a desktop of
  Wine's with no display driver (1024 x 768), a helper posting F11 to
  the window and again later. Lane 4's current timing file keeps a
  thread-local variable, which the port's Windows link cannot give
  (2 stand-ins; the image stopped in its first timing call at 0.5 s;
  "Requests"); with a scratch change to that copy alone the image ran.
  At scale 2 the system cut the 1280 x 960 window to a 1028 x 746
  inside, and the picture was fitted into it (995 x 746 at 16, 0, the
  counts' picture line); F11: full screen, the picture 1024 x 768 at 0,
  0, the frame shown again at once; F11 again: the window as before.
  With `auto`: "640 x 480 (scale 1, the largest that fits the display's
  free 1016 x 734)" (the work area, which Wine's desktop without a
  driver gives as empty, so the display's size, less the window's frame
  of 8 x 34), the window centred; F11 and back the same way. Once, with
  other Wine programs of the same prefix running, full screen gave the
  window an inside of 1920 x 826 instead (the picture fitted into it,
  1101 x 826 at 409, 0); the same run again gave 1024 x 768.

**Fourth round (round 325): lane 4's call, and the display's size.**

- **Lane 4's round 350**, its `port/graphics` as committed (the device
  calls the window itself), with this round's `port/`, in a scratch
  tree: `demo.py --driver dummy --seconds 120` said "built in this
  tree", built 68 of 68 port sources with no flag of its own, and ran:
  the window opened at the first frame ("640 x 480 (scale 1, the largest
  that fits the display's free 1008 x 704)", a gamepad in port 0), the
  device presented 386 frames in the 120 s and the counts lines after
  100, 200 and 300 of them gave 0.62 to 0.88 ms a frame for the showing
  (Vulkan path, its copy a frame behind), 0 switches and 0 times put
  back over the display; the run went on to the time limit and the link
  deleted the run's drives.
- **Main's `port/graphics`** (no call yet), this tree's `demo.py
  --driver dummy --seconds 60`: "built in a scratch tree", 67 of 67 port
  sources; the window opened the same way, the device presented 173
  frames, the counts after 100 gave 0.39 ms a frame for the showing
  (its own read-back), and the link deleted the run's drives.
- **The 1920 x 826 full screen** of round 324 is explained in "Full
  screen and the display's size": the size Wine gives for the display is
  shared by the prefix's programs and read as 1920 x 826 while another
  program started; the switch had fallen in such a moment.

**Fifth round (round 326): a gamepad script beside the window, and the
Windows image in full screen.**

- **A gamepad script beside the window, Linux** (`demo.py --driver
  dummy --seconds 380 -- --press ...` with the press timeline of
  `port/runtime/README.md`'s "A scripted gamepad", Vulkan path, on a
  machine at a load of about 100): this round's window opened "as a
  gamepad in port 1 (port 0 left to the gamepad script)", and every one
  of the script's 24 steps was made. Where the presses went shows on the
  saves drive `u:` (the run's report lists each drive's files before it
  deletes them): the script's A press makes a new profile there. Two
  runs with this round's window: `u:` 3 files (4.2 MB nominal) each
  (283 and 481 frames presented); a run with the window off and the
  same presses: the same 3 files, 4.2 MB (450 frames); a run beside the
  first with round 325's window (in port 0, the bug): `u:` empty (296
  frames). A watcher of the map files each game held open (read from
  the process's open files once a second, nothing traced) saw the same
  two maps, the menu's and the shared one, in all of them: no run reached
  a level in its 380 s here (the menus presented under 1.3 frames a
  second). A run with `--trace-files` showed the same two maps opened
  and the menus' fonts, at 182 frames in 420 s (the tracing slows the
  game).
- **The whole game's Windows image in full screen under Wine** (a
  scratch tree: lane 4's round 350 `port/graphics`, whose device calls
  the window, with a scratch copy of its timing file that has no
  thread-local variable; lane 7's round 321 `port/link.py` with
  `--windows-desktop`; this round's `port/window`). `port/link.py
  --windows --windows-library msvcrt --windows-run 300
  --windows-desktop` with `HALO2_PORT_WINDOW=1`,
  `HALO2_PORT_WINDOW_FULLSCREEN=1`, `HALO2_PORT_WINDOW_SCALE=auto`, the
  software path and a gamepad script (`--press`): 68 of 69 port sources
  built for Windows, the image linked with 0 names missing and 0
  stand-ins, and ran on a desktop of Wine's own with no display driver
  (asked at 1920 x 1080) to its time limit (300 s, the start-up ended
  it). The window opened at the first frame: "640 x 480 (scale 1, the
  largest that fits the display's free 1016 x 734, full screen next),
  the system's own window calls; ... as a gamepad in port 1 (port 0 left
  to the gamepad script)", then full screen. Every counts line (every
  20 frames, 180 frames in all) gave the picture 1024 x 768 at 0, 0 in
  the window's 1024 x 768 (full screen), 1 switch, 0 times put back over
  the display. Meanwhile ten other programs of Wine's started on desktops
  of their own (the window test's `display` mode, one every 20 s from
  20 s after the window opened): each read the display as 1024 x 768,
  and no moment of another size came in this run, so full screen stayed
  where it was. The script's presses ran in port 0 (start at 8 s, A at
  50 s, ...); the window's port 1 was read once in the first 120 frames
  and 47 times more after the first presses. The window's own time:
  3.8 to 5.0 ms a frame for the showing, 0.7 to 13.7 ms for the events.
  The run's drives were deleted by the link.

**Sixth round (round 327): the sound through `demo.py`.** Lane 4's call
and lane 7's desktop are not on main yet, so `demo.py` still built in its
scratch tree. No real sound device was opened: in every run below the
sound server's library was named as a file that does not exist
(`HALO2_PORT_SOUND_PULSE_LIBRARY`) and lane 11's stand-in of the kernel
sound library (`port/sound/outputs_test_library.c`, built as the sound
test builds it) was loaded in the kernel library's place
(`HALO2_PORT_SOUND_ALSA_LIBRARY`); the stand-in takes the frames at a
real device's pace and writes them to a file, which was counted and then
deleted (numbers only are kept).

- **Linux, `demo.py --driver dummy --sound --seconds 380 -- --press
  ...`** (the press timeline of round 326, Vulkan path, on a machine at
  a load of 90 to 115), beside a run of HEAD's `demo.py` (sound off) with
  the same presses: the dry run's lines said "the sound: on, through the
  host's auto output, with a queue of 2000 ms"; after the run `demo.py`
  printed the window's lines and the sound's one line, `sound: auto
  output: alsa` (the server's library missing, auto took the next). The
  stand-in was opened once (48,000 Hz, two channels, 50 ms), took
  15,564,800 frames (324 s; the mixer made 18,085,543, the rest dropped
  by the 2000 ms queue in the game's bursts or still queued at the end),
  6.3 s of them not silent in 8 stretches between the menus' presses,
  and counted 64 underruns: at about two frames a second the game's sound
  update came in bursts further apart than the queue holds. The run
  ended at the game's stop below, which runs no exit-time call, so no
  end-of-run line was printed. Both runs went into the first campaign
  level's load (the cache drive `z:` 12 files) and stopped at 376 to 377 s
  at stop 8 of `port/link/README.md` (`g_484b38`, the physics solver's
  scratch block), the furthest main goes without a stand-in; frames
  presented: 735 with the sound, 734 without; the window in port 1
  beside the script in both, `u:` 3 files (4.2 MB nominal) in both. The
  sound changed nothing measurable in the frames or the window's own
  time (0.66 to 1.07 ms a frame for the showing with it, 0.61 to 0.84
  ms without).
- **The Windows image under Wine, `demo.py --driver dummy --sound
  --seconds 5 -- --press ... --windows --windows-library msvcrt
  --windows-run 300`** (lane 11's wave-call stand-in DLL in the wave
  calls' place, `HALO2_PORT_SOUND_WINDOWS_LIBRARY`, and Wine's own sound
  drivers turned off for the process): the link built 66 of 67 port
  sources for Windows (the event-device gamepad is Linux's) with 0
  stand-ins, and the program ran its 300 s (the start-up's limit ended
  it). Its log said `sound: auto output: windows`; the window said its
  one line (no window library DLL, no display: Wine's ordinary desktop)
  and the run went on. The stand-in was opened once (the default device,
  48,000 Hz, two channels, 16 bits) and took 227 s of frames, 4.1 s of
  them not silent in 6 stretches, with 72 dry spells; the drives showed
  the level's cache (`z:` 12 files), deleted by the link. `demo.py`
  printed the lines of both logs: the short Linux run's (`sound: auto
  output: alsa`) and the Windows program's (from the link's
  `windows/run.log`, which `demo.py` now reads too).
- **Lane 11's queue with its lead** (a scratch tree: this round's `port/`
  with lane 11's branch's `port/sound`, whose queue takes up to 10000 ms
  and plays half of it behind the mixer). `demo.py`'s dry run there
  took `--sound-queue 8000` (it reads the limits from the tree) and kept
  2000 ms as the default. Two runs side by side, `--sound` (2000 ms) and
  `--sound --sound-queue 8000`, the same presses, 380 s, done twice (the
  second time with the trees swapped; loads of 80 to 140):

  | Queue | Underruns (stand-in) | Sound not silent | Frames presented | End |
  | --- | --- | --- | --- | --- |
  | 2000 ms, first | 64 | 4.9 s in 5 stretches | 734 | stop 8 at 361 s |
  | 8000 ms, first | 1 (at the start) | 7.9 s in 8 stretches | 460 | the time limit |
  | 2000 ms, second | 66 | 2.7 s in 5 stretches | 485 | the time limit |
  | 8000 ms, second | 4 | 7.9 s in 8 stretches | 360 | the time limit |

  With 8000 ms the sound came through whole, as lane 11 measured: both
  runs took the same 7.93 s of the game's sound (to within 5 frames), all
  the menus made with these presses; with 2000 ms it broke about once a
  pass and 2.7 to 4.9 s of it arrived (main's queue, without the lead,
  6.3 s in the first run above). Both 8000 ms runs
  presented frames like their 2000 ms partners up to about 240 s and then
  fell behind (the 2000 ms runs went into the level's load sooner). Two
  pairs on a machine this loaded do not tell whether the queue is the
  cause; one candidate is the stand-in itself, which waits in 1 ms sleeps
  while its buffer is full (with a long lead it plays without a break,
  with a short queue it mostly sits starved), where a real device's
  write sleeps in the kernel. So `demo.py`'s default stays at 2000 ms;
  `--sound-queue 8000` is the setting for whole sound once the lead is on
  main, and a run at a real device should compare the two.

**Seventh round (round 328): the window against the port's next pull
request, and the way into the first level.** Main had not moved since
round 327; lane 4's call and timing file, lane 7's link (rounds 321 and
322), lane 11's queue lead and Codex lane B's start-up values' loader
are in the port's pull request now in its tests (branch
`port-physics-loader`, which changes nothing outside `port/`). So the
checks below ran in a scratch tree: that branch's `port/` with this
round's `port/window`, the game's source from main. Every run on the
library's dummy driver, with no display variable; the run's drives were
emptied by the link each time.

- **`test.py` there:** 383 passing, 0 failing (its `demo` checks take
  the other side of each rule there: "built in this tree", the loader
  there, the queue's limits 10 to 10000 ms); with `--wine --frame-file
  FILE --scale 2`: 487 passing, 0 failing (100 of them the Windows
  backend's under Wine). In a tree with main's `port/`: the same 383 and
  487.
- **Into the first level** (`demo.py --driver dummy --seconds 720 --
  --press ...`, round 326's presses, Vulkan path, at a load of 120 to
  166): "built in this tree" (no scratch tree), the 1,828 game files and
  73 of 73 port sources built (the game's in 53 s), the stand-in asked
  (`--stand-in g_484b38`, which `demo.py` now adds itself). The run's
  log held the stand-in's line (`port link: stand-in: g_484b38 points at
  a zero-filled record of 64 bytes`) and the loader's (the start-up
  values were not found: no executable was named, and none is at the
  data folder's root; the player's executable is not among the data
  this lane may use). The game went through the title, the profile, the
  main menu and the campaign's screens and the first level's whole load
  (`u:` 3 files, `z:` 12 files) and stopped at 364.0 s, frame 1,580, at
  stop 9: a null read in the physics solver (`function_31c7d0`+0x63,
  from `solve_operations_31c940`) in the level's first physics step,
  past round 327's stop 8 (376 s, frame 735, on main without the
  stand-in). That is as far as a run gets without the player's
  executable; with it (`--xbe`), lanes 3 and 6 measured the level's
  opening playing and the second level starting (`port/play`,
  `port/winplay`). The window opened at the first frame, as a gamepad in
  port 1 beside the script's port 0, and showed 1,500 frames: showing
  0.64 to 1.67 ms a frame, events 0.01 to 0.10 ms; with the script the
  event-device backend did not start, so the window's call before a
  read was made at each read of its port (1,369 in 1,500 frames).
- **Ctrl+C with lane 7's new link.** The link now starts the game with
  the interrupt ignored (the game's ignored signals read 0x6: interrupt
  and quit) and ends the run itself at one. Round 327's `demo.py`
  handed the interrupt to the game, which would now ignore it; this
  round's reads the game's ignored signals and hands it to the link.
  `demo.py` in a process group of its own, as a terminal's job, with the
  interrupt sent to the whole group 90 s after the game started: "the
  interrupt goes to the link"; the link's report: "the run was
  interrupted (Ctrl+C) after 91 s", "the lists above are whole, link.py
  exits with 130"; `demo.py` ended with 130; no game or link process
  left; the run's drives emptied.
- **The whole game's Windows image with the window** (`demo.py --driver
  dummy --fullscreen --seconds 5 -- --press ... --windows
  --windows-library msvcrt --windows-run 300 --windows-desktop`, with
  `HALO2_PORT_WINDOW_COUNTS=20`): lane 4's timing file needs no scratch
  copy any more (round 326 needed one): 71 of 73 port sources built for
  Windows (not built: the start-up values' loader, whose first error is
  an undeclared `O_NONBLOCK`, and the event-device gamepad, Linux's),
  the image linked with 0 stand-ins and ran under Wine on a desktop of
  its own with no display driver to the start-up's limit (304.2 s, exit
  5). The window opened at the first frame through the system's own
  calls, "640 x 480 (scale 1, the largest that fits the display's free
  1016 x 734, full screen next) ... as a gamepad in port 1 (port 0 left
  to the gamepad script)", then full screen: all 16 picture lines gave
  the picture 1024 x 768 at 0, 0 in the window's 1024 x 768, 1 switch,
  0 times put back over the display; 320 frames shown, 189 reads of the
  window's port through its call; showing 5.3 to 8.4 ms a frame and
  events 2.8 to 7.5 ms (Wine's server). The script's presses made a profile (`u:` 2 files); the link
  deleted the drives.
- **The window's close with the new link** (a scratch stand-in for the
  window library, named by `HALO2_PORT_WINDOW_LIBRARY`, forwarding every
  call to the real one and adding the library's quit event 100 s after
  the window opened): "the window was closed; the program ends as at
  Ctrl+C"; the link's report: "the run ended by signal 2", 264 frames
  presented; `demo.py` ended with 0; nothing left; the drives emptied.
  The opening line named the library by the path it was given, and cut
  this one's long path short (the version and driver after it were lost
  from that line); it now names the library's file alone (the line that
  says a library is missing keeps the whole path), which `test.py`'s
  `map-file` run checks with the library named through a link in a
  folder whose path passes 150 characters.

**Eighth round (round 329): the window on main itself, what it shows at
stop 9, and lane 2's pixel span switch.** The port's pull request merged
(main c9db9c772, #2151), so the checks ran in the tree itself: main's
`port/` with this lane's `port/window`. Every run on the library's dummy
driver, with no display variable; the run's drives were emptied by the
link each time; every picture made on the way was deleted.

- **The window's checks on main.** Main's own `port/window` (round
  326's files, in a scratch copy of main's `port/`): `test.py` 366
  passing, 0 failing; its `demo.py --dry-run` says "built in this tree".
  This tree at the round's start: 383 passing, and 487 with `--wine
  --frame-file`. `demo.py --dry-run` here: "built in this tree", the
  stand-in for stop 8, and "none found" for the start-up values (no
  executable is among the data this lane may use). At the round's end:
  392, and 497 with `--wine --frame-file`. Main moved during the round
  (f8fba5494: the game's source and two documents, nothing under
  `port/`); with its source in a scratch copy and this tree's `port/`
  the whole game built afresh (1,828 files, compile 33 s) and ran the
  same way, to stop 9 at 342.6 s after 1,576 frames.
- **Into the first level, four runs** (`demo.py --driver dummy --seconds
  720 -- --press ...`, round 326's presses, the Vulkan path; the game's
  1,828 files compiled in 17 s, later runs from kept objects): each went
  through the menus and the first level's whole load and stopped at stop
  9 (a read through a null pointer in `function_31c7d0`+0x63, from
  `solve_operations_31c940`): at 277.8 s after 1,573 frames (load 38 to
  108), at 261.6 s after 1,580 frames (about 100), at 270.6 s after 745
  frames (98 to 122, four other runs beside it) and at 403.1 s after
  1,575 frames (98 to 144). Round 328's run, in a scratch tree at a load
  of 120 to 166, took 364.0 s for 1,580 frames. The window showed every
  presented frame (1,573, 1,580 and 1,575 updates of its surface in the
  three runs that counted them). Its own time in the run with the
  library itself (the third): 0.6 to 1.8 ms a frame for the showing and
  0.01 to 0.24 ms for the events; in the other three the scratch
  stand-in's own work (below) is inside the showing, up to 5.7 ms.
- **The level starts at a fixed count of frames, not at a time.** In
  ten runs (these four, batch A's four below, rounds 327's and 328's)
  the stop came at frames 735 to 745 (three runs here: this round's
  third, and batch A's two on the software path at 736 and 735; round
  327's stop 8 was at 735 too) or at frames 1,573 to 1,588 (the other
  six), 840 frames apart, whatever the second and wherever the load
  began. The load's screen begins when the press script reaches it (the
  press at 200, 230, 260 or 290 s, by how fast the menus went) and then
  lasts to that frame: 9 s in the third run (from frame 643 to 745),
  60 to 110 s in the other three (from frames 730, 886 and 597 to about
  1,575), 92 s on the software path (frames 312 to 736). The cause was
  not looked for: what fits all ten runs is a point counted in presented
  frames from the game's start, not from the load's start and not in
  seconds. So a time to the level compared across runs says little
  without the frame count beside it, and a higher frame rate shortens
  the first level's load directly.
- **What the window shows on the way to stop 9** (the second and fourth
  runs; a scratch stand-in for the window library forwarded every call
  and wrote a row for each update of the window's surface: the time, the
  pixels that are not black and a checksum; four of its copies of the
  surface were looked at and deleted). In the second run 1,580 updates,
  1,497 different pictures: the window never stood still. The load's
  screen came 1.1 s after the press at 200 s (update 886): the game's
  logo in the middle of a dark picture between two bands of small
  figures, about 62,000 of the 307,200 pixels lit, moving in every
  update, at 11 to 12.5 updates a second, for 41 s. From update 1,365
  (242 s) a light filled the picture behind the logo (nearly every pixel
  lit 10 s later) with a bright upright bar across it, for 16.5 s. Then
  the picture faded to black in 22 updates (2.7 s); the last two updates
  were black (261.2 and 261.5 s), and the stop came 0.35 s after the
  first of them, at 261.57 s. The fourth run agrees frame for frame
  where the times differ: the load's screen from update 597 (292.7 s),
  the light from update 1,365 again (381.1 s), the fade in 19 updates,
  the last update (1,575, at 403.01 s) black and the stop 0.06 s after
  it. So at stop 9 the window shows a black picture for a moment and
  goes away with the game: the level's first picture never comes. The
  first run's last surface was black in every pixel too. With the
  player's executable (`--xbe`) the level's opening follows that fade
  (lanes 3 and 6).
- **How the run ended, said by `demo.py`.** The window goes away without
  a word, and the link's report is long, so `demo.py` now ends with the
  link's own note of the run's end and what the run's log adds. In the
  second, third and fourth runs its last three lines were the heading, "the run
  stopped at signal 11 in ... function_31c7d0(void)+0x63 ...: a read at
  address 0x0 (through a null pointer)", and the hint that names stop 9
  and `--xbe`. On last round's kept reports it gives: "the run ended by
  signal 2 (run.log)" with "the window was closed" (the close), "the run
  was interrupted (Ctrl+C) after 91 s" (Ctrl+C), "the run was still
  going after 5 s" with the time limit's line, and for the Windows
  program "ended with status 5: still going after 300 s".
- **The frame rate in the counts line.** The third run had this round's
  `window.c`: its lines gave 39.42 frames a second for the first 100
  frames (the start-up), 1.49, 1.38 and 1.55 for the next 300 (the title
  and the menus, with the 3D scene behind them), 4.22 and 4.51 (the
  campaign's screens) and 7.51 (the load). The link's own rows for the
  same frames give 40.16, 1.51, 1.37, 1.53, 4.22, 4.49 and 7.46. The
  fourth run's lines through its long load: 7.8 to 10.2 a second.
- **Lane 2's pixel span switch** (`HALO2_PORT_PIXEL_SPAN`, round 238 of
  lane 2, on its branch and not on main yet: its two graphics files were
  put over this tree's `port/` in a scratch tree). `demo.py` runs
  started in the same second, the switch at its default (spans) and at 0
  (a pixel at a time), on both drawing paths, held at the menus by a
  script of two presses so that every run draws the same screens; a
  sampler read each game's processor time. From 30 s on:

  | Batch (the host's load) | Path | Spans: frames, a second, processor s a frame | A pixel at a time: the same |
  | --- | --- | --- | --- |
  | B, to 295 s (60 to 158) | Vulkan | 381, 1.44, 1.73 | 387, 1.46, 1.76 |
  | B | software | 132, 0.50, 1.63 | 130, 0.49, 1.63 |
  | C, to 295 s (77 to 93), two pairs | software | 171 and 167, 0.65 and 0.63, 1.61 and 1.54 | 165 and 163, 0.62 and 0.62, 1.71 and 1.64 |
  | D, to 235 s, with lane 2's census (121 to 161) | software | 86, 0.42, 1.51 | 84, 0.41, 1.69 |
  | D | Vulkan | 242, 1.18, 1.74 | 260, 1.27, 1.68 |

  **On the Vulkan path, `demo.py`'s default, the switch changes
  nothing**: the software pixel stage is not used there (the census
  wrote no file in either Vulkan run: the software raster stage was
  given no draw). **On the software path** (`--graphics software`) the
  census gives the drawing threads 289 ns a shaded pixel with spans
  against 324 ns without (449 and 445 million pixels, every draw through
  a pixel program; the costliest shape, a full-screen draw of eight
  stages, 238 against 297 ns), and the game's processor time a frame was
  the same in batch B and 6 % and 11 % less in C and D (in C in all 18
  windows of 30 s). The frame rate moved by 1.5 to 3 % (132, 338 and 86
  frames against 130, 328 and 84): on this host the game had 0.8 to 1.1
  processors on the software path and 2.3 to 3.7 on the Vulkan path, of
  32 with a load of 60 to 161, so the frames a second here measure the
  host's load more than the drawing. A frame of the menus costs 1.5 to
  2.0 processor-seconds on either path. A first batch with the level's
  presses (A) showed why the menus were held: the press script takes the
  next screen every 30 s, so the four runs reached stop 9 at 286, 308,
  327 and 306 s by where their presses fell, not by their drawing; in
  its windows where all four drew the same screens the rates were 1.30
  and 1.23, 1.90 and 1.90, 1.47 and 1.60 (Vulkan) and 0.47 and 0.47,
  0.67 and 0.67, 0.60 and 0.60 (software).
- **The Windows image on main** (`demo.py --fullscreen --seconds 5 --
  --press ... --windows --windows-library msvcrt --windows-run 150
  --windows-desktop`, counts every 20 frames): 71 of 73 port sources
  built for Windows (not the start-up values' loader and not the
  event-device gamepad), 0 stand-ins, 153.7 s under Wine on a desktop of
  its own with no display driver. The window used the system's own
  calls, full screen 1024 x 768, in port 1 beside the script's port 0;
  180 frames shown; its lines gave 9.1 to 20.2 frames a second for the
  first 120 frames (the start-up) and 0.4 to 0.5 at the menus (showing
  5.4 to 9.2 ms a frame, events 2.0 to 6.2 ms: Wine's server). `demo.py`
  ended with both
  reports: "the run was still going after 5 s" with the time limit's
  line for the Linux image, and "the Windows program ended with status
  5: still going after 150 s (the start-up ended it)". The drives were
  deleted by the link.
- **Faults put into copies of the new code:** 16 of 16 in `demo.py`
  caught by the `demo` checks (the run's end never read, read from the
  wrong rows or notes, an older report read, each of the three added
  lines given too often or not at all, the Windows row not read); 6 of 6
  in `window.c` caught by the `rate` checks (the rate over every frame
  so far, the count's start never moved on or never set or set before
  the opening, the frames of the line wrong, seconds a frame).


**Ninth round (round 330): into the first level with the player's
executable, the frames' own line, and what paces the level's start.**
Every run on the library's dummy driver or on a desktop of Wine's with no
display driver, with no display variable; the executable named for the
port's loader (`--xbe`, read in place: nothing it holds is printed or
kept); the run's drives emptied by the link, the kept root of the last
runs deleted, every picture made on the way deleted after it was looked
at.

- **The frame line.** Every line of counts now has a third line for the
  frame it falls on: its number, the seconds since the window opened,
  its size, its pixels that are not black and a checksum of its colours
  (`HALO2_PORT_WINDOW_COUNTS`), made outside the lock and outside the
  window's own time; `demo.py` prints them as a table after the run.
  So which screen a run reached, and when, is in its log without a
  picture: in the runs below the load's screen, the fade's black
  frames, the opening's letterbox and the next level were told apart by
  the pixels not black alone, and a frame seen again by its checksum
  (from the frame lines in the Windows runs; on Linux from a scratch
  stand-in's rows of every update, which hold the same two numbers).
- **Past stop 9 on Linux** (the Vulkan path, round 326's presses, 900
  s): no fault; the game was still going at the time limit, frame
  3,994. The window showed every frame. By the stand-in's rows of the
  surface's updates: the load's screen from update 827 (231.6 s, 10.9 a
  second), the light from 1,365, the fade's black from 1,570 (25 updates
  in 8.8 s), the level's opening in a letterbox from update 1,595 (311.4
  s) for 215 updates at 1.18 a second (the slowest 20 at 0.61 a second,
  the longest wait 3.6 s), a still screen of 81 updates at 46 a second,
  a letterbox of 106 at 5.9 a second, then from update 1,997 (513.4 s)
  the next level's own picture to the end at 5.17 a second, a close,
  still view (196 pictures in 1,998 updates, one of them in 865: nothing
  moved it in this run). The window's own time there: 1.3 to 2.4 ms a
  frame for the showing.
- **With the keys and the mouse alone** (no gamepad script; a scratch
  stand-in for the library put key presses and mouse motion into its
  own event queue; 1,200 s): escape and enter, each held 8 s at the
  campaign script's times, took the game from the title through the
  menus into the level (the load's screen from update 508 at 181.2 s,
  the opening from update 749 at 214.7 s for 239 updates at 1.29 a
  second), and the next level's picture came at update 1,835 (430.7 s).
  From 420 s, every 26 s: the mouse moved down for 6 s and up for 6 s,
  then W was held 8 s. Over the next level's 5,788 updates (7.5 a
  second) 97 % of the updates while the mouse moved and 96 % while W
  was held differed from the update before, against 56 to 62 % in the
  pauses between and 59 to 66 % in the same stretches of the run
  without input; 5,114 different pictures (the run without input: 196).
  Pictures from the first turns showed the same surfaces from other
  angles. So the keyboard and the mouse reach the game in the level,
  through the window's state after each frame's events: 0 reads went
  through the window's call before a read (the event-device backend
  takes the runtime's one slot, "Requests", lane 12); 2,530 events by
  frame 7,600.
- **What paces the level's start** (round 329 found that the level
  started at a fixed count of presented frames, 735 to 745 or 1,573 to
  1,588). A sampler read, every half second, the game's bytes written
  and the sizes of the data files it held open (sizes only). Before the
  level the game copies map files to its cache drive (`z:`), one step of
  its copy each pass of its main loop and of its load loop, each pass
  one presented frame: about two frames a MiB (2.0 to 2.2 from a fresh
  root; 2.8 to 3.0 for the level's map with a kept root), at any frame
  rate. The game wrote 0.5 MiB a presented frame throughout, at 39
  frames a second as at 1.

  | Run (how the level was picked) | Files copied, in MiB, by the frames they took | The level's opening from |
  | --- | --- | --- |
  | campaign script's times (picked at 155 s) | 56.9 (frames 17 to 135), 174.9 (136 to 501), 107.8 (505 to 739) | update 776 |
  | round 326's presses (picked later) | 56.9 (22 to 135), 174.9 (136 to 503), 409.1 (507 to 1,342), 107.8 (1,348 to 1,574) | update 1,594 |
  | campaign times, the root of an earlier run kept (`--root`), the cache drive alone | 56.9 (1 to 133), a 66.0 MiB file open from 135 to 494 (43.6 MiB written meanwhile), 107.8 (497 to 818); the 174.9 and 409.1 MiB files not copied again | update 874 |

  The 107.8 MiB file is the level's map: once the level is picked it is
  copied next, after the file in hand, and the level starts when it is
  done. Picked before the copy reached the 409.1 MiB file, the level
  starts near frame 740; picked after, the 409.1 MiB file goes first
  (835 to 861 frames) and the level near 1,590, which are round 329's
  two counts. A run with both the cache drive and the saves kept went
  from the menus into the next level without the first's opening (its
  letterbox at update 765, 208.5 s, the next level's picture from
  update 874, 235.7 s, against about 430 s from a fresh root).
- **The Windows image into the level** (`demo.py ... -- --press ...
  --windows --windows-library msvcrt --windows-run 840
  --windows-desktop`, counts every 20 frames): main's loader does not
  build for Windows (six names, "Requests"), so a scratch copy of
  `port/library/startup.c` gave them, and the executable was named by
  its `Z:` path (the link turns only the drives', the script's and the
  frame file's paths into Wine's). 72 of 73 port files built for
  Windows (not the event-device gamepad), 0 stand-ins, 843 s under Wine
  with the window on the system's own calls; no fault; ended by its
  time limit. The frame lines: the menus at 1.2 frames a second, the
  load's screen at frame 260 (204.6 s), black at frame 740 (261.9 s),
  the opening's letterbox from 760 at 0.34 a second, the still screen,
  the next level's picture from frame 1,840 (618 s) at 1.54 a second.
  The same run with lane 4's round 352 graphics (its branch's
  `port/graphics`, not on main yet) beside it: the same build, 843 s, no
  fault, black at frame 740, the next level at 1.60 a second; at 49 of
  109 frame lines both runs had the same checksum at the same frame
  (frames 20 to 120, 740, 840 to 1,580 and four in the level).
- **Lane 12's window patch** (`build/lane12-r279-window.diff`: the
  per-port call before a read, the close through
  `port_host_interrupt`) needs lane 12's rounds 278 and 279, which main
  does not have yet, so it is not in these files. Applied by hand in a
  scratch tree with lane 12's `port/runtime` and `port/compat`, with two
  of the window's checks changed to the new behaviour (the late input's
  reads now go through the window's call; with a script that cannot be
  read the runtime keeps port 0, so the window takes port 1), the
  window's tests gave 401 passing and 507 with `--wine --frame-file`,
  and lane 12's runtime test passed (76 calls, 12 host calls).
- **Faults put into copies of the new code:** 19 of 19 in `demo.py`'s
  frames table caught by the `demo` checks (the frame lines kept among
  the window's, a line that only holds one or has more after it taken
  for one, the rates from the wrong line, black or the same picture said
  wrongly, the table not cut or cut wrongly, columns mixed up); 16 of 16
  in `window.c`'s frame line caught by the `summary` checks and the
  others (the fourth byte or the room after a row counted, the sum
  started, ordered or mixed wrongly, one colour byte alone looked at
  for light, the last row left out, the seconds from the wrong start,
  the summary of the wrong frame, the line left out).

**Tenth round (round 331): a long level run on the coordinator's port
branch, the whole log behind `demo.py`'s tables, and the Windows image
with lane 4's round 353.** Every run on the library's dummy driver or on
a desktop of Wine's with no display driver, with no display variable;
the executable named for the port's loader (read in place: nothing it
holds is printed or kept); the sound through lane 11's kernel-library
stand-in with its record of the game's sound sent nowhere; the drives
emptied by the link; no picture made. Load average 87 to 183.

- **The tree:** a scratch copy of the coordinator's port branch
  (`port-voice-speakers`: lane 12's rounds 278 to 280, lane 7's 323 and
  324, lane 4's 353, lane 11's 255) with this round's `port/window` and
  the held patch made on it ("Requests").
- **3,000 s with the keys and the mouse alone** (Linux, the Vulkan path,
  `--sound`, no gamepad script; a stand-in for the window library put
  escape and enter at the campaign script's times into its own event
  queue, then from 420 s every 26 s the mouse down and up and W held
  8 s, and wrote a row of numbers for each update). `demo.py` chose the
  1000 ms sound queue (the branch's sound has the device's clock). The
  window: scale 1 (the dummy driver's room), port 0. By the stand-in's
  rows: the menus to update 521 (181.6 s, 2.9 a second), the load's
  screen from 522, the fade's black from 733 (210.3 s), the opening in
  a letterbox from 759 (219.8 to 402.5 s, 1.0 a second), a still screen
  of 790 updates at 49 a second, a letterbox of 105, then the next
  level from update 1,839 (454.5 s) to the end: 12,157 updates at 4.8 a
  second, 2,759 different pictures. No fault; the time limit ended it at
  frame 13,995.
- **Every read through the window's call:** with lane 12's per-port
  call the event-device backend no longer takes the window's call
  before a read: 12,979 reads of the window's port, and the counts
  lines' calls before a read add up to the same 12,979 (2.8 to 182 us
  a call, as lines' means). Round 330's run without it: none through the
  window's call.
- **The frames table on a long run:** the link keeps the last 20,000
  characters of each stream in `run.log` and the whole of a longer one
  in `run-stderr.txt` (88 KB here). The run's own `demo.py` (this
  round's first form) read `run.log` alone: its table began at frame
  11,100 and its window lines after the opening line. `demo.py` now
  reads the stream whole (`demo.py --frames` on the same log: 139 rows,
  frames 100 to 13,900, and 39 stretches). The stretches, a few lines
  for the run: frames 100 to 700 changing at 3.4 a second (the menus,
  92 to 100 % lit), 800 and 900 at 1.6 a second (63 and 75 %: the
  opening's letterbox), 1,000, then 1,100 to 1,500 the same picture at
  50 a second (the still screen), 1,800 (75 %: the letterbox again),
  and from 1,900 (471 s) the level, stretches of changing pictures at
  2.9 to 7.5 a second (rows 1.6 to 7.8) with a stretch of the same picture every 4 to 11 rows (each
  turn of looking down and up brought the view back to where it was,
  and nothing else in the view moved).
- **The sound through 1000 ms:** `sound: auto output: alsa` (the
  stand-in) and at the end `sound: alsa output: 266 underruns, 72324
  frames dropped`. The stand-in saw the 266 dry spells, 1.56 s in all,
  each at most 33 ms, none in the menus or the opening (the first at
  695 s of sound, 188 of them between 1,500 and 1,800 s); before each,
  the device had held a median 16 ms of its 50 ms over the output's
  last ten writes (18 of the 266 had 40 ms or more), so the output had
  too little to hand on, rather than being held up with its reserve in
  hand ("Requests", lane 11).
- **The Windows image on the branch** (`demo.py ... -- --press ...
  --windows --windows-library msvcrt --windows-run 840
  --windows-desktop`, counts every 20 frames, `HALO2_PORT_XBE` as a `Z:`
  path in the environment): 72 of 73 port files built for Windows (not
  the event-device gamepad), the loader among them, 0 stand-ins, 845 s
  under Wine, ended by its time limit, no fault; the loader found the
  start-up values (no line that they were not). The gamepad script in
  port 0, the window in port 1, every read of it through its call (2,483
  by frame 3,400; 1.2 to 10.8 ms a frame for the window's events and
  1.0 to 9.3 ms a call before a read under Wine, where the call takes
  the window's messages too, as lines' means). In the level at frames 2,680 to 3,400
  (663 to 836 s): 3.6 to 5.2 frames a second, against 1.54 (main's
  graphics) and 1.60 (lane 4's round 352) in round 330's runs there, at
  a higher load. Only those frames' lines are known: the Windows log
  keeps the last 20,000 characters ("Requests", lane 7).
- **The window's tests on the branch:** 411 passing, 0 failing
  natively with this round's final files (408 with its first form);
  under Wine, with the first form, 504 and 509
  of 514 in two runs, each missing other checks that wait for the
  system (the `frames` mode's first window; full screen off and the
  script mode's first window), as the test of HEAD's own untouched
  copy did at the start (504 of 507: the resize mode's way back from
  full screen); the window opened in every one (its opening line). The
  shared Wine display read 0 x 0 for a moment in those runs while other
  Wine programs ran on the machine (round 325). On this round's own
  files without the patch, at the end (load 87): 411 passing natively
  and 517 of 517 with `--wine --frame-file --scale 2`.
- **Faults put into copies of the new code:** 45 of 45 in `demo.py`
  caught by the `demo` checks, none by a crash of the test (the
  stretches' kinds, rates, shares and cut; the split by the share,
  both ways and from the row before; the whole table's file; `--frames`;
  the report after a run; the whole stream's reading, its age and its
  kept part; the queue's default with and without the device's clock).

**Eleventh round (round 332): the lanes' newest rounds together, and the
game's own input state behind the window.** The coordinator's port
branch reached main during the round (#2163, 07:42 UTC), after these
runs began; this branch has not merged main yet, so the held patch stays
held here, and was checked on main's own `port/` at the end ("Requests":
411 natively, 525 with `--wine`). Every run on
the library's dummy driver or on a desktop of Wine's with no display
driver, with no display variable; the executable named for the port's
loader (read in place: nothing it holds is printed or kept); sound off;
the drives emptied by the link; no picture made. Load average 153 to
206.

- **The tree:** a scratch copy of the coordinator's port branch
  (`port-voice-speakers`) with lane 12's round 281 (its 22 port files),
  lane 7's round 325 (`port/link.py`, `port/link/`,
  `port/library/startup.c`) and lane 4's round 354 (its 16 graphics
  files) over it, this round's `port/window` and both parts of the held
  patch ("Requests").
- **900 s on Linux into the level** (the Vulkan path; the link's
  gamepad script pressing into the first campaign level in port 0; a
  stand-in for the window library put keys, mouse buttons and mouse
  motion into its own event queue from 520 s and wrote a row of numbers
  for each update; lane 7's `--sample 2` with five `--watch`es on the
  game's own gamepad states, `g_4e61b8` at 0x24 plus 0x48 a port: the
  analog buttons at +0, the frames each button was down at +0x18, the
  sticks at +0x40). The window: scale 1, port 1 ("port 0 left to the
  gamepad script", the runtime's `port_gamepad_script_port` asked). The
  level from about frame 1,900 (467 s) to the end at 3.2 to 3.9 frames
  a second. No fault; the time limit ended it, and `demo.py` said so
  from the link's new rows: "the run was still going after 900 s; then
  it ended through exit with the exit-time functions (exit 5, 0.7 s
  after the signal; nothing on the standard error after the exit
  began)".
- **The keys and the mouse in the game's own state:** every input the
  stand-in gave the window showed in the game's state for port 1 at the
  next sample, and went back to 0 after it: W held 8 s, the left stick
  up (0x7fff); the mouse moved right and then left at 600 pixels a
  second, the right stick across (about +0x4c67, then about -0x4c88,
  near 60 % at sensitivity 1); the mouse moved down, the right stick
  down; the left mouse button, the right trigger (0xff); R, the X
  button (0xff). Port 0 held the script's A presses (0xff) at its own
  times, and port 1's gamepad stayed plugged in throughout. So the way
  from the library's event queue through the window, the runtime's
  per-port call and the game's own read of the gamepad ends in the
  game's own data, beside a gamepad script in another port.
- **Every read through the window's call:** 2,320 reads of port 1, and
  the counts lines' calls before a read add up to the same 2,320 (1.8
  to 72.8 us a call, as lines' means).
- **The Windows image** (`demo.py ... -- --press ... --windows
  --windows-library msvcrt --windows-run 600 --windows-desktop`, counts
  every 20 frames, `HALO2_PORT_XBE` as a `Z:` path in the environment):
  72 of 73 port files built for Windows (not the event-device gamepad),
  0 stand-ins, and lane 4's weak `port_raster_finish` linked: lld-link
  took the weak definition's default (`graphics_target.c`), and the
  link's duplicates are the one it listed before (a table of a game
  class's calls that a port file also defines), so no duplicate
  definition. The Linux image has it as a weak name. 604.8 s under
  Wine, ended by its time limit (status 5), no fault. The script in
  port 0, the window in port 1 (1,170 reads of it by frame 2,120, each
  through its call: 2.5 to 8.9 ms a call under Wine, where the call
  takes the window's messages too, as lines' means). The level from
  about frame 1,840 (519 s) at 3.3 to 3.9 frames a second (round 331:
  from frame 2,680 at 663 s, 3.6 to 5.2, at a lower load). The frames
  before 1,400 and the window's opening line are not known (the Windows
  log keeps its last 20,000 characters, "Requests", lane 7).
- **The window's tests on that tree:** 411 passing, 0 failing natively,
  `late-input`, `script`, `script-first` and `script-missing` among
  them, now against lane 12's own `port_gamepad_script_port` (the
  Linux test links the runtime's files). Under Wine, 511 of 517 and
  507 of 517 in two runs: each time only the Windows program's `frames`
  mode missed (in one run its window showed 2 frames and then none; in
  the other none). HEAD's untouched copy did the same at the start (507
  of 517) and passed all 517 in a rerun.
- **Why the `frames` mode missed under Wine, and the fix.** Run alone
  (a scratch script), or with a second program of Wine's
  started on another desktop at the same moment (another), the
  mode passed 14 of 14 times at a load of 100 to 166. A scratch copy of
  the test that noted the window's rectangles caught it in its seventh
  full run: after the first frame the desktop read 1024 x 768 and the
  window's inside 640 x 480; after the frame of another size the desktop
  read 0 x 0 and the window's outer rectangle was 119 x 34, its inside
  111 x 0. The system had cut the window's own resize to the smallest a
  window can be, in a moment while the shared display read 0 x 0 (other
  programs of Wine's were starting in the prefix all round: another
  lane's), so nothing could be shown again, and the window took that
  size for the player's. The system backend now keeps the inside the
  window should have and asks for it again at a later frame's events
  once the display reads a size ("The picture: resizing and full
  screen"); the same moment on the way back from full screen (round
  331's misses in the `resize` mode) is covered by it too. The new
  `cut` mode makes the cut on purpose (the display's readings failing
  through the stand-ins, the window cut by the system's own size call)
  and checks the way out; the `frames` mode now notes the window's
  rectangles whenever its size checks fail.
- **Faults put into copies of the new code:** 9 of 9 in `demo.py`'s
  reading of the run's end caught by the `demo` checks (the `ended` row
  never read or read after the first line's note; an empty row taken;
  its note cut; the `end` row's words left out or taken from the
  `ended` row; the time limit's place kept; any row, or the first line,
  read as the row). 6 of 7 in `window_system.c`'s new size code caught
  by the `cut` mode (never asked again; asked again while the display
  reads none; every size message taken as the player's; the player's
  size not kept; a cut never seen as short; the count of asks never
  kept). Two of them were first made so that the build's own warnings
  stopped them, and were made again so that the checks had to; both
  were caught. Missed: the window's own size call not marked as its
  own, which changes nothing the tests can make (the size it sets is
  the size asked).

**Twelfth round (round 333): the held patch's first part in, and the
coordinator's next port branch.** Main, with the coordinator's port pull
request (#2163), is merged into this branch now, so the held patch's
first part is in these files (the call before each read of the
window's port alone, `port_gamepad_port_calls`, and the close through
the runtime's `port_host_interrupt`), kept with every check passing:
412 natively and 526 with `--wine` (a first `--wine` run, at a load of
174, missed the opening of the `display-none` mode, below). The
whole-game runs used a scratch copy of the coordinator's next port
branch (`port-early-depth`, not merged: lane 12's port files to its
round 282, lane 11's to 257 with its device of round 256, lane 7's to
326, lane 4's to 355 and the other lanes'), with this round's files and
the held patch's second part ("Requests"). Every run on the library's
dummy driver or on a desktop of Wine's with no display driver, with no
display variable; the executable named for the port's loader (read in
place: nothing it holds is printed or kept); the drives emptied by the
link; no picture made. Load average 138 to 200.

- **900 s on Linux into the level, the sound through the device's own
  default queue (200 ms)** (the Vulkan path; the link's gamepad script
  pressing into the first campaign level in port 0; a stand-in for the
  window library put keys, mouse buttons and mouse motion into its own
  event queue from 520 s; the sound through lane 11's kernel-library
  stand-in, its record of the game's sound sent nowhere). The window:
  scale 1, port 1 ("port 0 left to the gamepad script", the runtime's
  `port_gamepad_script_port` asked through the second part). The
  stand-in's list of calls holds not one dry spell (no underrun and no
  recovery), where round 331's run through 1000 ms with main's device
  had 266; the mixer took 43,182,932 frames in the 900 s (899.6 s of
  sound at 48,000 a second). The level from about frame 1,900 (459 s)
  to the end at 3.5 to 5.5 frames a second, 3,716 frames presented in
  all; 2,784 reads of port 1 by frame 3,700, every one through the
  window's call. No fault; the time limit ended it through the
  exit-time functions.
- **The Windows image, 600 s under Wine** (`demo.py --xbe FILE ... --
  --press ... --windows --windows-library msvcrt --windows-run 600
  --windows-desktop`, counts every 20 frames): `--xbe` named the
  executable by its host path alone, and lane 7's round 326 link gave the
  Windows program its `Z:` path; the loader found the start-up values (no
  line that it did not), and the level came. 71 of 72 port files built
  for Windows (not the event-device gamepad), 0 stand-ins, 606.5 s,
  ended by its time limit, no fault. The window in port 1 beside the
  script in port 0, 1,002 reads of it by frame 1,960, each through its
  call. The level from about frame 1,840 (560 s) at 3.3 to 3.5 frames a
  second. The Windows program's standard error outgrew the 20,000
  characters `windows/run.log` keeps, and `demo.py` read it whole from
  the run's folder (`windows/run/stderr.txt`) and said so: the opening
  line and all 98 rows of counts, frames 20 to 1,960 (round 332's run
  knew only the frames from 1,400).
- **The window's tests on that tree:** at the end 412 passing natively
  and 526 with `--wine`, every check (lane 12's own
  `port_gamepad_script_port` linked natively; the Windows test's stand-in
  for it). Three earlier `--wine` runs there each missed one check, in
  another mode each time: the way back from full screen in
  `fullscreen-display`, `display-none` and `display-fail` (one of them
  under the hold's second program, as it is made to be). The code on
  those paths is the same in both trees (the disassembly of the window's
  system backend, the library backend, the host layer and the start-up
  compared), and run alone `display-fail` and `display-none` passed 4 of
  4 in each tree at loads of 128 to 153. The checks of the way back now wait for the
  window as the switch on does (up to a second of frames, a note when
  it takes more than one), since the window asks again for a size the
  system cut at a later frame's events.
- **Faults put into copies of the new code:** 10 of 10 in `demo.py`'s
  reading of the Windows program's whole stream caught by the `demo`
  checks (the carriage returns kept, a file older than the run or not
  ending with the kept part read, a stream that was not cut read again,
  the last stream's end or Wine's own stream after it missed, the run's
  folder never found, what follows the stream dropped, the second stream
  never looked at, the file not named as read). The first form of the
  carriage-return fault, the replace of a carriage return left out, was
  missed: reading a file as text already turns the system's line ends
  into plain ones (as the link's own reading does), so that replace did
  nothing, and it is gone.

**Thirteenth round (round 334): the two ways to draw.** The held patch's
second part still waits ("Requests": the coordinator's next port branch
is not on main yet), so this round gave the window the library's 2-D
renderer ("Two ways to draw"). Two runs of the whole game on this tree
(main's port with this round's window), the same but for the way to
draw, one after the other: `demo.py --driver offscreen --xbe FILE --
--press ...` (the Vulkan path, the link's gamepad script pressing into
the first campaign level in port 0, the window in port 1, no sound),
600 s each, on the window library's off-screen driver with no display
variable; the executable named for the port's loader (read in place:
nothing it holds is printed or kept); the drives emptied by the link
(0 files left); no picture made. Load average 120 to 175.

| | The renderer (`auto`: OpenGL on Mesa's llvmpipe) | The surface (`--renderer surface`) |
| --- | --- | --- |
| The opening line | `video driver offscreen, renderer opengl` | `video driver offscreen` |
| Frames presented in 600 s | 1,983 | 1,998 |
| The window's showing, ms a frame (each line of counts) | 6.5 to 11.9 | 9.7 to 16.7 |
| The window's own time by frame 1,900 | 18.6 s | 24.1 s |
| The longest single frame of the window's | 55.8 ms | 173.6 ms |
| How it ended | the time limit, through the exit-time functions; no fault | the same |

Both went through the menus and the load into the level's opening (the
letterbox from about frame 1,800: 464 s into the renderer's run, 494 s
into the surface's) at 1.3 to 2.2 frames a second there. The library's OpenGL renderer and the game's Vulkan device (both
Mesa's, on the processor here) ran side by side in one process with no
fault and no line of the renderer's. At the game's 640 x 480 in a
window of the same size, the renderer took about a quarter less of the
window's own time than the off-screen driver's surface; on a graphics
card the drawing leaves the processor altogether, and a larger window
or full screen widens the gap (the scratch bench of "Two ways to draw":
9 against 105 ms a frame at 3840 x 2160 here). The surface of a real
display's server hands over differently from the off-screen driver's,
so a display's own numbers are the supervised run's (item 16).

- **The window's tests:** at the end 624 natively and 738 with
  `--wine --frame-file FILE --scale 2`, every check (the `renderer`
  mode's 193 checks, `demo`'s `--renderer` check and the cost mode's run
  with `auto` new). The first `--wine` run (load about 170, with other
  lanes' Wine programs in the shared prefix) missed the first frame of
  `input` and the way back from Alt+Enter's full screen in `resize`;
  both modes passed 3 of 3 run alone, and their code (the system's
  backend) is not changed this round.
- **Faults put into a copy of the renderer's code:** 11 of 11 caught by
  the `renderer` runs (the texture's red and blue swapped, the bars not
  cleared, the picture a pixel to the right or stretched over the whole
  inside, the texture not made again at another frame size, the frame's
  row room not skipped, the device's loss ignored, `auto` drawing on the
  surface, `software` making an accelerated renderer, the line for a
  renderer not made left out, the window's line not naming the
  renderer).

**Fourteenth round (round 335): sharp or smooth pixels, and the window
hidden.** Main has had the coordinator's port branch since its pull
request #2166 (2026-12-16), with lane 12's call that the held patch's
second part asks for; this branch has not merged main yet, so the second
part waits for that merge ("Requests"). Checked meanwhile on a scratch
tree of main's `port/` with this round's window and the second part
made by round 333's script: `port/window/test.py` passed all 861 checks
natively, and 987 of 992 with `--wine --frame-file FILE --scale 2`. The
five were all in `fullscreen-display`'s hold (the display read 0 wide
in 112 of 150 readings while other lanes' Wine programs started in the
shared prefix, at a load of about 160; "Full screen and the display's
size"), and that mode passed 3 of 3 run alone.

Two runs of the whole game on this tree (the branch's port with this
round's window), one after the other: `demo.py --driver offscreen --xbe
FILE -- --press ...` as in round 334 (the Vulkan path, the link's
gamepad script pressing into the first campaign level in port 0, the
window in port 1, no sound), 300 s each, on the window library's
off-screen driver (its renderer OpenGL on Mesa's llvmpipe) with no
display variable; the executable named for the port's loader (read in
place: nothing it holds is printed or kept); the drives emptied by the
link (0 files left); no picture made. Load average 90 to 137.

| | `--filter sharp --scale 2`, `HALO2_PORT_WINDOW_ASPECT=16:9` | `--filter linear --fullscreen` |
| --- | --- | --- |
| The opening line | `1707 x 960 (scale 2)`, `renderer opengl, filter sharp` | `640 x 480 (scale 1, ..., full screen next)`, `renderer opengl, filter linear` |
| The picture | 1707 x 960, the whole window (whole factors 2 and 2: the frame drawn at 1280 x 960 first, then linear across) | 1024 x 768, the whole display (linear, 1.6 times each way) |
| Frames presented in 300 s | 1,600 | 1,500 |
| The window's showing, ms a frame (each line of counts) | 23.9 to 36.4 | 6.9 to 13.9 |
| The window's own time by the last line of counts | 47.5 s (frame 1,600) | 16.3 s (frame 1,500) |
| The longest single frame of the window's | 81.8 ms | 67.1 ms |
| A line of the renderer's or the filter's | none | none |
| How it ended | the time limit, through the exit-time functions; no fault | the same |

Both went through the menus and the load into the level's opening (the
letterbox from frame 800 of the first run and 700 of the second, about
190 s in). The sharp picture has twice the linear one's pixels and is
drawn twice by the renderer (the frame into the whole factors' texture,
that texture to the picture); the scratch bench of "Sharp or smooth
pixels" gives 23 to 26 ms for it at 1920 x 1080 here, all of it
llvmpipe's work on the processor. What a graphics card makes of it is
the supervised run's (item 17).

- **The window's tests:** at the end 861 natively and
  992 with `--wine --frame-file FILE --scale 2`, every check
  (new: the `filter` mode's ten runs, the Wine `filter-linear` and
  `filter-sharp`, `demo`'s `--filter` check, and the hidden window's
  checks in `frames`, `renderer` and the Wine `fullscreen-display`).
- **Faults put into a copy of the filter's code:** 19 of 19 caught (the
  filter never applied, the blend's place half a pixel out, the last
  pixel not held, sharp's factor one too large, the rows' weights turned
  round, an unblended row not rounded, a column's second pixel left out,
  green's place one byte off, the two kept lines in one slot, the lines
  kept from the frame before, sharp read as linear, no line for an
  unknown word, the opening line not naming the filter, the renderer's
  texture never linear, the sharp texture scaled by the nearest pixel,
  the frame drawn in place of the sharp texture, that texture kept at
  another size, a texture's scaling not changed, the system backend not
  blending).
- **Faults put into a copy of the hidden window's code:** 5 of 6 caught
  (the window drawn as before, hidden left out of the flags' test, the
  test on the surface's way only, the frames not drawn never counted,
  the status leaving the count out); not caught: minimised left out of
  the library's test, which the test's drivers cannot reach ("Not tested
  here"; Windows's own minimised window is tested under Wine).

**Fifteenth round (round 336): the wait for the display's refresh, and
the held patch's second part in.** This branch has main (with #2166)
since round 335's commit; round 333's script for the second part was
applied here, and the window's tests passed with it ("Requests"). Two
runs of the whole game on this tree, one after the other, as in round
335 (`demo.py --driver offscreen --xbe FILE -- --press ...`: the Vulkan
path, the link's gamepad script pressing into the first campaign level
in port 0, the window in port 1, no sound), 300 s each, with the
library's software renderer (`--renderer software`: its wait is the one
that waits on the off-screen driver, by its own clock), without and
with `--vsync`; no display variable; the executable named for the
port's loader (read in place: nothing it holds is printed or kept); the
drives emptied by the link (0 files left); no picture made. Load average
93 to 138.

| | `--renderer software` | `--renderer software --vsync` |
| --- | --- | --- |
| The opening line | `640 x 480 (scale 1, ...)`, `renderer software` | the same, then `, waiting for the display's refresh` (the off-screen driver tells no rate) |
| Frames presented in 300 s (the link's count) | 1,591 | 902 |
| The window's showing, ms a frame (each line of counts) | 9.6 to 15.2 | 10.8 to 15.5, of which the hand-over 9.7 to 14.2 |
| The window's own time by the last line of counts | 20.5 s (frame 1,500): 13.7 ms a frame | 12.3 s (frame 900): 13.7 ms a frame |
| The longest single frame of the window's | 58.2 ms | 45.5 ms |
| The game's draw calls | 70,641 | 100,522 |
| A line of the renderer's or the wait's | none | none |
| How it ended | the time limit, through the exit-time functions; no fault | the same |

Both went through the menus at the same pace (frames 100 to 500 in the
same 160 s, the same shares of lit pixels) and into the level's load.
From there the two runs took different ways: the first showed the
opening's letterbox from frame 700 (188 s) to 1,300 at about 10 frames
a second, and then the full picture; the second had no letterbox
stretch and drew full pictures at 1.7 to 8 frames a second, with about
110 draw calls a frame against the first run's 44. The presses come at
fixed seconds, so one landing earlier or later in the load may well
have skipped the opening (no picture was kept to tell); the window's
own time a frame was the same 13.7 ms in both, so the difference is the
game's own drawing, not the wait. What the wait does on a graphics
card, and against a tear, is the supervised run's (item 19).

- **The window's tests:** at the end, natively and with `--wine
  --frame-file FILE --scale 2`, every check (new: the `vsync` mode's six
  runs, the Wine `vsync` mode, `demo`'s `--vsync` check and lane 11's
  whole-game queue checks; the report gives the numbers).
- **Faults put into a copy of the wait's code:** 16 of 17 caught (the
  wait never asked of the renderer, twice; asked only in the renderer's
  making; the hand-overs not timed; the display's rate not read; the
  surface's line left out; a wait said on the surface; any word but 0
  asking for it; an unknown word not said; the opening line naming no
  wait, or the wait without its rate; the counts line without the
  hand-overs' time, or with it since the start; the status without the
  time or without the wait's state; the time not added up). Not caught:
  a renderer's refusal of the wait taken as the wait, which no renderer
  here gives ("Not tested here").

**Sixteenth round (round 337): the game's own stop 8, headless, and the
frame rate in the title.** Stop 8 is the physics solver's scratch block
(`g_484b38`), which nothing in the game source makes yet ("Requests":
the record retail links at start-up is missing). Four runs of the whole
game through `demo.py --driver offscreen --renderer software --xbe FILE
-- --press ...` (the Vulkan path, the link's gamepad script pressing
into the first campaign level in port 0, the window in port 1, no sound,
no display variable; the executable named for the port's loader, read
in place: nothing it holds is printed or kept; the drives emptied by the
link, 0 files left; no picture made), each sampled by the link every
15 s with the block's pointer, its buffer's size (+0xc) and its flag
(+0x10) watched. The first two ran side by side, 360 s each, at loads of
120 to 175:

| | this tree, the link's stand-in (`demo.py`'s default) | a scratch tree with the sixth registration (the game's own block; `demo.py` left the stand-in out by itself) | this tree, `--no-stand-ins` |
| --- | --- | --- | --- |
| The block at 15 s (the watch) | the stand-in's record in the image, buffer size 0 | a block of the game's allocator, buffer size 0x4000 (16 KB) | null |
| Where it ended | the time limit, through the exit-time functions; no fault | the same | **stop 8** at 226.6 s, frame 735: a write 0x10 bytes past a null pointer in `function_31c100` |
| The first level | the game time started again at 225.9 s and reached 3,882 ticks by 346 s | the same at 210.7 s, 4,070 ticks by 346 s | its first physics step |
| Frames presented (the link's count) | 883 | 884 | 735 |
| The game's draw calls | 93,330 | 107,451 | 39,740 |
| The window's showing, ms a frame (each line of counts) | 9.3 to 19.5 | 7.8 to 19.3 | 15.2 to 24.0 |

So the game's own record passes stop 8 with no stand-in: the block is
made at start-up, before the first physics step, and the level ran on
it for about 4,000 ticks of game time (some 135 s at 30 a second) with
no fault, as far as the stand-in's run went. The third run is this tree as the game source has
it today, the stop the record answers. A fourth run, the scratch tree
with `-- --stand-in g_484b38` named anyway (60 s): the watch read the
stand-in's record of size 0, not the game's block, as `demo.py`'s note
says (the stand-in fills the global before main, and the registration
makes nothing into a filled one). The window's own lines were the same
in all of them (the opening line, the counts; the mouse cannot be
captured on the off-screen driver, which one line says); the third run
also had the frame rate in the title, named in its opening line.

- **The window's tests:** at the end 986 natively and 1140 with
  `--wine --frame-file FILE --scale 2`, every check (new: the `title`
  mode's five runs, 39 checks; the Wine `title` mode; `demo`'s checks
  of the title's setting and of the game's own answer to stop 8).
- **Faults put into a copy of the title's code** (in a scratch copy of
  the tree): 19 of 19 caught, with the copy as it is passing every
  check. Each of the title's parts (the setting and its word, the
  second's wait, the interval's start and frames, the hidden frames,
  the frame being shown, the form, the status, the opening line, the
  library's and the system's calls, each never loaded or skipped) has a
  fault the tests catch. The first (the rate never put in the title) is
  caught by the build alone, as an unused function, so a second copy
  keeps the function named and is caught by the checks.

**Seventeenth round (round 338): the Windows image's sound through the
output's own default queue.** Lane 11's round 261 relay: with its
test's stand-in device no longer running fast, the Windows image ran the
first level 1,500 s under Wine through the output's own default (200
ms) with no dry spell, so `demo.py --sound windows` (and any run of the
Windows image) now leaves the queue to the output where the tree's
sound marks `whole_game_queue_ms`, as on Linux ("One command", the
sound). Main's sound has no such name yet, so this was checked in a
scratch tree: this worktree's `port/` with lane 11's round 261
`port/sound` (read from its branch), the rest of the tree linked.

- **The dry runs there:** `--sound`, `--sound -- --windows
  --windows-run 900`, `--sound windows -- --windows` and `--sound
  windows` each set no queue and said "the output's own default queue
  (200 ms, measured for the whole game)".
- **The whole game's Windows image through `demo.py --driver dummy
  --sound windows --xbe FILE --seconds 5 -- --press ... --windows
  --windows-library msvcrt --windows-run 960 --windows-desktop`**
  (counts every 20 frames; the executable read in place by the loader,
  nothing it holds printed or kept; the drives emptied by the link, 0
  files left; no picture made). The sound went only to lane 11's
  wave-call stand-in library, built from that tree's own source (it
  plays at a real device's pace on the host's clock and lists its dry
  spells), named by `HALO2_PORT_SOUND_WINDOWS_LIBRARY`; Wine's own sound
  drivers were off for the process, and the Linux sound libraries were
  named as missing files, so nothing could sound. UTC 15:01 to 15:23,
  load 92 to 123:
  - the game's Windows program's own environment (read from the running
    process): the windows output named, and no queue setting, so the
    output took its default;
  - 71 of 72 port files built for Windows (not the event-device
    gamepad), 0 stand-ins; 964.4 s under Wine, ended by its time limit,
    no fault;
  - the sound: the device opened once and played to the end: 46,030,463
    frames (959.0 s at 48,000 a second, at the stand-in's pace to 0.0
    parts in a million), **no dry spell**, and no line of the output's
    own losses at its close (none lost, none dropped); the stand-in's
    own device thread was held up 20 ms or more by the busy host 43
    times (22.8 ms on average, 30.7 at most), each covered by the
    queue; the mixer first moved at 4.45 s and the game's sound update
    ran 3,245 times;
  - the frames: 3,406 presented, 1,172,081 draw calls; the opening's
    letterbox from about frame 1,600 (307 s) and the level from about
    frame 2,080 (524 s) to the end at about 3 frames a second (round
    333's 600 s run without sound: the level from about 560 s at 3.3 to
    3.5);
  - the window in port 1 beside the script in port 0, 3,211 reads of it
    by frame 3,400, each through its call; the frame rate in the title
    named in the opening line.
- **The 5 s Linux run before it** (the same command; `windows` is no
  Linux output, so its sound was silence, as its one line said) ended
  at its time limit as the exit began, by a fault in code the link
  could not name (outside the image and every library it names), on a
  thread other than the main one, 5 s into the menus; round 333's same
  5 s run ended through the exit-time functions. One
  occurrence, not in the window's code; noted for the graphics lane
  (the report's requests).
- **The window's tests:** every check passes, natively and with
  `--wine` (the report's numbers); `demo`'s checks of the whole-game
  queue now hold the Windows image after `--`, `--windows-run=N` and
  `--sound windows` to the output's default, and a tree without the
  name to 1000 ms for the windows output too.
- **Faults put into a copy of `demo.py`'s rule** (in a scratch copy of
  the tree): 5 of 5 caught by the `demo` checks, with the copy as it is
  passing every one: round 337's rule (the windows output keeps its
  queue), the Windows image after `--` keeping its queue, the name
  ignored, the environment's queue ignored where the name is, and a
  tree without the name taking the default.

**Eighteenth round (round 339): the window done with at the close, and
answered within a long frame.** (Round 339 ended before its report;
round 340 checked its logs and wrote this.) Every run here had no
display variable, the dummy or off-screen driver or a Wine desktop with
no display driver, no sound, and the drives emptied by the link (0
files left); where the executable was named for the port's loader it
was read in place, and nothing it holds was printed or kept.

- **The close in the whole game, on Linux** (the menus; the window
  library replaced, through `HALO2_PORT_WINDOW_LIBRARY`, by a scratch
  library of round 339's linked to the real one, which adds the
  library's quit event 60 s after the window's first poll and times
  the hide call; the dummy driver): the quit came 60.46 s in, the
  window was hidden 0.0 ms after it (the call took 0.04 ms; the
  library's flags then said hidden), one line of the window's said it
  was closed, and the run ended by the interrupt signal, as `demo.py`
  and the link's report said (239 frames).
- **The close in the Windows image under Wine** (the menus; a scratch
  line in a copy of the system backend made the close 60.5 s after the
  window's first pump, as the window's procedure does at the close
  message): the close's own work before the interrupt (the mouse let
  go, the window hidden, the gamepad's state handed over) took 180 ms
  under Wine, the exit-time functions began 181 ms after the close with
  the window hidden, and the program ended with the status the system's
  Ctrl+C gives (0xC000013A; 227 frames).
- **How long the window went unanswered in the first level** (three
  runs of 360 s at loads of 82 to 97, the first two side by side, the
  third 9 minutes later beside the two runs on main below: the link's
  gamepad script pressing into the first campaign level, the window in
  port 1, the dummy driver, the link's stand-in for stop 8; a scratch
  line in a copy of `window.c` printed each stretch of more than 0.5 s
  between two takings of the window's events):

  | | as the tree is | the fences' waits in 20 ms steps, an answer between them | the same and an answer at each draw (`port_target_draw_on`, `port_push_run`) |
  | --- | --- | --- | --- |
  | Stretches over 0.5 s from 250 s (the level) | 91 | 96 | 0 |
  | of them over 1 s; the longest | 18; 2.3 s | 14; 2.3 s | none |
  | Stretches over 0.5 s before 250 s (the menus, the loading); the longest | 90; 1.6 s | 81; 2.1 s | 37; 0.95 s |
  | Frames presented; the longest wait for a new frame (the link's table) | 1,807; 2.4 s | 1,807; 2.4 s | 1,020; 2.9 s |

  The answers at the draws had taken the events 1,696 times by 181 s
  (608 frames and 477 reads by then). The third run was slower all
  through (its menus too), beside two other whole-game runs, so its
  frames are not a measure of the calls' cost.
- **Main with the game's own record for stop 8** (merged into main at
  15:20 UTC that day; a scratch tree of main as it was, whose `demo.py`
  was round 336's and did not yet look for the record): two runs side
  by side on the off-screen driver with the presses, the executable
  and the block watched, 420 s and then 560 s. With `--no-stand-ins`
  the block was the game's own at 15 s (a 16 KB buffer), and both runs
  reached the level and ended at their time limits through the
  exit-time functions, with no fault (about 1,900 and 2,400 frames). Without
  it, that `demo.py` passed the link's stand-in: the watch read the
  stand-in's record (size 0) at 15 s and a 16 KB block of the game's
  from 211 s (256 s in the longer run), and both ended the same way.
- **The window's tests** at round 339's end: every check passed
  natively, with the `close-handler`, `quit-handler` and `answer` modes
  new, and with `--wine` (`close` with its three checks at the exit,
  and `answer`). Faults put into scratch copies: the close's, 8 of 9
  caught natively (the one not caught, the wheel's notch left going at
  the close, cannot reach the game's reads: the close's own hand-over
  takes what is left of the notch, and every read works the state out
  again) and 3 of 3 under Wine; the answer's, 6 of 6.

**Nineteenth round (round 340): main with the game's own stop 8, and
the window answered at each draw.** Main now has the record that makes
the physics solver's scratch block at start-up ("Requests", done), so
`demo.py` leaves the link's stand-in out by itself there ("the first
level: no stand-in for stop 8 ... through a start-up registration",
naming the file and line). Three runs side by side, 600 s each, UTC
00:05 to 00:18 on 2026-12-17 at loads of 13 to 50: `demo.py --driver
offscreen --xbe FILE -- --press ...` with no option on the stand-in
(the link's gamepad script pressing into the first campaign level in
port 0, the window in port 1, no sound, no display variable; the
executable read in place by the port's loader, nothing it holds printed
or kept; the drives emptied by the link, 0 files left; no picture
made), each sampled every 15 s with the block's pointer, its buffer's
size and its flag watched:

| | main exactly (`git archive`) | this tree (round 339's window), a scratch line printing each stretch of more than 0.5 s between two takings of the window's events | the same and lane 4's request made in scratch: `port_window_answer()` in `port_target_draw_on` and `port_push_run`, exactly where "Requests" says, nothing else |
| --- | --- | --- | --- |
| Stand-in for stop 8 | none (`demo.py`'s own choice) | none | none |
| The block (the watch) | the game's own from 15 s (a 16 KB buffer), unchanged to the end | the same | the same |
| Where it ended | the time limit, through the exit-time functions; no fault | the same | the same |
| Frames presented; draw calls | 3,084; 962,690 | 3,053; 938,855 | 3,129; 988,298 |
| The game time | started again at 225.7 s (the level's load) and at 421.4 s (the level after its opening) | 225.6 s and 421.2 s | 225.8 s and 421.4 s |
| Stretches over 0.5 s unanswered (from 2 s after the window opened) | (not printed) | 119: 13 before 225 s (the longest 0.84 s), 101 in the opening (14 over a second, the longest 1.78 s), 5 in the level (one over a second, 1.02 s) | 3 in all, the longest 0.52 s (2 before 225 s, 1 in the opening, none in the level) |
| Answers | (none) | 0 | 3,511 by 582 s, 0.050 s in them all |
| Longest wait for a new frame (the link's table) | 2.5 s | 1.8 s | 1.9 s |

What the frames showed (the window's lines of counts every 100 frames,
the same in all three): the menus to about 180 s, the loading screen
(a fifth of the picture lit) to about 215 s, the level's letterboxed
opening (three quarters lit) from about 230 s, and the level itself
(the whole picture) from about 450 s to the end at about 5 frames a
second. So the game's own block carries the first level on main with
no stand-in. And lane 4's two calls alone, without the fences' steps
that round 339's third run also had, keep the window answered: no
stretch of the level, and only three of the whole run, went half a
second without its events taken, while the frames themselves still
waited up to 1.9 s; 3,511 answers cost 50 ms in all, and the run with
them presented as many frames as the two without.

The Windows image of the same three trees under Wine (`demo.py --driver
dummy --xbe FILE --seconds 5 -- --press ... --windows --windows-library
msvcrt --windows-run 900 --windows-desktop`, round 338's command without
the sound and with the block watched; a desktop of Wine's own with no
display driver, Wine's sound drivers off for the process; main's from
00:18 UTC beside the others' builds, the other two side by side from
00:22, loads 12 to 41; the system's own window calls, the window in port
1 beside the script):

| | main exactly | this tree, the scratch line | the same and lane 4's two calls |
| --- | --- | --- | --- |
| Stand-in for stop 8; the block | none; null at 1 s, the game's own (16 KB) from 16 s, unchanged to the end | the same | the same |
| Where it ended | the time limit (900 s), status 5 from the start-up; no fault | the same | the same |
| Frames presented; draw calls | 8,516; 3,870,084 | 8,469; 4,110,761 | 8,322; 4,052,556 |
| The level (the whole picture lit) | from 376 s, about 9 frames a second | from 338 s, 9.05 a second | from 339 s, 8.97 a second |
| Longest wait for a new frame (the link's table) | 6.1 s (at the level's load), 5.3 s (at the start); 10 over 2 s | 0.9 s | 1.1 s |
| Stretches over 0.5 s unanswered | (not printed) | 9, the longest 0.87 s, none in the level | none |
| Answers | (none) | 0 | 5,190 by 882 s, 8.4 s in them (1.6 ms each, under Wine's server) |
| The window's own time at its last counts (frames and reads) | | 19.4 s (the frame's events 0.94 ms a frame) | 8.9 s (0.42 ms a frame) |

So the Windows image also reaches the level on main with the game's own
block and no stand-in. The main run's waits of 5 to 6 s (it ran first,
beside the other two's builds) are the length at which a desktop calls a
window not responding; a run with the calls has none such. Under Wine
an answer costs about 1.6 ms, and 5,190 of them about 1% of the run's
900 s, but they take the events the frames would otherwise take (the
frames' own events halved), so the window's time in all was 17.3 s with
them against 19.4 s without; the run with them presented 1.7% fewer
frames, within what two runs side by side differ by.

**Twentieth round (round 341): a frame's hand-off to the window, timed in
the level.** Nineteen runs of 780 s and one of the Windows image (900
s) into the first level on this tree's base (main with this lane's
rounds 339 and 340), UTC 09:10 to 10:12 on 2026-12-17, up to six side
by side at loads of 24 to 89: `demo.py --driver dummy` or `--driver
offscreen`, `--graphics software` or `--graphics vulkan`, `--scale 2`
(and 3), `--xbe FILE`, `-- --press ...` (round 340's presses), with
`HALO2_PORT_WINDOW_COUNTS=100` and the device's frame times; one run
through the link alone with no window. Scratch copies of the port only:
timers round the device's copy for the window (its own timestamps), the
window's fetch and its present; and a check that drew each frame the
old way beside the new and compared them. The first timer of the
device's copy read the timestamps back with a wait for the whole
device, which this host's software Vulkan driver makes on every read:
two Vulkan runs with it went to the end and two were ended early by an
interrupt (`demo.py` hands it to the link, which ends the run as at its
time limit); none of the four is used, and the timestamps were then
copied into host memory by the device itself, with no wait. Every
other run ended at its time limit through the exit-time functions, no
fault; the drives emptied by the link in all (0 files left, no `z/` or
`n/`); no picture kept. What they measured, and the cuts they held
byte for byte, are in "A frame's hand-off to the window". The first
level came at about 440 to 460 s in each.

**Twenty-first round (round 342): where the events' time goes.** Seven
runs into the first level on this tree's base (main with this lane's
round 341), UTC 18:20 to 18:53 on 2026-12-17, up to four side by side at
loads of 17 to 73: the Windows image under Wine for 900 s (three: the
window's accounting alone, then the accounting and the cuts side by
side) and the Linux image for 780 s on the library's dummy and
off-screen drivers (four: the accounting alone, then with the cuts);
and two more with the cuts and a timer from each frame's events to the
next read, UTC 18:57 to 19:12 at loads of 4 to 33 (the Windows image
for 760 s, nothing posted, and the Linux image on the dummy driver for
660 s). All through `demo.py` with `--scale 1`, round 340's presses and
`HALO2_PORT_WINDOW_COUNTS=100`, the Linux ones on the Vulkan path.
Scratch copies of the window only: in the first three Windows runs a
schedule of keys, the mouse's buttons and the wheel posted to the
window by the game's reads from 520 s, and each of 1,600 reads' states
written down.
Every run ended at its time limit through the exit-time functions, no
fault; the drives emptied by the link in all (0 files left, no `z/` or
`n/`); no picture kept. What they measured is in "Where the events'
time goes"; the two Windows runs with the same posts, before and after
the cuts, wrote the same 1,600 reads' states line for line.

**Twenty-second round (round 343): main with lane 4's answer calls, and
the game by the keyboard alone.** Five runs side by side on this tree
(round 342's branch with main at 8994d9a0f merged, which holds lane 4's
round 363), UTC 06:44 to 07:01 on 2026-12-18 at loads of 16 to 55, all
through `demo.py` with `--scale 1`, the dummy driver, the Vulkan path,
`--xbe` and `HALO2_PORT_WINDOW_COUNTS=100`:

- **The Linux image for 660 s, twice,** with the gamepad timeline's ten
  presses (the window in port 1): the tree as it is, and a scratch copy
  with lane 4's two `port_window_answer()` calls taken out.
- **The Windows image under Wine for 900 s, twice** (a desktop of Wine's
  own with no display driver, twelve presses): the same pair.
- **The Linux image for 840 s with no gamepad script:** the window's
  key script alone, the window in port 0, the link reading the game's
  own input state every 5 s.

All five ended at their time limit through the exit-time functions, no
fault; the link emptied every run's drives (0 files left, no `z/` or
`n/`); no picture was kept. The pairs are in "Answered within a long
frame" ("On main since round 343"): no stretch of half a second
unanswered with the calls, 53 and 25 without. All five reached the
first level's own picture (the Linux runs at row 2,800, 410 to 415 s
after the window opened; the Windows ones at rows 2,700 and 2,800, 341
and 349 s). The keyboard run is in "A
scripted keyboard and mouse": the same menu screens row for row as the
gamepad run, every control in the game's own state in the level, the
pause menu opened by Escape and closed by Backspace. It presented 8,846
frames (the gamepad pair 4,343 and 4,391 in 660 s): from 530 s on, with
the view turned by its keys, it drew 12 to 22 frames a second where the
runs that pressed nothing in the level stayed near 6.

The keyboard run was made once more at the round's end, alone (UTC
11:51 to 12:07, load 16 to 24), on the round's final code, in which the
scripted mouse is given the instant its speed is sampled at ("A
scripted keyboard and mouse"). All 71 steps were made; the level's own
picture came at row 3,900, 396 s after the window opened; the picture
changed with the first key held; the game's own state showed the same
controls as in the first run (the same analog buttons, buttons counted
as held and stick ends, the mouse again at 13105 and 9829), the game's
time stood still under Escape for three readings and went on under
Backspace. It presented 13,100 frames in 837 s (15 to 30 a second from
530 s), with no stretch of half a second unanswered (the longest
0.311 s; 4,958 answers in 0.057 s), ended at its time limit with no
fault and left its drives empty.

The window's buffers for the frame's copy, which lane 4's round 363
also made of cached memory (round 341's request): this host's software
Vulkan driver keeps all its memory in the processor's, so the copy part
is as before (0.25 to 0.33 ms a frame on Linux here, 0.41 to 0.55 under
Wine); a graphics card would show the difference.

**Twenty-third round (round 344): the walk key in the first level.** One
run of the Linux image for 610 s, alone on a quiet host (UTC 11:21 to
11:32 on 2026-12-19, load 2 to 12), through `demo.py` with `--scale 1`,
the dummy driver, the Vulkan path and `--xbe`, no gamepad script and no
gamepad: the window's key script alone (26 steps: round 343's ten menu
presses, then the walk key in the level), the window in port 0, the
link reading the game's own input state (its gamepad record after its
dead zone) at its samples. The level's own picture came at row 5,300,
392 s after the window opened, and the run drew 14 frames a second from
there. What the game's own state showed while each was held:

| Held | The game's left stick (x, y) | Its right stick |
| --- | --- | --- |
| W | 0, 32767 | at rest |
| W with left shift | 0, 16382 | at rest |
| W, left shift let go | 0, 32767 | at rest |
| left shift with A | -16382, 0 | at rest |
| left shift with A and S | -16382, -16382 | at rest |
| left shift with D | 16382, 0 | at rest |
| D, left shift let go | 32767, 0 | at rest |
| left shift with W and L | 0, 16382 | 32767, 0 |

So with the walk key down the game has the left stick at half its own
range (16382 of 32767; half is 16383.5, and the two whole-number cuts,
the window's and the game's dead zone's, take it to 16382), on either
side and on both axes at once, and at its end again when the key comes
up; the right stick's key is at its end with the walk key down. Every
step was made; no stretch of half a second went unanswered (the longest
0.309 s; 4,782 answers in 0.047 s); the run ended at its time limit
through the exit-time functions with no fault, `demo.py` 0; the link
emptied the run's drives (0 files left, no `z/` or `n/`); no picture
was kept.

Then **the Windows image by the keyboard alone**, which no round had
run (round 343's two Windows runs pressed the link's gamepad): 660 s
under Wine on a desktop of Wine's own with no display driver (UTC 11:34
to 11:46, load 3 to 6), the window through the system's own window
calls in port 0, no gamepad script, a key script of 30 steps named by
its Windows path: round 333's twelve menu presses as Escape, Enter and
space, the walk key's steps of the Linux run in the level, then Escape
and Backspace. The window read the 30 steps and made every one. The
first level's own picture came at row 5,000, 305 s after the window
opened, and the run drew 14 frames a second from there (9,900 frames
in all). Escape at 600 s gave one still picture over the next two rows
(the pause menu) and Backspace at 625 s set the pictures going again,
so the keys reached the game in the level there too. (The link reads
the game's own state only in the Linux image; the walk key's values on
Windows are the `walk` and `walk-quarter` modes' of the Windows test
program, "Tests".) No stretch of half a second went unanswered (the
longest 0.310 s; 4,588 answers in 3.3 s); the run ended at its time
limit with no fault, `demo.py` 0, the drives empty, no picture kept.

**Twenty-fourth round (round 345): whether the window opened, told at
once.** Three runs of `demo.py` in a scratch tree (a copy of this
folder's files), the Linux image, the dummy driver, the Vulkan path,
`--scale 1`, no sound, no executable (the menus only), each line of
`demo.py`'s output stamped with its time (UTC 00:25 to 00:31 on
2026-12-20, load 1 to 7):

| Run | What `demo.py` printed, and when | The run's end |
| --- | --- | --- |
| the host's 32-bit library, 150 s | `the window is open: 640 x 480 (scale 1), window library libSDL2-2.0.so.0 2.30.0, video driver dummy, ...` at 58 s, the second the state file was written (0.44 s after the image was written: the game's first frame comes 0.10 s into the run). The link's own lines came only after the run, at 218 s | the time limit, through the exit-time functions, `demo.py` 0; 1,780 frames presented |
| `HALO2_PORT_WINDOW_LIBRARY` naming a made-up file with a 32-bit x86 header alone (`demo.py`'s check passes, the game cannot load it) | `the window could not open (the window library ... is not there); ending the run` at 47 s, the second the state file was written; then the interrupt to the link | the link's report: interrupted 0 s into the run (6 frames presented), the game ended through its exit-time functions; last of all why and what to install; `demo.py` 4 at 53 s |
| `HALO2_PORT_WINDOW_LIBRARY` naming the host's 64-bit library | the refusal with what to install, before anything was started (0.13 s) | `demo.py` 2; the link's report from the run before untouched |

Before this round the second run would have gone its whole time (an
hour by default) with nothing to see and nothing said until its end. The
link emptied both runs' drives (0 files left, no `z/` or `n/`); no
picture was kept.

**Twenty-fifth round (round 346): the console kept between runs.** Four
runs of `demo.py` in a scratch tree, the Linux image, the dummy driver,
the Vulkan path, `--scale 1`, no sound (UTC 20:29 to 21:07 on
2026-12-20, load 20 to 90 from other work): two of 240 s with no input
and no executable (A on blank kept drives, B on A's), and two of 600 s
with round 344's timed key presses into the first level and the
player's executable read in place (C on blank kept drives, D on C's).
Their table is in "Kept between runs": in its first 165 s the game wrote
562 MB to blank drives (A), 352 MB to drives whose last run chose no
menu item (B: the cache copied again), 435 MB to blank drives with the
key presses (C), and nothing to C's drives (D), whose profile and cache
files it left as they were. The window opened in each run (`demo.py`'s
line at 65, 102, 111 and 110 s, the link reusing the tree's objects);
no stretch went unanswered for half a second in A, against 8 in C and
12 in D (the longest 0.59 and 0.69 s), at a load of 80 to 90. The kept folder was deleted after the
runs (no `z/` or `n/` left); no picture was kept.

**Twenty-sixth round (round 347): which graphics card draws.** Runs of
`demo.py --fresh` in a scratch tree, the Linux image, the dummy driver,
the Vulkan path, `--scale 1`, no sound, no executable, no input (UTC 04:26
to 04:35 on 2026-12-21, load 30 to 37): 100 s on this host's own device and
two of 15 s with a stand-in Vulkan loader of two made-up cards. Their table
is in "Which graphics card draws": what `demo.py` said before the build was
the device the game then asked for in each. The window opened 50 to 70 s
after the command (the link building the scratch tree's objects or reusing
them). The link emptied the runs' drives; no picture was kept.

**Twenty-seventh round (round 348): the Windows program on kept drives,
and in a folder for a Windows PC.** Runs of the whole game's Windows
program under Wine in a scratch tree (a copy of this folder's files), no
sound, at a load of 17 to 200 from other work (UTC 21:52 to 22:30 on
2026-12-21), each through `demo.py` with the Linux program built and not
run:

- **Twice 300 s on kept drives** with timed key presses into the first
  level, runs E and F of "Kept between runs": 427 MB written in the first
  165 s on blank drives, 4.6 MB on the first run's. `demo.py` printed the
  Windows program's opening line (the system's own window calls, scale 1)
  93 and 138 s after the command (the build before it; the game's first
  frame came 2.4 and 3.0 s into the program). After each it named the
  device that drew (llvmpipe) and the time limit. No stretch without an
  answer was longer than 0.6 s.
- **With no display and no desktop of Wine's own**: the system refused the
  window, `demo.py` said so at once, the interrupt reached the link and
  the program together, and the program ended by its own Ctrl+C handler
  2 s into its run (the status the system's Ctrl+C gives, 0xC000013A, whose
  low byte the link's report has as 58); `demo.py` 4, with why last of
  all.
- **Ctrl+C to `demo.py` 16 s into a run on a desktop of Wine's own** (a
  120 s time limit): it said the interrupt was passed on, the link waited
  30 s for the program, which no interrupt reaches there, and reported
  so; `demo.py` 130, the drives kept (18 files), the game that still ran
  on them named with its process, and nothing stopped. A new run at once
  on the same drives was refused before any build (2), and its dry run
  said the drives are in use.
- **From the folder `--windows-folder` makes** (8.8 MB, 4 minutes to
  build at a load of 180), by Wine's command interpreter on a desktop with
  no display driver, 60 s at a time: the game opened its window, drew 200
  frames (the two its log counts, the 100th and the 200th, not black)
  and kept its 4 drives beside the start file. A
  second start 25 s in was refused. The first such pair found a fault: the
  refused start had already deleted `window.txt`, so the first one told
  its player that the game ended before its first frame. The start file
  now looks for the running game first (test "play again"), and names the
  status of an end it has no words for; the pair run again gave the
  window's own line, the device, and status 5, the time limit's.

The drives of every run were deleted after them; no picture was kept.

## Requests

None open.

Done in round 348 (both on main: `git log origin/main --grep`):

- **Lane 7 (`port/link.py`, `windows_run`), the kept drives for the
  Windows program** (asked in round 346): its round 340 (1e2831590) gives
  the Windows run `--port-root` and `--keep-run-files` as the Linux run
  has them, so `demo.py`'s kept drives serve both programs ("Kept between
  runs").
- **Lane 7 (`port/link.py`), the window's file settings in the Windows
  run** (asked in round 345): `WINDOWS_PATH_SETTINGS` now names
  `"HALO2_PORT_WINDOW_STATE_FILE"` and `"HALO2_PORT_WINDOW_MAP_FILE"` too,
  so `demo.py` watches the Windows program's window, and `--map-file`
  reaches it.

Done in round 346:

- **Lane 4, round 365 (relayed): `port_window_answer` free with no
  window.** It read the clock and took the window's lock before it tested
  whether the window was open. It now reads one flag first (set and
  cleared with the window's state) and returns with no clock read and no
  lock while no window is open ("Answered within a long frame"; the test
  counts the host's calls on the calling thread over 1000 answers: none).
  Lane 4's device already calls it only while a window is wanted, so
  nothing changes on its side.

Done in round 343 (lane 4's round 363, on main since the port's pull
request #2201, 2026-12-18; checked in the whole game, "Measured with the
whole game", twenty-second round):

- **Lane 4 (`port/graphics/`), for "Answered within a long frame"
  (round 339):** at each of the game's draws on the presenting thread,
  call `port_window_answer()` (`port/window/window.h`). It returns at
  once (a lock and a clock read) when there is no window, on another
  thread, or within 50 ms of the window's last events, so a call at
  every draw costs next to nothing:
  - `port/graphics/graphics_target.c`, `port_target_draw_on` (the
    definition, not the declaration above it), after its declarations
    (after the line `int pixel_on;`);
  - `port/graphics/graphics_draw.c`, `port_push_run`, after its
    declarations (after the line `static int running;`); that file
    then includes `../window/window.h` after its own includes (after
    the line `#include <string.h>`; `graphics_target.c` already
    includes it, for `port_window_present`).
  Measured in scratch copies (round 339, "Measured with the whole
  game", eighteenth round): with these two calls (and the fences' waits
  below) no stretch of the first level went unanswered for half a
  second, against 91 such stretches (18 over a second, the longest
  2.3 s) without them, although its frames still took up to 2.9 s.
  Waiting for the device's fences in 20 ms steps with the call between
  them, as this request asked at first, did not help (96 stretches, the
  longest 2.3 s): the long frames are the device's drawing, not its
  waits. Round 340 measured the two calls alone, placed exactly as
  above, in a scratch copy of main (with lane 4's rounds 357 and 358)
  and round 339's window (nineteenth round): in 600 s with the first
  level from about 450 s, three stretches went half a second
  unanswered, the longest 0.52 s and none in the level, against 119
  (the longest 1.78 s) without the calls in the run beside it; 3,511
  answers took 50 ms in all, and the run presented as many frames
  (3,129 against 3,053 and main's own 3,084). In the Windows image
  under Wine (900 s each): none against 9 (the longest 0.87 s); 5,190
  answers took 8.4 s (1.6 ms each under Wine's server), but the
  frames' own events took less with them (the window's time in all
  17.3 s against 19.4 s), and the run presented 8,322 frames against
  8,469. Both calls are in lane 4's files as asked; on main the
  window went no half second unanswered in 660 s on Linux or 900 s under
  Wine ("Answered within a long frame", "On main since round 343").
- **Lane 4 (`port/graphics/graphics_vulkan.c`), for "A frame's hand-off
  to the window" (round 341):** the buffers the present's commands copy
  the window's frame into are read by the processor once a frame (the
  window's pass over the whole frame), but they are made with the plain
  host-visible kind of memory, which on a graphics card is usually
  memory the processor does not cache, where such reads are several
  times slower. In `port_vk_window_record`, at its call of
  `port_vk_host_buffer` (inside `if (copy->size < size)`, after the old
  buffer's release), ask first for memory that is host-visible,
  coherent and cached, and fall back to today's kind when the host has
  none: for example a `port_vk_host_buffer` that takes the wanted
  memory kinds, or a second `port_vk_allocate` try in it for this
  buffer only. The device's other host buffers (the carry state, the
  uniforms, the staging ring) are written by the processor and read by
  the device, so they stay as they are. This host's software Vulkan
  driver keeps all its memory in the processor's (cached either way),
  so it cannot show the difference: a supervised run on a graphics card
  can, by the window's counts line (the frame's copy part) before and
  after. Nothing in the window changes. Done: `port_vk_window_record`
  asks for host-visible, coherent and cached memory first.

Done in round 342:

- **Lane 7 (`port/link/stand_ins.cpp`, `port/link.py`), the stand-in for
  stop 8 (round 340's request):** lane 7's round 332 retired the link's
  stand-in for `g_484b38` (on main with lane 7's round 333 commit,
  a5d14b3b8): the link offers no stand-in now, and a `--stand-in` naming
  it is left out with a line. `demo.py` already left it out on main,
  where the game's own record fills the block; nothing more is needed.

Done in round 340:

- **The game source (stop 8):** the record that makes the physics
  solver's scratch block at start-up is on main (`src/unknown_2d7540.cpp`,
  `g_466dd8`; commit 52cf5503f, merged at 15:20 UTC on 2026-12-16).
  `demo.py` finds it and leaves the link's stand-in out; round 340 ran
  the whole game on main that way ("Measured with the whole game",
  nineteenth round).
- **Lane 11 (`port/sound`), for `demo.py`'s sound queue:** lane 11's
  rounds 258 to 262 are on main, with `whole_game_queue_ms` in
  `port/sound/host_output.c`, so `demo.py --sound` leaves the queue to
  the output's own default (200 ms) on main, on Linux and for the
  Windows image (round 340's dry runs). Nothing more is needed.

Done in round 339:

- **Lane 12, round 286 (relayed), for when lane 7's Linux start-up has
  a Ctrl+C handler:** the window's close on Linux goes through the
  runtime's `port_host_interrupt` (since round 333), which leaves a
  program's own handler in place, and the window library's own signal
  handlers are off before it starts (its "no signal handlers" setting),
  so it takes nothing over. Round 339 tests that case (`close-handler`,
  `quit-handler`: the program's handler set before the window opens
  stays in place, runs once at the close and the program goes on), and
  makes the window ready for it: the program goes on after the close
  until its handler ends the run, so the close now hides the window, lets
  the mouse go and leaves its gamepad with nothing held first ("What it
  does"). Nothing more is needed of lane 12 or lane 7 for it.

Done in round 338:

- **Lane 11, round 261 (relayed):** `demo.py` leaves the sound's queue
  to the output for the Windows image too where the tree marks
  `whole_game_queue_ms` (above, and "Measured with the whole game",
  seventeenth round).

Done in round 336:

- **The held patch's second part (lane 12's round 281):** main (with
  #2166) was merged into this branch with round 335's commit, and round
  333's script for the second part applied here: the window asks the
  runtime's `port_gamepad_script_port` (`port/runtime/host_input.h`)
  for the script's port, the Windows test's stand-ins define it, and the
  window's own copy of the rule is gone. `test.py` passes with and
  without `--wine` (the report's numbers).
- **Lane 7, round 328 (`port/link.py` builds every port C object on
  Linux with `-msse2 -mfpmath=sse`):** the window's own command
  (`RUNTIME_CC` in `test.py`, which the link reads for this folder) has
  the same two flags, so the tests build the window as the link does.

On main since the coordinator's port pull request #2166
(`port-early-depth`, 2026-12-16), and in this branch since main was
merged with round 335's commit:

- **Lane 12, round 281 (`port/runtime/host_input.h`):** the script's
  port for host code, `int PORT_HOST_CALL port_gamepad_script_port(void)`
  (0 while the script's file opens, -1 otherwise, fixed once the script
  starts; `port_gamepad_claim` asks it too). The window asks it since
  round 336 (above).
- **Lane 7, round 325 (`port/link.py`):** an `ended` row in `run.txt`
  for every way a run ends (its kind: a fault, a missing function, a
  signal, the time limit, an interrupt, an exit; and the note's words).
  `demo.py` reads it first, whole, and the note in the first line only
  where a link writes no such row (older links), so the same `demo.py`
  reads both; after a time limit or Ctrl+C it adds the `end` row's words
  on how the game then ended.
- **Lane 7, round 326 (`port/link.py`, `windows_run_env`):** the
  Windows program gets `HALO2_PORT_XBE` as a path on Wine's drive `Z:`
  when it is given as a host path, beside the drives, the script and the
  frame file, so `demo.py --xbe FILE` reaches the Windows loader with
  nothing set by hand (round 332's request).
- **Lane 11, rounds 256 and 257 (`port/sound`):** round 331's question
  (the 266 dry spells through 1000 ms in a long level run at a high
  load): the mixer's rendering fell behind the host's clock (no write
  gap of 50 ms; frames at 0.75 to 0.98 of real time), the queue's thread
  was not held up; the two rooms' reverb tails decaying into subnormal
  floats, which the x87 build handles very slowly, took about half the
  device's time. Round 256's device keeps them as zero (the device's
  share of a CPU in the level from 25.6% to 6.8%, no dry spell in 2,400
  s through 1000 ms against 1,958 with the older device).
- **Lane 4, round 354 (`port/graphics/graphics_target.c`):** a weak
  `port_raster_finish` that waits for nothing until lane 2's queue
  defines the strong one. The relayed check: the Windows image links
  with it and no duplicate definition (lld-link took the weak one's
  default; the Linux image has it as a weak name), and runs ("Measured
  with the whole game", eleventh round).

Withdrawn or closed:

- **Lane 4 (`port/graphics/test.py`), round 331's observation:** the
  draw test's frame file without a number passed in rounds 332 and 333,
  at loads up to about 185.
- **Lane 7 (`port/link.py`, `windows_run`), the Windows program's whole
  streams (rounds 331 and 332):** the link has kept them all along: the
  Windows program's standard output and error go to the run's folder
  (`windows/run/stdout.txt` and `stderr.txt`, kept after the run; only
  the drives and the frame file are emptied), and `windows/run.log`
  keeps their last 20,000 characters. `demo.py` reads a cut stream whole
  from there now (round 333), so nothing is needed of lane 7. Lane 7's
  round 327 (not on main yet) also writes a long stream whole as
  `run-stdout.txt` and `run-stderr.txt` beside `windows/run.log`, as for
  the Linux run; `demo.py` keeps reading the run's folder, which every
  link so far writes, so one reading serves both.

In the window since round 333 (on main since the coordinator's port
pull request #2163, 2026-12-16):

- **Lane 12:** the per-port call before a read
  (`port_gamepad_port_calls`, round 278), which also ends the runtime's
  one shared slot that the event-device and Windows backends took from
  the window: the window's call is for its port alone, so every read of
  it goes through the window's call beside any gamepad backend; and the
  run's end the way Ctrl+C ends it (`port_host_interrupt` in
  `host_faults.h`, round 278), which the window's close calls, so the
  window no longer copies the Windows start-up's handler or sets the
  signal itself. Both came in with the held patch's first part (round
  331's, remade in round 332), applied here in round 333 with every
  check passing. Main also has the coordinator's form of the script's
  port (`port_gamepad_script_port` in `runtime.h`, for game objects:
  the first port while the script's file opens, -1 otherwise; the
  runtime's claim leaves that port free); the window kept its own copy
  of that rule until lane 12's host form landed (round 336, above).
- **Lane 7:** the loader's Windows build (`port/library/startup.c`,
  round 324): the Windows image passes stop 9 with the loader itself, no
  scratch copy ("Measured with the whole game", tenth round).
- **Lane 11:** round 327's question (did the 8000 ms queue's lead or the
  kernel library stand-in's 1 ms waits cost the game frames): the
  stand-in now sleeps once until its buffer has room, as a real device's
  write does (about 100 wakes a second, not 750), and the sound device
  renders on its own 10 ms clock while a host output plays, so the queue
  need only cover the host's hold-ups; lane 11 asked for 1000 ms in level
  runs on a busy machine, and `demo.py`'s default is 1000 ms where the
  tree's sound has the clock (2000 ms where it does not).
Done, on main since the port's pull request of 2026-12-16 (#2151, which
brought lanes 4, 7, 11 and B to main; round 328 checked the window
against it in a scratch tree, and round 329 on main itself: "Measured
with the whole game", seventh and eighth rounds):

- **Lane 4 (`port/graphics/graphics_target.c`, `port_target_present`):**
  the device hands each presented frame to `port_window_present` (its
  `port_window_frame`, after the frame file's write; on the Vulkan path
  from a copy the present's own commands make, a frame behind while
  presents do not wait; lane 4's rounds 350 and 351), and
  `port/graphics/graphics_time.c` keeps no thread-local variable, so the
  Windows image runs with it (round 328: 0 stand-ins, 304 s under Wine
  with the window in full screen). `demo.py`'s scratch tree is gone: it
  builds in the tree, and refuses to run in one whose device does not
  call the window.
- **Lane 7 (`port/link.py`):** `--windows-desktop` (round 321), and
  Ctrl+C ending a run with its full report (round 322; `demo.py` hands
  the interrupt to the link where the game ignores it).
- **Lane 11 (`port/sound/host_output.c`):** the queue of up to 10000 ms
  that plays half of itself behind the mixer (rounds 248 to 251);
  `demo.py --sound-queue` takes up to 10000 there with no change here.
- **Codex lane B (`port/library/startup.c`):** the physics library's
  start-up values, read from the player's executable (`HALO2_PORT_XBE`,
  or `default.xbe` at the root of the `d:` drive); `demo.py --xbe`
  names it.
- Earlier: `min` and `max` are in `port/compat/msvc.h` (main,
  2026-12-15); `demo.py` passes no flag for them.
