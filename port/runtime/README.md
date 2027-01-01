# The port's runtime: system services

`port/runtime/` answers the game's system calls: files, saves, threads, the clock, memory, gamepads. It also has the
program's start on Windows and on a Linux desktop, the settings, the log, and the two checks that tell a player what the
PC lacks. Graphics, sound, network and window have folders of their own, and the C library is in `port/compat/`.
The opening comments explain what the game passes to the calls and which results it checks.

## How it works

**The game finds a call by its name.** `PORT_EXPORT` in `runtime.h` gives the port's function
the name the game's object asks for and checks its type against the platform header.
See [how the names differ on x86 and ARM](docs/calls.md#how-the-games-objects-find-the-runtime).

**The console's drives.** `d:` is the [disc image or game folder chosen at startup](../link/first_start.c). The runtime refuses writes to an image.
The other drives are folders. [`port_drive_folder`](paths.c) maps `u:` to the [profiles and saves](../docs/saves.md). `z:` and `n:` hold the copies of the maps.
The runtime looks up a path such as `d:\maps\x.map` at each call, ignoring case ([files](docs/files.md)).

**[The fixed places](docs/memory.md#the-fixed-places).** The game's code contains addresses the runtime
must reserve. A library in the way can force a restart.

**[Saving a game](docs/saves.md#saved-games).** See how the runtime protects the old save
and what happens when there is no room for a second file.

## Another host

The [platform headers](../platform/README.md) describe calls **from the game**.
The [host headers](docs/calls.md#c-calls-for-the-ports-host-code) describe what other port
folders ask of the runtime. Under both, the port calls the host's C library and operating system.

**Without POSIX threads**, follow [windows/pthread.h](windows/pthread.h). Put a header of your own
on the host C include path. [host_windows.h](host_windows.h) declares the subset Windows supplies.
Implement the thread calls as [host_windows_threads.c](host_windows_threads.c) does.
Graphics and sound use them directly. Keep the game's waits in [clock_threads.c](clock_threads.c).

- Supply joinable and detached threads, stack sizes, thread-local storage, one-time initialization,
  recursive mutexes, condition variables and atomics. Timed game waits use a monotonic clock.
  Also supply thread IDs, wall time, thread CPU time, yield and sleep. See [monotonic.h](monotonic.h).
- For [files](files.c), keep offset reads and writes, directory searches, flushes and replacement by rename.
  The [Windows host layer](docs/windows.md#the-host-layer-for-the-ports-other-folders) also shows
  the C library, environment and dynamic loading calls.

**Without `mmap`**, start at `the host's pages` in [memory.c](memory.c).
Supply the operations listed there in a header like [memory_windows.h](memory_windows.h).
Reserve the [fixed ranges](host_memory.h) before the game starts. See [places_linux.c](places_linux.c)
and [places_windows.c](places_windows.c). Commit, protect and release pages.
Check `PORT_HOST_UNIT` in [memory_linux.h](memory_linux.h). The plain ARM64 link assumes
4 KB pages. The [loader build](../compat/not_x86/docs/arm64.md#a-position-independent-start-on-64-bit-linux)
aligns mappings for 16 KB pages. Windows maps views at multiples of 64 KB.

Map the same graphics storage twice. See `test_twin_block` in [memory_test.cpp](memory_test.cpp).
A write through either view must be visible through the other at once, even for software drawing.
Without two views a fork would have to translate every access to the same block.

[code_memory.c](code_memory.c) can report failure and let the renderer use loops.
[window_room.c](../window/window_room.c) reserves space only on 32-bit hosts.
On ARM Linux [arm_faults.c](arm_faults.c) maps a separate signal stack.
For the standalone ARM64 program adapt [thread_start.c](../link/thread_start.c) and
[low_memory.c](../compat/not_x86/low_memory.c) together. The game's code, callbacks, heap and
stacks must fit [below 4 GB](../compat/not_x86/docs/arm64.md#where-the-two-meet).
Set each stack before the thread starts. Reuse it only after the thread has been joined.
The [Mac](../macos/README.md#how-it-works) translates addresses when that range is unavailable.

Test the host calls first with [windows/host_layer_test.c](windows/host_layer_test.c) as a model.
Then try `clock_threads`, `memory`, `files`, `saves` and `input` in order.
Use `python3 port/runtime/test.py --family memory` on an x86 Linux PC or
`python3 port/runtime/arm_test.py --arm64 memory` for [ARM Linux](../compat/docs/arm.md#64-bit-arm-linux).
Replace `memory` with each name. Adapt the runner's build and launch commands for a new OS.
ARM skips the x86 code test. Run the skipped [restart test](places_test.cpp) on the target.

## The files

| Selected files | What they do |
| --- | --- |
| `runtime.h`, `handles.c`, `errors.c` | the names the game asks for; the one table of handles; the last error |
| `clock_threads.c`, `times.c`, `game_waits.c` | clock, threads, waits; file times; how long the game waited in its own loops |
| `files.c`, `file_search.c`, `paths.c`, `drives.c`, `lost_files.c`, `map_copies.c` | files and searches; console paths; what is wrong with a drive; files whose disk went away and came back; the copies of the maps |
| `disc_files.c`, `disc_image.c` | the disc drive `d:`, whether it is a folder or [an image of the disc](docs/files.md#the-disc-drive-as-a-folder-or-an-image); the one reader of an image |
| `saves.c`, `save_*.c` | saves: written, renamed, searched, signed |
| `level_data.cpp`, `level_parts.cpp`, `level_memory.h` | a level's data as it comes from the file, and the parts that it is read in: what the game has no room for is left out, with a line in the log. If the game cannot start the level at all, the player hears why. Built as game files are. Their tests are in `../compat/level_limits/` (`../compat/level_limits_test.py`) |
| `map_packs.c`, `map_pack_records.c` | the player's own [map packs](../docs/map_packs.md): the search for them, and the two lists that one of them has |
| `map_pack_maps.c`, `map_pack_entries.c`, `map_pack_layout.h` | what a map's own file says of it, a list in a form that the game does not know, and the places in both |
| `memory.c`, `memory_*.h`, `code_memory.c`, `places_*.c` | the console's memory, pages for written code, the fixed places |
| `sse_fixup.c`, `sse_instructions.h` | unaligned moves done for the game on a PC, on both systems |
| `fault_*.h`, `program_end_linux.h`, `arm_faults.c` | on Linux: the report of a crash or a stack overflow; the program's own interrupt and the limit for its end. The headers are parts of the two `.c` files |
| `crash_frames.h` | who called the place of a crash, from the thread's stack, for both systems' reports |
| `input.c`, `input_presses.h`, `stick_reach.h`, `gamepad_*.c`, `gamepad_script_*.h` | the four ports, which presses the game sees at each read, how far a stick reaches, the gamepads of each system and the scripted gamepad, including its file, screen waits and level count |
| `console.c` | language, video standard, region, launch |
| `settings_table.h`, `settings.c`, `settings_*.h`, `settings.py` | [every setting](../docs/settings.md) and [how to add one](#adding-a-player-setting) |
| `settings_window.py`, `windows/settings_window*.[ch]`, `windows/settings_pages.[ch]`, `windows/settings_cards.[ch]`, `windows/settings_keys.[ch]` | `halo2-settings.exe`, a window for the player's `settings.txt` on Windows: its pages are made from `settings_table.h`, with plain words of their own in `settings_pages.c`. A second copy of the program lists the graphics cards (`settings_cards.c`), so that a bad driver cannot take the window with it. A key is set by a press of it (`settings_keys.c`), and has the name that [`window_map.c`](../window/window_map.c) reads |
| `windows/saves_folder.[ch]` | where the game's saves and settings are when a player starts it, a folder `drives` beside the program among the places: for `check-pc.exe` and `halo2-settings.exe` |
| `windows/settings_key_lists.[ch]`, `windows/settings_key_page.[ch]` | The Keys and Keys in menus pages use the game's reader in [`window_map.c`](../window/window_map.c). `settings_key_lists.c` checks each edit with that reader and writes a whole map if a list of changes cannot express it. `settings_key_page.c` draws the rows, handles input and keeps each page's Undo history. |
| `windows/settings_folder.[ch]` | what that window does with the files beside it: the version, which `port_build_named` (`report.c`) reads out of `halo2-port.exe`, and the starts of `halo2-port.exe` and [`update.cmd`](docs/windows.md#the-update-file) |
| `windows/settings_change.[ch]` | changes single lines of the player's `settings.txt` for a program beside the game, and leaves the rest of the file as it is |
| `player.c`, `log_limit.c` | the log, the messages for a player |
| `launch_windows.c`, `start_beside.c`, `linux/play.sh`, `windows/play.cmd` | the game started by a player |
| `windows/update.cmd` | a newer build, fetched when a player starts this file ([how](docs/windows.md#the-update-file)) |
| `windows/start*.c`, `host_windows*.c` | the program's start on Windows; the host layer |
| `pc_check.py`, `windows/pc_check*.c`, `windows/report*.[ch]`, `linux/check-pc.sh`, `linux/make-report.sh` | the checks and the file for a helper |
| `host_*.h` | the C calls for the port's other folders ([the list](docs/calls.md#c-calls-for-the-ports-host-code)) |
| `older_linux.c`, `build_version.py` | the names an older Linux has; which build a folder holds |

## Adding a player setting

Check [what belongs in the port](../README.md#how-to-help) first. Follow `HALO2_PORT_WIDESCREEN`
for a switch that starts off.

1. In [settings_table.h](settings_table.h), find the player's `GROUP` for the subject.
   Add a `ROW` explaining the choice, then a line like `SETTING("HALO2_PORT_WIDESCREEN", "0|1", "0")`.
   The Python reader expects each call on its own line, in ASCII, starting in column one.
   The `ROW` supplies both the file comment and the guide text. `GROUP_VARIABLES` is for the environment alone.
2. Add the name without `HALO2_PORT_` to the space-separated list in `PLAYERS` in [settings_test.py](settings_test.py).
   The Windows settings window makes a label and help text from the name and `ROW`.
   To customize them, add an entry to `known[]` in [windows/settings_pages.c](windows/settings_pages.c)
   and run `python3 port/small_tests.py settings_pages`.
3. Include [host_settings.h](host_settings.h) where the choice takes effect. See
   `port_setting_on("HALO2_PORT_WIDESCREEN")` in [console.c](console.c). Only `1` turns it on.
   The reader supplies the default. The table never sets it for you.
4. [Update the guide and test the setting](docs/tests.md#testing-a-setting).
   For a choice on the phone, [add it to the app](../android/README.md#adding-a-setting) too.

## Building and testing

Run these from the repository's root on 64-bit x86 Linux with [the build tools](../docs/building.md#the-tools).

- For Windows [set up Wine](../link/docs/running.md#running-under-wine).
  Before `pc_check_test.py`, [check that the ports are free](docs/tests.md#more-on-the-runtimes-tests).
- For 32-bit ARM on a PC use `lld`, `qemu-arm` or `qemu-arm-static` and the ARM
  C library under `/usr/arm-linux-gnueabihf`.

The commands:

    python3 port/runtime/test.py                 # every family
    python3 port/runtime/test.py --family files  # one family, by name or test file
    python3 port/runtime/test.py --windows --wine                              # under Wine with msvcrt
    python3 port/runtime/test.py --windows --wine --windows-library ucrtbase   # under Wine with ucrtbase
    python3 port/runtime/arm_test.py             # 32-bit ARM Linux in an emulator (see compat/not_x86)
    python3 port/runtime/settings_test.py        # the table, code, guide and Python and shell readers
    python3 -B port/runtime/save_order_test.py   # two campaign saves, a delete and interruptions on 64-bit Linux
    python3 -B port/runtime/save_renames_order_test.py  # two players' new names and deletes on a failing disk, the same
    python3 port/runtime/settings_window_test.py # the settings window, under Wine
    python3 port/runtime/unset_values_test.py    # a variable that is read before anything set it; a minute or two
    python3 port/runtime/linux/test.py           # play.sh, check-pc.sh and make-report.sh on made-up PCs
    python3 port/runtime/pc_check_test.py        # check-pc.exe and make-report.cmd with faults put in
    python3 port/runtime/runner_checks_test.py   # what these commands report when a test goes wrong; under a second
    python3 port/runtime/output_checks_test.py   # the same for damaged logs and saves

The tests use their own folders and settings. The Linux families run under
`build/port/runtime/root/`. For `test.py` read the count of calls that pass in
`build/port/runtime/summary.txt` on the line beginning `all calls:`.
The Windows summaries are in `windows/` and `windows-ucrtbase/` under
`build/port/runtime/`. For a full run look for `on Windows (`. With
`--family files` look for `files under Wine` instead. Give both `--windows`
and `--wine` to run a family. A command can finish successfully with
`built, not run` if it could not use Wine.
For `pc_check_test.py` check for `0 not checked`.

| Selected tests | What they try |
| --- | --- |
| `clock_threads_test.cpp`, `times_test.cpp`, `time_stamp_test.cpp` | the clock, threads, mutexes, semaphores, waits; the file times; the processor's counter as the game reads it |
| `disc_files_test.cpp`, `disc_checks.py` | matching reads and searches on a folder and an image of the same made-up disc, writes refused on the image, six threads reading at once, a drive removed or replaced, map packs beside an image |
| `files_test.cpp`, `game_files_test.cpp`, `game_async_test.cpp` | files, searches, names in another case, two handles on one file, files of the start that another program holds, a mark against writing, times to 100 ns; a user Windows names no folder for; the game's file code |
| `map_copies_test.cpp` | a map's copy: its length and its flushes on a quick disk, a slow one, one that is held up, that fails or that writes empty room out; the game's waits by their file |
| `lost_files_test.cpp` | a disk that goes away while the game has files open on it, and its return: what is read on, what is written again and what is not trusted; the player's maps in a folder and in the disc's image; a save written or read just then, also on a full disk; what the window hears of it; a disk that is there and fails; another disk in its place. `lost_files_test_saves.h` has a new profile, another name, the list and a delete, with the disk gone before each of the game's steps in turn, and in the middle of a call at each of the host's; a disk that is gone while the system still answers for its names |
| `memory_test.cpp` | blocks, the physical memory, one block at two addresses, written code |
| `places_test.cpp` | something put into a fixed place before the program's first instruction |
| `console_test.cpp` | settings, saved games, two copies at one save, signatures, launching |
| `map_packs_test.cpp` | made-up packs in both places: with one map and with several, some folders deeper, in the folder `content` itself, twice the same, still in a ZIP file, one of each fault, more than the menu has places for; the look before a game, which has no list of maps, also with a pack in each likely wrong place; the log's lines |
| `map_pack_forms_test.cpp`, `map_pack_form_checks.py` | packs with unreadable map lists of the lengths players reported. The tests try placing four extra bytes at the start of each entry, at the end or just after its header. The tests check records from `patch.lvl`, the map files and the entries. They cover uneven, longer, truncated, damaged and empty lists, maps with one wrong number each and the log output |
| `drives_test.cpp` | a full disk, a forbidden folder, a drive pulled out, a second copy, one folder for several drives; what the player is told when the game wants room for a save |
| `finish_test.cpp` | the program's end in the middle of a save |
| `saves_test.cpp`, `saves_test.py` | a save, its first one and a new name for one: the program ended at each call of the host, the PC's power gone at each (what was not flushed is lost, on Linux also the names), the disk full from each call on, a name or a new file another program holds, each file and folder that cannot be read at one start, two saves of one name, a copy that comes file by file, a save that goes while the game uses it, a save whose two names differ, a copied save's folder, ends at any moment (`test.py --kills N`: how many). Its parts are the `saves_test_*.h` beside it |
| `power_cut.py` | works out the possible states of the disk after a power cut at each call of a save, change, rename or delete. The files that were not flushed are all in the same state. `saves_test.py` tries both `journal` and `strict` on Linux. Under Wine it tries every fourth `journal` state, or every `journal` state with `--every-cut` |
| `settings_file_test.cpp`, `settings_test.py` | the settings file as players and editors write it, for each program that reads it; the file the game writes and adds to |
| `settings_window_test.py`, `windows/settings_window_test.c` | `halo2-settings.exe` under Wine, with a made-up player at its controls: what is shown and saved, a file changed in an editor meanwhile, values that the game does not take, closing with unsaved changes, a key pressed for a setting, long and full key lists, keyboard focus and messages on both key pages, the version, the start of an update and of the game, the list of graphics cards with a driver that crashes or never answers. It needs no display |
| `windows/settings_pages_test.c` | that every setting of the player's is on one page or left out on purpose, with a control that fits. `python3 port/small_tests.py` runs it |
| `windows/settings_cards_test.c`, `windows/settings_keys_test.c` | the graphics cards the settings window and the PC check list, how the window reads split, truncated and full names from the pipe, and what the window shows for every key number on two keyboards, including `key0`. `python3 port/small_tests.py settings_cards settings_keys` runs both with stand-ins on 64-bit Linux |
| `windows/settings_key_lists_test.c` | Checks long lists, notes from a separate file of keys, full maps and 20,000 rounds of edits with the game's reader. Run it on 64-bit Linux with `python3 -B port/small_tests.py settings`. |
| `windows/settings_change_test.c` | a change of one setting in the player's file: which lines it touches, in every encoding and with every end of a line; what is refused; a file that cannot be written. `python3 port/small_tests.py` runs it on Linux and `python3 port/runtime/test.py --windows --wine --family settings_change` under Wine |
| `log_test.cpp` | the log's length, two threads writing, a crash in the middle of a cut |
| `player_test.cpp` | Linux: a start with no terminal, the log, the messages, the folder of the saves |
| `input_test.cpp`, `game_input_test.cpp`, `gamepad_first_test.cpp` | the four ports, taps between two reads, the sticks' reach, rumble; the game's input code; who is player one |
| `gamepad_test.cpp`, `gamepad_map_test.cpp`, `gamepad_twice_test.cpp` | stand-in Linux devices, maps and a pad that a program shows twice |
| `gamepad_ports_test.cpp` | Linux: the port each gamepad gets, at first and when it comes back, and how the search goes through the devices |
| `gamepad_halves_test.cpp` | Linux: a gamepad in two halves: each button and stick, one half alone, one that goes and comes back, two players' halves back in another order |
| `gamepad_kinds_test.cpp` | Linux: the buttons, sticks and triggers listed for the first `PLUGGED` pads in `g_kinds`, most with numbers of their own, some with a line in a made-up window library; a pad that has not spoken yet; a keyboard that claims a pad's button |
| `gamepad_windows_test.cpp` | stand-ins for the Windows library, joystick maps, pads of other makers and a wheel, and the reports of PlayStation pads, their adapter, the Switch Pro Controller and the Joy-Con: start and lamps, ports and pairs of pads that are there from the start, two halves as one gamepad, silent, busy and duplicate pads, stick and trigger ranges, and stopping the motors. The test advances its own clock for timed presses, searches and retries (`test_clock.h`). Its parts are the `gamepad_windows_test_*.h` beside it |
| `gamepad_range_test.cpp` | Linux: the pads in `g_kinds` from end to end of their sticks and triggers, sampling every seventh value on the wider stick ranges, through the game's own dead zone and stick shaping, held against the console's pad; round sticks at their edge in every direction |
| `gamepad_script_test.cpp` | the scripted gamepad, on a clock that the test moves on (`test_clock.h`) |
| `sse_fixup_test.cpp`, `linux/sse_refused_test.c` | every form of an aligned move, every packed instruction against the processor's own; a stack overflow; a system that refuses the calls the fix-up reads and writes memory with |
| `linux/program_end_test.c` | the program's own interrupt, and an end that never finishes |
| `crash_frames_test.cpp` | who called the place of a crash, on made-up stacks: a frame pointer that holds something else, frames that lead nowhere, a crash in a library |
| `namesakes_test.cpp` | the calls Windows exports under the same names |
| `host_edges_test.cpp` | edges: a handle closed during a call on it, an empty path |
| `windows/host_layer_test.c` | the POSIX and C calls for host code, on both systems, and over a Windows as strict as its documents (`windows/strict_system.c`). Its parts are the `windows/host_layer_test_*.h` |
| `windows/start_test.c` | the Windows start, the ways a player starts the program and `play.cmd`, for each C library |
| `linux/test.py` | each installed shell in `SHELLS` runs `check-pc.sh` on made-up PCs (`check_pc_checks.py`, `check_pc_cases.py`), `play.sh` with a stand-in game (`play_checks.py`) and `make-report.sh` (`report_checks.py`). `older_linux_checks.py` checks glibc once. |
| `pc_check_test.py` | `check-pc.exe` and `make-report.cmd` with faults put in, over both C libraries (its cases: `pc_check_cases.py`) |
| `runner_checks_test.py`, `output_checks_test.py` | the tests' own reports, without a game: a run that fails, a log or a save with parts missing |
| `unset_values_test.py` | each C file of this folder, with the headers that are its parts, read by clang's static analyzer: a value that nothing set. A test program can pass by luck where the game crashes, since such a value is whatever lay on the stack |
| `report_cases.py` | what the file for a helper must leave out, and what it must keep, for both systems' tests |

[More on the tests](docs/tests.md): how they are built, by hand, under Wine, and which need the network ports free.

## What is surprising here

- **Some calls have the names of Windows's own.** See [how the port's calls win](docs/windows.md#on-windows-the-runtimes-own-names).
- **On Linux a thread started by host code with `pthread_create` must call `port_host_fault_stack()` first** so it has a
  separate stack on which to report a stack overflow. In the linked game the wrapper in `port/link/thread_start.c` calls it
  before the thread routine. A test program is linked without that file. See `host_faults.h`.

## Rules

- Follow [Adding a player setting](#adding-a-player-setting) for `settings.txt`.
  For a variable used only during development, see [Adding one](../docs/settings.md#adding-one).
- Before handing on a change, run all families of `test.py` on Linux and under
  Wine with each C library. The full Linux run includes `settings_test.py`.
  Also run `linux/test.py` on Linux and `pc_check_test.py` once. The latter
  tries both Windows C libraries. After a change of a C file run `unset_values_test.py`.
- A line for the player goes through `host_player.h`, in words a player can act on.

## Where the rest is

| Page | What it has |
| --- | --- |
| [The calls](docs/calls.md) | every call with its file; [How the game's objects find the runtime](docs/calls.md#how-the-games-objects-find-the-runtime), [The calls, by family](docs/calls.md#the-calls-by-family), [C calls for the port's host code](docs/calls.md#c-calls-for-the-ports-host-code), [Handles](docs/calls.md#handles), [Choices where the game's code shows no value](docs/calls.md#choices-where-the-games-code-shows-no-value) |
| [Files](docs/files.md) | [Console paths](docs/files.md#console-paths), [The copies of the maps](docs/files.md#the-copies-of-the-maps), [When a drive fails](docs/files.md#when-a-drive-fails) |
| [Saves](docs/saves.md) | [Saved games](docs/saves.md#saved-games), [The program's end](docs/saves.md#the-programs-end) |
| [Memory](docs/memory.md) | [The fixed places](docs/memory.md#the-fixed-places), [Memory the game asks for without an address](docs/memory.md#memory-the-game-asks-for-without-an-address), [One block at two addresses (the graphics memory)](docs/memory.md#one-block-at-two-addresses-the-graphics-memory), [Memory for instructions written at run time](docs/memory.md#memory-for-instructions-written-at-run-time) |
| [Faults and crashes](docs/crashes.md) | [SSE instructions at addresses that are not aligned (the fix-up)](docs/crashes.md#sse-instructions-at-addresses-that-are-not-aligned-the-fix-up), [A crash and a stack overflow on Linux](docs/crashes.md#a-crash-and-a-stack-overflow-on-linux), [A crash's report](docs/crashes.md#a-crashs-report), [Ctrl+C and the console's other events](docs/crashes.md#ctrlc-and-the-consoles-other-events) |
| [On Windows](docs/windows.md) | [On Windows: the runtime's own names](docs/windows.md#on-windows-the-runtimes-own-names), [The program's start on Windows](docs/windows.md#the-programs-start-on-windows), [The host layer for the port's other folders](docs/windows.md#the-host-layer-for-the-ports-other-folders) |
| [On a Linux desktop](docs/linux.md) | `play.sh`, the log, the messages, no window to open, [Older Linux systems](docs/linux.md) |
| [The checks a player starts first, and the report](docs/checks_and_report.md) | `check-pc`, the build's name, `report.txt` and what is left out of it |
| [Gamepads](docs/gamepads.md) | which port a pad gets, who is player one, halves, pads shown twice; [Rumble](docs/gamepads.md#rumble), [A quick tap between two reads](docs/gamepads.md#a-quick-tap-between-two-reads), [Maps for pads with another layout](docs/gamepads.md#maps-for-pads-with-another-layout), [Gamepads on Windows](docs/gamepads.md#gamepads-on-windows) |
| [A scripted gamepad](docs/gamepad_script.md) | the format of a script: steps, buttons, times, screens |
| [More on the runtime's tests](docs/tests.md) | how they are built, by hand, under Wine |

## What is not done

- **The tests use Linux and Wine,** and stand-ins for pads. Players report games on Windows 10 and 11.
- A power cut in a save is worked out (`power_cut.py`), not made. A disk that says it has written what it has not was
  not tried. A stick's file system (FAT) and a server's folder were tried as stand-ins, not as the real things.
- Saves in a folder that a program keeps the same on two PCs were tried with files that come, change and go as such a
  program makes them, not with the program itself.
