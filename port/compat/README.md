# port/compat: the compiler layer

The game's source was written for Microsoft's compiler and one processor, the console's. This folder lets another
compiler read it, and has another PC or processor give the console's answers. The source does not change for it.

It does four things:

1. **It speaks Microsoft's dialect.** `msvc.h` stands in front of every game file. It has the keywords, the vector type
   and the meaning of `__assume`. The rest is the choice of [the compiler and its flags](docs/compiler.md).
2. **It is the C library the game sees.** The small headers here have only the names the game uses.
   [Most calls go to the host's library](docs/c_library.md); where that would answer otherwise, the port has its own.
3. **It rounds as the console did.** A step between clang's optimiser and its code writer keeps a float in double
   precision where the console's compiler kept it, and [rounds it where that one stored it](docs/float_rounding.md).
4. **It takes the x86 out of the source** for [other processors](docs/arm.md): each assembly block gets a C body.

## The files

| File | What it gives |
| --- | --- |
| `msvc.h` | Microsoft's keywords for GCC, the meaning of `__assume(0)`, the time stamp counter's rate, the memory barrier for ARM, `PORT_ROUNDED`, and the words that the port answers the game's two questions: how far the mouse went (`include/mouse_aim.h`) and how many players a campaign takes (`include/campaign_players.h`) |
| `msvc_runtime.c` | host C calls, compiler helpers and the private headers in `runtime/`, built as one object |
| `runtime/text.h`, `runtime/sort.h` | 16-bit strings, case comparisons and the game's sorting order |
| `runtime/print.h`, `runtime/print_float.h` | narrow and wide printing, including Microsoft's two rounding steps for floats |
| `runtime/control_word.h`, `runtime/reciprocal_blocks.h` | the float unit's control word and the reciprocal instructions in assembly blocks |
| `runtime/checks.h`, `runtime/operators.h` | reports from compiler checks and ownership of C++ allocations |
| `xmmintrin.h`, `mmintrin.h` | the vector type and the calls the game makes on it |
| `float_unit.py`, `float_rules.py` | the step between clang's optimiser and its code writer that rounds a float where the console does ([below](docs/float_rounding.md)) |
| `kept_objects.py` | objects of earlier compiles, for those who ask for them |
| `float_order.py` | the part of that step that adds three products in the console's order |
| `float_returns.txt` | the game's functions that hand a float back rounded, for that step |
| `reciprocal.h` | the console's approximate reciprocals from a table |
| `x86_in_c.h` | the game's assembly in plain C++, for a processor that is not an x86 |
| `not_x86/` | for the same: the copies of the game's source with those calls in the place of the blocks, and the vector calls of the port's own C files ([not_x86/README.md](not_x86/README.md)) |
| `symbol_names.h` | how a function of the port's C code has to be called for the game's objects to find it |
| `stdio.h`, `stdlib.h`, `string.h` and the others | the C library the game sees |
| `math.h` | the same for its mathematical functions; on an x86 the sines, the arc tangents and the logarithms are the processor's own instructions, which the console's compiler wrote in their place |

## What is surprising here

- **A float's last digit matters.** In one tick of a level it moves a number, and two ticks later a body lies elsewhere.
  Two PCs in a network game part the same way, so both programs have to round alike.
- **The order of the arguments' evaluation is the compiler's own**, and so is the order in which three products are
  added. Both are held against the console's.
- **Fastcall is the default convention.** The host's own headers would have the game pass its arguments in the wrong
  places, so a game file must never include one.

## The tests

| Command | What it tests |
|---|---|
| `python3 port/compat/update_rate_test.py` | the second table. Without game data: that it finds a function of each kind in a small program of its own, and that each function the two tables name is in the game's source |
| `python3 port/compat/start_order_test.py --tag TAG` | whether the order of the game's start-up code matters in a linked program |
| `python3 port/compat/console_results_test.py` | the game's own functions against the console's numbers: 73 places where this compiler, a PC or a slip in the source could give another result. Each is a file of `console_results/` that says what can go wrong; its name runs it alone |
| `python3 port/compat/two_forms_test.py` | the functions with a part of their own under `GAME_BUILD`, in `two_forms/`: with it they give the console's numbers, and each file says whether they would without it |
| `python3 port/compat/evaluation_order_test.py` | every expression of the game's source whose parts C++ leaves unordered, each part followed through the functions it calls: that no part writes what another one reads. It builds nothing and takes about a minute. A place it names needs the console's order written out under `GAME_BUILD`, or a row in its `KNOWN` with the reason why the order does not matter |
| `python3 port/compat/same_code.py COMMIT` | nothing by itself: it builds every game file from COMMIT's source and from this one, with the player's flags, and names each function whose code differs, with the new names carried over; files in which nothing but comments changed, and nothing in the headers they reach, are left out (`--all` takes them too) (`docs/RENAMES.tsv`; one that is not listed there is known by its code). For a clean-up that is to change no behaviour: the console's checker does not see the lines under `GAME_BUILD`. About two minutes; it checks itself first |
| `python3 port/compat/float_unit_test.py` | 159 patterns compiled with and without SSE, 14 of them for the order of adding, checked against console results for 20,000 inputs. Vector calls, unoptimised code and files outside the game must stay unchanged, and each name in `float_returns.txt` has to be a function of the game that returns a float |
| `python3 port/compat/kept_objects_test.py` | that an object of an earlier compile (`kept_objects.py`) comes back exactly when nothing that it was made of has changed: a small file with two headers, compiled again after one change at a time |
| `python3 port/compat/console_code_test.py --tag TAG` | the game's functions that can run alone, each called in the console's program (`build/halo2.exe`, from `tools/check.py`) and in a linked Linux game (`port/link.py --tag TAG --game-opt 2`) with the same 5,000 made-up inputs, and compared bit by bit: some 470 that work with floats, with `--all --inputs 1000` some 1,800 (four and eleven minutes of processor time, six at once). Which words of a record are pointers, counts or bools is found by trying (`console_code/learn.h`, `truths.h`), so data that no level holds comes up too. `console_code/known.txt` says why some differ; `--show FUNCTION` prints the first differences and the input that they come from. `console_code_runner_test.py` tests the comparison itself |
| `python3 port/compat/x86_in_c_test.py` | C replacements for assembly and vector instructions against a million inputs each. `--every` covers every float for single-float inputs. `--arm` adds an emulated ARM run |
| `python3 port/compat/reciprocal_test.py` | reciprocal tables against every 256th input (`all` for every input) and the routines called from assembly. `--windows` runs the Windows routines under Wine |
| `python3 port/compat/campaign_players_test.py` | the game's rules for three and four players in a campaign (`src/campaign_players.cpp`), on a made-up game. Each rule is a file of `campaign_players/`; with their names it runs those alone |
| `python3 port/compat/replaced_names_test.py` | which body survives when the game and the port define the same name |
| `python3 port/compat/msvc_runtime_test.py` | the compiler layer's runtime as a game file reaches it, and 40,000 random numbers printed through it. `--target msvc --wine` as Windows programs, `--target linux` and `--compiler gcc` with the other layouts |
| `python3 port/compat/host_differences_test.py` | nothing: it measures what this PC's C library does otherwise than another's could ([Host differences](docs/c_library.md#host-differences) |
| `python3 port/compat/narrow_parameters.py`, `plain_waits.py`, `type_reports.py` | searches: parameters read in another width than their type's; loops that wait on plain memory; what a game built with the type checks has reported |

**Values that nobody has set.** A folder's tests can be run with garbage in every variable and block of memory that was never written, which otherwise often holds 0 and hides a mistake: clang fills the variables, the C library of Linux the blocks. The first `#` keeps clang from saying so in every line.

    CCC_OVERRIDE_OPTIONS='#+-ftrivial-auto-var-init=pattern' MALLOC_PERTURB_=165 python3 port/library/test.py

The objects in `build/port/` have the fill in them until the same test is run without it. Of `port/runtime/test.py
--windows --wine` four runs named "trace" fail then: they list each library call of the start, and the fill is one.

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
