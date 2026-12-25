# port/checks: the game under the compiler's own checkers

The native port builds the whole game for Linux with clang. This folder builds that game with clang's two run-time
checkers and plays it under them, to find faults in the game's code that a PC shows and the console hid:

- the **address checker**: a read or a write past the end of a block of memory, of a variable on the stack or of one
  of the port's globals; a use of memory after it was freed; a use of a function's variable after it returned; and,
  with this folder's marks, a use of a record of the game's own pools after it was given back, an access past an entry
  of its page caches or past a block of its heaps, and one of a level's data that is not loaded;
- the **undefined-behaviour checker**: a shift by the type's width or more, a signed sum that does not fit, a division
  by zero, a use of a null pointer, an index past the end of an array, a float too large for the whole number it is
  turned into, a bool that holds neither 0 nor 1; and, by name, a value at an address its type does not allow. With it
  go the promises of the game's own source (`__assume`), which no compiler checks.

Each checker is an option of one command and is off unless asked for. With none the program is the port's own.

    python3 port/checks/run.py --address --undefined -- --script title --seconds 150 --data DIR
    python3 port/checks/run.py --address --undefined --build-only       # the program alone
    python3 port/checks/run.py --sort LOG...                            # sort reports that are there

What follows `--` goes to `port/play/run.py` as it is (the script, the seconds, the game's data, the player's
executable). The exit status is 0 when every finding is in the list of known ones, 1 when one is new.

## Settings

| Setting | What it does |
| --- | --- |
| `--address` | the address checker, and the game's own pools, page caches, heaps and level data marked for it |
| `--undefined[=LIST]` | the undefined-behaviour checker: `shift`, `overflow`, `divide`, `null`, `bounds`, `float`, `bool`, `promises`, or the list given. Three more by name only: `alignment` and `shift-base` (a value at an odd address, a negative number shifted left: every x86 does both as the console did, so in the game's files they go to a table by function and not to the list, below) and `return` (a function that ends without a value: the checker stops the program there) |
| `--no-pools` | with `--address`: none of the game's own memory is marked, and the link stays as it is |
| `--game-opt L` | the game files' optimisation level (1 with a checker; see below) |
| `--tag T`, `--name N`, `--jobs J` | the build's folder under `build/port`, the run's under `build/checks` and `build/play`, files compiled at once (6). Two runs at once need a tag each |
| `--known FILE` | another list than `known.tsv` |
| `--build-only`, `--sort LOG...`, `--dry-run` | build and run nothing; sort reports and do nothing else; say the commands only |
| `HALO2_PORT_CHECKS_POOLS` | read by a checked game. Unset: every pool whose memory can be followed is marked. `state`: only the pools in the game state. `0`: none, as with `--no-pools`, without a new link |
| `HALO2_PORT_CHECKS_CACHES` | read by a checked game. Unset: a page cache's free pages are closed, and a new entry is opened in the bytes asked for, to the end of their last 512 (8 in the two small caches). `pages`: an entry's pages are opened whole. `0`: the caches stay unmarked |
| `HALO2_PORT_CHECKS_HEAPS` | read by a checked game. `0`: the game's heaps of blocks stay unmarked |
| `HALO2_PORT_CHECKS_LEVEL` | read by a checked game. `0`: a level's own data stays unmarked |
| `HALO2_PORT_CHECKS_STATES`, `HALO2_PORT_CHECKS_STATES_DUMP` | read by a game that `states.py` built ("Two builds compared"): the file a line of the game's state goes to after every tick, and the tick after which the whole state is written once, to that name with `.state` behind it. Unset: neither is written |
| `HALO2_PORT_CHECKS_STATES_PLAY` | read by the same game, set by `states.py --play PADS`: how many gamepads play in a level by the tick, 0 to 4 (unset: none) |
| `HALO2_PORT_CHECKS_STATES_LEVEL` | read by the same game, set by `states.py --levels TICKS`: after so many ticks of a campaign level it is won and the next begins, and after the last one the program ends (unset: never) |
| `HALO2_PORT_CHECKS_STATES_MAP` | read by the same game, set by `states.py --map NUMBER`: only the level of that map has those ticks, the levels before it are won after 30 (unset: every level) |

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

The promises are asked by the port itself. The game's source says `__assume(e)` where it promises Microsoft's compiler
that e holds, most often `__assume(0)` in a switch's default. Where that is not so the console runs one of the cases all
the same, and the port goes on behind the switch. With `promises` the macro in `port/compat/msvc.h` asks each one while
the game runs, and `promises.c` writes a report beside the checkers' own for each place where one is broken, once a place.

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
  after each call. Two small caches are cut up by the same manager and marked to the end of an entry's last 8
  bytes: the letters' pixels, and the decals' corners in the game state. The seventh and last such manager hands
  out places in the graphics chip's program store, which is no memory.
- **The heaps.** The menus, the voices and the objects each cut blocks of any size from one piece of their own. What
  lies between two blocks is closed, with the rest behind the bytes a new block was asked for, and the heap's own
  header in front of each block, but for the objects' heap and one kind of the menus' blocks, whose headers the
  game reads in its own lines when it gives such a block back.
- **A level's own data** is one piece: a table, a room its structures are read into one at a time, and the tags. The
  room is closed but for the structure that is loaded, and so is what lies behind the data to the end of its last
  page. After the level is given up the whole piece is closed until it has a new owner.

A system link game of two players has 58 pools marked, 23 of them outside the game state, and in ten minutes
some 8,000 cache entries opened and 7,900 closed again. Played with these marks, the game stayed inside its
records, entries, blocks and levels, but for one place that is the console's own: a looping sound that would go over
to its next piece while as many of its kind play as may is ended there, and the pass over the voices reads a word of
its record just after the record was given back.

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
bit alone; an optimised build copies the byte whole. So 255 that is only tested is the same on both, 2 that is
tested is not, and 3 that is copied arrives as 1. Such a byte is mended by its declaration: in the game build it is
a byte, as the kind of a damage (`src/damage.cpp`), of a melee hit (`include/unit_hit.h`) and a unit's aiming mode
(`src/bipeds.cpp`) are; `port/compat/game_build_blocks_test.py` puts every value through each.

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

A 32-bit ARM processor (ARMv7) allows such a read or write for one word or one half at a time. It stops at a
floating-point load or store, at a pair of words and at several registers at once. The game's files compiled for
one with clang, at three levels of optimisation, stop in 42 of the 208 functions in which the runs above and those
below read or write such a value:

| What stops | Functions (a number is the game's address, `function_` before it in the source) |
| --- | --- |
| a floating-point load or store, 33 functions | the script functions 2a1720, 2a2280, 2a22d0, 2a2320, 2a2760, 2a2f80, 2a3c30, 2a4730, 2a48c0, 2a8c20, 2a9640, 2a9690, 2a9960, 2a9e00, 2aa2c0, 2aa590, 2ab270; units and their animations: e4c50, c7840, cba50, 1bf50, eac90, e5040, 10ff40, 112070, 1cd8a0, 208310, `channel_elapsed_seconds_get`, `unit_animation_periodic_layer_active`, `c_animation_channel_advance`; 10dc70, 10eaf0, `overlay_channel_reset_playback` |
| two or more words the compiler reads with one instruction, 9 functions, optimised builds only | the script functions 2a1770, 2a1c30, 2a3520, 2a3600, 2a8aa0, 2ac4b0; 111650, `network_session_player_add`, `render_model_choose_permutations` |

Seven more copy a real by whole words with this compiler, which another may do through a floating-point register:
2a3f60, 2ac700, 2ac750, 114240, `unit_animation_periodic_layer_reset`, `c_animation_channel::copy_from` and
`s_animation_state::channel_start`. This is read from the compiled code; nothing was run on such a processor.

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

A 32-bit program has 4 GB of addresses, and the address checker and a Vulkan driver that draws on the processor can
use them up between them. A new campaign on a loaded machine ended so, in the driver's library, as the second map
began: the checked game held 3.0 GB with no free piece above 16 MB, the port's own build 2.3 GB with one of 1.2 GB.
The report is `out of memory`, and `--sort` calls it new: it is no fault of the game's. `--graphics software` behind
the `--` draws without that driver, and the same campaign goes on in 1.5 GB.

## Two builds compared

A checker names a place where the source breaks a rule. `states.py` looks from the other end: it plays the same thing
on two builds of the game, the usual one and one at another optimisation level, and names the first tick at which their
states part. What the language leaves open, a compiler may answer another way when it optimises more.

    python3 port/checks/states.py --data DIR                             # builds, plays, compares
    python3 port/checks/states.py --play 2 --levels 3000 --data DIR --xbe FILE -- --seconds 1500
    python3 port/checks/states.py --rounded --play 2 --levels 3000 --data DIR --xbe FILE -- --seconds 1500
    python3 port/checks/states.py --windows --play 2 --levels 3000 --data DIR --xbe FILE -- --seconds 1500
    python3 port/checks/states.py --game-opt 0 --flag=-ftrivial-auto-var-init=zero --data DIR
    python3 port/checks/states.py --compare FIRST.tsv OTHER.tsv [AGAIN.tsv]

The first plays the campaign's opening with nothing pressed, up to the second map. In the second two gamepads play, and
each level of the campaign is won after 3,000 ticks by the game's own function, so that one run goes through them all.
The menus' presses are a script's, each made as its screen comes: `port/play`'s for one player, `host/two_players.txt`
for two, or the one named behind the `--`.

The game is built with `host/states.cpp` beside its start-up, which writes a line after every tick: the map's number,
the random seed, and for each table of the game's state the number of its records and a sum of their bytes. The usual
build plays twice: what differs between those two runs is the clock's or the machine's doing and is left out. What
differs between the two builds alone is named with its first tick, and each level gets a line that says whether the seed
and the objects' places stayed the same in it. Each run also writes its whole state once, at the tick `--whole` names,
and the fields that differ there are named by their table, record and place; where a table parts earlier than that, the
three are played once more with the whole state written at that tick. Those files hold what the game made of the player's
data and are deleted. The exit status is 1 when the builds differ. `build/checks/states/` keeps the lines and
`summary.txt`.

What the clock would decide is held still in every run (`host/states.cpp` says how for each):

| What | Why |
| --- | --- |
| a frame is one tick long, and in a level no frame waits for the screen | how many ticks a second there are does not matter to the play, and a run takes less time |
| the random seeds are set until a map's first tick has ended, and with them the number by which several players get their starting places | the game takes them from the clock |
| the second seed, for what is only seen and heard, is set again before each tick, for each object, effect, choice of an animation and of a sound's recording, and before a tick's shots are fired | pictures and particles draw from it too, as often as the clock lets them. But an actor waits for as long as its line of speech lasts, and a shot starts where the drawn movement of its weapon has the muzzle |
| while a frame's gamepads are read the clock says one tick after the last reading | a button held for so many milliseconds takes a weapon or a seat |
| with `--play`, what each gamepad holds on a tick is worked out from the tick alone (`host/states_play.h`: walks, turns, fire, grenades, blows, jumps, seats, a new choice every 24 ticks) | a person's or a script's press is read a frame earlier or later |

**The console's roundings.** An optimised build of the game rounds its floats where the console did
(`port/compat/float_unit.py`), by rules that it applies to what the optimiser has left, and an unoptimised one does not.
So the two differ in the last digit of some number from a level's first tick on, and that would hide everything else.
The other build is therefore made without that step (`-DPORT_PLAIN_FLOATS`), unless `--rounded` asks about the step
itself: then both builds are optimised and have it.

**What it shows today**, with two gamepads playing the levels that two can choose, at normal difficulty:

| Compared | Played | The random seed and every object's place |
| --- | --- | --- |
| the unoptimised build and `-O2`, each float rounded as clang does it | all 13 levels, 7,799 ticks | the same |
| the player's Linux program and the player's Windows program under Wine | all 13 levels, 38,138 ticks | the same in the first eleven; in the last two they part as two runs of the Linux program did |
| the same two programs with one player | all 15 levels, 29,156 ticks | the same |
| `-O1` and `-O2`, both with the console's roundings | the third to the fifth level | apart within 64 to 315 ticks |

The last row says that the rounding step's answer hangs on the level its file is optimised at. Only `-O2`, a player's,
has been held against the console's results.

One place in the game's source came to light this way: a contact block whose distance nobody set, so that crates which
settle on each other lay elsewhere in each build. The console's stack holds 0 there, and `src/havok_weld_entry_append.cpp`
sets it.

**The Windows program.** `--windows` plays the player's Linux program and the player's Windows program, both at `-O2`
with the console's roundings, the Windows one under Wine, in the prefix that `port/winplay` keeps. The program is
`port/link.py`'s own Windows link made once more with `host/states.cpp` in it. The linker for Windows has nothing that
puts a function in front of a C++ one, so the game's ones get another name in copies of their objects.

The last but one command compares the usual build with one in which every variable that a function makes and does not
set is cleared: what differs then was made from whatever the stack held.

No two runs agree in the tables of what is only seen and heard (lights, decals, particles, effects, trails, looping
sounds, lines of speech): the summary names them in one line, and they never count as a difference between the builds.
The actors' table and the firing points' hold copied places, whose last two bytes nobody sets and nothing reads. Two
runs of one build can also agree by chance where the clock decides. Play the pair again before believing a small
difference that comes late. In the campaign's fourteenth level the clock still reaches the play: with some seven times
as many pictures drawn, a second run of one build lay apart there for 714 of 3,000 ticks, and in no other level.

## Tests

    python3 port/checks/test.py

builds a small program from the game's own pool code with `checks.c` in front of it and runs one case for each thing
the marks must and must not report (a pool in the state, in a block of the page allocator and over the console's
memory, an entry of a page cache, a block of a heap, a level's own data, and each way such memory goes to a new owner),
one for each check of both checkers, the thread start with and without this folder's form, the command's settings and
its reading and sorting of reports, the table by function, the list (each row must name a function that is in its file)
and each fault that was mended, from the game's own file. It needs no game data.

## Not done, or never tried

- Not marked: one tag of a level's data from the next (the tags lie side by side, and what ends one is not in the
  table), and the heap a packed state is unpacked with. A read past a global of the game's is not found either.
- A heap's block that the heap moved to close its gaps, or that a pass over the whole state went through, is open to
  the end of its last 16 bytes.
- The voices' two heaps were made in no run, so their marks, the menus' under other names, are untried in play.
- The values at odd addresses are counted and sorted and nothing is changed for them.
- The address checker keeps 25 places a run and ends the program at the next one: list or mend what a run finds,
  and run again.
- Only Linux. The Windows program was never built with the checkers.
- The menus draw 5 to 8 frames a second in a run, where a d-pad press held a second or more is several moves of a
  menu's focus: a script for these runs makes each move a tap, and begins on a cache no run has used (on a used
  one the main menu was seen to open on another entry than the first).
- Played under both checkers: the menus; the game's three films, each to its end; the campaign from its first map's
  opening to its last map, each map's start, a checkpoint, and the change to the next, with the player's unit put from
  trigger volume to trigger volume by a test's hand; stretches of the third to the fifteenth level along their own
  way, walked, driven and fought by the driver of `play/` with a unit that nothing harms, so that their scripts,
  fights, lifts, doors and checkpoints run as in play, and of five of them with one that can be killed, four on the
  hardest difficulty; the campaign with two players on one screen, stretches of every level that two can choose (the
  third to the fifteenth), who are killed one at a time and together and come back beside each other or at the last
  checkpoint, and who go on from the level they had come to in a later sitting, the third level on the hardest
  difficulty too, where one death sends both back; a saved game loaded and saved again; a split-screen game; system
  link games of two and three copies on twelve multiplayer maps in the seven kinds of game: fire on foot with both
  weapons, grenades and blows, a third player who joins a game in progress, a host that vanishes and one that leaves
  by its pause list, a game that ends by its score, by its time limit and by its host, the results, and a second game
  after it; and vehicles in split screen and over system link: a driver with a gunner, with a passenger and with both,
  driven, fired from and blown up with all aboard, and a vehicle whose driver, gunner or passenger is thrown out by
  another player, who may be thrown out in turn. Never played: the parts of the levels between those stretches, where
  only the places a test's hand put the unit have run.
- Checked copies on a loaded machine can be too slow for one check of the online part's test, that a client has the
  players where the host has them: it fails in some runs and passes when the same game is played again. The checkers
  found nothing in either.
