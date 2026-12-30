# The port's window

`port/window/` shows the game's frames and takes the keyboard and mouse as a gamepad.
On Linux and Windows a linked program opens no window unless `HALO2_PORT_WINDOW=1`.
The Windows player's program, `play.sh` on Linux and `demo.py` set it for you. On Android the window is on
by default and the app supplies its own controls.

On Linux, install [the tools and libraries](../docs/building.md#the-tools) first.
From the repository's root, give `--data` your disc image or the folder containing `maps` and `default.xbe`.

    python3 port/window/demo.py --data /path/to/copy

This builds the game and opens its window ([its options](docs/demo.md)). Press Escape at the title.
`python3 port/window/demo.py --controls` prints the [keys](docs/controls.md).

## How it works

**A frame's way.** On a desktop the first frame at `port_window_present_frame` opens the window and plugs in its gamepad.
The *backend* fits each frame to the window using SDL on Linux and the Mac or the system calls on Windows.
Android supplies its own gamepads and can show a frame with a brightness curve or take it straight from Vulkan.

**A key's way.** The window's events go through a map of keys into the state of one gamepad, and the game reads that as
it reads a real one. So every control of the game works, and the game does not know about keys. Mouse motion pushes the
right stick, unless the player asks for [aiming with the mouse itself](docs/mouse_aim.md).

**The end.** [Close the window once and wait](docs/closing.md). The game first saves the last checkpoint in a solo
campaign or asks to leave a system link session with other machines.

## The files

| File | What it is |
| --- | --- |
| `window.h` | the calls for the graphics device and other host code |
| `window.c` | the window's life on every system: its settings, the opening, the frames, the events, full screen and the close |
| `window_player.c` | the player's keyboard and mouse as a gamepad: taps, the wheel, the mouse's speed, the focus, and the state for the game's reads |
| `window_map.c` | the play and menu maps, a player's lines and what the log says of them. `window_menu.cpp` recognizes the title and name entry, and `crouch.h` eases the movement stick for keys and touch |
| `window_draw.c` | the picture's place in the window, and its drawing by the processor through each filter |
| `window_script.c` | keys and the mouse played by a script |
| `window_title.c` | what the title says beside the game's name: that it loads, that it waits for a disk, its frame rate, what a close waits for |
| `window_counts.c` | what the window did and what that cost, for a status and the log's lines of counts |
| `window_parts.h` | what the window files share |
| `window_backend.h` | what they and the backends say to each other |
| `window_library.c`, with `window_library_draw.c`, `window_library_place.c`, `window_library_calls.c`, `window_library.h` | Linux and the Mac: the backend on the SDL library, version 2: the window, its events and its mouse; a frame; size, place, full screen and a display that goes away; the library loaded at run time (`libSDL2-2.0.so.0` on Linux, `libSDL2-2.0.0.dylib` in the Mac app) and its calls taken in; what these share |
| `window_system.c`, with `window_system_input.c`, `window_system_place.c`, `window_system_draw.c`, `window_system_calls.c`, `window_system.h`, `window_system_keys.h` | Windows: the backend on the system's own window calls: the window, its messages and its thread; the keys, the mouse and the hold on the pointer; size, place and full screen; a frame; the system's calls taken in, with a test's stand-ins; what these share |
| `window_room.c` | checks for free address space, handles a close that saves a checkpoint or leaves a session, and reads the game's clock |
| `mouse_look.cpp` | reports when a menu or pause takes the buttons and which buttons do the [chosen actions](docs/controls.md#keys-for-single-actions). Also turns the view by mouse or phone tilt. Built as a game file is |
| `demo.py`, with `demo_library.py`, `demo_cards.py`, `demo_sound.py`, `demo_drives.py`, `demo_run.py`, `demo_log.py` | the one command, and the folder for a Windows PC; the window library, the graphics devices, the sound, the kept drives, the link's run, what a run's log tells |
| `host/vulkan_devices.c` | the list of graphics devices for `demo.py`; no part of the game |
| `test.py`, `wine_test.py`, `test_tools.py`, `demo_test.py`, `demo_run_test.py`, `demo_log_test.py` | the tests' scripts: the command and the Linux runs, the Windows program under Wine, what all share; the checks of `demo.py`: what it sets, what it does around a run, what it reads out of a log |
| `window_test.cpp`, `window_test_windows.c` | the two test programs, for Linux and for Windows: what each of their modes needs; the modes are in the parts `window_test_*.h` and `window_test_windows_*.h`, one subject each |
| `window_test_library.c`, `window_test_system.c`, `window_test_room.c`, `window_test_lost.c`, `window_test_vulkan.c` | made-up surroundings: the library and the clock; Windows; the game and its addresses; a renderer that fails; a Vulkan loader |
| `window_test_walk.c`, `window_test_library_walk.c` | random walks over the two backends |
| `window_test_map.c`, `window_test_aim.cpp` | a player's lines under `window_map.c` alone; one player's made-up records under `mouse_look.cpp` |
| `window_test_calls.c`, `window_test_clock.h`, `window_events_test.c` | advance the test clock, count clock reads and lock takings, and check event counts and timings |

`port/link.py` takes the `.c` and `.cpp` files directly in this folder except `*_test.*` and `*_test_*.*`.
The window's C calls begin with `port_window_`. The Linux backend also uses `port_library`, the Windows
one `port_system`. `mouse_look.cpp` defines `port_mouse_aims` and `port_mouse_look`.

## The calls

`window.h` uses the C calling convention and no platform types. Both host code and game code can include it.
Call `port_window_present` on the presenting thread. Each side of the frame must be 1 to 8,192 pixels.
The `pitch` in bytes between row starts must be at least `width * 4` and on Windows a multiple of four.
During a long wait the same thread can call `port_window_answer`. It checks for events at most once
every 50 ms and returns 0 on other threads.

| Call | What it does |
| --- | --- |
| `port_window_present(pixels, width, height, pitch, format)` | shows one frame (rows top first; format 0x12 or 0x1e, 32-bit blue, green, red and a byte that is not a color) and takes the window's events; 1 when it was shown |
| `port_window_wanted()` | 1 while a window is asked for and has neither failed nor been closed: a device that must copy the picture for it can leave that out otherwise |
| `port_window_answer()` | 1 when the window checked for events within a long frame |
| `port_window_mouse_aims(port)`, `port_window_mouse_turn(controller, zoomed, right, down)` | `mouse_look.cpp` checks who aims directly and reports zoom for both mouse modes. Direct aim gives the turn between reads in radians, once |
| `port_window_room()`, `port_window_room_refused()`, `port_window_room_driver(call)` | read the state of the [address space check](docs/closing.md#when-the-addresses-run-out), report a failed allocation from any thread, or register the driver's function to test, reserve and release a block |
| `port_window_menu_screen()`, `port_window_report_input_mode(controller, menu_or_pause)` | identify the menu screen and switch between menu and play controls for the keyboard's player |
| `port_window_set_actions(actions)` | give the window the current button for each play action |
| `port_window_look_presses()` | count requests to log what drew the center of the picture |
| `port_window_read_status(status)` | read the window's state, counts and timings |

`window_backend.h` has the backends' side, and for the tests the read-back of a drawn frame and
`port_window_system_stand_in`, which puts a stand-in in the place of one of the system's calls.

## What is surprising here

- **A picture can pass without a game update.** The window [keeps short presses for an
  update](docs/controls.md#the-map).
- **On Windows the window normally has a thread of its own**, since the system keeps a thread in a loop while its title bar is
  held ([more](docs/desktops.md#held-by-its-title-bar)).
- **On Windows** the backend imports the system's window calls and looks up only five by name: four
  display scaling calls that older systems may lack, and one that only Wine has, by which it knows that
  it runs there. `screen_checks` in `test.py` checks the list and checks that the window never asks for
  keys from the whole desktop.

## Tests

Run from the repository's root with [the Linux build tools](../docs/building.md#the-tools).
For `--wine`, [prepare the prefix](../link/docs/running.md#running-under-wine) first.
The test makes a Wine folder of its own from that prefix in its build folder, so other Wine programs may run meanwhile.

    python3 port/window/test.py                              # Linux
    python3 port/window/test.py --wine                       # Windows too
    python3 port/window/test.py --only keys,made-up-room     # these alone, with what they need

Look for `0 failing` in the last count and check what was skipped.
`build/port/window/summary.txt` keeps the counts and `build.log` keeps the commands and their output.
On Linux the test takes the system's SDL 2. To test with another one, put its folder in `LD_LIBRARY_PATH`.
For an SDL 2 made on SDL 3 ([where it differs](docs/desktops.md)) the test says so as it starts.

To check a frame of your own, first [run `link.py`](../link/docs/running.md) with `copy`
the folder containing `maps` and `default.xbe`.

    HALO2_PORT_DRIVE_D="$PWD/copy" python3 port/link.py --tag try --run 60 --frame 200 --keep-run-files

Check `build/port/try/run.txt` to see whether the game reached frame 200. If it did, run

    python3 port/window/test.py --only frame-file --frame-file build/port/try/run/frame.bmp --scale 2

The test checks the window's pixels at twice the frame's width and height.
It prints the dimensions and checksum of the original frame.

**No window reaches the display.** The tests use off-screen or dummy drivers, or a desktop
with no display. The ordinary tests need no game data. `--only`
takes a run name, its start before `-` or `+`, or a part (`screen`, `made-up`, `demo`, `windows-room`, `windows-map`).
Here are some of the modes. Without the 32-bit window library the modes that need it are reported as skipped.

| Mode | What it checks |
| --- | --- |
| `off`, `no-library`, `no-display` | no window wanted, or none to have: nothing loaded, one line, the run goes on, the state file's words, and calls that cost nothing |
| `frames`, `identical`, `resize`, `renderer`, `filter`, `lost` | every pixel of what is drawn, against the rule worked out again: both formats, scales 1 to 4, the player's sizes with bars, both ways to draw, each filter, a renderer that fails |
| `fullscreen`, `scale` | the full-screen keys and settings, the way back; the scale `auto` chooses |
| `input`, `late-input`, `map`, `changes`, `walk` | keys, buttons, motion, wheel and focus as the game reads them; taps, play and menu maps, changes and the walk key |
| `aim` | aiming with the mouse itself: the angle against the counts at 30 and 60 pictures a second, from a slow and a quick hand, with and without zoom and at different zoom sensitivities; when the view may not turn; the scripts' part; a phone's tilt beside it; and the mouse as a stick when it is off |
| `beside`, `beside-first`, `beside-four`, `script`, `ports-taken`, `ports-free` | sharing ports with real or scripted pads and what happens when scripts take all four |
| `keys` | the key script against the runtime's gamepad script, read for read, and with `--wine` against the Windows program |
| `close`, `quit`, `close-handler`, `quit-handler`, `interrupt`, `terminate` | the close: the line, the way the program ends, the mouse let go and nothing held; the two signals that end a program still do |
| `answer`, `events`, `cost`, `rate`, `summary`, `title`, `vsync` | the window within a long frame; the counts' numbers against the test's own clock; the title; the wait for the refresh |
| `made-up` | the shared part and the library's backend on a library and a clock of the test's own, where any call can be missing or fail; a display with a scale; Windows's calls on a made-up PC with displays, scales, shortcuts and a message queue; full screen and back and the hold on the pointer under Wine, on a desktop that does what GNOME does; the closes in a level and through a PC's sleep; menus, single actions and crouching; taps against the game's updates at 20 to 240 pictures a second; the title of a load and of a black picture; the gamepads while another program is in front |
| `made-up-walk`, `made-up-library-walk` | random walks: 1,500 steps of keys, clicks, holds, displays plugged and unplugged, sleep and frames, from fixed seeds, with the window's state held against a model of it after each step. The Windows ones run with the window's thread and without, and also as under Wine on a slow desktop; the library's with the surface and with the renderer |
| `made-up-map` | every kind of line and of slip: the map that comes of it and the log's words; with `--wine` in a Windows program too (`windows-map`) |
| `made-up-room` | `window_room.c` with a made-up game and the program's address space really used up. It checks the [waits on close](docs/closing.md#closed-in-a-campaign-level), [what happens when addresses run out](docs/closing.md#when-the-addresses-run-out), the driver's chance to free memory, and sessions that end or never answer |
| `made-up-threads`, `made-up-system-threads` | the library's and the Windows calls' programs of `made-up` under the compiler's race detector, where it has one |
| `demo` | `demo.py` with a stand-in link: options, refusals, the state file, the kept drives, the graphics devices, the folder for Windows |

See also [the Wine tests](docs/tests_on_windows.md) and [ten minutes at a real PC](docs/by_hand.md).

## Where the rest is

| Page | What it has |
| --- | --- |
| [One command: the game in a window](docs/demo.md) | the options of `demo.py`; [Whether the window opened](docs/demo.md#whether-the-window-opened), [Which graphics card draws](docs/demo.md#which-graphics-card-draws), [Kept between runs](docs/demo.md#kept-between-runs), [On a Windows PC](docs/demo.md#on-a-windows-pc), [The Windows program under Wine](docs/demo.md#the-windows-program-under-wine) |
| [The controls](docs/controls.md) | each key with what it does in the game; [Your own keys](docs/controls.md#your-own-keys), [The map](docs/controls.md#the-map) |
| [Aiming with the mouse itself](docs/mouse_aim.md) | an angle for each step of the mouse, the game's own rules, a game with other PCs |
| [How the picture is shown](docs/picture.md) | [The picture: resizing and full screen](docs/picture.md#the-picture-resizing-and-full-screen), [The wide picture](docs/picture.md#the-wide-picture), [Sharp or smooth pixels](docs/picture.md#sharp-or-smooth-pixels), [Two ways to draw](docs/picture.md#two-ways-to-draw), [Waiting for the display's refresh](docs/picture.md#waiting-for-the-displays-refresh), [The frame rate in the title](docs/picture.md#the-frame-rate-in-the-title), [While the game loads](docs/picture.md#while-the-game-loads) |
| [When the game is closed, and when it closes itself](docs/closing.md) | [Closed in a campaign level](docs/closing.md#closed-in-a-campaign-level), [When the addresses run out](docs/closing.md#when-the-addresses-run-out) |
| [What a desktop does, and what the window does about it](docs/desktops.md) | [What it does](docs/desktops.md#what-it-does), [What a real Windows PC does](docs/desktops.md#what-a-real-windows-pc-does), [Held by its title bar](docs/desktops.md#held-by-its-title-bar), [Answered within a long frame](docs/desktops.md#answered-within-a-long-frame), [Full screen and the display's size](docs/desktops.md#full-screen-and-the-displays-size), [A player's first hour](docs/desktops.md#a-players-first-hour) |
| [Scripts for keys, and counts](docs/scripts_and_counts.md) | [A gamepad script beside the window](docs/scripts_and_counts.md#a-gamepad-script-beside-the-window), [A scripted keyboard and mouse](docs/scripts_and_counts.md#a-scripted-keyboard-and-mouse), [The window's own cost](docs/scripts_and_counts.md#the-windows-own-cost), [Where the events' time goes](docs/scripts_and_counts.md#where-the-events-time-goes) |
| [The window's tests with Wine](docs/tests_on_windows.md) | the modes of the Windows program, the random walks; [A walk repeated by hand](docs/tests_on_windows.md#a-walk-repeated-by-hand) |
| [Ten minutes at a real PC](docs/by_hand.md) | a list for a person: what no test can show |
