# Finding a fault on ARM

**Reading a crash.** The report names the signal, the address, the instruction, the
caller, the registers and the words on the stack that lie in the program.
`llvm-symbolizer --obj=PROGRAM ADDRESS` gives the function of each. What each signal
points to first:

| Signal | First suspicion |
| --- | --- |
| "an address the load cannot take" | a float or several words read at an odd address in a file that was built without `-fmax-type-align=1` |
| "an instruction the processor does not have" | code the program writes at run time for an x86, or a call into data |
| "memory it has no access to" at a small address | a function called with its values in other places than it takes them from: compare the two declarations |
| its own abort | the lines before it |

**A fault without a crash.** Something is not drawn, or never happens. Three steps find
where the two processors part:

1. Run the same script with the PC program in `qemu-i386`, which is as slow as the ARM
   one, so that the presses meet the same screens. If the fault shows there too, it is
   the script's or the emulator's.
2. Give both runs `-d in_asm -D FILE`. The emulator writes every piece of code it comes
   to. With each program's own names, the functions that only the PC's run comes to are
   the ones that were left out, and the caller of the first of them is the place.
3. Start the ARM program with `-g PORT` and stop it in that caller. Its arguments and the
   variables it tests say which value is another; go back to who writes that one.

A call through a pointer of another type can go wrong on ARM where it does not on a PC:
floats and whole numbers go in different registers, and a function takes it that its
caller has widened a narrow number. `HALO2_PORT_TYPE_CHECKS=call` in a PC build and
`compat/type_reports.py` list them. The menus and the first level's start have 110; none
exchanges a float for a whole number, and the narrow ones hand over 0 or 1. That check
does not see a call through a class's table. The game has 2,470 of those. Held against
the functions that stand in the tables, in clang's intermediate form, two are wrong on
ARM; and of all functions called by name, two take a record in another form than their
callers hand it over. `source.py` corrects the four (its list `KINDS`):

- `src/havok_transform_shape_bounds.cpp` hands a float over as a whole number, the tolerance of a
  shape's bounds. Such a call shows as a crash "at a small address" in a function that
  takes a float before a pointer.
- `src/havok_tree_overlap.cpp` reads the collision filter's answer through the pointer that
  the function returns. The answer is a small class, which the function writes where a
  hidden pointer says; an x86 function returns that pointer as well, ARM's does not. It
  shows as a crash at a wild address just after a call.
- `src/havok_world_creation.cpp` and `src/havok_world_object_dispatch.cpp` hand a record of one
  byte over by value, and there its class has a constructor for copies. Such a record goes
  as the address of a copy. The functions' own files have a class without one, and take
  the value itself: they read a byte of the address, and "no" arrives as "yes" unless that
  byte is 0. Nothing crashes. Of the 48 record types that go by value this is the only one
  with two forms.

**What to look at beside a PC run**, in this order: the random numbers' seed and the
sums of the game's tables tick by tick (`port/checks/states.py` writes them), since they
part where a rounding does; the first frame's picture; only then the speed, which an
emulator says nothing about. Two things have to be the same in both runs. One is the
script and every setting: a run that `states.py` starts and one started by hand part at
the first tick on one PC too. The other is the approximate `1 / x` and `1 / sqrt(x)`:
ARM takes them from the port's tables, and a PC only with `HALO2_PORT_RECIPROCAL=table`
(without it, from its own processor; an Intel one gave the tables' words).
