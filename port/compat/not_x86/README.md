# port/compat/not_x86: the game on ARM

The game's source has x86 instructions between its C++ lines, at 131 places. This folder
is what lets another processor's compiler take the rest without a change in the
repository's source. There are two kinds of ARM program:

- **32-bit ARM Linux** has the whole game: it links, starts and plays in an emulator.
  That is most of this page.
- **64-bit ARM code whose addresses have 4 bytes** is for phones: those since about 2022
  run 64-bit programs only. All of the game's files compile so, and answer like a PC;
  the port's own files are not ready. [Its section](#64-bit-arm-with-addresses-of-4-bytes)
  says which way makes such objects, how the two kinds of code call each other, and what
  is missing.

[../README.md](../README.md#another-processor-arm) says why each part is as it is.

| File | What it is for |
| --- | --- |
| `source.py` | copies of the 86 source files that have such blocks, with a call of a C body in each block's place, of two in which a member that threads share is made volatile, and of four that call a function by a declaration that only an x86 lets pass; and the option that makes the compiler read them. `source.py OUT --list` prints every place |
| `emmintrin.h`, `xmmintrin.h` | the vector calls that the port's own C files make, in plain C. On the include path of a build for another processor only |
| `x86_names.h` | clang's names of single x86 instructions that the port's C files use, put in front of each of them |
| `link_arm.py` | the whole game as a 32-bit ARM program, out of a PC link's folder |
| `same_answers.py`, `same_answers.c` | thousands of the game's own functions called with the same made-up values on a PC and on each kind of ARM, and the answers compared bit for bit |
| `arm64.py` | the step that makes 64-bit objects with 4-byte addresses of clang's intermediate form |
| `arm64_test.py`, `arm64_test.c`, `arm64_test.h`, `arm64_test_game.cpp` | a small program of both kinds of 64-bit code, and what they hand each other |
| `low_memory.c` | the stacks, the heap and the start of a 64-bit program whose game code has 4-byte addresses |

## What it needs

On an x86 PC with Linux: clang and lld 18 with the LLVM tools (`llvm-objcopy`,
`llvm-nm`), what `port/link.py` needs for a PC link, and from Debian's or Ubuntu's
packages `qemu-user`, `libc6-dev-armhf-cross` and `libstdc++-13-dev-armhf-cross` (for 64
bits the same two with `arm64` in the place of `armhf`). An ARM program is started with

    qemu-arm -L /usr/arm-linux-gnueabihf PROGRAM

A program that starts itself again (the port does so where a fixed place in memory is
taken) cannot do that there: the system would have to know the emulator for ARM
programs (`qemu-user-binfmt`).

## The order

Each step uses only what the one before has shown to work. The first five need no
game data.

| | Step | What it shows | First look when it fails |
| --- | --- | --- | --- |
| 1 | `python3 port/compat/x86_in_c_test.py --arm` | that every number is the PC's: the 19 groups of C bodies that stand for the game's blocks, and 125 comparisons of vector calls, a million inputs each at two optimisation levels, by a sum of all answers | the sums' names: each is one body or one call. A difference in "not a number" alone is ARM's other sign for a result there is none of |
| 2 | `python3 port/probe.py --compiler clang --target arm --objects` | that all 1,833 game files compile and keep Microsoft's sizes | the first error of the file, by kind |
| 3 | `python3 port/compat/not_x86/same_answers.py --kinds arm` | that the game's own functions answer as on a PC, each by itself ([below](#the-games-functions-beside-a-pc)) | `--show NAME TRIAL` for a function in the list `differ-arm.tsv` |
| 4 | `python3 port/runtime/arm_test.py` | that a game object and the port's C code agree on how to call each other: numbers, 64-bit numbers, structures, text, threads, files | a family at a time, beginning with `clock_threads` and `files` |
| 5 | `python3 port/link.py --compiler clang --game-opt 2 --port-opt 3 --tag TAG`, then `python3 port/compat/not_x86/link_arm.py --pc TAG` | that nothing is missing | `build/port/arm/link.log`: a name with an x86 convention's letters or `@N` belongs to a port file that does not take its names from `symbol_names.h` |
| 6 | the program with the settings of a PC run (`HALO2_PORT_DRIVE_D`, `HALO2_PORT_XBE`, `HALO2_PORT_ROOT`, a gamepad script) | the start: the fixed memory, the static constructors, the first files | the crash report (`runtime/arm_faults.c`), below |
| 7 | the same as far as the main menu, then the first level | the threads, the drawing, the sound | the picture files (`HALO2_PORT_FRAME_FILE`) beside a PC run's |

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
`probe.py --call-types` list them. The menus and the first level's start have 110; none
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

## How far it comes

In the emulator the game starts, draws its title, takes a new profile through the
name keyboard, shows the main menu, plays the opening of the campaign's first level
to its end, and goes on into the room where the player is asked to look up. Nobody
has played it from there. The main menu's picture is the PC's. Films are left out, since a program for ARM
finds no libavcodec there.

| | In `qemu-arm` on a busy x86 PC with 56 processors (load 110 to 200) |
| --- | --- |
| start to title | under 40 s |
| the presses of the menus | 35 s apart is enough with a picture drawn every 10 to 20 s; with every frame drawn no press meets its screen |
| the level's first tick | about 270 s after the start |
| the level | 6 to 40 ticks a second, by the load, of the 30 that the game runs, with a picture every 20 s |

The level's state is the PC's. Two runs with one script, a PC's and ARM's, have 9,530
ticks in common: the random seed, the objects, their places, the players and 31 more of
the 48 columns are equal in every one. Eleven columns differ (lights, effects,
particles, trails, sounds), and these differ between two runs of one PC program as
well. Two part after the opening, the actors' records and the decals' vertices. They
part at the same ticks between a PC's -O0 and -O2 programs; which field it is has not
been looked for.

## What is not done

- `port/window/window_room.c` names two of the game's functions with an x86 convention's
  letter, so on ARM a window that is closed finds no network game to leave.
- The tests of the sound, the library and the network have not been built for ARM, and
  those of the picture have no command for it.
- The processor's written code for the picture (`graphics_program.c`, `graphics_pixel.c`)
  is for an x86 alone: on ARM the plain loops draw.
- The second view of the graphics memory lies at 0xf3145000. A 32-bit kernel gives a
  program nothing above about 0xbf000000, so there it has to be somewhere else; under a
  64-bit kernel and in the emulator the place is free.
- A real ARM processor, a graphics card, a sound output and a window on one.

## The game's functions beside a PC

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
| functions with an answer | 5,508 | 5,509 |
| every answer is the PC's | 5,333 | 5,319 |
| all that differs is the sign or the bits of a "not a number" | 102 | 96 |
| a float in its last places | 0 | 0 |
| a division by zero: a PC stops, ARM's answer is 0 | 0 | 4 |
| made up: two PC programs differ on the call as well | 48 | 65 |
| the rest | 25 | 25 |

**No sum is rounded otherwise** than in a PC's build with `--plain-floats`, which the
comparison uses: there the arithmetic is SSE's, one float at a time, and ARM's float unit
rounds the same way. The step that rounds a PC's floats where the console does
(`../float_unit.py`) is not in the ARM builds, so the last digits of an ARM and a PC game
differ. To add it, clang's optimiser has to run ahead of it, in `arm_object` of
`port/probe.py`, and a function that returns a float has to go on returning one where the
port's C files call it or are called: ARM hands the two over in different registers.

**The sign of "not a number".** An operation without a result (0/0, infinity less
infinity) sets the sign on x86 and leaves it clear on ARM, and of two such operands each
processor hands on another. The game sees that only where it reads a float's sign as a
bit: two of the physics library's box and triangle tests do.

**The rest** was run by itself in all four programs. No fault of ARM's was found among
them, though not each was followed to its line:

- Made-up counts and addresses lead a function over the test program's own variables, past
  the end of a table or past its own frame, where each program has something else. That is
  nearly all.
- The physics library's shapes take corners by their offset. At a made-up odd one, 32-bit
  ARM stops: its loads of several words want a multiple of 4. The real offsets are.
- The two box and triangle tests with the sign of "not a number".
- One function returns `memcmp`'s number, whose size each C library chooses.
- A list keeps an address that the heap gave it.

A few functions change their row from one run to the next, by what a variable that nobody
has set holds. What the comparison cannot see: what a function leaves in the game's
variables, functions that take a record by value or any number of values (364 have a name
of their own), and everything that takes more than one thread.

## 64-bit ARM with addresses of 4 bytes

The game's records and its map files hold addresses of 4 bytes, so its code has to keep
them whatever the processor. That does not need a 32-bit processor: an address below 4 GB
fits in 4 bytes, and a 64-bit register takes it with zeros above. So the game's objects
are 64-bit code that keeps 4 bytes for an address wherever it lies in memory. The port's
own files stay ordinary 64-bit C, which the system's libraries need, and hand the game
addresses from below 4 GB only. The Apple Silicon port by alosec works the same way.

### Which way makes the objects

| Way | Result |
| --- | --- |
| clang's own target of this kind, `arm64_32-apple-watchos` | the right code in another system's object format (Mach-O). `lld` for Linux: "unknown file type"; `llvm-objcopy` does not turn it into ELF. And it has the host's class layout, not Microsoft's |
| clang for Linux with the environment `_ilp32` | clang does not know it: pointers of 8 bytes, and then an error over the layout. The code writer behind it does know it |
| that code writer (`llc`), straight to an object | an object of the 32-bit kind (ELFCLASS32), which `lld` does not link with 64-bit ones |
| **the same, to assembly text, and clang's assembler for 64-bit Linux** | ordinary 64-bit objects. An address in data is `.word NAME`, for which a 64-bit object has a relocation too; the linker refuses one that does not fit |

The last is what `probe.py --target arm64-32 --objects` does. Its first step is the 32-bit
build's: clang's intermediate form for a Windows program on ARM, where every size and
offset is Microsoft's. `arm64.py` turns that into the new processor's (its head says how)
and changes what the two do in different ways. All 1,833 game files compile, in about a
minute on six processors. The code is a tenth larger than for 32-bit ARM.

### How the two kinds of code call each other

`arm64_test.py` checks each line of this table but the last, at two levels of the
optimiser.

| What goes over | How |
| --- | --- |
| whole numbers, 64-bit numbers, floats, `bool`, `short` | as between two C functions: eight registers for numbers, eight for floats, then the stack. The side that receives a narrow one widens it itself |
| an address | as a number with zeros above. It has to lie below 4 GB: there is no check, and a higher one loses its upper half when the game stores it |
| a function's address, either way | the same; both sides' code lies in the program, which is linked below 4 GB (`-no-pie`) |
| a record of up to four floats, by value or returned | as between two C functions |
| another record by value | its words, 4 bytes each, one after another: the C side has to take them so |
| another returned record | the game's side writes it where a first, ordinary argument points. (C's own rule has a register for that address, and up to 16 bytes come back in two) |
| any number of values (`printf`) | one last address, of the values: 4 bytes each, 8 for a `double` or a 64-bit number. The C side's function has the name `port_values_NAME`; the C runtime has those that the game calls |
| a class's table of functions, the list of what runs before `main` | 4 bytes an entry. The C library reads that list with 8, so the program calls it itself (`low_memory.c`) |
| exceptions, thread storage | the game has neither. The port's own thread variables stay on the C side |

The game's inline helpers (`xmmintrin.h`, `x86_in_c.h`) are part of its objects and need
nothing new; the vector calls become the processor's vector unit, which on 64-bit ARM
keeps very small numbers.

**What has to lie below 4 GB:** the program, the heap, every stack that game code runs on
(it hands out addresses of its own variables), and texts of the C library that the port
passes on: the environment is one. `low_memory.c` does this for tests.

**Volatile values** keep their order by a plain access and a fence. The processor's own
instructions for that stop at an address that is not a multiple of the value's size, and
the game has such ones. The emulator shows nothing of the order of memory, on either kind
of ARM.

### What works, and what stops each group

| Group | State |
| --- | --- |
| the game's files | 1,833 of 1,833 compile; the functions' answers are in the table above |
| the game's calls of the C runtime | `port/compat/msvc_runtime.c` as 64-bit code passes its own test, 132 checks at two levels |
| the port's C files, 88 | 65 compile as they are. **`long` stops 20 of the others**: Linux gives it 8 bytes in 64-bit code, and the headers of `port/platform` say `long` and `unsigned long` for the console's 4. With a 4-byte type for 29 words of three headers there, 85 compile (tried in copies) |
| the three that are left | `graphics_vulkan.c` checks sizes of the graphics card's records, which are others in 64 bits; `blocks.c` has records with addresses that the game reads; `pages.c` says `long` itself |
| `port/runtime`, tried with those copies | the tests of the clock and threads, the files, the drives, the saves at the end, the times, the input, the scripted gamepad and the game's own file and task layers pass, 591 checks. What fails lies in the tests: records of the kernel that they write in their 32-bit form |
| records of `port/platform` that hold an address | 14 of 59, in the graphics, sound and input headers. Such a field needs 4 bytes in C as well |
| the game's own variables that hold an address and that the port reads | 7, in `gamepad_script.c`, which is right for both, `window_room.c` and `graphics_level.c` |
| functions that write an address back through a pointer | 16, in the graphics and network headers: the game has 4 bytes there |
| functions that take or return a record by value | 36, most of them the network's, with an 8-byte user id |
| code that the port writes at run time | for an x86 only; the plain loops draw on ARM |

Not begun: the link of the whole game, a picture, a phone. Android starts only programs
that may lie anywhere, and puts them high, so there a loader of the port's own has to
place the game's part below 4 GB; whether the system leaves enough room there has not
been tried.
