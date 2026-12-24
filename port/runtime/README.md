# The port's runtime: system services

`port/runtime/` is native code behind the system calls the game makes: the
clock, threads and waits, the last error, files and searches, file times,
memory, the console's settings, launching, saved games, save signatures and
input devices, with gamepad backends for Linux and Windows. It also has the
program's start on Windows, what a player on either system starts (`play.sh`,
the two PC checks), the log, and the layer that lets the port's other host code
build for Windows. Graphics, sound, networking and the window are in folders of
their own, and the C library is in `port/compat/`.

Each call is written from what the game's own callers pass and test (each
file's opening comment names them); none is written from the console's library.

| You want to | Read |
| --- | --- |
| build and test the runtime | "Building and testing" |
| know which file has a call | "The calls, by family" |
| call the runtime from the port's own host code | "C calls for the port's host code" |
| change a setting | "Settings"; every setting of the port is in [port/README.md](../README.md) |
| find a player's files and saves | "Console paths", "Saved games" |
| know why the game did not start | "The fixed places", "When a drive fails", "On a Linux desktop" |
| drive the game without a gamepad | "A scripted gamepad" |
| build host code for Windows | "On Windows: the runtime's own names", "The host layer for the port's other folders" |

## Building and testing

    python3 port/runtime/test.py                 # every family
    python3 port/runtime/test.py --family files  # one family (its name or its file)
    python3 port/runtime/test.py --compat DIR    # with another compiler layer
    python3 port/runtime/test.py --windows --wine                              # as Windows programs
    python3 port/runtime/test.py --windows --wine --windows-library ucrtbase   # over the other C library
    python3 port/runtime/settings_test.py        # the settings against the READMEs, one second
    python3 port/runtime/linux/test.py           # play.sh and check-pc.sh on made-up PCs
    python3 port/runtime/pc_check.py --test      # check-pc.exe with faults put in

They need Python 3 and clang and run from the repository's root; the Windows
forms also need `lld-link` and Wine. Run `pc_check.py --test` with no
other Wine program beside it.

`test.py`:

1. builds every `port/runtime/*.c` for the host (`clang --target=i686-linux-gnu
   -std=c99 -O1 -mstackrealign -D_FILE_OFFSET_BITS=64 -D_TIME_BITS=64 -msse2
   -mfpmath=sse -Iport/platform`), as `port/link.py` does. `-mstackrealign` is
   needed: the game keeps its stack 4-byte aligned, as Microsoft's ABI does,
   and host code may assume 16;
2. checks that every `_Name@N` the runtime defines is a name the game's source
   uses and the symbol a game object references;
3. builds each family's test (`*_test.cpp`) the way a game object is built,
   links it with the runtime and runs it with a fresh folder of its own under
   `build/port/runtime/root/`, eight families at a time;
4. counts, for each call, the checks that pass. The result is in
   `build/port/runtime/summary.txt`.

A run whose checks all pass and which ends with the wrong status, or before its
last line, is a failure too.

**Every setting has its word.** `settings_test.py`, which a run of every family
includes, goes through the code of all of `port/` for the environment names it
reads. Each needs a row in [port/README.md](../README.md), "Settings", or a word in
the README of the folder that reads it, and each row there needs code that reads
its name. Names that begin with `HALO2_PORT_TEST_` belong to the test programs and
need neither. Rows that are there before their code stand in its list `TO_COME`.

**No test writes into a folder of the user's.** `test.py` starts each test with
none of the port's settings from outside and none of the variables that name
the user's own folders. And the first call of every test (`test_root.h`) looks
at the root and at each drive a setting maps: a folder that is not the test's
own ends it with status 9 before it has written anything. To start a test by
hand, put a file named `a test may write here.txt` into its root. Both guards
are tested at each run.

**The game's own code on the runtime.** `game_files_test.cpp` runs the game's
file layer, `game_input_test.cpp` its input layer with a stand-in event device,
and `game_async_test.cpp` its task queue with its worker thread. They need the
compiler layer's headers and are reported as skipped without them.

**Linking the game:** build the `*.c` files as above and link their objects with
the game's; leave the tests out. `port/link.py` does it.

### The tests

| Test | What it tries |
| --- | --- |
| `clock_threads_test.cpp`, `times_test.cpp` | the clock, threads, mutexes, semaphores, waits; the file times |
| `files_test.cpp`, `game_files_test.cpp`, `game_async_test.cpp` | files, searches, two handles on one file, times to 100 ns; a user Windows names no folder for; the game's file code |
| `memory_test.cpp` | blocks, the physical memory, one block at two addresses, written code |
| `places_test.cpp` | something put into a fixed place before the program's first instruction |
| `console_test.cpp` | settings, saved games, two copies at one save, signatures, launching |
| `drives_test.cpp` | a full disk, a forbidden folder, a drive pulled out, a second copy, one folder for several drives; what the player is told when the game wants room for a save |
| `finish_test.cpp` | the program's end in the middle of a save |
| `saves_test.cpp`, `saves_test.py` | a save, its first one and a new name for one: the program ended at each call of the host, the disk full from each call on, a name another program holds, ends at any moment (`test.py --kills N`: how many) |
| `log_test.cpp` | the log's length, two threads writing, a crash in the middle of a cut |
| `player_test.cpp` | Linux: a start with no terminal, the log, the messages, the folder of the saves |
| `input_test.cpp`, `game_input_test.cpp` | the four ports, taps between two reads, rumble; the game's input code |
| `gamepad_test.cpp`, `gamepad_map_test.cpp` | the Linux backend with stand-in devices; maps; which port a pad gets |
| `gamepad_windows_test.cpp` | the Windows backend with a stand-in library: every place of the sticks and the triggers; the motors on each way out; pads the library does not know |
| `gamepad_range_test.cpp` | Linux: five kinds of pad at every place of their sticks and triggers, through the game's own dead zone and stick shaping, held against the console's pad |
| `gamepad_script_test.cpp` | the scripted gamepad |
| `sse_fixup_test.cpp`, `linux/sse_refused_test.c` | every form of an aligned move; a stack overflow; the interrupt; a system that refuses the calls the fix-up reads memory with |
| `namesakes_test.cpp` | the calls Windows exports under the same names |
| `host_review_test.cpp` | edges: a handle closed during a call on it, an empty path |
| `windows/host_layer_test.c` | the POSIX and C calls for host code, on both systems, and over a Windows as strict as its documents (`windows/strict_system.c`) |
| `windows/start_test.c` | the Windows start in some thirty modes, for each C library |
| `linux/test.py` | `check-pc.sh` on made-up PCs, `play.sh` with a stand-in game, in each shell the host has |

The Linux tests also run as Windows programs, but for the ones that need a Linux
event device or a Linux desktop. Tests tell the systems apart by `__ELF__`: the
game's msvc-elf target defines `_WIN32` on Linux too.

A new check should be seen to fail: put the fault back in a scratch copy and run
the test.

**For Wine's sake.** Tests run with `HALO2_PORT_GAMEPADS=0` unless they are the
gamepad's; their output goes to files, since Wine's background services would
hold a pipe open; and a program should not end while a thread it started is in
its first or last steps, or Wine may lose its exit status. The tests never stop
a Wine process.

`windows/run_program.py` starts one of the port's Windows programs under Wine
with a time limit that reaches it. At the limit it asks the window to close, then
sends Ctrl+C, and it names what still runs; it kills nothing. The program
is looked for in the folder it is to run in, too:

    python3 port/runtime/windows/run_program.py --seconds 300 --out DIR --folder DIR -- play.cmd

## How the game's objects find the runtime

The game's objects use the Microsoft ABI, and every system call the game makes
is a standard call, referenced as `_Name@N`: an underscore, the name, `@` and the
bytes of arguments. The runtime's function takes that spelling as its assembler
name:

    PORT_EXPORT(GetTickCount, "_GetTickCount@0");
    DWORD WINAPI port_GetTickCount(void) { ... }

`PORT_EXPORT` (`runtime.h`) declares `port_<Name>` with the type of the platform
header's `<Name>`, so a definition that disagrees with the header does not
compile. The calls the game declares itself are declared in `runtime.h` as the
game writes them. Plain C names keep their spelling on both sides.

## The calls, by family

| Family | File | Calls |
| --- | --- | --- |
| clock and threads | `clock_threads.c` | GetTickCount, QueryPerformanceCounter, QueryPerformanceFrequency, OutputDebugStringA, SwitchToThread, Sleep, GetCurrentThreadId, CreateThread, SetThreadPriority, CreateMutexA, ReleaseMutex, CreateSemaphoreA, ReleaseSemaphore, WaitForSingleObject |
| errors | `errors.c` | GetLastError, SetLastError |
| handles | `handles.c` | CloseHandle |
| files | `files.c`, `paths.c` | CreateFileA, ReadFile, WriteFile, SetFilePointer, SetEndOfFile, GetFileSize, FlushFileBuffers, DeleteFileA, GetFileAttributesA, SetFileAttributesA, GetFileAttributesExA, CreateDirectoryA, RemoveDirectoryA, GetDiskFreeSpaceExA, XGetDiskClusterSize, XMountSecondaryUtilityDrive, FindFirstFileA, FindNextFileA |
| times | `times.c` | GetSystemTimeAsFileTime, GetLocalTime, CompareFileTime, FileTimeToLocalFileTime, FileTimeToSystemTime |
| memory | `memory.c` | VirtualAlloc, VirtualFree, XPhysicalAlloc, XPhysicalProtect, MmFreeContiguousMemory, GlobalMemoryStatus, XMemAllocDefault, XMemFreeDefault |
| console | `console.c` | XGetLanguage, XGetVideoStandard, XGetVideoFlags, XGetGameRegion, XGetAutoLogonFlag, XGetLaunchInfo, XLaunchNewImage, XLoadSection, XFreeSection, XSaveFloatingPointStateForDpc, XRestoreFloatingPointStateForDpc, XCreateSaveGame, XDeleteSaveGame, XFindFirstSaveGame, XFindNextSaveGame, XFindClose, XFindFirstContent, XFindNextContent, XCalculateSignatureBegin, XCalculateSignatureUpdate, XCalculateSignatureEnd |
| input | `input.c` | the start of the devices; which were plugged in or out since the last question; a gamepad opened and closed, what it can do, its state, its vibration |

Files with no game name of their own:

| File | What it is |
| --- | --- |
| `gamepad_evdev.c`, `gamepad_windows.c` | the gamepad backends of Linux and Windows |
| `gamepad_script.c` | the scripted gamepad |
| `drives.c` | what is wrong with the drives' folders, in words; the lock against a second copy |
| `player.c` | Linux: a start with no terminal, the log, the message windows; both: the lines for the player, the log's length |
| `sse_fixup.c` | the aligned SSE moves; Linux's crash line and stack overflows |
| `places_windows.c` | Windows: the new start that gets the fixed places |
| `start_beside.c` | Linux: a double click on the program starts `play.sh` |
| `older_linux.c` | three calls of the C library by names an older Linux has |
| `host_windows.h`, `host_windows.c` | the POSIX and C calls of the port's host code, on Windows |
| `windows/start.c`, `windows/start_msvcrt.c`, `windows/start_ucrtbase.c` | the program's start on Windows, and each C library's part of it |
| `pc_check.py`, `windows/pc_check.c` | `check-pc.exe` and its list for a person |
| `linux/play.sh`, `linux/check-pc.sh`, `linux/folder.py` | what a player on Linux starts, and the script that makes the player's folder |

## C calls for the port's host code

Plain C with the C calling convention marked on each call, and no platform type,
so host code and game objects can include the headers alike. Each header's
comments have the details.

| Header | Call | For |
| --- | --- | --- |
| `host_paths.h` | `port_host_path(console_path, host_path, size)` | a console path as a host path: 0, or -1 with `errno`. The compiler layer's `fopen` uses it, so a C stream and CreateFileA find the same file |
| | `port_host_saves_rest()` | the milliseconds since a file or folder of a save was last done; 0 while one is being written, -1 where none was |
| `host_input.h` | `port_gamepad_connect`, `_disconnect`, `_claim`, `_set_state`, `_rumble` | an input backend: a gamepad in one of the game's four ports, its state in the game's terms, the rumble the game asked for. A claim never gives a port that a script owns |
| | `port_gamepad_device(port)` | the port's gamepad is a real one, read as the console reads its own ("A quick tap between two reads") |
| | `port_gamepad_backend_calls(before_read, send_rumble)` | a call before each read of a port, so the game reads the device as it is then, and one that sends the motor speeds |
| | `port_gamepad_port_calls(port, before_read)` | a call before the reads of one port alone, for a source that lives beside a backend, such as the window's keyboard |
| | `port_gamepad_beside(...)`, `port_gamepad_state_read(port)` | a keyboard that plays in a gamepad's port beside it; whether the game has read the port's newest state |
| | `port_gamepad_lend(...)` | the state of a keyboard with a port of its own, which a fourth gamepad comes into |
| | `port_gamepad_stop_rumble()` | all motors off, for good. The runtime calls it as the program ends through `exit` |
| | `port_evdev_attach(fd)` | Linux: hands the backend an open stream of input events |
| | `port_windows_gamepad_library()`, `port_windows_gamepads_motors_off()` | Windows: the library that was loaded; the motors off with no lock taken, for a crash |
| | `port_gamepad_script_check(path)`, `port_gamepad_script_port()` | a script's number of steps, or -1; the port the scripted gamepad has, or -1 |
| `host_memory.h` | `port_host_map_twin`, `port_host_unmap_twin` | "One block at two addresses" |
| | `port_host_places`, `port_host_places_again`, `port_host_place_holder` | "The fixed places": the list, how often the program started again and why, what sits in a range |
| | `port_host_physical_protect_call(call)` | a call when part of the game's physical memory has a new user, so host code can drop its copies of what was there. On the game's thread, with no lock held |
| | `port_host_code_memory`, `_free`, `_name` | "Memory for instructions written at run time" |
| `host_player.h` | `port_host_player_say(prefix, text)` | a line the player must see: on the standard error, and in a message window where nobody reads that. It waits for nobody; any thread may call it |
| | `port_host_player_note(prefix, text)` | the same line with no message window |
| | `port_host_player_unread()` | 1 where nobody reads the standard error |
| | `port_host_player_no_window(why)` | the window could not be opened ("No window to open") |
| `host_faults.h` | `port_sse_fixup_install()`, `port_sse_fixup_moves(places)` | the fix-up in front of whatever handles faults; its counts. Code that sets a SIGSEGV action of its own calls the first again after it |
| | `port_host_fault_stack()` | Linux: a signal stack for the calling thread. **Host code calls it first in each thread it starts with `pthread_create`** |
| | `port_host_interrupt()` | ends the run as Ctrl+C does |
| `host_wave.h` | `port_host_wave_calls(library)` | Windows: the system's calls for sound in and out, loaded once for the sound output and the voice headset |

The game's text mode is binary on both systems: `"r"` keeps a carriage return
before a line's end, and the game's reader strips it.

## Settings

The ones the runtime's console calls answer with, and the runtime's own. The
drives, the gamepads and everything else are in [port/README.md](../README.md),
"Settings".

| Variable | What it sets | Default |
| --- | --- | --- |
| `HALO2_PORT_LANGUAGE` | the game's language, 1 to 9, in the game's order | the system's: on Linux `LANGUAGE`, then `LC_ALL`, `LC_MESSAGES`, `LANG`; on Windows the language of its own windows; else 1, English |
| `HALO2_PORT_VIDEO_STANDARD` | the television standard; 3 is the 50 Hz one | 1 |
| `HALO2_PORT_VIDEO_FLAGS` | the console's video settings, as bits: 1 wide, 8 progressive, 0x10 kept and never read, 0x40 60 Hz on the 50 Hz standard | 0 |
| `HALO2_PORT_GAME_REGION` | 1, 2, 4 or 0x80000000 | 1, North America |
| `HALO2_PORT_LAUNCH_DATA` | the text a title is launched with | none |
| `HALO2_PORT_AUTO_LOGON` | 1: sign in automatically | 0 |
| `HALO2_PORT_KEEP_COPIES` | `1`: the copy of the menu's map stays from start to start ("Console paths"); for test runs | off |
| `HALO2_PORT_LOG` | `0`: no log of a start with no terminal, and no message windows | on |
| `HALO2_PORT_LOG_MB` | how long the log may get, 1 to 2000 MB; `0`: no limit | 8 |
| `HALO2_PORT_WINDOW_NEEDED` | `1`: with no window the program ends with status 4; `0`: it goes on | `1` where nobody reads its lines; `play.sh` sets `1` |
| `HALO2_PORT_SSE_FIXUP` | `0`: aligned moves fault as they are | on |
| `HALO2_PORT_FAULT_STACK` | Linux, `0`: no signal stacks, so no word of a stack overflow | on |
| `HALO2_PORT_DATA_CHECK` | `1`: look at the folders and the player's files, and end | off |
| `HALO2_PORT_WINDOWS_SECONDS` | Windows: end after so many seconds, with status 5 and every thread's place | none |
| `HALO2_PORT_WINDOWS_STACK_WORDS` | Windows: how many words of each stack such a list has, up to 4,096 | 256 |
| `HALO2_PORT_WINDOWS_PLACES_FILE` | Windows: a file whose appearance asks for that list | none |
| `HALO2_PORT_WINDOWS_NEW_THREADS` | Windows, `1`: a line as each thread begins and ends | off |

## Handles

A handle is an index into one table of 4,096 entries, given as `0x1000 + 4 *
index`, so it is never one of the two values the game takes for failure. Files,
searches, mutexes, semaphores, threads, signatures, saved-game searches and input
devices share the table, because the game closes files and searches alike.

- Each CreateFileA opens the host's file anew, so two handles on one file have
  positions of their own, and each sees at once what the other has written.
- A handle may be closed while another thread is in a call on it. It is no handle
  from then on, but its object stays until that call ends. A call takes an object
  with `port_handle_hold` and gives it back with `port_handle_drop`.
- A closed handle's value comes back only after the rest of the table, so a stale
  one fails and does not reach what was opened next.
- With the table full, or no place for another open file, an open fails and leaves
  the disk as it was.

## Console paths

The game names files by console paths (`d:\maps\%s.map`, `z:\preferences.dat`,
`t:\`, `n:\sgf`, `u:\` for saves):

| Console path | Host path |
| --- | --- |
| the root, Linux | `$HALO2_PORT_ROOT`; else `$XDG_DATA_HOME/halo2-port`, where that is a whole path; else `$HOME/.local/share/halo2-port`; with no `HOME`, the home in the system's list of users; for a user with no home at all, `.local/share/halo2-port` in the folder the program is in, which one line says |
| the root, Windows | `%HALO2_PORT_ROOT%`; else `%LOCALAPPDATA%\halo2-port`; where that variable is missing, the folder Windows itself names for it; where Windows names none, `halo2-port` in the folder the program is in, which one line says. `play.cmd` sets the first |
| drive `X:` | `<root>/x`, or `$HALO2_PORT_DRIVE_X` |
| a path with no drive | on `d:`, the title's own drive |
| `\`, `.` and `..` | `/`; dropped; one level up, never above the drive's folder |
| a name that is not there as it is written | the name in that folder that matches it without regard to case |
| an empty path | nothing: a path that is not found |

`linux/play.sh` and `linux/check-pc.sh` have the same rule for the root; change
all three together.

- A folder that cannot be listed (no right to read it, no room for another open
  file) fails with that error, and not as a missing file.
- A drive's folder is made the first time a path on it is used, but for two: one
  that `HALO2_PORT_DRIVE_D` names, which is the player's own copy of the game, and
  one that was there while the program ran and has gone (its disk was pulled out).
- **Each start begins without the copy of the menu's map** (`n:\cache002.map`, `port_menu_copy_remove`), as a real console's opening
  shows: with no copy the game copies the map behind the opening film and opens it afterwards, so menu and music fade in after the
  film (`map_request_and_wait`); with a copy both run unseen behind it (`main_play_intro_movie`). The copies of the levels stay, so a
  level played before loads faster; whether a console's start finds them is not known.

## Saved games

A save is a folder of `u:` named by 8 hex digits, with its display name in
`savename.port` beside the game's own files. A new save takes the first free
number, and a search gives them in the order of their folders' names, so the game
lists the profiles in one order on every system.

- **Whole or not at all.** The game writes a save's file over the old one. The runtime
  gives it a file beside that (`NAME.port-new-NUMBER`), puts it on the disk as the game
  closes it, and renames it to `NAME.port-whole`, from where on it is the save, and then
  to `NAME`. So a crash, a program ended in the task list or a power cut leaves the save
  before or the new one. A name another program holds is tried again for a second, and
  then the whole file is copied into the old one's place.
- **A new name.** The game makes a new save, deletes the old one, and only then writes the
  new one's file. The runtime keeps the old one, without its name (`savename.old-` and the
  new folder's number), until the new file is whole. After an end in between the old save
  has its name back at the next start.
- **A new save that cannot be made** (a full disk, no room for another open file) leaves
  nothing, and the game says so. A delete takes the name first and finishes at the next
  start when it was cut off.
- **A full disk.** The game does not say when a campaign could not be saved: its screen
  shows the same words. So the runtime keeps the room for one more campaign beside the
  saves (`port~saves.room`, 4 MB) and gives it up when a save finds none. The old save's
  room then takes its place. It never takes the 4.6 MB that the game wants to find free
  as a player signs in, so a disk with 4.6 to 8.8 MB free has none. Where there is none
  and the disk is full, a save is written over the old one in place: gathered in memory,
  and in one go as the game closes it. Only an end in that write costs the save.
- **One call at a time.** Making, deleting and searching lock the folder against
  the program's other threads and against other programs. A lock held for longer
  than two seconds is not waited for any further.
- **Leftovers.** A save that a program ended in the middle of making is not listed, and
  its name is free. The start takes away each folder of `u:` that is named as a save, has
  not changed for a day and holds nothing of the player's: a name, a picture, files that
  are empty or all zeros, or a new name's copy of another save's campaign. (A day, since a
  folder kept the same on two PCs may get a save's name long before its files.)
- **Downloaded content** is found, not downloaded: each folder in `content` on
  `t:` is one package (a map pack: its maps with their `patch.lvl`), and its
  display name is the folder's name.
- **Signatures** are SHA-1 of a fixed prefix, the non-roamable flag and the data.

A save whose bytes the disk itself has spoiled is listed, and the game calls it damaged
and offers to delete it. One whose name is spoiled is not listed, and its files stay.

## The program's end

- **A save under way is waited for** (`port_files_finish` in `files.c`): until no call that
  writes one is running and none has ended in the last 250 ms. After one second no other
  thread may begin a new one; after three the program ends whatever is under way, since
  Windows gives five after its text window was closed, and the save before stays ("Saved
  games"). That holds for the window's close, Ctrl+C and the game's own end.
- **The motors stop**, on every way out ("Rumble").
- **On Windows no library is told of the end** (`port_end_process` in
  `windows/start.c`), since one that waits for a thread of its own would keep the
  program for ever. A function of the port's own for the end has 15 seconds; then
  the process ends and says so.
- **The dashboard.** The port has none. When the game asks for it the program ends
  through `exit` with status 0, since the game does not go on after that call. One
  line says which page the game wanted. A second one is for the player, in a message
  too: what the game wanted the page for, and what to do instead. For the page that
  makes room for saves that is the next part's.

Exit statuses are in [port/README.md](../README.md), "When something fails".

## When a drive fails

The console's drives are always there and the game's alone, so the game has few
words for one that fails, and on a PC they are the wrong ones. `drives.c` writes
the true reason: one line that begins `port runtime: drives: `, on Windows in the
text window too, on Linux in a message window where nobody reads the lines.

| What happens | What the game shows | The line says |
| --- | --- | --- |
| the disk is full | a dirty or damaged disc, and the program ends; a checkpoint that finds no room is not mentioned, and a death then begins the level anew | that it is full, and at the start how much room there is and how much the copies of the maps may still take |
| the drives' folder may not be written to | the same | the folder, and what to do |
| the profiles' folder may not be written to | too many profiles | the folder, and that the game's reason is not the true one |
| the folder of the game's files goes away | problems reading the disc; that map is not tried again until the next start | that the folder is no longer there |
| too little room for a save, and the player takes the game's offer to make some (its first choice) | nothing more: the program ends | which folder's disk is full, how much the game wants, how much is free and missing, and how many saves lie there and their size |
| the same page, for as many saves as the game can list (4,096) | the same | their number, and how to get rid of some |
| another copy of the game has one of the folders | nothing: this copy ends with status 2 | which folder, and which setting gives this copy another one |

Each reason is said once for the game's files (`d:`), once for the copies of the
maps and the settings (`z:`, `n:`), and once for the rest. A missing file is no
fault. No line changes what a call returns. What stays on the disk is made again
at the next start.

**Room for the checkpoints.** The two files for a level's checkpoints have their room (4.2 MB
each) from the game's start, as on the console, so a disk that fills up later costs none. The
copies of the maps take theirs as they are written.

**One copy for each folder.** From its first file until it ends, however it ends,
the game has the folders of `z:`, `n:` and `u:` for itself, since two would write over
each other's files: on Linux by a lock on the folder, on Windows by a hidden file in it,
`port~saves.lock`, which goes with the program. A second copy waits three seconds, as the
first may still be ending, and then ends. To run two on one PC, give each a
`HALO2_PORT_ROOT`. Where a folder cannot be locked (some network disks) nothing is refused.

At the start `port_drives_start` also writes a small file in each of the three and
takes it away again. With `HALO2_PORT_DATA_CHECK` set the look is made before the
one at the player's files, and makes no folder.

## The fixed places

The port needs three ranges at addresses it cannot choose, since the game's own
code has them (`host_memory.h`). Everything else goes where the host puts it.

| What | Linux | Windows (64 KB units) |
| --- | --- | --- |
| the game's physical memory | 0x80061000 to 0x83145000 | 0x80060000 to 0x83140000 |
| the graphics memory | 0x83145000 to 0x84000000 | 0x83140000 to 0x84000000, with the game's last 0x5000 bytes |
| the graphics memory's second view | 0xf3145000 to 0xf4000000 | 0xf3140000 to 0xf4000000 |

The runtime holds them, with nothing behind them, before anything of the program
runs. A library may sit in one already (about 1 start in 14 on Linux and 1 in 11
under Wine). Nothing can move it, so **the program starts again by itself**, 20
times at most:

- **Linux** (`memory.c`): the same process runs the program anew, first with the
  address randomisation off, then with a new layout each time. Nothing is said.
- **Windows** (`places_windows.c`): a new process of the same program is made
  stopped, its places are reserved from outside, and only then it goes on. The
  first process waits and ends with the second one's status; to Ctrl+C, the text
  window's close and whoever started them the two are one program. One line says
  what sat there.

**When no start helps** the program goes on, since a test may not need the place;
the game's first call for its memory then says what sits there and ends with
status 2. In 5,000 starts on Linux and 1,200 under Wine that never happened.

A 32-bit Windows has no such addresses at all, and the runtime says so. What only
a real Windows PC can show of these starts is in [port/README.md](../README.md),
"What only a Windows PC can show"; `check-pc.exe` makes ten of them.

## Memory the game asks for without an address

`VirtualAlloc` with no address gives memory below 0x80000000 while there is room.
The game counts on it: the allocator of its caches (`src/physical_memory.cpp`)
compares an address as a signed number, so with a higher one every request of its
highest kind was refused, and no animation was loaded ahead. Windows gives low
addresses by itself. On Linux `port_pages_low` picks the place, from the top down
to 0x10000000 and then from the top again.

## One block at two addresses (the graphics memory)

The game reads a graphics resource at its physical address | 0x80000000 and locked
bits at | 0xf0000000, so one block must be seen at 0x83145000 and at 0xf3145000.
The graphics folder calls `port_host_map_twin` from a start-up function, after the
runtime has the places (constructor priority 101) and before the game's
constructors (102).

- **Linux:** an in-memory file, mapped shared at each address.
- **Windows:** a section of the page file's memory and two views. A view starts at
  a multiple of 64 KB, so the block begins at 0x83140000 and takes the game's last
  0x5000 bytes with it: they have no access until the game's XPhysicalAlloc makes
  them its own. For that the runtime reserves the game's memory in two parts there.

## Memory for instructions written at run time

The graphics folder writes some of its work as the processor's own instructions
while the game runs. `port_host_code_memory(length, name)` gives it memory that can
be read, written and run at once, on both systems; the host picks the address.

- At most 32 blocks at a time. The free takes a whole block by the address the
  call gave and refuses any other.
- NULL with `errno` when there is none (`EINVAL`, `ENOMEM`, or the host's own rule
  against such memory). The callers then go on without it.
- The name is seen in Linux's map of the process, and on both systems a crash's
  report says which block the address was in.
- On Linux the port's C code calls with the stack on a 16-byte boundary, on Windows
  on a 4-byte one: code that keeps 16-byte values on the stack aligns it itself.

## Aligned SSE moves at addresses that are not aligned (the fix-up)

`sse_fixup.c` makes an SSE move that needs a 16-byte boundary, and faults because
its address has none, unaligned, and lets the thread go on. It is in every program
that links the runtime.

**Why.** The console's compiler happens to put some of the game's stack buffers on
such a boundary, and the game reads the objects it builds there with moves that need
one. The port's compiler owes a `char` array no alignment. No compile option answers
that; the game source's own answer would be to align the buffer.

- **What it makes:** `movaps`, `movapd`, `movntps`, `movntpd`, `movdqa` and `movntdq`
  with any 32-bit memory operand. Only moves: the game is built at -O0, where the
  compiler loads a register before it computes. An optimised build folds reads into
  arithmetic, which would fault.
- **What it leaves:** everything else, and a move whose memory cannot be read or
  written, goes to what handled faults before.
- **What it says:** each new place once (`port runtime: sse fix-up: ...`), up to 64
  places, and the count at 1,000 moves and each power of ten after.
- **In front.** A constructor puts it in place. On Linux, host code that sets a
  SIGSEGV action of its own afterwards calls `port_sse_fixup_install` again.

### A crash and a stack overflow on Linux

The same handler writes a crash's line, for a bad address, a bus error, an
instruction the processor lacks, an arithmetic fault and an abort:

    port runtime: the game crashed: a bad address (signal 11), a read of 0x00000010, at 0xe83541c5 in liblate.so + 0x000011c5; callers 0x084ea980

The fault then goes on to the handler that was there, or to the system's own end. A
signal that another program sent is no crash.

At a **stack overflow** the kernel has no room for a handler, unless the thread has a
signal stack of its own. `port_host_fault_stack()` gives the calling thread one, with a
page below it that faults, and takes it back at the thread's end. The runtime calls it
for the main thread, the game's threads and its own; `port/link/thread_start.c` calls it
on every other thread of `port/link.py`'s images. The line is `port runtime: stack
overflow on thread ...`, with the stack's ends and the callers. A thread without one
still ends the process with nothing said.

## On Windows: the runtime's own names

41 of the calls the runtime gives the game, and 5 of `port/online/`'s, are exported by
Windows's own libraries under the same names, and do something else there: they would
open a real drive for `d:\`. How the port's own are bound:

1. **Link order.** The port's objects go on the link line as objects, before any import
   library. A linker takes an import library's member only for a name still undefined.
2. **Nothing imports a namesake.** An object that imports one (`__imp__Sleep@4`) makes
   `lld-link` stop with "duplicate symbol", so a wrong binding cannot pass silently. Host
   code reaches the system through other names only: Windows calls the game does not use,
   the wide forms for files, or `GetProcAddress`.
3. **The platform headers never mark these calls `dllimport`.**

The same source files serve both systems: on Linux they include the POSIX headers, on
Windows `host_windows.h`. No Windows header is used; it would clash with the platform
layer's types. `test.py --windows` builds the import libraries from the export lists of
Wine's DLLs, checks in the link's map that every one of the 46 is the port's, and that an
object which imports `Sleep` stops the link.

Host code outside the runtime (graphics, sound, network, window) follows the same rule.

## The program's start on Windows

`windows/start.c` is the image's entry point (`/ENTRY:port_windows_start`). It stands in
for the static part of Microsoft's C library, so a Windows build needs the C library DLL
and the system's DLLs alone, through import libraries. In order it:

1. sets the crash report, and keeps room on the main thread's stack for one after a
   stack overflow;
2. gets the program its fixed places, with a new start where one is needed;
3. asks for the 1 ms timer, also while the window is hidden, and for no window when a
   drive is not ready;
4. has the C library make the arguments and the environment;
5. sets the handler for the text window's events;
6. runs the constructors, by their priorities, and calls `main`;
7. writes the streams and calls `exit` with `main`'s result.

- **The manifest** is in `start.c`'s own assembler lines, so no resource compiler is
  needed: UTF-8 for the plain calls, long paths, and the caller's rights. An image has
  one manifest and `lld-link` takes the resources of one object, so an icon has to go into
  the same lines.
- **Started by itself.** A program whose file name begins with `image-`, double-clicked or
  with `play.cmd` beside it, and with none of the settings `play.cmd` makes, says that
  `play.cmd` starts it and ends with status 2.
- **`exit` and `on_exit`.** `start.c` defines both: Windows's C libraries have no
  `on_exit`, and `port/link/start.cpp` ends a run with it. Nothing may import the DLL's
  `exit`. One thread ends the program; another that calls `exit` meanwhile waits.
- **Thread-local variables** (`__thread`) work in port files on Windows as on Linux.
- **`windows/start_msvcrt.c` and `windows/start_ucrtbase.c`** are the C libraries' own
  parts; a program links the one for its DLL.
- **The link:** `/ENTRY:port_windows_start /SUBSYSTEM:CONSOLE /NODEFAULTLIB`, the port's
  objects first, then the C library's import library, then `kernel32`, `ntdll`, `winmm`
  and `ws2_32`. The flags are `port/probe.py`'s `WINDOWS_LINK_FLAGS`.

### Ctrl+C and the console's other events

By the system's default they end a program at once. The start-up's handler writes one line
and ends it through `exit`, with the same status (0xC000013A). For Ctrl+C and Ctrl+Break a
thread of the program's own does that, so a second press reaches the system's default: the
way out when a function for the end never finishes. For the text window's close, a sign-out
and a shutdown it is done on the event's own thread, since the system ends the program
when the handler returns, or after a few seconds.

### A crash's report

An exception nothing handles writes `port windows: crash: exception ... at ... (image base
...)`, with up to twelve callers, then where every thread is, and at the end one line in
words, which `play.cmd` shows:

    port windows: the program crashed: WHAT; in WHERE, exception 0x... at 0x... (the line "port windows: crash:" further up has its callers)

The program ends with status 3. The list of threads is written by a thread of the report's
own, since the one that crashed may hold any lock, and ends after 10 seconds at the latest.
After a stack overflow that thread writes the first line too; each thread keeps 16 KB of
its stack for it. On Linux the kernel does the same with signal stacks (above).

**A timed run** (`HALO2_PORT_WINDOWS_SECONDS`) ends the program through `exit` with status
5 and the same list; `HALO2_PORT_WINDOWS_PLACES_FILE` asks for the list while the program
runs: make the file, wait until it is gone, and read the list on the standard error.

A Windows run under Wine that ends by signal 11 with no such line had its fault on a
thread of a host library, which is not a thread of the program's; the report cannot see it.

## The host layer for the port's other folders

Host code for graphics, sound, the window and the network is written against C and POSIX
names. `windows/` has one small header for each such header they include, and each includes
`host_windows.h`. A Windows build puts `-Iport/runtime/windows` first, compiles the file as
it is and links it with `host_windows.c`. It gives them:

- files and folders, with `rename` over an existing file, reads and writes at an offset, and
  times to 100 ns;
- threads, mutexes, conditions, sleeps on the steady clock, a thread's processor time, and
  the number of processors (`sysconf`);
- prints to any stream (`snprintf` by C99's rule), the float forms of the maths calls, and
  the ones the 32-bit DLLs lack (`log2`, `exp2`, `lrint` and their like);
- `dlopen`, `dlsym`, `dlclose` over the system's loader. A Windows library's calls are
  standard calls, so the pointer's type must say `__stdcall`; there is no `dlerror`.

Not given: `mmap` (use `host_memory.h`), `openat`, a new process.

### What a Windows PC does and Wine does not show

Windows's documented behaviour, and what `host_windows.c`, the start-up and `memory.c` do
about it. `windows/strict_system.c` plays such a Windows in the host layer's test:

| On a Windows PC | What the port does |
| --- | --- |
| a folder's name may have letters the system's code page lacks | names go to the system in its own 16-bit form, and the program's code page is UTF-8 |
| a plain path ends at 260 characters | a long one goes in the longer form (`\\?\`) |
| `aux`, `nul`, `com1` name devices; a dot or space at a name's end is dropped | such a name goes in the longer form, but for a name alone |
| an open file cannot be deleted, or its name be taken | the runtime's opens allow both; a rename goes by POSIX's rule, or moves the old file aside first |
| a deleted file that is open elsewhere keeps its name for a while | told apart by the system's own status, and tried again |
| a scanner or a backup holds a new file for a moment | tried again, four times in 71 ms at most |
| a read-only file is not deleted | the mark is taken off first |
| the C library has room for so many open files | an open that finds none changes nothing on the disk |
| a sleep or a timed wait may end one tick early | it goes on to its end |
| an empty drive's top folder lists nothing | it is an empty folder |
| the C library may end the program for an `fopen` mode it does not know | the mode is read here; an unknown one fails |

It needs a 64-bit Windows, and Windows 10 version 1903 or later for letters outside the
system's code page. An older one has every call the port imports, but nobody has started the
game there. The runtime has not run on a real Windows PC at all.

## The checks a player starts first

**`check-pc.exe`** (`windows/pc_check.c`). `pc_check.py FOLDER` builds it into a player's
folder, with `by-hand.txt`, the list of what a person has to look at. Both lists are in
[port/README.md](../README.md), "What only a Windows PC can show"; `pc_check.py` reads the
second one there, so that heading and the form of its lines have to stay.

- Each part runs in a process of its own, so a driver that crashes ends its own part only.
- `pc-check.txt` holds fixed words and numbers, and a few names (a graphics card's, a
  library's) through a filter. No name of the user, the PC or a folder is in it.
- No microphone is opened, no setting is changed, and of the game's files not one byte is
  read. The game's program is started for its look at them alone.

**`linux/check-pc.sh`** is a script, since a program of the port's own would not start just
where it is needed. It looks at the C library, 32-bit programs, each library the game needs
in its 32-bit form, the graphics driver, the sound, the music's decoder, the gamepads, the
folder of the saves and its room, the last game's crash, the game's program, the player's
copy of the game and the `default.xbe` beside it. It ends with one command that installs what
is missing, for the families of Debian, Fedora, Arch and openSUSE, and leaves the same words
in `pc-check.txt`. Only Ubuntu's package names were looked up in its own lists. Started with
no words, as by a double click, it looks at the `halo2-port` beside itself and at the copy of
the game that `play.sh` remembers.

The music's decoder is the 32-bit libavcodec, version 58 to 63, whose package has the version
in its name:

| Release | Package |
| --- | --- |
| Debian 11, Ubuntu 22.04, Mint 21 | `libavcodec58:i386` |
| Debian 12 | `libavcodec59:i386` |
| Ubuntu 24.04, Mint 22 | `libavcodec60:i386` |
| Debian 13 | `libavcodec61:i386` |
| Ubuntu 26.04 and 26.10 | `libavcodec62:i386` |
| Fedora | `libavcodec-free.i686` |
| openSUSE Tumbleweed; Leap 15.6 | `libavcodec62-32bit`; `libavcodec58_134-32bit` |

On Debian and its like the system's own list is asked first. Arch has it outside its own
packages only (`lib32-ffmpeg`). For any other release the script says that it does not know.

## On a Linux desktop

**`linux/play.sh`** is the start file: it finds the folder of the player's copy (the word it
was started with, `HALO2_PORT_DRIVE_D`, the one of last time, the maps folder beside it, or
it asks), sets the window, the graphics card and the sound where the player has not, and
starts the program. `play.sh --menu` puts the game into the desktop's menu; started once from
a new place, it mends an entry whose file is gone. When the program cannot start or has no
window it starts `check-pc.sh`. `python3 port/runtime/linux/folder.py FOLDER PROGRAM` puts the
program, both scripts and `READ ME FIRST.txt` into a folder.

**A double click on the program** (`start_beside.c`): where `HALO2_PORT_DRIVE_D` names no
folder and `play.sh` lies beside the program, the program becomes `play.sh`.

**The log** (`player.c`). Where nobody reads the standard error (the null device, the
system's own log, the file in which older desktops collect every program's lines), the lines
go to `log.txt` in the folder of the saves. The game before is in `log-before.txt`, and a
second copy that is refused writes `log-second.txt`. A terminal, a pipe or any other file has
a reader and is left alone. The log has the names of folders in it. A closed standard stream
is opened on the null device, and a reader that goes away does not end the game.

**The settings.** On both systems one of the first lines says which of the port's settings the game was
started with, so that a log somebody sends tells which way it ran. Numbers and plain words are shown;
of a value that could name a folder, a file, a device, an account or an address it says `(given)`.

**The log's length,** on both systems: past 8 MB (`HALO2_PORT_LOG_MB`) the middle is taken
out in the file itself, and one line says how much; the first and the last 256 KB stay. Only
the port's own log is cut, on Windows the `log.txt` beside the program. A crash waits for a
cut to end, two seconds at most.

**The messages** go through the program the desktop has for them (zenity, kdialog, xmessage
or a notification). On Windows a game with a window shows them in the system's own message
window. The game waits for none.

**No window to open.** Where nobody reads the lines, or with `HALO2_PORT_WINDOW_NEEDED=1`,
the player gets the reason in a message and the program ends with status 4. A run whose lines
are read goes on without a window.

### Older Linux systems

The program asks the C library for no name newer than version 2.34: Ubuntu 22.04, Debian 12,
Mint 21, Fedora 35 and later have it, Ubuntu 20.04 and Debian 11 do not. `older_linux.c`
defines three calls that newer headers would ask 2.38 for (`__isoc23_strtol`,
`__isoc23_strtoul`, `__isoc23_sscanf`). What is left at 2.34 is the compiler's own start-up,
the thread calls and the 64-bit clock. `linux/test.py` checks the version of a program with
the whole runtime. Worked out from the names; not started on an older system.

## Gamepads

`gamepad_evdev.c` reads the kernel's event devices in `$HALO2_PORT_INPUT_DIR` (default
`/dev/input`), whichever window has the focus. It starts as the game starts its devices, looks
for a new pad as soon as the folder changes, and every second in any case. A device that reports `BTN_A`, or has a map's line (below), is
a gamepad. The user needs the right to read it: the group `input`, or the desktop's access
list; the log names one without it. `HALO2_PORT_GAMEPADS=0` turns it off on both systems.

**Which port a pad gets.** At the start the pads are taken in the order they were plugged in,
each into the lowest free port. A pad that comes back gets the port it had when that is free.
It is known by its own number and the place it is plugged in: first the port whose last pad
had both, then the one whose last pad had the number. So two pads whose maker gave them one
number keep their players while they stay in their sockets. Two pads with no number, or one
number, that also report one place cannot be told apart, and may change places when both
come back at once.

On Windows the system's library tells nothing of a pad but its number, 1 to 4, and a pad gets
the port its number had. One that went alone comes back under its own. Of pads that are out
together the first one back may get the lowest free number, whoever holds it, and then players
have changed places. Take all of them out and put them back in the players' order.

| Game button | Where the game reads it | Linux | Windows |
| --- | --- | --- | --- |
| A, B | analog 0, 1 | `BTN_A`, `BTN_B` | A, B |
| X, Y | analog 2, 3 | `BTN_X`, `BTN_Y`; for PlayStation and Nintendo pads, whose drivers name them by place, the other way round | X, Y |
| black, white | analog 4, 5 | `BTN_TR`, `BTN_TL`, the bumpers; `BTN_C`, `BTN_Z` on a pad with no bumpers, such as the console's own | right, left bumper |
| left, right trigger | analog 6, 7 | `ABS_Z`, `ABS_RZ`; or `ABS_BRAKE`, `ABS_GAS`; or `BTN_TL2`, `BTN_TR2` where the pad has no axis for it | the triggers |
| dpad up, down, left, right | bits 0x01, 0x02, 0x04, 0x08 | `ABS_HAT0Y`, `ABS_HAT0X`, or `BTN_DPAD_*` | the same |
| start, back | bits 0x10, 0x20 | `BTN_START`, `BTN_SELECT` | the same |
| left, right thumb | bits 0x40, 0x80 | `BTN_THUMBL`, `BTN_THUMBR` | the stick presses |
| the sticks | x and y, -32768 to 32767, y up | `ABS_X`, `ABS_Y`, `ABS_RX`, `ABS_RY`; or `ABS_Z`, `ABS_RZ` for the right one, where the triggers are elsewhere | as they are |

`HALO2_PORT_GAMEPAD_SWAP_XY=1` swaps X and Y on every pad, `0` on none.

**What the game gets.** The dead zone (9000 of 32767, so the push begins at 27 % of the way), the
stick's shaping, the look speeds, the slowing near a target, the shots drawn to it, the climb of the
look in fire and the trigger limits are the game's own code. The port adds none, takes none away:

| On the pad | The number the game gets, against the console's pad at the same place |
| --- | --- |
| Xbox pads, the console's own pad on a PC, any pad on Windows | the same |
| a PlayStation pad's stick, 256 steps | the same at each step; one step is a hundredth of the push |
| a Nintendo pad's stick | at most 1 of 32767 off |
| a trigger of 1024 steps | the 256 steps of the console, the same on both systems |
| A, B, X, Y, black, white; a trigger that is a key | all the way down or up: today's pads do not say how hard they are pressed |

A pad's own driver may smooth its sticks before the port sees them; that is left as it is.

### Rumble

The backend sends the game's two motor speeds when they change, and a held one again every 30
seconds: on Linux as one rumble effect of the device (left is the strong motor), on Windows
through the gamepad library. A pad that refuses them three times in a row is left without. The
motors stop when the program ends: through `exit` by the runtime, on Windows at a crash, a
time limit and a closed text window by the start-up, on Linux by the kernel, which takes a
file's effects away when it is closed.

### A quick tap between two reads

The console's game reads its gamepads once a picture, 33.4 ms (40 with the 50 Hz standard), and
sees what is down at that moment. A real gamepad is read just so. The read takes what the pad has said up to then, and in
a picture that takes longer the runtime (`input.c`) looks at the pad where the console would have:

| What the player did | What the game's reads give, as on the console |
| --- | --- |
| held a button | down at each |
| a tap that is down at a look | one press |
| a tap shorter than a picture that begins and ends between two looks | nothing |
| let a button go and pressed it again between two looks | down at each |
| two taps in one long picture, each down at a look | down, up, down, up at the next reads; of more taps two are kept |
| pressed and let go while the game read nothing for a second or more, as when a level loads | nothing |

A gamepad script, a program's presses and the window's keyboard have no such looks: each of
their presses counts, so none is lost in a slow picture. Of many between two reads two are kept,
and one of those made while the game read nothing for a second. A keyboard that plays in a
gamepad's port (`port_gamepad_beside`) has presses of its own.

A film ends at any button that is down. So a press of any kind that was over before the film began,
or that came and went while a film hid a loading in which the game read nothing, is none, as on the
console (`port_gamepad_film`, which the film player calls). A button still held is down.

A trigger that reads 30 of 255 or less is let go. After each map's start the game takes any value
above 0 for a pull until the trigger has been pulled well down once. The console's gamepads rest at
0, but a PC's may rest a little above, and the game then saw the trigger held from the start.

### Maps for pads with another layout

On Linux a pad that does not follow the kernel's layout is read through a line in the form of
SDL's game controller mappings, whose community has lines for most pads:

    GUID,name,a:b2,b:b1,x:b3,y:b0,leftx:a0,lefty:a1,dpup:h0.1,...,platform:Linux,

They are read once, from `SDL_GAMECONTROLLERCONFIG_FILE` and `HALO2_PORT_GAMEPAD_MAP_FILE`
(files), `SDL_GAMECONTROLLERCONFIG` and `HALO2_PORT_GAMEPAD_MAP` (lines); the port's own two
come last, and a later line for the same pad wins. A line rules a pad that follows the layout
too. `SDL_GAMECONTROLLER_IGNORE_DEVICES` (`0x045e/0x028e,...`) leaves devices out, and
`SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT` all but its own.

| In a line | On the device |
| --- | --- |
| `bN` | the N-th key code it reports, from `BTN_JOYSTICK` up, then from 0 |
| `aN`, `+aN`, `-aN`, `aN~` | the N-th axis but for the hats; its halves; reversed |
| `hN.M` | the N-th hat, 1 up, 2 right, 4 down, 8 left |
| `leftshoulder`, `rightshoulder` | the game's white and black |
| `guide`, `misc1`, `paddle1` to `paddle4`, `touchpad` | nothing: the console's pad has none |

A line fits by the bus, the vendor and the product, or the name; one with the same version goes
first, then one with the name's check. Each pad that follows a line says so. No line ships with
the port, and no real pad was tried with one.

### Gamepads on Windows

`gamepad_windows.c` loads the system's gamepad library as it runs (`xinput1_4.dll`, then
`xinput1_3.dll`, then `xinput9_1_0.dll`; `HALO2_PORT_GAMEPAD_LIBRARY` names another), since its
two calls bear names of the game's own. Up to four pads are read every 8 ms by one thread and
again at each read of the game's; a second thread looks for new ones once a second, for one that
was pulled out four times a second, and sends the motor speeds, since the library may be slow.

A pad the library does not know, such as a PlayStation or a Nintendo pad, gets no port. As long as
no other plays, the log names it once, by its maker's and model's numbers in Windows's list of
input devices, and says what helps: a program that shows it to Windows as an Xbox pad.
`check-pc.exe` says the same.

### A scripted gamepad

For a run with no input device `HALO2_PORT_GAMEPAD_SCRIPT` names a text file of timed steps. As the
game starts its devices, a gamepad is plugged into the first port and the file replayed, on both
systems; no other pads are looked for. One step a line, `#` starts a comment:

    # seconds after the game's input start-up
    8     press start-button 6     # down at 8 s, up 6 s later (0.5 where no time is given)
    +40   press a-button           # 40 s after the line before
    100   down left-trigger 0.5    # held from 100 s, half down (1 where none is given)
    105   up left-trigger
    120   stick left 0 1           # x and y from -1 to 1, right and up positive
    130   release                  # every button up, the sticks centred
    140   unplug                   # plug puts it back
    150   tap dpad-down            # down for exactly one of the game's reads
    +3r   tap dpad-down            # 3 of the game's reads after the line before
    600r  press a-button 4r        # after its 600th read, down for exactly 4
    700   pad 2 tap a-button       # the second port's gamepad, plugged in here
    level mark                     # the next level's start, its tick 0
    +525t tap a-button             # that level's tick 525
    now   drop                     # at once, when this line is read

Buttons: `a-button`, `b-button`, `x-button`, `y-button`, `black-button`, `white-button`,
`left-trigger`, `right-trigger`, `dpad-up`, `dpad-down`, `dpad-left`, `dpad-right`,
`start-button`, `back-button`, `left-thumb`, `right-thumb`.

| A time | Counts |
| --- | --- |
| `N`, `+N` | seconds, from the start or from the line before |
| `Nr`, `+Nr` | the game's reads of the first pad, about one a frame. The step is made just before the read, so it lands there however slow the frames are |
| `Nt`, `+Nt` | the game's ticks, 30 a second at its own pace, added up over the levels |
| `level`, `levelN` | the next level's start after the line before; the Nth level's since the script began |
| `now`, `now+N` | from the moment the line was read, on any of the three clocks |

- **Steps** run in time order on each clock. Steps at one time reach the game as one state. Each is
  written to the standard error as it is made; a line that cannot be read is reported and left out.
- **`tap`** is down until the game has read it once, so it is never missed and never seen twice.
  Taps on one pad wait for each other.
- **`drop`** takes away the pad's steps from earlier lines that are not made yet. The release of a
  press already made stays.
- **`mark`** changes nothing: a time for the next line to count from.
- **`pad N`** (1 to 4) gives a step to another port. Its first step plugs that pad in.
- **A level** counts as begun when the game's tick count is set up again or goes back into a level's
  first 30 ticks. So a level with an opening scene counts twice: at the opening, and where the play
  begins. A save restored further on is no new level, and the log says so.
- **A followed script** (`HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1`): lines added while the game runs become
  steps, so a program that watches the game can press the next button. A line waits for its end. Of
  lines read together the first `+TIME` counts from the read; begin each lot with a `now` line.
- **Its ports** are the script's from the program's start, so the window's keyboard takes the next one.
  With a file that cannot be opened no port is kept.

A press that comes while a screen changes is lost, so a script with fixed seconds that works once may
fall behind at another pace: use reads, ticks and levels.

## Choices where the game's code shows no value

- **Tick count:** milliseconds since the runtime first read the clock; it comes round after 49.7 days.
- **Performance counter:** the steady clock in nanoseconds. Waits with a limit count on it too, so
  setting the PC's clock makes none longer.
- **Threads** get at least 1 MB of stack where the game asks for 0x4000 bytes.
  The host chooses their priority.
- **Errors the game never compares:** bit 29 set, with the host's `errno` in the low bits.
- **File sharing modes** are not enforced; files may be read, written and deleted by others.
- **File times:** units of 100 ns from 1601-01-01 UTC, cut and never rounded up, the same on both
  systems: the game compares its font table's time exactly.
- **Attributes:** a folder or a normal file; setting them changes nothing.
- **The cluster size** is 0x4000, the unit the game counts saves in.
- **Free memory:** what the system calls free, at most 1 GB. On Linux that leaves out what it would take
  back from its file cache. The game keeps the number and never reads it.
- **The default heap** aligns to 16 bytes.
- **Sections:** a stand-in address for any name; the whole image is always in memory.
- **Floating-point state:** kept for each thread, up to 8 deep.
- **Launching** a console program returns at once: the port cannot run one.
- **Memory units:** none.

## What is not done

- **No real Windows PC, no other Linux PC and no real gamepad with motors or a map's line was tried.**
- No power cut, no stick and no server's folder was tried with a save under way.
- Two pads that report one number and one place are not told apart ("Gamepads").
- On Windows a pad that its gamepad library does not know is named, not read.
- Keyboard and mouse need the window (`port/window/`).
- An optimised build of the game would need more than the fix-up's moves ("Aligned SSE moves").
- A host that forbids memory which can be written and run at once leaves the graphics folder's faster
  code off.
- Content is found, not downloaded, and the game's console programs (the demo player) are not started.

## Rules

- `test.py` (which has `settings_test.py` in it), `linux/test.py` and `pc_check.py --test` pass before a change is handed on: on Linux, and as
  Windows programs with both C libraries.
- A name Windows also exports is never imported ("On Windows: the runtime's own names").
- A thread that host code starts calls `port_host_fault_stack()` first.
- A line for the player goes through `host_player.h`, in words a player can act on.
- This README says what is true now. What changed and when is in git.
