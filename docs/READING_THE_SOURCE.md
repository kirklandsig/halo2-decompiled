# Reading the source

## Where to start

To see how the pieces fit, follow [one frame from input to the picture](../src/main/README.md).
A frame is one pass through the main loop. A tick is one step of the game world.
Read [`main_loop_run_frame`](../src/main/main_loop_frame.cpp) down to `game_loop_run_ticks`.
Switch to [game_loop.cpp](../src/main/game_loop.cpp) for the tick, then return to the frame for the camera and drawing.

For a particular rule, start with [a question about play](../src/README.md#you-want-to-know-how-) or
[a word you know from the game](README.md#where-do-i-find-). Open the linked file
and search for the function name. If you land on a declaration, keep going to the body.

For example, a thrown grenade is a projectile. In [projectiles.cpp](../src/weapons/projectiles.cpp),
look for `projectile_resolve_collision(`. You pass a declaration and a call during flight.
In the definition, follow `_response_attach` to see [how a grenade sticks](../src/weapons/README.md#how-does-a-grenade-stick).

`src/` holds the game's code, and `include/` the declarations that several files share,
including records (structs and classes that group related fields). Both are divided into
the same folders by subject: `src/weapons/projectiles.cpp` has its header at
`include/weapons/projectiles.h`. [The map of the folders](../src/README.md) says what is
in each. Each subject folder has a page that explains the subject and lists its files.

File names often start with the subsystem, such as `actor_...`, `sound_...`,
`network_...`, `object_...` or `simulation_...`. `physlib_...` covers both the physics
library and the game code that uses it. Both occur in `src/physics_library/` and `src/physics/`.

No two source files or headers share a name, so an `#include` gives the name
without a folder. From the repository root, this prints `include/weapons/weapons.h`:

```
git ls-files '*/weapons.h'
```

`src/stubs/` stands apart. It has stand-ins for code outside the game. The checker uses them,
as does the whole-game build with `--stubs`.

For functions that other files call, look in the corresponding header or the header
for that subject. For example, `include/weapons/weapons.h` declares `weapon_has_ammunition`
and `src/weapons/weapons.cpp` defines it.

The `#include` lines show a file's dependencies. A `.cpp` file may declare a function
it uses privately or avoid a header whose types conflict with its own partial
description of a record.

`src/maps/main_map_resources.cpp` declares many dependencies by hand. Including their
headers changes the order in which the compiler sees some functions. With whole-program
optimization, that changes the machine code of 23 network session functions.

Most functions have a comment above them that says what they do. These indexes
describe the original console executable, called retail here.

| File | What it lists |
| --- | --- |
| [config/functions.csv](../config/functions.csv) | each retail function's address, size in bytes and source file where available |
| [config/globals.csv](../config/globals.csv) | named globals, their retail addresses and what they hold |
| [config/library_versions.csv](../config/library_versions.csv) | known differences in library code, call targets and a variable, and what accounts for them |

The `calls` column in `config/functions.csv` lists the targets of direct calls
and jumps that pass control to another function instead of returning.

The next two searches use ripgrep (`sudo apt install ripgrep` on Ubuntu). To
find a function by part of its name, search for the name before the opening
parenthesis. This lists declarations and definitions with `grenade` in the
name, with file and line:

```
rg -n '^\S.*grenade\w*\(' src/
```

To find a function by its retail address, run
`rg -i '@retail\s+0x0*163ba0\b' src/` from the repository root. Replace `163ba0`
with the address in hex. The `0*` allows for leading zeroes. This example finds
`crc32_add_bytes` in `src/base/crc.cpp`. Some markers name compiler-generated functions
and have no body below them.

For a global such as `g_4c1a14`, the name itself gives the retail address in
hex. These globals need no row in `config/globals.csv`.

Find an old name such as `function_163ba0` in column two of [RENAMES.tsv](RENAMES.tsv).
Column three gives its replacement. Repeat for later renames.
Use `git diff COMMIT` with the earlier revision to see the source edits. To compare the port's
machine code and references across renames in changed game files, run
[`python3 port/compat/same_code.py COMMIT`](../port/compat/same_code.py).
A difference need not change behavior. For a new rename see [Naming and readability](DECOMPILING.md#naming-and-readability).

For an old link such as `src/projectiles.cpp`, look up the path in the first
column of [FOLDERS.tsv](FOLDERS.tsv). The second gives the current path,
`src/weapons/projectiles.cpp`. If the file itself changed name, look up
the name in `RENAMES.tsv` first. Both tables use the current `physlib_`
prefix for the physics library.

The names in the source were chosen here from what the code does. They are
not the original developers' names. [PROVENANCE.md](../PROVENANCE.md) has
the rules.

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

### Indices and pools

A *datum* is one record. A [record pool](../src/base/README.md#how-it-works) has a fixed number of slots.
In a datum index the low 16 bits select a slot. The high 16 bits hold a *salt*, a number that changes
as the pool hands out slots. [`record_pool_lookup`](../src/base/record_pool.cpp) rejects an old index
if the salt no longer matches. `NONE` means no record.

For example, an [object index](../src/memory/README.md#where-an-object-fits) selects a header.
The header stays put while the object lives, even when its data moves.

### Tags

A tag is a record of game data in a map. Its [table entry](../include/maps/cache_tag_instances.h)
gives its address and a [group code](../include/maps/tag_groups.h) that tells you which layout to use.
For example, the code tells you [when a hit resets the shield wait](notes/damage_and_shields.md#how-a-shield-fills-up-again).
The tag supplies the number of seconds. The maps are separate from the source.

[`cache_files_load_map`](../src/maps/map_tags_and_load_progress.cpp) sets up the tag table.
[`cache_tag_instance_get`](../src/maps/cache_tag_instances.cpp) checks that the signed low 16 bits
select a valid slot and that the full tag index matches the entry's `datum_index`.

Look under the subject in `include/`. For a weapon (`weap`), follow the `magazines`, `triggers` and
`barrels` pointers in [`s_weapon_definition`](../include/weapons/weapon_definition.h) to their definitions
in the same header.

## Why the code looks the way it does

The aim is for the original compiler to produce the same machine code as retail.
Reordering statements, removing a cast or combining two locals can change the bytes
even when the function does the same thing. In the renderer,
repeated reads, unused addresses and limits on inlining can all serve this purpose.
[DECOMPILING.md](DECOMPILING.md) explains how a match
is measured and what the compiler does.

| Comment | What it means |
| --- | --- |
| `// @retail 0x163ba0` | the checker compares the function below with the one at this virtual address in the original Xbox executable |
| `// @stub 0x3e2330` | the function stands in for the one at this address. The checker skips its body |
| `// @flags /O2 ...` | compiler options for this file, read from the first 30 lines |

An `@retail` address can be followed by `deleting`, `destructor`, `vcall`, `adjustor`,
`standard` or `abstract`. Some marks stand alone because the compiler generates the function.
[Marking functions](DECOMPILING.md#stand-ins-marking-functions) explains each form.
[`standins.py`](../tools/standins.py) reads the address marks.

For game sources the checker starts with `/GL /Gr` and adds the options
from the first `@flags` line in the first 30 lines, except for `/Fo` output overrides.
Without that line, it uses the file's entry in `config/files.json`, or that file's `default` if there is no entry.

`GAME_BUILD` is 1 for the whole-game build and the default native port build. The checker
leaves it undefined when it compares functions with retail.

Most differences fit on one line. To read the console version, apply these
rules from [port_differences.h](../include/base/port_differences.h) and
[float_rounding.h](../include/base/math/float_rounding.h):

- Keep the code inside `CONSOLE_ONLY(...)`. The port leaves it out.
- Read `PORT_OR_CONSOLE(a, b)` as `b`. The port uses `a`.
- Read `PORT_ROUNDED(x)` and `PORT_UNROUNDED(x)` as `x`.
- Skip the other `PORT_` macros in these headers, including their arguments.
  For example, `PORT_RETURN_IF(condition, result)` adds an early return
  only when `GAME_BUILD` is nonzero.

Some longer changes have their own header with a `#if GAME_BUILD` branch.
For example, `include/rendering/render_depth_state.h` makes `g_render_state_depth_function`
and `g_render_state_depth_write_enabled` entries in `g_render_state_cache` at
indices 57 and 64. The first selects the depth comparison. The second controls
whether drawing writes depth. For the checker, `src/rendering/render_device.cpp` defines
them as separate variables.

The port itself is in [port/](../port/README.md).
