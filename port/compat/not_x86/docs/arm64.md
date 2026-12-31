# 64-bit ARM with addresses of 4 bytes

For the shared library on Android 11 and later see [the Android build,
app calls and tests](../../../android/README.md).

The game runs as 64-bit code with four-byte addresses. Linux and Android use the low 4 GB.
[The Mac](../../../macos/README.md#how-it-works) adds a base address to reach a higher 4 GB range.
The C code that talks to the system uses native addresses. The steps below describe Linux.

`python3 port/probe.py --compiler clang --target arm64-32 --objects` starts
with clang's intermediate code for 32-bit Windows on ARM to keep Microsoft's
layout. `arm64.py` adapts it for AArch64. The ILP32 layout keeps `int`, `long`
and pointers at four bytes each. `llc` writes assembly and clang's 64-bit Linux
assembler makes ordinary ELF64 objects. Going straight to objects gives ELF32,
which the linker cannot mix with ELF64. In data a `.word NAME` relocation
makes the linker check that an address fits.

## How the two kinds of code call each other

`arm64_test.py` checks each line of this table but the last, at two levels of the
optimiser.

| What goes over | How |
| --- | --- |
| whole numbers, 64-bit numbers, floats, `bool`, `short` | as between two C functions: eight registers for numbers, eight for floats, then the stack. The side that receives a narrow one widens it itself |
| but a float that a C++ function returns | as a `double`, on 32-bit ARM too. [The rounding rules](../../docs/float_rounding.md) decide whether to round it to float first. The C caller declares a `double`. A C function returns the float it declares |
| a length passed as a native `size_t` | The game has a four-byte count. Before a direct call, `arm64.py` clears the upper half of each size register listed in `SIZE_REGISTERS`, including for tail calls. |
| an address | zero above bit 31. The app checks native pointer returns and stores before the game takes the low word |
| a function's address, either way | the same; both sides' code lies in the low image, placed there by Linux or by `loader.c` |
| a record of up to four floats, or of up to four doubles, by value or returned | as between two C functions |
| another record by value | its words, 4 bytes each, or 8 where a field needs an address that is a multiple of 8, one after another: the C side has to take them so |
| another returned record | a plain record of up to 4 bytes comes back in a register. For any other, the game's side writes the record to the address that it gets as a first, ordinary argument. (C's own rule has a register for that address, and up to 16 bytes come back in two) |
| any number of values (`printf`) | one last address, of the values: 4 bytes each, but 8 at a multiple of 8 for a `double` or a 64-bit number. The C side's function has the name `port_values_NAME`; the C runtime has those that the game calls |
| a class's table of functions, the list of what runs before `main` | 4 bytes an entry. The C library reads that list with 8, so the program calls it itself (`low_memory.c`) |
| exceptions, thread storage | the game has neither. The port's own thread variables stay on the C side |

The game's inline helpers (`xmmintrin.h`, `x86_in_c.h`) are part of its objects and need
nothing new; the vector calls become the processor's vector unit, which on 64-bit ARM
keeps very small numbers.

**Linux and Android** need room below 4 GB for the program, heap, every stack game code runs on
(it hands out addresses of its own variables), and texts of the C library that the port
passes on, including the environment. `low_memory.c` serves the tests and the full link.

**Volatile values.** The game keeps some values at addresses that are not multiples
of their size. ARM's `ldar` and `stlr` instructions can fault there. `arm64.py` puts
a fence after a plain volatile read or before a plain volatile write to keep the order.

In QEMU 8.2 a read can pass the preceding write (`stlr` then `ldar`). A thread can
miss its wake-up and the game can hang at start-up. `family_test.py` uses
`one_processor()` in `same_answers.py` to run each emulator on one CPU of the host.

## Where the two meet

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
`game_starts` and changes the game's entry name. At its start the program runs that list
on a low stack, then the game. In the two programs the heap grows from 0x20000000 towards 0x40000000. Stacks start
there and end before 0x50000000. The thread wrapper sets the stack before calling
the system library. A game callback needs both low code and a stack like this.
New anonymous allocations try below 2 GB first, then between 0x84000000 and
0xf0000000. The port rejects a mapping whose last byte would be above 4 GB.

## Build and run on Linux

Start with the [PC build tools](../../../docs/building.md#the-tools). The tests
also use `qemu-aarch64`, `taskset`, the ARM64 headers and libraries under
`/usr/aarch64-linux-gnu` and the GCC libraries under
`/usr/lib/gcc-cross/aarch64-linux-gnu/13` (`KINDS` in `same_answers.py`).

Run these commands from the repository's root. Choose a name for `TAG` and use
it in both commands that take one. Skip the first command only if the PC link in
`build/port/TAG` is current and used `--game-opt 2`. It supplies the object order, the extra files for
inline functions and the names to join. No PC program needs to run for the ARM link.

    python3 port/link.py --compiler clang --game-opt 2 --port-opt 3 --tag TAG
    python3 port/compat/not_x86/arm64_test.py
    python3 port/runtime/arm_test.py --arm64 --no-small-disk
    python3 port/compat/not_x86/link_arm.py --arm64 --pc TAG
    python3 port/compat/not_x86/family_test.py

`--keep-game` on a later link reuses the game's objects in `arm64-game` after a
change to host code alone. If a file that they were made of has changed, the link
refuses them: leave the option out then. `--no-small-disk` skips
three cases that use a separate file system. `arm64_test.py` prints the checks
passed at `-O0` and `-O2`. `arm_test.py` gives a count for the runtime.

The last command tests all families on the link's own objects. Each test prints
`passes` or `FAILS` and leaves a log in `build/port/arm64/tests`. A failure
gives exit status 1. Add `--no-sockets` to skip the native online test if
you cannot open and bind loopback sockets. The other tests still run.

The graphics tests include the random vertex programs from
`port/graphics/host/program_test.c`. They use `HALO2_PORT_VERTEX_CODE=check`
to compare each block with the loops and check that generated code ran.
The drawing tests use four raster threads as in `port/graphics/test.py`.
The `link` check starts the game on a fresh empty drive. It waits up to 1,200 seconds
for frame 30 and the messages about missing map files. It saves the picture and its
notes beside the log as `link-start.bmp` and `link-start.bmp.txt`.

To try the plain program without game files or devices, leave the drive empty
and run without sound or a window. Expect messages about missing files and the
disc error picture in `build/port/arm64/run/frame.bmp`. The game keeps drawing
it until `timeout` ends this manual run after 60 seconds. Status 124 is expected.
The first line picks one CPU the current process is allowed to use.

    cpu=$(python3 -c 'import os; print(min(os.sched_getaffinity(0)))')
    root="$PWD/build/port/arm64/run"
    mkdir -p "$root/d" "$root/input"
    env -i PATH="$PATH" HOME="$root" HALO2_PORT_ROOT="$root" \
        HALO2_PORT_DRIVE_D="$root/d" HALO2_PORT_INPUT_DIR="$root/input" \
        HALO2_PORT_FRAME_FILE="$root/frame.bmp" HALO2_PORT_WINDOW=0 \
        HALO2_PORT_GRAPHICS=software SDL_VIDEODRIVER=dummy \
        timeout -k 3 60 taskset -c "$cpu" qemu-aarch64 -L /usr/aarch64-linux-gnu build/port/arm64/game-arm.elf

## A position-independent start on 64-bit Linux

After the plain link above, use the same TAG and the same game objects.

    python3 port/compat/not_x86/link_arm.py --arm64 --loader --pc TAG --keep-game arm64
    python3 port/compat/not_x86/family_test.py --loader

The second form is one file, `build/port/arm64-loader/game-pie.elf`. Use it
in place of `build/port/arm64/game-arm.elf` in the command above. Without
`--keep-game arm64` the link builds its own game objects. The plain program
and its tests stay in their own folder.

Linux places the small program and its libraries anywhere. In its read-only
data is another ELF, the link of the game and the port, with its relocations.
`loader.c` first tries to reserve the whole image at the address of its first
loadable segment. It tries a megabyte higher each time until the image would
extend above 0x10000000, where the runtime's allocations begin.
It never replaces a mapping. The small program and the image in it both allow 16 KB pages.

The loader copies the segments into zeroed memory, moves the four- and
eight-byte addresses and the local address table, and looks up imports in
the running program and its libraries. A page is never writable and runnable
at once. It flushes the instruction cache, sets the protections, runs the
host constructors and calls the low entry. The heap belongs to the outer
program from the start. The inner one uses thread keys for thread variables
and starts the game on its low stack as before. For a crash inside the embedded
image, subtract the `slide` in the `port loader:` line from the instruction
address. Use the result as `ADDRESS` in
`llvm-symbolizer --obj=build/port/arm64-loader/image.elf ADDRESS`.

The test starts twice on empty drives. The second time it holds the first
page (`HALO2_PORT_TEST_OCCUPY=1`) and asks the emulator for 16 KB host pages
(`-p 16384`). See `link-start` and `link-moved` in `build/port/arm64-loader/tests`.
This exercises the alignment of the two graphics views too. On a 16 KB kernel
the last 4 KB of the game's range share a page with the picture and cannot
be protected separately. A read-only request protects only the complete
host pages inside the requested range so adjacent game data stays writable.
A real kernel of that kind remains to be tried.

## How far the Linux programs come

Both standalone links reach the disc error picture. The same two unused
compression stream calls as on 32-bit ARM still stop the game if called.

Two of the checks above can be run alone.

- `python3 port/compat/not_x86/family_test.py qos` tests the network probes
  with simulated sockets. The host accepts port 1002 on the first run and
  refuses it on the second. Each run closes the transport before starting
  it again with port base 30000.
- `python3 port/runtime/arm_test.py --arm64 gamepad` uses unreadable files
  and the host's 64-bit key lists for the pad and keyboard.

With your own copy of the game, set `HALO2_PORT_DRIVE_D` in the command above
to the folder containing `maps` and `default.xbe`. Add
`HALO2_PORT_GAMEPAD_SCRIPT="$PWD/port/play/scripts/campaign.txt"` among the
settings after `env -i`. Allow more than the 60 seconds of the empty-drive test.
The [script](../../../runtime/docs/gamepad_script.md) creates a profile and
takes both programs through the menus to the opening scene. The pictures
of that scene have yet to be compared frame by frame with a PC's; the
[state of the levels](../README.md#how-far-it-comes) has been, tick by tick.
