# The native port

This folder makes Halo 2 a program of your own PC: the game's decompiled
source, built with another compiler than the console's, and native code in the
place of the console's libraries. It needs no emulator, no console firmware and
no BIOS. It does need your own copy of the game, of which nothing is in this
repository.

The game's source is not changed for it. What the console gave the game comes
from the folders here: Vulkan or the processor for the graphics, the PC's sound,
files, clock, threads, gamepads and network. Where the port fits in the project
is in [docs/RECOMPILING.md](../docs/RECOMPILING.md), "Native port".

For a player: [What works](#what-works-today), [Getting it and starting
it](#getting-it-and-starting-it), [Your saves](#where-the-saves-are), [When
something fails](#when-something-fails), [Settings](#settings).
For work on the port: [First steps for work](#first-steps-for-work) and all that
follows it.

## What works today

| | |
| --- | --- |
| The menus | all of them, with profiles, settings, game types and the lobbies |
| The campaign | plays from the first level on, with its opening scenes and saves. A program that plays by itself has gone from the start through the first four levels into the fifth, on easy; nobody has played the later levels to their end |
| Split screen | up to four players on one PC, a gamepad each |
| System link | two to four copies of the port, from the lobby through a game and back; tried with copies on one PC, Linux and Windows ones together, not yet between two PCs. The folder for a player has it; `demo.py` leaves it out unless you ask ("System link", below) |
| Sound and music | stereo or six speakers. The music needs a decoder your system has or can install |
| Keyboard and mouse | they stand for a gamepad, so every control works |
| Linux and Windows | both programs come from the same source and are made on Linux |
| The online service | not there: nobody signs in, no matchmaking, no friends |
| The game's films | play with their sound where the decoder for them is there: on Linux the system's (the last install line below), on Windows two files beside the program, which you put there ("A folder for a player"). Without it a film is passed over and the game goes on |

**How well it is tried.** Every run on record was made on one Linux PC where the
processor drew the picture, by programs that press the buttons and read the
result. The port has not been run on a real graphics card, with a real gamepad,
or on Windows itself: the Windows program has run under Wine alone. So its speed
on a graphics card is not known, and a first start on another PC may well find
something new. ["What only a Windows PC can show"](#what-only-a-windows-pc-can-show)
lists what to look at.

## Getting it and starting it

For Windows there is a test build: the ZIP file linked in
[the testers' issue](https://github.com/kirklandsig/halo2-decompiled/issues/2316).
Unpack the whole of it; the text file in it says how to start. It holds none of
the game's data.

Everything else is built from this repository on a 64-bit Linux PC, also the
program for Windows, which is then copied over.

You need **your own copy of the game**, in one of two forms:

- the **image of the disc**, one file. The folder for a player, below, takes it
  and copies the game's files out of it once, about 4 GB;
- a **folder with the disc's files**: the `maps` folder, whole, with its map files
  and the `fonts` folder, and `default.xbe` beside it. The port reads some
  start-up values of the physics from `default.xbe`. Without it the menus work and
  the game stops as a level begins, in the campaign and on a split screen.

The port only reads these files. It never writes to them. The game's own copies of
its maps and your saves take about 2 GB more.

### On Linux

1. Install the tools. On Debian and Ubuntu:

       sudo dpkg --add-architecture i386 && sudo apt update
       sudo apt install python3 git clang lld llvm binutils g++-multilib
       sudo apt install libsdl2-2.0-0:i386 libvulkan1:i386 mesa-vulkan-drivers:i386 libpulse0:i386
       sudo apt install libavcodec60:i386

   The port is a 32-bit program, as the game was, so it needs the 32-bit form of
   each library, which most PCs lack. An NVIDIA card needs its own driver's
   32-bit package in place of `mesa-vulkan-drivers`. The last line is for the
   music and the films; the number in the name differs with each release of the
   system.
   Clang 18, LLVM 18, GCC 13 and Python 3.12 are what it was built with.

2. Get the source, build the game and play:

       git clone https://github.com/kirklandsig/halo2-decompiled.git
       cd halo2-decompiled
       python3 port/window/demo.py --data /path/to/your/copy --sound

   The source is about 130 MB. The first start builds everything, two minutes on
   a fast PC and longer on others; later ones build only what changed. It says
   before the build what the PC lacks and which graphics card will draw, and at
   the end how the game ended. It wants a desktop to open its window on: over a
   plain ssh line it says so and ends. `--fullscreen`, `--mouse 1.5` and the
   other options are in [window/README.md](window/README.md), or `--help`.

   The window is dark for some seconds, then the title comes. Press Escape
   there. The first time the game wants a profile: Enter makes a new one, and on
   the screen's keyboard Escape takes the name it offers. Then the main menu is
   there. A game started by this command ends by itself after the time that
   `--seconds` gives, an hour if you give none; the folder below has no such end.

### A folder for a player, for Linux and for Windows

One command on the Linux PC builds the game and puts it into a folder that needs no
source and no tools, and starts with a double click:

    python3 port/link/player_folder.py --linux ~/halo2
    python3 port/link/player_folder.py --windows ~/halo2-windows

It needs the tools above, and for Windows also `sudo apt install libwine:i386` (for
the lists of what Windows's libraries offer; Wine itself is not run). Beside the
folder it leaves the same as one file to copy to another PC, a `.tar.gz` for Linux
and a `.zip` for Windows. The game's films need a decoder that Windows does not have:
copy the files that `port/library/film_decoder_build.sh windows ...` makes from
FFmpeg's source ([library/README.md](library/README.md), "Movies") into the Windows
folder, beside `play.cmd`. Without them the films are passed over there.

| | On Linux | On Windows |
| --- | --- | --- |
| 1. Unpack | the whole `.tar.gz` | the whole ZIP file: nothing runs from inside it |
| 2. What the PC lacks | `check-pc.sh`, right-click, "Run as a Program" | `check-pc.exe`, a double click |
| 3. Play | a double click on `halo2-port` | a double click on `play.cmd` |

The first time a window asks for your copy: choose the disc's image, or
`default.xbe` in the folder of the disc's files. The game looks at it, says in plain
words when something is wrong with it, and remembers it. `READ ME FIRST.txt` in the
folder has all of this, the keys and the way out. [link/README.md](link/README.md),
"A folder for a player", says what else is in it and what each system needs.

- **Linux:** the program starts on Ubuntu 22.04, Debian 12, Fedora 35 and newer, by
  the versions it asks for; it was started on Ubuntu 24.04 only. `sh play.sh --menu`
  puts it into the desktop's menu.
- **Windows:** it has to be a 64-bit one, with the graphics card's current driver,
  which brings Vulkan. The editions with an N in their name need the Media Feature
  Pack for the music.

### The keys

| To | Press |
| --- | --- |
| start from the title; open the menu in a level | Escape |
| move in a menu, choose, go back | the arrow keys, Enter, Backspace |
| move; move slowly | W, A, S, D; left Shift held with them |
| look; fire; throw a grenade | the mouse; its left button; its right button |
| jump; the action button; the melee hit | Space; E or R; Q |
| Y; black and white | 1 or the wheel; G and F |
| press the left stick; the right stick | left Ctrl or C; Z or the middle button |
| full screen | F11 or Alt+Enter |

The keys stand for a gamepad's controls ([window/README.md](window/README.md)
has each, and how to change them). The keyboard is player one and the first
gamepad player two, unless `HALO2_PORT_WINDOW_PLAYER=first` gives both to one
player. A fourth gamepad shares player one with the keyboard.

**To leave**, open the menu in the level, take its last line, and close the
window in the main menu, which has no line that ends the program. Ctrl+C in the
terminal does the same as the window's close. A save under way is finished
first.

### System link

The folder for a player has the networking in it. For `demo.py` it goes behind two
dashes:

    python3 port/window/demo.py --data /path/to/your/copy --sound -- --online-native

Then System Link in the main menu finds other PCs
that run the port on the same network. It uses the ports 31000 to 31006, which
the firewall has to let through. It does not find real consoles: the port has
its own form of the packets. [online/README.md](online/README.md) says more,
also about headsets.

## Where the saves are

The console's own drives are folders on the PC. All of them lie in one place:

| Started with | The folder |
| --- | --- |
| the program, `halo2-port` or `play.sh` on Linux | `~/.local/share/halo2-port` (in `$XDG_DATA_HOME` where that is set) |
| `play.cmd` or the program on Windows | `%LOCALAPPDATA%\halo2-port` |
| either, with a folder named `drives` beside the start file | that folder |
| `port/window/demo.py` | `build/port/window-drives` in the checkout |

`HALO2_PORT_ROOT` names another place for any of them. In it:

| Folder | What it holds |
| --- | --- |
| `u` | your profiles and saved games: the folder to keep a copy of. `port~saves.room` in it (4 MB) keeps room for a save should the disk fill up |
| `z` | the game's copies of its maps, up to 1.5 GB. They can be deleted: the game makes them again |
| `n`, `t` and other letters | settings, and what the game works with |
| `d` | the game's files, when they were copied out of a disc's image |
| `log.txt`, `log-before.txt` | on Linux, what the last game said and the one before it |
| `data-folder.txt` | where your copy of the game is; delete it to be asked again |
| `shapes.bin` | what the graphics card was asked to draw, so that the next start is ready for it |

- **To start from nothing**, delete the folder. **To keep your saves**, copy `u`.
- **A newer version** of the port finds them by itself, wherever you unpack it. Only
  a folder `drives` that you made beside the start file has to come along.
- **Saves of an older version go on**, campaigns too, from Linux to Windows as well:
  the game makes anew, after each load, whatever in a save belongs to one build. The
  oldest tried are of 2026-12-19. Where a version cannot take a campaign, its level
  begins at the start, and nothing says why.
- One game at a time uses a folder. A second one says so and ends. Two on one PC
  need a folder each: `HALO2_PORT_ROOT`.
- For a user with no such folder they are in the folder of the program: in
  `.local/share/halo2-port` for a Linux user with no home, in `halo2-port` where
  Windows names no folder for the user's files. The game says so in one line.

## When something fails

First start the check: `check-pc.sh` on Linux, `check-pc.exe` on Windows. It says
in plain words what the PC lacks and what to do, and leaves the same in
`pc-check.txt`, which holds no name, address or folder and can be sent to
somebody who helps you.

| What you see | What it is |
| --- | --- |
| nothing happens at a double click | on Linux the 32-bit libraries are missing: right-click `check-pc.sh`, "Run as a Program". On Windows the ZIP file was not unpacked |
| a black window and no more | the game cannot use your copy of its files. Its lines, "port link: game data: ...", say which file is missing, cut short or of another build |
| the menus work and the game stops as a level begins | `default.xbe` is not beside the `maps` folder ("Physics library start-up values were not found") |
| a second or more for each picture | the processor draws. The graphics card's Vulkan driver is not there in its 32-bit form; the line "graphics: Vulkan backend ..." says what draws. With no card at all, `HALO2_PORT_RASTER_HALF=1` or `2` helps |
| the game says that the disc is dirty or damaged | the disk is full, or the folder for the saves cannot be written to. The log says which |
| the game says that there are too many profiles | the same, for the folder `u` |
| the game has run out of blocks and offers the dashboard | the disk of the folder `u` is full. The first choice ends the game, and a message says how much is missing; the other one goes on, and a campaign you have is still saved |
| after a death the level begins anew, not at its last checkpoint | the disk was full as the game started, so the checkpoint had no place. The log says so. Leaving the level saves it where you are |
| a gamepad does nothing | the log and the check above say why. On Linux your account may not read it: the package with the rules for gamepads (`steam-devices` on most systems) mends that. Windows's gamepad library knows Xbox pads and those that act as one: a program that shows yours to Windows as an Xbox pad helps |
| the voices are there and the music is not | the decoder is missing; the log has "the music is silent" |
| no sound at all | it is off unless `--sound` was given to `demo.py`; `play.sh` turns it on |
| the first start asks for your copy again and again | the sentence above the question says what is wrong with the file you chose ([link/README.md](link/README.md), "The first start") |
| "a fixed place of the program was taken" | another program, often one that draws over games, sits where the game needs its memory. The game starts again by itself and mostly gets it. Where it does not, end that program |
| the picture tears | `HALO2_PORT_WINDOW_VSYNC=1` |
| the game is gone | the last line of the log says why, in words. Send that log with `pc-check.txt`. It can hold names of folders: look before you send it |

The log is `log.txt`: beside `play.cmd` on Windows, in the folder of the saves on
Linux. One of its first lines says which settings the game was started with. A game
started in a terminal says its lines there instead.

The program ends with one of these numbers, which `play.cmd` puts into words:

| Status | Meaning |
| --- | --- |
| 0 | it ended by itself |
| 2 | another copy runs on one of the same folders, or a fixed place in memory could not be had |
| 3 | a crash, on Windows |
| 4 | no window could be opened |
| 5 | a time limit that was asked for |
| 99 | a crash, on Linux |
| 130, or -1073741510 on Windows | you ended it, by its window or by Ctrl+C |

## Settings

All are environment variables, read when the game starts. On Linux put them in
front of the command (`HALO2_PORT_WINDOW_FULLSCREEN=1 sh play.sh`), on Windows
type `set HALO2_PORT_WINDOW_FULLSCREEN=1` in a command prompt before `play.cmd`.
None is needed to play: `demo.py`, `play.sh` and `play.cmd` set the window, the
graphics card and the sound, and leave alone what you have set.

"On" means unset or `1`, and `0` turns it off. `check`, where it is given, runs
the faster and the plain way side by side, compares them and tells a difference
on the standard error; nothing else changes. The folder in brackets has a README
with more words on each.

| Setting | Values, and what they do |
| --- | --- |
| **Your files (`runtime/`, `library/`, `link/`)** | |
| `HALO2_PORT_DRIVE_D` | the folder that holds your copy's `maps` folder, which is only read; or the name of a disc's image; `ask`: the copy of last time, else you are asked; `ask:NAME`: that one first |
| `HALO2_PORT_XBE` | your copy's executable, where it is not `default.xbe` in that folder |
| `HALO2_PORT_ROOT` | the folder for saves, settings and the copies of the maps ("Where the saves are") |
| `HALO2_PORT_DRIVE_U` and the other letters | one of the console's drives in a folder of its own |
| `HALO2_PORT_DATA_CHECK` | set to anything: the program looks at your files, says what is wrong with them and ends before the game, with status 1 when something was |
| **The window, the keyboard and the mouse (`window/`)** | |
| `HALO2_PORT_WINDOW` | `1`: a window; without it nothing is shown and only a gamepad plays |
| `HALO2_PORT_WINDOW_NEEDED` | `1`: with no window to open the game says why and ends (status 4); `0`: it goes on; unset: `1` where nobody reads its lines |
| `HALO2_PORT_WINDOW_CLOSE` | `now`: the closed window ends the game at once. Unset: a campaign level, or a game with other PCs, is left first, so that the level is saved at its last checkpoint and the others are told; closed once more, it ends at once |
| `HALO2_PORT_WINDOW_ROOM` | the game has 4 GB of addresses, as every 32-bit program, and leaves the level in good order before they run out: the MB that must still fit in one piece, and after a comma the MB held back for the way out (unset `48,48`; `0`: no such watch) |
| `HALO2_PORT_WINDOW_FULLSCREEN`, `HALO2_PORT_WINDOW_FULLSCREEN_KEY` | `1`: full screen from the start; the key that switches it (unset `f11`; `none`), beside Alt+Enter |
| `HALO2_PORT_WINDOW_SCALE` | the window's size in frames, 1 to 16; `auto`: the largest that fits |
| `HALO2_PORT_WINDOW_FIT`, `HALO2_PORT_WINDOW_ASPECT` | `whole`: only whole multiples of the frame; the picture's shape, such as `16:9` |
| `HALO2_PORT_WINDOW_FILTER` | `nearest` (unset), `linear` (soft) or `sharp`: the picture where it is no whole multiple |
| `HALO2_PORT_WINDOW_VSYNC` | `1`: each frame waits for the display's refresh, against tearing |
| `HALO2_PORT_WINDOW_MOUSE`, `HALO2_PORT_WINDOW_CAPTURE` | the mouse's sensitivity, 0 to 100 (unset 1); `0`: the pointer is never held |
| `HALO2_PORT_WINDOW_WALK` | the walk key's part of the stick's way, above 0 and up to 1 (unset 0.5) |
| `HALO2_PORT_WINDOW_MAP`, `HALO2_PORT_WINDOW_MAP_FILE` | your own keys, as a line or a file |
| `HALO2_PORT_WINDOW_PLAYER` | `first`: the keyboard and the first gamepad are one player's |
| `HALO2_PORT_WINDOW_TITLE_RATE` | `1`: the frames a second in the window's title |
| `HALO2_PORT_WINDOW_RENDERER` | how the window draws: `auto`, `accelerated`, `software`, `surface` |
| `HALO2_PORT_WINDOW_LIBRARY`, `HALO2_PORT_WINDOW_DRIVER` | another file for the window library (on Windows `system`: Windows's own calls); that library's video driver |
| `HALO2_PORT_WINDOW_THREAD` | on Windows, `0`: the window has no thread of its own, so the game stands still while its title bar is held |
| `HALO2_PORT_WINDOW_COUNTS`, `HALO2_PORT_WINDOW_STATE_FILE`, `HALO2_PORT_WINDOW_KEY_SCRIPT`, `HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW` | for tests: counts every so many frames; a file that says whether the window opened; keys and mouse from a file, and that file read on as it grows |
| **Gamepads (`runtime/`)** | |
| `HALO2_PORT_GAMEPADS` | `0`: no gamepad of the PC is looked for |
| `HALO2_PORT_GAMEPAD_MAP`, `HALO2_PORT_GAMEPAD_MAP_FILE` | lines for a pad of another layout, in the form of SDL's list of game controllers |
| `HALO2_PORT_GAMEPAD_SWAP_XY` | `1`: X and Y the other way round; `0`: never; unset: so for PlayStation and Nintendo pads |
| `HALO2_PORT_INPUT_DIR`, `HALO2_PORT_GAMEPAD_LIBRARY` | where Linux's devices are looked for; another library in the place of Windows's |
| `HALO2_PORT_GAMEPAD_SCRIPT`, `HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW` | a file of timed presses; `1`: lines added to it while the game runs count too |
| `HALO2_PORT_LINK_PAD` | `port/link.py --press`'s own presses, where the program has no such script |
| **The console's own settings (`runtime/`)** | |
| `HALO2_PORT_LANGUAGE` | 1 English, 2 Japanese, 3 German, 4 French, 5 Spanish, 6 Italian, 7 Korean, 8 Chinese, 9 Portuguese; unset: the PC's own |
| `HALO2_PORT_VIDEO_STANDARD`, `HALO2_PORT_VIDEO_FLAGS`, `HALO2_PORT_GAME_REGION`, `HALO2_PORT_LAUNCH_DATA`, `HALO2_PORT_AUTO_LOGON` | what the console's menus would have set |
| **The log and the program (`runtime/`)** | |
| `HALO2_PORT_LOG` | `0`: no log on Linux, and no message windows on either system |
| `HALO2_PORT_LOG_MB` | how long the log may get, 1 to 2000 MB (unset 8; `0`: no limit); past it the middle is left out |
| `HALO2_PORT_RECIPROCAL` | `table`: the approximate `1 / sqrt(x)` and `1 / x` from the port's tables and not from the processor's instructions, the same on every PC ("Host differences") |
| `HALO2_PORT_SSE_FIXUP`, `HALO2_PORT_FAULT_STACK` | `0`: no mending of the game's misaligned moves ("Linking"); `0`: no stack of its own for a stack overflow's report (Linux) |
| `HALO2_PORT_WINDOWS_SECONDS` | Windows: the program ends itself after so long, with status 5 |
| `HALO2_PORT_WINDOWS_STACK_WORDS`, `HALO2_PORT_WINDOWS_PLACES_FILE`, `HALO2_PORT_WINDOWS_NEW_THREADS` | Windows, for finding faults: how much of each thread's stack a report shows; a file that, when it appears, has every thread's place written; `1`: a line for each thread as it starts and ends |
| `HALO2_PORT_START_AGAIN` | not to be set: the program's own note to itself when it starts again |
| **Which way it draws (`graphics/`)** | |
| `HALO2_PORT_GRAPHICS` | `vulkan`: the graphics card; unset: the processor |
| `HALO2_PORT_VULKAN_DEVICE` | the card, by a part of its name |
| `HALO2_PORT_RASTER_THREADS` | the processor's drawing threads, up to 32 (unset: by its number of processors; 1: none beside the game's) |
| `HALO2_PORT_RASTER_HALF` | where the processor draws, `1`: every second row of the scene is worked out and given to two (29% less work); `2`: every second column too (40% less). Menus, text and the display over the scene stay whole |
| `HALO2_PORT_SHAPES`, `HALO2_PORT_SHAPES_WAIT` | the file of what was drawn before, so that it is ready; `0`: none (unset: `shapes.bin` with the saves); `1`: the first draw waits for all of it |
| `HALO2_PORT_LEVEL_SHAPES`, `HALO2_PORT_LEVEL_SHAPES_MOST` | what a level draws is made ready behind its loading screen: the seconds that may take (unset 4; `0`: it is not done, and only the other two kinds are made ready); how many shapes at most |
| `HALO2_PORT_OWN_SHAPES` | the shapes of the game's own passes (the menus' pictures, the glow, the fog, the sun, the scopes), made ready at the start: `0` none, `1` the usual ones, `2` all (unset: `2` on a graphics card, else `1`) |
| `HALO2_PORT_VULKAN_WAIT` | the seconds a wait for the card may take before it counts as lost (unset 20, 120 where the processor draws; `0`: no limit) |
| `HALO2_PORT_VULKAN_AGAIN` | `0`: a card that was lost is not opened again; the processor draws from there on |
| `HALO2_PORT_VULKAN_OPEN_SHAPES` | `1`: one pipeline for each material; `0`: one for each state it is drawn in (unset: `1` where the processor draws) |
| `HALO2_PORT_VULKAN_PIPELINES` | how many pipelines are kept, and after a comma for how many seconds an unused one is (unset 1,024 and 20, fewer where the processor draws; `0`: all are) |
| `HALO2_PORT_VULKAN_TEXTURE_ROOM` | how many textures are kept on the card, 8 to 1,024, and after a comma how many megabytes of them (unset 1,024 and 768) |
| `HALO2_PORT_VULKAN_CARD_WRITES` | `0`: the triangles' corners stay in the PC's memory, also where the card has room the processor can write to |
| **Long runs and pictures (`graphics/`)** | |
| `HALO2_PORT_DRAW_FRAMES` | `N`: one frame in N is drawn; `10s`: one every ten seconds. The game itself runs on, so a run nobody watches gets further |
| `HALO2_PORT_VISIBILITY_WAIT` | whether a visibility test's answer is waited for: `0` never, `1` always; unset: only where every frame is drawn |
| `HALO2_PORT_FRAME_FILE`, `HALO2_PORT_FRAME_NUMBER`, `HALO2_PORT_FRAME_FILE_SECONDS` | a picture file of the frames, with notes beside it; that frame alone; the time between two (unset 1) |
| `HALO2_PORT_FRAME_NOTES`, `HALO2_PORT_FRAME_FILE_THREAD`, `HALO2_PORT_FRAME_FILE_QUEUE`, `HALO2_PORT_WINDOW_FRAME_FILE` | the notes alone; `0`: written while the frame waits; `0`: copied after a wait for the queued draws (`check`); the frame as the window got it |
| `HALO2_PORT_GRAPHICS_TIMES`, `HALO2_PORT_RASTER_CENSUS`, `HALO2_PORT_VISIBILITY_LOG`, `HALO2_PORT_PUSH_RECORD` | files of measurements: each frame's time by parts; the processor's draws by shape; the visibility tests; the words the game writes to the graphics unit itself |
| `HALO2_PORT_GRAPHICS_CHECK` | with Vulkan, `1`: both ways draw everything and each frame is compared |
| **Finding a fault: the vertices, both ways (`graphics/`). All on; none changes a pixel** | |
| `HALO2_PORT_VERTEX_PLAN`, `HALO2_PORT_VERTEX_CODE`, `HALO2_PORT_VERTEX_INDEXED` | a vertex program decoded once (`check`), run as machine code (`check`), its indexed constants in that code |
| `HALO2_PORT_VERTEX_FOUR`, `HALO2_PORT_VERTEX_WIDE`, `HALO2_PORT_VERTEX_ROWS`, `HALO2_PORT_VERTEX_BLOCK`, `HALO2_PORT_VERTEX_REUSE` | four vertices at once; their single steps too; blocks in rows; a block's size, a multiple of 4 up to 16; an index's vertex run once a draw |
| `HALO2_PORT_STREAM_PLAN`, `HALO2_PORT_STREAM_ROWS` | the vertex streams' layout worked out once a draw; read four vertices at a time (`check` for both) |
| `HALO2_PORT_OUTSIDE`, `HALO2_PORT_PLACES`, `HALO2_PORT_RESOURCE_WAITS`, `HALO2_PORT_SWIZZLED_QUEUE` | triangles outside the picture left out; uncut draws handed on as vertices and places (`check`); a lock waits only for the draws on its own memory (`check`); copies of swizzled targets queued (`check`; `open`: the copy back is not) |
| **Finding a fault: the processor's drawing (`graphics/`, `speed/`). All on; none changes a pixel** | |
| `HALO2_PORT_RASTER_QUEUE`, `HALO2_PORT_RASTER_PIPE`, `HALO2_PORT_RASTER_AHEAD`, `HALO2_PORT_RASTER_CLEAR` | draws queued behind the game (`notes`: with counts; `check`); drawn in bands, several at once (`check`); set up by any free thread; clears and copies queued too |
| `HALO2_PORT_RASTER_ROWS`, `HALO2_PORT_RASTER_TESTED`, `HALO2_PORT_RASTER_PASSES`, `HALO2_PORT_RASTER_VISIBILITY` | fewer waits between draws: on one memory in the same rows; on a depth buffer only tested; for a pass that reads the draw before it (`w` or a number above 16: more of them); for a visibility test (`check`) |
| `HALO2_PORT_RASTER_KEEP`, `HALO2_PORT_RASTER_STREAM`, `HALO2_PORT_RASTER_JOIN` | only the state a draw reads is copied (`check`); copies past the cache; like draws after one another joined |
| `HALO2_PORT_RASTER_CULL`, `HALO2_PORT_RASTER_LATE`, `HALO2_PORT_RASTER_SETUP`, `HALO2_PORT_RASTER_BAND` | triangles that face away left out early (`check`); a triangle set up only when a pixel of it is seen; the cheaper set-up (`check`); the cheaper walk through a band (`check`) |
| `HALO2_PORT_RASTER_COARSE` | hidden blocks of eight by eight pixels passed over: unset, where nobody reads the counts of hidden pixels; `1` always; `check` |
| `HALO2_PORT_RASTER_STILL` | a triangle of one colour worked out once |
| `HALO2_PORT_RASTER_COUNTS` | the counts of hidden triangles: unset, with a frame file; `1` always; `0` never |
| `HALO2_PORT_RASTER_FOLLOW`, `HALO2_PORT_RASTER_FLIGHT`, `HALO2_PORT_RASTER_SHARED`, `HALO2_PORT_RASTER_BANDS` | the number of threads follows how busy the PC is (`shake`: a test); draws under way at once, 8 to 128 (unset 64); the pixels from which a draw is shared (unset 16,384); its bands, up to 64 |
| `HALO2_PORT_RASTER_PIPE_TAKE`, `HALO2_PORT_RASTER_PIPE_SPIN`, `HALO2_PORT_RASTER_DELAY` | for measuring: the draws a thread takes from a band; how long it looks before it sleeps (unset 4,000 times); each band made late by so many microseconds |
| `HALO2_PORT_PIXEL_PLAN`, `HALO2_PORT_PIXEL_CODE`, `HALO2_PORT_PIXEL_SPAN`, `HALO2_PORT_PIXEL_WIDE` | a pixel program compiled once (`check`); its combiners as machine code (`check`); four pixels at once; eight at once where the processor can (`4`: four; `check`, `check4`; not together with `HALO2_PORT_RASTER_BAND=check`) |
| `HALO2_PORT_PIXEL_SPREAD` | a texture seen at a slant read several times along the slant; `0`: once (this one changes the picture) |
| `HALO2_PORT_PIXEL_SPAN_LODS`, `HALO2_PORT_PIXEL_LEVELS`, `HALO2_PORT_PIXEL_LEVEL_SLOTS`, `HALO2_PORT_PIXEL_KEPT` | levels of detail four pixels at once; a texture's levels worked out once (`check`); two levels' blocks kept apart; levels kept unpacked, up to 128 MB (`check`) |
| `HALO2_PORT_PIXEL_FLAT`, `HALO2_PORT_PIXEL_WRAP`, `HALO2_PORT_PIXEL_EVEN`, `HALO2_PORT_PIXEL_ALIKE`, `HALO2_PORT_PIXEL_BYTES`, `HALO2_PORT_PIXEL_DECODE` | shorter ways for flat textures, wrapped ones, passes that step a texel a pixel, textures of one colour, 32-bit texels, compressed blocks |
| **Finding a fault: the Vulkan drawing (`graphics/`). On unless said; none changes a pixel** | |
| `HALO2_PORT_VULKAN_TEXTURE_COMPARE`, `HALO2_PORT_VULKAN_TEXTURE_EPOCH`, `HALO2_PORT_VULKAN_TEXTURE_HINT`, `HALO2_PORT_VULKAN_BUSY_OWN`, `HALO2_PORT_VULKAN_PRESENT_EPOCH` | how a changed texture is found: by a kept copy; only after a wait that may have changed it (`check`); by its place first (`check`); a busy test marks its own memory alone (`2`: a first page too); `1`: also after each present (off) |
| `HALO2_PORT_VULKAN_TEXTURE_FOURS`, `HALO2_PORT_VULKAN_FIXED_STATE`, `HALO2_PORT_VULKAN_TEXTURE_BYTES` | a texel kept with its three neighbours; a draw's texture states written into its shader; `1`: textures kept as bytes (off) |
| `HALO2_PORT_VULKAN_MERGE`, `HALO2_PORT_VULKAN_SETS_KEPT`, `HALO2_PORT_VULKAN_STATE_KEPT`, `HALO2_PORT_VULKAN_RECORD_PLANES`, `HALO2_PORT_VULKAN_RECORD_WIDE` | like draws made one; descriptor sets and states kept from draw to draw; a triangle's record in fewer steps (`check` for the last two) |
| `HALO2_PORT_VULKAN_WHOLE_BITS`, `HALO2_PORT_VULKAN_FLAT_LODS`, `HALO2_PORT_VULKAN_FIRST_LANE`, `HALO2_PORT_VULKAN_WIDE_INTEGERS` | the shaders' steps: whole numbers from a float's bits; `1`: levels only where they are needed (off; `check`); a triangle's numbers read once for a group of pixels; 64-bit integers |
| `HALO2_PORT_VULKAN_DEPTH_COLOUR`, `HALO2_PORT_VULKAN_DEPTH_CARRY`, `HALO2_PORT_VULKAN_DEPTH_READ`, `HALO2_PORT_VULKAN_SHADOW_RAW`, `HALO2_PORT_VULKAN_CLEAR_SOME` | work done on the card and not through the memory: a depth buffer read as colour, or carried under another target; the early depth test; a shadow map's depths; a clear of some channels |
| `HALO2_PORT_VULKAN_HOST_BLEND`, `HALO2_PORT_VULKAN_HOST_WEIGHING` | set to anything: the card blends, or weighs colours and coordinates, by its own rules (the picture may differ) |
| `HALO2_PORT_VULKAN_IMAGE_COPIES`, `HALO2_PORT_VULKAN_PRESENT_WAIT`, `HALO2_PORT_VULKAN_RING_PARTS`, `HALO2_PORT_VULKAN_RING_ROOM` | the tests' own: plainer copies and presents; the parts and the size of the rings |
| **The sound (`sound/`)** | |
| `HALO2_PORT_SOUND_OUTPUT` | `auto`, `pulse` or `alsa` (Linux), `windows`; unset: silent |
| `HALO2_PORT_SOUND_CHANNELS` | `6`: six speakers; `2`: two; unset: as many as the PC says it has when the game starts. A change while it plays counts from the next start on |
| `HALO2_PORT_SOUND_QUEUE_MS` | how much sound waits ahead, in milliseconds; more keeps it whole on a busy PC, and later |
| `HALO2_PORT_SOUND_ALSA_DEVICE` | the device for `alsa` |
| `HALO2_PORT_SOUND_WAV` | a wave file that gets the sound, in the speakers' place |
| `HALO2_PORT_SOUND_TICK_MS`, `HALO2_PORT_SOUND_FOLLOW` | how often the sound is worked out, 1 to 1,000 ms (unset 10; `0`: only as the game asks); `0`: the PC's sound clock is not followed |
| `HALO2_PORT_SOUND_MUSIC_LIBRARY`, `HALO2_PORT_SOUND_PULSE_LIBRARY`, `HALO2_PORT_SOUND_ALSA_LIBRARY`, `HALO2_PORT_SOUND_WINDOWS_LIBRARY`, `HALO2_PORT_SOUND_WINDOWS_SPEAKERS_LIBRARY` | another file for the music's decoder, or for the system's sound library |
| **The network, in a build with `--online-native` (`online/`)** | |
| `PORT_ONLINE_ADDRESS` | which of the PC's addresses is used; `off`: none; unset: the first network that is up |
| `PORT_ONLINE_PORT_BASE`, `PORT_ONLINE_LINK_BASES`, `PORT_ONLINE_BROADCAST` | added to the game's ports (unset 30000; two copies on one PC need two); the other copies' bases; where a search goes |
| `PORT_ONLINE_HEADSET`, `PORT_ONLINE_HEADSET_MICROPHONE`, `PORT_ONLINE_HEADSET_EARPIECE` | the gamepads that have a headset, `0` to `3`; its two ends, `host` for the PC's own sound, or a file |
| `PORT_ONLINE_HEADSET_LIBRARY`, `PORT_ONLINE_HEADSET_TALK`, `PORT_ONLINE_ACCOUNTS`, `PORT_ONLINE_LAG`, `PORT_ONLINE_TRACE`, `PORT_ONLINE_TRACE_PACKETS`, `PORT_ONLINE_MENU_PAD` | for tests |
| **Building and checking the port** | |
| `HALO2_PORT_TYPE_CHECKS` | for `probe.py` and `link.py`: `1`, or a list of `bool`, `call`, `float`, `stack` ("The type checks") |
| `HALO2_PORT_ASSUME_STOP` | `1`: the game stops at the first place its source says is never reached ("`__assume(0)`") |
| `HALO2_PORT_WINPLAY_PREFIX` | for `winplay/`: the folder of its own Wine prefix |
| `PORT_PC_CHECK_GRAPHICS`, `PORT_PC_CHECK_NETWORK`, `PORT_PC_CHECK_SECONDS`, `PORT_PC_CHECK_REGISTRY`, `PORT_PC_CHECK_PC`, `PORT_PC_CHECK_CARD`, `PORT_PC_CHECK_MARK`, `PORT_PC_CHECK_SITS`, `PORT_PC_CHECK_ROOT` | for the tests of the two PC checks: stand-ins for parts of the PC. The text such a check leaves says so |

Names that begin with `HALO2_PORT_TEST_` or `PORT_TEST_` belong to single test
programs and are explained there.

## First steps for work

With the tools of "Getting it and starting it", from the checkout's root. Only the
last line needs a copy of the game. The times are a PC's with 32 threads that had
other work too:

    python3 port/probe.py --compiler clang --target msvc-elf --files src/FILE.cpp   # does the port read this file: 4 s
    python3 port/link.py --compiler clang --tag work --game-opt 2 --port-opt 3 --reuse  # the whole program: 2 min, then 45 s
    python3 port/library/test.py                      # the tests of the folder you changed ("The tests"): 20 s to 5 min
    python3 port/window/demo.py --data /path/to/your/copy --sound                   # build what changed, and play

`--reuse` keeps every object whose source and headers did not change. `link.py`
writes what it finds into `build/port/work/`: `summary.txt` first. The program
is `image-run.elf` there. Each folder's README, below, begins with what the
folder does and how it is tested; the rules that hold everywhere are at
[the end](#rules).

## The folders

Everything the port adds is in `port/`. `src/` and `include/` hold the game and
are read, never changed.

| Folder | What it is | Its README |
| --- | --- | --- |
| `compat/` | the compiler layer: Microsoft's keywords, vector types and C library names for another compiler. Its files say what each is for; "The compiler" and "The C library" below say why | this one |
| `platform/` | the headers in the place of the console's libraries: each name the game calls, declared as the game uses it | the head of each header |
| `runtime/` | files, threads, clock, memory, saves, gamepads, the log, the start on both systems, `play.sh` and both PC checks | [runtime/README.md](runtime/README.md) |
| `graphics/` | the graphics device: on the graphics card by Vulkan, or on the processor | [graphics/README.md](graphics/README.md) |
| `sound/` | the sound device, its mixer, the music, the PC's sound outputs | [sound/README.md](sound/README.md) |
| `window/` | the window, the keyboard and mouse, and `demo.py`, the one command that builds and plays | [window/README.md](window/README.md) |
| `online/` | the network, the headset, and the answers the online service gives when it is not there | [online/README.md](online/README.md) |
| `library/` | the other library calls: films, packed blocks, the network's memory, the physics' start-up values | [library/README.md](library/README.md) |
| `link.py`, `link/` | builds the game and the port into one program for Linux or Windows, runs it, and lists what it lacks | [link/README.md](link/README.md) |
| `probe.py` | compiles each game file with each compiler and groups what fails | "Running the probe", below |
| `play/`, `winplay/` | programs that play the campaign by themselves, on Linux and under Wine | [play/README.md](play/README.md), [winplay/README.md](winplay/README.md) |
| `menus/` | a program that goes every way through the menus | [menus/README.md](menus/README.md) |
| `speed/` | where the time of a frame goes | [speed/README.md](speed/README.md) |
| `longrun/` | what wears out in days of play | [longrun/README.md](longrun/README.md) |
| `checks/` | the game built and played under the compiler's address checker and its undefined-behaviour checker, and two builds of it compared tick by tick | [checks/README.md](checks/README.md) |

`link.py` takes every C and C++ file that lies directly in one of these folders
into the program, but for the tests (`*_test.*` and their helpers). What must
stay out lies one folder further down.

## The compiler

The port is built by **clang with Microsoft's object layout**:
`i686-pc-windows-msvc` for Windows, `i686-pc-windows-msvc-elf` (the same layout
in ELF objects) for Linux. `probe.py` holds the command, and `link.py` takes it
from there.

| Flag | Why |
| --- | --- |
| the target, `-fms-compatibility-version=13.10` | a pointer to a member function takes 4 bytes, and every class has the size the game's own checks ask for |
| `-fms-extensions -fms-compatibility -fasm-blocks` | Microsoft's keywords, its looser rules and its `__asm` blocks, read as they are |
| `-Xclang -fno-wchar` | `wchar_t` is `unsigned short`, 16 bits; `compat/msvc.h` names it |
| `-Xclang -fdefault-calling-conv=fastcall`, `-msse2` | the console build compiles each file with fastcall as the default (`/Gr`). Some functions name the convention in one file and not in another, so the port has to have the same default. clang has it only with SSE2 on |
| `-std=gnu++11` | clang reads a `__stdcall` destructor defined outside its class (`saved_game_progress.cpp`) from C++11 on |
| `-fno-exceptions -fno-rtti` | the game uses neither |
| `-fcheck-new` | a new object is made only if there was memory for it, as in the console's code |
| `-fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -fno-strict-return -fno-finite-loops` | things clang takes for impossible and the game does: a value read as another type, a sum that wraps, a test of `this` for null, a function that ends with no value |
| `-fmax-type-align=4` | a vector read through a pointer may lie anywhere. The game builds some in stack buffers that only the console's frames happened to align |
| `-fno-builtin-exp2` | clang writes `pow(2.0, x)` as a call of `exp2` where it takes the target's C library to have one: for the Linux objects it does, for the Windows objects it does not. With the flag both programs call `pow`, and nothing else in an object changes |
| `-Wno-error=address-of-temporary`, `-Wno-c++11-narrowing` | two forms Microsoft's compiler takes |
| `-no-pie` at the link | code for Microsoft's targets has fixed addresses |
| `-DGAME_BUILD=1` | the whole game, as `tools/game_build.py` builds it, and not the checker's single functions |

The port's own C files are code of the host, built for `i686-linux-gnu` or
`i686-pc-windows-msvc` with `-msse2 -mfpmath=sse`. On Linux they also need
`-mstackrealign`: the game keeps its stack aligned to 4 bytes, the host's code
expects 16.

**GCC cannot be the port's compiler.** It does not read `__asm` blocks (about 150
source files and 10 headers have them), has no fastcall default, and takes 8
bytes for a pointer to a member function. It is kept as a second reader: what it
and clang both take is plain C++.

## The C library

The game calls some 70 functions of the C library. `compat/` has its own small
headers for them, each with only the names the game uses and every function
`__cdecl`: with the fastcall default, the host's headers would have the game pass
its arguments in the wrong places. The functions themselves are the host's, but
for those in `compat/msvc_runtime.c`:

- **Microsoft's names**: the prints with a limit, the compares that ignore case,
  the control word of the floating-point unit. `%e`, `%f` and `%g` print as the
  console's library did: 17 digits first, then rounded half up, `1.#INF` for
  infinity, three digits in the exponent.
- **16-bit text.** A Linux C library's wide text has 32 bits a letter, so the
  wide calls go to the port's own there, under `port_` names.
- **`new` and `delete`.** `new` gives null when there is no memory. `delete`
  refuses an address that `new` did not give and stops the program with a line
  that names it: such an object lives in one of the game's own pools and would
  damage the heap.
- **What clang calls by itself**, next.

### The 64-bit helpers

clang divides a 64-bit number on a 32-bit processor by a call to Microsoft's
helper: `_alldiv`, `_aulldiv`, `_allrem`, `_aullrem`. The runtime has all four on
Linux; Windows brings its own. Each reads its arguments one at a time, as the
game's stack may leave them off a 16-byte boundary, where one read of both would
fault. No other helper of Microsoft's is ever called.

### The host's C library

Four calls do something else on the host than the game relies on. The game gets
the port's own for them, by a name given in the header; the port's own code keeps
the host's.

| Call | What the game relies on | The host |
| --- | --- | --- |
| `rand` | 0 to 32767, by the generator Microsoft publishes | Linux: another one, up to 2,147,483,647 |
| `memcpy` | a copy of a fixed size goes forward, so a cleared first entry can be spread over a table; any other may overlap | Linux: neither is promised |
| `fopen` | the console's paths, `d:\...` | cannot open them, on either system |
| `qsort` | nothing it may rely on, but a player sees the order of equal entries | each library has its own |

The other calls were each held against what Microsoft publishes, for the uses the
game makes of them, and are the same.

### The sort

The game sorts in 11 files, and some of the lists have equal entries: the players
of one team in the lobby, messages of one rank. C leaves their order to the
library, so a Linux and a Windows build would show a team in two orders. The port
has one sort for both (`port_qsort`), a stable one: equal entries stay as they
were. It is safe with the game's compare functions that contradict themselves.
**The console's own order for equal entries is not known**, and may be another.

### Host differences

Three differences are left; `probe.py --host-differences` measures the first two. A
fourth is larger and is answered place by place: what the console keeps on its
float unit.

- **The last bits of the mathematical functions.** For some arguments a library's
  `sin`, `exp` or `pow` gives the neighbouring double. Rounded to the floats the
  game keeps, none of 2,400,000 results differed. The float forms the game calls
  (`sinf`, `powf` and others) are made of the double ones in `compat/math.h`, so
  that Linux and Windows agree. The two programs also ask the same function for a
  source line: the one place found where clang chose another on Linux, a power of
  two, is closed by a flag ("The compiler").
- **The precision of the floating-point unit.** The game sets it to 53 bits, and
  Linux's `exp` and `pow` then lose some bits of a double, again none of a float.
- **The processor's approximate reciprocals.** The game takes `1 / sqrt(x)` and
  `1 / x` from two instructions that give 12 bits, and not the same 12 on every
  maker's processor. With `HALO2_PORT_RECIPROCAL=table` they come from tables
  instead (`compat/reciprocal.h`): one Intel processor's results, equal to that
  processor's for each of the 2^32 arguments. The setting reaches the 25 lines that
  use the intrinsic, and the instruction where the game wrote it in an assembly
  block. There the game source, under `GAME_BUILD`, calls a routine of
  `compat/msvc_runtime.c` in the instruction's place (11 places in the source, 65
  functions): it runs the instruction, or with the setting gives the table's word,
  and leaves every other register and flag as the instruction would. One block
  still asks the processor (`src/view_projection_and_weather.cpp`), and what a console gives is
  not known.

They could matter in a network game between two PCs: the first two between a Linux
and a Windows PC, the third between processors of two makers. Games between a Linux
and a Windows copy on one PC, the second under Wine, showed no sign of the first two;
one PC cannot show the third.

**What the console keeps on its float unit.** The console's compiler does plain float
arithmetic with SSE, one rounding a step, as the port's does. Around a root, a sine or a
cosine it uses the x87 unit instead, which rounds a value only when it is stored: in
`(float)(cos(yaw) * cos(pitch))` only the product is rounded, where a float form that
returns a float rounds three times. The last bit of a result can then differ, and such a
difference grows where the result feeds the next tick's or is compared with a limit.
`compat/math.h` therefore returns doubles from the float forms, and with clang its `sqrt`
takes its argument in double, the sums of `length_sq3f` and `dot3f` inside it too.

A header cannot reach six cases. The game source answers them under `GAME_BUILD` where
they were found:

- a result kept in a named `real` that the console never stores;
- a product or a sum the console computes on the x87 unit with no math function near it;
- the result of a function that returns a `real`, which comes back unrounded there;
- a sum of three products that the console adds in another order than the source line;
- two divisions by one number, which the console does as one division and two products;
- a root held against a limit, which the console compares before it rounds the root.

One case is of another kind: the word a script function's result is stored in. A
function whose result has one byte or two sets only those, and the console leaves the
rest of the word as its stack had it. The game build stores the word by its type's size,
in the one place that stores every function's result (`src/hs_evaluation.cpp`), so that
two builds of the port give one word.

## Linking

`link.py` puts the game's objects first, then the port's, and the libraries last.
The order matters. A Linux linker takes a library's member only for a name still
missing, and never for a weak one. On Windows the C library has names the port
defines too (the prints, `new`), and a linker that has met the port's first keeps
those. So the port's code goes in as objects, never as a library.

Some names have a body on both sides. The game's is kept, except where it would come
to a function nobody has written: so it is with the writer of a packed block, whose
body in the game's source calls two functions of the console's compression library
([link/README.md](link/README.md), "A name the port and the game both have").
`compat/msvc.h` declares that one weak besides, for a link by other means.

Three things are arranged at run time:

- **The end.** The console never ran the destructors of the game's globals: it
  restarted. Run at a program's end some of them fault. So the port ends the
  process itself, after its own functions for the end have run and before the
  game's would.
- **Misaligned moves.** The game reads some vectors with an instruction that
  needs a 16-byte boundary, in buffers the port's compiler places elsewhere. The
  runtime catches the fault, makes the move and goes on, with one line in the log
  for each place (`runtime/README.md`, "Aligned SSE moves at addresses that are not
  aligned").
- **Memory with a new user.** When the game lends memory from one part to
  another it tells the console; the runtime passes that on, so that the graphics
  card's copies of the old contents are dropped.

What `link.py` ends with; where two of these meet, the first in the order 130, 3,
4, 6 counts:

| Status | Meaning | What lets it go on |
| --- | --- | --- |
| 0 | every step asked for was made; how a run went is in `run.txt` | |
| 1, 2 | a tool is missing or the options do not go together; nothing was built | |
| 130 | Ctrl+C | |
| 3 | a file of the port does not compile | `--allow-left-out` |
| 4 | the program lacks a function or variable the game can come to, or one of the port's files uses | `--allow-missing` |
| 6 | a name that lies inside another file's record cannot be placed there | `--allow-apart` |

### What a Windows build of the port needs

It is made on Linux with LLVM's tools; `link.py --windows` does all of it.

- The game's files compiled for `i686-pc-windows-msvc`, with `link.py`'s own units
  for the inline functions other files call.
- The port's C files with `-Iport/runtime/windows` first: small headers there
  stand for the C and POSIX ones and lead to `runtime/host_windows.c`, so the
  sound, graphics and library files compile unchanged.
- The program's start, `runtime/windows/start.c`, with `start_msvcrt.c` or
  `start_ucrtbase.c` for one of Windows's two C libraries. It stands for the
  static part of Microsoft's library: the arguments, the constructors, Ctrl+C,
  thread-local variables, the report of a crash.
- Import libraries made from the lists of names in 32-bit Windows libraries: Wine's
  or a PC's own. Only those lists are read. Each system call is named with the size
  of its arguments.
- `lld-link` with `probe.py`'s `WINDOWS_LINK_FLAGS`, the port's objects first. One
  method table is defined twice, by the library folder and by the game, and the
  first is kept.

The program needs only what every Windows has: one C library, `kernel32`, `ntdll`
and `winmm`. The graphics driver, the sockets, the sound and the gamepads are
looked for as it runs.

## Running the probe

    python3 port/probe.py                                   # GCC
    python3 port/probe.py --strip-asm                       # GCC, the __asm blocks taken out first
    python3 port/probe.py --compiler clang                  # the port's compiler, for Windows
    python3 port/probe.py --compiler clang --target msvc-elf    # the same, for Linux
    python3 port/probe.py --compiler clang --target linux   # the host's own layout
    python3 port/probe.py --compiler clang --target msvc-elf --objects

It needs GCC and clang and nothing else, builds no program and takes under a
minute on a free PC. For each file there is a log in `build/port/TAG/`, with
`summary.txt` and `results.json`. It prints how many files compile, and the others
by the kind of their first error: the platform layer, the C library, vectors,
keywords, inline assembly, a jump past an initialisation, a rule of Microsoft's,
the layout, other.

| Option | What it does |
| --- | --- |
| `--tag TAG`, `--jobs N`, `--files FILE ...` | the log folder, files at once (8), only these files |
| `--compare TAG` | which files pass or fail otherwise than in that earlier run |
| `--list` | every failing file with its first error |
| `--objects`, `--opt 0\|1\|2` | makes objects, and lists each outside name they need, by who has it; and names a function that only a stub in `src/stubs/` has, where the program would stop |
| `--compat DIR`, `--platform DIR`, `--platform-from REF ...` | another compiler layer; another platform layer, or as other branches have it |
| `--runtime`, `--wine` | builds and runs the compiler layer's own test, with 40,000 random prints; as a Windows program under Wine |
| `--host-differences` | measures what "Host differences" tells |
| `--windows-link`, `--windows-run SECONDS` | the whole game as a Windows program; and runs it under Wine. (`link.py --windows` makes the one to play) |
| `--waits`, `--narrow-params`, `--call-types LOG --image PROGRAM` | the searches described below |

`--help` has the rest. The command for one file with GCC is:

    g++ -m32 -msse -msse2 -std=gnu++98 -fsyntax-only -fms-extensions -fshort-wchar \
        -malign-double -fpermissive -w -fmax-errors=50 -include port/compat/msvc.h \
        -Iport/compat -Iport/platform -Iinclude -Ibuild/port/shim FILE

### Current numbers

Of 1,833 game files (2026-12-24):

| Compiler | Files that compile | What stops the others |
| --- | --- | --- |
| clang 18, Microsoft's layout, for Windows and for Linux | 1,833, all to objects | |
| clang 18, the host's layout | 1,829 | four size checks: a pointer to a member function takes 8 bytes |
| GCC 13, `__asm` blocks taken out | 1,824 | the same four; three explicit constructor calls; one declaration with `wchar_t`; one `ui64` number |
| GCC 13 | 337 | `__asm` blocks |

## What each compiler does with Microsoft's rules

The game's source relies on these. clang with Microsoft's layout and the flags
above has them all.

| Rule | GCC 13 | clang 18, the host's layout |
| --- | --- | --- |
| `__asm { }` | cannot read it | reads it |
| fastcall as the default | has no option | has it |
| `goto` past a variable with a first value (about 20 files) | an error no option turns off. `compat/msvc.h` writes each `goto label;` as `goto *&&label;`, which is not checked and compiles to the same jump | taken |
| a pointer to a member function in 4 bytes (five classes hold one; every screen has the first) | 8 bytes, so those classes grow and four files' size checks fail | the same |
| a byte after `dword` bit fields starts a new `dword` (6 structures) | it shares theirs, and no size check sees it; `-mms-bitfields` gives Microsoft's rule | the same |
| the padding at a base class's end stays empty (the session states) | the next class's first field goes there; no option changes it | the same |
| `wchar_t` is `unsigned short` | a type of its own; one file fails | `-fno-wchar` |
| a parameter that carries more than its type | see below | see below; clang with Microsoft's layout has this one too |
| `p->T::T()`; the `ui64` ending; `new (place) T[n]` | an error; an error before C++11; `compat/new` gives it | taken |

A build on the host's layout would need changes in the game's source for the
member pointers and the session states. The port does not make them.

## `__assume(0)`: places the game says it never reaches

The source has `__assume(0)` in about a hundred files, mostly as a switch's
`default`. It tells Microsoft's compiler that no value gets there, and on the
console such a value runs one of the cases. The game does reach some of these
places. `compat/msvc.h` therefore gives `__assume(0)` one meaning in the port: the
runtime reports the place once, with its file and line, and the program goes on
with the next statement. `HALO2_PORT_ASSUME_STOP=1` stops it there instead.

Which case the console runs is a question for the game's source, answered from
retail's code. Where runs reach such a place the source answers it under
`GAME_BUILD`: a light's kind, which is 0 as a level gives way to the next
(`src/contrail_rendering.cpp`, `src/light_shadow_constants.cpp`), and where every kind but the
first runs the second's case. In about 70 of the 176 places the port would go on
with a number nobody set, so a new line of this kind in a log is worth a look.

## Parameters that carry more than their type

On the console a parameter has 4 bytes on the stack whatever its type, and the
game uses that: some functions take a `bool` and read a pointer through its
address. The port's compiler keeps a copy of the one byte, so a write through that
pointer goes astray. No option changes it. The answer is a 4-byte type in the game
build, which the source has for the actors' slot handlers and the command script's
call (`src/actor_behavior_x87.cpp`).

`probe.py --narrow-params` lists the places in the text that read more or less
than a parameter's type, and, with clang, the casts between function types that
differ in a width. The type checks, next, find the rest in a running game.

## The type checks

`HALO2_PORT_TYPE_CHECKS=1 python3 port/link.py --compiler clang ...` builds a game
that reports, once for each place, what the two compilers do differently:

| Check | What it reports |
| --- | --- |
| `bool` (in `1`) | a bool that holds neither 0 nor 1. The console tests the whole byte, clang the lowest bit |
| `call` (in `1`) | a function called through a pointer of another type. Most are harmless; `probe.py --call-types LOG --image PROGRAM` keeps those that hand over another width |
| `float` | a float too large for a whole number, where the two turn it into different ones |
| `stack` | a write past a function's variables. What was overwritten is not known, so the program stops |

With the checks on, the optimised game (`--game-opt 2`) went through every level of
the campaign, each ended after a minute or two, and every multiplayer map, with no
stop. A byte that holds a number and is called a bool in the console's build is a
byte in the game build: the kind of a damage (`src/damage.cpp`) and of a melee hit
(`include/unit_hit.h`), a unit's aiming mode (`src/bipeds.cpp`), a sound's count of
pitch ranges (`src/sound_playback.cpp`).

## Waits on plain memory

A loop that waits for another thread by reading a variable that is not `volatile`
hangs once the compiler reads it only once. The game has one,
`cache_copy_buffer_reclaim`; `compat/msvc.h` keeps clang from optimising that
function. `probe.py --waits` looks for more in the source and fails for one that
`msvc.h` does not list. `link.py --loops` looks for the same in what a compiler
made of it.

## The tests

Each folder has its own. None opens a window on the display, and none needs the
game's files. They can run side by side, but for the window's with `--wine` and
the PC check's, which want no other Wine program beside them.

| Command, from the checkout's root | What it tests |
| --- | --- |
| `python3 port/probe.py` | which game files each compiler reads |
| `python3 port/runtime/settings_test.py` | that each setting the code reads is in a README, and each one in "Settings" is read |
| `python3 port/runtime/test.py` | the runtime on Linux, and the settings; with `--windows --wine` as Windows programs, and `--windows-library ucrtbase` with Windows's other C library |
| `python3 port/runtime/linux/test.py` | `check-pc.sh` and `play.sh` on made-up PCs |
| `python3 port/runtime/pc_check.py --test` | `check-pc.exe`, under Wine, with faults put in |
| `python3 port/compat/console_results_test.py` | 34 places in the source that could give another result here than on the console; part numbers after it run those alone |
| `python3 port/compat/game_build_blocks_test.py` | eleven places where the game's source has a part of its own for the port, against what the console's code does |
| `python3 port/compat/reciprocal_test.py`, `port/compat/replaced_names_test.py` | the tables of approximate reciprocals, against the processor's own, and the routines the game's assembly blocks call; that the port's function is kept where the game has a body of the same name. `reciprocal_test.py --windows` runs the routines as Windows programs under Wine |
| `python3 port/platform/test.py` | the sizes of the platform layer's records |
| `python3 port/graphics/test.py` | the graphics device, both ways |
| `python3 port/sound/test.py` | the sound device and the outputs |
| `python3 port/library/test.py`, `port/link/library_windows_test.py` | the other library calls, on Linux and as Windows programs |
| `python3 port/online/build_test.py` | the network and the headset; `--native`, `--windows --wine` |
| `python3 port/window/test.py` | the window; with `--wine` Windows's too |
| `python3 port/link/link_test.py` | the link |
| `python3 port/link/two_programs_test.py` | that the Linux and the Windows program ask the same functions for each source line, after a link of both |
| `port/play/test.py`, `port/winplay/test.py`, `port/menus/test.py`, `port/speed/test.py` | the programs that play |
| `port/longrun/test.py`, `port/longrun/evening_test.py` | counters that come round; the program that plays an evening |
| `python3 port/checks/test.py` | the checkers' marks on the game's pools, page caches, heaps and level data, their reports, the table of values at odd addresses and the list of known places, the comparison of two builds, and each fault mended |

`port/menus/run.py` is no test of this kind: it plays the menus on your own copy of
the game. Its status 1 means that a way did not go as its script is written.

Tests that need Wine use only a Wine folder that is there and up to date, and stop
no Wine process.

## What only a Windows PC can show

The Windows program has run only under Wine. Part of what a real PC could do
differently a program can look at; the rest is a list for a person.

    python3 port/runtime/pc_check.py FOLDER

puts both into a folder; `player_folder.py --windows` does it by itself:
`check-pc.exe`, and the list as `by-hand.txt`. The check leaves `pc-check.txt`,
the one file to send. It holds no name, no address, no folder and nothing out of
the game's files. Started again after a game, it also says how that game went.

### What the check looks at by itself

| Item | What it looks at |
| --- | --- |
| 1. The game's fixed memory, and its start | whether Windows has 64 bits; ten starts in which the game's fixed places are asked for, and what sits there; whether the PC lets the game's program start, and whether it is whole |
| The last game | by its log: a fault, a full disk, no window, no sound device, what drew it |
| 2. A folder with other letters | a folder named in three languages, made and read |
| 3. A protected folder | whether the folder for the saves can be written to, and what stands in the way |
| 4. A memory stick | the file system, the room left, a file replaced while it is open, files left half written |
| 5. Virus scanners | 200 small files made, renamed and deleted; whether the check runs from inside a ZIP file |
| 6. Keeping time | 200 waits of a millisecond, also behind a hidden window; the battery and its saver |
| 8. Ctrl+C | whether it ends a program that puts its things away first |
| 9. A gamepad | how many there are, whether each takes a request to its motors, a low battery; one that Windows has and its gamepad library does not know |
| 10. A synced folder | your copy of the game's files: whether each is there and opens, or is still on the net; the `maps` folder in its place; `default.xbe` beside it |
| 11, 12. The sound device | whether one opens and plays silence at the right pace |
| 13. The microphone | whether Windows lets programs use one. It is not opened |
| 14, 15. The network inside the PC | a packet to nobody, a port asked for twice, the game's seven ports, the firewall's rule for the game |
| 16. A virtual machine or a tunnel | which kind of network the game would use |
| 17, 21, 22. Displays, a remote desktop, other keyboards | how many, how large, and whether the items below apply |
| 23. Two copies on one folder | whether the second is kept out |
| The graphics card | whether a 32-bit program gets one to draw with |

### What a person looks at

The numbers are the same. Each line says what to do, then what should happen. The
last line of `pc-check.txt` names the items that have nothing to show on that PC.

- **1. The game itself.** Start the game twice with play.cmd. Its window opens with a picture each time.
- **2. A folder with other letters.** Put the game's folder under one with a space and letters outside English in its name, play, save and start again. The profile and the save are there.
- **4. A memory stick.** Play from a stick (FAT32 or exFAT) and start a second time. The second start is quicker than the first. Then run check-pc.exe from the stick: it finds no half-written file.
- **5. The download check.** Start play.cmd after bringing the folder to the PC by a download. If Windows asks, "More info" and "Run anyway" start the game, and nothing asks at the next start.
- **6. The window covered.** Cover the game's window with another one for a minute while it plays (Windows 11 above all). The sound goes on evenly, and the game has not slowed down.
- **7. A click in the text window.** Click into the text window behind the game, so that words there are selected. The game goes on, and what it says there comes once a key is pressed in that window.
- **9. A real gamepad.** Play with it, let it rumble, and end the game while it does, once by closing the window and once with Ctrl+C; also pull it out and put it back. Every button does what it should, the motors stop each time, and the pad works again.
- **10. A synced folder.** Give the game its files from a synced folder. It plays, with waits the first time a file is needed and none the second time.
- **11. The headset pulled out.** While the game plays, pull the headset out and put it back, switch a wireless one off and on, change the default device in Windows's sound settings, and once start the game with no device at all. The sound comes back within about two seconds on the new device, without a restart. The music plays from the title screen on, and after the PC slept in the middle of a spoken line the line goes on where it was.
- **12. A device another program has.** Play music with a program that takes the sound device for itself, then start the game and end the music. The game is silent at first and then sounds.
- **13. The microphone switched off.** Switch the microphone off for programs in Windows's privacy settings during a network game, then on again. The game goes on, and the others hear you again.
- **14. The firewall and a copy that goes.** At the first system link game allow it on private networks; then end one of three copies in the middle of a game, once by its window and once by its network cable. The others see each other's games, their game goes on, and they can join a new one without a restart.
- **16. A virtual machine or a tunnel.** If the check says that the PC is on more than one network, start a system link game. A console or a PC on your own network finds it.
- **17. Two displays.** With two, drag the window from one to the other, then unplug the second while the game is in full screen there, and leave full screen. The window keeps its size to the eye and stays sharp, and it is on the display that is left.
- **18. The title bar held.** Hold the title bar with the mouse, drag a border, and leave the window's menu open, half a minute each, in a level, while one loads and in a system link game. The picture, the sound and the other players go on, and no key or button stays held. (If not, HALO2_PORT_WINDOW_THREAD=0 brings back the old way, in which the game stops until the button is up.)
- **19. The screen locked, the PC asleep.** Lock and unlock the screen, then put the PC to sleep and wake it. The picture and the sound go on, the pointer is the window's again, and no key or button stays held.
- **20. The PC shut down.** Shut the PC down while the game runs, once right after a save. Windows does not ask about a program that does not answer, and the last save is whole.
- **21. A remote desktop.** If you play through one, or in a virtual machine that shares the mouse: the mouse turns the view, as far as the pointer can go in the window.
- **22. Other keyboards.** If the check names this item, press the right alt key of the German or French layout, or type with the Japanese, Chinese or Korean one. The left stick is not pressed, and no window for entering text opens over the game.
- **23. Two copies on one folder.** While the game runs, start play.cmd of the same folder once more. The second one says that the game runs already and does not start, and the first goes on.
- **24. A maximised window.** Maximise the game's window, press F11 for full screen and F11 again, then click the button that makes the window smaller. It comes back from full screen maximised, the smaller window has the size and place it had before, and the mouse still turns the view.
- **25. The way to the first menu.** Give the ZIP file to someone who has not seen the game's port, with nothing else said, and watch: unpacking, check-pc.exe, play.cmd, the title (Escape), a new profile and its name, the main menu. They get there with the folder's own words alone. Write down each place where they stopped or asked.
- **26. The disk pulled out.** Put your copy of the game on a USB stick, start the game with it, pull the stick out at the main menu, then start a new campaign. The game says that it has problems reading the disc and goes back to its menu, and the text window behind it says the true reason: the folder is no longer there. Put the stick back and start the game again: the campaign starts.
- **27. A program that draws over games.** If you use one (an overlay with the frame rate, a chat window over the game, a screen recorder), start the game five times with it running. The window opens each time. If it does not, the text window names what sits in the game's memory: write that name down.
- **28. The end in the middle of a save.** Let the game save, and close its window at that moment; then the same with the text window's own close button. At the next start the save is there each time, and the game had gone within a few seconds.
- **29. The game's language.** If Windows speaks French, German, Spanish, Italian, Japanese, Korean, Chinese or Portuguese to you, start the game. It speaks the same one, as far as your copy has it.
- **30. The speakers.** Stand beside something that sounds steadily, a machine or a fire, and turn round once. With six speakers the sound goes once round you with no gap and no jump, people talk from the middle, and the low-frequency speaker is silent unless the PC gives it the low tones of the others. With two, or a headset, left and right are right and what is behind you is a little quieter. In a fight the talk can be understood over the music and nothing crackles. Then change the PC's speaker setting while the game plays: the sound goes on with no jump, and the new speakers play from the next start on.

## What is not done

- **The online service** answers as if there were no way to it. Nothing replaces it.
- **Films**: nobody has watched one. Programs compared the pictures and the
  sound, on Linux and under Wine. The folder for a Windows PC has the films'
  decoder only when you put it there, and the check of the PC does not look for
  it.
- **System link with a real console** is not possible, and between two PCs it is
  untried.
- **A real PC**: no run on a graphics card, with a gamepad of any make, by ear, on
  Windows, or after a PC slept is on record.
- **Saves of an older version** ("Where the saves are"): none from before
  2026-12-19 was tried, none from late in a level, and no two players' campaign.
- **Without a graphics card** the picture is slow in a level on most PCs: it takes a
  processor with many cores for 25 frames a second.
- **A system with no 32-bit programs**, and a processor that is not x86, cannot run
  it: the game's code and data are made for 32 bits.

## Rules

- **The game's source never changes for the port.** `src/` and `include/` stay
  byte-matched to retail. Where only the source can answer, the question goes to
  its owner.
- **The platform layer declares only what the game uses.** Each name, field and
  number comes from the game's own calls or from retail's bytes.
- **Nothing comes from the console SDK's headers or documents**, copied,
  paraphrased or remembered.
- **Libraries are replaced, not decompiled.** The console's C library is not read.
  Where the port's own differs, this page says so.
- **Your copy of the game is only read.** No file of it, and nothing out of one, is
  put into the repository, a log or a report. Map files go by letters in what is
  written here.
- Platform headers name 16-bit text `wchar_t` and give every function its calling
  convention, as the convention is part of a name for Microsoft's targets.
- A README says what is true now. What changed and when is in git.
