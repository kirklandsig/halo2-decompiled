# Names, in two compilers' ways

The game's names are Microsoft's, and the linkers read some of them wrongly or find two bodies for one. Neither the
source nor the objects change for it: the links work on copies of the objects, and this page says what is changed there.

## Microsoft names and the linkers

A Microsoft name such as `?v3@c_main_menu_screen@@UAEXXZ` carries `@`, and both Linux linkers read `name@rest` as a
version of `name`: GNU ld takes every class's function `v3` for one symbol, and ld.lld cannot leave such a name
open at all. So link.py links from copies of the objects (`link-objects/`) in which `@` is `~`, a character no name
uses, and turns every name it reads back into the real one. The game's objects and every list keep the real names.

**A file's own copy of another file's function.** One file may write `static` before a copy of a function that a header
declares for every file. The console's compiler kept such a copy to its file. clang lets the others see it: Linux's
linkers then drop it for the full definition, and Windows' linker stops at the two. So `own_copies.py` makes it its
file's own again on both systems, and that file calls it, as on the console. The summary names each.

Where a strong and a weak definition of one variable meet, the linkers keep the strong one. `duplicates.tsv` lists each
such pair with what the program holds.

## A name the port and the game both have

Some names exist twice: one of the port's files defines it, and the game's source does too. **One rule holds for both
systems: the game's own is kept, except where the program would come through it to a function nobody has written, and
with the port's would not.** There the port's stays until the game's is whole, and the change back needs no edit. A
definition the port's file marks as weak is a placeholder for a program without the game and always gives way.
`doubled_known.tsv` can also give a name to the port on purpose. Before either linker starts, the definition that is
not kept is turned into a reference to the other one, so no linker chooses, whatever the order of the files; the
Windows link takes the Linux link's answers.

The summary prints every such name with the side that is kept and why, `doubled.tsv` lists them, and after the link
both programs are asked whose they hold. A name `doubled_known.tsv` lacks is marked `NEW`, one it says something
else of `CHANGED`: read both definitions, then set the row right. There are 16:

| Name | Kept | Is it right |
| --- | --- | --- |
| `zlib_pack_buffer`, packs the state of a game for a machine that joins and the report after a game | the port's | yes, until the packing library's own two functions (`0x2cb640`, `0x2cb960`) are written: the game's calls them |
| `main_time_wait_for_vblank`, the wait for the display | the port's, on purpose | yes: the console's loop keeps the processor busy for most of a picture, the port's sleeps until the same moment |
| the network page allocator's table of functions | the port's, on purpose | yes: the game calls through all fourteen entries, and the game's file gives one |
| `session_lobby_leave_both`, `session_party_machine_count`, `session_party_player_count`, the session's end and its counts | the game's | yes: the port's do nothing and answer 0 |
| ten globals: `g_window_manager`, `g_render_globals_definition`, `g_level_baked_lighting`, `g_loaded_level_section`, `g_scenario`, `g_tag_instances`, `g_current_game`, `g_game_time_globals`, `g_session_lifecycle_state`, `main_globals` | the game's | yes: the port's are null or zeros, so that its tests link without the game |

**A name the port looks for under an old type.** The linker's name of a variable holds its type. Once the game's source
gives one another type, a port file that names the old one reads its own empty placeholder. The summary's last line then
says `THE PORT READS AN EMPTY PLACEHOLDER`, with the file and the name to write there. The link goes on.

## A program with a function missing

**A link that lacks a function the game can come to fails, on both systems** (status 4). `whole.py` cuts the objects
at their functions and variables and follows what each one names from the program's start: calls, addresses, tables of
functions. A missing name that is reached is an error. The last line of the output names each one with who calls it,
and no program that lacks it is left in the tag's folder; without a Linux program no Windows one is made. Where the
name is missing because a game file does not compile, that line begins with the file, the compiler and its first error.
A missing name the game never comes to is only listed. `missing.tsv` has them all, with the way there.

The walk finds too much rather than too little: a table counts whole when one entry may be used, and a call that a
test in front of it never lets through counts too. So `missing_known.tsv` holds the ones a person has read and
accepts, with why, as `reached` or `not reached`; the second kind fails again as soon as something calls it. It has
two, both `not reached`: the packing library's functions above. `--allow-missing` goes on, and `--run-through` implies
it; the last line then says `NOT A WHOLE GAME` and names them. A link of some files alone (`--files`) or with Linux
names cannot be whole and only lists.

## The game's C runtime calls

The console linked its C library into the game. The port's compiler layer (`port/compat/`) gives the names whose
host meaning differs in a way the game relies on. The other 36 that the game's objects call (`memset`, `sqrt`,
`strncpy` and `fgets` among them) have definitions of the port's in `game_runtime.c`, `port_game_<name>`, and the link
points the game's copies at them. Each hands the call
to the host's function after it has realigned the stack, since the game's code keeps 4 bytes and the host's library
is built for 16, and reads its arguments one by one first, since the compiler would otherwise move two doubles in
one aligned step that faults on the game's stack. The port's own code keeps the host's names.

`runtime-calls.tsv` lists every such name with the file that answers it. A compiler may write a call of its own for a
loop of the game's. When no file of the port answers it, the output ends with `THE GAME CALLS THE PC'S OWN` and the
name: read what it does with the game's stack and its 2-byte characters, and keep it out with a flag in `port/probe.py`.

## Inline-only functions

A function that is inline in its own file and called from other files gets no copy a linker could take. For each file
that defines one, link.py compiles a generated unit (`keep/<file>.cpp`) that includes the game file and uses each
such function; the unit's object takes the file's place. `keep.tsv` says which form kept each. In the port's link
these are 71 functions of 51 files, and 111 of 76 with `--game-opt 2`, where more functions are expanded in place
and lose their copy. No compiler flag does the same.

## Names inside another object

The game's source names a global by its console address. Where one file defines a record there and another defines a
variable of its own inside it, the game has one piece of memory and a link would have two: the writer of the record
writes one, the reader of the name reads the other. link.py finds such names by the addresses in them and the sizes
in the objects (`inside.py`), and makes each one a place in the record, in the link's copies of the objects for Linux
and for Windows. After each link it asks the program whether every joined name is where it belongs.

An object is taken as one record that holds a name when no other object begins inside it and ends past it, and when
the game's code uses it at that place or further on; otherwise it is an array declared too long, and is left alone.
Constants are left alone too, since two copies serve as well as one. Start values must agree.

34 names lie in 4 records, 31 of them in the drawing's state. `inside_known.tsv` has them and the three objects that
are declared longer than they are, with why. A name that has to be joined and cannot be (a start value that
contradicts the record's, a table that may need its alignment) gets a line `CANNOT BE JOINED`, no program is linked,
and link.py ends with status 6. `--allow-apart` goes on all the same, and `--no-join` leaves every name apart, for a
comparison.

## Linux names (the bridge)

`--compiler gcc`, and clang with `--target linux`, build the game with the host's own C++ conventions. These links
are for measuring: they show what the source takes from Microsoft's compiler. They cannot play the game, and the
player's build does not use them.

In such a link the game asks for `_Z18bink_close_decoderPv` and the port defines `?bink_close_decoder@@YGXPAX@Z`.
link.py writes a jump from one name to the other when a unit compiled with the link's own compiler shows that both sides
agree on the calling convention and the bytes of the arguments (`linux-names.tsv` has every name, with what was found).
It bridges members, constructors, data and tables of virtual functions the same way, and the other way round for the
names the port's own code uses. `member_tables.cpp` takes the place of two objects whose tables the game builds by hand.
`game_runtime.c` has 11 more functions for these links (`operator new` and `delete`, the guards of static objects,
64-bit division).

Where such a link ends:

- clang's Linux target compiles 1,853 of the 1,872 files. Twelve compile-time size checks fail in the others (a pointer
  to a member function is 8 bytes there and 4 in Microsoft's layout), whose names are then missing.
- Past them, a class with a virtual destructor has one slot more than in Microsoft's layout, and the source has classes
  that name such slots by number. A build that plays the game would need these declarations changed, class by class.
- GCC reads 312 files. The others hold Microsoft's inline assembly. GCC's objects get `-fcheck-new -fno-rtti
  -fno-exceptions -fno-stack-protector`.
