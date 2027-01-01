# Using the source in your own project

Before copying code, read the [license](../README.md#license) and [what it covers](../LEGAL.md).
The contributors offer their work under GPL-3.0-or-later. This grants no rights to game content.
See [LICENSE](../LICENSE) section 2 for private use, 4 and 5 for sharing source
and 6 for how to provide corresponding source when you distribute binaries.

For a save reader, close the game and work on a copy of the [save folders](../port/docs/saves.md).
Start with [a saved game type in C](notes/saving_and_checkpoints.md#read-a-game-type-in-c).
See the [profile and checkpoint records](notes/saving_and_checkpoints.md#reading-a-save)
and [how the port checks a file](../port/runtime/docs/saves.md#checking-a-copy).

For a map tool, follow [a placement](notes/object_positions.md#placement-in-a-map)
to [the weapon definition](notes/weapons.md#a-weapon-in-the-map) and [the mesh](notes/object_positions.md#the-mesh).
[The loader](../src/maps/map_tags_and_load_progress.cpp) puts consecutive file blocks at opposite ends
of tag memory. See [`s_cache_header`](../include/maps/map_tags_and_load_progress.h) for the two ranges
and [`port_data_read`](../port/runtime/map_pack_maps.c) for how to find a record in the file.
The first block starts with `s_cache_tags_header`. Use the low 16 bits of `scenario_index` in the
[`instances` table](../include/maps/cache_tag_instances.h) to find the scenario.

The game's C++ records assume four-byte pointers and `long`, and two-byte `wchar_t`.
In C, describe just the fields you need. Use `uint32_t` for a stored address or `dword`.
This little-endian example uses the game's [byte type](../include/base/base_definitions.h)
and [layout checks](../include/base/layout_checks.h) to read a made-up weapon placement.
Save it as `build/placement.c` after creating `build/` at the repository root.

```c
#include <stdint.h>
#include <string.h>
#include "base_definitions.h"
#include "layout_checks.h"

struct weapon_placement {
    byte common[0x4c];
    int16_t rounds_total, rounds_loaded;
    uint32_t flags;
};
CHECK_OFFSET(struct weapon_placement, rounds_loaded, 0x4e);
CHECK_SIZE(struct weapon_placement, 0x54);

int main(void) {
    byte data[0x54] = {[0x4e] = 7};
    struct weapon_placement weapon;
    memcpy(&weapon, data, sizeof weapon);
    return weapon.rounds_loaded != 7;
}
```

From the root on x86-64 Linux, run `clang -std=c11 -m64 -Iinclude/base build/placement.c -o build/placement`.
Run `build/placement` and expect exit status 0. You can substitute `gcc` for `clang`.
For a 32-bit build use `-m32` with the [multilib packages](../port/docs/building.md#the-tools).
To check the game's weapon definition itself, run `clang++ -m32 -x c++ -fsyntax-only -Iinclude/base -Iinclude/maps include/weapons/weapon_definition.h`.
