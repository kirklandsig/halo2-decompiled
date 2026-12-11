<!-- port/runtime: notes for the port's system services (the platform
     layer's first native code): how they are built and tested, how the
     game's objects find them, where console paths land, and the choices
     made where the game's code shows no value. -->

# The port's runtime: system services

`port/runtime/` is native code behind the system-service calls the game
makes: the clock, threads and waits, the last error, files and searches,
file times, memory, the console's settings, launching, saved games, save
signatures and input devices. Each call is written from what the game's own
callers pass and test (each file's opening comment names them); none is
written from the console's library. Graphics, sound, networking, Xbox Live
and voice are not here (they wait for their backends or belong to other
lanes), nor is the C runtime (`port/compat/msvc_runtime.c`).

## Building and testing

    python3 port/runtime/test.py                 # every family
    python3 port/runtime/test.py --family files  # one family
    python3 port/runtime/test.py --compat DIR    # with another compiler layer

`test.py` (Python 3, standard library only, run from the worktree root):

1. builds every `port/runtime/*.c` for the host (`clang --target=i686-linux-gnu
   -std=c99 -O1 -mstackrealign -D_FILE_OFFSET_BITS=64 -D_TIME_BITS=64
   -Iport/platform`);
2. screens the exports: every `_Name@N` the runtime defines must be a name the
   game's source uses, and must be the symbol a game object compiled with the
   platform headers references (a generated file takes the address of each);
3. builds each family's test (`*_test.cpp`) the way a game object is built
   (the port's clang command: `--target=i686-pc-windows-msvc-elf`, the
   Microsoft extensions, the fastcall default, `<xtl.h>` from
   `port/platform`), links it with the runtime (`-no-pie`, `-lpthread`) and
   runs it with `HALO2_PORT_ROOT` set to a fresh folder under
   `build/port/runtime/root/`;
4. counts, per call, the checks that pass; a call is done when every check of
   it passes. `build/port/runtime/summary.txt` holds the result.

One more test, `game_files_test.cpp`, runs the game's own file layer on the
runtime: test.py compiles `src/files.cpp` and `src/unknown_136770.cpp` as game
objects, links them with the test and the runtime, and the test drives the
game's functions (create a folder and a file, open, write, read at a
position, read past the end, truncate, size, modified time, append, the two
open errors, the folder listing, delete). Those files include the C
library's headers, so this test runs only with the compiler layer's headers
(`--compat <folder with msvc.h and string.h>`); without them it is reported
as skipped.

When `port/compat/msvc.h` is the compiler layer's own (it has a clang part),
the tests include it as game files do. The seed copy maps the calling
conventions away for GCC, so it is left out then, and an empty stand-in
replaces `string.h` when `port/compat` has none yet (`<xtl.h>` includes it).
The tests avoid what needs the C runtime layer's helpers (`_chkstk` for a
frame over 4 KB, `_alldiv` and `_allrem` for 64-bit division).

Linking the game: build the `*.c` files as above (host code) and link their
objects with the game's; leave the `*_test.cpp` files out.

## How the game's objects find the runtime

The game's objects use the Microsoft ABI. A standard call (every system call
the game makes is one) is referenced as `_Name@N`: an underscore, the name,
`@` and the bytes of arguments (`_GetTickCount@0`, `_CreateFileA@28`,
`_QueryPerformanceCounter@4`). The runtime's function takes that spelling as
its assembler name, with the host's `stdcall` convention:

    PORT_EXPORT(GetTickCount, "_GetTickCount@0");
    DWORD WINAPI port_GetTickCount(void) { ... }

`PORT_EXPORT` (runtime.h) declares `port_<Name>` with the type of the
platform header's `<Name>` (`__typeof__`), so a definition that disagrees
with the header's declaration does not compile. The calls the game declares
itself (QueryPerformanceCounter, QueryPerformanceFrequency,
OutputDebugStringA, XGetAutoLogonFlag) are declared in runtime.h as the game
writes them.

Plain C names keep their spelling on both sides: the cdecl calls a test makes
to the host (`printf`, `setenv`), the device-type objects
(`port_xdevice_gamepad` and the rest) and the gamepad hooks
(`port_gamepad_*`).

The game's code keeps the stack 4-byte aligned, as Microsoft's ABI does, and
the host's code may assume 16 bytes, so the runtime is built with
`-mstackrealign`: each runtime function realigns the stack on entry.

## Handles

A handle is an index into the runtime's table (4096 entries), as a pointer
value `0x1000 + 4 * index`: never NULL or INVALID_HANDLE_VALUE, the two values
the game tests for failure. One table holds files, searches, mutexes,
semaphores, threads, signature calculations, saved-game searches and input
devices, because the game closes files and searches alike with CloseHandle.

## Console paths

The game names files by console paths (`d:\maps\%s.map`, `z:\preferences.dat`,
`t:\`, `n:\sgf`, `u:\` for saves). They map to host paths:

| Console path | Host path |
| --- | --- |
| the root | `$HALO2_PORT_ROOT`, else `$XDG_DATA_HOME/halo2-port`, else `$HOME/.local/share/halo2-port` |
| drive `X:` | `<root>/x` (lower-case letter), or `$HALO2_PORT_DRIVE_X` (upper-case letter) when set |
| a path with no drive | on `d:`, the title's own drive |
| `\` | `/` |
| `.` and `..` | dropped and one level up, never above the drive's folder |
| a component whose exact name is missing | the name in that folder that matches it without regard to case |

A drive's folder is made the first time a path on it is mapped. So the game's
disc can stay where it is (`HALO2_PORT_DRIVE_D=/path/to/disc`), and its
writable drives land under the user's data folder.

## Settings

| Variable | Call | Default |
| --- | --- | --- |
| `HALO2_PORT_LANGUAGE` | XGetLanguage, 1-9 (function_11ca80's numbers) | the host's locale (`LC_ALL`, `LC_MESSAGES`, `LANG`: en, ja, de, fr, es, it, ko, zh, pt), else 1 (English) |
| `HALO2_PORT_VIDEO_STANDARD` | XGetVideoStandard | 1 (any value but 3, the 50 Hz standard) |
| `HALO2_PORT_VIDEO_FLAGS` | XGetVideoFlags (function_123b0 reads 1, 8, 0x10, 0x40) | 0 |
| `HALO2_PORT_GAME_REGION` | XGetGameRegion (1, 2, 4, 0x80000000) | 1 (North America) |
| `HALO2_PORT_LAUNCH_DATA` | XGetLaunchInfo: a title's launch text (function_12200 looks for `XDEMOS`) | none: the call fails |
| `HALO2_PORT_AUTO_LOGON` | XGetAutoLogonFlag (1 signs in automatically) | 0 |

## The calls, by family

| Family | File | Calls |
| --- | --- | --- |
| clock and threads | clock_threads.c | GetTickCount, QueryPerformanceCounter, QueryPerformanceFrequency, OutputDebugStringA, SwitchToThread, Sleep, GetCurrentThreadId, CreateThread, SetThreadPriority, CreateMutexA, ReleaseMutex, CreateSemaphoreA, ReleaseSemaphore, WaitForSingleObject |
| errors | errors.c | GetLastError, SetLastError |
| handles | handles.c | CloseHandle |
| files | files.c, paths.c | CreateFileA, ReadFile, WriteFile, SetFilePointer, SetEndOfFile, GetFileSize, FlushFileBuffers, DeleteFileA, GetFileAttributesA, SetFileAttributesA, GetFileAttributesExA, CreateDirectoryA, RemoveDirectoryA, GetDiskFreeSpaceExA, XGetDiskClusterSize, XMountSecondaryUtilityDrive, FindFirstFileA, FindNextFileA |
| times | times.c | GetSystemTimeAsFileTime, GetLocalTime, CompareFileTime, FileTimeToLocalFileTime, FileTimeToSystemTime |
| memory | memory.c | VirtualAlloc, VirtualFree, XPhysicalAlloc, XPhysicalProtect, MmFreeContiguousMemory, GlobalMemoryStatus, XMemAllocDefault, XMemFreeDefault |
| console | console.c | XGetLanguage, XGetVideoStandard, XGetVideoFlags, XGetGameRegion, XGetAutoLogonFlag, XGetLaunchInfo, XLaunchNewImage, XLoadSection, XFreeSection, XSaveFloatingPointStateForDpc, XRestoreFloatingPointStateForDpc, XCreateSaveGame, XDeleteSaveGame, XFindFirstSaveGame, XFindNextSaveGame, XFindClose, XFindFirstContent, XFindNextContent, XCalculateSignatureBegin, XCalculateSignatureUpdate, XCalculateSignatureEnd |
| input | input.c | XInitDevices, XGetDeviceChanges, XInputOpen, XInputClose, XInputGetCapabilities, XInputGetState, XInputSetState |

## Choices where the game's code shows no value

- **Tick count:** milliseconds since the runtime first read the clock (it
  wraps after 49.7 days, as a console's does after its start).
- **Performance counter:** the host's monotonic clock in nanoseconds
  (frequency 1,000,000,000); function_2da0f0 needs only the rate.
- **Debug output:** the host's standard error.
- **Threads:** a stack of at least 1 MB (the game asks for 0x4000 bytes,
  sized for the console's library); the priority is kept but has no host
  effect.
- **Errors the game never compares:** bit 29 set with the host's errno in the
  low bits (`PORT_ERROR_HOST`), so a log shows the cause.
- **File sharing modes** are not enforced: the game handles a sharing
  violation but never relies on one happening.
- **File times** count 100-nanosecond units (start_prompt_screen.cpp shows
  that) from 1601-01-01 UTC. SYSTEMTIME's two words the game never reads (+4,
  +0xe) get the weekday and the milliseconds.
- **Attributes:** a folder is FILE_ATTRIBUTE_DIRECTORY and anything else
  FILE_ATTRIBUTE_NORMAL; SetFileAttributesA changes nothing on the host.
- **The cluster size** is 0x4000, the block unit unknown_216a50.cpp counts
  saves in.
- **Memory status:** the host's free memory, at most 1 GB.
- **The default heap** aligns blocks to 16 bytes.
- **Sections:** XLoadSection returns a stand-in address for any name (the
  port's image is always all in memory); the DSP image itself is the sound
  backend's business.
- **Floating-point state:** fxsave and fxrstor, per thread, nested up to 8
  deep.
- **Launching:** a console program's path returns at once (the port cannot
  run one, and the game then launches the dashboard); the dashboard (NULL)
  ends the program.
- **Saved games:** each save is a folder named by 8 hex digits in the root's
  drive, with its display name in `savename.port` beside the game's files.
- **Downloaded content:** none (the search fails with ERROR_FILE_NOT_FOUND,
  which content_find_first takes as "no content").
- **Signatures:** SHA-1 of a fixed prefix, the non-roamable flag and the data.
- **Input:** no gamepads until a host input backend calls
  `port_gamepad_connect`; memory units: none. XInputGetState fails with
  E_FAIL, the one failure function_124c00's SUCCEEDED test sees.

## What the host cannot give, or the port does not yet

- **The physical memory block at 0x80061000.** The game uses physical address
  a at a | 0x80000000 (physical_memory_malloc_low), so XPhysicalAlloc maps its
  49 MB block at that fixed address (MAP_FIXED_NOREPLACE). In a 32-bit host
  process that range is normally free; if anything is mapped there, the
  call fails and the game cannot run.
- **Gamepads:** the game names no button, so the mapping of a host
  controller to the game's eight digital and eight analog buttons
  (g_440c38, g_440c40) is the input backend's to decide, with the window.
- **Console programs** (the demo player, the downloader) cannot be launched.
- **Downloaded content** has no host source yet.
