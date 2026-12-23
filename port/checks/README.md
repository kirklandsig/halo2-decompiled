# port/checks: the game under the compiler's own checkers

The native port builds the whole game for Linux with clang. This folder builds that game with clang's two run-time
checkers and plays it under them, to find faults in the game's code that a PC shows and the console hid:

- the **address checker**: a read or a write past the end of a block of memory, of a variable on the stack or of one
  of the port's globals; a use of memory after it was freed; a use of a function's variable after it returned; and,
  with this folder's marks, a use of a record of the game's own pools after it was given back and an access past an
  entry of its page caches;
- the **undefined-behaviour checker**: a shift by the type's width or more, a signed sum that does not fit, a division
  by zero, a use of a null pointer, an index past the end of an array, a float too large for the whole number it is
  turned into, a bool that holds neither 0 nor 1; and, by name, a value at an address its type does not allow.

Each checker is an option of one command and is off unless asked for. With none the program is the port's own.

    python3 port/checks/run.py --address --undefined -- --script title --seconds 150 --data DIR
    python3 port/checks/run.py --address --undefined --build-only       # the program alone
    python3 port/checks/run.py --sort LOG...                            # sort reports that are there

What follows `--` goes to `port/play/run.py` as it is (the script, the seconds, the game's data, the player's
executable). The exit status is 0 when every finding is in the list of known ones, 1 when one is new.

## Settings

| Setting | What it does |
| --- | --- |
| `--address` | the address checker, and the game's own pools and page caches marked for it |
| `--undefined[=LIST]` | the undefined-behaviour checker: `shift`, `overflow`, `divide`, `null`, `bounds`, `float`, `bool`, or the list given. Three more by name only: `alignment` and `shift-base` (a value at an odd address, a negative number shifted left: every x86 does both as the console did, so in the game's files they go to a table by function and not to the list, below) and `return` (a function that ends without a value: the checker stops the program there) |
| `--no-pools` | with `--address`: the game's pools and caches stay unmarked, and so does the link |
| `--game-opt L` | the game files' optimisation level (1 with a checker; see below) |
| `--tag T`, `--name N`, `--jobs J` | the build's folder under `build/port`, the run's under `build/checks` and `build/play`, files compiled at once (6). Two runs at once need a tag each |
| `--known FILE` | another list than `known.tsv` |
| `--build-only`, `--sort LOG...`, `--dry-run` | build and run nothing; sort reports and do nothing else; say the commands only |
| `HALO2_PORT_CHECKS_POOLS` | read by a checked game. Unset: every pool whose memory can be followed is marked. `state`: only the pools in the game state. `0`: none, as with `--no-pools`, without a new link |
| `HALO2_PORT_CHECKS_CACHES` | read by a checked game. Unset: a page cache's free pages are closed, and a new entry is opened in the bytes asked for, to the end of their last 512. `pages`: an entry's pages are opened whole. `0`: the caches stay unmarked |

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
lives in memory it cuts up itself, and `checks.c` marks that by hand: the linker puts a function of it in front of
each game function that hands such memory out or takes it back (`run.py` reads their names from `checks.c`). What
is given back is closed, and a use of it is reported as `use-after-poison`.

- **Pools in the game state**, tables of records in 4 MB taken once. A record handed out is opened in its own
  size, and one given back is closed. The first 8 bytes of a record stay open: they hold its mark of being free,
  which every walk over a pool reads. The game's passes over the whole state (a save to the disk, a load, a saved
  game, the state packed for a player who joins) open everything for as long, and the records are closed again by
  what they hold.
- **Pools outside it** are marked the same way where their memory can be followed to its end: a pool in a block of
  the game's page allocator, until the block goes back, with or without a last call for the pool; and a pool over
  the console's memory, the 49 MB the port takes once at the console's own addresses and the game hands from owner
  to owner as it loads. Each hand-over opens the piece and forgets the pools and caches that lay in it. A pool in
  the host allocator's memory is not marked: the checker knows that block by itself.
- **The page caches.** Textures, geometry, animations and sounds each live in one piece of the console's memory
  that a manager of the game's cuts into blocks of whole pages. The pages no block has are closed. Of a new entry
  the bytes its owner asked for are opened, to the end of their last 512: the game reads an entry from the map
  file in whole sectors, on the console as here. A read or a write further past an entry is reported, unless it
  lands in the next entry. The manager keeps page numbers and no address, so the piece's address is read from the
  global its owner keeps it in; what the manager throws out by itself is found by comparing its blocks before and
  after each call.

A system link game of two players has 58 pools marked, 23 of them outside the game state, and in ten minutes
some 8,000 cache entries opened and 7,900 closed again. Played with these marks, the game stayed inside its
records and entries: no run reported a use of a record given back or an access past an entry.

## What a run leaves, and the list

`build/checks/NAME/` holds the checkers' reports (`log.PID`), `findings.tsv` (one row a place), `alignment.tsv`
(below) and `summary.txt`. `known.tsv` lists the places that are known, one line each with its reason: `console`
(the console does the same), `harmless` (harmless on a PC), `port` (the port's own code) or `open` (the port
answers differently from the console and nothing is mended; every summary names these first). A row holds for one
kind of finding in one function; there is no row for a kind or a file. A float that fits 32 bits needs no row: both
compilers make the same of it. Anything else is new, and the command fails. Most rows are of two kinds: a table of
rows walked as one row, and a record reached through a field declared shorter than it is.

A bool that holds neither 0 nor 1 always needs its row, written from the code. The console tests the whole byte
and copies it whole. The port's unoptimised build tests the lowest bit, and where it copies the bool it keeps that
bit alone. So 255 that is only tested is the same on both, 2 that is tested is not, and 3 that is copied arrives as
1. Two places are open for this: the byte of the damage data that holds a kind of damage is declared a bool
(`src/damage.cpp`, `function_d9490`; `src/unit_object_type.cpp`, `function_cfc90`), and a report of damage loses
its kind. An optimised build copies the byte whole.

## Values at odd addresses

With `alignment` and `shift-base` in `--undefined`'s list the checker reports a value read through an address its
type does not allow (a 4-byte value at an address that is no multiple of 4) and a negative number shifted left.
Every x86 does both as the console did, so in the game's files they are not sorted against the list:
`alignment.tsv` has them by function, with what each place does at the odd address:

| Column | What it means for a processor that refuses a value at an odd address |
| --- | --- |
| a value read or written | it stops in this function |
| a member function called | it stops in the function called, whose own reads are not reported again |
| address only | no stop here: a field's address is taken or a reference bound |

The same findings in the port's own files are sorted as any other: that code is ours to mend. None came.

A system link fight gave 759 places in 155 functions of 48 files: 132 functions read or write a value there, 11
more call a member function, 12 only form an address; and 32 functions shift a negative number. A processor that
refuses such a read would stop while the title screen's map loads, at the first object that has an animation.

Nearly all are 4-byte values 2 past a multiple of 4, and they have few roots:

- the blocks an object carries behind its record. The game's function that adds such a block (0xbc380) places it
  by the alignment its caller asks for; the callers ask for none, but for the two blocks of node orientations,
  and a block of 10 bytes a region comes before the animation's and the unit's;
- a script's stack, where a frame's values follow its header of 14 bytes;
- the network's byte streams, read wherever their cursor stands;
- some blocks of the drawing code in the console's memory.

The moves that need a 16-byte boundary are another matter: they stop an x86 too, and `port/runtime` makes them
itself (`sse_fixup.c`).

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
thing the marks must and must not report (a pool in the state, in a block of the page allocator and over the
console's memory, an entry of a page cache, and each way such memory goes to a new owner), one for each check of
both checkers, the thread start with and without this folder's form, the command's settings and its reading and
sorting of reports, the table by function, the list (each row must name a function that is in its file) and each
fault that was mended, from the game's own file. It needs no game data.

## Not done, or never tried

- Not marked: the page managers that are none of the four named caches (the piece each cuts up is found through
  no global of its owner), the plain blocks of the interface's heap (a pool in it is marked; a read past another
  block of it is not seen) and the level's own data. A read past a global of the game's is not found either.
- The two open places of the list are not mended: the lines are another contributor's.
- The values at odd addresses are counted and sorted and nothing is changed for them.
- The address checker keeps 25 places a run and ends the program at the next one: list or mend what a run finds,
  and run again.
- Only Linux. The Windows program was never built with the checkers.
- The menus draw 5 to 8 frames a second in a run, where a d-pad press held a second or more is several moves of a
  menu's focus: a script for these runs makes each move a tap, and begins on a cache no run has used (on a used
  one the main menu was seen to open on another entry than the first).
- Played under both checkers: the menus, a new campaign into its first map's opening and on into the second
  map's training, a saved game loaded and saved again there, a split-screen game, a system link game of two
  copies fought to its score limit, through its results and back to the lobby, and the online part's game test
  on twelve multiplayer maps in the seven kinds of game: fire on foot with both weapons, grenades and blows, a
  driver's and a gunner's seat, a third player who joins a game in progress, a host that vanishes. Never
  played: two players in one vehicle, a campaign map after the second, a film.
- Three checked copies on a loaded machine can be too slow for the online part's test: one of its checks, of the
  players' places on a client against the host's, failed on one map when a third copy joined, where the port's
  own build passed it. The checkers found nothing there.
