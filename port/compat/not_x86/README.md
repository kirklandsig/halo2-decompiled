# port/compat/not_x86: the game on ARM

For building the game for an ARM processor. Its source has x86 instructions between the C++ lines, and this folder lets
another processor's compiler take it without a change in the repository's source. There are two kinds of ARM program:

- **32-bit ARM Linux.** The whole game links and starts, and in an emulator it goes from the menus into the first level.
- **64-bit ARM code whose addresses have 4 bytes**, for phones and for the Mac. The [Android
  app](../../android/README.md) and the [Mac's program](../../macos/README.md) are made of it, and it runs as a Linux
  program in an emulator too.

**How it works.** The compiler reads copies of the source files, in which each assembly block is a call of a C body. The
objects keep Microsoft's layout, so the records have the console's sizes. [Another processor: ARM](../docs/arm.md)
says why each part is as it is.

## The files

| File | What it is for |
| --- | --- |
| `source.py` | Prepares copies for ARM. It replaces inline assembly with C calls, marks shared values volatile and corrects declarations that rely on the x86 calling convention. `source.py OUT --list` prints each change. |
| `emmintrin.h`, `xmmintrin.h` | the vector calls that the port's own C files make, in plain C. On the include path of a build for another processor only |
| `x86_names.h` | clang's names of single x86 instructions that the port's C files use, put in front of each of them |
| `link_arm.py` | the whole game for either kind of ARM, out of a PC link's folder: the folder `build/port/TAG` that `port/link.py --tag TAG` leaves, which has the order and the names of the objects |
| `same_answers.py`, `same_answers.c` | thousands of the game's own functions called with the same made-up values on a PC and on each kind of ARM, and the answers compared bit for bit |
| `console_floats.py` | rounds the game's floats [where the console does](../docs/float_rounding.md), between the steps that make an ARM object |
| `arm64.py` | the step that makes 64-bit objects with 4-byte addresses of clang's intermediate form |
| `arm64_test.py`, `arm64_test.c`, `arm64_test.h`, `arm64_test_game.cpp` | a small program of both kinds of 64-bit code, and what they hand each other |
| `low_memory.c` | the stacks, the heap and the start of a 64-bit program whose game code has 4-byte addresses |
| `loader.c` | a 64-bit program that carries the game inside itself and puts it where there is room |
| `app.h`, `app.c`, `app_*.h`, `app_*.c`, `app_*_test.c` | the game as a library that a running app loads, and its tests ([A library loaded by a running app](docs/app_library.md)) |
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

Each step uses only what the one before has shown to work. The first six need no
game data.

| | Step | What it shows | First look when it fails |
| --- | --- | --- | --- |
| 1 | `python3 port/compat/x86_in_c_test.py --arm` | that every number is the PC's: the 19 groups of C bodies that stand for the game's blocks, and 125 comparisons of vector calls, a million inputs each at two optimisation levels, by a sum of all answers | the sums' names: each is one body or one call. A difference in "not a number" alone is ARM's other sign for a result there is none of |
| 2 | `python3 port/compat/float_unit_test.py --arm` | that a float is rounded where the console rounds it: small functions on both kinds of ARM, held against checksums of what the console's code makes of them | the pattern's name, then what `console_floats.py` makes of its text |
| 3 | `python3 port/probe.py --compiler clang --target arm --objects` | that every file of the game compiles and keeps Microsoft's sizes | the first error of the file, by kind |
| 4 | `python3 port/compat/not_x86/same_answers.py --kinds arm` | that the game's own functions answer as on a PC, each by itself ([more](docs/same_answers.md)) | `--show NAME TRIAL` for a function in the list `differ-arm.tsv` |
| 5 | `python3 port/runtime/arm_test.py` | that a game object and the port's C code agree on how to call each other: numbers, 64-bit numbers, structures, text, threads, files | a family at a time, beginning with `clock_threads` and `files` |
| 6 | `python3 port/link.py --compiler clang --game-opt 2 --port-opt 3 --tag TAG`, then `python3 port/compat/not_x86/link_arm.py --pc TAG` | that nothing is missing | `build/port/arm/link.log`: a name with an x86 convention's letters or `@N` belongs to a port file that does not take its names from `symbol_names.h` |
| 7 | the program with the settings of a PC run (`HALO2_PORT_DRIVE_D`, `HALO2_PORT_XBE`, `HALO2_PORT_ROOT`, a gamepad script) | the start: the fixed memory, the static constructors, the first files | [the crash report](docs/finding_faults.md) (`runtime/arm_faults.c`) |
| 8 | the same as far as the main menu, then the first level | the threads, the drawing, the sound | the picture files (`HALO2_PORT_FRAME_FILE`) beside a PC run's |

## How far it comes

This is the 32-bit program in the emulator; [64-bit ARM](docs/arm64.md#how-far-the-linux-programs-come) has the other.
It starts, draws its title, takes a new profile through the name keyboard, shows the main menu with the PC's picture,
plays the opening of the campaign's first level to its end, and goes on into the room where the player is asked to look
up. Nobody has played it from there. It plays no films, for want of an ARM libavcodec.

The emulator is slow: the first level begins some minutes after the start. Draw a picture only every 10 to 20 seconds
(`HALO2_PORT_DRAW_FRAMES=20s`) and leave 35 seconds between two presses in the menus. With every frame drawn no press
meets its screen.

The state of a level is the PC's. When a run on a PC and one on 64-bit ARM, with one script, are compared tick by tick ([Two
builds compared](../../checks/docs/two_builds.md)), the random seed, the objects and their places are equal in every one:
through the first 400 ticks of all 15 levels of the campaign, with a player who walks, turns and shoots. These differ:

- lights, effects, particles, trails and sounds, as they do between two runs of one PC program;
- a few bytes in the records of actors and of the places they fire from, for the same reason: a place on a path has two
  bytes behind its first number that the game never sets or reads;
- antennas and the surfaces of liquids. Only a drawn picture moves them, and the emulator draws fewer.

## What is surprising here

- **A call through a pointer of another type** can go wrong on ARM where it does not on a PC: floats and whole numbers
  go in different registers ([how such a fault shows](docs/finding_faults.md)).
- **The emulator says nothing about the order in which threads see memory**, and nothing about speed.
- **A C++ function that returns a float returns a `double`** in ARM objects, unrounded as on the
  console, so C code that calls one [declares a
  `double`](docs/arm64.md#how-the-two-kinds-of-code-call-each-other).

## Not done

- A network game between an ARM device and a PC. In the emulator the 64-bit program has played whole games with a PC's on one
  computer, as host and as guest, and both ended with the same scores. [The test](../../online/docs/tests.md#the-full-house-test)
  has no setting for an ARM copy; its program was linked by hand.
- A level on ARM from its start to its end.
- A real 32-bit ARM processor. On 32-bit ARM the vertex programs run as plain loops, and the software path draws four
  pixels at once, not eight.
- The second view of the graphics memory lies at 0xf3145000. A 32-bit kernel gives a program nothing above about
  0xbf000000, so there it has to be somewhere else. Under a 64-bit kernel and in the emulator the place is free.
- `arm_test.py memory` tries two checks that fail in the emulator, which gives memory just freed to somebody else.

## Where the rest is

| Page | What it has |
| --- | --- |
| [Finding a fault on ARM](docs/finding_faults.md) | a crash report read, a fault without a crash, what to compare with a PC |
| [The game's functions beside a PC](docs/same_answers.md) | 13,000 functions called one by one, and why some differ |
| [64-bit ARM](docs/arm64.md) | how the two kinds of code call each other, what lies below 4 GB, build and run |
| [A library for a running app](docs/app_library.md) | the six calls that every app has, and where the game finds its memory there. [Android's](../../android/docs/app_calls.md) four more are with the app |
