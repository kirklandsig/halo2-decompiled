<!-- port/link: how to run port/link.py (the port's link and run check),
     its current numbers, and the work it ranks. -->

# The port's link

`port/link.py` compiles every game source file the probe accepts to an
object, adds the port's own code, links one 32-bit image with missing names
allowed, and lists what the image still lacks. With `--run` it also links a
runnable image, starts it on the host and reports the first missing
function the game calls, or, with `--run-through`, every missing function
in the order the game first calls them. Its lists rank the platform layer's
work and show the declaration questions the game source still has for a
non-Microsoft link. Nothing here is part of the console build, and nothing
here changes the game source.

## Building and running the port (a player's steps)

What a player needs to build the port from this repository and run it on
their own copy of the game. Round 357 (2026-12-23) took each step below word
for word from a fresh clone, on an x86-64 Ubuntu 24.04 host, with a home folder
of its own and a `PATH` that held only the programs of the packages named here
("A player's steps, from a fresh copy", below).

**What it takes**, on a 32-thread machine that other work kept busy (its load 61
to 104), with 8 files compiled at once:

| Step | Time | Disk space |
| --- | --- | --- |
| the source (`git clone --depth 1`) | 4 s here, a download of 13 MB | 64 MB |
| the check of the tools | 1 s | none |
| the first start with the one command: the build, then the game | half a minute to a minute to the window | 105 MB for the build |
| the game's drives (its cache, saves and settings) | | 60 to 130 MB after the menus, up to about 1 GB in play |
| each later start | about 10 s to the window | none |
| the folder for a Windows PC, after that | 2 minutes | 40 MB, and 6 MB in the folder |

So about 1.5 GB of free space is enough for all of it, beside the tools and your
copy of the game's data. On a machine with fewer threads the build takes longer.

What it gives today: the game in a window with its menus, its campaign
from the first level and its sound, played with a gamepad or with the
keyboard and mouse. Every game, a level of the campaign or one on a split
screen, needs the user's own copy of the disc's executable beside the data
(step 5 below).

**The short way**, once the tools of step 1 and the source of step 2 are
there, is one command, from a terminal of a desktop session, in the folder of
the source:

    python3 port/window/demo.py --data /path/to/copy --sound

`/path/to/copy` is the folder that holds your copy of the disc's `maps`
folder, with the disc's `default.xbe` beside `maps` (step 5). The command
checks that the host has the 32-bit libraries the window and the graphics card
need and says what to install when it has not, builds the game (optimised, as
step 4 does), opens the window, says in the terminal what is wrong with the
copy of the data when something is, and keeps the player's saves for the next
start (`port/window/README.md`, "One command: the game in a window", has its
options and the keys). It prints much on the way; what a player needs is the
line "the window is open", the controls and the first steps in the game above
it, and, at the very end, how the run ended. The game runs until you end it:
from the main menu, which has no line for that, by closing its window, or with
Ctrl+C in the terminal.

The steps below are the same by hand. **Take one way or the other**: the one
command keeps its build in `build/port/window-demo` and the steps by hand theirs
in `build/port/play`, 105 MB and a whole build each. With `--tag play` after it
the one command goes on with the build of the steps by hand. To be rid of
everything, delete the source's folder, and `~/.local/share/halo2-port`, where
the program started by hand keeps its drives (your saves are there; those of the
one command are in `build/port/window-drives`).

### On Linux

1. **Tools** (the Debian and Ubuntu packages; clang 18, LLVM 18, GNU
   binutils 2.42, GCC 13 and Python 3.12 were used):

       sudo apt install python3 clang lld llvm binutils g++-multilib

   `g++-multilib` brings GCC and the host's 32-bit C and C++ libraries:
   the port is a 32-bit program, as the console's game is, and link.py
   finds those libraries through `g++ -m32`. `llvm` is needed, not only
   for readable lists: the port's compiler gives the game's functions
   Microsoft's names, and link.py finds the inline-only functions it must
   keep by their demangled names (`llvm-undname`); in the first check,
   without it, none of the 63 was kept and the program stopped at once,
   at the first of them (link.py now stops before building, naming it).
   Optional: `strace` (`--trace-files`). To play, the 32-bit libraries of
   the window, the graphics card (one of Nvidia's needs its driver's own
   32-bit package in place of `mesa-vulkan-drivers`) and the sound:

       sudo dpkg --add-architecture i386 && sudo apt update
       sudo apt install libsdl2-2.0-0:i386 libvulkan1:i386 mesa-vulkan-drivers:i386 libpulse0:i386
       sudo apt install libavcodec60:i386      # the game's music; without it the menus are silent

   The last one is a command of its own because its number goes with the
   system, and a name the system does not have makes `apt` install nothing:
   `libavcodec58:i386` on Ubuntu 22.04, 59 on Debian 12, 60 on Ubuntu 24.04
   and Mint 22, 61 on Debian 13, 62 on Ubuntu 26.04 (lane 1's list, round 278;
   `port/sound/README.md`, "The game's music", has Fedora, openSUSE and Arch
   too). The game's log names the package when none is there.

   The C++ library and the compiler's support library are not in the list: the
   program holds what it uses of them ("The program's size and its start",
   below), so it runs on a system that has neither in 32 bits.

2. **The source:**

       git clone --depth 1 https://github.com/kirklandsig/halo2-decompiled.git
       cd halo2-decompiled

   `--depth 1` leaves out the history, which the build does not need: 64 MB in
   place of 196. Without `git` (`sudo apt install git`) the page's own download
   as a ZIP file has the same files. For a later version run `git pull` there (with
   no `--depth`: git refuses that one), then the one command again, which compiles
   what changed.

3. **Check the tools** (it builds nothing and makes no folder):

       python3 port/link.py --compiler clang --check-tools

   Each tool is listed with where it was found, or `MISSING`; the last
   line says whether anything needed is missing (status 1 then). Every
   build makes the same check first and, when a tool is missing, stops
   with one line for each, naming its package, before it builds anything.

4. **Build** (every game file, 1,830, and the port's own code; 78 s here
   with 8 files at once, about 6 minutes of one processor's time in all; `--jobs`
   sets how many, default 8: the number of the processor's threads is best, with
   about 150 MB of memory for each):

       python3 port/link.py --compiler clang --tag play --jobs 8 \
           --game-opt 2 --port-opt 3

   The two options build the game's files and the port's own optimised.
   Without `--game-opt 2` the game's own code takes about half as long
   again for each frame ("What the optimised game is worth", below);
   without `--port-opt 3` the port's drawing is slower. The program is
   `build/port/play/image-run.elf` (7 MB; about 11 MB without
   `--game-opt 2`). The file beside it, `image-run.elf.debug`, is for
   a debugger: the program does not need it ("The program's size and its
   start", below). The last lines printed say what was built: on main
   every file compiles, and the undefined names are only the host's
   library functions the program loads at its start ("named by the game's
   objects: 0").

5. **The game's data**: a folder that holds the user's own copy of the
   disc's `maps` folder, whole (its map files and its `fonts` folder). It
   is never part of this repository, and the port only reads it. The
   program looks at the folder when it starts and says in a line each
   what is wrong with it ("What the program says of the game's data",
   below): a file that is missing, or one a copy left half done. Every
   game also needs the physics library's start-up values, which
   the port reads from the user's own copy of the disc's executable
   (`port/library/README.md`, "Physics start-up"): `default.xbe` in the
   same folder, beside `maps`, or the file `HALO2_PORT_XBE` names.
   Without it the program prints one line, "Physics library start-up
   values were not found. Set HALO2_PORT_XBE.", the menus play as they
   do with it, and the game stops as a level begins, the campaign's or
   one on a split screen.

6. **Run** it, from any folder, in a terminal of a desktop session:

       HALO2_PORT_DRIVE_D=/path/to/copy HALO2_PORT_WINDOW=1 \
           HALO2_PORT_GRAPHICS=vulkan HALO2_PORT_SOUND_OUTPUT=auto \
           build/port/play/image-run.elf

   A level of the campaign begins with an opening scene. A (the space bar,
   Enter or the gamepad's A) skips it, start (Escape) does not, and only once
   the game has copied the next level to its cache drive. Lane 1 measured 47 s to
   3.5 minutes for that at the first start; later starts have the copy already.

   Ctrl+C ends it (since round 331 through `exit`, so the sound device
   closes, the frame writer writes its last frame and the Vulkan backend
   stops first; a second Ctrl+C ends it at once). The game's writable
   drives (its cache partitions, saved games and settings: about 1.5 GB
   nominal, sparse) go to
   `~/.local/share/halo2-port` (`HALO2_PORT_ROOT` names another folder).
   Settings for a run:

   | Setting | What it does |
   | --- | --- |
   | `HALO2_PORT_WINDOW=1` | the game in a window, with the keyboard and mouse as a gamepad (`port/window/README.md`; it needs the 32-bit window library, `libsdl2-2.0-0:i386`); without it nothing is shown and only a gamepad plays |
   | `HALO2_PORT_GRAPHICS=vulkan` | draws with the host's graphics card (Vulkan); without it the port draws in software, much slower (a second or more for a frame of the menus) |
   | `HALO2_PORT_SOUND_OUTPUT=auto` | plays the sound through the host's sound server (silent by default; `port/sound/README.md`); on a busy machine a longer queue (`HALO2_PORT_SOUND_QUEUE_MS`, the same README) keeps the sound whole |
   | `HALO2_PORT_FRAME_FILE=FILE` | writes the newest frame to FILE (a bitmap picture), at most once a second; `HALO2_PORT_FRAME_NUMBER=N` writes frame N only |
   | `HALO2_PORT_GAMEPAD_SCRIPT=FILE` | a scripted gamepad (`port/play/scripts/`, `port/runtime/README.md`) |
   | `HALO2_PORT_LANGUAGE`, `HALO2_PORT_VIDEO_STANDARD` and the others | the console's settings (`port/runtime/README.md`, "Settings") |

   `port/play/` drives whole runs through the menus.

### On Windows

The Windows program is built on Linux, from the same tree, by the same
command with `--windows`, and then copied to the Windows PC.

**The short way**, with the tools of step 1 below:

    python3 port/window/demo.py --windows-folder DIR --sound

builds the program (optimised) and puts it in DIR with a start file,
`play.cmd`, and
a page on how to play. Copy DIR to the PC and start `check-pc.exe` there
first, with a double click: it says in half a minute what the PC lacks and
leaves the same in `pc-check.txt` (`port/runtime/README.md`). Then drag the
folder that holds the game's `maps` folder onto `play.cmd`
(`port/window/README.md`, "On a Windows PC"). `by-hand.txt` lists what to
look at by eye. The check and that list are in every DIR (since round 352);
when they cannot be made, `demo.py` says so and ends with status 1, and the
game's own files are there. Four things a player meets there:

- **The way out.** In a game, Escape and the last line of the menu that opens,
  then the way back to the main menu; that menu has no line that ends the
  program, so the game's own window is closed there. The text window belongs to
  the game: closed first, it ends the game at once.
- **The opening scene** of a campaign level is skipped with the space bar or
  Enter (A), not with Escape (start), and only once the next level is in the
  game's cache: 47 s to 3.5 minutes at the first start, at once later (round
  356). The guide says so, and `port/window/demo.py` prints it under the controls.
- **The executable.** Every game needs `default.xbe` beside `maps`, one on a
  split screen as well as the campaign.
- **The music** needs the decoder that comes with Windows
  (`port/sound/README.md`). The editions sold without the media player, with an N
  in their name, lack it, and `play.cmd` says after the game what to add.
- **After a fault**, `log.txt` holds what the game said and `log-before.txt` what
  the game before it said, since a player starts the game again first and looks
  for the reason afterwards. `play.cmd` gives the reason when the log or the
  status has one. A line that says a fixed place "was taken as it started" is
  none: the game started again by itself and got it.

The steps by hand:

1. **Tools**, besides the Linux ones above: `lld-link` (package `lld`),
   `llvm-readobj` and `llvm-dlltool` (package `llvm`), and a folder of
   32-bit Windows DLLs whose export lists make the import libraries:
   Wine's (`sudo apt install libwine:i386`, after the `dpkg
   --add-architecture i386` above; only the files' export tables are
   read, and Wine is not run), or a copy of those DLLs from a Windows PC's
   `C:\Windows\SysWOW64` (`msvcrt.dll`, `ucrtbase.dll`, `ntdll.dll`,
   `kernel32.dll`, `winmm.dll`, `ws2_32.dll`), named with
   `--windows-dlls DIR`.

       python3 port/link.py --compiler clang --windows --check-tools

2. **Build** (the Linux program as in step 4, then the Windows one, about
   the same time again):

       python3 port/link.py --compiler clang --tag play --windows --jobs 8 \
           --game-opt 2 --port-opt 3

   The programs are `build/port/play/windows/image-msvcrt.exe` (5.4 MB)
   and `image-ucrtbase.exe`: the same game against either C library of
   Windows (9.1 MB each without `--game-opt 2`). Round 346 ran the first
   under Wine with the game's data and Vulkan: 210 frames in 40 s on a
   busy machine, the title's picture with every pixel lit. Each imports only that library, `kernel32.dll`,
   `ntdll.dll` and `winmm.dll`. If the step ends with "failed: 1 port
   file is left out of the Windows link: FILE (...)" and no program (exit
   status 3), a file of the port does not compile for Windows yet: the
   line names it and the compiler's first error. `--allow-left-out` builds
   the programs without that file, and they then lack what it does ("A
   port file left out fails its link", below).

3. **Run** on Windows, in a command prompt in the folder the program was
   copied to:

       set HALO2_PORT_DRIVE_D=C:\path\to\copy
       set HALO2_PORT_WINDOW=1
       set HALO2_PORT_GRAPHICS=vulkan
       set HALO2_PORT_SOUND_OUTPUT=windows
       image-msvcrt.exe

   The writable drives go to `%LOCALAPPDATA%\halo2-port`
   (`HALO2_PORT_ROOT` names another folder). The settings are Linux's
   (Vulkan through the graphics driver's own `vulkan-1.dll`); closing the
   window or Ctrl+C ends it.
   The disc's executable is found as on Linux (step 5 there):
   `default.xbe` in the data folder, or `set HALO2_PORT_XBE=C:\path\to\file`;
   the Windows program prints the same line without it (round 324: the
   loader's file has a Windows form, and its tests pass as Windows
   programs, "The start-up loader on Windows" below).

Not checked on Windows: this host has none. Images built by the same
recipe have run under Wine with the game's data, step for step with the
Linux build (port/README.md, "Linking"; "The Windows image", below). On
a Windows PC the Windows Subsystem for Linux (an Ubuntu inside it)
should build it with the Linux steps, with `--windows-dlls` naming
the Windows folder of 32-bit DLLs as that Ubuntu sees it; that was not
checked either. On the Linux host the Windows program can be tried
under Wine before it is copied (package `wine`, in a Wine prefix that is
up to date): `python3 port/link.py --compiler clang --tag play --windows
--windows-library msvcrt --windows-run 60` builds and runs it for 60 s
(with the steps' `HALO2_PORT_DRIVE_D`); `--windows-desktop` runs it on a
desktop of Wine's own with no display driver, so nothing shows even on a
host with a display ("The Windows image", below).

### What the program says of the game's data

The console's disc is always there and whole, so the game has no words
for a file that is not. Until round 346 the port had none either: with the
wrong folder, or with none, the program ran on with a black picture, and
the same with a copy of the data that lacks the main menu's map. Since
then `port/link/data_folder.c` looks at the folder once, before the game's
main, and writes one line on the standard error for each thing that is
wrong, with what to do, on both hosts. Lane 12 then read it with fresh
eyes and found cases with no word or with the wrong one; round 349 mended
them (the rows marked *):

| The folder | What the program says after "port link: game data:" |
| --- | --- |
| none named, and none in the drives' folder | none. Set HALO2_PORT_DRIVE_D to the folder that holds the maps folder of your own copy of the game. |
| not there, or a file | there is no folder FOLDER, or that it is a file, and the same advice |
| there, but for a quotation mark or a space at an end of the name * | which name has it, and that the folder is there without it |
| one the account may not open, or a `maps` or `fonts` folder so * | that the account has no right to read it |
| the `maps` folder itself, also one that lacks the menus' map * | FOLDER is the maps folder itself. Set HALO2_PORT_DRIVE_D to the folder it is in. |
| without a `maps` folder, or with a file of that name * | there is no maps folder in FOLDER, or that it is a file |
| no map file at all * | that there is none, and to copy the whole folder |
| `mainmenu.map`, `shared.map` or `single_player_shared.map` missing | which one, and what needs it |
| those three there and no level's map * | that the menus work and no game can start |
| maps of another build of the game * | how many (or which one), their build, and the build this program loads, in one line |
| a map file cut short, as by a copy that stopped | its name, how many of its bytes are there, and to copy it again |
| a map file of its full length with an empty end, as a copy that broke off leaves it * | its name, and to copy it again |
| a file of the same ending that is no map of this game, or whose header names a length, a type or a name no map has * | its name |
| the `fonts` folder missing, empty or a file *; without its table | that the game has no text without it |
| a font missing that a table names, or one that is not whole * | the font's name |
| files that come slowly * | how many were looked at in 20 s, and to keep the folder on the PC |

A map's build is the one its header names; the game loads only build
02.09.27.09809 (`version_is_compatible`), and shows a black picture for
another's with no word. A map file is cut short when it has fewer bytes
than its own header says. Its last 4 KB are read too: in each of the 30
maps of a whole copy the file ends with its tags, with at most 3 bytes of
0 at the end, so an end that is all 0 was never written. A hole in the
middle of a file with a good end is not found: only a comparison of the
whole file would find it. The fonts are the ones the folder's own tables
(`font_table*.txt`) name, each held to its version word. The whole look
reads about 6 KB of each map and takes 2 to 5 milliseconds for a whole copy of the
data. Past 20 s it ends and says so: a synced folder may fetch each file
whole when its first byte is read. Eight files (and eight fonts) are
named, then only counted; a hidden file is passed over. It changes
nothing: the game goes on as before, also with no data at all, as the
port's test runs do. A whole folder gets no line. Letters' case does not
matter, as in the runtime's drive mapping. A line is written whole however
long the folder's name (the Windows host layer cuts a printed line at
1 KB).

With `HALO2_PORT_DATA_CHECK=1` the program looks at the folder, writes its
lines and ends, with status 1 when there was one and 0 when there was
none; nothing of the game runs. `play.cmd` uses it (round 349): it says
what is wrong **before** it starts the game, waits for a key, and says it
again after the game. Before that a player who started from `play.cmd`
saw the lines only once the game had ended.

On Linux a player may have started the game from the file manager, with no
terminal to read a line in. There the first line comes in a message window as
well, by the runtime's call for a line the player must see
(`port/runtime/host_player.h`, lane 12's round 311), and all of them are in the
game's log, whose place the window names. One window, for the first thing
wrong: that is the one to mend first. A program linked without the runtime's
file writes its lines as before (round 355).

The program started by hand writes the lines in its own terminal. Under
link.py, and so under `port/window/demo.py`, the program's standard error
goes to a log; since round 347 link.py prints these lines as they come,
for the Linux program and for the Windows one, and `demo.py` says them
again after the run. `demo.py --data` itself refuses, before it builds
anything, a folder that is none, may not be opened, is the maps folder
itself or has none in it, each with its reason and with `--data` in the
advice (round 349; it also takes a folder named `MAPS`, which it refused
before). The lines are UTF-8, a folder's name in them too, and a Windows
console reads what a program or a file gives it in the PC's own code
page, so a name with letters outside plain ASCII came out as other signs.
Since round 348 `play.cmd` has the console read UTF-8 where it shows them,
and gives it its own page back after them.
link.py's report has the lines too: in the summary ("the game's data:
...") and as `data` rows in `run.txt` and `windows/run.txt`.
`link_test.py`'s `data` check covers each row with files it makes up (50
folders), and that the lines are printed while a run goes, and holds the
build, the largest sizes and the versions to the game's source; its
`windata` check does it again with a Windows program under Wine, and runs
the start file with that program in the game's place; its `player` check
holds `demo.py`, the start file it writes, link.py and the program to the
same words, the start file to the change of page around the lines and to
its order, and `demo.py` to its refusals.

**Folders with other letters (round 348).** The Windows program was run
from a data folder and a drives folder with Cyrillic names, under Wine
with a UTF-8 locale: 45 s from empty drives (250 frames), 25 s on the
drives it left (215), and the Linux program 25 s on the same drives
(211), at a load of 87 to 97; all three went to their time limit.
`play.cmd` was run by Wine's command interpreter the same way, with a
console in code page 866 and a data folder without its fonts: before, the
line on the fonts was in UTF-8 and the interpreter's own lines in 866;
now every line is UTF-8, both folders' names whole, and the console is in
866 again after it. (Wine 10.0's interpreter adds a letter to a full path
that ends in a Cyrillic letter, and then says there is no maps folder; a
folder whose name ends in a plain letter or a digit works. That is
Wine's, not the start file's. Not checked on Windows itself.)

### A player's steps, from a fresh copy

**Round 357 (2026-12-23)** took every command of the guide above as it stands, in
its order, in a fresh clone of the repository with that round's files over it, as
someone who has never seen the project: a home folder of its own, no setting in
the environment, a `PATH` with only the packages' programs. The window library
drew on its driver that shows nothing and the sound stayed off. The load was 61
to 104 on 32 threads.

| Step | Time | The source's folder after it | Result |
| --- | --- | --- | --- |
| `git clone` as the guide had it | 43 s | 196 MB | |
| `git clone --depth 1` | 3.4 s | 64 MB | the guide's command since |
| `--check-tools`, and with `--windows` | 0.7 s, 0.8 s | the same | every tool found, exit 0 |
| the build by hand (step 4) | 78 s | 169 MB | the program of 7 MB |
| the program by hand (step 6), 30 s | | 63 MB of drives in the home folder | the window opened, Vulkan drew, Ctrl+C ended it through `exit` |
| the one command, its first start | the window open after 84 s | 404 MB, 131 of them the drives | a second whole build |
| the one command again, nothing changed | the window open after 13 s; 15 to 29 s beside the game's own time | the same | now 8.4 s and 10 s, below |
| the Windows build by hand | 179 s | 557 MB | both programs, 6 MB each |
| `--windows-folder` | 110 s | 598 MB, and 7 MB in the folder | the five files; now 20 s with `--tag play` after the steps by hand |

What was wrong, missing or slower than it had to be, and mended in that round:

- The clone took the whole history: two thirds of the source's space and nearly
  all of its time, for nothing the build reads.
- Nothing said how long a step takes, or how much room it needs.
- The one command and the steps by hand each made a whole build of their own, for
  a reader who took the one after the other. The guide says to take one, and
  `--tag play` has the one command go on with the other's (its first start then
  compiles nothing).
- **The one command ended the game after an hour**, in the middle of play; only
  `port/window/README.md` said so. A player's game now goes on until the player
  ends it (`--seconds N` for a time of its own).
- The terminal gave the controls, but not what to press at the title, nor that
  the main menu has no way out but closing the window: only the Windows folder's
  page did. The one command prints both now.
- A start with nothing to build asked the compiler for 141 files' record places
  again before the game, and read every object's loops again after it. With
  `--reuse` both answers are kept while nothing they come from is another.
- The files alone, with no `.git` (the ZIP download), build the same program: 114 s
  with 6 files at once.

**Where a first start's time goes (round 358).** Every line of the one command
with its second, in a fresh copy, nothing shown and no sound, on 32 threads under
a load of 60 to 75. Each link was timed twice, alone; the rows are the 58 s
start's and the 28 s one's:

| Stretch | Before | Now |
| --- | --- | --- |
| the checks of the host and the data | 1 s | 1 s |
| the game's 1,830 files | 24 s, 8 at once | 12 s, one for each processor |
| the source text read for the names | 6 s with nothing else going on | in those 12 s, in a process of its own |
| the port's 83 files | 12 s, the last 6 on two large ones | in those 12 s and 4 more, the largest first |
| the units kept whole, the names, the records | 10 s | 9 s |
| the link, then the window | 3 s | 3 s |
| **to the window** | **58 and 66 s** | **28 and 31 s** |
| after the game's end, the list of the loops | 17 to 19 s | not made |
| a later start, to the window | 8.4 s (round 357) | 8.0 s |
| a first start on a quiet machine (load 8 and 13) | 48 s | 24 s |

With 8 files at once, as `port/link.py` does when nobody says otherwise, the new
link takes 52 s to the window. Two pools that share one count of compiles need a
queue: with a plain semaphore the thread that ended a compile took the room again
before a waiting one woke, so the port's files still came after all of the
game's (`Compiles`; round 357 tried that and gained 1 to 2 s).

What the terminal shows meanwhile: how many files are compiled and for how many
seconds, a line when only the names and the link are left, and one when the
program starts. The lines between are for the port's makers and up to 2,600
characters long. `--short` cuts them at 118, and after a run that worked it names
the report's file in place of printing it. A link that fails prints it whole.
`--jobs 0` compiles one file for each processor. `--no-loops` leaves the list of
the loops out of an optimised build. The one command gives the link these three
as soon as `port/window/demo.py` passes them on (a patch for its lane).

Checked before in round 346 (2026-12-22) as in round 320: a copy of the
repository's files with no `build` folder, a home folder of its own, no
setting in the environment, and a `PATH` with only the programs of the
packages of step 1. The window library drew on its driver that shows
nothing, the sound stayed off, and other lanes' work kept the machine busy
(load 77 to 113):

| Step | Result |
| --- | --- |
| `--check-tools` | every tool found, exit 0 |
| the build by hand with `--game-opt 2 --port-opt 3`, 8 files at once | 124 s, 6.6 MB |
| the one command's build, 6 files at once | 52 s, 10.6 MB |
| `demo.py --data`, 40 s | the window opened (640 x 480), Vulkan drew, the title's picture was in the window after 2 s; the drives were kept |
| the program by hand with the settings of step 6 (no sound), 30 s | the same; the drives in `~/.local/share/halo2-port`; Ctrl+C ended it through `exit` |
| the program with no data named | the line "none. Set HALO2_PORT_DRIVE_D ..." and a black window |

The one command was run there before it built the game optimised, which
it does by itself since round 347. Both short ways above were then run in
a copy of that round's tree ("The one command, optimised", next).

**The one command, optimised.** Both short ways, run in round 347 (the
objects kept from an earlier build, the window library's driver that shows
nothing, the Windows program on a desktop of Wine's own with no display,
load 70 to 105). The faulty copy had a made-up `shared.map` of 3,048
bytes whose header names 5,000,000:

| Run | What the terminal said |
| --- | --- |
| `demo.py --data`, a whole copy, 25 s | the window open 9.5 s after the start; nothing on the data |
| the same, the faulty copy | at 8.6 s "shared.map is cut short: 3048 of its 5000000 bytes are there. Copy it again.", at 8.7 s the window open; the first line again after the run |
| the same with `--unoptimised` | the same two lines, at 21.0 and 21.3 s (its first link) |
| the Windows program (`-- --windows --windows-run 25`), the faulty copy | the window open, and the same line 0.1 s later |
| `--windows-folder`, then its `play.cmd` by Wine's command interpreter, the faulty copy, 20 s | the 5.2 MB program; after the game what the window said, the same line, and what drew the game |

Not checked here: the window on a real display, the sound by ear, a
graphics card (this host draws Vulkan on the processor), and Windows
itself.

## Running it

From any checkout, with Python 3 and the compilers (no Wine):

    python3 port/link.py --compiler clang --run 20                # the port's compiler (clang, msvc-elf); run the image
    python3 port/link.py --compiler clang --run 60 --run-through --fake-objects
                                                                  # run past missing functions, list them in order
    python3 port/link.py --compiler clang --no-game-build         # the checker's build, to compare
    python3 port/link.py --compiler clang --target linux          # clang with the host's layout (Linux names: the bridge below)
    python3 port/link.py                                          # GCC, the probe's own command
    python3 port/link.py --compiler clang --compare TAG           # what changed since an earlier run
    python3 port/link.py --tag one --files src/actors.cpp         # a few files while working
    mkdir -p build/port/two && cp -a build/port/one/obj build/port/two/ && \
        python3 port/link.py --tag two --reuse --files src/actors.cpp   # a new tag from a copy: unchanged objects kept
    python3 port/link.py --compiler clang --windows               # the same sources as a Windows program too (below)
    python3 port/link.py --compiler clang --windows --allow-left-out
                                                                  # go on when a port file does not compile (it is named
                                                                  # either way; without the flag the step fails, exit 3)
    python3 port/link.py --compiler clang --run 20 --source port/FOLDER/FILE.c=/scratch/FILE.c
                                                                  # a scratch form of a port file built in its place
                                                                  # (the Linux link and its run; the tree is not changed)
    python3 port/link/link_test.py                                # link.py's own test (also --compiler gcc, --target linux; --no-game-reach)
    python3 port/link/library_windows_test.py                     # port/library's own tests as Windows programs, under Wine
                                                                  # (needs Wine; --build-only builds and links without it)
    python3 port/link.py --compiler clang --windows --check-tools # the tools those options need (every link checks them first)
    python3 port/link.py --compiler clang --windows --windows-run 60 --windows-desktop
                                                                  # the Windows program under Wine (needs Wine), on a desktop
                                                                  # of Wine's own with no display driver (below)
    python3 port/link.py --compiler clang --windows --windows-run 60 --port-root /path/to/drives --keep-run-files
                                                                  # its writable drives kept in that folder for the next run
                                                                  # (--run takes the two options the same way)

With the game's own files (the user's copy of the disc's maps folder, read
only, never part of this repository):

    HALO2_PORT_DRIVE_D=/path/to/copy python3 port/link.py --compiler clang --run 60 \
        --trace-files --stack-words 512 --port-root /scratch/root
    HALO2_PORT_DRIVE_D=/path/to/copy python3 port/link.py --compiler clang --run 260 --frame \
        --press start-button@8/6,a-button@50/3,start-button@100/3   # past the title screen (below)
    HALO2_PORT_DRIVE_D=/path/to/copy python3 port/link.py --compiler clang --run 760 --frame \
        --sample 1 --press ...                                    # where the time goes, and the game's scripts (below)

`d:` is then the user's folder, and the game's other drives go to the
scratch root (`--port-root`): the start-up copies its fonts to `z:` and makes
its cache partitions and saved-game buffers on `z:` and `n:` (about 1.5 GB
nominal, sparse). Since round 303 link.py deletes them itself once `run.txt`
has their numbers: every drive folder the run made (one a
`HALO2_PORT_DRIVE_<LETTER>` folder stands in for, and one that was there
before the run, are never touched), and the frame file; `--keep-run-files`
keeps them. The Windows run (`--windows-run`) has done all of this by the
same rules since round 340 ("The Windows image", below). `files.tsv` says
which files the run opened on each drive, and none for writing on `d:`; the summary gives no byte total for a drive the
user's folder stands in for.

**The regression runs.** Each round that changes the link runs these at
its start and end (rounds 317 to 321; the third since round 318; since
round 320 on main with no define and with `--run 180`, round 321 with
`--run 240` at a load of 57 to 100), on an otherwise
unchanged tree, and says where each ends; the times are round 320's
Start runs', on a machine other lanes' runs kept busy (a load of 40 to
75), for the whole command (compiling, linking, the run, reading it); a
run's frame and draw counts move with that load:

| Run | Command (the port's compiler) | What it reaches | Time |
| --- | --- | --- | --- |
| without data | `--compiler clang --run 30 --windows --loops --reach` | the frame loop at 30 s (about 1,800 frames); the Windows images link | 205 s |
| the game's data | `--compiler clang --run 180 --frame 200` | the title screen; frame 200 has the logo, the "press start" line and the 3D scene behind them (every pixel lit); round 320's Start: the first draw at 3.4 s, 247 frames and 31,567 draws at 180 s (round 318 at 120 s: 239 to 249 frames) | 253 s |
| the game's data, optimised | the same with `--game-opt 2` | the same, with the game's files at -O2 and `GAME_OPT_FLAGS`: frame 200 every pixel lit; round 320's Start: the first draw at 3.0 s, 244 frames and 32,417 draws at 180 s | 266 s |

Each data run names `HALO2_PORT_DRIVE_D` and a scratch `--port-root`.
`--frame 200` takes the same frame in every run: the newest frame at the
time limit depends on how far a run got, and the title screen does not
stay the same picture (by frame 225 the scene and the "press start" line
are gone and the logo stays on black; in 120 s round 318's Start reached
frame 227 and its End frames 239 to 249, round 317 frame 206; round
319's Start 213 and 221 (the optimised build), in 180 s and 200 s, and
its End, under a load of 60 to 80, only 179 and 184, so frame 200 was not
written and the End ran both again with `--run 180`: 216 and 238 frames,
frame 200 every pixel lit, in 278 s and 271 s). With the load that high,
`--run 180` is the safer limit for the lit-pixel check. Round 320's
Start, at 180 s under a load of 42 to 77, reached 247 and 244 frames; its
End, under a load of 73 to 104, only 187 and 198 in 180 s, and 236 and
238 (frame 200 every pixel lit) when it ran both again with `--run 240`:
near a load of 100, `--run 240`. Round 321's Start, at 240 s under a
load of 57 to 100: 265 and 255 frames, 34,464 and 32,040 draws, frame 200
every pixel lit (3,278 and 3,252 colours), in 328 s and 330 s. Round
322's, at 240 s under a load of 69 to 122: Start 204 and 212 frames,
17,912 and 21,658 draws, frame 200 every pixel lit (2,932 and 3,315
colours), in 342 s and 384 s; End 212 and 213 frames, frame 200 every
pixel lit unoptimised (3,133 colours) and 306,925 of 307,200 optimised
(3,251 colours): the title scene moves with the game's time, which is
not tied to frames, so at another load frame 200 shows another point of
it (by frame 225 the scene has gone to black; the frame file is deleted
after its numbers are read, so which point was not seen). Round 323's,
at 240 s: Start, under a load near 108, 211 and 204 frames, 20,515 and
17,791 draws, frame 200 every pixel lit (3,043 and 3,404 colours), in
369 s and 412 s; End, under a load near 137, only 194 and 189 frames
(14,838 and 15,097 draws), so frame 200 was not written. Run again with
`--run 300`, the unoptimised one twice at the same time, with round
323's link.py and with round 322's: 207 and 206 frames, 19,107 and
19,187 draws, frame 200 every pixel lit (3,643 colours) and 306,925 of
307,200 (3,137 colours), in 421 s and 420 s; then the optimised one: 204
frames, 17,782 draws, frame 200 every pixel lit (3,545 colours), in
483 s. Above a load of 130, `--run 300`; and two links are compared
only by runs started side by side, since the load moves a run's frame
count more than a change of the link does.

What a data run is held to is where it ends and frame 200's numbers in
`run.txt`: its size, how many of its pixels are lit (not black: every one
of the 307,200 at the title screen) and how many distinct colours it has
(which move a little from run to run). No picture of a game frame and no
checksum of one is kept anywhere in the repository: the frame file is
written under the run's scratch folder and deleted once `run.txt` has its
numbers (`--keep-run-files` keeps it for a look, which must then be
deleted by hand), and the drive folders the run made (its cache
partitions, saved games and preferences) go the same way; a wave file of
the run's sound (`HALO2_PORT_SOUND_WAV`) is written where the caller says,
and is the caller's to delete. Since round 319 the runs end at the time limit
through `exit` ("The time limit's end", above): `run.txt` says so, with
the exit status 5.

**The scripted gamepad (`--press`, `--pad-script`).** A run has no input
device (the runtime's search of the host's event devices finds none a user
can open without a seat), and the title screen waits for the start button.
With `--press BUTTON@SECONDS[/HOLD]` (repeatable, or a comma list) a
scripted gamepad is plugged in at the start and presses each button at its
time for its hold (default 0.5 s). Since round 305 it is the port
runtime's own (`port/runtime/gamepad_script.c`, lane 12's): link.py writes
the presses as the runtime's script, one `SECONDS press BUTTON HOLD` line
each, to `run/gamepad-script.txt` and names it in
`HALO2_PORT_GAMEPAD_SCRIPT`; the runtime then plugs its gamepad in at the
game's input start-up and replays the script into it, and its times count
from there (a fraction of a second after the run's start). `--pad-script
FILE` hands the runtime a script file of its own format as it is (sticks,
held buttons, unplugging). In a tree whose runtime has no scripted gamepad,
`port/link/pad.c` presses the buttons instead, through the runtime's
backend calls (`port/runtime/host_input.h`: `port_gamepad_claim`,
`port_gamepad_set_state`), its times from the run's start. The buttons are
the game's own names (its text parser's list): `a-button`, `b-button`,
`x-button`, `y-button`, `black-button`, `white-button`, `left-trigger`,
`right-trigger`, `dpad-up`, `dpad-down`, `dpad-left`, `dpad-right`,
`start-button`, `back-button`, `left-thumb`, `right-thumb`. The host's own
gamepad search is turned off for such a run (`HALO2_PORT_GAMEPADS=0`)
unless the environment sets it. `run.txt` lists each step as the runtime
wrote it, with the second of the run its line came in (the run's standard
error is read as it comes for these lines), so a sample, a frame and a
press can be put in one order. While the pixel stage runs in software a
menu frame takes about a second and a title frame about three, so leave
about 20 s between presses and hold each for a few seconds.

**Samples (`--sample SECONDS`).** Every SECONDS while the run goes,
link.py stops it for a moment (a stop signal; a continue signal after),
reads it and lets it go on. link.py is the run's parent, so it may read the
run's memory and its threads' registers from `/proc`; a sampler started
beside link.py may not (the host's trace scope lets only a parent or a
debugger read another process's memory). Each sample has:

- each thread's place (its instruction pointer, or what it waits in) and
  its **call chain**, innermost first. The game's code is built without
  optimisation and so keeps a frame pointer in every function: the frame
  pointer chain is followed from the lowest stack slot that starts one (a
  slot that holds a higher stack address, with a return address after
  it, for at least three links), and every link is a return address that
  a call instruction ends just before. Below that slot (the port's own
  code is built with optimisation and keeps no frame pointer) the stack's
  return addresses are taken whose call goes to the function the frame
  before is in; a call through a register or memory cannot be checked
  so, and such an entry is marked `?` (it may be stale). So the chain
  lists no stale entry the way the time limit's stack words do. The
  chains are worked out once the run goes on again, from a copy of each
  stack ("How long a sample holds the run", below).
  Since round 336 the same is done between two links of the chain, for a
  call by displacement alone: a port function built with optimisation
  that saves the frame pointer register beside its return address
  starts a link whose next link is the game function further out, so
  the frames between them were lost (the port functions it was called
  through, and the game function that called them: the innermost game
  function of the sample). In a Windows run's samples the main thread,
  waiting in the graphics device's present call, read as called from
  the game's main loop three functions further out; with the frames
  between the links it reads as called from the present call and the
  game function that makes it (`function_13f10`), and the summary's
  innermost game function is that one;
- **the game's script threads** and the game time, when the image has the
  script runtime (`g_4f9384`, `g_4f9394`, `g_510c54`, `g_4744e0`), read as
  `include/hs_scheduler.h`, `include/data_array.h`, `include/globals.h`
  and `include/hs.h` lay them out (each layout asserted there; a record
  pool whose record size is not the header's is not read): each live
  thread's kind, its script's index, its sleep (a game tick, dormant,
  waiting for its command script, finished) and what each of its frames
  evaluates: a script function, named by its evaluator in the image (the
  function table's entry), a call of another script, or a value. Script
  names come from the map's data and are not read;
- with `--frame`, the frame file's picture: a checksum of its pixels and
  how many are not black, so a picture seen again shows;
- with `--watch [LABEL=]NAME[STEPS][:KIND]` (repeatable), a value read from
  a global of the game's source. The steps: `+OFFSET` or `-OFFSET` adds to
  the address; `->OFFSET` reads the pointer there and adds OFFSET to it, so
  `NAME->0x44->0x2c` follows two pointers; `+[INDEX&MASK]*SCALE` adds an
  index times SCALE, where INDEX is an earlier watch's LABEL or an
  expression of its own (a global and steps, read as 4 bytes), `&MASK`
  keeps the index's low bits (a datum index's salt is in its high half) and
  both `&MASK` and `*SCALE` may be left out. The kind: `:SIZE` reads SIZE
  bytes as a whole number (default 4, at most 8; written in hex), `:float`
  one float (`:float2` to `:float4` that many in a row, written as decimal
  numbers with spaces), `:double` one double. A pointer that is null or
  points outside the run's memory gives no value, and so does an index that
  is missing or all ones under its mask (or in its size: the game's none).
  Round 325 (lanes 3 and 6): the place of the object a player's unit index
  names, from the object headers' pool, is one watch after the index's
  (layouts from `src/unknown_29f5b0.cpp` and `src/unknown_0b58c0.cpp`, as
  port/play/README.md gives them):

      --watch 'unit=g_4e8c24->0x44->0x2c' \
      --watch 'g_4e0300->0x44->8+[unit&0xffff]*12->0x64:float3'

  in place of one watch for each object header. A spec that cannot be read
  (a missing `]`, a size over 8, an index from a float, a label given twice,
  indexes nested more than four deep) stops link.py before anything is
  built, with the reason; one whose global the image lacks, or whose index
  names such a watch, is listed after the run as not read, with why.
- **`--watch-file FILE`** (round 341, lane 3's request of its round 404):
  more watches, one a line in `--watch`'s form (what follows a `#` is a
  comment), **and the file may grow while the run goes**. Before a sample
  link.py reads the file again when it has changed, and a line added is
  watched from that sample on; its index may name the label of any watch
  before it, on the command line or in the file. The list only grows: a
  line changed is one more watch, and a line taken out stops none. A line
  watched already is passed over, so a program can write its whole list
  again. A last line without its line end may be half written, so it
  counts only once a second look finds it the same. The lines the file
  has when link.py starts are held to `--watch`'s form before anything is
  built; one that comes later and cannot be read stops nothing.
  `watch-added.tsv` (beside `run.txt`, in `windows/` for the Windows run)
  is written as they come, one line each: the seconds, the watch, and
  `from the next sample` or `no:` with why. `watch.tsv` has a column for
  every watch, empty in the rows from before it was added, and run.txt's
  `watched` line ends with how many were added and the second each lot was
  first read at. It needs `--sample`, and the Windows run follows the file
  too, from its start. Two more ways to add watches while a run goes: a
  `--sample-module` file calls `view.watch(SPEC, ...)`, and a caller that
  has the sampler itself (port/play's driver, port/winplay's reader)
  `sampler.add_watches([SPEC, ...])`; both return `{SPEC: why}` for those
  that cannot be read, empty when all can, and the next sample reads the
  rest. The image's names are read once, at the first addition, with the
  run going on. Through port/play's `run.py`:
  `--link-arg=--watch-file=FILE`. link_test.py's `watchadd` check covers
  the three ways, the Windows run's sampler and the refusals.
- with `--script-body N[,N...]` or `--script-body all` (round 329, lane
  3's request), **the whole body of each script named by its index** in
  the scenario's script block (decimal, or hex with `0x`; repeatable).
  A script that never sleeps is never caught in a thread, so it never
  shows in `scripts.tsv` at any `--script-depth`; this reads it by index.
  The scenario is `g_4e0350`, its script count and block at 0x1b8 and
  0x1bc, each script 0x28 bytes with its type, return type and root node
  at 0x20, 0x22 and 0x24 (`include/hs_scheduler.h`'s `s_hs_scenario` and
  `s_hs_script`, which the runtime starts a script's thread from); the
  body is the expression at the root node, walked as `scripts.tsv` walks
  a thread's (a call's name node, whose next is its first argument) to 200
  levels, 4,096 arguments a call and the runtime's 36,864 nodes. At each
  sample the scenario's block and the nodes in use are read at once, and
  walked again only when they read otherwise. `script-bodies.txt` has each
  body when first read and again whenever it reads otherwise, and every
  body again when the scenario's script block itself reads otherwise
  (another map: two levels can share a body at the same index, node for
  node, and each map's are then all listed under its own count), with the
  second and game time it was read at, the scenario's count, the
  script's type, return type (by `include/hs.h`'s type names) and root
  node, and the nodes read; then one node a line, a call's arguments one
  step in below it: a call by its evaluator's name and function index, a
  script call by its index (ask for that index too to read it), a global by
  its index, a constant by its type and value (a real as a float, a
  boolean, a short or long integer in decimal, any other in hex, all 32
  bits of it: an object name's index, for one, can show 0xffff in its high
  half, as the node holds it), `...`
  where a limit or an unreadable node cut it. Indexes no sample read are
  listed last, with the scenario's counts. Since round 334 each body's
  heading gives its script's name as the record holds it (`s_hs_script`'s
  first 32 bytes, to the first zero byte), `== script N of COUNT named
  "NAME", read at ...`, a byte outside printable ASCII (or a backslash or
  a double quote) as `\xNN`, and nothing for an empty name (so a heading
  reads as before then); a name that reads otherwise writes the body
  again. The names come from the map's own scenario, so they go only to
  the run's folder.
  `--script-body` without `--sample` is refused before anything is built.
  Through port/play's `run.py`: `--sample 5 --link-arg=--script-body=59,61`
  (the file is then in `build/port/TAG/`, beside the files run.py copies).
- **`--sample-command 'PROGRAM [ARGUMENTS]'`** (round 338, lane 3's request
  of its round 401): after each sample of the Linux run, once the run goes
  on again, link.py calls PROGRAM with its ARGUMENTS (split as a shell
  would split them; no shell runs) and then four more: the run's process
  id, the sample's seconds (`%.3f`), its number (1 up) and the game time
  the sample read (`-` when none). It waits for the program, up to 60 s
  (then stops it), before it reads on, so the next sample and the
  progress reads wait too: a driver that reads the run's memory or writes
  the next presses sees the game where the sample left it. Its output and
  each call's status go to `sample-command.log` beside run.txt, and
  run.txt's sample line ends with the calls' count, those not with status
  0 and the longest call. It needs `--run` and `--sample`; the Windows run
  does not call it. link_test.py's `samplecmd` check covers the arguments,
  the log, a failing status, a call past the limit and a program that is
  not there.
- **`--sample-chains all|main|none`** (round 343, lane 3's request of its
  round 405): whose call chains are worked out: every thread's (the
  default), the main thread's alone (the thread the game's own code runs
  on) or no thread's. A thread left out keeps its place in `samples.tsv`,
  its calls empty, and the summary says so. The Windows run follows it
  too. A `--sample-module` file sets the same between samples:
  `view.sampler.chains = "main"`.
- **`--sample-module 'FILE [WORDS]'`** (round 339, lane 3's request of its
  round 402): link.py loads the Python file FILE once, before anything is
  built (a file that is not there, does not load or has no `sample`
  function stops link.py then), and after each sample of the Linux run,
  once the run goes on again, calls its `sample(view)`. The call is made
  on the thread that takes the samples, so the next sample and the
  progress reads wait for it. Where the file has them, `begin(view)` is
  called as the run starts, before the first sample, and `end(view)` once
  the run has ended. The view holds what the sample read, so the file
  reads nothing of the run's memory again:

  | Field | What it holds |
  | --- | --- |
  | `reads` | each `--watch`'s text as given, with its value: a whole number, the bytes of a float or double kind, `None` when not read |
  | `texts` | the same values as `watch.tsv` writes them |
  | `labels` | the value of each watch given with `LABEL=`, by its label |
  | `game_time`, `scripts` | the game time read (`None` when none), and the script threads as `scripts.tsv` is written from them: the game time, then a row a thread |
  | `threads` | a row a thread of the run: its id, whether it is the main thread, the system call it waits in (`None` when running), its stack pointer, instruction pointer and call chain; `view.sampler.code.function(address)` names a code address |
  | `picture` | with `--frame`: the frame file's checksum, pixels not black and distinct colours |
  | `output`, `errors` | the lines the run's standard output and standard error wrote since the last call, without their line ends |
  | `streams` | the run's two stream readers (output, then error), whose `chunks` hold every line so far |
  | `pid`, `seconds`, `number` | the run's process (in `begin` and `end` of a run under `--trace-files`, its tracer's), the sample's seconds and its number (1 up; 0 in `begin` and `end`) |
  | `words`, `folder` | WORDS (split as a shell would split them), and the tag's folder |
  | `link`, `sampler`, `say(text)` | link.py's own names (its helpers), the sampler, and a line of the file's own into `sample-module.log` |
  | `watch(SPEC, ...)` | adds watches from the next sample on (round 341, `--watch-file` above): `{SPEC: why}` for those that cannot be read; in `begin` they are in the first sample |

  A file as short as this one writes a line a sample to the log:

  ```python
  def sample(view):
      view.say("%.1f s: game time %s, %d watched values, %d new lines" % (
          view.seconds, view.game_time, len(view.reads), len(view.errors)))
  ```

  In `begin` and `end` the sample's fields are empty; `end` gets the
  streams' last lines. A call that raises is written to
  `sample-module.log` beside run.txt with its traceback (the first five,
  then one in a hundred) and counted, and the run goes on. run.txt's
  sample line ends with the calls' count, how many raised (with the
  first one's last line) and the longest call. It needs `--run` and
  `--sample`; the Windows run does not call it. Beside
  `--sample-command` it gives the sample's own values (the command gets
  four numbers and must read the run again), the run's streams as they
  come, and one process that keeps what it knows between calls. A caller
  that loads link.py as a module and wraps the sampler's `take` and the
  stream reader's constructor, as port/play's driver does, still works:
  both keep their arguments. Through port/play's `run.py` the option goes
  in one argument, `--link-arg="--sample-module=FILE WORDS"`.
  link_test.py's `samplemod` check covers the loading and its refusals, a
  sampled run of the test program (each view's values, and a wrapped
  `take` that sees the same ones), a program's two streams given line by
  line, and a `sample` that raises.

`samples.tsv` has one row a thread a sample (with the game time and the
picture on the main thread's row), `scripts.tsv` one row each time a
script thread shows, changes (its kind, script, sleep or frames) or goes,
with the innermost frame's expression as the runtime walks it (a call's
name node, then its arguments by their next links;
`include/hs_scheduler.h`): each call by its evaluator and script function
index with its arguments in brackets, a script call, a global or a
constant, so a thread that waits shows what it tests. `--script-depth N`
sets how many levels of calls are shown (default 8, at most 64; 32 nodes a
level and 16 arguments a call at most; before round 325 it was four levels
and 48 nodes, which cut the argument a tutorial test waits on),
`watch.tsv` one row each time a watched value changes (with the game
time), and `run.txt` a line each: the functions the main thread's chain held, by
share of samples, and the innermost game function; the game time's first
and last values and every step back (the game restarting or reverting a
level); the script threads' changes; the pictures seen again. A traced
run (`--trace-files`) is read without the stop (its tracer would take it),
so a thread that is running then gives no place.

**How long a sample holds the run (round 343, lane 3's request of its
round 405).** The call chains used to be worked out while the run stood
still, one after another, which on a loaded machine was most of the
stop. Now the stop only copies: each thread's registers and its stack from
the stack pointer to the stack's end (at most 1 MB), the script threads,
the script bodies and the watches. The run goes on, and the chains are
worked out from the copies. A thread whose place and stack are the last
sample's, as a waiting one's are, keeps the chain it had. link.py also
sees the stop complete sooner: the kernel tells the run's parent when the
last thread has stopped, where every thread's state was read over and
over before. The summary's sample line and `run.txt` say how long the
run was held in all, the median stop and the longest. Measured with round
342's sampler and this one, taking turns on one game run (the game's data,
Vulkan drawing on the processor with 8 threads, 32 samples each), and in
turn on a test program with 70 waiting threads and a busy one 300 calls
deep, under a load of about 190 on 32 processors:

| Run | Sampler | Held, median | Held, longest | link.py's whole sample, median |
| --- | --- | --- | --- | --- |
| the game, 23 threads | round 342 | 82 ms | 168 ms | 82 ms |
| the game, 23 threads | round 343 | 27 ms | 105 ms | 58 ms |
| the test program, 71 threads | round 342 | 88 ms | 124 ms | 88 ms |
| the test program, 71 threads | round 343 | 9 ms | 20 ms | 12 ms |

What is left of a stop is the kernel's: each thread has to be given a
processor before it can stop, and that takes as long as the machine is
busy (27 of the 28 ms in a game run whose stops were timed in parts).
`link_test.py`'s `chains` check samples a program with 6 waiting threads
and a busy one 300 calls deep: no chain is worked out while it stands
still, and the deep thread's goes on past the 8 KB searched for its start.

**The frame file (`--frame [N]`).** The graphics device writes presented
frame N, or without N the newest at most once a second
(`HALO2_PORT_FRAME_FILE`, `HALO2_PORT_FRAME_NUMBER`, port/graphics/README.md),
to the run's folder; `run.txt` gives its numbers (size, pixels not black,
distinct colours), `frame-counts.tsv` keeps the counts the drawing layer
writes beside it (the same name with `.txt` added), and both files are
deleted unless `--keep-run-files`.

**The Windows image (`--windows`, round 308).** After the port's own
link, the same sources are linked as a Windows program, following the
recipe lane 12 wrote and measured (`port/README.md`, "What a Windows build
of the port needs"; `port/probe.py --windows-link` is the same recipe in
the probe). link.py keeps none of the recipe's facts of its own where an
owner exposes them, so it follows the owners when they change:

- the game's files are compiled with the probe's command for its `msvc`
  target (COFF objects; link.py's own command builder with the target
  changed, so `--define`, `--flag`, `--game-build` and the rest apply as
  they do to the ELF objects), and each generated keep unit (`keep/*.cpp`)
  is compiled the same way and takes its file's place when it defines
  every name that file's object did;
- the port's own code: the compiler layer's runtime with the probe's
  `windows_runtime_command()`, the runtime's Windows files (the list
  `WINDOWS_RUNTIME` and the command `WINDOWS_CC` of `port/runtime/test.py`),
  every other port C file with the probe's `WINDOWS_PORT_CC`, and once
  more over the runtime's stand-in headers (`WINDOWS_HOST_HEADERS`) when
  it lacks a C or POSIX header, and the port's C++ files as game files. A
  file that builds neither way has no Windows build yet: it is listed with
  the reason (`windows/port-files.tsv`, `port-left-out.tsv`) and fails the
  Windows step unless `--allow-left-out` ("A port file left out fails its
  link", below); `--port-opt`, `--define` and
  `--online-native` reach these files as they do on Linux. The runtime's
  files and the others get `-fno-builtin-pow` as well (round 348): clang
  makes `pow(2, x)` a call of `exp2` wherever it can see the 2, and
  `msvcrt.dll` has no `exp2`, so one such line in one file left the image
  for that C library a name short. `link_test.py`'s `hostfp` check
  compiles such a line with both commands at every level, and since round
  349 its `winnames` check links the Windows image for each C library from
  the port's own files alone, by this step's own code: the names it lacks
  must be the game's own, so a name `msvcrt.dll` has not is found in the
  round that brings it, in about 10 s and with no build of the game (with
  round 348's flag taken out it names `exp2` and `graphics_pixel.c`);
- the start-up is the port's Windows one (`port/runtime/test.py`'s
  `WINDOWS_START` and, for each C library DLL, `WINDOWS_START_LIBRARY`),
  and the entry point its `WINDOWS_ENTRY`;
- the import libraries come from the probe (`windows_import_libraries()`
  and `windows_decorated_libraries()`), made from the export lists of a
  folder of 32-bit Windows DLLs (`--windows-dlls`, by default a Wine
  installation's; only export tables are read);
- `lld-link` links one image for each C library DLL the folder has
  (`--windows-library` chooses), the port's objects first, then the
  game's, then the start-up's two, then the libraries. The linker's flags
  are the probe's list (`WINDOWS_LINK_FLAGS` in port/probe.py, since lane
  12's round 266; the summary line and `windows/link.log` say where they
  came from); link.py's own copy of them, from the recipe's text, is used
  only by a tree whose probe has no list. Missing names are allowed and
  listed. A name that one port file and one game
  file both define is linked with the first definition kept, the port's,
  as the Linux link keeps the strong one; any other pair is a duplicate.

The summary gives, for each C library DLL, the image's size, the names
missing by group (the groups of the Linux link: a name a port file defines
on Linux but which has no Windows build yet is the platform's, with the
file and the reason), the names defined twice and which definition was
kept, and how many of the console's namesakes in the system DLLs (the
names such as `Sleep` that the game calls and a system DLL also exports)
the port's own objects define, with any the image imports in their place.

`--windows-run [SECONDS]` links the first library's image once more with a
stand-in for every missing name (generated C: a function says its name
and its caller in the Linux stand-ins' words and ends the program with
their status; a global is zero-filled) and runs it under Wine as the probe
runs its own programs: only in a prefix that needs no update (the probe's
`wine_ready()`; link.py never starts `wineboot` and never stops a Wine
process), with the host's address randomisation off, the output in files,
`HALO2_PORT_ROOT` a fresh folder or the one `--port-root` names ("The Windows
run's drives", below), and the start-up's own time limit
(`HALO2_PORT_WINDOWS_SECONDS`: the program ends itself). `windows/run.txt`
says where it stopped: the first missing function and its caller by the
image's map, the start-up's crash report with the image's addresses on
its stack, or still going at the time limit. `--press`, `--pad-script`,
`--frame` and the `HALO2_PORT_DRIVE_<LETTER>` folders reach the run as
they do on Linux.

Since round 326 (lane 8's requests), each of `HALO2_PORT_DRIVE_<LETTER>`,
`HALO2_PORT_GAMEPAD_SCRIPT`, `HALO2_PORT_FRAME_FILE` and `HALO2_PORT_XBE`
that is given as a host path (one that starts with `/`) reaches the
program as a path on Wine's drive Z: (`windows_run_env`). So
`HALO2_PORT_XBE=/path/to/your/copy`, the player's executable that the
loader reads in place, needs no `Z:` path typed by hand. Since round 338
(lane 8's request of its round 344) the window's two settings that name a
file do the same: `HALO2_PORT_WINDOW_KEY_SCRIPT` (the scripted keyboard
and mouse) and `HALO2_PORT_WINDOW_LIBRARY` given as a host path; a library
named by its file alone (`SDL2.dll`) or as `system` is left as it is.
Since round 339 (lane 8's request of its round 345) two more of the
window's settings do: `HALO2_PORT_WINDOW_STATE_FILE` (the one line the
window writes at its first frame, saying whether it opened) and
`HALO2_PORT_WINDOW_MAP_FILE` (the key map), so a harness on the host reads
the Windows program's state file at the host path it gave. `windows/run.txt`
also has the Linux run's `ended` row, `ended<TAB>KIND<TAB>NOTE`. KIND is
one of missing function, fault (the start-up's crash report), interrupt,
time limit or exit, or `no status` when a desktop run's status file
never came. NOTE is the `status` row's words. A reader can take the kind
from column 2 in both run.txt files. Since round 332 the words of a
crash name the two exceptions the start-up's crash filter treats on its
own ("crashed (exception 0xc00000fd, a stack overflow) in ...", and an
access violation): from lane 12's round 287 a stack overflow ends with the
crash line and status 3, where Wine used to end the program with status 1
and no line (`windows_exception_words`; `link_test.py`'s `winsample`
reads a made-up line of that form).

**The Windows run's drives (round 340, lane 8's request of its round
346).** The Windows run takes `--port-root DIR` and `--keep-run-files`, as
the Linux run does; until then it made a fresh `windows/run/root/`
whatever `--port-root` said, so the console a harness kept between runs
never reached the Windows program. Both runs now go through the same
functions (`run_root`, `drive_summary`, `remove_run_files`):

- the program gets the folder as its `HALO2_PORT_ROOT`, a `Z:` path; it is
  made when it is not there, and without `--port-root` it is
  `windows/run/root/`, fresh for each run;
- without `--keep-run-files` the drive folders the run made are deleted
  once `windows/run.txt` has their numbers, with the frame file and its
  counts; a drive folder that was there before the run stays, with what
  the run wrote in it, and so does anything in the folder that is no
  drive;
- with both, the next run on that folder starts from what this one left:
  the player's profile and settings, saved games and the game's cache;
- `windows/run.txt`'s `drives` row gives each drive's files and nominal
  size and names the folder, and a `deleted` row says what went, in the
  Linux run's words.

With `--windows-run` and `--run` in one command the Windows run comes
first, and the Linux run then starts from the same folder: with
`--keep-run-files` from what the Windows run left. The two builds keep the
drives alike (the same names, sizes and contents, one runtime's code), so
either can go on from the other's (measured below). A `--port-root` that
names a file, or nothing, is refused before anything is built. One folder
serves one run at a time: link.py takes no lock on it
(`port/window/demo.py` holds one while its run goes). `link_test.py`'s
`windrives` check covers the rules with a stand-in for the Wine command.

**A folder named in another alphabet (round 343, lane 12's request).**
`--port-root` may name a folder with letters outside ASCII. Wine turns a
path's letters by the locale's character set, so the Windows run gives it
a UTF-8 locale (`LC_ALL=C.UTF-8`; with `C` such a folder could not be
opened). The Windows program itself opens such a folder with the runtime
of lane 12's round 299 and later (`port/runtime/README.md`). link.py's
own line in `run.log` is written in UTF-8, and what the run wrote stays
as the bytes it wrote; before this, a Linux run in such a folder played
to its end and link.py then stopped with an error, its report unwritten.
`link_test.py`'s `output` check covers the log.

Measured in round 340 on one kept folder, with the game's data, the
software drawing and no executable (four runs one after the other, load 26
to 79; which files each run wrote, by their times before and after it):

| Run | Image | The drives at its start | Input | What it wrote there |
| --- | --- | --- | --- | --- |
| 1 | Windows, 240 s | blank | a new profile, then the main menu's first item | everything: 20 files on n:, u: and z:, 645 MB on disk (1.5 GB nominal) |
| 2 | Windows, 150 s | run 1's | the title, then the main menu's first item | the two save buffers on n: (4 MB each, sparse, made again at every start); no file of the cache and none of the profile |
| 3 | Linux, 150 s | run 2's | as run 2 | the two buffers, the eight fonts and their table (3.4 MB), and the preferences |
| 4 | Windows, 150 s | run 3's | as run 2 | the two buffers, the fonts and their table |

So a second run, by either build, copies none of the game's cache again
and has the first one's profile. In round 340 the fonts were still copied
again when the other build had run last: the game keeps the font table's
file time in its preferences and compares it exactly, and the Windows
build read a file's time in whole seconds where the Linux build read the
nanoseconds too. Since lane 12's round 298 both builds give a file's last
write time to 100 ns (`port/runtime/host_windows.c`), so neither copies
the fonts again. The same four runs, made again in round 343 with that
runtime (load 110 to 145 on 32 processors, so each was given longer):

| Run | Image | What it wrote there |
| --- | --- | --- |
| 1 | Windows, 420 s | everything: 20 files, 645 MB on disk |
| 2 | Windows, 180 s | the two save buffers |
| 3 | Linux, 180 s | the two save buffers; no font, and not the preferences |
| 4 | Windows, 180 s | the two save buffers; no font |

A run that ends before a main-menu item is chosen leaves the record of
the cache unwritten, and the next one copies the cache again (lane 14's
round 264, lane 8's round 346).

**The game's sound work call on Windows (round 326).** The Windows link
puts the ELF links' counting entry ("While the run goes", below) in
front of the game's sound work call too (`windows_work_call`):

- the game objects that call it are copied to `windows/work-call/`, with
  the call pointed at the entry (`llvm-objcopy --redefine-sym`);
- the entry is assembled for the msvc target, with the feature symbol
  the compiler's objects carry, so it links with or without safe
  exception handlers;
- every image of the step is linked with them, so `image-<library>.exe`
  has the counter (`_port_link_work_calls` in its map) as the run's image
  does. The summary's line says "the game's sound work call: a counting
  entry in front of NAME for N game objects", or why not.

During `--windows-run`, link.py finds the run's Wine process by two
things only that process has: the run's own `HALO2_PORT_ROOT` setting in
its environment, and the image's file mapped from its first byte
(`windows_image_process`). It reads the counter every 0.1 s through
`/proc` (`WindowsProgressReader`), and with it the devices' fields the
Linux run reads (frames presented, clears, immediate primitives, draw
calls, the mixer frame). Their offsets are the Windows build's own
(`windows_progress_fields`): a table of `offsetof` and `sizeof` is
compiled with the probe's command for the port's C files on Windows and
read back from the object's data section, never run. They can differ
from the host's: the mixer frame, a 64-bit field, is at offset 8 there
and at 4 on Linux. link.py writes `windows/progress.tsv` and a `progress`
row in `windows/run.txt`, in the Linux run's words ("frames presented N
(first at ...); ...; the game's sound update (its work call) first at N
s, M calls by the end"). The seconds count from Wine's start. The plain start runs the image in
the process link.py starts. The desktop start runs it a few processes
down, as an orphan, and a host that lets a process read only its
descendants' memory (ptrace scope 1, as on this machine) refuses that
read. So link.py makes itself the parent of the run's orphans while a
desktop run goes (prctl's `PR_SET_CHILD_SUBREAPER`, off again after).
link.py only reads the run's memory; it writes nothing to it.

**Samples and watches on Windows (round 327).** `--sample SECONDS` with
`--windows-run` samples the Windows run too, from the same process and
reader (`WindowsSampler`, taken by `WindowsProgressReader`). Every SECONDS
it reads the game time, the game's script threads, each `--watch` value
and, with `--frame`, the frame file's picture: the Linux sampler's
readings, through the same functions (`read_scripts`, `read_watches`).
The globals' addresses come from the image's map (`windows_globals`: the
names outside its code sections, a Microsoft name by its own name and a
C name without its leading underscore), moved to where Wine put the
image. So the same `--watch` specs work in both runs (and the same
`--watch-file`, round 341), for example the player's unit and its place:

    --sample 2 --watch 'unit=g_4e8c24->0x44->0x2c' \
        --watch 'g_4e0300->0x44->8+[unit&0xffff]*12->0x64:float3'

A Wine process is never stopped from here, so the Windows run is read
while it goes: one sample's values are read a moment apart, and the
threads' places are not read from outside (the Linux run stops its
program for them). The files are the Linux run's, in `windows/`:
`samples.tsv` (a row a sample: the seconds, the game time, the picture),
`scripts.tsv`, `watch.tsv` and, with `--script-body`, `script-bodies.txt`
(round 329), and `windows/run.txt` gets the same `samples` rows (game
time, script threads, watched, script bodies). The seconds count from
Wine's start.

**The threads' places at a Windows sample (round 336).** The start-up
can say where every thread is while the program runs (lane 12's round
293, asked by round 335): with `HALO2_PORT_WINDOWS_PLACES_FILE` naming a
file, a thread of its own looks for that file every 50 ms; when the file
is there it writes every other thread's place to the standard error, in
the time limit's lines under `port windows: the threads at request N:
...`, each thread held still only for its own read, and removes the
file. So a sample of a Windows run now reads the threads' places with
nothing stopped from here: link.py's Windows run gives the start-up a
file of the run's folder (`windows/run/places-request`), each sample
makes it (`WindowsPlaceRequests`), and the reader takes the answer
between its reads, when the file is gone (no read waits for it; a
request is given 2 s, and since round 341 twice as long as the last one
after each that gets no answer in time, up to 10 s: on a machine under a
load of 200 a start-up's first three answers all came after 2 s, and
link.py then took it for one that answers none and asked no more; now a
late answer keeps the requests going). A sample whose request was answered has a row a
thread in `samples.tsv`, in the Linux file's columns:

    SECONDS<TAB>0xID[ (main)]<TAB>in the image's code | outside the image<TAB>PLACE<TAB>CALLS<TAB>GAME TIME<TAB>PICTURE

PLACE is the function and offset by the image's map with the object or
library that defines it, or, outside the image, the address with the
DLL or host library the run's process maps there and the offset from its
first byte (from the process's memory map: `0x7bcfcc4c (the DLL
ntdll.dll+0xcc4c)`); CALLS the call chain, read as the Linux samples'
is (above) from the stack words the start-up gives, over the image's own
code bytes (`WindowsCode`, the image file's code sections); a sample
with no answer has one row with no thread, its game time and picture.
`windows/run.txt` gets the Linux run's `samples` rows for the main thread
(its functions by share of samples, the innermost game function: a game
file's object or a keep unit's by the map) and one more, `samples<TAB>
threads' places`, with the requests made and answered; the summary says
"the main thread was in the image's code in N of M" where the Linux
run's says "ran". The lists themselves stay in the run folder's whole
stream (`windows/run/stderr.txt`); `windows/run.log` and the report read
the stream without them (`windows_request_lists`), a line in each one's
place, so the time limit's or a crash's list is read alone. Measured in a
scratch tree with lane 12's round 293 files (not on main yet): a 30 s run
with no game data, `--sample 2`: 16 requests, 15 answered (the last was
made as the time limit ended the run), 7 threads a list, the main thread
in the graphics device's present call under `function_13f10` in 14 of
the 15; `--sample 0.5`, 20 s: 40 of 40, 1,200 frames presented against
1,204 in a run that asked nothing; with the game's data, 60 s,
`--sample 5`: 12 of 12, up to 24 threads a list, the main thread in the
image's code in 5 of 12 (630 frames). With main's start-up, which
reads no such setting, the first three requests get no answer, no more
are made ("3 requests, 0 answered; no more were made: ..."), and the
samples keep round 327's form; the progress reader's first times are the
same (0.31 s in both), since no read waits for an answer. A sample taken
while the request before it is still out asks none. `--sample`'s help
and the summary name the setting; a harness that samples through
`WindowsSampler` itself (port/winplay) gets no request unless it passes
one (the constructor's `requests`), and `take`'s and
`write_samples`' forms are as before for it.

Leave Wine's exception channel off in a run that asks for places, as
link.py's own runs do (`WINEDEBUG` is `-all` there). With it on (`+seh`)
Wine writes four lines for each thread the start-up reads (a trace of its
registers), so a request with 40 threads adds 160 lines, 17 KB, to the
run's standard error (round 341: a 20 s run with
`--sample 2` and that channel on, 11 requests). Lane 6's round 343
counted 321,502 such lines, about 191 a request, in one run of 3,600 s
with a request every 2 s, whose stream came to 193 MB. The answers
themselves are larger still: 79 KB each for 40 threads at the 4,096
stack words a thread link.py asks for, so a long run with many requests
sets `HALO2_PORT_WINDOWS_STACK_WORDS` lower.

**The threads' places at the Windows time limit (round 329).** The
Windows start-up writes where the main thread is when its time limit
comes (`port windows: the main thread at ...; stack: ...`, the image's
return addresses it found on its stack), and, from lane 12's round 284 on,
every thread's place: a line before them (their count and the stack words
each gives, `HALO2_PORT_WINDOWS_STACK_WORDS`, 256 unless set), a line a
thread (its id, the main thread marked, its instruction and stack
pointers, its stack's top and its words from the stack pointer up; or
that it could not be opened or read) and a line after them with the lines
written (port/runtime/test.py's `WINDOWS_THREAD_LINE` is the full form).
link.py's Windows run asks for 4,096 words a thread, the 16 KB the Linux
run reads of each thread at its time limit, unless the environment sets
`HALO2_PORT_WINDOWS_STACK_WORDS` itself: in round 329's first run with
lane 12's start-up, the start-up's own 256 words (1 KB) held four of the
main thread's callers, all in the pixel stage's large frames, where its
own line (the whole stack) held the game's.
link.py reads them from the program's standard error
(`windows_thread_places`) into `windows/run.txt`'s `thread` rows, in the
Linux run's columns (wherever the lines come: since round 334 a line
before them that says "the threads at the crash:" in place of "at the
time limit:" is read the same, and the summary then says "at the crash",
for the start-up's crash report once it writes every thread's place too,
round 334's request to lane 12):

    thread<TAB>ID[ (main)]<TAB>at PLACE<TAB>CALLERS<TAB>DETAIL

PLACE is the function and offset by the image's map, rebased from where
Wine put the image (or `0x... (outside the image)`: a Wine or system
library's code); CALLERS the image's return addresses on its stack,
innermost first and at most 24: the words in the image's range that follow
a call in the image's bytes, as the crash report's are taken (the others
are data or stale); DETAIL the stack pointer, its top and how many words
there were. A thread that could not be read has its reason in the PLACE
column. A `thread` row `count` says the counts before, in and after the
lines disagree, and a row `not read` gives a line saying the places could
not be listed or were not done in time. The summary gives the main
thread's place and its first eight callers. A start-up that writes only
the main thread's line (main before lane 12's round 284) gives one row,
`thread<TAB>main<TAB>at PLACE<TAB>CALLERS<TAB>the main thread's line`.

**At a crash (round 336).** Lane 12's round 293 start-up writes the list
at a crash too (round 334's request), after its crash line and under
"the threads at the crash:", the thread that crashed first, with the
registers the exception left. link.py marks that row (its DETAIL begins
"the thread that crashed, as the exception left it;") and the summary
names it before the main thread: "the threads' places at the crash
(windows/run.txt): 9 threads, up to 4096 stack words each; the thread
that crashed (0x0000027c) at _pad_thread+0x2c0, with the image's return
addresses on its stack (innermost first): ...; the main thread at ...".
The crash line itself gives 16 stack words; the list gives the crashed
thread's words up to the setting, so its callers further out are named
too. Checked end to end in a scratch tree with round 293's files (the
whole game under Wine, no game data, a scratch form of `pad.c` that
writes through a null pointer on its own thread 8 s in, given with
`--windows-source`): exit 3, the `crash` and `stack` rows as before, then
9 `thread` rows: the pad thread first, the main thread in the graphics
device's present call under the game's main loop, the start-up's own
threads, the game's worker and the device's threads. Lists written on
request before the crash (4 in that run, `--sample 2`) are not counted
with it. Until round 293 is on main a crash gives the `crash` and
`stack` rows alone.

**The Windows run's streams (rounds 327 and 328).** `windows/run.log`
keeps the last 20,000 characters of each of the program's streams, as the
Linux `run.log` does, under plain headings (`--- standard output`,
`--- standard error`, and after a desktop start `--- Wine's own standard
error`; `windows_run_log`). The run's folder keeps each stream whole as
the program wrote it: `windows/run/stdout.txt`, `stderr.txt` and
`wine-stderr.txt`, with the carriage returns of a Windows program's lines.
Round 327 also wrote a long stream a second time beside `run.log`
(`windows/run-stderr.txt`), at lane 8's request; lane 8 withdrew it (its
round 333 reads the run folder's files), so round 328 took the second
copy out: it doubled each long stream on disk and added nothing the run
folder lacks. `run.log` holds the program's output as the bytes it wrote
(carriage returns taken out), so the part it keeps is the end of the run
folder's file; a character of several bytes is never cut in two (round
343).

**Where `windows/run.log` cut a stream (round 331, lane 12's request).**
A long standard error lost its first lines in `windows/run.log` (at 4,096
stack words a thread, the start-up's line for the main thread at its time
limit was gone; `run.txt`'s `thread` rows, read from the whole stream,
kept it). The log's headings stay as they are (a harness reads the run
folder's whole streams by them, and needs the part the log keeps to be the
end of the file), so the log's first line now names each stream it cut,
with its length and the run folder's file that keeps it whole
(`windows_log_cut`): "...; run.log keeps the last 20000 characters of each
stream, so only the end of the program's standard error (N characters, M
lines; the whole of it in windows/run/stderr.txt)". `windows/run.txt` gets
the same words in a `log` row (`log`, `cut`, the words, `run.log`) and the
link's summary line has them too. Nothing is said when every stream fits.

**The Windows step comes first (round 322, asked for by the window's
lane).** The Windows link (and its run under Wine, with `--windows-run`)
now comes right after the Linux link and its lists, before the Linux run:
with `--run 3600 --windows` the Windows image was made only after the
hour's run. The summary's lines are where they were.

**`--reuse` keeps the Windows objects too (round 322, asked for by lane
6).** Every `--windows` link compiled all 1,828 game files for the
Windows target again (95 s on lane 6's host), `--reuse` or not. Now each
Windows object (`windows/obj/`, the keep units' `windows/keep/`, the port
files' `windows/port/`) has a record beside it, `<object>.cmd`: the
command that built it (the object's own path left out, a path under the
tag's folder written from the folder), the port file's kind of build (the
stand-in headers' second try among them), and for a keep unit, which
every link writes again, the hash of its text. With `--reuse` the
`windows/` folder keeps those three folders (everything else in it is
made again), and an object is kept when its record names this link's
command and it is no older than its source, the source files that
includes by name and every header (with the source files a header
includes by name: six of include/'s headers include a src/ `.cpp`, so a
change there remakes what includes the header); the summary's first
Windows line counts them ("objects kept from an earlier build (--reuse):
N (game N, keep units N, port N)"). The start-up's two objects, the import
libraries and the images are made again each time.

**The image's resources (lane 12's round 299).** The start-up's object
carries the program's manifest, and `lld-link` takes the resources of one
object only. So link.py adds no resource object of its own: an icon or
another setting of the image goes into `port/runtime/windows/start.c`.

**And the Linux link's own objects (round 343).** Until then `--reuse`
kept the game's objects alone in the Linux link: every link built the
port's 73 files again, one after another (40 s of a 142 s link that had
nothing to compile), and the 46 generated units (17 s), and wrote the
renamed copy of each object (`link-objects/`, 12 s). Now the port's
objects (`obj/port/`) and the units' (`keep/`) have the same record beside
them and are kept by the same rule, so a change to a port file builds that
file alone, and a change to a header builds what it built before; a
renamed copy is kept while its object and the names it gets are the same.
What has to be built is built `--jobs` at once. An object whose file no
longer compiles is deleted with its record. The summary counts what was
kept ("port sources: 73 built of 73, 73 of them kept from an earlier build
(--reuse)").

A link also reads every object's symbols two or three times. It started
`nm` and `readelf` for each (some 7,600 processes, 21 s of the same link);
link.py now reads the object files itself (`elf_symbols`), and leaves to
the tools what it does not read as they do (a COFF object, and in GCC's
link the 43 objects that name a constructor's group). Over the objects of
the three links and the optimised build, 6,909 of them, every name, type
and size is the tools' own.

Relinks of the port's compiler with nothing to compile (`--reuse`, 8 jobs,
no run of the image), by round 342's link.py and this one in turn, under
a load of 160 to 180 on 32 processors:

| Relink | Round 342 | Round 343 |
| --- | --- | --- |
| first pair | 124 s | 46 s |
| second pair | 110 s | 38 s |

The program is the same: what the loader takes from it is, byte for byte,
that of one built with nothing kept, but for the build ID the linker gives
each link.

**What a relink reads and asks (round 344).** Two things took most of
what was left:

- *The threads waited for each other.* Whether an object can be kept is a
  few reads and a comparison, and the questions went to the same pool of
  threads as the compiles. Python runs one thread at a time, and a thread
  that comes back from a read waits for its turn, so eight threads took
  many times as long as one: 6.3 s and 1.1 s for the game's objects,
  12.3 s and 0.8 s for the renamed copies. Now the questions are asked on
  one thread, and only what has to be built goes to the pool
  (`kept_or_built`). The objects' symbols are read the same way, each
  object once a link. On Windows the names of the port's objects and the
  keep units come from one start of the name reader, not one for each.
- *The sources' text was read whole.* The lists say where each name is
  defined and declared, which link.py reads from the text of 2,437 files
  (7 to 13 s), and it read the headers again for every file that includes
  them (3 to 6 s). What it found in each file now stays in the tag's
  folder (`source-index.json`), and with `--reuse` a file whose text is
  the same, by its hash and not by its time, is not read through again. A
  changed link.py reads everything anew. Without `--reuse` the record is
  written and not used.

The compiler command a port folder names is also read once a folder; it
was read once for each of the folder's files (4 to 6 s of every link,
kept objects or not).

Relinks of the port's compiler with nothing to compile (`--reuse`, 8 jobs,
no run of the image), by round 343's link.py and this one in turn, under
a load of 90 to 160 on 32 processors:

| Relink | Round 343 | Round 344 |
| --- | --- | --- |
| the Linux image, two pairs | 40 and 28 s | 9 and 9 s |
| with both Windows images, two pairs | 38 and 34 s | 17 and 13 s |

GCC's link has 1,489 files it cannot compile, which every link tried
again until round 345 (below). Everything the old and the
new link.py write for one tag is the same, file for file (13,499 files
with the Windows link), but for time stamps and the order of the "kept"
lines in `windows/link.log`.
**And GCC's relink (round 345).** Two things were done again at every
relink of GCC's link:

- *The files it cannot compile.* With `--reuse` a refused file is now
  handled like an object: the log of its last try is the answer while the
  source, every header and the command are the same (`game_compile`). The
  summary counts them ("refused files not tried again"), and their errors
  are listed as before. Only a refusal the source explains is kept: both
  compiles ended with a compiler's own error status and named a place in a
  file of the tree. A compiler that was killed, ran out of memory or room or
  failed in itself, and a header that was not found, are tried again at the
  next link.
- *The debug information.* Each file that compiles was compiled once more
  to read its globals' types. What was read stays in `dbg/` beside a record
  of the command, kept by the same rule, and is read anew when link.py
  changes.

Relinks with nothing to compile (`--reuse`, 8 jobs, no run of the image), by
round 344's link.py and this one in turn, under a load of 88 to 93 on 32
processors:

| Relink | Round 344 | Round 345 |
| --- | --- | --- |
| GCC's link, two pairs | 29 and 28 s | 9 and 9 s |
| the port's compiler, two pairs | 8 and 9 s | 9 and 9 s |

What the two write for one tag is the same, file for file, but for the new
list, the new lines of the summary, the records' times and the last line of a
refused file's log. The linkers' own time is 2 to 2.5 s of a relink.
`link_test.py`'s `refused` check covers both.
One fault came up in the reading and is mended: a function's `@retail`
address, which the lists use for a missing name with no address in it, was
the one of the function before it. Each mark now belongs to the first
definition after it; all 7,527 functions named by their address agree with
their mark, where 3 of 6,562 did. No list of the three links changed.

`link_test.py`'s `reuse` check covers the port's objects, `symbols` the
reader and the renamed copies, and `sources` the record of the text and
the questions' order.

**A port file left out fails its link (round 323, asked for by lane 6).**
A port file that does not compile was left out of its link, and the link
went on: the Windows link named it only inside the long line that counts
the port's files, the Linux link inside the list of every port file, and
link.py ended with status 0. An image without the file can link with no
name missing, when the file only registers a start-up step that no one
calls by name: lane 6's round 329 ran a Windows image that lacked the
physics start-up loader that way. Now:

- every link names each port file it leaves out, with the place and text
  of the compiler's first error: a summary line of its own ("port files
  left out of the Windows link: 1 DO NOT COMPILE: FILE (FILE:LINE:
  message) ..."), a last line "failed: ...", and `port-left-out.tsv`
  (link, file, why, whether it fails the link, the error's place and text,
  the log); `windows/port-files.tsv` gives the place too, and the compiler's
  whole output is in `windows/port/<file>.log` (the Linux link's in
  `obj/port/<file>.log`);
- the step fails: the Windows image is not linked ("windows link: failed,
  not linked: ..."; no image of an earlier link of the tag stays either,
  with or without `--reuse`) and is not run; for the Linux link the run
  image is not linked or run (a stale `image-run.elf`, `run.txt` and
  `run.log` are deleted), while the object-only link and its lists are
  still written, since they show what the missing file costs; link.py
  exits with status 3 after its lists (Ctrl+C's 130 comes first);
- `--allow-left-out` lets a link go on without the file, as before, with
  the same lines (they then say the flag allowed it) and status 0. The
  compiler layer's file and the runtime's own Windows files are needed by
  every Windows image, whatever the flag;
- files left out by rule fail nothing and are listed in
  `port-left-out.tsv` with the rule, counted in the summary: a test by its
  name (`*_test.*`, `*_test_*.*`), a file outside the link's folders
  (`port/<folder>/` only; the Windows start-up's parts, a folder deeper,
  are in the Windows link and out of the Linux one), and in a Windows
  link the runtime's files that are not in its Windows list.

`--windows-source PORTFILE=FILE` with a FILE that does not compile shows
the failure on any tree (`link_test.py`'s `leftout` check holds the list's
rules and words on files it makes).

**A scratch form of a port file in the Linux link (`--source`, round 324,
asked for by lane 11).** `--source PORTFILE=FILE` builds FILE in
PORTFILE's place in the Linux link and its run, as `--windows-source`
does for the Windows image: a lane can link and run the game with a form
of its file that is not in the tree, and the tree is not changed.
PORTFILE is named from the tree's root and must be a file the Linux link
takes (a C or C++ file in a folder of `port/`, no test); FILE is named
from where link.py was started, or by its whole path, and must end as
PORTFILE does (the ending picks the command). FILE is built with
PORTFILE's own command and under its object name, with PORTFILE's folder
in reach of its quoted includes (`-iquote`), so a form that lies
elsewhere still finds its folder's headers. (Until round 339 the folder
was a plain include path, in front of the host's headers too: a form of
`port/compat/msvc_runtime.c`, whose folder's headers are named as the C
library's, read those in the host's place and did not compile, so that
one file could not be tried from a form. `--windows-source` had the same
flag and has the same change.) The option can be given once for each file. A pair
link.py cannot take stops it before anything is built, with the reason
(a test, a file the link does not take, a FILE that is not there, a pair
given twice, another ending). The summary and the first lines say which
form was built ("  PORTFILE built from FILE in its place (--source)"),
`results.json`'s row of the port file has `built_from`, and the log is
the port file's (`obj/port/<file>.log`). A form that does not compile is
a port file left out: it fails the link by name unless
`--allow-left-out`, and the error's place is the form's. `--reach` reads
the form. What link.py reads as text and not through the compiler (the
stand-ins `port/link/stand_ins.cpp` offers) it still reads from the
tree's file. The Windows link of the same command takes the tree's file:
give it the form with `--windows-source` too if it should have it.
`link_test.py`'s `source` check holds the pairs' rules on a made-up tree
and builds one of this tree's port files from a form.

**The start-up loader on Windows (round 324).** `port/library/startup.c`
(Codex lane B's; it reads the physics library's start-up values from the
player's own executable when the program starts) was written for the
Linux host and did not compile for Windows, so from round 323's rule
every `--windows` link of main failed on it. It has a Windows form now,
in the same file: the Windows build reads its C and POSIX headers as the
runtime's host layer (`port/runtime/windows/`), which has `open`,
`read`, `lseek` and `fstat`; what the loader needed beyond those is in
the file itself, under `_WIN32`:

- the file in the drive's folder is opened by its joined name (the host
  layer has no open relative to a folder); a folder that is missing or
  is a file opens nothing either way;
- a read at an offset sets the file's position and reads (only the
  start-up routine holds the file, from its open to its close);
- an open never waits there, so the flag that says so on Linux is 0; a
  file is regular when its type bits say so; `memchr` is the C library
  DLL's own, declared in the file.

Since round 327 the file reads at an offset with `pread` in both builds:
lane 12's host layer, now on main, has `pread` (it moves the file's
position and puts it back), the flag, the type test and `memchr`, so the
file's own Windows read and its three Windows names are gone. Only the
open in the drive's folder keeps a Windows form. Both builds pass the
loader's 33 cases (`port/library/test.py`; `library_windows_test.py`,
with each C library DLL).

The checks, the order of the reads, the one message and the rule that
nothing is changed unless every read succeeded are the same lines of code
in both builds. The values are the player's own: the loader copies them
into the game's variables and nowhere else, and no test prints, logs,
writes or compares them (the fixtures make their own files from made-up
bytes). `port/library/test.py` runs the loader's cases on the Linux
build as before. `port/link/library_windows_test.py` runs the same cases
(`port/library/startup_test.py`'s, unchanged) on a Windows build under
Wine: the loader compiled with warnings as errors, its fixture and the
five game files it needs as game objects for the msvc target, the
runtime's host layer, the compiler layer's runtime and the port's
Windows start-up, linked with each C library DLL (msvcrt, ucrtbase). Each
case starts the program through a small launcher that turns the two
path variables into Windows paths and takes the carriage returns out of
the program's error text (a Windows program ends a line with two
characters), so the cases compare the same bytes as on Linux. Wine is
never stopped from there: a program that outlives a case's time limit is
left to end by itself.

**The library's tests on a Windows build (`library_windows_test.py`,
round 324).** The same script builds and runs the library's other three
families as Windows programs too: the movie decoder's calls, the
compression and the network page allocator, each with the fixture, the
game files and the support files `port/library/test.py` links on Linux
(its own tables of files; the lists inside its two measure functions
are copied in the script and must follow them). `--family NAME` picks
one, `--windows-library` one C library DLL, `--build-only` stops after
the links (no Wine needed), `--host-fp folder` builds the C files with
their owners' commands as they are (by default they get link.py's SSE2
rule, as the Windows step's are since round 330: "The port's C files in
SSE2", below). A family passes when its program ends with
status 0, its last line is DONE and no line says FAIL; the script's
last line is the total (174 checks for each C library DLL at round 324;
175 since main's round 641 added the page fixture's delete check, which
the Linux build counts with its two link checks as 177). Three things
differ from the Linux build, for the object format's sake:

- The Linux link drops every section nothing reaches and then lacks no
  name. `lld-link` drops them too but still reports a name only dropped
  code uses, so the links allow missing names, as the whole game's
  Windows link does. A missing name stands at address zero, so a check
  that reached one would stop with the start-up's crash report and fail.
- A name a library file and a fixture's file both define (the page
  allocator's table of virtual functions, weak in the game's file on
  Linux) is the library's: its objects come first and the link keeps the
  first definition. Any other pair fails the family.
- Since round 327, the page fixture's count of the game's scalar delete
  (main's Codex lane B round 641, "holder releases its allocator through
  scalar delete once"). On Linux the fixture is linked with the linker's
  `--wrap` of that name; `lld-link` has no wrap for a Microsoft name, so
  the link's copies of the objects are renamed to the same effect
  (`wrap_copies`): the two objects that call the delete (the library's
  file and the fixture's factory) call the fixture's observer, and the
  observer's call of the real delete calls the name. Without it, that
  check failed on both C library DLLs at this round's start (48 passed,
  1 failed); with it, 49 pass on each. The copies are made with LLVM's
  object copier, from the package the Windows link's other tools come from
  (`llvm-objcopy`, found under its versioned name too), or with the
  system's where that one is missing. Until round 355 it was the system's
  alone, which on some systems is built without the Windows object format:
  there the test stopped as not built. Each is tried on one object first,
  and the script says what each answered when neither can do it.

The check that every name the library's files define is one the game's
files name leaves out the names a Windows object gives the compiler's
own constants (a string's bytes, a vector of numbers), which an ELF
object keeps private. Two controls, in a scratch copy: with one modulus
of the checksum changed the compression family fails by its check's name
(70 passed, 1 failed), and without the two variables made visible the
movie family stops at the first read of one (the crash report, status 3).

**The crash report's callers (round 322, asked for by lane 6).** The
Windows start-up's crash line lists the top words of the stack; every one
inside the image used to be named as a caller, stale words and data among
them. Now only a word that the image's own bytes show follows a call
instruction (a call to a relative address, or through a register or
memory in each of its forms: `follows_call`, reading the image through its
section table, `pe_reader`) is named; `run.txt` has one `stack` row for
each, and one `left out` row with the count of the others. A fault
outside the image (in a system DLL) no longer takes the first stack word
as its own place.

`--windows-desktop [WxH]` (with `--windows-run`; round 321, asked for by
the window's lane) starts the image on a desktop of Wine's own with no
display driver, `explorer /desktop=NAME,WxH,null` (default 1920x1080),
where the program's windows open, take drawing and get their messages,
and nothing reaches a display: `DISPLAY` and `WAYLAND_DISPLAY` are taken
out of the run's environment. A program started so has no standard
output or error its starter can read, so the start goes through a batch
file (`windows/run/start.bat`) that sends the image's output to the files
the plain start writes (`windows/run/stdout.txt`, `stderr.txt`) and its
exit status to `windows/run/status.txt`; Wine's explorer returns when the
batch has ended, and link.py still waits for that file, up to the time
limit and 300 s more, and stops nothing. `run.log`'s first line names the
desktop, the program's whole status and the explorer's, and `run.txt` has
a `desktop` row. The rest of the run (stand-ins, drives, frame file,
where it stopped) is the plain start's. With `HALO2_PORT_WINDOW=1` the
window (`port/window/`) opens there through Windows's own calls once the
graphics device hands it frames (lane 4's call); on Wine's ordinary
desktop it cannot open when the host has no display, and on a host
with a display it would open on that display.

Round 321 measured it on main (the msvcrt image, 0 stand-ins, Wine 10.0,
no display variable in any run). Without data, 30 s: the start-up
finished and the program ended itself at its time limit (status
0x00000005, 33.5 s), as the plain start does. With the game's data,
`HALO2_PORT_WINDOW=1 HALO2_PORT_WINDOW_SCALE=2` and a scratch copy of
`port/graphics/graphics_target.c` with the call `port/window/README.md`
asks lane 4 for (built in its place with `--windows-source`; nothing of
it is in the tree), 150 s: on the desktop with no display driver the
window opened through Windows's own window calls (the library's DLL is
not there), 1280 x 960, the keyboard and mouse as port 0's gamepad, and
showed 150 frames; on Wine's ordinary desktop the same image said its one
line ("no display: the system could not open a window") and ran on
without one. Each run ended itself at 150 s with status 5. The newest
frame moves with the machine's load (the game under Wine is near one
frame a second here): about 31,700 of its pixels lit in the first pair
of runs, and in the End's pair, at a lower load, the title screen with
every pixel lit (3,398 and 3,239 colours); the data folder's listing was
the same before and after.

`--windows-source PORTFILE=FILE` builds a scratch form of a port file in
its place, to measure a file that has no Windows build yet without
changing it. Since round 338 (lane 6's question of its round 341) it may
name the start-up's own files too, `port/runtime/windows/start.c` and its
part for each C library DLL, which link.py builds itself in its step 3;
`port/probe.py`'s own Windows builds (its `windows_start_objects`) and
`port/runtime/test.py`'s still take the tree's files.

**A name the port's own files refer to that an image lacks fails the
Windows step (round 338, lane 6's request of its round 341).** On main
fe77423b9 two images linked with a thread-local variable's names missing,
link.py exited 0 and said so only inside the image's long line, and both
faulted at their first read of it. Now each such name gets a line of its
own under its image's line (`    missing from image-msvcrt.exe: NAME
(GROUP), referred to by port/...; where it is defined`), the summary ends
with `windows link: failed, names missing: N names ...`, the Windows run
(`--windows-run`) is not made, and link.py exits with 4 after its lists
(an interrupt's 130 and a left-out file's 3 come first). `--allow-missing`
lets the step go on as before (the lines stay, the last one says the flag
let it go on). A name only game objects refer to fails nothing: the run
gives it a stand-in, as before; `windows/undefined.tsv` lists every name
missing either way. `results.json` has `windows_missing` (the names) and
`windows_missing_fails`. link_test.py's `winmissing` check covers the
lines and the status words on made-up rows. (Status 6 comes last: a name that
has to be joined to a record and cannot be, "Names inside another object"
below.)

A tree whose probe or runtime test lacks one of the names above gets one
line saying which, and no Windows link (main before lane 12's round 266
landed: `windows_decorated_libraries` and the three start-up names; main
has them since 2026-12-14). The
mode needs the port's compiler (`--compiler clang`, the msvc-elf target),
whose keep units and groups it uses. `link_test.py`'s windows check covers
the mode's own parts with no Windows program run.

Round 308's numbers, in a preview tree (main with lane 12's round 266
port files laid over it): 1,826 game objects, 46 keep units in place of
their files' objects, 49 of the port's 52 files built for Windows; both
images link (7,828,992 bytes); **31 names missing with either C library**,
all the platform's: 14 that `port/graphics/graphics_memory.c` defines on
Linux (it needs `<sys/mman.h>`) and 17 that
`port/graphics/graphics_vulkan.c` does (its size checks of the backend's
structures fail for the Windows target); 1 name defined twice, by a port
file and a game file (the network page allocator's table of virtual
functions, the port's kept); 46 of 46 namesakes defined by the port's
objects, none imported. The run under Wine finishes the start-up, enters
the game's main function and stops 0.4 s in at the first missing function:
`port_format_linear_of`, called from the graphics device's frame buffer
creation. The third port file with no Windows build, the runtime's Linux
gamepad backend, is not in the runtime's Windows list and has a Windows
twin.

Round 310's numbers, on main (the first round with lane 12's round 266
there): 1,826 game objects, 46 keep units in place of their files'
objects, 53 of the port's 54 files built for Windows (the one without a
Windows build is the runtime's Linux gamepad backend, which has a Windows
twin); both images link (msvcrt 8,004,096 bytes, ucrtbase 8,004,608);
**0 names missing with either C library** (round 308's 31 of the graphics
memory and Vulkan files are gone with lane 4's round 341); 1 name defined
twice, by a port file and a game file (the network page allocator's table
of virtual functions, the port's kept); 46 of 46 namesakes defined by the
port's objects, none imported.

**The run's own output.** `run.log` keeps the last 20,000 characters of
the run's standard output and of its standard error. A stream longer than
that is also written whole, `run-stdout.txt` or `run-stderr.txt`, each
byte as the run wrote it, and `run.txt` names the file with its count of
lines. The Windows run's streams are whole in its run folder,
`windows/run/` ("The Windows run's streams", above). That is how a scratch root's measurement prints (round 306: a line
for each biped physics step with the unit's contacts) come back from a
long run.

The compile command is the probe's (`port/probe.py`'s `command()`, with its
defaults: gnu++11, the fastcall default and the whole game's build,
`GAME_BUILD=1`, for clang), with `-c -o` in place of `-fsyntax-only`. Options: `--tag` (output folder under `build/port/`),
`--jobs` (default 8; 0: one for each processor), `--files`, `--compiler gcc|clang`, `--target` (a
target port/probe.py names, or a triple), `--std` and `--cc` (passed to the
probe's command), `--host-headers`, `--port-flags` (adds `-fcheck-new
-fno-rtti -fno-exceptions` where the probe's command lacks them, as GCC's
does), `--gcc-probe-flags` (GCC: builds the objects with the probe's
command alone; since round 319 a GCC link adds `GCC_OBJECT_FLAGS` to its
objects, "GCC's objects" below), `--game-build` (defines `GAME_BUILD=1` with GCC too; clang's command
has it already), `--no-game-build` (clang: leaves it out, as the checker's
build does), `--define` (reaches the port's C files as well as every C++
file, so a switch such as port/online's native one is on in all of its
files), `--flag` (to measure a proposed flag, C++ files only), `--compare
TAG`, `--no-keep-inline`, `--online-native` (port/online's native families
too; the same as `--define PORT_ONLINE_NATIVE`), `--run [SECONDS]`,
`--run-through`, `--fake-objects`, `--port-root DIR` (below; the Windows
run takes it too, "The Windows run's drives" above),
`--trace-files` (the run under strace: every file it opens, by drive,
`files.tsv`), `--stack-words N` (how many stack words a fault report lists,
default 64), `--stack-limit KB` (round 334: the run's soft stack limit, set
for the run alone, at least 64; the main thread's stack grows no further and
so a game run that goes deeper ends at a stack overflow and its
report shows: "A stack overflow", below; the threads started without a size
of their own had that size too until round 358, and have 2 MB since), `--press`, `--pad-script`, `--sample`, `--watch`, `--watch-file` and `--frame` (above),
`--keep-run-files`, `--count-calls` (a counting entry in front of each C
runtime call of the game's objects; with `--run`, how often the game made
each: below, "The game's C runtime calls"), `--port-opt LEVEL` (the port's own C files, the
graphics device's software pixel stage among them, at `-O<LEVEL>` in place
of the `-O1` their folders' commands name; the game's files keep the
probe's command; for long data runs, below), `--port-flag=FLAG` (round 353: a
compiler flag for the port's own C files alone, after their folder's; the
opposite of `--flag`, for a Linux program whose port files check themselves:
"What only a run shows", below), `--host-fp sse|folder` (the
port's own C files in SSE2 arithmetic, the default since round 328 on
Linux and round 330 in the Windows build, or with each owner's command
as it is: "The port's C files in SSE2", below), `--game-opt 1|2|3|s` (the
game's files optimised, with the flags that keep what the game's source
relies on; below, "An optimised game build"), `--loops` (the loops only
another thread, or nothing, can end; `--game-opt` turns it on), `--reach`
(clang: the variables code reads or writes past the end of; below,
"Variables shorter than their use"),
`--no-global-stand-ins`, `--stand-in NAME` (a stand-in for a game
global nothing in the source sets, from `port/link/stand_ins.cpp`:
below, "Stand-ins a run asks for"), `--no-rename` (to measure what the
renamed link fixes), `--no-linux-names` and `--no-member-tables` (to
measure what the bridge and the replaced tables of a Linux-named link fix,
"Linux names (the bridge)" below), `--no-join` and `--allow-apart` (the
globals whose address lies inside another file's record, "Names inside
another object" below), `--no-host-link`, `--no-types`, `--reuse`,
`--source PORTFILE=FILE` (a scratch form of a port file in the Linux link,
below), `--windows`, `--windows-library NAME`, `--windows-dlls DIR`,
`--windows-source PORTFILE=FILE`, `--windows-run [SECONDS]`,
`--allow-missing` and `--windows-desktop [WxH]` (the Windows image,
below), `--sample-chains all|main|none` (whose call chains the samples
work out, below), `--sample-command 'PROGRAM [ARGUMENTS]'` (a program called
after each sample, below) and `--sample-module 'FILE [WORDS]'` (a Python
file whose `sample` function is called then with what the sample read,
below). Without
port/probe.py it uses a copy of the probe's GCC command.

What it writes under `build/port/<tag>/`:

| File | What it holds |
| --- | --- |
| `obj/` | one object and one log per file (the log's first line the command, which `--reuse` compares with the object's own path left out); `obj/port/` the port's own code |
| `keep/`, `keep.tsv` | the generated units that keep inline-only functions, and which function each kept, in which form (below) |
| `link-objects/` | the objects as linked whose names carry `@`, with it replaced (below): every object in a Microsoft-named link, the port's own objects that name a Microsoft name in a Linux-named one, and there also the game objects that define a global the port replaces (that definition made weak) |
| `undefined.tsv` | every name the image lacks: symbol, objects that reference it, group, where it is or is not defined |
| `platform-todo.tsv` | the platform names ranked by how many objects reference them, with the calling convention the game calls each with, and (in a Linux-named link) the Microsoft name under which the port's own code already defines each |
| `platform-by-header.tsv` | the same names by the port header that declares them |
| `duplicates.tsv` | names two or more objects define (strongly; weak data of two sizes; weak data a strong definition of another size overrides), with sizes, definition sites and the size the image kept; a port file's weak fallback function that another port file's strong function replaces is not listed (round 333: `port_raster_finish` in port/graphics, whose C name has no parameter list, was read as data) |
| `type-clashes.tsv` | globals (and, with Microsoft names, functions) whose objects disagree on the type |
| `type-clashes-text.tsv` | the same question from the source text of every file, compiled or not |
| `codegen-fail.txt` | files the probe accepts that do not compile to an object |
| `inside.tsv`, `inside/` | every global whose retail address lies inside another object: joined to it, left apart, a constant, or not to be joined, each with why and with its state in `port/link/inside_known.tsv` (below, "Names inside another object"); the folder holds the link's copies of the objects this changes |
| `past.tsv` | every place the unoptimised objects name before a variable or past the end its largest definition declares: the variable, its bytes, the place, the file and the section ("Past a variable's end", below); no file when there is none |
| `bodies.tsv` | the port's compiler, unoptimised: the inline functions and class tables two or more objects define, of which the linker keeps the first without a word, whose definitions do not hold the same: each form's size and files, the file whose definition the link keeps, and the row held to `port/link/names_known.tsv` (below, "One name, two meanings"); another link writes the head line alone, and the summary says why |
| `alignment.tsv` | every global at 16 bytes or more in its object, and any global whose image address does not keep its object's alignment (below, "Data alignment"), with its file, section and image address |
| `port-resolved.tsv` | names the game needs that the port's own code defines |
| `shadows.tsv` | names a game object or the port's code defines that the host's runtime also defines |
| `linux-names.tsv`, `linux-names/` | in a Linux-named link: every name the game calls that the port defines under a Microsoft name only, what it was checked against, and whether it was bridged (below, "Linux names (the bridge)"); the units that checked them and the jumps |
| `replaced.tsv` | in a Linux-named link: each game global a port object replaces, the port file that does, the game objects whose own definition was made weak, and whose definition the image points at (below) |
| `runtime-calls.tsv`, `count/` | the C runtime functions the game's objects call that no game object defines: where each one's definition for the game comes from (`port/link/game_runtime.c`, or the host's library), the game and port objects that name it, and with `--count-calls --run` the game's calls of it in the run and the second of the first; then the runtime and helper names only the port's own code calls; `count/` the counting entries (below, "The game's C runtime calls") |
| `image.elf`, `link.log` | the image, objects only |
| `image-host.elf`, `host-link.log`, `host-check.tsv` | the second link, with the host's start-up code and libraries, and where it disagrees with the groups |
| `stand-ins.s`, `image-run.elf`, `run-link.log` | the third link (the second plus a stand-in for every missing function and global) |
| `image-run.elf.debug` | the run image's debug information, which a debugger finds beside the image by itself (round 342; "The program's size and its start", below) |
| `globals.tsv`, `globals/` | the missing globals: each one's size, how it was sized (and in which file, when the first file that uses it leaves its type incomplete), and the declaration a game file using it sees; the units that measured them |
| `fake-objects.tsv` | with `--fake-objects`: the creating calls and where their pointer-to-pointer arguments are |
| `run/`, `run/root/` | with `--run`: the run's folder, and the folder its console drives map to (each drive a folder named by its letter; the drive folders the run made are deleted once `run.txt` has their numbers, unless `--keep-run-files`) |
| `run/frame.bmp`, `frame-counts.tsv` | with `--frame`: the frame file and its counts file, deleted once `run.txt` has their numbers unless `--keep-run-files`; a copy of the counts |
| `run/gamepad-script.txt` | with `--press`: the presses as the runtime's scripted gamepad reads them |
| `samples.tsv`, `scripts.tsv`, `watch.tsv`, `script-bodies.txt` | with `--sample`: each thread's place and call chain at each sample (with the game time and the picture), the game's script threads' changes, (`--watch`) the watched values' changes, and (`--script-body`, round 329) the whole bodies of the scripts asked for by index |
| `watch-added.tsv` | with `--sample`, when watches were added while the run went (`--watch-file`, `view.watch`; round 341): each one with the seconds and whether it can be read, or why not, written as it came (in `windows/` for the Windows run) |
| `sample-command.log`, `sample-module.log` | with `--sample-command` (round 338): each call's arguments, output and status; with `--sample-module` (round 339): the file's own lines (`view.say`) and the calls that raised, with their tracebacks |
| `run-stdout.txt`, `run-stderr.txt` | with `--run`, when a stream is longer than `run.log` keeps (its last 20,000 characters): the whole of it, each byte as the run wrote it (the prints a scratch root adds to the game's code); deleted by a later run of the tag whose stream fits |
| `run.log`, `run.txt`, `run-order.tsv` | with `--run`: the run's output, where it stopped (the code addresses on its stack; at a fault, what kind of access, or for a fault with no address the faulting instruction; at the time limit, every thread, what it waited in and the image's code on its stack), the files it opened (with `--trace-files`), what it left in each drive, and (`--run-through`) the missing functions in the order the game first calls them |
| `progress.tsv`, `progress/` | with `--run`: what the run reached, read from the port's devices while it ran: frames presented, clears, immediate primitives, draw calls (lane 4's device) and the sound mixer's frame (lane B's), a row each time one changed; and the helpers that measured the fields' offsets |
| `files.tsv`, `files-trace.txt` | with `--run --trace-files`: every file the run opened by name in a console drive's folder (the root's, or one a `HALO2_PORT_DRIVE_<LETTER>` names), with its opens, failed opens and opens for writing, its size and whether it is a file or a folder; and strace's record (paths, flags and results; nothing a file holds) |
| `loops.tsv` | with `--loops` or `--game-opt` (not with `--no-loops`): the loops of the game's objects, with no call in them, that only another thread's write can end (`wait`) or nothing can (`endless`) (below, "An optimised game build") |
| `reach.tsv` | with `--reach`: the locals, by-value parameters and globals that code reads or writes past the end of through their address: size, last byte reached, where, the calls that lead there, for a global what the image keeps after it, and the row held to `port/link/reach_known.tsv` (listed and why, new, or reached farther; below, "Variables shorter than their use") |
| `signatures.tsv` | with `--reach`: the functions a caller passes or is answered another way than the definition says, and the globals a file declares larger than they are defined, each row held to `port/link/names_known.tsv` (below, "One name, two meanings") |
| `dbg/` | GCC's link: what the debug information of each file says of its globals' types (`type-clashes.tsv`'s source), with a record of the command, for the next link with `--reuse` (round 345) |
| `compare.txt` | with `--compare`: files that now build or no longer build, names new and gone; with loop lists on both sides, the waits that are endless now and the endless loops that are gone |
| `windows/` | with `--windows`: `obj/`, `keep/` and `port/` (the COFF objects of the game's files, the keep units and the port's own code), the import libraries and their definition files, `image-<library>.exe` with its map and `link-<library>.log` for each C library DLL, `undefined.tsv` (every name an image lacks, in the groups above, with the library it is missing with), `duplicates.tsv` (names defined twice and which definition the image kept), `port-files.tsv` (how each port file was built for Windows, or why not), `codegen-fail.txt`, `link.log` (every command and its output), `work-call/` (the counting entry in front of the game's sound work call and the copies of its callers, round 326); with `--windows-run` also `stand-ins.c`, `image-run-<library>.exe`, `run.log`, `run.txt`, `progress.tsv` (the devices' counters and the sound work calls while it ran) and `progress/` (the tables of the fields' offsets, compiled for Windows), `run/stdout.txt`, `run/stderr.txt` (the program's streams whole; `run.log` keeps each one's last 20,000 characters), `run/root/` (its console drives, unless `--port-root` names another folder; what the run made there is deleted after it unless `--keep-run-files`), with `--sample` `samples.tsv`, `scripts.tsv` and `watch.tsv` (round 327) and `script-bodies.txt` (`--script-body`, round 329), and with `--windows-desktop` `run/start.bat`, `run/status.txt` and Wine's own output (`run/wine-stdout.txt`, `run/wine-stderr.txt`) |
| `port-left-out.tsv` | every port file a link of this run leaves out, the failing ones first: one that does not compile (the Linux link's, and with `--windows` the Windows link's), with the place and text of the compiler's first error and its log, which fails its link unless `--allow-left-out`; and the files left out by rule (tests, files outside the link's folders, the runtime's Linux-only files in a Windows link) |
| `source-index.json` | what link.py read in the text of each source file and header, with the text's hash, for the next link with `--reuse` (round 344; "And the Linux link's own objects", above) |
| `summary.txt`, `results.json` | what is printed, and every file's status |

Groups, decided only by where each name is or is not defined:
game-not-compiled (its definition is in a file that does not compile yet),
game-other-signature, game-not-emitted (defined in a built file whose object
does not define it: `#if GAME_BUILD`, static in its file, or inline where no
generated unit could keep it), game-no-source, platform (declared under
port/platform or port/compat, a library function in config/functions.csv, a
member of a scope the game only declares locally, or declared by no game
file), runtime (the host's 32-bit C and C++ libraries define it, by `nm
-D`), compiler-helper (the compiler's support libraries or the linker
define it). The host link checks the grouping: every name grouped runtime
or compiler-helper must be resolved by it and every other name must not;
`host-check.tsv` lists any name where they disagree. `undefined.tsv`'s
last column (since round 318) says who names each one: `game` (game objects
only), `game, port` (both) or `port` (only the port's own code, which calls
its host library as any host program does). The summary counts the names
game objects name, by group, and `--compare` lists those new and gone.

The port's own code joins every link: every `*.c` and `*.cpp` file of
every folder of `port/` (the compiler layer, the platform layer, the
runtimes and devices: `port/runtime`, `port/graphics`, `port/sound` and
`port/library` today, `port/online` and `port/link`: its start-up
`start.cpp`, the end of a timed run `time_limit.c` (round 319), the
scripted gamepad `pad.c`, the stand-ins `stand_ins.cpp`, empty unless
`--stand-in` asks, and the threads' alternate signal stacks
`thread_start.c`, round 335: "Every thread the port's code starts",
below, and since round 336 the host libraries' threads too), so a new
folder
joins without a change to link.py (lane B's sound device and library
calls joined this way when they reached main: 42 port files in all).
Tests are left out: `*_test.*` and their helpers `*_test_*.*`
(port/online's `online_native_test_host.c`). Only a folder's own files
join (`port/<folder>/*.c`, `*.cpp`): a file one folder deeper
(`port/<folder>/<sub>/`) stays out of the image, the place for a host
tool of a lane's that must not be linked into the game (lane 2's
sampler is kept there for that reason). C files are built for the
host's ABI with the compiler and flags their folder names (a `RUNTIME_CC`
list in one of the folder's Python files, the command the folder's own
`test.py` builds its code with, as port/runtime, port/graphics,
port/sound, port/library and port/online have), with its warnings left
out, or else clang (GCC with `--compiler gcc`) and the runtime's flags;
C++ files as a game file is. port/sound's command names a generated
include folder (`build/port/sound/include`) that holds a C view of the
sound header only while that header needs one; it does not exist since
the header compiles as C, and a stale one left by an older run of the
sound test would be read first. `--define` reaches both;
`--online-native` adds port/online's `PORT_ONLINE_NATIVE` to that folder's
files, as its README says, so its native families replace their offline
answers (round 298's link.py gave `--define` to the C++ files only, and
the native switch then left 21 of port/online's own host calls missing).

Every object goes to the linkers as an object, the port's runtimes too,
never as an archive: GNU ld takes an archive member only for a name still
undefined when it reaches the archive, and never for a weak reference, and
the compiler layer's file opening reaches the platform runtime's path
mapping by a weak reference (port/README.md, "Linking"). The host link adds
`-pthread`: the runtimes start threads (the gamepad search, the graphics
device's vertical blank); on this host's C library it changes nothing.

### Reading a run's run.txt (for harnesses)

`run.txt` (the Linux run) and `windows/run.txt` (the Windows run) are
tab-separated rows, the kind first; the Linux file's first line is the
run's note. A harness that wants how a run ended reads one row in either
file, rather than the note's words:

    ended<TAB>KIND<TAB>NOTE

KIND is `fault`, `missing function`, `signal`, `time limit`, `interrupt`
or `exit`, and in the Windows file also `no status` (a desktop run whose
status file never came). NOTE is the note's own words for that end. The
row is in every Linux run since round 325 and every Windows run since
round 326; a file without it is an older link.py's. The rows beside it
keep the details: `missing` (group, name, mangled name, caller),
`signal`, `stack` and `frame` (a fault's place, the code addresses on its
stack and its callers by frame pointer), `thread`, `end` (a time limit's
or Ctrl+C's end through exit), `drives` (each console drive's files and
nominal size after the run, then the folder that holds them), `deleted`
(the drive folders and the frame file deleted after it; no such row with
`--keep-run-files`; both rows are in the Windows file too, in the same
words since round 340), since round 334 `overflow` (each line the
port runtime wrote for a stack overflow: the thread, `(main)` on the main
thread's, the faulting place, the words, the callers named; "A stack
overflow", below) and `stack limit` (`--stack-limit`'s KB), and in the
Windows file `status` (the
program's exit status and the same words), `crash`, `stack` and, since
round 329, `thread` (the threads' places at its time limit, in the Linux
file's columns: "The threads' places at the Windows time limit"). What a
run reached is the `progress` row:

    progress<TAB><TAB>WORDS<TAB>progress.tsv<TAB>NOTE

WORDS give the devices' counters and the game's sound work calls, in both
files (the Windows file's since round 326). The counts by the second are
in `progress.tsv` beside it. `--watch` values are in `watch.tsv`, with one
column for each spec in the order given (those added while the run went,
round 341, after them in the order they came, empty until then). A sample
that finds the program ended leaves no row there (round 358: before, a row of
nothing could stand as the last values). The script threads are in
`scripts.tsv`, as deep as `--script-depth` (default 8), and the bodies
`--script-body` asks for in `script-bodies.txt` (round 329). With
`--sample` the Windows run writes the same files in `windows/` since round
327, and since round 336 a row a thread in `windows/samples.tsv` where the
start-up answers a request for the threads' places (thread ids in hex
there; a sample with no answer has one row with an empty thread column;
with a start-up that answers none the file keeps its three columns: "The
threads' places at a Windows sample"). A Linux run's `progress.tsv` has
two more columns at its end since round 336 (the threads the host's
libraries started, and those of them given the runtime's stack). Since
round 337 a Linux run's `thread` rows at the time limit have a last
column of their own (whose the thread is, its name, whether it has the
runtime's alternate stack, the fault signals it blocks), and a `threads`
row sums them (`threads<TAB>census<TAB>WORDS`: "Every thread counted",
above).
A stream of the
Linux run longer than `run.log` keeps is whole in `run-stdout.txt` or
`run-stderr.txt` beside it, and the stream's heading in `run.log` names
the file ("its last 20000 characters; the whole of it in
run-stderr.txt"). The Windows run's streams are whole in its run folder,
`windows/run/stdout.txt` and `stderr.txt`, under plain headings in
`windows/run.log` (round 328).

## Start-up and the run

`port/link/start.cpp` is the port's `main`. The host's start-up code runs
the game's static constructors and then `main`, which calls the game's own
start, `function_12190` (the console build's main), and returns 0.

**The end of a run.** The console never runs the game's exit-time
destructors (its game ends by rebooting), but the host's C library runs
every exit-time function when the process exits: on the port's dashboard
launch, which ends the program, and on a return from `main`. The game's
static objects register their destructors while the static constructors
run, before `main` (29 in 22 files on main, the network observer among
them, whose destructor faulted after a system link join). So `main` first
registers an exit-time function of its own that ends the process at once
with the exit status. Exit-time functions run in the reverse order of their
registration, so the port's own ones, registered later (the sound device's
output, the push buffer recorder), still run first, and the game's
destructors never run. Before it ends the process, that function writes
out the C library's streams. `link_test.py`'s exit check shows all of it,
with a plain `main` as the control.

The gamepad's motors need no call there (round 307 made one; round 308
took it out). A host may leave a gamepad's motors at the last speed the
game set once the program that set it has ended, so the runtime stops them
itself from an exit-time function of its own (`port/runtime/input.c`),
which the game's first input start-up call registers. That is later than
`main`'s registration, so on every way into the C library's exit the
runtime's function has run by the time the port's ends the process; and
before that first call no motor has been set. A second stop in the port's
function would cover no exit the runtime's misses. Ways out that run no
exit-time function at all skip both: a stand-in's stop and the fault
report of `--run` (they end the process with a system call of their own),
and on Windows the start-up's crash report and its time limit.

**The time limit's end (round 319).** `--run SECONDS` ends a run that is
still going with a signal, which the stand-ins' handler reports (where the
main thread was, its stack). Until round 318 the handler then ended the
process with a system call of its own, like a fault, so no exit-time
function ran: the sound device's output was neither drained nor closed.
Now the run ends the way `start.cpp` already ends every other: through
`exit`. The handler cannot call `exit` itself (the signal stops the main
thread wherever it is, maybe inside the C library's allocator or holding a
lock an exit-time function takes), so `port/link/time_limit.c` keeps a
thread that `main` starts once `port_link_end` is registered; it waits on a
pipe. After its report the handler calls `port_link_time_end` (a weak name:
an image without that file, a test's, has none), which writes one byte to
the pipe and says yes; the handler returns, with the signal's action set to
restart the system call it interrupted, and the game goes on where it was.
The thread writes `port link: time limit: the run ends through exit,
status 5` and calls `exit(5)`: the port's exit-time functions run (the sound
device's output drains and closes, the runtime stops the gamepad's motors,
the push buffer recorder ends), then `port_link_end`, and the game's static
destructors do not. 5 is the status the port's Windows start-up gives its
own time limit. The game's threads keep running meanwhile, as when the
game's own thread calls `exit` (the dashboard launch). A time limit before
`main` has started the thread, a second time signal, or an image without
the file end at the handler as before; a run still going 10 s
(`TIME_GRACE`) after the signal is killed. `run.txt` says which (its `end`
row and the summary: "then it ended through exit with the exit-time
functions (exit 5, 0.3 s after the signal; ...)", with the last line the
standard error got after the exit began: the exit-time functions' words,
and any a game thread wrote meanwhile), and `run.log`'s first line gives
the status.
The run has one thread more (it waits in `read`). `link_test.py`'s
`timeend` check runs it: a main that registers an exit-time function and
spins, or sleeps in a system call, ends with 5 and runs that function, and
not the static destructor; without the file (the control) it ends at the
handler with 99 and runs neither. The Windows image's run (`--windows-run`)
still ends at the start-up's own time limit (`HALO2_PORT_WINDOWS_SECONDS`),
with no exit-time function: that is the start-up's choice ("What the link
needs next").

**A fault in an exit-time function (round 335).** The exit-time functions
run on `time_limit.c`'s thread, which blocked every signal, so that the
time limit's and any other signal sent to the process went to the game's
threads. But a fault's signal is the faulting thread's own, and for one
the thread blocks the kernel sets the action back to the default first:
the process ends by the signal and no handler runs at all. So a fault in
an exit-time function (the sound device's close, the Vulkan backend's
stop, the recorder's file) ended a timed run by SIGSEGV with nothing
written, neither the runtime's line nor the run image's report (measured:
a thread that blocks every signal and writes through a null pointer ends
with status 139, the handler never runs; with the four fault signals let
in it runs). Since round 335 the thread lets the signals of its own faults
in (`SIGSEGV`, `SIGBUS`, `SIGILL`, `SIGFPE`; every other stays blocked)
and first asks for the runtime's alternate stack (`port_host_fault_stack`,
a weak name here), so such a fault is reported as any other: the run
image's report after the thread's line, and for a stack overflow on the
thread's 64 KB the runtime's line before it. run.txt's `end` row then
reads "its exit began, then a fault ended it: the run image reported
signal 11 in PLACE (address ...), and it ended with exit 99 ...", with
the runtime's line when there is one; a run a signal still ends after the
exit began, with nothing written, reads "... with nothing written: no
handler ran (a fault on a thread that blocks the signal, or a stack
overflow on a thread with no alternate signal stack)". The run's stack
words are the time limit's report's alone (the fault's report writes its
own after them). `link_test.py`'s `threadstack` check (below) has an
exit-time function write through a null pointer, and another use the
thread's stack up, after the time limit's signal: each is reported (exit
99); with round 334's `time_limit.c` both ended by SIGSEGV with nothing
after the exit-time function's first line. The thread's 64 KB is
ample: measured once (round 335, a scratch line, not kept) the exit-time
functions of a 60 s run with the game's data went 8,948 bytes deep on it,
with the software pixel stage and with the Vulkan backend alike.

**Ctrl+C (round 322, asked for by the window's lane).** Ctrl+C during a
run (`--run`) ends it the way its time limit does, and link.py goes on.
The run is started with the terminal's interrupt ignored (an ignored
signal stays ignored in the program a process starts, and the port's
code sets no handler of its own for it), so only link.py takes it: it
reads the run's threads and sends the time limit's signal, the handler
reports where the main thread was, the run ends through `exit` with 5,
and `run.log`, `run.txt` (its `end` row says `Ctrl+C`; the summary says
"the run was interrupted (Ctrl+C) after N s: at the interrupt it was in
...") and the emptying of the run's folder follow as after a time limit;
a Ctrl+C meanwhile waits until `run.txt` is written. Then the link's lists
and summary are written whole (a line "interrupted (Ctrl+C): ..."), and
link.py exits with 130. A second Ctrl+C while the run ends kills it at
once ("a second Ctrl+C killed it ..."), and any other way out of
`run_image` while the run goes kills it first, so no run is left behind
(under `--trace-files`, the image strace started as well as strace). The
Windows run's program gets the terminal's interrupt itself (Wine passes
it on): link.py waits for it up to 30 s more (`WINDOWS_INTERRUPT_WAIT`;
a second Ctrl+C ends that wait), never stops it, and while it waits only
notes the interrupt (`windows_wait` puts a handler of its own in place of
Python's for the wait: Python's raises, and raised just after the wait had
collected the program's end, it lost the program's status, read as 0 in 5
of 20 tries of link_test's case), writes `windows/run.txt`
("interrupted (Ctrl+C) after N s: the program ended with exit ...") and
deletes its drive folders; the
Linux run is then left out ("not run: Ctrl+C ended the Windows run ...
first"). `link_test.py`'s `timeend` check sends a run SIGINT 1.5 s in, as
a terminal sends it to the run and to link.py, and holds it to the time
limit's end.

**A signal from outside (round 331, lane 12's request).** A run image
started by anything but link.py (a player's terminal, a harness) ended
at Ctrl+C, a termination request or the terminal's hang-up by the
system's default action: at once, with no exit-time function, so the sound
device's close, the frame writer's last frame, the Vulkan backend's stop
and the recorder's file were skipped. Now `port/link/time_limit.c` takes
each of the three whose action is still the default when `main` has
started its thread (`port_link_time_ready`): its handler sets the three
back to the default (so a second signal, or one after the time limit has
asked the end, ends the process at once, as a second Ctrl+C does in the
port's Windows start-up), then writes the signal's number to the time
limit's pipe; the thread writes `port link: signal 2 (the interrupt,
Ctrl+C): the run ends through exit, then by the same signal` and calls
`exit(128 + 2)`; the port's exit-time functions run, then `start.cpp`'s
`port_link_end` writes out the C library's streams and calls
`port_link_signal_end` (weak, as `port_link_time_ready` is), which ends
the process by the same signal, its action the default, so a shell or a
harness sees what it saw before (130 after Ctrl+C, a death by the signal
to a parent that waits). A signal whose action is not the default when
`main` starts is left as it is: the termination request in a run image
(the stand-ins' handler takes it: link.py's time limit signal, whose end
through `exit` gives status 5), and the interrupt in link.py's own runs
(started with it ignored: link.py ends those itself, above) or a hang-up
under `nohup`. The window's close (`port_host_interrupt`, which sends the
interrupt to its own process and runs the program's handler where it has
one) ends a run that does not ignore the interrupt through `exit` the same
way. In a link.py run a hang-up takes this way (link.py's report then
adds "first through exit" to "the run ended by signal 1"). `link_test.py`'s
`signalend` check runs a main that registers an exit-time function and
spins, straight from the test with the three signals at their default:
Ctrl+C and a hang-up (with the stand-ins) and a termination request
(without them) end it through `exit`, run that function and not the
static destructor, and end it by the same signal; the stand-ins'
termination request keeps the time limit's way (5), and so does a run
started with the interrupt ignored, which goes on at Ctrl+C; a second
Ctrl+C while the exit-time function waits 30 s ends it at once; and
without `time_limit.c` Ctrl+C ends it at once, as before.

**Ctrl+C as the run ends by itself (round 323).** From the run's start
until `run.txt` is written, link.py only notes the terminal's interrupt
(`InterruptNotes`, the handler `windows_wait` already used, now one class
for both waits): the run's wait goes in steps of 0.25 s and reads the
notes between them, so no exception is raised inside a wait. Python's own
handler raises wherever the main thread is; when the interrupt came as
the run ended by itself, the old wait reported the run as interrupted
("Ctrl+C after N s; then exit S", sending the time limit's signal at a
process that had ended) in place of the run's own end, and an exception
raised just after the wait had collected the end could lose the status
(read as 0; seen in `windows_wait` in round 322, not seen here in 60
tries). Now the run's own end is what the report gives (its stop at a
missing function, its fault or its exit status), `run.txt` gets an
`interrupt` row ("Ctrl+C came N s after the run's start, as the run
ended ..."), and link.py still exits with 130 after its lists. A Ctrl+C
while the report is written and the run's folder emptied is noted the
same way (before, it was ignored): link.py finishes them and its lists,
then exits with 130. A caller of `run_image` that passes no notes of its
own gets the interrupt as `KeyboardInterrupt` once the run's end is
collected. `link_test.py`'s `leftout` check runs a program that ends with
status 7 at the very interrupt link.py gets, six times, and holds the
status.

`main`'s object name. `start.cpp` gives `main` the name the start-up code
calls: the plain label `main` in an ELF object, and `_main`, the C name as
a COFF object spells it, elsewhere, which is the name the port's Windows
start-up calls.

`--run` links a third image, `image-run.elf`: the host link plus
`stand-ins.s`, generated assembly with one stand-in for each missing
function and each missing global, and runs it in `run/`.

The run's console drives (the platform runtime's paths: `HALO2_PORT_ROOT`)
are `run/root/`, made fresh for each run, unless `--port-root DIR` names
another folder (the Windows run's `windows/run/root/` by the same rule
since round 340): the start-up makes its cache partitions, saved-game
buffers and preferences there (about 1.5 GB nominal, sparse files that take
a few kilobytes), which used to go to the user's data folder. A drive the
user points elsewhere (`HALO2_PORT_DRIVE_D` and the like) is passed through.
`run.txt` ends with what the run left in each drive; `d:` empty means the
game found none of its own files, which the port does not supply (below).

- A function's stand-in prints the function's name and its caller and exits
  with 99. With `--run-through`, one whose name gives its argument bytes
  (Microsoft's standard and fast call names, C++ functions by their
  Microsoft name; every Linux name when the compiler defines the
  conventions away) reports its first call, pops its arguments as the
  callee would and returns zero (0.0 for a float result), so the run goes
  on; `run-order.tsv` lists the missing functions in the order the game
  first calls them.
- With `--fake-objects` such a stand-in also stores, through each argument
  its declaration gives as a pointer to a writable pointer (`T **`, the way
  a creating call hands back its object), the address of a fresh
  zero-filled 4 KB block. The declaration is the one the game is compiled
  with (a port header's first, then the game's own; typedefs followed), and
  each argument's place comes from the convention (stack, `ECX`, `EDX`).
  Without it the graphics device's creation leaves the device pointer null
  and the game's start-up gives up at once.
- A missing global gets a zero-filled stand-in (16-byte aligned), so the run
  reads zero where it used to fault at address 0. Its size is the
  compiler's: a unit includes a game file that uses the global and declares
  `char[sizeof(name)]` (access checks off, for a class's static member).
  When the type is incomplete in that file, the next file is tried, up to
  four: the files whose objects use the global, then built files that
  declare it, then built files that name it (`globals/<file>.<n>.cpp`). An
  array declared without a bound gives only its element's size; its
  stand-in covers the highest constant offset the objects add to it (read
  from their relocations) and at least 4 KB, as does a global no file
  measures (on main: none with clang, 3 with GCC, each used by one file
  only, whose type it leaves incomplete; `globals/<file>.log` keeps each
  attempt's errors). `globals.tsv` lists each one with its size, how it
  was sized and the declaration (file and line).
  Virtual tables and type information are left at 0 (a zeroed table would
  only move the fault). `--no-global-stand-ins` leaves every global at 0.
- A fault handler, installed before the static constructors run, reports
  the signal, the faulting function, the address it touched, the
  processor's error code and trap number, the general registers, and the
  code addresses among the stack's top 64 words (the calls that led there,
  and some stale ones), and exits with 99. Since round 304 it also takes
  signal 6, a run that stops itself (abort): the port runtime's refusals
  and a host library's own checks end that way, and before round 304
  link.py said only that the run ended by signal 6. Such a report names
  the stack like a fault's, and when the port runtime said why it stopped
  (port/compat/msvc_runtime.c: `operator delete` refuses an address its
  `operator new` did not return, or one released before, and gives that
  address and the return address of the call), both addresses are named
  through the image's map: the first as the image's global and offset (an
  object in a pool: the global that holds the pool) or what holds it
  outside the image, the second as the function that released it (the
  deleting destructor) and offset. Game objects take no sort from the
  host's C library either: the port's runtime has one stable sort of its
  own (port/README.md, "The sort"). An address in the lowest 64 KB, which the host never
  maps, is named from the error code: a read, a write, or a call or jump
  through a null pointer, with the offset past it (the field a null
  object's read or write reaches), and a missing global only when the run
  image leaves some at address 0 (how many). Before round 300 such a fault
  was put down to a missing global left at 0 even in an image that left
  none there (lane B's voice fault on main, a read through a null effects
  record whose global the link defines). A fault with no address is named
  from the faulting instruction, read from the image: a general protection
  fault (trap 13) at an SSE instruction that needs its memory operand
  16-byte aligned (the console build aligns a type or global this build
  does not), and an invalid instruction (trap 6) at `ud2`, the compiler's
  trap for code it treats as unreachable (a switch's `__assume(0)` default
  reached with a value outside its cases). Before round 301 both read as
  "address 0x0 (a null pointer)". Since round 304 an aligned SSE fault
  also names its operand's address, computed from the reported registers:
  the image's global and offset that hold it and how far past a 16-byte
  boundary it is (or a stack, the heap, a host library), so the global
  the image misplaces is named by the run itself. `--stack-words` widens
  the window: the data run's callers sit past 64 words, under functions
  with large frames (a 512-word window can end a report early on a thread
  whose stack ends sooner).
- **The frame pointer chain** (round 308). A window of stack words ends
  under a function with a large frame however wide it is: the draw that
  sorts its records, `function_3bc30`, keeps 2,560 of them in its frame
  (about 61 KB), so a fault below it listed no caller above it in 512
  words, and a word of its frame that happened to hold a function's
  address read as a caller. The game's code is built without optimisation
  and every function keeps a frame pointer, so the handler now also
  follows the saved frame pointers from the faulting frame (at most 64
  links, each above the last and within 1 MB of it, word-aligned) and
  writes each frame's return address; link.py names them (`run.txt`'s
  `frame` rows, innermost first; the summary gives the first 16). The
  chain ends at the first frame whose return address is outside the
  image's code (the host's start-up code above `main`, or a host library
  that keeps no frame pointer). `link_test.py`'s chain check faults under
  a 2 KB frame: the 64 stack words end inside that frame and the chain
  names every caller up to `main`.
- **A stack overflow** (round 333, lane 12's round 290 request). The
  kernel puts a signal's frame on the stack of the thread that faulted,
  so a thread whose stack is used up got no report at all (status 139,
  nothing written) unless it has an alternate signal stack and the action
  asks for it. Lane 12's round 290 (01fdf50a1, on its branch, not on main
  in round 333) gives the port runtime's threads one
  (`port_host_fault_stack`), and its fix-up's handler, which runs first,
  passes the fault on to this one; but this handler's own action asked
  for no such stack, and it read its stack words from the stack pointer,
  which then lies in the page the overflow found missing, so it faulted
  again after its register line and the kernel ended the run (139). Now
  the faults' action asks for the thread's alternate stack
  (`port_link_action`'s flags 0x08000004; a thread with none runs the
  handler on its own stack, as before), and for a page fault at a page
  that is not there (trap 14, error bit 0 clear) whose address lies in
  the stack pointer's page or above it, within 1 MB, the stack words
  begin at the page past the fault's. link.py names such a fault by the
  same rule (`stack_overflow_at`): "a stack overflow: a write to address
  0x..., a missing page at or above the stack pointer 0x... (the thread's
  stack is used up); the stack's words begin at the page past it, 0x...".
  `link_test.py`'s `overflow` check runs a function with 1,000-byte frames
  that calls itself on a 1 MB main stack with an alternate signal stack of
  its own: status 99, the 64 stack words, 64 frames of that function and
  those words; with no alternate stack the run still ends by signal 11
  with no report (the kernel has nowhere to put the handler's frame).
  Since round 347 link.py also names one made by a push or a call with the
  stack pointer at a page's first byte ("a missing page just below the
  stack pointer"): the word is written in the page below before the stack
  pointer moves. The report was whole, but link.py called it only a write
  to an address: 56 of 1,500 runs of the check's program with GCC, 11 with
  clang; the check now runs it until one falls so.
  Measured with lane 12's round 290 runtime (its `sse_fixup.c` built with
  its folder's command, the same function on the main thread, outside the
  tree):

  | The run image's report | The fix-up on (the default) | `HALO2_PORT_SSE_FIXUP=0` |
  | --- | --- | --- |
  | before round 333 | status 139: the runtime's line, the report's signal and register lines | status 139, no line |
  | round 333 | status 99: the runtime's line and the whole report (64 stack words, 64 frames) | status 99, the whole report |
  | either, with no port runtime (no alternate stack) | status 139, no line | status 139, no line |

  **In a level run (round 334).** Lane 12's round 290 is on main
  (01fdf50a1, merged in d238e339b). The runtime's line comes first
  ("port runtime: stack overflow on thread ...": the thread, the
  instruction, the address, the stack pointer, the thread's stack's ends
  as the runtime kept them and its callers), and since round 334 link.py
  reads it (`runtime_overflows`): each line is a `run.txt` row,

      overflow<TAB>THREAD[ (main)]<TAB>PLACE<TAB>WORDS<TAB>CALLERS

  with the callers named, and the report's own fault, when a line names
  its instruction and address, is a stack overflow by the runtime's rule
  too, with the runtime's stack ends in its words. The runtime's rule
  also takes a fault below the stack pointer: a function whose frame is
  over 4 KB first calls `_chkstk` (`port/compat/msvc_runtime.c`), which
  touches each page of the new frame from the top down before the stack
  pointer moves, so its fault lies a page or more below the stack
  pointer, the handler's own rule above does not apply, and the stack's
  words from the stack pointer are there to read. Such a fault reads "a
  stack overflow: a read of address 0x..., 8192 bytes below the stack
  pointer 0x... (a large frame's probe, ...); the port runtime's line:
  stack overflow on the main thread; the thread's stack 0x... to 0x...
  (144 KB), the address 2496 bytes below its bottom". Where the run
  image's report does not follow (the process ended by the signal), the
  end's words still say the runtime's line came. `link_test.py`'s
  `runline` check reads made-up lines of the runtime's form.

  `--stack-limit KB` sets the run's soft stack limit (in the started
  process only, before the image runs, so the C library and the runtime
  read it at the start as they would read a shell's): the main thread's
  stack grows no further. (Until round 358 the C library gave that size
  to the threads started without a size of their own too; they have 2 MB
  now, below. The runtime gives the game's threads 1 MB or more.) The game's main thread is shallow: with no limit
  its stack mapping (`/proc`'s `VmStk`, which grows to the deepest page
  touched) is 136 KB at the start, 160 KB two seconds in and 164 KB at the
  first level's start, the deepest point through the second level. The
  stack's start moves by up to 8 KB from run to run (the address space's
  random placement), so near that depth a limit gives an overflow in one
  run and none in the next; with `setarch -R` in front of link.py (no
  random placement for it and the run) the depth at each point is the
  same in every run. Measured on main with lane 3's menu script into the
  campaign, the Vulkan backend, `--game-opt 2 --port-opt 3`, the player's
  executable read in place, 2026-12-17:

  | The run | Where it ended | The report |
  | --- | --- | --- |
  | no limit, the optimised build as round 333 had it | the time limit (600 s), the second level reached at 404 s | |
  | `--stack-limit 160`, that build | **at the first level's start (214 s)**, status 99, in `function_23a430` (`src/unknown_239b80.cpp`), a write 12 bytes above the stack pointer, in its page, the one missing | the runtime's line and the whole report, named a stack overflow by both rules; but no caller: that build kept no frame pointer (EBP 0), so the runtime's callers read "(none found)", the frame pointer chain was empty and the 256 stack words held one return address |
  | the same with `HALO2_PORT_FAULT_STACK=0` (no alternate stack) | the time limit (420 s), both levels reached | none (the stack's random start left room that run) |
  | the same with `HALO2_PORT_SSE_FIXUP=0` | 1.3 s in, at an aligned SSE move the fix-up would have made (`port_game_atan2`) | no runtime line (it is the fix-up's handler's); a level run needs the fix-up, so the line is there in every level run |
  | the build with a frame pointer (below), `--stack-limit 152` and `156` | 3.4 s and 3.5 s in, in `_chkstk` under `function_172840` (the render path), 4,096 and 8,192 bytes below the stack pointer | named a stack overflow by the runtime's line (a large frame's probe); the runtime's 8 callers and 14 frames from `function_172840` up to `main` |
  | the same, `--stack-limit 160` | the time limit (300 s), the first level at 192 s | none |
  | with `setarch -R`: no limit | the time limit (260 s), the first level at 207 s; the mapping 152 KB from the start, 160 KB at the level's start | |
  | with `setarch -R`, `--stack-limit 156` | **at the first level's start (209 s)**, status 99, in `function_23a430`, at the stack pointer's page | the runtime's line with 8 callers, the report's 256 words from the page past the missing one, and 16 frames: `function_23a2b0`, `function_172840`, ..., the render views, `function_223240`, the main loop, `function_12190`, `main` |
  | with `setarch -R`, `--stack-limit 152` | at the first level's start (209 s), in `_chkstk` under `function_172840`, 8,192 bytes below the stack pointer | a large frame's probe, named by the runtime's line; 15 frames |
  | with `setarch -R`, `--stack-limit 160` | the time limit (260 s) | none |
  | the same from another checkout, `--stack-limit 156` | the time limit (260 s), the first level at 192 s | none: the overflow above touched 8 bytes past the limit, and this checkout's shorter paths in the environment left that much room |
  | the same from that checkout, `--stack-limit 152` | at the first level's start (187.8 s, its game time at 0), in `_chkstk` under `function_172840`, 8,192 bytes below the stack pointer | the runtime's line and 15 frames, as above |

  So the whole chain works in a level run: the runtime's handler on the
  main thread's alternate stack writes its line, the run image's
  handler runs next on the same stack and writes its report whole, and
  link.py names it. The game's main thread needs about 160 KB of stack
  to reach the first level, and nothing deeper came in either level.
  The optimised build now keeps a frame pointer (`--game-opt`, "An
  optimised game build" below), so its faults name their callers too.

  **Every thread the port's code starts (round 335).** The runtime gives
  the main thread, the game's threads and its gamepad threads an
  alternate stack, and asks the port's other host code to call
  `port_host_fault_stack` first in each thread it starts with
  `pthread_create`. The graphics device's threads (the vertical blank,
  the raster workers and their queue, the frame writer), the sound
  output's feed and the mixer's tick, and the online folder's threads did
  not (round 334 asked their lanes), so a stack overflow on one ended the
  run by SIGSEGV with nothing written. `port/link/thread_start.c` now
  gives every one of them the stack in the link: when its entry
  (`__wrap_pthread_create`) is in the link, link.py links both host
  images (`image-host.elf`, `image-run.elf`) with the linker's wrap of
  the C library's thread start (`-Wl,--wrap=pthread_create`;
  `THREAD_WRAP`), so each call of it in the port's objects starts the
  thread through `port_link_thread_begin`, which asks for the runtime's
  stack and then runs the thread's own routine with its argument (its
  result is the thread's). A thread that asks for one itself changes
  nothing (a second call is harmless), `HALO2_PORT_FAULT_STACK=0` still
  gives none, and an image without the port runtime (a weak name) starts
  its threads as before. The threads a host library starts inside itself
  (the graphics driver's, the sound server's) do not come through the
  wrap (they have one since round 336, below). The entry counts the threads it started and those the
  runtime gave a stack, and a run reads both with the devices' counters:
  `progress.tsv`'s last two columns, and the summary's "the port's code
  started 5 threads by the last read (29.99 s), 5 of them given the
  runtime's alternate stack" in a 30 s run of the port's compiler with no
  game data; with the game's data (60 s) 20 of 20 with the software pixel
  stage (its raster workers among them) and 5 of 5 with the Vulkan
  backend. A run that ends at once (the clang linux and GCC links' runs,
  at their first missing function) may be read only before main has
  started any thread, and says 0 by 0.00 s.
  The objects' references to the linker's name for the library's own
  start (`__real_pthread_create`) counted as the start's own in
  `undefined.tsv` (no new name; round 336's file names it no more, below);
  the host link's note says the threads
  get the stack. On Windows the file is empty and nothing is wrapped: the
  start-up keeps room for its crash report on each thread the host layer
  starts. `link_test.py`'s `threadstack` check (each compiler) has host
  code start a thread with a 256 KB stack and use it up: linked as
  link.py links, the runtime's line names the thread (not the main
  thread, its stack kept, 256 KB) and the run image's report follows
  (exit 99), and the counters read 2 threads (the test's and the time
  limit's) and 2 given a stack; without the file and the wrap, and with
  `HALO2_PORT_FAULT_STACK=0`, it ends by SIGSEGV with nothing written.

  **The threads' stacks (round 358, from the window lane's round 354).**
  A thread started with no attributes gets 2 MB of stack from
  `thread_start.c`. Before, the C library gave it the limit of the
  terminal the game was started from, 8 MB on most systems, and takes
  every stack whole from the 4 GB of addresses a 32-bit program has. The
  software graphics driver starts a thread for each processor it uses, so
  six running games had 21 to 24 such threads, up to 190 MB of addresses;
  none of those threads had used more than 64 KB of its stack. A thread
  that names its size keeps it (the game's own, the gamepads', the time
  limit's). `start_test.py`'s `threads` case holds both; without the
  change it reads 8,192 KB.

  **A host library's own threads (round 336).** A library the image
  loads at run time (the graphics driver, the sound server's client)
  starts threads inside itself; its calls are not the link's to wrap, so
  until this round such a thread had no alternate stack. They are the
  dynamic loader's to place, though: when the loader looks up a name a
  library refers to, a definition in the image itself comes before every
  library's. So `thread_start.c` now also defines the thread start's own
  name (`pthread_create`), and a library's thread start comes to it and
  goes through the same beginning as the port's own; link.py asks the
  linker to keep the name among the image's exported ones
  (`-Wl,--export-dynamic-symbol=pthread_create`, `THREAD_EXPORT_FLAG`,
  when an object of the link defines it) and the host link's note says
  whether the image exports it ("so do the threads a host library starts
  inside itself"). Both entries start the thread with the C library's
  own function, found once as the next definition after the image's
  (`dlsym` with `RTLD_NEXT`): with the image's own definition in the
  link, the linker's name for "the real one" would be the file's entry
  again. So the objects name `__real_pthread_create` no more, and
  `pthread_create` leaves `undefined.tsv` (the port's code defines it:
  183 to 182 names with the port's compiler) for `shadows.tsv` ("1 by
  the port's own code": a definition that takes a host runtime name,
  which is what this is). A call of the image's own code that reaches
  the image's definition (a link without the wrap) is told by where it
  returns to and counted with the port's own. The file counts a
  library's threads apart (`port_link_library_threads_started` and
  `_given`: `progress.tsv`'s last two columns, and one more part of the
  summary). Measured with the game's data, 60 s, the port's compiler: with the
  software pixel stage the host's libraries started no thread (22 of the
  port's own, 22 given a stack); with the Vulkan backend **66, all 66
  given the runtime's alternate stack** (5 of the port's own), 566 frames,
  frame 200 written, the run ended through exit; with no data, none.
  `HALO2_PORT_FAULT_STACK=0` still gives none. `threadstack` has a
  stand-in library, loaded at run time as the port loads the graphics
  driver, start a thread with a 256 KB stack and use it up: in the link
  as link.py makes it, the runtime's line (the thread, not the main
  thread, 256 KB) and the run image's report, exit 99, and "the host's
  libraries started 1 thread inside themselves, 1 of them given the
  runtime's alternate stack"; in the link without the file, and with the
  setting at 0, SIGSEGV with nothing written. What is still outside: a
  thread the C library starts for itself by its inner name, and a
  library that makes its threads without the C library's thread start
  (round 337, next).

  **Every thread counted, and the fault signals let in (round 337).** An
  alternate stack lets a handler run on a thread whose stack is used up,
  but only on a thread that lets the fault's signal in: the kernel ends
  the process by a fault signal the faulting thread blocks, with no
  handler run (round 335's measurement). The host Vulkan device starts
  its threads with three of the four fault signals blocked: a bus
  error's, an illegal instruction's and an arithmetic fault's (a bad
  address's is left in). Measured with the game's data, 60 s, the
  Vulkan backend: **65 of its 66 threads** started so, each given the
  runtime's stack and counted so since round 336, and a division by
  zero or an illegal instruction in any of them (the port's code runs
  there where the device calls back) would have ended the run with
  nothing written. So the beginning in `thread_start.c` now lets the
  four fault signals in before it runs the routine, on every thread it
  starts; the rest of the mask stays the starter's, and a thread that
  blocked none is left as it was. `threadstack` has the stand-in library
  start its thread with every signal blocked and use the stack up: the
  runtime's line and the run image's report, exit 99, where round 336's
  file ended by SIGSEGV with nothing written (the same check, run on
  that file) and the link without the file still does.

  To say which threads have what, `thread_start.c` writes a row for each
  thread its beginning starts into a table (`port_link_thread_rows`: the
  thread's kernel id; whose it is, the port's code's or a host
  library's; whether the runtime gave it the stack; which fault signals
  it was started with blocked), and `start.cpp`'s main writes the main
  thread's (`port_link_thread_main`, after the static constructors:
  whether the runtime's constructor gave it a stack). At the time limit
  link.py reads the table beside each thread's own state in `/proc` (its
  name, the fault signals it blocks then; `thread_table`,
  `thread_census`), and run.txt's `thread` rows say in their last column
  whose each thread is, its stack and its fault signals; a `threads` row
  and the note sum them up ("71 threads at the time limit: the main
  thread with the runtime's alternate stack, 4 of the port's code, 4
  with the runtime's alternate stack, 66 of the host's libraries, 66
  with the runtime's alternate stack, 0 started past the image's thread
  start ...; 65 started with a fault signal blocked and let in at their
  beginning (65 blocking a bus error, an illegal instruction, an
  arithmetic fault)", the Vulkan run above). A thread with no row was
  started past the image's thread start. A mask is read at one moment,
  and a thread inside a handler of a fault signal has that signal
  blocked for the handler's time: in the first data run measured the
  main thread showed the bad address's signal blocked, where the port
  runtime's fix-up of the game's aligned moves on unaligned stack data
  runs in such a handler (over 100,000 moves at 4 places in that 240 s
  run, each one a run of the handler). Read 1,257,460 times in 40 s of
  another data run, the main thread's mask showed that signal blocked in
  1.9% of the reads, in 19,658 short spells of at most 9 reads in a row:
  the handler's runs, nothing that lasts. So
  a thread whose mask shows a fault signal blocked is read again, up to
  five reads 10 ms apart (`CENSUS_MASK_READS`, `CENSUS_MASK_GAP`); it
  counts as blocking the signal only when every read shows it blocked,
  and its row says when some reads did and others did not ("a handler of
  it running then").

  The C library's own threads. The C library starts some threads inside
  itself by its inner name (its timers that run a function on a thread,
  its asynchronous input and output), past the image's definition of
  the thread start. They cannot be given a stack from the image without
  a stand-in for the calls that start them: the only way into another
  thread is a signal it handles itself, and the C library starts its
  lasting threads with every signal blocked but its own two (measured
  on the host's C library: its timers' helper thread and its
  asynchronous input and output's helper), so no handler could run on
  them either, stack or not; a timer's function runs on a short-lived
  thread with the fault signals blocked too, and only an asynchronous
  request's notice runs on one that lets signals in, for as long as the
  caller's function takes. The port's code makes none of those calls,
  and the census finds **no such thread** in the runs: 0 in the 30 s run,
  in the data runs, in the Vulkan run above and in a level run (round
  337's "Current numbers"). `threadstack`'s census
  case starts one (a timer that runs a function on a thread starts the
  C library's helper) beside a thread of the port's code and one of a
  library's, and checks each row: the helper is the one thread with no
  row, and it blocks the fault signals.
- An address outside the image's code (where a fault or a signal stopped
  the run, a thread's place at the time limit, the frames above the
  image's on a stack) is named by what holds it in the run's memory map,
  read from `/proc` every 0.5 s while the run goes and again at the time
  limit (a run that ends by itself is gone before it can be read, so the
  last map read while it went is used): a host library (its file name,
  the offset from its load address and the exported function at or before
  it), the kernel's system call entry (the vdso), code the run made at run
  time (an anonymous executable mapping, as a JIT compiler makes), a stack
  or the heap. Before round 304 such an address read only "outside the
  image's code".
- With `--trace-files` the run goes under strace (when it is installed),
  which records each file the run opens by name, with its flags and result,
  and nothing a file holds. `files.tsv` lists the ones in a console drive's
  folder, by drive, in the order the run first opened them, and run.txt
  sums them up (files, folders listed, not found, opened for writing). The
  time limit's snapshot and signal go to the image, strace's child.
- At the time limit, just before its signal, link.py reads every thread of
  the run from `/proc` (the run is its child, so no debugger is needed):
  what each was waiting in (a futex, a sleep, a poll) and the image's code
  on its stack, 16 KB from the stack pointer up (innermost first; some
  entries are stale). A thread that is running at that moment gives no
  registers, so a main thread caught between two waits is read again, up to
  25 times 20 ms apart; since round 304 a thread still running after that
  is read once more with the run stopped (SIGSTOP, then SIGCONT; not under
  the file trace, whose tracer would take the stop), which gives where it
  was: a game function, the port's code or a host library, and the host
  library frames above the image's. `run.txt` lists them, and the summary
  names the main thread's. Then the run gets SIGTERM, which the handler reports as it does
  a fault (passed on to the main thread when another thread catches it). A
  thread waiting in the host's C library has the library's and the device's
  frames above the game's, deeper than the handler's 64 words, so the
  snapshot is what says where a paced frame loop was.
- While the run goes, link.py reads what it reached from the port's
  devices every 0.1 s, through `/proc` as above: lane 4's frames presented,
  clears, immediate primitives and draw calls (draws from vertex streams
  and index lists), lane B's mixer frame, and the game's sound work calls.
  The mixer's first move after its start-up value was the game's sound
  update until lane 11's round 254: the device now renders on its own 10 ms
  clock while a host output plays (`HALO2_PORT_SOUND_TICK_MS`), so the
  mixer moves without the game. Since round 325 every ELF link whose game
  objects call the sound work call (the function of port/sound whose whole
  body is the device's pump, `sound_pump`: the only render that delivers
  the completion callbacks; link.py reads its name from port/sound's files)
  puts a counting entry in front of it in the link's
  copies of those objects (`work-call/`: it adds one to a counter and jumps
  on to the definition, so the call is the definition's own), and the run
  reads the counter beside the devices' fields: progress.tsv's `sound work
  calls` column, and "the game's sound update (its work call) first at N s,
  M calls by the end" in run.txt's progress line, beside "the mixer first
  moved at ...". The lists (undefined.tsv, port-resolved.tsv) keep the game's
  own name. A link without the count (GCC's, whose objects do not include
  the caller) says the mixer's move may be the device's clock. Since round
  326 the Windows images have the entry too, and `--windows-run` reads the
  counter from the run's Wine process ("The game's sound work call on
  Windows", above).
  Each field's offset and size come from a small helper built with the
  device folder's own C command (`progress/`), so a change in a device's
  record is followed, and a field the helper cannot measure is named
  instead of read. `progress.tsv` has a row each time a counter changed,
  and run.txt's progress line, also in the summary, gives each counter's
  last value and when it first moved. The last read is just before the
  time limit's signal; a run that ends by itself may change a counter
  after the last read (0.1 s).

When the compiler keeps Microsoft's conventions (clang reads the keywords;
lane 12's GCC layer maps them to GCC's attributes), a Linux name, which
records no convention, does not tell a stand-in how to return, so with GCC
and clang's linux target every stand-in stops the run. link.py asks the
preprocessor whether the conventions are defined away (main's seed header
does).

`link_test.py` builds small objects with Microsoft-named calls of each
convention, links them with link.py's stand-ins and checks: the stop, the
fault report (a read at address 0, named a missing global when the globals
are left there), the run-through (each call reported once, in order, with the
stack pointer unchanged across the calls), the stand-in objects (in a
register and on the stack), the global stand-ins and their sizes, a write
0x14 bytes past a null pointer in the image whose globals all have stand-ins
(named a write past a null pointer, no missing global), two
classes' member functions of one name defined in two objects (the renamed
link), the time-limit report, the thread snapshot of a run waiting in a
system call at the time limit (the main thread waiting, `main` on its
stack), the two faults with no address (`ud2`, and an aligned SSE store 4
bytes past a 16-byte boundary), the file trace (a small host program's opens
on `d:` and `z:` in a scratch root, with any `HALO2_PORT_DRIVE_*` of the
caller's cleared, so the test never reads the user's data and passes with
none present), the end of a run (`start.cpp`), and the progress readout (a
small program that counts frames and draw calls in lane 4's device record,
built with port/graphics's command, read while it runs; and the mixer
line's first move), the scripted gamepad (`pad.c` with a stand-in for the
runtime's two gamepad calls: each press at its time for its hold, in the
order of the times, and a bad entry left out) and the clean-up after a run
(the drive folders the run made and the frame file deleted, a folder that
was there before and one a `HALO2_PORT_DRIVE_*` folder stands in for kept,
and a made-up frame's numbers). Since round 304 it also checks the aligned
store's operand named from the reported registers (the test's array, 4
bytes past a 16-byte boundary), a run that stops itself after a refusal
in the port runtime's words (signal 6 reported, the refused address named
as the image's global, the caller as the image's function, and where it
stopped, the system call entry, by the run's memory map), a main thread
still running at the time limit read with the run stopped (its function),
and every global at its object's alignment in the image. Since round 305
it also samples a run (`sample`: a stand-in for the game's script runtime
and a thread spinning three calls deep; the main thread's chain with each
link checked, the stand-in script thread's script, sleep and the function
its frame evaluates, the game time read through a pointer with `--watch`,
and a watched name the image lacks) and checks that the frame file's
counts file goes too. Since round 340 `windrives` runs the Windows run's
own function with a stand-in for the Wine command, four times: on a fresh
folder, twice on a kept one (the second finds the first's files) and once
more there without `--keep-run-files`; and link.py itself with a
`--port-root` that names a file, then nothing. Round 305: 25 checks pass with the
port's compiler, 20 pass and 1 skips with GCC and with clang linux, 0
failures. It builds at -O0: with optimisation the
compiler may defer a caller's argument pops, so the stack check would not
show a stand-in's mistake. `--no-rename` shows the names check failing.

### Stand-ins a run asks for (`--stand-in NAME`)

Some game globals are set by nothing in our source, and a run that gets
far enough stops on them (stop 8 below). Until the game source answers
them, `--stand-in NAME` gives such a global a value before the game's
main runs, from `port/link/stand_ins.cpp`: one block of that file for each
name, turned on by its own macro (`PORT_LINK_STAND_IN_<NAME>`), which
link.py defines for that file only. So:

- the game's objects, and every list the link writes, are the same with
  or without it; the game file keeps its own definition, and the stand-in
  only stores into it (from a static constructor, before main);
- with no stand-in asked the file compiles to an empty object;
- a stand-in that sets its global says so on the standard output
  (`port link: stand-in: ...`), and run.txt lists each line (`stand-in`
  rows and the run's summary);
- link.py reads the names the file offers from the file itself, lists them
  in `--help`, and refuses a name it does not offer, unless the game source
  fills that global itself (below);
- a stand-in whose global the game source fills itself in the link is left
  out (below): a block goes once the game answers its question.

No stand-in is offered now (round 332). The last one:

| Name | Stop | What the stand-in gave | Retired |
| --- | --- | --- | --- |
| `g_484b38` | 8: the physics solver's scratch block (`src/unknown_31c100.cpp:20`) | a zero-filled record of its own (64 bytes; the game's is 0x14): no buffer and a size of 0, so each physics step laid its workspace out from the allocator's stack area, the step's own fallback | round 332: the game source's own record makes the block (main's 52cf5503f, batch 672; below) |

**Where the game source answers it itself (rounds 331 and 332, lane 8's
request).** The solver workspace's registration record (retail's
`0x466dd8`: a create function, the next record, the global the made object
is kept in) is on main since batch 672 (52cf5503f, 2026-12-16), in
`src/unknown_2d7540.cpp`'s `GAME_BUILD` block (line 168). Such a
registration makes its object only into an empty global, and the stand-in
filled `g_484b38` before the game's main ran, so while it was named the
game's start-up made no block of its own: the menus ran on the stand-in's
record, and the game made its own only when it tore its services down and
made them again (`function_2d7dd0` sets each service's global back to
zero), at the first level's load (round 333's run with round 331's port
files: the stand-in's record, size 0, from 5 s; the game's own block, a
buffer of 0x4000 bytes, from 192 s). link.py finds such a record the way
`port/window/demo.py` does (its `own_answers`): the global's address taken
in a game file (`src/*.cpp`, `include/*.h`), not in a comment or a string,
not a logical and, not a field's or an element's address through it, not
a longer name; and only in code the link compiles (`#if 0`, and
`#if GAME_BUILD` or `#if !GAME_BUILD` as the link defines it, are
followed; a source file the link does not build is left out).

Round 331 kept a stand-in asked for such a global and said so, while the
record was not on main. Round 332, with it on main, **retired the
stand-in**: its block left `port/link/stand_ins.cpp`, and link.py sorts
each `--stand-in` name (`stand_in_choice`):

- the game source fills the global itself in this link: **left out**, and
  said before anything is built, in the run's notes, in `run.txt` (a
  `stand-in` row, `left out`) and in the summary ("stand-ins asked but
  left out", which since round 333 points back to those words, as a GCC
  link's reason differs):
  "--stand-in g_484b38: left out: the game source fills g_484b38 itself in
  this link (GAME_BUILD=1), through a start-up registration that takes its
  address (src/unknown_2d7540.cpp:168); a stand-in would fill it before
  the game's main runs, so the game's start-up would make no block of its
  own (it would make its own only when it makes its services again, at the
  first level's load) (port/link/stand_ins.cpp has no stand-in for it:
  retired)";
- the file offers it and the game does not fill it: kept, as before;
- the file does not offer it (retired) and the game fills it only in the
  other build or in a file this link does not build (a GCC link has no
  `GAME_BUILD`, and its `src/unknown_2d7540.cpp` does not compile): left
  out too, with words that say nothing fills it in this run;
- any other name: refused before anything is built, as before.

So the scripts that pass `--stand-in g_484b38` by default (lane 14's
system-link game test; port/play, port/speed and port/winplay pass the
user's) link on, and every run gets the game's own block. `link_test.py`'s
`standown` check covers the rule and the words in a made-up root, and its
`standin` check covers the stand-ins file's machinery with a made-up file
of its form, that the tree's file offers no stand-in whose global the game
source fills itself, and that `--stand-in g_484b38` is not refused.

Round 333 ran it in game: two runs started together on the same optimised
objects (`--game-opt 2`, `--port-opt 3`, Vulkan, 600 s, lane 3's menu
script into the campaign, the player's executable for the physics
library's start-up values, `--stand-in g_484b38` asked in both, samples
every 5 s watching `g_484b38` and the size word at `+0xc` of what it points
at), one with round 331's port files (the stand-in kept) and one with this
round's (left out):

| Port files | `g_484b38` in the menus (5 s) | At the first level's load (192 s) | At the second level's load (384 s) | Game ticks at 600 s |
| --- | --- | --- | --- | --- |
| round 331's: the stand-in kept | the stand-in's record in the image's data, size 0 | the game's own block, size 0x4000 | unchanged | 2,253 |
| round 333's: left out | the game's own block, size 0x4000 | unchanged | unchanged | 2,324 |

Both reached the second level and ended at the time limit through `exit`
with no fault; the menus and both loads came at the same seconds.

Stop 9's stand-in is not here: how the port's build passes the physics
solver's validation (data the source leaves out on purpose) is the
maintainers' decision, so it stays a scratch change for measurement only.
link_test.py's `standin` check covers the file's machinery and the option.

### Where the run stops (the port's compiler)

On main as of round 304 every port lane's layer is merged, every game file
compiles with the port's compiler, the image lacks no name, and the game
source answers every layout question the data runs of rounds 301 to 303
found: the loading text's vertex format, the 8,000-byte block and the
orientations storage's alignment (round 301), the main menu's world view
(round 302) and, since 2026-12-12, round 303's stop 7 (`function_32350`'s
light shape is 0x7c bytes). No run needs a stand-in:

| Build | Missing functions the run goes through | Where it ends |
| --- | --- | --- |
| main, `--run`, no game data | 0: the host link leaves no name undefined | still going at the time limit, in the frame loop (below) |
| main, `--run-through --fake-objects` | 0 | the same |
| main, the game's data on `d:` | 0 | still going at 120 s: the title screen, waiting for the start button (below) |
| main, the data and the scripted gamepad (`--press`) | 0 | through the profile, the main menu and the campaign's screens into the first campaign level's load, past round 303's stop 7: at 392.7 s a null write in the level's first physics step (stop 8, below) |
| a scratch fix root with stop 8 answered | 0 | the same screens and load: at 389.8 s a null read in the physics solver (stop 9) |
| a scratch fix root with stops 8 and 9 answered (round 304: also stop 10, answered on main since 2026-12-13) | 0 | past the load: **the first level's opening draws** (about 6 frames a second in software); still going at the time limit (760 s in round 305), but the level restarts about every 16.5 to 18 s: its player's unit falls through the floor from the first ticks (below) |
| the same with the floor change (round 306: slot 15 of the physics library's convex shape and the pair's two corner limits as `signed char`, the coordinator's commit on machine 3's branch, applied in the scratch root only) | 0 | the player's unit stands on the floor from tick 9 and the restart cycle is gone: **the first level's opening plays to its end** (game time 5,732 at 566.8 s); then **stop 11**: the old map's disposal never ends (below) |
| the same with stop 11 answered (measurement only) | 0 | the map changes and **the second level starts** (551.5 s); its player's unit stands too; from 747.6 s (tick 912) to the time limit (1,200 s, tick 3,026) the picture does not change and one script thread tests a condition each tick: the player's look, input the console would wait for too (below) |
| the same with a `--pad-script` that looks and walks (round 306) | 0 | the look tests and the walk test pass and the tutorial goes on; at 1,047.4 s (game time 2,781), as the player's unit walks up to the level's other biped, **stop 12**: a return 12 bytes low in the physics library's bounding-volume agent, a jump into the heap (below) |
| main since 2026-12-13 (the floor change, stop 11 and the four pair agents' tables, commit 389edf997, all in the game source), a scratch root with stops 8 and 9 answered and the same `--pad-script` (round 307) | 0 | the second level from 570.9 s; the walk test passes and, at 1,176 s (game time 2,539), with the player's unit about 0.8 from where round 306 found the level's other biped, the bounding-volume agent makes its child agent: `create[22][23]`, `function_2ed8b0`, a `pair_2ed810` with its table's seven slots; **no stop 12**: still going at the time limit (1,300 s, game time 2,989), the tutorial's script polling its next test every tick (function 259 of an object against 1.0; item 14) |
| the same with the Vulkan backend (`HALO2_PORT_GRAPHICS=vulkan`), `--port-opt 3` and the menu presses 25 s apart (round 307, seven runs) | 0 | the second level from about 363 to 377 s, at 21 to 28 ticks a second; in six runs no fault to the time limit (420 to 1,000 s), in one **stop 13** (item 15): a null read in a draw (`function_16b90`) in the second level's first frame; round 308's 37 runs at these settings passed it, round 309's 120 hit it once, and that run showed the cause: the backend writes a stale, zero-filled image over the shader's parameters; the tutorial's look tests lead to the walk test in some runs and to a look-at-a-marker test in others (item 13) |

**Without the game's data.** The sound start-up runs on lane B's device
and the game reaches its frame loop: lane 4's device presents 60 frames a
second, each cleared and none with anything drawn. At the time limit the
main thread waits in the device's paced swap, called from the game's
present (`function_13f10`), from `function_223240`, one loop pass
(`function_12b450`), `function_137c20`, the main loop (`function_12b690`)
and the game's main (`function_12190`).

**With the game's data (rounds 304 and 305).** The user's copy of the disc's maps
folder on `d:` (`HALO2_PORT_DRIVE_D`, read only; nothing of it is in this
repository, and no map is named here). In the order the run meets them,
on main (times from runs without the file trace; a traced run is about
0.1 s later at the start and up to 40 s later in the menus):

- 0.1 s: the font table and its fonts are read and copied to `z:`; the
  loading screen.
- 0.15 s to 2.2 s: the first map is read.
- 2.3 s: the main menu's session starts (the physics world, a second map,
  the structure's index). **The first sound update**: the mixer moves
  from then on (2.41 s).
- 2.8 s: **the first draw call. The world view draws on main**. From
  frame 136 **the title screen**: the logo, its "press start" line and
  the 3D scene behind them, drawn by lane 4's pixel stage in software, so
  a title frame takes about 3 s (228 and 233 frames in 120 s in round
  305's traced Start and End runs). The game waits there for the start button; a run has no input
  device.

With the scripted gamepad (`--press start-button@8/6,a-button@50/3,
start-button@100/3,a-button@140/3,a-button@185/3,a-button@215/3,a-button@300/3`)
the game's own screens follow, in order (the times are the presses'; each
screen shows 10 to 25 s after its press, up to 50 s with the file trace,
since a menu frame takes about 1 s):

1. 8 s, start: **choose profile** ("Create New Profile", and a "Default"
   entry the dpad did not select).
2. 50 s, A on "Create New Profile": **the profile name keyboard**, with the
   game's default name.
3. 100 s, start ("done"; the A press at 140 s lands on the keyboard too
   when the run is slower): the profile is written to `u:` (2 files) and
   **the main menu** follows (campaign, Xbox Live, split screen, system
   link, settings).
4. 185 s, A on "campaign": **campaign options** (new campaign,
   cooperative).
5. 215 s, A on "new campaign": "saving game" (3 files on `u:`), then
   **choose difficulty** ("normal").
6. 300 s, A on "normal": **the first campaign level's load**: the loading
   screen, its percentage rising. Round 303's stop 7 (the light shape's
   buffer in `function_32350`) is answered on main, and the run passes
   that point with no fix root.
7. **Stop 8** (answered on main since 2026-12-16: the solver workspace's
   registration record, 52cf5503f in batch 672, under `GAME_BUILD` in
   `src/unknown_2d7540.cpp`; round 332 retired the link's stand-in for it,
   "Stand-ins a run asks for" above; owner: the game source; Codex lane B's
   game-build work), 392.7 s on main before it: a write at address 0x10 in `function_31c100`
   (`src/unknown_31c100.cpp`, `scratch->active = 1`), from
   `class_3193c0::integrate` (`src/lane_a_motion_leaves.cpp`),
   `class_31ad80::integrate` (`src/unknown_31a8c0.cpp`) and
   `simulation_316a20::function_316a20` (`src/unknown_316a20.cpp`): the
   level's first physics step. Its scratch block `g_484b38`
   (`src/unknown_31c100.cpp:20`) is null: nothing in our source writes it
   (port/online/README.md, item 5: retail's start-up makes it through a
   registration the source does not have; round 310 names the three parts
   the source lacks, under "Declaration questions" below). With it pointing at a
   zero-filled record of its own (no buffer, so each step lays its
   workspace out from the allocator's stack area; the game source is never
   changed). From round 309 to round 331 that was
   `--stand-in g_484b38` (above); rounds 304 to 308 changed a scratch
   copy of the game file instead. The run goes on to:
8. **Stop 9** (owner: the maintainers' decision), 389.8 s: a read at
   address 0 in the physics solver, of data the source leaves out on
   purpose (docs/RECOMPILING.md). The scratch fix root goes past it for
   measurement only; how the port's build should is the maintainers'
   decision. The run goes on to:
9. **Stop 10** (answered on main since 2026-12-13: `include/render_memory.h`
   makes `g_487b18` the arena's field at +8, every function still
   matched), 383.7 s in round 304, at
   "LOADING 95%": a read of an address past the image in
   the graphics device's vertex shader constant setter (`port/graphics/graphics_state.c`;
   the device reads the constants the game passes), from `function_152a0`
   (`src/unknown_01cf50.cpp:2517`), `function_4d830`, `function_4daa0`,
   `function_4d9c0`, `function_4d0b0` and `function_3bc30`.
   `function_152a0` finds its transform table with `table_entry_data`
   (`src/unknown_023540.cpp:994`, retail 0x1d6b0): `g_487b10.data` plus
   the handle. The handles come from `render_memory_allocate`
   (`include/render_memory.h`), which hands out pieces of `g_487b18.data`,
   and the table is written there (`src/unknown_01cf50.cpp:6895`,
   `src/unknown_03f2b0.cpp:1157`). Retail's 0x487b18 is 0x487b10 + 8: the
   render memory (its size, then 0x27000 bytes) is the arena's `field_08`
   and `data` (at +0xc), and the frame's reset of either is a reset of
   both (`function_2b5d0` clears `g_487b18.size`,
   `src/unknown_023540.cpp:564`; `function_01d660` clears the same field
   under the arena's name, `:601`). Until 2026-12-13 our source defined
   two globals (`g_487b10`, an `s_487b10_arena`, in
   `src/unknown_023540.cpp`; `g_487b18`, an `s_matrix_workspace`, in
   `src/unknown_03f2b0.cpp`), so the lookup read the arena's own bytes,
   not the table: the row index it read there sent the pointer 1.27 MB
   past the arena, beyond the image. With `g_487b18` the arena's field at
   +8 (round 304's fix root; on main `g_487b10` is defined at
   `src/unknown_023540.cpp:538` and `g_487b18` names its field,
   `include/render_memory.h:35`), the run goes on to:
10. **The first level's opening**: from about 365 s, when the draw calls
    start to climb again after the load, the level's own pictures draw
    (the scene, its models and the chapter caption), about 6 frames a
    second in software; still going at the time limit (720 s and 1,500 s
    in round 304, 760 s in round 305). Round 304's frame samples repeated
    one cycle of about 17.5 s from about 415 s to the end. **Round 305's
    samples (`--sample`, `--watch`) say what the cycle is: the level
    restarts, because its player's unit falls through the floor.** In the
    scratch fix root (stops 8 and 9 answered with stand-ins, measurement
    only):
    - The game time steps back to 0 about every 16.5 to 18 s of the run,
      each time from about tick 182 to 198 (some 6.5 s of game time at 30
      ticks a second; while the level draws in software the run gives it
      about 11 to 12 ticks a second, against 30 in the menus).
    - The players' record pool holds one player, and it has its unit from
      tick 1. From then on the unit falls straight down: its height
      goes from 25.3 to -49.8 by tick 182 in the first level, and from 3.5
      through the floor that the level's other objects rest on (2.9, at
      about tick 18) to -85.5 by tick 198 in the next. Its x and y move
      by less than 0.01. The heights fit one constant acceleration from
      tick 3 to the end, 0.00467 units a tick squared (4.2 units a second
      squared; the residual stays under 0.05), so nothing ever holds the
      unit up: a free fall under the game's gravity from its starting
      point. The biped's physics mode (`physics_mode`, +0x3dc in
      `src/bipeds.cpp`) is 1, the mode it starts in, for the whole fall
      and 3 once it is dead: the physics step never reports ground.
    - Between tick 23 and tick 50 the falling unit dies:
      `function_d9640` (`src/damage.cpp`, the damage a report brings)
      calls `function_ca0b0` (`src/unit_object_type.cpp`, the unit's
      response to damage), which calls `function_caa60` (the unit's
      death), and the player lets go of its unit there
      (`function_14cad0` with no unit; read in a scratch copy of its file
      that keeps its three callers in a scratch global, read with
      `--watch`).
    - From the next tick the players' census (`function_152340`,
      `src/unknown_1502e0.cpp`) finds every player without a unit and
      with no respawn flag (`g_4e8c20` +4 and +5, `include/game_loop.h`'s
      `revert_requested`), so the revert countdown
      (`game_revert_countdown_update`, `src/game_loop.cpp:342`, called
      from the game tick, `game_loop_run_ticks`, `src/game_loop.cpp:76`,
      in each loop pass, `function_12b450`) starts at 5 s of game time
      (150 ticks; `g_4e6948`'s `revert_ticks_left`, seen counting down
      from 148) and at zero asks the main loop to revert
      (`main_globals.unknown6f`).
    - The loop pass (`function_12b450`) reverts (`function_12ba30`,
      `function_123f60`): with no saved game state to go back to it asks
      for a level restart (`main_globals.reset_map`,
      `src/unknown_123b30.cpp:303`), which `function_12ba90` makes
      (`function_18e700`): game time 0, the scripts' threads made again,
      the unit given again at its starting location, and the fall again.
      The first time, in the first level, the restart goes through 16 s
      of "LOADING 0%" and comes back with another set of script threads
      (6 instead of 92); from then on each restart takes under a second.
    So the cinematic waits on nothing: the scripts sleep until their own
    game ticks (`scripts.tsv`) and never get past tick 198. No fault and
    no missing name stops the run. (Round 306's watches correct one point:
    the 16 s "LOADING 0%" after the first revert loads **the second map**.
    The first level's player unit is record 0x36 of the object table; from
    then on it is record 0xa6, with the second level's physics bodies, and
    the 16.5 to 18 s cycle is the second level's restart.)
11. **The fall's cause and the floor change** (round 306). Lane 14's round
    232 traced the units' fall to two functions of
    `src/unknown_2fefd0.cpp` (0x2fefd0 and 0x2ff0c0) that keep each
    shape's slot-15 answer, the closest-point search's corner limit (-1,
    1, 2 or 3), in a `bool`; the port's compiler reads a `bool` by its
    lowest bit, so the search starts with the wrong limits and finds no
    contact. The coordinator's change (slot 15 and the pair's two fields
    as `signed char`, in that file and `include/convex_pair_2ee2e0.h`;
    every function still matches) is on machine 3's branch. Applied in the
    scratch fix root only, with a measurement print at each biped physics
    step (`function_1e55d0`, `src/unknown_1e55d0.cpp`: the unit's physics
    component's contact list, count at +0x8c, entries of 0x48 bytes with
    a height at +0x24 and a normal at +0x28):
    - Without the change: the first level's player unit (physics
      component 0xe1950016) has 0 contacts on each of its 181 ticks and
      falls from 24.94 to below -33; the second level's falls from 3.11
      in the same way on every pass.
    - With it: the same unit has 0 contacts on ticks 1 to 4 (it starts
      0.05 above the floor), 1 contact on ticks 5 to 49 (height 24.89, the
      normal straight up), and from tick 9 on it rests at 24.888 for the
      rest of the level (5,731 ticks); from tick 50 its contact list is
      empty while it stays where it is (the body at rest). The census
      never finds the player without a unit, there is no revert, and the
      game time runs 0 to 5,732 with no step back. In the second level the
      player's unit (component 0xe1d3006b) lands by tick 9 at 3.06 and
      has 2 or 3 contacts on every one of its 3,028 ticks; the level's
      other biped lands at 3.01 with 4 contacts for its first 214 ticks.
    - So stops 8 and 9's stand-ins were not why the unit fell: the
      physics step with them finds the floor once the corner limits are
      read whole.
12. **Stop 11** (answered on main since 2026-12-13, commit e8b671ec0;
    it was a declaration question of the game source), 566.8 s with the
    floor change: the first level's opening
    plays to its end (game time 5,732), the script threads go, and the
    main loop changes maps (`function_18e810`, `function_18e8b0`,
    `function_18eb80`, `function_137d00`, `function_18edb0`). In
    `texture_cache_dispose_from_old_map` (`src/unknown_12c0d0.cpp`),
    `function_12d0a0` gives back every block the texture cache lent,
    calling the first lent block's release until the list is empty; the
    first block's release, `function_1db90` (`src/unknown_01dcc0.cpp`,
    for entry 18 of `g_4b4b58`), frees only the block the entry holds, so
    a block lent for entry 18 that the entry does not hold stays first in
    the list and the loop never ends (every main-thread sample from 567 s
    to the time limit, 153 s, is in those two functions; game time
    stays at 5,732). Such a block was lent by `function_13b90`
    (`src/unknown_01cf50.cpp:1896` on main): its test, then written
    `(g_4b5690 || function_1dc40(18, 640, 480))`, lent a block for entry
    18 each time a timed effect started unless `g_4b5690` was set, and
    `function_1df20` refuses to put it in an entry that already has one.
    In retail 0x4b5690 and 0x4b569d are entry 18's `data` and `flag95`
    (0x4b4b58 + 18 x 0x98 + 0x88 and + 0x95; the other functions that
    test entry 18, `function_1de50`, `function_25960` and
    `function_34420`, name them that way and compile to the same
    addresses); our source defined them as two globals of their own
    (`dword g_4b5690; byte g_4b569d;`, in `src/unknown_01fbb0.cpp`),
    which nothing set. Round 306 measured the answer in a scratch root
    (the two names made views of entry 18's fields); main now reads the
    fields themselves, `g_4b4b58[18].data` and `.flag95`, in the four
    functions that named the globals (`src/unknown_01cf50.cpp:1896` and
    `:9180`, `src/unknown_01fbb0.cpp:74-77`,
    `src/unknown_29f5b0.cpp:9812-9813`). Entry 18 then holds the block
    its lock describes, the list is empty after the disposal, and the run
    goes on to:
13. **The second level** (from 551.5 s in that root): "LOADING 0%", the
    profile's update, the chapter caption in a letterboxed opening; the
    player's unit stands (item 11). From tick 912 (747.6 s) to the time
    limit (1,200 s, tick 3,026) the picture does not change and no script
    thread changes: one (script 76) has tested a condition every tick
    since tick 524 (`sleep` until the current tick, evaluating
    `function_2081e0`, script function 6, inside `function_2089b0`,
    function 21), the others are dormant or wait until another wakes
    them. `scripts.tsv`'s expression column names the test:
    `function 6[function 112[function 28, 7, 3.0], function 500]`: a unit
    of the players (`function_29f480`) sees object 7 within 3 degrees
    (`function_29f850`, `src/unknown_29f5b0.cpp:720`), or the player's
    unit looks down past a threshold (`function_2a9430`: the pitch of its
    facing, `function_187f30`, `src/unknown_187ec0.cpp:104`, against
    `g_54e880`). **The level waits for the player to look; it is not a
    stop of the port.** With the scripted gamepad's look stick (a
    `--pad-script` file) pushed up and down in turn the tests pass one
    after another (object 7 or looking down; object 10 within 5 degrees
    or looking up, function 499; then object 7 again), and from tick 1,009
    script 76 waits in a `sleep_until` whose test is `if (not (function
    33[trigger volume 1, the players])) ...`: the level now waits for the
    player to walk (still going at 1,250 s, tick 3,125, no fault). With
    walks added (forward 10 s at a time, a quarter turn and A between
    them) the walk test passes at 806.1 s and script 76 goes on through
    the tutorial's next tests (ticks 1,033 to 2,259), until stop 12.
14. **Stop 12** (owner: the game source; the physics library's agents):
    at 1,047.4 s (game time 2,781), with the player's unit 1.5 from the
    level's other biped, a jump to 0xf4765bec (the heap). The fault's
    registers and stack words say how: the stack pointer is 4 above the
    pairs' time search's (`function_317950`, `src/unknown_3163c0.cpp:356`)
    own at its call of a pair's agent (slot 4, four arguments), the words
    there are that call's arguments, the target is the second body and
    ebp the input. That is the agent's epilogue (`pop` esi, edi, ebx, ebp,
    `ret $0x10`) run 12 bytes low: ebp from the slot of the caller's esi,
    the return from the slot of its edi. ecx holds the base pair
    collector's table, which only its constructor and destructor load; the
    agent that fits is `lane_b_bv_agent::process_collision`
    (`src/unknown_2e6d40.cpp:86`), whose last call is its local overlap
    collector's destructor. On the bounding volumes' first overlap it
    creates its child agent (`table->create[first][second]`) and calls
    `child_agent->slot_4(...)` with four arguments; a slot-4 function that
    pops 4 bytes leaves the stack 12 low. No direct call in the run image
    differs from its callee that way. A second run with a print there did
    not walk to the other biped (no child agent was made, no fault), so
    the created agent's class is the open question: which create function
    the table holds for the pair and which table of virtual functions the
    object it returns has.

    **Named and answered (round 307).** A print in a scratch root's copy
    of the agent (once a pair of shape types, in its constructor, when the
    two bodies first meet, and at each child agent it makes) gives one pair
    in the whole run: the bounding volume is shape type 8, the shape inside
    it type 22, the other body's shape type 23 (the bounding volume's own
    agent comes from `create[8][23]`, `function_2dae40`). The child agent
    comes from `create[22][23]`: `function_2ed8b0` (retail 0x2ed8b0,
    `src/unknown_2ed770.cpp`, which `function_2ed9b0` registers for type 22
    against any type, both ways round), and it returns a `pair_2ed810`.
    Retail's table for that class (0x412be4, as the source records it) has,
    after the destructor, seven slots; its slot 4 is 0x2ed7f0, an empty
    function of four arguments (matched, 3 bytes: `ret 0x10`), so slot 4
    really takes the four arguments `process_collision` passes. In round
    306's image the class's table held its destructor alone, so slot 4 was
    read from the table after it: the list agent's deleting destructor
    (`list_2eda30`, one argument, `ret 4`), 12 bytes short. Main's commit
    389edf997 (2026-12-13, found by lane 14's system link test; after round
    306's last run) gives this class and three more pair agents
    (`bounded_2e9530`, `indexed_2f28b0`, `bounded_2fb0f0`, the other three
    one-slot tables of round 306's image) retail's seven slots in the game
    build. With it the run makes the same child agent at 1,176 s (game time
    2,539), as the player's unit walks up to the other biped, and goes on
    to its time limit (1,300 s) with no fault. In this round's image every
    object a registered create function returns, and the dispatcher's
    default, has a table whose slot 4 pops 16 bytes (each create
    function's constructor read from the image's code, its table's slots
    and the bytes each slot's function pops).
15. **Stop 13** (round 309 caught it with its cause, below: the port's
    Vulkan backend writes a stale, zero-filled image over the second
    level's tag block; the fix is in the graphics layer, lane 4; rare in
    rounds 307 to 309, in about half the Vulkan runs to the second level
    on main since lane 4's rounds 340 to 342, round 310 below; lane 4's
    round 343 drops the image, and with it no run of round 311 had the
    write-back or stopped, below; on main since 2026-12-14, and no run of
    round 312's hunt on main had it, below):
    in one of seven runs with the Vulkan backend, `--port-opt 3` and the
    25-s presses (round 307), a read at address 0 in `function_16b90`+0x37
    (`src/unknown_0167a0.cpp:179`, matched): `*(long const *)parameters`
    with `material_parameters(tag)` null. It did not come back in round
    308 (37 more runs at those settings and 5 with the
    background map copy made faster: 1 of 44 at the settings).
    - **The faulting draw** (the kept run's stack words): the tag is
      0xec190aa4, entry 0xaa4 of the tag table; the call's indexes are 0,
      3, 0, 0; it is the one record (source 1, key 0x0aa4) of a mode 3
      call of `function_3bc30`, after a call whose record had key 0x006e.
    - **The tag is the second level's own shader.** A scratch print of
      entry 0xaa4 at each new tag table: in the first level it is a `wgit`
      tag (datum 0xec1c0aa4), in the second a `shad` tag with datum
      0xec190aa4 and its data at 0x8074a2fc, an address the faulting stack
      also holds. In passing runs the second level's first draw is tag
      index 0x6e and the first draw of 0xec190aa4 follows with indexes 0,
      3, 0, 0. So the fault was in the second level's first frame, not a
      draw during the switch, and not a record left from the first level.
    - **One word read 0.** The shader's parameters pointer, at 0x8074a320,
      reads 0x8074a3a0 in every passing run. The tag table and the tags
      lower in the block were right. The tag block is 5,656,576 bytes in
      the first level and 7,397,376 in the second, both from 0x80061000,
      so the word is in the part the first level did not use as tag data.
    - **Ruled out by reading the game's code**: a short or early read
      (`cache_files_load_map` checks the byte count; the read task seeks
      before each 256 KB piece and reports done only at the full count;
      one worker thread); a copy reported done too soon (count and
      checksum of every chunk, flush, header, and only then is the map
      open); the port's file calls (`lseek`, `read`, `write` on one
      descriptor, no buffer); a late read of the old level (the map's
      close waits for categories 2 to 6). Ruled out by runs: which way the
      switch takes (the blocking wait in the plain runs, a direct load
      when the copy is made faster: both pass), a world draw during the
      switch (none: `function_3bc30`'s only caller is the world pass), a
      failed copy (none seen). The stack's `async_copy_file` words are the
      font files' copy (`src/font_loading.cpp:381`), not a map's.
    - **Two late writers tested in runs, neither seen.** The switch's
      wait (`function_18f100`) puts a temporary texture cache over all
      free physical memory, from 0x80061000 up, where the next tag block
      is then read. (1) The map copy's buffer is memory that cache lends
      (`function_12d2f0`, a header just under the buffer that
      `function_12d520` writes through): in five runs with a print it is
      1 MB at 0x80062000 and is taken back before the load's first read,
      its header whole each time. (2) A texture read asked by a loading
      frame and served after the load's own reads (priority 6 against 2,
      5 and 7; nothing waits for category 3 between the wait and the
      load): in three runs with a print of every read into that range no
      texture read is asked during the wait, and only the load's three
      reads land in the tag block.
    - **Where the word is.** 0x2c3320 into the load's second read
      (3,047,424 bytes at 0x80487000), in its last 256 KB piece; that
      read ends at the end of the map's file, so it is also in the last
      chunk the copy wrote, about a millisecond before the load read it
      in the plain runs. Left to test after round 308 (round 309's
      answers below), in order: the cache file's tail
      when the load reads it; a write after the read by the port's
      graphics layer into memory the temporary cache had handed out (the
      fault came with the Vulkan backend); the read delivering other
      bytes than the file holds.
    - **The prints** are scratch patches for a measurement root, kept
      outside the repository. The deciding one keeps a copy of the tag block as the
      load read it and, when a tag's parameters are null, prints the
      tag's bytes three ways: memory now, as read, and the file now.
    - **Round 309: the file and the read are right; the port's Vulkan
      backend writes a stale, zero-filled image over reused memory.** In
      120 runs at the same settings stop 13 came back once (2 of 164 in
      rounds 307 to 309). In every run, every map copy's cache file
      equals its source byte for byte when the copy ends, and every load's
      two reads equal the cache file. But the backend
      (`port/graphics/graphics_vulkan.c`) keeps up to 8 images of render
      targets by physical address and copies an image's pixels back into
      its memory when the game samples a texture inside it
      (`port_vk_texture_of`), touches it, or retires it while it is newer.
      Render surface 18 (`function_1dc40(18, 640, 480)`,
      `src/unknown_01dcc0.cpp`; 1,228,800 bytes) is memory the texture
      cache lends (`function_12d400`); the game draws into it in the first
      level, and the cache takes it back at the switch (its release,
      `function_1db90`, then `function_12d520`). Nothing tells the
      backend, so its image stays. After the second level's load the first
      texture sampled inside that range has the backend write the image
      over it: in each of the 114 runs with the print, once, 45 to
      1,518 ms after the second level's map wait ends (its first frames).
      The image is mostly zero (all 1,228,800 bytes in 50 of the 72 runs
      that counted, 1,202,159 in 21, 541,577 in one), so the write-back
      clears that memory.
    - **Where the surface sits decides it.** The cache picks a lend's
      place by the age of the blocks it would push out
      (`function_13d370`). At the first level's start the cache lends
      4,186,112 bytes for a moment and then the surface: given back
      first, the surface takes its place (52 to 60 KB up); still held, the
      surface goes above it. That lend was at 0x79d000 in 117 of the 120
      runs and at 0x7b3000 in two, so the surface sat at 0x7ab000,
      0x7c0000 or 0xbac000, above the second level's tag block (0x61000
      to 0x76f000); the write-back cleared 438,155 to 1,205,397 bytes of
      other level data and nothing faulted. In one run (b17a) the lend
      went to 0x6fb000 and the surface to 0x70a000 to 0x836000, over the
      tag block's tail and the word at 0x74a320. There the load's tag data
      was right as read and as the first draw read it; 45 ms after the
      map wait's end the write-back changed 246,600 bytes, 213,657 of them
      in the tag block (from 0x70a004); the next draw of shader
      0xec190aa4 found its parameters null, and the run stopped at a read
      of address 0 in `function_16b90`. Round 308's three-way print then
      showed the tag's bytes zero in memory and right both as read and in
      the file now (101 pages of the block all zero, none as read).
    - **A candidate fix, tried in a scratch root** (lane 4's and lane 12's
      files there changed, never in the tree): the game calls
      its physical-memory protect call (port/runtime/memory.c) with write access on memory it is about to fill
      or has handed back (the cache's lend, `src/unknown_12c0d0.cpp:533`,
      and give-back, `:973`; a render surface's lend,
      `src/unknown_01dcc0.cpp:258`; the tag block,
      `src/unknown_122870.cpp:118`); the runtime then tells the graphics
      layer, which drops every image over that range without copying it
      back. In 30 runs the backend dropped the surface's image twice a run,
      when the cache took the memory back, and no write-back came after
      the second level's load (every run without the fix has one); no
      stop 13 (too few runs to show it gone), and the runs reached the
      second level and played on as the runs without the fix do (230 to
      950 ticks by 440 s, by when the switch came and the machine's
      load).
    - **Round 310: on main stop 13 is no longer rare, and the fix needs
      only the graphics side.** Lane 12's round 269 put the runtime's
      half on main: the platform's page-protection call reaches the one function host code
      gives it with `port_host_physical_protect_call`
      (port/runtime/host_memory.h). Lane 4's rounds 340 to 342 changed
      the backend and the place surface 18 takes: in the first level it
      now sits at 0x6ac000 to 0x7d8000 or 0x6c1000 to 0x7ed000 in about
      half the runs, over the second level's tag block's tail (0x61000 to
      0x76f000) and the word at 0x74a320 (16 of the 32 runs that reached
      the first level). Without a fix every run with that place stopped:
      6 of 6 (8 runs reached the second level; the 2 whose surface sat at
      0x7ab000 or 0xaad000 played on), 51 to 77 ms after the second
      level's map wait ends, each after the same write-back as round 309's
      run b17a (552,106 to 738,395 bytes changed, 388,099 to 549,494 of
      them in the tag block): at stop 13's read, `function_16b90`+0x50d,
      a null parameters pointer in four where the image's bytes there were
      zero and a read of address 0x80c10 in one where they were not; and
      in one in another reader of the block, `cached_bitmap_texture`
      (`src/unknown_01cf50.cpp`), a bitmap pointer made of pixel bytes. A scratch change to the backend alone (a function given to the
      runtime when the backend comes on, which drops every image over a
      range the game opens with `PAGE_READWRITE`, unread) removed the
      write-back and every stop: 16 runs, 7 of them with the surface over
      the tag block, each dropped the image at the cache's give-backs in
      the first level and played on in the second level to the time
      limit (720 s; 1,438 to 1,982 ticks there). The scratch patch
      is lane 4's to take (port/graphics/graphics_vulkan.c); the
      software backend keeps no image and is not affected.
    - **Round 311: lane 4's round 343 removes it, in game.** Lane 4's
      round 343 (its commit c13f029f1, not on main on 2026-12-14) gives
      the runtime a function when the Vulkan backend comes on
      (`port_vk_memory_handed_on`, with `port_host_physical_protect_call`):
      after each change of page protection the game asks for, every image
      over those pages goes, its pixels not copied back
      (`port_vulkan_handed_on`), whatever the protection. Measured with
      this tree and lane 4's `port/graphics/` from that commit in scratch
      roots (round 310's prints, and one in the drop), with the Vulkan
      backend, `--port-opt 3`, the presses 30 s apart, 720 s,
      `--stand-in g_484b38` and stop 9's scratch change, 6 runs at a time: 23 of 24 runs reached the
      second level (one never left the menus on the loaded machine: 641
      frames in 720 s), 13 of them with surface 18 over the second
      level's tag block's tail (at 0x6ac000 in 11, 0x6c1000 in one and,
      new, 0x607000 in one). In each the backend
      dropped the surface's image once or twice when the cache took the
      memory back (the game handed on exactly the surface's range, its
      image newer than memory), no image was written back after the second
      level's load, no run stopped, and every one played on in the second
      level to the time limit (1,014 to 1,864 ticks there). Without it, the same
      tree, settings and prints (6 runs, all to the second level): the 3
      with the surface over the block all stopped (stop 13 twice, at
      `function_16b90`+0x50d with the parameters zeroed; once in
      `cached_bitmap_texture`+0x19, as in round 310), after a write-back of
      552,106 to 744,049 bytes, 388,099 to 553,796 of them in the block;
      the 3 with the surface at 0xaad000 had their write-back away from
      the block and played on. With round 343 on main, a Vulkan run to the
      second level needs no fix of its own; a hunt on main then shows it.
    - **Round 312: gone on main.** Main has lane 4's round 343 (and its
      round 344). The same hunt on main with no scratch graphics (round
      311's settings and prints, one more print in the drop, 2 batches of
      6 at once): 12 of 12 runs reached the second level and played on to
      the time limit (720 s; 666 to 1,242 ticks there), 3 of them with
      surface 18 over the second level's tag block's tail (at 0x6c1000
      once and 0x6ac000 twice; the other 9 at 0xaad000, clear of it). In
      every run the backend dropped the surface's image once, when the
      cache took the memory back (the handed-on range exactly the
      surface's, 362 to 435 s into the game's clock), no image was
      written back into the game's memory after the second level's load,
      and the cache file's copies and the loads' reads equal their
      sources (30 copy ends and 18 loads a batch, 0 pieces differ). The
      data folder's listing hashed the same before and after each batch.

At the time limit the snapshot says where the time goes: the main thread
waits in the host C library's condition wait under the graphics device's
raster (`port_raster`, from `port_target_draw`), and the raster threads
run in the pixel stage (`port_pixel_shade`, `port_raster_band`) and in the
host's maths library (`libm.so.6`, at its `floorf`, from the pixel stage's
texture sampler).

The network page heap: the network configuration's initializer writes its
two sizes (1 MB and 64 KB), and the network stage start takes 1 MB and
places the heap at 0x82638000, inside the console's physical range the
runtime reserves; no global is missing, so no stand-in is involved.

In every report a caller's or a stack entry's offset is the call
instruction's last byte (the return address minus one), so it names the
call, not the instruction after it (`function_1253d0+0x1ef` returns to
`+0x1f0`).

Before the renamed link (`--no-rename`) the run went to the wrong function
after the second missing call: the game's graphics device release went to
port/online's voice engine release, and the run faulted outside the image's
code (below).

## Microsoft names and the linkers

A Microsoft name such as `?v3@c_main_menu_screen@@UAEXXZ` carries `@`, and
both linkers read `name@rest` as a symbol version of `name`. GNU ld makes
the names of every class's function `v3` (with no parameters) one symbol
`?v3`: two definitions clash (908 "multiple definition" errors in the
port's link, every class's numbered virtual slots `v0` to `v19`,
`get_load_proc`, `update`, `cast_ray` and others), and with
`--allow-multiple-definition` the first definition silently takes every
call. ld.lld cannot leave such a name unresolved at all. So link.py links a
Microsoft-named image from copies of the objects (`link-objects/`, made with
`objcopy --redefine-syms`) whose names have `@` replaced by a character no
name uses (`~` today), puts the same names in its stand-ins, and turns
every name it reads back from the link back into the real one. The game's
objects and every list keep the real names.

A Linux-named link (GCC, clang's linux target) renames the same way when
any object names a Microsoft name. The port's runtimes are written for the
port's compiler, so they define and call Microsoft names, which in a
Linux-named link only the port's own objects carry (238 in 23 objects with
GCC). Since lane B's library joined the link its page allocator calls the
Microsoft-named `operator delete`, which only clang's build of port/compat
defines; with GCC nothing defines it, and ld.lld stopped at that one name:
round 300's Start GCC link failed (0 bytes), and the linker's own offset
table name it would have defined fell into the platform group (the host
check disagreed). Renamed, the link succeeds and the name is listed as
missing like any other; since round 323 the bridge gives it the game's
`operator delete` of that link ("The other way round", under "Linux names
(the bridge)"), and since round 324 in clang's linux link too, where the
compiler layer's own definition steps aside.

### Weak and strong definitions of one name

The game's network page allocator writes its derived class's table pointer
after the library constructor returns, and the game's own file
(`src/unknown_081780.cpp`) emits that table as a weak one-slot table, while
the other files call slots up to 13. port/library defines the same table
strongly, with the slots the game uses (56 bytes). The linkers keep a strong
definition over weak ones wherever each comes in the link, so the image
holds the library's table; `duplicates.tsv` lists every such pair (weak
data a strong definition of another size overrides) with the size the
image kept, so a link that took the weak one would show. One such pair in
the port's link (that table, 4 and 56 bytes, the image keeps 56), and the
same one in clang's linux link since round 313 (12 and 64 bytes: the host's
layout puts two words in front of the slots), where the bridge gives the
port's table its Linux name.

## Linux names (the bridge)

A Linux-named link (GCC, clang's linux target) asks for a platform call by
its plain C name (`GetTickCount`) and for a C++ library function by its
Itanium name (`_Z15function_3e2ff0Pv`), while the port's runtimes, devices
and library calls are written for the port's compiler and define each one
only under its Microsoft name (`_GetTickCount@0`,
`?function_3e2ff0@@YGXPAX@Z`; port/runtime's `PORT_EXPORT` gives the
function that name as its assembler name). Until round 312 every such name
was listed missing (`platform-todo.tsv`: 211 with clang linux, 48 with
GCC; 18 and 2 more grouped "other signature").

Since round 312 link.py bridges them itself, with no change to the port's
code: for each name a game object calls that no object defines and that the
port defines under a Microsoft name (a C name `_Name@N` or `@Name@N` of the
same identifier, or a C++ free function whose `llvm-undname` form has the
same qualified name and parameters), it writes a jump from the Linux name to
the Microsoft one (`linux-names/linux-names.s`, assembled into an object
that joins the link with the port's own code). A jump changes nothing a
call passes or returns, so it is right exactly when the caller and the
definition agree on the calling convention and the bytes of arguments, and
each name is checked first: a generated unit includes a game file that
calls it (the declaration that caller saw) and classifies the name's type
with templates, compiled with the link's own compiler: its convention
(written out for all three, since the probe's clang command makes fastcall
the default), the bytes of its arguments (each rounded up to 4, as both the
decoration and the i386 stack count them) and whether it returns a class or
union. A name is bridged only when the convention and the bytes are the
definition's. Names the host's runtime defines (`operator new` and
`delete`) are not bridged; since round 318 the game objects' calls of them
go to `port/link/game_runtime.c` ("A Linux-named link's own names",
below). `linux-names.tsv` lists every candidate, the name
it jumps to, the game file it was checked in, what the check found, and why
it was or was not bridged; `--no-linux-names` leaves the bridge out.
`port/link/link_test.py`'s `bridge` check links a game file that calls a
standard call, a fast call and a C++ standard call by Linux names with port
code that defines them under Microsoft names only, and runs it: each result
and the stack pointer come out as the calls' own, and a name declared with
4 bytes against the port's `@8` is not bridged.

**The other way round (round 323).** The port's own code sometimes names
a C++ function of the game's by its Microsoft name: the network page
allocator's deleting destructor (`dispose` in `port/library/pages.c`)
releases the allocator object, which the game made with its own `new`, by
calling `operator delete(void *)` as `??3@YAXPAX@Z`. In a Linux-named link
the game's objects call that function under its Itanium name (`_ZdlPv`),
and with GCC no object defines the Microsoft one (the compiler layer
defines it only when clang builds it), so the name was missing: the one
row of GCC's `platform-todo.tsv` since round 300. The bridge now also
writes a jump from such a name to the function the game's objects call
for it: a Microsoft name that only the port's own code calls and no
object defines, declared `__cdecl` by the name itself and not a member,
whose name and parameters are those of an Itanium name the game's
objects call and that the host's runtime, or the port's own definition
for the game (`port_game_<name>` in `port/link/game_runtime.c`), defines.
The jump goes to the port's definition for the game when there is one,
else to the host's: so the allocator's release pairs with the game's
allocation in that link (`??3@YAXPAX@Z` to `port_game__ZdlPv`, the host's
`operator delete` that pairs with the nothrow `operator new` the game's
`new` is there). `linux-names.tsv` has the row, and the summary's bridge
line counts it apart ("the other way round, 1 Microsoft name only the
port's own code calls ...").
`link_test.py`'s `bridge` check has a port file that releases a block by
the Microsoft name and holds the call to the game's `operator delete`.

**A Microsoft-named definition that steps aside (round 324).** Round 323's
rule did nothing where an object defines the Microsoft name, and in
clang's linux link one does: clang builds the compiler layer's runtime
(`port/compat/msvc_runtime.c`), which defines `operator new`, `operator
delete` and their array forms under their Microsoft names for the links
whose game objects carry those names. In a Linux-named link the game's
objects call the four under their Itanium names, defined for the game by
`port/link/game_runtime.c`, so the compiler layer's four are a second
implementation there, and the page allocator's release reached it with a
block the first one had handed out (it refuses such a block). The bridge
now treats a Microsoft name a port object defines like one nothing
defines, when the same holds for it: no game object names it, the name
itself says `__cdecl` and no member, and its name and parameters are
those of exactly one Itanium name the game's objects call that the host
or the port's definition for the game defines. The port object's
definition then steps aside: in the link's copy of that object the name
is made local (`objcopy --localize-symbol`; the object's own calls of it,
if it has any, stay with its own), and the bridge writes the jump from
the name to the game's function. So in every Linux-named link any port
code that names one of the four gets the function the game's objects
get, and a block is released by the implementation that handed it out;
no file under `port/compat` changed. `linux-names.tsv` has a row for
each (its last-but-one column says which file's definition stepped
aside), the summary's bridge line counts them ("N of them defined by
FILE, whose definitions step aside"), and the "link names" line counts
the definitions made local. A name whose Itanium form the game's
objects do not call keeps the port object's definition. The port's
compiler's link (Microsoft names) has no bridge and is not touched.
`link_test.py`'s `bridge` check has a second port file that defines the
array form itself: its definition is local in the link's copy, its own
call still reaches it, and the first port file's call by the same name
reaches the game's function.

**The game's globals the port names (round 324).** The port's own code
also names globals of the game's by their Microsoft names:
`port/library/startup.c`, new on main at this round's start, fills seven
of the physics library's start-up globals (all defined in the game's
source) and declares each under the name the port's compiler gives it
(the Microsoft-decorated name). In a Linux-named link the game's
objects define those globals under their plain names, so the seven names
were missing (grouped "other signature", "only by the port's own code"),
and the host link gave each a zero-filled stand-in: the loader would have
filled the stand-ins and the game read its own, still empty. The bridge
now gives such a name the game's: a global's Microsoft name with no
scope, which only the port's own code names and no object defines, when
exactly one game object defines a global of that plain name. It is a
rename, not a jump (a datum cannot be reached through one): the port
object's reference becomes the game's name in the link's copy, the same
way a datum the port defines takes the name the game asks for. The
Microsoft name says the type, and a plain number type of another size
than the game's definition is refused (the row then reads "not bridged:
the port names it as a number of N bytes; the game's is M bytes"); a
pointer's name stands for a pointer and for an array alike, so those are
taken by name alone. Without a demangler the rule does nothing, like
the two above. `linux-names.tsv` has a row for each ("the port's own code
names the game's global by this name; FILE defines it as NAME"), and the
summary's bridge line counts them ("N of M globals of the game's that
only the port's own code names, by their Microsoft names, given the
game's names"). With it both Linux-named links' "other signature" group
is empty again and no missing global gets a stand-in. `link_test.py`'s
`bridge` check has a port file that fills a global of the game file's by
its Microsoft name (the game file reads the new value) and names a
second one as a float where the game's is a double (left alone).

**Members, data and tables (round 313).** Microsoft's member call passes
`this` in ECX and the function pops its arguments; the host's passes
`this` as the first argument on the stack and the caller pops. The port
writes its few member functions in C, as `__thiscall` functions with the
object as their first parameter, so a Linux-named link builds the port's C
files with that one keyword read as the host's plain C call
(`-D__thiscall=__attribute__((cdecl))`, on the command line only: no port
file changes), and such a function then is exactly what the host's member
call expects. The bridge takes them by name and parameters:

- a member function gets a jump, as a free function does; a constructor or
  destructor is matched by its class and parameters, and a class's deleting
  destructor is never made from another one;
- a datum (the graphics device's push-segment size) takes the Linux name in
  every link copy, so both names are one variable, and only when the two
  sizes agree;
- a class whose table of virtual functions the port writes (a
  Microsoft-named table of N function pointers) gets the table the game's
  objects name: the host's two leading words (zero here, no type
  information is used) and N slots, each a jump through the port's slot, so
  a slot the port changes at run time still counts. A class with a
  virtual destructor is left alone and listed: the two layouts count its
  slots differently (below).

With clang linux that bridges the last 5 names (the graphics device's lazy
vertex-state setter and its push-segment size, port/graphics/graphics_push.c;
the two constructors and one destructor of port/library/pages.c) and the
page allocator's table of 14 slots, with nothing asked of those files.
`link_test.py`'s `members` check does the same with a class of its own (a
constructor, members with and without arguments, a datum, a table) and
checks every result and the stack pointer, and that a table of a class with
a virtual destructor is left alone.

**Replaced tables (round 313, `port/link/member_tables.cpp`).** The game
keeps a table of four standard-call functions (`g_453300`,
`src/unknown_11c9c0.cpp:62-78`) and builds two objects by hand whose table
pointers point into it (`g_479860`, `g_479864`), which other files use
through `g_468758` and `g_46875c` as `c_data_allocator`. With Microsoft's
member call a standard-call function can stand in a table slot: the object
is in ECX, where it is ignored. With the host's the object is the first
argument, so the function takes it for the size, and pops what the caller
pops again. The port's file gives the two objects tables of its own whose
functions take the object first and call through the game's own table, so
the game's functions still do the work. It is empty in a Microsoft-named
link. A global it replaces is marked by a constant named
`port_link_replaces_<name>`; link.py makes the game's own definition weak in
that object's link copy, so the linkers keep the port's, reads the run
image back to see that it did, and lists it in `replaced.tsv`. Its two
compile-time checks hold the game's declaration of the class to the one the
forwarders were written for.

The bridge also joins a constructor's or destructor's two Itanium names.
The Itanium ABI names a constructor twice (complete object `C1`, base
object `C2`), and clang emits only one of them for an inline constructor
(it calls the base-object one for a complete object), while a file that
sees only the declaration calls `C1`. With no virtual base the two are one
function, so the bridge jumps from the one called to the one emitted; it
does so only while no class in the game's source has a virtual base
(link.py reads src/, include/ and the port's headers for one; there is
none), and keep_inline counts a constructor kept when its other name is
emitted. That takes three constructors off the clang linux list
(`kind_object_3192b0`, `listeners_30d1b0`,
`c_user_interface_text_buffer_32`), and the first of them was where its run
stopped, in a static constructor before the game's main.

### Where a Linux-named run stops

With the bridge the clang linux link lacks no platform name and no inline
function. Its run meets, one after the other, the places where the
unchanged game source counts on Microsoft's C++ conventions at run time.
The port's compiler (msvc-elf) has those conventions and meets none of
them. No switch of clang or GCC gives the host's target Microsoft's member
call or table layout: the convention flag covers free functions only, an
attribute pushed over the source is refused for member calls, the same
attribute written into `virtual` fails in 656 of the 1,828 files, and the
Microsoft C++ ABI is refused for a Linux target. In order:

1. **Standard-call functions used as virtual functions** (round 312's
   stop, 0.6 s in: `font_cache_initialize`, `src/unknown_1406b0.cpp:358`,
   calls `allocate` on `g_468758`). Answered in the port by the replaced
   tables above.
2. **Files that do not compile** (round 313's stop on main, 0.7 s in):
   `window_manager_has_listed_dialog`
   (`src/window_manager_events.cpp:199`), one of 28 names in four files
   whose compile-time size checks fail. A pointer to a member function is
   8 bytes in the host's layout and 4 in Microsoft's, and three screens
   hold some, so their sizes and the offsets after them differ. Five
   checks are in the way (`include/session_lobby_screen.h:98-99`,
   `include/xbox_live_message_send_screen.h:105-106`,
   `src/window_manager_events.cpp:46`). Nothing in port/ can answer that
   without editing the source's text; the smallest change lets each check
   pass where a member pointer is not 4 bytes (`sizeof(void
   (c_class_1473c9::*)(void)) != 4 || ` in front of each condition). The
   stops below were measured in a scratch copy of the source with that
   change. Round 315 built the four files that see the five checks (no
   other file includes the two headers) with the console's compiler and
   linker from a scratch copy, as `tools/build.py` builds a reduced image
   (each file's flags and stand-ins, link-time code generation), with and
   without the change: the two images are the same byte for byte, section
   by section, and so are their maps; compiled without link-time code
   generation the objects differ only in the compiler's numbers for its
   own local labels. The change is held for the game source's owners (a
   full check is theirs to run).
3. **The port's own member functions** (the page allocator's constructor,
   from `function_81780`). Answered by the bridge (above). Without the
   game's data the run then reaches the frame loop: about 1,800 frames in 30 s.
4. **A virtual destructor counted as one slot**, with the game's data, 5.2 s
   in: `c_contact_query_world::add` (`src/unknown_30e4b0.cpp:60`) calls
   slot 1 of the physics world's broad phase through a class that names
   its slots by number (`pair_finder_315a10`,
   `include/placed_shape_312800.h:50`), while the object's own class
   (`include/axis_sweep_2e1090.h:115`) has a virtual destructor first. The
   host's layout gives a virtual destructor two slots, so every slot after
   it is one further than the numbered class says. Declaring the numbered
   class's slot 0 as the destructor it is passes this place.
5. **A result pointer written as a parameter**, at the same second:
   `dispatcher_3728c0::function_3728c0` (`src/unknown_3728c0.cpp`) asks the
   world's filter through a class whose function returns a small class by
   value, while the default filter (`include/query_filter_30d1b0.h`)
   declares the same function with a `bool *` first. Microsoft's
   convention passes both the same way; the host's puts the hidden result
   pointer before the object and has the function pop it.
6. **Stop 4's kind again**, in the same call: the pair handler
   (`src/unknown_315e70.cpp`) tells each object of a new pair through a
   class with seven numbered slots (`handler_315e70`,
   `include/pair_notifications_315e70.h`); in the host's layout its slot 7
   is the object's `get_bounds`, which writes a box over the other object,
   and the next pair reads what it wrote.

Stops 4 to 6 were met while the first objects are added to the physics
world (4 and 5 each passed by a scratch change of the source), and the way
the source is written there is common: a text search (a rough count, not a
list of faults) finds 589 classes in 284 files that name virtual slots by
number, and 127 classes in 88 files with a virtual destructor. So a
Linux-named build that plays the game is a change to the game source's
declarations, class by class, and not a link step. GCC's link stops
earlier, at `function_12190`, whose file GCC cannot read yet (inline
assembly).

## The game's C runtime calls

The game's objects call C runtime functions no game file defines: the
console linked its C library into the game. `port/compat` declares the
names the game uses (each a C call), and the port's compat runtime
(`port/compat/msvc_runtime.c`, lane 12's) defines those whose host
behaviour differs in a way the game relies on (`rand`, `memcpy` of
overlapping blocks, `fopen`, `qsort` and the wide text calls, under
`port_` names). Every other one was left to the host's libraries until
round 314: with the port's compiler, 45 of the 159 names the link left
undefined then were named by game objects (the other 114 only by the
port's own code, which calls its host library as any host program does).

`--count-calls` says which of the 45 the game calls: link.py puts a
counting entry in front of each (`count/count-calls.s`: the game's objects
call `port_count_<name>`, which adds one to the name's counter and jumps
on to the definition, so arguments, result and stack are the definition's
own), and the run's reader takes the counters while the run goes, as it
takes the devices' progress. `runtime-calls.tsv` then gives each name's
calls by the game and the second of the first. Round 314 counted two runs
with the game's data: the title screen (map A) for 120 s, and the menus
into the first campaign level (map B) to stop 9:

| Run | Names the game called | Not called |
| --- | --- | --- |
| 120 s, the title screen (the Start's data run) | 26: `memset`, `memcpy`, `memmove`, `memcmp`, `strcmp`, `strlen`, `strncpy`, `strrchr`, `strspn`, `strpbrk`, `sqrt`, `sin`, `cos`, `tan`, `acos`, `atan`, `atan2`, `exp`, `log`, `log10`, `pow`, `fmod`, `floor`, `ceil`, `time`, `atexit` | 19 |
| the menu presses into the first level, to stop 9 (Vulkan, `--port-opt 3`, `--stand-in g_484b38`, round 310's press script; 213 to 287 s in round 314's four runs) | the same 26 and `strstr` | 18: `asin`, `atoi`, `calloc`, `free`, `fclose`, `fflush`, `fgets`, `fread`, `fscanf`, `fseek`, `ftell`, `fwrite`, `printf`, `sprintf`, `vsprintf`, `strchr`, `strcpy`, `strncmp` |

**All 45 have definitions of the port's own** (the 27 called since round
314, the 18 not called since round 315), and so has `exp2` since round
316, which the source never names: clang makes it of `pow(2.0, x)` when it
optimises (`src/unknown_050690.cpp:549`, `src/unknown_192b90.cpp:63`).
`port/link/game_runtime.c`
defines `port_game_<name>` for each, and link.py's plan
(`game_runtime_plan`) points the link's copies of the game objects at
them (an object-copy rename, as the `@` names are renamed: the game's
source and objects are unchanged), so the game calls the port's
definition and the port's own code keeps the host's. Each is the host C
library's function: every call site of each (the arguments the game
passes and what it does with the result) finds the meaning the C standard
gives it, which the host's library has (`memcmp` and `strcmp` are tested
for zero only, the one wrapper's caller included; `strncpy` pads with
zeros; `fmod` keeps the first argument's sign; `time` is a 32-bit long; the
destructors `atexit` registers keep their order, which
`port/link/start.cpp` relies on). The 18 read the same: the four print and
scan formats are `%s`, `%02x%c`, `0x%x` and `%*s` (no floating-point
number, the one place the two libraries print differently); a line `fgets`
reads keeps its carriage return, which the game's reader strips itself
(`port/runtime/README.md`); `fseek`'s origins 0, 1 and 2 are the same
numbers in both libraries; `strncmp` compares unsigned bytes in both,
which matters where one caller orders two gamertags by its sign
(`src/unknown_1a2ca7.cpp`); `calloc` and `free` are only the compression library copy's
default allocator and its release, a pair. A name whose host meaning
differed would get a body of the port's own there, written from the game's
usage; none of the 46 needs one. Two places the C standard leaves open
were looked at in round 316: a launch file that ends early (no name is
read in any of the five short files tried, as `fgets` finds no line) and
`atoi` of a number past an int (no result is defined; the host gives the
nearest int). The print and scan calls hand their
argument lists to the host's `v` forms (a `va_list` is a plain pointer to
the arguments on 32-bit x86 in both ABIs). Each definition also realigns
the stack before it calls the host: the game's code keeps 4 bytes, as
Microsoft's ABI does, and the host's 32-bit library is built for 16 (the
port's runtime is built with `-mstackrealign` for the same reason).

**The arguments themselves stay on the game's stack (round 338, lane 4's
request of its round 365).** A realigned frame does not move them, and
clang takes a realigned function's incoming arguments for 16-byte aligned
all the same: where they make 16 bytes or more it handed them on to the
host's function in one aligned 16-byte move (`movaps 0x8(%ebp)`), which
faults on the game's stack at every call. Seven definitions had that
move: `atan2`, `pow` and `fmod` (two doubles), `fread` and `fwrite` (four
4-byte arguments), and in a Linux-named link `__divdi3` and `__udivdi3`
(two 64-bit integers). The port runtime's fix-up (`port/runtime/README.md`,
"Aligned SSE moves at addresses that are not aligned") made each of those
moves after its fault, a signal and two system calls each time: three of
the four places it reported in round 337's data runs were `atan2`, `pow`
and `fmod` (the fourth was `_aulldiv`, `port/compat/msvc_runtime.c`'s,
lane 12's, which reads its arguments the same way since that lane's round
296), over a million moves a run. Each of the seven now reads its
arguments one by one into volatile locals (`PORT_GAME_READ`): a load of 8
bytes or less is never an aligned 16-byte move, and volatile copies are
not joined into one. GCC never made the move (it knows a realigned
function's incoming stack is 4-byte aligned). Checked on every build
(clang's msvc-elf and linux targets, GCC; -O0 to -O3): no aligned move
reads the stack in the file.

`port/link/link_test.py`'s `runtime` check calls each of the 46 from a
game file built as the game's are, through the plan's link, and checks the
meaning above and the stack pointer around each call, that the game
object's copy names none of them plainly, and (with the counting entries)
that the reader's count of each is the program's own. Since no run reaches
the 18, it calls each of them with edge cases as well and holds every
result to the host library's own function given the same arguments, called
from host code (`RUNTIME_HOST`): `asin` past 1, `atoi` of signs, white
space and no digits, `calloc` of 0 and of a product past 32 bits, each
`free` of a block of the other's heap and of null, the launch file read
the game's way (CR LF lines, a short `fgets`, the end met by `fgets` and
by `fscanf`), the debug files written and read with every seek origin, a
seek before the start, a flush seen by a second reader and a read past
the end, `sprintf` of a zero character and of a width, the game's own
variadic wrapper around `vsprintf`, `strchr` of the zero and of a byte
past 127, `strncmp` of such a byte, of a count of 0 and past a zero. A
control with five wrong definitions (a negated `strncmp`, `fseek` without
its origin, `sprintf` one long, `asin` in float, `fgets` one short) fails
the check on each of them by name. A Linux-named build names two of the
46 only where its compiler calls them by itself: GCC copies the test's
aggregate inline (no `memcpy`), and both Linux targets register a static
object's destructor through `__cxa_atexit` (no `atexit`).

Since round 338 the check builds `game_runtime.c` as link.py does, in SSE2
arithmetic (`--host-fp sse`, the default; it was built on the x87 before,
where clang makes no SSE move, so the check could not see the fault), and
calls each of the seven above once more from a stack 4 bytes past a
16-byte boundary (`off_boundary_call`, through the function's address:
the arguments copied below the stack's top, the call, the stack put back),
holding the result to the first call's. Its image has no fix-up, so
round 337's file ends the check's run with SIGSEGV in clang's two builds
(in its `atan2` test, the first of the seven it reaches); this round's
passes in all three. The host
reference file stays on the x87 command: it is the test's own, called from
the game file's stack too.

What the counts change: the port compiler's link still leaves only host
names undefined, since the port's own code (`port/link/game_runtime.c`
among it) names each one and the host link resolves them all; but the
game's objects name none of them now, where they named 45 before round
314 and 18 after it.

**A Linux-named link's own names (round 318).** The game objects of
clang's linux target name 13 names the host's libraries or its linker
define, besides the 46 above and the 28 game names of the four files that
do not compile there (stop 2 of "Where a Linux-named run stops"): the
library's `floorf` (src/unknown_01cf50.cpp: clang's linux target calls it
for port/compat/math.h's inline float form, which the port's compiler and
GCC expand, floor in double), operator new, new[], delete and delete[]
(`_Znwj` in 6 objects, `_Znaj` in 1, `_ZdlPv` in 65, mostly in the
deleting destructors of tables of virtual functions, `_ZdaPv` in 1),
`__cxa_atexit` (22 objects: a static object's destructor, with the image's
handle `__dso_handle`), `__cxa_guard_acquire` and `__cxa_guard_release` (4:
a function's static initialiser, run once), `__cxa_pure_virtual` (103: a
pure virtual function's slot), the 64-bit division helpers `__divdi3` and
`__udivdi3` (one object each), and `_GLOBAL_OFFSET_TABLE_` (every object:
that target's code is position-independent). Where the port's compiler
has such a place, port/compat/msvc_runtime.c defines the function under
Microsoft's name (`??2@YAPAXI@Z` and its kin, `_purecall`, `_alldiv`,
`_aulldiv`), or the code calls the C library's `atexit` (above) or
nothing.

`port/link/game_runtime.c` defines the 11 functions among them for such a
link, in a part that link.py turns on only there
(`PORT_GAME_RUNTIME_LINUX_NAMES`, given to that file in a link whose
objects carry no Microsoft names: the port compiler's link names none of
their host functions), and the plan points the game objects at them as at
the 46. Each is the host library's function, with one difference of
meaning taken from the game's usage: the game's new-expressions test the
allocation for null before they construct (the port builds the game with
`-fcheck-new`, as the console's code does), while the host's plain
`operator new` and `new[]` end the program when there is no room (they
throw, and the game's code has no handler), so the port's two are the
host's nothrow forms (`_ZnwjRKSt9nothrow_t`, `_ZnajRKSt9nothrow_t`),
which give null there and the same blocks otherwise, as
msvc_runtime.c's do for the port's compiler; the host's plain delete and
delete[] pair with them. The other two names are not functions:
`__dso_handle` is the start-up object's handle of the image (crtbegin.o)
and `_GLOBAL_OFFSET_TABLE_` the linker's, and both stay as they are.
`link_test.py`'s `runtime` check, on a Linux-named build, calls the 11
from its game file as the game's code calls them (a float floor, the four
allocation forms, two static objects' destructors, a guarded static, a
pure virtual function reached from its base's constructor, signed and
unsigned 64-bit quotients) and holds each result to the host library's own
function called from host code: floorf of 13 values (a negative zero, a
NaN and floats past 2^23 among them, also against the float form of
`floor`), blocks of 0 and 100 bytes, null for 0xfffffff0 bytes from both
(where the plain form would end the program), delete of null, the
initialiser run once in two calls, the destructors run in reverse order,
the pure virtual slot ending a child process with the host's own status
(signal 6), and 66 signed and 37 unsigned quotients against the host
compiler's own. GCC's game objects name three of the 11 (`_ZdlPv`,
`__cxa_atexit`, `__cxa_pure_virtual`), which they now call through the
same definitions. Until round 319 they named five of their own besides,
which stayed with the host: the exception handling's personality routine
and unwinder (`__gxx_personality_v0`, `_Unwind_Resume`: GCC's command
keeps exceptions on), two tables of run-time type information (data), and
the stack protector's `__stack_chk_fail_local`. Since round 319 a GCC link
builds its objects without exceptions, type information and the stack
protector ("GCC's objects" below), and those five are gone: of the host's
and the linker's names the game objects name only the two above that are
not functions. GCC's build is not the port's.

### GCC's objects (round 319)

A GCC link adds `GCC_OBJECT_FLAGS` (`-fcheck-new -fno-rtti
-fno-exceptions -fno-stack-protector`) to the probe's command for its
objects, and for the port's C++ files, which are built as a game file is;
the probe itself keeps its own command, so "the probe accepts" means what
it meant. The clang targets' command already has the first three
(port/probe.py's `CLANG_COMMON`), and clang adds no stack check unless
asked. No game file throws, catches or asks a type at run time, so the
flags change the code, not what compiles: GCC's 339 objects build as
before. `--gcc-probe-flags` builds with the probe's command alone, and
`link_test.py --compiler gcc` builds its game files as such a link does.

Round 319 measured each flag alone on main (the probe's command plus that
flag) and all of them, against the probe's command (436 names undefined,
256 named by the game's objects):

| GCC's objects | Undefined | Named by the game's objects | Gone from the game objects |
| --- | --- | --- | --- |
| the probe's command | 436 | 256 | |
| `-fno-exceptions` | 437 | 254 | `__gxx_personality_v0`, `_Unwind_Resume` |
| `-fno-rtti` | 434 | 251 | the two tables of the C++ library's type information (`__cxxabiv1`'s class and single-base class records) and three game classes' own records (`_ZTI15c_session_state`, `_ZTI26c_havok_abstract_allocator`, whose classes are defined in files GCC cannot read, and `_ZTI16c_page_allocator`, declared in `include/unknown_1a1940.h` with only a stub in `src/stubs/`, which the port does not build; each a class with virtual functions whose record another class's record names as its base) |
| `-fno-stack-protector` | 439 | 255 | `__stack_chk_fail_local` (the port's own C files still name it) |
| `-fcheck-new` | 439 | 256 | none (it changes the code of a new-expression) |
| all four (`GCC_OBJECT_FLAGS`) | 432 | 248 | the eight above |
| all four and `-fno-pie` (not taken) | 432 | 247 | `_GLOBAL_OFFSET_TABLE_` too |

(Each single-flag run also has 3 runtime names more than the probe's
command: `port/link/time_limit.c`'s, new this round, named only by the
port's own code.) What is left of the game objects' 248: 245 game names
not compiled (247 before, the two game classes' records gone), one game
name with no source (`g_413610`; the record of `c_page_allocator`, whose
class has only a stub in `src/stubs/`, gone),
and two names that are not functions, `__dso_handle` (the host's module
handle, passed with each static destructor) and `_GLOBAL_OFFSET_TABLE_`
(the linker's: GCC builds position-independent code by default; `-fno-pie`
would take it off too, but the link already makes a fixed-address image,
and the name needs no definition). None is a host library function.

The 246 names not compiled (248 before; one more is named only by
`port/link/start.cpp`, the game's main) are defined in 111 game files GCC
cannot read: 103 of them fail first at the Microsoft assembly blocks of
`include/unknown_0259d0.h`, 2 at `include/timer_mark_2ebc80.h`'s, 5 at
their own, and one, `src/unknown_0805e0.cpp`, at Microsoft's `ui64`
integer suffix (line 797), which GCC's reader does not take. So GCC's
link goes no further than before: its run stops at the game's main,
`function_12190`, which `src/unknown_01cf50.cpp` defines (inline assembly).

One name changed its group: `operator delete(void *)` under its Microsoft
name, which only `port/library/pages.c` calls (its allocator's dispose).
`port/compat/msvc_runtime.c` defines that name only when clang builds it,
so a GCC link lacks it, as before. With exceptions on, two GCC game
objects (`src/team_balancing.cpp`, `src/unknown_2dc0e0.cpp`) emitted the
placement form of `operator delete` for a new-expression's clean-up, so
the name was grouped "other signature"; without exceptions they emit no
such copy, and it is grouped "platform" (declared by no game file).
`platform-todo.tsv` has a last column since round 319, "named by", and
the summary counts such a name apart: a name only the port's own code
calls is a question for the port's files, not a call the game needs.
Since round 323 the bridge resolves this one (a jump to the game's
`operator delete` of the link), and GCC's `platform-todo.tsv` is empty.

A C library name in the runtime group is the game's only when a game
object names it (`undefined.tsv`'s last column). `strcat` and `strncat`,
new in GCC's link in round 317, are not: only port/compat/msvc_runtime.c
names them, in its own messages, and the host's library resolves them for
it as for any host program. The game's source calls neither (its one
concatenation, `wcsncat` in src/unknown_24a2e7.cpp, is the wide form,
which port/compat maps to msvc_runtime.c's `port_wcsncat`). They were new
to GCC only: the host's GCC fortifies a string call whose buffer size it
knows (`_FORTIFY_SOURCE` at -O1, so `__strcat_chk`, `__strncat_chk`), and
the message helper lane 12's round 274 added takes its buffer as a
pointer, so GCC keeps the plain calls there; clang does not fortify, and
its links have named both since round 316.

## Data alignment

Every global keeps the alignment its object gives it: the compiler puts
it at an offset in its section that is a multiple of its alignment, and
the linkers place each section at a multiple of the section's own
alignment. link.py has nothing to restore there; since round 304 it checks
it after every link, against the image the run uses (the run image, else
the host link's): `alignment.tsv` lists every global at 16 bytes or more
in its object (its offset in its section, at most the section's
alignment) and any global whose image address does not keep its object's
alignment, and the summary counts them (round 304's end, the port's compiler: 4,386 globals
of 1,876 objects checked, 425 at 16 bytes or more, 0 not at their
object's alignment; clang linux 3,404 of 1,872, 19, 0; GCC 169 of 389,
31, 0).

The client's animation pass (`function_288bd0`, lane 14's system link run)
faulted on an aligned SSE load of `g_502430` (`src/unknown_279d80.cpp`, 255
transforms), which retail places at a multiple of 16. In round 303's
objects the declaration had no alignment, so its object put it at offset
0xe4 of a 16-byte aligned `.bss` (a multiple of 4 only), and the image
kept exactly that: 4 bytes past a 16-byte boundary in round 303's run
image. The game source gives it `__declspec(align(16))` since 2026-12-12
(line 444): its object now puts it at 0xf0 and the image at a multiple of
16. The change moves no other global: the object's `.bss` keeps its size
(0x2110 bytes; the 12 bytes come out of the padding in front of the next
16-byte aligned global) and every other global in the object keeps its
offset, so nothing after it in the image moves either.

Such a global cannot be found by reading the image's instructions: the
game passes its address to the function that loads it, so it reaches the
aligned load in a register. The run names it instead: an aligned SSE
fault's report gives the operand's address, from the registers, as the
image's global and offset and how far past a 16-byte boundary it is
(above, "Start-up and the run").

## Inline-only functions

A function that is inline (`inline`, `__inline`, `__forceinline`) in its own
file and called from other files gets no out-of-line copy: no compiler
emits an inline function its own file does not call.

link.py keeps them without changing the game source. For each built file
that defines one, it compiles a generated unit, `keep/<file>.cpp`, that
includes the game file and then uses each function: it takes the
function's address (a plain name), or passes it to a typed template (an
overloaded name), or, for `__forceinline` functions, constructors and
virtual members, which clang does not emit out of line from an address,
calls it with placeholder arguments after `#define __forceinline inline`.
The unit's object replaces the file's own when it defines every name the
file's object did; `keep.tsv` says which form kept each function.
`--no-keep-inline` leaves the units out. On the port's compiler 63 are kept
in 46 files (round 316), and none is left. With `--no-game-build` three names stay
missing as not emitted: two drafts other files call and one global, all
inside `#if GAME_BUILD`. No compiler flag does what the units do
(`-femit-all-decls` still misses 16, measured in round 297).

With optimisation (`--port-flags=-O1` or `-O2`) more functions are
inline-only, since the files' own calls to them are expanded: 99 in 70
files (round 316). Until round 302 the units kept 1 of them at -O1: the optimiser
expanded the function that uses them, and dropped each address the typed
templates do not read, so nothing named the inline functions any more. The
function that uses them, and the templates it passes their addresses to,
are now compiled unoptimised and never expanded (clang's `optnone`, GCC's
`optimize("O0")`), whatever the level, so every address and call stays:
every one is kept at -O1 and at -O2 (the host link then leaves no name
undefined), and the -O0 link is unchanged.

On clang's linux target three inline constructors stayed missing until
round 312: the Linux ABI names a constructor twice (complete and base
object), and clang emits only the base-object name of an inline one, while
other files call the complete-object name. Since round 312 a unit that
emits the other name counts as keeping it, and the Linux-names bridge
jumps from one name to the other ("Linux names (the bridge)", above); none
is left. The port's compiler (one name per constructor) does not meet
this.

## An optimised game build

The game's files are built unoptimised, as the probe's command says.
Round 316 measured them optimised. The image is smaller (6.6 MB at -O2,
10.5 MB at -O0), every file compiles, no name is missing, and without data
every level reaches the frame loop. On this host it shows little: the
title screen's time goes into the port's graphics (in 120 s on a busy
machine, 17,663 draws at -O2 and 13,429 at -O0 with the software pixel
stage, 21,490 and 19,229 with Vulkan and `--port-opt 3`).

**What the optimised game is worth** (round 346). The graphics device can
write what each frame's time went to (`HALO2_PORT_GRAPHICS_TIMES`,
`port/graphics/README.md`); its first part is the game's own code. The
regression level run was made with `--game-opt 2` and without, side by
side, both with `--port-opt 3` and Vulkan, on a tree of main with the
port lanes' rounds of the day (420 s, load 75 to 114):

| Frames | The game's own time a frame, median (mean): optimised | Unoptimised |
| --- | --- | --- |
| the menus, from 20 s to 280 s (1,343 and 1,332 frames) | 1.7 ms (5.4) | 3.7 ms (8.5) |
| the first level, from 300 s on (143 and 148 frames) | 22.1 ms (33.7) | 33.3 ms (50.7) |
| a second pair, 75 s, the unoptimised game started first: the menus, from 20 s on (135 and 134 frames) | 5.7 ms (9.2) | 8.8 ms (13.8) |

So the game's own code takes about two thirds of the time. On this host,
which draws on the processor, that does not show: a level frame takes
640 ms, and the two runs presented 1,728 and 1,729 frames. On a graphics
card, where the wait for the drawing is short, the game's own time is a
large part of the 33 ms a frame has at 30 a second; that was not measured
(no host here has a card). The times are those of a busy machine, so
their ratio says more than their size. The player's steps build it so
since round 346, and `port/window/demo.py` by itself since round 347
(`--unoptimised` builds it as link.py does with neither option).

**Plain -O2 hangs** before the title screen, in `cache_copy_buffer_reclaim`
(`src/unknown_213d20.cpp:224`). It waits for a flag the file thread sets.
The flag is plain memory, one path round the loop calls nothing, and clang
reads the flag once for that path, which the language allows. The game's
own compiler did not do this. Four more habits of that compiler are in the
source: an endless loop written on purpose stays (three in
`src/unknown_22376b.cpp`, lines 63, 99 and 126, which plain -O1 and -O2
drop), memory is read through pointers to other types, signed sums wrap,
and a pointer already used may still be tested for null.

`--game-opt 1|2|3|s` optimises the game's files with the flags that keep
those habits (`GAME_OPT_FLAGS` in link.py). The last column is how many of
the 1,828 objects each flag changes at -O2; together they change 877.

| Flag (clang) | What it keeps | Objects |
| --- | --- | --- |
| `-mllvm -enable-load-in-loop-pre=false` | a wait's read on each way round its loop | 297 |
| `-fno-finite-loops` | an endless loop written on purpose | 11 |
| `-fno-strict-aliasing` | reads through pointers to other types | 476 |
| `-fwrapv` | signed sums that wrap | 420 |
| `-fno-delete-null-pointer-checks` | a null test after a use | 450 |
| `-fno-strict-return` | code after a function's end with no return | 127 |
| `-fno-strict-float-cast-overflow` | float to integer conversions out of range | 73 |
| `-fno-omit-frame-pointer` (round 334, both compilers) | not the source's: a frame pointer in every function, as the unoptimised build keeps, so a fault report's frame pointer chain and the port runtime's callers (a stack overflow's line, the SSE fix-up's) name the callers in an optimised run | 1,684 (measured against the other seven, round 334) |

The last row is the link's own: without it -O2 uses the frame pointer's
register for other things, and round 334's stack overflow in a level run
had no caller named (EBP 0: the runtime's callers "(none found)", an empty
frame pointer chain, one return address in 256 stack words); with it the
same overflow names 16 frames up to `main` ("A stack overflow", above).
It grows the image by 16 KB (8,546,692 to 8,563,076 bytes), and the
optimised level run lost no speed that a loaded machine shows (2,381
frames in 300 s with it, 1,829 without at a higher load). `--flag
-fomit-frame-pointer`, which comes after these, gives the objects without
it.

Only the first is needed to reach the title screen (-O2 with it alone gets
there); the others are precautions, and no run so far needs them. Five of
them (all but the first and the last) are now in the port's own clang
command as well (`CLANG_COMMON` in port/probe.py, port/README.md), so every
build has those; the counts above were measured before that, against a
command without them, and at plain -O2 an endless loop written on purpose
now stays. With GCC
`--game-opt` gives the four of these it has (`-fno-finite-loops`,
`-fno-strict-aliasing`, `-fwrapv`, `-fno-delete-null-pointer-checks`), and
none of the 11 sets of GCC flags tried keeps the wait's read: an optimised
GCC build of that file would hang there.

**The Windows image builds optimised too** (round 317): with
`--game-opt 2 --windows` every game file compiles for the msvc target
with the same flags, the keep units take 70 files' objects' places (99
inline-only functions, against 63 in 46 files unoptimised), and both C
library DLLs' images link with no name missing, 4.5 MB against 8.3 MB
unoptimised. The port's own code is built as for the unoptimised image
(58 of 59 files), its C++ files as game files, so optimised too, its C
files at their own commands' level (`--port-opt` sets it). It needs
nothing more of the platform layer. It has since been run (lane 6's round
328, under Wine with the game's data, the msvcrt image): the same screens
as the unoptimised image, and then at the first level's load the same stop
as the optimised Linux build (`result` in `function_16eff0`, below), which
on Windows shows as a fault inside a system library: the damaged return
address happens to land in mapped code, and control leaves through
another function's end.

With `--game-opt 2` the game's data run reaches the title screen. The
menu presses into the first level stop before stop 9, in
`function_16eff0`: a variable two bytes too short, whose neighbour is now
the return address ("Variables shorter than their use", below). With that
one variable corrected in a scratch copy, the run goes on to stop 9 as the
unoptimised build does, 779 frames and 28,610 draws against 745 and
25,807.

**`loops.tsv`** (`port/link/loops.py`, about 15 s) is how the hang can be
seen without a run. With `--reuse` an object that is the same byte for byte as at
the last link is not read again (`loops-kept.json` beside the list, since round
357): on a link with nothing to build this was the longest step. It reads the objects' code and lists every loop with
no call in it whose way out never changes inside the loop: `wait` when the
test reads memory each time round, `endless` when nothing is read. With
`--compare` the summary names each function whose wait became endless and
each endless loop that is gone. At -O0 the list has 10 waits and 5 endless
loops. Read one by one, only the wait above can lose its read; the wait
for the vertical blank still reads its counter at -O2, three endless loops
are the ones written on purpose, and the other rows are loops that do end
(list walks, the physics solver's switch) by a value the scan cannot
follow, so more of them show at -O2 (16 and 15). Loops with a call in
them are left out, since a call the compiler cannot see through makes it
read again; the game's waits of that kind (the font cache, the file
cache, the saved games, the sound data) were read one by one at -O2 and
all still read their flag. Loops over 40 instructions or with indirect
jumps are left out too.

## The program's size and its start

Round 342 measured what the optimised program is made of and how long it
takes to the game's main, to see what a player's build could do without.

**The size.** With `--game-opt 2 --port-opt 3` the program was 9,124,872
bytes:

| Part | Bytes | Share |
| --- | --- | --- |
| code (the game's files about 3.6 MB, the port's 1.1 MB) | 4,689,371 | 51% |
| debug information of the port's C files | 2,483,625 | 27% |
| symbol names | 1,229,724 | 13% |
| data and constants | 693,384 | 8% |

The debug information came with the commands link.py takes from the port
folders' tests, which build with `-g`. link.py now moves it to a file
beside the program (`split_debug`: `image-run.elf.debug`), which the
program names, so a debugger still finds it. What the loader takes from
the program is the same byte for byte, and so are its symbol names, which
the run reports read:

| Program | Before | Now |
| --- | --- | --- |
| `--game-opt 2 --port-opt 3` | 9,124,872 | 6,574,996 |
| unoptimised | 12,916,932 | 10,515,012 |

The Windows programs carry no debug information, so nothing changes there.

**Linked and never reached.** With each game function in a section of its
own (`--flag=-ffunction-sections`) and the linker told to drop what nothing
refers to, 1,712 functions go, 155,680 bytes of code. The unoptimised
objects call 1,522 of them, so there the optimiser has expanded every call
in place; 158 of the other 190 are the generated keep units' own helpers
("Inline-only functions", above). The program is 246,116 bytes smaller,
2.7%. link.py does not do it: the gain is small, and dropping a whole object's
data moves the globals after it, and the game reads two of its globals on
into the next ones ("Variables shorter than their use", below). The port's
C files were not split this way, so their unreached functions are not in
the count.

**The C++ library (round 355).** The program asked the player's system for
four libraries: the C library, its mathematical part, the C++ library and the
compiler's support library, the last two each a 32-bit package of its own.
The game's C++ calls carry Microsoft's names and the port's own files answer
them, so the player's program named nothing at all in the C++ library, and four
divisions of 64-bit numbers in the other. link.py now links both into the
program (`own_library_flags`). The same objects, linked both ways:

| | Both asked for | Both held |
| --- | --- | --- |
| the player's program (`--game-opt 2 --port-opt 3`), before its debug information is split off | 10,291,680 bytes | 10,291,624 |
| the unoptimised program | 13,772,368 | 13,772,312 |
| the Linux-named image and GCC's (measuring only) | 15,043,260 and 5,200,876 | 15,170,652 and 5,327,644 |
| from the start to the look at the data folder (median of 300 starts in turn, load 95) | 4.7 ms, 2.5 ms of the processor | 3.3 ms, 1.8 ms |
| the loader's look-ups at the start | 1,791 | 120 |
| with neither library on the system | "error while loading shared libraries" | runs: six minutes, through the menus to the first level's load, drawn by the processor, with sound |

Nothing spoke against it. The C library loads the support library by itself for
a few calls (a thread that ends itself or is ended from outside, a list of the
callers), and the program names none of them. A library of the system's that
uses the C++ library, as a graphics driver may, still brings its own. The
Linux-named images grow by 127 KB because they do name it. On a system with no
static C++ library (some have it in a package of its own) the shared one is
asked for only by a program that names something in it, which the player's does
not. link.py's line on the run image ends with what it asks the system for, and
`link_test.py`'s `ownlibs` check holds both ways.

**Memory.** 45.6 MB of the program is memory that starts as zero, 38.8 MB
of it one table of the software drawing (`port_plan_pool`,
`port/graphics/graphics_pixel.c`). It costs nothing until it is used: 5 s
into a run without the game's data the whole program has 22 MB in memory.

**The start.** The time from the program's start, on a machine at a load
of 175 to 200 (medians; the processor time is the steadier figure):

| Reached | Elapsed | Processor time |
| --- | --- | --- |
| the program's first instruction (the host's loader is done) | 6 ms | 3.1 ms |
| the port's main, after every static constructor | 13 ms | 3.7 ms |
| the game's main | 14 ms | 3.9 ms |
| the game's frame loop, without the game's data | 42 ms | 15 ms |
| the game's frame loop, with the game's data | 148 ms | 40 ms |

So nothing before the game's main is worth making faster. What a player
waits for comes later: the first draw call came 3.6 to 6.2 s into the runs
with the game's data, some 138 frames of the game's own opening after the
start.

**No executable stack.** The stand-ins' object (`stand-ins.s`) was the one
object of the link without the note that its code needs no executable
stack, and the linker then gives the whole program one. In a run that was 38
mappings both writable and executable, the main stack and the threads'
stacks. The object carries the note now, and the same run has none.
Memory the game writes code into is asked for by the runtime
(`port/runtime/README.md`), as before. `link_test.py`'s `splitdebug` check
holds both changes.

## Variables shorter than their use

A function given the address of a 6 byte variable that writes 8 bytes
there changes whatever lies behind it. No compiler reports the call when
the function is in another file, and to a linker both are only names.
What lies behind a variable is each build's own choice, so such a place
can be harmless in one build and stop the next.

`--reach` (`port/link/reach.py`, about half a minute, clang only) looks
for them over the whole program. It compiles each game and port file to
the compiler's own text form, follows each address through fixed offsets
and calls, and compares the last byte reached with the variable's size.
Only fixed offsets count, small loops included, so each row is a real
access on some path, though perhaps one no caller takes. Since round 352 it
also follows a global pointer that no file does more with than read it (73 of
them): such a pointer still holds its start value, so what is reached through
it counts for the variable it points at. It does not follow an offset
computed at run time, any other pointer read back from memory, a call through
a pointer or inline assembly, so an empty list is not proof.

On main (round 316) it reads 1,885 files with 23,107 locals and by-value
parameters and 5,990 globals, and lists 21 rows for 16 variables. Five were
faults, all in the game's source, and **main has answered all five** (the
last on 2026-12-21; round 341's `--reach` lists none):

| Variable | Size, reached | What it does in the port |
| --- | --- | --- |
| `result` in `function_16eff0` (`src/unknown_03d380.cpp:444`), **answered on main** (batch 666: the local is a full `s_location`, and the read names its `cluster_index`; its row left `port/link/reach_known.tsv` in round 325) | 6, 8 | `function_11bed0` writes a location of 8 bytes. Padding at -O0. With `--game-opt 2` the low half of the return address: the run into the first level stopped there |
| `actor_vector` in `function_cfec0` (`src/unit_object_type.cpp`), **answered on main** (8b868b5d3, 2026-12-21: the game build's local holds the three floats, the console build's keeps its two; its row left `port/link/reach_known.tsv` in round 341) | 8, 12 | `function_1e3370` writes a vector of three floats. The third was written over the local `unit`, and the next statement writes through it. Only a unit with an actor gets there; no run was seen to stop at it |
| `collision` in `function_cafc0` (`src/unknown_0cafc0.cpp:181`; the record is 0x4c bytes in `include/unknown_0259a0.h:37` and 0x5c in the other files that declare it, `src/damage.cpp` among them), **answered on main** (a7e39008e, 2026-12-16: the shared record covers all 0x5c bytes its fill call writes; its row left `port/link/reach_known.tsv` in round 331) | 76, 92 | `function_1697c0` fills the whole record. **In today's build** that overwrites the local `offset`, the direction of the next cast and of the position the function returns |
| `g_47d8f4` (`src/unknown_1932c0.cpp:54`), **answered on main** (a7e39008e, 2026-12-16: it is the whole 0x2c request in the five files that declare it; its row left `port/link/reach_known.tsv` in round 331) | 12, 44 | used as a pending message request (`include/pending_messages.h:18`). The request code reads and writes `g_46dd5c`, `g_46dd60` and the table `g_475480`, which the image puts there |
| `g_4771c8` (`src/online_tasks.cpp:16`), **answered on main** (b158c4066, 2026-12-16: the cache is its real 0x2588-byte record, with the filling task's index and entry in it; its row left `port/link/reach_known.tsv` in round 333) | 9600, 9608 | `function_8bf70` takes it and the two words after it as one record. `g_479748`, the first of them, starts with a value and `g_4771c8` does not, so they are in different sections and other variables follow it |

With the first four given their full size in a scratch copy, their rows
are gone, and the link is otherwise the same. All five are in or used by
functions that match the original, whose frames depend on these sizes, so
a larger size has to be checked against the match first. The other nine variables are
not faults (they were eleven: the game source gave two their full width,
below):

- `g_510580` and `g_55c4e4` are read on into the next variables on
  purpose, and the image keeps the game's own neighbours there (the
  column "after it in the image" says so). Lane 5's round 350 makes each one
  record with those neighbours in the game's source; `--reach` over that
  source lists neither, and both rows go once main has it (read again in round
  354, with every lane's port files: 9 variables, 0 new, 0 gone).
- Four short or bool parameters are read as whole words; their readers
  keep the low part only. Two more (`function_1a79e0`, `function_1b5e00`)
  passed the word on to the action handlers; the game source declares that
  argument at its full width since 2026-12-15 (main 06e3f4a09), so round
  324's `--reach` no longer lists them and their rows are out of the
  known list.
- `configuration` in `function_26e50` and `function_37a60` is read past
  its end only in a mode those callers do not ask for.
- `result` in `function_136140` is written past its end only for a null
  block, which that caller never passes.

**The known list** (`port/link/reach_known.tsv`, round 317; 11 variables
since round 331, when main's a7e39008e answered `collision` and `g_47d8f4`
and `--reach` said both were gone; 10 since round 333, when main's
b158c4066 answered `g_4771c8` the same way; 11 in round 340, with the
first of a port file, below; 10 since round 341, when main's 8b868b5d3
answered `actor_vector`, none of them a fault; 11 in round 352, with
`g_5476cc`, "What only a run shows", below; 9 since round 355, when lane 5's
02b399a60 put records of retail together again; 8 since round 357, when its
13a3472b3 answered `g_5476cc`) holds these
variables, each with its size, the farthest byte reached and why it is or
is not a fault. `--reach` marks each row of `reach.tsv` against it (its
last column), and its summary line names the variables the list lacks,
those reached farther than it says and those it lists that are gone.
`port/link/link_test.py`'s default run has the `gamereach` check:
`port/link/reach.py` over every game file with the port's compiler (about
a minute), failing on a variable the list lacks or one reached farther than
it says. So a new short variable fails the check before any run meets it.
When the game's source corrects a variable, the check says it is gone and
its row is deleted; a row is added only once its variable has been read
through and explained. The list's one variable of a port file is
`port_raster_swizzled_sizes` (`port/graphics/graphics_raster.c`, lane 2's
round 254; 96 bytes, reached to 108), not a fault: a search over the
table's eight entries steps its pointer past the last one only when none
matched, and the next line returns then, which reach.py cannot see (it
follows where a pointer may be, not the test that rules a place out).
`--reach` reads the port's files and, since round 340, says when a listed
variable of one is gone too; the `gamereach` check reads the game's files
alone. `--no-game-reach` leaves the check out, and the
other compilers and targets skip it (the list is the port compiler's;
clang's linux target builds four game files fewer).

## One name, two meanings

A linker joins two files by a name alone. The lists above say when a name
has no definition or two strong ones, and when two pieces of data differ in
size. Two ways the files can disagree passed all of them until round 345:

- **An inline function or a class table, written differently in two files.**
  Each object holds its own copy, the linker keeps the first and drops the
  others without a word, and every caller gets that one. If the copies
  differ, which one the program runs depends on the order of the files.
- **A structure two files define differently under one name.** A Microsoft
  name carries the structure's name and not its layout. A caller that makes
  room for a result of 1 byte where the function writes 4, or takes a result
  in a register where the function writes it through a pointer, links
  without a word. So does a global that one file declares larger than the
  file that defines it.

`bodies.tsv` answers the first in every unoptimised link of the port's
compiler (about 0.4 s). `ObjectBodies` in link.py reads each copy with what
it refers to: a call by the name it calls, a text or a constant by its
bytes, a file's own function by what that holds in turn. So copies that only
lie elsewhere in their objects are the same, and copies that call two
functions of one name are not. A strong definition beside inline ones is
held to them too. Not listed: a port file's weak fallback that another port
file replaces, which is meant to differ. An optimised copy depends on what
else its file holds, and a Linux-named object reaches its class tables
another way from file to file, so those links write no rows, and their
summary line says so.

`signatures.tsv` answers the second, with `--reach`: the compiler's text
form of each file, which that step makes anyway, says how every parameter
and result is passed and how large each global is
(`port/link/reach.py --names`). A function is held to its definition. Not
listed, since no caller can tell: a result in registers that the caller
leaves there, a declaration of a type the file never completes, and a global
declared smaller than it is.

Round 345, on 1,828 game files and 73 of the port's:

| Question | Names two or more files share | Differ | Faults |
| --- | --- | --- | --- |
| inline functions and class tables | 1,092 | 7 | 0 |
| functions, as called and as defined | 9,506 | 1 | 0 |
| globals, as declared and as defined | 1,924 | 0 | 0 |

**The known list** (`port/link/names_known.tsv`) holds the eight with the
reason each is no fault, read in the compiled code: two copies move the same
bytes, end in the same release, or compute the same product. The one
function is `function_305a60`: its definition writes one byte, and its
caller leaves four and reads that one. Each link holds its rows to the list,
and the summary names the new ones and the ones that are gone. A new row
fails no link: read both files, then either correct the source or add the
name with its reason. `link_test.py`'s `gamereach` check fails on a function
or a global the list lacks, and its `names` check holds both lists to small
files that disagree in each of these ways, and in ways that do not count.

## Names inside another object

The game's source names a global by its retail address. Where one file
defines a record there and another file defines a variable of its own at an
address inside that record, the game has one piece of memory, and a link of
the two files has two: the record's writer writes one, and the reader of the
name reads the other, which stays zero. The console build has the same two
objects; it is held to retail function by function, not run.

Lane 3's round 408 found it by eye: the head-up display was never drawn in a
level. Its record, `g_4e6950`, is cleared and written as one, and three files
read `g_4e6978`, `g_4e697c` and `g_4e69c0`, which are its bytes 0x28, 0x2c
and 0x70 on. Since round 350 every link finds such names by itself
(`port/link/inside.py`) and makes each one a place in the record.

**How it is found.** By the addresses in the names (`g_<address>`) and the
objects' own sizes: every global that begins inside another one, whichever
files define them, C++ and C names, in every compiler's link. A name no file
defines counts too. A name with a word before the number (`g_storage_...`) is
taken as an address only where its object could lie there.

**A record whose own name gives no address** (`g_frame_storage`) has one all
the same where a file defines names with an address as its fields:

    #define g_48574c (g_frame_storage.field_14c.value)

Since round 353 link.py asks the compiler how far into the record each such
field lies, and the record begins that much before the name's address. It
compiles a small file that includes the header and takes each name's address
(`fields/`; 135 files, about 2 s); the object's relocations say which object
and how far in, so nothing is read out of the C by hand. A header that does not
stand by itself is read through the first source file that includes it. 59
records have an address this way. The same reading holds every such definition
to its own name's number: a field that lies elsewhere than its name says is
said (`DEFINED ELSEWHERE`). None does today.

**How a record is told from an array declared too long.** Many globals were
declared longer than they are, and the names after them are no part of them.
An object is taken as one record that holds the name when both hold:

1. No named object begins inside it and ends past its end. If one does, one of
   the two lengths is wrong, and the object is left alone.
2. The game uses the object at that place or past it: its code names a byte
   of the object there (the farthest constant offset in the compiled code;
   for an array, past the name's first byte, since a loop names the end of
   its array), or the object's own start value fills it past there.

So sixteen flags declared as an array (`g_4f55dc`) are a record, since the
code reads its 15th by place. A text declared 256 bytes long of which the
code names 8 (`g_509344`) is not, and its 54 names keep memory of their own.
An object that only ever goes by its first byte, through a pointer, is
left apart as well: that is the rule's blind side, and why the list below is
read by a person.

**A constant is left as it is.** Where nothing may write one of the two, two
copies serve as well as one. Their start values are compared, and the summary
says when they differ.

**How it is joined.** In the link's own copies of the objects (`inside/`, and
`windows/inside/` for the Windows images), never in the source: the file that
defined the name refers to it, and the file that defines the record defines
the name too, at the record's address plus the difference. A name inside a
table inside a record goes to the outermost one. `inside.py` changes the ELF
and the COFF objects itself, so no tool's options matter. After each link the
image is asked: every joined name must be at its place, on Linux and in each
Windows image.

**Start values.** The record's stands. Where the name has one and the record
has zero there, the name's is written into the record. Where both have one
they must agree; two addresses that differ are said, and the record's is
kept (an empty callback written under two names, in `g_4679b0`).

**What cannot be joined stops the link's run.** A start value that contradicts
the record's, or an address the record's own lacks; a file's own (static)
variable; a record with no one definition; a table of 16 bytes or more whose
file may count on an alignment the place does not have. An optimising compiler
gives such a table 16 bytes of alignment and may then use it with instructions
that need them. For a pair the known list has, link.py looks (since round 353):
the file's code is read, and the name is joined when no such instruction names
the table and none goes through a register that may hold its address. For a new
pair the alignment alone is enough to be said. Each gets a line,
`CANNOT BE JOINED: NAME at RECORD+OFFSET: why`; no image is linked for a run,
no Windows image is made, and link.py exits with 6 after its lists.
`--allow-apart` lets the link go on with those names apart. `--no-join` leaves
every name apart, as before round 350, for a comparison.

**The list.** `inside.tsv` has every pair with its verdict and the reason, and
the summary prints the joined names by record, the objects left apart with
the number of names in each, and the constants. `port/link/inside_known.tsv`
is that list as it was last read through, with why for each row. A pair it
lacks is said on a line of its own (`new: ...`) and follows the rule. For a
pair it has, its word stands: a Linux-named or an optimised build may name
other places in the code, and must join the same names. A row that nothing in
the source answers any more is named as gone, and fails nothing: when a file
makes the name a place in the record itself, the name is no object any more,
and there is nothing to join.

Over 1,828 game files:

| | Names | Objects they lie in |
| --- | --- | --- |
| joined, round 350 | 18 | 11 records: the head-up display (3), the unit type's definition (3), sixteen flags (3), the cache record's state (2), and one name each in the system link's record, the input devices', the movie player's, the players' gamepad settings', the sound decoder's, the shader program table and the unit requests' table |
| joined besides, round 353 | 40 | 7 records, 5 of them named without an address: the drawing's state `g_reset_storage` (30), the preferences (3), the background jobs' record (3), and one name each in `g_frame_storage`, `g_material_records_storage`, `g_509450` and `g_546a8c`, the last two holding a record named without an address |
| left apart | 78 | 9 objects declared too long or used by no place there: `g_509344` (55), `g_54e8e0` (9), `g_4c62f8` (6), `g_4c5038` (3), and five with one name each, `g_47e9d0`, `g_4b9a04`, `g_4c5018` and `g_4c5700` among them |
| constants | 911 | the start values are the same wherever the whole name lies in the object |

**What it mended: the preferences.** A setting that changes marks the
preferences' record as changed, and the main loop writes the file when
`g_510819` is set: the same byte in the console's memory, another variable in
the port. Apart, the loop never saw a mark that another file had made in the
record. The file was written only where the game calls the one function that
looks at the record's own mark. Two programs under one script, 330 s each: with
the name apart the file was written once, 195 s in, and a second change, made in
the split-screen lobby, was still not in it at the end; joined, it was written
at 90 s, as the profile was chosen, and at 235 s, in the lobby.

**What the game source answers itself since (round 355).** Lane 5's rounds 350
and 351 (main since batch 701) made the other records split in two one record
each, and answered the two objects left apart that were questions: `g_4c5018`,
cleared as one with the node matrix cache inside it, and `g_54e8e0`, declared
with 16 player slots where the game has 4. In those two a clearing did not
reach what it reached in the console's memory. 29 of the known list's 36 rows
had nothing left to say and are gone. **7 are left:**

| | Names | Objects |
| --- | --- | --- |
| joined | 33 | 4 records: the drawing's state `g_reset_storage` (30), and one name each in the shader program table, the unit requests' table and the cache record's state |
| left apart | 3 rows | three objects declared longer than they are |

Round 354 had rehearsed that list with the source ahead of time. Held to it, no
link has a new row or one that is gone: the port's compiler plain and optimised,
clang's Linux-named link, GCC's partial one and the two Windows images.

`link_test.py`'s `inside` check compiles three small files with such names,
links them as before round 350, when the program reads zeros, and joined, when
it reads what was written. It covers the C names, the start values, a name
inside a table inside a record, a name gone from the files, four of the
refusals above, the known list's part, and the same places in a Windows
image.

**A name the port defines weakly (round 356).** A port file may give such a
name a weak definition of its own, so that the programs of its tests link without
the game's file, as the graphics device does for one of the drawing's state. An
ELF object keeps the weak definition as an entry like any other, and the link's
copy of the object loses it. A Windows object keeps it as an entry of another
kind, which names what the object uses when nobody else defines the name. The
reader did not know that kind, and a Windows link with such a file stopped with
"does not define". Now the entry stays (lane 14's change in `inside.py`): the
record's definition is an ordinary one and takes its place in the link. The
`inside` check has a file of that sort. The program reads through it what the
record's file wrote, and in the Windows image the address the file keeps is the
record's place. With round 355's reader the check fails with the same words.

## Past a variable's end

The opposite of a name inside a record: a file declares a variable shorter
than what it reads or writes, and in the console's memory the bytes behind it
are the next variable's. A link has its own order, so what lies there may be
anything. Two readings look for it.

`port/link/past.py` reads the relocations of every object as it was compiled
(0.3 s) and takes each place in a variable that code or start values name: the
variable and the distance. A place before the variable, or at or past the end
of the largest definition in the link, is listed in `past.tsv` and under the
summary's line `places past a variable's end`. Without `--game-opt` only: an
optimised loop that counts up to zero starts from the end of its table, and
names that place without reading it (130 such in round 351). It fails nothing.

`--reach` ("Variables shorter than their use", above) follows the fixed
lengths and indices through the calls and the loops. Neither sees an index
known only while the game plays, a pointer that changes and is read back from
memory, or an address that inline assembly makes in a register; for the first
two see "What only a run shows", below.

Round 351, over 1,828 game files and the port's own: no object names a place
outside its variable (60,776 places in the link of the port's compiler, 30,730
in clang's Linux-named one, 781 in GCC's partial one). By calls and loops two
uses go past the end:

| Where | What it does | What the game has there |
| --- | --- | --- |
| `function_8d9f0` (`src/unknown_08d9f0.cpp`) | clears 0x268 bytes from `g_510580`, declared as one byte | `g_510584` and `g_510588`, 0x260 bytes: the online result cache's other two parts |
| `parse_gametype` (`src/user_interface_text_parser.cpp`) | gives a function that writes up to 256 characters the end of `g_55c4e4`, 256 characters long | `g_55c6e4`, the second buffer |

Both come out right in the port: each of these neighbours is defined in the
same file, in the game's order, and the compiler and both linkers keep them at
the game's distances (read in the plain, the optimised and the Linux-named
program and in both Windows images). A change of that order would break them, and
GCC, which gives each variable of `g_510580`'s file 16 bytes, spaces them
apart in its partial program. `port/link/reach_known.tsv` holds both rows until
main has lane 5's round 350, which declares each of the two and its neighbours
as one record: read with that source, no place past an end is left.
The two clears that do miss variables today are longer than the
room up to the next variable but not than their own declaration: `g_4c5018`
and `g_54e8e0`, above.

`link_test.py`'s `past` check compiles two files with four such places, two
from the file that defines the variable and two from the other, one of them
before its variable and one in a start value, and holds the list to the four.
The same files with every place in its variable must give none, and an object
that cannot be read must be said.

### What only a run shows (round 352)

An index known only while the game plays, and a pointer read back from
memory, show in a run of a program that checks itself. Two such programs were
built in a scratch folder, nothing of them in the tree. The game's files were
compiled by clang with its own checks, set to go on after a finding, and a
small handler wrote each place down once and returned:

- **bounds**: every index against the declared length of its array, and every
  access against the size of a known object. The layout stays the ordinary
  program's.
- **address**: room behind every global and around every local that nothing
  may touch, and a look at that room before every access of the game's code.
  It sees pointers read back from memory. It does not see an access that jumps
  over the room, the game's own pools, the port's C files or inline assembly.
  The variables grow, so the joined names ("Names inside another object",
  above) were joined by their true sizes.

Both played the menus, a whole split-screen game, its end screens and the
start of the next, and the first campaign level with the one after it. The
bounds build wrote down 47 places:

| Places | What they are |
| --- | --- |
| 32 | tables declared shorter than they are: 26 with one element at the end of a record of variable length, three handler tables of 32 by 32 declared as one row, two shader tables and a script's frame. The records are as long as the game made them |
| 13 | an index that stays in the same record on purpose: the cells of a table walked as one row, a three-byte number read as four bytes from one before it, a word read where the low half is used, an address made and not read |
| 1 | `function_269870` (`src/unknown_26b230.cpp`): an object in no cluster (-1) reads the word before the local bitmap. The game does the same; what lies there is each compiler's choice |
| 1 | the ninth limit of the block allocator, below: **a fault of the Linux program** |

The address build wrote down 11 places, two variables of them new to the
readings above: `g_5476cc` (6 places; answered since) and `g_0047fda0` (1), both
below. The
others are `g_510580` (known, above), two parameters of two bytes read as four,
whose low half is used, and the word before `function_269870`'s bitmap.

**The ninth limit.** `function_13d370` (`src/unknown_13d170.cpp`) has eight
limits by priority and takes the ninth for every priority above seven. The
word there is the allocator's own pointer to its blocks, compared as a signed
number. The console gives such memory below 0x80000000: the number is large,
and the request goes on. On Linux the system's addresses are above it
(0xe96af070 in one run): the number is negative and every such request is
refused. The animation cache asks with 30 and 50 for what it loads ahead of
time, so on Linux no animation is loaded ahead: the game waits for each one
as it is first needed. Counted in four minutes of the same split-screen game,
the map's file already in the system's memory (the load of the machine about
55 in the first run and 140 in the second):

| | Loads waited for | Loaded ahead (30, 50) | Refused | Time waited |
| --- | --- | --- | --- | --- |
| as it is | 30 | 0, 0 | 261,573 | 12 ms in all, 6 ms at most |
| the game's memory below 0x80000000 | 11 | 27, 52 | 0 | under 1 ms |

So it costs little from memory; from a slow disc each wait is a stop of the
picture. The Windows images have such memory low already. The remedy is the
runtime's: place the memory the game asks for without an address below
0x80000000 on Linux too. Lane 12's round 310 does that (none refused in its
runs); main does not have it yet.

**`g_5476cc`** (`src/unknown_170d70.cpp`), **answered on main** (13a3472b3,
lane 5's round 352: it is six numbers long, and start-up fills it as the game's
does; its row left `port/link/reach_known.tsv` in round 357). It was declared as
16 bytes and read as 24, a box with a lower and an upper z, by `function_163db0`,
`function_1648d0`, `function_1652e0` and one constructor. In the port's programs,
for Linux and Windows both, two pool pointers followed it. Read as numbers they
were -3.6e-37, so nothing showed; an address of another range would have moved
the boxes' start. The code reaches it through a pointer that nothing ever
changes, so `--reach` learned to see it ("Variables shorter than their use",
above): it was the only variable that reading added.

**`g_0047fda0`** (`src/unknown_0350e0.cpp`), the light an object's own shadow is
drawn with, is declared as 0xb8 bytes. `function_3a550` reads the words at 0xdc
and 0xe0 of whatever light is current, a shader's group and its index, and
goes on only when the first is the shader group's tag. The game's next name is
at 0xe4 (`g_47fe84`), so its record is 0xe4 bytes long and has both words. In
the port's programs they are two entries of a table of functions behind it,
never that tag, so nothing shows. Only the address build's level run met it:
which light is current changes as the game draws, so no reading of the source
follows it. Declared with its 0xe4 bytes the question is gone.

**Two levels further (round 353).** The bounds program went on through the
campaign's third and fourth level, an hour each with a driver at the gamepad:
the third to its end and 12 minutes of game time into the fourth, and 40 minutes
of the fourth from its start. 45 of the places above came again and 7 were new.
None is a fault of the port. The game reads the same record in retail and in the
port in each:

| Place | Declared | What it is |
| --- | --- | --- |
| `function_2469b0`, `src/unknown_245bd0.cpp:591` | 64 prisms, the 65th read | the table is its caller's (`function_16a8e0`, `src/unknown_1689b0.cpp`), which has 256 of them like the spheres and the capsules before it |
| `function_299460`, `src/unknown_298c30.cpp:1457` | one entry, up to 25 read | the obstacle list of its caller (`src/unknown_29c860.cpp`), which has 64 |
| `function_2fc670`, `src/unknown_2fc670.cpp` 58 and 69 | one sphere, up to 3 read | the open end of a record; the loop stops at the record's own count |
| `function_271e50` and `function_271ef0`, `src/unknown_271e50.cpp` 80, 118 and 124 | 1,023 nodes, the 1,024th's last field read | the file's view of the path's nodes begins at their last field, and that field of the last node lies in the 4 bytes the view leaves for it |

#### The port's own files, checked (rounds 353 and 354)

The other way round: the game's files plain, the port's C and C++ files with
the compiler's address checks (room round each variable, each local and each
block, and a freed block kept shut) and its checks of undefined arithmetic. A
scratch folder held the handler, in place of the compiler layer's C file
(`--source`), and `--port-flag` gave the flags. Each kind of fault was planted
in the runtime once and written down each time, so silence means something.

| Run | What it did | Written down |
| --- | --- | --- |
| a split-screen game, Vulkan | the menus, a whole game of 14,400 ticks, its end; 716 s | nothing |
| the first level, software drawing, every frame drawn | the menus and the first level's opening scene; 660 s, 2,385 frames | **3 places** |
| the first level and the next, Vulkan, one frame in four drawn | the first level to its end, then 8,284 ticks of the next, a driver at the gamepad; 1,200 s | nothing |
| a system-link game of two programs | the menus, the lobby, a game over the network, the guest leaves and the game ends, both back in the main menu; 1,700 s each | nothing |
| `port/runtime/test.py`, `port/library/test.py`, `port/sound/test.py` | every check but one passes: sound's limit on memory kept, since the checks keep freed blocks | nothing |
| `port/window/test.py` (Linux, no display) | 1,883 checks pass; its made-up library cannot start under the check runtime | nothing |
| `port/online/system_link_test.py`, `online_service_test.py` | two programs find each other and join: 59 and 66 checks, all pass | nothing |
| `port/graphics/test.py` | every part passes but one that forks | **5 places** |

The five are lane 4's, and only its tests reach them. Four in
`graphics_program.c` turn a vertex program's address into a whole number when
the test gives it an infinity or no number: the result then is what the
processor makes of it, and it leads out of the constants, as it should. One in
`graphics_draw.c` adds an attribute's offset to a stream's start as a pointer
at the very end of the console's memory, where the sum wraps. With the address
bounded before it is turned and the sum made in whole numbers, the suite has no
place left, and every picture and every check is as before.

Round 353's three of the level, in the software drawing alone:

- `graphics_pixel.c` 4170 and 4180 (`port_plan_bilinear_of`): a texture
  coordinate that is no number, turned into a whole number. The processor gives
  the lowest one, and the address mode brings it into the texture. It comes from
  the object shadow (`function_32350`, drawn by `function_4d0b0`): the game
  source gives the light's frame `g_light_frame_storage` no starting values, so
  its radius and its far distance are 0 and the light's constants infinite or no
  number (found by lane 4's round 347 from the corners). Lane 5's round 350
  gives it the console's values; main does not have it yet.
- `graphics_raster.c:5689` (`port_pipe_meets`): entry -1 of a draw's list of
  what it reads. The drawing threads compare a new draw with one that may just
  be done, whose place another thread is setting up again; the number was not 0
  when it was asked for and 0 when it was used. The word read lies in the same
  record, and the answer is thrown away because the draw's number has changed.
  Read once and held against 0 it is never used.

With both changes in a scratch copy, the same 660 s of the level (3,825 frames)
wrote down nothing.

**At a player's level (round 354).** A player's program is built with
`--game-opt 2 --port-opt 3`. The games in the table above were as well
(`port/play/run.py` asks for 3 by itself); the lanes' suites ran at each test's
own level. Round 354 went over the port's files of every lane, put together
ahead of time in a scratch merge, with each port file at `-O3` in the games and
in the suites, and played the first level once more at `-O1` beside it:

| Run | What it did | Written down |
| --- | --- | --- |
| the first level, software drawing, `-O3` | the menus and the opening scene; 660 s, 1,799 frames | **3 places** |
| the same at `-O1` | the same script; 660 s, 1,852 frames | the same 3, and `port_plan_bilinear_of` as in round 353 |
| a split-screen game, Vulkan, `-O3` | the menus, a whole game of two players to the 25th point (tick 13,919), its results and the start of the next; 1,286 s, 14,942 frames | nothing |
| the first level again with the three places mended, `-O3` | the same script; 660 s, 2,010 frames | nothing |
| the suites of the runtime, library, sound, window and online parts, `-O3` | the same checks pass as at the tests' own level. Not passed: the window's made-up library and sound's limit on memory, as before, and the runtime's 1.5 GB below 0x80000000, where the checks keep their own table | nothing |
| `port/graphics/test.py`, `-O3` | every part passes but the one that forks | the five above and the first of the three |
| the same with the three places and the five mended | the same | nothing |

**No place shows at `-O3` alone**, in the games or in the suites. Before the
runs, six faults planted in the runtime were all written down at both levels.
The three of the level, all in lane 2's software drawing:

- `port_pixel_kept_written` (`graphics_pixel.c`): an end worked out as an address
  before the empty target is asked about. The function then returns, as it
  should.
- `port_wide_word`, called for a kept texture level: the copy of the level's 256
  colours begins right after its bytes, and a small level can have an odd number
  of them. This processor reads a number at any address; the C language does not
  promise it.
- `port_sample`: a coordinate too large for a whole number (-2.2e9), and in the
  `-O1` run `port_plan_bilinear_of` again (1.3e10 and 1.8e10). They were no
  numbers in round 353; with lane 5's starting values for the light they are
  numbers, but some lie far outside the texture. Which of the two meets one
  depends on the frame, not on the level.

Five things such a program needs, each found by a stop that was no fault of
the port:

| What went wrong | What to do |
| --- | --- |
| the check runtime of the compiler puts its tables where the game wants its memory | a handler of one's own, its table at 0x30000000 (`-mllvm -asan-mapping-offset=0x30000000`) |
| every checked object defines one helper name, so the linker is told to allow a name twice, and then keeps the game's short copy of a class table over the port's whole one: a jump into a text as the menus are left | `-fno-sanitize-address-globals-dead-stripping` |
| the check of a function pointer's type reads the 8 bytes before the function, and the software drawing writes functions at the start of a page | `-fno-sanitize=function` |
| the lanes' own test programs, which use the compiler's check runtime: it exports every name, so game code that nothing uses stays in and its missing names with it | a version script that exports the memory calls alone, `malloc_usable_size` among them (without it a system library stops with "buffer overflow detected") |
| a test that forks, or that puts its own library loader in the system's place | its stop is the check runtime's: "already joined thread", or a signal before `main` |

#### The tests and the caller's settings (rounds 356 and 357)

A player's settings name the player's own folders: the copy of the data, the
saves, a gamepad script. A test started from a terminal that has them set used
to hand them on to every program it started. And a program of the port that is
given no root has its drives in the user's home, so a test that hands on
nothing at all writes there.

`port/test_settings.py` is the one rule for both. It stands in `port` itself
and needs nothing else, so the tests of each folder load it and none needs
another folder. A script calls `own(FOLDER)` first in its main. Then every
setting whose name begins as the port's do, the gamepad map settings and the
folders the port falls back on are out of its environment, and
`HALO2_PORT_ROOT` names the folder given, the script's own. What `keep` names
stays: `HALO2_PORT_XBE` in the library's tests, whose last case is for it (there
it reaches that case alone), and the name of the graphics card in the graphics
tests. `fresh()` gives an environment with the root and no other setting, for a
Windows program too.

**A missing root is an error.** From the same call on, a program of the build
folder that is started with no root, with an empty one, or with one outside the
build folder and the system's temporary folder stops the script with `NoRoot`,
which names the program and the root it was given. It does not matter which call
starts it, nor whether another program does (Wine, `env`, `strace`). The rule
sees what the script itself starts; a script started by it gets the root with
its environment. These tests have it: `port/link`'s (`link_test.py`,
`library_windows_test.py`), `port/library`'s (`test.py`, `startup_test.py`),
`port/graphics/test.py`, `port/menus/test.py`, `port/online`'s
(`build_test.py`, `system_link_test.py`, `system_link_game_test.py`,
`online_service_test.py`), `port/play/test.py`, `port/sound/test.py`,
`port/speed/test.py`, `port/window/test.py` and `port/winplay/test.py`.
`port/runtime/test.py` and `port/platform/test.py` give each of their programs a
root in their own way.

`link_test.py`'s `settings` check starts the script with 38 settings naming
another folder and looks at what a program gets by each of the ways the checks
start one: none of them. It then makes ten starts: with no root, an empty one and
the player's, also through Wine and `env` (five refused), and with the script's
own, `fresh()`'s, and a tool of the system's (five that go on).

Round 356 ran its scripts with every setting naming a stand-in for a player's
folders, with the system asked to tell of every file opened there. Round 357 ran
17 of the port's 21 test scripts with no setting at all and a stand-in for the
home folder, and wrote down each start of a program with its root; the other
four (`link_test.py` and the system-link game's three) had given their programs
a root before. Before the rule 11 of the scripts started programs with none, 517
starts in all, and two of them (`port/graphics/test.py` and
`port/longrun/test.py`) left a file of prepared shapes in the home folder. After
it every start of the port has a root and nothing is written there; what is
still started without one is no program of the port (32 starts in the window's
tests, by the scripts those start: the lister of graphics cards and made-up
games). `port/link/start_test.py` and `port/longrun`'s two scripts, newer than
this round's tree, take the rule as the round is merged.

#### The port's threads, checked (round 355)

The compiler has a second kind of check: a call before every access to memory,
from which a run time tells whether two threads touch the same bytes with
nothing between them that puts the two in an order. The compiler's own run time
for it exists for 64-bit programs alone. The calls it puts in do not care, so a
scratch folder held a run time of its own for them, given in place of the
compiler layer's C file (`--source`), with the flags by `--port-flag`
(`-Xclang -fsanitize=thread`, and `-mllvm -tsan-distinguish-volatile`). It keeps
for each 8 bytes the last four accesses, and for each thread how far it has seen
every other one. What puts two threads in an order: a lock, a wait, a once, a
thread's start and end, and the numbers the code reads and writes as atomic
ones, by the order each names. Five faults planted in a small program were each
written down (a plain number, a hand-over by a volatile one, a read against a
write, an atomic access against a plain one, two ranges that overlap); seven
right ways were not.

It sees the port's C and C++ files. It does not see the game's own code, the
system's libraries or the drivers, so two threads that the game itself puts in
an order look as if they had none.

| Run | What it did | Written down |
| --- | --- | --- |
| the first level, software drawing, one frame in two drawn, every port file looked at | the menus and the load, to the level's first frames; 900 s, 1,758 frames | 37 pairs of functions |
| the same, one frame in eight, the sound's arithmetic left out | the menus and the level's opening scene; 1,500 s, 10,327 frames | 24 pairs, one of them new (a setting) |
| a split-screen game, Vulkan, one frame in four, every port file | the menus and 403 ticks; ended by hand after 14 minutes | 3 pairs |
| the same, one frame in eight, the sound's arithmetic left out | the menus, a whole game of two players to the 25th point (tick 13,537), its results and the start of the next; 1,196 s, 13,930 frames | 5 pairs, the two new ones the game's own requests |

**One place does harm**, and only where two threads meet within a few dozen
instructions. It is lane 2's, in the kept textures of the software drawing
(`graphics_pixel.c`, `port_kept_is_written`). A drawing thread that meets a
texture level for the first time asks whether draws write its memory: it reads
the time, then goes through the ranges that are drawn into, each with the time it
was last drawn into, and takes the difference. The game's thread moves the time
on and gives a range it knows the new time without the lock. A range drawn into
between the two reads is then later than now, the difference is a very large
number, and the level counts as an ordinary texture. Nothing looks again: later
draws into the range find it known and tell no level. A small program made of
the file's own functions, with the game's thread put between the two reads, has
the level wrong and still wrong after 10,000 more draws into it. With the
difference taken as a signed number it is right (offered to lane 2; the drawing's
own tests pass with it, and the second level run above had it).

**The others do no harm**, each read in the code:

| Where | What the threads share | Why it does none |
| --- | --- | --- |
| `graphics_raster.c`, `graphics_pixel.c` (lane 2): 16 settings read once (`port_pipe_ahead`, `port_pipe_spin`, `port_pipe_take`, `port_pipe_passes`, `port_raster_half`, `port_corners_mode`, `port_setup_mode`, `port_lods_mode`, `port_pixel_plan_mode`, `port_pixel_wrap_mode`, `port_pixel_span_mode`, `port_pixel_span_lods_mode`, `port_pixel_code_mode`, `port_plan_bytes_mode`, `port_plan_flat_mode`, `port_plan_level_slots`) | the first use, by several threads at once | each writes the same whole number |
| `graphics_raster.c`: `port_pipe_generation` | counted up with the lock held, looked at without it by a thread that waits a moment before it sleeps | a hint: it is read again with the lock before any sleep |
| `graphics_raster.c`: `port_pipe_meets` and what it calls, against `port_pipe_ranges_of` | a draw compared with one just done, whose place another thread sets up again | the draw's number is written before the place and read again after the comparison, and the answer is dropped when it has changed; no number read there leads out of a table that is written |
| `graphics_raster.c`: `port_pipe_ready` and `port_pipe_work`, after the band is let go | whether draws are left in the band | at worst a thread is woken for nothing |
| `graphics_raster.c`: `port_raster_queue_thread` | reads both counts of draws and uses one | the other is only this thread's when it is used |
| `graphics_pixel.c`: `port_mix_of` | which of two kept pieces of code was used last | a hint; the pieces themselves are held by one thread at a time |
| `graphics_pixel.c`: `port_kept_ask` | whether a level has room yet, asked ahead of a draw | a hint: at worst the level is asked for later |
| `graphics_device.c` (lane 4): the count of frames shown, the vertical blank's counts | one thread writes each, another reads it | whole numbers, for the game's record of the blank and for the notes |
| `graphics_target.c` (lane 4) with `graphics_raster.c`: the frame's notes | the drawing's counts read while threads add to them | notes alone |
| `port/runtime`: paths and signatures read by the game's own file thread | the text and the data the game gave with its request | in an order: the game waits for its request before it writes there again, by a number of its own that the check does not see |

The sound's threads (its clock, the one that feeds the system, and the game's)
wrote down nothing, with a stand-in for the sound server taking the sound. Nor
did the eight threads with which the Vulkan drawing makes a level's pipelines,
which ran in both split-screen games.

**A system-link game (round 356).** Two checked copies on one PC, a host and a
client, each run by the network folder's own test from the lobby on, one frame a
second drawn, the sound's arithmetic left out. The test's checks of the two games
passed on both sides in every run. Its comparison of the sound played with the
file spoken passed too, but for the speakers over the bad link: there the talk
followed the 15-second file at 0.45 where 0.6 is asked (over a good link 0.90). It
is not the check's doing: a program without it stays below as well (0.56). The
test compares so short a file in one piece, and over that link the talk's parts
sit up to 0.14 s out of place. A file of 24 seconds, compared in parts of ten,
passes (0.72).

| Run | In the map | Written down, host and client |
| --- | --- | --- |
| both talk with a scripted headset, in the lobby and in turns in the map; the game's end, its results, the main menu again | 1,858 ticks | 12 and 25 pairs of places |
| a sound file spoken into the microphone and heard on the earpiece, each a sound device with a thread of its own | 957 ticks | 14 and 29 |
| the same, the talk played by the game's speakers | 957 ticks | 11 and 26 |
| the same over a bad link (40 ms and up to 30 more, one packet in ten lost) | 943 ticks | 28 and 18 |
| talk, and both players strafe, turn, fire, get into a vehicle, drive and leave it | 1,496 ticks | 17 and 15 |
| the client's copy stops without a word | 598 ticks | 11 and 25 |
| the host's copy stops without a word | 596 ticks | 15 and 17 |

**None is in the networking or the voice.** All are the drawing's, 24 pairs of
functions in the runs together: 22 are in the table above under the same
numbers, and two are settings of lane 2's newer code read by the first thread
that needs them (`port_pixel_even_value` and `port_pixel_alike_value` in
`graphics_pixel.c`). Each thread writes the same number there, so they do no
harm.

A check that finds nothing says little unless several threads were there to be
found, so two more runs also noted which threads enter each function:

- The networking (`online_native.cpp`, `online_host.c`) is entered by the game's
  first thread alone, 80 functions of it in the host's copy: it shares nothing.
- The voice has two threads of its own, one for the microphone and one for the
  earpiece. They meet the game's thread in `voice_sound.c` and in the decoder it
  calls (`voice_codec.c`), each time with that file's lock held. A thread waits
  in its device without the lock and takes it for one block in memory. The
  number that ends a thread is one whole number, and the game then waits for the
  thread's end before it closes the device.
- The talk on the speakers goes through `port/sound/voice_source.c`, which the
  game's thread fills and the sound's clock empties, both under the sound's lock.

With every file looked at, the mixing takes longer than the sound lasts, and the
game stands and waits for it: about one tick a second. The four files left out
in the longer runs (`routing.c`, `reverb.c`, `filter.c`, `effects.c`, by
`-Xclang -fsanitize-ignorelist=FILE`) only work on numbers that one thread has at
a time, under the sound's lock; with them out a split-screen game ran at about 13
ticks a second. The first of the two level runs had them in.

## Current numbers (2026-12-23, 1,830 game files)

Round 358 (main a8b2ef73b, no define): 1,830, 1,826 and 336 objects; 214, 253
and 483 names undefined, the same ones at the start and the end (round 357 had
188, 227 and 458: the port's newer files on main ask the system for more); 0
platform names; the one weak override; the "one name" lists, `--reach` and the
names inside a record 0 new and 0 gone; 33 names joined to 4 records, all at
their place in every image. Both Windows images lack no name (9,610,240 and
9,610,752 bytes). The program is 11,058,516 bytes unoptimised, 7,271,856 with
`--game-opt 2 --port-opt 3`. The runs end with **0 fix-up moves at 0 places**.

New: the one command's first start takes half the time to its window once
`port/window/demo.py` passes the new settings on ("Where a first start's time
goes", above). A thread started without attributes has 2 MB of stack ("The
threads' stacks", above). `watch.tsv` has no empty last row any more.

The longer runs went two at a time, under a load of 56 to 97, and at the end
beside this round's other tests, so their frames are not to be compared. The data
runs (150 s) presented 917 and 983 frames at the start, 829 and 956 at the end.
The level runs (420 s, 8 drawing threads) had 2,369 and 961 frames and had begun
map C by 201.9 and 192.2 s. That difference is the load's: the start's build and
the end's then played the same script side by side (150 s), twice, the second
time started in the other order, and drew 501 and 500 frames under a load of 70
to 83, 267 and 261 under 83 to 127. The census: 38 threads in the runs with the
software drawing, 31 in the level runs. The Windows runs: 30 s with samples,
1,686 and 1,527 frames; 60 s with the game's data, 453 and 346 frames.

Round 357 (main b72d2c539, no define): 1,830, 1,826 and 336 objects; 188, 227
and 458 names undefined, the same ones at the start and the end; 0 platform
names; the one weak override; the "one name" lists and the names inside a record
0 new and 0 gone; `--reach` 0 new and one gone at the start (`g_5476cc`), 0 and 0
at the end; 33 names joined to 4 records, all at their place in every image. GCC
takes five game files fewer than in round 356, since main's batch 702. Both
Windows images lack no name (9,428,480 bytes each). The program is 10,839,880
bytes unoptimised. The runs end with **0 fix-up moves at 0 places**.

New: a start with nothing to build has its window open after 8.4 s where it took
13, a first one after about a minute and a half ("A player's steps, from a fresh
copy", above). Every test script of the port has a root of its own or stops ("The
tests and the caller's settings"). A player's game no longer ends after an hour.

The longer runs went side by side, three at the start and two at the end, under
a load of 67 to 115, so the frames say nothing about speed. The data runs (150
s) presented 422 and 424 frames at the start, 776 and 759 at the end, at least
99.9 % of frame 200's pixels lit in all four. The level runs (420 s, 8 drawing
threads) had 1,414 and 1,779 frames and had begun map C by 222.5 and 202.1 s;
the second had begun the next level by 404.1 s. The census: 38 threads in the
runs with the software drawing, 23 in the level runs. The Windows runs: 30 s
with samples, 1,345 and 1,651 frames; 60 s with the game's data, 348 and 425
frames.

Round 356 (main e3f799f2b, no define): one game file more than in round 355, and
it compiles everywhere: 1,830, 1,826 and 341 objects; 188, 227 and 455 names
undefined, the same ones at the start and the end; 0 platform names; the one
weak override; the "one name" lists, `--reach` and the names inside a record 0
new and 0 gone; 33 names joined to 4 records, all at their place in every image.
Both Windows images lack no name (9,424,384 and 9,424,896 bytes). The program is
10,828,808 bytes unoptimised. The runs end with **0 fix-up moves at 0 places**.

New: a Windows object may define a name of a record weakly ("Names inside another
object", above). The tests of the link and of the library drop the caller's
settings ("The tests and the caller's settings"). The thread check went over a
system-link game and its voice ("The port's threads, checked"). A player's guide
says how a level's opening scene is skipped.

The longer runs went two at a time, under a load of 90 to 121 at the start and
59 to 118 at the end, so their numbers are not to be compared. The data runs
(150 s) presented 510 and 564 frames at the start, 697 and 676 at the end, every
pixel of frame 200 lit in all four. The level runs (420 s, 8 drawing threads) had
begun map C by 242.6 and 212.2 s, with 1,198 and 1,794 frames; the one at the end
had begun the next level by 404.4 s. The census: 38 threads in the runs with the
software drawing, 23 in the level runs.
The Windows runs: 30 s with samples, 1,536 and 1,735 frames, 16 of 16 and 15 of
15 requests answered; 60 s with the game's data, 326 and 406 frames, 13 of 13 and
12 of 12 answered.

Round 355 (main 82787a1b6, no define; lane 5's rounds 350 and 351 are in it):
1,829, 1,825 and 340 objects; 188, 227 and 451 names undefined, the same ones at
the start and the end; 0 platform names; the one weak override; the "one name"
lists and `--reach` 0 new and 0 gone. **33 names are joined to 4 records**, where
round 354 joined 58 to 18, all at their place in every image; the known list
went from 36 rows to 7, and no link has a new row or one that is gone. Both
Windows images lack no name (9,423,360 and 9,424,896 bytes). The program is
10,828,340 bytes unoptimised, 10,832,492 before. The runs end with **0 fix-up
moves at 0 places**.

New: the program asks a player's system for the C library and its mathematical
part and for nothing else ("The program's size and its start", above). The first
thing wrong with the game's data comes in a message window on Linux ("What the
program says of the game's data"). The library tests' Windows programs are made
with LLVM's object copier. The port's drawing and sound threads were checked for
memory they share with no order ("The port's threads, checked").

The longer runs went at most two at a time, under a load of 66 to 104 at the
start and 29 to 58 at the end, so their numbers are not to be compared. The data
runs (150 s) presented 644 and 624 frames at the start, 1,677 and 1,781 at the
end, frame 200 with 99.9 % of its pixels lit or all of them. The level runs
(420 s, 8 drawing threads) had begun map C by 202.3 and 192.0 s, with 1,749 and
3,000 frames, and the next level by 409.6 and 383.9 s. The census: 38 threads in
the runs with the software drawing, 23 in the level runs. The Windows runs: 30 s
with samples, 1,602 and 1,778 frames, 15 of 15 requests answered in both; 60 s
with the game's data, 387 and 665 frames, 12 of 12 answered in both.

Round 354 (main 925b5e3e2, no define): one game file more than in round 353, and
it compiles everywhere. Every list the same at its start and end in each link:
1,829, 1,825 and 340 objects; 188, 227 and 453 names undefined; 0 platform
names; the one weak override; the "one name" lists and `--reach` 0 new and 0
gone; the same 58 names joined to 18 records, all at their place; both Windows
images with no name missing (9,423,360 and 9,424,384 bytes). The program is
10,827,792 bytes unoptimised. The runs end with **0 fix-up moves at 0 places**.

New: no file of the link changed but this one. The player's Windows folder was
built from this branch and the newest rounds of lanes 1, 4 and 12 together, and
played once from its start file under Wine: the menus, a split-screen game, the
way out by the game's own menus, the window's close. The guide in it was read
line by line against that run ("On Windows", above, and `port/window/README.md`).
The two known lists of the link were rehearsed with the port files and the game
source of every lane ("Names inside another object", above). The port's own
files were checked at the level a player's program is built with ("The port's own
files, checked", above).

The longer runs went at most two at a time, under a load of 57 to 110 at the
start and 39 to 73 at the end. The data runs (150 s) presented 595 and 623
frames at the start, 809 and 981 at the end, frame 200 with 99.9 % of its pixels
lit in one and all of them in the other three. The level runs (420 s, 8 drawing
threads) had begun map C by 287.9 and 232.1 s, with 2,135 and 2,131 frames; the
next level began in neither. The census: 38 threads in the runs with the
software drawing, 23 in the level runs. The Windows runs: 30 s with samples,
1,498 and 1,696 frames, 15 of 15 requests answered in both; 60 s with the game's
data, 450 and 418 frames, 12 of 12 answered in both.

Round 353 (main 81598a86a, no define): every list the same at its start
and end in each link, but for the names joined: 1,828, 1,824 and 339 objects;
188, 227 and 453 names undefined; 0 platform names; the one weak override; the
"one name" lists and `--reach` 0 new and 0 gone; both Windows images with no
name missing (9,424,384 bytes each). The program is 10,830,560 bytes
unoptimised, before and after. **58 names are joined to 18 records instead of 18
to 11**, all 58 at their place in every image, the optimised ones too. The runs
end with **0 fix-up moves at 0 places**.

New: a record whose own name gives no address has one through the names that
are defined as its fields ("Names inside another object", above). It mended the
preferences, which the main loop never saw change. `--port-flag` gives the
port's own files flags of their own. A program whose port files check
themselves played the menus, a whole split-screen game, the first campaign
level and a system-link game ("The port's own files, checked", above), and the
program that notes places past a table's end went on through the third and
fourth level.

The longer runs went two or three at a time, under a load of 38 to 85 at the
start and 40 to 66 at the end. The data runs (150 s) presented 1,033 and 790
frames at the start, 1,222 and 1,717 at the end, frame 200 with every pixel lit
in all four. The level runs (420 s, 8 drawing threads) had begun map C by 257.9
and 222.0 s, with 1,932 and 2,579 frames; the next level began at 414.0 s in the
second and not in the first. The census: 38 threads in the runs with the
software drawing, 23 in the level runs. The Windows runs: 30 s with samples,
1,659 and 1,788 frames, 15 of 15 and 15 of 15 requests answered; 60 s with the
game's data, 597 and 818 frames, 12 of 12 answered in both.

Round 352 (main f107cb47a, no define): every list the same at its start
and end in each link: 1,828, 1,824 and 339 objects; 188, 227 and 453
names undefined (four more than in round 351, all of the Linux C library:
`dlerror`, `flock`, `scandir64`, `versionsort64`); 0 platform names; the
one weak override; the "one name" lists 0 new and 0 gone; the same 18
names joined; both Windows images with no name missing (9,423,360 bytes
each). The program is 10,830,592 bytes unoptimised. The runs end with **0
fix-up moves at 0 places**.

New: two measuring builds were played for what no reading of the source sees
("What only a run shows", above): 47 places in one, 11 in the other. They
show one fault of the Linux program (no animation is loaded ahead of time) and
two declarations that are too short and do no harm yet. `--reach` now follows
the pointers that keep their start value and lists 11 variables, one of them
new (`g_5476cc`, answered on main since). The picture was held against the game's own records for a
flag game of two teams and for four players on one screen, each on Linux and
under Wine: of 21,045 readings 20,983 agree, and the other 62 are numbers
that another part of the display covers, that fade in or that the game leaves
out.

The longer runs went two or three at a time, under a load of 60 to 104 at the
start and 27 to 89 at the end. The data runs (150 s) presented 477 and 1,170
frames at the start, 3,648 and 1,959 at the end. Their frame 200 had every
pixel lit in all but the fastest, where it came at 4.5 s, before the title is
drawn (a second run of that program had every pixel of frame 600 lit). The
level runs (420 s, 8 drawing threads) had begun map C by 197.4 and 186.8 s and
the next level by 399.4 and 379.0 s, with 1,795 and 4,297 frames. The census:
38 threads in the runs with the software drawing, 23 in the level runs. The
Windows runs: 30 s with samples, 1,532 and 1,810 frames, 16 of 16 and 15 of 16
requests answered; 60 s with the game's data, 371 and 769 frames, 12 of 13
answered in both.

Round 351 (main 8f4ba695b, no define): every list the same at its start
and end in each link: 1,828, 1,824 and 339 objects; 184, 223 and 449
names undefined; 0 platform names; the one weak override; the "one name"
lists and `--reach` 0 new and 0 gone; the same 18 names joined; both
Windows images with no name missing (9,355,776 bytes each). The program is
10,757,764 bytes unoptimised. The runs end with **0 fix-up moves at 0
places**.

New: the link looks for places past a variable's declared end ("Past a
variable's end", above) and finds none. A whole split-screen game on map A,
its end screens and the start of the next game were played on Linux and under
Wine, with the picture held against the game's own records: the clock, the
score, the rounds, the grenades and the shield agree. Two parts of the display
were drawn wrong, on both alike: a rival's score bar had the viewer's own length and colour,
and a dark block lay under the shield bar. Both come from the graphics device
(a changed constant and a transparency setting it stored and did not use), not
from the link.

The longer runs went three at a time, under a load of 56 to 101 at the
start and 40 to 59 at the end. The data runs (150 s, for frame 200, which each
passed, every pixel lit but 86 in one) presented 839 and 1,724 frames at the
start, 1,357 and 1,200 at the end; the level runs (420 s, 8 drawing threads) had
begun map C by 217.0 and 197.0 s and the next level by 419.2 and 394.0 s, with
1,743 and 2,359 frames. The census: 38 threads in the runs with the software
drawing, 23 in the level runs. The Windows runs: 30 s with samples, 1,767 and
1,806 frames, 15 of 16 requests answered in both; 60 s with the game's data,
495 and 938 frames, 12 of 13 and 12 of 12 answered.

Round 350 (main 4195da295, no define): every list the same at its start
and end in each link: 1,828, 1,824 and 339 objects; 184, 223 and 449
names undefined; 0 platform names; the one weak override; the "one name"
lists and `--reach` 0 new and 0 gone; both Windows images with no name
missing (9,354,752 and 9,355,264 bytes). The program is 10,752,868 bytes
unoptimised. The runs end with **0 fix-up moves at 0 places**.

New: 18 names that lie inside another file's record are places in it
("Names inside another object", above), the same 18 in the port's
compiler's links, optimised or not, and in clang's Linux-named one, 0 new
and 0 gone, each at its place in the Linux and the Windows images. GCC's
339 objects have none of them. In a split-screen game the head-up display
is drawn, on Linux and under Wine: the shield bar, the rounds, the sight
and the motion tracker. Linked with `--no-join`, the same place in the same
game shows none of it. In the campaign's first level (1,000-s runs, the level
begun by 704 and 728 s) both show the bar, the sight and the tracker.

The longer runs went three at a time, under a load of 87 to 121 at the
start and 90 to 159 at the end. The data runs (150 s, for frame 200, which
each passed with every pixel lit) presented 312 and 299 frames at the
start, 1,267 and 298 at the end. The level runs (420 s, 8 drawing threads)
presented 580 and 655 frames, and map C began in neither: 420 s were too
short under that load. The census: 38 threads
in the runs with the software drawing, 23 in the level runs. The Windows
runs: 30 s with samples, 1,075 and 1,022 frames, 12 of 14 and 12 of 13
requests answered; 60 s with the game's data, 239 and 246 frames, 11 of 13
and 12 of 14 answered.

Round 349 (main f78fce659, no define): every list the same at its start
and end in each link but for one name in the GCC link, `__strcpy_chk`,
the host C library's checked `strcpy`, which GCC calls for a line of
`port/link/data_folder.c`: 1,828, 1,824 and 339 objects; 184, 223 and 449
names undefined (448 at the start); 0 platform names; the one weak
override; the "one name" lists and `--reach` 0 new and 0 gone; both
Windows images with no name missing (9,354,752 and 9,355,264 bytes). The
program is 10,752,864 bytes unoptimised. The runs end with **0 fix-up
moves at 0 places**.

New: the program tells more of what can be wrong with the game's data, and
`play.cmd` says it before the game starts ("What the program says of the
game's data", above); `link_test.py` links the Windows image for the older
C library ("The Windows image", above).

The longer runs went three at a time, under a load of 67 to 98 at the
start and 69 to 111 at the end, with this round's test suites beside the
end's. The data runs (150 s, for frame 200, which each passed with every
pixel lit) presented 510 and 524 frames at the start, 487 and 1,907 at
the end; the level runs (420 s, 8 drawing threads) reached map C by 328.5
and 308.3 s, with 770 and 850 frames. The census: 38 threads in the runs
with the software drawing, 23 in the level runs. The Windows runs: 30 s
with samples, 1,244 and 1,336 frames, 15 of 16 requests answered in both;
60 s with the game's data, 380 and 248 frames, 12 of 12 and 12 of 13
answered.

Round 348 (main 70ae8caa2, no define): every list the same at its start
and end in each link: 1,828, 1,824 and 339 objects; 184, 223 and 448
names undefined (one fewer each than round 347: `fnmatch`, which the
runtime no longer calls); 0 platform names; the one weak
override; the "one name" lists and `--reach` 0 new and 0 gone. At its
start the image for msvcrt was a name short (`exp2`, the Windows build's
list above) and no Windows run was made; at its end both Windows images
have no name missing (9,344,512 and 9,345,536 bytes). The program is
10,744,208 bytes unoptimised. The runs end with **0 fix-up moves at 0
places**.

The longer runs went three at a time, under a load of 52 to 85 at the
start and 80 to 113 at the end, with this round's test suites beside
them. The 240 s data runs presented 1,788 and 3,044 frames at the start,
714 and 480 at the end; the level runs (420 s, 8 drawing threads) reached
map C at 199.1 and 328.2 s, with 1,892 and 817 frames, and the start's
went on to the next level at 394.2 s. The round changed the vertex stage
and the draws, so the difference was checked: the start's build and the
end's, run side by side under one load (93 to 115), reached map C at
368.8 and 348.5 s with 791 and 774 frames. The machine made the
difference, not the change. The census: 38 threads in the runs with the
software drawing, 23 in the level runs. The end's Windows runs: 30 s with
samples, 1,610 frames, 16 of 17 requests answered; 60 s with the game's
data, 258 frames, 13 of 13 answered.

Round 347 (main accebb056, no define): every list the same at its start
and end, and the same as at round 346's end, in each link: 1,828, 1,824
and 339 objects; 185, 224 and 449 names undefined; 0 platform names; the
one weak override; the "one name" lists 0 new and 0 gone; both Windows
images with no name missing (9,101,312 bytes each). The runs end with **0
fix-up moves at 0 places**, and `--reach` lists 0 new and 0 gone. The
program's sizes are round 346's.

New: `port/window/demo.py` builds the optimised game by itself, and what
the program says of the game's data is printed while a run goes ("What
the program says of the game's data", above). link.py names a stack
overflow at a page's first byte too ("A stack overflow", above).

The longer runs went three at a time, under a load of 72 to 130: 758 and
737 frames in the start's 240 s data runs, 970 and 1,037 in the end's,
frame 200 every pixel lit in three and 99.9% in the fourth (the end's
first). The level runs (420 s, 8 drawing threads) reached map C at 318.3
and 204.8 s, 1,774 and 1,765 frames, with the same program to the byte;
the end's went on to the next level at 409.3 s (round 347 gave that time
as map C's).
The census: 38 threads in the runs with the software drawing, 23 in the
level runs, every one with the runtime's alternate stack. The Windows runs: 30 s with
samples, 1,766 and 1,658 frames, 15 of 16 requests answered in both; 60 s
with the game's data, 283 and 302 frames, 12 of 12 and 12 of 13 answered.

Round 346 (main accebb056, no define): every list the same at its start
and end in each link but for one new port file, `port/link/data_folder.c`,
and the library calls only it makes (`stat64`; with GCC also
`__snprintf_chk`): 1,828, 1,824 and 339 objects; 184, 223 and 447 names
undefined at the start, 185, 224 and 449 at the end, none of the new ones
named by a game object; 0 platform names; the one weak override; the "one
name" lists 0 new and 0 gone; both Windows images with no name missing
(9,098,752 bytes each, now 9,101,312). The runs end with **0 fix-up moves
at 0 places**, and `--reach` lists 10 variables, 0 new and 0 gone. The
program is 10,527,892 bytes unoptimised, 6,465,600 with `--game-opt 2` and
6,579,400 with `--port-opt 3` as well (10,519,612, 6,461,416 and 6,579,328
at the start).

New: the program says at its start what is wrong with the folder of the
game's data ("What the program says of the game's data", above), and the
player's steps are checked from a fresh copy and build the optimised game
("What the optimised game is worth").

The longer runs went three at a time, under a load of 59 to 112: 824 and
785 frames in the start's 240 s data runs, 785 and 899 in the end's, frame
200 every pixel lit in all four. The level runs (420 s, 8 drawing threads)
reached map C at 207.2 and 207.6 s, 1,660 and 1,737 frames; both played it
to tick 5,732, where its scripts end and the next load begins, which the
end's run also finished (414.8 s). The census: 38 threads in the runs with
the software drawing, 23 in the level runs, every one with the runtime's
alternate stack. The Windows runs: 30 s with samples, 1,747 and 1,757
frames, 15 of 16 requests answered in both; 60 s with the game's data, 312
and 245 frames, 12 of 12 and 12 of 13 answered.

Round 345 (main 2bbe27f71, no define): every list the same at its start
and end in each link: 1,828, 1,824 and 339 objects; 184, 223 and 447 names
undefined; 0 platform names; the one weak override; both Windows images
with no name missing (9,098,752 bytes each). The runs end with **0 fix-up
moves at 0 places**, and `--reach` lists 10 variables, 0 new and 0 gone.

New: `bodies.tsv` and `signatures.tsv` list the names two files give
different meanings, which no list showed: eight today, none of them a
fault ("One name, two meanings", above). GCC's relink with nothing to
compile takes 9 s where it took 28 and 29 ("And GCC's relink"). The
program is the same: the start's and the end's images are the same bytes
in each of the three builds but for the build ID. It is 10,519,920 bytes
unoptimised, 6,461,740 with `--game-opt 2` and 6,579,652 with
`--port-opt 3` as well.

The longer runs went three at a time, under a load of 66 to 165: 700 and
589 frames in the start's 240 s data runs, 998 and 988 in the end's, frame
200 every pixel lit in all four. The level runs (420 s, 8 drawing threads)
reached map C at 404.4 and 242.7 s, 743 and 2,187 frames. The census: 38
threads in the runs with the software drawing, 23 in the level runs, every
one with the runtime's alternate stack. The Windows runs: 30 s with
samples, 1,771 and 1,774 frames, 15 of 16 requests answered in both; 60 s
with the game's data, 248 and 380 frames, 12 of 13 and 12 of 13 answered.

Round 344 (main 663c51d22, no define): every list the same at its start
and end in each link: 1,828, 1,824 and 339 objects; 184, 223 and 447
names undefined; 0 platform names; the one weak override; both Windows
images with no name missing (9,097,728 and 9,098,240 bytes). This is the
first round on a tree with main's port files of 2026-12-21 (lane 12's
round 298 among them), and its own runs end with **0 fix-up moves at 0
places**, all eight of them; `--reach` lists 10 variables, 0 new and 0
gone.

New: a relink with nothing to compile takes 9 s where it took 28 to 40,
and 13 to 17 s with both Windows images where it took 34 to 38 ("What a
relink reads and asks", above). The program is the same: the start's and
the end's images are the same bytes in each of the three builds but for
the build ID. The program is 10,519,920 bytes unoptimised, 6,461,740 with
`--game-opt 2` and 6,579,652 with `--port-opt 3` as well.

The start's longer runs went one after another, the end's three at a time
(load 37 to 95), so their frame counts do not compare: 543 and
944 frames in the start's 240 s data runs, 610 and 1,973 in the end's.
Frame 200 was lit in all but 275 of its 307,200 pixels in the end's
unoptimised run and in every one in the other three; it is a moving
scene, and the image was the same. The level runs (420 s, 8 drawing
threads) reached map C at 267.8 and 196.9 s, 2,139 and 1,780 frames, and
the end's the next level at 414.6 s. The census: 38 threads in the runs
with the software drawing, 23 in the level runs, every one with the
runtime's alternate stack. The Windows runs: 30 s with samples, 1,684 and
1,798 frames, 16 of 17 and 15 of 15 requests answered; 60 s with the
game's data, 300 and 301 frames, 11 of 13 (one more came late) and 12 of
13 answered.

Round 343 (main 54e1c3cf8, no define): every list the same at its start
and end in each link, and the same as round 342's: 1,828, 1,824 and 339
objects; 184, 223 and 447 names undefined; 0 platform names; the one weak
override; both Windows images with no name missing (9,094,656 and
9,095,680 bytes). The runs end with 0 fix-up moves at 0 places, and
`--reach` lists 10 variables, 0 new and 0 gone.

New: a sample holds the run a third as long or less, and
`--sample-chains` says whose call chains are wanted ("How long a sample
holds the run", above); a run's folder may be named in another alphabet
("A folder named in another alphabet"); a relink with nothing to compile
takes 38 to 46 s where it took 110 to 124 ("And the Linux link's own
objects").

The longer runs went one after another under a load of 130 to 205: 409
and 380 frames in the start's 240 s data runs, 479 and 441 in the end's,
frame 200 every pixel lit in all four. Both level runs (420 s, 8 drawing
threads) reached map C, at 318.6 and 247.5 s, with 780 and 961 frames.
The end's took 83 samples and stood still for 1.85 s of its 420 in all.
The census: 38 threads in the runs with the software drawing, 23 in the
level runs, every one with the runtime's alternate stack. The Windows
runs: 30 s with samples, 1,593 and 1,671 frames, 13 of 15 and 15 of 16
requests answered; 60 s with the game's data, 213 and 242 frames, the
game time to 1,643 and 1,721 ticks, 12 of 13 answered in both.

Main moved during the round (dcff5eefc, with lane 12's round 298), so its
tree with this round's files over it was built and run in a scratch
folder: 1,828 objects and the same 184 names undefined, both Windows
images with no name missing (9,098,240 bytes each), and **0 fix-up moves
at 0 places** in a 30 s run, a 240 s data run (508 frames, frame 200
every pixel lit) and a level run (420 s, map C at 217.1 s, 1,593
frames); `--reach` 0 new and 0 gone of its 10. Round 340's four runs on
one kept folder were made again on it ("The Windows run's drives",
above).

Round 342 (main 54e1c3cf8, no define): every list the same at its start
and end in each link, and the same as round 341's: 1,828, 1,824 and 339
objects; 184, 223 and 447 names undefined; 0 platform names; the one weak
override; both Windows images with no name missing (9,094,656 and
9,095,680 bytes). The runs end with 0 fix-up moves at 0 places, and
`--reach` lists 10 variables, 0 new and 0 gone.

New: the program's debug information is in a file beside it, and it asks
for no executable stack ("The program's size and its start", above). The
program is 10,515,012 bytes unoptimised (12,916,932 before) and 6,574,996
with `--game-opt 2 --port-opt 3` (9,124,872 before).

The longer runs went one at a time, with the drawing library held to 4
threads (8 in the end's level run) and the machine's load between 146
and 224: 456 and 410 frames in the start's 240 s data runs, 459 and 496
in the end's, frame 200 every pixel lit in all four. The start's level
run, 260 s with 4 threads, made 381 frames and did not reach map C; the
end's, 420 s with 8, reached it at 227.5 s and the next level at 419.2
s, 2,295 frames. The census: 38 threads in the runs with the software
drawing, 23 in the end's level run, every one with the runtime's
alternate stack. The Windows runs: 30 s with samples, 879 and 1,590
frames, 10 of 11 and 15 of 16 requests answered; 60 s with the game's
data, 252 and 202 frames, the game time to 1,724 and 1,687 ticks, 12 of
13 and 11 of 13 answered.

Round 341 (main 54e1c3cf8, no define): every list the same at its start
and end in each link: 1,828, 1,824 and 339 objects; 184, 223 and 447
names undefined (GCC's two more than round 340's are `ceil` and `floor`,
which `port/graphics/graphics_raster.c` calls); 0 platform names; the one
weak override; both Windows images with no name missing (9,094,656 and
9,095,680 bytes). **The worktree's own runs end with 0 fix-up moves at 0
places**, at the start and at the end: the 30 s run, both 240 s data runs
and the level run. `--reach` lists 10 variables, 0 new and 0 gone, and
none of them is a fault any more: main answered the last one
(`actor_vector`, "Variables shorter than their use").

New: a watch list that grows while a run goes (`--watch-file`, above).
In the level run a `--sample-module` file wrote the play driver's watches
into the file as the run went: 304 are read from 20.1 s on, and 162 more,
the 32 actors' among them, from 212.2 s, the next sample after the one
that first read the level's game time; one the image lacks is named at
once, and the run goes on. A 60 s Windows run with the game's data
followed a file that grew the same way (2 more from 31.2 s). A list of
466 watches costs a sample about 2 ms (the test program), and the first
addition reads the image's names once, 0.1 s with the run going on.

The frames follow the machine's load: 1,298 and 1,261 in the start's data
runs and 1,728 in its level run (load 93 to 114, map C at 217.4 s), 622,
632 and 778 in the end's (load 176 to 180, map C at 207.1 s); frame 200
every pixel lit in all four data runs. The census: 38 threads, 72 in the
level runs, every one with the runtime's alternate stack. The Windows
runs: 30 s with samples, 1,756 and 1,697 frames, 15 of 16 and 15 of 17
requests answered; 60 s with the game's data, 366 and 266 frames, the
game time to 1,718 and 1,645 ticks, 12 of 13 requests answered at the
start and none of 3 at the end, whose answers came late ("The threads'
places at a Windows sample", above: a late answer keeps the requests
going since; the same run once more with that change, at a load of 160,
had 12 of 13 answered, all in time).

Round 340 (main 3e077b11d, no define): every list the same at its start
and end in each link, and the same as round 339's (1,828, 1,824 and 339
objects; 184, 223 and 445 names undefined; 0 platform names; the one weak
override), and both Windows images link with no name missing (9,055,232
and 9,055,744 bytes). What changed is the Windows run's drives
(`--port-root` and `--keep-run-files`: "The Windows run's drives", above):
a run that makes a profile on a folder of its own leaves 20 files there,
645 MB on disk, and a second one on that folder writes none of them but
the two save buffers every start makes.

**The SSE fix-up makes no move any more.** Lane 12's round 296 (its four
64-bit division helpers read each argument on its own) reached main during
the round, so main 0f6476fe8 with this round's files over it was built and
run in a scratch tree: the 30 s run, a 240 s data run of the unoptimised
build and one of the optimised, and a level run to map C (the level at
237.4 s) each end with `0 moves made unaligned in the run, at 0 places`,
where the same runs on 3e077b11d make 1,800, 1,320 to 3,572, 134 and 135
at `_aulldiv`. That tree's links: the same lists but for two host names
more in GCC's (`ceil` and `floor`, which `port/graphics/graphics_raster.c`
calls since lane 2's round 254; 447 names), both Windows images whole
(9,089,024 bytes each), the runs to their time limits, and 11 variables in
the known list of `--reach` ("Variables shorter than their use").

The frames follow the machine's load: 3,571 and 3,793 in the start's data
runs (load 30 to 34), 1,319 and 1,179 in the end's (load 79 to 84), 995
and 971 on the newer main (load 113 to 115); frame 200 every pixel lit in
all six. The census: 38 threads, 72 in the level runs, every one with the
runtime's alternate stack. The Windows runs: 30 s with samples, 1,800
frames, 15 of 15 requests answered; 60 s with the game's data, 630 frames,
the game time to 1,588 ticks, 12 of 12 answered.

Round 339 (main b16a1870b, no define): every list the same at its start
and end in each link (1,828, 1,824 and 339 objects; 184, 223 and 445
names undefined, each one more than round 338's: `pthread_getcpuclockid`,
a runtime name only `port/graphics/graphics_raster.c` names; 0 platform
names; the one weak override), and both Windows images link with no name
missing (9,055,232 and 9,055,744 bytes). The SSE fix-up still has one
place, `_aulldiv` (`port/compat/msvc_runtime.c`, one move a frame): 3,868
moves in a 240 s data run of the unoptimised build (3,867 frames; 5,038
and 5,036 at the round's start, under a lighter load), 134 in the
optimised one (3,607 frames) and 135 in a level run to map C (the level
at 232.3 s, 1,645 frames in 260 s). With a scratch form of that file
given by `--source`, its four 64-bit division helpers reading each
argument into a volatile local, the unoptimised data run and the level
run both end with **0 moves at 0 places** (the level at 217.3 s); the
form is lane 12's to take. The census: 38 threads (22 in round 338: the
software raster starts 32 helpers where it started 16), 72 in the level
run, every one with the runtime's alternate stack. The Windows runs: 30 s
with samples, 1,788 frames, 15 of 16 requests answered; 60 s with the
game's data, the game time to 1,720 ticks, 12 of 13 answered (in each
the last request is made as the time limit ends the run), 379 frames
under a load of about 80 where the start's run made 686 under about 15.
New this round: `--sample-module` (a 60 s data run sampled every 5 s
calls the file's begin, its sample 11 times with the game time from 75
to 1,588 ticks, and its end; no call raises), the window's state file
and key map file among the Windows path settings, and `--source`'s
`-iquote`.

Round 338 (main 6401fe65d, no define): every list the same at its start
and end in each link (1,828, 1,824 and 339 objects; 183, 222 and 444
names undefined; 0 platform names; the one weak override), and both
Windows images link with no name missing. What changed is the port
runtime's SSE fix-up count, now said at a run's end (start.cpp): with
this round's `game_runtime.c` ("The arguments themselves stay on the
game's stack") a 240 s data run of the unoptimised build makes **4,472
fix-up moves at one place**, `_aulldiv` (`port/compat/msvc_runtime.c`'s,
one a frame: 4,471 frames), where its start passed 1,000,000 at four
places (`atan2`, `pow`, `fmod` and `_aulldiv`; the same objects with round
337's file given by `--source`: 2,675,966 moves, about 626 a frame); the
optimised data run makes 135, and a level run to map C (lane 3's menu
script, the Vulkan backend, `--game-opt 2 --port-opt 3`, the player's
executable read in place; the level at 186.9 s, 4,416 frames in 260 s)
134, where round 337's passed 1,000,000 at four places. Frames: 4,471
and 4,401 in the data runs (4,320 and 4,287 at the start), 1,794 in the
30 s run; the census the same (22 threads; 72 in the level run, every one
with the runtime's alternate stack). The Windows runs: 30 s with samples,
1,800 frames, 15 of 16 requests answered; 60 s with the game's data, 663
frames, the game time to 1,589 ticks, 12 of 12 answered.

Main has every port lane's layer (lane 12's compiler layer and probe,
lane 4's system services, graphics device and runtime, lane B's sound
device and library calls, lane 14's networking, online and voice), and
since port PR 2143 (`min` and `max` in `port/compat/msvc.h`) every game
file compiles with the port's compiler again, with no define: no fix
root is needed for a run without data; with the data and a scripted
gamepad the run reaches the first level's first physics step and, with
stops 8 and 9 answered (stop 8 by `--stand-in g_484b38` until round 331,
by the game's own record on main since batch 672; stop 9 in a scratch
root, or with the physics library's start-up values from the player's
executable), the second level (above). Round 337 measured the rows marked (337) at
its start and end, on main 1af50723c with no define. Lane 12's round 293
is on main now (9ddb76b50), so both Windows images link with **no name
missing** again (9,017,856 and 9,018,368 bytes), and the Windows runs
round 336 made in a scratch tree run from the worktree: a 30 s run with
samples (16 requests, 15 answered: the last is made as the time limit
ends the run), the scratch crash (exit 3 at 8.4 s, 26 threads listed,
the crashed one first) and a 60 s run with the game's data (599 frames at
the start, 665 and 671 at the ends; the game time to 1,592 ticks; 12 of
12 requests answered; the image round 336 saw fault 0.3 s in runs to its
time limit). The map file beside each image keeps its two lists (24,061
public names and 5,563 static ones in the first image's), which lane
14's port/online menu runs read. Between its start and end each link has
one runtime name more, `sigismember`, named only by
`port/link/thread_start.c` (which fault signals a thread was started with
blocked: "Every thread counted" above). The 30 s run of the port's
compiler now starts 22 threads of the port's code where round 336's
started 5 (main's merge; 1,794 frames at the start, 1,799 at the end),
and the census reads 22 threads at its time limit: the main thread and
21 of the port's code, each with the runtime's alternate stack, none
started past the image's thread start; the data runs the same (4,331 and
4,315 frames in 240 s at the end against 3,510 and 3,668 at the start, a
load of 14 to 16 at both; frame 200 every pixel lit in all four). A
level run (lane 3's menu script, the Vulkan backend, `--game-opt 2
--port-opt 3`, the player's executable read in place; the first level at
187 s, the time limit at 260 s, 4,095 frames): 72 threads at the time
limit, the main thread, 5 of the port's code and 66 of the host's
libraries, every one with the runtime's alternate stack, 65 of the 66
started with a bus error's, an illegal instruction's and an arithmetic
fault's signals blocked and let in at their beginning, none started past
the image's thread start. Round 336 measured the rows
marked (336) at its start and end, on main 67510c3d2 with no define:
against round 335's end no object and no undefined name moved in any
link at its start, but both Windows images had 2 names missing
(`_tls_index` and `_tls_array`, named by `port/graphics/graphics_pixel.c`:
since lane 2's round 248 the software pixel stage keeps two values in
variables each thread has its own copy of, and main's Windows start-up
defines nothing such a variable needs; lane 12's round 293, not on main,
does, and a scratch tree with its files links both images with no name
missing). It is more than a count: main's Windows image run with the
game's data faults 0.3 s in, after one frame, at the software pixel
stage's first read of such a variable (`_port_pixel_fog_word+0x5`,
reading 0xffffffff), where the scratch tree's runs on (630 frames in
60 s); a run with no data draws nothing through that stage and goes its
30 s on either. Between its start and end each link has one runtime name
fewer, `pthread_create`, which `port/link/thread_start.c` now defines
("A host library's own threads", above; it is `shadows.tsv`'s one row).
Every thread started in the runs had the runtime's alternate stack: 5 of
5 of the port's own in the 30 s run, 22 of 22 in each data run (the
software pixel stage: no thread of a host library), and in a level run
(lane 3's menu script, the Vulkan backend, `--game-opt 2 --port-opt 3`,
the player's executable read in place; the first level at 187 s, the
time limit at 260 s, 4,259 frames) 6 of 6 of the port's own and 66 of 66
that the host's libraries started inside themselves. The two data runs
(240 s) presented 3,456 and 3,527 frames at the start and 3,414 and
3,513 at the end (a load of 1 to 16; round 335's 956 to 1,074 were
measured at a load of 45 to 65 and before lane 2's rounds 248 and 249),
frame 200 written in each. Round 335 measured the rows
marked (335) at its start and end, on main 9b5ff3222 with no define:
against round 334's end nothing moved at its start (main's changes since
were game files that moved no link); between its start and end each link
has one runtime name more, `sigdelset`, named only by
`port/link/time_limit.c` (its thread lets its own faults' signals in), and
the wrap's `__real_pthread_create` counts as `pthread_create`, there
already ("Every thread the port's code starts", above). Every thread the
port's code started had the runtime's alternate stack: 5 of 5 in the 30 s
run, 20 of 20 in each data run, and 6 of 6 in a level run (lane 3's menu
script, the Vulkan backend, `--game-opt 2 --port-opt 3`, the player's
executable read in place; the first level at 192 s, the time limit at
260 s). The two data runs (240 s) presented 1,074 and 1,022 frames at the
start and 956 and 1,057 at the end (a load of 45 to 65), frame 200
written in each. Round 334 measured the rows
marked (334) at its start and end, on main 9b70049ee with no define:
against round 333's end each link has 8 more runtime names, all named
only by the port's own code (lane 12's round 290, the threads'
alternate signal stacks: `sigaltstack`, `pthread_getattr_np`,
`pthread_attr_getstack`, `pthread_key_create`, `pthread_getspecific`,
`pthread_setspecific`, `getauxval`, and `pthread_atfork`, which the C
library's static part supplies, as a helper), and nothing moved between
its start and end. The two data runs (240 s) presented 733 and 718 frames
at the start (a load near 90) and 1,026 and 1,131 at the end (a load near
40; the optimised one now with a frame pointer in every function), frame
200 written in each. Level runs with a stack limit (`--stack-limit`,
152 KB with `setarch -R`) ended at a stack overflow at the first level's
start with the whole report ("A stack overflow", above), and a level run with `--script-body
all` named each of the 167 bodies it wrote (2 scripts in the menus'
scenario, 165 in the first level's). Round 333 measured the rows
marked (333) at its start and end, on main 5139bea05 with no define,
with round 331's changes (its session was cut before its report) and
round 332's (left in scratch copies; round 333 took them over) in place
from the start: no object and no undefined name moved in any link
between them (against round 332's start each link has one runtime name
in, `__prctl_time64`, and one out, `signal`, both named only by the
port's own code). The weak data a strong definition overrides went from
2 to 1 in the clang links and from 1 to 0 in GCC's: port/graphics' weak
fallback function `port_raster_finish` is no longer read as data
(`duplicates.tsv`, above). The two data runs (240 s, a load near 25)
presented 1,091 and 1,106 frames at the start and 1,163 and 1,179 at
the end, frame 200 written in each. The End's plain Windows run of
150 s (the game's data, no player's executable) presented 664 frames
and wrote every thread's place at its time limit (lane 12's start-up
on main: 21 `thread` rows, the main thread's reaching the graphics
layer's draw path), and its 87,048-character standard error got the
`log` `cut` row. Ctrl+C to the End's data image, run straight from a
script, ended it through `exit` at 60 s (the sound device's wave output
closed) and then by the interrupt itself. The first level and the second
were reached with this round's files and the stand-in left out ("Where
the game source answers it itself", above). Round 330 measured the rows
marked (330) at its start and end, on main 192cb4391 (unmoved since round
329) with no define: no object and no undefined name moved in any link,
and the Linux links are the same. Between them the Windows build's port C
files went to SSE2 arithmetic ("The port's C files in SSE2", below): 66
of its 66 port C objects are built with `-msse2 -mfpmath=sse` (at the
Start 52 had SSE2 through the probe's `-msse2`, and the runtime's 13
files and the compiler layer's were x87), and the two images now differ
in size (8,902,656 bytes with msvcrt, 8,903,680 with ucrtbase; 8,903,168
each before). The End's three Windows runs of 150 s, started together
(the game's data, the player's executable, `--sample 5`, three watches,
`--script-body all`, under a load near 200): the plain start 264 frames,
34,378 draws, the work call first at 5.57 s and 126 calls; the desktop
start 256 frames, 31,510 draws, 9.74 s and 121 calls; the plain start
with `--host-fp folder` (the runtime x87, as before) 277 frames, 37,809
draws, 4.44 s and 141 calls; all three `ended` `time limit`, with the
menus' 2 scripts' bodies and the main thread's place. With one run of
each no speed difference is claimed (round 329's two runs started
together drew 335 and 355 frames): the files the change touches are the
runtime's and the compiler layer's, not the pixel stage, whose Windows
build had SSE2 already. Round 329 measured the rows
marked (329) at its start and end, on main 192cb4391 with no define: no
object and no undefined name moved in any link between them. Against
round 328's End the port's compiler's link and GCC's each lack one
runtime name fewer (`floorf`: a port file on main stopped calling it).
The run machinery gained `--script-body` (the scenario's scripts by
index, in both runs) and the threads' places at the Windows time limit
("The threads' places at the Windows time limit", above). The End's two
Windows runs of 150 s (the game's data, the player's executable,
`--sample 5`, three watches and `--script-body all`, under a load of
about 130): the plain start 335 frames, 55,233 draws, the work call
first at 3.74 s and 201 calls; the desktop start 355 frames, 60,312
draws, first at 6.26 s and 217 calls; both `ended` `time limit`, with the
menus' 2 scripts' bodies and the main thread's place (main's start-up
writes the main thread's line only). A port/play run into the second
level (560 s) read every script of maps A, C and D: 2, 165 and 77.
Round 328 measured the rows
marked (328) at its start and end, on main e9b6fc59e with no define: no
object moved in any link. Between them the port's own C files went to
SSE2 arithmetic on Linux ("The port's C files in SSE2", below), so 53
more of the 68 port C objects are built with `-msse2 -mfpmath=sse` (68 of
68; port/graphics' 15 had them already) and each link lacks two runtime
names fewer (`fmax` and `fmin`, which SSE2 does inline). The Windows run
writes `windows/run.log` with plain headings again; its run folder keeps
the streams whole. The End's two Windows runs of 150 s (the game's data,
the player's executable, `--sample 5` and three watches, under a load of
about 75): the plain start 348 frames, 57,804 draws, the work call first
at 3.86 s and 211 calls; the desktop start 350 frames, 58,362 draws,
first at 4.70 s and 214 calls; both `ended` `time limit`, with the two
script threads and the three watches. Round 327 measured the rows
marked (327) at its start and end, on main d1a907ff1 (with the
coordinator's port pull request #2163) and no define: no object and no
undefined name moved in any link between its start and end, and the five
Linux run images were byte for byte the same. Against round 326 each link
has one runtime name fewer (`fgetc`: a port file on main stopped calling
it). The loader (`port/library/startup.c`) now reads with `pread` in both
builds; its Linux object's code is the same. The Windows run takes
`--sample` and `--watch` (above). The End's
two Windows runs of 150 s with the game's data, the player's executable
and `--sample 5` with three watches, under a load of about 140: the plain
start 232 frames, 27,144 draws, the work call first at 4.50 s and 97
calls, the game time 11 to 4,249 ticks; the desktop start 239 frames,
26,508 draws, the work call first at 5.95 s and 105 calls, the game time
12 to 4,268 ticks; both `ended` `time limit`, both with the two script
threads and the three watches. Round 326 measured the rows
marked (326) at its start and end, on main 459a2b6e7 with no define: no
object and no undefined name moved in any link, and the Linux run images
were byte for byte the same at the start and the end. The Windows images
now hold the counting entry in front of the game's sound work call (their
sizes did not change), and the Windows run (`--windows-run`) reads what
it reached while it goes ("The game's sound work call on Windows",
above). The End's two Windows runs of 150 s with the game's data and the
player's executable, under a load of about 140: the plain start 149
frames, 3,669 draws, the work call first at 36.28 s and 16 calls; the
desktop start 152 frames, 4,298 draws, first at 38.98 s and 19 calls;
both `ended` `time limit`. Round 325 measured the rows
marked (325) at its start and end, on main 5ada79565 with no define: no
object and no undefined name moved in any link (the port's compiler 177,
clang linux 215, GCC 438). The port's compiler's run image has one object
more, the counting entry in front of the game's sound work call
(`work-call/`), and a data run's progress line now says when the game
first called it (the End's runs: 7.15 s and 100 calls in 240 s
unoptimised, 5.05 s and 118 with `--game-opt 2`). With main's answer to
`function_16eff0` (batch 666) the optimised build ran past the first
level's load, where round 316's optimised run had stopped. That run had
`--game-opt 2`, `--port-opt 3`, Vulkan, the player's executable for the
loader, `--stand-in g_484b38` and lane 3's tutorial script. It went
through the first level from 237.5 s and into the second from 449.7 s
(the game time started again each time). It walked there, and the
player's unit's place, one index watch, changed 47 times. It reached its
1,000 s limit with no fault: 5,159 frames, 300,201 draws.
Round 324 measured the rows
marked (324) at its start and end, on main c9db9c772 with no define.
Main's new start-up loader file (`port/library/startup.c`) brought 3
host C library names to every link (`fstat64`, `openat64` and
`pread64`, which the host's library resolves) and, in the two
Linux-named links, 7 names more at the start: the physics library's
globals the file names by their Microsoft names, grouped "other
signature" and given zero-filled stand-ins in the run image. At the
end the bridge gives those the game's names ("The game's globals the
port names", above), so clang linux lacks 215 where it lacked 222 and
GCC 438 where it lacked 445, with no stand-in global in clang's; and
the Windows step, which failed on that file at the start (it had no
Windows form), links both images with no file left out. Round 323
measured the rows
marked (323) at its start and end, on main cbd799bc6 with no define: the
port's compiler and clang linux count as in round 322, and GCC's link
lacks one name fewer at the end (435: its `platform` group is empty,
since the bridge gives `operator delete`'s Microsoft name the game's
function, "The other way round" above). Round 322 measured the rows
marked (322) at its start and end, on main 1405fa302 (unchanged since
round 321) with no define: every count as round 321's; at the end with
this round's link.py, `--reuse` from a copy of the end's tag kept all
1,828 game objects and, with `--windows`, all 1,941 Windows objects (the
Windows step 9 s against 27 s), and Ctrl+C 20 s into a run ended it
through `exit` with 5 and link.py with 130. Round 321 measured the rows
marked (321) at its start, on main 1405fa302 with no define: the port's
compiler and clang linux as round 320; GCC one name each way (main moved
the Havok allocator `g_4798b0` from `src/unknown_2d6fc0.cpp`, which GCC
compiles, to `src/unknown_146a20.cpp`, which it cannot read). Round 320
measured the rows marked (320) at its start and end on main as it is,
with no define: the
port's compiler builds 1,828 objects and lacks 174 names, none of them
named by a game object; that is round 319's 170 with the define and 4
host C library names more (`kill`, `pthread_self`, `sigaddset`,
`signal`), which only the new `port/window/` files call and the host's
C library resolves; clang linux and GCC lack the same 4 more. From
round 318's start to round 319's end main's `src/unknown_01cf50.cpp`
needed `min`, which the port's headers lacked then, and those rounds
measured with `--define 'min(a,b)=(((a) < (b)) ? (a) : (b))'` (the rows
"with the define"). Round 319 measured the rows marked
(319) at its end (at its start every row was round 318's): every link lacks 3
runtime names more (`pthread_setname_np`, `pthread_sigmask`,
`sigfillset`), named only by `port/link/time_limit.c` ("The time limit's
end", above), which the host's C library resolves; a timed run of the
port's compiler now ends through `exit` with status 5 and its exit-time
functions; and GCC's link builds its game objects with `GCC_OBJECT_FLAGS`
("GCC's objects (round 319)", above): it lacks 432 names where it lacked
436, and its game objects name 248 where they named 256, none of them a
host library function (with the probe's command, `--gcc-probe-flags`, it
lacks 439: round 318's 436 and time_limit.c's 3). Round 318 measured the rows marked
(318) at its start and end, those of the port's compiler and clang linux
with that define: the port's compiler and its optimised build are round
317's, and their game objects name none of their undefined names;
clang linux's game objects name 30 of its 205 where they named 41 of 204
("A Linux-named link's own names", above: the 11 functions have
definitions of the port's own; the plain `_Znwj` and `_Znaj` are gone and
the host's two nothrow forms and its `std::nothrow` object are new, named
by that file); GCC's link lacks 6 host names more, which only that file
names, and its game objects name 3 fewer. Round 317 measured the rows marked (317)
at its start and end: the same as round 316's, but for GCC's link, which
lacks 2 runtime names more (`strcat`, `strncat`), named only by lane 12's
`port/compat/msvc_runtime.c` (new on main), which the host's C library
resolves. Round 316 measured the rows marked (316)
at its start and end: the port's compiler leaves 167 names undefined, 8
more than round 314's 159, and the game's objects name none of them (18
before round 315). The 8 are host C library calls of port code that is
new on main and of the print and scan definitions in
`port/link/game_runtime.c` (`process_vm_readv`, `sigaction`, `getpid` and
`vfprintf` among them). Round 314 measured the rows marked (314)
at its start and end: port/link/game_runtime.c gives the 27 C runtime
functions the game calls in its data runs definitions of the port's own
("The game's C runtime calls", above), so the port compiler's game objects
named 18 of its 159 undefined names where they had named 45; GCC's link lacks 4
runtime names more (`atan`, `atan2`, `fmod`, `log`), which only that file
names there, since the game files that call them are among those GCC
cannot read; clang linux is unchanged. Round 313 measured the rows marked (313)
at its start and end: the bridge of members, data and tables and the
replaced tables ("Linux names (the bridge)" above) take the last 5 names
off the clang linux link's "other signature" and 1 off GCC's; GCC
also lacks one "not compiled" name fewer since the last merge of main; the
port's own compiler is unchanged. Round 312 measured its rows
(312) at its start and end: one more game file on main
(`src/unknown_3724b0.cpp`, which every compiler builds), two more runtime
names in the port's link (`memchr`, `strndup`, host C library calls the
host links resolve), and in the Linux-named links the bridge ("Linux
names (the bridge)" above): the start's counts are the rows with
`--no-linux-names`, the same as round 311's with the new file. Round 311
measured the rows it marked at its start and end: rounds 307 to 310's counts with one more game
file in each (`src/view_limits.cpp`, new on main, which every compiler
builds), and the clang linux link's two strong duplicates gone with the
declaration questions (answered on main, below). Rounds 307 to 310's were
round 306's with one more runtime name in each, `fputc`, which main's
Vulkan backend (`port/graphics/graphics_vulkan.c`) calls. The others are round 302's, and
each would now count 13 more runtime names, all host C library calls the
host links resolve: `fputc`, and since round 303 those of `port/link/pad.c` (`clock_gettime`,
`nanosleep`, `pthread_detach`, `qsort`, `strtod`, `strtok_r`), and since
round 304 those of main's drawing threads (`port/graphics/graphics_raster.c`:
`fegetenv`, `fesetenv`, `pthread_cond_signal`, and `strtol` under the C
library's newer name) and its scripted gamepad file
(`port/runtime/gamepad_script.c`: `fgetc`, `strerror`; GCC also `fgets`).

| Tree, compiler | Objects | Undefined | not compiled | other signature | not emitted | no source | platform | runtime | helper | Duplicates (strong; weak a strong overrides) | The run (`--run`) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| main, clang msvc-elf (the port's compiler), no define (337), Start and End | 1,828 | 182 and 183 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 173 and 174 | 9 | 0; 1 | the frame loop (1,794 and 1,799 frames in 30 s; `ended` time limit; 22 threads at the time limit, each with the runtime's alternate stack, none past the image's thread start); with the game's data the title screen (3,510 and 4,331 frames in 240 s, `--game-opt 2` 3,668 and 4,315; frame 200 every pixel lit in all four); both Windows images link with no name missing (9,017,856 and 9,018,368 bytes); the Windows data run (60 s) runs to its time limit; a level run's 72 threads all with the stack, 65 of them let their fault signals in |
| clang linux and GCC (337), Start and End | 1,824 and 339 | 221 and 443 at the Start, 222 and 444 at the End | 28 and 247 | 0 | 0 | 0 and 1 | 0 | 183 and 185, then 184 and 186 | 10 | 0; 1 and 0 | as in round 330 |
| main, clang msvc-elf (the port's compiler), no define (336), Start and End | 1,828 | 183 and 182 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 174 and 173 | 9 | 0; 1 | the frame loop (1,800 and 1,798 frames in 30 s; `ended` time limit; 5 threads of the port's code, each with the runtime's alternate stack, none of a host library); with the game's data the title screen (3,456 and 3,414 frames in 240 s, `--game-opt 2` 3,527 and 3,513; frame 200 every pixel lit in all four; 22 of 22 threads); both Windows images link with 2 names missing (9,006,080 and 9,007,104 bytes: the two names a per-thread variable needs, which lane 12's round 293 defines) |
| clang linux and GCC (336), Start and End | 1,824 and 339 | 222 and 444 at the Start, 221 and 443 at the End | 28 and 247 | 0 | 0 | 0 and 1 | 0 | 184 and 186, then 183 and 185 | 10 | 0; 1 and 0 | as in round 330 |
| main, clang msvc-elf (the port's compiler), no define (335), Start and End | 1,828 | 182 and 183 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 173 and 174 | 9 | 0; 1 | the frame loop (1,799 and 1,797 frames in 30 s; `ended` time limit; 5 threads of the port's code at the End, each with the runtime's alternate stack); with the game's data the title screen (1,074 and 956 frames in 240 s, `--game-opt 2` 1,022 and 1,057; frame 200 every pixel lit in all four; 20 of 20 threads at the End); both Windows images link with no name missing (8,978,944 and 8,979,456 bytes) |
| clang linux and GCC (335), Start and End | 1,824 and 339 | 221 and 443 at the Start, 222 and 444 at the End | 28 and 247 | 0 | 0 | 0 and 1 | 0 | 183 and 185, then 184 and 186 | 10 | 0; 1 and 0 | as in round 330 |
| main, clang msvc-elf (the port's compiler), no define (334), Start and End | 1,828 | 182 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 173 | 9 | 0; 1 | the frame loop (1,793 and 1,795 frames in 30 s; `ended` time limit); with the game's data the title screen (733 and 1,026 frames in 240 s, `--game-opt 2` 718 and 1,131; frame 200 every pixel lit in all four); both Windows images link with no name missing (8,978,944 and 8,979,456 bytes) |
| clang linux and GCC (334), Start and End | 1,824 and 339 | 221 and 443 | 28 and 247 | 0 | 0 | 0 and 1 | 0 | 183 and 185 | 10 | 0; 1 and 0 | as in round 330 |
| main, clang msvc-elf (the port's compiler), no define (333), Start and End | 1,828 | 174 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 166 | 8 | 0; 2 at the Start, 1 at the End (a weak fallback function no longer read as data) | the frame loop (1,797 and 1,798 frames in 30 s; `ended` time limit); with the game's data the title screen (1,091 and 1,163 frames in 240 s, `--game-opt 2` 1,106 and 1,179, at a load near 25; frame 200 every pixel lit in all four); both Windows images link with no name missing (8,966,656 and 8,967,168 bytes) |
| clang linux and GCC (333), Start and End | 1,824 and 339 | 213 and 435 | 28 and 247 | 0 | 0 | 0 and 1 | 0 | 176 and 178 | 9 | 0; 2 and 1 at the Start, 1 and 0 at the End | as in round 330 |
| main, clang msvc-elf (the port's compiler), no define (330), Start and End | 1,828 | 173 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 165 | 8 | 0; 1 | the frame loop (1,796 and 1,793 frames in 30 s; `ended` time limit); with the game's data the title screen (326 and 326 frames in 240 s, `--game-opt 2` 352 and 276, at a load of 35 to 220; frame 200 every pixel lit in all four); both Windows images link with no name missing (8,903,168 bytes each at the Start; at the End, the port's C files in SSE2, 8,902,656 and 8,903,680) |
| clang linux and GCC (330), Start and End | 1,824 and 339 | 212 and 434 | 28 and 247 | 0 | 0 | 0 and 1 | 0 | 175 and 177 | 9 | 0; 1 and 0; 0 | as in round 329 |
| main, clang msvc-elf (the port's compiler), no define (329), Start and End | 1,828 | 173 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 165 (`floorf` gone with main's merge) | 8 | 0; 1 | the frame loop (1,782 and 1,772 frames in 30 s; `ended` time limit); with the game's data the title screen (357 and 440 frames in 240 s, `--game-opt 2` 355 and 427, at a load of 100 to 160; frame 200 every pixel lit in all four); both Windows images link with no name missing (8,903,168 bytes each) |
| clang linux and GCC (329), Start and End | 1,824 and 339 | 212 and 434 | 28 and 247 | 0 | 0 | 0 and 1 | 0 | 175 and 177 | 9 | 0; 1 and 0; 0 | as in round 328 |
| main, clang msvc-elf (the port's compiler), no define, the port's C files in SSE2 (328), End | 1,828 | 174 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 166 (`fmax` and `fmin` gone: SSE2 does them inline) | 8 | 0; 1 | the frame loop (1,789 frames in 30 s; `ended` time limit); with the game's data the title screen (400 frames in 240 s, `--game-opt 2` 556, at a load of 65 to 110; frame 200 every pixel lit in both); both Windows images link with no name missing (8,897,536 and 8,898,560 bytes, the same: round 328 changed the Linux build only; the Windows build's runtime, start-up and compiler layer stayed x87 until round 330) |
| the same at the Start, the port's C files x87 but port/graphics' (328) | 1,828 | 176 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 168 | 8 | 0; 1 | as round 327's End; the data runs 332 and 290 frames at a load near 150, frame 200 every pixel lit |
| clang linux and GCC (328), End; at the Start | 1,824 and 339 | 212 and 435; 214 and 437 | 28 and 247 | 0 | 0 | 0 and 1 | 0 | 175 and 178; 177 and 180 | 9 | 0; 1 and 0; 0 | as in round 327 |
| main, clang msvc-elf (the port's compiler), no define (327) | 1,828 | 176 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 168 | 8 | 0; 1 | the frame loop (1,795 and 1,780 frames in 30 s; `ended` time limit); with the game's data the title screen (Start 469 frames, End 320 at a load near 150; `--game-opt 2` 330 and 358; frame 200 every pixel lit in all four; the same images at the start and end); both Windows images link with no name missing (8,897,536 and 8,898,560 bytes); the Windows data runs with samples above |
| clang linux and GCC (327) | 1,824 and 339 | 214 and 437 | 28 and 247 | 0 | 0 | 0 and 1 | 0 | 177 and 180 | 9 | 0; 1 and 0; 0 | as in round 326 |
| main, clang msvc-elf (the port's compiler), no define (326) | 1,828 | 177 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 169 | 8 | 0; 1 | the frame loop (1,797 and 1,786 frames in 30 s; `ended` time limit); with the game's data the title screen (Start 429 frames, frame 200 every pixel lit, the work call first at 2.92 s; End 234 frames at a load near 160, frame 200 at 155.9 s with 99.9% lit, the same image; `--game-opt 2` 260 and 220 frames, every pixel lit); both Windows images link with no name missing, with the work call's counter; the Windows data runs above |
| clang linux and GCC (326) | 1,824 and 339 | 215 and 438 | 28 and 247 | 0 | 0 | 0 and 1 | 0 | 178 and 181 | 9 | 0; 1 and 0; 0 | as in round 325 |
| main, clang msvc-elf (the port's compiler), no define (325) | 1,828 | 177 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 169 | 8 | 0; 1 | the frame loop (1,793 and 1,777 frames in 30 s; run.txt's `ended` row: time limit); with the game's data the title screen (frame 200 every pixel lit in all four runs of 240 s; Start 268 frames, and 235 with `--game-opt 2`; End 234 and 253, the game's first sound work call at 7.15 s and 5.05 s); the optimised walking run above; both Windows images link with no file left out and no name missing |
| clang linux and GCC (325) | 1,824 and 339 | 215 and 438 | 28 and 247 | 0 | 0 | 0 and 1 | 0 | 178 and 181 | 9 | 0; 1 and 0; 0 | as in round 324 (`ended`: missing function, at `window_manager_has_listed_dialog` and at `function_12190`) |
| main, clang msvc-elf (the port's compiler), no define (324) | 1,828 | 177 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 169 | 8 | 0; 1 | the frame loop (1,793 and 1,787 frames in 30 s); with the game's data the title screen (frame 200 every pixel lit in all four runs of 240 s; Start, under a load near 100: 311 frames, and 293 with `--game-opt 2`; End, under a load near 125: 252 and 278); a timed run ends through `exit`, status 5; the Windows step failed at the Start on `port/library/startup.c` (exit 3, no image) and at the End links both images with no file left out and no name missing; the msvcrt image runs under Wine to its time limit, on Wine's desktop and on one with no display driver, and prints the loader's one line |
| main, clang linux, with the bridge, no define (324), End | 1,824 | 215 (30 named by game objects) | 28 | 0 | 0 | 0 | 0 | 178 | 9 | 0; 1 | stops 0.7 s in at `window_manager_has_listed_dialog` (stop 2; off the list since round 320); no missing global given a stand-in |
| the same at the Start (324) | 1,824 | 222 (30 named by game objects) | 28 | 7 (the loader's globals, named only by the port's own code) | 0 | 0 | 0 | 178 | 9 | 0; 1 | the same stop; 7 missing globals given zero-filled stand-ins |
| main, GCC, `GCC_OBJECT_FLAGS`, with the bridge (324), End | 339 | 438 (248 named by game objects) | 247 | 0 | 0 | 1 | 0 | 181 | 9 | 0; 0 | stops at `function_12190` (main+0x39) |
| the same at the Start (324) | 339 | 445 (248 named by game objects) | 247 | 7 (the loader's globals) | 0 | 1 | 0 | 181 | 9 | 0; 0 | the same |
| main, clang msvc-elf (the port's compiler), no define (323) | 1,828 | 174 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 166 | 8 | 0; 1 | the frame loop (1,796 and 1,786 frames in 30 s); with the game's data the title screen (Start, 240 s under a load near 108: 211 and 204 frames, frame 200 every pixel lit; End, 240 s under a load near 137: 194 and 189 frames, frame 200 not reached; again with `--run 300`: 207 and 204 frames, frame 200 every pixel lit); a timed or interrupted run ends through `exit`, status 5; both Windows images link with no name missing, and the msvcrt image runs under Wine to its time limit, on Wine's desktop and on one with no display driver |
| main, clang linux, with the bridge, no define (323) | 1,824 | 212 (30 named by game objects) | 28 | 0 | 0 | 0 | 0 | 175 | 9 | 0; 1 | stops 0.7 s in at `window_manager_has_listed_dialog` (stop 2; off the list since round 320) |
| main, GCC, `GCC_OBJECT_FLAGS`, with the bridge (323) | 339 | 435 (248 named by game objects) | 247 | 0 | 0 | 1 | 0 (round 322's one, `operator delete`'s Microsoft name, is bridged to the game's function) | 178 | 9 | 0; 0 | stops at `function_12190` (main+0x39) |
| main, clang msvc-elf (the port's compiler), no define (322) | 1,828 | 174 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 166 | 8 | 0; 1 | the frame loop (1,784 and 1,793 frames in 30 s); with the game's data the title screen (frame 200 written in each run, 204 to 213 frames in 240 s under a load of 74 to 122; every pixel lit but in the End's optimised run, 99.9%: the title scene at frame 200 moves with the game's time); a timed run, and since round 322 an interrupted one, ends through `exit`, status 5; both Windows images link with no name missing, and the msvcrt image runs under Wine to its time limit, on Wine's desktop and on one with no display driver |
| main, clang linux, with the bridge, no define (322) | 1,824 | 212 (30 named by game objects) | 28 | 0 | 0 | 0 | 0 | 175 | 9 | 0; 1 | stops 0.7 s in at `window_manager_has_listed_dialog` (stop 2; off the list since round 320) |
| main, GCC, `GCC_OBJECT_FLAGS`, with the bridge (322) | 339 | 436 (248 named by game objects) | 247 | 0 | 0 | 1 | 1 (`operator delete`, named only by the port's own code: item 10 of "What the link needs next") | 178 | 9 | 0; 0 | stops at `function_12190` (main+0x39) |
| main, clang msvc-elf (the port's compiler), no define (321) | 1,828 | 174 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 166 | 8 | 0; 1 | the frame loop; with the game's data the title screen (frame 200 every pixel lit, 255 and 265 frames in 240 s at the Start, `--game-opt 2` and unoptimised); a timed run ends through `exit`, status 5; both Windows images link with no name missing, and the msvcrt image runs under Wine on a desktop with no display driver (`--windows-desktop`) to its time limit |
| main, clang linux, with the bridge, no define (321) | 1,824 | 212 (30 named by game objects) | 28 | 0 | 0 | 0 | 0 | 175 | 9 | 0; 1 | stops 0.7 s in at `window_manager_has_listed_dialog` (stop 2; off the list since round 320) |
| main, GCC, `GCC_OBJECT_FLAGS`, with the bridge (321) | 339 | 436 (248 named by game objects) | 247 | 0 | 0 | 1 | 1 (`operator delete`, named only by the port's own code: item 10 of "What the link needs next") | 178 | 9 | 0; 0 | stops at `function_12190` (main+0x39); against round 320, main moved `g_4798b0`'s definition into a file GCC cannot read (one not-compiled name more) and `__dso_handle` left the game objects (one helper less) |
| main, clang msvc-elf (the port's compiler), no define (320) | 1,828 | 174 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 166 | 8 | 0; 1 | the frame loop; with the game's data the title screen (frame 200 every pixel lit, 244 to 247 frames in 180 s at the Start, unoptimised and `--game-opt 2`; at the End, under a load near 100, 236 and 238 in 240 s); a timed run ends through `exit`, status 5; both Windows images link with no name missing |
| main, clang linux, with the bridge, no define (320) | 1,824 | 212 (30 named by game objects) | 28 | 0 | 0 | 0 | 0 | 175 | 9 | 0; 1 | stops 0.7 s in at `window_manager_has_listed_dialog` (stop 2; off the list since round 320) |
| main, GCC, `GCC_OBJECT_FLAGS`, with the bridge (320) | 339 | 436 (248 named by game objects) | 246 | 0 | 0 | 1 | 1 (`operator delete`, named only by the port's own code: item 10 of "What the link needs next") | 178 | 10 | 0; 0 | stops at `function_12190` (not compiled) |
| main, clang msvc-elf (the port's compiler) (319) | 1,827 | 305 (134 named by game objects) | 135 | 0 | 0 | 0 | 0 | 162 | 8 | 0; 1 | stops before the game's main, at `s_shader_cache::s_shader_cache` (item 0 of "What the link needs next") |
| the same with the define of `min` (319) | 1,828 | 170 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 162 | 8 | 0; 1 | the frame loop; with the game's data the title screen; a timed run ends through `exit`, status 5, with the exit-time functions |
| main, clang msvc-elf (the port's compiler) (318) | 1,827 | 302 (134 named by game objects) | 135 | 0 | 0 | 0 | 0 | 159 | 8 | 0; 1 | stops before the game's main, at `s_shader_cache::s_shader_cache` (`src/unknown_01cf50.cpp` does not compile: item 0 of "What the link needs next") |
| the same with the define of `min` (318) | 1,828 | 167 (none named by game objects) | 0 | 0 | 0 | 0 | 0 | 159 | 8 | 0; 1 | the frame loop, 60 frames a second; with the game's data the title screen at 120 s; with the menu presses, Vulkan, `--port-opt 3` and `--stand-in g_484b38`, stop 9 in the first level's first physics step (round 316) |
| the same with `--no-game-build` (316) | 1,828 | 170 | 0 | 0 | 3 | 0 | 0 | 159 | 8 | 0; 1 | a null read in the AI start-up (`function_1a6ea0`) |
| the same with `--online-native` (316) | 1,828 | 182 | 0 | 0 | 0 | 0 | 0 | 174 | 8 | 0; 1 | the frame loop |
| the same with `--flag=-O1` or `--flag=-O2` (316) | 1,828 | 169 | 0 | 0 | 0 | 0 | 0 | 161 | 8 | 0; 1 (and 3 weak, sizes differ) | the frame loop without data; with it, the title screen at -O1 and a hang before it at -O2 |
| the same with `--game-opt 2` (318, with the define) | 1,828 | 169 | 0 | 0 | 0 | 0 | 0 | 161 | 8 | 0; 1 (and 3 weak, sizes differ) | the title screen; with the menu presses the variable in `function_16eff0` ("An optimised game build", above) |
| main, clang linux, with the bridge, with the define (319) | 1,824 | 208 (30 named by game objects) | 28 | 0 | 0 | 0 | 0 | 171 | 9 | 0; 1 | the same as (318): stops 0.7 s in at `window_manager_has_listed_dialog` (stop 2) |
| main, clang linux, with the bridge, with the define (318) | 1,824 | 205 (30 named by game objects: the 28 not compiled, `_GLOBAL_OFFSET_TABLE_`, `__dso_handle`) | 28 | 0 | 0 | 0 | 0 | 168 | 9 | 0; 1 | passes the allocator (stop 1 of a Linux-named run); stops 0.7 s in at `window_manager_has_listed_dialog`, in a file whose size checks fail (stop 2) |
| the same before round 318's definitions (317) | 1,824 | 204 (41 named by game objects) | 28 | 0 | 0 | 0 | 0 | 167 | 9 | 0; 1 | the same |
| the same, a scratch copy of the source with stop 2's five checks changed (313) | 1,828 | 168 | 0 | 0 | 0 | 0 | 0 | 161 | 7 | 0; 1 | the frame loop without data; with the game's data stop 4, 5.2 s in |
| main, clang linux, round 312's bridge (312) | 1,824 | 201 | 28 | 5 | 0 | 0 | 0 | 161 | 7 | 0; 0 | stops 0.6 s in at a table of standard-call functions called as virtual members (stop 1) |
| the same with `--no-linux-names` (312) | 1,824 | 433 | 28 | 23 | 3 | 0 | 211 | 161 | 7 | 0; 0 | stops at an inline constructor, from a static constructor |
| main, GCC, `GCC_OBJECT_FLAGS`, with the bridge (319) | 339 | 432 (248 named by game objects: 245 not compiled, `g_413610`, `__dso_handle`, `_GLOBAL_OFFSET_TABLE_`) | 246 | 0 | 0 | 1 | 1 (`operator delete`, named only by the port's own code) | 174 | 10 | 0; 0 | stops at `function_12190` (not compiled) |
| the same with the probe's command (`--gcc-probe-flags`) (319) | 339 | 439 (256 named by game objects) | 248 | 1 | 0 | 2 | 0 | 177 | 11 | 0; 0 | the same |
| main, GCC (the probe's command), with the bridge (318) | 339 | 436 (256 named by game objects) | 248 | 1 | 0 | 2 | 0 | 174 | 11 | 0; 0 | stops at `function_12190` (not compiled) |
| the same before round 318's definitions (317) | 339 | 430 (259 named by game objects) | 248 | 1 | 0 | 2 | 0 | 168 | 11 | 0; 0 | the same |
| the same before the bridge (round 312's start) | 339 | 464 | 249 | 4 | 0 | 2 | 48 | 152 | 9 | 0; 0 | the same |

Every file the probe accepts compiles to an object (no code generation
failures in any row), every image links (the port's compiler: a 10.5 MB run
image, 6.7 MB at -O1), and in every run the host link agrees
with the groups. The port's own code defines 419 names main's msvc-elf
objects need. With the port's compiler the host link leaves no name
undefined: the 170
(167 before round 319) are the host's C and C++ library names and the compiler's helpers, which
the host's libraries supply. The weak name a strong one overrides is the
network page allocator's table of virtual functions (lane 14's
`port/library/pages.c` and `src/unknown_081780.cpp`; the image keeps the
port's). At -O1 three inline virtual members of `c_child_transform`
(`include/child_transform.h:47-55`) are emitted in two files with
different sizes (`src/unknown_2de7b0.cpp`, where they call the member they
forward to, and `src/unknown_2de890.cpp`, which defines that member and
expands it): one source body, either copy is right.

The same sources as a Windows program (`--windows`, rounds 310 and 311,
on main): 1,828 COFF objects (round 312), both C library DLLs' images
link, and no name is missing ("The Windows image", above; round 308's preview tree lacked 31,
from two graphics files that had no Windows build then); with
`--game-opt 2` too (round 317, "An optimised game build", above).

In the Linux-named links (clang linux, GCC) every platform name, and the
library functions grouped "other signature", are names the port's own code
already defines, under the Microsoft name the port's compiler gives them
(`_Name@N`, `@Name@N`, `?Name@...`). Since round 312 link.py's bridge
reaches them from the Linux names, each checked against the calling file's
declaration ("Linux names (the bridge)", above): `platform-todo.tsv` is
empty for clang linux, and since round 313 it reaches the member functions, the
static datum and the table the port's C code defines under Microsoft names
too: "other signature" is empty with clang linux. With GCC the one name
left is the `operator delete` that only the port's own code calls: grouped
"other signature" with the probe's command, and since round 319's object
flags "platform", the one row of GCC's `platform-todo.tsv`, marked as named
only by the port's own code ("GCC's objects (round 319)", above). Since
round 323 the bridge resolves it the other way round, so GCC's
`platform-todo.tsv` is empty too. Round 324 closed what was left: in
clang's linux link the compiler layer's four allocation functions step
aside for the game's ("A Microsoft-named definition that steps aside",
above), and the seven globals of the game's that main's start-up loader
names by their Microsoft names take the game's names in both
Linux-named links ("The game's globals the port names"), so "other
signature" and `platform-todo.tsv` are empty in both again.

## The platform layer's work

No platform name is missing from the port compiler's link: lane 4's
runtime and graphics device, lane B's sound device and library calls and
lane 14's port/online define every one the game's objects call (the
generated `platform-todo.tsv` is empty for it). What the platform layer
still has to do is behaviour, not names, and with the game's own data the
run now reaches both (above):

- Drawing: since lane 4's round 336 the pixel stage draws textures, the
  game's pixel programs, blending and the depth test, and the stream draws
  read the game's vertex streams, so the title screen, the menus and the
  level's loading screen are drawn from the game's own pictures; in
  software a title frame takes about 3 s and a menu frame about 1 s.
- Input: a run has no input device (the runtime's search finds no event
  device a user can open without a seat); `--press` drives the runtime's
  own gamepad calls instead (above).
- Sound: the game's sound update drives lane B's device from the session's
  start (2.3 s).

## Declaration questions for the game source

A Microsoft name carries the type, so the port's compiler links two types
of one name as the console does, as two symbols; a Linux-named link (GCC,
clang's linux target) gets one symbol for each (`type-clashes.tsv`,
`duplicates.tsv`). **The four this section listed up to round 310 are
answered on main since 2026-12-14** (lane P's round 744: one type each for the two shared
globals and the two object getters), and every link of round 311 lists
none (`type-clashes.tsv` and `type-clashes-text.tsv` empty; the clang
linux link's two strong duplicates gone):

- `g_468778`: one `vector2f *` (`src/unknown_1b0cd0.cpp:72`); its readers
  that want a point read it through a cast at the use. It was `vector2f *`
  there and `point2f *` at `src/vehicles.cpp:519`: two definitions.
- `g_485ac0`: one `short` (`src/unknown_12b070.cpp:143`). It was `word` at
  `src/unknown_0167a0.cpp:310` as well: two definitions.
- `object_get(long)` and `unit_try_and_get(long)`: the script evaluators
  share the header's (`include/slot_handler.h`) instead of local inline
  copies returning other types (`src/unknown_29f5b0.cpp`,
  `src/unknown_225f80.cpp`).

(`g_45dbc0`, two definitions in round 301, has one on main.)

The data runs add questions of layout, which matter to the port's compiler
too, since its image does not place globals at retail's addresses and its
frames are not retail's. Rounds 301 to 304's are answered on main except
round 303's second (the fourth of round 301, the Havok pools' life cycle,
is not met there) and these two, in the order the first campaign level's
load meets them (above):

- `g_484b38` (`src/unknown_31c100.cpp:20`): the physics solver's scratch
  block, which nothing in our source writes; `function_31c100` writes
  through it at the level's first physics step (stop 8). A zero-filled
  record of its own passes the stop (`--stand-in g_484b38`). The units'
  fall in round 304's root was not the stand-in's doing: with the floor
  change (item 11 above) the same root's units stand. **What fills it
  (round 310, from the source and config/functions.csv):** retail makes
  the block at start-up as a sixth Havok service registration, record
  0x466dd8 with the create function 0x3724b0 (port/online/README.md, item
  5), of the kind `src/unknown_2d7540.cpp` links five of under
  `#if GAME_BUILD` (records 0x461de4 to 0x461ee0, each `{ create, next,
  storage }`, linked into `g_480174` by a 21-byte initialiser, and
  created by `initialize_registered_services_2d7ca0`). The block's own
  layout says so: `scratch_31c100` begins with 8 bytes, a table pointer
  and the two 16-bit counts of `c_sized_reference_a9ef0`, the type every
  registration creates. The source lacks all three parts: 0x3724b0 (54
  bytes, `other:library`, `todo`, no source; its neighbours 0x3720a0 to
  0x372390 and 0x3724f0 match), the record, and its initialiser (three
  21-byte `other:library` rows with no source, 0x379630, 0x379650 and
  0x379670, besides the five known ones at 0x378ad0 to 0x378c00; which
  one links 0x466dd8 is for retail's bytes to say). With them under
  `#if GAME_BUILD`, which the port's compiler builds with, the solver's
  block would exist before the first physics step and the stand-in could
  go. **Round 312:** the create function is on main now (lane B's round
  629, `src/unknown_3724b0.cpp`, matched: `function_3724b0` returns a new
  0x4020-byte workspace around a 16 KB buffer, `include/solver_workspace_3724b0.h`),
  but no source calls it or names the record 0x466dd8, and nothing sets
  `g_484b38`: the record and its initialiser are still missing, so runs
  keep `--stand-in g_484b38`. **Answered on main** (52cf5503f, batch 672,
  2026-12-16): `src/unknown_2d7540.cpp` links the sixth registration,
  `g_466dd8 = { function_3724b0, 0, &g_484b38 }`, inside its
  `GAME_BUILD` block, and the stand-in was retired in round 332.
- The data the physics solver reads at the level's first physics step
  (stop 9), which the source leaves out on purpose (docs/RECOMPILING.md).
  How the port's build passes that point is the maintainers' decision.

Round 304's third, `g_487b18` as the field at +8 of the arena `g_487b10`
(stop 10), is answered on main since 2026-12-13. Round 306 added two, met
in the scratch root past the first level:

- The corner limits of the physics library's convex pair (slot 15 of the
  convex shape in `src/unknown_2fefd0.cpp`, and the pair's two fields
  there and in `include/convex_pair_2ee2e0.h`) as `signed char`, not
  `bool` (item 11 above): **answered on main since 2026-12-13** (the
  coordinator's change).
- `g_4b5690` and `g_4b569d`, which are in retail the `data` and `flag95`
  fields of entry 18 of `g_4b4b58` (`s_unknown_01dcc0 g_4b4b58[39]`,
  `src/unknown_01dcc0.cpp`; 0x4b4b58 + 18 x 0x98 + 0x88 = 0x4b5690 and
  + 0x95 = 0x4b569d), not globals of their own: **answered on main since
  2026-12-13** (commit e8b671ec0). Their four readers, 0x13b90
  (`src/unknown_01cf50.cpp:1896`), 0x141c0 (`:9180`), 0x1fcd0
  (`src/unknown_01fbb0.cpp:74-77`) and 0x2ab370
  (`src/unknown_29f5b0.cpp:9812-9813`), now read `g_4b4b58[18].data` and
  `.flag95`, and the two separate globals are gone. Stop 11 (item 12
  above) was the port meeting them.

## Toolchain notes

- **The tool check (round 320).** Before it builds anything or makes a
  folder, link.py looks for every tool its options use (`link_tools`:
  the compilers by their plain names, as it runs them; LLVM's tools also
  by their versioned names, as it finds them) and for the host's 32-bit
  files `g++ -m32` must find; a missing one stops it with one line each,
  naming the Debian and Ubuntu package, where before it ended in a Python
  traceback of 19 to 41 lines (a missing compiler, `nm`, `readelf`,
  `objcopy` or `c++filt`, some after 30 s of compiling), went on without
  a word (`llvm-undname`: no keep unit is made, the image lacks the 63
  inline-only functions and a run stops at the first of them), or built
  everything and then left the Windows link out (`--windows` without
  `lld-link`). `--check-tools` lists them all and stops. What only leaves
  a list or a trace out (`objdump`, `strace`, `llvm-dwarfdump`) is
  listed as optional and does not stop it. link_test.py's `tools` check
  holds it.
- **The port's C files in SSE2 (round 328; the Windows build since round
  330).** link.py builds the port's own C files on Linux with `-msse2
  -mfpmath=sse` added to each folder's command (`HOST_FP_FLAGS`,
  `with_host_fp`), unless the command names an `-mfpmath` of its own or
  turns SSE off; port/graphics' names both already, so its command is left
  as it is. clang's `i686-linux-gnu` target picks the i686 processor,
  which has no SSE, so before round 328 every other folder's float and
  double arithmetic was x87's. Every folder's command has `-mstackrealign`
  as well (or `PORT_C_FLAGS`, which has it), which SSE2 code for the
  host's ABI needs when the game's code, which keeps the stack 4-byte
  aligned, calls it (lane 12's round 285 found the compiler layer's file
  faulting without it). The game's files keep the probe's command; only
  the port's host code changes. `--host-fp folder` builds each port C file
  with its folder's command as it is (the build before round 328), to
  compare. Round 328 said the Windows build "does it in SSE2 already": that
  held only for the files built with the probe's `WINDOWS_PORT_CC`, which
  names `-msse2`. clang's `i686-pc-windows-msvc` target also picks a
  processor with no SSE, so the runtime's Windows files and the start-up
  (port/runtime/test.py's `WINDOWS_CC`) and the compiler layer's file (the
  probe's `windows_runtime_command`) were built on the x87 (lane 12's
  round 285 note). Since round 330 the Windows step gives those commands
  the same rule (`windows_port_c_commands`: the flags unless the owner's
  command names its own; `--host-fp folder` keeps each as its owner wrote
  it), and so does `port/link/library_windows_test.py` (its `--host-fp`).
  The Windows target needs no `-mstackrealign`: clang realigns the stack
  itself for the Microsoft ABI's 4-byte alignment. What changed, each file
  built with main's commands both ways and disassembled: the 52 files
  built with `WINDOWS_PORT_CC` give the same instructions with
  `-mfpmath=sse` added (with `-msse2` clang does its arithmetic in SSE
  already); the start-up's three files give the same instructions either
  way; the compiler layer's file and 9 of the runtime's 13 change, and
  the x87 instructions in the 66 C objects fall from 481 to 190 (the
  scripted gamepad's file from 296 to 25, the host layer's from 22 to 2).
  The x87 instructions left are those SSE2 has no form of in 32-bit code:
  a 64-bit integer's conversion to or from a double (`fild`, `fistp`), and
  a float or double result, which comes back on the x87 stack (the
  32-bit ABI's, Linux's and Windows'). Lane 12's
  round 285 puts the flags in the owners' commands (on its branch); once
  that is on main the rule adds nothing on Windows. Lane 11's question
  (its round 257) for the sound device, measured here:
  - the device's voice path (lane 11's benchmark over this tree's sound
    files, five runs of each build in turn, under a load of about 210):
    18% less time at `-O1`, link.py's default (0.921 s against 0.756 s,
    the means), and 12% at `-O3`, `--port-opt 3` (0.888 s against
    0.784 s). Of 2.88 million mixed values, 2.06 million differ in their
    last bits (by at most 4.5e-11), and none differs at 16 bits, the
    output's width;
  - whole runs into the first level (port/play's campaign presses, 480 s,
    Vulkan, `--port-opt 3`, the player's executable for the loader, a live
    sound output through the sound folder's stand-in library, which records
    nothing), an x87 run and an SSE2 run started together, three pairs:
    the sound device's clock thread, which renders every block, took
    14.03, 17.91 and 18.22 s of processor time with x87 and 11.77, 13.31
    and 12.87 s with SSE2, 24% less in all; from 240 s on (the level's load
    and the level) 28% less (42.9 s against 30.8 s); in the menus before
    that the same (2.3 to 2.5 s either way). Runs of one build differ by
    about 15% (one more SSE2 run took 13.87 s), hence three pairs. The
    sound thread is 2 to 3% of the process's time (the drawing is nearly
    all of it), so frames and draws stay within the runs' own spread
    (1,787 to 1,853 frames, a pair's two runs within 8 of each other);
  - every port folder's own tests pass with the two flags in its command
    (a scratch copy of each folder's `RUNTIME_CC`): runtime, library (177
    checks), window and sound (483 checks).

  link_test.py's `hostfp` check holds the rule, the default and
  `--host-fp folder`, and the instructions (SSE2's `mulsd` with the flags,
  x87's `fmul` without).
- **GNU ld for Microsoft names, renamed.** See "Microsoft names and the
  linkers" above.
- **`-no-pie`.** Code for Microsoft's targets is not position-independent.
  The host's compiler drivers link a position-independent executable by
  default; the msvc-elf objects then link only with text relocations. With
  `-no-pie` they link cleanly. The host link uses it for every target.
- **`-fcheck-new`.** A new-expression tests the allocation for null before
  it constructs, as the console's code does; without it clang drops that
  test and the game's own (port/README.md). It is in the probe's clang
  flags; a GCC link adds it to its objects (`GCC_OBJECT_FLAGS`, since
  round 319; `--port-flags` adds it to the probe's command too).
- **`-fno-rtti -fno-exceptions`.** The console build has neither, and the
  game uses neither. Without them the msvc-elf target fails in clang's back
  end; both are in the probe's clang flags, and a GCC link adds them to
  its objects since round 319.
- **`-fno-stack-protector`.** The host's GCC protects stack buffers by
  default (a check that calls `__stack_chk_fail_local`); the console's
  compiler had no such check, and clang does not add it unless asked. A GCC
  link adds `-fno-stack-protector` to its objects since round 319; the
  port's own C files keep the commands their folders give.
- **The fastcall default reaches the platform layer.** The port compiles
  every file as the console build does, with fastcall as the default
  convention, so a platform function declared without a convention of its
  own is a fast call (`@Name@N`); one declared `WINAPI` is a standard call
  (`_Name@N`, N the bytes of its arguments). The native code must use the
  convention the game calls with (`platform-todo.tsv`'s convention column).
- **Microsoft names keep a global's type.** Two files that give one global
  two types are two symbols in the console build and in an msvc-elf link,
  and one clashing symbol in a Linux-named link (`type-clashes.tsv`).
- **Compiler helpers.** clang's code for Microsoft's targets calls
  Microsoft's helpers for 64-bit division and for large stack frames, which
  no host library has; the port's C runtime defines them.
- **The port's definitions come first.** Every link puts the objects
  (game and port) before the libraries, so a name the port's runtime
  defines is taken from it, not from a library. `shadows.tsv` lists every
  name the port's code or a game object defines that the host's runtime
  also defines (none on this host).

## What the link needs next

In order of what each brings in (the port's compiler):

0. (Answered.) Rounds 318 and 319 measured with a define of `min`, the
   smaller of two values, which main's `src/unknown_01cf50.cpp` uses
   (lines 8955 and 8957) and the port's headers lacked; since port PR
   2143 `port/compat/msvc.h` gives it and its pair `max`, so every game
   file compiles on main and no run needs the define (round 320's
   measures: "Current numbers").
1. Stops 8 and 9 (above), answered in the game source (stop 8: the sixth
   Havok service registration, its create function 0x3724b0, its record
   and its initialiser, "Declaration questions" above) and by the
   maintainers (stop 9). Until round 331 a run passed stop 8 with
   `--stand-in g_484b38` (from round 309; no game file changed), and stop
   9 with a scratch change for measurement only; with both the run goes
   past the load into the first level and on to the second. They are the
   only stand-ins a run to the second level still needs: the floor change
   (item 11), stop 11 (item 12) and stop 12 (item 14: the four pair
   agents' tables) are in the game source since 2026-12-13. **Stop 8 is
   answered on main** (52cf5503f, batch 672: the solver workspace's
   registration record in `src/unknown_2d7540.cpp`'s `GAME_BUILD` block;
   lane 8's round 337 ran the first level on it with no stand-in), and
   round 332 retired the stand-in: `port/link/stand_ins.cpp` offers none,
   and link.py leaves out a `--stand-in g_484b38` that a script still
   passes, and says so (round 332, "Stand-ins a run asks for" above).
2. The second level's input (item 13): the level waits for the player's
   look and walk, as the console would; a `--pad-script` that looks and
   walks takes the run through the tutorial's tests, past the place of
   stop 12, to the time limit (1,300 s in round 307). The look tests do
   not always lead to the walk test: in some runs (round 307, at the fast
   settings) the next test is the view on a marker (a cond of function 112
   tests, object 9 first), so a script in fixed seconds follows one branch
   only; steps keyed to the waiting test scripts.tsv names would follow
   both. Since round 325 a watch can take its index from another watch
   (the player's unit's place is one watch after the unit index's, in place
   of one for each object header) and read floats, and scripts.tsv shows
   eight levels of a test's expression by default (`--script-depth`), so
   the argument a stuck test waits on shows. Stop 13 (item 15) comes in the level's first frames; round 309
   caught it with its cause (the Vulkan backend writes a stale render
   surface image over the second level's tag block). It was rare then (2
   fast runs of 164); on main since lane 4's rounds 340 to 342 it stops
   about half the Vulkan runs to the second level (round 310). The
   runtime's half of the fix is on main (lane 12's round 269); the
   graphics side is lane 4's round 343 (a function the backend gives the
   runtime that drops its images over memory the game hands on), which
   passed every run of round 311 in game (23 to the second level, 13 of
   them with the surface over the tag block) and is on main since
   2026-12-14: round 312's hunt on main, with no scratch graphics, had
   12 of 12 Vulkan runs reach the second level and play on to the time
   limit, 3 of them with the surface over the tag block, with no
   write-back after the load (item 15). Stop 13 is answered. Each new
   place a run stops past that is listed with its owner as before.
3. Speed. With round 304's presses and the software pixel stage a run
   reaches the second level at 570.9 s (round 307: the menus to 367.6 s,
   the first level's opening at real time, 5,732 ticks in 203 s) and
   plays it at about 4.1 ticks a second; the main thread spends about 99%
   of its samples in the port's graphics (the software pixel stage:
   `port_sample`, `port_raster`, `port_pixel_shade`, the combiner), under
   1% in the game's own code, so building the game's files optimised
   does not help (round 316 measured it: "An optimised game build"
   above). Measured in round 307 (one run at a time; other lanes'
   runs share the machine): the title screen draws in 90 s 229 frames and
   25,383 draws as built now, 258 and 34,284 with `--port-opt 3`, 329 and
   43,199 with the Vulkan backend (`HALO2_PORT_GRAPHICS=vulkan`, the
   host's software Vulkan device), 384 and 56,529 with both. Each menu
   screen shows 5 to 15 s after its press, so the seven presses can come
   25 s apart (start@8, A@33, start@58, A@83, A@108, A@133, A@158, the
   same buttons in the same order). With both and those presses **the
   second level starts at 375.7 s** (the menus end at 184.3 s; the
   opening still plays at real time, 5,715 ticks in 191 s) and plays at
   about 21 ticks a second (5,862 ticks in 274 s). A press during the
   opening (A) does not shorten it.
4. A Linux-named link: every platform name, library function, member and
   datum the port defines has its Linux name (the bridge, rounds 312 and
   313), and the allocator table that stopped its run is answered by
   `port/link/member_tables.cpp`. Left, all in the game source ("Where a
   Linux-named run stops" above): five compile-time size checks that
   assume a 4-byte member pointer (28 missing names with clang linux; the
   run stops at the first of them, 0.7 s in; the smallest change leaves the
   console build's reduced image of the four files the same, round 315),
   and past those the classes
   that name another class's virtual slots by number, or its result
   pointer as a parameter, one stop after another in the physics world's
   start-up. The port's compiler (msvc-elf) meets none of them. Whether a
   Linux-named build should run the game is the maintainers' question: the
   link and its lists need no more for it. Since round 320 it is decided
   against for now: the 28 names of stop 2's four files are off this
   lane's list (the link and link_test.py keep building and checking the
   Linux-named kinds). GCC's link still stops at the
   1,488 files GCC cannot read (inline assembly); since round 319 its game
   objects name no host library function ("GCC's objects" above), and its
   246 game names not compiled are in 111 of those files, 103 of them
   stopped by `include/unknown_0259d0.h`'s assembly blocks alone.
5. The game's C runtime calls (rounds 314 to 316, "The game's C runtime
   calls" above): each of the 46 the game's objects name has a definition
   in `port/link/game_runtime.c` (the host C library's function: none
   reads differently where the game calls it), the 18 no run reaches
   checked against the host's own in link_test.py; and since round 318
   each of the 11 functions a Linux-named link's game objects call
   besides (operator new and delete, the C++ ABI's start-up, guard and
   pure virtual calls, the 64-bit division helpers, floorf), each held to
   the host's own too. Nothing is left here: the clang linux link's game
   objects name only the 28 names of stop 2's four files and two names
   that are not functions (the linker's `_GLOBAL_OFFSET_TABLE_`, the
   start-up's `__dso_handle`); `--count-calls` on a run past stop 9 would
   say which of the 18 the game reaches there.
6. The Windows image's run. Both images link on main with no name
   missing (round 310, "The Windows image" above); `--windows-run` under
   Wine, in a prefix that needs no update, says how far the game gets
   there, and since round 321 `--windows-desktop` runs it on a desktop of
   Wine's own with no display driver, where the window can open with no
   display (round 321's measures: "Current numbers"). Since round 322 the
   Windows step comes before the Linux run, `--reuse` keeps its unchanged
   objects, and its crash report names only the stack words that follow a
   call (lane 6's requests; "The Windows image" above). Since round 323
   a port file that does not compile for Windows fails the Windows step
   by name, with the compiler's first error, unless `--allow-left-out`
   ("A port file left out fails its link", above; lane 6's request).
   Round 324 began with that rule stopping every Windows build of main
   (`port/library/startup.c`, new on main, had no Windows form) and gave
   the file one ("The start-up loader on Windows", above): the Windows
   step, winplay's run and the system link test build with no file left
   out and no `--allow-left-out` again. The library's own tests, all
   four families, run on both builds since (`port/library/test.py` on
   Linux, `port/link/library_windows_test.py` as Windows programs under
   Wine; "The library's tests on a Windows build", above): a library
   file that builds for Windows and misbehaves there would fail by its
   check's name. Since round 326 the Windows run reads the game's sound
   work calls while it goes, writes the `ended` row as the Linux run does,
   and gives `HALO2_PORT_XBE` as a `Z:` path ("The game's sound work call
   on Windows", above), with the devices' progress fields measured as
   the Windows build lays them out. Since round 327 it takes `--sample`
   and `--watch` too (the game time, the script threads, the watched
   values, the pictures; "Samples and watches on Windows", above); its
   streams are whole in its run folder (`windows/run/`; round 328 took
   out round 327's second copy beside `run.log`). Since round 329 it
   reads the threads' places the start-up writes at its time limit
   (lane 12's round 284; until that reaches main, the main thread's own
   line): "The threads' places at the Windows time limit", above. Since
   round 330 its port C files are built for SSE2 arithmetic as the Linux
   build's are ("The port's C files in SSE2", below). Since round 336
   a sample reads the threads' places there too, where the start-up
   answers a request for them (lane 12's round 293; "The threads' places
   at a Windows sample", above), and a crash's list names the thread
   that crashed ("At a crash"). Since round 340 it keeps its drives where
   `--port-root` says ("The Windows run's drives", above). Round 293 is on main since round 337's
   start (9ddb76b50): from the worktree both images link with no name
   missing, a 30 s run's samples have 15 of 16 requests answered, the
   scratch crash lists every thread with the crashed one first, and a
   60 s run with the game's data runs to its time limit ("Current
   numbers").
   Left for the crash report: a walk of the stack's frames by the
   start-up itself (lane 12's), which would name the callers of a
   function that keeps no frame pointer.
7. (Answered.) The five variables shorter than their use that were faults
   ("Variables shorter than their use" above), all in the game source:
   main has given each its room, the last, in `function_cfec0`, in round
   341. link_test.py's `gamereach` check fails on a new one and says when
   a listed one is gone (its row is then deleted from
   `port/link/reach_known.tsv`); run `--reach` after large merges for the
   port's own files too.
8. (The player's steps build it since round 346.) An optimised game
   build: `--game-opt 2` is ready for the link and for the Windows image
   (both link with no name missing, round 317), and the game's own code
   takes about two thirds of its time with it ("What the optimised game
   is worth", above); `port/window/demo.py` builds it so by itself since
   round 347. Left: the probe's command would need the same flags. The
   variable in `function_16eff0` has its full size on main since batch
   666 (the stop of the optimised Linux build and of lane 6's optimised
   Windows image under Wine, round 328); round 325's optimised walking run
   on main, with no workaround, is in "Current numbers".
9. The Windows image's time limit (round 319). A Linux run now ends at
   its time limit through `exit` ("The time limit's end" above), so the
   sound device's output drains and closes. The Windows run (`--windows-run`)
   ends at the start-up's own limit, `HALO2_PORT_WINDOWS_SECONDS`, whose
   thread stops the gamepads' motors and ends the process with status 5
   and no exit-time function (`port/runtime/windows/start.c`, lane 12's).
   For the same end there, that thread would call the start-up's own
   `exit` with 5 after its line, as its Ctrl+C thread already does (the
   motors then stop in the runtime's exit-time function), and keep the
   direct end only as a second way out, a few seconds later, for an
   exit-time function that does not finish. link.py would need no change:
   it reads the status, 5 either way. Since round 320 this item is lane
   12's.
10. The port's `operator delete` in a Linux-named link (round 320; GCC's
    side done in round 323). The network page allocator's deleting
    destructor, `dispose` in `port/library/pages.c`, declares `operator
    delete(void *)` under its Microsoft name `??3@YAXPAX@Z` (line 216) and
    calls it when its flags ask (line 224). The allocator object is made
    by the game's own `new` (`src/unknown_081780.cpp:196`), which in a
    Linux-named link (GCC, clang linux) is the Itanium `operator new`,
    defined for the game by `port/link/game_runtime.c` (the host's nothrow
    form), so `dispose` must release with the matching Itanium `operator
    delete` there. With GCC no object defined the Microsoft name
    (`port/compat/msvc_runtime.c` declares the four allocation functions
    under `#if defined(__clang__)`, lines 1555 to 1559, and a GCC link
    builds `port/compat` with GCC): since round 323 link.py's bridge
    writes the jump from it to the game's `operator delete` of the link
    ("The other way round", under "Linux names (the bridge)"), and GCC's
    `platform-todo.tsv` is empty. Left, in clang's linux link:
    `??3@YAXPAX@Z` there reaches `msvc_runtime.c`'s own `operator delete`
    (clang builds the file, so it defines the name), which refuses a block
    its own `operator new` did not hand out, so a run that reached the
    allocator's deleting destructor there would stop (no run has: clang
    linux stops 0.7 s in, at stop 2). Answered in round 324 from the
    link's side (lane 12's request): the bridge makes the compiler
    layer's four definitions step aside in a Linux-named link and gives
    the four names the game's functions ("A Microsoft-named definition
    that steps aside", under "Linux names (the bridge)"), so
    `msvc_runtime.c` needs no change and no macro. Nothing is left here;
    GCC definitions of the four are still not wanted (the bridge serves
    GCC's link with none).
11. (Answered on Linux, round 346.) The player's build ("Building and
    running the port", above): the window's call is on main, the steps say
    a window opens, and a fresh copy was built and started both ways ("A
    player's steps, from a fresh copy", above). Left: a run on a Windows
    PC, and a build in the Windows Subsystem for Linux.
12. A stack overflow (round 334, "A stack overflow" above): reported
    whole in a level run, on the main thread, with the runtime's line
    first and its callers named in the optimised build too. Since round
    335 every thread the port's code starts has the runtime's alternate
    stack in link.py's images (`port/link/thread_start.c`, "Every thread
    the port's code starts" above), and a fault in an exit-time function
    is reported ("A fault in an exit-time function"). Since round 336
    the host libraries' own threads have it too ("A host library's own
    threads" above: 66 of 66 with the Vulkan backend), and a Windows
    crash's list of every thread's place is read with the thread that
    crashed named (lane 12's round 293, on main since round 337). Since
    round 337 those threads let the fault signals in (65 of the Vulkan
    device's 66 blocked three of them), and a run at its time limit says
    thread by thread which have the stack ("Every thread counted"
    above). Left, and out of the image's reach without a stand-in: a
    thread the C library starts for itself (none in today's runs; its
    lasting ones block every signal, so no handler could run there
    either), and a library that makes its threads without the C
    library's thread start (none in today's runs: the census would show
    it as a thread with no row).
13. (Answered.) The SSE fix-ups left. This lane's seven definitions that
    took the game's arguments for 16-byte aligned read them one by one
    since round 338 ("The arguments themselves stay on the game's
    stack"), so the runs' fix-ups fell from over a million to one a frame
    or fewer; the one place left, `_aulldiv+0x16` in lane 12's
    `port/compat/msvc_runtime.c`, reads its arguments the same way since
    that lane's round 296 (its `_alldiv`, `_allrem` and `_aullrem` too).
    Every run on main 0f6476fe8 with this round's link.py ends with 0
    moves at 0 places (round 340, "Current numbers"). A Windows image
    that lacks a name a port file refers to fails its step since round
    338 (item 6, lane 6's request; `--allow-missing`).
