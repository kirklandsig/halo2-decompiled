# A folder for a player, on Windows and on Linux

A player needs no source and no tools, only a folder that starts with a double click. One command on Linux builds the
game and makes such a folder, for one system or for both:

    python3 port/link/player_folder.py --windows DIR
    python3 port/link/player_folder.py --linux DIR
    python3 port/link/player_folder.py --windows DIR --linux OTHER

This is the one way to make a folder that is handed on. (`port/window/demo.py --windows-folder` calls it too and puts
the window's options into the folder, for work on the window.)

You need the tools [for Linux](../../README.md#on-linux) and a Git clone, since the folder names its commit. For
Windows also run `sudo apt install libwine:i386`: the link reads the names of Windows's libraries from Wine's. The
command writes the folder `DIR` and beside it `DIR.zip` for Windows or `DIR.tar.gz` for Linux.

| File | What it is for |
| --- | --- |
| `halo2-port.exe`; `halo2-port` | the game, on Windows and on Linux. A double click starts it |
| `play.cmd`; `play.sh` | start files. `play.cmd` starts the program and keeps the text window open after every game. On Linux the program, started by a double click, hands over to `play.sh`, which starts it again with what a player wants |
| `READ ME FIRST.txt` | the page for the player: the first start, the keys, the way out, where the saves are, a newer version, two games at once, System Link |
| `check-pc.exe`; `check-pc.sh` | says in plain words what the PC lacks and leaves the same in `pc-check.txt` |
| `make-report.cmd`; `make-report.sh`; `version.txt` | make the one file to send for help, `report.txt`; which commit the folder is of |
| `by-hand.txt` | what to try by hand on each system, from the Windows checklist or `port/runtime/linux/by-hand.txt` |
| `update.cmd` | on Windows: fetches the newest build when the player starts it and says yes, and puts it in place ([how](../../runtime/docs/windows.md#the-update-file)). A start by hand is the only one: the game never runs it |
| `recomplauncher.json` | on Windows: how RecompLauncher installs and starts the folder ([more](../../window/docs/demo.md#on-a-windows-pc)) |
| `avcodec-N.dll`, `avutil-M.dll`, `film-decoder-licence.txt`, `film-decoder.txt` | on Windows, with `--film-decoder DIR`: the decoder of the game's films, which `port/library/film_decoder_build.sh` left in DIR. A Linux PC has its own |
| `LICENSE.txt` | the GNU General Public License |
| `built-from.txt` | the source's address, the commit, the command that makes the same folder again, and each program's SHA-256 |

- **What is not in it:** anything of the game's, and anything that names the machine it was built on or its user. Every
  file is looked through for the source's folder, the home folder, any other user's folder, the user's name and the
  computer's, in both encodings a program can hold them in. When one is found no folder is made, and the command says
  which file has what. A name that is a word of the source too, as `root` is, counts as the name of a folder only.
- **The same bytes.** Two builds of one commit with the same tools are the same file, wherever the source lies: the
  files' dates and the Windows programs' own are the commit's. With changes in the tree that are in no commit
  `built-from.txt` names the changed files and says that the build is one to try, not one to hand on.
- **Its name.** `--build-name "test build 5"` puts that into the window's title, the first line of `log.txt`, the page
  and `built-from.txt`, so a tester's words can be held to one build. The start file then starts no other build's
  program.
- **System Link** works by default, between programs of one build: another version of the compiler can round a
  number otherwise, and the two games drift apart. `-- --no-online-native` leaves it out.
- **Settings.** A player's start chooses the largest window that fits, the graphics card and the sound: on Windows the
  program itself (`port/runtime/launch_windows.c`), on Linux `play.sh`. `--set NAME=VALUE` sets a default for
  `HALO2_PORT_*` or `PORT_ONLINE_*`. Windows stores it in the program. The environment takes priority
  over `settings.txt`, which takes priority over the defaults in `HALO2_PORT_FILE_FIRST`.
- `--jobs N` limits simultaneous compiles. Arguments after `--` go to `port/link.py`.
  `--built TAG` packages existing programs from `build/port/TAG` and takes no link arguments. One that was linked before
  the source changed is refused: `built-from.txt` would name a commit it is not of.

## What the folders need

The Linux folder maker accepts only `libc.so.6` and `libm.so.6` as linked libraries,
with names through glibc 2.35 (Ubuntu 22.04). The runtime test checks a stricter limit of 2.34.
All else is opened by name as the game runs, so its lack never stops the start, and where a window is
wanted and cannot be had the start file shows what `check-pc.sh` says. A 64-bit system brings none of these by itself:

| For | Debian and Ubuntu | Fedora | Arch (with multilib on) | openSUSE Tumbleweed |
| --- | --- | --- | --- | --- |
| the start | `libc6:i386` | `glibc.i686` | `lib32-glibc` | `glibc-32bit` |
| the window | `libsdl2-2.0-0:i386` | `libSDL2-2.0.so.0` | `lib32-sdl2-compat`, from the AUR | `libSDL2-2_0-0-32bit` and `libSDL3-0-32bit` |
| the graphics card | `libvulkan1:i386`, `mesa-vulkan-drivers:i386` or NVIDIA's own | `vulkan-loader.i686`, `mesa-vulkan-drivers.i686` | `lib32-vulkan-icd-loader`, `lib32-vulkan-radeon`, `-intel` or `lib32-nvidia-utils` | `libvulkan1-32bit`, `libvulkan_radeon-32bit` or `_intel-32bit` |
| the sound | `libpulse0:i386` | `pulseaudio-libs.i686` | `lib32-libpulse` | `libpulse0-32bit` |
| the music and the films | `libavcodec` 58 to 63 with `:i386`, by release | `libavcodec-free.i686` | `lib32-ffmpeg`, from the AUR | `libavcodec62-32bit` |

- **SDL 2 made on SDL 3.** On Fedora, Arch and Tumbleweed SDL 2 is a thin layer that opens SDL 3 by its name. Where
  SDL 3 is missing, the layer ends the whole program at once (status 99, "Failed loading SDL3 library"). Tumbleweed's
  package does not ask for it. `check-pc.sh` looks for it, and `play.sh` shows the check after such an end.
- **Releases without 32-bit libraries.** Red Hat's 10 and its like (AlmaLinux, Rocky) have none at all, openSUSE Leap 16
  has the C library's and no window library, graphics loader or desktop's sound. The game does not run there, and
  `check-pc.sh` says so in place of a command. Red Hat 9's like has all but the decoder for the music and the films.

What the game does without each:

| Without | The game |
| --- | --- |
| the C library, or its mathematical part | does not start (status 127); `play.sh` shows the check |
| the window's library, or one that it needs | says so and ends, status 4; `play.sh` shows the check |
| the graphics loader, or every driver | is drawn by the processor: the menus run, a level is too slow to play |
| the desktop's sound library | plays through the sound card's (`libasound.so.2`) |
| both sound libraries | is silent. Where the window's library is itself linked with the sound card's, as on Ubuntu, there is no window either |
| the decoder for the music and the films | plays without both, and says so |

It does not start on Ubuntu 20.04 and Debian 11 (version 2.31), on the systems of Red Hat's version 8 (2.28), or where
there is another C library (Alpine). The names it asks for that are newer than 2.31 all have an older form or a call of
the kernel behind them, so an older system could be reached; the port does not do it.

`check-pc.sh` runs on a system with no 32-bit part at all, looks for each and ends with the one command that installs
what lacks there. The Windows program needs only libraries every Windows has.

## Where it has run

The Linux folder, always without a display and drawn by the processor:

- on Ubuntu 22.04, 24.04 and 26.04, Debian 12 and 13, Fedora 44, openSUSE Tumbleweed and Leap 15.6 and AlmaLinux 9, with
  the packages that `check-pc.sh` names there. On Arch the start and the graphics are tried, and not the window library;
- on flatpak's system, which has no packages of its own, started from the menu by the rules of GNOME and of KDE;
- on a desktop of its own (GNOME 46) that no display showed: started by its name as a double click does, asked for the
  copy in the real windows, then started from the desktop's menu. A campaign was begun, saved, found again and played
  on;
- twice on one PC, the second folder with a folder `drives` in it, for a System Link match of the two.

Debian 12's software Vulkan driver (Mesa 22.3) stops at the first picture.
Use `HALO2_PORT_GRAPHICS=software` on a PC with that driver.
The Linux desktop launcher still needs a test on a real PC.

## A newer version

The saves and the settings lie with the user's own files, not in the folder, unless it has a folder `drives`. So a newer
version is a new folder, unpacked anywhere: it finds the copy of the game and the saved games, and the old folder can be
deleted. A folder `drives` has to be moved to the new one first. On Windows `update.cmd` puts the new version into the
folder that is there instead, if the player wants that. [Where the saves are](../../docs/saves.md) has the places, and
what two games at once on one PC need.

## After a game

`log.txt` beside the start file has what it said and `log-before.txt` what the game before it said. On Linux these are
links: the files are with the saves, since the folder may be one that nobody can write to, and then there are no links.
A start from a menu or by a double click has nobody who reads the program's lines, so the program keeps them itself ([On
a Linux desktop](../../runtime/docs/linux.md#the-log)). In a terminal `play.sh` stands between the two: the lines go to
the terminal and into the log, 8 MB at most (16 MB in some shells), Ctrl+C stays the game's, and the game's status
comes back. On Linux `HALO2_PORT_LOG=0` keeps no log.

**On Windows** the text window belongs to the game: closed first, it ends the game at once ([Started by a
player](../../runtime/docs/windows.md#started-by-a-player)). The music needs the decoder that comes with Windows; the
editions sold without the media player (an N in their name) lack it, and the text window says what to add.

## The Windows program without a folder

To try a change on a Windows PC the program alone is enough:

    python3 port/link.py --tag play --windows --jobs 8 --game-opt 2 --port-opt 3

builds `build/port/play/windows/image-msvcrt.exe` and `image-ucrtbase.exe`, the same game against either C library of
Windows. A double click starts either as in a player's folder. With `HALO2_PORT_WINDOW` set in a command prompt it
chooses nothing by itself and takes the settings that are set there, the same ones as on Linux.
