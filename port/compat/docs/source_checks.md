# Checks of the source

What the game's source counts on that another compiler does not give, and the tools that look for more of it.

## `__assume(0)`: places the game says it never reaches

The source has `__assume(0)` in about a hundred files, mostly as a switch's `default`. It tells Microsoft's
compiler that no value gets there, and on the console such a value runs one of the cases. The game does reach
some of these places, so `compat/msvc.h` has the runtime report each once, with its file and line, and the
program goes on with the next statement. `HALO2_PORT_ASSUME_STOP=1` stops it there instead. An `__assume` of
anything else is looked at only in a game that `port/checks` builds: there a broken one is a finding.

Which case the console runs is answered from retail's code, in the game's source under `GAME_BUILD`, where runs
reach such a place. In about 70 of the 175 places the port would go on with a number nobody set, so a new line
of this kind in a log is worth a look.

## Parameters that carry more than their type

On the console a parameter has 4 bytes on the stack whatever its type, and the game uses that:
some functions take a `bool` and read a pointer through its address. The port's compiler keeps a
copy of the one byte, so a write through that pointer goes astray. No option changes it. The
answer is a 4-byte type in the game build, which the source has for the actors' slot handlers and the
command script's call (`src/actor_behavior_command_script.cpp`). One call still shortens such an address, the joint
behaviour's (`joint_choose_behavior`, `src/ai_joint_behaviors.cpp`), and does no harm: the behaviours
below it take a plain true or false. `compat/narrow_parameters.py` lists the places in the text
that read more or less than a parameter's type and, with `--casts`, the casts between function types
that differ in a width. The type checks, next, find the rest in a running game.

## The type checks

`HALO2_PORT_TYPE_CHECKS=1 python3 port/link.py --compiler clang ...` builds a game that reports,
once for each place, what the two compilers do differently:

| Check | What it reports |
| --- | --- |
| `bool` (in `1`) | a bool that holds neither 0 nor 1. The console tests the whole byte; clang may test the lowest bit alone, and always does without optimisation |
| `call` (in `1`) | a function called through a pointer of another type. Most are harmless; `compat/type_reports.py PROGRAM LOG` keeps those that hand over another width |
| `float` | a float too large for a whole number, where the two turn it into different ones |
| `stack` | a write past a function's variables. What was overwritten is not known, so the program stops |

With the checks on, the optimised game (`--game-opt 2`) went through every level of the campaign, each ended
after a minute or two, and every multiplayer map, with no stop. A byte that holds a number and is called a bool
in the console's build is a byte in the game build: the kind of a damage and of a melee hit, a unit's aiming
mode, a sound's count of pitch ranges.

## Waits on plain memory

A loop that waits for another thread by reading a variable that is not `volatile` hangs once the
compiler reads it only once. The game has one, `cache_copy_buffer_reclaim`; `compat/msvc.h` keeps
clang from optimising that function. `compat/plain_waits.py` looks for more in the source and fails for
one that `msvc.h` does not list; `link.py --loops` looks in what a compiler made of it.
