# The port's link

`port/link.py` builds a 32-bit Linux program from the game and the port. `--windows` also builds Windows
programs, one for each available C library (`msvcrt` and `ucrtbase` by default). The link reports missing names.
`--run` runs the Linux program. `--windows --windows-run` runs the first Windows program under Wine.
The steps are in `port/linker/`.
This folder has the parts of the program that belong to neither the game nor a device (its start, its end, the search
for the player's copy of the game), the maker of the folder a player gets, the checks the link makes, and their tests.
Nothing here changes the game's source or is part of the console build.

## Building and running the port

On a Windows PC, start with [Ubuntu in WSL](../README.md#on-windows-from-the-source).
Install [the tools and packages](../docs/building.md#the-tools) first. Run from the repository's root on Linux.
Check the tools for the build you want. Add `--windows` to check the Windows tools too.

    python3 port/link.py --check-tools --game-opt 2

Look for `every tool this link needs is installed`. For `MISSING`, see
[Building on Linux](../docs/trouble.md#building-on-linux).

Build the Linux program alone.

    python3 port/link.py --tag play --game-opt 2 --port-opt 3

`--tag play` puts the build in `build/port/play/`. Check for [exit status 0](#exit-status)
and `image-run.elf linked` in `summary.txt` there. The first link can warn that it cannot find
`_start`. It links the objects alone. [Later steps](docs/program.md) add the host libraries
and make `image-run.elf`. The report also lists [missing names](docs/program.md#stand-ins-and-missing-names)
the game can never reach.

Start that build from a desktop terminal.

    python3 port/window/demo.py --tag play --data "/path/to/copy"

For [the last command](../window/docs/demo.md) give
the path of your disc image or the folder containing `maps` and `default.xbe`. The game opens in a window.
Press [Escape at the title](../docs/playing.md#the-title-screen).

To build for Windows too, add `--windows` to the Linux build command.

    python3 port/link.py --tag play --game-opt 2 --port-opt 3 --windows --jobs 4

Check for exit status 0 and `image-msvcrt.exe linked` in `build/port/play/summary.txt`.
The report can list missing names that the game never reaches. For status 7, look for
`no Windows program` in that file and check `windows/link.log` under the same tag.
With both C libraries, `build/port/play/windows/` holds `image-msvcrt.exe` and `image-ucrtbase.exe`.
[Copy either one](docs/player_folder.md#the-windows-program-without-a-folder) to Windows to try it alone.
To package that build with the PC check and start files, run the command below in a Git clone.
It takes `image-msvcrt.exe` from the tag above and names the program `halo2-port.exe`.

    python3 port/link/player_folder.py --built play --windows ~/halo2-windows

After editing the source, [rebuild the Windows folder](../README.md#build-for-windows-on-linux).
The following command makes [folders for players](docs/player_folder.md) for both systems.

    python3 port/link/player_folder.py --windows DIR --linux OTHER

`player_folder.py` needs a Git clone. It makes `DIR` and `DIR.zip` for Windows, `OTHER` and
`OTHER.tar.gz` for Linux. The Windows folder leaves out the film decoder unless you add
[`--film-decoder OUT`](../library/docs/movies.md#the-windows-decoder).
Each command has `--help`.

## How it works

1. **Compile.** By default clang compiles the game and the port's C++ files with Microsoft's C++ conventions.
   [How the program is put together](docs/program.md) explains the compiler commands for C++ and C.
2. **Mend copies of the objects.** Linkers read some Microsoft names wrongly, some names exist in the game and in the
   port, and some lie inside another file's record. The links work on copies in which that is [set
   right](docs/names.md).
3. **Find missing names.** Link the objects first without the host libraries, then with them. Check which
   missing names the program can reach. The [lists](docs/program.md#how-the-link-program-is-laid-out)
   also show duplicate definitions. Add `--reach` to check for accesses outside variables.
4. **Link the program.** On Linux the game's objects come first, then the port's, the libraries last. By default
   a full build with the port's compiler refuses an unlisted missing name the game can reach.
   See [the checks](docs/checks.md) and [the rules for missing names](docs/names.md#a-program-with-a-function-missing).
5. **Run it,** if asked. `--run` and `--windows-run` each take a time limit in seconds, 30 by default.
   [Test runs](docs/running.md) can script input and save pictures. For the player's copy, follow [`first_start`](first_start.c) to the [image checks](disc_copy.c).

## The files

| Files | What they do |
| --- | --- |
| `port/link.py` | the command: a link's steps in their order |
| `port/linker/` | the steps themselves, a file each ([How the link program is laid out](docs/program.md#how-the-link-program-is-laid-out)) |
| `start.cpp` | the program's `main`: it calls the game's own, has the maps looked at that the game gives up, and ends the process so that the port's exit functions run and the game's static destructors do not |
| `time_limit.c` | on Linux the end from outside: a time limit, Ctrl+C, a termination request or a hang-up ends the program through `exit`, which ends the graphics backend first where there is one |
| `thread_start.c` | gives Linux threads, including those started by host libraries, a separate stack for reporting faults |
| `standstill.c` | logs a stop after 10 seconds without a new picture and records thread positions on x86 Linux and Windows |
| `first_start.c` | finds the player's copy of the game, a folder or a disc image, and remembers the choice |
| `ask_player.c`, `ask_player.h` | what the first start asks the player, in windows or a terminal, and shows while files are copied |
| [disc_copy.c](disc_copy.c), `disc_copy.h` | checks map headers, lengths and endings in a new image, then checks map contents against their checksums when copying |
| `map_file.c`, `map_file.h` | what the head of a map file says: its kind, its build and the sum of its contents |
| `app_icon.py` | draws the program's icon, and a cog in it for the settings window: the images in the Windows programs, and the Android app's drawables with `--write` |
| `version_resource.py` | makes the build and program details shown in the Windows file's properties |
| `data_folder.c`, `data_fonts.c` | the look at the game's data at the start; the fonts' part of it |
| [data_given_up.c](data_given_up.c) | `say_contents` reports a bad checksum when the game gives up on a map |
| `data_looks.c`, `data_looks.h`, `data_maps.c` | what those two looks share: the lines for the player, the look at one map |
| `game_runtime.c` | on Linux the calls of the game's code that go to the PC's C library |
| `member_tables.cpp` | the game's hand-built objects in a Linux-named link |
| `inside.py`, `past.py`, `reach.py`, `loops.py`, `whole.py` | the checks of the objects ([what they look for](docs/checks.md)) and what is mended in their copies ([names](docs/names.md)) |
| `object_files.py` | reads and changes the two formats of an object, ELF and COFF, for `inside.py` and `port/linker/` |
| `inside_known.tsv`, `reach_known.tsv`, `names_known.tsv`, `doubled_known.tsv`, `missing_known.tsv` | what those checks found and a person has read through, each row with its reason |
| `player_folder.py`, `player_page.py` | the folder for a player, and the page in it that says how to play |
| `same_objects_test.py` | whether a change of the source or of the port's headers leaves every game object as it was |
| `saved_state.py`, `saved_known.tsv` | the program's addresses in a saved campaign, and why each does no harm in another build |
| `name_report.py` | the functions a player's game was in when it crashed or stopped showing pictures, from the report the player sends |
| `link_test.py`, `whole_test.py`, `start_test.py`, `library_windows_test.py`, `two_programs_test.py`, `first_start_test.py`, `player_folder_test.py`, `saved_state_test.py`, `name_report_test.py`, `loops_test.py`, `check_results_test.py`, `object_readers_test.py` | the tests |
| `folder_tests/` | the checks of `player_folder_test.py`, a file for each part it can be asked for |
| `first_start_tests/` | the checks of `first_start_test.py`, a file for each kind, and what they play with: `stand_in_game.c` in the place of the game, `stand_in_windows.c` and `zenity.sh` in the place of the two systems' dialogs, and `player_at_windows.c`, which answers the system's own dialogs under Wine |

## What is surprising here

- **A definition of the port's may lose to the game's.** The link normally keeps the game's definition.
  [The rule](docs/names.md#a-name-the-port-and-the-game-both-have) covers missing functions and the
  exceptions in `doubled_known.tsv`.
- **Plain `-O2` hangs before the title.** The game waits for memory that another thread writes, and a compiler may read
  it once. `link.py` adds [flags against that](docs/program.md#an-optimized-game-build).
- **The program ends itself** before the game's own destructors run. The console never ran them, and some fault.

## Exit status

| Exit status of link.py | What it means |
| --- | --- |
| 0 | the tool check passed, or none of the link failures below was reported |
| 1 | it stopped before it made a program: a needed tool is missing, an option cannot be used so, another link.py or its game is at work in the tag's folder, no game file compiled, or two port files define one name |
| 2 | an option link.py does not know |
| 3 | a port file failed to compile and `port-left-out.tsv` says `yes` under `fails the link` |
| 4 | a required name is missing, or the link kept the wrong definition of a name that the port and the game both have |
| 6 | a name inside a record cannot be joined to it |
| 7 | a Windows program was asked for and is not made |
| 8 | the Linux and the Windows program are made, and a network game between them [can drift apart](docs/program.md#the-windows-image) |
| 130 | ended with Ctrl+C, after the report |

When several failures meet, the first in the order 130, 3, 4, 6, 7, 8 counts.
`--allow-left-out` permits omitted files except those every Windows image needs.
`--allow-missing` permits missing names but cannot excuse a wrong definition.
`--allow-apart` permits names left outside their records.

The program has its own exit status. A time limit normally gives 5. A stand-in that stops the program
gives 99, and so does a fault on Linux. On Windows a crash gives 3 after its report.

## The tests

Run from the repository's root. No window appears on your display. `first_start_test.py` tries the system's
dialogs on a hidden Wine desktop. Only `player_folder_test.py game` needs your copy of the game.

| Test | What it holds | Time |
| --- | --- | --- |
| `python3 port/link/start_test.py` | the program's start and end: every way a run ends, two ends at once, threads' stacks, a game whose pictures stop | seconds |
| `python3 port/link/first_start_test.py` | the search for the player's copy: whole, wrong and damaged images, every way to answer, on Linux and under Wine, there at the system's own windows too | under a minute |
| `python3 port/link/player_folder_test.py` | the folder a player gets, by parts that can also be named and run side by side: `folders`, what is in it and what must not be; `linux` and `windows`, both start files from the double click to the game (Windows's under Wine; `--no-wine`); `shells`, `play.sh` in each shell with its settings and its log; `pc`, the check on made-up PCs, each whole or without one thing; `other`, a click on the menu's entry on a system of another family. The last two need `bwrap`, and `other` flatpak's GNOME or KDE platform with its 32-bit part; without them they are left out and say so | 1 minute |
| `python3 port/link/player_folder_test.py game --program FILE --data COPY` | the game itself on such PCs, each library missing in its turn, and from the menu on the other system. The one test here that needs the game's files; `--xbe FILE` where the executable is not in COPY, `--only NAME,NAME` for some | 1 minute each |
| `python3 port/link/whole_test.py` | what a program comes to, whose definition is kept, and link.py on a made-up game: whole, with a hole, with a file that does not compile, without the network, as another game on each system, with a variable the port names wrongly, with a Windows program that cannot be made, and after a file got another name | 1 minute |
| `python3 port/link/same_objects_test.py` | that a change leaves every game object of the matching build as it was, with `--game-too` the game build's as well, against the last commit ([A change that must change nothing](docs/checks.md#a-change-that-must-change-nothing)) | seconds; 2 minutes when a header that every file reads is another one |
| `python3 port/link/link_test.py` | link.py and every file here, with the port's compiler | 2 to 5 minutes |
| `python3 port/link/link_test.py --target linux` | the same in a clang link with Linux names | 2 to 3 minutes |
| `python3 port/link/link_test.py --compiler gcc` | the same with GCC | 2 minutes |
| `python3 port/link/library_windows_test.py` | the library's tests as Windows programs under Wine, for both C libraries | 1 minute |
| `python3 port/link/saved_state_test.py` | the look at a saved campaign, on made-up saves of made-up programs for both systems | a second |
| `python3 port/link/name_report_test.py` | the functions in a player's report, on made-up reports of a small program for both systems | seconds |
| `python3 port/link/loops_test.py` | the search for loops that never end by themselves, on a small object with a loop of each kind | seconds |
| `python3 port/small_tests.py check_results object_readers` | `check_results_test.py` and `object_readers_test.py`: test diagnostics, object readers, loop walk and inputs to object comparisons | seconds |
| `python3 port/link/two_programs_test.py --tag TAG` | compare the calls and instructions in the Linux and Windows objects of an existing `--windows` build. Only unoptimized builds compare call order. `--plant-only` checks the test itself without a build | seconds |

`player_folder_test.py` also runs `update` by default. It tries `update.cmd` under Wine with made-up downloads.
`--no-wine` leaves out `windows` and `update` unless you name them explicitly.

`link_test.py --list` names its checks with what each holds, and `--only NAME ...` runs some, by file or by name.
Several may run at once, each with a `--folder` of its own. `--no-game-reach` leaves out the one that reads every game
file. The Windows parts need [Wine in a prefix that is up to date](docs/running.md#running-under-wine).

To check a change to the link, keep the earlier build under a separate tag. For example, from the
repository's root, replacing `/path/to/copy` with the absolute path of the folder containing `maps`:

    export HALO2_PORT_DRIVE_D=/path/to/copy

    python3 port/link.py --tag before --windows --reach --loops
    # Make the change.
    python3 port/link.py --tag after --windows --reach --loops --compare before --run 150 --frame 200

Look for status 0 and no new findings in `build/port/after/summary.txt`. Check the comparison of the
two systems there too. `compare.txt` compares the files built, missing names and loops with the earlier
link. In `build/port/after/run.txt`, check the `ended` row and look for `frame 200` with the picture's size
and pixel counts. `none written` means there is no picture to check. The link can succeed even if the game
stopped early. See [Reading a run](docs/running.md#reading-a-run).

## Where the rest is

| Page | What it has |
| --- | --- |
| [A folder for a player, on Windows and on Linux](docs/player_folder.md) | the one command that makes it, what is in it, [What the folders need](docs/player_folder.md#what-the-folders-need) of each system, where it has run |
| [The first start: the player's copy of the game](docs/first_start.md) | what the player is asked, disc images and what may be wrong with one; [What the program says of the game's data](docs/first_start.md#what-the-program-says-of-the-games-data) |
| [How the program is put together](docs/program.md) | the steps of a link, its lists; [How the link program is laid out](docs/program.md#how-the-link-program-is-laid-out), [The order at the linker, and three things arranged as it runs](docs/program.md#the-order-at-the-linker-and-three-things-arranged-as-it-runs), [An optimized game build](docs/program.md#an-optimized-game-build), [The port's C files in SSE2](docs/program.md#the-ports-c-files-in-sse2), [The program's size and its start](docs/program.md#the-programs-size-and-its-start), [Stand-ins and missing names](docs/program.md#stand-ins-and-missing-names), [The Windows image](docs/program.md#the-windows-image) |
| [Names, in two compilers' ways](docs/names.md) | what is changed in the copies that the linkers take; [Microsoft names and the linkers](docs/names.md#microsoft-names-and-the-linkers), [A name the port and the game both have](docs/names.md#a-name-the-port-and-the-game-both-have), [A program with a function missing](docs/names.md#a-program-with-a-function-missing), [The game's C runtime calls](docs/names.md#the-games-c-runtime-calls), [Inline-only functions](docs/names.md#inline-only-functions), [Names inside another object](docs/names.md#names-inside-another-object), [Linux names (the bridge)](docs/names.md#linux-names-the-bridge) |
| [What the link checks](docs/checks.md) | faults no compiler tells; [Variables shorter than their use](docs/checks.md#variables-shorter-than-their-use), [One name, two meanings](docs/checks.md#one-name-two-meanings), [Past a variable's end](docs/checks.md#past-a-variables-end), [A campaign saved by another build](docs/checks.md#a-campaign-saved-by-another-build), [A change that must change nothing](docs/checks.md#a-change-that-must-change-nothing), [The compiler's own checkers](docs/checks.md#the-compilers-own-checkers) |
| [Running the program from link.py](docs/running.md) | timed runs, pictures, samples, [a program of yours beside a run](docs/running.md#a-program-of-yours-beside-a-run); [Reading a run](docs/running.md#reading-a-run), [Reading a player's report](docs/running.md#reading-a-players-report), [Running under Wine](docs/running.md#running-under-wine), [link.py's options](docs/running.md#linkpys-options) |

## What the link needs next

1. **More Windows PCs.** Players use Windows 10 and 11. Try the [Windows checklist](../docs/windows_by_hand.md).
   A build under Windows Subsystem for Linux with `--windows-dlls` is still untried.
2. **Speed** is in the port's graphics: with the processor drawing, the game's own code is a small part of a frame. What
   the link can give is in place (the optimized build, SSE2, code at a fixed address).
3. **The Linux-named link** still fails checks of class sizes and member offsets.
   [Linux names](docs/names.md#linux-names-the-bridge) explains why. The player's build needs no change.
