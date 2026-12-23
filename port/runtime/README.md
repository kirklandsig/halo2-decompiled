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
    python3 port/runtime/test.py --windows --wine   # the Windows build (below)
    python3 port/runtime/linux/test.py           # the scripts a Linux player starts

`test.py` (Python 3, standard library only, run from the worktree root):

1. builds every `port/runtime/*.c` for the host (`clang --target=i686-linux-gnu
   -std=c99 -O1 -mstackrealign -D_FILE_OFFSET_BITS=64 -D_TIME_BITS=64
   -msse2 -mfpmath=sse -Iport/platform`: float arithmetic in the SSE unit,
   as port/link.py builds the port's C files);
2. screens the exports: every `_Name@N` the runtime defines must be a name the
   game's source uses, and must be the symbol a game object compiled with the
   platform headers references (a generated file takes the address of each);
3. builds each family's test (`*_test.cpp`) the way a game object is built
   (the port's clang command: `--target=i686-pc-windows-msvc-elf`, the
   Microsoft extensions, the fastcall default, `<xtl.h>` from
   `port/platform`), links it with the runtime (`-no-pie`, `-lpthread`) and
   runs it with `HALO2_PORT_ROOT` set to a fresh folder of its own under
   `build/port/runtime/root/`; the families are built and run eight at a
   time, and reported in their order;
4. counts, per call, the checks that pass; a call is done when every check of
   it passes. `build/port/runtime/summary.txt` holds the result.

**No test writes into a folder of the user's.** Until round 312 the tests
took the caller's settings, and `files_test.cpp`, run where
`HALO2_PORT_DRIVE_D` named a real copy of the game, left three small files in
it and above it. Two things keep that from happening, each without the other:

- `test.py` starts every test with none of the port's settings from the
  outside, nor the two that name the user's data folders (`XDG_DATA_HOME`,
  `LOCALAPPDATA`); a test that needs one gets it from `test.py`.
- Each test's first call (`test_root.h`) looks at the root and at every drive
  a setting maps. A drive has to lie in the test's root, or in a folder with
  the file `test.py` marks a test's folder with. If one does not, the test
  writes one line that names the setting, and ends with status 9 before it
  has written anything. A test program started by hand needs that file too.

`test.py` checks both at each run, on both systems: each test program is
started twice more with a folder of somebody else's, once as the root and once
as a drive (check `own-folder`), and for the whole run 35 of the port's settings point at stand-in folders, whose
contents must be the same at the end. With both mends taken out in a scratch
copy, those stand-ins get the same three files.

Three more tests run the game's own code on the runtime. `game_files_test.cpp`
runs the game's file layer: test.py compiles `src/files.cpp` and `src/unknown_136770.cpp` as game
objects, links them with the test and the runtime, and the test drives the
game's functions (create a folder and a file, open, write, read at a
position, read past the end, truncate, size, modified time, append, the two
open errors, the folder listing, delete). `game_input_test.cpp` runs the
game's input layer, `src/unknown_1248b0.cpp`, with a stand-in event
device as its gamepad (`test_rumble.h`: a socket of the kernel's input
events whose force-feedback calls the test answers): the insertion,
buttons, sticks and trigger as the game's own update counts them, rumble
from the game's request to the runtime and on to the device, and the
removal. `game_async_test.cpp` runs the game's task queue,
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
builds async.cpp from a generated unit
(`build/port/runtime/game_async_test_keep_async.cpp`)
that includes it and takes their addresses, so the compiler emits them, as
lane 7's link does for the whole game.

test.py runs every test with `HALO2_PORT_INPUT_DIR` set to an empty folder,
so the gamepad backend never picks up a gamepad of the machine's own, and
without the variables the backend reads gamepad maps and device lists
from ("Maps for pads with another layout"), so the user's own settings
change no test. Since round 309 every test runs with the host's address
randomisation on, on both hosts, as a player's PC has it: the runtime gets
its fixed places at every start ("The fixed places", below). Only
`places_test.cpp` runs under Wine with it off, so that what sits in a place
there is what the test put into it.

`namesakes_test.cpp` checks the 46 calls whose names a Windows system
library also exports (below, "On Windows"); it links the online lane's
`port/online/online_offline.cpp` as a game object for the five socket
calls, and runs on Linux with the other families and as a Windows program
with `--windows`. With `--windows` the other families run as Windows
programs too, all but the three that feed the Linux event-device
backend a pipe (`gamepad_test.cpp`, `gamepad_map_test.cpp`,
`game_input_test.cpp`) and the one of a Linux start with no terminal
(`player_test.cpp`); and two
programs only Windows has a use for, the Windows gamepad backend's test
(`gamepad_windows_test.cpp`) and the host layer's
(`windows/host_layer_test.c`, which also runs on Linux as a family of
its own, against the host's own C library). `host_review_test.cpp` (lane
8's round 349) tests the runtime's edges, on both hosts: handles closed
while a call is on them, a closed handle's value, an empty path and the
like. The fix-up of aligned SSE
moves' test (`sse_fixup_test.cpp`) runs on both, with a second Windows
run in which a fault the fix-up leaves ends in the start-up's crash
report (on Linux a child process of the test ends by SIGSEGV instead);
on Linux it also overflows a stack in child processes, on the main
thread, a game thread and a host thread (round 290, "A stack overflow
on Linux", below); test.py also reads its standard error (below,
"Aligned SSE moves"). Where a test
looks at the host itself it says how on each host: `test.h`'s `setenv` is
the C library's `_putenv` on Windows; `files_test.cpp` and
`gamepad_script_test.cpp` use `_open`, `_access` and `_errno` there, with
Windows's flag and error numbers, and expect a text-mode `fopen` to read
CR LF as LF; `memory_test.cpp` probes an address with `VirtualAllocEx`
instead of `mmap`. Three files whose times test.py sets before the run
(two in one second, one 100 ns after a second's start) are read by
`files_test.cpp` through the game's calls and by the host layer's test
through `stat` and `fstat`, on both hosts (round 298). A test tells the
hosts apart by `__ELF__`: the game's own msvc-elf target defines `_WIN32`
on Linux too.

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

Five headers hold the runtime's calls for host code outside it. All are
plain C with the C calling convention marked on each call (a game object's
default is fast call), and use no platform type, so the compiler layer and
a game object can include them alike (`host_wave.h` is for Windows
builds only). test.py checks that each is defined
and counts its tests ("C calls for the port's host code").

| Header | Call | For |
| --- | --- | --- |
| `host_paths.h` | `port_host_path(console_path, host_path, size)` | the compiler layer's `fopen`: the game opens `d:\launch.txt` (game_loop.cpp, mode `"r"`), and streams with `"rb"` (unknown_2d7880.cpp) and `"wb"` (unknown_2d7aa0.cpp) through the C library. Mapping the name first puts those files where CreateFileA puts the same console path. 0, or -1 with `errno` set (`EINVAL`, `ENAMETOOLONG`). |
| `host_input.h` | `port_gamepad_connect`, `_disconnect`, `_claim`, `_set_state`, `_rumble` | an input backend: plug a gamepad into one of the game's four ports, give its state in the game's terms, read the rumble the game asked for. While `HALO2_PORT_GAMEPAD_SCRIPT` names a file that can be opened (since round 281; before, while it was set at all), `port_gamepad_claim` never hands out the scripted gamepad's port (the first; since round 283 also the port of each pad its file names, `pad N`), even before the script starts (round 278, lane 4's round 350: the window claimed port 0 at the game's first frame, before `XInitDevices` started the script there, and its idle state hid the script's presses; the window now gets port 1; "A scripted gamepad", below) |
| `host_input.h` | `port_gamepad_backend_calls(before_read, send_rumble)` | a backend that polls its devices gives the runtime two calls: one made before each read of a port by the game (so the game reads the device's state of that moment), one that sends the rumble speeds on |
| `host_input.h` | `port_gamepad_port_calls(port, before_read)` | (round 278, lane 8's request for the window) a call before a read kept for one port, for a source of input that owns that port alone beside a backend that holds the calls above: the game's own gamepad read of that port makes it first (after the handle check), then the backend's. `port_gamepad_disconnect` of the port takes it away, as NULL does; a port out of range is left alone. So the window's keyboard reaches the game fresh at each read beside the Windows gamepad backend, and on Linux beside the event-device backend, with neither taking the other's slot. `input_test.cpp` checks the order, that another port's read does not make it, and both ways it is taken away, on both hosts |
| `host_input.h` | `port_gamepad_stop_rumble()` | sets all four ports' rumble to zero and has the backend send it: for the program's way out, where a motor would otherwise keep turning. The runtime calls it itself when the program ends through `exit` (registered with `atexit` by the first `XInitDevices`, so it runs before the port's end of a run, which `port/link/start.cpp` registers before the game's main function; since 2026-12-13, tested by `input_test.cpp` on both hosts). After that stop the motors stay stopped: a speed the game asks for later is taken and not sent, since the game's thread may still be running while another thread ends the program (after Ctrl+C on Windows); `input_test.cpp` asks for speeds from an exit-time function that runs after the stop, on both hosts, and the check fails when the stop is not made final |
| `host_input.h` | `port_windows_gamepad_library()` | the name of the gamepad library the Windows backend loaded, or NULL (Windows only: the Linux build has no such call) |
| `host_input.h` | `port_windows_gamepads_motors_off()` | Windows only: a zero speed at once to each gamepad whose motors the backend set going, with no lock taken; for the start-up's crash report and time limit, which run no exit-time function and may come from a thread that holds a lock (2026-12-14), and its console handler on a second event and before its exit after the console's closing (2026-12-16; `windows/start.c` names it weakly, "The motors on the ways out"), and the crash filter's own thread after a stack overflow (2026-12-16, round 287, "A stack overflow") |
| `host_input.h` | `port_evdev_attach(fd)` | hands the event-device backend an open stream of the kernel's input events (a device, or a pipe in a test) |
| `host_input.h` | `port_gamepad_script_check(path)` | reads a gamepad script without running it: its steps, or -1; each line it cannot read reported |
| `host_input.h` | `port_gamepad_script_port()` | (round 281, lane 8's round 329 request for the window) the port the scripted gamepad takes: 0 while `HALO2_PORT_GAMEPAD_SCRIPT` names a file that can be opened for reading (the test the script's own read makes), -1 when the name is unset or empty or the file cannot be opened (the script then plugs nothing in). Until `XInitDevices` starts the script the file is tested at each call; from then on the answer is what the start gave. `port_gamepad_claim` asks it too, so the window can ask instead of copying the rule. `gamepad_script_test.cpp` checks all four answers and a claim's port with a file that cannot be opened, on both hosts |
| `host_memory.h` | `port_host_map_twin(first, second, length)` | one block of memory seen at two fixed addresses, for the graphics memory (below, "One block at two addresses"): 0 when both views are in place, `PORT_HOST_TWIN_TAKEN` when something sits in either range (nothing mapped), -1 with `errno` otherwise; `second` NULL for one view |
| `host_memory.h` | `port_host_unmap_twin(first, second, length)` | takes the views away, and the runtime holds their places again; on Windows refuses (`EBUSY`) while the game's physical memory is allocated in the block's first 64 KB unit |
| `host_memory.h` | `port_host_places(count)` | (round 309) the list of the program's fixed places, each with whether the program has it ("The fixed places", below) |
| `host_memory.h` | `port_host_places_again(holder)` | (round 309) how many times the program started itself again to get them, 0 as a rule, and what sat in the way the first time, in words |
| `host_memory.h` | `port_host_place_holder(start, length, words, size)` | (round 309) what sits in a range now: "the library NAME sits there", "the file NAME sits there", "other memory of the program sits there" |
| `host_player.h` | `port_host_player_say(prefix, text)` | (round 311) a line the player must see: on the standard error, on Windows in the text window too and, in a game with a window, in a message window (round 314), and on Linux in a message window where nobody reads the standard error ("On a Linux desktop", below). It waits for nobody, and any thread may call it |
| `host_player.h` | `port_host_player_note(prefix, text)` | (round 311) the same line with no message window |
| `host_player.h` | `port_host_player_unread()` | (round 311) 1 where nobody reads the standard error (Linux; 0 on Windows), for code that would else go on with nothing to see |
| `host_player.h` | `port_host_player_no_window(why)` | (round 314) the window could not be opened: the player is told, and where nobody could see the game the program ends with status 4 ("No window to open", below); else it returns |
| `host_faults.h` | `port_sse_fixup_install()` | (2026-12-15) puts the fix-up of aligned SSE moves (below, "Aligned SSE moves at addresses that are not aligned") in front of whatever handles faults now, or takes it away when `HALO2_PORT_SSE_FIXUP` is `0` (read at each call): 1 when it is in place, 0 when off. The runtime calls it itself when the program starts; host code that sets a SIGSEGV action of its own later (the online lane's test host) calls it after, so what the fix-up does not make goes on to that action |
| `host_faults.h` | `port_sse_fixup_moves(places)` | the moves the fix-up has made since the program started, and the places (instructions) it made them for, the first 64 kept |
| `host_faults.h` | `port_host_fault_stack()` | (2026-12-16, round 290) on Linux, an alternate signal stack of the runtime's for the calling thread (64 KB at least, a page below it that faults, taken back when the thread ends), and the thread's stack's ends kept, so a stack overflow on it runs the fault handler and is reported in one line before it goes on as before ("A stack overflow on Linux", below); a thread with an alternate stack keeps it; 1 when the thread has one, 0 with `HALO2_PORT_FAULT_STACK=0`. The runtime calls it for the main thread, each thread the game starts (`CreateThread`) and the gamepad backends' threads; **host code calls it first in each thread it starts with `pthread_create`**. On Windows it does nothing (the start-up keeps its own room on every thread the host layer starts) and returns 1 when the program has the start-up |
| `host_faults.h` | `port_host_interrupt()` | (round 278, lane 8's request for the window's close) ends the run the way the host's Ctrl+C does, with one line on the standard error. On Linux (`sse_fixup.c`) the interrupt signal to the program's own process: with the default action (the port sets no handler) the process ends at once, as at Ctrl+C; an "ignore" action (a run started in the background by a shell without job control) is set back to the default first, and the signal is let in on the calling thread; with a handler the program has set, that handler runs and the call returns. On Windows (`windows/start.c`) the start-up's own way for Ctrl+C: a thread of the program's calls `exit(0xc000013a)`, the call returns at once, a Ctrl+C after it ends the process there and then, and a second interrupt does nothing. `sse_fixup_test.cpp` checks Linux's in four child processes (the default, ignored, a handler, blocked on the calling thread); the start-up's test checks Windows's ("host-interrupt") |
| `host_wave.h` | `port_host_wave_calls(library)` | (round 278; Windows only, in `host_windows.c`) the system's wave calls (`winmm.dll`'s seven `waveIn` and six `waveOut` calls the sound device's output and the voice headset use, and since round 279 `waveOutPause` and `waveOutRestart`), loaded once for the whole program, with the two lanes' forms of a sound and a block; below, "The host layer for the port's other folders" |
| `host_memory.h` | `port_host_physical_protect_call(call)` | (2026-12-14, for stop 13, lane 7's round 309 request) host code that keeps a copy of the game's memory of its own, such as the graphics backend's images of render targets, gives the runtime a call to hear when part of the game's physical memory has a new user, so it can drop those copies: the memory's new user writes it next, and a copy written back later would overwrite that (stop 13, `port/link/README.md`). The game calls the platform's page-protection call right after it hands memory on (the texture cache's lend and taking back, a render surface made in lent memory, a map's block, the game state's memory, the movie player's; the header lists each caller and its protection), so once the pages' protection has changed the runtime's page-protection call makes the call with the pages (the game's addresses, rounded out to whole pages) and the game's `PAGE_` word as it passed it; not for a change the runtime refused or the host could not make. On the game's thread, with no runtime lock held. One call at a time (each replaces the one before; NULL, the start, is none); the same code on Windows. A registration call rather than a name the runtime would call weakly: a weak name left undefined counts as a platform name to implement in `port/link.py`'s groups. `memory_test.cpp` gives a call and checks what it gets, on both hosts |
| `host_memory.h` | `port_host_code_memory(length, name)` | (round 297, lane 4's round 368 request) memory for instructions the port's host code writes while the program runs (the graphics folder's own code for a draw's colour steps and a vertex program's steps, which asked Linux for it and so ran on the Linux image alone): `length` bytes rounded up to whole pages, zero-filled, readable, writable and runnable at once, on both hosts; `name` is the block's label in the Linux process's map; NULL with `errno` when there is none (below, "Memory for instructions written at run time") |
| `host_memory.h` | `port_host_code_memory_free(address)` | takes such a block away whole, by the address the call gave; -1 with `errno` `EINVAL` for any other address |
| `host_memory.h` | `port_host_code_memory_name(address, offset)` | (round 298) the name of the block an address is in, with the address's byte in the block in `*offset` (NULL: not wanted), or NULL for an address in no block; it takes no lock and allocates nothing, so a crash's report may ask it ("A crash inside written code", below) |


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

## The fixed places

The port needs three ranges at addresses it cannot choose, since the
game's own code has them (round 309; `host_memory.h`). A search of the
whole port found no other: everything else goes where the host puts it.

| What | Linux | Windows (64 KB units) |
| --- | --- | --- |
| The game's physical memory | 0x80061000 to 0x83145000 | 0x80060000 to 0x83140000 |
| The graphics memory | 0x83145000 to 0x84000000 | 0x83140000 to 0x84000000, with the game's last 0x5000 bytes |
| The graphics memory's second view | 0xf3145000 to 0xf4000000 | 0xf3140000 to 0xf4000000 |

**How often one is taken.** Counted with a small program that has the
runtime and nothing else, each start a layout of its own, on 2026-12-22 at
a load of 80 to 110:

| Host | Before round 309 | Now |
| --- | --- | --- |
| Linux, randomisation on | 71 of 1,000 starts (the C library, the loader and the kernel's own pages, in the second view); the graphics folder started the game again, no other program had help | 5,000 of 5,000 have all three |
| Wine, randomisation on | 39 of 440 starts (Wine's own Linux side, in the second view) | 1,200 of 1,200, of which 151 started again (once in 142, twice in 8, four times in 1) |
| Either, randomisation off | none (100 starts each) | none, and none started again (100, 20) |

**What the runtime does.** It holds the places, as reservations with
nothing behind them, before anything of the program runs. Where one is
taken already, nothing can move what sits there, so the program starts
again by itself, 20 times at most:

- **Linux** (`memory.c`, a constructor of priority 101): the same process
  runs the program's file anew, with its words and settings. First with
  the randomisation off, which puts the libraries above 0xf4000000; where
  that is refused (some containers) or does not help, with it on, a new
  layout each time. The stack's allowed size is set to 8 MB for the new
  start when it was more: at about 200 MB Linux lays the libraries out in
  the second view's place every time. Nothing is said, since it is the
  usual way of one start in 14.
- **Windows** (`places_windows.c`, called by the start-up before the
  program's first constructor): a new process of the same program, made
  stopped. Its places are reserved from outside while nothing has run in
  it, and only then it goes on. What another program puts into it later
  has to go elsewhere. A new process that lacks one all the same is ended
  while still stopped, and another is made. The first process waits and
  ends with the second one's status; the two are one program to whoever
  started it, to Ctrl+C and to the text window's closing, and when the
  first is ended from outside the second goes with it. After Ctrl+C the
  first ends only once its own thread for the key runs, and that thread
  stays: Wine otherwise lost the status now and then (8 of 500 runs in
  which the second process ended at the key at once, none of 900 since).
  One line on the standard error says what sat there.

**When no start helps,** the program goes on without the place, since a
tool or a test may not need it. `port_host_map_twin` then says once what
sits in the graphics memory's place, and the game's first call for its
memory ends the program with status 2. Before, the game wrote there and
ended at a fault.
On Linux the layout is a fixed one from there on: the graphics folder has a
new start of its own from before round 309, which it makes only with the
randomisation on, and the two together began again for ever (4,344 starts
in six seconds, with something in the place each time; now 21, and the
line).

**What Microsoft's documents say of each call the new start makes, and what
only a real PC can show** (round 310; read on 2026-12-22 on Microsoft's
public pages, whose names stand in brackets, and in the public source of
the text window's own program). No real Windows PC has run the new start
yet.

| What it does | What the documents say | What only a real PC can show |
| --- | --- | --- |
| Has addresses above 0x80000000 at all | A 32-bit program marked for large addresses has 4 GB on a 64-bit Windows, 2 GB on a 32-bit one, where no start helps (Memory Limits for Windows and Windows Server Releases) | what the system's own parts, a scanner, an overlay or a recorder has put into the three places by then |
| Makes the process stopped (`CreateProcessW`, `CREATE_SUSPENDED`) | Its first thread does not run until `ResumeThread` (Process Creation Flags). The call returns before the process is set up, and a library that is missing or does not start ends it later, with a status `GetExitCodeProcess` gives (CreateProcessW) | what is in a stopped process: no page says that only the system's own first library is there. A scanner may put its own in, or hold the process, before the call returns, and may dislike a program that does this at all |
| Reserves memory in it (`VirtualAllocEx`) | A range is reserved in the process whose handle is given, with nothing behind it; one that is reserved already is refused (VirtualAllocEx) | that a reservation made before the process has set itself up is kept |
| Asks what sits there (`VirtualQueryEx`, `NtQueryVirtualMemory`) | Needs the right to look at the process, which the handle has (Process Security and Access Rights). `kernel32.dll`'s own call for a file's name came with Windows 7 (GetMappedFileNameW), so since round 310 it is asked of `ntdll.dll`, whose page names only its plain information as supported (NtQueryVirtualMemory). Where it refuses, the words are "other memory of the program sits there" | the names of what sits there |
| Hands on the standard handles | A handle goes on when it is marked so and the call says so, with the same value; for the three standard ones a flag has to say that they are given (Inheritance, STARTUPINFOW). `SetHandleInformation` marks a text window's handles too | a text window, a file and a pipe, each at both ends |
| Hands on the C library's open files (two words of STARTUPINFOW) | Kept for the C library, and "must be zero" for everyone else. The port gives them as it got them, so they are the C library's own | that the second process has them. Without them it still has the three standard handles |
| Gives the rest of STARTUPINFOW as it got it | A shortcut's key comes in the place of the standard input's handle, with a flag that cannot be used beside the one for the three handles. **Until round 310 both were given, so a game started by a shortcut's key could make no new start**; now the key stays with the first process | which window comes to the front at the key |
| Puts the process into a job that ends it with the first one (`CreateJobObjectW`, `SetInformationJobObject`, `AssignProcessToJobObject`) | Closing the last handle ends every process in the job (Job Objects). Since Windows 8 a process that is in a job already, through what started it, goes into an empty one as well, except where the outer job limits the use of windows; before Windows 8 a process has one job only and the call fails (Nested Jobs, AssignProcessToJobObject). The program goes on without the job then | which jobs a PC's own parts put a program into (the text window's program, a game library, the compatibility helper) |
| Lets it go on (`ResumeThread`) | The stops it had, 1, is the answer (ResumeThread) | |
| Ends one that lacks a place (`TerminateProcess`) | Returns before the process is gone, so the end is waited for; no library is told (TerminateProcess) | |
| Ctrl+C | Goes to every process of the text window (SetConsoleCtrlHandler) | that the second one's status comes through |
| The text window is closed | Every process of the window is told and then ended, five seconds after it was told at the latest (HandlerRoutine). By the window's public source they are told one after another, the newest first, so the game before the process that waits for it. Another program of this kind, or an older one, may do it the other way round. **Until round 310 the first process then waited its five seconds and took the game along, maybe in the middle of a save**; now it lifts the job's rule and lets itself be ended at once | the order. Before the Windows 11 of late 2024 the window also stops at a process that is gone already, so it may need a second click |
| A sign-out, a shutdown | A program that has loaded the system's window libraries hears of it only by its window (SetConsoleCtrlHandler), and the game's window does (`port/window/README.md`). Programs are ended by levels, the high ones first, and each starts at 0x280 (SetProcessShutdownParameters). So the first process now asks for 0x100, the range for the last ones | that the game is told before the first process is ended |
| Maps the graphics memory's two views (`MapViewOfFileEx`) | A view goes to an address asked for only where nothing is, and no page promises an address (MapViewOfFileEx). So each reservation is let go right before its view is mapped, in the program's start, while the port has no other thread | whether another program's thread in the process ever comes between; the map is then refused, and said |

`check-pc.exe` makes ten such starts on the player's PC with the runtime's own
code, and says how many needed a second one and what sat there
(`port/README.md`, "What only a Windows PC can show"). A new start happens
only where the plain one found a place taken.

`places_test.cpp` puts something into a place before the program's first
instruction and checks the starts on both hosts: each of the three places,
three starts in a row, no leave to choose the layout, a stack of 200 MB, the
program's words and status, a crash, Ctrl+C, the first process ended from
outside, and a place taken in every start. Since round 310 also, on
Windows: the text window closed with the first process told first, a start
by a shortcut's key, and a Windows that takes a process into one job only.
The strict Windows of the host layer's test refuses what the documents
refuse there, and ends the test where the first process has not asked to be
ended last. Each of the three mends was taken out in a scratch copy, and
the test failed each time.

## Memory the game asks for without an address

`VirtualAlloc` with no address gives memory below 0x80000000 as long as there
is room (round 310, lane 7's remedy from its round 352). On the console what
lies above is the physical memory, and the game counts on it: the allocator of
its caches (`function_13d370`, `src/unknown_13d170.cpp`) looks up a limit for
each kind of request, and for the highest kind reads one place past its
table, where the address of its blocks lies, and compares it as a signed
number. An address above 0x80000000 is a negative one, and every such request
was refused: no animation was ever loaded ahead of its use. Windows gives low
addresses by itself. Linux gives high ones, so there `port_pages_low`
(`memory.c`) picks the place: right under the last one, down to 0x10000000,
then from the top once more, so that freed places come back into use. When
nothing is left below, the host gives what it has.

The whole game on Linux, three runs of 420 s at a load of about 90 to 130,
with counters in a scratch copy of the allocator: with the host's own places
it asked 484,135 times for the highest kind and was refused every time (it
asks again as long as it has none). With the remedy it asked 126 times in one
run and 217 in another, and was given every one. The first level began in all
three: after 278 s without the remedy, 278 s and 207 s with it.
The Windows program, whose system gives low addresses by itself, reached the
level too (under Wine, 254 s).

`memory_test.cpp` asks for a small, a large and a pool-sized block, 300 of
many sizes with half of them freed and asked for again, and blocks of 64 MB
until 0x80000000 is full (27 of them, then one above it), and one more once
they are freed. With the memory put where the host likes, or with no second
turn from the top, the test fails.

## One block at two addresses (the graphics memory)

The game reads a graphics resource's memory at its physical address |
0x80000000 and locked bits at | 0xf0000000, so the port's graphics memory
above the game's own (physical 0x3145000 to 0x4000000) must be one block
that both 0x83145000 and 0xf3145000 show. `port_host_map_twin` and
`port_host_unmap_twin` (`host_memory.h`, defined in `memory.c`) give it
to the graphics folder, which calls them from a start-up function, after
the runtime has taken hold of the fixed places (priority 101) and
before the game's constructors (102).

- **Linux:** an in-memory file (`memfd_create`) the length of the block,
  mapped shared at each address with `MAP_FIXED_NOREPLACE`. An address in
  use (`EEXIST`, or an old kernel that took the address as a hint) is
  `PORT_HOST_TWIN_TAKEN`. For the graphics memory itself the views replace
  the reservations the runtime holds there, in one step (`MAP_FIXED`).
- **Windows:** a section of the page file's memory
  (`CreateFileMappingA`) and a view of it at each address
  (`MapViewOfFileEx`); the section's handle is closed through
  `ntdll.dll`'s `NtClose` (`CloseHandle` is one of the runtime's own
  names), and the views keep the memory. Windows places a view only at a
  multiple of 64 KB, so the block starts at the 64 KB boundary at or
  below the first address: 0x83140000 for the graphics memory, 0x5000
  bytes lower, and the second view at 0xf3140000; both addresses must
  sit at the same place in their 64 KB units. An address in use is told
  by the map's own error (`ERROR_INVALID_ADDRESS`, read with
  `RtlGetLastWin32Error`): asking `VirtualQueryEx` first does not work
  under Wine, which reports the free space above 2 GB of a large-address
  program as reserved and maps there all the same.
- **The game's physical memory on Windows.** Its reservation, 0x80061000
  to 0x83145000, ends inside the block's first 64 KB unit, and Windows
  gives a unit to one allocation only: with one reservation the view at
  0x83140000 is refused (error 487, measured under Wine). So on Windows
  the runtime reserves the range in two parts, split at 0x83140000, and
  the twin call takes the second part over (released, and the block
  mapped from the boundary): the game's last 0x5000 bytes are then the
  block's first, without access until the game's `XPhysicalAlloc` makes
  them its own (zero-filled), and also seen at 0xf3140000, as the console
  shows all its memory at 0xf0000000 | p. `XPhysicalAlloc`,
  `XPhysicalProtect` and `MmFreeContiguousMemory` work on the two parts
  separately; the unmap gives the second part back to its own
  reservation, and refuses while the game's memory is in it. On Linux
  the range is one reservation, as before.

`memory_test.cpp` checks both forms through the game's own calls, in the
order the game's start makes them: the block at both addresses with the
physical range held, zero-filled, one view's writes read through the
other, an address in use refused as taken, the game's whole block
allocated right below it, a protection change across 0x83140000, the
free and the allocation again (zero-filled to its last byte), the unmap
refused on Windows while the game's memory is in the block, both views
gone after the unmap, the range held again, one view alone, and the
arguments refused (17 checks under Wine, of the test's 61, and 14 on Linux, of 59).

## Memory for instructions written at run time

The graphics folder writes some of its work as the host's own
instructions while the game runs: a draw's colour steps (lane 2's round
243) and each vertex program's steps (lane 4's round 368). Both asked
Linux for the memory themselves (`mmap` with the right to run), so both
ran on the Linux image only and the Windows image kept the slower loops.
`port_host_code_memory` and `port_host_code_memory_free`
(`host_memory.h`, defined in `memory.c`) give that memory on both hosts
(round 297, lane 4's request).

- **What a block is.** `length` bytes rounded up to whole 4 KB pages,
  zero-filled, which the program may read, write and run, all three at
  once for as long as the block lives. That is what the writers need: one
  thread writes a new program's instructions into a free part of the
  block while other threads run those written before, in the same pages.
  The host chooses the address; the runtime's reservation of the game's
  physical memory is made when the program starts, so a block never
  lands in it.
- **Linux:** a private anonymous mapping (`PROT_READ | PROT_WRITE |
  PROT_EXEC`). `name` is set as the mapping's name (`prctl`,
  `PR_SET_VMA_ANON_NAME`), so the process's map shows the block as
  `[anon:NAME]` and a profile tells this code from the rest, as the
  folder's own mappings did ("port pixel code", "port vertex code"); a
  kernel without names for such mappings, or a name it does not take
  (80 characters or more, or one of `\`, `` ` ``, `$`, `[`, `]`), leaves
  the block unnamed and the call still succeeds. Two blocks with one name
  that the kernel places side by side show as one line of the map.
- **Windows:** an allocation of the process's own pages
  (`VirtualAllocEx`, reserved and committed, `PAGE_EXECUTE_READWRITE`),
  which starts on a 64 KB boundary; the system keeps no name for it, the
  runtime does (below).
- **The list.** The runtime keeps each block's start and length (32
  places) for the free, which takes a whole block by the address the
  call gave and refuses any other address (`EINVAL`): an address inside
  a block, one freed already, NULL. A 33rd block at a time is refused
  (`ENOMEM`); the graphics folder has two.
- **When there is none.** NULL with `errno`: `EINVAL` for a length of 0
  (or one that does not round up to pages), `ENOMEM` when the host has no
  room, and on a Linux host whose rules forbid memory that is writable
  and runnable at once, the host's own error. The callers go on with
  their loops, as they did where their own `mmap` failed.
- **A crash inside written code** (round 298). Such an instruction is in
  no image's file, so its address alone says nothing in a crash's report.
  The runtime keeps each block's name (its first 79 characters) and
  `port_host_code_memory_name` gives it back for any address in the
  block. The Windows start-up asks it when it reports a crash and writes
  a second line right after the crash line:
  `port windows: the crash is in written code: ADDRESS is byte OFFSET of
  the block "port vertex code"`. An address in an image, or in no block,
  adds no line, and a Windows program without the runtime has none (the
  call is a weak name there). On Linux the process's map names the block.
- **What is the caller's own.** Both hosts are x86, so nothing has to be
  said between writing instructions and running them; no thread may be
  running the bytes being written. Written code is entered from the
  image's C code: on Linux that code calls with the stack on a 16-byte
  boundary, on Windows with it on a 4-byte one (both checked on clang's
  code for a call through a pointer), so written code that keeps 16-byte
  values on the stack must align it itself.

`memory_test.cpp` writes its own small functions into a block and runs
them (19 checks on Linux, 18 under Wine with each C library DLL): a
function that returns a number; a loop of SSE instructions over rows of
four floats, written into the block's last 32 bytes; on Linux the block
under its name in the process's map, where the kernel keeps names; one
thread writing and running 40,800 new functions in 20 rounds through the
block, the first page among them, while another thread calls the first
function all the while (some millions of calls in a run, none with a
wrong result); a second block of 1 byte, a page of its
own; the refusals; 32 blocks at a time and no more; the block's name for
its first and its last byte with their offsets, none for the program's
own code, its stack or NULL, "" for a block without a name, a long name's
first 79 characters, none after the free (round 298's five); and the
free, after which the host can map the block's first page again. As a Windows program
it also runs a second time to crash inside a function written at byte
0x1230 of a block: the crash line, the line of the block's name and that
byte, and status 3. Three wrong forms of
`memory.c`, each tried once on Linux: without the right to run, the test
ends by signal 11 at the first written function; a free that leaves the
block on the list fails two checks; no name set fails the map's check.

**Seen with lane 4's vertex stage (round 297, a scratch copy of its
branch, not in the tree).** With the stage's own `mmap` replaced by
`port_host_code_memory` and its Linux-only condition dropped, its host
test of random vertex programs gives the same output as before on Linux,
and built as a Windows program over the host layer's headers it runs the
programs' own code under Wine: 51,919 blocks by the code, 8,000 programs
written, 6,000 found again, none refused, no vertex different from the
loops' (without the change: 0 blocks by the code on Windows).

**The whole game with it, as a Windows program (round 298, a scratch
image again).** Lane 4's round 369 takes its code's memory from this call
on Linux and still leaves the Windows image out by its own condition.
With that condition dropped, its host test finds no vertex different
between the code and the loops on either host at -O1, -O2 and -O3 (51,919
blocks each time). The whole game's Windows image, headless under Wine
with the drawing backend on the host's software driver, ran the code with
its check on (`HALO2_PORT_VERTEX_CODE=check`: every block by the code and
by the loops, compared) for 1,500 s, from the title screen through the
first campaign level's scene into the second level's first room:
3,058,867 blocks by frame 2,504, 97 programs written, 95,474 found again,
none refused, none different, and no crash. Not measured: the time it
saves there, and a real Windows machine.

## Aligned SSE moves at addresses that are not aligned (the fix-up)

`sse_fixup.c` (since 2026-12-15; the online lane's request of its rounds
236 and 238) makes an SSE move that needs a 16-byte boundary, and faults
because its address has none, unaligned, and lets the thread go on: in
every program that links the runtime, on Linux and on Windows, the game
run of `port/link.py` and the Windows link among them.

Why. The console's compiler happens to put some of the game's stack
buffers on a 16-byte boundary, and the game's code reads the objects it
builds there with moves that need one. The port's compiler owes a char
array no alignment (on the 32-bit x86 targets a local array of any size
is aligned to 1), so such a move faults: a general protection fault, with
no address. The online lane found the first one, its stop 10
(`port/online/README.md`): `function_3009e0` builds a leaf's shape in
`char buffer[0x100]`, and the leaf's code reads it with `movaps`, on the
vehicles' ray tests in a multiplayer game. No compile option answers it,
and the game source's own answer (the buffer aligned) is its owner's.
Until then the online lane's game test made the moves itself, in its own
test host only; the port's own runs still faulted there.

What it makes: `movaps` and `movapd` (0f 28, 0f 29), `movntps` and
`movntpd` (0f 2b), `movdqa` (66 0f 6f, 66 0f 7f) and `movntdq`
(66 0f e7), with any 32-bit memory operand. The move is made on the XMM
register in the thread's saved state (Linux: the signal frame's FXSAVE
image; Windows: the CONTEXT's), and the thread goes on after the
instruction. Only moves: the port builds the game at -O0, where the
compiler reads memory into a register with a move before it computes, so
the moves are the whole of this fault there. The other SSE instructions
that read memory in `port/link.py`'s -O0 run image (counted on
2026-12-15: 2,122) read the compiler layer's own copies or constants:
381 are in the compiler layer's `_mm_add_ps`, `_mm_sub_ps` and
`_mm_mul_ps`, through the pointer to the copy the caller makes of a
value it passes; 1,316 read the stack frame (slots the compiler aligns),
400 a fixed address (constants) and 25 are in the port's own code; none
of the game's reads through a pointer. An optimised build folds reads
into arithmetic, which faults as before.

Memory: the 16 bytes are read or written only when the host says they
can be (Linux: `process_vm_readv` and `process_vm_writev` on the process
itself; Windows: `VirtualQuery` for every page, committed and readable,
or writable for a store); a store the host takes only in part has that
part put back. What cannot be made so goes on as below; a host that
refuses those two calls (a container's system call filter can) leaves
every move to fault as before.

The fault: on Linux a SIGSEGV whose code is `SI_KERNEL` (a general
protection fault, no address); on Windows the exception code 0xc0000005
(Wine gives that code too, as the test notes) or 0xc0000096. Whatever the
code, the fix-up makes nothing but the moves above.

What goes on: any other fault, and a move that cannot be made, goes to
what handled faults before. On Linux that is the SIGSEGV action in place
when the fix-up was put in (`port/link.py`'s report of the run image, a
test host's own), called as the kernel calls it; with the default action,
that action is put back and the instruction runs again, so the process
ends by SIGSEGV as it did without the fix-up. On Windows the fix-up is
the first vectored exception handler, and every exception it does not
make goes on to the rest (the start-up's crash report at the end).
Since round 311 the same handler takes the crash's other signals on Linux and
says each crash in one line first ("On a Linux desktop", below).

Where it is put in: a constructor calls `port_sse_fixup_install`
(`host_faults.h`) when the program starts. On Linux it has no priority,
so it runs after the constructors with one and, among the rest, in the
link's order: `port/link.py`'s run image installs its fault report from
the first object of its link, so the fix-up keeps that report as the
next handler (checked on the run image's constructor list, below). Host
code that sets its own SIGSEGV action later replaces the fix-up; it calls
`port_sse_fixup_install` again after it to put the fix-up in front (each
call reads the switch again; a second call while in front changes
nothing). On Windows the order does not matter: a vectored handler comes
before any other.

Reports: each new place (the instruction's address) once on the standard
error, with the move, its address, the register and the callers on the
frame pointer chain inside the program's image, as `port runtime: sse
fix-up: 0x... movaps, a load from 0x... (xmm0), made unaligned; move N;
callers 0x... 0x...`; and the count at 1000 moves and each power of ten
after, `port runtime: sse fix-up: 1000 moves made unaligned so far, at
26 places` (since round 296 "at 1 place" for one, lane 7's request;
"places or more" once the list is full). The first 64 places are kept
(`port_sse_fixup_moves`). The text is made without the C library's
print.

How much it makes (lane 7's rounds 337 and 338): in a 240-s run of the
whole game with its data it ran on the game's main thread over 100,000
times, at 4 places, all aligned moves of the game's own code on stack
data the game's 4-byte-aligned stack leaves unaligned. Each is a run of
the handler, so a read of the main thread's signal mask may find the bad
address's signal blocked (in 1.9% of 1,257,460 reads in 40 s of another
data run, in short spells: lane 7's thread census reads a mask again
before it counts a signal blocked, `port/link/README.md`). The port's own
code the game calls no longer
needs it: lane 7's maths wrappers (round 338) and the compiler layer's
division helpers (round 296, `port/README.md`, "The 64-bit helpers") read
their arguments one at a time.

The switch: `HALO2_PORT_SSE_FIXUP=0` turns it off (the moves fault as
before); any other value, or none, leaves it on.

`sse_fixup_test.cpp` (built as a game object; on Linux and as a Windows
program) runs each move at addresses 1 to 15 past a boundary, with each
form of operand (a base, displacements of 8 and 32 bits, an index with
scales 2, 4 and 8, an address alone, an index with no base, the stack
pointer and the frame pointer as base), checks the bytes moved and those
around them, the other XMM and general registers and the flags, the
count; the game's own shape (an object in a char buffer at 4 past a
boundary, read at -O0: through the compiler layer's `__m128` no move,
since `-fmax-type-align` has such reads take any address, and through a
structure whose declaration states its alignment, as the game's
`__declspec(align(16))` types do, two moves; 2026-12-15);
a move on another thread; a handler set later and the fix-up put in front
again; and with a catcher of its own as the next handler, what it must
leave: an SSE computation on an unaligned operand, a load from an
address with nothing there, a store to a read-only page and one whose last
8 bytes are on it (nothing written), a load whose end is on an
inaccessible page, and the switch. On Linux a plain handler (no
`SA_SIGINFO`) next hears of an access fault and opens the page, and the
fix-up then makes the move, and a child process with the default action
next ends by SIGSEGV; on Windows a second run (the "crash" way) ends in
the start-up's crash report, status 3. Since round 296 the test makes
1000 moves at the first place alone (one load in a function that is never
inlined; each inlined copy of a load is a place of its own) and then moves
at a second up to 10000. test.py also reads the test's standard error:
each place's line whole, each place once, a line for every place counted,
and each count line whole with "place" for one and "places" for more,
the one at 1000 moves "at 1 place" and the one at 10000 "at 2 places"
(with round 295's file it said "at 1 places", and the check fails). 16 faults put into scratch copies of `sse_fixup.c`
(2026-12-15: the decoding of each operand form, the register, a load
for a store, a store or load the host takes in part, the switch, a
second install, the next handler of each kind, each move reported, the
XMM registers' place in the saved state) each fail the Linux run.

Checked on 2026-12-15 (none of it kept as a test, it needs a scratch
copy or a game data folder):

| check | result |
|---|---|
| `port/link.py`'s run image: its constructor list | 84 entries; the link's fault report is the 4th, the fix-up the 84th (after `port/link.py`'s pad script) |
| `port/link.py`'s fault report object first in a link with an object whose `movaps` reads 3 past a boundary and then `mulps` does | the load made (one report line), then the fault report at the `mulps`, exit 99; with `HALO2_PORT_SSE_FIXUP=0` the report is at the `movaps` |
| the online lane's system-link game test (`system_link_game_test.py`, two machines, map A, 60 s, `--actions 3`, its own fix-up off), its test host calling `port_sse_fixup_install` after it sets its own handler (a scratch copy of that file; the game source's stops 5 and 6 patched in the scratch copy as that lane does) | passes: menu 3 of 3, host 45 of 45, client 50 of 50, the client's player in a vehicle; on each machine 14 places, all stop 10's (8 in `function_2deb20`, 6 in `rotate_2da450`, from `function_3009e0`), every address 11 past a boundary, past 10000 moves (under 100000) by the end |
| the same with `HALO2_PORT_SSE_FIXUP=0` | fails as before: host and client end at `function_2deb20`'s first `movaps` (stop 10), exit 99 |

### A stack overflow on Linux (2026-12-16, round 290)

The kernel puts a signal's frame on the stack of the thread that
faulted. When that stack is used up it cannot, and it ends the process
by SIGSEGV with no handler run at all: no line of the fix-up's, of
`port/link.py`'s run image report or of anything else. Measured here
(the C library 2.39, a 32-bit program whose function calls itself with
1,000-byte frames): with no alternate signal stack, status 139 and
nothing on the standard error, on the main thread and on a thread of
`pthread_create`; with an alternate stack (`sigaltstack`) and an action
that asks for it (`SA_ONSTACK`), the handler runs on both. The fix-up's
action has asked for it since it was written, but no thread had one, so
until this round a stack overflow in a Linux run was never reported. (On
Windows round 287 gave the start-up's crash report its room: "A stack
overflow", above.)

Each thread now gets one. `port_host_fault_stack()` (`host_faults.h`)
maps 64 KB, or four times the kernel's least for a signal's frame
(`AT_MINSIGSTKSZ`: 3,632 bytes on this processor, with AVX-512) when
that is more, with a page below it that faults (a handler that runs out
of it ends there and writes over nothing), makes it the calling thread's
alternate stack, and keeps the thread's stack's ends (the C library's
thread attributes) in a table of 256 threads. When the thread ends, a
thread key's destructor takes the stack off, unmaps it and frees the
slot. A thread that has an alternate stack already keeps it (its ends
are kept all the same); a second call changes nothing. In a child
process (`fork`) the forking thread's slot becomes the child's main
thread's and the rest are freed. `HALO2_PORT_FAULT_STACK=0` gives none
(the call returns 0, read at each call). The callers: the fix-up's
constructor for the main thread, before the fix-up is put in; the
runtime's thread start for each thread the game starts (`CreateThread`,
`clock_threads.c`); the event-device backend's thread and the scripted
gamepad's. Host code that starts threads of its own with
`pthread_create` calls it first in each.

The report. The fix-up's handler, now on that stack, takes a fault that
comes with an address (`SEGV_MAPERR` or `SEGV_ACCERR`) for the thread's
stack overflow when the address lies below the top of the thread's kept
stack and at most 64 KB below its bottom (a frame over a page is probed a
page at a time from the stack pointer down, so its fault can lie well
below the stack pointer), or, on a thread with no slot, within 64 KB of
the stack pointer. It writes one line, made as the fix-up's report is,
the first four times in a process:

    port runtime: stack overflow on thread 272720 (the main thread): at 0x0804dcf9, address 0xff40dfec,
    stack pointer 0xff40dfec; the thread's stack 0xff40e000 to 0xffc0c000 (8184 KB), the address 20 bytes
    below its bottom; callers 0x0804dd24 0x0804dd24 0x0804dd24 0x0804dd24 0x0804dd24 0x0804dd24 0x0804dd24 0x0804dd24

(one line in the program's output; the callers from the frame pointer
chain, read through the fix-up's checked reads). Then the fault goes on
as any other: with the default action next the process ends by SIGSEGV,
as before; a handler next runs on the same alternate stack, whether its
own action asked for one or not. The motors need nothing on Linux: the
kernel erases a file's effects when the process ends ("Rumble").

`sse_fixup_test.cpp` checks it on Linux: the main thread has an
alternate stack of 64 KB or more when `main` begins (looked at before any
call), and the call returns 1 and keeps it; a game thread
(`CreateThread`) has one from its start; a host thread (`pthread_create`)
has none before its call, one of 64 KB or more after it, whose page
below faults (a read of it reaches the test's catcher), the same one
after a second call, and both its stack and that page are unmapped once
it ends; the switch gives none. Then seven child
processes overflow a stack with a function that calls itself with frames
of over 1,000 bytes: on the main thread, a game thread and a host thread,
each with the default action next (ends by SIGSEGV) and with a next
handler of the test's own that asks for no alternate stack, as the run
image's report does (it finds itself on one, with the fault's address
within 64 KB of the stack pointer, and ends the child with 3); and a host
thread with `HALO2_PORT_FAULT_STACK=0` and that handler next, where no
handler runs at all (SIGSEGV). test.py reads the standard error: six
lines, each whole with the thread's stack and its callers, two on the
main thread and four on the others. On both hosts the call returns 1 on
the main thread (on Windows the test has the start-up). Nine faults put
into scratch copies of the runtime (2026-12-16; each compiles without a
warning) each fail the Linux run: no stack for the main thread, none
from the runtime's thread start, no stack ends kept, no report line, no
unmapping at a thread's end, the switch not read, the forking thread's
slot not handed to the child, every fault with an address reported as
an overflow, and no faulting page below the stack. The test program ran
400 times (100 eight at once, 300 sixteen at once), every run passing
with its six lines.

`port/link.py`'s run image (lane 7's), checked with its own fault report
(`stand-ins.s` as its `standins_text` writes it, linked first with the
new `sse_fixup.c` and a function that calls itself with 1,000-byte
frames, outside the tree; nothing kept):

| Way | Before round 290 | Now |
| --- | --- | --- |
| Main thread, the fix-up on (the default) | status 139, no line | status 139: the runtime's line, then the report's signal and register lines; the report then faults reading the stack's words from the stack pointer up, which lies in the page the overflow found missing |
| A thread that called `port_host_fault_stack` (each the runtime starts) | status 139, no line | the same as the main thread |
| A thread that did not | status 139, no line | status 139, no line |
| `HALO2_PORT_SSE_FIXUP=0` | status 139, no line | status 139, no line: the report's own action asks for no alternate stack |
| A scratch copy of the report with its action asking for the alternate stack and its stack words begun at the next page when the stack pointer lies in the fault's page | | status 99 (the report's own), the whole report: 64 stack words and 64 frames, the fix-up on or off |

So the report itself needed those two changes, both in `port/link.py`
(lane 7's file, asked of it on 2026-12-16); lane 7's round 333 made
them.

**The whole game** (2026-12-17, round 292, once lane 7's round 333, which
made both changes, and round 290 were on main, both brought by port pull
request #2186): `port/link.py --compiler clang --run 20` linked the whole
game (1,828 game objects, 0 stand-ins) and ran it to its time limit, and
the same run image was then run by hand in a fresh folder with its main
thread's stack limited (`ulimit -s`; no game data, no switch set). At
32 KB the main thread overflowed early in its start-up, at an address
outside the image (a host library's code; the line before it was the
physics library loader's own), and the run ended with status
99: `port runtime: stack overflow on thread ... (the main thread): at
..., address ... 740 bytes below its bottom`, then the run image's
report whole, its signal and register lines and all 64 of its stack
words. At 40, 48, 56, 64, 128 and 256 KB it ran to its 40 s limit with
no overflow (the game with no data waits at its start).

**The other folders' threads** (2026-12-18). In round 292 a thread that
`port/link`, `graphics/`, `sound/` or `online/` started with the host's
own thread start had no alternate stack. Since lane 7's round 335 every
thread the port's own code starts in `port/link.py`'s Linux images gets
one through the link: `port/link/thread_start.c` takes each such start
(the linker's wrap of it) and calls `port_host_fault_stack` first on the
new thread, and the run's progress counts the threads started and those
given a stack. The exit thread of `time_limit.c` asks for one itself and
no longer blocks the four fault signals (a thread that blocks them gets
no handler at all). The graphics device's vertical blank thread and its
frame file writer also ask themselves (lane 4's round 363), which
covers a program linked without `port/link.py`. A second call on a
thread changes nothing. Since lane 7's round 336 the threads a host
library starts inside itself through the C library's thread start (the
graphics driver's, the sound server's client's) get one too: the image
defines that start's name, so a library's call comes to the same
beginning (66 of 66 with the Vulkan backend in its 60 s data run); and
since its round 337 that beginning lets the four fault signals in on
every thread it starts, as a thread that blocks a fault's signal gets no
handler at all (the host Vulkan device starts 65 of its 66 threads with
three of the four blocked: a bus error's, an illegal instruction's and
an arithmetic fault's). What is left without one: the threads the C
library starts for itself, past that name, which block every signal
(none in the port's runs), and a library that makes its threads without
the C library's thread start (none either; lane 7's census at the time
limit shows such a thread as one with no row). Checked in round 293 in the whole game with its data: a
scratch copy of the graphics folder's draw queue thread (never in the
tree) that calls itself without end stopped the run at once with
`port runtime: stack overflow on thread N (not the main thread)`, the
thread's 8,192 KB stack and the address 4 bytes below its bottom, and
the run image's report then named the function and 64 callers by the
frame pointer chain. Without the data the check shows nothing: that run
queues no draw, so the thread is never started.

## On Windows: the runtime's own names

41 calls the runtime gives the game (files, folders, searches,
`CloseHandle`, threads, mutexes, semaphores, waits, `Sleep`, the tick
count and the counter, times, the last error, `VirtualAlloc`,
`VirtualFree`, `GlobalMemoryStatus`) are also exported by Windows's
`kernel32.dll` under the same names, and 5 the online lane gives
(`WSAStartup`, `WSACleanup`, `WSAGetLastError`, `closesocket`,
`ioctlsocket`) by `ws2_32.dll`. Windows's versions behave otherwise: they
would open a real drive for `d:\`, need `FindClose` for a search, count
ticks from the machine's start, start the network. The game's objects
reference each as `_Name@N`, the same symbol a Windows SDK's import
library defines (its stub jumps through `__imp__Name@N`). How a Windows
build gets the port's own:

1. **Link order.** The runtime's objects (and the online lane's) go on the
   link line as objects, before any import library. A linker takes an
   import library's member only for a name still undefined; the runtime's
   object has defined `_Name@N` already, so kernel32's member for it is
   never loaded. (lld-link also reads objects in order: an import library
   placed before them, with a game object between, loads the member first,
   and the link stops with "duplicate symbol".)
2. **Nothing imports a namesake.** If any object in the program imports
   one (`__imp__Sleep@4`, the form a Windows header's declaration makes),
   the import library's member is loaded, its stub `_Sleep@4` clashes with
   the runtime's, and lld-link stops with "duplicate symbol: _Sleep@4". So a
   wrong binding cannot pass silently. The runtime itself reaches the host
   only through other names: `host_windows.h` gives its files the POSIX
   calls they use (`open`, `read`, `stat`, `opendir`, the pthread mutexes
   and conditions, `clock_gettime`, `nanosleep`) over the C library's
   underscore calls (`_read`, `_lseeki64`, `_wfindfirst64`,
   `_beginthread`) and Windows calls the game does not use
   (`SleepEx`, slim locks and condition variables,
   `NtQueryPerformanceCounter`, `VirtualAllocEx`, `VirtualFreeEx`,
   `GlobalMemoryStatusEx`, `TlsAlloc`, and for files the wide forms:
   `CreateFileW`, `DeleteFileW`, `MoveFileExW`, `CreateDirectoryW`,
   `GetFileAttributesExW`, `GetDiskFreeSpaceExW`; round 299, "What a
   Windows PC does and Wine does not show", below). Port code
   for Windows outside the runtime (graphics, sound, online backends) must
   follow the same rule, or call through `GetProcAddress`, as the host
   layer does for the thread id: the system's `GetCurrentThreadId` (a
   namesake) is looked up once by name in kernel32.dll, since it reads the
   id in user mode, where `GetThreadId` of the current thread (the
   fallback) asks the system, under Wine the Wine server (the host layer
   test's note: 35 to 65 us a call against 2.2 to 2.3 ns; the host layer
   asks at every mutex lock, unlock and condition wait).
3. **The platform layer never marks these `dllimport`.** A game object
   would then import the name itself.

The same source files serve both hosts: on Linux they include the POSIX
headers, on Windows (`_WIN32`) `host_windows.h`; only a few lines differ
(the debug text's stream, the thread id, the last error's per-thread
slot, the local time's offset, and memory.c's page calls, which go
through small helpers: a Windows reservation starts at a 64 KB boundary,
and committing inside it or decommitting back replaces Linux's
`MAP_FIXED` over the reservation). Only the compiler's own headers are
needed; no Windows header (they would clash with the platform layer's
console types).

Every runtime file but the Linux event-device backend builds for
Windows (`WINDOWS_RUNTIME` in test.py, which `port/probe.py
--windows-link` takes for the whole game's link): besides the files,
threads, timers and memory, `console.c` (settings, launching, saved
games, signatures; the floating-point states it saves around a callback
sit in a block per thread, in a thread slot on Windows, since a
thread-local variable needs the static part of Microsoft's C library),
`input.c`, `gamepad_script.c` and `gamepad_windows.c`, the input backend
on the host's own gamepads ("Gamepads on Windows" below): `XInitDevices`
starts the scripted gamepad when `HALO2_PORT_GAMEPAD_SCRIPT` is set, and
otherwise that backend. `host_windows.h` gives these files the C library's streams
(`FILE` only through a pointer), `fprintf`, `fputs` and `fputc` to the
standard error (written to the C library's handle 2, since a header's form
of `stderr` differs between C libraries), `strtok_r` and the few other C
calls they make. `stdout` is the C library's own stream, the one its
`printf` writes to, so what goes to either keeps its order; each C library
DLL gives that stream its own way, so the start-up's part for the DLL
returns it (`port_windows_c_library_stdout`: the second entry of
`__iob_func`'s table in `windows/start_msvcrt.c`, `__acrt_iob_func(1)` in
`windows/start_ucrtbase.c`), and a program that uses `stdout` links that
part, as every Windows program of the port does (round 276).

`python3 port/runtime/test.py --windows --wine`:

- builds those files (`clock_threads.c`, `errors.c`, `handles.c`,
  `files.c`, `paths.c`, `times.c`, `memory.c`, `console.c`, `input.c`,
  `gamepad_script.c`, `gamepad_windows.c`, `host_windows.c` and
  `sse_fixup.c`) for `i686-pc-windows-msvc` with float arithmetic in the SSE unit
  (`-msse2 -mfpmath=sse`, as on Linux; round 285) and no
  warnings, `namesakes_test.cpp` and `port/online/online_offline.cpp` as
  game objects for the msvc target;
- builds the port's Windows start-up (`windows/start.c` and each C
  library DLL's part, "The program's start on Windows" below; no
  warnings); every program here is linked with `start.c` and
  `msvcrt.dll`'s part;
- makes import libraries from the export lists of Wine's `msvcrt.dll`,
  `kernel32.dll`, `ntdll.dll`, `ws2_32.dll` and `winmm.dll`, with the 46
  names decorated as a Windows SDK's are (`_Sleep@4`), so the system
  libraries do offer every one, and the host calls the runtime and the
  start-up import decorated the same way;
- links (runtime first) and reads the map: each of the 46 must be defined
  by the port's object, and none imported;
- the guard: a host object that imports `Sleep` must stop the link;
- the control: a program without the runtime gets Windows's stub for
  `Sleep`, which the test's address check must see (under Wine);
- runs the test under Wine (`--wine`; only in a prefix that needs no
  update, as port/probe.py does), with `HALO2_PORT_ROOT` set to a fresh
  `Z:` folder under `build/port/runtime/windows/`;
- then builds the eleven other families' tests (`WINDOWS_MORE_TESTS`) the
  same way, with the game files the game-layer tests link (and the
  compiler layer's runtime for Windows), and runs each under Wine with a
  fresh root of its own; the last line counts the runtime's calls that
  pass every check there;
- builds the Windows gamepad backend's test and a stand-in for the
  system's gamepad library (the same source with
  `PORT_FAKE_GAMEPAD_LIBRARY`, linked as a DLL that exports the two
  calls and its four pads' state), and runs the test twelve times: with
  the stand-in, switched off, with a library name that does not exist,
  under a script, with the system's own library, with short presses between
  two reads and a slow library, and six times with a
  stand-in gamepad's motors running and the program ended by a way out
  that runs no exit-time function, or not before the motors' stop (a
  crash, the time limit, a stack overflow of the main thread and of a
  game thread, Ctrl+C typed twice, the console's closing);
- builds `windows/host_layer_test.c` over the stand-in headers and runs
  it, from a folder whose name has a space and Cyrillic letters, with its
  drives under it; and once more over a Windows as strict as its
  documents (`windows/strict_system.c`, round 299), which the memory
  test's run without addresses above 2 GB uses too;
- builds the start-up's own test, `windows/start_test.c`, links it with
  the start-up for `msvcrt.dll` and for `ucrtbase.dll`, and again with
  its `main` under the plain symbol `main`, and runs each of the four
  programs in each of its modes (`WINDOWS_START_RUNS`).

The families' tests run four at a time, and so do the start-up's four
programs, each with two of its runs at a time (round 299: at a load of 180
the whole of it took 5 min 9 s one after another and 2 min 5 s so, both
DLLs' and the Linux tests side by side each time). Since round 300 those
two parts and the host layer's two programs also run beside each other:
59 s, where one after another took 118 s, both at a load of about 160 on
32 processors with the same three suites side by side. A family's own runs
stay one after another. The report keeps its order.

Three things the harness does for Wine's sake. Every test runs with
`HALO2_PORT_GAMEPADS=0` unless it is the gamepad test, so no test loads
the system's gamepad library by accident. A test's output goes to files
and the harness waits for the test's process alone: the background
services Wine starts when the system's gamepad library is first loaded
inherit an output pipe and would hold it open long after the test has
ended. And the start-up flushes the C library's streams before it
calls `exit`: under Wine a process that ends while one of its threads is
in its last steps can end with status 0 before the C library has written
what it buffered (the clock and threads test lost its whole output that
way in about one run in six, with every check passed). For the same
reason a test should not end while a thread it started is in its first
or last steps: the gamepad test's script run used to end a few
milliseconds after the script's thread began, and once in about fifty
runs the process ended with the status of a crash after its last line;
its script now has a press the test waits for and a step long after the
test, so the thread is asleep when the program ends (the cause is read
from the timing, not shown by a trace). The run with the system's own
library leaves those Wine services running in the prefix; the harness
never stops a Wine process.

The test checks, for each of the 46, that the address the game's
declaration resolves to is inside the program's image and is not an
import stub (`FF 25`), and the console's behaviour where Windows's
differs (console paths under `HALO2_PORT_ROOT`, a search closed by
`CloseHandle`, ticks from the runtime's start, the counter at 1 GHz, the
offline socket start-up): 102 checks, which pass on Linux (where the
address check reads the ELF image's range) and under Wine (2026-12-12).
With the ten other families, the gamepad backend's runs (seven then;
nine since 2026-12-16, "The motors on the ways out"; eleven since
round 287's two stack overflow runs, "A stack overflow"; twelve with the
short presses between two reads) and the
host layer's test, 13 Windows programs make 582 checks in 20 runs (580
before the game's shape was read through both types, 2026-12-15; 522
in 18 before the fix-up of aligned SSE moves and its test's two runs,
2026-12-15; 518 before the four of the memory call for host code; 503
before round 268's two runs of the motor stop on the start-up's ways out
and five checks of one file through two handles, 2026-12-14; 496 before
round 267's six checks of the run-time library
calls and its check that the motors stay stopped), all of
which pass under Wine, and every one of the 76 calls the runtime exports
passes all its checks there, as do the twin calls (2026-12-13). With the
start-up's test (4 programs, 68 runs, all as they must be) that is 17
programs and 88 runs. A run whose checks all pass but which ends with the
wrong status, or before its last line ("done ok"), is a failure with a
line of its own, and the summary line counts the wrong runs ("88 runs, 2
of them wrong"): a check a run never reached lowers the number of checks
rather than the number passing (2026-12-14). `--windows-library
ucrtbase` runs the same programs linked against `ucrtbase.dll` (with
the compiler layer's runtime in each, as in the game's image: the host
layer's `snprintf` is made over
`_vsnprintf`, which that DLL does not export), in
`build/port/runtime/windows-ucrtbase`: 582 of 582 checks pass there too
(2026-12-15). Round 299's count: 18 Windows programs, 1,021 checks in 156
runs with each DLL. Round 300's: 19 programs, 1,170 checks in 157 runs
(lane 8's `host_review_test.cpp` 73 of them, this round's own 76). Round
350's (lane 8): 19 programs, 1,189 checks in 157 runs. The
runtime's Windows objects and the start-up
import 73 host calls (70 before round 300's three, for a slim lock that is
shared and for the system's own status of a failed call; 58 before round
299's twelve: the wide file calls'
and the system's rules for the program; 56 before round 298's two for a
file's write time;
54 at round 287's end, 49 before its five for a stack overflow:
the stack guarantee, the memory query and protection change, the thread
start and the process end, "A stack overflow"; 42 on 2026-12-15, the
fix-up's three among them), none of them a game name.

### The program's start on Windows

A Windows program normally starts in the static part of Microsoft's C
library, which prepares the C library DLL, runs the static constructors
and calls `main`. A Linux host does not have that library, and the port
need not depend on it: `windows/start.c` is the port's own start, the
image's entry point (`/ENTRY:port_windows_start`), so a Windows build
needs only the C library DLL and the system DLLs, each through an import
library, which can be made from the DLL's export list (as test.py and
`port/probe.py --windows-link` make them). Plain C with only the
compiler's own headers; every Windows call in it is one whose name the
game does not use. It replaces the start-ups `port/probe.py` used to
generate for its Windows images (2026-12-13), and both test.py and the
probe link every Windows program with it. In order it:

1. sets a crash filter: an exception nothing handles writes its code,
   address, the address an access violation read, wrote or ran (round 299:
   "running", for a call into memory that holds no code), and the
   image's callers found on the stack (and, on a line of its own, the
   block of written code the address is in, if it is in one: "Memory for
   instructions written at run time", above), then ends the program with
   status 3 (rather than a debugger or the system's error window). The
   stack is read only inside the faulting thread's own bounds (from its
   thread information block): the probe's old start-up read 16 KB above
   the stack pointer whatever the stack, and a crash on a thread with a
   shallow stack then faulted again inside the filter, so the program
   ended with the access violation's code and no report (measured under
   Wine). The callers (round 278, lane 6's round 328 request) are the
   words from the stack pointer up to the stack's top that point into
   the image's executable sections just after a call instruction (`e8`
   and an offset, or `ff /2` with a register or any memory operand), at
   most 12, as the Linux report names twelve; before, the first 8 words
   in the first 4,096 that pointed anywhere into the image were named,
   most of them data or function addresses, so the report named one
   caller where the Linux one named twelve, and a frame of the game's
   larger than 16 KB hid the rest. Before it ends the program it stops
   the gamepads' motors ("The motors on the ways out", below) and, since
   round 293, writes where every thread is ("The threads at a crash",
   below). Then it
   keeps room at the bottom of the main thread's stack for a stack
   overflow's report ("A stack overflow", below);
2. asks for the system timer's 1 ms period (`winmm.dll`'s
   `timeBeginPeriod`). The runtime's sleeps are Windows sleeps, which
   otherwise end only on the timer's default period, about 15.6 ms: the
   graphics device's sleep to the next 60 Hz frame (16.7 ms) would take
   two periods, 31 ms. Not measured: under Wine a sleep is the Linux
   host's, whatever the period. Since round 299 it also tells the system to
   keep that period while the program's window is hidden or covered, which
   Windows 11 otherwise does not (`SetProcessInformation`, the program's
   power throttling; an older Windows refuses the call and has no such
   rule), and asks for no window when a drive is not ready
   (`SetErrorMode`): the call that met it fails instead;
3. has the C library DLL make the program's arguments and environment,
   through the DLL's own part (below);
4. sets a handler for the console's events, so that Ctrl+C ends the
   program through `exit` (below);
5. runs the C++ initializers clang lists in the `.CRT$XC` sections
   (constructors with a priority first, in order, then the rest), between
   two markers of its own;
6. calls `main(argc, argv, environment)`: the C function `main` (symbol
   `_main`), or, when the image has none, a `main` under the plain symbol
   `main`, the form `port/link/start.cpp` gives its own so that ELF builds
   of every target find it (a linker alternate name in the object);
7. writes the C library's buffered streams and calls `exit` with
   `main`'s result.

**The manifest** (round 299). Windows reads a few settings of a program
from a text inside its image, before the first instruction. `start.c`
carries that text as a resource made by hand in its assembler lines, so a
build needs no resource compiler, and every image linked with `start.c`
has it. It says three things:

- the plain calls' code page is UTF-8 (Windows 10 version 1903 and
  later). The port keeps paths, settings and arguments as bytes. In the
  system's own code page a folder with a letter from another alphabet,
  such as a user's own folder, reaches the program with `?` in the
  letter's place, and nothing in it can be opened;
- paths longer than 260 characters are taken where the system's owner has
  switched them on. The host layer needs no such leave for its own calls
  (below); a library's calls do;
- the program runs with its caller's rights. Without that line Windows
  treats a 32-bit program as one from before such rules: what it writes
  under a protected folder goes to a hidden copy elsewhere, unsaid, and a
  program file named like an installer asks for the administrator's
  rights.

An image has one manifest. `lld-link` takes the resources of one object,
so a program icon, or the window's setting for screens of a high density,
has to go into the same lines and not into a second object or `.res` file
(from the linker's documented behaviour; not tried here).

**Started by itself** (round 306). A player's folder
(`port/window/demo.py --windows-folder`) holds the game's program and
`play.cmd`, which starts it with the settings that name the player's files
and open the window. Double-clicked instead, the program would run with no
window and none of the game's files, behind a text window that says
nothing. So a program whose file name begins with `image-`, started with
none of the settings `play.cmd` always makes (`HALO2_PORT_DRIVE_D`,
`HALO2_PORT_ROOT`, `HALO2_PORT_WINDOW`), says that `play.cmd` starts it and
ends with status 2 before anything of it has run, in two cases:

- `play.cmd` is beside it;
- the text window is the program's alone, as after a double click. That
  also holds inside a ZIP file, from which Windows takes the one file that
  was clicked, so the words then say to unpack the whole file first.

A text window that is the program's alone would close with the words
unread, so it waits for Enter. With another name or one of the settings a
program starts as ever, so no run of the link or of a test is touched.
Nine runs of the start-up's test check it, by copies of its program with
the names and files each case needs; for a double click the program gets a
terminal of its own, and Enter is typed there.

**`exit` and `on_exit`.** glibc's `on_exit` registers an exit-time function
that gets the status `exit` was called with; `port/link/start.cpp` ends
a run with it (at once, with that status, so the game's static
destructors, registered earlier, never run). The Windows C libraries have
no `on_exit`, and their `atexit` functions get no status; the probe's
old start-up called the function with 0 whatever the status was. So
`start.c` defines `exit` itself: it keeps the status, runs the C
library's exit-time functions and writes its streams (`_cexit`, what the
DLL's own `exit` does before it ends the process), and ends the process
with the status. Every object calls `exit` by its plain name and the
linker takes this definition, an object, before any import library. The
rule that follows: nothing may import the DLL's `exit` (`__imp__exit`),
or its import library member is loaded and defines `exit` a second time.
`on_exit` takes one of four places, each a function registered with the C
library's `atexit`, so it runs in its turn among the `atexit` functions,
as on Linux; a fifth registration, or a null function, is refused (-1).
One thread ends the program: a thread that calls `exit` while another is
already in it waits there until the process ends. Without that, the
second call's status replaced the first's while the first one's
exit-time functions were still running (an `on_exit` function then got
the wrong status), and the C library hands the second caller an empty
list, so it could end the process under the first. An exit-time function
that calls `exit` itself does not wait for itself.

**The motors on the ways out** (2026-12-14). The runtime stops the
gamepads' motors at `exit` (an exit-time function, "Gamepads"), and a
host may leave a gamepad's motors running after the program that started
them has ended. The crash report runs no exit-time function, and the
time limit's (`HALO2_PORT_WINDOWS_SECONDS`, below; through `exit` since
round 278) may not finish. Each stops the motors itself first, through
the Windows gamepad backend's `port_windows_gamepads_motors_off`
(`host_input.h`): a zero speed to each of the library's gamepads whose
last speeds sent were not zero, with no lock taken, since the thread that
crashed may hold one. `start.c` names it weakly, so an image without the
backend (the start-up's own test) links and has nothing to stop; after a
stack overflow the crash filter's own thread stops them ("A stack
overflow", below; until round 287 the report said it only wrote its
line there, which under Wine it never did). The gamepad test's
two runs for it ("Gamepads on Windows") set a stand-in gamepad's motors
going and end the program by a crash and by the time limit: the stand-in
library hears the zero speeds before the program ends; with either stop
left out of a scratch copy of `start.c`, or the backend's stop sending
nothing, that run fails (2026-12-14). Since 2026-12-16 the console's
handler stops them the same way on a second event (a second Ctrl+C, which
the system's default then ends with no exit-time function) and before its
`exit` after the console's closing, a log-off or a shutdown (which the
system ends a few seconds after the event, whatever the exit-time
functions are doing). Two more runs of the gamepad test check it, each
with an exit-time function of the test's own that runs before the
runtime's stop at exit: Ctrl+C typed twice while that function never
finishes (the library must hear the zero speeds after it has begun, so
from the second press), and the console's closing through the system's
own routine for the event (the zero speeds before it begins). Each fails
with its stop left out of a scratch copy of `start.c`. On Linux the ways
out with no exit-time function are `port/link.py`'s (its stand-ins and
fault report), and the Linux gamepad backend sends no speeds yet.

**A stack overflow** (2026-12-16, round 287). Under Wine a stack
overflow ended a program before the crash filter had written a word:
Wine commits a thread's whole stack, with one guard page just above its
last page, and raises the overflow only when the stack reaches that
guard page; the exception's own frames (3,144 bytes from the faulting
stack pointer down to the filter, measured) then ran into the last
page, and Wine ended the thread there and then, no handler run (status
1 for a program with one thread). The system's stack guarantee
(`SetThreadStackGuarantee`, the room Windows keeps for an overflow's
handling) changed nothing there by itself (8, 16 and 64 KB tried: the
same end). So each thread keeps room at its stack's bottom, 16 KB
(`PORT_STACK_ROOM`; Wine's frames and the filter's own calls took 3,348
bytes): `port_windows_stack_room` (`windows/start.c`) asks for the
guarantee and, when the room's top is committed memory already (Wine's
stacks; on Windows a stack is committed as it grows, and the guarantee
does it alone), makes that page a guard page, so the overflow comes
when the stack reaches it, with the room below. The start-up keeps the
main thread's before `main`, and `host_windows.c` each thread's the
runtime starts, the game's threads among them (its name is weak there:
a library built with the host layer alone keeps none). A stack under
256 KB is left as it is; the game's threads get 1 MB
(`PORT_THREAD_MINIMUM_STACK`), the main thread the image's 8 MB, and
each can use 16 KB less. After an overflow the filter, on the faulting
thread, starts a fresh thread with a 64 KB stack of its own
(`ntdll.dll`'s thread start, which takes no lock of the C library's or
the heap's: the faulting thread may hold one) to write the line, stop
the motors and end the program with status 3, and waits for it. Should
it not start, or not end the program in 5 s (a lock the faulting thread
holds: the loader's, taken at a thread's start, or one of the gamepad
library's), the faulting thread says so, writes the line itself if the
fresh one had not, stops the motors in the room left and ends the
process through `ntdll.dll`'s process end, which runs no DLL's code.
Every call is one whose name the game does not use. The start-up test's
"overflow" run (the main thread: one crash line, the exception
0xc00000fd's with its twelve callers, status 3) and the gamepad test's
two (the main thread and a game thread: "Gamepads on Windows") check it;
each of five faults put into a scratch copy is caught (with
`msvcrt.dll`): no room at all (the room checks of the main thread and of
a game thread, and the start-up's traced calls), the guarantee with no
guard page (the guard page checks and the trace), no room on the
runtime's threads (the game thread's two room checks), no fresh thread
(the check of the stop's thread, and the report, which the fallback's
line makes two lines in the gamepad test and the start-up test), and a
fresh thread that never stops the motors (the same, after the wait).
With no room the overflow runs themselves passed: where Wine's guard
page is first reached depends on the frames, and these tests' frames
leave Wine its 3,348 bytes; a frame of 1,500 bytes did not (measured),
so the room is checked directly.

**Ctrl+C and the console's other events** (2026-12-13). By the system's
default a console program ends at once on Ctrl+C, Ctrl+Break, the closing
of its console window, a log-off or a shutdown, with status 0xC000013A
and without any exit-time function: the gamepads' motors would be left
running (the runtime stops them at `exit`), and nothing else the port
does on its way out would happen. The start-up sets a handler
(`SetConsoleCtrlHandler`, a name the game does not use) that writes one
line to the standard error (`port windows: Ctrl+C; the program ends
through exit`, or the other event's name) and ends the program through
`exit`, with the same status the default gives, so a caller that reads
the status sees what it would have seen. `on_exit` functions get that
status (as a signed number, -1073741510).

The system calls a handler on a thread it makes for the event, and holds
the next event back until the handler has returned. So:

- for Ctrl+C and Ctrl+Break the handler starts a thread of the program's
  own that calls `exit`, and returns at once ("handled"). A second press
  then reaches the handler again, which leaves it to the system's
  default: the process ends there and then. That is the way out when an
  exit-time function never finishes; since the process then ends with no
  exit-time function, the handler first stops the gamepads' motors
  itself (since 2026-12-16, "The motors on the ways out" above);
- for the other three events the system ends the process as soon as the
  handler returns, and after a few seconds whatever the handler does, so
  `exit` runs on the event's own thread, and the exit-time functions have
  those seconds; the handler stops the motors before it calls `exit`
  (since 2026-12-16), so a slow exit-time function cannot leave them
  running;
- if `exit` is already running on another thread (the game ended by
  itself a moment before), the handler's `exit` waits for it, as above,
  and the first status stands.

The game's threads keep running while the exit-time functions run on
another thread, as they do when one of the game's own threads calls
`exit`; the runtime's stop of the motors is made final for that reason
("Gamepads", below).

**Each C library DLL's part.** `windows/start_msvcrt.c` for `msvcrt.dll`:
the program marked a console program (`__set_app_type`), so the DLL
writes its own error messages to the standard error, not a window, and
the arguments made with `__getmainargs`, as Microsoft's start-up for that
DLL does (the DLL fills in its argument list only when asked; Wine's
fills it in as it loads). `windows/start_ucrtbase.c` for `ucrtbase.dll`:
the same with that DLL's calls (`_set_app_type`,
`_configure_narrow_argv`, `_initialize_narrow_environment`), `abort`
made to end the program with status 3 as `msvcrt.dll`'s does
(`_set_abort_behavior`; the DLL's default reports a fault to the system,
which can show its error window), and the five C calls the game makes by
name that this DLL does not export (`atexit`, `printf`, `fscanf`,
`sprintf`, `vsprintf`), each over the call the DLL exports for it; a
build with Microsoft's own library files takes them from its static part
and its out-of-line print and scan library instead.

**A timed run.** With `HALO2_PORT_WINDOWS_SECONDS` set to a number of
seconds the start-up says on the standard error when it calls `main`, and
a thread of its own ends the program with status 5 after that many
seconds, saying so, and stops the gamepads' motors first (above). The
probe's Wine runs use it (it never stops a Wine process; the program
ends itself). Since round 278:

- **through `exit`** (lane 7's round 319 request): the thread calls
  `exit(5)`, as the Ctrl+C thread ends through `exit` and as a Linux
  timed run now ends (`port/link/time_limit.c`), so the exit-time
  functions run (the sound output drains and closes, the runtime's motor
  stop runs). A second thread it starts first ends the process with 5
  after 5 s should they not finish (`port windows: the exit-time
  functions did not finish in 5 s; the process ends at once`);
- **where the main thread is**: the line `port windows: still running
  after N s; the program ends itself through exit` is followed by `port
  windows: the main thread at ADDRESS (image base ...); stack: CALLERS`,
  read while the main thread is held still for a moment (suspended; only
  memory is read then, since it may hold any lock) and found as the crash
  report finds callers (lane 6's round 328 request: a time limit could not
  say where the game was);
- **where every thread is** (round 284, lane 7's round 327 request: the
  Linux run reads its threads' places from `/proc` at its limit, and a
  Wine process is never stopped from outside): after the main thread's
  line, `port windows: the threads at the time limit: N (the time limit's
  own two left out), each held still in turn; up to W stack words each,
  from the stack pointer up`, then a line a thread in the crash report's
  form, `port windows: thread ID at EIP (image base ...); stack pointer
  ESP, top TOP; stack words: WORD ...` (` (the main thread)` after the
  main thread's id), then `port windows: the threads' places end (lines
  written: N)`. The threads are the system's snapshot of the process's
  (made before any thread is held, since making it takes the heap's lock),
  so Wine's own threads in the process are among them. Each is held still
  (suspended) while its registers and the words from its stack pointer up
  to its stack's top are read, memory reads only, and let go before its
  line is made and written; its stack's bounds come from its thread
  information block, and no word is read unless the stack pointer is
  inside them. W is `HALO2_PORT_WINDOWS_STACK_WORDS` (256 unless set, at
  most 4,096; `0` for the pointers alone). A thread that has ended since
  the snapshot, or whose registers cannot be read, has a line that says
  so. The time limit's two threads (its own and the fallback's) are left
  out. The fallback's thread now starts before the places are read, and
  ends the process at once with 5 should they not be done in 10 s (`port
  windows: the threads' places were not done in 10 s; the process ends at
  once`); its 5 s for the exit-time functions count from the end of the
  places, as before. The words are raw, as the Linux snapshot's bytes are:
  port/link.py can name each one by the image's map and keep those just
  after a call (`follows_call`), as its Linux report does;
  `port/probe.py`'s Windows run says how many were read, how many are in
  the image's code and where the main thread is;
- **main waits until the thread runs** (lane 11's round 249 request): the
  thread was started just before the constructors, and a program that
  ended while it was still starting was killed by Wine with signal 11 (73
  and 98 of 1,200 short runs in lane 11's measurement). The start-up now
  waits (2 s at most, in 1 ms sleeps) until the thread has begun.
  Measured with a program whose `main` returns at once and a 30 s limit,
  600 runs with each start-up, interleaved, 16 at a time under Wine on a
  host at a load near 99: the old start-up was killed by signal 11
  (status 139) in 34, the new one in none (all 600 ended with `main`'s
  status);
- **a signal 9 at the limit is Wine's** (round 292, lane 6's round 338
  question): one of 67 timed whole-game runs under Wine in lane 6's rounds
  328 to 338 (unoptimised, `msvcrt`, 2,400 s) ended with signal 9 in place
  of status 5, after every time-limit line up to `the threads' places
  end`. Every way out of the runtime at the limit gives 5: the watchdog's
  `exit(5)`, or the fallback's `ExitProcess(5)` 5 s later, whose line was
  not written; a Windows program has no call that ends its own process
  with a host signal; and `wine` runs the program in its own process (the
  shell script `exec`s the loader), so the status the harness got was the
  program's. Neither the harness nor the host's memory killers sent it:
  the run harness (`port/winplay/run.py`) signals a run only 180 s after
  its limit, a terminate first, and its report said it had not; the host's
  kernel log and its memory-pressure service logged no kill in that hour.
  The sender left that does so by design is Wine's server, which ends with
  signal 9 a process whose threads it counts as ended when the host
  process is still there about a second later (from Wine's design, not
  checked here: this host has no Wine source). The harness's watch could
  still read the process's memory 0.26 s after it saw the last line and
  could not 0.79 s after it; in the batch's other three runs the memory
  was gone at the first read after the last line (0.01 to 0.54 s). So the
  exit at the limit is the runtime's (`exit(5)`: the exit-time functions,
  then `ExitProcess(5)`, which ends the fallback's thread with the others,
  so the fallback covers the exit-time functions alone) and its end was
  Wine's. The runtime is unchanged for it.

**The threads at a crash** (2026-12-18, round 293; lane 7's round 334
request). After the crash line the report now gives every thread's place,
in the lines of the time limit's list, so `port/link.py` reads both the
same way:

```
port windows: crash: exception 0xc0000005 at ADDRESS (image base ...); writing 0x00000010; stack: CALLERS
port windows: the threads at the crash: N (the thread that crashed first, as the exception left it; the report's own thread left out), each other held still in turn; up to W stack words each, from the stack pointer up
port windows: thread ID (the main thread) at EIP (image base ...); stack pointer ESP, top TOP; stack words: WORD ...
port windows: thread ID at EIP ...
port windows: the threads' places end (lines written: N)
```

- **The thread that crashed comes first**, with the registers the
  exception left: its instruction pointer is the crash line's address,
  and its words are those from the fault's stack pointer up (the
  exception's own frames lie below them). It is not held still: it
  waits in the filter. The others follow as at the time limit, each
  held still for the moment its registers and words are read. W is
  `HALO2_PORT_WINDOWS_STACK_WORDS`, which the start-up now reads in
  every run, not only a timed one.
- **A thread of the report's own writes the list** and then ends the
  program (status 3), while the thread that crashed waits for it. The
  system's list of threads takes the heap's lock, which the thread that
  crashed may hold, or a thread that will never run again; so the
  thread that crashed never asks for it itself. The report's thread is
  started through `ntdll.dll`'s thread start, as after a stack overflow,
  with 256 KB of stack (the DLLs' last calls run on it at the end).
- **Its time is limited.** Should the list not be done in 10 s the
  thread that crashed writes `port windows: the threads' places were not
  done in 10 s; the process ends at once` and ends the process through
  the system's call that runs no DLL's code (status 3). The crash line
  is written before any of this, by the thread that crashed, so it is
  never lost to a lock. Should no thread start, `port windows: the
  threads' places: no thread could be started to write them`, and the
  program ends as it did before.
- **The motors** are stopped before the list (by the thread that
  crashed) and again after it (a game thread may have set them going
  meanwhile).
- **After a stack overflow** the same thread that writes the line (the
  faulting thread has no room) writes the list after it; the thread that
  overflowed waits 5 s more for it.
- **One list a run.** A crash after the time limit's list has begun (an
  exit-time function's, say) writes its line alone, and the time
  limit's thread, waking while a crash's report is being written, says
  nothing and leaves the end to it. A second thread that crashes
  meanwhile writes its line and waits. A fault in the report itself, on
  the thread that crashed first, ends the process at once with a line
  that says so.
- **What it costs.** A crash's end takes a few milliseconds more a
  thread. With the image's thread-local directory (below) a thread's
  start needs the heap's lock too, so when the thread that crashed
  holds that lock the report's thread cannot even start, and the run
  ends 10 s later with the crash line and the line above (the test's
  `crash-locked` run).

**Thread-local variables** (2026-12-18, round 293). A Windows image
whose code has a variable each thread keeps its own copy of (`__thread`)
needs four names the static part of Microsoft's C library defines: the
image's thread-local directory, the first and last bytes of the
variables' initial values, the index the system gives the image, and the
place of the threads' blocks in the thread information block. The
start-up had none of them, and the runtime's own files kept such values
in a thread slot on Windows for that reason (`errors.c`, `console.c`).
Lane 2's round 248 then used `__thread` in two graphics files (a queued
draw's fog colour, a drawing thread's first band), which every Windows
image links: the whole game's Windows link at round 293's start named
`__tls_index` and `__tls_array` as missing, and the probe's run image
got a stand-in function for each, so the first use of such a variable
would have read through a wrong address (not seen in a run: with no game
data no draw is queued). `start.c` now defines all four
(`_tls_used`, `_tls_start` and `_tls_end` around the compiler's `.tls$`
section, `_tls_index`, and `_tls_array` as the number 0x2c), with a
list of thread-local callbacks between two markers (empty until round
295, which put the threads' own one in it, below), so a port
file may use `__thread` on Windows as on Linux and the system makes
each thread's block at its start, however the thread was started. The
linker finds the directory by its name and puts it in the image's
header (16 bytes of `.CRT` and a `.tls` section more). The test: a
variable with an initial value and one without, on the main thread and
on a second thread, each thread its own copy. Since round 294 that
second thread waits for the program's end instead of returning: `main`
exits a few lines later, and under Wine a process that exits while one
of its threads is still ending can lose its exit status. On a busy host
(two whole-game runs beside it) 21 of 2,520 runs of the test's first
mode ended with status 0 in place of `main`'s 7 (16 of 1,320 under
Wine's trace of calls, 5 of 1,200 without), every check of the run
passing, and one of them failed a run of test.py; with the thread kept
waiting, 0 of 2,400. It is the race "A timed run" describes, at a
thread's end instead of its start: a test that starts a thread and
exits soon after must keep that thread waiting, or wait until it is
gone. The runtime's thread
slots stay as they are. The whole game as a Windows program, the kept
units in place, before and after (60 s under Wine, headless, no game
data): 2 names missing and 2 stand-ins before, none of either after
with each DLL; all three runs went to the time limit with 6 threads
listed, and frame 1,000 was the same file byte for byte in the three.

**The threads on request** (2026-12-18, round 293; lane 7's round 335
request, low priority there: a Windows run's samples could read no
thread's place, since nothing stops a Wine process from outside). With
`HALO2_PORT_WINDOWS_PLACES_FILE` set to a file's path, a thread of the
start-up's own (started before the constructors, as the time limit's)
looks for that file every 50 ms. When the file is there it writes every
thread's place but its own, in the time limit's lines, under `port
windows: the threads at request N: M (the requests' own thread left
out), each held still in turn; up to W stack words each, from the stack
pointer up`, N counting the requests from 1, and then removes the file.
So whoever made the file has the whole answer on the program's standard
error once the file is gone: make the file, wait until it is gone, read
from the line of request N to its `the threads' places end` line. The
path is a Windows path (under Wine `Z:` and the host's path). The
lists never mix: each is written under one lock, which the time limit's
and a crash's wait for (2 s at most), and no request is answered once
either has begun. The requests' thread is one more thread in those two
lists. Should the file still be there after its removal, `port windows:
the threads on request: the request's file could not be removed; no
more requests are answered`. A game thread is held still only for the
read of its registers and stack words, with no lock taken meanwhile, as
at the time limit; the game goes on after each list. A reader of the
run's output must take each list by the line before it, since a
request's thread lines have the time limit's form: `port/probe.py`'s
Windows run reads the one list under the time limit's or the crash's
line and counts the lists written on request; `port/link.py`'s reader
takes every thread line in the output as the time limit's, so a run
read by it should not set the switch until it reads by that line (asked
of lane 7, round 293).

**The threads as they start** (round 295, lane 6's round 341 request).
Lane 6's runs ended twice with the host's signal 11 in the host C
library, on a thread whose stack the host's record gives but whose owner
it does not: the program's, or a host library's. The system calls an
image's thread-local callbacks on each thread as it begins (the main
thread before the entry point) and as it ends, before any of the
thread's own code and however the thread was made, so `start.c` has one
(`port_thread_seen`, in `.CRT$XLB`, between the list's two markers): it
keeps each thread's id and its stack's range from the thread's own
information block (the lowest address reserved for its stack at 0xe0c,
its top at 4), without a lock and without a call. With
`HALO2_PORT_WINDOWS_NEW_THREADS=1` the start-up writes a line for each
on the standard error, `port windows: new thread 0x0000091c (the main
thread); stack 0x00430000 to 0x00530000`, and `port windows: ended
thread 0x00001a88` at a thread's end: the threads seen before the entry
point reads the setting (right after the C library's start) when it
reads it, every later one as it begins, the start-up's own among them.
Each line is written once: the thread writes its own once the setting
is read, the entry point those it finds kept before, and one of the two
always sees the other's mark. A fault's stack pointer inside the range
of a thread that has not ended is the program's thread; one in no range
is a host library's or Wine's own (a program thread running host code
inside Wine uses Wine's separate stack for it, which these lines do not
give). The size does not tell them apart: the game's image is linked
with an 8 MB stack (`port/link.py`'s `/STACK`), as a host library's
thread has by default. Unset, nothing is written and the callback calls
nothing. The lines begin with neither `port windows: thread` nor `port
windows: the threads`, so the readers of the threads' places do not
take them for places.

The answer to lane 6's question that came with it: the start-up reads
another thread's registers only in `port_main_thread_place` (the main
thread, at the time limit) and `port_thread_place` (each thread, from
`port_threads_places`: at the time limit, a crash or a request), holding
the thread still meanwhile; nothing in the runtime sets another thread's
registers, ends one, queues work on one or signals one. Under Wine each
hold is itself a host signal Wine sends to that thread and takes in its
own handler (so a run whose samples ask for the places once a second
sends one to every program thread each second), and the SSE fix-up's
handler changes the faulting thread's own instruction pointer and one
vector register in its own exception.

**A fault on a host library's own thread under Wine** (lane 6's round
342, its note). The host's graphics driver makes threads of its own in
the program's process (with the Vulkan backend, 65 on this machine of 32
processors, each on an 8 MB stack the host gave it, with every signal
blocked but a fault's). They are not in the system's thread list the
places read. A fault on one of them never
reaches the start-up's crash report: Wine's fault handler, the whole
process's, runs on that thread, finds no thread block of Wine's there,
loads both segment registers as 0 and faults again at its first read
through one, and the host ends the process by signal 11 with no line,
neither the start-up's nor Wine's (lane 6 sent a fault's signal to two
of the driver's threads in its own runs and got that end each time; sent
to a thread Wine made, the same signal gave Wine's lines and the crash
report's status 3). So a Windows run under Wine that ends by the host's
signal 11 with no crash line had its fault on such a thread, and what
faulted first is not in any record; `port/winplay/README.md` ("What an
end by signal 11 with no crash line is") has the measurement. The
start-up can do nothing there: the handler that runs is Wine's, and the
thread is not the program's. With the software backend the process has
no such thread.

**The link.** `/ENTRY:port_windows_start /SUBSYSTEM:CONSOLE
/NODEFAULTLIB`, the objects (the port's own first, `start.c` and the
DLL's part among them), then the C library DLL's import library, then
`kernel32`, `ntdll`, `winmm` and `ws2_32`'s, decorated as above. The
whole game's flags are `port/probe.py`'s `WINDOWS_LINK_FLAGS` (since
2026-12-14; `port/link.py`'s Windows mode reads them there), with
`/ENTRY:` and the entry point's name from `WINDOWS_ENTRY`.

**Its test.** `windows/start_test.c` (test.py `--windows --wine`) is
linked with the start-up for each DLL, and once more with `main` under
the plain symbol, and run in eight modes, with two arguments ("first"
and "two words") and a variable of its own: the constructors ran before
`main` in their priority order and the first already saw the
environment; `main` got the arguments, whole, and the environment;
`exit(7)` runs the `atexit` function registered after `on_exit`, then the
`on_exit` function with 7 and its data, then the one registered before,
and ends with 7; a return of 9 from `main` reaches the `on_exit`
function and the status; an `on_exit` function that ends the process
the way `port/link/start.cpp` does keeps the earlier `atexit` function
from running and ends with the status; four places taken, the fifth
refused, all four run in reverse; a crash (the filter's line, status 3),
and a crash on a thread of its own, whose stack ends just above it (the
same; the old scan ended that one with the access violation's code);
`abort` (status 3); the timed run (status 5 after 1 s; since round 278
its exit-time functions run on another thread, `on_exit` gets 5, and the
main thread's place is named with at least two callers; since round 279
the time limit's thread calls `exit` only once the fallback's thread
runs: on a busy host 4 of 120 timed runs had ended with Wine's signal 11,
the process ending while that thread was still starting, and 0 of 160
did with the wait), a timed run
whose exit-time function never finishes (the fallback's line and 5, the
function's last line never written), a timed run whose `main` returns at
once (`main`'s status, nothing said about the limit), a crash four calls
below `main` with 20 KB of variables in each call (the five callers above
it named, further up the stack than the old scan reached), and the
program's own interrupt (`port_host_interrupt` twice: the exit-time
functions on another thread, 0xc000013a, the interrupt's line once), and
since round 284 two timed runs with a thread of the test's waiting with
the word 0x7e57c0de on its stack: `timed-threads` (every thread's line
in its form, the count before them, the lines and the count after them
the same, the main thread listed once with its words, a line that holds
the word, none with more than 256 words) and `timed-words`
(`HALO2_PORT_WINDOWS_STACK_WORDS=3`: the main thread's line gives exactly
3 words, no line more).
Round 293 added the checks of the thread-local variables to the first
mode (four: an initial value and a zero on the main thread, the same on
a second thread, the main thread's copies kept, the two copies at two
addresses), the list of threads to every crash mode, and six modes:

- `crash-threads`: the main thread's crash with the test's marked thread
  waiting. test.py checks one crash line before one line of the list's
  own; the first thread's line is the main thread's, at the crash line's
  address, with stack words; the count before the lines, the lines and
  the count after them agree; every line is in its form; the main thread
  is listed once; a line holds the marked thread's word. The same checks
  run on `crash`, `crash-thread` (the first line is then not the main
  thread's), `crash-deep` and `overflow`;
- `crash-words` (`HALO2_PORT_WINDOWS_STACK_WORDS=3`): the main thread's
  line gives exactly 3 words, no line more;
- `crash-locked`: the main thread takes the heap's lock and crashes. The
  crash line, then `the threads' places were not done in 10 s; the
  process ends at once`, no list, status 3;
- `crash-timed` (a 1 s time limit, the heap's lock held as above, so the
  report takes its 10 s): the time limit says nothing, and the crash
  ends the program with 3;
- `timed-crash` (a 1 s time limit and an exit-time function that
  crashes): the time limit's list, whole, then the crash line alone, no
  second list, status 3;
- `request` (`HALO2_PORT_WINDOWS_PLACES_FILE`): the test makes the file
  twice and each time waits until the start-up has removed it. Two
  lists, at request 1 and request 2, each whole, the main thread once in
  each and the marked thread's word in each; status 0.

**A program that does not end by itself** (`windows/run_program.py`, round
315). A time limit on Wine's own command ends that command and not the
program, which runs on unseen: a program on a desktop of its own is no child
of the command that started it. This script starts one of the port's Windows
programs on such a desktop with a mark in its environment, by which each
process of the run is found again. At the limit it asks the program's window
to close, then sends its own process Ctrl+C, and it names what is still there
after that; it stops nothing by force:

    python3 port/runtime/windows/run_program.py --seconds 300 --out DIR --folder DIR -- play.cmd

`test.py` runs it on the start-up's test in five ways, at the same time: a
program that ends by itself beside others of its name, one whose window closes
when asked, the same one started by a start file, one whose window does not
answer, and one that goes on after both ways (its function for the end never
finishes, until the start-up's own 15 seconds end it). The script must say
each time what it took, and name the last one as still there.

The trace of the start-up's calls now has its two new questions to the
environment (`HALO2_PORT_WINDOWS_STACK_WORDS`,
`HALO2_PORT_WINDOWS_PLACES_FILE`) after the time limit's. With these the
start-up's test is 30 modes, 120 runs over its four programs (96
before), every one as it must be with each DLL (2026-12-18). Round 295
added `new-threads` (`HALO2_PORT_WINDOWS_NEW_THREADS=1`: main says its
thread's id and a word of its stack's address, starts a thread that says
the same and ends, and waits for that end; test.py checks every thread
line's form, one line a thread, the main thread's marked and only it,
each word inside its line's range, the second thread's end line after
its start line, and that no other run writes such a line) and its
question to the environment, first in the trace: 31 modes, 124 runs. The gamepad
test's crash run and its two stack overflow runs now print the stand-in
library's line for a motor stop twice (before the list and after it):
5 checks more, 719 in all (725 since round 294, with the scripted
gamepad's six new checks of a level begun again).
Seven more modes
(2026-12-13) are for the one ending thread and the console's events:

- two threads call `exit` 0.1 s apart, the first with 11: its slow
  exit-time function finishes, the `on_exit` function after it still gets
  11, and the status is 11;
- an exit-time function calls `exit(13)`: the program ends with 13 and
  does not hang;
- **Ctrl+C typed at the program's console.** test.py gives the program a
  terminal of its own as its standard input (a pseudo-terminal, in a
  session of its own), which makes Wine give it a console, waits for the
  program's line and writes the byte 03 to the terminal, a keyboard's
  Ctrl+C. The handler's line is on the standard error, the exit-time
  functions run in their order on a thread that is neither the main one
  nor the event's, `on_exit` gets -1073741510, and the status is the
  handler's (the Linux host sees the lowest byte of a Windows status:
  58);
- the same with an exit-time function that does not finish (it sleeps
  30 s) and Ctrl+C typed a second time a second later: the process ends
  there and then, and the function's last line is never written;
- Ctrl+C typed while an exit-time function of the main thread's own
  `exit(14)` is running: the function finishes, `on_exit` gets 14, the
  status is 14;
- Ctrl+Break and the closing of the console window, which no key typed
  at a terminal makes under Wine: a thread of the test calls the
  system's own routine for a console event (`kernel32.dll` exports it;
  it is what the system's event thread runs, and it calls the program's
  handlers) with event 1 or 2. The handler names the event; after
  Ctrl+Break the exit-time functions run on another thread, after the
  close on the event's own.

60 of 60 runs were as they must be with both DLLs (2026-12-13), and 68 of
68 with the trace and shell runs (2026-12-14, below). Faults put
into a scratch copy of `start.c` are caught: the status not kept (12
runs fail), the constructors not run (4 runs fail, and the memory test
with them, since the runtime's reservation is a constructor), every
`on_exit` place calling the first (4 runs fail); and of round 267: the
wait in `exit` taken out (8 runs fail: the two threads' run and the
Ctrl+C during the main thread's exit, since `on_exit` then gets the
second caller's status), the handler not set (20 runs fail), Ctrl+C and
Ctrl+Break ended on the event's own thread (8 runs fail: the second
press never arrives, and Ctrl+Break's thread is the wrong one), a second
event swallowed (4 runs fail).

One part of the handler is there for Wine. The thread that ends the
program after Ctrl+C or Ctrl+Break first waits, a second at most, until
the event's thread is gone. Under Wine a process that exits while one of
its threads is in its last steps can end with status 0 in place of its
own (the same Wine behaviour as in "On Windows: the runtime's own
names"), and the event's thread is in its last steps just then: its
handler has returned. One pass of the test does not show it; the Ctrl+C
and Ctrl+Break runs repeated 900 times, sixteen at once, ended with a
wrong status 30 times without the wait and never with it (the other
five new modes: 240 runs each, none wrong). On Windows the wait costs
the moment the event's thread needs to end.

Two more checks (2026-12-14) show under Wine as much as Wine can of the
three requests whose effect only Microsoft's DLLs and Windows give:

- **The trace of the start-up's calls** ("trace", one more run of each
  program): the checks run once more with Wine's trace of every call
  into its DLLs (`WINEDEBUG=+relay`), and test.py takes from it the calls
  the image itself makes (their return address inside the image) on its
  first thread, up to the program's own first call (the first
  constructor's `getenv`). They must be test.py's
  `WINDOWS_START_TRACE` list for the DLL, in order and no others, with
  the arguments and the results it gives. With `msvcrt.dll`: the crash
  filter set, `timeBeginPeriod(1)` returning 0, `__set_app_type(1)`,
  `__getmainargs` with no file name patterns expanded returning 0, the
  console handler set (1), the time limit's `getenv`. With `ucrtbase.dll`:
  the same with `_set_app_type(1)`, `_set_abort_behavior(0, 2)`,
  `_configure_narrow_argv(1)` and `_initialize_narrow_environment()`
  (each 0) before `__p___argc`, `__p___argv` and `__p__environ`, which
  read what those two made. So the start-up asks the DLL for the
  arguments and the environment, the way and in the order Microsoft's own
  start-up does, and asks for the 1 ms period and gets it; the list is in
  `build/port/runtime/windows/<program>.trace.calls` after a run (the
  whole trace, about 3,500 lines, is not kept).
- **The abort setting, as the DLL holds it** (in the checks with
  `ucrtbase.dll`): `_set_abort_behavior` with a mask of 0 changes nothing
  and returns the setting: no fault reported to the system (its value 2
  clear), the abort message kept (its value 1 set). The test is told
  which DLL it is linked against (`HALO2_PORT_TEST_LIBRARY`) and says so
  in a line test.py checks. Wine's two DLLs do not say what kind of
  program they hold
  (`_query_app_type` and `__get_app_type` are names Wine exports with no
  code: a call ends the program), so the console-program setting is
  shown by the trace alone.

Faults put into scratch copies are caught (2026-12-14): `_set_abort_behavior`
left out (the checks fail with `ucrtbase.dll`, and its trace), the
arguments read before `ucrtbase.dll` is asked to make them (its trace),
no `timeBeginPeriod` (every trace), `msvcrt.dll` asked to expand file
name patterns (its trace).

What still needs Windows itself: that Microsoft's DLLs make the
arguments and the environment only when asked (Wine's make them as they
load, so what a start-up without the calls would get there is not shown
here); what Microsoft's `ucrtbase.dll` does in `abort` with the setting
(Wine's ends with status 3 whatever it is); and the timer period's effect
on a sleep (under Wine a sleep is the Linux host's). A run on Windows
itself should check these three.

What Wine shows of Ctrl+C, and what it does not. It shows the handler's
own work whole: the key typed at a console reaches the handler, the
program ends through `exit` with the right status, a second press ends a
stuck program, and the three kinds of event take their two paths. It
does not show the parts that are Windows's own:

- how Windows delivers an event. Under Wine the key becomes a Unix signal
  to the program, and Wine's own code then calls the handlers; that
  Windows makes a thread for the event, holds the next event back while a
  handler runs, and gives a second Ctrl+C to the handler again once the
  first has returned, is taken from the system's documented behaviour
  (Wine's code does hold the next event back the same way: with the
  handler made to call `exit` itself, the second press in the stuck run
  never arrives, and the test fails);
- Ctrl+Break from a keyboard, the closing of a console window, a log-off
  and a shutdown. Wine has no console window here to close, and an event
  1 sent with the system's call for it (`GenerateConsoleCtrlEvent`) ends
  the program under Wine with status 0 and calls no handler at all
  (measured: Wine turns it into the signal it ends threads with). A
  terminal that goes away (the other side of the program's
  pseudo-terminal closed while it waits) does not stand in for a closed
  window either: the host's hang-up signal ends the Wine process at once,
  with no handler run and no exit-time function (measured 2026-12-14).
  The test reaches the handler for events 1 and 2 only through the
  system's routine, called by the test itself;
- the few seconds Windows allows a handler after a close, log-off or
  shutdown, and whether the port's exit-time functions fit in them;
- what Microsoft's command shell does when Ctrl+C comes during a batch
  file (its "terminate batch job" question). Wine's `cmd.exe` asks
  nothing: with Ctrl+C typed at a batch file's console the program ends
  through its handler and the batch file ends with it, its next line not
  run (measured 2026-12-14). The status itself is shown ("shell", one
  more run of each program, 2026-12-14): a batch file beside the program
  runs it in the "break" mode under Wine's `cmd.exe` and prints
  `%errorlevel%`, and the shell has the whole status, -1073741510
  (0xC000013A), where the Linux host sees only its lowest byte, 58. A
  start-up that ended the process with the status's lowest byte alone
  passes every other run and fails this one (a fault put into a scratch
  copy).

One more thing Wine does, which is not Windows's: a Unix interrupt signal
sent to the program's process, with no console at all, also runs the
handler (measured once by hand: the handler's line, the exit-time
function, status 58). So Ctrl+C in a Linux terminal ends a Wine run of
the port through `exit` too.

### The host layer for the port's other folders

The graphics and sound devices and the library are host code written
against C and POSIX names, like the runtime's files. `windows/` holds one
small header for each C or POSIX header they include (`stdio.h`,
`stdlib.h`, `string.h`, `math.h`, `errno.h`, `time.h`, `pthread.h`,
`unistd.h`, `fcntl.h`, `dlfcn.h`, `malloc.h`, `fenv.h`, `sys/stat.h`,
`sys/types.h`); each includes `host_windows.h`. A Windows build puts
`-Iport/runtime/windows` first, compiles such a file as it is and links
it with `host_windows.c`. For them `host_windows.h` also has: threads
that are joined or detached (a record per thread under one lock;
`pthread_join` returns once the thread itself has ended, below), a
mutex taken without waiting, a mutex one thread may take twice and a
condition variable with static initializers, a sleep until a given time,
a write and a read at an offset (a seek, a write or read and a seek back
under one lock; the read since round 280), `O_NONBLOCK` (0: an open of a
file never waits on Windows), `S_ISREG` and `memchr` (round 280, lane 6's
round 330 request for `port/library/startup.c`: written in the same form
as that file's own Windows lines, which lane 7 is writing in the same
round, so an identical definition may stand in both; `openat` and `O_DIRECTORY` are
not given, since the C library cannot open a folder: a path joined to the
folder's, as that file's Windows form does, is the way),
`rename`, `remove` (`unlink` by its other name; both by the wide calls since round 299), `atexit`, `strstr`, `memmove`, `strtol`, the time of
day, a stream print to any file (the text made whole, then written, so
it needs no `vfprintf`, which the newer C library DLL does not export),
`snprintf` with C99's rule (the whole length back; made over
`_vsnprintf` alone, in a block that grows, without `_vscprintf`, which
that DLL does not export either),
the float forms of the math calls (`asinf` and `log10f` since round 276,
for the online folder's voice files) and `fmin`, `fmax`, `log2`, `exp2`,
`lrint` (the Windows C library DLL for 32-bit x86 has none; `exp2` is
made from `exp`, since clang turns a power of 2 into a call of `exp2`, and
`powf` is a call of its own since round 305 for the same reason: written
inline, a `powf(2, x)` in the pixel stage became `exp2`, and the Windows
image with `msvcrt.dll`, the one a player's folder gets, no longer linked),
`fputc` and the standard output (`stdout`, above; since round 276),
the floating-point environment, and a library loaded at run time
(`dlopen`, `dlsym`, `dlclose`; below). The
POSIX file calls (`open`, `read`, `write`, `close` and the rest) are
inline functions, not macros, so a structure may have members of those
names. `rename` replaces a file already at the new name, as POSIX's does
(`MoveFileExW`; the C library's refuses, and the graphics device renames
its frame file over the last one). `stat` and `fstat` give a file's last
write time from the system itself, in its units of 100 ns (round 298; the
C library's own status has whole seconds, which stand only where the
system gives no time; since round 299 a link has the time of its file to
the same unit). Memory seen at two addresses comes
through `host_memory.h` (above), whose Windows form is the host layer's
`port_host_shared_new`, `_map`, `_unmap` and `_close`; memory that
written instructions run in comes through the same header
(`port_host_code_memory`, round 297; the host layer has no `mmap`). Not
given: a new process (port/README.md, "Linking", lists what each file of those
folders needs). `windows/host_layer_test.c` has 152 checks as a Windows
program, 177 over the strict Windows and 131 on Linux (round 350; 122, 133
and 101 in round 299), and `test.py` adds one more to each, below; it is plain
C that includes the ordinary headers, so the
same file is checked against the host's own library on Linux (`test.py`,
its own family) and against the host layer under Wine. One of the checks
is `test.py`'s: the test prints three lines, the middle one made with
`fputs`, `fprintf` and `fputc` to `stdout` between two of `printf`'s, and
`test.py` finds them whole and in that order in the output, which shows
that `stdout` is the stream `printf` writes to (with each C library DLL).

**`pthread_join` waits for the thread's end** (round 278, lane 11's round
249 request). It used to return once the thread's routine had handed in
its result, while the thread was still in the host layer's code and the
C library's, which a library (a DLL) built with the host layer holds:
unloading such a library right after joining its threads could pull that
code from under a thread. A thread that may be joined is now made with
`_beginthreadex`, its handle kept in its record, and `pthread_join`
waits on the handle (ntdll's wait, since `WaitForSingleObject` is a game
name) before it closes it; `pthread_detach` closes it (since round 295
only for a thread that has ended: one that still runs keeps it and closes
it itself at its end, below). Since round 315 (lane 8's round 354) a thread
made detached is made with `_beginthreadex` too, and its handle closed at
once: a thread that names no stack size gets 1 MB of addresses, where it had
the 8 MB of the image's main thread, and the size a thread names is the room
it keeps, not the memory taken at once (`_beginthread` has no flag for
that). The host layer's test joins 200
threads and looks at each at once: none may still be running (a thread
that has ended can no longer be opened by its id, or its handle is
signalled).

**The processors, and a thread's processor time** (round 295, lane 2's
round 251 request). `sysconf` was a macro that answered 4096 (the page)
whatever it was asked, so the graphics device's question for the
processors online got 4096 on a Windows build and its drawing threads
took their cap of 16 on any host. It is now a call that answers by name:
`_SC_PAGESIZE` 4096, `_SC_NPROCESSORS_ONLN` the system's count of
logical processors (`GetSystemInfo`; a 32-bit program is told 32 at
most), and -1 with `errno` `EINVAL` for any other name, as POSIX has it
(Linux's numbers for the two names). And the header now has the clocks
of a thread's processor time: `CLOCK_THREAD_CPUTIME_ID` (the calling
thread's) and `pthread_getcpuclockid` (another thread's, made by
`pthread_create`, for `clock_gettime`), with `clockid_t`, both from the
thread's times in kernel and user mode (`GetThreadTimes`; the system
counts them at its scheduler's ticks, about 16 ms on Windows and 10 ms
under Wine, which reads the host's count, so a reading is good to a
tick). A thread's clock is its record's address with 2 in its two low
bits, which no other clock's number has. The graphics device's
follow of the free processors (lane 2's round 251) reads its drawing
threads' clocks that way, after it has detached them; so a thread
detached while it runs keeps its handle until it ends and closes it
then, as it frees its record, and its clock can be read until then, as
POSIX has it for a detached thread's id. Lane 2's round 251 file
compiles with the follow on over this header (its object then calls
`sysconf`, `pthread_getcpuclockid` and `clock_gettime`; over round
294's header none of them). `windows/host_layer_test.c` checks it on
both hosts: the page, the processors (one at least, not 4096, and on
Windows the count the system's environment gives), an unknown name; the
calling thread's clock grows while it works (0.1 s) and by less than
0.1 s while it sleeps 0.3 s; a busy thread detached at its start shows
its 0.2 s of work to another thread's read of its clock, and a sleeping
thread's clock grows by little. That thread sleeps 0.4 s and then waits,
asleep, until its clock has been read (round 296): a thread that has
ended has no clock, and on this machine at a load of 83 on 32 processors
the busy thread's 0.2 s of work took longer than the sleep, so the second
read failed and the check with it (the Start of round 296, before any
change).

**The system's wave calls: one loader for the sound device and the
voice headset** (round 278, the request of lanes 11 and 14). The sound
device's Windows output (`port/sound/output_windows.c`) and the voice
headset's Windows microphone and speaker
(`port/online/voice_sound_windows.c`) each load `winmm.dll` and look up
their wave calls themselves, with the same forms declared twice. One
loader serves both: `host_wave.h`'s `port_host_wave_calls(library)` gives
a table of the thirteen calls the two use (`waveInOpen`,
`waveInPrepareHeader`, `waveInAddBuffer`, `waveInStart`, `waveInReset`,
`waveInUnprepareHeader`, `waveInClose`; `waveOutOpen`,
`waveOutPrepareHeader`, `waveOutWrite`, `waveOutReset`,
`waveOutUnprepareHeader`, `waveOutClose`) with the forms of a sound and
of a block, and says whether the input set and the output set are whole;
two more, `waveOutPause` and `waveOutRestart` (round 279: lane 11's
output now holds a new device still until its blocks are in), are in the
table outside the output's set, NULL in a library without them.
The library is named by its file name (NULL for `winmm.dll`), so each
lane's test keeps its own stand-in through its own variable; a name is
loaded once and kept until the program ends (never unloaded, since a
device's own thread may still be in the library after its last close;
the sound output's `dlclose` after its close is not needed), and each
call is looked up on its own, so a stand-in with only the output calls
gives those. Why one loader: one place for the calls' forms (a 32-byte
block, the standard-call convention, which a cast in each file could
get wrong) and one load of the library; nothing else changes for either
lane. Each lane keeps its own loader until it moves to this one. The
host layer's test loads the system's library under Wine (all thirteen
found, and the two more; the same table for its name and NULL), a name that is not there
(NULL), and its own library with a stand-in `waveOutOpen` alone (that
call found and called, the rest NULL, neither set whole); no device is
opened.

**A library loaded at run time: `dlopen`, `dlsym`, `dlclose`.** A file
that loads a host library by name (the hardware graphics backend loads
the host's graphics loader, the sound-server output its client library)
includes `<dlfcn.h>` and calls these three; on Windows they are the host
layer's, over the system's loader calls (`LoadLibraryA`,
`GetProcAddress`, `FreeLibrary`, none of them a game name), so such a
file needs no Windows name of its own, only the library's Windows file
name under `_WIN32`. They have been in `host_windows.h` since round 264;
round 267 added what follows and the tests of it.

- `dlopen(name, flags)` takes a file name (`"name.dll"`: Windows looks
  beside the program, in the system's folders and along `PATH`) or a
  path with Windows's separators; the flags are not used. A library that
  is not there, or a file that is not a library, gives NULL. For the
  length of the call the loader's error windows are off for the calling
  thread (`SetThreadErrorMode`), and the thread's mode is put back
  after: Windows can otherwise show a window for a library it finds and
  cannot load, and wait for a click that a run without a desktop never
  gets. Each `dlopen` needs its `dlclose`; a library loaded twice stays
  until the second. A NULL name (POSIX's way to the program itself) is
  not given, and there is no `dlerror`.
- `dlsym(library, name)` finds a call or a variable by its name in the
  library's export list, or gives NULL.
- **The calling convention is the caller's business.** A Windows
  library's calls are usually standard calls (the callee takes its
  arguments off the stack), exported under their plain names; the Linux
  library's are plain C calls. The pointer type `dlsym`'s result is cast
  to must say `__stdcall` on Windows, or the first call leaves the stack
  wrong.

The test: the C library's own `cos` found and called; NULL for a missing
name, a missing library and a file that is not a library; a library
loaded twice; and, on Windows, the test's own small library
(`port_host_layer_library.dll`, the same source built with a define,
linked beside the program) loaded by its file name, its standard call
found by its plain name and called, and the error mode its entry point
saw while it was being loaded (the two "no window" bits set), with the
thread's mode as before afterwards. With the mode left alone in a
scratch copy, that check fails. What Wine does not show is the window
itself: Wine never opens one for a library it cannot load, so the
setting's effect on Windows is taken from the system's documented
behaviour.

Measured with the graphics lane's round 340 files, which are not on main
yet (2026-12-13, a scratch tree; the memory file on the twin calls as a
scratch copy): the hardware backend's file builds for Windows unchanged
over these headers, the whole game's Windows image links with it (one
name missing, a game inline function whose keep unit the scratch tree
did not have), and under Wine with `HALO2_PORT_GRAPHICS=vulkan` it loads
`vulkan-1.dll`, finds its calls, reports "Vulkan backend on" and runs
its 60 s; frame 1,000 is byte for byte the headless device's. A plain C
check of the same three calls on the loader alone (load, two names
found, one not, the version call made as a standard call, close) gives
the same answers on both hosts.

### What a Windows PC does and Wine does not show

The port's Windows build runs under Wine here, and Wine lets pass several
things Windows does not. In round 299 every Windows call of the runtime
was read against its documented behaviour, and in round 300 the new code
was tried with several threads on one name, with calls that fail half way
and with full tables. What was wrong, and what the
host layer (`host_windows.c`, "names"), the start-up and `memory.c` do
now. The column "before" was seen under Wine for the letters, the device
names, the open and the read-only files, and for the rows marked "seen";
the rest of it follows from
Windows's documents and the old code, since Wine does not show it:

| on a Windows PC | before | now |
|---|---|---|
| a folder's name may have letters the system's code page lacks | such a root could not be opened at all | the program's code page is UTF-8 (the manifest), and names go to the system in its own 16-bit form |
| a path in the plain form ends at 260 characters, 248 for a folder that is made | a deep root failed at the first long name | a path of 240 characters or more goes in the longer form (`\\?\` in front), whole and in order |
| `aux`, `nul`, `com1` and the like name a device, whatever ending they have; a dot or space at a name's end is dropped | a save or folder of that name opened a device, or was not found again | such a name goes in the longer form, which takes it as it is. A name alone, such as `NUL`, is left as it is |
| the C library's open lets no one delete or replace the file meanwhile | a delete of an open file failed | the runtime's open (the game's `CreateFileA`) allows both, and a delete takes the name away at once where the file system can (NTFS). A stream from `fopen` allows both too (round 300; until then it kept the C library's rule: others may read and write, not delete) |
| a file cannot take the name of a file that is open, with the plain call | the rename failed (seen) | the rename by POSIX's rule, where the system has it (Windows 10 or later, on NTFS). Elsewhere, and under Wine, the old file is moved aside in its folder first (`port~`, eight digits made of the thread's number and a count, `.old`), the new one takes the name and the old one is deleted; when the second step fails the old file is put back. Both are tried again while another program holds the old file (round 350). The count comes round after 256 renames of one thread, so a name whose old file is still open by then is passed over for the next (round 303; before, more such names in a row than a rename is tried again for made it fail). No thread of the program sees the name without a file meanwhile; another program may, and a program stopped between the two steps leaves the old file under its other name. To another drive a rename fails (`EXDEV`), and a folder does not take a file's name (`ENOTDIR`), as on Linux |
| a deleted file that is still open elsewhere can keep its name for a while, and every call on it fails with "access denied" | a file that is as good as gone was reported as one the caller may not open | told apart by the system's own status: the file is not there. A new file or folder of that name is tried for again, four times in 71 ms at most; after that `mkdir` says that the name is taken, so a new save goes on to the next folder's name (round 350) |
| the C library has places for so many open files and no more (2,048 or 8,192, and 512 streams) | an open that found no place had already emptied the file, or made a new one (seen) | a file is emptied only once it has its place, and one that was made is taken away again. The error is `EMFILE` |
| two threads that delete one file at once are both told they did it | both (seen) | one is; the other finds no file |
| a sleep may end up to one timer tick early | it did (seen, under plain Wine too) | it goes on to its end by the steady clock |
| an empty drive's top folder has no "." entry, so a search there finds nothing at all | an empty folder could not be opened | it is listed as an empty folder |
| the C library may end the program for a mode of `fopen` it does not know | the program ended (seen with `ucrtbase.dll`) | the host layer reads the mode itself; an unknown one fails (`EINVAL`) |
| a virus scanner, an indexer or a backup holds a new file for a moment | a delete, a rename or an open failed now and then | tried again, four times in 71 ms at most |
| a read-only file is not deleted | the delete failed | the mark is taken off first, as Linux needs none |
| the C library lengthens a file by writing zeros | a map copy's whole length was written once before the copy itself | the system sets the length at once |
| a folder's list has a file's size as of its last close | the C library in the system folder gave an old size for a file being written | the size, the kind and the time are asked of the file |
| a timed wait may end up to one timer tick early | the wait said its time was up when it was not | such an end is a wake without a signal, and the caller waits again |
| Windows 11 drops the 1 ms timer while the window is hidden | sleeps of up to 15.6 ms then | the program asks to keep it |
| a 32-bit Windows has no addresses above 2 GB | the game crashed at its first write to its fixed memory, with nothing said | one line says that the game needs a 64-bit Windows, before that crash |
| a call into memory that holds no code is refused | the crash report said "writing" | it says "running" |

`stat` gives a link the size and the time of the file it names, now to
100 ns as for any other file (before, whole seconds). `lstat` says of a link
that it is one (round 350; before, it was `stat` on Windows, so a deleted
save with a link to a folder in it would have taken that folder's files
with it).

**How it is tested.** Letters, reserved names and open files behave under
Wine as they do on Windows, so the host layer's test checks them there and
on Linux: eight folders with such names and a file in each (made, read,
listed, renamed, deleted), a path past 260 characters, a file deleted and
made again while it is open, a read-only file deleted, a file's length set
both ways, the size of a file being written, and the time of a wait; and
as a Windows program the form 21 paths go to the system in. The files test
runs a second time under a folder with a space and Cyrillic letters. For
what Wine does not do, `windows/strict_system.c` stands between the host
layer and the system: it refuses a plain path that is too long and a
longer form that is not in order, holds a file for as many calls as the
test says, has a file system without the new delete, ends timed waits
early, shows every name as a link's and gives no memory above the address
the system names as the highest. Since round 300 it also has the rename by
POSIX's rule, which Wine lacks, and checks what it is asked in it; and it
shows a name whose file is deleted and still open, an empty top folder, a
disk that fills up between a rename's two steps, and sleeps that end
early. The host layer is compiled once more with
`windows/strict_system.h` in front, and the same test must pass over it.
The memory test's program is linked over it too, without the header's word
for large addresses, for the 32-bit case. `test.py` also stops when a
runtime file calls the C library with a file's name as bytes. The game's
own `fopen` (three places; `port/compat/msvc_runtime.c`) opens through the
runtime's on Windows too, when the runtime is linked.

Each new check was seen to fail with its fault put back in a scratch copy:
special names sent plain (6 checks), long paths sent plain (4), nothing
tried again (5), an early end taken for the time (2), opens not shared (4),
the old delete alone (3), no way without the new delete (4), the read-only
mark kept (1), a link's own entry taken for its file's (1), no UTF-8 in
the manifest (37).

Round 300's checks: tables filled to the last place (4,096 handles; the C
library's open files, 64 on Linux; its streams); a file replaced 200 times
while three threads open, read and ask after it; one file deleted by two
threads at once, 150 times; folders of one name made by several threads;
200 threads one after another, every second one detached; a gone thread's
clock; twelve short sleeps. The host layer of round 299 fails 18 of them
as it is and 28 over the strict Windows (one more or less from run to run,
since some are races; with `ucrtbase.dll` it ends at the unknown mode). Each part of the new code was taken out in a scratch
copy, and the test failed each time: the names' lock (2 checks), the way
by a name aside (10), a name on its way out told apart (3), a failed
open's undoing (7), emptying only once there is a place (6), the sleep to
its end (1), a folder's name kept from a file (4), a second try for a
folder (1), the read-only mark put back (1), the old file put back (2),
the list of threads there are (1).

Round 350 (lane 8) read round 300's code as its second reader. Its checks:
two open files of one folder replaced one after the other, an old file that
another program holds as it is put back or deleted, a folder given a file's
name, a name that stays on its way out, a link's own entry; for the saves,
see "Saved games". Before the fixes the second open file could not be
replaced where the system lacks POSIX's rename, since the first one's old
file still had the one name aside a thread had. The host layer of round 300
fails 6 of them over the strict Windows and 1 as it is; the count, the
second try at the delete and the one at putting back were each taken out in
a scratch copy, and the test failed each time.

In the whole game (headless, with the game's data) the drives were kept
under a folder whose name has a space and a Cyrillic word, and a script
pressed through the title into the main menu. The first run, as a Windows
program under Wine, made its caches, fonts, settings and a profile there;
the second, and then the Linux build on the same drives, found them all
and wrote none of them again.
Round 300, over its new code and with the same kind of folder: a Windows
and a Linux build side by side, each on blank drives, made the same twenty
files; then each ran on the other's drives, found its profile, fonts and
settings, and wrote none of them again (the two save buffers and the
menu's cache are written at every start).

**Read and found right already:** the 1 ms timer was asked for; no window
comes up for a library that does not load; the compiler's stack probe is
`ntdll.dll`'s and touches each page (Wine commits whole stacks, so a
missing probe would not show there); a suspended thread's registers are
read only once it is held; the fix-up takes an unaligned move's fault as
Windows reports it; empty gamepad places are asked for once a second, on
the backend's own thread; the gamepad library comes from the system's
folder alone; memory for written code is asked for as such; no exception
table is needed in the image (`/SAFESEH:NO`).

**What it needs:** a 64-bit Windows, for the game's fixed memory at
0x80061000, and Windows 10 version 1903 or later for letters outside the
system's code page. Until round 310 it was refused by a Windows before 8, for
two calls it can do without: the precise time of day, and the one that keeps
the 1 ms timer while the window is hidden. Both are looked up by name now, so
an older Windows has every call the runtime and the start-up import
(`test.py` holds the list against the calls Windows 7 and later ones
brought). Nobody has started the game on one.

**What only a real PC can show** is a short list in
[port/README.md](../README.md), "What only a Windows PC can show".

### The check a player starts first on a Windows PC

`windows/pc_check.c` (2026-12-22, round 305) is a program of its own,
`check-pc.exe`, not a part of the game: it looks at what the port needs of
a Windows PC, says in plain words what passed and what did not, and leaves
the same words in `pc-check.txt`. `pc_check.py FOLDER` builds it into a
player's folder with `by-hand.txt`, the list of what only a person can
see; port/README.md, "What only a Windows PC can show", has both lists. It
links the whole runtime, so the game's memory is reserved before `main` as
in the game, and the network's host part.

- Each part runs in a process of its own, which the program starts from
  itself, so a driver that crashes or does not come back ends its own part
  only. A part ends itself when its time is over; nothing is ended from
  outside.
- The game's memory is asked for in ten processes, each with a layout of
  its own. If something sits there, the text gives the file name of the
  library, when it is one.
- The text file holds fixed words and numbers. Three kinds of name come
  from outside (a graphics card's, a file system's, a library's), each
  through a filter that lets plain letters through and leaves a name out
  that has the user's or the computer's name, a folder or an address in
  it.
- No microphone is opened, the sockets are for the PC alone, and of the
  game's files not one byte is read.
- The game's own program is started three times for its look at the folder
  of the game's files (`HALO2_PORT_DATA_CHECK=1`, round 307), which ends
  before the game begins. The status Windows gives tells a scanner, a rule
  for unknown programs, a copy cut short, a missing library and a fault
  apart.
- Three of Windows's settings are read and none is changed: whether
  programs may use a microphone, whether folders are protected against
  ransomware, and the firewall's rules for the game's program (round 307).
- Of the last game's `log.txt` and `window.txt` lines are counted. No word
  of them reaches the text, since a log may name folders.
- The waits of a hidden window are measured up to three times and the best
  counts: Windows's rule for covered programs lengthens every one, other
  work on the PC seldom all three.
- A part that sees that an item of `by-hand.txt` has nothing to show on
  this PC (no gamepad, one display, one network, plain keyboards, no remote
  desktop) names it, and the text's last line has their numbers.

`pc_check.py --test` runs it under Wine with no display, with both C
libraries, as it is and with 39 faults put in: a folder of the game's files
that is missing, has no maps folder, has it one folder further in, is a
file, has a file that may not be opened, or was not given; a maps folder
with no map file, with an empty one or with no fonts; a place that cannot
be written to, or is a synced folder; the check opened inside a ZIP file;
the game's program gone or cut short; no sound device, one another program has, one
that plays nothing; no network, no socket, a port held by another program;
no graphics loader, a software driver alone, a driver that crashes or does
not come back; a card whose name holds the user's or the computer's name,
an address or a folder; no gamepad library; and since round 307 a game's
program that ends at a fault at its first or its second start, does not
come back or is only half there; a last game that stopped at a fault, or
had no window, card or sound; files half written in `drives`; a protected
folder; the microphone switched off; a firewall that says no; two networks
and a tunnel; the battery and its saver; a remote desktop; a German and a
Japanese keyboard; a gamepad whose motors do not answer or whose battery is
low; a text window whose Ctrl+C is not heard, or ends the program before it
has put its things away; and long waits in a hidden window. Each run is
checked for the words that must come, the lines of every other part, the
exit status, the form of the text file, that no made name and no byte of
the made files is in it or on the screen, that the folder is as it was, and
that no process of it still runs. Three cases more have nothing wrong: a PC
in order after a good game, a synced folder elsewhere on the PC, and a
hidden window whose waits stay short. Runs side by side have seven ports of
their own each; the two cases about the game's own ports go one after
another beside them (with the same ports for all, two runs at once could each find the
other's). 86 of 86 runs pass. No real Windows has run it yet.

## Handles

A handle is an index into the runtime's table (4096 entries), as a pointer
value `0x1000 + 4 * index`: never NULL or INVALID_HANDLE_VALUE, the two values
the game tests for failure. One table holds files, searches, mutexes,
semaphores, threads, signature calculations, saved-game searches and input
devices, because the game closes files and searches alike with CloseHandle.

A file handle has a host file of its own: each CreateFileA opens the host
file anew (one descriptor per handle, never shared or duplicated), so two
handles to one file keep positions of their own, and a read through
either handle sees every byte a write has returned, with no flush in
between (the host's page cache; `FlushFileBuffers` is `fsync`, for the
disk only). `files_test.cpp` checks both, on Linux and under Wine
(2026-12-14; lane 7 asked, for a cache file read back a millisecond
after it was written).

A handle may be closed while another thread is still in a call on it
(lane 8's round 349). It is no handle from then on, but its object is held
until the calls on it end, as Windows keeps a closed handle's file open:
the call under way finishes on its own file, and the host file's number
goes to no other file before that. A closed handle's value comes back only
after the rest of the table, so a stale handle fails instead of reaching
the object opened next. A call on an object takes it with
`port_handle_hold` and gives it back with `port_handle_drop`; since round
300 the save and content searches and the signatures do so too.

When the table is full, or the host has no place for another open file,
`CreateFileA` fails and leaves the disk as it was: it takes its memory and
its handle first and opens the host's file last (round 300; before, a new
file stayed behind, and an old one opened to be written anew was empty).

## Console paths

The game names files by console paths (`d:\maps\%s.map`, `z:\preferences.dat`,
`t:\`, `n:\sgf`, `u:\` for saves). They map to host paths:

| Console path | Host path |
| --- | --- |
| the root | `$HALO2_PORT_ROOT`, else `$XDG_DATA_HOME/halo2-port` (a whole path: a relative one is ignored, as the desktops' convention says, since round 311), else `$HOME/.local/share/halo2-port`; with no `HOME`, the home the system's list of users gives (round 311; before, the folder the program was started in) |
| drive `X:` | `<root>/x` (lower-case letter), or `$HALO2_PORT_DRIVE_X` (upper-case letter) when set |
| a path with no drive | on `d:`, the title's own drive |
| `\` | `/` |
| `.` and `..` | dropped and one level up, never above the drive's folder |
| a component whose exact name is missing | the name in that folder that matches it without regard to case |

An empty path names nothing: it fails as a path that is not found (round
349; before, it was the title's own drive).

To match a name without regard to case the folder is listed. When the host
cannot list it (the user may not read it, or the program has no room for
another open file), the call fails with that error, and not as a name that
is not found: the game would take that for a file that does not exist
(lane 1's round 272). A search leaves out a name whose file is gone by the
time it comes to it.

A drive's folder is made the first time a path on it is mapped. So the game's
disc can stay where it is (`HALO2_PORT_DRIVE_D=/path/to/disc`), and its
writable drives land under the user's data folder. The same mapping serves
the C library's file calls through `port_host_path` (above).

Two folders are not made (round 308). One that `HALO2_PORT_DRIVE_D` names is
the player's own copy of the game: a wrong name is a wrong name, not a new
empty folder. And a folder that was there while the program ran and has gone
is not made again: its disk was pulled out, and what the game writes would
land in the folder under it.

## The program's end

Lane 1 read the runtime for a player on a PC nobody here knows (its round
276). What it found about the end, and what happens since round 310:

| What the player did | Before | Now |
| --- | --- | --- |
| closes the window, or presses Ctrl+C in the text window, while the game writes a save | the save was cut short: the game threw it away at the next start, and the progress with it | the end waits for it |
| closes the window while a library of the PC's (a graphics card's, a sound card's, an overlay's) never comes back from its last call | the program stayed for ever, with no window; the next start found the drives' folder taken | no library is told of the end; the process just ends |
| closes the window while one of the port's own functions for the end never comes back | the same | after 15 seconds the process ends, and says so |
| looks for the reason of a crash | the reason was a line of numbers some way up in a log that the next start wrote over | the log's last line says it in words, `play.cmd` shows it, and the log of the game before is kept |
| selects words in the text window, which holds every program that writes there | the game stood still at its next line | the line waits in a thread of its own, the game for half a second at most, once |

**A save under way** (`files.c`, `port_files_finish`, an exit-time function
since the first write). A save is several files, so the runtime notes when a
call that makes, writes or deletes one begins and ends. The end waits until
none is under way and none has ended in the last 250 ms, which is longer than
the game takes from one file of a save to the next. After one second no other
thread may begin a new one, so a game that saves without a pause ends too,
with its last save whole. After three seconds the program ends whatever is
under way: the system gives a program five after its text window was closed. A
copy of a map, which the game makes again if it is not whole, is waited for
only while a call writes it. A game that writes nothing ends as fast as
before. On Linux the window's close waits in the same way, and in the images
`port/link.py` makes so do Ctrl+C, a termination request and the closing of
the terminal, which end the run through `exit` there
(`port/link/time_limit.c`).

**No library's last call** (`windows/start.c`, `port_end_process`). At
`ExitProcess` the system stops every other thread and then calls each library
once more. One that waits for a thread of its own waits for ever; the
documents advise the other way out where a program does not know its threads
(ExitProcess, "it is better to call TerminateProcess"). By then the
exit-time functions have run and the streams are written, so nothing is
lost. `_exit` ends the same way.

**The crash in words.** Whatever way a crash is reported, the last line on the
standard error is

    port windows: the program crashed: WHAT; in WHERE, exception 0x... at 0x... (the line "port windows: crash:" further up has its callers)

WHAT is a few plain words for each of the exceptions Windows documents, WHERE
is the program itself, the name of the library whose code it was, or no
library. The library's name is asked of the system without a lock, since the
thread that crashed may hold one. `play.cmd` shows the line, and has words for
the statuses with which Windows itself ends a program: a library missing or
not starting, a Windows that is too old, a start that is not allowed, a
damaged heap, a library that stops the program.

**How it is tested.** `finish_test.cpp` ends the program in the middle of a
save of two files with a pause between them (by the window's close and by
`exit`), while one save follows the other without end, while a map is copied,
while a write never ends, and with the first write of all begun by an
exit-time function (Windows's C library lets no other thread register such a
function while it runs them, so that is done outside the runtime's lock), on
both hosts; `test.py` then looks at the files and at the time it took. The
start-up's test has a library whose last call says that it came, functions for
the end that never return, a crash in a library, a division by zero, and
`play.cmd` with that test in the game's place: 16 starts, each with the words
it must and must not say and the logs it must keep. Every part was taken out
in a scratch copy, and a test failed each time.

**A save that was only begun** (round 315; `console.c`, `port_saves_start`).
The game asks for a save's folder first and then writes its files there. A
program ended by force between the two (a power cut, the list of tasks)
leaves a folder with a name and no file. The game lists no such profile, so
nobody can choose it or delete it, and yet its name is taken: the next new
profile was offered as `Halo0002`. So at the game's start, once it is sure
that no other copy of the game has the drives, the runtime takes away each
folder of `u:` that is named as it names a save's (8 hex digits), holds
nothing or nothing but `savename.port`, and has not changed for three seconds.
One more file in it, and it stays. `drives_test.cpp` checks both sides on both
hosts, with folders `test.py` makes beforehand.

**An exit within an exit** (round 315). The start-up's test of a function for
the end that calls `exit` once more ended with Wine's signal 11 in 14 of
3,200 runs. Three memory dumps showed the same: the thread that died was
still in Wine's own start of a thread and had run no line of the port's.
Each `exit` started a thread that watches the 15 seconds, the second one too,
and the program ended before that thread had begun. Now the first `exit`
alone starts it: 0 of 2,600 runs. The weakness is Wine's (a process that ends
while one of its threads is still starting), what set it off was the port's.

**What is left.** A power cut in the middle of a save, or a process ended in
the list of tasks: the files already written stay, the one under way is cut
short, and the game throws such a save away. A save written over an older one
takes the older one with it, since the game writes its files in place (lane
5's round 356 has a mend for that, not taken in yet).

## When a drive fails

The console's drives are always there and the game's alone, so the game has
few words for one that fails, and on a PC they are the wrong ones. Round 308
tried what can go wrong with each of them, on Linux and under Wine. What the
game does was right each time, and no broken file stayed behind; what was
missing was the reason. `drives.c` writes it: one line on the standard error,
beginning `port runtime: drives: `, on Windows in the text window behind the
game too when the standard error goes to a file, as `play.cmd` has it, and on
Linux in a message window where nobody reads it (round 311, next section; the
line on the room at the start is in the log alone).

| What happens | What the game shows | What it leaves | The line says |
| --- | --- | --- | --- |
| The disk is full, or fills while a map is copied | a disc that is dirty or damaged; after a press the program ends with status 0 | a copy whose first block is still empty, and font files marked as not copied: both are made again at the next start (tried: 1 MB of room, then 3 GB) | at the start, how much room there is and how much the copies may still take; when it is full, that it is, and that the player's copy is not to blame |
| The drives' folder may not be written to | the same | nothing | the folder, and to give the right or move the game |
| The profiles' folder may not be written to | too many profiles | nothing | the folder, and that the reason the game gives is not the true one |
| The disk fills in the middle of a profile's file | no blocks left | nothing: the game deletes the half profile | that the disk of that folder is full |
| The folder of the game's files goes away (a stick pulled out, a network down) | a map already copied plays on; at the next one, problems reading the disc, and its menu again (at the start: the dirty disc, and the program ends) | nothing; but the game remembers that map as one it cannot read and does not open it again, with the folder back too, until it is started again (traced) | that the folder is no longer there, or that it cannot be read |
| A second copy is started on the same drives | both played, wrote over each other's maps and preferences, and the second found its profile's name taken | | that another copy runs; the second one ends with status 2 before it opens a file |
| The PC's clock is set back, between two starts or while the game runs | nothing: maps are known by their contents, fonts by equal times, and waits count on the steady clock | nothing | nothing |

Each reason is said once for the game's files (`d:`), once for the copies and
settings (`z:`, `n:`) and once for the saves (the other drives), so a disk
that fails at every write gives one line. A file that is not there, or a name
that exists, is no fault and gives none. No line changes what a call returns.

- **At the start** (the game's call for the utility drive, before its first
  file) `port_drives_start` tries to write a small file in `z:`, `n:` and
  `u:` (`port~trial-NUMBER.tmp`, removed at once), and adds up what the six
  copies of the maps may still take, 1.5 GB in all, against the room on the
  disk. With `HALO2_PORT_DATA_CHECK` set the same look is made before the
  one at the game's files (`port/link/data_folder.c`), which then ends the
  program; that look makes no folder, and where a drive's is not there yet
  it tries the one it would be made in.
- **One program for each set of drives.** The game holds a lock on `z:`'s
  folder until it ends, however it ends: on Linux on the folder itself, on
  Windows the hidden file `port~saves.lock`. A second copy waits three
  seconds, since the first may still be ending, and then ends with status 2.
  Two copies on one PC each need a folder: `HALO2_PORT_ROOT`. Where the
  folder cannot be locked (some network disks) nothing is refused.
- **A fixed place that is taken.** The program starts again by itself until
  it has it; where no start helps it says what sits there and ends with
  status 2 ("The fixed places").

`drives_test.cpp` makes each fault through the game's own calls, on both
hosts. On Windows the C library calls a disk that fails "access denied" or
"invalid argument"; the host layer's `read`, `write` and `fsync` give the
system's own error instead. A disk with
little room is the host's own small one (`/run/lock`); where there is none
that run is left out and said.

## On a Linux desktop

What a player meets on an ordinary 64-bit Linux PC, read and tried in round
311: the whole game on made-up PCs with few 32-bit libraries, a home folder
with odd letters, a disk of 60 MB, and no terminal.

| What the player did or has | Before | Now |
| --- | --- | --- |
| starts the game from a file manager or a menu | no line of the game's was kept, and every reason the runtime has for the player was said to nobody | the lines are in `log.txt`, the last game's in `log-before.txt`, both in the folder of the saves; what the player must know comes in a message window |
| the game crashes | the window was gone, with nothing to look at or to send | the crash is in the log in words, with the library it was in, and a message window says so and names the log |
| the program that starts the game has closed its standard streams | the first files the game opened took their numbers, and the port's lines went into them; the whole game ended by itself within half a minute (status 231) | they are opened on the null device |
| the reader of the game's lines ends first (a log's program, the system's log started anew) | the game ended at its next line, in the middle of a save too | the line is lost, the game goes on |
| the 32-bit half of the system's libraries is missing | the program does not start, or runs with no window and no sound; the reason was for a terminal | `check-pc.sh` says what is missing and the command that installs it |
| a desktop in German with English dates and numbers, or the other way round | the game spoke the language of the dates | `LANGUAGE` goes first, as for the desktop's own programs |

A laptop that sleeps needs nothing by the code (no PC was put to sleep for
it): the clock the runtime counts on stands still in the sleep, so the game
sees no leap, and a gamepad that comes back is plugged in again. A home
folder with quotation marks, `$`, `%s`, other alphabets and bytes that are
no letters at all worked as it was.

**The lines** (`player.c`). "Nobody reads" is the null device, the system's
own log (by the socket at the stream's other end, or `JOURNAL_STREAM`), the
file in which older desktops collect every program's lines, and the text
screen a desktop was started from. A terminal's window, a pipe and any other
file have a reader, and nothing changes for them. The lines are first
kept in memory, so a program that ends before the game begins leaves no file;
from the game's start, or from the first line for the player, they go to
`log.txt`. A second copy of the game, which says that it is one and ends,
writes `log-second.txt` and leaves the first one's log alone. The log has the
names of folders in it, and so may have the player's. `HALO2_PORT_LOG=0`
turns the log and the messages off.

**The log's length** (round 312, on both systems). A game that runs for days,
or says the same line at every frame, could fill the disk. Once a second a
thread looks at the log's size, and past 8 MB (`HALO2_PORT_LOG_MB`; `0` for no
limit) the middle is taken out: the first 256 KB stay, which have the start
and what the PC is, and the last 256 KB, which have what happened last. Between
them is one line:

    port runtime: the log had grown past 8 MB: 7681 KB of lines are left out here (HALO2_PORT_LOG_MB says how long it may get)

It is done in the file itself, so it needs no room on a full disk and no second
name, and it works while a start file holds the log open. Whole lines stay
whole, and a line another thread writes meanwhile waits for the cut. On Linux
a crash waits for it too, so its line is the last one.
Only the port's own log is ever cut: on Linux the one above, in memory too, on
Windows a `log.txt` beside the program (`play.cmd`'s). A terminal, a pipe or
another file somebody sent the lines to is left alone. Between two looks the
log can be longer than the limit by what is written in a second. On Windows the
lines of a crash wait for the cut as well since round 314, and so do those of
Ctrl+C, the window's close and the start-up's time limit: the start-up
(`windows/start.c`) writes them past the C library's streams, so it asks for the
cut's end first (`port_log_settle`). It waits two seconds at most, by the clock:
if the crash was in the cut itself, that never ends, and the report must come
all the same. What a library writes there by itself does not wait: in the
instant of a cut such a line can be lost or stand before the last part. (Until
round 313 no line waited there, and one written in that instant could leave a
hole of zero bytes in the log: 2 of 24 runs of the test on a busy host, none
of 24 since.)

`log_test.cpp` is its test, on both systems: past the limit twice, two threads
that write at once (on Windows with a cut made slow, so that they meet), no
limit, a limit that is no number, a crash in the middle of a cut, on Windows a
crash while a cut never ends, and on Linux the lines in memory. In the whole game, with a
limit of 1 MB and a window that says three lines at every frame, the log was cut
once in 150 seconds and the game went on.

**The messages** go through the program the desktop has for them (zenity,
kdialog, xmessage, or a notification), started by the shell in a session of
its own: it is a program of the system's own kind, so it works where every
32-bit library is missing, the game does not wait for it, and it stays when
the game has ended. Where there is no desktop (`DISPLAY` and
`WAYLAND_DISPLAY` unset) nothing is started. The port's other folders have
the same two calls, `port_host_player_say` and `port_host_player_note`.

On Windows such a line was in the text window alone until round 314, and the
game's own window hides that one. Now a game with a window
(`HALO2_PORT_WINDOW=1`) shows it in a message window too, the system's own, in
front of the game's (`port_host_message` in `host_windows.c`). The game does not
wait for it. Several come one after another. It comes half a second after the
line, so a program that ends at once, whose words the start file shows, does not
let one flash up. The look at the player's data shows none, and
`HALO2_PORT_LOG=0` turns them off.

**No window to open** (round 314). When neither window library could open one,
the game went on where nobody could see it, until the player found the program
and ended it. The window's code now calls `port_host_player_no_window` with the
reason; it does so too when the library "opened" one with a driver that shows
nothing, which it takes by itself where there is no display. Where nobody reads
the lines, or with `HALO2_PORT_WINDOW_NEEDED=1`, which `play.sh` sets, the player
gets

    the game's window could not be opened, so the game has ended. The reason: no display: the window library could not start its video (...).

in a message window and in the log, and the program ends with status 4; `play.sh`
then starts `check-pc.sh`, which says what the PC lacks. On Windows the program
waits until the message is closed, ten minutes at most. A run whose lines are
read (a test, a terminal) goes on without a window as before; on Windows a
message says so. `HALO2_PORT_WINDOW_NEEDED=0`: it goes on in any case.

**The crash's line** (`sse_fixup.c`), for a bad address, a bus error, an
instruction the processor does not have, an arithmetic fault and the
program's own abort:

    port runtime: the game crashed: a bad address (signal 11), a read of 0x00000010, at 0xe83541c5 in liblate.so + 0x000011c5; callers 0x084ea980

It is written where no other handler has a report to give, and for a crash in
a library also before the run image's report: that one has addresses alone,
and a library lies somewhere else in each run. The number after the library's
name counts from its start. Then the fault goes on as before, to the handler
that was there or to the system's own end. A signal another program sent is
no crash.

**`linux/check-pc.sh`** is what a player starts first, as `check-pc.exe` on
Windows. It is a script of the shell, since a program of the port's own would
not start just where it is needed. It looks at the system and its C library,
at whether 32-bit programs start, at each library the game is linked with or
opens as it runs (its 32-bit form, and what that needs in turn), the graphics
card's driver by the lists the drivers leave, the gamepads the account may
read, the folder of the saves and its room, the crash of the last game, and
with the program named, whether it starts (and whether the disk it lies on
lets programs start at all) and what it says of the player's copy of the
game. It ends with one command that installs what is missing, for the
families of Debian, Fedora (its editions that are one image have a command of
their own, not tried on one), Arch and openSUSE, and leaves the same words in
`pc-check.txt`, with no name of a user, a folder or the PC. Only Ubuntu's
package names were looked up in its lists; the others are from their
distributions' usual names, not tried.

Since round 312 it looks for the music's decoder too, the 32-bit libavcodec in
any version from 58 to 63: without it the game runs and its music is silent.
The package's name has the version in it, so it differs with each release. On
Debian, Ubuntu, Mint and their like the system's own list of packages is asked
first; else it is lane 1's table from the public lists (its round 278):

| Release | Package |
| --- | --- |
| Debian 11, Ubuntu 22.04, Mint 21 | `libavcodec58:i386` |
| Debian 12 | `libavcodec59:i386` |
| Ubuntu 24.04, Mint 22 | `libavcodec60:i386` |
| Debian 13 | `libavcodec61:i386` |
| Ubuntu 26.04 and 26.10 | `libavcodec62:i386` |
| Fedora (44 and 45 looked up) | `libavcodec-free.i686` |
| openSUSE Tumbleweed | `libavcodec62-32bit` |
| openSUSE Leap 15.6 | `libavcodec58_134-32bit` |

Arch has it only outside its own packages (`lib32-ffmpeg`), and a release the
table does not know has a name nobody looked up. There it says so in words and
leaves the package out of the command, since one unknown name stops the whole
command.

**`linux/play.sh`** is the start file, as `play.cmd` on Windows: it finds the
folder of the player's own copy (the word it was started with,
`HALO2_PORT_DRIVE_D`, the one of last time, the maps folder beside it, or it
asks), sets the window, the graphics card and the sound where the player has
not, and starts the program; `play.sh --menu` puts the game into the
desktop's menu. When the program cannot start or had no window to open, it
starts `check-pc.sh`. `python3 port/runtime/linux/folder.py FOLDER PROGRAM`
puts the program, both scripts and `READ ME FIRST.txt` in a folder. The text
is for somebody who has never opened a terminal: what to double-click, what
to do with the command `check-pc.sh` ends with (how to paste it, that the
password does not show), and where the saves and the log are.

**A double click on the program** (`start_beside.c`, lane 1's round 279).
GNOME's file manager opens `play.sh` in the text editor at a double click
(tried on a desktop of its own with no display; "Run as a Program" is in the
menu of the right button), and it starts `halo2-port`, which has a program's
picture. That start had no settings: no folder of files, no window, no sound.
So where the environment does not name the folder of the game's files
(`HALO2_PORT_DRIVE_D`) and `play.sh` lies beside the program, the program
becomes `play.sh`, which starts it again with the settings. The first double
click then asks for the player's copy, and the next ones start the game with
it. A start with that folder named, and one with no `play.sh` beside the
program, is as before. (Until round 315 any `HALO2_PORT_` name kept the
program from it, so a player who had put one setting into the session, the
language say, got a game with no files and no window.)

**Going out and in again** (round 315). What a player meets who ends a
running game and starts it again was tried with the whole game, with
`play.sh` and with the folder for Windows under Wine:

| What the player did | Before | Now |
| --- | --- | --- |
| moved the folder with the program, with its entry in the desktop's menu | the entry did nothing | `play.sh`, started once from the new place, writes the entry again (only where the `play.sh` the entry names is gone: another copy's entry stays) |
| moved the copy of the game, or did not plug its drive in | asked for the folder as at the first start | says first that the copy is not where it was last time, and names the folder |
| ended the game by force in the instant a new profile was made | a folder with the profile's name and no file: the game did not list it, and still took its name for used, for good | the next start takes such a folder away ("The program's end") |
| looked for a game that hangs in the list of tasks, on Linux | a game that had started itself again ("The fixed places") was in it as `exe` | it is there by its file's name, `halo2-port` |
| started the game after a crash | the log names the crash, `check-pc.sh` says it in words, and the next start keeps that log as `log-before.txt` | the same |
| put a newer version in the place of an older one | the profile is there (tried with a build four days older) | the same |
| started the game a second time while it ran | the second one ends with a line that says why | the same |
| ended the game while the maps were copied, at the first start | the next start copies them again | the same |

**How it is tested.** `player_test.cpp` is started in each of these ways by
`test.py`, with stand-ins for the message programs in a search path that has
nothing else, so no test shows a window. `linux/test.py` runs `check-pc.sh`
on 57 made-up PCs and `play.sh` with a stand-in for the game, from a folder
whose name has quotation marks, `$`, backquotes, `%` and Cyrillic letters,
its entry in the menu started by the desktop's own launcher, in each shell
the host has. Each part was taken out in a scratch copy, and a test failed
each time.

**Older Linux systems** (`older_linux.c`, round 313). A program asks the C
library for each name with the version the name is from, and does not start
where the library is older than the newest of them. The game's program asked
for 2.38, which left out Ubuntu 22.04 (2.35) and Debian 12 (2.36). Three names
did that, `__isoc23_strtol`, `__isoc23_strtoul` and `__isoc23_sscanf`: new
headers put them in the place of the three plain calls that read a number or a
text, in eleven of the port's files. All they add is the binary numbers of the
newest C standard (`0b101`), which nothing in the port reads. So the runtime
defines the three over the names every version has, and the whole program gets
those at the link, whatever file calls them.

| Version | What still asks for it | Taken older? |
| --- | --- | --- |
| 2.38 | the three above | yes, round 313 |
| 2.34 | the program's start (`__libc_start_main`), the thread calls and the library loader's, which moved into the C library then, and the calls with a clock that passes the year 2038 | no: the first is the compiler's own start-up file, and the clock would have to go back to 32 bits |
| 2.33 to 2.27 | the file's data, a thread's place, the newer `exp`, `log`, `pow` and their like | no need |

The game starts with version 2.34 or newer: Ubuntu 22.04, Debian 12, Mint 21,
Fedora 35 and all that came later, not Ubuntu 20.04 and Debian 11 (2.31).
It asks the C++ library for no name with a version. `linux/folder.py` says the
version a program needs, `check-pc.sh` compares it with the PC's, and
`linux/test.py` builds a program with the whole runtime, wants 2.34 at most
and checks that the three calls read what they did. This was worked out from
the names in the program; it was not started on an older system.

**What is left.** No real PC but this one was tried.

## Settings

| Variable | Call | Default |
| --- | --- | --- |
| `HALO2_PORT_LANGUAGE` | XGetLanguage, 1-9 (function_11ca80's numbers) | the host's locale (`LC_ALL`, `LC_MESSAGES`, `LANG`: en, ja, de, fr, es, it, ko, zh, pt), else 1 (English). On Windows, which sets none of the three, the language Windows shows its own windows in (round 310; until then every PC's game was English). On Linux `LANGUAGE`, a list with the most wanted first (`de:en`), goes before the three unless the locale is the C one (round 311) |
| `HALO2_PORT_LOG` | none: `0` turns off the log of a Linux start with no terminal and the message windows, on Windows too ("On a Linux desktop") | on |
| `HALO2_PORT_WINDOW_NEEDED` | none: `1` ends the program with status 4, and says why, when no window can be opened; `0` lets it go on ("No window to open") | `1` where nobody reads the program's lines, else `0`; `play.sh` sets `1` |
| `HALO2_PORT_LOG_MB` | none: how long the log may get before its middle is taken out, 1 to 2000 MB; `0`: no limit. Anything else is said in one line and 8 is taken ("The log's length") | 8 |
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
| gamepads | gamepad_evdev.c | the host's event devices behind the input calls, with maps for pads of other layouts (no game name of its own) |
| Windows gamepads | gamepad_windows.c | the system's gamepad library behind the input calls, on Windows (no game name of its own) |
| scripted gamepad | gamepad_script.c | a file of timed presses replayed into the first port, and into the others a file names (`HALO2_PORT_GAMEPAD_SCRIPT`; one game name, the time globals' pointer `g_510c54`, defined weakly for steps timed on the game's ticks) |
| aligned SSE moves | sse_fixup.c, host_faults.h | the fix-up of the aligned moves that fault on an address that is not aligned, on both hosts (no game name of its own) |
| the player's lines | player.c, host_player.h | on Linux the standard streams of a start with no terminal, its log and its message windows; on both hosts the lines for the player (no game name of its own) |
| a start by itself | start_beside.c | on Linux the program becomes `play.sh` where no folder of the game's files is named (no game name of its own) |
| older Linux systems | older_linux.c | three calls of the C library by their older names (no game name of its own) |
| Windows host | host_windows.h, host_windows.c | the POSIX calls the runtime's files make, on Windows, without any of the game's names (no game name of its own) |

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

Which port a pad gets (lane 1's round 272): pads found together at the
start are taken by device number (`event3` before `event12`), not in the
order the folder lists them; and a pad that comes back after it was
unplugged gets the port it had when that port is free, else the lowest
free one.

The game's side of the map is the game's own: function_124c00 reads analog
button j from byte j and digital button j from bit `1 << j`; the order of
the game's buttons is the text parser's button names (analog first, then
digital), which function_6c850 and the menus' input (unknown_190001.cpp)
confirm; a stick's y is positive up.

| Game button | Where the game reads it | Kernel code |
| --- | --- | --- |
| A, B | analog 0, 1 | `BTN_A`, `BTN_B` |
| X, Y | analog 2, 3 | `BTN_X`, `BTN_Y`, by the letters on the pad. The drivers of PlayStation and Nintendo pads (makers 0x054c and 0x057e) name the two by their place instead, north and west, so there they are swapped and X is the left button again (lane 1's round 277). `HALO2_PORT_GAMEPAD_SWAP_XY=1` swaps them on every pad, `0` on none |
| black, white | analog 4, 5 | `BTN_TR`, `BTN_TL` (the bumpers: the port's choice) |
| left, right trigger | analog 6, 7 | `ABS_Z`, `ABS_RZ`; or `ABS_BRAKE`, `ABS_GAS`; or `BTN_TL2`, `BTN_TR2` (a trigger's button counts only when the pad reports no axis for it) |
| dpad up, down, left, right | bits 0x01, 0x02, 0x04, 0x08 | `ABS_HAT0Y` -1/+1, `ABS_HAT0X` -1/+1, or `BTN_DPAD_*` |
| start, back | bits 0x10, 0x20 | `BTN_START`, `BTN_SELECT` |
| left, right thumb | bits 0x40, 0x80 | `BTN_THUMBL`, `BTN_THUMBR` |
| left, right stick | x and y, -32768 to 32767, y up | `ABS_X`, `ABS_Y`, `ABS_RX`, `ABS_RY` (y inverted), scaled from the device's range |

Some pads have their right stick on the axes others use for the triggers
(lane 1's round 272): a pad that reports neither `ABS_RX` nor `ABS_RY`, and
whose triggers are the brake and gas axes or two buttons, has its right
stick on `ABS_Z` and `ABS_RZ`.

A report (`SYN_REPORT`) hands the state over; after `SYN_DROPPED` the
events up to the next report are skipped and the device's keys and axes
are read again, of the axes only those the pad reports.

**Rumble** (2026-12-14). A gamepad whose device reports the kernel's
rumble effect (`FF_RUMBLE` among its force-feedback bits) and that opened
for writing gets the motor speeds the game asks for (the platform's
set-state call for a gamepad). The
search opens each device for reading and writing where the user may, and
for reading alone otherwise (then the gamepad works without rumble). The
backend's thread looks at the speeds every 8 ms while such a gamepad is
plugged in (every 250 ms otherwise, as before) and, when they change,
uploads one rumble effect per gamepad (`EVIOCSFF`) and starts it, or stops
it when both speeds are 0, with an `EV_FF` event written to the device:

| Game | Kernel |
| --- | --- |
| left motor speed, 0 to 65535 (the heavy motor) | the effect's strong magnitude, 0 to 65535 |
| right motor speed, 0 to 65535 | the weak magnitude |
| both 0 | the effect stopped (`EV_FF`, value 0); nothing uploaded |
| a speed held | the effect lasts 65,535 ms on the device (its length field's largest value), so it is sent again every 30 s |

When the kernel no longer has the effect (a device reset, or a copy of
the stream closed: the kernel erases the effects a file owns when it is
closed, and a program that starts another program can close a copy), the
next change uploads a new one. A gamepad whose device refuses the speeds
three times in a row is left without rumble from then on (one line on the
standard error says so), so a device that cannot take them is not asked
every 8 ms; its buttons and sticks go on. `port_gamepad_stop_rumble`
sends the stops before it returns. The ways out that run no exit-time function need no
stop of their own on Linux: the kernel's driver header
(`linux/input.h`, `struct ff_device`) says of the effects' owners that
"when file handle owning an effect gets closed the effect is
automatically erased", and a process that ends by any way at all, a crash
or a signal included, has its files closed. That is the kernel's
documented rule, not measured here: this host has no gamepad with motors,
and making an event device that takes force feedback needs privileges.

`gamepad_test.cpp` tests the backend's side with a stand-in device: one
end of a socket pair carries the input events in and the backend's
`EV_FF` events out, and the backend's `ioctl` calls on it are answered by
the test (test.py links the test with the linker's `--wrap` for the
`ioctl` name the backend's object calls, `__ioctl_time64` with 64-bit
times, and tells the test the name). Its checks: the new effect (id -1,
the strong and weak magnitudes, the length), a change of speeds updating
the same effect, the same speeds sending nothing, both 0 stopping it
with no upload, an effect the device no longer has uploaded anew, the
stop of every motor on the device when the call returns, a device that
refuses every upload asked three times and then left alone (its buttons
still read), and no upload to a stream that does not take rumble (the
pipes, open for reading only, even one whose stand-in device reports
`FF_RUMBLE`). `game_input_test.cpp` has the same stand-in device as its
gamepad, so the game's own rumble request (function_124a40, sent each
frame by function_124ee0) is followed to the device: one effect with the
left speed strong and the right weak, nothing more while the game asks
the same speeds every frame, and the stop when the game sends zeros.
Eleven faults put into scratch copies of the backend and the memory call
were each caught (lane 12's round 269 report).

### A quick tap between two reads

The game reads a gamepad once a frame. A quick tap of a button lasts 50 to
80 ms, so at a low frame rate, or in one long frame (a new pipeline, a part
of a level being read), a tap could come and go between two reads and never
reach the game: in a whole-game run slowed to frames of up to 600 ms, 8 of
15 taps of 300 ms arrived. The runtime now keeps what went down since the
last read (`port_gamepad_set_state` in `input.c`), and the next read has it
once: a button as down, and an analog button at the highest value it had if
it is all the way up again. All 10 of 10 such taps then arrived. A button
that is held, a trigger that is half way up and the sticks are read where
they are, as before. A press made while the game reads nothing for some
seconds (a level's loading) counts at the first read after it.

**Two taps between two reads** (round 314) are two presses. A state has no
room for the second: the read that has the button down says nothing of how
often it was pressed. So the presses are counted (`port_input_pressed`), and
the reads get them one after the other (`port_input_taken`): down, up, down,
up. The second shot or menu step so comes two reads after the first.

| What the player did between two reads | What the next reads give |
| --- | --- |
| held the button | down at every one, as before |
| tapped it once | down, up |
| tapped it twice | down, up, down, up |
| tapped it five times | the same as twice: the game is owed the press it has not seen and one more, not a row that goes on after the player's hand has stopped |
| tapped it, then held it | down, up, down, down |
| let a held button go and pressed it again | up, down, down |
| let a held button go for less than 33 ms | down at every one: a worn contact does that, and no hand |
| pressed it again and again while the game read nothing for over a second | one press |
| let a trigger half way up and pulled it again | two pulls, when the game's own rule for its analog buttons has it up in between (`function_124c00`, `unknown_1248b0.cpp`) |

How the console would have answered follows from the game's own code. It asks
for a gamepad's state once a frame, and what it gets is one state, not a list
of presses: two taps that both began and ended between two reads would both
have been lost there, as one would. It did not come up, since the game reads 30
times a second on the console, and a tap of 50 to 80 ms always meets a read.
The port's frames can be longer than a tap, so it keeps what the console
never had to.

A tap that comes while the game has the button down waits one read longer
than before: until round 313 the game saw one long press there. `input_test.cpp`
has a check for each line of the table; seven faults put into the code on
purpose, one at a time, each failed at least one of them.

The keyboard and the mouse have the same (one tap since round 313, two since
round 314). The window keeps a tap until it has given it to the runtime, and in a frame of more than half a
second, in which it takes its events many times, until the game has read it
too (`port_gamepad_state_read`; `window/README.md`, "The map"). So a key of a
stick, whose push is no button, is not lost there either. A keyboard that
plays beside the gamepad in one port (`port_gamepad_beside`, lane 8's round
353) has presses of its own, so a tap of either reaches the next read whatever
the other holds.

This helps where a backend hears of each press by itself, which both do.
The Linux backend's thread waits for the devices' events. The Windows
backend asks the plugged-in pads every 8 ms from a thread of its own
besides each time the game reads, and has since it was written: a tap of
50 ms between two reads was kept there from the start of this rule (20 of
20 in the test). What still lost taps there was that the same thread also
searched for new pads and sent the motor speeds, and a library may take its
time over either: with one that takes 100 ms for a number with no pad, 14
of 20 taps were kept, and with one that takes 100 ms for motor speeds 13.
Since round 280 of lane 1 the plugged-in pads have a thread to themselves,
and all 20 are kept in both cases ("Gamepads on Windows" below). How long
the library of a real Windows takes has not been measured: Wine's was not
slow here, and the test's is slow on purpose.

### Maps for pads with another layout

(2026-12-14.) A pad whose driver does not follow the kernel's layout (a
plain HID pad reports `BTN_TRIGGER`, `BTN_THUMB` and so on, and axes of
its own) is read through a map: a line in the format of the game
controller mappings of SDL, the open-source input library. Its
community's database has lines for most pads, so a pad's Linux line from
there works as it is:

    GUID,name,a:b2,b:b1,x:b3,y:b0,leftx:a0,lefty:a1,dpup:h0.1,...,platform:Linux,

| Where the lines come from (read once, when the backend starts) | |
| --- | --- |
| `SDL_GAMECONTROLLERCONFIG_FILE` | a file of lines (the library's own variable) |
| `SDL_GAMECONTROLLERCONFIG` | lines (the library's own variable, which a program that offers a virtual pad sets) |
| `HALO2_PORT_GAMEPAD_MAP_FILE` | a file of lines, such as the database's file |
| `HALO2_PORT_GAMEPAD_MAP` | lines |

A later line for the same pad wins, so the port's own variables come
last. Lines for another platform, comments (`#`) and lines whose
condition does not hold (`hint:[!]NAME:=DEFAULT`: the environment's
`NAME` read as yes or no, `DEFAULT` when it is not set) are left out. A
device with a line is a gamepad even without `BTN_A`, and a line rules a
pad that follows the kernel's layout too (the line says where its
buttons are). `SDL_GAMECONTROLLER_IGNORE_DEVICES` (vendor/product pairs,
`0x045e/0x028e,...`) leaves those devices out of the search, and
`SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT` every device it does not list,
as the library does: a program that offers a virtual pad in place of a
real one sets them, so the real one is not plugged in twice. A stream
host code hands to `port_evdev_attach` is not checked against them. Each
pad that follows a line says so on the standard error, with the line's
name and the number of elements bound.

What a line's numbers mean is the library's numbering of a Linux event
device, and the GUID is the library's:

| In a line | On the device |
| --- | --- |
| button `bN` | the N-th key code the device reports, counting from `BTN_JOYSTICK` up, then from code 0 up to `BTN_JOYSTICK` |
| axis `aN` | the N-th axis code it reports, the four hats' codes (`ABS_HAT0X` to `ABS_HAT3Y`) not counted |
| hat `hN.M` | the N-th hat it reports (either of its two axes), direction M: 1 up, 2 right, 4 down, 8 left |
| GUID | 16 bytes: the bus, the CRC-16 of the device's name, the vendor, the product and the version as 16-bit little-endian words, a zero word after each of the last three (or, when the vendor or the product is 0, the name's first 11 bytes after the check) |

A line fits a device when the bus and the vendor and product (or the
name) agree and its last two bytes are 0 (other values are the library's
other drivers). Of the lines that fit, one whose version agrees ranks
first, then one whose name check is 0 or the device name's; of equals,
the last read. The library's own name check is of a name it may tidy
first, so a line with a check of another name still fits, ranked lower.

| Element | What it does |
| --- | --- |
| an axis | scaled from the device's range to -32768 to 32767; `+aN` and `-aN` are its halves (0 to either end), `aN~` reverses it |
| an axis bound to a button | down past the middle of its range or half |
| a button bound to an axis | the output's end when down, its other end when up |
| `+leftx`, `-leftx` | the halves of an output |
| an axis that moves from one binding's range to another's | the first output put back at rest (a combined trigger axis: `lefttrigger:-a2,righttrigger:+a2`) |
| `a`, `b`, `x`, `y` | the game's A, B, X, Y (the library names them by place on an Xbox pad) |
| `leftshoulder`, `rightshoulder` | white, black (as the kernel's layout: the port's choice) |
| `lefttrigger`, `righttrigger` | the triggers, 0 to 255 |
| `dpup` and the rest, `start`, `back`, `leftstick`, `rightstick` | the pad's bits, start, back, the thumbs |
| `leftx`, `lefty`, `rightx`, `righty` | the sticks (y positive down in the line, as on the device; up for the game) |
| `guide`, `misc1`, `paddle1` to `paddle4`, `touchpad` | nothing: the console's pad has none |

`HALO2_PORT_GAMEPAD_SWAP_XY` does not apply to a mapped pad: its line says
where `x` and `y` are. After `SYN_DROPPED` a mapped pad reads its keys and
axes again through its line.

`gamepad_map_test.cpp` (63 checks, five of them on X and Y by maker) tests
them with stand-ins whose ioctl calls the
test answers (the linker's `--wrap`, as the rumble test): for the device
search, links in the search's folder to character devices any user may
open (a pty master, which gives no events, stays plugged in; `/dev/null`,
`/dev/fuse` and `/dev/net/tun`, whose reads end at once, would be
plugged out again at once if plugged in by mistake), each known to the
test by the file its descriptor names; for `port_evdev_attach`, a socket
pair. Its 39 checks: the search takes a pad with no `BTN_A` that has a
line and none of the three others (one the ignore list names, one the
except list does not, one with neither `BTN_A` nor a line); a plain HID
pad's buttons, triggers as buttons, the pad as a hat, the sticks from a
0 to 255 range, codes the line does not bind, the read after
`SYN_DROPPED`; a kernel-layout pad with a line, a key below
`BTN_JOYSTICK`, an axis past the hats' codes, the second hat as `h0`,
halves, reversal, a combined trigger axis, an axis as buttons and buttons
as an axis; which line a pad gets (the version, the order of the four
places, the name check, the platform, conditions, a line without a
platform, a GUID of 31 digits, a name's GUID, the bus); a pad with no
line on the kernel's layout; and, last, a stream that never runs dry
(`/dev/zero`) beside another pad: the other plugs in and is read, and
the stop of the motors returns. 22 faults put into scratch copies of the
backend (the numbering of buttons, axes and hats, each rank, each
filter, the device lists, the resets, the thresholds, the reversal, the
re-read, the search, the y, the halves, the cap on reads) were each
caught, with no compiler warning; the last by the test's own alarm (two
minutes; the test takes seconds), as the test would otherwise wait for
good (lane 12's round 270 report). test.py takes the seven variables
above out of every test's environment, so the user's own settings
change no test.

**A stream that never runs dry.** The backend's thread reads at most 16
buffers (1,024 events) of a stream each time it wakes, then lets go of
its lock and polls again, which comes back to the stream at once. A
device's kernel buffer runs dry long before that; a pipe whose writer
never waits would not, and before this cap (2026-12-14) it kept the lock
for good: no other pad could be plugged in, and the stop of the motors
at the program's end waited for ever.

Not tried: a real pad with a line (this host has none), and the
library's own numbering of the same device (the library is not on this
host to compare with): the numbering here follows the library's Linux
driver as published, and a line from its database on a real pad is the
check that counts.

### Gamepads on Windows

`gamepad_windows.c` is the host input backend for Windows. The system's
gamepad library has two calls, one that reads a gamepad's state and one
that sets its two motors, each for a gamepad number 0 to 3; they bear the
same names as two of the console's input calls, which the runtime defines
for the game. So the backend never imports them: it loads the library at
run time (`xinput1_4.dll`, then `xinput1_3.dll`, then `xinput9_1_0.dll`,
from the system's folder only) and finds the two calls by name, and the
link map keeps showing the game's two names defined by the runtime (the
rule of "On Windows" above). `HALO2_PORT_GAMEPAD_LIBRARY` names another
library with the same two calls (a full path or a name the loader
finds), `HALO2_PORT_GAMEPADS=0` turns the backend off, and one line on
the standard error says which library was loaded, or that none was.

A gamepad number that answers is plugged into the lowest free port (the
game sees an insertion) with its motors stopped; one that stops answering
is a removal. Empty numbers are asked once a second, outside the
backend's lock, so that asking for gamepads that are not there never
holds up a read, and plugged-in ones every 8 ms. Each of the two has a
thread of the backend's: the one that reads the plugged-in pads does
nothing else, and the one that searches also sends the motor speeds, as
the library may take its time over both. (If the system has no thread to
spare for the reads, the searching one does them too, as it did before.)
The game's own read of a port reads
the gamepad again first, through `port_gamepad_backend_calls`, so the
game never sees a state older than its own call; the state is compared
by content, so a library that does not count its changes works too. The
rumble the game sets is sent on when it changes, the two speeds as they
are (both sides count from 0 to 65535).

| Game button | Where the game reads it | The system gamepad's |
| --- | --- | --- |
| A, B | analog 0, 1 (0 or 255) | A, B |
| X, Y | analog 2, 3 (0 or 255) | X, Y (swapped with `HALO2_PORT_GAMEPAD_SWAP_XY=1`) |
| black, white | analog 4, 5 (0 or 255) | right bumper, left bumper (the port's choice, as on Linux) |
| left, right trigger | analog 6, 7 | the triggers, 0 to 255 as they are |
| dpad up, down, left, right | bits 0x01, 0x02, 0x04, 0x08 | the same four bits |
| start, back | bits 0x10, 0x20 | the same two bits |
| left, right thumb | bits 0x40, 0x80 | the stick presses, the same two bits |
| left, right stick | x and y, -32768 to 32767, y up | as they are |

`gamepad_windows_test.cpp` checks the backend as a Windows program under
Wine against a stand-in library whose four pads the test sets (plugging
in and out, every button, the triggers and sticks, the swap, the rumble
and its stop, a second pad, the read at the game's call), and that it
stays quiet when switched off, when no library is found and under a
script (whose press must reach the game's read instead); a run loads
the system's own library (Wine's, which finds no gamepad on this host);
one run presses two buttons for 50 ms between two reads some 300 ms
apart, 20 times with a library that answers at once, 20 with one slow
about empty numbers and 20 with one slow about motors, and wants at least
19 of each 20 in the next read and in no later one, every read of quick
frames equal to the pad as it is, an empty number asked about once a
second at most, and a plain end with a motor running while the library is
slow;
and two runs (2026-12-14) set a stand-in gamepad's motors going and end
the program with no exit-time function, by a crash (status 3) and by the
start-up's time limit (status 5): the start-up's stop reaches the
stand-in library before the program ends, which the library tells the
test through a hook of its own, and the test's last line comes from
there. Two more (2026-12-16) end it by a console event with the motors
running and an exit-time function of the test's own first in line
(status 0xC000013A): Ctrl+C typed twice while that function never
finishes, whose zero speeds must come after it has begun (from the
second press), and the console's closing through the system's routine
for the event, whose zero speeds must come before it begins. Two more
(2026-12-16, round 287) end it by a stack overflow with the motors
running, of the main thread and of a thread the test starts as the game
starts its own (`CreateThread`, with the game's 0x4000 bytes, which the
runtime makes 1 MB), each first checking its room (the 16 KB stack
guarantee, and the page that far above its stack's bottom a guard page
where that page is committed): the zero speeds must come from a thread that is
neither the main one nor the one that overflowed (the crash filter's
own), and the crash report must be one line, the exception 0xc00000fd's
with its twelve callers (status 3). Since round 290 the thread that
overflows waits until the main thread has written its own check of the
thread's start: in round 290's first measurement the ucrtbase.dll run
had 9 checks of 10, the program having ended before the main thread
wrote that line. In 30 runs of the changed program under Wine
(ucrtbase.dll, six at once) every one had that line before the
overflow's (in one of them after the thread's own two checks, which it
makes before it waits), and every check passed. No real gamepad has been
read yet.

### A scripted gamepad

For a run with no input device (headless, a test), set
`HALO2_PORT_GAMEPAD_SCRIPT` to a plain-text file of timed presses and stick
positions. The game's `XInitDevices` then plugs a gamepad into the first
port at once and replays the file into it (`gamepad_script.c`), and the
event devices are not searched. It works the same in a Windows build
(its test passes under Wine), where it is the only gamepad so far. One
step per line, `#` starts a comment:

    # seconds after the game's input start-up
    8     press start-button 6     # down at 8 s, up 6 s later (default 0.5)
    50    press a-button 3
    +40   press a-button           # 40 s after the line before
    100   down left-trigger 0.5    # held from 100 s, half down (default 1)
    105   up left-trigger
    120   stick left 0 1           # x and y from -1 to 1, right and up positive
    121   stick left 0 0
    130   release                  # every button up, the sticks centred
    140   unplug                   # a removal; plug puts it back
    150   tap dpad-down            # down for exactly one of the game's reads
    +3r   tap dpad-down            # 3 of the game's reads after the line before
    +2r   press a-button 4r        # down for exactly 4 reads
    600r  tap start-button         # after the game's 600th read since the start
    700   pad 2 tap a-button       # the second port's gamepad (plugged in here)
    level mark                     # the next level's start (its tick 0)
    +525t tap a-button             # that level's tick 525
    now   drop                     # at once, when this line is read (below)
    now+2r tap b-button            # 2 of the game's reads after that

Buttons are the game's own names (its text parser's list): `a-button`,
`b-button`, `x-button`, `y-button`, `black-button`, `white-button`,
`left-trigger`, `right-trigger`, `dpad-up`, `dpad-down`, `dpad-left`,
`dpad-right`, `start-button`, `back-button`, `left-thumb`, `right-thumb`.
Steps run in time order (a press's release is a step of its own, so
presses overlap freely); steps at one time reach the game as one state.
Each step is written to the standard error as it is made (`port runtime:
gamepad script: 8.00 s (line 2): start-button down`); a line the script
cannot read is reported with its number and left out. After the last step
the gamepad stays plugged in with its last state.

**A tap** (round 278, lane 13's round 239 request) presses a button and
lets it go as soon as the game has read the gamepad with it down: the
runtime notes, for each port, the newest state a backend gave and the one
the game's last gamepad read returned. Since round 280 the script hangs a
call on its port's reads (`port_gamepad_port_calls`), which the game's
state read makes just before it copies the state: when the last
read saw the tap's button down, the call sends the release before this
read, so exactly one read sees the press however close two reads come
(lane 13's round 241 request; before, the script's thread looked every 2
ms, and two reads inside 2 ms could both see it). The thread still looks
every 2 ms as well, so the release's log line (`... (line 9): dpad-down
up (read by the game)`) comes soon after the read. So the game sees
exactly one press whatever its frame time, where a timed `press` can be
missed at a slow frame (shorter than a frame) or seen twice (as a held
button, at the menus' 250 ms repeat). Taps come one at a time: the steps
at a time with a tap wait while an earlier tap's button is down or its
release has not been read, so two taps never merge into one press (a tap
one read after another comes two reads after it, since the release needs
a read of its own); other steps keep their own times. A tap is one step
for `port_gamepad_script_check`. `gamepad_script_test.cpp` checks a tap
read at once, one read only 0.6 s after it (the button stays down until
then), and a second tap given before the first was read (it waits for the
first's press, release and their reads), on both hosts.

**Times in the game's reads** (round 280, lane 3's round 392 and lane 6's
round 330 requests). A time or a hold with an `r` after a whole number
counts the game's reads of the gamepad (its state reads for the first
port, about one a frame) in place of seconds: `600r` is made
just before the read that follows the game's 600th, so that read is the
first to see it; `+3r` is three reads after the line before was made;
`press a-button 4r` is down for exactly four reads. The script's call
before each read makes these steps on the game's own thread, so a menu
move lands on the read it names however slow the frames are, where a
time in seconds falls a screen behind at a slow frame. The two clocks
can be mixed: each runs its own steps in time order, and a line timed on
the other clock than the line before (`+0.5` after `120r`, `+2r` after
`8`) counts from the moment that line was made. The log gives a step in
reads its read too (`... 41.20 s (line 7, read 601): start-button tap
...`). `plug` takes a time in seconds only (the game does not read an
empty port, so its reads stop while the gamepad is out).

**A followed script** (round 280, lane 6's round 330 request). With
`HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1` the script reads its file again
every 50 ms from the end of its last whole line, and each line added
becomes a step: a `+TIME` counts from the moment it was read (the first
of the lines read together; the others from the line before, as in the
file), and a time that has passed is made at once. A last line without
its end of line waits until the end comes, so a writer may append a line
in pieces. So a program outside the game can watch the screens and add
`+0 tap a-button` (or `+0r tap a-button`, before the next read) when it
sees the one it waits for. A followed script never ends. The log says how
many steps each new read gave (`... 9.85 s: 1 more steps read (up to line
27)`). This is also the answer to lane 6's round 331 request (a script
file the run reads again as it grows, so a harness that watches the
running game can add the next presses when a level hands over the
controls, at no fixed second, and answer its view test): with the switch
the thread never reaches its "the script ended" line, and lines appended
at any time, long after the last step, become steps. Without the switch
a script ends after its last step, as before, so a run's log still says
when it did.

**Dropping the steps that still wait** (round 295, lane 3's round 401
request). An added line is made at its own time whatever the lines
before it still wait for: `+0` after a `level5 mark` that has not come
yet is made at once, since a followed file's new lines count from the
moment they were read. What a program beside the run could not do was
stop those earlier lines: they were made at their times too, on top of
its own steps, so lane 3's driver counted their ticks and waited them
out. The action `drop` (no words after it) drops them: when it is made,
every step of its pad (the first pad's, or `pad N drop`) from a line
before it that is not made yet is dropped and never made, whatever its
clock, so `+0 drop` and then the program's own lines take the pad over
at once. Two things stay: the release of a press already made (a
dropped release would leave the button down), and the steps of the lines
after it. A drop changes nothing on the pad itself, sends nothing, and
does not plug in a pad that has had no step. Its log line counts what it
dropped and from which lines (`... 13.31 s (line 45): drop (2 steps not
made yet dropped, of lines 42 to 44); a press's release kept`); the
dropped steps get no line of their own. A drop is one step for
`port_gamepad_script_check`. It works in a file that is not followed
too (a script's later part replacing what is left of its earlier one at
a given time).

**Times from the moment a line is read** (round 311, lane 3's request). Of
the lines read together only the first counts its `+TIME` from the read; each
other one counts from the line before. A program that adds lines again and
again cannot know which of them are read together: a lot that comes while an
earlier one still has lines waiting was then late by all the times of that
one, up to 2.2 seconds in lane 3's play. `now` is the moment the script read
the line, whatever stands before it, and `now+0.5`, `now+2r` and `now+30t`
count from it on each of the three clocks. So a lot begins with a `now` line
and goes on with `+TIME`:

    now   drop
    now   stick left 0 1
    +0.4  tap a-button
    +0.6  stick left 0 0

`now mark` does the same for a level: `level` on the line after it is the
next one to begin after the read. In the file as it was at the start `now` is
the script's start. What `+TIME` means has not changed.

`gamepad_script_test.cpp` (106 checks since round 311, on Linux and under
Wine with each C library
DLL) also checks the reads' times (the test makes every read itself, so
it knows their number): a button let go two reads after a step in
seconds, a press held exactly three reads, a tap seen by one read only,
a tap one read after another seen two reads after it, a time in seconds
after a step in reads and two reads after that; and the followed file: a
line added while the script runs, with its `+0.4` counted from when it
was read, a line without its end not read until the end comes, a time
that has passed made at once, and `+0r` before the next read; and that
`plug` in reads, a hold of `0r` and `2.5r` are refused. Since round 295
it checks a drop too (seven checks, 89 to 96): `+0 drop` added while a
press is held and a later step in seconds and a step at the next level
wait keeps the press's release and drops the other two (the later
button never down, the tap not made at the next level's start), and
`pad 2 drop` leaves the first pad's tap and plugs nothing in.

**A second pad, and up to four** (round 283, lane 13's round 243
request, for a second player on the split-screen sign-in). `pad N` (1 to
4) between a step's time and its action gives the step to the gamepad
in port N: `300 pad 2 tap a-button`. Without it a step is the first
pad's, as before. A pad other than the first is out until its first
step, which plugs it into its port (the game sees an insertion at its
next check for device changes, as for the first) unless that step is `plug`
or `unplug` itself. Each pad keeps its own state and its own taps: a tap
waits only for the last tap on its own pad, and goes up once the game
has read that pad's port. The reads that times in reads count are still
the first pad's (the game reads every port with a gamepad in one pass a
frame), so only the first pad's `plug` is refused in reads. The log
names the pad (`... (line 31): pad 2: a-button tap ...`, `pad 2 plugged
in (its first step)`). The ports of the pads a file names are the
script's from the program's start, as the first is: `port_gamepad_claim`
leaves them free (`port_gamepad_script_ports()` in runtime.h gives them
by bit; before the start it reads the file quietly for them), so a
window that claims at the game's first frame takes the next port after
them. A pad named only by lines a followed file adds later is the
script's from then on; if another source holds its port by then, the
script shares it and its log says so.

**Times on the game's ticks, and a level's start** (round 283, lane 3's
round 394 request: the tutorial's look tests begin at about tick 525 of
the second level in every run, at 3 to 17 ticks a second on this
machine, so a time in seconds had to wait to 660 s to be sure). A time or
a hold with a `t` after a whole number counts the game's ticks: its game
time, `game_time` in the game's time globals (`include/globals.h`), which
the game counts from 0 in each level and the script adds up level by
level since its start. `level` is the start of the next level after the
line before was made: the moment the game sets its time globals up for a
new level (the main menu's among them), at that level's tick 0; `levelN`
is the start of the Nth level since the script started (a level the
script starts in counts as level 1), made at once when that level has
begun already. `mark` is an action that changes nothing, a time for the
next line to count from. So `level mark` and then `+525t tap a-button`
taps at that level's tick 525 however slow its frames are; `+30t` after
a step counts 30 ticks from when that step was made (from its time when
that is in ticks too, as `+3r` after a step in reads); `press a-button
90t` holds the button for 90 ticks. A slow frame runs several ticks at
once, so a step is made at the first look at or past its tick, and the
log gives the tick it was made at. A level's end and the next one's
start can both come
between two looks (round 292, lane 3's round 399 request: a watch of the
globals' first byte read it set at every second from 3 s to 520 s, across
two level starts the script did not count, so on a fast load it is clear
for well under the 50 ms between looks). The game's start of a level
(src/unknown_146240.cpp, its function at 0x1465b0) clears every
field and sets the tick rate, the scale and the first byte again, so the
tick count is the one field that always tells: a level also begins when
the tick count goes back to no more than the ticks the game can have run
since the last look. That is its pace (the ticks a second, at +2, times
its speed scale, at +0xc: 30 a second; 30 when the globals give none) over
the seconds since the last look, one tick for the part a frame carries,
and one frame's most, twice the scale held to 1 to 5 (the game's frame
update gives a game that is not on the network's ticks no more), since a
frame's ticks count the time from the frame before it, which may have
begun before the last look: 3 ticks at once, 4.5 after 50 ms, 6 after
100 ms. So 5,697 back to 3 is a new level, whose log line says how it was
counted (the test's: `level 3 began (the game's tick count back to 2 from
1003 in 0.000 s, no more than the game runs in that time: the last
level's end not seen; 1047 ticks counted)`).

**A level begun again from its start** (round 294; lane 3's round 400
and lane 13's rounds 251 and 252 said the count still missed most level
starts). A level with an opening scene begins twice. The game sets the
level up at tick 0, the opening plays, and when it ends the tick count
goes back to the level's first ticks with the first byte set throughout
and the level's scenario unchanged: the play's start lane 3 saw about
216 s after the level after the tutorial began. That is a saved state
restored, not the level set up again. A level set up again shows tick 0
while it loads (levels 2 to 4 below); here the count came back as 1, the
tick the save was made at. The game's revert (the main loop's,
src/unknown_12ba30.cpp) reads the saved game state back over the game
state's memory, and the time globals lie in that memory (the game's
start-up takes them from the game state's allocator), so they come back
as they were saved.

Whether round 292's rule covered the lanes' cases was measured in the
whole game, with lane 3's own script and the game's data (2026-12-19,
two runs side by side to the time limit, 2,150 s, headless; one built
from round 292's files, one from round 294's). Both counted the same
five levels, none missed:

| Level | Round 292's files | Round 294's files | What began |
| --- | --- | --- | --- |
| 1 | 2.27 s, the globals set up (tick 0) | 2.27 s, the same | the menus |
| 2 | 185.88 s, the globals set up (tick 0) | 185.92 s, back to 0 from 5,497 | the first campaign level |
| 3 | 377.68 s, back to 0 from 5,732 | 378.01 s, back to 0 from 5,732 | the second campaign level |
| 4 | 1,348.78 s, back to 0 from 18,651 | 1,360.64 s, back to 0 from 19,624 | the next level, at its opening |
| 5 | 1,563.53 s, back to 1 from 6,416 | 1,575.40 s, back to 1 from 6,416 | the same level's play: the save restored |

Each "back to" line was seen 0.010 or 0.011 s after the look before it
(the script has steps waiting on the game, so it looks every 10 ms), and
level 5 came 214.75 and 214.76 s after level 4, at the opening's tick
6,416 in both. So round 292's rule does count the level changes and
this play's start: the lanes' runs missed them because their trees did
not have round 292's commit yet (lane 3's round 400 and lane 13's rounds
251 and 252 are not its descendants; it reached main with pull request
#2201). Lane 3's "back to 2 to 9" was its own watch's first sample after
the restore; the count itself goes back to 1.

But round 292's rule counts a restored save only by accident of that
tick: it takes a count that goes back to no more than 3 ticks and what
the game runs between two looks, so a save made at a level's tick 1 is
counted (unless the game ran the very most it can between the two
looks), one made at ticks 2 to 4 is counted or not by the look's
timing, and one made later is not. Since round 294 a level therefore
also begins when the tick count goes back into a level's first 30 ticks
(its first second at the game's own pace: to no more than 30 and the
ticks the game can have run since the last look), whatever the look's
timing. Its log line says so (the test's: `level 4 began (the game's
tick count back to 9 from 2000 in 0.000 s, within a level's first 30
ticks: a state saved at the level's start restored, the play's start
after an opening; 3054 ticks counted)`). A level with an opening so
counts twice, at its opening and at its play, in every run alike;
`level mark` and then `+525t` after the second comes at the play's tick
525, since a level step's ticks count from its level's tick 0, not from
the tick the restore was seen at. What it costs: a checkpoint made within
a level's first second and restored later (the player dies before the
next one) counts as a level too, as round 292's rule already counted one
made at tick 1. A tick count that goes back further is a later save
restored: not a new level, its replayed ticks count again, and the log
now says so (the test's: `the game's tick count went back to 600 from
2000 in 0.008 s, past a level's first 30 ticks: a saved state restored,
not a new level (level 4 goes on; 5045 ticks counted)`); the run above
on round 294's files wrote no such line. What the rule still cannot tell: a
frame the game lets run past its most (the network's ticks,
or its unlimited flag) right at a level's start would be read as a
restored state. The script reads the game's tick at each of the game's
reads of a pad and every 10 ms while a step waits on it, and counts the
levels from its start (every 50 ms) when its file has a step timed on the
game or is followed; each level's start is in the log (`... 235.70 s:
level 3 began (the game's tick count set up again; its tick 0 when seen,
6,102 ticks counted)`), and a step on the game gives its level and tick
(`... (line 40, tick 525 of level 3): a-button tap ...`). The runtime
names the game's pointer to its time globals, `g_510c54`, by its
Microsoft name, as port/library names the globals it fills, and defines
it weakly, null: in the game's image the game's own definition (the same
four zero bytes, which the game fills at its start-up) takes its place,
and in a program without the game (the runtime's other tests) it stays
null and such steps never come. Not a weak reference: GNU ld takes a
name with `@@` for a symbol version, and an undefined one stops the link
of every program without the name (round 283's first try; a weak
definition links with GNU ld and lld-link either way, checked in a
scratch program, and either way the game and the script read one
pointer). A GCC-built game names the pointer `g_510c54`, so there the
script's stays null.

`gamepad_script_test.cpp` checks both on each host: pad 2 plugged in by
its first step (an insertion on the second port alone), its tap read on
that port, taps at one time on two pads each seen by its own pad, its
unplug, and a claim before the start given the third port when the file
names pad 2; and, with time globals of its own under the game's name,
`level1` made at once once level 1 has begun, `level mark` made at level
2's start and `+3t` after it not at that level's tick 2 but at its tick
3, `+5t` reached through a level that goes back to an earlier tick (from
1,003 to 1,001: not counted as a new level), a `level` step made when the
tick count goes back to 2 from 1,003 with the first byte set throughout
(level 3, its last level's end not seen), a `level mark` made when it
goes back to 9 from 2,000 (level 4: a save made at the level's start
restored) and `+11t` after that mark made at that level's tick 11, not 11
ticks after the restore was seen, a `level` step not made when it
goes back to 600 from 2,000, and the refusals (`pad 5`, `pad` with no
number, `level0`, `+level`, `2.5t`, the first pad's `plug` in reads, a
mark with more words): 89 checks on each host (83 before round 294).

**Who owns the first port.** While `HALO2_PORT_GAMEPAD_SCRIPT` names a
file that can be opened, the script owns the first port from the
program's start: `port_gamepad_claim` never hands it out, so the window's
keyboard and mouse, which claims the lowest free port at the game's first
frame (before `XInitDevices` starts the script), gets the second port and
can no longer hide the script's presses (lane 4's round 350; settled with
lane 8's window by this rule). A file that cannot be read is reported and
no gamepad is plugged in. Since round 281 (lane 8's round 329 request) the
rule is one call, `port_gamepad_script_port()` (host_input.h): 0 while the
file can be opened, -1 when it cannot (or no file is named), the answer
fixed by the start once `XInitDevices` has started the script; the claim
asks it, so a file that cannot be opened leaves its port to a claim (before,
the first port stayed empty), as the window's own copy of the rule
(`port_window_script_port`) already had it, and the window can ask the call
instead. The script also keeps its own copy of the file's name from its
start, so a later change of the variable (on Windows, `_putenv` frees the
old value) leaves a followed file's reads alone.
`port_gamepad_script_check(path)` (host_input.h) reads a script without
running it: its number of steps, or -1. The same lines a person would
press on lane 7's `port/link.py --press` timeline work here, with no extra
host file.

With the game's data on `d:` the menus answer at the software pixel
stage's pace (under one frame a second in a headless run; the frame is
the menu's world view and its windows), and a press that comes
while a screen changes is lost, so a fixed timeline that works in one run
can fall a screen behind in the next. What reached the first level
(2026-12-12): `start-button` at 8 s (held 6 s), `a-button` at 50 s (a new
profile), `start-button` at 100 s and 120 s (the name keyboard's focus to
done), then `a-button` every 30 s from 140 s (held 3 s): in these menus
each press only moves forward, and the level was loading by 300 s.

The X and Y choice follows the Xbox pads' driver, which
reports the console-style X as `BTN_X`; drivers that name the face buttons
by position need the swap.

## Choices where the game's code shows no value

- **Tick count:** milliseconds since the runtime first read the clock (it
  wraps after 49.7 days, as a console's does after its start).
- **Waits with a limit** count on the steady clock (round 308), so setting
  the PC's clock cannot make one longer. Host code of the other folders has
  the same calls on Windows, `pthread_cond_clockwait` and
  `pthread_mutex_clocklock`.
- **Performance counter:** the host's monotonic clock in nanoseconds
  (frequency 1,000,000,000); function_2da0f0 needs only the rate.
- **Debug output:** the host's standard error.
- **Threads:** a stack of at least 1 MB (the game asks for 0x4000 bytes,
  sized for the console's library); the priority is kept but has no host
  effect.
- **Errors the game never compares:** bit 29 set with the host's errno in the
  low bits (`PORT_ERROR_HOST`), so a log shows the cause.
- **File sharing modes** are not enforced: the game handles a sharing
  violation but never relies on one happening. On Windows the runtime
  opens the game's files so that others may read, write and delete them
  (round 299), which is Linux's rule.
- **File times** count 100-nanosecond units (start_prompt_screen.cpp shows
  that) from 1601-01-01 UTC. A file's last write time is the host's own cut
  to that unit, never rounded up, on Linux and on Windows alike (round 298:
  the Windows build gave whole seconds until then, so one file had two
  times to the game's two builds, and the game, which compares its font
  table's time exactly with the one in its preferences, copied its fonts
  again at each change of build; lane 7's round 340. One kept folder
  played by the Windows, the Windows, the Linux and the Windows build in
  turn: after the first run none copies a font, where with the whole
  seconds the third and the fourth each wrote the eight fonts, their
  table and the preferences again). SYSTEMTIME's two words the game never
  reads (+4, +0xe) get the weekday and the milliseconds.
- **Attributes:** a folder is FILE_ATTRIBUTE_DIRECTORY and anything else
  FILE_ATTRIBUTE_NORMAL; SetFileAttributesA changes nothing on the host.
  A file the host has marked read-only is deleted all the same, on both
  hosts.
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
  ends the program through `exit` with status 0, saying so on the standard
  error with the launch data's first four words as function_2238f4 fills
  them for the dashboard (round 278, lane 13's request: the end was
  silent), and since round 280 (lane 13's round 241 request: why the
  online settings choice ended its run) the page the reason names, by
  function_2238f4's table of the game's six pages
  (`include/dialog_callbacks.h`): `port runtime: the game asked for the
  dashboard (reason 9, context 1, parameters 2 3): its online menu page;
  the port has no dashboard, so the program ends through exit with status
  0`. The game asks for the main menu page after a "no" to the legal text
  and when its settings changed (`unknown_213760.cpp`), the network
  configuration page from the network problems dialog's troubleshooter
  and the online menu page from its own choice (`dialog_callbacks.cpp`),
  and the new account sign up page from the profile screen
  (`unknown_24ae45.cpp`). test.py checks the line in the console test's
  run.
- **Saved games:** each save is a folder named by 8 hex digits in the root's
  drive, with its display name in `savename.port` beside the game's files.
  A new save takes the first free number. The search (`XFindFirstSaveGame`,
  `XFindNextSaveGame`) hands the saves out in the order of their folders'
  names, since round 296 (lane 14's round 265 question): the game lists a
  drive's profiles in the order the search gives them (function_2163d0
  sorts by that place), and the host's own order of a folder's entries
  differs between hosts, so one drive listed its profiles in one order on
  Linux and in another under Wine. By name is the order the saves were made
  in, except that a number a delete freed is taken by the next save made.
  The search reads the root's saves at its first call; a save made or
  deleted while it is open is not seen by it. Of two folders with one
  display name (which the runtime never makes), the first by name is the
  one the game opens or deletes. The console test makes twelve saves named
  in the reverse of their making, deletes the fifth, makes one more (it
  takes the freed folder) and checks the order: with round 295's search
  the host gave `0000000A` first.
  A save is made whole or not at all (round 300): with no room for another
  open file, a full disk or a buffer too short for its path, the call
  fails and nothing of the save stays; before, a folder without a name
  could stay, or a second save of the same name be made beside one that
  could not be read just then. One save is made or deleted at a time, so
  two threads that ask for one new save get the same one.
  Since round 350 the same holds for a program that ends in the middle and
  for a file another program holds. A folder with no display name, or an
  empty one, is no save, so a half-made one is not listed; it stays, does no
  harm, and the next save takes the next number. The name is on the disk
  before the call returns, as the game's own files are once it has flushed
  them. When it does not get there (a full disk may say so only then), the
  call fails and nothing of the save stays. A delete takes the display name
  first: one that ends half way leaves no save and a free name (before, the
  game's file could go first, and then the game did not list the save and
  yet its name was taken), and one that cannot take the name away leaves the
  save whole. While the display name of a save (a folder of 8 hex digits)
  cannot be read, no new save is made that might have the same one. The
  console test checks each, and a scratch program killed at 600 moments as
  it made and deleted saves left no nameless and no half-deleted save in the
  list (round 300's: 6,053 sightings and 41).
  Since round 303 the same holds between two copies of the port on one
  drive's folder: each save call (make, delete, search) locks the root's
  folder against other programs while it runs. On Linux the lock is on the
  folder itself (`flock`), on Windows a hidden file in it
  (`port~saves.lock`), opened so that no other program can open it and
  gone with its handle. The system lets go the lock of a program that
  ended. A lock held longer than 2 s (its program was stopped in the
  middle of a call) is waited for that long, and then the call goes on
  without it, as it does on a drive that cannot be locked. The game's own
  files inside a save have no lock; since round 308 a second copy on the
  same drives does not start ("When a drive fails"), so this matters only
  where one save folder is given to two sets of drives
  (`HALO2_PORT_DRIVE_U`). A display name whose read fails (a bad disk)
  now also stops a new save, as one that cannot be opened does; before, it
  counted as no name.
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
  another backend calls `port_gamepad_connect`, or a script plugs one in);
  memory units: none.
  XInputGetState fails with E_FAIL, the one failure function_124c00's
  SUCCEEDED test sees.

## What the host cannot give, or the port does not yet

- **The physical memory block at 0x80061000.** The game uses physical address
  a at a | 0x80000000 (physical_memory_malloc_low), so XPhysicalAlloc maps its
  49 MB block at that fixed address. The runtime reserves the range at
  start-up, so nothing the program maps later takes it, and starts the
  program again where something is there already ("The fixed places"). On
  Windows the reservation
  is in two parts, so the graphics memory's twin block can take its last
  64 KB unit ("One block at two addresses"). A 32-bit Windows has no such
  address at all: the runtime then says that the game needs a 64-bit one
  (round 299).
- **Memory for written code where the host forbids it.** A Linux host
  whose security rules refuse memory that is writable and runnable at
  once gives `port_host_code_memory` nothing, and so may a Windows process
  that has given up the right to make such memory; the graphics folder's
  written code then stays off and its loops run ("Memory for instructions
  written at run time"). Not seen on the hosts the port has run on.
- **An address nobody else may have.** Neither host promises one: a library
  or a mapping can sit in a fixed place before the program's first
  instruction. The runtime answers with a new start, which has always
  helped so far ("The fixed places"). Something that sits there in every
  start stops the game, with a line that names it.
- **Gamepads:** the backend reads the kernel's gamepad layout, and pads
  whose driver reports another layout through a line in SDL's mapping
  format (since 2026-12-14, "Maps for pads with another layout"; no line
  ships with the port: the user gives them, from the library's community
  database or their own, and no real pad was tried with one). The
  rumble the game asks for goes to the device's force feedback since
  2026-12-14 ("Rumble" under "Gamepads"), tested against a stand-in device
  only. No device could be tested here: the tests feed the backend a pipe
  or a socket, and the device search is not tested on a real device.
- **Keyboard and mouse** need the window (the graphics backend's).
- **Gamepads on Windows:** the backend reads only gamepads the system's
  gamepad library knows (four at most; other kinds of device need a
  backend of their own), and has not been tried with a real one: this
  host has none, and Wine's library reports none.
- **The rumble at the program's end:** the runtime stops every motor when
  the program ends through `exit` (since 2026-12-13), and on Windows
  Ctrl+C and the console's other events end it that way (the start-up's
  handler); on Windows the start-up's crash report and its time limit
  stop them too (2026-12-14), and so does its console handler on a second
  Ctrl+C and before the exit-time functions after the console's closing,
  a log-off or a shutdown (2026-12-16), and the crash filter's own thread
  after a stack overflow (round 287; under Wine, where until then an
  overflow ended the program with no handler run). On Windows a process
  ended from outside leaves them as they were. On
  Linux every way out stops them: the kernel erases the effects a file
  owns when the file is closed, as it is when the process ends ("Rumble"
  under "Gamepads"; the kernel's documented rule, not measured here).
- **Ctrl+C on Windows itself** has not been tried: the handler is tested
  under Wine as far as Wine goes ("The program's start on Windows" says
  what that leaves out). On Linux Ctrl+C ends the program by the
  system's default, without the exit-time functions; the Linux gamepad
  backend's motors stop all the same, since the kernel erases its effects
  when the process's files are closed, so Linux needs no handler for
  them. The port's other exit-time functions are skipped there too (the
  sound device's close with the frames already rendered, the frame
  file writer's last frame, the Vulkan backend's stop, the push buffer
  recorder's file, the voice sound's end), and the window's close button
  ends a Linux run the same way. A handler for that belongs to the Linux
  start-up (`port/link/start.cpp` and `port/link/time_limit.c`, whose
  thread already ends a timed run through `exit` from a signal), asked
  of lane 7 on 2026-12-16; `port_host_interrupt` already runs a handler
  the program sets.
- **A stack overflow on Linux** (round 290, "A stack overflow on Linux")
  is reported only on a thread with an alternate signal stack. The main
  thread, the game's threads and the gamepad threads have one from the
  runtime, and in `port/link.py`'s images every thread the image's
  thread start sees has one and lets the fault signals in
  (`port/link/thread_start.c`): the port's own code's since lane 7's
  round 335, and a host library's (the graphics driver's, the sound
  server's client's) since its rounds 336 and 337 (the host Vulkan
  device starts 65 of its 66 threads with three fault signals blocked,
  which would have ended the process at such a fault with no handler
  run). Left with none: the C library's own helper threads, started past
  that thread start, which block every signal (none in the port's runs),
  where an overflow still ends the process by SIGSEGV with nothing
  written, and the threads of a program linked another way that do not
  call `port_host_fault_stack` themselves. The run image's own report is
  whole at an overflow since lane 7's round 333.
- **Console programs** (the demo player, the downloader) cannot be launched.
- **Downloading content** needs Xbox Live (lane 14's stubs): the port only
  finds content already on the host.
