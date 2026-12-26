# port/platform: the headers in the place of the console's libraries

The game's source includes the console's headers by their names: `xtl.h`, `xonline.h`, `xhv.h`, `d3d8.h`. The
port has none of those. This folder has headers of the same names that declare what the game uses of them, and
nothing else. There is no code here: each call is made in the folder that the table names.

| Header | What it declares | Where the calls are made |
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
- **Its arguments** are those that the game's calls push; what a call gives back is `void` where the game never
  reads it.
- **A number or a field's place** was read from the game's compiled code. The function that shows it stands
  beside it.
- **A field the game never touches** is padding, called `port_unused` and its place. Where the game's build
  folds a number away, it is the port's own choice, and the comment says so.

So a new name needs a use in the game first, and then the function that shows how it is used.

The larger headers also say how each family of calls must answer, for the program with a network and for the one
without: what the game does with a failure is in its callers, which the notes name.

## Who reads them

The game's C++ files, in every build, and the port's own C files, which use the host's calling rules and C library.
Both must see the same records, or the game and the port would read different words. The test compiles 107 sizes
and places in all five forms, and runs nothing:

    python3 port/platform/test.py
