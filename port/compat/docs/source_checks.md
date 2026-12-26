# Checks of the source

The game's source relies on some choices of Microsoft's compiler. Here is how to find places
where clang can give a different result, both in the source and in a running game.

## `__assume(0)`: places the game says it never reaches

The source has `__assume(0)` in about a hundred files, mostly as a switch's `default`. It tells Microsoft's
compiler that no value gets there, and on the console such a value runs one of the cases. The game does reach
some of these places, so `compat/msvc.h` has the runtime report each once, with its file and line, and the
program goes on with the next statement. `HALO2_PORT_ASSUME_STOP=1` stops it there instead.
An `__assume` of anything else is tested only in a game that [`port/checks`](../../checks/README.md) builds. There a
false one is a finding.

Look into each new `__assume(0) reached` line. The next statement may use a value no case set.
Check which case the console program runs. For examples of how to write that choice under
`GAME_BUILD`, see `src/light_projection_constants.cpp` and `src/light_shadow_constants.cpp`.

## Parameters that carry more than their type

On the console even a `bool` passed on the stack gets a four-byte slot. Some functions
read all four bytes at the address of that `bool` as a pointer. clang can copy just the
one byte, so the other three bytes of the pointer can be wrong.

The game build uses a four-byte type for the actors' slot handlers (`t_slot_choice_argument`
in `include/slot_handler.h`) and the
command script's call (`src/actor_behavior_command_script.cpp`). One call still shortens such an address, the joint
behaviour's (`joint_choose_behavior`, `src/ai_joint_behaviors.cpp`), and does no harm: the behaviours
below it take a plain true or false.

`python3 port/compat/narrow_parameters.py` lists reads wider or narrower than the declared
parameter. Add `--casts` to check the function pointer casts that clang warns about.
The type checks below can find more when the game makes the calls.

## The type checks

Choose the checks at build time. `1` selects `bool` and `call`. For any other combination
give the names separated by commas, for example `bool,call,float,stack`.

    HALO2_PORT_TYPE_CHECKS=1 python3 port/link.py --compiler clang --tag types --game-opt 2
    HALO2_PORT_DRIVE_D=/path/to/copy HALO2_PORT_WINDOW=1 build/port/types/image-run.elf 2>types.log
    python3 port/compat/type_reports.py build/port/types/image-run.elf types.log

Play through the place you want to check, then quit before the last command. The report
names calls that differ in argument count, width or calling convention. Add `--list` to
see every reported call. A call is reported once for each pair of call site and function.
Look in `types.log` itself for float conversions.

A program with these checks leaves out the [float rounding step](float_rounding.md), so the last digits of its
numbers are not those of the player's program. Give it a tag of its own: a comparison with the console's results
(`console_code_test.py`) or a network game needs a program without the checks.

| Check | What it reports |
| --- | --- |
| `bool` (in `1`) | a bool that holds neither 0 nor 1. The console tests the whole byte; clang may test the lowest bit alone, and always does without optimisation |
| `call` (in `1`) | a function called through a pointer of another type. Most are harmless; `compat/type_reports.py PROGRAM LOG` keeps those that hand over another width |
| `float` | a float too large for a whole number, where the two turn it into different ones |
| `stack` | a write past a function's variables. What was overwritten is not known, so the program stops |

Where a `bool` holds a number, the game build may need the whole byte. For example,
`include/damage_event.h` uses a `byte` under `GAME_BUILD` to keep the damage kind and both flags.

## Waits on plain memory

A loop that waits for another thread by reading a variable that is not `volatile` hangs once the
compiler reads it only once. The game has one, `cache_copy_buffer_reclaim`; `compat/msvc.h` keeps
clang from optimising that function.

`python3 port/compat/plain_waits.py` looks for more in clang's intermediate code. It fails
if it cannot read a file or finds a wait covered by neither `PORT_WAITS` in `msvc.h` nor
`HARMLESS` in the script. `python3 port/link.py --loops` lists loops in the compiled
objects in `build/port/link/loops.tsv`.
