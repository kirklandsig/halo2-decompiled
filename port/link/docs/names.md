# Names, in two compilers' ways

If a name is missing, defined twice or points at the wrong place, this page explains how `port/link.py` decides
what the linker should see. It changes copies of the object files. The source and the original objects stay as they are.
Look for `summary.txt` and the lists below in `build/port/TAG/`. `--tag` sets `TAG`, which defaults to `link`.

## Microsoft names and the linkers

A Microsoft name such as `?bink_close_decoder@@YGXPAX@Z` contains `@`. Both Linux linkers read `name@rest` as a
version of `name`. GNU ld can then take functions of different classes for one symbol, and ld.lld cannot leave
such a name undefined. In `link-objects/`, `link.py` replaces `@` with the first of `.`, `~` and `#` that no
name uses. It puts `@` back in the lists.

**A file's own copy of another file's function.** A header declares a function for all files. One file also
defines a `static` copy for its own use. clang can make that copy visible to other files as a weak definition.
A weak definition gives way to a strong one of the same name.
The Linux linkers then discard it in favor of the strong definition in another file. The Windows linker rejects
the pair. On both systems `port/linker/own_copies.py` makes the weak copy private again. The summary names each Linux copy and counts the Windows objects changed.

Where a strong and a weak definition of one variable meet, the linkers keep the strong one. If the sizes differ,
`duplicates.tsv` lists the pair and the size the program kept.

## A name the port and the game both have

For names both define, `whole.py` chooses which definition to keep. The Linux link handles marked replacements and GCC's own thunks separately.

1. A weak definition in the port is a placeholder for tests without the game. It always gives way.
2. A row marked `port` in `doubled_known.tsv` gives the name to the port.
3. Otherwise `whole.py` tries the game's definition. If following calls and addresses from the program's
   entry points now leads to another missing function or variable, it keeps the port's definition.
   This is what `port until the game's is whole` means in `doubled_known.tsv`.

The linker itself drops the weak placeholders. For the other pairs `link.py` turns the losing definition into
a reference to the winner before linking. The Windows link follows the Linux link's choices for pairs it also finds, except for weak port placeholders.

The summary and `doubled.tsv` give each choice and its reason. After linking, `link.py` checks what each
program kept. `NEW` means the name has no row in `doubled_known.tsv`. `CHANGED` means the choice differs
from the row. Read both definitions before adding or correcting a row.

| Name | Kept | Is it right |
| --- | --- | --- |
| `zlib_pack_buffer`, packs the state of a game for a machine that joins and the report after a game | the port's | yes, until the packing library's own two functions (`0x2cb640`, `0x2cb960`) are written: the game's calls them |
| `main_time_wait_for_vblank`, the wait for the display | the port's, on purpose | yes: the console's loop keeps the processor busy for most of a picture, the port's sleeps until the same moment |
| the network page allocator's table of functions | the port's, on purpose | yes: the game calls through five of its fourteen entries, and the game's file gives one |
| `session_lobby_leave_both`, `session_party_machine_count`, `session_party_player_count`, the session's end and its counts; `level_find_multiplayer_map`, a map in the game's list | the game's | yes: the port's leave call does nothing and the others return 0 |
| `g_window_manager`, `g_render_globals_definition`, `g_render_targets`, `g_level_baked_lighting`, `g_loaded_level_section`, `g_scenario`, `g_tag_instances`, `g_current_game`, `g_game_time_globals`, `g_session_lifecycle_state`, `main_globals` | the game's | yes: the port's are null or zeros, so that its tests link without the game |

**A name the port looks for under an old type.** A variable's Microsoft name includes its type. If the game
changes the type and a port file still uses the old name, both definitions survive. The port then reads its
own empty placeholder. Look for `THE PORT READS AN EMPTY PLACEHOLDER` in the summary. It gives the file
and the new name to write there. The link goes on.

## A program with a function missing

**By default a full build with Microsoft names fails with status 4 if it can reach an unaccepted missing function or
variable.** `whole.py` follows calls, addresses and tables of functions from the program's entry points.
`missing.tsv` lists the missing names and, for each one reached, the path back toward the start.

The summary names the callers. If game files failed to compile, it gives the compiler and the first errors too.
If the Linux check fails, `link.py` makes no `image-run.elf` and skips the Windows link.
If the Windows link refuses a reachable missing name, it removes the Windows executables.
A [missing name used by a Windows port file](program.md#the-windows-image) can also give status 4
even when the game cannot reach it.

The check counts a whole table even when only one entry is used. It can also count a call that a test always
prevents. `missing_known.tsv` records the names a person has reviewed and why each is safe to leave out.
`reached` accepts a name even if the program can reach it. `not reached` accepts it only while it stays out
of reach. Both packing functions above are in the second group.

`--allow-missing` lets the build go on with a warning, `NOT A WHOLE GAME`. To run past missing functions
as well, see [Stand-ins and missing names](program.md#stand-ins-and-missing-names). A build of only some
game files or with Linux names reports what it can reach without failing this check.

## The game's C runtime calls

The console linked its C library into the game. `port/compat/` supplies the functions whose behavior on the
host differs in a way the game relies on.

On Linux, `link.py` redirects calls such as `memset`, `sqrt`, `strncpy` and `fgets` in the game's objects to
`port_game_<name>` in `game_runtime.c`. Each function realigns the stack before calling the host's library.
The game guarantees 4-byte alignment and the library may need 16. Where the fixed arguments take 16 bytes
or more, the function reads them separately. A single aligned load of two doubles could fault on the game's stack.

The port's own calls keep the host's names. On Windows `game_runtime.c` supplies no functions.

`runtime-calls.tsv` lists every such name with the file that answers it. A compiler may write a call of its own for a
loop in the game. In a link with Microsoft names, look for `THE GAME CALLS THE PC'S OWN` in the summary.
It names calls that go straight to the host's library. Check what each does with the game's stack and
its 2-byte characters. If the compiler added the call, look in `port/probe.py` for a flag to prevent it.

## Inline-only functions

The compiler may leave out the callable copy of an inline function that another file needs. `link.py` then
generates `keep/<file>.cpp`. It includes the game file and takes the address of each missing function or calls
it. The generated file's object takes the original's place if it keeps the original definitions.
`keep.tsv` says which functions were kept and how. Optimization can leave more functions without a callable copy.

## Names inside another object

One file may define a record and another a variable at the address of a field in that record.
On the console a write to the field changes the variable. A linker would give them separate storage.

`inside.py` gets console addresses from `config/globals.csv` or from names such as `g_4e6978`.
It can also find a record's address by subtracting a field's offset from its address.
It uses the sizes in the Linux objects to find overlaps. Where the two names should share storage,
`link.py` puts the variable at its offset in the record in both systems' object copies.
It checks the addresses in the last available Linux image and in the Windows programs.

`inside.py` leaves constants apart. It also leaves a record apart if another object begins inside it and ends
past it. Otherwise it looks for code that uses the record at the inner name's offset or beyond it. For an array
the use must go beyond the offset. The record's initial contents can also show that it extends that far.

`inside.tsv` gives each decision and its reason. A matching decision in `inside_known.tsv` overrides
the rule unless either variable is read-only. An inner variable can supply an initial value where
the record has zeros.

If a required join would put two different nonzero numbers in the same place or break a required alignment,
look for `CANNOT BE JOINED`. By default this stops the runnable links with status 6. `--allow-apart` lets them proceed
with those names apart. A failure to apply the joins to Windows objects still stops the Windows build. `--no-join` leaves every name apart for comparison.

## Linux names (the bridge)

`--compiler gcc`, and clang with `--target linux`, build the game with the host's own C++ conventions. These links
are for measuring: they show what the source takes from Microsoft's compiler. They cannot play the game, and the
player's build does not use them.

In such a link the game asks for `_Z18bink_close_decoderPv` and the port defines `?bink_close_decoder@@YGXPAX@Z`.
`link.py` writes a jump between matching function names. Where the names alone do not settle the match,
it asks the compiler to check the calling convention and the size of the arguments. It can also make a jump
from a port name to a game name. For data it changes the name in the object copy. For virtual functions it
builds a table whose entries jump through the port's table. `linux-names.tsv` records the decisions.
`member_tables.cpp` replaces two allocators whose tables the game builds by hand. `replaced.tsv` shows which definitions the image kept.
See `PORT_GAME_RUNTIME_LINUX_NAMES` in `game_runtime.c` for the extra functions for these links (`operator new` and `delete`, the guards of static objects,
64-bit division).

The bridge cannot fix a different class layout. A pointer to a member function takes 8 bytes here and 4 in
Microsoft's layout. A virtual destructor takes an extra slot, and some classes refer to slots by number.
GCC also cannot read Microsoft's inline assembly. See [what each compiler can
build](../../compat/docs/compiler.md#current-numbers).

GCC's objects get `-fcheck-new -fno-rtti -fno-exceptions -fno-stack-protector`.
