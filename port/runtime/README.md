<!-- port/runtime: notes for the port's system services (the platform
     layer's first native code): how they are built and tested, how the
     game's objects find them, where console paths land, and the choices
     made where the game's code shows no value. -->

# The port's runtime: system services

`port/runtime/` is native code behind the system-service calls the game
makes: the clock, threads and waits, the last error, files and searches,
file times, memory, the console's settings, launching, saved games, save
signatures and input devices, with a gamepad backend on the host's event
devices. Each call is written from what the game's own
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

Three more tests run the game's own code on the runtime. `game_files_test.cpp`
runs the game's file layer: test.py compiles `src/files.cpp` and `src/unknown_136770.cpp` as game
objects, links them with the test and the runtime, and the test drives the
game's functions (create a folder and a file, open, write, read at a
position, read past the end, truncate, size, modified time, append, the two
open errors, the folder listing, delete). `game_input_test.cpp` runs the
game's input layer, `src/unknown_1248b0.cpp`, with a pipe of the kernel's
input events as its gamepad: the insertion, buttons, sticks and trigger as
the game's own update counts them, rumble from the game's request to the
runtime, and the removal. `game_async_test.cpp` runs the game's task queue,
`src/async.cpp` (150 task nodes, two mutexes, a semaphore and the worker
thread), with its file tasks, `src/unknown_1a08d0.cpp` (create with the
folders on the way, write and read at a position in 0x40000-byte steps,
size, set size, flush, close, read a whole file): the worker runs on the
runtime's CreateThread, waits on its semaphore, orders tasks by priority,
and takes 400 tasks through its 150 nodes. Those files include the C
library's headers, so these three tests run only with the compiler layer's
headers (`--compat <folder with msvc.h and string.h>`); without them they
are reported as skipped. They also link the compiler layer's
`msvc_runtime.c` when the folder has it (built for the host): the game's
code calls `_chkstk` for frames over 4 KB.

async.cpp's `function_120ba0` and `function_120d50` are inline, and
unknown_1a08d0.cpp calls them, so async.cpp's own object lacks them. test.py
builds async.cpp from a generated unit (`build/port/runtime/keep_async.cpp`)
that includes it and takes their addresses, so the compiler emits them, as
lane 7's link does for the whole game.

test.py runs every test with `HALO2_PORT_INPUT_DIR` set to an empty folder,
so the gamepad backend never picks up a gamepad of the machine's own.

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
(`port_xdevice_gamepad` and the rest), and the runtime's C calls for the
port's other host code (below).

## C calls for the port's host code

Two headers hold the runtime's calls for host code outside it. Both are
plain C with the C calling convention marked on each call (a game object's
default is fast call), and use no platform type, so the compiler layer and
a game object can include them alike. test.py checks that each is defined
and counts its tests ("C calls for the port's host code").

| Header | Call | For |
| --- | --- | --- |
| `host_paths.h` | `port_host_path(console_path, host_path, size)` | the compiler layer's `fopen`: the game opens `d:\launch.txt` (game_loop.cpp, mode `"r"`), and streams with `"rb"` (unknown_2d7880.cpp) and `"wb"` (unknown_2d7aa0.cpp) through the C library. Mapping the name first puts those files where CreateFileA puts the same console path. 0, or -1 with `errno` set (`EINVAL`, `ENAMETOOLONG`). |
| `host_input.h` | `port_gamepad_connect`, `_disconnect`, `_claim`, `_set_state`, `_rumble` | an input backend: plug a gamepad into one of the game's four ports, give its state in the game's terms, read the rumble the game asked for |
| `host_input.h` | `port_evdev_attach(fd)` | hands the event-device backend an open stream of the kernel's input events (a device, or a pipe in a test) |

For the compiler layer, `fopen` becomes:

    FILE *fopen(const char *name, const char *mode)
    {
        char path[4096];
        return port_host_path(name, path, sizeof(path)) == 0 ? host_fopen(path, mode) : NULL;
    }

where `host_fopen` is the host C library's own (the layer's choice how to
reach it under the game's name). The host's text mode is binary: `"r"`
keeps a carriage return before each line end, which game_loop.cpp's reader
strips itself (`strpbrk(name, "\r\n\t")`).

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
writable drives land under the user's data folder. The same mapping serves
the C library's file calls through `port_host_path` (above).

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
| gamepads | gamepad_evdev.c | the host's event devices behind the input calls (no game name of its own) |

## Gamepads

`gamepad_evdev.c` is the host input backend for Linux. It starts with the
game's XInitDevices, searches `$HALO2_PORT_INPUT_DIR` (default `/dev/input`)
for event devices that report `BTN_A`, again every second, plugs each
into the lowest free port (the game sees an insertion), and turns its
events into the state XInputGetState gives. A device whose stream ends
(unplugged) is a removal. `HALO2_PORT_GAMEPADS=0` turns the search off.
No window is needed: event devices are read whichever window has the focus.
The user needs read access to the device (the group `input`, or the
desktop's access list for the seat's user).

The game's side of the map is the game's own: function_124c00 reads analog
button j from byte j and digital button j from bit `1 << j`; the order of
the game's buttons is the text parser's button names (analog first, then
digital), which function_6c850 and the menus' input (unknown_190001.cpp)
confirm; a stick's y is positive up.

| Game button | Where the game reads it | Kernel code |
| --- | --- | --- |
| A, B | analog 0, 1 | `BTN_A`, `BTN_B` |
| X, Y | analog 2, 3 | `BTN_X`, `BTN_Y` (swapped with `HALO2_PORT_GAMEPAD_SWAP_XY=1`) |
| black, white | analog 4, 5 | `BTN_TR`, `BTN_TL` (the bumpers: the port's choice) |
| left, right trigger | analog 6, 7 | `ABS_Z`, `ABS_RZ`; or `ABS_BRAKE`, `ABS_GAS`; or `BTN_TL2`, `BTN_TR2` |
| dpad up, down, left, right | bits 0x01, 0x02, 0x04, 0x08 | `ABS_HAT0Y` -1/+1, `ABS_HAT0X` -1/+1, or `BTN_DPAD_*` |
| start, back | bits 0x10, 0x20 | `BTN_START`, `BTN_SELECT` |
| left, right thumb | bits 0x40, 0x80 | `BTN_THUMBL`, `BTN_THUMBR` |
| left, right stick | x and y, -32768 to 32767, y up | `ABS_X`, `ABS_Y`, `ABS_RX`, `ABS_RY` (y inverted), scaled from the device's range |

A report (`SYN_REPORT`) hands the state over; after `SYN_DROPPED` the
events up to the next report are skipped and the device's keys and axes
are read again. The X and Y choice follows the Xbox pads' driver, which
reports the console-style X as `BTN_X`; drivers that name the face buttons
by position need the swap.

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
- **The physical memory's range** (0x80061000 to 0x83145000) is reserved
  when the program starts, before the game's own constructors and main,
  with no access and no memory behind it; XPhysicalAlloc maps the block
  over it in place, and MmFreeContiguousMemory gives it back to the
  reservation. Without it, the game's own 64 MB VirtualAllocs land in that
  range (memory_test.cpp shows both).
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
- **Downloaded content:** each folder in the drive's `content` folder
  (`t:\content`, `<root>/t/content` on the host) is one package: its
  directory is that folder's console path, with no backslash at the end
  (function_19be00 adds one before a map's name), and its display name is
  the folder's name. A map pack a user already has (its maps with their
  `patch.lvl`, which function_19bfd0 reads) goes in a folder there. No
  folder, or no package in it, fails with ERROR_FILE_NOT_FOUND, which
  content_find_first takes as "no content".
- **Signatures:** SHA-1 of a fixed prefix, the non-roamable flag and the data.
- **Input:** no gamepads until the event-device backend finds one (or
  another backend calls `port_gamepad_connect`); memory units: none.
  XInputGetState fails with E_FAIL, the one failure function_124c00's
  SUCCEEDED test sees.

## What the host cannot give, or the port does not yet

- **The physical memory block at 0x80061000.** The game uses physical address
  a at a | 0x80000000 (physical_memory_malloc_low), so XPhysicalAlloc maps its
  49 MB block at that fixed address. The runtime reserves the range at
  start-up, so nothing the program maps later takes it. Only something
  already mapped there before the program starts (which a 32-bit host
  process does not have) would stop the game.
- **Gamepads:** the backend reads the kernel's gamepad layout. Pads whose
  driver reports another layout need a map of their own (none yet), and the
  rumble the game asks for is kept (`port_gamepad_rumble`) but not yet sent
  to the device's force feedback. No device could be tested here: the tests
  feed the backend a pipe, and the device search is not tested on a real
  device.
- **Keyboard and mouse** need the window (the graphics backend's).
- **Console programs** (the demo player, the downloader) cannot be launched.
- **Downloading content** needs Xbox Live (lane 14's stubs): the port only
  finds content already on the host.
