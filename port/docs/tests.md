# The tests

Run this selection of tests from the checkout's root with the [Linux build tools](building.md#the-tools).
For a report, [try one step without game files](#testing-a-report-without-game-files).
The tests below run without a visible window. Level comparisons need your copy of the game.

- [Set up Wine](../link/docs/running.md#running-under-wine) before running Windows tests.
  No test updates your Wine folder or stops a Wine process that it did not start itself.
- Tests may run beside each other, each in a checkout of its own. Run tests that make networks
  one at a time ([why](#a-check-on-a-busy-pc)).

| Test or command | What it tests |
| --- | --- |
| `python3 -m pytest -q -rs` | [Set up Python](../../CONTRIBUTING.md#working). [Repository checks](../../tests/README.md) include [guide links](../../tests/test_links.py) and [physics comparisons](../../tests/test_solver_rows.py). `-rs` explains skips |
| `python3 port/probe.py` | [Which game files compile](../compat/docs/compiler.md#running-the-probe). See [what to expect](../compat/docs/compiler.md#current-numbers) even with exit status 0 |
| [Compiler layer tests](../compat/README.md#the-tests) | C library, assembly, rounding, comparisons with the console, limits on messages, files and levels, and machine code after a change |
| [ARM tests](../compat/not_x86/README.md#the-order) | [Calls on 64-bit ARM](../compat/docs/arm.md#64-bit-arm-linux), individual functions and [levels compared tick by tick](../compat/not_x86/README.md#how-far-it-comes) |
| [Testing a setting](../runtime/docs/tests.md#testing-a-setting) | the guide, readers, writer and the effect in the game |
| [Checks without a phone](../android/README.md#checks-without-a-phone) | the app with a stand-in game, including the Settings page with the Android tools installed |
| [Runtime tests](../runtime/README.md#building-and-testing) | Linux and Windows, including both Windows C libraries, start files and PC checks on made-up PCs |
| `python3 port/platform/test.py` | the sizes of the platform layer's records |
| [Graphics tests](../graphics/README.md#the-tests) | both ways of drawing |
| [Sound tests](../sound/README.md#build-and-test) | the sound device and the outputs |
| [Library tests](../library/README.md#tests) | the other library calls on Linux and Windows |
| [Online tests](../online/README.md#testing-a-change) | offline answers, the network and the headset |
| [Window tests](../window/README.md#tests) | Linux and Windows |
| [Link tests](../link/README.md#the-tests) | the link, missing functions, comparisons of Linux and Windows, the first start and the player folders |
| [Linux](../play/README.md#tests) and [Windows](../winplay/README.md#tests) | programs that play the campaign |
| [Menu tests](../menus/README.md#the-checks) | the paths, the runner and its readings |
| [Drawing tests](../speed/README.md#the-tests) | faster ways of drawing the same picture |
| [Long sessions](../longrun/README.md#the-tests) | counters that come round, scripts and simulated players |
| [Run-time checkers](../checks/README.md#tests) | the checkers, their reports and the comparison of two builds |

For a [menu path on Linux](../menus/docs/paths.md#the-paths) check the screen and row at each press.
For a [campaign run](../play/README.md#running-it) try `--script tutorial --drive`.
For [values that nobody has set](../compat/README.md#the-tests), try filling unused memory with a pattern.

## Testing a report without game files

**For a game function**, [find the code](../README.md#from-a-testers-report-to-the-code) and follow [`sound_marker.cpp`](../compat/console_results/sound_marker.cpp).
It checks that the same location gives identical markers even when the buffers start with different bytes.
On Linux with 32-bit libraries, run `python3 port/compat/console_results_test.py sound_marker`. Check that both runs pass.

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
