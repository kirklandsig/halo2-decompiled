# A library loaded by a running app

This is the Linux build of `libgame.so` and the seven calls an app uses to run the game.
For the phone build see [Android](../../../android/README.md#build).

First [make the PC and plain ARM64 programs](arm64.md#build-and-run-on-linux).
The library build reads the object order and names from `build/port/TAG`. Use the
same `TAG` below, or omit `--pc TAG` for `build/port/link`. The test compares the
library's picture with the plain ARM64 program's.

    python3 port/compat/not_x86/link_arm.py --arm64 --app --pc TAG
    python3 port/compat/not_x86/family_test.py --app

Add `--keep-game arm64` to the first command to reuse the plain link's game objects. If a file that the plain link or the
library was made of has changed, the test stops, names up to three files and gives the command to link again. Load
`build/port/arm64-app/libgame.so` with `dlopen` and `RTLD_NOW | RTLD_LOCAL`.
`app.h` declares the seven calls. Make only one of `port_start`, `port_pause`,
`port_resume`, `port_close` and `port_stop` at a time. They return zero on success and -1 on
failure. You can call `port_status` and `port_last` at any time.

* `port_start(pairs, count)` copies an array of `struct port_setting_pair`,
  each a name and a value as C strings, then starts a monitor thread.
  Give the usual settings such as `HALO2_PORT_ROOT` and `HALO2_PORT_DRIVE_D`
  here. The game's environment is private. Success means the start was accepted.
* `port_status()` returns a `struct port_progress` by value. Its state is
  `PORT_IDLE`, `PORT_STARTING`, `PORT_RUNNING`, `PORT_PAUSED`, `PORT_STOPPING`
  or `PORT_ENDED`. When the state is `PORT_ENDED`, `result` gives the exit status.
  The other fields count frames, elapsed nanoseconds excluding pauses, live stacks
  below 4 GB and mappings the game owns apart from the image and the stacks.
* `port_pause()` waits for a frame boundary, drawing and sound writes to finish
  and the game clock to stop. It waits for saves too, including short gaps between
  files, but not beyond three seconds from the frame boundary. File ages use the
  host clock throughout. `port_resume()` waits for the game clock to run again.
* `port_close()` asks for the end that [the close of a PC's window](../../../window/docs/closing.md) gives, wakes a
  paused game and returns at once. In a solo campaign it requests Save and Quit. The game has up to
  30 seconds to leave the level and shows its menus for 6 more. The window's code counts them at each frame that it
  shows, so on Linux this needs `HALO2_PORT_WINDOW=1`. Without a window nothing counts them and the level is never
  left. Call `port_stop` if the state is neither `PORT_STOPPING` nor `PORT_ENDED` after 45 seconds.
* `port_stop()` wakes a paused game and joins the monitor. Call it even after
  the game ends by itself, before another start or `dlclose`. Each start gets
  a fresh image. Shutdown is cooperative. A stuck frame can hold up a caller.
  Once `port_stop` sees that a worker has failed, it waits up to three more
  seconds for the game to end. On a timeout it returns -1. Keep the library
  loaded until another call to `port_stop` succeeds.
  Teardown discards unfinished save replacements after the workers leave.
* `port_last(buffer, size)` copies the lines that stay however long the game goes on: where
  the sound goes, one for each film and those on the player's map packs. Next comes the tail of the game's diagnostics,
  including a terminating zero if size permits. Use `PORT_LAST_BYTES` to get all
  that is kept.

Only calls inside the embedded link get private allocation and thread functions.
So the port's files may not call a C function that allocates its result for the caller to free, such as `getline`:
that memory comes from the system's heap. `port/android/link.py` refuses such a link.
The app searches for the image, heap blocks and individual stacks below
4 GB. Only the game's virtual pages need the lower 2 GB. The heap grows as
needed. The sizes and search ranges are in `app_space.h`, the range of the virtual
pages in `port/runtime/memory_linux.h`.

On Android the [app can borrow either fixed range](../../../android/docs/java_heap.md) from the main Java heap space.
The library itself borrows from the large-object space only for physical memory and the first of the
[two graphics views](../../../runtime/docs/memory.md#one-block-at-two-addresses-the-graphics-memory).
The whole request must lie in contiguous mappings with the expected Java heap name, at
least 64 MB from the start of that heap. None of the requested pages may be
resident. The library gives them back empty and, on Android, asks the kernel to restore
the name (`app_mappings.h`). Files are imported and reports shared in a different process.
The Java runtime in the game process can still allocate the same addresses
after the check.

`app_threads.c` joins even detached game threads before reusing their stacks. The
C library keeps its own record of a thread on that thread's stack, and the
`pthread_t` leads to this record. Both are gone once the thread is joined. So while
the workers end, no game code may use another thread's `pthread_t`, for example to
ask for its processor time.
A driver callback borrows a low stack on its own thread through `port_app_callback`.
The process keeps its signal handlers. A high address at a game handoff ends that run with
status 125 and names the place. A busy fixed graphics range fails the start.

The test's ordinary PIE (`app_test.c`) holds a gigabyte for a Java heap at
two different addresses, code and scattered pages before loading. One
layout leaves no place for the whole image above 2 GB.
It also tries to borrow pages from a stand-in for the Java heap. It checks
that the library refuses occupied pages, a wrong name and a range too close
to the start of the heap. After each successful run it checks that the host's
values survive and the borrowed pages are zeroed and writable.
See `build/port/arm64-app/tests` for logs and the plain, 4 KB and 16 KB pictures.
The test compares all bytes and checks pause, restart and the host after stop.
`TEST_PICTURE=30` makes the driver wait for at least frame 30. `family_test.py` allows 1,200 seconds
per run and checks that the saved picture is exactly frame 30.
To run the test driver yourself, use the [Linux start without a window](arm64.md#build-and-run-on-linux).
After `qemu-aarch64 -L /usr/aarch64-linux-gnu` put
`build/port/arm64-app/tests/app-test build/port/arm64-app/libgame.so`.
Pass the game's settings **after the library path**, one `NAME=value` argument
each. The library has its own environment.

With game data, set `HALO2_PORT_DRIVE_D` to your copy and add `TEST_FRAMES=N`
with N greater than zero. The driver then pauses after N frames. Without it
the driver waits for at least 150 frames and a missing menu file in the log.
