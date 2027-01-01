# More on the runtime's tests

Run the [test commands](../README.md#building-and-testing) from the repository's root. This page explains what
they check, where the results go and how to run a single test safely. `test.py --windows` builds the runtime for
Windows and checks how it links. It needs `lld-link`, LLVM's other tools and the 32-bit Windows DLLs. Add
`--wine` to build and run the family tests. [Set up Wine](../../link/docs/running.md#running-under-wine)
first. If the summary says `built, not run`, the link was checked but the programs did not run.

Run `pc_check_test.py` with no other Wine program running. Some cases need ports 31000 to 31006. If another
program has them, these cases wait until the ports are free or ten minutes have passed since the suite began.
If a case says `NOT CHECKED`, close the program using the ports and run the case again. Replace `WORDS` with
part of its name, keeping the same capitals.

    python3 port/runtime/pc_check_test.py --case "WORDS"

Look for the case's name followed by `passes` and for `0 not checked`. A name that matches no case gives
`0 of 0 runs pass`.

On Linux `test.py` does the following.

1. builds the runtime as `port/link.py` does. Linux needs `-mstackrealign` because the game
   aligns the stack to 4 bytes and host code can expect 16. See [The compiler](../../compat/docs/compiler.md).
2. checks each [exported name](calls.md#how-the-games-objects-find-the-runtime) against the game's source and a test
   object built from its declarations.
3. builds each family's test, the `.cpp` files as game code and the `.c` files as host code. It links the `.cpp`
   tests and the `.c` tests in `linux/` with the runtime, and runs up to eight families at a time, each with a fresh
   folder under `build/port/runtime/root/`.
4. lists the calls that pass in each family. It checks the exit status and looks for `done` followed by a space
   at the start of a line.

In `build/port/runtime/summary.txt` look for `all calls:` with the counts of exported and passing calls and the
names of untested ones. The Windows summaries are under `build/port/runtime/windows/` or
`build/port/runtime/windows-ucrtbase/`, according to the C library chosen.

`log_words_faults` in `test.py` checks the log text used by `windows/log_words.h`, `linux/check-pc.sh` and `linux/play.sh`.

## Interrupting a save

Run `python3 -B port/runtime/save_order_test.py` on 64-bit Linux. The test builds
[`linux/saves_test_calls.c`](../linux/saves_test_calls.c) and runs the runtime on a temporary drive.
It interleaves two campaign writes and one delete, starting the first write before the second
and skipping states already seen.
At each disk change [`power_cut.py`](../power_cut.py) supplies the possible contents after a cut.
The test lists the profile, checks the recovered campaign and tries another save.

[`LEFT`](../save_order_test.py) gives the shortest orders that still fail. The opening comment explains the letters.
Any new failure or change to those orders fails the test, including a failure that goes away.
See [what can survive an interruption](saves.md#how-the-port-protects-a-save).

`python3 -B port/runtime/save_renames_order_test.py` does the same for new names and deletes, on a disk made up in
memory. Two players rename or delete their profiles at once, in every order. The disk fills up or goes away with each
error code, another program holds a save's files or the new one being written, and the program starts again. After every
step each player still has one whole profile and one whole campaign on the disk, and the list shows no save too many once
nothing is in the way. Its five searches run side by side and take about half a minute.
Its [`LEFT`](../save_renames_order_test.py) works the same way.

## Interrupting a map copy

On 64-bit Linux, `python3 -B port/runtime/map_copies_order_test.py` builds the game's copy requests,
slot choice, copy worker and loading loop with the runtime's file calls. The test gives the worker two
small pieces per background copy. The file operations finish one at a time. [The search](../map_copies_test_search.h)
can stop the worker after a transfer, before it checks the count.

The search starts with campaign levels A and B and pack map X on disk. C needs a campaign slot.
X and Y have the same file name in different packs and share one slot. The search tries shorter orders first and
skips states it has seen. Lowercase letters request copies ahead of time. Capitals load levels or return to the menu (`M`).
A dot advances the copy, a dash stops it and `|` restarts the program. `R`, `W` and `D` fail a read, write
or flush. `F` fills the disk. For example, `c....A` asks for C, reads its header, clears the slot, flushes it,
copies a piece and then loads A.

[Startup](files.md#the-copies-of-the-maps) reads only headers. When both can be read and differ outside
the path and copy time, the old copy must give way to a fresh one. A partial copy must never count as
complete, even after a restart. The worker must leave the player's files and the level in play alone.
The player's level gets the disk first. A single error costs a retry and the wait must end.

The test compares the shortest orders it finds with `left` in [the search](../map_copies_test_search.h).
It prints the shortest order for a new failure. A changed order or a failure that goes away also fails the test.

| Shortest order | What remains and why |
| --- | --- |
| Change the body of A or X, restart | The old copy stays if the header, length and checksum still match. Comparing every byte could read 3 GB at each start. |
| Change the last byte of a long X, restart | The stored checksum is unchanged and the port does not read that far. |
| Remove X, restart | The copy stays off the player's list. Loading Y overwrites it. |
| Replace X, restart with one failed read of the copy or source header | The old copy stays if a read fails just when the player has changed the map. |
| Replace X, block clearing and removal at restart, release the slot, load X | The game trusts the saved path without checking again. |
| `c..\|` | The cleared slot keeps its space so the game can keep later slots. |
| Shorten X's copy, restart | The short file still takes space, but the length check keeps it out of use. |
| Shorten C by two equal words, load C | The game's checksum still matches, so it accepts a short source. |
| Load C with persistent read errors, repair the disk, load C | After three failures the game refuses C until it forgets the record. The test also tries writes, flushes and a full disk, then checks that a restart allows C again. |

## Testing a setting

After [adding a setting](../README.md#adding-a-player-setting), add a `Case` to `cases()` in
[settings_test.py](../settings_test.py). Give the file's bytes and expected values, or `wrong=[1]`
for a bad first line. **Test the effect separately.** The name check only finds code that names the
setting, not what the code does with it. See `XGetVideoFlags` in [console_test.cpp](../console_test.cpp) for a switch
left unset, turned on and turned off. Run that example with `python3 port/runtime/test.py --family console`.

    python3 port/runtime/settings_test.py --write
    python3 port/runtime/settings_test.py --file
    python3 port/runtime/settings_test.py
    python3 port/runtime/test.py --family settings_file

The first command regenerates both tables in [Settings](../../docs/settings.md). The second prints the file
a new player gets. Check the comment and default. The third checks names (except `HALO2_PORT_TEST_*`),
tables and the Python and shell readers. Look for `all in order`.
The last runs the C reader and writer. Repeat it with `--windows --wine`,
then with `--windows --wine --windows-library ucrtbase`. [Android has separate tests](../../android/README.md#adding-a-setting).
For a 64-bit Linux check of paths, values and their sources, see [settings_path_test.c](../linux/settings_path_test.c).
Run `python3 port/small_tests.py settings_guide` for [the guide beside the settings file](../settings_guide_test.py).
It tries two starts, an older guide, a player's edits, a full disk and a read-only folder. It also builds the writer
with the Android and Mac flags to check that neither app writes a guide.

## Running a test by hand

The tests create, shorten and delete files. `test.py` gives them fresh folders and
clears the port's settings and the variables that name the user's folders. To run one family, use `--family`
as in [Building and testing](../README.md#building-and-testing). Some tests need files that `test.py` prepares.
For instance, `files_test.cpp` needs three files with particular times in `y/times`.

To run a program by hand, first build it with `test.py`. For example, on Linux run
`python3 port/runtime/test.py --family times`. Then:

1. Make an empty scratch folder and set `HALO2_PORT_ROOT` to its full path.
2. Put an empty file named `a test may write here.txt` in that folder. Never put this marker in a folder you use
   for the game or its saves.
3. Unset every drive setting from `HALO2_PORT_DRIVE_A` to `HALO2_PORT_DRIVE_Z`. If a test needs a drive of
   its own, use a folder below the scratch folder or a separate scratch folder with its own marker.
   `test_root.h` checks the spelling of the path alone, so keep links to other folders out of the scratch folder.
4. Start the test. For the example, run `build/port/runtime/times_test` and look for `done ok`.
   `REFUSED:` and status 9 mean `test_root.h` rejected the setting named on that line before the test could
   write its files.

**Game code in the tests.** The file, input (with a stand-in pad) and async tests link the game's own layers.

Beside `test.py`, `windows_tests.py` and `windows_start_tests.py` run the tests under Wine.
`output_checks.py` checks the output of tests that run several times. The checks for map packs are in
`map_pack_checks.py` and `map_pack_form_checks.py`. `player_checks.py` tries the ways a Linux desktop starts
the program. `test_tools.py` has the code the tests share.

The Linux tests also run as Windows programs, but for the ones that need what only Linux has, such as an event device or
its desktops. Tests tell the systems apart by `__ELF__`: the game's msvc-elf target defines `_WIN32` on Linux too. A new
check should be seen to fail, with the fault put back in a scratch copy.

**Under Wine** tests disable pads by default with `HALO2_PORT_GAMEPADS=0`. Output goes to files because
background services can keep a pipe open. Ending while a thread starts or stops can lose the exit status. A test lets
its Wine programs end by themselves and stops one only after its time is over.

`windows/run_program.py` follows the program and its children under Wine, even if Wine's launcher exits first.
At the time limit it asks the window to close. If the program stays open, it sends Ctrl+C. It lists any processes
left running and forces none to stop.

Give `GAME` as the folder containing `play.cmd` and `halo2-port.exe`. The program runs on an invisible desktop
with no keyboard input, so use a copy of the game the program can find without asking. Use a fresh folder for
`OUT`, since the script writes its own `start.cmd` there. Both full paths must be in ASCII.

    python3 port/runtime/windows/run_program.py --seconds 300 --out OUT --folder GAME -- play.cmd

Read `OUT/output.txt` for the program's output and `OUT/status.txt` for its status when available.
The runner returns 125 if processes remain, 124 after a confirmed close request or Ctrl+C,
otherwise the low byte of the status (0 if unknown).
