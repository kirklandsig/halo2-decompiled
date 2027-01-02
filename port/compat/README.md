# port/compat: the compiler layer

The game's source was written for Microsoft's compiler and the console's x86 processor. This folder lets clang
compile it for x86 and ARM. It also supplies the parts of Microsoft's C library and arithmetic that the game relies on.

It does four things:

1. **It speaks Microsoft's dialect.** The compiler includes `msvc.h` before every game file. It defines `__assume`
   and supplies Microsoft's keywords for [the probe with GCC](docs/compiler.md#running-the-probe).
   `xmmintrin.h` and `mmintrin.h` supply the vector types. See [the compiler and its flags](docs/compiler.md).
2. **It is the C library the game sees.** The small headers here have only the names the game uses.
   [Most calls go to the host's library](docs/c_library.md); where that would answer otherwise, the port has its own.
3. **It adjusts float rounding in optimized builds.** A compiler step keeps some
   calculations in double precision and [rounds them where the console stored a
   float](docs/float_rounding.md).
4. **It replaces x86 assembly for [other processors](docs/arm.md).** The compiler reads copies of the source
   with calls to portable C++ functions in place of the assembly blocks.

On a [64-bit ARM Linux system](docs/arm.md#64-bit-arm-linux) start with `arm64-32`.
Game objects keep four-byte pointers. Host C uses eight-byte pointers.
Check [calls across that boundary](not_x86/docs/arm64.md#how-the-two-kinds-of-code-call-each-other)
before changing [host services](../runtime/README.md#another-host).

## The files

| Selected files | What they give |
| --- | --- |
| `msvc.h` | Microsoft's keywords for GCC, `__assume(0)`, the time stamp counter, the ARM memory barrier and `PORT_ROUNDED`. It also enables the port's answers to `mouse_aim.h`, `map_copy_signal.h`, `campaign_players.h`, `split_screen_detail.h`, `render_lights_shadows_sky.h`, `game_notes.h` and `level_limits.h` |
| `msvc_runtime.c` | host C calls, compiler helpers and the private headers in `runtime/`, built as one object |
| `runtime/text.h`, `runtime/sort.h` | 16-bit strings, case comparisons and the game's sorting order |
| `runtime/print.h`, `runtime/print_float.h` | narrow and wide printing, including Microsoft's two rounding steps for floats |
| `runtime/control_word.h`, `runtime/reciprocal_blocks.h` | the float unit's control word and the reciprocal instructions in assembly blocks |
| `runtime/checks.h`, `runtime/operators.h` | reports from compiler checks and ownership of C++ allocations |
| `xmmintrin.h`, `mmintrin.h` | the vector type and the calls the game makes on it |
| `float_unit.py`, `float_rules/` | a compiler pass over LLVM's text form that applies the [float rounding rules](docs/float_rounding.md) |
| `float_order.py` | the part of the float rounding step that adds three or more products in the console's order |
| `sum_orders.txt` | the sums of products whose order the rules of `float_order.py` do not give, read from the console's code |
| `float_returns.txt` | the functions whose float results the rounding step must leave rounded |
| `kept_objects.py` | reuses optimized PC game objects across builds when you set `HALO2_PORT_KEPT_OBJECTS` to a cache folder |
| `reciprocal.h` | tables of one Intel processor's approximate reciprocals and reciprocal square roots. The console's results are [unknown](docs/c_library.md#host-differences) |
| `x86_in_c.h` | the game's assembly in plain C++, for a processor that is not an x86 |
| `not_x86/` | for the same: the script that makes copies of the game's source with those calls in the place of the blocks, and the vector calls of the port's own C files ([not_x86/README.md](not_x86/README.md)) |
| `symbol_names.h`, `c_name_prefix.h` | how a function of the port's C code has to be called for the game's objects to find it, and what a C compiler puts before a C name |
| `stdio.h`, `stdlib.h`, `string.h` and the others | the C library the game sees |
| `math.h` | the same for its mathematical functions; on an x86 the sines, the arc tangents and the logarithms are the processor's own instructions, which the console's compiler wrote in their place |

## What is surprising here

- **A float's last digit matters.** A small difference in one update can change an object's position two updates
  later. Two PCs in a network game can then disagree about where it is.
- **The order of operations matters.** `evaluation_order_test.py` looks for expressions whose result depends on
  which part the compiler evaluates first. `float_order.py` adjusts [the order of adding three and more
  products](docs/float_rounding.md).
- **Fastcall is the default for the game's x86 files.** It passes some arguments in registers. The [C library](docs/c_library.md)
  expects its arguments on the stack. Game files must use the headers here for those calls.

## The tests

Run these from the repository's root on Linux. Many need clang and a 32-bit C library.
See [the build tools](../docs/building.md#the-tools). For `TAG` use the name of a Linux build under
`build/port/`, such as `work` from [First steps for work](../README.md#first-steps-for-work).
Where a command lists another script by name alone, run it with `python3 port/compat/` before its name.

| Selected commands | What they test |
|---|---|
| `python3 port/compat/not_x86/source_test.py`, `not_x86/made_of_test.py` | Check the source rewrite for a one-byte option and the rejection of stale build inputs. Neither test runs ARM code. |
| `python3 port/compat/update_rate_test.py` | distinguishes calls per game update from calls per drawn picture in a small test program. Checks that the functions named in [The picture's size](docs/picture_size.md) and [The picture's pace](docs/picture_and_clock.md) occur in the game's source. Needs no game data |
| `python3 port/compat/start_order_test.py --tag TAG` | whether the order of the game's start-up code matters in a linked program |
| `python3 port/compat/console_results_test.py` | compares game functions with the console's results. Give a file name from `console_results/` without `.cpp` to run that test alone. With no arguments it also checks the lifetime of a playlist name |
| `python3 port/compat/two_forms_test.py` | the functions with a part of their own under `GAME_BUILD`, in `two_forms/`: with it they give the console's numbers, and each file says whether they would without it |
| `python3 port/compat/evaluation_order_test.py` | looks for parts of an expression that C++ lets the compiler evaluate in either order, where one writes what another reads or writes. It follows function calls and builds nothing. For each new finding, write out the console's order under `GAME_BUILD` or explain in `KNOWN` why the order does not matter |
| [`python3 port/compat/same_code.py COMMIT`](same_code.py) | Compares machine code and references with an earlier commit using the player's build flags. By default it selects changed game sources and users of changed headers. It ignores comment-only edits in game sources and headers. Any byte change to a shared build input listed in `how_built` selects every game source. It follows [renames](../../docs/RENAMES.tsv). Use `--all` for every game file. Exit 1 means differences to inspect. |
| `python3 port/compat/float_unit_test.py` | checks where floats are rounded and in which order products are added. It tries the console's rules for files built with SSE and for files built without it. clang uses SSE in both. Each comparison checks a checksum of the results for 20,000 inputs against the console's expected checksum. Vector calls, unoptimized code and files outside the game must stay unchanged, and each name in `float_returns.txt` has to be a function of the game that returns a float. `--arm` runs the patterns on both kinds of ARM too, in an emulator |
| `python3 port/compat/float_rules_test.py` | the same step's rules one by one, on a few lines of LLVM's text each |
| `python3 port/compat/tools_test.py`, `compat_tools_test.py` | the searches and the test programs of this folder themselves, on small made-up sources and answers |
| `python3 port/compat/kept_objects_test.py` | when `kept_objects.py` reuses an object. Even a new header earlier in the search can rule it out |
| `python3 port/compat/console_code_test.py --tag TAG` | needs a current `build/halo2.exe` from `tools/check.py` and a Linux build with `--game-opt 2`. Compares functions that can run alone, bit for bit, on up to 5,000 made-up inputs each. It skips returned pointers and counts two NaNs as equal. By default it takes functions with two or more calculations on floats. `--all` includes the others. `--inputs N` changes the count. `--show FUNCTION` runs that function alone and prints its first differences with their inputs. See `console_code/known.txt` for known differences. `console_code_runner_test.py`, `console_code_registers_test.py` and `console_code_helpers_test.py` test the comparison itself |
| `python3 port/compat/x86_in_c_test.py` | the C and C++ replacements for assembly and vector instructions against a million inputs each. `--every` tries every float in the five assembly blocks that take one. `--arm` adds an emulated run on 32-bit ARM |
| `python3 port/compat/assembly_carry_test.py` | that a value in a register reaches the next assembly block, where the game's source counts on it. clang promises that only within one block |
| `python3 port/compat/reciprocal_test.py` | the routines called from assembly, and on an Intel processor also the reciprocal tables against every 256th input (`all` for every input). `--windows` runs the same as Windows programs under Wine |
| `python3 port/compat/campaign_players_test.py` | the game's rules for two to four players in a campaign (`campaign_players.cpp`). Each test has a file in `campaign_players/`. Give its name without `.cpp` to run it alone. `game.cpp` supplies the made-up game |
| `python3 port/compat/network_limits_test.py` | checks messages with a count, size or index out of bounds, or sent on another machine's behalf. The game must refuse the message, ignore the request or use a valid value. Each test in `network_limits/` tries a good message and a bad one. On Linux it must pass with the port's checks and fail without them unless the test says why it passes both ways. Give file names without `.cpp` to run those tests alone. `--wine` and `--arm` run only the optimized tests with the checks on, as Windows and ARM programs. The script also checks the list of message readers in `network_limits/decoders.tsv` against the source |
| `python3 port/compat/file_limits_test.py`, `python3 port/compat/level_limits_test.py` | that the game goes on without the surplus, or leaves the loop, and says so once in the log, or goes back to the menu and says why. The first test has files that cannot be read back or hold more than the game has room for (`file_limits/`). The second has levels as somebody can make them, with more of something than the game has room for or with data on which a loop would never end (`level_limits/`). Both run in the same way as the test above. `limits.py` is what the three share |
| `python3 port/compat/replaced_names_test.py` | that a stand-in for the port's `zlib_pack_buffer` wins the Linux link even with the game's object first |
| `python3 port/compat/msvc_runtime_test.py` | the compiler layer's runtime as a game file reaches it, and 40,000 random numbers printed through it. `--target msvc --wine` as Windows programs, `--target linux` and `--compiler gcc` with the other layouts |
| `python3 port/compat/host_differences_test.py` | measures how the Linux C library sorts ties and rounds numbers. [Differences](docs/c_library.md#host-differences) are for inspection and do not fail the test |
| `python3 port/compat/failures_test.py`, `print_io_test.py` | that the runtime and this folder's test programs notice a full disk, no memory, a thread that does not start and a rounding mode that cannot be set |
| `python3 port/compat/narrow_parameters.py`, `plain_waits.py`, `type_reports.py` | the first finds parameters read at a width other than their declared width. The second finds loops that wait on plain memory. The third needs a Linux executable and one or more logs from a game built with [the type checks](docs/source_checks.md#the-type-checks). `components.py` groups the nodes of a graph that can reach one another, for `plain_waits.py` and `evaluation_order_test.py` |

**Values that nobody has set.** A test can miss a mistake when memory that nobody has written happens to hold 0.
To look for such mistakes, have clang fill uninitialized local variables with a pattern and the Linux C library
fill allocated blocks. The `#` keeps clang from printing the change for every file.

    CCC_OVERRIDE_OPTIONS='#+-ftrivial-auto-var-init=pattern' MALLOC_PERTURB_=165 python3 port/library/test.py

Run the same test again without the two variables to rebuild the objects in `build/port/` without the fill.
With the fill enabled, the `trace` checks in `python3 port/runtime/test.py --windows --wine` can fail because
they see an extra library call at start-up.

## Where the rest is

| Page | What it has |
| --- | --- |
| [The compiler](docs/compiler.md) | the flags and why, the probe, what GCC and clang do with Microsoft's rules |
| [The C library](docs/c_library.md) | the host's functions and the port's own, the sort, the processor's clock |
| [Where a float is rounded](docs/float_rounding.md) | the console's rules, the order of adding, how to see and to leave out the step |
| [Checks of the source](docs/source_checks.md) | places "never reached", parameters that carry more than their type, the type checks, waits on memory |
| [Another processor: ARM](docs/arm.md) | [64-bit Linux tests in order](docs/arm.md#64-bit-arm-linux), the probe's targets, assembly, casts, shifts, memory that threads share |
| [The picture's size](docs/picture_size.md) | where the game counts on 640 by 480 dots, for a wider or larger picture |
| [The picture's pace](docs/picture_and_clock.md) | what moves by the update, by the drawn picture or by the clock, for more than 30 pictures a second |
| [not_x86/](not_x86/README.md) | the game built and run on ARM |
