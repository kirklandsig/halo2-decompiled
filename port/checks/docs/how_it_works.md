# How the checked game works

How the game gets the compiler's checkers, what this folder marks for them by hand, and what a run leaves.

## How the checked game is made

`port/link.py` builds it, unchanged. The compiler's driver reads added options from a setting of its own
(`CCC_OVERRIDE_OPTIONS`), which `link.py` counts among what an object is made of; `run.py` puts the checkers there,
so every compiler call and the link get them, and the link gets the checkers' library. Six things had to be said:

- The game's files are built for another system's name, whose place for the checker's map of the memory differs from
  the one the Linux library uses; the files are told the library's (`-asan-mapping-offset`). The map and the port's
  fixed places (the console's memory from 0x80061000, the graphics memory and its twin) do not meet.
- The game's globals get no padding: `link.py` joins and places some of them by their sizes. A read past a global of
  the game's is therefore not found; one past a global of the port's own C files is.
- The port starts every thread through a file of its own that goes round the checker; `host/thread_start.c` is that
  file with the checker's entry put first, given to `link.py` in its place.
- By default the game's files are built at the first optimization level with no function put into its callers.
  Unoptimized, the address checker drops the functions written in the processor's own instructions; with inlining one
  function that exists only inline is lost.
- The linker is not to drop the globals that it takes for unused under the address checker
  (`-fno-sanitize-address-globals-dead-stripping`): without that word one of two class tables is wrong.
- For the overflow check the game's files are built with `-fno-wrapv`: where a signed sum may wrap, the checker has
  nothing to report.

The promises are asked by the port itself. The game's source says `__assume(e)` where it promises Microsoft's compiler
that e holds, most often `__assume(0)` in a switch's default. Where that is not so the console runs one of the cases all
the same, and the port continues after the switch. With `promises` the macro in `port/compat/msvc.h` asks each one while
the game runs, and `promises.c` reports the first 512 places where one is broken, once each.

## The game's own memory

The checker knows the host allocator's blocks, which the game's heap is made of here. Most of what the game makes
lives in memory it cuts up itself, and this folder marks that by hand: the linker puts a function of `checks.c` or of
one of the four files beside it in front of each game function that hands such memory out or takes it back (`run.py`
reads their names from those files). All four kinds are marked by default. The `HALO2_PORT_CHECKS_` settings can
limit or turn off the marks. A use of closed memory is reported as `use-after-poison`.

- **Pools in the game state**, tables of records in 4 MB taken once. Pools with records of 16 bytes or less are
  skipped. A larger record is opened when handed out and closed when given back. The first 8 bytes of a record stay
  open: they hold its mark of being free, which every walk over a pool reads. The game's passes over the whole state
  (a save to the disk, a load, a saved game, the state packed for a player who joins) open everything for as long, and
  the records are closed again by what they hold.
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
  after each call. Two small caches are cut up by the same manager and marked to the end of an entry's last 8
  bytes: the letters' pixels, and the decals' corners in the game state. The seventh and last such manager hands
  out places in the graphics chip's program store, which is no memory.
- **The heaps.** The menus, the voices and the objects each cut blocks of any size from one piece of their own. What
  lies between two blocks is closed, with the rest after the bytes a new block was asked for, and the heap's own
  header in front of each block, except in the objects' heap. Headers also stay open for blocks the size of an online
  message and their immediate neighbors.
- **A level's own data** is one piece: a table, a room its structures are read into one at a time, and the tags. The
  room is closed but for the structure that is loaded, and so is what lies after the data to the end of its last
  page. After the level is given up the whole piece is closed until it has a new owner.

## Two threads at once

The compiler has a race detector, but its library is for 64-bit programs, and the compiler's driver refuses it for a
32-bit one. What the compiler puts into the code is the same for both: a call before each access to memory. `run.py`
hands the option past the driver, and `races.c` has the calls, so the game is played with it at 10 to 20 ticks a second.

Each thread counts its steps and knows how far each other thread had come when the two last met. Two threads meet

- where one gives back a mutex that the other then takes (the game's own mutexes and semaphores are made of the host's);
- where one starts the other, or waits for its end (`races_linux.h` defines these calls under the C library's own names, so
  it sees them behind a test's stand-in as well);
- at a flag: a value that both reach with an atomic call, or that one writes as `volatile`, which is how the game's file
  thread says that a piece of a map has arrived.

For every four bytes the detector keeps the last read and write, with the thread, step, bytes reached and whether
the access was atomic. It saves the old write if the new mark misses any of its bytes. A race needs two accesses in no
order to the same byte, at least one a write. Two atomic accesses do not count. An access leaves its
mark first and looks at the marks there after that: so of two threads that come to a value at the same moment, one finds the
other's. A report is a pair of functions and the variable they met at. When a thread came to the same bytes several times in
one step, it is the function of the first time, unless another access took the place of that one's mark in between.

A block of memory begins its story anew when the C library hands it out, and ends it when the library has it back. So it is
no race when a library that the program loads, such as the films' decoder, takes a block that another thread has just given
back and hands it to the program: that library's own calls are not seen.

A flag that the reader does not declare `volatile` is reported once for each function that reads it so, and counts as a
meeting all the same. An x86 keeps the order of such reads, and the compiler may move them; ARM can change their order
too, which is why [the source for ARM](../../compat/docs/arm.md) declares them so.

Assembly blocks and the host's libraries are not looked at, but for the reads of files; nor are the drawing on the
processor, whose threads have a test of their own in `port/graphics`, and the loops in which the sound's mixing adds up
samples (`races_left_out.txt`). The drawing by a graphics card is, with the threads that make its shaders ahead of time.
The detector can miss a race once the earlier mark has been replaced, or if the compiler moves a plain write past a
flag. Where the detector had no room for something, the summary says so.

On Linux the detector tries to keep the program beside its log (`log-program.PID`) once it has a report, since a test
builds one program after another at the same place and the reports have numbers for names. A library that the program
loads, such as a test's stand-in for one of the host's, is looked at with it; what lies there is called "a library".

**No findings where nothing was looked at.** `run.py`, `states.py` and `menus.py` say so in one sentence, and end with 1 or
with the play's own status when that is not 0,

- when the race detector left no log to show that it ran;
- when the detector ended a program, or had no room for something. It has numbers for 32 threads at once and ends the
  program at one more;
- when the game ended before the seconds it was asked for, by a crash or by itself. This holds for the other checkers too.
  `port/play/run.py` ends with 0 then, and its report tells it. `menus.py` leaves it to the suite, for which such a path
  has gone wrong. It is no fault after the last level of `states.py --levels`, or when a play with no limit (`--seconds 0`)
  is quit or its window is closed.

The sentence says how far the game came: what did not run has no findings.

**The Windows program.** `states.py --threads --windows` and `menus.py --threads --windows` play it under Wine. The port
has its own mutexes, waits and thread starts there, made of the system's slim locks and condition variables
(`port/runtime/host_windows_threads.c`), so `races_windows.h` follows those, and the port's code round them is looked at
like all other. The port calls the system through pointers that the linker takes from the system's list; one that the
program defines itself comes first, and that is how the detector gets in front. The names in its reports come from the
linker's map beside the program, so a log has to be sorted before the program is built again. Not looked at is the
start-up (`port/runtime/windows/start*`), which runs for each thread before the detector knows it and after it is over.
A thread that the system starts itself, as for the report of a crash, is taken to know all that was done before. What
one thread hears from another by a message to a window is not followed: only the window's own test counts on that.

## What a run leaves, and the list

`build/checks/NAME/` holds the checkers' reports (`log.*`, including `log.promises.PID` for broken promises),
`findings.tsv` (one row per finding, grouping races by function pair) and `summary.txt`.
It writes `alignment.tsv` for [values at odd addresses](odd_addresses.md) and negative numbers shifted left,
or to clear an old table. `known.tsv` lists the places that are known, one line each with
its reason: `console` (the console does the same), `harmless` (harmless on a PC), `port` (the port's own code) or `open`
(the port answers differently from the console and nothing is mended; the summary names them after any new findings).
A row matches the checker, kind and function, or pair of functions for a race. For the undefined-behavior checker the
file must match too. A float that fits 32 bits needs no row: both compilers make the same of it. The findings sent to
`alignment.tsv` also need no row. Anything else unlisted is new, and the command fails. Most `bounds` rows for the
game stand for an array of two dimensions that the game walks with one index: the index is past one dimension's size
and still inside the array. When the source declares such a place whole, or a limit is put in front of it, take its
row out: it would hide the next fault of that kind in the function.

A bool that holds neither 0 nor 1 always needs its row, written from the code. The console tests the whole byte
and copies it whole. The port's unoptimized build tests the lowest bit, and where it copies the bool it keeps that
bit alone; an optimized build copies the byte whole. So 255 that is only tested is the same on both, 2 that is
tested is not, and 3 that is copied arrives as 1. Such a byte is mended by its declaration: in the game build it is
a byte, as the kind of a damage (`src/characters/unit_object_type.cpp`), of a melee hit (`unit_hit.h`) and a unit's
aiming mode (`src/characters/bipeds.cpp`) are; `port/compat/console_results_test.py` puts every value through each.

## The Windows program checked

The port links the 32-bit Windows program without clang's checker libraries. The undefined-behavior checker has a small
form that needs none: at a finding it calls a function named after the kind, and says nothing else. `undefined.c` has
those functions. They report the first 1,024 distinct places once each, to the file `HALO2_PORT_CHECKS_REPORTS` names
or to standard error. `reports.py` finds the function in the program's map and sorts it against the same list.

    python3 port/checks/states.py --checked --windows --play 2 --levels 900 --data DIR --xbe FILE -- --seconds 1500

It looks for six of the kinds: `shift`, `overflow`, `divide`, `null`, `bounds` and `bool`. A float outside a whole
number's range is left out, since without its value it cannot be told from the many that fit 32 bits; so are the
promises, which Linux asks of the same source. What it adds to a run on Linux is the port's own files for Windows.

There is no address checker. In its place the program has the C library check its heap after each recorded tick, under
Wine with marked bytes after each block. A `heap` finding says the heap check failed; Wine's line in `run.log` names
the block. The function is not known, and a read past a block is not found.

## The menus

    python3 port/checks/menus.py --part menus --data DIR

`port/menus/suite.py` plays a script for each way through the game's menus. `menus.py` is that command, with the same
arguments after it, on a game with both checkers and the software renderer. The exit status is 1 for a new finding and that
of `suite.py` otherwise. With `--threads` it is never 0 when something was not looked at
([above](#two-threads-at-once)).
`build/checks/menus/` has the reports, sorted after Ctrl+C too, and `--resume` goes on from there.
`--windows` plays the Windows program with the small checker under Wine, on the renderer a player has, with its reports
in `build/checks/menus-windows/`. The path that waits for a film (`idle-film`) needs the films' decoder there, which
`--film-decoder FOLDER` lays beside the program ([as for `port/menus`](../../menus/docs/paths.md#on-the-windows-program)).
On Linux the paths that look for the marker over a flag, a bomb or a ball (`rules-markers` and those named after it) are
called wrong: their runner finds the marker's record on the game's stack, behind a call from one short function. The
address checker keeps such records elsewhere, and makes that function longer than the runner allows for.

`--threads` plays the paths with the race detector instead, on either system, its reports in `build/checks/menus-threads/`
and `build/checks/menus-threads-windows/`. As with `run.py --threads` and `states.py --threads`, the number of threads
that draw is four unless the environment has another: in `HALO2_PORT_RASTER_THREADS` for the port's own drawing on the
processor, in `LP_NUM_THREADS` for Mesa's Vulkan driver that draws there (llvmpipe), which makes two threads for each. Both
would otherwise go by the number of processors, and the detector has numbers for 32 threads in all: with that driver a game
would end at its start on a PC with twelve processors or more. A game that comes to more than 32 all the same ends there, and
[such a run is no clean one](#two-threads-at-once).
