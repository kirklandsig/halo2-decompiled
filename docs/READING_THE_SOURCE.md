# Reading the source

## Where to start

`src/` holds the game's code, and `include/` the declarations that several files share,
including records (structs and classes that group related fields). Both are divided into
the same folders by subject: `src/weapons/projectiles.cpp` has its header at
`include/weapons/projectiles.h`. [The map of the folders](../src/README.md) says what is
in each. A folder's own page explains the subject and has a line for each file.

File names often start with the subsystem, such as `actor_...`, `sound_...`,
`network_...`, `object_...` or `simulation_...`. `physlib_...` covers both the physics
library, in `src/physics_library/`, and the game code that uses it, in `src/physics/`.

No two files share a name, and an `#include` gives the name without a folder.
This finds a file:

```
git ls-files '*/weapons.h'
```

`src/stubs/` stands apart. It has stand-ins for code outside the game, which only the
byte comparison needs.

For functions that other files call, look in the corresponding header or the header
for that subject. For example, `include/weapons/weapons.h` declares `weapon_has_ammunition`
and `src/weapons/weapons.cpp` defines it.

The `#include` lines show a file's dependencies. A `.cpp` file may declare a function
it uses privately or avoid a header whose types conflict with its own partial
description of a record.

`src/maps/main_map_resources.cpp` declares many dependencies by hand. Including their
headers changes the order in which the compiler sees some functions. With whole-program
optimization, that changes the machine code of 23 network session functions.

Most functions have a comment above them that says what they do. Two indexes help
you find functions and global variables in the original console executable (retail).

| File | What it lists |
| --- | --- |
| [config/functions.csv](../config/functions.csv) | each retail function's address, size in bytes and source file where available |
| [config/globals.csv](../config/globals.csv) | named globals, their retail addresses and what they hold |
| [config/library_versions.csv](../config/library_versions.csv) | library functions that are another version on the disc, and how they differ |

The `calls` column in `config/functions.csv` lists the targets of direct calls
and jumps that pass control to another function instead of returning.

To find a function by a word, search for the word in front of a bracket. This lists the functions
that have "grenade" in their names, with file and line:

```
grep -rnE '^\S.*grenade\w*\(' src
```

The [index by word](README.md#where-do-i-find-) has the most common questions.

To find a function by its retail address, run
`rg -i '@retail\s+0x0*163ba0\b' src/` from the repository root. Replace `163ba0`
with the address in hex. The `0*` allows for leading zeroes. This example finds
`crc32_add_bytes` in `src/base/crc.cpp`. Some markers name compiler-generated functions
and have no body below them.

For a global such as `g_4c1a14`, the name itself gives the retail address in
hex. These globals need no row in `config/globals.csv`.

To look up an old name such as `function_163ba0`, see
[RENAMES.tsv](RENAMES.tsv). Its last column gives the new name.

A link to a file directly in `src/` or `include/`, from the time when neither had folders,
leads nowhere now. [FOLDERS.tsv](FOLDERS.tsv) has the old path of every file and the new one.
A file that had another name before that time is in `RENAMES.tsv`. Both tables show the names
of the physics library as they begin today, with `physlib_`. They had another prefix before.

These names were chosen here, from what the code does. They are not the original
developers' names. Those with `physlib_` belong to the physics library, which a third
party made, or to the game's code that uses it. [PROVENANCE.md](../PROVENANCE.md) has the
rules.

## What the names say

| Spelling | What it is |
| --- | --- |
| `s_name`, `c_name`, `e_name`, `k_name` | a struct, a class, an enum, a constant |
| `g_name` | a global variable, sometimes private to one file |
| `g_<address>` | a global whose purpose is unclear |
| `field_1c`, `unknown_48` | a member of unclear purpose at that byte offset in hex |
| `pad_02`, `unknown24[...]` | padding or bytes of unknown purpose at that offset in hex |
| `physlib_name`, `c_physlib_name` | something of the physics library, or of the game's code that uses it: `c_physlib_world` is its world, `s_physlib_vector4` a vector of four numbers |
| `s_name_view`, `c_name_view` | a short view of a larger record: `c_physlib_rigid_body_view` has the parts of a rigid body that the game's code uses |

If a name is unclear, look for where the code sets the value, compares it or passes it on.

## Records

Look for a shared record in `include/` and a private one above the functions
that use it. Some files declare the same record separately. A file may also
use a short "view" of a larger record that names only the members it needs.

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
| `// @stub 0x3e2330` | the empty function below stands in for the library function at this address, which is not part of this source (`src/stubs/`) |
| `// @flags /O2 ...` | compiler options for this file, read from the first 30 lines |

The build adds these options after its defaults. If the file has no such line
in the first 30 lines, the build takes the options from `config/files.json`.

`GAME_BUILD` is defined for the whole-game build and the native port. The checker
leaves it undefined when it compares functions with retail. Most differences are one
line of the source, by a name of `include/base/port_differences.h`: `PORT_RETURN_IF(...)`
stands for nothing in the checker's build, and `CONSOLE_ONLY(...)` for nothing in the
port. `include/base/math/float_rounding.h` has the names for where a number is rounded.

To read the game as it is on the disc, pass over each name that begins with `PORT_` and what
is in its brackets. Three names hold something of the console's: `PORT_OR_CONSOLE(a, b)`, where
`b` is the console's form, and `PORT_ROUNDED(x)` and `PORT_UNROUNDED(x)`, which are plain `x` there.

Longer code of the port's stands in a header of its own under `#if GAME_BUILD`.
For example, `include/rendering/render_depth_state.h` makes `g_render_state_depth_function`
and `g_render_state_depth_write_enabled` entries in `g_render_state_cache` at
indices 57 and 64. The first selects the depth comparison. The second controls
whether drawing writes depth. For the checker, `src/rendering/render_device.cpp` defines
them as separate variables.

The port itself is in [port/](../port/README.md).
