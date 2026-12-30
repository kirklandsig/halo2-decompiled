# One command: the game in a window

`port/window/demo.py` builds the game from this source and plays it in a window. This page has its options, what it
says before and after a game, and how it makes the Windows program. [Building it](../../docs/building.md) has the
packages it needs.

    python3 port/window/demo.py --data "/path/to/Halo 2.iso"

Run this from the repository's root in a desktop terminal. Give `--data` or `HALO2_PORT_DRIVE_D` the image of your
disc, or the folder that has `maps` in it. The game plays from either and only reads it. In a folder it looks for
`default.xbe` beside `maps`. Use `--xbe FILE` or `HALO2_PORT_XBE` if it is elsewhere.

It says first whether a window can open and what will draw. Then it builds the whole game, some minutes the first time
and later only what changed, and runs it until you end it, in the largest window whose size is a whole multiple of the
game's picture. At the end it says how the run ended and prints the window's own lines. What is wrong with your copy of
the game (a map file missing or cut short) is said at once and again after the run.

| Option | What it does |
| --- | --- |
| `--scale N`, `--fullscreen` | the window's size, or full screen from the start |
| `--mouse S`, `--walk PART`, `--map-file FILE` | the mouse's sensitivity, the walk key's part of the stick, a map of your own |
| `--filter nearest\|linear\|sharp`, `--vsync`, `--renderer ...` | how the picture is drawn ([Sharp or smooth pixels](picture.md#sharp-or-smooth-pixels), [Waiting for the display's refresh](picture.md#waiting-for-the-displays-refresh), [Two ways to draw](picture.md#two-ways-to-draw)) |
| `--no-sound`; `--sound auto\|pulse\|alsa\|windows`, `--sound-queue MS` | Sound defaults to `auto`. The `dummy` and `offscreen` drivers are silent unless you pass `--sound`. Use `--no-sound` to mute. `--sound-queue` sets the queue length in milliseconds. |
| `--card NAME`, `--cards`, `--graphics software` | which graphics device draws; the list of them; the path without one |
| `--root DIR`, `--fresh` | where the console's drives are kept; a blank console that is emptied afterwards |
| `--seconds N` | ends the run after so long (unset: a day, so when you end it; an hour with a driver that shows nothing) |
| `--title-rate` | the frame rate in the title |
| `--controls`, `--dry-run`, `--frames LOG` | print the controls; what would run; the table of an earlier run's frames; and stop |
| `--windows-folder DIR`, `--film-decoder DIR` | the game for a Windows PC in a folder ([On a Windows PC](#on-a-windows-pc)); with the films' decoder beside the program, from the folder `port/library/film_decoder_build.sh` made |
| `--build-name TEXT` | with `--windows-folder`: this build's name, such as "test build 5". The window's title, the first line of `log.txt` and the program's details say it, and `play.cmd` does not start a program that is another build's |
| `--driver dummy` | a check that shows nothing anywhere |
| `--unoptimized`, `--tag TAG`, and more for `port/link.py` after `--` | for work on the port |

- It opens a real window on the display it finds and refuses to start where there is none.
- Ctrl+C ends the game at once. Closing the window [saves the checkpoint and leaves the
  session](closing.md#closed-in-a-campaign-level) first.
- Settings in your environment reach the game, but for a scripted gamepad, the frame file, the sound's wave file and,
  in a silent run, the rest of the sound's. `HALO2_PORT_WINDOW_SCALE`, `HALO2_PORT_WINDOW_DRIVER` and
  `HALO2_PORT_GRAPHICS` do not count either: `--scale`, `--driver` and `--graphics` set those. `demo.py` sets
  `HALO2_PORT_WINDOW` and `HALO2_PORT_WINDOW_STATE_FILE` itself.

After the run comes a table with a row for every 100 frames (when, the frames a
second, the share of pixels that are not black, a checksum of the colors) and the
stretches of black, still and moving pictures it makes, so that the log alone
shows where the game was. The whole table is in `frames.tsv` beside the log.

## Whether the window opened

The port is a 32-bit program, so its window needs the 32-bit form of the
open-source SDL library, version 2 (`libSDL2-2.0.so.0` for 32-bit x86), which many
64-bit desktops lack. On a Wayland desktop SDL draws by OpenGL, whose 32-bit form is a
package of its own: `libegl1:i386` on Debian and Ubuntu. Without that the window is the X server's,
where the mouse can stop turning the view after full screen
([A player's first hour](desktops.md#a-players-first-hour)).

- **Before the build** `demo.py` looks for it as the system's loader would, reads
  each file's kind, and refuses the run (exit 2) where there is none, with the line
  that installs it on Debian, Ubuntu and Fedora. `HALO2_PORT_WINDOW_LIBRARY`
  names a file of your own.
- On a Wayland desktop it also looks for OpenGL's 32-bit form. Where there is none it says so,
  with the line that installs it, and goes on.
- **While the game runs** the window writes one line to the file named by
  `HALO2_PORT_WINDOW_STATE_FILE` at the game's first frame: `open: ` and the
  opening line, or `none: ` and the reason. `demo.py` reads it, says `the window
  is open: ...`, or ends the run with the reason and what to do (exit 4).

A game started by hand writes the same words on its standard error. With no window the runtime ends the game with a
message for the player and status 4 where nobody reads the program's lines, and goes on without a window where somebody
does; `HALO2_PORT_WINDOW_NEEDED` (`1`, `0`) decides it for both ([No window to
open](../../runtime/docs/linux.md#no-window-to-open)). A window that opened where nobody can see it is such a case too:
with no display the library falls back to a driver that draws into memory. A run that asks for such a driver
(`SDL_VIDEODRIVER`, `HALO2_PORT_WINDOW_DRIVER`) has it.

## Which graphics card draws

A 32-bit program reaches a graphics card only through the 32-bit form of its Vulkan
driver. Without one the port still runs, but the processor draws every frame.

`demo.py` builds a small 32-bit program (`host/vulkan_devices.c`) that asks what the
game will get, and says before the build:

- what draws the game: the device's name and whether it is a card, one in the
  processor's package, or a software driver;
- with no card to draw on: the cards this PC has, which of their drivers are here in
  the 64-bit form alone, and the 32-bit packages to install;
- with two cards: which of them. The game takes one of its own before the one in the processor's package.

`--card NAME` (or `HALO2_PORT_VULKAN_DEVICE`) takes a device by a part of its name; a
name that no device has is refused before the build. `--cards` prints the list.
After the run `demo.py` repeats the graphics device's own line on what drew.

## Kept between runs

Allow about 2 GB for saves, settings and caches in `build/port/window-drives`
or `--root DIR`. Use `--fresh` to try a blank console without losing
[your saves](../../docs/saves.md).

- One run at a time: a second one on the same folder is refused, also when the first
  is a game whose `demo.py` is gone.
- The game writes its preferences, and with them the list of the maps it has copied,
  only once a row of the main menu has been chosen. After a run that ends before
  that the next start copies the maps again.

## On a Windows PC

A folder to hand on is made by [player_folder.py](../../link/docs/player_folder.md). For work on the window

    python3 port/window/demo.py --windows-folder DIR

calls that script on Linux, in a Git clone, and makes DIR with the window's options given here written into the program.
[A folder for a player](../../link/docs/player_folder.md) lists what is in DIR, and [Started by a
player](../../runtime/docs/windows.md#started-by-a-player) says what a start does. With `--film-decoder` the decoder of
the game's films goes in too; without it the PC passes the films over ([the two
files](../../library/docs/movies.md#the-windows-decoder)). With `--no-sound` the game in the folder is silent. DIR holds
none of the game's data.

`recomplauncher.json` in it (kept at the top of this repository) tells
[RecompLauncher](https://recomplauncher.com) how to install the folder: it takes the
player's disc image or folder into `game`, starts `play.cmd` on that with the drives in
the launcher's own data folder, and backs up the saves (`u:`) and the preferences. With
`RECOMPLAUNCHER` set, no start waits for a key, and `update.cmd` leaves updates to
the launcher. The file is checked against the launcher's published format; nobody has
started the port from the launcher yet.

## The Windows program under Wine

`demo.py ... -- --windows --windows-run N` runs the Windows program here under Wine for N seconds. The Linux program is
then built and not run, unless `--seconds` asks for it. With `--windows-desktop` too it runs on a desktop of Wine's own
that shows nothing. No Ctrl+C reaches a program there and nothing here stops a Wine process, so only the time limit ends
it (`HALO2_PORT_WINDOWS_SECONDS`, which `--windows-run` sets). When Ctrl+C ends `demo.py` first, it says that the game
still runs on the kept drives, and refuses a new run on them until it has ended.
