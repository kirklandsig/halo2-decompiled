# Recompiling

This page says what "finished" means for the decompilation, how close a
whole-game build from this repository is today, what it still needs (with the
rules for that work), and where the native port fits.

## The finish line

The project is finished when two things are true:

1. **Every function matches.** Every game and physics library function compiles to
   retail's bytes. `tools/check.py` measures this, and the count in the
   README's Status section is that number. **This half is done:** since
   2026-12-24 all 11326 game functions and all 1436 physics library functions
   match.
2. **The game builds from its own source.** The matched source, linked on its
   own, makes a complete program: every call, table and starting value comes
   from this repository.

The checker compares functions in a linked image with stand-ins.
The whole-game build tests how the pieces fit together.
This page tracks the second.

Libraries are not decompiled here: the C runtime, Direct3D, DirectSound, Xbox Live,
Bink and the rest of the SDK. The console's library code matches in a project of its own,
[halo2-xbox-libs](https://github.com/andrewnakas/halo2-xbox-libs). A console build links the SDK's own libraries,
and the native port replaces them (see [Native port](#native-port)).

## Latest whole-game build (2027-01-02)

Run `python tools/game_build.py --stubs --data` with the SDK and retail XBE.
Run `python tools/game_build.py` without options for unresolved symbols.
Reachability is measured separately.

- **Named globals.** Of 2767 globals, 2667 match, 92 match apart from an
  unverified pointer and 8 differ. No verified pointer is wrong.
- **Objects.** The [build](../tools/game_build.py) counts 1924 game sources,
  4 stub files and a generated entry point, 1929 objects in all. It keeps
  the out-of-line copies of inline functions the game calls.
- `g_sound_driver_channel_silence` still shows as differing. It holds retail's
  value; the comparison takes in 16 bytes after it.
- **A link that failed for a day and a half.** From the evening of 2026-12-27
  on, this build ended with one unresolved symbol, a counter that only the
  disc's sound library has: its stand-in in `src/stubs/constants.cpp` was
  hidden from this build. The check of the functions cannot see that.
  [test_game_build.py](../tests/test_game_build.py) checks the source for a replacement
  for each hidden definition.
- **One starting value that got lost and is back.**
  `g_impact_matching_normal_cosine` is worked out at startup again, as in
  retail (#1936).
- **Calls into the port.** Some code between `#if GAME_BUILD` and `#endif`
  asks the native port something. The header that declares such a call also has
  to answer in a program without the port, or this build stops. It did for two
  calls of the loading screen. [test_port_calls.py](../tests/test_port_calls.py)
  looks for an inline answer in the headers.

Run both checks with `python -m pytest -q tests/test_game_build.py tests/test_port_calls.py`.
They can catch missing definitions without linking. Only a link can confirm that every call resolves.

On 2026-12-24, on `main` at `7b0b4a2f4` (batch r1645, the first one with every
function matched: the pull requests up to #2330). The 2026-12-24 column is this
measurement. Since the 2026-12-23 column, measured at batch
r1625:

- **Unresolved symbols: 17 to 18.** The library's block writer, `0x2cb510`,
  has source now, because `0x1995a0` needed it to match. So it left the list,
  and the two library functions it calls, `0x2cb640` and `0x2cb960`, joined it.
- **Named globals: 2723 to 2725**, 8 of them still not at retail's value, the
  same 8 as before. The tool prints 2 that differ, not 1: the second is
  `g_sound_driver_channel_silence`, a constant of 4 bytes that holds retail's value. The link map
  does not name the constants that follow it, so the check compares 100 bytes
  there, and those constants stand in another order in the game build.
- **Source files: 1892 to 1895**, the 62 stub files included.
- The same 5 functions are not reachable.

On 2026-12-23, on `main` at `617b9cef1` (batch r1625: batches 688 to 696 and
698 to 702, the contributors' pull requests up to #2296 and the port merges up
to #2295), since the 2026-12-21 column, measured at batch r1577:

- **Unreachable functions: 8 to 5.** The three that only other unreachable
  functions called are in the image now.
- **Globals that differ: 8 to 1.** Codex lane P's rounds 752 to 754 set the
  three angle limits `g_actor_idle_look_pitch_limit`, `g_actor_idle_look_yaw_range` and `g_actor_idle_look_pitch_range`, and `g_visibility_slot_byte_scale`,
  `g_view_default_horizontal_fov`, `g_placement_octree_leaf_radius` and `g_placement_octree_search_radius`, in startup code as retail does, so the
  image holds zero there like retail's. Only `g_placement_full_turn_radians` (2 pi) is left.
- **Named globals: 2739 to 2723.** The tool's count needs no correction any
  more: it prints 1 that differs, not 13.
- **Source files: 1890 to 1892**, the 62 stub files included.

On 2026-12-21, at batch r1577 (batches 686 and 687, #2218 and #2219,
DigitalEpidemic's #2199, and Scarlet-Noble's #2220 and #2221), since the
2026-12-20 column, measured at batch r1572, every row reads the same except
that there is one named global fewer: batch 686 matches `0x2e9e0`, whose saved
records and their count are now one record, `g_lens_flare_glow_list`, in place of the two
globals `g_lens_flare_glow_list` and `g_4c1a04` (see [The globals](#the-globals)). The same 8
functions are not reachable.

On 2026-12-20, at batch r1572 (batches 681 to 685, #2208 and #2212 to #2215,
andrewnakas's #2207, Roasted-Codes's #2209, and the port merge #2216), since
the 2026-12-19 column, measured at batch r1565, every row read the same, the
globals included. #2207 matched `0x404b0`, #2209 matched `0x252554`, and
batches 682 and 683 matched one more function each.

On 2026-12-19, at batch r1565 (batches 679 and 680, #2200 and #2203,
andrewnakas's #2202 and #2205, and the port merges #2201 and #2204), since the
2026-12-18 column, measured at batch r1560, every row read the same, the
globals included. #2202 matched `0x1e34e0` and brought `0x262ba0` to 338, and
batch 680 matched two more functions.

On 2026-12-18, at batch r1560 (batch 678, #2191, and andrewnakas's #2190,
#2193, #2194 and #2197), since the 2026-12-17 column, measured at batch r1548
(batch 673, #2175, andrewnakas's #2173 and the port merge #2174), every row
read the same except the globals: there were two named globals fewer, because
#2194, the first body of 0x195a40, reads `g_game_results_event_index` and `g_game_results_last_holder_event_time` as fields
of the results object they belong to.

On 2026-12-17, since the 2026-12-16 column, measured at batch r1538 (batch
665, #2150, and the port merge #2151), every row read the same except the
globals: there were eight more named globals, and five more differed from
retail's image. Batch 670 (#2167)
gives nine globals the values retail's startup code stores in them, with
seven new named constants to copy from, and batch 669 (#2164) does the same
for the first-person view range with two more. Batch 672 (#2171) links the
physics solver's registration record, one more named global. Batch 673
(#2175) reads two globals as parts of the objects retail keeps them in: one
as a field of the presence-name cache, one through the player slots. So
there were ten named globals more and two fewer. On 2026-12-16, since the
2026-12-15 column, measured at batch r1509 (batch 645,
#2117), every row reads the same except the globals (see
[The globals](#the-globals)): there are six named globals fewer, because
Codex lane F round 623 and andrewnakas's #2126 and #2128 read them as fields
of the two objects they belong to, and the physics library's allocator
object no longer differs. On 2026-12-15, since the 2026-12-14 column,
measured at batch r1501 (batch 638, #2106), every row read the same except
the globals: Codex lane B round 630 (batch 644, #2116) defines the
physics library's allocator object `g_physlib_game_allocator` with its 16 KiB startup stack,
so there is one more named global, and one word of it differs from retail's
(see [The globals](#the-globals)). On 2026-12-14, since the 2026-12-13
column, measured at batch r1485 (batch 622, #2085), one more object
compiles: Codex lane P round 744 (batch 637, #2105) adds
`src/cameras/view_limits.cpp`, where one startup object stores the four view limits
as retail's startup code does, so they no longer differ (see
[The globals](#the-globals)). At batch r1494 (batch 631, #2095) the column
still read as the 2026-12-13 one. On
2026-12-13, since batch r1474 (batch 612, #2071, and the port merge #2072),
one more object compiles:
#2063 by DigitalEpidemic moves 0x25dc0 unchanged into its own file, built
with `/Ob1` as retail's two out-of-line calls to it show. Three more
functions with source are reachable: batch 620 (#2083) gives the game build
retail's slot tables for the capsule and four pair agents. And batch 622
reads two separate globals as the fields of the texture table entry they
are, so there are two named globals fewer (see the port's stops below). On
2026-12-12, since batch r1446 (batch 587, #2036), one more object compiles,
six more functions with source are reachable (retail method tables from
Codex lane B round 628 and the batches since give them a place in the
build), and the globals change as [The globals](#the-globals) says. After
batch r1446 the column read 1887 objects, 17 unreachable functions, 3 of
2741 globals that differ and 7 of 2741 zero ones; there the named globals
went from 2732 to 2741 because Codex lane P's rounds 738 to 740 give shared
strings and tables their own named globals at retail's addresses:

| Step | 2026-12-02 | 2026-12-04 | 2026-12-06 | 2026-12-07 | 2026-12-08 | 2026-12-09 | 2026-12-10 | 2026-12-11 | 2026-12-12 | 2026-12-13 | 2026-12-14 | 2026-12-15 | 2026-12-16 | 2026-12-17 | 2026-12-18 | 2026-12-19 | 2026-12-20 | 2026-12-21 | 2026-12-23 | 2026-12-24 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Compile | all 1883 objects compile | all 1884 objects compile | all 1885 objects compile | all 1886 objects compile | all 1887 objects compile | all 1887 objects compile | all 1887 objects compile | all 1887 objects compile | all 1888 objects compile | all 1889 objects compile | all 1890 objects compile | all 1890 objects compile | all 1890 objects compile | all 1890 objects compile | all 1890 objects compile | all 1890 objects compile | all 1890 objects compile | all 1890 objects compile | all 1892 objects compile | all 1895 objects compile |
| Link with the stub files | links | links | links | links | links | links | links | links | links | links | links | links | links | links | links | links | links | links | links | links |
| Symbols left unresolved without the stub files | 36 | 25 | 17 | 17 | 17 | 17 | 17 | 17 | 17 | 17 | 17 | 17 | 17 | 17 | 17 | 17 | 17 | 17 | 17 | 18 |
| Game functions with source that the build cannot reach | 2357 | 994 | 104 | 50 | 35 | 31 | 31 | 17 | 11 | 8 | 8 | 8 | 8 | 8 | 8 | 8 | 8 | 8 | 5 | 5 |
| Named globals that differ from retail | 62 of 1560 | 129 of 2499 | 78 of 2534 | 4 of 2573 | 4 of 2770 | 3 of 2783 | 3 of 2774 | 3 of 2732 | 7 of 2740 | 7 of 2738 | 3 of 2739 | 4 of 2740 | 3 of 2734 (the check prints 8, see The globals) | 8 of 2742 (the check prints 13, see The globals) | 8 of 2740 (the check prints 13, see The globals) | 8 of 2740 (the check prints 13, see The globals) | 8 of 2740 (the check prints 13, see The globals) | 8 of 2739 (the check prints 13, see The globals) | 1 of 2723 | 1 of 2725 (the check prints 2, see above) |
| Named globals that are zero where retail sets a value | 124 of 1560 | 18 of 2499 | 7 of 2534 | 7 of 2573 | 7 of 2770 | 7 of 2783 | 7 of 2774 | 7 of 2732 | 7 of 2740 | 7 of 2738 | 7 of 2739 | 7 of 2740 | 7 of 2734 | 7 of 2742 | 7 of 2740 | 7 of 2740 | 7 of 2740 | 7 of 2739 | 7 of 2723 | 7 of 2725 |

From 2026-12-07 the globals rows leave out 13 globals that are references to
another object's fields, and a plain number is compared only up to the end of its
declared type (see The globals below); the earlier columns did neither.

### The 19 unresolved symbols

All 19 are library code, which this project does not decompile (see
[The finish line](#the-finish-line)):

| Count | What |
| --- | --- |
| 11 | the Bink video library |
| 7 | other library code: the page allocator's constructor and destructor, the network heap's constructor, the two functions that the block writer `0x2cb510` calls, and the checksum and the block decoder of the stream reader |
| 1 | a counter of the disc's sound library, `g_sound_processor_restart_count`. The version of the library that this build links with has none |

No game function is unresolved any more. The 8 game functions that were
missing on 2026-12-04 have source that matches, and
`g_sound_source_default_gain` is defined for the game build (#1845). The console
build takes the library code from the SDK's libraries, and the native port
replaces it.

### The 5 unreachable functions

A linked program keeps only the code its entry point can reach. These
functions have source, but nothing in the build points at them yet:

| Why | 2026-12-02 | 2026-12-04 | 2026-12-06 | 2026-12-07 | 2026-12-08 | 2026-12-09 | 2026-12-10 | 2026-12-11 | 2026-12-12 | 2026-12-13 | 2026-12-14 | 2026-12-15 | 2026-12-16 | 2026-12-17 | 2026-12-18 | 2026-12-19 | 2026-12-20 | 2026-12-21 | 2026-12-23 | 2026-12-24 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| only retail's read-only tables (virtual tables and constant dispatch tables) hold their address | 1451 | 541 | 71 | 26 | 24 | 21 | 21 | 9 | 6 | 3 | 3 | 3 | 3 | 3 | 3 | 3 | 3 | 3 | 3 | 3 |
| called only by other unreachable functions | 811 | 384 | 27 | 18 | 8 | 7 | 7 | 5 | 3 | 3 | 3 | 3 | 3 | 3 | 3 | 3 | 3 | 3 | 0 | 0 |
| inlined into every caller we have | 55 | 46 | 5 | 5 | 3 | 3 | 3 | 3 | 2 | 2 | 2 | 2 | 2 | 2 | 2 | 2 | 2 | 2 | 2 | 2 |
| referenced from initialized data | 10 | 7 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| no caller found yet | 30 | 16 | 1 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

### The globals

Of the 2725 named `g_` globals in the game image, 2627 hold retail's starting
value, 90 match except for a pointer value that is not verified yet, 1 differs
(`g_placement_full_turn_radians`, 2 pi), and 7 are zero where retail's value is not (2026-12-24,
batch r1645). `tools/game_build.py` prints 2626 and 2 that differ, because it
compares more than the 4 bytes of `g_sound_driver_channel_silence` (see the top of this page's
measurement). On 2026-12-23, of 2723 named globals, 2625 held retail's value and
the other counts were the same (batch r1625).

On 2026-12-21, of 2739 named globals, 2634 held retail's starting
value, 90 matched except for a pointer value that was not verified yet, 8
differed, and 7 were zero where retail's value is not (batch r1577;
one fewer than on 2026-12-18 to 2026-12-20, when `g_4c1a04` was its own global).
`tools/game_build.py` printed 2629 and 13 that differ, for the reason the next
paragraph gives. The five that differed beyond the 2026-12-16 count were
`g_visibility_slot_byte_scale`, `g_view_default_horizontal_fov`, `g_placement_octree_leaf_radius`, `g_placement_octree_search_radius` and `g_placement_full_turn_radians`, of the same
kind as the angle limits below: retail's image holds zero there and its
startup code stores 1/255, 70 degrees, 4, 40 and 2 pi, while the game build
gets the same values when it is built, since batch 670 (#2167) gives them
their start-up values. The other four globals that batch 670 gives start-up
values to, and the two of the first-person view range from batch 669 (#2164),
hold zero in the game build's image as in retail's. The one more global with
an unverified pointer is the physics solver's registration record that batch
672 (#2171) links: its own two pointers are right, but it is followed by an
object the link map does not name, so the check by content reads 8 bytes past
its end and counts one pointer there wrong. The eight named globals more than
on 2026-12-16 are the nine constants these start-up values copy from and the
registration record, less two that batch 673 (#2175) reads as parts of their
objects (a field of the presence-name cache, and the profile kept in the
player slots). On 2026-12-18 there are two fewer: #2194 reads `g_game_results_event_index`
and `g_game_results_last_holder_event_time` as two fields of the results object (the next slot of its
samples, and the time of its last event of one kind), so they are no longer
symbols of their own.

On 2026-12-16 (batch r1538 and #2151), of 2734 named globals, 2635 held
retail's starting value, 89 matched except for a pointer value that was not
verified yet, 3 differed, and 7 were zero where retail's value is not.
`tools/game_build.py` printed 2630 and 8 that differ: five more
globals (`g_vertex_stream_descriptor_table`, `g_render_mode_pass_table`, `g_surface_lighting_ray_table`, `g_actor_default_team_table` and `g_hs_no_operation_910_signature`) are
each followed in the link by an object the link map does not name, so the
check compares past their end into it. Their own bytes match retail's; the
check takes each global's size from where the next named object starts, and
in this link an unnamed one sits between. The six named globals fewer than
at batch r1509 are `g_render_light_flags`, `g_4ba018`, `g_4ba019`, `g_game_results_enabled`,
`g_game_results_locked` and `g_game_results_received_from_host`, now read as fields of the two objects they belong
to (Codex lane F round 623, and andrewnakas's #2126 and #2128). The physics
library's allocator object `g_physlib_game_allocator` now counts with the 89: the check by
content finds its pointer right. At batch r1509 the counts were 2641, 88, 4
and 7 of 2740, and the fourth that differed was new: Codex lane B round 630 (batch 644, #2116)
defines the physics library's allocator object `g_physlib_game_allocator`, whose constructor
gives it its 16 KiB startup stack. The one word of it that differs from
retail's is its pointer to its table of virtual functions. At batch r1501
the counts were 2640, 89, 3 and 7 of 2739; at batch r1494 (the same since
batch r1485) they were 2635, 89, 7 and 7 of 2738.
The two named globals fewer than at batch r1474 (2740, 2637 at retail's
value) are the texture table entry's two fields that batch 622 (#2085) reads
through the table.
Batch 599 (#2054) answers two of the port's stops in the game source.
`g_4e9c8c` becomes the local players' view state inside `g_camera_observer_cameras`, where
retail keeps it, so there is one named global fewer. The four view limits
`g_camera_default_fov` to `g_camera_maximum_distance` get the values retail's startup code gives them: the
default field of view of 70 degrees, its range of 1 to 110 degrees, and the
camera's greatest distance. Retail's image holds zero there and its startup code stores
the values; the game build stores them when it is built, so these four count
as differing although the game sees the same values from its first frame.
Since batch 637 (#2105) they no longer differ: Codex lane P round 744 moves
them to `src/cameras/view_limits.cpp`, where one startup object stores the values
when the game starts, as retail does, so the image holds zero there like
retail's. The three that still differ, `g_actor_idle_look_pitch_limit`, `g_actor_idle_look_yaw_range` and
`g_actor_idle_look_pitch_range`, are angle limits of 10, 10 and 5 degrees of the same kind:
retail's startup code stores them and the game build stores them when it is
built.
After batch r1446 the counts were 2642, 89, 3 and 7 of 2741.
Codex lane P's rounds 738 to 740 (batch 587) give the matchmaking tables and
shared strings their own named globals at retail's addresses, so the named
globals go
from 2732 to 2741, the bytes that hold retail's starting values go from
437601 to 452761, and the 3 that differ and the 7 zero ones are the same as
before. After batch r1439 (#2020, #2022 and #2024; the same after batch
r1443), the counts were 2629, 93, 3 and 7 of 2732. The render-state cache's 20 entries (#2020) and the window manager's nine
words (#2024) are now parts of their objects instead of separate globals, and
Codex lane P's round 737 places nine retail tables as retail stores them. So
the named globals go from 2752 to 2732, the bytes that hold retail's starting
values go from 432677 to 437601, and the 3 that differ and the 7 zero ones are
the same as before. After batch 581, #2011 (the same after #2014 and #2018),
2649 of 2752 held retail's starting value. Batch 581's Claude lane 11 round 229 reaches 22 retail addresses through
the objects that hold them (cast table slots, a count kept beside its table,
an asynchronous task's field, the shader input state, the arena, and widget, HUD
and video player views) instead of separate globals, so the named globals go
from 2774 to 2752 and no compared value changes. After batch 580, #2008, the
counts were 2671, 93, 3 and 7 of 2774: its Claude lane 7 round 294 reaches ten retail addresses through
the one object retail keeps there (a field of a larger object, or the global
another file already defines) instead of a separate global of their own, so the
named globals go from 2783 to 2774 and no compared value changes. After #1992,
which defines `g_physlib_shared_deactivator` beside its caller so that, as in retail, it is zero
in the image and built at startup (this also makes `0x3192c0` reachable), the
counts were 2680, 93, 3 and 7 of 2783.
After #1981 and #1990 the counts were 2679, 93, 4 and 7 of 2783: #1990
stores the network configuration and the sound emitter type
definition at retail's addresses with the descriptive names kept as aliases,
and gives three constant tables public linkage, so the pointers to them
verify. After #1988, which stores five actor behavior handlers and two of
their child tables at retail's addresses with the descriptive names kept as
aliases, so the pointers to them in `g_actor_behavior_handler_table`, `g_actor_behavior_root`, `g_actor_behavior_default` and
`g_actor_behavior_wait` are verified, the counts were 2669, 98, 4 and 7 of 2778 (#1986
left them as they were). After batch 568, #1976, which
brings Codex lane P's round 736: fourteen constant tables,
among them the gamepad button tables, the five elapsed-time limit pairs and
two animation transition tables, now have external linkage, so the game map
names them at retail's addresses with retail's contents, and the mesh draw
uses the one shared vertex descriptor table instead of a private copy), the
counts were 2659, 100, 4 and 7 of 2770, and #1983 left them as they were. After
batch 562, #1969, which brings Codex lane P's round 735 (five storage objects
at retail's base addresses, and nine strings and pointers named at retail's
addresses), the counts were 2645, 100, 4 and 7 of 2756, and batch 567, #1974,
left them as they were. After #1963, which names the script tables' address fields and
usage strings at retail's addresses, the counts were 2625, 104, 4 and 7 of
2740, and #1966 left them as they were. After #1956, whose 131 newly named token strings all hold
retail's values, the counts were 2563, 130, 4 and 7 of 2704. On 2026-12-07,
after #1932, the counts were 2401, 130, 25 and 7, after #1936 they were
2419, 132, 5 and 7 of 2563, after #1943 and #1945 2430, 131, 5 and 7, and
after #1947 to #1953 2431, 131, 4 and 7 of 2573. Codex lane P's rounds 731 and 732 (#1938 to
#1940) moved five separate globals into the objects retail keeps them in
(2558), and its round 733 (#1942) added 15 named globals holding retail's
values and verified one more pointer. Of the 20 that stopped differing after
#1932:

- **16 differed only after the end of their declared type.** The comparison
  used to run from each global up to the next global our source names, so it
  also compared the retail bytes after the end of the global's type. Those
  bytes belong to data that no global in our source covers yet, or to a type
  that is shorter than retail's. For a plain number the comparison stops at
  the end of its declared type. For anything else it stops at the next symbol
  of the link map or the next known retail address.
- **2 point into objects the link map does not list.** `g_hs_builtin_global_lookup_table` (the 1,053
  external global pointers) and `g_render_builtin_vertex_shader_table` hold the same pointer values as
  retail, but they point into a `static` array and a `const` table, which the
  linker gives no public name, so the comparison cannot check where they
  point. They now count as unverified instead of differing.
- **2 now hold retail's values:** `g_impact_matching_normal_cosine` and `g_hs_running_thread_index` (#1936).

The one that still differs (2026-12-23) is `g_placement_full_turn_radians` (2 pi). On 2026-12-17 to
2026-12-21 there were 8: the angle limits `g_actor_idle_look_pitch_limit`,
`g_actor_idle_look_yaw_range` and `g_actor_idle_look_pitch_range`, which retail fills at startup from two angle
constants while link-time code generation folded ours into fixed values
(#1936 lists what was tried), and, since batch 670 (#2167), `g_visibility_slot_byte_scale`,
`g_view_default_horizontal_fov`, `g_placement_octree_leaf_radius`, `g_placement_octree_search_radius` and `g_placement_full_turn_radians`: retail fills them at
startup from constants as well, and the game build's image already held
the values. Since Codex lane P's rounds 752 to 754 a startup initializer sets
the other seven, as retail does.
`g_physlib_shared_deactivator` no longer differs since #1992: retail's is zero in the image and
built by a startup initializer that calls `0x3192c0`, and ours now is too,
because it is defined in `src/physics_library/dynamics/physlib_entity_deactivator_selection.cpp` beside the function that
uses it. `g_hs_no_operation_910_signature`, a script function definition, no longer counts as
differing: retail's definition is 20 bytes (its fixed fields and three
parameter types), and the 6 bytes after it that differed are the start of
the next definition. The 7 that are zero where retail's are not are
`g_415440` to `g_4154d8`, `g_445470` and `g_46fbf0`, all in
`src/physics_library/base/physlib_solver_startup_values.cpp` and `src/physics_library/base/physlib_solver_startup.cpp`. They are the physics
library's license data, which this project leaves out on purpose: it is
third-party data, not game code, so it stays zero in our source. On 2026-12-06 the counts were 2309, 140, 78 and 7
of 2534, and on 2026-12-04 2213, 139, 129 and 18 of 2499.

Most of the unverified pointers are right already. The 93 globals with an
unverified pointer hold 232 pointers. The link map
names what they point at, but those targets have no retail address the
comparison knows, so it cannot place them. Checked by content on 2026-12-09
(after #1979 and #1985): 170 point at string literals whose bytes are
retail's, and 62 point at virtual tables where every slot holds the function
retail's table holds. That leaves no pointer unexplained (1 in 1 after #1992,
2 in 2 after #1981 and #1990, 8 in 8 after #1988, 15 in 11 on 2026-12-08,
after #1983):

- **No virtual table with slots that differ any more.** `g_juggernaut_engine` (the
  juggernaut engine) matches retail's table slot for slot, all 51 slots,
  since #1985 put slots 7 and 34 in retail's order. The table at
  `g_session_listings + 0x4` does since #1986, and `g_simulation_event_game_engine` (the game engine event)
  since #1983.
- **None point at objects with no retail address any more.** `g_damage_owner_none`,
  `g_virtual_memory_allocator` and `g_null_memory_allocator` (a constant table in `src/memory/virtual_memory.cpp`),
  `g_object_type_definition_table` (the sound emitter type definition), `g_network_configuration_online_file` (the network
  configuration) and `g_render_builtin_vertex_shader_table` (an unnamed constant table) point where
  retail's do since #1990, and the behavior handler objects `g_actor_behavior_handler_table` and
  `g_actor_behavior_root` since #1988.
- **`g_physlib_shared_deactivator`** is no longer on this list: it used to point at a virtual
  table where retail's value is zero, and since #1992 it is zero in the image
  like retail's.

13 more globals were left out of the counts from 2026-12-07 on: the game build
declared them as references to fields of another object (the eight
`g_game_results_valid` to `g_game_results_variant_flags` names were fields of the results object from #1866),
so they had no bytes of their own to compare. The source has no such references
today and names the field itself, as in `g_game_results.valid`. The earlier counts included
them, which put two of them among the differing globals and the other 11 among
those with an unverified pointer. The total falls as separate globals move into
the object retail keeps them in (see Shared objects below), and rises when the
game build adds globals of its own, such as the static initializer in #1917.

### Every measurement

Until 2026-12-24 this table was in the README, one row for each measurement;
the README keeps a few of them.

| Measured | Objects that compile | Links with the stub files | Symbols unresolved without the stubs | Functions with source not reachable yet | Named globals not at retail's starting value yet |
| --- | --- | --- | --- | --- | --- |
| 2026-12-02 | all 1883 | yes | 36 | 2357 | 186 of 1560 |
| 2026-12-04 | all 1884 | yes | 25 | 994 | 147 of 2499 |
| 2026-12-06 | all 1885 | yes | 17 | 104 | 85 of 2534 |
| 2026-12-07, after #1936 | all 1886 | yes | 17 | 102 | 12 of 2563 |
| 2026-12-07, after #1941 | all 1886 | yes | 17 | 94 | 12 of 2558 |
| 2026-12-07, after #1942 | all 1886 | yes | 17 | 79 | 12 of 2573 |
| 2026-12-07, after #1943 and #1945 | all 1886 | yes | 17 | 62 | 12 of 2573 |
| 2026-12-07, after #1947 | all 1886 | yes | 17 | 59 | 11 of 2573 |
| 2026-12-07, after #1949 | all 1886 | yes | 17 | 55 | 11 of 2573 |
| 2026-12-07, after #1951 and #1953 | all 1886 | yes | 17 | 50 | 11 of 2573 |
| 2026-12-08, after #1956 | all 1887 | yes | 17 | 46 | 11 of 2704 |
| 2026-12-08, after #1963 | all 1887 | yes | 17 | 46 | 11 of 2740 |
| 2026-12-08, after #1966 | all 1887 | yes | 17 | 38 | 11 of 2740 |
| 2026-12-08, after batch 562 (#1969) | all 1887 | yes | 17 | 38 | 11 of 2756 |
| 2026-12-08, after batch 567 (#1974) | all 1887 | yes | 17 | 35 | 11 of 2756 |
| 2026-12-08, after batch 568 (#1976) | all 1887 | yes | 17 | 35 | 11 of 2770 |
| 2026-12-08, after #1983 | all 1887 | yes | 17 | 35 | 11 of 2770 |
| 2026-12-09, after #1986 and #1988 | all 1887 | yes | 17 | 35 | 11 of 2778 |
| 2026-12-09, after #1981 and #1990 | all 1887 | yes | 17 | 32 | 11 of 2783 |
| 2026-12-09, after #1992 | all 1887 | yes | 17 | 31 | 10 of 2783 |
| 2026-12-09, after #1979 and #1985 | all 1887 | yes | 17 | 31 | 10 of 2783 |
| 2026-12-10, after batch 579 (#2006) | all 1887 | yes | 17 | 31 | 10 of 2783 |
| 2026-12-10, after batch 580 (#2008) | all 1887 | yes | 17 | 31 | 10 of 2774 |
| 2026-12-11, after batch 581 (#2011) | all 1887 | yes | 17 | 17 | 10 of 2752 |
| 2026-12-11, after #2014 and #2018 (batch r1434) | all 1887 | yes | 17 | 17 | 10 of 2752 |
| 2026-12-11, after #2020, #2022 and #2024 (batch r1439) | all 1887 | yes | 17 | 17 | 10 of 2732 |
| 2026-12-11, after #2025, #2026, #2028 and #2029 (batch r1443) | all 1887 | yes | 17 | 17 | 10 of 2732 |
| 2026-12-12, after batch 587 (#2036, r1446) | all 1887 | yes | 17 | 17 | 10 of 2741 |
| 2026-12-12, after batch 602 (#2057, r1464) | all 1888 | yes | 17 | 11 | 14 of 2740 |
| 2026-12-13, after batch 612 (#2071) and #2072 (r1474) | all 1888 | yes | 17 | 11 | 14 of 2740 |
| 2026-12-13, after batch 622 (#2085, r1485) | all 1889 | yes | 17 | 8 | 14 of 2738 |
| 2026-12-13, after batch 623 (#2086, r1486) | all 1889 | yes | 17 | 8 | 14 of 2738 |
| 2026-12-14, after batch 631 (#2095, r1494) | all 1889 | yes | 17 | 8 | 14 of 2738 |
| 2026-12-14, after batches 637 and 638 (#2105, #2106, r1501) | all 1890 | yes | 17 | 8 | 10 of 2739 |
| 2026-12-15, after batch 645 (#2117, r1509) | all 1890 | yes | 17 | 8 | 11 of 2740 |
| 2026-12-16, after batch 665 (#2150, r1538) and #2151 | all 1890 | yes | 17 | 8 | 10 of 2734 |
| 2026-12-17, after batch 673 (#2175), #2173 and #2174 (r1548) | all 1890 | yes | 17 | 8 | 15 of 2742 |
| 2026-12-18, after batch 678 (#2191), #2190, #2193, #2194 and #2197 (r1560) | all 1890 | yes | 17 | 8 | 15 of 2740 |
| 2026-12-19, after batches 679 and 680 (#2200, #2203), #2202, #2205 and the port merges #2201 and #2204 (r1565) | all 1890 | yes | 17 | 8 | 15 of 2740 |
| 2026-12-20, after batches 681 to 685 (#2208, #2212 to #2215), #2207, #2209 and the port merge #2216 (r1572) | all 1890 | yes | 17 | 8 | 15 of 2740 |
| 2026-12-21, after batches 686 and 687 (#2218, #2219), #2199, #2220 and #2221 (r1577) | all 1890 | yes | 17 | 8 | 15 of 2739 |
| 2026-12-23, after batches 688 to 696 and 698 to 702, the contributors' pull requests up to #2296 and the port merges up to #2295 (r1625) | all 1892 | yes | 17 | 5 | 8 of 2723 |
| 2026-12-24, with every function matched, after the pull requests up to #2330 (r1645) | all 1895 | yes | 18 | 5 | 8 of 2725 |
| 2026-12-25, after the pull requests up to #2381 | all 1838 | yes | 18 | 5 | 8 of 2794 |
| 2026-12-26, after the pull requests up to #2488 and the mend of two calls into the port | all 1877 | yes | 18 | 5 (counted on 2026-12-25) | 8 of 2769 |
| 2026-12-27, after the pull requests up to #2499 | all 1929 | yes | 18 | 5 (counted on 2026-12-25) | 8 of 2767 |
| 2026-12-29, after the pull requests up to #2546 and the mend of a stand-in and a starting value | all 1929 | yes | 19 | 5 (counted on 2026-12-25) | 8 of 2762 |
| 2026-12-30, after the pull requests up to #2576 | all 1929 | yes | 19 | 5 (counted on 2026-12-25) | 8 of 2767 |
| 2027-01-02, after the pull requests up to #2612 | all 1929 | yes | 19 | 5 (counted on 2026-12-25) | 8 of 2767 |

The goal is 0 in the last three columns, apart from library code: the
symbols still unresolved are all library code, which the console build takes
from the SDK and the native port replaces. A global counts as not at retail's
value when its starting bytes differ from retail's or it is zero where
retail's is not; 92 more match except for a pointer that is not verified
yet. A check by content found the pointers of the 90 of 2026-12-24 right.
From the rows of 2026-12-07 on, a plain number is compared only up to the end
of its declared type, and references to other objects' fields are left out;
the earlier rows did neither. `tools/game_build.py` prints 20 for the
2026-12-17 row and 15 for the 2026-12-16 row: five more globals are each
followed by an object the link map does not name, so the check reads past
their end into it. Their own bytes match retail's. For the same reason it
counts one pointer wrong on 2026-12-17, in the 8 bytes after the physics
solver's registration record that batch 672 (#2171) links; the record's own
pointers are right (see
[The globals](#the-globals)).

### What changed since 2026-12-04

- **Retail's read-only tables.** Machine 3's Codex lane B builds retail's
  virtual and dispatch tables from retail, a group at a time, keeping every
  match. Its rounds took most of the 541 table-only functions, and the
  functions they call, into the image. Its latest round (the listener,
  collector and sweep-array tables) took the unreachable count from 141 to
  120 on 2026-12-06, and the contributor pull requests below took it to 104
  the same day and to 103 on 2026-12-07. Its round 616 builds the shader
  cache at startup the way retail does, which brought one more function into
  the image (102). Its round 617 marks thirteen more table entries for their
  classes and keeps the contact arrays on one storage type (#1942); with
  #1941 below, the count fell from 102 to 79 on 2026-12-07, and #1943 and
  #1945 below took it to 62 the same day, #1947 to 59, #1949 to 55, and
  #1951 and #1953 to 50. Its round 618 (#1956) moves two functions that
  ours had inlined into files where their callers call them out of line, as
  retail does, and points four cleanup entries (the face array's, and the
  stream pair's and the registry's construction-failure entries) at their
  release functions, which took the count to 46 on 2026-12-08. Its round 619
  (batch 567, #1974) builds the 17-slot list table at `0x455e00` from one
  class, `c_physics_shape_list`, whose constructors and destructor are the
  table's entries, and names the release function of `c_physlib_simulation_island`'s
  allocation, so its unwind entries reach `0x30c110`. That brought three
  functions into the image (38 to 35): `0x2fc420`, the deleting entry
  `0x1eb3e0` and `0x30c110`.
- **Shared objects.** Machine 3's Codex lane P moves globals that retail keeps
  as fields of one object into that object (HUD flags, preferences, render
  state, the window manager, controller input, network settings), so every
  read and write lands where retail's does. Its round 730 moved six HUD
  flags, three preference fields and the map header's three fields into
  their objects (separate allocations 19 to 7). Round 731 moved the
  per-player talking-frame counts into the local engine state at `0x4e9af0`,
  and its gamepad, voice and particle storage followed as one set (#1940).
  That set moves one matched function, `0x185be0`, off its match by register
  scheduling alone, and the maintainer accepted it as a coin flip of the
  layout. Round 733 names nine codec strings and six map tables as globals
  holding retail's values (#1942). Round 734 points the text parser's token
  table at its 131 token names as named strings at retail's addresses
  (#1956), which added 131 globals to the comparison, all holding retail's
  values, and lets the table's own pointers verify. Round 735 defines the
  network transport block (`0x4cf790`), the player cache (`0x4cf970`), the
  depth parameters (`0x4850c4`), both visibility pools (`0x547f88`,
  `0x54aa68`) and the box corner tables (`0x413610`, `0x413690`) at
  retail's base addresses, and names the hopper and saved-game file names
  and the pointers to them at retail's addresses (batch 562, #1969): the
  comparison covers 16 more globals and 4 more pointers verify, so 20 more
  globals hold retail's values. Round 737 places nine retail tables as
  retail stores them, so nine more globals hold retail's values.
- **Claude lanes on the game build.** From 2026-12-10 machine 3's Claude lanes
  1, 7 and 11 work on game-build gaps. Lane 7 round 294 (batch 580, #2008)
  reaches ten retail addresses through the one object retail keeps there.
  Lane 1 round 233 (batch 581, #2011) builds the keyed list's tables
  `0x412b60` and `0x412b80` from its class, with retail's slots in order,
  so the swapped list no longer needs a stand-in class; the group's owner
  agreed to that rework on #9. That brought 14 functions into the image (all
  12 table entries, `0x2ec820` and `0x2ecb70`), from 31 to 17. Lane 11 round 229
  (batch 581) reaches 22 more retail addresses through the objects that hold
  them, so the named globals go from 2774 to 2752 with no compared value
  changed.
  Lanes 1 and 11 went back to matching on 2026-12-11, and lanes 4, 7, 12
  and 14 work on the [native port](#native-port).
- **Contributors:**
  - @coldspear: the network lifecycle object at `0x528000` as one global
    (#1841), the network page heap as a real page heap (#1857), the item type
    definition (#1861) and the 17 object type definitions (#1863) at retail's
    full size with their tables filled from retail, the allocator overrides
    (`0x12280`, `0x122c0`) defined by the game build itself (#1862), the
    results object at `0x510cb0` as one global (#1866), the `0x195a40` draft
    in the game build (#1871), and UI lists phase 3 (#1823, #1832, #1859:
    differing slots in the UI tables 92 to 24), and the five service
    registrations of the physics library that retail keeps at `0x461de4` to
    `0x461ee0`, linked into the startup list the way retail's initializers do
    (#1909), which brought those five functions into the image along with their
    three tables and the eight functions they call (16 in all). The 41 behavior
    slot handlers in `actor_behavior_evasion.cpp` to
    `actor_behavior_vehicle_board.cpp` now start with mask 0 and copy it at
    startup from a constant at its retail address, as retail's initializers at
    `0x3779a0` to `0x377de0` do (#1929), and the last four handlers in
    `src/ai/swarms/swarm_behaviors.cpp` and
    `src/ai/behaviors/actor_behavior_provoke_ally.cpp` the same way (#1932):
    globals that differ from retail 74 to 29, then 25.
    `g_impact_matching_normal_cosine` is computed at startup the way retail's
    initializer at `0x378170` does, and `g_hs_running_thread_index` starts at
    zero as in retail (#1936). The physics library's table at `0x414fd0` comes
    from its class `c_physlib_simulation_island`, which has retail's six
    virtuals in order and its five slot bodies as members, with the code
    unchanged (#1941); the image carries the table with all six slots agreeing
    with retail, which brought eight functions into the image (102 to 94).
    The triangle-terms pair agent at `0x412d48` and its swapped twin at
    `0x412d68` now come from their classes, in their own header on the shared
    single-contact base, with their six entries as members and the code
    unchanged (#1945); slots 1, 2, 4 and 6 agree with retail, and slots 0,
    3, 5 and 7 come from the shared base, which still differs from retail's
    shared functions. The box-box manifold pair agent at `0x412c90` comes
    from its class `c_physlib_box_pair_agent`, in its own header with retail's
    eight slots in order and its three entries as members with the same
    bytes (#1947), which brought those three functions into the image (62 to
    59); slots 0, 3 and 7 are the same shared forwarders. The physics library's
    clock table at `0x412248` comes from its class, in a small header on
    retail's base, with `0x2da0d0` and `0x2da0f0` as its members, and the array
    owner table at `0x4123d8` from one class with its constructor and destructor
    (#1949); both tables are in the image, which brought four functions in
    (59 to 55). Slot 0 of `0x412248` is retail's code in a copy of its own;
    whether `/GX` explains that is an open build-flag question. Slot 3 of
    the constraint table at `0x415360` is marked on the class that already
    had its body, so all eight slots agree with retail (#1951). The child
    lists kept for a pair of shapes and their swapped twin, tables
    `0x412c08` and `0x412c28`, hold their own deleting destructors in slot
    0, with the two unused stand-in classes dropped (#1953). Those two
    brought five functions into the image (55 to 50).
  - @NiceLikeTryce: the game state allocator built in place with retail's
    table at `0x453498` (#1837), the HaloScript external globals table with
    all 1,053 of retail's entries (#1838), `g_sound_source_default_gain` for the game build
    (#1845), `g_physlib_solver_jacobian_count_label` holding retail's text
    (#1906) at retail's 16 bytes (#1912), the two tables in `0x81f80` written
    with their real virtual table pointers (#1907), and the cache file table at
    `0x557c90` built by a static initializer that calls `0x2135c0`, as retail's
    initializer at `0x377f00` does (#1917), which brought `0x2135c0` into the
    image. The physics library's table at `0x4122f0` comes from the class
    `c_physlib_swept_shape`, with retail's 17 virtuals in order and its matched
    entries as members (#1943). With #1945, that brought 17 functions into the
    image (79 to 62). The script tables in `src/scripts/hs_script_execution.cpp`
    give `g_hs_external_global_definitions_table` external linkage, fill its 49
    nonzero address fields with retail's targets, and name the 14 usage strings
    of the type entries `g_hs_sequence_signature` to
    `g_hs_unit_filter_signature` at retail's addresses (#1963). The measurement
    after it compares 36 more globals than the one after #1956 and verifies 26
    more pointers. The physics library's shape tables `0x455dc8` and `0x455eb8`
    come from their classes, `c_shape_reference` and `c_physlib_tree_shape`,
    with retail's slots in order and the code unchanged (#1981), which brought
    `0x1eb3b0`, `0x2fc520` and `0x2df5d0` into the image (35 to 32). The network
    configuration and the sound emitter type definition are stored at retail's
    addresses, and three constant tables have public linkage (#1990), so the six
    pointers that pointed at objects with no retail address verify.
  - @Roasted-Codes: the listener interface's second slot, so slot 2 of the
    table at `0x45a78c` folds to retail's shared empty body (#1844), and the
    campaign options screen's three members `0x2c52af`, `0x2c5224` and
    `0x2c542b` on their own class, `c_campaign_loading_screen`, as retail's
    tables `0x45aea8` and `0x45ae38` have them (#1966). That brought eight
    functions into the image (46 to 38), among them `0x2c55c4`, the last one
    with no known caller.
  - @andrewnakas: `0x2902b0` builds in every configuration (#1814), and the
    drafts `0x2b5d0` (#2015) and `0x1fbac0` (#2022) match. `0x1fbac0` builds
    in every configuration with retail's signature, and the link walk enters
    its call cycle there.
  - @Scarlet-Noble: retail's virtual tables for the game engine event
    (#1983), `c_match_listing` (#1986) and the juggernaut engine (#1985), the
    actor behavior handler objects at retail's addresses (#1988), the
    postgame results object at `0x510cb0` as one object in both builds
    (#2018), the render-state cache at `0x4b81fc` with its 20 entries in its
    one array (#2020), the window manager at `0x54d598` with its nine
    words as its fields (#2024), and retail's store and load order in three
    matched functions, `0x40e90` (#2025), `0x33980` (#2026) and `0x1c810`
    (#2029), so that more of the globals they use sit where retail's do.

The whole-game build defines `GAME_BUILD=1`. The checker leaves it undefined.
All game and physics library functions match in the checker.

## What is needed now

Roughly in order of how much of the game each item brings into the image:

1. **Retail's remaining read-only tables.** 3 functions are reachable only
   through a table that retail keeps in `.rdata` and our source does not build
   yet (`0x2ed770`, `0x2ed7b0` and `0x3127d0`, on 2026-12-24). Building a table
   means giving its class the members retail's table lists, in retail's order,
   so the compiler emits the same table at the same size. Codex lane B finished
   its pass on 2026-12-11: the 9 left then were in five tables (four in the
   physics library, one game class) whose classes sat in contributors' finished
   files or waited on a maintainer's decision, so each needs its owner first; a
   single table or class is a good claim. The open tables, with their entries,
   class files and owners, are listed in
   [#9](https://github.com/kirklandsig/halo2-decompiled/issues/9#issuecomment-7491882594);
   since that list, `0x4122f0` (#1943), `0x412d48` + `0x412d68` (#1945),
   `0x412c90` (#1947), `0x412248` + `0x4123d8` (#1949), `0x415360` (#1951),
   `0x412c08` + `0x412c28` (#1953), `0x455e00` (batch 567, #1974) and
   `0x455dc8` + `0x455eb8` (#1981) and the keyed list `0x412b60` + `0x412b80`
   (batch 581, #2011) are done.
2. **Starting values.** 1 global differs from retail (see
   [The globals](#the-globals)). The 7 that are zero where retail's value is
   not are the physics library's license data, which stays out on purpose. Each
   needs its starting value from retail: numbers, a string, a pointer to
   another global or function, or a structure with its fields in retail's
   order. The 92 that match except for a pointer need that pointer checked
   against retail's target; a check by content found the 90 of 2026-12-24 right
   (see [The globals](#the-globals)). Done so far: `g_juggernaut_engine`, the
   juggernaut engine's virtual table, slot for slot (#1985), `g_physlib_shared_deactivator`,
   now zero in the image and built at startup (#1992), the
   six pointers to the animation table,
   the sound emitter type definition, the network configuration and a
   constant table (#1990), the behavior handler objects (#1988), the table
   at `g_session_listings + 0x4` (#1986), `g_simulation_event_game_engine`, the game engine event's virtual
   table (#1983), the 45 behavior slot handler masks (#1929, #1932),
   their seven `+0x4c` fields, which turned out to be padding (#1936), and
   `g_object_widget_dispose_table`, `g_actor_behavior_root` and `g_sound_driver_default_reverb`, which hold retail's tables (#1924).
3. **Shared objects.** Some globals that retail keeps as fields of one object
   are separate in our source, so the image allocates them on their own.
   Moving each into its object at retail's offset makes reads and writes land
   where retail's do. Codex lane P works on these; claim a whole object, not
   single fields. The postgame results object at `0x510cb0` is one object in
   both builds since #2018, and the render-state cache at `0x4b81fc` (#2020)
   and the window manager at `0x54d598` (#2024) are one object each in the
   game build.
4. **Functions with no known caller.** None are left. The five referenced
   from initialized data are in the image since #1909, and `0x2c55c4` came in
   with @Roasted-Codes' F2 work (#1966). Of the five still left out, a
   read-only table holds out three and two are inlined into every caller.
5. **Globals without an address.** Run `python tools/address_fields.py --found`
   after a full check. It prints candidate rows for `config/globals.csv` where
   the references in matching functions agree. Check each address against retail.
6. **Game-build measurements.** Add `--data` to `python tools/game_build.py --stubs`
   to write every named global to `build/game/data.tsv` after linking. The summary
   counts each retail address once and gives both globals and bytes for `same`,
   `differs`, `zero` (only retail has nonzero bytes) and `pointer unverified`
   (the other bytes agree, but a pointer lacks a known retail address). Map
   extents and known retail starts bound the comparison, with narrower bounds
   for scalars. Pointer totals show right, wrong and unverified targets and the
   globals holding wrong pointers. Named targets match by object and offset.
   The `by content` subtotal checks unplaced targets against the full string
   or each linked virtual-table slot. Reachability is still measured separately.

Library code is not on this list: the 19 unresolved symbols are all library
code, which the console build takes from the SDK and the native port replaces.

### Where a shared object's fields disagree

`python tools/address_fields.py g_frame_storage` reads the last full build and
prints the retail base that the fields pointing into an object imply, how many
agree on it, and the matching functions whose fields do not. It writes nothing.
A disagreement in a matching function means the object's layout, or the order
of the references, differs from retail's; those in unmatched functions are
only counted, as their fields need not line up. Without a name it lists only
symbols with a disagreement in a matching function. It skips addresses
that `check.py` verifies from `config/globals.csv` or a `g_<address>` name.
Symbols that share a
name are listed apart, each with its object file. Check a line against retail first: the map gives no sizes, so a
reference to unnamed data after a symbol also shows as a disagreement.

### Taking on game-build work

Say in a draft pull request what you are taking: the table (by its retail
address), the object or block of globals, or the class. Machine 3's lanes then
leave it alone. A draft with no new work for five days is closed, and its work
and credit stay.

### Rules for game-build changes

- **Keep every match.** The full check (`python tools/check.py`) must lose
  nothing. Some functions depend on the whole program's layout, so a change in
  one file can move a function in another file; only the full check catches
  that.
- **Keep the game linking.** `python tools/game_build.py --stubs` must still
  report 0 compile failures and 0 unresolved symbols. Put the before and after
  numbers from `python tools/game_build.py`, with and without `--stubs`, in the
  pull request.
- **Values come from retail.** Take a table's entries or a global's starting
  value from the retail image, and name the retail address you read in a
  comment, for example `// verified at 0x444ae0`.
- **Unmatched code goes behind `#if GAME_BUILD`.** A draft that does not match
  stays out of the checker's build, and its stub in `src/stubs/` goes inside
  `CONSOLE_ONLY(...)` ([port_differences.h](../include/base/port_differences.h)).
  A matched function's body changes only if it still
  matches.
- **Ask before build-flag or tool changes.** Compiler flags, `@flags` files
  and the tools are the maintainer's call; ask in the pull request first.

## First whole-game link test (2026-12-02)

The test ran on `main` at `225dcec33`. It compiled every source file with the
checker's flags and linked the result against the SDK's startup code and the
same SDK libraries the checker uses, with no stand-ins and no unresolved-symbol
override. The game's entry point is the matched `0x12190`.

| Step | Result |
| --- | --- |
| Compile | all 1883 objects compile |
| Link, with the inline-helper fix below and the checker's stub files | links |
| Symbols left unresolved without the stub files | 36 |
| Game functions with source that the build cannot reach | 2357 |
| Named globals that are zero where retail sets a value | 124 |

### Inline helpers

Some helpers are written `inline` in one source file and called from another.
The checker's stand-ins give each one a standalone copy, so every function
still checks, but a plain build has nothing to link against (49 references).
The test made each file keep a copy by taking the helper's address there.
`tools/game_build.py` does the same: when the first link reports such helpers,
it compiles their sources again with each helper's address taken and links a
second time.

### The 36 unresolved symbols

| Count | What |
| --- | --- |
| 12 | game functions with no source yet: `0x13450`, `0x195a40`, `0x1f6090`, `0x1fbac0`, `0x1fc7e0`, `0x289e0`, `0x2902b0`, `0x2b5d0`, `0x3bd00`, `0x6d4c0`, `0xb7430`, `0xb8540` |
| 2 | second names for bodies that already match |
| 11 | the Bink video library |
| 5 | other library code (one looks like zlib's inflate) |
| 3 | SDK functions that our source calls by a retail-address name instead of the SDK's own name |
| 3 | data constants that only the stub files define |

### The 2357 unreachable functions

A linked program keeps only the code its entry point can reach. These
functions have source, but nothing in the build points at them:

| Functions | Why |
| --- | --- |
| 1451 | only retail's read-only tables (virtual tables and constant dispatch tables) hold their address, and our source does not build those tables yet |
| 811 | called only by other unreachable functions |
| 55 | inlined into every caller (no standalone copy needed) |
| 30 | no caller found yet |
| 10 | referenced from initialized data |

Building the tables is the biggest single step. It brings back the 1451, and
most of the 811 with them.

### The 124 zero globals

Of the 1560 named `g_` globals in the game image:

- 1282 hold retail's starting value;
- 92 match except for a pointer value that is not verified yet;
- 124 are zero where retail's value is not (29.7 KB in all);
- 62 differ.

## Native port

The [native port](../port/README.md#what-works-today) builds the same game
with Clang. It replaces the console's graphics, sound, input and network
calls with code for the host. Changes the port needs in the game sit behind
`#if GAME_BUILD`. The checker leaves it undefined.

See [how the program is put together](../port/link/docs/program.md)
and [how to check a change](../port/link/docs/checks.md#a-change-that-must-change-nothing).
