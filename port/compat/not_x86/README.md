# port/compat/not_x86: the game on ARM

The game's source has x86 instructions between its C++ lines, at 131 places. This folder
is what lets another processor's compiler take the rest without a change in the
repository's source. There are two kinds of ARM program:

- **32-bit ARM Linux** has the whole game: it links, starts and plays in an emulator.
  That is most of this page.
- **64-bit ARM code whose addresses have 4 bytes** is for phones, including
  those that run 64-bit programs only. The game and the port link together on Linux. In
  `qemu-aarch64` the program presents a frame and asks for the maps on an empty
  drive. [Its section](#64-bit-arm-with-addresses-of-4-bytes) gives the commands,
  the calling conventions and what a phone still needs.

[../README.md](../README.md#another-processor-arm) says why each part is as it is.

| File | What it is for |
| --- | --- |
| `source.py` | Prepares copies for ARM. It replaces inline assembly with C calls, marks shared values volatile and corrects declarations that rely on the x86 calling convention. `source.py OUT --list` prints each change. |
| `emmintrin.h`, `xmmintrin.h` | the vector calls that the port's own C files make, in plain C. On the include path of a build for another processor only |
| `x86_names.h` | clang's names of single x86 instructions that the port's C files use, put in front of each of them |
| `link_arm.py` | the whole game for either kind of ARM, out of a PC link's folder |
| `same_answers.py`, `same_answers.c` | thousands of the game's own functions called with the same made-up values on a PC and on each kind of ARM, and the answers compared bit for bit |
| `arm64.py` | the step that makes 64-bit objects with 4-byte addresses of clang's intermediate form |
| `arm64_test.py`, `arm64_test.c`, `arm64_test.h`, `arm64_test_game.cpp` | a small program of both kinds of 64-bit code, and what they hand each other |
| `low_memory.c` | the stacks, the heap and the start of a 64-bit program whose game code has 4-byte addresses |
| `family_test.py` | headless tests of the 64-bit link's objects, with the game's layout on the calling side |
| `game_c.h`, `host_test.c`, `counts_test.c` | the game-side C declaration, Linux calls made only by tests, and the graphics tests' four-byte copies of host counters |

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
| 2 | `python3 port/probe.py --compiler clang --target arm --objects` | that all 1,872 game files compile and keep Microsoft's sizes | the first error of the file, by kind |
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

## How far it comes

In the emulator the game starts, draws its title, takes a new profile through the
name keyboard, shows the main menu, plays the opening of the campaign's first level
to its end, and goes on into the room where the player is asked to look up. Nobody
has played it from there. The main menu's picture is the PC's. That run had no ARM libavcodec for
films. The [Android build](../../android/README.md#music-and-films) can include one.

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

- The family tests below use the 64-bit link. The 32-bit runner covers the runtime
  and the C library. Both gamepad tests now pass on both kinds of ARM. The scripted
  pad and the window's close use the ARM names for the game's functions. The map
  test recognises either name of the pseudo-terminal and waits for the first state
  after insertion.
- Explicitly asking the 32-bit runner for `memory` also tries two checks that fail
  here. The emulator accepts a protection change on a page it has just unmapped.
- On 32-bit ARM the vertex programs run as plain loops; on 64-bit ARM the processor runs them as
  [its own instructions](../../graphics/vertex_code_arm64.h). The software path draws four pixels at
  once on 32-bit ARM and eight on 64-bit ARM (`port/speed/README.md`), and interprets the pixel
  programs on both.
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
(`../float_unit.py`) is not in the ARM builds, so the last digits of an ARM and a PC game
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
- A PC's sines are the processor's own instructions (`../math.h`), which leave an angle past
  2^63 as it is; ARM's C library works it out. Some twelve functions differ for it.
- A list keeps an address that the heap gave it.
- A menu's list copies a number that is set only where the menus' definitions are loaded.

A few functions change their row from one run to the next, by what a variable that nobody
has set holds. What the comparison cannot see: what a function leaves in the game's
variables, functions that take a record by value or any number of values (364 have a name
of their own), and everything that takes more than one thread.

## 64-bit ARM with addresses of 4 bytes

For the shared library on Android 11 and later see [the Android build,
app calls and tests](../../android/README.md).

The game keeps four-byte addresses in its records and maps. It runs as 64-bit
code with everything it can point to below 4 GB. As in alosec's Apple Silicon
port, the C that talks to the system still uses native addresses.

`probe.py --target arm64-32 --objects` starts with clang's intermediate form for
Windows on ARM to keep Microsoft's layout. `arm64.py` adapts it for AArch64.
The ILP32 code writer in `llc` produces assembly and clang's 64-bit Linux
assembler makes ordinary ELF64 objects. Going straight to objects gives ELF32,
which the linker cannot mix with ELF64. In data a `.word NAME` relocation
makes the linker check that an address fits.

### How the two kinds of code call each other

`arm64_test.py` checks each line of this table but the last, at two levels of the
optimiser.

| What goes over | How |
| --- | --- |
| whole numbers, 64-bit numbers, floats, `bool`, `short` | as between two C functions: eight registers for numbers, eight for floats, then the stack. The side that receives a narrow one widens it itself |
| a length passed as a native `size_t` | The game has a four-byte count. Before a direct call, `arm64.py` clears the upper half of each size register listed in `SIZE_REGISTERS`, including for tail calls. |
| an address | zero above bit 31. The app checks native pointer returns and stores before the game takes the low word |
| a function's address, either way | the same; both sides' code lies in the low image, placed there by Linux or by `loader.c` |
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
passes on, including the environment. `low_memory.c` serves the tests and the full link.

**Volatile values** keep their order by a plain access and a fence. The processor's own
instructions for that stop at an address that is not a multiple of the value's size, and
the game has such ones. The emulator shows nothing of the order of memory, on either kind
of ARM, and QEMU 8.2 breaks one rule: a read can pass the strict write before it
(`stlr`, then `ldar`). A thread can then miss its call, and one start of the game in five
stood still. A real processor keeps that order. The tests give each emulator that runs the
game's threads one processor of the PC, where the order holds.

### Where the two meet

All the game's files and the port's C++ take the game's side. Four C files in
`port/library` do too, `blocks.c`, `checksum.c`, `encode.c` and `pages.c`. They
follow lists and tables of four-byte addresses. Only the page lock needs a host
mutex. The network's C++ can pass whole records to the game without taking them
apart. The 64-bit link builds the native network code.

The rest of the port's C takes Linux's side. A pointer and a long there have eight
bytes. In shared storage the console's long still has four and `PORT_ADDRESS`
in `port/platform/game_address.h` marks a four-byte address. This includes a
field written through an output argument, the first word of a sound stream and
each entry of its table. The host widens these words on reading them. A host-only
record keeps its native pointers. The operating system sees its ordinary records
and calls. File handles index the runtime's table. A C stream is opaque and its
address must fit in a game word. The programs check this on open. The app uses a low handle.
Both widen signed file offsets on seek. A game argument list goes to the port's formatter.

The link keeps the system's constructors separate. It puts the game's list in
`game_starts`, changes the game's entry name and starts it on a low stack after
running that list. In the two programs the heap grows from 0x20000000 towards 0x40000000. Stacks start
there and end before 0x50000000. The thread wrapper sets the stack before calling
the system library. A game callback needs both low code and a stack like this.
New anonymous allocations try below 2 GB first, then between 0x84000000 and
0xf0000000. The port rejects a mapping whose last byte would be above 4 GB.

### Build and run on Linux

From the root, use an existing PC link folder for TAG or make one with the first
line. It supplies the object order, the units kept for inline functions and the
names to join. No PC program needs to run for the ARM link.

    python3 port/link.py --compiler clang --game-opt 2 --port-opt 3 --tag TAG
    python3 port/compat/not_x86/arm64_test.py
    python3 port/runtime/arm_test.py --arm64 --no-small-disk
    python3 port/compat/not_x86/link_arm.py --arm64 --pc TAG
    python3 port/compat/not_x86/family_test.py window library graphics sound link online

`--keep-game` on a later link reuses `arm64-game` after a change to host code
alone. Rebuild the game after a change to a shared header. `--no-small-disk` skips
three cases that use a separate file system. The last command uses the link's
own objects, with logs in `build/port/arm64/tests`. It returns failure if a
fixture fails. The native online fixture needs permission to open and bind
loopback sockets. Use `family_test.py --no-sockets` to skip it and keep
the offline checks. The graphics tests include the random vertex
programs from `host/program_test.c`. They use `HALO2_PORT_VERTEX_CODE=check`
to compare each block with the loops and check that generated code ran.
The drawing tests use four raster threads as in `port/graphics/test.py`. One repeat with the
host's full processor count stalled while another emulator was running.
The `link` check starts the game for a minute on a fresh empty drive and saves the frame
and its notes beside the log as `link-start.bmp` and `link-start.bmp.txt`.

For a start without game files or devices, use an empty directory for the drive,
no sound settings, the software drawing loops and no window.

    root="$PWD/build/port/arm64/run"
    mkdir -p "$root/d" "$root/input"
    env -i PATH="$PATH" HOME="$root" HALO2_PORT_ROOT="$root" \
        HALO2_PORT_DRIVE_D="$root/d" HALO2_PORT_INPUT_DIR="$root/input" \
        HALO2_PORT_FRAME_FILE="$root/frame.bmp" HALO2_PORT_WINDOW=0 \
        HALO2_PORT_GRAPHICS=software SDL_VIDEODRIVER=dummy \
        timeout -k 3 60 qemu-aarch64 -L /usr/aarch64-linux-gnu build/port/arm64/game-arm.elf

### A position-independent start on 64-bit Linux

After the plain link above, use the same TAG and the same game objects.

    python3 port/compat/not_x86/link_arm.py --arm64 --loader --pc TAG --keep-game arm64
    python3 port/compat/not_x86/family_test.py --loader

The second form is one file, `build/port/arm64-loader/game-pie.elf`. Use it
in place of `build/port/arm64/game-arm.elf` in the command above. Without
`--keep-game arm64` the link builds its own game objects. The plain program
and its tests stay in their own folder.

Linux places the small program and its libraries anywhere. In its read-only
data is another ELF, the link of the game and the port, with its relocations.
`loader.c` tries to reserve its whole range at 0x200000, then a megabyte
higher each time, stopping before the runtime's allocations at 0x10000000.
It never replaces a mapping. Both links allow 16 KB pages.

The loader copies the segments into zeroed memory, moves the four- and
eight-byte addresses and the local address table, and looks up imports in
the running program and its libraries. A page is never writable and runnable
at once. It flushes the instruction cache, sets the protections, runs the
host constructors and calls the low entry. The heap belongs to the outer
program from the start. The inner one uses thread keys for thread variables
and starts the game on its low stack as before. For a crash, subtract the
logged `slide` from the instruction address and use `arm64-loader/image.elf`
with the symbolizer.

The test starts twice on empty drives. The second time it holds the first
page (`HALO2_PORT_TEST_OCCUPY=1`) and asks the emulator for 16 KB host pages
(`-p 16384`). See `link-start` and `link-moved` in `build/port/arm64-loader/tests`.
This exercises the alignment of the two graphics views too. On a 16 KB kernel
the last 4 KB of the game's range share a page with the picture and cannot
be protected separately. A read-only request protects only the complete
host pages inside the requested range so adjacent game data stays writable.
A real kernel of that kind remains to be tried.

### A library loaded by a running app on 64-bit Linux

Use the PC folder from above. Omit `--pc TAG` for the default PC folder
`build/port/link`. The test also needs the plain `arm64` link.

    python3 port/compat/not_x86/link_arm.py --arm64 --app --pc TAG
    python3 port/compat/not_x86/family_test.py --app

Add `--keep-game arm64` to reuse the plain link's game objects. Load
`build/port/arm64-app/libgame.so` with `dlopen` and `RTLD_NOW | RTLD_LOCAL`.
`app.h` declares all six exports. Serialize the four control calls. They
return zero on success and -1 on failure. Status and text can be read at any time.

* `port_start(pairs, count)` copies an array of `struct port_setting_pair`,
  each a name and a value as C strings, then starts a monitor thread.
  Give the usual settings such as `HALO2_PORT_ROOT` and `HALO2_PORT_DRIVE_D`
  here. The game's environment is private. Success means the start was accepted.
* `port_status()` returns a `struct port_progress` by value. Its state is
  `PORT_IDLE`, `PORT_STARTING`, `PORT_RUNNING`, `PORT_PAUSED`, `PORT_STOPPING`
  or `PORT_ENDED`. Read `result` at the end. It counts frames, elapsed nanoseconds
  excluding pauses, live low stacks and owned mappings apart from the image.
* `port_pause()` waits for a frame boundary, drawing and sound writes to finish
  and the game clock to stop. It allows up to three seconds for saves,
  including short gaps between files. File ages and flush deadlines use the
  host clock throughout. `port_resume()` waits for the game clock to run again.
* `port_stop()` wakes a paused game and joins the monitor. Call it even after
  the game ends by itself, before another start or `dlclose`. Each start gets
  a fresh image. Shutdown is cooperative. A stuck frame can hold up a caller.
  If a worker fails and the game cannot finish within three seconds of a
  stop request, stop returns -1. Keep the library loaded until a retry succeeds.
  Teardown discards unfinished save replacements after the workers leave.
* `port_last(buffer, size)` copies the lines on the player's map packs, which stay
  however long the game goes on, and the tail of the game's diagnostics,
  including a terminating zero if size permits. Use `PORT_LAST_BYTES` to get all
  that is kept.

Only calls inside the embedded link get private allocation and thread functions.
The app searches for the image, heap blocks and individual stacks below
4 GB. Only the game's virtual pages need the lower 2 GB. The heap grows as
needed. The sizes and search ranges are in `app_space.h`.

Android's Java runtime keeps a range of 256 or 512 MB below 4 GB for large Java
objects. On many phones it overlaps the game's fixed addresses. The game
borrows pages only within one named mapping, at least 64 MB from the start
of the range, when none of the requested pages are resident. On Android it
returns empty pages and asks the kernel to restore the name
(`app_mappings.h`). File import and reports run in a different process.
The Java runtime in the game process can still allocate the same addresses
after the check.

It joins even detached threads before reusing their stacks. A driver callback
borrows a low stack on its own thread through `port_app_callback`. The process
keeps its signal handlers. A high address at a game handoff ends that run with
status 125 and names the place. A busy fixed graphics range fails the start.

The test's ordinary PIE (`app_test.c`) holds a gigabyte for a Java heap at
two different addresses, code and scattered pages before loading. One
layout leaves no place for the whole image above 2 GB.
It also starts the game inside a stand-in for the Java range, twice, and checks
that the range is whole and empty afterwards.
See `build/port/arm64-app/tests` for logs and the plain, 4 KB and 16 KB pictures.
The test compares all bytes and checks pause, restart and the host after stop.
The driver takes the library path then one `NAME=value` argument per setting.
With data, add `TEST_FRAMES=N` to pause after N frames instead of waiting for
the missing menu. Use the headless settings above.

### How far the 64-bit programs come

Both standalone links reach the disc error picture. The same two unused
compression stream calls as on 32-bit ARM still stop the game if called.

`family_test.py qos` takes the native probe checks through the host's packet
code without sockets. It tries both a host that allows port 1002 and one
that refuses it. A new base needs the last transport closed first.
`arm_test.py --arm64 gamepad` uses unreadable files and the host's 64-bit
key lists for the pad and keyboard.

With a player's own copy of the game both programs go through the menus by the
script `port/play/scripts/campaign.txt`: title, a new profile, main menu, the
campaign's options, level and difficulty. They then play the opening scene of the
first level, frame 810 after nine minutes in the emulator, with the software
picture and no sound. The scene looks as on a PC; no frame was compared yet.

### Still to do

1. Compare frames and tick sums with a PC run. The headless fixtures cover only
   part of the PC suites. They omit generated x86 instructions and real device
   output. On 32-bit ARM two checks of `arm_test.py memory` fail, since the emulator
   gives memory just freed to somebody else.
2. The standalone programs still keep finished stacks. Check the app's limits
   and the availability of its fixed graphics ranges on real devices.
3. Exercise a window, audio, graphics hardware and memory ordering on a real
   processor. Try the library with a player's data and compare with the programs.
4. Package the Android library and try the loader and executable mappings
   on phones with both page sizes.
