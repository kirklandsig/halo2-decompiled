# The port's link

`port/link.py` compiles every game source file and the port's own code, links them into one 32-bit program for Linux
and, when asked, one for Windows, says what the program lacks, and runs it. Its steps are in `port/linker/`. This folder
has the parts of the program that belong to neither the game nor a device (its start, its end, the search for the
player's copy of the game), the maker of the folder a player gets, the checks the link makes, and their tests. Nothing
here changes the game's source or is part of the console build.

## Building and running the port

    python3 port/link.py --check-tools                                     # lists every tool, builds nothing
    python3 port/link.py --tag play --game-opt 2 --port-opt 3              # the Linux program
    python3 port/link.py --tag play --game-opt 2 --port-opt 3 --windows    # and the Windows programs
    python3 port/link/player_folder.py --windows DIR --linux OTHER         # folders for players
    python3 port/window/demo.py --data /path/to/copy                       # the program built and played

[Building it](../docs/building.md) names the tools, the packages and what each step takes. `--help` explains every
option.

## How it works

1. **Compile.** Each file of `src/` goes through the port's compiler, clang with Microsoft's C++ conventions: names,
   member calls, class layouts, 4-byte stacks. The port's own files are built by the commands that their folders' tests
   name.
2. **Mend copies of the objects.** Linkers read some Microsoft names wrongly, some names exist in the game and in the
   port, and some lie inside another file's record. The links work on copies in which that is [set
   right](docs/names.md).
3. **List what is wrong.** Every missing name, every name defined twice, every variable shorter than its use goes into
   [a list](docs/program.md#how-the-link-program-is-laid-out). What a person has read and accepted is in a
   `*_known.tsv`; a new row is named in the summary.
4. **Link.** The game's objects first, then the port's, the libraries last. A program that lacks a function the game can
   come to is not made.
5. **Run it,** if asked: for so many seconds, with a scripted gamepad, with pictures and samples taken
   ([more](docs/running.md)).

## The files

| Files | What they do |
| --- | --- |
| `port/link.py` | the command: a link's steps in their order |
| `port/linker/` | the steps themselves, a file each ([How the link program is laid out](docs/program.md#how-the-link-program-is-laid-out)) |
| `start.cpp` | the program's `main`: it calls the game's own, has the maps looked at that the game gives up, and ends the process so that the port's exit functions run and the game's static destructors do not |
| `time_limit.c` | the end from outside: a time limit, Ctrl+C, a termination request or a hang-up ends the program through `exit`, which ends the graphics backend first where there is one |
| `thread_start.c` | gives every thread, the port's own and those of the host's libraries, a stack for signals, so a stack overflow there is reported |
| `data_folder.c` | the look at the game's data at the start, and at each map the game gives up |
| `game_runtime.c` | the C library calls of the game's code |
| `member_tables.cpp` | the game's hand-built objects in a Linux-named link |
| `inside.py`, `past.py`, `reach.py`, `loops.py`, `whole.py` | the checks of the objects, each described below |
| `inside_known.tsv`, `reach_known.tsv`, `names_known.tsv`, `doubled_known.tsv`, `missing_known.tsv` | what those checks found and a person has read through, each row with its reason |
| `player_folder.py` | the folder for a player |
| `same_objects_test.py` | whether a change of the source or of the port's headers leaves every game object as it was |
| `saved_state.py`, `saved_known.tsv` | the program's addresses in a saved campaign, and why each does no harm in another build |
| `name_report.py` | the functions a player's game was in when it crashed, from the report the player sends |
| `link_test.py`, `whole_test.py`, `start_test.py`, `library_windows_test.py`, `two_programs_test.py`, `first_start_test.py`, `player_folder_test.py`, `saved_state_test.py`, `name_report_test.py` | the tests |

## What is surprising here

- **A definition of the port's may lose to the game's.** Where both have a body for a name, the game's is kept, except
  where it would come to a function nobody has written ([the
  rule](docs/names.md#a-name-the-port-and-the-game-both-have)).
- **Plain `-O2` hangs before the title.** The game waits for memory that another thread writes, and a compiler may read
  it once. `link.py` adds [flags against that](docs/program.md#an-optimised-game-build).
- **The program ends itself** before the game's own destructors run. The console never ran them, and some fault.

## Exit status

| Exit status of link.py | What it means |
| --- | --- |
| 0 | the link was made |
| 1 | a needed tool is missing, an option cannot be used so, or another link.py is at work in the tag's folder; it stopped before building |
| 2 | an option link.py does not know |
| 3 | a port file does not compile and is left out of a link |
| 4 | a program lacks a function or variable that the game can come to, or that one of the port's files uses |
| 6 | a name inside a record cannot be joined to it |
| 7 | a Windows program was asked for and is not made |
| 130 | ended with Ctrl+C, after the report |

Where two of these meet, the first in the order 130, 3, 4, 6 counts. `--allow-left-out` goes on past 3,
`--allow-missing` past 4 and `--allow-apart` past 6. The program itself ends with 5 at a time limit and 99 when a
stand-in or a fault stopped it; on Windows a crash ends with 3, after its report.

## The tests

Run from the repository's root. None opens a window, and none but the one that says so needs the game's data: every disc
image and every game file in the others is made up by the test itself.

| Test | What it holds | Time |
| --- | --- | --- |
| `python3 port/link/start_test.py` | the program's start and end: every way a run ends, two ends at once, threads' stacks | seconds |
| `python3 port/link/first_start_test.py` | the search for the player's copy: whole, wrong and damaged images, every way to answer, on Linux and under Wine, there at the system's own windows too | under a minute |
| `python3 port/link/player_folder_test.py` | the folder a player gets, by parts that can also be named and run side by side: `folders`, what is in it and what must not be; `linux` and `windows`, both start files from the double click to the game (Windows's under Wine; `--no-wine`); `shells`, `play.sh` in each shell with its settings and its log; `pc`, the check on 50 made-up PCs that each lack something; `other`, a click on the menu's entry on a system of another family. The last two need `bwrap`, and `other` flatpak's GNOME or KDE platform with its 32-bit part; without them they are left out and say so | 1 minute |
| `python3 port/link/player_folder_test.py game --program FILE --data COPY` | the game itself on such PCs, each library missing in its turn, and from the menu on the other system. The one test here that needs the game's files; `--xbe FILE` where the executable is not in COPY, `--only NAME,NAME` for some | 1 minute each |
| `python3 port/link/whole_test.py` | what a program comes to, whose definition is kept, and link.py on a made-up game: whole, with a hole, with a file that does not compile, without the network, as another game on each system, with a variable the port names wrongly, with a Windows program that cannot be made, and after a file got another name | 1 minute |
| `python3 port/link/same_objects_test.py` | that a change leaves every game object as it was, against the last commit ([A change that must change nothing](docs/checks.md#a-change-that-must-change-nothing)) | seconds; 2 minutes when a header that every file reads is another one |
| `python3 port/link/link_test.py` | link.py and every file here, with the port's compiler | 2 to 5 minutes |
| `python3 port/link/link_test.py --target linux` | the same in a clang link with Linux names | 2 to 3 minutes |
| `python3 port/link/link_test.py --compiler gcc` | the same with GCC | 2 minutes |
| `python3 port/link/library_windows_test.py` | the library's tests as Windows programs under Wine, for both C libraries | 1 minute |
| `python3 port/link/saved_state_test.py` | the look at a saved campaign, on made-up saves of made-up programs for both systems | a second |
| `python3 port/link/name_report_test.py` | the functions in a player's report, on made-up reports of a small program for both systems | seconds |
| `python3 port/link/two_programs_test.py --tag TAG` | that the Linux and the Windows program ask the same functions, in the same order: what every link with `--windows` asks by itself, for a link that is there already (`--plant-only` needs none) | seconds |

`link_test.py --list` names its checks with what each holds, and `--only NAME ...` runs some, by file or by name.
Several may run at once, each with a `--folder` of its own. `--no-game-reach` leaves out the one that reads every game
file. The Windows parts need [Wine in a prefix that is up to date](docs/running.md#running-under-wine).

A change of the link is held to more than the tests: the link with `--windows --reach --loops` must end with status 0
and no new row in a list, a run with the game's data must light every pixel of frame 200 (`--run 150 --frame 200`), and
`--compare TAG` holds the numbers against the link before the change.

## Where the rest is

| Page | What it has |
| --- | --- |
| [A folder for a player, on Windows and on Linux](docs/player_folder.md) | the one command that makes it, what is in it, [What the folders need](docs/player_folder.md#what-the-folders-need) of each system, where it has run |
| [The first start: the player's copy of the game](docs/first_start.md) | what the player is asked, disc images and what may be wrong with one; [What the program says of the game's data](docs/first_start.md#what-the-program-says-of-the-games-data) |
| [How the program is put together](docs/program.md) | the steps of a link, its lists; [How the link program is laid out](docs/program.md#how-the-link-program-is-laid-out), [The order at the linker, and three things arranged as it runs](docs/program.md#the-order-at-the-linker-and-three-things-arranged-as-it-runs), [An optimised game build](docs/program.md#an-optimised-game-build) with [What the optimised game is worth](docs/program.md#an-optimised-game-build), [The port's C files in SSE2](docs/program.md#the-ports-c-files-in-sse2), [The program's size and its start](docs/program.md#the-programs-size-and-its-start), [Stand-ins and missing names](docs/program.md#stand-ins-and-missing-names), [The Windows image](docs/program.md#the-windows-image) |
| [Names, in two compilers' ways](docs/names.md) | what is changed in the copies that the linkers take; [Microsoft names and the linkers](docs/names.md#microsoft-names-and-the-linkers), [A name the port and the game both have](docs/names.md#a-name-the-port-and-the-game-both-have), [A program with a function missing](docs/names.md#a-program-with-a-function-missing), [The game's C runtime calls](docs/names.md#the-games-c-runtime-calls), [Inline-only functions](docs/names.md#inline-only-functions), [Names inside another object](docs/names.md#names-inside-another-object), [Linux names (the bridge)](docs/names.md#linux-names-the-bridge) |
| [What the link checks](docs/checks.md) | faults no compiler tells; [Variables shorter than their use](docs/checks.md#variables-shorter-than-their-use), [One name, two meanings](docs/checks.md#one-name-two-meanings), [Past a variable's end](docs/checks.md#past-a-variables-end), [A campaign saved by another build](docs/checks.md#a-campaign-saved-by-another-build), [A change that must change nothing](docs/checks.md#a-change-that-must-change-nothing), [The compiler's own checkers](docs/checks.md#the-compilers-own-checkers) |
| [Running the program from link.py](docs/running.md) | timed runs, pictures, samples, [a program of yours beside a run](docs/running.md#a-program-of-yours-beside-a-run); [Reading a run](docs/running.md#reading-a-run), [Reading a player's report](docs/running.md#reading-a-players-report), [Running under Wine](docs/running.md#running-under-wine), [link.py's options](docs/running.md#linkpys-options) |

## What the link needs next

1. **More Windows PCs.** Players use Windows 10 and 11. Try the [Windows checklist](../docs/windows_by_hand.md).
   A build under Windows Subsystem for Linux with `--windows-dlls` is still untried.
2. **Speed** is in the port's graphics: with the processor drawing, the game's own code is a small part of a frame. What
   the link can give is in place (the optimised build, SSE2, code at a fixed address).
3. **`g_light_definition_storage`** (`src/render_lights_shadows_sky.cpp`), the light an object's own shadow is drawn
   with, is declared as 0xb8 bytes and read to 0xe4. The words read there today never matter, so nothing shows.
4. **Twelve size checks** in the game's source stop the Linux-named link: four in `include/online_y_menu.h`, eight in
   `progress_screen.h`, `session_lobby_screen.h` and `xbox_live_message_send_screen.h` there and in
   `src/online_y_menu_selected_player.cpp` and `src/window_manager_events.cpp`. The player's build needs no change.
5. **The Windows program's crash report** lists the return addresses on the stack and not the frames, so
   `name_report.py` has to tell the callers from what older calls left there.
