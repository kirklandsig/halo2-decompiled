<!-- port/link: what port/link.py does, how a player builds and runs the game with it, how the program is put
     together, its settings, its tests and what is open. It says what is true now; the history is in git. -->

# The port's link

`port/link.py` compiles every game source file and the port's own code, links them into one 32-bit program for
Linux and, when asked, one for Windows, says what the program lacks, and runs it. The files in this folder are the
parts of the program that belong to neither the game nor a device (its start, its end, the search for the player's
copy of the game and the look at it), the maker of the folder a player gets, the checks the link makes, and their
tests. Nothing here is part of the console build, and nothing here
changes the game's source.

A player needs only the first part of this page. The rest is for the port's makers.

| Part | What it answers |
| --- | --- |
| [Building and running the port](#building-and-running-the-port) | how to get from the source to the game on the screen |
| [How the program is put together](#how-the-program-is-put-together) | what is linked, and why it is done so |
| [Running it from link.py](#running-it-from-linkpy) | timed runs, samples, scripted gamepads, the files a run leaves |
| [The settings](#the-settings) | every setting and every option |
| [The tests](#the-tests) | what is checked, and how to run it |
| [What the link needs next](#what-the-link-needs-next) | the open places |

## Building and running the port

What it gives: the game in a window with its menus, its films, its campaign from the first level, split-screen games,
System Link and its sound, played with a gamepad or with the keyboard and mouse. It needs your own copy of the game's
disc: one folder with the disc's `maps` folder, the executable `default.xbe`, and the folder `bink`, which has the films,
side by side. None of it is part of this repository, and the port only reads it. Without `bink` the game plays and
leaves its films out. On Linux the films need the music's library; on Windows a decoder of their own
(`port/library/README.md`, "Movies"), without which they are passed over.

| Step | Time on a 32-thread machine | Disk space |
| --- | --- | --- |
| the source | seconds, by the network | 64 MB |
| the first start: the build, then the game | about a minute to the window | 105 MB |
| each later start | about 2 seconds to the window | none |
| the game's drives (its cache, saves and settings) | | 60 to 130 MB after the menus, up to about 1 GB in play |
| the folder for a player, for both systems | 2 to 3 minutes | 70 MB, and 7 MB in each folder |

About 1.5 GB of free space is enough for all of it, beside the tools and your copy of the data. A machine with
fewer threads builds longer. A player who gives the game a disc image needs about 4.5 GB more, for the files that are
copied out of it.

### On Linux

1. **Tools** (Debian's and Ubuntu's packages):

       sudo apt install python3 clang lld llvm binutils g++-multilib

   The port is a 32-bit program, as the console's game is; `g++-multilib` brings the 32-bit C and C++ libraries the
   build needs. To play, the 32-bit libraries of the window, the graphics card and the sound:

       sudo dpkg --add-architecture i386 && sudo apt update
       sudo apt install libsdl2-2.0-0:i386 libvulkan1:i386 mesa-vulkan-drivers:i386 libpulse0:i386
       sudo apt install libavcodec60:i386      # the game's music; without it the menus are silent

   A card of Nvidia's needs its own driver's 32-bit package in place of `mesa-vulkan-drivers`. The music's package
   has its number in its name: 58 on Ubuntu 22.04, 59 on Debian 12, 60 on Ubuntu 24.04 and Mint 22, 61 on
   Debian 13, 62 on Ubuntu 26.04 (`port/sound/README.md`, "The game's music", has other systems). It is a command
   of its own, since `apt` installs nothing when one name is unknown.

2. **The source:**

       git clone --depth 1 https://github.com/kirklandsig/halo2-decompiled.git
       cd halo2-decompiled

   Without `git`, the page's own download as a ZIP file has the same files. For a later version run `git pull` in
   the folder, then the command below again: it compiles what changed.

3. **The game**, from a terminal of a desktop session:

       python3 port/window/demo.py --data /path/to/copy --sound

   `/path/to/copy` is the folder that holds `maps`, with `default.xbe` and `bink` beside `maps`.

**What you see.** The command first looks at the host (the 32-bit libraries, the tools) and at your copy of the
data, and says what to install or to copy when something is missing. The first start then builds the game: the
terminal counts the files, and the window opens when the program is linked. The terminal prints the controls and
the first steps in the game above the line "the window is open", and at the end how the game ended.

- With the films in the copy the game begins with one, about 19 seconds long. A press ends it.
- The title waits for the start button (Escape on the keyboard, or the gamepad's own).
- A campaign level begins with an opening scene. A (the space bar, Enter or the gamepad's A) skips it, start does
  not, and only once the game has copied the next level to its cache: 47 seconds to 3.5 minutes at the first
  start of a level, at once later.
- The main menu has no line that ends the program: close the window, or press Ctrl+C in the terminal. Either way
  the program closes the sound and the graphics first; a second Ctrl+C ends it at once.
- Your saves, profile and settings are in `build/port/window-drives` and stay for the next start.

`port/window/README.md` ("One command: the game in a window") has the command's options and the keys.

**A later start** builds nothing when nothing has changed: the program starts at once and the window is there in
about two seconds. When a source file, a header, a tool or an option is another one than at the last start, the
command compiles and links what it must, and then starts. It does not matter how a file came to be another: edited,
put back from a copy, or unpacked from an archive over the old ones. An update of the compiler builds everything
once more.

**By hand**, for a build of your own (take one way or the other; each keeps a whole build):

    python3 port/link.py --compiler clang --check-tools       # lists every tool, builds nothing
    python3 port/link.py --compiler clang --tag play --jobs 8 --game-opt 2 --port-opt 3

    HALO2_PORT_DRIVE_D=/path/to/copy HALO2_PORT_WINDOW=1 HALO2_PORT_GRAPHICS=vulkan \
        HALO2_PORT_SOUND_OUTPUT=auto build/port/play/image-run.elf

`--jobs` is how many files are compiled at once (0: one for each processor; about 150 MB of memory each).
`--game-opt 2` and `--port-opt 3` build the game's files and the port's own optimised; without them the game's own
code takes half as long again and the port draws slower. The networking is in the program, as system link is part of the
game; `--no-online-native` leaves it out. The program is `build/port/play/image-run.elf`, 7 MB. The
file beside it, `image-run.elf.debug`, is for a debugger and the program does not need it. Started by hand it keeps
its drives in `~/.local/share/halo2-port`.

To be rid of everything, delete the source's folder and `~/.local/share/halo2-port`.

### A folder for a player, on Windows and on Linux

A player needs no source and no tools, only a folder that starts with a double click. One command on Linux builds the
game and makes such a folder, for one system or for both:

    python3 port/link/player_folder.py --windows DIR
    python3 port/link/player_folder.py --linux DIR
    python3 port/link/player_folder.py --windows DIR --linux OTHER

This is the one way to make a folder that is handed on. (`port/window/demo.py --windows-folder` makes a plainer one, for
work on the window: it starts with the folder of the game's files dropped onto it.)

It needs the tools above, and for Windows a folder of 32-bit Windows DLLs, of which only the lists of exported names
are read: Wine's (`sudo apt install libwine:i386`). Beside the folder it writes the same as one file to hand on,
`DIR.zip` for Windows and `DIR.tar.gz` for Linux, which keeps the marks of programs.

| File | What it is for |
| --- | --- |
| `play.cmd`; `halo2-port` and `play.sh` | the game's start, on Windows and on Linux. A double click is enough |
| `halo2-port.exe` | the game's program on Windows, which `play.cmd` starts |
| `READ ME FIRST.txt` | the page for the player: the first start, the keys, the way out, where the saves are, a newer version, two games at once, System Link |
| `check-pc.exe`; `check-pc.sh` | says in plain words what the PC lacks and leaves the same in `pc-check.txt` |
| `make-report.cmd`; `make-report.sh`; `version.txt` | make the one file to send for help, `report.txt`; which commit the folder is of |
| `by-hand.txt` | what to try by hand on each system, from the Windows checklist or `port/runtime/linux/by-hand.txt` |
| `recomplauncher.json` | on Windows: how RecompLauncher installs and starts the folder (`port/window/README.md`) |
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
- **Its name.** `--build-name "test build 5"` puts that into the window's title, the first line of `log.txt`, the page and
  `built-from.txt`, so a tester's words can be held to one build. On Windows `play.cmd` then starts no other build's program.
- **The networking is in it**, as in every program of the link's. System Link works without a further option.
- **Settings.** The start files choose the largest window that fits, graphics and sound.
  `--set NAME=VALUE` adds a default. The scripts list defaults they supply in `HALO2_PORT_FILE_FIRST`,
  including the game and save folders when the scripts choose them. For settings the player's file
  accepts, an explicit environment value comes first, then `settings.txt`, then the script's default.
- `--jobs N` limits simultaneous compiles. Arguments after `--` go to `port/link.py`.
  `--built TAG` packages existing programs from `build/port/TAG` and takes no link arguments.

**What the folders need.** The Linux folder maker accepts only `libc.so.6` and `libm.so.6` as linked libraries,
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
  `check-pc.sh` says so in place of a command. Red Hat 9's like has all but the music's decoder.

What the game does without each:

| Without | The game |
| --- | --- |
| the C library, or its mathematical part | does not start (status 127); `play.sh` shows the check |
| the window's library, or one that it needs | says so and ends, status 4; `play.sh` shows the check |
| the graphics loader, or every driver | is drawn by the processor: the menus run, a level is too slow to play |
| the desktop's sound library | plays through the sound card's (`libasound.so.2`) |
| both sound libraries | is silent. Where the window's library is itself linked with the sound card's, as on Ubuntu, there is no window either |
| the music's decoder | plays without its music, and says so |

It does not start on Ubuntu 20.04 and Debian 11 (version 2.31), on the systems of Red Hat's version 8 (2.28), or where
there is another C library (Alpine). Of the 246 names the program asks the C library for, 37 are newer than 2.31. Each
has an older form or the kernel's own call behind it, so an older system could be reached; the port does not do it.

`check-pc.sh` runs on a system with no 32-bit part at all, looks for each and ends with the one command that installs
what lacks there. The Windows program needs only libraries every Windows has.

**Where the Linux folder has run,** always without a display and drawn by the processor:

- on Ubuntu 24.04, where it is built;
- on each of these as its makers publish it, with the packages that `check-pc.sh` names there: Ubuntu 22.04 and 26.04,
  Debian 12 and 13, Fedora 44, openSUSE Tumbleweed and Leap 15.6, AlmaLinux 9. The window library there is SDL 2 itself
  or the layer over SDL 3. On Arch the start and the graphics are tried, the window library is not: it comes from the AUR;
- on flatpak's system (C library 2.42, no packages of its own), started from the desktop's menu by the rules of GNOME and
  by those of KDE.

On Fedora 44 the first level was begun from it, up to the opening scene. Two folders on one PC, the second with a folder
`drives` in it, found each other by themselves and played a System Link match together.

Debian 12's software driver for Vulkan (Mesa 22.3) stops the game at its first picture. It is only used on a PC without
a graphics card's driver; `HALO2_PORT_GRAPHICS=software` plays there. No hand has yet clicked on the folder on a real
desktop.

**The first start** asks for the player's copy of the game (next part). Every later one starts at once.

**The saves** and everything else the game writes are the user's, not the folder's: in `%LOCALAPPDATA%\halo2-port`
on Windows and in `~/.local/share/halo2-port` on Linux. So **a newer version** is a new folder, unpacked anywhere: it
finds the copy of the game and the saved games, and the old folder can be deleted. The first test version for
Windows kept them in a folder `drives` beside its `play.cmd`; a newer one that is unpacked near it copies them at its
first start, once, when the user has none yet.

**Two games at once on one PC** need a folder for the saves each, since a second game in the same one says so and
ends. An empty folder named `drives` beside the start file makes that copy keep its saves there; `HALO2_PORT_ROOT`
names any other place.

**After a game** `log.txt` beside the start file has what it said and `log-before.txt` what the game before it said. On
Linux these are links: the files are with the saves, since the folder may be one that nobody can write to, and then
there are no links. A start from a menu or by a double click has nobody who reads the program's lines, so the program
keeps them itself (`port/runtime/README.md`, "On a Linux desktop"). In a terminal `play.sh` stands between the two: the
lines go to the terminal and into the log, 32 MB at most, Ctrl+C stays the game's, and the game's status comes back.
`HALO2_PORT_LOG=0` keeps no log.

**On Windows** the text window belongs to the game: closed first, it ends the game at once.
The music needs the decoder that comes with Windows; the editions sold without the media player (an N in their name)
lack it, and `play.cmd` says what to add.

By hand, for Windows, `port/link.py --compiler clang --tag play --windows --jobs 8 --game-opt 2 --port-opt 3` builds
`build/port/play/windows/image-msvcrt.exe` and `image-ucrtbase.exe`, the same game against either C library of
Windows; each needs that library, `kernel32.dll`, `ntdll.dll` and `winmm.dll` and nothing else. In a command prompt,
`set` the same settings as on Linux, with `HALO2_PORT_SOUND_OUTPUT=windows`, and start it.

The Windows program runs under Wine as the Linux program does, from the same data and on the same drives. Nobody
has yet run it on a Windows PC, or built it inside the Windows Subsystem for Linux ("What the link needs next").

### The first start: the player's copy of the game

The start files set `HALO2_PORT_DRIVE_D` to a word in the place of a folder, and `port/link/first_start.c` finds the
copy, before anything else of the program wants it:

| The setting | What happens |
| --- | --- |
| `ask` | the folder of last time, which `data-folder.txt` with the saves names. Without one, or when it is gone, the player is asked |
| `ask:NAME` | NAME first, a folder or a disc image; when it is of no use the player is told why, and asked |
| the name of a disc image | its files are taken; when that fails the program says why and ends |
| a folder, or nothing | nothing of this: only the look at the data below |

- **What the player is asked for** is one file: the image of the disc, or `default.xbe` in the folder that has the
  disc's files. The question says what the game needs, what was wrong with the last answer, and where the files go. It
  comes in Windows's own windows, on Linux in the desktop's (`zenity` or `kdialog`), without a desktop in the terminal,
  also where `play.sh` reads the program's lines there for the log.
  With nobody to ask, the program says how to give the name.
- **Of an image** the `maps` folder, `default.xbe` and the films in `bink` are copied, about 4.5 GB, to the folder `d` with
  the saves. An image without films is taken as it is. Lines in the text window, or a window on a Linux desktop, say how
  far it is. Then the image is not needed any more.
- **A folder** is used where it is and never written to.
- **A copy that was broken off** goes on at the next try: files that are there and whole are kept. So a copy that lacks
  its films gets them when the same image is chosen again.
- **A player who gives none** ends the program, with status 6.

An image is one file with the disc's own list of files in it, either of the game's part alone or of the whole disc. The
program reads the list, looks at everything it will take, and only then copies. What is wrong with an image is said
in a sentence, with what to do:

| The image | What the sentence says |
| --- | --- |
| no such file, or one the account may not open | which |
| empty, or cut short | how much of it is there, and to copy or make it again |
| packed (zip, 7z, rar and others) | to unpack it first |
| made smaller by a program (CSO, CCI, CHD) | to turn it back into a plain image |
| the film part of a disc alone | that a PC's own drive reads only that part, and to make the image in a way that takes the whole disc |
| a list of files that is damaged, or leads outside | that the image is damaged |
| another game's disc, or another build's | which build it has, and that this program cannot load its maps |
| a map file that is not what it was when the disc was made | its name. Every map has a sum of its contents in its head, and each is worked out again as it is copied |
| too little room on the disk | how much is free, how much is needed, and where |

`port/link/disc_image.c` reads the image and trusts nothing in it: names that no PC takes, places outside the file and
lists that lead in a circle are refused, and nothing is written outside the folder `d`.

### What the program says of the game's data

On the console the disc is always there and whole, so the game has no words for a file that is not: with a wrong
folder it shows a black picture. `port/link/data_folder.c` looks at the folder once, before the game's main, and
writes a line on the standard error for each thing that is wrong, with what to do. Each begins "port link: game
data:". Where the folder itself is the wrong one, the line names the start file first, `play.sh` or on Windows
`play.cmd`: start it with the right folder, which it then remembers. The setting comes after that, for who starts the
program by itself. The same line says what belongs into the folder: `maps`, and beside it `default.xbe` and `bink`.

| The folder | What the line says |
| --- | --- |
| none named, and none in the drives' folder | to start `play.sh` or `play.cmd` with the folder that has `maps` in it, or to set `HALO2_PORT_DRIVE_D` |
| not there, or a file | which, and the same advice |
| there, but for a quotation mark or a space at an end of the name | which name has it, and that the folder is there without it |
| one the account may not open, or a `maps` or `fonts` folder so | that the account has no right to read it |
| the `maps` folder itself | to give the folder it is in |
| without a `maps` folder, or with a file of that name | which, and what to do |
| no map file at all | to copy the whole folder |
| `mainmenu.map`, `shared.map` or `single_player_shared.map` missing | which one, and what needs it |
| those three there and no level's map | that the menus work and no game can start |
| maps of another build of the game | how many (or which one), their build, and the build this program loads |
| a map file cut short | its name, how many of its bytes are there, and to copy it again |
| a map file of its full length with an empty end | its name, and to copy it again |
| a file with a map's ending that is no map of this game | its name |
| the `fonts` folder missing, empty, a file, or without its table | that the game has no text without it |
| a font missing that a table names, or one that is not whole | its name |
| `default.xbe` not beside `maps`, or `HALO2_PORT_XBE` naming no file | that the menus play and a level or a match stops as it begins, and where to copy it |
| that file there, and the account may not open it | to give the account the right to read it, or to copy it again |
| that file there, and not the console game's own, whole and unchanged | to copy it again |
| files that come slowly | how many were looked at in 20 seconds, and to keep the folder on the PC |

The game loads build 02.09.27.09809 of the maps and no other. The look reads each map's header and its last 4 KB,
takes 2 to 5 milliseconds for a whole copy, and ends after 20 seconds: a synced folder may fetch a file whole when
its first byte is read. Eight files are named, then only counted. The case of the letters in a name does not
matter, for the executable neither. The look changes nothing, and a whole folder gets no line. It says nothing of missing
films.

**A map that is damaged inside** has its line once the game has met it. The look does not read 4 GB, but the game reads
each map whole: it plays from a copy on its own drive and holds the copy to the checksum in the map's header. After three
tries in vain it gives the map up, goes back to its menu and shows a box that speaks of a dirty or damaged disc. (Where it
was the next level's map, the A button on that box ends the program.) Which file it was it says nowhere. So the program
looks at the game's table of failed copies once a second and once more at its end (`start.cpp`), finds out what is wrong
with such a file, and says it, each file once: in the log and in a message window. A level's next map is copied while the
level is played, so its line comes before the level ends.

| The map the game gave up | What the line says |
| --- | --- |
| does not agree with its checksum | that it is damaged, and to copy it again |
| is not there, is cut short or cannot be read to its end | that, and to copy it |
| is of another build, or was made for other shared files than those beside it | which build; or which two files are of two discs, and to copy the whole folder from one |
| is read too slowly to be looked at in 8 seconds | to copy it to a disk of this PC |
| has nothing wrong with it | nothing: its copy could not be written, and the runtime has said why (`port/runtime/README.md`, "When a drive fails") |

With `HALO2_PORT_DATA_CHECK=1` the program looks, writes its lines and ends, with status 1 when there was one and 0
when there was none; `play.cmd` starts it so first. A player who started the game with no terminal gets the first
line in a message window, and all of them are in the game's log. Under link.py, and so under the one command, the
lines are printed as they come and again after the game; they are also `data` rows in `run.txt`.

## How the program is put together

link.py compiles each file of `src/` with the port's compiler, clang for its `msvc-elf` target: Microsoft's C++
conventions (names, member calls, class layouts, structure packing, 4-byte stacks) in ELF objects that a Linux
linker takes. The port's own files are compiled by the commands their folders' tests name. A name the port or the
game defines is taken from there, and only what neither defines is looked for in the host's libraries
(`shadows.tsv` lists the names both have).

| Files | What they do |
| --- | --- |
| `port/link.py` | the build, the links, the lists, the runs |
| `start.cpp` | the program's `main`: it calls the game's own, has the maps looked at that the game gives up, and ends the process so that the port's exit functions run and the game's static destructors do not |
| `time_limit.c` | the end from outside: a time limit, Ctrl+C, a termination request or a hang-up ends the program through `exit`, which ends the graphics backend first where there is one |
| `thread_start.c` | gives every thread, the port's own and those of the host's libraries, a stack for signals, so a stack overflow there is reported |
| `data_folder.c` | the look at the game's data at the start, and at each map the game gives up |
| `game_runtime.c` | the C library calls of the game's code |
| `pad.c` | a scripted gamepad for a tree whose runtime has none |
| `member_tables.cpp` | the game's hand-built objects in a Linux-named link |
| `stand_ins.cpp` | values for globals the source does not set; it offers none now |
| `inside.py`, `past.py`, `reach.py`, `loops.py`, `whole.py` | the checks of the objects, each described below |
| `inside_known.tsv`, `reach_known.tsv`, `names_known.tsv`, `doubled_known.tsv`, `missing_known.tsv` | what those checks found and a person has read through, each row with its reason |
| `player_folder.py` | the folder for a player |
| `same_objects_test.py` | whether a change of the source or of the port's headers leaves every game object as it was |
| `saved_state.py`, `saved_known.tsv` | the program's addresses in a saved campaign, and why each does no harm in another build |
| `link_test.py`, `whole_test.py`, `start_test.py`, `library_windows_test.py`, `two_programs_test.py`, `first_start_test.py`, `player_folder_test.py`, `saved_state_test.py` | the tests |

A program is made in these steps: the game's files and the port's files compiled side by side; the generated units
for inline-only functions; the copies of the objects with their names and records mended; the link with every
missing name allowed, which gives the lists; the same through the host's compiler driver, with the host's libraries;
and the program itself, `image-run.elf`, with a stand-in for each name still missing (none in the port's link). With
`--windows` the same sources are compiled once more for Windows and linked by `lld-link`.

### Microsoft names and the linkers

A Microsoft name such as `?v3@c_main_menu_screen@@UAEXXZ` carries `@`, and both Linux linkers read `name@rest` as a
version of `name`: GNU ld takes every class's function `v3` for one symbol, and ld.lld cannot leave such a name
open at all. So link.py links from copies of the objects (`link-objects/`) in which `@` is `~`, a character no name
uses, and turns every name it reads back into the real one. The game's objects and every list keep the real names.

Where a strong and a weak definition of one name meet in the game's files, the linkers keep the strong one.
`duplicates.tsv` lists each such pair with what the program holds.

### A name the port and the game both have

Some names exist twice: one of the port's files defines it, and the game's source does too. **One rule holds for both
systems: the game's own is kept, except where the program would come through it to a function nobody has written, and
with the port's would not.** There the port's stays until the game's is whole, and the change back needs no edit. A
definition the port's file marks as weak is a placeholder for a program without the game and always gives way.
`doubled_known.tsv` can also give a name to the port on purpose. Before either linker starts, the definition that is
not kept is turned into a reference to the other one, so no linker chooses, whatever the order of the files; the
Windows link takes the Linux link's answers.

The summary prints every such name with the side that is kept and why, `doubled.tsv` lists them, and after the link
both programs are asked whose they hold. A name `doubled_known.tsv` lacks is marked `NEW`, one it says something
else of `CHANGED`: read both definitions, then set the row right. There are 13:

| Name | Kept | Is it right |
| --- | --- | --- |
| `zlib_pack_buffer`, packs the state of a game for a machine that joins and the report after a game | the port's | yes, until the packing library's own two functions (`0x2cb640`, `0x2cb960`) are written: the game's calls them |
| the network page allocator's table of functions | the port's, on purpose | yes: the game calls through all fourteen entries, and the game's file gives one |
| `session_lobby_leave_both`, `session_party_machine_count`, the session's end and its count of machines | the game's | yes: the port's do nothing and answer 0 |
| nine globals: `g_render_globals_definition`, `g_level_baked_lighting`, `g_loaded_level_section`, `g_scenario`, `g_tag_instances`, `g_current_game_options`, `g_game_time_globals`, `g_session_lifecycle_state`, `main_globals` | the game's | yes: the port's are null or zeros, so that its tests link without the game |

### A program with a function missing

**A link that lacks a function the game can come to fails, on both systems** (status 4). `whole.py` cuts the objects
at their functions and variables and follows what each one names from the program's start: calls, addresses, tables of
functions. A missing name that is reached is an error. The last line of the output names each one with who calls it,
and no program that lacks it is left in the tag's folder; without a Linux program no Windows one is made. A missing
name the game never comes to is only listed. `missing.tsv` has them all, with the way there.

The walk finds too much rather than too little: a table counts whole when one entry may be used, and a call that a
test in front of it never lets through counts too. So `missing_known.tsv` holds the ones a person has read and
accepts, with why, as `reached` or `not reached`; the second kind fails again as soon as something calls it. It has
two, both `not reached`: the packing library's functions above. `--allow-missing` goes on, and `--run-through` implies
it; the last line then says `NOT A WHOLE GAME` and names them. A link of some files alone (`--files`) or with Linux
names cannot be whole and only lists.

### The game's C runtime calls

The console linked its C library into the game. The port's compiler layer (`port/compat/`) gives the names whose
host meaning differs in a way the game relies on. The other 45 that the game's objects call (`memset`, `sqrt`,
`strncpy` and `fgets` among them) have definitions of the port's in `game_runtime.c`, `port_game_<name>`, and the link
points the game's copies at them. Each hands the call
to the host's function after it has realigned the stack, since the game's code keeps 4 bytes and the host's library
is built for 16, and reads its arguments one by one first, since the compiler would otherwise move two doubles in
one aligned step that faults on the game's stack. The port's own code keeps the host's names.

`--count-calls` counts what the game calls of them in a run, and when first (`runtime-calls.tsv`).

### Inline-only functions

A function that is inline in its own file and called from other files gets no copy a linker could take. For each file
that defines one, link.py compiles a generated unit (`keep/<file>.cpp`) that includes the game file and uses each
such function; the unit's object takes the file's place. `keep.tsv` says which form kept each. In the port's link
these are 72 functions of 50 files, and 109 of 74 with `--game-opt 2`, where more functions are expanded in place
and lose their copy. No compiler flag does the same.

### An optimised game build

`--game-opt 1|2|3|s` optimises the game's files; the player's build uses `--game-opt 2`. **What the optimised game is
worth:** its own code then takes about two thirds of the time for each frame.

Plain `-O2` would hang before the title screen: the game waits in places for memory that another thread writes, plain
memory by the language's rules, and the compiler may read it once and keep the answer. The console's compiler did
not. link.py therefore adds flags that take away what clang would assume and the game's source does not keep to. The
last column is how many of some 1,830 objects each one changes at `-O2`, beside the others:

| Flag | What it keeps | Objects |
| --- | --- | --- |
| `-mllvm -enable-load-in-loop-pre=false` | a wait's read on each way round its loop | 284 |
| `-fno-finite-loops` | an endless loop written on purpose | 15 |
| `-fno-strict-aliasing` | reads through pointers to other types | 469 |
| `-fwrapv` | signed sums that wrap | 352 |
| `-fno-delete-null-pointer-checks` | a null test after a use | 358 |
| `-fno-strict-return` | the code after a function's end with no return | 126 |
| `-fno-omit-frame-pointer` | a frame pointer in every function, so a fault's report names the callers; this one is the link's wish, not the source's | 1,687 |

`--flag` comes after these and can undo each. One flag is left out on purpose: `-fno-strict-float-cast-overflow`.
The language gives no answer for a number too large for the type it is turned into. The console's conversion keeps
the number's low bits; with that flag clang gives the type's largest number instead.

With GCC `--game-opt` gives the flags GCC has. None that was tried keeps the read of the wait above, so an
optimised GCC build would hang.

`loops.tsv` (`loops.py`, made with `--game-opt` unless `--no-loops` is given) shows such a hang without a run: it
lists each loop with no call in it whose way out never changes inside the loop, as `wait` when the test reads memory
each time round and `endless` when it reads none. `--compare TAG` names each wait of an earlier build that is now
endless. The list does not see a loop with a call in it, one of more than 40 instructions, or an indirect jump.

### The port's C files in SSE2

clang's 32-bit targets pick a processor without SSE, so a folder's command that names no SSE flag would have its
arithmetic done by the old floating-point unit. link.py adds `-msse2 -mfpmath=sse` to the commands of the port's C
files, for Linux and for Windows, unless a command names its own. `--host-fp folder` leaves the commands as they are.

The Linux commands also get `-fno-pic`. The program is linked at a fixed address (the game's objects are not
position-independent), and clang's Linux target otherwise reads each variable of the port through a table and keeps
a register for it. A command that names a kind of code of its own keeps it, and `--port-flag=-fPIE` gives back the
other form for a comparison.

Each command has `-mstackrealign`, since the game's code calls the port's with a stack aligned to 4 bytes.

### The program's size and its start

The player's program is 7 MB, 5.6 MB of it code. Its debug information (the port's C files are compiled with it)
goes to a file beside it, which the program names for a debugger. The 60 MB of memory that starts as zero costs
nothing until it is used.

The program asks the system for the C library and its mathematical part only. The C++ library and the compiler's
support library are linked into it, so it runs on a system that has neither in 32 bits. No part of it asks for an
executable stack.

Everything before the game's main takes about 15 milliseconds. What a player waits for is link.py, before the
program starts. So link.py keeps, beside the program, what the program was made of (`start.json`): the compile
command, the options that shape it, and the size and time of the compilers, the linker and every file under `src/`,
`include/` and `port/`. A player's start (`--reuse --run`) that finds all of it the same starts the program at once;
link.py's own steps go on beside the game and print nothing. Any other option than the ones the one command gives
takes the long way, and `--relink` does so on request.

A start must never run a program made of something else, so each part is held to what cannot lie:

| What | How it is known |
| --- | --- |
| a file of the tree | its size, its change time, and the time the system itself noted the last change, which copying and unpacking cannot set; added and missing files count, texts for people (`.md`, `.txt`) do not |
| the compilers and the linker | the same, of the program behind the name, of every library it loads (a compiler's own code is in one) and of the host's 32-bit libraries and start-up objects |
| the program | the same; another file in its place is not started |
| the record itself | it is written last and in one step, when the program is on the disk, and deleted before anything is built |
| a file changed while the link ran | it is read before the first compile and looked at again after the last: the objects made from it are not kept, no record is written, and link.py says so |

The long way holds each object to the texts it was made of, never to a time ("link.py's options", `--reuse`).

### Variables shorter than their use

A function given the address of a 6-byte variable that writes 8 bytes there changes whatever lies behind it. No
compiler reports it when the function is in another file, and what lies behind a variable is each build's own
choice. `--reach` (`reach.py`, half a minute, clang only) looks for such places over the whole program: it compiles
each file to the compiler's text form, follows each address through fixed offsets, calls and pointers nothing
changes, and compares the last byte reached with the variable's size. It does not follow an offset worked out while
the game runs, a pointer read back from memory, a call through a pointer, or inline assembly, so an empty list is no
proof.

`reach_known.tsv` holds the 8 variables that are reached past their end and are no fault, each with its reason: the
next variables are meant and the program keeps them there, or the code that reads further does so only in a case
its caller never asks for. A variable the list lacks is named by the summary and fails the tests. When the source
corrects one, the summary says it is gone, and its row is to be deleted.

### One name, two meanings

A linker joins two files by a name alone. Two disagreements pass it without a word:

- **An inline function or a class table written differently in two files.** The linker keeps the first copy it
  meets. `bodies.tsv` lists each name whose copies do not hold the same; every unoptimised link of the port's
  compiler makes it.
- **A structure two files define differently under one name**, or a global one file declares larger than it is. A
  caller may then leave too little room for a result, or look for it in another place. `signatures.tsv` lists them,
  with `--reach`.

`names_known.tsv` holds the 8 that are known (7 functions with two bodies, one that is called with more room than
it needs), with why none is a fault. A new one is named by the summary: read both files, then correct the source or
add the row.

Among the port's own files the link takes no such chance. Two of one name in one folder, `x.c` and `x.cpp`, would be
built into one object, and of a function or global that two of them define the program would have the first only.
Either stops the link with a sentence that names both files.

### Names inside another object

The game's source names a global by its console address. Where one file defines a record there and another defines a
variable of its own inside it, the game has one piece of memory and a link would have two: the writer of the record
writes one, the reader of the name reads the other. link.py finds such names by the addresses in them and the sizes
in the objects (`inside.py`), and makes each one a place in the record, in the link's copies of the objects for Linux
and for Windows. After each link it asks the program whether every joined name is where it belongs.

An object is taken as one record that holds a name when no other object begins inside it and ends past it, and when
the game's code uses it at that place or further on; otherwise it is an array declared too long, and is left alone.
Constants are left alone too, since two copies serve as well as one. Start values must agree.

33 names lie in 4 records, 30 of them in the drawing's state. `inside_known.tsv` has them and the three objects that
are declared longer than they are, with why. A name that has to be joined and cannot be (a start value that
contradicts the record's, a table that may need its alignment) gets a line `CANNOT BE JOINED`, no program is linked,
and link.py ends with status 6. `--allow-apart` goes on all the same, and `--no-join` leaves every name apart, for a
comparison.

### Past a variable's end

The opposite: a file names a place before a variable or behind it, where the console's memory has the next one.
`past.py` reads every place the objects name and lists the ones outside their variable (`past.tsv`). There are none.
Optimised code may name such a place and never read it (a loop that counts from the end of its table), so the check
is left out with `--game-opt`, and of the port's C files, which are always optimised, it reads the start values only.

What no reading of the objects shows is an index or a pointer that is known only while the game plays. A program
built with the compiler's own checks (`--flag=-fsanitize=...` for the game's files, `--port-flag` for the port's)
finds those in a run; the ones it finds in the game are the console's own, except where "What the link needs next"
says otherwise.

### A campaign saved by another build

The game saves a campaign as its state lies in memory, 4 MB for one address, and reads it back the same way. The console
has one program for ever, so the addresses of its functions in that state stayed right. The port's program is another one
in each version and on each system, and Windows may put it in another place after each start of the PC. A machine that
joins a running game is sent the host's state in the same way.

So an address of the program's in the state has to be set again after a load, or never used. `saved_state.py SAVE
PROGRAM` lists the ones a save holds, by their names and the state's tables. `saved_known.tsv` has the 7 names there
are, each with its reason: the game sets five again after every load, and nothing reads the other two. A name the list
lacks ends it with status 1 (on Windows, where a program lies low in memory, it can be a small number that is like an
address). It needs a real save, so it is run by hand, after a change of the game's source that keeps a new address in
the state.

A save is taken only when the build's name, the state's address and the sum over its tables' sizes are the program's own
(`game_state_header_fits_build`). Otherwise the level begins from its start without a word. All three are the same on Linux
and Windows. A change that makes a table of the state larger would cost every player the campaign.

Tried so: campaigns saved by the port's programs of 22 and 24 December 2026, loaded on Linux and by the Windows program at
another place in memory, and the Windows program's saves of three levels loaded on Linux. The level stands at the save,
goes on, saves, goes back to that save and is left. (`port/README.md`, "Where the saves are", has the oldest save tried.)
A Windows program has also joined a Linux host's match while it went on.

### Alignment, stand-ins and lists

Every global keeps the alignment its object gives it. `alignment.tsv` lists the globals aligned to 16 bytes or more,
and any that lost its alignment in the link.

A name still missing in a program that is made all the same gets a stand-in in `image-run.elf`: a function that says
its name and its caller and ends the program with status 99, or a global of zeros in its declared size. With
`--run-through` a stand-in returns zero instead and the run goes on, so one run lists every missing function in the
order the game calls them.

`undefined.tsv` lists every name an image lacks, by group: a game name whose file does not compile, one that has
another signature, one without a source, a platform name, a runtime name, a compiler's helper. `platform-todo.tsv`
is the platform's part of it, without the names the port's own code calls only where there is one. Nothing fails for
such a name, and what the function is for does not happen, so the summary names each one that no file of the port gives.
`python3 -c "import ast; print(ast.get_docstring(ast.parse(open('port/link.py').read())))"`
prints the description of every file a link writes.

### The Windows image

`--windows` links the whole game as a Windows program after the Linux one, by the recipe in `port/README.md` ("What
a Windows build of the port needs"). It takes the lists and commands from their owners (`port/probe.py`,
`port/runtime/test.py`) and keeps none of its own:

- the game's files are compiled for clang's Windows target, with the same flags and the same generated units;
- the port's files are compiled for Windows, over the runtime's stand-in headers where they want a header Windows
  lacks;
- the start is the port's own, and the import libraries are made from the export lists of a folder of 32-bit DLLs;
- one program is linked for each C library the folder has.

A name that one of the port's own files uses and an image lacks fails the step, each on a line of its own (status 4),
as a function of the game's does ("A program with a function missing"); `--allow-missing` goes on. A port file that
does not compile, for Linux or for Windows, fails its link too (status 3), named with the compiler's first error;
`--allow-left-out` goes on without it.

**Both programs are held against each other at every such link** (`two_programs_test.py`, a few seconds), because one
line of the game's source may not become the same in both, and then a network game between the two systems drifts
apart, which no run says. Two things are looked for:

- a call of one C library function for Linux and of another for Windows: the two may round differently. A flag in
  `port/probe.py` or a name in compat's headers mends it;
- two calls made the other way round, as in `memcpy(a(), b(), size)`: which of the two comes first depends on whether the
  compiler knows the function around them. Written as two lines it is the same everywhere. An optimised build moves
  its code about, so only a plain one is looked at for this.

Such a function is named, and the output ends with `NOT THE SAME GAME ON BOTH SYSTEMS`. The link does not fail for it,
since each program is good by itself.

`--windows-run SECONDS` runs the first image under Wine, in a prefix that needs no update. link.py starts no
`wineboot` and never stops a Wine process: the program ends itself at the time limit. `--windows-desktop` gives it a
desktop of Wine's own that shows nothing anywhere. Settings that name a host path reach the program as paths on
Wine's drive Z:. The run's files are in `windows/`, in the Linux run's form.

## Linux names (the bridge)

`--compiler gcc`, and clang with `--target linux`, build the game with the host's own C++ conventions. These links
are for measuring: they show what the source takes from Microsoft's compiler. They cannot play the game, and the
player's build does not use them.

In such a link the game asks for `_Z18bink_close_decoderPv` and the port defines `?bink_close_decoder@@YGXPAX@Z`. link.py
writes a jump from one name to the other when a unit compiled with the link's own compiler shows that both sides
agree on the calling convention and the bytes of the arguments (`linux-names.tsv` has every name, with what was
found). It bridges members, constructors, data and tables of virtual functions the same way, and the other way round
for the names the port's own code uses. `member_tables.cpp` takes the place of two objects whose tables the game
builds by hand. `game_runtime.c` has 11 more functions for these links (`operator new` and `delete`, the guards of
static objects, 64-bit division). `--no-linux-names` and `--no-member-tables` leave these out.

Where such a link ends:

- clang's Linux target compiles 1,829 of the 1,833 files. Five compile-time size checks in the source fail (a pointer
  to a member function is 8 bytes there and 4 in Microsoft's layout), and 28 names of those four files are missing.
- Past them, a class with a virtual destructor has one slot more than in Microsoft's layout, and the source has
  classes that name such slots by number. A build that plays the game would need these declarations changed, class
  by class.
- GCC reads 337 files. The others hold Microsoft's inline assembly. GCC's objects get `-fcheck-new -fno-rtti
  -fno-exceptions -fno-stack-protector`; `--gcc-probe-flags` leaves them out.

## Running it from link.py

`--run SECONDS` links the program and runs it for that long, with its drives in a fresh folder that is emptied
afterwards. It is the port makers' way to run: a player's program is started by the one command or by hand.

    python3 port/link.py --compiler clang --tag try --run 60 --frame 200     # HALO2_PORT_DRIVE_D names the data

- **The drives.** `--port-root DIR` names the folder of the console's drives and `--keep-run-files` leaves in it what
  the run wrote; with both, the next run goes on from there, the Windows program's run too. A `HALO2_PORT_DRIVE_X`
  folder of your own is used as it is and never deleted. One folder serves one run at a time.
- **A gamepad.** `--press start-button@20,a-button@40/3` presses each button at its second, for its hold. The names
  are the game's: `a-button`, `b-button`, `x-button`, `y-button`, `black-button`, `white-button`, `left-trigger`,
  `right-trigger`, `dpad-up`, `dpad-down`, `dpad-left`, `dpad-right`, `start-button`, `back-button`, `left-thumb`,
  `right-thumb`. `--pad-script FILE` takes the runtime's own script format, with sticks and conditions
  (`port/runtime/README.md`). `port/play/` drives whole runs so.
- **Pictures.** `--frame N` has the graphics device write presented frame N, or the newest without N; `run.txt` says how
  many of its pixels are lit and how many colours it has. The file is deleted unless `--keep-run-files` is given. No
  picture of a game frame belongs in the repository.
- **Samples.** `--sample SECONDS` stops the run for a moment each time and reads where every thread is and by which
  calls, the game's script threads, the game time and the values `--watch` and `--watch-file` name. The run's sound
  stops with the run, so a line that sound was skipped or ran dry (`sound: NAME output: N underruns, M frames dropped`)
  comes, in a sampled or driven run, from these stops and not from the port. A Windows run is read without being
  stopped. `--sample-command` and `--sample-module` call a program or a Python file of yours after each sample, so a
  driver can play by what it reads (`port/play/`).
- **Files opened.** `--trace-files` lists what the run opened on each drive.
- **The network.** A run with no window is off it (`PORT_ONLINE_ADDRESS=off`): runs side by side would take the game's
  ports from each other, and a test has nothing to send. Any setting of the network's (`port/online/README.md`) lets it
  on, and a game in a window is on it.

The run ends at its time limit through `exit`, as at Ctrl+C: the sound and the graphics are closed, then `run.txt` and
the lists are written. A second Ctrl+C ends the program at once. The limit goes by a clock nobody sets, so a PC whose
time is put right while the game plays goes on.

One link.py at a time works in a tag's folder. A second one is told so and stops with status 1, until the first and the
game it started have ended; another `--tag` has a folder of its own.

| Exit status of link.py | What it means |
| --- | --- |
| 0 | the link was made |
| 1 | a needed tool is missing, an option cannot be used so, or another link.py is at work in the tag's folder; it stopped before building |
| 2 | an option link.py does not know |
| 3 | a port file does not compile and is left out of a link |
| 4 | a program lacks a function or variable that the game can come to, or that one of the port's files uses |
| 6 | a name inside a record cannot be joined to it |
| 130 | ended with Ctrl+C, after the report |

The program itself ends with 5 at a time limit and 99 when a stand-in or a fault stopped it. On Windows a crash ends
with 3, after its report.

### Reading a run

`build/port/TAG/run.txt`, and `windows/run.txt` for the Windows run, are rows separated by tabs, the kind first. How a
run ended is one row in either:

    ended<TAB>KIND<TAB>NOTE

KIND is `fault`, `missing function`, `signal`, `time limit`, `interrupt` or `exit`; in the Windows file also `no status`.
The other rows:

| Row | What it holds |
| --- | --- |
| `missing` | the first function the program lacks: its group, name and caller |
| `signal`, `stack`, `frame` | a fault's place, the code addresses on its stack, its callers |
| `overflow`, `stack limit` | the runtime's line for a stack overflow; `--stack-limit`'s size |
| `thread`, `threads` | each thread's place at the end; how many there were, whose, and with which signals blocked |
| `end`, `interrupt` | how the end through `exit` went; a Ctrl+C that came as the run ended by itself |
| `progress` | the frames, draws, sound moves and other counters the run reached |
| `drives`, `deleted` | what the run left on each drive, and what was deleted after it |
| `data`, `pad`, `stand-in` | the lines on the game's data; each scripted press with its second; the stand-ins asked for |
| `status`, `crash`, `desktop` | the Windows file only: the program's status, its crash report, the desktop it ran on |

| File beside it | What it holds |
| --- | --- |
| `summary.txt` | the report printed at the end |
| `run.log` | the last 20,000 characters of each stream; a longer one is whole in `run-stdout.txt` or `run-stderr.txt` |
| `progress.tsv` | the counters by the second |
| `samples.tsv`, `scripts.tsv`, `script-bodies.txt` | the samples: the threads, the script threads, the scripts' bodies |
| `watch.tsv`, `watch-added.tsv` | the watched values, a row each time one changes; those added while the run went |
| `files.tsv` | the files opened, by drive |

A fault's report names the faulting place, what it read or wrote, and the callers. For an aligned move at an address
that is not aligned it names the variable; for a stack overflow it says so.

### Where the run stops

With the game's data the program goes from the title through the menus into the campaign and split-screen games and on
until it is ended; no stand-in and no missing function is met. `port/play/README.md` says how far each level has been
played.

Texts in other folders name some earlier stops by number. All of them are answered: stop 8 was the physics solver's
work block (`g_484b38`, made at start-up by the game source), stop 9 the start-up values of the physics library, now
read from the player's executable, stops 10 to 12 globals and tables the source now declares as they are, and stop 13 a
picture the graphics backend wrote back over memory the game had handed on.

### Stand-ins a run asks for

`--stand-in NAME` gives a global that nothing in the source sets a value before the game's main runs. The names come from
`stand_ins.cpp`, which offers none now. A script that still names `g_484b38` is told that the game fills it itself, and
the option is left out. A new one is a block in that file: the global, the value, and a line that says so in the run.

## The settings

A setting is an environment variable the program reads as it starts. These are the ones a player uses and the ones the
files of this folder read. `port/README.md` ("Switches") lists every setting of every folder, the devices' measuring
switches among them.

| Setting | What it does | Without it |
| --- | --- | --- |
| `HALO2_PORT_DRIVE_D` | the folder that holds the game's `maps`, with `default.xbe` and the films' folder `bink` beside it; read only. `ask`, `ask:NAME` or the name of a disc image: "The first start" | the folder `d` among the drives, which is empty until an image was copied there |
| `HALO2_PORT_DRIVE_<LETTER>` | the host folder of another console drive | a folder under the drives' root |
| `HALO2_PORT_ROOT` | the folder of the console's writable drives; two games at once need one each | `~/.local/share/halo2-port`; `%LOCALAPPDATA%\halo2-port` |
| `HALO2_PORT_XBE` | the game's executable | `default.xbe` beside `maps` |
| `HALO2_PORT_WINDOW` | `1`: the game in a window, with the keyboard and mouse as a gamepad (`port/window/README.md` has the window's others) | no window |
| `HALO2_PORT_GRAPHICS` | `vulkan`: draws on the graphics card | the processor draws, much slower |
| `HALO2_PORT_SOUND_OUTPUT` | `auto`, `pulse`, `alsa`, or `windows` on Windows | silent |
| `HALO2_PORT_SOUND_QUEUE_MS` | how much sound is made ahead, for a busy machine | the output's own |
| `HALO2_PORT_LANGUAGE` | the console's language, 1 to 9 (`port/runtime/README.md`, "Settings", has the console's others) | the system's |
| `HALO2_PORT_VIDEO_STANDARD` | `3`: the 50 Hz standard | 60 Hz |
| `HALO2_PORT_GAMEPADS` | `0`: no gamepad of the host's is used | they are; `0` in a run with a scripted gamepad |
| `HALO2_PORT_GAMEPAD_SCRIPT` | a file of timed presses; `--press` and `--pad-script` set it | none |
| `HALO2_PORT_LINK_PAD` | the presses for `pad.c`, where the runtime has no scripted gamepad; set by `--press` | none |
| `HALO2_PORT_DATA_CHECK` | anything: looks at the data's folder and ends, status 1 or 0 | the game starts |
| `HALO2_PORT_DATA_SAID` | anything, on Windows: the data's lines were shown already, so no message window; `play.cmd` sets it | a message window for the first line |
| `HALO2_PORT_FRAME_FILE`, `HALO2_PORT_FRAME_NUMBER` | a presented frame is written to that file: the newest, or frame N; `--frame` sets them | none |
| `HALO2_PORT_FAULT_STACK` | `0`: no signal stack for the threads (Linux) | each has one |
| `HALO2_PORT_WINDOWS_SECONDS` | the Windows program ends itself after this long, status 5; `--windows-run` sets it | no limit |
| `HALO2_PORT_WINDOWS_PLACES_FILE` | while that file is there, the Windows program writes where its threads are; `--sample` sets it | none |
| `HALO2_PORT_WINDOWS_STACK_WORDS` | how many stack words such a list and a crash report give | 256 |

### link.py's options

`python3 port/link.py --help` explains each. By what they are for:

| For | Options |
| --- | --- |
| what is built | `--tag`, `--files`, `--jobs`, `--reuse`, `--relink`, `--short`, `--check-tools`, `--no-online-native` (and `--online-native`, the default) |
| the compiler | `--compiler`, `--target`, `--std`, `--cc`, `--host-headers`, `--ms-native`, `--game-build`, `--no-game-build`, `--define`, `--flag`, `--port-flags`, `--gcc-probe-flags` |
| speed | `--game-opt`, `--port-opt`, `--port-flag`, `--host-fp` |
| the lists | `--compare`, `--loops`, `--no-loops`, `--reach`, `--no-types`, `--count-calls` |
| what a link does about a fault | `--allow-left-out`, `--allow-missing`, `--allow-apart` |
| leaving a step out, to measure it | `--no-host-link`, `--no-keep-inline`, `--no-linux-names`, `--no-member-tables`, `--no-rename`, `--no-join`, `--no-global-stand-ins` |
| a scratch form of a port file | `--source PORTFILE=FILE`, `--windows-source PORTFILE=FILE` |
| a run | `--run`, `--run-through`, `--fake-objects`, `--stand-in`, `--port-root`, `--keep-run-files`, `--stack-words`, `--stack-limit`, `--trace-files`, `--frame` |
| its gamepad | `--press`, `--pad-script` |
| its samples | `--sample`, `--sample-chains`, `--sample-command`, `--sample-module`, `--watch`, `--watch-file`, `--script-body`, `--script-depth` |
| Windows | `--windows`, `--windows-library`, `--windows-dlls`, `--windows-run`, `--windows-desktop` |

`--reuse` keeps every object whose source, headers, compilers and command are what they were, and what was read in each
unchanged file. It compares the texts: a file with an old date and another text is compiled, and one with a new date and
the same text is not. A tag can begin from a copy of another tag's `obj/`.

## The tests

Run from the repository's root. None opens a window, and none but the one that says so needs the game's data: every disc
image and every game file in the others is made up by the test itself.

| Test | What it holds | Time |
| --- | --- | --- |
| `python3 port/link/start_test.py` | the program's start and end: every way a run ends, two ends at once, threads' stacks, the scripted gamepad | seconds |
| `python3 port/link/first_start_test.py` | the search for the player's copy: whole, wrong and damaged images, every way to answer, on Linux and under Wine | 15 seconds |
| `python3 port/link/player_folder_test.py` | the folder a player gets, by parts that can also be named and run side by side: `folders`, what is in it and what must not be; `linux` and `windows`, both start files from the double click to the game (Windows's under Wine; `--no-wine`); `shells`, `play.sh` in each shell with its settings and its log; `pc`, the check on 50 made-up PCs that each lack something; `other`, a click on the menu's entry on a system of another family. The last two need `bwrap`, and `other` flatpak's GNOME or KDE platform with its 32-bit part; without them they are left out and say so | 1 minute |
| `python3 port/link/player_folder_test.py game --program FILE --data COPY` | the game itself on such PCs, each library missing in its turn, and from the menu on the other system. The one test here that needs the game's files; `--xbe FILE` where the executable is not in COPY, `--only NAME,NAME` for some | 1 minute each |
| `python3 port/link/whole_test.py` | what a program comes to, whose definition is kept, and link.py on a made-up game with and without a hole, with and without the network, and two that are another game on each system | 1 minute |
| `python3 port/link/same_objects_test.py` | that a change leaves every game object as it was, against the last commit ("A change that must change nothing") | seconds; 2 minutes when a header that every file reads is another one |
| `python3 port/link/link_test.py` | link.py and every file here, with the port's compiler | 2 to 5 minutes |
| `python3 port/link/link_test.py --target linux` | the same in a clang link with Linux names | 2 to 3 minutes |
| `python3 port/link/link_test.py --compiler gcc` | the same with GCC | 2 minutes |
| `python3 port/link/library_windows_test.py` | the library's tests as Windows programs under Wine, for both C libraries | 1 minute |
| `python3 port/link/saved_state_test.py` | the look at a saved campaign, on made-up saves of made-up programs for both systems | a second |
| `python3 port/link/two_programs_test.py --tag TAG` | that the Linux and the Windows program ask the same functions, in the same order, read from the objects of a link made with `--windows` | seconds |

two_programs_test.py is what every link with `--windows` asks by itself ("The Windows image"), for a link that is there
already. `--plant-only` tests the check itself and needs no link.

link_test.py compiles small files as the game's are compiled, links them with link.py's own steps, runs them and looks at
what comes out. Its description at the top of the file says what each check does. By subject:

| Subject | Checks |
| --- | --- |
| calls and stand-ins | `through`, `stop`, `globals`, `objects`, `standin`, `standown`, `runtime` |
| faults and their reports | `fault`, `chain`, `overflow`, `runline`, `traps`, `abort`, `threadstack`, `stacklimit` |
| the end of a run | `exit`, `time`, `timeend`, `signalend`, `stopped`, `cleanup`, `output` |
| names and records | `names`, `bridge`, `members`, `replaced`, `symbols`, `worklist`, `alignment`, `inside`, `past`, `reach`, `gamereach`, `loops` |
| what is built, and with what | `reuse`, `refused`, `sources`, `source`, `leftout`, `portopt`, `nopic`, `hostfp`, `ownlibs`, `splitdebug`, `tools` |
| the player's start | `early`, `data`, `windata`, `player` |
| runs that are read | `sample`, `samplemod`, `chains`, `watchadd`, `bodies`, `progress`, `files`, `pad`, `settings`, `network` |
| the Windows step | `windows`, `winwork`, `windrives`, `winsample`, `winplaces`, `winnames` |

`gamereach` reads every game file (about a minute; `--no-game-reach` leaves it out) and fails on a new variable that is
shorter than its use, or a new name two files disagree about. `windata` and `library_windows_test.py` need Wine in a
prefix that is up to date; without it `windata` says that it was left out. `library_windows_test.py --build-only` runs
nothing.

### A change that must change nothing

The game's source is held to the console's program function by function. The port may change it only where the program
would not run or would answer differently, and then under `GAME_BUILD`, which the checker leaves undefined. Such a line
has to be nothing in the matching build, and a comment or a header of the port's nothing in either.
`same_objects_test.py` shows it without the console's compiler:

    python3 port/link/same_objects_test.py                            # the tree as it lies, against its last commit
    python3 port/link/same_objects_test.py --from COMMIT --to COMMIT  # two commits; a folder will do for either

It finds the game files that read a changed text, compiles each from both trees with that tree's own command, and
compares the objects: each function's code, each variable's start value, where every address in them leads, and their
order. Lines may move. In the matching build every object must be the same, or the test fails and names the functions.
In the game build it lists the functions the change reaches, which is what a mend is for; `--game-too` holds that build
to the same rule. Each time it first tries itself on a made-up game with 17 changes, harmless ones and others, each of
which it has to tell rightly.

The compiler is the port's, and the proof is the console's (`tools/check.py`). "The same" is a good sign. A difference is a
fault in a change of the kind above. In one that only writes the code another way (a `volatile` or a block of assembly
taken out, a helper split) it is a question: of one such change, in which every function still matched, this test called
21 of 42 objects other ones.

### More than the tests

A change of the link is held to more than the tests: the link with `--windows --reach --loops` must end with status 0
and no new row in a list, a run with the game's data must light every pixel of frame 200 (`--run 150 --frame 200`), and
the numbers are compared with `--compare TAG` of the link before the change. How many frames a run makes follows the
machine's load more than it follows the program, so two programs are compared only by runs in turn, on the same
machine, by processor time.

A checked program finds what the lists cannot. `--port-flag=-fsanitize=address,undefined` for the port's files, with
`--source` for a small handler in place of the compiler layer's file, writes down each fault and goes on;
`-Xclang -fsanitize=thread` does it for the threads. Two of the compiler's checks do not fit this program and are turned
off: `-fno-sanitize=function`, and `-fno-sanitize-address-globals-dead-stripping`, without which the linker keeps the
wrong one of two class tables.

## What the link needs next

1. **A Windows PC.** The Windows program has only run under Wine. The first run on a PC, by `check-pc.exe`, `play.cmd`
   and `by-hand.txt`, is the largest open question. A build inside the Windows Subsystem for Linux, by the Linux steps
   and `--windows-dlls`, is untried too.
2. **Speed** is in the port's graphics: with the processor drawing, the game's own code is a small part of a frame. What
   the link can give is in place (the optimised build, SSE2, code at a fixed address).
3. **`g_light_definition_storage`** (`src/render_lights_shadows_sky.cpp`), the light an object's own shadow is drawn with, is declared as 0xb8 bytes
   and read to 0xe4. The words read there today are never the ones the code looks for, so nothing shows. The game's
   source would declare it whole.
4. **Five size checks** in the game's source stop the Linux-named link: `include/session_lobby_screen.h` (two),
   `include/xbox_live_message_send_screen.h` (two) and `src/window_manager_events.cpp` (one). The player's build does not
   need them changed.
5. **The Windows program's time limit** (`HALO2_PORT_WINDOWS_SECONDS`) ends it without the exit functions, and its crash
   report takes the callers from the stack's words, not from the frames. Both are the runtime's start file's.
