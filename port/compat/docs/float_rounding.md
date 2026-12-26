# Where a float is rounded

The console's compiler keeps a float on the processor's old float unit (x87) while it can. It
has a double's precision there and is rounded only when it is stored. clang rounds at each step,
cast and name, as the C++ rules say. In one tick of a level that moves the last digit of some
number, and two ticks later a body lies elsewhere. `float_unit.py` stands before clang in the
command of `port/probe.py` and `port/link.py` and gives an optimised game file the console's
roundings. It runs clang to the optimiser's result, which it rewrites with these values in
double, and then from there to the object. The game's source stays as it is.

| Where the console's compiler | the value |
| --- | --- |
| may not use SSE in a file (its line of flags has no `/arch:SSE`) | every step of float arithmetic is on the float unit, over branches and loops |
| may | only this is: a root, a sine and their like, a function's float that comes back unrounded, a double or an unsigned number made a float; an expression that starts from one; what a root, a sine or a return is made of |
| has a variable that nothing but the float unit reads where it is made (`real m = a * b; ... sin(x) * m ... cos(x) * m`) | it is on the float unit too |
| reads such a value with SSE, in a loop, or behind a call of another function | it is stored, so rounded, where it is made; a step right behind the store that begins with it still has it unrounded |
| comes to a choice between two floats, to a step in one arm of a branch (`if (c) t *= x`), or to the truth of a comparison that is kept or is one part of a condition | that is a branch, though clang folds it: a stretch of code ends there |
| has a variable that the arms of a branch set, in a file with SSE | it is in memory where they meet, each arm rounds what it sets |
| reads a field behind a branch that the function itself has stored ahead of it | the float unit reads it from memory, so the arithmetic with it is the unit's; a variable would be SSE's |
| makes a value of what a call returned, and calls another function before the value is used | it is stored, so rounded, ahead of the second call |
| works on a variable in place in an arm (`if (t > limit) t *= x`), in a file without SSE | it stays on the unit on every way |
| returns a float at several places | each return has its own value on the float unit; a variable that is returned has one place in memory |
| returns a float that it worked out in SSE, or read from memory, from one of the 186 functions in `float_returns.txt` | it comes back in a register of SSE, rounded, and the caller goes on in SSE. The console's linker chose this where it saw all callers; a virtual function, or one called through a pointer, returns on the float unit |
| makes a float a byte or another unsigned number (`(byte)(x * 255.0f)`) | what is cut off is worked out on the float unit; for a signed number it is SSE's |
| has more of them than its stack can hold in this order | of three that take turns the third is stored; over a branch, one that lies above another which has to go first, used up or thrown away |
| has one that is wanted only two branches on, each with an arm that does without it | it is stored |
| takes the root, the sine or the like of one number twice | it is worked out once; so is a sum that a root and another line of the same stretch need. The number counts as a variable |
| adds a number to a field through another pointer (`x += *step`) and reads the field again | the next step still has the sum, the later ones the rounded field; a field that a loop adds up is rounded in each turn, a variable is not |
| divides by a constant, or several numbers by one | a product with the inverse; one division of 1 and products, also under a root. A product that is divided begins with what has to be worked out, then takes the inverse, then parameters and constants. Whole numbers divided by a whole number stand alone, and so does `(b - c) / (a * 2)` beside others by `a * 2` where that has no name of its own |

**The order of adding.** The console's compiler ranks the products of one expression, and in a file
with SSE it does not add `x*x' + y*y' + z*z'` from the left: it adds the last two first and `x*x'` last.
`float_order.py` does the same, ahead of clang's optimiser. A sum stays as the source has it when:

- its last product does not rank highest: `z, y, x` does not change, and `x, z, y` does not. Of two
  members the one further from the start of its structure ranks higher, of two variables the later one;
- it is written `y, x, z` and its first factors are read through one pointer, as a matrix's rows are;
- each product is the square of a number in memory (the length of a vector a function was handed);
- its first product reads the first number behind a pointer that the function changes;
- it is put together over several statements, or has a term that is no product.

**To give a sum an order of its own**, write it in two statements. The rule was read off the code that
the console's compiler makes of the game's source: of 936 sums of three terms or more that could be
compared, 873 are in the console's order; without it 690 of 940 are. For the others the compiler's
ranks depend on more: in small functions of their own it gives some of the same lines another order,
and without its link-time step it adds or multiplies 58 of 4,667 otherwise than in the whole program.
Products of three keep the order of the source, which is the console's in 337 of 350. The console's
compiler also takes common factors out, which the port does not do.

Two things these rules do not tell, and the game's source has a line under `GAME_BUILD` where it was
found to matter: a value that the console's compiler stored although they would keep it
(`PORT_ROUNDED(x)` rounds one), and a number that an assembly block reads from memory.

- **To see what it does** with a file: clang's `-S -emit-llvm -fno-discard-value-names -fno-builtin-fabs`
  output through `python3 port/compat/float_unit.py --list FILE.ll` (`--whole` for a file without SSE).
- **To leave it out**: `port/probe.py --plain-floats`, `port/link.py --flag=-DPORT_PLAIN_FLOATS` for a whole game, or an
  unoptimised build. A build with clang's run-time checks (`port/checks`) goes without it by itself.
- **Cost**: a build of the whole game takes about as long as without it, and the program is no larger.
- **To compile less often**: `HALO2_PORT_KEPT_OBJECTS=FOLDER` keeps the objects of the game's files in a folder that
  several checkouts and tests may share (`kept_objects.py`). A file is compiled again when its command, the compiler or
  the text of anything it reads is another one. Unset, nothing is kept. `kept_objects.py --trim GB` limits the room.
- A function that returns a float returns the double in it. On an x86 both come back in one register,
  so the port's C files call and are called as before. On ARM they do not
  ([not_x86/README.md](../not_x86/README.md)).
