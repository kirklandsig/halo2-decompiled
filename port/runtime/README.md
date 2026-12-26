# The port's runtime: system services

`port/runtime/` supplies the game's system calls ("The calls, by family"), Windows start-up, the desktop scripts, PC
checks, logs and reports. Graphics, sound, networking and the window have their own folders. The C library is in
`port/compat/`. Each call is written from what the game's own callers pass and test (each file's opening comment).

| You want to | Read |
| --- | --- |
| build and test the runtime | "Building and testing" |
| add a setting | "Settings"; every one of the port is in [port/README.md](../README.md) |
| find a player's files and saves | "Console paths", "Saved games", "Map packs" |
| know why the game did not start | "The fixed places", "When a drive fails", "Started by a player", "On a Linux desktop" |
| build host code for Windows | "On Windows: the runtime's own names", "The host layer for the port's other folders" |

## Building and testing

    python3 port/runtime/test.py                 # every family
    python3 port/runtime/test.py --family files  # one family (its name or its file), with --windows too
    python3 port/runtime/test.py --windows --wine                              # as Windows programs (--family too)
    python3 port/runtime/test.py --windows --wine --windows-library ucrtbase   # over the other C library
    python3 port/runtime/arm_test.py             # 32-bit ARM Linux in an emulator (see compat/not_x86)
    python3 port/runtime/settings_test.py        # the settings: the table, the code, the READMEs, the file; some seconds
    python3 port/runtime/linux/test.py           # play.sh, check-pc.sh and make-report.sh on made-up PCs
    python3 port/runtime/pc_check_test.py        # check-pc.exe and make-report.cmd with faults put in

They need Python 3 and clang and run from the repository's root; the Windows forms also need `lld-link` and Wine. Run
`pc_check_test.py` with no other Wine program beside it: three of its cases need the game's own network ports, and it waits
ten minutes for them. Beside other copies of the game it needs a Wine folder (`WINEPREFIX`) and a network of its own:
`unshare --map-current-user --net --keep-caps`, a dummy card with an address and a default route, and then `setpriv` to give
up all rights, as some cases need a folder that may not be written to.

`test.py`:

1. builds the runtime as `port/link.py` does. Linux needs `-mstackrealign` because the game
   aligns the stack to 4 bytes and host code can expect 16. See "The compiler" in [port/README.md](../README.md).
2. checks each exported `_Name@N` against the source and the game's object references.
3. builds each family's test (`*_test.cpp`) the way a game object is built, links it with the runtime and runs it with
   a fresh folder of its own under `build/port/runtime/root/`, eight families at a time;
4. counts, for each call, the checks that pass (`build/port/runtime/summary.txt`). A run that ends with the wrong
   status, or before its last line, fails.

`settings_test.py` checks settings throughout `port/` against the table and folder READMEs. Names beginning with
`HALO2_PORT_TEST_` are exempt. The words by which the port's other programs know a line of the game's log
(`windows/log_words.h`, `linux/check-pc.sh`) are held against the sources.

**No test writes into a folder of the user's.** `test.py` starts each test with none of the port's settings and none
of the variables that name the user's own folders. The first call of every test (`test_root.h`) ends it with status 9
where the root, or a drive that a setting maps, is not the test's own. To start a test by hand, put a file named `a
test may write here.txt` into its root.

**Game code in the tests.** The file, input (with a stand-in pad) and async tests link the game's own layers.

Beside `test.py`, `windows_tests.py` and `windows_start_tests.py` have the runs under Wine, `output_checks.py` the tests that
start several times, `player_checks.py` the ways a desktop starts the program, and `test_tools.py` what they share.

### The tests

| Test | What it tries |
| --- | --- |
| `clock_threads_test.cpp`, `times_test.cpp`, `time_stamp_test.cpp` | the clock, threads, mutexes, semaphores, waits; the file times; the processor's counter as the game reads it |
| `files_test.cpp`, `game_files_test.cpp`, `game_async_test.cpp` | files, searches, names in another case, two handles on one file, a map's copy (its flushes, its length, one that another program holds), a mark against writing, the game's waits by their file, times to 100 ns; a user Windows names no folder for; the game's file code |
| `memory_test.cpp` | blocks, the physical memory, one block at two addresses, written code |
| `places_test.cpp` | something put into a fixed place before the program's first instruction |
| `console_test.cpp` | settings, saved games, two copies at one save, signatures, launching |
| `map_packs_test.cpp` | made-up packs in both places: with one map and with several, one folder deeper, twice the same, one of each fault, more than the menu has places for; the log's lines |
| `drives_test.cpp` | a full disk, a forbidden folder, a drive pulled out, a second copy, one folder for several drives; what the player is told when the game wants room for a save |
| `finish_test.cpp` | the program's end in the middle of a save |
| `saves_test.cpp`, `saves_test.py` | a save, its first one and a new name for one: the program ended at each call of the host, the PC's power gone at each (what was not flushed is lost, on Linux also the names), the disk full from each call on, a name or a new file another program holds, ends at any moment (`test.py --kills N`: how many). Its parts are the `saves_test_*.h` beside it |
| `power_cut.py` | works out each disk that a power cut can leave after every call of a save made, changed, renamed and deleted, about 900 in all; `saves_test.py` starts the program on each. Under Wine on one in four (`--every-cut`: all) |
| `settings_file_test.cpp`, `settings_test.py` | the settings file as players and editors write it, for each program that reads it; the file the game writes and adds to |
| `log_test.cpp` | the log's length, two threads writing, a crash in the middle of a cut |
| `player_test.cpp` | Linux: a start with no terminal, the log, the messages, the folder of the saves |
| `input_test.cpp`, `game_input_test.cpp`, `gamepad_first_test.cpp` | the four ports, taps between two reads, rumble; the game's input code; who is player one |
| `gamepad_test.cpp`, `gamepad_map_test.cpp`, `gamepad_twice_test.cpp` | stand-in Linux devices, maps, ports and a pad that a program shows twice |
| `gamepad_halves_test.cpp` | Linux: a gamepad in two halves: each button and stick, one half alone, one that goes and comes back, two players' halves back in another order |
| `gamepad_kinds_test.cpp` | Linux: every button, stick and trigger of thirteen kinds of pad, most with numbers of their own, some with a line in a made-up window library; a pad that has not spoken yet; a keyboard that claims a pad's button |
| `gamepad_windows_test.cpp` | stand-ins for the Windows library, joystick maps, pads of other makers and a wheel, and the reports of PlayStation pads, their adapter, the Switch Pro Controller and the Joy-Con: start and lamps, two halves as one gamepad, silent, busy and duplicate pads, stick and trigger ranges, and stopping the motors. Its parts are the `gamepad_windows_test_*.h` beside it |
| `gamepad_range_test.cpp` | Linux: five kinds of pad at every place of their sticks and triggers, through the game's own dead zone and stick shaping, held against the console's pad |
| `gamepad_script_test.cpp` | the scripted gamepad |
| `sse_fixup_test.cpp`, `linux/sse_refused_test.c` | every form of an aligned move, every packed instruction against the processor's own; a stack overflow; the interrupt, and an end that never finishes; a system that refuses the calls the fix-up reads memory with |
| `namesakes_test.cpp` | the calls Windows exports under the same names |
| `host_review_test.cpp` | edges: a handle closed during a call on it, an empty path |
| `windows/host_layer_test.c` | the POSIX and C calls for host code, on both systems, and over a Windows as strict as its documents (`windows/strict_system.c`) |
| `windows/start_test.c` | the Windows start in some thirty modes, the ways a player starts the program, and `play.cmd`, for each C library |
| `linux/test.py` | in each shell the host has: `check-pc.sh` on made-up PCs (`linux/check_pc_checks.py`, its PCs in `check_pc_cases.py`), `play.sh` with a stand-in game (`play_checks.py`), `make-report.sh` (`report_checks.py`); the C library of an older Linux (`older_linux_checks.py`) |
| `pc_check_test.py` | `check-pc.exe` and `make-report.cmd` with faults put in, over both C libraries (its cases: `pc_check_cases.py`) |
| `report_cases.py` | what the file for a helper must leave out, and what it must keep, for both systems' tests |

The Linux tests also run as Windows programs, but for the ones that need a Linux event device or a Linux desktop. Tests
tell the systems apart by `__ELF__`: the game's msvc-elf target defines `_WIN32` on Linux too. A new check should be
seen to fail, with the fault put back in a scratch copy.

**Under Wine** tests disable pads with `HALO2_PORT_GAMEPADS=0` except when testing them. Output goes to files because
background services can keep a pipe open. Ending while a thread starts or stops can lose the exit status. Tests never
stop a Wine process.

`windows/run_program.py` starts one of the port's Windows programs under Wine with a time limit that reaches it. At
the limit it asks the window to close, then sends Ctrl+C, and it names what still runs; it kills nothing. The program
is looked for in the folder it is to run in, too:

    python3 port/runtime/windows/run_program.py --seconds 300 --out DIR --folder DIR -- play.cmd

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

Files with no game name of their own:

| File | What it is |
| --- | --- |
| `gamepad_evdev.c` and the files whose names begin with it | the gamepad backend of Linux; the comment at its top says which file does what |
| `gamepad_windows.c`, `gamepad_windows_maps.c`, `gamepad_maps.h` | the gamepad backend of Windows, the pads it reads by a map, and how both systems read a map's line |
| `gamepad_reports.c`, `gamepad_playstation.c`, `gamepad_nintendo.c` | Windows: the pads read by their own reports, and what each kind's say |
| `gamepad_script.c` | the scripted gamepad |
| `drives.c` | what is wrong with the drives' folders, in words; the lock against a second copy |
| `game_waits.c`, `game_waits.h` | how long the game's thread waited in its loops, by the file the file thread had in hand |
| `player.c` | Linux: a start with no terminal, the log, the message windows; both: the lines for the player |
| `log_limit.c` | the log's length |
| `saves.c`, `save_contents.c`, `save_renames.c` | a save's files written, mended and given room on the disk; what a save's folder holds; a save that takes another's place, and one that goes |
| `map_copies.c` | what is different about the game's copies of the maps: which of them a start may find, their length, their way to the disk |
| `code_memory.c` | allocating and protecting pages of generated code |
| `sse_fixup.c`, `arm_faults.c` | unaligned SSE moves and arithmetic on x86, Linux fault reports and signal stacks on x86 and 32- and 64-bit ARM |
| `places_linux.c`, `places_windows.c` | restarting to get the fixed places on Linux and Windows |
| `launch_windows.c`, `launch_windows.h`, `windows/play.cmd`; `start_beside.c` | the game started by a player, on Windows and on Linux |
| `windows/log_words.h` | the log's lines by which the start and the check on Windows know how a game went |
| `settings_table.h`, `settings.c`, `settings.py` | every setting of the port; the settings file, for the game and for Python programs |
| `older_linux.c` | the C library's calls that read numbers, by names an older Linux has |
| `host_windows.h`, `host_windows.c`, `host_windows_files.c`, `host_windows_threads.c`; `host_windows_calls.h` | the host layer: the POSIX and C calls of the port's host code, on Windows; what its files share |
| `windows/start.c`, `windows/start_msvcrt.c`, `windows/start_ucrtbase.c` | the program's start on Windows, and each C library's part of it |
| `pc_check.py`, `windows/pc_check.c`, `windows/pc_check_*.c` | `check-pc.exe` and its list for a person |
| `windows/report.c`, `windows/report.h` | `report.txt`, the file for a helper, on Windows |
| `linux/play.sh`, `linux/check-pc.sh`, `linux/make-report.sh`, `linux/by-hand.txt`, `linux/folder.py` | start, check, report, desktop checklist and test folder |
| `build_version.py` | `version.txt`, which says which build a player's folder holds |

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
| | `port_gamepad_device(port)` | the port's gamepad is a real one, read as the console reads its own ("A quick tap between two reads") |
| | `port_gamepad_lend(...)` | the state of a keyboard with a port of its own, which a fourth gamepad comes into |
| | `port_gamepad_stop_rumble()` | all motors off, for good. The runtime calls it as the program ends through `exit` |
| | `port_evdev_attach(fd)` | Linux: hands the backend an open stream of input events |
| | `port_windows_gamepad_library()`, `port_windows_gamepads_motors_off()` | Windows: the library that was loaded; the motors off with no lock taken, for a crash |
| | `port_gamepad_script_check(path)`, `port_gamepad_script_port()` | a script's number of steps, or -1; the port the scripted gamepad has, or -1 |
| `host_memory.h` | `port_host_map_twin`, `port_host_unmap_twin` | "One block at two addresses" |
| | `port_host_places`, `port_host_places_again`, `port_host_place_holder` | "The fixed places": the list, how often the program started again and why, what sits in a range |
| | `port_host_physical_protect_call(call)` | a call when part of the game's physical memory has a new user, so host code can drop its copies of what was there. On the game's thread, with no lock held |
| | `port_host_code_pages`, `_run`; `port_host_code_memory`, `_free`, `_name` | "Memory for instructions written at run time" |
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

## Settings

What each does is in [port/README.md](../README.md): the player's under "Settings", every other one under "Variables
for work on the port". The game's language, with nothing set, is the system's: on Linux `LANGUAGE`, then `LC_ALL`,
`LC_MESSAGES`, `LANG`; on Windows the language of its own windows; else English.

**Two kinds.** The player's file holds only what a PC needs and the console did not: where the files are, a window or
the full screen, which card, sound device, gamepad and network, the keys, the log. What a test or a search for a fault
needs is a variable of the environment, and no line for the file.

**One table.** `settings_table.h` has a line for each: its name, the values it takes and the one it has by itself,
under words of its own. From it come the player's file, the check of a value there, the line that says what is wrong
with one, and the two tables in port/README.md. To add one:

1. write its line, under `GROUP_VARIABLES`, or under `GROUP` for what every PC may need, and then in `PLAYERS` of
   `settings_test.py` too;
2. read it with `port_setting` (C) or `settings.get` (Python). `getenv` finds the file's value too, since the start
   puts it into the environment;
3. `python3 port/runtime/settings_test.py --write` puts it into port/README.md.

**One file.** `settings.txt` is in the folder of the saves on both systems: there a player may always write, a
newer version of the program leaves it alone, and each user of a PC has their own. `HALO2_PORT_SETTINGS_FILE`,
in the environment alone, names another file or, as `0`, none. A `HALO2_PORT_ROOT` in the file moves the saves
and not the file.

**Who goes first.** The environment, then the file, then the built-in value. A start file (`play.sh`) also
chooses some settings, and those must not hide the file: it writes their names into `HALO2_PORT_FILE_FIRST`, and
for those the file goes before the environment, as it does before the bare word `ask` for the folder of the
player's copy. The program adds the names it took from the file, so that it knows them again when it starts
itself anew ("The fixed places").

**When.** The file is read before anything else of the program runs, and what is wrong with it is said once there is a
log. It is written once the folders are the game's own, so a second copy, a look at the data or a test of another
folder writes none.

**What is written.** A first start writes every setting of the player's behind a `#`. The last line has a mark for the
list of names; only a file whose mark is another list's gets the names it lacks, at its end. So a line the player
deleted stays away, and a file written by hand is never touched. A new file has another name until it is whole. An
empty one, or one of zeros, as a power cut could leave of an older version's, is written anew.

**Three readers** follow the same rules, held against each other by `settings_test.py`: `settings.c` (`check-pc.exe`
has it too), `settings.py`, and the lines `play.sh` and `check-pc.sh` share.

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

## Console paths

The game names files by console paths (`d:\maps\%s.map`, `z:\preferences.dat`, `t:\`, `n:\sgf`, `u:\` for saves):

| Console path | Host path |
| --- | --- |
| the root, Linux | `$HALO2_PORT_ROOT`; else `$XDG_DATA_HOME/halo2-port`, where that is a whole path; else `$HOME/.local/share/halo2-port`; with no `HOME`, the home in the system's list of users; for a user with no home at all, `.local/share/halo2-port` in the folder the program is in, which one line says |
| the root, Windows | `%HALO2_PORT_ROOT%`; else `%LOCALAPPDATA%\halo2-port`; where that variable is missing, the folder Windows itself names for it; where Windows names none, `halo2-port` in the folder the program is in, which one line says. A player's start sets the first when a folder `drives` is beside the program |
| drive `X:` | `<root>/x`, or `$HALO2_PORT_DRIVE_X` |
| `t:\content\NAME`, with a name the game got from its search for map packs | that map's pack, wherever the player has put it; its `patch.lvl` is that map's part of the pack's file ("Map packs") |
| a path with no drive | on `d:`, the title's own drive |
| `\`, `.` and `..` | `/`; dropped; one level up, never above the drive's folder |
| a name that is not there as it is written | on Linux the name in that folder that matches it without regard to case; the folder's list serves for a second, since the game asks for 28 missing names in a row at each start. Windows finds it itself |
| an empty path | nothing: a path that is not found |

- `linux/play.sh` and `linux/check-pc.sh` have the same rule for the root; change all three.
- A folder that cannot be listed (no right to read it, no room for another open file) fails with that error, and not
  as a missing file.
- A drive's folder is made the first time a path on it is used, but for two: one that `HALO2_PORT_DRIVE_D` names,
  which is the player's own copy of the game, and one that was there while the program ran and has gone (its disk was
  pulled out).
- **The copies of the maps stay from start to start**, but for two kinds, which lose their header (with another length
  the game would delete the copies after it too). The menu's (`port_menu_copy_empty`), as a real console's opening
  shows: with no copy, menu and music fade in after the film; with one, unseen behind it. And one whose header is not
  that of the player's own map (`port_copies_compare`): the game knows a copy by its path alone, and after a change to
  another language's files would call the disc dirty. Whether a console keeps any is not known.
- **The copies' full length**, 1.5 GB in all, is given before the first picture. A FAT stick writes it out as zeros,
  and Windows takes its room at once. On such a stick, and on Windows with less room than that, the runtime keeps the
  length itself (`map_copies.c`): each file is as long as what was written to it.
- **A copy that another program holds** as the game starts (Windows) is waited for, 10 seconds at most for all six: without
  it the game calls the disc dirty. A mark against writing on a file of `z:` or `n:`, as from a backup, is taken off.
- **The game copies its maps ahead by itself** while the menus and the levels are shown, one step for each picture.
  That kept a console's disc busy; a PC's disk stands idle most of that time. So in the menus the port asks for the
  next piece of a map, 1 MB, as soon as the last one is there, and the loading screen holds the copy up no longer
  between two pictures (`map_copy_advance_for_picture` in `src/loading.cpp`). The loading screen sleeps until the
  file thread finishes a piece or the next picture is due. In a level, and for each step that is no piece of a map,
  the pace is the original's, so a copy that failed is tried again no sooner than there.
- **The copies go to the disk as they are written**, as on the console: a thread of the runtime's (`port_flusher` in
  `map_copies.c`) flushes a file the game opened unbuffered, 4 MB and more at a time. The game has one thread for files,
  textures and sounds alike. It waits 0.15 s at most for such a flush, and not for the next four where that was too
  short: another program keeps the disk busy. It waits no longer either once the game stands and waits for it, as at
  a return to a checkpoint: the flush goes on beside it. It waits for the disk at a copy's end and from 32 MB behind. A flush
  that fails is a later write's failure, so no copy with a lost piece gets the header that calls it whole, and one cut
  off, also by the power, is made again.

## Saved games

A save is a folder of `u:` named by 8 hex digits, with its display name in `savename.port` beside the game's own
files. A new save takes the first free number, and a search gives them in the order of their folders' names, so the
game lists the profiles in one order on every system.

- **Whole or not at all.** The game writes a save's file over the old one. The runtime gives it a file beside that
  (`NAME.port-new-NUMBER`), puts it on the disk as the game closes it, and renames it to `NAME.port-whole`, from where
  on it is the save, and then to `NAME`. So a crash or a power cut leaves the save before or the new one, and once the
  game was told that a save is done, that one. A name another program holds is tried again for a second, then the file
  is copied over the old one; a copy cut off is made again at the next start. A new file that a virus scanner holds for
  longer than six seconds gets its place when the game next opens the save or lists the saves.
- **A new name.** The game makes a new save, deletes the old one, and only then writes the new one's file. The runtime
  keeps the old one until that is whole: with its name put away (`savename.old-` and the new folder's number), or still
  listed where another program holds the name. After an end in between it has its name back at the next start.
- **A new save that cannot be made** (a full disk, no room for another open file) leaves nothing, and the game says so.
- **A delete** takes the name first and finishes at the next start when it was cut off. While another program holds the
  name the save stays, whole. The game takes no notice, so the runtime tells the player.
- **A full disk.** The game does not say when a campaign could not be saved: its screen shows the same words. So the
  runtime keeps the room for one more campaign beside the saves (`port~saves.room`, 4 MB) and gives it up when a save
  finds none. The old save's room then takes its place. It never takes the 4.6 MB that the game wants to find free as
  a player signs in. Where it has none and the disk is full, a save is gathered in memory and written over the old
  one in one go at its close. Only an end in that write costs the save.
- **One call at a time.** Making, deleting and searching lock the folder against other threads and programs, and wait
  two seconds at most for a lock.
- **Leftovers.** A save that a program ended in the middle of making is not listed, and its name is free. The start
  takes away each folder of `u:` that is named as a save, has not changed for a day (a folder kept the same on two PCs
  may get a save's name long before its files) and holds nothing of the player's: a name, a picture, empty files or
  zeros, or a new name's copy of another save's campaign.
- **Signatures** are SHA-1 of a fixed prefix, the non-roamable flag and the data.

A save whose bytes the disk itself has spoiled is listed, and the game calls it damaged and offers to delete it. One
whose name is spoiled is not listed, and its files stay.

## Map packs

The game reads downloaded map packs by itself: at each start of its menu it asks for the packages on `t:`, reads
`patch.lvl` from each, and puts the package's map into a free place of the menu's list. `map_packs.c` answers that
search with what a player already has. Nothing is downloaded, and nothing is written.

- **A package**, for the game, is one map: a folder with a `patch.lvl` and the map's file. `patch.lvl` has 185,340
  bytes (0x2d3fc): its type (2), its sum, its kind (1), the map's path and number, its words, its flags and a picture.
- **A pack**, for a player, is a folder with a `patch.lvl` or a `patch_v3.lvl` in it, or both. It lies in a folder
  `content`, beside the player's `maps` folder or in the folder of `t:`, or one folder deeper.
- **A pack with several maps** has a `patch_v3.lvl`, which this version of the game does not know. In the four such
  packs that a player told us of, its size, as a phone rounds it, is that of a `patch.lvl` for each map of the pack, and
  the `patch.lvl` beside it names one and the same map, which is in none of them. Nobody here has seen inside one. So the
  runtime takes nothing for granted: it looks for records, 185,340 bytes with the type, the kind and the sum that the
  game asks for, wherever in the file they begin. For each one whose map file is in the folder the game gets a package.
  Its `patch.lvl` is that part of the file (`port_map_pack_start`). The `patch.lvl` beside such a file is passed over.
- **A package's name for the game** is made of its map's number, as in `t:\content\0001117d`, whatever the folder is
  called. The game ends a map's path at the first dot, and in a system link match the host sends that path to the
  others, so the same map must have the same path on every machine. Two packs with one map: the first counts.
- **What cannot be used** is told in the game's own way: for a pack with such a fault the game gets one more package,
  with nothing in it, and its main menu says that something is wrong.
- **The game's list** has 50 places, of which the disc's maps take 12. A map beyond the 38 left is refused. One with the
  number of a map that is there takes that one's place.
- **The flag that hides a map** in the list until a player has reached the campaign's last level is in the record, as
  for one of the disc's own maps. It does not say that a map was downloaded.
- **The log** has a line for all, one for each pack, and one for each record and for whatever else is in the pack's
  file, again only when something has changed:

      port runtime: map packs: 1 found with 2 maps, 1 of them good.
      port runtime: map packs: pack 1: patch_v3.lvl has 370680 bytes (2 records and 0 bytes), patch.lvl has 185340 and is passed over; 2 map files. The folder: ...
      port runtime: map packs: pack 1, byte 0: type 2, kind 1, sum right, map 70001. Its file has 52428800 bytes, version 8, this game's build, goes with the shared files here. The menu lists it.
      port runtime: map packs: pack 1, byte 185340: type 2, kind 1, sum right, map 70002. Its file has 44040192 bytes, version 8, this game's build, needs a shared.map 204 days newer than the one here. The menu lists it. No match on it can begin.

  A file that holds something else says so: `byte 0: 371320 bytes are no record: type 2, kind 1, sum right for 185660
  bytes` would be one with longer records. The menu lists a map with a fault of its own all the same, as on the console.
  Its lobby then says that the map could not be loaded, or the match ends as it begins. A sum of the whole map takes
  long, so a damaged one is named only once the game has given it up (`port/link/data_folder.c`). There is room for some
  70 lines; the first says how many are left out. The Android app keeps them apart from its short log (`port_app_keep`).
- **A report** has all of these lines without the folders' names, which stand at the ends of their lines for that. It
  has numbers of a pack and none of its words: neither a map's name nor which other build a map is of.
- Nobody has tried yet whether the packs that came with the game's later updates run on the disc's version.

`python3 port/menus/packs.py` plays packs made from the player's own maps, good and bad ones, from the menu to a match
and back ([port/menus/README.md](../menus/README.md), "Map packs").

## The program's end

- **A save under way is waited for** (`port_files_finish` in `files.c`), at the window's close, Ctrl+C and the game's
  own end: until no call that writes one is running and none has ended in the last 250 ms. After one second no other thread
  may begin one; after three the program ends all the same, since Windows gives five, and the save before stays.
- **The motors stop**, on every way out ("Rumble").
- **An end has 15 seconds.** A library that waits for a thread of its own would keep the program,
  unseen, and with it its folders. So on Windows no library is told of the end (`port_end_process`
  in `windows/start.c`). On Linux the program's own `exit` (`port/link/time_limit.c`) begins the limit, so
  each end that goes through it has it, a closed terminal too. Past it the process ends and says so.
- **The dashboard.** The port has none. Where the game asks for it the program ends with status 0. One line says which
  page it wanted, and a second, in a message too, what the player can do instead.

The statuses are in [port/README.md](../README.md), "When something fails".

## When a drive fails

The game can mistake a full disk for a bad disc. `drives.c` gives the cause on lines beginning `port runtime: drives:`,
in the Windows terminal or a Linux message when nobody reads the log.

| What happens | What the game shows | The line says |
| --- | --- | --- |
| the disk is full | a dirty or damaged disc, and the program ends; in a lobby, to all, that somebody failed to load the map, and no match begins with that map until the next start; a checkpoint that finds no room is not mentioned, and a death then begins the level anew | that it is full, and at the start how much room there is and how much the copies of the maps may still take |
| the drives' folder may not be written to | the same | the folder, and what to do |
| the profiles' folder may not be written to | too many profiles | the folder, and that the game's reason is not the true one |
| the folder of the game's files goes away | problems reading the disc; that map is not tried again until the next start | that the folder is no longer there |
| too little room for a save, and the player takes the game's offer to make some (its first choice) | nothing more: the program ends | which folder's disk is full, how much the game wants, how much is free and missing, and how many saves lie there and their size |
| the same page, for as many saves as the game can list (4,096) | the same | their number, and how to get rid of some |
| another copy of the game has one of the folders | nothing: this copy ends with status 2 | which folder, and which setting gives this copy another one |

Each reason is said once for the game's files (`d:`), once for the copies of the maps and the settings (`z:`, `n:`),
and once for the rest, with what to do. A missing file is no fault. Reporting a failed file call leaves its result
unchanged.

**Room for the checkpoints.** The two files for a level's checkpoints have their room (4.2 MB each) from the game's
start, as on the console, so a disk that fills up later costs none. The copies of the maps take theirs as they are
written.

**One copy per folder.** To protect maps and saves the game locks `z:`, `n:` and `u:` until exit. Linux locks the
folder, Windows a hidden `port~saves.lock` file. A second copy waits three seconds for the first to finish, then ends.
Give each copy its own `HALO2_PORT_ROOT`. A disk without folder locking cannot keep a second copy out.

At the start `port_drives_start` also writes a small file in each of the three and takes it away again. With
`HALO2_PORT_DATA_CHECK` set the look is made before the one at the player's files, and makes no folder.

## The fixed places

The port needs three ranges at addresses it cannot choose, since the game's own code has them (`host_memory.h`).
Everything else goes where the host puts it.

| What | Linux | Windows (64 KB units) |
| --- | --- | --- |
| the game's physical memory | 0x80061000 to 0x83145000 | 0x80060000 to 0x83140000 |
| the graphics memory | 0x83145000 to 0x84000000 | 0x83140000 to 0x84000000, with the game's last 0x5000 bytes |
| the graphics memory's second view | 0xf3145000 to 0xf4000000 | 0xf3140000 to 0xf4000000 |

The runtime holds them, with nothing behind them, before the program runs. A library may sit in one already (about 1
start in 14 on Linux and 1 in 11 under Wine). Nothing can move it, so **the program starts again by itself**, 20 times
at most:

- **Linux** (`places_linux.c`): the same process runs the program anew, first with the address randomisation off, then
  with a new layout each time. Nothing is said.
- **Windows** (`places_windows.c`): a new process of the same program is made stopped, its places are reserved from
  outside, and only then it goes on. The first process waits and ends with the second one's status; to Ctrl+C, the
  text window's close and whoever started them the two are one program. One line says what sat there.

**When no start helps** the program goes on, since a test may not need the place; the game's first call for its memory
then says what sits there and ends with status 2. In 5,000 starts on Linux and 1,200 under Wine that never happened.
A 32-bit Windows has no such addresses, and the runtime says so. `check-pc.exe` makes ten of these starts.

## Memory the game asks for without an address

`VirtualAlloc` with no address gives memory below 0x80000000 while there is room. The game counts on it: the allocator of
its caches (`src/physical_memory.cpp`) compares addresses as signed numbers, and with a higher one it loads no animation
ahead. Windows gives low addresses by itself. On Linux `port_pages_low` picks the place, from the top down to 0x10000000 and
then from the top again.

## One block at two addresses (the graphics memory)

The game reads a graphics resource at its physical address | 0x80000000 and locked bits at | 0xf0000000, so one block
must be seen at 0x83145000 and at 0xf3145000. The graphics folder calls `port_host_map_twin` from a start-up function,
after the runtime has the places (constructor priority 101) and before the game's constructors (102).

- **Linux:** an in-memory file, mapped shared at each address.
- **Windows:** a section of the page file's memory and two views. A view starts at a multiple of 64 KB, so the block
  begins at 0x83140000 and takes the game's last 0x5000 bytes with it: they have no access until the game's
  XPhysicalAlloc makes them its own. For that the runtime reserves the game's memory in two parts there.

## Memory for instructions written at run time

The graphics folder writes some of its work as the processor's own instructions while the game runs. Two calls give it
memory for them, at an address the host picks, 32 blocks at most:

- `port_host_code_pages`: written first, then made runnable by `port_host_code_pages_run`, never both at once, which a
  virus scanner may take for a bad sign. For code written once and run often.
- `port_host_code_memory`: read, written and run at once, for code the drawing on the processor writes anew for each
  draw.

Both give NULL with `errno` where the host has none or forbids it, and the callers go on without. A crash's report
names the block the address was in. On Linux the port's C code calls with the stack on a 16-byte boundary, on Windows
on a 4-byte one: written code aligns it itself where it must.

## SSE instructions at addresses that are not aligned (the fix-up)

`sse_fixup.c` does an SSE instruction that needs a 16-byte boundary, and faults because its address has none, itself,
and lets the thread go on. It is in every program that links the runtime.

**Why.** The console's compiler happens to put some of the game's stack buffers on such a boundary, and the game reads
the objects it builds there with instructions that need one. The port's compiler owes a `char` array no alignment. No
compile option answers that; the game source's own answer would be to align the buffer.

- **What it does:** the moves (`movaps`, `movapd`, `movntps`, `movntpd`, `movdqa`, `movntdq`), and the packed
  instructions of SSE and SSE2 that compute on 16 bytes of memory (`addps`, `mulps`, `shufps`, `paddd` and the rest),
  with any 32-bit memory operand. The optimised game has 32 of those that read through a pointer or an index, 31 of
  them in the physics. The result, the rounding and the marks the processor keeps are its own.
- **What it leaves** to what handled faults before: the rest, what cannot be read or written, a call to no code.
- **What it says** (`port runtime: sse fix-up: ...`): each new place once, up to 64 places, and the count at 1,000 and
  each power of ten after.
- **In front.** A constructor puts it in place. On Linux, host code that sets a SIGSEGV action of its own afterwards
  calls `port_sse_fixup_install` again.

### A crash and a stack overflow on Linux

The same handler writes a crash's line, for a bad address, a bus error, an instruction the processor lacks, an
arithmetic fault and an abort:

    port runtime: the game crashed: a bad address (signal 11), a read of 0x00000010, at 0xe83541c5 in liblate.so + 0x000011c5; callers 0x084ea980

For a call to where there is no code it names the address and what called it. The fault then goes on to the handler that
was there, or to the system's own end. A signal that another program sent is no crash.

At a **stack overflow** the kernel has no room for a handler, unless the thread has a signal stack of its own.
`port_host_fault_stack()` gives the calling thread one until it ends, with a page below it that faults. The runtime
covers the main thread, the game's and its own, `port/link/thread_start.c` the others in linked images. The line gives
the thread, the stack's ends and the callers.

## On Windows: the runtime's own names

41 of the calls the runtime gives the game, and 5 of `port/online/`'s, are exported by Windows's own libraries under
the same names, and do something else there: they would open a real drive for `d:\`. How the port's own are bound:

1. **Link order.** The port's objects go on the link line as objects, before any import library. A linker takes an
   import library's member only for a name still undefined.
2. **Nothing imports a namesake.** An object that imports one (`__imp__Sleep@4`) makes `lld-link` stop with "duplicate
   symbol", so a wrong binding cannot pass silently. Host code reaches the system through other names only: Windows
   calls the game does not use, the wide forms for files, or `GetProcAddress`.
3. **The platform headers never mark these calls `dllimport`.**

`test.py --windows` makes import libraries from DLL export lists. It checks the link map for all 46 names and that an
object which imports `Sleep` stops the link. Host code outside the runtime follows the same rule.

## The program's start on Windows

`windows/start.c` is the image's entry point (`/ENTRY:port_windows_start`). It stands in for the static part of
Microsoft's C library, so a Windows build needs the C library DLL and the system's DLLs alone, through import
libraries. In order it:

1. sets the crash report, and keeps room on the main thread's stack for one after a stack overflow;
2. gets the program its fixed places, with a new start where one is needed;
3. asks for the 1 ms timer, also with the window hidden, and for no window when a drive is not ready;
4. has the C library make the arguments and the environment, and handles the text window's events;
5. runs the constructors, by their priorities, calls `main`, and `exit` with its result.

- **The manifest** is in `start.c`'s own assembler lines, so no resource compiler is needed: UTF-8 for the plain calls,
  long paths, and the caller's rights. `lld-link` takes the resources of one object, so the details of a build with a name
  are there too, and an icon would have to be.
- **A player's start** goes to `launch_windows.c` as soon as the arguments are there ("Started by a player").
- **`exit` and `on_exit`.** `start.c` defines both: Windows's C libraries have no `on_exit`, and
  `port/link/start.cpp` ends a run with it. Nothing may import the DLL's `exit`. One thread ends
  the program; another that calls `exit` waits, and the graphics backend ends before the exit-time functions.
- **The link:** `port/probe.py`'s `WINDOWS_LINK_FLAGS`, the port's objects first (with `start_msvcrt.c` or
  `start_ucrtbase.c`, by the C library), then the C library's import library, then `kernel32`, `ntdll`, `winmm` and
  `ws2_32`.

### Started by a player

`launch_windows.c` takes over when a player starts the program: with a double click, by its name in a player's folder, or
through `play.cmd`, which says so in `HALO2_PORT_START_FILE`. Every tool here sets `HALO2_PORT_WINDOW` or gives the
program no text window of its own, and starts the game itself.

This process is not the game. It starts the program twice more, for the look at the player's copy, which prints its folder,
and for the game with that folder, and waits in the text window. So an end that the game cannot report itself, a graphics
driver's or Windows's, is still told in plain words. (That Windows did not let the program begin, or that it is of another
build, only `play.cmd` can say.) The status is 0, or 1 when it has said what went wrong. It also

- takes a copy that is dropped on the program (`play.cmd` hands on the whole line it was started with, since the command
  interpreter breaks a name with `&` in it), and chooses the window, the graphics card, the sound and, with a folder
  `drives` beside the program, the place of the saves, all behind the player's settings file;
- keeps `log.txt`, the last game's `log-before.txt`, `output.txt` and `window.txt` beside the program. It holds the log
  open, so a second start from the folder finds the first one and ends.

**The text window** goes away with the game after a double click, unless something went wrong or could be better: a
damaged file, a full or missing disk, no memory addresses left, the processor in the graphics card's place, no sound, no
music, a line or a key in the settings file that is of no use. Then it says so and stays until Enter is pressed;
`play.cmd` keeps it each time. The program is linked as one for a text window, since the copy's progress is read there
too, Ctrl+C ends a game whose window never came, and the tests, a launcher and the command interpreter wait for its end.

### Ctrl+C and the console's other events

By the system's default they end a program at once. The start-up's handler writes one line and ends it through `exit`,
with the same status (0xC000013A). For Ctrl+C and Ctrl+Break a thread of the program's own does that, so a second
press reaches the system's default, should a function for the end never finish. For the text window's close, a
sign-out and a shutdown the event's own thread does it, since the system ends the program when the handler returns, or
after a few seconds.

### A crash's report

An exception nothing handles writes `port windows: crash: exception ... at ... (image base ...)`, with up to twelve
callers, then where every thread is, and at the end one line in words, which a player's start shows:

    port windows: the program crashed: WHAT; in WHERE, exception 0x... at 0x... (the line "port windows: crash:" further up has its callers)

For a call to an address that holds no code WHAT names the address, what called it and the library that lies in; the
callers further up are the program's own alone.

Where `make-report.cmd` is beside the program the line ends with the file to send, as does Linux's crash line with
`make-report.sh`. The program ends with status 3. The list of threads is written by a thread of the report's own,
since the one that crashed may hold any lock, and ends after 10 seconds at the latest. After a stack overflow that
thread writes the first line too; each thread keeps 16 KB of its stack for it.

**A timed run** (`HALO2_PORT_WINDOWS_SECONDS`) ends the program through `exit` with status 5 and the same list;
`HALO2_PORT_WINDOWS_PLACES_FILE` asks for the list while the program runs: make the file, wait until it is gone, and
read the list on the standard error.

## The host layer for the port's other folders

Host code for graphics, sound, the window and the network is written against C and POSIX names. `windows/` has one small
header for each such header they include, and each includes `host_windows.h`. A Windows build puts
`-Iport/runtime/windows` first, compiles the file as it is and links it with the host layer's three files
(`WINDOWS_HOST_LAYER` in `test.py`). It gives them:

- files and folders, with `rename` over an existing file, reads and writes at an offset, and times to 100 ns;
- threads, mutexes, conditions, sleeps on the steady clock, a thread's processor time, and the number of processors
  (`sysconf`);
- prints to any stream (`snprintf` by C99's rule), the float forms of the maths calls, and the ones the 32-bit DLLs
  lack (`log2`, `exp2`, `lrint` and their like);
- `dlopen`, `dlsym`, `dlclose` over the system's loader. A Windows library's calls are standard calls, so the
  pointer's type must say `__stdcall`. There is no `dlerror`, no `openat`, no new process and no `mmap` (use
  `host_memory.h`).

### What a Windows PC does and Wine does not show

The host layer, the start-up and `memory.c` follow what Windows documents. `windows/strict_system.c` plays such a
Windows in the host layer's test:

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
| a disk that fills up may take a part of a write, which under Wine the C library calls a failure, for an older call's reason | the part counts as written, and the next write fails for want of room |
| the C library may end the program for an `fopen` mode it does not know | the mode is read here; an unknown one fails |

It needs a 64-bit Windows, and version 1903 of Windows 10 or later for letters outside the code page. An older one has
every call the port imports, but nobody has started the game there.

## The checks a player starts first

**`check-pc.exe`** (`windows/pc_check.c`). `pc_check.py FOLDER` builds it into a player's folder, with `by-hand.txt`, the
list of what a person has to look at. Both lists are in [port/README.md](../README.md), "What only a Windows PC can show";
`pc_check.py` reads the second one there, so that heading and the form of its lines have to stay. Each part has a process of
its own, so a driver that crashes ends its part only. No microphone is opened, no setting changed. `pc-check.txt` holds fixed
words and numbers, and a card's or a library's name through a filter. What is wrong with the player's copy names folders, so
it stands at the end of the window alone.

**The build's name.** A program that was built with one says it first in its log, `port build: NAME`, and its start file
has the same (`HALO2_PORT_START_FILE` in `play.cmd`, `build=` in `play.sh`). Where the two differ, one of the files stayed
from another version: the start file then starts nothing and says so. Both checks and `report.txt` tell it too.

**The file for a helper**, `report.txt`. `check-pc.exe --report` (`windows/report.c`) and `check-pc.sh --report`, each
behind its double click, write the check's text with the build (`version.txt`, the program's size and `cksum` number, its
name), the settings that are not the game's own, and the last two logs, of a long one the first 96 KB and the last 384 KB.
Where the folder takes no file it goes to the temporary folder, on Linux to the folder of the saves. All of it goes through
one filter, whose rules are at the head of `windows/report.c`: below a known folder only the port's own folders and a plain
file name can stay, and below the home folder nothing. `report_cases.py` lists what the file must never hold, each kind with
the lines that test it on both systems. A new line of the log that quotes something gets its case there first.

**`linux/check-pc.sh`** is a script, since a program of the port's own would not start just where it is needed. It looks
at 32-bit programs and each 32-bit library the game needs, the graphics driver, the sound, the decoders, the gamepads, the
folder of the saves and its room, how the last game went, the lines of the settings file that are of no use, and the
player's copy of the game. It ends with one command that installs what is missing, for the families of Debian, Fedora,
Arch and openSUSE (only Ubuntu's names were looked up in its own lists), and leaves the same words in `pc-check.txt`.

## On a Linux desktop

**`linux/play.sh`** passes on its argument, else `HALO2_PORT_DRIVE_D`, else its own folder if it contains `maps`.
Otherwise the program uses the last copy or asks. The script sets defaults for window, graphics and sound and uses a
neighbouring `drives` folder when present. `sh play.sh --menu` adds a desktop entry, and a start from a new location
repairs one whose file has gone. A start that failed, a missing window or a missing SDL 3 behind SDL 2 brings up
`check-pc.sh`. A double click on the program itself runs the neighbouring `play.sh` (`start_beside.c`).
`linux/folder.py FOLDER PROGRAM` makes a test folder, not [the one that is handed on](../link/README.md#a-folder-for-a-player-on-windows-and-on-linux).

**After a game** `play.sh` shows one message, in the log's own words, when the next game could be better: no sound, no
music, a line of the settings file or a key in it that is of no use. A game that the system killed, as when the PC has no
memory left, gets one too. systemd may then ask all that was started with the game to end, so the script outlasts that
request and starts the message in a group of its own; `systemd-oomd` ends it at once, and `check-pc.sh` says it later. No
message comes in a terminal, where the lines are read already, nor where `HALO2_PORT_WINDOW` was set for `play.sh`.

**The log** (`player.c`). Where nobody reads the standard error (the null device, the system's own log, the file in which
older desktops collect every program's lines), the lines go to `log.txt` in the folder of the saves. The game before is in
`log-before.txt`, and a second copy that is refused writes `log-second.txt`. A terminal, a pipe or any other file has a
reader and is left alone; a reader that goes away does not end the game. The `play.sh` of a player's folder keeps a
terminal run's log too, and links the last two beside itself.

One of its first lines, on both systems, says which settings the game was started with, and which of them are from
`settings.txt`; of a value that could name a folder, a file, a device, an account or an address it says `(given)`.
Past 8 MB (`HALO2_PORT_LOG_MB`) the middle is taken out in the file, and one line says how much; the first and the last
256 KB stay. A crash waits for a cut to end, two seconds at most.

**The messages** go through the program the desktop has for them (zenity, kdialog, xmessage or a notification), on
Windows in the system's own message window. The game waits for none. Each says what is wrong and what to do next, and so
does each failing line of the two checks: their tests refuse one that does not.

**No window to open.** Where nobody reads the lines, or with `HALO2_PORT_WINDOW_NEEDED=1`, the player
gets the reason in a message and the program ends with status 4. Otherwise it goes on without one.

**Older Linux systems.** The headers of glibc 2.38 and later give the calls that read numbers (`strtol`, `sscanf` and
their like) names of 2.38. `older_linux.c` supplies all but those for wide text. `linux/test.py` holds the program to 2.34,
the folder maker to 2.35.

## Gamepads

On Linux the port reads the kernel's event devices in `$HALO2_PORT_INPUT_DIR` (default `/dev/input`), whichever window
has the focus. It looks for a new pad as soon as the folder changes, and every second in any case. A device that reports
`BTN_A` and a stick or a direction pad, or has a map's line (below), is a gamepad; some keyboards claim the button alone.
The user needs the right to read it (the group `input`, or the desktop's access list); the log names a pad without it.
`HALO2_PORT_GAMEPADS=0` disables both backends. Until a device first tells of its sticks the kernel says 0 for them, on
many pads the far left and up: such a pad counts as at rest.

**Which port a pad gets.** The first one connected gets the lowest free port. A returning pad gets its old port if free:
Linux knows it by its number and socket, then by its number alone, and two pads that report the same of both can trade
places. Windows tells only which of four places a pad has. One that went alone comes back into its own; of several, the
first one back may get the lowest free one. If players have changed places, plug all pads in anew in the right order.

**Who is player one.** The game remembers the last profile of each of its ports, and the keyboard and a pad come in either
order. So whoever first presses start or A at the title gets the game's first place, and the one that was there takes the
other (`input.c`). A press that ends a film does not count, and a gamepad script has an order of its own.

**A gamepad in two halves.** The kernel shows each half of a pair of Nintendo's Joy-Con as a device of its own. A left
and a right half play as one gamepad: new ones in the order they come, and two that have played together find each
other again. One alone waits without a port, and the log says so. To join two that played with others, hold L and R on
them at once. When one half goes, the gamepad is gone for the game. The small buttons on each half's edge do nothing.

**A pad shown twice.** On Linux a program's pad beside a real one waits for a press that the real one does not share, and
the log says so. It can take a silent pad's port. With no real pad it plays at once, until one shares twelve presses in
a row with it at a nearly constant delay: that one gets its port. A real pad that the program has closed is no fault.

**A pad that goes** brings up the game's own dialog, which pauses the campaign and not a shared match. The keyboard can
answer for its player with the next key. When three pads have the other ports, a fourth can share the keyboard's
(`port_gamepad_lend`): the game reads both and sends rumble to the pad.

| Game button | Where the game reads it | Linux | Windows |
| --- | --- | --- | --- |
| A, B | analog 0, 1 | `BTN_A`, `BTN_B` | A, B |
| X, Y | analog 2, 3 | `BTN_X`, `BTN_Y`; for PlayStation and Nintendo pads, whose drivers name them by place, the other way round | X, Y |
| black, white | analog 4, 5 | `BTN_TR`, `BTN_TL`, the bumpers; `BTN_C`, `BTN_Z` on a pad with no bumpers, such as the console's own | right, left bumper |
| left, right trigger | analog 6, 7 | `ABS_Z`, `ABS_RZ`; or `ABS_BRAKE`, `ABS_GAS`; or `ABS_HAT2Y`, `ABS_HAT2X` where they slide (Steam's own pads); or `BTN_TL2`, `BTN_TR2` where the pad has no axis for it | the triggers |
| dpad up, down, left, right | bits 0x01, 0x02, 0x04, 0x08 | `ABS_HAT0Y`, `ABS_HAT0X`, or `BTN_DPAD_*` | the same |
| start, back | bits 0x10, 0x20 | `BTN_START`, `BTN_SELECT` or `KEY_BACK` | the same |
| left, right thumb | bits 0x40, 0x80 | `BTN_THUMBL`, `BTN_THUMBR` | the stick presses |
| the sticks | x and y, -32768 to 32767, y up | `ABS_X`, `ABS_Y`, `ABS_RX`, `ABS_RY`; or `ABS_Z`, `ABS_RZ` for the right one, where the triggers are elsewhere or at rest on `ABS_RX`, `ABS_RY` | as they are |

`HALO2_PORT_GAMEPAD_SWAP_XY=1` swaps X and Y on every pad, `0` on none.

**What the game gets.** The dead zone (9000 of 32767, so the push begins at 27 % of the way), the stick's shaping, the
look speeds, the slowing near a target, the shots drawn to it, the climb of the look in fire and the trigger limits
are the game's own code. The port adds none, takes none away:

| On the pad | The number the game gets, against the console's pad at the same place |
| --- | --- |
| Xbox pads, the console's own pad on a PC, any pad on Windows | the same |
| a PlayStation pad's stick, 256 steps | the same at each step; one step is a hundredth of the push |
| a Nintendo pad's stick | at most 1 of 32767 off |
| a trigger of 1024 steps | the 256 steps of the console, the same on both systems |
| A, B, X, Y, black, white; a trigger that is a key | all the way down or up: today's pads do not say how hard they are pressed |

### Rumble

The game's two motor speeds are sent when they change: on Linux as one effect of the device (left is the strong motor),
again every 30 seconds, on Windows through the gamepad library or a pad's own reports. The motors stop when the program
ends: by the runtime at `exit`, by the start-up at any other end on Windows, and by the kernel on Linux.

### A quick tap between two reads

The console's game reads its gamepads once a picture, 33.4 ms (40 with the 50 Hz standard), and sees what is down at that
moment. A real gamepad is read just so, and in a picture that takes longer `input.c` looks where the console would have:

| What the player did | What the game's reads give, as on the console |
| --- | --- |
| held a button | down at each |
| a tap that is down at a look | one press |
| a tap shorter than a picture that begins and ends between two looks | nothing |
| let a button go and pressed it again between two looks | down at each |
| two taps in one long picture, each down at a look | down, up, down, up at the next reads; of more taps two are kept |
| pressed and let go while the game read nothing for a second or more, as when a level loads | nothing |

For scripts and the window's keyboard two presses between reads are kept, and one across a gap of a second.

While another program is in front of the game's window (`port_gamepad_away`, for the window to call) a pad reads as
plugged in with nothing held, and its motors stand still. Back in the game a stick counts at once, and a button held
since then when it is next pressed. A film forgets what was pressed and let go before it (`port_gamepad_film`).
A trigger that reads 30 of 255 or less is let go: after each map's start the game takes any value above 0 for a pull
until the trigger was well down once, and a PC's gamepad may rest a little above 0.

### Maps for pads with another layout

The kernel has drivers for the pads of a few makers. Of any other it only counts the buttons, whatever is written on
them: from `BTN_A` on, or from `BTN_JOYSTICK` on where the pad calls itself a joystick, as many older ones do. The
port on Linux finds out which is which, in this order:

1. **The player's own line** for the pad, or a launcher's (below).
2. **The maker's habit,** for two pads by radio: Nintendo's Switch Pro Controller on a kernel before 5.16, and an Xbox
   One pad with its first program.
3. **The window library's list.** SDL, which opens the game's window, has lines for some 250 kinds of pad among the
   constants of its file. The port reads them there, since SDL itself would open every gamepad a second time. Of a pad
   with Nintendo's letters the line that goes by the places counts.
4. **The likely order,** on Windows too: 13 or 14 buttons from `BTN_A` on and two sticks are read as a PlayStation
   pad's. In SDL's list all 25 models of that kind with six axes have this order, and 22 of the 32 with four axes.

None of these pads was tried: the tests answer as the kernel would. One that is still unknown needs a line in the form
of SDL's game controller mappings:

    GUID,name,a:b2,b:b1,x:b3,y:b0,leftx:a0,lefty:a1,dpup:h0.1,...,platform:Linux,

The backend reads `SDL_GAMECONTROLLERCONFIG_FILE`, `SDL_GAMECONTROLLERCONFIG`, `HALO2_PORT_GAMEPAD_MAP_FILE` and
`HALO2_PORT_GAMEPAD_MAP` once, in that order; of equal lines the last wins, also over the kernel's names.
`SDL_GAMECONTROLLER_IGNORE_DEVICES` (`0x045e/0x028e,...`) leaves devices out, and
`SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT` all others, on Windows too. While no gamepad plays, the log names one that
needs a line, with the digits to look for in SDL's list. A line fits by the bus, the vendor and the product, or the name;
one with the same version goes first, then one with a check of the pad's name. The log names the map used.

| In a line | On the device |
| --- | --- |
| `bN` | the N-th key code it reports, from `BTN_JOYSTICK` up, then from 0 |
| `aN`, `+aN`, `-aN`, `aN~` | the N-th axis but for the hats (one that slides, such as a touch pad, counts as two axes); its halves; reversed |
| `hN.M` | the N-th hat, 1 up, 2 right, 4 down, 8 left |
| `leftshoulder`, `rightshoulder` | the game's white and black |
| `guide`, `misc1`, `paddle1` to `paddle4`, `touchpad` | nothing: the console's pad has none |

### Gamepads on Windows

`gamepad_windows.c` loads the system's gamepad library as it runs (`xinput1_4.dll`, then `xinput1_3.dll`, then
`xinput9_1_0.dll`; `HALO2_PORT_GAMEPAD_LIBRARY` names another), since its two calls bear names of the game's
own. One thread polls library and mapped pads every 8 ms. The game reads the latest sample without waiting for the
driver. Another thread looks for new pads once a second and for returning ones four times a second. It sends motor
speeds even on a change of focus. At exit the runtime sends the stop itself before it returns.

**Pads read by their own reports.** The library leaves out PlayStation 4 and 5 pads, the Switch Pro Controller and the
Joy-Con. `gamepad_reports.c` reads them, wired or wireless, and drives their motors; `gamepad_playstation.c` and
`gamepad_nintendo.c` know each kind's reports, in the forms of open drivers. No real pad was tried on Windows. A pad
takes a port with its first readable report. No report to a pad is waited for, so one out of reach does not hold up
the others. After three refusals the motors are left alone until the pad wakes. A pad sending steady reports
(Nintendo's full reports or a PlayStation pad's long ones) leaves its port after two silent seconds even if the
runtime cannot write to it. A Nintendo pad that wakes with short reports is asked for its measures and full reports again.

- **PlayStation.** A wireless pad changes to a longer form with the first motor report from any program, and is read
  in both. The game sends none before its first rumble, and repeats held speeds every two seconds. The PlayStation 4
  pad's wireless adapter has no port while no pad is at its other end.
- **Switch.** On a cable the pad is silent until the runtime has greeted it, however long that takes. Then it is asked
  for the measures of its sticks and for full reports. A wireless one that does not answer is read by its short
  reports, without measures, and as the program ends each goes back to those. Held speeds are repeated 20 times a
  second. One to four of its lamps show its port, as on a Linux PC; left alone, a wireless one's blink on.
- **Joy-Con.** Windows remembers pairs by device path for this run. A spare half can step in when one goes.
  To join halves that played with others, hold L and R on them at once. The left half has the strong motor.
  SL and SR do nothing. Each side of the charging grip is asked which half sits there.
- **Shown twice.** If an Xbox pad already plays, such a pad waits for a press of its own, unless it had a port before
  and the Xbox pad stayed while it was away. If the Xbox pad comes later, press times and sticks are compared: after
  twelve matching presses at nearly the same delay, at least four with a stick pushed, the Xbox copy takes the port.

**Other pads and custom maps.** `gamepad_windows_maps.c` reads the others, and one of those above that has a line in the
port's two settings, by a map. It takes `platform:Windows` lines with a GUID ending in `0000`: from the port's map
setting first, then its file, then SDL's lines and file. For a pad with no line the port has maps of its own: 48 models
in `gamepad_windows_known.h` (for the PlayStation 3, with a cable for the Switch, Logitech's with their switch at D,
adapters for the PlayStation 2's pads), and the likely order of "Gamepads" once the sticks rest in the middle, which a
flight stick's throttle and a wheel's pedals do not; the log says that this is a guess. This reader drives no motors. A
new mapped pad joining library pads, or the reverse, waits for a button press, unless it had a port before. Presses
within 150 ms of the other kind count as one.

### A scripted gamepad

For a run with no input device `HALO2_PORT_GAMEPAD_SCRIPT` names a text file of timed steps for a gamepad in the first
port, on both systems; no other pads are looked for. One step a line, `#` starts a comment:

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
    screen:0x6 focus 4             # the main menu in front: its focus brought to row 4
    screen:0x6:4 tap a-button      # and there: a press
    level mark                     # the next level's start, its tick 0
    +525t tap a-button             # that level's tick 525
    now   drop                     # at once, when this line is read

Buttons: `a-button`, `b-button`, `x-button`, `y-button`, `black-button`, `white-button`, `left-trigger`,
`right-trigger`, `dpad-up`, `dpad-down`, `dpad-left`, `dpad-right`, `start-button`, `back-button`, `left-thumb`,
`right-thumb`.

| A time | Counts |
| --- | --- |
| `N`, `+N` | seconds, from the start or from the line before |
| `Nr`, `+Nr` | the game's reads of the first pad, about one a frame. The step is made just before the read, so it lands there however slow the frames are |
| `Nt`, `+Nt` | the game's ticks, 30 a second at its own pace, added up over the levels |
| `level`, `levelN` | the next level's start after the line before; the Nth level's since the script began |
| `screen:ID`, `screen:ID:ROW` | after the line before, the first read at which the game's screen of that number is in front and takes a button; with a row, that row of its list must have the focus. The numbers are in [port/menus/README.md](../menus/README.md) |
| `maybe:ID`, `maybe:ID:ROW` | the same for a screen that may not come: the line is passed over when the next `screen:` line's is there |
| `players:N` | after the line before, the first read with N players in the game's session |
| `now`, `now+N` | from the moment the line was read, on any of the three clocks |

- **Steps** at one time reach the game as one state. The log has each as it is made, and each line that cannot be read.
- **`tap`** is down for exactly one of the game's reads. Taps on one pad wait for each other.
- **`focus ROW`** taps the direction pad up or down until the focus is on that row, waits for a row that
  is not there yet, and goes back when the game moves the focus, until the pad's next step.
- **A screen** counts by the game's own rule: not while it opens or closes, nor behind a dialog or a
  film. A line that has waited for half a minute says what is in front instead.
- **`drop`** takes away the pad's earlier steps that are not made yet, but not the end of a press.
- **`mark`** changes nothing: a time for the next line to count from.
- **`pad N`** (1 to 4) gives a step to another port. Its first step plugs that pad in.
- **A level** counts as begun when the game's tick count is set up again or goes back into a
  level's first 30 ticks. So a level with an opening scene counts twice: at the opening, and where
  the play begins. A save restored further on is no new level, and the log says so.
- **A film or a slow frame** can put timed presses on the wrong screen. Wait for a screen, read, tick or level.
- **A followed script** (`HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1`): lines added while the game runs become steps, so a
  program that watches the game can press the next button. Of lines read together the first `+TIME` counts from the
  read; begin each lot with a `now` line.
- **Its ports** are the script's from the program's start, so the window's keyboard takes the next one.

## Choices where the game's code shows no value

- **Tick count:** milliseconds since the runtime first read the clock, round again after 49.7 days.
- **Performance counter** and timed waits use a steady nanosecond clock. The game reads the [processor
  counter](../compat/README.md#the-processors-time-stamp-counter) at the console's rate.
- **Threads** get 1 MB of stack at least, and their priority from the host.
- **Errors the game never compares:** bit 29 set, with the host's `errno` in the low bits.
- **File sharing modes** are not enforced. A file's attributes are a folder's or a normal file's; setting them changes nothing.
- **File times:** units of 100 ns from 1601-01-01 UTC, cut and never rounded up, the same on both systems: the game
  compares its font table's time exactly.
- **The cluster size** is 0x4000, the unit the game counts saves in. **Free memory** is capped at 1 GB. Linux counts
  free RAM without reclaimable file cache.
- The default heap aligns to 16 bytes. There are no memory units. Every section name gives the same stand-in address,
  because the whole image stays in memory.
- **Floating-point state** is kept for each thread, up to 8 deep. **Launching** a console program does nothing.

## What is not done

- **The tests use Linux and Wine,** and stand-ins for pads. Players report games on Windows 10 and 11.
- A power cut in a save is worked out ("The tests"), not made. A disk that says it has written what it has not was
  not tried. A stick's file system (FAT) and a server's folder were tried as stand-ins, not as the real things.

## Rules

- A setting has its line in `settings_table.h` and is read with `port_setting`.
- Never import a name the runtime supplies to the game ("On Windows: the runtime's own names").
- `test.py` (with `settings_test.py` in it), `linux/test.py` and `pc_check_test.py` pass before
  a change is handed on: on Linux, and as Windows programs with both C libraries.
- A thread that host code starts calls `port_host_fault_stack()` first.
- A line for the player goes through `host_player.h`, in words a player can act on.
