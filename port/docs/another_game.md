# For another game of the same console

**You need that game's source.** The port is no emulator: it compiles a game's C and C++ files for your PC and answers the
calls that they make to the console's libraries. It cannot run another game's finished program.

**The answers were written for this game.** `platform/` declares the calls and lays out the records the game and
port share. Another game may need more declarations or different behavior.
[Run the probe](../compat/docs/compiler.md#running-the-probe) to find missing declarations. After a link,
look in [`undefined.tsv`](../link/docs/program.md#stand-ins-and-missing-names) for names no object defines.
The list includes names the host's libraries supply.

The middle column lists selected files that name the game's own headers, functions or variables.
The last column shows how else the port depends on this game.

| Folder | Files to read first | What else is about this game |
| --- | --- | --- |
| [`platform/`](../platform/README.md) | - | the choice of what is declared |
| [`compat/`](../compat/README.md) | `not_x86/app_image.c` | `float_returns.txt` lists functions that return rounded floats, and `sum_orders.txt` sums of products in some functions. `x86_in_c.h` has C++ replacements for the game's assembly |
| [`graphics/`](../graphics/README.md) | `blank_wait.cpp`, `graphics_level_internal.h`, `graphics_look.c` | `graphics_level*.c` and `graphics_own.c` make shaders ahead from its materials and its own passes |
| [`runtime/`](../runtime/README.md) | `level_data.cpp`, `level_parts.cpp`, `level_memory.h`, `map_pack_records.c`, `gamepad_script_levels.h`, [`gamepad_script_screens.h`](../runtime/gamepad_script_screens.h) | [`game_screens.h`](../runtime/game_screens.h) locates the focused row. `map_copies.c` and the `save*.c` files know which files it copies and saves |
| [`sound/`](../sound/README.md) | `waits_game.cpp` | |
| [`window/`](../window/README.md) | `window_room.c`, `mouse_look.cpp`, [`window_menu.cpp`](../window/window_menu.cpp) | [`window_map.c`](../window/window_map.c) sets separate keys for menus and play |
| [`library/`](../library/README.md) | `movie.c`, `blocks.c`, `format.h`, `pages.c`, `startup.c` | all of it: its films, its packed data, the start-up values of its physics |
| [`online/`](../online/README.md) | - | the ports and limits that the comments give |
| [`link/`](../link/README.md) | `start.cpp`, `member_tables.cpp` | the `*_known.tsv` lists |

The [LICENSE](../../LICENSE) says on what terms you may build on it.
