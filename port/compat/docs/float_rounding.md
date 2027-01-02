# Where a float is rounded

A difference in the last digit of a float can change where a body lies two ticks later.
The console's compiler keeps some floats on the processor's old float unit (x87). There
they have a double's precision until stored. Its other arithmetic unit (SSE) rounds each
float operation. clang also rounds at a cast to float or an assignment to a float variable.

For optimized PC builds, `port/probe.py` and `port/link.py` put `float_unit.py` before
clang in the compiler command. The script asks clang for LLVM's text form (LLVM IR).
For files that allow SSE, `float_order.py` adjusts sums of products before optimization,
and sums of squares and the sums in `sum_orders.txt` afterwards. Then `float_rules/` rewrites the arithmetic that belongs
on x87 to use doubles, and clang makes the object. The game's source stays as it is.
On ARM `not_x86/console_floats.py` applies the same rules.

`float_rules/__init__.py` lists the steps in order. The rules work on basic blocks,
runs of instructions without a branch. They track each value from where it is made
to its last use.

In the table the float unit is x87. A value that SSE has *at hand* is already available
in SSE. The float unit can read some of these values from memory. A value that *waits*
stays on the x87 stack at double precision until its next use.

| Where the console's compiler | what follows |
| --- | --- |
| may not use SSE in a file (its line of flags has no `/arch:SSE`) | every step of float arithmetic is on the float unit, over branches and loops |
| may use SSE | x87 takes square roots, sines and the like, unrounded float returns and conversions to float from double, from an unsigned 32-bit number or from a 64-bit one. It also takes arithmetic that starts from one of these in the same basic block, or serves only one of these operations, an unrounded return or a conversion to double |
| sets a variable that only x87 reads in the same basic block (`real m = a * b; ... sin(x) * m ... cos(x) * m`) | x87 computes the variable unless its expression starts with a result already in SSE. A number that x87 can read from memory does not force the expression into SSE |
| stores a result, or sets a variable with it in an arm of a branch, and a value of the float unit is in it (`x *= limit / sqrt(s)`) | it is worked out on the float unit from the unrounded value, unless SSE has another part of it at hand |
| sets a variable that only other basic blocks read, or uses values of the float unit twice in one expression (`v->x * cosine - v->y * sine`) | it is worked out on the float unit from the unrounded value, unless SSE has another part of it at hand. A field counts as memory here even where SSE has read it already; a copy of it (`real x = v->x`) is a variable, which SSE has at hand |
| begins an expression with a variable that it has worked out on the float unit (`cosine * v->x - sine * v->y`, `cosine * distance`) | the expression is worked out there too, if a number in it is not the unit's and SSE has none at hand that the unit cannot read from memory. A variable that was stored is read back for it. An expression that begins with another number (`v->x * sine + v->y * cosine`) goes by the other lines of this table |
| computes a value with SSE before a branch and reads it afterwards | the float unit reads record fields from memory. It also reads variables from memory if they are widened to double, as for a square root. SSE has other variables at hand |
| puts a result through a field of a record (`scaled.i = v.i * k; w.i += scaled.i`) | the field is a variable, though clang takes the record apart |
| copies a whole record after setting its fields | the copy reads rounded values from memory. If a field is stored as soon as it is computed, reading it after a branch also gives the rounded value |
| compares with what is worked out on the float unit, or compares doubles (`a - b > 0.0`) | both sides are worked out there |
| works a value out in double (`(real)(1.0 / x)`) | that is on the float unit, though clang does it in float. A number that the source keeps in a `double` is never rounded to a float |
| computes a value before a branch for use in just one arm (`real d = a - b; if (c) e = sqrt(d * d)`) | the subtraction stays before the branch. The port stops clang from moving it into the arm until the rounding rules have run |
| works out the same thing in both arms of a branch (`if (left) turn(sin(a), cos(a)); else turn(sin(-a), cos(a));`) | it is worked out in each arm, where the steps that follow have it unrounded. clang's optimizer would take the cosine out ahead of the branch; that is switched off too |
| multiplies by a sign that a branch chose (`sign = c ? 1.0f : -1.0f; ... x * sign`) | it does that multiplication. clang chooses between `x` and `-x` instead, which the step turns back. A sign that a parameter chooses (`x * (high ? 1 : -1)`) is a whole number and takes no branch, so the next operation gets the unrounded product |
| changes a sign in SSE (`-x`) | it computes `0 - x`, so the minus of a zero is a zero without a sign. clang changes the sign bit. An arc tangent of a zero with that sign gives half a turn to the other side. The float unit has an instruction that changes the sign, and there both compilers do the same |
| calls `fmod`, `pow`, `acos` or `asin` | that is a function, called at its place. A number that it gets from ahead of a branch is stored, so rounded. A root or a sine is an instruction and can move to the block of its only reader |
| calls `floor` or `ceil` (`(long)floor(seconds * ticks_per_second)`) | the function gets the unrounded number. Rounded to a float first, a product just below a whole number would become that number, and `floor` would give one more. One just above it would too, and `ceil` would give one less |
| has a loop with a few turns of a step or two each (`for (i = 0; i < 3; i++) d[i] = a[i] - b[i]`) | the loop is written out, so what follows it can find the last turn's value unrounded. A longer loop stays one |
| reads an x87 result with SSE, in a loop or after another function call | x87 stores and rounds the result when it makes it. An operation immediately after the store can still start with the unrounded result. A comparison reads the stored value. A sum of squares (`sqrt(x * x + y * y)`) starts with the square of the last value computed |
| adds up in a loop that calls a function (`total += part->mass`), in a file without SSE | the total is stored in each turn, and what follows the loop reads the rounded one |
| calls `_mm_sqrt_ss` while a value waits on x87 | the value stays on x87 unless it also has to survive a branch |
| comes to a choice between two floats, to a step in one arm of a branch (`if (c) t *= x`, also for several variables with one factor), or to the truth of a comparison that is kept or is one part of a condition | that is a branch, though clang folds it: a basic block ends there. Of `a \|\| b` a true `a` goes straight to the arm, without a look at `b` |
| sets a variable in both arms of a branch in a file with SSE | each arm normally rounds and stores its value. The variable can stay on x87 if x87 supplies at least one value and the block where the arms meet reads the variable. Every use in that block must run on x87 or widen the variable to `double` |
| stores a field before a branch and afterwards combines it with a value on x87 | x87 reads the field from memory and does the arithmetic. SSE can still hold an ordinary variable |
| makes a value of what a call returned, and calls another function before the value is used | it is stored, so rounded, ahead of the second call |
| works on a variable in place in an arm (`if (t > limit) t *= x`), in a file without SSE | it stays on the unit on every path |
| returns a float at several places | each return has its own value on the float unit; in a file with SSE a variable that is returned has one place in memory |
| produces the result of a function in `float_returns.txt` | the caller gets a rounded float in SSE, whether the function returns it or runs inline. The console's linker could see all callers. Virtual functions and calls through pointers return on the float unit |
| makes a float a byte or another unsigned number (`(byte)(x * 255.0f)`) | the float unit computes the value before truncation. It also does so for a signed conversion if only the low byte is used, or if the number goes into a larger one beside others. So it treats the parts of a color, which the source cuts with `(long)` and keeps in a `dword`. Other signed conversions follow the usual expression rules |
| needs values in a different order from the one on the x87 stack | of three values used in turn, the third is stored. Across a branch, a value is stored if one below it must be used or discarded first |
| needs a value beyond two branches, each with an arm that does without the value | the value is stored |
| repeats a root, sine or similar calculation | the second use takes the first result if every path to it passes through the first calculation. The same holds for a sum used by a root and another line. Squares and sums of squares are reused only within a basic block. The argument counts as a variable. These are instructions that change no memory, and [`math.h`](../math.h) says so to clang. clang can then use a number after such a call that it stored before it |
| takes the root of a constant (`(real)sqrt(5.0)`), in a file with SSE | the root is a double on the float unit. clang would work it out in advance as a float, so the port hides the call until the rounding rules have run |
| adds a number read through another pointer to a field (`field += *step`) in a file without SSE | only the first use after the store can read the unrounded sum. It must be in the same block, with no intervening store or call that clears x87. A loop that adds into a field rounds it on each turn |
| divides by a constant, or divides several numbers by the same divisor | multiplies by the reciprocal. A later division can reuse the first division's reciprocal only if every path to it goes through the first division. This holds even under a square root. In a product the computed factors come first, then the reciprocal, then parameters and constants. A division whose operands both come from integers stays separate. So does `(b - c) / (a * 2)`, or `-1 / (a * 2)`, when other divisions repeat `a * 2` without giving it a name |

**The order of adding.** In a file with SSE the console's compiler often adds three products
as `(second + third) + first`. This can change the last bit of the sum. It does so on the float
unit too: the three squares under a root are added in double, in an order that follows these rules.

`float_order.py` compares the products' first factors, then their second factors if needed.
A field farther from the start of the same structure or array ranks higher. Of two variables,
the one first assigned later ranks higher. If neither comparison decides, the script compares
each product's first factor with the other's second. A product wins if at least one comparison
favors it and neither favors the other. The third product must outrank the first for the
script to move the first to the end.

- For squares, the script keeps the source order if all the numbers still come from memory
  after optimization. It also keeps the order if the source reads every number through a
  pointer and the function is not marked for inlining.
- For squares in double, as under a root, a number counts as memory only if it lies outside the
  function's own variables. In `heading = *motion; ... sqrt(heading.i * heading.i + ...)` the numbers
  are the variable's, though clang reads them from `*motion`.
- For other products, it changes the order before optimization. It leaves the sum alone
  if the second product ranks above the third, if the first two products' first factors
  come through one pointer in descending order of offset, or if the first product reads
  at offset zero through a pointer variable assigned more than once.
- A longer sum, such as the four squares of a quaternion, is turned round completely
  (`((third + fourth) + second) + first`), but only if each product ranks above the one before it.

**Some sums follow no rule.** The console's compiler ranks some factors by their place in its own
tables, so any of the three products can come last. [`sum_orders.txt`](../sum_orders.txt) lists such
sums by function, and the script gives them the listed order after optimization. The head of the
list says how a line is written.

**To keep the source order**, write the sum in two statements. The script looks only for
products in one expression. Its rules do not reproduce every choice of the console's
compiler. In particular the port leaves common factors in place.

Some places need help from the source, in what moves bodies, vehicles and players. The names are in
`include/base/math/float_rounding.h`. In the matching build the expressions stay as written,
`PORT_ROUND` expands to nothing and `unrounded_real` is `float`. Where the console
stored a value earlier than these rules predict, `PORT_ROUNDED(x)` forces the rounding of a float
store, and `PORT_ROUND(variable)` that of a variable. Where it kept a value that they round,
`PORT_UNROUNDED(x)` and the type `unrounded_real` are doubles, which holds on ARM too.
The source also accounts for values that assembly blocks read from memory. The other functions whose
last digits differ have no such help. [`known.txt`](../console_code/known.txt) lists those that the
comparison found, with the cause where somebody has looked for it.

- **To see the rounding rules at work**, start with an optimized PC object build from
  [the probe](compiler.md#running-the-probe). The listing shows the rounding pass alone.
  It skips the changes to the order of sums, the handling of roots of constants and the marks the full build adds before
  optimization to distinguish fields, variables and expressions in double precision.

  1. Copy the first line of the file's probe log starting at `clang++`.
  2. Replace `-c -o FILE.o` (including the actual object path) with
     `-S -emit-llvm -fno-discard-value-names -finline-hint-functions -fno-builtin-fabs -fno-builtin-floor -fno-builtin-ceil -o FILE.ll`.
     Run the edited command from the repository's root. It writes `FILE.ll`.
  3. Run `python3 port/compat/float_unit.py --list FILE.ll`. Add `--whole` if the first
     30 lines of the source have no `@flags` line or that line lacks `/arch:SSE`.
     The command prints the rewritten LLVM text and a count of results.
- **To leave out both the reordering and the rounding pass**, add `--plain-floats` to a
  clang probe or `--flag=-DPORT_PLAIN_FLOATS` to `python3 port/link.py`. Both are skipped in a
  build that is not optimized, and in a PC build with clang's `-fsanitize=` checks.
- **To compile less often**: `HALO2_PORT_KEPT_OBJECTS=FOLDER` keeps the optimized PC objects of the game's files in a
  folder that several checkouts and tests may share. The cache checks the compiler, command, `CCC_OVERRIDE_OPTIONS`,
  three include path variables, rounding rules and input files. Without the setting there is no shared cache. To trim
  it to 4 GB, run `HALO2_PORT_KEPT_OBJECTS=FOLDER python3 port/compat/kept_objects.py --trim 4`.
- **Float returns.** The rewrite changes a float return to double. On x86 both use the same
  x87 register, so the port's C calls still work. On ARM a C++ function that returns a float
  returns a double even when the rounding pass is off. C code that calls it
  [declares a `double`](../not_x86/docs/arm64.md#how-the-two-kinds-of-code-call-each-other).
  A C function still returns the float it declares.
