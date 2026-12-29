# Checks of the source

The game's source relies on some choices of Microsoft's compiler. Here is how to find places
where clang can give a different result, both in the source and in a running game.

## `__assume(0)`: places the game says it never reaches

The source has `__assume(0)` in about a hundred files, mostly as a switch's `default`. It tells Microsoft's
compiler that no value gets there, and on the console such a value runs one of the cases. The game does reach
some of these places. The runtime reports the first 64 distinct places once each, with file and line,
and the program goes on with the next statement. `HALO2_PORT_ASSUME_STOP=1` stops it there instead.
To test nonconstant arguments of `__assume` too, build with `--undefined=promises` in
[`port/checks/run.py`](../../checks/README.md). The program reports the first 512 distinct places once each,
and `run.py` treats a false one as a finding.

Look into each new `__assume(0) reached` line. The next statement may use a value no case set.
Check which case the console program runs. `LIGHT_DEPTH_MODE` in `include/rendering/render_pass_states.h` is an
example of how to write that choice.

## Parameters that carry more than their type

On the console even a `bool` passed on the stack gets a four-byte slot. Some functions
read all four bytes at the address of that `bool` as a pointer. clang can copy just the
one byte, so the other three bytes of the pointer can be wrong.

The port keeps all four bytes of the proposed behaviour slot's address in the actors' choice
handlers (`t_slot_choice_argument` in `include/ai/behaviors/slot_handler.h`) and in the command
script's call to `evaluate_argument` (`src/ai/behaviors/actor_behavior_command_script.cpp`).
In `src/ai/behaviors/ai_joint_behaviors.cpp`, `joint_choose_behavior` still converts the address
to a `bool` when it calls `choose_child`, which does no harm because nothing below it reads the address.

`python3 port/compat/narrow_parameters.py` lists reads wider or narrower than the declared
parameter. Add `--casts` to check the function pointer casts that clang warns about.
Inspect the lists even when the command succeeds. A difference in width does not make it fail.
The type checks below can find more when the game makes the calls.

## The type checks

Start with the [Linux build tools and libraries](../../docs/building.md#the-tools).
Run the commands from the repository's root. Replace `/path/to/copy` with your disc image
or game folder. Choose the checks at build time. `1` selects `bool` and `call`. For any other combination
give the names separated by commas, for example `bool,call,float,stack`.

    HALO2_PORT_TYPE_CHECKS=1 python3 port/link.py --compiler clang --tag types --game-opt 2
    HALO2_PORT_DRIVE_D=/path/to/copy HALO2_PORT_WINDOW=1 build/port/types/image-run.elf 2>types.log
    python3 port/compat/type_reports.py build/port/types/image-run.elf types.log

Play through the place you want to check, then quit before the last command. The report
names calls that differ in argument count, width or calling convention. Add `--list` to
see every reported call. The runtime logs each pair of call site and function once, up to
8,192 pairs. The report also lists invalid `bool` values, reached `__assume(0)` statements
and failed stack checks. Look in `types.log` itself for float conversions.

The `bool`, `call` and `float` checks leave out the [float rounding step](float_rounding.md),
so the last digits can differ from the player's program. `stack` alone keeps the step.
Give the checked build a tag of its own. For `console_code_test.py` or a network game,
use a build without the checks.

| Check | What it reports |
| --- | --- |
| `bool` (in `1`) | a bool that holds neither 0 nor 1. The console tests the whole byte; clang may test the lowest bit alone, and always does without optimisation |
| `call` (in `1`) | a function called through a pointer of another type. Most are harmless, and `compat/type_reports.py` leaves those out |
| `float` | a float too large for a whole number, where the two turn it into different ones |
| `stack` | a write past a function's variables. What was overwritten is not known, so the program stops |

Where a `bool` holds a number, the PC version may need the whole byte, such as a kind of damage with two
flags. `t_whole_byte` in `include/base/whole_byte.h` is for that.

## Waits on plain memory

A loop that waits for another thread by reading a variable that is not `volatile` hangs once the
compiler reads it only once. The game has one, `cache_copy_buffer_reclaim`; `compat/msvc.h` keeps
clang from optimising that function.

`python3 port/compat/plain_waits.py` looks for more in clang's intermediate code. It fails
if it cannot read a file or finds a wait covered by neither `PORT_WAITS` in `msvc.h` nor
`HARMLESS` in the script. Look for `0 not listed` and `0 files not read` in the summary.
`python3 port/link.py --loops` writes `build/port/link/loops.tsv`. It lists loops in the
compiled game code that only another thread's write can end, and loops that nothing can end.
