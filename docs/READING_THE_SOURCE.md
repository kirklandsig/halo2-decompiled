# Reading the source

## Where to start

`src/` has one file for each subject, and the first words of a file's name are its
subsystem: `actor_...`, `sound_...`, `network_...`, `object_...`, `simulation_...`.
`havok_...` is the physics library. `include/` has the records and the declarations that
several files share.

What `src/weapons.cpp` offers to other files is declared in `include/weapons.h`, or in the
header of its subject where there is one. The headers at the top of a file say what it
depends on. A prototype in a `.cpp` file is for that file alone, or it stands there because
the header's types would clash with a view of the file's own. Only
`src/main_map_resources.cpp` declares all that it uses itself: with the headers in it, the
original compiler makes other code in the network sessions.

Most functions have a line above them that says what they do. Two files list everything:

| File | What it lists |
| --- | --- |
| [config/functions.csv](../config/functions.csv) | every function of the retail executable: its address, its size, the file it is in and the addresses it calls |
| [config/globals.csv](../config/globals.csv) | the game's variables: address, name, and what each one holds |

You know an address of the retail executable and look for its code? Search `src/` for
`@retail 0x163ba0` (without leading zeroes): the line below it is the function, here
`crc32_add_bytes`. A variable's address is in `config/globals.csv`.

You know a name from before December 2026, such as `function_163ba0`?
[RENAMES.tsv](RENAMES.tsv) has the old names and the new ones.

All these names were made here, from what the code does. They are not the original
developers' names.

## What the names say

| Spelling | What it is |
| --- | --- |
| `s_name`, `c_name`, `e_name`, `k_name` | a struct, a class, an enum, a constant |
| `g_name` | a variable of the whole program |
| `g_<address>` | a variable whose purpose the code does not tell yet |
| `field_1c`, `unknown_48` | a member of a record at that offset (in hex) whose purpose is not known yet |
| `pad_02`, `unknown24[...]` | room between the members that are known |

A name says what the readers and the writers of a value show. Where one is unclear, look
for where the value is set, compared or passed on.

## Records

A record that several files use is in `include/`; one that a single file uses stands above
the functions that use it. The same memory is sometimes declared twice, once whole and once
as a short "view" with the few members a file needs.

`CHECK_SIZE`, `CHECK_OFFSET` and `CHECK_LAYOUT` lines check, as the file is compiled, that a
record lies in memory as it does in the console's program. A union gives the same bytes more than one meaning.

## Why the code looks the way it does

The source is made to compile, with the compiler the console game was built with, to the
same bytes as the retail executable. So the order of some statements, a cast or a second
local variable can matter, though the meaning would be the same without it. In the renderer,
repeated reads, unused addresses and limits on inlining can all serve this purpose.
[DECOMPILING.md](DECOMPILING.md) explains how a match
is measured and what the compiler does.

| Comment | What it means |
| --- | --- |
| `// @retail 0x163ba0` | the function below is the one at this address of the retail executable |
| `// @flags /O2 ...` | the compiler options of this file |

`#if GAME_BUILD` marks the few places where the program for a PC needs something else than
the build that is compared with retail, for example one shared array in place of several
variables that only lay side by side on the console. The port itself is in
[port/](../port/README.md).
