# The tests

Run this selection of tests from the checkout's root with the [Linux build tools](building.md#the-tools).
Run each script with `python3` unless shown otherwise. A file name alone uses the preceding script's folder.
Each folder's README lists further tests and what they need. For a report, [try one step without game files](#testing-a-report-without-game-files).
The tests in the table run without a visible window. `same_levels.py` needs your copy of the game.
`console_code_test.py` needs a [full console build](../../README.md#build-and-check).

- `TAG` is the name of a build under `build/port`, such as `work` from
  [First steps for work](../README.md#first-steps-for-work). `COMMIT` is the Git revision to compare with.
- [Set up Wine](../link/docs/running.md#running-under-wine) before running Windows tests.
  No test updates your Wine folder or stops a Wine process that it did not start itself.
- Tests may run beside each other, each in a checkout of its own. Run tests that make networks
  one at a time ([why](#a-check-on-a-busy-pc)).

| Command, from the checkout's root | What it tests |
| --- | --- |
| `python3 -m pytest -q -rs` | [Set up Python first](../../CONTRIBUTING.md#working). On Ubuntu install `python3-venv` for the virtual environment. [The repository tests](../../tests/README.md) check tools, source and [guide links](../../tests/test_links.py). The [physics tests](../../tests/test_solver_rows.py) compare results, memory and calls with the original. `-rs` says why a test was skipped |
| `python3 port/probe.py` | which game files GCC reads. Expect failures on [Microsoft's assembly](../compat/docs/compiler.md#running-the-probe) even with exit status 0. Add `--compiler clang --target msvc-elf` for the Linux port. Check that `build/port/probe/summary.txt` counts every file as compiled |
| `python3 port/compat/msvc_runtime_test.py` | the compiler layer's runtime: the C library as the game meets it, `new` and `delete`, the reports, 40,000 random numbers printed; `--target msvc --wine` as Windows programs |
| `python3 port/runtime/settings_test.py` | checks names, [the guide](settings.md) and the Python and shell readers. When [adding a player setting](../runtime/README.md#adding-a-player-setting), also [test the C reader and writer](../runtime/docs/tests.md#testing-a-setting) |
| `sh port/android/app/test/run.sh` | the Android app with a stand-in game. [Check the prerequisites](../android/README.md#checks-without-a-phone) to include the [Settings page](../android/README.md#adding-a-setting) |
| `python3 port/compat/float_unit_test.py` | the console's roundings in small functions with and without SSE, 20,000 inputs each, the cases the compiler step must leave alone, and its list of functions; `--arm`: on both kinds of ARM too, in an emulator |
| `python3 port/compat/start_order_test.py --tag TAG` | whether the order of the files' start-up code can matter: a linked Linux program is started with its own order, the other way round and mixed, stopped where `main` begins, and its variables are compared |
| `python3 port/runtime/test.py` | the runtime on Linux, and the settings; with `--windows --wine` as Windows programs, and `--windows-library ucrtbase` with Windows's other C library |
| `python3 port/runtime/linux/test.py` | `check-pc.sh`, `play.sh` and `make-report.sh` on made-up PCs |
| `python3 port/runtime/pc_check_test.py` | `check-pc.exe` and `make-report.cmd`, under Wine, with faults put in |
| `python3 port/compat/console_results_test.py` | the game's functions against the console's results. Names after the command (`tree_cells`, `'direction*'`) run those tests alone. With no names it also checks that a playlist's name is copied before its buffer goes away |
| `python3 port/compat/console_code_test.py --tag TAG` | first [build the console program](../../README.md#build-and-check) and link the Linux game with `--game-opt 2`. The test compares functions with two or more calculations on floats in `build/halo2.exe` and the Linux game on the same made-up inputs. `--all` adds the others it can call. `port/compat/console_code_runner_test.py` and `port/compat/console_code_registers_test.py` test the comparison itself: how it calls a function, and how it finds the registers in which one takes its arguments |
| `python3 port/compat/two_forms_test.py` | functions with code under `GAME_BUILD`. Each case says which results must agree with that code switched on and off, and which must differ |
| `python3 port/compat/network_limits_test.py` | network messages that say more than there is room for: the state of a running game, a request to join, a party's list, a game in the list, voices, and what happens in the game; and messages that speak for another machine. The game's own functions refuse each message, or limit a number in it to the room there is. `--wine` and `--arm` run the tests as Windows and ARM programs |
| `python3 port/compat/file_limits_test.py`, `port/compat/level_limits_test.py` | unreadable or oversized files and faulty levels. The game skips surplus data, breaks out of a loop or refuses a level. Both accept `--wine` and `--arm` |
| `python3 port/compat/same_code.py COMMIT` | after a clean-up, compares the port's machine code with that of `COMMIT` for changed game files and files that include a changed header. `--all` compares every game file |
| `python3 port/compat/evaluation_order_test.py` | looks for parts of an expression that the compiler may evaluate in either order, where one writes what the other reads or writes. It accepts all such cases in functions listed in `KNOWN` |
| `python3 port/compat/assembly_carry_test.py` | that a register one of the game's assembly blocks sets reaches the next block, which clang does not promise; run it with a new compiler |
| `python3 port/compat/campaign_players_test.py` | the campaign for three or four on one screen, on a made-up game: how many players its options may have, beside whom one begins, who goes with whom where a level's script moves two, who rides and who waits where it has machines for two, who counts as fallen, what becomes of a unit that is kept back, and what the computer's soldiers know of each; and that without the setting nothing changes |
| `python3 port/compat/reciprocal_test.py`, `port/compat/replaced_names_test.py` | the tables of approximate reciprocals, against an Intel processor's own, and the routines the game's assembly blocks call; that the port's function is kept where the game has a body of the same name. `reciprocal_test.py --windows` runs its tests as Windows programs under Wine |
| `python3 port/compat/x86_in_c_test.py` | that what stands in for x86 on ARM ([Another processor: ARM](../compat/docs/arm.md)) answers like the game's `__asm` blocks and the PC's vector instructions, bit for bit, except that one NaN counts as equal to any other, for a million inputs each; `--every` takes all 2^32 floats for the five blocks that take one; `--arm` runs what stands in on 32-bit ARM too, in an emulator |
| `python3 port/compat/not_x86/same_answers.py`, `arm64_test.py` there | the first compares what the game's functions return and write on a PC and on both kinds of ARM. Many need a running game and give [no answer](../compat/not_x86/docs/same_answers.md). The second checks calls between the game's 64-bit ARM code and ordinary C |
| `python3 port/compat/not_x86/same_levels.py --data DIR --xbe FILE` | the 15 levels of the campaign on a PC and on ARM in an emulator, 400 ticks each, compared after every tick; `--split-screen`: a game of each type for four players. It takes half an hour, most of it the builds and the emulator, and needs your copy of the game |
| `python3 port/platform/test.py` | the sizes of the platform layer's records |
| `python3 port/graphics/test.py` | the graphics device, both ways |
| `python3 port/sound/test.py` | the sound device and the outputs |
| `python3 port/library/test.py`, `port/link/library_windows_test.py` | the other library calls, on Linux and as Windows programs |
| `python3 port/online/build_test.py` | the offline answers. Add `--native` to test the network and headset on Linux, or `--windows --wine` to test them as Windows programs |
| `python3 port/window/test.py` | the window; with `--wine` Windows's too |
| `python3 port/link/link_test.py`, `whole_test.py`, `two_programs_test.py` there | the link, then whether any function the game can reach is missing. For the third, build with `--windows` and give the test `--tag TAG`. It compares the calls each game function makes on Linux and Windows. `--plant-only` tests the comparison without a build |
| `python3 port/link/first_start_test.py`, `port/link/player_folder_test.py` | choosing a copy of the game and testing both player folders, including simulated Linux PCs; `player_folder_test.py update`: `update.cmd` under Wine, with made-up builds and no network |
| `port/play/test.py`, `port/winplay/test.py`, `port/menus/test.py`, `port/speed/test.py` | the Linux and Windows campaign players, the menu runner and the tools that measure drawing time. In `port/speed/test.py`, `-k NAME` selects checks by name. Use `--jobs 4` to limit [drawing tests](../speed/README.md#the-tests) to four compiles or runs at once. To play a level on Linux, follow [the campaign example](../play/README.md#running-it) with `run.py --script tutorial --drive` |
| `port/longrun/test.py`, `port/longrun/evening_test.py` | the first: counters that come round. The second, with no game: the made-up player and its scripts, which play an evening, close the window, pull gamepads out and press every key |
| `python3 port/checks/test.py` (`--windows`: the race detector in a Windows program too, under Wine) | the checkers' marks on the game's pools, page caches, heaps and level data, the race detector, their reports, the table of values at odd addresses and the list of known places, the comparison of two builds, and each fault mended |

**To play one menu path on Linux**, unset `DISPLAY` and `WAYLAND_DISPLAY` in your terminal.
Run `python3 port/menus/run.py settings --ready 90 --data "copy"` with your disc image or game folder in place of `copy`.
Check the screen and row at each press in `build/menus/settings.txt`. The last line in the terminal counts successful paths.
Status 1 means a path differed or the check failed. See [how to run the whole set](../menus/README.md#running-it).

**Values that nobody has set.** A variable or a block of memory that was never written often holds 0, and a mistake
stays hidden until it holds something else. [Garbage in all of them](../compat/README.md#the-tests) finds such places.

## Testing a report without game files

**For a game function**, [find the code](../README.md#from-a-testers-report-to-the-code) and follow [`sound_marker.cpp`](../compat/console_results/sound_marker.cpp).
It checks that the same location gives identical markers even when the buffers start with different bytes.
On Linux with 32-bit libraries, run `python3 port/compat/console_results_test.py sound_marker`. Look for `2 of 2 runs pass`.

Put a new case beside it. Include the game's `.cpp` file and [`check.h`](../compat/console_results/check.h).
In `port_test`, set up the records, call the function and check the result with `port_check`.
See [a test with one actor](../compat/console_results/cover_without_tracking.cpp). Replace `sound_marker` with your file name
without `.cpp`. Check that the case fails before the fix and passes after.

**For a port function**, extend the test that supplies its input. The window resize test needs 32-bit SDL 2.

| Command | What it checks |
| --- | --- |
| `python3 port/window/test.py --only made-up-map,resize-wide` | [Menu keys](../window/window_test_map.c) and [a wide frame after resizing](../window/window_test_size.h) |
| `python3 port/runtime/test.py --family gamepad_range` | [Stick readings and movement](../runtime/gamepad_range_test.cpp) from a simulated Linux device through the game's input code |
| `python3 port/sound/test.py --only echo` | [The mixer's response](../sound/test_numbers.py) to a click and to noise |
| `python3 port/menus/test.py -k ready_presses_wait_for_their_screen_and_row` | When the [runner](../menus/tests/ready_steps.py) sends a press. To check where focus goes, test [the game's list](../../src/menus_and_screens/list_widget_navigation.cpp) separately. |

## A check on a busy PC

A busy PC may slow a check down. It should not change the result. When writing a check:

- Wait for what happens and not for a time. A limit is there against standing still for ever, so it is a minute or more.
- Give the code a clock that the test moves on. The link puts it in front of the system's. `port/runtime/test_clock.h` has
  the runtime's, `port/online/online_native_test_host.c` the network's, and `port/menus/tests/watch_clock.py` one for a
  program that looks at a stand-in game: the game goes on when it has been looked at.
- Count what happened and not how much of it came in a second. Where a time is the subject, take the shortest of many or
  the processor time used, and say so in the check's words.
- Take free ports from the system, and a folder of its own for each run. Wine's programs in one folder share what they know
  of the display: a test that looks at windows makes one of its own with `port/test_wine_folder.py`.
- Make a disc image, a folder of the game's files or a map with `port/test_discs.py`: they are made up and small. No
  test of the disc reader needs a real disc.
- Write a stand-in program with `port/test_programs.py` when the test has several threads. The system refuses to start a
  file that somebody has open to write to, and a start on another thread can hold it so for a moment.

If `port/test_witness.py` detects a delay, the sound tests retry failed parts listed in `BY_THE_CLOCK`.
`port/online/home_network_test.py` retries only layouts where the games should meet. Both report retries and
allow five attempts in all. A successful retry can still hide an intermittent fault.
The kernel uses one lock for all the PC's networks. While one test makes or removes a network,
another can wait seconds for the list of network cards.
