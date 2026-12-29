# port/compat: the compiler layer

The game's source was written for Microsoft's compiler and the console's x86 processor. This folder lets clang
compile it for x86 and ARM. It also supplies the parts of Microsoft's C library and arithmetic that the game relies on.

It does four things:

1. **It speaks Microsoft's dialect.** The compiler includes `msvc.h` before every game file. It supplies keywords
   for GCC and defines `__assume`. `xmmintrin.h` supplies the vector type. See [the compiler and its
   flags](docs/compiler.md).
2. **It is the C library the game sees.** The small headers here have only the names the game uses.
   [Most calls go to the host's library](docs/c_library.md); where that would answer otherwise, the port has its own.
3. **It adjusts float rounding in optimised builds.** A compiler step keeps some
   calculations in double precision and [rounds them where the console stored a
   float](docs/float_rounding.md).
4. **It replaces x86 assembly for [other processors](docs/arm.md).** The compiler reads copies of the source
   with calls to portable C++ functions in place of the assembly blocks.

## The files

| File | What it gives |
| --- | --- |
| `msvc.h` | Microsoft's keywords for GCC, `__assume(0)`, the time stamp counter, the ARM memory barrier and `PORT_ROUNDED`. It also enables the port's answers to `include/mouse_aim.h`, `include/map_copy_signal.h`, `include/campaign_players.h`, `include/split_screen_detail.h`, `include/game_notes.h` and `include/level_limits.h` |
| `msvc_runtime.c` | host C calls, compiler helpers and the private headers in `runtime/`, built as one object |
| `runtime/text.h`, `runtime/sort.h` | 16-bit strings, case comparisons and the game's sorting order |
| `runtime/print.h`, `runtime/print_float.h` | narrow and wide printing, including Microsoft's two rounding steps for floats |
| `runtime/control_word.h`, `runtime/reciprocal_blocks.h` | the float unit's control word and the reciprocal instructions in assembly blocks |
| `runtime/checks.h`, `runtime/operators.h` | reports from compiler checks and ownership of C++ allocations |
| `xmmintrin.h`, `mmintrin.h` | the vector type and the calls the game makes on it |
| `float_unit.py`, `float_rules/` | a compiler pass over LLVM's text form that applies the [float rounding rules](docs/float_rounding.md) |
| `kept_objects.py` | reuses compiled game objects across builds when you set `HALO2_PORT_KEPT_OBJECTS` to a cache folder |
| `float_order.py` | the part of that step that adds three and more products in the console's order |
| `float_returns.txt` | the game's functions that hand a float back rounded, for that step |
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
- **Fastcall is the default on x86.** It passes some arguments in registers. The [C library](docs/c_library.md)
  expects its arguments on the stack. Game files must use the headers here for those calls.

## The tests

Run these from the repository's root. For `TAG` use the name of a Linux build under `build/port/`,
such as `work` from [First steps for work](../README.md#first-steps-for-work).

| Command | What it tests |
|---|---|
| `python3 port/compat/update_rate_test.py` | distinguishes calls per game update from calls per drawn picture in a small test program. Checks that the functions named in [The picture's size](docs/picture_size.md) and [The picture's pace](docs/picture_and_clock.md) occur in the game's source. Needs no game data |
| `python3 port/compat/start_order_test.py --tag TAG` | whether the order of the game's start-up code matters in a linked program |
| `python3 port/compat/console_results_test.py` | compares game functions with the console's results. Give a file name from `console_results/` without `.cpp` to run that test alone. With no arguments it also checks the lifetime of a playlist name |
| `python3 port/compat/two_forms_test.py` | the functions with a part of their own under `GAME_BUILD`, in `two_forms/`: with it they give the console's numbers, and each file says whether they would without it |
| `python3 port/compat/evaluation_order_test.py` | looks for parts of an expression that C++ lets the compiler evaluate in either order, where one writes what another reads or writes. It follows function calls and builds nothing. For each new finding, write out the console's order under `GAME_BUILD` or explain in `KNOWN` why the order does not matter |
| `python3 port/compat/same_code.py COMMIT` | compares the machine code of each game function with that of an earlier Git commit, using the player's build flags. Use it after a clean-up, especially under `GAME_BUILD`, which the console checker skips. It accounts for renames and skips files whose source and headers changed only in comments. `--all` includes them. Exit 1 means there are differences to inspect |
| `python3 port/compat/float_unit_test.py` | small functions, each for one question of where a float is rounded or in which order products are added, compiled with and without SSE and checked against the console's results for 20,000 inputs. Vector calls, unoptimised code and files outside the game must stay unchanged, and each name in `float_returns.txt` has to be a function of the game that returns a float. `--arm` runs the patterns on both kinds of ARM too, in an emulator |
| `python3 port/compat/float_rules_test.py` | the same step's rules one by one, on a few lines of LLVM's text each |
| `python3 port/compat/tools_test.py`, `compat_tools_test.py` | the searches and the test programs of this folder themselves, on small made-up sources and answers |
| `python3 port/compat/kept_objects_test.py` | that an object of an earlier compile (`kept_objects.py`) comes back exactly when nothing that it was made of has changed: a small file with two headers, compiled again after one change at a time |
| `python3 port/compat/console_code_test.py --tag TAG` | needs a current `build/halo2.exe` from `tools/check.py` and a Linux build with `--game-opt 2`. Compares functions that can run alone, bit for bit, on up to 5,000 made-up inputs each. By default it takes functions with two or more calculations on floats. `--all` includes the others. `--inputs N` changes the count. `--show FUNCTION` runs that function alone and prints its first differences with their inputs. See `console_code/known.txt` for known differences. `console_code_runner_test.py`, `console_code_registers_test.py` and `console_code_helpers_test.py` test the comparison itself |
| `python3 port/compat/x86_in_c_test.py` | the C and C++ replacements for assembly and vector instructions against a million inputs each. `--every` tries every float in the five assembly blocks that take one. `--arm` adds an emulated run on 32-bit ARM |
| `python3 port/compat/assembly_carry_test.py` | that a value in a register reaches the next assembly block, where the game's source counts on it. clang promises that only within one block |
| `python3 port/compat/reciprocal_test.py` | the routines called from assembly, and on an Intel processor also the reciprocal tables against every 256th input (`all` for every input). `--windows` runs the same as Windows programs under Wine |
| `python3 port/compat/campaign_players_test.py` | the game's rules for three and four players in a campaign (`src/campaign_players.cpp`), on a made-up game. Each rule is a file of `campaign_players/`; with their names it runs those alone |
| `python3 port/compat/network_limits_test.py` | that the game refuses a network message whose count, size or index goes past the room there is, or that speaks for a machine it does not come from. Each file of `network_limits/` calls one of the game's own functions with such a message and with a right one, as the port is built and without the port's part, where it has to fail; with their names it runs those alone. `--wine` and `--arm` run them as Windows and ARM programs. It also holds `network_limits/decoders.tsv`, which names every function that reads from a message and what bounds the numbers in it, against the source |
| `python3 port/compat/file_limits_test.py`, `python3 port/compat/level_limits_test.py` | that the game goes on without the surplus, or leaves the loop, and says so once in the log, or goes back to the menu and says why. The first test has files that cannot be read back or hold more than the game has room for (`file_limits/`). The second has levels as somebody can make them, with more of something than the game has room for or with data on which a loop would never end (`level_limits/`). Both run in the same way as the test above. `limits.py` is what the three share |
| `python3 port/compat/replaced_names_test.py` | which body survives when the game and the port define the same name |
| `python3 port/compat/msvc_runtime_test.py` | the compiler layer's runtime as a game file reaches it, and 40,000 random numbers printed through it. `--target msvc --wine` as Windows programs, `--target linux` and `--compiler gcc` with the other layouts |
| `python3 port/compat/host_differences_test.py` | measures how the Linux C library sorts ties and rounds numbers. [Differences](docs/c_library.md#host-differences) are for inspection and do not fail the test |
| `python3 port/compat/failures_test.py`, `print_io_test.py` | that the runtime and this folder's test programs notice a full disk, no memory, a thread that does not start and a rounding mode that cannot be set |
| `python3 port/compat/narrow_parameters.py`, `plain_waits.py`, `type_reports.py` | searches: parameters read in another width than their type's; loops that wait on plain memory; what a game built with the type checks has reported. `components.py` groups the nodes of a graph that can reach one another, for `plain_waits.py` and `evaluation_order_test.py` |

**Values that nobody has set.** A folder's tests can be run with garbage in every variable and block of memory that
was never written, which otherwise often holds 0 and hides a mistake: clang fills the variables, the C library of
Linux the blocks. The first `#` keeps clang from saying so in every line.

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
| [Another processor: ARM](docs/arm.md) | the probe's targets, assembly, casts, shifts, memory that threads share |
| [The picture's size](docs/picture_size.md) | where the game counts on 640 by 480 dots, for a wider or larger picture |
| [The picture's pace](docs/picture_and_clock.md) | what moves by the update, by the drawn picture or by the clock, for more than 30 pictures a second |
| [not_x86/](not_x86/README.md) | the game built and run on ARM |
