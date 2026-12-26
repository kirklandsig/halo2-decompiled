# A library loaded by a running app

The game and the port as one library, `libgame.so`, that an app loads and steers by six calls. It takes [a PC link's
folder](arm64.md#build-and-run-on-linux) for the objects' order and names. Omit `--pc TAG` for the default PC folder
`build/port/link`. The test also needs the plain `arm64` link.

    python3 port/compat/not_x86/link_arm.py --arm64 --app --pc TAG
    python3 port/compat/not_x86/family_test.py --app

Add `--keep-game arm64` to reuse the plain link's game objects. Load
`build/port/arm64-app/libgame.so` with `dlopen` and `RTLD_NOW | RTLD_LOCAL`.
`app.h` declares all six exports. Serialize the four control calls. They
return zero on success and -1 on failure. Status and text can be read at any time.

* `port_start(pairs, count)` copies an array of `struct port_setting_pair`,
  each a name and a value as C strings, then starts a monitor thread.
  Give the usual settings such as `HALO2_PORT_ROOT` and `HALO2_PORT_DRIVE_D`
  here. The game's environment is private. Success means the start was accepted.
* `port_status()` returns a `struct port_progress` by value. Its state is
  `PORT_IDLE`, `PORT_STARTING`, `PORT_RUNNING`, `PORT_PAUSED`, `PORT_STOPPING`
  or `PORT_ENDED`. Read `result` at the end. It counts frames, elapsed nanoseconds
  excluding pauses, live low stacks and owned mappings apart from the image.
* `port_pause()` waits for a frame boundary, drawing and sound writes to finish
  and the game clock to stop. It allows up to three seconds for saves,
  including short gaps between files. File ages and flush deadlines use the
  host clock throughout. `port_resume()` waits for the game clock to run again.
* `port_stop()` wakes a paused game and joins the monitor. Call it even after
  the game ends by itself, before another start or `dlclose`. Each start gets
  a fresh image. Shutdown is cooperative. A stuck frame can hold up a caller.
  If a worker fails and the game cannot finish within three seconds of a
  stop request, stop returns -1. Keep the library loaded until a retry succeeds.
  Teardown discards unfinished save replacements after the workers leave.
* `port_last(buffer, size)` copies the lines on the player's map packs, which stay
  however long the game goes on, and the tail of the game's diagnostics,
  including a terminating zero if size permits. Use `PORT_LAST_BYTES` to get all
  that is kept.

Only calls inside the embedded link get private allocation and thread functions.
The app searches for the image, heap blocks and individual stacks below
4 GB. Only the game's virtual pages need the lower 2 GB. The heap grows as
needed. The sizes and search ranges are in `app_space.h`.

Android's Java runtime keeps a range of 256 or 512 MB below 4 GB for large Java
objects. On many phones it overlaps the game's fixed addresses. The game
borrows pages only within one named mapping, at least 64 MB from the start
of the range, when none of the requested pages are resident. On Android it
returns empty pages and asks the kernel to restore the name
(`app_mappings.h`). File import and reports run in a different process.
The Java runtime in the game process can still allocate the same addresses
after the check.

It joins even detached threads before reusing their stacks. A driver callback
borrows a low stack on its own thread through `port_app_callback`. The process
keeps its signal handlers. A high address at a game handoff ends that run with
status 125 and names the place. A busy fixed graphics range fails the start.

The test's ordinary PIE (`app_test.c`) holds a gigabyte for a Java heap at
two different addresses, code and scattered pages before loading. One
layout leaves no place for the whole image above 2 GB.
It also starts the game inside a stand-in for the Java range, twice, and checks
that the range is whole and empty afterwards.
See `build/port/arm64-app/tests` for logs and the plain, 4 KB and 16 KB pictures.
The test compares all bytes and checks pause, restart and the host after stop.
The driver takes the library path then one `NAME=value` argument per setting.
With data, add `TEST_FRAMES=N` to pause after N frames instead of waiting for
the missing menu. Use the headless settings above.
