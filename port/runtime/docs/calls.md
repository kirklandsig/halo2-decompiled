# The calls

Which file answers which call, and the plain C calls that the port's other folders use.

## How the game's objects find the runtime

On x86 the game's standard calls use Microsoft's `_Name@N` spelling, with N the argument bytes. The runtime takes that
assembler name on x86 and plain `Name` on ARM (`compat/symbol_names.h`).

    PORT_EXPORT(GetTickCount, "_GetTickCount@0");
    DWORD WINAPI port_GetTickCount(void) { ... }

`PORT_EXPORT` (`runtime.h`) declares `port_<Name>` with the type of the platform header's `<Name>`, so a definition
that disagrees with the header does not compile. The calls the game declares itself are declared in `runtime.h` as the
game writes them. Plain C names keep their spelling on both sides.

## The calls, by family

| Family | File | Calls |
| --- | --- | --- |
| clock and threads | `clock_threads.c` | GetTickCount, QueryPerformanceCounter, QueryPerformanceFrequency, OutputDebugStringA, SwitchToThread, Sleep, GetCurrentThreadId, CreateThread, SetThreadPriority, CreateMutexA, ReleaseMutex, CreateSemaphoreA, ReleaseSemaphore, WaitForSingleObject |
| errors, handles | `errors.c`, `handles.c` | GetLastError, SetLastError, CloseHandle |
| files | `files.c`, `file_search.c`, `paths.c` | CreateFileA, ReadFile, WriteFile, SetFilePointer, SetEndOfFile, GetFileSize, FlushFileBuffers, DeleteFileA, GetFileAttributesA, SetFileAttributesA, GetFileAttributesExA, CreateDirectoryA, RemoveDirectoryA, GetDiskFreeSpaceExA, XGetDiskClusterSize, XMountSecondaryUtilityDrive, FindFirstFileA, FindNextFileA |
| times | `times.c` | GetSystemTimeAsFileTime, GetLocalTime, CompareFileTime, FileTimeToLocalFileTime, FileTimeToSystemTime |
| memory | `memory.c`, over `memory_linux.h` or `memory_windows.h` | VirtualAlloc, VirtualFree, XPhysicalAlloc, XPhysicalProtect, MmFreeContiguousMemory, GlobalMemoryStatus, XMemAllocDefault, XMemFreeDefault |
| console | `console.c` | XGetLanguage, XGetVideoStandard, XGetVideoFlags, XGetGameRegion, XGetAutoLogonFlag, XGetLaunchInfo, XLaunchNewImage, XLoadSection, XFreeSection, XSaveFloatingPointStateForDpc, XRestoreFloatingPointStateForDpc |
| map packs | `map_packs.c` | XFindFirstContent, XFindNextContent |
| saved games | `save_folders.c`, `save_search.c`, `save_signatures.c`; `save_folders.h` names the files behind them | XCreateSaveGame, XDeleteSaveGame, XFindFirstSaveGame, XFindNextSaveGame, XFindClose, XCalculateSignatureBegin, XCalculateSignatureUpdate, XCalculateSignatureEnd |
| input | `input.c` | the start of the devices; which were plugged in or out since the last question; a gamepad opened and closed, what it can do, its state, its vibration |

## C calls for the port's host code

Plain C with the C calling convention marked on each call, and no platform type, so host code and game objects can
include the headers alike. Each header's comments have the details.

| Header | Call | For |
| --- | --- | --- |
| `host_paths.h` | `port_host_path(console_path, host_path, size)` | a console path as a host path: 0, or -1 with `errno`. The compiler layer's `fopen` uses it, so a C stream and CreateFileA find the same file |
| | `port_host_saves_rest()` | the milliseconds since a file or folder of a save was last done; 0 while one is being written, -1 where none was |
| `host_input.h` | `port_gamepad_connect`, `_disconnect`, `_claim`, `_set_state`, `_rumble` | an input backend: a gamepad in one of the game's four ports, its state in the game's terms, the rumble the game asked for. A claim never gives a port that a script owns |
| | `port_gamepad_backend_calls(before_read, send_rumble)` | a call before each read of a port, so the game reads the device as it is then, and one that sends the motor speeds |
| | `port_gamepad_port_calls(port, before_read)` | a call before the reads of one port alone, for a source that lives beside a backend, such as the window's keyboard |
| | `port_gamepad_beside(...)`, `port_gamepad_state_read(port)` | a keyboard that plays in a gamepad's port beside it; whether the game has read the port's newest state |
| | `port_gamepad_away(ports)` | the ports whose gamepad the player is away from, as another program is in front of the window: the game reads those as plugged in with nothing held, and their motors stand still |
| | `port_gamepad_device(port)` | the port's gamepad is a real one, read as the console reads its own ([A quick tap between two reads](gamepads.md#a-quick-tap-between-two-reads)) |
| | `port_gamepad_lend(...)` | the state of a keyboard with a port of its own, which a fourth gamepad comes into |
| | `port_gamepad_stop_rumble()` | all motors off, for good. The runtime calls it as the program ends through `exit` |
| | `port_evdev_attach(fd)` | Linux: hands the backend an open stream of input events |
| | `port_windows_gamepad_library()`, `port_windows_gamepads_motors_off()` | Windows: the library that was loaded; the motors off with no lock taken, for a crash |
| | `port_gamepad_script_check(path)`, `port_gamepad_script_port()` | a script's number of steps, or -1; the port the scripted gamepad has, or -1 |
| `host_memory.h` | `port_host_map_twin`, `port_host_unmap_twin` | "One block at two addresses" |
| | `port_host_places`, `port_host_places_again`, `port_host_place_holder` | [The fixed places](memory.md#the-fixed-places): the list, how often the program started again and why, what sits in a range |
| | `port_host_physical_protect_call(call)` | a call when part of the game's physical memory has a new user, so host code can drop its copies of what was there. On the game's thread, with no lock held |
| | `port_host_code_pages`, `_run`; `port_host_code_memory`, `_free`, `_name` | [Memory for instructions written at run time](memory.md#memory-for-instructions-written-at-run-time) |
| `host_player.h` | `port_host_player_say(prefix, text)` | a line the player must see: on the standard error, and in a message window where nobody reads that. It waits for nobody; any thread may call it |
| | `port_host_player_note(prefix, text)` | the same line with no message window |
| | `port_host_player_unread()` | 1 where nobody reads the standard error |
| | `port_host_player_no_window(why)` | the window could not be opened ("No window to open") |
| `host_waits.h` | `port_host_game_waits(out)` | the waits of the calling thread, which is the game's from its first call on. Such a loop keeps the processor busy, so the thread's own time cannot tell it from work |
| `host_faults.h` | `port_sse_fixup_install()`, `port_sse_fixup_moves(places)` | the fix-up in front of whatever handles faults; its counts. Code that sets a SIGSEGV action of its own calls the first again after it |
| | `port_host_fault_stack()` | Linux: a signal stack for the calling thread. **Host code calls it first in each thread it starts with `pthread_create`** |
| | `port_host_interrupt()`; `port_host_end_limit(status)` | ends the run as Ctrl+C does; Linux: an end by `exit` that is about to begin gets its 15 seconds |
| `host_settings.h` | `port_setting(name)`, `port_setting_off(name)`, `port_setting_number(name, usual)` | a setting's value: the environment's, else the settings file's, else null for the one the caller has built in |
| `host_wave.h` | `port_host_wave_calls(library)` | Windows: the system's calls for sound in and out, loaded once for the sound output and the voice headset |

The game's text mode is binary on both systems: its own reader strips the carriage returns.

## Handles

A handle is an index into one table of 4,096 entries, given as `0x1000 + 4 * index`, so it is never one of the two
values the game takes for failure. Files, searches, mutexes, semaphores, threads, signatures, saved-game searches and
input devices share the table, because the game closes files and searches alike.

- Each CreateFileA opens the host's file anew, so two handles on one file have positions of their own, and each sees
  at once what the other has written.
- A handle may be closed while another thread is in a call on it. It is no handle from then on, but its object stays
  until that call ends. A call takes an object with `port_handle_hold` and gives it back with `port_handle_drop`.
- A closed handle's value comes back only after the rest of the table, so a stale one fails and does not reach what
  was opened next.
- With the table full, or no place for another open file, an open fails and changes no file.

## Choices where the game's code shows no value

- **Tick count:** milliseconds since the runtime first read the clock, round again after 49.7 days.
- **Performance counter** and timed waits use a steady nanosecond clock. The game reads the [processor
  counter](../../compat/docs/c_library.md#the-processors-time-stamp-counter) at the console's rate.
- **Threads** get 1 MB of stack at least, and their priority from the host.
- **Errors the game never compares:** bit 29 set, with the host's `errno` in the low bits.
- **File sharing modes** are not enforced. A file's attributes are a folder's or a normal file's; setting them changes
  nothing.
- **File times:** units of 100 ns from 1601-01-01 UTC, cut and never rounded up, the same on both systems: the game
  compares its font table's time exactly.
- **The cluster size** is 0x4000, the unit the game counts saves in. **Free memory** is capped at 1 GB. Linux counts
  free RAM without reclaimable file cache.
- The default heap aligns to 16 bytes. There are no memory units. Every section name gives the same stand-in address,
  because the whole image stays in memory.
- **Floating-point state** is kept for each thread, up to 8 deep. **Launching** a console program does nothing.
