"""port/compat/float_rules: a compiler pass over LLVM's text form (LLVM IR, the .ll files): it keeps in double each float
that the console did not round. float_unit.py compiles the game's files with it.

The console's compiler keeps a float on the processor's old float unit (x87) for as long as it can, and there a value has
the precision of a double: it is rounded to a float only when it is stored. Neither a cast to float, nor a local variable
with a name, nor the return from a function rounds it. clang does what the C++ standard says and rounds at each of them,
so the last digit of a result can differ; and that digit decides on which side of a plane a point lies, or whether a body
at rest stays there.

What lies on the float unit follows rules that hold for every file, so the pass applies them to LLVM's text form,
between clang's optimizer and its code writer, and the game's source stays as it is. The words are a compiler's: a basic
block is a run of instructions without a branch, its predecessors are the blocks that branch to it, a value is live from
where it is made to its last use, and an edge leads from one block to another:

- The processor's other arithmetic unit (SSE) rounds the result of each float operation to a float. In a file the
  console builds without SSE arithmetic, every step of float arithmetic runs on the float unit, even across branches
  and loops. This is the case if the file's "// @flags" line has no /arch:SSE, or if the file has no such line.
  float_unit.py's --whole option selects it for any file.
- In files that allow SSE, the float unit computes roots, sines and similar operations. It also handles unrounded
  float returns and conversions from double, unsigned 32-bit integers and 64-bit integers. It can keep arithmetic
  that uses these results in the same basic block. It also computes expressions used only for one of these
  operations or for a return.
  An intermediate result used elsewhere or in another block counts as a variable. The float unit can compute a
  variable if only that unit reads it in the block that makes it. A return ends its block even when clang sends
  several returns to the same place. Each return has its own value on the float unit. A variable that the
  function returns has one place in memory.
  SSE handles numbers loaded once for several uses and parts of a local variable that the function writes and
  reads back. A variable on the float unit can still start from these numbers.
- SSE computes a variable if its expression starts from a value already available in SSE. This holds even
  when only the float unit reads the variable.
  The float unit can read some inputs directly from memory. These include a number loaded for several uses
  and a result already stored. Such inputs do not by themselves force the expression into SSE.
  A store or a branch can also put a result from the float unit in memory.
  A result that passes through a record field counts as a variable even when clang splits the record into
  separate values. If the source then copies the whole record, the float unit reads its fields from memory.
- The float unit computes an expression that uses its numbers twice, or that sets a variable read only in other
  basic blocks, if the other inputs are in memory. A field that SSE has already read counts as in memory here.
  A variable that is a copy of a field (real x = v->x) does not.
- The float unit also computes an expression that begins with one of its variables (cosine * v->x - sine * v->y),
  if a number in it is not the unit's and SSE has none at hand that the unit cannot read from memory. A variable
  that was stored is read back for it. An expression that begins with another number (v->x * sine + v->y * cosine)
  goes by the other rules.
- After a branch, the float unit reads some results that SSE computed before the branch from memory.
  These are record fields and variables widened to double, as for a square root. SSE still has the other variables.
- a comparison is made on the float unit, with both its sides, if one of them is worked out there or the source compares
  doubles (a - b > 0.0); and a step in double, (real)(1.0 / x), is worked out there, though clang does both in float.
  A number that the source keeps in a double is never rounded to a float;
- A value can wait on the float unit until its next use if only that unit reads it. A call in between,
  a read by SSE or a read in a loop makes the unit store the value and round it.
  A calculation used once in the same block can move past a call if it depends on no load or call result.
- The float unit is a stack. It stores a value if an older value below it must be used up or discarded
  first. When three values take turns, the unit stores the third. It also stores a value if two branches
  on its path each have an arm that does without it. In a file without SSE, a phi can take both a variable
  and its value after an update in place (t *= x). The stack rules treat those values as lying at the bottom
  if they are still on the unit. An arm that assigns the variable a new value does not count either.
- An operation immediately after a store can still start with the unrounded value. A comparison cannot.
  A sum of squares starts with the square of the last value computed.
- The rules treat a function defined in a class or marked inline as part of its caller if it makes no
  calls or calls only functions already treated this way. Functions in float_returns.txt stay calls.
  A value can wait through a vector square root (sqrtss) unless it also has to survive a branch.
  The console calls fmod, pow, acos and asin where they appear, and they take from the unit only what the same basic
  block has made. It can compute a square root or sine with an instruction where its only user needs it.
  The pass keeps it in place for a phi or a move into a loop that skips the original block.
  floor and ceil are functions that get their number from the unit;
- what both arms of a branch work out, such as the cosine of one angle, each arm works out for itself, so its steps can
  use the unrounded value;
- a loop with a few turns of a step or two each is written out, on the console and here: what follows it can still find
  the value of its last turn on the unit;
- what is made of a call's result cannot wait on the unit while another call runs: it is stored;
- in a file without SSE a variable that a loop changes lies in memory if the loop calls a function: its new value is stored in
  each turn, and what follows the loop reads it there;
- In a file with SSE, a variable set by the arms of a branch usually lies in memory where they meet.
  Each arm then rounds the value it assigns. The variable can stay on the float unit if that unit supplies
  at least one incoming value and the block just after the branch uses the variable. Every use in that block
  must be on the unit or widen the value to double.
- After a branch, the float unit reads a field that the function stored before the branch from memory
  when it combines that field with a value on the unit. SSE can still hold an ordinary variable in its place.
- a choice between two floats, a step that one arm alone has, and the truth of a comparison that is kept or is one part of a
  condition, are branches on the console, though clang folds them: a basic block ends there, and of (a || b) the way to the
  arm is open as soon as a holds. A product by a sign that such a choice made is a product, though clang chooses between x
  and -x;
- SSE has no instruction that turns a sign: there -x is 0 - x, and the minus of a zero has no sign;
- a float that becomes a byte or another unsigned number, (byte)(x * 255.0f), is worked out on the unit and cut off there;
  in a file with SSE, a signed conversion calls for the float unit if only the low byte is used, or if the number
  goes into a larger one beside others, as the parts of a color do.
  Otherwise the usual expression rules decide which unit computes the number.
- Without SSE, when the game adds a value read through another pointer to a field (field += *step),
  only the first use after the store can read the unrounded sum. It must be in the same basic block,
  with no intervening store or call that clears the float unit. Later uses read the rounded field
  from memory, as does each iteration of a loop that sums into a field.

The pass replaces division by a constant with multiplication by its reciprocal. Divisions by the same variable
can share one reciprocal unless both operands come from integers. The pass computes the reciprocal at the first
division, even under a square root. A later division can use it only if every path to that division goes
through the first one. The product starts with what has to be worked out, then takes the inverse, then parameters
and constants. A divisor that the source writes out in each quotient, instead of giving it a name, divides each
time if what is divided has to be worked out too, or is a constant other than 1. A repeated root, sine or similar
call reuses the first result if the calls match after earlier substitutions and every path to the second
passes through the first. A float widened for both calls counts as a variable then, and one of SSE if it
starts from there. In a file with SSE, the root of a constant is a double on the unit: compiling.py hides it from
clang's optimizer, which would work it out and round it.

clang marks the arithmetic of the game's own lines with "contract", which compat/msvc.h switches on and which changes
nothing on a processor without fused steps; the vector calls of compat/xmmintrin.h do not have it: each of them is one
instruction on the console, rounded by itself. PORT_ROUNDED(x) in msvc.h rounds in any place: for the few lines where the
console did store a value early.

A function that returns a float returns the double instead. On an x86 both come back in the same register of the float
unit, so callers that know nothing of this, the port's C files among them, read the right float. But the console's linker
lets a function hand its float back in a register of SSE where it was worked out there or lay in memory, and then it is
rounded: for its callers it is a variable of SSE, and its returns are stores. A caller in another file cannot see which kind
a function is of, so float_returns.txt names these.

float_order.py puts sums of three and more products in the console's order, in files that the console builds with SSE. For that
clang's first run is two: up to its optimizer, and the optimizer.

The files, in the order in which a function goes through them: source_form.py puts back what clang has folded, joined or
read as a whole number, divisions.py makes the console's products of its divisions, on_the_unit.py finds the results that
are worked out on the float unit, waiting.py how long each stays there, and unrounded.py writes them in double. forms.py and
function.py are what these read a function with, and compiling.py runs clang before and after."""

from float_rules.compiling import compile_rounded, list_one
