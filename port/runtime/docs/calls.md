# The calls

Which file answers which call, and the plain C calls that the port's other folders use.

## How the game's objects find the runtime

On 32-bit x86 the game's `__stdcall` functions have names of the form `_Name@N`.
`N` is the number of bytes of arguments. The runtime uses that assembler name on x86
and plain `Name` on ARM (`port/compat/symbol_names.h`).

    PORT_EXPORT(GetTickCount, "_GetTickCount@0");
    DWORD WINAPI port_GetTickCount(void) { ... }

Follow `GetTickCount` from [`player_predict_spawn_resources`](../../../src/players/player_lifecycle.cpp)
to [`port_GetTickCount`](../clock_threads.c). It converts elapsed nanoseconds to milliseconds.
On Linux, [monotonic.h](../monotonic.h) reads the clock with `clock_gettime`.

The game declares `GetTickCount` itself, but the [platform header](../../platform/system_threads.h)
declares it too. In that case [`PORT_EXPORT`](../runtime.h) checks the definition against the header's type.
For a call declared only by the game, such as [`QueryPerformanceCounter`](../../../src/physics_library/base/physlib_processor_clock.cpp),
`runtime.h` repeats the declaration and [clock_threads.c](../clock_threads.c) uses `PORT_SYMBOL` directly.

## The calls, by family

| Family | File | Calls |
| --- | --- | --- |
| clock and threads | `clock_threads.c` | GetTickCount, QueryPerformanceCounter, QueryPerformanceFrequency, OutputDebugStringA, SwitchToThread, Sleep, GetCurrentThreadId, CreateThread, SetThreadPriority, CreateMutexA, ReleaseMutex, CreateSemaphoreA, ReleaseSemaphore, WaitForSingleObject |
| errors, handles | `errors.c`, `handles.c` | GetLastError, SetLastError, CloseHandle |
| files | `files.c`, `file_search.c`, `paths.c` | CreateFileA, ReadFile, WriteFile, SetFilePointer, SetEndOfFile, GetFileSize, FlushFileBuffers, DeleteFileA, GetFileAttributesA, SetFileAttributesA, GetFileAttributesExA, CreateDirectoryA, RemoveDirectoryA, GetDiskFreeSpaceExA, XGetDiskClusterSize, XMountSecondaryUtilityDrive, FindFirstFileA, FindNextFileA |
| times | `times.c` | GetSystemTimeAsFileTime, GetLocalTime, CompareFileTime, FileTimeToLocalFileTime, FileTimeToSystemTime |
| memory | `memory.c`, over `memory_linux.h` or `memory_windows.h` | VirtualAlloc, VirtualFree, XPhysicalAlloc, XPhysicalProtect, MmFreeContiguousMemory, GlobalMemoryStatus, XMemAllocDefault, XMemFreeDefault |
| console | `console.c` | XGetLanguage, XGetVideoStandard, XGetVideoFlags, XGetGameRegion, XGetAutoLogonFlag, XGetLaunchInfo, XLaunchNewImage, XLoadSection, XFreeSection, XSaveFloatingPointStateForDpc, XRestoreFloatingPointStateForDpc |
| map packs | `map_packs.c`, `map_pack_*.c` | XFindFirstContent, XFindNextContent |
| saved games | `save_folders.c`, `save_search.c`, `save_signatures.c`; `save_folders.h` names the files behind them | XCreateSaveGame, XDeleteSaveGame, XFindFirstSaveGame, XFindNextSaveGame, XFindClose, XCalculateSignatureBegin, XCalculateSignatureUpdate, XCalculateSignatureEnd |
| input | `input.c` | XInitDevices, XGetDeviceChanges, XInputOpen, XInputClose, XInputGetCapabilities, XInputGetState, XInputSetState |

## C calls for the port's host code

The `host_*.h` headers below use plain C types so both host code and game objects can include them.
`PORT_HOST_CALL` in `host_paths.h` marks the C calling convention on calls between the two.
`disc_files.h` is for host code alone. Each header's comments have the details.

| Header | Call | For |
| --- | --- | --- |
| `host_paths.h` | `port_host_path(console_path, host_path, size)` | a console path as a host path: 0, or -1 with `errno`. The compiler layer's `fopen` uses it to open files in host folders |
| | `port_host_saves_rest()` | milliseconds since the last operation counted as a save. Returns 0 during one and -1 before the first |
| `disc_files.h` | `port_disc_open`, `_read`, `_close`; `port_disc_look`; `port_disc_folder_open`, `_next`, `_close`; `port_disc_in_image`, `port_app_disc_close` (app) | the files of drive `d:` by their host paths, in a folder or in [the image of the disc](files.md#the-disc-drive-as-a-folder-or-an-image). For host code alone: these calls have no calling convention marked |
| `host_input.h` | `port_gamepad_connect`, `_disconnect`, `_claim`, `_set_state`, `_rumble` | an input backend: a gamepad in one of the game's four ports, its state in the game's terms, the rumble the game asked for. A claim never gives a port that a script owns |
| | `port_gamepad_backend_calls(before_read, send_rumble)` | a call before each read and when polling all ports to choose player one, and one to send motor speeds (on Windows only at exit) |
| | `port_gamepad_port_calls(port, before_read)` | a call before the reads of one port alone, for a source that lives beside a backend, such as the window's keyboard |
| | `port_gamepad_beside(...)`, `port_gamepad_state_read(port)` | a keyboard that plays in a gamepad's port beside it; whether the game has read the port's newest state |
| | `port_gamepad_release_keys(port)` | clear held and queued keyboard and mouse input when the window loses focus, leaving any gamepad on that port alone |
| | `port_gamepad_away(ports)` | suspend non-scripted gamepad input and rumble on the selected ports while another program is in front; a `port_gamepad_beside` keyboard handles focus itself. The game sees connected pads with nothing held |
| | `port_gamepad_device(port)` | mark the port's gamepad as a real one, read as the console reads its own ([A quick tap between two reads](gamepads.md#a-quick-tap-between-two-reads)) |
| | `port_gamepad_lend(...)` | the state of a keyboard with a port of its own, which a fourth gamepad comes into |
| | `port_gamepad_beside_there(port)` | whether a keyboard plays beside the port's gamepad now |
| | `port_gamepad_film(shown)`, `port_gamepad_forgotten()` | a film starts or ends, and its start clears the waiting presses; how often the runtime has cleared them |
| | `port_gamepad_down(text, size)`, `port_gamepad_seat(port)` | buttons with nonzero readings, in words; the game's port for a claimed port |
| | `port_gamepad_touch(port, touch)`, `port_gamepad_tilt(...)` | a phone: whether the next stick positions come from touch controls; how far the view turns as the player tilts it |
| | `port_gamepad_stop_rumble()` | set all requested motor speeds to zero. The runtime calls it at `exit` |
| | `port_evdev_attach(fd)` | Linux: hands the backend an open stream of input events |
| | `port_windows_gamepad_library()`, `port_windows_gamepads_motors_off()` | Windows: the library that was loaded; the motors off for a crash, which waits only briefly for a lock that the crashed thread may hold |
| | `port_gamepad_script_check(path)`, `port_gamepad_script_port()` | a script's number of steps, or -1; before startup, 0 if the script file opens. After startup, 0 if it was read, even if the pad is unplugged. Otherwise -1 |
| `host_memory.h` | `port_host_map_twin`, `port_host_unmap_twin` | [One block at two addresses](memory.md#one-block-at-two-addresses-the-graphics-memory) |
| | `port_host_places`, `port_host_places_again`, `port_host_place_holder` | [The fixed places](memory.md#the-fixed-places): the list, how often the program started again and why, what sits in a range |
| | `port_host_physical_protect_call(call)` | a call when part of the game's physical memory has a new user, so host code can drop its copies of what was there. On the game's thread, with no lock held |
| | `port_host_code_pages`, `_run`; `port_host_code_memory`, `_free`, `_name` | [Memory for instructions written at run time](memory.md#memory-for-instructions-written-at-run-time) |
| `host_player.h` | `port_host_player_say(prefix, text)` | a line the player must see. It goes to the standard error. It can also appear in a message window or a Linux desktop notification. Any thread may call it without waiting for a reply |
| | `port_host_player_note(prefix, text)` | the same line with no message window |
| | `port_host_player_unread()` | 1 on Linux when the program keeps standard error in its log or in memory, otherwise 0 |
| | `port_host_player_no_window(why)` | the window could not be opened ([No window to open](linux.md#no-window-to-open)) |
| `host_waits.h` | `port_host_game_waits(out)` | call from the game's thread. The first call starts counting waits in `SwitchToThread` loops. Each call gives the totals in nanoseconds, by kind of file work, and the processor time spent waiting |
| `host_waits.h` | `port_host_disk_away()`, `port_host_disc_wait(wait, error)`, `port_host_disc_wait_left(wait)` | whether a call of the game's waits for a disk that is away; what host code does after it could not read a file of drive `d:` (the film player): try again, ask once more or give up ([When a drive fails](files.md#when-a-drive-fails)) |
| `host_faults.h` | `port_sse_fixup_install()`, `port_sse_fixup_count(places)` | the fix-up in front of whatever handles faults; its counts. Code that sets a SIGSEGV action of its own calls the first again after it |
| | `port_host_fault_stack()` | Linux: a signal stack for the calling thread. **Host code calls it first in each thread it starts with `pthread_create`** |
| | `port_host_interrupt()`; `port_host_end_limit(status)` | request shutdown as with Ctrl+C on Windows and Linux, or wait for saves and exit with status 0 on the Mac. On Linux call `port_host_end_limit` before `exit` to allow 15 seconds for shutdown |
| | `port_fault_thread_place(context)`; `port_windows_threads_places()` | [A game that shows no new picture](crashes.md#a-game-that-shows-no-new-picture): the calling thread's place from a signal handler on x86 Linux, or the places of other threads on Windows |
| | `port_fault_last_words()` | x86 Linux: a crash's last line, for a handler that has written a long report of its own |
| [`host_settings.h`](../host_settings.h) | `port_setting(name)`, `port_setting_off(name)`, `port_setting_on(name)`, `port_setting_number(name, usual)` | the environment value or null if empty or missing. [`settings.c`](../settings.c) copies values from the file at startup. For a switch that [starts off](../README.md#adding-a-player-setting), use `_on` to test for `1`. For one that starts on, `_off` tests for `0`. `_number` reads a whole number or returns `usual` |
| `host_wave.h` | `port_host_wave_calls(library)` | Windows sound input and output calls. The speakers and headset share a table for each library name |

On Windows the compiler layer's `fopen` calls `port_host_fopen` in `host_windows_files.c`.
It opens a text stream unless the mode includes `b`. For example, the game opens `d:\launch.txt`
with `r`, skips two words and reads the script name up to a carriage return, newline or tab
(`game_launch_file_wake_script` in `src/main/game_loop.cpp`).

## Handles

A handle names one of 4,096 entries in the table in `handles.c`. Its value is `0x1000 + 4 * index`,
so it can never be `NULL` or `INVALID_HANDLE_VALUE` (`-1`), the two values the game takes for failure.
Files, mutexes, semaphores, threads, signatures, input devices and the searches for
files, saved games and map packs share the table, because the game closes files and searches alike.

- Two `CreateFileA` handles on one file have positions of their own. A write to a [saved game](saves.md#saved-games)
  can go to a separate file until the writer closes it.
- Closing a handle stops new calls on it. Its object and table entry stay until the last call
  already using it ends. Use `port_handle_hold` to take a reference and `port_handle_drop`
  to release it. `port_handle_object` takes no reference. Use it only for objects that survive
  a close, such as the gamepads in `input.c`.
- The search for a free entry starts after the last one given out and wraps round. Once an entry is used again,
  a stale handle can reach the new object.
- With the table full, or no place for another open file, an open fails and changes no file.

## Choices where the game's code shows no value

- **Tick count** starts at the first `GetTickCount` call. It counts milliseconds and wraps after 49.7 days.
- **Performance counter** and timed waits use a steady nanosecond clock. The game reads the [processor
  counter](../../compat/docs/c_library.md#the-processors-time-stamp-counter) at the console's rate.
- **Threads** get 1 MB of stack at least, and their priority from the host.
- **Errors the game never compares:** bit 29 set, with the host's `errno` or a fixed number in the low bits.
  Too many semaphore posts give 75 in the low bits on both systems.
- **File sharing modes** are not enforced. A file's attributes are a folder's or a normal file's; setting them changes
  nothing.
- **File times:** units of 100 ns from 1601-01-01 UTC, cut and never rounded up, the same on both systems: the game
  compares its font table's time exactly.
- **The cluster size** is 0x4000, the unit the game counts saves in. **Free memory** is capped at 1 GB. Linux counts
  free RAM without reclaimable file cache.
- **The default heap** aligns allocations to 16 bytes.
- **Memory units.** `XGetDeviceChanges` reports no removable memory units.
- **Sections.** `XLoadSection` returns the same stand-in address for every nonempty name
  because the whole program stays in memory.
- **Floating-point state** is kept for each thread, up to 8 deep.
- **Launching** a console program with `XLaunchNewImage` sets `ERROR_FILE_NOT_FOUND`. A null path asks for the
  [dashboard](saves.md#the-programs-end) and ends the program with status 0.
