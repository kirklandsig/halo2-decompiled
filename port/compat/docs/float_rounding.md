# Where a float is rounded

A difference in the last digit of a float can change where a body lies two ticks later.
The console's compiler keeps some floats on the processor's old float unit (x87). There
they have a double's precision until stored. Its other arithmetic unit (SSE) rounds each
float operation. clang also rounds at a cast to float or an assignment to a float variable.

For optimized PC builds, `port/probe.py` and `port/link.py` put `float_unit.py` before
clang in the compiler command. It runs clang up to the end of optimization, rewrites the
arithmetic that belongs on x87 to use doubles, then runs clang to make the object. What
rewrites it is `float_rules/`, a compiler pass over LLVM's text form (LLVM IR). Its files
have the rules below, one for each step that a function goes through (`__init__.py` names
them in order). It works by basic blocks, runs of instructions without a branch, and by
the liveness of each value, from where it is made to its last use. The game's source stays as it is. For ARM
builds `not_x86/console_floats.py` applies the same rules between the steps that make an
object there.

In the table the float unit is x87. A value that SSE has *at hand* is already available in SSE, and the
float unit does not read it from memory.

| Where the console's compiler | what follows |
| --- | --- |
| may not use SSE in a file (its line of flags has no `/arch:SSE`) | every step of float arithmetic is on the float unit, over branches and loops |
| may use SSE | x87 takes square roots, sines and the like, unrounded float returns and conversions to float from double, from an unsigned 32-bit number or from a 64-bit one. It also takes arithmetic that starts from one of these in the same basic block, or serves only one of these operations, an unrounded return or a conversion to double |
| has a variable that nothing but the float unit reads where it is made (`real m = a * b; ... sin(x) * m ... cos(x) * m`) | it is on the float unit too, unless it starts from what SSE has worked out. Numbers in memory do not count as that: the float unit reads them from there |
| stores a result, or sets a variable with it in an arm of a branch, and a value of the float unit is in it (`x *= limit / sqrt(s)`) | it is worked out on the float unit from the unrounded value, unless SSE has another part of it at hand |
| sets a variable that only other basic blocks read, or uses values of the float unit twice in one expression (`v->x * cosine - v->y * sine`) | it is worked out on the float unit from the unrounded value, unless SSE has another part of it at hand. A field counts as memory here even where SSE has read it already; a copy of it (`real x = v->x`) is a variable, which SSE has at hand |
| begins an expression with a variable that it has worked out on the float unit (`cosine * v->x - sine * v->y`, `cosine * distance`) | the expression is worked out there too, if a number in it is not the unit's and SSE has none at hand that the unit cannot read from memory. A variable that was stored is read back for it. An expression that begins with another number (`v->x * sine + v->y * cosine`) goes by the other lines of this table |
| reads, behind a branch, a value that SSE made ahead of it | the float unit reads it from memory if it is a field of a record, or a variable that is widened to double somewhere, as for a root; SSE has any other variable at hand |
| puts a result through a field of a record (`scaled.i = v.i * k; w.i += scaled.i`) | the field is a variable, though clang takes the record apart |
| copies a record as a whole after its fields were set | the fields are read from memory, so rounded; so is, behind a branch, a field that was stored at once |
| compares with what is worked out on the float unit, or compares doubles (`a - b > 0.0`) | both sides are worked out there |
| works a value out in double (`(real)(1.0 / x)`) | that is on the float unit, though clang does it in float. A number that the source keeps in a `double` is never rounded to a float |
| works a value out ahead of a branch, for one arm (`real d = a - b; if (c) e = sqrt(d * d)`) | it is worked out there. clang's optimizer would move it into the arm, so that is switched off until the roundings are settled |
| works out the same thing in both arms of a branch (`if (left) turn(sin(a), cos(a)); else turn(sin(-a), cos(a));`) | it is worked out in each arm, where the steps that follow have it unrounded. clang's optimizer would take the cosine out ahead of the branch; that is switched off too |
| multiplies by a sign that a branch chose (`sign = c ? 1.0f : -1.0f; ... x * sign`) | it does that multiplication. clang chooses between `x` and `-x` instead, which the step turns back |
| calls `fmod`, `pow`, `acos` or `asin` | that is a function, called at its place. A number that it gets from ahead of a branch is stored, so rounded. A root or a sine is an instruction and is worked out where its only reader stands |
| calls `floor` or `ceil` (`(long)floor(seconds * ticks_per_second)`) | the function gets the unrounded number. Rounded to a float first, a product just below a whole number would become that number, and `floor` would give one more. One just above it would too, and `ceil` would give one less |
| has a loop with a few turns of a step or two each (`for (i = 0; i < 3; i++) d[i] = a[i] - b[i]`) | the loop is written out, so what follows it can find the last turn's value unrounded. A longer loop stays one |
| reads such a value with SSE, in a loop, or behind a call of another function | it is stored, so rounded, where it is made; a step right behind the store that begins with it still has it unrounded, though a comparison reads the stored one, and a sum of squares (`sqrt(x * x + y * y)`) begins with the square of the value made last |
| adds up in a loop that calls a function (`total += part->mass`), in a file without SSE | the total is stored in each turn, and what follows the loop reads the rounded one |
| takes the root of a vector (`_mm_sqrt_ss`) while such a value waits | it goes on waiting, but for one that has to last over a branch as well |
| comes to a choice between two floats, to a step in one arm of a branch (`if (c) t *= x`, also for several variables with one factor), or to the truth of a comparison that is kept or is one part of a condition | that is a branch, though clang folds it: a basic block ends there. Of `a \|\| b` a true `a` goes straight to the arm, without a look at `b` |
| has a variable that the arms of a branch set, in a file with SSE | it is in memory where they meet, each arm rounds what it sets. If the float unit works out what at least one arm sets, and nothing but the float unit reads the variable right behind the branch, it stays on the unit |
| reads a field behind a branch that the function itself has stored ahead of it | the float unit reads it from memory, so the arithmetic with it is the unit's; a variable would be SSE's |
| makes a value of what a call returned, and calls another function before the value is used | it is stored, so rounded, ahead of the second call |
| works on a variable in place in an arm (`if (t > limit) t *= x`), in a file without SSE | it stays on the unit on every path |
| returns a float at several places | each return has its own value on the float unit; in a file with SSE a variable that is returned has one place in memory |
| returns a float that it worked out in SSE, or read from memory, from one of the 186 functions in `float_returns.txt` | it comes back in a register of SSE, rounded, and the caller goes on in SSE. The console's linker chose this where it saw all callers; a virtual function, or one called through a pointer, returns on the float unit |
| makes a float a byte or another unsigned number (`(byte)(x * 255.0f)`) | what is cut off is worked out on the float unit; for a signed number it is SSE's, unless only its low byte is used |
| needs values in a different order from the one on the x87 stack | of three values used in turn, the third is stored. Across a branch, a value is stored if one below it must be used or discarded first |
| needs a value beyond two branches, each with an arm that does without the value | the value is stored |
| takes the root, the sine or the like of one number twice | it is worked out once; so is a sum that a root and another line need, but a square or a sum of squares only in the same basic block. The number counts as a variable |
| adds a number to a field through another pointer (`x += *step`) and reads the field again, in a file without SSE | the next step still has the sum, the later ones the rounded field; a field that a loop adds up is rounded in each turn, a variable is not |
| divides by a constant, or divides several numbers by the same divisor | multiplies by the reciprocal. A shared reciprocal is computed once, even under a square root. In a product the computed factors come first, then the reciprocal, then parameters and constants. A division of two whole numbers stays separate. So does `(b - c) / (a * 2)`, or `-1 / (a * 2)`, when other divisions repeat `a * 2` without giving it a name |

**The order of adding.** In a file with SSE the console's compiler often adds three products
as `(second + third) + first`. This can change the last bit of the sum.

`float_order.py` compares the products' first factors, then their second factors if needed.
A field farther from the start of its structure ranks higher. Of two variables, the one
first assigned later ranks higher. The third product must rank above the first to move it.

- For squares, the script waits until after optimization. It keeps the source order if all
  the numbers still come from memory, or if the source reads them through a pointer.
- For other products, it changes the order before optimization. It leaves the sum alone
  if the second product ranks above the third, if the first two products' first factors
  come through one pointer in descending order of offset, or if the first product reads
  at offset zero through a pointer variable assigned more than once.
- A longer sum, such as the four squares of a quaternion, is turned round completely
  (`((third + fourth) + second) + first`), but only if each product ranks above the one before it.

**To keep the source order**, write the sum in two statements. The script looks only for
products in one expression. Its rules do not reproduce every choice of the console's
compiler. In particular the port leaves common factors in place.

Some places need help from the source, in what moves bodies, vehicles and players. The names are in
`include/base/math/float_rounding.h`, and in the console's build each is the plain expression. Where the console
stored a value earlier than these rules predict, `PORT_ROUNDED(x)` forces the rounding of a float
store, and `PORT_ROUND(variable)` that of a variable. Where it kept a value that they round,
`PORT_UNROUNDED(x)` and the type `unrounded_real` are doubles, which holds on ARM too.
The source also accounts for values that assembly blocks read from memory. The other functions whose
last digits differ have no such help. [`known.txt`](../console_code/known.txt) lists those that the
comparison found, with the cause where somebody has looked for it.

- **To see the rounding rules at work**, take the clang++ command from the file's
  [probe log](compiler.md#running-the-probe), starting at `clang++`. Use an optimized PC
  object build. Replace `-c -o FILE.o` with
  `-S -emit-llvm -fno-discard-value-names -fno-builtin-fabs -fno-builtin-floor -fno-builtin-ceil -o FILE.ll`.
  Run `python3 port/compat/float_unit.py --list FILE.ll`. Add `--whole` if the source's
  `@flags` line lacks `/arch:SSE`. The command prints the rewritten LLVM text and a count
  of results. What is done ahead of the optimizer is missing there: the order of sums, and the names that
  tell a field, a copy of one in a variable, what begins with a variable, a result kept in a double, and a
  comparison in double.
- **To leave out both steps**, add `--plain-floats` to a clang probe or
  `--flag=-DPORT_PLAIN_FLOATS` to `python3 port/link.py`. Both steps are skipped in a
  build that is not optimized, and in a PC build with clang's `-fsanitize=` checks.
- **To compile less often**: `HALO2_PORT_KEPT_OBJECTS=FOLDER` keeps the optimized PC objects of the game's files in a
  folder that several checkouts and tests may share. The cache checks the compiler, command, environment,
  rounding rules and input files. Without the setting there is no shared cache. To trim it
  to 4 GB, run `HALO2_PORT_KEPT_OBJECTS=FOLDER python3 port/compat/kept_objects.py --trim 4`.
- **Float returns.** The rewrite changes a float return to double. On x86 both use the same
  x87 register, so the port's C calls still work. On ARM they do not, so C code that calls
  such a function [declares a
  `double`](../not_x86/docs/arm64.md#how-the-two-kinds-of-code-call-each-other).
