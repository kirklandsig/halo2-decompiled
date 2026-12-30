# For another game of the same console

**You need that game's source.** The port is no emulator: it compiles a game's C and C++ files for your PC and answers the
calls that they make to the console's libraries. It cannot run another game's finished program.

**The answers were written for this game.** `platform/` declares only the calls, fields and numbers that this game uses, and
each call handles the uses this game makes of it. Another game may need more declarations or different behavior.
[Run the probe](../compat/docs/compiler.md#running-the-probe) to find missing declarations. After a link,
look in [`undefined.tsv`](../link/docs/program.md#stand-ins-and-missing-names) for names no object defines.
The list includes names the host's libraries supply.

Start with the files in the middle column. They name the game's own headers, functions or variables.
The last column lists other places where the port depends on this game.

| Folder | Those that do | What else is about this game |
| --- | --- | --- |
| [`platform/`](../platform/README.md) | 0 of 16 | the choice of what is declared |
| [`compat/`](../compat/README.md) | 1 of 43: `not_x86/app_image.c` | `float_returns.txt` lists 186 of its functions; `x86_in_c.h` has its assembly blocks in C |
| [`graphics/`](../graphics/README.md) | 2 of 172: `blank_wait.cpp`, `graphics_level_internal.h` | `graphics_level*.c` and `graphics_own.c` make shaders ahead from its materials and its own passes |
| [`runtime/`](../runtime/README.md) | `level_data.cpp`, `level_parts.cpp`, `level_memory.h`, `map_pack_records.c`, `gamepad_script_levels.h`, [`gamepad_script_screens.h`](../runtime/gamepad_script_screens.h) | [`game_screens.h`](../runtime/game_screens.h) locates the focused row. `map_copies.c` and the `save*.c` files know which files it copies and saves |
| [`sound/`](../sound/README.md) | 1 of 46: `waits_game.cpp` | |
| [`window/`](../window/README.md) | 3 of 25: `window_room.c`, `mouse_look.cpp`, [`window_menu.cpp`](../window/window_menu.cpp) | [`window_map.c`](../window/window_map.c) sets separate keys for menus and play |
| [`library/`](../library/README.md) | 5 of 10: `movie.c`, `blocks.c`, `format.h`, `pages.c`, `startup.c` | all of it: its films, its packed data, the start-up values of its physics |
| [`online/`](../online/README.md) | 0 of 26 | the ports and limits that the comments give |
| [`link/`](../link/README.md) | 2 of 19: `start.cpp`, `member_tables.cpp` | the `*_known.tsv` lists |

The numbers leave out the tests and the folders of tools. The [LICENSE](../../LICENSE) says on what terms you may build on it.
