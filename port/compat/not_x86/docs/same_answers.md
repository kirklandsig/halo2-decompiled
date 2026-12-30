# The game's functions beside a PC

`same_answers.py` compares individual game functions on a PC, 32-bit ARM and
64-bit ARM with four-byte addresses. It needs no game data. From the repository's
root run

    python3 port/compat/not_x86/same_answers.py

The script builds two PC programs and one for each kind of ARM. The second PC
program is optimised at another level and has the files in reverse order. It
helps tell when the made-up input alone can give different answers.

The script tries functions common to the programs that it can call with numbers
and addresses. By default it tries up to ten sets of inputs per function. Each
program gets the same numbers and the same test memory at a fixed address.
The script compares return values and the count and checksum of changed words. It records the first 200 changes in detail.
In changed words and the first result word it replaces program and stack addresses with a marker for each range.

A function may need data that only a running game has. A trial that crashes on
both sides, times out or gives no record on either side is skipped. A crash on
one side alone counts as a difference. A function needs at least one trial that
can be compared to count as having an answer. Here is one run.

| | 32-bit ARM | 64-bit ARM, 4-byte addresses |
| --- | --- | --- |
| functions with an answer | 5,452 | 5,451 |
| every answer is the PC's | 5,292 | 5,297 |
| all that differs is the sign or the bits of a NaN | 81 | 73 |
| a float in its last places | 0 | 0 |
| a division by zero: a PC and 32-bit ARM stop, 64-bit ARM's answer is 0 | 0 | 7 |
| made up (the second PC program disagrees or gives no answer) | 19 | 18 |
| the rest | 60 | 56 |

**What the zero in the float row means.** In this run no function's only differences
were in the last places of a float. Both sides [round as the console
did](../../docs/float_rounding.md). With `--plain-floats` neither does. The
comparison sets `HALO2_PORT_RECIPROCAL=table` for the runs.

**The sign of a NaN.** An operation without a result (0/0, infinity less
infinity) sets the sign on x86 and leaves it clear on ARM, and of two such operands the
two processors may hand on different ones. The game sees that only where it reads a float's sign as a
bit: two of the physics library's box and triangle tests do.

**The rest** is called `other` in the summary. The comparison exits with status 1
if either ARM program has any such functions. The table above would give status 1.

Look in `build/port/same-answers/differ-arm.tsv` or `differ-arm64-32.tsv`.
Use column two for `TRIAL`. Match the full name in column three to column two of `rows.tsv`.
Use its first column for `NAME`. `--show` takes the first match for that short name.

    python3 port/compat/not_x86/same_answers.py --show NAME TRIAL

This prints the call in each program from the last build, including the words
it changed. Here are causes of differences to look for.

- Made-up counts and addresses lead a function over the test program's own variables, past
  the end of a table or past its own frame, where each program has something else. That is
  nearly all of `other`.
- The physics library's shapes take corners by their offset. At a made-up odd one, 32-bit
  ARM stops: its loads of several words want a multiple of 4. The real offsets are.
- The two box and triangle tests with the sign of a NaN.
- One function returns `memcmp`'s number, whose size each C library chooses.
- A PC's sines are the processor's own instructions (`port/compat/math.h`), which leave an angle past
  2^63 as it is. ARM's C library works it out.
- A list keeps an address that the heap gave it.
- A menu's list copies a number that is set only where the menus' definitions are loaded.

An uninitialised variable can put a function in a different row on the next run.
The comparison misses writes to the game's own variables, functions that take or
return records by value or take a variable number of arguments, and work that
needs several threads.
