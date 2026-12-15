<!-- port/window: notes for the port's window: what it does, how a player
     turns it on, the keyboard and mouse map, its calls, how it is tested,
     and what it needs from the other port lanes. -->

# The port's window

`port/window/` puts the game's frames in a window on the host's display
and takes the keyboard and mouse as a gamepad. It is **off by default**:
without `HALO2_PORT_WINDOW=1` nothing of it is loaded and the port runs
as before (frames only to the frame file, `port/graphics/README.md`).

| File | What it is |
| --- | --- |
| `window.h` | the calls for the graphics device and other host code (below) |
| `window.c` | the part both hosts share: the settings, the keyboard and mouse map, the gamepad, the close |
| `window_library.c` | the window through the host's window library, loaded at run time: the open-source SDL library, version 2 (`libSDL2-2.0.so.0` on Linux, `SDL2.dll` on Windows) |
| `window_system.c` | Windows only: the window through Windows's own window calls, loaded at run time, when no library DLL is there |
| `window_backend.h` | what the common part and the two backends share |
| `window_test.cpp`, `window_test_windows.c`, `test.py` | the test (below): the Linux test program, the Windows one, the script that builds and runs both |
| `demo.py` | one command that builds the whole game and runs it in the window (below) |

## One command: the game in a window

    python3 port/window/demo.py --data /path/to/copy

from the worktree root, in a terminal of a desktop session, with your own
copy of the game's data files (`--data` names the folder that holds the
game's `maps` folder; `HALO2_PORT_DRIVE_D` works too). It builds the whole
game with lane 7's link (the first start compiles for some minutes, later
ones reuse the objects) and runs it for up to an hour (`--seconds N`) in
a window at scale 2 (`--scale N`), with the sound off and the keyboard
and mouse plugged in as a gamepad. Closing the window, or Ctrl+C in the
terminal, ends the run. `demo.py --controls` prints the controls,
`--dry-run` what it would set and start. It draws with the Vulkan backend
(`--graphics software` for the software path), keeps the console's
writable drives in a fresh folder that is emptied after the run (`--root
DIR` keeps them in DIR), and takes the sound's switches, a scripted
gamepad and the frame file out of the run's environment. Either way out
ends the run cleanly: the link runs in a session of its own, so Ctrl+C
reaches `demo.py` alone, which hands the interrupt to the game (the same
end as the window's close); the link then writes its report and empties
the run's folder. Ctrl+C while the game is still being built, or a
second time, stops the link itself. After the run
it prints the window's own lines from the run's log: the opening line,
and every 100 frames the counts and the window's own time a frame.

| Press | The gamepad's |
| --- | --- |
| W, A, S, D | left stick (move) |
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

Until the graphics device hands its frames to the window itself (one
call, asked of lane 4: "Requests"), `demo.py` builds in a scratch tree,
`build/port/window/demo-tree`: links to the game's source and a copy of
`port/` in which that one call is added to a copy of the device's
present. The tree's own files are not changed, and the script says which
of the two it does. Until the compiler layer gives the game's files
Microsoft's `min` macro ("Requests", lane 12) it also passes the link the
flag that defines it.

## Turning it on by hand

The window opens at the first frame the graphics device hands it (that
call is lane 4's to add: "Requests" below). For a run of lane 7's link:

    HALO2_PORT_WINDOW=1 HALO2_PORT_WINDOW_SCALE=2 HALO2_PORT_DRIVE_D=/path/to/copy \
        python3 port/link.py --compiler clang --run 600

| Setting | Meaning |
| --- | --- |
| `HALO2_PORT_WINDOW=1` | a window; anything else, or unset, none |
| `HALO2_PORT_WINDOW_SCALE=N` | the window is the frame's size times N, a whole number from 1 to 16 (default 1; lowered when the window would pass 8192 pixels) |
| `HALO2_PORT_WINDOW_MOUSE=S` | the mouse's sensitivity, 0 to 100 (default 1: 1,000 pixels a second is the right stick's end) |
| `HALO2_PORT_WINDOW_CAPTURE=0` | never capture the mouse (default: captured while the window has the focus) |
| `HALO2_PORT_WINDOW_MAP`, `HALO2_PORT_WINDOW_MAP_FILE` | the keyboard and mouse map (below) |
| `HALO2_PORT_WINDOW_LIBRARY` | the window library's file in place of the default; on Windows `system` takes Windows's own calls |
| `HALO2_PORT_WINDOW_DRIVER` | the library's video driver (its own name for it); unset, the library picks one |
| `HALO2_PORT_WINDOW_COUNTS=N` | a line on the standard error every N frames shown: frames, events, the game's reads of the window's port, and the window's own time since the last line ("The window's own cost"; default none) |

Without the library, or with no display to open a window on, one line
on the standard error says so (`port window: no window (...); the run
goes on without one`) and the run goes on as it does without the switch.
When the window opens, one line gives its size, the library and its video
driver, the map and the gamepad port.

## What it does

- **Frames.** Each presented frame (the device's linear 32-bit colour
  formats, 0x12 and 0x1e: blue, green, red and a fourth byte, the form
  the frame file is written from) is copied into the window, each pixel
  N x N, and shown. A frame of another size resizes the window. The
  library's own pixel surface of the window is written (its 32-bit
  formats directly, any other through the library's conversion), so no
  graphics device is needed for it; the frame's pace is the device's (the
  game's own frame interval).
- **The keyboard and mouse as a gamepad.** When the window opens it plugs
  one gamepad into the lowest free port (`port_gamepad_claim`,
  `port/runtime/host_input.h`) and fills it from the keyboard and mouse
  (`port_gamepad_set_state`): just before each of the game's reads of
  that port (the runtime's call before a read,
  `port_gamepad_backend_calls`; on the presenting thread the waiting
  events are taken first), and after each frame's events. A gamepad of the
  runtime's own backends (Linux event devices, Windows's gamepad library,
  the scripted gamepad) keeps its own port beside it.
- **Focus and capture.** While the window has the focus the mouse is
  captured (hidden, held in the window, its motion relative); when the
  focus goes it is let go, and every key and button reads as up (a key
  let go in another window never comes back up here). A click in the
  focused window asks for the capture again.
- **Closing the window** ends the run the way Ctrl+C does: on Linux the
  interrupt signal with its default action (the port sets no handler for
  it; the process ends by the signal and runs no exit-time function), on
  Windows the start-up's handler's way (a thread of the program's own
  calls `exit` with the status the system's Ctrl+C gives, 0xC000013A).
  One line says so first. The library's own handlers of the interrupt and
  termination signals are turned off before it starts, so Ctrl+C and the
  port's own signals (lane 7's time limit) keep their meaning.

The library's video part only is started: its joystick and game
controller parts stay off, so a real gamepad is read once, by the
runtime; its text input (on by default on a desktop) is turned off, as
the map reads keys by position. The window answers its events at each
frame the device presents, so a stretch with no frame (none is known
yet: the loading screens present frames too) would leave it unanswered.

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
| `wheelup`, `wheeldown` | a notch of the wheel: the button down for two hand-overs of the state (each read through the window's call, or each frame's events when another backend has that call), then up for one |
| `mousex`, `mousey` (`mousex~`, `mousey~` turned round) | the mouse's motion, on a whole stick axis only |

| Element | The game's |
| --- | --- |
| `a`, `b`, `x`, `y` | A, B, X, Y (analog buttons 0 to 3, at 255 while held) |
| `rightshoulder`, `leftshoulder` | black, white (analog 4, 5; as lane 12's lines) |
| `lefttrigger`, `righttrigger` | the triggers (analog 6, 7) |
| `dpup`, `dpdown`, `dpleft`, `dpright`, `start`, `back`, `leftstick`, `rightstick` | the digital bits 0x01 to 0x80 |
| `+leftx`, `-leftx`, `+lefty`, `-lefty`, `+rightx`, `-rightx`, `+righty`, `-righty` | a stick's half at its end while a key or button is held (y down positive, as in the gamepad lines; the game's y is up) |
| `leftx`, `lefty`, `rightx`, `righty` | a whole axis, for the mouse's motion |

A key or button pressed and let go again before the state is next
handed to the runtime (a tap) still reaches one read of the game's, so
a tap shorter than a frame is not lost when the game presents few frames
a second: at the hand-over before a read it is shown and is over; at a
hand-over after a frame's events it is shown and kept until a read's
hand-over has shown it too, or until the next frame's events (it has
then been in the runtime for a whole frame).

A key on a whole axis, the mouse's motion on a button, and the elements
the console's pad has not (`guide`, `paddle1` and the rest) are reported
once each on the standard error and left out. A held half wins over the
mouse on the same axis; both halves held is the middle.

**Where lines come from:** `HALO2_PORT_WINDOW_MAP_FILE` (a file), then
`HALO2_PORT_WINDOW_MAP` (lines); `#` starts a comment line. The last
`keyboard` line for this host is the whole map; with none, the default:

    keyboard,default,a:space,a:enter,b:q,b:backspace,x:e,x:r,y:1,y:wheelup,y:wheeldown,
    rightshoulder:g,leftshoulder:f,lefttrigger:mouseright,righttrigger:mouseleft,
    dpup:up,dpdown:down,dpleft:left,dpright:right,start:escape,back:tab,
    leftstick:lctrl,leftstick:c,rightstick:mousemiddle,rightstick:z,
    -lefty:w,+lefty:s,-leftx:a,+leftx:d,
    rightx:mousex,righty:mousey,-righty:i,+righty:k,-rightx:j,+rightx:l,

(one line in the file; broken here). So: W A S D move (the left stick),
the mouse looks (the right stick; I J K L too), the left button fires
(the right trigger), the right button the left trigger, space jumps (A),
Q is B, E and R are X, 1 and the wheel are Y, G black, F white, left
control and C press the left stick, the middle button and Z the right
stick, escape is start, tab back, and the arrows are the pad; enter is A
too, and backspace B, for the menus. These are the port's choices.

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
inside the game's own read of the port.

Not in the account: what the graphics device does to have the frame
ready for the window. On the software path that is nothing (the back
buffer's own memory is handed over); on the Vulkan path the device reads
the image back first (lane 4's code, the same read the frame file
makes), which belongs to the device's time and is spent only while a
window is wanted.

Measured on this host (2026-12-15, a busy machine; the library's dummy
driver, whose hand-over does nothing, so these are the window's own
copy and events; a real display adds the library's hand-over to the
display server, which no test here can reach and the counts line of a
supervised run will show):

| Where | A frame's showing | A frame's events | A read |
| --- | --- | --- | --- |
| `test.py`'s `cost` mode, 640 x 480, scale 1 | about 0.4 ms | 0.001 ms | 0.5 us |
| the same, scale 2 | 0.6 to 0.9 ms | 0.002 ms | 0.5 us (3 us in one loaded run) |
| the whole game, software path, scale 2 (150 frames in 60 s) | 1.6 to 2.0 ms | 0.008 ms | (no read came through the window's call) |
| the whole game, Vulkan path, scale 2 (150 to 180 frames in 60 s) | 1.6 to 2.9 ms | 0.008 to 0.020 ms | (the same) |

In the whole game the window took 0.30 s (software path) and 0.35 s
(Vulkan path) of a 60 s run, opening included: about half a percent,
while the game presented two to three frames a second. The copy is
slower in the game than alone (the frame is not in the processor's
cache, and the drawing threads are busy). The library's off-screen
driver costs several times the dummy driver's time for the same frames
(its own hand-over); it is the tests' second driver and not a measure
of a display.

## The calls (`window.h`)

C calling convention, no platform type, so host code and a game object
can both include the header.

| Call | What it does | Tested by |
| --- | --- | --- |
| `port_window_present(pixels, width, height, pitch, format)` | shows one presented frame (rows top first, `pitch` bytes apart; format 0x12 or 0x1e); the first opens the window and plugs the gamepad in; takes the window's events. 1 when shown; 0 with no window, or a format it does not show, or a pitch shorter than a row. Call it on the presenting thread, once a frame. | `frames` (both drivers), `frame-file`, every mode |
| `port_window_wanted()` | 1 while a window is asked for and has not failed: a caller that must read the frame back first (the Vulkan backend's image) can skip that when it is 0 | `frames`, `off`, `no-library`, `no-display` |
| `port_window_read_status(status)` | what the window is doing: off, open, failed or closed, its size and scale, the gamepad port, focus and capture, frames, events and reads counted, the library's number for the window, the library and driver, and the window's own time by part ("The window's own cost") | every mode; `cost` |

## Tests

    python3 port/window/test.py
    python3 port/window/test.py --frame-file run/frame.bmp --scale 2
    python3 port/window/test.py --wine

`test.py` (Python 3, standard library only, from the worktree root)
builds the window's C files with the port's clang command for the 32-bit
Linux host (its `RUNTIME_CC`, which `port/link.py` also reads), the test
as a game object (`port/probe.py`'s command, `<xtl.h>`), links them with
the runtime's host code and runs one mode a process. **No window ever
reaches a display:** each run has the library's off-screen or dummy video
driver, no `DISPLAY` or `WAYLAND_DISPLAY`, and an empty runtime folder,
and `test.py` refuses any other driver. The test presents frames as the
graphics device would and reads them back from the library's surface of
the window; it puts keyboard, mouse and window events in the library's
own event queue and reads the gamepad through the same four input calls
the game makes (start the devices, poll for changes, open a port, read
its state).

| Mode | What it checks |
| --- | --- |
| `off` | without the switch: no frame shown, no gamepad, the library never loaded (the process's memory map), nothing said |
| `no-library` | the library's file not there: no window, no gamepad, one line, the run goes on |
| `no-display` | the library's X11 driver with no display: the same, the line says "no display" |
| `frames` | (off-screen and dummy drivers, scale 2) the window's size, every pixel of three frames read back (a pitch with room after the rows, both formats, a smaller frame resizing the window), a format not shown and a short pitch refused, 300 more frames |
| `input` | (both drivers) the gamepad's port and insertion, every default key and button, keys reaching the read with no frame between, both halves held, a key and a button tapped between two reads held at the next one and let go at the one after, the mouse's motion past the dead zone, slower motion smaller, a still mouse centred, the wheel's press over two hand-overs, the focus lost letting go of everything (a key that went down just before it too) and the capture, the focus back |
| `late-input` | the whole game's order: the window opens at the first frame and the game starts its input after it, so another backend's start takes the runtime's call before a read and no read goes through the window's call. A held key reaches the game's read after the frame's events and stays until the next frame's; a key and a button tapped within one frame read as held for that frame and let go after the next; a wheel notch is held for two frames |
| `map`, `map-file` | the last keyboard line rules over an earlier one and a gamepad line, keys and buttons it does not bind do nothing, `keyN`, `mouse5`, a turned-round axis, two pairs reported; a map file's line |
| `beside` | a gamepad of the event-device backend (a pipe, `port_evdev_attach`) beside the keyboard's port: each reads its own |
| `cost` | (dummy driver at scale 1 and 2, off-screen at 2) 240 frames of the game's size and 2,000 reads, timed from outside the calls and by the window's own account: the account lies inside the calls' time and is most of it, the opening is counted apart, every frame and read is counted, `HALO2_PORT_WINDOW_COUNTS` prints its line; the numbers are printed and kept in `summary.txt` (the checks are of the account, not of the speed) |
| `close`, `quit` | the window's close and the library's quit: one line, then the program ends by the interrupt signal |
| `frame-file` | (`--frame-file`) a frame file of the graphics device shown pixel for pixel |
| `demo` | (no build, no run) `demo.py`'s controls table holds the default map's pairs, all of them; its dry run sets the window on at scale 2, takes the sound's switch and a scripted gamepad out, refuses to start with no display, and with `--driver dummy` takes the display's variable out; its ways out, with stand-ins for the link and the game: an interrupt sent to its process group reaches the game alone and the link goes on to its own end, and with no game yet it stops the link |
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
import libraries made from the export lists of Wine's DLLs, and runs four
modes: `no-display` on the ordinary desktop (the system refuses the
window: one line, the run goes on, no gamepad plugged in; the line names
both backends, the library's DLL first), and on the desktop without a
driver `frames` (the system backend opens after the library's DLL is not
found, the window's inside is the frame's size times the scale, every
pixel of three frames read back from the window, a resize, a format and
a pitch refused, 100 more frames), `input` (keys by their scan codes,
also the extended ones, a repeat left out, the three buttons, the wheel,
the focus lost and back with the capture held and let go) and `close`
(one line, then the program's status is the one the system's Ctrl+C
gives, 0xC000013A). The program ends itself (a watchdog of its own after
90 s), nothing of Wine is ever stopped, and the run happens only in a
prefix that needs no update. Not reached this way: the mouse's raw
motion (that desktop is not the one the system's input goes to, so
motion cannot be made there; the buttons and the wheel are posted
messages), and the window library's DLL on Windows (none on this host).

Not tested here: a real display (the tests never open one), the
capture's effect (both of the library's drivers refuse it and Wine's
desktop without a driver has no pointer to hold; the tests check that it
is asked for and let go), the mouse's raw motion on Windows, the
library's backend on Windows, and Windows itself (the Windows runs are
Wine's).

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

## Requests

- **Lane 4 (`port/graphics/graphics_target.c`, `port_target_present`):**
  the one call, after `port_frame_file(&target);`:

      port_window_frame(&target);

  with, above `port_target_present`, `#include "../window/window.h"` and

      /* the window (port/window): the frame as the frame file has it */
      static void port_window_frame(struct port_target const *target)
      {
          static unsigned char *pixels;
          static size_t room;
          size_t bytes = (size_t)target->width * target->height * 4;
          if (!port_window_wanted())
              return;
          if (!port_vulkan_on())
          {
              port_window_present(target->bits, target->width, target->height, target->pitch, target->format);
              return;
          }
          if (bytes > room)
          {
              unsigned char *more = realloc(pixels, bytes);
              if (!more)
                  return;
              pixels = more;
              room = bytes;
          }
          if (port_backend_read_back_buffer(pixels, (unsigned)room) == bytes)
              port_window_present(pixels, target->width, target->height, target->width * 4, target->format);
      }

  (the headless path hands over the back buffer's memory as it is; the
  Vulkan path reads the image back as the frame file does, only while a
  window is wanted).
- **Lane 12 (`port/runtime/input.c`):** the runtime has one slot for the
  call before a read (`port_gamepad_backend_calls`), and the Windows
  gamepad backend also fills it; whichever backend comes second takes it
  from the first. The window leaves it to the Windows backend when that
  one has loaded its library (the window's state then reaches the game
  after each frame's events only), and on Linux takes it from the
  event-device backend, which only puts its rumble call there (its
  thread sends the speeds itself). In the whole game the order is the
  other way round: the window opens at the first frame, the game starts
  its input after it, and the event-device backend's start takes the
  slot from the window (0 reads through the window's call in every Linux
  run; the keyboard is then as fresh as the last frame, and a tap is
  kept for it). A per-port call would let both work:
  `void port_gamepad_port_calls(int port, void (PORT_HOST_CALL
  *before_read)(int port))` in `host_input.h`, kept per port in
  `input.c` (cleared by `port_gamepad_disconnect`), and in the port's
  gamepad state read, after `if (port < 0) return result;`, the port's
  call made before the backend's.
- **Lane 12 or 7 (the ways out):** a call that ends the run the way the
  host's Ctrl+C does (on Windows the start-up's handler is static in
  `port/runtime/windows/start.c`), so the window need not copy it:
  for example `void port_host_interrupt(void)` in `host_faults.h`.
- **Lane 12 (`port/compat`, the port's compile of the game):**
  `src/unknown_01cf50.cpp` calls `min`, which the compiler layer's headers
  do not give (Microsoft's C library header gives `min` and `max` as
  macros); the port's compile of that file fails and the whole-game run
  stops before its first frame at a constructor that file should give.
  Measured here with lane 14's game-files-only `--flag` that defines it.
