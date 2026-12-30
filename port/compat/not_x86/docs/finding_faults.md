# Finding a fault on ARM

**Reading a crash on ARM Linux.** In the `port runtime: the game crashed` line,
`at` gives the instruction and `called from` the link register. A hardware fault also gives its
`address`. The next lines give the registers and possible callers on the stack.

For the plain program, run `llvm-symbolizer --obj=PROGRAM ADDRESS` with the
executable and the address after `at`. Try `called from` and the stack addresses
the same way. For the [position-independent program](arm64.md#a-position-independent-start-on-64-bit-linux)
subtract the loader's `slide` first and give `image.elf` in the place of the executable.

Start with the signal in the report.

| Signal | First suspicion |
| --- | --- |
| "an address the load cannot take" | on 32-bit ARM a float or several words read at an address that is no multiple of 4, in a file that was built without `-fmax-type-align=1`; on 64-bit ARM an `ldar` or `stlr` at an address that is no multiple of the value's size |
| "an instruction the processor does not have" | code the program writes at run time for an x86, or a call into data |
| "memory it has no access to" at a small address | a function called with its values in other places than it takes them from: compare the two declarations |
| "an arithmetic fault" | a whole number divided by zero in a 32-bit program. The division's own function raises the signal, so the caller is among the addresses on the stack. A 64-bit program has no such fault: the answer is 0 |
| its own abort | the lines before it |

**A fault without a crash.** If something is missing from the picture or an event
never happens, compare the runs up to the first difference.

1. Give both programs the same [gamepad script](../../../runtime/docs/gamepad_script.md)
   and settings. Use `HALO2_PORT_RECIPROCAL=table` on the PC too. Run the PC program
   under `qemu-i386`. Check that each press reaches the same screen on both runs.
   The script's `screen:` steps can wait for a screen by number.
2. Put `-d in_asm -D FILE` before the program name in each emulator command.
   Use a different file for each run. Look up the instruction addresses in each
   program's own executable. Find the first function you expected the ARM run
   to reach that only the PC reached. Look at its caller.
3. Start the ARM emulator with `-g PORT`. Connect a debugger to that port and
   set a breakpoint in the caller. Compare its arguments and the values it tests.
   Trace the first difference back to the code that wrote the value.

**Calls through a pointer of another type.** ARM passes floats and whole numbers
in different registers. Check narrow arguments too. In the [64-bit
build](arm64.md#how-the-two-kinds-of-code-call-each-other) the receiving function widens them itself.

Use the [PC type checks](../../docs/source_checks.md#the-type-checks) with
`HALO2_PORT_TYPE_CHECKS=call` and `type_reports.py --list`. The check misses
calls through a class's table of functions. Compare the declarations in the
caller and the function itself.

`source.py` corrects two such calls and two cases of passing a record by value
in the copies compiled for ARM. Its list `KINDS` covers four files.

- `src/physics_library/shapes/physlib_transform_shape_bounds.cpp` hands a float over as a whole number, the
  tolerance of a shape's bounds. Such a call shows as a crash "at a small address" in a function that takes a
  float before a pointer.
- `src/physics_library/compound_contacts/physlib_tree_overlap.cpp` reads the collision filter's answer through the
  pointer that the function returns. The answer is a small class, which the function writes where a hidden pointer
  says; an x86 function returns that pointer as well, ARM's does not. It shows as a crash at a wild address just
  after a call.
- `src/physics/physlib_world_creation.cpp` and `src/physics_library/dynamics/physlib_world_object_dispatch.cpp` hand a
  record of one byte over by value, and there its class has a constructor for copies. Such a record goes as the
  address of a copy. The functions' own files have a class without one, and take the value itself: they read a byte of
  the address, and "no" arrives as "yes" unless that byte is 0. Nothing crashes. `source.py` removes the copy
  constructor from the two callers' copies of the source.

**What to compare first.** Compare the random seed and the checksums of the game's
tables tick by tick, which `port/checks/states.py` writes down ([Two builds
compared](../../../checks/docs/two_builds.md)). A difference in rounding shows up
there before it shows in the picture. Start both runs in the same way, with the same
script and settings: one started by `states.py` and one started by hand part at the
first tick, even on one PC. Then compare the first frame that differs. Measure speed
on the hardware itself.

The [reciprocal setting](../../docs/c_library.md#host-differences) makes the PC use
the same approximations to `1 / x` and `1 / sqrt(x)` as ARM. Other differences in
[float rounding](same_answers.md) can remain.
