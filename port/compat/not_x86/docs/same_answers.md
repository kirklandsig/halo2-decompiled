# The game's functions beside a PC

`same_answers.py` calls every function of the game whose values are numbers and addresses
(13,029 that a PC's objects and ARM's both have), ten times each, with the same made-up
values: floats, small whole numbers, addresses of a piece of memory at a fixed place that
is filled with such numbers. Each program says what the function returned and what it
wrote, and the script compares that bit for bit. Whatever a function needs from a running
game is missing, so more than half of them crash, at the same call on both sides. The
others are the mathematics, the collision tests, the physics library's solver and shapes,
the data arrays, the bit streams of the network messages, the texts, the menus' items.

| | 32-bit ARM | 64-bit ARM, 4-byte addresses |
| --- | --- | --- |
| functions with an answer | 5,473 | 5,471 |
| every answer is the PC's | 5,290 | 5,275 |
| all that differs is the sign or the bits of a "not a number" | 94 | 90 |
| a float in its last places | 0 | 0 |
| a division by zero: a PC stops, ARM's answer is 0 | 0 | 4 |
| made up: two PC programs differ on the call as well | 51 | 63 |
| the rest | 38 | 39 |

**No sum is rounded otherwise** than in a PC's build with `--plain-floats`, which the
comparison uses: there the arithmetic is SSE's, one float at a time, and ARM's float unit
rounds the same way. The step that rounds a PC's floats where the console does
(`port/compat/float_unit.py`) is not in the ARM builds, so the last digits of an ARM and a PC game
differ. To add it, clang's optimiser has to run ahead of it, in `arm_object` of
`port/probe.py`, and a function that returns a float has to go on returning one where the
port's C files call it or are called: ARM hands the two over in different registers.

**The sign of "not a number".** An operation without a result (0/0, infinity less
infinity) sets the sign on x86 and leaves it clear on ARM, and of two such operands each
processor hands on another. The game sees that only where it reads a float's sign as a
bit: two of the physics library's box and triangle tests do.

**The rest** was run by itself in all four programs, and each was looked at in its first
call that differs. None is a fault of ARM's:

- Made-up counts and addresses lead a function over the test program's own variables, past
  the end of a table or past its own frame, where each program has something else. That is
  nearly all.
- The physics library's shapes take corners by their offset. At a made-up odd one, 32-bit
  ARM stops: its loads of several words want a multiple of 4. The real offsets are.
- The two box and triangle tests with the sign of "not a number".
- One function returns `memcmp`'s number, whose size each C library chooses.
- A PC's sines are the processor's own instructions (`port/compat/math.h`), which leave an angle past
  2^63 as it is; ARM's C library works it out. Some twelve functions differ for it.
- A list keeps an address that the heap gave it.
- A menu's list copies a number that is set only where the menus' definitions are loaded.

A few functions change their row from one run to the next, by what a variable that nobody
has set holds. What the comparison cannot see: what a function leaves in the game's
variables, functions that take a record by value or any number of values (364 have a name
of their own), and everything that takes more than one thread.
