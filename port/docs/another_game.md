# For another game of the same console

**You need that game's source.** The port is no emulator: it compiles a game's C and C++ files for your PC and answers the
calls that they make to the console's libraries. It cannot run another game's finished program.

**The answers were written for this game.** `platform/` declares only the calls, fields and numbers that this game uses, and
each call answers what this game does with it. Another game needs more of both. The compiler names what is not declared
(`port/probe.py`), and a link lists the calls that nobody answers (`port/link.py`).

Most of the port does not know which game it serves. Of 500 files of the program and its headers 19 name the game's own
headers, functions or variables:

| Folder | Those that do | What else is about this game |
| --- | --- | --- |
| [`platform/`](../platform/README.md) | 0 of 16 | the choice of what is declared |
| [`compat/`](../compat/README.md) | 1 of 43: `not_x86/app_image.c` | `float_returns.txt` lists 186 of its functions; `x86_in_c.h` has its assembly blocks in C |
| [`graphics/`](../graphics/README.md) | 2 of 172: `blank_wait.cpp`, `graphics_level_internal.h` | `graphics_level*.c` and `graphics_own.c` make shaders ahead from its materials and its own passes |
| [`runtime/`](../runtime/README.md) | 6 of 145: `level_data.cpp`, `level_parts.cpp`, `level_memory.h`, `map_pack_records.c`, `gamepad_script_levels.h`, `gamepad_script_screens.h` | `map_copies.c` and the `save*.c` files know which files it copies and saves |
| [`sound/`](../sound/README.md) | 1 of 46: `waits_game.cpp` | |
| [`window/`](../window/README.md) | 2 of 24: `window_room.c`, `mouse_look.cpp` | the keys of `window_map.c` |
| [`library/`](../library/README.md) | 5 of 10: `movie.c`, `blocks.c`, `format.h`, `pages.c`, `startup.c` | all of it: its films, its packed data, the start-up values of its physics |
| [`online/`](../online/README.md) | 0 of 25 | the ports and limits that the comments give |
| [`link/`](../link/README.md) | 2 of 19: `start.cpp`, `member_tables.cpp` | the `*_known.tsv` lists |

The numbers leave out the tests and the folders of tools. The [LICENSE](../../LICENSE) says on what terms you may build on it.
