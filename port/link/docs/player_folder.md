# A folder for a player, on Windows and on Linux

A player needs a copy of the game and a folder with the port, but no source or build tools.
To make that folder, start with a Git clone and [the build tools](../../docs/building.md#the-tools)
on Linux. For Windows also install `libwine:i386` for the lists of library names.

From the repository's root run one of these commands. Replace `DIR` and `OTHER` with different
output folders if you build for both systems.

    python3 port/link/player_folder.py --windows DIR
    python3 port/link/player_folder.py --linux DIR
    python3 port/link/player_folder.py --windows DIR --linux OTHER

This is the one way to make a folder that is handed on. (`port/window/demo.py --windows-folder` calls it too and puts
the window's options into the folder, for work on the window.)

Look for `is ready` and `hand on` for each folder. Beside the folder is an archive of the same name
with `.zip` for Windows or `.tar.gz` for Linux. Hand on the archive. If you used an existing folder,
the command lists any unrelated files it left there. They stay out of the archive.

| File | What it is for |
| --- | --- |
| `halo2-port.exe`; `halo2-port` | the game, on Windows and on Linux. A double click starts it |
| `play.cmd`; `play.sh` | start files. `play.cmd` starts the program and keeps the text window open after every game. On Linux the program, started by a double click, hands over to `play.sh`, which starts it again with what a player wants |
| `READ ME FIRST.txt` | the page for the player: the first start, the keys, the way out, where the saves are, a newer version, two games at once, System Link |
| `check-pc.exe`; `check-pc.sh` | says in plain words what the PC lacks and leaves the same in `pc-check.txt` |
| `halo2-settings.exe` | on Windows: a window for the player's [settings](../../docs/settings.md) |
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
- **The same bytes.** To make the same archive again, use the same commit, tools, build options and
  output folder name. The archive includes that name. The files and the Windows programs carry the
  commit's date. For uncommitted changes that the script checks, `built-from.txt` lists up to 20 files
  and marks the build as one to try, not one to hand on.
- **Its name.** `--build-name "test build 5"` puts that into the window's title, the first line of `log.txt`, the page
  and `built-from.txt`, so a tester's words can be held to one build. The start file then starts no other build's
  program.
- **System Link** works by default, between programs of one build: another version of the compiler can round a
  number otherwise, and the two games drift apart. `-- --no-online-native` leaves it out.
- **Settings.** A player's start chooses the largest window that fits, the graphics card and the sound: on Windows the
  program itself (`port/runtime/launch_windows.c`), on Linux `play.sh`. `--set NAME=VALUE` sets a default for
  `HALO2_PORT_*` or `PORT_ONLINE_*`. Windows stores it in the program. Nonempty environment values normally win.
  `settings.txt` wins for names listed in `HALO2_PORT_FILE_FIRST` and for `HALO2_PORT_DRIVE_D=ask`.
- `--dry-run` shows the plan. `--jobs N` limits simultaneous compiles (default 0, one per processor).
  Arguments after `--` go to `port/link.py`. `--built TAG` accepts no link arguments. It packages `image-run.elf`
  or `windows/image-msvcrt.exe` from `build/port/TAG/` unless a source file it checks is newer.
  It can miss deleted files and changes that keep an older date. The command in `built-from.txt`
  cannot recover the original link options. If in doubt, leave out `--built` to build again.

## What the folders need

The Linux folder maker accepts only `libc.so.6` and `libm.so.6` as linked libraries,
with names through glibc 2.35 (Ubuntu 22.04). The runtime test checks a stricter limit of 2.34.
The game opens the other libraries as it runs. If it cannot open a window, `play.sh` runs
`check-pc.sh`. On a 64-bit system check for the 32-bit versions of these packages:

| For | Debian and Ubuntu | Fedora | Arch (with multilib on) | openSUSE Tumbleweed |
| --- | --- | --- | --- | --- |
| the start | `libc6:i386` | `glibc.i686` | `lib32-glibc` | `glibc-32bit` |
| the window | `libsdl2-2.0-0:i386` | `libSDL2-2.0.so.0` | `lib32-sdl2-compat`, from the AUR | `libSDL2-2_0-0-32bit` and `libSDL3-0-32bit` |
| the graphics card | `libvulkan1:i386`, `mesa-vulkan-drivers:i386` or NVIDIA's own | `vulkan-loader.i686`, `mesa-vulkan-drivers.i686` | `lib32-vulkan-icd-loader`, `lib32-vulkan-radeon`, `-intel` or `lib32-nvidia-utils` | `libvulkan1-32bit`, `libvulkan_radeon-32bit` or `_intel-32bit` |
| the sound | `libpulse0:i386` | `pulseaudio-libs.i686` | `lib32-libpulse` | `libpulse0-32bit` |
| the music and the films | `libavcodec` 58 to 63 with `:i386`, by release | `libavcodec-free.i686` | `lib32-ffmpeg`, from the AUR | `libavcodec62-32bit` |

- **SDL 2 made on SDL 3.** On Fedora, Arch and Tumbleweed SDL 2 is a thin layer that opens SDL 3 by its name. Where
  SDL 3 is missing, the layer ends the whole program at once (status 99, "Failed loading SDL3 library"). Tumbleweed's
  package does not ask for it. `check-pc.sh` looks for it. After status 99, `play.sh` runs the check
  only if it finds `Failed loading SDL3 library` in the log.
- **Releases without 32-bit libraries.** Red Hat's 10 and its like (AlmaLinux, Rocky) have none at all, openSUSE Leap 16
  has the C library's and no window library, graphics loader or desktop's sound. The game does not run there, and
  `check-pc.sh` says so in place of a command. Systems based on Red Hat 9 have all but the decoder
  for the music and the films.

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
there is another C library (Alpine). The names it asks for that are newer than 2.31 all have an older form or a call
of the kernel behind them, so an older system could be reached; the port does not do it.

Run `sh check-pc.sh` in the player's folder. It works even without 32-bit libraries.
Look in `pc-check.txt` for what is missing. Where the script knows the packages to install,
it gives the command at the end. See [the Windows image](program.md#the-windows-image) for
the libraries the Windows program needs.

## Where it has run

The Linux folder has been tried without a physical display, with the processor drawing:

- on Ubuntu 22.04, 24.04 and 26.04, Debian 12 and 13, Fedora 44, openSUSE Tumbleweed and Leap 15.6,
  and AlmaLinux 9, with the packages that `check-pc.sh` names there. On Arch only the start and
  graphics were tried;
- on flatpak's system, which has no packages of its own, started from the menu by the rules of GNOME
  and of KDE;
- on a desktop of its own (GNOME 46) with no physical display: started by its name as a double click
  does, asked for the copy in the real windows, then started from the desktop's menu. A campaign was
  begun, saved, found again and played on;
- twice on one PC, the second folder with a folder `drives` in it, for a System Link match of the two.

Debian 12's software Vulkan driver (Mesa 22.3) stops at the first picture.
Use `HALO2_PORT_GRAPHICS=software` on a PC with that driver.
The Linux desktop launcher still needs a test on a real PC.

## A newer version

Unpack the new version into a new folder. If the old folder contains `drives`, move it beside
the new program before starting it. Otherwise the new version finds the usual saves and settings
where they are. See [Where the saves are](../../docs/saves.md) for other locations and two games
on one PC. On Windows [update.cmd](../../runtime/docs/windows.md#the-update-file) can update
the existing folder instead.

## After a game

`log.txt` has the last game's messages and `log-before.txt` the previous game's.
On Windows both files are beside the program. On Linux they are with the saves.
If the program's folder is writable, `play.sh` puts links to them beside the program.

On Linux the [program keeps its own log](../../runtime/docs/linux.md#the-log) when started from
the desktop. In a terminal `play.sh` copies the messages to both the terminal and the log.
The copy stops at 8 MB (16 MB in some shells). Ctrl+C reaches the game and `play.sh` returns
the game's exit status. `HALO2_PORT_LOG=0` turns off both ways of keeping a log on Linux.

**On Windows** the text window belongs to the game: closed first, it ends the game at once ([Started by a
player](../../runtime/docs/windows.md#started-by-a-player)). The music needs the decoder that comes with Windows; the
editions sold without the media player (an N in their name) lack it, and the text window says what to add.

## The Windows program without a folder

To try a change on a Windows PC, build on Linux from the repository's root:

    python3 port/link.py --tag play --windows --jobs 8 --game-opt 2 --port-opt 3

Look in `build/port/play/windows/` for `image-msvcrt.exe` and `image-ucrtbase.exe`.
The command makes one for each available Windows C library. Copy either executable to the
Windows PC and double-click it. It starts as in a player's folder.
To bypass the player's launcher, set `HALO2_PORT_WINDOW` in a command prompt and start the
executable there. Give it the same settings as on Linux.
