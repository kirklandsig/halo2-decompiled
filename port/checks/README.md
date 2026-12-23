# port/checks: the game under the compiler's own checkers

The native port builds the whole game for Linux with clang. This folder builds that game with clang's two run-time
checkers and plays it under them, to find faults in the game's code that a PC shows and the console hid:

- the **address checker**: a read or a write past the end of a block of memory, of a variable on the stack or of one
  of the port's globals; a use of memory after it was freed; a use of a function's variable after it returned;
- the **undefined-behaviour checker**: a shift by the type's width or more, a signed sum that does not fit, a division
  by zero, a use of a null pointer, an index past the end of an array, a float too large for the whole number it is
  turned into, a bool that holds neither 0 nor 1.

Each checker is an option of one command and is off unless asked for. With none the program is the port's own.

    python3 port/checks/run.py --address --undefined -- --script title --seconds 150 --data DIR
    python3 port/checks/run.py --address --undefined --build-only       # the program alone
    python3 port/checks/run.py --sort LOG...                            # sort reports that are there

What follows `--` goes to `port/play/run.py` as it is (the script, the seconds, the game's data, the player's
executable). The exit status is 0 when every finding is in the list of known ones, 1 when one is new.

## Settings

| Setting | What it does |
| --- | --- |
| `--address` | the address checker, and the game's own pools marked for it |
| `--undefined[=LIST]` | the undefined-behaviour checker: `shift`, `overflow`, `divide`, `null`, `bounds`, `float`, `bool`, or the list given. Three more by name only: `alignment` and `shift-base` (a value at an odd address, a negative number shifted left: every x86 does both as the console did; the title screen alone gave 447 and 20 places) and `return` (a function that ends without a value: the checker stops the program there) |
| `--no-pools` | with `--address`: the game's pools stay unmarked, and so does the link |
| `--game-opt L` | the game files' optimisation level (1 with a checker; see below) |
| `--tag T`, `--name N`, `--jobs J` | the build's folder under `build/port`, the run's under `build/checks` and `build/play`, files compiled at once (6). Two runs at once need a tag each |
| `--known FILE` | another list than `known.tsv` |
| `--build-only`, `--sort LOG...`, `--dry-run` | build and run nothing; sort reports and do nothing else; say the commands only |
| `HALO2_PORT_CHECKS_POOLS=0` | read by a checked game: every pool unmarked, as with `--no-pools`, without a new link |

## How the checked game is made

`port/link.py` builds it, unchanged. The compiler's driver reads added options from a setting of its own
(`CCC_OVERRIDE_OPTIONS`), which `link.py` counts among what an object is made of; `run.py` puts the checkers there,
so every compiler call and the link get them, and the link gets the checkers' library. Four things had to be said:

- The game's files are built for another system's name, whose place for the checker's map of the memory differs from
  the one the Linux library uses; the files are told the library's (`-asan-mapping-offset`). The map and the port's
  fixed places (the console's memory from 0x80061000, the graphics memory and its twin) do not meet.
- The game's globals get no padding: `link.py` joins and places some of them by their sizes. A read past a global of
  the game's is therefore not found; one past a global of the port's own C files is.
- The port starts every thread through a file of its own that goes round the checker; `host/thread_start.c` is that
  file with the checker's entry put first, given to `link.py` in its place.
- The game's files are built at the first optimisation level with no function put into its callers. Unoptimised,
  the address checker drops the functions written in the processor's own instructions; with inlining one function
  that exists only inline is lost.

## The game's own memory

The checker knows the host allocator's blocks, which the game's heap is made of here. Most of what the game makes
lives in pools of its own, tables of records inside the game state, 4 MB taken once. `checks.c` marks them by hand:
the linker puts a function of it in front of each pool function (`run.py` reads their names from `checks.c`), a
record handed out is opened in its own size, and one given back is closed, so a use of it is reported as
`use-after-poison`. The first 8 bytes of a record stay open: they hold its mark of being free, which every walk
over a pool reads. The game's passes over the whole state (a save to the disk, a load, a saved game, the state
packed for a player who joins) open everything for as long, and the records are closed again by what they hold.
Only pools in the game state are marked: a pool over a level's own data loses its memory to the next level with no
call that says so.

## What a run leaves, and the list

`build/checks/NAME/` holds the checkers' reports (`log.PID`), `findings.tsv` (one row a place) and `summary.txt`.
`known.tsv` lists the places that are known, one line each with its reason: `console` (the console does the same),
`harmless` (harmless on a PC) or `port` (the port's own code). A row holds for one kind of finding in one function;
there is no row for a kind or a file. A bool that is odd and a float that fits 32 bits need no row: both compilers
make the same of them. Anything else is new, and the command fails. Most rows are of two kinds: a table of rows
walked as one row, and a record reached through a field declared shorter than it is.

## What it costs

One machine of 56 processors with other work beside it (load average 9 to 23 in the runs, 21 to 50 in the builds),
6 files compiled at once, the game's files at the first optimisation level in every column, software graphics on
two threads. The title screen for 150 s; the level is the second campaign map's training, from a saved game.

| | No checker | `--undefined` | `--address` | Both |
| --- | --- | --- | --- | --- |
| Build of the whole game, seconds | 76 | 103 | 103 | 121 to 142 |
| The program's file, MB | 7.3 | 31.8 | 26.2 | 50.1 |
| Title screen: processor time of the game's own thread, seconds | 10.9 | 12.6 | 33.2 | 36.0 |
| Title screen: memory at its most, MB | 835 | 851 | 1,196 | 1,222 |
| In the level: the game's ticks a second | 10.5 | | | 10.1 |
| In the level: processor time of the game's own thread for a tick, ms | 9 | | | 22 |
| In the level: memory at its most, MB | 1,192 | | | 1,639 |

With software graphics the picture sets the pace (the game's own thread is idle nine tenths of the time), so both
checkers together cost little of it; they cost the game's own thread two to three times its processor time, and
the address checker 0.4 GB.

## Tests

    python3 port/checks/test.py

builds a small program from the game's own pool code with `checks.c` in front of it and runs one case for each
thing the marks must and must not report, one for each check of both checkers, the thread start with and without
this folder's form, the command's settings and its reading and sorting of reports, the list (each row must name a
function that is in its file) and each fault that was mended, from the game's own file. It needs no game data.

## Not done, or never tried

- Pools outside the game state, and the game's other arenas (the caches of textures, sounds, geometry and
  animations, the level's data), are not marked: a use of a freed block there is not found.
- The address checker keeps 25 places a run and ends the program at the next one: list or mend what a run finds,
  and run again.
- Only Linux. The Windows program was never built with the checkers.
- The menus draw 5 to 8 frames a second in a run, where a d-pad press held a second or more is several moves of a
  menu's focus: a script for these runs makes each move a tap, and begins on a cache no run has used (on a used
  one the main menu was seen to open on another entry than the first).
- Played under both checkers: the menus, a new campaign into its first map's opening, a saved game loaded and
  saved again in the second map's training, a split-screen game, a system link game between two copies. Never
  played: a fight, a vehicle, a game's end, a later map, a player joining a game in progress.
