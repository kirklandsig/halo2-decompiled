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
    python3 port/checks/run.py --address --undefined --command -- python3 port/runtime/test.py     # a test of the port's
    python3 port/checks/run.py --sort LOG...                            # sort reports that are there

What follows `--` goes to `port/play/run.py` as it is (the script, the seconds, the game's data, the player's
executable). The exit status is 0 when every finding is in the list of known ones, 1 when one is new.

| File | What it is for |
| --- | --- |
| `reports.py`, `known.tsv` | reads the checkers' reports and sorts them against the list of what is known |
| `states.py`, `states_compare.py`, `states_windows.py` | the same play on two builds, or once on a checked one; the comparison; the Windows program |
| `checks.c`, `marks.h`; `pools.c`, `page_caches.c`, `heaps.c`, `level_data.c` | how the address checker starts; the marks on the game's own memory, a file for each kind |
| `promises.c`, `undefined.c` | the reports of broken promises, and of the checker in a Windows program |
| `host/` | what is linked into some of these games only: the state writer (`states.cpp`), its gamepads and menu presses, the thread start |
| `test.py`, `*_test.py`, `*_test*.c*`, `testing.py` | the tests, a file for each subject, and what they share |

## Settings

| Setting | What it does |
| --- | --- |
| `--address` | the address checker, and the game's own pools, page caches, heaps and level data marked for it |
| `--undefined[=LIST]` | the undefined-behaviour checker: `shift`, `overflow`, `divide`, `null`, `bounds`, `float`, `bool`, `promises`, or the list given. Three more by name only: `alignment` and `shift-base` (a value at an odd address, a negative number shifted left: every x86 does both as the console did, so in the game's files they go to a table by function and not to the list, below) and `return` (a function that ends without a value: the checker stops the program there) |
| `--no-pools` | with `--address`: none of the game's own memory is marked, and the link stays as it is |
| `--game-opt L` | the game files' optimisation level (1 with a checker; see below) |
| `--tag T`, `--name N`, `--jobs J` | the build's folder under `build/port`, the run's under `build/checks` and `build/play`, files compiled at once (6). Two runs at once need a tag each |
| `--known FILE` | another list than `known.tsv` |
| `--command` | what follows `--` is another command of the port's, such as the test of a folder: see "The port's own tests" |
| `--build-only`, `--sort LOG...`, `--dry-run` | build and run nothing; sort reports and do nothing else; say the commands only |
| `HALO2_PORT_CHECKS_POOLS` | read by a checked game. Unset: every pool whose memory can be followed is marked. `state`: only the pools in the game state. `0`: none, as with `--no-pools`, without a new link |
| `HALO2_PORT_CHECKS_CACHES` | read by a checked game. Unset: a page cache's free pages are closed, and a new entry is opened in the bytes asked for, to the end of their last 512 (8 in the two small caches). `pages`: an entry's pages are opened whole. `0`: the caches stay unmarked |
| `HALO2_PORT_CHECKS_HEAPS`, `HALO2_PORT_CHECKS_LEVEL` | read by a checked game. `0`: the game's heaps of blocks, or a level's own data, stay unmarked |
| `HALO2_PORT_CHECKS_REPORTS` | read by a checked Windows program: the file its findings go to (unset: the standard error) |
| `HALO2_PORT_CHECKS_STATES`, `HALO2_PORT_CHECKS_STATES_DUMP` | read by a game that `states.py` built ("Two builds compared"): the file a line of the game's state goes to after every tick, and the tick after which the whole state is written once, to that name with `.state` behind it. Unset: neither is written |
| `HALO2_PORT_CHECKS_STATES_PLAY` | read by the same game, set by `states.py --play PADS`: how many gamepads play in a level by the tick, 1 to 4 (unset: none) |
| `HALO2_PORT_CHECKS_STATES_LEVEL` | read by the same game, set by `states.py --levels TICKS`: after so many ticks of a campaign level it is won and the next begins, and after the last one the program ends; a game of several players is over after as many (unset: never) |
| `HALO2_PORT_CHECKS_STATES_MAP` | read by the same game, set by `states.py --map NUMBER`: only the level of that map has those ticks, the levels before it are won after 30 (unset: every level) |
| `HALO2_PORT_CHECKS_STATES_GAMES` | read by the same game, set by `states.py --split-screen`: the program ends in the last of so many games of several players (unset: it goes on) |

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
lives in memory it cuts up itself, and this folder marks that by hand: the linker puts a function of `checks.c` or of
one of the four files beside it in front of each game function that hands such memory out or takes it back (`run.py`
reads their names from those files). What is given back is closed, and a use of it is reported as `use-after-poison`.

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
(`src/bipeds.cpp`) are; `port/compat/console_results_test.py` puts every value through each.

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

- the blocks an object carries behind its record. The game's function that adds such a block (`object_memory_append`)
  places it by the alignment its caller asks for; the callers ask for none, but for the two blocks of node
  orientations, and a block of 10 bytes a region comes before the animation's and the unit's;
- a script's stack, where a frame's values follow its header of 14 bytes;
- the network's byte streams, read wherever their cursor stands;
- some blocks of the drawing code in the console's memory.

A 32-bit ARM processor (ARMv7) allows such a read or write for one word or one half at a time. It stops at a
floating-point load or store, at a pair of words and at several registers at once. The game's files compiled for
one with clang, at three levels of optimisation, stop in 42 of the 208 functions in which the runs above and those
below read or write such a value:

| What stops | Functions |
| --- | --- |
| a floating-point load or store, 33 functions | the script functions `hs_object_blend_named_value`, `hs_evaluate_primary_light`, `hs_evaluate_secondary_light`, `hs_lighting_set_ambient`, `hs_units_can_see_object`, `hs_shadow_marker_set`, `hs_unit_blend_named_channel`, `hs_device_change_power`, `hs_device_snap_position`, `hs_camera_set_view_angle`, `hs_screen_fade_from_color`, `hs_screen_fade_to_color`, `hs_cutscene_show_subtitle`, `hs_sound_play_impulse`, `hs_sound_class_fade_gain`, `hs_hud_fade`, `hs_effect_fade_saved_frame`, `hs_evaluate_combine_numeric_operands`; units and their animations: `biped_play_pivot_effect`, `unit_turn_direction_within_limits`, `unit_clamp_aim_direction`, `unit_action_exit_with_velocity`, `biped_on_footstep_event`, `unit_animation_play_hit_reaction`, `unit_adjust_node_orientations`, `animation_blend_by_speed`, `unit_animation_periodic_layer_update`, `unit_animation_channel_blend_update`, `channel_elapsed_seconds_get`, `unit_animation_periodic_layer_active`, `c_animation_channel_advance`, `overlay_channel_reset_playback`; and `material_choose_detail_pass` |
| two or more words the compiler reads with one instruction, 9 functions, optimised builds only | the script functions `hs_object_clear_named_value`, `hs_evaluate_object_attachment`, `hs_unit_play_animation`, `hs_unit_play_relative`, `hs_camera_play_relative_animation`, `hs_model_request_resources`; `unit_animation_advance_channels`, `network_session_player_add`, `render_model_choose_permutations` |

Seven more copy a real by whole words with this compiler, which another may do through a floating-point register:
`hs_unit_set_health_limits`, `hs_bloom_set_brightness_threshold`, `hs_bloom_set_strength`, `unit_animation_stop_overlays`,
`unit_animation_periodic_layer_reset`, `c_animation_channel::copy_from` and `s_animation_state::channel_start`. This is
read from the compiled code; nothing was run on such a processor.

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
    python3 port/checks/states.py --checked --split-screen --levels 900 --data DIR --xbe FILE -- --seconds 1500
    python3 port/checks/states.py --game-opt 0 --flag=-ftrivial-auto-var-init=zero --data DIR
    python3 port/checks/states.py --compare FIRST.tsv OTHER.tsv [AGAIN.tsv]

The first plays the campaign's opening with nothing pressed, up to the second map. In the second two gamepads play, and
each level of the campaign is won after 3,000 ticks by the game's own function, so that one run goes through them all.
The menus' presses are a script's, each made as its screen comes: `port/play`'s for one player, one put together from the
parts in `host/menus.txt` for several, or the one named behind the `--`. `--play 3` or `4` is the port's experiment with
as many players in a campaign; `--difficulty legendary` chooses another difficulty than normal for two and more.

With `--split-screen` four gamepads play one game of each of the seven types on one screen, each on another map.

`--checked` compares nothing. It plays the same levels or games once on a build with both checkers, and sorts the
reports as `run.py` does: after a change the quick way to have the checkers see every level and every type of game.
`--checked --windows` does it on the Windows program ("The Windows program checked").

The game is built with `host/states.cpp` beside its start-up, which writes a line after every tick: the map's number,
the random seed, for each table of the game's state the number of its records and a sum of their bytes, a sum of the
objects and one of their places, and the places of the cameras that players aim through. The usual build plays twice:
what differs between those two runs is the clock's or the machine's doing and is left out. What differs between the two
builds alone is named with its first tick, and each level gets a line that says whether the seed and the objects' places
stayed the same in it. Each run also writes its whole state once, at the tick `--whole` names, and the fields that
differ there are named by their table, record and place; where a table parts earlier than that, the three are played once
more with the whole state written at that tick. Those files hold what the game made of the player's data and are
deleted. The exit status is 1 when a table's lines differ between the builds alone; the whole state also has addresses
of code in it, which are others in any two builds. `build/checks/states/` keeps the lines and `summary.txt`.

What the clock would decide is held still in every run (`host/states.cpp` says how for each):

| What | Why |
| --- | --- |
| a frame is one tick long, and in a level no frame waits for the screen | how many ticks a second there are does not matter to the play, and a run takes less time |
| the random seeds are set until a map's first tick has ended, and with them the number by which several players get their starting places | the game takes them from the clock |
| the second seed, for what is only seen and heard, is set again before each tick, for each object and before a tick's shots; and a seed of its own has whatever draws for the play, or as often as there is room for it: a hit on a player, the shaking of a player's camera, the effects, their particles, a sound, a unit's next idle movement, the choice of an animation and of a sound's recording | pictures, particles and sounds draw from it too, as often as the clock lets them, and one draw more moves every draw behind it. But an actor waits for as long as its line of speech lasts, a shot starts where the drawn movement of its weapon has the muzzle, a hit turns the player's view by a drawn angle, the help with the aim measures from the place of the camera, and an actor sees another by a line to its head |
| a voice moves nobody's face or hands | how far it has played is the sound device's time, and its data comes from the disk when it comes. The head goes with the face, and what an actor sees of another is a line to its head |
| while a frame's gamepads are read the clock says one tick after the last reading | a button held for so many milliseconds takes a weapon or a seat |
| with `--play`, what each gamepad holds on a tick is worked out from the tick alone (`host/states_play.h`: walks, turns, fire, grenades, blows, jumps, seats, a new choice every 24 ticks) | a person's or a script's press is read a frame earlier or later |

**The console's roundings.** An optimised build of the game rounds its floats where the console did
(`port/compat/float_unit.py`), by rules that it applies to what the optimiser has left, and an unoptimised one does not.
So the two differ in the last digit of some number from a level's first tick on, and that would hide everything else.
The other build is therefore made without that step (`-DPORT_PLAIN_FLOATS`), unless `--rounded` asks about the step
itself: then both builds are optimised and have it.

**What it shows today**, at normal difficulty; two gamepads play the levels that two can choose, unless a row says
otherwise:

| Compared | Played | The random seed and every object's place |
| --- | --- | --- |
| the unoptimised build and `-O2`, each float rounded as clang does it | all 13 levels, 7,799 ticks | the same |
| the player's Linux program and the player's Windows program under Wine | all 13 levels, 39,000 ticks | the same |
| the same two programs with one player | all 15 levels, 29,156 ticks | the same |
| the same two programs, on the hardest difficulty | all 13 levels, 11,700 ticks | the same |
| the same two programs, the campaign for four | all 13 levels, 11,700 ticks | the same, every whole object and the cameras too |
| the same two programs, four players on one screen | one game of each of the seven types, each on another map, 22,260 ticks | the same, and so is every table but those of what is only seen and heard |
| the unoptimised build and `-O2`, as in the first row, four players on one screen | the same games, 7,560 ticks | the same, and so is every table but those |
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

No two runs agree in the tables of what is only seen and heard (lights, decals, particles, effects, trails, cloth,
looping sounds, lines of speech): the summary names them in one line, and they never count as a difference between the
builds. An object is summed without what only a picture makes of it: some of a biped's bones are worked out when it is
drawn and not before. The tables of the actors, of what they follow and know (`tracking`, `prop`) and of the firing
points hold copied places, whose last two bytes nobody sets and nothing reads. Two runs of one build can also agree by
chance where the clock decides, and a late difference is the clock's more often than the compiler's: play the pair again.

## The Windows program checked

The compiler has no library of its checkers for a 32-bit Windows program. The undefined-behaviour checker has a small
form that needs none: at a finding it calls a function named after the kind, and says nothing else. `undefined.c` has
those functions. Each writes the place it was called from once, to the file `HALO2_PORT_CHECKS_REPORTS` names, and
`run.py` finds the function in the program's map and sorts it against the same list.

    python3 port/checks/states.py --checked --windows --play 2 --levels 900 --data DIR --xbe FILE -- --seconds 1500

It looks for six of the kinds: `shift`, `overflow`, `divide`, `null`, `bounds` and `bool`. A float outside a whole
number's range is left out, since without its value it cannot be told from the many that fit 32 bits; so are the
promises, which Linux asks of the same source. What it adds to a run on Linux is the port's own files for Windows.

There is no address checker. In its place the program has the C library look through its heap after every tick, under
Wine with marked bytes behind each block. A `heap` finding says that something was written past a block since the tick
before; Wine's line in `run.log` names the block. The function is not known, and a read past a block is not found.

## The menus

    python3 port/checks/menus.py --part menus --data DIR

`port/menus/suite.py` plays a script for each way through the game's menus. `menus.py` is that command, with the same
words behind it, on a game with both checkers and the software renderer. The exit status is 1 for a new finding and the
set's own otherwise. `build/checks/menus/` has the reports, sorted after Ctrl+C too, and `--resume` goes on from there.
`--windows` plays the Windows program with the small checker under Wine, on the renderer a player has, with its reports in
`build/checks/menus-windows/`. It has no decoder for films, so the path that waits for one (`idle-film`) is called wrong.

## The port's own tests

What a gamepad or another copy of the game sends can be cut short or make no sense, but in a played game it is all in
order. The tests of `runtime/`, `online/` and the other folders send the rest. With `--command` such a test runs as it is,
with the checkers in each of its compiler calls, and the reports of all its programs are sorted as a game's are:

    python3 port/checks/run.py --address --undefined --command -- python3 port/runtime/test.py

The exit status says whether a finding is new. The test's own answer counts without the checkers only: the address
checker takes half a gigabyte of a 32-bit program's addresses, which a test may count, and changes the instructions that
a test may look for. Three kinds are left out: `float` and `bool`, for which `port/compat/msvc_runtime.c` has functions
of its own, and the `promises`. The test of `graphics/` runs out of addresses with the address checker; with the other
it takes 24 minutes and has no finding. A test's parts for Windows do not link and count as failed, and
`port/compat/two_forms_test.py` has a finding on purpose, in the form without the port's part.

## Tests

    python3 port/checks/test.py

takes some ten seconds and needs no game data. The names in the list, those this folder stands in front of and the fields
that `host/states.cpp` reads must all be in the game's source.

## What has been played under the checkers

Under both, unless a row says otherwise. Every finding is in the list.

| Played | How far |
| --- | --- |
| The menus and the films | 37 of `port/menus`' 38 paths of one copy with no game (profiles, every kind of variant, a player's and a gamepad's pages, the lobbies), four of the campaign's five and eight that start a game (the ball, the bomb, rounds, extra time, gamepads pulled out at the end, the statistics); the three films, each to its end |
| The campaign alone, each level | its start, a checkpoint and the change to the next, with the unit put from trigger volume to trigger volume by a test's hand; a saved game loaded and saved again |
| The campaign alone, from the third level on | stretches of each level along its own way, driven by `play/`'s driver with a unit that nothing harms, so that scripts, fights, lifts, doors and checkpoints run as in play; five of the levels with one that can be killed, four of them on the hardest difficulty |
| The campaign for two on one screen | the third level, the first that two can choose, to its end by its own way, on the hardest difficulty too, where one death sends both back; stretches of the twelve behind it, by the tick on the hardest difficulty too. The players are killed one at a time and together, come back beside each other or at the last checkpoint, and go on in a later sitting from the level they had come to |
| The campaign for four on one screen, an experiment of the port's | the third level to its end by its own way, into the fourth; the seventh's first hall; stretches of all 13 levels, by the tick, and each level's trigger volumes with the first player put into them by a test's hand; each player's pause screen, and the way back to the last save |
| Games of four on one screen | one of each of the seven types, each on another map; on the Vulkan renderer with the wide picture under the undefined-behaviour checker alone |
| System link, two and three copies | twelve maps, the seven types: both weapons, grenades and blows on foot; a player who joins a game in progress; a host that vanishes, and one that leaves by its pause list; games that end by score, by time and by the host, the results and a second game |
| Vehicles, on one screen and over system link | a driver with a gunner, with a passenger and with both: driven, fired from, blown up with all aboard, and taken over by another player, who may be thrown out in turn |
| A stranger on the network | damaged and made-up packets by the ten thousand, sent at a host and at a client |

## Not done, or never tried

- Not marked: one tag of a level's data from the next (the tags lie side by side, and what ends one is not in the
  table), and the heap a packed state is unpacked with. A read past a global of the game's is not found either.
- A heap's block that the heap moved to close its gaps, or that a pass over the whole state went through, is open to
  the end of its last 16 bytes.
- The voices' two heaps were made in no run, so their marks, the menus' under other names, are untried in play.
- The values at odd addresses are counted and sorted and nothing is changed for them.
- The address checker ends the program at a run's 26th place: list or mend what it found, and run again.
- The Windows program under the address checker. Under the other it has played the campaign for two and for four and the
  games of four, by the tick, and 15 menu paths, and nothing was found that Linux had not found.
- The menus draw 5 to 8 frames a second in a run: a script for these runs makes each move a tap.
- Never played: the parts of the levels between the stretches in the table above, but for the places a test's hand put
  the unit; `port/menus`' paths of two and three copies, most that start a game, and half of the variants' options.
- On a loaded machine one check of the online part's test, that a client has the players where the host has them, fails
  in some checked runs and passes in the next. The checkers found nothing in either.
