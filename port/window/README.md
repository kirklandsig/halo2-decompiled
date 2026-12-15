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
| `window_test.cpp`, `test.py` | the test (below) |

## Turning it on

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
| `HALO2_PORT_WINDOW_COUNTS=N` | a line on the standard error every N frames shown: frames, events, the game's reads of the window's port (default none) |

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

## The calls (`window.h`)

C calling convention, no platform type, so host code and a game object
can both include the header.

| Call | What it does | Tested by |
| --- | --- | --- |
| `port_window_present(pixels, width, height, pitch, format)` | shows one presented frame (rows top first, `pitch` bytes apart; format 0x12 or 0x1e); the first opens the window and plugs the gamepad in; takes the window's events. 1 when shown; 0 with no window, or a format it does not show, or a pitch shorter than a row. Call it on the presenting thread, once a frame. | `frames` (both drivers), `frame-file`, every mode |
| `port_window_wanted()` | 1 while a window is asked for and has not failed: a caller that must read the frame back first (the Vulkan backend's image) can skip that when it is 0 | `frames`, `off`, `no-library`, `no-display` |
| `port_window_read_status(status)` | what the window is doing: off, open, failed or closed, its size and scale, the gamepad port, focus and capture, frames, events and reads counted, the library's number for the window, the library and driver | every mode |

## Tests

    python3 port/window/test.py
    python3 port/window/test.py --frame-file run/frame.bmp --scale 2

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
| `input` | (both drivers) the gamepad's port and insertion, every default key and button, keys reaching the read with no frame between, both halves held, the mouse's motion past the dead zone, slower motion smaller, a still mouse centred, the wheel's press over two hand-overs, the focus lost letting go of everything and the capture, the focus back |
| `map`, `map-file` | the last keyboard line rules over an earlier one and a gamepad line, keys and buttons it does not bind do nothing, `keyN`, `mouse5`, a turned-round axis, two pairs reported; a map file's line |
| `beside` | a gamepad of the event-device backend (a pipe, `port_evdev_attach`) beside the keyboard's port: each reads its own |
| `close`, `quit` | the window's close and the library's quit: one line, then the program ends by the interrupt signal |
| `frame-file` | (`--frame-file`) a frame file of the graphics device shown pixel for pixel |

Also: the window's C files compile for Windows with the port's Windows
command (as `port/link.py`'s Windows mode builds them, over the runtime's
host layer headers), no object imports a library or system window call
(all are loaded by name), and every name the window defines begins with
`port_window_`. On a host without the library the modes that need it
are reported as skipped and the rest pass. The off-screen driver probes
the host's EGL when it starts and may write two lines of its own on the
standard error; it shows nothing.

Not tested here: a real display (the tests never open one), the
capture's effect (both drivers refuse it; the test checks that it is
asked for and let go), and the Windows backends at run time (they
compile, and join lane 7's Windows image; no Windows host or display was
used).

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
  thread sends the speeds itself). A per-port call would let both work:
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
