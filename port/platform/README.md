# port/platform: the headers in the place of the console's libraries

The game includes `xtl.h`, `xonline.h`, `xhv.h` and `d3d8.h`. For a port build the compiler finds this folder's
headers under those names. They declare what the game uses and have a few inline functions. The table shows where
to find the implementations of the library calls.

| Header | What it declares | Where the calls are implemented |
| --- | --- | --- |
| `xtl.h` | the system services: it brings in the `system_` headers, the sound, the graphics and the network below | |
| `xonline.h` | the online service: users, sign-in, friends, messages, clans, matchmaking, statistics | `port/online` |
| `xhv.h` | the voice engine and what the game answers it | `port/online` |
| `xtl_net.h` | sockets, the secure network layer, the measuring of a connection | `port/online` |
| `system_types.h` | the words the others are made of: integers, handles, times, error codes | |
| `system_files.h`, `system_input.h`, `system_memory.h`, `system_settings.h`, `system_threads.h` | files and saves, gamepads, memory, the console's settings, threads and the clock | `port/runtime` |
| `sound_device.h` | the sound device, its buffers, streams and effects | `port/sound` |
| `graphics_device.h`, with `graphics_setup.h` and `graphics_push.h` | the graphics device: states, textures, drawing; making and showing it; the buffer that the game writes its orders into | `port/graphics` |
| `d3d8.h` | `graphics_device.h` under the name that a few game files ask for | |
| `game_address.h` | how a pointer is kept in the game's memory, whose addresses have 4 bytes, where the host's have 8 | |

## Where a declaration comes from

From the game alone: never from the console SDK's headers, samples or documents, and not from memory of them.

- **A name** is here because the game's source uses it.
- **Its arguments** come from the game's calls. Where the game never reads the result, the declaration can
  give `void`. Some calls still have a result the game ignores, as the comments in `xhv.h` show.
- **A number or a field's place** was read from the game's compiled code. The function that shows it stands
  beside it.
- **A field neither the game nor the port uses** is padding. Its name gives its byte offset in hexadecimal, as in
  `port_unused0c`. Where the compiler folded a number away, the port chooses the value and the comment says so.

So a new name needs a use in the game first, and then the function that shows how it is used.

The larger headers also say how each family of calls must answer, for the program with a network and for the one
without: what the game does with a failure is in its callers, which the notes name.

## Who reads them

The game's C++ files and the port's C files must agree on the sizes of shared records and the offsets of their
fields. Otherwise they read different words. To check a change, run this from the repository's root:

    python3 port/platform/test.py

The test compiles `layout_test.c` as C++ with three Clang targets and with GCC, then as C with Clang. It runs
no game code. Look for five `ok` lines and `0 of 5 forms failed`. Each line gives the number of checks in
that form. The one in C has two fewer: those for `xhv.h` apply only to C++.
