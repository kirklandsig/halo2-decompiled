# Reading the source

## Where to start

Files in `src/` are grouped by subject. Their names often start with the subsystem,
such as `actor_...`, `sound_...`, `network_...`, `object_...` or `simulation_...`.
`havok_...` covers both the physics library and the game code that uses it.
`include/` holds records and declarations shared by several files.

For functions that other files call, look in the corresponding header or the header
for that subject. For example, `include/weapons.h` declares `weapon_has_ammunition`
and `src/weapons.cpp` defines it.

The `#include` lines show a file's dependencies. A `.cpp` file may declare a function
it uses privately or avoid a header whose types conflict with its own partial
description of a record.

`src/main_map_resources.cpp` declares many dependencies by hand. Including their
headers changes the order in which the compiler sees some functions. With whole-program
optimisation, that changes the machine code of 23 network session functions.

Most functions have a line above them that says what they do. Two indexes help you
find functions and named global variables.

| File | What it lists |
| --- | --- |
| [config/functions.csv](../config/functions.csv) | every function of the retail executable: its address, its size, the file it is in and the addresses it calls |
| [config/globals.csv](../config/globals.csv) | the game's variables: address, name, and what each one holds |

To find a function by its address in the original console executable (retail), run
`rg -i '@retail\s+0x0*163ba0\b' src/` from the repository root. Replace `163ba0`
with the address in hex. The `0*` allows for leading zeroes. This example finds
`crc32_add_bytes` in `src/crc.cpp`. Some markers name compiler-generated functions
and have no body below them.

Look up a named global in `config/globals.csv`. For a name such as `g_4c1a14`,
the name itself gives the address.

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

If a name is unclear, look for where the code sets the value, compares it or passes it on.

## Records

A record that several files use is in `include/`; one that a single file uses stands above
the functions that use it. The same memory is sometimes declared twice, once whole and once
as a short "view" with the few members a file needs.

`CHECK_SIZE` checks a record's size and `CHECK_OFFSET` checks a member's byte offset.
Both use `CHECK_LAYOUT`, which stops compilation if its condition is false.
A union gives the same bytes more than one meaning.

## Why the code looks the way it does

The aim is for the original compiler to produce the same machine code as retail.
Reordering statements, removing a cast or combining two locals can change the bytes
even when the function does the same thing. In the renderer,
repeated reads, unused addresses and limits on inlining can all serve this purpose.
[DECOMPILING.md](DECOMPILING.md) explains how a match
is measured and what the compiler does.

| Comment | What it means |
| --- | --- |
| `// @retail 0x163ba0` | the function below is the one at this address of the retail executable |
| `// @flags /O2 ...` | the compiler options of this file |

`#if GAME_BUILD` selects code for the playable build. For example, in
`include/render_state_cache.h` the PC build uses entries in one array for depth
settings that the retail comparison build declares as separate variables.
The port itself is in
[port/](../port/README.md).
